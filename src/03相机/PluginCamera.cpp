#include "PluginCamera.h"
#include "CrashGuard.h"
#include "FrameBuilder.h"
#include "Logger.h"
#include "Watchdog.h"
#include <QByteArray>
#include <QMetaType>
#include <QVariant>
#include <algorithm>

namespace quartz::vision {
namespace {

// 20260904 ZJH 错误/特征值缓冲统一 256 字节：插件那侧的错误串与特征值都是短文本（型号名、On/Off、数字），
// 256 字节留了充足余量；真超了 quartzCamCopyStr 会截断而不是越界，不是安全问题，只是消息不完整
constexpr int kStrBufBytes = 256;

// 20260904 ZJH SPSC 容量下限 16、且至少是池块数的两倍（预检裁定）：块数很小（比如 2）时，两倍容量太窄，
// 队列还没真正体现出「缓冲」的意义就已经因为容量太小而丢，16 是给小池子留的地板
size_t spscCapacityFor(int nPoolBlocks) {
    const size_t nWant = static_cast<size_t>(nPoolBlocks > 0 ? nPoolBlocks : 0) * 2;
    return std::max<size_t>(16, nWant);   // 20260904 ZJH 显式指定模板参数 size_t：字面量 16 是 int，直接三目会撞 MSVC 有符号/无符号比较警告（CLAUDE.md 已记的坑）
}

}  // namespace

PluginCamera::PluginCamera(const QuartzCameraVTable* pVt, const CameraSpec& spec)
    : m_pVt(pVt)
    , m_spec(spec)
    , m_spsc(spscCapacityFor(spec.nPoolBlocks))
{
    // 20260904 ZJH 池不在这里建：块大小要等 open() 问过插件的 payloadSize() 才知道，构造这一刻问不出来
    if (!m_pVt || !m_pVt->create) {
        // 20260904 ZJH vtable 为空/不完整理论上不该发生（CameraPluginHost::vtableOf 找不到品牌会返回 nullptr，
        // 调用方本该先判空再构造）；这里兜底记日志而不是让后面每个函数都崩在解引用空指针上
        QZ_LOGE("Cam", QStringLiteral("%1 vtable 为空或不完整，无法创建插件相机实例").arg(m_spec.strName));
        return;   // m_h 留空，open() 会因为 m_h == nullptr 直接失败，不会带着半条命往下走
    }
    m_h = m_pVt->create();
    // 20260904 ZJH create() 返回空（假插件的 bad_alloc 分支）：只记日志，不抛异常——C-ABI 边界两侧可能是不同
    // 编译器/运行时，异常穿透过去是未定义行为。真正的失败信号留给 open()：m_h 为空时 open() 直接返回 false
    if (!m_h) QZ_LOGE(logTag(), QStringLiteral("插件实例创建失败（create() 返回空）"));
}

PluginCamera::~PluginCamera() {
    close();   // 20260904 ZJH close() 本身是幂等的（见其注释），未曾成功 open() 过的实例调它也安全
    if (m_h && m_pVt && m_pVt->destroy) m_pVt->destroy(m_h);
    m_h = nullptr;
}

QString PluginCamera::brand() const {
    return (m_pVt && m_pVt->brand) ? QString::fromUtf8(m_pVt->brand()) : QString();
}

QVector<CameraInfo> PluginCamera::enumerate() {
    QVector<CameraInfo> vecOut;
    if (!m_pVt || !m_pVt->enumerate) return vecOut;
    QByteArray buf(256, '\0');   // 20260904 ZJH 先给一个多数场景够用的缓冲，不够插件会用负返回值告诉我们确切需要多少
    int nRet = m_pVt->enumerate(buf.data(), static_cast<int>(buf.size()));
    if (nRet < 0) {
        // 20260904 ZJH 缓冲不足：按契约返回值是所需字节数的相反数，取绝对值重新分配后只多问这一次——
        // 插件不会无休止地把需求越报越大，一次重试足够（CameraAbi.h 注释原文）
        buf.resize(-nRet);
        nRet = m_pVt->enumerate(buf.data(), static_cast<int>(buf.size()));
    }
    if (nRet <= 0) return vecOut;   // 20260904 ZJH 0 台不算错（resolution 明确）；重试后仍是负数说明插件违反契约，只能放弃不再重试
    const QString strAll = QString::fromUtf8(buf.constData());
    const QStringList lstLines = strAll.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& strLine : lstLines) {
        const QStringList lstFields = strLine.split(QLatin1Char('\t'));   // 20260904 ZJH 每行「序列号\t型号\t品牌」（CameraAbi.h 注释）
        CameraInfo info;
        if (lstFields.size() > 0) info.strSerial = lstFields[0];
        if (lstFields.size() > 1) info.strModel  = lstFields[1];
        if (lstFields.size() > 2) info.strBrand  = lstFields[2];
        vecOut.push_back(info);
    }
    return vecOut;
}

