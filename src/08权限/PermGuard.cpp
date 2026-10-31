// 20260915 ZJH M8-T1：权限门（见 PermGuard.h 头注）
#include "PermGuard.h"

namespace quartz::ui {

PermGuard::PermGuard() : m_strUser(QStringLiteral("操作员")) {}   // 20260930 ZJH P6f：没人登录时的「用户名」，是审计的执行人，照旧中文（i18n: skip）

// 20261031 ZJH 取进程内唯一的权限门
PermGuard& PermGuard::instance() {
    static PermGuard s_instance;  // 20261031 ZJH 函数内静态：第一次调用时构造
    return s_instance;            // 20261031 ZJH 交回这一份
}

// 20261031 ZJH 登录：换上新用户与角色并广播
void PermGuard::login(const QString& strUser, Role role) {
    m_strUser = strUser;  // 20261031 ZJH 记下登上的用户名
    m_role = role;        // 20261031 ZJH 换成该账号的角色
    emit userChanged(m_strUser, m_role);  // 20261031 ZJH 通知顶栏、审计等订阅方跟上
}

// 20261031 ZJH 注销：退回缺省的操作员并广播
void PermGuard::logout() {
    m_strUser = QStringLiteral("操作员");   // 审计的执行人，照旧中文（i18n: skip）
    m_role = Role::Operator;             // 20261031 ZJH 角色降回操作员
    emit userChanged(m_strUser, m_role);  // 20261031 ZJH 广播，订阅方据此收尾（如强制退出调机态）
}

// 20261031 ZJH 强制再验一次身份：不看当前角色都弹登录框，登上且有这项能力才返回真，没注入提权函数直接拒
bool PermGuard::reconfirm(Capability cap) {
    if (!m_fnElevate) return false;          // 没有登录框可弹：不能确认身份，一律拒
    if (!m_fnElevate(cap)) return false;     // 用户取消或口令不对
    return can(cap);                         // 登上的账号也得真有这个能力（操作员登操作员不算）
}

// 20261031 ZJH 受控入口的门：有能力直接放行，没有就弹登录框提权
bool PermGuard::require(Capability cap) {
    if (can(cap)) return true;             // 20261031 ZJH 当前角色已有：直接放行
    if (!m_fnElevate) return false;        // 20261031 ZJH 没注入提权函数：无从提权，拒
    if (!m_fnElevate(cap)) return false;   // 用户取消或口令不对
    return can(cap);                       // 登录成的账号也未必有这个能力（操作员登操作员），再问一次
}

}
