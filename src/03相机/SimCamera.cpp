#include "SimCamera.h"
#include "Clock.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include "PathExpand.h"
#include "PeerImageName.h"   // 20261111 ZJH 评审 G1：同组帧（_C<n>）文件名判据，回放目录跳过它们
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
    // 20261031 ZJH 构造：记下所属相机与产帧间隔
    SimWorker(SimCamera* pOwner, const QString& strName, int nIntervalMs)
        : WorkerBase(strName), m_pOwner(pOwner), m_nIntervalMs(nIntervalMs) {}
    // 20261031 ZJH 线程起来后建产帧定时器（在这里建它才归工作线程）
    void onStarted() override {
        m_pTimer = new QTimer(this);  // 20261031 ZJH 父对象是本工作对象，随它销毁
        m_pTimer->setTimerType(Qt::PreciseTimer);                        // 20261031 ZJH 精确定时器，按毫秒准点产帧
        connect(m_pTimer, &QTimer::timeout, this, [this] {               // 20261031 ZJH 定时器每跳一次：喂狗，连续模式下产一帧
            beat();                   // 20261031 ZJH 先喂一次狗
            if (!m_pOwner->m_bTriggerMode.load()) m_pOwner->produce();   // 20260903 ZJH 触发模式下定时器只喂狗不产帧
        });
        m_pTimer->start(m_nIntervalMs);  // 20261031 ZJH 按产帧间隔开跑
    }
    void onStopping() override { if (m_pTimer) m_pTimer->stop(); }  // 20261031 ZJH 停线程前先停定时器
private:
    SimCamera* m_pOwner;  // 20261031 ZJH 所属相机
    int        m_nIntervalMs;  // 20261031 ZJH 产帧间隔（毫秒）
    QTimer*    m_pTimer = nullptr;  // 20261031 ZJH 产帧定时器，onStarted 里建
};

// 20261031 ZJH 构造：存配置，建空池（open 时才按图幅分配）
SimCamera::SimCamera(const SimCameraConfig& cfg) : m_cfg(cfg), m_pPool(std::make_shared<foundation::ByteBlockPool>()) {
    BlockPoolRegistry::add(m_pPool);  // 20261031 ZJH 登记池：HALCON 的释放回调才能反查回收
}

// 20261031 ZJH 析构：先停产帧线程
SimCamera::~SimCamera() {
    stopGrab();  // 20261031 ZJH 产帧线程还会用本对象，析构前先停掉
}

// 20261031 ZJH 只列出自己这一台
QVector<CameraInfo> SimCamera::enumerate() {
    return {CameraInfo{m_cfg.strName, QStringLiteral("SimCamera"), brand()}};  // 20261031 ZJH 序列号即相机名，型号固定为 SimCamera
}

