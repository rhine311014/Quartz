// 20261027 ZJH P2-h2：用户管理——系统设置页里的一节（见 UserManagerPanel.h 头注；由 UserManagerDialog 改来）
#include "UserManagerPanel.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "Audit.h"
#include "PermGuard.h"   // 20261027 ZJH 只有管理员能动
#include "ThemedStyle.h"   // 20261028 ZJH P3-h：留着的一行提示上次要字色（跟主题）

#include <QComboBox>
#include <QDialog>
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
// 20260915 ZJH 小对话框：用户名 + 角色 + 口令（添加用）。20261027 ZJH 从页上弹（2 级）
bool askNewUser(QWidget* pParent, QString* pName, Role* pRole, QString* pPassword) {
    QDialog dlg(pParent);
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::UserManagerPanel", "添加用户"));
    auto* pForm = new QFormLayout(&dlg);
    auto* pName_ = new QLineEdit(&dlg);
    pName_->setObjectName(QStringLiteral("newUserName"));   // 20261027 ZJH 用例找它
    auto* pRole_ = new QComboBox(&dlg);
    pRole_->setObjectName(QStringLiteral("newUserRole"));
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) pRole_->addItem(roleDisplayName(r), static_cast<int>(r));   // 20260930 ZJH P6f：上屏名，数据是枚举
    auto* pPwd = new QLineEdit(&dlg); pPwd->setEchoMode(QLineEdit::Password);
    pPwd->setObjectName(QStringLiteral("newUserPassword"));
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "用户名"), pName_);
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "角色"), pRole_);
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "口令"), pPwd);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::UserManagerPanel", "添加"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::UserManagerPanel", "取消"));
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

UserManagerPanel::UserManagerPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("userManagerPanel"));
    auto* pRoot = new QVBoxLayout(this);
    // 20261027 ZJH 不是管理员时的一行：说清楚 + 提权按钮
    auto* pGateRow = new QHBoxLayout;
    m_pGate = new QLabel(tr("用户管理只有管理员能看、能改"), this);
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：短的操作提示（下一步就是右边「以管理员登录…」）留在界面上——一行、次要字色（跟主题），不再折行
    bindThemedColor(m_pGate, &ThemeTokens::colorTextDim);
    m_pBtnElevate = new QPushButton(tr("以管理员登录…"), this);
    m_pBtnElevate->setObjectName(QStringLiteral("usersElevate"));
    pGateRow->addWidget(m_pGate, 1);
    pGateRow->addWidget(m_pBtnElevate);
    pRoot->addLayout(pGateRow);
    connect(m_pBtnElevate, &QPushButton::clicked, this, [this] {
        // 20261027 ZJH 提权：登录框从页上弹；登上管理员 → 换人 → 页调 refreshAccess 放开
        if (PermGuard::instance().require(Capability::ManageUsers)) refreshAccess();
    });
    m_pTable = new QTableWidget(0, 2, this);
    m_pTable->setHorizontalHeaderLabels({tr("用户"), tr("角色")});
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    pRoot->addWidget(m_pTable, 1);
    auto* pBtns = new QHBoxLayout;
    m_pBtnAdd = new QPushButton(tr("添加…"), this);
    m_pBtnRemove = new QPushButton(tr("删除"), this);
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删用户不可轻点——红描边红字（悬停红底白字）
    m_pBtnRole = new QPushButton(tr("改角色…"), this);
    m_pBtnPassword = new QPushButton(tr("重置口令…"), this);
    pBtns->addWidget(m_pBtnAdd); pBtns->addWidget(m_pBtnRemove); pBtns->addWidget(m_pBtnRole); pBtns->addWidget(m_pBtnPassword); pBtns->addStretch(1);
    pRoot->addLayout(pBtns);
    m_pHint = new QLabel(tr("缺省账户 admin / engineer / operator 的口令与用户名相同，首次上线请重置"), this);
    m_pHint->setObjectName(QStringLiteral("usersHint"));
    m_pHint->setWordWrap(true);
    pRoot->addWidget(m_pHint);
    connect(m_pBtnAdd, &QPushButton::clicked, this, &UserManagerPanel::onAdd);
    connect(m_pBtnRemove, &QPushButton::clicked, this, &UserManagerPanel::onRemove);
    connect(m_pBtnRole, &QPushButton::clicked, this, &UserManagerPanel::onSetRole);
    connect(m_pBtnPassword, &QPushButton::clicked, this, &UserManagerPanel::onResetPassword);
    refreshAccess();
}

void UserManagerPanel::setStore(UserStore* pStore, const QString& strPath) {
    m_pStore = pStore;
    m_strPath = strPath;
    rebuild();
}

void UserManagerPanel::reload() {
    rebuild();
    refreshAccess();
    m_pHint->setText(tr("缺省账户 admin / engineer / operator 的口令与用户名相同，首次上线请重置"));   // 20261027 ZJH 上一次的结果不留
}

