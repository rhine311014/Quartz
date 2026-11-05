#include "AcqSequenceRunner.h"
#include "Clock.h"               // foundation::nowUs：主机单调时钟（与帧时刻同源）
#include "CrashGuard.h"          // 20261014 ZJH 评审 A-M2：通道线程跑厂商插件代码，装崩溃守卫
#include "SolutionAssembler.h"   // 产线设备访问
#include "IoDevice.h"            // 光源读写

#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译
#include <QElapsedTimer>   // 20261014 ZJH 等控制锁的计时
#include <QThread>            // 20261014 ZJH 延时尾段让出 CPU
#include <QVariant>   // 20261014 ZJH 读参数的值
#include <algorithm>   // 20261014 ZJH std::min / std::max
#include <chrono>   // 20261014 ZJH 条件变量等待的时长
#include <climits>   // 20261014 ZJH LLONG_MAX：不设整次截止
#include <condition_variable>   // 20261014 ZJH 屏障、延时、收尾的等待
#include <memory>    // 20261014 ZJH 评审 A-M1：共享状态用 shared_ptr
#include <utility>   // 20261014 ZJH std::as_const

namespace quartz::app {   // 20261014 ZJH 应用层（装配器、端口都在这一层）

namespace {   // 20261014 ZJH 本文件私有：共享状态、通道执行、回滚

constexpr int s_nSliceMs = 50;          // 20261014 ZJH 等待分片上限（S-RT-02：每片之间看停止 / 放开）
constexpr qint64 s_nSpinTailUs = 16000;  // 20261014 ZJH 延时最后 16 ms 让出 CPU 空转（Windows 小睡按系统时钟一跳，直接睡会多睡十几毫秒）

// 20261014 ZJH 写原因（调用方要才写）
void setErr(QString* pErr, const QString& strText) {
    if (pErr) *pErr = strText;   // 20261014 ZJH 写
}

// 20261014 ZJH 一条回滚项：参数或光源的原值与序列写的值（评审 A-M4 起挪到头文件，补写表要存它）
using UndoItem = AcqUndoItem;

// 20261014 ZJH 一次执行里各通道共享的状态：放开标志、屏障会合计数、收尾计数（都在 mutex 下）
struct RunShared {
    std::mutex              mutex;                // 护下面全部
    std::condition_variable cond;                 // 屏障、延时、收尾都在它上面等
    bool                    bHalt = false;        // 已放开（有通道失败 / 被停 / 截止）
    QString                 strHaltWhy;           // 第一个放开的原因
    std::atomic<bool>       bHaltFlag{false};     // bHalt 的无锁镜像（交给设备调用当停止标志、延时尾段自旋看它）
    QMap<QString, int>      mapParticipants;      // 屏障名 → 含它的通道数
    QMap<QString, QVector<int>> mapArrived;       // 屏障名 → 第 k 次会合已到的通道数
    int                     nLanesLeft = 0;       // 还没收尾的通道数

