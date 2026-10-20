# Q15 通讯插件：总体切段与关键取舍（2026-10-20）

> 依据：台账 `.superpowers/sdd/2026-10-20-q15-comm/` 的 `survey-merlic-q15.md`（MERLIC 26.03 通讯插件 / 流程集成）、`survey-quartz-comm.md`（Quartz 现状）。各段设计：`2026-10-20-quartz-q15a-comm-plugin-host-design.md` 起。

## 0. 一句话

Quartz 已有 MERLIC 式状态机（LineRuntime）与两个固定的内置控制面（PLC 产线控制块、IO 控制线），缺的是「插件化」：照 MERLIC 把对外通讯做成**插件实例**——插件收事件（监视）、发动作（控制），宿主管实例的增删启停、声明式参数生成配置界面、按实例日志；再用这套底座做出厂插件（TCP 文本、MQTT、REST、结果保存），OPC UA 视外部库情况定。

## 1. 关键取舍（先定，各段设计再细化）

> Q15a 定稿之后**以 Q15a 设计（R1–R12）与取舍（T1-a…T1-x）为准**：下面 R1 / R2 / R3 / R4 / R10 的原写法已被定稿替代（各条末尾注明），后面几段照定稿接。

- Q15-R1 **进程内加载 + 每实例独立线程**（不照 MERLIC 每实例一个子进程）：与相机 / IO / 运动三类插件同一套 C ABI 套路（版本号、函数表只追加、清单 JSON、绝不卸载、SEH 包调用）；隔离靠「插件只经宿主 API 碰内部、宿主调用全在实例线程或带超时」。（Q15a 定稿：宿主调进插件都在界面线程上、不设超时，`stop` 要很快返回——取舍 T1-h。）
  代价：插件崩会带走主程序（MERLIC 只死一个子进程）。子进程隔离记为以后（接口按「可以搬进子进程」设计：只有 C 值与句柄过边界、全异步）。
- Q15-R2 **ABI 照 MERLIC 的形状、改成 Quartz 的套路**：导出 `quartzCommAbiVersion()` + `quartzCommVTable()`；函数表 `info / open / start / stop / close / expose / validate`；宿主 API 表（插件拿到的回调）：`queueAction`、`tryGetEvent`、`getSystemStatus`、`getRecipeList`、`getResultById`、`log`、`getConfig`、`setUserData`。文件放 `plugins/comm/`，清单 JSON `{brand, runtimeDirs}`。（Q15a 定稿：函数表 `name / version / description / capabilities / paramSpecs / validate / create / destroy / start / stop`，宿主表 `waitEvent / queueAction / getStatus / getRecipes / getResult / getResults / log`——设计 R2。）
- Q15-R3 **动作 = LineRuntime::submit**：来源 `LineSource` 加 `Plugin`（带实例编号，进受控来源位掩码之外另记；Q15a 定稿：进掩码，位 0x08，调用者名「插件:<实例名>」——设计 R6），码值同 MERLIC 动作 1–9 / Quartz 命令码；完全异步：返回动作号，结果经带同一动作号的事件回来；`userId` 原样带回。
- Q15-R4 **事件 = 统一事件流**：StateChanged / RecipePrepared / RecipeUnprepared / JobStarted / AcquisitionDone / ResultReady / Ready / Error / Shutdown，每个实例一条有界队列、全广播、队满丢最旧并计数（插件必须容忍丢事件）；ResultReady 带结果号、作业号、配方号、状态、判定、开放结果值（名字 + 类型 + 值）、`measId` / `partId`、时间（墙钟、执行起止、采集 / 处理耗时）、可选图像引用。（Q15a 定稿：AcquisitionDone 不做；时间只有墙钟与作业开始 `jobStart`，每件的执行起止与耗时留给 Q15f，图像留给 Q15d——取舍 T1-f、T1-r。）
- Q15-R5 **访问等级**：插件声明 monitor / control，用户添加实例时可收窄；control 实例发的动作在「界面接管」时被拒（同 MERLIC FrontendAccess）；没有独占控制（同 MERLIC），来源记进审计。
- Q15-R6 **配置**：机器级 `config/comm_plugins.json`（实例：编号、插件、名字、访问等级、日志级别、用户参数）；插件 `expose` 声明参数（键、显示名、类别、单位、首选控件、范围 / 值列表、缺省），`validate` 回消息 / 单项错误 / 禁用；运行中不可改、有未保存改动不能启动；**热加载**：保存后停起该实例，不重启程序。
  （Q15b 定稿改掉了一部分：改了就生效、没有保存 / 放弃，运行中也能改、停手 1.5 s 按新参数重起；有 error 的改动不生效、此时「启动」灰着——取舍 B-a / B-b / B-c / B-n。）
