# Q15f 存结果插件与每件计时（计划，2026-10-20）

> 设计 `docs/superpowers/specs/2026-10-20-quartz-q15f-save-results-design.md`（R1–R7），取舍 `…-q15f-rulings.md`（F-a…）。tracer bullet 竖切；同 Q15e 的套路：P1–P4 → 两份评审 → 变异 → 闸门 → 提交。

## P1 每件计时（tracer：宿主结果记录 → RESULT_READY → REST 的 processing_times）

1. `LineResultRecord` 加计时四个量；`LineResultHub` 单件 / 单次运行并工位按 F-a / F-b 算；用例 `TestLineResults` 补。
2. `commResultJson` 加 `timing`（ABI 只加字段）；宿主用例补。
3. REST `processing_times`、MQTT `processingTimes` 填上；各自用例改。

## P2 存结果纯逻辑

1. `src/12通讯插件/插件/存结果/SaveResultsCsv.h`：参数、校验、文件名、表头、行（引号、分隔符、多值、无效）；用例 `TestSaveResultsCsv.cpp`。

## P3 插件主体

1. `SaveResults.cpp`：事件循环、配方准备 / 卸载 / 换配方开关文件、表头变了另开、按日换文件、每行落盘；CMake 登记。
2. 端到端 `TestSaveResultsPlugin.cpp`（真宿主 + 假产线 + 真 DLL，临时目录）。

## P4 文档

1. `docs/通讯插件-存结果.md`；SDK §10、12 README、根 README、CONTEXT；MQTT / REST 对接说明里 processingTimes 的说法。

## 实际差异

- P1：计时用 `LineTiming`（耗时按整数微秒，写 JSON 时才除 1000）与三个纯函数 `timingOfRecord` / `mergeTimings` / `singleJobTiming`；开始锚在工位线程盖的墙钟上；
  单次运行按 MERLIC 口径（从作业开始算、结束 = 出结果）——都是评审后的改法（A-M1…A-M5、B-I1、B-I2，取舍 F-a / F-l）。
- P2：「要不要换文件」「哪个事件关文件」「新的准备期」抽成纯函数（decideFile / closeReasonOfEvent / startsPreparePeriod），目录判据 directoryProblem 校验与起实例共用。
- P3：评审后加了：配方号格式按准备期清空（F-n）、写不了计数与节流、约每秒提交到盘、半行补换行、共享冲突换后缀、停时写完排着的（F-e、F-k、F-o）；
  通讯页参数的控件提示 `widget: directory`（Q15b R12 推下来的，评审 B-I3）。
- 额外：REST 的 OpenAPI 生成脚本挪进 `scripts/gen_rest_openapi.py`（原在 .tmp_test，Q15 收尾会删）；`processing_times` 的 schema 改成 null 或 ProcessingTimes。
