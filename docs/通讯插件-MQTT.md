# 通讯插件「MQTT」说明（给对接方）

> 出厂通讯插件 `mqtt`（`plugins/comm/quartz_comm_mqtt.dll`）：Quartz 当 **MQTT 3.1.1 客户端**连你的 broker，主题与 JSON **照 MERLIC MQTT 插件**（差别见 §6）。
> 在设备窗口「通讯」页「＋ 添加插件实例」→ `mqtt`，设好参数、按「启动」。设计 `docs/superpowers/specs/2026-10-20-quartz-q15d-mqtt-design.md`，取舍 `…-q15d-rulings.md`。

## 1. 连接

| 参数 | 缺省 | 说明 |
|---|---|---|
| Broker 地址 | `localhost` | broker 的 IPv4 地址或 `localhost`（不解析主机名） |
| 端口 | 1883 | |
| 客户端 ID | 空 = `quartz-<计算机名>-<实例编号>` | 同一 broker 上不能重复（重复会互相踢）；自己填的超过 23 字节时校验提醒（有的 broker 会拒） |
| 保活 | 30 s（1–600） | 发送或接收空闲到这么久发 PINGREQ；发了之后这么久没收到任何回应算断线 |
| 重连间隔 | 2 s | 断了按这个间隔重连 |
| 用户名 / 密码认证 | 关 | 密码明文存在本机配置里 |

- 清会话（clean session）：broker 不保留会话；每次连上重新订阅、把全部状态（retained）按此刻的值重发一遍。
- 连不上的原因写在实例日志里，原因变了（如网络不通 → 认证失败）再写一次，不刷屏。
- 连上不到 3 s 就被 broker 断开、连着 3 次：日志提示「可能有别的客户端用了同一个客户端 ID」，重连间隔从 1 s 起翻倍、最长 30 s。
- 停实例时先发 DISCONNECT 再关连接（broker 当正常下线）。
- **没有 TLS**（同 MERLIC）：放在可信网段，或在 broker 侧做桥接加密。
- **访问等级**：只有「监视」时不订阅动作主题（只发布）；只有「控制」时只收动作、**什么都不发**（连自己动作的错误也不发；按 MERLIC 原文的一种解读）；一般选「监视和控制」。
- 实例日志级别设成「调试」时，每条发布都记一行（主题、字节数、QoS、retained），现场查「到底发了什么」用。

## 2. 主题（`{prefix}` 缺省 `quartz`，可改，如 `plant/line1/vision`）

| 主题 | 方向 | retained | QoS（缺省） | 载荷 |
|---|---|---|---|---|
| `{prefix}/action` | 对端 → Quartz | — | 订阅 1 | 动作 JSON（§3） |
| `{prefix}/state` | Quartz → | ✔ | 状态 1 | 见下；界面接管时 `"FrontendAccess"` |
| `{prefix}/mode` | Quartz → | ✔ | 状态 1 | `"Automatic"`；界面接管时 `"FrontendAccess"`；还在启动时 `null` |
| `{prefix}/status/runningJobId` | Quartz → | ✔ | 状态 1 | 运行中的作业号；没有 = `null` |
| `{prefix}/preparedRecipeIds` | Quartz → | ✔ | 状态 1 | `["3"]`；没准备 = `[]` |
| `{prefix}/recipes` | Quartz → | ✔ | 配方 2 | `[{"id": "3", "description": "方案名", "inputs": [], "outputs": [], "outputData": []}]` |
| `{prefix}/recipes/{id}/isPrepared` | Quartz → | ✔ | 配方 2 | `true` / `false`；配方删了发零字节（broker 删掉留着的值） |
| `{prefix}/recipes/{id}/result` | Quartz → | ✘ | 结果 0 | 结果 JSON（§4）；`{id}` = 配方号（没准备配方时 0） |
| `{prefix}/recipes/{id}/result/content/{i}/value` | Quartz → | ✘ | 结果 0 | 第 i 个开放结果的值，**i 从 0 起**，与 result 里 `content` 的次序相同 |
| `{prefix}/error`（及 `/brief`、`/code`、`/message`） | Quartz → | ✘ | 错误 2 | 错误 JSON（§5） |

