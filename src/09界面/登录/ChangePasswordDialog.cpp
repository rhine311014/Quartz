// 20260925 ZJH B6：改口令框（见 ChangePasswordDialog.h 头注）
#include "ChangePasswordDialog.h"
#include "PasswordPolicy.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

ChangePasswordDialog::ChangePasswordDialog(const QString& strUser, QWidget* pParent)
    : QDialog(pParent), m_strUser(strUser) {
    setWindowTitle(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "修改口令"));
    setModal(true);
    auto* pRoot = new QVBoxLayout(this);
    auto* pWho = new QLabel(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "账户：%1").arg(strUser), this);
    pWho->setTextFormat(Qt::PlainText);   // 用户名来自用户表，不当富文本解释
    pRoot->addWidget(pWho);
    auto* pForm = new QFormLayout;
    m_pPassword = new QLineEdit(this);
    m_pPassword->setEchoMode(QLineEdit::Password);
    m_pConfirm = new QLineEdit(this);
    m_pConfirm->setEchoMode(QLineEdit::Password);
    pForm->addRow(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "新口令"), m_pPassword);
    pForm->addRow(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "再输一次"), m_pConfirm);
    pRoot->addLayout(pForm);
    // 20260925 ZJH 规矩先写出来，而不是等用户撞了再说
    auto* pRule = new QLabel(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "至少 %1 位，不能与用户名相同").arg(kMinPasswordLength), this);
    pRoot->addWidget(pRule);
    m_pHint = new QLabel(this);
    m_pHint->setWordWrap(true);
    pRoot->addWidget(m_pHint);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "修改"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &ChangePasswordDialog::onTry);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    // 20260925 ZJH P3 复查 R9：不再另接 returnPressed。回车本来就会冒泡到对话框、点下缺省的「修改」（→ onTry）；
    // 两条都接时不合格输入会跑两遍 onTry，第一遍清空了「再输一次」，第二遍报的是错的「两次输入不一致」
    pRoot->addWidget(pButtons);
    m_pPassword->setFocus();
}

QString ChangePasswordDialog::password() const {
    return m_pPassword->text();
}

void ChangePasswordDialog::onTry() {
    const QString strProblem = newPasswordProblem(m_strUser, m_pPassword->text(), m_pConfirm->text());
    if (!strProblem.isEmpty()) {
        // 20260925 ZJH 不合格：原因写在框里，清掉「再输一次」让人重输（两次不一致最常见）
        m_pHint->setText(strProblem);
        m_pConfirm->clear();
        m_pConfirm->setFocus();
        return;
    }
    accept();
}

}
