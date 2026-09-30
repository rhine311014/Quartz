// 20260913 ZJH M4-P2 Task9：假 PLC 夹具实现
#include "FakePlc.h"
#include "协议/ModbusTcp.h"
#include <QHostAddress>
#include <QMutex>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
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

}   // namespace

// ---------------------------------------------------------------------------
class FakePlc::Impl final : public QThread {
public:
    Impl(Dialect dialect, int nRegisters)
        : m_dialect(dialect), m_regs(nRegisters > 0 ? nRegisters : 1, 0) {}

    ~Impl() override { stopAndWait(); }

    bool listenAndWait(QString* pErr) {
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

    std::atomic_bool bSilent{false};
    std::atomic_bool bSplit{false};
    std::atomic_bool bCoalesce{false};
    std::atomic_int  nExceptionCode{0};
    std::atomic_int  nRequests{0};

protected:
    void run() override {
        QTcpServer server;
        QObject ctx;                       // 20260913 ZJH 给 dropNow 的排队调用当接收者
        m_pCtx.storeRelaxed(&ctx);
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
            QObject::connect(m_pSock, &QTcpSocket::readyRead, m_pSock, [this] { onData(); });
        });
        {
            QMutexLocker locker(&m_mutex);
            m_nPort = server.serverPort();
            m_cond.wakeAll();
        }
        exec();
        m_pCtx.storeRelaxed(nullptr);
        if (m_pSock) { m_pSock->abort(); m_pSock = nullptr; }
    }

