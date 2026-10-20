# 通讯插件「OPC UA」说明（给对接方）

> 出厂通讯插件 `opcua`（`plugins/comm/quartz_comm_opcua.dll`，依赖 quartz.exe 旁边的 `open62541.dll`）：Quartz 内嵌一个 **OPC UA 服务器**，
> 地址空间、方法、事件**照 MERLIC OPC UA 插件**（OPC 40100-1 Machine Vision Part 1 + VisionCompanion）手搭（差别见 §7）。在设备窗口「通讯」页「＋ 添加插件实例」→ `opcua`，设好参数、按「启动」。
> 设计 `docs/superpowers/specs/2026-10-20-quartz-q15g-opcua-design.md`，取舍 `…-q15g-rulings.md`。

## 1. 参数

| 类别 | 参数 | 缺省 | 说明 |
|---|---|---|---|
| 端点 | 监听地址 | `127.0.0.1` | 只本机可达；`0.0.0.0` = 全部网卡；只认 IPv4 |
| | 端口 | 48010 | 1024–65535；端点 `opc.tcp://地址:端口`；多个实例要不同端口；被占用时实例起不来 |
| 信息模型 | 视觉系统显示名 | `VisionSystem` | 只改 VisionSystem 对象的 DisplayName |
| | Results 文件夹条数 | 10 | 0–1000；0 = 不建 Results 文件夹（与宿主留多少条结果无关） |
| | 显示配方文件夹 | 是 | 建 `RecipeManagement/Recipes`（每个配方一个对象） |
| | 命名结果 | 否 | ResultContent 写「名=值」的字符串数组 |
| | 启用 VisionCompanion | 是 | 关掉则没有 `VisionCompanion`（下面 JobExecutor 一类压灰） |
| JobExecutor | 模式 | Deque | Sync（一次调用拿结果）/ Deque（结果排队，出队取）/ FreeRunning（来一条覆盖一条） |
| | 加结果元数据 | 否 | LatestResult 下多一个 `Metadata`、Sync 多一个 `Metadata` 出参（JSON 串：resultId、jobId、recipeId、state、timestamp；**这里的号是数**，别处的号都是串） |
| | 等结果的时限 | 1000 ms | `DequeueResult` / `StartSingleJobSync` 等结果最多多久（0–100000 ms） |
| | 队列长度 | 10 | 0–1000；Deque 模式；满了丢最旧的、`DroppedResultsCount` 加一 |
| | 方法带 MeasId / PartId 入参 | 否 | JobExecutor 的开始方法（`StartSingleJob`、`StartContinuousJob`、`StartSingleJobSync`）依次多 `MeasId`、`PartId` |
| | 方法带 Timeout 入参 | 否 | `DequeueResult` 与 `StartSingleJobSync` 最后多一个 `Timeout`（Int32，毫秒；钳到 0–100000，覆盖上面的缺省时限） |

- **不加密、只有匿名**：本机的 open62541 没编加密，只提供 `SecurityPolicy#None`。照 MERLIC 缺省配置（只开加密策略）的客户端要改成 None 才连得上。监听地址不是 127.0.0.1 时校验会提醒；对外请走 VPN。
- 只有「监视」权限的实例：读变量、订阅事件、查询类方法照常；发动作的方法回 `BadUserAccessDenied`。
- 客户端**不能增删节点 / 引用**（AddNodes / DeleteNodes 等回 `BadUserAccessDenied`）；变量一律只读。
- 实例停着时端口不开。每次起实例地址空间重建（Results 文件夹清空、队列清空）。

## 2. 地址空间（NodeId 一律 `ns=1;s=…`，可以直接「算」）

