# Q9a 设计：机械手作为运控平台 + 通用 TCP 文本协议 + 机器人请求

> 依据：桌面《机器视觉探索.md》§6.2 路线表 Q9 行（手眼标定（先眼在手外，再眼在手上）、工具坐标与法兰偏置、拾取 / 贴装引导；接机器人控制器（先通用 TCP 文本协议，品牌驱动按现场加）【D12】；仿真用例 + 实机；实机演示）、
> §1（凌云光运控平台两类：机械手与模组）、§5.1（触发来源含机器人；运动输出含机械手位姿）、§6.1（`quartz_comm` 加机器人控制器协议）；决策 D8（运动输出用 mm / 度，写出按所接协议换算）、D12、D13（运动输出适配器先后：PLC 寄存器 → 机器人控制器 → 现场总线）。
> 代码摸底：`docs/superpowers/research/2026-10-12-q9-code-survey.md`（Q9a / Q9b 共用）。
> 用户 10-11：「直接从Q2开始开发到Q16不是Q10」——中途不停不问，裁定记台账，Q16 结束一次交用户测（实机演示放到 Q16 交付时）。
> 分支 `worktree-q9a-robot-stage`，从 `worktree-q8-machine-schematic` 的 `19a1121` 开（Q3–Q8 还没合进 main）。术语以 `CONTEXT.md` 为准。

## 0. Q9 拆两段

照 Q2a–Q2e 的先例（一行路线太大就拆段，每段走完整流程：设计 → 计划 → 用例先红 → 闸门 → 整分支评审 → 修正 → 裁定记录）：

- **Q9a（本段）机械手作为运控平台 + 通用 TCP 文本协议 + 机器人请求**：平面机械手在虚拟 XYθ 口径下接进现有的标定、求解、闭环、复检、EWMA、体检、机台示意；视觉经文本协议命令机械手走位；机械手经文本协议请求视觉动作并收回结果。
- **Q9b（下一段）手眼标定、工具坐标与拾取、眼在手上**：眼在手外 2D 手眼完善与体检第 6 步反向验证、工具坐标 / 法兰偏置、拾取示教与拾取 / 贴装模板、眼在手上（放开机械手平台的随动安装）、三维手眼（HALCON 四种 setup，按现场）。

## 1. 范围

做：

1. **构型**（`src/01视觉内核/对位/数学/AlignStage.h/.cpp`，纯 C++20）
   - `StageKind::Robot = 3`（末尾追加，整数值进方案）+ `RobotParam { AxisSign sign; Vec2 vBase; double dRMin, dRMax; }`：控制器 (X, Y, Rz) = sign ⊙ 平台 (x, y, d)；
     缺省 sign (+1, −1, −1)（基座右手系、Z 向上看下来：Y 向上 = 平台 −y、Rz 逆时针 = 平台 −d）；`vBase` 是基座在控制器坐标里的位置（用基座坐标系时就是原点）；工作范围 = TCP 到基座的平面距离在 [dRMin, dRMax]。
   - 平面机械手（SCARA，或锁住 Z、Rx、Ry 的六轴）在平台坐标里就是一台 XYθ：旋转中心 = 控制器当前工具的 TCP 轴线，九点 + ±θ 标定走位照样求得出旋转中心。
     逻辑平台仍是虚拟 XYθ（ADR 0011），逻辑轴向固定 +1（同 UVW / θXY，Q4-R2：物理方向只在一层）。
   - 正逆解：逆解 = sign ⊙ 位姿，**下发目标**（余量 0）核工作范围、超出报 OutOfRange（「够得着」就是机械手的逆解）；由读数来的位姿（余量 > 0）不核（机械手自己在那里）。正解 = sign ⊙ 实轴。实轴 3 根：X、Y、Rz（Rz 是角度轴）。
   - 参数校验：sign ∈ ±1、基座有限、0 ≤ 内半径 < 外半径 ≤ 5000 mm。
