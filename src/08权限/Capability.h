#pragma once
// 20260915 ZJH M8-T1：能力枚举与唯一的「角色 → 能力」映射表。界面上每个受控入口只问 PermGuard::require(某能力)，
// 不写 "if (role == Admin)"——加一个角色或调一条权限只改这张表
#include "Role.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

enum class Capability {
    SwitchRecipe,     // 切方案（操作员的日常）
    AckAlarm,         // 确认报警
    EnterSetup,       // 进调机态（编辑流程 / 模板设置 / 界面 / 标定 都在它后面）
    EditFlow,         // 编辑流程（加删节点、连线、应用）
    EditParams,       // 改参数（节点设置窗口、判定限）
    EditLayout,       // 改画面布局
    Calibrate,        // 做标定
    SystemSettings,   // 系统设置
    ManageUsers,      // 用户管理
};

QString capabilityName(Capability cap);                 // 中文名（登录框里"需要「XX」权限"）
bool    roleHas(Role role, Capability cap);             // 唯一的映射表
QVector<Capability> allCapabilities();

}
