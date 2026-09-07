# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-07 10:05:53
> 触发原因: U1-b T1–T7 全部完成，整链 opus 终审待做（里程碑）

## 1. 当前任务主题
U1 界面重构（用户 09-06 提出：现代风格、深浅主题、先中文、参数入口、节点画布流程图）。设计 `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`。
- **U1-a 主题与运行画面：已结项。** 五任务（T1 `e876b0c`、T2 `6de399d`、T3 `5cf490b`、T4 `18decf4`+`c8697ea`、T5 `1ad3a04`）+ 整链 opus 终审 → 唯一一波修复 `6dd7f14`/`273039c` → 复审轮 1 仅 D10 阻塞 → 轮 2 `98cbeba` → 复审 Approved（零 C/I，两处测试注释笔误已在本次 HANDOFF 提交里顺手改掉）。验收记录 `docs/验收记录-U1a.md`（§4 终审节含两轮复审结论与分诊表；§5 人工验收 14 条 8 ✅/6 ☐；§6 遗留）。台账工作区已按流程删除。
- **U1-b 流程编辑器：七个任务全部完成，整链终审待做。** 计划 `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`（提交 `fd8907c` + 预检订正 `8c0693d`，7 任务；Global Constraints 已含 U1-a 终审五条硬性交接：参数编辑入口 / ROI 在图编辑 / 训练链 / 只读参数页签刷新 / 关窗自动存；文末已补执行后记）。台账 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/progress.md`（Ruling 1–18 全部裁定完毕）。进度：T1 `Solution::replaceFlow` ✅ `fa398fd`（sonnet Approved）；T2 `FlowCanvasModel`+`colorOnAccent` ✅ `b1a85cb`（Approved）；T3 画布场景层 ✅ `492cab6`+`5116e6f`（首轮 opus 1C/4I/11M → 修复 → 复审 Approved，新 Minor 5 条）；T4 工具箱/顶栏/预览条 ✅ `735e47a`（Approved）；T5 `EditorWindow` 组装 ✅ `74b78fd`+`38bb622`（首轮 opus 0C/5I/5M）→ 修复轮 1 `cb1d9b6`（当前 HEAD，I1–I5+M1–M4 全落地，M5 记录不改）→ **复审与 T7 并行执行，结论尚未落盘**（Ruling 18：若判定需要轮 2，本次 T7 截图需按控制端指示重截）；T6 组合根接线 ✅ `91a8329`（Approved；跟进项 I1→终审修复波固定项 F1，I2→**T7 已用一次性驱动程序补上运行时验证，`paramCommitted → refreshParams` 证实生效**）；T7 收尾 ✅ 本次提交（验收记录 `docs/验收记录-U1b.md`、深浅两张截图、README/HANDOFF/DEVLOG/计划后记）。**下一步是整链 opus 终审**，见 §3/§5。
- 用例 **201 跑 + 1 skip、2633 断言**，零警告；无头 `--frames 20 --fps 20` 仍 `pass=20`。S2 真机验证仍待相机接回；S3 通信顺延。

## 2. 已完成的关键步骤
- [x] S0-a … S1-b 见各 `docs/验收记录-*.md`
- [x] S2 设计 `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（D-S2-1..4）
- [x] S2-a 相机链路：八任务 + opus 终审修复波 `5f48a40` + `af93c27`；`docs/验收记录-S2a.md`
- [x] S2-b 监视与长跑：六任务 + opus 终审修复波 `54d8a55`/`b85fe54` + 轮 2 `4f30873`；`docs/验收记录-S2b.md`
- [x] U1-a 主题与运行画面：五任务 + 终审修复波两轮（`6dd7f14`、`273039c`、`98cbeba`）；`docs/验收记录-U1a.md`；计划末尾有执行后记
- [x] U1-b 计划 `fd8907c`/`8c0693d`；T1 `fa398fd`；T2 `b1a85cb`；T3 `492cab6`+`5116e6f`；T4 `735e47a`；T5 `74b78fd`+`38bb622`+修复轮 1 `cb1d9b6`；T6 `91a8329`；T7 本次提交（验收记录 + 截图 + README/HANDOFF/DEVLOG + 计划执行后记）
- [x] 另一会话的 T1 工具库补齐已完成（见文末「T1 工具库补齐」节）
- [x] 2026-09-06 08:25 用户授权推送：main 已推到 origin（c3cb852..9d25a98）；之后的推送仍需用户明确要求（当前本地领先 origin/main **27 个提交**，本次 T7 提交后 28 个，均为 U1-a/U1-b 相关，未推）