2. **装配定义**（`AssemblyDef`）
   - `platform.type = "ROBOT"`：`signX / signY / signD`（物理方向）、`baseX / baseY`、`rMin / rMax`；逻辑轴向存 (+1, +1, +1)。机械手平台要有运动输出（仿真 / PLC / 机械手）。
   - 运动输出 `motion.kind = "robot"`（`AsmMotionKind::Robot = 3`）：`motion.channel` = 文本通道名，`motion.robot` = 协议（§1.4）。
   - 触发 `robotReq`（只在开着时写）：`enabled`、`channel`（文本通道，不许与运动输出同一条）、请求关键字与回复模板（§1.5）。
3. **向导、看板、检查器、机台示意**
   - 向导第 1 步：运控平台「机械手」放开，参数区：物理轴向 X / Y / Rz、基座 X / Y、内 / 外半径；运动输出加「机械手（文本协议）」（列文本通道，MOVE 模板、等 DONE / 轮询到位、恒定 Z / Rx / Ry）；
     触发加「机器人请求」（列文本通道，回复模板）。通道没有时灰掉并说原因（同 PLC）。
   - 看板运动输出行与检查器：实轴名 X / Y / Rz；看板「运动」那一行写机械手。
   - 机台示意：机械手平台在原点画 X / Y 箭头与 Rz 转向（按物理方向），工作范围圆环按机械手定义画（基座换到机台系 = sign ⊙ 基座）；Q8 的 `machine.robot` 圆环在机械手平台时不画，机台页那一栏写「机械手平台按平台参数画工作范围」并灰掉（裁定 Q9a-R7）。
4. **文本协议核心**（01，`AsmLineIo.h`、`AsmRobotProtocol.h/.cpp`、`AsmRobotDrive.h/.cpp`）
   - `IAsmLineIo`：发一行等一行（`request`，单次 ≤ 2 s、不重发、发前丢掉之前到的行）、只发（`sendLine`）、取对端主动来的行（`takeLine`）、链路通没通（`linkUp`）。01 不含 04（分层规则），实现放 10。
   - 协议 `AsmRobotMotionDef`（缺省一套通用口径，全部可改）：`move = "MOVE {x},{y},{z},{rx},{ry},{rz}"`、`ack = "OK"`、`error = "ERR"`、`done = "DONE"`、`getPos = "GETPOS"`、`pos = "POS"`、
     `posFields = "x,y,z,rx,ry,rz"`（POS 后面数的顺序，可省字段）、`waitDone`（真 = 等 DONE，假 = 轮询 GETPOS 到位）、`z / rx / ry`（恒定）、`decimals = 3`、`inPosMm = 0.01`、`inPosDeg = 0.01`、`ackTimeoutMs = 1000`、`pollMs = 50`。
     模板占位：`{x} {y} {z} {rx} {ry} {rz}`；数字按小数位定点写、负号照写。
   - `AsmRobotDrive : IAsmAxisDrive`（3 根实轴 X / Y / Rz）：下发 = 发 MOVE → 应答（≤ ackTimeoutMs）是 ack 才算接了（error 开头的说原因、别的说看不懂）→ 等 DONE 或轮询 GETPOS 到位，总时限 = 调用方给的时限（闭环、标定走位用节点参数 `moveTimeoutMs`；精度体检用 `motion.nTimeoutMs`；向导读位姿、记抓取位只读当前位姿，不下发、不用时限）——20261014 Q11a 裁定 R7 更正（原写「总时限 = motion.nTimeoutMs」，与代码不符；Q11a 评审 B-m1 再更正读位姿、记抓取位那半句）；
     等的时候 ≤ 50 ms 一片看停止旗——**停止旗只停「等」、停不了机械手**（报「运动被中止：机械手可能还在走，等它停稳再操作」）；**任何一步失败都不重发**。读当前 = GETPOS 解析。
