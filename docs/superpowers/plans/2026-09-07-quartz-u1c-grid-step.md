# U1-c 多工位网格与实时/单帧步进 实施计划

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** 运行画面同时显示全部本地工位（网格平铺，点格/左栏双向选中，双击放大），并把「冻结」升级为「实时 | 单帧」两段开关 + 「下一帧」逐帧步进（显示级，相机照常连续采集）。

**Architecture:** 图像区由 `StationGrid`（`QGridLayout` 里 N 个 `StationTile`，每格一个复用的 `HalconView`）替换单个 `HalconView`；排布由纯函数 `gridShape(n)` 决定；逐帧步进由 QtCore 级状态机 `StepGate` 决定「这条记录放行还是只缓存」，`RunWindow::onFlushed` 对每个工位喂各自的格、对选中工位额外走右栏；`TopBar` 的「冻结」换成「实时 | 单帧」+「下一帧」。数据流（`DisplayThrottle` 按工位分槽扇出）与编辑器不动；相机池块规则改为「+2×消费工位数+1」。

**Tech Stack:** C++20 / MSVC 14.52 / Qt 6.10.1 Widgets / HALCON 26.05（`HalconView` 原生 HWindow 复用不改）/ CMake preset `vs2026` + build preset `debug` / doctest

**Spec:** `docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`（§2 网格、§3 单帧、§4 测试与验收、§5 不做）。

## Global Constraints

- 回答与文档简体中文；标识符英文；注释中文、`20260907 ZJH` 开头（跨日改当日）、讲为什么；行尾注释与代码间至少两个空格；多行注释用 `//`；camelCase，成员 `m_`、静态 `s_`，类型前缀 `n/d/b/str/p/vec/map`。
- 零警告（`/W4 /permissive- /utf-8`）。基线用例 **以派发时实测为准（U1-b 结项后 203 跑 + 1 skip、2652 断言）**，只许增不许减。
- 构建 `cmake --build --preset debug`；测试 `build/Debug/quartz_tests.exe`；无头 `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` 仍 `pass=20`。
- **分层不破**：`quartz_ui` 不链 `10应用`；窗口只经 `std::function` 与信号槽拿能力；`RunWindow` 不认识 `FlowEditController`；编辑器（`src/09界面/编辑器/`）与 `HalconView` 本计划不改。
- **测试进程只有 `QCoreApplication`**：`gridShape`、`StepGate` 必须是 QtCore 级纯逻辑并有用例；`StationTile`/`StationGrid`/`TopBar`/`RunWindow` 无自动化用例，闸门 = 零警告 + 全量绿 + 无头 `pass=20` + 12 s 冒烟 + 驱动程序冒烟（`recipes/grid_demo.json`）+ 深浅截图 + 人工验收清单。
- **原生窗口陷阱**：`HalconView` 是原生 HWND，普通 Qt 子部件叠在它上面画不出来——迷你判定块、工位名、件号一律放在格子的**顶部条**里，选中外框由 `StationTile` 自己在 `HalconView` 外围画（`HalconView` 内缩 2 px），不做悬浮层。
- **语义**：单帧 = 显示级（相机照常采集；U1-a D4：图像 + 判定块 + 检查项表 + 件号/节拍冻住，累计计数照走）；作用域 = 选中工位；切工位自动回实时；「下一帧」放行点击后到达的下一条记录，1 s 无新记录则显示缓存最近一帧并底栏提示。
- 颜色只从 `ThemeTokens` 取；彩底文字 `colorOnAccent`；选中外框 `colorSelected`；迷你判定块 OK `colorOk` / NG `colorNg` / 未跑 `colorTextDim`。
- 每个新界面控件入库深色 + 浅色截图各一张（`docs/images/u1c-grid-dark.png` / `u1c-grid-light.png`，2×2 网格）。
- DEVLOG 每次修改后在当日段顶部加条目，改前重读、最小 Edit；一次性文件放 `.tmp_test/u1c-<task>/`，结束删掉；`recipes/default.json` 不许改。
- git：只在 `main` 上按任务提交，**只 add 具体路径**，不 push；提交末尾 `Co-Authored-By: Claude Fable 5.1 <noreply@anthropic.com>`；含中文路径用 `git -c core.quotepath=false`；另一会话可能在同一 worktree 改 `src/06检测工具/`、`src/tests/` 其它文件：不是自己改的一律不加、不 stash、不 checkout；共享的 `src/tests/CMakeLists.txt` / `src/09界面/CMakeLists.txt` 改前重读。
- 动既有类前必须先 Read 头文件（CLAUDE.md 陷阱 7）：`RunWindow.h/.cpp`、`TopBar.h/.cpp`、`RailBar.h`、`HalconView.h`、`VerdictBlock.h`、`StatusFooter.h`、`DisplayThrottle.h`、`SolutionAssembler.cpp:140-195`。

