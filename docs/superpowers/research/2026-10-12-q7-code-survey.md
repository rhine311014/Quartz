# Q7 摸底：复检、补偿、引擎变量与测试夹具（2026-10-12，行号以 Q6 分支尖 6472907 为准）

前缀：K=src/01视觉内核/装配/，L=src/01视觉内核/对位/数学/，U=src/09界面/装配/，A=src/10应用/，T=src/tests/

## 1 复检（阶段 4）
- 节点 `复检`/`AsmRecheckTool`：K/AsmTrunk.h:35,52。门只看 `动作.doRecheck`（K/AsmTrunk.cpp:76-82），闭环→门的边只排顺序：全流程里闭环判 NG，复检照样跑。
- 运行 K/AsmToolsSteps.cpp:335-363：captureRole(Object, AsmShot::Recheck)（:343，覆盖引擎变量 mapObjects，K/AsmStepCore.cpp:33-37）；卡槽 NG 直接返回不算残差（:344）；computeFromVars（:349）与闭环同一套五步、**带全部补偿**、改写 axisOutput/poseProduct（AsmStepCore.cpp:206-236）；残差 res=out.out.poseProduct（:351）；判 |d|≤tol（:358-361），超了 RecheckOutOfTol（=11，K/AsmTypes.h:60），状态 Ok、ok 假；tolX/Y/D 读工具实例 m_params（:312-320）。
- 符号：原始 P = 目标 − 对象，平台坐标（L/AlignSolve.h:10,189）；输出 P = 原始 × s（L/AlignOutput.h:6-7），s=def.platform.sign 缺省 (+1,−1,−1)（L/AlignTypes.h:78-82）；BV 标准方向 X 右 Y 下 D 顺时针（AlignTypes.h:66）。所以复检 dX/dY/dD 既不是平台系也不是「实际−理想」：E = −s⊙P_out，缺省 (−dX,+dY,+dD)。原始 P 只在 AsmSolved 里，computeFromVars 不交出（:221-233）。刚体路径以对象质心为转心（AlignSolve.h:168）。
- 记录：结果表 `复检.dX/dY/dD/ok/err`；引擎变量 bHasResidual/poseResidual（K/AsmVars.h:46-47）；中枢 AsmCompletion.poseDev（K/AsmTriggerHub.cpp:281-283）进 m_vecResiduals（:349-353，只收 bOk，50 个，内存，不分品种，重装清）；看板 AsmStatusView::vecResiduals（U/AssemblyHooks.h:38；A/main.cpp:1704）→ 散点 AsmResidualScatter（U/AsmDashboard.cpp:72-140，画 P_out），占位文字 :318；卡片 U/AsmBoardRows.cpp:199-205；PLC 结果块 B+26..31 写 poseDev（K/AsmPlcCodec.h:21）——改复检字段含义会改 PLC 输出。复检没有追踪子步（闭环有 noteSub，AsmToolsSteps.cpp:208-210）。

## 2 现有补偿
- AsmCompSettings（K/AsmPipeline.h:28-41），pipelineSettingsOf 填（K/AsmStepCore.cpp:156-196）：开关与坐标系取「补偿」节点参数镜像；量取引擎变量 vecOffsetGroups[25]/baseOffset/targetOffset（AsmVars.h:40-42）。
- 应用 asmCompensate（K/AsmPipeline.cpp:173-241）：对象侧 N=2…5 走 BV applyOffsetCompensation（补后角度清 0），N=1/6…8 走 compensateFreePoints（:60-92），产品落在「目标−补偿」（L/AlignOffset.h:11）；目标侧⑤ vTarget（:231-238）平台系平移无角度，对象落在「目标+vTarget」，与对象侧反号。
- 用到补偿的：计算动作补偿工步（K/AsmToolsCompute.cpp:141-161）、闭环与复检（computeFromVars）、重放（K/AsmReplay.cpp:300-316，用此刻引擎变量）。
- vFitOffset / 反向开关：装配 outputContextOf 不设（AsmPipeline.cpp:47-52）恒 0；FOFS 只在 BV AlignEngine（对位/引擎/AlignEngine.h:253）。
- 手改补偿量：AsmRuntime::setOffset（K/AsmRuntime.cpp:276-312，审计、立即落盘）← fnSetOffset（A/main.cpp:1813）← 检查器补偿量表（U/AsmInspector.cpp:319-414）。

