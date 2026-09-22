# U1-b 流程编辑器 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 给 Quartz 一个独立窗口的 LabVIEW 式节点画布编辑器（E1 布局 / N1 节点），让用户能拖节点、连线、改参数、在图上画 ROI、训练形状匹配、把新拓扑应用到运行；同时把 U1-a 从运行画面移除的参数编辑入口、ROI 在图编辑与训练链整体恢复到编辑器里。

**Architecture:** 画布逻辑分两层：`FlowCanvasModel`（QtCore 级纯模型：草稿 `Flow` + 坐标 + 去重命名 + 成环拒绝 + 自动布局，可离屏测）与 `FlowCanvas`（`QGraphicsView`/`QGraphicsScene` + `NodeItem`/`PortItem`/`WireItem`，只做绘制与交互，把每个用户动作转成模型调用）。`FlowEditController` 按 E1 组装：`EditorToolBar` / `ToolBox` / `FlowCanvas` / `PropertyPanel`（可编辑模式）/ `PreviewStrip`（第二个 `HalconView` + 确定/取消 + 冻结）。模型层新增 `Solution::replaceFlow` + `FlowChangedFn` 回调；「应用到运行」由组合根 `main.cpp` 注入的 `fnApplyTopology` 完成停机→重装→重启。参数改动仍走 `PropertyModel::commit → Solution::setParam` 热更新，不经草稿。

**Tech Stack:** C++20 / MSVC 14.52 / Qt 6.10.1 Widgets（QGraphicsView）/ HALCON 26.05（`HalconView` 复用）/ CMake preset `vs2026` + build preset `debug` / doctest

**Spec:** `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`（本计划覆盖 §6、§7、§9 的 FlowCanvasModel/ReplaceFlow 用例、验收记录；§4/§5/§8 已由 U1-a 交付）。U1-a 终审与验收记录 `docs/验收记录-U1a.md` §5「遗留」是本计划 Global Constraints 的第二来源。

## Global Constraints

- 回答与文档简体中文；标识符英文；注释中文、`20260907 ZJH` 开头（跨日改当日日期）、讲为什么；行尾注释与代码间至少两个空格；多行注释用 `//`；camelCase，成员 `m_`、静态 `s_`，类型前缀 `n/d/b/str/p/vec/map`。
- 零警告（`/W4 /permissive- /utf-8`）。基线用例 **以派发时 `build/Debug/quartz_tests.exe` 实测为准（U1-a 修复波后 ≥ 193 跑 + 1 skip）**，只许增不许减。
- 构建 `cmake --build --preset debug`；测试 `build/Debug/quartz_tests.exe`；无头 `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20`。
- **分层不破**：`quartz_ui` 不链 `10应用`；窗口只经 `std::function` 注入与信号槽拿能力（`fnApplyTopology` / `fnSoftTrigger` 由 `main.cpp` 注入）；`Solution` 不是 QObject，通知用 `std::function` 回调（与 `ParamChangedFn` 同款）。
- **测试进程只有 `QCoreApplication`，QWidget/QGraphicsScene 不能离屏构造**（S1-b 裁定 4）：`FlowCanvasModel`、`Solution::replaceFlow`、自动布局、去重命名、成环拒绝必须是 QtCore 级纯逻辑并有用例；`FlowCanvas`/`NodeItem`/`FlowEditController` 等界面类无自动化用例，闸门 = 零警告 + 全量绿 + 12 秒界面冒烟（运行画面 + 打开/关闭编辑器 + 主题切换两次，日志无 ERROR、`logs/crash/` 无新目录）+ 深浅两套截图入库 + 人工验收清单。
- **U1-a 终审硬性交接（`docs/验收记录-U1a.md` §5）——本计划必须交付三条恢复**：① 参数编辑入口（`PropertyPanel` 可编辑模式装进编辑器，`Solution::setParam` 热更新链路从 UI 重新可达）；② ROI 在图编辑（`HalconView::beginRoiEdit/endRoiEdit/roiEdited/roiEditCancelled` 接进 `PreviewStrip`，沿用 S1-b Ruling 15 的三条：目标三元组在 `beginRoiEdit` 之后钉住、编辑期自动冻结并在收尾解冻、编辑期锁定选中）；③ 形状匹配训练链（旧 `MainWindow::trainCurrentNode` 的逻辑搬进 `FlowEditController`：写参考图到 `recipes/assets/<工位>/<节点>.ref.png`、两次 `setParam(refImage, trainRequest+1)`、成功/失败都弹框）。另加两条：④ 运行画面只读「参数」页签在参数提交后刷新（`FlowEditController::paramCommitted → RunWindow::refreshParams`）；⑤ `RunWindow::closeEvent` 的关窗自动存重新有意义（编辑器也在关窗时按同一路径存）。
- 每个新界面控件入库深色 + 浅色截图各一张（U1-a 终审建议 3）；令牌表新增 `colorOnAccent`（彩底之上的文字色，两套都白），本计划新代码凡「彩底上写字」一律用它，不再写 `Qt::white` 字面量（U1-a 终审建议 2；U1-a 的三处白字字面量顺手改用它）。
- 颜色只从 `ThemeTokens` 取；节点类别色走 `ToolCatalog::categoryColor`；画布底色 = `colorImageBg`，网点 = `colorBorder`，连线 = `colorAccent`，NG 连线 = `colorNg`，选中外框 = `colorSelected`。
- 全部界面文案中文，`tr("...")` 或 `QStringLiteral`；触发模式显示名复用 U1-a 修复波加在 `RunWindow.cpp` 的中文映射（抽到 `TopBar.h` 旁的 `TriggerModeText.h` 供两窗口共用，见 Task 6）。
- DEVLOG：每次修改后在当日段顶部加条目，改前重读、最小 Edit，时间用 `date "+%H:%M"`。
- 一次性文件放 `.tmp_test/u1b-<task>/`，结束删自己的子目录。
- git：只在 `main` 上按任务提交，**只 add 具体路径**，不 push；提交末尾 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；含中文路径用 `git -c core.quotepath=false`。另一会话可能在同一 worktree 改 `src/06检测工具/` 与 `src/tests/`：不是自己改的文件一律不加、不 stash、不 checkout；共享的 `src/tests/CMakeLists.txt` / `src/09界面/CMakeLists.txt` 改前重读。
- 动既有类前必须先 Read 头文件（CLAUDE.md 陷阱 7）；本计划引用的既有签名以 `Solution.h` / `Flow.h` / `HalconView.h` / `PropertyPanel.h` / `RailBar.h` / `TopBar.h` / `SolutionAssembler.h` / `DisplayThrottle.h` / `RecordView.h` 当前内容为准。

## File Structure

