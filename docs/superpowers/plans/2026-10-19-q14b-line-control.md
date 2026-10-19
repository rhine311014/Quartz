# Q14b 计划：产线控制控件

设计：`docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md`（R1–R10）。工作树照旧 `.claude/worktrees/q14-designer`（Q14a 本地提交之后接着做）。
用例名英文、含 `Q14b`（变异按 `-tc=*Q14*` 选）；纯判据放无部件的函数里（QCoreApplication 用例），界面走子进程。

## T1 种类表与纯判据

- `UiCatalog`：`UiCategory::System`（枚举追加，`uiCategories()` 排第一）；`runControl`、`lineState`（系统）、`takeOver`（交互）的规格与属性；
  按钮动作表追加 `goldenPatrol`（`BoundAction` 追加、键 / 名），按钮加 `station` 属性。
- `LineStateView`：`LineWidgetState` + `lineWidgetStateOf(...)`（由运行时此刻的事实算控件状态；没有运行时 → 全灰）。
- 用例：TestUiDoc（种类、属性、类目顺序、旧按钮照读）、TestLineWidgetState（新）。

## T2 三种系统控件（运行时 = 设计页预览）

- `src/09界面/运行画面/SystemWidgets.h/.cpp`：`RunControlWidget`（两颗圆按钮自画、排列、单次可藏）、`LineStateWidget`（字块、运行 / 停止两套 + 主题色）、
  `TakeOverWidget`（拨动开关 + 锁）；`configure` + `setLineView`；点了只发信号。
- `ButtonPanel::setActionState(可点, 字, 悬停)`。
- 设计页：`UiDesignCanvas` 预览三种走真控件。
- 用例：子进程里逐个构造、配属性、核画法（取像素：底色、开关开合）与信号。

## T3 运行画面接线

- `boundWidget` 三个分支；`refreshLineWidgets()`（`refreshLineState` 末尾、实例新建时）；动态按钮（启停、金标巡检）。
- 命令：执行控制 → `onToggleRun` / `requestSingleRun()`（从胶囊菜单抽出）；接管 → `requestTakeOver()`（抽出）/ `release(Manual)`；金标巡检 → `runGoldenPatrol` / `abortPatrol`；
  确认报警 → `require(AckAlarm)`（绑定按钮与报警面板）。`require` 之后用 QPointer 判控件还在。
- 用例：子进程场景 `system`（真 LineRuntime + 假产线）。

## T4 文档与收尾

- CONTEXT（执行控制、执行状态词条；接管开关并进「接管」词条）、`src/09界面/README.md`、取舍记录、ADR 0034（系统控件经产线运行时、与顶栏同一份规则、不加新能力）。
- 评审两份（正确性 / 规格与用例）→ 修 → 变异 → 闸门 → DEVLOG / HANDOFF → 本地提交（不推送）。

## 实际差异（做完回填）

- T1：纯判据的用例放进已有的 `TestLineStateView.cpp`（与 `lineViewOf` 同一个文件），没另开 TestLineWidgetState；多了 `lineWidgetStatePreview()`（设计页预览）与 `patrolButtonOf()`（巡检按钮）。
- T2：信号改成不带命令（`runClicked` / `singleClicked` / `toggleRequested`）；按钮的动态状态收 `ActionButtonState`（含 `bOverrideLabel`：「中止巡检」压过用户标题）。
- T3：控件与按钮的信号一律排队连接（代替「QPointer 守发信号的控件」）；`ButtonPanel::actionRequested` 带上巡检工位；`refreshLineState` 的事实收集抽成 `lineViewInput()`；
  `requestRelease` 多一道「已经交还了就不说已交还」。界面场景 `system` 放在 TestUiDesignerUi（假产线照 TestAsmUi 场景 linectl 的造法）。
- T2 的「核画法（取像素）」原先没做（评审 B-D8）；评审之后加了场景 `syswidgets`（控件本身：取像素核图标随命令、灰掉、按下压暗，访问器核背景 / 字体 / 对齐 / 句柄）。
  计划里写的 `setLineView` 实际叫 `setLineState`。
- 评审之后（取舍 §3）：生产中只巡安全的工位（`productionPatrolEntry`）、「连续」那颗带看到的命令、双击只算一次、看板被拒撤回（`cancelGoldenRequest`）、
  状态没变不重画、绑定按钮不抢焦点、小尺寸画法；精度体检场景补绑定巡检按钮的几条（TestAsmUi 场景 precision）。
- 变异之后（取舍 §1、T3-w）：执行控制与接管开关松开时的「可按 / 可拨」复核删了（死代码）；补用例 6 条（灰着按下后变可按两条、再点中止当场核、
  结论一回来悬停就有「上一次」、线停后才执行的巡检请求、卸载配方后字块写「未装配（已卸载）」）。
