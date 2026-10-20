# 12通讯插件

通讯插件的 C 边界（Q15，ADR 0039）。对外通讯的一种方式（MQTT、REST、OPC UA、TCP 文本、存结果……）是一个插件 DLL，放在 `plugins/comm/`；照 MERLIC 通讯插件：收事件、发动作、自己声明参数。

| 文件 | 放什么 |
|---|---|
| `CommAbi.h` | 纯 C 的函数表与宿主表、事件类型、访问等级位、日志级别；`quartzCommCopyStr` / `quartzCommPutStr` 两个 static inline 助手。版本 1.2（Q15d 1.1：追加事件 RecipesChanged、起作业的动作可带 recipeId 由宿主核对；Q15g 1.2：宿主表末尾追加 getLayout、追加事件 LayoutChanged） |
| `CommPluginKit.h` | Q15c：给插件用的 C++17 工具头（只用标准库，header-only）：JSON 读写、宿主表查询循环、日志、实例配置取值 |
| `插件/事件记录/` | Q15c：出厂示例插件 `eventlogger`（只要监视；每个事件进实例日志、可选按日写文件）——也是脚手架 `scripts/new_comm_plugin.ps1` 的模板 |
| `插件/MQTT/` | Q15d：出厂插件 `mqtt`（自写 MQTT 3.1.1 客户端：订阅动作主题、发 retained 状态 / 配方、结果、错误，照 MERLIC 主题表）；编解码 `MqttCodec.h`、主题与载荷 `MqttProtocol.h`（插件与用例共用） |
| `插件/REST/` | Q15e：出厂插件 `rest`（内嵌 HTTP/1.1 服务端，照 MERLIC REST 插件的端点；带内置网页与 OpenAPI）；HTTP 拆包 `RestHttp.h`、内存数据库 `RestStore.h`、端点 `RestApi.h`、网页与规格 `RestAssets.h`（插件与用例共用；其中的 OpenAPI 由 `scripts/gen_rest_openapi.py` 生成） |
| `插件/OPCUA/` | Q15g：出厂插件 `opcua`（内嵌 OPC UA 服务器，open62541；地址空间 / 方法 / 事件照 MERLIC OPC UA 插件，只 None + 匿名）；纯逻辑 `OpcUaModel.h`、地址空间 `OpcUaSpace.h`；open62541.dll 构建后拷到 exe 旁（不进 plugins/comm）；没装 open62541 时 CMake 跳过它 |
| `插件/存结果/` | Q15f：出厂插件 `saveresults`（只要监视；每条结果写一行 CSV，表头与行照 MERLIC save-results，可加测量号 / 零件号 / 计时；三种文件名）；纯逻辑 `SaveResultsCsv.h`（插件与用例共用） |
| `插件/TCP文本/` | Q15c：出厂插件 `tcptext`（Winsock 行协议：命令 → OK / ERR、按模板推结果；服务端 / 客户端）；纯逻辑在 `TcpTextProtocol.h`（插件与用例共用） |

约束：

- 本目录**不依赖任何别的模块**：`CommAbi.h` 是纯 C（不含 Qt、HALCON、C++ 标准库头），`CommPluginKit.h` 与 `插件/` 只用 C++ 标准库与 Win32（例外：`插件/OPCUA/` 另链 vcpkg 的 open62541，C 库）；插件与组合根（`10应用`）包含这里的头。
  源码规则用例（`TestSourceRules`）把它记成模块 `12`、允许表为空。出厂插件用 `quartz_add_comm_plugin`（`cmake/QuartzCommPlugin.cmake`）编，产物落 `plugins/comm/`，不链 Qt。
- 函数表**只许末尾追加**；改了已有字段就是主版本 +1（宿主拒加载主版本不等的插件）。
- 宿主在 `src/10应用/CommPluginHost.*`（发现加载、实例、事件扇出、动作、快照），纯逻辑在 `src/10应用/CommPluginModel.*`（配置、参数声明、事件 / 动作 JSON、队列、结果仓库）。
- 写插件看 `docs/SDK-插件.md` §10；宿主用例的假插件在 `src/tests/plugins/假通讯/`（落 `testroot/plugins/comm`，不进主程序的真目录）。
