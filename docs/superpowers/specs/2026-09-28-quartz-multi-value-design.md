# ⑤a 多值安全网（一图多件铺路）设计稿 v1

> 2026-09-28 收尾：本稿原在 `docs/handoff-wip/`（交接用的临时目录，已删）。文中提到的评审原文、摸底 JSON、逐步账本查 `git show ab3c71d:docs/handoff-wip/<文件名>`；取舍记录（Ruling）汇总见 `2026-09-28-quartz-ui-track-rulings.md`。

> 2026-09-28，界面线会话（worktree-ui-template-wizard）。出处：猫头鹰对照第 ⑤ 项；摸底 `owl_survey.json` 的 perinstance（`.tmp_test/perinstance_survey.txt`）。
> 用户口径（09-27）：**一图多件、变长对齐 → 5a 安全网按将来展开铺路；变长对齐下不承诺占位与按实例分 SPC（SPC 合并）**；未单独问的按摸底推荐。
> 本期只做 5a。5b（引擎按实例展开）另立项。

## 0. 要解决的事（一句话）

今天「一个节点出了多个值」有三处**静默**：读取方静默取第一个；匹配找到多个时下游跟随基准的节点静默只量第一个；
列表字段在声明里和载荷数组、检查项混在一起，谁也分不出。5a 把这三处变成**出声**，并把「将来按实例展开」需要的声明与数据先铺好。

## 1. 现状核对（摸底 + 核查，已逐条对过代码）

- 结果表只有一种标量形态：`QVariantList`，单值即 N=1（ResultTable.h:13）。
- `FieldDesc` 只有 `bMultiRow` 一个布尔（FieldDesc.h:10），分不出实例列表 / 载荷数组 / 检查项；PLC 读 `values` 标了多行，`nType` 却是 Double（PlcReadTool.cpp:13），拾取器当数值给判定。
- ② 的引用体检已有「多值字段接单值」一条（`KindList`），但只是**提醒**（NodeRefCheck.cpp:240）；模板（发送结果）对列表完全不查；
  `valueField`（像素转物理，读 nodeA）与 `angleField`（位置修正，读 nodeB）是自由填写的字段名，不在引用表里（Ruling ②-d 留给 ⑤a）。
- 运行期取首：判定 `scalarOf`（JudgeTool.cpp:14）、PLC 写（PlcWriteTool.cpp:53）、发送结果模板（SendResultParams.cpp:100）、
  三份 `readNumber` / `readOne`（像素转物理、位置修正、几何运算）。条件节点有「第几个值」，本来就接列表，不动。
- 基准通道：20 个算子读 `ctx.hoBase`（grep 实数）；有效基准沿「第一个没被判不适用的前驱」接力，自己发 base 的覆盖（FlowEngine.cpp:431-434）。
  三个匹配算子在 `numMatches>1` 时只发排序后第 1 个的 base，下游 18 个测量算子（两个匹配本身也跟随）静默只量第一个件。
- 现场方案扫描（主仓 `build/Debug/recipes` 11 份 + 仓库 `recipes/`，只读）：**没有**任何引用读列表字段、没有 PlcRead、没有 `numMatches>1`。
  收紧规则不会让现场方案当场变红。
- `QuartzDeepLearningTool` 不按 Quartz 插件 ABI 编（grep 无命中）；仓库外没有第三方算子插件。

## 2. 约定（成文，写进架构 spec §5.3 与 `src/06检测工具/README.md`）

1. **列表字段自描述**：值是 `QVariantList` 的字段，`nType = QVariantList`、`bMultiRow = true`，并声明**元素类型** `nElemType`
   （Double / Int / Bool / QString / QVariantMap（检查项、叠加这类结构）/ QVariantList（位姿六元组））。
2. **平行列表**：同一节点里 `strAxis` 相同的列表**同序、等长**，同一下标是同一个东西（同一个实例 / 同一个码 / 同一把卡尺）。
   `strAxis = "instance"` 专指**实例源**（三个匹配算子）的实例列表，将来展开就沿这条轴。空 = 独立列表（载荷数组）。
