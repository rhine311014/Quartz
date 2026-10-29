#pragma once
// 20260915 ZJH M8-T1：用户管理——列表（用户 / 角色）+ 添加 / 删除 / 改角色 / 重置口令，每一步立刻写回 users.json 并记审计。
// 规则在 UserStore（不能删/降级最后一个管理员），这里只转发与提示。
// 20261027 ZJH P2-h2（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：由 UserManagerDialog 改成系统设置页里的一节——
// 加用户 / 改角色 / 重置口令的小框从页上弹（2 级，原来从设置框里的用户管理框里弹是 4 级）。
// 只有管理员能动：不是管理员时整节置灰、顶上一行说清楚并给「以管理员登录…」（提权框也从页上弹）
#include "UserStore.h"

#include <QString>
#include <QWidget>

class QLabel;
class QPushButton;
class QTableWidget;

namespace quartz::ui {

class UserManagerPanel : public QWidget {
    Q_OBJECT
public:
    explicit UserManagerPanel(QWidget* pParent = nullptr);
    // 20261027 ZJH 组合根注入用户表与它的文件；没注入（nullptr）这一节在页上不露
    void setStore(UserStore* pStore, const QString& strPath);
    bool hasStore() const { return m_pStore != nullptr; }
    void reload();          // 20261027 ZJH 打开这一节时：重列用户、按当前身份置灰 / 放开
    void refreshAccess();   // 20261027 ZJH 换了人：按新身份置灰 / 放开

    // 20261027 ZJH 用例找部件
    QTableWidget* table() const { return m_pTable; }
    QPushButton*  btnAdd() const { return m_pBtnAdd; }
    QPushButton*  btnRemove() const { return m_pBtnRemove; }
    QPushButton*  btnRole() const { return m_pBtnRole; }
    QPushButton*  btnPassword() const { return m_pBtnPassword; }
    QPushButton*  btnElevate() const { return m_pBtnElevate; }
    QString       hint() const;

private:
    void rebuild();
    // 写文件 + 审计。20261029 ZJH 审核 A8-5：storeBefore = 改之前的整份用户表——写盘失败时内存整份还原成它、表格重列、提示没改成
    bool persist(const QString& strWhat, const QString& strFrom, const QString& strTo, const UserStore& storeBefore);
    bool mayEdit();   // 20261027 ZJH 每个动作开头再判一次管理员（按钮置灰不是唯一的闸）
    QString selectedUser() const;
    void onAdd();
    void onRemove();
    void onSetRole();
    void onResetPassword();

    UserStore*    m_pStore = nullptr;
    QString       m_strPath;
    QLabel*       m_pGate = nullptr;        // 20261027 ZJH 不是管理员时的一句
    QPushButton*  m_pBtnElevate = nullptr;  // 20261027 ZJH 以管理员登录…
    QTableWidget* m_pTable = nullptr;
    QPushButton*  m_pBtnAdd = nullptr;
    QPushButton*  m_pBtnRemove = nullptr;
    QPushButton*  m_pBtnRole = nullptr;
    QPushButton*  m_pBtnPassword = nullptr;
    QLabel*       m_pHint = nullptr;
};

}
