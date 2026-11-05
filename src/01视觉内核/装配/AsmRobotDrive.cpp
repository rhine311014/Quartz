// 20261012 ZJH Q9a 机械手实轴驱动（见 AsmRobotDrive.h）
#include "AsmRobotDrive.h"

#include <QCoreApplication>   // QCoreApplication::translate：原因文字
#include <QElapsedTimer>      // 截止时刻（单调时钟）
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

// 20261012 ZJH 现在（毫秒，单调时钟）。20261012 ZJH Q9a 评审 B-A1：原来用墙钟——Windows 上约 15.6 ms 一跳、还跟着系统校时跳，
// 往前跳会让「等到位」提前判超时（机械手其实还在走）
qint64 nowMs() {
    static const QElapsedTimer s_clock = [] {   // 20261012 ZJH 进程里第一次用时起表（静态局部变量的初始化是线程安全的）
        QElapsedTimer t;   // 20261012 ZJH 单调时钟
        t.start();         // 20261031 ZJH 起表
        return t;          // 20261012 ZJH 交出起好的表
    }();
    return s_clock.elapsed();   // 20261012 ZJH 起表以来的毫秒（只读，多线程同时问无妨）
}

// 20261012 ZJH 两个角度之差折到 (−180, 180]（度）
double angleDiffDeg(double dA, double dB) {
    double d = std::fmod(dA - dB, 360.0);   // 20261012 ZJH 先折到 (−360, 360)
    if (d > 180.0) d -= 360.0;              // 20261031 ZJH 大于 180：减一圈
    if (d <= -180.0) d += 360.0;            // 20261031 ZJH 小于等于 −180：加一圈，落到 (−180, 180]
    return d;   // 20261012 ZJH 交回
}

// 20261012 ZJH 「停止旗只停等」的原因：机械手不归视觉停
QString stoppedText() {
    // 20261031 ZJH 交回原因：说清机械手可能还在走
    return QCoreApplication::translate("AsmRobotDrive", "运动被中止：机械手可能还在走（视觉停不了机械手），等它停稳再操作");
}

}   // namespace

// 20261031 ZJH 构造：借用文本通道，留一份协议设置
AsmRobotDrive::AsmRobotDrive(IAsmLineIo* pIo, AsmRobotMotionDef def) : m_pIo(pIo), m_def(std::move(def)) {}