3. **标量字段 = 排序后的第 1 个**（形状匹配 spec §5.5 原有口径，扩到三个匹配）；`count` / `found` 是全部实例的汇总。
4. **节点 `ok` 永远是单值**。
5. **列表不接单值输入**：要单值的地方（判定规则、PLC 写、发送模板、像素转物理的取值字段、位置修正的角度字段）接到列表，
   编辑期是**错误**、运行期是**出声的失败**，绝不取第一个。要单值就读对应的标量字段，或在判定里选聚合（§5）。
6. **变长对齐**：实例列表的长度 = 这一帧找到的个数，缺件时下标整体平移；**不占位**。
   （占位约定——数值 NaN、其余无效 QVariant、实例 ok 占位 false——只写进 spec 作为将来「固定穴位」的约定，本期不实现。）
7. 检查项同名多条：本期不出现；将来展开后同一节点会有多条同名检查项。宿主接口 `qz_item` 的文档先写明「不要按（节点, 名字）去重」。

## 3. P0 列表字段自描述（abi v3）

### 3.1 裁定：升 `kAbiVersion` 2 → 3，在 `FieldDesc` 末尾追加两个成员

```cpp
struct FieldDesc {
    QString strName; QString strDisplay; int nType = 0; QString strUnit; bool bMultiRow = false;
    int     nElemType = 0;   // 20260928 ZJH ⑤a：nType 为 QVariantList 时的元素类型（QMetaType）；标量字段恒 0
    QString strAxis;         // 20260928 ZJH ⑤a：平行列表的轴名；同轴同序等长；"instance" = 实例源的实例列表
};
```

- 为什么不走内核登记表（摸底选项 b）：本期**有**消费方——判定聚合的拾取器要分「数值列表」与「检查项 / 文本列表」，
  这是逐字段的事实，属于算子的输出自描述（FieldDesc.h:5「按它找字段，不猜」）；内核表逐字段登记 60+ 行，漏登记静默。
- 为什么升版：`QVector<FieldDesc>` 跨 DLL 传，旧插件元素尺寸对不上是未定义行为，加载器拦不住（ParamSpec::bMultiKey 追加时没升，
  是先例里的缺陷）。升到 3 之后，没重建的插件在加载时被**点名拒绝**（「nAbiVersion 3 != 2」），比今天的静默挂死好。
- 两个成员一次加齐：`strAxis` 本期只用于文档、输出页与守护用例，但将来展开要用；分两次加就要升两次版。

### 3.2 改动

- `FieldDesc.h` 追加两成员；`ToolPluginAbi.h` `kAbiVersion = 3`，注释写明本次原因；TestAbi / TestPluginHost / fakebad 注释跟着改。
- `ToolHelpers.h` 加 `listField(name, display, nElemType, unit, axis)`；判定算子自带的 `field()` 同步。
- **39 个算子的 `outputFields` 逐个过**：每个列表字段填 `nElemType`，平行列表填同一个 `strAxis`。轴名：
  三个匹配 `instance`；一维码 / 二维码 `code`；划痕 `scratch`；卡尺阵列 `caliper`；其余独立列表留空。
  检查项 / 叠加是 `QVariantMap` 元素、无轴。
- **PLC 读**：`values` 改成真列表（`nType = QVariantList`、元素 Double）；**新增标量 `value` = 第 1 个读数**
  （count=1 的常见用法有个单值字段可读；与「标量 = 第 1 个」同一约定）。
- 输出页（OutputPage.cpp:39）的「[多行]」改为按声明显示：`[逐实例]`（instance 轴）/ `[多值]`（其它列表）。
- `NodeRefCheck.h` 加 `bool isNumericList(const abi::FieldDesc&)`（List 且元素是数值含 Bool）。

### 3.3 守护用例（新文件 TestFieldDecl.cpp，遍历注册表里全部算子）

