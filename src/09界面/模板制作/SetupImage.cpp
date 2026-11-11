// 20261101 ZJH P1-1：工位「调机当前图」的规则（见 SetupImage.h 头注）
#include "SetupImage.h"

#include "ImageSet.h"             // imageSetExtensions（图集与图像源文件夹回放认的同一组扩展名）
#include "PathExpand.h"
#include "PeerImageName.h"   // 20261111 ZJH 评审 G1：同组帧（_C<n>）文件名判据，列目录取图与图像源算子同口径           // abi::expandEnv（图像源的 imageFile 读图时才展开 ${VAR}）
#include "StationFrameSource.h"   // vision::frameSourceOf（图从哪来的唯一判定处）

#include <HalconCpp.h>
#include <QCoreApplication>   // 原因文字的翻译
#include <QDir>
#include <QFileInfo>

#include <memory>   // std::make_shared

namespace quartz::ui {

namespace {

// 20261101 ZJH 帧有没有像素（试跑没帧时给的占位帧只有元数据，不算一张图）
bool hasPixels(const abi::FramePtr& p) {
    return p && p->hoImage.IsInitialized();   // 20261101 ZJH 非空且图读进来过
}

// 20261101 ZJH 工位里第一个图像源节点（与 frameSourceOf 同一口径：按节点存储顺序取第一个）；没有给空
const vision::FlowNode* firstImageSource(const vision::StationDef& def) {
    // 20261101 ZJH 逐个节点找类型是图像源的
    const vision::FlowNode* pFirstAny = nullptr;   // 20261111 ZJH 第一个图像源（不论启用与否）
    for (const vision::FlowNode& node : def.flow.nodes) {
        if (node.strType != QLatin1String("ImageSource")) continue;       // 20261111 ZJH 只看图像源
        if (node.bEnabled) return &node;                                  // 20261111 ZJH 第一个「启用的」就是它（同 frameSourceOf：第一个图像源停用时认下一个启用的）
        if (!pFirstAny) pFirstAny = &node;                                // 20261111 ZJH 记下第一个，一个都没启用时退回它
    }
    return pFirstAny;   // 20261111 ZJH 没有启用的：第一个图像源；一个都没有为空
}

// 20261101 ZJH 图像源节点 imageFile 展开 ${VAR} 之后的路径（同图像源工具：读图时才展开、两头空白不算）
QString expandedImageFile(const vision::FlowNode& node) {
    return abi::expandEnv(node.params.value(QStringLiteral("imageFile")).toString()).trimmed();   // 20261101 ZJH 原样存的字符串展开后去空白
}

}   // namespace

// 20261101 ZJH 规则本体：先比两张帧（新的赢），都没有再看图像源是不是读盘的
SetupImage setupImageOf(const vision::StationDef& def, const QString& strEditorStation, const abi::FramePtr& pEditorFrame, const abi::FramePtr& pRunFrame,
                        bool bKeepColor) {
    SetupImage out;   // 20261101 ZJH 缺省没有图
    // 20261101 ZJH 编辑器那帧只在编辑器正看着这个工位时算数（看着别的工位时预览条上是别人的图）
    const bool bEditor = strEditorStation == def.strName && hasPixels(pEditorFrame);
    const bool bRun = hasPixels(pRunFrame);   // 20261101 ZJH 运行画面这个工位格子里有没有图
    // 20261101 ZJH 两张都有：取采集时刻较新的那张（一样新算编辑器的——人正看着它）
    if (bEditor && bRun) {
        const bool bEditorNewer = pEditorFrame->nTsUs >= pRunFrame->nTsUs;            // 20261101 ZJH 编辑器那张不比运行格子旧
        out.pFrame = bEditorNewer ? pEditorFrame : pRunFrame;                          // 20261101 ZJH 交新的那张
        out.eOrigin = bEditorNewer ? SetupImageOrigin::Editor : SetupImageOrigin::RunGrid;   // 20261101 ZJH 记下从哪来
        return out;                                                                    // 20261101 ZJH 有帧就不读盘
    }
    // 20261101 ZJH 只有编辑器那张
    if (bEditor) {
        out.pFrame = pEditorFrame;                  // 20261101 ZJH 就用它
        out.eOrigin = SetupImageOrigin::Editor;     // 20261101 ZJH 来自编辑器
        return out;                                 // 20261101 ZJH 交回
    }
    // 20261101 ZJH 只有运行格子那张
    if (bRun) {
        out.pFrame = pRunFrame;                     // 20261101 ZJH 就用它
        out.eOrigin = SetupImageOrigin::RunGrid;    // 20261101 ZJH 来自运行画面
        return out;                                 // 20261101 ZJH 交回
    }
    // 20261101 ZJH 两张都没有：看图像源是不是读盘的（单张图片 / 图片文件夹）；相机来源 / 装配节拍给空
    const vision::StationFrameSource fs = vision::frameSourceOf(def);   // 20261101 ZJH 图从哪来（唯一判定处）
    if (fs.kind != vision::FrameSourceKind::File && fs.kind != vision::FrameSourceKind::Folder) return out;   // 20261101 ZJH 相机：不开相机、给空
    const vision::FlowNode* pSrc = def.flow.node(fs.strNode);          // 20261101 ZJH 认定来源的那个图像源节点
    if (!pSrc) return out;                                               // 20261101 ZJH 理论上不会（frameSourceOf 刚找到它）：兜底给空
    const QString strPath = expandedImageFile(*pSrc);                    // 20261101 ZJH 展开后的路径
    if (strPath.isEmpty()) {                                             // 20261101 ZJH 选了读盘却没填路径
        // 20261101 ZJH 说清去哪填
        out.strProblem = QCoreApplication::translate("quartz::ui::SetupImage", "图像源「%1」还没填图片路径").arg(fs.strNode);
        return out;   // 20261101 ZJH 没有图
    }
    const QFileInfo fiPath(strPath);   // 20261101 ZJH 路径指着什么
    QStringList lstFiles;              // 20261111 ZJH 候选：按顺序试读，第一张读得出来的就是它（原来只试第一张，读不出就当没有图）
    // 20261101 ZJH 单张图片，或文件夹来源但 imageFile 是其中一张图（同图像源工具：「浏览…」选到的是目录里的一张）：就读它
    if (fs.kind == vision::FrameSourceKind::File || fiPath.isFile()) {
        lstFiles << fiPath.absoluteFilePath();   // 20261101 ZJH 绝对路径
    } else {                                   // 20261101 ZJH 文件夹来源、imageFile 是目录：按名字排下来逐张试
        lstFiles = sourceFolderImages(strPath);   // 20261101 ZJH 目录里的图（同图像源工具的排序）
        if (lstFiles.isEmpty()) {                 // 20261101 ZJH 目录不在或一张图都没有
            // 20261101 ZJH 目录不在与没图分开说
            out.strProblem = fiPath.isDir() ? QCoreApplication::translate("quartz::ui::SetupImage", "文件夹里没有图片（png/bmp/jpg/tif）：%1").arg(strPath)
                                            : QCoreApplication::translate("quartz::ui::SetupImage", "文件夹不存在：%1").arg(strPath);
            return out;   // 20261101 ZJH 没有图
        }
    }
    // 20261111 ZJH 多图像源调机图第 3 件：排第一的读不出别静默当没有图（图像源自己读盘时每跑一次翻一张）——往后找第一张读得出来的
    QString strFirstErr;   // 20261111 ZJH 第一张读不出的原因（一张都读不出时交回它）
    for (const QString& strFile : lstFiles) {
        bool bConverted = false;   // 20261101 ZJH 转没转灰度
        QString strErr;            // 20261101 ZJH 读不出的原因
        // 20261101 ZJH 读成一帧，「转灰度」照图像源节点（与流程里图像源节点的输出一致）
        // 20261102 ZJH 钉图 P1：调用方要原图（编辑器钉调机图）时不转——流程里图像源照参数自己转
        const abi::FramePtr pRead = frameFromImageFile(strFile, !bKeepColor && sourceToGray(def), &bConverted, &strErr);
        if (!pRead) {                                          // 20261111 ZJH 这张读不出：记下第一个原因，试下一张
            if (strFirstErr.isEmpty()) strFirstErr = strErr;   // 20261111 ZJH 只留第一个
            continue;                                          // 20261111 ZJH 下一张
        }
        out.pFrame = pRead;                           // 20261111 ZJH 读到了
        out.eOrigin = SetupImageOrigin::SourceFile;   // 20261101 ZJH 来自图像源自己的图
        out.strFile = strFile;                        // 20261101 ZJH 记下是哪张（来源说明、翻图用）
        out.bConverted = bConverted;                  // 20261101 ZJH 记下转没转灰度
        return out;                                   // 20261101 ZJH 交回
    }
    out.strProblem = strFirstErr;   // 20261111 ZJH 一张读得出的都没有：交回第一张的原因
    return out;                     // 20261111 ZJH 没有图
}

// 20261101 ZJH 目录里的图：QDir::Name 自然序、扩展名按小写认（同图像源工具的文件夹回放）
QStringList sourceFolderImages(const QString& strDir) {
    QStringList lst;                  // 20261101 ZJH 交回的绝对路径
    const QDir dir(strDir);           // 20261101 ZJH 要扫的目录
    if (strDir.isEmpty() || !dir.exists()) return lst;   // 20261101 ZJH 路径空或目录不在：空表
    const QStringList lstExt = imageSetExtensions();      // 20261101 ZJH 认的扩展名（小写）
    // 20261101 ZJH 按名字序列出文件，认得的收进来（扩展名自己按小写比：相机软件存的 .BMP 也算）
    for (const QFileInfo& fi : dir.entryInfoList(QDir::Files, QDir::Name)) {
        // 20261111 ZJH 评审 G1：同组帧（_C<n>）不收——与图像源算子的文件夹回放同口径，调机钉的「第一张」才与运行读的一致
        if (lstExt.contains(fi.suffix().toLower()) && !abi::isPeerImageFileName(fi.fileName())) lst << fi.absoluteFilePath();   // 20261101 ZJH 是图就收
    }
    return lst;   // 20261101 ZJH 交回
}

// 20261101 ZJH 第一个图像源的「转灰度」：缺键按参数缺省（真），没有图像源也按真
bool sourceToGray(const vision::StationDef& def) {
    const vision::FlowNode* pSrc = firstImageSource(def);   // 20261101 ZJH 第一个图像源
    return pSrc ? pSrc->params.value(QStringLiteral("toGray"), true).toBool() : true;   // 20261101 ZJH 有就读它的键，缺键当真
}

// 20261101 ZJH 图像源的文件夹 / 图片所在目录：读盘来源才有；路径是目录就是它，否则取它所在目录
QString sourceImageDir(const vision::StationDef& def) {
    const vision::StationFrameSource fs = vision::frameSourceOf(def);   // 20261101 ZJH 图从哪来
    if (fs.kind != vision::FrameSourceKind::File && fs.kind != vision::FrameSourceKind::Folder) return QString();   // 20261101 ZJH 相机：没有目录
    const vision::FlowNode* pSrc = def.flow.node(fs.strNode);   // 20261101 ZJH 那个图像源节点
    const QString strPath = pSrc ? expandedImageFile(*pSrc) : QString();   // 20261101 ZJH 展开后的路径
    if (strPath.isEmpty()) return QString();                     // 20261101 ZJH 没填：没有目录
    const QFileInfo fi(strPath);                                 // 20261101 ZJH 路径指着什么
    return fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();   // 20261101 ZJH 目录就是它；文件（或还不存在的路径）取所在目录
}

// 20261101 ZJH 读一张盘上的图做成一帧
abi::FramePtr frameFromImageFile(const QString& strFile, bool bToGray, bool* pbConverted, QString* pErr) {
    if (pbConverted) *pbConverted = false;   // 20261101 ZJH 缺省没转
    // 20261101 ZJH 路径空或不是文件：说不存在
    if (strFile.isEmpty() || !QFileInfo(strFile).isFile()) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::SetupImage", "图片不存在：%1").arg(strFile);   // 20261101 ZJH 原因
        return abi::FramePtr();   // 20261101 ZJH 没有图
    }
    HalconCpp::HImage hoImg;   // 20261101 ZJH 读出来的图
    bool bConv = false;        // 20261101 ZJH 这一次转没转
    try {                      // 20261101 ZJH 读图、数通道、转灰度都可能抛 HALCON 异常
        hoImg.ReadImage(strFile.toStdString().c_str());   // 20261101 ZJH 读图（HALCON 文件名编码缺省 utf8，同图像源工具）
        // 20261101 ZJH 多通道且要转灰度：转（同图像源工具 run 里那一句）
        if (bToGray && hoImg.CountChannels().L() > 1) {
            hoImg = hoImg.Rgb1ToGray();   // 20261101 ZJH 三通道转灰度
            bConv = true;                 // 20261101 ZJH 记下转过
        }
    } catch (HalconCpp::HException& e) {   // 20261101 ZJH 读坏了
        // 20261101 ZJH 带上文件与 HALCON 的原文
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::SetupImage", "读图失败 %1：%2").arg(strFile, QString::fromUtf8(e.ErrorMessage().Text()));
        return abi::FramePtr();   // 20261101 ZJH 没有图
    }
    auto pFrame = std::make_shared<abi::Frame>();   // 20261101 ZJH 现做一帧（元数据全缺省：不是相机拍的）
    pFrame->hoImage = hoImg;                        // 20261101 ZJH 像素归它（自己读的，不在池块上）
    if (pbConverted) *pbConverted = bConv;          // 20261101 ZJH 回写转没转
    return pFrame;                                  // 20261101 ZJH 交回（非 const 指针隐式转成只读的 FramePtr）
}

