# P2 摸底：装配 / 对位调机流程现状（2026-10-22，只读）

> P2「从零调试主线」规格的依据之一（另一份 `2026-10-22-p2-survey-inspect.md`）。子代理只读摸底，行号以 `worktree-q16-tools @ 0b977fd` 为准。
> 两套引擎：**装配工位**（Q1–Q17 新引擎，`src/01视觉内核/装配`、`src/09界面/装配`）与 **BV 复刻对位 AlignEngine**（ADR 0006 定为兼容触发源、将下线）。以装配为主，对位只作对照。

## 1. 拍照位置表

- 字段：`AsmPosition`（`src/01视觉内核/装配/AssemblyDef.h:26-38`）有名、相机、用途、点号、安装、位置工位名、`strMarkNode`（缺省 "Mark"）、标定基准位（`bCalibBase` / `axisCalibBase`）。
  - 用途：目标 0 / 对象 1 / 标定点 2 / 料 3（`AsmTypes.h:37-46`）；安装：固定 / 随动 / 眼在手上（`AsmTypes.h:51-55`）；上限 16 个位置、8 个点、2 个料 Mark（`AsmTypes.h:103-106`）。
- 校验（`AssemblyDef.cpp`）：个数 1–16（954）；点号：标定点必须 0，料 1–2，目标 / 对象 1–8（966-978）；一台相机只能一种安装，随动要 D 轴直驱、只用于 XYθ、要有对象位置（993-1021）；
  每台相机至多一个标定点、且不能只有标定点（1037-1042）；每个点恰好一个目标、一个对象（1082 起）。
- 界面：阶段板表格 `AsmPositionTable.h:31` 列 位置 / 相机 / 用途 / 点号 / 安装 / 位置工位（只读），停手 0.8 s 生效（`AsmPositionTable.cpp:291-339`）；
  向导第 1 步滑块 1–16、五列表格（`AsmWizardPage.cpp:452,468`）；标定基准位只能在第 3 步改（`AsmWizardPage.cpp:879-912`）。
- 位置 ↔ 位置工位（ADR 0003）：一个位置一个位置工位「装配·位置」（`AsmTrunk.cpp:382`），新建为「图像源 → BvRoughLocate『Mark』（未训练）」，带归属键 assemblyOwner（`AsmTrunk.cpp:386-404`）；
  拍照时每台相机只触发一次，各位置工位并行定位，图像名 = 位置名，带当前品种号（`AsmStepCore.cpp:86-99`）。
- 改表重生成：`applyPositionTable`（`AsmTrunk.cpp:406-507`）补位置工位名 → 基准位跟标定来源走 → 卡槽跟新名 → validate；删本工位拥有、新表不要的位置工位，保留的只改相机 / 触发、流程一字节不动，
  没有的新建；`generateTrunk` 重生成主干（同名节点参数保留，卡槽对齐失败整表回滚，记审计）；主干结构与位置个数无关（`AsmTrunk.h:3-4`）；之后全量重装，忙时拒（`src/10应用/AssemblyAssembler.cpp:623-641`）。
- **缺**：位置不显式记录「看哪个 Mark / 看图上哪里」（只隐含在位置工位的 Mark 节点与模板里；`markNode` 只能改 JSON，`AssemblyDef.cpp:336`）；没有「目标+对象」合并用途。
- 约束：用途 / 安装的整数值进 PLC 与方案，只能末尾追加（`AsmTypes.h:3`）；已有行改名不换位置工位（现场模板在里面）；标定按「相机/用途」存。

## 2. 「目标 = 示教 / 存下的基准」

- 装配里**没有** BenchTarget 开关、居中基准 / 虚拟目标、FAFO、目标示教。
- 事实上的「拍一次复用」：拍目标写进引擎变量 `mapTargets`，按「工位 × 品种」落盘 `recipes/assembly/<工位>/<品种>.vars.json`（`AsmVars.h:3-4,54-56`；`AsmStepCore.cpp:42-48`）；
  拍对象、计算、闭环一直复用它直到重拍；计算成功后目标、对象都不清——相当于 BV 基准目标 = 1 **且基准对象也 = 1**（BV 缺省对象每次重拍）；只有重标定作废目标 Mark（`AsmToolsCalib.cpp:617-660`）。
- 相近但不是一回事：「目标补偿」只把目标在平台坐标里整体平移 XY（`AsmVars.h:61`；`AsmPipeline.h:31-40`）；「示教」只在拾取段（动作 7，料坐标系 + 抓取位，`AsmPick.h`）。
- **缺**：validate 与计算输入都要求每个点一对目标 + 对象位置（`AssemblyDef.cpp:1082`；`AsmStepCore.cpp:363-386`），没有「只拍对象、目标取存下的基准」的位置，也没有一个位置同时当对象和基准目标。
- 对位引擎里有：`bBenchTarget` / `bBenchObject`（`src/01视觉内核/对位/配置/AlignConfig.h:165-166`，`AlignEngineAlign.cpp:236-247` 消耗）；居中基准（`AlignConfig.h:175`，`AlignEngineP2.cpp:268` runBenchCenter）；
  FAFO（`AlignEngineP2.cpp:422`、`602`）；虚拟对象示教（`AlignEngineVirtual.cpp:317` 起）。

## 3. 标定来源与模板

