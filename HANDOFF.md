# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-09 12:33
> 触发原因: **U1-d 结项**——七任务 + 整链 opus 终审（2C/3I/7M）+ 唯一一波修复 + 对端落地的两条 Critical 全部完成，收尾任务（README/验收记录/doctest/截图/HANDOFF）落地，里程碑保存。**定向复审的结论待控制端回填**（见 §3 第一条：C1/C2 那一轮已回收并产生了对端修复轮 `275bf5e`；修复波那一轮尚未回收）。

## 1. 当前任务主题

U1 界面重构（用户 09-06 提出：现代风格、深浅主题、先中文、参数入口、节点画布流程图）。总设计 `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`。

- **U1-a 主题与运行画面：已结项。** 验收记录 `docs/验收记录-U1a.md`。
- **U1-b 流程编辑器：已结项。** 验收记录 `docs/验收记录-U1b.md`。
- **U1-c 多工位网格 + 实时/单帧步进：已结项。** 验收记录 `docs/验收记录-U1c.md`（修复波 `387c23b`，subject 归属错位见其 §4「提交归属」）。
- **U1-d 编辑器本地执行 + 独立节点设置窗口：本次完成，待用户明早验收。** 设计 `docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`（`442a34c`，文末新增 §12「实施后记」记与设计的偏差）；计划 `docs/superpowers/plans/2026-09-08-quartz-u1d-local-run-node-setup.md`（`d1f7078`，七任务，文末有执行后记）；**验收记录 `docs/验收记录-U1d.md`**（§1 结果一览、§2 Ruling 0–16、§3 评审链、§4 终审与修复波含分诊表与闸门实测、**§5 人工验收清单——明早按这张表复测**、§6 遗留、§7 环境备注）。台账 `.superpowers/sdd/2026-09-08-quartz-u1d-local-run-node-setup/progress.md`。
  - **U1-d 做了什么（一句话）**：① 编辑器的「试跑一帧」对**任何触发模式**都在本地用当前草稿真跑一遍整条流程（产线停着也能跑，彻底解决用户 09-08 反馈的「点试跑没反应」），节点卡右上角新增 ▶「运行到此」跑到该节点为止；② 训练/掩模/负区域/检视/ROI 在图编辑全部搬进一个**独立的节点设置窗口**，编辑器与运行画面都能打开它，**产线跑着也能改**（参数/ROI 热更新即时生效、模型训完下一轮生效、不停机）。
  - 进度：T1 内核接口 ✅ `c2311f1`；T2 `LocalFlowRunner` ✅ `7c5e2ca`+`65ae17f`；T3 编辑器本地执行 ✅ `a78f036`+`1397eb3`+`eccaa1c`；T4 抽 `NodeSetupController` ✅ `a845249`+`b2b713f`；T5 `NodeSetupWindow` ✅ `9de9530`+`a871ffe`；T6 入口与接线 ✅ `21c492a`+`f85f7c0`；**终审修复波（U1-d 侧 I1/I2/I3/m1/m3）✅ `3fc6d61`**；**终审 C1/C2（对端 SM 会话落地）✅ `fec3c3f`+复审修复轮 `275bf5e`**；T7 收尾 ✅（本次提交）。
  - 闸门（在对端 `275bf5e` 落地后整套重跑）：**252 passed / 0 failed / 1 skipped，3762 断言**，零警告；无头 `default.json --frames 20 --fps 20` → `pass=20 result=ok`；`quartz.exe` 12 s GUI 冒烟 `ExitCode=0`、新增 33 行日志、0 条 `[ERROR]`、无新 crash 目录。五张截图入库 `docs/images/u1d-*.png`。
- 另一会话在同一 `main` 上并行进行 **SM 形状匹配升级**（已结项，见本文档文末专节）。U1-d 终审的两条 Critical 根因在形状匹配算子，由该会话在 `fec3c3f` 落地、复审后又在 `275bf5e` 补了一轮（换参考图仍被静默复用 + 训练计算移出锁）。

## 2. 已完成的关键步骤

- [x] 2026-09-09 08:16 用户指示推送（由并行 SM 会话执行）：`3df110d..a4308c1`，origin/main = `a4308c1`。之后本线新增 `2a166cc`（启动后自动运行开关）**未推送**。
- [x] 2026-09-09 08:30 用户 07:26「启动后自己运行了」→ 08:13 同意加开关：`run/autoStart`（缺省开）、顶栏「设置」→ 系统设置对话框（`src/09界面/系统页/SettingsDialog`）、关着时只装配不启动；`2a166cc`。观察：`TestTheme` 用两参 `QSettings(org,app)` 写测试值会落进真实注册表 `HKCU\Software\QuartzTest\ThemeTest`（已手工清理一次），`AppSettings` 已改四参构造避免，`Theme.cpp` 同款改法待做。

