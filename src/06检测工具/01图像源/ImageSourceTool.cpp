#include "ImageSourceTool.h"
#include "CheckItem.h"
#include "Overlay.h"
#include "PathExpand.h"   // 20260908 ZJH abi::expandEnv：imageFile 里的 ${HALCONEXAMPLES} 等变量读图时才展开
#include <QDir>
#include <QFileInfo>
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
            field("sourceFile", "来源文件", QMetaType::QString),   // 20260908 ZJH 文件/文件夹来源：本轮图的文件名（相机来源为空），追溯用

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
    m_lstFolder.clear();
    m_nFolderIndex = 0;
}

bool ImageSourceTool::prepareImage(HalconCpp::HImage* pImg, QString* pFile, QString* pErr) {
    const QString strPath = abi::expandEnv(m_params.imageFile());
    if (strPath.trimmed().isEmpty()) {
        // 20260908 ZJH 选了文件/文件夹来源却没给路径：与「不存在」区分开，提示直接指向该去哪儿填
        if (pErr) *pErr = QStringLiteral("图片路径未设置：在属性面板「图片路径」里填，或点「浏览…」选");
        return false;
    }

    if (m_params.source() == ImageSourceParams::Source::Folder) {
        // 20260908 ZJH 文件夹回放：目录变了才重扫（每轮 QDir 扫盘太贵）；扫出的自然序列表逐张出、放完对 size 取模循环
        if (strPath != m_strLoadedPath) {
            m_strLoadedPath = strPath;
            m_strLoadError.clear();
            m_nFolderIndex = 0;
            QDir dir(strPath);
            const QStringList lstFilters{QStringLiteral("*.png"), QStringLiteral("*.bmp"), QStringLiteral("*.jpg"),
                                         QStringLiteral("*.jpeg"), QStringLiteral("*.tif"), QStringLiteral("*.tiff")};
            m_lstFolder.clear();
            for (const QString& strName : dir.entryList(lstFilters, QDir::Files, QDir::Name))
                m_lstFolder << dir.absoluteFilePath(strName);   // 自然序（QDir::Name）保证 01、02… 的稳定顺序
            if (m_lstFolder.isEmpty())
                m_strLoadError = QStringLiteral("文件夹没有图片（png/bmp/jpg/tif）：%1").arg(strPath);
        }
        if (!m_strLoadError.isEmpty()) { if (pErr) *pErr = m_strLoadError; return false; }   // 缓存的空目录/扫描失败，每轮同一句
        const QString strFile = m_lstFolder.at(m_nFolderIndex % m_lstFolder.size());
        m_nFolderIndex = (m_nFolderIndex + 1) % m_lstFolder.size();   // 前进一张，放完回第一张
        try {
            pImg->ReadImage(strFile.toStdString().c_str());
        } catch (HalconCpp::HException& e) {
            // 20260908 ZJH 单张读失败不污染列表缓存（下一张可能好）：只本轮报错，不写 m_strLoadError（那是"整个目录用不了"才缓存的）
            if (pErr) *pErr = QStringLiteral("读图失败 %1：%2").arg(strFile, QString::fromUtf8(e.ErrorMessage().Text()));
            return false;
        }
        if (pFile) *pFile = QFileInfo(strFile).fileName();
        return true;
    }

    // 单张图片：路径变才 read_image，读成功缓存到 m_hoFile、失败缓存原因（避免每轮撞不存在的文件）
    if (strPath != m_strLoadedPath) {
        m_strLoadedPath = strPath;
        m_strLoadError.clear();
        m_hoFile = HalconCpp::HImage();
        try {
            m_hoFile.ReadImage(strPath.toStdString().c_str());   // HALCON 26 文件名编码缺省 utf8，与训练链写参考图的用法一致
        } catch (HalconCpp::HException& e) {
            m_strLoadError = QStringLiteral("读图失败 %1：%2").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            m_hoFile = HalconCpp::HImage();
        }
    }
    if (!m_strLoadError.isEmpty()) { if (pErr) *pErr = m_strLoadError; return false; }
    *pImg = m_hoFile;
    if (pFile) *pFile = QFileInfo(strPath).fileName();
    return true;
}

abi::ToolStatus ImageSourceTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    // 20260903 ZJH S1 约定：每轮先清本节点的三个键
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {false});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldItems), {});
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOverlay), {});
    const bool bFromDisk = (m_params.source() != ImageSourceParams::Source::Camera);   // 文件 / 文件夹都从盘上读
    const abi::Frame* pFrame = ctx.frame();
    // 20260908 ZJH 相机来源没帧是坏输入；文件/文件夹来源不看帧——帧只是触发这一轮的节拍，像素从盘上来
    if (!bFromDisk && !pFrame) { ctx.strError = QStringLiteral("no frame"); return abi::ToolStatus::BadInput; }
    QString strSourceFile;   // 20260908 ZJH 本轮上屏的图来自哪个文件（文件/文件夹来源有值，相机为空），写进结果表供追溯
    try {
        HalconCpp::HImage img;
        if (bFromDisk) {
            if (!prepareImage(&img, &strSourceFile, &ctx.strError)) return abi::ToolStatus::Failed;   // 缺文件/空目录/读失败：节点红、原因进 strError，不崩
        } else {
            img = pFrame->hoImage;
        }
        if (m_params.toGray() && img.CountChannels() > 1) img = img.Rgb1ToGray();   // 20260903 ZJH 三通道转灰度；单通道原样引用，不拷贝
        table.setImage(ctx.strNode, QStringLiteral("image"), img);
        table.setScalar(ctx.strNode, QStringLiteral("width"), {static_cast<qlonglong>(img.Width())});
        table.setScalar(ctx.strNode, QStringLiteral("height"), {static_cast<qlonglong>(img.Height())});
        table.setScalar(ctx.strNode, QStringLiteral("sourceFile"), {strSourceFile});   // 20260908 ZJH 相机来源为空串
    } catch (HalconCpp::HException& e) {
        ctx.strError = QString::fromUtf8(e.ErrorMessage().Text());
        return abi::ToolStatus::Failed;
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
    return abi::ToolStatus::Ok;
}
}
