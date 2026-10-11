# Q2d 取舍记录（Ruling）：条件的默认支、触发工位、群组（2026-10-11）

> 代码注释里的「Q2d-Tn」「Q2d 评审 …」在这里查。每条的格式：**做了什么 — 为什么 — 如果错了代价是什么**。
> 原文照抄自执行台账 `.superpowers/sdd/2026-10-11-q2d-merlic-edit/progress.md`（git 忽略，Q2d 收尾时删）。
> 设计 `docs/superpowers/specs/2026-10-11-quartz-q2d-merlic-edit-design.md`，计划 `docs/superpowers/plans/2026-10-11-q2d-merlic-edit.md`，ADR 0010。

## 1. 任务完成记录（提交区间与闸门）

- Task 1: complete (commits 698c736..b15a4ed, tests: TestFlowBranch 5/5（先红 4）；回归 -sf TestFlow* TestRecipe* TestSolution* TestLink* TestHostApi* TestCondSkip* TestAsmTrunk* → 332/332；全目标 0 警告)
- Task 2: complete (commits b15a4ed..d3a2e10, tests: TestCondElse 12/12（先红 9，2 条防天真实现）；变异 7/7 红；回归 -sf TestCond* TestFlowEngine* TestNodeRefCheck* TestInstance* TestStationRunner* TestHeadless* TestLocalFlowRunner* TestAsmEngine* TestAsmTrunk* TestNodeRunState* TestDisplayPack* → 173/173；0 警告)
- Task 3: complete (commits d3a2e10..56ca704, tests: TestNodeRefCheck Q2d-T3 3/3（先红 2）；回归 -sf TestNodeRef* TestCond* TestFlowEngine* TestFlow.cpp TestFlowBranch* TestInstance* TestNodeHealth* TestRecipeManager* TestFlowEdit* TestFlowCanvas* → 181/181；0 警告)
- Task 4: complete (commits 56ca704..c6ae7bd, tests: TestEdgeBranchCopies 6/6（全先红，各红在分支断言）；回归 -sf TestFlowDiff* TestLocalFlowRunner* TestLink* TestFlowClipboard* TestFlowCommands* TestFlowCanvas* TestFlowEdit* TestFlowReorder* TestEdgeBranch* TestToolFlow* TestToolConnect* TestToolWorkspace* → 196/196；0 警告；另查全仓按端点重建边的只有草稿 connect（新边），删中间节点不桥接边)
- Task 5: complete (commits c6ae7bd..d1bbcf5, tests: Q2d-T5 4/4（全先红：候选、种类、工作区两支、子进程 branch 场景）；回归 -sf TestTool* TestFlowCanvas* TestFlowEdit* TestFlowCommands* TestFlowClipboard* TestEdgeBranch* TestAsmUi* TestBvTemplateUi* → 129/129；0 警告)
- Task 6: complete (commits d1bbcf5..da8e473, tests: 出点 1 条 + TestToolFlowUi branch 场景界面段（先红：出点、默认页签、页签菜单增删）；截图 docs/superpowers/screenshots/2026-10-11-q2d-else-branch.png；回归 -sf TestTool* TestFlowCanvas* TestFlowEdit* TestFlowCommands* TestEdgeBranch* TestAsmUi* TestBvTemplateUi* TestCondElse* TestNodeRef* → 183/183；0 警告)
- Task 7: complete (commits da8e473..d2059cc, tests: TestStationTrigger 6/6（全先红；其中同件号那条在第一版实现上又红一次，见上条裁定）；回归 -sf TestStation* TestIo* TestLink* TestTrial* TestSolution* TestRecipe* TestHostApi* TestHeadless* TestLocalFlowRunner* TestCommTools* TestAsmAssembler* TestAsmEngine* TestTriggerWiring* TestFlowEdit* TestCondElse* TestNodeRef* → 397/397；0 警告)
- Task 8: complete (commits d2059cc..3ace907, tests: TestPropertyModel Q2d-T8 1 条 + TestToolFlowUi trigger 场景（先红）；TestStationTrigger 6/6（没填目标改口径）；回归 -sf TestTool* TestPropertyModel* TestPropertyPanel* TestFlowEdit* TestAsmUi* TestBvTemplateUi* TestNodeRef* TestStationTrigger* TestI18n* TestCatalog* → 146/146；i18n 6161/0/0；0 警告；全量检查点（T7 快照）2855/2855)
- Task 9: complete (commits 3ace907..39d099f, tests: TestFlowGroups 5/5（全先红）；回归 -sf TestFlowCanvas* TestFlowCommands* TestFlowEdit* TestFlowClipboard* TestSolution* TestRecipe* TestTool* TestFlowGroups* TestEdgeBranch* TestFlow.cpp TestFlowBranch* TestAsmUi* → 240/240；0 警告)
- Task 10: complete (commits 39d099f..613ad5f, tests: quartz_tests -tc=Q2d-T10* → 3/3 pass; 回归 -sf ToolFlow/FlowGroups/EditorKeys/ToolWorkspace/ToolConnect/FlowCanvas/FlowEdit/FlowBranch/CondElse/StationTrigger/I18n → 113/113)
- Task 11: complete (commits 613ad5f..d817c06, tests: quartz_tests -tc=Q2d-T1* → 4/4 pass；回归 128/128；全量 2868/2868)
- Task 12: complete (commits d817c06..702a456, tests: 全量两遍 2876/2876 ×2；全目标干净重建 0 警告；i18n check 0；节点健康 PASS)

## 2. 裁定（任务中与终审）

