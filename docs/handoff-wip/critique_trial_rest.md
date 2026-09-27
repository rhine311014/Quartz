### [lifecycle-threading #1] (blocker) 复位只丢引用，在途的真发试跑在产线启动后仍向 PLC 真写、真发
③-g 的复位只是编辑器丢掉池引用，在途试跑经请求副本继续持有 pLive，剩下的 PlcWrite / SendResult 节点照样走真通道。这个时间窗是这次试跑剩下的全部节点。instantiate / applyParams 可能触发形状匹配训练，耗时秒级甚至更久；停止标志只在节点之间查，而且只在析构时置位一次，没有按次取消的口子。所以危害不止设计写的「与产线短暂各连一条」：产线已经 startAll，试跑用测试图算出的判定字会写进产线正在用的同一批 PLC 寄存器，可能改变真实工件的放行或剔除。能在试跑途中启动产线的路径是现成的：applyTopology 不查忙态，还特意 ++m_nLocalEpoch 来作废在途结果。另外，开关打开的前置条件里没有「执行器空闲」：关了马上再开，旧池被在途请求留着，新池又 startAll，试跑这一侧同时开出两套连接。
EVID: design_trialpreview.md:52-56（③-g 已知残留），:123-124（R1/R2）；FlowEditController.cpp:1135-1250（applyTopology 无 busy 检查），:1215（++m_nLocalEpoch 作废在途），:1289-1292（忙态只挡新试跑）；LocalFlowRunner.h:87-90（instantiate 可能秒级以上）；LocalFlowRunner.cpp:33、49、221（m_bStop 一次性、只供析构）；FlowEngine.cpp:129-135（只在节点间查停止）；MasterChannel.cpp:400-415（写直接投到通道）
FIX: TrialCommPlan 加一个共享撤销令牌 std::shared_ptr<std::atomic_bool> pRevoked，编辑器和请求各持一份。复位时先把令牌置位，再丢池引用。TrialCommAccess 每次调 pLive 之前先查令牌：已撤销就改走预览，记录「真发已复位（原因），本条未发送」，审计照写。「打开真发」的前置条件加一条 !m_pLocalRunner->busy()。另外可以照 main.cpp:1132-1137 批跑遇换型就取消的先例：产线启动或应用拓扑时若有在途真发试跑，先撤销令牌再继续。补一条用例：在途试跑中途置位令牌，断言后续写入没有落到 FakePlc。

### [lifecycle-threading #2] (major) 复位钩子漏了两条产线启动路径：编辑器「应用到运行」和标定保存
③-g 和 P3 只在「运行画面启动」「换型启动」两个 start 回调里复位。但下面两条路径同样走 assembleAndStart → linkAsm.start + assembler.startAll，产线原先停着也会被拉起来。① 编辑器的 applyTopology：入口有手点「应用」、切工位或关窗时三选一选「应用」、节点设置窗口的 applyDraftFn。② 标定向导保存之后。标定是只在调机态可用的功能，正好是开关会开着的那一态。开关开着时走这两条路，产线通道和试跑池会同时连同一台 PLC。之后 decideTrialComm 因为产线在跑会返回预览，但试跑池本身没人复位，要一直挂到下一次注销、退出调机态或切工位，不是设计写的「≤ 一次试跑」。串口主站最糟：试跑池占着 COM 口，产线的 SerialTransport 打不开，产线通道一直退避重连，每件的 PlcWrite / SendResult 都失败。连接数受限的 TCP PLC 同理。这直接违反设计自己的 R1「产线启动前复位」。
EVID: design_trialpreview.md:52-53、:119（只列两个 start 回调）；main.cpp:586-593（setApplyTopology → assembleAndStart）；main.cpp:180-201（assembleAndStart 189-199 起链路与 startAll）；FlowEditController.cpp:1177-1182（调 m_fnApplyTopology），:674、:885、:1584（切工位 / 关窗的应用分支），:1119-1125（applyDraftForStation）；main.cpp:624-626；main.cpp:942-956（标定保存 → assembleAndStart）；RunWindow.cpp:373-385（标定只在调机态可用）；CommPool.cpp:29-32（串口 transport）
FIX: 复位收口到一处：放进 main.cpp 的 assembleAndStart，排在 linkAsm.start 之前，自动覆盖 :573 / :592 / :954；:706 和 :1007-1010 两个回调另外显式调用同一个复位函数。不要只在编辑器侧和两个回调里零散地挂。用例：开关开着时调 applyTopology，断言试跑池已经释放、开关已弹起、审计里写了原因。