bool PluginCamera::open(const QString& strSerial, QString* pErr) {
    if (!m_pVt) { if (pErr) *pErr = QStringLiteral("vtable 为空"); return false; }
    if (!m_h)   { if (pErr) *pErr = QStringLiteral("插件实例创建失败"); return false; }   // 20260904 ZJH 构造时 create() 就失败了，见构造函数注释
    if (m_bOpen.load()) return true;   // 20260904 ZJH 幂等：已经打开直接成功，与 SimCamera::open() 同款约定

    // ① 填 m_hostApi：pUser 指向 this，四个函数指针指向本类的静态转发函数。插件会在 open() 内部把这份结构体
    // 整个拷走（假插件 fakeOpen 里 `p->api = *pApi`），所以填在调 pVt->open 之前
    m_hostApi.pUser        = this;
    m_hostApi.acquireBlock = &PluginCamera::sAcquireBlock;
    m_hostApi.releaseBlock = &PluginCamera::sReleaseBlock;
    m_hostApi.onFrame      = &PluginCamera::sOnFrame;
    m_hostApi.log          = &PluginCamera::sLog;

    // ② pVt->open：失败原样把 pErr 交出去，不建池——用例第五条（打开失败）盯的就是这里：不能留半开状态
    char szErr[kStrBufBytes] = {};
    const QByteArray baSerial = strSerial.toUtf8();
    const int nRc = m_pVt->open(m_h, baSerial.constData(), &m_hostApi, szErr, kStrBufBytes);
    if (nRc != 0) {
        if (pErr) *pErr = QString::fromUtf8(szErr);
        return false;   // 20260904 ZJH m_bOpen 仍是 false、m_pPool 仍是空指针，调用方看不出任何「已经打开了一半」的痕迹
    }

    // ③ 先按 spec.mapFeatures 逐条下发，必须排在④问 payloadSize/建池之前：features 里可能带 Width/Height/
    // PixelFormat，这些一改，插件的 PayloadSize 就跟着变。先建池、后改分辨率的话，池块按旧尺寸建好，
    // 之后每一帧都会在 onFrame 里撞「块不够大」而被丢（FrameBuilder 那道二次拦截），现象是「相机在跑但一帧
    // 都上不了屏」——没有报错、没有崩溃，只是屏幕一直黑，非常难反查，所以顺序在这里是硬约束不是随意安排。
    // 单条特征下发失败只记 Warn：现场少一个可选节点（比如某型号没有 GainAuto 节点）不该让整台相机开不了
    for (auto it = m_spec.mapFeatures.constBegin(); it != m_spec.mapFeatures.constEnd(); ++it) {
        QString strFeatErr;
        if (!applyFeatureString(it.key(), it.value(), &strFeatErr))
            QZ_LOGW(logTag(), QStringLiteral("打开时下发特征 %1=%2 失败：%3").arg(it.key(), it.value(), strFeatErr));
    }

    // ④ 再问 payloadSize，并与「插件当前实际 Width×Height」取大者：直接问插件（而不是读 CameraSpec.nWidth/
    // nHeight——那两个字段文档写明仅模拟相机用）才能拿到③下发之后插件真正生效的分辨率。Channels 恒为 1：
    // S2-a 只做 8 位单通道（FrameBuilder::buildFrame 现有限制），真彩色相机要到之后的切片才支持
    qint64 nWidthHint = 0, nHeightHint = 0;
    QVariant vTmp;
    if (getFeature(QStringLiteral("Width"), &vTmp, nullptr))  nWidthHint  = vTmp.toLongLong();
    if (getFeature(QStringLiteral("Height"), &vTmp, nullptr)) nHeightHint = vTmp.toLongLong();
    const qint64 nHintBytes   = nWidthHint * nHeightHint;
    const qint64 nFromPlugin  = m_pVt->payloadSize ? m_pVt->payloadSize(m_h) : -1;
    const qint64 nNeedBytes   = std::max<qint64>(nFromPlugin, nHintBytes);   // 20260904 ZJH 取大者：防的是插件 payloadSize() 比它自己上报的 Width/Height 算出来的还小（对下游是同一类风险：块不够大）
    if (nNeedBytes <= 0) {
        if (pErr) *pErr = QStringLiteral("无法确定帧大小：payloadSize=%1，Width×Height=%2").arg(nFromPlugin).arg(nHintBytes);
        if (m_pVt->close) m_pVt->close(m_h);   // 20260904 ZJH 插件那侧②已经成功 open，本函数接下来要返回 false——不回滚的话插件真身处于「已打开」而 m_bOpen 是假，isConnected() 直接问插件会照实答「已连接」，两边真相对不上；重试 open() 时还会对着已开的句柄再 open 一次（真 SDK 上未定义行为）
        return false;
    }

    // ⑤ 建池：只在第一次成功 open() 时创建并 init；后续 close()→open() 复用同一个池对象（池只能 init 一次，
    // ByteBlockPool::init 自己也会拒绝二次调用）。新 payload 比已有块大就直接拒绝——旧块继续装新尺寸的像素
    // 是堆缓冲区越界写（UB 而非异常），S1-a 终审 C2 已经在 SimCamera 的回放场景踩过同一个坑，这里是它在
    // 插件相机这边的对应版本：正确做法是换分辨率就重建 PluginCamera 对象，不是 close()/setFeature()/open()
    const size_t nNeedSz = static_cast<size_t>(nNeedBytes);
    if (!m_pPool) {
        auto pNewPool = std::make_shared<foundation::ByteBlockPool>();
        if (!pNewPool->init(nNeedSz, m_spec.nPoolBlocks, pErr)) {
            if (m_pVt->close) m_pVt->close(m_h);   // 20260904 ZJH 回滚插件的打开状态，理由同④的失败分支：不回滚就是插件已开、我们报未开的两个真相
            return false;   // 20260904 ZJH 局部对象，init 失败随 return 自动释放，不留半成品
        }
        m_pPool = std::move(pNewPool);
        BlockPoolRegistry::add(m_pPool);   // 20260904 ZJH 登记进注册表，HALCON 的 ClearProc 之后才能反查回收（FrameBuilder.h 类注释）
    } else {
        const foundation::BlockPoolStats st = m_pPool->stats();
        if (st.nBlockBytes < nNeedSz) {
            if (pErr) *pErr = QStringLiteral("池块 %1 字节装不下新的 %2 字节：池只能 init 一次，换分辨率请重建相机对象")
                                  .arg(static_cast<qulonglong>(st.nBlockBytes)).arg(static_cast<qulonglong>(nNeedSz));
            if (m_pVt->close) m_pVt->close(m_h);   // 20260904 ZJH 回滚插件的打开状态，理由同④的失败分支
            return false;
        }
    }

    m_bOpen.store(true);
    return true;
}

