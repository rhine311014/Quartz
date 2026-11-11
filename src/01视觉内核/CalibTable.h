#pragma once
#include "ICalibView.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <HalconCpp.h>
#include <functional>   // 20261111 ZJH P2：雅可比求导接受「像素到世界」的函数（映射层 / 内参层 / 合成各传各的）
#include <memory>   // 20261021 ZJH Q16c：校正映射缓存（shared_ptr：拷贝的标定表共用同一份缓存，改了模型就换一份新的）
#include <mutex>

namespace quartz::vision {

// ============================================================================
// 20260913 ZJH M5 标定与物理单位（A-19 / O-10，设计规格 docs/superpowers/specs/2026-09-13-quartz-m5-calibration-design.md）。
//
// 本文件是 abi::ICalibView 的**唯一实现**，也是 `<工位>.calib.json` 的唯一读写方。
// 它只**承载并使用**标定结果；把图像解算成标定结果是 CalibSolver 的事（两者分开的理由见下）。
//
// 为什么承载与求解分家：运行期每个工位都要 new 一个 CalibTable 注入 RunContext::pCalib，它必须轻
// ——读一个 JSON、建两个矩阵就完事，不该把 HALCON 标定板检测、多姿态优化那一套代码拖进生产路径。
// 求解只在标定向导与单元测试里发生，一年跑几次。
//
// 20261111 ZJH 两层共存（用户 11-11「内参标定和九点标定比例标定都是共存关系，不应该选了其他的就替换掉内参标定」）：
// 标定拆成两层，**各存各的、互不覆盖**（设计 docs/superpowers/specs/2026-11-11-quartz-calib-layers-design.md）：
//   · 内参层 —— 标定板多姿态解出的相机内参 + 畸变 + 板位姿（原来的 Plate 那一块数据）。**唯一**能纠正非线性径向畸变与像面倾斜的一层，
//               半导体微米级测量只能靠它。setPlate 只换这一层。
//   · 映射层 —— 像素 → 物理，比例 / 九点**二选一**（原来的 Scale / NPoint）。比例的 X、Y 可以不同（手填像素当量）。
//               setScale / setScaleXY / setNPoint 只换这一层。
// 映射层记两样东西：它是不是在「去畸变后的像素」上建立的、以及它基于的那份内参的指纹。运行时按层取用：
//   · 映射基于去畸变像素、且指纹与当前内参一致 → 先按内参去畸变，再套映射（叠用）；
//   · 映射基于原始像素 → 直接套映射，不叠内参；
//   · 映射基于去畸变像素、但内参没了或指纹不一致（内参重做过）→ **不许静默算**：标定判为不可用，原因见 unusableReason()；
//   · 只有内参层 / 只有映射层 → 照旧（与两层共存之前逐位相同）。
//
// 三种建模方式（**由现场条件决定，不是精度档位**），对应 CalibMode：
//   · Scale  —— 比例 mm/px（X、Y 可不同）。只纠正比例，畸变/倾斜/透视一概不管。远心 + 正对 + 小视场够用。
//   · NPoint —— N 组「像素点 ↔ 世界点」。仿射（N≥3）纠正比例/旋转/剪切/各向异性；
//               投影（N≥4）另加平面透视（相机没正对工件）。九点走位标定走这条。
//   · Plate  —— 标定板多姿态图解出的内参 + 位姿（即内参层）。
//
// 坐标口径见 abi/ICalibView.h 的头注（像素侧 (row, col)、世界侧 X∥col / Y∥row、单位 mm）。
// 那条约定的一个直接后果：Scale 模式的矩阵是 [0 sx 0; sy 0 0]、行列式为负，不是写反了。
// ============================================================================

// 20260913 ZJH 模式枚举。None = 没有标定，此时 hasScale() 为 false、所有换算返回 NaN。
// 20261111 ZJH 两层之后的含义：映射层的模式是 None / Scale / NPoint，内参层存在即 Plate；mode() 取「主层」（映射层优先，没有映射层才看内参层）
enum class CalibMode { None, Scale, NPoint, Plate };

// 20261111 ZJH 两层里的哪一层（replaceLayerFrom 用）
enum class CalibLayer { Intrinsics, Mapping };

// 20261111 ZJH 映射层建立在哪种像素坐标上：Raw = 相机原始像素；Undistorted = 按内参去掉镜头畸变之后的像素
enum class CalibMapBasis { Raw, Undistorted };
QString       calibMapBasisToString(CalibMapBasis eBasis);                    // 20261111 ZJH 文件里的字符串："raw" / "undistorted"
CalibMapBasis calibMapBasisFromString(const QString& strBasis, bool* pOk = nullptr);  // 20261111 ZJH 字符串转回，认不出时 pOk 置假（按 Raw 返回）

QString   calibModeToString(CalibMode mode);  // 20261031 ZJH 模式枚举转成文件里的字符串
CalibMode calibModeFromString(const QString& strMode, bool* pOk = nullptr);  // 20261031 ZJH 字符串转回模式枚举，认不出时 pOk 置假

// 20260913 ZJH 一对「像素点 ↔ 世界点」：九点标定采到的一行。世界坐标单位 mm
struct CalibPointPair {
    double dRow = 0.0, dCol = 0.0;     // 像素坐标
    double dXMm = 0.0, dYMm = 0.0;     // 世界坐标（mm）
};

// 20260913 ZJH 残差报告。**两个方向都留**：像素残差用来跟「<0.05 px」这类通用门槛比，
// 物理残差才是现场关心的「这套标定能保证多少 µm」。nCount = 0 表示没有残差信息（例如手填的比例标定）
struct CalibResidual {
    int    nCount = 0;  // 20261031 ZJH 参与回算的点数，0 表示没有残差信息
    double dRmsPx = 0.0, dMaxPx = 0.0;  // 20261031 ZJH 像素残差的均方根与最大值
    double dRmsMm = 0.0, dMaxMm = 0.0;  // 20261031 ZJH 物理残差的均方根与最大值（mm）
    bool valid() const { return nCount > 0; }  // 20261031 ZJH 有没有残差信息
    QJsonObject toJson() const;                // 20261031 ZJH 写成 JSON
    void        fromJson(const QJsonObject& o);  // 20261031 ZJH 从 JSON 读回
};

// 20260913 ZJH 内参 tuple 里的一个位置。**为什么要有这张表**：HALCON 的内参排布随镜头型号变
//（8 到 15 个数不等，且顺序不同），硬编码某一种型号的下标是本模块最容易埋雷的地方——
// 换个型号后 Cx 的位置被 Tilt 占了，程序照跑，读数静默地错。有了槽位表，校验长度、拼起始值、
// 将来给向导做「按名字填参数」都走同一份数据，加新型号只加一行。
// 排布逐条抄自 HALCON 26.05 文档 `doc/html/reference/operators/toc_calibration.html` 的
// 「Camera Parameters」一节，不是凭记忆写的
enum class CamParSlot {
    Focus,          // 焦距（米）。投影型号用
    Magnification,  // 放大倍率（无量纲）。物侧远心型号用，**取代**焦距
    Kappa,          // 除式畸变系数
    K1, K2, K3,     // 多项式径向畸变
    P1, P2,         // 多项式切向畸变
    ImagePlaneDist,  // 像面到透镜的距离（米）。倾斜型号用，起始值取焦距
    Tilt, Rot,      // 像面倾斜角与旋转角（度）
    Sx, Sy,         // 像元尺寸（米）
    Cx, Cy,         // 主点（像素）
    ImageWidth, ImageHeight
};

// 20260913 ZJH 某型号的内参槽位表。未知型号返回空表。
// 注意：HALCON 现行的内参 tuple **第一元是型号字符串**，本表只描述其后的数值部分——
// CalibPlateData::vecCamPar 存的也正是这个数值部分（型号单独存在 strCameraType 里）
const QVector<CamParSlot>& calibCamParSlots(const QString& strCameraType);

// 20260913 ZJH 标定板模式的全部模型数据。
// vecCamPar **不含**型号字符串，只有其后的数值（长度必须等于 calibCamParSlots 的长度）；
// 交给 HALCON 时由 calibMakeCamParTuple 把型号拼回最前面。分开存的理由：JSON 里数值数组是数值数组，
// 型号是一个可读的名字；而且 8 个数的 division 与 8 个数的 telecentric_division 长度相同，
// 只靠数值分不出是哪种——型号必须显式带着走
struct CalibPlateData {
    QString         strCameraType = QStringLiteral("area_scan_division");  // 20261031 ZJH 镜头型号名
    QVector<double> vecCamPar;          // 内参数值部分（不含型号字符串）
    QVector<double> vecPose;            // 世界平面在相机坐标系下的位姿，7 元（含表示码）
    QString         strPlateDescr;      // 用的哪块板（.descr / .cpd），只作记录，运行期不再读
    int             nImageWidth = 0;    // 20261031 ZJH 标定时的图幅宽
    int             nImageHeight = 0;   // 20261031 ZJH 标定时的图幅高
    int             nPoseCount = 0;     // 参与标定的姿态张数，判断标定是否够扎实
};

// 20261111 ZJH 内参指纹：型号 + 内参数值部分（逐个按 17 位有效数字写成文本）的 SHA-1 前 16 位十六进制。
// 只含决定「怎么去畸变」的那些数；**不含**板位姿 / 板描述 / 姿态张数（板放在哪、拍了几张都不改变去畸变）。
// 稳定：同一份内参在任何机器上给同一个指纹；改任何一位有效数字就不同
QString calibIntrinsicsFingerprint(const CalibPlateData& plate);

// 20260913 ZJH 拼出 HALCON 认的完整内参 tuple：[型号字符串, 数值…]
HalconCpp::HTuple calibMakeCamParTuple(const QString& strCameraType, const QVector<double>& vecCamPar);
// 20260913 ZJH 反过来：把 get_calib_data 拿回来的完整 tuple 拆成型号与数值。第一元不是字符串时返回 false
bool calibSplitCamParTuple(const HalconCpp::HTuple& tup, QString* pType, QVector<double>* pVec);

// 20260913 ZJH HTuple ↔ QVector<double> 的唯一出处。CalibTable 与 CalibSolver 都要用（求解器把 HALCON
// 解出的内参/位姿装进 CalibPlateData，承载方再装回 HALCON），所以放这里而不是各自的匿名命名空间里各写一份。
// calibTupleToVec 先过 TupleReal()：位姿 tuple 的第 7 元是**整数**表示码，直接取 double 数组会失败
QVector<double>   calibTupleToVec(const HalconCpp::HTuple& tup);
HalconCpp::HTuple calibVecToTuple(const QVector<double>& vec);  // 20261031 ZJH 数值数组转成 HALCON 的 HTuple

// 20260913 ZJH 支持的镜头型号：HALCON 26.05 的**面阵型号全集，14 种**（线扫的 4 种不在本阶段，
// 它与面阵不同构，另立切片）。其中 tilt_object_side_telecentric / tilt_bilateral_telecentric
// 就是「物侧远心 + 像面倾斜」，半导体高精度测量最常用的那一档
const QStringList& calibCameraTypes();
bool               calibCameraTypeValid(const QString& strType);  // 20261031 ZJH 型号名是否在支持的列表里

// 20261031 ZJH 工位标定表：抽象标定视图的唯一实现，也是标定 JSON 文件的唯一读写方
class CalibTable final : public abi::ICalibView {
public:
    // 20260913 ZJH 缺省即 None：没有标定的工位就注入这么一个，算子不必判空指针。
    // 不用 `= default`——HHomMat2D 默认构造出来是个**无效句柄**，worldFromPixel() 把它交出去，
    // 调用方一用就是 HALCON 异常；构造函数体里统一置单位阵
    CalibTable();

