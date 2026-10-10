# Q2b 检测工位 MERLIC 两栏编辑 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: superpowers:executing-plans（本计划按任务粒度写：接口、文件、用例名与验收写全，代码在执行时按测试先行写——
> 设计是权威，计划是它的论证；偏离一律在台账记 Ruling）。

**Goal:** 调机态检测工位换成 MERLIC 式两栏：左栏工具流程（自动排布、直角箭头）+ 工具库，中间工具工作区（连接器页签、前后卡片、连接至…）。

**Architecture:** 纯函数层（排布、连线、分类、插入计划、连接候选）放 `src/09界面/工具流程/`，QCoreApplication 用例覆盖；
编辑器（FlowEditController）加插入 / 连接 / 断开 / 触发的撤销宏，复用现有模型、命令、守卫；两个新部件（ToolFlowView、ToolWorkspace）只摆与转发；
RunWindow 按工位类型切调机态版面。

**Tech Stack:** C++20、Qt 6.10（Widgets、QGraphicsView 不用——两部件都是 QWidget 自绘）、doctest。

**Spec:** `docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md`

## Global Constraints
- 注释 `// 20261011 ZJH …` 中文逐行；成员 `m_` + 类型前缀；文件名全仓唯一；日志 / 审计串标 `// i18n: skip`，界面串 tr()。
- 改了就生效、不弹窗（就地）；写动作一律经编辑器现有守卫（结构锁、节点锁、参数锁、改名守卫、权限）。
- 工具流程只读：不写坐标、不触发 Layout 同步。
- 预览条（原生 HALCON 窗口）只在启动时换父一次。
- 窗口最小尺寸不得变大（全屏撑出屏幕的老坑）；Qt 表格列宽不用 ResizeToContents 逐项重摆。
- 界面子进程用例：设置作用域 + IniFormat 临时目录 + Paths::setRoot 临时根；`std::_Exit` 收尾。
- 全目标构建 0 警告；全量两遍；i18n check 0、两份 .ts 零未完成；节点健康 PASS。

## Review Focus
1. 老方案（手摆坐标、分叉汇合多、条件门多）打开后工具流程排得开、线不穿框、连接一条不丢。
2. 「连接至…」在已应用节点上：先拓扑后参数；撤销一步回到原样（边与参数都回去）；被拒时不留半截。
3. 断开连接后边的去留：只删「因这次断开从数据变成触发」的边；基准第一前驱、条件门、别的引用都还在用的边不删。
4. 版面切换：检测 ⇄ 装配工位、生产 ⇄ 调机、登录换角色（applyPanels 反复调）——部件不丢、不叠、预览条不换父、窗口最小高度不变。
5. 选中同步不回声：工具流程、旧画布（藏着）、流程清单、工作区、属性面板之间单选来回不抖、不死循环。

---

### Task 1: 工具流程几何（纯函数）
**Files:** Create `src/09界面/工具流程/ToolFlowGeometry.h/.cpp`；Test `src/tests/TestToolFlowGeometry.cpp`；CMake 两处 + include 目录。
**Produces:**
- `struct ToolFlowCell { int nRow; double dX; }`；`struct ToolFlowLayout { QHash<QString, ToolFlowCell> mapCell; QStringList lstOrder; int nRows; double dWidth; bool bValid; }`
- `ToolFlowLayout toolFlowLayout(const vision::Flow&)`（设计 2.1）
- `enum class ToolEdgeKind { Data, Trigger, Gate }`；`ToolEdgeKind toolEdgeKind(const vision::Flow&, const vision::ToolRegistry*, const QString& from, const QString& to)`（2.3）
- `struct ToolFlowMetrics { double dBoxW=150, dBoxH=46, dGapX=28, dGapY=44, dMargin=16, dLane=6; }`；`QRectF toolBoxRect(const ToolFlowLayout&, const QString&, const ToolFlowMetrics&)`
- `struct RoutedEdge { QString strFrom, strTo; ToolEdgeKind eKind; QPolygonF poly; }`；`QVector<RoutedEdge> routeToolFlow(const vision::Flow&, const vision::ToolRegistry*, const ToolFlowLayout&, const ToolFlowMetrics&)`（2.2）
- `QStringList toolFlowSearch(const vision::Flow&, const QString& strQuery, std::function<QString(const QString& type)> fnDisplay)`（按 lstOrder 顺序的命中）
- `bool toolNotExecuted(const QString& node, const QHash<QString, vision::NodeBrief>& briefs, bool bHaveRun)`（2.4 斜纹）
**Tests（TestToolFlowGeometry.cpp）:** 链一列；分叉两格居中（原型例 0.5 / 0 / 1 / 0.5）；多根并排；跨行；空流程与成环给无效布局不崩；
连线全轴向、起点源底边、终点目标顶边、不穿任何别的框、同通道不同源区间重叠时高度不同、跨行走绕行道、确定性（两次结果逐点相同）；
分类：条件源 = 门、输入图引用 = 数据、基准第一前驱 = 数据、只连线 = 触发；搜索按实例名 / 类型显示名、不分大小写；斜纹：没跑过不打、跳过与缺席打。