void PluginCamera::close() {
    stopGrab();   // 20260904 ZJH stopGrab 内部有幂等 guard（m_bGrabbing.exchange(false)），未取流时什么也不做
    // 20260904 ZJH 无条件调用 pVt->close：即便 open() 从未成功过也调（假插件的 fakeClose 对未打开的句柄同样安全，
    // 这是 C-ABI 对 close() 的隐含契约——它不像 open() 那样有失败返回码，插件必须让它能接受任意由 create()
    // 产生的句柄）。这样不必在这里再判断「open 是否真正成功过」，逻辑更简单也更不容易在某条分支上漏调
    if (m_h && m_pVt && m_pVt->close) m_pVt->close(m_h);
    m_bOpen.store(false);

    // 20260904 ZJH 把 SPSC 里残留的块全部归还：不归还就是池泄漏——close() 之后这些块再也没有别的路径能把它们
    // 要回来，下次 open()（复用同一个池）会因为可用块变少而更快饿死，长期看等于每 close 一次池就小一圈
    RawFrame raw;
    while (m_spsc.pop(raw)) {
        if (raw.pBlock && m_pPool) m_pPool->release(raw.pBlock);
    }

    // 20260904 ZJH 回调线程可能只在取流期间才登记过看门狗（见 onFrame）；close 时统一注销，避免相机对象
    // 还活着但已经不取流时看门狗继续拿旧心跳时间巡检、误报 Alarm。下次再 startGrab 时 onFrame 会重新登记
    if (m_bCbThreadReady.exchange(false)) {
        foundation::Watchdog::instance().unregisterWorker(watchdogName());
    }
}

