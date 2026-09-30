#include "DiskJanitor.h"
#include "CrashGuard.h"   // 20260929 ZJH 规范审查 P0-8：清盘线程装崩溃守卫
#include "Logger.h"
#include "PersistPolicy.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStorageInfo>
#include <algorithm>
#include <chrono>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::app {

namespace {

constexpr qint64 kDayMs = 86400000;
// 20260927 ZJH 启动时今天比上次见到的日期晚这么多天以上，就当时钟前跳处理（评审 v2 R18）。取 10 天而不是 2 天：
// 国庆 / 春节停机一周多是常事，停机回来本来就该按天删；拨表拨错月、拨错年才是要拦的
constexpr int kStartupGapDays = 10;
// 20260927 ZJH 运行中墙钟比单调时钟多走这么多就是跳表（运行中不存在「停机」，差出来的只能是改时间）
constexpr qint64 kRuntimeDriftMs = 2 * kDayMs;

QString verdictDir(bool bOk) { return bOk ? QStringLiteral("OK") : QStringLiteral("NG"); }

// 20260927 ZJH 目录是不是「链」：符号链接或联接点（mklink /J）。Qt 的 NoSymLinks 与 isSymLink 都认不出联接点（评审 v2 R20），
// 必须另问 isJunction——现场常把旧日期目录挪到别的盘再用联接点链回来，钻进去就会删到别的盘上
bool isLinkLike(const QFileInfo& fi) {
    return fi.isSymbolicLink() || fi.isJunction();
}

QString dayOfMs(qint64 nMs) {
    return QDateTime::fromMSecsSinceEpoch(nMs).toString(QStringLiteral("yyyy-MM-dd"));
}

}

QString JanitorBucket::relDir() const {
    return strTree + QLatin1Char('/') + strDay + QLatin1Char('/') + strStationDir + QLatin1Char('/') + verdictDir(bOk);
}