| 文件 | 责任 |
|---|---|
| `src/01视觉内核/Solution.h/.cpp` | 新增 `replaceFlow(strStation, flow, registry, pErr)` + `FlowChangedFn` / `setFlowChanged`（校验通过才替换、置脏、回调） |
| `src/09界面/主题/ThemeTokens.h`、`Theme.cpp` | 新增令牌 `colorOnAccent`（两套 `#FFFFFF`）；QSS 选中行/页签白字改引用它 |
| `src/09界面/编辑器/FlowCanvasModel.h/.cpp` | 纯模型：草稿 `Flow`、`addNode(type)` 去重命名 + 缺省参数、`removeNode`、`connect(from,to)` 成环拒绝并给出环上节点、`disconnect`、`moveNode` 写回 `dPosX/dPosY`、`autoLayout()`、`validate()`、`dirty()`（相对上次应用的基线） |
| `src/09界面/编辑器/NodeItem.h/.cpp` | N1 卡片 `QGraphicsItem`：标题条类别色 + 中文名、两行结果/耗时、左右 `PortItem`、边框按运行结果着色、选中琥珀外框 |
| `src/09界面/编辑器/WireItem.h/.cpp` | 三次贝塞尔 `QGraphicsPathItem`；NG 变红；悬停加粗；可选中删除 |
| `src/09界面/编辑器/FlowCanvas.h/.cpp` | `QGraphicsView` + `QGraphicsScene`：从模型重建场景、拖动/连线/删除/重命名/右键菜单/缩放/平移/框选/适配；运行态着色 `applyBriefs(vecNodes)`；把用户动作转成模型调用并发 `modelChanged()` |
| `src/09界面/编辑器/ToolBox.h/.cpp` | 按 `ToolCatalog` 分类的折叠列表 + 搜索框；拖拽 MIME `application/x-quartz-tooltype` |
| `src/09界面/编辑器/EditorToolBar.h/.cpp` | 工位下拉 · 试跑一帧 · 应用到运行（有未应用改动时高亮）· 保存 · 主题 · 提示区 |
| `src/09界面/编辑器/PreviewStrip.h/.cpp` | 第二个 `HalconView` + 「确定/取消」（ROI 编辑期可见）+ 「冻结」+ 该节点检查项一行摘要；可拖高（外层 `QSplitter`） |
| `src/09界面/编辑器/FlowEditController.h/.cpp` | E1 组装；草稿/应用/保存/关闭询问；ROI 编辑链；训练链；订阅 `DisplayThrottle::flushed` 给画布与预览 |
| `src/09界面/运行画面/TriggerModeText.h` | `triggerModeText(TriggerMode)` 中文映射（从 U1-a 修复波的 `RunWindow.cpp` 抽出，两窗口共用） |
| `src/09界面/运行画面/RunWindow.h/.cpp` | 新增槽 `onFlowChanged(strStation)`（重播种左栏节点表、清该工位缓存）与 `refreshParams()`（只读参数页签重读） |
| `src/10应用/main.cpp` | 抽 `assembleAndStart()` 复用于启动与「应用到运行」；创建 `FlowEditController`（单例、按需显示）；注入 `fnApplyTopology`、`fnSoftTrigger`；接 `flowChanged`/`paramCommitted` 到运行画面 |
| `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt` | 新源文件与用例登记 |
| `src/tests/TestSolutionReplaceFlow.cpp`、`TestFlowCanvasModel.cpp`、`TestTheme.cpp`（+1 断言） | 见各任务 |
| `docs/验收记录-U1b.md`、`docs/images/u1b-editor-dark.png`、`u1b-editor-light.png` | 收尾 |

---

### Task 1: `Solution::replaceFlow` 与 `FlowChangedFn`

**Files:**
- Modify: `src/01视觉内核/Solution.h`、`src/01视觉内核/Solution.cpp`
- Test: `src/tests/TestSolutionReplaceFlow.cpp`（新建）、`src/tests/CMakeLists.txt`（登记）

**Interfaces:**
- Consumes: `Flow::validate(flow, &registry, pErr)`（`Flow.h`）、`Solution::station()`、`m_bDirty`。
- Produces（后续任务依赖的精确签名）:
  ```cpp
  using FlowChangedFn = std::function<void(const QString& strStation)>;
  bool replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr);
  void setFlowChanged(FlowChangedFn fn) { m_flowChanged = std::move(fn); }
  ```

- [ ] **Step 1: 写失败用例**

`src/tests/TestSolutionReplaceFlow.cpp`：
```cpp
// 20260907 ZJH 方案拓扑替换：校验通过才替换并置脏、发 flowChanged；无效流程拒绝且原方案不变；未知工位拒绝
#include <doctest/doctest.h>
#include "PluginHost.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
using namespace quartz::vision;
namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
Flow twoNodeFlow() {
    Flow f;
    FlowNode a; a.strName = QStringLiteral("模板"); a.strType = QStringLiteral("Template");
    FlowNode b; b.strName = QStringLiteral("模板 2"); b.strType = QStringLiteral("Template");
    f.nodes = {a, b};
    f.edges = {{QStringLiteral("模板"), QStringLiteral("模板 2")}};
    return f;
}
}
TEST_CASE("Solution::replaceFlow: 有效流程替换、置脏、回调带工位名") {
    Solution s = Solution::makeDefault();
    QStringList lstNotified;
    s.setFlowChanged([&lstNotified](const QString& strStation) { lstNotified << strStation; });
    QString strErr;
    REQUIRE(s.replaceFlow(QStringLiteral("工位1"), twoNodeFlow(), registry(), &strErr));
    CHECK(strErr.isEmpty());
    CHECK(s.isDirty());
    REQUIRE(lstNotified.size() == 1);
    CHECK(lstNotified[0] == QStringLiteral("工位1"));
    REQUIRE(s.station(QStringLiteral("工位1")));
    CHECK(s.station(QStringLiteral("工位1"))->flow.nodes.size() == 2);
    CHECK(s.station(QStringLiteral("工位1"))->flow.edges.size() == 1);
}
TEST_CASE("Solution::replaceFlow: 成环/未登记类型/未知工位都拒绝且原方案不变") {
    Solution s = Solution::makeDefault();
    const int nBefore = s.station(QStringLiteral("工位1"))->flow.nodes.size();
    int nCalls = 0;
    s.setFlowChanged([&nCalls](const QString&) { ++nCalls; });
    Flow cyc = twoNodeFlow();
    cyc.edges.push_back({QStringLiteral("模板 2"), QStringLiteral("模板")});
    QString strErr;
    CHECK_FALSE(s.replaceFlow(QStringLiteral("工位1"), cyc, registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("环")));
    Flow bad = twoNodeFlow();
    bad.nodes[0].strType = QStringLiteral("NoSuchTool");
    CHECK_FALSE(s.replaceFlow(QStringLiteral("工位1"), bad, registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("未登记")));
    CHECK_FALSE(s.replaceFlow(QStringLiteral("不存在"), twoNodeFlow(), registry(), &strErr));
    CHECK(strErr.contains(QStringLiteral("工位")));
    CHECK(s.station(QStringLiteral("工位1"))->flow.nodes.size() == nBefore);
    CHECK_FALSE(s.isDirty());
    CHECK(nCalls == 0);
}
```
`src/tests/CMakeLists.txt`：在 `TestCheckItemRows.cpp` 之后加一行 `TestSolutionReplaceFlow.cpp`（带 `# 20260907 ZJH U1-b Task 1` 注释）。

- [ ] **Step 2: 跑用例确认编译失败**（`replaceFlow` 未定义）

- [ ] **Step 3: 实现**

`Solution.h`（`setParamChanged` 之后）：
```cpp
    // 20260907 ZJH U1-b（设计 §7）：整段替换某工位的流程——编辑器改的是本地草稿，「应用到运行」时整体提交。
    // 只查结构与类型（Flow::validate 带注册表），通过才替换、置脏、回调；参数值不在这里校验（节点参数
    // 仍走 setParam 的逐键校验，草稿里新节点带的是规格缺省值，本就合法）。回调与 ParamChangedFn 同款：
    // 谁调 replaceFlow 谁负责把重装配接上（组合根 main.cpp 的 fnApplyTopology），本类不认识装配器
    using FlowChangedFn = std::function<void(const QString& strStation)>;
    bool replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr);
    void setFlowChanged(FlowChangedFn fn) { m_flowChanged = std::move(fn); }
```
私有成员加 `FlowChangedFn m_flowChanged;`。

`Solution.cpp`：
```cpp
bool Solution::replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr) {
    StationDef* pDef = station(strStation);   // 未知工位：不是编辑器正常能走到的路径，拒绝并说明
    if (!pDef) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }
    // 20260907 ZJH 先校验后替换：validate 失败时 pDef->flow 一个字节都没动，调用方可以放心继续编辑草稿
    if (!Flow::validate(flow, &registry, pErr)) return false;
    pDef->flow = flow;
    m_bDirty = true;
    if (m_flowChanged) m_flowChanged(strStation);   // 回调在调用线程同步执行（界面线程）
    return true;
}
```

- [ ] **Step 4: 全量用例绿、零警告**

- [ ] **Step 5: Commit**
```bash
git -c core.quotepath=false add src/01视觉内核/Solution.h src/01视觉内核/Solution.cpp src/tests/TestSolutionReplaceFlow.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(vision): Solution::replaceFlow 整段替换工位流程并回调（U1-b Task 1）"
```

---

### Task 2: `FlowCanvasModel`（纯模型）+ `colorOnAccent` 令牌

**Files:**
- Create: `src/09界面/编辑器/FlowCanvasModel.h`、`src/09界面/编辑器/FlowCanvasModel.cpp`
- Modify: `src/09界面/主题/ThemeTokens.h`（`colorOnAccent`）、`src/09界面/主题/Theme.cpp`（两套赋值 `#FFFFFF`；`QTabBar::tab:selected` 与 `::item:selected` 的 `color: white` 改 `%N` 引令牌；`HighlightedText` 改 `t.colorOnAccent`）、`src/09界面/运行画面/VerdictBlock.cpp`（白字改 `t.colorOnAccent`）、`src/09界面/运行画面/RailBar.cpp`（告警行白字同）、`src/09界面/CMakeLists.txt`
- Test: `src/tests/TestFlowCanvasModel.cpp`（新建）、`src/tests/TestTheme.cpp`（令牌表完整性断言加 `colorOnAccent`）、`src/tests/CMakeLists.txt`

