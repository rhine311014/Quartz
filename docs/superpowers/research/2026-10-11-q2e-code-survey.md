# Q2e 代码摸底：新建装配工位 4 步向导（2026-10-11）

> 只读摸底，核对点：Q2d 分支 `613ad5f` 加未提交改动（装配相关代码 Q2d 没动）。行号会随后续改动漂，用的时候以符号名为准。
> 前两份调查里的相关段：`docs/superpowers/research/2026-10-11-q2c-code-survey.md` §6、`docs/superpowers/research/2026-10-11-q2d-code-survey.md` §3。
> 向导的产品定义：桌面《机器视觉探索.md》§9.4——① 选工艺模板（引导 / 拾取 / 贴装 / 复检）、运控平台（模组 / 机械手）与相机 → ② 生成主干、挂卡槽 → ③ 标定（相机、旋转中心、手眼）→ ④ 一键调优与试跑。

## 1. 装配工位今天怎么来的

- **没有「新建工位」这条路**：`Solution` 没有 `addStation`；设备窗口的工位页（`DeviceWindow::buildStationPage`）只改已有工位；`AlignWindow::onAddWorkstation` 只加 BV 工位。装配工位只来自 `recipes/demo_assembly.json`、`src/10应用/评测/AsmBench.cpp`（手工 `generateTrunk` + `storeAssemblyDef`）和用例。
- **数据**：`AssemblyDef`（`src/01视觉内核/装配/AssemblyDef.h`）——模板、品种、拍照位置表 `vecPositions`（位置名、相机、用途、点号、安装方式、位置工位名、Mark 节点名）、平台、超限、运动输出、PLC、卡槽。存在 `StationDef::extra["assembly"]`（`storeAssemblyDef` / `assemblyDefOf`）；工位没有「种类」字段，`isAssemblyStation` 看有没有这个键。`validate` 只认模板 `guidePlace`、位置 1–16、点号 1–8，拒随动安装。
- **工艺模板**：只有一个 `guidePlaceSpecs()`（`src/01视觉内核/装配/AsmTrunk.cpp`）。引导 / 拾取 / 贴装 / 复检分开的模板都没有。
- **生成主干**：`generateTrunk(def, pOld)`、`trunkSteps` 都不看 `def`（`Q_UNUSED`），结构写死：动作 → 锁定的条件门 → 拍照 / 计算（5 步）/ 闭环 / 复检 / 标定（阶段 5）。旧主干里同名节点的参数保留；`trunkMatches` 拒结构漂移；`upgradeAssemblyTrunks` 读入时重生老主干。
- **改位置表、保留设置**：`applyPositionRows` → `applyPositionTable`——校验位置表、每台相机必须在 `Solution::cameras` 里、按需增删本工位的位置工位（`makePositionStation`：软触发、图像源 → `BvRoughLocate`「Mark」），留下的位置工位流程不动；重生主干、`syncSlotStations`、记审计，失败整份回滚。
- **卡槽**：`AsmSlot{阶段 1|4, 位置, 工具类型, 挂法 影响|只记录}`；`mountSlots` / `syncSlotStations` / `applySlotTable`（`src/01视觉内核/装配/AsmSlots.h`）。影响回复的挂进位置工位（Mark → 阶段门 → 卡槽），只记录的挂进记录工位 `<装配>·<位置>·记录`。
- **编排**：`applyAssemblyTable` / `applyAssemblySlots`（`src/10应用/AssemblyAssembler.cpp`）：在跑则拒 → 改方案 → **整份重装** → 重铺；组合根里接成 `AssemblyHooks::fnApplyTable` / `fnApplySlots`（`src/10应用/main.cpp`）。

## 2. 运控平台（模组 / 机械手）

- 存在 `AssemblyDef::platform`（`align::PlatformParam`），只收 XYD：`fromJson` 拒别的类型、`toJson` 只写 XYD。对位数学库有 UVW 的枚举（`PlatformType::X1X2Y` / `XY1Y2`），但计算流水与标定只走 XYD（`AsmPipeline.cpp`）。
- 没有机械手平台，只有 `AsmSource::Robot` 占位（Q9）；阶段板上的「机器人」按钮灰着。
- 运动输出 `AsmMotionDef{无 | 仿真 | PLC}` → `AssemblyAssembler::build` 建 `AsmSimStage` 或 `AsmPlcMotion`；没有运动输出时闭环与标定走位报配置错。

## 3. 相机绑定

- 装配工位自己不绑相机（按节拍帧跑，Q1-a）；每个位置一个位置工位、绑一台相机；记录工位用同一台；一台相机可以管几个位置。取图走 `AssemblerPositionPort::snapAndSearch`。
- 相机下拉来自 `Solution::cameras.keys()`（运行画面 → `AsmStageBoard::setCameraNames`）。发现相机：`DeviceHooks::fnEnumerate`（插件品牌 + GenICam）、设备窗口「加入方案」→ `Solution::addCamera` / `freeCameraName`。

## 4. 标定