JanitorAction planNext(const QVector<JanitorBucket>& vecBuckets, const QDate& dToday, qint64 nFreeBytes, qint64 nUsedBytes,
                       const JanitorPolicy& policy, const QStringList& lstSkip) {
    JanitorAction none;
    const QString strToday = dToday.toString(QStringLiteral("yyyy-MM-dd"));
    const QString strReplay = QString::fromLatin1(vision::kImageTreeReplay);
    const QString strProd = QString::fromLatin1(vision::kImageTreeProd);
    // 20260927 ZJH 旧 → 新；同一天回放在前、OK 在前（必须丢数据时先丢便宜的），再按工位名——结果确定，用例可断言
    QVector<JanitorBucket> v;
    for (const JanitorBucket& b : vecBuckets) {
        if (b.nFiles > 0 && !lstSkip.contains(b.relDir())) v.push_back(b);
    }
    std::sort(v.begin(), v.end(), [&strReplay](const JanitorBucket& a, const JanitorBucket& b) {
        if (a.strDay != b.strDay) return a.strDay < b.strDay;
        const bool bRa = a.strTree == strReplay, bRb = b.strTree == strReplay;
        if (bRa != bRb) return bRa;
        if (a.bOk != b.bOk) return a.bOk;
        return a.strStationDir < b.strStationDir;
    });
    const auto make = [](JanitorAction::Kind kind, const JanitorBucket& b, qint64 nNeed, const QString& strWhy, bool bNgCap) {
        JanitorAction a;
        a.kind = kind;
        a.bucket = b;
        a.nBytesToFree = nNeed;
        a.strWhy = strWhy;
        a.bNgForCapacity = bNgCap;
        return a;
    };

    // ---- 1. 保留天数（两种模式都做）。「留 N 天」= 今天与之前的 N-1 天；早于它的整桶删 ----
    if (policy.bTrusted && !policy.bRetentionPaused && dToday.isValid()) {
        for (const JanitorBucket& b : v) {
            const QDate d = QDate::fromString(b.strDay, QStringLiteral("yyyy-MM-dd"));
            if (!d.isValid()) continue;
            const qint64 nAge = d.daysTo(dToday);   // 20260927 ZJH 未来日期（时钟回拨时写出来的）是负数，永不按天删
            const int nKeep = b.bOk ? policy.nOkDays : policy.nNgDays;
            if (nKeep > 0 && nAge >= nKeep) return make(JanitorAction::Kind::DeleteBucket, b, 0, QCoreApplication::translate("quartz::app::DiskJanitor", "保留天数"), false);
        }
    }
    // 20260927 ZJH 配置有误：一张都不删（评审 v2 R19）；停存模式：容量与剩余都不删，只关闸
    if (!policy.bTrusted || !policy.bRoll) return none;

    const bool bOverCap = policy.nMaxBytes > 0 && nUsedBytes > policy.nMaxBytes;
    const bool bLowFree = policy.nMinFreeBytes > 0 && nFreeBytes >= 0 && nFreeBytes < policy.nMinFreeBytes;
    if (!bOverCap && !bLowFree) return none;
    const QString strWhy = bOverCap ? QCoreApplication::translate("quartz::app::DiskJanitor", "配额") : QCoreApplication::translate("quartz::app::DiskJanitor", "剩余空间");
    // 20260927 ZJH 要腾多少：容量删到 90%（留余量，不然每写一张都删一次）；剩余补到阈值 +5%
    const qint64 nNeedCap = bOverCap ? nUsedBytes - policy.nMaxBytes / 10 * 9 : 0;
    const qint64 nNeedFree = bLowFree ? policy.nMinFreeBytes + policy.nMinFreeBytes / 20 - nFreeBytes : 0;
    const qint64 nNeed = std::max(nNeedCap, nNeedFree);

    // ---- 2a. 回放子树，今天以前（OK、NG 都算——回放的图本来就是别处拷来的） ----
    for (const JanitorBucket& b : v) {
        if (b.strTree == strReplay && b.strDay < strToday) return make(JanitorAction::Kind::DeleteBucket, b, 0, strWhy, false);
    }
    // ---- 2b. 生产 OK，今天以前 ----
    for (const JanitorBucket& b : v) {
        if (b.strTree == strProd && b.bOk && b.strDay < strToday) return make(JanitorAction::Kind::DeleteBucket, b, 0, strWhy, false);
    }
    // ---- 2c. 今天的回放、今天的生产 OK：只修剪（最旧的文件先删），不整桶删——正在写的就在里面 ----
    for (const JanitorBucket& b : v) {
        if (b.strTree == strReplay && b.strDay == strToday) return make(JanitorAction::Kind::TrimBucket, b, nNeed, strWhy, false);
    }
    for (const JanitorBucket& b : v) {
        if (b.strTree == strProd && b.bOk && b.strDay == strToday) return make(JanitorAction::Kind::TrimBucket, b, nNeed, strWhy, false);
    }
    // ---- 2d. 生产 NG：**只为自己的配额删**（剩余不足可能是别的程序占的，不拿证据去换），且不越过 NG 最少保留天数 ----
    if (bOverCap && dToday.isValid()) {
        for (const JanitorBucket& b : v) {
            if (b.strTree != strProd || b.bOk || b.strDay >= strToday) continue;
            const QDate d = QDate::fromString(b.strDay, QStringLiteral("yyyy-MM-dd"));
            if (d.isValid() && d.daysTo(dToday) >= policy.nNgKeepMinDays) return make(JanitorAction::Kind::DeleteBucket, b, 0, strWhy, true);
        }
    }
    return none;   // 20260927 ZJH 能删的都删了仍不够：交给闸门
}

JanitorGates evaluateGates(const JanitorGates& prev, qint64 nUsedBytes, qint64 nFreeBytes, const JanitorPolicy& policy) {
    JanitorGates g = prev;
    const qint64 nMax = policy.nMaxBytes;
    const qint64 nMin = policy.nMinFreeBytes;
    // 20260927 ZJH 剩余未知（-1：数据根不存在等）不算不足——那种情形由出口另说「数据根不可用」
    const bool bFreeLow = nMin > 0 && nFreeBytes >= 0 && nFreeBytes < nMin;
    const bool bFreeBackOk = nMin <= 0 || nFreeBytes < 0 || nFreeBytes >= nMin + nMin / 20;
    // 20260927 ZJH OK 闸门：超 100% 关、回到 95% 以下才开（回差，免得在阈值上来回开关刷报警）
    if (g.bOkOpen) {
        if ((nMax > 0 && nUsedBytes > nMax) || bFreeLow) g.bOkOpen = false;
    } else if ((nMax <= 0 || nUsedBytes <= nMax / 20 * 19) && bFreeBackOk) {
        g.bOkOpen = true;
    }
    // 20260927 ZJH NG 闸门：给 NG 留 5% 的宽限——OK 先停，NG 多存一会儿（评审 v2 R16）；剩余不足两个一起关
    if (g.bNgOpen) {
        if ((nMax > 0 && nUsedBytes > nMax + nMax / 20) || bFreeLow) g.bNgOpen = false;
    } else if ((nMax <= 0 || nUsedBytes <= nMax) && bFreeBackOk) {
        g.bNgOpen = true;
    }
    if (g.bOkOpen && g.bNgOpen) g.strWhy.clear();
    else g.strWhy = bFreeLow || !bFreeBackOk ? QCoreApplication::translate("quartz::app::DiskJanitor", "剩余不足") : QCoreApplication::translate("quartz::app::DiskJanitor", "配额满");
    return g;
}

