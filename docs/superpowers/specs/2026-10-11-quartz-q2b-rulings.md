# Q2b 取舍记录（Ruling）：检测工位照 MERLIC 两栏编辑（2026-10-11）

> 代码注释里的「Q2b-Tn」「Q2b 评审 C1 / I3 …」在这里查。每条的格式：**做了什么 — 为什么 — 如果错了代价是什么**。
> 原文照抄自执行台账 `.superpowers/sdd/2026-10-11-q2b-inspection-editor/progress.md`（git 忽略，Q2b 收尾时删）。
> 设计 `docs/superpowers/specs/2026-10-11-quartz-q2b-inspection-editor-design.md`，计划 `docs/superpowers/plans/2026-10-11-q2b-inspection-editor.md`。

## 1. 任务完成记录（提交区间与闸门）

- Task 1: complete (commits 23c1321..979a4d5, tests: quartz_tests -sf=*TestToolFlowGeometry* → 9/9 SUCCESS（445 断言）；先红 8/9、全目标 0 警告)
- Task 2: complete (commits 979a4d5..5b9d665, tests: quartz_tests -sf=*TestToolConnect*,*TestFieldPicker*,*TestToolFlowGeometry* → 30/30 SUCCESS；先红 7/7、0 警告)
- Task 3: complete (commits 5b9d665..7d68df6, tests: -sf=*TestToolFlowUi*,…编辑器相关 9 组 → 162/162 SUCCESS；0 警告)
- Task 4: complete (commits 7d68df6..11015a8, tests: 编辑器相关 10 组 → 174/174 SUCCESS；场景 flow + 六处变异全红；0 警告)
- Task 5: complete (commits 11015a8..78ac4c3（T5a 464099d 模型先红后绿、T5b 部件）, tests: 编辑器相关 10 组 → 179/179 SUCCESS；场景 workspace + 六处变异全红；0 警告)
- Task 6: complete (commits 78ac4c3..082ec38, tests: 界面相关 15 组 → 209/209 SUCCESS；场景 layout2b + 切工位场景改新版面；五处变异全红；0 警告；截图入库)
- Task 7: complete (commits 082ec38..f695f3d（含 f1361a3 修 PLC 握手用例竞态）, tests: 全量两遍 2736/2736 ×2；全目标 0 警告；i18n check 0、两份 .ts 零未完成；节点健康 demo_assembly 27 节点 PASS)

## 2. 裁定（任务中与终审）

