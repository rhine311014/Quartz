#include "AcqSequenceRunner.h"
#include "Clock.h"               // foundation::nowUs：主机单调时钟（与帧时刻同源）
#include "SolutionAssembler.h"   // 产线设备访问
#include "IoDevice.h"            // 光源读写

#include <QCoreApplication>   // 20261014 ZJH 界面文字的翻译
#include <QElapsedTimer>
#include <QThread>            // 20261014 ZJH 延时尾段让出 CPU
#include <QVariant>
#include <algorithm>
#include <chrono>
#include <climits>   // 20261014 ZJH LLONG_MAX：不设整次截止
#include <condition_variable>
#include <utility>   // 20261014 ZJH std::as_const

namespace quartz::app {

namespace {

constexpr int s_nSliceMs = 50;          // 20261014 ZJH 等待分片上限（S-RT-02：每片之间看停止 / 放开）
constexpr qint64 s_nSpinTailUs = 16000; // 20261014 ZJH 延时最后 16 ms 让出 CPU 空转（Windows 小睡按系统时钟一跳，直接睡会多睡十几毫秒）

// 20261014 ZJH 写原因（调用方要才写）
void setErr(QString* pErr, const QString& strText) {
    if (pErr) *pErr = strText;   // 20261014 ZJH 写
}

// 20261014 ZJH 一条回滚项：参数或光源的原值
struct UndoItem {
    bool    bLight = false;   // 真 = 光源，假 = 相机参数
    QString strDevice;        // 相机名 / IO 设备名
    QString strKey;           // 参数名（光源不用）
    QString strOld;           // 参数原值（光源不用）
    int     nChannel = 0;     // 光源通道
    int     nOldLevel = 0;    // 光源原亮度
};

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
        if (!bHalt) { bHalt = true; strHaltWhy = strWhy; bHaltFlag.store(true); }
        cond.notify_all();                        // 20261014 ZJH 叫醒全部等待
    }
};

// 20261014 ZJH 一条要执行的通道（序列里的，或给基本相机补的）
struct LaneJob {
    vision::AcqLane lane;      // 通道
    int             nLane = 0; // 序列里的通道下标（基本通道 = -1）
};

// 20261014 ZJH 一条通道的产出（各写各的槽，收尾计数之后主线程读）
struct LaneOut {
    QVector<AcqImageResult> vecImages;   // 本通道的图
    QString                 strFail;     // 本通道自己失败的原因（空 = 没失败；被别人放开不算）
    QVector<UndoItem>       vecUndo;     // 本通道记下的回滚项（按写入先后；全部通道收尾之后逆序回放）
};

