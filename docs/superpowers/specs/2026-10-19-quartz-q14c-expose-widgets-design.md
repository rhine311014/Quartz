# Q14c 开放参数与结果控件：数字调整框、复选框、组合框，标签与正常 / 异常连开放项（设计，2026-10-19）

> Q14「操作员界面设计器」第三段。Q13c 让节点上的参数 / 输出可以标「开放」（名字全方案唯一、类型、位号），PLC 控制块按它读写结果区与迭代参数；
> 本段让操作员画面上的控件**连到开放项**：改开放参数（数字调整框 / 复选框 / 组合框），看开放结果与参数此刻的值（标签、正常 / 异常）。
> 摸底：台账 `survey-q14c-api.md`（种类表、属性面板、绑定控件、开放项读写、用例夹具）、`survey-merlic-q14b-widgets.md`（手册控件属性）、`survey-q14b-api.md` §3。
> 取舍 `docs/superpowers/specs/2026-10-19-quartz-q14c-rulings.md`，计划 `docs/superpowers/plans/2026-10-19-q14c-expose-widgets.md`，ADR 0035。

## 0. MERLIC 真实做法 vs 现状 vs 本段

| 方面 | MERLIC | Quartz 现状 | Q14c |
|---|---|---|---|
| 连接 | 每个控件两个下拉：已连接的工具、已连接的参数（工具的输入参数 / 结果） | 数值 / 灯连「工位 + 检查项」；开放项只在调机态「配方参数和结果」页与 PLC 用 | 控件属性「开放项」：可编辑下拉列本方案的开放项（「名字 — 工位 · 种类 类型」），按控件能用的种类 / 类型过滤；存**名字** |
| 数字调整框 | 200 × 50 / 80 × 40；小数位数 4（0–8）；背景、字号、字色 | 无 | `paramSpin`：开放参数（INT / DINT / REAL，规格是 Int / Double 的）；范围取参数规格；回车 / 失焦 / 点完箭头停一下写 |
| 复选框 | 180 × 40 / 32 × 32；文本；参数 0 / 1 | 无 | `paramCheck`：开放参数 BOOL；文字空 = 开放项名 |
| 组合框 | 180 × 50 / 80 × 40；值清单（自定义优先于参数枚举）；只读 | 无 | `paramCombo`：开放参数（BOOL 以外）；值清单 = 自定义（`值=显示;…`）优先、否则参数的选项表；「只读」 |
| 标签 | 连了参数 / 结果就显示值（文本被替换）；小数位数 | 静态文字 | `label` 加「开放项」「小数位数」：连了就显示此刻的值 |
| 正常 / 异常 | 连接参数 ≠ 0 为良 | 连工位 / 检查项 | `indicator` 加「开放项」：连了就按它（真 / 数 ≠ 0 绿、假 / 0 红、本轮没有有效值灰），盖过工位 / 结果键 |

## 1. 裁定（R1–R12）

- **R1 连接存开放项名字**（全方案唯一、不分大小写）：节点 / 工位改名名字不变；开放项改名或删掉后连接断——控件显示「—」、灰、悬停「找不到开放项「X」」。
  属性面板的下拉按控件过滤：调整框 = 开放参数、类型 INT / DINT / REAL 且参数规格是 Int / Double（选项型参数用组合框）；复选框 = 开放参数 BOOL；组合框 = 开放参数、BOOL 以外；
  标签 = 全部；正常 / 异常 = BOOL / INT / DINT / REAL（参数或结果）。下拉可手填（开放项还没建时先填名字）。
- **R2 改参数走 `Solution::setParam`**（锁定拒、钳位与改正、审计「参数 工位/节点.键」、热更新「下一件起生效」），之后 `emit paramCommitted`（编辑器、节点设置窗同步）；
  有改正（钳位、奇数）底栏说一句、控件回显改正后的值（照 LimitSheet：写完读回）。
- **R3 能力沿用「修改参数」（EditParams）**：开放参数也是参数——操作员点了弹登录框提权（同运行画面改判定限）。不另加能力：角色表是固定的，另加一个与 EditParams 同表的能力等于没加；
  以后角色表可配时再拆成「改开放参数」。不要方案解锁口令（改判定限也不要；口令管的是进节点设置改结构）。
