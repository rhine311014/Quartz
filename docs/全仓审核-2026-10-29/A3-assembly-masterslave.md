# A3-assembly-masterslave 审核报告

区域：`src/01视觉内核/装配`（约 1.7 万行）+ `src/05主从`（约 4 千行）
工作树：`E:\DevelopmentTools\Quartz\.claude\worktrees\p3-visual`（p3-visual-system / d533c496）
方法：只读（Read / Grep / Glob），每条疑点都顺着调用方核了一遍，并在 `src/tests` 里查了有没有用例覆盖。

统计：严重 1 · 重要 3 · 次要 3

---

### 1. 件号汇总把从机的单调时钟和主机的单调时钟混在一起比：远程工位先到的件会被立刻判超时 NG，或者永远不超时
- 严重度：严重（合格判错）
- 把握：确定（两个时钟确实混用了；会不会出事取决于哪一站先上报）
- 位置：
  - `src/05主从/PartAggregator.cpp:68-71`（`p.nFirstUs = rec.nDoneTsUs`）、`:116-119`（`tick` 里算 `nNowUs - nFirstUs`）、`:23`（`nSpanUs`）
  - `src/05主从/RemoteExecutor.cpp:82`（`rec.nDoneTsUs = m.nDoneTsUs`，原样搬过来，没换算）
  - `src/05主从/SlaveAgent.cpp:94`（从机按**自己的** `rec.nDoneTsUs` 上报）
  - `src/05主从/TimeSync.h:72`：`toMasterUs()` 在生产代码里一处都没调
  - 调用方：`src/10应用/LinkAssembler.cpp:308-316`（远程、本机的记录都直接 `pAgg->submit(rec)`）、`:1081`（`m_pAggregator->tick(nNowUs)` 传的是主机时钟）
- 触发：主从线上，同一件的第一条记录来自远程工位（硬触发或连续触发的从机、本机工位比较慢时，都很常见）。`foundation::nowUs()` 是 `steady_clock`，MSVC 下从开机算起，两台机差多少全看开机时刻。
  - 从机开机比主机晚（从机时钟值更小）：下一拍 `tick` 时 `nNowUs - nFirstUs` 远大于 2 s，这一件当场按「超时」结算。本机工位全列进 `lstMissing`，`MissingIsNg` 判 NG；本机记录随后才到，被当成「迟到」丢掉，`nLate` 跟着涨。结果是只要远程先到，整件就判 NG。
  - 从机开机比主机早（从机时钟值更大）：差值是负数，永远到不了超时，只能等待汇总表攒满 256 件才被淘汰。缺席判定因此晚出 256 件，`nSpanUs` 也是一个没有意义的数。
- 依据：`TimeSync.h` 文件头自己写着「从机上报的每条记录都带着从机自己的时间戳……不折算的话……」，README ⑧ 也写「对时只报偏移……消费者自己加偏移」，但汇总这个消费者没有加。用例都在同一进程、同一个时钟上跑，照不出这个问题：`TestLinkAssembler.cpp:900` 直接塞 `nDoneTsUs = 1`，`TestPartAggregator` 用的是人工构造、互相一致的时刻。
- 建议修法：汇总改用主机这边的时刻。`submit` 加一个 `nNowUs` 参数，或由调用方按主机时钟盖到达时刻，不再用 `rec.nDoneTsUs`。另一个办法是在 `RemoteExecutor::dispatch` 里用 `TimeSync::toMasterUs` 换算后再交出去。

