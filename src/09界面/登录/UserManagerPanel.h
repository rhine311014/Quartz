#pragma once
// 20260915 ZJH M8-T1：用户管理——列表（用户 / 角色）+ 添加 / 删除 / 改角色 / 重置口令，每一步立刻写回 users.json 并记审计。
// 规则在 UserStore（不能删/降级最后一个管理员），这里只转发与提示。
// 20261027 ZJH P2-h2（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：由 UserManagerDialog 改成系统设置页里的一节——
// 加用户 / 改角色 / 重置口令的小框从页上弹（2 级，原来从设置框里的用户管理框里弹是 4 级）。
// 只有管理员能动：不是管理员时整节置灰、顶上一行说清楚并给「以管理员登录…」（提权框也从页上弹）
#include "UserStore.h"

#include <QString>
#include <QWidget>

class QLabel;  // 20261031 ZJH 前置声明：标签
class QPushButton;  // 20261031 ZJH 前置声明：按钮
class QTableWidget;  // 20261031 ZJH 前置声明：表格

namespace quartz::ui {

// 20261031 ZJH 系统设置页里的「用户管理」一节：列用户与角色，管理员可加、删、改角色、重置口令，每步写盘并记审计
class UserManagerPanel : public QWidget {
    Q_OBJECT
public:
    explicit UserManagerPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：摆提权行、用户表格、按钮行与提示行
    // 20261027 ZJH 组合根注入用户表与它的文件；没注入（nullptr）这一节在页上不露
    void setStore(UserStore* pStore, const QString& strPath);
    bool hasStore() const { return m_pStore != nullptr; }   // 20261031 ZJH 组合根有没有注入用户表（没有时这一节不露）
    void reload();          // 20261027 ZJH 打开这一节时：重列用户、按当前身份置灰 / 放开
    void refreshAccess();   // 20261027 ZJH 换了人：按新身份置灰 / 放开

    // 20261027 ZJH 用例找部件
    QTableWidget* table() const { return m_pTable; }
    QPushButton*  btnAdd() const { return m_pBtnAdd; }  // 20261031 ZJH 「添加…」按钮
    QPushButton*  btnRemove() const { return m_pBtnRemove; }  // 20261031 ZJH 「删除」按钮
    QPushButton*  btnRole() const { return m_pBtnRole; }      // 20261031 ZJH 「改角色…」按钮
    QPushButton*  btnPassword() const { return m_pBtnPassword; }  // 20261031 ZJH 「重置口令…」按钮
    QPushButton*  btnElevate() const { return m_pBtnElevate; }    // 20261031 ZJH 「以管理员登录…」按钮
    QString       hint() const;  // 20261031 ZJH 底部提示行此刻的文字（用例读）

private:
    void rebuild();   // 20261031 ZJH 按用户表重列表格
    // 写文件 + 审计。20261029 ZJH 审核 A8-5：storeBefore = 改之前的整份用户表——写盘失败时内存整份还原成它、表格重列、提示没改成
    bool persist(const QString& strWhat, const QString& strFrom, const QString& strTo, const UserStore& storeBefore);
    bool mayEdit();   // 20261027 ZJH 每个动作开头再判一次管理员（按钮置灰不是唯一的闸）
    QString selectedUser() const;  // 20261031 ZJH 表格里选中那一行的用户名（没选为空）
    void onAdd();                  // 20261031 ZJH 「添加…」：弹小框收用户名、角色、口令，核过再加
    void onRemove();               // 20261031 ZJH 「删除」：删选中的用户，删的是本人就退回操作员
    void onSetRole();              // 20261031 ZJH 「改角色…」：给选中的用户换角色，改的是本人就按新角色重登
    void onResetPassword();        // 20261031 ZJH 「重置口令…」：弹改口令框给选中的用户设新口令

    UserStore*    m_pStore = nullptr;       // 20261031 ZJH 用户表（组合根注入，不归本类所有）
    QString       m_strPath;                // 20261031 ZJH 用户表的文件路径，写盘用
    QLabel*       m_pGate = nullptr;        // 20261027 ZJH 不是管理员时的一句
    QPushButton*  m_pBtnElevate = nullptr;  // 20261027 ZJH 以管理员登录…
    QTableWidget* m_pTable = nullptr;       // 20261031 ZJH 用户与角色两列的表格
    QPushButton*  m_pBtnAdd = nullptr;      // 20261031 ZJH 「添加…」按钮
    QPushButton*  m_pBtnRemove = nullptr;   // 20261031 ZJH 「删除」按钮
    QPushButton*  m_pBtnRole = nullptr;     // 20261031 ZJH 「改角色…」按钮
    QPushButton*  m_pBtnPassword = nullptr;  // 20261031 ZJH 「重置口令…」按钮
    QLabel*       m_pHint = nullptr;         // 20261031 ZJH 底部提示行：缺省口令提醒与每步的结果
};

}
