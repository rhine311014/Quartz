// 20261012 ZJH Q9a-T3 假机械手控制器（见 FakeRobot.h）
#include "FakeRobot.h"

#include <QAtomicPointer>
#include <QHostAddress>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QWaitCondition>

namespace quartz::test {

class FakeRobot::Impl final : public QThread {
public:
    Impl() = default;
    ~Impl() override { stopAndWait(); }

    bool listenAndWait(QString* pErr) {
        start();   // 20261012 ZJH 起夹具线程
        QMutexLocker lk(&m_mutex);
        while (m_nPort == 0 && !m_bFailed) m_cond.wait(&m_mutex);
        if (m_bFailed && pErr) *pErr = m_strErr;
        return !m_bFailed;
    }
    void stopAndWait() {
        if (!isRunning()) return;
        quit();
        wait();
    }
    quint16 port() const {
        QMutexLocker lk(&m_mutex);
        return m_nPort;
    }
    void setResponder(std::function<QVector<AsmScriptLine>(const QByteArray&)> fn) {
        QMutexLocker lk(&m_mutex);
        m_fnRespond = std::move(fn);
    }
    // 20261012 ZJH 收尾闸门：回完立即的行之后再做的慢活（重画场景、写图）；带延迟的行从它做完起算
    void setAfterReply(std::function<void(const QByteArray&)> fn) {
        QMutexLocker lk(&m_mutex);
        m_fnAfter = std::move(fn);
    }
    void setSilent(bool b) {
        QMutexLocker lk(&m_mutex);
        m_bSilent = b;
    }
    QList<QByteArray> received() const {
        QMutexLocker lk(&m_mutex);
        return m_lstReceived;
    }
    QByteArray rawReceived() const {
        QMutexLocker lk(&m_mutex);
        return m_raw;
    }
    bool connected() const {
        QMutexLocker lk(&m_mutex);
        return m_bConnected;
    }
    int connections() const {
        QMutexLocker lk(&m_mutex);
        return m_nConnections;
    }
    // 20261012 ZJH 主动推：投递到夹具线程，在那里按延迟发（bRaw 不加 \r\n）
    void push(int nDelayMs, const QByteArray& line, bool bRaw) {
        QObject* pCtx = m_pCtx.loadRelaxed();
        if (!pCtx) return;
        QMetaObject::invokeMethod(pCtx, [this, pCtx, nDelayMs, line, bRaw] { sendLater(pCtx, nDelayMs, line, bRaw); }, Qt::QueuedConnection);
    }
    // 20261012 ZJH 断开当前连接：回夹具线程碰 socket
    void dropNow() {
        QObject* pCtx = m_pCtx.loadRelaxed();
        if (!pCtx) return;
        QMetaObject::invokeMethod(pCtx, [this] {
            if (m_pSock) {
                m_pSock->abort();
                m_pSock->deleteLater();
                m_pSock = nullptr;
            }
            m_rx.clear();
            QMutexLocker lk(&m_mutex);
            m_bConnected = false;
        }, Qt::QueuedConnection);
    }
    // 20261012 ZJH Q9a 评审 A-T1：发一行后马上关连接（机械手回「ERR 急停」后关 socket）——优雅关：数据先走完、再发 FIN
    void pushAndClose(const QByteArray& line) {
        QObject* pCtx = m_pCtx.loadRelaxed();
        if (!pCtx) return;
        QMetaObject::invokeMethod(pCtx, [this, line] {
            if (!m_pSock) return;              // 20261012 ZJH 没有连接：什么都不做
            QTcpSocket* pSock = m_pSock;       // 20261012 ZJH 这一条连接（从此不再是当前连接）
            m_pSock = nullptr;
            pSock->write(line + QByteArrayLiteral("\r\n"));
            pSock->flush();
            pSock->waitForBytesWritten(1000);  // 20261012 ZJH 等它真写出去
            QObject::connect(pSock, &QTcpSocket::disconnected, pSock, &QObject::deleteLater);
            pSock->disconnectFromHost();       // 20261012 ZJH 优雅关
            if (pSock->state() == QAbstractSocket::UnconnectedState) pSock->deleteLater();   // 20261012 ZJH 当场就关完了
            m_rx.clear();
            QMutexLocker lk(&m_mutex);
            m_bConnected = false;
        }, Qt::QueuedConnection);
    }

protected:
    void run() override {
        QObject ctx;          // 20261012 ZJH 夹具线程里的上下文（定时器、投递的接收者）
        QTcpServer server;    // 20261012 ZJH 监听
        if (!server.listen(QHostAddress::LocalHost, 0)) {
            QMutexLocker lk(&m_mutex);
            m_bFailed = true;
            m_strErr = server.errorString();
            m_cond.wakeAll();
            return;
        }
        QObject::connect(&server, &QTcpServer::newConnection, &ctx, [this, &server] {
            while (server.hasPendingConnections()) {
                QTcpSocket* pNew = server.nextPendingConnection();   // 20261012 ZJH 新连接踢旧
                if (m_pSock) {
                    m_pSock->abort();
                    m_pSock->deleteLater();
                }
                m_pSock = pNew;
                m_rx.clear();
                {
                    QMutexLocker lk(&m_mutex);
                    m_bConnected = true;
                    ++m_nConnections;
                }
                QObject::connect(pNew, &QTcpSocket::readyRead, pNew, [this, pNew] { onReadyRead(pNew); });
                QObject::connect(pNew, &QTcpSocket::disconnected, pNew, [this, pNew] {
                    if (m_pSock == pNew) {
                        QMutexLocker lk(&m_mutex);
                        m_bConnected = false;
                    }
                });
            }
        });
        m_pCtx.storeRelaxed(&ctx);
        {
            QMutexLocker lk(&m_mutex);
            m_nPort = server.serverPort();
            m_cond.wakeAll();
        }
        exec();   // 20261012 ZJH 事件循环
        m_pCtx.storeRelaxed(nullptr);
        if (m_pSock) {
            m_pSock->abort();
            delete m_pSock;
            m_pSock = nullptr;
        }
        server.close();
    }

private:
    // 20261012 ZJH 收到字节：切行、记下、问对端怎么回
    void onReadyRead(QTcpSocket* pSock) {
        if (pSock != m_pSock) return;   // 20261012 ZJH 被踢掉的旧连接
        const QByteArray bytes = pSock->readAll();   // 20261012 ZJH 这一回到的字节
        {
            QMutexLocker lk(&m_mutex);
            m_raw.append(bytes);
        }
        m_rx.append(bytes);
        for (;;) {
            const qsizetype nIdx = m_rx.indexOf('\n');   // 20261012 ZJH 以 \n 断行
            if (nIdx < 0) break;
            QByteArray line = m_rx.left(nIdx);
            m_rx.remove(0, nIdx + 1);
            if (line.endsWith('\r')) line.chop(1);
            std::function<QVector<AsmScriptLine>(const QByteArray&)> fn;   // 20261012 ZJH 对端
            std::function<void(const QByteArray&)> fnAfter;               // 20261012 ZJH 回完立即的行之后的慢活
            bool bSilent = false;
            {
                QMutexLocker lk(&m_mutex);
                m_lstReceived << line;
                fn = m_fnRespond;
                fnAfter = m_fnAfter;
                bSilent = m_bSilent;
            }
            if (bSilent || !fn) continue;
            QObject* pCtx = m_pCtx.loadRelaxed();
            // 20261012 ZJH 收尾闸门：真控制器先回应答再走——立即的行先发，慢活（重画场景、写图）在后，带延迟的行（到位行）从慢活做完起算。
            // 原来慢活在回应答之前做，盘或 CPU 一卡应答就过了 1 s 时限（全量偶发）
            const QVector<AsmScriptLine> vecOut = fn(line);   // 20261012 ZJH 这一行的回复
            for (const AsmScriptLine& s : vecOut) {
                if (s.nDelayMs <= 0) sendLater(pCtx, 0, s.line, false);   // 20261012 ZJH 立即的先发
            }
            if (fnAfter) fnAfter(line);
            for (const AsmScriptLine& s : vecOut) {
                if (s.nDelayMs > 0) sendLater(pCtx, s.nDelayMs, s.line, false);   // 20261012 ZJH 带延迟的从现在起算
            }
        }
    }
    // 20261012 ZJH 隔 nDelayMs 发一行（bRaw 假时加 \r\n）；到点时连接换了就发给新连接
    void sendLater(QObject* pCtx, int nDelayMs, const QByteArray& line, bool bRaw) {
        auto send = [this, line, bRaw] {
            if (m_pSock && m_pSock->state() == QAbstractSocket::ConnectedState) {
                m_pSock->write(bRaw ? line : line + QByteArrayLiteral("\r\n"));
                m_pSock->flush();
            }
        };
        if (nDelayMs <= 0) send();
        else QTimer::singleShot(nDelayMs, pCtx, send);
    }

