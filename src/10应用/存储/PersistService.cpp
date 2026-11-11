#include "PersistService.h"
#include <QCoreApplication>   // 20260930 ZJH P6f：界面文字的翻译
#include "Logger.h"
#include "PersistPolicy.h"
#include "ResponsiveWait.h"   // 20261029 ZJH 审核 A6-4：装配前等写图队列清空的纯等待离开界面线程
#include "StationFrameSource.h"   // 20261111 ZJH isRouteFrameTag：混合工位里挂着路标签的同组帧是读盘路的图
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QThread>
#include <algorithm>
#include <vector>

namespace quartz::app {

// 20260930 ZJH P6f：底栏「存图」格那一句按界面语言——vision::imageSaveModeLabel 给的是中文原文（它还进存储设置的审计摘要与日志，留中文）。
// 这里只给 lupdate 登记这五句，状态快照里按原文取译文
[[maybe_unused]] static const char* const kImageModeLabels[] = {
    QT_TRANSLATE_NOOP("quartz::app::PersistService", "不存图"), QT_TRANSLATE_NOOP("quartz::app::PersistService", "全部存"),  // 20261031 ZJH 存图五种模式的显示文字，只为翻译登记
    QT_TRANSLATE_NOOP("quartz::app::PersistService", "只存 NG"), QT_TRANSLATE_NOOP("quartz::app::PersistService", "只存 OK"),
    QT_TRANSLATE_NOOP("quartz::app::PersistService", "抽样")};

namespace {

constexpr qint64 kGiB = 1024LL * 1024 * 1024;  // 20261031 ZJH 1 GiB 的字节数，配置里的 GB 换算用

// 20260927 ZJH 触发来源 → 库里 trig 列的写法
QString triggerName(abi::TriggerSource s) {
    switch (s) {  // 20261031 ZJH 按触发来源分别取库里的写法
    case abi::TriggerSource::Continuous: return QStringLiteral("continuous");  // 20261031 ZJH 连续采集
    case abi::TriggerSource::Hardware:   return QStringLiteral("hardware");    // 20261031 ZJH 硬触发
    case abi::TriggerSource::Software:   return QStringLiteral("software");    // 20261031 ZJH 软触发
    case abi::TriggerSource::Comm:       return QStringLiteral("comm");        // 20261031 ZJH 通信触发
    }
    return QString();  // 20261031 ZJH 未知来源：写空串
}

}

// 20261031 ZJH 构造：存一份配置快照、可信标记与程序根，线程到 start 才起
PersistService::PersistService(const vision::StorageConfig& cfg, bool bConfigTrusted, const QString& strAppRoot)
    : m_pCfg(std::make_shared<const vision::StorageConfig>(cfg)), m_bConfigTrusted(bConfigTrusted), m_strAppRoot(strAppRoot) {}

PersistService::~PersistService() { stop(); }  // 20261031 ZJH 析构兜底停三条线程并放锁

// 20261031 ZJH 把存储配置里的清盘设置换算成清盘线程用的策略
JanitorPolicy PersistService::janitorPolicyOf(const vision::StorageConfig& cfg, bool bTrusted) {
    JanitorPolicy p;  // 20261031 ZJH 待返回的清盘策略
    p.nMaxBytes = cfg.disk.dMaxGB > 0 ? static_cast<qint64>(cfg.disk.dMaxGB * static_cast<double>(kGiB)) : 0;  // 20261031 ZJH 容量上限：GB 换字节，0 表示不限
    p.nMinFreeBytes = cfg.disk.dMinFreeGB > 0 ? static_cast<qint64>(cfg.disk.dMinFreeGB * static_cast<double>(kGiB)) : 0;  // 20261031 ZJH 最少剩余空间：GB 换字节，0 表示不限
    p.nOkDays = cfg.disk.nOkDays;  // 20261031 ZJH OK 图保留天数
    p.nNgDays = cfg.disk.nNgDays;  // 20261031 ZJH NG 图保留天数
    p.nNgKeepMinDays = cfg.disk.nNgKeepMinDays;  // 20261031 ZJH 容量不够时 NG 图至少保留的天数
    p.bRoll = cfg.disk.whenFull == vision::DiskFullAction::Roll;  // 20261031 ZJH 盘满时滚动删旧图，否则停止存图
    p.bTrusted = bTrusted;                       // 20261031 ZJH 配置不可信时清盘只关闸、不删
    return p;  // 20261031 ZJH 返回换算好的策略
}

// 20261031 ZJH 起落盘出口：定数据根、取独占锁，按写库、清盘、写图起三条线程
bool PersistService::start() {
    if (m_bActive) return true;  // 20261031 ZJH 已经起过：幂等返回成功
    vision::StorageConfig cfg;   // 20261031 ZJH 在锁内拷出的配置副本
    bool bTrusted = true;        // 20261031 ZJH 在锁内拷出的可信标记
    {
        QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与改配置互斥
        cfg = *m_pCfg;                     // 20261031 ZJH 拷一份配置，后面不用再持锁
        bTrusted = m_bConfigTrusted;       // 20261031 ZJH 同时取可信标记
    }
    // 20260927 ZJH 数据根：只在启动时定一次（评审 v2 R23：从 Paths::root() 派生——用例改根即隔离，绝不往 build/Debug 下写）
    m_strDataRoot = cfg.resolvedDataRoot(m_strAppRoot);
    QString strErr;  // 20261031 ZJH 数据根校验失败的原因
    if (!vision::StorageConfig::validateDataRoot(m_strDataRoot, &strErr)) {  // 20261031 ZJH 数据根不合格：整个不落盘
        m_strInactiveWhy = strErr;  // 20261031 ZJH 原因留给状态面板
        QZ_LOGE("Persist", QStringLiteral("不落盘：%1").arg(strErr));            // 20261031 ZJH 记错误日志
        return false;               // 20261031 ZJH 返回失败：本进程不落盘，检测照常
    }
    if (!QDir().mkpath(m_strDataRoot)) {  // 20261031 ZJH 数据根目录建不出来：同样不落盘
        m_strInactiveWhy = QCoreApplication::translate("quartz::app::PersistService", "数据根目录建不出来：%1").arg(m_strDataRoot);  // 20261031 ZJH 原因留给状态面板
        QZ_LOGE("Persist", QStringLiteral("不落盘：%1").arg(m_strInactiveWhy));  // 20261031 ZJH 记错误日志
        return false;                     // 20261031 ZJH 返回失败：本进程不落盘
    }
    // 20260927 ZJH 独占（评审 v2 R22）。陈旧锁时间设 0：本进程要一直持着锁跑几个月，按文件年龄判陈旧的话，
    // 另一个进程 30 s 后就会把它当成崩溃留下的锁删掉；设 0 之后只在持锁进程已经不在时才算陈旧
    m_pLock = std::make_unique<QLockFile>(m_strDataRoot + QStringLiteral("/.quartz_data.lock"));
    m_pLock->setStaleLockTime(0);  // 20261031 ZJH 陈旧时间 0：只在持锁进程已不在时才算陈旧
    if (!m_pLock->tryLock(0)) {    // 20261031 ZJH 立即尝试取锁，取不到说明另一个进程占着
        qint64 nPid = 0;           // 20261031 ZJH 占锁进程的 PID
        QString strHost, strApp;   // 20261031 ZJH 占锁进程所在主机与程序名
        m_pLock->getLockInfo(&nPid, &strHost, &strApp);  // 20261031 ZJH 读出锁文件里记的占用者信息
        // 20261031 ZJH 把占用者写进不落盘原因，提示各配各的数据根
        m_strInactiveWhy = QCoreApplication::translate("quartz::app::PersistService", "数据根目录 %1 已被另一个进程占用（%2，PID %3）——同一台机上开了两个程序时要各配各的数据根")
                               .arg(m_strDataRoot, strApp).arg(nPid);
        QZ_LOGE("Persist", QStringLiteral("不落盘：%1").arg(m_strInactiveWhy));  // 20261031 ZJH 记错误日志
        m_pLock.reset();  // 20261031 ZJH 没拿到锁，放掉锁对象
        return false;     // 20261031 ZJH 返回失败：本进程不落盘
    }
    // 20260927 ZJH 起：写库 → 清盘 → 写图（回报的消费者先起）。写库与清盘互相要对方：写库的修剪要问清盘核过的「今天」
    // （时钟前跳暂停时一起停），清盘删了图要告诉写库。写库先建，用一个原子格子晚一步拿到清盘的指针——拿到之前
    // 修剪看到无效日期、只是晚一轮，不会错删
    auto pJanHolder = std::make_shared<std::atomic<DiskJanitor*>>(nullptr);
    RecordStore::Config rc;  // 20261031 ZJH 写库线程的配置
    rc.strDbPath = m_strDataRoot + QStringLiteral("/db/records.sqlite");  // 20261031 ZJH 记录库文件放在数据根下的 db 目录
    rc.nRecordDays = cfg.nRecordDays;  // 20261031 ZJH 记录保留天数
    // 20261031 ZJH 写库修剪时问清盘核过的「今天」，清盘还没建好时给无效日期
    rc.fnToday = [pJanHolder] {
        DiskJanitor* p = pJanHolder->load();  // 20261031 ZJH 原子读出清盘指针
        return p ? p->retentionToday() : QDate();  // 20261031 ZJH 清盘还没挂上就给无效日期，这一轮不修剪
    };
    m_pStore = std::make_unique<RecordStore>(rc);  // 20261031 ZJH 建写库线程对象
    m_pStore->start();  // 20261031 ZJH 先起写库，它是回报的最终消费者
    RecordStore* pStore = m_pStore.get();          // 20261031 ZJH 裸指针给清盘回调用，写库比清盘后析构
    DiskJanitor::Config jc;                        // 20261031 ZJH 清盘线程的配置
    jc.strDataRoot = m_strDataRoot;                // 20261031 ZJH 清盘管的根目录就是数据根
    // 20260927 ZJH 清盘删了哪些图 → 写库把那些行标成「已清理」（清盘线程上调；走写库的预留格）。
    // 裸指针安全：成员声明顺序保证写库比清盘后析构，stop() 也是先停清盘、后停写库
    jc.fnPurged = [pStore](const QStringList& lst) { pStore->submit(RecordOp::purge(lst)); };
    m_pJanitor = std::make_unique<DiskJanitor>(jc);  // 20261031 ZJH 建清盘线程对象
    pJanHolder->store(m_pJanitor.get());             // 20261031 ZJH 让写库的「今天」回调能拿到清盘
    m_pJanitor->setPolicy(janitorPolicyOf(cfg, bTrusted));  // 20261031 ZJH 按当前配置下发清盘策略
    m_pJanitor->start();  // 20261031 ZJH 起清盘
    vision::ImageWriter::Config wc;                  // 20261031 ZJH 写图线程的配置
    wc.nCapacity = 64;   // 20260927 ZJH 固定一个宽裕的上限：真正限流的是每相机的在途令牌（评审 v2 R7/线程 8）
    m_pWriter = std::make_unique<vision::ImageWriter>(wc);  // 20261031 ZJH 建写图线程对象
    m_pWriter->start();  // 20261031 ZJH 最后起写图，它是回报的生产者
    m_bActive = true;    // 20261031 ZJH 标记已起，工位线程从此开始落盘
    m_strInactiveWhy.clear();  // 20261031 ZJH 清掉上次的不落盘原因
    QZ_LOGI("Persist", QStringLiteral("落盘出口已起：数据根 %1；%2").arg(m_strDataRoot, cfg.summary()));  // 20261031 ZJH 记一条起好的日志，带数据根与配置摘要
    return true;               // 20261031 ZJH 返回成功
}

// 20261031 ZJH 停落盘出口并放掉数据根锁，可重复调用
void PersistService::stop() {
    // 20260927 ZJH 停：写图 → 清盘 → 写库（生产者先停、消费者后停，最后一批回报才不会被拒，评审 v2 R15）
    if (m_pWriter) m_pWriter->stop();
    if (m_pJanitor) m_pJanitor->stop();  // 20261031 ZJH 再停清盘
    if (m_pStore) m_pStore->stop();      // 20261031 ZJH 最后停写库，前两者的回报都已收进来
    m_bActive = false;                   // 20261031 ZJH 标记不再落盘
    if (m_pLock) {                       // 20261031 ZJH 持着数据根锁就放掉
        m_pLock->unlock();               // 20261031 ZJH 解锁，删掉锁文件
        m_pLock.reset();                 // 20261031 ZJH 放掉锁对象
    }
}

// 20261031 ZJH 此刻的配置是否可信
bool PersistService::configTrusted() const {
    QMutexLocker locker(&m_cfgMutex);   // 20261024 ZJH 与 applyConfig 同一把锁
    return m_bConfigTrusted;            // 20261031 ZJH 返回可信标记
}

// 20261031 ZJH 现改现生效：换配置快照，并把清盘策略与保留天数下发给线程
void PersistService::applyConfig(const vision::StorageConfig& cfg, bool bConfigTrusted) {
    {
        QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与读配置的各处互斥
        m_pCfg = std::make_shared<const vision::StorageConfig>(cfg);  // 20261031 ZJH 整份换成新的配置快照，旧快照由持有者自己放
        m_bConfigTrusted = bConfigTrusted;  // 20261031 ZJH 同时换可信标记
    }
    if (m_pJanitor) m_pJanitor->setPolicy(janitorPolicyOf(cfg, bConfigTrusted));  // 20261031 ZJH 清盘已起：按新配置换策略
    if (m_pStore) m_pStore->setRecordDays(cfg.nRecordDays);                       // 20261031 ZJH 写库已起：换保留天数
    QZ_LOGI("Persist", QStringLiteral("落盘设置已更新：%1").arg(cfg.summary()));          // 20261031 ZJH 记一条配置更新日志
}

// 20261031 ZJH 取一份当前配置的拷贝
vision::StorageConfig PersistService::config() const {
    QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与改配置互斥
    return *m_pCfg;                    // 20261031 ZJH 返回拷贝
}

// 20261031 ZJH 人工确认日期无误后，恢复按天清理
void PersistService::resumeRetention() {
    if (m_pJanitor) m_pJanitor->resumeRetention();  // 20261031 ZJH 清盘已起才转发
}

// 20261031 ZJH 估算按新配置下一轮清理会删什么，返回给对话框的一句话
QString PersistService::previewCleanup(const vision::StorageConfig& cfg) const {
    if (!m_pJanitor) return QCoreApplication::translate("quartz::app::PersistService", "出口没有起来，估不了");  // 20261031 ZJH 清盘没起：估不了
    bool bTrusted = true;  // 20261031 ZJH 当前的可信标记
    {
        QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与改配置互斥
        bTrusted = m_bConfigTrusted;       // 20261031 ZJH 取可信标记
    }
    const CleanupPreview pv = m_pJanitor->previewCleanup(janitorPolicyOf(cfg, bTrusted));  // 20261031 ZJH 让清盘按新策略试算一遍，不真删
    if (pv.nFiles == 0) return QCoreApplication::translate("quartz::app::PersistService", "按现在的占用，不会多删");  // 20261031 ZJH 一张都不会多删
    // 20261031 ZJH 涉及的日期：不超过 3 天逐个列，多了只写首尾与天数
    const QString strDays = pv.lstDays.size() <= 3 ? pv.lstDays.join(QCoreApplication::translate("quartz::app::PersistService", "、"))
                                                    : QCoreApplication::translate("quartz::app::PersistService", "%1 至 %2 共 %3 天").arg(pv.lstDays.first(), pv.lstDays.last()).arg(pv.lstDays.size());
    // 20261031 ZJH 拼出张数、大约 MB、NG 张数与日期
    return QCoreApplication::translate("quartz::app::PersistService", "删 %1 张图（约 %2 MB），其中 NG %3 张；涉及 %4")
        .arg(pv.nFiles).arg(pv.nBytes / 1048576).arg(pv.nNgFiles).arg(strDays);
}

// 20261031 ZJH 记录库文件的位置，出口没起时为空
QString PersistService::dbPath() const {
    return m_strDataRoot.isEmpty() ? QString() : m_strDataRoot + QStringLiteral("/db/records.sqlite");  // 20261031 ZJH 数据根定下来了才拼出库文件路径
}

// 20261031 ZJH 新一次装配开始：等写图队列清空，再清掉上一次装配的登记
void PersistService::beginAssembly(const QString& strRecipe) {
    // 20260927 ZJH 等写图队列清空（评审 v2 R9）：工位已停，不会再有新图；在途令牌全还回来 = 队列里没有旧相机的帧了
    // 20261029 ZJH 审核 A6-4（HC13 设计 R2-4「停线 / 装配里的纯等待离开界面线程」）：这段只读一个原子量的纯等待包进 ResponsiveWait——
    // 20261029 ZJH 界面模式下放临时线程、界面线程局部循环里照常重画与走定时器（原来在界面线程上 msleep 轮询最长 m_nQuiesceMs = 5 s，窗口「未响应」）；
    // 20261029 ZJH 无头、用例、工作线程上就地等，与原来逐字相同。改登记表的那几行（下面）留在调用线程
    const std::shared_ptr<std::atomic<int>> pInFlight = m_pInFlightTotal;   // 20261029 ZJH 在途总数（按值带进临时线程，不碰 this 的别的成员）
    const int nQuiesceMs = m_nQuiesceMs;                                    // 20261029 ZJH 最长等多久
    // 20261031 ZJH 在临时线程或就地等在途归零，最多等 nQuiesceMs
    foundation::ResponsiveWait::run([pInFlight, nQuiesceMs] {
        QElapsedTimer t;   // 20260927 ZJH 计时
        t.start();         // 20261031 ZJH 开始计时
        while (pInFlight->load() > 0 && t.elapsed() < nQuiesceMs) QThread::msleep(10);   // 20260927 ZJH 每 10 ms 看一次在途还剩多少
    });
    if (m_pInFlightTotal->load() > 0) {  // 20261031 ZJH 等到超时仍有图在写：只告警、照常往下
        QZ_LOGW("Persist", QStringLiteral("装配前等写图队列清空超时（%1 ms，还有 %2 张在写）：旧相机的池会晚一点放掉")   // 20261031 ZJH 记警告：旧相机的池会晚一点放
                               .arg(m_nQuiesceMs).arg(m_pInFlightTotal->load()));
    }
    int nK = 0;  // 20261031 ZJH 当前配置的每相机在途上限
    {
        QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与改配置互斥
        nK = m_pCfg->nInFlightPerCamera;   // 20261031 ZJH 读出每相机在途上限
    }
    QMutexLocker locker(&m_asmMutex);      // 20261031 ZJH 下面改登记表，持装配锁
    m_strRecipe = strRecipe;               // 20261031 ZJH 记下这次装配的方案名
    m_mapStations.clear();                 // 20261031 ZJH 清掉上次登记的工位
    m_mapRoutes.clear();                   // 20261111 ZJH 清掉上次登记的各路帧标签
    m_setSimCameras.clear();               // 20261031 ZJH 清掉上次登记的模拟相机
    m_nAssembledK = nK;                    // 20261031 ZJH 记下装配时预留进池块的上限
}

// 20261031 ZJH 登记一个本地工位，并保证它有抽样计数器
void PersistService::noteStation(const QString& strStation, bool bFileSource, const QStringList& lstCameras) {
    QMutexLocker locker(&m_asmMutex);  // 20261031 ZJH 持装配锁改登记表
    m_mapStations.insert(strStation, StationInfo{bFileSource, lstCameras});  // 20261031 ZJH 记下来源类型与消费的相机
    if (!m_mapSampleCounters.contains(strStation)) m_mapSampleCounters.insert(strStation, std::make_shared<std::atomic<quint64>>(0));  // 20261031 ZJH 抽样计数器只增不删，换型后接着数
}

// 20261111 ZJH 多路存图：登记多图像源工位的各路帧标签（流程顺序），文件名后缀序号按它在表里的位置定
void PersistService::noteStationRoutes(const QString& strStation, const QStringList& lstRouteTags) {
    QMutexLocker locker(&m_asmMutex);  // 20261111 ZJH 持装配锁改登记表
    if (lstRouteTags.isEmpty()) m_mapRoutes.remove(strStation);      // 20261111 ZJH 空表 = 不分路：撤掉旧登记
    else m_mapRoutes.insert(strStation, lstRouteTags);                // 20261111 ZJH 记下各路帧标签（同名工位覆盖）
}

// 20261031 ZJH 登记一台相机，只记模拟的那些
void PersistService::noteCamera(const QString& strCamera, bool bSimulated) {
    QMutexLocker locker(&m_asmMutex);  // 20261031 ZJH 持装配锁改登记表
    if (bSimulated) m_setSimCameras.insert(strCamera);  // 20261031 ZJH 是模拟相机才加进集合
}

// 20261031 ZJH 每台相机给落盘出口预留几块池块
int PersistService::inFlightReserve() const {
    QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与改配置互斥
    return m_pCfg->nInFlightPerCamera;  // 20261031 ZJH 就是每相机在途上限
}

// 20261031 ZJH 取某个键的在途计数格，没有就新建一个
std::shared_ptr<std::atomic<int>> PersistService::inFlightCell(const QString& strKey) {
    QMutexLocker locker(&m_cellMutex);  // 20261031 ZJH 计数格表的锁
    auto it = m_mapCells.find(strKey);  // 20261031 ZJH 按键查找
    if (it != m_mapCells.end()) return it.value();  // 20261031 ZJH 已有：直接返回
    auto pCell = std::make_shared<std::atomic<int>>(0);  // 20261031 ZJH 新建一个从 0 起的计数格
    m_mapCells.insert(strKey, pCell);                    // 20261031 ZJH 登记进表，之后不再删
    return pCell;  // 20261031 ZJH 返回新格
}

// 20261031 ZJH 取一个在途令牌：计数格加 1，令牌析构时减回去
std::shared_ptr<void> PersistService::acquireToken(const QString& strKey, int nLimit) {
    if (nLimit <= 0) return nullptr;  // 20261031 ZJH 上限不为正：一张都不许写
    std::shared_ptr<std::atomic<int>> pCell = inFlightCell(strKey);  // 20261031 ZJH 这个键的计数格
    // 20260927 ZJH 比较交换：取号与判断上限一步完成（评审线程 10：先 ++ 再构造令牌之间若抛异常，这一格就永远漏了）
    int n = pCell->load();
    do {  // 20261031 ZJH 比较交换循环：没到上限才加 1
        if (n >= nLimit) return nullptr;  // 20261031 ZJH 已到上限：取不到令牌
    } while (!pCell->compare_exchange_weak(n, n + 1));  // 20261031 ZJH 被别的线程抢先改了就用新值重试
    std::shared_ptr<std::atomic<int>> pTotal = m_pInFlightTotal;  // 20261031 ZJH 在途总数格，删除器也要捕获它
    ++*pTotal;  // 20261031 ZJH 在途总数加 1
    // 20260927 ZJH 删除器只做两次原子减、不拿锁：它会在写图线程上、甚至在 AsyncSink 的锁外逐条析构时被调。
    // 存的指针**必须非空**：shared_ptr 的布尔判断看的是存的指针、不是有没有控制块——(nullptr, 删除器) 构出来的令牌判空为真，
    // 调用方 if (!pToken) 会当成「没取到」（踩过：所有图都记成被拒、令牌当场析构）。存计数格的地址，删除器里不用它
    return std::shared_ptr<void>(pCell.get(), [pCell, pTotal](void*) {
        --*pCell;  // 20261031 ZJH 令牌析构：本键在途减 1
        --*pTotal;  // 20261031 ZJH 在途总数减 1
    });
}

// 20261031 ZJH 落盘出口入口：转交实际处理，把一切异常接住只记日志
void PersistService::onRecord(const vision::RunRecord& rec) {
    // 20260927 ZJH 工位线程上**绝不抛**：HException 不是 std::exception，只能 catch(...)（评审线程 10）
    try {
        onRecordImpl(rec);  // 20261031 ZJH 实际处理
    } catch (const std::exception& e) {  // 20261031 ZJH 标准异常：记下工位与异常文字
        QZ_LOGE("Persist", QStringLiteral("落盘出口处理 %1 的记录时抛异常：%2").arg(rec.strStation, QString::fromUtf8(e.what())));  // 20261031 ZJH 记错误日志
    } catch (...) {         // 20261031 ZJH 其它异常（如 HALCON 异常）
        QZ_LOGE("Persist", QStringLiteral("落盘出口处理 %1 的记录时抛异常").arg(rec.strStation));  // 20261031 ZJH 记错误日志
    }
}

// 20261031 ZJH 处理一条运行记录：定来源、定图的命运、插行、交写图、更新今日计数
void PersistService::onRecordImpl(const vision::RunRecord& rec) {
    if (!m_bActive) return;  // 20261031 ZJH 出口没起：不处理
    std::shared_ptr<const vision::StorageConfig> pCfg;  // 20261031 ZJH 本次用的配置快照
    {
        QMutexLocker locker(&m_cfgMutex);               // 20261031 ZJH 与改配置互斥
        pCfg = m_pCfg;  // 20261031 ZJH 只拷 shared_ptr，改配置时整份换不影响这里
    }
    const vision::StorageConfig& cfg = *pCfg;           // 20261031 ZJH 后面都按这份快照读
    if (!cfg.bEnabled) return;  // 20261031 ZJH 总开关关着：不落盘

    // ---- 来源：相机 / 模拟 / 文件（评审 v2 R1）----
    StationInfo si;
    QString strRecipe;  // 20261031 ZJH 当前装配的方案名
    int nAssembledK = 0;  // 20261031 ZJH 装配时预留的每相机在途上限
    bool bCamSim = false;  // 20261031 ZJH 这条记录是否来自模拟相机
    std::shared_ptr<std::atomic<quint64>> pCounter;  // 20261031 ZJH 本工位的抽样计数器
    QStringList lstSlots;      // 20261111 ZJH 多路存图：这个工位各路的固定位置表（路工位 = 登记的帧标签；相机工位 = 它消费的相机，去重保序）
    bool bRouteStation = false;  // 20261111 ZJH 是否登记过路表（多图像源工位）：主帧也按自己在表里的位置给后缀
    {
        QMutexLocker locker(&m_asmMutex);            // 20261031 ZJH 持装配锁读登记表
        si = m_mapStations.value(rec.strStation);    // 20261031 ZJH 本工位的登记信息，没登记就是缺省值
        strRecipe = m_strRecipe;                     // 20261031 ZJH 方案名
        nAssembledK = m_nAssembledK;                 // 20261031 ZJH 装配时的在途上限
        // 20261109 ZJH CPK 统计 P3：有帧、且帧是这个工位登记的相机来的（或工位没登记相机）才按帧定；对位工位的节拍帧（相机名「装配节拍」，
        // 不是任何一台登记过的相机）按下面工位登记的相机定——它登记的是拍照位置用的相机（SolutionAssembler），有一台真相机就是 camera
        if (rec.pFrame && (si.lstCameras.isEmpty() || si.lstCameras.contains(rec.pFrame->strCamera))) {
            bCamSim = m_setSimCameras.contains(rec.pFrame->strCamera);  // 20261031 ZJH 相机登记为模拟就算模拟
        } else {           // 20261031 ZJH 没有帧（超时记录）；20261109 ZJH P3：或帧不是工位登记的相机来的（对位工位的节拍帧）
            // 20260927 ZJH 超时记录没有帧：按工位消费的相机定——全是模拟才算模拟
            bCamSim = !si.lstCameras.isEmpty();
            for (const QString& strCam : si.lstCameras) {  // 20261031 ZJH 逐台看工位消费的相机
                if (!m_setSimCameras.contains(strCam)) bCamSim = false;  // 20261031 ZJH 有一台不是模拟就不算模拟
            }
        }
        pCounter = m_mapSampleCounters.value(rec.strStation);            // 20261031 ZJH 取本工位的抽样计数器，可能为空
        lstSlots = m_mapRoutes.value(rec.strStation);                    // 20261111 ZJH 多图像源工位登记的路表
        bRouteStation = !lstSlots.isEmpty();                             // 20261111 ZJH 登记过路表就是路工位
        if (!bRouteStation) {   // 20261111 ZJH 相机工位：用它消费的相机表（去重保序）当位置表
            for (const QString& strCam : si.lstCameras) {   // 20261111 ZJH 逐台相机
                // 20261111 ZJH 评审：空名不占位置（与 stationTriggerCameras 同口径：非空且没出现过才收），否则 {"", A, B} 里 B 会跳成 _C3
                if (!strCam.isEmpty() && !lstSlots.contains(strCam)) lstSlots << strCam;   // 20261111 ZJH 同一台相机只占一个位置
            }
        }
    }
    const QString strOrigin = si.bFileSource ? QStringLiteral("file") : (bCamSim ? QStringLiteral("sim") : QStringLiteral("camera"));  // 20261031 ZJH 来源：文件、模拟或真相机
    const bool bReplay = strOrigin != QStringLiteral("camera");          // 20261031 ZJH 不是真相机的都算回放
    if (bReplay && !cfg.bIncludeSimulated) return;                       // 20261031 ZJH 回放来源且配置不收：整条不落盘
    const qint64 nWallMs = rec.nWallMs != 0 ? rec.nWallMs : QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 记录没带墙钟时间就用当前时间

    // ---- 定这张图的命运（评审 v2 R11：先定、再插行、再交写）----
    // 20260927 ZJH 抽样计数器是原子，decideImage 要普通指针：读出来算、再写回（同一工位同时只有一条线程在跑，读改写不会交错）
    quint64 nCount = pCounter ? pCounter->load() : 0;
    // 20261010 ZJH Q1 装配工位：节拍帧有帧没像素（hoImage 没初始化）——按「没有图」定命运，不拿空图去写盘（写不了还会算一张失败的图）
    const bool bHasPixels = rec.bHasFrame && rec.pFrame != nullptr && rec.pFrame->hoImage.IsInitialized();
    // 20261031 ZJH 按本工位的存图策略、判定、有无像素、是否中止定是否存图与格式
    const vision::ImageDecision d = vision::decideImage(cfg.policyFor(rec.strStation), rec.bOk, bHasPixels, rec.report.bAborted, &nCount);
    if (pCounter) pCounter->store(nCount);  // 20261031 ZJH 写回推进后的抽样计数
    ImageState state = ImageState::None;    // 20261031 ZJH 图的最终状态，缺省不存
    QString strRel;  // 20261031 ZJH 图相对数据根的路径
    vision::ImageWriteJob job;              // 20261031 ZJH 交给写图线程的任务
    bool bGateOpen = true;   // 20261111 ZJH 清盘的闸开着没有（同组帧也看它；没要存图时无意义）
    int nMainRoute = 0;      // 20261111 ZJH 主帧这一路在工位里的固定位置（路工位按帧标签查路表；相机工位主帧恒为第一台 = 0）
    if (d.bSave) {   // 20261031 ZJH 策略说要存
        // 20260929 ZJH 16 位图：先按这一帧的图定实际能存的格式（bmp / jpeg 装不下 16 位时改 png），再算路径——
        // 库里记的路径与盘上的文件必须是同一个扩展名（d.bSave 为真时帧一定在，见 decideImage 的入参）
        const QString strFormat = vision::ImageWriter::storableFormat(d.strFormat, rec.pFrame->hoImage);
        QString strHalcon, strExt;  // 20261031 ZJH HALCON 格式名与扩展名
        vision::ImageWriter::formatSpec(strFormat, d.nJpegQuality, &strHalcon, &strExt);  // 20261031 ZJH 按格式取 HALCON 的写法与扩展名
        // 20261031 ZJH 按产线或回放子树、日期、工位、判定、件号与轮次拼出相对路径
        // 20261111 ZJH 多路存图：路工位的主帧可能不是第一路（第一路这一拍没图，下一路顶上），后缀按帧标签在路表里的固定位置给，保证同一路每件的后缀稳定
        if (bRouteStation) nMainRoute = std::max(0, static_cast<int>(lstSlots.indexOf(rec.pFrame->strCamera)));   // 20261111 ZJH 标签不在表里按第一路
        strRel = vision::imageRelPath(QLatin1String(bReplay ? vision::kImageTreeReplay : vision::kImageTreeProd), nWallMs, rec.strStation,
                                      rec.bOk, rec.nPartNo, rec.nRunSeq, strExt, nMainRoute);
        bGateOpen = rec.bOk ? m_pJanitor->okOpen() : m_pJanitor->ngOpen();     // 20261031 ZJH 按判定看清盘的 OK 闸或 NG 闸
        if (!bGateOpen) {  // 20261031 ZJH 闸关着（盘紧张）：不存
            state = ImageState::Gated;  // 20261031 ZJH 记成被闸拦下
            ++m_nImagesGated;           // 20261031 ZJH 计数
        } else {                        // 20261031 ZJH 闸开着：取在途令牌
            // 20260927 ZJH 在途上限：装配时预留进池块的 K 与当前配置取小者；OK 最多占 K-1 格，给 NG 留一格（评审 v2 R6）
            const int nK = std::min(nAssembledK, cfg.nInFlightPerCamera);
            const int nLimit = rec.bOk && nK >= 2 ? nK - 1 : nK;  // 20261031 ZJH OK 图最多占 K-1 格，K 不足 2 时不留
            const QString strKey = si.bFileSource ? QStringLiteral("station:") + rec.strStation : rec.pFrame->strCamera;  // 20261031 ZJH 文件来源按工位计在途，相机来源按相机计
            std::shared_ptr<void> pToken = acquireToken(strKey, nLimit);  // 20261031 ZJH 取在途令牌
            if (!pToken) {  // 20261031 ZJH 在途已满：这张不写
                state = ImageState::Rejected;  // 20261031 ZJH 记成被拒
                ++m_nImagesRejected;           // 20261031 ZJH 计数
            } else {        // 20261031 ZJH 取到令牌：组写图任务
                state = ImageState::Queued;    // 20261031 ZJH 记成已入队
                job.pToken = std::move(pToken);  // 20261031 ZJH 令牌跟着任务走，写完析构就还格
                // 20261111 ZJH 评审：保活用「清空了同组帧的外壳帧」——整组 rec.pFrame 会顺带钉住同组各相机的池块，而同组帧现在各有自己的写图任务（各自保活）。
                // 外壳只拷句柄（pKeepAlive 池引用 + HImage 句柄共享像素、不拷像素），仍持住主帧自己的池块与像素
                auto pShell = std::make_shared<abi::Frame>(*rec.pFrame);   // 20261111 ZJH 主帧的外壳拷贝
                pShell->vecPeers.clear();                                  // 20261111 ZJH 不再带同组帧
                job.pKeepAlive = pShell;         // 20261031 ZJH 帧的保活指针，写完前池块不放
                job.hoImage = rec.pFrame->hoImage;  // 20261031 ZJH 要写的图
                job.strPath = m_strDataRoot + QLatin1Char('/') + strRel;  // 20261031 ZJH 绝对路径：数据根拼相对路径
                job.strFormat = strFormat;   // 20260929 ZJH 16 位图：与算路径用的是同一个
                job.nJpegQuality = d.nJpegQuality;                        // 20261031 ZJH JPEG 质量
                RecordStore* pStore = cfg.bRecords ? m_pStore.get() : nullptr;  // 20261031 ZJH 关了写库就不往库里回报
                DiskJanitor* pJan = m_pJanitor.get();                     // 20261031 ZJH 清盘，写成后记账用
                const QString strRelCopy = strRel;                        // 20261031 ZJH 拷一份相对路径给回调
                // 20261031 ZJH 写完回调：在写图线程上调，带成败、字节数与错误原因
                job.fnDone = [this, pStore, pJan, strRelCopy](bool bOk, const QString&, qint64 nBytes, const QString& strErr) {
                    // 20260927 ZJH 写图线程上：写成 → 清盘记账；失败 → 库里改成「写失败」并记下原因
                    if (bOk) {
                        ++m_nImagesWritten;  // 20261031 ZJH 写成计数
                        pJan->noteWritten(strRelCopy, nBytes);  // 20261031 ZJH 告诉清盘这张图的大小，计入占用
                    } else {                 // 20261031 ZJH 写失败
                        ++m_nImagesFailed;                      // 20261031 ZJH 失败计数
                        {
                            QMutexLocker locker(&m_statMutex);  // 20261031 ZJH 护最近错误
                            m_strLastImageError = strErr;       // 20261031 ZJH 记下最近一次失败原因
                        }
                        if (pStore) pStore->submit(RecordOp::imageState(strRelCopy, ImageState::Failed));  // 20261031 ZJH 开着写库就把这一行改成写失败
                    }
                };
            }
        }
    }

    // ---- 多路存图：同组帧各提交一个写图任务（存不存只看上面对这一件的那一次决定，各路同存同不存；抽样计数不再前进）----
    // 20261111 ZJH 主路被令牌 / 队列拒绝不影响同组帧；清盘闸关着（主路记成停存）时同组帧也不存。每一路按自己的 strCamera 取在途令牌，各自受限
    std::vector<vision::ImageWriteJob> vecPeerJobs;   // 20261111 ZJH 同组帧的写图任务，行插完后随主路一起提交
    if (d.bSave && bGateOpen && rec.pFrame && !rec.pFrame->vecPeers.empty()) {
        QSet<int> setUsedRoutes;           // 20261111 ZJH 已占用的路序号（主路先占），同一序号不写两次
        setUsedRoutes.insert(nMainRoute);  // 20261111 ZJH 主路的序号
        int nFallbackRoute = std::max(1, static_cast<int>(lstSlots.size()));   // 20261111 ZJH 标签不在位置表里的同组帧排在表后面（不会撞上表内的序号）
        const int nK = std::min(nAssembledK, cfg.nInFlightPerCamera);   // 20261111 ZJH 与主路同一个在途上限口径
        const int nLimit = rec.bOk && nK >= 2 ? nK - 1 : nK;            // 20261111 ZJH OK 图最多占 K-1 格
        const QLatin1String strTree(bReplay ? vision::kImageTreeReplay : vision::kImageTreeProd);   // 20261111 ZJH 与主路同一棵子树
        for (const abi::FramePtr& pPeer : rec.pFrame->vecPeers) {   // 20261111 ZJH 逐个同组帧
            if (!pPeer || !pPeer->hoImage.IsInitialized()) continue;   // 20261111 ZJH 空帧 / 没像素的帧：这一路这一拍没图，不存
            int nRoute = static_cast<int>(lstSlots.indexOf(pPeer->strCamera));   // 20261111 ZJH 这一路在工位里的固定位置（不是它在 vecPeers 里的下标）
            if (nRoute < 0) nRoute = nFallbackRoute++;   // 20261111 ZJH 认不出的标签：排在表后面
            if (setUsedRoutes.contains(nRoute)) continue;   // 20261111 ZJH 序号已被占（同一路出现两次）：不重复写
            // 20261111 ZJH 混合工位（相机来源 + 读盘图像源）：相机工位里挂着路标签的同组帧就是读盘路的图——不是相机拍的，照纯读盘工位的做法按回放来源处理：
            // 进 images_replay 子树、受「回放来源也落盘」开关约束（关着就不存，相机的帧与库行不受影响）；不进生产图库
            const bool bPeerDisk = !si.bFileSource && vision::isRouteFrameTag(pPeer->strCamera);   // 20261111 ZJH 这一路是不是混合工位里的读盘路
            if (bPeerDisk && !cfg.bIncludeSimulated) continue;   // 20261111 ZJH 回放来源不落盘：这一路不存（序号不占，后面的路不受影响）
            setUsedRoutes.insert(nRoute);   // 20261111 ZJH 占住这个序号
            const QString strPeerFormat = vision::ImageWriter::storableFormat(d.strFormat, pPeer->hoImage);   // 20261111 ZJH 16 位图改 png：每一路各按自己的图定
            QString strPeerHalcon, strPeerExt;   // 20261111 ZJH HALCON 格式名与扩展名（格式名这里用不上）
            vision::ImageWriter::formatSpec(strPeerFormat, d.nJpegQuality, &strPeerHalcon, &strPeerExt);   // 20261111 ZJH 取扩展名
            const QString strPeerTree = bPeerDisk ? QString(QLatin1String(vision::kImageTreeReplay)) : QString(strTree);   // 20261111 ZJH 读盘路进回放子树，其余路与主路同一棵
            const QString strPeerRel = vision::imageRelPath(strPeerTree, nWallMs, rec.strStation, rec.bOk, rec.nPartNo, rec.nRunSeq, strPeerExt, nRoute);   // 20261111 ZJH 这一路的相对路径
            // 20261111 ZJH 令牌键：相机来源按相机名；文件来源与混合工位的读盘路按「工位 + 路标签」（路标签只在工位内唯一，不同工位的同名图像源节点不能共用一格）
            const QString strPeerKey = (si.bFileSource || bPeerDisk) ? QStringLiteral("station:") + rec.strStation + QLatin1Char('|') + pPeer->strCamera : pPeer->strCamera;
            std::shared_ptr<void> pPeerToken = acquireToken(strPeerKey, nLimit);   // 20261111 ZJH 取这一路的在途令牌
            if (!pPeerToken) {   // 20261111 ZJH 这一路在途已满：只丢这一路，计入被拒统计，主路与库行不受影响
                ++m_nImagesRejected;   // 20261111 ZJH 计数
                continue;              // 20261111 ZJH 看下一路
            }
            vision::ImageWriteJob peerJob;   // 20261111 ZJH 这一路的写图任务
            peerJob.pToken = std::move(pPeerToken);   // 20261111 ZJH 令牌跟着任务走
            peerJob.pKeepAlive = pPeer;               // 20261111 ZJH 同组帧自己的保活指针：帧外壳持着它的池块 / 像素，写完前不放
            peerJob.hoImage = pPeer->hoImage;         // 20261111 ZJH 要写的图（只拷句柄，工位线程上不拷像素）
            peerJob.strPath = m_strDataRoot + QLatin1Char('/') + strPeerRel;   // 20261111 ZJH 绝对路径
            peerJob.strFormat = strPeerFormat;        // 20261111 ZJH 与算路径用的同一个格式
            peerJob.nJpegQuality = d.nJpegQuality;    // 20261111 ZJH JPEG 质量
            DiskJanitor* pPeerJan = m_pJanitor.get();   // 20261111 ZJH 清盘，写成后记账用
            // 20261111 ZJH 写完回调（写图线程上）：写成 → 清盘记账；失败 → 只计数并记最近错误。库里的 image 只记主路，同组帧不碰库行
            peerJob.fnDone = [this, pPeerJan, strPeerRel](bool bOk, const QString&, qint64 nBytes, const QString& strErr) {
                if (bOk) {   // 20261111 ZJH 写成
                    ++m_nImagesWritten;   // 20261111 ZJH 写成计数
                    pPeerJan->noteWritten(strPeerRel, nBytes);   // 20261111 ZJH 告诉清盘这张图的大小，计入占用
                } else {     // 20261111 ZJH 写失败
                    ++m_nImagesFailed;   // 20261111 ZJH 失败计数
                    QMutexLocker locker(&m_statMutex);   // 20261111 ZJH 护最近错误
                    m_strLastImageError = strErr;        // 20261111 ZJH 记下最近一次失败原因
                }
            };
            vecPeerJobs.push_back(std::move(peerJob));   // 20261111 ZJH 收下，行插完后提交
        }
    }

    // ---- 插行（带最终图状态）----
    if (cfg.bRecords && m_pStore) {
        RunRow row;  // 20261031 ZJH 要插进库的一行
        row.nTsMs = nWallMs;  // 20261031 ZJH 时刻
        row.strStation = rec.strStation;  // 20261031 ZJH 工位名
        row.strRecipe = strRecipe;        // 20261031 ZJH 方案名
        row.nRunSeq = rec.nRunSeq;        // 20261031 ZJH 轮次序号
        row.nFrameId = rec.nFrameId;      // 20261031 ZJH 帧号
        row.nPartNo = rec.nPartNo;        // 20261031 ZJH 件号
        row.bOk = rec.bOk;                // 20261031 ZJH 判定
        row.bAborted = rec.report.bAborted;  // 20261031 ZJH 是否中止
        row.bHasFrame = rec.bHasFrame;       // 20261031 ZJH 是否有帧
        row.strOrigin = strOrigin;           // 20261031 ZJH 来源
        row.strTrigger = triggerName(rec.source);  // 20261031 ZJH 触发来源
        row.nTotalUs = rec.report.nTotalUs;        // 20261031 ZJH 整轮耗时（微秒）
        row.strImage = state == ImageState::None ? QString() : strRel;  // 20261031 ZJH 不存图就留空，否则记相对路径
        row.imageState = state;                // 20261031 ZJH 图的最终状态，行先于图入队
        if (rec.pDisplay) {                    // 20261031 ZJH 有显示包：带上读数与各节点简况
            row.items = rec.pDisplay->items;   // 20260927 ZJH 隐式共享的 O(1) 拷贝；DisplayPack 建好后只读，跨线程只读安全
            row.nodes = rec.pDisplay->nodes;   // 20261031 ZJH 各节点简况
        }
        // 20261109 ZJH CPK 统计 P2：这一件随件落盘的数（对位结果键 + 选中的工具字段；工位线程上已抄好，隐式共享的 O(1) 拷贝）——
        // 同一件的记录带着自己的数一起入写库队列，与 items 同一行落库
        row.mapVals = rec.mapVals;
        // 20261021 ZJH HC13-P3（设计 R3-2）：漏检记录（硬触发丢帧）没有显示包——在「没通过的节点」一栏写明原因，
        // 库里 / 导出的 CSV 里看得出这一行 NG 不是检出来的，而是没检（与软触发超时那种无帧行区分开）
        if (rec.bMissed) {
            vision::NodeBrief nb;                                           // 20261021 ZJH 一条说明
            nb.strNode = QStringLiteral("漏检");                            // 20261021 ZJH i18n: skip（落库数据，按原文存）
            nb.status = abi::ToolStatus::Failed;                            // 20261021 ZJH 不通过
            nb.bOk = false;  // 20261031 ZJH 判 NG
            nb.strError = rec.nMissedKind == 2 ? QStringLiteral("触发来时上一件还没检完，这一下被拒，这一件没拍，已按 NG 出")   // 20261021 ZJH i18n: skip（落库数据；评审 B-I4：IO 触发被拒）
                                               : QStringLiteral("帧在队列里被丢弃（队列满或过期），这一件没检，已按 NG 出");   // 20261021 ZJH i18n: skip（落库数据）
            row.nodes = {nb};  // 20261031 ZJH 节点栏只放这一条说明
        }
        ++m_nRowsSubmitted;    // 20261031 ZJH 提交计数
        if (!m_pStore->submit(RecordOp::insert(std::move(row)))) ++m_nRowsRejected;  // 20261031 ZJH 写库队列满被拒就计数
    }

    // ---- 交写图（行已入队；被拒才补一条状态回报）----
    if (state == ImageState::Queued) {
        if (m_pWriter->submit(std::move(job))) {  // 20261031 ZJH 交给写图线程，入队成功
            ++m_nImagesQueued;                    // 20261031 ZJH 入队计数
        } else {  // 20261031 ZJH 写图队列满被拒
            ++m_nImagesRejected;                  // 20261031 ZJH 被拒计数
            if (cfg.bRecords && m_pStore) m_pStore->submit(RecordOp::imageState(strRel, ImageState::Rejected));  // 20261031 ZJH 开着写库就把这一行改成被拒
        }
    }

    // 20261111 ZJH 多路存图：同组帧的写图任务提交（主路已先提交；行里的图状态只跟主路，被拒只计数、不改库）
    int nPeerQueued = 0;   // 20261111 ZJH 入队成功的同组帧张数，今日计数用
    for (vision::ImageWriteJob& peerJob : vecPeerJobs) {   // 20261111 ZJH 逐路提交
        if (m_pWriter->submit(std::move(peerJob))) {   // 20261111 ZJH 入队成功
            ++m_nImagesQueued;   // 20261111 ZJH 入队计数
            ++nPeerQueued;       // 20261111 ZJH 今日图数也要加
        } else {                 // 20261111 ZJH 写图队列满被拒：任务析构时令牌自动还格
            ++m_nImagesRejected;   // 20261111 ZJH 被拒计数
        }
    }

    // ---- 今日计数（状态面板）----
    const QString strDay = vision::dayString(nWallMs);
    QMutexLocker locker(&m_statMutex);  // 20261031 ZJH 护今日计数
    if (strDay != m_strToday) {         // 20261031 ZJH 跨天了
        m_strToday = strDay;            // 20261031 ZJH 换成新的日期
        m_nTodayRows = 0;               // 20261031 ZJH 今日行数清零
        m_nTodayImages = 0;             // 20261031 ZJH 今日图数清零
    }
    if (cfg.bRecords) ++m_nTodayRows;   // 20261031 ZJH 开着写库：今日行数加 1
    if (state == ImageState::Queued) ++m_nTodayImages;  // 20261031 ZJH 图入队了：今日图数加 1
    m_nTodayImages += static_cast<quint64>(nPeerQueued);  // 20261111 ZJH 同组帧入队的也算
}

// 20261031 ZJH 汇总三条线程与计数器，给状态面板一份快照
vision::PersistStatus PersistService::status() const {
    vision::PersistStatus st;  // 20261031 ZJH 待返回的状态
    vision::StorageConfig cfg;  // 20261031 ZJH 配置副本
    {
        QMutexLocker locker(&m_cfgMutex);  // 20261031 ZJH 与改配置互斥
        cfg = *m_pCfg;                     // 20261031 ZJH 拷一份配置
        st.bConfigTrusted = m_bConfigTrusted;  // 20261031 ZJH 配置是否可信
    }
    st.bActive = m_bActive;                    // 20261031 ZJH 出口是否已起
    st.strInactiveWhy = m_strInactiveWhy;      // 20261031 ZJH 不落盘的原因
    st.bEnabled = cfg.bEnabled;                // 20261031 ZJH 总开关
    st.strDataRoot = m_strDataRoot;            // 20261031 ZJH 本次运行定下的数据根
    st.bRootChangePending = !m_strDataRoot.isEmpty() && cfg.resolvedDataRoot(m_strAppRoot) != m_strDataRoot;           // 20261031 ZJH 配置里的数据根改了但还没重启生效
    // 20261031 ZJH 存图模式的显示文字，取界面语言的译文
    st.strImageMode = QCoreApplication::translate("quartz::app::PersistService",
                                                  vision::imageSaveModeLabel(cfg.images.mode).toUtf8().constData());   // 20260930 ZJH P6f：上屏用译文
    st.bRecords = cfg.bRecords;  // 20261031 ZJH 写库开关
    st.nImagesQueued = m_nImagesQueued.load();  // 20261031 ZJH 累计入队的图
    st.nImagesWritten = m_nImagesWritten.load();  // 20261031 ZJH 累计写成的图
    st.nImagesFailed = m_nImagesFailed.load();    // 20261031 ZJH 累计写失败的图
    st.nImagesRejected = m_nImagesRejected.load();  // 20261031 ZJH 累计被拒的图
    st.nImagesGated = m_nImagesGated.load();        // 20261031 ZJH 累计被清盘闸拦下的图
    st.nRowsSubmitted = m_nRowsSubmitted.load();    // 20261031 ZJH 累计提交的行
    st.nRowsRejected = m_nRowsRejected.load();      // 20261031 ZJH 累计被拒的行（下面再加上写库线程自己拒的）
    st.nMaxBytes = cfg.disk.dMaxGB > 0 ? static_cast<qint64>(cfg.disk.dMaxGB * static_cast<double>(kGiB)) : 0;  // 20261031 ZJH 容量上限换成字节
    if (m_pWriter) st.nImageQueueDepth = m_pWriter->depth();  // 20261031 ZJH 写图队列此刻的深度
    if (m_pStore) {  // 20261031 ZJH 写库已起：取它的统计
        const RecordStore::Stats rs = m_pStore->stats();      // 20261031 ZJH 写库统计快照
        st.bDbOpen = rs.bOpen;  // 20261031 ZJH 库是否打开着
        st.nRowsRejected += rs.sink.nRejected;                // 20261031 ZJH 加上写库队列满时拒的行
        st.nRowsFailed = rs.sink.nFailed;                     // 20261031 ZJH 写库失败的行
        st.nRowsCommitLost = rs.nCommitLost;                  // 20261031 ZJH 事务没提交成、数据没落库的行
        st.nDbBytes = rs.nDbBytes;  // 20261031 ZJH 库文件大小
        st.strDbError = rs.strLastError;                      // 20261031 ZJH 写库最近错误
    }
    if (m_pJanitor) {               // 20261031 ZJH 清盘已起：取它的状态
        const DiskJanitor::Status js = m_pJanitor->status();  // 20261031 ZJH 清盘状态快照
        st.nUsedBytes = js.nUsedBytes;                        // 20261031 ZJH 存图占用
        st.nReplayBytes = js.nReplayBytes;                    // 20261031 ZJH 回放子树占用
        st.nFreeBytes = js.nFreeBytes;                        // 20261031 ZJH 盘剩余空间
        st.bOkGateOpen = js.gates.bOkOpen;                    // 20261031 ZJH OK 闸是否开着
        st.bNgGateOpen = js.gates.bNgOpen;                    // 20261031 ZJH NG 闸是否开着
        st.strGateWhy = js.gates.strWhy;                      // 20261031 ZJH 闸关着的原因
        st.bRetentionPaused = js.bRetentionPaused;            // 20261031 ZJH 按天清理是否暂停
        st.strRetentionPauseWhy = js.strPauseWhy;             // 20261031 ZJH 暂停的原因
        st.nDeletedFiles = js.nDeletedFiles;                  // 20261031 ZJH 累计删掉的文件数
        st.nNgDeletedForCapacity = js.nNgDeletedForCapacity;  // 20261031 ZJH 因容量删掉的 NG 图数
        st.nStuckFiles = js.nStuckFiles;                      // 20261031 ZJH 删不掉的文件数
        st.strLastCleanup = js.strLastAction;                 // 20261031 ZJH 最近一次清理做了什么
    }
    QMutexLocker locker(&m_statMutex);                        // 20261031 ZJH 护今日计数与最近错误
    st.strLastImageError = m_strLastImageError;               // 20261031 ZJH 最近一次写图失败原因
    st.strToday = m_strToday;  // 20261031 ZJH 今日计数的日期
    st.nTodayRows = m_nTodayRows;  // 20261031 ZJH 今天交给写库的行数（不等于已落库）
    st.nTodayImages = m_nTodayImages;  // 20261031 ZJH 今天入队的图数
    return st;                     // 20261031 ZJH 返回状态快照
}

}
