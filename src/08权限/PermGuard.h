#pragma once
// 20260915 ZJH M8-T1：权限门。界面上每个受控入口一句 `PermGuard::instance().require(Capability::X)`：
// 当前用户有这个能力 → 放行；没有 → 调注入的"提权"函数（组合根注入 = 弹登录框，用工程师/管理员账号登录后当场放行），
// 没注入或用户取消 → 拒绝。**只问能力不问角色**。登录/注销经本类，发 userChanged 让顶栏与审计上下文跟上。
// 不含 QWidget：登录框长什么样归 09界面/登录，本类只认一个 std::function；TestPermGuard.cpp 注入假的提权函数
#include "Capability.h"

#include <QObject>
#include <QString>
#include <functional>

namespace quartz::ui {

class PermGuard : public QObject {
    Q_OBJECT
public:
    using ElevateFn = std::function<bool(Capability cap)>;   // 返回真 = 已经登录成有该能力的账号（内部会调 login）

    static PermGuard& instance();

    void setElevateFn(ElevateFn fn) { m_fnElevate = std::move(fn); }
    void login(const QString& strUser, Role role);   // 发 userChanged
    void logout();                                   // 回到缺省的「操作员」（无人登录时产线就是操作员在看）

    QString user() const { return m_strUser; }
    Role    role() const { return m_role; }
    bool    can(Capability cap) const { return roleHas(m_role, cap); }
    bool    require(Capability cap);   // can → true；否则提权（没注入 → false）
    // 20260927 ZJH ③ P3（试跑真发）：**不管当前角色有没有这个能力，都强制再验一次身份**（弹登录框）。给「打开试跑真发」
    // 这类会真写 PLC 的开关用：调机态里的人都有编辑流程能力，require 永远直接放行、从不问口令——工程师走开留下的
    // 开关谁都能按。登录成功且登上的账号有这个能力才返回真；没注入提权函数 → false
    bool    reconfirm(Capability cap);

signals:
    void userChanged(const QString& strUser, quartz::ui::Role role);

private:
    PermGuard();
    QString   m_strUser;
    Role      m_role = Role::Operator;
    ElevateFn m_fnElevate;
};

}
