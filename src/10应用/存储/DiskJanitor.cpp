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

constexpr qint64 kDayMs = 86400000;  // 20261031 ZJH 一天的毫秒数
// 20260927 ZJH 启动时今天比上次见到的日期晚这么多天以上，就当时钟前跳处理（评审 v2 R18）。取 10 天而不是 2 天：
// 国庆 / 春节停机一周多是常事，停机回来本来就该按天删；拨表拨错月、拨错年才是要拦的
constexpr int kStartupGapDays = 10;
// 20260927 ZJH 运行中墙钟比单调时钟多走这么多就是跳表（运行中不存在「停机」，差出来的只能是改时间）
constexpr qint64 kRuntimeDriftMs = 2 * kDayMs;

QString verdictDir(bool bOk) { return bOk ? QStringLiteral("OK") : QStringLiteral("NG"); }  // 20261031 ZJH 判定对应的目录名

// 20260927 ZJH 目录是不是「链」：符号链接或联接点（mklink /J）。Qt 的 NoSymLinks 与 isSymLink 都认不出联接点（评审 v2 R20），
// 必须另问 isJunction——现场常把旧日期目录挪到别的盘再用联接点链回来，钻进去就会删到别的盘上
bool isLinkLike(const QFileInfo& fi) {
    return fi.isSymbolicLink() || fi.isJunction();  // 20261031 ZJH 符号链接或联接点都算链
}

// 20261031 ZJH 毫秒时刻换成日期目录名的格式
QString dayOfMs(qint64 nMs) {
    return QDateTime::fromMSecsSinceEpoch(nMs).toString(QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 本地时间的年月日
}

}

// 20261031 ZJH 桶相对数据根的目录：子树、日期、工位、判定四层
QString JanitorBucket::relDir() const {
    return strTree + QLatin1Char('/') + strDay + QLatin1Char('/') + strStationDir + QLatin1Char('/') + verdictDir(bOk);  // 20261031 ZJH 拼出四层路径
}