### [lifecycle-threading #3] (major) 退出顺序：复位不保证在 app.exec 返回前发生，池活过 shutdownFoundation，审计被静默丢掉
编辑器早就不再作为窗口显示，也收不到 closeEvent。所谓「编辑器关闭」在现有代码里只能挂在 main.cpp 于 RunWindow::closing 时调用的 requestClose 上，而用户在草稿三选一里选「取消」时，requestClose 在 1574 行直接返回 false，复位根本轮不到。这时试跑池会活过 app.exec 返回、assembler.stopAll 和 shutdownFoundation，直到 main 返回、栈上的 editor 析构才在界面线程停掉；那时 Logger 已经 stop，「自动复位（退出）」这条审计 push 失败，被静默丢弃。退出时若有在途真发试跑，情况更糟：~LocalFlowRunner 会等它跑完，但 done→finished 是排队投到界面线程的，事件循环已经结束，onLocalRunFinished 永远不会被调用，于是设计要求「排在世代判断之前」写的那条真发审计永远不写，字却已经发出去了。另有一处边缘情况：start() 投出的排队事件如果还没派发就析构，quit 会跳过它（WorkerHost.cpp:89-92 实测过这个行为），请求副本连同池会在 delete m_pWorker 时于界面线程析构，与 R2 说的「在工作线程析构」不符。
EVID: FlowEditController.cpp:1551-1558（不再显示自己），:1561-1575（取消时直接 return false）；main.cpp:933-941（closing 调 requestClose，返回值被丢弃）；main.cpp:1246-1258（app.exec → stopAll → shutdownFoundation）；main.cpp:391（editor 是栈对象）；Foundation.cpp:12-19；Logger.cpp:189-202、217-226（停止后 push 失败，条目被丢）；Audit.cpp:24-27；LocalFlowRunner.cpp:97-100（结果排队投到界面线程），:104-114（析构等待）；WorkerHost.cpp:89-92
FIX: 在 main.cpp:933 的 closing 槽里、调 requestClose 之前无条件复位，原因写「程序退出」；app.exec 返回后、assembler.stopAll 与 shutdownFoundation 之前再兜底一次：撤销令牌，并等编辑器执行器空闲。逐次真发的审计改在工作线程上写：Audit::record 自带锁、线程安全，TrialCommAccess 每次真通道调用一返回就记，不依赖 finished 送达界面线程。界面线程只负责展示。

### [lifecycle-threading #4] (major) R2「析构在工作线程」与常见路径不符：界面线程同步析构，连接超时大于 3 s 时停线程会走 TerminateThread
没有在途试跑时，编辑器持有最后一个引用，复位会在界面线程上同步析构整个池：~CommPool → stopAll → 每条主站 WorkerHost::stop（缺省 3000 ms），逐条串行。联调时 PLC 常常不在线，试跑池的通道多半正处在重连时阻塞的 open（waitForConnected）里。onStopping 要排在这次 open 之后才能执行，所以方案里 connectTimeoutMs 配到大于 3000 时（合法上限是 10000），stop 会超时，走 terminate 杀掉正在 Winsock connect 里的线程，记 Fatal、worker 被弃置，进程之后的状态就不可信了。MasterChannel.h 当初把请求超时钳到 2000 正是为了防这个，连接超时却没有钳。同样的阻塞也在开开关时：CommPool::startAll 逐条 MasterChannel::start，每条在界面线程上等 connectTimeout+500 ms，三条离线通道各配 5 s 就要卡界面约 16.5 s。换型路径上复位排在 m_fnStop、m_fnBuild 之后，这段同步析构还会额外拉长停线窗口。
EVID: design_trialpreview.md:54-55、:124；CommPool.cpp:43-46、82-117；MasterChannel.cpp:122-133（tryReconnect 阻塞 open），:309-311、:340-346（stop 用缺省 3000），:334（start 等 connect+500）；MasterChannel.h:8-11；TcpClientTransport.cpp:24；CommConfig.cpp:188（connectTimeoutMs 钳在 50..10000）；WorkerHost.cpp:103-110（超时 terminate + Fatal）；RecipeManager.cpp:410-461
FIX: openTrialLivePool 给试跑池的每条通道把 nConnectTimeoutMs 钳到不超过 2000，理由与 MasterChannel.h:8-11 相同。R2 改写成实情：复位可能在界面线程同步析构，最坏耗时是「通道数 × 连接超时」，要写进预算。开池首连不要在界面线程上串行等：可以把 startAll 挪到后台，界面显示「连接中」，连好之前开关不算打开。换型的复位挪到换型 stop 回调的最前面，不放在 start 回调里。

### [lifecycle-threading #5] (minor) 「用户变化」复位写的审计会记在新用户名下
Qt 按连接先后调用各槽。main.cpp:813 那条 userChanged 槽先接，在 :817 就调了 Audit::setUser(新用户)。设计 P3 要在 main.cpp 里新接的复位槽排在它后面，写出的「试跑真发 开→关（注销/降权/换人）」会记在操作员或新登录的人头上，而打开真发的是上一位工程师，审计链恰好断在最关键的这一环。main.cpp:824-834 已经踩过同一个坑，并用 ScopedAuditActor 修过。
EVID: main.cpp:813-820（先 Audit::setUser），:824-834（同类先例：P1 复查 R3 + ScopedAuditActor）；design_trialpreview.md:52-53、:57
FIX: 复位槽里用 ScopedAuditActor 包住 Audit::record（例如「系统（换人复位）」），原因文案里带上前一位用户名。补一条用例：以工程师身份打开开关 → logout → 断言复位那条审计的 user 不是新登录的操作员。

### [ui-safety-audit #1] (blocker) 「只运行此节点」真发时沿用上一轮预览的结果表：模拟读出的 0 会被算成真值写进 PLC
设计 ③-c 规定只预览下主站读返回全 0、状态 Ok；③-e 又允许用户手点的「只跑本节点」走真通道。可是单跑会整份复用上一轮的结果表：LocalFlowRunner.cpp:196-212 只看拓扑键相同、前驱在 m_setRanPrev 里；292-297 不分模式把本轮的表和跑过的节点留给下一轮。PlcRead 在预览里返回 Ok，于是被记成「跑过」，它写进表里的 values 是 0（PlcReadTool.cpp:47-54）。

