// 20260915 ZJH M8-T1：角色 → 能力映射表（见 Capability.h 头注）
#include "Capability.h"

namespace quartz::ui {

QString capabilityName(Capability cap) {
    switch (cap) {
    case Capability::SwitchRecipe:   return QStringLiteral("切换方案");
    case Capability::ManageRecipe:   return QStringLiteral("增删配方");
    case Capability::AckAlarm:       return QStringLiteral("确认报警");
    case Capability::EnterSetup:     return QStringLiteral("进入调机");
    case Capability::EditFlow:       return QStringLiteral("编辑流程");
    case Capability::EditParams:     return QStringLiteral("修改参数");
    case Capability::EditLayout:     return QStringLiteral("修改界面布局");
    case Capability::Calibrate:      return QStringLiteral("标定");
    case Capability::SystemSettings: return QStringLiteral("系统设置");
    case Capability::ManageUsers:    return QStringLiteral("用户管理");
    case Capability::EditDevice:     return QStringLiteral("设备设置");   // 20260929 ZJH M9 C4
    }
    return QString();
}

bool roleHas(Role role, Capability cap) {
    // 20260915 ZJH 操作员：生产态只能切方案、看结果、确认报警（总体计划原话"Run 态操作员只能切方案看结果"）；
    // 工程师：除用户管理外全部；管理员：全部。判据是"这个角色改坏了会不会流出不良品/丢掉别人的配置"
    switch (role) {
    case Role::Admin:    return true;
    case Role::Engineer: return cap != Capability::ManageUsers;
    case Role::Operator: return cap == Capability::SwitchRecipe || cap == Capability::AckAlarm;
    }
    return false;
}

QVector<Capability> allCapabilities() {
    return {Capability::SwitchRecipe, Capability::AckAlarm, Capability::EnterSetup, Capability::EditFlow, Capability::EditParams,
            Capability::EditLayout, Capability::Calibrate, Capability::SystemSettings, Capability::ManageUsers,
            Capability::ManageRecipe, Capability::EditDevice};   // 20260929 ZJH M9 C4：设备设置追加在末尾
}

}
