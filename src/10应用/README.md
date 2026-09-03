# 10应用（quartz.exe）

| 文件 | 放什么 |
|---|---|
| `main.cpp` | 入口：CrashGuard 先装，再起日志，再读配置（S0-b2 已落地） |
| `CompositionRoot.h/.cpp` | 组合根：按 `config/` 里的角色装配主机或从机对象图（S4） |
| `SolutionAssembler.h/.cpp` | 方案装配：相机去重、帧扇出、软触发接线（S0-b3） |
| `HeadlessRunner.h/.cpp` | 无头模式：`quartz --headless --frames N --fps F [--root 目录] [--solution 文件]` 装钩子、起日志、加载插件、装配方案、跑 StationRunner 并消费约定记录数、打印统计后有序停机（S0-b3） |
| `CommandLine.h/.cpp` | 命令行解析（S0-b2 已落地） |

主机与从机跑同一个可执行文件，角色由配置决定。