    // ---- 装载映射层。三个都在成功时**整体替换映射层**（内参层原样保留），失败时原状态不变（不留半套模型）----
    // 20261111 ZJH bOnUndistorted = 真：这份映射是在「按内参去畸变后的像素」上建立的——要求此刻有内参层（否则拒），
    // 并记下基于的内参指纹；setNPoint 会先把点对里的像素按内参去畸变再拟合（存进来的点已是去畸变后的坐标）。
    // 假（缺省）= 基于原始像素：运行时不叠内参
    bool setScale(double dMmPerPixel, QString* pErr, bool bOnUndistorted = false);
    // 20261111 ZJH 比例标定的 X / Y 分开版：X = 沿列（横向）mm/px，Y = 沿行（纵向）mm/px，都必须是有限正数。
    // setScale(d) 就是 setScaleXY(d, d)：X = Y 时一切结果与改之前逐位相同
    bool setScaleXY(double dXMmPerPixel, double dYMmPerPixel, QString* pErr, bool bOnUndistorted = false);
    // 20260913 ZJH bProjective=false 要求 ≥3 点，true 要求 ≥4 点。残差由本函数自己算并填好
    bool setNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective, QString* pErr, bool bOnUndistorted = false);
    // ---- 装载内参层：整体替换**内参层**（映射层原样保留；映射若基于旧内参去畸变，指纹对不上它就判为过期，见 mappingStale）----
    // 20260913 ZJH plate 的残差算不出来（重投影误差在解算时才有全部观测），由 CalibSolver 调 setIntrinsicsResidual 补
    bool setPlate(const CalibPlateData& plate, QString* pErr);
    void clear();            // 20261031 ZJH 两层都清，回到没有标定的状态
    void clearMapping();     // 20261111 ZJH 只清映射层
    void clearIntrinsics();  // 20261111 ZJH 只清内参层
    // 20261111 ZJH 把一层整份换成 src 的那一层（模型、备注、残差、做的时间、基于哪种像素与指纹都原样搬过来），另一层不动；
    // src 没有这一层就把这一层清掉（复制语义）。向导把「新解出来的那一层」并进已有标定用。失败时原状态不变
    bool replaceLayerFrom(CalibLayer eLayer, const CalibTable& src, QString* pErr);

