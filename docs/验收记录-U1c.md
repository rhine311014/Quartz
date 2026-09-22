# 验收记录 — U1-c 运行画面多工位网格 + 实时/单帧步进

> 2026-09-07 ZJH。设计：`docs/superpowers/specs/2026-09-07-quartz-u1c-grid-step-design.md`（`70acdc7`，用户 13:40 决策 D-U1c-1「单帧＝显示级逐帧步进」/ D-U1c-2「多工位＝网格平铺」，13:52 确认「开始」）；计划：`docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`（`d4750b1`，五任务）。前提：U1-a（`docs/验收记录-U1a.md`）与 U1-b（`docs/验收记录-U1b.md`）已结项。
> 执行方式：subagent-driven-development，五个任务（T1 `gridShape`/`StepGate` 纯逻辑、T2 `StationTile`/`StationGrid`+顶栏两段开关、T3 `RunWindow` 接入、T4 相机池块规则+四工位示例方案、T5 本收尾）各经实施 → 任务评审（T1/T4/T5 sonnet；T2/T3 opus）。台账：`.superpowers/sdd/2026-09-07-quartz-u1c-grid-step/progress.md`。
> **整链 opus 终审结论**：可结项——修复后可，0 Critical / 5 Important / 11 Minor（T3 自身评审的 1I/7M 已并入同一波）。**修复波（Ruling 12，12 条）已于 2026-09-07 23:2x 实施完毕并结项**——逐条修法、fix-now/defer/drop 分诊表、闸门实测与驱动程序五场景观察值见 §4；深浅两张截图已在修复波 HEAD 重截入库（Ruling 10 预案已执行）。修复波代码提交 `387c23b`（内容随并行会话的 HANDOFF 提交入库，归属错位，见 §4「提交归属」与台账 23:20）。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | **223 passed / 0 failed / 1 skipped**（真机用例默认跳过），**3014 项断言全过**，零警告（`/W4 /permissive- /utf-8`，`cmake --build --preset debug` 全量重建）。实测于修复波 HEAD `387c23b`——与 U1-c 并行的另一会话（SM 形状匹配通用模型升级）在同一 `main` 上的 Task 1–5 已提交并入这个数字；U1-c 自身新增的用例（`TestGridShape`、`TestStepGate` 含修复波 M-7 那条、`TestSolutionAssembler` 池块断言）均含在内且全绿，T2/T3/T5 按 Global Constraints 是界面类无自动化用例。修复波前基线为 219+1 skip / 2941 断言 |
| 无头冒烟 | `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20` → `station 工位1 ... pass=20 notOk=0 aborted=0 timeouts=0 dropped=0`，`result=ok`（回归未破；`recipes/default.json` 全程未改）。`--solution recipes/grid_demo.json --frames 80` → `工位1 pass=20`、`工位2 pass=0`、`工位3 pass=20`、`工位4 pass=0`，四工位 `dropped=0 notOk=0`，`result=ok`（修复波把四处 `modelFile` 改 `.gshm` 之后重跑，结果与改前逐项一致；口径提醒见 §7） |
| 驱动程序冒烟 | T5：一次性驱动 `.tmp_test/u1c-t5/`（已删除）覆盖简报七步，**33 项断言全 PASS**，两轮 `FAIL_COUNT=0`。修复波：一次性驱动 `.tmp_test/u1c-fix/`（已删除，见 §7）覆盖终审五个场景，**21 项断言全 PASS**，两轮 `FAIL_COUNT=0`，逐场景观察值见 §4。两者进程均以 `std::_Exit(0)` 干净退出 |
| GUI 冒烟 | 修复波 HEAD 上 1×1（`default.json`）与 2×2（`grid_demo.json`）各 12 s，两次退出码 0；`logs/quartz.log` 冒烟时段 0 条 `[ERROR]`；`logs/crash/` 无新目录 |
| GUI 截图 | 深浅两张入库 `docs/images/u1c-grid-dark.png`、`docs/images/u1c-grid-light.png`（均 2422×1406 物理像素，150% DPI 感知截图，`SetProcessDPIAware`+`GetWindowRect`+`CopyFromScreen`），**已在修复波 HEAD 按 T5 同一构图重截**。内容：2×2 网格四格皆出图，工位1/3 判定 OK（绿）、工位2/4 判定 NG（红）；工位3 选中（琥珀外框）；顶栏「单帧」高亮 primary、「下一帧」可见；左栏四工位计数与判定色一致；右栏 OK 判定块+五行检查项；底栏件号/本班/节拍/丢帧。深浅两张除配色反转外结构完全一致，人工 Read 逐项核对通过（见 §5、§7）。另有 1×2 / 2×3 放大态核对图各一张（F1 不变形，**不入库**，随 `.tmp_test/u1c-fix/` 删除），结论见 §4 |
| 本切片提交 | 设计 `70acdc7`；计划 `d4750b1`；T1 `e5e0252`；T2 `1347f56`+`d12357a`（首次）+`55cf7af`（修复轮 1，复审 Approved）；T3 `1e0913f`（opus Approved：0C/1I/7M，全部折入终审修复波）；T4 `3eb0cfd`；T5 `555b3b8`；**终审修复波 `387c23b`**（内容随并行会话的 HANDOFF 提交入库，归属错位，见 §4「提交归属」）；本文档 + HANDOFF/DEVLOG 的结项提交号见 `git log`，本文档不写死 |

## 2. 控制端裁定（Ruling 1–12）

