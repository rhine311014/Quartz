# 通讯插件「REST」说明（给对接方）

> 出厂通讯插件 `rest`（`plugins/comm/quartz_comm_rest.dll`）：Quartz 内嵌一个 **HTTP/1.1 服务端**，路径、字段名（snake_case）、分页、错误体**照 MERLIC REST 插件**（OpenAPI v1.2.0），
> 照 MERLIC 写的客户端一般不用改（差别见 §7）。在设备窗口「通讯」页「＋ 添加插件实例」→ `rest`，设好参数、按「启动」，浏览器打开 `http://127.0.0.1:8040/`。
> 设计 `docs/superpowers/specs/2026-10-20-quartz-q15e-rest-design.md`，取舍 `…-q15e-rulings.md`。机器可读的接口文档：`GET /api/v1/openapi.json`（OpenAPI 3.1，`openapi.yaml` 是同一份；可丢进任何 OpenAPI 查看器）。

## 1. 参数

| 类别 | 参数 | 缺省 | 说明 |
|---|---|---|---|
| HTTP 服务 | 监听地址 | `127.0.0.1` | 只本机可达；`0.0.0.0` = 全部网卡；只认 IPv4 |
| | 端口 | 8040 | 被占用时实例起不来（原因在通讯页） |
| | 发内置网页 | 开 | `GET /` 给一个单页：状态与动作按钮、配方准备 / 卸载、最近结果、错误 |
| | 开始作业等结论 | 3 s | 开始作业的 POST 最多等多久执行完再回（等到了带作业号） |
| | 空闲断开 | 60 s | 连接多久不收不发就关 |
| 内存数据库 | 事件库 / 结果库 / 错误库容量 | 64 / 128 / 16 MB | 按存的 JSON 字节数算；动作库与作业库固定 1 MB |
| | 回收后保留 | 70 % | 库满了从最旧的丢，丢到只剩这么多（同 MERLIC 的 Data retention rate） |

- **没有认证、不加密**（同 MERLIC）：监听地址不是 127.0.0.1 时校验会提醒；对外请走 VPN 或反向代理 + TLS。
- 只有「监视」权限的实例：查询照常，动作一律 403。
- 实例停着时 API 与网页都不可达；每次起实例（**在设备窗口改任何参数都会重起**）是一个新的**事件会话**：五个库清空，动作号 / 事件号 / 错误号从 1 起（作业号、结果号是 Quartz 的号，重启程序才归零），
  应答头 `x-event-session-id`（UUID v4）换一个——客户端看到它变了就该丢掉缓存。
- **请求要带对的头**（防工控机上的浏览器被恶意网页借去发请求）：POST 要 `Content-Type: application/json`（否则 415；`curl -d` 要加 `-H "Content-Type: application/json"`）；
  HTTP/1.1 要带 `Host`，且是 IPv4 地址或 localhost（否则 400 / 421；用主机名访问请走反向代理）；浏览器标了跨站（`Sec-Fetch-Site: cross-site`）的 403。
- 插件只收自己起来之后的事件：之前的结果、作业查不到（同 MERLIC）。

## 2. 端点（前缀 `/api/v1`）

| 方法 | 路径 | 说明 |
|---|---|---|
| GET | `/state_machine` | `{state, prepared_recipes: [号], running_job: 号 | null}`（查询时现取） |
| POST | `/state_machine/actions` | 体 `{"action": "Halt" | "Stop" | "Reset" | "Abort" | "SelectModeAutomatic"}` → `{action_id}` |
| GET | `/state_machine/actions/{action_id}/status`、`/recipes/actions/{action_id}/status` | `{status: Pending | Succeeded | Failed, errors: [错误]}`（两个路径查同一个动作库） |
| GET | `/recipes` | `[{recipe_id, description, is_prepared, acquisition_sequence: null, inputs: [], outputs: [], output_data: []}]` |
| POST | `/recipes/actions` | 体 `{"action": "PrepareRecipe" | "UnprepareRecipe" | "StartSingleJob" | "StartContinuous", "recipe_id": 号, "parameters": [], "meas_id": 串 | null, "part_id": 串 | null}` → `{action_id, job_id}` |
| GET | `/jobs`、`/recipes/{recipe_id}/jobs` | 作业列表（分页） |
| GET | `/jobs/{job_id}` | `{job_id, recipe_id, status: Executing | Finished, job_type: SingleJob | ContinuousJob, parameters: [], meas_id, part_id}` |
| GET | `/results`、`/recipes/{recipe_id}/results`、`/jobs/{job_id}/results` | 结果列表（分页） |
| GET | `/results/{result_id}` | 一条结果（§4） |
| GET | `/events`、`/events/{event_id}` | 事件（§5） |
| GET | `/errors`、`/errors/{error_id}` | 错误（§6） |
| GET | `/openapi.yaml` | 本接口的 OpenAPI 3.1 |