- 每个 `nType == QVariantList` 的字段 `nElemType != 0`，且 `bMultiRow == true`；`bMultiRow == true` 的字段 `nType == QVariantList`。
- 标量字段 `nElemType == 0` 且 `strAxis` 为空。
- `instance` 轴只出现在三个实例源上，且三者都有（钉住名单）。
- 真跑一次形状匹配三件合成图（TestShapeMatchMulti::threeParts）：同轴字段逐个等长 = `count`。

## 4. P1 多值不再静默取首 + 「基准只量第一个」提醒

### 4.1 一处判据，三处共用

`NodeRefCheck.h` 新增：

```cpp
enum class RefNeed { Image, Numeric, NumericOrList, Scalar, ScalarOrIndexed, Ok, Node };
RefNeed refNeedOf(const QString& strType, const QString& strKey, const abi::ParamSet& params, const ToolRegistry* pRegistry);
bool    fieldFits(const abi::FieldDesc& fd, RefNeed need, QString* pWhyNot);
```

- 判定规则左右：`Numeric`（P2 起左侧在选了聚合时是 `NumericOrList`）；PLC 写表：`Numeric`；发送模板：`Scalar`；
  条件源：`ScalarOrIndexed`（有「第几个值」，列表合法，行为不变）；输入图键：`Image`；useNodes：`Ok`；nodeA/nodeB：`Node`。
- 体检（checkKind）、拾取器（fieldCandidates）都改用它：**拾取器给什么、体检就认什么**，不会出现「选得到却报错」。

### 4.2 编辑期（NodeRefCheck）

- `Numeric` / `Scalar` 接列表：`KindList` 从**提醒升为错误**，文案按用处说：
  判定「「X」有多个值（逐实例 / 多值），规则只比单值——读对应的标量字段，或在「聚合」里选全部在限内 / 最小 / 最大 / 个数」；
  PLC 写「PLC 一行只写一个值」；模板「模板里只能放单值字段」。
- **字段名参数**（新登记，只在体检里，不进 `nodeRefSlots` 改名表——它们是字段名不是节点名，改名不用动）：
  `PixelToPhysical.valueField`（读 nodeA，kind ∈ length/area 时有效）、`Fixture.angleField`（读 nodeB，sourceKind = pointAngle 时有效）。
  按有效值拼成「节点.字段」后走同一套：字段不存在 → `FieldMissing` 错误；图 / 坐标系 → `KindMismatch`；列表 → `KindList` 错误；文本 → `KindText` 提醒。
- **基准只量第一个**（新码 `BaseFirstOnly`，提醒）：
  - 内核表 `baseFollowerTypes()`：读 `ctx.hoBase` 的 20 个类型（NodeRefs 同款登记，头注写「新算子读 hoBase 必须来登记」）；
    `instanceSourceTypes()`：ShapeMatch / NccMatch / DeformableMatch（多实例由 `numMatches` 有效值 > 1 判）。
  - 判据：跟随者 F（启用）的基准来源 = 沿首前驱往上找第一个声明了 `base` 输出且启用的节点；它是 `numMatches>1` 的实例源 M → 在 F 上提醒：
    「基准来自「M」（最多找 N 个）：这里只按排在第 1 个的那个去量，其余的没有量」。
  - 挂在跟随者上（用户看的是测量节点的结果）；目标写 M，装载日志随 `refIssueLogLines` 自动带出。
  - 不拒绝：「只数个数」的老方案照跑（摸底推荐）。
- **守护用例**：扫 `src/06检测工具/*/*Tool.cpp` 源码（路径由 `QUARTZ_REPO_RECIPES/../src` 推），凡含 `ctx.hoBase` 的，
  其 `staticTypeName()` 必须在 `baseFollowerTypes()` 里；反向也查（表里的每个类型源码里真读 hoBase）。

### 4.3 运行期（出声，不取首）

