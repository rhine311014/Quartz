#pragma once
// 20260915 ZJH M8-T1（权限与审计 O-09）：审计上下文——"现在是谁在操作"。Logger::audit 早就有了（谁在何时把什么从 A 改成 B），
// 缺的是"谁"：改参数的代码在 01视觉内核（Solution::setParam / replaceFlow / RecipeManager::switchTo），它们不该认识
// 08权限 那层的用户与角色。所以把"当前用户名"放在工程底座这一层：登录/注销时由界面写，内核改东西时只管
// Audit::record(what, from, to)，用户名它自己补。进程内唯一，带锁（setParam 可能不在主线程）
#include "Logger.h"

#include <QString>

namespace quartz::foundation {

// 20261031 ZJH 审计上下文：记住当前登录的用户，内核改东西记审计时由它补上「谁」
class Audit {
public:
    QUARTZ_FOUNDATION_API static void    setUser(const QString& strUser);   // 登录/注销时调；空串 = 未登录
    QUARTZ_FOUNDATION_API static QString user();  // 20261031 ZJH 当前登录用户名，空串 = 未登录
    // 20260915 ZJH 记一条审计：走 Logger::audit（不受级别阈值过滤，AuditFileSink 单独落盘）。用户名为空时写「未登录」
    QUARTZ_FOUNDATION_API static void    record(const QString& strWhat, const QString& strFrom, const QString& strTo);
    // 20261015 ZJH Q12c 评审：记一条审计、用户名由调用方给（不读也不改进程内那份「当前用户」）——后台线程上做完的事（存图）
    // 记在点按钮的人头上用；ScopedAuditActor 改的是进程内唯一的一份，只能在界面线程上短暂用。用户名为空时写「未登录」
    QUARTZ_FOUNDATION_API static void    recordAs(const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo);
};

// 20261024 ZJH P2-a2 评审 A-2：本线程上暂停记审计（record / recordAs 都不写），出作用域恢复；可嵌套。
// 给「在一份还不存在的方案上试搭」用（新建方案框先在内存里搭、落盘成功才记一条「新建方案」）——副本隔离的是数据，
// 不隔离 addStation / createAssemblyStation 里的审计。只管本线程：别的线程同一时刻记的审计照常落盘
class ScopedAuditMute {
public:
    QUARTZ_FOUNDATION_API ScopedAuditMute();    // 20261024 ZJH 本线程暂停层数 +1
    QUARTZ_FOUNDATION_API ~ScopedAuditMute();   // 20261024 ZJH 本线程暂停层数 −1（到 0 恢复记审计）
    ScopedAuditMute(const ScopedAuditMute&) = delete;  // 20261031 ZJH 禁止拷贝：暂停层数靠构造与析构一一配对
    ScopedAuditMute& operator=(const ScopedAuditMute&) = delete;  // 20261031 ZJH 禁止拷贝赋值，理由同上
};

}