CleanupPreview simulateCleanup(QVector<JanitorBucket> vec, const QDate& dToday, qint64 nFreeBytes, const JanitorPolicy& policy) {
    CleanupPreview pv;
    qint64 nUsed = 0;
    for (const JanitorBucket& b : vec) nUsed += b.nBytes;
    qint64 nFree = nFreeBytes;
    for (int nGuard = 0; nGuard < 100000; ++nGuard) {
        const JanitorAction a = planNext(vec, dToday, nFree, nUsed, policy);
        if (a.kind == JanitorAction::Kind::None) break;
        int nIdx = -1;
        for (int i = 0; i < vec.size(); ++i) {
            if (vec[i].relDir() == a.bucket.relDir()) { nIdx = i; break; }
        }
        if (nIdx < 0) break;
        JanitorBucket& b = vec[nIdx];
        qint64 nBytes = b.nBytes;
        qint64 nFiles = b.nFiles;
        if (a.kind == JanitorAction::Kind::TrimBucket && a.nBytesToFree < b.nBytes && b.nBytes > 0) {
            // 20260927 ZJH 修剪：按字节比例折算张数（向上取整——宁可估多，别让人以为删得少）
            nBytes = a.nBytesToFree;
            nFiles = (nBytes * b.nFiles + b.nBytes - 1) / b.nBytes;
        }
        pv.nBytes += nBytes;
        pv.nFiles += static_cast<quint64>(nFiles);
        if (!b.bOk) pv.nNgFiles += static_cast<quint64>(nFiles);
        ++pv.nBuckets;
        if (!pv.lstDays.contains(b.strDay)) pv.lstDays << b.strDay;
        nUsed -= nBytes;
        if (nFree >= 0) nFree += nBytes;
        b.nBytes -= nBytes;
        b.nFiles -= static_cast<int>(nFiles);
        if (b.nBytes <= 0 || b.nFiles <= 0 || nBytes <= 0) vec.remove(nIdx);   // 20260927 ZJH 没删动的也拿掉，防原地打转
    }
    pv.lstDays.sort();
    return pv;
}

CleanupPreview DiskJanitor::previewCleanup(const JanitorPolicy& policyIn) const {
    JanitorPolicy policy = policyIn;
    {
        QMutexLocker locker(&m_mutex);
        policy.bRetentionPaused = m_policy.bRetentionPaused;   // 20260927 ZJH 暂停着就不会按天删，预估也别算
    }
    const qint64 nTotal = m_cfg.fnTotalBytes ? m_cfg.fnTotalBytes() : QStorageInfo(m_cfg.strDataRoot).bytesTotal();
    if (nTotal > 0 && policy.nMinFreeBytes > nTotal / 2) policy.nMinFreeBytes = nTotal / 2;   // 与 runOnce 同一条钳位
    return simulateCleanup(snapshot(), QDateTime::fromMSecsSinceEpoch(nowMs()).date(), freeBytes(), policy);
}

bool DiskJanitor::BucketKey::operator<(const BucketKey& o) const {
    if (strTree != o.strTree) return strTree < o.strTree;
    if (strDay != o.strDay) return strDay < o.strDay;
    if (strStationDir != o.strStationDir) return strStationDir < o.strStationDir;
    return bOk < o.bOk;
}

DiskJanitor::DiskJanitor(const Config& cfg) : m_cfg(cfg) {
    loadClockState();
}

DiskJanitor::~DiskJanitor() { stop(); }

void DiskJanitor::start() {
    if (m_thread.joinable()) return;
    {
        QMutexLocker locker(&m_mutex);
        m_bStop = false;
    }
    m_thread = std::thread([this] { loop(); });
}

void DiskJanitor::stop() {
    if (!m_thread.joinable()) return;
    {
        QMutexLocker locker(&m_mutex);
        m_bStop = true;
    }
    m_cond.wakeAll();
    m_thread.join();
}

