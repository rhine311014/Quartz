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
    bool    bOk = false;      // 20261031 ZJH 判定：OK 桶还是 NG 桶
    qint64  nBytes = 0;       // 20261031 ZJH 本出口写的文件合计字节
    int     nFiles = 0;       // 20261031 ZJH 本出口写的文件张数
    QString relDir() const;   // 例如 images/2026-09-27/工位1/NG
};

// 20260927 ZJH 清盘策略的快照（来自 StorageConfig::disk + 运行时状态）
struct JanitorPolicy {
    qint64 nMaxBytes = 0;          // 0 = 不限容量
    qint64 nMinFreeBytes = 0;      // 0 = 不查剩余
    int    nOkDays = 0;            // 0 = 不按天删
    int    nNgDays = 0;            // 20261031 ZJH NG 图保留天数，0 = 不按天删
    int    nNgKeepMinDays = 7;     // 20261031 ZJH 按容量删 NG 时，至少保留这么多天
    bool   bRoll = true;           // false = 停存模式
    bool   bTrusted = true;        // 配置读坏或有警告 → false：一张都不删，只关闸（评审 v2 R19）
    bool   bRetentionPaused = false;   // 时钟前跳被识破 → 不按天删
};

// 20260927 ZJH planNext 的一步
struct JanitorAction {
    enum class Kind { None, DeleteBucket, TrimBucket };  // 20261031 ZJH 无事可做 / 整桶删 / 从最旧的文件起修剪
    Kind          kind = Kind::None;                     // 20261031 ZJH 这一步的动作，缺省无事可做
    JanitorBucket bucket;             // 20261031 ZJH 要动的桶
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
    bool    bOkOpen = true;  // 20261031 ZJH OK 闸门：开着才交写 OK 图
    bool    bNgOpen = true;  // 20261031 ZJH NG 闸门：开着才交写 NG 图
    QString strWhy;   // 关着时的原因（配额满 / 剩余不足 / 数据根不可用 / 配置有误）
};
// 20261031 ZJH 按已用字节、剩余空间与策略，在上一次闸门状态上带回差地算出新闸门
JanitorGates evaluateGates(const JanitorGates& prev, qint64 nUsedBytes, qint64 nFreeBytes, const JanitorPolicy& policy);

// 20260927 ZJH ① 评审 v2（R19）：按某个策略「下一轮会删掉什么」的预估——对话框里缩短天数 / 调小配额时先摆给人看再确认。
// 纯函数：拿桶清单反复问 planNext、在副本上「执行」，不碰磁盘。修剪按字节比例折算张数，60 s 保护不模拟（是估计）
struct CleanupPreview {
    int         nBuckets = 0;  // 20261031 ZJH 涉及的桶数
    quint64     nFiles = 0;    // 20261031 ZJH 预计删的张数
    qint64      nBytes = 0;    // 20261031 ZJH 预计腾出的字节
    quint64     nNgFiles = 0;  // 20261031 ZJH 其中 NG 张数
    QStringList lstDays;      // 涉及的日期（去重、升序）
};
// 20261031 ZJH 在桶清单副本上模拟一轮清理，估出会删多少，不碰磁盘
CleanupPreview simulateCleanup(QVector<JanitorBucket> vecBuckets, const QDate& dToday, qint64 nFreeBytes, const JanitorPolicy& policy);

