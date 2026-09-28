# ② 编辑期引用体检 —— 设计稿（待对抗评审）

> 2026-09-28 收尾：本稿原在 `docs/handoff-wip/`（交接用的临时目录，已删）。文中提到的评审原文、摸底 JSON、逐步账本查 `git show ab3c71d:docs/handoff-wip/<文件名>`；取舍记录（Ruling）汇总见 `2026-09-28-quartz-ui-track-rulings.md`。

工作树：E:\DevelopmentTools\Quartz\.claude\worktrees\ui-template-wizard（HEAD 0185a79，已含 ②-V1 文件格式版本）。
背景与摸底：scratchpad/owl_full_refcheck.txt（现状、缺口、核实者补充）。用户已裁定：本会话做 ②，
未单独问的细节按推荐；**编辑期只提示 + 应用前确认**，不改运行期判定语义；改名同步已做完（B2），不重做。

## 1. 纯逻辑层（src/01视觉内核，QCoreApplication 可测）

### 1.1 NodeRefs 加「列出引用」接口（与改写共用解析）
```cpp
struct NodeRefTarget { QString strNode; QString strField; };   // strField 空 = 整节点引用（BareName / NameList）
// 这个格式的值里引用了哪些「节点[.字段]」。解析与 rewriteOne 同一套：FieldRef 按最后一个点切；不是「名.字段」形状（如数字）→ 空；
// 模板只取带点的 {名.字段}（{station} 等内建占位符没有点，天然跳过）；PLC 表 JSON 解析不了 → 空（算子自己报）
QVector<NodeRefTarget> refsIn(NodeRefFormat format, const QString& strValue);
// 这个算子类型有哪些引用槽（类型为空的登记 = 所有类型都有）
QVector<NodeRefSlot> refSlotsFor(const QString& strType);
```
实现：把 rewriteOne 里「拆分」的部分抽成共用的小函数（renameFieldRef 的切分、rewriteList 的分隔、模板的正则、JSON rows 的 key），
refsIn 与 rewriteOne 都走它。RecipeDiff 的 canonRefValue（按格式归一，用于比较）本轮不收拢（Ruling：用途不同，收拢是纯重构，留作后续）。

### 1.2 NodeRefCheck（新增 NodeRefCheck.h/.cpp）
```cpp
enum class RefIssueLevel { Error, Warning };
struct RefIssue { QString strNode; QString strKey; RefIssueLevel level; QString strText; };
// 整份流程体检；pOnly 非空时只查这一个节点（属性面板用）
QVector<RefIssue> checkNodeRefs(const Flow& flow, const ToolRegistry& registry, const QString& strOnly = QString());
// 字段种类（K1 约定法，不改 ABI）：UnknownType 且名字是 base → Frame（坐标系）；其余 UnknownType → Image；
// Bool/Int/UInt/LongLong/ULongLong/Double/Float → Numeric（与 FieldPicker::isNumericType 同一口径，改为共用这一个）；
// QString → Text；QVariantList → List；其它 → Other
enum class FieldKind { Numeric, Text, Image, Frame, List, Other };
FieldKind fieldKindOf(const abi::FieldDesc& fd);
```
**取值用有效值**：每个引用槽，节点参数里写了取写的；没写取 ParamSpec 缺省（imageFrom 的缺省「图像源.image」就是这么被查到的）。
**拓扑**：每个节点预先算祖先集（沿 predecessors 广度优先，带环保护）与后代集。

逐节点、逐引用槽、逐引用目标，报：
| 情形 | 级别 | 文案要点 |
|---|---|---|
| 引用的节点不在流程里 | Error | 「X」不在流程里；imageFrom 且值是规格缺省「图像源.image」时单独说：「输入图是缺省的『图像源.image』，流程里没有叫『图像源』的节点——请连线或用下拉选」 |
| 引用自己 | Error | 读的是自己 |
| 引用的是后代（在它之后才跑） | Error | 「X」在它之后才跑，这一轮读不到 / 读到的是上一轮的 |
| 引用的节点与它没有先后关系（不是祖先也不是后代） | Warning | 「X」与它之间没有连线，谁先跑不确定 |
| 字段未在该节点类型的 outputFields 声明 | Error | 「X」没有输出字段「F」（outputFields 是静态超集：声明了就不报） |
| 种类不符 | Error | imageFrom/imageFromB 的每个键必须是 Image；判定规则左右、PLC 写表的 key 必须是 Numeric（含 Bool）；发送模板不查种类 |
| 判定 useNodes 里的节点没有声明 ok | Error | 「X」不出「通过」，判定点不了它 |
| 判定规则只填一侧 | Error | 规则 N 只填了左 / 右字段，这条规则每件都判不合格 |
| 判定规则某侧填的是数字（不是「名.字段」形状但能解析成数） | Error | 规则两边都要填字段；常数请填在上下限里（判定会把它当字段名去查，每件 NG） |
几何运算 / 位置修正 / 像素转物理的 nodeA/nodeB（BareName）：只查节点存在、非自己、是祖先（它们读哪些字段由模式参数决定、写死在算子里，本轮不查字段）。
useNodes 空 = 取全部上游，不报。模板内建占位符不报。PLC 表 JSON 坏了不报（算子自己报）。
**不引入** valueField / angleField（自由文本字段名，不在 NodeRefs 表）——Ruling：本轮不登记，⑤a 做「数组不接单值」时一并登记。

