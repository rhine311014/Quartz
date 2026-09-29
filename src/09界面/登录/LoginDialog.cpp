// 20260915 ZJH M8-T1：登录框（见 LoginDialog.h 头注）
#include "LoginDialog.h"
#include "PasswordPolicy.h"   // 20260925 ZJH B6：弱口令判据
#include "PermGuard.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

LoginDialog::LoginDialog(const UserStore& store, const QString& strReason, QWidget* pParent)
    : QDialog(pParent), m_store(store) {
    setWindowTitle(QStringLiteral("登录"));
    setModal(true);
    auto* pRoot = new QVBoxLayout(this);
    if (!strReason.isEmpty()) {
        auto* pReason = new QLabel(strReason, this);
        pReason->setWordWrap(true);
        pRoot->addWidget(pReason);
    }
    auto* pForm = new QFormLayout;
    m_pUser = new QComboBox(this);
    m_pUser->setEditable(true);   // 列出已有账户省得敲，也允许敲一个（万一名单很长）
    for (const UserRecord& r : store.users()) m_pUser->addItem(QStringLiteral("%1（%2）").arg(r.strName, roleName(r.role)), r.strName);
    m_pPassword = new QLineEdit(this);
    m_pPassword->setEchoMode(QLineEdit::Password);
    pForm->addRow(QStringLiteral("用户"), m_pUser);
    pForm->addRow(QStringLiteral("口令"), m_pPassword);
    pRoot->addLayout(pForm);
    m_pHint = new QLabel(this);
    m_pHint->setWordWrap(true);
    pRoot->addWidget(m_pHint);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("登录"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &LoginDialog::onTry);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_pPassword, &QLineEdit::returnPressed, this, &LoginDialog::onTry);
    pRoot->addWidget(pButtons);
    m_pPassword->setFocus();
    // 20260929 ZJH 规范审查 P0-1：用户表与备份都读坏时表是空的（UserStore::bootstrap 不再自动建 admin/admin），谁也登不上。
    // 直接说明原因并关掉「登录」键，免得现场以为是口令记错了一遍遍试；恢复步骤只写在 README 与日志里，不在登录框里公开
    if (store.users().isEmpty()) {
        m_pHint->setText(QStringLiteral("用户表不可用（与备份都读不出），暂时无法登录，产线照常以操作员运行。请联系管理员处理（见报警与日志）"));
        pButtons->button(QDialogButtonBox::Ok)->setEnabled(false);
    }
}

QString LoginDialog::userName() const {
    // 20260915 ZJH 下拉里选的项带 userData（纯用户名）；用户自己敲的没有 userData，取文本本身
    const int nIdx = m_pUser->currentIndex();
    if (nIdx >= 0 && m_pUser->currentText() == m_pUser->itemText(nIdx)) return m_pUser->itemData(nIdx).toString();
    return m_pUser->currentText().trimmed();
}

void LoginDialog::onTry() {
    Role role = Role::Operator;
    if (!m_store.verify(userName(), m_pPassword->text(), &role)) {
        m_pHint->setText(QStringLiteral("用户名或口令不对"));
        m_pPassword->selectAll();
        m_pPassword->setFocus();
        return;
    }
    m_role = role;
    // 20260925 ZJH B6：只有高于操作员的账户才算（见头文件 login 的注释）
    m_bWeak = role != Role::Operator && isDefaultLikePassword(userName(), m_pPassword->text());
    accept();
}

bool LoginDialog::login(QWidget* pParent, const UserStore& store, const QString& strReason, bool* pWeak) {
    if (pWeak) *pWeak = false;   // 20260925 ZJH B6：先写成「不弱」，取消登录那条早退也有确定值
    LoginDialog dlg(store, strReason, pParent);
    if (dlg.exec() != QDialog::Accepted) return false;
    PermGuard::instance().login(dlg.userName(), dlg.role());
    if (pWeak) *pWeak = dlg.weakPassword();
    return true;
}

}
