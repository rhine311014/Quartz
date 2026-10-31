// 20260915 ZJH M8-T1：角色 → 能力映射表（见 Capability.h 头注）
#include "Capability.h"
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 能力的界面名：登录框提示「需要某权限，请用工程师或管理员账号登录」时显示
QString capabilityName(Capability cap) {
    // 20261031 ZJH 每项能力一个译名，随当前界面语言变
    switch (cap) {
    // 20261031 ZJH 切方案：操作员也有的两项之一
    case Capability::SwitchRecipe:   return QCoreApplication::translate("quartz::ui::Capability", "切换方案");
    // 20261031 ZJH 增删改配方：新建、另存为、重命名、删除
    case Capability::ManageRecipe:   return QCoreApplication::translate("quartz::ui::Capability", "增删配方");
    // 20261031 ZJH 确认报警：操作员也有的两项之一
    case Capability::AckAlarm:       return QCoreApplication::translate("quartz::ui::Capability", "确认报警");
    // 20261031 ZJH 进调机态：编辑流程、模板设置、界面、标定都在它后面
    case Capability::EnterSetup:     return QCoreApplication::translate("quartz::ui::Capability", "进入调机");
    // 20261031 ZJH 编辑流程：加删节点、连线
    case Capability::EditFlow:       return QCoreApplication::translate("quartz::ui::Capability", "编辑流程");
    // 20261031 ZJH 改参数：节点参数与判定限
    case Capability::EditParams:     return QCoreApplication::translate("quartz::ui::Capability", "修改参数");
    // 20261031 ZJH 改画面布局：工程师、管理员有
    case Capability::EditLayout:     return QCoreApplication::translate("quartz::ui::Capability", "修改界面布局");
    // 20261031 ZJH 标定：调机态里的标定，工程师、管理员有
    case Capability::Calibrate:     return QCoreApplication::translate("quartz::ui::Capability", "标定");
    // 20261031 ZJH 系统设置：工程师、管理员有，操作员没有
    case Capability::SystemSettings: return QCoreApplication::translate("quartz::ui::Capability", "系统设置");
    // 20261031 ZJH 用户管理：只有管理员有
    case Capability::ManageUsers:    return QCoreApplication::translate("quartz::ui::Capability", "用户管理");
    case Capability::EditDevice:     return QCoreApplication::translate("quartz::ui::Capability", "设备设置");   // 20260929 ZJH M9 C4
    case Capability::EditAlign:      return QCoreApplication::translate("quartz::ui::Capability", "对位设置");   // 20261005 ZJH BV 对位 P1-6a
    case Capability::TakeOverLine:   return QCoreApplication::translate("quartz::ui::Capability", "接管产线");   // 20261015 ZJH Q13a-T5
    case Capability::EditComm:       return QCoreApplication::translate("quartz::ui::Capability", "通讯设置");   // 20261020 ZJH Q15b
    }
    return QString();  // 20261031 ZJH 越界的枚举值给空串
}

// 20261031 ZJH 唯一的「角色 → 能力」映射：这个角色有没有这项能力
bool roleHas(Role role, Capability cap) {
    // 20260915 ZJH 操作员：生产态只能切方案、看结果、确认报警（总体计划原话"Run 态操作员只能切方案看结果"）；
    // 工程师：除用户管理外全部；管理员：全部。判据是"这个角色改坏了会不会流出不良品/丢掉别人的配置"
    switch (role) {
    case Role::Admin:    return true;  // 20261031 ZJH 管理员：全部能力
    case Role::Engineer: return cap != Capability::ManageUsers;  // 20261031 ZJH 工程师：只差用户管理
    case Role::Operator: return cap == Capability::SwitchRecipe || cap == Capability::AckAlarm;  // 20261031 ZJH 操作员：只有切方案与确认报警
    }
    return false;  // 20261031 ZJH 越界的角色值：一律没有
}

// 20261031 ZJH 全部能力的清单，按枚举声明顺序，给要逐项遍历的地方用
QVector<Capability> allCapabilities() {
    // 20261031 ZJH 前九项是最初的一批，后面几项按追加先后接上
    return {Capability::SwitchRecipe, Capability::AckAlarm, Capability::EnterSetup, Capability::EditFlow, Capability::EditParams,
            Capability::EditLayout, Capability::Calibrate, Capability::SystemSettings, Capability::ManageUsers,
            Capability::ManageRecipe, Capability::EditDevice,    // 20260929 ZJH M9 C4：设备设置追加在末尾
            Capability::EditAlign,                               // 20261005 ZJH BV 对位 P1-6a：对位设置追加在末尾
            Capability::TakeOverLine,                            // 20261015 ZJH Q13a-T5：接管产线追加在末尾
            Capability::EditComm};                               // 20261020 ZJH Q15b：通讯设置追加在末尾
}

}
