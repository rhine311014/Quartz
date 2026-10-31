#pragma once
// 20260925 ZJH B6：改口令框——新口令 + 再输一次。弱口令提示里点「现在修改」时弹出。
// 只管收一个合格的新口令（规矩见 08权限/PasswordPolicy.h），写回用户表与审计由组合根做（它认识 UserStore 与文件路径）。
// 与用户管理里的「重置口令…」不同：那个是管理员替别人重置、一次输入；这个是本人改、输两次防手滑
#include <QDialog>
#include <QString>

class QLabel;  // 20261031 ZJH 前置声明：校验原因提示用的标签
class QLineEdit;  // 20261031 ZJH 前置声明：两个口令输入框

namespace quartz::ui {

// 20261031 ZJH 改口令对话框：本人输两次新口令，过了口令规矩才放行
class ChangePasswordDialog : public QDialog {
public:
    ChangePasswordDialog(const QString& strUser, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：strUser 是要改口令的账户名，pParent 为父窗口
    QString password() const;   // 「确定」之后才有意义：已过 newPasswordProblem 的新口令

private:
    void onTry();   // 校验通过才 accept；不通过把原因写在框里，留在框里重输

    QString    m_strUser;             // 给谁改（校验「不能与用户名相同」要用）
    QLineEdit* m_pPassword = nullptr;  // 20261031 ZJH 新口令输入框（掩码显示）
    QLineEdit* m_pConfirm  = nullptr;  // 20261031 ZJH 再输一次的确认框（掩码显示）
    QLabel*    m_pHint     = nullptr;  // 校验不通过的原因
};

}