**Interfaces:**
- Consumes: `Flow`/`FlowNode`/`FlowEdge`（`Flow.h`）、`ToolRegistry::paramSpecs(type)`（返回 `QVector<abi::ParamSpec>`，先 Read `ToolRegistry.h` 确认）、`ToolRegistry::has`。
- Produces:
  ```cpp
  namespace quartz::ui {
  class FlowCanvasModel {
  public:
      void load(const vision::Flow& flow, const vision::ToolRegistry& registry);   // 载入草稿并记基线；无坐标节点自动布局并写回
      const vision::Flow& flow() const;                                            // 当前草稿
      bool dirty() const;                                                          // 草稿 != 基线（toJson 比较）
      void markApplied();                                                          // 应用成功后把当前草稿设为基线
      QString addNode(const QString& strType, const QString& strDisplay, double dX, double dY);   // 返回去重后的节点名；参数取规格缺省
      bool removeNode(const QString& strName);                                     // 连带删边
      bool renameNode(const QString& strOld, const QString& strNew, QString* pErr);   // 重名/空名拒绝；边跟着改
      bool connect(const QString& strFrom, const QString& strTo, QString* pErr, QStringList* pCycleNodes = nullptr);   // 自环/重复/成环拒绝
      bool disconnect(const QString& strFrom, const QString& strTo);
      void moveNode(const QString& strName, double dX, double dY);
      void autoLayout();                                                           // 按拓扑深度分层：x = 40 + depth*200, y = 40 + row*120
      bool validate(QString* pErr) const;                                          // 结构 + 类型（带注册表）
  };
  }
  ```

- [ ] **Step 1: 写失败用例**

`src/tests/TestFlowCanvasModel.cpp`：
```cpp
// 20260907 ZJH 画布模型（设计 §9）：拖入去重命名与缺省参数；连线写边；成环拒绝且不写入并给出环上节点；删节点连带删边；坐标写回；自动布局 X 单调
#include <doctest/doctest.h>
#include "FlowCanvasModel.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include <QCoreApplication>
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
ToolRegistry& registry() {
    static ToolRegistry s_registry;
    static bool s_bLoaded = false;
    if (!s_bLoaded) { PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), s_registry); s_bLoaded = true; }
    return s_registry;
}
}
TEST_CASE("FlowCanvasModel: 拖入节点名字去重、参数取规格缺省、坐标写回") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    CHECK(m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 10, 20) == QStringLiteral("形状匹配"));
    CHECK(m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 30, 40) == QStringLiteral("形状匹配 2"));
    CHECK(m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 50, 60) == QStringLiteral("形状匹配 3"));
    const FlowNode* p = m.flow().node(QStringLiteral("形状匹配 2"));
    REQUIRE(p);
    CHECK(p->strType == QStringLiteral("ShapeMatch"));
    CHECK(p->dPosX == doctest::Approx(30)); CHECK(p->dPosY == doctest::Approx(40));
    CHECK(p->params.contains(QStringLiteral("minScore")));   // 规格缺省值已填入
    m.moveNode(QStringLiteral("形状匹配 2"), 100, 200);
    CHECK(m.flow().node(QStringLiteral("形状匹配 2"))->dPosX == doctest::Approx(100));
    CHECK(m.dirty());
    m.markApplied();
    CHECK_FALSE(m.dirty());
}
TEST_CASE("FlowCanvasModel: 连线写边、成环拒绝并给出环上节点、删节点连带删边") {
    FlowCanvasModel m;
    m.load(Flow{}, registry());
    const QString a = m.addNode(QStringLiteral("ImageSource"), QStringLiteral("图像源"), 0, 0);
    const QString b = m.addNode(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), 0, 0);
    const QString c = m.addNode(QStringLiteral("Judge"), QStringLiteral("判定"), 0, 0);
    QString strErr;
    REQUIRE(m.connect(a, b, &strErr));
    REQUIRE(m.connect(b, c, &strErr));
    CHECK(m.flow().edges.size() == 2);
    CHECK_FALSE(m.connect(b, b, &strErr));            // 自环
    CHECK_FALSE(m.connect(a, b, &strErr));            // 重复
    QStringList lstCycle;
    CHECK_FALSE(m.connect(c, a, &strErr, &lstCycle)); // 成环
    CHECK(m.flow().edges.size() == 2);                // 未写入
    CHECK(lstCycle.contains(a)); CHECK(lstCycle.contains(b)); CHECK(lstCycle.contains(c));
    REQUIRE(m.removeNode(b));
    CHECK(m.flow().edges.isEmpty());                  // 两条边都挂在 b 上
    CHECK(m.flow().nodes.size() == 2);
    CHECK(m.renameNode(a, c, &strErr) == false);      // 重名拒绝
    REQUIRE(m.connect(a, c, &strErr));
    REQUIRE(m.renameNode(a, QStringLiteral("相机"), &strErr));
    CHECK(m.flow().edges[0].strFrom == QStringLiteral("相机"));
}
TEST_CASE("FlowCanvasModel: 无坐标方案自动分层布局，X 随拓扑深度单调递增") {
    Flow f;
    for (const char* sz : {"A", "B", "C", "D"}) { FlowNode n; n.strName = QString::fromUtf8(sz); n.strType = QStringLiteral("Template"); f.nodes.push_back(n); }
    f.edges = {{QStringLiteral("A"), QStringLiteral("B")}, {QStringLiteral("B"), QStringLiteral("C")}, {QStringLiteral("A"), QStringLiteral("D")}};
    FlowCanvasModel m;
    m.load(f, registry());
    const Flow& g = m.flow();
    CHECK(g.node(QStringLiteral("A"))->dPosX < g.node(QStringLiteral("B"))->dPosX);
    CHECK(g.node(QStringLiteral("B"))->dPosX < g.node(QStringLiteral("C"))->dPosX);
    CHECK(g.node(QStringLiteral("A"))->dPosX < g.node(QStringLiteral("D"))->dPosX);
    CHECK(g.node(QStringLiteral("B"))->dPosY != g.node(QStringLiteral("D"))->dPosY);   // 同层纵向错开
    CHECK_FALSE(m.dirty());   // 自动布局写回坐标属于载入整理，不算用户改动
}
```
`TestTheme.cpp` 令牌完整性用例：加 `CHECK(darkTokens().colorOnAccent.isValid()); CHECK(lightTokens().colorOnAccent == QColor(QStringLiteral("#FFFFFF")));`。

- [ ] **Step 2: 跑用例确认失败**

- [ ] **Step 3: 实现模型**

`FlowCanvasModel.h` 按上面接口声明；私有：`vision::Flow m_flow; QJsonObject m_baseline; const vision::ToolRegistry* m_pRegistry = nullptr;`。要点：
- `load`：拷贝流程；若**所有**节点 `dPosX==0 && dPosY==0` 且节点数 ≥ 2 → `autoLayout()`；然后 `m_baseline = m_flow.toJson()`。
- `dirty()`：`m_flow.toJson() != m_baseline`。
- `addNode`：名字 = `strDisplay`，已存在则 `strDisplay + " 2"`、`" 3"`… 直到唯一；参数：遍历 `m_pRegistry->paramSpecs(strType)`，`Button` 类型跳过，其余 `params.set(spec.strKey, spec.varDefault)`（`abi::ParamSet` 的写接口是 `set`，读是 `value`/`contains`，已核 `ParamSet.h:13-15`）。
- `connect`：自环 → 「节点 X 自环」；已存在 → 「已有这条连线」；试加边后 `Flow::topoOrder(m_flow, &err)`，若返回条数 != 节点数 → 撤回该边，`pCycleNodes` = 全部节点名减去拓扑序里出现的（Kahn 剩下的恰是环上及其下游），`pErr` = 「连线会成环」；否则保留。
- `removeNode`：删节点 + 所有以它为端点的边。
- `renameNode`：空名/重名拒绝；改节点名与所有边端点。
- `autoLayout`：`depth(n)` = 最长前驱链长度（按 `topoOrder` 顺序递推 `depth = max(depth(pred)) + 1`，无前驱为 0）；同一 depth 内按拓扑序编号 row；`dPosX = 40 + depth*200`，`dPosY = 40 + row*120`。
- `validate`：`Flow::validate(m_flow, m_pRegistry, pErr)`。

