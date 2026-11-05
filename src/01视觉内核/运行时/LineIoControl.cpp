// 20261018 ZJH Q13e-T2 IO 控制线（设计 docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md R2、R3、R7）
#include "LineIoControl.h"   // 20261018 ZJH 本类声明

#include "Logger.h"   // 20261018 ZJH QZ_LOGx

#include <QCoreApplication>   // 20261018 ZJH translate：交给用户看的原因过翻译
#include <QMutexLocker>       // 20261018 ZJH 作用域锁
#include <QThread>            // 20261018 ZJH msleep：轮询线程按片睡

#include <algorithm>   // 20261018 ZJH std::clamp / std::min

namespace quartz::vision {   // 20261018 ZJH 视觉内核命名空间

namespace {   // 20261018 ZJH 本文件内部的常量

constexpr int kSleepSliceMs = 5;    // 20261018 ZJH 轮询线程按片睡：停的时候最多等一片
constexpr int kMaxRecipeBits = 8;   // 20261018 ZJH 号位最多 8 位（1–255）
constexpr int kLinkLogBurst = 3;    // 20261018 ZJH 连续读写失败只记前几条日志，之后每 kLinkLogEvery 条记一条
constexpr int kLinkLogEvery = 500;  // 20261018 ZJH 同上
constexpr int kReadStaleMinMs = 100;   // 20261018 ZJH Q13e 评审 B-M6：输入连续读不到多久才把 Ready 落下（至少这么久，且至少 3 拍；一两拍的瞬时失败不闪 Ready）

}   // namespace

// 20261018 ZJH 结果收件箱：只留最近一条（IO 线没有队列）。deliver 在汇集器的锁里调：只拷进自己的锁里，不回调任何东西
class LineIoControl::Inbox : public LineResultInbox {
public:
    void deliver(const LineResultRecord& rec) override {   // 20261018 ZJH 汇集器投来一条结果（工位线程上、持着汇集器的锁）
        QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与轮询线程的取走互斥
        m_rec = rec;                   // 20261018 ZJH 盖掉上一条（只要最近的）
        ++m_nSeq;                      // 20261018 ZJH 序号加 1：轮询线程据此认「来了新的」
    }
    // 20261018 ZJH 有比 *pSeen 新的就拷出来、更新 *pSeen、返回真
    bool take(quint64* pSeen, LineResultRecord* pOut) {
        QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与 deliver 互斥
        if (m_nSeq == *pSeen) return false;   // 20261018 ZJH 没有新的
        *pSeen = m_nSeq;                      // 20261018 ZJH 记下处理到哪一条
        *pOut = m_rec;                        // 20261018 ZJH 拷一份（锁外用）
        return true;                          // 20261018 ZJH 取到了新的一条
    }

private:
    QMutex           m_mutex;     // 20261018 ZJH 锁
    LineResultRecord m_rec;       // 20261018 ZJH 最近一条
    quint64          m_nSeq = 0;  // 20261018 ZJH 来过几条
};

// 20261018 ZJH 构造：记下设备、线号表、时间参数与执行器，钳范围，状态回到「刚起来」（不起线程）
LineIoControl::LineIoControl(IoDevice* pDevice, const LineIoMap& map, const LineIoOptions& opt, ExecuteFn fnExecute)
    // 20261018 ZJH 借设备、拷线号表与时间参数、接管执行器、建只留最近一条的收件箱
    : m_pDevice(pDevice), m_map(map), m_opt(opt), m_fnExecute(std::move(fnExecute)), m_pInbox(std::make_shared<Inbox>()) {
    // 20261018 ZJH 时间参数按设计 §3 的范围钳
    m_opt.nPollMs = std::clamp(m_opt.nPollMs, 2, 1000);           // 20261018 ZJH 轮询周期 [2, 1000] ms
    m_opt.nDebounceMs = std::clamp(m_opt.nDebounceMs, 0, 1000);   // 20261018 ZJH 去抖 [0, 1000] ms
    m_opt.nReadyLowMs = std::clamp(m_opt.nReadyLowMs, 0, 5000);   // 20261018 ZJH Ready 拉低期 [0, 5000] ms
    // 20261018 ZJH 号位最多 8 位（多给的不认）
    if (m_map.vecRecipeBits.size() > kMaxRecipeBits) m_map.vecRecipeBits.resize(kMaxRecipeBits);
    m_clock.start();   // 20261018 ZJH 缺省时钟
    resetState();      // 20261018 ZJH 用例不起线程直接 pollOnce 时，状态与刚 start 一样
}

// 20261018 ZJH 析构 = stop（停线程、输出写 0；幂等）
LineIoControl::~LineIoControl() {
    stop();   // 20261018 ZJH 停线程、输出写 0
}

void LineIoControl::setFailedFn(FailedFn fn) { m_fnFailed = std::move(fn); }   // 20261018 ZJH 见头文件
void LineIoControl::setNowFnForTest(NowFn fn) { m_fnNow = std::move(fn); }     // 20261018 ZJH 见头文件

// 20261018 ZJH 交出结果收件箱（组合根挂到汇集器上）
std::shared_ptr<LineResultInbox> LineIoControl::resultInbox() const {
    return m_pInbox;   // 20261018 ZJH 共享所有权交出去（汇集器弱持有）
}

// 20261018 ZJH 最近一次读写失败的原文（任意线程调）
QString LineIoControl::linkError() const {
    QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与轮询线程的 setLink 互斥
    return m_strLinkErr;   // 20261018 ZJH 最近一次读写失败原文
}

// 20261018 ZJH 收产线此刻的状态（界面线程推；任意线程可调）
void LineIoControl::setStatus(const LineIoStatus& st) {
    QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与轮询线程取快照互斥
    m_status = st;   // 20261018 ZJH 轮询线程下一拍按它算输出
}

// 20261018 ZJH 只给用例：此刻推来的产线状态（见头文件）
LineIoStatus LineIoControl::statusForTest() const {
    QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与 setStatus 互斥
    return m_status;               // 20261018 ZJH 拷一份交回
}

// 20261018 ZJH 此刻的毫秒数
qint64 LineIoControl::now() const {
    return m_fnNow ? m_fnNow() : m_clock.elapsed();   // 20261018 ZJH 用例换的时钟优先
}

// 20261018 ZJH 回到「刚起来」：输入当没读过、没有在途与锁存、结果线全 0、线上的输出当不知道（第一拍全写一遍）
void LineIoControl::resetState() {
    // 20261018 ZJH 各根输入回到「没读过」（线号照表）
    const auto fresh = [](int nLine) {
        InputLine in;       // 20261018 ZJH 全缺省：电平 0、没处理过
        in.nLine = nLine;   // 20261018 ZJH 只带上线号
        return in;          // 20261018 ZJH 一根新的输入
    };
    m_inSingle = fresh(m_map.nStartSingleJob);       // 20261018 ZJH 单次运行
    m_inPrepare = fresh(m_map.nPrepareRecipe);       // 20261018 ZJH 准备配方
    m_inReset = fresh(m_map.nReset);                 // 20261018 ZJH 复位
    m_inStartCont = fresh(m_map.nStartContinuous);   // 20261018 ZJH 启动连续运行
    m_inStop = fresh(m_map.nStop);                   // 20261018 ZJH 停止
    m_vecBits.clear();                               // 20261018 ZJH 号位重建
    for (int nLine : m_map.vecRecipeBits) m_vecBits.append(fresh(nLine));   // 20261018 ZJH 每根号位一根新的（Bit0 在前）
    m_bBaselined = false;        // 20261018 ZJH 第一次读成了那一拍定基准
    m_bSingleBlocked = false;    // 20261018 ZJH 挂着不认的单次运行由基准拍再定
    m_bInFlight = false;         // 20261018 ZJH 没有在途命令
    m_bInFlightA.store(false);   // 20261018 ZJH 跨线程镜像跟上
    m_eInFlight = LineCommand::None;   // 20261018 ZJH 在途的是哪一条：清空
    m_nAcceptedAt = -1;          // 20261018 ZJH 没有受理过：没有拉低期
    m_bLatched = false;          // 20261018 ZJH 起来时不带旧的锁存
    m_bLatchedA.store(false);    // 20261018 ZJH 跨线程镜像跟上
    m_vecResultOut = QVector<bool>(m_map.vecResults.size(), false);   // 20261018 ZJH 结果线全 0（根数照线号表）
    m_bResultState = false;      // 20261018 ZJH ResultState 0：还没有结果
    m_bOkOut = false;            // 20261018 ZJH OK 0
    m_bLastSingle = false;       // 20261018 ZJH 当作上一拍不在单次运行中
    m_nLastJobId = 0;            // 20261018 ZJH Q13e 评审 A-M5：上一拍的作业号清掉
    m_nReadFailSince = -1;       // 20261018 ZJH Q13e 评审 B-M6：当作读得到
    m_hashWritten.clear();       // 20261018 ZJH 第一拍全部输出写一遍（线上的值不可知）
    m_bReadyOnWire = false;      // 20261018 ZJH 线上的 Ready 当 0
    m_nLinkFailLogged = 0;       // 20261018 ZJH 失败日志的限频重新计
    {
        // 20261018 ZJH 在途命令作废：晚到的回调序号对不上
        QMutexLocker lock(&m_pBox->mutex);   // 20261018 ZJH 与执行器回调互斥
        m_pBox->nWantId = ++m_nSeq;          // 20261018 ZJH 换一个新序号：旧回调带的号对不上，写不进来
        m_pBox->bReady = false;              // 20261018 ZJH 已经到了还没取的也丢掉
    }
}

// 20261018 ZJH 起轮询线程（设备要组合根先开好）；已经在跑 / 设备没开写原因返回假
bool LineIoControl::start(QString* pErr) {
    if (m_thread.joinable()) {   // 20261018 ZJH 已经在跑
        if (pErr) *pErr = QCoreApplication::translate("LineIoControl", "IO 控制线已经在跑");   // 20261018 ZJH 写原因
        return false;            // 20261018 ZJH 不重复起
    }
    if (!m_pDevice || !m_pDevice->isOpen()) {   // 20261018 ZJH 设备要组合根先开好
        if (pErr) *pErr = QCoreApplication::translate("LineIoControl", "IO 控制线的设备没有打开");   // 20261018 ZJH 写原因
        return false;            // 20261018 ZJH 起不了
    }
    m_bStop.store(false);    // 20261018 ZJH 复位停止旗
    resetState();            // 20261018 ZJH 回到「刚起来」（线程还没起，这里独占）
    m_bStarted.store(true);  // 20261018 ZJH stop 时要写全 0
    m_thread = std::thread([this] {   // 20261018 ZJH 起轮询线程（stop 里 join）
        // 20261018 ZJH 轮询：一拍一读写，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            try {             // 20261018 ZJH 一拍里抛的异常就地接住
                pollOnce();   // 20261018 ZJH 走一拍
            } catch (...) {   // 20261018 ZJH 什么异常都接住：记日志，下一拍照跑
                QZ_LOGW("IO控制线", QStringLiteral("一拍抛异常（设备 %1）").arg(m_pDevice->name()));   // 20261018 ZJH 点名设备
            }
            // 20261018 ZJH 按片睡：停的时候最多等一片
            for (int nSlept = 0; nSlept < m_opt.nPollMs && !m_bStop.load(); nSlept += kSleepSliceMs) {
                QThread::msleep(static_cast<unsigned long>(std::min(kSleepSliceMs, m_opt.nPollMs - nSlept)));   // 20261018 ZJH 睡一片（最后一片按剩下的睡）
            }
        }
    });
    return true;   // 20261018 ZJH 起来了
}