// 20261031 ZJH 扫回放目录：取常见图片格式，按自然序排成全路径列表，失败返回空表并说明
QStringList SimCamera::scanFolder(const QString& strFolder, QString* pErr) {
    const QString strDir = abi::expandEnv(strFolder);  // 20261031 ZJH 展开路径里的环境变量
    QDir dir(strDir);  // 20261031 ZJH 回放目录
    // 20261031 ZJH 目录不存在：报错并返回空表
    if (!dir.exists()) { if (pErr) *pErr = QCoreApplication::translate("SimCamera", "回放目录不存在：%1").arg(strDir); return {}; }
    // 20261031 ZJH 只取 png、bmp、tif、jpg 几种图片文件
    QStringList lst = dir.entryList({QStringLiteral("*.png"), QStringLiteral("*.bmp"), QStringLiteral("*.tif"), QStringLiteral("*.tiff"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg")}, QDir::Files);
    // 20261111 ZJH 评审 G1：同组帧（_C<n>）不回放——否则把存图目录当回放源时件数翻 N 倍、第一路交替吃到第二路的图
    lst.erase(std::remove_if(lst.begin(), lst.end(), [](const QString& strName) { return abi::isPeerImageFileName(strName); }), lst.end());
    // 20261031 ZJH 一张图片都没有：报错并返回空表
    if (lst.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("SimCamera", "回放目录里没有图片：%1").arg(strDir); return {}; }
    // 20260903 ZJH 自然序：img_2 排在 img_10 前面，与人看文件夹的顺序一致（QCollator numeric）
    QCollator collator;
    collator.setNumericMode(true);  // 20261031 ZJH 文件名里的数字按大小比较
    // 20261031 ZJH 按自然序排序
    std::sort(lst.begin(), lst.end(), [&collator](const QString& a, const QString& b) { return collator.compare(a, b) < 0; });
    for (QString& s : lst) s = dir.absoluteFilePath(s);  // 20261031 ZJH 换成全路径
    return lst;                     // 20261031 ZJH 交出排好的文件列表
}

// 20261031 ZJH 打开：核序列号，回放模式先扫目录、按第一张图定图幅，再按图幅分配池
bool SimCamera::open(const QString& strSerial, QString* pErr) {
    // 20261031 ZJH 序列号必须等于相机名
    if (strSerial != m_cfg.strName) { if (pErr) *pErr = QStringLiteral("no such camera: %1").arg(strSerial); return false; }
    if (m_bOpen.load()) return true;  // 20261031 ZJH 已经开着：直接成功
    if (!m_cfg.strFolder.isEmpty()) {  // 20261031 ZJH 配了回放目录：回放模式
        // 20260903 ZJH 回放模式：先扫目录、用第一张图定图幅，池按它 init；第一张读不出来就当目录坏了
        m_lstFiles = scanFolder(m_cfg.strFolder, pErr);
        if (m_lstFiles.isEmpty()) return false;  // 20261031 ZJH 目录坏了，原因已写进 pErr
        try {  // 20261031 ZJH 读不出第一张图会抛异常
            HalconCpp::HImage first;             // 20261031 ZJH 第一张图
            first.ReadImage(m_lstFiles.first().toStdString().c_str());  // 20261031 ZJH 读第一张图
            m_cfg.nWidth = static_cast<int>(first.Width());             // 20261031 ZJH 图幅按第一张图定：宽
            m_cfg.nHeight = static_cast<int>(first.Height());           // 20261031 ZJH 图幅按第一张图定：高
        } catch (HalconCpp::HException& e) {  // 20261031 ZJH 第一张读不出：当目录坏了
            // 20261031 ZJH 说清哪张图与 HALCON 原因
            if (pErr) *pErr = QCoreApplication::translate("SimCamera", "读第一张图失败 %1：%2").arg(m_lstFiles.first(), QString::fromUtf8(e.ErrorMessage().Text()));
            return false;  // 20261031 ZJH 打开失败
        }
        // 20261031 ZJH 起始下标越界就从 0 起
        m_nNextIndex.store(m_cfg.nStartIndex < 0 || m_cfg.nStartIndex >= m_lstFiles.size() ? 0 : m_cfg.nStartIndex);
        m_bFolderDone.store(false);  // 20261031 ZJH 回放未结束
        // 20261031 ZJH 记信息日志：张数、图幅、是否循环
        QZ_LOGI("SimCamera", QStringLiteral("%1 回放 %2 张，%3x%4，loop=%5").arg(m_cfg.strName).arg(m_lstFiles.size()).arg(m_cfg.nWidth).arg(m_cfg.nHeight).arg(m_cfg.bLoop));
    }
    // 20260903 ZJH 池只能 init 一次；关了再开复用同一个池
    // 20260904 ZJH 终审 C2：正因为「只能 init 一次」，块大小是终身固定的，而回放模式每次 open() 都拿新目录第一张图
    // 重定 m_cfg.nWidth/nHeight。序列 open(640×512) → close() → setFeature("Folder", 1280×1024 的目录) → open()
    // 之后，produceFromFolder 的图幅守卫拿**新**尺寸比对会通过，然后往仍是 640×512 的块里 memcpy 1.25 MB ——
    // 堆缓冲区越界写，砸的是相邻帧正在用的像素或 arena 边界，是 UB 而不是异常。所以在 init 之前就把两个尺寸摆出来
    // 当场拒绝，绝不让它走到 memcpy。换图幅的正确做法是**新建一个 SimCamera 对象**（连池一起换），不是 close/open
    const size_t nNeedBytes = static_cast<size_t>(m_cfg.nWidth) * static_cast<size_t>(m_cfg.nHeight);
    const foundation::BlockPoolStats stPool = m_pPool->stats();  // 20261031 ZJH 池的现状
    if (stPool.nTotal == 0) {  // 20261031 ZJH 还没分配过：按图幅分配
        if (!m_pPool->init(nNeedBytes, m_cfg.nPoolBlocks, pErr)) return false;  // 20261031 ZJH 分配失败，原因已写进 pErr
    } else if (stPool.nBlockBytes < nNeedBytes) {                // 20261031 ZJH 已分配但块装不下新图幅
        // 20260904 ZJH 报文把两个尺寸都点名：现场看到的要是「块 3072 字节装不下 128×96（12288 字节）」，
        // 不是笼统的「打开失败」——一眼看得出是换了图幅，也一眼看得出该怎么办
        if (pErr) *pErr = QCoreApplication::translate("SimCamera", "池块 %1 字节装不下新图幅 %2×%3（需 %4 字节）：池只能 init 一次，换图幅请新建相机对象")
                              .arg(static_cast<qulonglong>(stPool.nBlockBytes)).arg(m_cfg.nWidth).arg(m_cfg.nHeight).arg(static_cast<qulonglong>(nNeedBytes));
        return false;  // 20261031 ZJH 打开失败
    }
    m_bOpen.store(true);  // 20261031 ZJH 标记已打开
    return true;          // 20261031 ZJH 打开成功
}

void SimCamera::close() { stopGrab(); m_bOpen.store(false); }  // 20261031 ZJH 关闭：先停产帧，再标记关闭（池保留）

// 20261031 ZJH 写一个参数：触发模式、帧率、回放目录、循环、起始下标，曝光与增益只记下
bool SimCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    QMutexLocker locker(&m_mutex);   // 20260903 ZJH 一把锁盖住整个函数：dFps 是普通 double，写它与 getFeature/startGrab 读它必须互斥，不能只护住 map
    if (strName == QStringLiteral("TriggerMode")) {  // 20261031 ZJH 触发模式
        const QString s = v.toString();              // 20261031 ZJH 只认 On / Off
        // 20261031 ZJH 其余值拒绝
        if (s != QStringLiteral("On") && s != QStringLiteral("Off")) { if (pErr) *pErr = QStringLiteral("TriggerMode must be On/Off"); return false; }
        m_bTriggerMode.store(s == QStringLiteral("On"));  // 20261031 ZJH 真 = 只在软触发时产帧
        return true;  // 20261031 ZJH 写成功
    } else if (strName == QStringLiteral("Fps")) {        // 20261031 ZJH 帧率
        if (v.toDouble() <= 0.0) { if (pErr) *pErr = QStringLiteral("Fps must be > 0"); return false; }  // 20261031 ZJH 必须为正
        // 20261031 ZJH 取流期间不能改（定时器间隔已定）
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Fps cannot change while grabbing"); return false; }
        m_cfg.dFps = v.toDouble();  // 20261031 ZJH 下次 startGrab 按新帧率
        return true;                // 20261031 ZJH 写成功
    } else if (strName == QStringLiteral("Folder")) {          // 20261031 ZJH 回放目录
        // 20261031 ZJH 取流期间不能改
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Folder cannot change while grabbing"); return false; }
        m_cfg.strFolder = v.toString();                        // 20261031 ZJH 记下新目录
        QStringList lst = scanFolder(m_cfg.strFolder, pErr);   // 20260903 ZJH 改目录立刻重扫，坏路径当场报
        if (lst.isEmpty()) return false;                       // 20261031 ZJH 目录坏了，原因已写进 pErr
        m_lstFiles = lst;  // 20261031 ZJH 换上新的文件列表
        m_nNextIndex.store(0);  // 20261031 ZJH 从第一张放起
        m_bFolderDone.store(false);  // 20261031 ZJH 回放未结束
        return true;                 // 20261031 ZJH 写成功
    } else if (strName == QStringLiteral("Loop")) {  // 20261031 ZJH 是否循环
        // 20261031 ZJH 取流期间不能改
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("Loop cannot change while grabbing"); return false; }
        m_cfg.bLoop = v.toBool();    // 20261031 ZJH 记下是否循环
        m_bFolderDone.store(false);  // 20261031 ZJH 回放未结束
        return true;                 // 20261031 ZJH 写成功
    } else if (strName == QStringLiteral("StartIndex")) {  // 20261031 ZJH 回放起始下标
        // 20261031 ZJH 取流期间不能改
        if (m_bGrabbing.load()) { if (pErr) *pErr = QStringLiteral("StartIndex cannot change while grabbing"); return false; }
        const int n = v.toInt();     // 20261031 ZJH 新下标
        // 20261031 ZJH 负数或超出文件数就拒绝（还没扫过目录时只查负数）
        if (n < 0 || (m_lstFiles.size() > 0 && n >= m_lstFiles.size())) { if (pErr) *pErr = QStringLiteral("StartIndex out of range"); return false; }
        m_cfg.nStartIndex = n;       // 20261031 ZJH 记进配置
        m_nNextIndex.store(n);       // 20261031 ZJH 下一张从它放起
        m_bFolderDone.store(false);  // 20261031 ZJH 回放未结束
        return true;                 // 20261031 ZJH 写成功
    } else if (strName != QStringLiteral("ExposureTime") && strName != QStringLiteral("Gain")) {  // 20261031 ZJH 除曝光、增益外都不认识
        if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName);  // 20261031 ZJH 说明原因
        return false;                   // 20261031 ZJH 写失败
    }
    m_mapFeatures.insert(strName, v);   // 20260903 ZJH 模拟相机只记住曝光与增益，不影响图案
    return true;                        // 20261031 ZJH 写成功
}

