# Q15f 出厂通讯插件「存结果」与每件计时（设计，2026-10-20）

> Q15「通讯插件」第六段（总体 `2026-10-20-quartz-q15-comm-plugins-overview.md` Q15-R8「结果保存」、Q15-R10「每件计时」与 §3）。
> 摸底（**全量通读**）：MERLIC 手册 save-results 页；插件本体 `pMVsave-results.dll` 的参数键与表头 / 行格式串（台账 `.superpowers/sdd/2026-10-20-q15-comm/survey-merlic-save-results.md`）；
> MERLIC MQTT 插件 result.json 的 `processingTimes`、REST OpenAPI 的 `ProcessingTimes`。取舍 `…-q15f-rulings.md`，计划 `docs/superpowers/plans/2026-10-20-q15f-save-results.md`。

## 0. MERLIC vs Quartz 现状 vs 本段

| 方面 | MERLIC | Quartz（Q15e 之后） | 本段 |
|---|---|---|---|
| 每件计时 | 结果带执行起止（RFC 3339）、采集耗时、处理耗时（ms，带小数） | 结果记录只有出结果墙钟与作业开始墙钟；RunRecord 有帧时刻 / 完成时刻（单调钟）、流程总耗时 | 结果记录加四个量（R1），RESULT_READY 带上，MQTT / REST 填上（原来写 null） |
| 存结果 | save-results：只监视；准备配方时开文件、卸载 / 停时关；每次迭代一行 CSV（全字段加引号）；可加测量号 / 零件号 / 计时；分隔符四选一；文件名「配方号」或「UTC 时间 + 配方号」 | 没有 | 出厂插件 `saveresults`：同 MERLIC 的参数、表头与行（R2–R4）；每行写完就落盘；另加「按日 + 配方号」文件名 |

## 1. 需求（R）

- **R1 每件计时**（宿主，结果汇集器）：`LineResultRecord` 加 `LineTiming timing`（`bValid`、`nStartMs` / `nEndMs` UTC 毫秒、`nAcqUs` / `nProcUs` 整数微秒；纯函数 `timingOfRecord` / `mergeTimings` / `singleJobTiming` 单测）：
  处理耗时 = 流程总耗时（RunReport::nTotalUs）；跨度 = 完成时刻 − 帧时刻（同一单调钟；先判再减，没有帧时刻、倒退、比流程短或超过 1 小时 = 不可信，按处理耗时算）；
  连续运行：开始 = 工位线程跑完时盖的墙钟 − 跨度，结束 = 出结果墙钟，采集 = 跨度 − 处理 + 发布链耗时（取舍 F-a）。
  单次运行：各工位按上面算，并时开始取最早、结束取最晚、处理求和、采集 = max(0, 跨度 − 处理)（F-b）；再把开始提前到作业开始、结束拉到出结果那一刻，延长的部分算采集（F-l，MERLIC 的口径）。
  结束恒等于结果的时间戳；没有帧的（超时补的）、单次运行一个带帧的工位都没到的不带计时。
  RESULT_READY 的结果 JSON 加 `timing: {execStart, execEnd, acqMs, procMs}` 或 null（ABI 只加字段）。
- **R2 插件** `src/12通讯插件/插件/存结果/` → `quartz_comm_saveresults.dll`（插件名 `saveresults`，只监视）。不链 Qt；一个插件线程等事件（不用网络）。
- **R3 文件**：第一条结果到时按它的配方号开文件（含 0 号：方案不在方案库；取舍 F-g、F-j）；卸载配方（RecipeUnprepared）、准备了别的配方、结果的配方号变了、离开就绪与运行（停机、出错、复位）、停实例时关。
  文件名三种：`Quartz_recipe-<号>.csv`（同配方覆盖上一次的，同 MERLIC）、`<UTC yyyyMMddTHHmmssZ>-<号>.csv`（缺省，同 MERLIC）、`<本地 yyyyMMdd>-<号>.csv`（按日：追加、跨零点换文件，Quartz 加的）。
  表头在第一条结果到时写（Quartz 的输出清单要到出结果才知道）；之后结果的值名单变了（结果区清单改了）：关掉、另开一个加 `-2`、`-3` 的文件写新表头。
- **R4 行**（照 MERLIC 的格式串）：表头 `"Result ID"` `"Recipe ID"` `"Job ID"` `"Status"` [`"Measurement ID"`] [`"Part ID"`] `"Timestamp"` [`"Execution start"` `"Execution end"` `"Acquisition duration [ms]"` `"Processing duration [ms]"`]，再每个值一列（开放结果的名字）；
  行同序；所有字段加双引号，字段里的双引号写两个（RFC 4180）；无效的值写空串；多值写 `[1,2]`（JSON 文字）；没有计时四个都写空串。每行写完交给系统、约每秒提交到盘（进程被杀不丢、断电最多丢约 1 秒，取舍 F-e）。
- **R5 参数**（类别照 MERLIC，键名用 Quartz 的驼峰）：附加数据（addMeasId 否、addPartId 否、addTiming 否）、格式（delimiter：comma / semicolon / space / tab，缺省 comma）、
  输出（directory 缺省 `%LOCALAPPDATA%\Quartz\results`（展开环境变量；不存在就建）、fileName：recipe / timeAndRecipe（缺省）/ dateAndRecipe）。校验：目录不能空、不能是相对路径。
- **R6 MQTT / REST 填计时**：MQTT `processingTimes: {executionStartTime, executionEndTime, acquisitionDurationMillis, processingDurationMillis}`；REST `processing_times: {execution_start_date_rfc3339, execution_end_date_rfc3339, acquisition_duration_ms, processing_duration_ms}`；没有计时仍是 null。
- **R7 用例**：宿主计时（单件、单次运行并工位、没有帧、时钟不可信）；插件纯逻辑（文件名、表头、行、引号、分隔符、多值）；端到端：真宿主 + 假产线 + 真 DLL，准备 / 卸载 / 换配方 / 停实例时文件的开关与内容、按日、表头变了另开文件。

## 2. 不做

- 图像（同 MERLIC：save-results 只存非图像；存图有存图节点）。
- 写数据库 / Excel；文件大小轮转（按日已够现场用）。
