# HC13 审计缺口加固 — 设计

> 2026-10-21。来源：用户请对照公众号文章《用 WPF + MVVM 搭建一套工业视觉检测软件框架》审计项目（三路只读核查，报告在会话 scratchpad `audit_article/`），
> 我列了五条「建议先修的」，用户 22:09 回「全部修修完之后我来找工控运行」——五条全做，做完交用户在工控机上跑。
> 切片前缀沿用架构线 **HC**（HC1–HC12 已结项），本轮 HC13。用例名英文、前缀 `HC13-`。

## 0. 范围

| # | 缺口（审计原话） | 本轮做什么 | 段 |
|---|---|---|---|
| 1 | `Solution::save` 用 QFile + Truncate 非原子，流程文件全配方共用，断电半截全挂；无 `.bak` | 原子写 + 留一份 `.bak`；开机 / 换型读坏了退回 `.bak` 并报警 | P1 |
| 2 | 停线 / 起线 / 重装在界面线程同步等（最长十几秒冻结，停止按不下） | 停线里的纯等待（停监视器 / 相机 / 工位）与开真相机挪出界面线程（界面线程在排除用户输入的局部循环里等）；工位先全部喊停、相机并行停。**起线、拆工位钩子、关通道 / 关设备仍在界面线程**（见实施差异与验收记录的最坏值表） | P2 |
| 3 | 丢帧只计数不报警、不转 NG / 缺件（硬触发丢一帧 = 一件没检） | 触发型工位丢帧出「漏检」记录（按 NG 走全部出口）；报警台账报「漏检 / 采集侧丢帧」 | P3 |
| 4 | 没有超过 5 分钟的长跑记录；soak ⑤ 用工作集、② 不含 SPSC 丢帧；HalconAcqCamera 取图线程没崩溃守护 | 修两条判据；取图线程装 CrashGuard + 顶层兜底；给工控机的 24 h 长跑脚本与说明 | P4 |
| 5 | CSV 公式注入 + 界面线程导出；MQTT 断线丢结果；日志级别写死 / 不按日期滚动；报警只在内存、确认不审计 | 四项逐个补 | P5 |

**不在本轮**（审计表里有、但不在用户点的五条里）：守护进程 / 自动重启、S7 / FINS、xlsx、MySQL、IInferenceEngine 落地、DisplayWorker 接线、
日志结构化字段、报警推 PLC / MES、MVVM 大部件拆分、相机删除 / 热增量。验收记录里列为遗留。

**有意不改的取舍**（审计时已说明）：零拷贝共享帧（用户决策 6）、DL 节点各自持模型（P7-a）、悬停取样在界面线程（Q5-R5）、审计日志不滚动。

---

## P1 方案原子写与备份

**R1-1 写法**：`foundation::writeFileAtomic(strPath, bytes, bKeepBak, pErr)`（00工程底座，QtCore）：
`QSaveFile` 写临时文件 → `commit()` 前若目标已在且 `bKeepBak`，把目标**复制**成 `<path>.bak`（覆盖旧 bak；复制失败只记警告、不挡保存）→ `commit()` 原子替换。
失败时目标文件一字不动（QSaveFile 的语义），临时文件由 QSaveFile 丢弃。原来 flush / close 后再查 error 的那套检查由 commit 的返回值兜住。

**R1-2 谁用**：`Solution::save`（方案与流程文件都经它）与 `RecipeDoc::save`（配方；原来是 QSaveFile 但没查 write 的返回值、也不留 bak）。
其他写 JSON 的出口逐个核过（实施时）：`StorageConfig` / `UserStore`（自带 .bak）/ `CommPluginModel` / `RecipeCatalog` / `RecipeManager` / `AsmVars` / `AlignDataFile` /
`CalibTable` / `TemplateVersions` / `UiDoc` 早就是 QSaveFile——**`Solution::save` 是唯一的非原子出口**，审计点的正是它。训练摘要、诊断包、评测报告是可重建产物，不动。

**R1-3 读坏了退 bak**：`Solution::loadWithBackup(strPath, &bUsedBak, pErr)`：主文件打不开 / JSON 坏 / fromJson 拒 → 试 `<path>.bak`；bak 读成功返回真、`bUsedBak = true`、
`*pErr` 写主文件坏的原因（调用方报警用），并把方案**置脏**（下次存盘就把主文件修好）。bak 也坏 / 不在 → 返回假，原因写主文件的。
**格式太新**（`formatTooNew`）不退 bak——那不是损坏，是用旧程序开新文件，退回旧备份会静默丢掉新内容。

