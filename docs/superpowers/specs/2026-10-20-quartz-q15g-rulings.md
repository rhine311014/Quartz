# Q15g 取舍记录（Ruling）：OPC UA 插件与结果布局查询（2026-10-20）

> 代码注释里的「Q15g-Pn」「Q15g 评审 …」在这里查。每条的格式：**做了什么 — 为什么 — 如果错了代价是什么**。
> 设计 `docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md`（R1–R7），计划 `docs/superpowers/plans/2026-10-20-q15g-opcua.md`，摸底台账 `survey-merlic-opcua.md`。

## 1. 任务完成记录（提交区间与闸门）

- 开工：Q15f 本地提交之后，同一工作树 `.claude/worktrees/q15-comm`。
- P1–P4 写完后两份整分支评审（A 正确性 / 健壮性、B 设计 / MERLIC 一致性 / 用例 / 文档）：严重 3 条（A-S1 库先超时留下野上下文、A-S2 异步结果每 1 s 才发、B-S1 Sync 时限多算 30 s）、重要 12 条，全部按下面 G-e、G-l、G-o…G-u 修掉；open62541 1.4.14 的行为都对过库源码（`vcpkg/buildtrees/open62541/src/v1.4.14-…`）。
- 变异 54 处（插件 47、纯逻辑 3、宿主 3、工具头 1）：51 红；3 处等价——O12（负时限去掉钳位：转成无符号加到此刻回绕成「已过期」，效果同钳到 0）、O36（插件这边的清单去重：宿主已去重，插件那份只兜底）、O44（删掉 HasEventSource 引用：库本来就顺 HasComponent 往上交，见 G-u）；O40（只变状态码也发 StateChanged）首轮存活，补换型时的 StateChanged 断言后变红。
- 收尾闸门：干净重建 0 警告 0 错误；全量 4252 例两遍（第一遍 1 例偶发红：Q6-T7 精度页底栏那句读早了一拍，Q14b 起就有的用例竞态，孤立连跑 10 遍 2 遍红；用例改成等底栏换过来，连跑 20 遍全过）；改完再跑第三遍：只有 `TestDisplayOutletGain`（性能比例，界面线程占用只降到约 1/4、要求 1/10）红，Q15e 已记为机器周期性干扰下的环境偶发，单跑 5 遍全过；i18n 0 / 0；节点健康 8 节点 PASS（方案副本，图片目录见记忆）；通讯插件脚手架演练正常；OPC UA 端到端连跑 10 遍全过。

## 2. 取舍（Ruling）

- G-a 用本机 vcpkg 已装的 open62541 1.4.14（C 库，MPL 2.0），只有插件链它，主程序不链；open62541.dll 拷到 quartz.exe 旁边（Windows 按程序目录找依赖），不进 `plugins/comm` — 宿主把 `plugins/comm` 里的 DLL 都当插件加载，放进去会在「添加」菜单里出一个加载不了的条目 — 代价：部署要多拷一个 DLL（构建后自动拷；仓库里没有打包脚本，手工打包时记得带上）；没装 open62541 的机器上 CMake 跳过这个插件（不报错）。
- G-b 只提供 SecurityPolicy None + 匿名；缺省只听 127.0.0.1，改成别的地址校验黄色提醒 — 本机库没编加密（vcpkg 没装 mbedtls / openssl），MERLIC 缺省恰好关 None；要加密得重装 `open62541[mbedtls]`（要下载，交用户定）— 代价：照 MERLIC 缺省配置（只开加密策略）的客户端连不上，要改成 None；对外请走 VPN。
- G-c 手搭同名节点、不建官方类型：BrowseName / 层级 / 字符串 NodeId 照 MERLIC 截图（`ns=1;s=1.Recipe.3.IsPrepared` 这类，客户端可以「算 NodeId」）；类型一律内建（配方号、作业号、结果号都是 String，同 VisionCompanion 的写法）；对象类型 BaseObjectType / FolderType —
  缺 Machine Vision nodeset 与完整 ns0，生成不了官方类型；按 BrowseName / NodeId 找节点的客户端（PLC 多半如此）照样能用 — 代价：按类型定义（VisionSystemType、RecipeIdExternalDataType…）做强类型的客户端要放宽；命名空间 URI 是 Quartz 自己的（不冒充 OPC Foundation / MVTec 的 URI）。