### 2. 界面改补偿量没有核品种：PLC 刚切了品种时，改动会写进另一个品种的补偿表
- 严重度：重要（补偿量落到错误的品种上，那个品种的对位结果整体偏移）
- 把握：确定（代码路径成立；时间窗口窄）
- 位置：`src/01视觉内核/装配/AsmRuntime.cpp:586-622`（`setOffset` 用的是 `m_vars.update`，不带品种参数）；调用方 `src/10应用/main.cpp:2190-2197`（`fnSetOffset` 也不带品种）
- 触发：检查器里显示的是品种 A，工程师正在改某组补偿。这时 PLC、机器人或 IO 发来一条带品种号 B 的动作：`AsmTriggerHub::fire` → `AsmRuntime::selectProduct`，引擎变量换成了 B。随后 `setOffset` 把值写进 B 的补偿表，立即落盘，审计也记在 B 名下（`:613` 取的是 `m_vars.product()`）。
- 依据：同一个类里的三个兄弟函数 `clearBias`（`:303-331`）、`clearPickSlot`（`:563-584`）、`setReference`（`:529-561`）都收 `strProduct`，并用 `updateForProduct` 在同一把锁里核品种。注释写得很明白：「PLC 刚换了品种就拒——不能清掉别的品种的…」（Q7 评审 A-M4 / B-Q1、Q9c-T6）。`setOffset` 漏了这道防线。`TestAsmVarsUndo.cpp:96-99` 只覆盖了「撤销」时换过品种会拒绝，正向修改这条路没有用例。
- 建议修法：`setOffset` 和 `fnSetOffset` 都加上 `strProduct` 参数，改用 `m_vars.updateForProduct`；品种对不上就拒绝并说明原因，口径与 `clearBias` 一致。

### 3. PLC 寄存器运动「请求 = 1」写失败时没有撤请求：PLC 可能已经收下并在走，而之后每一笔下发都会卡在第 0 相
- 严重度：重要（设备在动，软件却报「没发」；之后的下发全部失败）
- 把握：可能（取决于主站通道「写失败」时报文是否其实已经送到；ADR 0022 和另外两个驱动都认定这种情况会发生）
- 位置：`src/01视觉内核/装配/AsmPlcMotion.cpp:145-146`（`if (!writeOne(plcmap::kMoveReq, 1, pErr)) return false;`）
- 触发：写请求字时主站应答超时（04 通道的请求时限 ≤ 2 s，超时只断链），但 PLC 已经收到了「请求 1」：
  - PLC 按刚写进去的目标走过去，并置到位 1；视觉这边按配置错（`AsmErr::Config`）失败返回，没有把请求字撤回 0。
  - 下一笔下发在第 0 相等「到位清 0」。PLC 的请求字还是 1，到位字就一直保持 1，于是报「上一次的到位信号没清」，此后每一笔都失败，只能靠人去清。
- 依据：周期交换驱动对同一类情况专门处理了：`AsmCyclicMotion.cpp:266-273`「评审 A-I3：应答超时不等于没送到——尽力置停止位」；运动插件驱动也处理了：`AsmPluginMotion.cpp:139-146`「评审 A-I1：被拒时补发一次中止」。PLC 驱动这一相没有对应处理。`TestAsmPlcMotion` 之类的用例里没有找到「请求写失败」这条路径。
- 建议修法：请求 1 写失败时，尽力再写一次请求 0，报错文案改成「可能已送到，PLC 可能在走」，与周期交换驱动同一个口径。

### 4. 拆工位时间窗：PLC 命令字轮询、机器人请求监听没有在交出动作之后再看一眼「拆工位中」，中枢在 `fire` 下发之前的那一段里 `abort()` 也是空操作
- 严重度：重要（拆工位、重装期间平台还可能被带着动一轮；PLC 收到的「4 / 中止」与实际不符）
- 把握：可能
- 位置：
  - `src/01视觉内核/装配/AsmPlcPoller.cpp:181-227`：先查 `m_bQuiesce`，接着写「忙」状态（一次 PLC 往返，最长 2 s），然后才 `fire`。之后不再看
  - `src/01视觉内核/装配/AsmRobotListener.cpp:246-283`：同上
  - `src/01视觉内核/装配/AsmTriggerHub.cpp:83-125`：从抢到「忙」到写入 `m_nReqRunning` 之间夹着 `selectProduct`（读写引擎变量文件）。`:264-269` 的 `abort()` 读到 `m_nReqRunning == 0`，什么都不做
  - 对照：`src/01视觉内核/装配/AsmIoListener.cpp:255-260` 已经补了这个窗口（Q13e 评审 A-M7，`fire` 之后再看 `m_bQuiesce`，看到就 `m_pHub->abort()`），用例 `TestAsmTrigger.cpp:1956`