`ThemeTokens.h` 加 `QColor colorOnAccent;`（注释：彩底之上的文字色，两套都白；U1-a 终审建议 2 收拢三处白字字面量）；`Theme.cpp` 两套令牌表各加 `t.colorOnAccent = QColor(QStringLiteral("#FFFFFF"));`；`buildPalette` 的 `HighlightedText` 与 QSS 里 `QTabBar::tab:selected`/`::item:selected` 的 `color: white` 改成引令牌；`VerdictBlock.cpp`、`RailBar.cpp` 告警行的 `Qt::white` 改 `t.colorOnAccent`。
`src/09界面/CMakeLists.txt` 加 `编辑器/FlowCanvasModel.h/.cpp`，`target_include_directories` 加 `${CMAKE_CURRENT_SOURCE_DIR}/编辑器`。

- [ ] **Step 4: 全量用例绿、零警告；GUI 冒烟 12 秒确认令牌改动无回归**

- [ ] **Step 5: Commit**
```bash
git -c core.quotepath=false add "src/09界面/编辑器/FlowCanvasModel.h" "src/09界面/编辑器/FlowCanvasModel.cpp" "src/09界面/主题/ThemeTokens.h" "src/09界面/主题/Theme.cpp" "src/09界面/运行画面/VerdictBlock.cpp" "src/09界面/运行画面/RailBar.cpp" "src/09界面/CMakeLists.txt" src/tests/TestFlowCanvasModel.cpp src/tests/TestTheme.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(ui): 画布纯模型（去重命名/成环拒绝/自动布局）与 colorOnAccent 令牌（U1-b Task 2）"
```

---

### Task 3: `FlowCanvas` 场景层——`NodeItem` / `PortItem` / `WireItem` / `FlowCanvas`

**Files:**
- Create: `src/09界面/编辑器/NodeItem.h/.cpp`、`src/09界面/编辑器/WireItem.h/.cpp`、`src/09界面/编辑器/FlowCanvas.h/.cpp`（`PortItem` 与 `NodeItem` 同文件）
- Modify: `src/09界面/CMakeLists.txt`
- Test: 无自动化用例（界面类，裁定 4）；闸门 = 零警告 + 全量绿 + Task 5 的编辑器冒烟与截图

**Interfaces:**
- Consumes: `FlowCanvasModel`（Task 2 全部方法）、`ToolCatalog::info(type).strDisplay/category`、`ToolCatalog::categoryColor(category, tokens)`、`vision::NodeBrief{strNode,status,nUs,bOk}`（`DisplayPack.h`）、`Theme::instance().tokens()/changed`。
- Produces:
  ```cpp
  class FlowCanvas : public QGraphicsView {
      Q_OBJECT
  public:
      explicit FlowCanvas(QWidget* pParent = nullptr);
      void setModel(FlowCanvasModel* pModel);          // 不拥有；setModel 后 rebuildScene()
      void rebuildScene();                              // 按模型全量重建 item（节点/连线/坐标）
      void applyBriefs(const QVector<vision::NodeBrief>& vecNodes);   // 运行态着色 + 体内两行文字；未出现的节点灰
      void clearBriefs();                               // 换工位/拓扑应用后全部灰
      QString selectedNode() const;                     // 单选节点名，多选或无选中返回空
      void setSelectionLocked(bool bLocked);            // ROI 编辑期：拒绝选中变化与删除
      void highlightCycle(const QStringList& lstNodes); // 成环拒绝时红框闪一下（QTimer 800 ms 后清）
      void fitAll();                                    // F 键 / 工具栏「适配」
  signals:
      void modelChanged();                              // 任何写模型的动作之后（加/删/连/断/移/改名）
      void nodeSelected(const QString& strNode);        // 单选变化；空串 = 取消选中
      void rejected(const QString& strReason);          // 成环/重名等被拒的一句话，工具栏提示区显示
  protected:
      void dragEnterEvent/dragMoveEvent/dropEvent   // 接受 MIME application/x-quartz-tooltype，drop 处 addNode
      void wheelEvent          // Ctrl 无关：滚轮缩放 0.25–3×，以鼠标为中心
      void keyPressEvent       // Delete 删选中节点/连线；F 适配；空格按下进入平移模式
      void mousePressEvent/mouseMoveEvent/mouseReleaseEvent   // 空格+左键或中键平移；从右端口拖出临时连线
      void contextMenuEvent    // 节点：重命名/删除/复制参数；连线：删除；空白：适配全图/自动布局
  };
  ```

- [ ] **Step 1: `NodeItem` / `PortItem`**

`NodeItem : QGraphicsObject`（要发信号用 QObject 派生）：
- 尺寸 `kNodeW = 150`、标题条高 `kHeadH = 24`、体高 `kBodyH = 44`；`boundingRect()` = `(-2,-2,kNodeW+4,kHeadH+kBodyH+4)`（留选中外框）。
- `paint()`：圆角 6 矩形，面板底 `colorPanel`；标题条填 `ToolCatalog::categoryColor`，标题文字 `colorOnAccent`、加粗；体内两行 `colorTextDim`：第一行 `m_strLine1`（缺省「未跑」），第二行 `m_strLine2`（耗时）；边框 1.5px：`m_state` 为 Ok → `colorOk`、Ng → `colorNg`、Unrun → `colorBorder`；`isSelected()` 时再画 2px `colorSelected` 外框（内缩 -1）。
- `setBrief(const NodeBrief&)`：`status==Timeout` → 第一行「超时」边框 `colorSelected`（琥珀，与 RailBar 一致）；`bOk` → 「OK」绿；否则「NG」红；第二行 `QString::number(nUs/1000.0,'f',1)+" ms"`。`clearBrief()` 回灰。
- 两个 `PortItem : QGraphicsEllipseItem`（直径 10，`colorAccent` 填、`colorImageBg` 描边）：左 `(-5, kHeadH+kBodyH/2-5)`，右 `(kNodeW-5, …)`；`PortItem` 存 `bOutput` 与父 `NodeItem*`；`setAcceptHoverEvents(true)`，悬停放大到 14。
- `ItemIsMovable | ItemIsSelectable | ItemSendsGeometryChanges`；`itemChange(ItemPositionHasChanged)` 时 emit `moved(name, pos)`（FlowCanvas 连到 `model->moveNode` + 连线重算；释放鼠标时才发 `modelChanged`，避免每像素触发脏检查）。
- 双击标题：emit `renameRequested(name)`。
- 主题切换：`FlowCanvas` 订阅 `Theme::changed` 后对全部 item `update()`；颜色每次 `paint` 时从 `Theme::instance().tokens()` 现取，不缓存。

- [ ] **Step 2: `WireItem : QGraphicsPathItem`**

- 存 `strFrom/strTo` 与两端 `PortItem*`；`updatePath()`：起点 = 右端口中心，终点 = 左端口中心，控制点 `(x0 + dx*0.5, y0)` 与 `(x1 - dx*0.5, y1)`，`dx = max(60, |x1-x0|)`；`QPen` 2px `colorAccent`，`m_bDownstreamNg` 为真时 `colorNg`；`hoverEnter` 时 3px；`ItemIsSelectable`，选中时 `colorSelected`。
- `shape()` 用 `QPainterPathStroker` 宽 10 生成，方便点选。
- 临时连线（拖拽中）也是一条 `WireItem`，终点跟随鼠标，`setDashed(true)`。

- [ ] **Step 3: `FlowCanvas`**

