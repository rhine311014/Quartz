// 20260915 ZJH M8-T1：角色 → 能力映射表（见 Capability.h 头注）
#include "Capability.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

QString capabilityName(Capability cap) {
    switch (cap) {
    case Capability::SwitchRecipe:   return QCoreApplication::translate("quartz::ui::Capability", "切换方案");
    case Capability::ManageRecipe:   return QCoreApplication::translate("quartz::ui::Capability", "增删配方");
    case Capability::AckAlarm:       return QCoreApplication::translate("quartz::ui::Capability", "确认报警");
    case Capability::EnterSetup:     return QCoreApplication::translate("quartz::ui::Capability", "进入调机");
    case Capability::EditFlow:       return QCoreApplication::translate("quartz::ui::Capability", "编辑流程");
    case Capability::EditParams:     return QCoreApplication::translate("quartz::ui::Capability", "修改参数");
    case Capability::EditLayout:     return QCoreApplication::translate("quartz::ui::Capability", "修改界面布局");
    case Capability::Calibrate:      return QCoreApplication::translate("quartz::ui::Capability", "标定");
    case Capability::SystemSettings: return QCoreApplication::translate("quartz::ui::Capability", "系统设置");
    case Capability::ManageUsers:    return QCoreApplication::translate("quartz::ui::Capability", "用户管理");
    case Capability::EditDevice:     return QCoreApplication::translate("quartz::ui::Capability", "设备设置");   // 20260929 ZJH M9 C4
    case Capability::EditAlign:      return QCoreApplication::translate("quartz::ui::Capability", "对位设置");   // 20261005 ZJH BV 对位 P1-6a
    case Capability::TakeOverLine:   return QCoreApplication::translate("quartz::ui::Capability", "接管产线");   // 20261015 ZJH Q13a-T5
    case Capability::EditComm:       return QCoreApplication::translate("quartz::ui::Capability", "通讯设置");   // 20261020 ZJH Q15b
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
            Capability::ManageRecipe, Capability::EditDevice,    // 20260929 ZJH M9 C4：设备设置追加在末尾
            Capability::EditAlign,                               // 20261005 ZJH BV 对位 P1-6a：对位设置追加在末尾
            Capability::TakeOverLine,                            // 20261015 ZJH Q13a-T5：接管产线追加在末尾
            Capability::EditComm};                               // 20261020 ZJH Q15b：通讯设置追加在末尾
}

}