5. **04 文本通道 + 组合根 + 假机器人**
   - `comm::TextChannel`（实现 `ICommChannel`：字读写报「文本通道不读写字」、`sendBytes` 原样发；另有 `request / sendLine / takeLine / discardLines`）：独占一条 WorkerHost 线程，传输 TCP 客户端 / 服务端（服务端只留一个活动连接，新连接踢旧，同现有传输）；
     分行按结束符（`CRLF` / `CR` / `LF`），对端主动来的行进队列（上限 256 行，满了丢最旧并记日志）；断线按退避重连（同主站）。`protocol.type = "text"`，只有主站形态。
   - 10：`TextLineIo`（`comm::TextChannel` → `assembly::IAsmLineIo`，照 `BvChannelWordIo`）；`AssemblyAssembler` 运动输出加 robot 分支（机械手驱动外面照旧包平台换算 `AsmStageMotion`）；`asmTextChannels()` 给向导。
   - 用例的假机器人 `FakeRobot`（真 TCP，照 `FakePlc`）：默认口径；MOVE 回 OK、隔一会儿回 DONE，GETPOS 回 POS；位姿驱动仿真场景（图像级端到端）；故障注入：静默、只回 OK 不回 DONE、回 ERR、乱码、断开。
6. **机器人请求**（触发来源 Robot）
   - `AsmRobotListener`（01，照 `AsmPlcPoller` 的状态机与起停顺序）：自己一条线程取对端来的行；请求 `REQ <动作> [品种] [件号]` → 中枢 `fire`（来源 Robot）→ 完成后在自己线程上回一行：
     成功 `OK {cmd} {x},{y},{rz},{dx},{dy},{dd},{loops}`（x / y / rz = 实轴目标，也就是控制器坐标；dx / dy / dd = 偏差或残差），NG / 出错 `NG {cmd} {err}`（err = 错误码数字）；模板可改。
     忙时新来的请求当场回 NG（错误码「忙」）；拆工位先 `quiesce`（新请求回中止）再停。
   - 阶段板「机器人」按钮：有机械手运动输出或机器人请求时可点，悬停说链路状态与最近一次请求；点一下在提示行写这两样（不阻塞界面线程：只读通道状态与监听器记下的最近一次）。

不做（记明白）：

- 手眼标定、工具坐标 / 法兰偏置、拾取 / 贴装模板、眼在手上、三维手眼——Q9b。
- 品牌专用驱动（ABB / KUKA / Fanuc / Epson / Yaskawa / UR）——D12「按现场加」；本段的模板化通用协议先覆盖「坐标串收发」。
- 运动输出与机器人请求共用一条文本通道（按关键字分路）——Q9a-R5。
- 机械手的 Z 轴运动与三维位姿：Z / Rx / Ry 只写恒定值（平面作业）。
- 急停与安全回路：归控制器或 PLC（视觉侧只核工作范围、单次超限、逆解）。

## 2. 裁定（开工前定的；执行中新增的记台账）