void DiskJanitor::setPolicy(const JanitorPolicy& policy) {
    QMutexLocker locker(&m_mutex);
    const bool bPaused = m_policy.bRetentionPaused;   // 20260927 ZJH 暂停态归时钟判断管，对话框改策略不许顺手解除
    m_policy = policy;
    m_policy.bRetentionPaused = bPaused;
    m_bWake = true;
    m_cond.wakeOne();
}

bool DiskJanitor::parseRelPath(const QString& strRelPath, BucketKey* pKey) {
    const QStringList lst = strRelPath.split(QLatin1Char('/'));
    if (lst.size() != 5) return false;
    if (lst[0] != QLatin1String(vision::kImageTreeProd) && lst[0] != QLatin1String(vision::kImageTreeReplay)) return false;
    if (!vision::isDayDirName(lst[1])) return false;
    if (lst[3] != QStringLiteral("OK") && lst[3] != QStringLiteral("NG")) return false;
    pKey->strTree = lst[0];
    pKey->strDay = lst[1];
    pKey->strStationDir = lst[2];
    pKey->bOk = lst[3] == QStringLiteral("OK");
    return true;
}

void DiskJanitor::noteWritten(const QString& strRelPath, qint64 nBytes) {
    BucketKey key;
    if (!parseRelPath(strRelPath, &key)) return;
    QMutexLocker locker(&m_mutex);
    if (m_bScanning) {
        // 20260927 ZJH 扫描进行中：这个桶扫完再单独重扫一次，免得扫描已经数过、这里又加一遍（评审 v2 R21）
        m_setTouchedDuringScan.insert(key);
    } else {
        JanitorBucket& b = m_mapBuckets[key];
        b.strTree = key.strTree;
        b.strDay = key.strDay;
        b.strStationDir = key.strStationDir;
        b.bOk = key.bOk;
        b.nBytes += nBytes;
        ++b.nFiles;
    }
    qint64 nUsed = 0;
    for (const auto& kv : m_mapBuckets) nUsed += kv.second.nBytes;
    // 20260927 ZJH 写满 64 张或已经超配额：叫醒清盘线程（平时 10 s 一轮）
    if (++m_nWritesSinceWake >= 64 || (m_policy.nMaxBytes > 0 && nUsed > m_policy.nMaxBytes)) {
        m_nWritesSinceWake = 0;
        m_bWake = true;
        m_cond.wakeOne();
    }
}

QDate DiskJanitor::retentionToday() const {
    QMutexLocker locker(&m_mutex);
    if (m_policy.bRetentionPaused) return QDate();
    return QDateTime::fromMSecsSinceEpoch(nowMs()).date();
}

void DiskJanitor::resumeRetention() {
    const qint64 nNow = nowMs();
    const QString strToday = dayOfMs(nNow);
    {
        QMutexLocker locker(&m_mutex);
        m_policy.bRetentionPaused = false;
        m_status.bRetentionPaused = false;
        m_status.strPauseWhy.clear();
        m_strLastSeenDay = strToday;
        m_nAnchorWallMs = nNow;
        m_nAnchorSteadyMs = steadyMs();
        m_bWake = true;
        m_cond.wakeOne();
    }
    saveClockState(strToday);
    QZ_LOGI("DiskJanitor", QStringLiteral("已人工确认日期 %1，恢复按天清理").arg(strToday));
}

DiskJanitor::Status DiskJanitor::status() const {
    QMutexLocker locker(&m_mutex);
    Status st = m_status;
    st.nUsedBytes = 0;
    st.nReplayBytes = 0;
    for (const auto& kv : m_mapBuckets) {
        st.nUsedBytes += kv.second.nBytes;
        if (kv.first.strTree == QLatin1String(vision::kImageTreeReplay)) st.nReplayBytes += kv.second.nBytes;
    }
    st.bRetentionPaused = m_policy.bRetentionPaused;
    return st;
}

qint64 DiskJanitor::freeBytes() const {
    if (m_cfg.fnFreeBytes) return m_cfg.fnFreeBytes();
    QStorageInfo si(m_cfg.strDataRoot);
    if (!si.isValid() || !si.isReady()) return -1;
    return si.bytesAvailable();
}

qint64 DiskJanitor::nowMs() const {
    return m_cfg.fnNowMs ? m_cfg.fnNowMs() : QDateTime::currentMSecsSinceEpoch();
}