// 20261018 ZJH 停：等线程退出；起过、设备还开着就把全部输出写 0（幂等：第二次什么都不做）
void LineIoControl::stop() {
    m_bStop.store(true);                        // 20261018 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();   // 20261018 ZJH 等线程退出（幂等）
    if (!m_bStarted.exchange(false)) return;    // 20261018 ZJH 没起过 / 已经写过全 0
    if (!m_pDevice || !m_pDevice->isOpen()) return;   // 20261018 ZJH 设备已关：写不了
    // 20261018 ZJH 设计 R3：关程序时全部输出写 0（Ready 最先落：PLC 先看到「不能用了」，再看到结果线清掉）
    QVector<int> vecLines;   // 20261018 ZJH 要清的线
    // 20261018 ZJH 次序：Ready 最先，再忙、运行中、Error、ResultState、OK
    vecLines << m_map.nReady << m_map.nBusy << m_map.nRunning << m_map.nError << m_map.nResultState << m_map.nOk;
    vecLines += m_map.vecResults;   // 20261018 ZJH 结果线最后
    for (int nLine : vecLines) {    // 20261018 ZJH 按上面的次序逐根写 0
        if (nLine < 0) continue;   // 20261018 ZJH 没接
        QString strErr;            // 20261018 ZJH 写不进的原因（关程序时只记日志）
        // 20261018 ZJH 写 0；写不进只记日志（之后不再有拍可以重写）
        if (!m_pDevice->writeOutput(nLine, false, &strErr)) QZ_LOGW("IO控制线", QStringLiteral("停的时候输出 %1 写不了 0：%2").arg(nLine).arg(strErr));
    }
    m_hashWritten.clear();     // 20261018 ZJH 线上的值已全 0（再起来时第一拍照样全写）
    m_bReadyOnWire = false;    // 20261018 ZJH 线上的 Ready 已是 0
}