具体场景：流程是 PlcRead（读偏移）→ 计算 → PlcWrite。开关关着时，先有一次整条预览，或者改参后的自动重跑，结果表里 PlcRead 的读数就是 0。然后工程师打开真发，对 PlcWrite 按 F7 或右键「只运行此节点」（FlowEditController.cpp:1271-1277）。执行器从旧表里取出由 0 算出来的上游值，直接写进真 PLC。提示区只会说「上游用上一次的结果」（FlowEditController.cpp:1435），不会提上游其实是模拟读。

这是一条真发出去错误数据的路径，而设计里的 decideTrialComm 单测覆盖不到它。
EVID: src/07适配层/LocalFlowRunner.cpp:196-212, 292-297; src/06检测工具/07PLC读/PlcReadTool.cpp:47-54; src/09界面/编辑器/FlowEditController.cpp:1271-1277, 473-478, 1435; design_trialpreview.md ③-c, ③-e
FIX: 1. 执行器记下上一张表是哪种模式产生的，以及里面有没有模拟读：TrialCommPlan 带模式，runImpl 结束时把「本轮模式 / 本轮模拟读次数」和 m_tablePrev 一起存下。
2. 真发请求带 strOnly 时，如果上一张表来自预览，或者含模拟读，强制退化成运行到此或整条重跑（strOnly 置空）。结果里标明原因，提示区写「上一轮是只预览（含模拟读），本次改为整条重跑」。
3. TestLocalFlowRunner 补一个用例：先跑预览，再发真发单跑，断言 PlcRead 这次走了真读、PlcWrite 写出的是真读算出的值。

### [ui-safety-audit #2] (major) 复位清单漏了三条「产线启动」路径：应用到运行、重试重建、标定保存后都会 startAll
③-g 只在「运行画面启动、换型启动」两个 start 回调里复位。实际上还有别的路径会启动产线：
- 编辑器「应用到运行」和重试重建都调 m_fnApplyTopology（FlowEditController.cpp:1077、1182）。组合根里这个回调是 stopAll 之后 assembleAndStart（main.cpp:586-593），而 assembleAndStart 最后一步就是 assembler.startAll（main.cpp:194）。
- 节点设置窗口的一键应用走 applyDraftForStation，最后也进 applyTopology（main.cpp:624-626、FlowEditController.cpp:1125）。
- 标定保存后同样 assembleAndStart（main.cpp:942-957）。

注意：即使原来产线是停着的，这些路径也会把产线启动。

场景：产线停着，开关已打开，试跑池已连上 PLC，其中含串口主站（ModbusRtu / SerialTransport）。工程师改完流程点「应用到运行」，产线起来了，但试跑池没人复位，编辑器一直持有它。后果：
- TCP 通道对同一台 PLC 长期各连一条；
- 串口被试跑池占着，产线那条通道一直处在退避重连，产线的 PLC 输出全部失败，直到有人手动关开关。

这不是设计里「≤ 一次试跑」的残留，而是一直占着。按钮还亮着红，可 decideTrialComm 因为产线在跑已经只给预览，界面与事实不一致。

另外，复位放进 loadStation 会误报：同工位、草稿干净时点「编辑流程」也会重载（FlowEditController.cpp:679-686），丢弃草稿时也是（909、1589）。每次都会复位，并记一条「切工位」审计。
EVID: src/10应用/main.cpp:586-593, 180-200(194), 624-626, 942-957, 695-707, 1007-1010; src/09界面/编辑器/FlowEditController.cpp:1077, 1177-1182, 1125, 679-686, 803-809, 909, 1589; src/04通信/CommConfig.h:47-48; design ③-g
FIX: 1. 不要逐个回调去挂钩子。组合根定义一个 beforeProductionStart()（复位真发并写审计原因），在静态函数 assembleAndStart 里 startAll 之前调，一次盖住开机、应用到运行、标定、从机推流程。两个手写的 start lambda（main.cpp:705-706、1008-1009）也各调一次。
2. 加一道 grep 闸：main.cpp 里每处 `assembler.startAll(` 前面都必须有它。
3. loadStation 里的复位只在 strStation != m_strStation 时做（放在 809 行赋值之前）。
4. requestClose 只在程序退出时被调（main.cpp:933-940），审计原因写成「程序退出」，别写「编辑器关闭」。

### [ui-safety-audit #3] (major) 真发审计放在界面线程事后补记：退出、异常、中途换人三种情况会丢记录或记错人
③-h 把每次真发的审计放在 onLocalRunFinished 里、世代判断之前，也就是结果回到界面线程后才记。三种情况下字已经发出去了，审计却没有或记错人：

① 程序退出时有真发试跑在跑：RunWindow closing 触发 requestClose（main.cpp:933-941），随后 app.exec 返回（1246），事件循环没了，finished 永远送不到。shutdownFoundation 之后编辑器才析构，LocalFlowRunner 的析构会 wait 当前节点跑完（LocalFlowRunner.cpp:104-115）。当前那个 PlcWrite 照样发出，但没有审计。

② runImpl 在 FlowEngine::run 之后抛异常，例如 HImage 赋值抛 HException：runAndReport 的 catch 分支新建了一个空 res（LocalFlowRunner.cpp:323-331），栈上 TrialCommAccess 收集的记录全丢。

