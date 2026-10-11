# Q2d 代码摸底（只读子代理 10-11 12:0x，基准 HEAD 6c828f2）

结论：今天没有「否则」路、没有工位触发工位、没有节点群组、没有新建装配工位的入口、全仓没有 QWizard。
早先的 `docs/superpowers/research/2026-10-11-q2c-code-survey.md` §3–§6 已给出做法；其中行号有两处过时：DisconnectCommand::undo 现在 `FlowCommands.cpp:114`，checkGates 现在 `NodeRefCheck.cpp:814`。下面行号都对过当时的文件。

## 1. 条件 / 触发

**条件节点是唯一的条件机制**（skipIf / enableIf / runIf 全仓为零）。
- `src/06检测工具/43条件/ConditionTool.h:9` — ConditionTool（typeName "Condition"）只写 `<节点>.branch` 与 `sourceText`，不写 ok；门后哪些跑由引擎定
- `ConditionTool.cpp:50-118` — run() 先写 branch=false；Always 直接放行；比较类按「节点.字段」取第 index 个值；配错 ConfigError
- `ConditionParams.h:12` — `enum class ConditionOp { Always, IsTrue, IsFalse, Equals, NotEquals }`；`ConditionParams.cpp:6-10,17-60,74-80` 参数键 op / source / index(1–64) / value / allowNone
- `src/01视觉内核/abi/CheckItem.h:19-24` — 保留字段 skipped / branch；`kSkipBranch="branch"`、`kSkipNoInstance="noinstance"`
- `abi/ResultTable.h:61,67,73` — isBranchSkipped / skipMarkerOf / noInstanceSourceOf（判定、PLC 写、发送结果、计算据此当不参与或发中性值）
- `装配/AsmTrunk.cpp:76-82` — 装配主干的门也是 Condition（isTrue，source=`动作.doX`，allowNone=true）