// 20261031 ZJH 纯函数：按保留天数、容量、剩余空间的先后，挑出下一步要删或修剪的桶
JanitorAction planNext(const QVector<JanitorBucket>& vecBuckets, const QDate& dToday, qint64 nFreeBytes, qint64 nUsedBytes,
                       const JanitorPolicy& policy, const QStringList& lstSkip) {
    JanitorAction none;  // 20261031 ZJH 无事可做时返回的空动作
    const QString strToday = dToday.toString(QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 今天的日期目录名
    const QString strReplay = QString::fromLatin1(vision::kImageTreeReplay);  // 20261031 ZJH 回放子树名
    const QString strProd = QString::fromLatin1(vision::kImageTreeProd);      // 20261031 ZJH 生产子树名
    // 20260927 ZJH 旧 → 新；同一天回放在前、OK 在前（必须丢数据时先丢便宜的），再按工位名——结果确定，用例可断言
    QVector<JanitorBucket> v;
    for (const JanitorBucket& b : vecBuckets) {  // 20261031 ZJH 去掉空桶与本轮已试过删不动的桶
        if (b.nFiles > 0 && !lstSkip.contains(b.relDir())) v.push_back(b);  // 20261031 ZJH 有文件且不在跳过表里才参与
    }
    // 20261031 ZJH 排序：日期旧在前，同一天回放在前、OK 在前，再按工位名
    std::sort(v.begin(), v.end(), [&strReplay](const JanitorBucket& a, const JanitorBucket& b) {
        if (a.strDay != b.strDay) return a.strDay < b.strDay;               // 20261031 ZJH 先比日期
        const bool bRa = a.strTree == strReplay, bRb = b.strTree == strReplay;  // 20261031 ZJH 两个桶各自是不是回放子树
        if (bRa != bRb) return bRa;  // 20261031 ZJH 回放排在生产前
        if (a.bOk != b.bOk) return a.bOk;  // 20261031 ZJH OK 排在 NG 前
        return a.strStationDir < b.strStationDir;  // 20261031 ZJH 最后按工位目录名
    });
    // 20261031 ZJH 组一个动作的小工具：种类、桶、要腾的字节、原因、是否因容量删 NG
    const auto make = [](JanitorAction::Kind kind, const JanitorBucket& b, qint64 nNeed, const QString& strWhy, bool bNgCap) {
        JanitorAction a;  // 20261031 ZJH 待返回的动作
        a.kind = kind;    // 20261031 ZJH 动作种类
        a.bucket = b;     // 20261031 ZJH 要动的桶
        a.nBytesToFree = nNeed;  // 20261031 ZJH 修剪时至少腾出的字节
        a.strWhy = strWhy;       // 20261031 ZJH 原因
        a.bNgForCapacity = bNgCap;  // 20261031 ZJH 是否因容量删了 NG
        return a;                   // 20261031 ZJH 返回组好的动作
    };

    // ---- 1. 保留天数（两种模式都做）。「留 N 天」= 今天与之前的 N-1 天；早于它的整桶删 ----
    if (policy.bTrusted && !policy.bRetentionPaused && dToday.isValid()) {
        for (const JanitorBucket& b : v) {          // 20261031 ZJH 从最旧的桶看起
            const QDate d = QDate::fromString(b.strDay, QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 桶的日期
            if (!d.isValid()) continue;             // 20261031 ZJH 日期名认不出：跳过
            const qint64 nAge = d.daysTo(dToday);   // 20260927 ZJH 未来日期（时钟回拨时写出来的）是负数，永不按天删
            const int nKeep = b.bOk ? policy.nOkDays : policy.nNgDays;                  // 20261031 ZJH 按判定取保留天数
            if (nKeep > 0 && nAge >= nKeep) return make(JanitorAction::Kind::DeleteBucket, b, 0, QCoreApplication::translate("quartz::app::DiskJanitor", "保留天数"), false);  // 20261031 ZJH 设了天数且已超期：整桶删
        }
    }
    // 20260927 ZJH 配置有误：一张都不删（评审 v2 R19）；停存模式：容量与剩余都不删，只关闸
    if (!policy.bTrusted || !policy.bRoll) return none;

    const bool bOverCap = policy.nMaxBytes > 0 && nUsedBytes > policy.nMaxBytes;  // 20261031 ZJH 已用超过容量上限
    const bool bLowFree = policy.nMinFreeBytes > 0 && nFreeBytes >= 0 && nFreeBytes < policy.nMinFreeBytes;  // 20261031 ZJH 剩余已知且低于下限
    if (!bOverCap && !bLowFree) return none;  // 20261031 ZJH 两者都不缺：不用再删
    const QString strWhy = bOverCap ? QCoreApplication::translate("quartz::app::DiskJanitor", "配额") : QCoreApplication::translate("quartz::app::DiskJanitor", "剩余空间");  // 20261031 ZJH 原因：超配额优先
    // 20260927 ZJH 要腾多少：容量删到 90%（留余量，不然每写一张都删一次）；剩余补到阈值 +5%
    const qint64 nNeedCap = bOverCap ? nUsedBytes - policy.nMaxBytes / 10 * 9 : 0;
    const qint64 nNeedFree = bLowFree ? policy.nMinFreeBytes + policy.nMinFreeBytes / 20 - nFreeBytes : 0;  // 20261031 ZJH 剩余不足时要补到阈值再多 5%
    const qint64 nNeed = std::max(nNeedCap, nNeedFree);  // 20261031 ZJH 取两者中要腾得多的

    // ---- 2a. 回放子树，今天以前（OK、NG 都算——回放的图本来就是别处拷来的） ----
    for (const JanitorBucket& b : v) {                   // 20261031 ZJH 第一优先：今天以前的回放桶
        if (b.strTree == strReplay && b.strDay < strToday) return make(JanitorAction::Kind::DeleteBucket, b, 0, strWhy, false);  // 20261031 ZJH 找到就整桶删
    }
    // ---- 2b. 生产 OK，今天以前 ----
    for (const JanitorBucket& b : v) {  // 20261031 ZJH 第二优先：今天以前的生产 OK 桶
        if (b.strTree == strProd && b.bOk && b.strDay < strToday) return make(JanitorAction::Kind::DeleteBucket, b, 0, strWhy, false);  // 20261031 ZJH 找到就整桶删
    }
    // ---- 2c. 今天的回放、今天的生产 OK：只修剪（最旧的文件先删），不整桶删——正在写的就在里面 ----
    for (const JanitorBucket& b : v) {  // 20261031 ZJH 第三优先：今天的回放桶
        if (b.strTree == strReplay && b.strDay == strToday) return make(JanitorAction::Kind::TrimBucket, b, nNeed, strWhy, false);  // 20261031 ZJH 只修剪，腾够 nNeed 为止
    }
    for (const JanitorBucket& b : v) {  // 20261031 ZJH 第四优先：今天的生产 OK 桶
        if (b.strTree == strProd && b.bOk && b.strDay == strToday) return make(JanitorAction::Kind::TrimBucket, b, nNeed, strWhy, false);  // 20261031 ZJH 只修剪，腾够 nNeed 为止
    }
    // ---- 2d. 生产 NG：**只为自己的配额删**（剩余不足可能是别的程序占的，不拿证据去换），且不越过 NG 最少保留天数 ----
    if (bOverCap && dToday.isValid()) {
        for (const JanitorBucket& b : v) {  // 20261031 ZJH 从最旧的看起
            if (b.strTree != strProd || b.bOk || b.strDay >= strToday) continue;  // 20261031 ZJH 只看今天以前的生产 NG 桶
            const QDate d = QDate::fromString(b.strDay, QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 桶的日期
            if (d.isValid() && d.daysTo(dToday) >= policy.nNgKeepMinDays) return make(JanitorAction::Kind::DeleteBucket, b, 0, strWhy, true);  // 20261031 ZJH 超过 NG 最少保留天数才整桶删，记成因容量删 NG
        }
    }
    return none;   // 20260927 ZJH 能删的都删了仍不够：交给闸门
}

// 20261031 ZJH 纯函数：在上一次闸门状态上按回差算新的 OK / NG 闸门
JanitorGates evaluateGates(const JanitorGates& prev, qint64 nUsedBytes, qint64 nFreeBytes, const JanitorPolicy& policy) {
    JanitorGates g = prev;  // 20261031 ZJH 从上一次的状态出发
    const qint64 nMax = policy.nMaxBytes;  // 20261031 ZJH 容量上限
    const qint64 nMin = policy.nMinFreeBytes;  // 20261031 ZJH 最低剩余
    // 20260927 ZJH 剩余未知（-1：数据根不存在等）不算不足——那种情形由出口另说「数据根不可用」
    const bool bFreeLow = nMin > 0 && nFreeBytes >= 0 && nFreeBytes < nMin;
    const bool bFreeBackOk = nMin <= 0 || nFreeBytes < 0 || nFreeBytes >= nMin + nMin / 20;  // 20261031 ZJH 剩余回到阈值加 5% 以上，或未知、不查
    // 20260927 ZJH OK 闸门：超 100% 关、回到 95% 以下才开（回差，免得在阈值上来回开关刷报警）
    if (g.bOkOpen) {
        if ((nMax > 0 && nUsedBytes > nMax) || bFreeLow) g.bOkOpen = false;                  // 20261031 ZJH 开着：超容量或剩余不足就关
    } else if ((nMax <= 0 || nUsedBytes <= nMax / 20 * 19) && bFreeBackOk) {                 // 20261031 ZJH 关着：回到容量 95% 以下且剩余恢复才开
        g.bOkOpen = true;  // 20261031 ZJH 重新打开 OK 闸
    }
    // 20260927 ZJH NG 闸门：给 NG 留 5% 的宽限——OK 先停，NG 多存一会儿（评审 v2 R16）；剩余不足两个一起关
    if (g.bNgOpen) {
        if ((nMax > 0 && nUsedBytes > nMax + nMax / 20) || bFreeLow) g.bNgOpen = false;  // 20261031 ZJH 开着：超容量 105% 或剩余不足就关
    } else if ((nMax <= 0 || nUsedBytes <= nMax) && bFreeBackOk) {                       // 20261031 ZJH 关着：回到容量 100% 以下且剩余恢复才开
        g.bNgOpen = true;  // 20261031 ZJH 重新打开 NG 闸
    }
    if (g.bOkOpen && g.bNgOpen) g.strWhy.clear();  // 20261031 ZJH 两个都开着：清掉原因
    else g.strWhy = bFreeLow || !bFreeBackOk ? QCoreApplication::translate("quartz::app::DiskJanitor", "剩余不足") : QCoreApplication::translate("quartz::app::DiskJanitor", "配额满");  // 20261031 ZJH 有闸关着：剩余问题优先说剩余不足，否则是配额满
    return g;  // 20261031 ZJH 返回新闸门
}

// 20261031 ZJH 在桶清单副本上反复问 planNext 并「执行」，累计会删多少
CleanupPreview simulateCleanup(QVector<JanitorBucket> vec, const QDate& dToday, qint64 nFreeBytes, const JanitorPolicy& policy) {
    CleanupPreview pv;  // 20261031 ZJH 待返回的预估
    qint64 nUsed = 0;   // 20261031 ZJH 当前已用字节
    for (const JanitorBucket& b : vec) nUsed += b.nBytes;  // 20261031 ZJH 按桶累加
    qint64 nFree = nFreeBytes;  // 20261031 ZJH 当前剩余，模拟删除后随之增加
    for (int nGuard = 0; nGuard < 100000; ++nGuard) {      // 20261031 ZJH 循环上限防死循环，planNext 说无事可做就停
        const JanitorAction a = planNext(vec, dToday, nFree, nUsed, policy);  // 20261031 ZJH 问下一步
        if (a.kind == JanitorAction::Kind::None) break;                       // 20261031 ZJH 无事可做：结束
        int nIdx = -1;  // 20261031 ZJH 动作桶在副本里的下标
        for (int i = 0; i < vec.size(); ++i) {  // 20261031 ZJH 按目录找到这个桶
            if (vec[i].relDir() == a.bucket.relDir()) { nIdx = i; break; }    // 20261031 ZJH 找到就记下标并停
        }
        if (nIdx < 0) break;                    // 20261031 ZJH 找不到：结束
        JanitorBucket& b = vec[nIdx];           // 20261031 ZJH 要动的桶（副本里的）
        qint64 nBytes = b.nBytes;               // 20261031 ZJH 缺省整桶删：全部字节
        qint64 nFiles = b.nFiles;               // 20261031 ZJH 缺省整桶删：全部张数
        if (a.kind == JanitorAction::Kind::TrimBucket && a.nBytesToFree < b.nBytes && b.nBytes > 0) {  // 20261031 ZJH 修剪且腾的比桶小：只算一部分
            // 20260927 ZJH 修剪：按字节比例折算张数（向上取整——宁可估多，别让人以为删得少）
            nBytes = a.nBytesToFree;
            nFiles = (nBytes * b.nFiles + b.nBytes - 1) / b.nBytes;  // 20261031 ZJH 按字节比例折算张数，向上取整
        }
        pv.nBytes += nBytes;  // 20261031 ZJH 累计字节
        pv.nFiles += static_cast<quint64>(nFiles);                   // 20261031 ZJH 累计张数
        if (!b.bOk) pv.nNgFiles += static_cast<quint64>(nFiles);     // 20261031 ZJH NG 桶另计 NG 张数
        ++pv.nBuckets;        // 20261031 ZJH 涉及的桶数
        if (!pv.lstDays.contains(b.strDay)) pv.lstDays << b.strDay;  // 20261031 ZJH 记下涉及的日期，去重
        nUsed -= nBytes;      // 20261031 ZJH 已用减掉删的
        if (nFree >= 0) nFree += nBytes;  // 20261031 ZJH 剩余已知才加回删的
        b.nBytes -= nBytes;               // 20261031 ZJH 副本里扣掉字节
        b.nFiles -= static_cast<int>(nFiles);  // 20261031 ZJH 副本里扣掉张数
        if (b.nBytes <= 0 || b.nFiles <= 0 || nBytes <= 0) vec.remove(nIdx);   // 20260927 ZJH 没删动的也拿掉，防原地打转
    }
    pv.lstDays.sort();  // 20261031 ZJH 日期升序
    return pv;          // 20261031 ZJH 返回预估
}

// 20261031 ZJH 按给定策略预估下一轮清理，暂停态与剩余下限钳位都与实际一致
CleanupPreview DiskJanitor::previewCleanup(const JanitorPolicy& policyIn) const {
    JanitorPolicy policy = policyIn;  // 20261031 ZJH 拷一份策略，下面要改
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护策略
        policy.bRetentionPaused = m_policy.bRetentionPaused;   // 20260927 ZJH 暂停着就不会按天删，预估也别算
    }
    const qint64 nTotal = m_cfg.fnTotalBytes ? m_cfg.fnTotalBytes() : QStorageInfo(m_cfg.strDataRoot).bytesTotal();  // 20261031 ZJH 卷总容量，可由用例注入
    if (nTotal > 0 && policy.nMinFreeBytes > nTotal / 2) policy.nMinFreeBytes = nTotal / 2;   // 与 runOnce 同一条钳位
    return simulateCleanup(snapshot(), QDateTime::fromMSecsSinceEpoch(nowMs()).date(), freeBytes(), policy);         // 20261031 ZJH 用当前桶账、今天与剩余空间模拟
}

// 20261031 ZJH 桶键排序：子树、日期、工位目录、判定依次比较
bool DiskJanitor::BucketKey::operator<(const BucketKey& o) const {
    if (strTree != o.strTree) return strTree < o.strTree;  // 20261031 ZJH 先比子树
    if (strDay != o.strDay) return strDay < o.strDay;      // 20261031 ZJH 再比日期
    if (strStationDir != o.strStationDir) return strStationDir < o.strStationDir;  // 20261031 ZJH 再比工位目录
    return bOk < o.bOk;  // 20261031 ZJH 最后比判定
}

// 20261031 ZJH 构造：记下配置，读回上次见到的日期
DiskJanitor::DiskJanitor(const Config& cfg) : m_cfg(cfg) {
    loadClockState();  // 20261031 ZJH 时钟前跳识别要用上次见到的日期
}

DiskJanitor::~DiskJanitor() { stop(); }  // 20261031 ZJH 析构兜底停线程

// 20261031 ZJH 起清盘线程
void DiskJanitor::start() {
    if (m_thread.joinable()) return;     // 20261031 ZJH 已在跑：不重复起
    {
        QMutexLocker locker(&m_mutex);   // 20261031 ZJH 护停止标志
        m_bStop = false;                 // 20261031 ZJH 清掉上次的停止要求
    }
    m_thread = std::thread([this] { loop(); });  // 20261031 ZJH 线程体就是主循环
}

// 20261031 ZJH 停清盘线程并等它退出
void DiskJanitor::stop() {
    if (!m_thread.joinable()) return;  // 20261031 ZJH 没起：不用停
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护停止标志
        m_bStop = true;                 // 20261031 ZJH 要求线程退出
    }
    m_cond.wakeAll();                   // 20261031 ZJH 叫醒正在等的线程
    m_thread.join();                    // 20261031 ZJH 等它跑完当前一轮退出
}

// 20261031 ZJH 换清盘策略，保留暂停态，并立即跑一轮
void DiskJanitor::setPolicy(const JanitorPolicy& policy) {
    QMutexLocker locker(&m_mutex);                    // 20261031 ZJH 护策略
    const bool bPaused = m_policy.bRetentionPaused;   // 20260927 ZJH 暂停态归时钟判断管，对话框改策略不许顺手解除
    m_policy = policy;  // 20261031 ZJH 整份换新策略
    m_policy.bRetentionPaused = bPaused;              // 20261031 ZJH 暂停态还原成换之前的
    m_bWake = true;     // 20261031 ZJH 要求马上跑一轮
    m_cond.wakeOne();   // 20261031 ZJH 叫醒清盘线程
}

// 20261031 ZJH 把「子树/日期/工位/判定/文件名」拆成桶键，格式不对返回假
bool DiskJanitor::parseRelPath(const QString& strRelPath, BucketKey* pKey) {
    const QStringList lst = strRelPath.split(QLatin1Char('/'));  // 20261031 ZJH 按斜杠拆
    if (lst.size() != 5) return false;  // 20261031 ZJH 必须正好五段
    if (lst[0] != QLatin1String(vision::kImageTreeProd) && lst[0] != QLatin1String(vision::kImageTreeReplay)) return false;  // 20261031 ZJH 第一段必须是生产或回放子树
    if (!vision::isDayDirName(lst[1])) return false;             // 20261031 ZJH 第二段必须是日期目录名
    if (lst[3] != QStringLiteral("OK") && lst[3] != QStringLiteral("NG")) return false;  // 20261031 ZJH 第四段必须是 OK 或 NG
    pKey->strTree = lst[0];  // 20261031 ZJH 子树
    pKey->strDay = lst[1];   // 20261031 ZJH 日期
    pKey->strStationDir = lst[2];  // 20261031 ZJH 工位目录
    pKey->bOk = lst[3] == QStringLiteral("OK");  // 20261031 ZJH 判定
    return true;                   // 20261031 ZJH 拆成功
}

// 20261031 ZJH 写图线程写完一张时记账，必要时唤醒清盘线程
void DiskJanitor::noteWritten(const QString& strRelPath, qint64 nBytes) {
    BucketKey key;  // 20261031 ZJH 这张图的桶键
    if (!parseRelPath(strRelPath, &key)) return;  // 20261031 ZJH 路径认不出：不记账
    QMutexLocker locker(&m_mutex);                // 20261031 ZJH 护桶账
    if (m_bScanning) {  // 20261031 ZJH 正在全量扫描
        // 20260927 ZJH 扫描进行中：这个桶扫完再单独重扫一次，免得扫描已经数过、这里又加一遍（评审 v2 R21）
        m_setTouchedDuringScan.insert(key);
    } else {            // 20261031 ZJH 平时：直接加进桶账
        JanitorBucket& b = m_mapBuckets[key];  // 20261031 ZJH 取桶，没有就新建
        b.strTree = key.strTree;               // 20261031 ZJH 子树
        b.strDay = key.strDay;                 // 20261031 ZJH 日期
        b.strStationDir = key.strStationDir;   // 20261031 ZJH 工位目录
        b.bOk = key.bOk;                       // 20261031 ZJH 判定
        b.nBytes += nBytes;                    // 20261031 ZJH 加上字节
        ++b.nFiles;  // 20261031 ZJH 张数加 1
    }
    qint64 nUsed = 0;  // 20261031 ZJH 当前总占用
    for (const auto& kv : m_mapBuckets) nUsed += kv.second.nBytes;  // 20261031 ZJH 按桶累加
    // 20260927 ZJH 写满 64 张或已经超配额：叫醒清盘线程（平时 10 s 一轮）
    if (++m_nWritesSinceWake >= 64 || (m_policy.nMaxBytes > 0 && nUsed > m_policy.nMaxBytes)) {
        m_nWritesSinceWake = 0;  // 20261031 ZJH 计数重新开始
        m_bWake = true;          // 20261031 ZJH 要求马上跑一轮
        m_cond.wakeOne();        // 20261031 ZJH 叫醒清盘线程
    }
}

// 20261031 ZJH 按天删用的今天，暂停时为无效日期
QDate DiskJanitor::retentionToday() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护策略
    if (m_policy.bRetentionPaused) return QDate();  // 20261031 ZJH 暂停中：无效日期，写库修剪也跟着停
    return QDateTime::fromMSecsSinceEpoch(nowMs()).date();  // 20261031 ZJH 当前墙钟的日期
}

