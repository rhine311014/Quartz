# U1-d 编辑器本地执行与独立节点设置窗口 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 编辑器与新建的节点设置窗口都能在本地对一张图跑通当前流程（整条 / 跑到某节点），结果显示到画布与预览；模板/ROI/参数标定搬进独立的节点设置窗口，编辑器和运行画面都能打开，产线运行中热更新。

**Architecture:** 内核加两处最小接口（`FlowEngine::run` 的 `strStopAfter`、公开的 `buildDisplayPack`）；适配层新增 `LocalFlowRunner`（工作线程跑草稿流程、实例缓存、信号回主线程）；界面层把 `FlowEditController` 里的训练/区域/检视/ROI 收放整段抽成 `NodeSetupController`（经 `ISetupView` 操作视图），新建 `NodeSetupWindow` 承载；`FlowEditController`/`RunWindow` 只发信号，`main.cpp` 单例接线。

**Tech Stack:** C++20 / Qt 6.10.1 Widgets / HALCON 26.05 / CMake preset `vs2026` + build preset `debug` / doctest。

**Spec:** `docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`

## Global Constraints

- 对话/注释/文档简体中文；标识符英文；注释以 `20260908 ZJH` 开头写"为什么"；命名 camelCase，成员 `m_`、静态 `s_`，类型前缀 `n/d/b/str/p/vec/lst/map/ho/ht`；保留既有注释只补不删。
- 分层：内核（01）不认识 Qt 部件；适配层（07）只用 QObject/信号；界面（09）不 link `10应用`；`kAbiVersion` 不变。
- 每个任务：`cmake --build --preset debug` **零警告零错误**（`/W4 /permissive- /utf-8`）；`build/Debug/quartz_tests.exe` 全量通过、用例数只增不减（基线 238 passed / 1 skipped）；`build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20`。
- 提交只用路径形式：`git add <具体文件>`（新文件）后 `git commit -m "..." -- <具体路径...>`；**绝不** `git add -A`/`git add .`/裸 `git commit`；不 stash、不 checkout 别人的文件；不 push。并行 SM 会话的未提交文件（`src/06检测工具/02形状匹配/*`、`src/10应用/评测/*`、`evals/*`、`docs/验收记录-SM.md`、`docs/images/sm-accept-*.png`）一律不碰。
- 提交信息尾行：`Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`。
- 每次代码修改后更新根目录 `DEVLOG.md`（`## [2026-09-08]` 或当日日期节，最新在上，`### HH:MM - 概述` + 修改文件/类型/内容/关联功能）。
- 一次性文件放 `.tmp_test/<task>/`，任务结束删除；根 `CMakeLists.txt` 的临时 `add_subdirectory` 必须回退；`.tmp_test/w2/`、`.tmp_test/w4/` 是对端目录不碰。
- `recipes/default.json`、`recipes/grid_demo.json` 不得修改。
- 调用任何已有类方法前先 Read 其头文件确认签名（计划里的签名以仓库为准，冲突时以仓库为准并在报告里写明）。
- HALCON 相关：算子 `run()` 绝不抛；界面事件处理函数里的 HALCON 调用必须 try/catch。

---

### Task 1: 内核最小接口——`FlowEngine::run` 的 `strStopAfter` 与公开的 `buildDisplayPack`

**Files:**
- Modify: `src/01视觉内核/FlowEngine.h:49`（`run` 签名）、`src/01视觉内核/FlowEngine.cpp:38-106`（循环末尾加提前收尾）
- Modify: `src/01视觉内核/DisplayPack.h`（声明 `buildDisplayPack`）
- Create: `src/01视觉内核/DisplayPack.cpp`（实现；加入 `src/01视觉内核/CMakeLists.txt` 的 `quartz_vision` 源列表）
- Modify: `src/01视觉内核/StationRunner.cpp:202-233`（改调 `buildDisplayPack`）
- Test: `src/tests/TestFlowEngine.cpp`（追加用例）、Create `src/tests/TestDisplayPack.cpp`（加入 `src/tests/CMakeLists.txt` 列表，紧邻 `TestFlowEngine.cpp`）

**Interfaces:**
- Produces:
  ```cpp
  // FlowEngine.h
  static RunReport run(FlowInstance& inst, abi::RunContext& rc, const QString& strStopAfter = QString());
  // DisplayPack.h（namespace quartz::vision）
  DisplayPack buildDisplayPack(const RunReport& rep, const abi::ResultTable& table, const QStringList& lstJudgeNodes);
  ```
- 语义：`strStopAfter` 非空且在 `inst.order` 里 → 跑完该节点后 `break`（其后节点不进 `rep.nodes`，`bOk`/`bAborted` 口径不变）；不在 `order` 里 → 等价空串。`buildDisplayPack` 逐字搬 `StationRunner.cpp:202-233` 的三道闸门（`!bAborted && bAll && (hasJudge ? judgeOk : true)`），判定节点由调用方以名字列表给出。

- [ ] **Step 1: 写失败用例——stopAfter**

在 `src/tests/TestFlowEngine.cpp` 末尾追加（沿用该文件顶部既有的 registry/flow 构造方式；下面的 `makeRegistry()`/节点类型名以文件里实际用的为准，先 Read 文件）：

```cpp
// 20260908 ZJH U1-d：本地「运行到此」——跑到 strStopAfter（含）即正常收尾，其后节点不出现在报告里
TEST_CASE("FlowEngine: strStopAfter 跑到指定节点即收尾，其后节点不进报告") {
    ToolRegistry registry;   // 按本文件既有 fixture 加载插件目录
    PluginHost host; host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
    Flow flow;
    FlowNode a; a.strName = QStringLiteral("图像源"); a.strType = QStringLiteral("ImageSource");
    a.params.set(QStringLiteral("source"), QStringLiteral("file"));
    a.params.set(QStringLiteral("imageFile"), QStringLiteral("${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png"));
    FlowNode b; b.strName = QStringLiteral("判定"); b.strType = QStringLiteral("Judge");
    flow.nodes = {a, b};
    FlowEdge e; e.strFrom = a.strName; e.strTo = b.strName; flow.edges = {e};
    FlowEngine::FlowInstance inst; QString strErr;
    REQUIRE(FlowEngine::instantiate(flow, registry, inst, &strErr));
    abi::ResultTable table; abi::RunContext rc; rc.pTable = &table;
    const RunReport rep = FlowEngine::run(inst, rc, QStringLiteral("图像源"));
    REQUIRE(rep.nodes.size() == 1);
    CHECK(rep.nodes[0].strName == QStringLiteral("图像源"));
    CHECK(rep.nodes[0].status == abi::ToolStatus::Ok);
    CHECK(rep.bOk);
    CHECK_FALSE(rep.bAborted);
    // 名字不存在 → 等价整条
    abi::ResultTable table2; abi::RunContext rc2; rc2.pTable = &table2;
    const RunReport rep2 = FlowEngine::run(inst, rc2, QStringLiteral("不存在的节点"));
    CHECK(rep2.nodes.size() == 2);
}
```

- [ ] **Step 2: 跑用例确认 RED**

Run: `cmake --build --preset debug --target quartz_tests` → 编译错误（`run` 没有第三个参数）即 RED。

- [ ] **Step 3: 实现 `strStopAfter`**

`FlowEngine.h:49` 改签名；`FlowEngine.cpp` 循环体末尾（`rep.nodes.push_back(nr);` 与 `if (nr.status == abi::ToolStatus::Aborted)` 之后、节流日志之后）加：

```cpp
        // 20260908 ZJH U1-d「运行到此」：跑完 strStopAfter 这个节点就正常收尾——不是中止（bAborted 不置位），
        // 只是后面的节点不跑也不进报告；名字不在 order 里时本条件永远不成立，等价于跑完整条
        if (!strStopAfter.isEmpty() && strName == strStopAfter) break;
```
放在 `for` 循环体最末（所有 `continue`/`break` 分支之后）。

