// 20261027 ZJH P2-h5：进调机的闸门框（见头文件）
#include "SetupGateDialog.h"
#include "Audit.h"             // 20261029 ZJH 审核 A8-7：身份段口令错记审计
#include "LoginThrottle.h"     // 20261029 ZJH 审核 A8-7：连错递增延时（与登录框共用一份）
#include "PasswordPolicy.h"    // 20261027 ZJH 弱口令判据与新口令规矩（同登录框、改口令框）
#include "PermGuard.h"
#include "ProtectionDialogs.h"  // 20261027 ZJH 方案闸：按框里输的口令解锁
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

// 20261031 ZJH 构造：按宿主算好的计划摆身份、改口令、方案口令、接管四段，只露这次真要问的
SetupGateDialog::SetupGateDialog(const SetupGatePlan& plan, SetupGateHooks hooks, SolutionGate* pGate, QWidget* pParent)
    : QDialog(pParent), m_plan(plan), m_hooks(std::move(hooks)), m_pGate(pGate) {
    setObjectName(QStringLiteral("setupGateDialog"));  // 20261031 ZJH 对象名，界面用例按它找框
    setWindowTitle(tr("进调机"));  // 20261031 ZJH 窗口标题：进调机
    setModal(true);             // 20261031 ZJH 模态：过闸或取消前不许操作别的窗口
    auto* pRoot = new QVBoxLayout(this);               // 20261031 ZJH 竖排根布局，各段自上而下
    auto* pIntro = new QLabel(tr("%1要先过这几项（只列这一次真要问的）：").arg(m_plan.strWhat), this);  // 20261031 ZJH 开头一句：要做什么，以及下面要过的几项
    pIntro->setWordWrap(true);  // 20261031 ZJH 句子可能较长，允许折行
    pRoot->addWidget(pIntro);   // 20261031 ZJH 开头一句放最上面

    // ---- 身份 ----
    m_pBoxLogin = new QGroupBox(tr("身份：用工程师或管理员账号登录"), this);
    {
        auto* pForm = new QFormLayout(m_pBoxLogin);  // 20261031 ZJH 身份段的表单：用户一行、口令一行
        m_pUser = new QComboBox(m_pBoxLogin);        // 20261031 ZJH 账户下拉框
        m_pUser->setObjectName(QStringLiteral("gateUser"));  // 20261031 ZJH 对象名，用例按它找
        m_pUser->setEditable(true);   // 20260915 ZJH 列出已有账户省得敲，也允许敲一个（同登录框）
        if (m_hooks.pStore) {         // 20261031 ZJH 宿主接了用户表才列账户
            for (const UserRecord& r : m_hooks.pStore->users()) m_pUser->addItem(tr("%1（%2）").arg(r.strName, roleDisplayName(r.role)), r.strName);  // 20261031 ZJH 每个账户一项：显示名带角色，数据是纯用户名
        }
        m_pPassword = new QLineEdit(m_pBoxLogin);  // 20261031 ZJH 登录口令输入框
        m_pPassword->setObjectName(QStringLiteral("gatePassword"));  // 20261031 ZJH 对象名，用例按它找
        m_pPassword->setEchoMode(QLineEdit::Password);               // 20261031 ZJH 掩码显示
        pForm->addRow(tr("用户"), m_pUser);          // 20261031 ZJH 表单第一行：用户
        pForm->addRow(tr("口令"), m_pPassword);      // 20261031 ZJH 表单第二行：口令
    }
    m_pBoxLogin->setVisible(m_plan.bLogin);        // 20261031 ZJH 计划要登录才露身份段
    pRoot->addWidget(m_pBoxLogin);                 // 20261031 ZJH 身份段放进根布局

    // ---- 改口令（登上来是弱口令才露）----
    m_pBoxWeak = new QGroupBox(tr("口令太弱：口令与用户名相同（出厂缺省口令，谁都猜得到）"), this);
    {
        auto* pForm = new QFormLayout(m_pBoxWeak);  // 20261031 ZJH 改口令段的表单
        m_pNew = new QLineEdit(m_pBoxWeak);         // 20261031 ZJH 新口令输入框
        m_pNew->setObjectName(QStringLiteral("gateNewPassword"));  // 20261031 ZJH 对象名，用例按它找
        m_pNew->setEchoMode(QLineEdit::Password);                  // 20261031 ZJH 掩码显示
        m_pConfirm = new QLineEdit(m_pBoxWeak);                    // 20261031 ZJH 新口令确认框
        m_pConfirm->setObjectName(QStringLiteral("gateConfirm"));  // 20261031 ZJH 对象名，用例按它找
        m_pConfirm->setEchoMode(QLineEdit::Password);              // 20261031 ZJH 掩码显示
        m_pLater = new QCheckBox(tr("这次先不改（以后登录只在底栏提醒）"), m_pBoxWeak);  // 20261031 ZJH 「这次先不改」勾选框
        m_pLater->setObjectName(QStringLiteral("gateLater"));           // 20261031 ZJH 对象名，用例按它找
        pForm->addRow(tr("新口令"), m_pNew);  // 20261031 ZJH 表单第一行：新口令
        pForm->addRow(tr("再输一次"), m_pConfirm);  // 20261031 ZJH 表单第二行：再输一次
        pForm->addRow(m_pLater);                // 20261031 ZJH 勾选框独占一行
        connect(m_pLater, &QCheckBox::toggled, this, [this](bool bOn) {  // 20261031 ZJH 勾了「先不改」就把两个口令框置灰，取消勾选再放开
            m_pNew->setEnabled(!bOn);           // 20261031 ZJH 新口令框随勾选置灰
            m_pConfirm->setEnabled(!bOn);       // 20261031 ZJH 确认框随勾选置灰
        });
    }
    m_pBoxWeak->hide();  // 20261031 ZJH 改口令段起初藏着，登上来是弱口令才露
    pRoot->addWidget(m_pBoxWeak);  // 20261031 ZJH 改口令段放进根布局

    // ---- 方案口令 ----
    m_pBoxSolution = new QGroupBox(tr("方案口令：「%1」受口令保护").arg(m_plan.strSolution), this);
    {
        auto* pForm = new QFormLayout(m_pBoxSolution);  // 20261031 ZJH 方案口令段的表单
        m_pSolution = new QLineEdit(m_pBoxSolution);    // 20261031 ZJH 方案口令输入框
        m_pSolution->setObjectName(QStringLiteral("gateSolution"));  // 20261031 ZJH 对象名，用例按它找
        m_pSolution->setEchoMode(QLineEdit::Password);               // 20261031 ZJH 掩码显示
        pForm->addRow(tr("方案口令"), m_pSolution);                      // 20261031 ZJH 表单只有一行：方案口令
    }
    m_pBoxSolution->setVisible(m_plan.bSolution);                    // 20261031 ZJH 计划要问方案口令才露这一段
    pRoot->addWidget(m_pBoxSolution);  // 20261031 ZJH 方案口令段放进根布局

    // ---- 接管产线 ----
    m_pBoxTakeOver = new QGroupBox(tr("接管产线"), this);
    {
        auto* pV = new QVBoxLayout(m_pBoxTakeOver);  // 20261031 ZJH 接管段竖排布局
        m_pTakeOver = new QCheckBox(tr("接管产线"), m_pBoxTakeOver);  // 20261031 ZJH 「接管产线」勾选框
        m_pTakeOver->setObjectName(QStringLiteral("gateTakeOver"));  // 20261031 ZJH 对象名，用例按它找
        // 20261028 ZJH P3-h（设计 §8，审核 V13）：谁在控制、接管期间怎样、何时交还——收进勾选框后面的 ⓘ（原来是勾选框上面一段常驻折行字，原字原样）
        pV->addWidget(withInfoTip(m_pTakeOver,
                                  tr("产线现在由 %1 控制：接管期间它的启停、复位命令不执行，回到生产态时自动交还。").arg(m_plan.strTakeOverFrom),
                                  m_pBoxTakeOver));
    }
    m_pBoxTakeOver->setVisible(m_plan.bTakeOver);  // 20261031 ZJH 计划要接管才露这一段
    pRoot->addWidget(m_pBoxTakeOver);              // 20261031 ZJH 接管段放进根布局

    m_pNote = new QLabel(this);                    // 20261031 ZJH 底部的原因提示，哪一段没过就写在这里
    m_pNote->setObjectName(QStringLiteral("gateNote"));  // 20261031 ZJH 对象名，用例按它读提示
    m_pNote->setWordWrap(true);                    // 20261031 ZJH 原因可能较长，允许折行
    m_pNote->setTextFormat(Qt::PlainText);         // 20261031 ZJH 按纯文本显示，用户名等不当富文本解释
    m_pNote->hide();  // 20261031 ZJH 起初没有原因，先藏着
    pRoot->addWidget(m_pNote);                     // 20261031 ZJH 原因提示放在各段下面
    auto* pButtons = new QDialogButtonBox(this);   // 20261031 ZJH 按钮盒，自己加两颗按钮
    m_pBtnEnter = pButtons->addButton(tr("进入调机"), QDialogButtonBox::AcceptRole);  // 20261031 ZJH 「进入调机」按钮，承担接受角色
    m_pBtnEnter->setObjectName(QStringLiteral("gateEnter"));                      // 20261031 ZJH 对象名，用例按它点
    QPushButton* pCancel = pButtons->addButton(tr("取消"), QDialogButtonBox::RejectRole);  // 20261031 ZJH 「取消」按钮
    m_pBtnEnter->setDefault(true);   // 20261027 ZJH 回车 = 进入调机
    connect(m_pBtnEnter, &QPushButton::clicked, this, &SetupGateDialog::onEnter);        // 20261031 ZJH 点「进入调机」逐段核，不直接关框
    connect(pCancel, &QPushButton::clicked, this, &QDialog::reject);                     // 20261031 ZJH 点「取消」直接关框，什么都不做
    pRoot->addWidget(pButtons);      // 20261031 ZJH 按钮排在最下面
    // 20260929 ZJH 规范审查 P0-1（同登录框）：用户表读坏时谁也登不上——直接说，关掉「进入调机」
    if (m_plan.bLogin && (!m_hooks.pStore || m_hooks.pStore->users().isEmpty())) {       // 20261031 ZJH 要登录但没有用户表或表为空
        setNote(tr("用户表不可用（与备份都读不出），暂时无法登录，产线照常以操作员运行。请联系管理员处理（见报警与日志）"));               // 20261031 ZJH 直接说明原因
        m_pBtnEnter->setEnabled(false);  // 20261031 ZJH 「进入调机」置灰
        m_bNoUsers = true;   // 20261029 ZJH 审核 A8-7：倒计时刷新不放开这颗键
    }
    if (m_plan.bLogin) m_pPassword->setFocus();  // 20261031 ZJH 要登录：光标落在登录口令框
    else if (m_plan.bSolution) m_pSolution->setFocus();  // 20261031 ZJH 不登录但要方案口令：光标落在方案口令框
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

// 20261031 ZJH 刷「进入调机」键：身份段还没过时按当前账户的连错延时置灰并倒计时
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

// 20261031 ZJH 宿主要接管且人勾了「接管产线」才算同意
bool SetupGateDialog::takeOverAgreed() const { return m_plan.bTakeOver && m_pTakeOver->isChecked(); }

// 20261031 ZJH 方案口令核过才交回框里的方案口令，供宿主解锁，否则交空串
QString SetupGateDialog::solutionPassword() const { return m_bUnlocked && m_plan.bSolution ? m_pSolution->text() : QString(); }

// 20261031 ZJH 关框统一出口：弱口令既没改也没选先不改就被关掉时，底栏提醒一句
void SetupGateDialog::done(int nResult) {
    // 20261027 ZJH 评审：改口令段露着、没改也没勾「先不改」就被取消 / 关掉（闲置降权会收掉开着的框）——底栏提醒一句，下次登录还问（同原来「口令太弱」框被关）
    if (nResult != QDialog::Accepted && !m_pBoxWeak->isHidden() && !m_bWeakDone && m_hooks.fnRemind) {
        m_hooks.fnRemind(tr("账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户里改").arg(m_strLoggedUser));  // 20261031 ZJH 交给宿主在底栏提醒
    }
    QDialog::done(nResult);  // 20261031 ZJH 照常走基类关框
}

// 20261031 ZJH 当前提示文字，供用例读
QString SetupGateDialog::note() const { return m_pNote->text(); }

// 20261031 ZJH 改口令段是否露着，供用例读
bool SetupGateDialog::weakShown() const { return !m_pBoxWeak->isHidden(); }

// 20261031 ZJH 写底部提示：红字显示，空串就藏起
void SetupGateDialog::setNote(const QString& strText) {
    m_pNote->setText(strText);  // 20261031 ZJH 写入原因文字
    m_pNote->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()));  // 20261031 ZJH 按当前主题的坏消息字色上色
    m_pNote->setVisible(!strText.isEmpty());  // 20261031 ZJH 有字才显示
}

