# Q13d 计划：单次运行与结果记录

设计：`docs/superpowers/specs/2026-10-15-quartz-q13d-single-job-results-design.md`（R1–R13）。工作树沿用 `.claude/worktrees/q13-runtime`（Q13c 收尾提交之后接着做）。
每段独立可验；用例名英文、以 `Q13d` 开头（变异按 `-tc=Q13d*` 选）；界面场景走 AsmUiRig 子进程；先红（变异）在收尾时做。

## T1 工位运行器：会话覆盖（R13，`src/01视觉内核/StationRunner.{h,cpp}`）

- `setSessionOverrides(QVector<RunOverride>, QString* pErr) → bool`：调用线程同步核（节点在、键声明过、镜像 ⊕ 覆盖过得了规格，同 `requestRun` 闸门二），过了锁内存、置「待应用」；
  空 = 清。工位线程每轮开头（`applyPendingParams` 之后）看到「待应用」：旧会话与新会话涉及的节点各按「镜像 ⊕ 新会话」应用一次。
- 底数统一：热更新应用的值集、`applyOverrides` / `restoreOverrides`、`start` 的回放之后，都以「镜像 ⊕ 会话」为底（helper `effectiveParams(node)`）。镜像保持纯配方值。
- 没在跑时设：存下，`start` 回放后应用。
- 用例（TestStationRunner）：设一次只应用一次（计数算子）、清掉恢复镜像值、热更新同节点别的键不冲掉覆盖、请求临时参数叠在会话之上且跑完回到会话值、停了再起覆盖还在、核不过拒且不留半套。

## T2 结果汇集器（R1、R6、R7，`src/01视觉内核/运行时/LineResults.{h,cpp}`，新）

- 类型：`LineResultState`、`LineResultRecord`、`LineIterParam`（放 `LineTypes.h`，记录放 `LineResults.h`）。
- `LineResultHub`：`setLayout`、`beginSingle` / `beginContinuous` / `endJob`、`onRecord`（工位线程）、`abortSingle(eState)`、`lastResultId()`、
  收件人：`addInbox(std::shared_ptr<LineResultInbox>)`（共享所有权，弱引用持有：收件人没了就跳过）、`setSingleDone(fn)`。
- 归并：单次 = 参与工位各一条（超时记录 → 该工位失败；中止的一轮 → 已中止）、齐了出一条（判定 AND、状态取最差：失败 > 已中止 > 已完成）；连续 = 参与工位每条一结果；
  不参与的工位不出结果；值按清单排（节点 + 引用 + 工位认项），清单里不属于这条记录的项标志 0。
- `resultLayoutOf(const Solution&, const ToolRegistry&, QStringList* pDropped)`：全方案本机工位的开放结果，去掉核对有问题的（原因进 pDropped）。
- 用例（TestLineResults，新）：设计 §5 第一条全部。

## T3 运行时：单次运行与作业号（R1–R5、R10 运行时侧，`LineRuntime.{h,cpp}`、`LineTypes.{h,cpp}`）

- `LineSteps` 加 `fnSingleParticipants`、`fnSingleStart`、`fnSingleStop`、`fnSetIterParams`；`setResultHub(LineResultHub*)`、`setSingleJobTimeoutMs`。
- `stateAllows`：4 只在就绪；10 → 0x2405（「结果出队由产线控制块处理」）。`doSingleJob`；单次完成 / 停止等完 / 中止 / 超时 / 复位停机退出先中止。
- 状态推导：`m_bSingle` 期间 = 单次运行；`settleAssembled` / `onSwitching` / `reassemble` 遇单次的口径（R5）；`busy()` 不含单次。
- 作业号：进运行中 / 单次运行时分配（`setState` 的转换处统一开 / 结束汇集器作业）；`runningJobId()`。
- 迭代参数：PLC 来的 4 / 5 带 `vecIter`（`bIterRead`）→ `fnSetIterParams`；不过 → 命令结果带警告 0x4210、`warningRaised`；保存这一段运行的迭代参数，重装 / 换型自动恢复运行前重设；
  停止 / 中止 / 停机 / 复位 / 界面启动清掉。
- 新错误码（0x2408 / 0x2409 / 0x4210 / 0x4409）；警告沿用「bOk 真 + nError 是警告码」；状态名 / 命令名不变。
- 用例（TestLineRuntime）：设计 §5 第二条；矩阵（4 / 10 的期望改）、`bringTo` 支持单次运行。

## T4 产线步骤（R2、R10 组合根侧，`src/10应用/LineSteps.{h,cpp}`）

