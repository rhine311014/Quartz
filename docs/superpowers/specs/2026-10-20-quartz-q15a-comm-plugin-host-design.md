# Q15a 通讯插件底座：C ABI、实例、事件与动作（设计，2026-10-20）

> Q15「通讯插件」第一段（总体切段见 `docs/superpowers/specs/2026-10-20-quartz-q15-comm-plugins-overview.md`）。
> MERLIC：对外通讯都是**插件实例**——插件收**事件**（监视，每实例一条广播队列）、发**动作**（控制，异步、带动作号回执），同一套 C API（`MVInfo` + `MVInit_V2`，Open / Start / Stop / Close / Expose / Validate），插件自己声明参数、宿主按声明生成配置界面；每实例一个子进程。
> Quartz 现状：状态机 `LineRuntime` 已照 MERLIC（Q13a），两个内置控制面（产线控制块、IO 控制线）是固定一份；**没有通讯插件 ABI、没有插件实例、没有事件流**。
> 摸底：台账 `survey-merlic-q15.md`、`survey-quartz-comm.md`、`survey-q15a-api.md`。取舍 `docs/superpowers/specs/2026-10-20-quartz-q15a-rulings.md`，计划 `docs/superpowers/plans/2026-10-20-q15a-comm-plugin-host.md`，ADR 0039。

## 0. MERLIC vs Quartz 现状 vs 本段

| 方面 | MERLIC | Quartz 现状 | Q15a |
|---|---|---|---|
| 插件形态 | 原生库 `pMV*`，两个导出，函数表 Open/Start/Stop/Close/Expose/Validate；每实例一个子进程 | 相机 / IO / 运动三类 C ABI（进程内、绝不卸载） | 通讯插件 C ABI `CommAbi.h`：导出 `quartzCommAbiVersion()` / `quartzCommVTable()`；进程内、每实例自己的线程（取舍 T1-a） |
| 事件 | StateChanged、RecipePrepared/Unprepared、JobStarted、AcquisitionDone、ResultReady、Ready、Error、Shutdown；每实例一条队列、全广播、可丢 | 运行时只有 `stateChanged` / `errorRaised` 信号、汇集器收件箱 | 同名事件（AcquisitionDone 不做），每实例有界队列、全广播、满了丢最旧并计数；载荷是 UTF-8 JSON |
| 动作 | 9 种，完全异步、动作号、用户号原样带回 | `LineRuntime::submit` 回调式、来源枚举封闭 | 9 种（码同 MERLIC / Quartz 命令码 1–9），排到界面线程 `submit`（来源 `Plugin`），结果以 `ActionDone` 事件带动作号回来 |
| 查询 | 系统状态、配方列表、结果仓库（按号 / 过滤） | 各 getter | `getStatus` / `getRecipes` / `getResult` / `getResults` 返回 JSON 快照（任何线程可调） |
| 访问等级 | monitor / control，插件声明 ∩ 用户授予；Frontend 写权限时 control 被拒 | 受控来源位 + 界面接管 | 同；运行着的 control 实例算「受控来源」（界面要接管才能控制）；接管时插件动作被拒 |
| 配置 | 插件声明参数（类别 / 控件 / 范围 / 值列表）、校验（消息 / 单项 / 禁用）、JSON 持久化 | 手写 JSON、改了重启 | 声明式参数 `paramSpecs`（JSON）+ `validate`；机器级 `config/comm_plugins.json`；实例增删启停、热加载（停起该实例）；界面在 Q15b |

## 1. 裁定（R1–R12）

- **R1 文件与发现**：插件放 `<根>/plugins/comm/*.dll`（与 IO / 运动同套：同名 `.json` 清单 `runtimeDirs`、按文件名排序、同文件不加载两次、主线程启动时扫一次、**绝不卸载**）；名字取 `name()`，重名后来的拒并点名。
- **R2 ABI**（`src/12通讯插件/CommAbi.h`，纯 C）：`QUARTZ_COMM_ABI_VERSION = (1<<16)|0`（主版本相等、次版本插件 ≤ 宿主）；函数表 `QuartzCommVTable{nStructSize, name, version, description, capabilities, paramSpecs, validate, create, destroy, start, stop}`（只许末尾追加）；
  宿主表 `QuartzCommHostApi{pCtx, nAccess, waitEvent, queueAction, getStatus, getRecipes, getResult, getResults, log}`。字符串一律 UTF-8；查询类返回「需要的字节数（含结尾 0）」，不够就不写、插件按返回值重试。
- **R3 生命周期**：添加实例 = `create`；启动 = `start(h, 配置 JSON, 宿主表, 原因)`（插件在里面起自己的线程、立即返回）；停止 = 宿主先往该实例队列放 `Shutdown` 事件、再调 `stop(h)`（插件在里面 join，返回时线程必须已停）；删除实例 = 停止后 `destroy`。宿主调进插件的每一次都包 SEH（崩了记「插件异常」、实例置出错）。
- **R4 事件**（`waitEvent(ctx, 超时 ms, &类型)` 返回 JSON，指针有效到同一实例下一次 `waitEvent`；只许一条线程调）：
  StateChanged `{from, to, stateCode, busy}`、Ready、RecipePrepared / RecipeUnprepared `{recipeNo}`、JobStarted `{jobId, recipeNo, continuous, measId, partId}`、ResultReady（结果记录全文，见 R7）、Error `{code, why, source, actionId?}`、ActionDone `{actionId, userId, action, ok, code, why}`、Shutdown。
  每实例队列有界（缺省 256），满了丢最旧并把丢弃数带在下一个事件的 `dropped` 字段上（插件必须容忍丢事件，同 MERLIC）。