③ 设计允许在途试跑在用户变化复位后继续跑完（③-g）。结果回来时 Audit::record 取的是全局当前用户（Audit.cpp:116-119），真发会记到刚接班的「操作员」头上。项目已经踩过同类的「userChanged 槽序记错人」（RunWindow.cpp:1298-1306、ScopedAuditActor.h:4-13）。
EVID: src/10应用/main.cpp:933-941, 1246-1258, 391; src/07适配层/LocalFlowRunner.cpp:104-115, 323-331; src/00工程底座/Audit.cpp:116-119; src/00工程底座/Logger.cpp:217-226; src/09界面/运行画面/RunWindow.cpp:1298-1306; src/08权限/ScopedAuditActor.h:4-13; design ③-h, ③-g
FIX: 1. 派工时把 Audit::user() 抄进 TrialCommPlan（新增 strActor 字段）。
2. TrialCommAccess 的真发分支每调一次 pLive，就当场在工作线程上调 Logger::instance().audit(strActor, …)。Logger::audit 接受显式用户，只是入队，线程安全。内容写工位 / 节点 / 通道 / 地址与字数（或字节数）/ 成败，超长截断。
3. 界面侧那条「本次试跑真发 K 条」可以保留成汇总，但不再是唯一记录。
4. 自动复位的审计包在 ScopedAuditActor("系统（真发复位：原因）") 里记。
5. 补用例：派工后 logout，断言真发审计的用户是派工的那个人。

### [ui-safety-audit #4] (major) 打开真发的权限闸形同虚设，也没有与人无关的超时撤防
设计靠 PermGuard::require(EditFlow) 加二次确认来把关，但这道权限闸实际上什么也挡不住：
- 能看到编辑器工具栏的只有调机态（RunWindow.cpp:1273）；
- 没有 EnterSetup 能力的身份会被强制退回生产态（RunWindow.cpp:1289-1297）；
- 有 EnterSetup 的只有工程师和管理员，而他们同时有 EditFlow（Capability.cpp:25-29）；
- 所以 require 永远走 can() 分支直接放行（PermGuard.cpp:65-66），从不弹登录框。

③-g 的「闲置降权」复位也靠不住：闲置自动登出缺省是关的（IdleLogout.h:7）。

结果是：工程师打开真发后走开，只要产线还停着调机，开关就一直处在待发状态。之后谁在这台机器前按 F5（快捷键挂在试跑按钮上，EditorToolBar.cpp:63、EditorKeys.h:43）或 F7，都会真发，而且审计记在原来那位工程师头上。

对「真发到 PLC」这种能力来说，打开时不重新确认身份、打开后没有时限，都不够保守。
EVID: src/08权限/Capability.cpp:25-29; src/08权限/PermGuard.cpp:65-70; src/09界面/运行画面/RunWindow.cpp:1273, 1289-1297; src/08权限/IdleLogout.h:7, 38; src/09界面/编辑器/EditorToolBar.cpp:63; src/09界面/编辑器/EditorKeys.h:33, 43; design ③-d, ③-g, ③-j
FIX: 1. 打开时无论当前角色是什么，都强制重新输入口令：给 PermGuard 加一个 reconfirm(cap)，内部直接调 m_fnElevate，登录成功且 can(cap) 才放行。审计写明是谁确认的。
2. 加一个与闲置登出设置无关的撤防计时器：例如打开或最后一次真发后 10 分钟自动复位，或者 systemIdleMs() 超过阈值就复位（IdleLogout.h:38 现成可用）。审计原因写「超时撤防」。
3. 可选：打开期间把 F5 / F7 这类快捷键的真发改成先弹一次轻确认，或者只认鼠标点击。

### [ui-safety-audit #5] (major) 图集「模拟运行」的统计会把模拟读的 0 算进去，再用它定判定上下限
③-c 把只预览下的主站读定为「返回全 0、状态 Ok」，图集批跑又永远只预览。PlcRead 的 values 是多行输出，给判定和清单用（PlcReadTool.cpp:9-15、47-54）。

统计这一侧：
- BatchItemResult 只带 bRan / bOk / pDisplay，没有任何「含模拟读」标记（BatchRunner.cpp:47-56）；
- imageSetStats 只要 bRan 为真，就收下每一个有限值的检查项（ImageSetStats.cpp:13-25）；
- 这份统计直接喂给节点设置窗口判定页的「按图集」定限，以及调机「④ 判定」总表的实测列（main.cpp:482-493）。

今天 PlcRead 失败，不产出读数；改完之后，读数本身或者由读数算出的检查项会以 0 进入统计。「按图集」算出来的上下限就围着 0 走，一旦写进产线配方，会造成漏检或误杀。结果页只标注「模拟读」救不了这条路：批跑面板和定限流程都看不到这个标注。
EVID: src/06检测工具/07PLC读/PlcReadTool.cpp:9-15, 47-54; src/07适配层/BatchRunner.cpp:47-56, 110-112; src/07适配层/ImageSetStats.cpp:13-25; src/10应用/main.cpp:482-493; design ③-c, ③-e
FIX: 1. LocalRunResult 带出模拟读次数，以及受污染的节点集合（模拟读节点及其全部下游），BatchItemResult 原样带上。
2. imageSetStats 跳过受污染节点的检查项，批跑面板和判定页说明「N 项因含模拟读未计入统计」。
3. 或者给批跑的 plan 单独配一种读行为：主站读直接 Failed，文案写「图集模拟运行不读 PLC」。设计自己说过这是一行改动，按调用方区分即可。