// 20261031 ZJH 下发 X / Y / Rz：必要时先读当前位姿，发 MOVE 等应答，再等到位，任何一步失败都不重发
bool AsmRobotDrive::moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261012 ZJH 先当没超时
    // 20261012 ZJH 轴数不对：一行都不发
    if (target.nCount != 3) {
        // 20261031 ZJH 原因：点名下发了几根
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动输出要 3 根实轴（X / Y / Rz），下发的目标有 %1 根").arg(target.nCount));
    }
    // 20261031 ZJH 没接文本通道：一行都不发
    if (!m_pIo) return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动输出没有接文本通道"));
    // 20261012 ZJH 已经在停：不发（不给机械手发一个马上又不等的运动）
    if (pStop && pStop->load()) return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "运动被中止"));
    const qint64 nDeadlineMs = nowMs() + std::max(0, nTimeoutMs);   // 20261012 ZJH 整个动作共用一个截止
    // 20261012 ZJH Q9b-T6 模板有增量占位：下发前先读一次当前位姿（增量要相对此刻的位置算；读不到就不发，裁定 Q9b-R8）
    align::AxisVec cur;                                              // 20261012 ZJH 下发前的当前位姿
    const bool bNeedCur = asmRobotMoveNeedsCurrent(m_def);           // 20261012 ZJH 要不要读
    if (bNeedCur) {                  // 20261031 ZJH 模板有增量占位：先读当前位姿
        QString strReadErr;          // 20261012 ZJH 读不到的原因
        bool bReadTimeout = false;   // 20261013 ZJH Q9b 评审 A-M3：读位姿超时（报成运动超时，不报配置错）
        // 20261013 ZJH 这一问的时限不超过剩下的；拿到迟到的应答 / 到位行再问一次（读位姿可以重问，运动命令才不重发）
        auto readMs = [&]() { return static_cast<int>(std::min<qint64>(m_def.nAckTimeoutMs, std::max<qint64>(1, nDeadlineMs - nowMs()))); };
        PosRead eRead = readPos(&cur, readMs(), &strReadErr, &bReadTimeout);  // 20261031 ZJH 读一次当前位姿
        if (eRead == PosRead::Stale) eRead = readPos(&cur, readMs(), &strReadErr, &bReadTimeout);  // 20261031 ZJH 拿到迟到的上一笔行：再问一次
        if (eRead != PosRead::Ok) {  // 20261031 ZJH 还是没读到：不发
            if (pbTimeout) *pbTimeout = bReadTimeout;  // 20261031 ZJH 读位姿超时就按运动超时报
            // 20261031 ZJH 原因：带上读不到的原因
            return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "读不到机械手当前位姿，增量运动没发：%1").arg(strReadErr));
        }
        // 20261013 ZJH Q9b 评审 A-M3：读的时候被停了——不发（机械手还没动；发了又不等就是「它在走、没人等」）
        if (pStop && pStop->load()) return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "运动被中止"));
        // 20261013 ZJH Q9b 评审 A-M3：读位姿用掉了大半时限——剩下的不到「应答时限与总时限小的那个」的一半就不发、按超时报
        //（发了只剩一点点等应答，十有八九报「没应答（不重发）」而机械手照走）
        const qint64 nNeedMs = std::max<qint64>(1, std::min<qint64>(m_def.nAckTimeoutMs, std::max(0, nTimeoutMs)) / 2);   // 20261013 ZJH 至少要剩这么多
        if (nDeadlineMs - nowMs() < nNeedMs) {  // 20261031 ZJH 剩下的时间不够等一次应答
            if (pbTimeout) *pbTimeout = true;   // 20261031 ZJH 按超时报
            // 20261031 ZJH 原因：读位姿用掉了大半时限
            return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "读当前位姿用掉了大半时限，剩下的不够等一次应答：增量运动没发（把运动时限调大）"));
        }
    }
    // 20261012 ZJH ① 发 MOVE，等应答（单独限时；不重发）
    const QByteArray line = asmRobotFormatMove(m_def, target, bNeedCur ? &cur : nullptr);   // 20261012 ZJH 这一行
    QByteArray reply;            // 20261012 ZJH 应答
    bool bAckTimeout = false;    // 20261012 ZJH 应答超时
    QString strIoErr;            // 20261012 ZJH 通道的原因
    const int nAckMs = static_cast<int>(std::min<qint64>(m_def.nAckTimeoutMs, std::max<qint64>(1, nDeadlineMs - nowMs())));   // 20261012 ZJH 应答时限不超过剩下的
    // 20261031 ZJH 发 MOVE 等应答：没应答或没发成都不重发
    if (!m_pIo->request(line, &reply, nAckMs, &bAckTimeout, &strIoErr)) {
        if (pbTimeout) *pbTimeout = bAckTimeout;  // 20261031 ZJH 应答超时就按超时报
        // 20261012 ZJH Q9a 评审 B-M6：超时才说「没应答」；没连上、没轮到、写失败说「没发成」（通道的原因里说清发没发出）。「不重发」只在这里说一次
        if (bAckTimeout) {
            // 20261031 ZJH 原因：没应答，点名发的那一行
            return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手没应答「%1」：%2（运动命令不重发）").arg(QString::fromUtf8(line), strIoErr));
        }
        // 20261031 ZJH 原因：没发成，点名发的那一行
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动命令「%1」没发成：%2（不重发）").arg(QString::fromUtf8(line), strIoErr));
    }
    QString strRest;   // 20261012 ZJH 关键字之后
    // 20261031 ZJH 应答是出错关键字：机械手拒了
    if (asmRobotLineIs(m_def.strError, reply, &strRest)) {
        // 20261031 ZJH 原因：取关键字之后的原因，没有就用整行
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手拒绝运动：%1").arg(strRest.isEmpty() ? QString::fromUtf8(reply) : strRest));
    }
    // 20261031 ZJH 不是「接了」的关键字：看不懂
    if (!asmRobotLineIs(m_def.strAck, reply)) {
        // 20261031 ZJH 原因：说要什么开头、实际来了什么
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手的应答看不懂（要「%1」开头）：%2").arg(m_def.strAck, QString::fromUtf8(reply)));
    }
    // 20261012 ZJH ② 等到位：DONE 或轮询。核到位拿机械手真正收到的目标（按小数位取整过，Q9a 评审 A-I5）
    const align::AxisVec sent = asmRobotSentAxes(m_def, target, bNeedCur ? &cur : nullptr);   // 20261012 ZJH Q9b-T6 增量轴 = 当前 + 收到的增量
    // 20261031 ZJH 按设置等到位：等到位行，或轮询位姿
    return m_def.bWaitDone ? waitDone(sent, nDeadlineMs, nTimeoutMs, pStop, pbTimeout, pErr) : pollInPos(sent, nDeadlineMs, nTimeoutMs, pStop, pbTimeout, pErr);
}

