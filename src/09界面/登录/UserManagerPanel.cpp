// 20261027 ZJH P2-h2：用户管理——系统设置页里的一节（见 UserManagerPanel.h 头注；由 UserManagerDialog 改来）
#include "UserManagerPanel.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "Audit.h"
#include "ChangePasswordDialog.h"   // 20261029 ZJH 审核 A8-4：重置口令复用改口令框（两次输入 + 口令规矩）
#include "PasswordPolicy.h"         // 20261029 ZJH 审核 A8-4：添加 / 重置照同一套口令规矩（newPasswordProblem）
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
// 20261029 ZJH 审核 A8-4：口令输两次、点「添加」时照改口令框同一套规矩核（至少 4 位、不与用户名相同、两次一致），不合格留在框里说原因。
// pConfirm 交回第二次输入：调用方框外再核一次（程序化 accept 会绕过框里的核）
bool askNewUser(QWidget* pParent, QString* pName, Role* pRole, QString* pPassword, QString* pConfirm) {
    QDialog dlg(pParent);  // 20261031 ZJH 本函数里模态弹出的小框
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::UserManagerPanel", "添加用户"));  // 20261031 ZJH 标题栏文字
    auto* pForm = new QFormLayout(&dlg);                    // 20261031 ZJH 表单直接挂在框上
    auto* pName_ = new QLineEdit(&dlg);                     // 20261031 ZJH 用户名输入框
    pName_->setObjectName(QStringLiteral("newUserName"));   // 20261027 ZJH 用例找它
    auto* pRole_ = new QComboBox(&dlg);                     // 20261031 ZJH 角色下拉框
    pRole_->setObjectName(QStringLiteral("newUserRole"));   // 20261031 ZJH 用例找它
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) pRole_->addItem(roleDisplayName(r), static_cast<int>(r));   // 20260930 ZJH P6f：上屏名，数据是枚举
    auto* pPwd = new QLineEdit(&dlg); pPwd->setEchoMode(QLineEdit::Password);  // 20261031 ZJH 口令输入框，不回显
    pPwd->setObjectName(QStringLiteral("newUserPassword"));                    // 20261031 ZJH 用例找它
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "用户名"), pName_);  // 20261031 ZJH 用户名一行
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "角色"), pRole_);   // 20261031 ZJH 角色一行
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "口令"), pPwd);     // 20261031 ZJH 口令一行
    auto* pConfirm_ = new QLineEdit(&dlg);                          // 20261029 ZJH 审核 A8-4：再输一次（敲错一个字该账户就登不上）
    pConfirm_->setEchoMode(QLineEdit::Password);                    // 20261029 ZJH 不回显
    pConfirm_->setObjectName(QStringLiteral("newUserConfirm"));     // 20261029 ZJH 用例找它
    pForm->addRow(QCoreApplication::translate("quartz::ui::UserManagerPanel", "再输一次"), pConfirm_);   // 20261029 ZJH 第二格
    // 20261029 ZJH 审核 A8-4：规矩先写出来（同改口令框），不合格的原因写在下面一行
    pForm->addRow(new QLabel(QCoreApplication::translate("quartz::ui::UserManagerPanel", "口令至少 %1 位，不能与用户名相同").arg(kMinPasswordLength), &dlg));
    auto* pHint_ = new QLabel(&dlg);                                // 20261029 ZJH 不合格的原因
    pHint_->setObjectName(QStringLiteral("newUserHint"));           // 20261029 ZJH 用例找它（原因都是一短句，不折行：P3-h 折行标签有预算）
    pForm->addRow(pHint_);                                          // 20261029 ZJH 摆在按钮上面
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);  // 20261031 ZJH 确定与取消两颗标准按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::UserManagerPanel", "添加"));  // 20261031 ZJH 确定键改叫「添加」
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::UserManagerPanel", "取消"));  // 20261031 ZJH 取消键改叫「取消」
    // 20261029 ZJH 审核 A8-4：点「添加」先核口令，过了才关框；不过就把原因写在框里、清掉第二格让人重输（同改口令框）
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dlg, [&dlg, pName_, pPwd, pConfirm_, pHint_] {
        const QString strProblem = newPasswordProblem(pName_->text().trimmed(), pPwd->text(), pConfirm_->text());   // 20261029 ZJH 空 = 合格
        if (!strProblem.isEmpty()) {   // 20261029 ZJH 不合格：留在框里
            pHint_->setText(strProblem);   // 20261029 ZJH 说原因
            pConfirm_->clear();            // 20261029 ZJH 清第二格（两次不一致最常见）
            pConfirm_->setFocus();         // 20261029 ZJH 光标放回第二格重输
            return;                        // 20261029 ZJH 不关框
        }
        dlg.accept();   // 20261029 ZJH 合格：关框
    });
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);  // 20261031 ZJH 取消直接拒绝退出
    pForm->addRow(pButtons);  // 20261031 ZJH 按钮条放在表单最下面
    if (dlg.exec() != QDialog::Accepted) return false;  // 20261031 ZJH 模态等用户关框，没按「添加」就交回假
    *pName = pName_->text().trimmed();                  // 20261031 ZJH 交回去掉首尾空白的用户名
    *pRole = static_cast<Role>(pRole_->currentData().toInt());  // 20261031 ZJH 下拉项挂的数据换回角色枚举
    *pPassword = pPwd->text();       // 20261031 ZJH 交回口令原文
    *pConfirm = pConfirm_->text();   // 20261029 ZJH 审核 A8-4：交回第二次输入（调用方框外再核）
    return true;                     // 20261031 ZJH 用户按了「添加」且口令合格
}
}   // namespace

