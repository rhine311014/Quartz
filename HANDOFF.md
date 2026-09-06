# HANDOFF - 会话遗留工作

> 保存时间: 2026-09-07 03:21:15
> 触发原因: U1-a 五任务全部完成，T5 收尾（验收记录/README/HANDOFF/DEVLOG）落地，里程碑保存

## 1. 当前任务主题
U1 界面重构（用户 09-06 提出：现代风格、深浅主题、先中文、参数入口、节点画布流程图）。设计 `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`；**U1-a 计划已全部完成**（`docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`，台账 `.superpowers/sdd/2026-09-06-quartz-u1a-theme-runwindow/progress.md`）：T1 主题引擎 ✅ `e876b0c`、T2 工具目录与检查项行 ✅ `6de399d`、T3 五个共享控件 ✅ `5cf490b`、T4 RunWindow 五区重组与主题接线 ✅ `18decf4` + 修复轮 1 `c8697ea`（首轮 opus 评审 Needs fixes → 13 项修复 → sonnet 复审 Approved）、T5 收尾 ✅ 本次；验收记录 `docs/验收记录-U1a.md`（结果一览、裁定表 Ruling 1–7、评审链、14 条人工验收清单（8 ✅/6 ☐）、遗留、环境备注）。**本切片尚无整链 opus 终审**（不同于 S2-b 只逐任务评审到 T4 为止），是否补一轮待控制端决定，见 HANDOFF §6。用例 191 跑 + 1 skip、2555 断言全过，零警告；无头 `--frames 20 --fps 20` 仍 `pass=20 result=ok`。下一步 U1-b 编辑器计划待写（`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`，**Global Constraints 必须含"恢复 S1-b 的 ROI 编辑与训练链"**——U1-a Task 4 已把它们从运行画面整体移除，迁往 U1-b）。S2 真机验证仍待相机接回；S3 通信顺延。

## 2. 已完成的关键步骤
- [x] S0-a … S1-b 见各 `docs/验收记录-*.md`
- [x] S2 设计 `docs/superpowers/specs/2026-09-04-quartz-s2-real-camera-design.md`（D-S2-1..4）
- [x] S2-a 相机链路：八任务 + opus 终审修复波 `5f48a40` + `af93c27`；`docs/验收记录-S2a.md`
- [x] S2-b 监视与长跑：六任务 + opus 终审修复波 `54d8a55`/`b85fe54` + 轮 2 `4f30873`；`docs/验收记录-S2b.md`；两份计划末尾均有执行后记
- [x] **U1-a 现代化界面重构（主题引擎 + RunWindow 五区重组）五任务全部完成**：T1 主题引擎（`ThemeTokens`/`Theme`，令牌驱动 QSS + QSettings 持久化）`e876b0c`；T2 工具目录与检查项行（`ToolCatalog`/`CheckItemRows`，纯数据/纯函数）`6de399d`；T3 五个共享控件（`PropertyPanel`/`VerdictBlock`/`CheckItemTable`/`TopBar`/`StatusFooter`）`5cf490b`；T4 `MainWindow`→`RunWindow` 改名 + 五区固定布局重组 + 去悬浮抽屉 + 主题接线，`18decf4`，opus 评审 Needs fixes（I1 HALCON 窗口按逻辑像素开窗 150% DPI 只覆盖 2/3 等 4 Important + 9 Minor）→ 修复轮 1 `c8697ea`（13 项全修，M8 版本号上屏 defer）→ sonnet 复审 Approved；T5 收尾（本次）：验收记录 `docs/验收记录-U1a.md`、`src/09界面/README.md` 补 `ToolCatalog.h/.cpp` 遗漏说明、DPI 感知 NG 帧截图 `docs/images/u1a-run-ng-dark.png`；用例 180+1→191+1（净增 11 用例 130 断言，全部纯数据/纯函数用例，界面控件类按 S1-b 裁定 4 沿用无自动化用例）
- [x] 用例 191 跑 + 1 skip（含另一会话工具算子工作流的用例），零警告；`recipes/default.json --frames 20 --fps 20` pass=20；`recipes/soak_fake.json --soak 5` 六条判据全过

## 3. 未完成的工作 (重要!)
- [ ] **真机验证**（需用户先接回相机，网口 192.168.99.250 自 09-04 傍晚起 `MediaConnectState=Disconnected`）：
  1. 删 `build/Debug` 下形状匹配 `.shm` 缓存；
  2. S2-a 九步（`docs/验收记录-S2a.md` §5）：`build/Debug/quartz_tests.exe -tc="真机*" --no-skip` 两遍、`quartz.exe --headless --solution recipes/hik.json --frames 30`、`nHostTimeStamp` 单位复核；
  3. S2-b 清单（`docs/验收记录-S2b.md` §5）：界面开着拔网线 → 工位红「!」+ 统计面板「离线（重连中，第 N 次）」→ 插回自动恢复；软触发超时与看门狗提示；`quartz.exe --headless --solution recipes/hik.json --soak 60` 六条判据（360 条 soak 行）。