## Rulings（开工前）
- Ruling: 群组、条件「默认」路、跨工位触发、训练模式、加密、模板页、向导挪到 Q2c；「MVApp 参数和结果」页签挪到 Q13 — Q2b 已是七个任务的界面活，再塞会让每段都做不透；HANDOFF 里「Q2b 含群组」是我自己的旧安排，不是用户的要求 — 错了：Q2c 多一段。
- Ruling: 计划按任务粒度写（接口、用例名、验收），不预写全部代码 — 执行者就是我自己（inline），预写一遍再抄一遍是双倍花费；设计是权威 — 错了：任务内的小决定更多靠台账裁定。
- Ruling: 检测工位调机态五步导航改成右栏顶上的紧凑条（44 px）、判定块挪到右栏 1–2 行 — 左栏要整列给工具流程 + 工具库才像 MERLIC（用户 10-10 指出过版式不像），而导航占 2 行会把窗口最小高度撑过 1067 逻辑像素的屏 — 错了：五步提示语只在 tooltip 里。
- Task 1: Ruling: 绕行道用全部方框的左右外沿（不是只看跨过的几行）——保证竖段不穿任何框、各道不撞，代价是长线有时绕得远一点 — 错了：只是好不好看。
- Task 1: Ruling: 外接矩形用例从「包住折线外接矩形」改成「包住每个折点」——纯竖线的外接矩形宽 0，QRectF::contains 一律给假，是 Qt 的口径不是缺陷；对横竖折线两者等价 — 错了：无。
- Task 2: Ruling: 结果侧候选不列整节点引用（nodeA / nodeB）——它们读的字段写死在算子里，拖一个字段过去语义不对；要连它们从参数侧「连接自…」挑工具 — 错了：位置修正这类要从参数侧连。
- Task 3: Ruling: 实现先于用例写成（违反先红后绿），用五处变异补证——跳过同步、从不删边、不接锚点、去掉宏、触发能删数据边——全部转红后还原 — 错了：用例覆盖面只到这五处。
- Task 3: Ruling: 撤销 / 重做从构造函数里的 lambda 抽成公有成员 undoRedo——画布在检测工位上藏着，快捷键挂在它身上就失灵；工具流程与工作区（T4 / T5）要挂同一个 — 错了：无。
- Task 3: Ruling: 输入图不给断开、多键输入图（景深融合 / 光度立体）不在工作区改接 — 算子没图跑不了；层序有语义不能猜（同画布连线的既有约定） — 错了：这两类只能在右栏面板改。
- Task 4: Ruling: 实现先于用例（同 T3），六处变异补证（回声、工具库不认选中、拖放丢锚点、视图不刷新、没挂撤销键、Del 不删）— 错了：只覆盖这六处。
- Task 4: Ruling: 改名沿用画布现有的输入框（不是 MERLIC 那种框内就地改）——改名守卫（其它配方存着这个节点）与重名检查都在那条路上，另写一条就地编辑要把它们搬出来 — 错了：改名多弹一个小框。
- Task 4: Ruling: 视图画的是 effectiveFlow（草稿拓扑 + 方案参数）而不是草稿本身——连线分类要看引用参数，参数只在方案里 — 错了：无。
- Task 5: Ruling: 工作区数值步进走 LiveParamsCommand（与粘贴参数同一条：校验 / 钳位 / 热更新 / 审计，可撤销），不走属性面板的提交——面板那条不进撤销栈，且只认面板此刻显示的节点 — 错了：BV 模板级键的提交闸不在这条路上（BV 粗定位节点的那几个键不是现场档数值，不会出现在步进页签里）。
- Task 5: Ruling: 「+」加的页签只记在会话里（不进方案），MERLIC 会存——加页签是看的偏好不是方案的一部分，进方案会让 diff 多出与生产无关的键 — 错了：重开软件要重新加。
- Task 5: Ruling: 「显示模型」的用例改成从注册表里挑一个数值参数多于三个的工具测「+」——卡尺现场档露着的数值参数不到三个，是插件的事实 — 错了：无。
- Task 5: Ruling: 部件先于界面用例写（同 T3 / T4），六处变异补证 — 错了：只覆盖这六处。
- Task 6: Ruling: 选中框改用主色半透明（不用主题的 colorSelected）——那个令牌在本主题是琥珀色，与 MERLIC 的浅蓝选中和本项目「蓝 = 选中 / 连接」的约定相反 — 错了：只是颜色。
- Task 6: Ruling: 只改参数（连接 / 断开 / 步进 / 面板改参）后工具流程也重排——连线种类（数据 / 触发）跟着参数变；截图里斑点 → 判定画成触发虚线照出来的 — 错了：每次改参多一次排布（毫秒级）。
- Task 6: Ruling: 「图像源」页只读（相机、触发、等帧超时，去设备窗口改），不做 MERLIC 那种在页里配图像源 — 设备窗口已是改了就生效的那一处，两处能改会打架 — 错了：多点一下去设备窗口。
- Task 7: Ruling: 全量第一遍撞到 Q1 的 PLC 握手用例偶发红（孤立连跑 10 次红 1 次），查明是用例自己抢在请求进端口前回复，修用例不动产品代码，单独提交 — 错了：无（连跑 30 次零红）。
- Final: Ruling（未予评判 1）: 产线在跑时改参数即时热更新、拓扑 1.5 s 后跟上，这段时间运行中的引擎可能读一个还不在它上游的源——沿用 10-04「改了就生效」的既有口径（面板改参同样如此）— 错了：边跑边改结构时有几帧配置错 NG。
- Final: Ruling（未予评判 2）: 只因跟随基准才算数据的边没有参数可断、检测工位版面里没入口删它——基准来源由工具在流程里的位置决定，要换就移动 / 删工具；I3 修后它们画成实线不会被当触发误删 — 错了：想单独断开基准要绕一下。
- Final: Ruling（未予评判 4）: 台账已裁定的各条照留（改名对话框、「+」只记会话、图像源页只读、选中主色、步进不走 BV 提交闸、改参后重排、群组等挪 Q2c、插入不重接后继）— 错了：见各条原裁定。
- Final: Ruling（未予评判 5）: 斜纹按显示包判——修正轮核实在线记录的显示包是否列全节点；没列全就只在本地试跑结果态打斜纹（见修正轮记录）— 错了：在线时少打斜纹。
- Final: Ruling（未予评判 6）: 很宽的流程里通道高度压得密——只是好不好看，照留 — 错了：线挤。
- Final: Ruling: 工作区的引用闸遇到新引入的错误一律拒写并说原因（不像右栏面板那样弹「仍然写入」）——不弹窗的规矩；要坚持的人走右栏面板 — 错了：坚持要写的多走一步。