- 触发：`AssemblyAssembler::beforeTeardown`（`src/10应用/AssemblyAssembler.cpp:594-609`）的顺序是 quiesce → `hub->abort()` → 最多等 3 s → stop。如果轮询线程刚过了 quiesce 检查、正在写「忙」，`abort` 那一刻还没有在跑的请求，就是空操作。轮询随后 `fire`，动作（例如全流程闭环，要动平台）照常跑起来。拆工位等满 3 s，记一句「没收尾，照拆」，`stop()` 给 PLC 回 4 / 中止，而工位线程此刻可能还在下发运动。
- 依据：同一类窗口只在 IO 监听里修了。`grep quiesce src/tests` 显示 PLC 轮询和机器人监听都没有这个窗口的用例。
- 建议修法：PLC 轮询和机器人监听照 IO 监听补「`fire` 之后再看 quiesce，看到就 `m_pHub->abort()`」。中枢这边，`fire` 应在抢到「忙」时就记下请求号（或者加一个「待中止」标志，在 `requestRun` 之前检查），让 `abort()` 在这个窗口里也能生效。

### 5. 握手被拒后的重连不退避：TCP 一连上退避就归位，口令或版本配错时双方每 100 ms 重连、刷屏一次
- 严重度：次要（日志洪水、白白占用 CPU 和网络；功能本来就通不了）
- 把握：确定
- 位置：`src/05主从/LinkSession.cpp:57-60`（`tryConnect` 里 `open()` 一成功就把退避归位）、`:107-125`（`rejectHandshake` → `enterConnecting` 用的是刚归位的 100 ms）；`src/05主从/LinkWorker.cpp:51-61`（每次状态变化记一条 INFO）
- 触发：两台机口令或软件版本对不上。主机连上 → 发 Hello → 从机回 Ack{bOk=false} 并断开 → 主机 100 ms 后再连，循环往复，两端每一轮都记「握手被拒」WARN 和两三条状态 INFO，每秒十几到几十行。一个周末下来日志有百万行级。
- 依据：README ⑨ 的本意是「重连成功后归位」，表格写的是「100 ms 起，翻倍，封顶 5 s」，但这里拿「TCP 打开」当成了「成功」。`TestLinkSession` 的 ⑥ / ⑦ 只测了「连不上」和「连上并握手成功」，③ 只核了状态和报文里不带口令，没有用例覆盖「拒绝之后的退避节奏」。
- 建议修法：退避在 `goOnline()` 里归位，不在 `tryConnect` 打开成功时归位；`rejectHandshake` 走翻倍后的退避。

### 6. 待发队列里的一条在链路线程上被丢掉（没上线）时，`lastQueuedSeq` 不更新：停线前「等 Stop 应答」可能把没发出去的 Stop 算成已应答
- 严重度：次要（主机停线时返回的「应答了几台」和日志会多算；从机按自治照跑，下次起线时对账会管）
- 把握：可能（窗口很窄）
- 位置：`src/05主从/LinkWorker.cpp:113-126`（只有 `bSent` 为真时才写 `m_nLastQueuedSeq`）；消费方 `src/10应用/LinkAssembler.cpp:1245-1254`
- 触发：Stop 入队时链路还在线，链路线程排空队列前掉了线，`sendHere` 失败，这一条被丢弃，`lastQueuedSeq` 保持原值。如果这一轮链路起来之后还没有任何一条经队列发出去过（值为 0），`nLastAckSeq(0) < 0` 不成立，`bDone` 为真，计成「应答了」。
- 依据：`waitOutboxEmpty` 只表示队列空了，不表示发出去了。`lastQueuedSeq` 的语义是「发出去的最后一帧」，等的一方据此分辨不出 Stop 是不是被丢了。
- 建议修法：`LinkWorker` 再报一个「从队列里丢掉的条数」或代号，`sendControlToSlaves` 入队前后对比；也可以让 `send` 交回这一条的排队号，链路线程按排队号记下「发出 / 丢弃」的结果。