### Task 2: 插入计划与连接候选（纯函数）
**Files:** Create `src/09界面/工具流程/ToolConnect.h/.cpp`；Test `src/tests/TestToolConnect.cpp`。
**Consumes:** ImageBinding（imageKeyForUpstream、nodeTakesImageInput）、FieldPicker（FieldCand、fieldCandidates 的判据）、NodeRefs / NodeRefCheck（refSlotsFor、refNeedOf、fieldFits、referencedTargets）。
**Produces:**
- `struct ToolInsertPlan { QString strAnchor; QString strImageKey; bool bTakesImage; }`；`ToolInsertPlan planToolInsert(const vision::Flow&, const vision::ToolRegistry&, const QString& strType, const QString& strSelected)`
- `struct ParamConnector { QString strKey; QString strDisplay; vision::NodeRefFormat format; vision::RefNeed need; bool bImage; bool bRequired; }`；`QVector<ParamConnector> paramConnectors(const vision::Flow&, const vision::ToolRegistry&, const QString& node)`（整表类 JsonRows / Template 不列）
- `QVector<FieldCand> paramSources(const vision::Flow&, const vision::ToolRegistry&, const QString& node, const QString& key)`（不含自己与下游；整节点引用只列工具）
- `struct ResultTarget { QString strNode, strKey, strKeyDisplay; vision::NodeRefFormat format; }`；`QVector<ResultTarget> resultTargets(const vision::Flow&, const vision::ToolRegistry&, const QString& node, const QString& field)`
- `QStringList triggerSources(const vision::Flow&, const QString& node)`
- `QString refValueAfterConnect(vision::NodeRefFormat, const QString& strOld, const QString& src, const QString& field)`；`QString refValueAfterDisconnect(vision::NodeRefFormat, const QString& strOld, const QString& src)`
- `bool edgeDropsAfterDisconnect(const vision::Flow& flowBefore, const vision::Flow& flowAfter, const vision::ToolRegistry*, const QString& src, const QString& node)`（之前数据、之后触发 → 真）
**Tests:** 插入：选中有图 → 锚点 = 选中、图 = 最近出图；没选中 → 拓扑最后；空流程无锚点；不吃图的工具不给图。候选：下游不出现、自己不出现、类型筛（要图只给图、判定只给数）、整节点引用只给工具；
结果侧：上游不出现、只列能接的槽；触发候选；值改写三种格式；断开后边：仍被引用不删、基准第一前驱不删、条件门不删、因断开变触发才删。

### Task 3: 编辑器事务（撤销宏）
**Files:** Modify `src/09界面/编辑器/FlowEditController.h/.cpp`；Test `src/tests/TestToolEditUi.cpp`（子进程场景，真编辑器 + 方案）。
**Produces（FlowEditController 公有）:** `QString insertTool(const QString& type, const QString& display, const QString& anchorOrEmpty, QString* pWhy)`；
`bool connectParam(const QString& node, const QString& key, const QString& src, const QString& field, QString* pWhy)`；`bool disconnectParam(const QString& node, const QString& key, const QString& src, QString* pWhy)`；
`bool addTrigger(const QString& src, const QString& node, QString* pWhy)`；`bool removeTrigger(const QString& src, const QString& node, QString* pWhy)`；`const FlowCanvasModel& draftModel() const`。
**Tests:** 插入后草稿与方案里都有新节点、边、输入图；撤销一步全回去；connectParam 对已应用节点写进方案（参数 + 边）、撤销边与参数都回去；disconnect 删 / 留边各一；触发增删；结构锁拒绝且不留半截。

### Task 4: 工具流程视图 + 工具库插入
**Files:** Create `src/09界面/工具流程/ToolFlowView.h/.cpp`；Modify `编辑器/ToolBox.h/.cpp`（信号 toolActivated，双击 / 回车 / 空格）、`FlowEditController`（持有视图、选中双向同步、briefs 转发、右键与键盘走守卫、拖放与 toolActivated → insertTool）。
**Tests（TestToolFlowUi.cpp 子进程场景 `flow`）:** 视图列全节点且位置 = toolFlowLayout；点视图选中 → 编辑器 currentNode 跟上、反向也跟上且不回声；工具库双击插到选中下方并自动连图；
拖放到工具上 / 空白；F2 / Del 走守卫；搜索 n/m；缩放 1:1；试跑后跳过的节点 notExecuted 为真。

### Task 5: 工具工作区
**Files:** Create `src/09界面/工具流程/ToolWorkspaceRows.h/.cpp`（纯：页签 / 卡片模型）、`ToolWorkspace.h/.cpp`（部件）；Modify `FlowEditController`（持有、接线、预览条放进工作区图像位）、`运行画面/PropertyPanel.h/.cpp`（`bool commitValue(key, value, QString* pErr)`：与面板编辑同一条提交路径）。
**Tests:** 纯：页签行（图像 / 引用 / 数值前三 / 必填未连标黄）、卡片行（前序按引用、后续按被引用、触发卡片）；界面场景 `workspace`：选中判定节点 → 卡片与页签对；连接至菜单 → connectParam；断开；放置区拖放（与菜单同一条路）；步进写参数进方案；触发器「+」；状态栏耗时。

### Task 6: 调机态版面按工位切 + 紧凑五步 + 图像源页
**Files:** Modify `运行画面/RunWindow.h/.cpp`（placeSetupLayout：检测工位 MERLIC 两栏、装配工位原样）、`设置导航/SetupNavigator.h/.cpp`（setCompact）、`工具流程/ToolFlowView`（页签「工具流程 | 图像源」）。
**Tests:** 子进程场景 `layout`：检测工位调机态部件位置；切装配工位回原版面；生产态不受影响；反复 applyPanels 不叠；预览条父对象始终是工作区；窗口 minimumSizeHint 高不大于改前。截图两张存 `docs/superpowers/screenshots/`。

### Task 7: 收尾
i18n（update → todo → 译 → fill，两份零未完成，check 0）；CONTEXT.md 术语（工具流程、工具工作区、连接器、触发连接）；DEVLOG；HANDOFF；全量两遍、0 警告、节点健康；整分支评审 → 修正轮 → 合并。
