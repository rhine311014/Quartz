// 20260915 ZJH M8-T1：审计上下文（见 Audit.h 头注）
#include "Audit.h"

#include <QMutex>
#include <QMutexLocker>

namespace quartz::foundation {

namespace {
QMutex& auditMutex() { static QMutex s_mutex; return s_mutex; }
QString& auditUser() { static QString s_strUser; return s_strUser; }
}   // namespace

void Audit::setUser(const QString& strUser) {
    QMutexLocker lock(&auditMutex());
    auditUser() = strUser;
}

QString Audit::user() {
    QMutexLocker lock(&auditMutex());
    return auditUser();
}

void Audit::record(const QString& strWhat, const QString& strFrom, const QString& strTo) {
    QString strUser = user();
    if (strUser.isEmpty()) strUser = QStringLiteral("未登录");
    Logger::instance().audit(strUser, strWhat, strFrom, strTo);
}

void Audit::recordAs(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo) {
    // 20261015 ZJH Q12c 评审：用户名由调用方给（任意线程可调；Logger::audit 本身线程安全）
    Logger::instance().audit(strUser.isEmpty() ? QStringLiteral("未登录") : strUser, strWhat, strFrom, strTo);   // 20261015 ZJH 空 = 未登录（同 record）
}

}