// ---------------------------------------------------------------------------
// 20261018 ZJH 一拍（设计 R2、R3、R7；§7 评审之后改定）
// ---------------------------------------------------------------------------

// 20261018 ZJH 走一拍：收在途命令 → 取状态与结果 → 读输入 → 刷结果线 → 出命令 → 写输出
void LineIoControl::pollOnce() {
    const qint64 nNow = now();   // 20261018 ZJH 这一拍的时刻
    // 20261018 ZJH ① Q13e 评审 A-I2：先收在途命令——运行时总是先推状态、再调完成回调；先取状态再收命令，会拿完成之前那份「就绪」配上「已不在途」，
    // 把 Ready 拉起一拍。先收命令，看到「回了」时下面取到的状态至少是完成回调那一刻的
    collectDone();
    // 20261018 ZJH ② 再取状态、后取结果：单次运行的结果先进收件箱、运行时才回就绪——看到就绪时这一单的结果一定已在箱子里
    LineIoStatus st;   // 20261018 ZJH 状态快照
    {
        QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与 setStatus 互斥
        st = m_status;                 // 20261018 ZJH 拷一份（锁外用）
    }
    LineResultRecord rec;                                         // 20261018 ZJH 收件箱里最近一条
    const bool bNewRec = m_pInbox->take(&m_nInboxSeen, &rec);     // 20261018 ZJH 来了新的没有
    // 20261018 ZJH ③ 读输入（读不到这一拍不做任何判断：不凭旧值，设计 R7）
    const bool bReadOk = readInputs(nNow);
    // 20261018 ZJH ④ 结果线：清零条件下一律清（新来的也丢）；否则进单次运行那一拍先清 ResultState / OK，再按新结果写
    if (st.bClearResults) {
        clearResults();   // 20261018 ZJH 接管 / 停机 / 未装配 / 启动中：全清
    } else {              // 20261018 ZJH 不清零：照常按结果刷
        // 20261018 ZJH 进单次运行（任何来源），或单次运行里作业号变了（Q13e 评审 A-M5：两拍之间上一单回了就绪、下一单又开始）：这一单还在处理
        if (st.bSingle && (!m_bLastSingle || st.nJobId != m_nLastJobId)) {
            m_bResultState = false;   // 20261018 ZJH ResultState 先落 0
            m_bOkOut = false;         // 20261018 ZJH OK 同落
        }
        // 20261018 ZJH 任何来源的作业都刷（照 MERLIC：别的接口发起的运行结果线照常刷新）；单次运行处理中才到的旧作业记录只刷结果线（A-M5）
        if (bNewRec) applyRecord(rec, st.bSingle && rec.nJobId != st.nJobId);
    }
    m_bLastSingle = st.bSingle;   // 20261018 ZJH 下一拍判「进单次运行」用
    m_nLastJobId = st.nJobId;     // 20261018 ZJH 下一拍判「作业号变了」用
    // 20261018 ZJH ⑤ 出命令：读成了、没有在途的
    if (bReadOk && !m_bInFlight) decide(st, nNow);
    // 20261018 ZJH ⑥ 写输出
    writeOutputs(st, nNow, bReadOk);
}