    // ---- abi::ICalibView ----
    // 20261111 ZJH 有没有**可用**的标定：有内参层且没有映射层 = 真；有映射层 = 映射没过期才真（过期 = 基于去畸变像素但内参没了 / 指纹对不上）；什么都没有 = 假
    bool                 hasScale() const override;
    // 20261031 ZJH 标称比例（mm 每像素）：有映射层取映射层的（比例 X ≠ Y 时取几何平均 √(sx·sy)，X = Y 就是它本身），否则取内参层图像中心处的；不可用时 0
    double               mmPerPixel() const override;
    // 20260913 ZJH 交出去的**始终是仿射矩阵**：比例与仿射九点下它就是映射层本身（精确）；
    // 投影九点、标定板、叠用内参去畸变这几种下它是整幅图上的最小二乘一阶近似。调用方用 nonlinear() 问得出是哪一种。不可用时给单位阵
    HalconCpp::HHomMat2D worldFromPixel() const override { return m_hoApprox; }
    // 20261031 ZJH 是否有非线性成分：投影九点、只有内参层、或映射叠用了内参去畸变
    bool                 nonlinear() const override;
    bool                 pixelToWorldMm(double dRow, double dCol, double* pXMm, double* pYMm) const override;  // 20261031 ZJH 像素坐标精确换到世界坐标（mm）
    bool                 worldMmToPixel(double dXMm, double dYMm, double* pRow, double* pCol) const override;  // 20261031 ZJH 世界坐标（mm）精确换回像素坐标
    double               lengthMmAt(double dRow, double dCol, double dLenPx, double dDirRad) const override;   // 20261031 ZJH 某点处某方向一段像素长度换成毫米
    double               areaMm2At(double dRow, double dCol, double dAreaPx2) const override;                  // 20261031 ZJH 某点处一块像素面积换成平方毫米
    // 20261021 ZJH Q16c（设计 R3）：算「原图 → 校正图」映射；按图幅缓存，内参一改就作废（见 m_pRectCache）。
    // 20261111 ZJH 只要有内参层就能做，与映射层无关（映射层过期也不影响）
    bool                 rectifyMap(int nImgW, int nImgH, abi::RectifyMap* pOut, QString* pWhy) const override;
    // 20261111 ZJH 标定不可用的人话原因（可用或根本没有标定时为空）：映射基于去畸变像素、但内参变了 / 没了
    QString              unusableReason() const override;
    // 20261111 ZJH 一句状态说明（没有要说的为空）：比例 X ≠ Y 时写两个比例（标称比例是几何平均），两层都有时再接上 layerNote
    QString              statusNote() const override;
    // 20261111 ZJH 两层的叠用情况（两层都有才有话说，否则为空）：叠用中 / 映射没和内参叠用（把映射重做一次就能叠用）/ 映射要重做
    QString              layerNote() const;