## 3. 整分支评审：定级与修正

- Final: 定级（按对使用者的效果）——严重 C1（搜索条开着时刷新把选中拽回第一个命中，改错节点）、C2（记录流每 100 ms 重建工作区，正在输入的数值被半截提交进在跑的产线）、C3（卡片 / 页签行无上限，窗口被撑出屏幕）；重要 I1–I8 全进修正轮；未予评判第 3 条（给没前驱又跟随基准的工具加触发会悄悄改它的基准来源）升为要修，并入 I4。
- Final: 修正轮 RED：先写全部修正用例（TestToolFlowUi 场景 fixes、TestAsmUi layout2b 扇出量最小尺寸、TestToolFlowGeometry / TestToolConnect 基准接力与触发候选），构建后跑 → 全部按预期红（C1 那条起先没红：取第二个命中时已被刷新拽回，用例改成同时核计数 2/2 后红）。
- Final: fixed C1（搜索条开着时刷新把选中拽回第一个命中）— TestToolFlowUi「Q2b 评审修正轮…」fixes：「search count follows the step」「refresh keeps the search selection and count」RED→GREEN；F2 / Del 先拷名字，suite 2739/2739。
- Final: fixed C2（记录流每 100 ms 重建工作区、行内输入被半截提交）— fixes：「a flushed record does not rebuild the workspace」「inline editor survives a refresh」「half-typed value not committed」RED→GREEN（在线记录只更新结论；模型没变不重建；行内输入时推迟重建），suite 2739/2739。
- Final: fixed C3 + I8（卡片 / 页签行撑宽窗口；最小尺寸没量）— TestAsmUi layout2b「fan-out selection keeps the window minimum within 1600x900」RED（2743×587）→GREEN（横向滚动区），suite 2739/2739。
- Final: fixed I1（插入后视图停在没接上）— fixes：「view shows the anchor edge right after insert」「workspace shows the base card right after insert」RED→GREEN（先连好再选中、宏后刷新），suite 2739/2739。
- Final: fixed I2（改接输入图不进方案）— fixes：「image re-connection reaches the solution」RED→GREEN，suite 2739/2739。
- Final: fixed I3（基准接力的边被当触发）— TestToolFlowGeometry「Q2b 评审 I3 基准接力」+ TestToolConnect「Q2b 评审 I3 / I4」RED→GREEN，suite 2739/2739。
- Final: fixed I4 + 未予评判 3（门被当触发删；选条件实为加门；根上跟随基准的加触发改基准来源）— fixes：「a condition gate is not removable as a trigger」「trigger into a root base-follower refused」+ TestToolConnect 触发候选不列条件 RED→GREEN，suite 2739/2739。
- Final: fixed I5（工作区写参绕过引用闸）— fixes：「disconnecting a required ref is refused」「required ref unchanged」RED→GREEN，suite 2739/2739。
- Final: fixed I6（宏回滚留重做尾巴；撤销拆掉仍在读的边）— fixes：「undo keeps the edge while the param still reads the source」「a refused connect leaves no redo entry」RED→GREEN，suite 2739/2739。
- Final: fixed I7（同步失败时把草稿名写进方案）— fixes：「value write refused while the draft cannot be synced」「value unchanged in the solution」「connect refused while the draft cannot be synced」RED→GREEN，suite 2739/2739。
- Final: 修正轮闸门：全目标 0 警告；全量两遍 2739/2739；相关套件 229/229；i18n check 0、两份 .ts 零未完成（新译 8 条）；节点健康 27 节点 PASS。