| # | 裁定 | 代价若错 |
|---|---|---|
| 1 | 模型——T1 sonnet、T2 sonnet、T3 opus（`RunWindow` 数据流重写、状态机接线）、T4 sonnet、T5 sonnet；评审 sonnet（T1/T4/T5）、opus（T2/T3）；终审 opus | 成本 |
| 2 | 日期 2026-09-07，注释 `20260907 ZJH`；实施者一次只跑一个；评审可并行 | 无 |
| 3 | 迷你判定块用 `VerdictBlock::Verdict{None,Ok,Ng}`（计划里写的 `State` 是笔误），`StationTile::setVerdict(VerdictBlock::Verdict)` | 无 |
| 4 | `RailBar` 无不发信号的程序化选中方法——T3 加 `void selectStation(const QString&)`（`QSignalBlocker` 包 `setCurrentRow`，找不到不动） | 无 |
| 5 | T2 与 T1 评审并行（T2 只消费 `gridShape` 签名；文件零重叠） | T1 若需修也不撞文件 |
| 6 | T2 评审包按路径限定构建（`review-e5e0252..d12357a-t2paths.diff`），排除夹在中间的另一会话提交 `e959433`（SM 形状匹配计划） | 无 |
| 7 | T4 与 T2 评审并行（T4 只改 `SolutionAssembler.cpp`/`TestSolutionAssembler.cpp`/新 recipe，与 T2/T3 零重叠；**此刻无其它实施者在跑**）；T3 等 T2 评审 + T4 提交后串行 | T3 晚一个任务 |
| 8 | T2 修复轮 1（resume 原代理）等 T4 提交后串行派发；简报 `task-2-fix1-brief.md`；M3（`HalconView::redraw` 不可见早退）与 M5（下一帧无接收者）归 T3 | T3 晚一轮 |
| 9 | T3 与 T2 修复复审并行（复审只读；T3 消费的接口签名未变，仅行为收紧）；T2 若需轮 2 则等 T3 提交后串行 | T2 轮 2 晚一个任务 |
| 10 | T5 与 T3 评审并行（T5 只动文档/截图；若 T3 修复改变外观则重截） | 一次重截 |
| 11 | 整链终审在 T5 收尾期间派出（T5 只动文档/截图）；**终审结论 + T3 的 1I/7M + T5 评审合并成唯一一波修复** | 无 |
| 12 | 采纳终审 12 条修复清单（F6 改形为整条显示早退；抽 `returnToLive` 三处复用；`grid_demo` 的 `modelFile` 改 `.gshm` 有条件——SM 会话的 `.shm`→`.gshm` 资产改造已落地，条件满足）；「冻结未覆盖左栏节点行」按设计 §3.1 就地结案，不列入修复波 | 一处回退 |

## 3. 评审链与结论

| 任务 | 内容 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|---|
| T1 | `gridShape`（工位数→行列）+ `StepGate`（逐帧步进状态机） | sonnet | Approved（0C/0I/4M：`GridShape.cpp` 分支注释只复述、`GridShape.h` 两处成员注释缺日期标签、`TestStepGate.cpp:74` 注释缺标签、`arm` 连调两次无用例——全部留终审分诊） | `e5e0252`，208+1 skip，2701 断言，`pass=20`，零警告 |
| T2 | `StationTile`/`StationGrid` 控件 + `TopBar` 「实时\|单帧」两段+「下一帧」 | opus | 首轮 **Needs fixes**（0C/4I/7M：I1 放大态无合法选中整片空白；I2 顶部条 `pHeader` 被全局 QSS 画 `colorBg`（应 `colorPanel`）盖住外框顶边；I3 `None` 判定块对比度约 2.5:1 不达标；I4 内嵌 `HalconView` 继承 320×240 下限致 3×3 顶穿窗高；M1–M7）→ 修复轮 1：I1–I4 + M1/M2/M4/M6/M7 落地（M3/M5 归 T3）→ 复审 **Approved**（9 项全落地，无新问题） | `1347f56`+`d12357a`（首次）+`55cf7af`（修复轮 1），213+1 skip，`pass=20`，驱动程序 16 项+截图 |
| T3 | `RunWindow` 接入 `StationGrid`+`StepGate`，三段式 `onFlushed`，选中态双向同步，放大，超时轮询，快捷键 | opus | **Approved**（0C/1I/7M：I1 双击放大后 `HalconView` 保留旧 `part`，非方形网格会拉伸；M2 缓存为空时超时提示不符+`onFlowChanged` 未停表；M3 `strPrev!=strStation` 守卫死角；M4 回实时/切工位未 `setNextFrameEnabled(false)`；M5 `HalconView.cpp:66` 注释过时；M6 过不了 F1 闸的记录仍画到格；M7 墙钟做超时基准；M8 `RailBar::selectStation` 绕过 `m_bSelectionLocked`；全部偏离接受，**全部并入终审修复波，不在 T3 本轮修**） | `1e0913f`，排除另一会话未提交改动后等价 213+1 skip，`pass=20`，两次冒烟 1×1/2×2，驱动程序 33 项 |
| T4 | 相机池块规则 `+2×消费工位数+1`、`recipes/grid_demo.json` 四工位示例 | sonnet | Approved（0C/0I/1M：DEVLOG 条目因并发提交挂在另一会话提交上——记录不改） | `3eb0cfd`，213+1 skip（含另一会话新增用例），`pass=20`；`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`，`dropped=0` |
| T5（本任务） | 驱动程序冒烟、深浅截图、验收记录、README、HANDOFF、DEVLOG、计划后记 | — | 纯文档+截图，无代码评审；见 §1 实测数字 | 见文末提交号 |
| **整链终审** | 范围 `d4750b1..1e0913f`（U1-c 路径限定，排除另一会话 `(tools)` 提交） | opus | **可结项——修复后可，0 Critical / 5 Important / 11 Minor**（含 T3 自身 1I/7M 折算）：I-1=F1 放大拉伸；I-2=F6 须整条显示早退（只挡格会不同源）；I-3=F2 超时空缓存提示；I-4 单帧态流程替换后格永久黑屏→需 `returnToLive`；I-5 结项证据需在修复波 HEAD 重产 + `grid_demo` 的 `modelFile` 改 `.gshm`（有条件，条件已满足）；Minor：M-1 重名空洞、M-2=F4、M-3=F3、M-4=F7、M-5=F5、M-6 轮询 100 ms、M-7 补用例、M-8 池块基数项（defer）、M-9 热切换契约（defer）、M-10 `PreviewStrip` 注释（范围外）、M-11 卫生 | 评审包 `review-d4750b1..1e0913f-u1cpaths.diff` |
| **终审修复波** | 12 条一次做完（Ruling 12 分诊：fix-now 12 / defer 6 组 / drop 4 / 就地结案 1），逐条修法与分诊表见 §4 | — | **已落地**：零警告；223+1 skip / 3014 断言全绿；`default.json pass=20`；`grid_demo --frames 80` 工位1/3 `pass=20`、2/4 `pass=0`；1×1 与 2×2 各 12 s 冒烟无 `[ERROR]`、无新 crash 目录；驱动程序五场景 21/21；深浅截图重截入库 + 1×2/2×3 放大态核对图（F1 用 A/B 对照确认修复有效） | `387c23b`（归属错位，见 §4「提交归属」） |