- **R4 只读的几种**（灰、悬停说原因、值照样显示）：受控（PLC / IO / 主机）没接管（`LineRuntime::uiMayControl` 为假；同 MERLIC 写入权限，悬停用产线运行时给的原因「产线由 X 控制：接管后才能在本机操作」）、
  从机工位的参数（改了不下发）、锁定的参数、找不到开放项 / 节点 / 规格、此刻没有值（节点没写过、规格也没给缺省）、组合框勾了「只读」或没有值清单。
- **R5 什么时候写**：调整框回车 / 失焦立刻写，点箭头 / 键盘上下停 400 ms 再写（按住箭头不逐步写审计）；复选框点了、组合框选了立刻写。
  写前再核一次（找得到、没锁、不是从机、可控）；与方案里此刻的值相同不写（不记空审计）；被拒回显方案里的值、底栏说原因。
- **R6 显示什么**：参数 = 方案里此刻的值（节点没写过取参数规格的缺省）；结果 = 该工位最近一件的 `vecExposed` 里同名的那项
  （无效 / 节点没跑成 / 空 → 「—」+ 悬停写 `exposedValueNote`，口径同配方参数和结果页）；REAL 按「小数位数」，BOOL 显示「是 / 否」，带参数的单位后缀。
- **R7 刷新**：结果随 `feedBound`（每条记录、只喂连了该工位结果的）；参数与只读原因在 `refreshExposeWidgets()` 里重算——`refreshParams`（本控件写完、
  节点设置窗 / 编辑器 / 改判定限改了参数）、`refreshLineState`（产线状态变了、当前工位过了单帧闸的记录、1 秒心跳）、摆完、回生产态、流程整段替换。
  状态没变不重设（同 Q14b T3-j）；**调整框里的字不是上次放进去的（用户正在改）时不覆盖**，状态变了也只重设真变了的范围 / 小数 / 单位（打的字不被冲掉）；变灰时一律回显。
  PLC 迭代参数（会话覆盖）不显示——控件显示方案值（会话覆盖不在方案里，停线就清；悬停不另说）。
- **R8 新属性类型 `UiPropType::Expose`**（追加在枚举末尾；收拾同 Text：必须是字符串、原样）；设计页上下文 `UiDesignContext` 加 `vecExposes`（组合根用纯函数 `uiExposeEntriesOf(sol, registry)` 给：名字、种类、类型、工位、节点、参数规格是不是数字 `bNumberSpec`；从机工位的不列）。
- **R9 设计页预览**：真控件、示意值（调整框 0、复选框关、组合框「〈开放项名〉」或第一项、连了的标签显示「〈开放项名〉」、灯灰）；不收鼠标。
- **R10 控件只管画与发信号**：三个参数控件收 `ExposeWidgetState`（值、范围、小数、单位、选项、可改、悬停），发 `valueEdited(名字, 值)`；运行画面排队接收、按纯函数算状态交进去（同 Q14b 的分工）。
- **R11 一个开放项可以连多个控件**：都显示同一个值，改一个其余跟着刷。
- **R12 本段不做**：字符串参数的文本框（STRING 开放参数用组合框自定义清单）；结果的历史曲线 / 表格（Q14e）；改参数的撤销（审计里有前后值）；
  按钮执行权限按用户群组分、视图访问权限（Q14d）。

## 2. 种类表（`UiCatalog`）

| 种类键 | 类目 | 显示名 | 缺省 / 最小 | 属性 |
|---|---|---|---|---|
| `paramSpin` | 交互 | 数字调整框 | 200 × 50 / 80 × 40 | `expose`（绑定）；`decimals` 0–8（4，只对 REAL）；`fontPt` 6–72（14）；`color`、`background`（空 = 主题） |
| `paramCheck` | 交互 | 复选框 | 180 × 40 / 32 × 32 | `expose`；`text`（空 = 开放项名）；`fontPt`（12）；`color` |
| `paramCombo` | 交互 | 组合框 | 180 × 50 / 80 × 40 | `expose`；`items`（自定义值清单，空 = 参数的选项表）；`readOnly`（否）；`fontPt`（12） |
| `label`（改） | 数据可视化 | 标签 | 不变 | 加 `expose`（参数或结果，空 = 静态文字）、`decimals` 0–8（3） |
| `indicator`（改） | 数据可视化 | 正常 / 异常 | 不变 | 加 `expose`（非空时盖过工位 / 结果键；标题空 = 开放项名） |