// 20261018 ZJH 读全部接了的输入并去抖（第一次读成那一拍定基准）；有一根读不到返回假
bool LineIoControl::readInputs(qint64 nNow) {
    // 20261018 ZJH 先全部读进临时表，全成了才落到各根上（一根读不到，这一拍的电平都不动）
    QVector<InputLine*> vecAll;   // 20261018 ZJH 接了的输入
    for (InputLine* p : {&m_inSingle, &m_inPrepare, &m_inReset, &m_inStartCont, &m_inStop}) {   // 20261018 ZJH 五根命令输入
        if (p->nLine >= 0) vecAll.append(p);   // 20261018 ZJH 接了才读
    }
    for (InputLine& in : m_vecBits) {          // 20261018 ZJH 再加配方号位
        if (in.nLine >= 0) vecAll.append(&in);   // 20261018 ZJH 接了才读
    }
    QVector<bool> vecVal(vecAll.size(), false);   // 20261018 ZJH 这一拍读到的
    for (int i = 0; i < vecAll.size(); ++i) {     // 20261018 ZJH 逐根读进临时表
        bool bOn = false;   // 20261018 ZJH 电平
        QString strErr;     // 20261018 ZJH 读不到的原因
        if (!m_pDevice->readInput(vecAll[i]->nLine, &bOn, &strErr)) {   // 20261018 ZJH 读这一根；读不到：
            setLink(false, strErr);   // 20261018 ZJH 记断开
            if (m_nReadFailSince < 0) m_nReadFailSince = nNow;   // 20261018 ZJH Q13e 评审 B-M6：记下从哪一刻起读不到
            return false;             // 20261018 ZJH 这一拍什么都不做
        }
        vecVal[i] = bOn;   // 20261018 ZJH 先记进临时表
    }
    for (int i = 0; i < vecAll.size(); ++i) {   // 20261018 ZJH 全读成了：逐根落电平、去抖
        InputLine& in = *vecAll[i];   // 20261018 ZJH 这一根
        if (!m_bBaselined) {          // 20261018 ZJH 起来之后第一次读成
            // 20261018 ZJH 第一次读成：读到什么就是什么（不去抖——否则起来时就是 1 的输入去抖完会被当成上升沿）
            in.bRaw = vecVal[i];
            in.nRawSince = nNow;     // 20261018 ZJH 稳定时长从此刻起算
            in.bLevel = vecVal[i];   // 20261018 ZJH 去抖后的电平直接取读到的
            in.bProcessed = vecVal[i];   // 20261018 ZJH 已经是 1 的沿输入要先回 0 才算（同控制块的「遗留命令」口径）
            continue;                // 20261018 ZJH 基准拍这一根到此为止（不走下面的去抖）
        }
        if (vecVal[i] != in.bRaw) {   // 20261018 ZJH 原始电平变了：从这一刻起算稳定时长
            in.bRaw = vecVal[i];      // 20261018 ZJH 新的原始电平
            in.nRawSince = nNow;      // 20261018 ZJH 稳定时长重新起算
        }
        if (nNow - in.nRawSince >= m_opt.nDebounceMs) in.bLevel = in.bRaw;   // 20261018 ZJH 稳定够久才算（去抖 0 = 读到就算）
    }
    if (!m_bBaselined) {   // 20261018 ZJH 这一拍就是基准拍
        m_bSingleBlocked = m_inSingle.nLine >= 0 && m_inSingle.bLevel;   // 20261018 ZJH 单次运行（电平）起来时就是 1：等它回 0
        m_bBaselined = true;   // 20261018 ZJH 基准定了：之后的拍照常判
    }
    m_nReadFailSince = -1;   // 20261018 ZJH Q13e 评审 B-M6：读得到了
    return true;   // 20261018 ZJH 读成了（写的通断在 writeOutputs 里一并定）
}