## 3 工位×品种持久化与标定
- AsmVarsStore（K/AsmVars.h:61-89），文件 recipes/assembly/<asmSafeDirName(工位)>/<品种>.vars.json（A/AssemblyAssembler.cpp:80-81；AsmVars.cpp:285-293），version 2；认识的键表 AsmVars.cpp:185-187，其余进 extra 原样往返。
- 落盘：finishRun 变量改过才存（AsmRuntime.cpp:223-229）；setOffset 立即存；selectProduct 先存旧再读新（:81-113）；beforeTeardown 不存。StationRunner 先 notifyRunDone 后 deliverReply（StationRunner.cpp:543,548）：中枢 onReply 里改的变量要自己落盘。
- 重装：build 新建运行时、open() 读当前品种（AssemblyAssembler.cpp:187-194）；变量文件保留，残差环、追踪环新开。
- 标定：按工位存不分品种（K/AsmCalibStore.h:2-6），带 AsmCalibExtra::nTsMs（:21-27）；唯一提交点 AsmCalibSaveTool::run（K/AsmToolsCalib.cpp:376-438），已在 vars().update 里作废目标 Mark（:413-428）后落盘、审计；没有回调与修订号，外部只能听中枢 eAction==Calibrate && bOk；那里只能改当前品种的变量，其它品种靠 nTsMs 读入时判失效。

## 4 主干与参数
- 19 个节点 K/AsmTrunk.cpp:49-73；阶段 4 叫「贴后质检与自补偿」（AsmTrunk.h:81）。
- ParamSpec（01视觉内核/abi/ParamSpec.h:20），intSpec/dblSpec/boolSpec/enumSpec（K/AsmToolHelpers.h:35-98）；补偿节点规格 AsmToolsCompute.cpp:96-125。
- 加新键向后兼容：重生成主干保留同名节点参数（AsmTrunk.cpp:236-243）。镜像：装配器整份灌入，改参经监听逐键跟上（AssemblyAssembler.cpp:157-162,194）→ rt.nodeParams()。
- 界面：改参 09界面/运行画面/PropertyPanel.cpp；阶段板 nodeActivated（U/AsmStageBoard.cpp:617）；检查器参数差别（U/AsmInspector.cpp:219-223）。
- 另一路放 AssemblyDef：先例 AsmSections（K/AssemblyDef.h:82-85），JSON 只在关掉时写（AssemblyDef.cpp:489-491），改动走 applyAssemblyDef 全量重装。

## 5 测试
- 复检：T/TestAsmLoop.cpp「Q1-9 全流程:」:21、「Q1-9 复检:」:115（只比绝对值）；T/TestAsmAssembler.cpp「Q1-11 图像级全流程:」:51；T/TestAsmTrigger.cpp「Q1-7 中枢: 全流程取…」:249、「Q3-T1 中枢残差环」:732；T/TestAsmCalib.cpp「Q2a-T5 标定动作:」:291,350。
- 补偿：T/TestAsmPipeline.cpp「Q2a-T2 …」:317-472；T/TestAsmVsAlignEngine.cpp:117（功能关着结果逐位不变）；T/TestAsmVars.cpp:104,209,594；T/TestAsmReplay.cpp:73。
- 夹具：AsmImageRig 不适合收敛用例（场景只在平台到位时重画，复检那一帧与闭环最后一帧同一张图）；AsmStepRig（T/AsmTestSupport.h:284-389）更合适，AsmScenePort::setPoseFn（:196）按请求时刻位姿算 Mark 可注入 d；认出复检那一拍：挂 Affect 卡槽（请求带拍照阶段，AsmStepCore.cpp:77-81）或「计算 → setAxis(A+d) → 复检」序列。

## 插入点
1. asmCompensate 加第⑥步（AsmPipeline.cpp:238 之后），AsmCompSettings 加字段、pipelineSettingsOf 从 AsmVarsData 填：唯一汇合点（计算、闭环、重放、胶囊全带上）；缺点：复检也走这条路，不剔掉 B 则 E 恒等于 d、B 线性发散；重放因 B 更新不再等于在线；目标侧没有旋转补偿，θ 要新写。
2. pipelineSettingsOf 里折进 vTarget（AsmStepCore.cpp:174-175）：改动最小；没有 θ，和人工目标补偿语义 / 界面混在一起。
3. 求解后改 P/A：转心不同 A 要重算，违背「求解前施加」，不推荐。
- 更新 B：(a) AsmRecheckTool::run 判完容差后（能读 ctx.table() 的「闭环对位.ok」、记追踪子步、本轮 finishRun 落盘）；(b) 中枢 onReply（同散点 bOk 口径，但要自己落盘、只拿得到 P_out）。
- 收敛的坑：经典 EWMA (1−λ)B+λE 配已补偿后的残差收敛到 d/2；增量写法 B+λE 必须配不含 B 的残差（即复检测的是「实际 − 理想」本身），否则发散。