- **分页**：`limit` 必填 1–1000；`after` / `before` 是开区间（只要 `after < 号 < before` 的）；`direction` = `new_to_old`（缺省：从最新的取 limit 条、从新到旧排）/ `old_to_new`（从最旧的取、从旧到新排）。
  例：轮询新结果 `GET /api/v1/results?limit=100&after=<上次最大的 result_id>&direction=old_to_new`。
- **HEAD** 可用在任何 GET 上（只回头）。方法不对 405（带 `Allow` 头）；没有的路径 / 号 404；参数或体不对 400。错误体一律 `{"kind": "NotFound" | "BadRequest" | "Generic", "message": "…"}`
  （message 一般是英文；Quartz 当场拒动作时是中文原文）。一页列表最多约 2 MiB（少于 limit 条时接着按 after / before 翻）。
- 连接：HTTP/1.1 keep-alive、同一连接上的多个请求按序回（管线化）；`Connection: close` 回完就关；空闲 60 s 关；最多 32 个连接（多了回 503）；
  请求头最多 16 KiB（431）、体最多 64 KiB（413）、POST 必须带 `Content-Length`（不带 411、分块传输 501）；`Expect: 100-continue` 会先回 100；一个请求 10 s 收不全回 408；
  应答 30 s 发不出去断开。

## 3. 动作

- 动作一律**异步**：POST 拿到 `action_id` 后轮询 status，直到不是 `Pending`；失败时 `errors` 里有原因（code 见 §6）。
- **开始作业**（StartSingleJob / StartContinuous）的 POST 会等 Quartz 执行完这个动作（最多 3 s，参数可调）再回，`job_id` 填好；没执行完回 `job_id: null`（动作照样在队里；
  作业号看 `GET /state_machine` 的 `running_job` 或 `GET /jobs?limit=1`）。
- `recipe_id` 必填（四个配方动作都要）；**卸载与开始作业的 `recipe_id` 必须是执行那一刻准备着的那个**，不是就不执行、错误 0x2402「配方 N 没准备（准备着的是 M）」。先发 PrepareRecipe、紧跟着发开始也行（按次序执行）。
  跑的方案不在方案库时，就绪 / 运行中准备着的是 **0 号**（`prepared_recipes: [0]`、`/recipes` 里有一行 0 号），`recipe_id: 0` 就能开始 / 卸载。
- `parameters`（迭代参数覆盖）**还不支持**：只能不给、`null` 或空数组 `[]`，非空 400。
- 界面接管时动作不执行（错误 0x2403）。

## 4. 结果

```json
{"result_id": 41, "recipe_id": 3, "job_id": 12, "result_state": "Completed", "meas_id": "LOT-7", "part_id": null,
 "processing_times": {"execution_start_date_rfc3339": "2026-10-20T01:02:02.900Z", "execution_end_date_rfc3339": "2026-10-20T01:02:03.004Z",
                      "acquisition_duration_ms": 0.368, "processing_duration_ms": 103.5},
 "creation_date_rfc3339": "2026-10-20T01:02:03.004Z",
 "content": {"宽": 2.5, "多值": [1, 2]}, "data_components": {}}
```

- `content` 按开放结果的名字；**无效的值、有效但为空 / NaN 的值都不出现**（看「这个名字不在 content 里」）；一项写了多个值时是数组（数组里可能有 null）；同名的第二个起名字后加 `#2`、`#3`。
- `recipe_id` 0 = 没准备配方时跑出来的；`processing_times` = 这一件的执行起止（UTC；连续运行从帧到达算、单次运行从作业开始算，结束 = 出结果）、采集耗时（执行跨度里不在流程里的时间）、处理耗时（流程总耗时；单次运行多个工位求和），口径见 [存结果说明 §4](通讯插件-存结果.md)，没有计时的结果（等帧超时补的）为 null；没有图像（`data_components` 恒为 `{}`，图像端点 404）。

## 5. 事件