## 4. 延后的次要项（没修，留给后面的 Q 或现场）

- Final: minor (deferred): M1 nodeOfRef 按第一个点切，节点名带点时断开报「没有连着」（不静默写错）。
- Final: minor (deferred): M2 步进的撤销文字沿用「粘贴参数到…」。
- Final: minor (deferred): M3 工具库双击插入后焦点留在库里，Ctrl+Z 没反应。
- Final: minor (deferred): M4 行内输入框没有 Esc 取消；逗号小数点区域的输入被静默丢。
- Final: minor (deferred): M5 选了已在点名里的源压空宏还提示已连上；改指别的源时旧源那条边留成触发虚线。
- Final: minor (deferred): M6 放置区 dropEvent 里同步弹菜单（拖放回调里套模态循环）。
- Final: minor (deferred): M7 图像源页只在换工位时刷新；相机名标签不省略。
- Final: minor (deferred): M8 「+」加的页签按节点名记，不分工位、不跟改名。
- Final: minor (deferred): M9 工具流程的 Del / F2 不看修饰键。
- Final: minor (deferred): M10 「连接至…」列出多键输入图、选了才被拒。
- Final: minor (deferred): M11 spec 与注释里「顺序反了会被引用闸拦下」的理由不对（这条路原本没有引用闸；I5 修后才有）。

## 附：整分支评审报告原文（23c1321d..f695f3d）

### Q2b 整分支评审（23c1321d..f695f3d，只读，Opus）

结论：**不能合，修完再合。** C1–C3 必须先修；I1–I5 同一轮修；I8 用例与 C3 一起补。子进程用例里视图是隐藏的、不送记录流，C1 / C2 / C3 这类问题照不出来，要补可见窗口下的用例。

#### Critical
- **C1 搜索条开着时每次刷新都把选中拽回第一个命中，选中分裂、改错节点**：ToolFlowView.cpp:380-384（setFlow 里搜索条可见就 runSearch）、478-497（命中下标置 0，selectHit 发 nodeClicked）；setFlow 每次选中变化（FlowEditController.cpp:1913→2034）与每次 refreshFlowList（1997）都调。搜「斑」得 [斑点, 斑点 2] 按 ↓：画布、属性面板、预览停在斑点，工具流程高亮 / 工作区 / 清单是斑点 2，计数 1/2；用户以为改斑点 2，右栏实际改斑点；产线在跑时每 100 ms 拽回一次。加重：F2 把 m_strSelected 的引用直接发出（ToolFlowView.cpp:97-99）一路传到 promptRename（FlowCanvas.cpp:778-807），模态框后还用这个引用，开着时刷新一次改名就落到第一个命中。用例照不出（子进程视图隐藏，搜索条 isVisible 恒假）。修：setFlow 只重算命中、按名字保住当前下标、不选中不发信号；F2/Del 先拷贝；补窗口 show 出来后再搜、按 ↓ 的用例。
- **C2 记录流每 100 ms 整个重建工作区：正在输入的数值被半截提交并热更新进在跑的产线**：FlowEditController.cpp:2544（onFlushed → refreshFlowList）→ 1997 setFlow、2001 refreshWorkspace → 2034 setFlow、2038 setModel → ToolWorkspace.cpp:403-437 rebuild（页签 hide + deleteLater）；DisplayThrottle 缺省 100 ms（main.cpp:449）。双击「120」想改「150」：下一条记录到来页签被 hide、焦点挪走、行内 QLineEdit 发 editingFinished，「1」被写进方案热更新；‹ › 按下松开之间重建则点击丢失；本地结果态改参后自动重跑完成时同样打断；生产态编辑器藏着这套计算照样每 100 ms 跑。修：onFlushed 只更新结论（setBriefs / setLastRun）不调 setFlow / setModel；模型没变不重建；行内输入框有焦点时推迟重建；部件不可见跳过。
- **C3 工作区卡片行、页签行没有上限，最小宽度随连接数线性增长，窗口被撑过屏幕**：ToolWorkspace.cpp:193-201、290-299（卡片行）、216-218、268-270（页签行）都是不带滚动的 QHBoxLayout，每张卡约 166 px；ToolWorkspaceRows.cpp:176-191 按「谁读它」出后续卡片，referencedTargets 按缺省补值，所有缺省 imageFrom=图像源.image 的工具都算；面板宿主不在滚动区（RunWindow.cpp:254-257）。十来个吃图工具时选中图像源，后续卡片超过中间 6 列（1707 逻辑宽下约 850 px），轻则网格压扁，重则无边框全屏窗口出界（记忆 qt-fullscreen-window-outgrows-screen）。修：卡片行、页签行放进只横向滚动的 QScrollArea 或加「+N」溢出签；节点名 / 相机名标签用 ElidedChip；layout2b 里选中扇出大的节点再量 minimumSizeHint。