- G-d 错误用普通事件 `QuartzErrorEventType{Code, Brief, Message, Cause}` 发（Severity 按码的 S 位），不做报警与条件 — 库没有 A&C — 代价：没有「要客户端确认才消失」；客户端订阅这个事件类型自己处理。
- G-e 方法一律异步，在插件线程里取出、排进宿主动作队列、等 ActionDone 再回（最多 30 s）；状态不对先按宿主快照现判、回 BadNotExecutable — MERLIC 的方法不阻塞服务器；宿主的动作本来就是异步的，ActionDone 带作业号。
  **改正（Q15g 评审 A-S2）**：原文写「比 MERLIC 晚一个界面线程往返（几十毫秒）」不对——1.4.14 只在每 1 s 一次的「查异步超时」周期回调（`ua_server_async.c` 的 `checkTimeouts`）里把异步结果发给客户端，当场回的方法平均也晚 0.5 s、最多 1 s。现在建好服务器后用公开接口 `UA_Server_changeRepeatedCallbackInterval(server, 1, 5 ms)` 把这个回调改成 5 ms（它是服务器的第一个定时器、号固定是 1；按库版本 1.4 守卫，换版本编译直接报错提醒重核），不改库、不下载；用例「method answers come back within milliseconds」钉住（每次往返 < 300 ms）。
  — 代价：依赖库的一个内部事实（定时器号）；「准备配方」回来时已经准备好（MERLIC 只表示已排队，`IsCompleted` 照实写）。
- G-f `GetResultListFiltered` / `GetRecipeListFiltered` 简化：过滤只认作业号 / 结果状态 / 是否准备着，结果交号的数组（`ResultIds` / `RecipeIds`，String[]），细节再用 `GetResultById` 取；不做 Handle 与分页缓存；入参删到各 4 个（MERLIC 是 6 个 / 12 个结构型入参）— 不做结构型数据类型就交不了 `ResultDataType[]`；MERLIC 说这组方法本就不给 PLC 用 — 代价：照 MERLIC 签名写的客户端要改这两个方法的调法（按 MERLIC 的个数调回 BadTooManyArguments）。
- G-g 结果内容 `ResultContent` 是 Variant 数组（按结果里的次序，无效的项是空 Variant）；`namedResults` 开时是 `名=值` 的 String 数组（没有 NamedResultDataType 结构）— 同 G-c — 代价：命名结果要客户端自己拆。
- G-h 配方对象 `Recipe.<号>` 的号 = Quartz 方案库的配方号（从 1 起）；JobExecutor 同号 — 对齐 MQTT / REST 已定的口径 — 代价：照 MERLIC（从 0 起）写的客户端要改号。0 号见 G-q。
- G-i 结果布局用宿主「此刻的结果区清单」（装配着的那个方案的），清单换了宿主发 LayoutChanged — Quartz 只为当前方案算清单；为没准备的方案算要装配一遍 — 代价：见 G-r。
- G-j 不做作业参数：不建 `SetJobParameters`（MERLIC：配方没有输入参数就不建它）、`Parameters` 非空回错误 — 同 MQTT / REST（Q15d D-e；REST 的 `parameters` 非空同样不执行）— 代价：OPC UA 上不能临时改参数。
- G-k 插件线程轮流 `waitEvent(≤ 5 ms)` 与 `UA_Server_run_iterate(false)`，不另起服务器线程 — 一条线程碰 open62541 与宿主表，不用加锁；5 ms 的轮询对 OPC UA 的毫秒级订阅够用 — 代价：空闲时每秒约 200 次轮询（CPU 可忽略）。
- G-l **插件是唯一的超时裁判**：动作等 ActionDone 30 s（没结论 Error = −0x2D20）；Sync 在 ActionDone 之后才开始按时限等结果、Deque 出队从调用起按时限等（等不到 Error = −0x2D21）；时限（设置项与 Timeout 入参）一律钳到 [0, 100 s]；库这一侧的 `asyncOperationTimeout` 设 1 h，只防万一；每个在途还按库给的截止换算成单调时钟、提前 2 s 兜底先回。
  **改正（Q15g 评审 A-S1 / A-I5 / B-S1 / A-S2）**：原文「0 当成立即超时、秒回 BadTimeout」的原因写错了——0 时 `checkTimeouts` 一开头就返回，**连结果都不发**，客户端等到自己的请求超时才报 BadTimeout；结论（不能设 0）不变。原来 Sync 的截止是「发起 + 30 s + 时限」、入参 Timeout 不钳（可超过库的 120 s，库先超时、释放上下文后插件再回就是野指针、还会吞掉出队的结果），都已改掉。
  — 代价：已知限制两条（1.4.14 没有通知钩子）：客户端发 Cancel、或系统时间往前跳超过 1 h 时，库会先回客户端并释放这个调用，插件这边最多再挂 130 s，期间出队的结果可能被这个已取消的调用吞掉一条。
