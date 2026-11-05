#include "PluginCamera.h"
#include <vector>   // 20260929 ZJH M9 C3：featureInfo 的缓冲
#include "AcquisitionWorker.h"
#include "Clock.h"          // 20260905 ZJH S2-b Task 2 评审修复轮 1（I2）：onFrame() 改记 foundation::nowUs()，需要这个头
#include "CrashGuard.h"
#include "FrameBuilder.h"
#include "LatencyProbe.h"   // 20261014 ZJH Q12a-T1：onFrame 里打「帧到主机」的点
#include "Logger.h"
#include "Watchdog.h"
#include <QByteArray>
#include <QMetaType>
#include <QThread>    // 20261014 ZJH Q12a 评审 A-m11：等在途敲门时让出 CPU
#include <QVariant>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {
namespace {

// 20260904 ZJH 错误/特征值缓冲统一 256 字节：插件那侧的错误串与特征值都是短文本（型号名、On/Off、数字），
// 256 字节留了充足余量；真超了 quartzCamCopyStr 会截断而不是越界，不是安全问题，只是消息不完整
constexpr int kStrBufBytes = 256;

// 20260904 ZJH 采集线程 WorkerHost 的看门狗心跳周期，固定 2000ms（S2-a 预检裁定，与 SimCamera 的 WorkerHost
// 心跳同量级）：AcquisitionWorker 的 1ms 定时器每次 timeout 都 beat 一次，2000ms 给了充分余量，不会在正常
// 排空节奏里被巡检线程误判 Warn
constexpr int kAcqHeartbeatMs = 2000;

// 20260904 ZJH SPSC 容量下限 16、且至少是池块数的两倍（预检裁定）：块数很小（比如 2）时，两倍容量太窄，
// 队列还没真正体现出「缓冲」的意义就已经因为容量太小而丢，16 是给小池子留的地板
size_t spscCapacityFor(int nPoolBlocks) {
    const size_t nWant = static_cast<size_t>(nPoolBlocks > 0 ? nPoolBlocks : 0) * 2;  // 20261031 ZJH 池块数的两倍（块数非正按 0 算）
    return std::max<size_t>(16, nWant);   // 20260904 ZJH 显式指定模板参数 size_t：字面量 16 是 int，直接三目会撞 MSVC 有符号/无符号比较警告（CLAUDE.md 已记的坑）
}

// 20260929 ZJH M9 C3：插件报的格式码 → 宿主格式；不认识的一律 Unknown（建帧时拒绝，不猜）
PixelFormat pixelFormatFromAbi(unsigned int nCode) {
    switch (nCode) {  // 20261031 ZJH 按 ABI 格式码逐个对应
    case QUARTZ_PIX_MONO8:       return PixelFormat::Mono8;  // 20261031 ZJH 8 位单通道
    case QUARTZ_PIX_MONO16:      return PixelFormat::Mono16;  // 20261031 ZJH 16 位单通道
    case QUARTZ_PIX_RGB8_PLANAR: return PixelFormat::Rgb8Planar;  // 20261031 ZJH 8 位 RGB 三平面
    default:                     return PixelFormat::Unknown;     // 20261031 ZJH 不认识的格式码
    }
}

// 20261014 ZJH Q12a 评审 A-m11 用例钩子（见 PluginCamera::setRingHookForTest）
std::function<void()>& ringHook() {
    static std::function<void()> s_fn;   // 20261014 ZJH 空 = 不调
    return s_fn;  // 20261031 ZJH 交出引用：设钩子与调钩子都经它
}

}  // namespace

// 20261031 ZJH 构造：记下函数表与规格、按池块数定 SPSC 容量，并建插件实例（池等 open 时再建）
PluginCamera::PluginCamera(const QuartzCameraVTable* pVt, const CameraSpec& spec)
    : m_pVt(pVt)
    , m_spec(spec)
    , m_spsc(spscCapacityFor(spec.nPoolBlocks))
    , m_strWatchdogName(QStringLiteral("cam:") + spec.strName)   // 20260904 ZJH 缓存看门狗名（Task 4 评审 M4）：构造时算一次，onFrame() 每帧直接用这个成员，不再每帧现拼 QString
    , m_strProbeKey(spec.strName)   // 20261014 ZJH Q12a 评审 A-m5 / B-m2：延迟探针的键缓存一份，onFrame 不碰 m_spec
{
    // 20260929 ZJH M9 C3：插件按哪一版头编译，看它上报的函数表大小（CameraAbi.h 的 QUARTZ_CAMERA_VTABLE_SIZE_V11）
    m_bV11 = m_pVt && m_pVt->nStructSize >= static_cast<unsigned int>(QUARTZ_CAMERA_VTABLE_SIZE_V11);
    // 20260904 ZJH 池不在这里建：块大小要等 open() 问过插件的 payloadSize() 才知道，构造这一刻问不出来
    if (!m_pVt || !m_pVt->create) {
        // 20260904 ZJH vtable 为空/不完整理论上不该发生（CameraPluginHost::vtableOf 找不到品牌会返回 nullptr，
        // 调用方本该先判空再构造）；这里兜底记日志而不是让后面每个函数都崩在解引用空指针上
        QZ_LOGE("Cam", QStringLiteral("%1 vtable 为空或不完整，无法创建插件相机实例").arg(m_spec.strName));
        return;   // m_h 留空，open() 会因为 m_h == nullptr 直接失败，不会带着半条命往下走
    }
    m_h = m_pVt->create();  // 20261031 ZJH 建插件实例，失败得空
    // 20260904 ZJH create() 返回空（假插件的 bad_alloc 分支）：只记日志，不抛异常——C-ABI 边界两侧可能是不同
    // 编译器/运行时，异常穿透过去是未定义行为。真正的失败信号留给 open()：m_h 为空时 open() 直接返回 false
    if (!m_h) QZ_LOGE(logTag(), QStringLiteral("插件实例创建失败（create() 返回空）"));
}

// 20261031 ZJH 析构：先关相机，再销毁插件实例
PluginCamera::~PluginCamera() {
    close();   // 20260904 ZJH close() 本身是幂等的（见其注释），未曾成功 open() 过的实例调它也安全
    if (m_h && m_pVt && m_pVt->destroy) m_pVt->destroy(m_h);  // 20261031 ZJH 有实例才销毁
    m_h = nullptr;  // 20261031 ZJH 句柄作废
}

// 20261031 ZJH 插件自报的品牌名
QString PluginCamera::brand() const {
    return (m_pVt && m_pVt->brand) ? QString::fromUtf8(m_pVt->brand()) : QString();  // 20261031 ZJH 函数表不全时为空串
}

// 20261031 ZJH 经插件枚举这一品牌当前能看到的相机
QVector<CameraInfo> PluginCamera::enumerate() {
    QVector<CameraInfo> vecOut;  // 20261031 ZJH 枚举结果
    if (!m_pVt || !m_pVt->enumerate) return vecOut;  // 20261031 ZJH 函数表不全：交空表
    QByteArray buf(256, '\0');   // 20260904 ZJH 先给一个多数场景够用的缓冲，不够插件会用负返回值告诉我们确切需要多少
    int nRet = m_pVt->enumerate(buf.data(), static_cast<int>(buf.size()));  // 20261031 ZJH 台数，负数表示缓冲不够
    if (nRet < 0) {              // 20261031 ZJH 缓冲不够
        // 20260904 ZJH 缓冲不足：按契约返回值是所需字节数的相反数，取绝对值重新分配后只多问这一次——
        // 插件不会无休止地把需求越报越大，一次重试足够（CameraAbi.h 注释原文）
        buf.resize(-nRet);
        nRet = m_pVt->enumerate(buf.data(), static_cast<int>(buf.size()));  // 20261031 ZJH 按所需大小再问一次
    }
    if (nRet <= 0) return vecOut;   // 20260904 ZJH 0 台不算错（resolution 明确）；重试后仍是负数说明插件违反契约，只能放弃不再重试
    const QString strAll = QString::fromUtf8(buf.constData());            // 20261031 ZJH 插件写进缓冲的 UTF-8 文本
    const QStringList lstLines = strAll.split(QLatin1Char('\n'), Qt::SkipEmptyParts);  // 20261031 ZJH 一行一台相机
    for (const QString& strLine : lstLines) {  // 20261031 ZJH 逐行解析
        const QStringList lstFields = strLine.split(QLatin1Char('\t'));   // 20260904 ZJH 每行「序列号\t型号\t品牌」（CameraAbi.h 注释）
        CameraInfo info;                       // 20261031 ZJH 这一台的信息
        if (lstFields.size() > 0) info.strSerial = lstFields[0];          // 20261031 ZJH 第 1 列：序列号
        if (lstFields.size() > 1) info.strModel  = lstFields[1];          // 20261031 ZJH 第 2 列：型号
        if (lstFields.size() > 2) info.strBrand  = lstFields[2];          // 20261031 ZJH 第 3 列：品牌
        vecOut.push_back(info);  // 20261031 ZJH 收进结果
    }
    return vecOut;               // 20261031 ZJH 交出枚举结果
}