// 20261018 ZJH 收在途命令的结果：成了清锁存；没成置锁存、记日志、报原因
void LineIoControl::collectDone() {
    if (!m_bInFlight) return;   // 20261018 ZJH 没有在途的
    LineResult res;             // 20261018 ZJH 回来的结果
    {
        QMutexLocker lock(&m_pBox->mutex);   // 20261018 ZJH 与执行器回调互斥
        if (!m_pBox->bReady || m_pBox->nWantId != m_nSeq) return;   // 20261018 ZJH 还没回
        res = m_pBox->result;     // 20261018 ZJH 拷出来（锁外用）
        m_pBox->bReady = false;   // 20261018 ZJH 取走
    }
    m_bInFlight = false;   // 20261018 ZJH 不在途了
    m_bInFlightA.store(false);   // 20261018 ZJH 跨线程镜像跟上
    if (res.bOk) {   // 20261018 ZJH 做成了
        // 20261018 ZJH 设计 R3：下一条 IO 命令做成了就清锁存
        m_bLatched = false;
        m_bLatchedA.store(false);   // 20261018 ZJH 跨线程镜像跟上
        return;                     // 20261018 ZJH 做成了到此为止
    }
    // 20261018 ZJH Q13e 评审 B-I2：已经在目标状态的不算没做成——没在跑时的停止、连续运行中再启动连续（PLC 常「保险起见先停一次」，
    // 锁存会让 Error 无端置 1）。按此刻推来的状态判（运行时拒的时候产线就是这个状态）
    // 20261029 ZJH 审核 A2-11：界面接管期间回「界面已接管」（0x2403）的也照此算做成——line-io.md §5 已写明这一例外（与 §3 同口径）
    LineIoStatus stNow;   // 20261018 ZJH 此刻的产线状态
    {
        QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与 setStatus 互斥
        stNow = m_status;              // 20261018 ZJH 拷一份
    }
    const bool bAlready = (m_eInFlight == LineCommand::Stop && !stNow.bRunning)                                     // 20261018 ZJH 没在跑：停止已达成
                          || (m_eInFlight == LineCommand::StartContinuous && stNow.bRunning && !stNow.bSingle);   // 20261018 ZJH 已在连续运行：启动已达成
    if (bAlready) {   // 20261018 ZJH 当做成：清锁存，只记一句日志
        m_bLatched = false;
        m_bLatchedA.store(false);   // 20261018 ZJH 跨线程镜像跟上
        QZ_LOGI("IO控制线", QStringLiteral("%1：产线已在目标状态，当做成（%2）").arg(lineCommandName(m_eInFlight), res.strWhy));   // 20261018 ZJH 留痕
        return;   // 20261018 ZJH 到此为止
    }
    // 20261018 ZJH 没做成：锁存 Error、报原因（IO 线没有错误码，原因进报警台账）
    m_bLatched = true;
    m_bLatchedA.store(true);   // 20261018 ZJH 跨线程镜像跟上
    // 20261018 ZJH 日志：命令名、错误码（4 位十六进制）、原因
    QZ_LOGW("IO控制线", QStringLiteral("%1 没做成（0x%2）：%3").arg(lineCommandName(m_eInFlight)).arg(res.nError, 4, 16, QLatin1Char('0')).arg(res.strWhy));
    if (m_fnFailed) m_fnFailed(m_eInFlight, res.strWhy);   // 20261018 ZJH 通知组合根（进报警台账）
}

// 20261018 ZJH 出命令（空闲、读成了的一拍）：沿输入按优先级挑最多一条，没有沿命令时才看单次运行的电平
void LineIoControl::decide(const LineIoStatus& st, qint64 nNow) {
    // 20261018 ZJH 沿输入：此刻为 1、上一次空闲时处理过的为 0 = 上升沿。四根都要过一遍（处理过的电平都更新），所以先算完再挑
    const auto rise = [](InputLine& in) {
        if (in.nLine < 0) return false;          // 20261018 ZJH 没接
        const bool b = in.bLevel && !in.bProcessed;   // 20261018 ZJH 上升沿：此刻 1、上次处理过的是 0
        in.bProcessed = in.bLevel;               // 20261018 ZJH 这一次处理过了
        return b;                                // 20261018 ZJH 这一拍有没有上升沿
    };
    const bool bStop = rise(m_inStop);             // 20261018 ZJH 停止的沿
    const bool bReset = rise(m_inReset);           // 20261018 ZJH 复位的沿
    const bool bPrepare = rise(m_inPrepare);       // 20261018 ZJH 准备配方的沿
    const bool bStartCont = rise(m_inStartCont);   // 20261018 ZJH 启动连续运行的沿
    if (m_inSingle.nLine >= 0 && !m_inSingle.bLevel) m_bSingleBlocked = false;   // 20261018 ZJH 起来时就是 1 的单次运行回过 0 了
    // 20261018 ZJH 设计 R2：几根同时只做优先级最高的一条（停止 > 复位 > 准备配方 > 启动连续 > 单次运行），其余的丢——要再做先回 0 再置 1
    if (bStop) return submit(LineCommand::Stop, LineArgs{}, nNow);     // 20261018 ZJH 停止：优先级最高
    if (bReset) return submit(LineCommand::Reset, LineArgs{}, nNow);   // 20261018 ZJH 其次：复位
    if (bPrepare) {   // 20261018 ZJH 第三：准备配方
        const int nNo = recipeNo();   // 20261018 ZJH 那一拍的号位
        // 20261018 ZJH 配方号从 1 起：号位全 0 多半是 PLC 没设号——本地拒（不交给运行时：那边找不到号会先重扫一次方案目录）
        if (nNo == 0) return refuseLocal(LineCommand::PrepareRecipe, QCoreApplication::translate("LineIoControl", "准备配方的号位全是 0：配方号从 1 起"), nNow);
        LineArgs args;   // 20261018 ZJH 准备配方的参数
        args.bRecipeIdInUse = true;   // 20261018 ZJH 带号
        args.nRecipeId = nNo;         // 20261018 ZJH 号 = 号位的位值
        return submit(LineCommand::PrepareRecipe, args, nNow);   // 20261018 ZJH 交出去
    }
    if (bStartCont) return submit(LineCommand::StartContinuous, LineArgs{}, nNow);   // 20261018 ZJH 第四：启动连续运行
    // 20261018 ZJH 单次运行（电平）：为 1、不是起来时就挂着的、线上的 Ready 已经是 1（PLC 看得到这一单之前 Ready 回过 1）、此刻仍该就绪
    if (m_inSingle.nLine >= 0 && m_inSingle.bLevel && !m_bSingleBlocked && m_bReadyOnWire && readyNow(st, nNow)) {
        m_bResultState = false;   // 20261018 ZJH 这一单还在处理：ResultState / OK 先落（与 Ready 一起落给 PLC 看）
        m_bOkOut = false;         // 20261018 ZJH OK 同落
        submit(LineCommand::StartSingleJob, LineArgs{}, nNow);   // 20261018 ZJH 交出一单单次运行
    }
}

