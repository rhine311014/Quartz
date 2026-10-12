#pragma once
// ============================================================================
// 20261012 ZJH Q9a-T2 内存版「一行一问一答」（assembly::IAsmLineIo 的替身）：机械手驱动 / 机器人请求的用例不起 TCP 也能跑。
// 守住与真通道同样的约定：request 先丢掉**已经到了**的行再发，应答 = 发出之后到的下一行（20261012 ZJH Q9a 评审 A-I1：
// 上一笔迟到、在这一笔写出之后才到的行，照样会被这一笔拿到——真通道就是这样）；对端主动来的行按到点时间排队，takeLine 最多等 nWaitMs。
// 对端怎么回由 fnRespond 决定：收到一行 → 回一串（各带延迟，全部按到点时间进队列；通常第一行是应答）；
// 应答的延迟超过这一问的时限 = 超时（那一行照样晚到、留在队列里——「迟到的应答」）；回空串 = 不应答（超时）。线程安全（机器人请求的监听线程会并发 takeLine）
// ============================================================================
#include "AsmLineIo.h"

#include <QByteArray>
#include <QElapsedTimer>
#include <QList>
#include <QMutex>
#include <QMutexLocker>
#include <QString>
#include <QThread>
#include <QVector>
#include <functional>

namespace quartz::test {

// 20261012 ZJH 对端回的一行：多少毫秒之后到
struct AsmScriptLine {
    int        nDelayMs = 0;   // 20261012 ZJH 从发出那一刻算起的延迟
    QByteArray line;           // 20261012 ZJH 内容（不带结束符）
};

class AsmMemoryLineIo : public quartz::assembly::IAsmLineIo {
public:
    // 20261012 ZJH 对端：收到一行 → 回一串（按到点时间进队列；通常第一行是应答）
    std::function<QVector<AsmScriptLine>(const QByteArray& sent)> fnRespond;

    AsmMemoryLineIo() { m_clock.start(); }

    bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, bool* pbTimeout, QString* pErr) override {
        if (pbTimeout) *pbTimeout = false;
        qint64 nSent = 0;   // 20261012 ZJH 发出时刻
        {
            QMutexLocker lock(&m_mutex);
            ++m_nRequests;
            if (!m_bLinkUp) {
                if (pErr) *pErr = QStringLiteral("link down");
                return false;   // 20261012 ZJH Q9a 评审 B-T4：链路断着就没发出去，不记进「发过的行」
            }
            m_lstSent << line;
            nSent = m_clock.elapsed();
            // 20261012 ZJH 约定：发前丢掉**已经到了**的行。20261012 ZJH Q9a 评审 A-I1：真通道丢不掉还没到的行——上一笔迟到的应答 / 到位行
            // 若在这一笔写出之后才到，照样会被这一笔拿到；这里同样只丢到点的（原来连没到的一起清，这类情形永远测不出来）
            for (qsizetype i = m_lstQueue.size() - 1; i >= 0; --i) {
                if (m_lstQueue.at(i).nDueMs <= nSent) m_lstQueue.removeAt(i);
            }
        }
        const QVector<AsmScriptLine> vecOut = fnRespond ? fnRespond(line) : QVector<AsmScriptLine>();   // 20261012 ZJH 对端这一回
        {
            QMutexLocker lock(&m_mutex);
            for (const AsmScriptLine& s : vecOut) m_lstQueue << Pending{nSent + s.nDelayMs, s.line};   // 20261012 ZJH 都按各自的延迟到
        }
        // 20261012 ZJH 应答 = 发出之后到的下一行（同真通道）；时限内没有就报超时（不重发）
        if (!takeLine(pReply, nTimeoutMs)) {
            if (pbTimeout) *pbTimeout = true;
            if (pErr) *pErr = QStringLiteral("timeout");
            return false;
        }
        return true;
    }

    bool sendLine(const QByteArray& line, QString* pErr) override {
        QMutexLocker lock(&m_mutex);
        if (!m_bLinkUp) {
            if (pErr) *pErr = QStringLiteral("link down");
            return false;
        }
        m_lstSent << line;   // 20261012 ZJH 只记下
        return true;
    }

    bool takeLine(QByteArray* pLine, int nWaitMs) override {
        QElapsedTimer t;   // 20261012 ZJH 这一次等了多久
        t.start();
        for (;;) {
            {
                QMutexLocker lock(&m_mutex);
                const qint64 nNow = m_clock.elapsed();
                // 20261012 ZJH 到点的里面取最早的
                int nBest = -1;
                for (int i = 0; i < m_lstQueue.size(); ++i) {
                    if (m_lstQueue.at(i).nDueMs <= nNow && (nBest < 0 || m_lstQueue.at(i).nDueMs < m_lstQueue.at(nBest).nDueMs)) nBest = i;
                }
                if (nBest >= 0) {
                    if (pLine) *pLine = m_lstQueue.at(nBest).line;
                    m_lstQueue.removeAt(nBest);
                    return true;
                }
            }
            if (t.elapsed() >= nWaitMs) return false;
            QThread::msleep(2);
        }
    }

    bool linkUp() const override {
        QMutexLocker lock(&m_mutex);
        return m_bLinkUp;
    }

    // ---- 用例用 ----
    void push(int nDelayMs, const QByteArray& line) {   // 20261012 ZJH 对端主动来一行（从现在算延迟）
        QMutexLocker lock(&m_mutex);
        m_lstQueue << Pending{m_clock.elapsed() + nDelayMs, line};
    }
    void setLinkUp(bool b) {
        QMutexLocker lock(&m_mutex);
        m_bLinkUp = b;
    }
    int requests() const {
        QMutexLocker lock(&m_mutex);
        return m_nRequests;
    }
    QList<QByteArray> sent() const {
        QMutexLocker lock(&m_mutex);
        return m_lstSent;
    }
    int countSent(const QByteArray& prefix) const {   // 20261012 ZJH 发过几行以 prefix 开头的
        QMutexLocker lock(&m_mutex);
        int nCount = 0;   // 20261012 ZJH 以 prefix 开头的行数
        for (const QByteArray& line : m_lstSent) {
            if (line.startsWith(prefix)) ++nCount;   // 20261012 ZJH 开头对得上：数一行
        }
        return nCount;    // 20261012 ZJH 交回
    }

private:
    struct Pending {
        qint64     nDueMs = 0;   // 20261012 ZJH 到点时刻（相对 m_clock）
        QByteArray line;         // 20261012 ZJH 内容
    };
    mutable QMutex    m_mutex;               // 20261012 ZJH 护下面几项
    QElapsedTimer     m_clock;               // 20261012 ZJH 时钟
    QList<Pending>    m_lstQueue;            // 20261012 ZJH 对端主动来的行（按到点时间取）
    QList<QByteArray> m_lstSent;             // 20261012 ZJH 发出去的每一行
    int               m_nRequests = 0;       // 20261012 ZJH request 次数
    bool              m_bLinkUp = true;      // 20261012 ZJH 链路
};

}   // namespace quartz::test