## File Structure

| 文件 | 责任 |
|---|---|
| `src/09界面/运行画面/GridShape.h/.cpp` | `struct GridShape{int nRows, nCols;}`、`gridShape(int nStations)`（纯函数） |
| `src/09界面/运行画面/StepGate.h/.cpp` | 逐帧步进状态机（QtCore 级，可测） |
| `src/09界面/运行画面/StationTile.h/.cpp` | 单格：顶部条（工位名 · 触发模式 · 件号 · 迷你判定块）+ `HalconView` + 选中外框；点击/双击信号 |
| `src/09界面/运行画面/StationGrid.h/.cpp` | N 格排布、按工位名喂记录/判定/件号、选中同步、放大态、清格 |
| `src/09界面/运行画面/TopBar.h/.cpp` | 「冻结」→「实时 \| 单帧」两段 + 「下一帧」；`setViewMode/setNextFrameEnabled`；信号 `viewModeToggled/nextFrameClicked` |
| `src/09界面/运行画面/RunWindow.h/.cpp` | `m_pView` → `m_pGrid`；`onFlushed` 全工位喂格 + 选中工位过 `StepGate` 走右栏；选中同步；放大；超时定时器；快捷键 `N`/→ |
| `src/10应用/SolutionAssembler.cpp` | 池块规则 `+ 2×消费工位数 + 1`（Sim 与插件两处） |
| `recipes/grid_demo.json` | 4 个本地 Sim 工位（两两共用相机），工位 2/4 范围改窄必 NG |
| `src/tests/TestGridShape.cpp`、`TestStepGate.cpp`、`TestSolutionAssembler.cpp`（池块断言更新） | 见各任务 |
| `docs/验收记录-U1c.md`、`docs/images/u1c-grid-dark.png`、`u1c-grid-light.png` | 收尾 |

---

### Task 1: 纯逻辑——`gridShape` 与 `StepGate` + 用例

**Files:**
- Create: `src/09界面/运行画面/GridShape.h/.cpp`、`src/09界面/运行画面/StepGate.h/.cpp`
- Modify: `src/09界面/CMakeLists.txt`、`src/tests/CMakeLists.txt`
- Test: `src/tests/TestGridShape.cpp`、`src/tests/TestStepGate.cpp`（新建）

**Interfaces（Produces）:**
```cpp
namespace quartz::ui {
struct GridShape { int nRows = 1; int nCols = 1; };
GridShape gridShape(int nStations);   // 0/1→1×1，2→1×2（横排），3–4→2×2，5–6→2×3，7–9→3×3，>9→3×3（调用方只铺前 9 个）

class StepGate {
public:
    enum class Mode { Live, Step };
    void setMode(Mode mode);          // Step：进入即冻结、armed=false；Live：清 armed
    Mode mode() const;
    void arm(qint64 nNowMs);          // 「下一帧」：armed=true 并记时刻；Live 下调用无效
    bool armed() const;
    bool admit();                     // 一条记录到达：Live→true；Step&&armed→true 且 armed=false；Step&&!armed→false
    bool timedOut(qint64 nNowMs, int nTimeoutMs = 1000);   // Step&&armed 且 nNow-arm ≥ timeout → 返回 true 一次并清 armed；其余 false
};
}
```

- [ ] **Step 1: 写失败用例**

