#pragma once
// 20260915 ZJH M8-T1（权限 O-09，学基恩士 K12 用户组）：三个角色。代码里**只问能力不问角色**（Capability.h），
// 角色只在登录框、用户管理与能力表这三处出现
#include <QCoreApplication>   // 20260930 ZJH P6f：roleDisplayName 的翻译
#include <QString>

namespace quartz::ui {

enum class Role { Operator, Engineer, Admin };

// 20260930 ZJH P6f：中文原名——进审计（登录 / 注销、用户增删改角色、闲置降权），不随界面语言变（裁定 P6-g）。上屏用下面的 roleDisplayName
inline QString roleName(Role role) {
    switch (role) {
    case Role::Operator: return QStringLiteral("操作员");   // i18n: skip
    case Role::Engineer: return QStringLiteral("工程师");   // i18n: skip
    case Role::Admin:    return QStringLiteral("管理员");   // i18n: skip
    }
    return QString();
}

// 20260930 ZJH P6f：上屏的角色名（当前界面语言）：顶栏、登录框、用户管理表与下拉
inline QString roleDisplayName(Role role) {
    switch (role) {
    case Role::Operator: return QCoreApplication::translate("quartz::ui::Role", "操作员");
    case Role::Engineer: return QCoreApplication::translate("quartz::ui::Role", "工程师");
    case Role::Admin:    return QCoreApplication::translate("quartz::ui::Role", "管理员");
    }
    return QString();
}

inline QString roleKey(Role role) {   // 文件里的存法（英文，不随界面语言变）
    switch (role) {
    case Role::Operator: return QStringLiteral("operator");
    case Role::Engineer: return QStringLiteral("engineer");
    case Role::Admin:    return QStringLiteral("admin");
    }
    return QString();
}

inline bool roleFromKey(const QString& strKey, Role* pRole) {
    if (strKey == QLatin1String("operator")) { if (pRole) *pRole = Role::Operator; return true; }
    if (strKey == QLatin1String("engineer")) { if (pRole) *pRole = Role::Engineer; return true; }
    if (strKey == QLatin1String("admin"))    { if (pRole) *pRole = Role::Admin;    return true; }
    return false;
}

}