- 构造：`setScene(new QGraphicsScene(this))`、`setRenderHint(Antialiasing)`、`setDragMode(RubberBandDrag)`、`setTransformationAnchor(AnchorUnderMouse)`、`setAcceptDrops(true)`、`setBackgroundBrush` 在 `drawBackground()` 里自绘：底 `colorImageBg`，每 16px 一个 1px 网点 `colorBorder`（按当前缩放只在 ≥0.5× 时画）。
- `rebuildScene()`：`scene()->clear()`；按 `m_pModel->flow().nodes` 建 `NodeItem`（`setPos(dPosX,dPosY)`），按 edges 建 `WireItem`；`m_mapNodes[name] = item`。
- 拖放：`dropEvent` 取 MIME 文本 = 类型名，`ToolCatalog::info(type).strDisplay` 作为显示名，`m_pModel->addNode(type, display, scenePos)`，建 item，`emit modelChanged()`。
- 连线：`mousePressEvent` 命中 `PortItem` 且 `bOutput` → 建临时线；`mouseMoveEvent` 更新终点；`mouseReleaseEvent` 命中输入端口 → `m_pModel->connect(from, to, &err, &cycle)`：成功建正式线 + `modelChanged`；失败 `emit rejected(err)`，若 `cycle` 非空 `highlightCycle(cycle)`。任何情况删临时线。
- 删除：`keyPressEvent(Delete)`：`m_bSelectionLocked` 时忽略；选中的 `WireItem` → `disconnect`；选中的 `NodeItem` → `removeNode`（连带删该节点的所有 `WireItem`）；`modelChanged`。
- 重命名：`QInputDialog::getText` → `renameNode`，失败 `rejected(err)`；成功更新 item 与 `m_mapNodes`。
- 右键菜单「复制参数」：把节点 `params` 存进 `m_copiedParams`；「粘贴参数」只对同类型节点启用，逐键 `params.set`（草稿；`abi::ParamSet` 的写接口是 `set`），`modelChanged`。
- 缩放：`wheelEvent` 按 `1.15^delta` 缩放并夹在 `[0.25, 3.0]`；`fitAll()` = `fitInView(scene()->itemsBoundingRect().adjusted(-40,-40,40,40), KeepAspectRatio)` 后若缩放 > 1 则复位为 1。
- 平移：空格按下 `setDragMode(ScrollHandDrag)`，松开恢复 `RubberBandDrag`；中键同。
- 选中：`scene()->selectionChanged` → 若恰好一个 `NodeItem` 选中 `emit nodeSelected(name)`，否则 `emit nodeSelected(QString())`；`m_bSelectionLocked` 为真时把选中恢复为锁定时的节点（`blockSignals` 内 `setSelected`）。
- `applyBriefs`：按 `strNode` 找 item → `setBrief`；不在列表的 `clearBrief`；连线：`m_bDownstreamNg = (下游节点 brief 存在 && !bOk && status != Timeout)`。

- [ ] **Step 4: CMake 登记、零警告、全量绿**

- [ ] **Step 5: Commit**
```bash
git -c core.quotepath=false add "src/09界面/编辑器/NodeItem.h" "src/09界面/编辑器/NodeItem.cpp" "src/09界面/编辑器/WireItem.h" "src/09界面/编辑器/WireItem.cpp" "src/09界面/编辑器/FlowCanvas.h" "src/09界面/编辑器/FlowCanvas.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): 节点画布场景层——N1 卡片节点、贝塞尔连线、拖放/连线/删除/缩放/平移（U1-b Task 3）"
```

---

### Task 4: `ToolBox` / `EditorToolBar` / `PreviewStrip`

**Files:**
- Create: `src/09界面/编辑器/ToolBox.h/.cpp`、`src/09界面/编辑器/EditorToolBar.h/.cpp`、`src/09界面/编辑器/PreviewStrip.h/.cpp`、`src/09界面/运行画面/TriggerModeText.h`
- Modify: `src/09界面/运行画面/RunWindow.cpp`（改用 `TriggerModeText.h`，删本地映射）、`src/09界面/CMakeLists.txt`
- Test: 无自动化用例（界面类）；`TriggerModeText.h` 是纯函数但四行映射不值得单独用例——在 `TestToolCatalog.cpp` 末尾加一条 `TEST_CASE("triggerModeText: 四种模式中文且未知回退")`（+1 用例）

**Interfaces:**
- Consumes: `ToolCatalog::all()/categoryName/categoryColor`、`HalconView` 全部公开方法与 `roiEdited/roiEditCancelled` 信号、`RecordView`、`abi::CheckItem`、`checkItemRows()`（`CheckItemRows.h`）、`vision::TriggerMode` 与 `triggerModeName`。
- Produces:
  ```cpp
  // TriggerModeText.h（inline，两窗口共用）
  inline QString triggerModeText(vision::TriggerMode mode);   // Continuous→连续 Hardware→硬触发 Software→软触发 Comm→通信，其它回退 triggerModeName
  class ToolBox : public QWidget {            // QTreeWidget：一级 = 类别（可折叠），二级 = 工具（色块 + 中文名）；顶部 QLineEdit 过滤
      void setHiddenTypesShown(bool);         // Template 缺省隐藏（ToolInfo::bHiddenByDefault）
      // 拖拽：QTreeWidget::mimeData 重载，MIME application/x-quartz-tooltype = 类型名；startDrag 用 Qt::CopyAction
  };
  class EditorToolBar : public QWidget {
      void setStations(const QStringList& lst);    // 下拉；单工位时下拉禁用
      QString currentStation() const;
      void setApplyPending(bool bPending);         // 「应用到运行」高亮（主色底 colorOnAccent 字）与否
      void setHint(const QString& strText, bool bError);   // 右侧提示区，bError 用 colorNg
  signals:
      void stationChanged(const QString&);
      void trialRunClicked(); void applyClicked(); void saveClicked(); void themeClicked();
  };
  class PreviewStrip : public QWidget {
      HalconView* view();                          // 供 FlowEditController 做 ROI 编辑与训练（currentFrame）
      void showRecord(const RecordView& v, const QString& strNode);   // 设 setNodeFilter(strNode) 后 showRecord；摘要行 = 该节点检查项「名 实测 判定」用 checkItemRows 过滤
      void setRoiButtonsVisible(bool);             // 确定/取消 只在 ROI 编辑期可见
      void setFrozen(bool); bool frozen() const;   // 转发到 view + 按钮态（QSignalBlocker）
  signals:
      void roiAccept(); void roiCancel(); void freezeToggled(bool);
  };
  ```

- [ ] **Step 1: `TriggerModeText.h` + 用例**

把 U1-a 修复波加在 `RunWindow.cpp` 的映射函数原样抽成 `inline QString triggerModeText(vision::TriggerMode mode)`，`RunWindow.cpp` 改调它。用例（`TestToolCatalog.cpp` 末尾）：
```cpp
TEST_CASE("triggerModeText: 四种模式中文且未知回退") {
    using quartz::vision::TriggerMode;
    CHECK(quartz::ui::triggerModeText(TriggerMode::Continuous) == QStringLiteral("连续"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Hardware) == QStringLiteral("硬触发"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Software) == QStringLiteral("软触发"));
    CHECK(quartz::ui::triggerModeText(TriggerMode::Comm) == QStringLiteral("通信"));
    CHECK_FALSE(quartz::ui::triggerModeText(static_cast<TriggerMode>(99)).isEmpty());
}
```

- [ ] **Step 2: `ToolBox`**

`QTreeWidget` 子类（或包一层），`setHeaderHidden(true)`、`setDragEnabled(true)`、`setDragDropMode(DragOnly)`；按 `ToolCatalog::all()` 分组：一级项文字 `categoryName`，二级项 `setIcon(dotIcon(categoryColor))`（复用 U1-a 修复波 `RailBar.cpp` 的图标圆点做法——抽成 `主题/DotIcon.h` 的 `inline QIcon dotIcon(const QColor&)` 供两处共用，`RailBar.cpp` 改调它）+ `strDisplay`，`setData(0, Qt::UserRole, strType)`；`bHiddenByDefault` 的项按开关隐藏。搜索框 `textChanged` → 逐项 `setHidden(!name.contains(text))`，类别项在全部子项隐藏时也隐藏。`mimeData()` 重载返回 `application/x-quartz-tooltype` = 类型名（只对二级项）。

- [ ] **Step 3: `EditorToolBar`**

水平布局（高 44，与 `TopBar` 同风格，chip 样式沿用 QSS）：产品名「Quartz 编辑器」（`colorAccent`）· 方案名 chip · 工位 `QComboBox` · 弹簧 · 「试跑一帧」· 「应用到运行」（`setApplyPending(true)` 时 `setProperty("primary", true)` + `style()->polish()`，QSS 加 `QPushButton[primary="true"] { background: 主色; color: colorOnAccent; }`——在 `Theme.cpp` 的按钮段补这一规则）· 「保存」· 「☾/☀」· 提示 `QLabel`（`bError` 时 `colorNg`，5 秒自清 `QTimer`）。

- [ ] **Step 4: `PreviewStrip`**

