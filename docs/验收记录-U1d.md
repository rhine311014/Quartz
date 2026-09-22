# 验收记录 — U1-d 编辑器本地执行（试跑/运行到此）与独立节点设置窗口

> 2026-09-09 ZJH。设计：`docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`（`442a34c`，用户 09-08 决策 D1「试跑整条 + 单节点都要」/ D3「模板独立窗口，编辑器与运行画面都能开、生产运行中也能改、不停机」/ D4「设计完成后直接实施，明天来检查；不推送」）；计划：`docs/superpowers/plans/2026-09-08-quartz-u1d-local-run-node-setup.md`（`d1f7078`，七任务）。前提：U1-a/U1-b/U1-c 均已结项（`docs/验收记录-U1a.md`/`-U1b.md`/`-U1c.md`）。
> 执行方式：subagent-driven-development，六个实施任务（T1 内核最小接口 / T2 `LocalFlowRunner` / T3 编辑器本地执行 / T4 抽 `NodeSetupController` / T5 `NodeSetupWindow` / T6 入口与接线）各经 实施 → 任务评审 → 修复轮 → 定向复审；T7 本收尾。台账：`.superpowers/sdd/2026-09-08-quartz-u1d-local-run-node-setup/progress.md`（Ruling 0–16）。
> **整链 opus 终审结论**：**可结项——修复后可，2 Critical / 3 Important / 7 Minor**。两条 Critical 的根因都在 `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`（并行 SM 会话的领地），已由对端会话在 `fec3c3f` 落地；U1-d 侧的唯一一波修复（I1/I2/I3/m1/m3）落在 `3fc6d61`。逐条修法、fix-now/defer/drop 分诊表与闸门实测见 §4。
> **两轮定向复审（修复波 / C1-C2）的结论由控制端回填**，见 §4 末尾两行占位。

## 1. 结果一览

| 项 | 值 |
|---|---|
| 自动化用例 | **252 passed / 0 failed / 1 skipped**（真机用例默认跳过），**3762 项断言全过**，零警告（`/W4 /permissive- /utf-8`，`cmake --build --preset debug` 全量重建）。实测于 T7 收尾时的工作树（代码 HEAD `275bf5e` + 本任务新增的 `TestLocalRunHint.cpp`）。切片开工前基线 **238 passed / 1 skipped**；U1-d 自身贡献 `TestDisplayPack`（T1，+2）、`TestLocalFlowRunner`（T2，+3）、`TestNodeItemHitZone`（T3 修复轮，+1）、`TestNodeSetupController`（T4，+3）、`TestFlowEngine` 的 stopAfter×deadline 回归（修复波，+1）、`TestLocalRunHint`（T7，+1）共 **+11 例**；其余 +3 例来自同期并行的 SM 会话（`fec3c3f` 两条并发/摘要用例 + `275bf5e` 一条参考图一致性用例）。用例数全程只增不减。**中途数字**：`fec3c3f` 上 250/3727、加本任务用例后 251/3750、对端 `275bf5e` 落地后 252/3762 |
| 无头冒烟 | `build/Debug/quartz.exe --headless --solution recipes/default.json --frames 20 --fps 20` → `station 工位1 runs=20 ok=20 **pass=20** notOk=0 aborted=0 timeouts=0 dropped=0`，`result=ok`（`recipes/default.json` 全程未改）。七个任务 + 修复波 + 本收尾每一次提交前都跑过同一条，结果一致 |
| GUI 冒烟 | T7 收尾 HEAD 上 12 s（PowerShell `Start-Process` → `CloseMainWindow()` → `WaitForExit`）：`CloseMainWindow=True`、`HasExited=True`、**`ExitCode=0`**；`build/Debug/logs/quartz.log` 本次运行新增 33 行，**`[ERROR]` 0 条**；`logs/crash/` 运行前后均 0 个目录 |
| 驱动程序冒烟 | 五个一次性驱动（各自跑完整目录删除，见 §7）：**T3 2/2**（整条试跑 5/5 节点上色 + 冻结；「运行到此」只上色 1 个节点）· **T4 19/19**（两轮 `FAIL_COUNT=0`，训练落盘/ROI 三元组/取消不提交的等价性）· **T5 6/6 → 修复轮 11/11**（含 C1 的 RED→GREEN 实证）· **T6 18/18 → 修复轮 19/19**（含删节点的正反向两条分支）· **T7 3/3**（顶栏「模板设置」缺省禁用 → 选中节点后可点）。全部进程以 `std::_Exit(0)` 干净退出，全程不合成鼠标/拖放/右键事件 |
| GUI 截图 | 五张入库：`docs/images/u1d-editor-local-run.png`（T3，2254×1397：编辑器试跑后五张卡片全绿、每张标题条右侧一个 ▶、顶栏「试跑完成：OK，5 个节点，10.5 ms；点「冻结」取消可回到实时」）· `u1d-setup-window.png`（T5，2104×1337：设置窗口静态工作图上**只**叠形状匹配的绿色轮廓与原点十字）· `u1d-setup-window-from-run.png` / `u1d-setup-window-from-editor.png`（T6，各 2104×1337：来源格分别是「当前帧」与「试跑回填」）· **`u1d-runwindow-node-setup-button.png`**（T7 本任务，2254×1397：运行画面顶栏「编辑流程 \| 模板设置」并排，左栏「形状匹配」选中、按钮可点，网格出图、右栏 OK 判定）。全部 150% DPI 感知进程外截图 |
| 本切片提交 | 设计 `442a34c`；计划 `d1f7078`；**T1** `c2311f1`；**T2** `7c5e2ca` + 修复轮 1 `65ae17f`；**T3** `a78f036` + `1397eb3` + 修复轮 1 `eccaa1c`；**T4** `a845249` + 修复轮 1 `b2b713f`；**T5** `9de9530` + 修复轮 1 `a871ffe`；**T6** `21c492a` + 修复轮 1 `f85f7c0`；**终审修复波（U1-d 侧五项）`3fc6d61`**；**终审 C1/C2（对端 SM 会话落地）`fec3c3f` + 复审后的修复轮 1 `275bf5e`**。另有八个穿插的 HANDOFF 进度提交（`d46a48b`/`b3c8b69`/`92781f3`/`172d11e`/`576c7b4`/`adc431e`/`3acd6b5`/`849f27a`）与一个对端顺带修告警的提交（`ae14201`）。本文档 + README/HANDOFF/DEVLOG/规格后记/计划后记的结项提交号见 `git log`，本文档不写死。**未推送**（`origin/main` 停在 `3df110d`，本地领先 26 个提交） |

## 2. 控制端裁定（Ruling 0–16）