// 20261014 ZJH 逆序回放一条通道的回滚项（不看放开标志——停下来也要把相机与光源还回去；每次调用自带锁等待上限）。失败的点名进 *pErrs
void rollbackUndo(IAcqDevices* pDev, const QVector<UndoItem>& vecUndo, QStringList* pErrs) {
    const std::atomic<bool> bNoStop{false};                                    // 20261014 ZJH 回滚不被放开打断
    for (int k = static_cast<int>(vecUndo.size()) - 1; k >= 0; --k) {          // 20261014 ZJH 逆序
        const UndoItem& u = vecUndo[k];                                        // 20261014 ZJH 回滚项
        QString strWhy;                                                        // 20261014 ZJH 回滚失败原因
        const bool bOk = u.bLight ? pDev->writeLight(u.strDevice, u.nChannel, u.nOldLevel, &strWhy)
                                  : pDev->writeParam(u.strDevice, u.strKey, u.strOld, bNoStop, &strWhy);
        if (!bOk) {
            *pErrs << (u.bLight ? QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1 光源通道 %2 回不到 %3：%4").arg(u.strDevice).arg(u.nChannel).arg(u.nOldLevel).arg(strWhy)
                                : QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 的 %2 回不到 %3：%4").arg(u.strDevice, u.strKey, u.strOld, strWhy));
        }
    }
}

// 20261014 ZJH 基本通道的称呼
QString basicLabel(const QString& strCamera) {
    return QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1（序列里没有它的通道，按基本拍一张）").arg(strCamera);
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
        while (!sh.bHalt) {
            const qint64 nLeftUs = nUntilUs - foundation::nowUs();                   // 20261014 ZJH 还剩多久
            if (nLeftUs <= s_nSpinTailUs) break;                                     // 20261014 ZJH 进尾段
            const qint64 nWaitUs = std::min<qint64>(nLeftUs - s_nSpinTailUs, static_cast<qint64>(s_nSliceMs) * 1000);   // 20261014 ZJH 一片
            sh.cond.wait_for(lk, std::chrono::microseconds(nWaitUs));
        }
        if (sh.bHalt) return false;                                                  // 20261014 ZJH 被放开
    }
    while (foundation::nowUs() < nUntilUs) {                                         // 20261014 ZJH 尾段让出 CPU 空转
        if (sh.bHaltFlag.load()) return false;                                       // 20261014 ZJH 被放开
        QThread::yieldCurrentThread();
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
            u.strDevice = strDev;
            u.strKey = strKey;
            QString strReadErr;                                                        // 20261014 ZJH 读不出的原因
            if (!pDev->readParam(strDev, strKey, &u.strOld, bHalt, &strReadErr)) {     // 20261014 ZJH 读不出：用方案值
                if (!in.mapSolutionFeatures.value(strDev).contains(strKey)) {          // 20261014 ZJH 方案里也没有：不改（改了回滚不回去）
                    setErr(pWhy, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "读不出 %1 的原值（%2）、方案里也没有，不改（改了回滚不回去）").arg(strKey, strReadErr));
                    return false;
                }
                u.strOld = in.mapSolutionFeatures.value(strDev).value(strKey);         // 20261014 ZJH 方案值
            }
            vecUndo << u;                                                              // 20261014 ZJH 先入栈：写失败也回滚一次（写到一半的相机回到原值）
        }
        return pDev->writeParam(strDev, strKey, strValue, bHalt, pWhy);                // 20261014 ZJH 写
    };

    // 20261014 ZJH ① 参数集：通道开头逐项写入（集名在相机上没有 = 调用方没校验，按失败报）
    if (!lane.strParamSet.isEmpty()) {
        if (!in.mapParamSets.value(strDev).contains(lane.strParamSet)) {               // 20261014 ZJH 集不在
            strFail = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1：参数集「%2」在相机上没有").arg(vision::acqLaneLabel(job.nLane, lane), lane.strParamSet);
        } else {
            const QMap<QString, QString> mapSet = in.mapParamSets.value(strDev).value(lane.strParamSet);   // 20261014 ZJH 集
            for (auto it = mapSet.constBegin(); it != mapSet.constEnd() && strFail.isEmpty(); ++it) {     // 20261014 ZJH 逐项（QMap 有序，可复现）
                if (bHalt.load()) break;                                                                    // 20261014 ZJH 被放开：收手
                QString strWhy;                                                                             // 20261014 ZJH 写失败原因
                if (!fnWriteParam(it.key(), it.value(), true, &strWhy)) {
                    strFail = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "%1：参数集「%2」写 %3 失败：%4").arg(vision::acqLaneLabel(job.nLane, lane), lane.strParamSet, it.key(), strWhy);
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
        switch (a.eType) {
        case vision::AcqActionType::SetParameter:                              // 20261014 ZJH 写参数
            bOk = fnWriteParam(a.strParam, a.strValue, !a.bNoRollback, &strWhy);
            break;
        case vision::AcqActionType::SetLight: {                                // 20261014 ZJH 光源：先记原亮度再写
            if (!a.bNoRollback) {
                UndoItem u;                                                    // 20261014 ZJH 回滚项
                u.bLight = true;
                u.strDevice = strDev;
                u.nChannel = a.nChannel;
                bOk = pDev->readLight(strDev, a.nChannel, &u.nOldLevel, &strWhy);   // 20261014 ZJH 读不出就不改（光源没有方案值可退）
                if (bOk) vecUndo << u;
            }
            if (bOk) bOk = pDev->writeLight(strDev, a.nChannel, a.nLevel, &strWhy);
            break;
        }
        case vision::AcqActionType::Delay:                                     // 20261014 ZJH 延时（被放开算收手，不算本通道失败）
            if (!delayFor(sh, a.nDelayMs)) j = static_cast<int>(lane.vecActions.size());
            break;
        case vision::AcqActionType::Barrier: {                                 // 20261014 ZJH 屏障会合
            const int nGen = mapBarrierSeen.value(a.strBarrier, 0);            // 20261014 ZJH 本通道第几次到这个屏障
            mapBarrierSeen[a.strBarrier] = nGen + 1;
            if (!arriveBarrier(sh, a.strBarrier, nGen)) j = static_cast<int>(lane.vecActions.size());   // 20261014 ZJH 被放开：收手
            break;
        }
        case vision::AcqActionType::AcquireImage: {                            // 20261014 ZJH 采一张
            AcqImageResult img;                                                // 20261014 ZJH 这张的结果
            img.strCamera = strDev;
            img.strImage = a.strImage;
            if (in.fnBeforeAcquire && !in.fnBeforeAcquire(strDev, a.strImage, &strWhy)) {   // 20261014 ZJH 调用方上膛失败
                bOk = false;
            } else if (!pDev->trigger(strDev, bHalt, &img.nTrigUs, &strWhy)) {             // 20261014 ZJH 戳失败
                bOk = false;
            } else if (!pDev->waitFrame(strDev, img.nTrigUs, in.nImageTimeoutMs, bHalt, &img.nFrameUs, &strWhy)) {   // 20261014 ZJH 等帧失败（超时 / 被放开）
                bOk = false;
            }
            img.bOk = bOk;
            img.strErr = strWhy;
            pOut->vecImages << img;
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

AcqSequenceRunner::AcqSequenceRunner(IAcqDevices* pDevices) : m_pDevices(pDevices) {
    m_pool.setExpiryTimeout(-1);   // 20261014 ZJH 线程常驻（每拍起线程有几十微秒的代价）
    m_pool.setMaxThreadCount(4);   // 20261014 ZJH 起步 4 条，执行时按通道数加
}

AcqSequenceRunner::~AcqSequenceRunner() {
    m_pool.waitForDone();   // 20261014 ZJH run 本来就等全部收尾才返回；这里兜底
}

AcqRunResult AcqSequenceRunner::run(const AcqRunInput& in, const std::atomic<bool>& bStop) {
    return run(m_pDevices, in, bStop);   // 20261014 ZJH 用缺省设备访问
}

AcqRunResult AcqSequenceRunner::run(IAcqDevices* pDevices, const AcqRunInput& in, const std::atomic<bool>& bStop) {
    AcqRunResult res;                                       // 20261014 ZJH 结果
    const qint64 nStartUs = foundation::nowUs();            // 20261014 ZJH 起点
    if (!pDevices) {                                        // 20261014 ZJH 没有设备访问
        res.strErr = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "执行器没有设备访问");
        return res;
    }
    // 20261014 ZJH 要跑的通道：序列的 + 基本相机各一条（采一张、图像名空）
    QVector<LaneJob> vecJobs;                               // 20261014 ZJH 通道任务
    for (int i = 0; i < in.seq.vecLanes.size(); ++i) vecJobs << LaneJob{in.seq.vecLanes[i], i};
    for (const QString& strCam : in.lstBasicCameras) {      // 20261014 ZJH 基本相机
        LaneJob job;                                        // 20261014 ZJH 补一条
        job.nLane = -1;
        job.lane.strDevice = strCam;
        vision::AcqAction a;                                // 20261014 ZJH 采一张、图像名空
        a.eType = vision::AcqActionType::AcquireImage;
        job.lane.vecActions << a;
        vecJobs << job;
    }
    if (vecJobs.isEmpty()) {                                // 20261014 ZJH 没有可跑的：成功（什么都不拍）
        res.bOk = true;
        return res;
    }
    RunShared sh;                                           // 20261014 ZJH 共享状态
    sh.nLanesLeft = static_cast<int>(vecJobs.size());
    for (const LaneJob& job : vecJobs) {                    // 20261014 ZJH 屏障参与数：含这个屏障名的通道数
        QStringList lstNames;                               // 20261014 ZJH 本通道出现过的屏障名（去重）
        for (const vision::AcqAction& a : job.lane.vecActions) {
            if (a.eType == vision::AcqActionType::Barrier && !lstNames.contains(a.strBarrier)) lstNames << a.strBarrier;
        }
        for (const QString& strName : lstNames) ++sh.mapParticipants[strName];
    }
    QVector<LaneOut> vecOut(vecJobs.size());                // 20261014 ZJH 各通道产出
    {
        std::lock_guard<std::mutex> lk(m_poolMutex);        // 20261014 ZJH 按通道数加线程上限：通道会在屏障上互等，排队的通道 = 死锁
        const int nNeed = m_pool.activeThreadCount() + static_cast<int>(vecJobs.size());
        if (m_pool.maxThreadCount() < nNeed) m_pool.setMaxThreadCount(nNeed);
    }
    for (int i = 0; i < vecJobs.size(); ++i) {              // 20261014 ZJH 每条通道一个任务
        IAcqDevices* pDev = pDevices;                       // 20261014 ZJH 设备访问
        const LaneJob* pJob = &vecJobs[i];                  // 20261014 ZJH 本通道（run 等全部收尾才返回，栈上对象活得够久）
        LaneOut* pOut = &vecOut[i];                         // 20261014 ZJH 本通道产出槽
        RunShared* pSh = &sh;                               // 20261014 ZJH 共享状态
        const AcqRunInput* pIn = &in;                       // 20261014 ZJH 输入
        m_pool.start([pDev, pIn, pJob, pSh, pOut] {
            runLane(pDev, *pIn, *pJob, *pSh, pOut);         // 20261014 ZJH 跑
            std::lock_guard<std::mutex> lk(pSh->mutex);     // 20261014 ZJH 收尾计数
            --pSh->nLanesLeft;
            pSh->cond.notify_all();
        });
    }
    // 20261014 ZJH 等全部通道收尾：一片一片等，片间看停止与整次截止（到了就放开全部等待，通道各自回滚后收尾）
    const qint64 nDeadlineUs = in.nTotalTimeoutMs > 0 ? nStartUs + static_cast<qint64>(in.nTotalTimeoutMs) * 1000 : LLONG_MAX;   // 20261014 ZJH 整次截止（≤0 = 不设）
    {
        std::unique_lock<std::mutex> lk(sh.mutex);          // 20261014 ZJH 进锁
        while (sh.nLanesLeft > 0) {
            if (!sh.bHalt && (bStop.load() || (in.fnHalt && in.fnHalt()))) {   // 20261014 ZJH 被停（含外部收场条件）
                sh.bHalt = true;
                sh.strHaltWhy = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "采集序列「%1」被停").arg(in.seq.strName);
                sh.bHaltFlag.store(true);
                sh.cond.notify_all();
            } else if (!sh.bHalt && foundation::nowUs() > nDeadlineUs) {   // 20261014 ZJH 整次截止
                sh.bHalt = true;
                sh.strHaltWhy = QCoreApplication::translate("quartz::app::AcqSequenceRunner", "采集序列「%1」超过整次时限 %2 ms").arg(in.seq.strName).arg(in.nTotalTimeoutMs);
                sh.bHaltFlag.store(true);
                sh.cond.notify_all();
            }
            sh.cond.wait_for(lk, std::chrono::milliseconds(s_nSliceMs));
        }
    }
    // 20261014 ZJH 全部通道收尾之后回滚：逐条通道逆序回放（成败、停止都走）
    for (const LaneOut& o : vecOut) rollbackUndo(pDevices, o.vecUndo, &res.lstRollbackErrs);
    for (const LaneOut& o : vecOut) {                       // 20261014 ZJH 汇总（通道顺序）
        res.vecImages << o.vecImages;
    }
    res.bOk = !sh.bHalt;                                    // 20261014 ZJH 没被放开 = 全部走完（通道失败必放开）
    for (const AcqImageResult& img : std::as_const(res.vecImages)) res.bOk = res.bOk && img.bOk;   // 20261014 ZJH 图都要到
    res.strErr = sh.strHaltWhy;                             // 20261014 ZJH 第一个原因
    res.nElapsedUs = foundation::nowUs() - nStartUs;        // 20261014 ZJH 整次耗时
    return res;                                             // 20261014 ZJH 交回
}

// ---------------- 执行模板 ----------------

bool acqRunInputOf(const vision::Solution& sol, const QString& strName, AcqRunInput* pOut, QString* pErr) {
    if (!pOut) { setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "pOut 为空")); return false; }   // 20261014 ZJH 防空输出
    const QStringList lstProb = vision::acqSequenceProblemsIn(sol, strName);   // 20261014 ZJH 没有 / 读不出 / 有问题都在这里
    if (!lstProb.isEmpty()) {
        setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "采集序列「%1」不可用：%2")
                         .arg(strName, lstProb.join(QCoreApplication::translate("quartz::app::AcqSequenceRunner", "；"))));
        return false;
    }
    AcqRunInput in;                                                          // 20261014 ZJH 模板
    QString strErr;                                                          // 20261014 ZJH 读序列 / 相机段的原因
    if (!vision::acqSequenceOf(sol, strName, &in.seq, &strErr)) { setErr(pErr, strErr); return false; }   // 20261014 ZJH 上面核过，兜底
    for (auto it = sol.cameras.constBegin(); it != sol.cameras.constEnd(); ++it) {   // 20261014 ZJH 各相机的参数集与方案参数值
        vision::CameraSpec spec;                                             // 20261014 ZJH 相机段
        if (!vision::CameraSpec::fromJson(it.key(), it.value().toObject(), &spec, &strErr)) {
            setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1：%2").arg(it.key(), strErr));
            return false;
        }
        if (!spec.mapParamSets.isEmpty()) in.mapParamSets.insert(it.key(), spec.mapParamSets);
        if (!spec.mapFeatures.isEmpty()) in.mapSolutionFeatures.insert(it.key(), spec.mapFeatures);
    }
    *pOut = in;    // 20261014 ZJH 交回
    return true;
}