**R1-4 调用点**：开机读方案（main 的开机配方）与换型读流程（RecipeManager 读方案的那一处）改用 `loadWithBackup`；用了 bak 时报警台账记一条
（警告级，「方案文件损坏，已从备份载入：<原因>」）并记审计。别的读方案入口（设备窗口导入、编辑器打开）是人在场的交互，不自动退 bak。

**验证**：`HC13-atomic-write`（写成功 → 内容对、bak 是上一版；目标只读 / 目录不存在 → 失败且目标不变）、`HC13-save-keeps-bak`、
`HC13-load-falls-back-to-bak`（主文件截一半 → 读 bak、置脏、原因非空）、`HC13-load-too-new-no-fallback`、`HC13-load-both-bad`。

---

## P2 生命周期的慢等待离开界面线程

### 现状（审计核实）
`LineRuntime` 只在界面线程用，停线链 `lineStop → SolutionAssembler::stopAll` 在界面线程同步跑：监视器停（等重连最长 10 s）、相机控制锁 tryLock 3 s、
每台相机 stopGrab（3 s / 台，串行）、每个工位 stop（join，3 s / 个，串行）。起线 / 重装：`build()` 里逐台 `open()`（GigE 0.5–2 s / 台，掉线时更久），
`startAll()` 里逐台下发触发特征 + startGrab。六处 `reassemble` 调用点与换型都按同步返回值做回滚——**改成异步回调的波及面太大**（每条都是评审过的流程）。

### 做法
**R2-1 两件事分开**：①缩短等待（并行 + 共用截止），对所有模式都生效；②等待期间界面线程不冻（只在界面模式生效）。

**R2-2 并行停工位**：`StationRunner::requestStop()`（只置停止 / 本轮中止标志、唤醒等上膛、停队列；幂等、不 join）。`stopAll()` 先给全部工位 requestStop，再逐个 `stop()`——
各工位同时收手，总等待 ≈ 最慢的那个当前帧，而不是「前一个停完后一个才收到停止、期间还在排空自己的队列」的总和。中毒判定（3 s 强杀）照旧逐个。

**R2-3 并行停相机；开相机逐台离开界面线程**：`stopAllLocked()` 里各台相机的 `stopGrab()` 放到各自的临时线程上同时做、等全部返回（每台只碰自己那台相机）。
`build()` 里非模拟相机的 `open()` **逐台**经 R2-4 离开界面线程，不并行——实施时核出两条理由：①内存闸门的保证是「超额控制在一台相机之内」（池在 open 里建，
并行开会先把一批池全建出来再查闸门）；②开相机与工位、扇出、帧账的计算交织在一个循环里，拆出预开阶段要复制一遍池块算式。启动不冻（R2-4）才是缺口本身，快慢是次要的。
`startAll()` **整段留在界面线程**：起流会在调用线程上建采集线程的宿主对象（QThread 的线程亲和随创建线程），挪到临时线程上就是让 Qt 对象住进一条会退出的线程。
（评审 B-I6 更正：初稿写「单台几十毫秒」不对——`startAll` 里还有通道起、每个工位 `StationRunner::start` 的流程实例化（读形状模型 / DL 模型，20 MP 重训可到数秒），
相机掉线时下发特征要等 SDK 超时；这些仍冻界面，最坏值列在验收记录里。）开模拟相机（`Sim`）照旧在调用线程上做；停的那一段整个在临时线程上（含模拟相机的
stopGrab：它与 WorkerHost 的 stop 任意线程可调——评审 A 已核）。

**R2-4 界面线程不冻：`foundation::ResponsiveWait`**（00工程底座，QtCore）：
```
template <class Fn> static void ResponsiveWait::run(const char* szWhat, Fn&& fn);
static void setEnabled(bool);   // 组合根在界面模式 app.exec 之前开、exec 返回后关；无头 / 用例缺省关
static bool active();            // 局部循环进行中（关窗、统计据此避让）
```
- 启用、在主线程、且不在另一个 ResponsiveWait 里：`fn` 放到一条临时线程上跑，主线程进 `QEventLoop::exec(ExcludeUserInputEvents)` 等它跑完（完成经排队调用退出循环）；
  否则就地同步调 `fn`（行为与今天逐字相同）。`fn` 抛出的异常在主线程上原样重抛。
