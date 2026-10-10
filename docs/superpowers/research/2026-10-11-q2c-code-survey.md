# Q2c 代码摸底（只读子代理 10-11 07:1x，基准 HEAD f695f3d）

> 行号会随代码变，用前核对。路径根：`src/`（下文 `xx/…` 都相对它）。

## 1. 模板设置窗口与训练

**现状：分三层组织**
- **窗口** `NodeSetupWindow`：单例 QMainWindow，没有草稿，用静态工作图；训练、掩模、ROI 交给 NodeSetupController（`09界面/节点设置/NodeSetupWindow.h:1-25`）。`open(station, node, strAction∈{"",train,editMask,editClutter,inspect,roi}, …)` 在 `:71-80`；各页面前向声明（ModelPage、区域、判定、输出、穴位、规则、TemplatePane、NodeRail）`:48-64`。入口：顶栏「模板设置」`09界面/运行画面/RunWindow.cpp:469`，左栏双击 `:298`；接线 `10应用/main.cpp:865`。
- **链条** `NodeSetupController`：不是部件，主界面与窗口共用（`09界面/节点设置/NodeSetupController.h:1-17`）。训练接口 trainCurrentNode / saveWorkingImageAsReference / bumpTrainRequest / setCurrentTemplate `:85-103`；写闸 WriteGuard `:65-69`。画面适配器 `PreviewStripSetupView.h:15-32`（窗口静态图、编辑器实时帧）。
- **主界面就地**（09-30 起不弹窗）：`09界面/编辑器/FlowEditController.cpp` onPropButton 按键名分发：`train` → trainInline，`editMask/editClutter` → beginInlineRegion；多模板先 resolveInlineTemplate、动完 syncTemplateList；双击没建模的卡片直接拖模型框。
- **多模板清单**：参数 `templates` 是 JSON 数组（`06检测工具/02形状匹配/ShapeMatchParams.cpp:153-157`）；纯逻辑 `09界面/节点设置/TemplateList.h:33,99-119`，flatOwnerIndex 防 09-25 模板互相覆盖（`:78-87`）。
- **BV 按品种模板**：参数 `products` + 编辑缓冲 `editSlot`；逻辑 `09界面/对位页/BvTemplateEdit.h:1-20`，条 `BvTemplateBar.h:1-14`，钩子 `10应用/BvTemplateWiring.h:1-20`；窗口里按品种的 BV 节点只读（`NodeSetupWindow.h:96-99`）。

**哪些节点「要训练」——三套口径并存，没有统一标记**
- 「要建模」= 规格里有 `refImage`：`09界面/节点设置/ModelSetup.h:25-41`（needsModeling）、`NodeSetupController.cpp:558-567`、`TemplateBundle.cpp:67`。命中：形状匹配、灰度匹配（`33灰度匹配/NccMatchParams.cpp:15`）、形变匹配（`34形变匹配/DeformableMatchParams.cpp:22`）、BV 粗定位（`48粗定位/BvRoughLocateParams.cpp:65`）。
- 「训练」按钮 = Button 类型 + 键名：只有形状匹配（`ShapeMatchParams.cpp:47,51-52`）与 BV 粗定位（`BvRoughLocateParams.cpp:381,385`）；灰度、形变匹配只能改 refImage 或递增 trainRequest 重训（`NccMatchTool.cpp:147-165`）。
- 差分比对：modelFile + trainFolder + 四个 Expert 档 Int 计数器（`29差分比对/VariationCompareParams.cpp:11-33`）；`09界面` 里没有 finishRequest / folderTrainRequest 的入口。
- 深度学习三个工具：只有交付包目录 `modelDir`，外部训练（`06检测工具/00公共/DlNode.h:31-34`）。
- `ToolInfo` 没有训练字段（`09界面/主题/ToolCatalog.h:40-51`）。

