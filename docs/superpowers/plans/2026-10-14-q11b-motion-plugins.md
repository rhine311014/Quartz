# Q11b 运动插件——计划（2026-10-14）

> 设计 `docs/superpowers/specs/2026-10-14-quartz-q11b-motion-plugins-design.md`（R1–R8；T5 补 R9，整分支评审后补 R10 / R11），摸底 `docs/superpowers/research/2026-10-14-q11-code-survey.md` §E、落点 9 / 13。
> 每段：用例先红 → 实现 → 相关用例 → 变异 → 开发记录；全量在 T3、T6 跑。用例名一律英文（Windows 上 doctest 中文过滤匹配 0 例）。

## T1 C 边界、宿主、设备、假插件、路径与加载（R1、R2）
- `03相机/MotionAbi.h`（版本、状态位、回调表、函数表、两个导出、拷串）。
- `MotionPluginHost`（照 IoPluginHost）、`MotionDevice`（照 IoDevice，按轴的 QVector 接口）；进 01 库的源码表。
- `插件/假运动`：`sim`（X / Y / Z / R，4 轴）、`sim8`（8 轴）；速度插值、中止停在半路、目标超 ±5000 报故障 42、复位；三个核验变体；清单 json。
  顶层 CMakeLists 登记子目录；quartz_tests 依赖它们。
- `Paths::pluginsMotion()`；main.cpp、HeadlessRunner、HostCore 加载并 `setMotionHost`（装配器侧的接口在 T2 加，这里先只加载、记日志）。
- 用例 `TestMotionDevice.cpp`：宿主（品牌、版本 1.0、三个变体的拒绝原因、表大小判据、目录不存在）；假设备（列设备、开错设备、轴数与轴名、
  下发不阻塞且立刻清到位、走到置到位、读位置、中途改目标、中止停在半路不续走、超软限位故障与复位、关后拒、按轴分开的状态）。

## T2 方案 motion 段与装配器开设备（R3）
- `Solution::motion`（kKnown、读、空段不写）、`motionDeviceNames()`。
- `SolutionAssembler::setMotionHost / buildMotionDevices / closeMotionDevices / motionDevice`；三处注入。
- 用例：方案往返（有段 / 没段逐字节）；装配器开设备、品牌没有点名已加载品牌、设备打不开点名、重装配先关。

## T3 运动输出「运动插件」（R4–R6）
- `AsmMotionKind::Plugin = 5`、`AsmMotionDef::strDevice / vecAxisMap`、JSON（只在 plugin 时写）、校验；五处 switch 跟上。
- `AsmPluginMotion`（01 装配）；组合根 plugin 分支；`asmCheckMotionAxisClaims`（跨工位按设备 + 轴独占）。
- 用例：驱动（进程内假函数表：成功、下发前故障 / 没就绪拒、途中故障中止、被停中止、超时中止、中止失败自述、读位置非有限拒、轴映射、按片睡）；
  定义往返与校验；组合根经假插件 DLL 端到端（下发、读回、XYθ 包恒等换算）、设备没装配点名、轴号越界点名、两工位抢同一根轴拒、分轴照过。全量一遍。

## T4 界面：向导、改设置、看板（R7 前半）
- `asmMotionChoices` 加 plugin；向导模型（运动设备候选、setMotion、第 1 步核设备）、向导页（设备下拉、说明行）；`AsmCreate` 审计 / 合并 / 相同；看板脚注。
- 用例：目录、模型、合并 / 相同 / 审计、脚注；界面场景 wizardplugin（选运动插件、设备下拉只列运动设备、说明、生成后方案里是 plugin）。

## T5 设备窗口运动页（R7）
- `DeviceWindow` 运动页（列表、状态、各轴、点动、停止、复位）、`DeviceHooks` 四个钩子、`DeviceMotionHooks`（借中枢、等到位、审计）；main.cpp 接上。
- 用例：钩子（快照、点动经借用 / 忙时拒并点名、停止、复位、审计条数）；界面场景 devicemotion（列表、状态、点动后位置变、停止、只读时点动灰）。

## T6 收尾
- ADR 0023、`docs/SDK-插件.md` 运动插件一节、CONTEXT（运动插件 / 运动设备）、`scripts/new_camera.ps1 -Kind Motion`；译文、截图；
  整分支评审两人、修正、取舍记录、闸门（干净重建、全量两遍、i18n、节点健康）、收尾（删 .tmp_test/q11b 与台账）、开发记录、本地提交、交接、记忆。
