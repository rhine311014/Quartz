// 20260913 ZJH M4-P2 Task9：假 PLC 夹具实现
// 20261005 ZJH BV 复刻 P1-2（A 阶段 第 7 条）：加 .H 十六进制口径、CR LF、开链路、原文记录、写入钩子、延时 / 迟到重复 /
// 第 N 笔失败、回放模式与 UDP 形态（见头文件）。原有三种方言在不打开新开关时逐字节照旧
#include "FakePlc.h"
#include "协议/ModbusTcp.h"
#include <QHash>
#include <QHostAddress>
#include <QMutex>
#include <QNetworkDatagram>
#include <QPointer>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUdpSocket>
#include <QWaitCondition>

namespace quartz::test {

namespace {

using quartz::comm::ModbusTcp;

void appendBe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>((v >> 8) & 0xFF));
    p->append(static_cast<char>(v & 0xFF));
}
void appendLe16(QByteArray* p, quint16 v) {
    p->append(static_cast<char>(v & 0xFF));
    p->append(static_cast<char>((v >> 8) & 0xFF));
}
quint16 readBe16(const QByteArray& b, int nAt) {
    return static_cast<quint16>((static_cast<quint8>(b[nAt]) << 8) | static_cast<quint8>(b[nAt + 1]));
}
quint16 readLe16(const QByteArray& b, int nAt) {
    return static_cast<quint16>(static_cast<quint8>(b[nAt]) | (static_cast<quint8>(b[nAt + 1]) << 8));
}

// 20261005 ZJH 一个字 → 4 位大写十六进制（KV .H 口径）。与生产代码各写一份是有意的：夹具与被测方共用一份实现的话两边一起错照样对上
QByteArray hex4Upper(quint16 v) {
    return QByteArray::number(v, 16).toUpper().rightJustified(4, '0');   // 20261005 ZJH 只含数字与 A-F，整串转大写安全
}

}   // namespace

// ---------------------------------------------------------------------------
class FakePlc::Impl final : public QThread {
public:
    Impl(Dialect dialect, int nRegisters)
        : m_dialect(dialect), m_regs(nRegisters > 0 ? nRegisters : 1, 0) {}

    ~Impl() override { stopAndWait(); }

    bool listenAndWait(bool bUdp, QString* pErr) {
        m_bUdp = bUdp;   // 20261005 ZJH 线程起来之前定形态，run 里只读
        start();
        QMutexLocker locker(&m_mutex);
        while (m_nPort == 0 && !m_bFailed) m_cond.wait(&m_mutex);
        if (m_bFailed && pErr) *pErr = m_strListenErr;
        return !m_bFailed;
    }

    void stopAndWait() {
        if (!isRunning()) return;
        quit();
        wait();
    }

    quint16 port() {
        QMutexLocker locker(&m_mutex);
        return m_nPort;
    }