- 来源规则（`AsmCalibCore.cpp:23-51`）：固定 = 标定点 > 点号最小的对象；随动 / 眼在手上 = 标定点 > 点号最小的目标 > 点号最小的料；随 XY 的 D± 另取点号最小的对象（54-62）。
- **标定模板与产品模板不分开**：标定走位用来源位置的位置工位 + `strMarkNode` + 当前品种去拍（`AsmToolsCalib.cpp:343`；`AsmStepCore.cpp:92-96`）。固定相机没有标定点时，标定用的就是对象的产品 Mark；
  只有另加一行「标定点」才有独立位置工位与 Mark（模板页单列，`TemplateEntries.cpp:163-166`）。ADR 0017 否决过「一个位置挂第二个 Mark 节点」。
  对照：对位引擎分开，target / object / calib / virtualObject 各一个 MarkRef（`AlignConfig.h:100-103`，即 BV CalibModels/Pos<k>_M0）。
- `CalibMarkPatternMode`（`AlignTypes.h:159-165`）只实现 0 模板；其余在 `AlignCalib.cpp:120-129` 拒、全局二维码 `AlignPixelToPlatform.cpp:29` 拒、手动二维码 / 棋盘格只实现清零规则（81-95，供导入 BV 标定）；其余归 P6。
  装配写死 Traditional（`AsmStepCore.cpp:340`、`AsmPipeline.cpp:147/165`、`AsmMachine.cpp:40`）。
- 标定前必须先训来源 Mark：没训拍照失败、整次标定作废（`AsmToolsCalib.cpp:343-347,382`）；向导开始门 `refreshCalibGate`（`AsmWizardPage.cpp:2062-2086`）只核产线能否发、有无来源，**不核 Mark 训没训**。
- 按装配工位名存、不分品种：`<配方根>/assembly/<工位>/calib.json`，键「相机/用途」+ mount（`AsmCalibStore.h:2-6`；`AssemblyAssembler.cpp:88`）；删工位时标定目录留着，重建同名工位会读回（`AsmCreate.cpp:335`）。
  对照：对位引擎按品种存 `calib/NNN.json`（`AlignCalibRecord.h:3-12`）。
- 约束：不能加「相机/calib」键（老版本会把整份 calib.json 判坏，ADR 0017）；标定点要与这台相机生产时拍的 Mark 同高。

## 4. 向导步骤顺序

- 四步：① 选模板与平台 ② 生成主干 ③ 标定 ④ 一键调优与试跑（`AsmWizardPage.cpp:165`），不能跳步，第 2 步起要先建好工位（`AsmWizardModel.cpp:941-955`）。
- ①「下一步：生成主干」就把工位建进方案，位置工位的 Mark 都未训练（`AsmWizardPage.cpp:2016-2046`）；② 阶段板，可开关闭环段（818-856）；
  ③ 标定表、「全部开始」（动作 6）与基准位编辑，界面写明「标定没做完也能往下走」（858-934）；
  ④ 一键调优、每个位置一颗「去训练 Mark」（标定点也有，跳模板页，956、1931-1957）、拾取示教、试跑（拍目标 → 拍对象 → 计算，不动平台，2207-2211），完成要先试跑过（`AsmWizardModel.cpp:1150`）。
- **顺序倒置（现存缺陷）**：产品 Mark 训练在标定之后，而标定本身需要来源 Mark 已训练——照向导一步步走，第 3 步必然失败。Q2e 设计 §4.4 / §4.5（`docs/superpowers/specs/2026-10-11-quartz-q2e-asm-wizard-design.md:88-96`）就是这样排的。
- 约束：建好后每一步改了就生效（停手 0.8 s、整份重装，Q2e-R2）；工位名建好后锁住（R8）；标定与试跑要产线已装配并启动（2052-2060）。

## 5. 生产显示

- 网格：每个位置工位一格，装配工位与记录工位不占格（`AsmDashboardRows.cpp:395-398`；`RunWindow.cpp:657`）——按**位置**、不按相机：一台相机管两个位置就两格（同一帧、各自 Mark 结果）；
  标定点格生产时一直空；一个装配工位至多 16 格。
- 装配看板没有图像视图（`AsmDashboard.h:3-10,131-163`）：运行（单次触发 / 金标巡检 / 精度体检 / 品种）、判定、ΔX/ΔY/Δθ、拍照节拍、运动输出、当前品种模板行、残差散点 + EWMA、最近触发。
- 编辑器里点拍照工步：按用途列出位置，钉上所选位置工位最近一轮的图（`RunWindow.cpp:3147-3168`）；机台示意（AsmMachineView）另画相机视野。

## 6. 撤销

- 装配界面完全没有撤销（`src/09界面/装配` 无 QUndo）；撤销栈只在流程编辑器（`FlowCanvasModel.h:182-186,223`），每次 load 清空（`FlowCanvasModel.cpp:135`），改表全量重装连带清掉；主干节点锁定（`trunkMatches`，`AsmTrunk.cpp:340-355`）。
- 现有替代保护：停手生效前 validate；「删这一行」「删除工位」3 s 内再点一次确认（`AsmPositionTable.cpp:453-487`）；模板芯片「上膛」时点名要删的位置工位（`AsmWizardPage.h:371-373`）；
  审计「拍照位置表/<名>」记改前改后（`AsmTrunk.cpp:493-504`），另有「卡槽表」「删除装配工位」；向导模型对切模板 / 平台留记忆（`AsmWizardModel.h:201-238`）。
- 补偿、清 EWMA、清示教槽直接写盘 + 审计，不能撤（`AsmRuntime.h:87-106`）。
- 约束：删掉的位置工位连同训练好的模板流程一起从方案移除，再加回同名行新建未训练的；盘上模板文件留不留未核实。