// 20261031 ZJH 等对端主动来的到位行：出错行就失败，到位行之后改读位姿核对
bool AsmRobotDrive::waitDone(const align::AxisVec& sent, qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    // 20261012 ZJH 至多 50 ms 一片：取对端主动来的行、看停止旗
    while (nowMs() < nDeadlineMs) {
        if (pStop && pStop->load()) return fail(pErr, stoppedText());  // 20261031 ZJH 被停：只停等，说机械手可能还在走
        const int nWaitMs = static_cast<int>(std::min<qint64>(kSliceMs, nDeadlineMs - nowMs()));   // 20261012 ZJH 这一片
        QByteArray line;               // 20261012 ZJH 来的一行
        const qint64 nT0 = nowMs();    // 20261012 ZJH 这一片从几时起
        // 20261031 ZJH 这一片没取到行
        if (!m_pIo->takeLine(&line, std::max(1, nWaitMs))) {
            // 20261012 ZJH Q9a 评审 A-M7：取行立刻返回假（通道停了 / 解绑了）时别空转——睡完这一片
            const qint64 nRest = nWaitMs - (nowMs() - nT0);   // 20261012 ZJH 这一片还剩多久
            if (nRest > 0) QThread::msleep(static_cast<unsigned long>(nRest));  // 20261031 ZJH 睡完这一片剩下的
            continue;
        }
        // 20261012 ZJH 到位行：上一笔迟到的也长这样（没有序号）——读一次位姿核对，没到这一笔的目标就改轮询到位（Q9a 评审 A-I1）
        if (asmRobotLineIs(m_def.strDone, line)) return pollInPos(sent, nDeadlineMs, nTimeoutMs, pStop, pbTimeout, pErr);
        QString strRest;   // 20261012 ZJH 出错的原因
        // 20261031 ZJH 来的是出错行：运动失败
        if (asmRobotLineIs(m_def.strError, line, &strRest)) {
            // 20261031 ZJH 原因：取关键字之后的原因，没有就用整行
            return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动出错：%1").arg(strRest.isEmpty() ? QString::fromUtf8(line) : strRest));
        }
        // 20261012 ZJH 别的行（心跳、调试输出）：不当回事，接着等
    }
    if (pStop && pStop->load()) return fail(pErr, stoppedText());   // 20261012 ZJH 最后一片里停的也算停
    if (pbTimeout) *pbTimeout = true;  // 20261031 ZJH 截止到了还没到位行：按超时报
    // 20261031 ZJH 原因：多少 ms 内没等到哪个关键字
    return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手 %1 ms 内没报到位（等「%2」）").arg(nTimeoutMs).arg(m_def.strDone));
}