- [x] **U1-d 七任务 + 终审 + 唯一一波修复**（见 §1）。用例 238 → 252，只增不减；`docs/验收记录-U1d.md` 已写全。
- [x] **2026-09-08 实测修复日**：图像源「来源」参数（相机/单张图片/图片文件夹）`a1fb985`+`31abc1e`；应用到运行不再用过时草稿覆盖方案参数 `7139a4c`；预览分割条重影/拉伸 `5bf1172`；退出断言 `f1f6612`。
- [x] S0-a … S1-b / S2-a / S2-b / T1 工具库 / U1-a / U1-b / U1-c / SM 形状匹配升级：各见对应 `docs/验收记录-*.md`。
- [x] 2026-09-08 21:14 用户授权推送一次：main 推到 `origin`（`a42a05d..a1fb985`，52 个提交）。**之后的推送仍需用户明确要求。**

## 3. 未完成的工作 (重要!)

- [ ] **U1-e（2026-09-09 12:02 用户追加，设计 `docs/superpowers/specs/2026-09-09-quartz-u1e-file-source-clock-template-pane-design.md`，`f4bb555`）**：A 文件来源工位不开相机（`StationFrameSource`/`FrameClock`/装配器按流程选帧源/图像源 `fps`/运行画面「文件回放」）实施完成 `37a3ca8`（265/1skip/3928，无头 pass=20，文件来源冒烟无 `Sim1 grabbing`），**opus 评审进行中**；已知待裁定：读图失败时空节拍帧会让 `HalconView` 每帧刷一条 Warn（修法候选：`displayFrameFor` 无图时返回空 `FramePtr`）。B 模板浏览窗（`TemplateArtifacts`/`TemplatePane`/`NodeSetupWindow` 右栏上下分栏）**待 A 评审通过后派发**。两项各自提交，未推送（origin/main = `a4308c1`）。

- [x] 06:40 U1-d 两轮定向复审结论已回填（修复波：All addressed；对端 `275bf5e`：All addressed；对端追加 `bb334cf` 路径等价用例+注释），台账工作区已删除；最终 HEAD `bb334cf` 闸门：test cases:  253 |  253 passed | 0 failed | 1 skipped，assertions: 3776 | 3776 passed，无头 pass=20，零警告
- [ ] **U1-d 台账工作区待删**：`.superpowers/sdd/2026-09-08-quartz-u1d-local-run-node-setup/`（同 U1-a/U1-b/U1-c 结项后的既有流程）。删前先确认两轮复审已回填——`progress.md` 与七份 `task-N-report.md`、`fixwave-report.md` 里的细节都已摘进 `docs/验收记录-U1d.md`，正常情况下回填完即可直接删。
- [ ] **用户明早的人工验收**：`docs/验收记录-U1d.md` §5 有两组清单——**A1–A10 是已由驱动程序/用例覆盖的（✅，附证据）**，**1–10 是需要真人在界面上点的（☐，每条都写了操作步骤）**。十条 ☐ 的要点：文件夹来源试跑一帧 · 节点卡 ▶ 只上色前缀且不改选中 · 产线停着也能试跑 · 产线运行中改参数即时生效 · 设置窗口训练后自动运行到此 · 换图/抓当前帧 · 编辑器四个图上入口转交设置窗口 · 关窗再开 · ROI 确定后四键恢复 · 拖分割条无重影。
- [ ] **U1-d 遗留（defer，详见 `docs/验收记录-U1d.md` §6，各带一段「为什么现在不做 / 现网影响」）**：m2「运行到此」不省下游节点的实例化；m5 退出时训练中 `wait()` 无超时无反馈；m7 节点卡 ▶ 忙态无灰化无 tooltip；`EditorWindow::runLocal` 自身忙态分支（`:634`）提示未 sticky；T2 defer 的 `tsp_thread_num` 与 `pCorrections` 回传；T4 的 `onRegionFinish` 写盘路径与 `roiEditRequested` 连线无用例；三处归零的锁定类死接口保留；「运行到此」后预览标题与画布选中不一致；实时路径下文件/文件夹来源的预览底图仍是相机帧（设计 §4.2 已知限制）。
- [ ] **跨切片候选清单**（U1-a/U1-b/U1-c 的 defer，本切片未主动处理，原样转给下一切片）：
  1. **U1-a 遗留 8 条**——`PropertyPanel` 订阅 `Theme::changed` 仍列第一优先（切主题时面板局部配色不跟；U1-d 新增的设置窗口沿用现状，影响面又大了一处）；其余 M8 版本号上屏、chip 创建样板抽公共构造、左栏「相机行」、`dotIcon` 静态缓存析构顺序、端到端时延彻底解法。
  2. **工具箱 m1**：`Template` 等 `bHiddenByDefault` 算子在搜索框里找不到。
  3. **画布**：小键盘 Delete 被 `modifiers()==NoModifier` 挡掉；锁定期仍可拖动节点写坐标；`NodeItem::shape()` 圆角命中区。
  4. **编辑器**：`m_bRebuildPending` 是单标志而非逐工位；`onSaveClicked` 无条件写盘。（U1-b 的 m7「ROI 编辑期未禁用应用/试跑/保存」随 U1-d Task 6 自然消解——编辑器不再进入 ROI 编辑。）
  5. **应用级 m11**：关运行画面时编辑器仍开着、进程不退（`WA_QuitOnClose` 取舍，**交产品定**）。
  6. **U1-c 四条**：`StepGate` 墙钟做超时基准（换 `QElapsedTimer`）；快捷键单帧态抢方向键；**终审 M-8 池块基数项（需专门压力实测——U1-d 又加了一个持帧方，账本见 `src/07适配层/README.md`，缺省方案已是 14/16）**；终审 M-9 热切换契约。