### 7. 线上和文件里来的大数直接 `static_cast` 成整数，没有判范围（未定义行为）
- 严重度：次要
- 把握：确定（需要对端或文件给出超范围的值才会触发）
- 位置：`src/05主从/LinkMessage.cpp:77`（`toU64`：只判了负数）、`:327`、`:429`、`:608`、`:626-630`（`static_cast<qint64>(d)`）、`:281` / `:436` / `:486` / `:506`（`static_cast<quint32>(d)`）；`src/01视觉内核/装配/AsmVars.cpp:161`（`getMark` 的 `tsMs`）；`src/01视觉内核/装配/AsmCalibStore.cpp:163`（`ts`）
- 触发：对端（版本不同的从机或主机，或者坏报文过了 CRC）在 `partNo`、`doneTsUs`、`ackSeq` 等字段给出 ≥ 2^63 或 ≥ 2^64 的数，或者手改的引擎变量文件里 `tsMs` 写成 `1e30`。浮点转整数超出范围在 C++ 里是未定义行为，MSVC 上会变成 `0x8000…`。件号变成一个很大的错号会让汇总当成另一件，`ackSeq` 错了会让 Stop 的应答判断失真。
- 依据：同一个文件里 `msOf()`（`AsmVars.cpp:83-90`）的注释写着「先判范围再转整数（超出 qint64 的转换是未定义行为）」，心跳的 `line.code` / `bits`（`LinkMessage.cpp:522-526`）也都判过范围，这几处却漏了，口径不一致。
- 建议修法：照 `msOf` 的写法先判 `[0, 2^53]` 的整数范围，越界就按报文或文件坏了拒收。

---

## 违反模块规定

1. **05主从 README 约束 ⑧**：原文「**对时只报偏移，绝不动本机时钟。**……**消费者自己加偏移**」；`TimeSync.h:7-9` 也写「从机上报的每条记录都带着从机自己的时间戳……不折算的话……」。
   违反位置：远程记录 → 件号汇总这条消费链没有换算（`RemoteExecutor.cpp:82` 原样搬运 → `LinkAssembler.cpp:316` 直接 `submit` → `PartAggregator.cpp:70` 拿它和主机时钟比）。全仓没有一处调用 `TimeSync::toMasterUs`。见问题 1。
2. **05主从 README「几个已经定下的数」表 + 约束 ⑨**：原文「退避 | 100 ms 起，翻倍，封顶 5 s」「⑨ 重连成功后退避必须归位」。
   违反位置：`LinkSession.cpp:60` 在 TCP 打开时就归位，握手被拒的循环永远停在 100 ms，不翻倍。见问题 5。
3. （提示，不算违反）`src/01视觉内核/README.md` 的文件表完全没有 `装配/` 子目录，约 1.7 万行代码的线程、所有权、分层约定只散落在各头文件和 `装配/CMakeLists.txt:2` 的一句注释「可含 00、01abi、02、03、05，不可含 04」里。已核：装配没有包含 04 的头，也没有 QtGui / QtWidgets，这两条都守住了。05主从 也没有包含 04。

---

## 覆盖范围