- Task 1: Ruling: TestRecipeDoc「写出一律写本程序的版本」三处断言改成「写内容要的最低版本」（方案无默认支写 1、配方写 kRecipeFormatVersion）— 设计 Q2d-R4 的直接后果，不是为过测而改 — 若错：老程序读新程序存的无默认支方案仍正常，代价只是版本号语义多一层
- Task 2: Ruling: 超时的门两支都按截止收尾（默认支判据用「不在放行集合」而不是「在关门集合」）— 设计 2.2 表原写「超时走条件支」，读引擎发现超时后整轮按截止收尾，若用关门集合判默认支会把默认支记成「不适用」误导排查；设计已改 — 若错：超时件的默认支节点显示「超时」而非「不适用」，无功能影响
- Task 2: Ruling: 区内基准接力 inheritOnMain 也改用 edgeLive，但逐个检测区里带默认支的组合没有专门用例 — 与 resolveNode 同一判据、同一函数；造逐个检测区要多实例匹配源，代价大 — 若错：区内节点继承到门前的基准（与 Q2d 前普通边的行为相同）
- Task 3: Ruling: 计划里的问题码 ElseFromNonCondition 不加 — 方案装载（Solution 校验）与引擎实例化都走 Flow::validate，已拒非条件连出的默认支（T1）；编辑器不会造这种边，体检再报一遍是重复 — 若错：手改坏的文件在装载时报错（不进体检面板）
- Task 3: Ruling: 连出默认支的门不算孤门（不提醒条件支上的判定 / 发送收不到数据），默认支上的输出也不提醒 — 默认支就是写明了的「不放行的件走这里」；现场若在默认支上没放输出，那是有意的分流 — 若错：漏一条提醒，运行照常
- Task 4: Ruling: 计划把 connect 的分支参数放进 FlowCanvasModel::connect，改成另加 setEdgeBranch + ConnectCommand::setBranch + SetEdgeBranchCommand — connect 已有 4 个参数、调用点多，加尾参易错；「改挂」本来就要一个原位改标记的命令（下标不动，首前驱不变）— 若错：调用方多写一行 setBranch
- Task 5: Ruling: 编辑器写入口的用例放进 TestToolFlowUi 的子进程场景 branch，不另建 TestFlowEditBranch.cpp — FlowEditController 要部件（画布、工具栏），只能在带 QApplication 的子进程里构造，现有台架 ToolUiRig 现成 — 若错：无，只是文件位置
- Task 6: Ruling: 计划写的「试跑一帧条件不成立 → 默认支那头跑了」不在界面场景里跑 — 试跑走 LocalFlowRunner → FlowEngine，默认支语义由 T2 的引擎用例逐条钉住、试跑重建由 T4 的拓扑键用例钉住；界面场景造真图试跑要相机 / 图集，代价大、多测的只是同一段引擎 — 若错：界面到试跑之间若另有一处丢 branch 会漏（T4 已查全仓按端点重建边只有新连线）
- Task 7: Ruling: 触发工位不进 isOutputType（设计 §3.1 原写「isOutputType 认它」）— isOutputType 的唯一作用是「前驱全不适用时只要没被关着的门支配就照跑」，那是给 PLC 写 / 发送结果送出本件结论用的；触发别的工位不是送结论，各支全没走时照样去触发会凭空多跑一件。分支里的触发工位本来就只在那一支走时才跑（普通节点的取活规则） — 若错：落空 / 各支全关的件不会触发下游工位（与普通工步一致）
- Task 7: Ruling: 设计说「装配器注入一个包住通道池的适配器」，改成每个工位一个，并给 StationRunner 加 currentPartNo — 件号只在帧上（帧是几个工位共享的只读对象）或软触发挂在运行器里，RunContext 不带件号（ABI 冻结），算子从帧上只拿得到 0，目标工位的记录对不上件号（先红的那条就红在这里）；适配器要知道调用方是谁 — 若错：多几个小对象
- Task 7: Ruling: 方案检查放在 Solution（replaceFlow / setParam / setParams 预演、SolutionAssembler::build、bindingProblem），不进编辑期体检 NodeRefCheck — 体检只看一条流程，目标在不在、是不是软触发、成环都要整张工位表；预演「只拦这次改动带进来的新问题」，方案原有的问题（手改坏的文件）不挡别的修改 — 若错：坏文件装配时整体拒，界面里改其它工位照常
- Task 7: Ruling: 目标不能是装配工位或它的拍照位置（extra 带 assembly / assemblyOwner）— 它们由装配触发中枢按工步触发，外面插一脚会搅乱节拍；设计没写，补上 — 若错：要从检测工位触发装配得另开口子
- Task 8: Ruling: 改 T7 的口径——没填目标不算方案级错误，改成体检提醒（TriggerTargetEmpty，Warning）— T8 界面场景先红时发现：刚从工具库插进来的触发工位目标是空的，方案检查把它当错误 → 应用被拒 → 草稿一直脏 → 换工位弹「未应用」模态框（子进程挂到超时）。提醒级不进提交闸；跑到它报配置错 — 若错：现场忘填目标时只在体检与运行里看到，不挡应用
- Task 8: Ruling: 工具库把触发工位放在「逻辑」类（设计写「输出」类）— 它管的是流程什么时候跑，和条件同类；「输出」类是把结论送出去的 PLC 写 / 发送结果 — 若错：换一个类别名
- Task 8: Ruling: Q2d 至此的 47 条新串在 T8 就译了（计划放 T12）— TestI18n 要求工具目录的每个显示名都有英文，不译这条用例就红 — 若错：无
- Task 10: Ruling: canGroup 的凸改按已有群组收起后的图算（T9 只看原图，两个各自凸的群组可能互为上下游、收起来成环）——TestFlowGroups 补一条先红；收起来仍成环的（编辑后弄得不凸了）显示时照原样画成员 — 错了的代价：一种罕见编辑之后群组暂时不收
- Task 10: Ruling: sanitizeGroups 不接进方案读入；显示（collapseGroups）与编辑（FlowEditController::draftGroupsFlow）都按修好的群组算，下一次群组编辑顺手把坏条目清出文件 — 错了的代价：手改坏的群组条目在文件里多留一阵
- Task 10: Ruling: 「运行没重建」改数 topologyApplied（结构同步）而不是 setApplyTopology 钩子——产线停着时钩子根本不调，数它是空断言；计划写『选三个』，用例选两个（同一条路） — 错了的代价：无
- Task 10: Ruling: F2 改群组名弹 QInputDialog（子进程用例走 renameGroup 同一条函数，不走模态框）；点群组框 = 画布选第一个成员、视图按成员认回群组框 — 错了的代价：属性面板显示的是第一个成员
- Task 11: Ruling: 群组露哪些参数照 MERLIC「连到组外的 + 组合前露出来的」——Quartz 没有 MVApp 参数，「组合前露出来的」取成员工作区本来露着的常用数值（常用 3 个 + 「+」加的）；连接器读组外或标黄才露，可选的空引用不露；露不露按现状现算（不在组合那一刻定死）——断开最后一个组外源的点名列表随之不露（单值引用用「连接自…」直接改接即可） — 错了的代价：成员多时参数页签多、要横向滚
- Task 11: Ruling: 群组的改接候选另加一道——参数侧不列群组下游、结果侧不列群组上游（否则连上就让组外工具夹在成员中间，群组收不起来）；触发卡片只读（不能加也不能在群组上断开），要改先取消组合 — 错了的代价：在群组上断不了触发
- Task 11: Ruling: 点群组 / 组合之后画布选「拓扑序最后一个有图的成员」（吃图或出图），属性面板与预览跟它走；工作区按工具流程的选中出群组模型，出之前先把视图选中对齐画布 — 错了的代价：属性面板显示的是那个成员
- Task 11: Ruling: 顺带修 Q2b 两个隐患（群组截图照出来的、先红后绿）：tabWidgetFor 取没藏起来的同名页签；rebuild 量各排高度前先 show 新页签 — 错了的代价：无（行为只更对）
- Final: Ruling: 评审 A「不予评判」——界面副本归评审 B；锁着的工具不进群组做在 groupCheck（画布概念）照旧；停用且带默认支的条件不进落空分组照 ④-o；validate 没有通用重边检查（既有口径，编辑器拒重连）；设计 §3.1 / §3.3 被 T7 / T8 裁定改掉的两条照旧；TrialCommAccess::triggerStation 无 pDryRun 防御（无行为差异）；没填目标每件报配置错（提醒级，T8）；译文与文档措辞（闸门另跑）——以上都站得住：改它们不改变使用者得到的东西 — 代价：无
- Final: Ruling: 评审 B「不予评判」——引擎侧归评审 A；群组改动不进审计（版面同步本来不记审计，群组不影响运行）；群组复制粘贴 / 套群组 / 加进已有群组 / 装配工位组合（规格 §1 不做）；临时右键菜单用 setShortcut（沿用 Q2b 写法）；category() 口径（见 A-M5 延后）；译文质量与闸门（另跑）；collapseGroups 每次重算（百节点以内）——都站得住 — 代价：无
- Final: Ruling: 评审 B 对 T11「成员的常用数值一律露出」部分不同意（建议只露「+」加过的）——维持：Quartz 没有 MVApp 参数，「+」只能加常用三个以外的数值，卡尺这类只有两个常用数值的工具在群组里就一个都改不了，每调一个阈值都得先取消组合；页签一长条可横向滚、名字带工具名 — 代价：成员多时参数行要滚
- Final: Ruling: 评审 B 建议群组上放开「断开触发」——维持只读：群组的触发卡片是去重后的「至少有一条」，断开哪一条说不清；要改先取消组合（MERLIC 也不能在群组上加触发） — 代价：断一条触发要先取消组合
- Final: Ruling: B-M1 默认支出点改到底边左侧 1/4（规格 §2.5 写与门线同走 3/4）——MERLIC 的分支触发器在面板左下、一个条件两支都连着时源端分得开，T6 用例钉住 — 代价：与规格原文不符（此条即记录）