// 20261031 ZJH 构造：上面一行非管理员提示与提权按钮，中间用户表格，下面按钮行与提示行，起始按当前身份置灰或放开
UserManagerPanel::UserManagerPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("userManagerPanel"));  // 20261031 ZJH 对象名，供样式表与用例找
    auto* pRoot = new QVBoxLayout(this);                // 20261031 ZJH 自上而下的竖排
    // 20261027 ZJH 不是管理员时的一行：说清楚 + 提权按钮
    auto* pGateRow = new QHBoxLayout;
    m_pGate = new QLabel(tr("用户管理只有管理员能看、能改"), this);   // 20261031 ZJH 不是管理员时的那句说明
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：短的操作提示（下一步就是右边「以管理员登录…」）留在界面上——一行、次要字色（跟主题），不再折行
    bindThemedColor(m_pGate, &ThemeTokens::colorTextDim);
    m_pBtnElevate = new QPushButton(tr("以管理员登录…"), this);  // 20261031 ZJH 提权按钮
    m_pBtnElevate->setObjectName(QStringLiteral("usersElevate"));  // 20261031 ZJH 用例找它
    pGateRow->addWidget(m_pGate, 1);                       // 20261031 ZJH 说明占满左边
    pGateRow->addWidget(m_pBtnElevate);                    // 20261031 ZJH 提权按钮靠右
    pRoot->addLayout(pGateRow);  // 20261031 ZJH 提权行放在最上面
    // 20261031 ZJH 点提权：弹登录框，登上管理员就放开本节
    connect(m_pBtnElevate, &QPushButton::clicked, this, [this] {
        // 20261027 ZJH 提权：登录框从页上弹；登上管理员 → 换人 → 页调 refreshAccess 放开
        if (PermGuard::instance().require(Capability::ManageUsers)) refreshAccess();
    });
    m_pTable = new QTableWidget(0, 2, this);  // 20261031 ZJH 两列表格：用户、角色
    m_pTable->setHorizontalHeaderLabels({tr("用户"), tr("角色")});  // 20261031 ZJH 列头文字
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);  // 20261031 ZJH 两列均分表格宽度
    m_pTable->verticalHeader()->setVisible(false);              // 20261031 ZJH 不要行号列
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);             // 20261031 ZJH 点一格就选中整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);            // 20261031 ZJH 一次只选一个用户
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);              // 20261031 ZJH 表格只看不改，改走下面的按钮
    pRoot->addWidget(m_pTable, 1);  // 20261031 ZJH 表格占掉竖向的剩余空间
    auto* pBtns = new QHBoxLayout;  // 20261031 ZJH 按钮行
    m_pBtnAdd = new QPushButton(tr("添加…"), this);      // 20261031 ZJH 「添加…」
    m_pBtnRemove = new QPushButton(tr("删除"), this);    // 20261031 ZJH 「删除」
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删用户不可轻点——红描边红字（悬停红底白字）
    m_pBtnRole = new QPushButton(tr("改角色…"), this);    // 20261031 ZJH 「改角色…」
    m_pBtnPassword = new QPushButton(tr("重置口令…"), this);  // 20261031 ZJH 「重置口令…」
    pBtns->addWidget(m_pBtnAdd); pBtns->addWidget(m_pBtnRemove); pBtns->addWidget(m_pBtnRole); pBtns->addWidget(m_pBtnPassword); pBtns->addStretch(1);  // 20261031 ZJH 四颗按钮靠左排，弹簧把余下空间留在右边
    pRoot->addLayout(pBtns);  // 20261031 ZJH 按钮行放在表格下面
    m_pHint = new QLabel(tr("缺省账户 admin / engineer / operator 的口令与用户名相同，首次上线请重置"), this);  // 20261031 ZJH 缺省提醒：三个缺省账户口令同用户名，要尽快重置
    m_pHint->setObjectName(QStringLiteral("usersHint"));  // 20261031 ZJH 用例找它
    m_pHint->setWordWrap(true);  // 20261031 ZJH 长句折行
    pRoot->addWidget(m_pHint);   // 20261031 ZJH 提示行放在最下面
    connect(m_pBtnAdd, &QPushButton::clicked, this, &UserManagerPanel::onAdd);  // 20261031 ZJH 「添加…」接到加用户
    connect(m_pBtnRemove, &QPushButton::clicked, this, &UserManagerPanel::onRemove);  // 20261031 ZJH 「删除」接到删用户
    connect(m_pBtnRole, &QPushButton::clicked, this, &UserManagerPanel::onSetRole);   // 20261031 ZJH 「改角色…」接到改角色
    connect(m_pBtnPassword, &QPushButton::clicked, this, &UserManagerPanel::onResetPassword);  // 20261031 ZJH 「重置口令…」接到重置口令
    refreshAccess();  // 20261031 ZJH 起始按当前身份置灰或放开
}