`src/tests/TestGridShape.cpp`：
```cpp
// 20260907 ZJH 网格排布：工位数 → 行列（设计 §2.1）；0 与 1 同 1×1；2 横排；>9 封顶 3×3
#include <doctest/doctest.h>
#include "GridShape.h"
using quartz::ui::gridShape;
TEST_CASE("gridShape: 工位数到行列的映射") {
    struct Row { int n, r, c; } rows[] = {{0,1,1},{1,1,1},{2,1,2},{3,2,2},{4,2,2},{5,2,3},{6,2,3},{7,3,3},{9,3,3},{12,3,3}};
    for (const Row& x : rows) {
        const auto s = gridShape(x.n);
        CHECK_MESSAGE(s.nRows == x.r, "n=", x.n);
        CHECK_MESSAGE(s.nCols == x.c, "n=", x.n);
        CHECK(s.nRows * s.nCols >= std::min(x.n, 9));
    }
}
```
`src/tests/TestStepGate.cpp`：
```cpp
// 20260907 ZJH 逐帧步进状态机（设计 §3.2）：实时全放行；单帧未按键全拦；按一次放行一条；1 s 无帧超时回退一次；切实时清 armed
#include <doctest/doctest.h>
#include "StepGate.h"
using quartz::ui::StepGate;
TEST_CASE("StepGate: 实时全放行，单帧未 arm 全拦") {
    StepGate g;
    CHECK(g.mode() == StepGate::Mode::Live);
    CHECK(g.admit()); CHECK(g.admit());
    g.setMode(StepGate::Mode::Step);
    CHECK_FALSE(g.admit()); CHECK_FALSE(g.admit());
    CHECK_FALSE(g.armed());
}
TEST_CASE("StepGate: arm 后放行恰一条，随后再拦") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(1000);
    CHECK(g.armed());
    CHECK(g.admit());
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.admit());
}
TEST_CASE("StepGate: 超时只回退一次；Live 下 arm 无效且 timedOut 恒假") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(1000);
    CHECK_FALSE(g.timedOut(1500));
    CHECK(g.timedOut(2000));
    CHECK_FALSE(g.timedOut(2500));   // 已清 armed
    CHECK_FALSE(g.admit());
    g.setMode(StepGate::Mode::Live);
    g.arm(3000);
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.timedOut(9999));
    CHECK(g.admit());
}
TEST_CASE("StepGate: 切回 Live 清 armed，再切 Step 从未 arm 开始") {
    StepGate g;
    g.setMode(StepGate::Mode::Step);
    g.arm(10);
    g.setMode(StepGate::Mode::Live);
    g.setMode(StepGate::Mode::Step);
    CHECK_FALSE(g.armed());
    CHECK_FALSE(g.admit());
}
```
`src/tests/CMakeLists.txt`：在 `TestFlowCanvasModel.cpp` 之后加 `TestGridShape.cpp`、`TestStepGate.cpp`（带 `# 20260907 ZJH U1-c Task 1` 注释）。

- [ ] **Step 2: 跑用例确认编译失败**

- [ ] **Step 3: 实现**

`GridShape.cpp`：`if (n <= 1) return {1,1}; if (n == 2) return {1,2}; if (n <= 4) return {2,2}; if (n <= 6) return {2,3}; return {3,3};`。
`StepGate.h`：成员 `Mode m_mode = Mode::Live; bool m_bArmed = false; qint64 m_nArmMs = 0;`；实现按接口注释；每个分支注释为什么（例如「Live 下 arm 无效：按钮本就隐藏，程序化误调不该改变状态」）。
`src/09界面/CMakeLists.txt` 加四个文件。

- [ ] **Step 4: 全量绿、零警告；Commit**
```bash
git -c core.quotepath=false add "src/09界面/运行画面/GridShape.h" "src/09界面/运行画面/GridShape.cpp" "src/09界面/运行画面/StepGate.h" "src/09界面/运行画面/StepGate.cpp" "src/09界面/CMakeLists.txt" src/tests/TestGridShape.cpp src/tests/TestStepGate.cpp src/tests/CMakeLists.txt DEVLOG.md
git commit -m "feat(ui): 网格排布与逐帧步进纯逻辑（U1-c Task 1）"
```

