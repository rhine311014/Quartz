// 20260915 ZJH M8-T1：权限门（见 PermGuard.h 头注）
#include "PermGuard.h"

namespace quartz::ui {

PermGuard::PermGuard() : m_strUser(QStringLiteral("操作员")) {}   // 20260930 ZJH P6f：没人登录时的「用户名」，是审计的执行人，照旧中文（i18n: skip）

PermGuard& PermGuard::instance() {
    static PermGuard s_instance;
    return s_instance;
}

void PermGuard::login(const QString& strUser, Role role) {
    m_strUser = strUser;
    m_role = role;
    emit userChanged(m_strUser, m_role);
}

void PermGuard::logout() {
    m_strUser = QStringLiteral("操作员");   // 审计的执行人，照旧中文（i18n: skip）
    m_role = Role::Operator;
    emit userChanged(m_strUser, m_role);
}

bool PermGuard::reconfirm(Capability cap) {
    if (!m_fnElevate) return false;          // 没有登录框可弹：不能确认身份，一律拒
    if (!m_fnElevate(cap)) return false;     // 用户取消或口令不对
    return can(cap);                         // 登上的账号也得真有这个能力（操作员登操作员不算）
}

bool PermGuard::require(Capability cap) {
    if (can(cap)) return true;
    if (!m_fnElevate) return false;
    if (!m_fnElevate(cap)) return false;   // 用户取消或口令不对
    return can(cap);                       // 登录成的账号也未必有这个能力（操作员登操作员），再问一次
}

}
