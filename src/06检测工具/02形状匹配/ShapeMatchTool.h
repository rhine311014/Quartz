#pragma once
#include "ITool.h"
#include "ShapeMatchParams.h"
#include <HalconCpp.h>
#include <memory>
namespace quartz::tools {
// 20260907 ZJH 形状匹配 SM 升级（设计 §3/§5）：HALCON 通用形状模型。模型在 applyParams 里建（唯一允许的重活，一次点击一次），
// 落盘 <stem>.gshm + <stem>.contours.hobj + <stem>.model.json；训练域 = ROI − 掩模；负区域训练前设置；原点 = 训练域重心 + 偏移。
// base = hom_mat_2d(实例 1) ∘ Translate(−refRow, −refCol)，refRow/refCol 是**建这份模型时**训练域重心加原点偏移的快照（终审 C1 的契约不变）
// 20260909 ZJH U1-d 终审 C1/C2（并发与复用的两条契约，实现见 .cpp 的 assetLockFor / buildInputsJson）：
//   · 锁保护的是**磁盘上那组资产文件**，不是某个实例的成员：train() 的**文件相**（写三份 .tmp → 提交 → 失败清理）
//     与 loadModel() 的读取按 assetStem 加**进程内**互斥锁，于是各自持有独立实例的两条线程可以对同一组资产并发
//     applyParams；train() 的训练计算与 run() 的查找都**不加锁**（只碰各实例私有的 HShapeModel，不碰文件）
//   · loadModel() 只认「摘要（<stem>.model.json 的 paramDigest）与当前建模参数一致」且「参考图与训练时同一张
//     （仅在当前 refImage 非空时校验）」的模型；不满足就作废，交给 applyParams 走「有参考图当场重训 /
//     没有则 run() 报 ConfigError」
class ShapeMatchTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ShapeMatch"); }
    QString typeName() const override { return staticTypeName(); }
    // 20260920 ZJH 用户 09-20：显示名改「轮廓匹配」——本算子匹的是边缘梯度轮廓（HALCON Matching / Shape-Based），
    // 创科与奥普特都叫这个名字。typeName() 仍是 ShapeMatch，进方案与参数签名的是它，绝不能动
    QString displayName() const override { return QStringLiteral("轮廓匹配"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ShapeMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    bool train(QString* pErr);
    // 20260920 ZJH 用户 09-20「从轮廓建模」：在训练域里提亚像素轮廓并按长度筛。
    // 只在 modelSource == contour 时调。返回的 XLD 直接喂 train_generic_shape_model
    // （HALCON 的 Template 参数既收图也收 XLD，不必像常见做法那样先画到二值图再训——
    // 那会丢亚像素精度、要再提一次边缘、还把真实极性换成合成图的假极性）
    HalconCpp::HXLDCont selectContours(const HalconCpp::HImage& src, const HalconCpp::HRegion& domain) const;
    bool loadModel(QString* pErr);
    void applyTrainParams(const HalconCpp::HShapeModel& model) const;   // 训练期参数（Global 13）→ 训练前的模型
    void applySearchParams() const;                                       // 查找期参数 → m_model；模型是状态机，每次 applyParams 末尾都要写
    bool loadRegionFile(const QString& strRel, const HalconCpp::HImage& ref, const char* szWhat, HalconCpp::HRegion* pOut, QString* pErr) const;
    bool isLegacyModelFile() const;                                       // modelFile 以 .shm 结尾（裁定 R1）
    QString assetStem() const;                                            // C3：去掉最后一个扩展名
    QString modelPath() const { const QString strStem = assetStem(); return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".gshm"); }
    QString contoursPath() const { const QString strStem = assetStem(); return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".contours.hobj"); }
    QString modelJsonPath() const { const QString strStem = assetStem(); return strStem.isEmpty() ? strStem : strStem + QStringLiteral(".model.json"); }
    // 20260908 ZJH SM 后续波 W1-3：只把训练摘要写到 `<stem>.model.tmp.json`，**不改名**——三份资产的改名由
    // train() 里的 commitAssets 一起做（写全 → 再提交），中途失败才不会在盘上留下新旧混装的组合
    bool writeModelJsonTmp(double dCentRow, double dCentCol, QString* pErr) const;
    // 20260909 ZJH U1-d 终审 C2：pDigest 出参回吐摘要里的 paramDigest（建模输入 MD5），loadModel 拿它与当前参数
    // 现算的 buildDigest 比对，对不上就不复用盘上那份模型。老资产没有这个键时回吐空串（同样按不匹配处理）
    // 20260909 ZJH 修复轮 1（Important 1）：pRefImage 出参回吐摘要里的 refImage（训练这份模型时用的那张参考图），
    // loadModel 在当前 refImage 非空时要求两者是同一张图，堵住「换了参考图却照旧复用旧模型」那条静默路径
    // 20260917 ZJH pSmoothApplied 出参回吐摘要里的 smoothApplied（训练时对参考图做过的高斯尺寸）：查找时要对输入图做同样的平滑，
    // 只给 modelFile 的实例没有别的途径知道这个数。老资产缺键 = 0 = 不平滑
    bool readModelJson(double* pCentRow, double* pCentCol, QString* pDigest, QString* pRefImage, int* pSmoothApplied, QString* pErr) const;
    ShapeMatchParams          m_params;
    HalconCpp::HShapeModel    m_model;
    HalconCpp::HXLDCont       m_contours;      // 模型轮廓（模型坐标系，原点已偏移），画叠加用
    bool                      m_bHasModel = false;
    bool                      m_bParamsEverSet = false;
    bool                      m_bClutter = false;   // 当前这份模型训练时带了负区域
    // 20260917 ZJH 纹理模板：当前这份模型训练时对参考图做过的高斯尺寸（0 = 没做）与是否走了纹理模式。查找时按 m_nSmoothApplied
    // 对输入图做同样的平滑——模型是在平滑图上训的，边缘剖面要对得上。两者随模型同生同死（train/loadModel 更新，写进 .model.json）
    int                       m_nSmoothApplied = 0;
    bool                      m_bTextureMode = false;
    // 20260907 ZJH 终审 C1（随 SM Task 3 原点语义改写）：**当前这份模型**建立时用的参考原点（= 训练域重心 + 原点偏移，
    // 即 HALCON 通用形状模型的模型原点）。run() 的 base 只许用这两个快照，绝不能现算 —— 参数随时可能被属性表改成
    // 另一个区域/掩模/偏移，而模型还是老的，现算就是「旧模型 + 新原点」的静默平移。快照在 train()/loadModel() 成功时更新，与模型同生同死
    double                    m_dRefRow = 0.0;      // 参考图上的原点位置（训练域重心 + 偏移）快照
    double                    m_dRefCol = 0.0;
    // 20260904 ZJH 模型作废的具体原因，run() 报 ConfigError 时原样吐出来。空 = 从来没有过模型（沿用旧文案）；
    // 非空 = 建模输入变了但没有参考图可重训，现场要看到的是「改了区域要重训」而不是笼统的「未训练」
    QString                   m_strNoModelReason;
};
}