    // 20261014 ZJH 放开全部等待（只记第一个原因）
    void halt(const QString& strWhy) {
        std::lock_guard<std::mutex> lk(mutex);    // 20261014 ZJH 进锁
        if (!bHalt) { bHalt = true; strHaltWhy = strWhy; bHaltFlag.store(true); }   // 20261014 ZJH 只记第一个原因；无锁镜像同步置位（设备调用与延时尾段看它）
        cond.notify_all();                        // 20261014 ZJH 叫醒全部等待
    }
};

// 20261014 ZJH 一条要执行的通道（序列里的，或给基本相机补的）
struct LaneJob {
    vision::AcqLane lane;      // 通道
    int             nLane = 0;  // 序列里的通道下标（基本通道 = -1）
};

// 20261014 ZJH 一条通道的产出（各写各的槽，收尾计数之后主线程读）
struct LaneOut {
    QVector<AcqImageResult> vecImages;   // 本通道的图
    QString                 strFail;     // 本通道自己失败的原因（空 = 没失败；被别人放开不算）
    QVector<UndoItem>       vecUndo;     // 本通道记下的回滚项（按写入先后；全部通道收尾之后逆序回放）
};

// 20261014 ZJH 评审 A-I2：回滚的收场条件——总预算到了、或被停 / 外部收场（端口关门）时，剩下的每项只试一片（锁忙不等）。
// 断线重连本来就按回放副本把值写回，停下来时放弃锁忙的回滚是安全的；没回成的进失败表与补写表
struct RollbackBudget {
    qint64                   nDeadlineUs = 0;     // 预算到这一刻
    const std::atomic<bool>* pStop = nullptr;     // 被停
    const AcqHaltFn*         pHalt = nullptr;     // 外部收场条件（端口关门）
    bool quick() const {                          // 现在要不要只试一片
        if (foundation::nowUs() > nDeadlineUs) return true;    // 预算用完
        if (pStop && pStop->load()) return true;              // 被停
        return pHalt && *pHalt && (*pHalt)();                 // 外部收场
    }
};

// 20261014 ZJH 回滚失败的说法
QString undoFailText(const UndoItem& u, const QString& strWhy) {
    return u.bLight ? QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1 光源通道 %2 回不到 %3：%4").arg(u.strDevice).arg(u.nChannel).arg(u.nOldLevel).arg(strWhy)   // 20261014 ZJH 光源：「IO1 光源通道 0 回不到 0：原因」
                    : QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 的 %2 回不到 %3：%4").arg(u.strDevice, u.strKey, u.strOld, strWhy);   // 20261014 ZJH 参数：「相机 Cam1 的 ExposureTime 回不到 3000：原因」
}

// 20261014 ZJH 写回一项的原值（预算内锁忙照常按片重试；收场时只试一片）。成功返回真，失败写 *pWhy
bool restoreOne(IAcqDevices* pDev, const UndoItem& u, const RollbackBudget& budget, QString* pWhy) {
    const std::atomic<bool> bQuick{budget.quick()};                            // 20261014 ZJH 只试一片 = 交给设备访问的停止标志为真
    return u.bLight ? pDev->writeLight(u.strDevice, u.nChannel, u.nOldLevel, pWhy)   // 20261014 ZJH 光源：插件直调，不等锁
                    : pDev->writeParam(u.strDevice, u.strKey, u.strOld, bQuick, pWhy);   // 20261014 ZJH 参数：经控制锁写，收场时只试一片
}

// 20261014 ZJH 逆序回放一条通道的回滚项。失败的点名进 *pErrs、原样进 *pFailed（等下一次开跑前补写）
void rollbackUndo(IAcqDevices* pDev, const QVector<UndoItem>& vecUndo, const RollbackBudget& budget, QStringList* pErrs, QVector<UndoItem>* pFailed) {
    for (int k = static_cast<int>(vecUndo.size()) - 1; k >= 0; --k) {          // 20261014 ZJH 逆序
        const UndoItem& u = vecUndo[k];                                        // 20261014 ZJH 回滚项
        QString strWhy;                                                        // 20261014 ZJH 回滚失败原因
        if (!restoreOne(pDev, u, budget, &strWhy)) {                           // 20261014 ZJH 没回成
            *pErrs << undoFailText(u, strWhy);                                 // 20261014 ZJH 点名
            *pFailed << u;                                                     // 20261014 ZJH 留着补写
        }
    }
}

// 20261014 ZJH 基本通道的称呼
QString basicLabel(const QString& strCamera) {
    return QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1（序列里没有它的通道，按基本拍一张）").arg(strCamera);   // 20261014 ZJH 「相机 Cam2（序列里没有它的通道，按基本拍一张）」
}

// 20261014 ZJH 动作称呼（基本通道另称）
QString actLabel(const LaneJob& job, int nAct) {
    if (job.nLane < 0) return basicLabel(job.lane.strDevice);                // 20261014 ZJH 基本通道只有一张
    return vision::acqActionLabel(job.nLane, job.lane, nAct);                // 20261014 ZJH 序列通道
}

// 20261014 ZJH 延时：条件变量等到剩 16 ms，再让出 CPU 空转到点；被放开返回假
bool delayFor(RunShared& sh, int nMs) {
    const qint64 nUntilUs = foundation::nowUs() + static_cast<qint64>(nMs) * 1000;   // 20261014 ZJH 到点时刻
    {
        std::unique_lock<std::mutex> lk(sh.mutex);                                   // 20261014 ZJH 在共享条件变量上等，放开时立刻醒
        while (!sh.bHalt) {   // 20261014 ZJH 没被放开就一片一片等
            const qint64 nLeftUs = nUntilUs - foundation::nowUs();                   // 20261014 ZJH 还剩多久
            if (nLeftUs <= s_nSpinTailUs) break;                                     // 20261014 ZJH 进尾段
            const qint64 nWaitUs = std::min<qint64>(nLeftUs - s_nSpinTailUs, static_cast<qint64>(s_nSliceMs) * 1000);   // 20261014 ZJH 一片
            sh.cond.wait_for(lk, std::chrono::microseconds(nWaitUs));   // 20261014 ZJH 等一片（放开时 notify_all 立刻醒）
        }
        if (sh.bHalt) return false;                                                  // 20261014 ZJH 被放开
    }
    while (foundation::nowUs() < nUntilUs) {                                         // 20261014 ZJH 尾段让出 CPU 空转
        if (sh.bHaltFlag.load()) return false;                                       // 20261014 ZJH 被放开
        QThread::yieldCurrentThread();   // 20261014 ZJH 让出 CPU（不睡：小睡按系统时钟一跳会多睡十几毫秒）
    }
    return true;                                                                     // 20261014 ZJH 到点
}

// 20261014 ZJH 屏障：第 nGen 次会合（从 0 起）。到齐返回真；被放开返回假
bool arriveBarrier(RunShared& sh, const QString& strName, int nGen) {
    std::unique_lock<std::mutex> lk(sh.mutex);                                // 20261014 ZJH 进锁
    QVector<int>& vecGen = sh.mapArrived[strName];                            // 20261014 ZJH 这个屏障名各次会合的到达数
    if (vecGen.size() <= nGen) vecGen.resize(nGen + 1, 0);                    // 20261014 ZJH 第一次有人到这一次
    ++vecGen[nGen];                                                           // 20261014 ZJH 本通道到了
    const int nNeed = sh.mapParticipants.value(strName, 1);                   // 20261014 ZJH 要到齐的通道数
    if (vecGen[nGen] >= nNeed) sh.cond.notify_all();                          // 20261014 ZJH 到齐：叫醒同一次会合的其它通道
    while (sh.mapArrived[strName][nGen] < nNeed) {                            // 20261014 ZJH 没到齐就等（重新取引用：别的通道 resize 会挪内存）
        if (sh.bHalt) return false;                                           // 20261014 ZJH 被放开
        sh.cond.wait_for(lk, std::chrono::milliseconds(s_nSliceMs));          // 20261014 ZJH 一片
    }
    return true;                                                              // 20261014 ZJH 到齐
}

// 20261014 ZJH 跑一条通道（线程池线程上）
void runLane(IAcqDevices* pDev, const AcqRunInput& in, const LaneJob& job, RunShared& sh, LaneOut* pOut) {
    const std::atomic<bool>& bHalt = sh.bHaltFlag;          // 20261014 ZJH 设备调用的停止标志 = 放开
    const vision::AcqLane& lane = job.lane;                 // 20261014 ZJH 通道
    const QString strDev = lane.strDevice;                  // 20261014 ZJH 设备名
    QVector<UndoItem> vecUndo;                              // 20261014 ZJH 回滚栈（逆序回放）
    QString strFail;                                        // 20261014 ZJH 本通道失败原因
    QMap<QString, int> mapBarrierSeen;                      // 20261014 ZJH 屏障名 → 本通道已过几次（第 k 次配第 k 次）

    // 20261014 ZJH 先记原值再写一个参数（bUndo 假 = 排除回滚，不记）
    const auto fnWriteParam = [&](const QString& strKey, const QString& strValue, bool bUndo, QString* pWhy) -> bool {
        if (bUndo) {                                                                   // 20261014 ZJH 要回滚：先拿原值
            UndoItem u;                                                                // 20261014 ZJH 回滚项
            u.strDevice = strDev;   // 20261014 ZJH 哪台相机
            u.strKey = strKey;   // 20261014 ZJH 哪个参数
            QString strReadErr;                                                        // 20261014 ZJH 读不出的原因
            if (!pDev->readParam(strDev, strKey, &u.strOld, bHalt, &strReadErr)) {     // 20261014 ZJH 读不出：用方案值
                if (!in.mapSolutionFeatures.value(strDev).contains(strKey)) {          // 20261014 ZJH 方案里也没有：不改（改了回滚不回去）
                    setErr(pWhy, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "读不出 %1 的原值（%2）、方案里也没有，不改（改了回滚不回去）").arg(strKey, strReadErr));   // 20261014 ZJH 点名参数与读不出的原因
                    return false;   // 20261014 ZJH 不写：本通道失败
                }
                u.strOld = in.mapSolutionFeatures.value(strDev).value(strKey);         // 20261014 ZJH 方案值
            }
            u.strSet = strValue;                                                       // 20261014 ZJH 评审 A-M4：序列写的值（补写前核设备还停在它上面）
            vecUndo << u;                                                              // 20261014 ZJH 先入栈：写失败也回滚一次（写到一半的相机回到原值）
        } else {
            // 20261014 ZJH 评审 B-m2：排除回滚 = 这个值留着——本通道更早记下的同一参数的回滚项作废（参数集或前面写过一次），不然收尾又写回原值
            for (int k = static_cast<int>(vecUndo.size()) - 1; k >= 0; --k) {
                if (!vecUndo[k].bLight && vecUndo[k].strKey == strKey) vecUndo.removeAt(k);   // 20261014 ZJH 同一参数：作废
            }
        }
        return pDev->writeParam(strDev, strKey, strValue, bHalt, pWhy);                // 20261014 ZJH 写
    };