**`src/05主从`：.cpp 全部通读**
- LinkSession.h/.cpp、LinkWorker.h/.cpp、SlaveAgent.h/.cpp、RemoteExecutor.h/.cpp
- PartAggregator.h/.cpp、PlcPartSource.h/.cpp、TimeSync.h/.cpp
- LinkFrame.h/.cpp、LinkMessage.cpp、LinkConfig.cpp、LocalExecutor.cpp、PartSequencer.h、README.md
- 没细读：LinkMessage.h、LinkConfig.h、IStationExecutor.h、LocalExecutor.h（只是声明）

**`src/01视觉内核/装配`：通读**
- AsmCyclicMotion.h/.cpp、AsmCyclicMap.cpp、AsmPlcMotion.h/.cpp、AsmPlcCodec.cpp、AsmPluginMotion.cpp、AsmStageMotion.cpp、AsmMotion.h
- AsmRobotDrive.h/.cpp、AsmRobotProtocol.cpp、AsmRobotListener.cpp、AsmLineIo.h
- AsmPlcPoller.h/.cpp、AsmIoListener.h/.cpp、AsmTriggerHub.h/.cpp
- AsmRuntime.h/.cpp、AsmVars.h/.cpp、AsmCalibStore.cpp、AsmEwma.cpp、AsmStepCore.cpp
- AsmToolsSteps.cpp、AsmToolsCalib.cpp、AsmToolsPick.cpp、AsmPick.cpp、AsmPipeline.cpp、AsmToolsAction.cpp、AsmToolsSlot.cpp
- AsmMachine.h/.cpp、CMakeLists.txt

**部分阅读**
- AsmToolsCompute.cpp（230-356 行：判定、运动输出、瞄准令牌）
- AsmTrunk.cpp（1-200 行：主干规格、门、段）
- AsmSimStage.cpp（90-169 行）
- AssemblyDef.cpp（只 grep 了解析与校验：基址、轮询周期、超时、超限）
- AsmCalibCore.cpp（只 grep 了除法与分母检查）

**没有读（证据不覆盖）**
- AsmAutoTune、AsmCreate、AsmDxf、AsmReplay、AsmSceneRenderer、AsmSlots、AsmTrace、AsmTypes、AsmToolRegistry、AsmCompute.cpp
- AsmCapsule.h、AsmToolHelpers.h、AsmCalibCore.h、AssemblyDef.h 等头文件

**为了核调用方而读的范围外代码（只取片段）**
- `src/10应用/LinkAssembler.cpp`（汇总接线、tick、`sendControlToSlaves`、链路停止顺序）
- `src/10应用/AssemblyAssembler.cpp:560-619`（拆工位顺序）
- `src/10应用/main.cpp:2188-2197`（`fnSetOffset`）
- `src/10应用/CommLinkTransport.cpp`（writeAll / readAvailable）
- `src/00工程底座/Clock.h`、`src/01视觉内核/StationRunner.cpp`（grep 了回复路径）
- `docs/adr/0016`、`docs/adr/0022`、HC13 原子写设计
- `src/tests/` 下 TestLinkSession、TestAsmVarsUndo、TestAsmTrigger、TestLinkAssembler 的相关段落

**专门核过、没发现问题的重点项**
- 周期交换：序号 0 不算指令、回显 + 1 跳过 0、避开悬着的序号、停止位单独清再等就绪、各失败路径都置停止位、单调时钟按片睡。
- 机械手 MOVE 不重发、迟到行读位姿核对。
- PLC 命令字和 IO 四相握手的写序（结果 → 错误码 → 状态 / 完成）。
- 链路出站队列和失联缓冲都是「先看不摘」。
- 瞄准令牌：计算 / 全流程开跑时作废，收敛或计算成功时记下，复检用掉一次，全流程里的复检默认不学。
- 中枢的品种切换和动作共用同一个「忙」，动作在跑时不能换品种。
- 运动超时一律用单调时钟；AsmCalibStore 和 AsmVars 用 QSaveFile 原子写（HC13 设计里明确不要求 `.bak`）。