## 3. 整分支评审：定级与修正

- Final: 定级（按对使用者的效果，两份报告原文 review-report-A-engine.md / review-report-B-ui.md）：严重 A-C1（目标忙时输家的软触发盖掉赢家正在等的件号与截止——记录件号错位、等帧永不超时）、B-C1（上移 / 下移把默认支静默变成条件支，撤销也回不来）；重要 A-I1（「只拦新问题」按第一条文案比，已有问题时新成环放进方案、无关改名被拒）、A-I2（触发目标与调用方共用相机：二次拍照、调用方下一件拿陈帧）、B-I1（收不起来的群组没有取消组合的出口）、B-I2（双击群组框清空选中）、B-I3（多选按 Del 只删单选那一个）、B-I4（插入 / 粘贴的新节点名不避群组名，群组被静默解散）、B-I5（默认支卡片双击不切换）；由次要升重要：A-M1（汇合读默认支的体检说明写反——把人往错的方向引）、B-M3（群组工作区的 × 提示写「删除这个工具」，实际删全部成员）、A-M6 之「触发工位在默认支上、条件放行时不触发」（计划 T7 列了、没写——Review Focus 1 的一条）；另补 B-M9① 群组工作区最小宽度不随页签数涨的守卫断言。
- Final: fixed A-C1 软触发输家改写件号与截止 — TestStationTrigger「Q2d 评审 A-C1」RED（超时记录件号 42）→ GREEN；softTrigger 判忙写值置位整段进请求锁（48c5f7e）
- Final: fixed A-I1 触发问题只比第一条文案 — TestStationTrigger「Q2d 评审 A-I1」RED（新成环放进方案、改名被拒）→ GREEN；全部问题 + 身份键（不含节点名）+ 强连通分量（48c5f7e）
- Final: fixed A-I2 触发目标共用相机 — TestStationTrigger「Q2d 评审 A-I2」RED（没提示）→ GREEN；方案检查拒共用相机，改目标预演同样拒（48c5f7e）
- Final: fixed A-M1（升重要）汇合读默认支的说明写反 — TestNodeRefCheck「Q2d 评审 A-M1」RED → GREEN（48c5f7e）
- Final: fixed A-M6（升重要，计划 T7 漏写的用例）触发工位在默认支上、放行时不触发 — TestStationTrigger「Q2d 评审 A-M6」补测，一跑就绿（引擎行为本来对）（48c5f7e）
- Final: fixed B-C1 上移 / 下移把默认支变成条件支 — TestFlowReorder「Q2d 评审 B-C1」与 TestEdgeBranchCopies 两条 RED → GREEN；边计划带整条边、新边继承分支、换边命令现取旧边、退回路径带分支（702a456）
- Final: fixed B-I1 收不起来的群组拆不掉 — TestToolFlowUi 场景 group「Ctrl+U on a member ungroups the broken group」RED → GREEN；几何报出成员、虚线提示、右键与 Ctrl+U 出口（702a456）
- Final: fixed B-I2 双击群组框清空选中 — 场景 group「double-clicking a group keeps the selection」RED → GREEN（702a456）
- Final: fixed B-I3 多选 Del 只删一个 — 场景 group「Del deletes the multi-selection」RED → GREEN；deleteNodes 一个宏、右键「删除选中的 N 个」、多选 F2 不改名（702a456）
- Final: fixed B-I4 新工具名撞群组名 — 场景 group「the new tool gets another name / the group survives the insert」RED → GREEN；addNode 去重算群组名（702a456）
- Final: fixed B-I5 默认支卡片双击不切换 — 场景 branch「double-clicking a default-branch card switches to it」RED → GREEN（702a456）
- Final: fixed B-M3（升重要）群组 × 提示写「删除这个工具」 — 场景 groupws「the delete button says it deletes the group」RED → GREEN（702a456）；B-M9① 最小宽度守卫一跑就绿（没有缺陷，只钉住）

