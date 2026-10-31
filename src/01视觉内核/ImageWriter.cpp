#include "ImageWriter.h"
#include "Logger.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <atomic>   // 20260929 ZJH 16 位图：改存 png 的日志每种原格式只记一次
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

using namespace HalconCpp;  // 20261031 ZJH 本文件大量用 HALCON 类型，省去前缀

namespace {

// 20260927 ZJH ① P0：本格式认可的扩展名（小写、不带点）。第一个是标准扩展名——HALCON 自己补扩展名时补的就是它
// （write_image 文档：'tiff' → *.tif、'jpeg' → *.jpg）。调用方给了其中任何一个都原样用，别的一律补标准扩展名
QStringList acceptedExts(const QString& strExt) {
    if (strExt == QStringLiteral("tif")) return {QStringLiteral("tif"), QStringLiteral("tiff")};  // 20261031 ZJH tiff 认 tif 与 tiff，tif 是标准扩展名
    if (strExt == QStringLiteral("jpg")) return {QStringLiteral("jpg"), QStringLiteral("jpeg")};  // 20261031 ZJH jpeg 认 jpg 与 jpeg，jpg 是标准扩展名
    return {strExt};  // 20261031 ZJH 其余格式只认标准扩展名本身
}

// 20260929 ZJH 16 位图：像素类型（byte / uint2 / real …）；空对象或取不到时返回空串（写盘那一步会如实报错）
QString pixelTypeOf(const HImage& hoImage) {
    try {  // 20261031 ZJH 取像素类型可能抛 HALCON 异常
        // 20261031 ZJH 已初始化的图：取第一个通道的像素类型名
        if (hoImage.IsInitialized()) return QString::fromUtf8(hoImage.GetImageType()[0].S().Text());
    } catch (HException&) {  // 20261031 ZJH 取像素类型失败
        // 取不到：当作不知道
    }
    return QString();  // 20261031 ZJH 未初始化或取不到：返回空串
}

// 20260929 ZJH 16 位图改存 png：每种原格式只记一次（按帧记会刷爆日志；这一步在工位线程与写盘线程上都可能走到，所以用原子）
void noteFallbackOnce(const QString& strLower) {
    static std::atomic_bool s_bBmp{false};  // 20261031 ZJH bmp 是否已记过一次改存日志
    static std::atomic_bool s_bJpeg{false};  // 20261031 ZJH jpeg 是否已记过一次改存日志
    std::atomic_bool& flag = strLower == QStringLiteral("bmp") ? s_bBmp : s_bJpeg;  // 20261031 ZJH 按原格式选用哪个标志
    // 20261031 ZJH 第一次遇到时记一条日志，之后不再记
    if (!flag.exchange(true)) QZ_LOGI("ImageWriter", QStringLiteral("16 位图存不了 %1（只收 8 位），改存 PNG（保留 16 位）").arg(strLower));
}

}