**训练结果存在哪**
- 参考图：`<recipes>/<assetPrefix>/<工位>/<节点>[.<模板名>].ref.png`，路径写进 refImage（`NodeSetupController.cpp:159-168,209`）；前缀随配方 assetDir（`01视觉内核/RecipeDoc.cpp:210-215`）；BV 按内容命名 `<节点>.p<k>c<j>_<MD5>.ref.png`（`NodeSetupController.cpp:178-188`）。
- 模型资产：`<stem>.gshm / .contours.hobj / .model.json`，临时文件再改名提交（`02形状匹配/ShapeMatchTool.cpp:71-149`）；`.model.json` 记建模输入摘要，判复用还是重训（`:170-256`）；参数键 refImage / modelFile / maskFile / clutterFile / trainRequest（`ShapeMatchParams.cpp:137-145`）。
- 真正建模：工位线程 applyParams，在 trainRequest 递增那一下（`NodeSetupController.cpp:221-238`）；BV 在产线帧里懒训练、按摘要缓存（`48粗定位/BvRoughLocateTool.h:35,55-58,138-139`）。
- **版本 / 回测都没有**。最接近：另存配方时整批拷资产（`01视觉内核/RecipeManager.cpp:184-282`）、图集批跑统计误判（`07适配层/BatchRunner.h:15-30`）、设置窗口「取消」逐节点回滚（`ParamSnapshots.h:1-40`）、建模前区域体检（`ModelHealth.h:22-33`）。

**要动哪里**：在 `ModelSetup.h` 旁加纯函数按规格分四种训练能力（模板 / 计数器 / 交付包 / BV 按品种），替换各处自判（`FlowEditController.cpp:2504-2511`、`NodeSetupWindow.cpp:781-815`、`:1910-1922`、`:2282-2294`）；模板制作页在 ModelPage / TemplatePane 基础上做；新文件一律走 assetPrefixOf（`RecipeDoc.h:90-101`）；版本 + 回测：重训前归档旧 `<stem>.*`（插在 `ShapeMatchTool.cpp:127-149` 提交段），回测复用 `BatchRunner::start(flow, station, entries)`（`BatchRunner.h:35-40`）。

**风险**：训练在产线工位线程里建模，大图重训拖节拍（`NodeSetupController.h:89-91`）；多模板认错「改的是哪一份」互相覆盖（`TemplateList.h:78-87`），BV 写回只认 editSlot（`BvTemplateEdit.h:16-18`）；试跑拦不住训练写资产（`07适配层/TrialComm.h:15`）；统一入口只认 `train` 键会漏灰度、形变匹配与差分比对。

## 2. 方案存读与「方案加密码」

**现状**
- 数据层 `Solution::fromJson/toJson`（`01视觉内核/Solution.cpp:153-205`）：认 version / name / stations / cameras / comm / link / assets / io / align，其余顶层键进 `extra`（`:181-182`），写出先铺 extra（`:188`）。
- 文件层 `Solution::load/save`（`:207-238`）：QFile + Truncate，**不是原子写**（`:222-223`）；对比 `RecipeDoc::save` 用 QSaveFile（`RecipeDoc.cpp:110-126`）。
- 格式分派：`flows/<流程>.flow.json`（工位 + 拓扑）与 `<配方>.recipe.json`（`{version,name,flow,recipeNo?,assetDir?,params{"工位/节点":{…}}}`）；`loadSolutionFile` 看顶层有没有 `flow` 判配方（`RecipeDoc.cpp:221-252`），`saveSolutionFile` 拓扑进流程文件、参数进配方文件（`:254-319`），`composeSolution` 以流程为底稿（`:133-208`）。
- 版本闸 `kFileFormatVersion=1`，比本程序新的拒开拒覆盖（`FileFormat.h:15-29`；`Solution.cpp:161,220`）。
- 编排 RecipeManager：注入式 loader / saver，换型前脏则先存，失败按内存快照回滚（`RecipeManager.h:38-60`、`.cpp:372-452`）；组合根 `10应用/main.cpp:1998-2018`。方案文件没有 .bak。
- 读方案的地方：GUI 启动 `main.cpp:541-562`；换型 `RunWindow.cpp:633-634,932`；配方对比读另一份 `RunWindow.cpp:864-872`；无头 `10应用/HeadlessRunner.cpp:198`；C# 宿主 `11宿主/HostCore.cpp:405-406`（直接 Solution::load）；直接读写原始 JSON：配方名片 `RecipeCatalog.cpp:14-64`、固化编号 `:126-157`、改名 `RecipeManager.cpp:335-370`、另存为 `:140-180`、写入其它配方 `09界面/运行画面/RecipePush.cpp:26-118`、诊断包 `07适配层/DiagBundle.cpp:42-52`；从机只收单工位 Flow JSON（`10应用/LinkAssembler.cpp:486-510` → `main.cpp:752-767`）；BV 导入只写不读。
- 标题写死「Quartz 运行画面」（`RunWindow.cpp:95`）；方案名在顶栏 chip（`TopBar.cpp:283-287`）与编辑器顶栏（`EditorToolBar.cpp:254`）。