// 20261031 ZJH 打开相机：登记宿主回调、打开插件、下发参数、建池，任何一步失败都不留半开状态
bool PluginCamera::open(const QString& strSerial, QString* pErr) {
    // 20261031 ZJH 没有函数表：直接失败
    if (!m_pVt) { if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "vtable 为空"); return false; }
    if (!m_h)   { if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "插件实例创建失败"); return false; }   // 20260904 ZJH 构造时 create() 就失败了，见构造函数注释
    if (m_bOpen.load()) return true;   // 20260904 ZJH 幂等：已经打开直接成功，与 SimCamera::open() 同款约定

    // ① 填 m_hostApi：pUser 指向 this，四个函数指针指向本类的静态转发函数。插件会在 open() 内部把这份结构体
    // 整个拷走（假插件 fakeOpen 里 `p->api = *pApi`），所以填在调 pVt->open 之前
    m_hostApi.pUser        = this;
    m_hostApi.acquireBlock = &PluginCamera::sAcquireBlock;  // 20261031 ZJH 借块
    m_hostApi.releaseBlock = &PluginCamera::sReleaseBlock;  // 20261031 ZJH 还块
    m_hostApi.onFrame      = &PluginCamera::sOnFrame;       // 20261031 ZJH 交帧
    m_hostApi.log          = &PluginCamera::sLog;           // 20261031 ZJH 插件日志

    // ② pVt->open：失败原样把 pErr 交出去，不建池——用例第五条（打开失败）盯的就是这里：不能留半开状态
    char szErr[kStrBufBytes] = {};
    const QByteArray baSerial = strSerial.toUtf8();  // 20261031 ZJH 序列号转 UTF-8 交给插件
    const int nRc = m_pVt->open(m_h, baSerial.constData(), &m_hostApi, szErr, kStrBufBytes);  // 20261031 ZJH 打开插件，0 = 成功
    if (nRc != 0) {     // 20261031 ZJH 打开失败
        if (pErr) *pErr = QString::fromUtf8(szErr);  // 20261031 ZJH 原样交出插件给的原因
        return false;   // 20260904 ZJH m_bOpen 仍是 false、m_pPool 仍是空指针，调用方看不出任何「已经打开了一半」的痕迹
    }

    // ③ 先按 spec.mapFeatures 逐条下发，必须排在④问 payloadSize/建池之前：features 里可能带 Width/Height/
    // PixelFormat，这些一改，插件的 PayloadSize 就跟着变。先建池、后改分辨率的话，池块按旧尺寸建好，
    // 之后每一帧都会在 onFrame 里撞「块不够大」而被丢（FrameBuilder 那道二次拦截），现象是「相机在跑但一帧
    // 都上不了屏」——没有报错、没有崩溃，只是屏幕一直黑，非常难反查，所以顺序在这里是硬约束不是随意安排。
    // 单条特征下发失败只记 Warn：现场少一个可选节点（比如某型号没有 GainAuto 节点）不该让整台相机开不了
    // 20260905 ZJH 终审修复波（M7）：跳过 TriggerMode/TriggerSource/TriggerActivation 三个键——它们由装配层
    // 在 startGrab 之前按消费这台相机的工位触发模式统一下发（SolutionAssembler::startAll() 的
    // triggerFeatureSequence，顺序保证先 TriggerMode=On 再 TriggerActivation，见其调用点注释）。这里若也
    // 下发一遍，用户在方案 features 里手写的 TriggerActivation 就可能在 open() 这一刻、早于 TriggerMode=On
    // 被下发，撞真机实测的 0x80000106（TriggerMode=Off 时 TriggerActivation 不可访问，S2 设计 §6）。用户若
    // 在 features 里预置了触发相关值，这里的跳过让它们静默失效——由 startAll() 那条统一序列覆盖，避免两处
    // 各发一遍、顺序还可能对不上
    // 20260929 ZJH M9 C4（裁定 M9-g）：按固定顺序下发（像素格式 → 偏移归零 → 宽高 → 偏移 → 其余字母序，见 CameraSpec::orderedFeatures）。
    // 原来是 QMap 字母序：先写 OffsetX 再写 Width，「小宽度 + 大偏移」这种合法配置在先写偏移那一步就被相机拒掉——只记一条 Warn，画面位置静默不对
    for (const QPair<QString, QString>& kv : m_spec.orderedFeatures()) {
        // 20261031 ZJH 四个触发参数（模式、源、边沿、延时）
        if (kv.first == QStringLiteral("TriggerMode") || kv.first == QStringLiteral("TriggerSource") ||
            kv.first == QStringLiteral("TriggerActivation") || kv.first == QStringLiteral("TriggerDelay")) {   // 20260929 ZJH M9 C4：延时也归工位触发配置
            // 20261031 ZJH 记信息日志：这个参数留给装配层下发
            QZ_LOGI(logTag(), QStringLiteral("跳过 open() 时下发 %1（由装配层按工位触发模式在 startGrab 前统一下发）").arg(kv.first));
            continue;
        }
        QString strFeatErr;  // 20261031 ZJH 下发失败的原因
        if (!applyFeatureString(kv.first, kv.second, &strFeatErr))  // 20261031 ZJH 单条下发失败只记警告，不拦打开
            QZ_LOGW(logTag(), QStringLiteral("打开时下发特征 %1=%2 失败：%3").arg(kv.first, kv.second, strFeatErr));
    }

    // ④ 再问 payloadSize，并与「插件当前实际 Width×Height」取大者：直接问插件（而不是读 CameraSpec.nWidth/
    // nHeight——那两个字段文档写明仅模拟相机用）才能拿到③下发之后插件真正生效的分辨率。Channels 恒为 1：
    // S2-a 只做 8 位单通道（FrameBuilder::buildFrame 现有限制），真彩色相机要到之后的切片才支持
    qint64 nWidthHint = 0, nHeightHint = 0;
    QVariant vTmp;  // 20261031 ZJH 接插件读回的值
    if (getFeature(QStringLiteral("Width"), &vTmp, nullptr))  nWidthHint  = vTmp.toLongLong();  // 20261031 ZJH 插件当前生效的宽
    if (getFeature(QStringLiteral("Height"), &vTmp, nullptr)) nHeightHint = vTmp.toLongLong();  // 20261031 ZJH 插件当前生效的高
    const qint64 nHintBytes   = nWidthHint * nHeightHint;                    // 20261031 ZJH 按单通道 8 位估的帧字节数
    const qint64 nFromPlugin  = m_pVt->payloadSize ? m_pVt->payloadSize(m_h) : -1;              // 20261031 ZJH 插件报的负载大小，没有这个函数按 -1
    const qint64 nNeedBytes   = std::max<qint64>(nFromPlugin, nHintBytes);   // 20260904 ZJH 取大者：防的是插件 payloadSize() 比它自己上报的 Width/Height 算出来的还小（对下游是同一类风险：块不够大）
    if (nNeedBytes <= 0) {                     // 20261031 ZJH 两路都问不出帧大小
        // 20261031 ZJH 说明两路各自问到的值
        if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "无法确定帧大小：payloadSize=%1，Width×Height=%2").arg(nFromPlugin).arg(nHintBytes);
        if (m_pVt->close) m_pVt->close(m_h);   // 20260904 ZJH 插件那侧②已经成功 open，本函数接下来要返回 false——不回滚的话插件真身处于「已打开」而 m_bOpen 是假，isConnected() 直接问插件会照实答「已连接」，两边真相对不上；重试 open() 时还会对着已开的句柄再 open 一次（真 SDK 上未定义行为）
        return false;  // 20261031 ZJH 打开失败（插件已回滚）
    }

    // ⑤ 建池：只在第一次成功 open() 时创建并 init；后续 close()→open() 复用同一个池对象（池只能 init 一次，
    // ByteBlockPool::init 自己也会拒绝二次调用）。新 payload 比已有块大就直接拒绝——旧块继续装新尺寸的像素
    // 是堆缓冲区越界写（UB 而非异常），S1-a 终审 C2 已经在 SimCamera 的回放场景踩过同一个坑，这里是它在
    // 插件相机这边的对应版本：正确做法是换分辨率就重建 PluginCamera 对象，不是 close()/setFeature()/open()
    const size_t nNeedSz = static_cast<size_t>(nNeedBytes);
    if (!m_pPool) {  // 20261031 ZJH 第一次成功打开：建池
        auto pNewPool = std::make_shared<foundation::ByteBlockPool>();  // 20261031 ZJH 新池先放在局部
        if (!pNewPool->init(nNeedSz, m_spec.nPoolBlocks, pErr)) {       // 20261031 ZJH 按帧大小与块数分配，失败原因写进 pErr
            if (m_pVt->close) m_pVt->close(m_h);   // 20260904 ZJH 回滚插件的打开状态，理由同④的失败分支：不回滚就是插件已开、我们报未开的两个真相
            return false;   // 20260904 ZJH 局部对象，init 失败随 return 自动释放，不留半成品
        }
        m_pPool = std::move(pNewPool);     // 20261031 ZJH 建成才交给成员
        BlockPoolRegistry::add(m_pPool);   // 20260904 ZJH 登记进注册表，HALCON 的 ClearProc 之后才能反查回收（FrameBuilder.h 类注释）
    } else {  // 20261031 ZJH 已有池：核块够不够大
        const foundation::BlockPoolStats st = m_pPool->stats();  // 20261031 ZJH 池的现状（含块大小）
        if (st.nBlockBytes < nNeedSz) {            // 20261031 ZJH 块装不下新的帧大小
            // 20261031 ZJH 说明块大小与需要的大小
            if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "池块 %1 字节装不下新的 %2 字节：池只能 init 一次，换分辨率请重建相机对象")
                                  .arg(static_cast<qulonglong>(st.nBlockBytes)).arg(static_cast<qulonglong>(nNeedSz));
            if (m_pVt->close) m_pVt->close(m_h);   // 20260904 ZJH 回滚插件的打开状态，理由同④的失败分支
            return false;  // 20261031 ZJH 打开失败（插件已回滚）
        }
    }

    m_bOpen.store(true);  // 20261031 ZJH 标记已打开
    return true;          // 20261031 ZJH 打开成功
}

