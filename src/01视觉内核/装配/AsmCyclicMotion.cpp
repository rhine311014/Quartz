// 20261014 ZJH Q11a-T3 周期交换（现场总线 / 网关式）实轴驱动（设计 docs/superpowers/specs/2026-10-14-quartz-q11a-motion-adapters-design.md §3；
// 整分支评审修正后的握手见头文件）
#include "AsmCyclicMotion.h"
#include "Clock.h"            // foundation::nowUs：单调时钟（截止时刻）
#include <QCoreApplication>   // QCoreApplication::translate
#include <QThread>            // 轮询间隔
#include "Watchdog.h"        // 20261106 ZJH 现场简化 P4：长等待里喂本线程的看门狗
#include <algorithm>          // std::min / std::max

namespace quartz::assembly {

namespace {

constexpr qint64 s_nSliceMs = 50;   // 20261014 ZJH 等待的一片（评审 A-M3：轮询周期可配到 1000 ms，整段睡会让停止慢 1 s）

// 20261014 ZJH 单调时钟的毫秒（截止时刻用；墙钟被对时一改会提前超时或多等）
qint64 nowMs() {
    return foundation::nowUs() / 1000;   // 20261014 ZJH 微秒 → 毫秒
}

// 20261014 ZJH 十六进制四位（状态字给人看：0x0005）
QString hex4(quint16 n) {
    return QStringLiteral("0x%1").arg(n, 4, 16, QLatin1Char('0'));   // 20261014 ZJH 补零到四位
}

// 20261014 ZJH 停止旗此刻为真
bool stopped(const std::atomic_bool* pStop) {
    return pStop && pStop->load();   // 20261014 ZJH 没给停止旗 = 不停
}

}   // namespace

// 20261031 ZJH 构造：借用字读写，留一份设置，轴数传 4 才是四轴、其余一律按 3
AsmCyclicMotion::AsmCyclicMotion(vision::IWordIo* pIo, const AsmCyclicDef& def, int nAxes, int nPollMs)
    : m_pIo(pIo), m_def(def), m_nAxes(nAxes == 4 ? 4 : 3), m_nPollMs(nPollMs < 1 ? 1 : nPollMs) {}   // 20261014 ZJH 只认 3 / 4 根；周期至少 1 ms

// 20261031 ZJH 驱动自述：周期交换，停不停得住看最近一次置停止位成没成
AsmDriveInfo AsmCyclicMotion::driveInfo() const {
    // 20261014 ZJH 被停置停止位：停得住；最近一次置停止位失败时如实报停不住（评审 A-I4）
    return AsmDriveInfo{QCoreApplication::translate("AsmCyclicMotion", "周期交换"), !m_bHaltFailed.load()};
}

// 20261031 ZJH 序号的下一个值：加 1，回绕时跳过 0
quint16 AsmCyclicMotion::nextSeq(quint16 nEcho) {
    const quint16 n = static_cast<quint16>(nEcho + 1u);   // 20261014 ZJH +1（65535 回绕成 0）
    return n == 0 ? quint16(1) : n;                        // 20261014 ZJH 跳过 0（0 永远不算指令）
}

// 20261031 ZJH 新序号：回显的下一个，撞上输出块里悬着的序号就再下一个
quint16 AsmCyclicMotion::pickSeq(quint16 nEcho, quint16 nOutSeq) {
    const quint16 n = nextSeq(nEcho);                      // 20261014 ZJH 回显的下一个
    return n == nOutSeq ? nextSeq(n) : n;                  // 20261014 ZJH 撞上悬着的那个：再下一个（与回显、悬着的都不同）
}

// 20261031 ZJH 状态字与回显的一句话（报错带上，现场对照监视）
QString AsmCyclicMotion::statusText(const InBlock& in) const {
    // 20261014 ZJH 现场对照 PLC / 网关的监视用（数先写成字，一次多参数替换）
    return QCoreApplication::translate("AsmCyclicMotion", "状态字 %1、回显 %2").arg(hex4(in.nStatus), QString::number(in.nEcho));
}

// 20261031 ZJH 把置停止位的结果写成一句话，接在报错后面
QString AsmCyclicMotion::haltOutcome(bool bHalted, const QString& strHaltErr) const {
    if (bHalted) return QCoreApplication::translate("AsmCyclicMotion", "已置停止位");   // 20261014 ZJH 置上了
    // 20261014 ZJH 置不上：说清执行机构可能还在走（评审 A-I4 / B-I1：不说不实的话）
    return QCoreApplication::translate("AsmCyclicMotion", "置停止位也失败：%1（执行机构可能还在走）").arg(strHaltErr);
}

// 20261031 ZJH 一次读完输入块，解出状态、回显、故障码与各轴实际位置
bool AsmCyclicMotion::readIn(InBlock* pOut, QString* pErr) {
    if (!m_pIo) {   // 20261014 ZJH 没接通道
        // 20261031 ZJH 原因：没接通道
        if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "周期交换没有接通信通道");
        return false;   // 20261014 ZJH 读不了
    }
    const int nWords = cyclicmap::inWords(m_nAxes);   // 20261014 ZJH 输入块字数
    QVector<quint16> vec;                             // 20261014 ZJH 读到的字
    vision::WordIoError eErr = vision::WordIoError::None;   // 20261014 ZJH 失败分类（这里只要原文）
    QString strMsg;                                   // 20261014 ZJH 通道原文
    // 20261014 ZJH 一次读完：状态、回显、位置要是同一拍的（分两次读时执行机构可能在中间刷新）
    if (!m_pIo->readWords(m_def.nInBase, nWords, &vec, &eErr, &strMsg) || vec.size() < nWords) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名输入块地址、字数与通道原文
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "读周期交换的输入块（地址 %1 起 %2 个字）失败：%3")
                        .arg(QString::number(m_def.nInBase), QString::number(nWords), strMsg);   // 20261014 ZJH 一次多参数替换（通道原文里可能带 %）
        }
        return false;   // 20261014 ZJH 读失败
    }
    InBlock in;                                        // 20261014 ZJH 解出来
    in.nStatus = vec.at(cyclicmap::kStatus);           // 20261014 ZJH 状态字
    in.nEcho = vec.at(cyclicmap::kEcho);               // 20261014 ZJH 回显序号
    in.nFault = vec.at(cyclicmap::kFault);             // 20261014 ZJH 故障码
    in.actual.nCount = m_nAxes;                        // 20261014 ZJH 实际位置的根数
    in.bActualOk = true;                               // 20261014 ZJH 先当解得出
    for (int k = 0; k < m_nAxes; ++k) {                // 20261014 ZJH 逐根解
        double d = 0.0;                                // 20261014 ZJH 这一根
        if (!getValue(vec, cyclicmap::kActual + 2 * k, m_def.eFormat, m_def.eOrder, &d)) {  // 20261031 ZJH 这一根解不出
            in.bActualOk = false;                      // 20261014 ZJH 解不出（浮点 NaN / 无穷 / 非规格化）
            if (in.nBadAxis < 0) in.nBadAxis = k;      // 20261014 ZJH 记第一根
            continue;                                  // 20261014 ZJH 接着看下一根
        }
        in.actual.arrV[static_cast<std::size_t>(k)] = d;   // 20261014 ZJH 收下
    }
    if (pOut) *pOut = in;   // 20261014 ZJH 交回
    return true;            // 20261014 ZJH 读成
}

