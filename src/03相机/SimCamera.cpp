#include "SimCamera.h"
#include "Clock.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include "PathExpand.h"
#include <QCollator>
#include <QDir>
#include <QTimer>
#include <algorithm>
#include <cstring>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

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

QStringList SimCamera::scanFolder(const QString& strFolder, QString* pErr) {
    const QString strDir = abi::expandEnv(strFolder);
    QDir dir(strDir);
    if (!dir.exists()) { if (pErr) *pErr = QCoreApplication::translate("SimCamera", "回放目录不存在：%1").arg(strDir); return {}; }
    QStringList lst = dir.entryList({QStringLiteral("*.png"), QStringLiteral("*.bmp"), QStringLiteral("*.tif"), QStringLiteral("*.tiff"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")}, QDir::Files);
    if (lst.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("SimCamera", "回放目录里没有图片：%1").arg(strDir); return {}; }
    // 20260903 ZJH 自然序：img_2 排在 img_10 前面，与人看文件夹的顺序一致（QCollator numeric）
    QCollator collator;
    collator.setNumericMode(true);
    std::sort(lst.begin(), lst.end(), [&collator](const QString& a, const QString& b) { return collator.compare(a, b) < 0; });
    for (QString& s : lst) s = dir.absoluteFilePath(s);
    return lst;
}

bool SimCamera::open(const QString& strSerial, QString* pErr) {
    if (strSerial != m_cfg.strName) { if (pErr) *pErr = QStringLiteral("no such camera: %1").arg(strSerial); return false; }
    if (m_bOpen.load()) return true;
    if (!m_cfg.strFolder.isEmpty()) {
        // 20260903 ZJH 回放模式：先扫目录、用第一张图定图幅，池按它 init；第一张读不出来就当目录坏了
        m_lstFiles = scanFolder(m_cfg.strFolder, pErr);
        if (m_lstFiles.isEmpty()) return false;
        try {
            HalconCpp::HImage first;
            first.ReadImage(m_lstFiles.first().toStdString().c_str());
            m_cfg.nWidth = static_cast<int>(first.Width());
            m_cfg.nHeight = static_cast<int>(first.Height());
        } catch (HalconCpp::HException& e) {
            if (pErr) *pErr = QCoreApplication::translate("SimCamera", "读第一张图失败 %1：%2").arg(m_lstFiles.first(), QString::fromUtf8(e.ErrorMessage().Text()));
            return false;
        }
        m_nNextIndex.store(m_cfg.nStartIndex < 0 || m_cfg.nStartIndex >= m_lstFiles.size() ? 0 : m_cfg.nStartIndex);
        m_bFolderDone.store(false);
        QZ_LOGI("SimCamera", QStringLiteral("%1 回放 %2 张，%3x%4，loop=%5").arg(m_cfg.strName).arg(m_lstFiles.size()).arg(m_cfg.nWidth).arg(m_cfg.nHeight).arg(m_cfg.bLoop));
    }
    // 20260903 ZJH 池只能 init 一次；关了再开复用同一个池
    // 20260904 ZJH 终审 C2：正因为「只能 init 一次」，块大小是终身固定的，而回放模式每次 open() 都拿新目录第一张图
    // 重定 m_cfg.nWidth/nHeight。序列 open(640×512) → close() → setFeature("Folder", 1280×1024 的目录) → open()
    // 之后，produceFromFolder 的图幅守卫拿**新**尺寸比对会通过，然后往仍是 640×512 的块里 memcpy 1.25 MB ——
    // 堆缓冲区越界写，砸的是相邻帧正在用的像素或 arena 边界，是 UB 而不是异常。所以在 init 之前就把两个尺寸摆出来
    // 当场拒绝，绝不让它走到 memcpy。换图幅的正确做法是**新建一个 SimCamera 对象**（连池一起换），不是 close/open
    const size_t nNeedBytes = static_cast<size_t>(m_cfg.nWidth) * static_cast<size_t>(m_cfg.nHeight);
    const foundation::BlockPoolStats stPool = m_pPool->stats();
    if (stPool.nTotal == 0) {
        if (!m_pPool->init(nNeedBytes, m_cfg.nPoolBlocks, pErr)) return false;
    } else if (stPool.nBlockBytes < nNeedBytes) {
        // 20260904 ZJH 报文把两个尺寸都点名：现场看到的要是「块 3072 字节装不下 128×96（12288 字节）」，
        // 不是笼统的「打开失败」——一眼看得出是换了图幅，也一眼看得出该怎么办
        if (pErr) *pErr = QCoreApplication::translate("SimCamera", "池块 %1 字节装不下新图幅 %2×%3（需 %4 字节）：池只能 init 一次，换图幅请新建相机对象")
                              .arg(static_cast<qulonglong>(stPool.nBlockBytes)).arg(m_cfg.nWidth).arg(m_cfg.nHeight).arg(static_cast<qulonglong>(nNeedBytes));
        return false;
    }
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
    } else if (strName == QStringLiteral("Folder")) {
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Folder cannot change while grabbing"); return false; }
        m_cfg.strFolder = v.toString();
        QStringList lst = scanFolder(m_cfg.strFolder, pErr);   // 20260903 ZJH 改目录立刻重扫，坏路径当场报
        if (lst.isEmpty()) return false;
        m_lstFiles = lst;
        m_nNextIndex.store(0);
        m_bFolderDone.store(false);
        return true;
    } else if (strName == QStringLiteral("Loop")) {
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Loop cannot change while grabbing"); return false; }
        m_cfg.bLoop = v.toBool();
        m_bFolderDone.store(false);
        return true;
    } else if (strName == QStringLiteral("StartIndex")) {
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("StartIndex cannot change while grabbing"); return false; }
        const int n = v.toInt();
        if (n < 0 || (m_lstFiles.size() > 0 && n >= m_lstFiles.size())) { if (pErr) *pErr = QStringLiteral("StartIndex out of range"); return false; }
        m_cfg.nStartIndex = n;
        m_nNextIndex.store(n);
        m_bFolderDone.store(false);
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
    if (strName == QStringLiteral("Folder")) { if (pOut) *pOut = m_cfg.strFolder; return true; }
    if (strName == QStringLiteral("Loop")) { if (pOut) *pOut = m_cfg.bLoop; return true; }
    if (strName == QStringLiteral("StartIndex")) { if (pOut) *pOut = m_cfg.nStartIndex; return true; }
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
    QZ_LOGI("SimCamera", QStringLiteral("%1 grabbing at %2 fps, %3x%4, %5").arg(m_cfg.strName).arg(dFps).arg(m_cfg.nWidth).arg(m_cfg.nHeight)
                .arg(m_cfg.strFolder.isEmpty() ? QStringLiteral("synthetic") : QStringLiteral("folder")));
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

bool SimCamera::produceFromFolder(foundation::ByteBlock* pBlock, RawFrame* pRaw) {
    // 20260903 ZJH 工作线程独占本函数：m_lstFiles 在 open/setFeature（停流时）写、这里只读；尺寸不符的文件跳过并只警告一次；
    // 连续跳过一整轮说明没有一张能用，退出避免死循环
    for (int nTried = 0; nTried < m_lstFiles.size(); ++nTried) {
        int nIdx = m_nNextIndex.load();
        if (nIdx >= m_lstFiles.size()) {
            if (!m_cfg.bLoop) {
                if (!m_bFolderDone.exchange(true)) QZ_LOGI("SimCamera", QStringLiteral("%1 回放结束（不循环）").arg(m_cfg.strName));
                m_pPool->release(pBlock);
                return false;   // 20260903 ZJH 只停产帧不停线程：工作线程不能 join 自己，stopGrab 归控制线程
            }
            nIdx = 0;
        }
        m_nNextIndex.store(nIdx + 1);
        try {
            HalconCpp::HImage img;
            img.ReadImage(m_lstFiles[nIdx].toStdString().c_str());
            if (img.CountChannels() > 1) img = img.Rgb1ToGray();
            HalconCpp::HString strType;
            Hlong nW = 0, nH = 0;
            img.GetImagePointer1(&strType, &nW, &nH);
            if (std::string(strType.Text()) != "byte") img = img.ConvertImageType("byte");
            if (nW != m_cfg.nWidth || nH != m_cfg.nHeight) {
                if (!m_setSizeWarned.contains(nIdx)) { m_setSizeWarned.insert(nIdx); QZ_LOGW("SimCamera", QStringLiteral("%1 跳过尺寸不符的 %2（%3x%4，期望 %5x%6）").arg(m_cfg.strName, m_lstFiles[nIdx]).arg(nW).arg(nH).arg(m_cfg.nWidth).arg(m_cfg.nHeight)); }
                continue;
            }
            // 20260904 ZJH 终审 C2 的第二道防线：上面 open() 的池守卫本该让这条永不成立，但 memcpy 一旦越界就是
            // 无声的堆破坏（既不抛也不崩在当场），代价与「多一次整数比较」完全不对等，所以在交指针之前再拦一次。
            // 拦下时归还块并返回 false（与「这轮不出帧」的既有契约一致），调用方 produce() 不会重复归还
            const size_t nCopyBytes = static_cast<size_t>(nW) * static_cast<size_t>(nH);
            if (pBlock->nBytes < nCopyBytes) {
                QZ_LOGW("SimCamera", QStringLiteral("%1 池块 %2 字节装不下 %3（%4x%5，需 %6 字节），本轮不出帧")
                            .arg(m_cfg.strName).arg(static_cast<qulonglong>(pBlock->nBytes)).arg(m_lstFiles[nIdx]).arg(nW).arg(nH).arg(static_cast<qulonglong>(nCopyBytes)));
                m_pPool->release(pBlock);
                return false;
            }
            void* pSrc = img.GetImagePointer1(&strType, &nW, &nH);
            std::memcpy(pBlock->pData, pSrc, nCopyBytes);   // 20260903 ZJH 一次拷贝进池块，与真相机 SDK 回调同形
        } catch (HalconCpp::HException& e) {
            QZ_LOGW("SimCamera", QStringLiteral("%1 读图失败 %2：%3").arg(m_cfg.strName, m_lstFiles[nIdx], QString::fromUtf8(e.ErrorMessage().Text())));
            continue;
        }
        pRaw->nPartNo = m_nPartNo.fetch_add(1) + 1;
        return true;
    }
    m_pPool->release(pBlock);
    return false;
}

void SimCamera::produce() {
    foundation::ByteBlock* pBlock = m_pPool->acquire();
    if (!pBlock) return;   // 20260903 ZJH 池空即丢帧，池的 nFailed 就是丢帧数（spec §4.3），绝不等
    const int nW = m_cfg.nWidth, nH = m_cfg.nHeight;
    RawFrame raw;
    raw.pBlock = pBlock; raw.nWidth = nW; raw.nHeight = nH; raw.nChannels = 1;
    if (!m_lstFiles.isEmpty()) {
        if (!produceFromFolder(pBlock, &raw)) return;   // 块已在里面归还
    } else {
        quint8* pPixels = pBlock->pData;
        const quint64 nIdForBar = m_nFrameId.load() + 1;
        // 20260903 ZJH 图案：每行灰度 = 行号 * 255 / 高（行渐变），再画一条随帧号右移的 16 像素白竖条，肉眼能看出顺序
        const int nBarX = static_cast<int>((nIdForBar * 8) % static_cast<quint64>(nW));
        for (int y = 0; y < nH; ++y) {
            std::memset(pPixels + static_cast<size_t>(y) * static_cast<size_t>(nW), static_cast<int>(y * 255 / (nH > 1 ? nH - 1 : 1)), static_cast<size_t>(nW));
            for (int x = nBarX; x < nBarX + 16 && x < nW; ++x) pPixels[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)] = 255;
        }
    }
    raw.nFrameId = m_nFrameId.fetch_add(1) + 1;
    raw.nTsUs = foundation::nowUs();
    FrameHandler handler;
    { QMutexLocker locker(&m_mutex); handler = m_handler; }
    if (handler) handler(raw);
    else m_pPool->release(pBlock);   // 20260903 ZJH 没人接就立刻归还，块不能凭空消失
}

}