    void dropNow() {
        // 20260913 ZJH 必须回到服务端线程里碰 socket。从用例线程直接 abort 是跨线程用 QObject，
        // Debug 版 Qt 会断言，Release 版是数据竞争
        QObject* pCtx = m_pCtx.loadRelaxed();
        if (!pCtx) return;
        QMetaObject::invokeMethod(pCtx, [this] {
            if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; m_rx.clear(); }
        }, Qt::QueuedConnection);
    }

    QVector<quint16> peek(int nAddr, int nCount) const {
        QMutexLocker locker(&m_regMutex);
        if (nAddr < 0 || nCount <= 0 || nAddr + nCount > m_regs.size()) return {};
        return m_regs.mid(nAddr, nCount);
    }

    void poke(int nAddr, const QVector<quint16>& words) {
        QMutexLocker locker(&m_regMutex);
        if (nAddr < 0 || nAddr + words.size() > m_regs.size()) return;
        for (int i = 0; i < words.size(); ++i) m_regs[nAddr + i] = words[i];
    }

    // 20261005 ZJH 延时改寄存器：排到夹具线程，在那里起单次定时器（定时器要活在有事件循环的线程上）
    void pokeAfter(int nAfterMs, int nAddr, const QVector<quint16>& words) {
        QObject* pCtx = m_pCtx.loadRelaxed();   // 夹具线程里的上下文对象；没在跑时为空
        if (!pCtx) { poke(nAddr, words); return; }   // 夹具没在跑：没有事件循环可排，直接改
        QMetaObject::invokeMethod(pCtx, [this, pCtx, nAfterMs, nAddr, words] {
            // 20261005 ZJH 以上下文对象为接收者：夹具停下时它被销毁，没到点的定时器随之作废，不会碰已析构的寄存器
            QTimer::singleShot(nAfterMs > 0 ? nAfterMs : 0, pCtx, [this, nAddr, words] { poke(nAddr, words); });
        }, Qt::QueuedConnection);
    }

    // ---- 配置（用例线程写、夹具线程读，统一走 m_cfgMutex）----
    void setPcLinkTerminator(const QByteArray& term) {
        QMutexLocker lk(&m_cfgMutex);
        m_pcLinkTerm = term.isEmpty() ? QByteArrayLiteral("\r") : term;   // 空值按缺省 CR，免得应答没有结束符把客户端等死
    }
    void failNth(int nRequest, FailKind kind) {
        QMutexLocker lk(&m_cfgMutex);
        m_failMap.insert(nRequest, kind);   // 同一笔重复设置以最后一次为准
    }
    void setWriteHook(WriteHook fn) {
        QMutexLocker lk(&m_cfgMutex);
        m_writeHook = std::move(fn);
    }
    void setReplay(const QList<ReplayStep>& steps) {
        QMutexLocker lk(&m_cfgMutex);
        m_replay = steps;           // 脚本
        m_nReplayPos = 0;           // 从第 0 步开始
        m_bReplay = true;           // 进入回放模式
        m_bReplayBroken = false;    // 清掉上一次的不符状态
        m_lstReplayErr.clear();
    }
    QStringList replayErrors() const {
        QMutexLocker lk(&m_cfgMutex);
        return m_lstReplayErr;
    }
    int replayConsumed() const {
        QMutexLocker lk(&m_cfgMutex);
        return m_nReplayPos;
    }

    // ---- 原文记录 ----
    QList<QByteArray> requestLog() const {
        QMutexLocker lk(&m_logMutex);
        return m_lstReq;
    }
    QList<QByteArray> responseLog() const {
        QMutexLocker lk(&m_logMutex);
        return m_lstResp;
    }
    void clearLogs() {
        QMutexLocker lk(&m_logMutex);
        m_lstReq.clear();
        m_lstResp.clear();
    }

    std::atomic_bool bSilent{false};
    std::atomic_bool bSplit{false};
    std::atomic_bool bCoalesce{false};
    std::atomic_int  nExceptionCode{0};
    std::atomic_int  nRequests{0};
    // 20261005 ZJH BV 复刻扩展的原子开关
    std::atomic_int  nDelayMs{0};          // 应答延时
    std::atomic_int  nLateDupMs{0};        // 迟到重复帧的间隔
    std::atomic_bool bLinkClosed{false};   // PcLink 链路未开
    std::atomic_int  nConnections{0};      // 20261005 ZJH 评审 R1/R2：建立过几次连接（TCP 接受数 / UDP 来源端口变化数）

protected:
    void run() override {
        QObject ctx;                       // 20260913 ZJH 给 dropNow 的排队调用当接收者（20261005 ZJH 也给 pokeAfter 的定时器）
        m_pCtx.storeRelaxed(&ctx);
        if (m_bUdp) {
            runUdp();                      // 20261005 ZJH UDP 形态
        } else {
            runTcp();                      // 原有 TCP 形态
        }
        m_pCtx.storeRelaxed(nullptr);
    }