垂直布局：顶部一行（「预览 · <节点>」标签 · 弹簧 · 「确定」「取消」（缺省隐藏）· 「冻结」可勾选按钮）；中间 `HalconView`（`setMinimumHeight(160)`）；底部摘要 `QLabel`（该节点检查项「名 实测 判定」用 `·` 连接，无检查项显示「—」）。`showRecord(v, strNode)`：`m_pView->setNodeFilter(strNode); m_pView->showRecord(v);` 摘要用 `checkItemRows(v.pDisplay ? v.pDisplay->items : {}, strNode)` 取行文本。「确定/取消」直接转发信号（不自己调 `endRoiEdit`，由 `FlowEditController` 统一收尾，与 S1-b 一致）。

- [ ] **Step 5: CMake、零警告、全量绿（用例 +1）；Commit**
```bash
git -c core.quotepath=false add "src/09界面/编辑器/ToolBox.h" "src/09界面/编辑器/ToolBox.cpp" "src/09界面/编辑器/EditorToolBar.h" "src/09界面/编辑器/EditorToolBar.cpp" "src/09界面/编辑器/PreviewStrip.h" "src/09界面/编辑器/PreviewStrip.cpp" "src/09界面/运行画面/TriggerModeText.h" "src/09界面/主题/DotIcon.h" "src/09界面/运行画面/RunWindow.cpp" "src/09界面/运行画面/RailBar.cpp" "src/09界面/主题/Theme.cpp" "src/09界面/CMakeLists.txt" src/tests/TestToolCatalog.cpp DEVLOG.md
git commit -m "feat(ui): 工具箱、编辑器顶栏、预览条与触发模式中文共用头（U1-b Task 4）"
```

---

### Task 5: `FlowEditController` 组装——草稿/应用/保存/关闭、ROI 编辑链、训练链

**Files:**
- Create: `src/09界面/编辑器/FlowEditController.h/.cpp`
- Modify: `src/09界面/CMakeLists.txt`
- Test: 无自动化用例（界面类）；闸门 = 零警告 + 全量绿 + 冒烟（Task 6 接线后：打开/关闭编辑器、主题切换两次）+ 截图（Task 7）

**Interfaces:**
- Consumes: Task 2–4 的全部类；`PropertyPanel`（可编辑模式：`showNode/refresh/applyRoi/station/node` + 信号 `roiEditRequested/buttonPressed/paramCommitted`）；`HalconView::beginRoiEdit/endRoiEdit/roiEditing/currentFrame/setFrozen/frozen`；`Solution::replaceFlow/setParam/isDirty/save/station`；`foundation::Paths::recipes()/ensureDir`；`QZ_LOGI/QZ_LOGW`。
- Produces:
  ```cpp
  class FlowEditController : public QMainWindow {
      Q_OBJECT
  public:
      FlowEditController(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strSolutionPath, QWidget* pParent = nullptr);
      using ApplyTopologyFn = std::function<bool(const QString& strStation, QString* pErr)>;   // main.cpp：stopAll → build → … → startAll
      using SoftTriggerFn   = std::function<bool(const QString& strStation)>;                  // main.cpp：runner(strStation)->softTrigger()
      void setApplyTopology(ApplyTopologyFn fn);
      void setSoftTrigger(SoftTriggerFn fn);
      void openStation(const QString& strStation, const QString& strNode = QString());        // 运行画面「编辑流程」带当前工位/节点打开
  signals:
      void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);   // 转发 PropertyPanel::paramCommitted，供运行画面刷新只读参数页签
      void topologyApplied(const QString& strStation);                                              // replaceFlow + fnApplyTopology 都成功之后
  public slots:
      void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);   // 同 RunWindow 的签名，main.cpp 把 DisplayThrottle::flushed 也连到这里
  protected:
      void closeEvent(QCloseEvent*) override;
  };
  ```

- [ ] **Step 1: 布局（E1）**

中央 `QSplitter(Horizontal)`：左 `ToolBox`（初始 200，最小 160）| 中 `QSplitter(Vertical){ FlowCanvas | PreviewStrip }`（初始 520/220，预览可拖到窗口一半，`setCollapsible(0,false)`）| 右 `PropertyPanel`（初始 360，`setReadOnly(false)`）；顶部 `EditorToolBar` 作 `QMainWindow` 的 `menuWidget()` 或第一行布局；`resize(1500, 900)`；标题「Quartz 编辑器 · <方案名>」。

- [ ] **Step 2: 草稿与工位切换**

- `m_model`（`FlowCanvasModel`）+ `m_pCanvas->setModel(&m_model)`；`loadStation(strStation)`：`m_model.load(solution.station(s)->flow, registry)`、`rebuildScene`、`clearBriefs`、`m_pProps->showNode(s, QString())`、`m_pPreview` 清空、`setApplyPending(m_model.dirty())`。
- 工具栏 `stationChanged` → 若 `m_model.dirty()` 先问「当前工位有未应用的拓扑改动：应用 / 丢弃 / 取消」（`QMessageBox` 三键），取消则把下拉恢复（`QSignalBlocker`）。
- `FlowCanvas::modelChanged` → `setApplyPending(m_model.dirty())`；`FlowCanvas::rejected(str)` → `setHint(str, true)`。
- `FlowCanvas::nodeSelected(strNode)` → 若节点在**已应用**的方案里（`solution.station(s)->flow.node(strNode)` 非空）`m_pProps->showNode(s, strNode)`，否则 `showNode(s, QString())` 并 `setHint("该节点尚未应用到运行，先点「应用到运行」再改参数", false)`；同时 `m_strPreviewNode = strNode`，下一条 `onFlushed` 起预览只显示该节点叠加。

- [ ] **Step 3: 应用到运行、试跑、保存**

- 「应用到运行」：`m_model.validate(&err)` 失败 → `setHint(err, true)` 返回；`solution.replaceFlow(s, m_model.flow(), registry, &err)` 失败 → 提示；成功后若 `m_fnApplyTopology`：`setHint("正在应用…")`，调它；失败 → `QMessageBox::warning`（原因）+ `setHint(err, true)`（方案已改但运行未跟上，文案明说「方案已更新，运行重建失败：…」）；成功 → `m_model.markApplied()`、`setApplyPending(false)`、`setHint("已应用")`、`emit topologyApplied(s)`。没注入回调（无头/测试）时只做 `replaceFlow`。
- 「试跑一帧」：工位 `trigger == Software` 且 `m_fnSoftTrigger` → 调用，失败提示「工位未运行或不是软触发」；`Continuous/Hardware` → `setHint("连续/硬触发模式下画面即实时", false)`。
- 「保存」：`solution.save(strSavePath, &err)`，路径规则与 `RunWindow::closeEvent` 相同（空串 → `Solution::defaultPath()`）；成功 `setHint("已保存 <路径>")`，失败弹框。
- 「主题」→ `Theme::instance().toggle()`。

- [ ] **Step 4: ROI 编辑链（恢复 S1-b Ruling 15，逐条对照旧 `MainWindow::onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi`，`git show 05ad4de:src/09界面/运行画面/MainWindow.cpp` 338–458 行可读原文）**

- `PropertyPanel::roiEditRequested(key, shape, roi)` → `m_pPreview->view()->beginRoiEdit(shape, roi)`；**之后**若 `roiEditing()` 为真：钉住 `m_strRoiKey/m_strRoiStation/m_strRoiNode`（取 `m_pProps->station()/node()`）；若预览未冻结则 `setFrozen(true)` 并记 `m_bRoiAutoFroze = true`；`m_pPreview->setRoiButtonsVisible(true)`；`m_pCanvas->setSelectionLocked(true)`；`m_pToolBar` 的工位下拉禁用；把中列竖向 `QSplitter` 的预览份额拉到一半（设计 §6.4「底部预览拉高」：记下拉高前的 `sizes()`，收尾时还原）。
- `PreviewStrip::roiAccept/roiCancel` → `view()->endRoiEdit(true/false)`（按钮只做这一件事）。
- `HalconView::roiEdited(roi)`：先把三元组取到局部再清成员；`unfreezeAfterRoi()`；按钮隐藏、解锁选中、下拉恢复；若 `m_pProps->station()/node()` 与钉住的不一致，`QZ_LOGW` 并 `showNode` 回去；`m_pProps->applyRoi(key, roi)`。
- `HalconView::roiEditCancelled()`：清三元组、解锁、`unfreezeAfterRoi()`、按钮隐藏（`beginRoiEdit` 同步失败也走这里，不弹框）。
- `unfreezeAfterRoi()`：只解本流程加的冻结（`m_bRoiAutoFroze`），并同步预览条按钮态。