- 局部循环期间额外装一个应用级事件过滤器：**吞掉合成的用户输入**（鼠标 / 键盘 / 滚轮 / 触摸 / 快捷键——自动化脚本与 QTest 的 sendEvent 不经系统消息队列，
  ExcludeUserInputEvents 管不到）；**关窗请求推迟**（QCloseEvent 先 ignore、记下，循环结束后补投一次 close）。
- `QCoreApplication::exit()` 会让全部局部循环立刻返回：返回时 `fn` 没跑完就退回到 join（同步等完），不空转。
- 用在哪：只包「纯等待」——`stopAll` 里停节拍器 / 监视器 / 相机 / 工位那一段、`build` 里逐台开非模拟相机。**不包**容器的增删与析构
  （`resetContainers`：关相机 / IO / 运动设备），不包拆工位钩子（对位 / 装配工位引擎有界面线程定时器，亲和换不了；它们各自已有截止），不包关通道
  （`m_commPool.stopAll`：通道对象有线程亲和），不包 `startAll`（见 R2-3）。实际签名是 `run(const std::function<void()>&)`。

**R2-5 局部循环里会跑什么、为什么安全**：用户输入全被挡住；剩下的是定时器、排队信号、系统消息。
- 生命周期命令（界面按钮已被挡；PLC / IO / 插件 / 主机经排队调用进来）：`LineRuntime` 此刻在 BusyScope 里，`submit` 照现有口径回「忙：停止中」等（第 389 行注释早就预留了「嵌套事件循环里排进来的」）。
- 欠装补做（`maybeFlushOwed`）只在不忙时做——等待都在忙标记里。
- 统计（运行画面的统计提供器 → `collectStats`）：等待期间容器结构不变（停：不增删；开：各台 open 时容器还没入表），读得到的是一致的快照；
  另加一道：装配器在生命周期动作中（`m_nLifecycleDepth > 0`）时 `collectStats` 回上一份快照，不碰正在停 / 正在开的对象。
- 记录（SignalBridge → 运行画面 / 报警 / SPC / 历史）：停的途中工位还可能发出最后一帧，与今天「停完之后再处理」的差别只是早几百毫秒，接收方都是值拷贝。
- 主从 tick（`aggregateTimer`）：停线时链路已先停，tick 在停着的链路上是空操作。
- 关程序：推迟到循环结束；`RunWindow` 自己的退出按钮是用户输入，被挡住。

**R2-6 界面上看得到**：顶栏现有的忙芯片（`busyLabel`：启动中 / 停止中…）在局部循环里照常重画——这就是「不冻」的可见形式；不另加遮罩。

**验证**：`HC13-responsive-wait-*`（QCoreApplication 下：启用时等待期间主线程定时器照跑；未启用 / 非主线程 / 嵌套时同步；异常重抛；exit 之后退回 join；
合成鼠标事件被吞、关窗被推迟）；`HC13-stop-all-parallel`（4 个每帧 400 ms 的工位排满队列，stopAll 总耗时 < 1 个工位的两倍，原来是 4 倍以上）；
`HC13-parallel-open`（假插件相机 open 各睡 300 ms，4 台 build 总耗时 < 2 × 300 ms）；`HC13-stats-during-lifecycle`；
界面子进程用例：停线期间投一个定时器，确认它在 stopAll 返回之前跑过（证明界面线程没冻）。

---

## P3 丢帧升级为报警与漏检记录

**R3-1 什么算漏检**：工位触发方式是**硬触发**、没有采集序列（单帧工位）、且是出结果的工位（`lineJobStations` 口径：去掉装配 / 拍照位置 / 记录 / 对位位置工位）——
这类工位的一帧就是一件、而且**没有人在等它**。它的帧在工位队列里被挤掉（DropOldest）或过期丢弃（帧龄超上限），这一件就没检。
（实施时收窄：设计初稿写了「硬触发 / 硬触发同步 / 软触发」。读 `StationRunner::loopOnce` 核实，软触发 / IO / 硬触发同步工位每次触发都上膛等帧、等不到就出一条
「超时、无帧」的 NG 记录——丢帧早就有记录了，再出漏检会一件两条。只有硬触发没人等：丢了就无声无息。）连续采集工位丢帧是正常的背压，不算。
请求驱动的工位（对位、装配拍照位置）的陈帧丢弃也不算（不在出结果工位里）。

