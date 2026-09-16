// 20260915 ZJH M8-T1：权限门（见 PermGuard.h 头注）
#include "PermGuard.h"

namespace quartz::ui {

PermGuard::PermGuard() : m_strUser(QStringLiteral("操作员")) {}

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
    m_strUser = QStringLiteral("操作员");
    m_role = Role::Operator;
    emit userChanged(m_strUser, m_role);
}

bool PermGuard::require(Capability cap) {
    if (can(cap)) return true;
    if (!m_fnElevate) return false;
    if (!m_fnElevate(cap)) return false;   // 用户取消或口令不对
    return can(cap);                       // 登录成的账号也未必有这个能力（操作员登操作员），再问一次
}

}
