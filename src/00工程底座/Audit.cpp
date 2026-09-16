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

}