**R3-2 怎么记**：队列挤掉 / 过期时计数进工位的「待补漏检」（原子计数，采集线程与工位线程都可能加）；工位线程每轮取帧之前先把待补的逐条发成**漏检记录**——
`RunRecord.bMissed = true`、`bHasFrame = false`、`bOk = false`、`report.strError = "漏检：帧在队列里被丢弃（队列满 / 过期）"`、件号取被丢那一帧的件号（拿得到时）。
在工位线程上发，**顺序**与真实件序一致（被挤掉的是最旧的那一帧，比队列里剩下的都早）。漏检记录走全部既有出口：界面（判定按 NG、原因显示）、结果汇集器（PLC 结果区按 NG——
宁可剔掉一件好的，不放过一件没检的）、主从、落库（一行 NG、无图）。存图跳过（没有帧）。
开关：`StationRunner::setMissedPartRecords(bool)`，组合根在装配后按 R3-1 给出结果工位打开；用例与无头缺省关（无头 soak 判据照旧数丢帧，不受影响）。

**R3-3 报警**：`AlarmCenter::onRecord` 见到 `bMissed`：报一条错误级「工位 X 漏检（帧被丢弃）」（同源同文去重计次，台账里一条 × N）；漏检记录**不进**连续 NG / 良率滑窗
（那两条是质量规则，漏检是设备问题，混进去会让「连续 NG 3 件」在丢帧时误报质量问题）。
相机侧丢帧（池借不到、SPSC 满）帧根本没建出来，工位看不见：`AlarmCenter::onCameraLoss(strCam, nNewLost)` 由组合根的统计定时器按增量喂（每秒一次，有增量才报），
错误级「相机 X 采集侧丢帧 N 帧（池借不到 / 队列满）」。底栏的「丢帧」数改成队列丢弃 + 过期 + SPSC + 池借不到的合计。

**验证**：`HC13-missed-record-on-drop`（硬触发工位、队列容量 1、慢流程，推 3 帧 → 2 条正常 + 漏检记录按序到达、bOk 假、件号对）；`HC13-missed-off-for-continuous`；
`HC13-missed-on-expire`；`HC13-alarm-missed-dedupe`；`HC13-missed-not-in-ng-streak`；`HC13-camera-loss-alarm`；落库一行 NG 无图。

---

## P4 长跑与取图线程守护

**R4-1 判据**：`SoakSample` 加 `nPrivateBytes`、`nSpscDropped`。⑤ 改看私有提交（为 0 时退回工作集，打印注明用的是哪个）；② 改成（池借不到 + SPSC 丢帧）/ 总帧 < 0.1%。
其余四条一字不动。`HC13-soak-private-bytes`、`HC13-soak-spsc-counted`。

**R4-2 HalconAcqCamera 取图线程**：线程入口第一句 `CrashGuard::installForCurrentThread()`；循环体外包 `try { … } catch (...)`——逃出来的异常记 Fatal、把连接状态转成断开
（交监视器重连），线程正常退出，不让异常逃到线程顶层（那里是 __fastfail，没有 dump 没有遗言）。`HC13-halcon-acq-thread-guarded` 用源码扫描钉住两句都在（真 HALCON 采集接口在用例里起不来）。

**R4-3 工控机长跑**：`scripts/run_soak.ps1 -Recipe <方案> -Hours 24 [-Out <目录>]`——起无头 `--soak`，日志落 `<Out>/soak_<时间>.log`，跑完打印六条判据与结论、退出码照传；
`docs/长跑-HC13.md` 写清：在工控机上怎么跑、看哪几列（privMB、q 的丢弃、expired、wdAlarms）、什么算过、出问题收集哪些文件。本机只跑一次短的冒烟（`-Minutes 2`）证明脚本通。

---

## P5 零碎四项

**R5-1 CSV 防公式注入**：字段以 `= + - @`、制表符、回车开头且**不是普通数字**（`^[+-]?(\d+\.?\d*|\.\d+)([eE][+-]?\d+)?$`）时前面加一个 `'` 并加引号；
负数测量值（`-0.05`）照常是数字。记录导出（`RecordExport::csvField`）与「存结果」插件的 CSV 两处同口径（插件不链宿主，抄一份小函数）。`HC13-csv-formula-guard`。