## 4. 延后的次要项（没修，留给后面的 Q 或现场）

- Final: minor (deferred): A-M2 老从机在换型宽限窗内按条件支跑带默认支的流程（同 enabled 进指纹那次的主从同版本政策；要堵严让 PushFlowMsg 带格式版本）
- Final: minor (deferred): A-M3 registerBuiltinFlowTools 头文件说「同名被占返回假」、实现是已登记就返回真（插件登记同名 TriggerStation 时内置版静默让位）
- Final: minor (deferred): A-M4 abi/ICommAccess.h 为缺省实现的一句翻译拉进 QCoreApplication
- Final: minor (deferred): A-M5 TriggerStationTool::category() 返回「输出」，工具库与裁定是「逻辑」
- Final: minor (deferred): A-M6 其余测试缺口——逐个检测区内带默认支（T2 裁定已承认）
- Final: minor (deferred): 评审 A 建议 3——工位被删 / 改名后触发目标悬空，编辑期体检不挂在节点上，要到装配才拒（体检要接方案级工位表）；建议 5——共用相机的根治（软触发工位只认领上膛之后的帧）记 StationRunner 线
- Final: minor (deferred): B-M2 目标工位下拉列出装配工位 / 非软触发 / 会成环的工位（选了由方案预演拒并说原因）
- Final: minor (deferred): B-M4 DisconnectCommand::redo 按下标读边（严格后进先出下一致）
- Final: minor (deferred): B-M5 Ctrl+点把多选减到只剩一个时，高亮与工作区显示的不是同一个（下次重排才清）
- Final: minor (deferred): B-M6 同一对收起端点有多条原边时只取第一条的种类
- Final: minor (deferred): B-M7 PropertyModel 里 row.tier = Field 是冗余覆盖
- Final: minor (deferred): B-M8 群组工作区输入触发页签还露着「+」（点开只有一条灰项）
- Final: minor (deferred): B-M9③ 「由…触发」那行没测删掉 / 改目标之后消失；评审 B 的建议——属性面板顶上写「属于群组「X」」、多选不足两个时 Ctrl+G 说一句、插入菜单写明「插到群组之后」
- Final: minor (deferred): 群组建成之后，别处的编辑（属性面板、普通工具工作区加触发等）仍可能让它不凸——收不起来时照原样画成员，B-I1 修的是出口，不是拦截
- Final: minor (deferred): B-I4 附带的 RenameNodeCommand::undo 被群组名挡住时静默吞错——要先给节点改名、再把群组起成它的旧名、再撤销改名才碰得到；修要让撤销绕过群组名检查或连群组一起改，代价大于收益

## 附：整分支评审报告原文（引擎、数据与触发工位）

### Q2d 引擎 / 数据 / 触发工位 评审报告（范围 `023159f..e725a03`，评审 A，fable，10-11 14:55 交回）

审阅按五遍读：① 数据与格式版本（Flow / FileFormat / RecipeDoc / FlowDiff）、② 引擎与体检（FlowEngine 全文 + NodeRefCheck 相关段）、③ 触发工位（TriggerStationTool / Solution 检查 / StationRunner / SolutionAssembler / TrialComm / LinkConfig）、④ 群组数据侧（FlowGroups + Solution::replaceLayout）、⑤ 七个测试文件与主从推送链路（LinkAssembler / SlaveAgent）。没有构建、没有跑测试、没有动工作树。

#### 做得好的地方

1. **取活判据只有一处**。`FlowRun::edgeLive`（`FlowEngine.cpp:610-614`）同时服务首个活前驱、OR 汇合、区内基准接力 `inheritOnMain` 和不适用原因 `deadCauseVia`，四处原先各写一遍 `!dead && !closed` 的地方全部收口，默认支语义不会在某一处漏改。
2. **拆门支配点在数学上站得住**。没有默认支时，「G ∈ Dom(O) ⟺ G·条件 ∈ Dom(O)」成立（每条出边都经过 G·条件），而 `lstStrict` 里 G·条件紧跟在 G 之后（`FlowEngine.cpp:225-232`），第一个命中的支配点与原来相同、措辞相同——「没有默认支的流程逐条不变」这条硬门槛我按代码推了一遍，成立。
3. **`TestCondElse` 把设计表 2.2 六行逐条钉住**，并且两条最要紧的（只挂默认支的 PLC 写在放行时不跑；if / else 汇合后的输出两种情况都跑，含「两支都因更下游的门没走」）都有，外加两层嵌套、落空、首个活前驱、单跑播种。
4. **老文件逐字节不变有真断言**：`TestFlowBranch` 查边对象 `keys() == {from, to}`；指纹用例查 `branch:""` 与没有键同指纹；格式版本按需写的三条（方案 2 / 方案 1 / 配方 1）都有。
5. **`Flow::validate` 三道新闸**（认不出的分支名、非条件连出默认支、同一对既条件支又默认支）把「手改坏的文件静默反着跑」堵在装载前。
6. **触发工位的生命周期考虑周到**：按名字现查、不缓存工位指针；`m_vecStationComm` 声明在通道池之后、工位容器之前，`resetContainers` 排在工位之后清；`build()` 的触发检查放在拆旧工位之前（拒了什么都不动）。试跑替身绝不真触发，主从 master-only 表加了它。
7. **体检修掉了一个老漏报**：if / else 汇合后读某一支的数据，原来门本体同时支配两条来路、不报，运行时每件配置错；现在按出口点判，`TestNodeRefCheck` 新用例钉住。
8. 群组纯函数小而清楚；T10 把凸性改按已有群组收起后的图算，并补了「两个各自凸的群组互为上下游」的用例。

#### 问题

##### 严重（必须修）

**A-C1 目标忙时的第二次软触发会改写目标工位正在等的那一件的件号与等帧截止**
`src/01视觉内核/StationRunner.cpp:206-211`（`softTrigger`）、`:448-453`（`runOne`）、`:535`（`publishTimeout`）