**最小落点**：存 `Solution.extra["protection"]={alg:"pbkdf2-sha256",iter,salt,hash}`（往返不用改代码：整份方案里是顶层键，配方格式下随 extra 进流程文件，合成时带回，另存为也带上）；验在界面 / 组合根层：启动 `main.cpp:552` 后、换型 loader `main.cpp:1998-2006`、进调机态 `RunWindow.cpp:381`（PermGuard 之上叠「本会话已解锁」）；PBKDF2 现成 `UserStore::pbkdf2`（`08权限/UserStore.h:54-56`），在 08 层，01 内核不该依赖——挪到 00 底座或只在 08/09 层校验；改密码 / 移除保护照 Solution setter 置脏 + 审计，权限挂 `Capability::ManageRecipe`；标题两处加「（已保护）」。

**风险**：只是界面闸（JSON 明文，删键就解除）；老版本照常打开（未知键进 extra），要挡老版本只能升全局 kFileFormatVersion；无界面的读者没法问口令（无头、C# 宿主、从机、将来 PLC 远程换型）——建议「打开要密码」定义成「调机 / 编辑要密码」，生产装载不拦；真加密要改上面全部原始 JSON 读写点与多条用例；资产、装配标定、BV 运行数据、配方参数文件不在保护范围。

## 3. 条件节点与「否则」路

**现状**
- 条件算子只写 `<条件>.branch` 与 `sourceText`，配置错 ConfigError（`06检测工具/43条件/ConditionTool.cpp:50-117`）；五种写法 `ConditionParams.cpp:6-30`。
- 引擎（`01视觉内核/FlowEngine.cpp`）：门的开关按节点记——没放行或出错关门（`:851-880`），超时不算关门（`:853`），停用 = 关门（`:611-615`），条件源没跑成门自己记不适用（`:729-767`）；OR 汇合（`:548-560`）；取图、继承基准用第一个活着的前驱（`:539-542,912-920`）；不适用记 Skipped(Branch)、写 `<节点>.skipped="branch"`、转发图与基准（`:642-664`）；输出节点各支全关按严格支配点照跑（`:35-38,193-214,561-572`）；汇合后读分支数据报配置错（`:778-798`，豁免 `:27-33`）；落空：同源比较类条件分组全没放行且都没勾 allowNone，在最后一个上写 ok=false（`:448-490`）；前驱只存名字 `inst.preds[strName] = flow.predecessors(strName)`（`:186`）。
- FlowEdge 只有 strFrom / strTo（`Flow.h:36-39`）；读边只取 from / to，**边上的未知键直接丢**（`Flow.cpp:61-70`），节点的未知键进 extra；写 `:92-98`。装配主干的阶段门也是条件节点（`装配/AsmTrunk.cpp:90-101`）。

