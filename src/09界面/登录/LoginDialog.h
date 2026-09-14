#pragma once
// 20260915 ZJH M8-T1：登录框——用户名 + 口令。两个用法：① 顶栏「登录」主动登录；② PermGuard 提权（"需要「进入调机」权限"）。
// 口令验证走 UserStore，成功后 PermGuard::login；口令不对留在框里重试（连试三次也不锁——产线现场锁账号只会让人去找工程师改配置）
#include "UserStore.h"

#include <QDialog>
#include <QString>

class QComboBox;
class QLineEdit;
class QLabel;

namespace quartz::ui {

class LoginDialog : public QDialog {
    Q_OBJECT
public:
    LoginDialog(const UserStore& store, const QString& strReason, QWidget* pParent = nullptr);
    // 20260915 ZJH 一步到位：弹框 → 验证 → PermGuard::login。返回是否登录成功
    static bool login(QWidget* pParent, const UserStore& store, const QString& strReason);
    QString userName() const;
    Role    role() const { return m_role; }

private:
    void onTry();

    const UserStore& m_store;
    QComboBox*       m_pUser = nullptr;
    QLineEdit*       m_pPassword = nullptr;
    QLabel*          m_pHint = nullptr;
    Role             m_role = Role::Operator;
};

}