- [ ] **Step 4: 写失败用例——buildDisplayPack**

新建 `src/tests/TestDisplayPack.cpp`：

```cpp
// 20260908 ZJH U1-d：显示包打包从 StationRunner::runOne 抽成公开函数，三道闸门逐条验证
#include <doctest/doctest.h>
#include "CheckItem.h"
#include "DisplayPack.h"
#include "FlowEngine.h"
#include "ResultTable.h"
using namespace quartz::vision;
using namespace quartz::abi;
namespace {
NodeReport ok(const QString& n) { NodeReport r; r.strName = n; r.status = ToolStatus::Ok; r.nUs = 5; return r; }
}
TEST_CASE("buildDisplayPack: 全 Ok 无判定节点 → bOk；节点 ok 键假 → 不合格；判定节点 NG → 不合格；中止 → 不合格") {
    ResultTable table;
    table.setScalar(QStringLiteral("A"), QLatin1String(kFieldOk), {true});
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    RunReport rep; rep.nodes = {ok(QStringLiteral("A")), ok(QStringLiteral("B"))}; rep.bOk = true;
    DisplayPack p = buildDisplayPack(rep, table, {});
    CHECK(p.bOk);
    REQUIRE(p.nodes.size() == 2);
    CHECK(p.nodes[0].strNode == QStringLiteral("A")); CHECK(p.nodes[0].bOk); CHECK(p.nodes[0].nUs == 5);
    // 节点写了 ok=false：故障维度
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {false});
    CHECK_FALSE(buildDisplayPack(rep, table, {}).bOk);
    // 判定节点 NG：判据维度（B 是判定）
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    table.setScalar(QStringLiteral("A"), QLatin1String(kFieldOk), {true});
    CHECK(buildDisplayPack(rep, table, {QStringLiteral("B")}).bOk);
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {false});
    CHECK_FALSE(buildDisplayPack(rep, table, {QStringLiteral("B")}).bOk);
    // 中止
    table.setScalar(QStringLiteral("B"), QLatin1String(kFieldOk), {true});
    rep.bAborted = true;
    CHECK_FALSE(buildDisplayPack(rep, table, {}).bOk);
    // 没写 ok 键的节点按状态算；status 非 Ok 即不合格
    RunReport rep2; NodeReport bad = ok(QStringLiteral("C")); bad.status = ToolStatus::Failed; rep2.nodes = {bad};
    CHECK_FALSE(buildDisplayPack(rep2, table, {}).bOk);
    CHECK_FALSE(buildDisplayPack(rep2, table, {}).nodes[0].bOk);
}
```
把 `TestDisplayPack.cpp` 加进 `src/tests/CMakeLists.txt`（紧邻 `TestFlowEngine.cpp` 那一行）。

- [ ] **Step 5: 实现 `buildDisplayPack` 并让 StationRunner 复用**

`DisplayPack.h` 末尾（namespace 内）：
```cpp
// 20260908 ZJH U1-d：显示包打包从 StationRunner::runOne 抽成公开函数——编辑器/节点设置窗口的本地试跑要用同一套
// 三道闸门（未中止 / 全节点 ok / 判定节点 ok），不能各写一份口径。判定节点由调用方按 typeName()=="Judge" 列出，
// 本函数只认名字，不碰工具实例，因而不依赖 FlowInstance
DisplayPack buildDisplayPack(const RunReport& rep, const abi::ResultTable& table, const QStringList& lstJudgeNodes);
```
`DisplayPack.cpp`：把 `StationRunner.cpp:202-233` 块体搬来（`pPack` 改成局部 `DisplayPack pack`；`itTool...typeName()=="Judge"` 改成 `lstJudgeNodes.contains(nr.strName)`），三道闸门注释原文保留。`DisplayPack.h` 需 `#include "FlowEngine.h"`（`RunReport`）与 `"ResultTable.h"`——若 `FlowEngine.h` 已 include `DisplayPack.h` 形成环，则把 `RunReport/NodeReport` 前置声明改为在 `DisplayPack.cpp` 里 include，头文件只前置声明 `struct RunReport;`。

`StationRunner.cpp:202-233` 改为：
```cpp
    {
        QStringList lstJudge;
        for (const auto& kv : m_pFlow->tools) if (kv.second && kv.second->typeName() == QStringLiteral("Judge")) lstJudge << kv.first;
        auto pPack = std::make_shared<DisplayPack>(buildDisplayPack(rec.report, table, lstJudge));
        rec.bOk = pPack->bOk;
        rec.pFrame = pFrame;
        rec.pDisplay = std::move(pPack);
    }
```

- [ ] **Step 6: 全量验证**

Run: `cmake --build --preset debug`（零警告）→ `build/Debug/quartz_tests.exe`（全过，用例 +2）→ 无头 `pass=20`。

- [ ] **Step 7: DEVLOG + 提交**

```bash
git add src/01视觉内核/DisplayPack.cpp src/tests/TestDisplayPack.cpp
git commit -m "feat(core): FlowEngine::run 支持 strStopAfter；显示包打包抽成 buildDisplayPack 供本地试跑复用" -- src/01视觉内核/FlowEngine.h src/01视觉内核/FlowEngine.cpp src/01视觉内核/DisplayPack.h src/01视觉内核/DisplayPack.cpp src/01视觉内核/CMakeLists.txt src/01视觉内核/StationRunner.cpp src/tests/TestFlowEngine.cpp src/tests/TestDisplayPack.cpp src/tests/CMakeLists.txt DEVLOG.md
```

---

### Task 2: 适配层 `LocalFlowRunner`——工作线程跑草稿流程、实例缓存、源图回填

**Files:**
- Create: `src/07适配层/LocalFlowRunner.h`、`src/07适配层/LocalFlowRunner.cpp`（加入 `src/09界面/CMakeLists.txt` 里 `quartz_ui` 的源列表，与其它 `${QZ_ADAPTER_DIR}/*.cpp` 同处）
- Test: Create `src/tests/TestLocalFlowRunner.cpp`（加入 `src/tests/CMakeLists.txt`）

**Interfaces:**
- Consumes: Task 1 的 `run(..., strStopAfter)`、`buildDisplayPack`；`FlowEngine::instantiate/applyParams`；`ui::RecordView`（`src/07适配层/RecordView.h`）。
- Produces（`namespace quartz::ui`）：
  ```cpp
  struct LocalRunRequest { vision::Flow flow; QString strStation; QString strStopAfter; abi::FramePtr pFrame; qint64 nBudgetMs = 0; };
  struct LocalRunResult  { bool bOk = false; QString strError; vision::RunReport report; RecordView view; qint64 nTotalUs = 0; };
  class LocalFlowRunner : public QObject {
      Q_OBJECT
  public:
      explicit LocalFlowRunner(const vision::ToolRegistry& registry, QObject* pParent = nullptr);
      ~LocalFlowRunner() override;                 // 等工作线程收尾
      bool busy() const;
      void start(const LocalRunRequest& req);      // 忙则忽略；完成 emit finished（主线程）
      LocalRunResult runSync(const LocalRunRequest& req);   // 同步核心：缓存实例、帧规则、run、打包、源图回填
      static QString topologyKey(const vision::Flow& flow); // 节点名+类型+边，稳定序；不含参数/坐标
      static QString cameraSourceNodeWithoutFrame(const vision::Flow& flow, bool bHasFrame);  // 需要帧却没有的 ImageSource 节点名，空=不需要
  signals:
      void finished(const quartz::ui::LocalRunResult& result);
  };
  ```
  `Q_DECLARE_METATYPE(quartz::ui::LocalRunResult)` 并在构造函数里 `qRegisterMetaType<quartz::ui::LocalRunResult>()`（队列信号跨线程需要）。