## 4. 终审（opus）与修复波 —— 已落地

**结论：可结项——修复后可。0 Critical / 5 Important / 11 Minor。** 范围 `d4750b1..1e0913f`（按路径限定，排除穿插的另一会话 `(tools)` 提交），评审包 `review-d4750b1..1e0913f-u1cpaths.diff`。裁定见 §2 Ruling 11/12：采纳终审的 12 条修复清单（简报 `.superpowers/sdd/2026-09-07-quartz-u1c-grid-step/final-fix-brief.md` D 节；台账 `progress.md` 第 51–54 行）。修复波已实施完毕，唯一一波，内容落在提交 `387c23b`（**提交号说明见本节末尾的「提交归属」**）。

### Important 五条与修法

| # | 问题 | 修法 | 落点 |
|---|---|---|---|
| I-1（=T3 的 I1、F1） | 双击放大后 `HalconView` 保留旧 `part`：`mouseDoubleClickEvent` 里的 `fitToWindow()` 拿的是**重排前**的旧几何（`setVisible`/`setRowStretch` 只投一个 LayoutRequest，函数返回时格子 geometry 一个都没变），随后真正的 `resizeEvent` 在 `m_bPartValid` 为真时走"保持可视矩形、只换显示尺寸"那一支，把按旧宽高比 fit 出来的 part 原样留下 → 1×2 / 2×3 这类非方形网格放大或还原时图像被拉伸 | `applyZoomVisibility()` 末尾 `QTimer::singleShot(0, this, ...)` 把重适配排到事件循环下一轮（那时 `resizeEvent` 已跑过、控件是新尺寸），逐格 `view()->fitToWindow()`；放大态只适配可见那一格，还原态适配全部格 | `StationGrid.cpp:174-193`（`#include <QTimer>` 于 `:7`） |
| I-2（取代原 F6） | 过不了 `nodesKnown` 闸的旧拓扑记录仍被 `feedTile` 画到格上。**终审改形**：只挡格会让格停在旧图、右栏却继续跟着这条旧记录跳，是同一类"图与判定不同源"缺陷从一格扩到整屏 | `onFlushed` 在 `setNodes` 段之后、`feedTile` 之前整条早退：`if (!bNodesKnown) { 当前工位则 setCumulative; return; }`。早退摆在 `admit()` **之前**——旧记录不该消耗用户刚按下的那一次 arm；`m_mapCounter`/`setStationState`/超时提示三处照旧执行（计数跨拓扑连续） | `RunWindow.cpp:386-401` |
| I-3（=T3 的 M2、F2） | 单帧超时回退时无论有没有缓存都提示「工位无新帧，显示最近一帧」；工位从没发布过记录时画面根本没动，这句话陈述了一件没发生的事 | `replayStationFromCache` 改返回 `bool`（无缓存 false）；`onStepTimeout` 按返回值二选一，无缓存时说「工位无可显示的帧」 | `RunWindow.cpp:531-534`/`:571`/`:704-711`；声明 `RunWindow.h:141-145` |
| I-4 | 单帧态下当前工位流程被整段替换 → `clearStation` 刚把格清成黑屏，而 `StepGate` 仍停在 Step 且未 armed、格子也还冻着，新拓扑的第一条记录被 `admit()` 拦下、`feedTile` 撞在冻结上，格永久黑屏且顶栏还写着「单帧」 | 抽 `returnToLive(strStationToUnfreeze)`（停表 → 解冻 → `setMode(Live)` → 两个快捷键 disable → `setViewMode(false)` → `setNextFrameEnabled(false)`），三处复用：`onStationSelected`、`onViewModeToggled` 的 else 分支、`onFlowChanged`（当前工位时） | 实现 `RunWindow.cpp:511-529`；调用 `:293-294`（`onFlowChanged`）、`:461`（切工位）、`:684`（回实时）；声明 `RunWindow.h:129-137` |
| I-5 | 结项证据（用例/无头/冒烟/截图）取自修复波之前的 `1e0913f`；`grid_demo.json` 四处 `modelFile` 仍是 `.shm`（SM 会话已把资产迁到 `.gshm`） | 四处 `.shm`→`.gshm`（条件已满足：SM 迁移 `d4e6d88`+`821844d` 在 main，`TestHeadless` 已改 `.gshm` 且全量绿）；全部闸门在修复波 HEAD 重跑，深浅两张截图重截入库 | `recipes/grid_demo.json:24/63/102/141`；闸门数字见本节末 |

### 分诊表（fix now / defer / drop / 就地结案）