void UserManagerPanel::refreshAccess() {
    const bool bAdmin = PermGuard::instance().can(Capability::ManageUsers);   // 20261027 ZJH 此刻是不是管理员
    m_pGate->setVisible(!bAdmin);
    m_pBtnElevate->setVisible(!bAdmin);
    // 20261027 ZJH 评审（次要）：不是管理员连表和「缺省口令 = 用户名」那句都不露（原来要先提权才进得来）
    m_pTable->setVisible(bAdmin);
    m_pHint->setVisible(bAdmin);
    for (QPushButton* p : {m_pBtnAdd, m_pBtnRemove, m_pBtnRole, m_pBtnPassword}) p->setEnabled(bAdmin && m_pStore);
}

QString UserManagerPanel::hint() const { return m_pHint->text(); }

bool UserManagerPanel::mayEdit() {
    if (m_pStore && PermGuard::instance().can(Capability::ManageUsers)) return true;
    m_pHint->setText(tr("用户管理只有管理员能改"));   // 20261027 ZJH 置灰之外的兜底（程序化 click、换人那一拍）
    return false;
}

void UserManagerPanel::rebuild() {
    m_pTable->setRowCount(m_pStore ? static_cast<int>(m_pStore->users().size()) : 0);
    if (!m_pStore) return;
    int i = 0;
    for (const UserRecord& r : m_pStore->users()) {
        m_pTable->setItem(i, 0, new QTableWidgetItem(r.strName));
        m_pTable->setItem(i, 1, new QTableWidgetItem(roleDisplayName(r.role)));   // 20260930 ZJH P6f：上屏名
        ++i;
    }
}

QString UserManagerPanel::selectedUser() const {
    const int r = m_pTable->currentRow();
    return (r >= 0 && m_pTable->item(r, 0)) ? m_pTable->item(r, 0)->text() : QString();
}

bool UserManagerPanel::persist(const QString& strWhat, const QString& strFrom, const QString& strTo) {
    QString strErr;
    if (!m_pStore->save(m_strPath, &strErr)) { m_pHint->setText(tr("写用户表失败：%1").arg(strErr)); return false; }
    foundation::Audit::record(strWhat, strFrom, strTo);
    rebuild();
    return true;
}

void UserManagerPanel::onAdd() {
    if (!mayEdit()) return;
    QString strName, strPwd; Role role = Role::Operator;
    if (!askNewUser(this, &strName, &role, &strPwd)) return;
    if (!mayEdit()) return;   // 20261027 ZJH 框开着时换了人（闲置降权）
    QString strErr;
    if (!m_pStore->addUser(strName, role, strPwd, &strErr)) { m_pHint->setText(strErr); return; }
    // 20260930 ZJH P6f：审计的键与值照旧中文（角色写中文原名，裁定 P6-g）；提示另起一行走翻译
    if (!persist(QStringLiteral("用户/添加"), QString(), QStringLiteral("%1（%2）").arg(strName, roleName(role)))) return;   // i18n: skip
    m_pHint->setText(tr("已添加 %1").arg(strName));
}

void UserManagerPanel::onRemove() {
    if (!mayEdit()) return;
    const QString strName = selectedUser();
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }
    QString strErr;
    if (!m_pStore->removeUser(strName, &strErr)) { m_pHint->setText(strErr); return; }
    if (!persist(QStringLiteral("用户/删除"), strName, QString())) return;   // 审计的键照旧中文（i18n: skip）
    m_pHint->setText(tr("已删除 %1").arg(strName));
}

void UserManagerPanel::onSetRole() {
    if (!mayEdit()) return;
    const QString strName = selectedUser();
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }
    QStringList lst;
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) lst << roleDisplayName(r);   // 20260930 ZJH P6f：上屏名；按下标换回枚举（顺序与枚举一致）
    bool bOk = false;
    const QString strPick = QInputDialog::getItem(this, tr("改角色"), tr("%1 的新角色：").arg(strName), lst, 0, false, &bOk);
    if (!bOk || !mayEdit()) return;
    const Role role = static_cast<Role>(lst.indexOf(strPick));
    QString strOld;
    for (const UserRecord& r : m_pStore->users()) if (r.strName == strName) strOld = roleName(r.role);
    QString strErr;
    if (!m_pStore->setRole(strName, role, &strErr)) { m_pHint->setText(strErr); return; }
    // 20260930 ZJH P6f：审计新旧值都写中文原名（不写选中的上屏字）
    if (!persist(QStringLiteral("用户/角色 %1").arg(strName), strOld, roleName(role))) return;   // i18n: skip
    m_pHint->setText(tr("%1 现在是%2").arg(strName, roleDisplayName(role)));
}

void UserManagerPanel::onResetPassword() {
    if (!mayEdit()) return;
    const QString strName = selectedUser();
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }
    bool bOk = false;
    const QString strPwd = QInputDialog::getText(this, tr("重置口令"), tr("%1 的新口令：").arg(strName), QLineEdit::Password, QString(), &bOk);
    if (!bOk || !mayEdit()) return;
    QString strErr;
    if (!m_pStore->setPassword(strName, strPwd, &strErr)) { m_pHint->setText(strErr); return; }
    if (!persist(QStringLiteral("用户/口令 %1").arg(strName), QStringLiteral("*"), QStringLiteral("*"))) return;   // 与 main.cpp 改口令同一个审计键（i18n: skip）
    m_pHint->setText(tr("%1 的口令已重置").arg(strName));
}

}