- [ ] **真机验证**（需用户先接回相机，网口 192.168.99.250 自 09-04 傍晚起 `MediaConnectState=Disconnected`）：① 删 `build/Debug` 下形状匹配模型缓存（`.shm` 与 `.gshm` 两种后缀都要清）；② S2-a 九步（`docs/验收记录-S2a.md` §5）；③ S2-b 清单（`docs/验收记录-S2b.md` §5）。
- [ ] S3 前整理提交（S2-a/S2-b 复审分诊 defer 项）：M12 插件 include 目录只暴露 `CameraAbi.h`；M6 次版本拒绝 / I5 126-193 提示补用例；`startAll` 也用 tryLock；`SolutionAssembler.cpp:380` 的 `m_mapFanout[]`；`LogThrottle` 在插件日志上无界；`CameraSupervisor::start()` 锁内赋 `m_pHost`；`m_fnState` 加锁；N 台同时掉线的重试节奏写进注释。
- [ ] S3 设计：brainstorming（通信层 §7.2、通信触发把报文转软触发、换型）。

## 4. 关键文件路径

- **验收记录**：`docs/验收记录-U1d.md`（本切片，含明早的人工验收清单）；`-U1a.md` / `-U1b.md` / `-U1c.md` / `-S2a.md` / `-S2b.md` / `-T1.md` / `-SM.md`。
- **设计与计划**：`docs/superpowers/specs/2026-09-08-quartz-u1d-local-run-node-setup-design.md`（§12 实施后记）、`docs/superpowers/plans/2026-09-08-quartz-u1d-local-run-node-setup.md`（执行后记）。
- **U1-d 新增代码**：
  - `src/07适配层/LocalFlowRunner.h/.cpp`（本地执行器：工作线程 + 拓扑键实例缓存 + 帧规则 + 源图回填）、`LocalRunHint.h/.cpp`（两个窗口共用的那句提示，`TestLocalRunHint` 钉住措辞分野）。
  - `src/09界面/节点设置/`：`ISetupView.h`（控制器看视图的窄接口，`workingImage()` 是"必须脱离相机池块"的契约）、`NodeSetupController.h/.cpp`（四条链：训练/区域会话/检视/ROI）、`PreviewStripSetupView.h/.cpp`（唯一实现）、`NodeSetupWindow.h/.cpp`（独立窗口）、`NodeSetupBar.h/.cpp`（顶栏）。
  - 改动：`src/01视觉内核/FlowEngine.h/.cpp`（`run` 加 `strStopAfter`）、`DisplayPack.h/.cpp`（`buildDisplayPack` 抽出）、`src/09界面/编辑器/*`（本地执行 + 转交）、`src/09界面/运行画面/TopBar.*`/`RunWindow.*`（「模板设置」）、`src/10应用/main.cpp`（三窗口五条接线）、`SolutionAssembler.cpp`（池块 `+2×N+2`）。
