#include "PasswordPolicy.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 是不是缺省式弱口令：为空，或与用户名相同（不分大小写、去首尾空白）
bool isDefaultLikePassword(const QString& strUser, const QString& strPassword) {
    const QString strPwd = strPassword.trimmed();  // 20261031 ZJH 去掉首尾空白再判
    if (strPwd.isEmpty()) return true;   // 空口令：比缺省口令还弱
    // 20260925 ZJH 不分大小写：「Admin」配「admin」一样是猜得到的
    return QString::compare(strPwd, strUser.trimmed(), Qt::CaseInsensitive) == 0;
}

// 20261031 ZJH 新口令的问题说明，空串表示可用：依次查两次不一致、太短、与用户名相同
QString newPasswordProblem(const QString& strUser, const QString& strPassword, const QString& strConfirm) {
    if (strPassword != strConfirm) return QCoreApplication::translate("quartz::ui::PasswordPolicy", "两次输入的口令不一致");   // 最常见：手滑，先说这个
    // 20261031 ZJH 去首尾空白后不足最小位数（空口令也落在这里）
    if (strPassword.trimmed().size() < kMinPasswordLength) {
        // 20261031 ZJH 提示里带上最小位数
        return QCoreApplication::translate("quartz::ui::PasswordPolicy", "口令至少 %1 位").arg(kMinPasswordLength);
    }
    // 20261031 ZJH 与用户名相同（走到这里口令已够长，不会是空的）
    if (isDefaultLikePassword(strUser, strPassword)) return QCoreApplication::translate("quartz::ui::PasswordPolicy", "口令不能与用户名相同");
    return QString();   // 空串 = 没问题
}

}
