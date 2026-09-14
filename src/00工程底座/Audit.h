#pragma once
// 20260915 ZJH M8-T1（权限与审计 O-09）：审计上下文——"现在是谁在操作"。Logger::audit 早就有了（谁在何时把什么从 A 改成 B），
// 缺的是"谁"：改参数的代码在 01视觉内核（Solution::setParam / replaceFlow / RecipeManager::switchTo），它们不该认识
// 08权限 那层的用户与角色。所以把"当前用户名"放在工程底座这一层：登录/注销时由界面写，内核改东西时只管
// Audit::record(what, from, to)，用户名它自己补。进程内唯一，带锁（setParam 可能不在主线程）
#include "Logger.h"

#include <QString>

namespace quartz::foundation {

class Audit {
public:
    QUARTZ_FOUNDATION_API static void    setUser(const QString& strUser);   // 登录/注销时调；空串 = 未登录
    QUARTZ_FOUNDATION_API static QString user();
    // 20260915 ZJH 记一条审计：走 Logger::audit（不受级别阈值过滤，AuditFileSink 单独落盘）。用户名为空时写「未登录」
    QUARTZ_FOUNDATION_API static void    record(const QString& strWhat, const QString& strFrom, const QString& strTo);
};

}