- `instantiate` 的 `ToolRegistry&`：`ToolRegistry::create/paramSpecs/has` 全是 const，`Flow::validate` 取 `const ToolRegistry*`——**把 `FlowEngine::instantiate` 的参数改成 `const ToolRegistry&`**（Task 1 已改签名的话在本任务落地；影响处只有 `StationRunner`/`HeadlessRunner`/测试的调用点，const 化不需要改调用方）。

- [ ] **Step 1: 写失败用例**

`src/tests/TestLocalFlowRunner.cpp`：

```cpp
// 20260908 ZJH U1-d：本地执行器——文件来源整条跑通/无帧可跑；相机来源无帧报错不执行；stopAfter；文件夹逐张前进（实例缓存）；
// 改参数不重建（下标延续）、改拓扑重建；源图回填；异步 start/finished
#include <doctest/doctest.h>
#include "LocalFlowRunner.h"
#include "PluginHost.h"
#include "ToolRegistry.h"
#include "PathExpand.h"
#include <QCoreApplication>
#include <QElapsedTimer>
using namespace quartz;
using namespace quartz::ui;
using namespace quartz::vision;
namespace {
ToolRegistry& reg() { static ToolRegistry s; static bool b = false; if (!b) { PluginHost h; h.loadAll(QCoreApplication::applicationDirPath() + "/plugins/tools", s); b = true; } return s; }
Flow makeFlow(const QString& strSource, const QString& strPath) {
    Flow f;
    FlowNode a; a.strName = "图像源"; a.strType = "ImageSource";
    a.params.set("source", strSource); a.params.set("imageFile", strPath);
    FlowNode b; b.strName = "判定"; b.strType = "Judge";
    f.nodes = {a, b};
    FlowEdge e; e.strFrom = "图像源"; e.strTo = "判定"; f.edges = {e};
    return f;
}
const QString kImg = "${HALCONEXAMPLES}/images/brake_disk/brake_disk_bike_01.png";
const QString kDir = "${HALCONEXAMPLES}/images/brake_disk";
}
TEST_CASE("LocalFlowRunner: 文件来源无帧可跑，源图回填，stopAfter，相机来源无帧报错") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = makeFlow("file", kImg); q.strStation = "工位1";
    LocalRunResult res = r.runSync(q);
    REQUIRE(res.bOk);
    CHECK(res.report.nodes.size() == 2);
    REQUIRE(res.view.pFrame);
    CHECK(res.view.pFrame->hoImage.Width() > 64);           // 源图回填：算子看到的文件图
    REQUIRE(res.view.pDisplay);
    CHECK(res.view.pDisplay->nodes.size() == 2);
    CHECK(res.view.bHasFrame);
    q.strStopAfter = "图像源";
    res = r.runSync(q);
    REQUIRE(res.bOk);
    CHECK(res.report.nodes.size() == 1);
    CHECK(res.view.pDisplay->nodes.size() == 1);
    LocalRunRequest cam; cam.flow = makeFlow("camera", ""); cam.strStation = "工位1";
    res = r.runSync(cam);
    CHECK_FALSE(res.bOk);
    CHECK(res.strError.contains("相机来源"));
    CHECK(LocalFlowRunner::cameraSourceNodeWithoutFrame(cam.flow, false) == "图像源");
    CHECK(LocalFlowRunner::cameraSourceNodeWithoutFrame(cam.flow, true).isEmpty());
    CHECK(LocalFlowRunner::cameraSourceNodeWithoutFrame(q.flow, false).isEmpty());
}
TEST_CASE("LocalFlowRunner: 文件夹来源连续 runSync 逐张前进；改参数保留实例；改拓扑重建") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = makeFlow("folder", kDir); q.strStation = "工位1";
    LocalRunResult a = r.runSync(q); REQUIRE(a.bOk);
    LocalRunResult b = r.runSync(q); REQUIRE(b.bOk);
    // 同一实例：ImageSource 的 sourceFile 输出经结果表进不了 RecordView，改用运行序号与文件名断言：
    // 两次结果的 pFrame 不是同一张（文件夹逐张前进，第 1、2 张内容不同）
    CHECK(a.view.nRunSeq != b.view.nRunSeq);
    CHECK(LocalFlowRunner::topologyKey(q.flow) == LocalFlowRunner::topologyKey(q.flow));
    Flow f2 = q.flow; f2.node("判定")->params.set("dummy", 1);   // 参数变、拓扑不变
    CHECK(LocalFlowRunner::topologyKey(f2) == LocalFlowRunner::topologyKey(q.flow));
    Flow f3 = q.flow; f3.edges.clear();                          // 拓扑变
    CHECK(LocalFlowRunner::topologyKey(f3) != LocalFlowRunner::topologyKey(q.flow));
}
TEST_CASE("LocalFlowRunner: start 异步完成并在主线程发 finished") {
    LocalFlowRunner r(reg());
    LocalRunRequest q; q.flow = makeFlow("file", kImg); q.strStation = "工位1";
    bool bDone = false; LocalRunResult got;
    QObject::connect(&r, &LocalFlowRunner::finished, [&](const LocalRunResult& res) { bDone = true; got = res; });
    r.start(q);
    CHECK(r.busy());
    QElapsedTimer t; t.start();
    while (!bDone && t.elapsed() < 10000) QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    REQUIRE(bDone);
    CHECK(got.bOk);
    CHECK_FALSE(r.busy());
}
```
说明：文件夹前进的直接证据是 `ImageSource` 的 `sourceFile` 标量——`runSync` 把它取出来放进 `LocalRunResult::strSourceFile`（新增字段，`QString`，相机来源为空），第二个用例改为 `CHECK(a.strSourceFile.contains("01")); CHECK(b.strSourceFile.contains("02"));`——**以此为准**，上面注释里的 nRunSeq 断言保留。

- [ ] **Step 2: RED**

Run: `cmake --build --preset debug --target quartz_tests` → 找不到 `LocalFlowRunner.h` 即 RED。

- [ ] **Step 3: 实现**

