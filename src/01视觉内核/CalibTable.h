#pragma once
#include "ICalibView.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
#include <HalconCpp.h>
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
// 三种模式（**由现场条件决定，不是精度档位**）：
//   · Scale  —— 一个比例 mm/px。只纠正比例，畸变/倾斜/透视一概不管。远心 + 正对 + 小视场够用。
//   · NPoint —— N 组「像素点 ↔ 世界点」。仿射（N≥3）纠正比例/旋转/剪切/各向异性；
//               投影（N≥4）另加平面透视（相机没正对工件）。九点走位标定走这条。
//   · Plate  —— 标定板多姿态图解出的内参 + 位姿。**唯一**能纠正非线性径向畸变与像面倾斜的模式，
//               半导体微米级测量只能用它。
//
// 坐标口径见 abi/ICalibView.h 的头注（像素侧 (row, col)、世界侧 X∥col / Y∥row、单位 mm）。
// 那条约定的一个直接后果：Scale 模式的矩阵是 [0 s 0; s 0 0]、行列式为负，不是写反了。
// ============================================================================

// 20260913 ZJH 模式枚举。None = 没有标定，此时 hasScale() 为 false、所有换算返回 NaN
enum class CalibMode { None, Scale, NPoint, Plate };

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

    // ---- 装载模型。三个都在成功时**整体替换**内部状态，失败时原状态不变（不留半套模型）----
    bool setScale(double dMmPerPixel, QString* pErr);
    // 20260913 ZJH bProjective=false 要求 ≥3 点，true 要求 ≥4 点。残差由本函数自己算并填好
    bool setNPoint(const QVector<CalibPointPair>& vecPoints, bool bProjective, QString* pErr);
    // 20260913 ZJH plate 的残差算不出来（重投影误差在解算时才有全部观测），由 CalibSolver 调 setResidual 补
    bool setPlate(const CalibPlateData& plate, QString* pErr);
    void clear();  // 20261031 ZJH 回到没有标定的状态

    // ---- abi::ICalibView ----
    bool                 hasScale() const override { return m_mode != CalibMode::None; }
    double               mmPerPixel() const override;  // 20261031 ZJH 标称比例（mm 每像素），按锚点处取
    // 20260913 ZJH 交出去的**始终是仿射矩阵**：Scale 与 NPoint(仿射) 下它就是模型本身（精确），
    // NPoint(投影) 与 Plate 下它是整幅图上的最小二乘一阶近似。调用方用 nonlinear() 问得出是哪一种
    HalconCpp::HHomMat2D worldFromPixel() const override { return m_hoAffine; }
    bool                 nonlinear() const override;  // 20261031 ZJH 是否有非线性成分（投影或标定板模式）
    bool                 pixelToWorldMm(double dRow, double dCol, double* pXMm, double* pYMm) const override;  // 20261031 ZJH 像素坐标精确换到世界坐标（mm）
    bool                 worldMmToPixel(double dXMm, double dYMm, double* pRow, double* pCol) const override;  // 20261031 ZJH 世界坐标（mm）精确换回像素坐标
    double               lengthMmAt(double dRow, double dCol, double dLenPx, double dDirRad) const override;   // 20261031 ZJH 某点处某方向一段像素长度换成毫米
    double               areaMm2At(double dRow, double dCol, double dAreaPx2) const override;                  // 20261031 ZJH 某点处一块像素面积换成平方毫米
    // 20261021 ZJH Q16c（设计 R3）：标定板模式下算「原图 → 校正图」映射；按图幅缓存，模型一改就作废（见 m_pRectCache）
    bool                 rectifyMap(int nImgW, int nImgH, abi::RectifyMap* pOut, QString* pWhy) const override;

    // ---- 查询 ----
    CalibMode                      mode() const { return m_mode; }
    const CalibResidual&           residual() const { return m_residual; }  // 20261031 ZJH 残差报告
    void                           setResidual(const CalibResidual& r) { m_residual = r; }  // 20261031 ZJH 求解器补写残差用
    const QVector<CalibPointPair>& points() const { return m_vecPoints; }                   // 20261031 ZJH 九点模式的点对
    bool                           projective() const { return m_bProjective; }             // 20261031 ZJH 九点模式是否按投影变换
    const CalibPlateData&          plate() const { return m_plate; }                        // 20261031 ZJH 标定板模式的模型数据
    QString                        note() const { return m_strNote; }                       // 20261031 ZJH 备注
    void                           setNote(const QString& s) { m_strNote = s; }             // 20261031 ZJH 改备注

    // ---- 文件 ----
    // 20260913 ZJH toJson 只写**当前模式**那一块 + residual：写全三块会让人以为另外两块也生效。
    // load(save()) 恒等由单测钉住（derived 的矩阵一律不入文件，读回来现算，避免文件与模型不一致）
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
    // 20260913 ZJH 由模型数据重算派生量（正/逆矩阵、锚点、标称比例）。三个 setXxx 末尾各调一次
    bool rebuildDerived(QString* pErr);
    // 20260913 ZJH Plate 模式专用：在整幅图上撒一张网格、逐点精确映射，最小二乘拟一个仿射，
    // 作为 worldFromPixel() 的一阶近似。NPoint(投影) 不走这里——它直接拿自己那组点对拟仿射，更贴切
    bool fitApproxAffineOnGrid(QString* pErr);
    // 20260913 ZJH 锚点处的雅可比行列式（mm²/px²）。面积换算与标称比例都由它导出；中心差分，步长 0.5 px
    bool jacobianDet(double dRow, double dCol, double* pDet) const;
    // 20260913 ZJH 按当前模型回算点对残差（正反两个方向）。NPoint 用；Plate 的重投影残差由求解器给
    CalibResidual computePointResidual() const;

    CalibMode               m_mode = CalibMode::None;  // 20261031 ZJH 当前模式
    double                  m_dMmPerPixel = 0.0;      // Scale 模式的模型本身；其余模式是标称值（锚点处）
    bool                    m_bProjective = false;    // 20261031 ZJH 九点模式是否按投影变换
    QVector<CalibPointPair> m_vecPoints;              // 20261031 ZJH 九点模式的点对
    CalibPlateData          m_plate;                  // 20261031 ZJH 标定板模式的模型数据
    CalibResidual           m_residual;               // 20261031 ZJH 残差报告
    QString                 m_strNote;                // 20261031 ZJH 备注

    // ---- 派生量（一律不入文件：文件只存模型输入，读回来现算，避免文件与模型互相矛盾）----
    // 20260913 ZJH 仿射一对：Scale / NPoint(仿射) 下精确，NPoint(投影) / Plate 下是一阶近似
    HalconCpp::HHomMat2D m_hoAffine;
    HalconCpp::HHomMat2D m_hoAffineInv;  // 20261031 ZJH 仿射的逆，世界到像素
    // 20260913 ZJH 投影一对（仅 NPoint 且 projective）。逆矩阵不用 hom_mat2d_invert——那个只认 6 元仿射，
    // 投影是 9 元；改用**把点对反过来再拟一次**，同一套 DLT，数值上也更稳
    HalconCpp::HHomMat2D m_hoProj;
    HalconCpp::HHomMat2D m_hoProjInv;  // 20261031 ZJH 投影的逆，世界到像素
    // 20260913 ZJH Plate 模式三件套。m_hoWorldToCam 由位姿现算，worldMmToPixel 要用
    HalconCpp::HCamPar   m_hoCamPar;
    HalconCpp::HPose     m_hoPose;             // 20261031 ZJH 世界平面在相机系下的位姿
    HalconCpp::HHomMat3D m_hoWorldToCam;       // 20261031 ZJH 世界到相机的变换，由位姿现算
    double               m_dAnchorRow = 0.0;   // 标称比例（mmPerPixel）在哪一点上取
    double               m_dAnchorCol = 0.0;   // 20261031 ZJH 锚点列坐标
    // 20261021 ZJH Q16c：校正映射缓存。rectifyMap 是 const（ICalibView 的只读口），缓存带锁、放在共享的小对象里：
    // 拷贝的标定表（方案副本）共用它也对——缓存跟着「模型」走，模型一改（rebuildDerived / clear）就换一份新的
    struct RectifyCache {
        std::mutex       mtx;              // 工位线程与界面线程可能同时要
        bool             bValid = false;   // 有没有算过
        int              nW = 0;           // 算的时候的图幅
        int              nH = 0;           // 20261031 ZJH 算的时候的图幅高
        abi::RectifyMap  map;              // 结果
    };
    std::shared_ptr<RectifyCache> m_pRectCache = std::make_shared<RectifyCache>();  // 20261031 ZJH 校正映射缓存，模型一改就换一份新的
};

}   // namespace quartz::vision