// 20261031 ZJH 关闭相机：停取流、关插件，再兜底归还块、注销看门狗（可重复调）
void PluginCamera::close() {
    // 20260904 ZJH stopGrab 内部有幂等 guard（m_bGrabbing.exchange(false)），未取流时什么也不做；已取流时
    // stopGrab 会自己把厂商线程/采集线程都停掉、排空 SPSC、复位闩锁并注销看门狗（Task 5 起，见 stopGrab
    // 实现注释①-④）——下面的排空与注销因此在正常路径下总是扑空，是兜底而不是主力
    stopGrab();
    // 20260904 ZJH 无条件调用 pVt->close：即便 open() 从未成功过也调（假插件的 fakeClose 对未打开的句柄同样安全，
    // 这是 C-ABI 对 close() 的隐含契约——它不像 open() 那样有失败返回码，插件必须让它能接受任意由 create()
    // 产生的句柄）。这样不必在这里再判断「open 是否真正成功过」，逻辑更简单也更不容易在某条分支上漏调
    if (m_h && m_pVt && m_pVt->close) m_pVt->close(m_h);
    m_bOpen.store(false);  // 20261031 ZJH 标记已关闭

    // 20260904 ZJH 兜底：正常路径下 stopGrab() 已经排空过一次，这里应该扑空；留着是防御性的最后一道——
    // 不归还就是池泄漏，close() 之后这些块再也没有别的路径能把它们要回来，下次 open()（复用同一个池）
    // 会因为可用块变少而更快饿死，长期看等于每 close 一次池就小一圈
    drainSpscToPool();

    // 20260904 ZJH 兜底：正常路径下 stopGrab() 已经把闩锁复位、注销过一次看门狗，这里应该扑空；
    // 留着是为了覆盖「从未 startGrab 过就直接 close」之外的任何遗漏路径，成本几乎为零
    // 20260905 ZJH 终审修复波（I2）：两个闩锁同 stopGrab()④同样的复位方式，理由见那里的注释
    m_bCbGuardInstalled.store(false);
    // 20260905 ZJH 复审 Important 1：无条件注销，不再按标志决定。onFrame 是「先置标志、后 registerWorker」，
    // 控制线程若恰在这两步之间切了 TriggerMode 并把标志 exchange 走，就留下「表里有、标志为假」的僵尸登记，
    // 只按标志清理永远清不掉它，巡检线程会对着一个永不 beat 的名字升到 Alarm。unregisterWorker 对不存在的名字
    // 是空操作（Watchdog.cpp 的 erase），无条件调的代价可忽略
    m_bCbWatchdogRegistered.store(false);
    foundation::Watchdog::instance().unregisterWorker(watchdogName());  // 20261031 ZJH 注销看门狗登记（没登记过也无妨）
}

// 20261031 ZJH 把 SPSC 里剩下的帧全部弹出，块还回池
void PluginCamera::drainSpscToPool() {
    // 20260904 ZJH Task 5 评审 I3：三处共用（stopGrab 正常路径、startGrab 失败回滚、close() 兜底）。
    // 调用方要保证此时不再有别的线程在往 SPSC push（生产者已停）或 pop（消费者已停/不存在），
    // 否则这里的 m_spsc.pop() 就是又一个消费者，撞坏单消费者契约——三处调用点都已经满足这个前提
    RawFrame raw;
    while (m_spsc.pop(raw)) {  // 20261031 ZJH 弹到空为止
        if (raw.pBlock && m_pPool) m_pPool->release(raw.pBlock);  // 20261031 ZJH 有块就还回池
    }
}

// 20261031 ZJH 把一个参数的文本值下发给插件，TriggerMode 还要同步本地状态
bool PluginCamera::applyFeatureString(const QString& strName, const QString& strValue, QString* pErr) {
    // 20261031 ZJH 插件实例或函数表不全：直接失败
    if (!m_h || !m_pVt || !m_pVt->setFeature) { if (pErr) *pErr = QStringLiteral("camera not created"); return false; }
    char szErr[kStrBufBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    const QByteArray baName  = strName.toUtf8();  // 20261031 ZJH 参数名转 UTF-8
    const QByteArray baValue = strValue.toUtf8();  // 20261031 ZJH 参数值转 UTF-8
    // 20261031 ZJH 下发给插件，0 = 成功
    const int nRc = m_pVt->setFeature(m_h, baName.constData(), baValue.constData(), szErr, kStrBufBytes);
    if (nRc != 0) { if (pErr) *pErr = QString::fromUtf8(szErr); return false; }  // 20261031 ZJH 插件拒绝：原样交出原因
    // 20260904 ZJH TriggerMode 的值同步进 m_bTriggerMode：当前 softTrigger() 不消费它（未取流直接返回假，
    // 已取流就直接问插件，见该函数注释），留给以后需要「不问插件就知道当前触发模式」的调用方（比如 Task 6
    // 的装配层要按触发模式决定要不要接 PLC 信号）
    if (strName == QStringLiteral("TriggerMode")) {
        m_bTriggerMode.store(strValue == QStringLiteral("On"));  // 20261031 ZJH 值为 On 即触发模式
        // 20260905 ZJH 终审修复波（I2）：触发模式一旦改变，看门狗登记状态必须失效重算——旧登记是按旧模式
        // 做的判断（只有连续模式才登记），模式切换后如果不清掉，onFrame() 里"已登记就只 beat"的分支会继续
        // 用旧登记、不会重新走一遍"现在该不该登记"的判断。清掉之后下一帧到达 onFrame() 时会按新的
        // m_bTriggerMode 重新决定要不要登记（S2 设计 §5.4）
        if (m_bCbWatchdogRegistered.exchange(false)) {
            foundation::Watchdog::instance().unregisterWorker(m_strWatchdogName);  // 20261031 ZJH 之前登记过就先注销
        }
    }
    return true;  // 20261031 ZJH 下发成功
}

// 20261031 ZJH 写一个参数：值转成文本后下发给插件
bool PluginCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    // 20260904 ZJH QVariant → 字符串：double 用 'g'/15 位有效数字（避免 "8000.000000" 或指数写法 "8e+03"——
    // 部分厂商 SDK 的字符串接口用 atof/atoi 解析，指数写法会被拒，与 CameraSpec.cpp::featureValueToString
    // 同款处理），bool 转字面量 "true"/"false"，其余（QString/整数……）直接 toString()
    QString strValue;
    if (v.typeId() == QMetaType::Double)    strValue = QString::number(v.toDouble(), 'g', 15);  // 20261031 ZJH 浮点：最多 15 位有效数字
    else if (v.typeId() == QMetaType::Bool) strValue = v.toBool() ? QStringLiteral("true") : QStringLiteral("false");  // 20261031 ZJH 布尔：转成 true / false 字面量
    else                                     strValue = v.toString();  // 20261031 ZJH 其余类型（字符串、整数等）直接转文本
    return applyFeatureString(strName, strValue, pErr);                // 20261031 ZJH 走同一条下发路径
}