`softTrigger` 先 `m_nWaitDeadlineUs.store` 与 `m_nPendingPartNo.store`，再 `compare_exchange` 抢等帧位。目标工位 B 正在等第 41 件的帧（`m_bWaitingFrame == true`）时，A 的触发工位按 42 调 `softTrigger(42)`：抢位失败、正确返回假、A 节点记 Failed——但 B 的 `m_nPendingPartNo` 已被盖成 42。B 的帧随后到达，`runOne` 里 `exchange(0)` 取到 42，软触发工位的帧上没有件号，`rec.nPartNo` 就是 42：**B 为第 41 件出的记录标成了第 42 件**；B 等帧超时那条路 `publishTimeout`（:535）同样取到 42。代码里的注释「抢位失败的一方白写了一个件号，无害：赢家紧接着会用自己的值覆盖掉」只对「输家先写、赢家后写」那种交错成立，这里是赢家先抢到位、输家后写，正好相反。

另一个副作用：输家也把 `m_nWaitDeadlineUs` 往后推了一个超时周期，`loopOnce`（:343）每拍都重读它——A 每件都来触发一次（节拍 < B 的触发超时）而 B 的相机不出帧时，B 的等帧**永远不超时**、永远不出记录，操作员只看到 A 每件「没有收下」。

对使用者的效果：追溯记录里 B 的第 41 件写着第 42 件的号，第 41 件消失；这是无声的数据错位，而且恰好发生在设计里点名的「目标忙」场景。根因在 Q2d 之前的代码，但 Q2d 之前一个工位只有 PLC / IO 一个触发来源、碰撞罕见，Q2d 让「A 每件都去触发 B」成为设计内的常态，所以归在本段修。

怎么修：抢位成功之后再写件号（`runOne` / `publishTimeout` 只在收到帧 / 过截止之后才读它，都在抢位之后），截止时间同理；或者把「抢位 + 写件号」整段放进 `m_reqMutex`（`requestRun` 已经是这么做的，`claimFrame` 在同一把锁里认领）。配套用例：`TestStationTrigger.cpp:142-167` 的「目标没收下」只测了 **B 停了** 这种忙法，没有测 **B 正在等帧** 这种真正的忙——要补：让 B 的相机不出帧（或触发函数挂住），A 按 42 触发失败，再放帧，断言 B 的记录件号仍是 41、A 的节点 Failed。

##### 重要（应当修）

**A-I1 「只拦这次改动带进来的新问题」按「第一条问题的文本」比较，已有一个问题时新成环会被放进方案**
`src/01视觉内核/Solution.cpp:394-403`（`replaceFlow` 预演）、`:661-675`（`triggerParamsAcceptable`）、`:589-651`（`stationTriggerProblemOf` 只返回第一处）

`stationTriggerProblemOf` 碰到第一处问题就返回。方案里工位 A 的触发工位目标填错（既有问题 P1），用户再把 B 改成触发 C、C 改成触发 B：预演前后返回的都是 P1（A 排在前面），`strAfter == strBefore`，成环就这样落进了方案。装配时 `build()` 仍会拒（先报 P1，用户修完 P1 再报成环），所以产线不会真跑成环，但「改流程时就拒」这条承诺在这种情形下不成立，用户要修两轮才知道真因。反过来，仅仅给那个目标填错的触发节点改名，问题文本从「「触发」」变成「「触发2」」，前后不等，改名被拒，报的却是目标不在方案里——与改名无关的错误拦住了无关的编辑。

怎么修：让 `stationTriggerProblemOf` 返回**全部**问题（`QStringList`，键用「工位/节点 + 问题类型」而不是整句文案），预演时判「改后 − 改前」非空才拒；`build()` / `bindingProblem()` 照旧报第一条。补一条「已有问题 + 新成环」的用例。

**A-I2 触发目标与调用方共用相机时，目标会二次触发相机，调用方随后用陈帧检一件**
`src/01视觉内核/Solution.cpp:589-651`（没有共用相机的检查）、`src/10应用/SolutionAssembler.cpp:720`（帧扇出给每个消费工位）、`src/01视觉内核/StationRunner.cpp:325-332、:362-385`（软触发工位不等帧时不弹队列；`claimFrame` 的陈帧判定只对按请求跑的有效）

A、B 同用一台相机（既有 I6 只要求触发模式一致，两个软触发工位共用是允许的）。A 收到 PLC 软触发、相机出帧 F1 扇到 A、B 两个队列，A 跑到触发工位 → B 抢位成功 → B 的触发函数**再打一次相机** → F2 扇到 A、B 队列。B 弹的是队列最旧的 F1（可能正是要的），而 A 不等帧时不弹队列，F2 留在 A 的队列里；A 的下一件 PLC 触发 → 相机出 F3 → A 弹到的是 F2——**上一件的图**，从此永远慢一帧，画面与件号错位、判定无声地错。这条陈帧路径在 Q2d 之前就存在（两个独立软触发工位共用一台相机），但「让 A 跑完去触发 B 再检一遍」正是 MERLIC 用户会用「触发工位」做的事，方案检查对这种配置一声不吭。

怎么修：最少在 `stationTriggerProblemOf` 里拒绝「目标工位的 cameras 与调用方有交集」（按 `StationDef::lstCameras` 查一次交集即可，措辞说清「两个工位共用相机 X，触发会二次拍照」）；根治是软触发工位只认领上膛之后到的帧（把 `claimFrame` 的陈帧判定扩到普通软触发），那是 StationRunner 线的事，可另开。

##### 次要（可以不修）

**A-M1 汇合读默认支的体检文案说反了**
`src/01视觉内核/NodeRefCheck.cpp:893-896`：`bElse` 为真时仍写「「%2」不放行时读不到」，默认支那头是**放行时**读不到。错误本身报对了节点、修法也对，只是解释反了。按 `bElse` 分两句即可。

**A-M2 老从机收到带默认支的流程，在换型宽限窗内按条件支跑**
`src/05主从/SlaveAgent.cpp:99-102`、`src/10应用/LinkAssembler.cpp:509-518`：推流程后主机给 ~20 s（40 次心跳）宽限不判指纹；老从机 `Flow::fromJson` 忽略 `branch`，这段时间里按反的语义跑（记录因指纹不符被丢弃，从机又不能跑 PLC / 发送，所以不出结论），之后停线闸才响。与 `enabled` 键进指纹那次是同一政策（主从同版本升级），我不反对；若想堵严，`PushFlowMsg` 带上 `requiredFormatVersion(flow)`、老从机解析时拒绝即可。