**最小改动（边加 branch 字段）**：FlowEdge 加 `strBranch`（空 = 放行支，`"else"` = 否则支），JSON 键 `branch` 只在非空时写；validate 加「else 边只能从 Condition 出」；引擎 instantiate 另存 else 前驱集，`:541,:556,:917` 三处按边判活（普通边：前驱不在 dead 也不在 closedGate；else 边：前驱不在 dead 且在 closedGate），输出支配点把门拆成放行 / 否则两个虚点，落空对带 else 边的门不补 ok=false；体检 `NodeRefCheck.cpp:634-685,849-906` 同样拆门；试跑 topologyKey（`07适配层/LocalFlowRunner.cpp:100-116`）、主从指纹（`05主从/LinkConfig.cpp:304-311`，只在有 branch 时带）、审计边键（`FlowDiff.cpp:111-134`）都要带 branch；编辑界面 `toolEdgeKind` 只拿端点名分不出哪条边——改传 FlowEdge 或加 GateElse 种类，连带布线分组、画法、工作区卡片标签、触发菜单；**会把 branch 弄丢的两处**：`DisconnectCommand::undo` 用 `FlowEdge{from,to}` 重建（`FlowCommands.cpp:108`）、剪贴板只编码 from / to（`FlowClipboard.cpp:34-37,62-66,102-106`）。不用动：流程清单不读边；换位已拒绝涉及条件节点。

**风险 / 兼容**：老方案字节与指纹不变；新方案给老程序打开时 else 边被静默当成普通门边、**语义正好反过来**——要升 kFileFormatVersion（`FileFormat.h:15-17` 的规矩）；从机只能靠指纹带 branch 报不一致。待裁定语义：条件源没跑成、门被停用时否则支走不走（MERLIC：条件为假、没写条件或工具报错时由默认发触发）。**风险更小的替代**：做一个「否则」节点类型，参数指向条件节点，规则「条件求过值且关了门才放行」——边结构、剪贴板、撤销、指纹全不动，老程序遇到未登记类型会拒装而不是静默反语义。

## 4. 跨工位触发

**现状**：检测工位之间没有「A 跑完触发 B」；触发模式五种，Comm 在装配期被拒（`01视觉内核/Station.h:12-25`）。软触发 `StationRunner::softTrigger(nPartNo)`（`StationRunner.cpp:198-217`）只认 Software / Io、在跑、没在等帧，CAS 抢位**不排队**；调用方：主从执行器 `05主从/LocalExecutor.cpp:25-38`、IO 沿 `10应用/SolutionAssembler.cpp:1140-1146`、无头、C# 宿主。按请求跑一轮 `requestRun / fireTrigger / abortRequest`（`StationRunner.h:65-114,179-193`）只有装配在用。一轮结束钩子 `setRunDoneFn` 单槽，已被装配占用（`StationRunner.h:195-203`）。插件能拿到的宿主服务：ToolContext 只有 strNode / nNodeIndex / pRun / hoBase / strError；RunContext 有 frame / pTable / pStop / pComm / pCalib / pInfer / strStation / nRunSeq / nDeadlineUs，增删字段要升 kAbiVersion（现 4）。先例 A：PLC 写 / 发送结果经 `ctx.pRun->pComm`（CommPool 注入，`SolutionAssembler.cpp:299,526`），`ICommAccess` 末尾追加 sendBytes 时没升 ABI；试跑时 pComm 换成 TrialCommAccess 一处拦住全部对外输出。先例 B：进程内内置工具（ADR 0002），工厂捕获运行时目录、按 `ctx.pRun->strStation` 查；C# 宿主没注册。

**推荐（先例 A）**：`ICommAccess` 末尾加带缺省实现的 `virtual bool triggerStation(const QString&, quint64 nPartNo, QString* pErr)`（缺省「不支持」）；装配器注入包住 CommPool 的适配器，每次按名字现查 `runner(name)`（重装会整批换工位对象）；目标在从机走 LinkAssembler 执行器；TrialCommAccess 拦下并记「本来要触发谁」；新插件「触发工位」（目标工位参数，件号取帧的 nPartNo）；加进 isMasterOnlyTool；装配期 / 体检查触发成环与目标模式。