---

### Task 2: `StationTile` / `StationGrid` 控件 + `TopBar` 实时/单帧/下一帧

**Files:**
- Create: `src/09界面/运行画面/StationTile.h/.cpp`、`src/09界面/运行画面/StationGrid.h/.cpp`
- Modify: `src/09界面/运行画面/TopBar.h/.cpp`、`src/09界面/CMakeLists.txt`
- Test: 无自动化用例（界面类）；本任务必须保持 `RunWindow` 可编译：`TopBar` 旧接口 `setFrozen/freezeToggled` **本任务保留**，Task 3 再删。

**Interfaces（Produces）:**
```cpp
class StationTile : public QWidget {
    Q_OBJECT
public:
    explicit StationTile(const QString& strStation, QWidget* pParent = nullptr);
    QString station() const;
    HalconView* view();                                   // 内嵌 HalconView（内缩 2 px 留外框）
    void setHeader(const QString& strTriggerText);        // 顶部条「工位名 · 触发模式」
    void setPartNo(quint64 nPartNo);                      // 0 显示「—」（与 VerdictBlock 约定一致）
    void setVerdict(VerdictBlock::State state);           // 迷你判定块：Ok 绿 / Ng 红 / Idle 灰（先 Read VerdictBlock.h 的枚举名）
    void setSelected(bool bSelected);                     // 2 px colorSelected 外框
signals:
    void clicked(const QString& strStation);
    void doubleClicked(const QString& strStation);
};
class StationGrid : public QWidget {
    Q_OBJECT
public:
    void setStations(const QStringList& lstStations, const QStringList& lstTriggerText);   // 重建格子，gridShape 排布；>9 只铺前 9 个并 emit overflow(n)
    void showRecord(const QString& strStation, const RecordView& v);   // 喂对应格（冻结由格内 HalconView 处理）
    void setVerdict(const QString& strStation, VerdictBlock::State state);
    void setPartNo(const QString& strStation, quint64 nPartNo);
    void setSelected(const QString& strStation);          // 外框；放大态下同时切换可见格
    QString selected() const;
    void setFrozen(const QString& strStation, bool bFrozen);
    bool frozen(const QString& strStation) const;
    void clearStation(const QString& strStation);         // HalconView::clear + 判定块 Idle + 件号「—」
    void setZoomed(bool bZoomed);  bool zoomed() const;   // 放大态：只显示选中格
    HalconView* view(const QString& strStation);          // 无该工位返回 nullptr
signals:
    void tileClicked(const QString& strStation);
    void tileDoubleClicked(const QString& strStation);
    void overflow(int nStations);                          // 超过 9 个工位时发一次
};
// TopBar 新增
void setViewMode(bool bStep);            // 两段开关外观（QSignalBlocker）；bStep 时显示「下一帧」
void setNextFrameEnabled(bool);
signals: void viewModeToggled(bool bStep); void nextFrameClicked();
```