// ---------------- 产线设备访问 ----------------

AssemblerAcqDevices::AssemblerAcqDevices(SolutionAssembler* pAssembler, int nLockWaitMs)
    : m_pAsm(pAssembler), m_nLockWaitMs(std::max(s_nSliceMs, nLockWaitMs)) {}

bool AssemblerAcqDevices::readParam(const QString& strCamera, const QString& strKey, QString* pValue, const std::atomic<bool>& bStop, QString* pErr) {
    QElapsedTimer t;   // 20261014 ZJH 等锁计时
    t.start();
    while (true) {     // 20261014 ZJH 锁忙就按片再试（同端口 readCameraFeature）
        bool bBusy = false;   // 20261014 ZJH 这次是不是锁忙
        QVariant v;           // 20261014 ZJH 读到的值
        if (m_pAsm->cameraFeatureTimed(strCamera, strKey, &v, pErr, s_nSliceMs, &bBusy)) {
            *pValue = v.toString();   // 20261014 ZJH 文本（回滚时原样写回）
            return true;
        }
        if (!bBusy || bStop.load() || t.elapsed() >= m_nLockWaitMs) return false;   // 20261014 ZJH 别的失败 / 停 / 等够了
    }
}

bool AssemblerAcqDevices::writeParam(const QString& strCamera, const QString& strKey, const QString& strValue, const std::atomic<bool>& bStop, QString* pErr) {
    QElapsedTimer t;   // 20261014 ZJH 等锁计时
    t.start();
    while (true) {     // 20261014 ZJH 锁忙就按片再试（同端口 writeCameraFeature）
        bool bBusy = false;   // 20261014 ZJH 这次是不是锁忙
        if (m_pAsm->setCameraFeatureTransient(strCamera, strKey, strValue, pErr, s_nSliceMs, &bBusy)) return true;
        if (!bBusy || bStop.load() || t.elapsed() >= m_nLockWaitMs) return false;   // 20261014 ZJH 别的失败 / 停 / 等够了
    }
}