// 20261031 ZJH 读一个参数：插件以文本交回
bool PluginCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    // 20261031 ZJH 插件实例或函数表不全：直接失败
    if (!m_h || !m_pVt || !m_pVt->getFeature) { if (pErr) *pErr = QStringLiteral("camera not created"); return false; }
    char szOut[kStrBufBytes] = {};  // 20261031 ZJH 接插件写回的值
    const QByteArray baName = strName.toUtf8();   // 20261031 ZJH 参数名转 UTF-8
    const int nRc = m_pVt->getFeature(m_h, baName.constData(), szOut, kStrBufBytes);  // 20261031 ZJH 问插件，0 = 成功
    // 20261031 ZJH 读不到：按没有这个参数报
    if (nRc != 0) { if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName); return false; }
    if (pOut) *pOut = QString::fromUtf8(szOut);   // 20260904 ZJH 统一按字符串交回，与 CameraAbi.h 的字符串边界一致；调用方要数值自己 toDouble()/toInt()
    return true;  // 20261031 ZJH 读到了
}

// 20261031 ZJH 开始取流：handler 非空先起采集线程并登记门铃，最后才让插件开流
bool PluginCamera::startGrab(FrameHandler handler, QString* pErr) {
    if (!m_bOpen.load()) { if (pErr) *pErr = QStringLiteral("camera not open"); return false; }  // 20261031 ZJH 没打开：不能取流
    // 20261031 ZJH 函数表不全：不能取流
    if (!m_pVt || !m_pVt->startGrab) { if (pErr) *pErr = QStringLiteral("vtable incomplete"); return false; }

    // 20260904 ZJH 防重入哨兵改用独立的 m_bStarting，不再拿 m_bGrabbing 本身做 CAS（Task 5 评审 I2）：
    // 如果还用 m_bGrabbing 做这个 CAS，就必须在函数一进来就把它置真——但 m_bGrabbing 是 softTrigger() 用来
    // 判断「现在允许触发」的唯一依据，vtable->startGrab 还没真正调用/成功之前就置真，会让契约允许的单一
    // 工位线程在这个窗口里对着还没真正开始采集的插件句柄调 softTrigger；如果插件是「调用线程同步产帧」型
    // （CameraAbi.h::QuartzCameraHostApi 注释那条道理），就会在 vtable->startGrab 完成之前形成第二个并发
    // 生产者，撞坏 SPSC 单生产者假设。改法：m_bGrabbing 只在 vtable->startGrab 真正返回 0 之后才置真
    // （见下面③之后），m_bStarting 只是「正在执行 startGrab 这个函数」的窗口标记，任何 return 路径都要清掉
    bool bStartingExpected = false;
    if (!m_bStarting.compare_exchange_strong(bStartingExpected, true)) {  // 20261031 ZJH 已有另一个 startGrab 正在执行
        if (pErr) *pErr = QStringLiteral("already grabbing");             // 20261031 ZJH 说明原因
        return false;  // 20261031 ZJH 拒绝这次调用
    }
    if (m_bGrabbing.load()) {  // 20261031 ZJH 已经在取流
        // 20260904 ZJH 已经有一个会话在跑：m_bStarting 只挡「同时有两个 startGrab 在执行」，挡不住「已经在
        // 采集中又调了一次 startGrab」（那次调用的 m_bStarting 早在上一次成功返回时就清掉了）。不补这一条，
        // 后面会重新构造一个 AcquisitionWorker 并把 m_pHost 覆盖掉——旧 host 只在赋值那一刻被析构顺带
        // stop()，赋值之前有一小段两条采集线程都活着、同时 popRaw 同一条 SPSC 的窗口，等于又变回双消费者
        m_bStarting.store(false);   // 拒绝前把哨兵还回去，不然下一次合法调用会被这次误判卡死
        if (pErr) *pErr = QStringLiteral("already grabbing");  // 20261031 ZJH 说明原因
        return false;               // 20261031 ZJH 拒绝这次调用
    }

    // 20260904 ZJH ①handler 直接转交给 AcquisitionWorker 的构造函数（Task 5 评审 M6：删掉了原来顺手拷一份
    // 进 m_handler 成员的写法——那份拷贝只存不读，是跨线程捕获状态的一次无谓复制）
    // ②只有 handler 非空才起 AcquisitionWorker：handler 为空时帧留在 SPSC 里等调用方直接 popRaw——
    // TestPluginCamera.cpp 里 startGrab(nullptr) 后直接 popRaw 的既有用例、以及 TestAcquisitionWorker.cpp
    // 「关闭时 SPSC 残留块全部归还」都靠这条分支继续成立。若空 handler 也起线程去排空，就会跟这些用例的
    // popRaw 抢同一条 SPSC，变成双消费者
    std::unique_ptr<foundation::WorkerHost> pHost;
    AcquisitionWorker* pAcq = nullptr;   // 20261013 ZJH Q10a-T5b 门铃（对象归 pHost）
    if (handler) {                       // 20261031 ZJH 有帧处理器：起采集线程
        // 20261031 ZJH 建采集线程的工作对象，线程名为相机名加 -acq，处理器整份转交给它
        auto pWorker = std::make_unique<AcquisitionWorker>(this, m_spec.strName + QStringLiteral("-acq"), std::move(handler));
        // 20261014 ZJH Q12a-T3 C4：门铃事件建不出来（系统句柄耗尽之类）就不起采集线程——没有门铃的线程只能靠一片 50 ms 兜底取帧，宁可当场报错
        if (!pWorker->doorbellOk()) {
            // 20261014 ZJH Q12a 评审 B-m8：界面上不说内部用语「门铃」——说系统资源不足
            if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "相机 %1 没有开始取流：系统资源不足（建不出采集线程要用的事件对象）").arg(m_spec.strName);
            m_bStarting.store(false);   // 20261014 ZJH 哨兵还回去（同下面 start 失败那一支）
            return false;               // 20261031 ZJH 不起线程，取流失败
        }
        pAcq = pWorker.get();   // 20261013 ZJH 交给宿主之前记下（宿主活着它就活着）
        pHost = std::make_unique<foundation::WorkerHost>(std::move(pWorker), kAcqHeartbeatMs);  // 20261031 ZJH 宿主接管工作对象，心跳周期 2 s
        if (!pHost->start()) {  // 20261031 ZJH 起不来（理论上不可达）
            // 20260904 ZJH WorkerHost::start() 目前只在「已运行/已用过/没有 worker」三种情况下返回 false，
            // pHost 是刚构造的全新对象，理论上不可达；留作防御（Task 5 评审 M8：故意不删）。这里还没调
            // vtable->startGrab，SPSC 里不可能有本会话产生的帧，不需要排空
            if (pErr) *pErr = QStringLiteral("acquisition worker start failed");
            m_bStarting.store(false);  // 20261031 ZJH 哨兵还回去
            return false;              // 20261031 ZJH 取流失败
        }
    }
    { QMutexLocker locker(&m_mutex); m_pHost = std::move(pHost); }   // 20260904 ZJH handler 为空时 pHost 也是空，赋出去等于把 m_pHost 清空——与「没起线程」的状态一致
    m_pAcqWorker.store(pAcq);   // 20261013 ZJH Q10a-T5b 先登记门铃再开插件：第一帧就能敲门（20261014 ZJH Q12a 评审 A-m11：顺序一致，见 m_pAcqWorker 注释）

    // 20260904 ZJH ③最后才调 vtable->startGrab：顺序反了的话，厂商线程可能在 AcquisitionWorker 还没起来之前
    // 就已经开始往 SPSC 推第一批帧，没人排空、SPSC 很快满，白丢（brief 硬约束）
    // 20260929 ZJH M9 C4：看门狗周期在控制线程上算好存进原子量——采集回调不再读 m_spec（在线改参会在控制线程上写它，两边读写同一个 QMap 是数据竞争）
    m_nWatchdogPeriodMs.store(watchdogPeriodMs(), std::memory_order_relaxed);
    char szErr[kStrBufBytes] = {};  // 20261031 ZJH 接插件给的错误文本
    const int nRc = m_pVt->startGrab(m_h, szErr, kStrBufBytes);  // 20261031 ZJH 让插件开流，0 = 成功
    if (nRc != 0) {                 // 20261031 ZJH 插件开流失败：回滚
        if (pErr) *pErr = QString::fromUtf8(szErr);              // 20261031 ZJH 原样交出插件给的原因
        // 20261013 ZJH Q10a-T5b 插件已返回失败、不再回调：先摘门铃再停采集线程。
        // 20261014 ZJH Q12a 评审 A-m11：摘下来之后等在途的敲门走完（插件返回失败之前可能还在回调里）；再叫醒排空循环当场退出（Q12a-T3 C4，下面停宿主不等那一片 50 ms）
        if (AcquisitionWorker* pAcqQuit = unregisterDoorbell()) pAcqQuit->quitLoop();
        // 20260904 ZJH 插件没能真正开始采集：如果上面已经起了采集线程，必须把它停掉——否则它会对着一台
        // 「自称在采集但插件其实没在采集」的相机永远空转 popRaw。停完之后还要排空 SPSC（Task 5 评审 I3）：
        // 插件可能在真正返回失败码之前已经部分启动、吐出过一两帧（同步产帧型插件尤其可能）——那些帧要么
        // 已经被送进 AcquisitionWorker 交给了 handler（调用方要知道：startGrab 返回 false 不代表 handler
        // 一次没被调用过），要么还堆在 SPSC 里；不排空就会漏到下一次成功的 startGrab 会话里冒出来，
        // 跟 stopGrab() 第③步一个道理。m_bGrabbing 这里不需要回退——它本来就还没被置真（见上面①之前的注释）
        std::unique_ptr<foundation::WorkerHost> pFailedHost;
        { QMutexLocker locker(&m_mutex); pFailedHost = std::move(m_pHost); }  // 20261031 ZJH 锁内把宿主搬出，锁外再停
        if (pFailedHost) {  // 20261031 ZJH 起过采集线程才要停
            const foundation::StopResult result = pFailedHost->stop(3000);    // 20261031 ZJH 停采集线程，最多等 3 s
            if (result == foundation::StopResult::Terminated)                 // 20261031 ZJH 3 s 没停下、被强杀了
                QZ_LOGE(logTag(), QStringLiteral("启动失败回滚：采集线程 3 秒内未停止，已强制终止"));
        }
        drainSpscToPool();  // 20261031 ZJH 插件失败前可能已吐过帧：归还残留块
        m_bStarting.store(false);  // 20261031 ZJH 哨兵还回去
        return false;              // 20261031 ZJH 取流失败
    }
    m_bGrabbing.store(true);   // 20260904 ZJH 到这里 vtable->startGrab 才算真正成功：softTrigger() 从此刻起才会放行
    m_bStarting.store(false);  // 20261031 ZJH 函数执行完：清哨兵
    return true;               // 20261031 ZJH 取流已开始
}

