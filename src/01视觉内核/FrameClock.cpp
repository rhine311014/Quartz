#include "FrameClock.h"
#include "Clock.h"
#include "CrashGuard.h"   // 20260929 ZJH 规范审查 P0-8：节拍线程装崩溃守卫
#include "Logger.h"
#include <algorithm>
#include <chrono>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

namespace {
// 20260909 ZJH 周期睡眠切片上限：stop() 最坏要等一整片睡完才看得见停止标志，50 ms 是"停止按钮的响应上限"
// 与"每秒醒来次数"之间的折中（0.5 fps 时一个周期 2 秒，切成 40 片，多出来的 40 次醒来在这条线程上可以忽略）。
// 设计 §3.3 明文要求 stop() ≤200 ms 返回，TestFrameClock 那条用例就是钉这个上界的
constexpr qint64 kSleepSliceMs = 50;
// 20260909 ZJH 追赶上限：出一帧的耗时（推进工位队列）理论上远小于周期，但机器卡顿/断点调试之后 nNextUs 可能
// 已经落后很多个周期。不设上限就会连着补出一串挤在一起的帧（把队列瞬间填满、旧帧被 DropOldest 顶掉），
// 落后超过一个周期就直接把基准拉回"现在"，宁可少出几帧也不制造节拍抖动
constexpr int kMaxLagPeriods = 1;
// 20260909 ZJH 修复轮 1（M2）：与 ImageSourceParams::specs() 的 fps 声明、StationFrameSource.cpp 的钳制
// 完全同一组数字（缺省 10、范围 0.1–200）。三处各有各的入口（属性面板改值 / 方案 JSON 原样读 / 直接 new
// 本类），任何一条都不该把一个 0 或 1e9 的 fps 放进节拍器，所以三处都各自钳一次，不互相假设对方已经钳过
constexpr double kFpsDefault = 10.0;
constexpr double kFpsMin = 0.1;                   // 20261031 ZJH 帧率下界，与图像源参数声明一致
constexpr double kFpsMax = 200.0;                 // 20261031 ZJH 帧率上界，与图像源参数声明一致
// 20261031 ZJH 把帧率钳进合法范围，非正值退回缺省
double clampFps(double dFps) {
    if (dFps <= 0.0) return kFpsDefault;          // 0/负数：永不出帧的死线程，退回缺省而不是照单全收
    if (dFps < kFpsMin) return kFpsMin;           // 20261031 ZJH 过低：抬到下界
    if (dFps > kFpsMax) return kFpsMax;           // 20261031 ZJH 过高：压到上界
    return dFps;  // 20261031 ZJH 合法：原样用
}
}

// 20261031 ZJH 构造：记下工位名与触发来源，帧率构造期就钳好
FrameClock::FrameClock(const QString& strStation, double dFps, abi::TriggerSource source)
    : m_strStation(strStation), m_dFps(clampFps(dFps)), m_source(source) {
    // 20260909 ZJH dFps 兜底：调用方（装配器）拿的是 frameSourceOf 已经钳过的值，正常到不了这里；
    // 但本类是公开类型，直接 new 一个 fps=0 的节拍器就是一条永不出帧的死线程，构造期就把它掰回缺省。
    // 20260909 ZJH 修复轮 1（M2）：原来只钳下界，上界大开——new FrameClock("x", 1e9, ...) 会让周期算成 0 微秒，
    // 线程一刻不停地满速推帧，把工位队列打爆、CPU 吃满。两端都钳到与图像源参数声明同一组数字 [0.1,200]
}

FrameClock::~FrameClock() { stop(); }  // 20261031 ZJH 析构前停掉节拍线程

