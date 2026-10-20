# Q15d 出厂通讯插件「MQTT」（设计，2026-10-20）

> Q15「通讯插件」第四段（总体 `2026-10-20-quartz-q15-comm-plugins-overview.md` Q15-R8 与 §3；底座 Q15a、界面 Q15b、TCP 文本 Q15c 的设计 / 取舍各在自己的文件里）。
> 摸底：MERLIC 手册 MQTT 插件页（`RTE_plugins/Standard_plugins/MQTT_plugin/mqtt_plugin.html`，抽出的文本在会话 scratchpad `carry_q15/merlic_text/…/mqtt_plugin.txt`，**已逐段通读**）；
> 台账 `survey-merlic-q15.md` 第 150 行（MQTT 主题与 JSON 一览）；MQTT 3.1.1 标准（OASIS，2014-10-29）。
> 取舍 `docs/superpowers/specs/2026-10-20-quartz-q15d-rulings.md`，计划 `docs/superpowers/plans/2026-10-20-q15d-mqtt.md`。

## 0. MERLIC vs Quartz 现状 vs 本段

| 方面 | MERLIC MQTT 插件 | Quartz（Q15c 之后） | 本段 |
|---|---|---|---|
| 协议 | MQTT 3.1.1 客户端，连 broker；没有 TLS | 没有 MQTT | 自写 3.1.1 客户端（Winsock，插件不链 Qt），没有 TLS（同 MERLIC） |
| 连接 / 认证 | Hostname（缺省 localhost）、Port（1883）；可选用户名 / 密码（明文存） | — | 同；另加客户端 ID、保活秒数、重连间隔 |
| 收动作 | 订阅 `{prefix}/action`：`{"actionType", "recipeId"(串), "measId", "partId", "parameters", "mode"}`；访问等级只有监视时不订阅 | TCP 文本是行命令 | 同 MERLIC 的 JSON；`parameters`（作业参数覆盖）宿主还不支持 → 发错误（取舍 D-e） |
| 状态（retained） | `{prefix}/state`、`/mode`、`/preparedRecipeIds`、`/recipes`、`/recipes/{id}/isPrepared`、`/status/runningJobId` | 宿主有状态快照、配方表 | 同 MERLIC 的主题与值形状；配方表只有号与名字（输入输出参数清单宿主还没有，取舍 D-f） |
| 结果（不 retained） | `{prefix}/recipes/{id}/result`（`id, recipeId, jobId, measId, partId, timestamp, processingTimes, resultState, content[{name, value}]`）与 `/result/content/{idx}/value` | 宿主 RESULT_READY 已有这些字段（每件计时 Q15f 才有） | 同 MERLIC 的形状；`processingTimes` 在 Q15f 之前是 null |
| 错误（不 retained） | `{prefix}/error`（`code, severity, cause, brief, message`）与 `/error/brief`、`/code`、`/message` | 宿主 ERROR 事件、ACTION_DONE 失败 | 同 MERLIC；动作失败 cause = 动作名，产线出错 cause = null |
| 图像结果 | 可选：JPEG / PNG / HALCON 序列化，Binary / base64 / Data URI，筛选与缩放 | ABI 没有取图入口 | **不做**（取舍 D-g：要 ABI 加取图入口（1.1 已给 RecipesChanged，取图至少 1.2）+ 宿主编码，留到 Q16 之后） |
| QoS | 状态 1、错误 2、配方 2、结果 0（各可选 0 / 1 / 2） | — | 同（发布 QoS 0 / 1 / 2 都实现；订阅动作 QoS 1） |
| JSON 格式 | Compact JSON（缺省）/ 缩进 2 | 工具头只写紧凑 JSON | 同；工具头加 `jsonDump(值, 缩进)` |

## 1. 需求（R）

- **R1 插件** `src/12通讯插件/插件/MQTT/` → `quartz_comm_mqtt.dll`（插件名 `mqtt`，监视 + 控制）。不链 Qt，Winsock；一个插件线程（同 Q15c 的网络框架：非阻塞 + select 10 ms + 取空事件队列 + 保活 + 入口接异常）。
- **R2 MQTT 3.1.1 编解码** `MqttCodec.h`（header-only 纯逻辑，插件与用例共用）：剩余长度变长编码（1–4 字节，上限 268435455）、UTF-8 串（2 字节长度前缀）、
  CONNECT（clean session、保活、客户端 ID、可选用户名 / 密码）、CONNACK、PUBLISH（QoS 0 / 1 / 2、retain、dup）、PUBACK / PUBREC / PUBREL / PUBCOMP、SUBSCRIBE / SUBACK、PINGREQ / PINGRESP、DISCONNECT；
  流式拆包（收到的字节可能是半个包、几个包）；坏包（长度超限、保留位不对、类型不认识）断开。
- **R3 会话**：连上 → CONNECT → 等 CONNACK（返回码非 0 → 记原因、断开、按间隔重连）→ 控制权限时 SUBSCRIBE `{prefix}/action`（QoS 1）→ 发全部 retained 状态（取舍 D-c：每次连上都重发，broker 重启丢了 retained 也能恢复）。
  ~~空闲到保活时间发 PINGREQ，1.5 倍保活时间收不到任何东西算断线~~ → 发送**或接收**空闲到保活时间发 PINGREQ，发了之后保活时间内没收到任何包才算断线（Q15d 评审 A-C1，取舍 D-t）。
  QoS 1 / 2 的发布等应答（在途窗口 64，满了排队，取舍 D-p）。clean session = true：broker 不保留会话，订阅每次重做；
  ~~断线重连后在途的按 dup 重发~~ → 断线时没确认的结果 / 错误**不补发**、retained 状态按此刻的值整批发（Q15d 评审 A-M1 / A-M14 / B-M1，取舍 D-o）。