// 20261031 ZJH 清盘线程：扫盘记账、按策略执行删除、维护闸门与时钟前跳识别
class DiskJanitor {
public:
    // 20261031 ZJH 清盘线程的配置，用例可注入各种时钟与空间函数
    struct Config {
        QString strDataRoot;            // 绝对路径；images 与 images_replay 两棵子树就在它下面
        int     nIntervalMs = 10000;        // 20261031 ZJH 两轮之间的间隔（毫秒）
        int     nProtectRecentMs = 60000;   // 这么新的文件不删（可能正在写）
        int     nRescanAfterMs = 600000;    // 容量删之前，距上次全量扫描超过这么久就先重扫
        std::function<qint64()> fnFreeBytes;    // 缺省 QStorageInfo(数据根).bytesAvailable()
        std::function<qint64()> fnTotalBytes;   // 缺省 QStorageInfo(数据根).bytesTotal()；minFree 钳到它的一半
        std::function<qint64()> fnNowMs;        // 缺省 QDateTime::currentMSecsSinceEpoch()（墙钟）
        std::function<qint64()> fnSteadyMs;     // 缺省单调时钟
        // 20260927 ZJH 删掉了哪些图（相对数据根的路径，只含真删掉的）——出口转给写库，把行的图状态改成「已清理」
        std::function<void(const QStringList&)> fnPurged;
    };
    // 20261031 ZJH 清盘的状态快照，给状态面板
    struct Status {
        bool    bScanned = false;       // 启动扫描做完没有（没做完之前容量判断不作数）
        qint64  nUsedBytes = 0;         // 两棵子树合计
        qint64  nReplayBytes = 0;       // 20261031 ZJH 回放子树的占用
        qint64  nFreeBytes = -1;        // 20261031 ZJH 数据盘剩余空间，-1 = 未知
        JanitorGates gates;             // 20261031 ZJH 此刻两个闸门的状态
        bool    bRetentionPaused = false;  // 20261031 ZJH 按天删是否因时钟前跳暂停
        QString strPauseWhy;               // 20261031 ZJH 暂停的原因
        quint64 nDeletedFiles = 0;         // 20261031 ZJH 累计删掉的张数
        qint64  nDeletedBytes = 0;           // 20261031 ZJH 累计删掉的字节
        quint64 nNgDeletedForCapacity = 0;   // 因容量删掉的 NG 张数（报警用）
        quint64 nStuckFiles = 0;             // 删不掉的（被占用？）
        QString strLastAction;               // 最近一次删了什么（一行）
    };

    explicit DiskJanitor(const Config& cfg);  // 20261031 ZJH 只记配置并读回上次见到的日期，线程到 start 才起
    ~DiskJanitor();  // 20261031 ZJH 析构时停线程
    DiskJanitor(const DiskJanitor&) = delete;  // 20261031 ZJH 持线程，禁止拷贝
    DiskJanitor& operator=(const DiskJanitor&) = delete;  // 20261031 ZJH 同上，禁止拷贝赋值

    void start();  // 20261031 ZJH 起清盘线程，已起则不做
    void stop();   // 20261031 ZJH 停并等清盘线程退出，幂等
    // 20260927 ZJH 策略可以现改（对话框「确定」）；下一轮起生效
    void setPolicy(const JanitorPolicy& policy);
    // 20260927 ZJH 写图线程写完一张调一次（线程安全、不做 IO）：记账，写得多或超容量时唤醒清盘线程
    void noteWritten(const QString& strRelPath, qint64 nBytes);
    // 20260927 ZJH 闸门：出口在工位线程上问（原子读）
    bool okOpen() const { return m_bOkOpen.load(); }
    bool ngOpen() const { return m_bNgOpen.load(); }  // 20261031 ZJH NG 闸门开着没有
    // 20260927 ZJH 按天删用的「今天」：时钟前跳暂停时返回无效日期（写库修剪也看它）
    QDate retentionToday() const;
    // 20260927 ZJH 人工确认日期无误：以当前日期为准恢复按天删
    void resumeRetention();
    Status status() const;  // 20261031 ZJH 状态快照，已用字节按当前桶账现算
    // 20260927 ZJH ① 评审 v2（R19）：按 policy 预估下一轮会删什么（当前的账 + 当前剩余；按天删暂停时不算按天那部分）
    CleanupPreview previewCleanup(const JanitorPolicy& policy) const;

