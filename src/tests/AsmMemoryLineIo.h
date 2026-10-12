#pragma once
// ============================================================================
// 20261012 ZJH Q9a-T2 内存版「一行一问一答」（assembly::IAsmLineIo 的替身）：机械手驱动 / 机器人请求的用例不起 TCP 也能跑。
// 守住与真通道同样的约定：request 先丢掉之前到的行再发；对端主动来的行按到点时间排队，takeLine 最多等 nWaitMs。
// 对端怎么回由 fnRespond 决定：收到一行 → 回一串（第一行是这一问的应答，其余进主动来的队列，各带延迟）；
// 应答的延迟超过这一问的时限 = 超时（那一行照样晚到、进队列——「迟到的应答」）；回空串 = 不应答（超时）。线程安全（机器人请求的监听线程会并发 takeLine）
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
    // 20261012 ZJH 对端：收到一行 → 回一串（第一行是应答）
    std::function<QVector<AsmScriptLine>(const QByteArray& sent)> fnRespond;

    AsmMemoryLineIo() { m_clock.start(); }

    bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, bool* pbTimeout, QString* pErr) override {
        if (pbTimeout) *pbTimeout = false;
        QVector<AsmScriptLine> vecOut;   // 20261012 ZJH 对端这一回
        {
            QMutexLocker lock(&m_mutex);
            ++m_nRequests;
            m_lstSent << line;
            m_lstQueue.clear();   // 20261012 ZJH 约定：发前丢掉之前到的行（迟到的应答不能被这一笔当成自己的）
            if (!m_bLinkUp) {
                if (pErr) *pErr = QStringLiteral("link down");
                return false;
            }
        }
        if (fnRespond) vecOut = fnRespond(line);
        const qint64 nSent = m_clock.elapsed();   // 20261012 ZJH 发出时刻
        if (vecOut.isEmpty()) {                    // 20261012 ZJH 不应答：等满时限再报超时
            QThread::msleep(static_cast<unsigned long>(qMax(0, nTimeoutMs)));
            if (pbTimeout) *pbTimeout = true;
            if (pErr) *pErr = QStringLiteral("timeout");
            return false;
        }
        // 20261012 ZJH 第一行是应答：超时的话照样晚到（进队列），这一问报超时
        const AsmScriptLine first = vecOut.front();
        {
            QMutexLocker lock(&m_mutex);
            for (int i = 1; i < vecOut.size(); ++i) m_lstQueue << Pending{nSent + vecOut.at(i).nDelayMs, vecOut.at(i).line};
            if (first.nDelayMs > nTimeoutMs) m_lstQueue << Pending{nSent + first.nDelayMs, first.line};
        }
        if (first.nDelayMs > nTimeoutMs) {
            QThread::msleep(static_cast<unsigned long>(qMax(0, nTimeoutMs)));
            if (pbTimeout) *pbTimeout = true;
            if (pErr) *pErr = QStringLiteral("timeout");
            return false;
        }
        if (first.nDelayMs > 0) QThread::msleep(static_cast<unsigned long>(first.nDelayMs));
        if (pReply) *pReply = first.line;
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
        int n = 0;
        for (const QByteArray& b : m_lstSent) {
            if (b.startsWith(prefix)) ++n;
        }
        return n;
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