qint64 DiskJanitor::steadyMs() const {
    if (m_cfg.fnSteadyMs) return m_cfg.fnSteadyMs();
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void DiskJanitor::loadClockState() {
    QFile f(m_cfg.strDataRoot + QStringLiteral("/db/janitor_state.json"));
    if (!f.open(QIODevice::ReadOnly)) return;
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QString strDay = o.value(QStringLiteral("lastSeenDay")).toString();
    if (vision::isDayDirName(strDay)) m_strLastSeenDay = strDay;
}

void DiskJanitor::saveClockState(const QString& strDay) {
    const QString strDir = m_cfg.strDataRoot + QStringLiteral("/db");
    if (!QDir().mkpath(strDir)) return;
    QSaveFile f(strDir + QStringLiteral("/janitor_state.json"));
    if (!f.open(QIODevice::WriteOnly)) return;
    QJsonObject o;
    o.insert(QStringLiteral("lastSeenDay"), strDay);
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    f.commit();
}

void DiskJanitor::checkClock() {
    const qint64 nNow = nowMs();
    const qint64 nSteady = steadyMs();
    const QString strToday = dayOfMs(nNow);
    QString strSave;
    {
        QMutexLocker locker(&m_mutex);
        if (m_nAnchorWallMs == 0) {
            m_nAnchorWallMs = nNow;
            m_nAnchorSteadyMs = nSteady;
            // 20260927 ZJH 启动那一刻：今天比上次见到的日期晚太多 → 当时钟前跳，暂停按天删
            const QDate dLast = QDate::fromString(m_strLastSeenDay, QStringLiteral("yyyy-MM-dd"));
            const QDate dToday = QDate::fromString(strToday, QStringLiteral("yyyy-MM-dd"));
            if (dLast.isValid() && dToday.isValid() && dLast.daysTo(dToday) > kStartupGapDays && !m_policy.bRetentionPaused) {
                m_policy.bRetentionPaused = true;
                m_status.strPauseWhy = QCoreApplication::translate("quartz::app::DiskJanitor", "系统日期 %1 比上次见到的 %2 晚 %3 天（停机超过 %4 天，或者时钟被改过）")
                                           .arg(strToday, m_strLastSeenDay).arg(dLast.daysTo(dToday)).arg(kStartupGapDays);
            }
        } else if (!m_policy.bRetentionPaused) {
            // 20260927 ZJH 运行中：墙钟比单调时钟多走了两天以上——运行中没有「停机」一说，只能是有人改了时间
            const qint64 nDrift = (nNow - m_nAnchorWallMs) - (nSteady - m_nAnchorSteadyMs);
            if (nDrift > kRuntimeDriftMs) {
                m_policy.bRetentionPaused = true;
                m_status.strPauseWhy = QCoreApplication::translate("quartz::app::DiskJanitor", "运行中系统时间往前跳了约 %1 天").arg(nDrift / kDayMs);
            }
        }
        if (m_policy.bRetentionPaused) {
            m_status.bRetentionPaused = true;
        } else if (strToday != m_strLastSeenDay) {
            m_strLastSeenDay = strToday;
            strSave = strToday;   // 20260927 ZJH 一天只落一次盘，锁外写
        }
    }
    if (!strSave.isEmpty()) saveClockState(strSave);
}

bool DiskJanitor::scanBucketDir(const QString& strDir, qint64* pBytes, int* pFiles) const {
    *pBytes = 0;
    *pFiles = 0;
    const QFileInfo fiDir(strDir);
    if (!fiDir.exists() || !fiDir.isDir() || isLinkLike(fiDir)) return false;
    const QFileInfoList lst = QDir(strDir).entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Hidden | QDir::System);
    for (const QFileInfo& fi : lst) {
        if (isLinkLike(fi) || !vision::isPersistImageName(fi.fileName())) continue;   // 20260927 ZJH 只数自己写的
        *pBytes += fi.size();
        ++*pFiles;
    }
    return true;
}

