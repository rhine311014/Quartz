# 通讯插件「TCP 文本」协议说明（给对接方）

> 出厂通讯插件 `tcptext`（`plugins/comm/quartz_comm_tcptext.dll`）。在设备窗口「通讯」页「＋ 添加插件实例」→ `tcptext` 添加一个实例，设好参数、按「启动」。
> 一个实例 = 一个监听端口（服务端）或一条去对端的连接（客户端）；要多个端口就加多个实例。设计 `docs/superpowers/specs/2026-10-20-quartz-q15c-tcp-text-design.md`，取舍 `…-q15c-rulings.md`。

## 1. 连接

| 参数 | 说明 |
|---|---|
| 连接方式 | **服务端**（缺省：Quartz 监听，PLC / 机器人 / 上位机来连）或 **客户端**（Quartz 去连对端；断了按「重连间隔」重连，断线期间的推送不攒） |
| 监听地址 | 服务端：`0.0.0.0` = 本机全部网卡（缺省），`127.0.0.1` = 只许本机连；只认 IPv4 |
| 对端地址 | 客户端：对端的 IPv4 地址或 `localhost`（不解析主机名；不能是 `0.0.0.0`） |
| 端口 | 缺省 23000；小于 1024 页面会警告。服务端的端口被占着时实例**当场起不来**，页面写原因 |
| 最多连接数 | 服务端：缺省 4；满了先踢掉一个最久没说话的空闲连接（5 s 以上没发来过字节、没有在等的动作）给新来的腾名额；踢不出来，再来的连接收到一行 `ERR - 0 too many clients` 后被关（实例日志 10 s 汇总一条「拒了 N 个新连接」） |
| 重连间隔 | 客户端：缺省 2 s；一次连接最多等 3 s；连不上只在实例日志里报一次（连上过再报） |
| 行结束符 | Quartz **发**的时候用（缺省 CR LF）；**收**的时候 CR、LF、CR LF 都算一行结束 |

- **访问等级**：添加实例时缺省是「监视」——只能查、收推送，动作命令一律回 `ERR <命令> 1 monitor only`；要启停就在页面把访问等级改成含「控制」的。
  运行着的控制实例 = 产线受它控制：界面启停要先接管，**开机也不自动运行**（等它发 `START`）。
- 文字一律 **UTF-8**；测量号、零件号不是 UTF-8（如 GBK）回 `ERR <命令> 0 arguments must be UTF-8`。一行最多 4096 字节，超了回 `ERR - 0 line too long`。
- **保活**：每个连接开 TCP 保活（空闲 5 s 起探、1 s 一次）：对端断电、拔线后约 15 s 内断开，名额不会被僵尸连接占住；客户端模式随之重连。
- **对端半关**（发完命令就关发送方向）：Quartz 照样把应答发完——包括没有行结束的最后一行、还在等产线做完的动作——再关。
- 一个连接积压超过 **1 MiB**（对端不收）就被断开（实例日志里有一条警告）。
- 明文协议、没有认证：只放在可信的产线网段里；Windows 防火墙要放行这个端口（服务端模式）。监听地址不是 `127.0.0.1` 时页面给黄色提醒（授予了控制就等于同网段任何主机都能启停产线）。
- 只收推送、从不发命令的对端（只听结果的 PLC）在满员时可能被当成空闲连接踢掉；这类对端最好定时发 `PING`，或把「最多连接数」留出余量。
- 试一下：`telnet <Quartz 的 IP> 23000`，敲 `PING` 回车，应回 `OK PING`。

## 2. 命令（对端 → Quartz）

动词不分大小写，参数用空格分开（测量号、零件号里不能有空格）。

| 命令 | 做什么 | 成功的应答 |
|---|---|---|
| `AUTO` | 选自动模式 | `OK AUTO` |
| `PREPARE <配方号>` | 准备配方（换型） | `OK PREPARE` |
| `UNPREPARE` | 卸载配方 | `OK UNPREPARE` |
| `SINGLE [测量号 [零件号]]` | 单次运行 | `OK SINGLE <作业号>` |
| `START [测量号 [零件号]]` | 连续运行 | `OK START <作业号>` |
| `HALT` | 停机 | `OK HALT` |
| `STOP` | 优雅停止 | `OK STOP` |
| `ABORT` | 中止 | `OK ABORT` |
| `RESET` | 复位 | `OK RESET` |
| `STATUS` | 查状态 | `OK STATUS <状态> <配方号> <作业号> <忙> <接管> <受控> <最近结果号>` |
| `RECIPES` | 查配方表 | `OK RECIPES <n>`，接着 n 行 `RECIPE <号> <已准备 0/1> <名字>` |
| `RESULT [结果号]` | 查一条结果（不给 = 最近一条） | `OK RESULT <按结果行模板展开的一行>`（结果行模板空时按缺省模板） |
| `PING` | 心跳 | `OK PING` |
| `HELP` | 列命令（不分访问等级） | `OK HELP AUTO PREPARE UNPREPARE SINGLE START HALT STOP ABORT RESET STATUS RECIPES RESULT PING HELP` |