// 20261031 ZJH 读一个参数：触发模式、帧率、回放相关的键，以及记下的曝光、增益
bool SimCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 整个函数持锁，与 setFeature 互斥
    // 20261031 ZJH 触发模式
    if (strName == QStringLiteral("TriggerMode")) { if (pOut) *pOut = m_bTriggerMode.load() ? QStringLiteral("On") : QStringLiteral("Off"); return true; }
    if (strName == QStringLiteral("Fps")) { if (pOut) *pOut = m_cfg.dFps; return true; }  // 20261031 ZJH 帧率
    if (strName == QStringLiteral("Folder")) { if (pOut) *pOut = m_cfg.strFolder; return true; }  // 20261031 ZJH 回放目录
    if (strName == QStringLiteral("Loop")) { if (pOut) *pOut = m_cfg.bLoop; return true; }        // 20261031 ZJH 是否循环
    if (strName == QStringLiteral("StartIndex")) { if (pOut) *pOut = m_cfg.nStartIndex; return true; }  // 20261031 ZJH 回放起始下标
    // 20261031 ZJH 没记过的参数：报不认识
    if (!m_mapFeatures.contains(strName)) { if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName); return false; }
    if (pOut) *pOut = m_mapFeatures.value(strName);  // 20261031 ZJH 交出记下的值
    return true;  // 20261031 ZJH 读到了
}