- **README**（U1-d 已更新）：`src/09界面/README.md`（新增「节点设置组件」表；`EditorWindow`/`RunWindow`/`TopBar`/`NodeItem`/`FlowCanvas`/`PreviewStrip`/`EditorToolBar` 各行追加 U1-d 变更；主题订阅者名单 +2）、`src/07适配层/README.md`（新增 `LocalFlowRunner`/`LocalRunHint` 两行；**「谁持帧、各持几份」账本按现行公式重算**：`(显式 poolBlocks 或 队列容量×2+4) + 2×消费工位数 + 2`，缺省方案 16 块池、最坏持有 14 块）。
- **截图**：`docs/images/u1d-editor-local-run.png`（编辑器试跑）、`u1d-setup-window.png`（设置窗口）、`u1d-setup-window-from-run.png` / `-from-editor.png`（两个入口）、`u1d-runwindow-node-setup-button.png`（顶栏「模板设置」）。
- `recipes/hik.json`（真机）、`recipes/soak_fake.json`、`recipes/default.json`（截图与冒烟用，**不许改**）、`recipes/t1_demo.json`、`recipes/grid_demo.json`（**不许改**）。
- 海康 SDK `E:/DevelopmentTools/HIKMV/MVS/Development`；x64 运行时 `C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64`。

## 5. 下次会话应该做什么 (关键!)

**给用户（明早验收）**：直接读 `docs/验收记录-U1d.md`——§1 是一眼看完的结果表，**§5 是复测清单**（A1–A10 已验、1–10 请你点一遍，每条都写了操作步骤与预期），§6 是我们知道但这次没做的事及各自的理由。跑起来只要 `build/Debug/quartz.exe`。

**给下一个会话**：

0. `git log --oneline -5` 与 `git status --short` 先看一眼——本仓库长期有两条线共用 `main`（U1 界面线 + SM 形状匹配线），**`git add` 一律列具体路径，提交一律 `git -c core.quotepath=false commit -m "..." -- <路径…>`，不要 `-A`/`.`/裸 commit**（U1-c 与本切片各撞过一次，教训见 `docs/验收记录-U1c.md` §7 与 `-U1d.md` §7）。
1. ~~先把 U1-d 的定向复审结论回填~~（06:40 已完成）（§3 第一条：修复波那一轮 + 对端 `275bf5e` 那一轮），然后删台账工作区 `.superpowers/sdd/2026-09-08-quartz-u1d-local-run-node-setup/`，U1-d 正式结项。
2. **等用户的明早验收反馈**：§5 那十条 ☐ 若有不通过项，按 TDD 逐条修（先写复现脚本/驱动程序再改代码），修完补进 `docs/验收记录-U1d.md` §5 与 §6。
3. 之后三选一，问用户：**(a)** 处理 §3 的跨切片候选清单（`PropertyPanel` 订阅 `Theme::changed` 与 U1-c 的池块压力实测这两条优先级最高）；**(b)** S2 真机验证（需先接回相机）；**(c)** 开 S3 设计（通信层）。
4. **推送**：`origin/main` 停在 `3df110d`，本地领先 **26 个提交**（U1-d 全部 + SM 的 C1/C2 两轮）。上一次推送是 09-08 21:14 用户明确授权的那一次；**本次未推送，等用户点头**。

## 6. 需要用户确认的决策

1. **「试跑一帧」/「试跑」两处文案**（U1-d 终审 m6，判定为产品用词取舍、不是缺陷）：编辑器顶栏那颗叫「**试跑一帧**」（U1-b 起就叫这个，含义是"用一帧数据跑一遍"），节点设置窗口顶栏那颗叫「**试跑**」。要不要统一成同一个词？（若统一，建议统一到「试跑一帧」——它把"一帧"这个关键事实写在按钮上；改动只是两处字符串加对应截图重截。）
2. **三处归零的锁定类死接口删不删**：`FlowCanvas::setSelectionLocked`、`EditorToolBar::setStationEnabled`、`RailBar::setSelectionLocked`/`selectionRefused`。U1-a/U1-d 之后都没有生产调用方、也没有用例引用，现在各自声明处注明「保留给将来的锁定场景」。留着=多四段没人走的代码；删掉=将来真要做"编辑期锁界面"时得重写。**当前裁定是保留**，交你定是否删。
3. **是否推送 main**：本地领先 `origin/main`（`3df110d`）26 个提交。
4. **相机何时接回**（真机验证的前提）。
5. **m11 `WA_QuitOnClose` 取舍**（沿用）：关掉运行画面时，编辑器/设置窗口应该跟着一起关（进程退出），还是作为独立窗口留着？现状是留着、进程不退——U1-d 之后窗口从两个变成三个，这个问题更明显了。
---