`LocalFlowRunner.cpp` 要点（按此写，注释写为什么）：
```cpp
LocalRunResult LocalFlowRunner::runSync(const LocalRunRequest& req) {
    LocalRunResult res;
    // 帧规则：相机来源必须有帧
    const QString strNeedFrame = cameraSourceNodeWithoutFrame(req.flow, req.pFrame != nullptr);
    if (!strNeedFrame.isEmpty()) { res.strError = QStringLiteral("节点「%1」是相机来源，需要一帧：先让产线跑起来，或把图像来源改成单张图片/图片文件夹").arg(strNeedFrame); return res; }
    // 实例缓存：拓扑键相同 → 只 applyParams；否则重建
    const QString strKey = topologyKey(req.flow);
    QString strErr;
    if (!m_pInst || strKey != m_strInstKey) {
        auto pInst = std::make_unique<vision::FlowEngine::FlowInstance>();
        if (!vision::FlowEngine::instantiate(req.flow, m_registry, *pInst, &strErr)) { res.strError = strErr; m_pInst.reset(); m_strInstKey.clear(); return res; }
        m_pInst = std::move(pInst); m_strInstKey = strKey;
    } else {
        for (const vision::FlowNode& n : req.flow.nodes)
            if (!vision::FlowEngine::applyParams(*m_pInst, n.strName, n.params, &strErr)) { res.strError = QStringLiteral("节点 %1 参数应用失败：%2").arg(n.strName, strErr); return res; }
    }
    abi::ResultTable table; abi::RunContext rc;
    rc.frame = req.pFrame ? req.pFrame : std::make_shared<abi::Frame>();   // 文件/文件夹来源：帧只当节拍
    rc.pTable = &table; rc.strStation = req.strStation; rc.nRunSeq = ++m_nRunSeq;
    rc.nDeadlineUs = req.nBudgetMs > 0 ? foundation::nowUs() + req.nBudgetMs * 1000 : 0;
    res.report = vision::FlowEngine::run(*m_pInst, rc, req.strStopAfter);
    QStringList lstJudge; for (const auto& kv : m_pInst->tools) if (kv.second && kv.second->typeName() == QStringLiteral("Judge")) lstJudge << kv.first;
    auto pPack = std::make_shared<vision::DisplayPack>(vision::buildDisplayPack(res.report, table, lstJudge));
    // 源图回填：第一个 ImageSource 节点的 <节点>.image
    auto pFrameOut = std::make_shared<abi::Frame>(); bool bImg = false;
    for (const vision::FlowNode& n : req.flow.nodes) if (n.strType == QStringLiteral("ImageSource")) {
        const QString k = abi::ResultTable::keyOf(n.strName, QStringLiteral("image"));
        if (table.hasImage(k)) { pFrameOut->hoImage = table.image(k); bImg = true; }
        const QString ks = abi::ResultTable::keyOf(n.strName, QStringLiteral("sourceFile"));
        if (table.hasScalar(ks) && !table.scalar(ks).isEmpty()) res.strSourceFile = table.scalar(ks).first().toString();
        break;
    }
    if (!bImg && req.pFrame) pFrameOut = req.pFrame;
    res.view.strStation = req.strStation; res.view.nRunSeq = rc.nRunSeq; res.view.bHasFrame = true;
    res.view.pFrame = pFrameOut; res.view.pDisplay = pPack; res.view.bOk = pPack->bOk; res.view.bEngineOk = res.report.bOk;
    res.view.bAborted = res.report.bAborted; res.view.nTotalUs = res.report.nTotalUs; res.nTotalUs = res.report.nTotalUs;
    res.bOk = true;
    return res;
}
```
`start()`：`QThread` + 工作 `QObject`（moveToThread），槽里调 `runSync`（缓存成员 `m_pInst/m_strInstKey/m_nRunSeq` **只在工作线程访问**：把它们放进工作对象，`runSync` 作为工作对象方法；`LocalFlowRunner::runSync` 公开版直接转调同一实现——测试在主线程同步调用时没有并发）；完成 `emit finished` 用 `Qt::QueuedConnection` 回主线程；`m_bBusy` 用 `std::atomic_bool`。析构：`quit()+wait()`。
`topologyKey`：节点按名字排序拼 `name:type`，边按 `from>to` 排序拼接，`;` 分隔。
`cameraSourceNodeWithoutFrame`：遍历 `ImageSource` 节点，`params.value("source").toString()` 为空或 `"camera"` 且 `!bHasFrame` → 返回该节点名。

- [ ] **Step 4: GREEN + 全量**

Run: 用例三条全过；全量、零警告、无头 pass=20。

- [ ] **Step 5: DEVLOG + 提交**

```bash
git add src/07适配层/LocalFlowRunner.h src/07适配层/LocalFlowRunner.cpp src/tests/TestLocalFlowRunner.cpp
git commit -m "feat(adapter): LocalFlowRunner——工作线程本地跑草稿流程，实例缓存、帧规则、源图回填" -- src/07适配层/LocalFlowRunner.h src/07适配层/LocalFlowRunner.cpp src/09界面/CMakeLists.txt src/01视觉内核/FlowEngine.h src/01视觉内核/FlowEngine.cpp src/tests/TestLocalFlowRunner.cpp src/tests/CMakeLists.txt DEVLOG.md
```

---

### Task 3: 编辑器接入本地执行——试跑=本地整条、节点卡 ▶「运行到此」、本地结果态

**Files:**
- Modify: `src/09界面/编辑器/EditorToolBar.h/.cpp`（`setTrialRunEnabled(bool)`；按钮 tooltip 改「用当前草稿在本地跑一遍（任何触发模式）」）
- Modify: `src/09界面/编辑器/NodeItem.h/.cpp`（头部右侧 ▶ 热区 + `runRequested()` 信号）
- Modify: `src/09界面/编辑器/FlowCanvas.h/.cpp`（`runToNodeRequested(const QString&)` 信号；右键菜单「运行到此」；连接每个 NodeItem 的 `runRequested`）
- Modify: `src/09界面/编辑器/FlowEditController.h/.cpp`（`LocalFlowRunner` 成员、`runLocal`、`onLocalRunFinished`、`m_bLocalResult`、`onFlushed` 早退、删除 `setSoftTrigger/SoftTriggerFn/m_fnSoftTrigger`、新增 `abi::FramePtr previewFrame() const`）
- Modify: `src/10应用/main.cpp`（删除 `editor.setSoftTrigger(...)` 接线）

**Interfaces:**
- Consumes: Task 2 `LocalFlowRunner`；`FlowCanvasModel::flowForApply`；`PreviewStrip::setFrozen/showRecord`；`FlowCanvas::applyBriefs`。
- Produces: `FlowCanvas::runToNodeRequested(const QString& strNode)`；`NodeItem::runRequested()`；`FlowEditController::previewFrame()`。

- [ ] **Step 1: NodeItem ▶ 热区**

`NodeItem.h`：`signals: void runRequested();` 与 `static QRectF runButtonRect()`（头部条右侧 `kHeadH×kHeadH` 的正方形：`QRectF(kNodeW - kHeadH, 0, kHeadH, kHeadH)`）。`paint()` 在头部条画完标题后画一个白色小三角（`QPolygonF` 三点，边距 5 px）；`mousePressEvent`：左键且 `runButtonRect().contains(pEvent->pos())` → `emit runRequested(); pEvent->accept(); return;`（不改选中）；`hoverMoveEvent` 在热区内 `setCursor(Qt::PointingHandCursor)`。标题文字可用宽度 `kNodeW - 2*kTextMargin - kHeadH`（`rebuildTextCache` 里那一处）。

- [ ] **Step 2: FlowCanvas 信号与菜单**

`rebuildScene()` 创建 `NodeItem` 处：`connect(pItem, &NodeItem::runRequested, this, [this, strName] { emit runToNodeRequested(strName); });`；`contextMenuEvent` 节点分支加 `QAction* pActRun = menu.addAction(QStringLiteral("运行到此"));`，命中后 `emit runToNodeRequested(strNode)`。锁定期（`m_bSelectionLocked`）不禁用它。

- [ ] **Step 3: FlowEditController**

头文件：
```cpp
public:
    abi::FramePtr previewFrame() const;   // 20260908 ZJH 预览当前帧（可空），节点设置窗口打开时当初始工作图
private slots:
    void onRunToNode(const QString& strNode);
    void onLocalRunFinished(const quartz::ui::LocalRunResult& result);
private:
    void runLocal(const QString& strStopAfter);   // 试跑一帧（空）/运行到此
    LocalFlowRunner* m_pLocalRunner = nullptr;
    bool             m_bLocalResult = false;      // 本地结果态：画布与预览显示的是本地试跑结果，onFlushed 整条早退
    QString          m_strLocalNode;              // 本次本地运行的目标节点（空=整条），完成后预览按它过滤
```
`onTrialRunClicked()` 整体替换为 `runLocal(QString());`（原软触发逻辑删除，头文件里 `SoftTriggerFn/setSoftTrigger/m_fnSoftTrigger` 删除，`main.cpp:273-276` 那段接线删除）。

