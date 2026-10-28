# Q14c 计划：开放参数与结果控件

设计：`docs/superpowers/specs/2026-10-19-quartz-q14c-expose-widgets-design.md`（R1–R12）。工作树照旧 `.claude/worktrees/q14-designer`（Q14b 本地提交之后接着做）。
用例名英文、含 `Q14c`（变异按 `-tc=*Q14c*` 选）；纯判据放无部件的函数里（QCoreApplication 用例），界面走子进程。

## T1 纯判据与种类表

- `src/09界面/运行画面/ExposeBinding.h/.cpp`：`UiExposeEntry` / `uiExposeEntriesOf`、`exposeFitsKind`、`ExposeBinding` / `exposeBindingOf`、`exposeParamValue`、
  `exposeValueText`、`exposeComboItems`、`exposeLightOf`、`ExposeWidgetState` / `exposeParamStateOf`。
- `UiCatalog`：`UiPropType::Expose`（追加）、`exposeProp()`；`paramSpin` / `paramCheck` / `paramCombo`（交互）；`label` 加 `expose` / `decimals`，`indicator` 加 `expose`；
  `uiWidgetTitle` 认 `expose`。
- 用例：TestUiDoc（种类数 25、属性、缺省、收拾）、TestExposeBinding（新，假工具不加载插件）。

## T2 设计页

- `UiDesignContext::vecExposes`；`UiPropertyPanel::setCatalog` 多一个开放项表、`makeEditor` 加 Expose 分支（可编辑下拉，按 `exposeFitsKind` 过滤）、`writeBack` 照可编辑下拉。
- `UiDesignCanvas` 预览三种新种类（真控件 + 示意状态）；标签连了开放项的示意字。
- 组合根 `main.cpp`（`uiEditRequested`）与用例的 `designContext` 填开放项表。
- 用例：TestUiDesignerUi 场景 `expose` 的设计页那一半（下拉按种类过滤、预览）。

## T3 生产态控件与接线

- `src/09界面/运行画面/ExposeWidgets.h/.cpp`：`ParamSpinWidget` / `ParamCheckWidget` / `ParamComboWidget`（`configure` + `setExposeState` + 信号 `valueEdited`）；
  `LabelWidget::setExposeText`、`IndicatorPanel` 开放项模式。
- `RunWindow`：`boundWidget` 三个分支（排队连 `onExposeEdited`）、`feedBound` 喂开放结果、`refreshExposeWidgets()`（接在 `refreshLineState` 与摆完）、`onExposeEdited`。
- 用例：场景 `expose` 的生产态那一半（真 LineRuntime 测受控只读）。

## T4 文档与收尾

- CONTEXT（开放项控件一句并进「开放参数 / 结果」词条）、`src/09界面/README.md`、README 一段、取舍记录、ADR 0035（控件按名字连开放项、改参数走 setParam + 改参数能力）、译文。

## 实际差异

- T1–T3 在 Q14b 变异与闸门跑的时候写好（新文件不进构建、改动写成补丁脚本），Q14b 提交之后一次打上。
- 场景 `expose` 的审计行靠内存日志槽收：接收槽只能在日志没跑时挂，场景里先停日志、挂上、按原配置重起（照旧写临时根）。
- 被拒时的底栏用能力的显示名「修改参数」（设计原写「改参数」）。
- 调整框的外框不按里面数字框的最小尺寸约束（取舍 T3-d）：计划里没写，写控件时按「全屏窗口被撑出屏幕」那一类先防了。
- `ExposeBinding.cpp` 原来把翻译包进辅助函数，抽取脚本认不出（报 18 处），改成直接写 `QCoreApplication::translate`。
- 评审之后（取舍 T3-k … T3-x、§3）：调整框的提交逻辑重写（变灰回显、没动过不交、待回显的值不重交、运行画面防重入、打字停箭头计时、只重设真变了的字段）、
  没有值不可改、范围包进方案值、步长、组合框滚轮守卫、缓存清理收成一处 + 流程整段替换、`refreshParams` 里刷开放项控件、拆控件前挡信号、下拉不补全、
  设计页下拉不列从机工位、从机结果 / 没规格 / 灯连文字的原因；改判定限那句能力名统一「修改参数」。
