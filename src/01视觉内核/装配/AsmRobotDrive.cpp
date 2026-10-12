// 20261012 ZJH Q9a 机械手实轴驱动（见 AsmRobotDrive.h）
#include "AsmRobotDrive.h"

#include <QCoreApplication>   // QCoreApplication::translate：原因文字
#include <QDateTime>          // 截止时刻
#include <QThread>            // 轮询的间隔
#include <algorithm>          // std::min / std::max
#include <cmath>              // std::fabs / std::fmod

namespace quartz::assembly {

namespace {

constexpr int kSliceMs = 50;   // 20261012 ZJH 等的时候一片多长（看停止旗的最大间隔）

// 20261012 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261012 ZJH 写出原因
    return false;               // 20261012 ZJH 统一返回失败
}

// 20261012 ZJH 现在（毫秒）
qint64 nowMs() { return QDateTime::currentMSecsSinceEpoch(); }

// 20261012 ZJH 两个角度之差折到 (−180, 180]（度）
double angleDiffDeg(double dA, double dB) {
    double d = std::fmod(dA - dB, 360.0);   // 20261012 ZJH 先折到 (−360, 360)
    if (d > 180.0) d -= 360.0;
    if (d <= -180.0) d += 360.0;
    return d;   // 20261012 ZJH 交回
}

// 20261012 ZJH 「停止旗只停等」的原因：机械手不归视觉停
QString stoppedText() {
    return QCoreApplication::translate("AsmRobotDrive", "运动被中止：机械手可能还在走（视觉停不了机械手），等它停稳再操作");
}

}   // namespace

AsmRobotDrive::AsmRobotDrive(IAsmLineIo* pIo, AsmRobotMotionDef def) : m_pIo(pIo), m_def(std::move(def)) {}

bool AsmRobotDrive::moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261012 ZJH 先当没超时
    // 20261012 ZJH 轴数不对：一行都不发
    if (target.nCount != 3) {
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动输出要 3 根实轴（X / Y / Rz），下发的目标有 %1 根").arg(target.nCount));
    }
    if (!m_pIo) return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动输出没有接文本通道"));
    // 20261012 ZJH 已经在停：不发（不给机械手发一个马上又不等的运动）
    if (pStop && pStop->load()) return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "运动被中止"));
    const qint64 nDeadlineMs = nowMs() + std::max(0, nTimeoutMs);   // 20261012 ZJH 整个动作共用一个截止
    // 20261012 ZJH ① 发 MOVE，等应答（单独限时；不重发）
    const QByteArray line = asmRobotFormatMove(m_def, target);       // 20261012 ZJH 这一行
    QByteArray reply;            // 20261012 ZJH 应答
    bool bAckTimeout = false;    // 20261012 ZJH 应答超时
    QString strIoErr;            // 20261012 ZJH 通道的原因
    const int nAckMs = static_cast<int>(std::min<qint64>(m_def.nAckTimeoutMs, std::max<qint64>(1, nDeadlineMs - nowMs())));   // 20261012 ZJH 应答时限不超过剩下的
    if (!m_pIo->request(line, &reply, nAckMs, &bAckTimeout, &strIoErr)) {
        if (pbTimeout) *pbTimeout = bAckTimeout;
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手没应答「%1」：%2（不重发）").arg(QString::fromUtf8(line), strIoErr));
    }
    QString strRest;   // 20261012 ZJH 关键字之后
    if (asmRobotLineIs(m_def.strError, reply, &strRest)) {
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手拒绝运动：%1").arg(strRest.isEmpty() ? QString::fromUtf8(reply) : strRest));
    }
    if (!asmRobotLineIs(m_def.strAck, reply)) {
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手的应答看不懂（要「%1」开头）：%2").arg(m_def.strAck, QString::fromUtf8(reply)));
    }
    // 20261012 ZJH ② 等到位：DONE 或轮询
    return m_def.bWaitDone ? waitDone(nDeadlineMs, nTimeoutMs, pStop, pbTimeout, pErr) : pollInPos(target, nDeadlineMs, nTimeoutMs, pStop, pbTimeout, pErr);
}

