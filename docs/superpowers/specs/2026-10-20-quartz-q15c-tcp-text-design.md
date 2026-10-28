# Q15c 出厂通讯插件「TCP 文本」、事件记录示例、插件工具头与脚手架（设计，2026-10-20）

> Q15「通讯插件」第三段（总体 `2026-10-20-quartz-q15-comm-plugins-overview.md` Q15-R8；底座 Q15a 设计 `2026-10-20-quartz-q15a-comm-plugin-host-design.md`；界面 Q15b 设计 `2026-10-20-quartz-q15b-comm-page-design.md`）。
> 摸底：台账 `.superpowers/sdd/2026-10-20-q15-comm/survey-merlic-q15.md`（MERLIC 示例插件 action-sender / event-logger / save-images，`pMV` 前缀）、`survey-quartz-comm.md`（缺口「没有 TCP 文本控制面插件」），以及本段开工前的代码摸底（ABI、假插件、CMake、脚手架、联网代码、SDK 章节）。
> 取舍 `docs/superpowers/specs/2026-10-20-quartz-q15c-rulings.md`，计划 `docs/superpowers/plans/2026-10-20-q15c-tcp-text.md`。

## 0. MERLIC vs Quartz 现状 vs 本段

| 方面 | MERLIC | Quartz 现状（Q15b 之后） | 本段 |
|---|---|---|---|
| 出厂插件 | MQTT、OPC UA、Hilscher、EtherNet/IP、PROFINET、数字 IO；TCP 套接字是单独附加件 | 只有用例用的假插件（落 testroot），真程序的 `plugins/comm` 是空的 | 第一个出厂插件「TCP 文本」（行协议：命令 → 应答，结果行推送） |
| 示例插件 | action-sender（TCP 收 6 字节包 → 动作，控制）、event-logger（只记事件，监视）、save-images，C++17 源码随 SDK | 文档让人照抄 `src/tests/plugins/假通讯/FakeComm.cpp`（里面全是测试开关） | 「事件记录」示例插件（监视；每个事件进实例日志、可选按日写文件），同时是脚手架的模板 |
| 插件开发工具 | SDK 头 + 示例；JSON 自己解析 | 只有纯 C 的 `CommAbi.h`；仓库里没有给不链 Qt 的插件用的 JSON 库（假插件按子串找键） | `CommPluginKit.h`：C++17、只用标准库的工具头（JSON 读写、查询循环、日志、配置取值） |
| 脚手架 | 没有 | 工具 / 相机 / IO / 运动有 `new_tool.ps1`、`new_camera.ps1`；通讯插件没有 | `scripts/new_comm_plugin.ps1`（拷事件记录示例、改名、登记根 CMake） |
| 构建 | — | `quartz_add_camera_plugin` 不链 Qt；没有 Winsock 用法 | `quartz_add_comm_plugin`（落 `plugins/comm`、带 12 的头），TCP 文本插件链 `ws2_32` |

## 1. 需求（R）

- **R1 不链 Qt**：出厂通讯插件与示例只用 C++17 标准库 + Win32（Winsock），照 `quartz_add_camera_plugin` 的口径（插件不跟宿主的 Qt 版本绑在一起；第三方照着写也不需要 Qt）。
- **R2 工具头** `src/12通讯插件/CommPluginKit.h`（C++17、header-only、只用标准库，命名空间 `quartz::commkit`）：
  - JSON：`parseJson` / `JsonParser::parse`（对象 / 数组 / 字符串含 `\uXXXX` 与代理对 / 数 / 布尔 / null；深度上限 64；坏输入返回假并给「第 n 个字节：原因」）、
    `JsonValue`（`toBool / toDouble / toInt / toStr / numberText / size / at / keyAt / operator[] / has`，取不到给缺省或 null）、写（`jsonQuote`、`JsonObjectWriter` 的 `str / num / real / boolean / raw / text`）；
  - 宿主表：`hostQuery`（按返回的字节数开够再调，最多 8 次）与 `hostStatus / hostRecipes / hostResult / hostResults`、`hostLog`（写实例日志，不做格式化）、`eventName`；
  - 配置：`parseInstanceConfig` → `InstanceConfig`（`nId / strName / strAccess / strLogLevel / objParams`，`paramStr / paramInt / paramReal / paramBool` 取参数带缺省）。