**A-M3 `registerBuiltinFlowTools` 头文件契约与实现不符**
`src/01视觉内核/BuiltinTools.h:13` 写「类型名已被占（插件里有同名）返回假并说明」，`BuiltinTools.cpp:12` 实际是 `registry.has()` 就返回真——插件若登记了同名 `TriggerStation`，内置版静默让位，组合根不会知道。二选一改成一致（我倾向查「已登记的是不是本类」，否则返回假）。

**A-M4 ABI 头里拉进 `QCoreApplication`**
`src/01视觉内核/abi/ICommAccess.h:3`：只为缺省实现的一句翻译。abi 头是插件也包含的最小集合，这一句可以用 `QT_TRANSLATE_NOOP` 留原文、由调用方翻译，或直接放一句不翻译的内部错误（只有裸宿主才会碰到）。

**A-M5 算子自报的分类与界面裁定不一致**
`src/01视觉内核/TriggerStationTool.cpp:15` `category()` 返回「输出」，T8 裁定工具库把它放「逻辑」类，T7 裁定它不进 `isOutputType`。三处口径对齐成一个（改成「逻辑」），免得将来谁按 `category()` 分组时又跑回「输出」。

**A-M6 测试缺口（我的范围内）**
- 触发工位放在默认支 / 没走的支上时不触发（计划 T7 列了，`TestStationTrigger.cpp` 里没有）；
- 逐个检测区内带默认支（Ruling T2 已承认）；
- A-I1 的「已有问题 + 新问题」；A-C1 的「真忙」；A-I2 的共用相机。

#### 不予评判（Declined to judge）

- 剪贴板 / 撤销 / 工具流程画法 / 工作区两支页签与群组面板——另一位评审负责界面副本。
- 群组「锁着的节点不能进群组」做在 `FlowEditController::groupCheck`（界面）而不是 `canGroup` 纯函数：锁是画布概念（`nodeLockReasonOf`），放界面层说得通，不按计划字面扣分。
- 停用且带默认支的条件不进落空分组、兄弟门仍可能判落空：与既有裁定 ④-o「停用的不进分组」一致，没有新证据推翻。
- 设计 §2.1 写「同一对 (from, to) 只能有一条边（已有）」，`Flow::validate` 实际没有通用重边检查（编辑器拒绝重连），本段只加了「条件支 + 默认支同对」的检查：既有口径，不评。
- 设计 §3.1「isOutputType 认它」「工具库输出类」、§3.3「体检对同样的问题报在节点上」被 T7 / T8 裁定改掉：我同意前两条的理由（触发不是送结论；要整张工位表）；第三条见下面建议 3。
- `TrialCommAccess::triggerStation` 没有兄弟函数那道 `m_plan.pDryRun` 防御：无行为差异。
- 没填目标的触发工位运行时每件报配置错（T8 裁定为提醒级而非方案错误）：体检面板有提醒，效果可接受。
- 译文、`CONTEXT.md` 术语、ADR 文档措辞。

#### 建议

1. A-C1 的修法建议落在 `softTrigger` 一处，不要动 `runOne` 的「帧上有号以帧为准」；修完把「真忙」用例补进 `TestStationTrigger`。
2. A-I1 改成返回问题列表后，`bindingProblem()` 的设备窗口也能一次把全部触发问题列出来。
3. 设计 §3.3 原本要体检把目标不在 / 不是软触发 / 成环报在节点上，裁定后只剩 `TriggerTargetEmpty`：下拉选不到不存在的工位，但工位被改名 / 删除后目标悬空，面板不提示、`replaceFlow` 按「既有问题」放行、要到装配才拒。建议体检接受一个可选的「方案级问题表」把这几条挂回节点（或至少在改名 / 删工位的入口同步改目标）。我没有找到 `Solution` 里的工位改名入口，请核一下现有的工位改名路径是否更新触发目标。
4. T12 在 `progress.md` 里没有 `complete` 行，`DEVLOG` 的 T12 条目没有闸门数字（全目标 0 警告、全量两遍、i18n、节点健康）。合并前把这一轮的闸门结果补进台账。
5. 共用相机的根治（软触发工位只认领上膛之后的帧）值得记成 StationRunner 线的一张票，不只为触发工位。

#### 结论

**能否合并？修完能。** 引擎、数据、体检这三块的语义与回归保护是扎实的，可以合；触发工位要先修 A-C1（目标忙时改写件号与截止——设计点名的场景里出无声的记录错位）和 A-I1（「只拦新问题」在已有问题时失效），A-I2 至少补一条共用相机的拒绝；三条都有明确的修法和先红后绿的用例可写。

## 附：整分支评审报告原文（界面：工具流程、工作区与群组）

### Q2d 界面评审报告（范围 `023159f..e725a03`，评审 B，fable，10-11 14:56 交回）

##### 评审范围与方法

按 `git diff 023159f e725a03` 逐文件读了指定的界面路径（ToolFlowGeometry / ToolFlowView / ToolWorkspace / ToolWorkspaceRows / ToolConnect / FlowEditController / FlowCanvasModel / FlowCommands / FlowClipboard / FlowCanvas / EditorKeys / PropertyModel / ToolCatalog）与 6 个测试文件；另读了改动所调用的现有代码（`FlowReorder.cpp`、`FlowCanvas::deleteNode / selectNode / onSelectionChanged / promptRename`、`applyTopology`、`refreshFlowList`、`Solution::replaceLayout`、`FlowGroups.cpp`、`LinkConfig::flowFingerprint` 是否读 extra）和三张截图。未改动工作树、未构建、未跑测试。分两遍看：第一遍按文件，第二遍按计划的 Review Focus 2 / 5 顺着调用链追。

---

##### 做得好的地方