- `STATUS`：状态名 `Preoperational / Initialized / Ready / SingleExecution / ContinuousExecution / Error / Halted`（同 MERLIC）；配方号、作业号、最近结果号 0 = 还没有；
  忙 = 有生命周期动作在进行；接管 = 界面接管着（动作会被拒）；受控 = 产线此刻受外部控制（产线控制块、IO 控制线、主机、控制级插件）。
- 配方号不超过 2147483647、结果号不超过 4294967295。
- **动作是异步的**：Quartz 收下后排到产线执行，**做完才回** `OK …` 或 `ERR …`（一般几十毫秒），只回给发命令的那个连接；`SINGLE` / `START` 的应答带作业号，之后推来的结果行用 `{jobId}` 能对上。
  同一个连接上可以连着发几条，应答按做完的次序回（每条应答都带动词）。30 s 等不到结论回 `ERR <命令> 0 no answer`。
- **应答一律** `OK <命令> …` 或 `ERR <命令> <码> <原因>`（不认识的行动词写 `-`）：

  | 码 | 含义 |
  |---|---|
  | `0` | 协议层：格式错（`unknown command`、`recipe number required`、`bad recipe number`、`bad result id`、`too many arguments`、`arguments must be UTF-8`、`line too long`）、查不到（`no result`、`no status`）、满员（`too many clients`）、等不到结论（`no answer`） |
  | `1`–`5` | Quartz 当场拒：1 只有监视权限、2 实例正在停、3 动作或字段不对（如测量号超过 256 字符）、4 程序在退出、5 排着的动作超过 64 个 |
  | `0x…` | 产线拒（十六进制），如 `0x2404` 产线忙（另一个生命周期动作在进行）、`0x2403` 界面接管中；原因是 Quartz 的原文（跟 Quartz 界面语言走，中文界面就是中文） |

  对端程序只该看码；原因文字会变。产线忙时要重试由对端自己重试。

## 3. 推送（Quartz → 全部连接）

| 什么时候 | 推什么 | 参数 |
|---|---|---|
| 每出一条结果 | 按「结果行」模板展开的一行 | 缺省 `RESULT {resultId} {judge} {values}`；空 = 不推（`RESULT` 命令照样能查） |
| 状态变了 | 按「状态行」模板展开的一行 | 缺省空 = 不推；如 `STATE {from} {to}`。接管 / 交还时状态没变也推一行（from = to，状态码 264 进出） |
| 产线出错 | `FAULT <码> <原因>`（码十六进制） | 「推错误」缺省开 |
| 漏了事件 | `DROPPED <n>`（Quartz 这边排队满了，丢了 n 个事件——可能有结果没推出来） | 总是推 |

- 推送行的开头（`RESULT` / 状态行模板 / `FAULT` / `DROPPED`）与应答的 `OK ` / `ERR ` 分得开——自定义模板时别让推送行以 `OK ` 或 `ERR ` 开头。
- **补数据**：断线、或收到 `DROPPED` 后，发 `STATUS` 取最近结果号，再用 `RESULT <号>` 逐条补；Quartz 只留**最近 100 条**结果，更早的补不回来。

结果行的占位：

| 占位 | 值 |
|---|---|
| `{resultId}` `{jobId}` `{recipeNo}` | 结果号、作业号、配方号 |
| `{state}` | `Completed / Processing / Aborted / Failed / None` |
| `{judge}` | `OK / NG / Unknown` |
| `{station}` | 工位名 |
| `{time}` | 结果时刻（ISO 8601 UTC，如 `2026-10-20T01:02:03.004Z`） |
| `{jobStart}` | 作业开始时刻（同上；没有为空） |
| `{measId}` `{partId}` | `START` / `SINGLE` 带来的测量号、零件号 |
| `{v:名字}` | 一个开放结果的值（无效为空；多值用逗号连） |
| `{values}` | 全部开放结果 `名字=值`，分号连 |
| `{{` `}}` | 字面的 `{` `}` |

状态行的占位：`{from}` `{to}` `{stateCode}`。认不出的占位原样发出去（页面会警告）；值里的换行换成空格，一条推送永远是一行；模板里没有开放结果时 `{values}` 为空（行尾会留下模板里的空格）。

## 4. 例子

服务端、访问等级「监视和控制」，对端连上 23000：

```
→ PING
← OK PING
→ PREPARE 3
← OK PREPARE
→ START LOT-7 P-001
← OK START 12
← RESULT 41 OK 宽=2.5;高=1.02
← RESULT 42 NG 宽=2.7;高=1.01
→ STATUS
← OK STATUS ContinuousExecution 3 12 0 0 1 42
→ RESULT 41
← OK RESULT RESULT 41 OK 宽=2.5;高=1.02
→ STOP
← OK STOP
→ START
← ERR START 0x2403 界面已接管（张工）：通讯插件 命令不执行
```