// 20261031 ZJH 取当前账户的纯用户名
QString SetupGateDialog::userName() const {
    // 20260915 ZJH 下拉里选的项带 userData（纯用户名）；自己敲的取文本本身（同登录框）
    const int nIdx = m_pUser->currentIndex();
    if (nIdx >= 0 && m_pUser->currentText() == m_pUser->itemText(nIdx)) return m_pUser->itemData(nIdx).toString();  // 20261031 ZJH 选中的是下拉项本身：返回它挂的用户名数据
    return m_pUser->currentText().trimmed();  // 20261031 ZJH 手敲的：取文本并去掉首尾空白
}

// 20261031 ZJH 点「进入调机」：从上往下逐段核，全过才关框
void SetupGateDialog::onEnter() {
    // 20261027 ZJH 从上往下核：哪一段不过就停在那一段（框不关），全过才关
    if (!stepLogin()) return;
    if (!stepWeak()) return;  // 20261031 ZJH 弱口令段没过：停在这里
    if (!stepSolution()) return;  // 20261031 ZJH 方案口令段没过：停在这里
    if (!stepTakeOver()) return;  // 20261031 ZJH 接管段没过：停在这里
    accept();                     // 20261031 ZJH 各段都过了，关框并返回接受
}

// 20261031 ZJH 身份段：核口令与角色，只核不换人，登上来是弱口令就露改口令段
bool SetupGateDialog::stepLogin() {
    if (!m_plan.bLogin || m_bLoggedIn) return true;  // 20261031 ZJH 不问身份或已核过：这一段算过
    Role role = Role::Operator;                      // 20261031 ZJH 验证成功时由 verify 回填的角色，缺省操作员
    const QString strUser = userName();              // 20261031 ZJH 这次试的账户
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
        m_pPassword->selectAll();  // 20261031 ZJH 选中整段口令，直接重敲即可覆盖
        m_pPassword->setFocus();   // 20261031 ZJH 光标放回口令框
        updateThrottle();   // 20261029 ZJH 当场置灰（不等下一拍定时器）
        return false;       // 20261031 ZJH 停在身份段
    }
    LoginThrottle::instance().recordSuccess(strUser);   // 20261029 ZJH 审核 A8-7：口令对了，连错清零（是不是操作员账号另说）
    if (!roleHas(role, Capability::EnterSetup)) {   // 20261027 ZJH 操作员账号登上来也进不了调机：不换人，说清楚
        setNote(tr("「%1」是操作员账号，不能进调机：用工程师或管理员账号").arg(strUser));  // 20261031 ZJH 说明操作员账号不能进调机
        return false;  // 20261031 ZJH 停在身份段
    }
    // 20260925 ZJH B6：口令与用户名一样（只算高于操作员的账户）、又没点过「稍后」→ 同一个框里接着问改不改；点过「稍后」的只在底栏提醒（同原来）
    const bool bWeakLike = isDefaultLikePassword(strUser, m_pPassword->text());  // 20261031 ZJH 口令是否与用户名一样（出厂缺省式弱口令）
    const bool bLater = m_hooks.fnWeakLater && m_hooks.fnWeakLater(strUser);     // 20261031 ZJH 这个账户以前是否点过「稍后再改」
    if (bWeakLike && bLater && m_hooks.fnRemind) m_hooks.fnRemind(tr("账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户里改").arg(strUser));  // 20261031 ZJH 弱口令但点过稍后：只在底栏提醒
    const bool bWeak = bWeakLike && !bLater;  // 20261031 ZJH 弱口令且没点过稍后：要在框里接着问
    // 20261027 ZJH 评审：这里只核不换人——登录由宿主在框关了之后做（取消 = 什么都没发生；不在框的事件循环里换人、重排界面）
    m_bLoggedIn = true;
    m_loginRole = role;                       // 20261031 ZJH 记下核出来的角色，宿主关框后登录用
    m_strLoggedUser = strUser;                // 20261031 ZJH 记下核过的用户名
    m_pBoxLogin->setEnabled(false);           // 20261031 ZJH 身份段锁住不许再改
    m_pBoxLogin->setTitle(tr("身份：%1（进入调机时登录）").arg(strUser));  // 20261031 ZJH 段标题改成已核过的身份
    if (bWeak) {        // 20261031 ZJH 要问改口令
        m_pBoxWeak->show();                   // 20261031 ZJH 露出改口令段
        adjustSize();   // 20261027 ZJH 评审：多露了一段，框跟着长
        m_pNew->setFocus();                   // 20261031 ZJH 光标落到新口令框
        setNote(tr("口令与用户名一样：在下面改一个新口令，或勾「这次先不改」，再点「进入调机」"));  // 20261031 ZJH 提示下一步怎么做
        return false;   // 20261027 ZJH 停在改口令段（登录已经做了）
    }
    m_bWeakDone = true;  // 20261031 ZJH 不用改口令：弱口令段算过
    setNote(QString());  // 20261031 ZJH 清掉提示
    return true;         // 20261031 ZJH 身份段过了
}