// 20261031 ZJH 读输出块头两个字：控制字与序号
bool AsmCyclicMotion::readOutHead(quint16* pCtrl, quint16* pSeq, QString* pErr) {
    QVector<quint16> vec;                             // 20261014 ZJH 读到的两个字
    vision::WordIoError eErr = vision::WordIoError::None;   // 20261014 ZJH 失败分类
    QString strMsg;                                   // 20261014 ZJH 通道原文
    // 20261031 ZJH 一次读两个字，读失败或字数不够都算失败
    if (!m_pIo->readWords(m_def.nOutBase + cyclicmap::kCtrl, 2, &vec, &eErr, &strMsg) || vec.size() < 2) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名输出块地址与通道原文
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "读周期交换的输出块头（地址 %1 起两个字）失败：%2")
                        .arg(QString::number(m_def.nOutBase), strMsg);
        }
        return false;   // 20261014 ZJH 读失败
    }
    if (pCtrl) *pCtrl = vec.at(cyclicmap::kCtrl);   // 20261014 ZJH 控制字（停止位置没置着）
    if (pSeq) *pSeq = vec.at(cyclicmap::kSeq);      // 20261014 ZJH 输出块里此刻的序号（可能是上一笔悬着的）
    return true;                                    // 20261014 ZJH 读成
}

