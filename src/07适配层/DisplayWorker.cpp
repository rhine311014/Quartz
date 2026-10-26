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
    explicit DisplayWorkerImpl(DisplayWorker* pOwner) : m_pOwner(pOwner) {}
public slots:
    // 20260913 ZJH 取空待办槽并逐条处理。**一次取空而不是一次处理一条**：处理期间新来的记录会覆盖槽，
    // 下一轮 drain 自然只看到最新的那一条，不会为已经过时的画面白花时间
    void drain() {
        while (true) {
            QString strStation;
            RecordView view;
            QSize vpSize;
            bool bEnabled = false;
            bool bKeep = false;
            {
                QMutexLocker locker(&m_pOwner->m_mutex);
                if (m_pOwner->m_mapPending.isEmpty()) return;
                const auto it = m_pOwner->m_mapPending.begin();
                strStation = it.key();
                view = it.value();
                m_pOwner->m_mapPending.erase(it);
                vpSize = m_pOwner->m_mapViewport.value(strStation, QSize(1920, 1080));
                bEnabled = m_pOwner->m_bEnabled;
                bKeep = m_pOwner->m_bKeepSourceFrame;
            }

            // 20260913 ZJH 三种「不缩」的情形，都算放行不算失败：出口关着、上游根本没给帧
            // （桥在途超限时只带计数不带像素，见 SignalBridge::kMaxInFlight）、或这一条本来就没帧（软触发超时）
            if (!bEnabled || !view.pFrame) {
                {
                    QMutexLocker locker(&m_pOwner->m_mutex);
                    ++m_pOwner->m_stats.nPassThrough;
                    ++m_pOwner->m_stats.nOut;
                }
                emitDone(view);
                continue;
            }

            DisplayImage img;
            QString strErr;
            const bool bOk = ImageReducer::reduceTo(view.pFrame->hoImage, vpSize.width(), vpSize.height(), &img, &strErr);
            if (bOk) {
                view.pReduced = std::make_shared<const DisplayImage>(img);
                // 20261026 ZJH P2-e2：多相机检测工位同组其它几台也各缩一张（网格副格画它们），源帧同主帧一起放掉。
                // 某一台缩失败：那一台带着源帧放行（同主帧失败的口径：宁可界面多花点时间，也不整张不上屏）
                for (const abi::FramePtr& pPeer : view.pFrame->vecPeers) {
                    if (!pPeer) continue;   // 20261026 ZJH 防御
                    RecordView::PeerImage peer;          // 20261026 ZJH 这一台的显示图
                    peer.strCamera = pPeer->strCamera;   // 20261026 ZJH 哪台
                    DisplayImage imgPeer;                // 20261026 ZJH 缩图
                    QString strPeerErr;                  // 20261026 ZJH 缩失败的原因
                    if (ImageReducer::reduceTo(pPeer->hoImage, vpSize.width(), vpSize.height(), &imgPeer, &strPeerErr)) {
                        peer.pReduced = std::make_shared<const DisplayImage>(imgPeer);   // 20261026 ZJH 缩好了
                        if (bKeep) peer.pFrame = pPeer;   // 20261026 ZJH 留源帧的设置：同主帧
                    } else {
                        peer.pFrame = pPeer;   // 20261026 ZJH 缩失败：带源帧
                        QZ_LOGW("DisplayOutlet", QStringLiteral("工位 %1 相机 %2 降采样失败，原样放行：%3").arg(strStation, pPeer->strCamera, strPeerErr));
                    }
                    view.vecPeers.push_back(peer);   // 20261026 ZJH 挂上
                }
                // 20260913 ZJH **这一行是整条出口的收益所在**：缩小图的像素是 HALCON 自有内存
                // （TestImageReducer ③ 钉住了这一点），源帧此刻就能还给相机池。不放掉的话，
                // 前面那些降采样只是把工作挪了个线程，池块照旧被显示方长期扣着
                if (!bKeep) view.pFrame.reset();
                QMutexLocker locker(&m_pOwner->m_mutex);
                m_pOwner->m_reduceLatency.record(img.nReduceUs);
                ++m_pOwner->m_stats.nOut;
            } else {
                // 20260913 ZJH 降采样失败：原样放行（带着 pFrame），界面照旧能用老路子画。
                // 宁可让界面多花点时间，也不要因为出口出问题就整帧不上屏
                QZ_LOGW("DisplayOutlet", QStringLiteral("工位 %1 降采样失败，原样放行：%2").arg(strStation, strErr));
                QMutexLocker locker(&m_pOwner->m_mutex);
                ++m_pOwner->m_stats.nFailed;
                ++m_pOwner->m_stats.nOut;
            }
            emitDone(view);
        }
    }

private:
    // 20260913 ZJH 回到属主线程再发信号：属主住在界面线程，消费者直连即可，不必每处都记着写 queued
    void emitDone(const RecordView& view) {
        QMetaObject::invokeMethod(m_pOwner, "onImplDone", Qt::QueuedConnection, Q_ARG(quartz::ui::RecordView, view));
    }
    DisplayWorker* m_pOwner;
};

DisplayWorker::DisplayWorker(QObject* pParent) : QObject(pParent) {
    qRegisterMetaType<quartz::ui::RecordView>("quartz::ui::RecordView");
}

DisplayWorker::~DisplayWorker() { stop(); }

