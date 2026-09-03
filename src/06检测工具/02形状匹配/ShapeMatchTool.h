#pragma once
#include "ITool.h"
#include "ShapeMatchParams.h"
#include <HalconCpp.h>
#include <memory>
namespace quartz::tools {
// 20260903 ZJH 形状匹配（S1 设计 §3.2）：create/find_shape_model；模型在 applyParams 里建（唯一允许的重活，一次点击一次），
// 落盘 .shm；base = VectorAngleToRigid(refRow, refCol, 0, row, col, angle)，refRow/refCol 是 ROI 几何中心（HALCON 的模型原点）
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
};
}