```
Objects/VisionSystem                               1.VisionSystem（BrowseName 1:VisionSystem；事件通知源：订阅它收全部事件）
├─ VisionStateMachine                              1.VisionSystem.VisionStateMachine
│  ├─ CurrentState / LastTransition                Preoperational / Operational / Halted / Error；LastTransition 如 OperationalToHalted
│  ├─ Halt() · Reset() · SelectModeAutomatic()
│  ├─ AutomaticModeStateMachine
│  │  ├─ CurrentState / LastTransition             Initialized / Ready / SingleExecution / ContinuousExecution（不活动时状态码 BadStateNotActive）；LastTransition 如 ReadyToSingleExecution
│  │  └─ StartSingleJob() · StartContinuous() · Stop() · Abort()
│  └─ FrontendAccessModeStateMachine/CurrentState  FrontendAccess = Quartz 界面接管中
├─ RecipeManagement
│  ├─ GetRecipeListFiltered() · PrepareRecipe() · UnprepareRecipe()
│  └─ Recipes/Recipe.<号>                          1.Recipe.<号>：InternalId · Description · IsPrepared · LastModified · ParametersInfo · ResultsInfo · Prepare() · Unprepare()
├─ ResultManagement
│  ├─ GetResultById() · GetResultListFiltered()
│  └─ Results/Result.<结果号>                      1.Result.<结果号>：ResultId · JobId · InternalRecipeId · ResultState · MeasId · PartId · CreationTime ·
│                                                  IsPartial · IsSimulated · [ProcessingTimes{StartTime, EndTime, AcquisitionDuration, ProcessingDuration}] · ResultContent
└─ VisionCompanion                                 1.VisionCompanion
   ├─ SystemInfo                                   CurrentState{Name, Id} · LatestJobId · LatestResultId · PreparedRecipeIds
   └─ JobExecutors/JobExecutor.<号>                1.JobExecutor.<号>：IsActive · RecipeId · 按模式的方法与变量（§4）
```

- 配方号、作业号、结果号在 OPC UA 上都是**字符串**（`"3"`，不带前导零）；配方号从 1 起（Quartz 方案库的编号）。
- **0 号配方**：跑的方案不在方案库（没接换型管理器、或方案没进库）时，产线在就绪 / 运行中就当成「0 号配方准备着」：有 `Recipe.0`（Description「当前方案（不在方案库）」）与 `JobExecutor.0`、`PreparedRecipeIds = ["0"]`；0 号准备不了（`Recipe.0.Prepare` 回 `Error = −0x2D01`），卸载、起作业照常。之后只要准备着的号还是 0，这两个对象就留着。
- `CurrentState{Name, Id}` 的号：Preoperational 1、Halted 2、Error 3、Initialized 5、Ready 6、SingleExecution 7、ContinuousExecution 8、FrontendAccess 100（同 MERLIC）。
- 开放结果的类型：BOOL → Boolean、INT → Int16、DINT → Int32、REAL → Float、STRING → String；一轮写了多个值的是该类型的数组；无效的值：变量状态码 BadNoData、ResultContent 里是空 Variant。
- `ProcessingTimes` 只在这条结果有计时（Q15f）时才有。
- `Recipe.<号>.ResultsInfo`（「名字:类型」数组）只给**准备着的那个配方**；JobExecutor 的 LatestResult 变量 / Sync 出参所有执行器按同一份结果区清单（Quartz 只为装配着的方案算清单）建。清单改了（开放标记改了、换型）**就地更新**：名字类型都没变的变量不动、只改名的只改 DisplayName、类型变了的才删了重建。

## 3. 方法

| 方法 | 入参 | 出参 |
|---|---|---|
| `Halt` / `Reset` / `SelectModeAutomatic` | — | `Error` |
| `StartSingleJob` / `StartContinuous` | `MeasId`、`PartId`、`RecipeId`（可空；带了要是准备着的那个）、`ProductId`（忽略）、`Parameters`（要空） | `JobId`、`Error` |
| `Stop` / `Abort` | `Cause`（Int32；非 0 记进实例日志）、`CauseDescription` | `Error` |
| `PrepareRecipe` / `UnprepareRecipe` | `ExternalId`、`InternalIdIn`（给一个即可；卸载可都空 = 卸此刻准备着的） | `InternalIdOut`（卸载没给号时 = 卸掉的那个）、[`IsCompleted`]、`Error` |
| `Recipe.<号>.Prepare` / `Unprepare` | — | [`IsCompleted`]、`Error`（**推荐 PLC 用**） |
| `GetRecipeListFiltered` | `ExternalId`（空 = 不论）、`IsPrepared`（Int32：0 否 / 1 是 / 2 不论）、`MaxResults`（UInt32，0 = 不限）、`StartIndex`（UInt32） | `IsComplete`、`ResultCount`、`RecipeIds`（String[]）、`Error` |
| `GetResultById` | `ResultId` | `ResultState`、`JobId`、`RecipeId`、`MeasId`、`PartId`、`CreationTime`、`ResultContent`、`Error`（宿主没留着 → BadNotFound） |
| `GetResultListFiltered` | `ResultState`（Int32，0 = 不论）、`JobId`（空 = 不论）、`MaxResults`（UInt32）、`StartIndex`（UInt32） | `IsComplete`、`ResultCount`、`ResultIds`（String[]）、`Error`（只查宿主留着的最近 100 条） |