- [ ] S3 前整理提交（S2-a/S2-b 复审分诊 defer 项）：M12 插件 include 目录只暴露 `CameraAbi.h`；M6 次版本拒绝 / I5 126-193 提示补用例；`startAll` 也用 tryLock；`SolutionAssembler.cpp:380` 的 `m_mapFanout[]`；`LogThrottle` 在插件日志上无界（加 `noteOk`/上限）；`CameraSupervisor::start()` 锁内赋 `m_pHost`；`m_fnState` 加锁；N 台同时掉线的重试节奏写进注释
- [ ] S3 设计：brainstorming（通信层 §7.2、通信触发把报文转软触发、换型）
- [ ] **U1-b 流程编辑器计划待写并执行**：`docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`（尚未创建，先 brainstorming/写设计 §6/§7 对应部分再 writing-plans）。**Global Constraints 硬性要求**：必须恢复 S1-b 落地、U1-a Task 4 从运行画面移除的 ROI 在图编辑与训练链（`HalconView` 的 `beginRoiEdit/endRoiEdit/roiEdited/roiEditCancelled` 接口已原样保留，`RunWindow` 当前不再订阅，U1-b 需要重新接上或在编辑器里重新实现）。
- [ ] U1-a 遗留的 6 条人工验收项待用户交互确认（`docs/验收记录-U1a.md` §4 标 ☐ 的条目，各附操作步骤）：缺值黄底、参数页签只读的交互确认、深浅切换即时生效、重启记住（注册表键已订正为 `HKCU\Software\Quartz\Quartz\ui`\`theme`）、冻结、启停
- [x] 另一会话的 T1 工具库补齐**已完成**（见文末「T1 工具库补齐」节）；main 上两条线交错提交，评审包按 SHA 构建、提交只 add 具体路径的纪律保住了零文件重叠
- [x] 2026-09-06 08:25 用户授权推送：main 已推到 origin（c3cb852..9d25a98）；之后的推送仍需用户明确要求

## 4. 关键文件路径
- `docs/验收记录-S2a.md` / `docs/验收记录-S2b.md` / `docs/验收记录-U1a.md`: 各切片裁定、评审链、终审（S2-a/S2-b 有，U1-a 暂无）、人工验收清单、遗留
- `docs/superpowers/specs/2026-09-06-quartz-u1-modern-ui-design.md`：U1 界面重构设计（§4/§5/§8/§6.4/§9 归 U1-a，§6/§7 对应部分归 U1-b）
- `docs/superpowers/plans/2026-09-06-quartz-u1a-theme-runwindow.md`：U1-a 计划（已执行完毕，末尾待补执行后记）；U1-b 计划待写
- `src/09界面/`：`主题/`（`ThemeTokens.h`、`Theme.h/.cpp`、`ToolCatalog.h/.cpp`）、`运行画面/`（`RunWindow`/`TopBar`/`RailBar`/`HalconView`/`ViewGeometry`/`VerdictBlock`/`CheckItemTable`/`CheckItemRows`/`StatusFooter`/`StatsPanel`/`PropertyPanel`/`PropertyModel`）
- `src/03相机/`: CameraAbi.h、CameraPluginHost、CameraSpec、PluginCamera、AcquisitionWorker、CameraSupervisor、插件/假相机、插件/海康
- `src/07适配层/AlarmBridge.*`、`src/09界面/运行画面/StatsPanel.*`、`src/10应用/SoakVerdict.*`、`HeadlessRunner.cpp`（`--soak`）
- `recipes/hik.json`（真机）、`recipes/soak_fake.json`（假相机连跑）、`recipes/default.json`（假相机刹车盘示例，U1-a 截图与冒烟均用它，**不许改**）
- 海康 SDK `E:/DevelopmentTools/HIKMV/MVS/Development`；x64 运行时 `C:/Program Files (x86)/Common Files/MVS/Runtime/Win64_x64`

## 5. 下次会话应该做什么 (关键!)
1. **U1-b 流程编辑器**：先 brainstorming/设计（U1 设计 §6/§7 对应部分），Global Constraints 写入"恢复 ROI 编辑与训练链"，再 writing-plans 产出 `docs/superpowers/plans/2026-09-06-quartz-u1b-editor.md`，然后 subagent-driven-development 执行；
2. 视需要决定是否为 U1-a 补一轮整链 opus 终审（当前只有逐任务评审，`docs/验收记录-U1a.md` 开篇已说明这一现状）；
3. 相机接回后跑 S2 真机验证（§3 第一条）；之后再做「S3 前整理提交」与 S3 设计。

## 6. 需要用户确认的决策
- 相机何时接回（真机验证的前提）。
- U1-a 是否需要再补一轮整链 opus 终审（S2-a/S2-b 都做了，U1-a 目前只有逐任务评审 + T4 一次 opus 评审）。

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