- G-m 这个插件的 CMake 里关掉 vcpkg 的 applocal（`VCPKG_APPLOCAL_DEPS OFF`），open62541.dll 由我们自己拷到 exe 旁 — applocal 会把依赖拷到插件 DLL 旁（plugins/comm），宿主把它当插件加载、出厂插件用例报「缺少导出函数」（实测撞到）— 代价：以后加依赖第三方 DLL 的插件都要照这样关掉（SDK §10 写明）。
- G-n 界面接管 = MERLIC 的 FrontendAccess：视觉状态机写 Preoperational、FrontendAccessModeStateMachine 活动、SystemInfo 号 100，方法一律 BadNotExecutable — 接管期间远程命令本来就不执行（Q13a）— 代价：事件照发（MERLIC 在 FrontendAccess 里停发全部输出事件），与 MQTT / REST 一致。
- G-o （Q15g 评审 A-I3）节点管理服务一律拒：缺省访问控制的 `allowAddNode / allowAddReference / allowDeleteNode / allowDeleteReference` 换成恒假 — 1.4.14 缺省全放行、本机库编了节点管理，匿名客户端能删插件建的节点、毁掉簿记 — 代价：无（插件自己走库的管理员会话，不受影响）。
- G-p （Q15g 评审 A-I4 / A-M6）入参照方法声明核：个数不对 BadArgumentsMissing / BadTooManyArguments；类型不对（不做隐式转换）或字符串不是 UTF-8 回 BadInvalidArgument（带逐个入参的结果）；空 Variant 一律放行、当「没填」— 1.4.14 对异步方法节点不核入参；PLC 把配方号按 Int32 传时原来被当成「没带」，按此刻准备着的配方开跑而不报错 — 代价：比库对同步方法的核对略宽（空 Variant 放行），文档写明「不填就传空串或空值」。
- G-q （Q15g 评审 B-I1，同 REST 插件）跑的方案不在方案库（准备着的号是 0）、产线在就绪 / 运行中时，对外当成「0 号配方准备着」：补 `Recipe.0`（名字「当前方案（不在方案库）」）与 `JobExecutor.0`，`PreparedRecipeIds = ["0"]`；之后只要准备着的号还是 0 就留着（停机 / 复位不重建执行器）；`Recipe.0.Prepare` 回 −0x2D01（不在方案库准备不了）；起作业带 `recipeId: 0` 让宿主核对 — 不然没接换型管理器时 VisionCompanion 整块用不了 — 代价：0 号的 RecipePrepared / RecipeUnprepared 事件由插件按差别发（宿主对 0 号不发）。
- G-r （Q15g 评审 A-I2 / B-I3 / B-I4 / A-M2 / A-M3 / A-M5）结果区清单所有执行器共用一份、**就地更新**：清单没变什么都不做（宿主也去重，同一份清单不再发 LayoutChanged）；名字类型都没变的 `Result.<i>` 不动、只改名的只改 DisplayName、类型变了才删了重建；配方表增量同步（只删没了的号、只建新来的号）；每个执行器都有自己模式的全部方法（Sync 的 `StartSingleJobSync` 也是），不活动的调了回 BadNotExecutable；结果按**名字**对位写进 LatestResult / Sync 出参（对不上 / 类型不符写 BadNoData / 空值，不留上一件的值），Sync 的出参个数按发起时的清单；执行器不活动时清空它的队列，只有准备着的执行器的结果进队 — 节点整删重建会让采样间隔 0 的监视项静默失联（1.4.14 把这种监视项挂在节点自己身上）— 代价：不活动的执行器的 LatestResult 形状随此刻的清单变（值留着上次的）。
- G-s （Q15g 评审 B-M3）码表：0x2D01 没执行（号写错、作业参数非空、0 号准备）、0x2D10 + n 宿主当场拒（0x2D12 实例在停、0x2D13 字段不对、0x2D14 宿主已退出、0x2D15 在途太多；只监视的在这之前就回 BadUserAccessDenied）、0x2D20 动作 30 s 没结论（同 MQTT）、0x2D21 等结果超时（本插件独有）；方法状态码一律 Good、看 Error（照 MERLIC），只有 OPC UA 层面的问题（状态不对、权限、入参）用 Bad 状态码 — 原来动作超时回 BadTimeout、等结果超时用 0x2D20，与 MQTT 的 0x2D20 不同义 — 代价：无。
- G-t （Q15g 评审 A-I1 / B-I2 / A-M4 / B-M1）状态按快照：StateChanged / RecipePrepared / RecipeUnprepared 到了一律重读宿主快照（事件里的 `to` 可能已旧），映射后的状态真变了才发 StateChangedEventType、哪个状态机变了才写哪个的 LastTransition（只变状态码不发）；方法的可调判断与「执行器是否活动」另读快照现判；事件带 `dropped` 时记警告并重读状态、配方表、清单（同 MQTT）— 代价：每个方法调用多一次宿主查询（微秒级）。
- G-u （Q15g 评审 B-I4）事件的来源节点照 MERLIC 的 SourceName：StateChanged = `VisionStateMachine`、错误 = `VisionSystem`、其余 = `AutomaticModeStateMachine`；来源节点都是 VisionSystem 的子孙，1.4.14 的事件顺 Organizes / HasComponent / HasEventSource / HasNotifier 逆向往上交，订阅 VisionSystem 的客户端照样全收（变异 O44 删掉 HasEventSource 照样收到，核过库源码）；
另外 VisionSystem → 视觉状态机 → 自动模式状态机一路加 HasEventSource 引用，只为按通知层级浏览的客户端（投递不靠它）；`VisionSystem` 的 BrowseName 放 ns=1（同 MERLIC 的 `1:VisionSystem`）— 代价：事件类型的 NodeId 仍是 `ns=1;s=1.EventTypes.<名>`（MERLIC 是 ns=2 的数字号，见 G-c）。
