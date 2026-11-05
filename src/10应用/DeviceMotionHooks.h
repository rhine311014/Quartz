#pragma once
// 20261014 ZJH Q11b-T5（设计 docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md §5，裁定 Q11b-R7 / R9 / R10）：设备窗口「运动」页的钩子——
// 读设备此刻的样子、点动一根轴、停止、解除停止、复位故障。从组合根（main.cpp）抽出来，好在用例里接真装配器与假运动插件测。
//   · 设备归装配层（重建会换掉）：每次按名字现取、不缓存指针；装配工位的中枢也按工位名现取（拆工位之后取到空或新的，不碰悬空指针）。
//   · 点动（评审 A-S1 / B-S1 改成异步，界面不阻塞、点动途中照样能按停止）：先借用到这根轴的装配工位（运动输出走运动插件、同一台设备、
//     轴映射里有这根轴）的触发中枢——动作在跑 / 已被别人借走时拒并点名；借到了读当前位置、下发「当前 + 步长」就返回。之后一个界面线程上的
//     点动驱动每 20 ms 读一次这根轴的状态：到位 / 故障 / 掉就绪 / 读不出 / 超时（缺省 5 s）/ 被停止 / 拆工位（重装或停机）都收尾——
//     没到位的中止这根轴，记审计（旧 → 停在哪、为什么），按工位名现取中枢归还。一次只一笔；进度与结论经 fnMotionJogState 给窗口。
//   · 停止（不另查权限；裁定 Q11b-R9 / R10）：先锁住这台设备（装配器记名字、跨重装保留：之后装配工位、精度体检、点动、PLC 重发的下发一律拒），
//     再中止全部轴、收掉在途的点动、中止用到这台设备的装配工位在跑的动作（当场回「被中止」）；每条路都记审计。
//   · 解除停止：放开锁存（记审计）。复位故障（评审 A-M3）：只复位报故障的轴（都没报时照旧复位全部轴，对没故障的轴是空操作），记审计（复位前的故障码 → 已复位）。
//   · 快照（评审 A-M4）：轴名只在 bNames 时取（建右栏时），平时只读位置与各轴状态。
//   · 审计只写中文（评审 B-M5）：给人看的原因按界面语言译，审计另写一份中文的。
// 这几个钩子都在界面线程上调；设备的轴函数插件保证线程安全（MotionAbi.h），与装配工位线程同时调不出错
#include "DeviceWindow.h"   // ui::DeviceHooks / ui::MotionSnapshot / ui::MotionJogState

namespace quartz::app {

class AssemblyAssembler;  // 20261031 ZJH 前置声明：装配工位的装配器（钩子里借用）
class SolutionAssembler;  // 20261031 ZJH 前置声明：方案装配器（钩子里借用）

// 20261014 ZJH 点动等到位的缺省上限（一步很短；等不到就中止这根轴并说明）
inline constexpr int kMotionJogWaitMs = 5000;
// 20261029 ZJH 审核 A6-5：没有任何装配工位给这根轴定单次移动限位时，点动单步的上限（设备轴的单位：mm 或 °）。
// 20261029 ZJH 依据：BV / 装配定义的单次移动防撞限位缺省 ±5 mm / ±5°（align::AxisMoveLimit），UVW 平台缺省允许转角 10°——调机点动给到 10，
// 20261029 ZJH 比缺省限位宽一倍、够调机用；步长输入框最大 100（设备窗口），原来这一步什么都不核、一下就能走 100 mm / 100°
inline constexpr double kMotionFreeJogMaxStep = 10.0;

// 20261014 ZJH 往 pHooks 里装 fnMotionSnapshot / fnMotionJog / fnMotionJogState / fnMotionHalt / fnMotionRelease / fnMotionReset。
// pAssembler（设备、停止锁存）与 pAsm（装配工位的中枢，可空 = 点动不借、停止不中止动作）要比钩子活得久（组合根里同一个栈帧）；
// 点动驱动挂一个拆工位钩子（重装 / 停机前收掉在途点动、还中枢），钩子随最后一份 DeviceHooks 的拷贝析构时摘掉。
// nJogWaitMs 是点动等到位的上限（组合根用缺省；用例给短的，好测超时那条路）
// 20261029 ZJH 审核 A6-5：点动下发前核限位——用到这根轴的装配工位按它定义的单次移动限位核（越界拒、点名工位与哪条限位）；
// 20261029 ZJH 没有工位给这根轴定限位时单步最多 dFreeJogMaxStep（组合根用缺省 kMotionFreeJogMaxStep；用例要走得久的给大的）
void installMotionHooks(ui::DeviceHooks* pHooks, SolutionAssembler* pAssembler, AssemblyAssembler* pAsm, int nJogWaitMs = kMotionJogWaitMs,
                        double dFreeJogMaxStep = kMotionFreeJogMaxStep);

}