// 20261031 ZJH 组合根注入用户表与它的文件路径，注入后立刻重列
void UserManagerPanel::setStore(UserStore* pStore, const QString& strPath) {
    m_pStore = pStore;  // 20261031 ZJH 记下用户表
    m_strPath = strPath;  // 20261031 ZJH 记下文件路径，写盘用
    rebuild();            // 20261031 ZJH 按新用户表重列表格
}

// 20261031 ZJH 打开这一节时：重列用户、按当前身份置灰或放开、提示行回到缺省提醒
void UserManagerPanel::reload() {
    rebuild();  // 20261031 ZJH 重列表格
    refreshAccess();  // 20261031 ZJH 按当前身份置灰或放开
    m_pHint->setText(tr("缺省账户 admin / engineer / operator 的口令与用户名相同，首次上线请重置"));   // 20261027 ZJH 上一次的结果不留
}

// 20261031 ZJH 按当前身份显隐：不是管理员只露说明与提权按钮，是管理员才露表格与提示、按钮可点
void UserManagerPanel::refreshAccess() {
    const bool bAdmin = PermGuard::instance().can(Capability::ManageUsers);   // 20261027 ZJH 此刻是不是管理员
    m_pGate->setVisible(!bAdmin);  // 20261031 ZJH 非管理员才露那句说明
    m_pBtnElevate->setVisible(!bAdmin);  // 20261031 ZJH 非管理员才露提权按钮
    // 20261027 ZJH 评审（次要）：不是管理员连表和「缺省口令 = 用户名」那句都不露（原来要先提权才进得来）
    m_pTable->setVisible(bAdmin);
    m_pHint->setVisible(bAdmin);         // 20261031 ZJH 提示行也只给管理员看
    for (QPushButton* p : {m_pBtnAdd, m_pBtnRemove, m_pBtnRole, m_pBtnPassword}) p->setEnabled(bAdmin && m_pStore);  // 20261031 ZJH 四颗按钮：是管理员且有用户表才可点
}