| 分诊 | 条目 | 去向 |
|---|---|---|
| **fix now（12 条，本波全做）** | F1（=I-1）放大重适配；F2（=I-3）超时提示二选一 + `onFlowChanged` 停表；F3 去掉 `strPrev != strStation` 半条件；F4 补 `setNextFrameEnabled(false)`；F5 `HalconView.cpp:66` 注释订正；F6→**I-2 改形**为整条显示早退；F7 `RailBar::selectStation` 尊重 `m_bSelectionLocked`；I-4 `returnToLive` 三处复用；M-1 重名工位不留空洞；M-6 轮询 250→100 ms；M-7 `arm` 连调两次补用例；T1 的 `GridShape.cpp` 2×3 分支注释补「为什么」 | 全部落地，见上表与 §1 |
| **defer** | F8 墙钟做超时基准（`StepGate` 签名是 T1 契约，换 `QElapsedTimer` 留后续）；快捷键单帧态抢方向键；`--frames` 全局累计 / `notOk` 引擎级计数（既有行为，记 §7 环境备注）；M-8 池块基数项；M-9 热切换契约；U1-b defer 到 U1-c 而本切片未做的 12 项 | → U1-d / S3 前整理，见 §6 |
| **drop** | `GridShape.h` / `TestStepGate.cpp` 行尾注释日期标签（终审判定非缺陷）；`redraw()` 不可见守卫依赖 `paintEvent` 补画（设计如此）；DEVLOG 条目归属并发提交（记录不改）；M-10 `PreviewStrip` 注释（本切片范围外） | 不做 |
| **就地结案** | 「冻结未覆盖左栏节点行」——符合设计 §3.1：左栏节点行**不在冻结集内**。冻结的语义是「把屏幕上这张图与它的本帧判定（判定块/检查项表/底栏件号与节拍）停在同一帧」，左栏的工位/节点圆点讲的是"流水线此刻跑到哪一步、各节点状态如何"，属跨帧的运行态而非本帧数据，与底栏跨帧累计同类，继续走才是对的 | 不列入修复波 |

### 修复波闸门实测（本波 HEAD）

| 项 | 数字 |
|---|---|
| 构建 | `cmake --build --preset debug` 全量重建**零警告零错误**（`/W4 /permissive- /utf-8`） |
| 全量用例 | **223 passed / 0 failed / 1 skipped，3014 断言全过**（修复波前基线 219+1 skip/2941 断言；本波 `TestStepGate` +1 条用例 +4 断言，其余增量来自同期并行的 SM 会话 Task 4/5 新增用例） |
| 无头 `default.json --frames 20` | `station 工位1 ... pass=20 notOk=0 aborted=0 timeouts=0 dropped=0`，`result=ok`（`recipes/default.json` 全程未改） |
| 无头 `grid_demo.json --frames 80` | 工位1 `pass=20`、工位2 `pass=0`、工位3 `pass=20`、工位4 `pass=0`，四工位 `dropped=0 notOk=0`，`result=ok`（`.gshm` 改后重跑） |
| GUI 冒烟 | 1×1（`default.json`）与 2×2（`grid_demo.json`）各 12 s，两次均正常退出码 0；`logs/quartz.log` 冒烟时段 0 条 `[ERROR]`；`logs/crash/` 无新目录 |
| 驱动程序 | 一次性驱动 `.tmp_test/u1c-fix/`（已删除）覆盖五个场景，**21 项断言全 PASS，两轮 `FAIL_COUNT=0`**，见下 |
| 核对图 | 深浅两张 2×2 重截入库（2422×1406，同 T5 构图）；另拍 1×2 / 2×3 放大态各一张核对 F1 不变形（不入库） |

**驱动程序五场景观察值**（真实 `SolutionAssembler` + `RunWindow`，接线顺序照 `main.cpp` 的 `assembleAndStart`；程序化交互只走公开信号直调与 `QAbstractButton::click()`，不合成拖放/右键）：

| 场景 | 实测 |
|---|---|
| ① 放大/还原后 1×2、2×3 不变形（F1） | 程序化半部：放大态恰 1 格可见、还原态 4/4 全可见（`singleShot` 重适配未破坏可见性契约）。几何半部靠核对图：1×2、2×3 放大态刹车盘轮廓均为**正圆**、上下（或左右）黑边对称。**A/B 对照**：临时禁用 `applyZoomVisibility` 末尾那段重适配后重拍 2×3 放大态，同一帧（件号 75、分数 0.362802、直径 397.426 px 逐项相同）刹车盘明显被横向拉成**椭圆**——确认这段修复是该现象的唯一变量 |
| ② 单帧态下 `onFlowChanged` 后回实时、格不黑屏（I-4） | 进单帧后「单帧」`isChecked()==true` 且 `frozen("工位1")==true`；`Solution::replaceFlow` 成功后（经 `setFlowChanged` 回调进 `onFlowChanged`）「实时」`isChecked()==true`、「单帧」false、「下一帧」`isVisible()==false`、`frozen("工位1")==false`；随后照 `fnApplyTopology` 走一遍 `stopAll`→`build`→`setPublisher`→`startAll`，3 s 后该格 `currentFrame()` 非空——**不是永久黑屏** |
| ③ 缓存为空时超时提示（F2） | 装配器尚未 `startAll`（`m_mapLatest` 全空）时进单帧并按「下一帧」，1.4 s 后底栏 `QLabel` 文本实测 **「工位无可显示的帧」**（非「工位无新帧，显示最近一帧」） |
| ④ 旧拓扑记录不驱动显示（I-2） | 合成一条含不存在节点名 `这个节点不存在_U1C_FIX` + 检查项「幽灵检查项」的 `RecordView` 直投 `onFlushed`：左栏**未**新增鬼影节点行、右栏检查项表**未**被污染；同时底栏跨帧累计**照旧更新**（注入的 `nPass=777` 已上屏，而「件号 39」「节拍 5 ms」等本帧三件保持不变）——早退前那一句 `setCumulative` 的语义符合预期 |
| ⑤ 重名工位无空洞（M-1） | `setStations({甲,乙,乙,丙})` → 只建 3 格；`QGridLayout::getItemPosition` 实测三格落在 `(0,0) (0,1) (1,0)`（slot 0/1/2 连号），2×2 网格右上角**不留空洞**；`shape` 仍按 `nCount=4` 算 |

### 提交归属

**修复波代码提交：`387c23b`（内容随并行会话的 HANDOFF 提交入库，归属错位，见台账 23:20）。**

