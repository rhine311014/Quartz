#pragma once
// 20260927 ZJH ① 按条件存图的清盘线程（设计 docs/superpowers/specs/2026-09-27-quartz-result-storage-design.md §7 + 修订 v2 R16–R23）。
//
// 管三件事：按天数删（OK / NG 各自的保留天数）、按容量删（图目录总量上限）、按最低剩余删（数据盘剩余空间），
// 外加两个闸门（OK 闸门 / NG 闸门）告诉出口「现在还能不能交写」。
//
// 删什么、按什么顺序删，由**纯函数** planNext() 定（不碰磁盘，用例直接喂桶清单断言）；本类只负责扫盘记账、执行、报账。
// 删的顺序（评审 v2，必须丢数据时先丢便宜的）：
//   保留天数：OK 早于 okDays、NG 早于 ngDays 的桶（两种模式都做——那是用户明确要的「留多久」）
//   按容量（只在滚动模式）：回放子树（除今天）→ 生产 OK（除今天）→ 今天的回放 → 今天的生产 OK（最旧的文件先删）
//                           → 生产 NG（只删早于 ngKeepMinDays 的）；删完仍超 → 关闸（OK 在 100%、NG 在 105%）
//   按剩余（只在滚动模式）：同上但**绝不删 NG**——剩余不足可能是别的程序占的，不能拿证据去换；删完仍不足 → 两个闸门都关
//   停存模式：容量与剩余都不删，只关闸
// 绝不误删（评审 v2 R20）：只走固定四层（子树 / 日期 / 工位 / OK|NG），逐层非递归列目录，每层跳过符号链接与联接点；
// 只删命中文件名正则（PersistPolicy::isPersistImageName）的文件，60 s 内写的不碰（可能正在写）；不改文件属性；
// 不用 removeRecursively（它会钻进联接点、还会先去掉只读属性再删）。
// 时钟前跳（评审 v2 R18）：启动时今天比上次见到的日期晚 2 天以上、或运行中墙钟比单调时钟多走了 2 天以上 → 暂停按天删
// （库行修剪一起停），等人在对话框里确认；按容量 / 剩余不受影响（它们按日期名排序，今天的桶从不整桶删）。
// 线程：普通优先级（HC5 基线：不做线程优先级），10 s 一轮，写得多或超容量时被唤醒
#include <QDate>
#include <QMutex>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWaitCondition>
#include <atomic>
#include <functional>
#include <map>
#include <set>
#include <thread>

namespace quartz::app {

// 20260927 ZJH 一个桶 = 子树 × 日期 × 工位目录 × 判定。字节数只算本出口写的文件（命中正则的）
struct JanitorBucket {
    QString strTree;          // images / images_replay
    QString strDay;           // yyyy-MM-dd
    QString strStationDir;    // 工位目录名（stationDirName 之后的）
    bool    bOk = false;
    qint64  nBytes = 0;
    int     nFiles = 0;
    QString relDir() const;   // 例如 images/2026-09-27/工位1/NG
};

// 20260927 ZJH 清盘策略的快照（来自 StorageConfig::disk + 运行时状态）
struct JanitorPolicy {
    qint64 nMaxBytes = 0;          // 0 = 不限容量
    qint64 nMinFreeBytes = 0;      // 0 = 不查剩余
    int    nOkDays = 0;            // 0 = 不按天删
    int    nNgDays = 0;
    int    nNgKeepMinDays = 7;
    bool   bRoll = true;           // false = 停存模式
    bool   bTrusted = true;        // 配置读坏或有警告 → false：一张都不删，只关闸（评审 v2 R19）
    bool   bRetentionPaused = false;   // 时钟前跳被识破 → 不按天删
};

// 20260927 ZJH planNext 的一步
struct JanitorAction {
    enum class Kind { None, DeleteBucket, TrimBucket };
    Kind          kind = Kind::None;
    JanitorBucket bucket;
    qint64        nBytesToFree = 0;   // TrimBucket：至少腾出这么多（从最旧的文件删起）
    QString       strWhy;             // 保留天数 / 配额 / 剩余空间
    bool          bNgForCapacity = false;   // 因容量删了 NG（不是保留天数）——要报警
};

// 20260927 ZJH 纯函数：给定桶清单、今天、剩余空间、已用字节、策略，下一步删什么。
// 调用方执行完这一步、更新桶与剩余后再问一次，直到返回 None。lstSkip 是本轮已经试过但一个都删不掉的桶（避免原地打转）
JanitorAction planNext(const QVector<JanitorBucket>& vecBuckets, const QDate& dToday, qint64 nFreeBytes, qint64 nUsedBytes,
                       const JanitorPolicy& policy, const QStringList& lstSkip = {});

// 20260927 ZJH 闸门（带回差：OK 超 100% 关、≤95% 开；NG 超 105% 关、≤100% 开；剩余低于阈值两个都关、高于阈值 +5% 才开）
struct JanitorGates {
    bool    bOkOpen = true;
    bool    bNgOpen = true;
    QString strWhy;   // 关着时的原因（配额满 / 剩余不足 / 数据根不可用 / 配置有误）
};
JanitorGates evaluateGates(const JanitorGates& prev, qint64 nUsedBytes, qint64 nFreeBytes, const JanitorPolicy& policy);

// 20260927 ZJH ① 评审 v2（R19）：按某个策略「下一轮会删掉什么」的预估——对话框里缩短天数 / 调小配额时先摆给人看再确认。
// 纯函数：拿桶清单反复问 planNext、在副本上「执行」，不碰磁盘。修剪按字节比例折算张数，60 s 保护不模拟（是估计）
struct CleanupPreview {
    int         nBuckets = 0;
    quint64     nFiles = 0;
    qint64      nBytes = 0;
    quint64     nNgFiles = 0;
    QStringList lstDays;      // 涉及的日期（去重、升序）
};
CleanupPreview simulateCleanup(QVector<JanitorBucket> vecBuckets, const QDate& dToday, qint64 nFreeBytes, const JanitorPolicy& policy);

class DiskJanitor {
public:
    struct Config {
        QString strDataRoot;            // 绝对路径；images 与 images_replay 两棵子树就在它下面
        int     nIntervalMs = 10000;
        int     nProtectRecentMs = 60000;   // 这么新的文件不删（可能正在写）
        int     nRescanAfterMs = 600000;    // 容量删之前，距上次全量扫描超过这么久就先重扫
        std::function<qint64()> fnFreeBytes;    // 缺省 QStorageInfo(数据根).bytesAvailable()
        std::function<qint64()> fnTotalBytes;   // 缺省 QStorageInfo(数据根).bytesTotal()；minFree 钳到它的一半
        std::function<qint64()> fnNowMs;        // 缺省 QDateTime::currentMSecsSinceEpoch()（墙钟）
        std::function<qint64()> fnSteadyMs;     // 缺省单调时钟
        // 20260927 ZJH 删掉了哪些图（相对数据根的路径，只含真删掉的）——出口转给写库，把行的图状态改成「已清理」
        std::function<void(const QStringList&)> fnPurged;
    };
    struct Status {
        bool    bScanned = false;       // 启动扫描做完没有（没做完之前容量判断不作数）
        qint64  nUsedBytes = 0;         // 两棵子树合计
        qint64  nReplayBytes = 0;
        qint64  nFreeBytes = -1;
        JanitorGates gates;
        bool    bRetentionPaused = false;
        QString strPauseWhy;
        quint64 nDeletedFiles = 0;
        qint64  nDeletedBytes = 0;
        quint64 nNgDeletedForCapacity = 0;   // 因容量删掉的 NG 张数（报警用）
        quint64 nStuckFiles = 0;             // 删不掉的（被占用？）
        QString strLastAction;               // 最近一次删了什么（一行）
    };