    // 20261014 ZJH ① 参数集：通道开头逐项写入（集名在相机上没有 = 调用方没校验，按失败报）
    if (!lane.strParamSet.isEmpty()) {
        if (!in.mapParamSets.value(strDev).contains(lane.strParamSet)) {               // 20261014 ZJH 集不在
            strFail = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1：参数集「%2」在相机上没有").arg(vision::acqLaneLabel(job.nLane, lane), lane.strParamSet);   // 20261014 ZJH 点名通道与集名（本通道失败）
        } else {
            const QMap<QString, QString> mapSet = in.mapParamSets.value(strDev).value(lane.strParamSet);   // 20261014 ZJH 集
            for (auto it = mapSet.constBegin(); it != mapSet.constEnd() && strFail.isEmpty(); ++it) {     // 20261014 ZJH 逐项（QMap 有序，可复现）
                if (bHalt.load()) break;                                                                    // 20261014 ZJH 被放开：收手
                QString strWhy;                                                                             // 20261014 ZJH 写失败原因
                if (!fnWriteParam(it.key(), it.value(), true, &strWhy)) {   // 20261014 ZJH 集里的每项都记回滚
                    strFail = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1：参数集「%2」写 %3 失败：%4").arg(vision::acqLaneLabel(job.nLane, lane), lane.strParamSet, it.key(), strWhy);   // 20261014 ZJH 点名通道、集、参数与原因；for 条件看到 strFail 非空就停
                }
            }
        }
    }