// 20261031 ZJH 改口令段：勾了先不改就记下并提醒，否则核新口令并经宿主存进用户表
bool SetupGateDialog::stepWeak() {
    if (m_pBoxWeak->isHidden() || m_bWeakDone) return true;                      // 20261031 ZJH 没露或已办完：这一段算过
    if (m_pLater->isChecked()) {  // 20261031 ZJH 人选了这次先不改
        if (m_hooks.fnMarkWeakLater) m_hooks.fnMarkWeakLater(m_strLoggedUser);   // 20260925 ZJH 本人选了「稍后」才记
        if (m_hooks.fnRemind) m_hooks.fnRemind(tr("账户「%1」的口令还是与用户名相同，谁都猜得到——系统设置 › 用户里改").arg(m_strLoggedUser));  // 20261031 ZJH 底栏提醒口令仍弱
    } else {                      // 20261031 ZJH 要改口令
        const QString strProblem = newPasswordProblem(m_strLoggedUser, m_pNew->text(), m_pConfirm->text());       // 20261031 ZJH 按口令规矩核新口令与确认，空串表示合格
        if (!strProblem.isEmpty()) {  // 20261031 ZJH 不合格
            setNote(strProblem);      // 20261031 ZJH 写原因
            return false;             // 20261031 ZJH 停在改口令段
        }
        QString strErr;               // 20261031 ZJH 存口令失败的原因
        if (!m_hooks.fnChangePassword || !m_hooks.fnChangePassword(m_strLoggedUser, m_pNew->text(), &strErr)) {  // 20261031 ZJH 没接存口令回调或存不上
            setNote(tr("口令没有存下来：%1").arg(strErr.isEmpty() ? tr("没接上用户表") : strErr));  // 20261031 ZJH 写原因，没原因时说没接上用户表
            return false;             // 20261031 ZJH 停在改口令段
        }
        if (m_hooks.fnRemind) m_hooks.fnRemind(tr("口令已修改"));   // 20261027 ZJH 评审：同原来改成之后底栏那句
    }
    m_bWeakDone = true;  // 20261031 ZJH 改口令段办完
    m_pBoxWeak->setEnabled(false);  // 20261031 ZJH 改口令段锁住
    setNote(QString());             // 20261031 ZJH 清掉提示
    return true;                    // 20261031 ZJH 改口令段过了
}