bool AssemblerAcqDevices::trigger(const QString& strCamera, const std::atomic<bool>& bStop, qint64* pnTrigUs, QString* pErr) {
    QElapsedTimer t;   // 20261014 ZJH 等锁计时
    t.start();
    while (true) {     // 20261014 ZJH 单台走 triggerCameras：在本线程戳、带戳前时刻
        bool bBusy = false;                                      // 20261014 ZJH 这次是不是锁忙
        QVector<SolutionAssembler::CameraFireResult> vecFire;    // 20261014 ZJH 结果
        if (m_pAsm->triggerCameras({strCamera}, s_nSliceMs, &vecFire, &bBusy)) {
            if (vecFire.isEmpty() || !vecFire.front().bOk) {     // 20261014 ZJH 预检没过 / 相机拒
                setErr(pErr, vecFire.isEmpty() ? QString() : vecFire.front().strErr);
                return false;
            }
            *pnTrigUs = vecFire.front().nTrigUs;                 // 20261014 ZJH 戳前时刻
            return true;
        }
        if (bStop.load() || t.elapsed() >= m_nLockWaitMs) {     // 20261014 ZJH 停 / 等够了
            setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 的控制锁 %2 ms 内拿不到").arg(strCamera).arg(m_nLockWaitMs));
            return false;
        }
    }
}

