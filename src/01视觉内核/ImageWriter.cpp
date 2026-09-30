#include "ImageWriter.h"
#include "Logger.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <atomic>   // 20260929 ZJH 16 位图：改存 png 的日志每种原格式只记一次
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

using namespace HalconCpp;

namespace {

// 20260927 ZJH ① P0：本格式认可的扩展名（小写、不带点）。第一个是标准扩展名——HALCON 自己补扩展名时补的就是它
// （write_image 文档：'tiff' → *.tif、'jpeg' → *.jpg）。调用方给了其中任何一个都原样用，别的一律补标准扩展名
QStringList acceptedExts(const QString& strExt) {
    if (strExt == QStringLiteral("tif")) return {QStringLiteral("tif"), QStringLiteral("tiff")};
    if (strExt == QStringLiteral("jpg")) return {QStringLiteral("jpg"), QStringLiteral("jpeg")};
    return {strExt};
}

// 20260929 ZJH 16 位图：像素类型（byte / uint2 / real …）；空对象或取不到时返回空串（写盘那一步会如实报错）
QString pixelTypeOf(const HImage& hoImage) {
    try {
        if (hoImage.IsInitialized()) return QString::fromUtf8(hoImage.GetImageType()[0].S().Text());
    } catch (HException&) {
        // 取不到：当作不知道
    }
    return QString();
}

// 20260929 ZJH 16 位图改存 png：每种原格式只记一次（按帧记会刷爆日志；这一步在工位线程与写盘线程上都可能走到，所以用原子）
void noteFallbackOnce(const QString& strLower) {
    static std::atomic_bool s_bBmp{false};
    static std::atomic_bool s_bJpeg{false};
    std::atomic_bool& flag = strLower == QStringLiteral("bmp") ? s_bBmp : s_bJpeg;
    if (!flag.exchange(true)) QZ_LOGI("ImageWriter", QStringLiteral("16 位图存不了 %1（只收 8 位），改存 PNG（保留 16 位）").arg(strLower));
}

}

// 20260913 ZJH 支持的格式 → HALCON 的格式名与落盘扩展名。不支持的一律**明确报错**，
// 绝不默默换成 png——现场会以为存了 tiff，实际拿到的是别的东西，追溯时才发现
// 20260927 ZJH ① P0：HC3 原实现把 tiff / jpeg 的扩展名定成 'tiff' / 'jpeg'，而 HALCON 实际落盘的是 .tif / .jpg，
// 写完检查「base.tiff 在不在」必然落空，两种格式整体写不出来（用例只覆盖了 png，没照出来）。质量写法改成 HALCON 的 'jpeg 90'
bool ImageWriter::formatSpec(const QString& strFormat, int nJpegQuality, QString* pHalconFormat, QString* pExt) {
    const QString s = strFormat.trimmed().toLower();
    if (s.isEmpty() || s == QStringLiteral("png")) { *pHalconFormat = QStringLiteral("png"); *pExt = QStringLiteral("png"); return true; }
    if (s == QStringLiteral("bmp"))                { *pHalconFormat = QStringLiteral("bmp"); *pExt = QStringLiteral("bmp"); return true; }
    if (s == QStringLiteral("tiff") || s == QStringLiteral("tif")) {
        *pHalconFormat = QStringLiteral("tiff");
        *pExt = QStringLiteral("tif");
        return true;
    }
    // 20260927 ZJH ① P0：无损压缩的 TIFF。实测真 20 MP 图（E 盘）：tiff 44 ms / 19.5 MB，tiff lzw 132 ms / 4.5 MB，
    // png 425 ms / 4.9 MB——要无损又要省盘时它比 png 快三倍多（基准用例 bench20mp）
    if (s == QStringLiteral("tiff lzw") || s == QStringLiteral("tif lzw")) {
        *pHalconFormat = QStringLiteral("tiff lzw");
        *pExt = QStringLiteral("tif");
        return true;
    }
    if (s == QStringLiteral("jpeg") || s == QStringLiteral("jpg")) {
        // 20260927 ZJH 质量越界（<1 或 >100）当「没给」处理，用 HALCON 缺省——钳位属于配置层（StorageConfig），这里只防御
        *pHalconFormat = (nJpegQuality >= 1 && nJpegQuality <= 100) ? QStringLiteral("jpeg %1").arg(nJpegQuality) : QStringLiteral("jpeg");
        *pExt = QStringLiteral("jpg");
        return true;
    }
    return false;
}