// 20261031 ZJH 停止取流：先停插件产帧、摘门铃，再停采集线程、排空 SPSC、复位闩锁并注销看门狗
void PluginCamera::stopGrab() {
    if (!m_bGrabbing.exchange(false)) return;   // 20260904 ZJH 已经停了：避免对着没在采集的句柄重复调 vtable->stopGrab、重复 join 已经空的宿主

    // 20260904 ZJH ①断源：先停厂商侧产帧线程（假插件 fakeStopGrab 会 join 它自己的产帧线程），这一步返回后
    // 厂商再也不会调 onFrame，SPSC 再也不会有新的 push——下面才能安全地把它当成单生产者已经停止来处理
    if (m_pVt && m_pVt->stopGrab) m_pVt->stopGrab(m_h);
    // 20261013 ZJH Q10a-T5b 插件不再回调了：摘门铃（下面才停采集线程、释放它）。
    // 20261014 ZJH Q12a 评审 A-m11：同步产帧的插件可能还有一个回调在调用方线程上拿着门铃——摘下来之后等它敲完。
    // 20261014 ZJH Q12a-T3 C4：摘下来的那一份叫醒排空循环当场退出（宿主还没停，对象活着；下面停宿主不等那一片 50 ms）
    if (AcquisitionWorker* pAcqQuit = unregisterDoorbell()) pAcqQuit->quitLoop();

    // 20260904 ZJH ②停采集线程：锁内把 m_pHost 搬进局部量再放锁，锁外调 stop()——WorkerHost::stop() 要等
    // 工作线程处理完 onStopping/quit 两个排队事件、最长阻塞到超时，绝不能持锁等它（同 SimCamera::stopGrab
    // 纪律，也是 m_mutex 成员注释里写的那条底线）。handler 为空时 m_pHost 本来就是空，pHost 也是空，下面的
    // if (pHost) 直接跳过。AcquisitionWorker 内部现在会查 stopRequested() 及时退出排空循环（Task 5 评审 C1），
    // 正常情况下这里的 stop() 应该很快返回 Clean，不再依赖「队列刚好排空」这种运气
    std::unique_ptr<foundation::WorkerHost> pHost;
    { QMutexLocker locker(&m_mutex); pHost = std::move(m_pHost); }  // 20261031 ZJH 锁内把宿主搬出，锁外再停
    if (pHost) {  // 20261031 ZJH 起过采集线程才要停
        const foundation::StopResult result = pHost->stop(3000);    // 20261031 ZJH 停采集线程，最多等 3 s
        // 20260904 ZJH Terminated：3 秒没停下、线程被强杀（S2-a 预检裁定）。worker 对象本身被 WorkerHost 弃置
        // 不释放，但线程既然已经不再运行，就不会再有第二个消费者跟下面的排空抢 SPSC，照常继续收尾
        if (result == foundation::StopResult::Terminated)
            QZ_LOGE(logTag(), QStringLiteral("采集线程 3 秒内未停止，已强制终止"));
    }

    // 20260904 ZJH ③排空 SPSC 归还残留块（Task 4 评审 M5）：必须在上面两条线程都已经不再运行之后才做——
    // 采集线程还活着时控制线程在这里 pop 就是第二个消费者（Task 4 评审 M1）。上一采集会话的残帧不该在
    // 下一次 startGrab 之后才冒出来，所以每次 stopGrab 都清一遍，不留到 close() 才清（close() 里同样的
    // 调用因此在正常路径下总是扑空，只作兜底）
    drainSpscToPool();

    // 20260904 ZJH ④一次性闩锁在这里复位 + 看门狗注销（Task 4 评审 I1）：假插件每次 startGrab 都新建一条
    // std::thread，下一次取流时 onFrame 会在一条全新的厂商回调线程上跑。闩锁如果只在 close() 里复位，
    // 「startGrab→stopGrab→startGrab」不经 close 的场景下，第二次那条新线程会因为闩锁已经置位而永远等不到
    // CrashGuard::installForCurrentThread()——MSVC 的 set_terminate 按线程生效，这条线程上任何逃逸异常
    // 直接 __fastfail，连 minidump 都没有；而且停采之后 worker 本该注销，不注销的话看门狗还按旧心跳时间
    // 巡检一台已经不取流的相机，迟早误报 Warn→Alarm。close() 里同样的动作保留作幂等兜底
    // 20260905 ZJH 终审修复波（I2）：两个闩锁分别复位——m_bCbGuardInstalled 无条件 store(false)，让下一次
    // startGrab 的新回调线程能重新装 CrashGuard（复位时机与原 m_bCbThreadReady 一致，理由不变）。
    // 20260905 ZJH 复审 Important 1：看门狗也无条件注销——onFrame 先置标志后登记，setFeature 切模式若落在
    // 这两步之间会留下标志为假的僵尸登记，按标志决定要不要注销就清不掉；对未登记名字 unregister 是空操作
    m_bCbGuardInstalled.store(false);
    m_bCbWatchdogRegistered.store(false);  // 20261031 ZJH 看门狗登记标志复位
    foundation::Watchdog::instance().unregisterWorker(watchdogName());  // 20261031 ZJH 无条件注销看门狗登记
}

// 20261031 ZJH 软触发：只在取流期间转发给插件
bool PluginCamera::softTrigger() {
    // 20260904 ZJH 未取流直接返回假，不是错误（ICamera.h 线程契约原文）；已取流就直接问插件而不是自己拿
    // m_bTriggerMode 挡一道——插件自己知道当前是不是触发模式（假插件的 fakeSoftTrigger 在 TriggerMode=Off
    // 时也会返回 0），我们没必要在宿主这边重复一遍判断逻辑，多一处判断就多一处两边状态不同步的风险
    if (!m_bGrabbing.load()) return false;
    if (!m_pVt || !m_pVt->softTrigger) return false;  // 20261031 ZJH 插件不支持软触发
    return m_pVt->softTrigger(m_h) != 0;              // 20261031 ZJH 插件返回非 0 即成功
}

// 20261031 ZJH 交出块池（没成功打开过时为空）
std::shared_ptr<foundation::ByteBlockPool> PluginCamera::pool() const {
    return m_pPool;   // 20260904 ZJH 未 open 过时 m_pPool 天然是空 shared_ptr；open 成功后一旦创建就不再清空（close 不碰它），帧可能持池活得比相机久
}

