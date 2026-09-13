#include "ImageWriter.h"
#include "Logger.h"
#include <QDir>
#include <QFile>
#include <QDateTime>
#include <QFileInfo>
#include <QFileInfoList>
#include <algorithm>
#include <atomic>

namespace quartz::vision {

using namespace HalconCpp;

namespace {

// 20260913 ZJH 支持的格式 → HALCON 的格式名与落盘扩展名。不支持的一律**明确报错**，
// 绝不默默换成 png——现场会以为存了 tiff，实际拿到的是别的东西，追溯时才发现
bool formatOf(const QString& strIn, QString* pHalcon, QString* pExt) {
    const QString s = strIn.trimmed().toLower();
    if (s.isEmpty() || s == QStringLiteral("png"))  { *pHalcon = QStringLiteral("png");  *pExt = QStringLiteral("png");  return true; }
    if (s == QStringLiteral("bmp"))                 { *pHalcon = QStringLiteral("bmp");  *pExt = QStringLiteral("bmp");  return true; }
    if (s == QStringLiteral("tiff") || s == QStringLiteral("tif"))
                                                    { *pHalcon = QStringLiteral("tiff"); *pExt = QStringLiteral("tiff"); return true; }
    if (s == QStringLiteral("jpeg") || s == QStringLiteral("jpg"))
                                                    { *pHalcon = QStringLiteral("jpeg"); *pExt = QStringLiteral("jpeg"); return true; }
    return false;
}

}

class ImageWriter::Impl {
public:
    explicit Impl(const Config& cfg)
        : m_cfg(cfg)
        , m_sink(makeSinkConfig(cfg), [this](const ImageWriteJob& job, QString* pErr) { return writeOne(job, pErr); }) {}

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

    bool writeOne(const ImageWriteJob& job, QString* pErr) {
        const auto fail = [pErr](const QString& str) { if (pErr) *pErr = str; return false; };
        if (job.strPath.isEmpty()) return fail(QStringLiteral("目标路径为空"));

        QString strHalconFmt, strExt;
        if (!formatOf(job.strFormat, &strHalconFmt, &strExt))
            return fail(QStringLiteral("不支持的图像格式：%1").arg(job.strFormat));

        // 20260913 ZJH 只建**直接父目录**，不去递归造整条不存在的路径：父目录建不出来
        // （盘符不存在、无权限）本身就是配置错，应当如实报错而不是悄悄换个地方存
        const QFileInfo fi(job.strPath);
        const QDir dirParent = fi.absoluteDir();
        if (!dirParent.exists() && !QDir().mkpath(dirParent.absolutePath()))
            return fail(QStringLiteral("目标目录建不出来：%1").arg(dirParent.absolutePath()));

        // 20260913 ZJH HALCON 的 write_image 会**自动补扩展名**。若调用方给的路径已经带了同名扩展，
        // 直接传进去会得到 foo.png.png，所以先把它摘掉再交给 HALCON——最终落盘的仍是调用方给的那个路径
        QString strBase = job.strPath;
        const QString strDot = QStringLiteral(".") + strExt;
        if (strBase.endsWith(strDot, Qt::CaseInsensitive)) strBase.chop(strDot.size());

        try {
            // 20260913 ZJH FillColor 必须显式给 HTuple：传裸 0 时有多个重载都能转，MSVC 报 C2666
            // （HALCON C++ 绑定的又一处歧义，与 CLAUDE.md 记的那批同类）
            job.hoImage.WriteImage(HTuple(strHalconFmt.toUtf8().constData()), HTuple(0),
                                   HTuple(strBase.toUtf8().constData()));
        } catch (HException& e) {
            return fail(QStringLiteral("写盘失败：%1").arg(QString::fromUtf8(e.ErrorMessage().Text())));
        }

        const QString strFinal = strBase + strDot;
        const QFileInfo fiOut(strFinal);
        if (!fiOut.exists()) return fail(QStringLiteral("写盘后文件不存在：%1").arg(strFinal));

        enforceQuota(fiOut.size());
        return true;
    }

    // 20260913 ZJH 配额：维护一个**running total**，只有它超过配额时才真去扫目录并删。
    // 删到配额的 90% 为止——留 10% 余量，否则每写一张都会触发一次全目录扫描（几千张图的目录上
    // 那是实打实的开销），而扫描发生在写盘线程上，会拖慢整条出口
    void enforceQuota(qint64 nJustWritten) {
        if (m_cfg.strQuotaDir.isEmpty() || m_cfg.nQuotaBytes <= 0) return;
        m_nDirBytes += nJustWritten;
        if (m_nDirBytes <= m_cfg.nQuotaBytes) return;

        QDir dir(m_cfg.strQuotaDir);
        QFileInfoList lst = dir.entryInfoList(QDir::Files, QDir::NoSort);
        // 20260913 ZJH 按修改时间**从旧到新**排，删的永远是最早那几张。
        // 「删最新」或「随便删」都会让追溯链断在不可预测的地方
        std::sort(lst.begin(), lst.end(), [](const QFileInfo& a, const QFileInfo& b) {
            return a.lastModified() < b.lastModified();
        });
        qint64 nTotal = 0;
        for (const QFileInfo& fi : lst) nTotal += fi.size();

        const qint64 nTarget = m_cfg.nQuotaBytes / 10 * 9;   // 90%，先除后乘避免溢出
        for (const QFileInfo& fi : lst) {
            if (nTotal <= nTarget) break;
            const qint64 nSize = fi.size();
            if (QFile::remove(fi.absoluteFilePath())) {
                nTotal -= nSize;
                ++m_nQuotaDeleted;
            } else {
                QZ_LOGW("ImageWriter", QStringLiteral("配额删除失败（可能正被占用）：%1").arg(fi.absoluteFilePath()));
            }
        }
        m_nDirBytes = nTotal;   // 用扫出来的真值重置，running total 的误差到此清零
    }

    Config                                        m_cfg;
    foundation::AsyncSink<ImageWriteJob>          m_sink;
    qint64                                        m_nDirBytes = 0;      // 只在写盘线程上碰
    std::atomic<quint64>                          m_nQuotaDeleted{0};
};

ImageWriter::ImageWriter(const Config& cfg) : m_pImpl(std::make_unique<Impl>(cfg)) {}
ImageWriter::~ImageWriter() = default;

bool ImageWriter::start() { return m_pImpl->m_sink.start(); }
void ImageWriter::stop() { m_pImpl->m_sink.stop(); }
bool ImageWriter::submit(ImageWriteJob job) { return m_pImpl->m_sink.submit(std::move(job)); }
ImageWriter::Stats ImageWriter::stats() const { return m_pImpl->m_sink.stats(); }
quint64 ImageWriter::quotaDeleted() const { return m_pImpl->m_nQuotaDeleted.load(); }

}