bool PluginCamera::applyFeatureString(const QString& strName, const QString& strValue, QString* pErr) {
    if (!m_h || !m_pVt || !m_pVt->setFeature) { if (pErr) *pErr = QStringLiteral("camera not created"); return false; }
    char szErr[kStrBufBytes] = {};
    const QByteArray baName  = strName.toUtf8();
    const QByteArray baValue = strValue.toUtf8();
    const int nRc = m_pVt->setFeature(m_h, baName.constData(), baValue.constData(), szErr, kStrBufBytes);
    if (nRc != 0) { if (pErr) *pErr = QString::fromUtf8(szErr); return false; }
    // 20260904 ZJH TriggerMode 的值同步进 m_bTriggerMode：当前 softTrigger() 不消费它（未取流直接返回假，
    // 已取流就直接问插件，见该函数注释），留给以后需要「不问插件就知道当前触发模式」的调用方（比如 Task 6
    // 的装配层要按触发模式决定要不要接 PLC 信号）
    if (strName == QStringLiteral("TriggerMode")) m_bTriggerMode.store(strValue == QStringLiteral("On"));
    return true;
}

bool PluginCamera::setFeature(const QString& strName, const QVariant& v, QString* pErr) {
    // 20260904 ZJH QVariant → 字符串：double 用 'g'/15 位有效数字（避免 "8000.000000" 或指数写法 "8e+03"——
    // 部分厂商 SDK 的字符串接口用 atof/atoi 解析，指数写法会被拒，与 CameraSpec.cpp::featureValueToString
    // 同款处理），bool 转字面量 "true"/"false"，其余（QString/整数……）直接 toString()
    QString strValue;
    if (v.typeId() == QMetaType::Double)    strValue = QString::number(v.toDouble(), 'g', 15);
    else if (v.typeId() == QMetaType::Bool) strValue = v.toBool() ? QStringLiteral("true") : QStringLiteral("false");
    else                                     strValue = v.toString();
    return applyFeatureString(strName, strValue, pErr);
}

bool PluginCamera::getFeature(const QString& strName, QVariant* pOut, QString* pErr) {
    if (!m_h || !m_pVt || !m_pVt->getFeature) { if (pErr) *pErr = QStringLiteral("camera not created"); return false; }
    char szOut[kStrBufBytes] = {};
    const QByteArray baName = strName.toUtf8();
    const int nRc = m_pVt->getFeature(m_h, baName.constData(), szOut, kStrBufBytes);
    if (nRc != 0) { if (pErr) *pErr = QStringLiteral("unknown feature: %1").arg(strName); return false; }
    if (pOut) *pOut = QString::fromUtf8(szOut);   // 20260904 ZJH 统一按字符串交回，与 CameraAbi.h 的字符串边界一致；调用方要数值自己 toDouble()/toInt()
    return true;
}

bool PluginCamera::startGrab(FrameHandler handler, QString* pErr) {
    if (!m_bOpen.load()) { if (pErr) *pErr = QStringLiteral("camera not open"); return false; }
    if (!m_pVt || !m_pVt->startGrab) { if (pErr) *pErr = QStringLiteral("vtable incomplete"); return false; }
    // 20260904 ZJH 本任务只存 handler，不起线程消费它——Task 5 的采集线程起来后会从 m_spsc 里 popRaw 再调它。
    // 写用 m_mutex 护住：虽然本任务里没有别的线程读它，但 Task 5 加进来的采集线程会读，先按最终形态写好
    { QMutexLocker locker(&m_mutex); m_handler = std::move(handler); }
    char szErr[kStrBufBytes] = {};
    const int nRc = m_pVt->startGrab(m_h, szErr, kStrBufBytes);
    if (nRc != 0) {
        if (pErr) *pErr = QString::fromUtf8(szErr);
        QMutexLocker locker(&m_mutex);
        m_handler = nullptr;   // 20260904 ZJH 失败退回原状态，不留「已经存了 handler 但其实没在采集」的半开语义
        return false;
    }
    m_bGrabbing.store(true);
    return true;
}

void PluginCamera::stopGrab() {
    if (!m_bGrabbing.exchange(false)) return;   // 20260904 ZJH 已经停了：避免对着没在采集的句柄重复调 vtable->stopGrab
    if (m_pVt && m_pVt->stopGrab) m_pVt->stopGrab(m_h);
    QMutexLocker locker(&m_mutex);
    m_handler = nullptr;
}