// 20261031 ZJH 置停止位：只写控制字，结果记进「m_bHaltFailed」
bool AsmCyclicMotion::writeHalt(QString* pErr) {
    vision::WordIoError eErr = vision::WordIoError::None;   // 20261014 ZJH 失败分类
    QString strMsg;                                   // 20261014 ZJH 通道原文
    const bool bOk = m_pIo && m_pIo->writeWords(m_def.nOutBase + cyclicmap::kCtrl, QVector<quint16>{cyclicmap::kCtrlHalt}, &eErr, &strMsg);   // 20261014 ZJH 置停止位
    m_bHaltFailed.store(!bOk);                        // 20261014 ZJH 记下结果（驱动自述跟着它）
    if (bOk) return true;                             // 20261014 ZJH 置上了
    if (pErr) {  // 20261031 ZJH 置不上且调用方要原因：说清是哪种
        // 20261014 ZJH 评审 B-m5：通道在、原文为空时不说「没有接通信通道」
        *pErr = !m_pIo ? QCoreApplication::translate("AsmCyclicMotion", "没有接通信通道")
              : strMsg.isEmpty() ? QCoreApplication::translate("AsmCyclicMotion", "写失败（通道没给原因）")
                                 : strMsg;
    }
    return false;   // 20261014 ZJH 置不上
}

// 20261031 ZJH 装配时预置输出块头：控制字置停止、序号置 0
bool AsmCyclicMotion::primeHalt(QString* pErr) {
    if (!m_pIo) {   // 20261014 ZJH 没接通道
        // 20261031 ZJH 原因：没接通道
        if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "周期交换没有接通信通道");
        return false;  // 20261031 ZJH 预置不了
    }
    vision::WordIoError eErr = vision::WordIoError::None;   // 20261014 ZJH 失败分类
    QString strMsg;                                   // 20261014 ZJH 通道原文
    // 20261014 ZJH {控制字 = 停止, 序号 = 0}：序号 0 永远不算指令，停止位等下一笔下发时清
    if (m_pIo->writeWords(m_def.nOutBase + cyclicmap::kCtrl, QVector<quint16>{cyclicmap::kCtrlHalt, 0}, &eErr, &strMsg)) return true;
    if (pErr) *pErr = strMsg;   // 20261014 ZJH 通道原文
    return false;               // 20261014 ZJH 写不进
}

// 20261031 ZJH 隔一个轮询周期：按片睡、不越过截止，被停就立刻回假
bool AsmCyclicMotion::waitPoll(qint64 nDeadlineMs, const std::atomic_bool* pStop) const {
    const qint64 nUntil = std::min(nowMs() + static_cast<qint64>(m_nPollMs), nDeadlineMs);   // 20261014 ZJH 这一次至多睡到这里（不越过截止）
    while (true) {  // 20261031 ZJH 一片一片睡，片间看停止旗
        if (stopped(pStop)) return false;                    // 20261014 ZJH 被停：立刻回
        const qint64 nLeft = nUntil - nowMs();               // 20261014 ZJH 还剩多久
        if (nLeft <= 0) return true;                         // 20261014 ZJH 睡够了
        QThread::msleep(static_cast<unsigned long>(std::min(nLeft, s_nSliceMs)));   // 20261014 ZJH 睡一片
        foundation::Watchdog::instance().beatCurrentThread();   // 20261106 ZJH 现场简化 P4：等到位每片喂一下看门狗（同 AsmPlcMotion）
    }
}