bool AsmRobotDrive::waitDone(qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    // 20261012 ZJH 至多 50 ms 一片：取对端主动来的行、看停止旗
    while (nowMs() < nDeadlineMs) {
        if (pStop && pStop->load()) return fail(pErr, stoppedText());
        const int nWaitMs = static_cast<int>(std::min<qint64>(kSliceMs, nDeadlineMs - nowMs()));   // 20261012 ZJH 这一片
        QByteArray line;   // 20261012 ZJH 来的一行
        if (!m_pIo->takeLine(&line, std::max(1, nWaitMs))) continue;
        if (asmRobotLineIs(m_def.strDone, line)) return true;   // 20261012 ZJH 到位
        QString strRest;   // 20261012 ZJH 出错的原因
        if (asmRobotLineIs(m_def.strError, line, &strRest)) {
            return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动出错：%1").arg(strRest.isEmpty() ? QString::fromUtf8(line) : strRest));
        }
        // 20261012 ZJH 别的行（心跳、调试输出）：不当回事，接着等
    }
    if (pStop && pStop->load()) return fail(pErr, stoppedText());   // 20261012 ZJH 最后一片里停的也算停
    if (pbTimeout) *pbTimeout = true;
    return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手 %1 ms 内没报到位（等「%2」）").arg(nTimeoutMs).arg(m_def.strDone));
}

bool AsmRobotDrive::pollInPos(const align::AxisVec& target, qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    align::AxisVec last;     // 20261012 ZJH 最后读到的
    bool bHaveLast = false;  // 20261012 ZJH 读到过
    while (nowMs() < nDeadlineMs) {
        if (pStop && pStop->load()) return fail(pErr, stoppedText());
        align::AxisVec cur;   // 20261012 ZJH 此刻
        QString strReadErr;   // 20261012 ZJH 读不出的原因
        if (!readAxes(&cur, &strReadErr)) return fail(pErr, strReadErr);   // 20261012 ZJH 读不出：失败（不重发运动）
        last = cur;
        bHaveLast = true;
        // 20261012 ZJH 到位：X / Y 在 mm 门限里、Rz 在度门限里（角度差折到 ±180）
        if (std::fabs(cur.arrV[0] - target.arrV[0]) <= m_def.dInPosMm && std::fabs(cur.arrV[1] - target.arrV[1]) <= m_def.dInPosMm
            && std::fabs(angleDiffDeg(cur.arrV[2], target.arrV[2])) <= m_def.dInPosDeg) {
            return true;
        }
        // 20261012 ZJH 隔一个轮询周期（分片看停止旗）
        const qint64 nUntil = std::min<qint64>(nDeadlineMs, nowMs() + m_def.nPollMs);   // 20261012 ZJH 这一轮睡到
        while (nowMs() < nUntil) {
            if (pStop && pStop->load()) return fail(pErr, stoppedText());
            QThread::msleep(static_cast<unsigned long>(std::max<qint64>(1, std::min<qint64>(kSliceMs, nUntil - nowMs()))));
        }
    }
    if (pStop && pStop->load()) return fail(pErr, stoppedText());
    if (pbTimeout) *pbTimeout = true;
    const QString strLast = bHaveLast ? QStringLiteral("X %1 Y %2 Rz %3").arg(asmRobotNumber(last.arrV[0], 3), asmRobotNumber(last.arrV[1], 3), asmRobotNumber(last.arrV[2], 3))   // i18n: skip（数）
                                      : QCoreApplication::translate("AsmRobotDrive", "没读到");
    return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手 %1 ms 内没走到目标（最后读到 %2）").arg(nTimeoutMs).arg(strLast));
}

bool AsmRobotDrive::readAxes(align::AxisVec* pOut, QString* pErr) {
    if (!m_pIo) return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动输出没有接文本通道"));
    QByteArray reply;            // 20261012 ZJH 应答
    bool bTimeout = false;       // 20261012 ZJH 超时
    QString strIoErr;            // 20261012 ZJH 通道的原因
    const QByteArray cmd = m_def.strGetPos.trimmed().toUtf8();   // 20261012 ZJH 读位姿命令
    if (!m_pIo->request(cmd, &reply, m_def.nAckTimeoutMs, &bTimeout, &strIoErr)) {
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手没应答「%1」：%2").arg(QString::fromUtf8(cmd), strIoErr));
    }
    QString strRest;   // 20261012 ZJH 拒的原因
    if (asmRobotLineIs(m_def.strError, reply, &strRest)) {
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手拒绝读位姿：%1").arg(strRest.isEmpty() ? QString::fromUtf8(reply) : strRest));
    }
    return asmRobotParsePos(m_def, reply, pOut, pErr);   // 20261012 ZJH 解析 X / Y / Rz
}

}   // namespace quartz::assembly
