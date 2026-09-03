#pragma once
#include "ITool.h"
#include "ShapeMatchParams.h"
#include <HalconCpp.h>
#include <memory>
namespace quartz::tools {
// 20260903 ZJH 形状匹配（S1 设计 §3.2）：create/find_shape_model；模型在 applyParams 里建（唯一允许的重活，一次点击一次），
// 落盘 .shm；base = VectorAngleToRigid(refRow, refCol, 0, row, col, angle)，refRow/refCol 是**建这份模型时**的
// ROI 外接矩形中心（HALCON 的模型原点）的快照 m_dRefRow/m_dRefCol，不是每轮现算的 m_params.modelRoi()（终审 C1）
class ShapeMatchTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ShapeMatch"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("形状匹配"); }
    QString category() const override { return QStringLiteral("定位"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ShapeMatchParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override { m_params.fromJson(o); }
private:
    bool train(QString* pErr);       // 参考图 + ROI → 模型 → 写 .shm
    bool loadModel(QString* pErr);   // 读 .shm
    QString modelPath() const;       // modelFile 为空时取 refImage 换后缀
    ShapeMatchParams          m_params;
    HalconCpp::HShapeModel    m_model;
    HalconCpp::HXLDCont       m_contours;      // 模型轮廓（模型坐标系），画叠加用
    bool                      m_bHasModel = false;
    bool                      m_bParamsEverSet = false;
    // 20260904 ZJH 终审 C1：**当前这份模型**建立时用的参考原点（= 当时 modelRoi 外接矩形中心，也就是 HALCON 的模型原点）。
    // run() 的 base 只许用这两个快照，绝不能用 m_params.modelRoi() 现算 —— 参数随时可能被属性表改成另一个区域，
    // 而模型还是老的，现算就是「旧模型 + 新原点」的静默平移。快照在 train()/loadModel() 成功时更新，与模型同生同死
    double                    m_dRefRow = 0.0;
    double                    m_dRefCol = 0.0;
    // 20260904 ZJH 模型作废的具体原因，run() 报 ConfigError 时原样吐出来。空 = 从来没有过模型（沿用旧文案）；
    // 非空 = 建模输入变了但没有参考图可重训，现场要看到的是「改了区域要重训」而不是笼统的「未训练」
    QString                   m_strNoModelReason;
};
}