// 20261031 ZJH 人工确认日期后恢复按天删：以此刻为新的锚点
void DiskJanitor::resumeRetention() {
    const qint64 nNow = nowMs();  // 20261031 ZJH 此刻墙钟
    const QString strToday = dayOfMs(nNow);  // 20261031 ZJH 今天的日期名
    {
        QMutexLocker locker(&m_mutex);       // 20261031 ZJH 护策略与状态
        m_policy.bRetentionPaused = false;   // 20261031 ZJH 解除暂停
        m_status.bRetentionPaused = false;   // 20261031 ZJH 状态里也解除
        m_status.strPauseWhy.clear();        // 20261031 ZJH 清掉暂停原因
        m_strLastSeenDay = strToday;         // 20261031 ZJH 以今天为上次见到的日期
        m_nAnchorWallMs = nNow;              // 20261031 ZJH 重设墙钟锚点
        m_nAnchorSteadyMs = steadyMs();      // 20261031 ZJH 重设单调时钟锚点
        m_bWake = true;                      // 20261031 ZJH 要求马上跑一轮
        m_cond.wakeOne();                    // 20261031 ZJH 叫醒清盘线程
    }
    saveClockState(strToday);                // 20261031 ZJH 落盘上次见到的日期
    QZ_LOGI("DiskJanitor", QStringLiteral("已人工确认日期 %1，恢复按天清理").arg(strToday));  // 20261031 ZJH 记一条恢复日志
}