- **入参照声明核**：个数不对 `BadArgumentsMissing` / `BadTooManyArguments`；类型不对（不做隐式转换：配方号要 String，传 Int32 不行）或字符串不是 UTF-8 → `BadInvalidArgument`。**不填就传空串或空 Variant**（OPC UA 没有可选入参）。
- **状态不对**（照 MERLIC 的可调表，按宿主此刻的状态判）或 Quartz 界面接管中：方法状态码 `BadNotExecutable`，什么都不做。
- 其余的排进 Quartz 的动作队列、**做完才回**（回答几毫秒内到）：成功 `Error = 0`（开始作业的带 `JobId`；准备配方回来时已经准备好，`IsCompleted = true`）；做不成 `Error = −码`，码见下表。

**Error 码**（方法状态码 Good、看 `Error`，照 MERLIC；码是 **Quartz 的码**取负，不是 MERLIC `mv_error_def.h` 的码）：

| Error | 含义 |
|---|---|
| `0` | 成功 |
| `−0x24xx` 等 | 产线的码（如 `−0x2402` 当前状态不能执行、`−0x2404` 忙），码表同 [MQTT 说明 §5](通讯插件-MQTT.md) |
| `−0x2D01` | 插件没执行：号写错（不是 1 起的十进制）、`Parameters` 非空、0 号配方准备不了 |
| `−0x2D12` … `−0x2D15` | 宿主当场拒：实例在停 / 字段不对 / 宿主已退出 / 在途太多（只有监视权限的在这之前就回 `BadUserAccessDenied`，不会到这里） |
| `−0x2D20` | 动作 30 s 没结论（同 MQTT） |
| `−0x2D21` | `DequeueResult` / `StartSingleJobSync` 等结果超时（本插件独有） |

## 4. VisionCompanion 的 JobExecutor（每个配方一个；只有准备着的那个 `IsActive`，不活动的什么都不许调：`BadNotExecutable`）

| 模式 | 节点 | 用法 |
|---|---|---|
| Deque（缺省） | `StartSingleJob()`、`StartContinuousJob()`、`DequeueResult()`、`QueuedResultsCount`、`DroppedResultsCount`、`LatestResult/{Result.<i>, MeasId, PartId, [Metadata]}` | 准备着的执行器的结果先进队；调 `DequeueResult` 取最旧的一条写进 LatestResult（队空就等到新结果或时限，超时 `Error = −0x2D21`）；执行器不活动了（卸载 / 换型）队列清空 |
| FreeRunning | 同上去掉出队与两个计数 | 每条结果立即覆盖它那个配方的 LatestResult（建议用订阅读，不要轮询） |
| Sync | `StartSingleJobSync()`（每个执行器都有） | 起一单、等这一单的结果，出参 = 结果区清单每项一个（名字 = 开放结果名）+ [`Metadata`] + `Error`；时限从作业起来那一刻算，超时 `Error = −0x2D21`（出参个数照声明、值空）；不能连续 |

- `LatestResult/Result.<i>` 的 **i 从 0 起**，次序 = 结果区清单的次序，DisplayName 是开放结果的名字；结果按**名字**对位写入（对不上 / 这一轮无效的写 BadNoData，不留上一件的值）。
- LatestResult 变量的 ValueRank 是 Any（多值时是数组；MERLIC 是标量）。
- 开始方法的 `JobId` 是字符串；起的作业只认本执行器的配方（不是准备着的那个 → BadNotExecutable）。
- 监视项：结果区清单不变时变量节点不会重建；类型变了的那项会重建，采样间隔为 0 的监视项要重建。

## 5. 事件（订阅 `VisionSystem`；Severity 500，错误事件按码：关键 900 / 错误 700 / 警告 400）

