// 20261015 ZJH Q13a-T4 产线控制块（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §4）
#include "LineControlBlock.h"

#include "Logger.h"   // 20261015 ZJH QZ_LOGx

#include <QCoreApplication>
#include <QThread>

#include <algorithm>

namespace quartz::vision {

namespace {

constexpr std::size_t kMaxErrors = 16;   // 20261015 ZJH 错误队列上限（满了丢最旧）
constexpr int kSleepSliceMs = 10;        // 20261015 ZJH 轮询间隔按片睡（停得及时）

// 20261015 ZJH 32 位整数写进两个字（低字在前，同装配 PLC 通用映射）
void putI32(QVector<quint16>* pWords, int nOff, qint32 nValue) {
    if (!pWords || nOff < 0 || nOff + 1 >= pWords->size()) return;   // 20261015 ZJH 越界什么都不做
    const quint32 nU = static_cast<quint32>(nValue);                  // 20261015 ZJH 按位转无符号
    (*pWords)[nOff] = static_cast<quint16>(nU & 0xFFFFu);             // 20261015 ZJH 低字
    (*pWords)[nOff + 1] = static_cast<quint16>(nU >> 16);             // 20261015 ZJH 高字
}

// 20261015 ZJH 两个字读成 32 位整数（低字在前）；越界返回 0
qint32 getI32(const QVector<quint16>& vecWords, int nOff) {
    if (nOff < 0 || nOff + 1 >= vecWords.size()) return 0;
    const quint32 nU = static_cast<quint32>(vecWords.at(nOff)) | (static_cast<quint32>(vecWords.at(nOff + 1)) << 16);
    return static_cast<qint32>(nU);   // 20261015 ZJH 按位转回有符号
}

}   // namespace

LineControlBlock::LineControlBlock(align::IBvWordIo* pIo, int nBase, int nPollMs, int nHeartbeatMs, ExecuteFn fnExecute)
    : m_pIo(pIo),
      m_nBase(nBase),
      m_nPollMs(std::clamp(nPollMs, 5, 1000)),            // 20261015 ZJH 轮询周期钳到 [5, 1000] ms
      m_nHeartbeatMs(std::clamp(nHeartbeatMs, 100, 10000)),   // 20261015 ZJH 心跳周期钳到 [100, 10000] ms
      m_fnExecute(std::move(fnExecute)) {}

LineControlBlock::~LineControlBlock() {
    stop();   // 20261015 ZJH 线程不能带着悬空的 this 跑
}

int LineControlBlock::requestWords() {
    return std::max(lcbmap::kReadWords, lcbmap::kWriteWords);   // 20261015 ZJH 一次读 4 个、一次写 12 个
}

bool LineControlBlock::start(QString* pErr) {
    if (m_thread.joinable()) {
        if (pErr) *pErr = QCoreApplication::translate("LineControlBlock", "产线控制块已经在跑");
        return false;
    }
    m_bStop.store(false);      // 20261015 ZJH 复位停止旗
    m_phase = Phase::Init;     // 20261015 ZJH 第一拍先看命令码是不是 0（线程还没起，这里独占）
    m_bLinkWasLost = false;
    {
        // 20261015 ZJH Q13a 评审 B-I1：错误队列在这里清（照 MERLIC：插件启动时错误码置 1），不在第一拍清——
        // PLC 晚上电时第一拍要等它上线才走，期间报的自发错误（开机装配失败）原来会被第一拍抹掉
        QMutexLocker lock(&m_mutex);
        m_dequeErr.clear();
        m_bStarted = true;
    }
    m_vecLastWritten.clear();  // 20261015 ZJH 第一次写一定写
    m_thread = std::thread([this] {
        // 20261015 ZJH 轮询：一拍一状态机，异常不外泄（线程里抛出去是进程崩溃）
        while (!m_bStop.load()) {
            try {
                pollOnce();
            } catch (...) {
                QZ_LOGW("产线控制块", QStringLiteral("一拍抛异常（基址 %1）").arg(m_nBase));
            }
            // 20261015 ZJH 按片睡：停的时候最多等一片
            for (int nSlept = 0; nSlept < m_nPollMs && !m_bStop.load(); nSlept += kSleepSliceMs) {
                QThread::msleep(static_cast<unsigned long>(std::min(kSleepSliceMs, m_nPollMs - nSlept)));
            }
        }
    });
    return true;
}

void LineControlBlock::stop() {
    m_bStop.store(true);                         // 20261015 ZJH 停止旗
    if (m_thread.joinable()) m_thread.join();    // 20261015 ZJH 等线程退出（幂等）
    bool bStarted = false;                       // 20261015 ZJH 起过没有（没起过不写）
    {
        QMutexLocker lock(&m_mutex);
        bStarted = m_bStarted;
        m_bStarted = false;                      // 20261015 ZJH 第二次 stop 不重写
    }
    m_bInFlight.store(false);
    if (!bStarted || !m_pIo) return;
    // 20261015 ZJH 写一次停机状态（尽力：写不出去只记日志）——PLC 看到状态码 2、心跳 0，知道视觉走了
    LineStatusSnapshot st;
    {
        QMutexLocker lock(&m_mutex);
        st = m_status;           // 20261015 ZJH 配方号照报
    }
    st.nStateCode = lineStateCode(LineState::Halted, false);   // 20261015 ZJH 2
    st.nBits = 0;                                               // 20261015 ZJH 状态位全灭
    const QVector<quint16> vec = composeBlock(0, st.nStateCode, st.nBits, 0);
    align::BvIoError eErr = align::BvIoError::None;
    QString strMsg;
    if (!m_pIo->writeWords(m_nBase + lcbmap::kWriteBase, vec, &eErr, &strMsg)) {
        QZ_LOGW("产线控制块", QStringLiteral("退出时写停机状态失败：%1").arg(strMsg));
    }
}

void LineControlBlock::setStatus(const LineStatusSnapshot& st) {
    QMutexLocker lock(&m_mutex);
    m_status = st;   // 20261015 ZJH 下一拍写（变了才写）
}

void LineControlBlock::raiseError(quint32 nCode) {
    QMutexLocker lock(&m_mutex);
    pushErrorLocked(nCode, 0);   // 20261015 ZJH 自发错误：原因命令码 0（MERLIC NoCommand）
}

QString LineControlBlock::linkError() const {
    QMutexLocker lock(&m_mutex);
    return m_strLinkErr;
}

quint32 LineControlBlock::shownErrorCode() const {
    QMutexLocker lock(&m_mutex);
    if (!m_bStarted) return linecode::kNotStarted;              // 20261015 ZJH 没起：0
    if (m_dequeErr.empty()) return linecode::kNoError;          // 20261015 ZJH 没有错误：1
    return m_dequeErr.front().nCode;                             // 20261015 ZJH 显示最旧那条未确认的
}

int LineControlBlock::pendingErrors() const {
    QMutexLocker lock(&m_mutex);
    return static_cast<int>(m_dequeErr.size());
}

void LineControlBlock::pushErrorLocked(quint32 nCode, int nCause) {
    // 20261015 ZJH 照 MERLIC：前一个没确认时新错误排队、不覆盖；满了丢最旧并留痕
    if (m_dequeErr.size() >= kMaxErrors) {
        QZ_LOGW("产线控制块", QStringLiteral("错误队列满（%1 条没确认）：丢掉最旧的 0x%2").arg(kMaxErrors).arg(m_dequeErr.front().nCode, 0, 16));
        m_dequeErr.pop_front();
    }
    m_dequeErr.push_back(ErrItem{nCode, nCause});
}

void LineControlBlock::setLink(bool bOk, const QString& strMsg) {
    const bool bWas = m_bLinkOk.exchange(bOk);   // 20261015 ZJH 上一拍通不通
    if (bOk) {
        m_nLinkFailLogged = 0;                   // 20261015 ZJH 通了：下次断开再记
        return;
    }
    {
        QMutexLocker lock(&m_mutex);
        m_strLinkErr = strMsg;                   // 20261015 ZJH 界面 tooltip 用
    }
    // 20261015 ZJH 只在由通转断（或从没通过的第一次）记一条：PLC 掉线时每拍一条会刷屏
    if (bWas || m_nLinkFailLogged == 0) {
        QZ_LOGW("产线控制块", QStringLiteral("读写失败（基址 %1）：%2").arg(m_nBase).arg(strMsg));
        ++m_nLinkFailLogged;
    }
}

QVector<quint16> LineControlBlock::composeBlock(int nAck, int nState, quint16 nBits, quint16 nHeartbeat) {
    QVector<quint16> vec(lcbmap::kWriteWords, 0);   // 20261015 ZJH B+10..21
    ErrItem shown;                                   // 20261015 ZJH 显示的错误
    LineStatusSnapshot st;                           // 20261015 ZJH 配方号
    {
        QMutexLocker lock(&m_mutex);
        shown = m_dequeErr.empty() ? ErrItem{m_bStarted ? linecode::kNoError : linecode::kNotStarted, 0} : m_dequeErr.front();
        st = m_status;
    }
    constexpr int b = lcbmap::kWriteBase;   // 20261015 ZJH 相对状态块起点的偏移
    vec[lcbmap::kAck - b] = static_cast<quint16>(nAck);
    vec[lcbmap::kState - b] = static_cast<quint16>(nState);
    vec[lcbmap::kBits - b] = nBits;
    vec[lcbmap::kErrCause - b] = static_cast<quint16>(shown.nCause);
    putI32(&vec, lcbmap::kErrCode - b, static_cast<qint32>(shown.nCode));
    vec[lcbmap::kHeartbeat - b] = nHeartbeat;
    vec[lcbmap::kVersion - b] = lcbmap::kBlockVersion;
    putI32(&vec, lcbmap::kRecipeNo - b, st.nRecipeNo);
    putI32(&vec, lcbmap::kRecipeCount - b, st.nRecipeCount);
    return vec;   // 20261015 ZJH 交回
}

bool LineControlBlock::writeBlock(bool bForce) {
    LineStatusSnapshot st;   // 20261015 ZJH 此刻要报的产线状态
    {
        QMutexLocker lock(&m_mutex);
        st = m_status;
    }
    // 20261015 ZJH 心跳到点（或第一次写）：计数加一（1..65535 循环、跳过 0），这一拍必写
    if (!m_hbClock.isValid() || m_hbClock.elapsed() >= m_nHeartbeatMs) {
        if (++m_nHeartbeat == 0) m_nHeartbeat = 1;
        m_hbClock.restart();
        bForce = true;
    }
    const QVector<quint16> vec = composeBlock(m_nAck, st.nStateCode, st.nBits, m_nHeartbeat);
    if (!bForce && vec == m_vecLastWritten) return true;   // 20261015 ZJH 没变：不写（串口、慢 PLC 省一笔）
    align::BvIoError eErr = align::BvIoError::None;
    QString strMsg;
    if (!m_pIo->writeWords(m_nBase + lcbmap::kWriteBase, vec, &eErr, &strMsg)) {
        setLink(false, strMsg);
        m_vecLastWritten.clear();   // 20261015 ZJH 没写出去：下一拍一定重写
        return false;
    }
    m_vecLastWritten = vec;   // 20261015 ZJH 记下写出去的
    setLink(true);
    return true;
}

void LineControlBlock::pollOnce() {
    if (!m_pIo) return;   // 20261015 ZJH 没接好：什么都不做
    QVector<quint16> w;                            // 20261015 ZJH B+0..3
    align::BvIoError eErr = align::BvIoError::None;
    QString strMsg;
    // 20261015 ZJH 读不到：这一拍什么都不写（不能凭旧值做判断），下一拍再读
    if (!m_pIo->readWords(m_nBase + lcbmap::kReq, lcbmap::kReadWords, &w, &eErr, &strMsg) || w.size() < lcbmap::kReadWords) {
        setLink(false, strMsg);
        if (m_phase != Phase::Init) m_bLinkWasLost = true;   // 20261015 ZJH 疑点 Q1：起来之后断过（第一拍之前的断开由第一拍自己处理遗留命令）
        return;
    }
    setLink(true);
    const bool bJustRecovered = m_bLinkWasLost;   // 20261015 ZJH 疑点 Q1：这是断开之后第一次读成
    m_bLinkWasLost = false;
    const int nReq = static_cast<int>(w.at(lcbmap::kReq));   // 20261015 ZJH 命令码（16 位无符号读进来；负数会成为 32768 以上，按不认识处理）
    LineArgs args;                                            // 20261015 ZJH 配方号（Q13b 用）
    args.bRecipeIdInUse = w.at(lcbmap::kRecipeInUse) != 0;
    args.nRecipeId = getI32(w, lcbmap::kRecipeId);
    switch (m_phase) {
    case Phase::Init: {
        // 20261015 ZJH 起控制块第一拍：错误码从 0 变 1；Req 非 0 = 起来之前就留在那里的命令——不执行（遗留命令重放是现场最怕的那种，
        // 同装配命令字 Q1 评审 I1），回显并报「遗留命令」，等 PLC 清 0。
        // Q13a 评审 A-C1 / A-I2：写不出去也照常转态、不整拍重来——主站的写失败里有应答超时、校验错，帧可能已被 PLC 收下：
        // 重来的话 PLC 已按回显清了 Req，第二遍读到 0，遗留错误也没了，PLC 以为干净完成。下一拍重写（写失败已清掉「上次写出去的」）
        const bool bStale = nReq != 0;
        m_nAck = bStale ? nReq : 0;
        {
            QMutexLocker lock(&m_mutex);
            m_bStarted = true;   // 20261015 ZJH 用例不经 start 直接走拍时也算起了（队列由 start 清，Q13a 评审 B-I1）
            if (bStale) pushErrorLocked(linecode::kStaleCommand, nReq);   // 20261015 ZJH 第一拍只走一次：只推一遍
        }
        writeBlock(true);   // 20261015 ZJH 成败都往下走（见上）
        if (bStale) QZ_LOGW("产线控制块", QStringLiteral("起控制块时命令码已是 %1（之前就在）：不执行，回显并报遗留命令（基址 %2）").arg(nReq).arg(m_nBase));
        m_phase = bStale ? Phase::Done : Phase::Idle;
        return;
    }
    case Phase::Idle: {
        if (nReq == 0) break;   // 20261015 ZJH 没有命令
        // 20261015 ZJH Q13a 评审疑点 Q1：断开之后恢复的第一次读就看到非 0 命令——分不清是断开期间新写的、还是 PLC 重启后保持型寄存器里
        // 留着的旧命令；照起控制块第一拍的口径不执行：回显、报遗留命令、等清 0
        if (bJustRecovered) {
            m_nAck = nReq;
            {
                QMutexLocker lock(&m_mutex);
                pushErrorLocked(linecode::kStaleCommand, nReq);
            }
            // 20261015 ZJH Q13a 评审 A-C1：写不出去也不撤这条错误、照常转态——回显可能已经送到，PLC 清了 Req 也得看到这条错误；下一拍重写
            writeBlock(true);
            QZ_LOGW("产线控制块", QStringLiteral("读写恢复后命令码已是 %1（断开期间写的或 PLC 重启留下的）：不执行，回显并报遗留命令").arg(nReq));
            m_phase = Phase::Done;
            break;
        }
        // 20261015 ZJH 新命令：先回显（随状态块一起写），照 MERLIC「回显 = 已收到、开始执行」。
        // Q13a 评审 A-C1：回显写失败也照常执行——主站写失败里有应答超时 / 校验错，帧可能已被 PLC 收下（PLC 看到回显、清了 Req，
        // 我们若不执行就成了「没执行却干净完成」：启动没起、停止没停）；真没送到时 PLC 还挂着 Req，下一拍重写回显就是正常握手
        m_nAck = nReq;
        writeBlock(true);
        m_bViolationLogged = false;
        LineCommand eCmd = LineCommand::None;   // 20261015 ZJH 认命令码
        if (!lineCommandFromCode(nReq, &eCmd)) {
            QMutexLocker lock(&m_mutex);
            pushErrorLocked(linecode::kUnknownCommand, nReq);   // 20261015 ZJH 不认识：报错，等 PLC 清 0
            m_phase = Phase::Done;
            break;
        }
        if (eCmd == LineCommand::AcknowledgeError) {
            // 20261015 ZJH 确认错误：弹出队头，显示下一条；空了显示 1（照 MERLIC）
            QMutexLocker lock(&m_mutex);
            if (!m_dequeErr.empty()) m_dequeErr.pop_front();
            m_phase = Phase::Done;
            break;
        }
        if (!m_fnExecute) {
            QMutexLocker lock(&m_mutex);
            pushErrorLocked(linecode::kNotSupported, nReq);   // 20261015 ZJH 没接执行器（组合根接线错）
            m_phase = Phase::Done;
            break;
        }
        // 20261015 ZJH 交给执行器（组合根投回界面线程给产线运行时）；结果放进交接箱，下一拍取
        const quint64 nId = ++m_nSeq;
        {
            QMutexLocker lockBox(&m_pBox->mutex);
            m_pBox->nWantId = nId;
            m_pBox->bReady = false;
        }
        m_bInFlight.store(true);
        m_phase = Phase::Busy;
        const std::shared_ptr<ResultBox> pBox = m_pBox;   // 20261015 ZJH 回调只认箱子：控制块先没了也不悬空
        m_fnExecute(eCmd, args, [pBox, nId](const LineResult& res) {
            QMutexLocker lockBox(&pBox->mutex);
            if (pBox->nWantId != nId) return;   // 20261015 ZJH 不是在等的那一条
            pBox->result = res;
            pBox->bReady = true;
        });
        break;
    }
    case Phase::Busy: {
        LineResult res;      // 20261015 ZJH 结果
        bool bReady = false; // 20261015 ZJH 到了没有
        {
            QMutexLocker lockBox(&m_pBox->mutex);
            bReady = m_pBox->bReady;
            if (bReady) {
                res = m_pBox->result;
                m_pBox->bReady = false;
            }
        }
        if (!bReady) {
            // 20261015 ZJH 还在执行：PLC 改了另一个命令码是违反握手，不理（记一次）
            if (nReq != 0 && nReq != m_nAck && !m_bViolationLogged) {
                QZ_LOGW("产线控制块", QStringLiteral("命令 %1 还在执行，PLC 又写了 %2（违反握手）：不理，等清 0").arg(m_nAck).arg(nReq));
                m_bViolationLogged = true;
            }
            break;
        }
        m_bInFlight.store(false);
        // 20261015 ZJH 失败、或成功但带警告码（优雅停止超时）：进错误队列，原因命令码 = 这一条
        if (!res.bOk || res.nError != linecode::kNoError) {
            QMutexLocker lock(&m_mutex);
            pushErrorLocked(res.nError != linecode::kNoError ? res.nError : linecode::kNotExecutable, m_nAck);
        }
        m_phase = Phase::Done;
        // 20261015 ZJH PLC 可能早就清了 Req（命令执行得比它慢）：同一拍收尾
        if (nReq == 0) {
            m_nAck = 0;
            m_phase = Phase::Idle;
        }
        break;
    }
    case Phase::Done:
        // 20261015 ZJH 已完成：等 PLC 把 Req 清 0 再清回显（命令完成得比 PLC 清 Req 还快时照 MERLIC 等它，期间不重复执行）
        if (nReq == 0) {
            m_nAck = 0;
            m_phase = Phase::Idle;
        } else if (nReq != m_nAck && !m_bViolationLogged) {
            QZ_LOGW("产线控制块", QStringLiteral("命令 %1 已完成、等清 0，PLC 又写了 %2（违反握手）：不理").arg(m_nAck).arg(nReq));
            m_bViolationLogged = true;
        }
        break;
    }
    writeBlock(false);   // 20261015 ZJH 状态块有变化或心跳到点就写
}

}   // namespace quartz::vision
