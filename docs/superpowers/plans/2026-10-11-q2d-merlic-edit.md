# Q2d MERLIC 式编辑——条件的「默认」支、跨工位触发、群组 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans（本计划按任务粒度写：接口、文件、用例名与验收写全，代码在执行时按测试先行写——
> 设计是权威，计划是它的论证；偏离一律在台账记 Ruling）。

**Goal:** 条件节点有「条件 / 默认」两支（引擎、体检、副本、界面全线认）；内置工具「触发工位」按件号软触发本机另一个工位；检测工位的工具流程能把几个工具组合成一摞、在工作区里当一个工具改。

**Architecture:** 数据在 `src/01视觉内核/`（FlowEdge.strBranch、Flow.extra["groups"] 与 `FlowGroups` 纯函数、格式版本按需）；语义在 `FlowEngine` / `NodeRefCheck`（拆门的支配点、放行集合）；触发工位是进程内内置工具（ADR 0002），经 `ICommAccess::triggerStation`（尾部追加、缺省实现）出去，生产由组合根包一层按名字现查工位运行器，试跑只记录；界面全在 `src/09界面/工具流程/` 与 `编辑器/`（多选、群组收起、两个分支页签），写方案一律走草稿模型 + 撤销命令。

**Tech Stack:** C++20、Qt 6.10（Widgets）、HALCON 26、doctest。

**Spec:** `docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md`