// 20260913 ZJH 支持的格式 → HALCON 的格式名与落盘扩展名。不支持的一律**明确报错**，
// 绝不默默换成 png——现场会以为存了 tiff，实际拿到的是别的东西，追溯时才发现
// 20260927 ZJH ① P0：HC3 原实现把 tiff / jpeg 的扩展名定成 'tiff' / 'jpeg'，而 HALCON 实际落盘的是 .tif / .jpg，
// 写完检查「base.tiff 在不在」必然落空，两种格式整体写不出来（用例只覆盖了 png，没照出来）。质量写法改成 HALCON 的 'jpeg 90'
bool ImageWriter::formatSpec(const QString& strFormat, int nJpegQuality, QString* pHalconFormat, QString* pExt) {
    const QString s = strFormat.trimmed().toLower();  // 20261031 ZJH 去空白、转小写后再比
    // 20261031 ZJH 空串或 png：HALCON 格式与扩展名都是 png
    if (s.isEmpty() || s == QStringLiteral("png")) { *pHalconFormat = QStringLiteral("png"); *pExt = QStringLiteral("png"); return true; }
    // 20261031 ZJH bmp：HALCON 格式与扩展名都是 bmp
    if (s == QStringLiteral("bmp"))                { *pHalconFormat = QStringLiteral("bmp"); *pExt = QStringLiteral("bmp"); return true; }
    if (s == QStringLiteral("tiff") || s == QStringLiteral("tif")) {  // 20261031 ZJH 无压缩 tiff
        *pHalconFormat = QStringLiteral("tiff");                      // 20261031 ZJH HALCON 格式名
        *pExt = QStringLiteral("tif");  // 20261031 ZJH 落盘扩展名用 tif
        return true;                    // 20261031 ZJH 认得这个格式
    }
    // 20260927 ZJH ① P0：无损压缩的 TIFF。实测真 20 MP 图（E 盘）：tiff 44 ms / 19.5 MB，tiff lzw 132 ms / 4.5 MB，
    // png 425 ms / 4.9 MB——要无损又要省盘时它比 png 快三倍多（基准用例 bench20mp）
    if (s == QStringLiteral("tiff lzw") || s == QStringLiteral("tif lzw")) {
        *pHalconFormat = QStringLiteral("tiff lzw");  // 20261031 ZJH HALCON 的 LZW 压缩 tiff 写法
        *pExt = QStringLiteral("tif");                // 20261031 ZJH 扩展名仍是 tif
        return true;  // 20261031 ZJH 认得这个格式
    }
    if (s == QStringLiteral("jpeg") || s == QStringLiteral("jpg")) {  // 20261031 ZJH jpeg：带质量参数
        // 20260927 ZJH 质量越界（<1 或 >100）当「没给」处理，用 HALCON 缺省——钳位属于配置层（StorageConfig），这里只防御
        *pHalconFormat = (nJpegQuality >= 1 && nJpegQuality <= 100) ? QStringLiteral("jpeg %1").arg(nJpegQuality) : QStringLiteral("jpeg");
        *pExt = QStringLiteral("jpg");  // 20261031 ZJH 落盘扩展名用 jpg
        return true;                    // 20261031 ZJH 认得这个格式
    }
    return false;                       // 20261031 ZJH 不认识的格式：如实报不支持
}

// 20261031 ZJH 按图的像素类型定实际能存成的格式，16 位存 bmp 或 jpeg 时改 png
QString ImageWriter::storableFormat(const QString& strFormat, const HImage& hoImage) {
    const QString s = strFormat.trimmed().toLower();  // 20261031 ZJH 统一成小写比较
    // 20260929 ZJH bmp / jpeg 只收 8 位（HALCON write_image 文档：bmp 只收 byte，jpeg 只收 byte / int1）；png 收 byte / uint2
    const bool bEightBitOnly = s == QStringLiteral("bmp") || s == QStringLiteral("jpeg") || s == QStringLiteral("jpg");
    if (!bEightBitOnly || pixelTypeOf(hoImage) != QStringLiteral("uint2")) return strFormat;   // 装得下，或不是 16 位：原样
    noteFallbackOnce(s == QStringLiteral("bmp") ? s : QStringLiteral("jpeg"));                 // 20261031 ZJH 记一次改存日志
    return QStringLiteral("png");  // 20261031 ZJH 改存 png，保留 16 位
}

// 20261031 ZJH 定实际落盘路径：扩展名认可就原样，否则补标准扩展名
QString ImageWriter::finalPathFor(const QString& strPath, const QString& strExt) {
    const QString strSuffix = QFileInfo(strPath).suffix().toLower();  // 20261031 ZJH 调用方路径现有的扩展名
    // 20260927 ZJH 带了本格式认可的扩展名（如 .tiff 之于 tiff）就原样用；没带或带的是别的（如 .png 配 bmp 格式）就补标准扩展名——
    // 后者宁可得到 x.png.bmp 这种一眼看得出不对的名字，也不能让一张 bmp 顶着 .png 的名字躺在盘上
    if (acceptedExts(strExt).contains(strSuffix)) return strPath;
    return strPath + QStringLiteral(".") + strExt;  // 20261031 ZJH 补上标准扩展名
}