- **Q9a-R1 机械手 = 运控平台新构型**（不是新的逻辑平台）— 平面机械手在平台坐标里就是 XYθ，标定、求解、补偿、闭环、复检、EWMA、体检全部复用；只在运动输出那一层做「平台 ↔ 控制器」的轴向换算 — 代价：非平面作业（倾斜、Z 变化）要等 Q9b / 以后的三维手眼。
- **Q9a-R2 工作范围核在逆解里**（下发目标才核，读数来的位姿不核）— 「够得着」就是机械手的逆解，与 UVW 的允许转角同一个出口（同一句点名的报错、同一处拦截：闭环、标定走位、体检走位、PLC 回复实轴都经它）— 代价：配置的范围比真机小时会拒合法目标（报错点名距离与范围）。
- **Q9a-R3 协议模板化、缺省一套通用口径** — D12「先接通用的 TCP 文本协议（坐标串收发）」；现场机器人程序照模板写一个 socket 循环就能接 — 代价：品牌原生协议（如 KUKA RSI、UR Dashboard）要另写驱动。
- **Q9a-R4 运动拆成「下发 → 应答 → 等 DONE 或轮询到位」，不重发** — 主站请求时限钳在 2 s 内、超时只断链不重发（04 的硬约束）；运动可能远超 2 s，所以应答单独限时、到位单独等 — 代价：机器人程序必须先回应答再走（模板写明）。
- **Q9a-R5 运动输出与机器人请求不共用一条文本通道**（校验拒）— 一问一答与对端主动来的行混在一条流上要按关键字分路，迟到的 DONE 可能被当成请求的应答 — 代价：机器人程序要开两个 socket（多数控制器支持）。
- **Q9a-R6 安全只做视觉侧能做的**：工作范围（逆解）、单次超限（`limits`，已有）、不自动重发；急停、安全回路、碰撞检测归控制器 / PLC — 代价：无（职责本来如此，界面说清）。
- **Q9a-R7 Q8 的 `machine.robot` 不迁**：机械手平台按平台参数画工作范围，机台页那一栏灰掉并说明；非机械手平台照旧当显示用（附近另有一台机械手做上下料时有用）— 改 Q8-R4「Q9 接管、迁一次」：两样东西语义不同（一个是平台，一个是旁边的设备）— 代价：方案里可能同时有两套半径（各管各的）。
- **Q9a-R8 文本通道实现 `ICommChannel`**（字读写报错、`sendBytes` 原样发）— 通道池按名寻址、起停、试跑校验一套走；「发送结果」算子顺带能往文本通道发 — 代价：字读写接口在文本通道上是死的（报错点名）。

## 3. 接口

```cpp
// AlignStage.h
enum class StageKind : int { Xyd = 0, Uvw = 1, Dxy = 2, Robot = 3 };
struct RobotParam {
    AxisSign sign;          // 控制器 (X, Y, Rz) = sign ⊙ 平台 (x, y, d)；缺省 (+1, −1, −1)
    Vec2     vBase;         // 基座在控制器坐标里的位置（mm）
    double   dRMin = 0.0;   // 工作范围内半径（mm）
    double   dRMax = 600.0; // 工作范围外半径（mm）
};
struct StageParam { StageKind eKind; UvwParam uvw; AxisSign dxySign; RobotParam robot; };
// StageParamIssue 末尾加 RobotRange = 10、RobotBase = 11

// AsmLineIo.h（01）
class IAsmLineIo {
public:
    virtual ~IAsmLineIo() = default;
    virtual bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, QString* pErr) = 0;
    virtual bool sendLine(const QByteArray& line, QString* pErr) = 0;
    virtual bool takeLine(QByteArray* pLine, int nWaitMs) = 0;
    virtual bool linkUp() const = 0;
};

// AsmRobotProtocol.h（01）
struct AsmRobotMotionDef { QString strMove, strAck, strError, strDone, strGetPos, strPos, strPosFields;
                           bool bWaitDone = true; double dZ = 0, dRx = 180, dRy = 0; int nDecimals = 3;
                           double dInPosMm = 0.01, dInPosDeg = 0.01; int nAckTimeoutMs = 1000, nPollMs = 50; };
struct AsmRobotReqDef    { bool bEnabled = false; QString strChannel, strRequest = "REQ", strOk, strNg; };
QByteArray asmRobotFormatMove(const AsmRobotMotionDef&, const align::AxisVec& axes);   // 实轴 X / Y / Rz + 恒定 Z / Rx / Ry
enum class AsmRobotLine { Ack, Error, Done, Pos, Request, Other };
AsmRobotLine asmRobotClassify(const AsmRobotMotionDef&, const QByteArray& line, QString* pRest);
bool asmRobotParsePos(const AsmRobotMotionDef&, const QByteArray& line, align::AxisVec* pAxes, QString* pErr);
bool asmRobotParseRequest(const AsmRobotReqDef&, const QByteArray& line, AsmRequest* pOut, QString* pErr);
QByteArray asmRobotFormatReply(const AsmRobotReqDef&, const AsmCompletion&);

// AsmRobotDrive.h（01）
class AsmRobotDrive : public IAsmAxisDrive { public: AsmRobotDrive(IAsmLineIo* pIo, AsmRobotMotionDef def); /* axisCount 3 */ };

// AsmRobotListener.h（01）
class AsmRobotListener { public: AsmRobotListener(AsmTriggerHub*, IAsmLineIo*, AsmRobotReqDef);
                         bool start(QString*); void quiesce(); void stop(); void pollOnce(); QString lastRequestText() const; };

// TextChannel.h（04）
class TextChannel final : public ICommChannel {
public:
    TextChannel(QString strName, std::unique_ptr<ITransport>, TextChannelOptions);
    bool start(QString*); void stop();
    bool request(const QByteArray& line, QByteArray* pReply, int nTimeoutMs, QString* pErr, CommErrorKind* = nullptr);
    bool sendLine(const QByteArray& line, QString* pErr);
    bool takeLine(QByteArray* pLine, int nWaitMs);
    void discardLines();
};
```