| 读取方 | 今天 | 5a |
|---|---|---|
| 判定规则 `scalarOf` | 取第 1 个 | N>1 → 这一侧记缺字段「X 有 N 个值」，规则 NaN 判不合格 |
| PLC 写每行 | 取第 1 个 | N>1 → Failed「第 i 行：字段 X 有 N 个值，一行只写一个」（整表不写，守原子性） |
| 发送结果模板 | 取第 1 个 | N>1 → 失败「占位符 {X} 有 N 个值」（不看 onMissing：这是配置错，不是上游没跑） |
| 像素转物理 / 位置修正 / 几何运算的读数 | 取第 1 个 | N>1 → BadInput「上游字段 X 有 N 个值（这里只接单值）」 |

- 三份 `readNumber` / `readOne` 合成 `ToolHelpers.h` 的一份（三档口径原样：缺键 / 文本 → false；NaN → true 带出；新增 N>1 → false）。
- N=1 的列表照旧当单值（「单值即 N=1」）：PLC 读 count=1 的 `values` 运行期照样能用，只是编辑期会被点名改读 `value`。

### 4.4 裁定

- 不在 `FlowEngine::instantiate` 硬拒：沿用 ②-g / ④-g——编辑期错误（进应用前确认）+ 装载日志 + 运行期逐件出声。
  代价：远程推下来的这种方案能装上，每件报错（出声，不静默）。
- 只对**隐式**的基准通道提醒；显式读实例源的标量（「形状匹配.score」「GeoCalc nodeA=形状匹配」）不提醒——
  sortBy=score 时「第 1 个 = 最好的那个」是正当用法，按「标量 = 第 1 个」约定读，提醒只会是噪声。

## 5. P2 判定规则的固定聚合

- 每条规则加一个键 `rule{K}Agg`（Enum，判定档，缺省 `none`；老方案缺键 = 单值，行为逐字不变）：
  `none` 单值 / `all` 全部在限内 / `min` 最小 / `max` 最大 / `count` 个数。
- 语义（聚合时）：左侧可以是数值列表或数值标量（标量按 1 个元素）；右侧**可空**（空 = 元素值就是左侧的值），
  填了就必须是单值，按「运算」对每个元素做 左−右 / 左÷右；然后：
  - `all`：全部元素在 [下限, 上限] 才通过；检查项的值 = **最差的那个元素**（超出最多的；都在限内时取离限最近的）；
  - `min` / `max`：值 = 最小 / 最大元素，按 [下限, 上限] 判；
  - `count`：值 = 元素个数，按 [下限, 上限] 判（不看右侧与运算）；
  - **空列表**（一个都没找到）：值 NaN，判不合格，strError 写「规则 K：X 一个值都没有」——不能因为「全部在限内」对空集为真而放行。
- `ruleKValue` 写聚合后的值（别的规则、PLC 写照旧能读）。检查项名字不随元素变（SPC 序列键靠名字）。
- 编辑期：聚合时左侧用 `NumericOrList`；右侧空不报「只填一侧」；右侧是列表 → 错误；`count` 填了右侧 → 提醒「个数不看右侧」。
  拾取器：左侧在聚合时列出数值列表（`isNumericList`），不列检查项 / 叠加 / 文本列表 / 位姿。
- 裁定：摸底写的「合格个数」改成「个数」——一条规则只有一对上下限，表达不了「元素限 + 个数限」两对；
  「个数」覆盖料盘「应有 6 件」与读码「应读到 2 个」；「N 个里至少 K 个合格」要再加一个键，留到展开期。

## 6. P3 三个匹配算子发 `bases`

- 形状 / 灰度 / 形变匹配新增 `bases`：`QVariantList`，每个元素是一个 6 元位姿（与 `base` 同一个变换的 hom_mat2d 元组），
  `nElemType = QVariantList`、`strAxis = "instance"`，与 rows/cols 同序等长；`bases[0]` 与 `base` 逐元素相同。
- 本期没有消费方（展开期用）；输出页可见，拾取器不列（非数值列表）。
- 用例：threeParts 三件合成图，`bases` 长度 = 3，`bases[0]` 等于 `base`，每个 `bases[i]` 把模板原点映到 (rows[i], cols[i])。

