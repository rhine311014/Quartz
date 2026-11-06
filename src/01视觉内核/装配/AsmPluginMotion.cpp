// 20261014 ZJH Q11b-T3 运动插件实轴驱动（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §4；流程见头文件）
#include "AsmPluginMotion.h"
#include "Clock.h"            // foundation::nowUs：单调时钟（截止时刻）
#include <QCoreApplication>   // QCoreApplication::translate
#include <QThread>            // 轮询间隔
#include "Watchdog.h"        // 20261106 ZJH 现场简化 P4：长等待里喂本线程的看门狗
#include <algorithm>          // std::min
#include <cmath>              // std::isfinite

namespace quartz::assembly {

namespace {

constexpr qint64 s_nSliceMs = 50;   // 20261014 ZJH 等待的一片（轮询周期可配到 1000 ms，整段睡会让停止慢 1 s）

// 20261014 ZJH 单调时钟的毫秒（截止时刻用；墙钟被对时一改会提前超时或多等）
qint64 nowMs() {
    return foundation::nowUs() / 1000;   // 20261014 ZJH 微秒 → 毫秒
}

// 20261014 ZJH 停止旗此刻为真
bool stopped(const std::atomic_bool* pStop) {
    return pStop && pStop->load();   // 20261014 ZJH 没给停止旗 = 不停
}

// 20261014 ZJH 状态位给人看：0x0005（现场对照控制器软件）
QString flagsText(unsigned int nFlags) {
    return QStringLiteral("0x%1").arg(nFlags, 4, 16, QLatin1Char('0'));   // 20261014 ZJH 补零到四位
}

}   // namespace

// 20261031 ZJH 构造：记下借用的设备、轴映射与轮询周期，当场核轴映射项数
AsmPluginMotion::AsmPluginMotion(vision::MotionDevice* pDev, const QVector<int>& vecAxisMap, int nPollMs)
    : m_pDev(pDev), m_vecAxisMap(vecAxisMap), m_nPollMs(nPollMs < 1 ? 1 : nPollMs),   // 20261014 ZJH 周期至少 1 ms
      m_bMapOk(!vecAxisMap.isEmpty() && vecAxisMap.size() <= static_cast<qsizetype>(align::kStageAxisMax)) {}   // 20261014 ZJH 评审 A-M6 项数要放得进 AxisVec

// 20261031 ZJH 轴映射项数不合格时说清原因并返回真（调用方据此不调插件）
bool AsmPluginMotion::mapRefused(QString* pErr) const {
    if (m_bMapOk) return false;   // 20261014 ZJH 合格
    // 20261014 ZJH 项数为 0 或超出 AxisVec 的容量：不调插件
    if (pErr) {
        // 20261031 ZJH 原因：带上现在几项、允许几项
        *pErr = QCoreApplication::translate("AsmPluginMotion", "运动插件的轴映射有 %1 项（要 1–%2 项）")
                    .arg(QString::number(m_vecAxisMap.size()), QString::number(align::kStageAxisMax));
    }
    return true;   // 20261014 ZJH 拒
}

// 20261031 ZJH 驱动自述：种类带插件品牌，停不停得住看插件有没有中止与最近一次中止结果
AsmDriveInfo AsmPluginMotion::driveInfo() const {
    const QString strBrand = m_pDev ? m_pDev->brand() : QString();   // 20261014 ZJH 插件品牌（没接设备 = 空）
    const QString strKind = QCoreApplication::translate("AsmPluginMotion", "运动插件（%1）").arg(strBrand.isEmpty() ? QStringLiteral("?") : strBrand);   // 20261014 ZJH 种类
    // 20261014 ZJH 停得住 = 插件有中止且最近一次中止成功（裁定 Q11b-R5）
    return AsmDriveInfo{strKind, m_pDev && m_pDev->canHalt() && !m_bHaltFailed.load()};   // 20261014 ZJH 交回自述
}

// 20261031 ZJH 把中止结果写成一句话，接在报错后面
QString AsmPluginMotion::haltOutcome(bool bHalted, const QString& strHaltErr) const {
    if (bHalted) return QCoreApplication::translate("AsmPluginMotion", "已中止");   // 20261014 ZJH 中止上了
    // 20261014 ZJH 中止不了：说清运动设备可能还在走（不说不实的话）
    return QCoreApplication::translate("AsmPluginMotion", "中止也失败：%1（运动设备可能还在走）").arg(strHaltErr);
}

// 20261031 ZJH 中止这几根轴，结果记进「m_bHaltFailed」供自述用
bool AsmPluginMotion::haltNow(QString* pErr) {
    QString strErr;                                                 // 20261014 ZJH 中止不了的原因（没接设备时为空）
    const bool bOk = m_pDev && m_pDev->halt(m_vecAxisMap, &strErr);   // 20261014 ZJH 中止这几根轴
    m_bHaltFailed.store(!bOk);                                      // 20261014 ZJH 记下结果（驱动自述跟着它）
    // 20261014 ZJH 中止失败：交回原因（没接设备时说没接）
    if (!bOk && pErr) {
        *pErr = m_pDev ? strErr : QCoreApplication::translate("AsmPluginMotion", "没有接运动设备");   // 20261014 ZJH 原因
    }
    return bOk;   // 20261014 ZJH 中止上了没有
}

// 20261031 ZJH 隔一个轮询周期：按片睡、不越过截止，被停就立刻回假
bool AsmPluginMotion::waitPoll(qint64 nDeadlineMs, const std::atomic_bool* pStop) const {
    const qint64 nUntil = std::min(nowMs() + static_cast<qint64>(m_nPollMs), nDeadlineMs);   // 20261014 ZJH 这一次至多睡到这里（不越过截止）
    while (true) {  // 20261031 ZJH 一片一片睡，片间看停止旗
        if (stopped(pStop)) return false;                    // 20261014 ZJH 被停：立刻回
        const qint64 nLeft = nUntil - nowMs();               // 20261014 ZJH 还剩多久
        if (nLeft <= 0) return true;                         // 20261014 ZJH 睡够了
        QThread::msleep(static_cast<unsigned long>(std::min(nLeft, s_nSliceMs)));   // 20261014 ZJH 睡一片
        foundation::Watchdog::instance().beatCurrentThread();   // 20261106 ZJH 现场简化 P4：等到位每片喂一下看门狗（同 AsmPlcMotion）
    }
}

// 20261031 ZJH 下发实轴目标：先做各项核对，再 moveAbs，然后轮询到位
bool AsmPluginMotion::moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261014 ZJH 先当没超时
    if (mapRefused(pErr)) return false;  // 20261014 ZJH 评审 A-M6 轴映射项数不对：不调插件
    if (target.nCount != axisCount()) {  // 20261014 ZJH 轴数不对：不调插件
        if (pErr) {                      // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：带上两边各几根
            *pErr = QCoreApplication::translate("AsmPluginMotion", "运动插件有 %1 根实轴，下发的目标有 %2 根（轴数不对）")
                        .arg(QString::number(axisCount()), QString::number(target.nCount));
        }
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    if (!m_pDev) {                       // 20261014 ZJH 没接设备
        // 20261031 ZJH 原因：没接设备
        if (pErr) *pErr = QCoreApplication::translate("AsmPluginMotion", "运动插件没有接运动设备");
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    if (stopped(pStop)) {                // 20261014 ZJH 已经在停：不调插件（不给设备发一个马上又停的指令）
        // 20261031 ZJH 原因：被中止
        if (pErr) *pErr = QCoreApplication::translate("AsmPluginMotion", "运动被中止");
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    // 20261014 ZJH 评审 A-S2：设备被设备窗口「停止」锁住：不下发，说怎么解除（不调插件）
    if (m_pDev->isHeld()) {
        if (pErr) {     // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：说清怎么解除停止锁
            *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」被设备窗口的「停止」锁住了：到设备窗口「运动」页按「解除停止」才能再动").arg(m_pDev->name());
        }
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    QVector<double> vecTargets;          // 20261014 ZJH 各实轴目标（按轴映射的顺序）
    // 20261014 ZJH 逐根取目标、核有限
    for (int k = 0; k < axisCount(); ++k) {
        const double d = target.arrV[static_cast<std::size_t>(k)];   // 20261014 ZJH 第 k 根
        if (!std::isfinite(d)) {         // 20261014 ZJH 非有限：不调插件
            // 20261031 ZJH 原因：点名第几根、目标值
            if (pErr) *pErr = QCoreApplication::translate("AsmPluginMotion", "第 %1 根实轴的目标 %2 不是有限数").arg(QString::number(k + 1), QString::number(d));
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        vecTargets << d;   // 20261014 ZJH 收下这一根
    }
    const qint64 nDeadlineMs = nowMs() + nTimeoutMs;   // 20261014 ZJH 整次共用一个截止（单调时钟）
    // 20261014 ZJH ⓪ 下发前看一眼：有故障、没就绪都不下发
    unsigned int nFlags = 0;   // 20261014 ZJH 状态位
    int nFault = 0;            // 20261014 ZJH 故障码
    if (!m_pDev->status(m_vecAxisMap, &nFlags, &nFault, pErr)) return false;   // 20261014 ZJH 读不到：什么都没下发
    // 20261014 ZJH 有故障：不下发，点名故障码、说先复位
    if (nFlags & QUARTZ_MOTION_ST_FAULT) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名故障码与状态位，说先复位
            *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」报故障（故障码 %2，状态位 %3），没下发：先复位故障（设备窗口「运动」页或控制器软件）")
                        .arg(m_pDev->name(), QString::number(nFault), flagsText(nFlags));
        }
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    // 20261014 ZJH 没就绪：不下发
    if (!(nFlags & QUARTZ_MOTION_ST_READY)) {
        if (pErr) {     // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名状态位
            *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」没就绪（状态位 %2），没下发").arg(m_pDev->name(), flagsText(nFlags));
        }
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    // 20261014 ZJH ① 下发（不阻塞；插件返回前清这几根轴的到位，约定）。
    // 20261014 ZJH 评审 A-I1：被拒时补发一次中止——约定「非 0 = 没送到」，但网络型 SDK 应答超时报错时控制器可能已收下；中止空闲轴没有副作用。
    // 这一下的结果不计入「停不住」自述（故障轴上中止可能被拒，会误报），只接在原因后面
    QString strMove;   // 20261014 ZJH 下发被拒的原因
    // 20261031 ZJH 下发被拒：补发中止，原因接上补发结果
    if (!m_pDev->moveAbs(m_vecAxisMap, vecTargets, &strMove)) {
        QString strHalt;   // 20261014 ZJH 补发中止失败的原因
        const bool bHalted = m_pDev->halt(m_vecAxisMap, &strHalt);   // 20261014 ZJH 补发中止（不记 m_bHaltFailed）
        if (pErr) {        // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：被拒原因，加补发中止成没成
            *pErr = bHalted ? QCoreApplication::translate("AsmPluginMotion", "%1（已补发中止）").arg(strMove)
                            : QCoreApplication::translate("AsmPluginMotion", "%1（补发中止也失败：%2）").arg(strMove, strHalt);
        }
        return false;   // 20261014 ZJH 没下发成
    }
    // 20261014 ZJH ② 轮询到位
    while (true) {
        // 20261014 ZJH 评审 A-S2：设备被设备窗口「停止」锁存——设备窗口已停了全部轴，这里不再等（体检、PLC 动作当场失败并说清）
        if (m_pDev->isHeld()) {
            QString strHalt;    // 20261014 ZJH 中止不了的原因
            const bool bHalted = haltNow(&strHalt);   // 20261014 ZJH 再中止一次这几根轴（自述跟着结果走）
            if (pErr) {         // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：被停止锁住，加中止结果
                *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」被设备窗口的「停止」锁住了，%2").arg(m_pDev->name(), haltOutcome(bHalted, strHalt));
            }
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        if (stopped(pStop)) {   // 20261014 ZJH 被停：中止
            QString strHalt;    // 20261014 ZJH 中止不了的原因
            const bool bHalted = haltNow(&strHalt);   // 20261014 ZJH 中止这几根轴
            if (pErr) {         // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：被中止，中止成没成分两种说法
                *pErr = bHalted ? QCoreApplication::translate("AsmPluginMotion", "运动被中止：已中止运动设备的这几根轴")
                                : QCoreApplication::translate("AsmPluginMotion", "运动被中止，但中止失败：%1（运动设备可能还在走）").arg(strHalt);
            }
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        QString strRead;        // 20261014 ZJH 读状态失败的原因
        if (!m_pDev->status(m_vecAxisMap, &nFlags, &nFault, &strRead)) {   // 20261014 ZJH 读不到：照样试着中止，结果如实说
            QString strHalt;                          // 20261014 ZJH 中止不了的原因
            const bool bHalted = haltNow(&strHalt);   // 20261014 ZJH 中止这几根轴
            if (pErr) *pErr = QCoreApplication::translate("AsmPluginMotion", "%1；%2").arg(strRead, haltOutcome(bHalted, strHalt));   // 20261014 ZJH 读不到 + 中止结果
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        if (nFlags & QUARTZ_MOTION_ST_FAULT) {   // 20261014 ZJH 走的途中出故障
            QString strHalt;                         // 20261014 ZJH 中止不了的原因
            const bool bHalted = haltNow(&strHalt);  // 20261014 ZJH 中止这几根轴
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：故障码、状态位，加中止结果
                *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」报故障（故障码 %2，状态位 %3），%4")
                            .arg(m_pDev->name(), QString::number(nFault), flagsText(nFlags), haltOutcome(bHalted, strHalt));
            }
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        // 20261014 ZJH 评审 A-M9：走的途中掉了就绪（掉使能、急停只清就绪位时）——按故障同口径中止并点名，不等满到位超时
        if (!(nFlags & QUARTZ_MOTION_ST_READY)) {
            QString strHalt;                         // 20261014 ZJH 中止不了的原因
            const bool bHalted = haltNow(&strHalt);  // 20261014 ZJH 中止这几根轴
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：状态位，加中止结果
                *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」走的途中掉了就绪（状态位 %2），%3")
                            .arg(m_pDev->name(), flagsText(nFlags), haltOutcome(bHalted, strHalt));
            }
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        if (nFlags & QUARTZ_MOTION_ST_INPOS) {   // 20261014 ZJH 这一笔到位（到位位永远指最近一笔，约定）
            m_bHaltFailed.store(false);         // 20261014 ZJH 走到位了：停得住的自述恢复
            return true;   // 20261014 ZJH 成功
        }
        if (nowMs() >= nDeadlineMs) {           // 20261014 ZJH 截止到：中止（视觉放弃之后不让它接着走）
            QString strHalt;                         // 20261014 ZJH 中止不了的原因
            const bool bHalted = haltNow(&strHalt);  // 20261014 ZJH 中止这几根轴
            if (pbTimeout) *pbTimeout = true;        // 20261014 ZJH 告诉调用方是超时
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：超时多少 ms、状态位，加中止结果
                *pErr = QCoreApplication::translate("AsmPluginMotion", "等运动设备「%1」到位超时（%2 ms，状态位 %3），%4")
                            .arg(m_pDev->name(), QString::number(nTimeoutMs), flagsText(nFlags), haltOutcome(bHalted, strHalt));
            }
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        waitPoll(nDeadlineMs, pStop);   // 20261014 ZJH 隔一个周期再读（被停时立刻回，下一圈开头处理）
    }
}

// 20261031 ZJH 按轴映射读各实轴位置：没接设备、读不到、非有限数都拒
bool AsmPluginMotion::readAxes(align::AxisVec* pOut, QString* pErr) {
    if (mapRefused(pErr)) return false;   // 20261014 ZJH 评审 A-M6 轴映射项数不对：不调插件（不越界写 AxisVec）
    if (!m_pDev) {   // 20261014 ZJH 没接设备
        // 20261031 ZJH 原因：没接设备
        if (pErr) *pErr = QCoreApplication::translate("AsmPluginMotion", "运动插件没有接运动设备");
        return false;   // 20261014 ZJH 失败（原因已写进 pErr）
    }
    QVector<double> vecPos;   // 20261014 ZJH 读到的位置
    // 20261014 ZJH 读不到。读到了个数一定等于轴映射项数：设备包装按给的轴号预填 NaN 交回（Q11b 变异 v2 P20 照出原来这里的个数检查走不到，删掉）
    if (!m_pDev->readPos(m_vecAxisMap, &vecPos, pErr)) return false;
    align::AxisVec out;           // 20261014 ZJH 交回的实轴
    out.nCount = axisCount();     // 20261014 ZJH 轴数 = 映射项数
    for (int k = 0; k < axisCount(); ++k) {   // 20261014 ZJH 逐根核有限
        const double d = vecPos.at(k);         // 20261014 ZJH 第 k 根
        if (!std::isfinite(d)) {               // 20261014 ZJH 非有限（插件漏填时宿主预填的 NaN 也在这里拒）：点名设备轴与实轴
            if (pErr) {                        // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：点名设备轴号与第几根实轴
                *pErr = QCoreApplication::translate("AsmPluginMotion", "运动设备「%1」的轴 %2（第 %3 根实轴）读出的位置不是有限数")
                            .arg(m_pDev->name(), QString::number(m_vecAxisMap.at(k)), QString::number(k + 1));
            }
            return false;   // 20261014 ZJH 失败（原因已写进 pErr）
        }
        out.arrV[static_cast<std::size_t>(k)] = d;   // 20261014 ZJH 收下这一根
    }
    if (pOut) *pOut = out;   // 20261014 ZJH 交回
    return true;   // 20261014 ZJH 成功
}

}   // namespace quartz::assembly