// 20261031 ZJH 开始取流：起产帧线程，按帧率定时产帧
bool SimCamera::startGrab(FrameHandler handler, QString* pErr) {
    if (!m_bOpen.load()) { if (pErr) *pErr = QStringLiteral("camera not open"); return false; }  // 20261031 ZJH 没打开：不能取流
    // 20260903 ZJH 查改必须原子（终审 I3）：原来「先 load 再 store」中间隔着建宿主与 start()，
    // 两条控制线程同时进来会各建一个 WorkerHost，后一个把前一个的 m_pHost 冲掉，被冲掉的那条线程就此失联
    bool bExpected = false;
    // 20261031 ZJH 原子地从未取流切到取流，已在取流就拒绝
    if (!m_bGrabbing.compare_exchange_strong(bExpected, true)) { if (pErr) *pErr = QStringLiteral("already grabbing"); return false; }
    double dFps = 0.0;  // 20261031 ZJH 锁内取出的帧率
    // 20260903 ZJH 锁内取一次 dFps：setFeature 可能同时在改它
    { QMutexLocker locker(&m_mutex); dFps = m_cfg.dFps; m_handler = std::move(handler); }
    // 20261031 ZJH 帧间隔按四舍五入换算成毫秒，至少 1 毫秒
    const int nIntervalMs = static_cast<int>(1000.0 / dFps + 0.5) < 1 ? 1 : static_cast<int>(1000.0 / dFps + 0.5);
    // 20260903 ZJH 宿主一次性：每次 startGrab 新建一个，上一次的已在 stopGrab 里停掉；心跳周期给定时器留两倍余量
    // 20260903 ZJH 先建在局部再交给成员：start() 会等工作线程起来，而工作线程一起来就可能 produce()（要 m_mutex），
    // 锁着 m_mutex 调 start() 就是自找死锁
    auto pHost = std::make_unique<foundation::WorkerHost>(std::make_unique<SimWorker>(this, m_cfg.strName + QStringLiteral("-grab"), nIntervalMs),
                                                          nIntervalMs * 2 < 20 ? 20 : nIntervalMs * 2);
    if (!pHost->start()) {  // 20261031 ZJH 产帧线程起不来
        if (pErr) *pErr = QStringLiteral("worker start failed");  // 20261031 ZJH 说明原因
        // 20260903 ZJH 失败要把状态退回原样：标志位复原、回调清掉，否则相机卡在「正在取流」再也 start 不进来
        QMutexLocker locker(&m_mutex);
        m_handler = nullptr;  // 20261031 ZJH 清掉处理器
        m_bGrabbing.store(false);  // 20261031 ZJH 退回未取流
        return false;              // 20261031 ZJH 取流失败
    }
    // 20260903 ZJH m_pHost 的赋值也在锁内（终审 I3）：softTrigger 可能同时在别的线程读它
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }
    // 20261031 ZJH 记信息日志：帧率、图幅，以及合成图还是回放
    QZ_LOGI("SimCamera", QStringLiteral("%1 grabbing at %2 fps, %3x%4, %5").arg(m_cfg.strName).arg(dFps).arg(m_cfg.nWidth).arg(m_cfg.nHeight)
                .arg(m_cfg.strFolder.isEmpty() ? QStringLiteral("synthetic") : QStringLiteral("folder")));
    return true;  // 20261031 ZJH 取流已开始
}

