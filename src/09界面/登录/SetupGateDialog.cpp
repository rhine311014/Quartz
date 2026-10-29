// 20261027 ZJH P2-h5：进调机的闸门框（见头文件）
#include "SetupGateDialog.h"
#include "Audit.h"             // 20261029 ZJH 审核 A8-7：身份段口令错记审计
#include "LoginThrottle.h"     // 20261029 ZJH 审核 A8-7：连错递增延时（与登录框共用一份）
#include "PasswordPolicy.h"    // 20261027 ZJH 弱口令判据与新口令规矩（同登录框、改口令框）
#include "PermGuard.h"
#include "ProtectionDialogs.h" // 20261027 ZJH 方案闸：按框里输的口令解锁
#include "Theme.h"             // 20261027 ZJH 坏消息红字
#include "ThemedWidgets.h"     // 20261028 ZJH P3-h：接管的说明收进 ⓘ（withInfoTip）
#include "UserStore.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTimer>              // 20261029 ZJH 审核 A8-7：倒计时
#include <QVBoxLayout>

namespace quartz::ui {

SetupGateDialog::SetupGateDialog(const SetupGatePlan& plan, SetupGateHooks hooks, SolutionGate* pGate, QWidget* pParent)
    : QDialog(pParent), m_plan(plan), m_hooks(std::move(hooks)), m_pGate(pGate) {
    setObjectName(QStringLiteral("setupGateDialog"));
    setWindowTitle(tr("进调机"));
    setModal(true);
    auto* pRoot = new QVBoxLayout(this);
    auto* pIntro = new QLabel(tr("%1要先过这几项（只列这一次真要问的）：").arg(m_plan.strWhat), this);
    pIntro->setWordWrap(true);
    pRoot->addWidget(pIntro);

    // ---- 身份 ----
    m_pBoxLogin = new QGroupBox(tr("身份：用工程师或管理员账号登录"), this);
    {
        auto* pForm = new QFormLayout(m_pBoxLogin);
        m_pUser = new QComboBox(m_pBoxLogin);
        m_pUser->setObjectName(QStringLiteral("gateUser"));
        m_pUser->setEditable(true);   // 20260915 ZJH 列出已有账户省得敲，也允许敲一个（同登录框）
        if (m_hooks.pStore) {
            for (const UserRecord& r : m_hooks.pStore->users()) m_pUser->addItem(tr("%1（%2）").arg(r.strName, roleDisplayName(r.role)), r.strName);
        }
        m_pPassword = new QLineEdit(m_pBoxLogin);
        m_pPassword->setObjectName(QStringLiteral("gatePassword"));
        m_pPassword->setEchoMode(QLineEdit::Password);
        pForm->addRow(tr("用户"), m_pUser);
        pForm->addRow(tr("口令"), m_pPassword);
    }
    m_pBoxLogin->setVisible(m_plan.bLogin);
    pRoot->addWidget(m_pBoxLogin);

    // ---- 改口令（登上来是弱口令才露）----
    m_pBoxWeak = new QGroupBox(tr("口令太弱：口令与用户名相同（出厂缺省口令，谁都猜得到）"), this);
    {
        auto* pForm = new QFormLayout(m_pBoxWeak);
        m_pNew = new QLineEdit(m_pBoxWeak);
        m_pNew->setObjectName(QStringLiteral("gateNewPassword"));
        m_pNew->setEchoMode(QLineEdit::Password);
        m_pConfirm = new QLineEdit(m_pBoxWeak);
        m_pConfirm->setObjectName(QStringLiteral("gateConfirm"));
        m_pConfirm->setEchoMode(QLineEdit::Password);
        m_pLater = new QCheckBox(tr("这次先不改（以后登录只在底栏提醒）"), m_pBoxWeak);
        m_pLater->setObjectName(QStringLiteral("gateLater"));
        pForm->addRow(tr("新口令"), m_pNew);
        pForm->addRow(tr("再输一次"), m_pConfirm);
        pForm->addRow(m_pLater);
        connect(m_pLater, &QCheckBox::toggled, this, [this](bool bOn) {
            m_pNew->setEnabled(!bOn);
            m_pConfirm->setEnabled(!bOn);
        });
    }
    m_pBoxWeak->hide();
    pRoot->addWidget(m_pBoxWeak);

    // ---- 方案口令 ----
    m_pBoxSolution = new QGroupBox(tr("方案口令：「%1」受口令保护").arg(m_plan.strSolution), this);
    {
        auto* pForm = new QFormLayout(m_pBoxSolution);
        m_pSolution = new QLineEdit(m_pBoxSolution);
        m_pSolution->setObjectName(QStringLiteral("gateSolution"));
        m_pSolution->setEchoMode(QLineEdit::Password);
        pForm->addRow(tr("方案口令"), m_pSolution);
    }
    m_pBoxSolution->setVisible(m_plan.bSolution);
    pRoot->addWidget(m_pBoxSolution);

    // ---- 接管产线 ----
    m_pBoxTakeOver = new QGroupBox(tr("接管产线"), this);
    {
        auto* pV = new QVBoxLayout(m_pBoxTakeOver);
        m_pTakeOver = new QCheckBox(tr("接管产线"), m_pBoxTakeOver);
        m_pTakeOver->setObjectName(QStringLiteral("gateTakeOver"));
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：谁在控制、接管期间怎样、何时交还——收进勾选框后面的 ⓘ（原来是勾选框上面一段常驻折行字，原字原样）
        pV->addWidget(withInfoTip(m_pTakeOver,
                                  tr("产线现在由 %1 控制：接管期间它的启停、复位命令不执行，回到生产态时自动交还。").arg(m_plan.strTakeOverFrom),
                                  m_pBoxTakeOver));
    }
    m_pBoxTakeOver->setVisible(m_plan.bTakeOver);
    pRoot->addWidget(m_pBoxTakeOver);

    m_pNote = new QLabel(this);
    m_pNote->setObjectName(QStringLiteral("gateNote"));
    m_pNote->setWordWrap(true);
    m_pNote->setTextFormat(Qt::PlainText);
    m_pNote->hide();
    pRoot->addWidget(m_pNote);
    auto* pButtons = new QDialogButtonBox(this);
    m_pBtnEnter = pButtons->addButton(tr("进入调机"), QDialogButtonBox::AcceptRole);
    m_pBtnEnter->setObjectName(QStringLiteral("gateEnter"));
    QPushButton* pCancel = pButtons->addButton(tr("取消"), QDialogButtonBox::RejectRole);
    m_pBtnEnter->setDefault(true);   // 20261027 ZJH 回车 = 进入调机
    connect(m_pBtnEnter, &QPushButton::clicked, this, &SetupGateDialog::onEnter);
    connect(pCancel, &QPushButton::clicked, this, &QDialog::reject);
    pRoot->addWidget(pButtons);
    // 20260929 ZJH 规范审查 P0-1（同登录框）：用户表读坏时谁也登不上——直接说，关掉「进入调机」
    if (m_plan.bLogin && (!m_hooks.pStore || m_hooks.pStore->users().isEmpty())) {
        setNote(tr("用户表不可用（与备份都读不出），暂时无法登录，产线照常以操作员运行。请联系管理员处理（见报警与日志）"));
        m_pBtnEnter->setEnabled(false);
        m_bNoUsers = true;   // 20261029 ZJH 审核 A8-7：倒计时刷新不放开这颗键
    }
    if (m_plan.bLogin) m_pPassword->setFocus();
    else if (m_plan.bSolution) m_pSolution->setFocus();
    // 20261029 ZJH 审核 A8-7：要问身份时才起倒计时（同登录框：定时刷键，不阻塞界面线程；换了账户当场刷）
    if (m_plan.bLogin) {   // 20261029 ZJH 要问身份才有连错延时
        m_pThrottleTimer = new QTimer(this);   // 20261029 ZJH 归本框所有，关框随之销毁
        m_pThrottleTimer->setInterval(200);    // 20261029 ZJH 200 ms 一刷
        connect(m_pThrottleTimer, &QTimer::timeout, this, &SetupGateDialog::updateThrottle);        // 20261029 ZJH 到点刷键
        connect(m_pUser, &QComboBox::currentTextChanged, this, &SetupGateDialog::updateThrottle);   // 20261029 ZJH 换了账户当场刷
        m_pThrottleTimer->start();             // 20261029 ZJH 开框就起
        updateThrottle();   // 20261029 ZJH 开框时就按选中的账户刷
    }
}

void SetupGateDialog::updateThrottle() {
    if (m_bNoUsers) return;   // 20261029 ZJH 用户表不可用：键一直灰着，不动它
    // 20261029 ZJH 身份段已过（或这次不问身份）：键归后面几段用，不受连错延时管；键上的字写回原样
    if (!m_plan.bLogin || m_bLoggedIn) {
        m_pBtnEnter->setEnabled(true);           // 20261029 ZJH 放开
        m_pBtnEnter->setText(tr("进入调机"));     // 20261029 ZJH 写回原样
        if (m_pThrottleTimer) m_pThrottleTimer->stop();   // 20261029 ZJH 不再需要刷
        return;   // 20261029 ZJH 不再按账户管
    }
    const qint64 nWaitMs = LoginThrottle::instance().remainingMs(userName(), LoginThrottle::nowMs());   // 20261029 ZJH 这个账户还要等多久
    m_pBtnEnter->setEnabled(nWaitMs <= 0);   // 20261029 ZJH 还在等：置灰
    // 20261029 ZJH 键上倒计时（向上取整到秒）；不用等就写回原样
    m_pBtnEnter->setText(nWaitMs > 0 ? tr("进入调机（%1 s）").arg((nWaitMs + 999) / 1000) : tr("进入调机"));
}

bool SetupGateDialog::takeOverAgreed() const { return m_plan.bTakeOver && m_pTakeOver->isChecked(); }

QString SetupGateDialog::solutionPassword() const { return m_bUnlocked && m_plan.bSolution ? m_pSolution->text() : QString(); }

void SetupGateDialog::done(int nResult) {
    // 20261027 ZJH 评审：改口令段露着、没改也没勾「先不改」就被取消 / 关掉（闲置降权会收掉开着的框）——底栏提醒一句，下次登录还问（同原来「口令太弱」框被关）
    if (nResult != QDialog::Accepted && !m_pBoxWeak->isHidden() && !m_bWeakDone && m_hooks.fnRemind) {
        m_hooks.fnRemind(tr("账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户里改").arg(m_strLoggedUser));
    }
    QDialog::done(nResult);
}

QString SetupGateDialog::note() const { return m_pNote->text(); }

bool SetupGateDialog::weakShown() const { return !m_pBoxWeak->isHidden(); }

void SetupGateDialog::setNote(const QString& strText) {
    m_pNote->setText(strText);
    m_pNote->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()));
    m_pNote->setVisible(!strText.isEmpty());
}

