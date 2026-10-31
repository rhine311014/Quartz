#pragma once
// 20261027 ZJH P2-h5（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：进调机的闸门框——一个框问完。
// 原来从生产态进调机最多连着弹五个框：登录 → 口令太弱 → 改口令 → 方案口令 → 接管产线。现在只弹这一个，按此刻真要问的露几段：
//   · 身份：此刻的人没有「进入调机」能力才露（用户 + 口令）；登上的是口令与用户名一样的工程师 / 管理员 → 同一个框里接着露「改口令」段
//     （新口令两次，或勾「这次先不改」——以后登录只在底栏提醒，同原来「稍后」）；
//   · 方案口令：方案受保护、本会话没解过才露（**登录之后**才解：换人会把解过的锁清掉）；
//   · 接管产线：受 PLC 控制、没接管才露（勾上才放行；接管本身由宿主在框关了之后做）。
// 点「进入调机」从上往下核，哪一段不过就在框里说、停在那一段；全过才关框。
// 20261027 ZJH 评审：框里**只核不换人**——口令对不对、方案口令对不对都在框里核（错了当场说、方案口令错照旧记审计），改口令在框里做（写用户表）；
// 登录、解锁、接管、切态由宿主在框关了之后依次做（取消 = 什么都没发生；不在框的事件循环里换人、重排界面）。
// 本类只认用户表（只读）、方案闸与注入的几个函数
#include "Capability.h"

#include <QDialog>
#include <QString>
#include <functional>

class QCheckBox;  // 20261031 ZJH 前置声明：勾选框
class QComboBox;  // 20261031 ZJH 前置声明：下拉框
class QGroupBox;  // 20261031 ZJH 前置声明：分组框
class QLabel;     // 20261031 ZJH 前置声明：标签
class QLineEdit;  // 20261031 ZJH 前置声明：单行输入框
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QTimer;   // 20261029 ZJH 审核 A8-7：连错延时的倒计时