// 20261031 ZJH 下发实轴目标：编目标、读状态、写目标、清停止位、发新序号、轮询到位
bool AsmCyclicMotion::moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) {
    if (pbTimeout) *pbTimeout = false;   // 20261014 ZJH 先当没超时
    if (target.nCount != m_nAxes) {      // 20261014 ZJH 轴数不对：一个字都不写
        if (pErr) {                      // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名两边各几根
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "周期交换有 %1 根实轴，下发的目标有 %2 根（轴数不对）")
                        .arg(QString::number(m_nAxes), QString::number(target.nCount));
        }
        return false;                    // 20261031 ZJH 一个字都没写
    }
    if (!m_pIo) {                        // 20261014 ZJH 没接通道
        // 20261031 ZJH 原因：没接通道
        if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "周期交换没有接通信通道");
        return false;                    // 20261031 ZJH 一个字都没写
    }
    if (stopped(pStop)) {                // 20261014 ZJH 已经在停：一个字都不写（不给执行机构发一个马上又停的指令）
        // 20261031 ZJH 原因：被中止
        if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "运动被中止");
        return false;                    // 20261031 ZJH 一个字都没写
    }
    // 20261014 ZJH 目标先编好：编不进（非有限 / 超范围）就一个字都不写。vecTail = O+1 起：序号 + 全部目标
    QVector<quint16> vecTail(1 + 2 * m_nAxes, 0);
    for (int k = 0; k < m_nAxes; ++k) {  // 20261031 ZJH 逐根编进 vecTail（下标 0 留给序号）
        const double d = target.arrV[static_cast<std::size_t>(k)];   // 20261014 ZJH 第 k 根目标
        // 20261031 ZJH 这一根编不进（非有限或超出格式范围）
        if (!putValue(&vecTail, 1 + 2 * k, d, m_def.eFormat, m_def.eOrder)) {
            if (pErr) {                  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：点名第几根、目标值与数值格式
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "第 %1 根实轴的目标 %2 写不进周期交换（%3：超出范围或不是有限数）")
                            .arg(QString::number(k + 1), QString::number(d), asmWordFormatText(m_def.eFormat));
            }
            return false;  // 20261031 ZJH 一个字都没写
        }
    }
    const qint64 nDeadlineMs = nowMs() + nTimeoutMs;   // 20261014 ZJH 整次共用一个截止（单调时钟）
    // 20261014 ZJH ⓪ 读输入块与输出块头：有故障不下发；没就绪且停止位没置着不下发
    InBlock in;
    if (!readIn(&in, pErr)) return false;               // 20261014 ZJH 读不到：什么都没写
    quint16 nCtrl = 0;                                  // 20261014 ZJH 输出块此刻的控制字
    quint16 nOutSeq = 0;                                // 20261014 ZJH 输出块此刻的序号
    if (!readOutHead(&nCtrl, &nOutSeq, pErr)) return false;  // 20261031 ZJH 读输出块头：拿此刻的控制字与悬着的序号
    if (in.nStatus & cyclicmap::kStFault) {                  // 20261031 ZJH 执行机构报故障
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名故障码与状态，说先复位
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "执行机构报故障（故障码 %1，%2），没下发：先在 PLC / 网关那边复位故障")
                        .arg(QString::number(in.nFault), statusText(in));
        }
        return false;  // 20261031 ZJH 一个字都没写
    }
    const bool bHaltSet = (nCtrl & cyclicmap::kCtrlHalt) != 0;   // 20261014 ZJH 停止位置着（上一笔留下的或装配时预置的）
    if (!(in.nStatus & cyclicmap::kStReady) && !bHaltSet) {      // 20261014 ZJH 停止位没置着却不就绪：执行机构自己的事
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名就绪位地址与状态
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "执行机构没就绪（输入块地址 %1 的就绪位为 0，%2），没下发")
                        .arg(QString::number(m_def.nInBase + cyclicmap::kStatus), statusText(in));
        }
        return false;  // 20261031 ZJH 一个字都没写
    }
    vision::WordIoError eErr = vision::WordIoError::None;   // 20261014 ZJH 失败分类
    QString strMsg;                                   // 20261014 ZJH 通道原文
    // 20261014 ZJH ① 一笔写 O+1 起：序号 = 此刻的回显（没有新指令；悬着的上一笔随之作废）、全部目标。控制字不碰（评审 A-I1）
    vecTail[0] = in.nEcho;
    // 20261031 ZJH 写序号（等于回显）与全部目标
    if (!m_pIo->writeWords(m_def.nOutBase + cyclicmap::kSeq, vecTail, &eErr, &strMsg)) {
        if (pErr) {  // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名地址与通道原文
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "写周期交换的目标（地址 %1 起）失败：%2；没发新指令")
                        .arg(QString::number(m_def.nOutBase + cyclicmap::kSeq), strMsg);
        }
        return false;   // 20261014 ZJH 序号还是回显：执行机构不会因这一笔走
    }
    // 20261014 ZJH ①b 停止位置着：单独清掉（停止是中止，清 0 不续走），再等就绪（评审 B-S1：MC_Stop 一类写法停止位为 1 时掉就绪）
    if (bHaltSet) {
        // 20261031 ZJH 单独把控制字清 0
        if (!m_pIo->writeWords(m_def.nOutBase + cyclicmap::kCtrl, QVector<quint16>{0}, &eErr, &strMsg)) {
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：点名控制字地址与通道原文
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "清周期交换的停止位（地址 %1）失败：%2；没发新指令")
                            .arg(QString::number(m_def.nOutBase + cyclicmap::kCtrl), strMsg);
            }
            return false;   // 20261014 ZJH 停止位还置着、没有新指令：执行机构不会走
        }
        // 20261031 ZJH 清停止位之后等就绪：读失败、故障、被停、截止都出循环
        while (true) {
            InBlock cur;               // 20261014 ZJH 这一拍
            QString strRead;           // 20261014 ZJH 读失败的原因
            if (!readIn(&cur, &strRead)) {  // 20261031 ZJH 读不到输入块
                QString strHalt;       // 20261014 ZJH 置不上停止位的原因
                // 20261031 ZJH 尽力置回停止位，结果如实说
                const bool bHalted = writeHalt(&strHalt);
                // 20261031 ZJH 原因：读失败的原因加置停止位结果
                if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "%1；没发新指令，%2").arg(strRead, haltOutcome(bHalted, strHalt));
                return false;          // 20261031 ZJH 没发新指令
            }
            if (cur.nStatus & cyclicmap::kStFault) {   // 20261014 ZJH 清停止位之后报故障
                QString strHalt;                       // 20261031 ZJH 置不上停止位的原因
                const bool bHalted = writeHalt(&strHalt);  // 20261031 ZJH 置回停止位
                if (pErr) {  // 20261031 ZJH 调用方要原因才写
                    // 20261031 ZJH 原因：故障码、状态与置停止位结果
                    *pErr = QCoreApplication::translate("AsmCyclicMotion", "执行机构报故障（故障码 %1，%2），没发新指令，%3")
                                .arg(QString::number(cur.nFault), statusText(cur), haltOutcome(bHalted, strHalt));
                }
                return false;  // 20261031 ZJH 没发新指令
            }
            if (cur.nStatus & cyclicmap::kStReady) break;   // 20261014 ZJH 就绪了：去发新指令
            if (stopped(pStop) || nowMs() >= nDeadlineMs) break;   // 20261014 ZJH 被停 / 截止：交给下面统一说
            if (!waitPoll(nDeadlineMs, pStop)) break;       // 20261014 ZJH 睡的时候被停
        }
    }
    // 20261014 ZJH 发新指令之前再看一眼停止旗与截止（评审 A-M3：前面的读写可能把时限用光、或这时按了停）
    if (stopped(pStop) || nowMs() >= nDeadlineMs) {
        const bool bStop = stopped(pStop);   // 20261014 ZJH 被停（否则是截止）
        QString strHalt;                     // 20261014 ZJH 置不上停止位的原因
        // 20261031 ZJH 没发新指令也置回停止位
        const bool bHalted = writeHalt(&strHalt);
        if (!bStop && pbTimeout) *pbTimeout = true;  // 20261031 ZJH 不是被停就是截止：按超时报
        if (pErr) {        // 20261031 ZJH 调用方要原因才写
            if (bStop) {   // 20261014 ZJH 被停
                // 20261031 ZJH 原因：被中止，加置停止位结果
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "运动被中止（新指令没发出去），%1").arg(haltOutcome(bHalted, strHalt));
            } else if (bHaltSet) {   // 20261014 ZJH 清了停止位、等就绪等到截止
                // 20261031 ZJH 原因：等就绪超时，加置停止位结果
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "等执行机构就绪超时（%1 ms，停止位清过了），没发新指令，%2")
                            .arg(QString::number(nTimeoutMs), haltOutcome(bHalted, strHalt));
            } else {       // 20261014 ZJH 前面的读写就把时限用光了
                // 20261031 ZJH 原因：时限已用光，加置停止位结果
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "等执行机构到位超时（%1 ms，新指令还没发出去），%2")
                            .arg(QString::number(nTimeoutMs), haltOutcome(bHalted, strHalt));
            }
        }
        return false;  // 20261031 ZJH 新指令没发
    }
    // 20261014 ZJH ② 一笔写 {控制字 0, 新序号}：停止位只和新指令一起清；新序号与回显、悬着的序号都不同（评审 A-I2）
    const quint16 nSeq = pickSeq(in.nEcho, nOutSeq);
    // 20261031 ZJH 一笔写控制字 0 与新序号
    if (!m_pIo->writeWords(m_def.nOutBase + cyclicmap::kCtrl, QVector<quint16>{0, nSeq}, &eErr, &strMsg)) {
        QString strHalt;   // 20261014 ZJH 评审 A-I3：应答超时不等于没送到——尽力置停止位
        // 20261031 ZJH 尽力置停止位
        const bool bHalted = writeHalt(&strHalt);
        if (pErr) {        // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：写失败但可能已送到，加置停止位结果
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "写周期交换的新指令（地址 %1 起）失败：%2（可能已送到，执行机构可能在走），%3")
                        .arg(QString::number(m_def.nOutBase + cyclicmap::kCtrl), strMsg, haltOutcome(bHalted, strHalt));
        }
        return false;  // 20261031 ZJH 这一笔算失败
    }
    // 20261014 ZJH ③ 轮询输入块
    while (true) {
        if (stopped(pStop)) {   // 20261014 ZJH 被停：置停止位
            QString strHalt;    // 20261014 ZJH 置不上停止位的原因
            // 20261031 ZJH 置停止位
            const bool bHalted = writeHalt(&strHalt);
            if (pErr) {         // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：被中止，按置停止位成没成两种说法
                *pErr = bHalted ? QCoreApplication::translate("AsmCyclicMotion", "运动被中止：已置停止位（执行机构按约定停轴）")
                                : QCoreApplication::translate("AsmCyclicMotion", "运动被中止，但置停止位失败：%1（执行机构可能还在走）").arg(strHalt);
            }
            return false;               // 20261031 ZJH 交回失败
        }
        InBlock cur;                    // 20261014 ZJH 这一拍的输入块
        QString strRead;                // 20261014 ZJH 读失败的原因
        if (!readIn(&cur, &strRead)) {  // 20261014 ZJH 读不到：通道出事了，照样试着停轴，结果如实说（评审 A-I4）
            QString strHalt;            // 20261031 ZJH 置不上停止位的原因
            const bool bHalted = writeHalt(&strHalt);  // 20261031 ZJH 尽力置停止位
            // 20261031 ZJH 原因：读失败的原因加置停止位结果
            if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "%1；%2").arg(strRead, haltOutcome(bHalted, strHalt));
            return false;               // 20261031 ZJH 交回失败
        }
        if (cur.nStatus & cyclicmap::kStFault) {   // 20261014 ZJH 走的途中出故障
            QString strHalt;                       // 20261031 ZJH 置不上停止位的原因
            const bool bHalted = writeHalt(&strHalt);  // 20261031 ZJH 置停止位
            if (pErr) {  // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：故障码、状态与置停止位结果
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "执行机构报故障（故障码 %1，%2），%3")
                            .arg(QString::number(cur.nFault), statusText(cur), haltOutcome(bHalted, strHalt));
            }
            return false;                 // 20261031 ZJH 交回失败
        }
        if (cur.nEcho == nSeq && (cur.nStatus & cyclicmap::kStInPos)) {   // 20261014 ZJH 这一笔到位
            m_bHaltFailed.store(false);   // 20261014 ZJH 走到位了：停得住的自述恢复
            return true;                  // 20261031 ZJH 到位：成功
        }
        if (nowMs() >= nDeadlineMs) {   // 20261014 ZJH 截止到：置停止位（视觉放弃之后不让它接着走）
            QString strHalt;            // 20261031 ZJH 置不上停止位的原因
            const bool bHalted = writeHalt(&strHalt);  // 20261031 ZJH 置停止位
            if (pbTimeout) *pbTimeout = true;          // 20261031 ZJH 告诉调用方是超时
            if (pErr) {                 // 20261031 ZJH 调用方要原因才写
                // 20261031 ZJH 原因：超时毫秒、序号、状态与置停止位结果
                *pErr = QCoreApplication::translate("AsmCyclicMotion", "等执行机构到位超时（%1 ms；序号 %2，%3），%4")
                            .arg(QString::number(nTimeoutMs), QString::number(nSeq), statusText(cur), haltOutcome(bHalted, strHalt));
            }
            return false;               // 20261031 ZJH 交回失败
        }
        waitPoll(nDeadlineMs, pStop);   // 20261014 ZJH 隔一个周期再读（被停时立刻回，下一圈开头处理）
    }
}