QString SetupGateDialog::userName() const {
    // 20260915 ZJH 下拉里选的项带 userData（纯用户名）；自己敲的取文本本身（同登录框）
    const int nIdx = m_pUser->currentIndex();
    if (nIdx >= 0 && m_pUser->currentText() == m_pUser->itemText(nIdx)) return m_pUser->itemData(nIdx).toString();
    return m_pUser->currentText().trimmed();
}

void SetupGateDialog::onEnter() {
    // 20261027 ZJH 从上往下核：哪一段不过就停在那一段（框不关），全过才关
    if (!stepLogin()) return;
    if (!stepWeak()) return;
    if (!stepSolution()) return;
    if (!stepTakeOver()) return;
    accept();
}

bool SetupGateDialog::stepLogin() {
    if (!m_plan.bLogin || m_bLoggedIn) return true;
    Role role = Role::Operator;
    const QString strUser = userName();
    // 20261029 ZJH 审核 A8-7：还在连错延时里——不核（回车点的是缺省键，键灰着时 Qt 不点它；这里再挡一道）
    const qint64 nWaitMs = LoginThrottle::instance().remainingMs(strUser, LoginThrottle::nowMs());   // 20261029 ZJH 还要等多久
    if (nWaitMs > 0) {   // 20261029 ZJH 还在等
        setNote(tr("口令连错太多次，%1 秒后再试").arg((nWaitMs + 999) / 1000));   // 20261029 ZJH 说清等多久
        return false;   // 20261029 ZJH 不核、不计数
    }
    if (!m_hooks.pStore || !m_hooks.pStore->verify(strUser, m_pPassword->text(), &role)) {   // 20261029 ZJH 口令不对（或没有这个账户）
        // 20261029 ZJH 审核 A8-7：失败记审计（用户名、要干什么；绝不记口令），再计一次连错（与登录框同一份计数）
        foundation::Audit::record(QStringLiteral("登录失败"), strUser, m_plan.strWhat);   // i18n: skip（审计的键与值照旧中文）
        const qint64 nDelayMs = LoginThrottle::instance().recordFailure(strUser, LoginThrottle::nowMs());   // 20261029 ZJH 此后要等多久
        // 20261029 ZJH 开始延时了就把连错几次、等几秒一起说；还没到 5 次照原来那句
        setNote(nDelayMs > 0 ? tr("用户名或口令不对；连错 %1 次，%2 秒后再试").arg(LoginThrottle::instance().failures(strUser)).arg((nDelayMs + 999) / 1000)
                             : tr("用户名或口令不对"));
        m_pPassword->selectAll();
        m_pPassword->setFocus();
        updateThrottle();   // 20261029 ZJH 当场置灰（不等下一拍定时器）
        return false;
    }
    LoginThrottle::instance().recordSuccess(strUser);   // 20261029 ZJH 审核 A8-7：口令对了，连错清零（是不是操作员账号另说）
    if (!roleHas(role, Capability::EnterSetup)) {   // 20261027 ZJH 操作员账号登上来也进不了调机：不换人，说清楚
        setNote(tr("「%1」是操作员账号，不能进调机：用工程师或管理员账号").arg(strUser));
        return false;
    }
    // 20260925 ZJH B6：口令与用户名一样（只算高于操作员的账户）、又没点过「稍后」→ 同一个框里接着问改不改；点过「稍后」的只在底栏提醒（同原来）
    const bool bWeakLike = isDefaultLikePassword(strUser, m_pPassword->text());
    const bool bLater = m_hooks.fnWeakLater && m_hooks.fnWeakLater(strUser);
    if (bWeakLike && bLater && m_hooks.fnRemind) m_hooks.fnRemind(tr("账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户里改").arg(strUser));
    const bool bWeak = bWeakLike && !bLater;
    // 20261027 ZJH 评审：这里只核不换人——登录由宿主在框关了之后做（取消 = 什么都没发生；不在框的事件循环里换人、重排界面）
    m_bLoggedIn = true;
    m_loginRole = role;
    m_strLoggedUser = strUser;
    m_pBoxLogin->setEnabled(false);
    m_pBoxLogin->setTitle(tr("身份：%1（进入调机时登录）").arg(strUser));
    if (bWeak) {
        m_pBoxWeak->show();
        adjustSize();   // 20261027 ZJH 评审：多露了一段，框跟着长
        m_pNew->setFocus();
        setNote(tr("口令与用户名一样：在下面改一个新口令，或勾「这次先不改」，再点「进入调机」"));
        return false;   // 20261027 ZJH 停在改口令段（登录已经做了）
    }
    m_bWeakDone = true;
    setNote(QString());
    return true;
}