`runLocal`：
```cpp
void FlowEditController::runLocal(const QString& strStopAfter) {
    QString strErr;
    if (!m_model.validate(&strErr)) { m_pToolBar->setHint(strErr, true); return; }
    if (m_pLocalRunner->busy()) { m_pToolBar->setHint(QStringLiteral("试跑进行中"), false); return; }
    LocalRunRequest req;
    const vision::StationDef* pDef = m_solution.station(m_strStation);
    req.flow = pDef ? m_model.flowForApply(pDef->flow) : m_model.flow();   // 草稿拓扑 + 方案现行参数（与「应用到运行」同一份合并视图）
    req.strStation = m_strStation; req.strStopAfter = strStopAfter; req.pFrame = m_pPreview->view()->currentFrame();
    req.nBudgetMs = pDef ? pDef->nBudgetMs : 0;
    m_strLocalNode = strStopAfter;
    m_pToolBar->setTrialRunEnabled(false);
    m_pToolBar->setHint(strStopAfter.isEmpty() ? QStringLiteral("试跑中…") : QStringLiteral("运行到「%1」…").arg(strStopAfter), false);
    m_pLocalRunner->start(req);
}
```
`onLocalRunFinished`：恢复按钮；`!bOk` → `setHint(strError, true)`；否则 `m_pCanvas->applyBriefs(result.view.pDisplay->nodes)`；`m_pPreview->setFrozen(false); m_pPreview->showRecord(result.view, m_strLocalNode.isEmpty() ? m_strPreviewNode : m_strLocalNode); m_pPreview->setFrozen(true); m_bLocalResult = true;` 提示：`「试跑完成：%1，%2 个节点，%3 ms；点「冻结」取消可回到实时」`（`%1` 为 OK/NG，NG 时追加第一个非 Ok 节点「%4：%5」）。
`onFlushed` 开头：`if (m_bLocalResult) return;`（放在工位名判断之后）。`onFreezeToggled(false)` 时：`m_bLocalResult = false; m_pCanvas->clearBriefs();`（回实时，等下一条记录上色）。`loadStation` 与 `applyTopology` 成功路径：`m_bLocalResult = false`。`m_pLocalRunner = new LocalFlowRunner(m_registry, this);` 在构造函数；`connect(m_pCanvas, &FlowCanvas::runToNodeRequested, this, &FlowEditController::onRunToNode)`；`onRunToNode` → `runLocal(strNode)`。
`previewFrame()` → `return m_pPreview->view()->currentFrame();`。

- [ ] **Step 4: 构建 + 全量 + 无头 + 冒烟**

零警告；全量用例不减；无头 pass=20；`quartz.exe` 12 s 冒烟正常退出（PowerShell `Start-Process` + `CloseMainWindow`）。

- [ ] **Step 5: 一次性驱动程序验证（`.tmp_test/u1d-t3/`）**

真实 `FlowEditController` + `recipes/default.json` 副本，把图像源改成 `file` 来源（`Solution::setParam`），调 `onTrialRunClicked()` 后轮询 `processEvents` 直到 `m_bLocalResult`（经 `findChild<PreviewStrip*>()->frozen()` 观察）≤10 s；断言画布 `NodeItem` 状态非 Unrun（经 `applyBriefs` 后 `NodeItem::state()`——若无访问器则加一个只读 `state()`）；再调 `FlowCanvas::runToNodeRequested("图像源")` 断言只有图像源上色。DPI 感知截图一张留作 T7 入库候选（`docs/images/u1d-editor-local-run.png`）。跑完删除驱动目录、回退根 CMake 临时行。

- [ ] **Step 6: DEVLOG + 提交**

```bash
git commit -m "feat(ui): 编辑器本地执行——试跑=本地整条、节点卡 ▶ 运行到此、本地结果态与冻结联动，去掉软触发注入" -- src/09界面/编辑器/EditorToolBar.h src/09界面/编辑器/EditorToolBar.cpp src/09界面/编辑器/NodeItem.h src/09界面/编辑器/NodeItem.cpp src/09界面/编辑器/FlowCanvas.h src/09界面/编辑器/FlowCanvas.cpp src/09界面/编辑器/FlowEditController.h src/09界面/编辑器/FlowEditController.cpp src/10应用/main.cpp DEVLOG.md
```
（截图若入库：`git add docs/images/u1d-editor-local-run.png` 并加进路径列表。）

---

### Task 4: 抽 `NodeSetupController` + `ISetupView`（编辑器行为不变）

**Files:**
- Create: `src/09界面/节点设置/ISetupView.h`、`NodeSetupController.h/.cpp`、`PreviewStripSetupView.h/.cpp`（`quartz_ui` 源列表 + `target_include_directories` 加 `${CMAKE_CURRENT_SOURCE_DIR}/节点设置`）
- Modify: `src/09界面/编辑器/FlowEditController.h/.cpp`（删除迁出的私有方法与成员，改为持有 `NodeSetupController* m_pSetup`，槽转调）
- Test: Create `src/tests/TestNodeSetupController.cpp`（`FakeSetupView`，加入 tests CMake）

**Interfaces:**
- Produces：
  ```cpp
  // ISetupView.h（namespace quartz::ui）——视图能力接口，PreviewStrip 的薄适配器实现；单元测试用假视图
  class ISetupView {
  public:
      virtual ~ISetupView() = default;
      virtual HalconCpp::HImage workingImage() const = 0;         // 当前工作图（训练参考图来源）；空图=无
      virtual void beginStaticImage(const HalconCpp::HImage&) = 0;
      virtual void endStaticImage() = 0;
      virtual void setStaticOverlays(const QVector<abi::OverlayItem>&) = 0;
      virtual void setEditRegion(const HalconCpp::HRegion&, const QString& strColor) = 0;
      virtual void clearEditRegion() = 0;
      virtual void beginRoiEdit(const QString& strShape, const QVariantMap& roi) = 0;
      virtual void endRoiEdit(bool bAccept) = 0;
      virtual bool roiEditing() const = 0;
      virtual void setRegionBarMode(int nMode /*PreviewStrip::RegionBarMode 的 int 化，避免头依赖*/, const QString& strTitle) = 0;
      virtual void setRegionInfo(const QString&) = 0;
      virtual QString regionShape() const = 0;
      virtual int regionVertexCount() const = 0;
      virtual void setRoiButtonsVisible(bool) = 0;
      virtual void setFrozen(bool) = 0;
      virtual bool frozen() const = 0;
      virtual void setFreezeEnabled(bool) = 0;
  };
  // NodeSetupController.h
  class NodeSetupController : public QObject {
      Q_OBJECT
  public:
      using LockUiFn   = std::function<void(bool bLock)>;                         // 原 enterRoiUi/finishRoiUi 里锁画布/禁工位下拉的位置；可空
      using ApplyRoiFn = std::function<void(const QString& strKey, const QVariantMap& roi)>;   // 绑定 PropertyPanel::applyRoi，保持"提交只有一条路"
      using HintFn     = std::function<void(const QString& strText, bool bError)>;
      NodeSetupController(vision::Solution& solution, const vision::ToolRegistry& registry, ISetupView& view, QObject* pParent = nullptr);
      void setHooks(LockUiFn fnLock, ApplyRoiFn fnApplyRoi, HintFn fnHint);
      void setTarget(const QString& strStation, const QString& strNode);   // 面板当前节点；会话进行中不许换（返回前先 cancel）
      bool sessionActive() const;   // 区域会话/检视/ROI 编辑任一进行中
      // 与 FlowEditController 原方法一一对应（签名不变，去掉 Editor 私有依赖）
      bool trainCurrentNode(QString* pErr, QString* pRefPath);
      bool bumpTrainRequest(const QString& strStation, const QString& strNode, QString* pErr);
      QString nodeParam(const QString& strStation, const QString& strNode, const QString& strKey) const;
      bool loadRefImage(const QString& strStation, const QString& strNode, HalconCpp::HImage* pOut, QString* pErr) const;
      bool beginRegionSession(RegionEditSession::Kind kind);
      void endRegionSession();
      bool beginInspect();
      void endInspect();
      void cancelAll();   // 关窗/换节点前：进行中的一切会话取消并收 UI
  public slots:
      void onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);
      void onRoiEdited(const QVariantMap& roi);
      void onRoiEditCancelled();
      void onRegionNewShape(); void onRegionAdd(); void onRegionUndo(); void onRegionClear(); void onRegionFinish(); void onRegionCancel();
      void onFreezeToggled(bool bFrozen);   // ROI 编辑期把解冻弹回去
  signals:
      void sessionStateChanged(bool bActive);   // 宿主据此禁/启用别的按钮（原 m_session.active()||m_bInspecting 判断）
  };
  ```