- [ ] **Step 1: `StationTile`**：垂直布局 0 间距：顶部条 22 px（`QLabel` 名 · 触发、弹簧、`QLabel` 件号、迷你判定块 `QLabel` 40×22 圆角 3 `colorOnAccent` 字）+ `HalconView`（`setContentsMargins(2,0,2,2)`）；`paintEvent` 画外框（选中 `colorSelected` 2 px，否则 `colorBorder` 1 px）；`mousePressEvent`/`mouseDoubleClickEvent` 发信号（注意 `HalconView` 会吃掉自己区域的鼠标事件：在 `HalconView` 上安装 `eventFilter` 捕获 `MouseButtonPress`/`DblClick` 转发为本格信号，不拦截其拖拽缩放）。订阅 `Theme::changed` 重设顶部条与判定块颜色。
- [ ] **Step 2: `StationGrid`**：`setStations` 时 `qDeleteAll` 旧格、按 `gridShape` 放入 `QGridLayout`（等分 stretch）；`m_mapTiles[strStation]`；`setSelected` 更新外框并在放大态下 `setVisible`；`setZoomed(true)` 隐藏非选中格（不 delete，数据流继续）；`overflow` 只在 >9 时 emit 一次。
- [ ] **Step 3: `TopBar`**：把「冻结」按钮换成两段（「实时」「单帧」两个 `setCheckable` 互斥按钮，`QButtonGroup` exclusive）+「下一帧」按钮（缺省隐藏）；QSS 复用 `[primary="true"]` 规则给选中段；`setViewMode(bStep)` 用 `QSignalBlocker`；旧 `setFrozen(bool)`/`freezeToggled` 暂时映射到新开关（`setFrozen(true)` = 单帧）以保持 `RunWindow` 可编译，注释标明 Task 3 删除。
- [ ] **Step 4: CMake、零警告、全量绿、12 s 冒烟（运行画面外观应只变顶栏按钮）；Commit**
```bash
git -c core.quotepath=false add "src/09界面/运行画面/StationTile.h" "src/09界面/运行画面/StationTile.cpp" "src/09界面/运行画面/StationGrid.h" "src/09界面/运行画面/StationGrid.cpp" "src/09界面/运行画面/TopBar.h" "src/09界面/运行画面/TopBar.cpp" "src/09界面/CMakeLists.txt" DEVLOG.md
git commit -m "feat(ui): 工位格与网格控件、顶栏实时/单帧开关（U1-c Task 2）"
```

---

### Task 3: `RunWindow` 接入网格与步进

**Files:**
- Modify: `src/09界面/运行画面/RunWindow.h/.cpp`、`src/09界面/运行画面/TopBar.h/.cpp`（删旧 `setFrozen/freezeToggled`）
- Test: 无新用例；无头 `pass=20`；12 s 冒烟；驱动程序冒烟留 Task 5（需要 `grid_demo.json`，Task 4 产出）

- [ ] **Step 1: 替换图像区**：`m_pView` → `StationGrid* m_pGrid`；构造时 `m_pGrid->setStations(lstStations, 各工位 triggerModeText)`；`QSplitter` 位置与 `setSizes/stretch` 不变。
- [ ] **Step 2: `onFlushed` 重写**：
  1. 计数/左栏/缓存与 F1 两道闸照旧（对所有工位）。
  2. **每个**工位：`m_pGrid->showRecord(s, latest)`（格内 `HalconView` 冻结时自行忽略）、`setVerdict`（由 `latest.bOk`/`bHasFrame` 得 Ok/Ng/Idle）、`setPartNo`。
  3. 选中工位：`if (!m_stepGate.admit()) return;`（单帧未 arm：只缓存不上屏——此时格已冻结、右栏不动）；放行则走右栏四件 + 底栏（现有代码）；若 `StepGate` 在 Step 模式下放行了一条，放行后格要「显示这一条再冻住」：`m_pGrid->setFrozen(s,false); showRecord; setFrozen(s,true)`（先 Read `HalconView::setFrozen` 语义：解冻不自动重画，`showRecord` 才画）。