// 20261018 ZJH 交一条命令给执行器：记受理时刻（开拉低期）、置在途、换新序号；完成回调只写交接箱（不碰本对象）
void LineIoControl::submit(LineCommand eCmd, const LineArgs& args, qint64 nNow) {
    m_nAcceptedAt = nNow;   // 20261018 ZJH 受理：Ready 从这一刻起至少拉低 readyLowMs
    if (!m_fnExecute) {     // 20261018 ZJH 没接执行器（组合根漏接）：当没做成
        refuseLocal(eCmd, QCoreApplication::translate("LineIoControl", "IO 控制线没有接上产线运行时"), nNow);   // 20261018 ZJH 按本地拒处理
        return;             // 20261018 ZJH 不在途
    }
    m_bInFlight = true;    // 20261018 ZJH 在途
    m_bInFlightA.store(true);   // 20261018 ZJH 跨线程镜像跟上
    m_eInFlight = eCmd;         // 20261018 ZJH 记下是哪一条（没做成时日志与报警报它的名字）
    const quint64 nId = ++m_nSeq;   // 20261018 ZJH 这一条的序号
    std::shared_ptr<ResultBox> pBox = m_pBox;   // 20261018 ZJH 回调捕箱子（共享），不捕 this
    {
        QMutexLocker lock(&pBox->mutex);   // 20261018 ZJH 与回调互斥
        pBox->nWantId = nId;               // 20261018 ZJH 只等这一条
        pBox->bReady = false;              // 20261018 ZJH 清掉旧的
    }
    m_fnExecute(eCmd, args, [pBox, nId](const LineResult& res) {   // 20261018 ZJH 交给执行器；完成回调在任意线程上
        QMutexLocker lock(&pBox->mutex);   // 20261018 ZJH 与轮询线程互斥
        if (pBox->nWantId != nId) return;   // 20261018 ZJH 已作废（重起过）
        pBox->result = res;                // 20261018 ZJH 放进结果
        pBox->bReady = true;               // 20261018 ZJH 轮询线程下一拍取走
    });
}

// 20261018 ZJH 本地拒（不交出去）：照样开拉低期、锁存 Error、记日志、报原因
void LineIoControl::refuseLocal(LineCommand eCmd, const QString& strWhy, qint64 nNow) {
    m_nAcceptedAt = nNow;   // 20261018 ZJH 同受理：Ready 照样落一下（PLC 按「等 Ready 落、等 Ready 回、看 Error」写，不落它就一直等）
    m_bLatched = true;      // 20261018 ZJH 锁存 Error
    m_bLatchedA.store(true);   // 20261018 ZJH 跨线程镜像跟上
    QZ_LOGW("IO控制线", QStringLiteral("%1 没做：%2").arg(lineCommandName(eCmd), strWhy));   // 20261018 ZJH 日志：命令名与原因
    if (m_fnFailed) m_fnFailed(eCmd, strWhy);   // 20261018 ZJH 通知组合根（进报警台账）
}

// 20261018 ZJH Q13e 评审 A-I4 / A-I5：拉低期的长度——去抖之后的电平要晚 debounceMs 才落（PLC 撤了输入、视觉还当它按着，会多跑一单），
// 所以加上去抖；至少一拍（readyLowMs 设 0 时本地拒的命令也落得下一拍 Ready）
int LineIoControl::lowWindowMs() const {
    return std::max(m_opt.nReadyLowMs + m_opt.nDebounceMs, m_opt.nPollMs);   // 20261018 ZJH 两者都已钳过，相加不溢出
}

// 20261018 ZJH 还在受理之后的拉低期里（没受理过 = 不在）
bool LineIoControl::inLowWindow(qint64 nNow) const {
    return m_nAcceptedAt >= 0 && nNow - m_nAcceptedAt < lowWindowMs();   // 20261018 ZJH 受理过、还没满拉低期
}

// 20261018 ZJH Q13e 评审 B-M6：输入连续读不到超过 max(100 ms, 3 拍)——PLC 下的命令一律没人看，Ready 要落下（瞬时失败不算，免得 Ready 闪一下被当成受理）
bool LineIoControl::readStale(qint64 nNow) const {
    return m_nReadFailSince >= 0 && nNow - m_nReadFailSince >= std::max(kReadStaleMinMs, 3 * m_opt.nPollMs);   // 20261018 ZJH 读不到够久
}