存盘只多键，老文件读出来 `expose` 空 = 原样。

## 3. 接线

- 纯函数 `运行画面/ExposeBinding.h/.cpp`（无部件，用例在 QCoreApplication 里钉）：
  - `UiExposeEntry` + `uiExposeEntriesOf(sol, registry)`（设计页下拉，从机工位的不列）、`uiExposeEntryText`；`exposeFitsKind(strKind, entry)`（过滤）。
  - `ExposeBinding exposeBindingOf(sol, registry, strName)`：不分大小写找项 → 种类 / 类型 / 工位 / 节点 / 键 / 参数规格 / 结构上的原因（找不到、从机、锁定、没规格；从机的结果到不了本机）；
    `exposeEntryOf(b)`（反推下拉项，运行时与设计页同一个判据）。
  - `QVariant exposeParamValue(sol, b)`（缺省回落）、`exposeDisplayText(值, 类型, 小数, 单位)` / `exposeParamText(b, 值, 小数)`（选项显示选项文字）、
    `exposeCoerce(文字, 规格)` / `exposeComboItems(strCustom, b)`（解析 `值=显示;…`，空就用选项表）、`ExposeLight exposeLightOf(值)`、
    `exposedValueUsable(v)` / `exposedValueOf(一轮的值, b)`（按节点 + 键认）。
  - `ExposeWidgetState exposeParamStateOf(strKind, 控件属性, b, 值, bMayControl, strControlWhy)`：参数控件要画的一切（范围、小数、步长、单位、清单、可改、悬停）；
    `exposePreviewState(strKind, 控件属性)`（设计页示意）；`exposeWriteValue(b, 值)`（写之前按规格换值）、`exposeSameValue(a, b)`（同值不写）。
- 控件 `运行画面/ExposeWidgets.h/.cpp`：`ParamSpinWidget`（QDoubleSpinBox 包一层，INT / DINT 小数 0）、`ParamCheckWidget`、`ParamComboWidget`；`LabelWidget` 加 `setExposeText`、`IndicatorPanel` 加开放项模式。
- 运行画面：`boundWidget` 三个新分支（排队连 `onExposeEdited`）；`feedBound` 给连了结果的标签 / 灯喂；`refreshExposeWidgets()`；
  `onExposeEdited(名字, 值)`：先拷 → require(EditParams) → 再核 → `setParam` → 读回 → 改正提示 → `emit paramCommitted` → 刷。
- 设计页：属性面板 Expose 编辑器（可编辑下拉，`setCatalog` 多一个开放项表）；画布预览三个新种类；组合根（main.cpp）填 `ctx.vecExposes`。

## 4. 用例

- TestUiDoc：三种新种类（尺寸、属性、缺省、类目）、标签 / 灯的新属性、`Expose` 类型的收拾。
- 新 TestExposeBinding（纯函数，用 `ExposeSpyTool` 那样的假工具，不加载插件）：名字找项（不分大小写）、找不到、参数值（缺省回落）、只读原因（锁定 / 从机 / 没规格）、
  文字（小数、是否、单位、无效）、组合框清单解析（自定义优先、坏项跳过、选项表）、灯、过滤、参数控件状态（受控没接管灰且说原因）。
- 界面子进程（TestUiDesignerUi 新场景 `expose`）：内存方案（一个工位、带开放参数与开放结果的假节点）→ 生产态调整框改值 → 方案里变了、审计一条、`paramCommitted`；钳位回显；
  同值不写；受控时灰、接管后可改；复选框、组合框；连了结果的标签与灯随记录变；找不到的开放项显示「—」；有焦点时刷新不覆盖；设计页下拉按种类过滤、预览示意。
