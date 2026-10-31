#pragma once
// 20261029 ZJH 审核 A8-7：账户登录失败的递增延时——登录框与进调机框共用一份，按用户名记。
// 同一账户连续失败 kLoginFreeFailures（5）次起，每次失败后要等 1 s、2 s、4 s……封顶 30 s 才能再试；成功一次清零。
// 不锁账号（产线现场锁账号只会让人去找工程师改配置，见 LoginDialog.h 头注），只把猜口令拖慢。
// 纯逻辑：时刻由调用方给（毫秒，单调钟），用例注入；不含 QWidget（TestPermissions.cpp）
#include <QHash>
#include <QString>
#include <QtGlobal>

namespace quartz::ui {

constexpr int    kLoginFreeFailures = 5;       // 20261029 ZJH 连错第几次起开始延时
constexpr qint64 kLoginFirstDelayMs = 1000;    // 20261029 ZJH 第一次延时 1 s
constexpr qint64 kLoginMaxDelayMs = 30000;     // 20261029 ZJH 延时封顶 30 s

// 20261029 ZJH 连续失败 nFailures 次之后要等多久（毫秒）：不到 5 次 = 0；第 5 次 1 s，之后每多错一次翻倍，封顶 30 s
qint64 loginDelayAfterFailures(int nFailures);

// 20261031 ZJH 登录失败节流：按用户名记连续失败次数与可再试的时刻，登录框与进调机框共用
class LoginThrottle {
public:
    static LoginThrottle& instance();   // 20261029 ZJH 进程内一份（关框重开、换一个框都不清零）
    static qint64 nowMs();              // 20261029 ZJH 单调钟（毫秒）：框里取「此刻」用它

    // 20261029 ZJH 记一次失败；返回此后要等的毫秒（0 = 不用等）
    qint64 recordFailure(const QString& strUser, qint64 nNowMs);
    // 20261029 ZJH 登上了：这个账户清零
    void recordSuccess(const QString& strUser);
    // 20261029 ZJH 此刻还要等多少毫秒（0 = 可以试）
    qint64 remainingMs(const QString& strUser, qint64 nNowMs) const;
    // 20261029 ZJH 连续失败了几次
    int failures(const QString& strUser) const;

private:
    // 20261031 ZJH 一个账户的节流记录
    struct Entry {
        int    nFailures = 0;   // 20261029 ZJH 连续失败次数
        qint64 nUntilMs = 0;    // 20261029 ZJH 等到这一刻（单调钟毫秒）才能再试
    };
    QHash<QString, Entry> m_mapUsers;   // 20261029 ZJH 用户名（去首尾空白）→ 记录
};

}  // namespace quartz::ui