守护用例：遍历注册表全部类型，每个 UnknownType 字段要么叫 base，要么在一张静态白名单里（image、fused、depth、confidence、albedo、…
以当时 grep 为准）；新算子加了别的 UnknownType 字段就红，逼人来登记种类。

## 2. 界面（src/09界面）

两套名字空间：画布 = 草稿名，用 FlowCanvasModel::effectiveFlow()（草稿拓扑 + 方案现行参数，已按改名映射换名）；
属性面板 = 方案名，用 m_solution.station(st)->flow（R7 之后「选…」候选也是这一份）。checkNodeRefs 接任意 Flow，调用方决定传哪份。

### 2.1 画布角标
NodeItem 加 setRefIssues(QStringList lstText, bool bError)：卡片左上角（标题条下沿）红色（Error）/ 琥珀（仅 Warning）小三角，
tooltip 追加各条文案。FlowCanvas::refreshRefIssueBadges() 仿 refreshRecipeUnsetBadges：对 effectiveFlow 跑一次 checkNodeRefs，
按节点分组挂上。触发：FlowEditController 在 modelChanged / 应用成功 / 外部参数提交（onExternalParamCommitted）/ 面板提交后调，
用 0 ms 单发定时器合并（一次拖动、连续多个命令只算一次）。

### 2.2 属性面板提交时
PropertyPanel::commitFromEditor 在调 m_model.commit 之前：若 strKey 是这个节点类型的引用槽（refSlotsFor 里有），
拿方案现行流程拷一份、把这个键换成新值，checkNodeRefs(copy, registry, 本节点)，挑 strKey == 这个键的 Error；
有就 QMessageBox::question「写入后……（逐条）。仍要写入吗？」缺省「否」，选否则回写旧值、不提交。
理由：面板提交**直接热更新到在跑的产线**，不经应用，是引用写入的主路径（核实者指出）。节点设置窗口内嵌同一个 PropertyPanel，一并覆盖。
提交后（成功）提示条之外，另起一行显示本节点剩余的引用问题（非阻塞）——复用 showCorrections 的 Fixed 档（琥珀）追加。

### 2.3 应用前确认
FlowEditController::applyTopology：在 m_model.validate 之后、replaceFlow 之前，对 effectiveFlow 跑 checkNodeRefs；
有 Error 就弹窗逐条点名（最多 12 条，其余「…另有 N 条」），缺省「否」；选是照常应用。Warning 不弹。

### 2.4 删节点后点名（非阻塞）
删节点（removeNodeInternal / deleteSelection）完成后，用删之前的有效流程算「谁引用了被删的节点」（nodesReferencing 的判据 +
有效值补缺省；imageFrom 已由 P1/P4 改绑的下游不算），发 hinted：「删掉『卡尺』后，判定、发送结果 引用它的地方悬空了（Ctrl+Z 可撤）」。
角标随后也会亮。Ruling：不弹阻塞框——删除可撤销、角标常驻，弹框打断编辑节奏。

### 2.5 装载后写日志
main.cpp 启动 / 换型成功、HeadlessRunner 装载后，对每个工位跑 checkNodeRefs，Error 与 Warning 逐条 QZ_LOGW（不拦开机）。

## 3. 不做 / 留后
- 其它配方文件里的引用（维持 B2 只点名）；imageFrom 下拉改按种类出候选（fused/albedo 可选）；ImageBinding 按第一个点切 owner 的不一致；
  主从推送带格式版本；RecipeDiff canonRefValue 收拢。都记账，不在本轮。

## 4. 测试
TestNodeRefs：refsIn 各格式（含数字、内建占位符、坏 JSON、节点名带点按最后一个点切）。
TestNodeRefCheck（新增）：上表每一行各一条正例 + 反例（不误报）；稀疏节点按缺省查；useNodes 空不报；改名后对 effectiveFlow 不误报（FlowCanvasModel 用例里做）；
属性面板名字空间（方案名）与画布名字空间（草稿名）各一条；守护用例。
界面：截图夹具看角标与提示；应用弹窗用 QUARTZ_DEV_CLICK。

