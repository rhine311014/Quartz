// 20261010 ZJH Q1-6 PLC 寄存器运动输出（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5、§5.7）
#include "AsmPlcMotion.h"
#include "AsmPlcCodec.h"      // 地址表与编解码
#include "AsmStageMotion.h"   // 20261014 ZJH Q11a-T1 构型名（拒虚拟接口时点名）
#include <QCoreApplication>   // QCoreApplication::translate
#include "Clock.h"            // 20261014 ZJH Q11a-T2 foundation::nowUs：单调时钟（截止时刻；墙钟被同步时间一改会提前超时或多等）
#include <QThread>            // 轮询间隔
#include <algorithm>          // 20261014 ZJH std::min（分片睡）

namespace quartz::assembly {

namespace {   // 20261014 ZJH 本文件内部用

// 20261014 ZJH Q11a-T2 单调时钟的毫秒（截止时刻用；原来用墙钟，系统对时会让等到位提前超时或多等）
qint64 nowMs() {
    return foundation::nowUs() / 1000;   // 20261014 ZJH 微秒 → 毫秒
}

}   // namespace

AsmPlcMotion::AsmPlcMotion(align::IBvWordIo* pIo, int nBase, int nPollMs) : AsmPlcMotion(pIo, nBase, nPollMs, 3, align::StageKind::Xyd) {}   // 20261014 ZJH 三轴 XYθ

// 20261014 ZJH Q11a-T1 任意轴数：构型必填（评审 A-M2）
AsmPlcMotion::AsmPlcMotion(align::IBvWordIo* pIo, int nBase, int nPollMs, int nAxes, align::StageKind eKind)
    : m_pIo(pIo), m_nBase(nBase), m_nPollMs(nPollMs < 1 ? 1 : nPollMs), m_nAxes(nAxes == 4 ? 4 : 3), m_eKind(eKind) {}   // 20261011 ZJH Q4-T3 只认 3 / 4 根；20261014 ZJH Q11a-T1 记住构型

// 20261014 ZJH 评审 A-M6 单笔最多读写的字数（组合根核通道上限）
int AsmPlcMotion::requestWords(int nAxes) {
    return nAxes == 4 ? plcmap::kAxisCur4 + 2 - plcmap::kAxisCur : 6;   // 20261014 ZJH 四轴读当前轴位 B+4..49 一次读完；三轴目标 / 当前轴位各 6 个字
}

// 20261014 ZJH Q11a-T1 驱动自述
AsmDriveInfo AsmPlcMotion::driveInfo() const {
    return AsmDriveInfo{QCoreApplication::translate("AsmPlcMotion", "PLC 寄存器"), false};   // 20261014 ZJH Q11a-T1 被停只撤请求：停不住
}

bool AsmPlcMotion::writeOne(int nOff, quint16 nValue, QString* pErr) {
    align::BvIoError eErr = align::BvIoError::None;   // 20261010 ZJH 失败分类
    QString strMsg;                                   // 20261010 ZJH 通道原文
    if (m_pIo->writeWords(m_nBase + nOff, QVector<quint16>{nValue}, &eErr, &strMsg)) return true;   // 20261010 ZJH 写成
    if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "写 PLC 地址 %1 失败：%2").arg(m_nBase + nOff).arg(strMsg);
    return false;
}

bool AsmPlcMotion::waitInPos(quint16 nWant, qint64 nDeadlineMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    while (true) {
        // 20261010 ZJH 停止旗：立刻退（调用方负责把请求字撤回 0）
        if (pStop && pStop->load()) {
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "运动被中止");
            return false;
        }
        QVector<quint16> vec;                             // 20261010 ZJH 读到的到位字
        align::BvIoError eErr = align::BvIoError::None;   // 20261010 ZJH 失败分类
        QString strMsg;                                   // 20261010 ZJH 通道原文
        if (!m_pIo->readWords(m_nBase + plcmap::kInPos, 1, &vec, &eErr, &strMsg)) {
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "读到位信号失败：%1").arg(strMsg);
            return false;
        }
        if (vec.value(0) == nWant) return true;   // 20261010 ZJH 等到了
        if (nowMs() >= nDeadlineMs) {   // 20261014 ZJH Q11a-T2 单调时钟
            if (pbTimeout) *pbTimeout = true;   // 20261010 ZJH 超时
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "等 PLC 到位信号超时（地址 %1 应为 %2）").arg(m_nBase + plcmap::kInPos).arg(nWant);
            return false;
        }
        // 20261010 ZJH 隔一会儿再读。20261014 ZJH 评审 A-M3：按片睡（轮询周期可配到 1000 ms，整段睡会让停止慢 1 s）、不越过截止
        const qint64 nUntil = std::min(nowMs() + static_cast<qint64>(m_nPollMs), nDeadlineMs);   // 20261014 ZJH 这一次至多睡到这里
        while (!(pStop && pStop->load())) {   // 20261014 ZJH 片间看停止旗
            const qint64 nLeft = nUntil - nowMs();   // 20261014 ZJH 还剩多久
            if (nLeft <= 0) break;                   // 20261014 ZJH 睡够了
            QThread::msleep(static_cast<unsigned long>(std::min<qint64>(nLeft, 50)));   // 20261014 ZJH 睡一片
        }
    }
}