### [ui-safety-audit #6] (major) 界面标识撑不起「真发开着」和「这一条被拦下」：提示区不能常驻一句，拦下的节点被画成绿色 OK
① 设计说开着时提示区常驻一句。但提示区每次 setHint 都会整句换掉，非 sticky 的 5 秒后自动清空（EditorToolBar.cpp:170-188）。sticky 在项目里另有专门语义：「全项目只有运行中那一句是 sticky，为真就表示运行提示还挂着」（EditorToolBar.h:66-69），作废分支正是靠 hintSticky() 判断要不要改写提示（FlowEditController.cpp:1364-1365）。所以常驻提醒如果写成 sticky，会被误当成运行提示并被下一句盖掉；写成非 sticky，5 秒就没了。

② 每次运行之后，被拦下的 PlcWrite / SendResult 状态是 Ok：
- 画布卡片、清单结果列、节点设置窗口的「本节点」胶囊都会显示绿色 OK（LocalRunHint.cpp:46-48、RunSummary.cpp:205-215、NodeSetupWindow.cpp:1042）；
- 能区分「拦下」和「已发送」的只有那句 5 秒尾句和底部合计。
编辑器开着真发、节点设置窗口永远只预览，两边交替跑时，工程师从常驻的界面上分不清上一次到底发没发。

③ 另外，MasterChannel::start 首连失败也返回 true（MasterChannel.cpp:331-337，CommPool.cpp:87-90）。开关打开成功不等于连上了 PLC，而试跑池的链路状态界面上哪里都看不到。
EVID: src/09界面/编辑器/EditorToolBar.cpp:170-188; src/09界面/编辑器/EditorToolBar.h:66-69; src/09界面/编辑器/FlowEditController.cpp:1344, 1364-1365, 1439; src/07适配层/LocalRunHint.cpp:46-48; src/09界面/编辑器/RunSummary.cpp:205-215, 231-253; src/09界面/节点设置/NodeSetupWindow.cpp:1042; src/04通信/MasterChannel.cpp:331-337; src/04通信/CommPool.cpp:87-90; design §4 P3
FIX: 1. 在 EditorToolBar 试跑按钮旁加一颗专用的红色 ElidedChip，写「真发已开 · 主站 N 条 / 已连 M 条」，状态每秒读一次试跑池。打开期间试跑按钮文字改成「试跑一帧（真发）」。提示区和 hintSticky 的语义一律不动。
2. 按节点给出持久标记：给流程清单行、卡片角标和胶囊加上「已拦截 N」或「已发出 N」，拦截用 ResultTone::Warn。flowRunFooter / nodeRunPill 常驻带上「拦下 N / 真发 K」。
3. 节点设置窗口的胶囊或提示写明「本窗口试跑始终不发送」。

### [ui-safety-audit #7] (minor) 结果作废或中途复位时，界面不告诉用户其实已经真发出去了
③-h 规定作废的结果也要记审计，但界面上什么都不说。现有的作废分支只在改名作废或 hintSticky 时写一句「结果已作废」，其余情况静默丢弃（FlowEditController.cpp:1356-1366）。

场景：开着真发点「试跑一帧」，PLC 已经写入。跑的途中用户切了工位（loadStation → leaveLocalResult ++epoch，818/723），或者点了「应用到运行」（它自己写的是「已应用并重建」，1243-1246）。这次结果被整条丢弃，提示区没有任何一句话告诉工程师「刚才已经写了 PLC」。

同样，③-g 复位时开关会弹起，但在途那一次仍按真发跑完。界面显示已经关了，实际上还在发。
EVID: src/09界面/编辑器/FlowEditController.cpp:1348-1367, 713-728, 818, 1243-1246; design ③-g, ③-h
FIX: 1. 作废分支里先看 result.outputs 有没有 bLive 项。有的话不管 hintSticky，都写一句错误色提示：「上一次试跑的结果已作废，但期间已真发 K 条（通道…），见审计」。
2. 复位时如果 m_pLocalRunner->busy() 且在途那次是真发，提示「真发已关闭；正在跑的那一次仍按真发跑完」。结果回来后再补一句实际发了几条。

### [ui-safety-audit #8] (minor) 用词与现有术语撞车：「预览」「模拟」在界面和代码里都已有别的意思
摸底报告已经点名要避开「预览」（owl_full_trialpreview.txt:30-31），设计仍然全程用「只预览」，标识符也是 TrialCommMode::Preview、ICommPreview、makeCommPreview、plan.pPreview。

现有含义：
- 运行画面的「预览」档是「相机脱离触发自由出图，期间不做检测、产线不出结果」，而且会停产；
- FlowEditController 里的 m_pPreview 是 PreviewStrip，m_strPreviewNode 表示预览条过滤的节点；在同一个类里再出现 plan.pPreview 或 Preview 模式，读代码的人极易混淆；
- 尾句「模拟读 M 次」里的「模拟」，界面上已经专指图集批跑「模拟运行」（第 ② 步），批跑结果里再出现「模拟读」会被理解成「模拟运行里读的」。
EVID: owl_full_trialpreview.txt:30-31; src/09界面/编辑器/FlowEditController.cpp:399, 790, 810; src/10应用/main.cpp:1040-1047; 09界面 现有字串「预览：相机脱离触发自由出图…」「先在调机态第 ② 步对图集「模拟运行」」; design §3 TrialCommMode/ICommPreview, §4 P3 尾句
FIX: 1. 代码改名：TrialCommMode::{Intercept, Live}，ICommPreview 改为 ICommDryRun（与 04 的 CommDryRun 同名族），pPreview 改为 pDryRun。
2. 界面措辞：
   - 拦下的写「拦下 N 条（未发送）」；
   - 读的写「读数用 0 占位 M 次（未读 PLC）」；
   - 真发的写「已发出 K 条」；
   - 文档里「只预览」统一改成「拦截模式 / 不发送」。