// 20261031 ZJH 存图器实现：包一个异步出口，写盘线程上逐张写
class ImageWriter::Impl {
public:
    // 20261031 ZJH 构造：建异步出口，写一张的回调指向 writeOne
    explicit Impl(const Config& cfg)
        : m_sink(makeSinkConfig(cfg), [this](const ImageWriteJob& job, QString* pErr) { return writeOne(job, pErr); }) {
        // 20260927 ZJH 评审（线程线）：停机排空超时放弃的那几张也要回报「没写成」——否则库里的图状态永远停在「已交写」，
        // 追溯时以为有图、打开却是空的
        foundation::AsyncSink<ImageWriteJob>::Hooks hooks;
        // 20261031 ZJH 排空超时放弃的那几张：照样回报没写成
        hooks.fnAbandon = [](ImageWriteJob& job) {
            if (!job.fnDone) return;  // 20261031 ZJH 调用方没要回报：什么都不做
            // 20261031 ZJH 回报失败与原因，路径用调用方原给的
            try { job.fnDone(false, job.strPath, 0, QCoreApplication::translate("ImageWriter", "停机排空超时，放弃未写")); }
            catch (...) { QZ_LOGE("ImageWriter", QStringLiteral("放弃回报抛异常：%1").arg(job.strPath)); }  // 20261031 ZJH 回报方自己抛异常：吞掉记一行
        };
        m_sink.setHooks(hooks);  // 20261031 ZJH 把放弃回调装进异步出口
    }

    // 20261031 ZJH 把存图器配置换成异步出口的配置
    static foundation::AsyncSink<ImageWriteJob>::Config makeSinkConfig(const Config& cfg) {
        foundation::AsyncSink<ImageWriteJob>::Config out;  // 20261031 ZJH 异步出口的配置
        out.nCapacity = cfg.nCapacity;                     // 20261031 ZJH 队列容量
        out.nDrainMs = cfg.nDrainMs;                       // 20261031 ZJH 停机排空上限（毫秒）
        // 20260913 ZJH 存图**必须**用 RejectNewest：每张图都是证据，丢最旧等于把最早那次
        // 出问题的画面悄悄抹掉，而现场最想看的恰恰是它（HC3 设计 §2）
        out.overflow = foundation::SinkOverflow::RejectNewest;
        out.strName = QStringLiteral("ImageWriter");  // 20261031 ZJH 日志与统计里显示的出口名
        return out;  // 20261031 ZJH 返回填好的配置
    }

    // 20260927 ZJH ① P0：写一张并回报。回报（fnDone）放在这一层而不是 AsyncSink 里：成败之外还要带实际落盘路径与字节数
    bool writeOne(const ImageWriteJob& job, QString* pErr) {
        QString strFinal;  // 20261031 ZJH 实际落盘路径
        qint64 nBytes = 0;  // 20261031 ZJH 落盘文件字节数
        QString strErr;     // 20261031 ZJH 失败原因
        const bool bOk = writeFile(job, &strFinal, &nBytes, &strErr);  // 20261031 ZJH 真正写盘
        if (!bOk && pErr) *pErr = strErr;  // 20261031 ZJH 失败时把原因交给异步出口计数
        if (job.fnDone) {                  // 20261031 ZJH 调用方要了回报
            // 20260927 ZJH 回报方抛异常不许让这张图被算成「写失败」，也不许带走写盘线程——吞掉记一行
            try { job.fnDone(bOk, strFinal, bOk ? nBytes : 0, strErr); }
            catch (...) { QZ_LOGE("ImageWriter", QStringLiteral("写完回报抛异常：%1").arg(strFinal)); }  // 20261031 ZJH 回报方抛异常：吞掉记一行
        }
        return bOk;  // 20261031 ZJH 返回这一张是否写成
    }