// 20261031 ZJH 停止取流：锁外停产帧线程，再清处理器
void SimCamera::stopGrab() {
    if (!m_bGrabbing.exchange(false)) return;  // 20261031 ZJH 本来就没在取流
    // 20260903 ZJH 锁内把宿主搬进局部再放锁（终审 I3）：绝不能锁着 m_mutex 调 stop()——stop 要等工作线程收尾，
    // 而工作线程正在 produce() 里排队要这同一把锁，就是死锁。搬走之后 softTrigger 读到的是空，自然返回 false
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }  // 20261031 ZJH 锁内把宿主搬出来
    if (pHost) {  // 20261031 ZJH 有宿主才停
        // 20260903 ZJH 先停线程再清回调：回调可能正在工作线程里跑，清早了它会拿到空的 std::function
        const foundation::StopResult result = pHost->stop(2000);
        // 20261031 ZJH 2 s 没停下、被强杀：记致命日志
        if (result == foundation::StopResult::Terminated) QZ_LOGF("SimCamera", QStringLiteral("%1 grab thread terminated").arg(m_cfg.strName));
        pHost.reset();  // 20261031 ZJH 释放宿主
    }
    QMutexLocker locker(&m_mutex);  // 20261031 ZJH 持锁清处理器
    m_handler = nullptr;            // 20261031 ZJH 线程已停，放掉处理器
}

// 20261031 ZJH 软触发：往产帧线程投一次产帧
bool SimCamera::softTrigger() {
    if (!m_bGrabbing.load()) return false;  // 20261031 ZJH 没在取流：返回假，不是错误
    // 20260903 ZJH 锁内拷出裸指针、锁外投递（终审 I3）：invoke 是非阻塞的队列投递，但它内部还要拿 WorkerHost 自己的锁，
    // 在 m_mutex 里调等于把两把锁串起来。裸指针在锁外用的前提写在 ICamera.h 的线程契约里：
    // 调用方不得让 softTrigger 与 stopGrab/close 交叠——那两个是控制线程的事，控制线程是串行的
    foundation::WorkerHost* pHost = nullptr;
    { QMutexLocker locker(&m_mutex); pHost = m_pHost.get(); }  // 20261031 ZJH 锁内拷出宿主的裸指针
    if (!pHost) return false;   // 20260903 ZJH startGrab 还没把宿主挂上，或 stopGrab 已经摘走
    return pHost->invoke([this] { produce(); });               // 20261031 ZJH 投递到产帧线程上产一帧，投递成功返回真
}

