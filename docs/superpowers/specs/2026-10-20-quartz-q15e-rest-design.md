# Q15e 出厂通讯插件「REST」（设计，2026-10-20）

> Q15「通讯插件」第五段（总体 `2026-10-20-quartz-q15-comm-plugins-overview.md` Q15-R8；底座 Q15a、界面 Q15b、TCP 文本 Q15c、MQTT Q15d 的设计 / 取舍各在自己的文件里）。
> 摸底（**全量通读**）：MERLIC 手册 REST 插件 8 页；**插件内嵌的 OpenAPI 3.1 规格**（`pMVREST.dll` 的 `text/yaml` 资源，1741 行，v1.2.0）；内置 web 应用的 API 客户端与类型校验函数。
> 摘要在台账 `.superpowers/sdd/2026-10-20-q15-comm/survey-merlic-rest.md`。取舍 `docs/superpowers/specs/2026-10-20-quartz-q15e-rulings.md`，计划 `docs/superpowers/plans/2026-10-20-q15e-rest.md`。
> **总体 Q15-R8 改**：原定 Qt6::HttpServer——Q15c 起插件不链 Qt（取舍 C-a），改为 Winsock 自写最小 HTTP/1.1 服务端（取舍 E-a）；也就不用部署 HttpServer DLL。

## 0. MERLIC vs Quartz 现状 vs 本段

| 方面 | MERLIC REST 插件 | Quartz（Q15d 之后） | 本段 |
|---|---|---|---|
| 服务器 | 内嵌 HTTP 服务器，IPv4 / IPv6，缺省 127.0.0.1:8040；无 TLS / 认证 | 没有 | Winsock 自写 HTTP/1.1（keep-alive、Content-Length、管线化按序），只 IPv4，缺省同；无 TLS / 认证（同 MERLIC） |
| API | `/api/v1` 下 18 个端点（状态机、动作与状态、配方、作业、事件、结果、图像、错误），每个应答带 `x-event-session-id` | 宿主有状态快照、配方表、动作入队、事件流 | 同一套路径、字段名（snake_case）、分页（limit / after / before / direction）、错误体 `{kind, message}`；图像端点回 404（取舍 E-g） |
| 数据 | 插件内存数据库：动作、作业、事件、结果、错误；容量按 MB、满了按保留率回收；只存插件起来之后的 | — | 同（`RestStore.h`）；容量按 JSON 文字字节数估 |
| 状态机 | 插件按事件建模 | 宿主状态快照（查询时现取） | 状态与准备的配方**查询时现取宿主快照**（取舍 E-c），作业 / 结果 / 错误 / 事件按事件建 |
| 内置 web 应用 | React：States / Results / Errors + API Docs | — | 单页 HTML（原生 JS，嵌在插件里）：状态与动作按钮、配方准备、结果表、错误表；`/api/v1/openapi.yaml` 给 Quartz 自己的规格（取舍 E-h） |

## 1. 需求（R）

- **R1 插件** `src/12通讯插件/插件/REST/` → `quartz_comm_rest.dll`（插件名 `rest`，监视 + 控制）。不链 Qt，Winsock；一个插件线程（同 Q15c 服务端：非阻塞监听 + select 10 ms + 取空事件队列 + 入口接异常）。
- **R2 HTTP/1.1** `RestHttp.h`（header-only 纯逻辑，插件与用例共用）：请求行（方法、目标、HTTP/1.0 / 1.1）、头（名字不分大小写、`Content-Length`、`Connection`；`Transfer-Encoding` → 501）、
  按 Content-Length 取体；一个连接上的多个请求按序处理（管线化）；路径与查询串的百分号解码、查询参数；应答拼装（状态行、`Content-Type`、`Content-Length`、`x-event-session-id`、`Connection`、`Cache-Control: no-store`）。
  上限：头 16 KiB（431）、体 64 KiB（413）、连接 32 个（满了回 503 后关）、空闲 60 s 关、单连接待发 4 MiB 关。
  **评审改**（取舍 E-i / E-j / E-n）：POST 要 `Content-Type: application/json`（415）、HTTP/1.1 要 Host 且是 IPv4 / localhost（400 / 421）、跨站 403；POST 不带长度 411；100-continue；absolute-form；路径要 UTF-8；
  请求 10 s 收不全 408、发不出去 30 s 断开、满员先踢空闲的、积压超 1 MiB 背压（不再「4 MiB 判死」）、一页约 2 MiB；空闲时限与开始作业等结论做成参数。
- **R3 数据库** `RestStore.h`（纯逻辑）：动作、作业、事件、结果、错误五个库；号从 1 起递增；按 JSON 文字字节数计容量，超了按保留率丢最旧的（动作、作业固定 1 MB）；
  分页：`limit` 必填 1–1000、`after` / `before` 开区间、`direction` = `new_to_old`（缺省）/ `old_to_new`（既定从哪头取、也定返回次序）；事件会话 UUID v4（每次起实例换一个，库同时清空）。