// 20261031 ZJH 取状态快照，占用按当前桶账现算
DiskJanitor::Status DiskJanitor::status() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护状态与桶账
    Status st = m_status;           // 20261031 ZJH 从保存的状态拷起
    st.nUsedBytes = 0;              // 20261031 ZJH 占用重新算
    st.nReplayBytes = 0;            // 20261031 ZJH 回放占用重新算
    for (const auto& kv : m_mapBuckets) {  // 20261031 ZJH 逐桶累加
        st.nUsedBytes += kv.second.nBytes;  // 20261031 ZJH 总占用
        if (kv.first.strTree == QLatin1String(vision::kImageTreeReplay)) st.nReplayBytes += kv.second.nBytes;  // 20261031 ZJH 回放子树另计
    }
    st.bRetentionPaused = m_policy.bRetentionPaused;  // 20261031 ZJH 暂停态以策略为准
    return st;  // 20261031 ZJH 返回快照
}

// 20261031 ZJH 数据盘剩余空间，盘不可用时为 -1
qint64 DiskJanitor::freeBytes() const {
    if (m_cfg.fnFreeBytes) return m_cfg.fnFreeBytes();  // 20261031 ZJH 用例注入了就用注入的
    QStorageInfo si(m_cfg.strDataRoot);                 // 20261031 ZJH 查数据根所在卷
    if (!si.isValid() || !si.isReady()) return -1;      // 20261031 ZJH 卷无效或没就绪：未知
    return si.bytesAvailable();  // 20261031 ZJH 当前可用字节
}

// 20261031 ZJH 当前墙钟毫秒，可由用例注入
qint64 DiskJanitor::nowMs() const {
    return m_cfg.fnNowMs ? m_cfg.fnNowMs() : QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 注入了就用注入的
}

// 20261031 ZJH 当前单调时钟毫秒，可由用例注入
qint64 DiskJanitor::steadyMs() const {
    if (m_cfg.fnSteadyMs) return m_cfg.fnSteadyMs();  // 20261031 ZJH 注入了就用注入的
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();  // 20261031 ZJH 稳定时钟换算成毫秒
}

