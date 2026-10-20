# Q15g 出厂通讯插件「OPC UA」（设计，2026-10-20）

> Q15「通讯插件」第七段（总体 `2026-10-20-quartz-q15-comm-plugins-overview.md` Q15-R9「OPC UA」与 §3「结果布局查询」）。
> 摸底（**全量通读**）：MERLIC 26.03 手册 OPC UA 插件全部页面与截图、本机 vcpkg 的 open62541 1.4.14（台账 `.superpowers/sdd/2026-10-20-q15-comm/survey-merlic-opcua.md`，下称「台账」）。
> 取舍 `…-q15g-rulings.md`（G-a…），计划 `docs/superpowers/plans/2026-10-20-q15g-opcua.md`。

## 0. MERLIC vs 本机条件 vs 本段

| 方面 | MERLIC OPC UA 插件 | 本机条件 | 本段 |
|---|---|---|---|
| 服务器 | Unified Automation SDK；一个 opc.tcp 端点；仅匿名；六种安全策略（缺省只开三种加密的） | open62541 1.4.14：方法、订阅、事件、异步方法有；**没有加密**、**没有报警与条件**、ns0 精简、没有 Machine Vision nodeset | 插件链 open62541；只 None + 匿名；缺省只听 127.0.0.1（取舍 G-b） |
| 信息模型 | OPC 40100-1 Machine Vision Part 1 的类型 + MVTec 扩展 VisionCompanion；结构型数据类型（RecipeIdExternalDataType、ResultDataType…） | 生成不了官方类型（缺 nodeset 与完整 ns0） | **手搭同名节点**：BrowseName / 层级 / NodeId 写法照 MERLIC 截图，类型用内建（String、Int32、Double、DateTime、Variant 数组），不建结构型（G-c） |
| 方法 | 状态机 7 个 + 配方 3 个 + 配方对象 Prepare / Unprepare + 结果 3 个 + JobExecutor 5 个 | 异步方法可用 | 全做，入参出参换成内建类型；`SetJobParameters`、`GetResultComponentsById`、`ReleaseRecipeHandle` 不做（G-f、G-j） |
| 事件 | 7 种系统事件 + 三类报警条件（要确认） | 有事件、无 A&C | 6 种系统事件（AcquisitionDone 不发，同 MQTT / REST）+ 普通错误事件（不要确认）（G-d） |
| 结果布局 | 每个配方一份（JobExecutor 的 LatestResult 变量、Sync 方法的输出参数） | 宿主没有查询 | **宿主通讯 ABI 1.2**：查询「当前结果区清单」+ 事件 LayoutChanged（R1，G-i）；所有执行器共用此刻的那一份、就地更新（G-r） |

## 1. 需求（R）

- **R1 宿主：结果布局查询**（通讯 ABI 1.2）：宿主表末尾加 `getLayout(pCtx, pOut, nOutBytes)` → `[{name, type, slot}]`（此刻的结果区清单，顺序 = 结果 values 的顺序；同查询类循环约定）；
  事件 `QUARTZ_COMM_EVENT_LAYOUT_CHANGED = 11`（`{}`：清单换了——装配完、开放标记改了、换型之后；之后的结果按新清单排）。`LineResultHub` 的清单监听改成可挂多个（产线控制服务一个、通讯宿主一个）。
  1.1 及以前的插件照常加载（不读新字段）；按 1.2 编的插件在旧宿主上被拒载（同 D-w）。
- **R2 插件** `src/12通讯插件/插件/OPCUA/` → `quartz_comm_opcua.dll`（插件名 `opcua`，监视 + 控制）。链 `open62541::open62541`；open62541.dll 拷到 quartz.exe 旁边（不进 plugins/comm：宿主把那里的 DLL 都当插件，G-a）。
  一个插件线程：轮流 `waitEvent`（≤ 5 ms）与 `UA_Server_run_iterate(server, false)`；方法一律异步（`UA_Server_setMethodNodeAsync`），在同一线程里取、做、回（G-e）。
- **R3 参数**（类别照 MERLIC，键用 Quartz 驼峰；证书 / 安全覆盖 / Trace 三类没有意义，不做；图像整类不做）：
  - 端点：`bindAddress`（缺省 `127.0.0.1`；`0.0.0.0` = 全部网卡；只认 IPv4）、`port`（48010，1024–65535）。
  - 信息模型：`systemName`（`VisionSystem`，只改 DisplayName）、`resultsCount`（Results 文件夹变量数，10，0–1000，0 = 不建文件夹）、`showRecipes`（是）、`namedResults`（否：ResultContent / 事件里用 `名=值` 对）、`visionCompanion`（是）。
  - JobExecutor：`mode`（`deque` 缺省 / `freeRunning` / `sync`）、`resultMetadata`（否）、`timeoutMs`（1000）、`queueSize`（10，0–1000）、`useTimeoutArg`（否）、`useMeasIdArg`（否）、`usePartIdArg`（否）。
  - 校验：`bindAddress` 不是 127.0.0.1 时黄色提醒（不加密、匿名，同 REST）；端口 < 1024 红。