- **默认支的副本基本全线带上**：`DisconnectCommand` 存整条边（`FlowCommands.cpp:118`）、`ConnectCommand::setBranch`、剪贴板编解码、`ReplaceEdgeCommand` 本来就存整条 `FlowEdge`；`TestEdgeBranchCopies` 六条全先红，针对性强。
- **原位改挂**（`SetEdgeBranchCommand`）不动边的下标，首前驱不变——这是比「删一条再加一条」更对的做法，撤销也只还原标记。
- **只改群组走版面同步**：`structureDirty` 摘 `groups`、`Solution::replaceLayout` 连群组一起抄，`scenarioGroup` 用 `topologyApplied` 计数钉住「不重建运行」；主从指纹本来就丢 `extra`（`LinkConfig.cpp:291`），群组不会让停线闸误响。
- **收起群组**的 `contractedAcyclic` 逐群组试收、收成环的照原样画，边种类按原边（`mapKind`），用例覆盖「组内边不画、组外边到群组框、种类照旧」。
- **生命周期卫生**做得细：`groupSelection / ungroupSelected / activateIncomingTrigger` 都先拷再发；`clearRow` 走 `deleteLater`；顺手修的 `tabWidgetFor` 取未藏的同名页签、重建后先 `show()` 再量高——两处都是真缺陷，且有用例。
- 「由…触发」那行用 `Ignored` 横向策略 + 折行，工位名再长也不撑无边框全屏窗。
- 台账裁定写得清楚（含「若错代价」），便于评审取舍。

---

##### 问题

###### 严重（必须修）

**B-C1　`FlowReorder.cpp:32-37, 51, 64`——「上移 / 下移」会把默认支静默变成条件支（语义反过来）**

`planSwapInChain` 只在 A、B **本身**是条件时拒绝；条件作为被越过节点的**前驱**（`lstIn`）时不拒。流程 `条件 →(默认) A → B`，在工具流程右键或流程清单上对 A 点「下移」（或对 B 点「上移」）：`vecRemove` 记 `{条件, A}`、`vecAdd` 记 `{条件, B}`，两者都是只有端点的裸 `FlowEdge`，经 `ReplaceEdgeCommand` 原位换成 **不带 branch** 的 `条件 → B`。结果：原本「条件不成立才跑」的 A、B 变成「条件成立才跑」，不报错、方案能装能跑；而且撤销时 `m_edgeOld` 也是裸对，撤回来仍是条件支。这正是计划 Review Focus 2 点名的那种事故，T4 的「全仓查按端点重建边」漏了这一处（spec §2.4 写「FlowReorder 涉及条件一律拒」是误判）。`TestFlowReorder.cpp:40` 只测了 A 本身是条件。

修法（二选一，都要先红后绿）：① `vecRemove` 从 `flow.edges` 取整条边，`vecAdd` 的 `P*→B` 继承 `P*→A` 的 `strBranch`（换位后语义不变，更符合用户预期）；② 至少把 `lstIn` / `lstOut` 里出现条件节点也纳入拒绝（与注释里「换位牵涉条件节点一律拒绝」的口径一致）。补用例：`条件 →(默认) A → B`，下移 A 后 `条件 → B` 仍是 `else`，撤销回来仍是 `else`。

###### 重要（应当修）

**B-I1　`FlowEditController.cpp:1682`（`groupCheck`）+ `ToolFlowView.cpp:581, 588`——群组一旦不凸，就再也取消不了组合**

收起成环的群组按裁定「照原样画成员」，但 `isGroup()` 只认 `m_collapsed.mapGroupMembers`（已收起的），于是没有群组框可右键，`ungroupSelected()` 也返回假；而这些成员再选去组合时 `canGroup` 回答「已在群组「X」里：要改先取消组合」——可是没有任何界面路径能取消。走到这一步并不难：成员在工具流程里点不到，但在**右栏属性面板**改一个成员的引用参数（例如把组外、且位于另一成员下游的工具加进「参与节点」），群组就不凸了。修法：成员的右键菜单（以及 Ctrl+U 时选中的是某群组成员）在 `groupOf(member)` 非空时给「取消组合「X」」；或者在收不起时在成员框上画一个「群组已失效」标记并给出口。

**B-I2　`FlowEditController.cpp:332` + `FlowCanvas::selectNode`——双击群组框会把选中整个清空**

`nodeDoubleClicked(群组名)` 直连 `onNodeCardActivated`，它先 `m_pCanvas->selectNode("组合")`；画布没有这个名字，按既定规则「找不到一律只清选中」→ `nodeSelected("")` → 属性面板空、视图取消高亮、工作区回到「先选一个工具」。用户最自然的「双击打开群组」手势得到的是一片空白。修法：双击处理前先 `groupFocusMember()` 换成成员（同 `nodeClicked` 那条 329 行的做法），或群组框上的双击直接忽略。

**B-I3　`ToolFlowView.cpp:129`——多选着按 Del，只删单选的那一个**

`toggleMulti` 不改 `m_strSelected`，三个工具高亮时 `keyPressEvent` 的 Del 仍发 `deleteRequested(m_strSelected)`：用户看见三个选中，按一下 Del 只少一个（而且是哪个取决于最初那一下点的谁）。画布那边早就有「删除 %1 项」的多选删除宏，用户会按同一预期来。修法：`m_lstMulti.size() >= 2` 时要么逐个发 `deleteRequested` 并由编辑器合成一个宏，要么明确忽略 Del 并在顶栏说「多选只能组合」。F2 同理（现在改的是单选那个的名）。

**B-I4　`FlowCanvasModel.cpp:261`（`addNode` 去重）/ `FlowClipboard.cpp` 粘贴命名——新节点名不避群组名，群组会被 `sanitizeGroups` 静默解散**

`renameNode` 与 `renameGroup` 都互相查重，但从工具库插入 / 粘贴时只对**节点名**去重。把群组改名「预处理」（没有同名节点时允许），之后从工具库拖一个「预处理」（`ToolCatalog.cpp:17`，显示名正是「预处理」）进来——节点与群组同名，下一次 `collapseGroups` / `draftGroupsFlow` 的 `sanitizeGroups` 就把这个群组当坏条目丢掉：群组框无声消失，文件里的条目留到下一次群组编辑才被清。修法：`addNode` 与粘贴的去重把 `flowGroups()` 的名字也算「已占」；顺带 `RenameNodeCommand::undo`（`FlowCommands.cpp:198-205`）的反向改名被群组名挡住时目前静默吞掉 `strErr`，至少要记日志。

**B-I5　`ToolWorkspace.cpp:1066`——默认支页签下的卡片双击不切换**