## T1 工具库补齐（另一会话，2026-09-04 22:29 → 2026-09-06 01:07）——已完成

> 与 S2-a/S2-b 在同一 `main` 上并行，零文件重叠（T1 只碰 `src/06检测工具/`、`src/tests/Test{Blob,Gray,FitLine,GeoCalc,BarCode,DataCode,Ocr,ParamSpecInvariants}.cpp`、三个共享 CMakeLists 各自的行、`recipes/t1_demo.json`、README、`docs/验收记录-T1.md`、计划/设计文档）。

### 做了什么
- 七个检测算子 DLL：斑点 `Blob`、浓淡检测 `Gray`、拟合直线 `FitLine`、几何运算 `GeoCalc`、一维码 `BarCode`、二维码 `DataCode`、OCR `Ocr`（经典 OCR，按字体扩展名分派 MLP/CNN；Deep OCR 留 S6）。来源：基恩士 VS 系列 B 站 152 条视频对标，见 `docs/superpowers/specs/2026-09-04-quartz-t1-tool-library-design.md` §1。
- 示例方案 `recipes/t1_demo.json`：七算子串在刹车盘回放图上，无头 `--frames 10` → `ok=10 pass=10`，七新节点 `notOk=0`（读码/OCR 节点按演示口径 `countMin=0`，Ruling 31）。
- 新增 `src/tests/TestParamSpecInvariants.cpp`：加载全部 12 个算子，断言每个参数 `varDefault∈[varMin,varMax]`、哨兵默认值边界等于哨兵、Enum 默认值在列表——防 Ruling 18 那类两级 `validate` 钳制错位复发。
- 全量用例 **180/180**（2425 断言）@ `9e1fbc0`，零警告。

### 提交
31 个 `(tools)` 提交：`84b1e88`（spec）… `9e1fbc0`（终审修复波）。完整清单与逐任务评审链见 `docs/验收记录-T1.md`。

### 裁定与延后项（唯一仓库内记录）
- `docs/验收记录-T1.md` §5：40 条控制方裁定（含 6 条自我纠错 14/15/18/23/26/36，原样保留）；§6 延后项 ①–⑭ + 7b 及终审 triage 结果；§8 HALCON C++ 绑定偏差表 9 项（对任何后续 HALCON 工作都有用：`SetXxxParam` 家族不接 Hlong、读 OCR 字体是构造函数、`FindBarCode` 返回 `HRegion`、`MinMaxGray` 是 void+三出参……）。

### 留给下一步（建议单独立项 `refactor(tools)`）
- 抽 `src/06检测工具/00公共/ToolHelpers.h`（header-only、无导出、不是 ABI）：`rotationOf`/`rectOverlay`/`centerOutsideImage`/`placeRoi`/`roiRegion`/`field`/`spec` 目前在 7 份 DLL 里逐字拷贝（终审剥注释比对零漂移——现在是抽取的最佳时机），并把 S1 五个算子收进来。
- 顺手清理 `src/06检测工具/03卡尺/CaliperTool.cpp:34-42` 的恒假四角包围盒分支（Ruling 7b）。
- `GeoCalc.value` 的显示名按 `measure` 动态（intersect 时是「交点个数」）；`maxOverlay` 截断与零长度线各补一条用例。
- UI 层纵深防御：`HalconView::drawOverlays` 对非有限坐标过滤（终审实测 `DispCircle(NaN)` 抛 #3510 会让该帧不上屏；T1 已在几何运算侧守住，UI 侧未动）。
- `PropertyDrawer` 的 `QDoubleSpinBox` 对哨兵默认值的显示钳制（同 Ruling 18 根因的 UI 表现）。

### 流程教训（写进后续任务的派发）
- 两条线共用 main 时，评审包**必须按提交 SHA + 路径限定**构建，不能用区间 diff（会卷入对方提交）；`git add` 只列具体路径。
- 「已核实」类裁定必须附证据行（头文件行号 / 命令输出）——本轮两次自我纠错都源于"声称已验证"却只看了 `head -8`。
- HALCON C++ 签名先读头文件再写：本批抓到 9 处绑定偏差。

---