void DiskJanitor::fullScan() {
    {
        QMutexLocker locker(&m_mutex);
        m_bScanning = true;
        m_setTouchedDuringScan.clear();
    }
    std::map<BucketKey, JanitorBucket> mapFresh;
    const QDir::Filters dirFilter = QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks;
    for (const char* pszTree : {vision::kImageTreeReplay, vision::kImageTreeProd}) {
        const QString strTreeDir = m_cfg.strDataRoot + QLatin1Char('/') + QLatin1String(pszTree);
        const QFileInfo fiTree(strTreeDir);
        if (!fiTree.isDir() || isLinkLike(fiTree)) continue;
        // 20260927 ZJH 固定四层逐层列（评审 v2 R20）：不用递归迭代器，每一层都跳过链与不认识的名字
        for (const QFileInfo& fiDay : QDir(strTreeDir).entryInfoList(dirFilter)) {
            if (isLinkLike(fiDay) || !vision::isDayDirName(fiDay.fileName())) continue;
            for (const QFileInfo& fiSt : QDir(fiDay.absoluteFilePath()).entryInfoList(dirFilter)) {
                if (isLinkLike(fiSt)) continue;
                for (bool bOk : {true, false}) {
                    qint64 nBytes = 0;
                    int nFiles = 0;
                    if (!scanBucketDir(fiSt.absoluteFilePath() + QLatin1Char('/') + verdictDir(bOk), &nBytes, &nFiles) || nFiles == 0) continue;
                    BucketKey key{QLatin1String(pszTree), fiDay.fileName(), fiSt.fileName(), bOk};
                    JanitorBucket b;
                    b.strTree = key.strTree;
                    b.strDay = key.strDay;
                    b.strStationDir = key.strStationDir;
                    b.bOk = bOk;
                    b.nBytes = nBytes;
                    b.nFiles = nFiles;
                    mapFresh[key] = b;
                }
            }
        }
    }
    std::set<BucketKey> setTouched;
    {
        QMutexLocker locker(&m_mutex);
        m_mapBuckets.swap(mapFresh);
        setTouched.swap(m_setTouchedDuringScan);
        m_bScanning = false;
        m_nLastFullScanSteadyMs = steadyMs();
        m_status.bScanned = true;
    }
    // 20260927 ZJH 扫描期间被写过的桶：以盘上为准重扫一次（去重，评审 v2 R21）
    for (const BucketKey& key : setTouched) rescanBucket(key);
}

void DiskJanitor::rescanBucket(const BucketKey& key) {
    JanitorBucket b;
    b.strTree = key.strTree;
    b.strDay = key.strDay;
    b.strStationDir = key.strStationDir;
    b.bOk = key.bOk;
    scanBucketDir(m_cfg.strDataRoot + QLatin1Char('/') + b.relDir(), &b.nBytes, &b.nFiles);
    QMutexLocker locker(&m_mutex);
    if (b.nFiles > 0) m_mapBuckets[key] = b;
    else m_mapBuckets.erase(key);
}

QVector<JanitorBucket> DiskJanitor::snapshot() const {
    QMutexLocker locker(&m_mutex);
    QVector<JanitorBucket> v;
    v.reserve(static_cast<int>(m_mapBuckets.size()));
    for (const auto& kv : m_mapBuckets) v.push_back(kv.second);
    return v;
}