// 20261031 ZJH 轮询位姿直到走到目标：没回音不算失败，拒了或看不懂立刻失败
bool AsmRobotDrive::pollInPos(const align::AxisVec& sent, qint64 nDeadlineMs, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    align::AxisVec last;       // 20261012 ZJH 最后读到的
    bool bHaveLast = false;    // 20261012 ZJH 读到过
    QString strNoReply;        // 20261012 ZJH 最近一次读位姿没回音的原因（空 = 最近一次答上了）
    // 20261031 ZJH 截止之前一轮一轮问
    while (nowMs() < nDeadlineMs) {
        if (pStop && pStop->load()) return fail(pErr, stoppedText());  // 20261031 ZJH 被停：只停等
        align::AxisVec cur;   // 20261012 ZJH 此刻
        QString strReadErr;   // 20261012 ZJH 读不出的原因
        // 20261012 ZJH Q9a 评审 A-M6：这一问的时限不超过剩下的
        const int nReadMs = static_cast<int>(std::min<qint64>(m_def.nAckTimeoutMs, std::max<qint64>(1, nDeadlineMs - nowMs())));
        const PosRead eRead = readPos(&cur, nReadMs, &strReadErr);   // 20261012 ZJH 问一次
        if (eRead == PosRead::Ok) {  // 20261031 ZJH 读到位姿
            last = cur;              // 20261031 ZJH 记下最后读到的（超时报错时带上）
            bHaveLast = true;        // 20261031 ZJH 读到过
            strNoReply.clear();      // 20261031 ZJH 这一问答上了：清掉没回音的原因
            // 20261012 ZJH 到位：X / Y 在 mm 门限里、Rz 在度门限里（角度差折到 ±180）；拿机械手收到的（取整过的）目标比
            if (std::fabs(cur.arrV[0] - sent.arrV[0]) <= m_def.dInPosMm && std::fabs(cur.arrV[1] - sent.arrV[1]) <= m_def.dInPosMm
                && std::fabs(angleDiffDeg(cur.arrV[2], sent.arrV[2])) <= m_def.dInPosDeg) {
                return true;                 // 20261031 ZJH 到位：成功
            }
        } else if (eRead == PosRead::Bad) {  // 20261031 ZJH 拒了或看不懂：协议配错
            return fail(pErr, strReadErr);   // 20261012 ZJH 拒了 / 看不懂：协议配错，立刻失败（不重发运动）
        } else {  // 20261031 ZJH 没回音或拿到迟到行：隔一周期再问
            // 20261012 ZJH Q9a 评审 B-A4：没回音（不少控制器走动时不回读位姿、或刚断线在重连）或拿到迟到的上一笔应答 / 到位行——
            // 读位姿不改机械手状态，隔一个周期再问，到截止再按超时报
            strNoReply = strReadErr;
        }
        // 20261012 ZJH 隔一个轮询周期（分片看停止旗）
        const qint64 nUntil = std::min<qint64>(nDeadlineMs, nowMs() + m_def.nPollMs);   // 20261012 ZJH 这一轮睡到
        // 20261031 ZJH 分片睡到这一轮的时刻
        while (nowMs() < nUntil) {
            if (pStop && pStop->load()) return fail(pErr, stoppedText());               // 20261031 ZJH 片间看停止旗
            // 20261031 ZJH 睡一片：不超过 50 ms，至少 1 ms
            QThread::msleep(static_cast<unsigned long>(std::max<qint64>(1, std::min<qint64>(kSliceMs, nUntil - nowMs()))));
        }
    }
    // 20261031 ZJH 截止后再看一眼停止旗：最后一片里停的也算停
    if (pStop && pStop->load()) return fail(pErr, stoppedText());
    if (pbTimeout) *pbTimeout = true;  // 20261031 ZJH 截止到了：按超时报
    const QString strLast = bHaveLast ? QStringLiteral("X %1 Y %2 Rz %3").arg(asmRobotNumber(last.arrV[0], 3), asmRobotNumber(last.arrV[1], 3), asmRobotNumber(last.arrV[2], 3))   // i18n: skip（数）
                                      : QCoreApplication::translate("AsmRobotDrive", "没读到");
    if (!strNoReply.isEmpty()) {   // 20261012 ZJH 最后一问没回音：把原因带上（分得清是机械手不回还是断线）
        // 20261031 ZJH 原因：带上最后读到的位姿与没回音的原因
        return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手 %1 ms 内没走到目标（最后读到 %2；最后一次读位姿：%3）").arg(nTimeoutMs).arg(strLast, strNoReply));
    }
    // 20261031 ZJH 原因：带上最后读到的位姿
    return fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手 %1 ms 内没走到目标（最后读到 %2）").arg(nTimeoutMs).arg(strLast));
}

// 20261014 ZJH Q11a-T1 驱动自述：停止旗只停「等」，停不住机械手
AsmDriveInfo AsmRobotDrive::driveInfo() const {
    return AsmDriveInfo{QCoreApplication::translate("AsmRobotDrive", "机械手文本协议"), false};   // 20261014 ZJH Q11a-T1 视觉停不了机械手
}

// 20261031 ZJH 读当前实轴：用满应答时限，拿到迟到行再问一次
bool AsmRobotDrive::readAxes(align::AxisVec* pOut, QString* pErr) {
    // 20261012 ZJH 读当前：用满应答时限。拿到的是迟到的上一笔应答 / 到位行时再问一次（读位姿可以重问，运动命令才不重发）
    PosRead eRead = readPos(pOut, m_def.nAckTimeoutMs, pErr);
    if (eRead == PosRead::Stale) eRead = readPos(pOut, m_def.nAckTimeoutMs, pErr);  // 20261031 ZJH 迟到行：再问一次
    return eRead == PosRead::Ok;   // 20261012 ZJH 读到了
}