    // ---- 查询：两层 ----
    bool                  hasIntrinsics() const { return m_intr.bPresent; }                 // 20261111 ZJH 有没有内参层
    bool                  hasMapping() const { return m_map.eMode != CalibMode::None; }     // 20261111 ZJH 有没有映射层
    CalibMode             mappingMode() const { return m_map.eMode; }                       // 20261111 ZJH 映射层的模式（None / Scale / NPoint）
    CalibMapBasis         mappingBasis() const { return m_map.eBasis; }                     // 20261111 ZJH 映射层基于哪种像素
    QString               mappingIntrinsicsFp() const { return m_map.strIntrFp; }           // 20261111 ZJH 映射层建立时所基于的内参指纹（基于原始像素为空）
    QString               intrinsicsFingerprint() const { return m_strIntrFp; }             // 20261111 ZJH 当前内参层的指纹（没有内参层为空）
    // 20261111 ZJH 映射层过期：基于去畸变像素、但此刻没有内参层或内参指纹与它记的不一致
    bool                  mappingStale() const;
    bool                  mappingUsesIntrinsics() const;                                    // 20261111 ZJH 运行时是否叠用了内参去畸变（基于去畸变像素且没过期）
    bool                  canUndistort() const { return m_intr.bPresent && m_bUndistOk; }   // 20261111 ZJH 有内参层且这个型号去得了畸变（向导 / 求解器据此决定新映射基于去畸变像素）
    const CalibResidual&  mapResidual() const { return m_map.residual; }                    // 20261111 ZJH 映射层的残差
    const CalibResidual&  intrinsicsResidual() const { return m_intr.residual; }            // 20261111 ZJH 内参层的残差（重投影）
    void                  setIntrinsicsResidual(const CalibResidual& r) { m_intr.residual = r; }  // 20261111 ZJH 求解器补写内参层残差用
    QString               mapNote() const { return m_map.strNote; }                         // 20261111 ZJH 映射层备注
    QString               intrinsicsNote() const { return m_intr.strNote; }                 // 20261111 ZJH 内参层备注
    void                  setMapNote(const QString& s) { m_map.strNote = s; }               // 20261111 ZJH 改映射层备注
    void                  setIntrinsicsNote(const QString& s) { m_intr.strNote = s; }       // 20261111 ZJH 改内参层备注
    QString               mapTime() const { return m_map.strTime; }                         // 20261111 ZJH 映射层做的时间（ISO 文本，老文件没有为空）
    QString               intrinsicsTime() const { return m_intr.strTime; }                 // 20261111 ZJH 内参层做的时间