## 3. 未完成的工作 (重要!)
- [ ] **U1-b 整链 opus 终审 → 一波修复 → 定向复审 → 结项**：先确认 T5 修复轮 1 的复审（与 T7 并行派发，见 Ruling 18）结论是否已落盘——查 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/progress.md` 最后一行或 `git log`。若复审 Approved：直接对 `8c0693d..cb1d9b6` 做独立整链终审；若复审 Needs fixes：先 resume 原 T5 代理串行修一轮，等提交后终审范围相应右移。终审需覆盖：本文档下一条「终审分诊清单」列出的各任务 Minor 项、终审修复波固定项 F1、`docs/验收记录-U1b.md` §6 记录的 T7 新发现（`PropertyPanel`/`StatsPanel` 浅色主题交替行背景发黑）。终审产出唯一一波修复 → 定向复审 → 回填 `docs/验收记录-U1b.md` §4 → 删台账工作区 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/` → 刷新本文档。
- [ ] U1-b 终审分诊清单（各任务评审留下的小项，供整链终审时逐一分诊 fix now / defer / drop）：T1 `Solution.cpp:120/126` 行尾注释无日期标签、DEVLOG 标题超 15 字、空工位名/未设回调无用例、CMake 插入为「注释+一行」两行；T2 `FlowCanvasModel.cpp` 四处注释缺标签、`connect` 不校验端点存在、`renameNode` 不 trim、`addNode` 空名无守卫、线程约定未注明；T3 `NodeItem::shape()` 圆角命中区（M10，评审明确留终审）、小键盘 Delete 被挡、中键抬起清掉空格平移光标、锁定期仍可拖节点写坐标、多选删除后不补发 `nodeSelected("")`、缺 `#include <QFocusEvent>`、锁定期程序化选中重复 `rejected`；T4 `ToolBox` 局部变量 `dpr` 无前缀、不订阅 `Theme::changed` 的理由未写注释、`setHiddenTypesShown` 全量重建、`PreviewStrip.cpp` IWYU；T5 M5 无条件保存生成 `default.json`（产品行为，记录不改）；T6 `onFlowChanged` 不清 `RailBar` 当前节点名、`m_mapCounter` 不清零（产品取舍）。**终审修复波固定项 F1**：`DisplayThrottle::dropStation(strStation)` + `main.cpp` 的 `setFlowChanged` lambda 先 drop 再 `onFlowChanged`（T6 评审 I1：应用拓扑时排队旧记录把已删节点鬼影回左栏）。**T7 新发现**：`src/09界面/运行画面/PropertyPanel.cpp:120`/`StatsPanel.cpp:23` 的 `setAlternatingRowColors(true)` 在浅色主题下交替行背景发黑（`Theme.cpp` 的 `buildStyleSheet()` 未给 `::item:alternate` 补样式），标签几乎不可读，深色主题不受影响；证据即两张入库截图裁剪比对，见 `docs/验收记录-U1b.md` §6。
- [ ] U1-a 遗留（`docs/验收记录-U1a.md` §6，U1-b 处理情况见 `docs/验收记录-U1b.md` §6）：⑧（`PropertyPanel::station()`/`node()` 两个 getter）**已解决**——`EditorWindow.cpp` 现有 5 处消费；M8 版本号上屏、⑦ chip 样板抽取、m11 `PropertyPanel` 不订阅 `Theme::changed`、I5 左栏相机行——**仍未做**，U1-b 全部七个任务均未触及对应文件，继续 defer；冻结未覆盖左栏节点行、`dotIcon` 静态缓存析构顺序、**端到端时延彻底解法**（`FrameBuilder` 另存同源 `nowUs()` 采集时刻；现在插件相机纪元不一致时判定块耗时归零而非真实值）——同样继续 defer。
- [ ] U1-a 6 条人工验收项待用户交互确认（`docs/验收记录-U1a.md` §5 标 ☐）：缺值黄底、参数页签只读、深浅切换即时、重启记住（注册表键 `HKCU\Software\Quartz\Quartz\ui` 值 `theme`）、冻结（新语义：本帧三件随图像冻住，累计计数照走）、启停。U1-b 自己的人工验收清单（`docs/验收记录-U1b.md` §5）：拖节点/连线的手势本身、深浅切换的「重启记住」、ROI 与训练链里「训练」按钮的运行时验证，均待用户交互确认；`成环拒绝`/`改参数立即生效`/`应用拓扑后左栏刷新` 三条已有强证据判 ✅。
- [ ] **真机验证**（需用户先接回相机，网口 192.168.99.250 自 09-04 傍晚起 `MediaConnectState=Disconnected`）：
  1. 删 `build/Debug` 下形状匹配 `.shm` 缓存；
  2. S2-a 九步（`docs/验收记录-S2a.md` §5）：`build/Debug/quartz_tests.exe -tc="真机*" --no-skip` 两遍、`quartz.exe --headless --solution recipes/hik.json --frames 30`、`nHostTimeStamp` 单位复核；
  3. S2-b 清单（`docs/验收记录-S2b.md` §5）：界面开着拔网线 → 工位红「!」+ 统计面板「离线（重连中，第 N 次）」→ 插回自动恢复；软触发超时与看门狗提示；`quartz.exe --headless --solution recipes/hik.json --soak 60` 六条判据（360 条 soak 行）。