private:
    // 20261005 ZJH 一笔请求的处置结果
    struct Outcome {
        QByteArray resp;           // 要回的应答（空 = 不回）
        bool       bDrop = false;  // 要断开连接
    };

    void runTcp() {
        QTcpServer server;
        if (!server.listen(QHostAddress::LocalHost, 0)) {
            QMutexLocker locker(&m_mutex);
            m_bFailed = true;
            m_strListenErr = server.errorString();
            m_cond.wakeAll();
            return;
        }
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this, &server] {
            // 20260913 ZJH 只留最后一个连接，与生产侧的 TcpServerTransport 同款语义
            if (m_pSock) { m_pSock->abort(); m_pSock->deleteLater(); }
            m_pSock = server.nextPendingConnection();
            m_rx.clear();
            nConnections.fetch_add(1);   // 20261005 ZJH 评审 R1/R2：计连接次数（用例核「超时不断链」）
            QObject::connect(m_pSock, &QTcpSocket::readyRead, m_pSock, [this] { onData(); });
        });
        {
            QMutexLocker locker(&m_mutex);
            m_nPort = server.serverPort();
            m_cond.wakeAll();
        }
        exec();
        if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; }
    }

    // 20261005 ZJH UDP 形态：绑本机端口，每个数据报当一笔完整请求，应答发回来源（MC 3E 走 UDP 时一帧一个数据报）
    void runUdp() {
        QUdpSocket udp;   // 只在本线程里用
        if (!udp.bind(QHostAddress::LocalHost, 0)) {
            QMutexLocker locker(&m_mutex);
            m_bFailed = true;
            m_strListenErr = udp.errorString();
            m_cond.wakeAll();
            return;
        }
        m_pUdp = &udp;    // 发送时要用（同线程）
        QObject::connect(&udp, &QUdpSocket::readyRead, &udp, [this] { onDatagrams(); });
        {
            QMutexLocker locker(&m_mutex);
            m_nPort = udp.localPort();
            m_cond.wakeAll();
        }
        exec();
        m_pUdp = nullptr;
    }

    // ---- 分帧：与生产侧协议同一套规则，请求方向也适用 ----
    int requestFrameLength(const QByteArray& buf) const {
        switch (m_dialect) {
            case Dialect::ModbusTcp: {
                if (buf.size() < 6) return -1;
                const int nTotal = 6 + readBe16(buf, 4);
                return buf.size() >= nTotal ? nTotal : -1;
            }
            case Dialect::Mc3e: {
                if (buf.size() < 9) return -1;
                const int nTotal = 9 + readLe16(buf, 7);
                return buf.size() >= nTotal ? nTotal : -1;
            }
            case Dialect::PcLink: {
                const qsizetype nIdx = buf.indexOf('\r');   // 20260929 ZJH 行尾符的位置，-1 = 还没收到
                if (nIdx < 0) return -1;
                // 20261005 ZJH 客户端配 CR LF 结束符时把紧跟的 LF 一起算进这一笔（请求原文要逐字节记录）
                if (nIdx + 1 < buf.size() && buf[nIdx + 1] == '\n') return static_cast<int>(nIdx + 2);
                return static_cast<int>(nIdx + 1);   // 20260929 ZJH 接口按 int 报帧长；测试报文几十字节
            }
        }
        return -1;
    }

    void onData() {
        if (!m_pSock) return;
        m_rx += m_pSock->readAll();
        // 20261005 ZJH PcLink：上一笔 CR 之后才到的 LF 会落在缓冲开头，它不是新请求，丢掉
        if (m_dialect == Dialect::PcLink) {
            while (!m_rx.isEmpty() && m_rx[0] == '\n') m_rx.remove(0, 1);
        }
        QByteArray pending;                 // 攒起来供粘包模式一次发出
        int nLen;
        while ((nLen = requestFrameLength(m_rx)) > 0) {
            const QByteArray req = m_rx.left(nLen);
            m_rx.remove(0, nLen);
            const Outcome out = process(req);   // 20261005 ZJH 计数、记录、故障、回放、正常应答都在这里
            if (out.bDrop) {
                // 20261005 ZJH 第 N 笔断开：不回、直接拔线（客户端读到对端断开）
                m_pSock->abort();
                m_pSock = nullptr;
                m_rx.clear();
                return;
            }
            if (out.resp.isEmpty()) continue;
            pending += out.resp;
            if (m_dialect == Dialect::PcLink) {
                while (!m_rx.isEmpty() && m_rx[0] == '\n') m_rx.remove(0, 1);   // 20261005 ZJH 同上：残余 LF 不当请求
            }
        }
        if (pending.isEmpty() || !m_pSock) return;
        transmitTcp(pending);
    }

    // 20261005 ZJH 原样发出（原有的半包 / 粘包 / 直发三种形态，逐字节照旧）
    void writeNow(QTcpSocket* pSock, const QByteArray& pending) {
        if (!pSock || pSock->state() != QAbstractSocket::ConnectedState) return;   // 连接已断：丢掉
        if (bCoalesce.load()) {
            // 20260913 ZJH 造粘包：一次 write 里塞两份应答。客户端必须按 frameLength 只切走第一帧，
            // 且余量不许污染下一次请求
            pSock->write(pending + pending);
            pSock->flush();
        } else if (bSplit.load() && pending.size() > 1) {
            // 20260913 ZJH 造半包：拆两半、中间隔一拍，逼客户端走累积路径
            pSock->write(pending.left(1));
            pSock->flush();
            QThread::msleep(20);
            pSock->write(pending.mid(1));
            pSock->flush();
        } else {
            pSock->write(pending);
            pSock->flush();
        }
    }

    // 20261005 ZJH TCP 发送：没开延时 / 迟到重复时与原来完全一样（当场发）；开了就用单次定时器排到之后发
    void transmitTcp(const QByteArray& pending) {
        const int nDelay = nDelayMs.load();       // 应答延时
        const int nLate = nLateDupMs.load();      // 迟到重复间隔
        QPointer<QTcpSocket> pSock = m_pSock;     // 20261005 ZJH 定时器到点时连接可能已被换掉 / 删掉，QPointer 会变空
        if (nDelay <= 0) {
            writeNow(pSock, pending);             // 原有路径
        } else {
            QTimer::singleShot(nDelay, m_pSock, [this, pSock, pending] { writeNow(pSock, pending); });
        }
        if (nLate > 0) {
            // 20261005 ZJH 迟到重复：同一应答隔一会儿再来一遍，原样直发（不拆不粘），用来照「发送前清接收队列」
            QTimer::singleShot(nDelay + nLate, m_pSock, [pSock, pending] {
                if (!pSock || pSock->state() != QAbstractSocket::ConnectedState) return;
                pSock->write(pending);
                pSock->flush();
            });
        }
    }

    // 20261005 ZJH UDP 收：每个数据报一笔请求
    void onDatagrams() {
        if (!m_pUdp) return;
        while (m_pUdp->hasPendingDatagrams()) {
            const QNetworkDatagram dg = m_pUdp->receiveDatagram();   // 一个完整数据报
            // 20261005 ZJH 评审 R1/R2：来源端口变了 = 客户端重开过传输（UDP 没有连接，按端口近似「连接次数」）
            if (static_cast<quint16>(dg.senderPort()) != m_nLastUdpPeerPort) {
                m_nLastUdpPeerPort = static_cast<quint16>(dg.senderPort());   // 记下新来源
                nConnections.fetch_add(1);              // 算一次新连接
            }
            const Outcome out = process(dg.data());                  // 同一套处置
            if (out.bDrop || out.resp.isEmpty()) continue;           // UDP 没有连接可断：Drop 等同不回
            transmitUdp(out.resp, dg.senderAddress(), static_cast<quint16>(dg.senderPort()));
        }
    }

    // 20261005 ZJH UDP 发：发回请求的来源地址；延时与迟到重复同 TCP
    void transmitUdp(const QByteArray& resp, const QHostAddress& peer, quint16 nPeerPort) {
        const int nDelay = nDelayMs.load();
        const int nLate = nLateDupMs.load();
        auto send = [this, resp, peer, nPeerPort] {
            if (m_pUdp) m_pUdp->writeDatagram(resp, peer, nPeerPort);
        };
        if (nDelay <= 0) send();
        else QTimer::singleShot(nDelay, m_pUdp, send);
        if (nLate > 0) QTimer::singleShot(nDelay + nLate, m_pUdp, send);
    }

    // 20261005 ZJH 一笔请求的统一处置：计数 → 记录请求 → 第 N 笔故障 → 静默 → 回放 → 正常应答 → 记录应答
    Outcome process(const QByteArray& req) {
        const int nIndex = nRequests.fetch_add(1) + 1;   // 本笔是第几笔（从 1 起）
        {
            QMutexLocker lk(&m_logMutex);
            m_lstReq.append(req);                         // 请求原文
        }
        Outcome out;
        bool bHandled = false;   // 20261005 ZJH 故障 / 静默 / 回放已决定了结果
        bool bFail = false;                      // 本笔是否在「第 N 笔失败」表里
        FailKind eFail = FailKind::Silent;       // 失败形态
        {
            // 20261005 ZJH 只在锁里查表，拼应答放到锁外：nakFor 会再取 m_cfgMutex（读结束符），QMutex 不可重入
            QMutexLocker lk(&m_cfgMutex);
            const auto it = m_failMap.constFind(nIndex);
            if (it != m_failMap.cend()) {
                bFail = true;
                eFail = it.value();
            }
        }
        if (bFail) {
            bHandled = true;
            switch (eFail) {
                case FailKind::Silent: break;                         // 不回
                case FailKind::Drop:   out.bDrop = true; break;       // 断开
                case FailKind::Nak:    out.resp = nakFor(req); break;  // 拒绝应答
            }
        }
        if (!bHandled && bSilent.load()) bHandled = true;   // 20260913 ZJH 收下不回：造超时
        if (!bHandled) {
            QMutexLocker lk(&m_cfgMutex);
            if (m_bReplay) {
                bHandled = true;
                if (m_bReplayBroken) {
                    // 20261005 ZJH 已经不符过：之后一律不回，让被测方超时停下，第一处不符留在记录里
                } else if (m_nReplayPos >= m_replay.size()) {
                    m_lstReplayErr << QStringLiteral("第 %1 笔请求超出回放脚本（共 %2 步）：%3")
                                          .arg(nIndex).arg(m_replay.size()).arg(FakePlc::printable(req));
                    m_bReplayBroken = true;
                } else if (req != m_replay[m_nReplayPos].expectRequest) {
                    m_lstReplayErr << QStringLiteral("第 %1 步不符：期望 %2，实收 %3")
                                          .arg(m_nReplayPos + 1)
                                          .arg(FakePlc::printable(m_replay[m_nReplayPos].expectRequest), FakePlc::printable(req));
                    m_bReplayBroken = true;
                } else {
                    out.resp = m_replay[m_nReplayPos].response;   // 吻合：回脚本里的固定应答
                    ++m_nReplayPos;
                }
            }
        }
        if (!bHandled) out.resp = handle(req);   // 正常应答（读写寄存器）
        {
            QMutexLocker lk(&m_logMutex);
            m_lstResp.append(out.resp);           // 应答原文（不回的记空）
        }
        return out;
    }

    // 20261005 ZJH 本方言的拒绝应答（第 N 笔 Nak 用）
    QByteArray nakFor(const QByteArray& req) const {
        switch (m_dialect) {
            case Dialect::ModbusTcp: {
                quint16 nTrans = 0;
                quint8 nUnit = 0;
                QByteArray pdu;
                if (!ModbusTcp::parseMbap(req, &nTrans, &nUnit, &pdu, nullptr) || pdu.isEmpty()) return QByteArray();
                QByteArray p;
                p.append(static_cast<char>(static_cast<quint8>(pdu[0]) | 0x80));   // 功能码最高位置 1
                p.append(static_cast<char>(4));                                     // 异常码 4：从站设备故障
                return ModbusTcp::buildMbap(nTrans, nUnit, p);
            }
            case Dialect::Mc3e:   return buildMc3eResponse(0xC059, QByteArray());   // 指令错误
            case Dialect::PcLink: return QByteArrayLiteral("E0") + pcLinkTerm();     // 软元件号错
        }
        return QByteArray();
    }

    QByteArray pcLinkTerm() const {
        QMutexLocker lk(&m_cfgMutex);
        return m_pcLinkTerm;
    }

    // ---- 寄存器存取，越界返回 false 供上层回异常 ----
    bool readRegs(int nAddr, int nCount, QVector<quint16>* pOut) const {
        QMutexLocker locker(&m_regMutex);
        if (nAddr < 0 || nCount <= 0 || nAddr + nCount > m_regs.size()) return false;
        *pOut = m_regs.mid(nAddr, nCount);
        return true;
    }
    bool writeRegs(int nAddr, const QVector<quint16>& words) {
        bool bOk = false;
        {
            QMutexLocker locker(&m_regMutex);
            if (nAddr >= 0 && !words.isEmpty() && nAddr + words.size() <= m_regs.size()) {
                for (int i = 0; i < words.size(); ++i) m_regs[nAddr + i] = words[i];
                bOk = true;
            }
        }
        // 20261005 ZJH 写成功后调钩子（锁外：钩子里要 peek / poke）
        if (bOk) {
            WriteHook fn;
            {
                QMutexLocker lk(&m_cfgMutex);
                fn = m_writeHook;
            }
            if (fn) fn(nAddr, words);
        }
        return bOk;
    }

    QByteArray handle(const QByteArray& req) {
        switch (m_dialect) {
            case Dialect::ModbusTcp: return handleModbus(req);
            case Dialect::Mc3e:      return handleMc3e(req);
            case Dialect::PcLink:    return handlePcLink(req);
        }
        return QByteArray();
    }

    QByteArray handleModbus(const QByteArray& req) {
        quint16 nTrans = 0;
        quint8  nUnit = 0;
        QByteArray pdu;
        QString strErr;
        if (!ModbusTcp::parseMbap(req, &nTrans, &nUnit, &pdu, &strErr) || pdu.isEmpty()) return QByteArray();

        const quint8 nFc = static_cast<quint8>(pdu[0]);
        const int    nInjected = nExceptionCode.load();
        auto exception = [&](quint8 nCode) {
            QByteArray p;
            p.append(static_cast<char>(nFc | 0x80));
            p.append(static_cast<char>(nCode));
            return ModbusTcp::buildMbap(nTrans, nUnit, p);
        };
        if (nInjected != 0) return exception(static_cast<quint8>(nInjected));

        if (nFc == 0x03 && pdu.size() >= 5) {
            const int nAddr = readBe16(pdu, 1);
            const int nQty  = readBe16(pdu, 3);
            QVector<quint16> vals;
            if (!readRegs(nAddr, nQty, &vals)) return exception(2);   // 非法数据地址
            QByteArray p;
            p.append(static_cast<char>(0x03));
            p.append(static_cast<char>(nQty * 2));
            for (quint16 w : vals) appendBe16(&p, w);
            return ModbusTcp::buildMbap(nTrans, nUnit, p);
        }
        if (nFc == 0x06 && pdu.size() >= 5) {
            const int     nAddr = readBe16(pdu, 1);
            const quint16 nVal  = readBe16(pdu, 3);
            if (!writeRegs(nAddr, {nVal})) return exception(2);
            return ModbusTcp::buildMbap(nTrans, nUnit, pdu);          // FC06 原样回显
        }
        if (nFc == 0x10 && pdu.size() >= 6) {
            const int nAddr = readBe16(pdu, 1);
            const int nQty  = readBe16(pdu, 3);
            if (pdu.size() < 6 + nQty * 2) return exception(3);       // 非法数据值
            QVector<quint16> vals;
            vals.reserve(nQty);
            for (int i = 0; i < nQty; ++i) vals.append(readBe16(pdu, 6 + i * 2));
            if (!writeRegs(nAddr, vals)) return exception(2);
            QByteArray p;
            p.append(static_cast<char>(0x10));
            appendBe16(&p, static_cast<quint16>(nAddr));
            appendBe16(&p, static_cast<quint16>(nQty));
            return ModbusTcp::buildMbap(nTrans, nUnit, p);
        }
        return exception(1);   // 非法功能码
    }

    QByteArray buildMc3eResponse(quint16 nEndCode, const QByteArray& data) const {
        QByteArray out;
        out.append(static_cast<char>(0xD0));
        out.append(static_cast<char>(0x00));
        out.append(static_cast<char>(0x00));      // 网络号
        out.append(static_cast<char>(0xFF));      // PC 号
        appendLe16(&out, 0x03FF);                 // IO 号
        out.append(static_cast<char>(0x00));      // 站号
        appendLe16(&out, static_cast<quint16>(2 + data.size()));   // 应答数据长 = 结束代码 2 + 数据
        appendLe16(&out, nEndCode);
        out.append(data);
        return out;
    }

    QByteArray handleMc3e(const QByteArray& req) {
        if (req.size() < 21) return buildMc3eResponse(0xC059, QByteArray());   // 指令错误
        const int nInjected = nExceptionCode.load();
        if (nInjected != 0) return buildMc3eResponse(static_cast<quint16>(0x4000 + nInjected), QByteArray());

        const quint16 nCmd = readLe16(req, 11);
        // 20260913 ZJH 软元件代码在下标 18，本夹具**有意忽略**它：所有区共用一片寄存器。
        // 夹具要照的是分帧与字节序，不是三菱的分区语义
        const quint32 nHead = static_cast<quint8>(req[15])
                            | (static_cast<quint8>(req[16]) << 8)
                            | (static_cast<quint8>(req[17]) << 16);
        const int nPoints = readLe16(req, 19);

        if (nCmd == 0x0401) {
            QVector<quint16> vals;
            if (!readRegs(static_cast<int>(nHead), nPoints, &vals)) {
                return buildMc3eResponse(0x4031, QByteArray());   // 软元件越界
            }
            QByteArray data;
            for (quint16 w : vals) appendLe16(&data, w);          // 值也是小端
            return buildMc3eResponse(0, data);
        }
        if (nCmd == 0x1401) {
            if (req.size() < 21 + nPoints * 2) return buildMc3eResponse(0xC059, QByteArray());
            QVector<quint16> vals;
            vals.reserve(nPoints);
            for (int i = 0; i < nPoints; ++i) vals.append(readLe16(req, 21 + i * 2));
            if (!writeRegs(static_cast<int>(nHead), vals)) return buildMc3eResponse(0x4031, QByteArray());
            return buildMc3eResponse(0, QByteArray());
        }
        return buildMc3eResponse(0xC059, QByteArray());
    }

    QByteArray handlePcLink(const QByteArray& req) {
        const QByteArray term = pcLinkTerm();   // 20261005 ZJH 应答结束符，缺省 CR（原行为）
        const QString strLine = QString::fromLatin1(req).trimmed();
        // 20261005 ZJH 上位链路的「开始通信」指令 CR：回 CC 并打开链路（串口 62 在 PLC 重启后要先发它，05 §2.3.1）
        if (strLine.compare(QStringLiteral("CR"), Qt::CaseInsensitive) == 0) {
            bLinkClosed.store(false);
            return QByteArrayLiteral("CC") + term;
        }
        // 20261005 ZJH 链路没开：除 CR 外一律回 E1（BV 正是靠这个 E1 判断要开链路，VA.cpp:6856-6883）
        if (bLinkClosed.load()) return QByteArrayLiteral("E1") + term;

        const int nInjected = nExceptionCode.load();
        if (nInjected != 0) return QStringLiteral("E%1").arg(nInjected).toLatin1() + term;

        const QStringList parts = strLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.isEmpty()) return QByteArrayLiteral("E1") + term;

        // 20260913 ZJH 从 "DM100" 里抠出编号。夹具同样忽略前缀，所有区共用一片寄存器
        // 20261005 ZJH 再认一个可选的数据格式后缀：DM00100.H 的 .H 表示十六进制收发（BV 口径），无后缀照旧十进制
        auto numberOf = [](const QString& s, int* pOut, QString* pSuffix) {
            static const QRegularExpression re(QStringLiteral("^[A-Za-z]*(\\d+)(?:\\.([A-Za-z]))?$"));
            const QRegularExpressionMatch m = re.match(s);
            if (!m.hasMatch()) return false;
            bool bOk = false;
            *pOut = m.captured(1).toInt(&bOk);
            *pSuffix = m.captured(2).toUpper();
            return bOk;
        };

        const QString strCmd = parts[0].toUpper();
        int nAddr = 0;
        QString strSuffix;   // 20261005 ZJH 空 = 无后缀（十进制 .U 缺省）；"H" = 十六进制
        if (parts.size() < 2 || !numberOf(parts[1], &nAddr, &strSuffix)) return QByteArrayLiteral("E0") + term;
        // 20261005 ZJH 只认无后缀、.U 与 .H；.S / .D / .L 本夹具不做，回 E0
        if (!strSuffix.isEmpty() && strSuffix != QLatin1String("U") && strSuffix != QLatin1String("H")) {
            return QByteArrayLiteral("E0") + term;
        }
        const bool bHex = (strSuffix == QLatin1String("H"));   // 十六进制收发
        auto parseWord = [bHex](const QString& s, quint16* pOut) {
            bool bOk = false;
            const uint v = s.toUInt(&bOk, bHex ? 16 : 10);   // 20261005 ZJH .H 按十六进制、其余按十进制
            if (!bOk || v > 0xFFFF) return false;
            *pOut = static_cast<quint16>(v);
            return true;
        };

        if (strCmd == QLatin1String("RD") || strCmd == QLatin1String("RDS")) {
            const int nCount = (strCmd == QLatin1String("RD")) ? 1
                             : (parts.size() >= 3 ? parts[2].toInt() : 0);   // 20261005 ZJH 字数恒为十进制（BV 补零到 4 位，0014 = 14）
            QVector<quint16> vals;
            if (nCount <= 0 || !readRegs(nAddr, nCount, &vals)) return QByteArrayLiteral("E0") + term;
            QList<QByteArray> out;
            for (quint16 w : vals) {
                // 20260913 ZJH 无后缀：**十进制定宽五位、前补零**——这正是客户端那侧要照住的格式
                // 20261005 ZJH .H：4 位大写十六进制（BV 口径）
                out << (bHex ? hex4Upper(w) : QByteArray::number(w).rightJustified(5, '0'));
            }
            return out.join(' ') + term;
        }
        if (strCmd == QLatin1String("WR")) {
            if (parts.size() < 3) return QByteArrayLiteral("E1") + term;
            quint16 v = 0;
            if (!parseWord(parts[2], &v) || !writeRegs(nAddr, {v})) return QByteArrayLiteral("E0") + term;
            return QByteArrayLiteral("OK") + term;
        }
        if (strCmd == QLatin1String("WRS")) {
            if (parts.size() < 4) return QByteArrayLiteral("E1") + term;
            const int nCount = parts[2].toInt();
            if (nCount <= 0 || parts.size() < 3 + nCount) return QByteArrayLiteral("E1") + term;
            QVector<quint16> vals;
            vals.reserve(nCount);
            for (int i = 0; i < nCount; ++i) {
                quint16 v = 0;
                if (!parseWord(parts[3 + i], &v)) return QByteArrayLiteral("E1") + term;
                vals.append(v);
            }
            if (!writeRegs(nAddr, vals)) return QByteArrayLiteral("E0") + term;
            return QByteArrayLiteral("OK") + term;
        }
        return QByteArrayLiteral("E1") + term;
    }

    const Dialect          m_dialect;
    mutable QMutex         m_regMutex;
    QVector<quint16>       m_regs;
    QMutex                 m_mutex;
    QWaitCondition         m_cond;
    quint16                m_nPort = 0;
    bool                   m_bFailed = false;
    QString                m_strListenErr;
    QAtomicPointer<QObject> m_pCtx = nullptr;
    QTcpSocket*            m_pSock = nullptr;   // 只在服务端线程里碰
    QByteArray             m_rx;                // 同上
    // 20261005 ZJH BV 复刻扩展
    bool                   m_bUdp = false;      // UDP 形态（listenAndWait 在起线程前写，之后只读）
    QUdpSocket*            m_pUdp = nullptr;    // UDP 形态的 socket（只在服务端线程里碰）
    quint16                m_nLastUdpPeerPort = 0;   // 20261005 ZJH 上一个数据报的来源端口（只在服务端线程里碰；0 = 还没收过）
    mutable QMutex         m_cfgMutex;          // 护住下面这组配置与回放状态
    QByteArray             m_pcLinkTerm = QByteArrayLiteral("\r");   // PcLink 应答结束符
    QHash<int, FailKind>   m_failMap;           // 第 N 笔 → 故障形态
    WriteHook              m_writeHook;         // 写入钩子
    bool                   m_bReplay = false;   // 回放模式
    bool                   m_bReplayBroken = false;   // 已出现不符 / 多出的请求
    QList<ReplayStep>      m_replay;            // 回放脚本
    int                    m_nReplayPos = 0;    // 下一步的下标 = 已吻合的步数
    QStringList            m_lstReplayErr;      // 不符记录
    mutable QMutex         m_logMutex;          // 护住两份原文记录
    QList<QByteArray>      m_lstReq;            // 请求原文
    QList<QByteArray>      m_lstResp;           // 应答原文
};