    // 20261014 ZJH ② 动作按序
    for (int j = 0; j < lane.vecActions.size() && strFail.isEmpty(); ++j) {
        if (bHalt.load()) break;                                               // 20261014 ZJH 被放开：下一个动作前收手
        const vision::AcqAction& a = lane.vecActions[j];                       // 20261014 ZJH 动作
        QString strWhy;                                                        // 20261014 ZJH 失败原因
        bool bOk = true;                                                       // 20261014 ZJH 这个动作成没成
        switch (a.eType) {   // 20261014 ZJH 按种类执行
        case vision::AcqActionType::SetParameter:                              // 20261014 ZJH 写参数
            bOk = fnWriteParam(a.strParam, a.strValue, !a.bNoRollback, &strWhy);   // 20261014 ZJH 标了排除回滚的不记回滚
            break;
        case vision::AcqActionType::SetLight: {                                // 20261014 ZJH 光源：先记原亮度再写
            if (!a.bNoRollback) {   // 20261014 ZJH 要回滚：先读原亮度
                UndoItem u;                                                    // 20261014 ZJH 回滚项
                u.bLight = true;   // 20261014 ZJH 光源项
                u.strDevice = strDev;   // 20261014 ZJH 哪台 IO 设备
                u.nChannel = a.nChannel;   // 20261014 ZJH 哪路光源
                u.nSetLevel = a.nLevel;                                        // 20261014 ZJH 评审 A-M4：序列设的亮度
                bOk = pDev->readLight(strDev, a.nChannel, &u.nOldLevel, &strWhy);   // 20261014 ZJH 读不出就不改（光源没有方案值可退）
                if (bOk) vecUndo << u;                                         // 20261014 ZJH 读到了：记下
            } else {
                // 20261014 ZJH 评审 B-m2：排除回滚的光源同理——同通道更早的回滚项作废
                for (int k = static_cast<int>(vecUndo.size()) - 1; k >= 0; --k) {
                    if (vecUndo[k].bLight && vecUndo[k].nChannel == a.nChannel) vecUndo.removeAt(k);   // 20261014 ZJH 同一通道：作废
                }
            }
            if (bOk) bOk = pDev->writeLight(strDev, a.nChannel, a.nLevel, &strWhy);   // 20261014 ZJH 读到原值（或排除回滚）才写
            break;
        }
        case vision::AcqActionType::Delay:                                     // 20261014 ZJH 延时（被放开算收手，不算本通道失败）
            if (!delayFor(sh, a.nDelayMs)) j = static_cast<int>(lane.vecActions.size());   // 20261014 ZJH 被放开：跳出动作循环
            break;
        case vision::AcqActionType::Barrier: {                                 // 20261014 ZJH 屏障会合
            const int nGen = mapBarrierSeen.value(a.strBarrier, 0);            // 20261014 ZJH 本通道第几次到这个屏障
            mapBarrierSeen[a.strBarrier] = nGen + 1;   // 20261014 ZJH 本通道过这个屏障的次数加一
            if (!arriveBarrier(sh, a.strBarrier, nGen)) j = static_cast<int>(lane.vecActions.size());   // 20261014 ZJH 被放开：收手
            break;
        }
        case vision::AcqActionType::AcquireImage: {                            // 20261014 ZJH 采一张
            AcqImageResult img;                                                // 20261014 ZJH 这张的结果
            img.strCamera = strDev;   // 20261014 ZJH 哪台相机
            img.strImage = a.strImage;   // 20261014 ZJH 哪张图（基本通道为空名）
            if (in.fnBeforeAcquire && !in.fnBeforeAcquire(strDev, a.strImage, &strWhy)) {   // 20261014 ZJH 调用方上膛失败
                bOk = false;   // 20261014 ZJH 原因 fnBeforeAcquire 已写
            } else if (!pDev->trigger(strDev, bHalt, &img.nTrigUs, &strWhy)) {             // 20261014 ZJH 戳失败
                bOk = false;   // 20261014 ZJH 原因 trigger 已写
            } else if (!pDev->waitFrame(strDev, img.nTrigUs, in.nImageTimeoutMs, bHalt, &img.nFrameUs, &strWhy)) {   // 20261014 ZJH 等帧失败（超时 / 被放开）
                bOk = false;   // 20261014 ZJH 原因 waitFrame 已写
            }
            img.bOk = bOk;   // 20261014 ZJH 这张成没成
            img.strErr = strWhy;   // 20261014 ZJH 失败原因（成功为空）
            img.bReleased = !bOk && bHalt.load();                              // 20261014 ZJH 评审 A-M3：失败时整次已被放开 = 连带的
            pOut->vecImages << img;   // 20261014 ZJH 成败都记（端口按图名点名）
            break;
        }
        }
        // 20261014 ZJH 本通道失败（被放开时的失败不算本通道的）
        if (!bOk && !bHalt.load()) strFail = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1：%2").arg(actLabel(job, j), strWhy);
    }
    if (!strFail.isEmpty()) sh.halt(strFail);                                  // 20261014 ZJH 本通道失败：放开全部等待

    // 20261014 ZJH ③ 回滚项交给主线程：全部通道收尾之后才回放（MERLIC「每次执行序列后」重置——光源通道自己先走完就回滚，会在相机拍之前把灯关掉）
    pOut->vecUndo = vecUndo;
    pOut->strFail = strFail;   // 20261014 ZJH 交回
}

}   // namespace

// 20261014 ZJH 缺省设备访问（可空：只用带设备参数的 run）
AcqSequenceRunner::AcqSequenceRunner(IAcqDevices* pDevices) : m_pDevices(pDevices) {
    m_pool.setExpiryTimeout(-1);   // 20261014 ZJH 线程常驻（每拍起线程有几十微秒的代价）
    m_pool.setMaxThreadCount(4);   // 20261014 ZJH 起步 4 条，执行时按通道数加
}

// 20261014 ZJH 析构：等线程池里的任务收完
AcqSequenceRunner::~AcqSequenceRunner() {
    m_pool.waitForDone();   // 20261014 ZJH run 本来就等全部收尾才返回；这里兜底
}