`{"event_id": 号, "data": {...}, "cause": {"action_id": null, "origin": {"kind": "VisionSystem", "origin_id": null}}}`，`data.kind`：

| kind | 字段 | 什么时候 |
|---|---|---|
| `StateChanged` | `from`、`to`、`action_cause: null` | 状态变了（接管 / 交还时进出 `FrontendAccess`） |
| `RecipePrepared` / `RecipeUnprepared` | `recipe_id` | 准备 / 卸载配方 |
| `JobStarted` | `job_id` | 作业开始 |
| `Ready` | `job_id` | 作业结束、回到就绪（开机 / 复位 / 准备配方之后进就绪不记） |
| `ResultReady` | `result_id` | 一条结果进库 |
| `Error` | `error_id` | 一条错误进库 |

## 6. 错误

`{"error_id", "severity", "component", "code", "cause": 动作名 | null, "action_id": 号 | null, "brief", "message"}`：

- 码的结构 `0xSCNN`：S 是严重程度（1 关键 → `severity: Critical`、2 错误 → `Error`、4 警告 → `Warning`），C 是出在哪（1 产线、2 方案 / 配方、4 控制服务、8 通道）。
- `component`：C 是 8（PLC 区域读写、主从链路）→ `Communicator`，别的 → `VisionSystem`。
- 本插件发的动作失败（或做成了但带警告，如停止超时按中止收尾 0x4112）时，那条错误带 `cause` 与 `action_id`，也列在动作 status 的 `errors` 里；同一次失败只记一条。
- `cause` / `action_id`：本插件发的动作失败时是那个动作（`SelectModeAutomatic` 写 `SelectMode`）与它的号，别的为 null。
- `brief` = `message` 到第一个「：」/「。」/ 换行为止（最多 80 字）；`message` 是 Quartz 的原文（中文）——请按 `code` 分支，不要匹配文字。
- `code`：0x2401 命令不认识、0x2402 当前状态不能执行、0x2403 界面已接管、0x2404 忙、0x2405 本版不支持、0x2406 遗留命令、0x2408 没有能单次运行的工位、0x2409 自由运行不用出队、
  0x4112 停止超时按中止收尾（警告）、0x21xx / 0x22xx / 0x28xx 产线的其他码（同 PLC 控制块的状态码）。

## 7. 与 MERLIC REST 插件的差别

- 只认 IPv4；没有 HTTP/2、分块传输、CORS；POST 要 `Content-Type: application/json`、Host 要是 IPv4 / localhost（§1）；多出来的状态码 403 / 405 / 408 / 411 / 413 / 414 / 415 / 421 / 431 / 501 / 503 / 505。
- 没有图像结果（图像端点 404、`data_components` 为 `{}`）；`parameters`（迭代参数）不支持；配方的 `inputs` / `outputs` / `output_data` 是空数组、`acquisition_sequence` 为 null。
- `processing_times` 的采集耗时口径与 MERLIC 不同：连续运行时 MERLIC 从「开始等图」算（含等图与传输，处理跟不上时趋近 0），Quartz 从帧到达算（排队等处理，处理跟不上时变大）——两者趋势相反，不能横比；单次运行一致；`content` 里无效的值不写、多值写数组（MERLIC 的规格只允许标量）。
- 事件的 `cause` 一律 `{action_id: null, origin: {kind: VisionSystem, origin_id: null}}`（MERLIC 规格要求整数 action_id）；`StateChanged.action_cause` 为 null；不发 `AcquisitionDone`。
- 开始作业的应答最多等 3 s，`job_id` 可能是 null（MERLIC 总会给）。
- `running_job` 可能指向 `/jobs` 里没有的作业（作业在实例起来之前开始、又没被起实例时的快照补上的情况极少）；在设备窗口改任何参数都会重起实例、库清空。
- `severity` 按码的 S 位给；`code` 是 Quartz 的码（§6）。
- 卸载配方的 `recipe_id` 必须是准备着的那个（Quartz 同时只准备一个配方）。
- 配方号是方案库的编号（从 1 起）；0 号表示「跑的方案不在方案库」（就绪 / 运行中照报 `[0]`）。
- 内置网页是 Quartz 自己的单页（没有状态机图）；API 文档是 OpenAPI JSON 文件，不是交互式页面。
- 规格写 `job_type: ContinuousJob`，MERLIC 自己的网页按 `ContinousJob`（拼错）校验——Quartz 照规格写 `ContinuousJob`。