    // ---- 查询：旧接口（尽量保持可用，语义见各行）----
    // 20261111 ZJH 主层的模式：有映射层取映射层的（Scale / NPoint），否则有内参层是 Plate，什么都没有是 None
    CalibMode                      mode() const { return m_map.eMode != CalibMode::None ? m_map.eMode : (m_intr.bPresent ? CalibMode::Plate : CalibMode::None); }
    // 20261111 ZJH 主层的残差 / 备注：同 mode() 的口径（有映射层取映射层的，否则取内参层的）。评审 m6：原来的 setResidual / setNote（写主层）已删——
    // 两层都有时它们会写错层，只留逐层的 setIntrinsicsResidual / setIntrinsicsNote / setMapNote
    const CalibResidual&           residual() const { return m_map.eMode != CalibMode::None ? m_map.residual : m_intr.residual; }
    const QVector<CalibPointPair>& points() const { return m_map.vecPoints; }               // 20261031 ZJH 九点模式的点对（基于去畸变像素的映射存的是去畸变后的坐标）
    bool                           projective() const { return m_map.bProjective; }         // 20261031 ZJH 九点模式是否按投影变换
    const CalibPlateData&          plate() const { return m_intr.plate; }                   // 20261031 ZJH 内参层的模型数据（没有内参层时是缺省值）
    QString                        note() const { return m_map.eMode != CalibMode::None ? m_map.strNote : m_intr.strNote; }   // 20261031 ZJH 主层备注
    // 20261111 ZJH 比例模式的 X / Y 比例（mm/px）；映射层不是比例模式时为 0
    double                         scaleX() const { return m_map.eMode == CalibMode::Scale ? m_map.dSx : 0.0; }
    double                         scaleY() const { return m_map.eMode == CalibMode::Scale ? m_map.dSy : 0.0; }  // 20261111 ZJH 同上，沿行