- **参考图来源改为 `ISetupView::workingImage()`**（原 `m_pPreview->view()->currentFrame()`）；`PreviewStripSetupView::workingImage()` 返回 `pFrame ? pFrame->hoImage : HImage()`（编辑器里行为等价），设置窗口（Task 5）返回它的静态工作图。
- 迁出的 FlowEditController 私有方法：`trainCurrentNode/bumpTrainRequest/nodeParam/loadRefImage/beginRegionSession/endRegionSession/refreshRegionOverlay/beginInspect/endInspect/enterRoiUi/finishRoiUi/unfreezeAfterRoi` 与槽 `onRoiEditRequested/onRoiEdited/onRoiEditCancelled/onRegion*`、成员 `m_session/m_hoSessionRef/m_bInspecting/m_strRoiKey/m_strRoiStation/m_strRoiNode/m_bRoiAutoFroze`——**逻辑逐字搬**，只把 `m_pPreview->view()->X` 改成 `m_view.X`、`m_pCanvas->setSelectionLocked/m_pToolBar->setStationEnabled/m_pMidSplit->setSizes` 改成 `if (m_fnLock) m_fnLock(true/false)`（分割条份额调整留在 FlowEditController 的 lock 回调里）、`m_pProps->applyRoi` 改成 `m_fnApplyRoi`、`m_pToolBar->setHint` 改成 `m_fnHint`。`QMessageBox` 弹框保留在控制器（父窗口传 `nullptr`）。

- [ ] **Step 1: 写失败用例（假视图）**

`src/tests/TestNodeSetupController.cpp` 要点：`FakeSetupView` 记录调用序列（`QStringList m_lstCalls`）、`workingImage()` 返回 `GenImageConst("byte",64,48)`；`Solution` 用 `Solution::makeDefault()`（含形状匹配节点，Read `Solution.h` 确认）或手工建一个含 `ShapeMatch` 节点的工位；`Paths::setRoot(QTemporaryDir)`（文件级 static，同 `TestViewGeometry.cpp` 的做法）让 `recipes/assets/...` 写进临时目录；registry 用插件目录。用例：
  1. `trainCurrentNode`：返回真、`pRefPath` 指向已存在的 png、方案里 `refImage` 为相对路径 `assets/<工位>/<节点>.ref.png`、`trainRequest` 从缺省 0 变 1；再训一次变 2。
  2. `beginRegionSession(Mask)` → `onRegionNewShape` 调用了 `beginRoiEdit`，`onRegionCancel` 后 `sessionActive()==false` 且调用序列含 `endStaticImage/setRegionBarMode(Hidden)`；`fnLock` 收到 `true` 后 `false`。
  3. `onRoiEditRequested("roi","rect1",{...})` → `beginRoiEdit` 被调、`setFrozen(true)`、`setRoiButtonsVisible(true)`；`onRoiEdited(roi)` → `fnApplyRoi` 收到 `("roi", roi)`；之后 `setRoiButtonsVisible(false)`。
  4. 会话中 `onRoiEdited` 走会话分支不调 `fnApplyRoi`。

- [ ] **Step 2: RED**（找不到头文件）

- [ ] **Step 3: 抽出实现 + FlowEditController 改用控制器**

FlowEditController：构造 `m_pSetupView = new PreviewStripSetupView(m_pPreview)`（QObject 子对象），`m_pSetup = new NodeSetupController(m_solution, m_registry, *m_pSetupView, this)`，`setHooks`：lock=原 `enterRoiUi/finishRoiUi` 里对画布/工具栏/分割条的那几行；applyRoi=`[this](k,r){ m_pProps->applyRoi(k,r); }`；hint=`[this](t,e){ m_pToolBar->setHint(t,e); }`。原槽 `onRoiEditRequested/onRoiEdited/onRoiEditCancelled/onRegion*` 的连接改连到控制器；`onPropButton` 里 `train/editMask/editClutter/inspect` 改调控制器同名方法，重入闸改用 `m_pSetup->sessionActive()`；`onNodeSelected/showNodeIfApplied` 处调 `m_pSetup->setTarget(...)`。`onFreezeToggled` 转调控制器后再做本地结果态处理。

- [ ] **Step 4: GREEN + 全量 + 冒烟**

用例过；全量；零警告；无头；12 s 冒烟；**手工等价性核对**：编辑器里 ROI「在图上编辑」、训练、掩模会话仍能走通（一次性驱动程序 `.tmp_test/u1d-t4/` 调 `onPropButton("train")` 与 `onRoiEditRequested` 断言方案参数变化，跑完删除）。

- [ ] **Step 5: DEVLOG + 提交**

```bash
git add src/09界面/节点设置/ISetupView.h src/09界面/节点设置/NodeSetupController.h src/09界面/节点设置/NodeSetupController.cpp src/09界面/节点设置/PreviewStripSetupView.h src/09界面/节点设置/PreviewStripSetupView.cpp src/tests/TestNodeSetupController.cpp
git commit -m "refactor(ui): 训练/区域/检视/ROI 收放抽成 NodeSetupController（ISetupView），编辑器行为不变" -- src/09界面/节点设置/ISetupView.h src/09界面/节点设置/NodeSetupController.h src/09界面/节点设置/NodeSetupController.cpp src/09界面/节点设置/PreviewStripSetupView.h src/09界面/节点设置/PreviewStripSetupView.cpp src/09界面/编辑器/FlowEditController.h src/09界面/编辑器/FlowEditController.cpp src/09界面/CMakeLists.txt src/tests/TestNodeSetupController.cpp src/tests/CMakeLists.txt DEVLOG.md
```

---

### Task 5: `NodeSetupWindow`——静态工作图 + 参数面板 + 控制器 + 本地试跑

**Files:**
- Create: `src/09界面/节点设置/NodeSetupWindow.h/.cpp`、`NodeSetupBar.h/.cpp`（加入 `quartz_ui` 源列表）
- Modify: `src/09界面/节点设置/PreviewStripSetupView.h/.cpp`（增加"静态工作图"模式：`setWorkingImage(HImage)`，`workingImage()` 优先返回它）

**Interfaces:**
- Produces（`namespace quartz::ui`）：
  ```cpp
  class NodeSetupWindow : public QMainWindow {
      Q_OBJECT
  public:
      NodeSetupWindow(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent = nullptr);
      // strAction ∈ {"", "train","editMask","editClutter","inspect","roi"}；strKey 仅 roi 用；pFrame 可空（初始工作图，深拷贝）
      void open(const QString& strStation, const QString& strNode, const QString& strAction, const QString& strKey, const abi::FramePtr& pFrame);
  public slots:
      void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);   // 只记最近一帧供「抓当前帧」
      void refreshParams();
  signals:
      void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);
  protected:
      void closeEvent(QCloseEvent*) override;   // cancelAll + hide；WA_DeleteOnClose=false
  };
  class NodeSetupBar : public QWidget {  // 标题 chip、来源三键（当前帧/换图…/抓当前帧）、试跑、运行到此、关闭
      Q_OBJECT
  public:
      void setTitle(const QString& strStation, const QString& strNode, const QString& strType);
      void setRunEnabled(bool bEnabled); void setGrabEnabled(bool bEnabled); void setHint(const QString& strText, bool bError);
  signals: void pickImageClicked(); void grabFrameClicked(); void runAllClicked(); void runToNodeClicked(); void closeClicked();
  };
  ```