本波 11 个路径 `git add` 完成、`git diff --staged --stat` 复核通过之后、`git commit` 执行之前的那个窗口里，并行的 SM 形状匹配会话执行了 `git add HANDOFF.md` + 裸 `git commit`，把已在 index 里的这 11 个文件一并带走——CLAUDE.md「并行 agent 同时 `git add` 撞 stage 冲突」那一条的镜像情形（该条原本约束的是"别用 `git add -A` 偷走别人的改动"，这次是"别用裸 `git commit` 提交别人已暂存的 index"）。`git show 387c23b --stat` 与本波预期路径逐一比对一致，内容经 `git show HEAD:<path>` 复核完整无缺（`returnToLive` 10 处、`QTimer::singleShot` 1 处、`.gshm` 4 处、新用例 1 条均在），闸门数字即在此 HEAD 上实测。

**不改写历史**（控制端裁定）：`revert`+重提会让 `HalconView.cpp` 在并行会话 Task 6 正改这个文件的窗口期短暂回退，风险远大于一次提交标题错配；同 T4 的 DEVLOG 归属错配（§3）按同一先例记录不改。查修复波代码请认 `387c23b` 而非其 subject。**后续纪律**：本切片此后所有提交一律用 `git commit -m "..." -- <path...>` 路径形式，不再依赖 index。



### 4.x 修复波复审（opus）

结论：**Approved**——12 条逐条落地，早退位置/`returnToLive` 六件事/新用例边界语义独立复核自洽，`-tc="StepGate*"` 实跑 5/5；用例总数、无头结果、提交清单与控制端自跑闸门（224 passed / 1 skipped @ `89286b4`）三组数字自洽。新发现 3 条 Minor：M1 `onFlowChanged` 无条件 `m_stepTimer.stop()` 会掐掉另一工位正在等的超时提示（**结项提交已修**：删去该行，停表由 `returnToLive` 覆盖）；M2 `setStations` 落位按 `gridShape(nCount)`、`applyEqualStretch` 按 `gridShape(去重后格数)`，≥5 工位含重名时形状不同源（既有缺陷，记 §6）；M3 `build/Debug/` 遗留一次性驱动程序 exe（结项时已删）。

## 5. 人工验收清单

对照设计 §4 末尾十条。能从驱动程序输出、截图、或无头结果核实的条目标 ✅ 并附证据；需要真人交互或本任务未覆盖路径的条目标 ☐，操作步骤留给用户。

| # | 条目 | 状态 | 证据 / 操作步骤 |
|---|---|---|---|
| 1 | 网格自动排布 | ✅ | 自动化用例 `TestGridShape`（T1，8 组工位数→行列映射，`pass=20` 与零警告已含在 §1 总数里）；驱动程序 STEP0 实测 4 工位→4 个 `StationTile`；两张截图均为标准 2×2 排布；T3 报告 §4 的 `default.json`（1 站）截图另证 1×1 排布（本任务未重截，引用既有记录） |
| 2 | 点格/左栏双向选中 | ✅ | 驱动程序 STEP2：直接调用 `StationTile::clicked("工位3")`（信号→`StationGrid::tileClicked`→`RailBar::selectStation`→`onStationSelected`→`m_pGrid->setSelected`，同一条共享处理函数，代码路径见 `RunWindow.cpp` 选中态双向同步段），实测 `pGrid->selected()=="工位3"` 且 `pRail->currentStation()=="工位3"` 同步。反向（点左栏行）与此共用同一个 `onStationSelected`，函数体不区分入口来源，逻辑对称；未额外从 `RailBar::stationSelected` 信号侧独立起测 |
| 3 | 双击放大还原 | ✅ | 驱动程序 STEP3a/3b：`StationTile::doubleClicked` 直调，`zoomed()` 真→仅 1 格可见，再次双击 `zoomed()` 假→4 格全部可见。**终审 I-1（放大后非方形网格拉伸）已在修复波补测并修复**：修复波驱动程序场景 ① 复核放大/还原后可见格数契约未破（1/1 与 4/4），几何维度另拍 1×2、2×3 放大态核对图各一张，刹车盘轮廓均为正圆；并用"临时禁用重适配"的 A/B 对照拍到同一帧被拉成椭圆的对照图，确认修复有效（§4） |
| 4 | 单帧后画面与判定同步停住 | ✅ | 驱动程序 STEP4：点「单帧」后选中格（工位3）`frozen()==true`；冻结 1.5 s 内 `currentFrame()` 指针不变，同一时段非选中格（工位1）指针持续变化，证明冻结只挡选中格。图像/迷你判定块/件号三件同源绑定（`feedTile` 一次调用，`bThroughFreeze=false` 时整条跳过，见 `RunWindow.cpp` 注释），故图像冻结即隐含判定同步冻结，未单独读判定文本二次验证 |
| 5 | 下一帧换图 | ✅ | 驱动程序 STEP5：点「下一帧」后选中格 `currentFrame()` 指针恰好前进一次，随即重新 `frozen()==true`；两张截图均在此状态之后拍摄，可见件号与判定表联动更新 |
| 6 | 无新帧提示 | ✅ | 驱动程序 STEP6：`assembler.stopAll()` 排空在途记录后按「下一帧」，1.6 s 后底栏出现文本「工位无新帧，显示最近一帧」（`StatusFooter` 子 `QLabel` 实测命中）。**修复波补测另一半**（F2）：缓存为空（装配器尚未 `startAll`）时同样操作，底栏实测「工位无可显示的帧」——两句提示各走各的分支，见 §4 场景 ③ |
| 7 | 切回实时 | ✅ | **修复波补齐**：修复波驱动程序场景 ③ 收尾处直接 `QAbstractButton::click()` 顶栏「实时」段（走真实 `TopBar::viewModeToggled` 信号 → `onViewModeToggled(false)` 这条 T5 未覆盖的显式路径），实测「下一帧」按钮随即隐藏；场景 ② 的流程替换路径同样经 `returnToLive` 回到「实时」并复核了解冻。三条回实时路径（切工位 / 显式点「实时」/ 流程替换）修复波后共用同一个 `returnToLive()` 实现（§4 I-4），不再各写各的 |
| 8 | 切工位回实时 | ✅ | 驱动程序 STEP7：单帧态下点击工位1格，`pBtnLive->isChecked()==true`、`pBtnStep->isChecked()==false`、「下一帧」重新隐藏、原选中格（工位3）`frozen()==false` |
| 9 | 编辑器应用拓扑后对应格重播种 | ✅（等价路径） | T5 驱动程序只构造 `RunWindow`、未构造 `FlowEditController`，当时标 ☐。**修复波场景 ② 走完了 `FlowEditController::applyTopology` 的全部下游动作**：`Solution::replaceFlow`（编辑器「应用到运行」的第一步，经 `setFlowChanged` 回调进 `throttle.dropStation` + `RunWindow::onFlowChanged`）→ `stopAll`→`build`→`bindSolution`→`setPublisher`→`startAll`（即 `main.cpp` 注入给编辑器的 `fnApplyTopology` 那个 lambda 的逐字内容）；实测该格先被 `clearStation` 清空、随后重启出图，`currentFrame()` 由清空态恢复非空。**仍未覆盖的只有编辑器 UI 本身**（画布拖节点 → 点「应用到运行」按钮这段人机交互），产品侧代码路径已全程覆盖。若要端到端复核：打开「编辑流程」，对某工位增删节点后点「应用到运行」，运行画面对应格应清空旧叠加并按新拓扑重新出图，左栏节点表同步刷新（U1-b T6 报告已用另一套驱动程序验证过编辑器侧，`docs/验收记录-U1b.md` §5 条目 5） |
| 10 | 共用相机 4 工位下 `nPoolStarved` 不涨 | ✅ | 本任务无头 `grid_demo.json --frames 80` 实测四工位 `dropped=0`，日志无 `starv`/池耗尽相关告警行；T4 报告已用同一方案独立验证「日志无 starv/池 相关警告」。未通过 `RuntimeStats` API 直接读 `nPoolStarved` 数值（驱动程序未 `setStatsProvider`），以上两处间接证据一致指向未耗尽 |