- [ ] **Step 5: 训练链（恢复旧 `MainWindow::onDrawerButton/trainCurrentNode`，原文 460–575 行）**

`PropertyPanel::buttonPressed(key)`：`key != "train"` 忽略；`trainCurrentNode(&err, &refPath)`：取 `m_pProps->station()/node()`；`m_pPreview->view()->currentFrame()` 为空 → 「当前没有可用的图，先让工位跑一帧或取消冻结」；`Paths::recipes() + "/assets/" + station` 建目录（`Paths::ensureDir`）；`pFrame->hoImage.WriteImage("png", 0, full.toStdString().c_str())`（`HException` 与 `...` 两段 catch）；`setParam(refImage, "assets/<站>/<节点>.ref.png")`，再 `setParam(trainRequest, 旧值+1)`（旧值从 `solution.station(s)->flow.node(n)->params.value("trainRequest", 0)` 取）；成功 `m_pProps->refresh()` + `QMessageBox::information`（文案沿用旧版：「已保存参考图并提交训练请求：<路径>  建模在下一轮由工位线程执行，请看画布该节点的颜色确认结果」）；失败 `QMessageBox::warning`。

- [ ] **Step 6: 记录流、参数提交转发、关闭**

- `onFlushed(s, latest, counters)`：`s != 当前工位` 忽略；`m_pCanvas->applyBriefs(latest.pDisplay ? latest.pDisplay->nodes : {})`；`m_pPreview->showRecord(latest, m_strPreviewNode)`（冻结由 `HalconView` 自己处理）。
- `PropertyPanel::paramCommitted(key)` → `emit paramCommitted(m_pProps->station(), m_pProps->node(), key)`；同时若该键属于当前预览节点，不需要额外动作（下一帧叠加自然更新）。
- `closeEvent`：ROI 编辑中先 `endRoiEdit(false)`；`m_model.dirty()` → 「应用 / 丢弃 / 取消」（应用失败则不关）；然后 `solution.isDirty()` → 按 `RunWindow::closeEvent` 同款保存（失败弹框但不阻止关闭）；`pEvent->accept()`。窗口是 `main.cpp` 持有的单例，关闭 = 隐藏（`setAttribute(Qt::WA_DeleteOnClose, false)`）。
- 主题：整窗靠 QSS；`FlowCanvas` 已订阅 `Theme::changed`。

- [ ] **Step 7: CMake、零警告、全量绿；Commit**
```bash
git -c core.quotepath=false add "src/09界面/编辑器/FlowEditController.h" "src/09界面/编辑器/FlowEditController.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): 流程编辑器窗口——E1 组装、草稿应用、ROI 编辑链与训练链恢复（U1-b Task 5）"
```

---

### Task 6: 组合根接线与运行画面联动

**Files:**
- Modify: `src/10应用/main.cpp`、`src/09界面/运行画面/RunWindow.h`、`src/09界面/运行画面/RunWindow.cpp`
- Test: 无新用例；无头 `pass=20` 不变；冒烟：运行画面 → 「编辑流程」→ 编辑器打开 → 拖入一个节点 → 应用到运行 → 运行画面左栏节点表刷新 → 改一个参数 → 运行画面「参数」页签值跟着变 → 关闭编辑器 → 主题切换两次 → 12 秒无 ERROR

**Interfaces:**
- Consumes: `FlowEditController`（Task 5）、`SolutionAssembler::stopAll/build/bindSolution/setPublisher/setCameraLinkCallback/startAll/runner`（先 Read `SolutionAssembler.h` 确认 `runner()` 可见性；若为私有，加一个公开的 `bool softTrigger(const QString& strStation)` 转发）、`Solution::setFlowChanged`、`DisplayThrottle::flushed`、`RailBar::setNodeNames`、`PropertyPanel::refresh`。
- Produces（`RunWindow` 新增）:
  ```cpp
  public slots:
      void onFlowChanged(const QString& strStation);   // 重播种左栏节点表（setNodeNames 按新 flow 的 topoOrder）、清该工位缓存记录、当前工位则 HalconView::clear() + 判定块 Idle
      void refreshParams();                            // m_pProps->refresh()
  ```

- [ ] **Step 1: `main.cpp` 抽 `assembleAndStart()`**

把现有「`assembler.build(solution, camTemplate, &err)` → `bindSolution` → `setPublisher(bridge.publisher())` → `setCameraLinkCallback(...)` → `startAll`」原序抽成本文件静态函数 `static bool assembleAndStart(SolutionAssembler&, Solution&, const SimCameraConfig&, SignalBridge&, AlarmBridge&, QString* pErr)`，启动路径改调它（行为不变，装配失败/启动失败的弹框与退出码保持原样）。

- [ ] **Step 2: 创建编辑器并注入能力**

`RunWindow window(...)` 之后：
```cpp
quartz::ui::FlowEditController editor(solution, registry, strSolutionPath);   // 声明在 window 之后：先于 window 析构，两者都持 solution 引用
editor.setApplyTopology([&](const QString& strStation, QString* pErr) {
    // 20260907 ZJH 设计 §7：应用拓扑 = 停机 → 按新方案重装 → 重启。几百毫秒无帧，编辑器顶栏已明示
    assembler.stopAll();
    return assembleAndStart(assembler, solution, camTemplate, bridge, alarmBridge, pErr);
});
editor.setSoftTrigger([&assembler](const QString& strStation) { auto* pRunner = assembler.runner(strStation); return pRunner && pRunner->softTrigger(); });
QObject::connect(&throttle, &DisplayThrottle::flushed, &editor, &FlowEditController::onFlushed);
QObject::connect(&window, &RunWindow::editFlowRequested, &editor, [&] { editor.openStation(window.currentStation(), window.currentNode()); editor.show(); editor.raise(); editor.activateWindow(); });
QObject::connect(&editor, &FlowEditController::paramCommitted, &window, [&window](const QString&, const QString&, const QString&) { window.refreshParams(); });
solution.setFlowChanged([&window](const QString& strStation) { window.onFlowChanged(strStation); });
```
删除 U1-a 的「编辑器将在下一切片提供」占位 connect。`RunWindow` 需要暴露 `currentStation()/currentNode()`（转发 `RailBar`）。

- [ ] **Step 3: `RunWindow::onFlowChanged/refreshParams`**

`onFlowChanged(s)`：`m_mapLatest.remove(s)`（先 Read 缓存成员的真实名字）；按 `solution.station(s)->flow` 的 `Flow::topoOrder` 结果 `m_pRail->setNodeNames(s, lst)`；若 `s == m_pRail->currentStation()`：`m_pView->clear()`、`m_pVerdict->setIdle()`、`m_pChecks->clear()`（Read 头文件取实际方法名）、`m_pProps->showNode(s, QString())`、底栏提示「工位 s 流程已更新」。`refreshParams()`：`m_pProps->refresh()`。

- [ ] **Step 4: 零警告、全量绿、无头 `pass=20`、冒烟全程；Commit**
```bash
git -c core.quotepath=false add src/10应用/main.cpp "src/09界面/运行画面/RunWindow.h" "src/09界面/运行画面/RunWindow.cpp" DEVLOG.md
git commit -m "feat(app): 编辑器接入组合根——应用拓扑重装、试跑软触发、运行画面流程/参数联动（U1-b Task 6）"
```

---

### Task 7: 收尾——截图、验收记录、README、HANDOFF

**Files:**
- Create: `docs/验收记录-U1b.md`、`docs/images/u1b-editor-dark.png`、`docs/images/u1b-editor-light.png`
- Modify: `src/09界面/README.md`（新增 `编辑器/` 一节与文件表）、`HANDOFF.md`、`DEVLOG.md`、`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`（末尾执行后记）

- [ ] **Step 1: 截图**