## 7. P4 验收

- 无头：HALCON 例图（smd_capacitors_01 count=4、crosses_01 count=5；docs/验收记录-SM.md），
  方案里形状匹配 `numMatches` 调大、下游挂一个卡尺：装载日志有 `BaseFirstOnly`；判定「角度（全部）全部在限内」与「个数」按预期出 OK / NG。
- 界面截图（临时 root，先查用户活动）：跟随节点的黄色角标与面板行、判定「聚合」下拉与拾取器列出列表、输出页 `[逐实例]`。
- 全量、全目标构建 0 警告、每段变异全红、DEVLOG / HANDOFF / ledger。

## 8. 不做（写进交接）

实例展开（5b）；占位 / 固定穴位；逐实例检查项与 SPC 分序列；qz_item2；主从报文带实例；模板里把列表拼成一串（{一维码.texts} 发全部码）；
「N 个里至少 K 个合格」；斑点 / 读码 / OCR 补逐实例位置字段。

## 9. 风险与反向思维

- 升 ABI 后只 `--target quartz` 构建：旧插件被拒，工具目录少一半——比今天的调试断言挂死好，但要在 DEVLOG / 交接里写「必须全目标构建」。
- 并行的别的线若也改 `FieldDesc` / `kAbiVersion`：合并冲突在一个常量上，好解；若别的线新加算子没填 `nElemType`，守护用例会红。
- 主从：判定多了 `rule{K}Agg` 键，参数签名变，混装从机会「规格不一致」拒推——与 ④ 同一条「两端同版本升级」。
- 39 个算子逐个标注容易标错元素类型：守护用例只能查「填了」，查不出「填错」。缓解：对有合成图用例的算子（匹配、卡尺阵列、划痕、读码）
  在现有用例里顺手断言元素的实际类型与声明一致。

---

# 修订 v2（2026-09-28，三路只读评审之后；要点全文见 critique_perinstance.md，关键说法已逐条对过代码）

v2 与 v1 冲突处以 v2 为准。阶段重排为 P0–P6。

## R1 约定改两处
- **同轴列表「要么等长、要么为空」**（空 = 这一轮没产出）。一维码 grades 只在开了分级时写、划痕出图时整组为空，按「必须等长」只能不定轴。
- **轴按字段给，不按算子给**：形变匹配的 `hom`（9 个数、只属于第 0 个实例、局部模式恒空）是载荷、无轴；一维码 / 二维码的 `gradeLabels` / `gradeDetail`（最差那个码的分项）不属于 code 轴。
- 定轴表（其余列表无轴）：三个匹配的逐实例列表 `instance`；一维码 texts/types/grades、二维码 texts/grades `code`；
  卡尺阵列 values/rows/cols `caliper`；划痕 lengths/widths/rows/cols `scratch`；卡尺 distances `pair`；PLC 读 values `reading`。
- 实现 `outputFields` 的是 **40** 个（含 ④ 的条件节点），不是 39。
- 「标量 = 排序后第 1 个」同样覆盖一维码 / 二维码（按解码顺序）——写进约定，本期不改读码的比对口径（多码时「全都要对」还是「有一个对」语义不唯一）。

## R2 P0 补充（abi v3）
- 升版照做（内核评审核过：PluginHost.cpp:91 比指纹在 :103 注册之前，旧插件在任何 FieldDesc 跨 DLL 之前被点名拒绝）。
  ToolPluginAbi.h 版本史补 v3，写明顺带补上 ParamSpec `strFileFilter` / `bMultiKey` 追加时没升版的洞；各头里「kAbiVersion 保持 2」改成「不动」。
- **TestFieldDecl 防空转**：先断言插件全部加载成功（PluginHost 记录全 bLoaded，且类型数钉死 = 40），再查声明；
  另查保留字段 `ok` / `branch` / `skipped` / `sourceText` 必须声明为标量（约定 4 全靠它：显示包、引擎、判定、{result} 都直接取 first()）。