// 20261014 ZJH 执行一次（缺省设备访问）
AcqRunResult AcqSequenceRunner::run(const AcqRunInput& in, const std::atomic<bool>& bStop) {
    return run(m_pDevices, in, bStop);   // 20261014 ZJH 用缺省设备访问
}

// 20261014 ZJH 执行一次（见头文件）：阻塞到全部通道收尾并回滚完
AcqRunResult AcqSequenceRunner::run(IAcqDevices* pDevices, const AcqRunInput& in, const std::atomic<bool>& bStop) {
    AcqRunResult res;                                       // 20261014 ZJH 结果
    const qint64 nStartUs = foundation::nowUs();            // 20261014 ZJH 起点
    if (!pDevices) {                                        // 20261014 ZJH 没有设备访问
        res.strErr = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "执行器没有设备访问");   // 20261014 ZJH 说清楚
        return res;   // 20261014 ZJH 失败
    }
    // 20261014 ZJH 要跑的通道：序列的 + 基本相机各一条（采一张、图像名空）
    QVector<LaneJob> vecJobs;                               // 20261014 ZJH 通道任务
    for (int i = 0; i < in.seq.vecLanes.size(); ++i) vecJobs << LaneJob{in.seq.vecLanes[i], i};   // 20261014 ZJH 序列里的通道，带下标（报错点名用）
    for (const QString& strCam : in.lstBasicCameras) {      // 20261014 ZJH 基本相机
        LaneJob job;                                        // 20261014 ZJH 补一条
        job.nLane = -1;   // 20261014 ZJH -1 = 基本通道
        job.lane.strDevice = strCam;   // 20261014 ZJH 这台相机
        vision::AcqAction a;                                // 20261014 ZJH 采一张、图像名空
        a.eType = vision::AcqActionType::AcquireImage;   // 20261014 ZJH 只有一个采图动作
        job.lane.vecActions << a;   // 20261014 ZJH 收下
        vecJobs << job;   // 20261014 ZJH 加进任务
    }
    if (vecJobs.isEmpty()) {                                // 20261014 ZJH 没有可跑的：成功（什么都不拍）
        res.bOk = true;   // 20261014 ZJH 空执行算成功
        return res;   // 20261014 ZJH 交回
    }
    // 20261014 ZJH 评审 A-M4 / B-m3：上一次没回成的，开跑前补写——设备还停在序列写的值上才补（被人改过就不动，以人为准）；仍不成的照留并报
    {
        QVector<UndoItem> vecPending;                       // 20261014 ZJH 等补写的
        {
            std::lock_guard<std::mutex> lk(m_undoMutex);    // 20261014 ZJH 取出来（补写在锁外做）
            vecPending.swap(m_vecPendingUndo);   // 20261014 ZJH 整表取走（补不上的再放回）
        }
        const RollbackBudget budgetPre{foundation::nowUs() + static_cast<qint64>(kRollbackBudgetMs) * 1000, &bStop, &in.fnHalt};   // 20261014 ZJH 补写也有预算
        QVector<UndoItem> vecStill;                         // 20261014 ZJH 仍没补上的
        for (const UndoItem& u : vecPending) {   // 20261014 ZJH 逐项补
            QString strWhy;                                 // 20261014 ZJH 读 / 写失败原因
            bool bStillOurs = false;                        // 20261014 ZJH 设备此刻还是序列写的值
            if (u.bLight) {   // 20261014 ZJH 光源项：读此刻亮度比对
                int nNow = 0;                               // 20261014 ZJH 此刻亮度
                if (!pDevices->readLight(u.strDevice, u.nChannel, &nNow, &strWhy)) { vecStill << u; res.lstRollbackErrs << undoFailText(u, strWhy); continue; }   // 20261014 ZJH 读不出：留着、报
                bStillOurs = nNow == u.nSetLevel;   // 20261014 ZJH 还是序列设的亮度
            } else {
                QString strNow;                             // 20261014 ZJH 此刻的值
                if (!pDevices->readParam(u.strDevice, u.strKey, &strNow, bStop, &strWhy)) { vecStill << u; res.lstRollbackErrs << undoFailText(u, strWhy); continue; }   // 20261014 ZJH 读不出：留着、报
                bStillOurs = strNow == u.strSet;   // 20261014 ZJH 还是序列写的值（文本比：读写同一口径）
            }
            if (!bStillOurs) continue;                      // 20261014 ZJH 被人改过：以人为准，不补
            if (!restoreOne(pDevices, u, budgetPre, &strWhy)) {   // 20261014 ZJH 补写
                vecStill << u;   // 20261014 ZJH 仍没补上：留着
                res.lstRollbackErrs << undoFailText(u, strWhy);   // 20261014 ZJH 报（端口记错误日志）
            }
        }
        if (!vecStill.isEmpty()) {   // 20261014 ZJH 有没补上的
            std::lock_guard<std::mutex> lk(m_undoMutex);    // 20261014 ZJH 放回去
            m_vecPendingUndo << vecStill;   // 20261014 ZJH 下一次再补
        }
    }
    // 20261014 ZJH 评审 A-M1：共享状态放在共享块里、任务按值持有——最后一条通道解锁之后 run() 返回析构它，原来靠「解锁后立刻销毁互斥量」的实现细节
    const std::shared_ptr<RunShared> pShared = std::make_shared<RunShared>();
    RunShared& sh = *pShared;                               // 20261014 ZJH 共享状态
    sh.nLanesLeft = static_cast<int>(vecJobs.size());   // 20261014 ZJH 收尾计数从通道数倒数
    for (const LaneJob& job : vecJobs) {                    // 20261014 ZJH 屏障参与数：含这个屏障名的通道数
        QStringList lstNames;                               // 20261014 ZJH 本通道出现过的屏障名（去重）
        for (const vision::AcqAction& a : job.lane.vecActions) {   // 20261014 ZJH 本通道的动作
            if (a.eType == vision::AcqActionType::Barrier && !lstNames.contains(a.strBarrier)) lstNames << a.strBarrier;   // 20261014 ZJH 屏障名去重（一条通道过同名屏障几次只算一个参与者）
        }
        for (const QString& strName : lstNames) ++sh.mapParticipants[strName];   // 20261014 ZJH 参与数加一
    }
    QVector<LaneOut> vecOut(vecJobs.size());                // 20261014 ZJH 各通道产出
    {
        // 20261014 ZJH 按在途通道数加线程上限并启动任务——两件事在同一把锁里（评审 A-I3）：通道会在屏障上互等，排队的通道 = 互等到整次截止；
        // 原来锁里只算上限、锁外 start，两个装配工位同时跑序列时算出的上限都不够，交错启动后有通道排队
        std::lock_guard<std::mutex> lk(m_poolMutex);
        const int nInFlight = m_nLanesInFlight.fetch_add(static_cast<int>(vecJobs.size())) + static_cast<int>(vecJobs.size());   // 20261014 ZJH 连上这一次的在途通道数
        if (m_pool.maxThreadCount() < nInFlight) m_pool.setMaxThreadCount(nInFlight);   // 20261014 ZJH 只往大里加
        for (int i = 0; i < vecJobs.size(); ++i) {          // 20261014 ZJH 每条通道一个任务
            IAcqDevices* pDev = pDevices;                   // 20261014 ZJH 设备访问
            const LaneJob* pJob = &vecJobs[i];              // 20261014 ZJH 本通道（run 等全部收尾才返回；任务在减收尾计数之后不再碰它们）
            LaneOut* pOut = &vecOut[i];                     // 20261014 ZJH 本通道产出槽
            const AcqRunInput* pIn = &in;                   // 20261014 ZJH 输入
            std::atomic<int>* pInFlight = &m_nLanesInFlight;   // 20261014 ZJH 在途计数（执行器活得比任务久：析构等线程池收完）
            m_pool.start([pDev, pIn, pJob, pShared, pOut, pInFlight] {   // 20261014 ZJH 共享块按值捕获（shared_ptr），其余是 run 栈上的、run 等收尾才返回
                foundation::CrashGuard::installForCurrentThread();   // 20261014 ZJH 评审 A-M2：这条线程跑厂商插件——装崩溃守卫（幂等）
                runLane(pDev, *pIn, *pJob, *pShared, pOut);  // 20261014 ZJH 跑
                pInFlight->fetch_sub(1);                    // 20261014 ZJH 不在途了
                std::lock_guard<std::mutex> lkDone(pShared->mutex);   // 20261014 ZJH 收尾计数（共享块按值持有，run 返回析构不影响这里）
                --pShared->nLanesLeft;   // 20261014 ZJH 本通道收尾
                pShared->cond.notify_all();   // 20261014 ZJH 叫醒 run 的收尾等待
            });
        }
    }
    // 20261014 ZJH 等全部通道收尾：一片一片等，片间看停止与整次截止（到了就放开全部等待，通道各自回滚后收尾）
    const qint64 nDeadlineUs = in.nTotalTimeoutMs > 0 ? nStartUs + static_cast<qint64>(in.nTotalTimeoutMs) * 1000 : LLONG_MAX;   // 20261014 ZJH 整次截止（≤0 = 不设）
    {
        std::unique_lock<std::mutex> lk(sh.mutex);          // 20261014 ZJH 进锁
        while (sh.nLanesLeft > 0) {   // 20261014 ZJH 还有通道没收尾
            if (!sh.bHalt && (bStop.load() || (in.fnHalt && in.fnHalt()))) {   // 20261014 ZJH 被停（含外部收场条件）
                sh.bHalt = true;   // 20261014 ZJH 放开
                sh.strHaltWhy = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "采集序列「%1」被停").arg(in.seq.strName);   // 20261014 ZJH 原因：被停
                sh.bHaltFlag.store(true);   // 20261014 ZJH 无锁镜像
                sh.cond.notify_all();   // 20261014 ZJH 叫醒全部等待（屏障、延时）
            } else if (!sh.bHalt && foundation::nowUs() > nDeadlineUs) {   // 20261014 ZJH 整次截止
                sh.bHalt = true;   // 20261014 ZJH 放开
                sh.strHaltWhy = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "采集序列「%1」超过整次时限 %2 ms").arg(in.seq.strName).arg(in.nTotalTimeoutMs);   // 20261014 ZJH 原因：超过整次时限
                sh.bHaltFlag.store(true);   // 20261014 ZJH 无锁镜像
                sh.cond.notify_all();   // 20261014 ZJH 叫醒全部等待
            }
            sh.cond.wait_for(lk, std::chrono::milliseconds(s_nSliceMs));   // 20261014 ZJH 等一片（通道收尾时 notify_all 立刻醒）
        }
    }
    // 20261014 ZJH 全部通道收尾之后回滚：逐条通道逆序回放（成败、停止都走）。评审 A-I2：总预算 kRollbackBudgetMs，被停 / 外部收场时每项只试一片
    const RollbackBudget budget{foundation::nowUs() + static_cast<qint64>(kRollbackBudgetMs) * 1000, &bStop, &in.fnHalt};
    QVector<UndoItem> vecFailedUndo;                        // 20261014 ZJH 没回成的（留着下一次开跑前补写）
    for (const LaneOut& o : vecOut) rollbackUndo(pDevices, o.vecUndo, budget, &res.lstRollbackErrs, &vecFailedUndo);   // 20261014 ZJH 逐条通道逆序回放；失败的点名、留着补写
    if (!vecFailedUndo.isEmpty()) {   // 20261014 ZJH 有没回成的
        std::lock_guard<std::mutex> lk(m_undoMutex);        // 20261014 ZJH 进补写表
        m_vecPendingUndo << vecFailedUndo;   // 20261014 ZJH 下一次开跑前补写
    }
    for (const LaneOut& o : vecOut) {                       // 20261014 ZJH 汇总（通道顺序）
        res.vecImages << o.vecImages;   // 20261014 ZJH 按通道顺序收图
    }
    res.bOk = !sh.bHalt;                                    // 20261014 ZJH 没被放开 = 全部走完（通道失败必放开）
    for (const AcqImageResult& img : std::as_const(res.vecImages)) res.bOk = res.bOk && img.bOk;   // 20261014 ZJH 图都要到
    res.strErr = sh.strHaltWhy;                             // 20261014 ZJH 第一个原因
    res.nElapsedUs = foundation::nowUs() - nStartUs;        // 20261014 ZJH 整次耗时
    return res;                                             // 20261014 ZJH 交回
}

