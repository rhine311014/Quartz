// 20261010 ZJH Q1-6 PLC 寄存器运动输出（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.5、§5.7）
#include "AsmPlcMotion.h"
#include "AsmPlcCodec.h"      // 地址表与编解码
#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>          // 截止时刻（毫秒）
#include <QThread>            // 轮询间隔

namespace quartz::assembly {

AsmPlcMotion::AsmPlcMotion(align::IBvWordIo* pIo, int nBase, int nPollMs, int nAxes)
    : m_pIo(pIo), m_nBase(nBase), m_nPollMs(nPollMs < 1 ? 1 : nPollMs), m_nAxes(nAxes == 4 ? 4 : 3) {}   // 20261011 ZJH Q4-T3 只认 3 / 4 根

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
        if (QDateTime::currentMSecsSinceEpoch() >= nDeadlineMs) {
            if (pbTimeout) *pbTimeout = true;   // 20261010 ZJH 超时
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "等 PLC 到位信号超时（地址 %1 应为 %2）").arg(m_nBase + plcmap::kInPos).arg(nWant);
            return false;
        }
        QThread::msleep(static_cast<unsigned long>(m_nPollMs));   // 20261010 ZJH 隔一会儿再读
    }
}

bool AsmPlcMotion::moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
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
    const qint64 nDeadlineMs = QDateTime::currentMSecsSinceEpoch() + nTimeoutMs;   // 20261010 ZJH 整个握手共用一个截止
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
    if (!writeOne(plcmap::kMoveReq, 1, pErr)) return false;
    // 20261010 ZJH ③ 等到位 1；失败（超时 / 中止 / 读失败）也要把请求撤回 0，不留一个悬着的运动请求
    QString strWaitErr;   // 20261010 ZJH 等待的失败原因
    const bool bArrived = waitInPos(1, nDeadlineMs, pStop, pbTimeout, &strWaitErr);
    QString strResetErr;  // 20261010 ZJH 撤请求的失败原因
    const bool bReset = writeOne(plcmap::kMoveReq, 0, &strResetErr);   // 20261010 ZJH ④ 请求 0
    if (!bArrived) {
        if (pErr) *pErr = strWaitErr;
        return false;
    }
    if (!bReset) {
        if (pErr) *pErr = strResetErr;
        return false;
    }
    // 20261010 ZJH ⑤ 等到位清 0：握手收尾，下一次下发从干净状态起（给 PLC 同样的截止，至少留 100 ms）
    return waitInPos(0, qMax(nDeadlineMs, QDateTime::currentMSecsSinceEpoch() + 100), pStop, pbTimeout, pErr);
}

bool AsmPlcMotion::currentAxis(align::Axis3* pOut, QString* pErr) {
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
    QVector<quint16> vec;                             // 20261010 ZJH 当前轴位六个字
    align::BvIoError eErr = align::BvIoError::None;
    QString strMsg;
    if (!m_pIo->readWords(m_nBase + plcmap::kAxisCur, 6, &vec, &eErr, &strMsg)) {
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
    if (m_nAxes == 4) {   // 20261011 ZJH 第 4 根：B+48..49
        QVector<quint16> vec4;   // 20261011 ZJH 两个字
        if (!m_pIo->readWords(m_nBase + plcmap::kAxisCur4, 2, &vec4, &eErr, &strMsg)) {
            if (pErr) *pErr = QCoreApplication::translate("AsmPlcMotion", "读第 4 根实轴的当前值失败：%1").arg(strMsg);
            return false;
        }
        out.arrV[3] = intToScale(getI32(vec4, 0));
    }
    if (pOut) *pOut = out;
    return true;
}

}   // namespace quartz::assembly
