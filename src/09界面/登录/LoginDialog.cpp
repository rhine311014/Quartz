// 20260915 ZJH M8-T1：登录框（见 LoginDialog.h 头注）
#include "LoginDialog.h"
#include "Audit.h"            // 20261029 ZJH 审核 A8-7：登录失败记审计
#include "LoginThrottle.h"    // 20261029 ZJH 审核 A8-7：连错递增延时（与进调机框共用一份）
#include "PasswordPolicy.h"   // 20260925 ZJH B6：弱口令判据
#include "PermGuard.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>             // 20261029 ZJH 审核 A8-7：倒计时
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：摆原因说明、账户与口令表单、提示与按钮，并起连错倒计时
LoginDialog::LoginDialog(const UserStore& store, const QString& strReason, QWidget* pParent)
    : QDialog(pParent), m_store(store) {
    setWindowTitle(tr("登录"));  // 20261031 ZJH 窗口标题：登录
    setModal(true);            // 20261031 ZJH 模态：登录或取消前不许操作别的窗口
    auto* pRoot = new QVBoxLayout(this);  // 20261031 ZJH 竖排根布局
    if (!strReason.isEmpty()) {           // 20261031 ZJH 调用方给了原因（例如提权要求）才摆这一行
        auto* pReason = new QLabel(strReason, this);  // 20261031 ZJH 原因说明标签
        pReason->setWordWrap(true);                   // 20261031 ZJH 原因可能较长，允许折行显示
        pRoot->addWidget(pReason);                    // 20261031 ZJH 原因放在最上面
    }
    auto* pForm = new QFormLayout;                    // 20261031 ZJH 表单布局：用户一行、口令一行
    m_pUser = new QComboBox(this);                    // 20261031 ZJH 账户下拉框
    m_pUser->setEditable(true);   // 列出已有账户省得敲，也允许敲一个（万一名单很长）
    for (const UserRecord& r : store.users()) m_pUser->addItem(tr("%1（%2）").arg(r.strName, roleDisplayName(r.role)), r.strName);   // 20260930 ZJH P6f：上屏名，数据是用户名
    m_pPassword = new QLineEdit(this);                // 20261031 ZJH 口令输入框
    m_pPassword->setEchoMode(QLineEdit::Password);    // 20261031 ZJH 掩码显示，旁人看不到口令
    pForm->addRow(tr("用户"), m_pUser);                 // 20261031 ZJH 表单第一行：用户
    pForm->addRow(tr("口令"), m_pPassword);             // 20261031 ZJH 表单第二行：口令
    pRoot->addLayout(pForm);  // 20261031 ZJH 表单放进根布局
    m_pHint = new QLabel(this);                       // 20261031 ZJH 提示标签，初始为空，核不过时写原因
    m_pHint->setWordWrap(true);                       // 20261031 ZJH 原因可能较长，允许折行显示
    pRoot->addWidget(m_pHint);                        // 20261031 ZJH 提示放在表单下方
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);  // 20261031 ZJH 确定加取消两颗标准按钮
    m_pBtnLogin = pButtons->button(QDialogButtonBox::Ok);   // 20261029 ZJH 审核 A8-7：留着，连错延时期间置灰倒计时
    m_pBtnLogin->setText(tr("登录"));   // 20261029 ZJH 平时的键上字（倒计时结束写回它）
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));  // 20261031 ZJH 取消按钮显式写中文文字
    connect(pButtons, &QDialogButtonBox::accepted, this, &LoginDialog::onTry);  // 20261031 ZJH 点「登录」走 onTry 核口令
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);     // 20261031 ZJH 点「取消」直接关框，不登录
    connect(m_pPassword, &QLineEdit::returnPressed, this, &LoginDialog::onTry);  // 20261031 ZJH 口令框里按回车同样核口令
    pRoot->addWidget(pButtons);  // 20261031 ZJH 按钮排在最下面
    m_pPassword->setFocus();     // 20261031 ZJH 打开时光标落在口令框，账户缺省是下拉第一项
    // 20260929 ZJH 规范审查 P0-1：用户表与备份都读坏时表是空的（UserStore::bootstrap 不再自动建 admin/admin），谁也登不上。
    // 直接说明原因并关掉「登录」键，免得现场以为是口令记错了一遍遍试；恢复步骤只写在 README 与日志里，不在登录框里公开
    if (store.users().isEmpty()) {  // 20261031 ZJH 用户表为空：谁都登不上
        m_pHint->setText(tr("用户表不可用（与备份都读不出），暂时无法登录，产线照常以操作员运行。请联系管理员处理（见报警与日志）"));  // 20261031 ZJH 直接写明原因，免得现场反复试口令
        m_pBtnLogin->setEnabled(false);  // 20261031 ZJH 「登录」键置灰
        m_bNoUsers = true;   // 20261029 ZJH 审核 A8-7：倒计时刷新不放开这颗键
    }
    // 20261029 ZJH 审核 A8-7：连错延时的倒计时——定时刷键（不阻塞界面线程，人照样能换账户、能取消）；换了账户当场刷
    m_pThrottleTimer = new QTimer(this);   // 20261029 ZJH 归本框所有，关框随之销毁
    m_pThrottleTimer->setInterval(200);    // 20261029 ZJH 200 ms 一刷，秒数跳得及时
    connect(m_pThrottleTimer, &QTimer::timeout, this, &LoginDialog::updateThrottle);        // 20261029 ZJH 到点刷键
    connect(m_pUser, &QComboBox::currentTextChanged, this, &LoginDialog::updateThrottle);   // 20261029 ZJH 换了账户当场刷（各账户各记各的）
    m_pThrottleTimer->start();             // 20261029 ZJH 开框就起
    updateThrottle();   // 20261029 ZJH 开框时就按选中的账户刷（关框重开不清零：上次连错还在等的照样灰着）
}