QString UserManagerPanel::hint() const { return m_pHint->text(); }  // 20261031 ZJH 底部提示行此刻的文字

// 20261031 ZJH 每个动作开头再判一次：有用户表且是管理员才能改，否则写提示交回假
bool UserManagerPanel::mayEdit() {
    if (m_pStore && PermGuard::instance().can(Capability::ManageUsers)) return true;  // 20261031 ZJH 有用户表且是管理员：放行
    m_pHint->setText(tr("用户管理只有管理员能改"));   // 20261027 ZJH 置灰之外的兜底（程序化 click、换人那一拍）
    return false;  // 20261031 ZJH 不能改
}

// 20261031 ZJH 按用户表重列表格：每个用户一行，列用户名与角色上屏名
void UserManagerPanel::rebuild() {
    m_pTable->setRowCount(m_pStore ? static_cast<int>(m_pStore->users().size()) : 0);  // 20261031 ZJH 行数等于用户数，没有用户表就清空
    if (!m_pStore) return;  // 20261031 ZJH 没有用户表：表格留空
    int i = 0;              // 20261031 ZJH 当前写到第几行
    for (const UserRecord& r : m_pStore->users()) {  // 20261031 ZJH 逐个用户
        m_pTable->setItem(i, 0, new QTableWidgetItem(r.strName));                 // 20261031 ZJH 第 1 列：用户名
        m_pTable->setItem(i, 1, new QTableWidgetItem(roleDisplayName(r.role)));   // 20260930 ZJH P6f：上屏名
        ++i;  // 20261031 ZJH 下一行
    }
}

// 20261031 ZJH 选中行第 1 列的用户名，没选或该格为空交回空串
QString UserManagerPanel::selectedUser() const {
    const int r = m_pTable->currentRow();  // 20261031 ZJH 当前行号，没选为负
    return (r >= 0 && m_pTable->item(r, 0)) ? m_pTable->item(r, 0)->text() : QString();  // 20261031 ZJH 有选中且有那一格就取它的字
}

// 20261031 ZJH 把用户表写盘：成了记审计并重列，写不成就整份还原内存、重列并说没改成
bool UserManagerPanel::persist(const QString& strWhat, const QString& strFrom, const QString& strTo, const UserStore& storeBefore) {
    QString strErr;  // 20261031 ZJH 写盘失败的原因
    if (!m_pStore->save(m_strPath, &strErr)) {   // 20261029 ZJH 盘上没写成
        // 20261029 ZJH 审核 A8-5：盘上没写成——内存里的用户表（登录框用的就是这一份）整份还原成改之前，表格重列，
        // 免得「表格还列着但已登不上」「这次运行有效、重启又变回去」三方对不上
        *m_pStore = storeBefore;   // 20261029 ZJH 整份还原
        rebuild();                 // 20261029 ZJH 表格按还原后的重列
        m_pHint->setText(tr("写用户表失败，这次没改成：%1").arg(strErr));   // 20261029 ZJH 说清没改成
        return false;              // 20261029 ZJH 告诉调用方别再往下做
    }
    foundation::Audit::record(strWhat, strFrom, strTo);        // 20261031 ZJH 写成了才记一条审计
    rebuild();                     // 20261031 ZJH 表格按改后的重列
    return true;                   // 20261031 ZJH 写盘成功
}

