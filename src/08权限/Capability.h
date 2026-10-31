#pragma once
// 20260915 ZJH M8-T1：能力枚举与唯一的「角色 → 能力」映射表。界面上每个受控入口只问 PermGuard::require(某能力)，
// 不写 "if (role == Admin)"——加一个角色或调一条权限只改这张表
#include "Role.h"

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261031 ZJH 界面上受控的各项能力，新能力一律追加在末尾（理由见下面的追加说明）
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
    // 20260922 ZJH **追加在末尾**（与 ParamTier/ParamType 追加新值同一条理由：既有取值的数值一个不动，
    // 插在中间会让已经存下来的角色配置整体错位）。配方层，用户 09-22。
    // **不复用 SwitchRecipe**：那是操作员的日常权限（换个型号继续生产），而增删配方是不可逆的
    // 配置变更——操作员误删一份配方，那个型号就再也生产不了了，要重新调机
    ManageRecipe,     // 增删改配方（新建/另存为/重命名/删除）
    // 20260929 ZJH M9 C4（裁定 M9-j）：设备设置——设备窗口里改相机参数、工位的相机与触发。同样追加在末尾（理由见上）。
    // 不复用 EditParams：那是算子参数；相机曝光改错了整条线的图都废，与判定限是两个量级的影响面
    EditDevice,       // 设备设置（相机参数、工位相机与触发）
    // 20261005 ZJH BetterVision 对位复刻 P1-6a：对位设置——对位窗口里改对位结构配置、品种补偿 / 精度、切品种、导入 BV 配置、起停对位引擎。
    // 同样追加在末尾（理由见上）。不复用 EditDevice / Calibrate：对位参数改错了 PLC 会按错的偏差把平台开走，审计与登录提示要说清是「对位」
    EditAlign,        // 20261005 ZJH 对位设置（对位窗口的全部改动）
    // 20261015 ZJH Q13a-T5：接管产线（写入权限，设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §5）——
    // 产线受 PLC 控制时把控制权临时拿回本机界面。同样追加在末尾（理由见上）。照 MERLIC 建议只给选定用户组：工程师、管理员有，操作员没有
    TakeOverLine,     // 20261015 ZJH 接管产线
    // 20261020 ZJH Q15b（取舍 B-e）：通讯设置——设备窗口「通讯」页里增删通讯插件实例、改参数、启停。同样追加在末尾（理由见上）。
    // 不复用 EditDevice：通讯配置改错了外部系统收不到结果、或者能远程启停产线，影响面与相机参数不同
    EditComm,         // 20261020 ZJH 通讯设置
};

QString capabilityName(Capability cap);                 // 中文名（登录框里"需要「XX」权限"）
bool    roleHas(Role role, Capability cap);             // 唯一的映射表
QVector<Capability> allCapabilities();                  // 20261031 ZJH 全部能力的清单（按枚举顺序）

}
