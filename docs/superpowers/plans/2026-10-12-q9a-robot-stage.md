# Q9a 计划：机械手作为运控平台 + 通用 TCP 文本协议 + 机器人请求

> 设计 `docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md`；摸底 `docs/superpowers/research/2026-10-12-q9-code-survey.md`。
> 每个任务：先写红用例（ASCII 前缀 Q9a-Tn，便于过滤；选择器用 -sf 文件名）→ 实现到绿 → 变异（每处应红、红在该红的用例上）→ 台账一行 → 本地提交。
> 闸门：全目标 0 警告（/w44062 会点出漏补的 StageKind / AsmMotionKind 分支）；相关用例全绿；收尾前全量两遍、i18n 0/0/0、节点健康。

## T1 构型与仿真全链
- `AlignStage.h/.cpp`：`StageKind::Robot = 3`、`RobotParam`、`StageParam::robot`；`stageAxisCount / Name / IsAngle / AlongX`；`validateStageParam`（sign、基座、内外半径；新问题种类 RobotRange / RobotBase）；
  `stageInverse`（sign ⊙ 位姿；余量 0 时核工作范围 → OutOfRange）、`stageForward`（sign ⊙ 实轴）；`stageIncrement` 走通用实现。
- `AssemblyDef.cpp`：`platform.type = "ROBOT"` 读写（signX / signY / signD、baseX / baseY、rMin / rMax）、逻辑轴向 +1、要有运动输出、`stageIssueText` 点名；`asmStageInverseError` 加机械手那一句（距离与范围）。
- `AsmCreate.cpp`：平台「机械手」放开、`platformText`；向导模型 `setPlatform("robot")`、参数区（物理轴向、基座、内外半径）；向导页面参数区。
- 机台示意（`AsmMachine.cpp`：机械手轴与转向、工作范围圆环按平台参数、`machine.robot` 不画）；机台页那一栏灰掉；图例文字；看板 / 检查器实轴名。
- 用例：`TestAlignStageRobot.cpp`（正逆互逆、范围边界、读数余量、校验点名、轴信息）；`TestAsmDef` ROBOT 往返 / 点名 / 校验；`AsmStepRig` 机械手全链（标定 → 全流程收敛 → 复检 → EWMA）；
  范围外目标被拒；机台示意机械手；向导模型选机械手；向导界面场景（选机械手建工位、跑通）。

## T2 文本协议核心（内存）
- `AsmLineIo.h`（`IAsmLineIo`）；`AsmRobotProtocol.h/.cpp`（`AsmRobotMotionDef` / `AsmRobotReqDef`、格式化 / 分类 / 解析）；`AsmRobotDrive.h/.cpp`。
- `AssemblyDef`：`AsmMotionKind::Robot`、`motion.robot` 读写与校验（模板非空、占位认得、小数位 0–6、时限范围、到位门限正数）。
- `AsmTestSupport.h`：`AsmMemoryLineIo`（脚本应答、记下发出的行、可注入迟到行 / 断链）。
- 用例：`TestAsmRobotProtocol.cpp`（格式化、分类、POS 字段顺序与缺字段、乱码、请求解析）；`TestAsmRobotDrive.cpp`（等 DONE / 轮询、应答超时、ERR、乱码、只回 OK、停止旗、不重发计数、迟到 DONE 丢弃、读当前）；`TestAsmDef` robot 运动输出往返与校验。

## T3 文本通道 + 组合根 + 假机器人
- 04：`TextChannel.h/.cpp`（WorkerHost 线程、TCP 客户端 / 服务端、分行、队列、请求 / 应答、重连退避）；`CommConfig`（`protocol.type = "text"`、`terminator`、只许主站形态）；`CommPool`（建 / 起 / 停、`textChannel(name)`）；试跑校验件认文本通道。
- 10：`TextLineIo.h/.cpp`；`AssemblyAssembler` robot 分支（包 `AsmStageMotion`）；`asmTextChannels()`；main.cpp 向导钩子给文本通道。
- 用例夹具：`FakeRobot.h/.cpp`（真 TCP、默认口径、位姿回调、故障注入）。
- 用例：`TestTextChannel.cpp`（回环：请求 / 应答、主动来的行、队列满、超时不重发、断线重连、服务端踢旧、半行拼接）；`TestAsmRobotAssembler`（装配器 + FakeRobot：标定走位、计算、全流程收敛；故障注入）。

## T4 机器人请求
- `AssemblyDef`：`robotReq` 段（只在开着时写；通道不许与运动输出同一条）。
- `AsmRobotListener.h/.cpp`（照 `AsmPlcPoller`：start / quiesce / stop / pollOnce、监听中枢完成只记下、回复在自己线程上写）。
- 装配器：起停顺序同 PLC 轮询器；`lastRequestText` 交阶段板；阶段板「机器人」按钮（状态与悬停）；向导触发「机器人请求」。
- 用例：`TestAsmRobotListener.cpp`（请求 → fire → 回复；忙；出错；品种 / 件号；quiesce；停止）；端到端 FakeRobot 发 REQ；界面场景按钮状态。

## T5 收尾
- 译文（`scripts/i18n.py update / todo / fill`）、ADR 0016、`CONTEXT.md` 术语、取舍记录 `docs/superpowers/specs/2026-10-12-quartz-q9a-rulings.md`、DEVLOG / HANDOFF、闸门（干净重建、全量两遍、i18n、节点健康）、整分支评审两路与修正。