### [scope-tests #1] (major) 复位时机漏了「应用到运行」和「标定保存后重装」两条产线启动路径
③-g 只在「运行画面启动」「换型启动」两个 start 回调里（main.cpp:695-707 / 999-1009）排复位。但 assembleAndStart 无条件调 assembler.startAll（main.cpp:194），还有两处会走到它：编辑器 setApplyTopology（main.cpp:588-593，调机时在编辑器里点「应用到运行」，是最常见的动作，开关就在同一个编辑器里），以及标定向导保存后重装（main.cpp:952-954）。这两条路径把产线拉起来之后，开关仍亮着，试跑自有池也还连着。decideTrialComm 此后会判预览，所以不会真发，但池子一直占着连接：串口主站独占 COM 口，产线同名通道首连必失败，只能退避重连（MasterChannel.cpp:96-104 首连失败照样返回 true，不报错），产线 PLC 读写一直失败，直到有人手动关掉开关；TCP 主站则对同一台 PLC 多出一条长连接。设计里「≤一次试跑的残留」的估计只考虑了复位那一刻有请求在途的情况，这两条漏掉的路径会让残留变成没有上限。
EVID: main.cpp:180-199（assembleAndStart→assembler.startAll）；main.cpp:588-593（applyTopology）；main.cpp:952-954（CalibWizard 保存后重装）；main.cpp:695-707（设计只点名的 start 回调）；SolutionAssembler.cpp:518-522（startAll 先起 m_commPool）；MasterChannel.cpp:96-106
FIX: 不要按调用点逐个挂钩。复位应放在所有产线启动都必经的唯一入口：给 SolutionAssembler::startAll 加一个启动前钩子（由组合根注入），或者把复位写进 assembleAndStart，同时写进两个 start 回调的公共包装函数。设计的 ③-g 要把「应用拓扑」「标定重装」列进复位时机，R1 的残留说明也要改。另加一条单测：钩子注入后，任何一条路径调用 startAll 前都会先触发一次复位回调。

### [scope-tests #2] (major) 真发开关的前提条件正好撞上主站「停后不能再启」的已知缺陷，却被列为非目标
打开开关要求两件事同时成立：产线整体停着（③-d），且方案里至少有一条主站通道。按这个流程，用户先点「停止」，stopAll 会调 CommPool::stopAll，再到 MasterChannel::stop，把 m_pPendingTransport/m_pPendingProtocol 清掉（move 走之后置空）。联调完再点「启动」，start 回调只做 assembler.startAll，不重新 build，于是撞上「通道 X 已停止过，不能重复启动」，CommPool 整体回滚，产线起不来。只要产线在开开关之前跑过，这条流程每用一次就失败一次。设计把 task_44875ed9 放进非目标，等于交付一个用完就起不来产线的功能，做了也用不上。
EVID: MasterChannel.cpp:313-318、340-346；CommPool.cpp:82-101、111-117；main.cpp:695-707（start 回调只 startAll）；SolutionAssembler.cpp:705-716（stopAll→m_commPool.stopAll）；设计稿 §1 非目标、③-d
FIX: 二选一。(a) 把 task_44875ed9 定为本项的前置阻断项，先合入；(b) 本项里把「运行画面启动」回调改成：检测到 commPool 里有停过的主站通道时，走 assembleAndStart 重装（这和换型、应用拓扑是同一条路），不再只调 startAll。无论选哪个，都在打开开关的二次确认文案里写明「关开关后需重新应用/启动产线」。另补一条 TestCommInjection 用例：方案带主站通道（FakePlc），起、停、再起，断言成功。

### [scope-tests #3] (major) 「手点」在 runLocal 里没有可用的判据，设计没定义怎么把它传进来
③-e 和 decideTrialComm 都依赖「是不是用户手点」，但 runLocal 只有 bSelectTarget 一个布尔参数。头文件注释写的是「只有用户点出来的两个入口传真，自动重跑传假」，而主按钮「试跑一帧」onTrialRunClicked 调的是 runLocal(QString())，传的也是缺省 false，和自动重跑 runLocal(QString(), m_strAutoRunNode) 分不开。实现时如果复用 bSelectTarget，最主要的「试跑一帧」就永远真发不了；如果为了让它能真发去改缺省值，自动重跑就会真发，R4 的安全保证随之失效。设计 P3 只写了「请求带 plan（自动重跑强制预览）」，没给机制，decideTrialComm 的纯函数单测也发现不了接线错误。
EVID: FlowEditController.h:230-233（bSelectTarget 缺省 false 及注释）；FlowEditController.cpp:1257（试跑一帧传缺省）、1268、1276（运行到此/只跑本节点传 true）、473-479（自动重跑）、367/372（F5/F6 经 onRunToNode/onRunOnlyNode）
FIX: 给 runLocal 加一个显式参数，例如 enum class TrialOrigin { Auto, User }，缺省 Auto（安全侧）。只有 onTrialRunClicked、onRunToNode、onRunOnlyNode 三个入口传 User，bSelectTarget 保持原来的语义不动。plan 的计算抽成纯函数 trialPlanFor(origin, 开关, assembler.started(), bIsSlave)，这个函数就是 decideTrialComm 的调用方，单测覆盖 origin=Auto 在任何组合下都是 Preview。设计稿 P3 要写明这个参数。