bool AsmPlcMotion::moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261014 ZJH 先当没超时
    // 20261014 ZJH Q11a-T1（Q4 A-7）：接的不是 XYθ 平台——三根实轴不是虚拟 X / Y / D；拒、一个字都不写
    if (m_eKind != align::StageKind::Xyd) {
        // 20261014 ZJH 点名构型、说要经平台换算
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "PLC 运动输出接的是 %1 平台的实轴：要经平台换算才能当虚拟 XYθ 用").arg(asmStageKindNameOf(m_eKind));
        return false;   // 20261014 ZJH 不写
    }
    // 20261011 ZJH Q4-T3 XYθ：虚拟轴就是 3 根实轴；四轴 PLC 在 moveAxes 里按轴数不对拒（要经平台换算）
    align::AxisVec v;   // 20261011 ZJH 3 根实轴
    v.nCount = 3;
    v.arrV = {target.dX, target.dY, target.dD, 0.0};
    return moveAxes(v, nTimeoutMs, pStop, pbTimeout, pErr);
}

bool AsmPlcMotion::moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261010 ZJH 先当没超时
    // 20261011 ZJH Q4-T3 轴数不对：一个字都不写
    if (target.nCount != m_nAxes) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "PLC 运动输出有 %1 根实轴，下发的目标有 %2 根（轴数不对）").arg(m_nAxes).arg(target.nCount);
        return false;
    }
    if (!m_pIo) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "PLC 运动输出没有接通信通道");
        return false;
    }
    // 20261010 ZJH 已经在停：一个字都不写（不给 PLC 发一个马上又撤的运动请求）
    if (pStop && pStop->load()) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "运动被中止");
        return false;
    }
    const qint64 nDeadlineMs = nowMs() + nTimeoutMs;   // 20261010 ZJH 整个握手共用一个截止；20261014 ZJH Q11a-T2 单调时钟
    // 20261011 ZJH Q2a-T6 ⓪ 第 0 相（Q1 M1）：到位字残留 1（上一次握手 PLC 没清）——先等它回 0，再写目标、抬请求。
    // 不等的话，抬请求后第一眼读到的「到位 1」是上一次的，平台还没动就当到位了；等不到就一个字都不写
    {
        bool bStaleTimeout = false;   // 20261011 ZJH 等清 0 超时
        QString strStale;             // 20261011 ZJH 等清 0 失败的原因
        if (!waitInPos(0, nDeadlineMs, pStop, &bStaleTimeout, &strStale)) {
            if (pbTimeout) *pbTimeout = bStaleTimeout;
            if (pErr) {
                *pErr = bStaleTimeout ? QCoreApplication::translate("AsmPlcMotion", "上一次的到位信号没清（地址 %1 一直是 1），不能抬新的运动请求")
                                            .arg(m_nBase + plcmap::kInPos)
                                      : strStale;   // 20261011 ZJH 中止 / 读失败：原因照给
            }
            return false;
        }
    }
    // 20261010 ZJH ① 写目标（六个字一帧）。20261011 ZJH Q4-T3 前三根实轴占 X / Y / D 的字；四轴时第 4 根另写 B+52..53，都在抬请求之前
    QVector<quint16> vecTarget;   // 20261010 ZJH 编码后的目标
    if (!encodeAxis(align::Axis3{target.arrV[0], target.arrV[1], target.arrV[2]}, &vecTarget, pErr)) return false;
    QVector<quint16> vecTarget4;  // 20261011 ZJH Q4-T3 第 4 根（两个字）
    if (m_nAxes == 4) {
        qint32 n4 = 0;   // 20261011 ZJH × 1000 的整数
        if (!scaleToInt(target.arrV[3], &n4)) {
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "第 4 根实轴的目标 %1 写不进 PLC（超出 32 位或不是有限数）").arg(target.arrV[3]);
            return false;
        }
        vecTarget4 = QVector<quint16>(2, 0);
        putI32(&vecTarget4, 0, n4);
    }
    align::BvIoError eErr = align::BvIoError::None;
    QString strMsg;
    if (!m_pIo->writeWords(m_nBase + plcmap::kMoveTarget, vecTarget, &eErr, &strMsg)) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "写运动目标失败：%1").arg(strMsg);
        return false;
    }
    if (m_nAxes == 4 && !m_pIo->writeWords(m_nBase + plcmap::kMoveTarget4, vecTarget4, &eErr, &strMsg)) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "写第 4 根实轴的运动目标失败：%1").arg(strMsg);
        return false;
    }
    // 20261010 ZJH ② 请求 1
    {
        QString strReqErr;   // 20261029 ZJH 抬请求失败的原因
        if (!writeOne(plcmap::kMoveReq, 1, &strReqErr)) {
            // 20261029 ZJH 审核 A3-3（同周期交换 A-I3、插件驱动 A-I1；ADR 0022）：应答超时不等于没送到——PLC 可能已收下请求、在走。
            // 尽力把请求撤回 0：不撤的话请求字悬在 1，PLC 置的到位 1 一直不清，之后每一笔都卡在第 0 相「上一次的到位信号没清」
            QString strResetErr;                                                 // 20261029 ZJH 撤请求失败的原因
            const bool bReset = writeOne(plcmap::kMoveReq, 0, &strResetErr);     // 20261029 ZJH 尽力写一次请求 0
            if (pErr) {   // 20261029 ZJH 调用方要原因才写
                if (bReset) {   // 20261029 ZJH 撤回写进去了：仍说清可能已送到、撤请求不等于停轴
                    *pErr = QCoreApplication::translate("AsmPlcMotion", "抬运动请求失败：%1（可能已送到，PLC 可能在走）；已撤回运动请求（PLC 是否停轴由 PLC 程序定），等平台停稳再操作")
                                .arg(strReqErr);
                } else {        // 20261029 ZJH 撤回也没写进去：两个原因都说
                    *pErr = QCoreApplication::translate("AsmPlcMotion", "抬运动请求失败：%1（可能已送到，PLC 可能在走）；撤回运动请求也失败：%2")
                                .arg(strReqErr, strResetErr);
                }
            }
            return false;   // 20261029 ZJH 这一笔算失败（不等到位：PLC 走没走不知道）
        }
    }
    // 20261010 ZJH ③ 等到位 1；失败（超时 / 中止 / 读失败）也要把请求撤回 0，不留一个悬着的运动请求
    QString strWaitErr;   // 20261010 ZJH 等待的失败原因
    const bool bArrived = waitInPos(1, nDeadlineMs, pStop, pbTimeout, &strWaitErr);
    QString strResetErr;  // 20261010 ZJH 撤请求的失败原因
    const bool bReset = writeOne(plcmap::kMoveReq, 0, &strResetErr);   // 20261010 ZJH ④ 请求 0
    if (!bArrived) {
        // 20261014 ZJH Q11a-T2（裁定 Q11a-R6）：被停时请求已撤回，但撤请求不等于停轴——说清楚，别让人以为平台停住了。
        // 20261014 ZJH 评审 A-I4 / B-I1：超时优先（超时后恰好又按了停，仍按超时说）；撤请求那一笔也失败时如实说「PLC 可能还在走」
        const bool bTimedOut = pbTimeout && *pbTimeout;          // 20261014 ZJH 是超时（不是被停 / 读失败）
        const bool bStopped = !bTimedOut && pStop && pStop->load();   // 20261014 ZJH 是被停
        if (pErr) {   // 20261014 ZJH 调用方要原因才写
            if (bStopped && bReset) {   // 20261014 ZJH 被停、撤请求写进去了
                // 20261014 ZJH 说清撤请求不等于停轴
                *pErr = QCoreApplication::translate("AsmPlcMotion", "运动被中止：已撤回运动请求（PLC 是否停轴由 PLC 程序定），等平台停稳再操作");
            } else if (bStopped) {   // 20261014 ZJH 被停、撤请求没写进去
                // 20261014 ZJH 如实说 PLC 可能还在走
                *pErr = QCoreApplication::translate("AsmPlcMotion", "运动被中止，但撤回运动请求失败：%1（PLC 可能还在走）").arg(strResetErr);
            } else if (!bReset) {   // 20261014 ZJH 超时 / 读失败、撤请求也失败：两个原因都说
                // 20261014 ZJH 超时 / 读失败与撤请求失败两个原因都说
                *pErr = QCoreApplication::translate("AsmPlcMotion", "%1；撤回运动请求也失败：%2（PLC 可能还在走）").arg(strWaitErr, strResetErr);
            } else {
                *pErr = strWaitErr;   // 20261014 ZJH 超时 / 读失败：原因照给
            }
        }
        return false;
    }
    if (!bReset) {
        if (pErr) *pErr = strResetErr;
        return false;
    }
    // 20261010 ZJH ⑤ 等到位清 0：握手收尾，下一次下发从干净状态起（给 PLC 同样的截止，至少留 100 ms）
    return waitInPos(0, qMax(nDeadlineMs, nowMs() + 100), pStop, pbTimeout, pErr);   // 20261014 ZJH Q11a-T2 单调时钟
}