    // ---- 20261111 ZJH P4 手动复制：这份标定是从别的相机整份拷来的（用户 11-11「增加手动复制功能方便测试」）。表级字段（不属于哪一层）：
    // 复制来的相机名与时刻；之后任何一层被重做 / 清除就清掉（那就不再是「纯复制」）。状态说明里写「复制自 相机X（时间）」，方便日后区分是不是真标的 ----
    QString               copiedFromCamera() const { return m_strCopiedCamera; }   // 20261111 ZJH 复制自哪台相机（空 = 不是复制来的）
    QString               copiedFromTime() const { return m_strCopiedTime; }       // 20261111 ZJH 复制的时刻（ISO 文本）
    void                  setCopiedFrom(const QString& strCamera, const QString& strTime) { m_strCopiedCamera = strCamera; m_strCopiedTime = strTime; }   // 20261111 ZJH 记下复制来源
    // 20261111 ZJH P4：当前时刻的 ISO 文本（复制记时刻、用例也用它）
    static QString        isoNow() { return nowText(); }

    // ---- 去畸变 / 加畸变（内参层）：同一份内参，只去掉镜头畸变、其余（焦距 / 主点 / 像元 / 倾斜）不变 ----
    // 20261111 ZJH 原始像素 → 去畸变后的像素（HALCON change_radial_distortion_points，目标内参 = 同一份内参把畸变系数置 0）。
    // 没有内参层 / 该型号去不了 / 结果非有限数时返回假并写 NaN
    bool                  undistortPixel(double dRow, double dCol, double* pRow, double* pCol) const;
    bool                  distortPixel(double dRow, double dCol, double* pRow, double* pCol) const;   // 20261111 ZJH 反过来：去畸变后的像素 → 原始像素

    // ---- 文件 ----
    // 20261111 ZJH 新格式（version 2）：两层各写各的——`intrinsics` 块（有内参层才写）与 `mapping` 块（有映射层才写，
    // 带 mode / basis / intrinsicsFp / 残差 / 备注 / 做的时间）。派生的矩阵一律不入文件，读回来现算。
    // **老文件（version 1，只写当前模式那一块）照常能读**：scale / nPoint 读成映射层（单值 mmPerPixel → X = Y，基于原始像素），
    // plate 读成内参层，顶层的备注与残差归那一层。写出一律新格式；版本比本程序认得的新（≥ 3）响亮拒绝。
    // load(save()) 恒等由单测钉住
    QJsonObject toJson() const;
    bool        fromJson(const QJsonObject& o, QString* pErr);  // 20261031 ZJH 从 JSON 读回，失败时原状态不变
    // 20260913 ZJH 相对路径按 abi::resolveRecipePath 相对 recipes/ 解析（与模板/模型同一条规矩）
    bool        load(const QString& strPath, QString* pErr);
    bool        save(const QString& strPath, QString* pErr) const;  // 20261031 ZJH 存成标定 JSON 文件