### [scope-tests #4] (major) pComm 留空报「未配置通信」与产线口径相反：产线永远注入一个（可能是空的）通道池
TrialCommPlan 的注释写着「pPreview 空 = 方案没有 comm 段 → rc.pComm 留空，与产线同口径报『未配置通信』」，P1 测试还计划断言「没有 plan.pPreview 时仍是『未配置通信』」。实际上产线的 SolutionAssembler 对每个工位都会 setCommAccess(&m_commPool)，comm 段为空时，fromJson 得到零通道，但池子照样存在，算子拿到的 pComm 不是 nullptr。所以产线对一个带 PlcWrite、但 comm 段为空的方案，报的是「通道 X 不存在：本方案的 comm 段没有定义任何通道」。TestCommInjection 明文钉住了这一点。StationRunner.cpp:238 的注释和摸底报告第 8 条都是旧说法，设计把这个错误前提继承下来，还要用测试把它固化。这和目标 1「照产线的原文报错」直接冲突。
EVID: SolutionAssembler.cpp:138-151、203、411；TestCommInjection.cpp:34-47（「池是空的，但存在——pComm 不是 nullptr」）；CommPool.cpp:145-146；StationRunner.cpp:236-240（旧注释）；设计稿 §3 TrialCommPlan 注释、P1 测试条目
FIX: makeCommPreview 对空 comm 段也返回一个零通道的预览对象，查找失败时走 P2 抽出的共用 lookupError，文案与 CommPool 一字不差。pPreview 为空只保留给「没注入提供者」这一种情况（单测、无头场景）。P1 那条测试改成断言文案与 CommPool 用空 CommConfig build 后的 lookup 结果相同。顺手改掉 StationRunner.cpp:238 那句过时注释。

### [scope-tests #5] (major) pCalib 注入：缓存键没说要先解析相对路径，失败不缓存，三个请求组装点也都没列出填 strCalibration
(1) 标定向导保存的是相对路径（CalibWizard.h:36 savedRelativePath，写入见 main.cpp:948），CalibTable::load 内部先 resolveRecipePath，相对路径按 recipes/ 解析。设计的「路径 + 文件修改时间」缓存如果直接对 StationDef::strCalibration 取 QFileInfo，相对路径会按进程当前目录解析，文件找不到，修改时间恒为无效值。结果是重新标定后产线重装拿到了新标定（main.cpp:952-954），试跑却一直用旧缓存，两边口径不一致。${ENV} 变量同理。(2) 加载失败不缓存的话，改参自动重跑（300 ms 一次）和批跑的每一张图都会重读一次文件、打一条 warn。(3) ③-i 只说 LocalRunRequest 带 strCalibration，P3 却没有在 FlowEditController::runLocal、NodeSetupWindow::runLocal、BatchRunner 任何一处列出去填它。BatchRunner::start(flow, station, entries) 从 ImageSetPanel 调用，根本拿不到 StationDef，批跑里「像素转物理」会照旧每张 ConfigError、判 NG。
EVID: CalibTable.cpp:789-795；PathExpand.h:33-37；CalibWizard.h:36；main.cpp:942-956；StationRunner.cpp:46-58；FlowEditController.cpp:1293-1306；NodeSetupWindow.cpp:952-968；BatchRunner.h:40、BatchRunner.cpp:64-66、110-112；ImageSetPanel.cpp:115；RunWindow.cpp:1426-1433
FIX: 缓存键定为 abi::resolveRecipePath(str) 解析后的绝对路径，加上 QFileInfo(解析后路径) 的修改时间和文件大小。加载失败也按同一个键缓存，同一键只打一次 warn。P3 明确三处组装点都要填 req.strCalibration = pDef->strCalibration。BatchRunner::start/runSync 增加 strCalibration 参数（或改收一个请求模板），ImageSetPanel/RunWindow 的注入函数一起改。测试：用 Paths::setRoot 指到临时目录，写一个相对路径的标定文件，试跑断言 mm/px 生效；改写文件（用 QFile::setFileTime 显式推后修改时间）后再跑，断言取到新值；文件缺失时，断言 PixelToPhysical 的 ConfigError 文案与产线一致，且只有一条 warn。

### [scope-tests #6] (major) 真发审计在界面线程收尾时才记：换人之后记到新用户名下，执行器析构时整条丢失
③-h 把「每次含真发的试跑一条审计」放在编辑器 finished 处理里（排在世代判断之前）。Audit::record 取的是记录那一刻的 Audit::user()。③-g 又明确规定，用户变化（注销、闲置降权、换人）时在途的真发试跑继续跑完。这样一来，已经发出去的报文会被记成新登录的人，或者记成「未登录」，审计归属错了。另外，LocalFlowRunner 析构时会先 requestStop，然后 wait 当前节点跑完，再 delete 工作对象；当前节点可能正在真发，但 done 信号排队投到正在析构的 LocalFlowRunner 上，会被丢掉，finished 永远不会到，这次真发就完全没有审计。设计自己也说「字已经发出去了」，所以审计不该依赖结果能送回界面。
EVID: Audit.cpp:24-28（record 读当前用户）；Audit.h:12-17；Logger.h:112（audit(strUser,…) 可显式传用户、线程安全）；LocalFlowRunner.cpp:97-100、104-115；设计稿 ③-g、③-h
FIX: 派工时把 Audit::user() 抄进请求（例如 TrialCommPlan::strUser）。审计改在工作线程上、由 TrialCommAccess 在每次调用 pLive 之后当场写，用 Logger::instance().audit(strUser, …)，一条真发一条，或者在 runImpl 末尾汇总写一条。界面侧只负责显示，不再承担审计。测试：TestTrialComm 用假真通道跑一轮，调用中途切换 Audit::setUser，断言审计行上是派工时的用户；丢弃结果（不处理 finished）时审计行照样存在。