bool AsmPlcMotion::currentAxis(align::Axis3* pOut, QString* pErr) {
    // 20261014 ZJH Q11a-T1（Q4 A-7）：接的不是 XYθ 平台——实轴读数不是虚拟位姿，拒
    if (m_eKind != align::StageKind::Xyd) {
        // 20261014 ZJH 点名构型、说要经平台换算
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "PLC 运动输出接的是 %1 平台的实轴：要经平台换算才能读虚拟轴位").arg(asmStageKindNameOf(m_eKind));
        return false;   // 20261014 ZJH 读不了
    }
    // 20261011 ZJH Q4-T3 XYθ 才能直接当虚拟轴读；四轴要经平台换算
    if (m_nAxes != 3) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "PLC 运动输出有 %1 根实轴，要经平台换算才能读虚拟轴位").arg(m_nAxes);
        return false;
    }
    align::AxisVec v;   // 20261011 ZJH 3 根实轴
    if (!readAxes(&v, pErr)) return false;
    if (pOut) *pOut = align::Axis3{v.arrV[0], v.arrV[1], v.arrV[2]};
    return true;
}

bool AsmPlcMotion::readAxes(align::AxisVec* pOut, QString* pErr) {
    if (!m_pIo) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "PLC 运动输出没有接通信通道");
        return false;
    }
    QVector<quint16> vec;                             // 20261010 ZJH 当前轴位六个字（四轴时一直读到 B+49）
    align::BvIoError eErr = align::BvIoError::None;
    QString strMsg;
    // 20261012 ZJH Q4 评审 A-11：四轴时 B+4..49 一次读完——分两次读，平台在动或 PLC 刷新跨在两次之间时四根读数不是同一帧
    const int nWords = m_nAxes == 4 ? plcmap::kAxisCur4 + 2 - plcmap::kAxisCur : 6;
    if (!m_pIo->readWords(m_nBase + plcmap::kAxisCur, nWords, &vec, &eErr, &strMsg) || vec.size() < nWords) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "读当前轴位失败：%1").arg(strMsg);
        return false;
    }
    align::Axis3 a;   // 20261010 ZJH 前三根
    if (!decodeAxis(vec, 0, &a)) {
        if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "当前轴位解不出来");
        return false;
    }
    align::AxisVec out;   // 20261011 ZJH Q4-T3 实轴
    out.nCount = m_nAxes;
    out.arrV = {a.dX, a.dY, a.dD, 0.0};
    if (m_nAxes == 4) out.arrV[3] = intToScale(getI32(vec, plcmap::kAxisCur4 - plcmap::kAxisCur));   // 20261011 ZJH 第 4 根：B+48..49（同一次读出来的）
    if (pOut) *pOut = out;
    return true;
}

}   // namespace quartz::assembly