## Global Constraints
- 注释 `// 20261011 ZJH …` 中文逐行；成员 `m_` + 类型前缀；文件名全仓唯一；日志 / 审计串标 `// i18n: skip`，界面串 tr()（字面量直接写在 tr( 里，不经辅助函数）。
- 没有默认支、没有群组的方案：读写字节、主从指纹、试跑拓扑键、引擎结果与改前逐条相同（老用例全绿是硬门槛）。
- 只改群组不算结构变（不停线重建）；群组与默认支的每次编辑一步可撤销。
- 触发工位：试跑绝不真触发；装载前拒成环 / 自触发 / 目标非软触发；目标忙报 Failed 不排队。
- 界面子进程用例：设置作用域 + IniFormat 临时目录 + Paths::setRoot 临时根；`std::_Exit` 收尾；量窗口实宽（不撑出 1600）。
- 全目标构建 0 警告；全量两遍；i18n check 0；节点健康 PASS。

## Review Focus
1. 拆门支配点：只在默认支上的输出节点（PLC 写 / 发送结果 / 触发工位）在条件放行时不能跑；if / else 汇合之后的输出照跑；没有默认支的流程逐条不变。
2. 默认支的副本全线带上：撤销断开、剪贴板、审计差异、topologyKey、主从指纹——任何一处丢了 branch 都会把默认支静默变成「条件」支（语义反过来）。
3. 格式版本：只含默认支的文件写 2；配方文件、没默认支的方案写 1；老口径拒 3；另存为 / 覆盖新版本文件的既有拒绝照旧。
4. 触发工位：重装后按名字现查（不悬空）；目标忙、目标不在、试跑、成环；主从从机不跑它。
5. 群组：凸性挡住会丢连接的组合；改名 / 删节点 / 撤销重做后成员名不悬空；只改群组不触发 replaceFlow；收起后的排布与连线不重叠、不丢边。

---

### Task 1: 默认支的数据与格式版本
**Files:** Modify `src/01视觉内核/Flow.h/.cpp`（FlowEdge.strBranch、读写、validate）、`FileFormat.h/.cpp`（kFileFormatVersion=2、`int requiredFormatVersion(const Solution&)`）、`Solution.cpp`（toJson 写按需版本）、`RecipeDoc.cpp`（配方写 1：`kRecipeFormatVersion`）；Test `src/tests/TestFlowBranch.cpp`（新）、`TestFileFormat.cpp`（补）。
**Produces:** `struct FlowEdge { QString strFrom, strTo, strBranch; bool isElse() const; }`、`inline constexpr char kBranchElse[] = "else"`；`Flow::validate` 拒「默认支不从 Condition 出」；`requiredFormatVersion` = 有默认支 2 否则 1。
**Tests:** branch 往返、空不写键（老 JSON 逐字节不变）；非条件出默认支被拒；含默认支写 2、不含写 1；读 2 正常、读 3 拒；配方文件永远写 1。

### Task 2: 引擎——放行集合、取活判据、拆门支配点、落空
**Files:** Modify `src/01视觉内核/FlowEngine.h/.cpp`；Test `src/tests/TestCondElse.cpp`（新）。
**Produces:** `FlowInstance::elsePreds`（节点 → 经默认支连来的门）；`FlowRun::m_setOpenGate`；`bool predLive(pred, node)`；`outputDominators` 按拆门图算（虚点 `门\x1f条件` / `门\x1f默认`，运行时判据见设计 2.2）；新原因「不适用：条件「%1」成立，默认支不走」；组里有默认支不判落空。
**Tests:** 设计表 2.2 六行逐条（成立 / 不成立 / 出错 / 停用 / 超时 / 不适用）；默认支上的 PLC 写在放行时不跑、不成立时跑；if / else 汇合后的输出两种情况都跑；默认支后接条件再接默认支（两层）；同源条件组带默认支不判落空、不带照旧落空；单跑播种；首个活前驱取默认支那一个（基准继承对）。回归 `TestCondSkip` `TestCondition` `TestFlowEngine` 全绿。

### Task 3: 体检拆门
**Files:** Modify `src/01视觉内核/NodeRefCheck.h/.cpp`；Test `TestNodeRefCheck.cpp`（补）。
**Produces:** 支配集与 `checkGates` 同口径拆门；问题码 `ElseFromNonCondition`。
**Tests:** 默认支后读条件支节点数据的报汇合后读分支数据；if / else 两支后的判定不报；手改 JSON 的非条件默认支报码。

### Task 4: 边结构的副本
**Files:** Modify `src/01视觉内核/FlowDiff.cpp`、`src/07适配层/LocalFlowRunner.cpp`（topologyKey）、`src/05主从/LinkConfig.cpp`（指纹）、`src/09界面/编辑器/FlowClipboard.cpp`、`FlowCommands.h/.cpp`（Disconnect / ReplaceEdge 存整条边）、`FlowCanvasModel.h/.cpp`（`connect(from, to, strBranch)`、`edgeBranch(from, to)`）；Test 各自用例文件补。
**Tests:** 审计差异写「（默认）」；topologyKey 区分两种边；指纹无默认支时与改前逐字相同（固定值对照）、有默认支时变；剪贴板往返带 branch；断开默认支后撤销回来还是默认支（RED：现在回来变条件支）。

### Task 5: 编辑写入口与工作区模型
**Files:** Modify `src/09界面/工具流程/ToolConnect.h/.cpp`（`gateTargets(flow, cond)` 候选）、`ToolFlowGeometry.h/.cpp`（`ToolEdgeKind::GateElse`，`toolEdgeKind` 按边）、`ToolWorkspaceRows.h/.cpp`（`vecGateOut` / `vecElseOut`，输入卡片写「条件名 / 默认」）、`src/09界面/编辑器/FlowEditController.h/.cpp`（`addBranch(cond, target, bElse, pWhy)` / `removeBranch(cond, target, pWhy)`，一步撤销）、`FlowCanvas.h/.cpp`（`connectBranch`）；Test `TestToolConnect` `TestToolFlowGeometry` `TestToolWorkspaceRows` `TestFlowEditBranch.cpp`（新）。
**Tests:** 候选排除成环 / 已直连 / 上游 / 跟随基准无前驱；同一目标从「条件」改挂「默认」= 一步（换边，撤销回来）；锁着的流程拒；工作区模型两支分列。

### Task 6: 默认支的界面
**Files:** Modify `ToolFlowView.cpp`（默认支画法：虚线、空心圆点、标「默认」）、`ToolWorkspace.h/.cpp`（条件工具下沿「条件 ✓」「默认 ⚡」两页签与菜单）；Test `TestToolFlowUi.cpp`（新场景 `else`）。
**Tests:** 子进程：选条件工具 →「默认」页签菜单加一个目标 → 方案里是默认支、工具流程画出、撤销回去；试跑一帧条件不成立 → 默认支那头跑了、条件支那头「不适用」；窗口实宽 ≤ 1600。截图 `docs/superpowers/screenshots/2026-10-11-q2d-else-branch.png`。

### Task 7: 触发工位——工具、宿主服务、试跑、校验
**Files:** Modify `src/01视觉内核/abi/ICommAccess.h`（尾部 `triggerStation`，缺省实现）、`src/07适配层/TrialComm.h/.cpp`（只记录）；Create 内置工具 `TriggerStationTool`（放在内置工具目录，照 ADR 0002 的登记方式）；Modify 组合根的通信访问包装（按名字现查 StationRunner → softTrigger）、`Solution.cpp`（`validateStationTriggers`）、`NodeRefCheck`（同样的问题报在节点上）、`isOutputType` / `isMasterOnlyTool`；Test `src/tests/TestStationTrigger.cpp`（新）。
**Tests:** 两个真工位运行器：A 跑到触发工位 → B 以同一件号跑一轮；B 忙 → A 的节点 Failed（原因写忙）；目标不存在 / 目标非软触发 / 自触发 / A→B→A 成环 → 装载前拒；试跑记「本来要触发 B」且 B 没跑；放在默认支上、条件放行时不触发。

### Task 8: 触发工位的界面
**Files:** Modify 工具目录（「输出」类登记）、工作区参数（target 下拉列本方案其它工位）、`ToolFlowView`（目标工位顶上「由「A」的「X」触发」一行，点了切过去）；Test `TestToolFlowUi`（场景 `trigger`）。
**Tests:** 工具库插入触发工位 → 下拉选目标 → 方案里写好；目标工位的工具流程显示来源行，点了切到 A 那个节点。

### Task 9: 群组数据与编辑命令
**Files:** Create `src/01视觉内核/FlowGroups.h/.cpp`（纯函数）；Modify `FlowCanvasModel.h/.cpp`（group / ungroup / renameGroup / removeGroup、改名删节点同步成员、`stripPos` 摘 groups）、`FlowCommands.h/.cpp`（`SetGroupsCommand`；Rename / RemoveNode 命令带群组快照）、`Solution.cpp`（replaceLayout 抄 groups）；Test `TestFlowGroups.cpp`（新）、`TestFlowCanvasModel` `TestSolutionReplaceFlow`（补）。
**Produces:** `struct FlowGroup { QString strName; QStringList lstMembers; }`；`QVector<FlowGroup> flowGroups(const Flow&)`、`void setFlowGroups(Flow&, const QVector<FlowGroup>&)`、`bool canGroup(const Flow&, const QStringList& sel, QString* pWhy)`（成员 ≥ 2、不套组、凸、不含锁定节点）、`QString nextGroupName(const Flow&)`、`void renameInGroups(Flow&, old, new)`、`void removeFromGroups(Flow&, name)`、`QString groupOf(const Flow&, node)`、`bool sanitizeGroups(Flow&)`。
**Tests:** 凸性（T2、T4 夹着 T3 的 MERLIC 例子拒，换顺序后可组）；不套组；名字不撞；改名 / 删节点同步，删到剩 1 个解散；只改群组 structureDirty 假、dirty 真；replaceLayout 带 groups；撤销 / 重做组合、拆组、删群组（删全部成员）。

### Task 10: 群组在工具流程里
**Files:** Modify `ToolFlowGeometry.h/.cpp`（收起：群组当一个点排布、组内边藏、组外边改连群组框）、`ToolFlowView.h/.cpp`（多选 Ctrl+点、群组框三层叠画、右键「组合 Ctrl+G」「取消组合 Ctrl+U」、F2 改群组名、Del 删群组、状态取最坏、全没执行才斜纹）、`FlowEditController`（接线到模型命令）、快捷键表；Test `TestToolFlowGeometry`（补）、`TestToolFlowUi`（场景 `group`）。
**Tests:** 收起后的层与边（组外边一条不丢、组内边不画）；子进程：Ctrl+点选三个 → Ctrl+G → 工具流程只剩一个群组框、方案 extra 有 groups、运行没重建；F2 改名；Ctrl+U 还原；不能组的选择右键灰掉并说原因；截图 `…-q2d-group.png`。

### Task 11: 群组在工作区里
**Files:** Modify `ToolWorkspaceRows.h/.cpp`（群组模型：露出的参数 / 结果 = 连到组外的那些，写「工具名.参数名」；图像取最后一个有图的成员）、`ToolWorkspace.cpp`（群组面板：不显示「+」、不加触发）、`FlowEditController`（改值 / 改接落到成员）；Test `TestToolWorkspaceRows`（补）、`TestToolFlowUi`（场景 `group` 续）。
**Tests:** 只露跨边界的连接器；改值写到成员节点；断开 / 改接组外连接；没露的参数不显示。

### Task 12: 收尾
**Files:** `resources/i18n/quartz_en.ts`、`CONTEXT.md`（默认支、触发工位、群组）、`docs/adr/0010-file-format-version-on-demand.md`、`DEVLOG.md`、`HANDOFF.md`、`docs/superpowers/specs/2026-10-11-quartz-q2d-rulings.md`（台账导出）。
**Steps:** 译文与术语；ADR；闸门（全目标 0 警告、全量两遍、i18n 0、节点健康）；整分支评审（最强模型、新上下文，按区域切两位：引擎与数据 / 界面）；修正轮（严重 / 重要逐条 RED→GREEN）；裁定文档；本地合并 main（--no-ff，不推送）；删工作树与分支；接着做 Q2e（4 步向导）。
