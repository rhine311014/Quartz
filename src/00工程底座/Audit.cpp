// 20260915 ZJH M8-T1：审计上下文（见 Audit.h 头注）
#include "Audit.h"

#include <QMutex>
#include <QMutexLocker>

namespace quartz::foundation {

namespace {
QMutex& auditMutex() { static QMutex s_mutex; return s_mutex; }  // 20261031 ZJH 护住当前用户名的锁，函数内静态，首次用到时才构造
QString& auditUser() { static QString s_strUser; return s_strUser; }  // 20261031 ZJH 进程内唯一的当前用户名，空串 = 未登录
thread_local int s_nMuteDepth = 0;   // 20261024 ZJH P2-a2：本线程上 ScopedAuditMute 的层数（> 0 = 暂停记审计）
}   // namespace

ScopedAuditMute::ScopedAuditMute() { ++s_nMuteDepth; }    // 20261024 ZJH 进作用域：本线程暂停
ScopedAuditMute::~ScopedAuditMute() { --s_nMuteDepth; }   // 20261024 ZJH 出作用域：退一层

// 20261031 ZJH 登录或注销时写当前用户名（空串 = 未登录）
void Audit::setUser(const QString& strUser) {
    QMutexLocker lock(&auditMutex());                     // 20261031 ZJH 用户名可能被别的线程同时读，持锁写
    auditUser() = strUser;  // 20261031 ZJH 替换进程内那份当前用户名
}

// 20261031 ZJH 读当前用户名
QString Audit::user() {
    QMutexLocker lock(&auditMutex());  // 20261031 ZJH 持锁读，防止与登录、注销同时写撞上
    return auditUser();                // 20261031 ZJH 返回一份拷贝，出了锁也安全
}

// 20261031 ZJH 记一条审计，用户名取进程内的当前用户
void Audit::record(const QString& strWhat, const QString& strFrom, const QString& strTo) {
    if (s_nMuteDepth > 0) return;   // 20261024 ZJH P2-a2：本线程在试搭（ScopedAuditMute）：不记
    QString strUser = user();       // 20261031 ZJH 先取当前用户名的副本
    if (strUser.isEmpty()) strUser = QStringLiteral("未登录");  // 20261031 ZJH 没登录时写「未登录」，审计里不留空用户名
    Logger::instance().audit(strUser, strWhat, strFrom, strTo);  // 20261031 ZJH 交给日志的审计通道落盘，不受日志级别过滤
}

// 20261031 ZJH 记一条审计，用户名由调用方给，不读也不改进程内的当前用户
void Audit::recordAs(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo) {
    // 20261015 ZJH Q12c 评审：用户名由调用方给（任意线程可调；Logger::audit 本身线程安全）
    if (s_nMuteDepth > 0) return;   // 20261024 ZJH P2-a2：本线程在试搭（ScopedAuditMute）：不记
    Logger::instance().audit(strUser.isEmpty() ? QStringLiteral("未登录") : strUser, strWhat, strFrom, strTo);   // 20261015 ZJH 空 = 未登录（同 record）
}

}
