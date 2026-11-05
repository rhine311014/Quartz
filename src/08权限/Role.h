#pragma once
// 20260915 ZJH M8-T1（权限 O-09，学基恩士 K12 用户组）：三个角色。代码里**只问能力不问角色**（Capability.h），
// 角色只在登录框、用户管理与能力表这三处出现
#include <QCoreApplication>   // 20260930 ZJH P6f：roleDisplayName 的翻译
#include <QString>

namespace quartz::ui {

enum class Role { Operator, Engineer, Admin };  // 20261031 ZJH 权限由低到高，数值 0、1、2 在界面布局里当下标用

// 20260930 ZJH P6f：中文原名——进审计（登录 / 注销、用户增删改角色、闲置降权），不随界面语言变（裁定 P6-g）。上屏用下面的 roleDisplayName
inline QString roleName(Role role) {
    // 20261031 ZJH 按角色给固定的中文名，不走翻译
    switch (role) {
    case Role::Operator: return QStringLiteral("操作员");   // i18n: skip
    case Role::Engineer: return QStringLiteral("工程师");   // i18n: skip
    case Role::Admin:    return QStringLiteral("管理员");   // i18n: skip
    }
    return QString();  // 20261031 ZJH 越界的枚举值给空串
}

// 20260930 ZJH P6f：上屏的角色名（当前界面语言）：顶栏、登录框、用户管理表与下拉
inline QString roleDisplayName(Role role) {
    // 20261031 ZJH 按角色取译名，翻译上下文统一用「quartz::ui::Role」
    switch (role) {
    case Role::Operator: return QCoreApplication::translate("quartz::ui::Role", "操作员");  // 20261031 ZJH 操作员的上屏名，随界面语言变，审计不用它
    case Role::Engineer: return QCoreApplication::translate("quartz::ui::Role", "工程师");  // 20261031 ZJH 工程师的上屏名，同上
    case Role::Admin:    return QCoreApplication::translate("quartz::ui::Role", "管理员");  // 20261031 ZJH 管理员的上屏名，同上
    }
    return QString();                 // 20261031 ZJH 越界的枚举值给空串
}

inline QString roleKey(Role role) {   // 文件里的存法（英文，不随界面语言变）
    // 20261031 ZJH 按角色给存盘键：用户表、界面布局文件里都存这个
    switch (role) {
    case Role::Operator: return QStringLiteral("operator");  // 20261031 ZJH 与 roleFromKey 认的键成对，改了旧文件就读不回
    case Role::Engineer: return QStringLiteral("engineer");  // 20261031 ZJH 工程师的存盘键
    case Role::Admin:    return QStringLiteral("admin");     // 20261031 ZJH 管理员的存盘键
    }
    return QString();  // 20261031 ZJH 越界的枚举值给空串
}

// 20261031 ZJH 把存盘的角色键解析回角色：认得返回真并写出角色，认不得返回假、角色不动
inline bool roleFromKey(const QString& strKey, Role* pRole) {
    if (strKey == QLatin1String("operator")) { if (pRole) *pRole = Role::Operator; return true; }  // 20261031 ZJH 操作员的键，pRole 为空时只验不写
    if (strKey == QLatin1String("engineer")) { if (pRole) *pRole = Role::Engineer; return true; }  // 20261031 ZJH 工程师的键
    if (strKey == QLatin1String("admin"))    { if (pRole) *pRole = Role::Admin;    return true; }  // 20261031 ZJH 管理员的键
    return false;  // 20261031 ZJH 认不出的键（大小写不同也不认）
}

}