- **R4 事件 → 库**：
  StateChanged → 事件 `{kind: StateChanged, from, to, action_cause: null}`；JobStarted → 作业（Executing）+ 事件；Ready `{jobId}` → 该作业 Finished + 事件 `Ready {job_id}`；
  RecipePrepared / Unprepared → 事件；ResultReady → 结果 + 事件 `ResultReady {result_id}`；Error → 错误（component 按 source）+ 事件 `Error {error_id}`；
  ActionDone → 动作状态 Succeeded / Failed（失败另记一条错误：cause = 动作、action_id = 本插件的动作号；紧跟着同一次失败的 Error 事件被认领、不记两条；做成了带警告码也记，取舍 E-k）；RecipesChanged 不存（配方表查询时现取）。
  Ready 只在作业结束（jobId > 0）时记（取舍 E-l）；起实例时按宿主快照对齐状态与在跑的作业（取舍 E-n）。
  事件的 `cause` 一律 `{action_id: null, origin: {kind: "VisionSystem", origin_id: null}}`（宿主事件不带起因，取舍 E-d）。
- **R5 动作**：`POST /state_machine/actions {action: Halt|Stop|Reset|Abort|SelectModeAutomatic}` → `{action_id}`；
  `POST /recipes/actions {action: PrepareRecipe|UnprepareRecipe|StartSingleJob|StartContinuous, recipe_id, parameters?, meas_id?, part_id?}` → `{action_id, job_id}`。
  体不对（不是 JSON 对象、动作不在这个端点的枚举里、recipe_id 不是非负整数、meas_id / part_id 不是串或 null、parameters 不是数组）→ 400 `BadRequest`；`parameters` 非空 → 400（宿主还没有迭代参数覆盖，同 Q15d D-e）。
  交宿主：起作业带 recipe_id（宿主执行时核对，Q15d D-v）；UnprepareRecipe 带 recipe_id 也由宿主核对（宿主补，见 R10）；宿主当场拒 → 400（字段不对）/ 503（实例在停、宿主退出、在途太多）。
  开始作业的 POST 等 ActionDone 最多 3 s（参数 startWaitSec）再回（带 job_id；等不到回 null，取舍 E-e）；别的立即回。`GET …/actions/{id}/status` → `{status, errors}`；号不存在 → 404；两个 status 端点查同一个动作库。
- **R6 状态机与配方**：`GET /state_machine` → `{state（接管时 FrontendAccess）, prepared_recipes: [配方号]（没有 = []；就绪 / 运行中的 0 号报 [0]，评审 B-I1）, running_job: 作业号 | null}`，查询时现取宿主快照。
  `GET /recipes` → `[{recipe_id, description = 方案名, is_prepared, acquisition_sequence: null, inputs: [], outputs: [], output_data: []}]`。
- **R7 结果**：`{result_id, recipe_id, job_id, result_state, meas_id, part_id（空串 = null）, processing_times: null（Q15f 之前）, creation_date_rfc3339, content: {名字: 值}, data_components: {}}`；
  无效的、有效但值为 null 的开放结果**不出现在 content 里**、多值写数组（取舍 E-f、E-n）。`/results`、`/recipes/{id}/results`、`/jobs/{id}/results`、`/results/{id}`。
- **R8 错误**：`{error_id, severity, component, code, cause: 动作名 | null, action_id: 本插件的动作号 | null, brief, message}`；~~component 按 source~~ → component / severity 按码 0xSCNN（取舍 E-k）；
  cause 的动作名照 MERLIC 的 ActionType（`SelectModeAutomatic` → `SelectMode`）。
- **R9 内置 web 应用**（参数「发内置网页」开时）：`GET /`、`/index.html` → 单页 HTML（中文界面，原生 JS、不引外部库）：状态、可用的动作按钮、配方列表（准备）、最新结果表（1 s 轮询 `after`）、错误表（2 s）；
  会话号变了停掉动作轮询（~~结果表按 after 增量~~ → 整页 1 s 重取，取舍 E-n）。`GET /api/v1/openapi.json`（与 `openapi.yaml` 同一份）→ Quartz 自己的 OpenAPI 3.1（生成的 JSON，取舍 E-m）。
- **R10 宿主补**：UnprepareRecipe 带 recipeId 时同样在执行那一刻核对是不是准备着的那个（同 Q15d D-v）。
- **R11 参数**（类别照 MERLIC）：HTTP 服务（bindAddress 127.0.0.1、port 8040、serveWebApp 真、startWaitSec 3、idleTimeoutSec 60）、内存数据库（eventStoreMb 64、resultStoreMb 128、errorStoreMb 16、retentionPercent 70）。
  校验：地址只认 IPv4（含 0.0.0.0 = 全部网卡）；端口 1–65535；容量 1–4096 MB；保留率 10–95 %。
- **R12 用例**：HTTP 编解码纯逻辑（请求拆包、半包、管线化、上限、百分号解码、应答字节）；数据库纯逻辑（号、容量回收、分页四种组合、会话）；API 映射（每个端点的 JSON、400 / 404）；
  端到端：真宿主 + 假产线 + 真 DLL，用例当 HTTP 客户端（读到 Content-Length 就停，CLAUDE.md Qt 陷阱 11），走动作 → 状态 → 作业 → 结果 → 错误、管线化、keep-alive、上限、会话头。

## 2. 不做

- TLS、认证、IPv6、HTTP/2、分块传输编码、CORS（同源的内置网页用不着）。
- 图像端点（E-g）、迭代参数覆盖 `parameters`（同 Q15d D-e）、配方输入输出清单（同 Q15d D-f）、每件计时（Q15f 起有）。
- 事件的真实起因（E-d）。