**R5-2 导出离开界面线程**：存储设置对话框的「导出 CSV」放到后台线程做（导出只读 SQLite 只读副本连接 + 写文件，不碰界面对象），对话框期间按钮灰、显示「导出中…」，
完成经排队调用回界面线程报结果；对话框关掉时结果回调作废（QPointer）。`HC13-export-off-ui-thread`。

**R5-3 MQTT 断线补发结果**：新设置「断线补发结果条数」（`offlineResults`，缺省 1000，0 = 照 MERLIC 不补发，上限 100000）。断线期间的**结果**（`result` 整条）进有界缓冲（满了丢最旧并计数、
一段只警告一次），连上后在 retained 状态之后按序补发；`content/{i}/value` 这类「当前值」主题不补（补了也只是闪一遍旧值）；错误不补（错误是当时的状态）。
取舍记进 Q15d 取舍 D-o 的「后续」一行。`HC13-mqtt-offline-results`（插件纯逻辑：缓冲上限、丢最旧、顺序）。

**R5-4 日志级别与按日滚动**：级别可配——命令行 `--log-level trace|debug|info|warn|error`、环境变量 `QUARTZ_LOG_LEVEL`（命令行优先），缺省照旧 Info；启动时记一行用的是哪级。
按日滚动：`RotatingFileSink` 写每一行前看日期，跨天了先滚一次（当前文件改名为 `quartz.<yyyy-MM-dd>.log`，当天再按大小滚时 `quartz.<日期>.<n>.log`）；
**当前文件名照旧是 `quartz.log`**（诊断包、现场排查、脚本都认它）；保留：归档按修改时间留最近 `nMaxFiles` 个（缺省 20 → 改成 60）且不超过 `nRetainDays`（缺省 30 天）。审计日志照旧不滚。
`HC13-log-level-arg`、`HC13-log-daily-rollover`（注入时钟）、`HC13-log-retention`。

**R5-5 报警落盘与确认审计**：`AlarmJournal`（10应用，后台写线程，复用 AsyncSink）：每条新增 / 去重计次（每条最多每 10 s 记一次计次，防洪）/ 确认追加一行 JSON 到
`<logs>/alarms/alarms-<yyyy-MM-dd>.jsonl`，保留 90 天；开机读最近两天的文件把**未确认**的恢复进台账（标「上次运行」），已确认的不回填（历史看文件）。
确认（单条 / 全部）记审计「确认报警」（谁、哪条、来源与文字）。`HC13-alarm-journal-roundtrip`、`HC13-alarm-ack-audited`、`HC13-alarm-restore-unacked`。

---

## 实施差异（相对上面各条的初稿）

- **R1-2**：核下来 `Solution::save` 是唯一的非原子出口；`RecipeDoc::save` 原是 QSaveFile 但没查 write 返回值、不留 bak，一并改走 `writeFileAtomic`。
  退备份放在 `loadSolutionFile` 里（`pRecovered` 非空才退：开机、换型、无头三条装载路径传，编辑器 / 比对盘上内容这类人在场的读不传）；
  配方文件、共用流程文件各自退各自的 `.bak`。`.json.bak` 进 `.gitignore`。
- **R2-3**：开相机逐台离开界面线程、不并行（理由见 R2-3 正文）；起相机留在界面线程。
- **R2-5**：除了 LineRuntime 的忙闸，再加一道装配器自己的重入闸（`reenteredDuringWait`：局部循环里重入的 build / startAll 拒、stopAll / releaseAll 什么都不做），
  并把「局部循环进行中」也算进 `LineRuntime::busy()`——单次运行收尾、从机推送补装这几条不在 BusyScope 里的路，进去的等待照样挡命令。
- **R3-1**：只认硬触发（见上）。漏检记录按 NG 计进界面计数（`StationCounters::nNotOk` + 新的 `nMissed`）；落库那一行的「没通过的节点」一栏写「漏检」与原因。
- **R5-4**：归档名是 `quartz.<日期>.log`（当天按大小滚出来的是 `quartz.<日期>.<i>.log`，同一天第二次归档加 `-2`）；大小滚动的 `quartz.<i>.log` 照旧（当天的）。
  缺省保留 30 天、总数不超过 200 份（10 MB × 200 ≈ 2 GB 上限）。`LoggerConfig::nRetainDays = 0` 即原行为。级别：`--log-level` → `QUARTZ_LOG_LEVEL` → Info，命令行拼错按用法错退出。