// 20261031 ZJH 读当前实轴：一次读完输入块，状态字全 0 或位置解不出都拒
bool AsmCyclicMotion::readAxes(align::AxisVec* pOut, QString* pErr) {
    InBlock in;                                  // 20261014 ZJH 输入块
    if (!readIn(&in, pErr)) return false;        // 20261014 ZJH 读不到
    if (in.nStatus == 0) {                       // 20261014 ZJH 评审 A-M5：状态字全 0（网关断总线清零、执行机构没上电）——位置不可信
        // 20261031 ZJH 原因：状态字全 0，位置不可信
        if (pErr) *pErr = QCoreApplication::translate("AsmCyclicMotion", "周期交换的输入块状态字为 0（网关断总线或执行机构没上电），实际位置不可信");
        return false;  // 20261031 ZJH 读不了
    }
    if (!in.bActualOk) {                         // 20261014 ZJH 实际位置解不出（故障位不影响读位置，解不出才失败）
        if (pErr) {    // 20261031 ZJH 调用方要原因才写
            // 20261031 ZJH 原因：点名第几根、地址、数值格式与字序
            *pErr = QCoreApplication::translate("AsmCyclicMotion", "周期交换的第 %1 根实轴实际位置解不出（地址 %2 起两个字，%3、%4；字序或格式配反时常见）")
                        .arg(QString::number(in.nBadAxis + 1), QString::number(m_def.nInBase + cyclicmap::kActual + 2 * in.nBadAxis),
                             asmWordFormatText(m_def.eFormat), asmWordOrderText(m_def.eOrder));
        }
        return false;  // 20261031 ZJH 读不了
    }
    if (pOut) *pOut = in.actual;                 // 20261014 ZJH 交回
    return true;                                 // 20261014 ZJH 读成
}

}   // namespace quartz::assembly