// 20261031 ZJH 运行计数快照
PluginCameraStats PluginCamera::stats() const {
    PluginCameraStats st;  // 20261031 ZJH 快照
    st.nFrames      = m_nFrames.load(std::memory_order_relaxed);  // 20261031 ZJH 交出的帧数
    st.nLostPacket  = m_nLostPacket.load(std::memory_order_relaxed);  // 20261031 ZJH 累计丢包
    st.nPoolStarved = m_nPoolStarved.load(std::memory_order_relaxed);  // 20261031 ZJH 借不到块而丢的帧
    st.nSpscDropped = m_nSpscDropped.load(std::memory_order_relaxed);  // 20261031 ZJH SPSC 满而丢的帧
    st.nLastFrameUs = m_nLastFrameUs.load(std::memory_order_relaxed);  // 20261031 ZJH 最近一帧的主机时刻
    return st;   // 20260904 ZJH 五个原子量各自 load，不是同一瞬间的联合快照，但多线程读它绝不会崩或读到撕裂的数值
}

// 20260929 ZJH M9 C5：运行计数上提成接口——与 stats() 同一组原子量（任意线程可读，不碰插件句柄）
bool PluginCamera::runCounters(CameraRunCounters* pOut) const {
    if (!pOut) return false;  // 20261031 ZJH 没给输出位置
    const PluginCameraStats st = stats();  // 20261031 ZJH 先取一份快照
    pOut->nFrames      = st.nFrames;       // 20261031 ZJH 交出的帧数
    pOut->nLostPacket  = st.nLostPacket;   // 20261031 ZJH 累计丢包
    pOut->nPoolStarved = st.nPoolStarved;  // 20261031 ZJH 借不到块而丢的帧
    pOut->nSpscDropped = st.nSpscDropped;  // 20261031 ZJH SPSC 满而丢的帧
    pOut->nLastFrameUs = st.nLastFrameUs;  // 20261031 ZJH 最近一帧的主机时刻
    return true;  // 20261031 ZJH 插件相机提供运行计数
}

// 20261031 ZJH 连着没有：直接问插件
bool PluginCamera::isConnected() const {
    // 20260904 ZJH 直接转发：假插件的 bConnected 初值就是 false，open() 成功才置真，天然满足「未 open 返回假」，
    // 不需要在宿主这边再叠一层 m_bOpen 判断
    return (m_h && m_pVt && m_pVt->isConnected) ? (m_pVt->isConnected(m_h) != 0) : false;
}

// 20261031 ZJH 从 SPSC 弹一帧（单消费者，见头文件）
bool PluginCamera::popRaw(RawFrame* pOut) {
    return pOut && m_spsc.pop(*pOut);  // 20261031 ZJH 弹到返回真，队列空或没给输出位置返回假
}

void PluginCamera::setRingHookForTest(std::function<void()> fn) { ringHook() = std::move(fn); }   // 20261014 ZJH Q12a 评审 A-m11：只在没有插件回调时设 / 清

// 20261031 ZJH 摘门铃并等在途的敲门走完，交回摘下来的采集工作对象
AcquisitionWorker* PluginCamera::unregisterDoorbell() {
    AcquisitionWorker* pOld = m_pAcqWorker.exchange(nullptr);   // 20261014 ZJH 摘门铃（顺序一致：与 onFrame 先记在途、再读门铃两两交叉）
    // 20261014 ZJH 等在途的敲门走完：onFrame 若在摘之前读到了门铃，它的「在途」一定在摘之前就记上了（顺序一致的全序），这里看得见；
    // 敲门只是一次原子交换加一次 SetEvent，等的时间是微秒级
    while (m_nRingInFlight.load() != 0) QThread::yieldCurrentThread();
    return pOld;   // 20261014 ZJH 交回摘下来的（之后可以安全地叫醒并停采集线程）
}

// 20261031 ZJH 连续模式下看门狗登记用的周期（毫秒）
int PluginCamera::watchdogPeriodMs() const {
    // 20260905 ZJH 终审修复波（I2）：本函数现在只会在连续模式下被调用（onFrame 里触发模式不登记看门狗，
    // 见 onFrame() 实现），公式按 S2 设计 §5.4 定案：周期 = max(3 × 1000/fps, 3000) ms——3 帧宽裕度换算的
    // 毫秒数与 3000ms 地板取更宽的那个，宁宽勿窄，给巡检线程足够余量，不会在正常出帧节奏里被误判 Warn。
    // fps 来源顺序（§5.4）：spec.dExpectedFps → spec.mapFeatures["AcquisitionFrameRate"] → 兜底 5 fps
    // （§5.4 原文"三者都取不到时判据整体失效"是指 S2-b CameraSupervisor 的掉线判据，本函数只负责给出一个
    // Watchdog 登记周期，兜底 5fps 保证这里总能算出一个具体数字）。原先的 max(200, 3000/fps) 与 2000ms
    // 缺省档已废弃——旧公式在高帧率下算出的周期可能低到 200ms，连续模式偶尔一次调度抖动就会被误报。
    double dFps = m_spec.dExpectedFps;
    if (dFps <= 0.0) {  // 20261031 ZJH 方案没给期望帧率
        const auto it = m_spec.mapFeatures.constFind(QStringLiteral("AcquisitionFrameRate"));  // 20261031 ZJH 改看参数段里的采集帧率
        if (it != m_spec.mapFeatures.constEnd()) dFps = it.value().toDouble();                 // 20261031 ZJH 有就用它
    }
    if (dFps <= 0.0) dFps = 5.0;   // 兜底 5 fps
    const int nByFps = static_cast<int>(3.0 * 1000.0 / dFps);  // 20261031 ZJH 3 帧的毫秒数
    return std::max(nByFps, 3000);  // 20261031 ZJH 不低于 3 s
}

// 20261031 ZJH 静态转发：pUser 转回本对象后借块
unsigned char* PluginCamera::sAcquireBlock(void* pUser, unsigned long long* pnBytes) {
    return pUser ? static_cast<PluginCamera*>(pUser)->acquireBlock(pnBytes) : nullptr;  // 20261031 ZJH pUser 为空时借不到
}
// 20261031 ZJH 静态转发：还块
void PluginCamera::sReleaseBlock(void* pUser, unsigned char* pBlock) {
    if (pUser) static_cast<PluginCamera*>(pUser)->releaseBlock(pBlock);                 // 20261031 ZJH pUser 是 open 时登记的本对象
}
// 20261031 ZJH 静态转发：交帧
void PluginCamera::sOnFrame(void* pUser, const QuartzRawFrameC* pFrame) {
    if (pUser) static_cast<PluginCamera*>(pUser)->onFrame(pFrame);                      // 20261031 ZJH pUser 是 open 时登记的本对象
}
// 20261031 ZJH 静态转发：插件日志
void PluginCamera::sLog(void* pUser, int nLevel, const char* szMsg) {
    if (pUser) static_cast<PluginCamera*>(pUser)->log(nLevel, szMsg);                   // 20261031 ZJH pUser 是 open 时登记的本对象
}

// 20261031 ZJH 给插件借一块池内存，容量经 pnBytes 交回，池空返回空
unsigned char* PluginCamera::acquireBlock(unsigned long long* pnBytes) {
    // 20260904 ZJH 静态转发：m_pPool->acquire()，空则计 nPoolStarved 并返回空——插件收到空指针必须直接丢帧
    // 返回（CameraAbi.h 注释原文），绝不能自己 malloc 顶上，那会让「运行期零分配」失效也绕过这个计数
    foundation::ByteBlock* pBlock = m_pPool ? m_pPool->acquire() : nullptr;
    if (!pBlock) {  // 20261031 ZJH 池空（或还没建池）
        m_nPoolStarved.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 计一次借不到块
        if (pnBytes) *pnBytes = 0;  // 20261031 ZJH 容量报 0
        return nullptr;             // 20261031 ZJH 插件收到空就丢这一帧
    }
    if (pnBytes) *pnBytes = static_cast<unsigned long long>(pBlock->nBytes);  // 20261031 ZJH 交回块的真实容量，插件写不得超过它
    return pBlock->pData;           // 20261031 ZJH 交出块的像素首地址
}

// 20261031 ZJH 插件把没用上的块还回来
void PluginCamera::releaseBlock(unsigned char* pBlock) {
    // 20260904 ZJH 用 fromData 反查块描述符，不另建一张 pData→ByteBlock* 的表：池本身已经能做这个反查
    // （ByteBlockPool::fromData），多建一张表只是多一份要保持同步的状态
    if (!pBlock || !m_pPool) return;
    foundation::ByteBlock* pDesc = m_pPool->fromData(pBlock);  // 20261031 ZJH 由像素指针反查块描述符
    if (pDesc) m_pPool->release(pDesc);   // 20260904 ZJH 反查不到就静默忽略：插件不该传外来指针，但回调线程不是抛错的好地方
}