- `lineSingleParticipants(deps)`：本机工位去掉装配工位（`isAssemblyStation`）、拍照位置工位（`pAsm->positionStations()`）、记录工位（`kRecordOwnerKey`）、对位位置工位（`pAlign->usesStation`）。
- `lineSingleStart(deps, lst, pErr)`：空容器拒 → `assembler.startAll` → 按触发方式戳（软触发 / 硬触发同步：每台相机挑一个工位 `fireTrigger`；文件来源同）；失败 `stopAll` 回滚。
  `lineSingleStop(deps)` = `assembler.stopAll`（拆工位钩子照常）。
- `lineSetIterParams(deps, vec, pWarn)`：按开放参数（`collectExposes` 参数、本机工位）把（类型, 位号）对上 → 换成参数值（类型对应、范围不钳）→ 按工位分组 → 先全部核再全部设；空 = 全部清。
- `LineStepDeps` 加 `pResultHub`；`lineAssemble` 把汇集器接进记录扇出、装完设清单（`resultLayoutOf`）、有被去掉的项经 `fnWarn` 报警；
  `SolutionAssembler` 开放标记热换之后调一个额外钩子（组合根重算清单）。`makeLineSteps` 接上新四步。
- 用例（TestLineSteps / 组合根用例）：参与工位口径、一台相机只戳一次、只起装配器（装配工位轮询不起）、迭代参数整组核三种拒、清单去掉有问题的项。

## T5 控制块 v2（R8、R9，`LineControlBlock.{h,cpp}`）

- `LineControlLayout`（纯函数）：按各类型预留个数算结果区 / 迭代区各段偏移、跨度；`kBlockVersion = 2`。
- 状态块 20 字（B+10..29：作业号、最近结果号、丢弃数、队列条数）；`requestWords()` = 20。
- 收件箱 `LineResultInbox`（共享、锁）：出队模式有界 FIFO + 丢弃数，自由运行只留最新一条；`lastResultId`。
- 结果区编码（`encodeResult`，纯函数）：记录头 + 各类型使用位 + 值（BOOL 位、INT、DINT / REAL 低字在前、STRING UTF-8 低字节在前补 0）；按单帧上限分笔、记录头最后写。
- 4 / 5：执行前读迭代参数区（分笔读）、解码（`decodeIterParams`）进 `LineArgs`；读失败 → 本拍作废重来（同读失败口径）。
- 10：空闲拍就地处理——出队模式取队头写结果区；队空进「等结果」相（按拍查、到 `dequeueTimeoutMs` 回 0x4409）；自由运行回 0x2409。
- 自由运行：拍里看到收件箱有新结果就写结果区。
- 用例（TestLineControlBlock）：设计 §5 第三条。

## T6 控制服务与组合根（`LineControlService.{h,cpp}`、`main.cpp`）

- 配置键 `singleJobTimeoutMs`、`results{mode, capacity, dequeueTimeoutMs, 各类型}`、`iterParams{各类型}`：白名单、范围、警告；跨度按布局算（从站镜像、Modbus 上限）。
- 收件箱挂到汇集器；`pushStatus` 带作业号；预留个数不够的开放项（位号 ≥ 预留）报警台账点名（装配完、开放改动后）。
- main：建汇集器（比装配器、运行时、控制服务都活得久）、`LineStepDeps.pResultHub`、运行时 `setResultHub`、单次超时取配置。
- 用例（TestLineControlService / FakePlc 端到端）：设计 §5 端到端两条；配置键各条。

## T7 界面（R11）

- 运行态 chip 菜单「运行一次」（就绪 + `uiMayControl` 才可点；忙 / 受控没接管灰并说原因）→ `submit(StartSingleJob, Ui)`。
- `onLineRunningChanged`：单次运行回就绪不把判定块换成「已停止」。
- 用例（界面场景）：菜单项可用性、点了单次 → 一条记录上屏 → 回就绪后判定块还在、窗口实宽不变。

## T8 收尾

- 参考文档 `docs/reference/line-control-block.md` 升到地址表版本 2（布局、结果模式、迭代参数、与 MERLIC 的差异）；ADR 0030；CONTEXT（作业、结果号、结果区、迭代参数、会话覆盖）；裁定文档。
- i18n 补译文；整分支评审（两人：正确性 / 规格与用例）→ 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康、脚手架）→ DEVLOG / HANDOFF → 本地提交（不推送）。

## 实际差异

- T4：触发起初写成逐工位 `softTrigger`；评审 B-I1 改成先上膛（新增 `StationRunner::armTrigger`）、按触发源只戳一次；REAL 转换抽成 `iterRealValue`（评审 A-M4）。
- T5：区读写失败不再动主通道通断；新增错误码 0x2801（评审 A-I3）。
- T6：控制服务新增 `setExposesFn`（核迭代参数区预留，评审 B-I2）。
- T7：界面「停机」在停止等单次时可点（`busyBlocks`）；判定块按 `LineRuntime::lastSingleOutcome` 决定留不留（评审 A-M8）。
- T8：评审修正与补用例（逐条见取舍 §3）；中途会话中断一次（15:59–20:5x），接手后补记台账。
