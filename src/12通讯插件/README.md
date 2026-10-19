# 12通讯插件

通讯插件的 C 边界（Q15，ADR 0039）。对外通讯的一种方式（MQTT、REST、OPC UA、TCP 文本、存结果……）是一个插件 DLL，放在 `plugins/comm/`；照 MERLIC 通讯插件：收事件、发动作、自己声明参数。

| 文件 | 放什么 |
|---|---|
| `CommAbi.h` | 纯 C 的函数表与宿主表、事件类型、访问等级位、日志级别；`quartzCommCopyStr` / `quartzCommPutStr` 两个 static inline 助手 |

约束：

- 本目录只有头文件，**不依赖任何别的模块**（不含 Qt、HALCON、C++ 标准库头）；插件与组合根（`10应用`）包含它。源码规则用例（`TestSourceRules`）把它记成模块 `12`、允许表为空。
- 函数表**只许末尾追加**；改了已有字段就是主版本 +1（宿主拒加载主版本不等的插件）。
- 宿主在 `src/10应用/CommPluginHost.*`（发现加载、实例、事件扇出、动作、快照），纯逻辑在 `src/10应用/CommPluginModel.*`（配置、参数声明、事件 / 动作 JSON、队列、结果仓库）。
- 写插件看 `docs/SDK-插件.md` §10；宿主用例的假插件在 `src/tests/plugins/假通讯/`（落 `testroot/plugins/comm`，不进主程序的真目录）。