// 20261031 ZJH 插件交帧（厂商回调线程上）：装崩溃守卫、喂狗，组 RawFrame 推进 SPSC，再敲门叫醒采集线程
void PluginCamera::onFrame(const QuartzRawFrameC* pFrame) {
    // 20260905 ZJH 终审修复波（I2）：CrashGuard 与看门狗登记拆成两件独立的事。CrashGuard 只认"这是不是这条
    // 回调线程第一次进本函数"，与触发模式无关，任何一条厂商回调线程都要装——不装的话这条线程上任何逃逸异常
    // 直接 __fastfail 掉整个进程（std::set_terminate 在 MSVC 上按线程生效，CrashGuard.h 类注释、CLAUDE.md
    // 已记的坑）。compare_exchange_strong 保证只做一次，门闩本身几乎零开销
    bool bGuardExpected = false;
    if (m_bCbGuardInstalled.compare_exchange_strong(bGuardExpected, true)) {  // 20261031 ZJH 这条回调线程第一次进来
        foundation::CrashGuard::installForCurrentThread();                    // 20261031 ZJH 给当前线程装崩溃守卫
    }
    // 20260905 ZJH 看门狗登记只在连续模式下才做（S2 设计 §5.4 明文：硬触发与软触发下不能用无帧判掉线——
    // 产线两班之间没有工件就是没有帧，那不是故障；触发模式下登记了，巡检线程会在两次触发的正常间隔里把它
    // 误判成 Warn/Alarm）。触发模式下这整段 if 都不会进：既不 register 也不 beat——没登记过就没有"心跳"这
    // 回事，Watchdog::beat() 对未登记的名字本来就是空操作（Watchdog.h::beat 注释"未登记的忽略"），这里不调
    // 纯粹是省一次无意义的函数调用，不是为了避免出错
    if (!m_bTriggerMode.load()) {
        bool bWatchdogExpected = false;  // 20261031 ZJH 比较交换的期望值：还没登记
        if (m_bCbWatchdogRegistered.compare_exchange_strong(bWatchdogExpected, true)) {  // 20261031 ZJH 还没登记：登记一次
            foundation::Watchdog::instance().registerWorker(m_strWatchdogName, m_nWatchdogPeriodMs.load(std::memory_order_relaxed));   // 20260929 ZJH M9 C4：startGrab 时算好的
        } else {  // 20261031 ZJH 已登记：每帧喂一次狗
            // 20260904 ZJH 直接用缓存成员，不经 watchdogName()（Task 4 评审 M4）：这是每帧都会走到的分支，
            // SDK 回调线程要求微秒级返回，省下每帧一次 QString 拼接的堆分配
            foundation::Watchdog::instance().beat(m_strWatchdogName);
        }
    }

    if (!pFrame || !pFrame->pData) return;   // 20260904 ZJH 防御：插件不该传空，但回调线程里崩溃代价极高，宁可多判一次

    // 20260904 ZJH 反查块 → 组 RawFrame → 推 SPSC；这是本函数除门闩之外唯一该做的事，HImage 构造留给
    // 采集线程（AcquisitionWorker）里的 FrameHandler 去做（避开 HALCON 全局锁，S2 设计 §5.2）
    foundation::ByteBlock* pBlock = m_pPool ? m_pPool->fromData(pFrame->pData) : nullptr;
    if (!pBlock) {  // 20261031 ZJH 像素指针不属于本池
        log(3, "onFrame: pData 不属于本池，插件违反了 C-ABI 契约");   // 3 = Error，见 log() 的级别映射
        return;   // 20260904 ZJH 反查不到就没有块可归还，只能记日志
    }
    // 20260929 ZJH M9 C2（裁定 M9-a）：到达时刻取一次主机单调时钟——帧龄、队列过期、端到端时延、下面的掉线判据共用这一只钟。
    // 原先 raw.nTsUs 直接用插件交来的时间戳：海康是 nHostTimeStamp×1000（厂商纪元），与 nowUs() 纪元不同，
    // 队列算出的帧龄是 -10^15 量级（永不过期、统计全乱），长跑判据与时延都失准。插件那份原样留在 nDeviceTsUs
    const qint64 nHostUs = foundation::nowUs();
    RawFrame raw;  // 20261031 ZJH 要推进 SPSC 的一帧
    raw.pBlock      = pBlock;  // 20261031 ZJH 装像素的池块
    raw.nWidth      = pFrame->nWidth;  // 20261031 ZJH 图宽
    raw.nHeight     = pFrame->nHeight;  // 20261031 ZJH 图高
    raw.nChannels   = pFrame->nChannels;  // 20261031 ZJH 通道数
    raw.nFrameId    = pFrame->nFrameId;   // 20261031 ZJH 相机内递增的帧号
    raw.nTsUs       = nHostUs;          // 主机单调时钟（回调到达那一刻）
    raw.nDeviceTsUs = pFrame->nTsUs;    // 相机自己的时间戳，原值
    if (m_bV11) {                       // 20260929 ZJH M9 C3：1.1 插件的帧带像素格式；1.0 插件保持缺省 Mono8 / 8（它帧尾那两个位置是填充字节）
        raw.ePixel     = pixelFormatFromAbi(pFrame->nPixelFormat);  // 20261031 ZJH 格式码换成宿主格式
        raw.nValidBits = static_cast<int>(pFrame->nValidBits);      // 20261031 ZJH 有效位数
    }
    raw.nPartNo     = 0;   // 20260904 ZJH 真相机/插件相机没有「文件夹回放件号」的概念，恒为 0（RawFrame 定义处注释）
    if (!m_spsc.push(std::move(raw))) {  // 20261031 ZJH SPSC 满：这一帧丢掉
        // 20260904 ZJH push 失败（SPSC 满）必须把块归还，否则这个块永远漏在外面，池会被逐渐耗干直到 acquireBlock
        // 一直返回空——这条路径不做，上面「池被占满时计丢帧而不是崩」那条用例会在跑得更久之后开始误报池泄漏
        m_pPool->release(pBlock);
        m_nSpscDropped.fetch_add(1, std::memory_order_relaxed);  // 20261031 ZJH 计一次 SPSC 满丢帧
        return;  // 20261031 ZJH 丢帧不敲门
    }
    m_nFrames.fetch_add(1, std::memory_order_relaxed);           // 20261031 ZJH 交出的帧数加一
    m_nLostPacket.fetch_add(pFrame->nLostPacket, std::memory_order_relaxed);  // 20261031 ZJH 累加本帧丢包数
    // 20260905 ZJH S2-b Task 2 评审修复轮 1（I2）：这里原来存的是 pFrame->nTsUs（厂商时间戳，海康插件按
    // nHostTimeStamp×1000 换算，见 HikCamera.cpp），与 CameraSupervisor::checkOne() 拿来做差的 nNowUs
    // （foundation::nowUs()，std::chrono::steady_clock）不是同一个时钟纪元——两个纪元的差值可正可负，
    // 判据要么永远不触发（真断线判不出来），要么算出一个巨大的正差值把健康相机判成永远静默、卡进重连死循环。
    // 本字段的用途在 PluginCamera.h 的注释里写得很清楚：「最近一帧的主机时刻，S2-b 的掉线判据要用」——
    // 既然是给 S2-b 判据用的，就必须与判据自己取时刻的方式（foundation::nowUs()）同源，不能是厂商自己的计时。
    // 20260929 ZJH M9 C2：帧本身的 nTsUs 如今也是这只钟（上面的 nHostUs），厂商时间戳改走 RawFrame::nDeviceTsUs；这里与帧用同一个取值
    m_nLastFrameUs.store(nHostUs, std::memory_order_relaxed);
    // 20261014 ZJH Q12a-T1 延迟探针（设计 docs/superpowers/specs/2026-10-14-quartz-q12a-latency-design.md §1，裁定 Q12a-R1）：帧到主机那一刻——
    // 用帧时刻同一个数（基准的尾巴口径对得上）；推进 SPSC 成功之后才记（被丢的帧不算）。探针恒关时只是一次原子读
    // 20261014 ZJH Q12a 评审 A-m5 / B-m2：键用构造时缓存的相机名（回调线程不读 m_spec）
    foundation::LatencyProbe::markAt(m_strProbeKey, foundation::LatencyProbe::Stage::Arrived, nHostUs);
    // 20261013 ZJH Q10a-T5b 敲门：叫醒采集线程来排空（计数都记完再敲：处理器看到帧时统计已含这一帧）；没起采集线程 = 帧留给 popRaw 的调用方。
    // 20261014 ZJH Q12a 评审 A-m11：先记「在途」再读门铃、敲完再撤——停取流摘门铃后等在途归零，拿到的门铃对象在敲完之前一定活着（顺序一致，见 m_pAcqWorker 注释）
    m_nRingInFlight.fetch_add(1);
    if (AcquisitionWorker* pAcq = m_pAcqWorker.load()) {  // 20261031 ZJH 登记了门铃（起了采集线程）才敲
        if (ringHook()) ringHook()();   // 20261014 ZJH 用例在「拿着门铃、还没敲」这一刻插一脚（生产代码不设）
        pAcq->ring();                   // 20261031 ZJH 敲门：叫醒采集线程来排空
    }
    m_nRingInFlight.fetch_sub(1);       // 20261031 ZJH 撤掉在途计数，停取流那边才能放心停线程
}

