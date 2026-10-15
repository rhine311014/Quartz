# Q13a 产线运行时——实施计划（2026-10-15）

设计：`docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md`（R1–R5）。台账：`.superpowers/sdd/2026-10-15-q13-runtime-recipe/progress.md`。
工作树 `.claude/worktrees/q13-runtime`，分支 `worktree-q13-runtime`（从 Q12c 收尾 `06a89a0`）。一次性文件 `.tmp_test/q13/`。

## T1 运行时核心（`src/01视觉内核/运行时/`，新静态库 `quartz_runtime`）

- `LineTypes.h`：`LineState`、`LineCommand`（MERLIC 码 0–11）、`LineSource`、`LineCaller`、`LineResult`、状态码 / 状态位 / 错误码常量、中文名函数。
- `LineRuntime.{h,cpp}`：`LineSteps`；`submit` 表驱动准拒；`settle`；`boot`；`reassemble`；优雅停止（定时器）；忙；出错态 + `errorRaised`；审计；写入权限（受控 / 接管 / 交还 / 自动交还）；
  `attachRecipeManager`（三个回调 + `switching` 两头）；`shutdown`。
- 用例 `TestLineRuntime.cpp`（假步骤）：命令 × 状态准拒表、状态推导、启动失败进出错态 + 报警、复位恢复、停机后只能复位、优雅停止等动作与超时转中止、忙时拒、嵌套事件循环拒忙、
  换型保持原运行态、换型前在跑结束没在跑 → 出错、写入权限矩阵、自动交还、审计条数与执行者、开机失败进出错态。先红后绿。

## T2 `makeLineSteps` + 组合根回归

- `src/10应用/LineSteps.{h,cpp}`：`LineStepDeps`（装配器、主从、对位、装配工位组合根、方案、相机模板、三个桥、`fnBeforeStart` / `fnAfterAssemble`）→ `LineSteps`；
  把 `main.cpp` 的 `assembleOnly` / `assembleAndStart` 搬进来（原样逐字，注释跟着搬）。`SolutionAssembler` 加 `releaseAll()`（停 + 拆容器）给停机用。
- 用例 `TestLineSteps.cpp`（`AsmImageRig` + FakePlc）：换型之后 / 回滚之后 / 启动之后 / 复位之后装配工位 PLC 命令字轮询都起来（起第一拍清旧状态 + 命令字回完成）。
  **先红**：用一份按原 main 换型启动回调写的步骤（不起装配工位）跑同一条用例，红；换成 `makeLineSteps` 绿。

## T3 main 收口

- 九条启停路改走运行时：开机 `boot`、顶栏（RunWindow 改接运行时）、换型（`attachRecipeManager`）、应用拓扑 / 标定 / 设备窗口 / BV 导入 / 改表三件 / 从机推送走 `reassemble`。
- 开机失败不退出（界面模式）；README 退出码表改写。标定保存后保持原运行态。顶栏「工位启停」审计删掉（运行时记）。报警台账接 `errorRaised`。
- 回归：全量 + 界面场景（启停、换型、应用拓扑）。

## T4 产线控制块与控制服务

- `LineControlBlock.{h,cpp}`（01 / quartz_runtime，只认 `align::IBvWordIo`）：轮询线程、握手、遗留命令、错误队列与确认、心跳、状态写入节流、关闭时写停机。
- `src/10应用/LineControlService.{h,cpp}`：读 `config/line_control.json`（`LineControlConfig` 解析 + 校验）、自建一条通道（`comm::CommPool`）、`BvChannelWordIo`、控制块、执行器（投回运行时）、状态推送；
  字数上限核；开机时建、退出时先停。
- 用例：`TestLineControlBlock.cpp`（内存字读写 + 假执行器）、`TestLineControlService.cpp`（配置解析 / 校验；FakePlc Modbus 端到端一轮：5 → 136 → 8 → 40；接管时 0x2403）。

## T5 写入权限与界面

- `Capability::TakeOverLine`（追加在末尾；工程师、管理员）；`PermGuard` 降回操作员 → 运行时自动交还。
- 顶栏：运行态 chip 改 `ElidedChip` + 菜单（接管 / 交还 / 复位 / 停机）；启停按钮三态（启动 / 停止 / 复位）+ 受控灰；进调机门（问 → 接管 → 回生产自动交还）；换型前过写入权限。
- ~~装配看板运行段 chip 用产线状态。绑定控件：新种类「执行状态」、按钮动作「复位」「接管 / 交还」。~~（实现时取舍 T5：看板不改、绑定控件挪 Q14）
- 用例：TopBar / RunWindow 单测（状态文字、按钮三态、受控灰）、子进程场景（受控 → 接管 → 可启停 → 降回操作员自动交还；出错 → 复位；窗口实宽不变；执行状态控件随状态变）。

## T6 收尾

- ADR 0027（产线运行时与机器级控制块）、参考文档 `docs/reference/line-control-block.md`（地址表、命令码、状态码、状态位、错误码、握手时序、与 MERLIC 的差异、PLC 侧示例）、
  CONTEXT（产线运行时、产线状态、产线控制块、接管）、i18n、取舍记录 `docs/superpowers/specs/2026-10-15-quartz-q13a-rulings.md`。
- 整分支评审两人（A 正确性 / 并发 / 生命周期；B 规格 / 用例 / 文档）→ 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康、脚手架）→ DEVLOG / HANDOFF → 本地提交（不推送）。