- **R4 动作**（收 `{prefix}/action` 的 PUBLISH）：解析 MERLIC 的动作 JSON → 宿主动作 JSON（`actionType` → `action`；`SelectMode` + `mode: Automatic` → `SelectModeAutomatic`，`FrontendAccess` 拒；`recipeId` 串 → 数；`measId` / `partId` 原样）；
  `parameters` 非空 → 不执行、发错误（宿主还没有作业参数覆盖，取舍 D-e）。读不出的 JSON、认不出的动作 → 发错误（cause = null）。动作做完失败 → 发错误（cause = 动作名，code = 宿主码）。
  Q15d 评审补：起作业带 `recipeId` → 交给宿主在执行那一刻核对（取舍 D-v）；动作主题上 retained 的与零字节的不执行（取舍 D-s）；不是 UTF-8、字段类型不对 → 发错误；
  插件自己拒的错误码 0x2D01、宿主当场拒 0x2D10 + 返回码、30 s 等不到结论 0x2D20（取舍 D-w）。
- **R5 状态主题**（retained，QoS = 状态 QoS）：
  `{prefix}/state`（`"Ready"` 等，同 STATUS 的 state；接管时 `"FrontendAccess"`——取舍 D-d）、`{prefix}/mode`（`"Automatic"`，接管时 `"FrontendAccess"`）、
  `{prefix}/status/runningJobId`（运行中的作业号，没有 = null）、`{prefix}/preparedRecipeIds`（`["3"]` / `[]`）；
  配方类（「发布配方数据」开时，retained，QoS = 配方 QoS）：`{prefix}/recipes`（`[{"id": "3", "description": "名字", "inputs": [], "outputs": [], "outputData": []}]`）、`{prefix}/recipes/{id}/isPrepared`。
  值没变不重发（同一主题记住上一次发的载荷）。删掉的配方发零字节的 retained 清掉它的 isPrepared（Q15d 评审 A-M2 / B-I3，取舍 D-r）；还在启动时 mode 发 null（评审 A-M10）。
- **R6 结果**（「发布结果」开时，不 retained，QoS = 结果 QoS）：`{prefix}/recipes/{配方号}/result`：
  `{"id", "recipeId": "3", "jobId", "measId": 串或 null, "partId": 串或 null, "timestamp", "processingTimes": null, "resultState", "content": [{"name", "value"}]}`（无效值 null；多值数组）；
  每个开放结果另发 `{prefix}/recipes/{配方号}/result/content/{序号}/value`。配方号 0（没准备配方）照发 `recipes/0/result`。
- **R7 错误**（「发布错误」开时，不 retained，QoS = 错误 QoS）：`{prefix}/error`：`{"code", "severity": "Error", "cause", "brief", "message"}`，另发 `/error/brief`、`/error/code`、`/error/message`。
  `brief` = 原因的第一句（到第一个「：」或句号为止，最多 80 字符），`message` = 原因全文。
- **R8 宿主补「配方表变了」事件**（总体 §3）：`QUARTZ_COMM_EVENT_RECIPES_CHANGED = 10`（`{}`），`refreshRecipes` 里配方号 / 名字的集合变了就发；插件收到就重发配方类主题。ABI 只在末尾追加事件类型（旧插件忽略）。
- **R9 参数**（类别照 MERLIC）：连接（hostname 缺省 localhost、port 1883、clientId 缺省空 = ~~`quartz-<实例编号>`~~ `quartz-<计算机名>-<实例编号>`（评审 A-I3，取舍 D-q）、keepAliveSec 30（1–600）、reconnectSec 2）、
  认证（auth、username、password）、主题与消息（topicPrefix 缺省 `quartz`、compactJson 真、jsonIndent 2、publishErrors 真、publishRecipes 真、publishResults 真）、QoS（qosStatus 1、qosErrors 2、qosRecipes 2、qosResults 0）。
  校验：主机名只认 IPv4 / localhost（同 Q15c C-m）；前缀不能空、不能含 `+` `#`、不能以 `/` 开头或结尾、不能有空段；认证开时用户名必填；客户端 ID 最长 23 字节以内建议（超了 warning：3.1.1 只保证 23）；
  JSON 缩进只在非紧凑时起作用（压灰）；认证关时压灰用户名 / 密码；三个发布开关关着时压灰对应的 QoS（评审 B-M3）。
- **R8 补（Q15d 评审 A-M12）**：追加事件后通讯 ABI 次版本升到 1.1（按 1.1 编的插件在 1.0 宿主上被拒载，1.0 的插件照常加载）。
- **R10 用例**：编解码纯逻辑（每种包的字节、剩余长度边界、拆包、坏包）；动作 / 状态 / 结果 / 错误 JSON 的转换；端到端：用例自己当 broker（`QTcpServer` + 同一份编解码），走 CONNECT / SUBSCRIBE / 动作 / 状态 retained / 结果 / 错误 / QoS 1 / QoS 2 / 保活 / 断线重连重发。

## 2. 不做

- TLS、WebSocket、MQTT 5（同 MERLIC 3.1.1）。
- 图像结果（D-g）、作业参数覆盖 `parameters`（D-e）、配方的输入输出参数清单（D-f）。
- 遗嘱消息（Last Will）：MERLIC 没有；要「视觉掉线」的话以后加 `{prefix}/online` retained + will。
