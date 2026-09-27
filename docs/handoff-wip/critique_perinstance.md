# ⑤a 设计 v1 评审要点（2026-09-28 01:1x，三个只读 Agent；待逐条核实后并入设计稿「修订 v2」）

## 产品与界面（12 条）
1. [major] 按 6 个一盘走一遍：numMatches=6 时匹配节点面板一字没有；个数下限缺省 1 少件照过；判定「选…」列出的 score/angle 都是排第 1 的（缺省按分数 = 最好的那个）；NG 时只看到最差值不知第几个。
2. [major] 匹配节点自己的判定与着色只看第 1 个（ShapeMatchTool.cpp:1443；NccMatchTool.cpp:247/250；DeformableMatchTool.cpp:371/374）：第 6 个 0.6 分（高于最低 0.5、低于相似度 0.7）节点照样 OK。改：找到多于 1 个时「分数」项取全部实例最低分（项名不变）；每个轮廓按自己分数着 Ok/Ng 色并用 Text 叠加标序号 1..N。
3. [major] BaseFirstOnly 两头都挂：匹配节点 numMatches 键上加同码提醒「下游「卡尺」「找圆」跟着本节点的位置量，只量排第 1 的那个」；跟随节点文案写明按什么排、每帧可能换、怎么办（暂时每个位置各放一个匹配）；sortBy=row/col 时写「最上面 / 最左边」；ShapeMatchParams.cpp:73 提示改写并加「料盘应有 N 个，个数下限也填 N」；匹配类只在 searchMode=roi 时读基准（ShapeMatchTool.cpp:1292），登记要按条件。
4. [major] 拾取器：上游是多于 1 个的实例源时，标量显示名后加「（只是排第 1 的）」；单值模式下选择窗底部加一行「另有 N 个多值字段（如「分数（全部）」）：先把本规则的「多值取法」改成取最小 / 取最大 / 每个都在限内」（FieldPicker.cpp:56-57；FieldPickerDialog.cpp:40）。
5. [major] 改「聚合」键不经过提交闸（PropertyPanel.cpp:772-774 只比引用槽键）：从取最小改回单值时左侧列表立刻成错误、热更新到产线每件 NG。过闸键 = 引用槽 ∪ rule{K}Agg（∪ PLC 读 count）。
6. [minor] 聚合键放判定档、规则组第一行；标签「多值取法」，选项「只收单值（缺省）/ 每个都在限内 / 取最小 / 取最大」；提示写「有没量到的（NaN）直接判不合格」。
7. [minor] 右字段两种取法都允许空（空 = 直接拿左值比上下限），撤掉 OneSided；否则至少在 OneSided 文案加「左字段有多个值时改「多值取法」」。
8. [minor] 「每个都在限内」NG 时 strError 写「规则 1「角度」：6 个里第 4 个（按分数排）1.82，超上限 1.5」；提示「看趋势 / SPC 请用取最小、取最大各一条」。
9. [major] 砍掉「个数」：出列表的节点都有 count 标量和 countMin/countMax；卡尺阵列 values 用 NaN 占位不压缩，「个数」恒等于卡尺数（CaliperArrayTool.cpp:39-41）。
10. [major] KindList 升错误的文案与假警报：PLC 读 count=1 读 values 运行期能用、编辑期报红（上游个数上限为 1 时降为提醒「改读「PLC读.value」」）；PLC 写 / 模板读「（全部）」是料盘刚需，文案要说实话「…一行只写一个——改填「形状匹配.row」（只是排第 1 的）；逐个写出暂不支持」；判定文案别用「标量」；运行期「有 N 个值」别塞进「缺字段：」。条件「第几个值」不受影响（对）。
11. [minor] 「[逐实例]/[多值]」：「实例」是算法词；输出页还没接通（OutputPage.cpp:23），技术员看类型是在拾取器与结果页（FieldPicker.cpp:94 显示原始「QVariantList」）。fieldTypeText 改收 FieldDesc：「多值·小数」「多值·文字」「检查项」；同序关系放悬停提示；界面一律用「个」不用「件」（件 = 一次触发）。
12. [minor] 试跑值只显示前 3 个（FieldPicker.cpp:126）：悬停列全部带序号；bases 嵌套列表预览成「, , …」，结果页 / 输出页不列它。