| # | 裁定 | 代价若错 |
|---|---|---|
| 0 | 并行 SM 会话未提交的文件一律不碰；提交只用 `git commit -m "..." -- <具体路径>` 路径形式，不依赖 index（全局约束，沿用 U1-c §7 的并发教训） | 提交归属错位 |
| 1 | T1 评审的 Minor「`DisplayPack.h` 直接 include `FlowEngine.h`」折入 T2 处理（改前置声明 `struct RunReport;`，`.cpp` 再 include）——成本一行、收窄重编依赖，错了也只是编译失败立刻可见 | 一次编译失败 |
| 2 | DEVLOG 标题超 15 字属文风问题；后续任务简报统一要求标题 ≤15 字、细节写进「修改内容」 | 无 |
| 3 | T2 实施者对简报伪代码的三处适配性修正（`FlowInstance` 非嵌套类型、`const Frame` 指针不能反向转、工作对象改顶层类因 moc 不支持嵌套 `Q_OBJECT`）不阻塞，交评审核实 | 无（均为编译期硬约束） |
| 4 | T2 修复轮 1 修 C1（源图回填的 `Frame` 继承 `*req.pFrame` 以保住 `pKeepAlive` 与元数据）+ I1（拓扑键不排序边）+ I2（`runSync` 头注释禁 UI 线程）+ I3（Worker 持 `atomic_bool` 接 `rc.pStop`，析构先置位再 `quit/wait`）+ 五条 Minor | 一轮返工 |
| 5 | **defer**：`tsp_thread_num`（本地试跑不常驻，抢 CPU 影响可接受）、`pCorrections` 回传（面板已由 `Solution::setParam` 路径回显钳制值，本地实例不需要）——记入本记录 §6 | 本地试跑偶发抢 CPU |
| 6 | 「`bHasFrame` 恒真」与「运行到此截在判定节点之前时 `bOk` 退化」两条交 T3 用**文案**处理：提示区按「已跑部分」措辞，不当成完整合格结论 | 用户误读试跑结论 |
| 7 | T3 疑虑「apply 成功后未解冻」裁定为**应解冻**——本地结果已过期，冻结按钮的语义就是「看本地结果」，折入 T3 修复轮（落地为 I4） | 画布在动、图像停住的自相矛盾画面 |
| 8 | T3 修复轮 C1：预览三步（解冻→`showRecord`→冻结）整体加 ROI/会话/检视三条件闸门（判据与 `onFreezeToggled` 逐字一致），闸住时只 `applyBriefs` 并提示「编辑期预览不刷新」 | **会写坏配方**（用户对着被换掉的底图继续拖 ROI 手柄） |
| 9 | T3 修复轮 I1：`NodeItem` 补 `mouseReleaseEvent`（按 `buttonDownPos` 判热区）且不调基类——基类把选中推迟到 release 才做，只吃 press 挡不住 | 点 ▶ 顺手改选中 |
| 10 | T3 修复轮 I2：加 `m_nLocalEpoch` 世代号（`runLocal` 记，`loadStation`/`applyTopology`/`retryRebuild` 各 `++`），`finished` 时对不上就整条丢弃且不写提示区 | 陈旧结果覆盖新工位、画面永久不动 |
| 11 | T3 修复轮 I3：抽 `leaveLocalResult()` 供 `onFreezeToggled`/`unfreezeAfterRoi`/`loadStation` 三处共用 | 「最像软件卡死」的假死复发 |
| 12 | T3 修复轮 I4：apply/retry 成功后按同一组三条件闸门解冻（Ruling 7 的落地） | 同 Ruling 7 |
| 13 | T4 修复轮 1 修 C1（`finishRoiUi` 发 `sessionStateChanged(false)`、`enterRoiUi` 发 `true`，**写死实参不现问状态**）+ I1（假视图收尾次序改成"先 emit 后清标志"，与真视图 `HalconView.cpp:318/:341` 一致）+ I2（加 `ParentWidgetFn` 钩子，九处弹框改用它）+ I3（`workingImage()` 返回 `CopyImage()` 深拷贝，接口注释改写为存活契约）+ M1/M2；M3（训练判空口径由 `!pFrame` 改成 `!hoWork.IsInitialized()`）**有意保留**并登记 | Task 3 的 I3 整条回退 |
| 14 | T5 修复轮 1 修 C1（`onSessionStateChanged` 缓存 `bActive`，`refreshBarEnabled` 用缓存不回问）+ I1（`setWorkingImage` 前清静态叠加；`open()` 里 `showRecord(RecordView{}, node)` 归零标题与摘要）+ I2（弹框父窗口 `isVisible()?this:nullptr`）+ M1/M2/M3 | 工具条在 ROI 收尾后**永久禁死** |
| 15 | T6 修复轮 1 修 I1（`onFlowChanged` 清节点后同步 `setNodeSetupEnabled`）+ I2（`main.cpp` 把流程替换转给设置窗口复核目标节点，不在则关窗；`runLocal` 补节点存在守卫）+ M2（三处失真注释）；**M1 死接口 `setSelectionLocked`/`setStationEnabled` 保留不删**，在声明处注明「当前无生产调用方、留给将来的锁定场景」——并如实纠正裁定原文里「有测试引用」这句与事实不符的说法；M3（07适配层 README 持帧账本）与 M4（顶栏「模板设置」截图）交 T7 | 动测试的连锁返工 |
| 16 | 终审分诊：**唯一一波修复（U1-d 侧）** fix-now = I1/I2/I3/m1/m3；**defer** = m2/m5/m7（+ 本切片外的既有遗留）记入 §6；**drop** = m6（两处按钮文案，交用户确认）；m4 → T7 补 `TestLocalRunHint` doctest。两条 Critical 因根因在对端领地，另发消息请对端裁定并落地 | 见 §4 |

## 3. 评审链与结论