#### Important
- **I1 插入后工具流程与工作区停在「没接上」**：FlowEditController.cpp:1376-1386；FlowCanvas.cpp:927-952（addNodeAt 先发 modelChanged）、1608-1627（connectWithBind 不发信号）。视图在锚点边加上之前画、之后没人刷（0 ms 同步不刷视图，topologyApplied 没人接）；showNodeIfApplied 里的 flushSync（1942-1948）在宏中间把半截状态写进方案（多一次 replaceFlow + 审计 + 瞬时引用错误日志）。修：endMacro 之后 refreshFlowList；先连好再选中。
- **I2 改接输入图、源已在上游时改动不进方案**：FlowEditController.cpp:1428-1432 直接 push SetImageInputCommand，处理槽 351-354 只刷工作区没 scheduleSync；Ctrl+S（2441-2474 不 flush）存下去也是旧的。修：push 后 scheduleSync。
- **I3 连线分类只看一跳基准，「基准接力」的边被当成触发**：ToolFlowGeometry.cpp:163-180；用到它的 removeTrigger（FlowEditController.cpp:1511-1518）与断开后删边（1478-1487 → ToolConnect.cpp:224-234）。引擎逐节点接力：自己不发基准的节点都继承首前驱（FlowEngine.cpp:842-847）。a) 形状匹配 → 条件(source=形状匹配.score) → 卡尺：断开条件的 source，边被删，卡尺 ROI 不再跟件；b) 形状匹配 → 预处理 → 卡尺：前一条画成灰虚线、可当触发断开。修：首前驱链往下（中间没有自己发基准的节点）有跟随基准的节点也算数据；保守做法：目标还有后继时首前驱边一律不删、不当触发断开。
- **I4 removeTrigger 会删条件门；输入侧「加触发」选条件节点实际是加门**：FlowEditController.cpp:1514 只拦数据边；ToolWorkspace.cpp:663-675 门卡片也列「断开触发」；ToolConnect.cpp:189-199 触发候选不排除条件节点。修：removeTrigger 拒绝门（或另给「断开条件门」）；输入侧候选去掉条件节点。
- **I5 工作区写参数绕过属性面板的引用闸**：连接、断开、步进走 makeLiveParamCommand → Solution::setParam；引用闸只在 PropertyPanel.cpp:766-784。产线在跑时断开位置修正的 nodeA（必填）或判定某条规则一侧，新引用错误直接热更新进产线。修：写入前走 newRefErrorsForEdit，新引入错误拒绝或要求确认。
- **I6 「先 push 宏再 undo」回滚的隐患；撤销与面板改动交错时边与参数不一致**：FlowEditController.cpp:1375-1384、1423-1454、1480-1492。a) 失败的宏留在重做侧（同步失败那支宏里只有连线，Ctrl+Y 只加回边却报「已重做」；beginMacro 还清掉原有重做历史）；b) 宏中途已同步、随后写参失败时回滚不 scheduleSync，方案里多一条边；c) 连接成功后面板又改同一个键，再撤销连接：参数按后写者胜不动、边却被删，下一次同步把断引用写进方案。修：能判的先判完（含同步是否成功）；失败的宏真正出栈或改成做成后再 push 的组合命令；回滚后补 scheduleSync；参数确实回到旧值才撤边。
- **I7 同步失败时会把草稿名写进方案**：新值按草稿名空间算（1422、1474），flushSync 不返回结果；disconnectParam（1482）、setParamValue（2051）不看它，connectParam 只核了替代条件（1438）。方案里有插件没装的类型 → 每次同步失败；把斑点改名斑点A（只在草稿）再从 useNodes 断开卡尺 → 「斑点A」写进方案热更新、引用悬空。修：flushSync 返回 applyTopology 结果，失败拒写。
- **I8 计划里的「窗口最小高度不变大」用例没写**：scenarioLayout2b 只核格子位置与项数；工作区在预览条四周加约 300 px 固定外壳，能不能过 1067 逻辑高没人量。与 C3 一起补。