// 20261014 ZJH 等补写的回滚项条数（见头文件）
int AcqSequenceRunner::pendingUndoCount() const {
    std::lock_guard<std::mutex> lk(m_undoMutex);            // 20261014 ZJH 进锁
    return static_cast<int>(m_vecPendingUndo.size());       // 20261014 ZJH 条数
}

// ---------------- 执行模板 ----------------

// 20261014 ZJH 从方案取执行模板（见头文件）：序列不可用点名拒
bool acqRunInputOf(const vision::Solution& sol, const QString& strName, AcqRunInput* pOut, QString* pErr, const QMap<QString, int>& mapIoLights) {
    if (!pOut) { setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "pOut 为空")); return false; }   // 20261014 ZJH 防空输出
    const QStringList lstProb = vision::acqSequenceProblemsIn(sol, strName, mapIoLights);   // 20261014 ZJH 没有 / 读不出 / 有问题都在这里（带光源路数）
    if (!lstProb.isEmpty()) {   // 20261014 ZJH 有问题：全部列出、拒
        setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "采集序列「%1」不可用：%2")   // 20261014 ZJH 「采集序列「X」不可用：问题1；问题2」
                         .arg(strName, lstProb.join(QCoreApplication::translate("quartz::app::AcqSequenceRunner", "；"))));   // 20261014 ZJH 分隔号也译
        return false;   // 20261014 ZJH 不可用
    }
    AcqRunInput in;                                                          // 20261014 ZJH 模板
    QString strErr;                                                          // 20261014 ZJH 读序列 / 相机段的原因
    if (!vision::acqSequenceOf(sol, strName, &in.seq, &strErr)) { setErr(pErr, strErr); return false; }   // 20261014 ZJH 上面核过，兜底
    for (auto it = sol.cameras.constBegin(); it != sol.cameras.constEnd(); ++it) {   // 20261014 ZJH 各相机的参数集与方案参数值
        vision::CameraSpec spec;                                             // 20261014 ZJH 相机段
        if (!vision::CameraSpec::fromJson(it.key(), it.value().toObject(), &spec, &strErr)) {   // 20261014 ZJH 相机段读不通（参数集值类型不对等）
            setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1：%2").arg(it.key(), strErr));   // 20261014 ZJH 点名相机
            return false;   // 20261014 ZJH 拒
        }
        if (!spec.mapParamSets.isEmpty()) in.mapParamSets.insert(it.key(), spec.mapParamSets);   // 20261014 ZJH 有参数集才放（执行时按集名取）
        if (!spec.mapFeatures.isEmpty()) in.mapSolutionFeatures.insert(it.key(), spec.mapFeatures);   // 20261014 ZJH 方案参数值（读不出原值时的回滚目标）
    }
    *pOut = in;    // 20261014 ZJH 交回
    return true;   // 20261014 ZJH 成功
}