- [ ] S3 前整理提交（S2-a/S2-b 复审分诊 defer 项）：M12 插件 include 目录只暴露 `CameraAbi.h`；M6 次版本拒绝 / I5 126-193 提示补用例；`startAll` 也用 tryLock；`SolutionAssembler.cpp:380` 的 `m_mapFanout[]`；`LogThrottle` 在插件日志上无界（加 `noteOk`/上限）；`CameraSupervisor::start()` 锁内赋 `m_pHost`；`m_fnState` 加锁；N 台同时掉线的重试节奏写进注释
- [ ] S3 设计：brainstorming（通信层 §7.2、通信触发把报文转软触发、换型）

## 4. 关键文件路径
- `docs/验收记录-S2a.md` / `docs/验收记录-S2b.md` / `docs/验收记录-U1a.md` / `docs/验收记录-U1b.md`：各切片裁定、评审链、终审（U1-b 待回填）、人工验收清单、遗留
- `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`：U1 设计；`docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`（已执行完，有后记）、`2026-09-06-quartz-u1b-editor.md`（七任务已执行完，文末已补执行后记，待整链终审补最后一行）
- `.superpowers/sdd/2026-09-06-quartz-u1b-editor/`：U1-b 台账 `progress.md`（Ruling 1–18）、简报 `task-N-brief.md`、报告 `task-N-report.md`/`task-N-fix1-report.md`、评审包 `review-*.diff`（git-ignored）——整链终审结项后按流程删除
- `src/09界面/主题/`（`ThemeTokens.h` 含 `colorOnAccent`、`Theme.*`、`ToolCatalog.*`、`DotIcon.h`）、`src/09界面/运行画面/`（`RunWindow`/`TopBar`/`RailBar`（图标圆点 `dotIcon`）/`HalconView`/`VerdictBlock`/`CheckItemTable`/`CheckItemRows`/`StatusFooter`/`StatsPanel`/`PropertyPanel`/`PropertyModel`/`TriggerModeText.h`）、`src/09界面/编辑器/`（`FlowCanvasModel.*`/`NodeItem.*`/`WireItem.*`/`FlowCanvas.*`/`ToolBox.*`/`EditorToolBar.*`/`PreviewStrip.*`/`EditorWindow.*`，文件表见 `src/09界面/README.md`）
- `src/01视觉内核/Solution.h`（`replaceFlow`/`FlowChangedFn`）、`src/07适配层/RecordView.h`（`nLatencyUs`）、`SignalBridge.cpp`（纪元闸）
- `src/10应用/main.cpp`（`assembleAndStart()` 组合根，`EditorWindow` 单例注入点）
- `src/03相机/`：CameraAbi.h、CameraPluginHost、CameraSpec、PluginCamera、AcquisitionWorker、CameraSupervisor、插件/假相机、插件/海康
- `recipes/hik.json`（真机）、`recipes/soak_fake.json`（假相机连跑）、`recipes/default.json`（截图与冒烟用，**不许改**）、`recipes/t1_demo.json`（七算子演示，U1-b T7 截图用它的副本）
- 海康 SDK `E:/DevelopmentTools/HIKMV/MVS/Development`；x64 运行时 `C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64`

## 5. 下次会话应该做什么 (关键!)
1. `git log --oneline -5` 确认 HEAD（应为本次 T7 提交或其后）；查 `.superpowers/sdd/2026-09-06-quartz-u1b-editor/progress.md` 最后一行，确认 T5 修复轮 1 复审（Ruling 18 提到的与 T7 并行那个）是否已经落盘结论。
2. 若 T5 复审已 Approved：直接派发整链 opus 终审（BASE `8c0693d`，HEAD 到 T5 复审收口那个提交），简报里列上 §3「终审分诊清单」的全部条目 + F1 固定项 + T7 新发现的浅色主题问题。若 T5 复审是 Needs fixes：先 resume 原 T5 代理串行修复，提交后再派终审。
3. 终审完成 → 一波修复（代码 + 用例 + 必要的截图重截，若界面代码有改动）→ 定向复审 → 回填 `docs/验收记录-U1b.md` §4 与本计划文档执行后记最后一行 → 删台账工作区 → 刷新本文档为「U1-b 已结项」。
4. 相机接回后跑 S2 真机验证（§3）；之后「S3 前整理提交」与 S3 设计。

## 6. 需要用户确认的决策
- 相机何时接回（真机验证的前提）。
- 是否推送 main 到 origin（上次授权推送止于 `9d25a98`；U1-a 全部 + U1-b 全部含本次 T7 提交，本地领先 origin/main 28 个提交未推）。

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
