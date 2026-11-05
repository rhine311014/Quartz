// 20261029 ZJH 审核 A8-7：账户登录失败的递增延时（见 LoginThrottle.h 头注）
#include "LoginThrottle.h"

#include <QElapsedTimer>
#include <algorithm>   // 20261029 ZJH std::min / std::max

namespace quartz::ui {

// 20261031 ZJH 连错 nFailures 次后要等的毫秒：不到 5 次为 0，之后从 1 s 起翻倍，封顶 30 s
qint64 loginDelayAfterFailures(int nFailures) {
    if (nFailures < kLoginFreeFailures) return 0;   // 20261029 ZJH 还没连错到 5 次：不延时
    // 20261029 ZJH 第 5 次 = 1 s，第 6 次 = 2 s……指数先钳住（5 次翻倍已是 32 s > 封顶），免得移位溢出
    const int nExp = std::min(nFailures - kLoginFreeFailures, 5);   // 20261029 ZJH 翻倍几次
    const qint64 nDelay = kLoginFirstDelayMs << nExp;                // 20261029 ZJH 1 s × 2^nExp
    return std::min(nDelay, kLoginMaxDelayMs);                      // 20261029 ZJH 封顶 30 s
}

// 20261031 ZJH 进程内唯一的节流表，登录框与进调机框共用
LoginThrottle& LoginThrottle::instance() {
    static LoginThrottle s_instance;   // 20261029 ZJH 进程内一份
    return s_instance;                 // 20261029 ZJH 交回
}

// 20261031 ZJH 单调钟的此刻（毫秒），从进程内第一次调用起算
qint64 LoginThrottle::nowMs() {
    // 20261029 ZJH 进程内第一次取时起表；之后取经过的毫秒（单调，不受改系统时间影响）
    static QElapsedTimer s_timer = [] {
        QElapsedTimer t;   // 20261029 ZJH 表
        t.start();         // 20261029 ZJH 起表
        return t;          // 20261029 ZJH 交出去当静态量
    }();
    return s_timer.elapsed();   // 20261029 ZJH 经过的毫秒
}

// 20261031 ZJH 记一次失败：次数加一，算出要等多久，记下可再试的时刻
qint64 LoginThrottle::recordFailure(const QString& strUser, qint64 nNowMs) {
    Entry& e = m_mapUsers[strUser.trimmed()];                 // 20261029 ZJH 这个账户的记录（没有就建）
    ++e.nFailures;                                            // 20261029 ZJH 连续失败加一
    const qint64 nDelay = loginDelayAfterFailures(e.nFailures);   // 20261029 ZJH 这一次之后要等多久
    e.nUntilMs = nNowMs + nDelay;                             // 20261029 ZJH 等到这一刻
    return nDelay;                                            // 20261029 ZJH 交回要等的毫秒
}

// 20261031 ZJH 登录成功：删掉这个账户的记录，次数与等待一起清零
void LoginThrottle::recordSuccess(const QString& strUser) {
    m_mapUsers.remove(strUser.trimmed());   // 20261029 ZJH 登上了：清零（连同等待）
}

// 20261031 ZJH 这个账户此刻还要等多少毫秒，0 表示可以试
qint64 LoginThrottle::remainingMs(const QString& strUser, qint64 nNowMs) const {
    const auto it = m_mapUsers.constFind(strUser.trimmed());   // 20261029 ZJH 这个账户的记录
    if (it == m_mapUsers.constEnd()) return 0;                 // 20261029 ZJH 没错过：不用等
    return std::max<qint64>(0, it->nUntilMs - nNowMs);         // 20261029 ZJH 还剩多少（过了 = 0）
}

// 20261031 ZJH 这个账户连续失败了几次
int LoginThrottle::failures(const QString& strUser) const {
    return m_mapUsers.value(strUser.trimmed()).nFailures;   // 20261029 ZJH 没记录 = 0
}

}  // namespace quartz::ui