// 20261031 ZJH 读回上次见到的日期，文件没有或不对就保持空
void DiskJanitor::loadClockState() {
    QFile f(m_cfg.strDataRoot + QStringLiteral("/db/janitor_state.json"));  // 20261031 ZJH 状态文件在数据根的 db 目录下
    if (!f.open(QIODevice::ReadOnly)) return;  // 20261031 ZJH 打不开（比如首次运行还没有这个文件）：不读
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();    // 20261031 ZJH 解析成 JSON 对象
    const QString strDay = o.value(QStringLiteral("lastSeenDay")).toString();  // 20261031 ZJH 取上次见到的日期
    if (vision::isDayDirName(strDay)) m_strLastSeenDay = strDay;               // 20261031 ZJH 格式正确才采用
}

// 20261031 ZJH 把上次见到的日期原子写进状态文件
void DiskJanitor::saveClockState(const QString& strDay) {
    const QString strDir = m_cfg.strDataRoot + QStringLiteral("/db");  // 20261031 ZJH 状态文件所在目录
    if (!QDir().mkpath(strDir)) return;  // 20261031 ZJH 目录建不出来：放弃
    QSaveFile f(strDir + QStringLiteral("/janitor_state.json"));       // 20261031 ZJH 先写临时文件，提交时再换上
    if (!f.open(QIODevice::WriteOnly)) return;  // 20261031 ZJH 打不开：放弃
    QJsonObject o;                       // 20261031 ZJH 要写的对象
    o.insert(QStringLiteral("lastSeenDay"), strDay);                   // 20261031 ZJH 记日期
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));          // 20261031 ZJH 紧凑格式写出
    f.commit();  // 20261031 ZJH 提交，替换旧文件
}

// 20261031 ZJH 识别时钟前跳：启动时看日期间隔，运行中看墙钟与单调时钟的差
void DiskJanitor::checkClock() {
    const qint64 nNow = nowMs();  // 20261031 ZJH 此刻墙钟
    const qint64 nSteady = steadyMs();  // 20261031 ZJH 此刻单调时钟
    const QString strToday = dayOfMs(nNow);  // 20261031 ZJH 今天的日期名
    QString strSave;                    // 20261031 ZJH 要落盘的日期，锁外写
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护策略、状态与锚点
        if (m_nAnchorWallMs == 0) {     // 20261031 ZJH 还没有锚点：这是启动后第一轮
            m_nAnchorWallMs = nNow;     // 20261031 ZJH 记墙钟锚点
            m_nAnchorSteadyMs = nSteady;  // 20261031 ZJH 记单调时钟锚点
            // 20260927 ZJH 启动那一刻：今天比上次见到的日期晚太多 → 当时钟前跳，暂停按天删
            const QDate dLast = QDate::fromString(m_strLastSeenDay, QStringLiteral("yyyy-MM-dd"));
            const QDate dToday = QDate::fromString(strToday, QStringLiteral("yyyy-MM-dd"));  // 20261031 ZJH 今天
            if (dLast.isValid() && dToday.isValid() && dLast.daysTo(dToday) > kStartupGapDays && !m_policy.bRetentionPaused) {  // 20261031 ZJH 间隔超过阈值且还没暂停：当时钟前跳
                m_policy.bRetentionPaused = true;  // 20261031 ZJH 暂停按天删
                // 20261031 ZJH 写明暂停原因：日期、上次日期、相差天数与阈值
                m_status.strPauseWhy = QCoreApplication::translate("quartz::app::DiskJanitor", "系统日期 %1 比上次见到的 %2 晚 %3 天（停机超过 %4 天，或者时钟被改过）")
                                           .arg(strToday, m_strLastSeenDay).arg(dLast.daysTo(dToday)).arg(kStartupGapDays);
            }
        } else if (!m_policy.bRetentionPaused) {  // 20261031 ZJH 运行中且没暂停：比较两种时钟
            // 20260927 ZJH 运行中：墙钟比单调时钟多走了两天以上——运行中没有「停机」一说，只能是有人改了时间
            const qint64 nDrift = (nNow - m_nAnchorWallMs) - (nSteady - m_nAnchorSteadyMs);
            if (nDrift > kRuntimeDriftMs) {  // 20261031 ZJH 多走超过两天：判为改了时间
                m_policy.bRetentionPaused = true;  // 20261031 ZJH 暂停按天删
                m_status.strPauseWhy = QCoreApplication::translate("quartz::app::DiskJanitor", "运行中系统时间往前跳了约 %1 天").arg(nDrift / kDayMs);  // 20261031 ZJH 写明暂停原因
            }
        }
        if (m_policy.bRetentionPaused) {  // 20261031 ZJH 暂停中：状态里也标上
            m_status.bRetentionPaused = true;  // 20261031 ZJH 状态标为暂停
        } else if (strToday != m_strLastSeenDay) {  // 20261031 ZJH 没暂停且换了一天
            m_strLastSeenDay = strToday;       // 20261031 ZJH 更新上次见到的日期
            strSave = strToday;   // 20260927 ZJH 一天只落一次盘，锁外写
        }
    }
    if (!strSave.isEmpty()) saveClockState(strSave);  // 20261031 ZJH 有新日期要落盘就写
}

// 20261031 ZJH 数一个桶目录里本出口写的文件与字节，目录不是普通目录返回假
bool DiskJanitor::scanBucketDir(const QString& strDir, qint64* pBytes, int* pFiles) const {
    *pBytes = 0;  // 20261031 ZJH 字节先清零
    *pFiles = 0;  // 20261031 ZJH 张数先清零
    const QFileInfo fiDir(strDir);  // 20261031 ZJH 桶目录
    if (!fiDir.exists() || !fiDir.isDir() || isLinkLike(fiDir)) return false;         // 20261031 ZJH 不存在、不是目录或是链：不数
    const QFileInfoList lst = QDir(strDir).entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Hidden | QDir::System);  // 20261031 ZJH 只列文件，含隐藏与系统文件
    for (const QFileInfo& fi : lst) {  // 20261031 ZJH 逐个文件
        if (isLinkLike(fi) || !vision::isPersistImageName(fi.fileName())) continue;   // 20260927 ZJH 只数自己写的
        *pBytes += fi.size();          // 20261031 ZJH 累加字节
        ++*pFiles;                     // 20261031 ZJH 张数加 1
    }
    return true;                       // 20261031 ZJH 数完
}