// 20261102 ZJH 钉图 P1：同目录里前后翻（原来写在模板页的 stepImage 里，编辑器的换图按钮也要，挪到这里共用）
QString steppedImageFile(const QString& strFile, int nDelta) {
    if (strFile.isEmpty() || nDelta == 0) return QString();                      // 20261102 ZJH 没有图或没说往哪翻
    const QStringList lst = sourceFolderImages(QFileInfo(strFile).absolutePath());   // 20261102 ZJH 同目录的图（名字序）
    if (lst.isEmpty()) return QString();                                         // 20261102 ZJH 目录没了 / 一张图都没有
    const qsizetype nCount = lst.size();                                         // 20261102 ZJH 张数
    qsizetype nAt = -1;                                                          // 20261102 ZJH 眼前这张在第几（找不到 = −1）
    // 20261102 ZJH 按文件比（QFileInfo 的相等在 Windows 上不分大小写）
    for (qsizetype i = 0; i < nCount; ++i) {
        if (QFileInfo(lst.at(i)) == QFileInfo(strFile)) { nAt = i; break; }       // 20261102 ZJH 找到就停
    }
    if (nAt < 0) return nDelta > 0 ? lst.first() : lst.last();                   // 20261102 ZJH 不在表里：往后从头、往前从尾
    return lst.at(((nAt + nDelta) % nCount + nCount) % nCount);                  // 20261102 ZJH 前后挪，到头循环（取模结果归到非负）
}

}   // namespace quartz::ui