// 20261031 ZJH 回放模式：读下一张图拷进块，成功返回真，这一轮不出帧返回假（块已归还）
bool SimCamera::produceFromFolder(foundation::ByteBlock* pBlock, RawFrame* pRaw) {
    // 20260903 ZJH 工作线程独占本函数：m_lstFiles 在 open/setFeature（停流时）写、这里只读；尺寸不符的文件跳过并只警告一次；
    // 连续跳过一整轮说明没有一张能用，退出避免死循环
    for (int nTried = 0; nTried < m_lstFiles.size(); ++nTried) {
        int nIdx = m_nNextIndex.load();  // 20261031 ZJH 这一张的下标
        if (nIdx >= m_lstFiles.size()) {  // 20261031 ZJH 放到头了
            if (!m_cfg.bLoop) {           // 20261031 ZJH 不循环：回放结束
                // 20261031 ZJH 第一次发现放完时记一条信息日志
                if (!m_bFolderDone.exchange(true)) QZ_LOGI("SimCamera", QStringLiteral("%1 回放结束（不循环）").arg(m_cfg.strName));
                m_pPool->release(pBlock);  // 20261031 ZJH 归还块
                return false;   // 20260903 ZJH 只停产帧不停线程：工作线程不能 join 自己，stopGrab 归控制线程
            }
            nIdx = 0;           // 20261031 ZJH 循环：从第一张重新放
        }
        m_nNextIndex.store(nIdx + 1);  // 20261031 ZJH 先把下标推到下一张
        try {                   // 20261031 ZJH 读图失败会抛异常
            HalconCpp::HImage img;     // 20261031 ZJH 这一张图
            img.ReadImage(m_lstFiles[nIdx].toStdString().c_str());  // 20261031 ZJH 读图
            if (img.CountChannels() > 1) img = img.Rgb1ToGray();    // 20261031 ZJH 彩色图转灰度
            HalconCpp::HString strType;  // 20261031 ZJH 像素类型
            Hlong nW = 0, nH = 0;        // 20261031 ZJH 图宽、图高
            img.GetImagePointer1(&strType, &nW, &nH);               // 20261031 ZJH 先取类型与图幅
            if (std::string(strType.Text()) != "byte") img = img.ConvertImageType("byte");  // 20261031 ZJH 不是 8 位就转成 8 位
            if (nW != m_cfg.nWidth || nH != m_cfg.nHeight) {        // 20261031 ZJH 与打开时定的图幅不符
                // 20261031 ZJH 每个下标只警告一次，然后跳过
                if (!m_setSizeWarned.contains(nIdx)) { m_setSizeWarned.insert(nIdx); QZ_LOGW("SimCamera", QStringLiteral("%1 跳过尺寸不符的 %2（%3x%4，期望 %5x%6）").arg(m_cfg.strName, m_lstFiles[nIdx]).arg(nW).arg(nH).arg(m_cfg.nWidth).arg(m_cfg.nHeight)); }
                continue;
            }
            // 20260904 ZJH 终审 C2 的第二道防线：上面 open() 的池守卫本该让这条永不成立，但 memcpy 一旦越界就是
            // 无声的堆破坏（既不抛也不崩在当场），代价与「多一次整数比较」完全不对等，所以在交指针之前再拦一次。
            // 拦下时归还块并返回 false（与「这轮不出帧」的既有契约一致），调用方 produce() 不会重复归还
            const size_t nCopyBytes = static_cast<size_t>(nW) * static_cast<size_t>(nH);
            if (pBlock->nBytes < nCopyBytes) {  // 20261031 ZJH 块装不下这张图
                // 20261031 ZJH 记警告：块大小、图名、图幅与所需字节数
                QZ_LOGW("SimCamera", QStringLiteral("%1 池块 %2 字节装不下 %3（%4x%5，需 %6 字节），本轮不出帧")
                            .arg(m_cfg.strName).arg(static_cast<qulonglong>(pBlock->nBytes)).arg(m_lstFiles[nIdx]).arg(nW).arg(nH).arg(static_cast<qulonglong>(nCopyBytes)));
                m_pPool->release(pBlock);       // 20261031 ZJH 归还块
                return false;                   // 20261031 ZJH 这一轮不出帧
            }
            void* pSrc = img.GetImagePointer1(&strType, &nW, &nH);  // 20261031 ZJH 取（可能已转换过的）图的像素指针
            std::memcpy(pBlock->pData, pSrc, nCopyBytes);   // 20260903 ZJH 一次拷贝进池块，与真相机 SDK 回调同形
        } catch (HalconCpp::HException& e) {                // 20261031 ZJH 读图失败：记警告，试下一张
            // 20261031 ZJH 记警告：哪张图与 HALCON 原因
            QZ_LOGW("SimCamera", QStringLiteral("%1 读图失败 %2：%3").arg(m_cfg.strName, m_lstFiles[nIdx], QString::fromUtf8(e.ErrorMessage().Text())));
            continue;
        }
        pRaw->nPartNo = m_nPartNo.fetch_add(1) + 1;  // 20261031 ZJH 一张图一件，件号 1 起
        return true;  // 20261031 ZJH 出帧
    }
    m_pPool->release(pBlock);                        // 20261031 ZJH 一整轮都没有能用的图：归还块
    return false;     // 20261031 ZJH 这一轮不出帧
}