- PLC 读：`values` 真列表（轴 reading）+ 新标量 `value`（显示名「第 1 个读数」）；**run 开头清 values={}、value={}**（不写 NaN：PLC 写遇 NaN 报量程，盖掉「上游失败」）。
- 字段类型文字（FieldPicker.cpp:86 的 `fieldTypeText`）改收 `FieldDesc`：列表写「多值·小数」「多值·文字」、检查项 / 叠加写「检查项」「叠加」，
  不再显示原始「QVariantList」；同序关系放悬停提示「与本节点其它同轴字段同序，第 i 个是同一个目标」。输出页统一写「[多值]」（不上「逐实例」：
  「实例」是算法词，读起来像节点会逐个处理——那是 5b）。界面一律用「个」不用「件」（件 = 一次触发）。
- 预览：多值悬停列全部并带序号；嵌套列表（bases）预览写「N 个位姿」而不是「, , …」。

## R3 P1 多值不再静默取首（替换 v1 §4.1–4.3 的相应条目）
- **提交闸不再只看引用槽键**（PropertyPanel.cpp:772-774 的 bSlot 捷径删掉）：任何键提交都整份比 `newRefErrors`——
  valueField / angleField、让它们生效的 kind / sourceKind、判定的「多值取法」都能引入新错误，走捷径就能不经确认热更新进产线。代价：每次提交多两遍体检（毫秒级）。
- **valueField / angleField 接文本是错误**（运行期任何 QString 都 BadInput：PixelToPhysicalTool.cpp:58、FixtureTool.cpp:67），不是 KindText 提醒；
  检查放进逐节点体检（持有者停用时照降级）；nodeA / nodeB 空、不在、停用、类型未登记时跳过（那几种在 nodeA / nodeB 槽上已报过）。
- **条件源按元素类型收**：元素是检查项 / 叠加 / 位姿（Map / 嵌套 List）的列表 → KindMismatch 错误（今天取出空串静默不放行）；
  文字列表配「为真 / 为假」→ GateTextTruth。
- **KindList 文案说实话**（产品评审第 10 条）：
  - 判定：「「形状匹配.scores」一轮有多个值（找到几个就几个），规则只比一个数——把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大」；
  - PLC 写：「第 i 行「形状匹配.rows」一轮有多个值，一行只写一个——改填「形状匹配.row」（只是排第 1 的）；逐个写出暂不支持」；
  - 模板：「{形状匹配.rows} 一轮有多个值，模板里只能放一个值的字段；逐个发出暂不支持」；
  - PLC 读的 values：多一句「只读 1 个时改读「PLC读.value」」。仍是错误（不做「上游个数上限」解析）。
- **运行期共用读数助手返回三态**（有值 / 缺或不是数 / 多值）：像素转物理取锚点那条软读取（PixelToPhysicalTool.cpp:224-227）遇多值不再静默退回画面中心，报 BadInput。
- **判定的多值**另起一段 strError「多值字段：X（本件 N 个）」，不塞进「缺字段：」；状态 ConfigError（按本件个数判，只在多件的帧失败——文案点名本件个数，免得被当成偶发）。
- 拾取器：上游是多实例源（见 R4 判据）时，它的标量字段显示名后加「（只是排第 1 的）」；判定单值模式下选择窗底部加一行
  「另有 N 个多值字段（如「分数（全部）」）：先把本规则的「多值取法」改成每个都在限内 / 取最小 / 取最大」。只在拾取器里说，不进体检。