// 20261031 ZJH 插件日志转进 Logger：按级别分发，告警与错误节流
void PluginCamera::log(int nLevel, const char* szMsg) {
    // 20260904 ZJH 按级别转 QZ_LOGD/I/W/E，标签用 "Cam:" + 名字；0 Debug 1 Info 2 Warn 3 Error（CameraAbi.h
    // 注释原文），未知级别按 Error 处理——宁可多报一级也不要让插件塞进来的告警被静默吞掉
    const QString strTag = logTag();
    const QString strText = QString::fromUtf8(szMsg ? szMsg : "");  // 20261031 ZJH 消息正文，空指针按空串
    // 20260905 ZJH S2-b 终审修复波（I4，设计 §8-3）：Warn/Error 两级加实例级节流（m_logThrottle，见 .h 类头注释），
    // Debug/Info 不节流——这两级正常量就不大，节流反而会在调试时抹掉时序细节。键取"标签+消息文本"：同一段
    // 文字反复报才算"同一件事"在压，不同文本各自独立计数、互不压制，nLevel 当 shouldLog 的"状态"参数传入——
    // 掉线期间 Warn/Error 交替出现时视为状态变化立即放行，不会被对方的窗口盖住。为真才真正记日志，末尾按
    // LogThrottle 语义追加期间被压的条数（0 条时不追加，不给一句正常日志硬凑一个"抑制 0 条"的空话）
    // 20260906 ZJH 修复轮 2（I2）：shouldLog() 这一步锁 m_logMutex——回调线程与控制线程（stopGrab 超时告警，
    // 见 .h m_logMutex 注释）都会调用本函数，QHash 内部操作不是线程安全的。临界区严格只圈住 shouldLog()
    // 这一次调用，QZ_LOGW/E 留在锁外调用，不把日志子系统的行为引入这把窄锁
    switch (nLevel) {
        case 0: QZ_LOGD(strTag, strText); break;  // 20261031 ZJH 0 = 调试
        case 1: QZ_LOGI(strTag, strText); break;  // 20261031 ZJH 1 = 信息
        case 2: {  // 20261031 ZJH 2 = 告警：节流后再记
            int nSuppressed = 0;                  // 20261031 ZJH 上次记过以来被压掉的条数
            bool bShouldLog = false;              // 20261031 ZJH 节流判定：这次记不记
            // 20261031 ZJH 只在判定这一步持锁，键为标签加正文
            { QMutexLocker lock(&m_logMutex); bShouldLog = m_logThrottle.shouldLog(strTag + strText, nLevel, foundation::nowUs(), &nSuppressed); }
            if (bShouldLog)                       // 20261031 ZJH 放行才记，带上被压的条数
                QZ_LOGW(strTag, nSuppressed > 0 ? strText + QStringLiteral("（期间抑制 %1 条）").arg(nSuppressed) : strText);
            break;
        }
        default: {  // 20261031 ZJH 3 及未知级别按错误记，同样节流
            int nSuppressed = 0;  // 20261031 ZJH 上次记过以来被压掉的条数
            bool bShouldLog = false;  // 20261031 ZJH 节流判定：这次记不记
            // 20261031 ZJH 只在判定这一步持锁，键为标签加正文
            { QMutexLocker lock(&m_logMutex); bShouldLog = m_logThrottle.shouldLog(strTag + strText, nLevel, foundation::nowUs(), &nSuppressed); }
            if (bShouldLog)           // 20261031 ZJH 放行才记，带上被压的条数
                QZ_LOGE(strTag, nSuppressed > 0 ? strText + QStringLiteral("（期间抑制 %1 条）").arg(nSuppressed) : strText);
            break;
        }
    }
}

}

namespace quartz::vision {
// 20260929 ZJH M9 C3：参数描述。插件写「键=值\n」多行文本（CameraAbi.h），这里解析成 FeatureInfo。
// 只在控制线程调（与 setFeature / getFeature 同一条线程契约）；缓冲不够时按插件报的字节数重试一次
bool PluginCamera::featureInfo(const QString& strName, FeatureInfo* pOut, QString* pErr) const {
    if (!m_bV11 || !m_pVt || !m_pVt->getFeatureInfo) {   // 1.0 插件：函数表里根本没有这个函数
        // 20261031 ZJH 说明原因
        if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "相机插件接口是 1.0，不提供参数描述");
        return false;  // 20261031 ZJH 不提供参数描述
    }
    if (!m_bOpen.load() || !m_h) {  // 20261031 ZJH 没打开：问不了
        if (pErr) *pErr = QCoreApplication::translate("PluginCamera", "相机未打开");  // 20261031 ZJH 说明原因
        return false;               // 20261031 ZJH 读描述失败
    }
    const QByteArray baName = strName.toUtf8();             // 20261031 ZJH 参数名转 UTF-8
    std::vector<char> vecBuf(1024, '\0');                   // 描述文本：几行键值，1 KB 通常够
    // 20261031 ZJH 问插件要描述文本，0 = 成功
    int nRc = m_pVt->getFeatureInfo(m_h, baName.constData(), vecBuf.data(), static_cast<int>(vecBuf.size()));
    if (nRc < 0) {                                          // 缓冲不足：插件报了要多少（取负），按它重试一次
        vecBuf.assign(static_cast<size_t>(-nRc) + 1, '\0');  // 20261031 ZJH 按插件报的大小重分配，多留一个结尾零
        // 20261031 ZJH 按新缓冲再问一次
        nRc = m_pVt->getFeatureInfo(m_h, baName.constData(), vecBuf.data(), static_cast<int>(vecBuf.size()));
    }
    if (nRc != 0) {  // 20261031 ZJH 仍然失败
        // 20261031 ZJH 返回 3 表示没有这个参数，其余按读失败报返回码
        if (pErr) *pErr = nRc == 3 ? QCoreApplication::translate("PluginCamera", "相机没有参数 %1").arg(strName)
                                   : QCoreApplication::translate("PluginCamera", "读参数 %1 的描述失败（返回码 %2）").arg(strName).arg(nRc);
        return false;  // 20261031 ZJH 读描述失败
    }
    FeatureInfo fi;    // 20261031 ZJH 解析结果
    bool bMin = false, bMax = false;                        // min / max 都给了才算有范围
    // 20261031 ZJH 描述文本按行拆开，一行一个键值
    const QStringList lstLines = QString::fromUtf8(vecBuf.data()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& strLine : lstLines) {                      // 20261031 ZJH 逐行解析
        const qsizetype nEq = strLine.indexOf(QLatin1Char('='));   // 20260930 ZJH 合 main：与 QString 下标同型
        if (nEq <= 0) continue;                             // 不是「键=值」：跳过，不当错
        const QString strKey = strLine.left(nEq);           // 20261031 ZJH 等号前是键
        const QString strVal = strLine.mid(nEq + 1);        // 20261031 ZJH 等号后是值
        if (strKey == QStringLiteral("type"))         fi.strType = strVal;  // 20261031 ZJH 参数类型
        else if (strKey == QStringLiteral("value"))   fi.strValue = strVal;  // 20261031 ZJH 当前值
        else if (strKey == QStringLiteral("min"))     { fi.dMin = strVal.toDouble(&bMin); }  // 20261031 ZJH 最小值，转换成功才算给了
        else if (strKey == QStringLiteral("max"))     { fi.dMax = strVal.toDouble(&bMax); }  // 20261031 ZJH 最大值，转换成功才算给了
        else if (strKey == QStringLiteral("inc"))     fi.dInc = strVal.toDouble();           // 20261031 ZJH 步长
        else if (strKey == QStringLiteral("access"))  fi.strAccess = strVal;                 // 20261031 ZJH 读写权限
        else if (strKey == QStringLiteral("entries")) fi.lstEntries = strVal.split(QLatin1Char(','), Qt::SkipEmptyParts);  // 20261031 ZJH 枚举项，逗号分隔
    }
    fi.bHasRange = bMin && bMax;  // 20261031 ZJH 最小、最大都给了才算有范围
    if (pOut) *pOut = fi;         // 20261031 ZJH 交出解析结果
    return true;                  // 20261031 ZJH 读到描述
}
}

namespace quartz::vision {
// 20260929 ZJH M9 C4（裁定 M9-f）：记进本相机的配置副本，close → open（断线重连）按它重放。只在控制线程调（装配层在相机控制锁内调）；
// m_spec 从此只在控制线程读写——采集回调要的看门狗周期已改成 startGrab 时算好存原子量
void PluginCamera::rememberFeature(const QString& strName, const QString& strValue) {
    m_spec.mapFeatures.insert(strName, strValue);  // 20261031 ZJH 同名覆盖：重连时按新值重放
}
}