// ---------------------------------------------------------------------------
FakePlc::FakePlc(Dialect dialect, int nRegisters)
    : m_pImpl(std::make_unique<Impl>(dialect, nRegisters)) {}

FakePlc::~FakePlc() = default;

bool FakePlc::listen(QString* pErr) { return m_pImpl->listenAndWait(false, pErr); }
bool FakePlc::listenUdp(QString* pErr) { return m_pImpl->listenAndWait(true, pErr); }
quint16 FakePlc::port() const { return m_pImpl->port(); }
void FakePlc::stop() { m_pImpl->stopAndWait(); }
void FakePlc::dropNow() { m_pImpl->dropNow(); }
void FakePlc::setSilent(bool b) { m_pImpl->bSilent.store(b); }
void FakePlc::setSplitFrames(bool b) { m_pImpl->bSplit.store(b); }
void FakePlc::setCoalesceFrames(bool b) { m_pImpl->bCoalesce.store(b); }
void FakePlc::setExceptionCode(int n) { m_pImpl->nExceptionCode.store(n); }
void FakePlc::setResponseDelayMs(int n) { m_pImpl->nDelayMs.store(n > 0 ? n : 0); }
void FakePlc::setLateDuplicateMs(int n) { m_pImpl->nLateDupMs.store(n > 0 ? n : 0); }
void FakePlc::failNth(int nRequest, FailKind kind) { m_pImpl->failNth(nRequest, kind); }
void FakePlc::setLinkClosed(bool b) { m_pImpl->bLinkClosed.store(b); }
void FakePlc::setPcLinkTerminator(const QByteArray& term) { m_pImpl->setPcLinkTerminator(term); }
void FakePlc::setWriteHook(WriteHook fn) { m_pImpl->setWriteHook(std::move(fn)); }
void FakePlc::pokeAfter(int nDelayMs, int nAddr, const QVector<quint16>& words) { m_pImpl->pokeAfter(nDelayMs, nAddr, words); }
void FakePlc::setReplay(const QList<ReplayStep>& steps) { m_pImpl->setReplay(steps); }
QStringList FakePlc::replayErrors() const { return m_pImpl->replayErrors(); }
int  FakePlc::replayConsumed() const { return m_pImpl->replayConsumed(); }
int  FakePlc::requestCount() const { return m_pImpl->nRequests.load(); }
int  FakePlc::connectionCount() const { return m_pImpl->nConnections.load(); }   // 20261005 ZJH 评审 R1/R2
QVector<quint16> FakePlc::peek(int nAddr, int nCount) const { return m_pImpl->peek(nAddr, nCount); }
void FakePlc::poke(int nAddr, const QVector<quint16>& words) { m_pImpl->poke(nAddr, words); }
QList<QByteArray> FakePlc::requestLog() const { return m_pImpl->requestLog(); }
QList<QByteArray> FakePlc::responseLog() const { return m_pImpl->responseLog(); }
void FakePlc::clearLogs() { m_pImpl->clearLogs(); }

QString FakePlc::printable(const QByteArray& bytes) {
    bool bText = true;   // 20261005 ZJH 是否全是可打印 ASCII（含 CR / LF）
    for (char c : bytes) {
        const auto u = static_cast<unsigned char>(c);
        if (!(u == '\r' || u == '\n' || (u >= 0x20 && u < 0x7F))) { bText = false; break; }
    }
    if (bText) {
        QString s = QString::fromLatin1(bytes);
        s.replace(QLatin1Char('\r'), QStringLiteral("\\r"));   // 控制符转义，失败信息里看得见结束符差在哪
        s.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
        return s;
    }
    return QString::fromLatin1(bytes.toHex(' ').toUpper());   // 二进制帧（MC 3E）：十六进制逐字节
}

}   // namespace quartz::test
