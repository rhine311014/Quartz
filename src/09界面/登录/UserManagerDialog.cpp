// 20260915 ZJH M8-T1：用户管理（见 UserManagerDialog.h 头注）
#include "UserManagerDialog.h"
#include "Audit.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260915 ZJH 小对话框：用户名 + 角色 + 口令（添加用）
bool askNewUser(QWidget* pParent, QString* pName, Role* pRole, QString* pPassword) {
    QDialog dlg(pParent);
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::UserManagerDialog", "添加用户"));
    auto* pForm = new QFormLayout(&dlg);
    auto* pName_ = new QLineEdit(&dlg);
    auto* pRole_ = new QComboBox(&dlg);
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) pRole_->addItem(roleDisplayName(r), static_cast<int>(r));   // 20260930 ZJH P6f：上屏名，数据是枚举
    auto* pPwd = new QLineEdit(&dlg); pPwd->setEchoMode(QLineEdit::Password);
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerDialog", "用户名"), pName_);
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerDialog", "角色"), pRole_);
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerDialog", "口令"), pPwd);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::UserManagerDialog", "添加"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::UserManagerDialog", "取消"));
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    pForm->addRow(pButtons);
    if (dlg.exec() != QDialog::Accepted) return false;
    *pName = pName_->text().trimmed();
    *pRole = static_cast<Role>(pRole_->currentData().toInt());
    *pPassword = pPwd->text();
    return true;
}
}   // namespace

UserManagerDialog::UserManagerDialog(UserStore& store, const QString& strPath, QWidget* pParent)
    : QDialog(pParent), m_store(store), m_strPath(strPath) {
    setWindowTitle(tr("用户管理"));
    setModal(true);
    resize(460, 360);
    auto* pRoot = new QVBoxLayout(this);
    m_pTable = new QTableWidget(0, 2, this);
    m_pTable->setHorizontalHeaderLabels({tr("用户"), tr("角色")});
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pRoot->addWidget(m_pTable, 1);
    auto* pBtns = new QHBoxLayout;
    auto* pAdd = new QPushButton(tr("添加…"), this);
    auto* pDel = new QPushButton(tr("删除"), this);
    auto* pRole = new QPushButton(tr("改角色…"), this);
    auto* pPwd = new QPushButton(tr("重置口令…"), this);
    pBtns->addWidget(pAdd); pBtns->addWidget(pDel); pBtns->addWidget(pRole); pBtns->addWidget(pPwd); pBtns->addStretch(1);
    pRoot->addLayout(pBtns);
    m_pHint = new QLabel(tr("缺省账户 admin / engineer / operator 的口令与用户名相同，首次上线请重置"), this);
    m_pHint->setWordWrap(true);
    pRoot->addWidget(m_pHint);
    auto* pClose = new QDialogButtonBox(QDialogButtonBox::Close, this);
    pClose->button(QDialogButtonBox::Close)->setText(tr("关闭"));
    connect(pClose, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(pClose, &QDialogButtonBox::accepted, this, &QDialog::accept);
    pRoot->addWidget(pClose);
    connect(pAdd, &QPushButton::clicked, this, &UserManagerDialog::onAdd);
    connect(pDel, &QPushButton::clicked, this, &UserManagerDialog::onRemove);
    connect(pRole, &QPushButton::clicked, this, &UserManagerDialog::onSetRole);
    connect(pPwd, &QPushButton::clicked, this, &UserManagerDialog::onResetPassword);
    rebuild();
}

void UserManagerDialog::rebuild() {
    m_pTable->setRowCount(static_cast<int>(m_store.users().size()));
    int i = 0;
    for (const UserRecord& r : m_store.users()) {
        m_pTable->setItem(i, 0, new QTableWidgetItem(r.strName));
        m_pTable->setItem(i, 1, new QTableWidgetItem(roleDisplayName(r.role)));   // 20260930 ZJH P6f：上屏名
        ++i;
    }
}

QString UserManagerDialog::selectedUser() const {
    const int r = m_pTable->currentRow();
    return (r >= 0 && m_pTable->item(r, 0)) ? m_pTable->item(r, 0)->text() : QString();
}

bool UserManagerDialog::persist(const QString& strWhat, const QString& strFrom, const QString& strTo) {
    QString strErr;
    if (!m_store.save(m_strPath, &strErr)) { m_pHint->setText(tr("写用户表失败：%1").arg(strErr)); return false; }
    foundation::Audit::record(strWhat, strFrom, strTo);
    rebuild();
    return true;
}

void UserManagerDialog::onAdd() {
    QString strName, strPwd; Role role = Role::Operator;
    if (!askNewUser(this, &strName, &role, &strPwd)) return;
    QString strErr;
    if (!m_store.addUser(strName, role, strPwd, &strErr)) { m_pHint->setText(strErr); return; }
    // 20260930 ZJH P6f：审计的键与值照旧中文（角色写中文原名，裁定 P6-g）；提示另起一行走翻译
    if (!persist(QStringLiteral("用户/添加"), QString(), QStringLiteral("%1（%2）").arg(strName, roleName(role)))) return;   // i18n: skip
    m_pHint->setText(tr("已添加 %1").arg(strName));
}

void UserManagerDialog::onRemove() {
    const QString strName = selectedUser();
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }
    QString strErr;
    if (!m_store.removeUser(strName, &strErr)) { m_pHint->setText(strErr); return; }
    if (!persist(QStringLiteral("用户/删除"), strName, QString())) return;   // 审计的键照旧中文（i18n: skip）
    m_pHint->setText(tr("已删除 %1").arg(strName));
}

void UserManagerDialog::onSetRole() {
    const QString strName = selectedUser();
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }
    QStringList lst;
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) lst << roleDisplayName(r);   // 20260930 ZJH P6f：上屏名；按下标换回枚举（顺序与枚举一致）
    bool bOk = false;
    const QString strPick = QInputDialog::getItem(this, tr("改角色"), tr("%1 的新角色：").arg(strName), lst, 0, false, &bOk);
    if (!bOk) return;
    const Role role = static_cast<Role>(lst.indexOf(strPick));
    QString strOld;
    for (const UserRecord& r : m_store.users()) if (r.strName == strName) strOld = roleName(r.role);
    QString strErr;
    if (!m_store.setRole(strName, role, &strErr)) { m_pHint->setText(strErr); return; }
    // 20260930 ZJH P6f：审计新旧值都写中文原名（不写选中的上屏字）
    if (!persist(QStringLiteral("用户/角色 %1").arg(strName), strOld, roleName(role))) return;   // i18n: skip
    m_pHint->setText(tr("%1 现在是%2").arg(strName, roleDisplayName(role)));
}

void UserManagerDialog::onResetPassword() {
    const QString strName = selectedUser();
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }
    bool bOk = false;
    const QString strPwd = QInputDialog::getText(this, tr("重置口令"), tr("%1 的新口令：").arg(strName), QLineEdit::Password, QString(), &bOk);
    if (!bOk) return;
    QString strErr;
    if (!m_store.setPassword(strName, strPwd, &strErr)) { m_pHint->setText(strErr); return; }
    if (!persist(QStringLiteral("用户/口令 %1").arg(strName), QStringLiteral("*"), QStringLiteral("*"))) return;   // 与 main.cpp 改口令同一个审计键（i18n: skip）
    m_pHint->setText(tr("%1 的口令已重置").arg(strName));
}

}