QString ImageWriter::storableFormat(const QString& strFormat, const HImage& hoImage) {
    const QString s = strFormat.trimmed().toLower();
    // 20260929 ZJH bmp / jpeg 只收 8 位（HALCON write_image 文档：bmp 只收 byte，jpeg 只收 byte / int1）；png 收 byte / uint2
    const bool bEightBitOnly = s == QStringLiteral("bmp") || s == QStringLiteral("jpeg") || s == QStringLiteral("jpg");
    if (!bEightBitOnly || pixelTypeOf(hoImage) != QStringLiteral("uint2")) return strFormat;   // 装得下，或不是 16 位：原样
    noteFallbackOnce(s == QStringLiteral("bmp") ? s : QStringLiteral("jpeg"));
    return QStringLiteral("png");
}

QString ImageWriter::finalPathFor(const QString& strPath, const QString& strExt) {
    const QString strSuffix = QFileInfo(strPath).suffix().toLower();
    // 20260927 ZJH 带了本格式认可的扩展名（如 .tiff 之于 tiff）就原样用；没带或带的是别的（如 .png 配 bmp 格式）就补标准扩展名——
    // 后者宁可得到 x.png.bmp 这种一眼看得出不对的名字，也不能让一张 bmp 顶着 .png 的名字躺在盘上
    if (acceptedExts(strExt).contains(strSuffix)) return strPath;
    return strPath + QStringLiteral(".") + strExt;
}

class ImageWriter::Impl {
public:
    explicit Impl(const Config& cfg)
        : m_sink(makeSinkConfig(cfg), [this](const ImageWriteJob& job, QString* pErr) { return writeOne(job, pErr); }) {
        // 20260927 ZJH 评审（线程线）：停机排空超时放弃的那几张也要回报「没写成」——否则库里的图状态永远停在「已交写」，
        // 追溯时以为有图、打开却是空的
        foundation::AsyncSink<ImageWriteJob>::Hooks hooks;
        hooks.fnAbandon = [](ImageWriteJob& job) {
            if (!job.fnDone) return;
            try { job.fnDone(false, job.strPath, 0, QCoreApplication::translate("ImageWriter", "停机排空超时，放弃未写")); }
            catch (...) { QZ_LOGE("ImageWriter", QStringLiteral("放弃回报抛异常：%1").arg(job.strPath)); }
        };
        m_sink.setHooks(hooks);
    }

    static foundation::AsyncSink<ImageWriteJob>::Config makeSinkConfig(const Config& cfg) {
        foundation::AsyncSink<ImageWriteJob>::Config out;
        out.nCapacity = cfg.nCapacity;
        out.nDrainMs = cfg.nDrainMs;
        // 20260913 ZJH 存图**必须**用 RejectNewest：每张图都是证据，丢最旧等于把最早那次
        // 出问题的画面悄悄抹掉，而现场最想看的恰恰是它（HC3 设计 §2）
        out.overflow = foundation::SinkOverflow::RejectNewest;
        out.strName = QStringLiteral("ImageWriter");
        return out;
    }

    // 20260927 ZJH ① P0：写一张并回报。回报（fnDone）放在这一层而不是 AsyncSink 里：成败之外还要带实际落盘路径与字节数
    bool writeOne(const ImageWriteJob& job, QString* pErr) {
        QString strFinal;
        qint64 nBytes = 0;
        QString strErr;
        const bool bOk = writeFile(job, &strFinal, &nBytes, &strErr);
        if (!bOk && pErr) *pErr = strErr;
        if (job.fnDone) {
            // 20260927 ZJH 回报方抛异常不许让这张图被算成「写失败」，也不许带走写盘线程——吞掉记一行
            try { job.fnDone(bOk, strFinal, bOk ? nBytes : 0, strErr); }
            catch (...) { QZ_LOGE("ImageWriter", QStringLiteral("写完回报抛异常：%1").arg(strFinal)); }
        }
        return bOk;
    }