// 20261031 ZJH 发 GETPOS 读一次位姿，按结局分成读到、没回音、迟到行、协议错四种
AsmRobotDrive::PosRead AsmRobotDrive::readPos(align::AxisVec* pOut, int nTimeoutMs, QString* pErr, bool* pbTimeout) {
    if (pbTimeout) *pbTimeout = false;   // 20261013 ZJH 先当没超时
    if (!m_pIo) {                        // 20261031 ZJH 没接文本通道
        fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手运动输出没有接文本通道"));  // 20261031 ZJH 原因：没接通道
        return PosRead::Bad;   // 20261012 ZJH 没接：配置问题
    }
    QByteArray reply;            // 20261012 ZJH 应答
    bool bTimeout = false;       // 20261012 ZJH 超时
    QString strIoErr;            // 20261012 ZJH 通道的原因
    const QByteArray cmd = m_def.strGetPos.trimmed().toUtf8();   // 20261012 ZJH 读位姿命令
    // 20261031 ZJH 发读位姿命令等应答
    if (!m_pIo->request(cmd, &reply, nTimeoutMs, &bTimeout, &strIoErr)) {
        if (pbTimeout) *pbTimeout = bTimeout;   // 20261013 ZJH Q9b 评审 A-M3：交回超时
        // 20261012 ZJH Q9a 评审 B-M6：超时说「没应答」，没发成说「没发成」；两种都是这一问没回音（轮询到位接着问，Q9a 评审 B-A4）
        if (bTimeout) fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手没应答「%1」：%2").arg(QString::fromUtf8(cmd), strIoErr));
        // 20261031 ZJH 原因：没发成
        else fail(pErr, QCoreApplication::translate("AsmRobotDrive", "读位姿命令「%1」没发成：%2").arg(QString::fromUtf8(cmd), strIoErr));
        return PosRead::NoReply;  // 20261031 ZJH 这一问没回音（轮询时接着问）
    }
    QString strRest;   // 20261012 ZJH 拒的原因
    // 20261031 ZJH 应答是出错关键字：机械手拒绝读位姿
    if (asmRobotLineIs(m_def.strError, reply, &strRest)) {
        fail(pErr, QCoreApplication::translate("AsmRobotDrive", "机械手拒绝读位姿：%1").arg(strRest.isEmpty() ? QString::fromUtf8(reply) : strRest));  // 20261031 ZJH 原因：取关键字之后的，没有就用整行
        return PosRead::Bad;   // 20261012 ZJH 机械手明说不回：协议问题
    }
    // 20261012 ZJH Q9a 评审 A-I1：上一笔迟到的「接了」/「到位」行正好落在这一问的窗口里（文本协议没有序号，发前只丢得掉已经到了的）——
    // 不是位姿应答、也不是协议配错：当这一问没算数，再问
    const bool bIsPos = asmRobotLineIs(m_def.strPos, reply);   // 20261012 ZJH 是位姿应答的开头（位姿关键字与应答关键字相同时按位姿认）
    // 20261031 ZJH 应答是不是「接了」或「到位」行（到位关键字为空时不算）
    const bool bIsAckOrDone = asmRobotLineIs(m_def.strAck, reply) || (!m_def.strDone.trimmed().isEmpty() && asmRobotLineIs(m_def.strDone, reply));
    if (!bIsPos && bIsAckOrDone) {  // 20261031 ZJH 不是位姿应答却是迟到的应答或到位行
        fail(pErr, QCoreApplication::translate("AsmRobotDrive", "读位姿拿到的是迟到的「%1」（上一笔的应答或到位行）").arg(QString::fromUtf8(reply)));  // 20261031 ZJH 原因：点名迟到的那一行
        return PosRead::Stale;      // 20261031 ZJH 这一问不算数，调用方再问
    }
    return asmRobotParsePos(m_def, reply, pOut, pErr) ? PosRead::Ok : PosRead::Bad;   // 20261012 ZJH 解析 X / Y / Rz（看不懂 = 协议配错）
}

}   // namespace quartz::assembly
