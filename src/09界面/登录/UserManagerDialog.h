#pragma once
// 20260915 ZJH M8-T1：用户管理——列表（用户 / 角色）+ 添加 / 删除 / 改角色 / 重置口令，每一步立刻写回 users.json 并记审计。
// 只有管理员进得来（入口处 PermGuard::require(ManageUsers)）。规则在 UserStore（不能删/降级最后一个管理员），这里只转发与提示
#include "UserStore.h"

#include <QDialog>
#include <QString>

class QTableWidget;
class QLabel;

namespace quartz::ui {

class UserManagerDialog : public QDialog {
    Q_OBJECT
public:
    UserManagerDialog(UserStore& store, const QString& strPath, QWidget* pParent = nullptr);

private:
    void rebuild();
    bool persist(const QString& strWhat, const QString& strFrom, const QString& strTo);   // 写文件 + 审计
    QString selectedUser() const;
    void onAdd();
    void onRemove();
    void onSetRole();
    void onResetPassword();

    UserStore&    m_store;
    QString       m_strPath;
    QTableWidget* m_pTable = nullptr;
    QLabel*       m_pHint = nullptr;
};

}