void DiskJanitor::executeAction(const JanitorAction& a) {
    const QString strRel = a.bucket.relDir();
    const QString strDir = m_cfg.strDataRoot + QLatin1Char('/') + strRel;
    // 20260927 ZJH 扫描之后到现在，有人可能把某一层换成了联接点——删之前逐层再核一遍，链一概不进
    const QStringList lstLevels = {m_cfg.strDataRoot + QLatin1Char('/') + a.bucket.strTree,
                                   m_cfg.strDataRoot + QLatin1Char('/') + a.bucket.strTree + QLatin1Char('/') + a.bucket.strDay,
                                   m_cfg.strDataRoot + QLatin1Char('/') + a.bucket.strTree + QLatin1Char('/') + a.bucket.strDay
                                       + QLatin1Char('/') + a.bucket.strStationDir,
                                   strDir};
    for (const QString& strLevel : lstLevels) {
        const QFileInfo fi(strLevel);
        if (!fi.isDir() || isLinkLike(fi)) {
            QZ_LOGW("DiskJanitor", QStringLiteral("清盘跳过 %1：%2 不是普通目录（链或已不在）").arg(strRel, strLevel));
            QMutexLocker locker(&m_mutex);
            m_lstStuckBuckets << strRel;
            m_mapBuckets.erase(BucketKey{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk});
            return;
        }
    }
    QFileInfoList lst = QDir(strDir).entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Hidden | QDir::System);
    // 20260927 ZJH 按文件名排 = 按写入时刻排（名字以 HHmmss_zzz 开头、同桶同判定前缀）：最旧的先删
    std::sort(lst.begin(), lst.end(), [](const QFileInfo& x, const QFileInfo& y) { return x.fileName() < y.fileName(); });
    const qint64 nNow = nowMs();
    qint64 nFreed = 0;
    int nFailed = 0;
    QStringList lstDeleted;
    for (const QFileInfo& fi : lst) {
        if (isLinkLike(fi) || !vision::isPersistImageName(fi.fileName())) continue;   // 20260927 ZJH 别人的文件一个不碰
        if (a.kind == JanitorAction::Kind::TrimBucket && nFreed >= a.nBytesToFree) break;
        if (nNow - fi.lastModified().toMSecsSinceEpoch() < m_cfg.nProtectRecentMs) {
            // 20260927 ZJH 太新：可能正在写。修剪是从旧往新删，碰到新的就说明旧的已经删完
            if (a.kind == JanitorAction::Kind::TrimBucket) break;
            continue;
        }
        const qint64 nSize = fi.size();
        if (QFile::remove(fi.absoluteFilePath())) {   // 20260927 ZJH 不改只读属性：删不掉就是删不掉，如实计数
            nFreed += nSize;
            lstDeleted << strRel + QLatin1Char('/') + fi.fileName();
        } else {
            ++nFailed;
        }
    }
    const bool bNg = !a.bucket.bOk;
    {
        QMutexLocker locker(&m_mutex);
        const BucketKey key{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk};
        auto it = m_mapBuckets.find(key);
        if (it != m_mapBuckets.end()) {
            it->second.nBytes -= nFreed;
            it->second.nFiles -= static_cast<int>(lstDeleted.size());
            if (it->second.nFiles <= 0 || it->second.nBytes <= 0) m_mapBuckets.erase(it);
        }
        m_status.nDeletedFiles += static_cast<quint64>(lstDeleted.size());
        m_status.nDeletedBytes += nFreed;
        if (a.bNgForCapacity) m_status.nNgDeletedForCapacity += static_cast<quint64>(lstDeleted.size());
        if (nFailed > 0) {
            m_status.nStuckFiles += static_cast<quint64>(nFailed);
            if (!m_lstStuckBuckets.contains(strRel)) {
                m_lstStuckBuckets << strRel;
                QZ_LOGW("DiskJanitor", QStringLiteral("清盘：%1 有 %2 个文件删不掉（被占用？只读？），稍后再试").arg(strRel).arg(nFailed));
            }
        }
        if (!lstDeleted.isEmpty()) {
            m_status.strLastAction = QCoreApplication::translate("quartz::app::DiskJanitor", "%1：删 %2 的 %3 张（%4 MB）")
                                         .arg(a.strWhy, strRel).arg(lstDeleted.size()).arg(nFreed / 1048576);
        }
    }
    if (!lstDeleted.isEmpty()) {
        QZ_LOGI("DiskJanitor", QStringLiteral("清盘（%1）：%2 删 %3 张 / %4 MB%5").arg(a.strWhy, strRel).arg(lstDeleted.size())
                                   .arg(nFreed / 1048576).arg(bNg && a.bNgForCapacity ? QStringLiteral("（NG，按容量）") : QString()));
        if (m_cfg.fnPurged) m_cfg.fnPurged(lstDeleted);
    }
    // 20260927 ZJH 空目录逐级收掉（rmdir 只删空目录，非空自然失败）；今天与昨天的不收——写图线程可能正要往里写（评审 v2 R21）
    const QDate dDay = QDate::fromString(a.bucket.strDay, QStringLiteral("yyyy-MM-dd"));
    const QDate dToday = QDateTime::fromMSecsSinceEpoch(nNow).date();
    if (dDay.isValid() && dDay.daysTo(dToday) >= 2) {
        QDir().rmdir(lstLevels[3]);
        QDir().rmdir(lstLevels[2]);
        QDir().rmdir(lstLevels[1]);
    }
}