    // 20261031 ZJH 写一张图：定格式、定路径、建目录、写盘、核文件，失败带原因
    bool writeFile(const ImageWriteJob& job, QString* pFinal, qint64* pBytes, QString* pErr) {
        const auto fail = [pErr](const QString& str) { *pErr = str; return false; };  // 20261031 ZJH 记下失败原因并返回假的小工具
        if (job.strPath.isEmpty()) return fail(QCoreApplication::translate("ImageWriter", "目标路径为空"));  // 20261031 ZJH 路径为空：直接失败

        // 20260929 ZJH 16 位图：先按这张图定实际格式（见 storableFormat；落盘出口已经先定过、这里再兜一次别的调用方）
        const QString strFormat = storableFormat(job.strFormat, job.hoImage);
        QString strHalconFmt, strExt;  // 20261031 ZJH HALCON 格式串与标准扩展名
        if (!formatSpec(strFormat, job.nJpegQuality, &strHalconFmt, &strExt))  // 20261031 ZJH 格式不认识：如实报错
            return fail(QCoreApplication::translate("ImageWriter", "不支持的图像格式：%1").arg(job.strFormat));
        QString strPathIn = job.strPath;  // 20261031 ZJH 准备落盘的路径，可能要去掉原扩展名
        if (strFormat != job.strFormat) {  // 20261031 ZJH 因 16 位改了格式
            // 20260929 ZJH 换了格式：调用方路径若带着原格式的扩展名（x.bmp / x.jpg）就换掉，不叠成 x.bmp.png——这是我们自己的决定，
            // 不是调用方给错了扩展名（那种才补成一眼看得出的双扩展名）
            QString strOrigHalcon, strOrigExt;
            const QString strSuffix = QFileInfo(strPathIn).suffix().toLower();  // 20261031 ZJH 调用方路径带的扩展名
            // 20261031 ZJH 原格式认得、路径带了原格式的扩展名：去掉它，后面补新格式的
            if (formatSpec(job.strFormat, job.nJpegQuality, &strOrigHalcon, &strOrigExt) && !strSuffix.isEmpty()
                && acceptedExts(strOrigExt).contains(strSuffix))
                strPathIn.chop(strSuffix.size() + 1);
        }
        // 20260929 ZJH 其余装不下的组合当场说清——HALCON 的原话「wrong gray value type」现场看不懂：
        // bmp 只收 8 位，jpeg 收 8 位（含有符号），png 收 8 / 16 位，tiff 都收
        const QString strType = pixelTypeOf(job.hoImage);
        if (!strType.isEmpty() && strType != QStringLiteral("byte")) {  // 20261031 ZJH 不是 8 位无符号：核这种格式收不收
            // 20261031 ZJH tiff 都收，jpeg 另收有符号 8 位，png 另收 16 位
            const bool bTypeOk = strHalconFmt.startsWith(QStringLiteral("tiff"))
                                 || (strHalconFmt.startsWith(QStringLiteral("jpeg")) && strType == QStringLiteral("int1"))
                                 || (strHalconFmt == QStringLiteral("png") && strType == QStringLiteral("uint2"));
            if (!bTypeOk)  // 20261031 ZJH 装不下：当场报错并建议改 tiff
                return fail(QCoreApplication::translate("ImageWriter", "格式 %1 存不了像素类型 %2 的图（bmp / jpeg 只收 8 位，png 只收 8 / 16 位）——改用 tiff")
                                .arg(job.strFormat, strType));
        }
        const QString strFinal = finalPathFor(strPathIn, strExt);  // 20261031 ZJH 定实际落盘路径
        *pFinal = strFinal;  // 20261031 ZJH 先交回去，失败时也能报出是哪个文件

        // 20260913 ZJH 只建**直接父目录**，不去递归造整条不存在的路径：父目录建不出来
        // （盘符不存在、无权限）本身就是配置错，应当如实报错而不是悄悄换个地方存
        // 20260927 ZJH ① P0：订正——下面调的 mkpath **是递归建**的（按日期分目录存图正需要它一次建出 日期/工位/OK 三层）。
        // 「盘符不存在、无权限」照样建不出来、照样如实报错，上面那句要防的情形仍然防得住
        const QFileInfo fi(strFinal);
        const QDir dirParent = fi.absoluteDir();  // 20261031 ZJH 落盘文件所在目录
        if (!dirParent.exists() && !QDir().mkpath(dirParent.absolutePath()))  // 20261031 ZJH 目录不在且建不出来：报错
            return fail(QCoreApplication::translate("ImageWriter", "目标目录建不出来：%1").arg(dirParent.absolutePath()));

        // 20260913 ZJH HALCON 的 write_image 会**自动补扩展名**。若调用方给的路径已经带了同名扩展，
        // 直接传进去会得到 foo.png.png，所以先把它摘掉再交给 HALCON——最终落盘的仍是调用方给的那个路径
        // 20260927 ZJH ① P0：上面这条的做法（摘掉再让它补）在 tiff / jpeg 上补回来的是 .tif / .jpg，与检查的 .tiff / .jpeg 对不上。
        // 改为传完整路径；「会不会得到 foo.png.png」由写完之后的兜底改名处理（两种行为都覆盖，用例钉住不留双扩展名文件）
        try {
            // 20260913 ZJH FillColor 必须显式给 HTuple：传裸 0 时有多个重载都能转，MSVC 报 C2666
            // （HALCON C++ 绑定的又一处歧义，与 CLAUDE.md 记的那批同类）
            // 20260927 ZJH ① P0：把**带扩展名**的完整路径交给 HALCON（文档列出的认可扩展名它不会再补），
            // 不再「先摘扩展名、指望它补回来」——那条路在 tiff / jpeg 上补回来的名字与我们以为的不一样
            job.hoImage.WriteImage(HTuple(strHalconFmt.toUtf8().constData()), HTuple(0),
                                   HTuple(strFinal.toUtf8().constData()));
        } catch (HException& e) {  // 20261031 ZJH HALCON 写盘抛异常
            return fail(QCoreApplication::translate("ImageWriter", "写盘失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));  // 20261031 ZJH 带上 HALCON 的原文报写盘失败
        }

        QFileInfo fiOut(strFinal);  // 20261031 ZJH 核文件是否真的落在约定的路径
        if (!fiOut.exists()) {      // 20261031 ZJH 约定路径上没有文件
            // 20260927 ZJH ① P0：兜底——万一 HALCON 仍按自己的习惯补了一次扩展名（x.tif.tif），改回我们定的名字；
            // 两个都不在才算写失败。改名失败同样如实报错，不留一个名字对不上号的文件让库里的路径指空
            const QString strDoubled = strFinal + QStringLiteral(".") + strExt;
            if (QFileInfo::exists(strDoubled)) {  // 20261031 ZJH HALCON 又补了一次扩展名
                if (!QFile::rename(strDoubled, strFinal)) return fail(QCoreApplication::translate("ImageWriter", "写盘后改名失败：%1").arg(strDoubled));  // 20261031 ZJH 改回约定的名字，改不了就报错
                fiOut = QFileInfo(strFinal);      // 20261031 ZJH 改名成功：重新取文件信息
            } else {  // 20261031 ZJH 两个都不在
                return fail(QCoreApplication::translate("ImageWriter", "写盘后文件不存在：%1").arg(strFinal));  // 20261031 ZJH 写盘失败
            }
        }
        *pBytes = fiOut.size();  // 20261031 ZJH 回报实际文件大小
        return true;             // 20261031 ZJH 写成
    }

    foundation::AsyncSink<ImageWriteJob>          m_sink;  // 20261031 ZJH 异步出口：队列加写盘线程
};

ImageWriter::ImageWriter(const Config& cfg) : m_pImpl(std::make_unique<Impl>(cfg)) {}  // 20261031 ZJH 建实现对象
ImageWriter::~ImageWriter() = default;  // 20261031 ZJH 实现对象析构时出口自动排空停线程

bool ImageWriter::start() { return m_pImpl->m_sink.start(); }  // 20261031 ZJH 起写盘线程
void ImageWriter::stop() { m_pImpl->m_sink.stop(); }           // 20261031 ZJH 排空后停线程
bool ImageWriter::submit(ImageWriteJob job) { return m_pImpl->m_sink.submit(std::move(job)); }  // 20261031 ZJH 投递一张，不阻塞，满了返回假
ImageWriter::Stats ImageWriter::stats() const { return m_pImpl->m_sink.stats(); }               // 20261031 ZJH 读统计快照
int ImageWriter::depth() const { return m_pImpl->m_sink.depth(); }  // 20261031 ZJH 队列里还有几张

}