// 20261031 ZJH 刷「登录」键：当前账户还在连错延时里就置灰并在键上倒计时
void LoginDialog::updateThrottle() {
    if (m_bNoUsers) return;   // 20261029 ZJH 用户表不可用：键一直灰着，不动它
    const qint64 nWaitMs = LoginThrottle::instance().remainingMs(userName(), LoginThrottle::nowMs());   // 20261029 ZJH 这个账户还要等多久
    m_pBtnLogin->setEnabled(nWaitMs <= 0);   // 20261029 ZJH 还在等：置灰
    // 20261029 ZJH 键上倒计时（向上取整到秒）；不用等就写回「登录」
    m_pBtnLogin->setText(nWaitMs > 0 ? tr("登录（%1 s）").arg((nWaitMs + 999) / 1000) : tr("登录"));
}

// 20261031 ZJH 取当前账户的纯用户名
QString LoginDialog::userName() const {
    // 20260915 ZJH 下拉里选的项带 userData（纯用户名）；用户自己敲的没有 userData，取文本本身
    const int nIdx = m_pUser->currentIndex();
    if (nIdx >= 0 && m_pUser->currentText() == m_pUser->itemText(nIdx)) return m_pUser->itemData(nIdx).toString();  // 20261031 ZJH 选中的是下拉项本身：返回它挂的用户名数据
    return m_pUser->currentText().trimmed();  // 20261031 ZJH 手敲的：取文本并去掉首尾空白
}

// 20261031 ZJH 核口令：延时中不核，不对就记审计并计连错，对了就记角色并关框
void LoginDialog::onTry() {
    const QString strUser = userName();   // 20261029 ZJH 审核 A8-7：这次试的账户
    // 20261029 ZJH 审核 A8-7：还在连错延时里——不核（回车也走这里，键灰着挡不住回车）
    const qint64 nWaitMs = LoginThrottle::instance().remainingMs(strUser, LoginThrottle::nowMs());   // 20261029 ZJH 还要等多久
    if (nWaitMs > 0) {   // 20261029 ZJH 还在等
        m_pHint->setText(tr("口令连错太多次，%1 秒后再试").arg((nWaitMs + 999) / 1000));   // 20261029 ZJH 说清等多久
        return;   // 20261029 ZJH 不核、不计数
    }
    Role role = Role::Operator;  // 20261031 ZJH 验证成功时由 verify 回填的角色，缺省操作员
    if (!m_store.verify(strUser, m_pPassword->text(), &role)) {   // 20261029 ZJH 口令不对（或没有这个账户）
        // 20261029 ZJH 审核 A8-7：失败记审计（用户名、在哪个框；绝不记口令），再计一次连错
        foundation::Audit::record(QStringLiteral("登录失败"), strUser, QStringLiteral("登录框"));   // i18n: skip（审计的键与值照旧中文）
        const qint64 nDelayMs = LoginThrottle::instance().recordFailure(strUser, LoginThrottle::nowMs());   // 20261029 ZJH 此后要等多久
        // 20261029 ZJH 开始延时了就把连错几次、等几秒一起说；还没到 5 次照原来那句
        m_pHint->setText(nDelayMs > 0 ? tr("用户名或口令不对；连错 %1 次，%2 秒后再试").arg(LoginThrottle::instance().failures(strUser)).arg((nDelayMs + 999) / 1000)
                                      : tr("用户名或口令不对"));
        m_pPassword->selectAll();  // 20261031 ZJH 选中整段口令，直接重敲即可覆盖
        m_pPassword->setFocus();   // 20261031 ZJH 光标放回口令框
        updateThrottle();   // 20261029 ZJH 当场置灰（不等下一拍定时器）
        return;             // 20261031 ZJH 留在框里重试
    }
    LoginThrottle::instance().recordSuccess(strUser);   // 20261029 ZJH 审核 A8-7：口令对了，连错清零
    m_role = role;          // 20261031 ZJH 记下登上来的角色，供 login 交给权限守卫
    // 20260925 ZJH B6：只有高于操作员的账户才算（见头文件 login 的注释）
    m_bWeak = role != Role::Operator && isDefaultLikePassword(userName(), m_pPassword->text());
    accept();               // 20261031 ZJH 关框并返回接受
}

// 20261031 ZJH 一步登录：弹框、验证、通过后交给权限守卫，返回是否登录成功
bool LoginDialog::login(QWidget* pParent, const UserStore& store, const QString& strReason, bool* pWeak) {
    if (pWeak) *pWeak = false;   // 20260925 ZJH B6：先写成「不弱」，取消登录那条早退也有确定值
    LoginDialog dlg(store, strReason, pParent);  // 20261031 ZJH 在栈上建登录框，父窗口为 pParent
    if (dlg.exec() != QDialog::Accepted) return false;  // 20261031 ZJH 用户取消：未登录
    PermGuard::instance().login(dlg.userName(), dlg.role());  // 20261031 ZJH 把用户名与角色登记到全局权限守卫
    if (pWeak) *pWeak = dlg.weakPassword();                   // 20261031 ZJH 调用方要的话回填弱口令判断
    return true;  // 20261031 ZJH 登录成功
}

}