- 版面：`QSplitter(Horizontal){ PreviewStrip (stretch 1) | PropertyPanel (330) }`，顶 `NodeSetupBar`，底提示行（`QLabel`，PlainText）。`setCollapsible(0,false)` 与 `setOpaqueResize(false)` 同编辑器。
- 工作图：`open()` 时若 `pFrame` 非空 → `m_hoWork = pFrame->hoImage.CopyImage()`（深拷贝，不钉池块）→ `m_pSetupView->setWorkingImage(m_hoWork)` → `PreviewStrip::view()->beginStaticImage(m_hoWork)`；「换图…」文件框（png/bmp/jpg/jpeg/tif/tiff）读图后同上；「抓当前帧」用 `m_pLastLive`（`onFlushed` 中只记同工位的 `latest.pFrame`，窗口不可见时不记）。
- 本地试跑：`LocalFlowRunner` 成员；请求流程 = `m_solution.station(strStation)->flow`；帧 = `Frame{hoImage=m_hoWork}`；「运行到此」`strStopAfter=strNode`。完成：`m_hoWork = view.pFrame->hoImage.CopyImage()`（算子看到的图成为工作图）→ `beginStaticImage(m_hoWork)` → `setStaticOverlays(只属本节点的 overlays)` → 摘要行（`PreviewStrip::showRecord` 在静态图模式下只刷标题/摘要，不换底图——若现状会换底图，则加 `PreviewStrip::showSummary(const RecordView&, node)`）→ 提示「试跑完成：OK/NG，X ms」（NG 列 `strErr`）。训练成功（`trainCurrentNode` 返回真）后自动 `runToNode`。
- 打开时节点不在方案里 → `QMessageBox::information` 「该节点尚未应用到运行，先在编辑器点『应用到运行』」并不显示窗口。
- `strAction` 分派：`train` → `m_pSetup->trainCurrentNode`；`editMask/editClutter` → `beginRegionSession`；`inspect` → `beginInspect`；`roi` → `m_pSetup->onRoiEditRequested(strKey, roiShapeOf(spec), 当前值)`（形状经 `PropertyModel`/`ViewGeometry::roiShapeOf`，Read 后按仓库实际 API）。
- 会话期间禁用「换图/抓当前帧/试跑/运行到此」（`sessionStateChanged`）。

- [ ] **Step 1: 实现窗口与工具条（无自动化用例，靠 Task 7 驱动程序）**
- [ ] **Step 2: 构建零警告；全量；无头；`quartz.exe` 冒烟不受影响（窗口尚未接线）**
- [ ] **Step 3: DEVLOG + 提交**

```bash
git add src/09界面/节点设置/NodeSetupWindow.h src/09界面/节点设置/NodeSetupWindow.cpp src/09界面/节点设置/NodeSetupBar.h src/09界面/节点设置/NodeSetupBar.cpp
git commit -m "feat(ui): NodeSetupWindow——独立节点设置窗口（静态工作图、参数面板、训练/区域/检视/ROI、本地试跑）" -- src/09界面/节点设置/NodeSetupWindow.h src/09界面/节点设置/NodeSetupWindow.cpp src/09界面/节点设置/NodeSetupBar.h src/09界面/节点设置/NodeSetupBar.cpp src/09界面/节点设置/PreviewStripSetupView.h src/09界面/节点设置/PreviewStripSetupView.cpp src/09界面/CMakeLists.txt DEVLOG.md
```

---

### Task 6: 入口与接线——编辑器转交、运行画面「模板设置」、main.cpp、池块 +1

**Files:**
- Modify: `src/09界面/编辑器/FlowEditController.h/.cpp`（`nodeSetupRequested(station,node,action,key)` 信号；`onPropButton` 的 train/editMask/editClutter/inspect 与 `PropertyPanel::roiEditRequested` 改为 emit；编辑器不再进入任何图上会话——控制器与 `PreviewStripSetupView` 从 FlowEditController 移除，`PreviewStrip` 的 ROI/区域信号在编辑器里不再连接；`refreshParams()` 槽）
- Modify: `src/09界面/运行画面/TopBar.h/.cpp`（「模板设置」按钮 + `nodeSetupClicked()` + `setNodeSetupEnabled(bool)`）、`RunWindow.h/.cpp`（`nodeSetupRequested(station,node)`；`abi::FramePtr currentFrame(const QString& strStation) const` 经 `StationGrid::view(strStation)->currentFrame()`；节点选中变化时 `setNodeSetupEnabled(!node.isEmpty())`）
- Modify: `src/10应用/main.cpp`（`NodeSetupWindow setup(solution, registry);` 接线见下）、`src/10应用/SolutionAssembler.cpp:131-136`（consumers +1，注释写明节点设置窗口）
- Modify: `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md` 或池块说明所在文档一句（「+ 节点设置窗口 1」）

**Interfaces:**
- main.cpp 接线：
  ```cpp
  quartz::ui::NodeSetupWindow setup(solution, registry);
  QObject::connect(&throttle, &quartz::ui::DisplayThrottle::flushed, &setup, &quartz::ui::NodeSetupWindow::onFlushed);
  QObject::connect(&editor, &quartz::ui::FlowEditController::nodeSetupRequested, &setup,
                   [&](const QString& s, const QString& n, const QString& a, const QString& k) { setup.open(s, n, a, k, editor.previewFrame()); });
  QObject::connect(&window, &quartz::ui::RunWindow::nodeSetupRequested, &setup,
                   [&](const QString& s, const QString& n) { setup.open(s, n, QString(), QString(), window.currentFrame(s)); });
  QObject::connect(&setup, &quartz::ui::NodeSetupWindow::paramCommitted, &window, [&](const QString&, const QString&, const QString&) { window.refreshParams(); });
  QObject::connect(&setup, &quartz::ui::NodeSetupWindow::paramCommitted, &editor, [&](const QString&, const QString&, const QString&) { editor.refreshParams(); });
  QObject::connect(&editor, &quartz::ui::FlowEditController::paramCommitted, &setup, [&](const QString&, const QString&, const QString&) { setup.refreshParams(); });
  ```
  `open()` 内部 `show/raise/activateWindow`。
- 编辑器：`onPropButton`：`pickImage` 保留；其余四个 → `emit nodeSetupRequested(m_pProps->station(), m_pProps->node(), strKey, QString())`；`PropertyPanel::roiEditRequested(k,shape,roi)` → `emit nodeSetupRequested(..., "roi", k)`。删除 Task 4 里加的 `m_pSetup/m_pSetupView` 与相关连接（控制器从此只被设置窗口使用）；`PreviewStrip` 在编辑器里 `setRoiButtonsVisible(false)`、区域条 Hidden（缺省）。
- 运行画面：`TopBar` 按钮放在「编辑流程」旁；`RunWindow` 转发；`currentFrame(station)`。

- [ ] **Step 1: 实现三处改动 + main.cpp**
- [ ] **Step 2: 构建零警告；全量；无头 pass=20；冒烟**
- [ ] **Step 3: 一次性驱动程序（`.tmp_test/u1d-t6/`）**：真实三窗口 + 接线照 main.cpp；场景 ① 运行画面选节点 → `nodeSetupRequested` → 设置窗口可见且标题正确；② 编辑器 `onPropButton("train")` → 设置窗口打开并且方案 `trainRequest` 递增；③ 设置窗口 `runAllClicked` 后叠加/摘要刷新（用 file 来源）。DPI 截图两张（`docs/images/u1d-setup-window-*.png`）。跑完删除。
- [ ] **Step 4: DEVLOG + 提交**