## 6. 遗留

> 修复波已结项，§4 分诊表的 fix-now 12 条全部落地。本节只列 **defer** 与后续需要注意的项；drop 与就地结案项见 §4 分诊表，不重复。

- **F8 墙钟做超时基准**（终审 defer）：`StepGate::arm/timedOut` 收的是 `QDateTime::currentMSecsSinceEpoch()` 这类墙钟毫秒，系统时间被改（NTP 校时、手动改时区/时钟）时单帧超时会误判——往前跳则立刻超时、往后跳则永远等不到。换 `QElapsedTimer`（单调时钟）是正解，但 `StepGate` 的 `qint64 nNowMs` 签名是 T1 定下的契约、`TestStepGate` 的四条用例全部按"调用方喂时间戳"的纯函数形态写，改签名要连带改用例与 `RunWindow` 三处调用点——留给 U1-d / S3 前整理。现网影响可接受：单帧是调试态操作，最坏结果是一次提示文案不对，画面本身仍由后续记录正常刷新。
- **快捷键单帧态抢方向键**（终审 defer）：单帧态下 `→` 被 `m_pScNextFrameRight` 以 `WindowShortcut` 上下文抢走，此时若焦点在左栏节点列表或右栏检查项表上，右方向键无法做行内导航。已按 M-5 把两个快捷键随模式 `setEnabled`（实时态完全不抢），单帧态这半留作已知取舍：单帧态的主操作就是翻帧，方向键给「下一帧」更顺手。彻底解法是按焦点控件动态让路，留后续。
- **M-8 池块基数项**（终审 defer）：相机池块规则 `+2×消费工位数+1` 里的基数项在极端配置（单相机喂满 9 个工位 + 高帧率 + 界面持帧）下是否仍有余量，终审认为需要一次专门的压力实测才能定论，不在本切片范围。当前 `grid_demo` 四工位实测 `dropped=0`、无池耗尽告警（§5 条目 10）。
- **M-9 热切换契约**（终审 defer）：「装配器重建期间界面该显示什么」目前散落在 `onFlowChanged`（清格 + 回实时）、`onToggleRun`（`setIdle`）、`assembleAndStart` 失败分支（弹框）三处，没有一份统一的状态机契约文档。修复波的 I-4 修掉了其中最尖锐的一个死局，但完整契约留给 U1-d / S3 前整理。
- **人工验收清单 §5 已全部 ✅**（条目 7、9 由修复波驱动程序补测，见 §5 各自证据行）；条目 9 仍有"编辑器 UI 本身的人机交互"这一段未由自动化覆盖，属界面类无自动化用例的既定边界。
- **U1-b 遗留 defer 到 U1-c 的完整清单**（`docs/验收记录-U1b.md` §6）本切片未主动处理，仍然有效、继续 defer 到 U1-d / S3 前整理：
  - U1-a 遗留 8 条，**`PropertyPanel` 订阅 `Theme::changed`** 仍列第一优先（切主题时底部提示条颜色不跟着换）；其余 M8 版本号上屏、⑦ chip 创建样板抽公共构造、I5 左栏「相机行」、`dotIcon` 静态缓存析构顺序、端到端时延彻底解法（`FrameBuilder` 另存同源 `nowUs()` 采集时刻）。
  - 工具箱 m1（`Template` 等隐藏算子搜索不到）、画布 m6（小键盘 Delete/锁定期拖动/圆角命中区）、编辑器 m7（ROI 编辑期未禁用应用/试跑/保存与工具箱拖入、`m_bRebuildPending` 单标志非逐工位）、应用级 m11（`WA_QuitOnClose` 取舍交产品）。
- **本任务截图过程中排查、确认与产品代码无关的两处环境坑**（供以后同类一次性驱动程序参考，详见 §7）：`QProcess` 从 Qt GUI 应用内部起 PowerShell 子进程会挂起（改为进程外截图 + 标记文件握手规避）；驱动程序经 Bash/Git-Bash(MSYS2) 启动时 `TopBar`/`RailBar` 面板底色不能正确响应 `Theme::applyFromSettings()` 定的浅色（经 PowerShell `Start-Process` 启动同一份二进制则完全正常，真实 `quartz.exe` 用相同方式启动全程正常）——两者均已用 A/B 对照排除产品代码缺陷的可能性，不列入 §4 终审清单。