## 修订（评审 wf_ea9bf06e-390，24 条，全文 scratchpad/critique_refcheck.txt）——实现以本节为准
规则：
- 顺序按 Flow::topoOrder 下标（同层按名字、确定）：目标是后代，或无先后且排在后面 → Error「它在本节点之后才跑（按名字排序），这一轮读不到」；无先后且排在前面 → Warning「没有连线，只是按名字排序碰巧先跑，改名可能翻转」。
- 有效值补缺省保留；B2 缺口一并补：rewriteNodeRefs 可带注册表，缺的引用键先按规格缺省补出有效值再改写，变了才写回显式键——renameNode、flowForApply、粘贴、改名点名探针、nodesReferencing 都走有效值。
- 形状：FieldRef 类先判数字（trim 后 toDouble，再试 QLocale 逗号小数）→ Error「填的是数字…常数放上下限」；切不出「名.字段」的非空项 → Error「不是 节点.字段 形式」（FieldRef / FieldRefList / PLC key）；模板占位符去空白后既非内建（station seq partNo result）又不带点 → onMissing=fail 时 Error，否则 Warning。必填槽表：GeoCalc nodeA/nodeB；Fixture nodeA（nodeB 按模式）；PixelToPhysical nodeA（nodeB 按模式）；ImageMath imageFromB——空着 → Error。
- 按 ParamSpec strDependKey/lstShowWhen 过滤：依赖键有效值不在 lstShowWhen 里时该槽不算引用（体检与删除点名都用）。
- 停用：持有者停用 → 其问题降为 Warning（不进任何闸）；目标停用 → 标量类槽 Error「已停用，这一轮没有它的值」；图像槽按 forwardImageOfSkipped 判能否转发（目标类型声明了 image 且首前驱链出图）不能才 Error。
- 种类：要数值却是 Image/Frame → Error；Text → Warning；List 或 bMultiRow → Warning「只取第一个值」。imageFrom 目标不是 Image → Error。模板占位符是 Image/Frame → Error。
- 规则只填一侧：问题挂在空着那一侧的键上。判定规则引用本节点 rule{k}Value 且 k < 当前规则号 → 放行；其余自引用 Error。
- 单键 imageFrom / imageFromB / BareName 有首尾空白 → Error（运行期不 trim）。去模糊 imageFrom 空串 = 图像源.image。
- 被引用节点类型未登记 → 只报一条「类型 T 未登记（插件未加载？）」，跳过其字段 / 种类检查。
- PLC rows：JSON 解析失败 / 不是数组 / 行不是对象 / key 空 → Error（与 parseRows 同口径）。
- 缺省占位专用文案：有效值 == 该键规格缺省且目标缺失 → 同一槽合并成一条「还是缺省占位值『…』，请连线或在选择器里选」。
- RefIssue 带 code、strTargetNode、strTargetField，便于做「新旧差集」。
界面：
- 面板提交不弹模态框：对该键新旧值各算一次，只有**新增**的 Error 才拦——不写入、编辑器回到旧值、提示条红字「没有写入：…」并摆一颗非模态「仍然写入」按钮（点下时核对面板仍是同一工位 / 节点 / 键）；原有问题只提示。面板文案标「（运行中的方案）」，名字在编辑器草稿里有、方案里没有时说「还没应用」。
- 画布角标：rebuildScene 末尾同步刷新（与 recipeUnset 共用一次 effectiveFlow）；控制器 modelChanged / 外部提交后 0 ms 合并刷新。
- 应用前确认只在「应用到运行」按钮（onApplyClicked）：与方案现行流程的体检结果比差集，只有新增 Error 才弹，缺省「否」；只挪版面不弹；持有者未应用的单独分组说明「应用后才能在面板里改」；父窗口按项目惯例。其它调用方（askDraft / requestClose / 换型 / 节点设置窗口）照常应用，问题写提示与日志。
- 删节点：deleteSelection / deleteNode 开宏前按批算一次（去掉同批被删的、去掉已改绑的），全部删完后发一条常驻提示。
- 日志：无头 stdout「refcheck warn: …」+ QZ_LOGW 分类「引用体检」，文案避开「node X 状态:」句式；GUI 启动后、换型成功后（recipeChanged 之后）、从机 replaceFlow 后。
- imageFrom / imageFromB 下拉装事件过滤器，没焦点时不吃滚轮。