// 20261018 ZJH Ready 此刻该不该为 1（写失败由 writeOutputs 另算）
bool LineIoControl::readyNow(const LineIoStatus& st, qint64 nNow) const {
    // 20261018 ZJH 设计 R3：产线就绪位 且 没有在途命令 且 过了拉低期；Q13e 评审 A-I3：起来后第一次读成输入之前不就绪
    //（不然 PLC 这时置的命令在定基准那一拍被当成遗留吞掉）；B-M6：输入久读不到不就绪
    return st.bReady && !m_bInFlight && !inLowWindow(nNow) && m_bBaselined && !readStale(nNow);
}

// 20261018 ZJH 一条结果 → ResultState、OK、Result0…n 该写的值；bResultLinesOnly 时只刷结果线（ResultState / OK 不动）
void LineIoControl::applyRecord(const LineResultRecord& rec, bool bResultLinesOnly) {
    if (!bResultLinesOnly) {   // 20261018 ZJH Q13e 评审 A-M5：单次运行处理中才到的旧作业记录不把 ResultState / OK 拉回 1
        m_bResultState = rec.eState == LineResultState::Completed;          // 20261018 ZJH 已完成才是 1（中止、失败 = 0）
        m_bOkOut = m_bResultState && rec.nJudge == linejudge::kOk;          // 20261018 ZJH 已完成且判定 OK
    }
    for (int k = 0; k < m_vecResultOut.size(); ++k) {   // 20261018 ZJH 第 k 根结果线 = 结果区清单里 BOOL 第 k 位
        bool bOn = false;   // 20261018 ZJH BOOL 第 k 位：有效且为真才是 1（没算到、不在清单里 = 0）
        for (const ExposedValue& v : rec.vecValues) {   // 20261018 ZJH 在这条结果的值里找
            if (v.eType != ExposeType::Bool || v.nSlot != k) continue;   // 20261018 ZJH 不是 BOOL 第 k 位：跳过
            bOn = (v.nFlags & exposeflag::kValid) != 0 && v.value.toBool();   // 20261018 ZJH 有效且为真
            break;   // 20261018 ZJH 找到了（位号不重）
        }
        m_vecResultOut[k] = bOn;   // 20261018 ZJH 这根该写的值
    }
}

// 20261018 ZJH 结果线、ResultState、OK 该写的值全清 0
void LineIoControl::clearResults() {
    m_bResultState = false;   // 20261018 ZJH 设计 R3：接管、停机、未装配时清零
    m_bOkOut = false;         // 20261018 ZJH OK 清 0
    m_vecResultOut.fill(false);   // 20261018 ZJH 结果线全清 0
}

// 20261018 ZJH 写一根输出：没接 / 没变返回真、不写；写失败把它记成「不知道」（下一拍必写）、返回假
bool LineIoControl::put(int nLine, bool bOn, QString* pErr) {
    if (nLine < 0) return true;   // 20261018 ZJH 没接
    const auto it = m_hashWritten.constFind(nLine);   // 20261018 ZJH 线上此刻的值（不在 = 不知道）
    if (it != m_hashWritten.constEnd() && it.value() == bOn) return true;   // 20261018 ZJH 没变：不写
    if (!m_pDevice->writeOutput(nLine, bOn, pErr)) {   // 20261018 ZJH 写；写失败：
        m_hashWritten.remove(nLine);   // 20261018 ZJH 写没写进不知道：下一拍必写
        return false;                  // 20261018 ZJH 这一根没写成
    }
    m_hashWritten.insert(nLine, bOn);   // 20261018 ZJH 记下线上的值
    return true;                        // 20261018 ZJH 写成了
}