- **R5 动作**（`queueAction(ctx, JSON, &动作号, 原因)`）：`{"action": "SelectModeAutomatic|PrepareRecipe|UnprepareRecipe|StartSingleJob|StartContinuous|Halt|Reset|Stop|Abort", "recipeId": n, "measId": "…", "partId": "…", "userId": 任意}`；
  monitor 实例、认不出的动作、JSON 读不出当场拒（返回非 0 + 原因）；入队即返回动作号，排到界面线程以来源 `Plugin`（调用者「插件:<实例名>」）`submit`，做完发 `ActionDone`。运行时忙时照旧拒（`kBusy`），插件自己决定重试（取舍 T1-d）。
- **R6 访问等级**：插件声明能力（monitor / control 位），实例配置可收窄；`nAccess` 告诉插件实际授予。**运行着的 control 实例算受控来源**（新位 0x08），界面要接管才能控制；接管时插件动作拒 `kFrontendAccess`；PLC / IO / 主机 / 插件之间不互斥（同 MERLIC）。
- **R7 结果记录补字段**：`LineArgs` 加 `strMeasId` / `strPartId`；`LineResultRecord` 加 `strMeasId` / `strPartId` / `nJobStartMs`（作业起的墙钟）；ResultReady JSON：`{resultId, jobId, recipeNo, state, judge, station, timestamp, jobStart, measId, partId, values:[{name, type, slot, valid, value, values?}]}`（`jobStart` 是作业开始的墙钟，作业级；每件计时留给 Q15f）。
  宿主留最近 N 条（缺省 100）给 `getResult(id)` / `getResults(n)`。
- **R8 查询快照**：状态 `{state, stateName, stateCode, busy, takenOver, remote, recipeNo, jobId, lastResultId}`、配方 `[{recipeNo, name, prepared}]`——界面线程按信号更新快照、锁护，插件任何线程读。
- **R9 配置**：机器级 `<根>/config/comm_plugins.json`：`{"instances": [{"id": 1, "plugin": "…", "name": "…", "enabled": true, "access": "monitor|control|both", "logLevel": "info", "params": {…}}]}`；
  读盘修复同产线控制块套路（认不得的键警告、坏实例跳过并说、编号重复后来的改号）；`params` 只认插件 `paramSpecs` 里声明的键（缺的补缺省、类型不符取缺省并警告）。
- **R10 声明式参数**：`paramSpecs()` 返回 JSON 数组 `[{key, title, category, type: "int|real|bool|text|password|enum", default, min, max, step, items:[{value, title}], suffix, hint}]`；`validate(配置 JSON, 输出, 字节)` 回 `{messages:[{level, text}], fields:{key: level}, disabled:[key]}`（可空 = 只按声明收拾）。
- **R11 宿主类**（`src/10应用/CommPluginHost.h/.cpp`）：发现与加载、实例表（增 / 删 / 改参数 / 启 / 停 / 状态 / 日志尾巴）、事件扇出（接运行时信号、汇集器收件箱、配方信号）、动作排队、快照、配置读写；界面（Q15b）只调它。实例日志：每实例最近 200 条（插件 `log` + 宿主自己说的），同时进 `QZ_LOG*`（模块「通讯插件」）。
- **R12 本段不做**：界面（Q15b）、出厂插件（Q15c 起）、AcquisitionDone 事件（没有采集完成信号）、图像结果、子进程隔离、远程配置、迭代参数随动作带（下一段按需）。

## 2. 接线

- 运行时：`LineSource` 加 `Plugin`（改 `lineActorOf`、`remoteBitOf` 0x08、`accessAllows` 同 Plc / Io / Link、`LineControlService` 的自发错误过滤加 Plugin）；`LineArgs` 加 meas / part；运行时把它们交给汇集器 `beginSingle` / `beginContinuous`。
- 汇集器：`LineResultRecord` 加字段；`begin*` 收 meas / part / 起始墙钟。
- 组合根：`CommPluginHost commHost(&lineRt, &lineResults)`，在控制块服务之后、开机之前：`loadAll(Paths::pluginsComm())` → `loadConfig` → `startEnabled()`；退出时 `commHost.stopAll()` 在 `lineRt.shutdown()` 之后、`lineIo.stop()` 之前（源码规则用例钉住）；`attachRecipeManager` 之后接配方信号。
- 测试插件：`src/tests/plugins/假通讯/`（`quartz_comm_fake`，落 `plugins/comm`）：记下收到的事件、按测试导出 `fakeCommQueue(json)` 发动作、`fakeCommEvents()` 取事件列表；变体 major2 / dup / 崩溃（start 里空指针）。

## 3. 用例

- 纯逻辑：配置读写与修复、参数收拾（声明 → 缺省 / 类型 / 范围 / 枚举）、动作 JSON 解析、结果记录 → JSON、状态快照 JSON。
- 宿主（真 DLL）：发现（版本 / 函数表大小 / 重名 / 崩溃隔离）、实例启停（Shutdown 事件、stop 返回）、事件全广播与丢弃计数、动作排队到运行时（来源、ActionDone、monitor 拒、接管时拒）、受控来源位、查询快照、结果仓库。
- 组合根：源码规则（退出顺序）。
