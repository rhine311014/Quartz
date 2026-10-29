#pragma once
// 20260915 ZJH M8-T1：登录框——用户名 + 口令。两个用法：① 顶栏「登录」主动登录；② PermGuard 提权（"需要「进入调机」权限"）。
// 口令验证走 UserStore，成功后 PermGuard::login；口令不对留在框里重试（连试三次也不锁——产线现场锁账号只会让人去找工程师改配置）
// 20261029 ZJH 审核 A8-7：仍不锁账号，但每次失败记审计（用户名，不记口令）；同一账户连错 5 次起每次失败递增延时（LoginThrottle），延时期间键置灰倒计时
#include "UserStore.h"

#include <QDialog>
#include <QString>

class QComboBox;
class QLineEdit;
class QLabel;
class QPushButton;   // 20261029 ZJH 审核 A8-7：「登录」键（连错延时期间置灰倒计时）
class QTimer;        // 20261029 ZJH 审核 A8-7：倒计时

namespace quartz::ui {

class LoginDialog : public QDialog {
    Q_OBJECT
public:
    LoginDialog(const UserStore& store, const QString& strReason, QWidget* pParent = nullptr);
    // 20260915 ZJH 一步到位：弹框 → 验证 → PermGuard::login。返回是否登录成功
    // 20260925 ZJH B6：pWeak 非空时回填「这次登上来的是不是缺省式弱口令」（口令 = 用户名，只算工程师/管理员——
    // 操作员账户登上来也没有比无人登录多出任何能力，逼它改口令没有意义）。怎么提示由组合根定（它能写用户表）
    static bool login(QWidget* pParent, const UserStore& store, const QString& strReason, bool* pWeak = nullptr);
    QString userName() const;
    Role    role() const { return m_role; }
    bool    weakPassword() const { return m_bWeak; }   // 20260925 ZJH B6：见 login 的 pWeak

private:
    void onTry();
    // 20261029 ZJH 审核 A8-7：按当前选的账户刷「登录」键——还在连错延时里就置灰、键上倒计时秒数，不阻塞界面线程（定时器每 200 ms 刷）
    void updateThrottle();

    const UserStore& m_store;
    QComboBox*       m_pUser = nullptr;
    QLineEdit*       m_pPassword = nullptr;
    QLabel*          m_pHint = nullptr;
    QPushButton*     m_pBtnLogin = nullptr;      // 20261029 ZJH 审核 A8-7：「登录」键
    QTimer*          m_pThrottleTimer = nullptr; // 20261029 ZJH 审核 A8-7：倒计时刷新
    bool             m_bNoUsers = false;         // 20261029 ZJH 审核 A8-7：用户表不可用（键一直灰着，倒计时不放开它）
    Role             m_role = Role::Operator;
    bool             m_bWeak = false;   // 20260925 ZJH B6：验证通过时顺手判的——明文只在这一刻手里有，过后就没了
};

}