- [ ] **Step 3: 选中同步与放大**：`RailBar::stationSelected` → `m_pGrid->setSelected`；`StationGrid::tileClicked` → `m_pRail` 程序化选中（`QSignalBlocker` 或 `RailBar::selectStation(name)`——先 Read `RailBar.h`，没有就加一个不发信号的公开方法）+ `onStationSelected` 逻辑；`tileDoubleClicked` → `setZoomed(!zoomed())`；`overflow(n)` → `footerHint("仅显示前 9 个工位（共 n 个）", 5000)`。切工位：`m_stepGate.setMode(Live)` + `m_pGrid->setFrozen(旧工位,false)` + `m_pTopBar->setViewMode(false)`，右栏从缓存重放（现有 `replayStationFromCache`，图像那一步改为 `m_pGrid->showRecord`）。
- [ ] **Step 4: 实时/单帧/下一帧**：`TopBar::viewModeToggled(bStep)` → `m_stepGate.setMode(bStep ? Step : Live)`；`bStep` 时 `m_pGrid->setFrozen(cur,true)`、`setNextFrameEnabled(true)`；`!bStep` 时解冻并 `replayStationFromCache(cur)`。`nextFrameClicked` → `m_stepGate.arm(QDateTime::currentMSecsSinceEpoch())`；成员 `QTimer m_stepTimer`（250 ms）轮询 `timedOut(now)` 为真 → `replayStationFromCache(cur)` + `footerHint("工位无新帧，显示最近一帧", 3000)`。快捷键：`QShortcut(Qt::Key_N)` 与 `Key_Right` → `nextFrameClicked`（仅单帧态）。删除 `onFreezeToggled` 与 `TopBar` 旧接口，`HalconView` 的冻结语义不变。
- [ ] **Step 5: `onFlowChanged`**：`m_pGrid->clearStation(s)` 替代 `m_pView->clear()`；其余不变。`onCameraLinkChanged`/告警逻辑不变。
- [ ] **Step 6: 零警告、全量绿、无头 `pass=20`、12 s 冒烟（单工位 default.json 应显示 1×1 与之前一致）；Commit**
```bash
git -c core.quotepath=false add "src/09界面/运行画面/RunWindow.h" "src/09界面/运行画面/RunWindow.cpp" "src/09界面/运行画面/TopBar.h" "src/09界面/运行画面/TopBar.cpp" DEVLOG.md
git commit -m "feat(ui): 运行画面接入多工位网格与实时/单帧步进（U1-c Task 3）"
```

---

### Task 4: 池块规则 + 四工位示例方案 + 无头核对

**Files:**
- Modify: `src/10应用/SolutionAssembler.cpp`（`:155` Sim 分支与 `:184` 插件分支）、`src/tests/TestSolutionAssembler.cpp`（池块断言）
- Create: `recipes/grid_demo.json`

- [ ] **Step 1: 用例先行**：Read `TestSolutionAssembler.cpp:140-` 的池块用例，把期望值按新规则 `(显式 ? 配置 : 队列×2+4) + 2×消费工位数 + 1` 改写并加一条「两个工位共用一台相机 ⇒ +5」的断言；跑用例确认失败。
- [ ] **Step 2: 改规则**：两处 `+ nConsumers` → `+ 2 * nConsumers + 1`，注释写明「网格每工位一格各持一帧 + 节流器每工位一槽 + 编辑器预览一帧」（设计 §2.3），日志文案里的「+N 个消费工位」同步改。
- [ ] **Step 3: `recipes/grid_demo.json`**：复制 `default.json`，`cameras` 增 `Sim2`（同 folder/fps/loop）；`stations` 四个：`工位1`/`工位2` 用 `Sim1`，`工位3`/`工位4` 用 `Sim2`；流程与 `default.json` 相同，但 `工位2`/`工位4` 的 `找圆.diameterMin/Max` 改为 `100/200`（必 NG）；`modelFile` 各自 `assets/工位N/形状匹配.shm`（训练缓存按工位分目录）。
- [ ] **Step 4: 无头核对**：`build/Debug/quartz.exe --headless --solution recipes/grid_demo.json --frames 20 --fps 20` → 工位1/3 `pass=20`、工位2/4 `pass=0 notOk=20`、四个工位 `dropped=0`、日志无 `nPoolStarved`/池耗尽警告；`default.json` 仍 `pass=20`。
- [ ] **Step 5: 全量绿、零警告；Commit**
```bash
git -c core.quotepath=false add src/10应用/SolutionAssembler.cpp src/tests/TestSolutionAssembler.cpp recipes/grid_demo.json DEVLOG.md
git commit -m "feat(app): 相机池块规则按网格持帧调整，四工位示例方案（U1-c Task 4）"
```

---

### Task 5: 收尾——驱动程序冒烟、截图、验收记录、README、HANDOFF

**Files:**
- Create: `docs/验收记录-U1c.md`、`docs/images/u1c-grid-dark.png`、`docs/images/u1c-grid-light.png`
- Modify: `src/09界面/README.md`（新增 `StationTile/StationGrid/GridShape/StepGate`，`TopBar` 按钮说明）、`HANDOFF.md`、`DEVLOG.md`、本计划末尾「执行后记」