// 20261031 ZJH 加用户：先核权限，弹框收齐，再核口令规矩，加进用户表后写盘
void UserManagerPanel::onAdd() {
    if (!mayEdit()) return;   // 20261031 ZJH 不是管理员或没有用户表：不做
    QString strName, strPwd, strConfirm; Role role = Role::Operator;   // 20261029 ZJH 审核 A8-4：多收一份第二次输入
    if (!askNewUser(this, &strName, &role, &strPwd, &strConfirm)) return;         // 20261031 ZJH 用户取消了：不做
    if (!mayEdit()) return;   // 20261027 ZJH 框开着时换了人（闲置降权）
    // 20261029 ZJH 审核 A8-4：框外再核一次口令规矩（框里核过；程序化 accept 会绕过框里那一道）
    const QString strProblem = newPasswordProblem(strName, strPwd, strConfirm);   // 20261029 ZJH 空 = 合格
    if (!strProblem.isEmpty()) { m_pHint->setText(strProblem); return; }          // 20261029 ZJH 不合格：说原因、不加
    const UserStore storeBefore = *m_pStore;   // 20261029 ZJH 审核 A8-5：改之前拷一份，存盘失败整份还原
    QString strErr;  // 20261031 ZJH 加不进去的原因
    if (!m_pStore->addUser(strName, role, strPwd, &strErr)) { m_pHint->setText(strErr); return; }  // 20261031 ZJH 加不进去（如重名）：说原因，不写盘
    // 20260930 ZJH P6f：审计的键与值照旧中文（角色写中文原名，裁定 P6-g）；提示另起一行走翻译
    if (!persist(QStringLiteral("用户/添加"), QString(), QStringLiteral("%1（%2）").arg(strName, roleName(role)), storeBefore)) return;   // i18n: skip
    m_pHint->setText(tr("已添加 %1").arg(strName));  // 20261031 ZJH 说加好了
}

// 20261031 ZJH 删用户：删选中的那个，写盘后提示，删的是本人就退回操作员
void UserManagerPanel::onRemove() {
    if (!mayEdit()) return;                    // 20261031 ZJH 不是管理员或没有用户表：不做
    const QString strName = selectedUser();    // 20261031 ZJH 要删的用户
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }  // 20261031 ZJH 没选人：提示先选
    const UserStore storeBefore = *m_pStore;   // 20261029 ZJH 审核 A8-5：改之前拷一份，存盘失败整份还原
    QString strErr;  // 20261031 ZJH 删不掉的原因
    if (!m_pStore->removeUser(strName, &strErr)) { m_pHint->setText(strErr); return; }  // 20261031 ZJH 删不掉（如最后一个管理员）：说原因，不写盘
    if (!persist(QStringLiteral("用户/删除"), strName, QString(), storeBefore)) return;   // 审计的键照旧中文（i18n: skip）
    m_pHint->setText(tr("已删除 %1").arg(strName));     // 20261031 ZJH 说删好了
    // 20261029 ZJH 审核 A8-6：删的是此刻登录的本人——会话不能还按管理员放行：退回操作员，本节跟着置灰
    if (strName == PermGuard::instance().user()) {   // 20261029 ZJH 是本人
        PermGuard::instance().logout();   // 20261029 ZJH 发 userChanged：顶栏、审计执行人跟上
        refreshAccess();                  // 20261029 ZJH 本节按新身份置灰
    }
}