- `state` 的取值：`Preoperational`（启动中）、`Initialized`、`Ready`、`SingleExecution`、`ContinuousExecution`、`Halted`、`Error`，界面接管时 `FrontendAccess`；与 Quartz 状态快照的 state 一致。
- 状态值没变不重发；配方表变了（加 / 删方案、改名）重发配方主题。「发布配方数据 / 结果 / 错误」三个开关可以关掉对应的主题（关着时对应的 QoS 参数压灰）。
- 「紧凑 JSON」关掉时载荷按「JSON 缩进」排版。
- **断线期间**：结果与错误不排队——没连上时产生的直接丢，断线那一刻还没确认送达的也不补发（clean session，结果 / 错误只给当时的订阅者；日志记丢了几条）；状态（retained）连上后按此刻的值整批发。
  连着时 QoS 1 / 2 最多 64 条在途，再多排队（最多 1024 条，满了先丢最旧的结果；状态只留最新值）；broker 收得慢、积压超过 1 MiB 时先丢 QoS 0 的消息，超过 4 MiB 断开重连。

## 3. 动作（发到 `{prefix}/action`）

```json
{"actionType": "StartSingleJob", "recipeId": "3", "measId": "LOT-7", "partId": "S/N-123"}
```

| actionType | 其他字段 | 说明 |
|---|---|---|
| `SelectMode` | `"mode": "Automatic"` | 只支持 Automatic（接管请在 Quartz 界面上做） |
| `PrepareRecipe` | `"recipeId": "3"`（串或数，必带） | 准备配方（换型） |
| `UnprepareRecipe` | | 卸载配方 |
| `StartSingleJob` / `StartContinuous` | `recipeId`（可选）、`measId`、`partId`（可选，串或 null） | 单次 / 连续运行；带了 `recipeId` 就必须是此刻准备着的那个，不是就不执行、发错误 0x2402（先发 PrepareRecipe 紧跟着发开始也行：按次序执行）；结果里带回 measId / partId |
| `Halt` / `Reset` / `Stop` / `Abort` | | 停机 / 复位 / 优雅停止 / 中止 |

- `parameters`（作业参数覆盖）**还不支持**：带了非空的数组，动作不执行、发一条错误；不是数组也不是 null 也报错。
- 动作要是 UTF-8 的 JSON 对象；字段类型不对（如 `measId` 写成数）报错，不静默忽略。
- 动作主题上 **retained 的消息不执行**（那是 broker 留着的旧动作，订阅时会再推一遍；日志里提示怎么清），零字节的消息也不执行。
- 动作是异步的：做成了看状态主题；做不成发错误（码见 §5）。
- 动作主题按 QoS 1 订阅（broker 会把 QoS 2 的动作降到 1 送来）；万一收到 QoS 2 的重发（DUP），按包号去重、不执行两次。

## 4. 结果 JSON（`{prefix}/recipes/{id}/result`）

```json
{"id": 41, "recipeId": "3", "jobId": 12, "measId": "LOT-7", "partId": null,
 "timestamp": "2026-10-20T01:02:03.004Z",
 "processingTimes": {"executionStartTime": "2026-10-20T01:02:02.900Z", "executionEndTime": "2026-10-20T01:02:03.004Z",
                     "acquisitionDurationMillis": 0.368, "processingDurationMillis": 103.5},
 "resultState": "Completed",
 "content": [{"name": "宽", "value": 2.5}, {"name": "多值", "value": [1, 2]}, {"name": "无效", "value": null}]}
```

- `id` = 结果号；`resultState` = `Completed / Processing / Aborted / Failed`；无效的开放结果 `value` 为 null；`processingTimes` = 这一件的执行起止（UTC；连续运行从帧到达算、单次运行从作业开始算，结束 = 出结果）、采集耗时（执行跨度里不在流程里的时间）、处理耗时（流程总耗时；单次运行多个工位求和），口径见 [存结果说明 §4](通讯插件-存结果.md)；没有计时的结果（等帧超时补的）写 null。

