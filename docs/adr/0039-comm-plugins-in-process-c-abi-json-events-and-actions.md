# 通讯插件：进程内 C ABI、事件与动作走 JSON、运行着的控制实例算受控来源

Q15「通讯插件」第一段（设计 `docs/superpowers/specs/2026-10-20-quartz-q15a-comm-plugin-host-design.md`，取舍 `docs/superpowers/specs/2026-10-20-quartz-q15a-rulings.md`）。摸底时的样子：

- 状态机 `LineRuntime`（Q13a，ADR 0027）已照 MERLIC，命令码 / 状态码 / 错误码一致；对外只有两个固定的内置控制面（产线控制块、IO 控制线），没有插件化的对外通讯。
- 三类设备插件（相机 / IO / 运动）是进程内 C ABI：版本 `(主<<16)|次`、函数表只追加、同名清单 JSON、绝不卸载。
- MERLIC：通讯插件每实例一个子进程；插件收事件（每实例广播队列、可丢）、发动作（全局 FIFO、异步、动作号）；两个导出 + 函数表 Open/Start/Stop/Close/Expose/Validate；插件声明参数、宿主生成配置界面。

我们选：

1. **进程内 C ABI**（`src/12通讯插件/CommAbi.h`）：`quartzCommAbiVersion()` + `quartzCommVTable()`，函数表 `name / version / description / capabilities / paramSpecs / validate / create / destroy / start / stop`，宿主表 `waitEvent / queueAction / getStatus / getRecipes / getResult / getResults / log`；
   插件放 `plugins/comm`，与三类设备插件同一套约定；宿主调进插件的每一次包 SEH。
2. **事件与动作的载荷是 UTF-8 JSON**：宿主纯函数生成 / 解析、用例钉住；加字段不破 ABI。
3. **事件每实例有界队列、全广播、满了丢最旧并计数**；动作排到界面线程直接交运行时（来源 `Plugin`），忙了照旧拒、插件自己重试，结果以 `ActionDone` 事件带动作号回来。
4. **访问等级 monitor / control**（插件声明 ∩ 实例配置）；**运行着的 control 实例算受控来源**（位 0x08），界面要先接管；接管时插件动作被拒。
5. **机器级配置** `config/comm_plugins.json`（实例：编号、插件、名字、启用、访问等级、日志级别、参数），读盘修复同产线控制块；参数只认插件声明的键。

考虑过：
- 照 MERLIC 每实例一个子进程：插件崩了不带走主程序，但要另做进程间通信（事件 / 动作 / 查询 / 日志都过管道）、守护与重启；Q15 先把插件模型与出厂插件做出来，接口按「能搬进子进程」设计（只有 C 字符串 / 整数 / 句柄过边界、全异步），以后可以换宿主不换插件。
- 照 MERLIC 的参数 / 元组 C API：边界宽、每加一种类型都要加函数；JSON 一个字符串过边界。
- 全局动作 FIFO（忙了排着等）：Quartz 运行时没有命令队列，其它外部来源都是忙了拒、对方重试；插件同一口径，不另起一种语义。
- 把产线控制块 / IO 控制线改写成插件：两者已在现场用、配置在各自 JSON，本段只在 Q15b 的通讯页里把它们作为「内置」条目列出，不搬。