| 任务 | 内容 | 评审 | 结论 | 提交 / 用例基线 |
|---|---|---|---|---|
| T1 | `FlowEngine::run` 加 `strStopAfter`；显示包打包从 `StationRunner::runOne` 抽成公开的 `buildDisplayPack` | sonnet | **Approved**（0C/0I/**2M**：`DisplayPack.h` 直接 include `FlowEngine.h`（→ Ruling 1 折入 T2）、DEVLOG 标题超 15 字（→ Ruling 2）） | `c2311f1`，240 passed/1 skip，3561 断言，`pass=20`，零警告 |
| T2 | `07适配层/LocalFlowRunner`——工作线程本地跑草稿流程，实例缓存、帧规则、源图回填 | opus | 首轮 **Needs fixes**（**1C/3I/8M**：C1 源图回填的默认构造 `Frame` 丢掉 `pKeepAlive`（相机池块的存活引用）与全部元数据；I1 拓扑键对边排序 → 换边序换不出新键；I2 `runSync` 缺"禁 UI 线程"的硬约定；I3 `rc.pStop` 从未赋值、析构只 `quit/wait`）→ 修复轮 1 九项全修 → 定向复审 **All addressed，无新问题** | `7c5e2ca` + `65ae17f`，243 passed/1 skip，3593 断言，`pass=20` |
| T3 | 编辑器接入本地执行：试跑 = 本地整条、节点卡 ▶「运行到此」、本地结果态与冻结联动、去掉软触发注入 | opus | 首轮 **Needs fixes**（**1C/4I/4M**：C1 编辑期预览闸门缺失（会写坏配方，见 Ruling 8）；I1 点 ▶ 仍会改选中；I2 陈旧结果覆盖新工位；I3 `unfreezeAfterRoi` 漏退本地结果态；I4 应用后未解冻）→ 修复轮 1 全修 + 新增 `TestNodeItemHitZone` → 定向复审 **All addressed** | `a78f036`+`1397eb3`+`eccaa1c`，244 passed/1 skip，3604 断言，`pass=20`，冒烟 0 `[ERROR]`，驱动 2/2，截图入库 |
| T4 | 训练/区域/检视/ROI 收放抽成 `NodeSetupController`（`ISetupView`），**编辑器行为不变** | opus | 首轮 **Needs fixes**（**1C/3I/3M**：C1 收尾信号发的是 `sessionActive()` 而真视图"先 emit 后清标志"，恒发 `true` → 把 T3 的 I3 整条回退成假死；I1 假视图次序与真视图相反把 C1 完整掩盖；I2 九处弹框父窗口为 `nullptr`；I3 `workingImage()` 未深拷贝）→ 修复轮 1 六项全修（先修 I1 得 RED、再修 C1 得 GREEN）→ 定向复审 **All addressed** | `a845249`+`b2b713f`，247 passed/1 skip，3662 断言，`pass=20`，驱动两轮 19/19 |
| T5 | `NodeSetupWindow`——独立节点设置窗口（静态工作图、参数面板、训练/区域/检视/ROI、本地试跑） | opus | 首轮 **Needs fixes**（**1C/2I/3M**：C1 `onSessionStateChanged` 丢掉参数改回问 `sessionActive()`，而 ROI 收尾发生在 `endRoiEdit` 的 emit 栈里 → 四个按钮**永久禁死**，用户只能关窗重开；I1 换图后陈旧静态叠加仍挂在新图上 + 换目标节点时标题/摘要不归零；I2 弹框父窗口）→ 修复轮 1 六项全修 → 定向复审 **All addressed** | `9de9530`+`a871ffe`，247 passed/1 skip，3662 断言，`pass=20`，驱动 6/6 → 11/11，截图入库 |
| T6 | 入口与接线：编辑器转交图上交互、运行画面「模板设置」、`main.cpp` 单例、相机池块 +1 | opus | 首轮 **Needs fixes**（**0C/2I/4M**：I1 改拓扑后「模板设置」按钮不同步（`clearCurrentNode` 用 `QSignalBlocker`，`onNodeSelected` 根本不会被走到 → 按钮亮着却按不动）；I2 设置窗口开着时目标节点被删无人复核（面板空表像"没有参数"、「运行到此」跑整条却说跑到某节点、区域会话写出孤儿文件））→ 修复轮 1 全修 → 定向复审 **All addressed** | `21c492a`+`f85f7c0`，247 passed/1 skip，3662 断言，`pass=20`，驱动 18/18 → 19/19，截图两张入库 |
| T7（本任务） | README（09界面 + 07适配层持帧账本）、`TestLocalRunHint` doctest、顶栏「模板设置」截图、本验收记录、规格实施后记、计划执行后记、HANDOFF、DEVLOG | — | 纯文档 + 一条用例 + 一张截图，无代码评审；见 §1 实测数字 | 见文末 `git log` |
| **整链终审** | 范围 `d1f7078..f85f7c0`（评审包 `review-d1f7078..f85f7c0.diff` + `final-review-files.txt`） | opus | **可结项——修复后可，2 Critical / 3 Important / 7 Minor**（逐条见 §4） | — |
| **终审修复波** | U1-d 侧五项（I1/I2/I3/m1/m3），唯一一波 | — | **已落地** `3fc6d61` | 见 §4 |
| **终审 C1/C2** | 根因在 `src/06检测工具/02形状匹配/ShapeMatchTool.cpp`（对端领地），05:39 发消息、05:40 对端接下、05:59 落地 | opus（复审） | **已落地** `fec3c3f`（按 `assetStem` 互斥 + `loadModel` 比对 `paramDigest`）；复审 **Needs fixes** → 对端**修复轮 1 `275bf5e`** 已落地（1 Important「换了参考图仍被静默复用」+ 锁粒度收窄 + 锁键规范化等 Minor，另新增 1 条用例）。该修复轮自身的复审结论**待控制端回填** | 见 §4 |

## 4. 终审（opus）与修复波 —— 已落地

**结论：可结项——修复后可。2 Critical / 3 Important / 7 Minor。** 范围 `d1f7078..f85f7c0`。裁定见 §2 Ruling 16。修复分两处落地：U1-d 侧五项在 `3fc6d61`；两条 Critical 由并行的 SM 形状匹配会话在 `fec3c3f` 落地（根因文件是对端领地且当时有未提交改动，本线全程未碰该文件）。

### Critical 两条（对端落地 `fec3c3f`）

| # | 一句话 | 修法 |
|---|---|---|
| **C1** | **本地执行器的工作线程与产线工位线程会并发写同一组形状匹配模型资产**：设置窗口点「训练」把 `refImage`/`trainRequest` 推给工位线程走 `train()`，本地执行器此刻对同一节点 `instantiate/applyParams` 也会走进 `train()`/`loadModel()`——两条线程、同一个 `assetStem()`，同时写同一个 `.tmp.gshm` 并同时 `commitTmpFile`，一方 rename 失败就触发失败分支**删掉正式 `.model.json`**（工位下一轮读不到 → ConfigError「未训练」），另一路是 A 的 catch 里 `dropTmpFiles` 删掉 B 刚写好的 `.tmp` | 匿名命名空间加 `s_mtxRegistry` + `s_mapStemLocks`（`QString → shared_ptr<std::mutex>`），`train()`/`loadModel()` 各按 `assetStem()` 取锁持有整段文件读写；锁**按 stem 不按全局**；`train()` 的 `lock_guard` 声明在 `try` **之外**（失败清理有一半在 catch 里，C++ 先栈展开再进 handler）；`run()` 的 `FindGenericShapeModel` 不加锁（每帧都跑、只读内存模型） |
| **C2** | **新实例首次本地验证会读盘上的旧模型并报假 OK**：`applyParams` 里三个变化标志都带 `m_bParamsEverSet &&`，新实例首次调用恒为假，于是只走 `loadModel()`——本地执行器没有缓存实例时就拿**按另一组建模参数训出来的**模型跑完并提示「全部正常」，用户以为的那次训练根本没发生；`writeModelJsonTmp` 早就写了 `paramDigest` 却全仓库没人读 | 抽 `buildInputsJson(p)`/`buildDigest(p)`，键集与 `ShapeMatchParams::modelBuildInputsDiffer` 逐个对齐；摘要口径**收窄到建模输入**（含查找期键会让"第二个实例只给 modelFile"这条既有能力当场废掉）；`readModelJson` 增 `pDigest` 出参，`loadModel` 逐字比对，对不上就 `m_bHasModel=false` + 「未训练：磁盘上的模型是按另一组建模参数训练的（摘要不匹配）…」，交给既有流程（有参考图当场重训、没有则 `run()` 报 ConfigError） |

对端 TDD 实证：并发用例 5 轮里 3 轮 RED（`提交模型资产失败…`、`o.isEmpty()`、缺 `paramDigest`）、摘要用例 6 条断言 RED；加锁 + 摘要闸后两条用例全绿，并发用例连跑 4 次稳定。

### Important 三条（`3fc6d61`）

| # | 一句话 | 修法 | 落点 |
|---|---|---|---|
| **I1** | `strStopAfter` 命中判断只写在循环体末尾，而「截止已过」分支记完 `Timeout` 就 `continue` **绕过了它**——预算耗尽时「运行到此」会把截断点之后的每个节点都记一条 `Timeout`（本该只记到截断点这一个） | deadline 分支 `continue` 之前补一次同样的判断，命中就 `break`；不命中（含 `strStopAfter` 为空的默认情形）行为一字不变 | `FlowEngine.cpp:53-59`；**TDD**：`TestFlowEngine.cpp` 新增用例，RED 实测 `REQUIRE( rep.nodes.size() == 1 )` 得 `2 == 1`，补 `break` 后 GREEN（含"不设 stopAfter 时仍全记 Timeout"的对照组） |
| **I2** | 执行器忙时点设置窗口面板的「训练」：`trainCurrentNode` 已经成功（参考图落盘、`trainRequest` 递增），随后的 `runLocal` 撞上 `busy()` 直接 `return`，`strHintPrefix` 携带的「已保存参考图 …」被**无声吞掉**，提示行只剩「试跑进行中」——用户看不到参考图落在哪，下一步查"为什么训不出模型"时无从下手 | 忙态分支的提示拼上 `strHintPrefix` 并点明这次没有自动验证。**关键判断**：用的是**函数参数**而不是成员 `m_strRunHintPrefix`——此刻成员记的是**在途那次运行**的前缀，改写它会在那次 `finished` 时把这次训练的前缀错接到一次与训练无关的运行结论上 | `NodeSetupWindow.cpp:455-458` |
| **I3** | 编辑器「试跑中…」/「运行到「X」…」走两参 `setHint`，5 秒自动清空，而一次本地运行可能挂几十秒（形状匹配训练秒级起步）——用户还没等到结果提示就先没了，只剩一个禁用的灰按钮，像卡死 | `EditorToolBar` 新增三参重载 `setHint(text, bError, bSticky)`：真时 `m_pHintTimer->stop()` 后直接 return；两参版本委托三参传 `false`（十余处既有调用点行为逐字不变）。`runLocal` 那句改传 `true`；`onLocalRunFinished` 的三处**结论**提示**不改**，仍 5 秒自清——与设置窗口"提示行永不自清"刻意保持两种口径（编辑器的结论是一闪而过的通知，设置窗口的结论要反复对照） | `EditorToolBar.h/.cpp` + `FlowEditController.cpp:665` |

### Minor 七条

| # | 一句话 | 分诊 |
|---|---|---|
| m1 | `main.cpp:297` 注释写「节点设置窗口的四条接线」，实际是五条——漏数了编辑器 → 设置窗口的**反向** `paramCommitted` 连接 | **fix now**（`3fc6d61`：改成「五条」并逐条列出发送方/接收方/信号名/用途，另补一句订正说明） |
| m2 | 「运行到此」只截断**执行**、不省下游节点的**实例化**——`instantiate` 仍会为截断点之后的每个节点建实例，形状匹配那一支照样读模型、必要时还会训练，白花 CPU 与磁盘 | **defer** → §6 |
| m3 | `RailBar::setSelectionLocked` / `selectionRefused` 与 T6 已注明的 `FlowCanvas`/`EditorToolBar` 两处同病（U1-a 起就无生产调用方），缺同款注释 | **fix now**（`3fc6d61`：先 grep 核实 `src/` 内除 `RailBar.cpp` 自身外确无调用方、也无用例，再按既有措辞补注释） |
| m4 | `LocalRunHint` 三函数（两个窗口共用的那句提示）没有任何 doctest，Ruling 6 的措辞分野只靠人工推演兜着 | **→ T7 落地**（`TestLocalRunHint.cpp`，1 例 23 断言；RED 实证见 §7） |
| m5 | 退出时若本地执行器的工作线程正在训练，`LocalFlowRunner` 析构的 `wait()` 无超时、界面也没有任何反馈（停止标志只在节点之间生效，打断不了正在跑的单个节点） | **defer** → §6 |
| m6 | 编辑器的「试跑一帧」与设置窗口的「试跑」是同一件事的两个名字 | **drop**——文案取舍交用户，见 §6 与 HANDOFF §6 |
| m7 | 节点卡 ▶ 在忙态既不灰化也无 tooltip，唯一的可点提示是手型光标；卡片 tooltip 已被节点名占着 | **defer** → §6 |

### 分诊表（fix now / defer / drop）

| 分诊 | 条目 | 去向 |
|---|---|---|
| **fix now（7 条，两处落地）** | C1 形状匹配按 `assetStem` 互斥读写资产；C2 `loadModel` 比对 `paramDigest` 拒绝复用旧模型 → **对端 `fec3c3f`**。I1 `stopAfter` 与预算分支协同 + 回归用例；I2 训练后忙态提示保留前缀并点明「本次未自动验证」；I3 长耗时提示 sticky；m1 接线注释四条→五条；m3 `RailBar` 两个死接口补注释 → **本线 `3fc6d61`** | 全部落地，见上三表 |
| **defer（记 §6）** | m2 运行到此不省下游实例化；m5 退出时训练中 `wait()` 无超时无反馈；m7 ▶ 忙态无灰化无 tooltip；修复波留白：`FlowEditController::runLocal` 自身忙态分支（`:634`「试跑进行中」）未 sticky；T2 defer 的 `tsp_thread_num` 与 `pCorrections` 回传（Ruling 5）；T4 的 `onRegionFinish` 写盘路径与 `PropertyPanel::roiEditRequested` 连线无用例；`RailBar::setSelectionLocked`/`selectionRefused` 等三处死接口保留；运行到此后预览标题与画布选中不一致；实时路径下文件/文件夹来源的预览底图仍是相机帧 | → §6 |　**→ 2026-09-09 08:5x 已修（用户实测触发）：`displayFrameFor`，见 DEVLOG。**
| **drop** | m6（「试跑一帧」/「试跑」两处文案）——不是缺陷，是产品用词取舍，交用户定 | 见 §6 与 HANDOFF §6 |
| **规格与代码分叉，裁定以代码为准** | ① 设计 §4.3 写「忙态时『试跑一帧』/▶/右键项**禁用**」，实现里 ▶ 与右键项**不禁用**、改用 `LocalFlowRunner::busy()` 闸门 + 提示（那两个入口本来就没有"禁用"这一说，而 ROI 编辑期正是用户最想跑一遍看效果的时候）；② 设计 §4.3 写「错误文本最多两条，其余『…』」，实现**只列第一个**（顶栏提示区是单行 `QLabel`，两条会挤到看不清） | 已在规格文末「实施后记」写明，见 `docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md` §12 |

### 修复波闸门实测

| 项 | 数字 |
|---|---|
| 构建 | `cmake --build --preset debug` 全量重建**零警告零错误**（`/W4 /permissive- /utf-8`） |
| 全量用例（`3fc6d61` 提交那一刻，对端 C1/C2 尚未提交） | 248 passed / **2 failed** / 1 skipped——2 个失败**均在 `TestShapeMatch.cpp`**，根源是 `ShapeMatchTool.{cpp,h}` 当时处于并行 SM 会话的**未提交在途状态**，与本波五项改动无因果关系；`-sfe="*TestShapeMatch.cpp"` 排除后 **240 passed / 0 failed**。处理方式与 DEVLOG 2026-09-08「排除 `TestImageSource`：另一会话正在改那个文件」是同一先例 |
| 全量用例（`fec3c3f`，两个提交都在场） | **250 passed / 0 failed / 1 skipped，3727 断言**——上面那 2 个失败随对端修复自然转绿，两组数字互相印证 |
| 全量用例（`fec3c3f` + 本任务的 `TestLocalRunHint`） | **251 passed / 0 failed / 1 skipped，3750 断言**（+1 例 +23 断言） |
| 全量用例（**最终 HEAD `bb334cf`**，控制端 06:40 实测：test cases:  253 |  253 passed | 0 failed | 1 skipped；assertions: 3776 | 3776 passed；无头 `default.json` pass=20；零警告） | 见左 |
| 全量用例（T7 收尾时的工作树，含对端 `275bf5e`） | **252 passed / 0 failed / 1 skipped，3762 断言**（对端修复轮 1 再 +1 例 +12 断言） |
| 无头 `default.json --frames 20 --fps 20` | `station 工位1 runs=20 ok=20 **pass=20** notOk=0 aborted=0 timeouts=0 dropped=0`，`result=ok`（四处 HEAD 上各跑一次，结果一致） |
| GUI 冒烟 | 12 s，`ExitCode=0`；本次运行新增 33 行日志、**0 条 `[ERROR]`**；`logs/crash/` 无新目录 |

### 两轮定向复审

| 复审 | 范围 | 结论 |
|---|---|---|
| 修复波定向复审（sonnet，06:06 回收） | `review-fixwave-3fc6d61.diff`（I1/I2/I3/m1/m3 五项） | **All addressed，无新问题**（附带确认 `FlowEditController::runLocal` 自身忙态分支非 sticky 为已知遗留，见 §6） |
| C1/C2 复审（opus） | `review-peer-fec3c3f.diff`（`ShapeMatchTool.h/.cpp` + `TestShapeMatch.cpp`） | **Needs fixes** → 对端修复轮 1 已落地 **`275bf5e`**：**1 Important**「换了参考图仍被静默复用」（摘要故意不含 `refImage`，于是新实例首次 `applyParams` 时 `bSourceChanged` 恒假、只走 `loadModel`，而 `loadModel` 只看摘要 → 换了参考图但建模参数一字没动时照旧读回旧模型；修法：`readModelJson` 增 `pRefImage` 出参，`loadModel` 在当前 `refImage` 非空时要求它与摘要里那张是**同一个文件**——比的是 `resolveRecipePath` + `normalizePathKey` 规范化之后的路径，不是原始串）+ 训练**计算相移出锁**（原先整段持锁会让工位线程被本地执行器的一次训练堵住几百毫秒到数秒）+ 锁键规范化等 Minor；新增 1 条用例（A 用 ref1 训 → B 只换 ref2 必须当场重训 → C 只给 modelFile 仍可复用），`#if 0` 掉闸门跑出 RED 后恢复 GREEN。**该修复轮自身的复审结论待控制端回填** |
| C1/C2 修复轮 1 复审（opus，06:31 回收） | `review-peer-275bf5e.diff` | **All addressed**：refImage 闸两侧同形式、空 refImage 不比对、锁键归一、空 stem 不加锁、锁收窄后 tmp 原子性/成员赋值/失败清理/无重入均核实；闸门零警告、`TestShapeMatch` 11/11（并发用例 3 连跑稳定）、全量 252/1skip/3762。两条可选建议（canonical 归一边界注释、参考图闸路径等价用例）对端已在 `bb334cf` 追加落地 |

> 两轮复审于 06:01 与 T7 收尾同时派出。C1/C2 那一轮已回收并产生了对端修复轮 1（`275bf5e`，上表已记）；**修复波那一轮本文档写作时尚未回收**。控制端回收后请把结论（Approved / 新发现项）填进上表，并在 §6 追加新产生的遗留项（若有）。**在这一行回填之前，本切片的结项状态是「代码与文档已完成、修复波复审结论待补」。**

## 5. 人工验收清单

对照设计 §4/§5 与用户 09-08 的三条决策。能从驱动程序输出、自动化用例、截图或无头结果核实的条目标 ✅ 并附证据；需要真人在界面上交互的条目标 ☐，操作步骤留给用户（**明天早上的复测按这张表逐条走**）。

### 已由自动化/驱动程序覆盖（✅）

| # | 条目 | 证据 |
|---|---|---|
| A1 | 编辑器「试跑一帧」用当前草稿在本地跑通整条，五个节点全部由「未跑」变绿，预览由未冻结变冻结 | T3 驱动程序（真实 `FlowEditController`，反射调 `onTrialRunClicked()`，不合成鼠标事件）：`after trial run: frozen=1 hint="试跑完成：OK，5 个节点，10.5 ms；点「冻结」取消可回到实时"`，五节点全 `Ok`，**2/2 PASS**；截图 `docs/images/u1d-editor-local-run.png` |
| A2 | 「运行到此」只跑到指定节点为止，提示**不写 OK/NG** | 同上驱动：`after run-to-node: hint="已跑到「图像源」：1 个节点，全部正常，0.1 ms…"`，其余 4 节点回到 `Unrun`。措辞分野另由 `TestLocalRunHint`（1 例 **23 断言**）钉住 |
| A3 | 从**运行画面**顶栏「模板设置」打开设置窗口，目标工位/节点正确，初始工作图来自那一格的帧 | T6 驱动程序（真实三窗口 + 真实 `SolutionAssembler`，**18/18 PASS**）：标题 `Quartz 节点设置 · 工位1 · 形状匹配`、`hint="工作图已就绪（当前帧）；改完参数点「运行到此」看效果"`；截图 `u1d-setup-window-from-run.png` |
| A4 | 从**编辑器**点「训练」转交设置窗口，落盘参考图并自动做一次本地「运行到此」 | 同上驱动：`trainRequest 0 → 1`、`refImage` 由 `${HALCONEXAMPLES}/…` 变成 `assets/工位1/形状匹配.ref.png`、`hint="已保存参考图 …；已跑到「形状匹配」：2 个节点，全部正常，3.0 ms"`；截图 `u1d-setup-window-from-editor.png` |
| A5 | 设置窗口改参数 → 方案落值 → **编辑器与运行画面两处面板都刷新** | 同上驱动：`minScore` 0.25→0.66，`paramCommitted` 计数 +1，两处面板均读到 0.66 |
| A6 | 编辑器删掉设置窗口正开着的那个节点并「应用到运行」→ 顶栏按钮变灰 + 设置窗口自动关闭并说明原因；删别的节点则窗口不关 | T6 修复轮驱动程序（**19/19 PASS**，删节点走**键盘 Delete**）：`I1 运行画面 currentNode=""`、按钮 `isEnabled()=false`；`I2 提示：节点「形状匹配」已不在新流程里，设置窗口已关闭`；反向分支「目标节点仍在 → 窗口不关、面板仍指着「找圆」」同样验到 |
| A7 | 设置窗口里 ROI 在图编辑「确定/取消」收尾后，顶栏四个按钮恢复可点 | T5 修复轮驱动程序（**11/11 PASS**）：临时改回旧写法时实测 `roiEditing=no runEnabled=no`（RED），改回缓存写法后 `roiEditing=no runEnabled=yes`（GREEN） |
| A8 | 顶栏「模板设置」按钮：**缺省禁用**、选中节点后可点 | T7 驱动程序（真实 `RunWindow` + 真实装配器，**3/3 PASS**）：`未选中节点时缺省禁用（实测 enabled=否）`→`setCurrentRow` 选中「形状匹配」→`选中节点后可点（实测 enabled=是）`；截图 `docs/images/u1d-runwindow-node-setup-button.png` |
| A9 | 训练落盘（参考图路径 + `refImage`/`trainRequest` 两连击）、掩模会话新图形→取消的调用序列、ROI 三元组钉住时机、`fnLock` 成对调用 | `TestNodeSetupController`（3 例，54 断言，假视图，不构造任何部件）；T4 等价性驱动程序两轮 **19/19 PASS** |
| A10 | 相机池块 +1（第四个持帧方 = 设置窗口） | `TestSolutionAssembler` 两条池块断言 7→8、9→10；账本重算见 `src/07适配层/README.md`（缺省方案 14/16，余量 2 块） |

### 待用户交互确认（☐）

| # | 条目 | 操作步骤 |
|---|---|---|
| 1 | **试跑一帧（文件夹来源）** | 开 `quartz.exe` → 顶栏「编辑流程」→ 选中「图像源」节点 → 右栏「来源」改成「图片文件夹」并「浏览…」选一个目录 → 点顶栏「试跑一帧」。预期：画布五张卡片按结果上色、预览出图（**图是文件夹里的那张，不是相机帧**）、预览「冻结」按钮变按下态、顶栏提示「试跑完成：OK/NG，5 个节点，X ms；点「冻结」取消可回到实时」。再点一次「试跑一帧」应逐张前进 |
| 2 | **节点卡 ▶「运行到此」** | 同一画布上，点任一节点卡**标题条右上角的 ▶**（或右键该节点 → 菜单第一项「运行到此」）。预期：只有该节点及其上游上色，其余回灰；提示写「已跑到「X」：N 个节点，全部正常 / 有 M 个节点异常」，**不出现 OK/NG 字样**；**点 ▶ 不改变当前选中的节点**（右栏参数面板不跳走） |
| 3 | **产线停着也能试跑** | 运行画面点「停止」→ 再开编辑器 → 点「试跑一帧」。预期：照样跑出结果（这正是 U1-d 要解决的「点试跑没反应」）。相机来源且没有帧时应给一句人话：「相机来源需要一帧：先让产线跑起来，或把图像来源改成单张图片/图片文件夹」 |
| 4 | **产线运行中改参数即时生效** | 运行画面「启动」→ 左栏点一个节点（如「形状匹配」）→ 顶栏「模板设置」→ 在设置窗口右栏改一个参数（如 `minScore`）并回车。预期：**产线不停机**，下一轮起新值生效；编辑器与运行画面的参数页签同步刷新到新值 |
| 5 | **设置窗口：训练 → 自动运行到此** | 设置窗口右栏点「训练」。预期：提示行「已保存参考图 …；已跑到「X」：…」，左侧静态工作图上出现**只属于本节点**的叠加（形状匹配的绿色轮廓 + 原点十字），底部摘要出现分数/个数。**训练失败时应当场看到 `ConfigError` 与原因**（这是本切片要弥补的 SM D1「异步训练失败不可见」） |
| 6 | **换图 / 抓当前帧** | 设置窗口顶栏「换图…」选一张盘上的图；再点「抓当前帧」（需产线在跑）。预期：来源格文字随之变化（「换图」/「抓帧」/「试跑回填」/「当前帧」），**上一轮的叠加图元被清掉**（不会把旧轮廓留在新图上） |
| 7 | **编辑器的图上交互全部转交设置窗口** | 编辑器右栏对形状匹配节点分别点「训练」/「编辑掩模」/「编辑负区域」/「检视」，以及任一 Roi 参数的「在图上编辑」。预期：**编辑器自己的预览条一动不动**，设置窗口开出来并直接进入对应动作；「浏览…」（图像源选文件）仍留在编辑器里用系统文件框 |
| 8 | **关窗再开** | 设置窗口点「关闭」（或标题栏 ×）→ 再从任一入口打开。预期：进行中的区域会话/ROI 编辑先被收掉、界面回到干净状态；再打开时标题、来源格、摘要、提示行都是新目标的，不残留上一次的内容 |
| 9 | **ROI 编辑确定后四键恢复** | 设置窗口里点某个 Roi 参数的「在图上编辑」→ 在图上拖出一个框 → 点「确定」（或「取消」）。预期：编辑期顶栏「换图…/抓当前帧/试跑/运行到此」四键变灰，**确定/取消之后立刻恢复可点**（这是 T5 C1 修的那条：修复前会永久禁死、只能关窗重开） |
| 10 | **拖分割条无重影** | 编辑器与设置窗口里各拖一次中间的分割条（画布/预览、预览/参数面板）。预期：`HalconView` 区域不出现残影或拉伸变形（U1-b 已修过一轮 `AA_DontCreateNativeWidgetSiblings` + 保比例 `resizeRect`，本切片新增了一个同款宿主，需要复核） |

## 6. 遗留

- **检视读侧不在插件互斥内（Ruling 17，接受并注明）**：`NodeSetupController::beginInspect` 在主线程直接读 `.model.json`/`.contours.hobj`，而 C1 的按 `assetStem` 互斥在形状匹配插件 DLL 的匿名命名空间里，界面层拿不到；剩余竞争窗口只有工位/本地线程提交资产时两次改名之间一瞬，读侧已有缺键校验且读完即关。最坏结果是检视弹一次「读不到/缺键」提示、用户再点一次即可；检视是人工动作，不值得为此在界面层加重试或把锁暴露成公共接口。

> 终审分诊的 fix-now 七条全部落地（§4）。本节列 **defer** 与后续需要注意的项；drop 项（m6）单列在末尾。

- **m2 「运行到此」不省下游节点的实例化**（终审 defer）。`strStopAfter` 只截断 `FlowEngine::run` 的执行循环，而 `instantiate` 发生在它之前、按整条流程建实例——截断点之后的形状匹配节点照样 `loadModel()`，缺模型且有参考图时甚至会当场训练。**为什么现在不做**：修法要么在 `LocalFlowRunner` 里先按 `strStopAfter` 裁剪 `Flow`（改的是拓扑，会让实例缓存的"拓扑键"跟着变，连续在不同节点上点 ▶ 会反复重建实例，可能比现在更慢），要么给 `instantiate` 加一个"只建到某节点"的参数（内核接口变更，波及 `StationRunner` 与全部既有用例）——两条都不是本切片能安全收口的规模。**现网影响**：本地试跑的一次性 CPU/磁盘浪费，用户可感知的只是"点 ▶ 比预期慢一点"；不影响正确性（截断点之后的节点确实没有跑、也不出现在报告里）。
- **m5 退出时若工作线程正在训练，析构 `wait()` 无超时、无反馈**（终审 defer）。`LocalFlowRunner` 析构先 `requestStop()` 再 `quit()+wait()`，但停止标志只在**节点之间**生效（`FlowEngine::run` 的既有语义），打断不了正在执行的单个算子——大图形状匹配训练那一下可能是好几秒，这期间窗口已经不响应、也没有任何"正在收尾"的提示，看起来像卡死。**为什么现在不做**：给 `wait()` 加超时之后必须回答"超时了怎么办"——`terminate()` 一条正在写模型资产文件的线程会留下半截 `.tmp`（正是 C1 刚修完的那类问题），比等着更糟；正解是让算子层支持更细粒度的中断，那是算子 ABI 的事。**现网影响**：只在"训练进行中关窗/退出"这个窄窗口里出现，等几秒即可正常退出，不丢数据。
- **m7 节点卡 ▶ 忙态无灰化、无 tooltip**（终审 defer）。忙态由 `LocalFlowRunner::busy()` 在 `runLocal` 里兜住并给提示，但 ▶ 本身不变灰；卡片的 tooltip 已经被节点名占着，要给热区单独一句「运行到此」得在 `hoverMoveEvent` 里来回改 tooltip，会和节点名互相打架。**现网影响**：发现性略差（唯一提示是手型光标），不会误操作。
- **修复波留白：`FlowEditController::runLocal` 自身忙态分支未 sticky**（`FlowEditController.cpp:634` 那句「试跑进行中」）。终审 I3 明确点的是 `:665-666`，本轮未擅自扩大范围。**可达路径**：一次本地运行进行中，用户再经画布 ▶／右键菜单点一次「运行到此」（工具栏那颗按钮已禁用，走不到），会把当前 sticky 的「试跑中…」覆盖成一条 5 秒自清的「试跑进行中」，原运行仍在跑，5 秒后又回到"灰按钮 + 没有任何文字"的状态。**修法**同 I3（改传 `bSticky=true`），一行。
- **T2 defer 两条**（Ruling 5）：① `tsp_thread_num`——本地执行器不设线程数上限，形状匹配训练会用满 CPU，与产线工位线程抢；判断"本地试跑不常驻、影响可接受"。② `pCorrections` 回传——参数被算子内部钳制后的值不回传给面板；现有路径下面板已由 `Solution::setParam` 回显钳制值，本地实例这一份不需要。
- **T4 的两处无用例覆盖**：`onRegionFinish` 的**成功**路径（会写 `.hobj` 并 `setParam`——假视图路径下只能走"空区域=取消掩模"那一支，写真区域需要构造真实 `HRegion` 并经视图回灌）；`PropertyPanel::roiEditRequested → NodeSetupController` 这根连线本身（连线在构造函数里一眼可核，且 12 s 冒烟与 T5/T6 驱动程序都走过它）。
- **三处「归零的锁定类接口」保留不删**（Ruling 15 + 修复波 m3）：`FlowCanvas::setSelectionLocked`、`EditorToolBar::setStationEnabled`、`RailBar::setSelectionLocked`/`selectionRefused`。U1-a/U1-d 之后都没有生产调用方、也没有用例引用（界面部件类在本仓库没有自动化用例——测试进程只有 `QCoreApplication`，起不了 `QWidget`），各自声明处已注明「当前无调用方，保留给将来的锁定场景」。**是否删除交用户定**，见 HANDOFF §6。
- **「运行到此」之后预览标题与画布选中不一致**（T3 修复轮记录）：预览按 `m_strLocalNode` 过滤并显示该节点名，而画布上选中的仍是原来那个节点（这是"点 ▶ 不改选中"的直接后果，两者是同一枚硬币的两面）。不改，记此备查。
- **实时路径下文件/文件夹来源的预览底图仍是相机帧**（设计 §4.2 明列的已知限制，不在本切片修）：`StationRunner` 发布的 `pFrame` 是相机帧，而算子实际读的是盘上的文件。本地试跑这条路径**已经解决**（`LocalFlowRunner` 的源图回填让"用户看到的 = 算子看到的"），产线实时路径没有。
- **规格与代码的两处分叉**（裁定以代码为准，已在规格 §12「实施后记」写明）：忙态用闸门而不禁用 ▶／右键项；异常节点只列第一个而不是最多两条。
- **`PropertyPanel` 仍不订阅 `Theme::changed`**（U1-a 遗留，设计 §9 明确继续 defer）：深浅切换时面板内部的局部配色不跟着换。本切片新增的设置窗口沿用现状。
- **U1-a/U1-b/U1-c 的既有 defer 清单**（`docs/验收记录-U1c.md` §6 与其中引的 U1-b §6）本切片未主动处理，仍然有效、继续转给下一切片；其中 U1-c 的 **M-8 池块基数项** 与本切片的池块 +2 直接相关（见 `src/07适配层/README.md` 的余量核对：缺省方案 14/16，一台相机喂多个工位时公式本身仍然不够），**建议下一切片优先做一次专门的压力实测**。
- **drop：m6「试跑一帧」/「试跑」两处按钮文案**。编辑器顶栏叫「试跑一帧」（U1-b 就叫这个，含义是"用一帧数据跑一遍"），设置窗口顶栏叫「试跑」。终审判定不是缺陷、是产品用词取舍，**交用户确认**（见 HANDOFF §6）：统一成一个词、还是保留两处各自的语境。

### U1-e 追加（2026-09-09）

U1-d 之后紧接着做的两项（设计 `docs/superpowers/specs/2026-09-09-quartz-u1e-file-source-clock-template-pane-design.md`）。两项各自独立提交，闸门各自实测，遗留并入本节。

**A：文件来源工位不开相机（决策 E1）** —— 提交 `37a3ca8`（实施）+ `a5de2bf`（评审修复轮 1）。
新增 `vision::frameSourceOf`（工位取图来源的唯一判据，装配器与运行画面共用）与 `vision::FrameClock`（文件/文件夹来源工位的内部节拍器）；装配器对文件来源工位不建相机、不计池块消费者，硬触发装配期拒绝，软触发把 `setTriggerFn` 接到 `tick()`；图像源加 `fps` 参数；运行画面相机 chip 显示「文件回放（不开相机）」。
闸门（`a5de2bf` 实测）：零警告；全量 **267 passed / 1 skipped / 3948 断言**（基线 255/1/3797，只增不减）；无头 `pass=20 result=ok`；`quartz.exe` 12 s 冒烟 `ExitCode=0`、0 条 `[ERROR]`；文件来源冒烟另跑一遍（default.json 副本改 `source=file`）ExitCode=0、日志见节拍器起停与累计出帧、0 条 `Sim1 grabbing`。

**B：模板制作界面的「模板」浏览窗（决策 E2）** —— 用户 12:02 原话「制作模板界面增加一个浏览窗显示提取到的模板图片和轮廓掩模，这些都应该放在模板制作界面」。
模板资产读取从 `NodeSetupController::beginInspect` 整段抽成不含 QWidget 的 `loadTemplateArtifacts()`（`src/09界面/节点设置/TemplateArtifacts.h/.cpp`），「检视」链与新窗格共用同一份实现与同一套文案；新增只读部件 `TemplatePane`（标题「模板」+ 静态图 + 信息行，最小高 240）；`NodeSetupWindow` 右栏改 `QSplitter(Vertical){ PropertyPanel | TemplatePane }`（初始 60/40），`refreshTemplatePane()` 在 `open()` 与控制器 `paramsChanged()` 两处调用，非 ShapeMatch 节点整块隐藏。
闸门实测：零警告；全量 **269 passed / 1 skipped / 3984 断言**（`a5de2bf` 为 267/1/3948，只增不减；新增 `TestTemplateArtifacts.cpp` 两个用例，先 RED（`LNK2019` 未解析 `loadTemplateArtifacts`）后 GREEN）；无头 `pass=20`；`quartz.exe` 12 s 冒烟 `ExitCode=0`、本次运行 0 条 `[ERROR]`（日志里的三条 `[ERROR]` 全是 09-05/09-07 的历史行）。
截图：`docs/images/u1e-template-pane.png` —— 一次性驱动（`.tmp_test/u1e-b/`，跑完整目录删除、根 `CMakeLists.txt` 临时行已回退并重新 `cmake --preset vs2026`）在临时 Paths 根上训练一份真模型（刹车盘例图 + ROI 170/200–380/420 + 轮毂圆掩模）后 `open("工位1","形状匹配","",QString(),nullptr)`，进程外 DPI 感知截图。图中右栏下半即模板窗格：参考图 + 蓝色 ROI 框 + 绿色模型轮廓 + 黄色半透明掩模 + 信息行「对比度 低/高/最小 = 6/18/4 · 层数 5 · 训练于 …」；左侧工作图为空（本次未给初始帧）是预期，底部提示行即为「无工作图」。

**U1-e 遗留（并入本节）**

- **A · 相机 chip 现算 `frameSourceOf` 而不是读 `RuntimeStats::clocks`**：现方案说的是"按方案配置这一站该不该有相机"，读 `clocks` 才是"按运行期实况它有没有节拍器"；后者更准但要给 `RunWindow` 再接一条统计线。
- **A · `fps` 参数排在 `paramSpecs()` 末尾**：插到 `source` 之后更顺，但会连带改一批按下标取参数的既有断言；同属「采集」组，界面上仍与其余采集项相邻。
- **A · `RuntimeStats::clocks` 未接统计页**：数据已可用且有用例，日志侧有节拍器起停与累计出帧；若要一栏「节拍器」，是 `StatsPanel.h/.cpp` 的独立小改。
- **A · 文件来源方案仍起一个 0 相机的 `CameraSupervisor` 空转线程**：不报错、不打 ERROR，只是一条空转线程 + 一个看门狗登记项；`m_mapCameras.empty()` 时跳过 `attachSupervisor()` 即可省掉。
- **B · 「训练那一瞬间显示上一版模型」——评审 I1/I2，修复轮 1 已修（不再是遗留）**。原状：设计 §4.3 明文「`onLocalRunFinished` 不调」，于是点「训练」后窗格停在旧模板（发 `paramsChanged` 时异步建模尚未发生），掩模/负区域「完成」后更糟——窗格摆出「新掩模 + 旧轮廓」这幅从未真实存在过的画面且不会自愈。修复轮 1 把刷新时机补齐成五个调用点：`open()`、`paramsChanged`、`onLocalRunFinished`（**无论成败**——本地实例在 `instantiate` 阶段就已按新参数重训落盘）、`refreshParams`/`onFlowChanged`、属性面板直接提交四个模板键之一；并让区域会话全成功时新发 `regionSessionFinished`，由窗口触发一次本地「运行到此」，与训练链收敛到同一条路。一次性驱动实测整条链 7/7 PASS（详见 `.tmp_test/u1e-b-report.md` §修复轮 1）。
- **B · 界面层仍无部件级自动化夹具**：`TemplatePane` 与右栏分栏只有一次性驱动 + 截图这一条验收路径（`TemplateArtifacts` 本身有用例）。同 U1-d 的既有状况。

## 7. 环境备注

- **实测环境**：Windows 11 Pro 10.0.22631，主显示器 150% DPI 缩放；CMake preset `vs2026`（生成器 Visual Studio 18 2026）、build preset `debug`；Qt 6.10.1 / HALCON 26.05 / doctest 2.4.12。
- **一次性驱动程序手法**（五个任务共用同一套，各自目录跑完即整目录删除）：`.tmp_test/u1d-tN/` 放 `main.cpp` + `CMakeLists.txt` + `shot.ps1`，根 `CMakeLists.txt` 临时追加一行 `add_subdirectory(.tmp_test/u1d-tN)`，跑完 `git checkout -- CMakeLists.txt` 回退并重新 `cmake --preset vs2026`；`build/Debug` 下的驱动 exe/pdb/ilk、握手标志文件、stdout 重定向文件与 `build/.tmp_test/` 生成目录一并清除。共同纪律：① `SolutionAssembler.cpp` 属于 `quartz` 可执行目标、无独立库可链，直接把这**一个**源文件编进临时目标（同 `src/tests/CMakeLists.txt` 的既有手法，`main.cpp`/`HeadlessRunner.cpp` 不编）；② 接线顺序照 `main.cpp` 的 `assembleAndStart` 五步与"先连信号槽、再 `startAll`"的顺序约束；③ **全程不合成鼠标/拖放/右键事件**——只走公开信号直调、`QMetaObject::invokeMethod`、`QListWidget::setCurrentRow`、`QAbstractButton::click()`、`QDoubleSpinBox::setValue`+`editingFinished`，删节点走**键盘 Delete**；④ 退出走 `std::_Exit(0)` 并先 `solution.clearDirty()`（memory `qt-ui-smoke-harness-pitfalls` 第 1–3 条：合成拖放/右键会挂死、析构期断言用 `_Exit` 规避、`close` 前 `clearDirty` 免得误写配方）；⑤ 涉及模态框的驱动另加 90 s 看门狗（模态框会跑嵌套事件循环，`QTimer` 照样触发）。T7 本任务的驱动 `.tmp_test/u1d-t7/` 已按同一套流程删除，根 `CMakeLists.txt` 的 `git diff` 为空。
- **截图方法**（五张同一手法）：**进程外** PowerShell 脚本 —— `SetProcessDPIAware()` + 驱动程序把设置/运行窗口的 `HWND`（十进制）写进 ready 标志文件（**不靠窗口标题匹配**：标题含中文，PS 5.1 脚本里再写一遍中文只会多一处编码坑）+ `SetForegroundWindow` + `DwmGetWindowAttribute(DWMWA_EXTENDED_FRAME_BOUNDS)`（去掉 Win11 的不可见 resize 边框，否则四周会拍进桌面内容）+ `CopyFromScreen`，存 PNG 后写 ack 文件放驱动程序退出。为什么不从驱动进程内部起 PowerShell：U1-c §7 记录过 `QProcess::start()` 从 Qt GUI 应用内部起截图子进程会卡死（两次独立复现），改成"标志文件握手 + 控制端在外面调"即快又稳。**T7 新踩的一个坑（记此备查）**：`shot.ps1` 里**不能写中文注释**——Windows PowerShell 5.1 把无 BOM 的 `.ps1` 按 ANSI 读，UTF-8 中文字节会被解成乱码并直接打断 `param()` 块的解析（实测报 `Unexpected token ')'`）；改成纯 ASCII 注释后一次通过。
- **`TestLocalRunHint` 的 RED→GREEN**（T7，终审 m4 落地）：`LocalRunHint` 三个函数在 T5 就已存在，"函数不存在"式的 RED 不可得，改用**故意写反一条期望**来证明用例真的走到了那个分支——先把「运行到此」那条的 `CHECK_FALSE(strHint.contains("OK"))` 临时改成 `CHECK(...)`，实测 RED：
  ```
  TestLocalRunHint.cpp(119): ERROR: CHECK( strHint.contains(... "OK") ) is NOT correct!
    values: CHECK( false )
  [doctest] test cases: 1 | 0 passed | 1 failed | 251 skipped
  [doctest] assertions: 23 | 22 passed | 1 failed |
  ```
  （`251 skipped` 是当时被过滤掉的其余用例数；对端 `275bf5e` 之后总数又 +1）
  同一次运行里另外 22 条断言已全过，说明其余期望值都对；改回正确期望后 GREEN（`1 passed / 23 assertions`）。这条 RED 直接证明的就是 Ruling 6 那条分野：截断路径下这句提示里**没有** OK 字样。
- **并行会话的提交穿插**（本切片全程与 SM 形状匹配升级会话共用同一条 `main`）：
  1. **`ae14201`**（对端）夹在 T4 的实施提交与修复轮之间——对端修掉 `TestEvalCore.cpp(86)` 的 C4834（`QFile::open` 丢弃 `[[nodiscard]]`），那条告警是 T4 全量重编时暴露的、属对端领地，本线未动只通知；T4 的修复轮评审包因此按 `review-ae14201..b2b713f.diff` 构建而不是从 `a845249` 起算。
  2. **`fec3c3f`**（对端）是终审 C1/C2 的落地提交，落在本线修复波 `3fc6d61` **之上**；其复审的修复轮 **`275bf5e`**（对端）又落在 T7 收尾期间。本线全程未碰 `ShapeMatchTool.h/.cpp` 与 `TestShapeMatch.cpp`；修复波提交那一刻这三个文件正处于对端的未提交在途状态，全量用例因此有 2 个失败（见 §4 闸门表），对端提交后自然转绿。T7 的闸门在 `275bf5e` 落地后**又整套重跑了一遍**（252/3762、零警告、`pass=20`、12 s 冒烟 `ExitCode=0`），§1 与 §4 记的是这一次的数字。
  3. **DEVLOG 条目一次被卷入**：对端为 `fec3c3f` 写的 DEVLOG 条目（`05:53 - 形状匹配 C1/C2 热修`）在本线修复波 `git commit -- DEVLOG.md` 执行时已在工作树里，被一并带进了 `3fc6d61`。内容在 HEAD、完整无缺，只是条目与代码分处两个提交。**不改写历史**（同 U1-c §4「提交归属」的既有裁定）：`revert`+重提会在对端正改这些文件的窗口期造成更大风险。查 C1/C2 代码认 `fec3c3f`，查它的 DEVLOG 条目认 `3fc6d61`。
  4. **纪律**：本切片所有提交一律 `git -c core.quotepath=false commit -m "..." -- <具体路径…>`，新文件先 `git add <具体文件>`；全程未用 `git add -A` / `git add .` / 裸 `git commit`；提交前 `git diff --staged --stat` 复核暂存清单与预期一致；未 push。
- **T7 提交范围**：`src/tests/TestLocalRunHint.cpp`（新）、`src/tests/CMakeLists.txt`、`src/09界面/README.md`、`src/07适配层/README.md`、`docs/验收记录-U1d.md`（新）、`docs/images/u1d-runwindow-node-setup-button.png`（新）、`docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`、`docs/superpowers/plans/2026-09-08-quartz-u1d-local-run-node-setup.md`、`HANDOFF.md`、`DEVLOG.md`。`git status` 里对端正在改的 `src/06检测工具/02形状匹配/ShapeMatchTool.{h,cpp}` 与 `src/tests/TestShapeMatch.cpp` 一律不加、不 stash、不 checkout。
- **无头输出口径提醒**（沿用 U1-c §7，验收时别误读）：`station`/`node` 行的 `notOk=N` 统计的是「引擎状态非 Ok」的次数（**故障维度**），不是「判定不合格」的次数——判定合格与否由 `pass` 证明，两者不可互相替代。本切片新引入的「运行到此」提示同理：截断路径下**只报事实**（跑到哪、几个节点、有没有异常节点），**不写 OK/NG**，因为判定节点很可能压根没跑到。

**U1-e 结项回填（控制端，2026-09-09 14:05）**
- A 文件来源工位不开相机：`37a3ca8` + 修复轮 `a5de2bf`；opus 评审「规格 ✅，0C/2I/7M」→ 修复轮定向复审 **All addressed**。
- B 模板浏览窗：`5b06be0` + 修复轮 `477ce71`；opus 评审「规格 ✅，0C/3I/4M」→ 修复轮定向复审 **All addressed**（驱动实测：掩模会话完成 → 自动运行到此 → 窗格「训练于」时间戳更新 7/7）。
- 最终 HEAD `477ce71` 闸门（控制端实测）：零警告；`quartz_tests.exe` **269 passed / 0 failed / 1 skipped，3985 断言**（断言数含 `TestFrameClock` 一条按实收帧数循环的断言，随机器浮动 ±1，不作门槛）；无头 `default.json` `pass=20 result=ok`；12 s GUI 冒烟 ExitCode=0、0 条 `[ERROR]`。
- 遗留（延续）：运行画面相机 chip 按配置而非运行期 `RuntimeStats::clocks` 判定；`fps` 参数在面板里排在「浏览…」之后；`clocks` 未接统计页；文件来源方案仍起一个 0 相机的 `CameraSupervisor` 空转线程；`refreshTemplatePane` 每次读盘（人工频率可接受，挂高频信号前需 mtime 缓存）。