// 20261031 ZJH 方案口令段：只核不解锁，解锁由宿主登录之后做
bool SetupGateDialog::stepSolution() {
    // 20261027 ZJH 要不要问由宿主定（登录会清掉解过的锁：要登录、方案又受保护时宿主照样让这一段露着）；这里只核，解锁由宿主登录之后做
    if (!m_plan.bSolution || m_bUnlocked || !m_pGate) {
        m_bUnlocked = true;  // 20261031 ZJH 不用问：按已解处理
        return true;         // 20261031 ZJH 方案口令段算过
    }
    if (!m_pGate->verifyOnly(m_pSolution->text(), m_plan.strWhat)) {   // 20261027 ZJH 错了记「方案保护：口令错误」（同原来）
        setNote(m_pGate->lastError());  // 20261031 ZJH 写核不过的原因
        m_pSolution->selectAll();       // 20261031 ZJH 选中整段口令，直接重敲即可覆盖
        m_pSolution->setFocus();        // 20261031 ZJH 光标放回方案口令框
        return false;                   // 20261031 ZJH 停在方案口令段
    }
    m_bUnlocked = true;                 // 20261031 ZJH 记下已核过
    m_pBoxSolution->setEnabled(false);  // 20261031 ZJH 方案口令段锁住
    setNote(QString());                 // 20261031 ZJH 清掉提示
    return true;                        // 20261031 ZJH 方案口令段过了
}

// 20261031 ZJH 接管段：要接管就必须勾上「接管产线」
bool SetupGateDialog::stepTakeOver() {
    if (!m_plan.bTakeOver || m_pTakeOver->isChecked()) return true;  // 20261031 ZJH 不用接管或已勾上：这一段算过
    setNote(tr("产线受 %1 控制：勾上「接管产线」才能进调机").arg(m_plan.strTakeOverFrom));  // 20261031 ZJH 说清产线受谁控制、要勾什么
    return false;  // 20261031 ZJH 停在接管段
}

}
