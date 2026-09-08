#include "ImageSourceTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"   // 20260908 ZJH abi::expandEnv：imageFile 里的 ${HALCONEXAMPLES} 等变量读图时才展开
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
bool ImageSourceTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    if (!m_params.fromSet(params, pErr)) return false;
    // 20260908 ZJH 参数变了就让缓存失效（来源切换、路径改动、或用户修好了原来读不到的文件再点一次应用）：
    // 只有展开后的路径与缓存的不同才丢——同一张图反复 setParam 别的键（比如 toGray）不该触发重读
    if (abi::expandEnv(m_params.imageFile()) != m_strLoadedPath) invalidateCache();
    return true;
}

void ImageSourceTool::load(const QJsonObject& o) {
    m_params.fromJson(o);
    invalidateCache();   // 20260908 ZJH 从方案文件载入等于换了一套参数，与 applyParams 同款处理
}

void ImageSourceTool::invalidateCache() {
    m_hoFile = HalconCpp::HImage();
    m_strLoadedPath.clear();
    m_strLoadError.clear();
}

bool ImageSourceTool::loadFileImage(QString* pErr) {
    const QString strPath = abi::expandEnv(m_params.imageFile());
    if (strPath.trimmed().isEmpty()) {
        // 20260908 ZJH 来源选了单张图片却没给路径：与「文件不存在」区分开，提示直接指向该去哪儿填
        if (pErr) *pErr = QStringLiteral("图片文件未设置：在属性面板「图片文件」里填路径，或点「浏览…」选一张图");
        return false;
    }
    if (strPath == m_strLoadedPath) {   // 缓存命中：成功的直接用，失败的把上次原因原样再报一遍
        if (m_strLoadError.isEmpty()) return true;
        if (pErr) *pErr = m_strLoadError;
        return false;
    }
    // 20260908 ZJH 路径变了：先把缓存标成"这条路径"，再尝试读——失败也记住原因，避免每一轮都去磁盘上撞一次不存在的文件
    m_strLoadedPath = strPath;
    m_strLoadError.clear();
    m_hoFile = HalconCpp::HImage();
    try {
        m_hoFile.ReadImage(strPath.toStdString().c_str());   // HALCON 26 文件名编码缺省 utf8，与训练链写参考图的用法一致
    } catch (HalconCpp::HException& e) {
        m_strLoadError = QStringLiteral("读图失败 %1：%2").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
        m_hoFile = HalconCpp::HImage();
        if (pErr) *pErr = m_strLoadError;
        return false;
    }
    return true;
}

abi::ToolStatus ImageSourceTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    // 20260903 ZJH S1 约定：每轮先清本节点的三个键
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    const bool bFile = (m_params.source() == ImageSourceParams::Source::File);
    const abi::Frame* pFrame = ctx.frame();
    // 20260908 ZJH 相机来源没帧是坏输入；单张图片来源不看帧——帧只是触发这一轮的节拍，像素从文件来
    if (!bFile && !pFrame) { ctx.strError = QStringLiteral("no frame"); return abi::ToolStatus::BadInput; }
    try {
        HalconCpp::HImage img;
        if (bFile) {
            if (!loadFileImage(&ctx.strError)) return abi::ToolStatus::Failed;   // 20260908 ZJH 缺文件/读失败：节点红、原因进 strError，不崩
            img = m_hoFile;
        } else {
            img = pFrame->hoImage;
        }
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
