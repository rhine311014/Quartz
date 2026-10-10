# Q2 调研：检测工位编辑器结构（为 MERLIC 两栏改版）

> 只读子代理 10-11 调研原文（分支 worktree-q2-align-bface，基于 main 50e0ad3）。行号会随代码变，用前核对。

## Quartz 检测工位编辑器调研：为 MERLIC 两栏改版做准备

**总判断**：最省事的切法是这样的。控制器、模型、撤销命令、属性面板、工具库都原样保留；给 FlowCanvas 加一个"只读自动布局"模式，当「工具流程」用；新写「工具工作区」和几个纯逻辑函数。不建议另写一套流程视图，因为删节点回绑、改名守卫这些业务逻辑长在画布里，另写就得先把它们搬出来。

**文件位置**：正文只写「文件名:行号」，文件名在仓库里不重名。
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\09界面\编辑器\`：FlowEditController、FlowCanvas、FlowCanvasModel、FlowCommands、FlowListView、FlowListRows、ToolBox、EditorToolBar、PreviewStrip、FieldPicker、FieldPickerDialog、ImageBinding、NodeItem、WireItem、RunSummary
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\09界面\运行画面\`：RunWindow、PropertyPanel、PropertyModel
- `E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\01视觉内核\`：Flow、FlowEngine、NodeRefs、NodeRefCheck、SkipReason、DisplayPack、Solution、Station、StationRunner、abi\ParamSpec.h、abi\FieldDesc.h、装配\AsmTriggerHub.h
- 其它：`E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\06检测工具\43条件\ConditionParams.cpp`、`E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\07适配层\LocalFlowRunner.h`、`E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\09界面\装配\AsmStageBoard.h`、`E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\10应用\AssemblerPositionPort.h`
- 已有的方向决定：`E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\docs\adr\0007-inspection-stations-wire-free-merlic.md`

### 1. 编辑区由哪些类组成

**结论**：FlowEditController 是一个不显示自己的 QWidget 控制器，持有全部部件和草稿逻辑。RunWindow 在启动时接管其中 5 个部件，摆进 12×8 网格，只负责摆放。

- **谁持有谁**（FlowEditController.h:378-388、418、458-471）：
  - `FlowCanvasModel m_model`，值成员，里面带 QUndoStack；
  - 部件：EditorToolBar、ToolBox、FlowListView、FlowCanvas、PreviewStrip、PropertyPanel、NodeResultView、`QTabWidget m_pPropsTabs`；
  - LocalFlowRunner，以及就地框选用的 NodeSetupController；
  - 三个计时器：同步 0 ms、运行跟上 1.5 s、改参自动重跑 300 ms。
- **各自职责**：
  - FlowCanvas（QGraphicsView，FlowCanvas.h:36）是场景层，写动作都经模型和命令。但连线绑图、删节点回绑、删线改绑、上下移、改名守卫、复制粘贴这些业务也写在它里面（.h:147-169）。
  - FlowCanvasModel（FlowCanvasModel.h:54）是草稿：拓扑、坐标、撤销栈、改名映射。
  - FlowListView（FlowListView.h:17）是按拓扑序排的四列表，只发信号。
  - ToolBox（ToolBox.h:26）是分类树加搜索框，**没有任何信号**，只能靠 MIME `FlowCanvas::kMimeToolType` 拖进画布。
  - EditorToolBar 发 stationChanged / addToolClicked / trialRunClicked / saveClicked（EditorToolBar.h:97-105）。
  - PropertyPanel 发 paramCommitted / buttonPressed / roiEditRequested（PropertyPanel.h:78-84）。
- **信号接线**（FlowEditController.cpp）：
  - 画布 modelChanged → scheduleSync + refreshFlowList（249-253）；
  - nodeSelected → onNodeSelected → showNodeIfApplied（256、1625）；
  - 画布与清单双向同步选中（273-274）；
  - 清单的删除、改名、停用、上下移都先过锁再转给画布（281-307）；
  - LocalFlowRunner::finished → onLocalRunFinished（404）。
  - 注意：`currentNode()` 返回的就是画布的单选（659-662）。
- **RunWindow 怎么摆**：
  - `setFlowEditor` 拿走 5 个部件，只 reparent 一次（RunWindow.cpp:1015-1046）。`setPanelsDetached(true)` 把流程清单装进右栏第三页（FlowEditController.cpp:668-688）。
  - `applyPanels` 的调机态分支（RunWindow.cpp:1156-1241）：
    - 左 2 列：判定块、五步导航、工具目录；
    - 中 7 列：编辑器顶栏，下面由 `placeSetupCenter` 摆预览 4 行、画布 3 行；装配工位换成阶段板和工步追踪（1558-1585）；
    - 右 3 列通高：「参数｜结果｜流程」；第 ②④ 步换成步骤面板（`placeSetupRightColumn`，1587-1603）。

### 2. 流程数据模型

**结论**：连线只定执行顺序，外加几条隐式通道。显式数据全是参数里的「节点.字段」文本。ParamSpec 没有"引用"这种类型，靠一张登记表来认。

- **结构**（Flow.h:19-60）：
  - FlowNode{strName, strType, params, dPosX/Y, bEnabled, extra}，FlowEdge{strFrom, strTo}；
  - `predecessors()` 按 edges 的顺序返回；
  - `static QStringList topoOrder(const Flow&, QString*)`：Kahn 算法，同层按名字字典序，成环返回空（Flow.cpp:160-188）。
- **哪些参数是引用**：
  - ParamType 只有 Bool/Int/Double/Text/Enum/Button/Roi/File/Folder（abi\ParamSpec.h:32），引用参数都是 Text。
  - 由 `nodeRefSlots()` 登记（NodeRefs.cpp:133-161）：
    - imageFrom、imageFromB：FieldRefList，所有算子都有；
    - nodeA、nodeB：BareName；
    - Judge.useNodes：NameList；
    - Judge.ruleNLeft/Right 和 Condition.source：FieldRef；
    - 另有 SendResult.template、PlcWrite.rows、Calc.rules。
  - 解析和改写用 refsIn、rewriteNodeRefs、referencedTargets（NodeRefs.h:52-102）。
- **连线和数据的关系**：
  - 引用目标如果不是祖先，体检报 RunsLater 或 Unordered（NodeRefCheck.cpp:234-243）。也就是说，要读谁的数据就得连线。
  - 隐式通道都沿"第一个没被跳过的前驱"走：
    - 基准 base（FlowEngine.cpp:539-542、807-808）；
    - 被跳过节点的图转发（:73）；
    - 条件门控的传播（:548-573）。
  - 所以前驱的先后顺序有语义，ReplaceEdgeCommand 就是为了原位换边保顺序（FlowCommands.h:112）。

### 3. 「选…」的候选怎么算

**结论**：候选是"沿连线能走到的全部祖先"乘以"算子声明的输出字段"，再按"这个参数要什么"过滤。类型来自 FieldDesc 声明，不来自 ResultTable。

- **入口**（PropertyPanel.cpp:575-623）：`pickerFormatOf` 返回 ≥0 的参数画成「文本框 + 选…」。它排除 imageFrom 和 PLC 表（FieldPicker.cpp:136-151）。流程取方案里正在跑的那份，编辑器故意不注入草稿（FlowEditController.cpp:115-119）。
- **算法**：
  - `upstreamNodes(flow, node)`（FieldPicker.cpp:18-44）：沿入边反向广度优先找全部祖先，按拓扑序排。
  - `fieldCandidates(flow, registry, node, RefNeed)`（:95-121）：给每个祖先临时建一个实例问 `outputFields()`，再用 `fieldFits` 筛。
- **类型从哪来**：
  - FieldDesc{strName, strDisplay, nType, strUnit, nElemType, strAxis}（abi\FieldDesc.h:5-18）。
  - `fieldKindOf` 把 nType 为 Unknown 且名叫 base 的判为坐标系（Frame），其余 Unknown 判为图像（NodeRefCheck.cpp:912-924）。
  - RefNeed 有七种，`refNeedOf`/`fieldFits` 和体检用同一个判据（NodeRefCheck.h:45-57）。
- **弹窗**：`pickNodeRef(...)`（FieldPickerDialog.h:23-25），值那一列取上次试跑的数。
- **输入图例外**：输入图走下拉框，候选是本工位**所有**出图节点，不限上游（PropertyModel.cpp:151-185）。

### 4. 条件节点与条件跳过

**结论**：条件节点只写 branch，谁不跑由引擎沿连线传播。跳过的节点记 Skipped + Branch，界面写「不适用」并把入边画成点线。检测工位目前没有跨流程触发。

- **参数**（ConditionParams.cpp:17-60）：
  - op ∈ {always, isTrue, isFalse, equals, notEquals}；
  - source：「节点.字段」；
  - index：1-64；
  - value：比较值；
  - allowNone：专家档，「落空也算合格」。
- **引擎语义**（FlowEngine.h:106-114；FlowEngine.cpp:548-573、611-615、642-657）：
  - 节点有前驱，且每个前驱都"不适用"或是"关着的门"，它就不适用（OR 汇合）。
  - 门关的原因：没放行、出错、被停用。
  - 不适用的节点写 `<节点>.skipped="branch"`，照样转发图、继承基准。
  - 输出节点看严格支配点。
- **显示**：
  - 数据在 NodeBrief.skipReason / nGate（DisplayPack.h:26-50）；
  - 四个词「已停用 / 沿用上次 / 不适用 / 没有可测」（FlowListRows.cpp:86-93）；
  - 卡片在 NodeItem.cpp:165-172；入边点线在 FlowCanvas.cpp:359-361。
- **跨流程触发**：
  - 检测工位各自按 TriggerMode 触发（Station.h:14）。
  - 现成的跨工位机制只有 `StationRunner::requestRun(const RunRequest&, RunReplyFn, QString*)`（StationRunner.h:81-114、187）。
  - 用它的有三处：装配触发中枢 `AsmTriggerHub::fire`（装配\AsmTriggerHub.h:48-54）、装配拍照驱动位置工位（AssemblerPositionPort.h:122）、BV 对位。

### 5. 加删改移、撤销与「改了就生效」

**结论**：结构改动的链路是：画布方法 → QUndoCommand 进模型的撤销栈 → modelChanged → scheduleSync → applyTopology → `Solution::replaceLayout` 或 `replaceFlow`。运行侧随后才跟上。

- **入口函数**：
  - 加节点：`FlowCanvas::addNodeAt(type, display, QPointF)`（FlowCanvas.cpp:911）；拖放（893）和工具栏（FlowEditController.cpp:210-241）都走它；
  - 删除：`deleteNode` → `removeNodeInternal`（552）；
  - 移动：`onNodeMoved`（854）；
  - 启停：`setNodeEnabledInteractive`（1511）；
  - 上下移：`reorderInChain`（1533）；
  - 连线：`connectWithBind`（1582）。
- **撤销命令**（FlowCommands.h）：AddNode 33、RemoveNode 49、MoveNode 71、Connect 86、Disconnect 98、ReplaceEdge 112、RenameNode 124、SetParams 144、SetImageInput 165、SetNodeEnabled 184、AutoLayout 198、LiveParams 218。
  - 撤销后整场景重建并 scheduleSync（FlowEditController.cpp:312-333）；换工位载入时清栈（FlowCanvasModel.cpp:135）。
- **同步链**：
  - scheduleSync（.cpp:1706）→ 0 ms 后 applyTopology（1737-1801）。
  - `syncKind()`（FlowCanvasModel.cpp:242-250）分两种：
    - 只挪了位置（Layout）：走 replaceLayout，不记审计、不重装运行；
    - 结构变了（Structure）：查权限 → validate → `flowForApply`（草稿拓扑 + 方案参数）→ replaceFlow（Solution.h:69/75）→ markApplied → 产线在跑就 1.5 s 后重装（1803-1815）。
  - 新拖进来的节点被选中时，先 flushSync 再交给属性面板（1650-1657）。
  - 参数不经过草稿：属性面板直接写 `Solution::setParam` 并热更新。
- **Q1 装配主干结构锁**：
  - `m_strStructLock` 由 loadStation 按 `isAssemblyStation` 设置（1478-1480）。
  - `refuseIfStructLocked`（1331-1335）只守控制器这一层的入口：加节点（211）、清单操作（281-307）、F2 和 Del（378/397）、runLocal（1894）。
  - **画布自己的拖放、拉线、Del 没有过锁**，现在安全只是因为装配工位的画布被阶段板换下去了。
  - 另有参数锁 `extra.lockedParams`，由 `Solution::setParam` 拒改（Flow.h:13-16）。

### 6. 自动接图与自动跟随基准

**结论**：连线时自动绑图、基准沿首前驱自动跟随，这两样都有。但"新加工具自动连到上游"没有：`addNodeAt` 只建一个孤立节点，imageFrom 写的是规格缺省「图像源.image」（FlowCanvasModel.cpp:266-270）。

- **自动绑图**：
  - `imageKeyForUpstream(flow, registry, strFrom)`（ImageBinding.cpp:39-66）沿首前驱找最近的出图节点。
  - `bindImageInputAfterConnect`（FlowCanvas.cpp:517-545）在连线后用 SetImageInputCommand 写下游参数。
  - 删节点时回绑（557-586）；删线和换位后改绑用 `rebindKeyAfterDisconnect` 和 `rebindAfterReorder`（ImageBinding.h:57、72）。
  - 多键算子（景深融合、光度立体）不碰。
- **基准跟随**：基准不写进任何参数，由首个没被跳过的前驱接力（FlowEngine.cpp:294-296、807-808）。哪些算子读基准登记在 `baseFollowerSpecs()` / `followsBase()`（NodeRefs.h:114-121）。
- **唯一的"自动连"**：工具栏的骨架向导按顺序调 connectWithBind（FlowEditController.cpp:226-238）。

### 7. 运行结果怎么回到编辑器

**结论**：本地试跑和在线记录最后都变成 `QVector<NodeBrief>`，喂给卡片和清单。"本次哪些节点没执行"有数据可用。

- **本地试跑**：
  - runLocal（.cpp:1890-1976）跑的是 flowForApply 那份，用预览条当前帧。
  - 结果是 LocalRunResult{report, view.pDisplay, scalars, images, strRanOnly}（LocalFlowRunner.h:59-88）。
  - onLocalRunFinished（1978、2022-2033）存下标量，给卡片和清单上色，清单底部写合计。
  - 用世代号丢掉过期结果（FlowEditController.h:432-433）。
- **在线记录**：onFlushed（2168-2195）只认当前工位；处于本地结果态时整条早退。
- **卡片简报**：`NodeItem::setBrief`，状态有 {Unrun, Ok, Ng, Timeout, Skipped, Failed, Aborted, Gate}（NodeItem.h:70、100）。
- **没执行的信息**：
  - 状态是 Skipped，原因分 Disabled / OnlyOther / Branch / NoInstance（SkipReason.h:9-17）；
  - 「运行到此」截断后面的节点根本不在 briefs 里，卡片回灰（FlowCanvas.cpp:338-346）。
  - 两种情况合起来就是"打斜纹"要的数据。

### 8. 怎么切最省事

**复用这些现成部件**：
- FlowEditController 的全部草稿、同步、试跑逻辑。控制器里 46 处 `m_pCanvas->` 调用可以不动。
- FlowCanvasModel 和 FlowCommands。
- ImageBinding、NodeRefs、NodeRefCheck。其中 RefNeed / fieldFits 正好就是"同类型结果"的判据。
- FieldPicker 和 pickNodeRef。
- `m_pPropsTabs`，就是现成的「参数｜结果」页签。
- ToolBox：补一个"双击加工具"信号就能当工具库用。
- AsmStageBoard（AsmStageBoard.h:33）是免连线卡片板的现成先例。

**FlowCanvas 能做"只读自动布局"模式**，要改这几处：
- 关掉卡片拖动（NodeItem.cpp:98），关掉拉线和落点（1038、893）。
- 位置由纵向分层的纯函数现算，只在视图层用。不能用现有的 autoLayout / AutoLayoutCommand，它们写进模型，会触发 Layout 同步写方案。
- 连线从三次贝塞尔（WireItem.cpp:78-80）改成直角折线加箭头，再加"选中相关的线变蓝"和"门控 / 纯顺序线画虚线"。
- 卡片加斜纹。
- 右键菜单、角标、逐个检测外框都能保留。

**要新写的**：
- ① ToolWorkspace：前序卡片、参数和结果页签、后续卡片、放置区。
- ② 连接候选纯函数：
  - 参数侧：收"不是后代"的节点里 fieldFits 的字段。现在的 upstreamNodes 只给已经连上的祖先，不够用；
  - 结果侧：反查下游哪些参数能接这个字段。
- ③「连接至…」事务：
  - 如果不是祖先，先 ConnectCommand，并且管住首前驱的顺序；
  - 再写参数，已生效的节点用 LiveParamsCommand；
  - 两步包成一个撤销宏。
- ④ autoWireNewNode：首前驱设成最近的基准源，imageFrom 用 imageKeyForUpstream 算。
- ⑤ 连线分类函数，分数据线、门控线、纯顺序线（纯顺序线和门控线就是"触发器连接"）。
- ⑥ RunWindow 的新版面。

**最大的 5 个风险**：
1. **业务逻辑长在画布视图里**（FlowCanvas.cpp:517-603、1533-1596），"当前选中节点"也以画布为准（FlowEditController.cpp:659-662、1318-1329）。如果换掉画布，必须先把这些搬出来，否则会回归。
2. **连线不等于数据**。MERLIC"连接即数据"需要同时维护连线和参数字符串。删一个连接时，那条线可能还被别的引用、基准或门控用着，而现在没有引用计数。首前驱放错的后果是"看着连上了，却在错的坐标系里量"，而且不报错。
3. **两条写入通道时序不同**：
   - 拓扑走草稿，0 ms 同步，运行 1.5 s 后重装；
   - 已生效节点的参数直写方案并热更新；
   - imageFrom 还有一套"待应用登记"（FlowCanvasModel.h:145-170）。

   「连接至…」横跨两条通道，撤销和先后顺序都容易出错。必须先连线、后写参数，否则属性面板的引用闸会按 RunsLater 拦下。
4. **版面约束紧**：
   - 预览条里是原生 HALCON 窗口，只允许启动时 reparent 一次（RunWindow.h:465-467）；
   - applyPanels、placeSetupCenter、placeSetupRightColumn 三处都要重排；
   - 左栏只有 2/12 宽，分支和汇合的纵向排布、直角走线不简单；
   - 方案里用户手摆的坐标会被忽略。
5. **锁、测试和缺失的功能**：
   - 新加的放置区、「连接至…」、双击加工具都得补上 refuseIfStructLocked 和 lockedParams 检查；
   - 界面部件没有自动化测试（FlowCanvas.h:93-98），新逻辑最好写成能在 QCoreApplication 里跑的纯函数；
   - 「群组」和「跨流程触发」在数据和引擎里都还没有（全仓搜不到 group 这个概念），要做就是新功能。