// 20261031 ZJH 全量扫盘：逐层列四层目录重建桶账，扫描期间被写的桶再单独重扫
void DiskJanitor::fullScan() {
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护扫描标志
        m_bScanning = true;             // 20261031 ZJH 标记扫描中，期间写入改记到待重扫
        m_setTouchedDuringScan.clear();  // 20261031 ZJH 清空待重扫集合
    }
    std::map<BucketKey, JanitorBucket> mapFresh;  // 20261031 ZJH 这次扫出来的新账
    const QDir::Filters dirFilter = QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks;  // 20261031 ZJH 只列子目录，不进链
    for (const char* pszTree : {vision::kImageTreeReplay, vision::kImageTreeProd}) {       // 20261031 ZJH 两棵子树都扫
        const QString strTreeDir = m_cfg.strDataRoot + QLatin1Char('/') + QLatin1String(pszTree);  // 20261031 ZJH 子树目录
        const QFileInfo fiTree(strTreeDir);  // 20261031 ZJH 子树目录信息
        if (!fiTree.isDir() || isLinkLike(fiTree)) continue;  // 20261031 ZJH 不存在或是链：跳过
        // 20260927 ZJH 固定四层逐层列（评审 v2 R20）：不用递归迭代器，每一层都跳过链与不认识的名字
        for (const QFileInfo& fiDay : QDir(strTreeDir).entryInfoList(dirFilter)) {  // 20261031 ZJH 第二层：日期目录
            if (isLinkLike(fiDay) || !vision::isDayDirName(fiDay.fileName())) continue;  // 20261031 ZJH 是链或名字不是日期：跳过
            for (const QFileInfo& fiSt : QDir(fiDay.absoluteFilePath()).entryInfoList(dirFilter)) {  // 20261031 ZJH 第三层：工位目录
                if (isLinkLike(fiSt)) continue;  // 20261031 ZJH 是链：跳过
                for (bool bOk : {true, false}) {  // 20261031 ZJH 第四层：OK 与 NG 两个判定目录
                    qint64 nBytes = 0;            // 20261031 ZJH 桶的字节
                    int nFiles = 0;               // 20261031 ZJH 桶的张数
                    if (!scanBucketDir(fiSt.absoluteFilePath() + QLatin1Char('/') + verdictDir(bOk), &nBytes, &nFiles) || nFiles == 0) continue;  // 20261031 ZJH 目录不可用或没文件：跳过
                    BucketKey key{QLatin1String(pszTree), fiDay.fileName(), fiSt.fileName(), bOk};  // 20261031 ZJH 桶键
                    JanitorBucket b;              // 20261031 ZJH 新桶
                    b.strTree = key.strTree;      // 20261031 ZJH 子树
                    b.strDay = key.strDay;        // 20261031 ZJH 日期
                    b.strStationDir = key.strStationDir;  // 20261031 ZJH 工位目录
                    b.bOk = bOk;                  // 20261031 ZJH 判定
                    b.nBytes = nBytes;            // 20261031 ZJH 字节
                    b.nFiles = nFiles;            // 20261031 ZJH 张数
                    mapFresh[key] = b;            // 20261031 ZJH 记进新账
                }
            }
        }
    }
    std::set<BucketKey> setTouched;  // 20261031 ZJH 扫描期间被写过的桶
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护桶账
        m_mapBuckets.swap(mapFresh);    // 20261031 ZJH 新账整份换上
        setTouched.swap(m_setTouchedDuringScan);  // 20261031 ZJH 取出待重扫集合
        m_bScanning = false;                      // 20261031 ZJH 扫描结束
        m_nLastFullScanSteadyMs = steadyMs();     // 20261031 ZJH 记下这次全量扫描的时刻
        m_status.bScanned = true;                 // 20261031 ZJH 扫过一遍，容量判断从此作数
    }
    // 20260927 ZJH 扫描期间被写过的桶：以盘上为准重扫一次（去重，评审 v2 R21）
    for (const BucketKey& key : setTouched) rescanBucket(key);
}

// 20261031 ZJH 只重扫一个桶，以盘上实际为准
void DiskJanitor::rescanBucket(const BucketKey& key) {
    JanitorBucket b;  // 20261031 ZJH 新的桶账
    b.strTree = key.strTree;  // 20261031 ZJH 子树
    b.strDay = key.strDay;    // 20261031 ZJH 日期
    b.strStationDir = key.strStationDir;  // 20261031 ZJH 工位目录
    b.bOk = key.bOk;                      // 20261031 ZJH 判定
    scanBucketDir(m_cfg.strDataRoot + QLatin1Char('/') + b.relDir(), &b.nBytes, &b.nFiles);  // 20261031 ZJH 数盘上的文件
    QMutexLocker locker(&m_mutex);        // 20261031 ZJH 护桶账
    if (b.nFiles > 0) m_mapBuckets[key] = b;  // 20261031 ZJH 有文件：更新这一桶
    else m_mapBuckets.erase(key);             // 20261031 ZJH 没文件：从账里删掉
}

// 20261031 ZJH 拷一份桶账
QVector<JanitorBucket> DiskJanitor::snapshot() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护桶账
    QVector<JanitorBucket> v;       // 20261031 ZJH 拷贝目标
    v.reserve(static_cast<int>(m_mapBuckets.size()));  // 20261031 ZJH 预留容量
    for (const auto& kv : m_mapBuckets) v.push_back(kv.second);  // 20261031 ZJH 逐桶拷出
    return v;                       // 20261031 ZJH 返回拷贝
}

