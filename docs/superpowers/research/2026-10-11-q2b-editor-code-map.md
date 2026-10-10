# Q2b 调研：MERLIC 式检测工位编辑要复用 / 替换的现有编辑器代码

> 只读子代理 10-11 04:1x 调研原文整理（分支 worktree-q2-align-bface，HEAD b0bb41b）。行号会随代码变，用前核对。
> MERLIC 手册材料见同目录 `2026-10-11-q2-survey-merlic-ui.md`；手册临时解在会话 scratchpad（会被清），耐久来源
> `E:\DevelopmentTools\参考软件\merlic-26.03.0-x64-win64.zip` 内 `repository\packages.mvtec.com\merlic\MERLIC-26.03\MERLIC-26.03.0-x64-win64-MERLIC_Basic_Fileset.tar.gz` 的 `help/manual/zh-cn/`。

## 手册里与设计直接相关的几条
- 插入工具时只自动连图像（粘贴时不连）；其余连接靠把结果连接器的箭头拖到工作区底部的放置目标，或右键连接器「连接至」从列表挑。
- 方向：结果只能连到后续工具的参数。断开：拖开、右键「断开连接」、点中箭头按 Del。
- 插入位置：双击库里的工具插到当前选中工具下方；拖到两个相邻工具之间时自动加行 / 加列；删工具后空行空列自动删除。
- 工作区连接器位置：左上工具参数；右上训练参数与输入触发器；左下工具结果与分支触发器；右下输出触发器与训练结果；缺省只显示「基本参数 / 基本结果」，「其他」用「+」加。
- 触发器：输入触发器缺省不启用（「+」加，每个都要收到才执行）；输出触发器 = 默认触发器；条件分支工具左下两个分支触发器（条件 / 默认，绿勾激活、灰闪电未激活）。
- 群组：流程里是带图标的一摞；工作区里像普通工具，只显示连到组外的 / 设成 MVApp 参数或结果的 / 在 Frontend 里连了的连接器；箭头表示组内至少一个工具有这条连接。
- 未执行：勾「突出显示未执行的工具」后，上次没执行的工具以阴影显示，入线点线。

## a) FlowEditController（`src/09界面/编辑器/FlowEditController.h/.cpp`）
- 不显示自己的控制器；持有 EditorToolBar、ToolBox、FlowListView、FlowCanvas、PreviewStrip、PropertyPanel、NodeResultView、「参数｜结果」页签 `m_pPropsTabs`；草稿 `FlowCanvasModel m_model`、`LocalFlowRunner`、就地框选 `NodeSetupController`；三个计时器（同步 0 ms、运行跟上 1.5 s、改参重跑 300 ms）。
- 交出部件：`toolBoxWidget / canvasWidget / previewWidget / propsWidget / toolBarWidget`；`setPanelsDetached(true)` 把流程清单装进右栏第三页「流程」。
- 装载：`openStation`（先 flushSync；换工位且草稿脏走三选一）、`focusNode`、`loadStation`（装配工位设 `m_strStructLock`；位置 / 记录工位设节点结构锁；`m_model.load` 清撤销栈；rebuildScene …）。
- 改了就生效：`scheduleSync()` 0 ms → `applyTopology()`；`syncKind()` 分 Layout（`Solution::replaceLayout`，不审计不重装）与 Structure（权限 → validate → `flowForApply(live)` → `Solution::replaceFlow` → markApplied → 运行跟上）。草稿只管拓扑与坐标，参数以方案为准（PropertyPanel 直写 `Solution::setParam` 并热更新）。
- 撤销：模型里的 `QUndoStack`；命令（FlowCommands.h）AddNode / RemoveNode / MoveNode / Connect / Disconnect / ReplaceEdge / RenameNode / SetParams / SetImageInput / SetNodeEnabled / AutoLayout / LiveParams；命令按原下标还原节点与边（前驱顺序有语义）。
- 装配工位替掉画布：`RunWindow::applyPanels` 调机态（左栏 2 列、中央 7 列、右栏 3 列），`placeSetupCenter` 在装配工位把上格换成阶段板、下格换成工步追踪（只 removeWidget + hide，不换父）；画布藏着但仍是选中来源。