## 4. 用例（先红）

- **对位库 `TestAlignStageRobot.cpp`**：正逆解互逆、缺省轴向与改轴向、工作范围（内 / 外边界含等号、读数余量不核）、轴名 / 角度轴 / 沿 X、参数校验点名。
- **装配定义**：ROBOT 平台与 robot 运动、机器人请求的 JSON 往返；缺省不写；类型不对点名；机械手平台逻辑轴向必须 +1、要有运动输出；机器人请求与运动输出同一条通道拒；老文件不变。
- **仿真全链**（`AsmStepRig(…, StageParam{Robot})`）：标定走位（逐点逆解核工作范围）→ 全流程收敛 → 复检 → EWMA 学到偏置；工作范围外的目标闭环拒、点名距离。
- **协议与驱动（内存）**：格式化 / 分类 / 解析（字段顺序、缺字段、乱码、多余空格）；等 DONE、轮询到位两条路；应答超时、ERR、乱码、只回 OK 不回 DONE（总时限）、停止旗（只停等、报「可能还在走」）、**不重发**（数请求次数）、上一次迟到的 DONE 不算这一次（发前丢掉）。
- **文本通道（04）**：真 TCP 回环：请求 / 应答、对端主动来的行进队列、队列满丢最旧、超时不重发、断线重连、服务端新连接踢旧、按结束符分行（半行拼接）。
- **组合根端到端**：`FakeRobot` 真 TCP，装配器按 robot 运动输出装起来：标定走位 + 计算 + 全流程收敛；故障注入各条报对原因。
- **机器人请求**：监听器状态机（请求 → fire → 回复；忙时回 NG；动作出错回错误码；quiesce 后回中止；停止干净）；端到端 FakeRobot 发 REQ 收回复。
- **界面**：向导选「机械手」（参数区、运动输出 / 触发的文本通道）、建出来的工位跑通；阶段板「机器人」按钮状态；机台示意画机械手轴与工作范围、机台页那一栏灰掉。

## 5. 任务切分

1. **T1 构型与仿真全链**：AlignStage（Robot、RobotParam、校验、正逆解、轴信息）；AssemblyDef（ROBOT 平台）；AsmCreate / 向导模型与页面（平台「机械手」与参数区）；机台示意、看板、检查器的 switch；`AsmStepRig` 机械手全链。
2. **T2 文本协议核心（内存）**：`IAsmLineIo`、`AsmRobotProtocol`、`AsmRobotDrive`；AssemblyDef 运动输出 robot；用例夹具 `AsmMemoryLineIo`。
3. **T3 文本通道 + 组合根 + 假机器人**：`TextChannel`、CommConfig / CommPool / 试跑校验；`TextLineIo`；装配器 robot 分支；`asmTextChannels`；`FakeRobot`；端到端。
4. **T4 机器人请求**：AssemblyDef `robotReq`；`AsmRobotListener`；装配器起停顺序；向导触发「机器人请求」；阶段板「机器人」按钮。
5. **T5 收尾**：译文、ADR 0016（机械手作为构型、文本通道分层与不重发）、术语（机械手、TCP、文本通道、机器人请求）、裁定记录、闸门。