    bool writeFile(const ImageWriteJob& job, QString* pFinal, qint64* pBytes, QString* pErr) {
        const auto fail = [pErr](const QString& str) { *pErr = str; return false; };
        if (job.strPath.isEmpty()) return fail(QCoreApplication::translate("ImageWriter", "目标路径为空"));

        // 20260929 ZJH 16 位图：先按这张图定实际格式（见 storableFormat；落盘出口已经先定过、这里再兜一次别的调用方）
        const QString strFormat = storableFormat(job.strFormat, job.hoImage);
        QString strHalconFmt, strExt;
        if (!formatSpec(strFormat, job.nJpegQuality, &strHalconFmt, &strExt))
            return fail(QCoreApplication::translate("ImageWriter", "不支持的图像格式：%1").arg(job.strFormat));
        QString strPathIn = job.strPath;
        if (strFormat != job.strFormat) {
            // 20260929 ZJH 换了格式：调用方路径若带着原格式的扩展名（x.bmp / x.jpg）就换掉，不叠成 x.bmp.png——这是我们自己的决定，
            // 不是调用方给错了扩展名（那种才补成一眼看得出的双扩展名）
            QString strOrigHalcon, strOrigExt;
            const QString strSuffix = QFileInfo(strPathIn).suffix().toLower();
            if (formatSpec(job.strFormat, job.nJpegQuality, &strOrigHalcon, &strOrigExt) && !strSuffix.isEmpty()
                && acceptedExts(strOrigExt).contains(strSuffix))
                strPathIn.chop(strSuffix.size() + 1);
        }
        // 20260929 ZJH 其余装不下的组合当场说清——HALCON 的原话「wrong gray value type」现场看不懂：
        // bmp 只收 8 位，jpeg 收 8 位（含有符号），png 收 8 / 16 位，tiff 都收
        const QString strType = pixelTypeOf(job.hoImage);
        if (!strType.isEmpty() && strType != QStringLiteral("byte")) {
            const bool bTypeOk = strHalconFmt.startsWith(QStringLiteral("tiff"))
                                 || (strHalconFmt.startsWith(QStringLiteral("jpeg")) && strType == QStringLiteral("int1"))
                                 || (strHalconFmt == QStringLiteral("png") && strType == QStringLiteral("uint2"));
            if (!bTypeOk)
                return fail(QCoreApplication::translate("ImageWriter", "格式 %1 存不了像素类型 %2 的图（bmp / jpeg 只收 8 位，png 只收 8 / 16 位）——改用 tiff")
                                .arg(job.strFormat, strType));
        }
        const QString strFinal = finalPathFor(strPathIn, strExt);
        *pFinal = strFinal;

        // 20260913 ZJH 只建**直接父目录**，不去递归造整条不存在的路径：父目录建不出来
        // （盘符不存在、无权限）本身就是配置错，应当如实报错而不是悄悄换个地方存
        // 20260927 ZJH ① P0：订正——下面调的 mkpath **是递归建**的（按日期分目录存图正需要它一次建出 日期/工位/OK 三层）。
        // 「盘符不存在、无权限」照样建不出来、照样如实报错，上面那句要防的情形仍然防得住
        const QFileInfo fi(strFinal);
        const QDir dirParent = fi.absoluteDir();
        if (!dirParent.exists() && !QDir().mkpath(dirParent.absolutePath()))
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
        } catch (HException& e) {
            return fail(QCoreApplication::translate("ImageWriter", "写盘失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }

        QFileInfo fiOut(strFinal);
        if (!fiOut.exists()) {
            // 20260927 ZJH ① P0：兜底——万一 HALCON 仍按自己的习惯补了一次扩展名（x.tif.tif），改回我们定的名字；
            // 两个都不在才算写失败。改名失败同样如实报错，不留一个名字对不上号的文件让库里的路径指空
            const QString strDoubled = strFinal + QStringLiteral(".") + strExt;
            if (QFileInfo::exists(strDoubled)) {
                if (!QFile::rename(strDoubled, strFinal)) return fail(QCoreApplication::translate("ImageWriter", "写盘后改名失败：%1").arg(strDoubled));
                fiOut = QFileInfo(strFinal);
            } else {
                return fail(QCoreApplication::translate("ImageWriter", "写盘后文件不存在：%1").arg(strFinal));
            }
        }
        *pBytes = fiOut.size();
        return true;
    }

    foundation::AsyncSink<ImageWriteJob>          m_sink;
};

ImageWriter::ImageWriter(const Config& cfg) : m_pImpl(std::make_unique<Impl>(cfg)) {}
ImageWriter::~ImageWriter() = default;

bool ImageWriter::start() { return m_pImpl->m_sink.start(); }
void ImageWriter::stop() { m_pImpl->m_sink.stop(); }
bool ImageWriter::submit(ImageWriteJob job) { return m_pImpl->m_sink.submit(std::move(job)); }
ImageWriter::Stats ImageWriter::stats() const { return m_pImpl->m_sink.stats(); }
int ImageWriter::depth() const { return m_pImpl->m_sink.depth(); }

}