- [ ] **Step 1: 驱动程序冒烟**（`.tmp_test/u1c-t5/`，照 U1-b T6/T7 报告的做法：链 `quartz_ui` + `SolutionAssembler.cpp`，`recipes/grid_demo.json` 副本，`close()` 前 `clearDirty()`，退出用 `std::_Exit(0)`；**不合成拖放/右键**）：验证 ① 2×2 四格各自出图且工位 2/4 迷你块红、1/3 绿；② 程序化点格 3（`StationTile::clicked` 或 `RailBar` 选中）右栏切到工位3；③ 双击格放大只剩一格、再双击还原；④ `TopBar::setViewMode(true)` 后选中格冻结、其它格继续变（比较两次 `currentFrame()` 指针）；⑤ 触发 `nextFrameClicked` 后选中格换了一帧且判定块随之更新，之后再次停住；⑥ 停掉该工位（`assembler.stopAll()`）再按下一帧，1 s 后底栏提示出现；⑦ 切工位后 `TopBar` 回实时。每步观察值写进报告。
- [ ] **Step 2: 截图**：DPI 感知（`SetProcessDPIAware` + 按 PID `EnumWindows` + `GetWindowRect` + `CopyFromScreen`），2×2 网格、选中格 3、单帧态，深浅各一张（浅色用 `reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d light /f`，截完改回 dark）；Read 核对四格、顶部条、迷你判定块、选中外框、顶栏「实时 | 单帧」「下一帧」。
- [ ] **Step 3: 验收记录**：照 `docs/验收记录-U1b.md` 结构（结果一览、裁定表、评审链、终审「待做」、人工验收清单：设计 §4 十条——能从驱动程序/截图核实的 ✅ 附证据，其余 ☐ 附步骤、遗留、环境备注）。
- [ ] **Step 4: README / HANDOFF / 执行后记 / DEVLOG；Commit**
```bash
git -c core.quotepath=false add "docs/验收记录-U1c.md" docs/images/u1c-grid-dark.png docs/images/u1c-grid-light.png "src/09界面/README.md" HANDOFF.md DEVLOG.md docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md
git commit -m "docs(ui): U1-c 验收记录、截图与收尾"
```

---

## 执行后记（2026-09-07，T5 回写；整链终审已出结论、修复波尚未落地，仍需控制端后续补最后一行）

| 任务 | 提交 | 评审结论 | 用例数 |
|---|---|---|---|
| T1 `gridShape` + `StepGate` 纯逻辑 | `e5e0252` | 通过（0 C / 0 I / 4 M，留终审分诊） | 208 + 1 skip，2701 断言 |
| T2 `StationTile`/`StationGrid` + 顶栏两段开关 | `1347f56`+`d12357a`（首次）+ `55cf7af`（修复轮 1） | 首轮 opus Needs fixes（0 C / 4 I / 7 M）→ 修复轮 1 全部落地（M3/M5 归 T3）→ opus 复审 Approved | 213 + 1 skip，驱动程序 16 项+截图 |
| T3 `RunWindow` 接入网格与步进 | `1e0913f` | opus Approved（0 C / 1 I / 7 M，**全部折入整链终审修复波**，不在 T3 本轮修） | 排除并行会话未提交改动后等价 213 + 1 skip，驱动程序 33 项 |
| T4 相机池块规则 + 四工位示例方案 | `3eb0cfd` | 通过（0 C / 0 I / 1 M：DEVLOG 条目挂在并行会话提交上，记录不改） | 213 + 1 skip（含并行会话新增用例），`grid_demo --frames 80` 工位1/3 pass=20、2/4 pass=0 |
| T5 本收尾 | 见本次提交（`docs(ui): U1-c 验收记录、截图与收尾`） | 纯文档 + 截图 + 一次性驱动程序（未改动任何 `.cpp`/`.h`/`CMakeLists.txt`），未派单独评审 | 219 + 1 skip，2941 断言（含并行 SM 会话已提交的新增用例，U1-c 自身未新增） |
| **整链终审** | 评审包 `review-d4750b1..1e0913f-u1cpaths.diff` | **可结项——修复后可（0 C / 5 I / 11 M，含 T3 自身 1I/7M 折算）**；已裁定采纳 12 条修复清单（Ruling 12），**截至本次提交修复波尚未派发/实施** | 详细清单见 `docs/验收记录-U1c.md` §3/§4 |