- 修复波复审 M2：`StationGrid::setStations` 与 `applyEqualStretch` 的网格形状不同源（前者 `gridShape(nCount)`，后者 `gridShape(m_mapTiles.size())`），≥5 工位且有重名时格会落在 stretch=0 的行列——修法：`setStations` 把形状存成员，`applyEqualStretch` 与放大还原共用；去向 U1-d。

## 7. 环境备注

> **无头输出口径提醒（终审 defer 项，两条一起看）：**
> 1. **`--frames N` 对多工位方案是全局累计，不是每工位 N**。`grid_demo.json --frames 80` 得到的是四个工位各跑 20 条（80 = 20 × 4 站），不是各跑 80 条。这是 `HeadlessRunner` 的 Tally 既有行为（T4 报告已记），验收时不要把 `station 工位1 runs=20` 误读成"少跑了 60 条"。
> 2. **`station`/`node` 行的 `notOk=N` 统计的是「引擎状态非 Ok」的次数（故障维度），不是「判定不合格」的次数**。工位2/4 的 NG 证据是 **`pass=0`**（20 次运行一次都没判合格），而它们的 `notOk` 恰恰是 **0**——因为算子全部正常跑完、没有任何一个报故障，只是找圆量程被收窄到 100~200 px 后直径必然超差。「`notOk=0`」证明的是「没有任何节点出故障」，「判定合格与否」由 `pass` 证明，两者不可互相替代（同 `docs/验收记录-S1a.md` 的同名提醒）。

- **实测环境**：Windows 11 Pro 10.0.22631，主显示器 150% DPI 缩放；CMake preset `vs2026`（生成器 Visual Studio 18 2026）、build preset `debug`。T5 未修改任何 `src/` 下的 `.cpp`/`.h`，只临时在根 `CMakeLists.txt` 追加一行 `add_subdirectory(.tmp_test/u1c-t5)` 供一次性驱动程序构建，任务结束已回退（`git diff CMakeLists.txt` 为空）；`.tmp_test/u1c-t5/` 整目录已删除。修复波同样只临时追加 `add_subdirectory(.tmp_test/u1c-fix)` 一行、结束后 `git checkout -- CMakeLists.txt` 回退并重新 configure 验证，`.tmp_test/u1c-fix/` 整目录已删除。
- **修复波一次性驱动程序**（`.tmp_test/u1c-fix/`，已删除）：手法沿用 T5（见本节末条），差异有三处。① 场景 ⑤（重名工位）与 ③（缓存为空超时提示）在装配器 `startAll` **之前**跑——`m_mapLatest` 此刻全空正是场景 ③ 需要的前置条件，不必另造一个空方案。② 场景 ④ 合成一条含不存在节点名的 `RecordView` **直调** `window.onFlushed()`（与 T3 驱动程序同手法），因为"旧拓扑记录漏出来"这条窄缝在真实链路上只存在于 `dropStation` 与 `stopAll` 之间的几百毫秒里，靠等是等不稳的。③ 场景 ① 的几何维度靠截图人工核对而非程序化断言——`HalconView::m_part` 无公开读取器，且"图有没有被拉伸"本来就是个视觉判据；为了让这个判据可证伪，额外做了一次 A/B：把 `applyZoomVisibility()` 末尾的重适配临时改成直接 `return`、重新构建后拍同一张 2×3 放大态图，同一帧数据（件号 75、分数 0.362802、直径 397.426 px 逐项相同）下刹车盘明显被横向拉成椭圆，随后 `cp` 回备份、全量重建复核零警告与全量用例仍绿。
- **修复波截图**：脚本 `.tmp_test/u1c-fix/shot.ps1`（已删除）——`SetProcessDPIAware()` → `Start-Process` 起驱动程序 → 轮询 `<out>.ready`（驱动程序写入自己的 `winId()`）→ `SetForegroundWindow` + `GetWindowRect` + `CopyFromScreen` 存 PNG → 写 `<out>.done` 放驱动程序退出。全部四张图均 2422×1406，与 T5 入库的两张同尺寸同构图。深浅主题改由驱动程序在**任何控件构造之前**直接 `Theme::instance().apply(ThemeKind::Light/Dark)` 定死（比 T5 的"先写注册表再 `applyFromSettings()`"少一次外部依赖，效果等价，注册表全程未被本波改写）。
- **注册表键位**：`reg add "HKCU\Software\Quartz\Quartz\ui" /v theme /d dark /f`（深色）/ `/d light /f`（浅色），落点 `HKCU\Software\Quartz\Quartz\ui\theme`。深色截图用驱动程序默认启动态（`Theme::instance().apply(ThemeKind::Dark)` 强制，不依赖注册表现状）；浅色截图改走**独立进程**——先 `reg add ... light`，驱动程序带 `--light` 参数启动，内部 `Theme::instance().applyFromSettings()` 在任何控件构造之前读到 light 并按此构造全部界面，截完 `reg add ... dark` 复原，`reg query` 复核。截图前后各验证过一次注册表值，最终状态是缺省 dark。
- **两处环境坑排查记录**（均已用真实 `quartz.exe` 做 A/B 对照排除产品代码问题，非本任务改动范围）：
  1. **`QProcess::start()` 从本驱动程序（Qt GUI 应用）内部起 PowerShell 截图子进程，两次独立复现在 `ForceTopmost`（`SetWindowPos`/`SetForegroundWindow` 一组 P/Invoke）之后卡死，`waitForFinished(45000)` 到点仍不返回**；同一份 `shot.ps1` 从交互式 PowerShell 会话直接跑只要 <1 s。根因未继续深挖（不是本任务目标），规避方案：驱动程序改成只写一个"状态就绪"标记文件（`ready_dark.flag`/`ready_light.flag`）并原地等待外部写回 `ack_*.flag` 才继续（`waitForAck` 用 `QTimer::singleShot` 400 ms 周期轮询，不阻塞事件循环，工位线程与 `DisplayThrottle` 照常处理），真正的 PowerShell 截图调用移到驱动进程之外、由控制端直接调用（已验证快且稳定）。
  2. **驱动程序经 Bash/Git-Bash（MSYS2）启动时，`--light` 模式下 `Theme::current()` 内部确认已正确读到 `Light`（诊断日志实测打印 `current()=Light`），但 `TopBar`/`RailBar` 两个面板的底色仍停在深色，网格区/右栏等其余控件的底色已正确变浅**——用真实 `quartz.exe` 加同一份 `grid_demo.json`、同样 `reg` 成 light 后全新启动做 A/B 对照，四处底色完全一致，排除了 QSS/调色板机制或 `TopBar`/`RailBar` 代码本身的缺陷；继续排查发现变量是**启动驱动程序的 shell**——同一份 `--light` 二进制改用 PowerShell `Start-Process` 启动，不改代码，底色立即完全一致。判断是 MSYS2 环境继承给子进程的某个变量影响了 Qt 对 `TopBar`/`RailBar`（这两个控件没有具名 QSS 选择器、面板底色纯靠 `qApp` 全局样式表的类型选择器兜底）的 OS 原生调色板判定，与产品代码无关。两张最终入库的截图（含浅色）均改用 PowerShell 启动驱动程序拍摄，深色截图因两种启动方式一贯表现一致，未额外重拍。