bool PluginCamera::softTrigger() {
    // 20260904 ZJH 未取流直接返回假，不是错误（ICamera.h 线程契约原文）；已取流就直接问插件而不是自己拿
    // m_bTriggerMode 挡一道——插件自己知道当前是不是触发模式（假插件的 fakeSoftTrigger 在 TriggerMode=Off
    // 时也会返回 0），我们没必要在宿主这边重复一遍判断逻辑，多一处判断就多一处两边状态不同步的风险
    if (!m_bGrabbing.load()) return false;
    if (!m_pVt || !m_pVt->softTrigger) return false;
    return m_pVt->softTrigger(m_h) != 0;
}

std::shared_ptr<foundation::ByteBlockPool> PluginCamera::pool() const {
    return m_pPool;   // 20260904 ZJH 未 open 过时 m_pPool 天然是空 shared_ptr；open 成功后一旦创建就不再清空（close 不碰它），帧可能持池活得比相机久
}

PluginCameraStats PluginCamera::stats() const {
    PluginCameraStats st;
    st.nFrames      = m_nFrames.load(std::memory_order_relaxed);
    st.nLostPacket  = m_nLostPacket.load(std::memory_order_relaxed);
    st.nPoolStarved = m_nPoolStarved.load(std::memory_order_relaxed);
    st.nSpscDropped = m_nSpscDropped.load(std::memory_order_relaxed);
    st.nLastFrameUs = m_nLastFrameUs.load(std::memory_order_relaxed);
    return st;   // 20260904 ZJH 五个原子量各自 load，不是同一瞬间的联合快照，但多线程读它绝不会崩或读到撕裂的数值
}

bool PluginCamera::isConnected() const {
    // 20260904 ZJH 直接转发：假插件的 bConnected 初值就是 false，open() 成功才置真，天然满足「未 open 返回假」，
    // 不需要在宿主这边再叠一层 m_bOpen 判断
    return (m_h && m_pVt && m_pVt->isConnected) ? (m_pVt->isConnected(m_h) != 0) : false;
}

bool PluginCamera::popRaw(RawFrame* pOut) {
    return pOut && m_spsc.pop(*pOut);
}

int PluginCamera::watchdogPeriodMs() const {
    // 20260904 ZJH S2-b 再定：回调线程只在真出帧时 beat，触发模式下长时间没帧是正常工况（等 PLC 信号），
    // 周期宁宽勿窄——给太窄会在触发间隔期间被巡检线程误判成 Alarm。连续模式下按期望帧率的 3 帧宽裕度换算，
    // 至少 200ms 打底；没配期望帧率就退回一个保守的 2000ms
    return m_spec.dExpectedFps > 0.0 ? std::max(200, static_cast<int>(3000.0 / m_spec.dExpectedFps)) : 2000;
}

unsigned char* PluginCamera::sAcquireBlock(void* pUser, unsigned long long* pnBytes) {
    return pUser ? static_cast<PluginCamera*>(pUser)->acquireBlock(pnBytes) : nullptr;
}
void PluginCamera::sReleaseBlock(void* pUser, unsigned char* pBlock) {
    if (pUser) static_cast<PluginCamera*>(pUser)->releaseBlock(pBlock);
}
void PluginCamera::sOnFrame(void* pUser, const QuartzRawFrameC* pFrame) {
    if (pUser) static_cast<PluginCamera*>(pUser)->onFrame(pFrame);
}
void PluginCamera::sLog(void* pUser, int nLevel, const char* szMsg) {
    if (pUser) static_cast<PluginCamera*>(pUser)->log(nLevel, szMsg);
}

unsigned char* PluginCamera::acquireBlock(unsigned long long* pnBytes) {
    // 20260904 ZJH 静态转发：m_pPool->acquire()，空则计 nPoolStarved 并返回空——插件收到空指针必须直接丢帧
    // 返回（CameraAbi.h 注释原文），绝不能自己 malloc 顶上，那会让「运行期零分配」失效也绕过这个计数
    foundation::ByteBlock* pBlock = m_pPool ? m_pPool->acquire() : nullptr;
    if (!pBlock) {
        m_nPoolStarved.fetch_add(1, std::memory_order_relaxed);
        if (pnBytes) *pnBytes = 0;
        return nullptr;
    }
    if (pnBytes) *pnBytes = static_cast<unsigned long long>(pBlock->nBytes);
    return pBlock->pData;
}