- **R3 事件记录示例** `src/12通讯插件/插件/事件记录/EventLogger.cpp` → `quartz_comm_eventlogger.dll`（插件名 `eventlogger`，只要监视）：
  每个事件一行进实例日志（`<事件名> <载荷 JSON>`，可选只记哪几类）；参数 `toFile`（布尔）与 `dir`（文本，空 = 程序目录下 `logs/comm_events`）为真时按日追加到 `<dir>/<实例名>_YYYYMMDD.log`。
  这份源码是脚手架的模板：注释写清「在哪里改」——参数声明、校验、事件处理、发动作的示范（注释掉的一段）。
- **R4 TCP 文本插件** `src/12通讯插件/插件/TCP文本/` → `quartz_comm_tcptext.dll`（插件名 `tcptext`，监视 + 控制）：
  - **连接**：`mode` = 服务端（默认；监听 `bind:port`，最多 `maxClients` 个连接，满了回一行错误就关）/ 客户端（连 `host:port`，断了每 `reconnectSec` 秒重连）。
  - **收**：按行（CR、LF、CRLF 都算一行结束；一行最多 4096 字节，超了回错误、丢到下一个行结束）；UTF-8；动词不分大小写，参数空格分开。
  - **命令**（控制类要实例授予了控制，不然回 `ERR <动词> 1 monitor only`）：

    | 命令 | 动作 / 查询 | 成功应答 |
    |---|---|---|
    | `AUTO` | SelectModeAutomatic | `OK AUTO` |
    | `PREPARE <配方号>` | PrepareRecipe | `OK PREPARE` |
    | `UNPREPARE` | UnprepareRecipe | `OK UNPREPARE` |
    | `SINGLE [测量号 [零件号]]` | StartSingleJob | `OK SINGLE <作业号>` |
    | `START [测量号 [零件号]]` | StartContinuous | `OK START <作业号>` |
    | `HALT` / `STOP` / `ABORT` / `RESET` | Halt / Stop / Abort / Reset | `OK <动词>` |
    | `STATUS` | getStatus | `OK STATUS <状态> <配方号> <作业号> <忙 0/1> <接管 0/1> <受控 0/1>` |
    | `RECIPES` | getRecipes | `OK RECIPES <n>`，接着 n 行 `RECIPE <号> <已准备 0/1> <名字>` |
    | `RESULT [结果号]` | getResult（不给 = 最近一条） | 按结果行模板的一行 |
    | `PING` | — | `OK PING` |
    | `HELP` | — | `OK HELP <动词列表>` |

  - **应答时机**：动作是异步的——`queueAction` 当场被拒就当场回 `ERR <动词> <拒绝码 1–5> <原因>`；收下了等 `ACTION_DONE` 再回 `OK …` 或 `ERR <动词> <码（十六进制，如 0x2404）> <原因>`（`userId` 带「连接序号:命令序号」，回给发命令的那个连接；连接已断就不回）。
    格式错（不认识的动词、缺参数、配方号不是数）回 `ERR <动词> 0 <原因>`。
  - **推**（发给全部连接）：`RESULT_READY` → 按 `resultTemplate` 展开一行（空 = 不推）；`STATE_CHANGED` → `stateTemplate`（缺省空 = 不推）；`ERROR` → `sendErrors` 为真时 `FAULT <码> <原因>`；
    事件带 `dropped` → `DROPPED <n>`（评审修正：原来叫 `ERROR`，与 `ERR` 前缀相同；丢事件原来不说，取舍 C-r）。
  - **评审修正**（取舍 C-p…C-u）：`RESULT` 查询回 `OK RESULT <行>`（模板空时按缺省模板）；`STATUS` 末尾加最近结果号；`HELP` 不分访问等级；监听地址只认 IPv4、对端地址不许 `0.0.0.0`；
    参数不是 UTF-8 拒；配方号 ≤ int32、结果号 ≤ uint32；连接开 TCP 保活；对端半关时发完应答、等完动作再关；动作 30 s 等不到 ActionDone 回 `no answer`；客户端一次连接最多等 3 s。
  - **结果行模板**占位：`{resultId} {jobId} {recipeNo} {state} {judge} {station} {time} {jobStart} {measId} {partId}`、`{v:名字}`（那一个开放结果的值；无效 / 没有 = 空；多值用逗号连）、
    `{values}`（全部 `名字=值` 用分号连）、`{{` / `}}`（字面的花括号）。不认识的占位原样留着、校验给警告。缺省模板 `RESULT {resultId} {judge} {values}`。
    状态行模板占位 `{from} {to} {stateCode}`；值里的换行替换成空格（一条推送永远是一行）。
  - **发**：每行以 `terminator`（CRLF 缺省 / LF / CR）结尾；每个连接一个发送缓冲，积压超过 1 MiB（对端不收）就断开它并记一条警告。
  - **参数**（声明顺序 = 页面顺序）：连接类（mode、bind、host、port、maxClients、reconnectSec）、协议类（terminator、resultTemplate、stateTemplate、sendErrors）。
  - **校验**：客户端模式 `host` 空 / 不是 IPv4 或 localhost / 是 0.0.0.0 → 单项 error；服务端模式监听地址不是 IPv4 → error；端口 < 1024 → warning（要管理员权限）；模板里不认识的占位 → warning；结果模板空 → info「不推结果」；服务端模式压灰 host / reconnectSec，客户端模式压灰 bind / maxClients。
  - **线程**：一个插件线程：`select`（10 ms）处理网络 → `waitEvent(0)` 取空事件队列 → 循环；收到 SHUTDOWN 或停止标志就关全部套接字退出。`stop` 只置标志并 join（≤ 一次循环）。