## R4 基准只量第一个（拆成独立一段 P2，替换 v1 §4.2 的相应条目）
- 多实例源判据：三个匹配的 `numMatches` 有效值 **≠ 1**（灰度 / 形变 0 = 全部；形变描述符档把 0 钳成 1 的误报可忽略）。文案 N=0 写「找全部」。
- 跟随表**带条件**：每行「类型 + 依赖键 + 取值集」，按有效值判（口径同 refSlotActive）——形状 / 形变匹配只在 `searchMode=roi`、差分比对只在 `alignByBase` 为真时才读基准。
- **位置修正不洗掉多实例**：往上找基准来源时遇到位置修正，看它此刻生效的 nodeA / nodeB 是不是多实例源，是就照报，文案「基准经「位置修正」来自「M」」。
- **两头都挂**：跟随节点上一条（Warning，键空，目标 M）；实例源的 `numMatches` 键上一条同码（Warning），列出受影响的下游。
- 文案：「跟着「形状匹配」（最多找 6 个）的位置量：只量了按分数排第 1 的那个（每次可能换一个），其余没量——只要最好的那个可忽略；
  要每个都量，暂时请每个位置各放一个匹配（查找个数 1、用搜索区域框住）」；sortBy=row / col 时写「最上面 / 最左边的那个」。
- 形状匹配 numMatches 的提示改写，并加「料盘应有 N 个，个数下限也填 N」。
- 局限（写明，不建模）：汇合处静态规则取首前驱，引擎取第一个没被判不适用的前驱；没找到 / 位置修正失败时回退上游基准（那一件已判 NG）。

## R5 新增 P3：匹配算子自己的判定看全部实例（两路评审都列为 major）
- 三个匹配的「分数」检查项今天只判第 0 个（ShapeMatchTool.cpp:1443-1448、NccMatchTool.cpp:247-252、DeformableMatchTool.cpp:371-376），
  缺省按分数排时第 0 个就是最好的——料盘上第 6 个 0.6 分（高于搜索下限 0.5、低于相似度 0.7）节点照样 OK。
- 改：找到多于 1 个时「分数」项的值 = 全部实例的**最低分**（项名、来源键不变；来源键指向 `scores`）；每个轮廓按**自己的分数**着 Ok / Ng 色，
  并用 Text 叠加标序号 1..N（与拾取器悬停的序号对上）。numMatches=1 时逐字不变。现场没有 numMatches>1 的方案，行为变化面为零。
- 裁定 ⑤-e：读码「期望码文 / 正则只比第 1 个码」本期不改，只写进约定（多码时语义不唯一）。

## R6 P4 判定的「多值取法」（替换 v1 §5）
- 键 `rule{K}Agg`，标签「多值取法」，判定档，**排在规则组第一行**（人从上往下填，先定取法、左字段的候选才对）。
  选项：`none` 只收单值（缺省）/ `all` 每个都在限内 / `min` 取最小 / `max` 取最大。**砍掉「个数」**（裁定 ⑤-c）。
- **右字段两种取法都可空**（空 = 直接拿左字段比上下限；OneSided 只剩「只填了右侧」）。裁定 ⑤-d。
- 空与 NaN（取两路评审里更严的一种，与「没被证明合格就不合格」同一立场）：
  - 缺键 → 缺字段（照旧）；有键但列表为空 → 值 NaN、判不合格，strError「规则 K：「X」这一件一个值都没有（没找到 / 没量到）——
    「一个都没有才合格」的缺陷请用该节点自带的判定项」（划痕这类空 = 合格的列表会踩到，文案指路）；
  - 任一元素是 NaN 或不是数 → 值 NaN、判不合格，strError 点名第几个。
  - 与卡尺阵列自带的最小 / 最大（跳过 NaN、另判量到个数）口径不同，文档写明。
- `all` 的值 = **最差的那个元素**：不限的一侧（±1e9 缺省）不参与比较；超限的取超出最多的，都在限内取离限最近的；两侧都不限取最大。
  「检查项通过 = 值在限内」恒成立。NG 时 strError「规则 K「名」：N 个里第 i 个（按「X」的顺序）v，超上限 / 低于下限 L」。
- `ruleKValue`：参与的聚合规则恒写 1 个元素（空集写 {NaN}），不与 ④「空列表 = 不参与」混。
- 提示写明：看趋势 / 做 SPC 用「取最小」「取最大」各一条（「每个都在限内」的最差元素可能在上下两侧跳，分布是双峰，Cpk 没意义）；
  角度不许用线性上下限判（ToolHelpers.h:203 的既有裁定），验收用分数的最小值。