// 20261031 ZJH 产一帧（产帧线程上）：借块、填合成图案或回放图，交给处理器
void SimCamera::produce() {
    foundation::ByteBlock* pBlock = m_pPool->acquire();  // 20261031 ZJH 借一块池内存
    if (!pBlock) return;   // 20260903 ZJH 池空即丢帧，池的 nFailed 就是丢帧数（spec §4.3），绝不等
    const int nW = m_cfg.nWidth, nH = m_cfg.nHeight;     // 20261031 ZJH 图幅
    RawFrame raw;          // 20261031 ZJH 交给处理器的一帧
    raw.pBlock = pBlock; raw.nWidth = nW; raw.nHeight = nH; raw.nChannels = 1;  // 20261031 ZJH 块、图幅，单通道
    if (!m_lstFiles.isEmpty()) {                        // 20261031 ZJH 回放模式
        if (!produceFromFolder(pBlock, &raw)) return;   // 块已在里面归还
    } else {  // 20261031 ZJH 合成图模式
        quint8* pPixels = pBlock->pData;                // 20261031 ZJH 块的像素首地址
        const quint64 nIdForBar = m_nFrameId.load() + 1;  // 20261031 ZJH 本帧的帧号，定竖条位置
        // 20260903 ZJH 图案：每行灰度 = 行号 * 255 / 高（行渐变），再画一条随帧号右移的 16 像素白竖条，肉眼能看出顺序
        const int nBarX = static_cast<int>((nIdForBar * 8) % static_cast<quint64>(nW));
        for (int y = 0; y < nH; ++y) {                    // 20261031 ZJH 逐行填
            // 20261031 ZJH 整行填同一灰度：行号越大越亮
            std::memset(pPixels + static_cast<size_t>(y) * static_cast<size_t>(nW), static_cast<int>(y * 255 / (nH > 1 ? nH - 1 : 1)), static_cast<size_t>(nW));
            // 20261031 ZJH 再把竖条覆盖的 16 列涂成最亮
            for (int x = nBarX; x < nBarX + 16 && x < nW; ++x) pPixels[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)] = 255;
        }
    }
    raw.nFrameId = m_nFrameId.fetch_add(1) + 1;  // 20261031 ZJH 帧号 1 起
    raw.nTsUs = foundation::nowUs();             // 20261031 ZJH 出帧的主机单调时刻
    FrameHandler handler;                        // 20261031 ZJH 锁内拷出的处理器
    { QMutexLocker locker(&m_mutex); handler = m_handler; }  // 20261031 ZJH 锁内拷一份，锁外调
    if (handler) handler(raw);       // 20261031 ZJH 有处理器就交给它
    else m_pPool->release(pBlock);   // 20260903 ZJH 没人接就立刻归还，块不能凭空消失
}

}