### [scope-tests #7] (minor) 「模拟读」只标了主站，从站读回的零和批跑统计都没标注，会污染「按图集」定出的上下限
③-c 只把主站读返回全 0 记为「模拟读」。从站读的是一张新建的试跑映像，没写过的地方就是 0（设计也这么写了），它同样不是 PLC 写进产线映像的真值，却不计数、不标注。更麻烦的是批跑：BatchItemResult 只留 bRan/bOk/pDisplay，不带 outputs，也没有模拟读计数；imageSetStats 把每张图 pDisplay->items 里的 CheckItem 全部收进统计，proposeLimits 再据此给判定页「按图集」定限。今天 PlcRead 判 Failed，下游拿不到值（NaN 在统计里被跳过）；改成预览 Ok 之后，读回的 0 会被当成实测值收进极值和均值，定出来的限就是错的，界面上看不到任何提示。
EVID: 设计稿 ③-c、R5；SlaveChannel.cpp:244-248（从站读直接读映像）；BatchRunner.cpp:47-56（fromLocal 丢弃其余字段）；ImageSetStats.cpp:13-25（CheckItem 全收，只跳过 NaN/Inf）；main.cpp:483-492（统计交给判定页定限）
FIX: 从站读也计入「模拟读」，TrialOutput 加 bSimulated 字段统一标注。LocalRunResult 带出模拟读计数，BatchItemResult 增加 nSimReads，imageSetStats 跳过「这一轮有模拟读」的样本，或者整张不计入，并在图集面板上给出提示。还有一个更保守的做法：批跑这类自动路径里，主站读直接返回 Failed 并附明确文案（③-c 里已经说过这是一行改动）。补测试：TestImageSetStats 加一条含模拟读的样本被剔除的用例。

### [scope-tests #8] (minor) 测试计划缺的关键用例，以及 P2 漏了暴露 makeProtocol
设计的测试只覆盖 TestTrialComm（全是假对象）、TestLocalFlowRunner 增补和 TestCommDryRun，以下几处用现有夹具就能测，却没有列：(1) TestFlowEngine：fnNodeStart 只对真跑的节点回调，停用的、只跑别的节点时被跳过的、Timeout、Aborted 都不应回调，顺序要对，不传参数时行为不变。节点归属全靠它，目前只有假对象测试。(2) 端到端「预览不上线」：FakePlc 有 requestCount()/peek()，可以用主站通道指向 FakePlc，预览跑完断言 requestCount()==0，真发时断言 peek 读到的字对；真发模式下从站通道仍走预览，FakePlc 不受影响；未知通道名在真发模式下的报错要列出全部通道，现在真发池只建了主站，如果把未知名路由给 pLive，列出的就只有主站，与产线不符，应当路由给预览。(3) TestBatchRunner：摸底 VERIFY 第 2 条的「批跑 5 张寄存器不变」被丢了；另外每张图都要新建一份预览，从站映像不能跨张沿用。(4) TestLocalRunHint、TestRunSummary 已经存在，「拦下 N 条」「模拟读 M 次」「真发 K 条」三句尾巴都没有用例。(5) decideTrialComm 只在 ③-e 提了一句，P1 测试清单里没有。另外，CommDryRun 要「持 makeProtocol 出来的协议对象」，但 makeProtocol 在 CommPool.cpp 的匿名命名空间里，P2 只抽了 lookupError 和两个编码报错函数。如果 CommDryRun 自己再写一份协议名到对象的映射，以后新增协议时预览这边就会返回空，这正是 R3 想防的文案漂移。
EVID: FlowEngine.cpp:105-128、129-151、187、205-206（各种跳过分支）；FakePlc.h:44-46；TestCommTools.cpp:56-88、407-442（从站/主站夹具）；CommPool.cpp:17-37（makeProtocol 匿名）、140-152；BatchRunner.cpp:58-69；TestLocalRunHint.cpp、TestRunSummary.cpp 存在；摸底 VERIFY 第 2、3 条
FIX: P1 补 TestFlowEngine 的回调用例和 decideTrialComm 全组合真值表。P2 把 makeProtocol（连同 makeTransport）挪到 CommPool.h 声明的自由函数，CommPool 和 CommDryRun 共用；TestCommDryRun 遍历 modbusTcp、modbusRtu、mc3e、pcLink、ascii 五种协议，断言预览对象非空；空字写入和空字节发送要返回 true，与 MasterChannel.cpp:401、410 一致。P2/P3 补 TestLocalFlowRunner 的 FakePlc 端到端用例（预览下 requestCount==0、真发时 peek 对得上、真发时从站仍走预览、未知通道的文案与完整配置的 CommPool 相同），补 TestBatchRunner 连跑 5 张 FakePlc 无请求，补 TestLocalRunHint/TestRunSummary 三句尾巴的用例。TrialCommAccess 的路由规则写进设计：未知通道名一律交给预览。