// ---------------- 产线设备访问 ----------------

// 20261014 ZJH 产线设备访问：控制锁等待至少一片
AssemblerAcqDevices::AssemblerAcqDevices(SolutionAssembler* pAssembler, int nLockWaitMs)
    : m_pAsm(pAssembler), m_nLockWaitMs(std::max(s_nSliceMs, nLockWaitMs)) {}   // 20261014 ZJH 装配器、等锁上限

// 20261014 ZJH 读一个相机参数（锁忙按片再试，看停止）
bool AssemblerAcqDevices::readParam(const QString& strCamera, const QString& strKey, QString* pValue, const std::atomic<bool>& bStop, QString* pErr) {
    QElapsedTimer t;   // 20261014 ZJH 等锁计时
    t.start();   // 20261014 ZJH 开始计时
    while (true) {     // 20261014 ZJH 锁忙就按片再试（同端口 readCameraFeature）
        bool bBusy = false;   // 20261014 ZJH 这次是不是锁忙
        QVariant v;           // 20261014 ZJH 读到的值
        if (m_pAsm->cameraFeatureTimed(strCamera, strKey, &v, pErr, s_nSliceMs, &bBusy)) {   // 20261014 ZJH 这一片拿到锁且读到了
            *pValue = v.toString();   // 20261014 ZJH 文本（回滚时原样写回）
            return true;   // 20261014 ZJH 读到
        }
        if (!bBusy || bStop.load() || t.elapsed() >= m_nLockWaitMs) return false;   // 20261014 ZJH 别的失败 / 停 / 等够了
    }
}