`activateCard` 只遍历 `cardNodes(0..3)`，漏了新加的 `4`（`vecElseOut`）。卡片悬停提示写着「双击切到「X」」，默认支那一列双击毫无反应。改成遍历到 4 即可，并在 `scenarioBranch` 里加一行 `activateCard` 断言。

###### 次要（可以不修）

**B-M1　`ToolFlowGeometry.cpp:347`——默认支出点改到底边 1/4，偏离规格 §2.5「与门线同走 3/4 处」且台账无裁定。** 做法本身我赞成（MERLIC 的分支触发器在左下、两支分得开，用例也钉住了），但规格是权威，应补一条 Ruling 或改规格。

**B-M2　`PropertyModel.cpp:186-206`——目标工位下拉把装配工位、非软触发工位、会成环的工位全列出来。** 选了之后由方案预演拒并回显原因（T8 裁定），不会卡死草稿；但 MERLIC 习惯的人会觉得「列出来的就该能选」。建议下拉只列软触发的检测工位，或把不合法项附「（非软触发）」后缀并灰掉。

**B-M3　`ToolWorkspace.cpp:260`——群组工作区的 × 提示仍是「删除这个工具」**，实际是删全部成员；改成「删除群组和里面的 N 个工具（一步可撤回）」。

**B-M4　`FlowCommands.cpp:118`——`DisconnectCommand::redo` 用 `edges.at(m_nIndex)` 读边。** 严格 LIFO 下下标一致，但 Debug 版越界是模态断言框（本机踩过）；改成按 `edgeIndex(m_strFrom, m_strTo)` 现查更稳。

**B-M5　`ToolFlowView.cpp:611-619`——Ctrl+点把多选减到只剩 1 个时**，高亮只剩那一个，而工作区 / 属性面板显示的是 `m_strSelected`（可能是另一个），直到下次 relayout 才清理。减到 1 个时直接清空多选即可。

**B-M6　`ToolFlowGeometry.cpp:307`——同一对收起端点有多条原边时只记第一条的种类**（例如 X→A 是数据、X→B 是触发，画成哪种取决于边表顺序）。MERLIC 也只表示「至少有一条连接」，可以接受；若要稳定，按「数据 > 条件 > 触发」取最强的一种。

**B-M7　`PropertyModel.cpp:191`——`row.tier = Field` 是冗余覆盖**，`TriggerStationTool::paramSpecs` 已声明 `Field`；留着会让人以为这里在改权限档位。

**B-M8　群组工作区的输入触发页签还露着「+」（`ToolWorkspace.cpp:772, 796`）**，点开只有一条灰项。群组模型下直接把「+」隐藏或 `setEnabled(false)` 更干净。

**B-M9　测试缺口**：① 新的四个子进程场景都没量主窗口实宽（计划全局约束要求，groupws 甚至把工作区拆成顶层窗口）；② 上移 / 下移邻接默认支（B-C1）、双击群组框（B-I2）、多选 + Del（B-I3）、群组名撞节点名（B-I4）、默认支卡片双击（B-I5）均无用例；③ 「由…触发」那行只测了换工位时刷新，没测把 A 里的触发工位删掉或改目标后回到 B 时那行消失。

---

##### 不予评判（Declined to judge）

- 引擎取活 / 拆门支配点 / 落空、`Flow::validate`、格式版本、触发工位运行时与 `Solution::validateStationTriggers`：另一位评审负责；我只核了主从指纹不读 `extra` 这一点。
- 群组改动不进审计（走 `replaceLayout`，它本来就「不记审计」）：规格没要求，群组不影响运行，合理。
- 群组的复制粘贴、群组套群组、把工具加进已有群组、装配工位组合：规格 §1 明确延后 / 不做。
- 临时右键菜单上用 `QAction::setShortcut` 而不是 `keys::menuText`：新代码沿用了 Q2b 的既有写法，不在本段 diff 里改口径。
- `TriggerStationTool::category()` 返回「输出」而工具库登记在「逻辑」类：字符串不一致但界面只看目录；文件归另一位评审。
- 译文（`quartz_en.ts`）质量、i18n 闸门、全量两遍：无法在本次只读评审里复跑，以台账为准。
- `collapseGroups` 每次 `setFlow` 都重算（含 `sanitizeGroups` 拷贝整份流程）：流程规模在百节点以内，不算性能问题。

---

##### 建议（含对裁定的看法）

- **T11「成员的常用数值一律露出」——部分不同意。** 规格 §4.4 写的是「只露连到组外的参数与结果」，MERLIC 的「组合前加成 MVApp 参数的」对应的是用户**主动提升**过的，`「+」加过的` 已经覆盖了这一层；再把每个成员的 3 个常用数值全露，5 个成员就是 15 个数值页签外加图像、引用，横向滚动一长条，和 MERLIC「群组像一个工具」的观感相反。建议只露「+」加过的，或至少按成员分组、可折叠。
- **T11「触发卡片在群组上只读」——可接受但略保守。** MERLIC 原文支持「删除连接」，断开一条到组外的触发不会让群组不凸；可以放开「断开」只禁「新加」。
- **T10/T11「点群组框 = 画布选某个成员」——接受**，但右栏属性面板此刻显示的是「斑点」的参数、流程清单高亮「斑点」、工作区却写「群组 · 组合」，三处不一致会让人困惑；建议属性面板顶上加一行「属于群组「组合」：露出的参数在工作区里改」。
- T8「触发工位进逻辑类」、T10「F2 弹 QInputDialog」、T10「收不起的群组照原样画」：同意；最后一条的代价就是 B-I1，修了出口即可。
- `groupSelection()` 在多选不足两个时静默返回假（`ToolFlowView.cpp:566`）：顶栏说一句「先 Ctrl+点选至少两个」更友好。
- `ToolFlowView::anchorOf` 把群组上的「插入工具」落到拓扑序最后的成员之后——这是对的，值得在菜单文案里点明「插到群组之后」。

---

##### 结论

**能否合并？　修完能。**

界面主干（两支页签、群组收起 / 多选 / 撤销、工作区按群组出）实现扎实、用例先红后绿；但 B-C1 是一条普通右键动作就能把默认支静默翻成条件支的路径，正是本段最该守住的那条线，必须补修补测；B-I1 ~ B-I5 都是用户第一次用就会撞上的交互缺陷，修法都很小，应一并纳入修正轮再合。