void DisplayWorker::start() {
    if (m_pThread) return;   // 已经起过
    m_pThread = new QThread;
    m_pImpl = new DisplayWorkerImpl(this);
    m_pImpl->moveToThread(m_pThread);
    QObject::connect(m_pThread, &QThread::finished, m_pImpl, &QObject::deleteLater);
    // 20260929 ZJH 规范审查 P0-8：显示线程原来没装崩溃守卫（MSVC 的 set_terminate 按线程生效），出事既没 dump 也没遗言。
    // 与 WorkerHost.cpp 同一写法：started 直连，在本线程自己身上装
    QObject::connect(m_pThread, &QThread::started, m_pImpl, [] { foundation::CrashGuard::installForCurrentThread(); },
                     Qt::DirectConnection);
    m_pThread->start();
    { QMutexLocker locker(&m_mutex); m_bRunning = true; }
}

void DisplayWorker::stop() {
    if (!m_pThread) return;
    { QMutexLocker locker(&m_mutex); m_bRunning = false; }
    m_pThread->quit();
    // 20260913 ZJH 等它收尾。单次降采样最长也就 150 MP 的 60 ms 量级，3 秒余量足够；
    // 超时不强杀（这条线程不持任何跨线程锁，最坏是多等一会儿），与 WorkerHost 的强杀策略不同——
    // 那边管的是产线工位，这边只是显示，卡住的代价完全不同
    if (!m_pThread->wait(3000)) {
        QZ_LOGW("DisplayOutlet", QStringLiteral("显示线程 3 秒未退出，继续等待"));
        m_pThread->wait();
    }
    delete m_pThread;
    m_pThread = nullptr;
    m_pImpl = nullptr;   // 已由 finished→deleteLater 在工作线程末尾释放
    // 20260913 ZJH 停机时清空待办：里面每一条都可能钉着一块相机池块，留着就是白扣
    QMutexLocker locker(&m_mutex);
    m_stats.nDropped += static_cast<quint64>(m_mapPending.size());
    m_mapPending.clear();
}

bool DisplayWorker::isRunning() const { QMutexLocker locker(&m_mutex); return m_bRunning; }

void DisplayWorker::setEnabled(bool bEnabled) { QMutexLocker locker(&m_mutex); m_bEnabled = bEnabled; }
bool DisplayWorker::isEnabled() const { QMutexLocker locker(&m_mutex); return m_bEnabled; }
void DisplayWorker::setKeepSourceFrame(bool bKeep) { QMutexLocker locker(&m_mutex); m_bKeepSourceFrame = bKeep; }

void DisplayWorker::setViewportSize(const QString& strStation, const QSize& size) {
    if (size.width() <= 0 || size.height() <= 0) return;   // 界面布局未完成时会报 0×0，忽略即可
    QMutexLocker locker(&m_mutex);
    m_mapViewport.insert(strStation, size);
}

void DisplayWorker::submit(const RecordView& view) {
    {
        QMutexLocker locker(&m_mutex);
        ++m_stats.nIn;
        // 20260913 ZJH 覆盖即丢：同一工位还没轮到处理的那一条直接作废并计数。
        // 显示只关心最新一帧——排队排出来的都是过时画面，而且每条都钉着一块池块
        if (m_mapPending.contains(view.strStation)) ++m_stats.nDropped;
        m_mapPending.insert(view.strStation, view);
    }
    // 20260929 ZJH 下面「读 m_pImpl + 投递 drain」在锁外，只在本函数与 start()/stop()（含析构）不并发时成立。
    // 09-29 核实今天走不到：组合根没建本类（main.cpp 是桥 → 节流器 → 窗口直连）；按设计接上后上游的桥与节流器也都在主线程发信号，
    // 与 stop 同线程串行；两份用例都在测试主线程上顺序调用。将来若从工位 / 记录线程直接调，会撞两处：m_pImpl 的数据竞争（读到的指针可能已被 deleteLater 释放，投递落在死对象上）；
    // stop 让显示线程退出、删掉事件分发器时，本线程可能正卡在 Qt postEvent 的尾部（入队解锁之后才 wakeUp，同 09-29 WorkerHost::stop 那次崩溃）。
    // 改法：start/stop 在 m_mutex 里写 m_pImpl，本函数在同一把锁里读它并投递，stop 清空指针之后再 quit
    // 20260913 ZJH 线程没起来时就地放行，保证「没 start 也能用」——测试与未接入出口的部署都靠这条
    if (!m_pImpl) {
        { QMutexLocker locker(&m_mutex); m_mapPending.remove(view.strStation); ++m_stats.nPassThrough; ++m_stats.nOut; }
        emit reduced(view);
        return;
    }
    QMetaObject::invokeMethod(m_pImpl, "drain", Qt::QueuedConnection);
}

void DisplayWorker::onImplDone(const RecordView& view) { emit reduced(view); }

DisplayOutletStats DisplayWorker::stats() const {
    QMutexLocker locker(&m_mutex);
    DisplayOutletStats out = m_stats;
    // 20260913 ZJH 分位数在这里现算而不是每帧算，与 StationRunner::stats() 同一条理由（HC1-T3）：
    // record 是 O(1)，quantile 要扫 1728 个桶，而这个函数约 1 Hz 才被问一次
    out.nP50Us = m_reduceLatency.quantile(0.50);
    out.nP95Us = m_reduceLatency.quantile(0.95);
    out.nP99Us = m_reduceLatency.quantile(0.99);
    out.nMaxUs = m_reduceLatency.max();
    return out;
}

}

#include "DisplayWorker.moc"