## SM 形状匹配升级（另一会话，2026-09-07 19:06 → 2026-09-08 22:42）——已结项；用户 20:57「全做」的四件**已全部执行完毕**，只剩「推送」待控制端做

> 保存时间: 2026-09-08 22:42　触发原因: 12 任务 + 整链 opus 终审 + 终审修复波 + 定向复审 Approved + 收尾微轮 C1–C6 + **后续波 W1/W2/W3/W4 全部完成**，里程碑；台账工作区按流程删除，本节是唯一的仓库内摘要（细节在 `docs/验收记录-SM.md`）

- 设计 `docs/superpowers/specs/2026-09-07-quartz-sm-generic-shape-model-design.md`（终审修复波已勘误 §7.2 键名与 §4.3 maxClutter 显示条件）；计划 `docs/superpowers/plans/2026-09-07-quartz-sm-generic-shape-model.md`。验收记录 **`docs/验收记录-SM.md`**：§2 任务/提交表、§3 全部裁定（计划期 R1–R10、执行期 20 条 + 修复波 F-1/F-2）、§4 Task 1 钉住的 HALCON 行为、§5 评测结果（汇总表 + 跑间噪声 §5.3.1 + **§5.5 已采用的门槛，W4-1 按同源重推**）、**§6 人工验收 19 条已全部有判定**（W3 实测，依据在 §6.1、环境坑在 §6.2）、§7 遗留（终审 FIX-LATER 清单 + W3 暴露的 **D1–D3**）、§8 HALCON C++ 绑定偏差表。
- 提交（全部在 main，未推送）：T1 `20eb226`+`92a8e44`；T2 `f8351e5`+`b420042`+`1758ab0`；T3 `d4e6d88`+`821844d`+`b2fcbee`；T4 `479844f`+`6516fec`；T5 `59778a8`；T6 `1b1bc25`+`6e1cb2c`；T7 `02ef955`；T8 `25f3b8e`+`7a9fbf1`+`07d9909`；T9 `b121677`；T10 `0044837`；T11 `09cb8b5`+`a79ac86`；T12 `e68fe60`+`5735f81`+`a03cc4e`；终审修复波 `83b39a9`+`2b0eb43`+`95870bc`；docs `387c23b`（卷入了 U1-c 修复波 11 个文件，见事故 E2）/`705ca80`/本次。
- 收尾微轮代码提交 `ca8fd49`（`fix(app)`：评测 `seed_rand` 播种、经典引擎钳制与 polarity 校验、算子 catch 清 `.tmp` 与措辞订正、`maxClutter` tip、`TestEvalRunner` 补用例）+ 本次文档提交。
- 全量用例 **230/230 failed=0**（3331 断言）——**排除 `TestImageSource`**：另一会话正在改那个文件，其当前版本会挂死（`-sf=*TestImageSource*` 3 分钟无输出；他们 19:17:30 启动的 `quartz_tests` 进程 CPU 仅 0.03 s 卡住至今，还占着 `quartz_tool_imagesource.dll` 写句柄，导致 `cmake --build` 反复 `LNK1168`）。与 SM 无关：同一个可执行文件排除该文件后全过。
- `quartz.exe --eval evals/shapematch/halcon_sets.json` **播种后**连跑两次（137 s / 145 s），退出码都是 **2**：两条「通用不劣于经典」未过——printer_chip 通用检出率 44.44% vs 经典 51.11%（45 个正样本，净差 3 个 = 6.67 pp；真实差距，两引擎参数已对等）、metal-parts 通用位置 3σ **0.340** vs **0.063** px（配置只给通用 `maxDeformation=4`，参数不对等所致）。其余持平；crosses 两引擎都 100%。**可复现性**：两次跑的 `summary.md` / `summary.json` / 18 份 CSV **去掉墙钟耗时列后逐字节相同**（耗时列按定义不可能相同）。
- **收尾微轮（C1–C6）已修，见提交 `ca8fd49` 与 `docs/验收记录-SM.md` §3.5**：
  1. ✅ 评测 `set_system('seed_rand')` 播种（裁定 C-1）；§5.3.1 整节重写，跑间噪声归因由「HALCON 内核复算抖动」订正为「`AddNoiseWhite` 用未播种的 HALCON 随机源（drand48）」；§5 全部数字按播种后重跑替换；§5.3 标题与 §7.1 里被撤销的「2–7.6 倍」措辞已改；spec §4.3 的 `strTip` 已落到 `ShapeMatchParams.cpp`。
  2. ✅ **`EditorWindow.cpp` `beginInspect` 读完 `.model.json` 立刻 `close()`——已单独提交 `fae902e`**（控制端用 `git diff -U0` 只摘出这 7 行做成补丁 `git apply --cached` 后提交；另一会话在同一文件里未完成的「图像源浏览…」改动原样留在工作区，未被卷入）。
  3. ✅ 算子 `train()` catch 分支清理三份 `.tmp`；`tmpPathOf`/`commitTmpFile` 的「原子」措辞已订正；三份资产非事务提交显式列为已知限制（§7.1 保留）。
  4. ✅ 经典评测引擎补与通用侧 `validate` 对等的钳制（minScore/greediness/maxOverlap/numMatches）与 polarity 枚举校验；「HALCON 按分数降序返回」措辞已改。
  5. 终审 FIX-LATER（**去掉本波修掉的三条**，其余仍在 §7.1）：T3-3 显式 `.shm` 的 modelFile 永不收敛；clip_region 无 RAII 守卫；`license_cti.dat` 字样；`regionVertexCount` 注释；stem 规则第三份拷贝；EditorWindow.h 经 RegionEditSession.h 把 HalconCpp.h 带进 main.cpp；「完成」触发两次重训；paramDigest 无人读 + maskFile 缺一致性兜底；M8 四条小疵；出错 find 与真未命中不可区分（耗时记 0）；**三份资产非事务提交**；训练失败丢弃已完成用例；clutter 路径与无条件门槛分支无用例覆盖；门槛按用例下放。