namespace quartz::ui {

class SolutionGate;  // 20261031 ZJH 前置声明：方案口令闸，核方案口令用
class UserStore;     // 20261031 ZJH 前置声明：用户表，只读

// 20261027 ZJH 宿主注入的做事函数（组合根认识用户表的文件与设置）
struct SetupGateHooks {
    const UserStore* pStore = nullptr;                                                                     // 用户表（核口令、列账户）
    std::function<bool(const QString& strUser)> fnWeakLater;                                               // 这个账户点过「稍后」（只在底栏提醒）
    std::function<void(const QString& strUser)> fnMarkWeakLater;                                           // 记下「稍后」
    std::function<bool(const QString& strUser, const QString& strNewPassword, QString* pErr)> fnChangePassword;   // 改口令：写用户表、存盘、审计
    std::function<void(const QString& strText)> fnRemind;                                                  // 底栏提醒一句（勾了「先不改」时）
};

// 20261027 ZJH 这一次要问哪几段（宿主按此刻的情形现算）
struct SetupGatePlan {
    QString strWhat;              // 要干什么（进调机态 / 打开模板设置 / 做精度体检 …）——进标题与提示
    bool    bLogin = false;       // 此刻的人没有「进入调机」能力
    bool    bSolution = false;    // 方案受保护、本会话没解过（登录之后还会再核一次：登录会清锁）
    QString strSolution;          // 方案名
    bool    bTakeOver = false;    // 产线受 PLC 控制、没接管
    QString strTakeOverFrom;      // 控制方（「PLC 产线控制块」等）
    bool needed() const { return bLogin || bSolution || bTakeOver; }  // 20261031 ZJH 三段里有一段要问，才需要弹这个框
};

// 20261031 ZJH 进调机的闸门框：按计划露身份、改口令、方案口令、接管四段，点「进入调机」逐段核，全过才关框
class SetupGateDialog : public QDialog {
    Q_OBJECT
public:
    SetupGateDialog(const SetupGatePlan& plan, SetupGateHooks hooks, SolutionGate* pGate, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：plan 定露哪几段，hooks 是宿主给的做事函数，pGate 核方案口令

    bool takeOverAgreed() const;   // 20261027 ZJH 关框时接管那一段勾没勾（没露 = 假）
    QString loginUser() const { return m_strLoggedUser; }   // 20261027 ZJH 身份段核过的账户（没露 = 空）——宿主据此登录
    Role    loginRole() const { return m_loginRole; }       // 20261031 ZJH 身份段核过的账户的角色（没露时为操作员）
    QString solutionPassword() const;   // 20261027 ZJH 方案口令段核过的口令（没露 = 空）——宿主登录之后据此解锁
    QString note() const;          // 20261027 ZJH 框里那一行结果（用例看）

    // 20261027 ZJH 用例找部件
    QComboBox*   userBox() const { return m_pUser; }
    QLineEdit*   passwordEdit() const { return m_pPassword; }  // 20261031 ZJH 口令输入框
    QLineEdit*   newPasswordEdit() const { return m_pNew; }    // 20261031 ZJH 改口令段的新口令
    QLineEdit*   confirmEdit() const { return m_pConfirm; }    // 20261031 ZJH 改口令段的确认口令
    QCheckBox*   laterBox() const { return m_pLater; }         // 20261031 ZJH 「这次先不改」勾选框
    QLineEdit*   solutionEdit() const { return m_pSolution; }  // 20261031 ZJH 方案口令输入框
    QCheckBox*   takeOverBox() const { return m_pTakeOver; }   // 20261031 ZJH 接管产线勾选框
    QPushButton* enterButton() const { return m_pBtnEnter; }   // 20261031 ZJH 「进入调机」按钮
    bool weakShown() const;  // 20261031 ZJH 改口令段此刻露没露着

private:
    void onEnter();        // 20261031 ZJH 点「进入调机」：从上往下逐段核，哪段不过就停在那段
    bool stepLogin();      // 20261027 ZJH 身份段：核口令、能力（不换人）；弱口令 → 露改口令段、停下
    bool stepWeak();       // 20261027 ZJH 改口令段：先不改 = 记「稍后」；改 = 按规矩核两次、写用户表
    bool stepSolution();   // 20261027 ZJH 方案口令段：只核（错了记「口令错误」；解锁由宿主登录之后做）
    bool stepTakeOver();   // 20261027 ZJH 接管段：要勾上
    void setNote(const QString& strText);  // 20261031 ZJH 写底部提示，空串就藏起
    QString userName() const;              // 20261031 ZJH 当前账户的纯用户名（选的项取挂的数据，手敲的取文本）
    // 20261029 ZJH 审核 A8-7：身份段还没过时，按当前选的账户刷「进入调机」键——还在连错延时里就置灰、键上倒计时（同登录框，共用 LoginThrottle）
    void updateThrottle();
    void done(int nResult) override;   // 20261027 ZJH 评审：改口令段露着就被取消 / 关掉——底栏照旧提醒一句（同原来「口令太弱」框被关）

    SetupGatePlan  m_plan;             // 20261031 ZJH 这一次要问哪几段
    SetupGateHooks m_hooks;            // 20261031 ZJH 宿主注入的做事函数
    SolutionGate*  m_pGate = nullptr;     // 20261031 ZJH 方案口令闸，核方案口令
    bool           m_bLoggedIn = false;   // 20261027 ZJH 身份段已过（核过了，不再核）
    Role           m_loginRole = Role::Operator;   // 20261027 ZJH 核过的账户的角色
    bool           m_bWeakDone = false;   // 20261027 ZJH 改口令段已过
    bool           m_bUnlocked = false;   // 20261027 ZJH 方案口令段已过（核对了）
    QString        m_strLoggedUser;       // 20261027 ZJH 核过的是谁（改口令段与宿主登录用）
    QGroupBox*     m_pBoxLogin = nullptr;  // 20261031 ZJH 身份段分组框
    QComboBox*     m_pUser = nullptr;      // 20261031 ZJH 用户下拉框（可手敲）
    QLineEdit*     m_pPassword = nullptr;  // 20261031 ZJH 口令输入框
    QGroupBox*     m_pBoxWeak = nullptr;   // 20261031 ZJH 改口令段分组框
    QLineEdit*     m_pNew = nullptr;       // 20261031 ZJH 新口令输入框
    QLineEdit*     m_pConfirm = nullptr;   // 20261031 ZJH 确认口令输入框
    QCheckBox*     m_pLater = nullptr;     // 20261031 ZJH 「这次先不改」勾选框
    QGroupBox*     m_pBoxSolution = nullptr;  // 20261031 ZJH 方案口令段分组框
    QLineEdit*     m_pSolution = nullptr;     // 20261031 ZJH 方案口令输入框
    QGroupBox*     m_pBoxTakeOver = nullptr;  // 20261031 ZJH 接管段分组框
    QCheckBox*     m_pTakeOver = nullptr;     // 20261031 ZJH 接管产线勾选框
    QLabel*        m_pNote = nullptr;         // 20261031 ZJH 底部提示行（红字）
    QPushButton*   m_pBtnEnter = nullptr;        // 20261031 ZJH 「进入调机」按钮
    QTimer*        m_pThrottleTimer = nullptr;   // 20261029 ZJH 审核 A8-7：倒计时刷新
    bool           m_bNoUsers = false;           // 20261029 ZJH 审核 A8-7：用户表不可用（键一直灰着，倒计时不放开它）
};

}
