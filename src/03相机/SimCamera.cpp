#include "SimCamera.h"
#include "Clock.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include <QTimer>
#include <cstring>

namespace quartz::vision {

// 20260903 ZJH 工作线程对象：QTimer 必须在 onStarted 里建（spec §4.4），它才归工作线程
class SimCamera::SimWorker : public foundation::WorkerBase {
public:
    SimWorker(SimCamera* pOwner, const QString& strName, int nIntervalMs)
        : WorkerBase(strName), m_pOwner(pOwner), m_nIntervalMs(nIntervalMs) {}
    void onStarted() override {
        m_pTimer = new QTimer(this);
        m_pTimer->setTimerType(Qt::PreciseTimer);
        connect(m_pTimer, &QTimer::timeout, this, [this] {
            beat();
            if (!m_pOwner->m_bTriggerMode.load()) m_pOwner->produce();   // 20260903 ZJH 触发模式下定时器只喂狗不产帧
        });
        m_pTimer->start(m_nIntervalMs);
    }
    void onStopping() override { if (m_pTimer) m_pTimer->stop(); }
private:
    SimCamera* m_pOwner;
    int        m_nIntervalMs;
    QTimer*    m_pTimer = nullptr;
};

SimCamera::SimCamera(const SimCameraConfig& cfg) : m_cfg(cfg), m_pPool(std::make_shared<foundation::ByteBlockPool>()) {
    BlockPoolRegistry::add(m_pPool);
}

SimCamera::~SimCamera() {
    stopGrab();
}

QVector<CameraInfo> SimCamera::enumerate() {
    return {CameraInfo{m_cfg.strName, QStringLiteral("SimCamera"), brand()}};
}

bool SimCamera::open(const QString& strSerial, QString* pErr) {
    if (strSerial != m_cfg.strName) { if (pErr) *pErr = QStringLiteral("no such camera: %1").arg(strSerial); return false; }
    if (m_bOpen.load()) return true;
    // 20260903 ZJH 池只能 init 一次；关了再开复用同一个池
    if (m_pPool->stats().nTotal == 0 && !m_pPool->init(static_cast<size_t>(m_cfg.nWidth) * static_cast<size_t>(m_cfg.nHeight), m_cfg.nPoolBlocks, pErr)) return false;
    m_bOpen.store(true);
    return true;
}

void SimCamera::close() { stopGrab(); m_bOpen.store(false); }

bool SimCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    QMutexLocker locker(&m_mutex);   // 20260903 ZJH 一把锁盖住整个函数：dFps 是普通 double，写它与 getFeature/startGrab 读它必须互斥，不能只护住 map
    if (strName == QStringLiteral("TriggerMode")) {
        const QString s = v.toString();
        if (s != QStringLiteral("On") && s != QStringLiteral("Off")) { if (pErr) *pErr = QStringLiteral("TriggerMode must be On/Off"); return false; }
        m_bTriggerMode.store(s == QStringLiteral("On"));
        return true;
    } else if (strName == QStringLiteral("Fps")) {
        if (v.toDouble() <= 0.0) { if (pErr) *pErr = QStringLiteral("Fps must be > 0"); return false; }
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Fps cannot change while grabbing"); return false; }
        m_cfg.dFps = v.toDouble();
        return true;
    } else if (strName != QStringLiteral("ExposureTime") && strName != QStringLiteral("Gain")) {
        if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName);
        return false;
    }
    m_mapFeatures.insert(strName, v);   // 20260903 ZJH 模拟相机只记住曝光与增益，不影响图案
    return true;
}

bool SimCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    QMutexLocker locker(&m_mutex);
    if (strName == QStringLiteral("TriggerMode")) { if (pOut) *pOut = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off"); return true; }
    if (strName == QStringLiteral("Fps")) { if (pOut) *pOut = m_cfg.dFps; return true; }
    if (!m_mapFeatures.contains(strName)) { if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName); return false; }
    if (pOut) *pOut = m_mapFeatures.value(strName);
    return true;
}