- ~~**需要用户决定**：① `gates` 取值…④ 是否再开一波做 §7.1/§7.2 里的后续项~~ —— **用户 20:57 批「全做」，①④ 已按此执行**（裁定见 `docs/验收记录-SM.md` §3.6）：
  - **① `gates` 取值**：取 §5.5 两套提案里**较宽**的那套——逐用例 gates 用（b）表的推出值写进 `cases[].gates`，全局 gates 用（a）那套「各用例最宽」的值兜底；另加 `synthetic.seedRounds: 3`（合成样本 280 → 840）与 `metal-parts` 的 `compareToClassic: false`。**这批数值由控制端按「全做」的授权定值，不是用户逐条点过的，事后改只需动 `evals/shapematch/halcon_sets.json`，不涉及代码。**
  - **④ 后续项**：开了 W1（代码四项）+ W2（W2-0 收 W1 评审的 1I+4M、W2-1 定门槛、W2-2 重跑、W2-3 记录）两波，见下面「后续波」一节。
  - **② P2 人工验收 19 条**：由并行的 W3 会话跑完，结果已由 W4 并入 `docs/验收记录-SM.md` §6/§6.1，9 张截图已入库（`docs/images/sm-accept-01..09-*.png`）。**计数 ✅ 16 / ❌ 1 / 需真人 2**。
  - **③ 是否推送**：**仍未做**——这是「全做」四件里唯一还没执行的，由控制端在复审通过后按用户要求执行。
- **后续波 W1/W2（2026-09-08 21:0x–22:xx）——已完成**：
  - 代码提交 `c4c9641`（门槛下放逐用例 + `compareToClassic` + `seedRounds` + 出错 `find` 耗时剔除，CSV 22 列）、`aead740`（三份资产事务提交）、**`28543ef`**（W2-0：「不劣于经典」抽成 `EvalReport::compareToClassic` 纯函数 + 5 组边界用例；每轮 reseed 改用本用例 `seed`；算子注释与「无法删除 json」文案订正 + `Q_ASSERT`）；配置与文档提交见本次。
  - **全量用例 237 passed / 0 failed（3530 断言，1 skipped），不排除任何文件**（`TestImageSource` 已不再挂死）。
  - **3 轮种子重跑两次**：161.4 s / 157.2 s，**退出码都是 2**，两条未过**逐字相同**：`board: 检出率 46.56% 低于门槛 54.00%`（配置门槛第一次生效，红在「门槛按 1 轮定、跑的是 3 轮」的口径断层上——两条引擎检出率相同，经典基线一样红）、`printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`（真差距，净差 3 个样本，样本量翻 2.8 倍后既没扩大也没抹平）。**未调参凑绿、也未调门槛凑绿。** 可复现性：`summary.json` / `summary.md` / 抽比的 2 份 CSV 去掉墙钟耗时列后逐字节相同。
  - **`metal-parts` 那条 3σ 本波不再报**——不是差距消失（仍 0.182 vs 0.070），是按 Ruling W1-1 用 `compareToClassic: false` 退出比较（`maxDeformation` 经典 API 原理上没有）。