**字段与 JSON**
- `Flow.h:19-34` FlowNode{strName,strType,params,dPosX,dPosY,bEnabled,extra}；`:16` 节点 extra 键 lockedParams（Solution.cpp:268,314 据此拒改）
- `Flow.h:36-39` FlowEdge{strFrom,strTo}——边没有种类（数据 / 触发 / 门是同一种边）
- `Flow.cpp:11-20,55,61-70,88,92-98` — 键 nodes/edges/name/type/params/pos{x,y}/enabled（false 才写）；**边上未知键读入即丢**；节点与流程级未知键进 extra
- `Station.h:14,43-56` StationDef 只有 trigger.{mode,timeoutMs,activation,delayUs,ioDevice,ioLine,ioEdge}（Station.cpp:56-83,164-176）；没有「被谁触发」
- `RecipeDoc.cpp:133,221,254` — 参数进 .recipe.json，边进 flows/*.flow.json

**运行时跳过**（`FlowEngine.cpp`）
- `:25-44` kConditionType、readsBranchSafely（判定 / 条件 / PLC 写 / 发送结果 / 计算豁免）、isOutputType、gateUsesSource
- `:164-214` instantiate：`inst.preds[n]=flow.predecessors(n)`（:186）；输出节点严格支配点（:193-214）
- `:237,246,373-376` FlowRun、GateGroup（同源条件组判落空）、m_setDead / m_setClosedGate
- `:511-523` processNode 出口顺序：停用或只跑别的 → 不适用 → 没有可测 → 停机 → 截止 → 条件源没跑成 → 真跑
- `:526-574` resolveNode 或汇合：每个前驱都不适用或都是关着的门才跳过（:548-560）；strFirstLive（:539-542）；输出节点看支配点（:564-572）
- `:576-640` exitDisabledOrOther：Skipped(Disabled)；停用的门算关门（:611-615）；停用的判定写 ok=false
- `:642-668` exitDead：Skipped(Branch)，写 `<节点>.skipped=["branch"]`（:651），转发图、继承基准
- `:729-768` exitGateSourceNotRun：条件源这一件没跑成 / 被跳过 → 门自己记不适用
- `:851-880` 门跑完：Ok 且 branch 假 → 关门；出错也关门；超时不算关门；落空在 afterNode（:473-490）补 ok=false
- `:778-798` 汇合后读了不适用节点的数据 → ConfigError
- `SkipReason.h:9-17,23` SkipReason{None,Disabled,OnlyOther,Branch,NoInstance}、skipIsPerPart

**跳过怎么进结果**
- `DisplayPack.h:26-50,55` NodeBrief（skipReason；nGate 0/1/2；strGateValue）、skippedButNg（StationRunner.cpp:468,483）
- `10应用/存储/RecordStore.cpp:89,268-276,373` skipsJson → runs.skips；导出 RecordExport.cpp:77,168
- `09界面/编辑器/FlowListRows.cpp:79-97` 状态词；门显示「放行 / 不放行 / 落空」
- `09界面/工具流程/ToolFlowGeometry.cpp:406-411` toolNotExecuted（本轮没执行）
- `09界面/编辑器/FlowCanvas.cpp:359-361` 旧画布把通向不适用节点的入线画成点线

**加 else 边要一起改的边结构副本**
- `NodeRefCheck.cpp:634,814`（支配集、checkGates；问题码 NodeRefCheck.h:85-89）
- `FlowDiff.cpp:111` 审计边键 from→to；`07适配层/LocalFlowRunner.cpp:100` topologyKey；`05主从/LinkConfig.cpp:305-312` 主从指纹
- `09界面/编辑器/FlowClipboard.cpp:34-36,62-64` 剪贴板只编码 from/to；`FlowCommands.cpp:114` DisconnectCommand::undo 用 FlowEdge{from,to} 重建
- `FileFormat.h:17` kFileFormatVersion=1；`FlowReorder.cpp:30-35` 上 / 下移涉及 Condition 一律拒

**跨工位触发**：没有 A 跑完触发 B，也没有跨流程触发。外部 → 工位的路：
- `StationRunner.h:161,187-193,200-203` softTrigger(nPartNo)、requestRun / fireTrigger / abortRequest、setNodeStartFn / setRunDoneFn（各一个槽，装配已占：AssemblyAssembler.cpp:209-210）
- `StationRunner.cpp:198-217` softTrigger 只认 Software / Io；CAS 抢等帧位（:211），**不排队**
- `abi/Frame.h:9` TriggerSource{Continuous,Hardware,Software,Comm}；Comm 模式在 Solution.cpp:563 被拒
- `10应用/LinkAssembler.cpp:434-447` 主从每件扇出 IStationExecutor::trigger（IStationExecutor.h:48 → LocalExecutor.cpp:25-38 → softTrigger）
- `10应用/SolutionAssembler.cpp:1139-1146` IO 沿触发一组工位；SolutionAssembler.h:183 triggerCamera（共用相机一帧给多站）
- `装配/AsmTriggerHub.h:41-90` 装配触发中枢（只管单个装配工位）
- `abi/ICommAccess.h:10-21` 插件拿到的宿主服务里没有「触发工位」；RunContext.h:10-22；kAbiVersion=4

## 2. 群组 / 工具流程 / 工作区
- `09界面/工具流程/ToolFlowView.h:35-100` 只读视图，写动作只发信号（insert/rename/delete/enable/move/runTo/runOnly/undoRedo）；单选 m_strSelected
- `ToolFlowView.cpp:472-477` relayout = toolFlowLayout → routeToolFlow → toolFlowBounds；setFlow（:386）同一份流程不重排
- `ToolFlowGeometry.cpp:102-195` toolFlowLayout：行 = 最长路分层（:117-125）；行内顺序重心上下各扫两遍（:128-155）；横向取前驱平均、spreadKeepOrder（:156-173）；顺序在 ToolFlowLayout.lstOrder（ToolFlowGeometry.h:32-38）
- `ToolFlowGeometry.cpp:197-215` toolEdgeKind：源是 Condition → Gate；目标引用参数读源 / 源是目标基准首前驱 → Data；其余 → Trigger
- `ToolFlowGeometry.cpp:225-375` routeToolFlow 直角折线；数据线底边中点出，触发与门线底边 3/4 处出（:254-255）
- `ToolFlowView.cpp:142-189` paintEvent：先线后框；门线橙、其余灰、选中蓝；**非 Data 线一律 DashLine**（:164）；源端小圆点，门实心标「条件」，触发空心（:173-184）
- `ToolFlowView.cpp:191-262` drawBox：Condition 六边形（hexagonPath :41）；本轮没执行 BDiagPattern 斜纹（:210-214）；停用写「已停用」
- 缺：没执行工具的入线不画点线；没有「否则」边种类；没有群组画法
- `ToolFlowView.cpp:79-113,545-583` 点选、F2 / Del、右键菜单（插入 ▸ 类别、重命名 / 删除 / 停用 / 上移 / 下移 / 运行到此 / 只跑这一个）
- `ToolWorkspace.h:31-74` 右栏只发信号（connect/disconnect/valueEdited/triggerAdd/triggerRemove/nodeActivated/delete）
- `ToolWorkspace.cpp:271-278,454` 输出触发页签「默认 触发器 ⚡」，条件节点改写「条件 ⚡」——只是标签，没有默认 / 否则语义
- `ToolWorkspaceRows.h:57-81,103` WsCard、WsModel（vecTrigIn / vecTrigOut、bCondition）、buildWorkspace
- `ToolConnect.h:21-27,57,66` planToolInsert、triggerSources（候选不含条件节点）、edgeDropsAfterDisconnect
- `FlowEditController.cpp:320-338` 工具流程点选 → m_pCanvas->selectNode（藏着的 FlowCanvas 是选中的唯一来源）；改结构先过 refuseIfStructLocked（:1669）
- `FlowEditController.cpp:351-376` 工作区接线 → connectParam / disconnectParam / setParamValue / addTrigger / removeTrigger
- `FlowEditController.cpp:1397-1429` insertTool（beginMacro → addNodeAt + connectWithBind → endMacro；失败整宏 undo 再 dropRedoTail :2136）
- `FlowEditController.cpp:1431,1506,1553,1568` connectParam（宏 :1468-1491）、disconnectParam（:1531-1537）、addTrigger、removeTrigger（拒删 Data 与门边 :1572-1577）
- `FlowEditController.cpp:1332-1353` undoRedo → rebuildScene → refreshFlowList → scheduleSync
- `FlowEditController.cpp:2052-2105` 工具流程画 m_model.effectiveFlow()（草稿拓扑 + 方案参数）+ 上次结果
- `FlowEditController.cpp:2124-2244` scheduleSync（0 ms）→ applyTopology：只挪位置 → replaceLayout；结构变 → 权限 + 校验 → flowForApply → Solution::replaceFlow（Solution.cpp:374）
- `FlowCanvas.cpp:927,1515,1530,1535,1558,1608,1629,1649` 改草稿入口：addNodeAt / deleteNode / promptRename / 停用 / reorderInChain / connectWithBind / connectPlain / disconnectEdge
- `FlowCanvasModel.h:105-135,183-185,214` 草稿模型、pushCommand / undoStack（装载时清空 FlowCanvasModel.cpp:135）
- `FlowCommands.h:33-223` 12 个撤销命令（按原下标还原）

**群组**：没有（Flow / FlowNode / StationDef / Solution / 编辑器 / 工具流程 grep 为零）
- `Flow.h:47` Flow::extra 原样往返且跟草稿走（FlowCanvasModel.cpp:184）；FlowNode::extra 会被方案那份盖回（:194-197）
- `FlowCanvasModel.cpp:79-88,226-231` structureDirty 只摘坐标，改 extra 被判结构变 → replaceFlow + 审计 + 重建运行；replaceLayout 只抄坐标（Solution.cpp:391-406）
- 类群组先例：逐个检测区（InstanceRegions.h:60-74，旧画布虚线外框 FlowCanvas.cpp:151）、GateGroup、asmTrunk / asmStage / asmSlot
- `RunWindow.cpp:1739-1810` placeSetupLayout：检测工位走两栏（:1780-1794）

## 3. 新建装配工位 4 步向导
- 没有入口；装配工位只来自 recipes/demo_assembly.json、AsmBench.cpp:213-217、用例台架。DeviceWindow.cpp:711 只改已有工位；AlignWindow.h:105「添加工位」只加 BV 工位
- `装配/AssemblyDef.h:21-29` AsmPosition{strName,strCamera,eRole,nPoint,eMount,strStation,strMarkNode="Mark"}
- `AssemblyDef.h:81-113` AssemblyDef{strTemplate="guidePlace",lstProducts,nProduct,vecPositions,platform,limits,motion,plc,vecSlots}；storeAssemblyDef → StationDef.extra["assembly"]
- `AssemblyDef.cpp:333-404` validate：模板只认 guidePlace（:335）；位置 1–16（:351）；点号 1–8（:363）；随动拒绝（Q10）；每点恰一目标 + 一对象（:378-397）；平台只认 XYD（:237）
- `AsmTypes.h:9-45,77-78` AsmAction（拍目标 / 拍对象 / 计算 / 复检 / 全流程 / Calibrate=6）；AsmSource::Robot 留 Q9；AsmMotionKind{None,Sim,Plc}（没有模组 / 机械手平台类型）；kAsmMaxPositions=16
- `AsmTrunk.cpp:49-73` 只有一个工艺模板（引导贴装）；阶段 1–4 来料预检 / 核心装配引导 / 机构动作与安全互锁 / 贴后质检，5 标定（AsmTrunk.h:59-79）
- `AsmTrunk.cpp:182-226` generateTrunk(def,pOld)：结构只由模板定（Q_UNUSED(def)），门整体锁、拍照工步锁用途
- `AsmTrunk.cpp:289-307` makePositionStation：软触发、一台相机、图像源 → BvRoughLocate「Mark」（未训练）、extra 标 assemblyOwner
- `AsmTrunk.cpp:276,309` applyPositionRows → applyPositionTable：校验、相机必须在 Solution::cameras（:344）、增删位置工位、重生成主干、记审计
- `AsmSlots.h:37,58,61` mountSlots / syncSlotStations / applySlotTable
- `10应用/AssemblyAssembler.cpp:262-309` applyAssemblyTable / applyAssemblySlots：在跑则拒 → 改方案 → fnReassemble 全量重装 → fnAfter 重铺（AssemblyAssembler.h:96）
- `10应用/main.cpp:1656-1802` AssemblyHooks 接线（fnFire :1658、fnApplyTable :1756、fnApplySlots :1776）；AssemblyHooks.h:40
- `09界面/装配/AsmPositionTable.h:25-62` 位置表控件（1–16 行，停手 0.8 s 自动应用）；阶段板 AsmStageBoard.h:38-90，动作条含「标定」（AsmStageBoard.cpp:321）
- 标定：`09界面/标定页/CalibWizard.h:33`（检测工位标定向导，QDialog + QStackedWidget 五步，goTo CalibWizard.cpp:330）；顶栏「标定」RunWindow.cpp:452-464 → main.cpp:1497-1520，**不区分装配工位**；CalibSolver.h:135-168；装配标定 = 动作 6 跑主干标定段（AsmToolsCalib.h:13,25,37；AsmCalibCore.h:51,71,88；AsmCalibStore.h:29 → recipes/assembly/<工位>/calib.json）
- 一键调优全仓没有；试跑 = fnFire(AsmAction::Full)
- 五步导航：`09界面/设置导航/SetupSteps.h:19-26` SetupStep{Recipe,Image,Flow,Judge,Output}，标题「① 方案 ② 取图 ③ 流程 ④ 判定 ⑤ 输出」（SetupSteps.cpp:27-33）；SetupNavigator.h:18-40；RunWindow.cpp:408-411,1670,1828,1849 切步；refreshSetupFacts 按检测工位口径算
- 整页先例：RunWindow::setSetupPage（0 工作台 / 1 模板制作，RunWindow.cpp:1184,1747-1765；RunWindow.h:119；TopBar.h:79-82）
- QWizard 0 处；最近的分步界面 CalibWizard、FirstRunGuide.h:22；ToolWizard.h 是纯函数

## 测试
- 条件 / 触发：TestCondSkip、TestCondition、TestNodeRefCheck、TestFlowEngine、TestFlow、TestFlowDiff、TestLocalFlowRunner、TestFlowReorder、TestFlowListRows、TestNodeRunState、TestRecordStore、TestRecordExport、TestStationRunner、TestStationRunnerRequest、TestTriggerWiring、TestIoAssembly、TestAsmTrigger、TestLinkConfig
- 群组 / 工具流程：TestToolFlowGeometry、TestToolConnect、TestToolWorkspaceRows、TestToolFlowUi（子进程场景 edit / flow / workspace / fixes）、TestFlowCommands、TestFlowCanvasModel、TestFlowClipboard、TestSolutionReplaceFlow、TestInstanceRegions
- 向导：TestAsmDef、TestAsmTrunk、TestAsmSlots、TestAsmCalib、TestAsmAssembler（:148 改表的组合根那一跳）、TestAsmBoardRows、TestAsmEngine、TestAsmUi、TestCalibWizardLogic、TestCalibSolver、TestSetupSteps、TestToolWizard
- 子进程界面台架 `src/tests/TestAsmUi.cpp`：expect :120,127；pump :134；pumpUntil :144；auditCount :167；AsmUiRig :178-370（真后端 + 真界面，AssemblyHooks 照组合根接 :270-347；selectStation :358、enterSetup :366）；场景 `int scenarioXxx()` :372…1269；runAsmUiChildProcess :1376（QProcess `--asm-ui-child <场景> <临时根>`，offscreen，120 s）；runAsmUiChild :1401（隔离设置 / 主题 / 路径，审计收集器，工程师登录）；分派 :1432-1443；TEST_CASE :1449-；TestMain.cpp:52-55,63-64 在 doctest 前拦 `--asm-ui-child` / `--toolflow-ui-child`；TestToolFlowUi.cpp 同一模式（:88 ToolUiRig，:572 runToolFlowUiChild，:595-598）。新测试文件加进 `src/tests/CMakeLists.txt:20`