#### Minor
- M1 nodeOfRef 按第一个点切（ToolConnect.cpp:62-67），项目引用语法按最后一个点切；节点名带点时断开报「没有连着」。
- M2 步进的撤销文字沿用「粘贴参数到「卡尺」」。
- M3 工具库双击插入后焦点留在库里，Ctrl+Z 没反应（撤销键只挂在工具流程与工作区）。
- M4 行内输入框没有 Esc 取消；校验器用系统区域、解析用 QLocale::c()，逗号作小数点的区域输入被静默丢。
- M5 选了已在点名里的源或同一个「源.字段」：压进一条空宏还提示「已连上」；改指别的源时旧源那条边留成触发虚线。
- M6 dropEvent 里同步弹 QMenu::exec（ToolWorkspace.cpp:118-126、310-313），在 OLE 拖放回调里套模态循环；建议推迟一轮再弹。
- M7 图像源页只在换工位时刷新，设备窗口改了相机 / 触发后显示旧值；相机名放在不省略的标签里也会撑最小宽度。
- M8 「+」加的页签按节点名记，不分工位，也不跟着改名。
- M9 工具流程的 Del、F2 不看修饰键（Shift+Del 也删）。
- M10 「连接至…」把多键输入图也列出来，选了才被拒。
- M11 spec 与 1434 行注释说「顺序反了会被引用闸按 RunsLater 拦下」，但这条路上没有引用闸；重做连接、撤销断开时参数恰好在拓扑同步之前写进方案，暴露窗口短，注释与 spec 理由要改正。

#### Review Focus 逐条
1. 老方案排布：不穿框、不丢线由构造保证；没用仓库真实老方案跑过，建议补逐个载入 recipes 的用例。
2. 连接至…：正向确实先拓扑后参数；flushSync 放在宏里对撤销栈无害；问题见 I6、M11。
3. 断开后边的去留：一跳判据对，漏了基准接力（I3）与条件门（I4）。
4. 版面切换：没问题，预览条只换父一次；最小尺寸见 C3、I8。
5. 选中同步：不搜索时没有回声；搜索条开着时坏了（C1）。

#### Declined to judge
1. 产线在跑时改参数即时热更新，拓扑要等 1.5 s 重装才跟上；这段时间运行中的引擎会读一个还不在它上游的源（「边跑边改」的产品口径）。
2. 只因跟随基准才算「数据」的边没有参数可断；检测工位版面里没有入口能删它。
3. 给一个没有前驱、又跟随基准的工具加触发，触发源会成为它的基准来源。
4. 台账已裁定的照单接受：改名用对话框、「+」页签只记本次会话、图像源页只读、选中用主色、步进不走 BV 提交闸、改参后重排工具流程（只对 C2 的「每条记录都重建」有意见）、群组等挪到 Q2c、插入不重接锚点原有的后继。
5. 斜纹按在线记录的显示包判：显示包里不带的节点会被打斜纹。
6. 很宽的流程里通道高度被压得很密（只是好不好看）。