## 内核与 ABI（12 条）
1. [major] 多实例判据漏 0（NCC / 形变 numMatches 可为 0 = 全部）：改成「有效值 != 1」；P4 加灰度匹配 numMatches=0 一例。
2. [major] 跟随表按类型会误报：形状 / 形变只在 searchMode=roi 读 hoBase（缺省 full）；差分比对只在 alignByBase 时读。表里每行带「依赖键 + 取值集」，按有效值判（口径同 refSlotActive）；条件部分另写单测。
3. [major] 位置修正读实例源会漏报：规则走到位置修正（声明 base）就停，但它的 base 用实例源第 1 件的 row/col 算（FixtureParams.cpp:18 提示正推荐这种接法）。走到位置修正时它此刻生效的 nodeA/nodeB 是多实例源就照报，文案「基准经「位置修正」来自「M」」。
4. [minor] 汇合处静态规则取首前驱、引擎取第一个没被判不适用的前驱：写明局限，或按支配关系沿后续前驱走、文案写「可能」。
5. [major] 属性面板提交闸只拦引用槽键（PropertyPanel.cpp:772-774）：valueField/angleField、kind/sourceKind、rule{K}Agg 都能绕过。去掉 bSlot 捷径每次整份比 newRefErrors，或内核给 refAffectingKeys(type)。
6. [major] valueField/angleField 接文本应是错误（运行期任何 QString 都 BadInput：PixelToPhysicalTool.cpp:58、FixtureTool.cpp:67）；检查放进 checkNode（持有者停用降级才生效）；nodeA/nodeB 空 / 不在 / 停用 / 类型未登记时跳过。
7. [major] 聚合对空列表与 NaN：缺键 NaN；有键空列表时个数 = 0，全部 / 最小 / 最大 = NaN；「全部在限内」遇 NaN 判不通过；最小 / 最大跳过 NaN，全 NaN 取 NaN；「个数」只数非 NaN（卡尺阵列 NaN 占位，CaliperArrayTool.cpp:26）。
8. [minor] 要改的是断言：TestAbi.cpp:12/:42、TestPluginHost.cpp:48、TestNodeRefCheck.cpp:176-177；NodeRefCheck.h:14 头注与 :53；CheckItem.h / Overlay.h / ICommAccess.h / ICalibView.h / abi CMakeLists「kAbiVersion 保持 2」改「不动」；ToolPluginAbi.h 版本史补 v3（顺带补 ParamSpec strFileFilter/bMultiKey 追加没升版的洞）；架构 spec §5.3/§5.7；SDK.md 注明 quartz_host.dll 与插件目录同版部署。
9. [minor] TestFieldDecl 可能空转：断言 PluginHost::records() 全部 bLoaded 或钉类型清单；实现 outputFields 的是 40 个（含条件）；再加 ok / branch / skipped / sourceText 必须是标量。
10. [minor] 条件源 ScalarOrIndexed 看元素类型：元素是 Map / List 的列表报 KindMismatch；文本列表配为真 / 为假报 GateTextTruth（ConditionTool.cpp:84-87 取出空串静默不放行）。
11. [minor] 运行期兜底实际只从 valueField/angleField 进来；像素转物理读锚点吞错（PixelToPhysicalTool.cpp:224）N>1 会静默退回画面中心（走不到，写一句）；判定「有 N 个值」另开一列；PLC 写取首在 :58。
12. [minor] P3 可推迟到 5b：新增输出字段不改布局、不用升版；5b 未定按实例隔离结果表，6 元组表示定死偏早。
- 核对无误：升版安全（PluginHost.cpp:91 比指纹在 :103 注册之前）；全仓无按位置聚合初始化 FieldDesc；相机插件独立版本；§1 各条属实；三份 readNumber 行为逐字相同（合并须删三处副本）；②语义不受影响。