// 20261031 ZJH 启动节拍器：装推帧函数，连续模式另起线程
bool FrameClock::start(PushFn fnPush, bool bContinuous, QString* pErr) {
    if (m_bRunning.load()) { if (pErr) *pErr = QCoreApplication::translate("FrameClock", "工位 %1 的节拍器已在运行").arg(m_strStation); return false; }  // 20261031 ZJH 重复启动：拒绝并给原因
    // 20260909 ZJH 空推帧函数 = 造出来的帧没有去处。这不是"什么都不发生"而是配置错误：调用方多半是漏接了
    // pRunner->queue()，工位会一帧都收不到，与 fps=0 同款的"安静地不工作"
    if (!fnPush) { if (pErr) *pErr = QCoreApplication::translate("FrameClock", "工位 %1 的节拍器缺推帧函数").arg(m_strStation); return false; }
    { QMutexLocker locker(&m_pushMutex); m_fnPush = std::move(fnPush); }  // 20261031 ZJH 锁内装上推帧函数
    m_bStop.store(false);     // 20261031 ZJH 清掉上次留下的停止标志
    m_bRunning.store(true);   // 20260909 ZJH 必须在起线程之前置真：线程体第一件事就是查这个标志，也让 tick() 立刻可用
    if (bContinuous) {        // 20261031 ZJH 连续模式才起节拍线程
        // 20260909 ZJH 只有连续模式才起线程。软触发/通信触发下节拍来自外部的那一下（tick()），起一条什么都不做的
        // 线程纯属浪费，还会让"没人按却出帧了"这种缺陷有机可乘（TestFrameClock 那条用例正是测这个）
        m_thread = std::thread([this] { loop(); });
    }
    // 20261031 ZJH 记一条启动日志：工位、模式与帧率
    QZ_LOGI("FrameClock", QStringLiteral("工位 %1 节拍器启动，%2，%3 fps")
                              .arg(m_strStation, bContinuous ? QStringLiteral("连续") : QStringLiteral("等触发")).arg(m_dFps));
    return true;  // 20261031 ZJH 启动成功
}

// 20261031 ZJH 停止节拍器：可重复调用
void FrameClock::stop() {
    m_bStop.store(true);          // 20260909 ZJH 先立停止标志再判是否在跑：幂等的关键——重复调用只是重复置真
    if (!m_bRunning.exchange(false)) {  // 20261031 ZJH 把运行标志换成假，原来就不在跑则直接返回
        // 20260909 ZJH 没跑过或已经停过。线程句柄仍可能可 join（上一次 stop 已经 join 过就不可 join 了），
        // 这里不再碰它，直接返回，保证第二、第三次 stop() 立即返回
        return;
    }
    if (m_thread.joinable()) m_thread.join();   // 连续模式：等线程真正退出，之后 m_fnPush 才可以安全清掉
    { QMutexLocker locker(&m_pushMutex); m_fnPush = PushFn(); }  // 20261031 ZJH 线程已退出，锁内清掉推帧函数
    QZ_LOGI("FrameClock", QStringLiteral("工位 %1 节拍器停止，累计出帧 %2").arg(m_strStation).arg(m_nFrames.load()));  // 20261031 ZJH 记一条停止日志，带累计出帧数
}

// 20261031 ZJH 外部触发出一帧（软触发或通信触发用）
bool FrameClock::tick() {
    if (!m_bRunning.load()) return false;   // 未 start / 已 stop：不出帧（设计 §3.3）
    pushOne();  // 20261031 ZJH 当场造一帧推出去
    return true;  // 20261031 ZJH 出过帧了
}

// 20261031 ZJH 节拍线程体：按绝对时刻周期出帧
void FrameClock::loop() {
    // 20260929 ZJH 规范审查 P0-8：MSVC 的 set_terminate 按线程生效，本线程原来没装——在这里出事既没 dump 也没遗言
    foundation::CrashGuard::installForCurrentThread();
    qint64 nPeriodUs = static_cast<qint64>(1'000'000.0 / m_dFps);  // 20261031 ZJH 一个周期多少微秒
    // 20260909 ZJH 修复轮 1（M2）：地板 1 微秒。构造期钳位之后 200 fps 对应 5000 us，本行永远到不了 0；
    // 这一句是给"以后有人把上界调高到 1e6 fps"留的护栏——nPeriodUs==0 时下面的 nNextUs 每轮原地不动，
    // 分片睡眠那层的 nLeftUs 恒 <=0 直接 break，整个 while 变成一条不睡觉的忙等，一核吃满还把队列灌爆
    if (nPeriodUs < 1) nPeriodUs = 1;
    qint64 nNextUs = foundation::nowUs() + nPeriodUs;   // 20260909 ZJH 按绝对时刻推进而不是每轮 sleep(周期)：后者会把每轮的处理耗时累加成越走越慢的漂移
    while (!m_bStop.load()) {  // 20261031 ZJH 直到被叫停
        // 20260909 ZJH 分片睡到 nNextUs：每片 ≤50 ms，好让 stop() 及时被看见（理由见 kSleepSliceMs）
        while (!m_bStop.load()) {
            const qint64 nLeftUs = nNextUs - foundation::nowUs();  // 20261031 ZJH 离下一帧的时刻还剩多少微秒
            if (nLeftUs <= 0) break;  // 20261031 ZJH 到点了：结束睡眠
            const qint64 nSliceMs = std::min<qint64>(kSleepSliceMs, (nLeftUs + 999) / 1000);   // 向上取整成毫秒，避免 <1 ms 的余量被截成 0 而空转
            std::this_thread::sleep_for(std::chrono::milliseconds(nSliceMs));                  // 20261031 ZJH 睡一片
        }
        if (m_bStop.load()) break;   // 睡眠期间被叫停：这一帧不出（停机瞬间不该再往队列里塞新帧）
        pushOne();                   // 20261031 ZJH 出一帧
        nNextUs += nPeriodUs;        // 20261031 ZJH 下一帧的绝对时刻
        const qint64 nNowUs = foundation::nowUs();  // 20261031 ZJH 当前时刻，用来判断落后了多少
        // 20260909 ZJH 落后超过一个周期就把基准拉回现在，不补出一串挤在一起的帧（理由见 kMaxLagPeriods）
        if (nNextUs < nNowUs - kMaxLagPeriods * nPeriodUs) nNextUs = nNowUs + nPeriodUs;
    }
}