`build/Debug/quartz.exe --solution recipes/default.json` → 点「编辑流程」→ 拖入「卡尺」并连到「形状匹配」→ 选中它。DPI 感知截图（PowerShell `SetProcessDPIAware` + 按 PID `EnumWindows` + `GetWindowRect` + `CopyFromScreen`，找标题含「编辑器」的窗口）深浅各一张（浅色用 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f`，截完 `/d dark /f`）。Read 核对：三栏 + 预览条、节点标题类别色、连线、选中琥珀框、属性面板可编辑控件、工具栏「应用到运行」高亮。

- [ ] **Step 2: 验收记录**

结构照 `docs/验收记录-U1a.md`：结果一览（实测用例数、无头、冒烟、截图链接）、裁定表（台账）、评审链、终审节（留给控制端填）、人工验收清单（设计 §9 末尾那七条：拖节点、连线、成环拒绝、改参数立即生效、应用拓扑后运行画面左栏刷新、深浅切换即时且重启记住、ROI 在图编辑与训练——能从截图/冒烟核实的 ✅ 附证据，其余 ☐ 附步骤）、遗留（U1-a defer 到 U1-b 的 M8/⑦/⑧/m11/相机行的去向）、环境备注。

- [ ] **Step 3: README / HANDOFF / 执行后记 / DEVLOG；Commit**
```bash
git -c core.quotepath=false add "docs/验收记录-U1b.md" docs/images/u1b-editor-dark.png docs/images/u1b-editor-light.png "src/09界面/README.md" HANDOFF.md DEVLOG.md docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md
git commit -m "docs(ui): U1-b 验收记录、截图与收尾"
```

---

## 执行后记（2026-09-07，T7 回写；整链 opus 终审与修复波落地后仍需控制端补最后一行）

| 任务 | 提交 | 评审结论 | 用例数 |
|---|---|---|---|
| T1 `Solution::replaceFlow` + `FlowChangedFn` | `fa398fd` | 通过（0 C / 0 I / 4 M） | 195 + 1 skip，2578 断言 |
| T2 `FlowCanvasModel` + `colorOnAccent` 令牌 | `b1a85cb` | 通过（0 C / 0 I / 5 M） | 198 + 1 skip，2613 断言 |
| T3 `FlowCanvas` 场景层 | `492cab6` + `5116e6f`（修复轮 1） | 首轮 opus Needs fixes（1 C / 4 I / 11 M）→ 修复轮 1 全部落地（M10 留终审）→ opus 复审 Approved（新 Minor 5 条） | 201 + 1 skip，2633 断言 |
| T4 `ToolBox`/`EditorToolBar`/`PreviewStrip` | `735e47a` | 通过（0 C / 0 I / 4 M） | 200 + 1 skip，2623 断言 |
| T5 `FlowEditController` 组装 | `74b78fd`+`38bb622`，修复轮 1 `cb1d9b6` | 首轮 opus Needs fixes（0 C / 5 I / 5 M）→ 修复轮 1 全部落地（M5 记录不改）→ **复审与 T7 并行进行中（Ruling 18），结论未落盘** | 201 + 1 skip，2633 断言 |
| T6 组合根接线 | `91a8329` | 通过（0 C / 2 I 跟进 / 2 M：I1→终审修复波固定项 F1，I2→T7 已补运行时验证） | 201 + 1 skip，pass=20 |
| T7 本收尾 | 见本次提交（`docs(ui): U1-b 验收记录、截图与收尾`） | 纯文档 + 一次性驱动程序（未改动任何 `.cpp`/`.h`/`CMakeLists.txt`），未派单独评审，随整链终审一并抽查 | 201 + 1 skip，2633 断言（未新增用例） |
| **整链终审 + 修复波** | 终审 `11cfde9`；修复波 `f1919d4`；结项微轮见 git log『结项微轮』 | 终审：可结项——修复后可（0 C / 5 I / 12 M）；修复波复审（opus）：Approved（留 6 条 Minor，①②③④⑥ 已在结项微轮修复，⑤ defer U1-c），见 `docs/验收记录-U1b.md` §4 | 203 + 1 skip，2652 断言 |

**与计划的偏差**：

1. **T7 Step 1 未按计划字面「拖入『卡尺』并连到『形状匹配』」截图**——Ruling 18 明文「截图用 `.tmp_test` 里的驱动程序 + 含额外节点的临时方案副本，不合成拖放」，与 T3/T5 报告里反复强调的同一条纪律一致（「合成拖放事件会挂 OLE」）。实际做法：用一次性驱动程序把 `recipes/t1_demo.json`（T1 交付的七算子示例方案）的副本跑起来，选中已存在的「找圆」节点截图，而不是现场拖入新节点——画面上呈现的「多节点分支/汇聚流程」效果与计划意图（展示一个内容丰富的画布）等价，只是「新增节点」这个动作被替换成「选用一份已经内容丰富的方案」。
2. **T7 顺带补上了 T6 评审遗留的运行时验证缺口**——`paramCommitted → refreshParams` 这条链在 T6 报告里明确记录「未经运行时验证」（concern 2），计划原文的 Step 1/2 都没有提到要补这项测试；T7 在同一个驱动程序里追加了参数编辑 + 只读页签文字比对的验证步骤（`PARAM_VERIFY result=PASS`），使这条链从「编译期签名匹配」升级为「运行时证实生效」。
3. **T3 首轮 opus 评审抓到 1 Critical（`contextMenuEvent` 不收临时连线导致 UAF/画布卡死）**，印证了 Ruling 3 把 T3/T5 定为 opus 评审（理由：QGraphicsView 交互多、无用例护栏）是正确的成本投入——sonnet 评审在 T1/T2/T4/T6 这类有用例或纯数据逻辑的任务上零 Critical/Important，而两个无用例护栏的 GUI 交互任务（T3/T5）opus 首轮各抓到 1 C+4 I、0 C+5 I，说明"界面类无自动化用例"（Global Constraints 沿用 S1-b 裁定 4）这条方针确实把发现语义缺陷的责任压在了评审模型能力上，选对模型比省评审成本更重要。
4. **T5→T6 之间浮现一类计划未预见的产品语义问题**：T5 报告发现 `FlowEditController::closeEvent` 的关窗自动存在当时看来"逻辑上应该会触发"，但直到 T6 的一次性冒烟程序才第一次**真实触发**并因此意外把测试改动写进了 `build/Debug/recipes/default.json`（构建产物，非源文件，已复原）——这类"代码路径存在但从未被实际数据流走过"的缺口，同 U1-a 遗留的多个界面语义缺陷一样，只有真跑起来（冒烟/驱动程序）才会暴露，静态评审看不出来。
5. **T5 首轮评审的 I3（三处 `findChild` 绕过内部控件）被要求改成正式公开接口**（`PreviewStrip::setFreezeEnabled`/`EditorToolBar::setStationEnabled`+`setCurrentStation`/`FlowCanvas::selectNode`），而不是接受"能用就行"的绕过方案——修复轮 1 落地后，这三个接口反过来成了 T7 截图驱动程序能够干净利落地选中节点、不必自己再绕 `findChild` 摸私有控件的基础，一次"評審从严"的investment 在两个任务之后就已经回本。
6. **T7 截图过程中意外发现一处与本计划任务边界无关、但值得记录的界面缺陷**：`PropertyPanel`/`StatsPanel` 的 `QTreeWidget` 在浅色主题下交替行背景发黑、标签文字几乎不可读（深色主题不受影响）。这不是 U1-b 七个任务里任何一个引入的新代码（`PropertyPanel.cpp`/`StatsPanel.cpp` 均未被 U1-b 任何任务修改），是 U1-a 就存在、U1-a 自己的截图从未在浅色主题下截过一张属性面板展开多行的图、因此没被人工验收发现的既有缺陷，本次因为 U1-b 截图恰好展示了浅色主题下的编辑器属性面板才浮出水面。详见 `docs/验收记录-U1b.md` §6。

**defer 项去向**（U1-a 遗留的 M8/⑦/⑧/m11/I5 五项，详见 `docs/验收记录-U1b.md` §6）：⑧（`PropertyPanel::station()`/`node()` 两个 getter）已在 T5/FlowEditController 里找到 5 处真实消费者，从遗留移除；其余四项（M8 版本号、⑦ chip 样板抽取、m11 `Theme::changed` 订阅缺口、I5 相机行）U1-b 全部七个任务均未触及对应文件，继续 defer。U1-b 自身新增的 Minor 项（T1–T6 评审遗留）与终审修复波固定项 F1（`DisplayThrottle::dropStation`）一并留给整链终审后的唯一一波修复处理。

**闸门数字**：`cmake --build --preset debug` 全程零警告零错误；`quartz_tests.exe` 经终审修复波 `f1919d4` 后最终 **203 passed + 1 skipped，2652 断言全过**（结项微轮为注释/判定色收口，不增用例，数字不变）；`quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` `pass=20 result=ok`；T7 一次性驱动程序运行 11 秒（真实相机插件 + 真实工位线程 + 真实 HALCON 推理），深浅主题切换两次、参数热更新链运行时验证一次，均按预期结果通过，两张截图入库。