void DiskJanitor::runOnce() {
    checkClock();
    bool bScanned = false;
    {
        QMutexLocker locker(&m_mutex);
        bScanned = m_status.bScanned;
    }
    if (!bScanned) fullScan();
    JanitorPolicy pol;
    {
        QMutexLocker locker(&m_mutex);
        pol = m_policy;
        m_lstStuckBuckets.clear();   // 20260927 ZJH 每轮重新试一次上轮删不掉的
    }
    // 20260927 ZJH 最低剩余钳到卷容量的一半（评审 v2 R19）：填一个比整块盘还大的数，滚动模式会一路删到只剩今天
    const qint64 nTotal = m_cfg.fnTotalBytes ? m_cfg.fnTotalBytes() : QStorageInfo(m_cfg.strDataRoot).bytesTotal();
    if (nTotal > 0 && pol.nMinFreeBytes > nTotal / 2) pol.nMinFreeBytes = nTotal / 2;
    const QDate dToday = QDateTime::fromMSecsSinceEpoch(nowMs()).date();
    QStringList lstSkip;
    bool bRescanned = false;
    for (int nGuard = 0; nGuard < 100000; ++nGuard) {
        const QVector<JanitorBucket> vec = snapshot();
        qint64 nUsed = 0;
        for (const JanitorBucket& b : vec) nUsed += b.nBytes;
        const qint64 nFree = freeBytes();
        // 20260927 ZJH 要按容量删之前，账若是 10 分钟前的就先对一次盘（评审 v2 R21）：有人在资源管理器里手删过一天，
        // 账偏高就会为了「达标」多删同样多的最旧图
        if (!bRescanned && pol.nMaxBytes > 0 && nUsed > pol.nMaxBytes) {
            qint64 nLast = 0;
            {
                QMutexLocker locker(&m_mutex);
                nLast = m_nLastFullScanSteadyMs;
            }
            if (steadyMs() - nLast > m_cfg.nRescanAfterMs) {
                bRescanned = true;
                fullScan();
                continue;
            }
        }
        const JanitorAction a = planNext(vec, dToday, nFree, nUsed, pol, lstSkip);
        if (a.kind == JanitorAction::Kind::None) break;
        const qint64 nBefore = [&] {
            QMutexLocker locker(&m_mutex);
            const auto it = m_mapBuckets.find(BucketKey{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk});
            return it == m_mapBuckets.end() ? qint64(0) : it->second.nBytes;
        }();
        executeAction(a);
        const qint64 nAfter = [&] {
            QMutexLocker locker(&m_mutex);
            const auto it = m_mapBuckets.find(BucketKey{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk});
            return it == m_mapBuckets.end() ? qint64(0) : it->second.nBytes;
        }();
        // 20260927 ZJH 这一步没做完（整桶删还剩文件、修剪没腾够）：本轮不再碰这个桶，免得原地打转
        const bool bDone = a.kind == JanitorAction::Kind::DeleteBucket ? nAfter == 0 : (nBefore - nAfter) >= a.nBytesToFree;
        if (!bDone) lstSkip << a.bucket.relDir();
    }
    // 20260927 ZJH 闸门：删完之后按最新的账与剩余定
    qint64 nUsed = 0;
    for (const JanitorBucket& b : snapshot()) nUsed += b.nBytes;
    const qint64 nFree = freeBytes();
    QMutexLocker locker(&m_mutex);
    const JanitorGates prev = m_status.gates;
    m_status.gates = evaluateGates(prev, nUsed, nFree, pol);
    m_status.nFreeBytes = nFree;
    if (prev.bOkOpen != m_status.gates.bOkOpen || prev.bNgOpen != m_status.gates.bNgOpen) {
        QZ_LOGW("DiskJanitor", QStringLiteral("存图闸门：OK %1 / NG %2%3").arg(m_status.gates.bOkOpen ? QStringLiteral("开") : QStringLiteral("关"),
                                  m_status.gates.bNgOpen ? QStringLiteral("开") : QStringLiteral("关"),
                                  m_status.gates.strWhy.isEmpty() ? QString() : QStringLiteral("（%1）").arg(m_status.gates.strWhy)));
    }
    m_bOkOpen.store(m_status.gates.bOkOpen);
    m_bNgOpen.store(m_status.gates.bNgOpen);
}

void DiskJanitor::scanNow() { fullScan(); }

void DiskJanitor::loop() {
    // 20260929 ZJH 规范审查 P0-8：MSVC 的 set_terminate 按线程生效，本线程原来没装——在这里出事既没 dump 也没遗言
    quartz::foundation::CrashGuard::installForCurrentThread();
    runOnce();   // 20260927 ZJH 起来先扫一遍、跑一轮
    while (true) {
        {
            QMutexLocker locker(&m_mutex);
            if (!m_bStop && !m_bWake) m_cond.wait(&m_mutex, static_cast<unsigned long>(m_cfg.nIntervalMs));
            if (m_bStop) break;
            m_bWake = false;
        }
        runOnce();
    }
}

}