- Q15-R7 **界面**：设备窗口加「通讯」页（照 MERLIC RTE Setup「通讯」选项卡）：左实例列表（状态 / 编号 / 名字、添加 / 删除 / 启停）、右只读插件参数 + 按类别折叠的用户参数（复用 Q14 属性面板的编辑器思路）、底部启动 / 删除 / 放弃 / 保存；实例日志（最近 N 条）；能力 `EditComm`（工程师以上）。
  现有两个内置控制面（产线控制块、IO 控制线）在列表里作为「内置」条目显示状态与入口（配置照旧在各自 JSON，本段不搬）。
  （Q15b 定稿：底部是消息条、提示、启动 / 停止 / 删除与实例日志，固定在右栏底部不随参数滚动；没有保存 / 放弃——取舍 B-a、B-k。）
- Q15-R8 **出厂插件**：TCP 文本（行协议：`START` / `STOP` / `PREPARE <id>` … → `OK` / `ERR`；结果行模板；monitor+control）、MQTT（自写 3.1.1 客户端：action 主题 JSON、retained 状态、结果 JSON、可选图像 base64；不做 TLS）、REST（Qt6::HttpServer：状态机 / 动作 / 结果 / 事件，最小内置网页）、结果保存（CSV：每件一行，作业号 / 结果号 / measId / partId / 计时 / 开放结果值；对标 save-results，收 Q13d R12）。
- Q15-R9 **OPC UA**：本机无 Qt OPC UA；但 vcpkg（工程预设已接 `vcpkg.cmake`）里**已装 open62541 1.4.14**（`installed/x64-windows/bin/open62541.dll` 在，C 库、MPL 2.0）→ Q15g 用它做服务器插件（只做插件 DLL 依赖，主程序不链）。
  MQTT：vcpkg 有 mosquitto 的 share 目录但 bin 里没有 DLL，paho 只有 port 没装——MQTT 3.1.1 客户端自写（QTcpSocket 之上，CONNECT / PUBLISH / SUBSCRIBE / PINGREQ，QoS 0/1）。
- Q15-R10 **结果记录补字段**：`LineResultRecord` 加 `measId` / `partId`、执行起止、采集 / 处理耗时；Start 动作可带 measId / partId 与迭代参数（同控制块的会话覆盖）。（Q15a 定稿：做了 measId / partId 与作业开始墙钟；每件计时 Q15f、迭代参数随动作带按需。）

## 2. 切段（每段：设计 → 计划 → 实现 → 两份评审 → 变异 → 闸门 → 本地提交）

| 段 | 内容 | 依赖 |
|---|---|---|
| Q15a | 通讯插件 ABI（`CommAbi.h`）、宿主 `CommPluginHost`（发现、加载、实例、线程、SEH）、动作入口（LineSource::Plugin + 动作号 + 事件回执）、事件流（广播队列、丢事件计数）、结果记录补字段、配置文件读写与校验；用例用测试插件 DLL（fake comm plugin） | — |
| Q15b | 设备窗口「通讯」页（实例列表、添加 / 删除 / 启停、声明式参数界面、校验消息与禁用、改了就生效（定稿不设保存 / 放弃，取舍 B-a）、热加载）、实例日志、能力 `EditComm`、内置控制面条目 | Q15a |
| Q15c | TCP 文本插件（控制 + 监视、结果行模板）+ SDK 文档与 `scripts/new_comm_plugin.ps1` 脚手架 + event-logger 示例 | Q15a |
| Q15d | MQTT 插件（自写 3.1.1 客户端、动作主题、retained 状态、结果 JSON、图像） | Q15a |
| Q15e | REST 插件（Qt6::HttpServer、内置网页）+ 部署 HttpServer DLL | Q15a |
| Q15f | 结果保存插件（CSV / 按日轮转、计时、measId / partId） | Q15a |
| Q15g | OPC UA（视 open62541 可得性；不可得则只出取舍与接口占位） | Q15a |

## 3. Q15a 评审转给后面几段的事（都能不破 ABI 地加：末尾追加事件类型 / JSON 加字段 / 宿主表末尾追加）

- **每件计时**（Q15f，也给 Q15d `processingTimes`）：结果记录加每件的执行起止与处理耗时（RunRecord 已有帧时刻与完成时刻）；`jobStart` 保持作业级。
- **图像结果**（Q15d 开工前定）：ABI 1.1 加取图入口；记录持帧就占帧池块，结果仓库要存图得先编码、拷贝。
- **配方目录变了**（Q15d）：加一个 RecipesChanged 事件（refreshRecipes 里发），MQTT / REST 不用轮询配方表。
- **参数控件提示**（Q15b / Q15f）：参数声明加 `widget`（目录 / 文件选择），解析时不认识的键本来就忽略。
- **结果布局查询**（Q15g）：OPC UA 要在第一件结果之前建地址空间——给一个「当前结果区清单」查询。
- **Q15b 界面要说的**：选 control / both 会让开机不自动运行、界面启停 / 重装要先接管；「导入配置」会停掉全部实例、接管随之结束；读坏过的配置存盘前先备份成 `.bad`；存盘时参数要不要按声明收拾（读盘时原样保留）在 Q15b 定。
