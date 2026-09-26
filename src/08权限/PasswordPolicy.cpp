#include "PasswordPolicy.h"

namespace quartz::ui {

bool isDefaultLikePassword(const QString& strUser, const QString& strPassword) {
    const QString strPwd = strPassword.trimmed();
    if (strPwd.isEmpty()) return true;   // 空口令：比缺省口令还弱
    // 20260925 ZJH 不分大小写：「Admin」配「admin」一样是猜得到的
    return QString::compare(strPwd, strUser.trimmed(), Qt::CaseInsensitive) == 0;
}

QString newPasswordProblem(const QString& strUser, const QString& strPassword, const QString& strConfirm) {
    if (strPassword != strConfirm) return QStringLiteral("两次输入的口令不一致");   // 最常见：手滑，先说这个
    if (strPassword.trimmed().size() < kMinPasswordLength) {
        return QStringLiteral("口令至少 %1 位").arg(kMinPasswordLength);
    }
    if (isDefaultLikePassword(strUser, strPassword)) return QStringLiteral("口令不能与用户名相同");
    return QString();   // 空串 = 没问题
}

}