private:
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
                return nIdx < 0 ? -1 : static_cast<int>(nIdx + 1);   // 20260929 ZJH 接口按 int 报帧长；测试报文几十字节
            }
        }
        return -1;
    }

    void onData() {
        if (!m_pSock) return;
        m_rx += m_pSock->readAll();
        QByteArray pending;                 // 攒起来供粘包模式一次发出
        int nLen;
        while ((nLen = requestFrameLength(m_rx)) > 0) {
            const QByteArray req = m_rx.left(nLen);
            m_rx.remove(0, nLen);
            nRequests.fetch_add(1);
            if (bSilent.load()) continue;   // 收下不回：造超时
            const QByteArray resp = handle(req);
            if (resp.isEmpty()) continue;
            pending += resp;
        }
        if (pending.isEmpty() || !m_pSock) return;

        if (bCoalesce.load()) {
            // 20260913 ZJH 造粘包：一次 write 里塞两份应答。客户端必须按 frameLength 只切走第一帧，
            // 且余量不许污染下一次请求
            m_pSock->write(pending + pending);
            m_pSock->flush();
        } else if (bSplit.load() && pending.size() > 1) {
            // 20260913 ZJH 造半包：拆两半、中间隔一拍，逼客户端走累积路径
            m_pSock->write(pending.left(1));
            m_pSock->flush();
            QThread::msleep(20);
            m_pSock->write(pending.mid(1));
            m_pSock->flush();
        } else {
            m_pSock->write(pending);
            m_pSock->flush();
        }
    }

    // ---- 寄存器存取，越界返回 false 供上层回异常 ----
    bool readRegs(int nAddr, int nCount, QVector<quint16>* pOut) const {
        QMutexLocker locker(&m_regMutex);
        if (nAddr < 0 || nCount <= 0 || nAddr + nCount > m_regs.size()) return false;
        *pOut = m_regs.mid(nAddr, nCount);
        return true;
    }
    bool writeRegs(int nAddr, const QVector<quint16>& words) {
        QMutexLocker locker(&m_regMutex);
        if (nAddr < 0 || words.isEmpty() || nAddr + words.size() > m_regs.size()) return false;
        for (int i = 0; i < words.size(); ++i) m_regs[nAddr + i] = words[i];
        return true;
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
        const int nInjected = nExceptionCode.load();
        if (nInjected != 0) return QStringLiteral("E%1\r").arg(nInjected).toLatin1();

        const QString strLine = QString::fromLatin1(req).trimmed();
        const QStringList parts = strLine.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.isEmpty()) return QByteArrayLiteral("E1\r");

        // 20260913 ZJH 从 "DM100" 里抠出编号。夹具同样忽略前缀，所有区共用一片寄存器
        auto numberOf = [](const QString& s, int* pOut) {
            static const QRegularExpression re(QStringLiteral("^[A-Za-z]*(\\d+)$"));
            const QRegularExpressionMatch m = re.match(s);
            if (!m.hasMatch()) return false;
            bool bOk = false;
            *pOut = m.captured(1).toInt(&bOk);
            return bOk;
        };

        const QString strCmd = parts[0].toUpper();
        int nAddr = 0;
        if (parts.size() < 2 || !numberOf(parts[1], &nAddr)) return QByteArrayLiteral("E0\r");

        if (strCmd == QLatin1String("RD") || strCmd == QLatin1String("RDS")) {
            const int nCount = (strCmd == QLatin1String("RD")) ? 1
                             : (parts.size() >= 3 ? parts[2].toInt() : 0);
            QVector<quint16> vals;
            if (nCount <= 0 || !readRegs(nAddr, nCount, &vals)) return QByteArrayLiteral("E0\r");
            QStringList out;
            // 20260913 ZJH **十进制定宽五位、前补零**——这正是客户端那侧要照住的格式
            for (quint16 w : vals) out << QStringLiteral("%1").arg(w, 5, 10, QLatin1Char('0'));
            return (out.join(QLatin1Char(' ')) + QStringLiteral("\r")).toLatin1();
        }
        if (strCmd == QLatin1String("WR")) {
            if (parts.size() < 3) return QByteArrayLiteral("E1\r");
            bool bOk = false;
            const uint v = parts[2].toUInt(&bOk, 10);
            if (!bOk || v > 0xFFFF || !writeRegs(nAddr, {static_cast<quint16>(v)})) return QByteArrayLiteral("E0\r");
            return QByteArrayLiteral("OK\r");
        }
        if (strCmd == QLatin1String("WRS")) {
            if (parts.size() < 4) return QByteArrayLiteral("E1\r");
            const int nCount = parts[2].toInt();
            if (nCount <= 0 || parts.size() < 3 + nCount) return QByteArrayLiteral("E1\r");
            QVector<quint16> vals;
            vals.reserve(nCount);
            for (int i = 0; i < nCount; ++i) {
                bool bOk = false;
                const uint v = parts[3 + i].toUInt(&bOk, 10);
                if (!bOk || v > 0xFFFF) return QByteArrayLiteral("E1\r");
                vals.append(static_cast<quint16>(v));
            }
            if (!writeRegs(nAddr, vals)) return QByteArrayLiteral("E0\r");
            return QByteArrayLiteral("OK\r");
        }
        return QByteArrayLiteral("E1\r");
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
};

// ---------------------------------------------------------------------------
FakePlc::FakePlc(Dialect dialect, int nRegisters)
    : m_pImpl(std::make_unique<Impl>(dialect, nRegisters)) {}

FakePlc::~FakePlc() = default;

bool FakePlc::listen(QString* pErr) { return m_pImpl->listenAndWait(pErr); }
quint16 FakePlc::port() const { return m_pImpl->port(); }
void FakePlc::stop() { m_pImpl->stopAndWait(); }
void FakePlc::dropNow() { m_pImpl->dropNow(); }
void FakePlc::setSilent(bool b) { m_pImpl->bSilent.store(b); }
void FakePlc::setSplitFrames(bool b) { m_pImpl->bSplit.store(b); }
void FakePlc::setCoalesceFrames(bool b) { m_pImpl->bCoalesce.store(b); }
void FakePlc::setExceptionCode(int n) { m_pImpl->nExceptionCode.store(n); }
int  FakePlc::requestCount() const { return m_pImpl->nRequests.load(); }
QVector<quint16> FakePlc::peek(int nAddr, int nCount) const { return m_pImpl->peek(nAddr, nCount); }
void FakePlc::poke(int nAddr, const QVector<quint16>& words) { m_pImpl->poke(nAddr, words); }

}   // namespace quartz::test