```bash
git commit -m "feat(ui): 节点设置窗口入口与接线——编辑器转交图上交互，运行画面「模板设置」，main.cpp 单例，池块 +1" -- src/09界面/编辑器/FlowEditController.h src/09界面/编辑器/FlowEditController.cpp src/09界面/运行画面/TopBar.h src/09界面/运行画面/TopBar.cpp src/09界面/运行画面/RunWindow.h src/09界面/运行画面/RunWindow.cpp src/10应用/main.cpp src/10应用/SolutionAssembler.cpp DEVLOG.md
```
（截图入库：`git add docs/images/u1d-setup-window-*.png` 后加入路径。）

---

### Task 7: 收尾——README、验收记录、HANDOFF

**Files:**
- Modify: `src/09界面/README.md`（新增 `节点设置/` 四个文件行；`FlowEditController`/`RunWindow`/`TopBar`/`NodeItem`/`FlowCanvas` 行追加 U1-d 变更；`07适配层` 表加 `LocalFlowRunner`）
- Create: `docs/验收记录-U1d.md`（结构照 `docs/验收记录-U1c.md`：结果一览 / 裁定表 / 评审链 / 终审 / 人工验收清单 / 遗留 / 环境备注）
- Modify: `HANDOFF.md`（U1-d 结项状态、待用户验收清单、遗留）
- Modify: 计划文档末尾「执行后记」

- [ ] **Step 1: 写文档**
- [ ] **Step 2: 提交**

```bash
git add docs/验收记录-U1d.md
git commit -m "docs: U1-d 收尾——README/验收记录/HANDOFF" -- src/09界面/README.md docs/验收记录-U1d.md HANDOFF.md docs/superpowers/plans/2026-09-08-quartz-u1d-local-run-node-setup.md DEVLOG.md
```

---

## 自审记录（写计划时）

- 规格覆盖：§4.1→T1；§4.2→T2；§4.3→T3；§5.2→T4；§5.1→T5；§5.3→T6；§8 测试分布在各任务；§9/§10 记入验收记录。
- 类型一致：`LocalRunResult` 含 `strSourceFile`（T2 Step 1 说明处定义）；`buildDisplayPack(rep, table, lstJudgeNodes)` T1/T2 一致；`FlowEngine::run(inst, rc, strStopAfter)` T1/T2 一致；`ISetupView::setRegionBarMode(int, QString)` T4/T5 一致；`NodeSetupWindow::open(station,node,action,key,frame)` T5/T6 一致；`FlowEditController::previewFrame()` T3 产出、T6 消费；`RunWindow::currentFrame(station)` T6 产出并消费。
- 占位扫描：无 TBD；UI 任务给出信号/槽/版面与文案，实现细节由实施者按仓库既有模式（Read 头文件）落地。

---

## 执行后记（2026-09-09）

七个任务全部执行完毕。完整评审链、控制端裁定（Ruling 0–16）、终审分诊表、人工验收清单与遗留见 **`docs/验收记录-U1d.md`**；与设计的偏差见规格文末 §12「实施后记」。

### 提交表

| 任务 | 实施提交 | 修复轮 | 评审结论 |
|---|---|---|---|
| T1 内核最小接口（`strStopAfter` + `buildDisplayPack`） | `c2311f1` | — | sonnet **Approved** 0C/0I/2M |
| T2 `07适配层/LocalFlowRunner` | `7c5e2ca` | `65ae17f` | opus Needs fixes **1C/3I/8M** → 定向复审 All addressed |
| T3 编辑器本地执行（试跑/运行到此/本地结果态） | `a78f036` + `1397eb3` | `eccaa1c` | opus Needs fixes **1C/4I/4M** → 定向复审 All addressed |
| T4 抽 `NodeSetupController` + `ISetupView`（行为不变） | `a845249` | `b2b713f` | opus Needs fixes **1C/3I/3M** → 定向复审 All addressed |
| T5 `NodeSetupWindow` | `9de9530` | `a871ffe` | opus Needs fixes **1C/2I/3M** → 定向复审 All addressed |
| T6 入口与接线（转交 / 「模板设置」/ main.cpp / 池块 +1） | `21c492a` | `f85f7c0` | opus Needs fixes **0C/2I/4M** → 定向复审 All addressed |
| T7 收尾（README / 验收记录 / HANDOFF / doctest / 截图 / 两处后记） | 见 `git log` | — | 纯文档 + 一条用例 + 一张截图 |
| **整链终审（opus）** | — | — | **可结项——修复后可，2C/3I/7M** |
| **终审修复波（U1-d 侧 I1/I2/I3/m1/m3）** | `3fc6d61` | — | 唯一一波；定向复审待控制端回填 |
| **终审 C1/C2（对端 SM 会话落地）** | `fec3c3f` | — | 根因在 `ShapeMatchTool.cpp`（对端领地）；复审待控制端回填 |

### 用例与闸门

- 用例 **238 passed / 1 skipped（开工基线）→ 251 passed / 0 failed / 1 skipped（3750 断言）**，全程只增不减。U1-d 自身 +11 例：`TestDisplayPack`(+2)、`TestLocalFlowRunner`(+3)、`TestNodeItemHitZone`(+1)、`TestNodeSetupController`(+3)、`TestFlowEngine` 的 stopAfter×deadline 回归(+1)、`TestLocalRunHint`(+1)；另 +2 例来自并行 SM 会话的 `fec3c3f`。
- 每一次提交前四道闸门全绿：`cmake --build --preset debug` 零警告零错误；全量用例；无头 `default.json --frames 20 --fps 20` → `pass=20 result=ok`；`quartz.exe` 12 s GUI 冒烟 `ExitCode=0` / 0 条 `[ERROR]` / 无新 crash 目录。
- 界面类无自动化用例（测试进程只有 `QCoreApplication`），靠五个一次性驱动程序 + 五张 DPI 感知截图覆盖：T3 2/2、T4 19/19（两轮）、T5 6/6→11/11、T6 18/18→19/19、T7 3/3。手法与两处环境坑见验收记录 §7。

### 与计划的偏差

1. **计划的自审记录里写 `LocalRunResult` 含 `strSourceFile`**，实际未落地——T2 实施时按简报"以文件为准"改写，源图信息由 `view.pFrame->hoImage` 直接承载（回填的就是算子实际看到的那张图），再存一份路径字符串是第二处会过期的事实来源。T3 消费方只用 `view`/`bOk`/`strError`/`report`，不受影响。
2. **T4 的 `ApplyRoiFn` 比计划多两个参数**（`station`/`node`），**新增 `paramsChanged()` 与 `regionOrInspectActive()`**；理由见规格 §12.1 第 2 条与验收记录 §3。
3. **T5 多抽了一个文件**（`07适配层/LocalRunHint.h/.cpp`，计划的文件清单里没有），理由见规格 §12.1 第 4 条。
4. **T6 多改了两个文件**：`src/tests/TestSolutionAssembler.cpp`（池块常数项 +1 会让两条既有断言当场失败，而闸门要求全量通过；断言值与用例标题、注释一并更新，用例数不变）与 `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`（U1-c §2.3 的池块规则句**补一行带日期的更新说明**而不是改写原句——原句是 U1-c 当时的事实）。
5. **T7 比计划多做四件**：`src/07适配层/README.md` 的持帧账本订正（T6 评审 M3）、顶栏「模板设置」截图（T6 评审 M4）、`TestLocalRunHint` doctest（终审 m4）、规格文末的实施后记（终审两处分叉的落点）。
6. **规格文末的实施后记编号是 §12 而不是简报写的 §13**——规格正文只到 §11，§12 才是接得上的下一节。
