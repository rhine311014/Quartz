#pragma once
// 20260925 ZJH B6（阿丘 2.5.2 版本更新第 5 条「无操作自动登出」；它缺省关、缺省 5 分钟）：闲置自动退回操作员。
//
// 审厂最先问的一句是「高权限会话会不会一直挂在机台上」：工程师登上去改完参数走开，谁路过都能以工程师身份
// 改产线参数。降到操作员之后的收尾（离开调机态、节点设置窗口按「取消」退回）A2 已经做了，这里只管「什么时候降」。
//
// Ruling B6：缺省**关**——开了会误伤盯着实时画面调机、十几分钟不碰键鼠的工程师，开不开由现场定；开了缺省 15 分钟。
// 本文件两件事：闲置时长怎么量（GetLastInputInfo，全系统键鼠输入，不装全局事件过滤器，没有额外开销），
// 以及量到之后该做什么（纯函数，TestIdleLogout.cpp 在测试进程里直接跑）
#include <QtGlobal>

namespace quartz::ui {

// 20260925 ZJH 一次检查的结论
enum class IdleAction {
    None,     // 什么都不做（开关关着 / 本来就是操作员 / 还没到预警线）
    Warn,     // 底栏预警：再过 nSecondsLeft 秒就退回，动一下键鼠即取消
    Logout    // 到点：退回操作员
};

// 20261031 ZJH 一次闲置检查的结论：要做的动作，预警时再带上剩几秒
struct IdleDecision {
    IdleAction action = IdleAction::None;  // 20261031 ZJH 要做的动作，缺省什么都不做
    int        nSecondsLeft = 0;   // 只在 Warn 时有意义：离退回还有几秒（向上取整，不会写出「还有 0 秒」）
};

constexpr int kIdleWarnSeconds = 30;   // 20260925 ZJH 提前多少秒在底栏预警（审查意见：直接踢人会误伤，先给个机会）

// 20260925 ZJH 两个 32 位毫秒 tick 之差。GetLastInputInfo 的 dwTime 是 32 位 tick，约 49.7 天回绕一次，
// 7x24 机台一定会碰上：必须**无符号相减**（回绕后差值照样对），不能拿它去和 64 位 tick 比
quint32 idleMsBetween(quint32 nNowTick, quint32 nLastInputTick);

// 20260925 ZJH 纯函数：已闲置 nIdleMs 毫秒；bEnabled / nMinutes 是系统设置里的开关与分钟数；
// bElevated = 当前是不是高于操作员的角色（操作员没什么可降的）
IdleDecision decideIdle(quint32 nIdleMs, bool bEnabled, int nMinutes, bool bElevated);

// 20260925 ZJH 全系统最近一次键鼠输入距今多少毫秒。取不到（非 Windows / 调用失败）返回 0——
// 宁可不降权，也不因为一次系统调用失败把正在干活的工程师踢下去
quint32 systemIdleMs();

}
