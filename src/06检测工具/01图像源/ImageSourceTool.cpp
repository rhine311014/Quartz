#include "ImageSourceTool.h"
#include "CheckItem.h"
#include "FramePick.h"     // 20261026 ZJH P2-c1：按相机挑帧（与编辑区取样共用）
#include "FastBmpRead.h"   // 20260919 ZJH 8 位灰度 BMP 快路径（用户 09-19「压到 ms 级」）
#include "Overlay.h"
#include "PathExpand.h"   // 20260908 ZJH abi::expandEnv：imageFile 里的 ${HALCONEXAMPLES} 等变量读图时才展开
#include <QDir>
#include <QFileInfo>
#include <QMetaType>
#include <HalconCpp.h>
#include "ToolHelpers.h"   // 20260913 ZJH A4-T1：field/spec/rectOverlay/centerOutsideImage/roiRegion/place*Roi 的唯一出处
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）
namespace quartz::tools {
QVector<abi::FieldDesc> ImageSourceTool::outputFields() const {
    return {field("image", "图像", QMetaType::UnknownType), field("width", "图宽", QMetaType::LongLong, "px"), field("height", "图高", QMetaType::LongLong, "px"),
            field("sourceFile", "来源文件", QMetaType::QString),   // 20260908 ZJH 文件/文件夹来源：本轮图的文件名（相机来源为空），追溯用

            field(abi::kFieldOk, "通过", QMetaType::Bool), listField(abi::kFieldItems, "检查项", QMetaType::QVariantMap), listField(abi::kFieldOverlay, "叠加", QMetaType::QVariantMap)};
}
bool ImageSourceTool::applyParams(const abi::ParamSet& params, QString* pErr) {
    if (!m_params.fromSet(params, pErr)) return false;
    // 20260908 ZJH 参数变了就让缓存失效（来源切换、路径改动、或用户修好了原来读不到的文件再点一次应用）：
    // 只有展开后的路径与缓存的不同才丢——同一张图反复 setParam 别的键（比如 toGray）不该触发重读
    // 20260912 ZJH A1-T1：判据补上**来源类型**。原来只比路径，于是「路径文本一个字没动、只翻来源下拉框」
    // 时缓存被当成还有效，prepareImage 的两个分支各踩一条真实故障：
    //   · 文件 → 文件夹：文件夹分支因 strPath == m_strLoadedPath 跳过重扫，m_lstFolder 还是空的，
    //     而 m_strLoadError 因上一轮单张图读**成功**也是空的，错误早退放行，直接走到
    //     `m_lstFolder.at(m_nFolderIndex % m_lstFolder.size())` —— size() 为 0，**整数除零**。
    //     MSVC 下这是 SEH 而不是 C++ 异常，FlowEngine 的 catch(...) 接不住，工位线程带走整个进程。
    //   · 文件夹 → 文件：文件分支同理跳过 ReadImage，把默认构造的未初始化 m_hoFile 当底图交出去。
    // 两条的根因是同一个：缓存的身份本来就是「来源 + 路径」这一对，只拿路径当键是把另一半丢了
    if (abi::expandEnv(m_params.imageFile()) != m_strLoadedPath || m_params.source() != m_srcLoaded) invalidateCache();
    return true;
}

void ImageSourceTool::load(const QJsonObject& o) {
    m_params.fromJson(o);
    invalidateCache();   // 20260908 ZJH 从方案文件载入等于换了一套参数，与 applyParams 同款处理
}

void ImageSourceTool::invalidateCache() {
    // 20260912 ZJH A1-T1：赋一个默认构造的 HImage 会析构旧句柄（内部走 clear_obj）。默认构造本身不调 HALCON 算子，
    // 但析构会，按 README「所有 HALCON 调用必须 try/catch」的纪律包起来；丢缓存失败没有别的处置办法，
    // 吞掉即可——后面几行照常把路径与列表清空，下一轮必定重读，最坏也只是多留一个句柄到进程结束
    try {
        m_hoFile = HalconCpp::HImage();
    } catch (HalconCpp::HException&) {
    }
    m_strLoadedPath.clear();
    m_strLoadError.clear();
    m_lstFolder.clear();
    m_nFolderIndex = 0;
    // 20260912 ZJH A1-T1：缓存清空的同时把「缓存属于哪个来源」对齐到当前参数。两个调用方（applyParams / load）
    // 都是先更新 m_params 再调本函数，所以这里读到的一定是新值；这样同一组参数连续 apply 两次不会反复失效
    m_srcLoaded = m_params.source();
}

bool ImageSourceTool::prepareImage(HalconCpp::HImage* pImg, QString* pFile, QString* pErr) {
    const QString strPath = abi::expandEnv(m_params.imageFile());
    if (strPath.trimmed().isEmpty()) {
        // 20260908 ZJH 选了文件/文件夹来源却没给路径：与「不存在」区分开，提示直接指向该去哪儿填
        if (pErr) *pErr = QCoreApplication::translate("ImageSourceTool", "图片路径未设置：在属性面板「图片路径」里填，或点「浏览…」选");
        return false;
    }

    if (m_params.source() == ImageSourceParams::Source::Folder) {
        // 20260908 ZJH 文件夹回放：目录变了才重扫（每轮 QDir 扫盘太贵）；扫出的自然序列表逐张出、放完对 size 取模循环
        if (strPath != m_strLoadedPath) {
            m_strLoadedPath = strPath;
            m_strLoadError.clear();
            m_nFolderIndex = 0;
            // 20260916 ZJH 用户 09-16 报的缺陷：「浏览…」选到的是目录里的一张图（imageFile 是文件路径），拿它当目录扫自然一张都没有。
            // 给文件路径就取它所在目录——用户的本意就是"这个文件夹"；目录不存在单独报文，别与"目录里没图"混成一句
            const QFileInfo fiPath(strPath);
            const QString strDirPath = fiPath.isFile() ? fiPath.absolutePath() : strPath;
            QDir dir(strDirPath);
            m_lstFolder.clear();
            if (!dir.exists()) {
                m_strLoadError = QCoreApplication::translate("ImageSourceTool", "文件夹不存在：%1").arg(strDirPath);
            } else {
                // 20260916 ZJH 扩展名自己按小写比：相机软件存的 .BMP / .JPG 原来一张都不算（QDir 的名字过滤区分大小写）
                static const QStringList lstExt{QStringLiteral("png"), QStringLiteral("bmp"), QStringLiteral("jpg"),
                                                QStringLiteral("jpeg"), QStringLiteral("tif"), QStringLiteral("tiff")};
                for (const QFileInfo& fi : dir.entryInfoList(QDir::Files, QDir::Name)) {   // 自然序（QDir::Name）保证 01、02… 的稳定顺序
                    if (lstExt.contains(fi.suffix().toLower())) m_lstFolder << fi.absoluteFilePath();
                }
                if (m_lstFolder.isEmpty())
                    m_strLoadError = QCoreApplication::translate("ImageSourceTool", "文件夹没有图片（png/bmp/jpg/tif）：%1").arg(strDirPath);
            }
        }
        if (!m_strLoadError.isEmpty()) { if (pErr) *pErr = m_strLoadError; return false; }   // 缓存的空目录/扫描失败，每轮同一句
        // 20260912 ZJH A1-T1 纵深防御：空列表绝不能往下走到 `% m_lstFolder.size()` —— 那是**整数除零**，
        // 代价是整个进程（SEH，引擎的 catch(...) 接不住）。上面 applyParams 的来源比对已经堵死了已知的那条路，
        // 但这一层与失效逻辑完全独立：哪天再有别的路径让列表空着走到这儿，最坏也只是本节点 Failed。
        // 正常情况下扫描为空时 m_strLoadError 必然非空、上一行就早退了，所以这条分支不该被走到——
        // 真被走到就说明失效逻辑又漏了一种组合，报文点名「缓存未就绪」而不是照抄「文件夹没有图片」，便于分辨
        if (m_lstFolder.isEmpty()) {
            if (pErr) *pErr = QCoreApplication::translate("ImageSourceTool", "文件夹列表未就绪（缓存未重扫）：%1").arg(strPath);
            return false;
        }
        const QString strFile = m_lstFolder.at(m_nFolderIndex % m_lstFolder.size());
        m_nFolderIndex = (m_nFolderIndex + 1) % m_lstFolder.size();   // 前进一张，放完回第一张
        try {
            // 20260919 ZJH 快路径：8 位灰度 BMP 自己解（20 MP 实测 4.8 ms 对 read_image 的 17.2 ms，
            // 逐像素比对差 0）。不适用或文件有任何可疑之处时它返回 false，照旧走 read_image——
            // 判据与回退理由见 FastBmpRead.h 的头注
            if (!fastReadGrayBmp(strFile, pImg)) pImg->ReadImage(strFile.toStdString().c_str());
        } catch (HalconCpp::HException& e) {
            // 20260908 ZJH 单张读失败不污染列表缓存（下一张可能好）：只本轮报错，不写 m_strLoadError（那是"整个目录用不了"才缓存的）
            if (pErr) *pErr = QCoreApplication::translate("ImageSourceTool", "读图失败 %1：%2").arg(strFile, QString::fromUtf8(e.ErrorMessage().Text()));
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
            // 20260919 ZJH 同 folder 分支的快路径；不适用时回到 read_image
            // （HALCON 26 文件名编码缺省 utf8，与训练链写参考图的用法一致）
            if (!fastReadGrayBmp(strPath, &m_hoFile)) m_hoFile.ReadImage(strPath.toStdString().c_str());
        } catch (HalconCpp::HException& e) {
            m_strLoadError = QCoreApplication::translate("ImageSourceTool", "读图失败 %1：%2").arg(strPath, QString::fromUtf8(e.ErrorMessage().Text()));
            m_hoFile = HalconCpp::HImage();
        }
    }
    if (!m_strLoadError.isEmpty()) { if (pErr) *pErr = m_strLoadError; return false; }
    // 20260912 ZJH A1-T1 纵深防御：缓存里那张图必须真的读进来过。未初始化的 HImage 交出去不会当场报错，
    // 要等到下游 run() 的 CountChannels() 才抛一句与真实原因（缓存没失效）毫无关系的 HALCON 报文。
    // 与上面文件夹分支的空列表判断同一动机：读侧早一步说清楚，好过让错误在三行之外以另一副面孔出现
    if (!m_hoFile.IsInitialized()) {
        if (pErr) *pErr = QCoreApplication::translate("ImageSourceTool", "图片未加载（缓存未重读）：%1").arg(strPath);
        return false;
    }
    *pImg = m_hoFile;
    if (pFile) *pFile = QFileInfo(strPath).fileName();
    return true;
}

abi::ToolStatus ImageSourceTool::run(abi::ToolContext& ctx) {
    abi::ResultTable& table = ctx.table();
    clearStaleOutputImages(table, ctx.strNode, {"image"});   // 20261029 ZJH 审核 P3b1：每轮开头清掉上一轮的输出图（失败早退不留旧图，见 ToolHelpers.h）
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
        bool bWholeGroup = false;   // 20260929 ZJH M9 C6c：整组交下去时不转灰度（N 通道不是 RGB）
        if (bFromDisk) {
            if (!prepareImage(&img, &strSourceFile, &ctx.strError)) return abi::ToolStatus::Failed;   // 缺文件/空目录/读失败：节点红、原因进 strError，不崩
        } else {
            // 20260929 ZJH M9 C6c：多帧采集的组帧（N 帧合成的 N 通道图）按帧序号挑一帧；-1 = 整组原样交下去（多通道，不转灰度）
            // 20261026 ZJH P2-c1（裁定 P2c-4）：多相机工位按「相机」挑这一轮里那台的帧（之后帧组 / 单帧照旧）
            const abi::Frame* pPicked = abi::frameOfCamera(pFrame, m_params.camera());   // 20261026 ZJH 这个图像源那台相机的帧
            if (!pPicked) {   // 20261026 ZJH 这一轮里没有它：配错了相机名（多半）或那台没出图——坏输入、说清
                ctx.strError = QCoreApplication::translate("ImageSourceTool", "这一轮没有相机 %1 的图（这个图像源的「相机」不在工位相机里，或那台没出图）").arg(m_params.camera());
                return abi::ToolStatus::BadInput;   // 20261026 ZJH 节点红、原因进 strError
            }
            pFrame = pPicked;   // 20261026 ZJH 之后的帧组 / 单帧照旧按它
            const int nIndex = m_params.frameIndex();
            if (pFrame->nGroupFrames > 1) {
                if (nIndex >= pFrame->nGroupFrames) {
                    ctx.strError = QCoreApplication::translate("ImageSourceTool", "帧序号 %1 超出这一组的 %2 帧（0 起）").arg(nIndex).arg(pFrame->nGroupFrames);
                    return abi::ToolStatus::BadInput;
                }
                bWholeGroup = nIndex < 0;
                img = bWholeGroup ? pFrame->hoImage : pFrame->hoImage.AccessChannel(nIndex + 1);   // HALCON 通道 1 起
            } else {
                if (nIndex > 0) {   // 单帧上要第 k 帧：多半是工位没配多帧采集，照单帧跑会拿错图
                    ctx.strError = QCoreApplication::translate("ImageSourceTool", "帧序号 %1 只对多帧采集工位有意义：这一帧是单帧（工位没配多帧采集？）").arg(nIndex);
                    return abi::ToolStatus::BadInput;
                }
                img = pFrame->hoImage;
            }
        }
        if (m_params.toGray() && !bWholeGroup && img.CountChannels() > 1) img = img.Rgb1ToGray();   // 20260903 ZJH 三通道转灰度；单通道原样引用，不拷贝
        table.setImage(ctx.strNode, QStringLiteral("image"), img);
        table.setScalar(ctx.strNode, QStringLiteral("width"), {static_cast<qlonglong>(img.Width())});
        table.setScalar(ctx.strNode, QStringLiteral("height"), {static_cast<qlonglong>(img.Height())});
        table.setScalar(ctx.strNode, QStringLiteral("sourceFile"), {strSourceFile});   // 20260908 ZJH 相机来源为空串
    } catch (HalconCpp::HException& e) {
        ctx.strError = halconErrorText(e);   // 20260929 ZJH 讲义精读 P3：原文后补出错的算子名
        return abi::ToolStatus::Failed;
    }
    table.setScalar(ctx.strNode, QLatin1String(abi::kFieldOk), {true});
    return abi::ToolStatus::Ok;
}
}