- **R5-5**：落盘件放在 07适配层（`AlarmJournal`，与 AlarmCenter 同层，只依赖 QtCore）；身份号 `AlarmRecord::strUid`；确认审计写在 `AlarmCenter::ack / ackAll` 里（面板与别的确认入口都经它）。
  确认事件带确认人；开机恢复的未确认报警往今天的文件重写一行（只回读两天也不会过几天就消失）；跨天时也删一遍过期文件；没做「上次运行」标记。

### 两份整分支评审之后的修正（评审 A / B，存档在 `.superpowers/sdd/2026-10-21-hc13/`）

- **漏检**：停线时没发出去的漏检在 `stop()` 里补发、`start()` 清空（B-S1：原来下一段运行开头冒出旧件号的 NG，IO 脉冲剔除错一位）；队列丢弃观察者改成**锁内**报、
  工位取到帧之后再发一次漏检（B-I1 / A-N1：原来锁外报的空档里会排成 A、C、B(漏检)、D）；结果区对漏检给判定 NG（状态照旧「失败」，B-I2）；
  IO 触发被拒也出漏检（原因「触发被拒」，`RunRecord::nMissedKind = 2`，B-I4）；界面无帧记录显示件号（B-I3）；漏检报警带件号、两种原因分开记。
  没做：底栏「丢帧」合计（照旧只是队列丢弃数）、界面上的 `nMissed` 数字、漏检在主从链路上的标志（A-N5：从机的漏检到主机按超时算）、R3-2 写的 `report.strError`（RunReport 没有这个字段，原因写在落库的「没通过的节点」一栏）。
- **局部循环**：工位喊停之后不再空转（睡 2 ms 等退出，A-I1；顺带口径回到原来的「停机时队列里剩的帧不处理」——喊停的同时各工位当前那一帧一起中止，
  原来后面的工位会把正在跑的那一帧跑完，B-m6）；单次运行收尾加重入闸（A-I2：局部循环里排着的完成回调会让收尾跑两遍）；`bOnlySingleStop` 排除局部循环（A-N9）。
- **原子写**：退 `.bak` 只认「内容坏了」，不存在 / 打不开照原样报（A-I3）；主文件现在的内容读不成时不刷新 `.bak`、刷新先写临时名再换名（A-I4 / B-m3）；
  方案库扫描时主文件坏了按 `.bak` 列出（B-I5，否则按号换型走不到退备份）；开机退了备份的报警等事件循环起来再报（B-m2）。
- **MQTT**：积压没补完时新结果排积压尾、断线时在途 / 排队的结果插到缓冲最前、QoS 0 积压过软上限的结果进缓冲、字节上限 64 MiB、停止时丢弃积压要提示（A-I5 / B-I8 / A-N11）；
  Q15d 取舍 D-o 补了「后续」一行（缺省值从不补改成补 1000 条、会重复、QoS 0 察觉断线前的那段仍会丢）。
- **其他**：导出进行中「确定」也拦（A-N8 / B-I7）；精度体检报告的 CSV 同样防公式注入（B-m7）；日志按天滚的时钟前跳 / 后跳、同一天内的删除顺序（A-N6）；
  「日志级别」那一行按所设级别记（B-m10）；`ResponsiveWait` 深度改原子、注释改准（真实输入是推迟，合成输入才是吞，A-N9）。
- **变异复核**：40 处 39 红。存活 C2b（删掉「取到帧之后再发一次漏检」）：一轮开头那次发布已覆盖用例造得出的全部情形，它只补「开头发完、取帧之前」那段空档里被挤掉的帧的件序，
  要往工作线程里注入停顿才造得出——按防御性保留（取舍：不为它加测试钩子）。
- **验证项与初稿的出入**：R2 的 `HC13-parallel-open` 与「界面子进程用例」没写（开相机不并行；局部循环的关窗推迟靠代码评审）；R5-2 的 `HC13-export-off-ui-thread` 没写（对话框用例）。

## 分段与收尾

P1 → P5 顺序做、每段自带用例；全部做完：两份整分支评审（规范 + 需求两轴 / 正确性）→ 修正 → 变异复核 → 闸门（全目标构建零警告、全量两遍、i18n、节点健康、无头冒烟、
界面冒烟）→ 验收记录 `docs/验收记录-HC13.md`（含「工控机上要做的」清单）→ DEVLOG / HANDOFF → 本地提交（不推送）。