- **装配**：动作 6（标定）跑门·标定 → `AsmCalibWalkTool` → `AsmCalibSolveTool` → `AsmCalibSaveTool`（`src/01视觉内核/装配/AsmToolsCalib.h`）；数学 `AsmCalibCore.h`（`asmCalibTargets`、12 步走位 `asmCalibWalkPlan`、`asmSolveCalibCam`），旋转中心出自 `calibrateNinePoint` / `executeRefine`。阶段板「标定」或 PLC 命令 6 启动，**要产线装好、在跑、有运动输出**。结果 `AsmCalibStore` → `recipes/assembly/<工位>/calib.json`，按相机 × 用途。
- **BV**：`AlignEngine::cmdFclb` / `cmdFcci`。
- **检测工位**：`CalibWizard` + `CalibWizardLogic`（`src/09界面/标定页/`，`CalibTable` / `CalibSolver`）→ `recipes/<工位>.calib.json`。顶栏「标定」对任何工位都开这个对话框，**装配工位也是**（不区分）。
- **手眼标定全仓没有**。

## 5. 一键调优与试跑

- **一键调优：没有。** 最接近的：`suggestModelRoi`（`src/09界面/节点设置/ModelSuggest.h`）、`ModelHealth`、`proposeLimits`（`src/07适配层/ImageSetStats.h`）、模板回测。
- **装配试跑** = `fnFire` → `AsmTriggerHub::fire`，要产线在跑（`bLineRunning`）。编辑器的「试跑一帧」（`LocalFlowRunner` + 试跑通信替身）**对装配不起作用**：主干工步用 `isProductionCall` 拒（`AsmToolsSteps.cpp`）。离线手段：仿真平台 + 虚拟场景、`fnReplay`（只重放计算工步）。

## 6. 现有的分步界面

- 全仓没有 `QWizard`。`CalibWizard` 是 `QDialog` + `QStackedWidget`；`FirstRunGuide`（`src/09界面/系统页/`）三页对话框；`ToolWizard` 是生成工具链的纯函数。
- 「①拍摄 ②位置修正 ③工具 ④判定与输出 ⑤画面与保存」只在总体计划 K2 里；代码里是 `SetupStep`「①方案 ②取图 ③流程 ④判定 ⑤输出」（`src/09界面/设置导航/SetupSteps.cpp`），步骤状态按检测工位口径算，对装配工位不准。
- 调机态的页：`RunWindow::setSetupPage` 两页（0 工作台、1 模板制作）；`placeSetupLayout` 让模板页占满，其余按工位种类摆（装配走 `placeSetupCenter`、`syncAsmInspectorTab`）。进调机态过 `guardSetupOnly`、`PermGuard`、`SolutionLock`。
- 用户 09-30 定的交互：框选、训练、掩模都在主界面就地做、不弹窗（「后面都用这种模式」）——向导宜做成调机态里的一页，不做弹窗。

## 7. 约束它的文档

- ADR：0001 / 0002 主干工步是真节点（内置工具）；0003 取图委托给位置工位；0004 一次触发跑一个动作；**0005 拍照位置数现场选（1–16），重生成保留模板并记审计**；0007 装配用阶段卡槽、不连线；**0008 标定按相机 × 用途存，标定板标定与手眼在 Q9 / Q10**；0009 口令锁挡进调机态。
- Q1：§9 把向导排在 Q2、UVW 在 Q4、机械手在 Q9、随动安装在 Q10。Q2a：Q2a-3/4（只靠平台带着对象 Mark 走来标定）、终审裁定 1（只看得见目标的相机整次标定失败）、T5（主干升级）、T11（哪些工具能进卡槽）。Q2c 设计 §1 与 T9 裁定（子页）；Q2d-R1（向导拆到 Q2e）、Q2d-R7。
- 《机器视觉探索》：§9.4 向导原文；§5.4 一键调优 = 自动阈值 + 对比度估计，排在 Q5；路线表把「引导 / 拾取 / 贴装 / 复检全流程（主干由标准工艺模板生成）」排在 Q1、Q9（拾取 / 贴装引导随机械手在 Q9）；D4（UVW 在 Q4）、D8（mm / °）、D10（主干由标准模板生成、可选工步、不自由连线）、D12（先眼在手外、TCP 文本协议）、D13（PLC → 机器人 → 现场总线）。
- `CONTEXT.md` 已有的词：装配工位、位置工位、记录工位、工艺模板、主干、工步、卡槽 / 卡槽挂法、阶段、动作、拍照位置表、安装方式、运控平台、运动输出适配器、标定走位、品种、方案保护；没有「向导」「一键调优」。

## 缺口（要新做的）

1. 新建工位的入口与钩子（如 `fnCreateAssembly`）：加一个工位、给它一个不重名的名字。
2. 拾取 / 贴装 / 复检的模板：`generateTrunk` / `trunkSteps` / `validate` 真按模板走，可选工步（D10）。
3. UVW 运动学、机械手平台（位姿输出 + 控制器适配器）、随动安装。
4. 手眼标定、装配用的标定板标定、只看得见目标的标定、认得装配工位的「标定」入口。
5. 一键调优。
6. 不开线也能试跑，向导层面的「过 / 不过」小结。
7. 向导的页面框架（调机态现在只有 0 / 1 两页；`SetupSteps` 只适合检测工位）。
8. 每次结构改动都整份重装（停线）。
9. 向导的术语与译文。