| 事件类型（ns=1 下，BaseEventType 的子类型） | SourceName / SourceNode | 字段（ns=2） |
|---|---|---|
| `StateChangedEventType` | VisionStateMachine | `FromState`、`ToState`（LocalizedText，SystemInfo 的状态名；映射后真变了才发） |
| `JobStartedEventType` | AutomaticModeStateMachine | `JobId`、`RecipeId`、`MeasId`、`PartId` |
| `ReadyEventType` | AutomaticModeStateMachine | `JobId`（刚结束的作业；开机 / 复位 / 准备配方后为空） |
| `RecipePreparedEventType` / `RecipeUnpreparedEventType` | AutomaticModeStateMachine | `RecipeId`（换型时先 Unprepared 旧的、再 Prepared 新的；0 号也发） |
| `ResultReadyEventType` | AutomaticModeStateMachine | `ResultId`、`JobId`、`RecipeId`、`ResultState`、`MeasId`、`PartId`、`StartTime`、`EndTime`、`AcquisitionDuration`、`ProcessingDuration`、`ResultContent` |
| `QuartzErrorEventType` | VisionSystem | `Code`、`Brief`（原因的第一句，同 MQTT）、`Message`、`Cause`（**发起来源**：Ui / Plc / Io / Boot / Recipe / …，与 MQTT / REST 的 `cause` = 动作名不同义） |

- ResultReady 是取结果最快、最推荐的办法（同 MERLIC）；计时口径见 [存结果说明 §4](通讯插件-存结果.md)。
- 宿主事件队列满丢过事件时，插件重读状态、配方表与结果区清单补齐地址空间（实例日志记一条警告）；丢掉的 ResultReady 补不回来。

## 6. 部署

- `open62541.dll`（MPL 2.0）要在 quartz.exe 旁边（构建时自动拷）；**不要**放进 `plugins/comm`（宿主会把它当插件加载、在「添加」菜单里报加载不了）。
- 构建机没装 open62541（vcpkg）时 CMake 跳过这个插件，其余照常。

## 7. 与 MERLIC OPC UA 插件的差别

- **不加密**、只有 None + 匿名（MERLIC 缺省只开加密策略）；没有证书、安全覆盖、Trace 三类参数；监听地址只认 IPv4（MERLIC 收主机名 / IPv6）；`resultsCount`、`queueSize` 上限 1000（MERLIC 10000）。
- **没有官方类型系统**：节点的 BrowseName、层级、NodeId 照 MERLIC，但对象是 BaseObjectType / FolderType、数据都是内建类型（没有 RecipeIdExternalDataType、ResultDataType、NamedResultDataType、VStateDataType 这些结构）；命名空间 URI 是 Quartz 自己的（`urn:quartz:opcua:…`）。
  按 BrowseName / NodeId 找节点的客户端（PLC 多半如此）照样能用；按类型定义做强类型的要放宽。事件类型的 NodeId 是 `ns=1;s=1.EventTypes.<名>`（MERLIC 是 ns=2 的数字号）。
- **两个 Filtered 方法的入参删减、位置变了**：`GetRecipeListFiltered` 4 个（MERLIC 6 个：`ExternalId, ProductId, IsPrepared, MaxResults, StartIndex, Timeout`）、`GetResultListFiltered` 4 个（MERLIC 12 个）——照 MERLIC 的个数调回 `BadTooManyArguments`；出参交号的数组（不是结构数组），细节再用 `GetResultById` 取；没有 Handle 与分页缓存；`GetResultComponentsById`、`ReleaseRecipeHandle`、`SetJobParameters` 没有。
- `GetResultById` 的出参拆成 7 个标量 + `Error`（不是 ResultDataType）。Results 条目没有 `HasTransferableDataOnFile`、`InternalConfigurationId`、`ExternalRecipeId`、`ProductId`；`ProcessingTimes` 在 Results 里是带四个子变量的对象（只在有计时时才有）、在 ResultReady 事件里拆成四个字段。
- 没有报警与条件（库不支持）：错误是普通事件 `QuartzErrorEventType`，不要确认；没有 AcquisitionDone 事件。
- 界面接管（FrontendAccess）时**事件照发**（MERLIC 停发全部输出事件），方法一律 `BadNotExecutable`（同 MERLIC）。
- 方法做完才回（MERLIC 的 PrepareRecipe 只表示已排队）；`Error` 是 Quartz 的码取负（§3）。
- 配方号从 1 起，不在方案库的方案当 0 号（§2）；LatestResult / Sync 出参所有执行器按装配着的方案的清单建（§2）。
- 入参没有可选的：不填传空串或空 Variant（§3）。
- 没有图像结果。
- 已知限制：客户端对方法调用发 Cancel、或系统时间往前跳超过 1 h，库会先回客户端；插件那边的这个调用最多再挂 130 s，期间 Deque 出队的结果可能被它吞掉一条（open62541 1.4 没有通知插件的钩子）。
