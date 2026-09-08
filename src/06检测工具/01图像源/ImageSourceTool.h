#pragma once
#include "ITool.h"
#include "ImageSourceParams.h"
#include <QString>
#include <HalconCpp.h>
namespace quartz::tools {
// 20260903 ZJH 图像源（S1 设计 §3.1）：每条流程的头节点，把帧交进结果表 image，后面的算子都从它取图
// 20260908 ZJH 「来源」功能：source=file 时忽略相机帧像素，用盘上那张图当底图——读一次缓存在 m_hoFile，只在展开后的
// 路径变了才重读（每轮 read_image 太贵）；读失败也缓存原因，每轮以 Failed + 同一句原因报出来（节点变红），
// 直到路径再变。相机/模拟相机仍在跑，只是充当节拍：有没有帧都不影响文件来源出图
class ImageSourceTool : public abi::ITool {
public:
    static QString staticTypeName() { return QStringLiteral("ImageSource"); }
    QString typeName() const override { return staticTypeName(); }
    QString displayName() const override { return QStringLiteral("图像源"); }
    QString category() const override { return QStringLiteral("采集"); }
    const QVector<abi::ParamSpec>& paramSpecs() const override { return ImageSourceParams::specs(); }
    QVector<abi::FieldDesc> outputFields() const override;
    bool applyParams(const abi::ParamSet& params, QString* pErr) override;
    abi::ToolStatus run(abi::ToolContext& ctx) override;
    void save(QJsonObject& o) const override { m_params.toJson(o); }
    void load(const QJsonObject& o) override;
private:
    bool loadFileImage(QString* pErr);   // 20260908 ZJH 按当前 imageFile 准备 m_hoFile：命中缓存直接返回，否则 read_image
    void invalidateCache();              // 20260908 ZJH 路径/来源变了：丢掉缓存与缓存的错误，下一轮重读
    ImageSourceParams   m_params;
    HalconCpp::HImage   m_hoFile;         // 单张图片来源的底图缓存（HImage 是引用计数句柄，拷贝很便宜）
    QString             m_strLoadedPath;  // m_hoFile 对应的展开后路径；空 = 没缓存
    QString             m_strLoadError;   // 非空 = 上次按 m_strLoadedPath 读图失败的原因
};
}
