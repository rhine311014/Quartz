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

SimCamera::SimCamera(const SimCameraConfig& cfg) : m_cfg(cfg) {
    BlockPoolRegistry::add(&m_pool);
}

SimCamera::~SimCamera() {
    stopGrab();
    BlockPoolRegistry::remove(&m_pool);
}

QVector<CameraInfo> SimCamera::enumerate() {
    return {CameraInfo{m_cfg.strName, QStringLiteral("SimCamera"), brand()}};
}

bool SimCamera::open(const QString& strSerial, QString* pErr) {
    if (strSerial != m_cfg.strName) { if (pErr) *pErr = QStringLiteral("no such camera: %1").arg(strSerial); return false; }
    if (m_bOpen.load()) return true;
    // 20260903 ZJH 池只能 init 一次；关了再开复用同一个池
    if (m_pool.stats().nTotal == 0 && !m_pool.init(static_cast<size_t>(m_cfg.nWidth) * static_cast<size_t>(m_cfg.nHeight), m_cfg.nPoolBlocks, pErr)) return false;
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
    if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("already grabbing"); return false; }
    double dFps = 0.0;
    // 20260903 ZJH 锁内取一次 dFps：setFeature 可能同时在改它
    { QMutexLocker locker(&m_mutex); dFps = m_cfg.dFps; m_handler = std::move(handler); }
    const int nIntervalMs = static_cast<int>(1000.0 / dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / dFps + 0.5);
    // 20260903 ZJH 宿主一次性：每次 startGrab 新建一个，上一次的已在 stopGrab 里停掉；心跳周期给定时器留两倍余量
    m_pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<SimWorker>(this, m_cfg.strName + QStringLiteral("-grab"), nIntervalMs),
                                                       nIntervalMs * 2 < 20 ? 20 : nIntervalMs * 2);
    if (!m_pHost->start()) { if (pErr) *pErr = QStringLiteral("worker start failed"); m_pHost.reset(); return false; }
    m_bGrabbing.store(true);
    QZ_LOGI("SimCamera", QStringLiteral("%1 grabbing at %2 fps, %3x%4").arg(m_cfg.strName).arg(dFps).arg(m_cfg.nWidth).arg(m_cfg.nHeight));
    return true;
}

void SimCamera::stopGrab() {
    if (!m_bGrabbing.exchange(false)) return;
    if (m_pHost) {
        // 20260903 ZJH 先停线程再清回调：回调可能正在工作线程里跑，清早了它会拿到空的 std::function
        const foundation::StopResult result = m_pHost->stop(2000);
        if (result == foundation::StopResult::Terminated) QZ_LOGF("SimCamera", QStringLiteral("%1 grab thread terminated").arg(m_cfg.strName));
        m_pHost.reset();
    }
    QMutexLocker locker(&m_mutex);
    m_handler = nullptr;
}

bool SimCamera::softTrigger() {
    if (!m_bGrabbing.load() || !m_pHost) return false;
    return m_pHost->invoke([this] { produce(); });
}

void SimCamera::produce() {
    foundation::ByteBlock* pBlock = m_pool.acquire();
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
    else m_pool.release(pBlock);   // 20260903 ZJH 没人接就立刻归还，块不能凭空消失
}

}