// 20261031 ZJH 改角色：弹下拉选新角色，改进用户表后写盘，改的是本人就按新角色重登
void UserManagerPanel::onSetRole() {
    if (!mayEdit()) return;  // 20261031 ZJH 不是管理员或没有用户表：不做
    const QString strName = selectedUser();  // 20261031 ZJH 要改的用户
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }                        // 20261031 ZJH 没选人：提示先选
    QStringList lst;         // 20261031 ZJH 三种角色的上屏名
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) lst << roleDisplayName(r);   // 20260930 ZJH P6f：上屏名；按下标换回枚举（顺序与枚举一致）
    bool bOk = false;        // 20261031 ZJH 下拉框用户按没按确定
    const QString strPick = QInputDialog::getItem(this, tr("改角色"), tr("%1 的新角色：").arg(strName), lst, 0, false, &bOk);  // 20261031 ZJH 弹下拉框选新角色，不可手填
    if (!bOk || !mayEdit()) return;  // 20261031 ZJH 取消了，或框开着时没了管理员：不做
    const Role role = static_cast<Role>(lst.indexOf(strPick));  // 20261031 ZJH 选中项的下标就是角色枚举值
    QString strOld;                  // 20261031 ZJH 改之前的角色中文原名，记审计用
    for (const UserRecord& r : m_pStore->users()) if (r.strName == strName) strOld = roleName(r.role);  // 20261031 ZJH 在用户表里找到这个人，取旧角色
    const UserStore storeBefore = *m_pStore;   // 20261029 ZJH 审核 A8-5：改之前拷一份，存盘失败整份还原
    QString strErr;                  // 20261031 ZJH 改不了的原因
    if (!m_pStore->setRole(strName, role, &strErr)) { m_pHint->setText(strErr); return; }                 // 20261031 ZJH 改不了（如降级最后一个管理员）：说原因，不写盘
    // 20260930 ZJH P6f：审计新旧值都写中文原名（不写选中的上屏字）
    if (!persist(QStringLiteral("用户/角色 %1").arg(strName), strOld, roleName(role), storeBefore)) return;   // i18n: skip
    m_pHint->setText(tr("%1 现在是%2").arg(strName, roleDisplayName(role)));  // 20261031 ZJH 说改成了什么角色
    // 20261029 ZJH 审核 A8-6：改的是此刻登录的本人——按新角色重新登录（角色只在 login 时写进权限门），本节跟着置灰 / 放开
    if (strName == PermGuard::instance().user()) {   // 20261029 ZJH 是本人
        PermGuard::instance().login(strName, role);   // 20261029 ZJH 发 userChanged：调机态、改参等能力按新角色算
        refreshAccess();                              // 20261029 ZJH 本节按新身份置灰
    }
}

// 20261031 ZJH 重置口令：用改口令框收新口令，框外再核一遍规矩，改进用户表后写盘
void UserManagerPanel::onResetPassword() {
    if (!mayEdit()) return;  // 20261031 ZJH 不是管理员或没有用户表：不做
    const QString strName = selectedUser();    // 20261031 ZJH 要重置的用户
    if (strName.isEmpty()) { m_pHint->setText(tr("先选一个用户")); return; }  // 20261031 ZJH 没选人：提示先选
    // 20261029 ZJH 审核 A8-4：复用改口令框——新口令输两次、照口令规矩核（至少 4 位、不与用户名相同、两次一致），不合格留在框里说
    ChangePasswordDialog dlg(strName, this);   // 20261029 ZJH 给这个账户（框里核「不与用户名相同」要用）
    dlg.setWindowTitle(tr("重置口令"));   // 20261029 ZJH 管理员替人重置：标题照原来的叫法
    if (dlg.exec() != QDialog::Accepted || !mayEdit()) return;   // 20261029 ZJH 取消 / 框开着时没了管理员
    const QString strPwd = dlg.password();   // 20261029 ZJH 框里核过的新口令
    // 20261029 ZJH 框外再核一次长度与「不与用户名相同」（程序化 accept 会绕过框里那一道；两次一致框里已核）
    const QString strProblem = newPasswordProblem(strName, strPwd, strPwd);   // 20261029 ZJH 空 = 合格
    if (!strProblem.isEmpty()) { m_pHint->setText(strProblem); return; }      // 20261029 ZJH 不合格：说原因、不改
    const UserStore storeBefore = *m_pStore;   // 20261029 ZJH 审核 A8-5：改之前拷一份，存盘失败整份还原
    QString strErr;  // 20261031 ZJH 改不了的原因
    if (!m_pStore->setPassword(strName, strPwd, &strErr)) { m_pHint->setText(strErr); return; }  // 20261031 ZJH 改不了：说原因，不写盘
    if (!persist(QStringLiteral("用户/口令 %1").arg(strName), QStringLiteral("*"), QStringLiteral("*"), storeBefore)) return;   // 与 main.cpp 改口令同一个审计键（i18n: skip）
    m_pHint->setText(tr("%1 的口令已重置").arg(strName));  // 20261031 ZJH 说重置好了
}

}