- **一次性驱动程序**（`.tmp_test/u1c-t5/`，任务结束已整目录删除，根 `CMakeLists.txt` 临时 `add_subdirectory` 行已回退）：接线手法照 `src/10应用/main.cpp` 的 `assembleAndStart` 五步与"先连信号槽、再 `startAll`"的顺序约束（`RunWindow` 构造与 `bridge→throttle→window::onFlushed` 两条 `connect` 排在 `assembler.setPublisher()`/`startAll()` 之前）；`SolutionAssembler.cpp` 属于 `quartz` 可执行目标、无独立库可链，直接把源文件编进临时目标（同 `src/tests/CMakeLists.txt` 的既有手法）；`recipes/grid_demo.json` 的逐字副本 `.tmp_test/u1c-t5/grid_demo_copy.json`（资产路径按 `Paths::root()` 而非配方文件自身所在目录解析，副本与原件读写同一份 `build/Debug/recipes/assets/` 训练缓存，行为等价，仅避免万一触发关窗自动存时误写回被版本管理的 `recipes/grid_demo.json`）；`recipes/*.json` 全程 `git status`/`git diff --stat -- recipes/` 干净。窗口与顺序执行器堆分配、全程不 `delete`（同 `docs/验收记录-U1b.md` §7 记录的终审修复波驱动程序手法），退出前 `solution.clearDirty()` → `window->close()` → `std::_Exit()`，跳过 `QApplication`/局部对象的正常析构，规避 Debug MSVC 下工位线程收尾期可能触发的 `Q_ASSERT_X` 模态框卡死。程序化交互全部走公开信号直调（`StationTile::clicked`/`doubleClicked`）与 `QAbstractButton::click()`，**不合成拖放/右键**，也不用 `QTest::mouseClick` 之类的 OS 级事件合成。实测中发现并修正一处时序坑：`assembler.stopAll()` 返回后 `DisplayThrottle` 每工位仍可能压着一条尚未按自己 100 ms 周期刷出的缓冲记录，若紧接着立即按「下一帧」，这条迟到的记录会被 `StepGate.admit()` 当成新记录放行、白白消耗掉这次 arm，永远等不到真正的「再无新帧」超时；驱动程序在 `stopAll()` 与按「下一帧」之间插入 600 ms 排空等待后即稳定复现超时分支。
- **T5 提交范围**：只 `git add` 具体路径 `docs/验收记录-U1c.md`、`docs/images/u1c-grid-dark.png`、`docs/images/u1c-grid-light.png`、`src/09界面/README.md`、`HANDOFF.md`、`DEVLOG.md`、`docs/superpowers/plans/2026-09-07-quartz-u1c-grid-step.md`；`git status` 里若有其它未暂存/已暂存改动（例如并行会话正在处理的 `src/tests/CMakeLists.txt`、`TestShapeMatchMask.cpp`）一律不加、不 stash、不 checkout；`DEVLOG.md` 与 `HANDOFF.md` 两个文件另一会话同期也在写，提交前用 `git diff --staged --stat` 核对暂存文件清单与预期一致，且 `git commit` 时显式列出本任务的 7 个路径（而不是裸 `git commit`），避免把并行会话已 `git add` 但尚未提交的文件一并卷入本次提交；不 push。
- **修复波提交范围与并发教训**：代码提交本应是 11 个路径（`src/09界面/运行画面/{RunWindow.h,RunWindow.cpp,StationGrid.cpp,GridShape.cpp,HalconView.cpp,RailBar.h,RailBar.cpp}`、`src/tests/TestStepGate.cpp`、`recipes/grid_demo.json`、两张截图），实际被并行会话的裸 `git commit` 连同其 `HANDOFF.md` 一并提交进 `387c23b`（详见 §4「提交归属」）。**教训**：`git add` 与 `git commit` 之间的那段时间窗，index 是**进程间共享**的可写状态——CLAUDE.md 已有的「不要 `git add -A`」只堵住了一半，另一半是「不要裸 `git commit`」。本切片此后（含本文档所在的结项提交）一律改用 `git commit -m "..." -- <path...>` 路径形式：路径参数会绕过 index 直接从工作区取这几个文件成提交，既不受别人已暂存内容影响，也不会把别人的改动带走。`docs/验收记录-U1c.md`/`HANDOFF.md`/`DEVLOG.md` 三个与并行会话共享的文件另用 `git hash-object -w` + `git update-index --cacheinfo` 的手法（T2 报告 §3 记录的既有做法）逐一核对。