- 拾取器：聚合时左侧只列「元素是数值且定了轴」的列表（profile / edgePos / edgeAmp / histogram / hom / gradeDetail 这些载荷不列）。
- 体检：聚合时左侧接非数值列表 → KindMismatch；右侧接列表 → KindList 错误。

## R7 P5 `bases`（保留，排最后，表示标明「5b 可改」）
- 形状匹配：每实例 hom_mat_2d 现成（:1387），多模板一律减第一份模板参考点（:1407-1420）——精确；灰度匹配刚体（:236-238）——精确。
- 形变匹配：透视 / 描述符档只能近似（base 用四角点最小二乘仿射），且原点投影 w≈0 时 NaN 进 VectorToHomMat2d 会抛——**逐实例 try/catch，坏的写 6 个 NaN**（与 rows[i]=NaN 同位）。
- 表示：`ConvertToTuple()` 的 6 个数（行主序）；BaseTransform.h 旁放一对 header-only 助手（元组 ↔ HHomMat2D，CalibTable.cpp:63 有先例）。
- 三处每轮预清加 `bases`；找到时 `bases[0]` 与 `base` 取自同一个对象，恒等。单跑复用上一轮的表时 base 删不掉：5b 不能拿「表里有 base」当「找到了」（写进交接）。
- 用例加一件旋转的（threeParts 三件都不转不缩，分不出口径），用 AffineTransPoint2d 断言精确相等。
- 拾取器、结果页、输出页不列 `bases`（本期没有消费方）。

## R8 裁定
- ⑤-a：升 ABI 而不是内核登记表——本期有逐字段消费方（聚合拾取器按元素类型收），属算子输出自描述；没有第三方插件。代价：没全目标构建的旧插件被点名拒绝。
- ⑤-b：不在 instantiate 硬拒（沿用 ②-g / ④-g）。代价：远程推下来的这种方案能装上、每件出声报错。
- ⑤-c：砍掉「个数」——出列表的节点都有 count 标量与个数上下限；卡尺阵列 NaN 占位时「个数」恒等于卡尺数，是陷阱。摸底的「合格个数」要两对上下限，留到展开期。代价：没有「N 个里至少 K 个合格」。
- ⑤-d：右字段两种取法都可空（产品评审第 7 条）。代价：单值模式漏填右侧不再报「只填一侧」，改成按左字段自身判（缺省上下限 ±1e9 时恒通过——与今天「规则不设限」同一后果）。
- ⑤-e：读码多码比对本期不改（见 R5）。
- ⑤-f：PLC 读 values 接单值输入仍是错误、不做上游个数解析——新加的 value 覆盖常见用法，拾取器只给 value。代价：手敲 count=1 的 values 会看到一条红。
- ⑤-g：显式读实例源标量不提醒（v1 §4.4 保留），只在拾取器显示名上标「（只是排第 1 的）」。

## R9 阶段（每段：先红后绿、变异全红、全量、DEVLOG、提交）
- P0 列表自描述：FieldDesc + abi v3 + 40 个算子声明 + PLC 读 value + 守护用例 + 类型文字 / 输出页 / 预览 + 约定文档（spec §5.3、06 README 检查清单、形状匹配 spec §5.5 附注、SDK.md）
- P1 不再静默取首：RefNeed / fieldFits、KindList 升错误与文案、字段名参数、条件源元素类型、提交闸整份比、三态读数助手、判定多值、拾取器标注与提示
- P2 基准只量第一个：带条件的跟随表 + 源码扫描守护、实例源判据、位置修正穿透、两头提醒、提示改写
- P3 匹配看全部实例：三个匹配的分数项取最低、逐实例着色与序号
- P4 判定多值取法
- P5 bases
- P6 验收：无头例图（形状匹配 numMatches>1 的料盘图，判定「分数（全部）取最小」）、界面截图（临时 root）、全量