## 5. 错误 JSON（`{prefix}/error`）

```json
{"code": 9220, "severity": "Error", "cause": "StartContinuous", "brief": "忙", "message": "忙：停止中：等动作做完"}
```

- `brief` = `message` 到第一个「：」/「。」/ 换行为止（最多 80 字符）；`/error/brief`、`/error/code`、`/error/message` 子主题分别是这三个值（brief / message 是 JSON 串，code 是数）。`severity` 一律 `"Error"`。
- `message` 是 Quartz 的原文（中文），示例只是示意；对端请按 `code` 分支，不要匹配文字。
- `cause`：动作引起的 = 那个 actionType（认不出的动作 = null）；产线自己出的错（相机掉线、PLC 等）= null。

| code | 十六进制 | 含义 |
|---|---|---|
| 11521 | 0x2D01 | 插件没执行这条动作：JSON 读不出 / 不是 UTF-8、认不出的 actionType、`parameters` 非空、SelectMode 不是 Automatic、recipeId 不是配方号、字段类型不对 |
| 11537–11541 | 0x2D11–0x2D15 | Quartz 当场拒：0x2D11 只有监视权限、0x2D12 实例正在停、0x2D13 字段不对、0x2D14 Quartz 正在退出、0x2D15 在途动作太多（排着的超过 64 个） |
| 11552 | 0x2D20 | 动作 30 s 等不到结论（Quartz 事件队列满丢了）：做没做成看状态主题 |
| 9217 | 0x2401 | 命令不认识 |
| 9218 | 0x2402 | 当前状态不能执行（如运行中再发开始、起作业带的配方不是准备着的） |
| 9219 | 0x2403 | 界面已接管，远程命令不执行 |
| 9220 | 0x2404 | 忙：另一个生命周期动作在进行 |
| 9221 | 0x2405 | 本版不支持 |
| 0x21xx / 0x22xx / 0x28xx 等 | | 产线的其他码（启动失败 0x2110、装配失败 0x2111、配方号不在方案库 0x2201、配方读不进 0x2202 …），与 PLC 控制块的状态码同一套 |

## 6. 与 MERLIC MQTT 插件的差别

- 缺省前缀 `quartz`（MERLIC `merlic`）。
- 没有图像结果（`result/images/...`），也就没有图像相关参数；多了「客户端 ID」「保活」「重连间隔」三个参数。
- broker 地址只认 IPv4 / `localhost`（MERLIC 收主机名）。
- `parameters`（作业参数覆盖）不支持；`SelectMode` 只支持 `Automatic`。
- **配方号从 1 起**（Quartz 方案库的编号）：MERLIC 第一个配方是 `"0"`，照它发 `PrepareRecipe "0"` 会被拒；`recipes/0/result` 在 Quartz 里表示「没准备配方时的结果」。
- `{prefix}/recipes` 的 `inputs` / `outputs` / `outputData` 是空数组（结果布局看第一条结果的 content）。
- 无效的开放结果 `value` 是 `null`（MERLIC 的 schema 只允许标量或标量数组；按它严格校验的对端要放宽这一处）。
- `severity` 固定 `"Error"`（MERLIC 还有 Warning / Critical）；`code` 是 Quartz 的码（§5），不是 MERLIC 的码表。
- MERLIC 手册自己前后有两种写法：`runningJobId` / `status/runningJobId`、`preparedRecipeId` / `preparedRecipeIds`——Quartz 用 **`status/runningJobId`** 与 **`preparedRecipeIds`**。
- 只有控制权限时什么都不发（§1）。
- 动作主题上 retained 的消息不执行（§3）；断线期间的结果 / 错误不补发（§2）。
- `processingTimes` 的采集耗时口径与 MERLIC 不同：连续运行时 MERLIC 从「开始等图」算（含等图与传输，处理跟不上时趋近 0），Quartz 从帧到达算（排队等处理，处理跟不上时变大）——两者趋势相反，不能横比；单次运行一致。