- **R4 地址空间**（台账 §4.2；NodeId `ns=1;s=1.<路径>`，号照 MERLIC：`1.Recipe.<号>.…`、`1.JobExecutor.<号>.…`、`1.Result.<结果号>…`、`1.VisionCompanion.SystemInfo.…`）：
  - `Objects/VisionSystem`（事件通知源）
    - `VisionStateMachine`：`CurrentState`（LocalizedText：Preoperational / Operational / Halted / Error）、`LastTransition`、`Halt()`、`Reset()`、`SelectModeAutomatic()`；
      `AutomaticModeStateMachine`：`CurrentState`（Initialized / Ready / SingleExecution / ContinuousExecution；不活动时状态码 BadStateNotActive）、`LastTransition`、`StartSingleJob()`、`StartContinuous()`、`Stop()`、`Abort()`；
      `FrontendAccessModeStateMachine`：`CurrentState`（FrontendAccess = 界面接管时）。
    - `RecipeManagement`：`GetRecipeListFiltered()`、`PrepareRecipe()`、`UnprepareRecipe()`、`Recipes/Recipe.<号>{InternalId, IsPrepared, LastModified, ParametersInfo, ResultsInfo, Prepare(), Unprepare()}`（showRecipes 开时；配方表变了增量同步，G-r；不在方案库的方案当 0 号，G-q）。
    - `ResultManagement`：`GetResultById()`、`GetResultListFiltered()`、`Results/1.Result.<号>{ResultId, JobId, InternalRecipeId, ResultState, MeasId, PartId, CreationTime, IsPartial, IsSimulated, ProcessingTimes{StartTime, EndTime, AcquisitionDuration, ProcessingDuration}, ResultContent}`（环形，条数 = resultsCount）。
    - `VisionCompanion`（visionCompanion 开时）：`SystemInfo{CurrentState{Name, Id}, LatestJobId, LatestResultId, PreparedRecipeIds}`；`JobExecutors/JobExecutor.<号>`（每个配方一个，配方准备着才 `IsActive`）：
      Deque：`StartSingleJob()`、`StartContinuousJob()`、`DequeueResult()`、`QueuedResultsCount`、`DroppedResultsCount`、`IsActive`、`RecipeId`、`LatestResult/{Result.<i>…, MeasId, PartId, [Metadata]}`；
      FreeRunning：同上去掉出队与两个计数；Sync：`StartSingleJobSync()`（输出参数按结果区清单生成）、`IsActive`、`RecipeId`。
  - 开放结果类型 → OPC UA：BOOL → Boolean、INT → Int16、DINT → Int32、REAL → Float、STRING → String；多值 → 该类型的数组（Variant）；无效 → 变量状态码 BadNoData（值空）。
- **R5 方法语义**（台账 §5）：状态不对（按宿主快照现判，表照台账 §5.1）回 `BadNotExecutable`；接管中所有方法 `BadNotExecutable`（同 MERLIC FrontendAccess）；只有监视权限的实例方法回 `BadUserAccessDenied`。
  其余排进宿主动作队列，等 ActionDone（最多 30 s，超了 `Error = −0x2D20`，G-s）：成功 `Error = 0`、起作业的带 `JobId`；失败 `Error = −码`（宿主码，同 MQTT / REST 的码表）。
  配方号一律 String（`"3"`）；`StartSingleJob` / `StartContinuous` 的 `RecipeId` 可空（带了就要是准备着的那个，宿主核对）、`MeasId` / `PartId` 可空、`Parameters` 非空回 `Error = −0x2D01`（不支持）。
  JobExecutor：`StartSingleJob` / `StartContinuousJob` 起的作业只认本执行器的配方（不是准备着的那个回 `BadNotExecutable`）；`DequeueResult` 队空时等到新结果或超时（`Error = −0x2D21`，G-s）；`StartSingleJobSync` 起一单、ActionDone 之后按时限等这一单的结果（G-l），输出 = 结果区清单每项一个参数 + `[Metadata]` + `Error`。
- **R6 事件**（`VisionSystem` 发；Severity 500，错误事件按码的 S 位：关键 900 / 错误 700 / 警告 400）：`StateChangedEventType{FromState, ToState}`、`JobStartedEventType{JobId, RecipeId, MeasId, PartId}`、`ReadyEventType{JobId}`、
  `RecipePreparedEventType{RecipeId}`、`RecipeUnpreparedEventType{RecipeId}`、`ResultReadyEventType{ResultId, JobId, RecipeId, ResultState, MeasId, PartId, ProcessingTimes 四项, ResultContent}`、`QuartzErrorEventType{Code, Brief, Message, Cause}`。事件类型建在 ns=1 下（BaseEventType 子类型）。
- **R7 用例**：宿主 getLayout / LayoutChanged（单测 + 端到端）；插件纯逻辑（状态映射、方法可调表、类型映射、结果 → 变量值、Results 环形、Deque 队列）；端到端：真宿主 + 假产线 + 真 DLL + open62541 客户端（`UA_Client`，同一个 DLL）——浏览树、读状态、调方法（开始 / 停止 / 准备配方 / 状态不对 / 只监视）、订阅事件收 ResultReady、JobExecutor 三种模式、Results 文件夹、端口占用起不来。

## 2. 不做

- 加密、证书、用户名密码（库没编进去；要加密得装 `open62541[mbedtls]`，需要下载，交给用户定）。
- 报警与条件（库没有）；AcquisitionDone 事件（宿主不产生）。
- 结构型数据类型与官方 Machine Vision 类型系统（缺 nodeset）：对 Machine Vision 类型做强类型校验的客户端要放宽。
- 作业参数（`SetJobParameters`、`Parameters` 非空）、图像结果、`GetResultComponentsById`、`ReleaseRecipeHandle`、ProductId / ConfigurationId（MERLIC 自己也忽略 ProductId）。
- 没有准备着的配方的结果布局（MERLIC 每个配方一份；Quartz 只有当前方案的清单）：不活动的 JobExecutor 的 LatestResult 是空的，`Recipe.<号>.ResultsInfo` 只有准备着的那个有内容。