    // 20260927 ZJH 用例用：同步扫一遍 / 同步跑一轮（不起线程）
    void scanNow();
    void runOnce();  // 20261031 ZJH 同步跑一轮：核时钟、必要时扫盘、按策略删、更新闸门

private:
    // 20261031 ZJH 桶账的键：子树、日期、工位目录、判定
    struct BucketKey {
        QString strTree, strDay, strStationDir;  // 20261031 ZJH 子树名、日期目录名、工位目录名
        bool    bOk = false;                     // 20261031 ZJH 判定：OK 为真
        bool operator<(const BucketKey& o) const;  // 20261031 ZJH 按四个字段依次比较，供有序表用
    };
    static bool parseRelPath(const QString& strRelPath, BucketKey* pKey);  // 20261031 ZJH 把相对数据根的存图路径拆成桶键，不合四层格式返回假
    void loop();  // 20261031 ZJH 线程主循环：等间隔或被唤醒就跑一轮
    void fullScan();  // 20261031 ZJH 全量扫盘重建桶账
    void rescanBucket(const BucketKey& key);  // 20261031 ZJH 只重扫一个桶，以盘上为准
    bool scanBucketDir(const QString& strDir, qint64* pBytes, int* pFiles) const;  // 20261031 ZJH 数一个桶目录里本出口写的文件，目录不可用返回假
    void checkClock();                        // 20261031 ZJH 识别时钟前跳，必要时暂停按天删
    void executeAction(const JanitorAction& a);  // 20261031 ZJH 执行一步删除或修剪
    QVector<JanitorBucket> snapshot() const;     // 20261031 ZJH 桶账的拷贝
    qint64 freeBytes() const;                    // 20261031 ZJH 数据盘剩余空间，未知时为 -1
    qint64 nowMs() const;                        // 20261031 ZJH 当前墙钟毫秒
    qint64 steadyMs() const;                     // 20261031 ZJH 当前单调时钟毫秒
    void loadClockState();                       // 20261031 ZJH 读回持久化的上次见到的日期
    void saveClockState(const QString& strDay);  // 20261031 ZJH 把上次见到的日期写盘

    Config                          m_cfg;             // 20261031 ZJH 构造时的配置
    mutable QMutex                  m_mutex;           // 护桶账、策略、状态（不在锁里做文件 IO）
    QWaitCondition                  m_cond;            // 20261031 ZJH 唤醒清盘线程用
    std::map<BucketKey, JanitorBucket> m_mapBuckets;   // 20261031 ZJH 桶键到桶账，有序便于确定性遍历
    JanitorPolicy                   m_policy;          // 20261031 ZJH 当前清盘策略
    Status                          m_status;          // 20261031 ZJH 当前状态
    bool                            m_bScanning = false;  // 20261031 ZJH 全量扫描进行中
    std::set<BucketKey>             m_setTouchedDuringScan;  // 20261031 ZJH 扫描期间被写过的桶，扫完再单独重扫
    qint64                          m_nLastFullScanSteadyMs = 0;  // 20261031 ZJH 上次全量扫描的单调时刻
    int                             m_nWritesSinceWake = 0;       // 20261031 ZJH 上次唤醒以来写了几张
    bool                            m_bStop = false;              // 20261031 ZJH 要求线程退出
    bool                            m_bWake = false;     // 20261031 ZJH 要求线程立即跑一轮
    QStringList                     m_lstStuckBuckets;   // 本轮一个都删不掉的桶（relDir），下一轮再试
    // 20260927 ZJH 时钟前跳识别
    QString                         m_strLastSeenDay;    // 上次见到的日期（持久化在 <数据根>/db/janitor_state.json）
    qint64                          m_nAnchorWallMs = 0;  // 启动 / 恢复时的墙钟与单调时钟锚点
    qint64                          m_nAnchorSteadyMs = 0;  // 20261031 ZJH 单调时钟锚点
    std::atomic<bool>               m_bOkOpen{true};        // 20261031 ZJH OK 闸门的原子副本，工位线程无锁读
    std::atomic<bool>               m_bNgOpen{true};        // 20261031 ZJH NG 闸门的原子副本，工位线程无锁读
    std::thread                     m_thread;               // 20261031 ZJH 清盘线程
};

}