// 20261014 ZJH 写一个相机参数（在线改、不进回放副本；锁忙按片再试，看停止）
bool AssemblerAcqDevices::writeParam(const QString& strCamera, const QString& strKey, const QString& strValue, const std::atomic<bool>& bStop, QString* pErr) {
    QElapsedTimer t;   // 20261014 ZJH 等锁计时
    t.start();   // 20261014 ZJH 开始计时
    while (true) {     // 20261014 ZJH 锁忙就按片再试（同端口 writeCameraFeature）
        bool bBusy = false;   // 20261014 ZJH 这次是不是锁忙
        if (m_pAsm->setCameraFeatureTransient(strCamera, strKey, strValue, pErr, s_nSliceMs, &bBusy)) return true;   // 20261014 ZJH 这一片拿到锁且写成了
        if (!bBusy || bStop.load() || t.elapsed() >= m_nLockWaitMs) return false;   // 20261014 ZJH 别的失败 / 停 / 等够了
    }
}

// 20261014 ZJH 戳一台相机（本线程戳、交回戳前时刻）
bool AssemblerAcqDevices::trigger(const QString& strCamera, const std::atomic<bool>& bStop, qint64* pnTrigUs, QString* pErr) {
    QElapsedTimer t;   // 20261014 ZJH 等锁计时
    t.start();   // 20261014 ZJH 开始计时
    while (true) {     // 20261014 ZJH 单台走 triggerCameras：在本线程戳、带戳前时刻
        bool bBusy = false;                                      // 20261014 ZJH 这次是不是锁忙
        QVector<SolutionAssembler::CameraFireResult> vecFire;    // 20261014 ZJH 结果
        if (m_pAsm->triggerCameras({strCamera}, s_nSliceMs, &vecFire, &bBusy)) {   // 20261014 ZJH 这一片拿到锁、戳过了（成败看结果）
            if (vecFire.isEmpty() || !vecFire.front().bOk) {     // 20261014 ZJH 预检没过 / 相机拒
                setErr(pErr, vecFire.isEmpty() ? QString() : vecFire.front().strErr);   // 20261014 ZJH 相机给的原因
                return false;   // 20261014 ZJH 戳失败
            }
            *pnTrigUs = vecFire.front().nTrigUs;                 // 20261014 ZJH 戳前时刻
            return true;   // 20261014 ZJH 戳成了
        }
        if (bStop.load() || t.elapsed() >= m_nLockWaitMs) {     // 20261014 ZJH 停 / 等够了
            setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 的控制锁 %2 ms 内拿不到").arg(strCamera).arg(m_nLockWaitMs));   // 20261014 ZJH 点名相机与等了多久
            return false;   // 20261014 ZJH 拿不到锁
        }
    }
}

// 20261014 ZJH 等这台相机「帧时刻 ≥ 戳前时刻」的一帧（装配器的帧到达看板）
bool AssemblerAcqDevices::waitFrame(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>& bStop, qint64* pnFrameUs, QString* pErr) {
    if (m_pAsm->waitCameraFrameSince(strCamera, nSinceUs, nTimeoutMs, &bStop, pnFrameUs)) return true;   // 20261014 ZJH 帧到了
    setErr(pErr, bStop.load() ? QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 等帧时被放开").arg(strCamera)   // 20261014 ZJH 被放开与超时分开说
                              : QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 戳后 %2 ms 没出帧").arg(strCamera).arg(nTimeoutMs));   // 20261014 ZJH 超时：点名相机与时限
    return false;   // 20261014 ZJH 没等到
}

// 20261014 ZJH 读一路光源的亮度（插件直调，不经控制锁）
bool AssemblerAcqDevices::readLight(const QString& strDevice, int nChannel, int* pLevel, QString* pErr) {
    vision::IoDevice* pIo = m_pAsm->ioDevice(strDevice);   // 20261014 ZJH IO 设备
    if (!pIo) {   // 20261014 ZJH 装配器里没有这台 IO 设备
        setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "IO 设备 %1 不存在").arg(strDevice));   // 20261014 ZJH 点名
        return false;   // 20261014 ZJH 读不了
    }
    return pIo->getLight(nChannel, pLevel, pErr);          // 20261014 ZJH 读（插件线程安全）
}

// 20261014 ZJH 设一路光源的亮度（插件直调，不经控制锁）
bool AssemblerAcqDevices::writeLight(const QString& strDevice, int nChannel, int nLevel, QString* pErr) {
    vision::IoDevice* pIo = m_pAsm->ioDevice(strDevice);   // 20261014 ZJH IO 设备
    if (!pIo) {   // 20261014 ZJH 装配器里没有这台 IO 设备
        setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "IO 设备 %1 不存在").arg(strDevice));   // 20261014 ZJH 点名
        return false;   // 20261014 ZJH 写不了
    }
    return pIo->setLight(nChannel, nLevel, pErr);          // 20261014 ZJH 写（插件线程安全）
}

}   // namespace quartz::app