void PluginCamera::releaseBlock(unsigned char* pBlock) {
    // 20260904 ZJH 用 fromData 反查块描述符，不另建一张 pData→ByteBlock* 的表：池本身已经能做这个反查
    // （ByteBlockPool::fromData），多建一张表只是多一份要保持同步的状态
    if (!pBlock || !m_pPool) return;
    foundation::ByteBlock* pDesc = m_pPool->fromData(pBlock);
    if (pDesc) m_pPool->release(pDesc);   // 20260904 ZJH 反查不到就静默忽略：插件不该传外来指针，但回调线程不是抛错的好地方
}

void PluginCamera::onFrame(const QuartzRawFrameC* pFrame) {
    // 20260904 ZJH 第一次进本函数时才装 CrashGuard 并登记看门狗，此后每帧只 beat：SDK 回调线程不是 WorkerHost
    // 工作线程，没人替它自动装。std::set_terminate 在 MSVC 上是每线程生效的（CrashGuard.h 类注释、CLAUDE.md
    // 已记的坑）：不装的话这条线程上任何逃逸异常直接 __fastfail 掉整个进程，连 minidump 和遗言都没有。
    // compare_exchange_strong 保证只做一次：正常只有一个生产者线程会调 onFrame，但门闩本身几乎零开销，
    // 用原子操作换绝对安全不吝啬这一次
    bool bExpected = false;
    if (m_bCbThreadReady.compare_exchange_strong(bExpected, true)) {
        foundation::CrashGuard::installForCurrentThread();
        foundation::Watchdog::instance().registerWorker(watchdogName(), watchdogPeriodMs());
    } else {
        foundation::Watchdog::instance().beat(watchdogName());
    }

    if (!pFrame || !pFrame->pData) return;   // 20260904 ZJH 防御：插件不该传空，但回调线程里崩溃代价极高，宁可多判一次

    // 20260904 ZJH 反查块 → 组 RawFrame → 推 SPSC；这是本函数除门闩之外唯一该做的事，HImage 构造留给
    // Task 5 的采集线程（避开 HALCON 全局锁，S2 设计 §3）
    foundation::ByteBlock* pBlock = m_pPool ? m_pPool->fromData(pFrame->pData) : nullptr;
    if (!pBlock) {
        log(3, "onFrame: pData 不属于本池，插件违反了 C-ABI 契约");   // 3 = Error，见 log() 的级别映射
        return;   // 20260904 ZJH 反查不到就没有块可归还，只能记日志
    }
    RawFrame raw;
    raw.pBlock    = pBlock;
    raw.nWidth    = pFrame->nWidth;
    raw.nHeight   = pFrame->nHeight;
    raw.nChannels = pFrame->nChannels;
    raw.nFrameId  = pFrame->nFrameId;
    raw.nTsUs     = pFrame->nTsUs;
    raw.nPartNo   = 0;   // 20260904 ZJH 真相机/插件相机没有「文件夹回放件号」的概念，恒为 0（RawFrame 定义处注释）
    if (!m_spsc.push(std::move(raw))) {
        // 20260904 ZJH push 失败（SPSC 满）必须把块归还，否则这个块永远漏在外面，池会被逐渐耗干直到 acquireBlock
        // 一直返回空——这条路径不做，上面「池被占满时计丢帧而不是崩」那条用例会在跑得更久之后开始误报池泄漏
        m_pPool->release(pBlock);
        m_nSpscDropped.fetch_add(1, std::memory_order_relaxed);
        return;
    }
    m_nFrames.fetch_add(1, std::memory_order_relaxed);
    m_nLostPacket.fetch_add(pFrame->nLostPacket, std::memory_order_relaxed);
    m_nLastFrameUs.store(pFrame->nTsUs, std::memory_order_relaxed);
}

void PluginCamera::log(int nLevel, const char* szMsg) {
    // 20260904 ZJH 按级别转 QZ_LOGD/I/W/E，标签用 "Cam:" + 名字；0 Debug 1 Info 2 Warn 3 Error（CameraAbi.h
    // 注释原文），未知级别按 Error 处理——宁可多报一级也不要让插件塞进来的告警被静默吞掉
    const QString strTag = logTag();
    const QString strText = QString::fromUtf8(szMsg ? szMsg : "");
    switch (nLevel) {
        case 0: QZ_LOGD(strTag, strText); break;
        case 1: QZ_LOGI(strTag, strText); break;
        case 2: QZ_LOGW(strTag, strText); break;
        default: QZ_LOGE(strTag, strText); break;
    }
}

}