    explicit DiskJanitor(const Config& cfg);
    ~DiskJanitor();
    DiskJanitor(const DiskJanitor&) = delete;
    DiskJanitor& operator=(const DiskJanitor&) = delete;

    void start();
    void stop();
    // 20260927 ZJH 策略可以现改（对话框「确定」）；下一轮起生效
    void setPolicy(const JanitorPolicy& policy);
    // 20260927 ZJH 写图线程写完一张调一次（线程安全、不做 IO）：记账，写得多或超容量时唤醒清盘线程
    void noteWritten(const QString& strRelPath, qint64 nBytes);
    // 20260927 ZJH 闸门：出口在工位线程上问（原子读）
    bool okOpen() const { return m_bOkOpen.load(); }
    bool ngOpen() const { return m_bNgOpen.load(); }
    // 20260927 ZJH 按天删用的「今天」：时钟前跳暂停时返回无效日期（写库修剪也看它）
    QDate retentionToday() const;
    // 20260927 ZJH 人工确认日期无误：以当前日期为准恢复按天删
    void resumeRetention();
    Status status() const;
    // 20260927 ZJH ① 评审 v2（R19）：按 policy 预估下一轮会删什么（当前的账 + 当前剩余；按天删暂停时不算按天那部分）
    CleanupPreview previewCleanup(const JanitorPolicy& policy) const;

    // 20260927 ZJH 用例用：同步扫一遍 / 同步跑一轮（不起线程）
    void scanNow();
    void runOnce();

private:
    struct BucketKey {
        QString strTree, strDay, strStationDir;
        bool    bOk = false;
        bool operator<(const BucketKey& o) const;
    };
    static bool parseRelPath(const QString& strRelPath, BucketKey* pKey);
    void loop();
    void fullScan();
    void rescanBucket(const BucketKey& key);
    bool scanBucketDir(const QString& strDir, qint64* pBytes, int* pFiles) const;
    void checkClock();
    void executeAction(const JanitorAction& a);
    QVector<JanitorBucket> snapshot() const;
    qint64 freeBytes() const;
    qint64 nowMs() const;
    qint64 steadyMs() const;
    void loadClockState();
    void saveClockState(const QString& strDay);

    Config                          m_cfg;
    mutable QMutex                  m_mutex;           // 护桶账、策略、状态（不在锁里做文件 IO）
    QWaitCondition                  m_cond;
    std::map<BucketKey, JanitorBucket> m_mapBuckets;
    JanitorPolicy                   m_policy;
    Status                          m_status;
    bool                            m_bScanning = false;
    std::set<BucketKey>             m_setTouchedDuringScan;
    qint64                          m_nLastFullScanSteadyMs = 0;
    int                             m_nWritesSinceWake = 0;
    bool                            m_bStop = false;
    bool                            m_bWake = false;
    QStringList                     m_lstStuckBuckets;   // 本轮一个都删不掉的桶（relDir），下一轮再试
    // 20260927 ZJH 时钟前跳识别
    QString                         m_strLastSeenDay;    // 上次见到的日期（持久化在 <数据根>/db/janitor_state.json）
    qint64                          m_nAnchorWallMs = 0; // 启动 / 恢复时的墙钟与单调时钟锚点
    qint64                          m_nAnchorSteadyMs = 0;
    std::atomic<bool>               m_bOkOpen{true};
    std::atomic<bool>               m_bNgOpen{true};
    std::thread                     m_thread;
};

}
