#include "ImageSourceTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include <QMetaType>
#include <HalconCpp.h>
namespace quartz::tools {
namespace {
abi::FieldDesc field(const char* szName, const char* szDisplay, int nType, const char* szUnit = "", bool bMulti = false) {
    abi::FieldDesc f; f.strName = QLatin1String(szName); f.strDisplay = QString::fromUtf8(szDisplay); f.nType = nType; f.strUnit = QLatin1String(szUnit); f.bMultiRow = bMulti; return f;
}
}
QVector<abi::FieldDesc> ImageSourceTool::outputFields() const {
    return {field("image", "图像", QMetaType::UnknownType), field("width", "图宽", QMetaType::LongLong, "px"), field("height", "图高", QMetaType::LongLong, "px"),
            field(abi::kFieldOk, "通过", QMetaType::Bool), field(abi::kFieldItems, "检查项", QMetaType::QVariantList, "", true), field(abi::kFieldOverlay, "叠加", QMetaType::QVariantList, "", true)};
}
abi::ToolStatus ImageSourceTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    // 20260903 ZJH S1 约定：每轮先清本节点的三个键
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    const abi::Frame* pFrame = ctx.frame();
    if (!pFrame) { ctx.strError = QStringLiteral("no frame"); return abi::ToolStatus::BadInput; }
    try {
        HalconCpp::HImage img = pFrame->hoImage;
        if (m_params.toGray() && img.CountChannels() > 1) img = img.Rgb1ToGray();   // 20260903 ZJH 三通道转灰度；单通道原样引用，不拷贝
        table.setImage(ctx.strNode, QStringLiteral("image"), img);
        table.setScalar(ctx.strNode, QStringLiteral("width"), {static_cast<qlonglong>(img.Width())});
        table.setScalar(ctx.strNode, QStringLiteral("height"), {static_cast<qlonglong>(img.Height())});
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
    return abi::ToolStatus::Ok;
}
}