## 算子与数据
### 列表字段逐个核对（实现 outputFields 的共 40 个，含 43条件）
- 通用 items / overlay：QVariantMap，无轴（07/08/20/43 既不声明也不写）。
- 02形状：rows/cols/angles/scores/scaleRows/scaleCols（Double）、templateNames（QString，单模板 N 个空串）= instance；每轮开头清（:1268），排序后同循环写（:1425），长度 = count；没找到 / 超时 / 异常为 {}。缺 clutterScores（:1399 已算）。
- 33灰度：rows/cols/angles/scores = instance；按 HALCON 返回顺序，没有 sortBy；清 :202 写 :226。
- 34形变：rows/cols（透视 w≈0 时 NaN，:36）/scores = instance，没有 angles；**hom 9 个 Double 只属于第 0 个实例、局部模式恒 {}（:349）= 无轴载荷**（整体标 instance 会标错）。
- 03卡尺：distances（边对模式长度 = count，单边模式 {}）建议轴 pair；profile / edgePos / edgeAmp（后两个同循环等长）无轴。
- 11浓淡：histogram 256 Double（开 outputHistogram 才写）无轴。
- 12拟合直线：profile / edgePos / edgeAmp 无轴，**每轮开头不清**（:59-68）。
- 14一维码：texts / types（count≥1 才写）/ grades（Double，评不出 NaN，**只在开了分级时写**，关着时 {} 而 texts 有 N 个）= code；gradeLabels / gradeDetail（最差那个码的分项，等长）不属于 code 轴。
- 15二维码：texts / grades（开分级且 count≥1 才写）= code；gradeLabels / gradeDetail 同上。
- 16OCR：lines（QString，长度 = lineCount）无轴。
- 26卡尺阵列：values / rows / cols（Double，没量到 NaN）= caliper；成功时长度 = 卡尺个数，退化 / BadInput / 异常为 {}；**count 是量到的个数 ≠ 列表长度**。
- 32划痕：lengths / widths（extractWidth 关时全 NaN）/ rows / cols = scratch；ROI 出图时 {} 且 count=NaN；**缺陷类列表：空 = 合格**（:47-49）；rows/cols 单位声明为空。
- 07PLC读：values（Double 1..64 个）声明 nType=Double + bMultiRow（:13-14），每轮开头不清；建议轴 reading。
- 结论：轴名按字段给不能按算子整体给；约定改成「同轴的列表要么等长、要么为空（这一轮没产出）」，否则 grades 只能不定轴。没有混类型的列表；没有 Int / Bool 元素的列表。
### 发现
- 2.1 PLC读.values 改真列表运行期 / 用例 / 配方都不坏（TestCommTools:122-196 只读 values；TestCondition:94-107 用「PLC读.values + 第几个值」，条件源接数值列表即可）。
- 2.2 新增 value：run 开头清 values={}、value={}（别写 NaN：PLC写遇 NaN 报量程，盖掉真因）；显示名「第 1 个读数」；fieldTypeText 列表档（FieldPicker.cpp:86 显示原始「QVariantList」）。
- 3.1 [major] 形变透视 / 描述符：base 用四角点最小二乘仿射只算第 0 个（:347-358），rows/cols 是单应投原点（:335-337）→ bases[i] 只近似；w≈0 时 NaN 进 VectorToHomMat2d 可能抛异常，逐实例后任何一个都会 → 逐实例 try/catch，坏的写 6 个 NaN。
- 3.2 形状 / 灰度的 bases 能精确算（形状每实例 hom_mat_2d 现成 :1387，多模板减第一份模板参考点 :1407-1420；灰度刚体 :236-238）；三个算子 base 只在找到时发。
- 3.3 序列化：ConvertToTuple 6 个数（行主序）↔ HHomMat2D(HTuple)（CalibTable.cpp:63 先例），BaseTransform.h 旁放一对 header-only 助手；bases 加进三处每轮预清（:1268 / :202 / :237）；单跑复用表时 base 删不掉，没找到时 base 残留而 bases 为空（5b 不能拿「表里有 base」当「找到了」）；threeParts 不转不缩分不出口径，加一件旋转的，用 AffineTransPoint2d 断言。
- 4.1 [major] 空列表：「个数」必须 = 0；全部 / 最小 / 最大对缺陷类（划痕空 = 合格）正相反——「划痕长度最大值 ≤ L」每个好件都 NG。
- 4.2 [major] NaN：全部 / 最小 / 最大有一个 NaN 就 NaN 判不合格并点名第几个；个数计全部；非数元素按 NaN 并记错；写明与卡尺阵列自带最小 / 最大（跳过 NaN、另判量到个数，CaliperArrayTool.cpp:250-275）口径不同。
- 4.3 最差元素定义：不限的一侧（±1e9）不参与；两侧都不限取最大；NaN 优先。限值总表 / 判定页对判定规则本就不生效（JudgeMath.cpp:42-43、LimitSheet.cpp:32-33），但 SPC 照收点（SpcStore.cpp:46-58）：「全部」的最差元素双峰、Cpk 无意义 → 文档写明 SPC 用最小 / 最大。
- 4.4 参与的聚合规则 ruleKValue 恒写 1 个元素（空集写 {NaN}），别与 ④「空列表 = 不参与」混；个数模式不读右侧；比值右侧 0 时逐元素 NaN。
- 4.5 「个数」理由站不住（匹配 count 是 Int、读码 count 是 Double 都能直接判；texts 本就被数值判据滤掉）；拾取器只列「元素是数值且定了轴」的列表（profile / edgePos / edgeAmp / histogram / hom / gradeDetail 不该进）；给 PLC读.values、卡尺.distances 定轴。
- 4.6 验收「角度（全部）全部在限内」违反本仓裁定：角度不许用线性上下限判（ToolHelpers.h:203）→ 改用分数的最小值。
- 5.1 运行期兜底路径核对无误（判定 :14-21 调用 :85-86；PLC写 :53-61 写前返回保原子；模板 :91-108；几何运算实际不可达；位置修正只 angleField :158、像素转物理只 valueField :217；三份读数函数逐字一致）。
- 5.2 像素转物理取锚点软读取（:225-227 吞进 strIgnore 退回画面中心）：助手返回三种结果，分清「多值」。
- 5.3 判定多值别塞「缺字段：」；按本件个数判会间歇失败，文案点名「X 是多值字段（本件 N 个）」；状态建议 ConfigError。
- 6.1 [major] 算子自己的判定也只看第 1 个：三个匹配的「分数」项与 ok 只判第 0 个（:1443-1448 / :247-252 / :371-376），形状第 2 个起画 Info 色（:1456）；一维码 / 二维码「期望码文 / 正则」只比第 1 个码（BarCodeTool.cpp:157/211/216、DataCodeTool.cpp:263-269）而个数与等级看全部。建议查找个数 > 1 时分数判最小、正则判全部码；§2.3「标量 = 第 1 个」也覆盖读码（按解码顺序）。
- 6.2 [major] numMatches=0（全部）漏判；形变描述符模式把 0 钳成 1（:288）；「最多找 N 个」文案 N=0 时要改。
- 6.3 位置修正洗掉多实例（漏报）；searchMode=full / alignByBase 关时误报（同内核评审 2/3）。
- 6.4 实例轴不全（形状缺 clutterScores、形变缺 angles）；没找到时灰度 / 形变 ok = 个数下限≤0，形状恒 false（:1350-1356）口径不一。
- 6.5 条件源接 items / overlay / bases 静默不放行 → 按元素类型拒绝；「第几个值」缺省 1 = 默认取第一个；嵌套列表预览为空串（FieldPicker.cpp:117-122）。
