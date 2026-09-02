# 10应用（quartz.exe）

| 文件 | 放什么 |
|---|---|
| `main.cpp` | 入口：CrashGuard 先装，再起日志，再读配置 |
| `CompositionRoot.h/.cpp` | 组合根：按 `config/` 里的角色装配主机或从机对象图 |
| `HeadlessRunner.h/.cpp` | 无头模式：`quartz --headless recipe.json` 跑方案不起界面 |
| `CommandLine.h/.cpp` | 命令行解析 |

主机与从机跑同一个可执行文件，角色由配置决定。
