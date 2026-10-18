# Q13e 计划：数字 I/O 控制线与装配工位 IO 触发

设计：`docs/superpowers/specs/2026-10-18-quartz-q13e-io-control-design.md`（R1–R12）。工作树 `.claude/worktrees/q13e-io-link`（从本地 main `63d06a9` 开）。
每段独立可验；用例名英文、以 `Q13e` 开头（变异按 `-tc=Q13e*` 选）；界面场景走 AsmUiRig 子进程；先红（变异）在收尾时做。

## T1 运行时：受控按来源合并（R4，`LineRuntime.{h,cpp}`、`LineStateView`、`RunWindow`）

- `setRemoteControlled(LineSource, bool)`（一组来源；任一份在就受控；撤到一份都不剩才结束接管）；旧的 `setRemoteControlled(bool)` 保留 = PLC 那一份。
- `remoteSourcesText()`：PLC / IO / PLC + IO；`uiMayControl`、`takeOver`、`release`、`accessAllows` 的文字与审计按它写。
- 界面：运行态 chip 的受控后缀、tooltip、菜单「接管产线」文字按来源写（只有 PLC 时与原来逐字相同）。
- 用例：TestLineRuntime（两份并存、撤一份仍受控、撤完结束接管、文字）；TestLineStateView（IO 后缀）。

## T2 控制线核心（R2、R3、R7，`src/01视觉内核/运行时/LineIoControl.{h,cpp}`，新）+ 内存 IO 函数表（R12，`src/tests/MemIo.h`，新）

- `LineIoMap`（各信号的线号，-1 = 不接）、`LineIoStatus`（状态位、状态、接管、出错、清零条件）、`LineIoControl`（轮询线程、去抖、电平 / 沿、在途命令、拉低期、出错锁存、
  结果收件箱、输出写序与变了才写、起来时已为 1 的不算、关时全写 0）。
- 用例（TestLineIoControl，新）：设计 §5 第一条全部。

## T3 控制线服务与组合根（R1、R6、R7，`src/10应用/LineIoService.{h,cpp}`，新；`LineSteps`、`main.cpp`）

- 配置解析（`config/line_io.json`）与校验；开设备（经 `IoPluginHost`；用例直接给函数表）、核线号与路数；命令投回界面线程（来源 IO）；
  `stateChanged → pushStatus`；收件箱挂汇集器；断线监视；`commandFailed` 信号；`checkIoConflict`（`LineStepDeps::fnIoCheck` + 换型预检）。
- main：开机前起（受控时开机不自动运行）；报警台账接 `commandFailed` / `linkLost`；退出顺序（运行时 → 控制块 → 控制线）。
- 用例（TestLineIoService，新）：配置各条、路数、冲突、端到端（运行时 + 汇集器 + `MemIo`）。

## T4 装配工位 IO 触发（R8–R10，`AsmIoListener.{h,cpp}`（新）、`AssemblyDef`、`AssemblyAssembler`、`SolutionAssembler`）

- `AsmIoDef`（JSON `io`，开着才写）与校验（三选一、线号重复、动作码 1–8、忙与完成至少一根）；`AsmIoListener`（四相握手、只认来源 IO 的完成、几根同时取最小）。
- 组合根：build 时按设备名向装配器取设备（不在 / 线号超路数拒）、start / stop / quiesce / 拆工位钩子；装配工位的工位触发设成 IO 拒。
- 用例：TestAsmTrigger（监听器各条）、TestAssemblyDef（往返与校验）、组合根用例（设备不在、超路数、工位触发 IO 拒）。

## T5 向导（R11，`AsmCreate`、`AsmWizardModel`、`AsmWizardPage`）

- `asmTriggerChoices` 认 IO 设备（没有时灰）；`setTrigger("io", 设备)`、`triggerId()` 认 io、缺省线号；页面：设备下拉 + 一行线号（全流程触发、忙、完成、OK、NG）。
- 用例：TestAsmCreate / TestAsmWizardModel（改两条钉着灰的、加有设备 / 没设备、缺省线号、改线号）；界面场景量窗口实宽不变。

## T6 文档

- 参考文档 `docs/reference/line-io.md`（新：接线、时序、各信号、与 MERLIC 的差异、装配工位 IO 握手）；ADR 0031；CONTEXT（IO 控制线、装配工位 IO 触发）；README 配置文件一节；i18n。

## T7 收尾

- 新增生产代码逐行注释（子代理补，脚本核代码一字没动）→ 整分支评审（两人：正确性 / 规格与用例）→ 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康、脚手架）→
  DEVLOG / HANDOFF → 本地提交（不推送）。

## 实际差异（2026-10-18 收尾时补；取舍逐条见 `docs/superpowers/specs/2026-10-18-quartz-q13e-rulings.md`）

- T1：照计划；顶栏的控制方信息（`LineViewInput` / `LineControlInfo`）另加 IO 控制线的四项（摘要、通断、失败原文、配置问题）。
- T2：几根沿同时上升只做最高的一条、其余丢（计划只写了优先级）；读失败恢复后按处理过的电平比；Ready 回 1 那一拍不受理下一单；本地拒也开拉低期。
  评审后：Ready 两个方向写序不同、定基准前不就绪、久读不到才落 Ready、拉低期 = max(readyLowMs + debounceMs, pollMs)、作业号认新单、
  已在目标状态的停止 / 启动连续当做成；换算抽成纯函数 `lineIoStatusOf`。
- T3：退出顺序评审后改成 运行时 → IO 控制线 → 控制块（计划写 运行时 → 控制块 → 控制线）；启动代次；时间参数要整数；断线监视加用例钩子。
- T4：起监听时遗留的动作输入回出错 + 完成（设计 R9 原写「不算、等全部回 0」）；判 NG 的错误码收成 `asmIsNgError` 一处。评审后：在跑那一单的完成先收先写、
  第一拍先清握手输出、拆工位窗口里交出的一单当场中止；同一份定义里相机同步线撞握手线拒；IO 线占用核对 `asmCheckIoLineClaims`（`AsmCreate`，装配期调）。
- T5：第一根动作线带动作下拉（计划写「全流程触发」一行）。评审后：缺省线按已知路数、第 1 步核设备与输入输出路数、输入路数钩子 `fnIoInputCounts`、框上限不夹草稿。
- T6：照计划；评审后参考文档按评审改（等待条件、写序两个方向、锁存窄口径、占用规则、假 IO 回环提醒）。
- T7：两位评审员（A 严重 0 / 重要 6 / 次要 7；B 严重 0 / 重要 6 / 次要 13 / 变异推演约 90）全部修掉或写成取舍；
  变异 117 条 116 红、1 条（拆工位钩子里 quiesce 监听器那一行）写成取舍；闸门见取舍文档 §1。