// 20261031 ZJH 造一帧并推给推帧回调，异常就地记日志
void FrameClock::pushOne() {
    PushFn fn;  // 20261031 ZJH 推帧函数的副本
    { QMutexLocker locker(&m_pushMutex); fn = m_fnPush; }   // 锁内拷一份、锁外再调：推帧要碰工位队列，绝不在持锁时调用外部代码
    if (!fn) return;  // 20261031 ZJH 没装推帧函数（已 stop）：不出帧
    // 20260909 ZJH 异常不外泄：本函数跑在节拍线程上（连续模式）或工位线程上（tick），任何一处抛出去都会
    // 直接终止那条线程，整个工位从此静默。造帧本身不该抛（只填元数据），推帧那一下是队列的 push（也不抛），
    // 但接收方是外部传进来的 std::function，谁也不能替它保证
    try {
        fn(makeFrame());  // 20261031 ZJH 造节拍帧并推进工位队列
    } catch (const std::exception& e) {  // 20261031 ZJH 接收方抛的标准异常：记错误日志
        QZ_LOGE("FrameClock", QStringLiteral("工位 %1 推帧抛异常：%2").arg(m_strStation, QString::fromUtf8(e.what())));  // 20261031 ZJH 带上异常文本
    } catch (...) {       // 20261031 ZJH 其余异常：同样只记日志
        QZ_LOGE("FrameClock", QStringLiteral("工位 %1 推帧抛未知异常").arg(m_strStation));  // 20261031 ZJH 不知道是什么异常，只记工位名
    }
}

// 20261031 ZJH 造一个只有元数据、不带像素的节拍帧
abi::FramePtr FrameClock::makeFrame() {
    auto p = std::make_shared<abi::Frame>();    // 20261031 ZJH 新的空帧
    p->nFrameId = m_nFrames.fetch_add(1) + 1;   // 帧号从 1 起自增；fetch_add 之后 framesProduced() 恰好等于已出帧数
    p->nTsUs = foundation::nowUs();             // 与 SimCamera 同源的单调时钟（Frame.h 对 nTsUs 的注释）
    p->strCamera = QStringLiteral("文件回放");    // 20260909 ZJH 界面/日志上一眼看出这帧不是相机来的；与运行画面相机 chip 的措辞同源
    p->source = m_source;                       // 工位配的触发模式决定（Ruling 15：记录要如实反映这帧是怎么触发出来的）
    // 20260909 ZJH 修复轮 1（M3）：件号 = 帧号。文件/文件夹来源下"一帧就是一件"——单张图来源每轮复检同一件，
    // 文件夹回放每轮进一张图也就是换一件，两种都没有第二种更贴切的编号可用。不给的话 nPartNo 恒为 0，
    // Frame.h 对 0 的约定是"未知"，界面（StatusFooter/StationTile 的件号位）就一直显示「件号 —」，
    // 操作员既数不出跑了多少件，也没法在记录里按件号回溯是哪一轮
    p->nPartNo = p->nFrameId;
    // 20261010 ZJH Q1 装配工位：一帧不是一件——件号由触发方（PLC 命令字 / 手动）随请求带来，帧上留 0（运行器按「帧上没号用请求的」取）
    if (m_bAssemblyTick) {
        p->strCamera = QStringLiteral("装配节拍");   // 20261010 ZJH 界面 / 日志上认得出这帧不是取图来的
        p->nPartNo = 0;                              // 20261010 ZJH 不打号
    }
    // hoImage 留空、pKeepAlive 留空：像素由流程里的图像源节点自己读盘，节拍帧不占任何池块（设计 §3.3）
    return p;
}

}