bool SimCamera::startGrab(FrameHandler handler, QString* pErr) {
    if (!m_bOpen.load()) { if (pErr) *pErr = QStringLiteral("camera not open"); return false; }
    // 20260903 ZJH 查改必须原子（终审 I3）：原来「先 load 再 store」中间隔着建宿主与 start()，
    // 两条控制线程同时进来会各建一个 WorkerHost，后一个把前一个的 m_pHost 冲掉，被冲掉的那条线程就此失联
    bool bExpected = false;
    if (!m_bGrabbing.compare_exchange_strong(bExpected, true)) { if (pErr) *pErr = QStringLiteral("already grabbing"); return false; }
    double dFps = 0.0;
    // 20260903 ZJH 锁内取一次 dFps：setFeature 可能同时在改它
    { QMutexLocker locker(&m_mutex); dFps = m_cfg.dFps; m_handler = std::move(handler); }
    const int nIntervalMs = static_cast<int>(1000.0 / dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / dFps + 0.5);
    // 20260903 ZJH 宿主一次性：每次 startGrab 新建一个，上一次的已在 stopGrab 里停掉；心跳周期给定时器留两倍余量
    // 20260903 ZJH 先建在局部再交给成员：start() 会等工作线程起来，而工作线程一起来就可能 produce()（要 m_mutex），
    // 锁着 m_mutex 调 start() 就是自找死锁
    auto pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<SimWorker>(this, m_cfg.strName + QStringLiteral("-grab"), nIntervalMs),
                                                          nIntervalMs * 2 < 20 ? 20 : nIntervalMs * 2);
    if (!pHost->start()) {
        if (pErr) *pErr = QStringLiteral("worker start failed");
        // 20260903 ZJH 失败要把状态退回原样：标志位复原、回调清掉，否则相机卡在「正在取流」再也 start 不进来
        QMutexLocker locker(&m_mutex);
        m_handler = nullptr;
        m_bGrabbing.store(false);
        return false;
    }
    // 20260903 ZJH m_pHost 的赋值也在锁内（终审 I3）：softTrigger 可能同时在别的线程读它
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }
    QZ_LOGI("SimCamera", QStringLiteral("%1 grabbing at %2 fps, %3x%4").arg(m_cfg.strName).arg(dFps).arg(m_cfg.nWidth).arg(m_cfg.nHeight));
    return true;
}

void SimCamera::stopGrab() {
    if (!m_bGrabbing.exchange(false)) return;
    // 20260903 ZJH 锁内把宿主搬进局部再放锁（终审 I3）：绝不能锁着 m_mutex 调 stop()——stop 要等工作线程收尾，
    // 而工作线程正在 produce() 里排队要这同一把锁，就是死锁。搬走之后 softTrigger 读到的是空，自然返回 false
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }
    if (pHost) {
        // 20260903 ZJH 先停线程再清回调：回调可能正在工作线程里跑，清早了它会拿到空的 std::function
        const foundation::StopResult result = pHost->stop(2000);
        if (result == foundation::StopResult::Terminated) QZ_LOGF("SimCamera", QStringLiteral("%1 grab thread terminated").arg(m_cfg.strName));
        pHost.reset();
    }
    QMutexLocker locker(&m_mutex);
    m_handler = nullptr;
}

bool SimCamera::softTrigger() {
    if (!m_bGrabbing.load()) return false;
    // 20260903 ZJH 锁内拷出裸指针、锁外投递（终审 I3）：invoke 是非阻塞的队列投递，但它内部还要拿 WorkerHost 自己的锁，
    // 在 m_mutex 里调等于把两把锁串起来。裸指针在锁外用的前提写在 ICamera.h 的线程契约里：
    // 调用方不得让 softTrigger 与 stopGrab/close 交叠——那两个是控制线程的事，控制线程是串行的
    foundation::WorkerHost* pHost = nullptr;
    { QMutexLocker locker(&m_mutex); pHost = m_pHost.get(); }
    if (!pHost) return false;   // 20260903 ZJH startGrab 还没把宿主挂上，或 stopGrab 已经摘走
    return pHost->invoke([this] { produce(); });
}

void SimCamera::produce() {
    foundation::ByteBlock* pBlock = m_pPool->acquire();
    if (!pBlock) return;   // 20260903 ZJH 池空即丢帧，池的 nFailed 就是丢帧数（spec §4.3），绝不等
    const quint64 nId = m_nFrameId.fetch_add(1) + 1;
    const int nW = m_cfg.nWidth, nH = m_cfg.nHeight;
    quint8* pPixels = pBlock->pData;
    // 20260903 ZJH 图案：每行灰度 = 行号 * 255 / 高（行渐变），再画一条随帧号右移的 16 像素白竖条，肉眼能看出顺序
    const int nBarX = static_cast<int>((nId * 8) % static_cast<quint64>(nW));
    for (int y = 0; y < nH; ++y) {
        std::memset(pPixels + static_cast<size_t>(y) * static_cast<size_t>(nW), static_cast<int>(y * 255 / (nH > 1 ? nH - 1 : 1)), static_cast<size_t>(nW));
        for (int x = nBarX; x < nBarX + 16 && x < nW; ++x) pPixels[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)] = 255;
    }
    RawFrame raw;
    raw.pBlock = pBlock; raw.nWidth = nW; raw.nHeight = nH; raw.nChannels = 1;
    raw.nFrameId = nId; raw.nTsUs = foundation::nowUs();
    FrameHandler handler;
    { QMutexLocker locker(&m_mutex); handler = m_handler; }
    if (handler) handler(raw);
    else m_pPool->release(pBlock);   // 20260903 ZJH 没人接就立刻归还，块不能凭空消失
}

}