// 20261018 ZJH 按写序写变了的输出；Ready 由 1 落 0 时最先写，升起 / 不变时最后写（前面有写失败就不升起），并记断开
void LineIoControl::writeOutputs(const LineIoStatus& st, qint64 nNow, bool bReadOk) {
    bool bFailed = false;   // 20261018 ZJH 这一拍有没有写失败
    QString strErr;         // 20261018 ZJH 最近一次写失败的原因
    const bool bReadyTarget = readyNow(st, nNow);   // 20261018 ZJH 这一拍 Ready 该是几
    // 20261018 ZJH Q13e 评审 A-I1：Ready 要由 1 落 0（线上是 1，或写没写进不知道）——最先写：结果线、ResultState / OK 要变的这一拍，
    // 先清结果再落 Ready 会让 PLC 看到「Ready = 1、ResultState = 0」，把刚做完的那一单读成没完成。落不下来：这一拍别的线一律不动
    const bool bReadyMaybeHigh = !m_hashWritten.contains(m_map.nReady) || m_hashWritten.value(m_map.nReady);   // 20261018 ZJH 线上可能是 1
    if (!bReadyTarget && bReadyMaybeHigh) {
        QString strOne;   // 20261018 ZJH 落不下来的原因
        if (!put(m_map.nReady, false, &strOne)) {   // 20261018 ZJH 先落 Ready；写不进：
            m_bReadyOnWire = false;    // 20261018 ZJH 线上的 Ready 不知道：当 0（不凭它受理单次运行）
            setLink(false, strOne);    // 20261018 ZJH 记断开
            return;                    // 20261018 ZJH 别的线下一拍再写
        }
    }
    const auto write = [&](int nLine, bool bOn) {   // 20261018 ZJH 写一根并汇总失败
        QString strOne;   // 20261018 ZJH 这一根的失败原因
        if (!put(nLine, bOn, &strOne)) {   // 20261018 ZJH 这一根写失败
            bFailed = true;    // 20261018 ZJH 记下这一拍有失败
            strErr = strOne;   // 20261018 ZJH 留最近的原因
        }
    };
    // 20261018 ZJH 写序：结果线 → ResultState / OK → Error → 忙 / 运行中 → Ready
    for (int k = 0; k < m_map.vecResults.size(); ++k) write(m_map.vecResults[k], m_vecResultOut.value(k, false));   // 20261018 ZJH 先写结果线
    write(m_map.nResultState, m_bResultState);   // 20261018 ZJH 再写 ResultState
    write(m_map.nOk, m_bOkOut);                   // 20261018 ZJH OK（与 ResultState 同一档）
    write(m_map.nError, st.bError || m_bLatched);                 // 20261018 ZJH 出错态，或上一条 IO 命令没做成
    write(m_map.nBusy, m_bInFlight || inLowWindow(nNow));         // 20261018 ZJH 有命令在途或在拉低期
    write(m_map.nRunning, st.bRunning);                           // 20261018 ZJH 连续或单次运行中
    // 20261018 ZJH Ready 最后写；前面有写失败就不升起——PLC 看到 Ready 回 1 时结果一定写好了。Q13e 评审 B-M4：已经是 1 的不拉低
    //（瞬时写失败在线上就是一个假的落沿，按 Ready 上升沿数单的 PLC 会多数一单）
    const bool bReady = bReadyTarget && (m_bReadyOnWire || !bFailed);
    write(m_map.nReady, bReady);   // 20261018 ZJH 最后写 Ready
    m_bReadyOnWire = m_hashWritten.value(m_map.nReady, false);   // 20261018 ZJH 线上此刻的 Ready（写失败 = 不知道 = 当 0）
    if (bFailed) setLink(false, strErr);    // 20261018 ZJH 写失败：断开
    else if (bReadOk) setLink(true, QString());   // 20261018 ZJH 读写都成：通着
}

// 20261018 ZJH 记通断：恢复时记一句；失败存原文给界面、限频写日志
void LineIoControl::setLink(bool bOk, const QString& strMsg) {
    const bool bWas = m_bLinkOk.exchange(bOk);   // 20261018 ZJH 换通断
    if (bOk) {   // 20261018 ZJH 通着
        // 20261018 ZJH 刚从断开恢复（之前记过失败日志）：记一句恢复
        if (!bWas && m_nLinkFailLogged > 0) QZ_LOGI("IO控制线", QStringLiteral("设备 %1 读写恢复").arg(m_pDevice->name()));
        m_nLinkFailLogged = 0;   // 20261018 ZJH 下一串失败重新计
        return;                  // 20261018 ZJH 通着到此为止
    }
    {
        QMutexLocker lock(&m_mutex);   // 20261018 ZJH 与 linkError 互斥
        m_strLinkErr = strMsg;   // 20261018 ZJH 界面 tooltip
    }
    // 20261018 ZJH 限频：前几条都记，之后每若干条记一条
    if (m_nLinkFailLogged < kLinkLogBurst || m_nLinkFailLogged % kLinkLogEvery == 0) {
        QZ_LOGW("IO控制线", QStringLiteral("设备 %1 读写失败：%2").arg(m_pDevice->name(), strMsg));   // 20261018 ZJH 点名设备与原文
    }
    ++m_nLinkFailLogged;   // 20261018 ZJH 连续失败计数加 1
}

// 20261018 ZJH Q13e 评审 B-I6：见头文件（服务推状态时调；与运行时的状态位同一口径）
LineIoStatus lineIoStatusOf(LineState eState, quint16 nStatusBits, bool bTakenOver, quint32 nJobId) {
    LineIoStatus st;   // 20261018 ZJH 换算结果
    st.bReady = (nStatusBits & linebits::kReady) != 0;   // 20261018 ZJH 就绪、不忙、没被接管（运行时的就绪位已含这三条）
    st.bError = eState == LineState::Error;              // 20261018 ZJH 出错态
    st.bRunning = eState == LineState::Running || eState == LineState::SingleExecution;   // 20261018 ZJH 连续或单次运行中
    st.bSingle = eState == LineState::SingleExecution;   // 20261018 ZJH 单次运行中
    // 20261018 ZJH 设计 R3：接管、停机、未装配（卸载）、启动中——结果线、ResultState、OK 清零
    st.bClearResults = bTakenOver || eState == LineState::Halted || eState == LineState::Initialized || eState == LineState::Preoperational;
    st.nJobId = nJobId;   // 20261018 ZJH 作业号原样带上
    return st;            // 20261018 ZJH 交回
}

// 20261018 ZJH 号位拼成配方号（Bit0 最低；全 0 = 0）
int LineIoControl::recipeNo() const {
    int nNo = 0;   // 20261018 ZJH 号 = 位值（Bit0 最低）
    for (int i = 0; i < m_vecBits.size(); ++i) {   // 20261018 ZJH 第 i 根号位 = 第 i 位
        if (m_vecBits[i].nLine >= 0 && m_vecBits[i].bLevel) nNo |= (1 << i);   // 20261018 ZJH 这一位为 1：置位
    }
    return nNo;   // 20261018 ZJH 0 = 号位全 0（调用方本地拒）
}

}   // namespace quartz::vision