// 20261031 ZJH 执行一步：逐层核过不是链后，从最旧的文件删起，更新账与状态并报给写库
void DiskJanitor::executeAction(const JanitorAction& a) {
    const QString strRel = a.bucket.relDir();  // 20261031 ZJH 桶的相对目录
    const QString strDir = m_cfg.strDataRoot + QLatin1Char('/') + strRel;  // 20261031 ZJH 桶的绝对目录
    // 20260927 ZJH 扫描之后到现在，有人可能把某一层换成了联接点——删之前逐层再核一遍，链一概不进
    const QStringList lstLevels = {m_cfg.strDataRoot + QLatin1Char('/') + a.bucket.strTree,
                                   m_cfg.strDataRoot + QLatin1Char('/') + a.bucket.strTree + QLatin1Char('/') + a.bucket.strDay,
                                   m_cfg.strDataRoot + QLatin1Char('/') + a.bucket.strTree + QLatin1Char('/') + a.bucket.strDay
                                       + QLatin1Char('/') + a.bucket.strStationDir,
                                   strDir};
    for (const QString& strLevel : lstLevels) {  // 20261031 ZJH 逐层核
        const QFileInfo fi(strLevel);            // 20261031 ZJH 这一层的信息
        if (!fi.isDir() || isLinkLike(fi)) {     // 20261031 ZJH 不是目录或是链：这个桶不碰
            QZ_LOGW("DiskJanitor", QStringLiteral("清盘跳过 %1：%2 不是普通目录（链或已不在）").arg(strRel, strLevel));  // 20261031 ZJH 记警告
            QMutexLocker locker(&m_mutex);       // 20261031 ZJH 护桶账
            m_lstStuckBuckets << strRel;         // 20261031 ZJH 记进本轮删不动的桶
            m_mapBuckets.erase(BucketKey{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk});  // 20261031 ZJH 从账里拿掉
            return;  // 20261031 ZJH 放弃这一步
        }
    }
    QFileInfoList lst = QDir(strDir).entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Hidden | QDir::System);  // 20261031 ZJH 列桶里的文件，含隐藏与系统文件
    // 20260927 ZJH 按文件名排 = 按写入时刻排（名字以 HHmmss_zzz 开头、同桶同判定前缀）：最旧的先删
    std::sort(lst.begin(), lst.end(), [](const QFileInfo& x, const QFileInfo& y) { return x.fileName() < y.fileName(); });
    const qint64 nNow = nowMs();  // 20261031 ZJH 此刻墙钟，判新文件用
    qint64 nFreed = 0;            // 20261031 ZJH 已腾出的字节
    int nFailed = 0;              // 20261031 ZJH 删不掉的张数
    QStringList lstDeleted;       // 20261031 ZJH 真删掉的文件
    for (const QFileInfo& fi : lst) {  // 20261031 ZJH 从最旧的文件起
        if (isLinkLike(fi) || !vision::isPersistImageName(fi.fileName())) continue;   // 20260927 ZJH 别人的文件一个不碰
        if (a.kind == JanitorAction::Kind::TrimBucket && nFreed >= a.nBytesToFree) break;  // 20261031 ZJH 修剪已经腾够：停
        if (nNow - fi.lastModified().toMSecsSinceEpoch() < m_cfg.nProtectRecentMs) {       // 20261031 ZJH 太新的文件不碰
            // 20260927 ZJH 太新：可能正在写。修剪是从旧往新删，碰到新的就说明旧的已经删完
            if (a.kind == JanitorAction::Kind::TrimBucket) break;  // 20261031 ZJH 修剪碰到新文件：后面都更新，停
            continue;  // 20261031 ZJH 整桶删：跳过这张
        }
        const qint64 nSize = fi.size();               // 20261031 ZJH 删前记下大小
        if (QFile::remove(fi.absoluteFilePath())) {   // 20260927 ZJH 不改只读属性：删不掉就是删不掉，如实计数
            nFreed += nSize;  // 20261031 ZJH 累计腾出
            lstDeleted << strRel + QLatin1Char('/') + fi.fileName();  // 20261031 ZJH 记相对数据根的路径，报给写库
        } else {              // 20261031 ZJH 删不掉
            ++nFailed;        // 20261031 ZJH 计数
        }
    }
    const bool bNg = !a.bucket.bOk;  // 20261031 ZJH 是否 NG 桶，日志用
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护桶账与状态
        const BucketKey key{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk};  // 20261031 ZJH 桶键
        auto it = m_mapBuckets.find(key);  // 20261031 ZJH 账里找这一桶
        if (it != m_mapBuckets.end()) {    // 20261031 ZJH 找到了：扣掉删掉的
            it->second.nBytes -= nFreed;   // 20261031 ZJH 扣字节
            it->second.nFiles -= static_cast<int>(lstDeleted.size());  // 20261031 ZJH 扣张数
            if (it->second.nFiles <= 0 || it->second.nBytes <= 0) m_mapBuckets.erase(it);  // 20261031 ZJH 删空了：从账里拿掉
        }
        m_status.nDeletedFiles += static_cast<quint64>(lstDeleted.size());                 // 20261031 ZJH 累计删掉的张数
        m_status.nDeletedBytes += nFreed;  // 20261031 ZJH 累计删掉的字节
        if (a.bNgForCapacity) m_status.nNgDeletedForCapacity += static_cast<quint64>(lstDeleted.size());  // 20261031 ZJH 因容量删 NG：另计，报警用
        if (nFailed > 0) {                 // 20261031 ZJH 有删不掉的
            m_status.nStuckFiles += static_cast<quint64>(nFailed);  // 20261031 ZJH 累计删不掉的
            if (!m_lstStuckBuckets.contains(strRel)) {              // 20261031 ZJH 本轮第一次遇到这个桶
                m_lstStuckBuckets << strRel;                        // 20261031 ZJH 记进删不动的桶
                QZ_LOGW("DiskJanitor", QStringLiteral("清盘：%1 有 %2 个文件删不掉（被占用？只读？），稍后再试").arg(strRel).arg(nFailed));  // 20261031 ZJH 记警告，稍后再试
            }
        }
        if (!lstDeleted.isEmpty()) {  // 20261031 ZJH 真删了：记下最近一次动作
            // 20261031 ZJH 一行说明：原因、桶、张数与 MB
            m_status.strLastAction = QCoreApplication::translate("quartz::app::DiskJanitor", "%1：删 %2 的 %3 张（%4 MB）")
                                         .arg(a.strWhy, strRel).arg(lstDeleted.size()).arg(nFreed / 1048576);
        }
    }
    if (!lstDeleted.isEmpty()) {  // 20261031 ZJH 真删了：写日志并报给写库
        // 20261031 ZJH 记日志，因容量删 NG 时另行标明
        QZ_LOGI("DiskJanitor", QStringLiteral("清盘（%1）：%2 删 %3 张 / %4 MB%5").arg(a.strWhy, strRel).arg(lstDeleted.size())
                                   .arg(nFreed / 1048576).arg(bNg && a.bNgForCapacity ? QStringLiteral("（NG，按容量）") : QString()));
        if (m_cfg.fnPurged) m_cfg.fnPurged(lstDeleted);  // 20261031 ZJH 把删掉的文件交给写库改状态
    }
    // 20260927 ZJH 空目录逐级收掉（rmdir 只删空目录，非空自然失败）；今天与昨天的不收——写图线程可能正要往里写（评审 v2 R21）
    const QDate dDay = QDate::fromString(a.bucket.strDay, QStringLiteral("yyyy-MM-dd"));
    const QDate dToday = QDateTime::fromMSecsSinceEpoch(nNow).date();  // 20261031 ZJH 今天
    if (dDay.isValid() && dDay.daysTo(dToday) >= 2) {                  // 20261031 ZJH 两天前及更早的桶才收空目录
        QDir().rmdir(lstLevels[3]);  // 20261031 ZJH 判定目录
        QDir().rmdir(lstLevels[2]);  // 20261031 ZJH 工位目录
        QDir().rmdir(lstLevels[1]);  // 20261031 ZJH 日期目录
    }
}