bool SetupGateDialog::stepWeak() {
    if (m_pBoxWeak->isHidden() || m_bWeakDone) return true;
    if (m_pLater->isChecked()) {
        if (m_hooks.fnMarkWeakLater) m_hooks.fnMarkWeakLater(m_strLoggedUser);   // 20260925 ZJH 本人选了「稍后」才记
        if (m_hooks.fnRemind) m_hooks.fnRemind(tr("账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户里改").arg(m_strLoggedUser));
    } else {
        const QString strProblem = newPasswordProblem(m_strLoggedUser, m_pNew->text(), m_pConfirm->text());
        if (!strProblem.isEmpty()) {
            setNote(strProblem);
            return false;
        }
        QString strErr;
        if (!m_hooks.fnChangePassword || !m_hooks.fnChangePassword(m_strLoggedUser, m_pNew->text(), &strErr)) {
            setNote(tr("口令没有存下来：%1").arg(strErr.isEmpty() ? tr("没接上用户表") : strErr));
            return false;
        }
        if (m_hooks.fnRemind) m_hooks.fnRemind(tr("口令已修改"));   // 20261027 ZJH 评审：同原来改成之后底栏那句
    }
    m_bWeakDone = true;
    m_pBoxWeak->setEnabled(false);
    setNote(QString());
    return true;
}

bool SetupGateDialog::stepSolution() {
    // 20261027 ZJH 要不要问由宿主定（登录会清掉解过的锁：要登录、方案又受保护时宿主照样让这一段露着）；这里只核，解锁由宿主登录之后做
    if (!m_plan.bSolution || m_bUnlocked || !m_pGate) {
        m_bUnlocked = true;
        return true;
    }
    if (!m_pGate->verifyOnly(m_pSolution->text(), m_plan.strWhat)) {   // 20261027 ZJH 错了记「方案保护：口令错误」（同原来）
        setNote(m_pGate->lastError());
        m_pSolution->selectAll();
        m_pSolution->setFocus();
        return false;
    }
    m_bUnlocked = true;
    m_pBoxSolution->setEnabled(false);
    setNote(QString());
    return true;
}

bool SetupGateDialog::stepTakeOver() {
    if (!m_plan.bTakeOver || m_pTakeOver->isChecked()) return true;
    setNote(tr("产线受 %1 控制：勾上「接管产线」才能进调机").arg(m_plan.strTakeOverFrom));
    return false;
}

}