- **R5 构建**：`cmake/QuartzCommPlugin.cmake` 的 `quartz_add_comm_plugin(<目标> SOURCES … [LIBS …])`：共享库、带 `src/12通讯插件` 头、不链 Qt、落 `build/<配置>/plugins/comm`（同 `quartz.exe` 旁的 `Paths::pluginsComm()`）。
  根 CMake 在 `quartz_add_camera_plugin` 之后 include，`add_subdirectory` 两个出厂插件；用例程序依赖它们（场景从真目录加载）。
- **R6 脚手架** `scripts/new_comm_plugin.ps1 -Name <PascalCase> -Display <目录名> [-PluginName <小写名>] [-Control] [-DryRun]`：
  拷 `事件记录/EventLogger.cpp` → `src/12通讯插件/插件/<Display>/<Name>.cpp`，改插件名、说明、目标名，`-Control` 时能力加控制；生成 `CMakeLists.txt`；在根 CMake 的锚点后登记一次 `add_subdirectory`。
  UTF-8 带 BOM、CRLF（同另外两个脚本）；生成的源码 UTF-8 无 BOM、跟原文件行尾。
- **R7 文档**：`docs/通讯插件-TCP文本.md`（给对接方：连接、命令表、应答、推送、模板、例子会话）；SDK §10 改「起步」：用工具头 + 脚手架；§11 交付清单通讯插件一条补脚手架；`src/12通讯插件/README.md` 列工具头与出厂插件。
- **R8 用例**：
  - 工具头：JSON 解析（转义、`\u` 与代理对、数、嵌套、深度上限、坏输入）、写（转义、往返）、配置取值；
  - TCP 文本的纯逻辑（放在插件目录的 `TcpTextProtocol.h`，header-only，插件与用例共用）：命令解析、动作 JSON、应答格式、模板展开（每个占位、`{v:…}` 多值与无效、`{{}}`、不认识的占位、换行）、校验结论；
  - 端到端（真宿主 + 假产线 + 真 DLL 从 `build/<配置>/plugins/comm` 加载 + `QTcpSocket` 当对端）：服务端模式 PING / STATUS / RECIPES、监视实例拒控制、控制实例 START → OK 带作业号、结果推送按模板、HALT、坏命令、超长行、满员、客户端模式连本地 `QTcpServer` 收推送、停实例时连接被关；
  - 事件记录：起实例 → 事件进实例日志、写文件（临时目录）。
  - 脚手架：`-DryRun` 演练 + 一次真跑（生成、构建、加载、删回去）记进取舍。

## 2. 不做

- TLS、认证（TCP 文本是明文行协议；对外网要放在可信网段——写进协议文档）。
- 二进制协议、MERLIC action-sender 的 6 字节包。
- 插件文字的翻译（插件不链 Qt；出厂插件的参数标题、校验消息用中文，取舍 C-g）。
- 每件计时、图像结果（Q15d / Q15f）。
