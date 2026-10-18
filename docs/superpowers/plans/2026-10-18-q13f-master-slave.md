# Q13f 计划：主从统一启停

设计：`docs/superpowers/specs/2026-10-18-quartz-q13f-master-slave-design.md`（R1–R11）。工作树 `.claude/worktrees/q13f-master-slave`（从 Q13e 收尾 `97c7c36` 开）。
每段独立可验；用例名英文、含 `Q13f`（变异按 `-tc=*Q13f*` 选——源码规则那几条叫「source rule Q13f: …」，`Q13f*` 选不中，评审 B-I4）；真回环 TCP 的用例沿用 `TestLinkAssembler` 的写法（`freePort` / `waitFor`）；先红（变异）在收尾时做。

## T1 消息与链路（05主从：`LinkMessage`、`SlaveAgent`、`LinkWorker`）

- `HeartbeatMsg` 加 `line` 段（`bHasLine` / `nLineCode` / `nLineBits` / `strLineError`），缺段 = 不知道，类型不对拒。
- `SlaveAgent::setLineStatus`（锁护快照，心跳带上）；工位门 `setStationsOpen`（触发、改参取门锁；关门等在途派完；推送、件号基准、Control、对时、取图不过门）。
- `LinkWorker::waitOutboxEmpty(nMaxMs)`。
- 用例：TestLinkMessage（往返、缺段、类型）、TestSlaveAgent（门关拒、门开照派、推送照收、关门等在途、心跳带快照）、TestLinkWorker（送完即回、没起即回、超时）。

## T2 运行时（`LineRuntime`、`LineSteps` 的钩子成员）

- `remoteBitOf(Link) = 0x04`、`remoteSourcesText` 认「主机」、`accessAllows` 把 `Link` 的 `submit` 当受控来源（接管时拒）；推送重装照旧不拦。
- `LineSteps::fnLeaveRunning`：`doStop`（含优雅停止）/ `doHalt` / `doReset` / `doUnprepare` 在停线之前、此刻在连续运行时调；重装、换型不调。
- 用例：TestLineRuntime（受控文字与拒绝、撤完结束接管、钩子在哪几条命令里调、单次运行与重装不调）；改 TestLineRuntime 里钉着「Link 不是受控来源」的那条。

## T3 从机侧接线（`LinkAssembler`、`LineSteps`、`main.cpp`）

- `LinkAssembler::startEndpoint` / `stopLine` / `setLineStatus` / `setControl`；`lineAssemble` 末尾起从机链路、`lineStop` 用 `stopLine`、`lineStart` 开门。
- main：从机角色开机前 `setRemoteControlled(Link, true)`；`setControl` 投递到界面线程交 `submit`（Start / Stop，SwitchProduct 回拒）；`stateChanged` 写心跳快照。
- 用例：TestLineSteps（从机装配后链路在、停止后仍在且门关、起线门开、停机后没了）、TestLinkAssembler（停着的从机连得上、推得下流程、触发被拒「没有在跑」）、TestSourceRules。

## T4 主机侧（`LinkAssembler`、`RemoteExecutor`、`main.cpp`）

- `sendControlToSlaves`（入队 + 等清空；执行中改成等应答序号追上，见「实际差异」）；`fnLeaveRunning` 接它；退出时停链路前发一次 Stop。
- `tick` 对账：在线、心跳有就绪位、距上次 Start ≥ 2 s → 发 Start；上线那一拍把状态清成不知道；每条链路的从机产线状态与上次发 Start 的时刻（锁护，按链路名跨重装）。
- `RemoteExecutor::isReady` 认从机报的产线状态（没在跑 → 不就绪；不知道 → 照旧）。tick 定时器无条件建。（执行中改成 `trigger` 上的触发闸，`isReady` 不变，见「实际差异」）
- 用例：TestLinkAssembler（主机起 → 从机收 Start；接管 / 出错不发；2 s 限频；上线不拿旧状态；主机停 → Stop 送到；远程就绪认状态）、TestSourceRules。

## T5 显示与报警（`LinkBridge`、`LinkStatusStrip`、`main.cpp`）

- `LinkBridge::postSlaveLine` → `slaveLineChanged`；状态条在链路状态后带从机产线状态、出错 tooltip 带原因；从机出错 / 停机进主机报警台账（每次进入一次）。
- 用例：TestLinkBridge / TestLinkStatusText（文字、tooltip、投递到主线程）。

## T6 文档

- ADR 0032；`src/05主从/README.md`（链路生命周期、Control、心跳 line 段、工位门）；CONTEXT（主从统一启停、从机产线状态、工位门）；README；i18n。

## T7 收尾

- 新增生产代码逐行注释（子代理补，脚本核代码一字没动）→ 整分支评审（两人：正确性 / 规格与用例）→ 修正 → 变异 → 闸门（干净重建、全量两遍、i18n、节点健康、脚手架）→
  DEVLOG / HANDOFF → 本地提交（不推送）。

## 实际差异（执行中与评审后）

- T1：`LinkSession::lastSentSeq`、`LinkWorker::lastQueuedSeq` 是 T4 补的（Stop 要等应答，见 T4）。评审后（A-I1 / B-I1）：待发队列「先看不摘」——一条发完、序号记好才摘，
  等队列空的人看到空时序号已经记好；`start()` 清序号与上一回残留的待发；加只给用例的 `setAfterSendHookForTest`；`SlaveAgent::resetPartTracking`（R12）；
  心跳 line 段核整数、`bits` 不超 16 位（B-M8）。
- T2：`doUnprepare` 里的钩子删了（卸载只在停着时收，走不到；A-M9 / B-M2）；优雅停止要等动作时先让装配工位不接新命令、再调钩子（A-M7）；
  `remoteSourcesText` 界面用翻译、审计与日志用原文（A-M5）。
- T3：起线失败的回滚对从机只关门（原来整个停）；判「本机是不是从机」挪到开机之前。评审后：`start(pErr, bOpenStations)` + `openStations()`，
  `lineStart` 全部起来之后才开门、回滚先关门再停工位（B-I2 / A-M1）；`start()` 自己失败时对从机也只关门（A-M9）；受主机控制按装上的方案的角色在每次状态变化时对一次
  （A-M6 / B-M4）；控制动作映射抽成 `slaveControlCommand`（B-I5）。
- T4：远程工位的就绪（`isReady`）没动，改成 `RemoteExecutor::setTriggerGate` 只拦触发（拦在触发上件号源才计得到失败）；`sendControlToSlaves` 等应答序号追上
  （只等队列空的话 Stop 会被停链路的 RST 冲掉——用例当场照出）。评审后：对账开关（发过 Stop 就关，A-C1 / B-C2）；件号基准改在从机开始出帧那一拍立、
  从机起线 / 停线件号作废、报停着的不比件号（新 R12：A-C2 / B-C1 与自查）；停链路推离线（A-I2 / B-I3）；返回应答了的台数、第二轮只等第一轮发给了的（A-M8）、
  已知停着的不发 Stop（B-M9）；触发闸只认连续运行、心跳状态码不含接管（A-M3 / B-M1）；无头两处退出发 Stop（A-M4 / B-M3）。
- T5：从机停机的报警是死分支（停机时链路随之拆掉，主机只看到离线），删了；状态条只按出错变红（A-M2 / B-I3）；报警去重抽成 `SlaveLineAlarms`（B-I5）。
- 用例：评审后补的见设计 §5；TestLinkWorker 卡链路线程改成「已经卡住」旗、旗声明在链路之前；关门等在途的用例等待有上限、不再按耗时判（B-I6）。