    // ---- 单位。ABI 与文件一律 mm，µm 只在最外层出现（设计规格 §0 ③）----
    static bool   unitValid(const QString& strUnit);          // "mm" / "um"
    static double mmToUnit(double dMm, const QString& strUnit);  // 20261031 ZJH 毫米换成指定单位
    static double unitToMm(double dValue, const QString& strUnit);  // 20261031 ZJH 指定单位换回毫米

private:
    // 20261111 ZJH 映射层的全部输入数据（不含派生矩阵）
    struct MapLayer {
        CalibMode               eMode = CalibMode::None;     // 20261111 ZJH None / Scale / NPoint
        double                  dSx = 0.0;                   // 20261111 ZJH Scale：沿列（X）mm/px
        double                  dSy = 0.0;                   // 20261111 ZJH Scale：沿行（Y）mm/px
        bool                    bProjective = false;         // 20261111 ZJH NPoint：是否按投影变换
        QVector<CalibPointPair> vecPoints;                   // 20261111 ZJH NPoint：点对（基于去畸变像素的存去畸变后的坐标）
        CalibMapBasis           eBasis = CalibMapBasis::Raw; // 20261111 ZJH 建立在哪种像素上
        QString                 strIntrFp;                   // 20261111 ZJH 基于去畸变像素时：当时的内参指纹
        CalibResidual           residual;                    // 20261111 ZJH 残差
        QString                 strNote;                     // 20261111 ZJH 备注
        QString                 strTime;                     // 20261111 ZJH 做的时间（ISO 文本）
    };
    // 20261111 ZJH 内参层的全部输入数据
    struct IntrLayer {
        bool           bPresent = false;   // 20261111 ZJH 有没有内参层
        CalibPlateData plate;              // 20261111 ZJH 型号 + 内参 + 位姿 + 图幅
        CalibResidual  residual;           // 20261111 ZJH 重投影残差（求解器补写）
        QString        strNote;            // 20261111 ZJH 备注
        QString        strTime;            // 20261111 ZJH 做的时间（ISO 文本）
    };

    // 20261111 ZJH 校验并整体换入一层（不判内参是否在：装载文件时过期的映射也要读进来），失败时原状态不变；setXxx 与 fromJson 共用
    bool installMapping(const MapLayer& layer, QString* pErr);
    bool installIntrinsics(const IntrLayer& layer, QString* pErr);
    // 20261111 ZJH 由各层输入重算各自的派生量（映射矩阵 / 内参句柄与去畸变内参 / 标称比例），最后 rebuildComposite 重算合成量
    bool rebuildMapping(QString* pErr);
    bool rebuildIntrinsics(QString* pErr);
    bool rebuildComposite(QString* pErr);   // 20261111 ZJH 合成量：worldFromPixel 的一阶近似仿射（按「现在实际会怎么换算」拟）
    // 20261111 ZJH 只有映射层（像素已是它那一层建立时用的坐标）/ 只有内参层的点级映射，不看另一层
    bool mapToWorld(double dRow, double dCol, double* pXMm, double* pYMm) const;
    bool mapFromWorld(double dXMm, double dYMm, double* pRow, double* pCol) const;
    bool plateToWorld(double dRow, double dCol, double* pXMm, double* pYMm) const;
    bool plateFromWorld(double dXMm, double dYMm, double* pRow, double* pCol) const;
    // 20261111 ZJH 在整幅图上撒一张网格、逐点走 pixelToWorldMm，最小二乘拟一个仿射，作为 worldFromPixel() 的一阶近似
    // （只有内参层、或映射叠用了内参去畸变时才走这里；其余情形直接拿映射层矩阵）
    bool fitApproxAffineOnGrid(QString* pErr);
    // 20260913 ZJH 某点处的雅可比行列式（mm²/px²）：面积换算与标称比例都由它导出；中心差分，步长 0.5 px。fn = 要求导的「像素到世界」
    using PixelToWorldFn = std::function<bool(double, double, double*, double*)>;
    static bool jacobianDetOf(const PixelToWorldFn& fn, double dRow, double dCol, double* pDet);
    // 20260913 ZJH 按映射层回算点对残差（正反两个方向，用映射层自己的点级映射）。NPoint 用；Plate 的重投影残差由求解器给
    CalibResidual computePointResidual() const;
    // 20261111 ZJH 当前时刻的 ISO 文本（各 setXxx 记「做的时间」）
    static QString nowText();
    // 20261111 ZJH P4：这份标定写成 v1（老格式、1.0.0 也读得了）够不够——只有单层、比例 X = Y、映射基于原始像素；否则必须 v2（裁定：按内容写最低版本）
    bool needsV2() const;
    QJsonObject toJsonV1() const;   // 20261111 ZJH 老格式写出（只写当前那一层）
    QJsonObject toJsonV2() const;   // 20261111 ZJH 新格式写出（两层各写各的）
    void        readCopiedFrom(const QJsonObject& o);   // 20261111 ZJH P4：读顶层 copiedFrom（v1 / v2 都认）
    // 20261111 ZJH 读文件的两种格式：v1 = 老格式（只写当前模式那一块）、v2 = 两层各写各的。都装进本对象（调用方给的是临时对象，成功才换进真身）
    bool readFileV1(const QJsonObject& o, QString* pErr);
    bool readFileV2(const QJsonObject& o, QString* pErr);
    // 20261111 ZJH 去畸变前的准备：映射层要「基于去畸变像素」时，必须有内参层且该型号去得了畸变（否则写原因返回假）
    bool requireUndistortion(QString* pErr) const;