// 20261031 ZJH 跑一轮：核时钟、必要时全量扫、按策略逐步删，最后更新闸门
void DiskJanitor::runOnce() {
    checkClock();  // 20261031 ZJH 先识别时钟前跳
    bool bScanned = false;  // 20261031 ZJH 是否扫过
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护状态
        bScanned = m_status.bScanned;   // 20261031 ZJH 读扫描标志
    }
    if (!bScanned) fullScan();          // 20261031 ZJH 还没扫过：先全量扫
    JanitorPolicy pol;                  // 20261031 ZJH 本轮用的策略副本
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护策略
        pol = m_policy;              // 20261031 ZJH 拷一份策略
        m_lstStuckBuckets.clear();   // 20260927 ZJH 每轮重新试一次上轮删不掉的
    }
    // 20260927 ZJH 最低剩余钳到卷容量的一半（评审 v2 R19）：填一个比整块盘还大的数，滚动模式会一路删到只剩今天
    const qint64 nTotal = m_cfg.fnTotalBytes ? m_cfg.fnTotalBytes() : QStorageInfo(m_cfg.strDataRoot).bytesTotal();
    if (nTotal > 0 && pol.nMinFreeBytes > nTotal / 2) pol.nMinFreeBytes = nTotal / 2;  // 20261031 ZJH 剩余下限超过卷一半就钳到一半
    const QDate dToday = QDateTime::fromMSecsSinceEpoch(nowMs()).date();               // 20261031 ZJH 今天
    QStringList lstSkip;  // 20261031 ZJH 本轮删不动、不再碰的桶
    bool bRescanned = false;  // 20261031 ZJH 本轮是否已因容量重扫过
    for (int nGuard = 0; nGuard < 100000; ++nGuard) {  // 20261031 ZJH 每次删一步，直到无事可做，循环上限防死循环
        const QVector<JanitorBucket> vec = snapshot();  // 20261031 ZJH 当前桶账
        qint64 nUsed = 0;     // 20261031 ZJH 当前占用
        for (const JanitorBucket& b : vec) nUsed += b.nBytes;  // 20261031 ZJH 按桶累加
        const qint64 nFree = freeBytes();                      // 20261031 ZJH 当前剩余
        // 20260927 ZJH 要按容量删之前，账若是 10 分钟前的就先对一次盘（评审 v2 R21）：有人在资源管理器里手删过一天，
        // 账偏高就会为了「达标」多删同样多的最旧图
        if (!bRescanned && pol.nMaxBytes > 0 && nUsed > pol.nMaxBytes) {
            qint64 nLast = 0;  // 20261031 ZJH 上次全量扫描的时刻
            {
                QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护时刻
                nLast = m_nLastFullScanSteadyMs;  // 20261031 ZJH 读上次全量扫描时刻
            }
            if (steadyMs() - nLast > m_cfg.nRescanAfterMs) {  // 20261031 ZJH 账太旧：先重扫再算
                bRescanned = true;                // 20261031 ZJH 本轮只重扫一次
                fullScan();                       // 20261031 ZJH 全量重扫
                continue;
            }
        }
        // 20261031 ZJH 问下一步做什么
        const JanitorAction a = planNext(vec, dToday, nFree, nUsed, pol, lstSkip);
        if (a.kind == JanitorAction::Kind::None) break;  // 20261031 ZJH 无事可做：结束
        // 20261031 ZJH 执行前这一桶的字节
        const qint64 nBefore = [&] {
            QMutexLocker locker(&m_mutex);               // 20261031 ZJH 护桶账
            const auto it = m_mapBuckets.find(BucketKey{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk});  // 20261031 ZJH 找这一桶
            return it == m_mapBuckets.end() ? qint64(0) : it->second.nBytes;  // 20261031 ZJH 没有就当 0
        }();
        executeAction(a);  // 20261031 ZJH 执行这一步
        // 20261031 ZJH 执行后这一桶的字节
        const qint64 nAfter = [&] {
            QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护桶账
            const auto it = m_mapBuckets.find(BucketKey{a.bucket.strTree, a.bucket.strDay, a.bucket.strStationDir, a.bucket.bOk});  // 20261031 ZJH 找这一桶
            return it == m_mapBuckets.end() ? qint64(0) : it->second.nBytes;  // 20261031 ZJH 删光了就当 0
        }();
        // 20260927 ZJH 这一步没做完（整桶删还剩文件、修剪没腾够）：本轮不再碰这个桶，免得原地打转
        const bool bDone = a.kind == JanitorAction::Kind::DeleteBucket ? nAfter == 0 : (nBefore - nAfter) >= a.nBytesToFree;
        if (!bDone) lstSkip << a.bucket.relDir();  // 20261031 ZJH 没做完：本轮跳过这一桶
    }
    // 20260927 ZJH 闸门：删完之后按最新的账与剩余定
    qint64 nUsed = 0;
    for (const JanitorBucket& b : snapshot()) nUsed += b.nBytes;  // 20261031 ZJH 按桶累加占用
    const qint64 nFree = freeBytes();  // 20261031 ZJH 当前剩余
    QMutexLocker locker(&m_mutex);     // 20261031 ZJH 护状态
    const JanitorGates prev = m_status.gates;                     // 20261031 ZJH 上一次的闸门
    m_status.gates = evaluateGates(prev, nUsed, nFree, pol);      // 20261031 ZJH 按回差算新闸门
    m_status.nFreeBytes = nFree;       // 20261031 ZJH 记下剩余空间
    if (prev.bOkOpen != m_status.gates.bOkOpen || prev.bNgOpen != m_status.gates.bNgOpen) {  // 20261031 ZJH 闸门变了：记一条警告
        // 20261031 ZJH 写明两个闸门的开关与原因
        QZ_LOGW("DiskJanitor", QStringLiteral("存图闸门：OK %1 / NG %2%3").arg(m_status.gates.bOkOpen ? QStringLiteral("开") : QStringLiteral("关"),
                                  m_status.gates.bNgOpen ? QStringLiteral("开") : QStringLiteral("关"),
                                  m_status.gates.strWhy.isEmpty() ? QString() : QStringLiteral("（%1）").arg(m_status.gates.strWhy)));
    }
    m_bOkOpen.store(m_status.gates.bOkOpen);  // 20261031 ZJH OK 闸门的原子副本，工位线程读
    m_bNgOpen.store(m_status.gates.bNgOpen);  // 20261031 ZJH NG 闸门的原子副本，工位线程读
}

void DiskJanitor::scanNow() { fullScan(); }   // 20261031 ZJH 同步全量扫一遍，用例用

// 20261031 ZJH 清盘线程主循环：先跑一轮，之后每隔一段或被唤醒再跑
void DiskJanitor::loop() {
    // 20260929 ZJH 规范审查 P0-8：MSVC 的 set_terminate 按线程生效，本线程原来没装——在这里出事既没 dump 也没遗言
    quartz::foundation::CrashGuard::installForCurrentThread();
    runOnce();   // 20260927 ZJH 起来先扫一遍、跑一轮
    while (true) {  // 20261031 ZJH 一直跑到要求退出
        {
            QMutexLocker locker(&m_mutex);  // 20261031 ZJH 护停止与唤醒标志
            if (!m_bStop && !m_bWake) m_cond.wait(&m_mutex, static_cast<unsigned long>(m_cfg.nIntervalMs));  // 20261031 ZJH 没有要求时最多等一个间隔
            if (m_bStop) break;             // 20261031 ZJH 要求退出：离开循环
            m_bWake = false;                // 20261031 ZJH 清掉唤醒标志
        }
        runOnce();  // 20261031 ZJH 锁外跑一轮
    }
}

}