## b) FlowCanvas / FlowListView
- 自动布局只有 `FlowCanvasModel::autoLayout()`：最长路分层、从左往右（x = 40 + 深度·200，y = 40 + 行·120），不做交叉最小化、不做连线路由；只在 load（全部 (0,0)）与右键「自动布局」时用。`Flow::topoOrder` 是 Kahn，同层按名字排。
- 画法：`rebuildScene()` 全量重建；NodeItem 150 宽、头 24 体 44，左入右出端口，状态 `Unrun/Ok/Ng/Timeout/Skipped/Failed/Aborted/Gate`；WireItem 是水平三次贝塞尔（下游 NG 变红、未走点线、拖拽中虚线）；逐个检测区虚线外框。
- 插入 / 连接：`addNodeAt(type, display, pt)`（不自动连线）；`connectWithBind(from, to)`（连线 + 输入图绑定一个宏）；手拖连线 `finishTempWire` 同一宏；**没有「插在 X 后面 / 两节点之间」的 API**。模型层 `connect` 不绑图，绑图在画布层。
- ImageBinding.h：`nodeTakesImageInput`、`nodeEmitsImage`、`imageKeyForUpstream`（沿首前驱链找第一个出图节点）、`bindImageInput`、`rebindKeyAfterDisconnect`、`rebindAfterReorder`。
- `reorderInChain`：只在直线段里与唯一前驱 / 后继换位，一个宏（ReplaceEdge 逐对原位替换 + SetImageInput + 两条 MoveNode）。
- FlowListView：按拓扑序的四列表，只发信号；行数据 `flowListRows`。

## c) 引用参数与基准跟随
- 连线只定执行顺序，数据走结果表「节点.字段」；`predecessors` 按 edges 出现顺序。
- 引用参数登记 `nodeRefSlots()`（`src/01视觉内核/NodeRefs.cpp`）：`imageFrom / imageFromB`（吃图算子，景深融合 / 光度立体多键）、`nodeA / nodeB`（GeoCalc、Fixture、PixelToPhysical，BareName）、`useNodes`（Judge，NameList）、`rule1..4Left/Right`（Judge，FieldRef）、`template`（SendResult）、`rows`（PlcWrite，JsonRowsKey）、`rules`（Calc，JsonRowsExpr）、`source`（Condition，FieldRef）。配套 `effectiveRefValue / rewriteNodeRefs / nodesReferencing / refsIn / refSlotsFor / referencedNodes …`；编辑期体检 NodeRefCheck.h。
- 候选：FieldPicker.h `upstreamNodes`（全部祖先）+ `fieldCandidates(flow, registry, node, RefNeed)`；面板「选…」在 PropertyPanel；`imageFrom` 下拉候选是本工位所有出图节点。
- 基准跟随：`baseFollowerSpecs / followsBase`；运行期取「第一个没被判不适用、也不是关着的门的前驱」的基准；边的先后顺序有语义。
- 条件：`ConditionTool`（op always / isTrue / isFalse / equals / notEquals；source / index / value / allowNone），只写 branch；引擎按「或」汇合判不适用（全部前驱都不适用或都是关着的门才跳过），`SkipReason::Branch`；停用的条件 = 关门；同源条件成组判落空。**现在每条边同时承担执行顺序与门控，没有单独的触发边类型。**

## d) 工具目录 / 工具箱
- ToolCatalog：类别 Acquire / Locate / Measure / Code / Judge / Comm / Template / Other / Match / Logic；目的九种；`search` 中英、别名、目的都认。
- ToolBox：QTreeWidget（类别 → 工具）+ 搜索；只能拖出（MIME kMimeToolType），**没有任何信号、没有双击添加**。
- ToolPicker（按目的选工具对话框）+ ToolWizard（骨架）。添加节点两条路：拖放到画布 `addNodeAt`；工具栏「添加工具」→ pickOrWizard → `addNodeAt`（视口中心）。

## e) 群组与「本轮没执行」
- **没有**用户可建的群组；只有系统算的逐个检测区（虚线外框）、引擎里的同源条件组、装配阶段板的列与卡槽区。
- **没有**阴影线画法；Skipped 卡片中性描边 + 「已停用 / 沿用上次 / 不适用」字样；停用卡片盖 0.55 透明面板色；进不适用节点的线点线次要色。

## 对 Q2b 的含义
- 布局要新写：MERLIC 是从上往下排、系统画直角箭头；坐标仍可进方案（Layout 同步）。
- 「插入到某处」要自己拼（照 reorderInChain 用宏组合 AddNode + Connect/ReplaceEdge + SetImageInput，保住首前驱顺序）。
- 工具库要补添加入口（双击 / 回车 / 点工具再点位置）。
- 工作区里的「连接」= NodeRefs 登记的引用参数 + 执行边；「连接至…」候选 = `upstreamNodes` + `fieldCandidates(RefNeed)`。
- 群组与阴影线都要新做；触发器连接要在「条件节点 + 或汇合」之上表达（条件 / 默认两路）。
