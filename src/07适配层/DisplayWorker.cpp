#include "DisplayWorker.h"
#include "CrashGuard.h"   // 20260929 ZJH 规范审查 P0-8：显示线程装崩溃守卫
#include "ImageReducer.h"
#include "Logger.h"
#include <QThread>

namespace quartz::ui {

// 20260913 ZJH 工作对象：住在工作线程上，被 drain() 唤醒后把待办槽取空、逐条降采样。
// 它不持有任何状态——所有状态在 DisplayWorker 里、由那把锁护着——所以这个类只是"在哪条线程上跑"的载体
class DisplayWorkerImpl : public QObject {
    Q_OBJECT
public:
    explicit DisplayWorkerImpl(DisplayWorker* pOwner) : m_pOwner(pOwner) {}  // 20261031 ZJH 构造：只记住属主，状态都在属主里
public slots:
    // 20260913 ZJH 取空待办槽并逐条处理。**一次取空而不是一次处理一条**：处理期间新来的记录会覆盖槽，
    // 下一轮 drain 自然只看到最新的那一条，不会为已经过时的画面白花时间
    void drain() {
        // 20261031 ZJH 一条一条取，取空了才返回
        while (true) {
            QString strStation;  // 20261031 ZJH 这一条是哪个工位
            RecordView view;     // 20261031 ZJH 取出来的记录（拷一份出锁处理）
            QSize vpSize;        // 20261031 ZJH 这个工位的目标显示尺寸
            bool bEnabled = false;  // 20261031 ZJH 出口开着没有
            bool bKeep = false;     // 20261031 ZJH 缩完是否保留源帧
            {
                QMutexLocker locker(&m_pOwner->m_mutex);  // 20261031 ZJH 持锁取一条，连同设置一起快照
                if (m_pOwner->m_mapPending.isEmpty()) return;  // 20261031 ZJH 待办槽取空了：本轮结束
                const auto it = m_pOwner->m_mapPending.begin();  // 20261031 ZJH 取第一个工位的槽
                strStation = it.key();                    // 20261031 ZJH 记下工位名
                view = it.value();                        // 20261031 ZJH 拷出记录
                m_pOwner->m_mapPending.erase(it);         // 20261031 ZJH 从待办里摘掉，之后来的同工位记录另占一槽
                vpSize = m_pOwner->m_mapViewport.value(strStation, QSize(1920, 1080));  // 20261031 ZJH 没报过尺寸的工位按 1920 乘 1080
                bEnabled = m_pOwner->m_bEnabled;          // 20261031 ZJH 快照出口开关
                bKeep = m_pOwner->m_bKeepSourceFrame;     // 20261031 ZJH 快照保留源帧设置
            }

            // 20260913 ZJH 三种「不缩」的情形，都算放行不算失败：出口关着、上游根本没给帧
            // （桥在途超限时只带计数不带像素，见 SignalBridge::kMaxInFlight）、或这一条本来就没帧（软触发超时）
            if (!bEnabled || !view.pFrame) {
                {
                    QMutexLocker locker(&m_pOwner->m_mutex);  // 20261031 ZJH 持锁记统计
                    ++m_pOwner->m_stats.nPassThrough;         // 20261031 ZJH 记一条放行
                    ++m_pOwner->m_stats.nOut;                 // 20261031 ZJH 也算产出一条
                }
                emitDone(view);  // 20261031 ZJH 原样交回界面
                continue;
            }

            DisplayImage img;  // 20261031 ZJH 缩出来的显示图
            QString strErr;    // 20261031 ZJH 缩失败的原因
            // 20261031 ZJH 把源帧缩到目标尺寸以内
            const bool bOk = ImageReducer::reduceTo(view.pFrame->hoImage, vpSize.width(), vpSize.height(), &img, &strErr);
            if (bOk) {         // 20261031 ZJH 缩成了
                view.pReduced = std::make_shared<const DisplayImage>(img);  // 20261031 ZJH 挂上缩小图（只读共享）
                // 20261026 ZJH P2-e2：多相机检测工位同组其它几台也各缩一张（网格副格画它们），源帧同主帧一起放掉。
                // 某一台缩失败：那一台带着源帧放行（同主帧失败的口径：宁可界面多花点时间，也不整张不上屏）
                for (const abi::FramePtr& pPeer : view.pFrame->vecPeers) {
                    if (!pPeer) continue;   // 20261026 ZJH 防御
                    RecordView::PeerImage peer;          // 20261026 ZJH 这一台的显示图
                    peer.strCamera = pPeer->strCamera;   // 20261026 ZJH 哪台
                    DisplayImage imgPeer;                // 20261026 ZJH 缩图
                    QString strPeerErr;                  // 20261026 ZJH 缩失败的原因
                    // 20261031 ZJH 这一台缩到同一目标尺寸
                    if (ImageReducer::reduceTo(pPeer->hoImage, vpSize.width(), vpSize.height(), &imgPeer, &strPeerErr)) {
                        peer.pReduced = std::make_shared<const DisplayImage>(imgPeer);   // 20261026 ZJH 缩好了
                        if (bKeep) peer.pFrame = pPeer;   // 20261026 ZJH 留源帧的设置：同主帧
                    } else {                   // 20261031 ZJH 这一台缩失败
                        peer.pFrame = pPeer;   // 20261026 ZJH 缩失败：带源帧
                        // 20261031 ZJH 记警告：哪个工位哪台相机缩失败、原因是什么
                        QZ_LOGW("DisplayOutlet", QStringLiteral("工位 %1 相机 %2 降采样失败，原样放行：%3").arg(strStation, pPeer->strCamera, strPeerErr));
                    }
                    view.vecPeers.push_back(peer);   // 20261026 ZJH 挂上
                }
                // 20260913 ZJH **这一行是整条出口的收益所在**：缩小图的像素是 HALCON 自有内存
                // （TestImageReducer ③ 钉住了这一点），源帧此刻就能还给相机池。不放掉的话，
                // 前面那些降采样只是把工作挪了个线程，池块照旧被显示方长期扣着
                if (!bKeep) view.pFrame.reset();
                QMutexLocker locker(&m_pOwner->m_mutex);  // 20261031 ZJH 持锁记耗时与产出
                m_pOwner->m_reduceLatency.record(img.nReduceUs);  // 20261031 ZJH 记这次降采样耗时，供分位数统计
                ++m_pOwner->m_stats.nOut;                 // 20261031 ZJH 产出一条
            } else {  // 20261031 ZJH 主帧缩失败
                // 20260913 ZJH 降采样失败：原样放行（带着 pFrame），界面照旧能用老路子画。
                // 宁可让界面多花点时间，也不要因为出口出问题就整帧不上屏
                QZ_LOGW("DisplayOutlet", QStringLiteral("工位 %1 降采样失败，原样放行：%2").arg(strStation, strErr));
                QMutexLocker locker(&m_pOwner->m_mutex);  // 20261031 ZJH 持锁记统计
                ++m_pOwner->m_stats.nFailed;              // 20261031 ZJH 记一次失败
                ++m_pOwner->m_stats.nOut;                 // 20261031 ZJH 也算产出一条（带源帧放行）
            }
            emitDone(view);  // 20261031 ZJH 交回界面
        }
    }

private:
    // 20260913 ZJH 回到属主线程再发信号：属主住在界面线程，消费者直连即可，不必每处都记着写 queued
    void emitDone(const RecordView& view) {
        // 20261031 ZJH 按名字排队投递到属主线程，带上这一条记录
        QMetaObject::invokeMethod(m_pOwner, "onImplDone", Qt::QueuedConnection, Q_ARG(quartz::ui::RecordView, view));
    }
    DisplayWorker* m_pOwner;  // 20261031 ZJH 属主（界面线程上的显示出口）
};

// 20261031 ZJH 构造：注册排队投递要带的记录类型
DisplayWorker::DisplayWorker(QObject* pParent) : QObject(pParent) {
    qRegisterMetaType<quartz::ui::RecordView>("quartz::ui::RecordView");  // 20261031 ZJH 记录视图要跨线程投递
}

DisplayWorker::~DisplayWorker() { stop(); }  // 20261031 ZJH 析构：先停线程

// 20261031 ZJH 起显示线程：建工作对象并移到线程上，线程结束时删掉它
void DisplayWorker::start() {
    if (m_pThread) return;   // 已经起过
    m_pThread = new QThread;  // 20261031 ZJH 新建显示线程
    m_pImpl = new DisplayWorkerImpl(this);  // 20261031 ZJH 工作对象，属主指向本对象
    m_pImpl->moveToThread(m_pThread);       // 20261031 ZJH 工作对象移到显示线程上
    QObject::connect(m_pThread, &QThread::finished, m_pImpl, &QObject::deleteLater);  // 20261031 ZJH 线程结束时在线程末尾删掉工作对象
    // 20260929 ZJH 规范审查 P0-8：显示线程原来没装崩溃守卫（MSVC 的 set_terminate 按线程生效），出事既没 dump 也没遗言。
    // 与 WorkerHost.cpp 同一写法：started 直连，在本线程自己身上装
    QObject::connect(m_pThread, &QThread::started, m_pImpl, [] { foundation::CrashGuard::installForCurrentThread(); },
                     Qt::DirectConnection);
    m_pThread->start();  // 20261031 ZJH 起线程
    { QMutexLocker locker(&m_mutex); m_bRunning = true; }  // 20261031 ZJH 持锁标为运行中
}

// 20261031 ZJH 停显示线程并等它退出，再清空待办
void DisplayWorker::stop() {
    if (!m_pThread) return;  // 20261031 ZJH 没起过：不用停
    { QMutexLocker locker(&m_mutex); m_bRunning = false; }  // 20261031 ZJH 持锁标为没在运行
    m_pThread->quit();       // 20261031 ZJH 让线程的事件循环退出
    // 20260913 ZJH 等它收尾。单次降采样最长也就 150 MP 的 60 ms 量级，3 秒余量足够；
    // 超时不强杀（这条线程不持任何跨线程锁，最坏是多等一会儿），与 WorkerHost 的强杀策略不同——
    // 那边管的是产线工位，这边只是显示，卡住的代价完全不同
    if (!m_pThread->wait(3000)) {
        QZ_LOGW("DisplayOutlet", QStringLiteral("显示线程 3 秒未退出，继续等待"));  // 20261031 ZJH 记警告后继续等，不强杀
        m_pThread->wait();  // 20261031 ZJH 不设上限地等它退出
    }
    delete m_pThread;    // 20261031 ZJH 线程已退出，释放线程对象
    m_pThread = nullptr;    // 20261031 ZJH 清空，下次 start 可再起
    m_pImpl = nullptr;   // 已由 finished→deleteLater 在工作线程末尾释放
    // 20260913 ZJH 停机时清空待办：里面每一条都可能钉着一块相机池块，留着就是白扣
    QMutexLocker locker(&m_mutex);
    m_stats.nDropped += static_cast<quint64>(m_mapPending.size());  // 20261031 ZJH 待办里没处理的都计作丢弃
    m_mapPending.clear();  // 20261031 ZJH 放掉待办，松开它们钉着的池块
}

// 20261031 ZJH 线程是否在运行（持锁读）
bool DisplayWorker::isRunning() const { QMutexLocker locker(&m_mutex); return m_bRunning; }

// 20261031 ZJH 开关显示出口（持锁写）
void DisplayWorker::setEnabled(bool bEnabled) { QMutexLocker locker(&m_mutex); m_bEnabled = bEnabled; }
// 20261031 ZJH 显示出口开着没有（持锁读）
bool DisplayWorker::isEnabled() const { QMutexLocker locker(&m_mutex); return m_bEnabled; }
// 20261031 ZJH 缩完是否保留源帧（持锁写）
void DisplayWorker::setKeepSourceFrame(bool bKeep) { QMutexLocker locker(&m_mutex); m_bKeepSourceFrame = bKeep; }

// 20261031 ZJH 记下某工位的目标显示尺寸，宽或高不大于 0 的忽略
void DisplayWorker::setViewportSize(const QString& strStation, const QSize& size) {
    if (size.width() <= 0 || size.height() <= 0) return;   // 界面布局未完成时会报 0×0，忽略即可
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁写
    m_mapViewport.insert(strStation, size);                // 20261031 ZJH 覆盖这个工位的旧尺寸
}

// 20261031 ZJH 收一条记录：同工位覆盖未处理的旧记录，再唤醒显示线程
void DisplayWorker::submit(const RecordView& view) {
    {
        QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁写待办槽
        ++m_stats.nIn;                  // 20261031 ZJH 收到计数
        // 20260913 ZJH 覆盖即丢：同一工位还没轮到处理的那一条直接作废并计数。
        // 显示只关心最新一帧——排队排出来的都是过时画面，而且每条都钉着一块池块
        if (m_mapPending.contains(view.strStation)) ++m_stats.nDropped;
        m_mapPending.insert(view.strStation, view);  // 20261031 ZJH 放进（或覆盖）这个工位的槽
    }
    // 20260929 ZJH 下面「读 m_pImpl + 投递 drain」在锁外，只在本函数与 start()/stop()（含析构）不并发时成立。
    // 09-29 核实今天走不到：组合根没建本类（main.cpp 是桥 → 节流器 → 窗口直连）；按设计接上后上游的桥与节流器也都在主线程发信号，
    // 与 stop 同线程串行；两份用例都在测试主线程上顺序调用。将来若从工位 / 记录线程直接调，会撞两处：m_pImpl 的数据竞争（读到的指针可能已被 deleteLater 释放，投递落在死对象上）；
    // stop 让显示线程退出、删掉事件分发器时，本线程可能正卡在 Qt postEvent 的尾部（入队解锁之后才 wakeUp，同 09-29 WorkerHost::stop 那次崩溃）。
    // 改法：start/stop 在 m_mutex 里写 m_pImpl，本函数在同一把锁里读它并投递，stop 清空指针之后再 quit
    // 20260913 ZJH 线程没起来时就地放行，保证「没 start 也能用」——测试与未接入出口的部署都靠这条
    if (!m_pImpl) {
        // 20261031 ZJH 从槽里摘回这一条并记一条放行
        { QMutexLocker locker(&m_mutex); m_mapPending.remove(view.strStation); ++m_stats.nPassThrough; ++m_stats.nOut; }
        emit reduced(view);  // 20261031 ZJH 就地原样交回
        return;              // 20261031 ZJH 不投递
    }
    QMetaObject::invokeMethod(m_pImpl, "drain", Qt::QueuedConnection);  // 20261031 ZJH 排队唤醒显示线程去取空待办
}

// 20261031 ZJH 工作线程投递回来：在界面线程上发「reduced」
void DisplayWorker::onImplDone(const RecordView& view) { emit reduced(view); }

// 20261031 ZJH 统计快照：计数照拷，分位数此刻现算
DisplayOutletStats DisplayWorker::stats() const {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁读
    DisplayOutletStats out = m_stats;  // 20261031 ZJH 先拷一份计数
    // 20260913 ZJH 分位数在这里现算而不是每帧算，与 StationRunner::stats() 同一条理由（HC1-T3）：
    // record 是 O(1)，quantile 要扫 1728 个桶，而这个函数约 1 Hz 才被问一次
    out.nP50Us = m_reduceLatency.quantile(0.50);
    out.nP95Us = m_reduceLatency.quantile(0.95);  // 20261031 ZJH 95 分位耗时
    out.nP99Us = m_reduceLatency.quantile(0.99);  // 20261031 ZJH 99 分位耗时
    out.nMaxUs = m_reduceLatency.max();           // 20261031 ZJH 最大耗时
    return out;  // 20261031 ZJH 交回快照
}

}

#include "DisplayWorker.moc"