    mutable QMutex m_mutex;                    // 20261012 ZJH 护下面的配置与记录
    QWaitCondition m_cond;                     // 20261012 ZJH 等监听起来
    quint16 m_nPort = 0;                       // 20261012 ZJH 端口
    bool m_bFailed = false;                    // 20261012 ZJH 监听失败
    QString m_strErr;                          // 20261012 ZJH 原因
    std::function<QVector<AsmScriptLine>(const QByteArray&)> m_fnRespond;   // 20261012 ZJH 对端
    std::function<void(const QByteArray&)> m_fnAfter;                       // 20261012 ZJH 回完立即的行之后的慢活
    bool m_bSilent = false;                    // 20261012 ZJH 装哑
    QList<QByteArray> m_lstReceived;           // 20261012 ZJH 收到的行
    QByteArray m_raw;                          // 20261012 ZJH 收到的原始字节
    bool m_bConnected = false;                 // 20261012 ZJH 有客户端
    int m_nConnections = 0;                    // 20261012 ZJH 连进来过几次
    QAtomicPointer<QObject> m_pCtx;            // 20261012 ZJH 夹具线程里的上下文（没在跑为空）
    QTcpSocket* m_pSock = nullptr;             // 20261012 ZJH 当前连接（只在夹具线程上碰）
    QByteArray m_rx;                           // 20261012 ZJH 半行（只在夹具线程上碰）
};

FakeRobot::FakeRobot() : m_pImpl(std::make_unique<Impl>()) {}
FakeRobot::~FakeRobot() { stop(); }
bool FakeRobot::listen(QString* pErr) { return m_pImpl->listenAndWait(pErr); }
quint16 FakeRobot::port() const { return m_pImpl->port(); }
void FakeRobot::stop() { m_pImpl->stopAndWait(); }
void FakeRobot::setResponder(std::function<QVector<AsmScriptLine>(const QByteArray&)> fn) { m_pImpl->setResponder(std::move(fn)); }
void FakeRobot::setAfterReply(std::function<void(const QByteArray&)> fn) { m_pImpl->setAfterReply(std::move(fn)); }
void FakeRobot::push(int nDelayMs, const QByteArray& line) { m_pImpl->push(nDelayMs, line, false); }
void FakeRobot::pushRaw(int nDelayMs, const QByteArray& bytes) { m_pImpl->push(nDelayMs, bytes, true); }
void FakeRobot::dropNow() { m_pImpl->dropNow(); }
void FakeRobot::pushAndClose(const QByteArray& line) { m_pImpl->pushAndClose(line); }
void FakeRobot::setSilent(bool b) { m_pImpl->setSilent(b); }
QList<QByteArray> FakeRobot::received() const { return m_pImpl->received(); }
QByteArray FakeRobot::rawReceived() const { return m_pImpl->rawReceived(); }
int FakeRobot::countReceived(const QByteArray& prefix) const {
    int nCount = 0;   // 20261012 ZJH 以 prefix 开头的行数
    for (const QByteArray& line : m_pImpl->received()) {
        if (line.startsWith(prefix)) ++nCount;   // 20261012 ZJH 开头对得上：数一行
    }
    return nCount;    // 20261012 ZJH 交回
}
bool FakeRobot::connected() const { return m_pImpl->connected(); }
int FakeRobot::connections() const { return m_pImpl->connections(); }

}   // namespace quartz::test