    QString    m_strCopiedCamera;   // 20261111 ZJH P4：复制自哪台相机（空 = 不是复制来的）
    QString    m_strCopiedTime;     // 20261111 ZJH P4：复制的时刻
    MapLayer   m_map;    // 20261111 ZJH 映射层输入
    IntrLayer  m_intr;   // 20261111 ZJH 内参层输入

    // ---- 派生量（一律不入文件：文件只存模型输入，读回来现算，避免文件与模型互相矛盾）----
    // 20261111 ZJH 映射层派生：仿射一对（Scale / NPoint 仿射下精确，NPoint 投影下是一阶近似）
    HalconCpp::HHomMat2D m_hoMapAff;
    HalconCpp::HHomMat2D m_hoMapAffInv;  // 20261031 ZJH 仿射的逆，世界到像素
    // 20260913 ZJH 投影一对（仅 NPoint 且 projective）。逆矩阵不用 hom_mat2d_invert——那个只认 6 元仿射，
    // 投影是 9 元；改用**把点对反过来再拟一次**，同一套 DLT，数值上也更稳
    HalconCpp::HHomMat2D m_hoMapProj;
    HalconCpp::HHomMat2D m_hoMapProjInv;  // 20261031 ZJH 投影的逆，世界到像素
    double               m_dMapNominal = 0.0;   // 20261111 ZJH 映射层的标称比例（Scale 取 sx / sy 的几何平均，NPoint 取点对质心处的雅可比）
    // 20261111 ZJH 内参层派生：m_hoWorldToCam 由位姿现算，worldMmToPixel 要用
    HalconCpp::HCamPar   m_hoCamPar;
    HalconCpp::HCamPar   m_hoCamParUndist;      // 20261111 ZJH 同一份内参、畸变系数置 0（去畸变的目标）
    bool                 m_bUndistOk = false;   // 20261111 ZJH 去畸变的内参建成了（个别型号建不成时只是去不了畸变，不影响只用内参层）
    HalconCpp::HPose     m_hoPose;             // 20261031 ZJH 世界平面在相机系下的位姿
    HalconCpp::HHomMat3D m_hoWorldToCam;       // 20261031 ZJH 世界到相机的变换，由位姿现算
    QString              m_strIntrFp;           // 20261111 ZJH 内参指纹
    double               m_dIntrNominal = 0.0; // 20261111 ZJH 内参层的标称比例（图像中心处的雅可比）
    // 20261111 ZJH 合成：worldFromPixel() 交出去的仿射（不可用时单位阵）
    HalconCpp::HHomMat2D m_hoApprox;
    // 20261021 ZJH Q16c：校正映射缓存。rectifyMap 是 const（ICalibView 的只读口），缓存带锁、放在共享的小对象里：
    // 拷贝的标定表（方案副本）共用它也对——缓存跟着「内参」走，内参一改（rebuildIntrinsics / clear）就换一份新的
    struct RectifyCache {
        std::mutex       mtx;              // 工位线程与界面线程可能同时要
        bool             bValid = false;   // 有没有算过
        int              nW = 0;           // 算的时候的图幅
        int              nH = 0;           // 20261031 ZJH 算的时候的图幅高
        abi::RectifyMap  map;              // 结果
    };
    std::shared_ptr<RectifyCache> m_pRectCache = std::make_shared<RectifyCache>();  // 20261031 ZJH 校正映射缓存，内参一改就换一份新的
};

}   // namespace quartz::vision
