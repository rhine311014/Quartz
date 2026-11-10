#pragma once
#include "ITool.h"
#include "Overlay.h"   // 20260928 ZJH ⑤b P5b：runCavities 收搜索框叠加
#include "ShapeMatchParams.h"
#include <QPointF>     // 20260928 ZJH ⑤b P5b：穴位位置
#include <QVector>
#include <HalconCpp.h>
#include <memory>
namespace quartz::tools {
// 20260907 ZJH 形状匹配 SM 升级（设计 §3/§5）：HALCON 通用形状模型。模型在 applyParams 里建（唯一允许的重活，一次点击一次），
// 落盘 <stem>.gshm + <stem>.contours.hobj + <stem>.model.json；训练域 = ROI − 掩模；负区域训练前设置；原点 = 训练域重心 + 偏移。
// base = hom_mat_2d(实例 1) ∘ Translate(−refRow, −refCol)，refRow/refCol 是**建这份模型时**训练域重心加原点偏移的快照（终审 C1 的契约不变）
// 20260909 ZJH U1-d 终审 C1/C2（并发与复用的两条契约，实现见 .cpp 的 assetLockFor / buildInputsJson；
// 20260929 ZJH 规范审查 P2-a：assetLockFor 已挪到 06检测工具/00公共/AssetLock.h，四个训练型算子共用）：
//   · 锁保护的是**磁盘上那组资产文件**，不是某个实例的成员：train() 的**文件相**（写三份 .tmp → 提交 → 失败清理）
//     与 loadModel() 的读取按 assetStem 加**进程内**互斥锁，于是各自持有独立实例的两条线程可以对同一组资产并发
//     applyParams；train() 的训练计算与 run() 的查找都**不加锁**（只碰各实例私有的 HShapeModel，不碰文件）
//   · loadModel() 只认「摘要（<stem>.model.json 的 paramDigest）与当前建模参数一致」且「参考图与训练时同一张
//     （仅在当前 refImage 非空时校验）」的模型；不满足就作废，交给 applyParams 走「有参考图当场重训 /
//     没有则 run() 报 ConfigError」
// 20260920 ZJH 多模板（用户 09-20「把多模板一起做进来」）：**一个模板要训练需要知道的全部东西**。
// 抽它出来的唯一目的，是让 train() 从「读 m_params 的那四个字段」变成「读传进来的这一份」——
// 单模板时这一份由 m_params 现构（currentSpec），行为按构造与今天逐字相同；
// 多模板时外层对每个模板构一份、各训一次。
//
// 为什么只装这五个字段：它们是**每个模板各有一份**的东西（各自的参考图、各自框的区域、各自的掩模与负区域）。
// 其余训练期参数（对比度、金字塔层数、极性、缩放、纹理模板…）全节点共用一套，不进这里——
// 尤其 min_contrast 必须全节点一个值：HALCON 文档明写，一组模型一起查找时若各自的 min_contrast 不同，
// find_generic_shape_model 会**取其中最小的**，等于悄悄把别的模型的抗噪门槛拉低。别把它挪进模板。
struct TrainSpec {
    QString strRefImage;     // 这一个模板的参考图（相对 recipes）
    QString strModelFile;    // 显式模型文件；空 = 资产主干名按 refImage 推
    abi::ModelBox roi;       // 这一个模板在参考图上框的区域（20261109 ZJH R1：能转，见 ModelBox.h）
    QString strMaskFile;     // 这一个模板的掩模
    QString strClutterFile;  // 这一个模板的负区域
    // 20260920 ZJH 模板名 = HALCON 的 'model_identifier'。单模板时为空串（不设这个参数，与今天完全一致）。
    // 多模板时**必须互不相同**——文档明写：各模型标识不同才能把实例归回它是被哪个模型匹到的，否则抛异常
    QString strName;
    // 20260920 ZJH 原点十字：这份模板参考图里的**绝对**像素坐标（用户 09-20）。
    // 没设时 bHasOrigin=false，原点照旧 = 训练域质心 + 节点级 originRow/Col
    bool   bHasOrigin = false;
    double dOriginRow = 0.0;  // 20261031 ZJH 原点十字的行（参考图绝对坐标）
    double dOriginCol = 0.0;  // 20261031 ZJH 原点十字的列
};

// 20260920 ZJH 多模板：**一个已经训好的模板**在内存里的全部状态。
// 单模板时 m_slots 恰好一个元素，m_model / m_contours / m_dRefRow… 那几个老成员继续指向它——
// 老代码路径（run 的单模型分支、检视、叠加）一个字都不用改。
struct ModelSlot {
    HalconCpp::HShapeModel model;  // 20261031 ZJH 训好的模型
    HalconCpp::HXLDCont    contours;  // 20261031 ZJH 模型轮廓（模型坐标系），画叠加用
    QString  strName;          // = model_identifier；单模板时空串
    double   dRefRow = 0.0;    // 这一份模型的参考原点（训练域重心 + 偏移）
    double   dRefCol = 0.0;        // 20261031 ZJH 参考原点列
    int      nSmoothApplied = 0;   // 这一份训练时对参考图做过的高斯尺寸
    bool     bClutter = false;     // 20261031 ZJH 训练时带没带负区域
};

// 20261031 ZJH 形状匹配（显示名「轮廓匹配」）：HALCON 通用形状模型，支持多模板、搜索框与固定穴位，发布基准坐标系供下游 ROI 跟随
class ShapeMatchTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ShapeMatch"); }  // 20261031 ZJH 类型名：配方与注册表按它认，不能改
    QString typeName() const override { return staticTypeName(); }            // 20261031 ZJH 本实例的类型名，同上
    // 20260920 ZJH 用户 09-20：显示名改「轮廓匹配」——本算子匹的是边缘梯度轮廓（HALCON Matching / Shape-Based），
    // 创科与奥普特都叫这个名字。typeName() 仍是 ShapeMatch，进方案与参数签名的是它，绝不能动
    QString displayName() const override { return QStringLiteral("轮廓匹配"); }
    QString category() const override { return QStringLiteral("定位"); }  // 20261031 ZJH 分类串（界面左栏分组另按工具目录定）
    // 20261031 ZJH 参数规格表：界面按它渲染属性表
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ShapeMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;              // 20261031 ZJH 声明本节点写进结果表的输出字段
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;  // 20261031 ZJH 应用参数：按变了什么决定重训、读盘或只下发查找参数
    abi::ToolStatus run(abi::ToolContext& ctx) override;                    // 20261031 ZJH 跑一帧：查找、写位姿、基准、检查项与叠加
    void save(QJsonObject& o) const override { m_params.toJson(o); }        // 20261031 ZJH 参数存进配方 JSON
    void load(const QJsonObject& o) override { m_params.fromJson(o); }      // 20261031 ZJH 从配方 JSON 读回参数
private:
    // 20260928 ZJH ⑤b P5b：找到的一个（定义在 .cpp：run 收集排序、runCavities 按穴归位共用）
    struct Inst;
    // 20260928 ZJH ⑤b P5b（R9）：示教了穴位时的输出——穴位跟输入基准走、归位、按穴对齐、有料穴数 / 穴位外两项、穴位叠加。
    // vec = run 收好并排过序的实例（一个都没找到时为空）；ovPre = 搜索框叠加
    abi::ToolStatus runCavities(abi::ToolContext& ctx, abi::ResultTable& table, const QVector<QPointF>& vecCavRef, const QVector<Inst>& vec,
                                const QVector<abi::OverlayItem>& ovPre) const;
    // 20260928 ZJH ⑤b P5b：模型轮廓外接框的短边（像素）——只有一个穴时自动容差取它的一半（R9）
    double modelShortSide() const;
    bool train(QString* pErr);  // 20261031 ZJH 单模板入口：按节点级参数训一份
    // 20260920 ZJH 多模板：训练**一份指定的模板**。上面那个无参版本是它的单模板入口
    // （train(currentSpec(), pErr)），老路径行为按构造不变。
    // spec.strName 非空时会给模型设 'model_identifier'——多模板一起查找时靠它把实例归回是谁匹到的
    bool train(const TrainSpec& spec, QString* pErr);
    // 20260920 ZJH 多模板：按 templates 逐个训练，结果进 m_slots。
    // 模板列表为空 = 单模板，内部退化成「只训 currentSpec() 那一份」
    bool trainAll(QString* pErr);
    // 20260920 ZJH 用户 09-20「从轮廓建模」：在训练域里提亚像素轮廓并按长度筛。
    // 只在 modelSource == contour 时调。返回的 XLD 直接喂 train_generic_shape_model
    // （HALCON 的 Template 参数既收图也收 XLD，不必像常见做法那样先画到二值图再训——
    // 那会丢亚像素精度、要再提一次边缘、还把真实极性换成合成图的假极性）
    // 20260921 ZJH 沿轮廓累加梯度幅值，筛掉「又短又弱」的纹理碎段。自动档与长度正交，见 .cpp 注释
    HalconCpp::HXLDCont selectByMagnitude(const HalconCpp::HXLDCont& sel) const;
    // 20261026 ZJH P2-t1 评审 M1：roi 是这一份模板的模型框（多模板每份不同；原来按节点级的框算最短长度）
    HalconCpp::HXLDCont selectContours(const HalconCpp::HImage& src, const HalconCpp::HRegion& domain, const abi::ModelBox& roi) const;
    // 20261026 ZJH P2-t1 评审 M1：两道筛的门槛（过滤与写进训练摘要共用，口径只有一份）
    double minContourLenFor(const abi::ModelBox& roi) const;   // 最短轮廓长度：0 = 自动 = 模型框周长 / 20（至少 5；20261109 ZJH R1：转框按框自己的边长）
    double perPointMagnitude() const;                  // 幅值和自动档的每点门槛 = 1.5 × 轮廓低阈
    bool loadModel(QString* pErr);                     // 20261031 ZJH 单模板：盘上模型配套就读回来，不重训
    void applyTrainParams(const HalconCpp::HShapeModel& model) const;   // 训练期参数（Global 13）→ 训练前的模型
    // 20260920 ZJH 查找期参数 → **每一个**模型。通用 API 的参数住在模型里，一个模型没写到就等于它还用着旧值。
    // 多模板下这件事必须遍历 m_slots：只写 m_model（= 第一个槽）的话，用户把「最低分数」从 0.5 调到 0.8，
    // 只有第一个模板照办，其余 N-1 个照旧用 0.5 —— 界面上显示 0.8、实际按 0.5 在放行，一条日志都没有
    void applySearchParams() const;
    // 作用在**指定**模型上。train() 用它给刚训好的那一份下发（那时 m_slots 还是旧的一套，
    // 遍历版会写到旧槽上、漏掉正在训的这份）；tryLoadSlot 用它给刚读回来的那一份下发
    void applySearchParamsTo(const HalconCpp::HShapeModel& model) const;
    // 20260920 ZJH 把原点下发给模型，并回吐这份模型的参考点（= 参考图里那个像素坐标）。
    // HALCON 的 origin_row/origin_column 是**相对训练域质心**的偏移，而十字架是绝对坐标，
    // 换算就在这里做一次，train 与 tryLoadSlot 两条路共用——两处各写一遍迟早分叉，
    // 而分叉的表现是"训练时的原点与载入后的原点不一样"，也就是重训一次坐标就跳一下
    // 20261103 ZJH dDefRow / dDefCol = 这份模型**自己的缺省参考点**（HALCON 不下发原点时的那个点）：从图像建模 = 训练域重心（与 dCent 相同）；
    // 从轮廓建模 = 轮廓外接轴向矩形的中心（train_generic_shape_model 文档）。原点偏移按它算，参考点仍恒为「重心 + 偏移」（或十字架）
    void applyOriginTo(const HalconCpp::HShapeModel& model, const TrainSpec& spec, double dCentRow, double dCentCol,
                       double dDefRow, double dDefCol, double* pRefRow, double* pRefCol) const;
    // 20261031 ZJH 读一个区域文件（掩模或负区域），核非空且整个在参考图内
    bool loadRegionFile(const QString& strRel, const HalconCpp::HImage& ref, const char* szWhat, HalconCpp::HRegion* pOut, QString* pErr) const;
    bool isLegacyModelFile() const;                                       // modelFile 以 .shm 结尾（裁定 R1）
    QString assetStem() const;                                            // C3：去掉最后一个扩展名
    // 20260920 ZJH 多模板：按某一份 TrainSpec 算资产主干名。规则与 assetStem() 逐字相同
    // （modelFile 优先，否则 refImage，去掉最后一个扩展名）——**每个模板的资产由它自己的参考图决定**，
    // 不用 `<stem>.t0/.t1` 这种按下标的命名：用户重排模板顺序会让资产整体错位，而且错得没有任何提示
    static QString assetStemOf(const TrainSpec& spec);
    TrainSpec currentSpec() const;   // 20260920 ZJH 由 m_params 现构一份（单模板路径）
    // 20261031 ZJH 单模板的模型文件路径：主干名加 .gshm，主干名为空时返回空
    QString modelPath() const { const QString strStem = assetStem(); return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".gshm"); }
    // 20260920 ZJH 多模板：按给定主干名算三份资产的路径。无参版本是它们的单模板入口，
    // 两者必须同口径——写侧按它命名、读侧按它找，口径一偏盘上所有模型都会被判成找不到
    static QString modelPathOf(const QString& strStem) { return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".gshm"); }
    // 20261031 ZJH 轮廓文件路径：主干名加 .contours.hobj
    static QString contoursPathOf(const QString& strStem) { return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".contours.hobj"); }
    // 20261031 ZJH 训练摘要路径：主干名加 .model.json
    static QString modelJsonPathOf(const QString& strStem) { return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".model.json"); }
    // 20261031 ZJH 单模板的轮廓文件路径
    QString contoursPath() const { const QString strStem = assetStem(); return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".contours.hobj"); }
    // 20261031 ZJH 单模板的训练摘要路径
    QString modelJsonPath() const { const QString strStem = assetStem(); return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".model.json"); }
    // 20260908 ZJH SM 后续波 W1-3：只把训练摘要写到 `<stem>.model.tmp.json`，**不改名**——三份资产的改名由
    // train() 里的 commitAssets 一起做（写全 → 再提交），中途失败才不会在盘上留下新旧混装的组合
    // 20260920 ZJH 多模板：摘要要写进**这一份模板**的 .model.json，并且记的是**这一份**的参考图
    bool writeModelJsonTmp(const TrainSpec& spec, const QString& strStem, double dCentRow, double dCentCol, QString* pErr) const;
    // 20260909 ZJH U1-d 终审 C2：pDigest 出参回吐摘要里的 paramDigest（建模输入 MD5），loadModel 拿它与当前参数
    // 现算的 buildDigest 比对，对不上就不复用盘上那份模型。老资产没有这个键时回吐空串（同样按不匹配处理）
    // 20260909 ZJH 修复轮 1（Important 1）：pRefImage 出参回吐摘要里的 refImage（训练这份模型时用的那张参考图），
    // loadModel 在当前 refImage 非空时要求两者是同一张图，堵住「换了参考图却照旧复用旧模型」那条静默路径
    // 20260917 ZJH pSmoothApplied 出参回吐摘要里的 smoothApplied（训练时对参考图做过的高斯尺寸）：查找时要对输入图做同样的平滑，
    // 只给 modelFile 的实例没有别的途径知道这个数。老资产缺键 = 0 = 不平滑
    bool readModelJson(double* pCentRow, double* pCentCol, QString* pDigest, QString* pRefImage, int* pSmoothApplied, QString* pErr) const;
    // 20260920 ZJH 多模板：按**主干名**读摘要。无参版是它的单模板入口（主干名 = assetStem()）
    // 20261103 ZJH pDefRow / pDefCol（可空）：模型自己的缺省参考点（摘要里有 tplDefaultRow / Col = 从轮廓建模的；没有 = 训练域重心）
    // 20261109 ZJH R1：转框训的也有 tplDefaultRow / Col（原点基准 domainCentroidRow/Col 钉在框中心，缺省参考点是训练域重心）
    static bool readModelJsonOf(const QString& strStem, double* pCentRow, double* pCentCol, QString* pDigest,
                                QString* pRefImage, int* pSmoothApplied, QString* pErr,
                                double* pDefRow = nullptr, double* pDefCol = nullptr);
    // 20260920 ZJH 多模板增量：盘上**这一份模板**的资产要是还配套，就直接读回来，不重训。
    // 成功返回 true 并填好 pSlot；任何一条对不上（三件套缺、摘要不匹配、参考图换了、读模型抛异常）
    // 都返回 false —— 返回 false 不是错误，是「这一份得重训」，调用方照常走 train()
    bool tryLoadSlot(const TrainSpec& spec, ModelSlot* pSlot) const;
    ShapeMatchParams          m_params;  // 20261031 ZJH 当前生效的参数
    HalconCpp::HShapeModel    m_model;   // 20261031 ZJH 当前模型（多模板时 = 第一个槽）
    // 20260920 ZJH 多模板：训好的全部模板。单模板时恰好一个元素，且 m_model / m_contours /
    // m_dRefRow… 与 m_slots[0] 保持一致——老代码路径不用改。
    // 为什么 m_model 不直接换成 m_slots[0]：它在 applySearchParams / run 的叠加里被引用了十几处，
    // 一次性全换的风险远大于留一份别名的代价
    QVector<ModelSlot>        m_slots;
    HalconCpp::HXLDCont       m_contours;      // 模型轮廓（模型坐标系，原点已偏移），画叠加用
    bool                      m_bHasModel = false;  // 20261031 ZJH 当前有没有可用模型
    bool                      m_bParamsEverSet = false;  // 20261031 ZJH 是否应用过参数：首次应用不比变化
    bool                      m_bClutter = false;   // 当前这份模型训练时带了负区域
    // 20260917 ZJH 纹理模板：当前这份模型训练时对参考图做过的高斯尺寸（0 = 没做）与是否走了纹理模式。查找时按 m_nSmoothApplied
    // 对输入图做同样的平滑——模型是在平滑图上训的，边缘剖面要对得上。两者随模型同生同死（train/loadModel 更新，写进 .model.json）
    int                       m_nSmoothApplied = 0;
    bool                      m_bTextureMode = false;  // 20261031 ZJH 这份模型训练时走没走纹理模式
    // 20261026 ZJH P2-t1：这次训练实际用的值（写进 .model.json 给模板页「自动值」读回；只在 train() 里、写摘要之前填）
    struct TrainApplied {
        double dMinContourLen = 0.0;   // 最短轮廓长度（从轮廓建模；0 = 不是从轮廓）
        double dMinContourMag = 0.0;   // 幅值和门槛：自动档是每点门槛，手填是整条的和
        bool   bMinContourMagAuto = false;   // 幅值和是不是自动档（每点门槛）
        double dAngleStepDeg = 0.0;    // 角度步长（度）
        qint64 nPointsBottom = 0;      // 首层点数
        qint64 nPointsTop = 0;         // 顶层点数
        qint64 nTrainMs = 0;           // 训练耗时（毫秒，计算相）
        // 20261103 ZJH 模板提取 = 自动时这次实际走了哪条（"contour" / "image"）与量到的碎段点数占比（0..1）；不是自动档时为空 / -1
        QString strSourceApplied;
        double  dAutoShortShare = -1.0;
        // 20261103 ZJH 这份模型是从轮廓训的（Template 是 XLD）：它自己的缺省参考点（轮廓外接轴向矩形中心）写进摘要，读回时按它下发原点
        // 20261109 ZJH R1：转框从图像训的同样置真（缺省参考点 = 训练域重心，原点基准钉在框中心，两者不同）——名字留着，含义是「摘要要写缺省参考点」
        bool    bXldTemplate = false;
        double  dTplDefRow = 0.0, dTplDefCol = 0.0;
        // 20261105 ZJH P6-3 负区域贴着 / 压着模型轮廓（#8515）时自动让开的宽度（px；0 = 没让）；整块都贴着轮廓、让掉后不带负区域训时 bClutterDropped
        int     nClutterTrimPx = 0;
        bool    bClutterDropped = false;
    };
    TrainApplied              m_trainApplied;  // 20261031 ZJH 最近一次训练实际用的值
    // 20261105 ZJH P6 评审 6：负区域自动让开过、加宽一次仍 #8515 时让开的宽度（训练报错时说「已让开 N px 仍不够」；0 = 没走到这一步）
    int                       m_nClutterTrimFailPx = 0;
    // 20261105 ZJH P6 评审 1：这一份的训练摘要记着「负区域整块让掉了」（模型不带负区域、clutterFile 却非空——读回时不当成「模型没存负区域」）
    static bool clutterDroppedOf(const QString& strStem);
    // 20260907 ZJH 终审 C1（随 SM Task 3 原点语义改写）：**当前这份模型**建立时用的参考原点（= 训练域重心 + 原点偏移，
    // 即 HALCON 通用形状模型的模型原点）。run() 的 base 只许用这两个快照，绝不能现算 —— 参数随时可能被属性表改成
    // 另一个区域/掩模/偏移，而模型还是老的，现算就是「旧模型 + 新原点」的静默平移。快照在 train()/loadModel() 成功时更新，与模型同生同死
    double                    m_dRefRow = 0.0;      // 参考图上的原点位置（训练域重心 + 偏移）快照
    double                    m_dRefCol = 0.0;      // 20261031 ZJH 参考图上的原点列快照
    // 20260904 ZJH 模型作废的具体原因，run() 报 ConfigError 时原样吐出来。空 = 从来没有过模型（沿用旧文案）；
    // 非空 = 建模输入变了但没有参考图可重训，现场要看到的是「改了区域要重训」而不是笼统的「未训练」
    QString                   m_strNoModelReason;
};
}