bool AssemblerAcqDevices::waitFrame(const QString& strCamera, qint64 nSinceUs, int nTimeoutMs, const std::atomic<bool>& bStop, qint64* pnFrameUs, QString* pErr) {
    if (m_pAsm->waitCameraFrameSince(strCamera, nSinceUs, nTimeoutMs, &bStop, pnFrameUs)) return true;   // 20261014 ZJH 帧到了
    setErr(pErr, bStop.load() ? QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 等帧时被放开").arg(strCamera)
                              : QCoreApplication::translate("quartz::app::AcqSequenceRunner", "相机 %1 戳后 %2 ms 没出帧").arg(strCamera).arg(nTimeoutMs));
    return false;
}

bool AssemblerAcqDevices::readLight(const QString& strDevice, int nChannel, int* pLevel, QString* pErr) {
    vision::IoDevice* pIo = m_pAsm->ioDevice(strDevice);   // 20261014 ZJH IO 设备
    if (!pIo) {
        setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "IO 设备 %1 不存在").arg(strDevice));
        return false;
    }
    return pIo->getLight(nChannel, pLevel, pErr);          // 20261014 ZJH 读（插件线程安全）
}

bool AssemblerAcqDevices::writeLight(const QString& strDevice, int nChannel, int nLevel, QString* pErr) {
    vision::IoDevice* pIo = m_pAsm->ioDevice(strDevice);   // 20261014 ZJH IO 设备
    if (!pIo) {
        setErr(pErr, QCoreApplication::translate("quartz::app::AcqSequenceRunner", "IO 设备 %1 不存在").arg(strDevice));
        return false;
    }
    return pIo->setLight(nChannel, nLevel, pErr);          // 20261014 ZJH 写（插件线程安全）
}

}   // namespace quartz::app
