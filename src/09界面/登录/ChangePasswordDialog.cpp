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

// 20261031 ZJH 构造：摆账户名、两个口令框、规矩说明、原因提示与按钮
ChangePasswordDialog::ChangePasswordDialog(const QString& strUser, QWidget* pParent)
    : QDialog(pParent), m_strUser(strUser) {
    setWindowTitle(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "修改口令"));  // 20261031 ZJH 窗口标题：修改口令
    setModal(true);                       // 20261031 ZJH 模态：改完或取消前不许操作别的窗口
    auto* pRoot = new QVBoxLayout(this);  // 20261031 ZJH 竖排根布局，自上而下摆各块
    auto* pWho = new QLabel(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "账户：%1").arg(strUser), this);  // 20261031 ZJH 第一行显示正在给哪个账户改口令
    pWho->setTextFormat(Qt::PlainText);   // 用户名来自用户表，不当富文本解释
    pRoot->addWidget(pWho);               // 20261031 ZJH 账户名标签放在最上面
    auto* pForm = new QFormLayout;        // 20261031 ZJH 表单布局：左标签右输入框
    m_pPassword = new QLineEdit(this);    // 20261031 ZJH 新口令输入框
    m_pPassword->setEchoMode(QLineEdit::Password);  // 20261031 ZJH 掩码显示，旁人看不到口令
    m_pConfirm = new QLineEdit(this);               // 20261031 ZJH 确认框：再输一次防手滑
    m_pConfirm->setEchoMode(QLineEdit::Password);   // 20261031 ZJH 同样掩码显示
    pForm->addRow(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "新口令"), m_pPassword);  // 20261031 ZJH 表单第一行：新口令
    pForm->addRow(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "再输一次"), m_pConfirm);  // 20261031 ZJH 表单第二行：再输一次
    pRoot->addLayout(pForm);                        // 20261031 ZJH 表单放进根布局
    // 20260925 ZJH 规矩先写出来，而不是等用户撞了再说
    auto* pRule = new QLabel(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "至少 %1 位，不能与用户名相同").arg(kMinPasswordLength), this);
    pRoot->addWidget(pRule);                        // 20261031 ZJH 规矩说明放在表单下方
    m_pHint = new QLabel(this);                     // 20261031 ZJH 校验不通过时显示原因的标签，初始为空
    m_pHint->setWordWrap(true);                     // 20261031 ZJH 原因可能较长，允许折行显示
    pRoot->addWidget(m_pHint);                      // 20261031 ZJH 原因标签放在规矩说明下方
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);  // 20261031 ZJH 确定加取消两颗标准按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "修改"));  // 20261031 ZJH 确定按钮改叫「修改」
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::ChangePasswordDialog", "取消"));  // 20261031 ZJH 取消按钮显式写中文文字
    connect(pButtons, &QDialogButtonBox::accepted, this, &ChangePasswordDialog::onTry);            // 20261031 ZJH 点「修改」先走校验，不直接关框
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);                        // 20261031 ZJH 点「取消」直接关框，不改口令
    // 20260925 ZJH P3 复查 R9：不再另接 returnPressed。回车本来就会冒泡到对话框、点下缺省的「修改」（→ onTry）；
    // 两条都接时不合格输入会跑两遍 onTry，第一遍清空了「再输一次」，第二遍报的是错的「两次输入不一致」
    pRoot->addWidget(pButtons);
    m_pPassword->setFocus();  // 20261031 ZJH 打开时光标落在新口令框，可直接输入
}

// 20261031 ZJH 取已通过校验的新口令，调用方在框关闭且为接受时读取
QString ChangePasswordDialog::password() const {
    return m_pPassword->text();  // 20261031 ZJH 返回新口令框里的原文
}

// 20261031 ZJH 点「修改」时校验：合格就关框接受，不合格留在框里重输
void ChangePasswordDialog::onTry() {
    const QString strProblem = newPasswordProblem(m_strUser, m_pPassword->text(), m_pConfirm->text());  // 20261031 ZJH 按口令规矩核新口令与确认，空串表示合格
    if (!strProblem.isEmpty()) {  // 20261031 ZJH 有问题：不关框
        // 20260925 ZJH 不合格：原因写在框里，清掉「再输一次」让人重输（两次不一致最常见）
        m_pHint->setText(strProblem);
        m_pConfirm->clear();      // 20261031 ZJH 清掉确认框，逼人重输一次
        m_pConfirm->setFocus();   // 20261031 ZJH 光标放回确认框
        return;                   // 20261031 ZJH 留在框里，不接受
    }
    accept();                     // 20261031 ZJH 校验通过，关框并返回接受
}

}