- **后续波 W3（人工验收，2026-09-08 21:20–21:50）——已完成，零提交**：用一次性驱动程序 `.w3accept/`（跑完整目录删除，根 `CMakeLists.txt` 的临时行已 `git checkout --` 回退并重新 configure 复核）起真编辑器，只走公开口子、不合成鼠标事件，把 §6 的 19 条跑了一遍：**✅ 16（1,2,3,4,5,6,7,8,9,11,12,12b,15,16,17,18）· ❌ 1（10）· 需真人 2（13,14）**，另加 T8-1 重入闸 ✅。产出 9 张截图 + **三条产品缺陷 D1/D2/D3**。`src/` 一个文件未改。
- **后续波 W4（收口，2026-09-08 22:40–22:50）——已完成，提交 `de39b8f`**（配置 + 记录 + README + HANDOFF + DEVLOG + 9 张截图，共 14 个文件；**未推送**）：
  - **W4-1 门槛同源重推**：裁定「**门槛必须由它要评判的那一次跑自己推出来**」（§3.7 Ruling W4-1）。公式沿用 §5.5 三条，只把误检率明确成「实测 + 0.01（上限 1）」、三个 max 键统一「向上取 3 位有效数字」（min 门槛向下取）。**用例参数一个字节没改**，只改 `gates`。逐键结果：`detectRateMin` 1 紧 2 松 6 不变、两个 3σ 键 9 紧 1 松、`falsePosRateMax` 9 条由零余量放宽到 0.01/0.122。`board` 的假红随之消失（**消掉的是口径断层，board 的实测一个数没动**）。
  - **W4-2 `printer_chip` 对比度诊断**（在 `.tmp_test/` 的独立配置里跑，主配置未改）：取通用引擎自己估的 `contrastLow=24 / contrastHigh=31 / minContrast=3` 跑三变体——对照 46.40%/44.00%（逐位复现主配置）、`pin_hyst` 37.60%/44.00%、**真正参数对等的 `pin_flat`（低阈=高阈=31）37.60%/33.60%，差距从 3 个样本扩到 5 个**。⇒ **不是自动对比度估计的锅，是真差距**，红线保留、退出码 2 保留、**那组值一个都没写进主配置**。（关键细节：`ClassicEngine::readParams` **不读 `contrastLow`**，所以 `pin_hyst` 不是对等比较。）
  - **W4-3 W3 结果入档**：19 条判定进 §6 表、逐条依据进新增的 §6.1、环境坑进 §6.2、9 张截图入库；**验收项的预期文案原样不改**（裁定 W4-3），D1–D3 记为 §7.1 的 FIX-LATER 并各带一句方案。
  - **最终重跑**（`cmake --build --preset debug --target quartz` 后）：**退出码 2**，`summary.md` 门槛行只剩一条 —— `printer_chip: 通用检出率 0.4400 低于经典 0.4640 超出 1 个样本的容差 0.0080`。18 行的数值列与 W2 两次跑**逐位相同**（第三次独立复现）。
- **仍需用户定的**：① **是否推送 main**（「全做」四件里唯一未执行的）；② `printer_chip` 那 3 个样本的差距**是接受还是继续深挖**——W4-2 已排除对比度估计这一种解释，下一步查 `optimization` / 金字塔层数 / 角度与尺度步长的自动值（§7.2 第 7 条）；③ `crosses` 生产上是否强制配 `timeoutMs`（P95 13.2–13.7 s，两条引擎都是）；④ **D1/D2/D3 三条产品缺陷立不立项**（不立的话 §6-2/§6-10/§6-14 的「文案含 X」三个半条判据永远不可执行）；⑤ `board` 那 46.56% 的绝对值要不要查（W4-1 之后**不再有红灯提醒**，已显式记在 §7.2 第 8 条）。
- **下次会话**：先看 `docs/验收记录-SM.md` §3.7（W4 三条裁定）、§5.5（同源重推的公式、逐键统计与**两条警示**）、§5.4 printer_chip（三变体诊断表）、§6/§6.1（人工验收结果与依据）、§7.1 的 D1–D3 与 §7.2 第 6/7/8 条。W2-0 与 W4 的复审由控制端派发。若再开修复波，按 §7.1/§7.2 逐条派单（评审包按路径限定；提交一律 `git commit -- <路径>`；同一文件里有对方未提交改动时用 `git diff -U0` 摘 hunk + `git apply --cached` 的办法只提交自己的部分）。