**与计划的偏差**：

1. **T5 Step 1 驱动程序未按简报字面"链 quartz_ui + SolutionAssembler.cpp"照搬 T3 驱动程序的手法**——T3 自己的驱动程序为了让"下一帧恰好放行一条"这类断言精确成立，选择不起装配器、直接合成 `RecordView` 喂公开槽 `onFlushed`；T5 的七步（尤其步骤⑥"停掉该工位再按下一帧"）需要一个真实可以 `stopAll()` 的 `SolutionAssembler`，因此改照 U1-b T6/T7 报告记录的手法——真实装配器 + `recipes/grid_demo.json` 副本 + 真实 `RunWindow`，`main.cpp` 的 `assembleAndStart` 五步顺序原样照抄。两种手法在各自的任务里都是对的，不是互相矛盾。
2. **T5 截图从"进程内 `Theme::toggle()`"改成"深浅各起一个独立进程"**——原计划设想深色截完在同一进程里 `toggle()` 切浅色再截一张。驱动程序实测发现两个环境相关的坑（均已用真实 `quartz.exe` 做 A/B 对照排除产品代码缺陷，详见 `docs/验收记录-U1c.md` §6/§7）：① `QProcess` 从 Qt GUI 应用内部起 PowerShell 截图子进程会挂起，改为进程外截图 + 标记文件握手；② 驱动程序经 Bash/Git-Bash(MSYS2) 启动时浅色主题下 `TopBar`/`RailBar` 面板底色不能正确刷新，改经 PowerShell `Start-Process` 启动即可。最终两张截图都在各自干净启动的独立进程里拍摄，`--light` 模式下 `Theme::instance().applyFromSettings()` 在任何控件构造之前就读到目标主题，天然避开了"进程内切换"这条路径本身是否有问题这个问题（该问题因此既未被证实也未被证伪，如实记录为遗留观察）。
3. **T3 review 的 1 Important / 7 Minor 全部折入了整链终审修复波，没有在 T3 自己的任务里单开一轮修复**——与 U1-b T3 的先例（那次是"C1 UAF 必须马上修，其余等终审"）不同，U1-c 的控制端判断 T3 抓到的这些问题（放大态拉伸、超时空缓存提示、快捷键 enable 状态等）都不是阻断性的（无 Critical），值得攒到一起用一波修复统一处理，避免"评一次、改一次、再评一次"的多轮开销——这与 Ruling 11/12 的决策是一致的。
4. **整链终审在 T5（本任务）执行期间就已经出结论**，比原计划设想的"五任务全部完成后再终审"提前——控制端判断 T5 只动文档/截图，与终审的代码评审范围（`d4750b1..1e0913f`）不冲突，可以并行（Ruling 11）。这意味着本任务落笔时终审结论已知，但修复波本身仍是**独立于 T5 的后续工作**，`docs/验收记录-U1c.md` §4 只据实转录结论，逐条修法与分诊表留给修复波落地后的收尾任务回填——这一点与 U1-b 当时"T7 与 T5 复审并行，结论未落盘"的情形（表格 T5 那行）类似，都是"文档任务追不上代码评审节奏"时的标准处理方式。

**defer 项去向**：本切片没有产生新的 defer 项——U1-b 遗留 defer 到 U1-c 的完整清单（`docs/验收记录-U1b.md` §6：U1-a 遗留 8 条、工具箱 m1、画布 m6、编辑器 m7、应用级 m11）本切片五个任务均未触及对应文件，原样继续 defer，详见 `docs/验收记录-U1c.md` §6。整链终审修复波里标注 defer 的 M-8（池块基数项）、M-9（热切换契约）留在 U1-c 自己的修复波范围内跟踪，不再上浮成独立的跨切片 defer 项。