**风险**：走先例 B 不升 ABI 但试跑拦不住、会真触发产线工位；目标在等帧时 softTrigger 返回 false 不排队——必须报 Failed；互相触发成环、自己触发自己；共用相机时给同相机其它工位也出帧；插件相机只许一条触发线程；stopAll 先停相机再停工位的窗口里戳相机违反 ICamera 契约。

## 5. 群组

**现状**：没有用户可建的群组；现成能放的位置 `Flow.extra` / `FlowNode.extra` / `StationDef.extra`（老程序原样往返）。已占用的节点 extra 键：`lockedParams`、`recipeUnset`、`outputs`、`asmTrunk / asmStage`、卡槽标记。

**加 extra 新键的影响**：引擎、体检、主从指纹、试跑 topologyKey、审计差异、流程清单、工具流程排布都不受影响；**画布同步受影响**——`structureDirty` 只摘坐标（`FlowCanvasModel.cpp:79-88,226-231`），改群组被判结构变了 → replaceFlow + 审计 + 重建运行；`replaceLayout` 只抄坐标（`Solution.cpp:391-406`）。归属：flowForApply 里流程级 extra 取草稿、已有节点 extra 取方案（`FlowCanvasModel.cpp:184,194-197`）——群组放节点 extra 会被方案那份盖回，放 `Flow.extra` 跟草稿走。改名只改边与参数引用，不改 extra 里的成员名；剪贴板编码带 extra、粘贴不用。

**要动哪里**：`Flow.extra["groups"]=[{name,members[]}]`；structureDirty 摘掉 groups，Layout 同步一并抄；改名、删节点同步 members；工具流程按组收缩成一格；工作区组卡片只露连到组外的连接（MERLIC 规则）。风险：不摘 groups 每建一次组就停线重建；成员名悬空；跨分支 / 跨逐个检测区的排布。

## 6. 新建装配工位入口与五步导航（4 步向导）

**现状**：没有「加装配工位」的入口——设备窗口只有相机 / 工位 / IO 三页，工位页只改已有工位的相机与触发（`09界面/设备页/DeviceWindow.cpp:168-171,711-735`）；装配工位只来自 `recipes/demo_assembly.json` 或评测程序手搭。可复用：`AssemblyDef`（工艺模板只有 guidePlace、平台只收 XYD、运动输出 None / Sim / Plc），`storeAssemblyDef`、`generateTrunk`（结构只由模板定）、`makePositionStation / applyPositionRows`、`applySlotTable`、编排「忙则拒 → 改方案 → 全量重装 → 运行画面重铺」（`10应用/AssemblyAssembler.cpp:262-309`，组合根 `main.cpp:1699-1738`）、界面钩子 fnFire / fnApplyTable / fnApplySlots、位置表控件；标定用动作 6 Calibrate 与主干里的门·标定 / 标定走位 / 标定求解 / 存标定；检测工位的标定向导是另一套（`09界面/标定页/CalibWizard.h:2`）；「一键调优」没有实现（Q5 / Q6）。五步导航枚举 Recipe / Image / Flow / Judge / Output，事实按检测工位口径摘取（`RunWindow.cpp:1540-1563`）。

**要动哪里**：入口——设备窗口工位页或顶栏加「加装配工位」，新钩子 `fnCreateAssembly` 走与 fnApplyTable 同一条编排（起唯一名 → StationDef + storeAssemblyDef + generateTrunk → applyPositionRows → 全量重装 → reloadStations）；向导另起 `AsmWizardStep` 纯逻辑层（不塞进 SetupStep），① 选模板 / 平台 / 相机 → 填 AssemblyDef ② 生成主干 + 阶段板卡槽 ③ fnFire(Calibrate) ④ fnFire(Full) 试跑。

**风险**：每一步全量重装（停线、整批换工位对象）；「选工艺模板」实际只有一个；平台只有 XYD；运动输出 None 时闭环对位报配置错、标定跑不起来；五步导航的事实按检测工位算，用在装配工位上不准。
