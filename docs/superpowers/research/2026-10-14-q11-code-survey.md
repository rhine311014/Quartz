# Q11「运动输出适配器」只读代码摸底（2026-10-14，基于 q10c 工作树 bbce870 + 未提交的采集序列改动）

> 子代理产出（只读，没改文件；没标【推断】的是读代码 / 文档 / grep 核过的；行号以 q10c 工作树为准，Q10c 收尾提交后部分行号会挪，按文件名 + 符号名找）。主会话存盘。

## A. 现有运动抽象

**两层接口：`src/01视觉内核/装配/AsmMotion.h`**
- `IAsmMotion`（:15-22）是引擎看到的那一层，轴位是虚拟 XYD 位姿。
  - `moveAbsolute(Axis3, nTimeoutMs, const atomic_bool* pStop, bool* pbTimeout, QString* pErr)`：阻塞到到位。
  - `currentAxis(Axis3*, QString*)`：读当前轴位。
- `IAsmAxisDrive`（:25-34）是实轴驱动层，1–4 根实轴：`axisCount()`、`moveAxes(AxisVec, …)`、`readAxes(AxisVec*)`。
- 接口里没有 halt/abort 命令，也没有构型或能力查询。停止只靠 `pStop` 旗。

**各实现**
- **`AsmStageMotion`（ADR 0011 的平台换算层）**：AsmStageMotion.h:15，.cpp:48-83。下发前逆解，读轴后正解；失败时不动平台并点名原因。构造时不核驱动轴数与构型是否一致。
- **`AsmSimStage`**：.h:14，.cpp:79-147。同时实现两层接口。QMutex 保护；每 5 ms 一片检查停止旗；停了就不动。耗时大于超时：睡满超时后报超时。到位后在锁外调回调，重画虚拟场景。
- **`AsmPlcMotion`**：.h:13，.cpp:45-164。同时实现两层接口，走 `align::IBvWordIo`。
  - 握手：第 0 相等到位字回 0 → 写目标 B+40..45（第 4 根轴写 B+52..53）→ B+46 置 1 → 等 B+47=1 → B+46 置 0 → 等 B+47=0。整个握手共用一个截止时刻。
  - 停止或失败时会把请求字撤回 0；读当前轴一次读完 B+4..9（四轴到 B+49）。
  - 轮询周期由组合根写死为 10 ms（AssemblyAssembler.cpp:344）。编码只有 ×1000 的 int32，低字在前（AsmPlcCodec.h）。
  - 截止时刻用的是墙钟 `QDateTime::currentMSecsSinceEpoch`（.cpp:36/69/124）；机械手驱动已在 Q9a B-A1 改成单调时钟，这里没改。
- **`AsmRobotDrive`**：.h:20。只实现 `IAsmAxisDrive`（X/Y/Rz 三根）。MOVE → 等应答（≤ackTimeout，钳到 2 s）→ 等 DONE 后再读一次位姿核对，或轮询 GETPOS 到位。运动命令永不重发；GETPOS 可以重问；单调时钟；停止旗只停「等」，停不了机械手（.cpp:41-44）。

**错误口径**
- 接口只返回 bool + `pbTimeout` + 已翻译的原因文字。
- 工步映射：停止 → `Aborted(12)`，超时 → `MotionTimeout(9)`，其余 → `Config(13)`（AsmToolsSteps.cpp:305-310，AsmToolsCalib.cpp:305-306）。读轴失败 → `CaptureFailed(4)`（AsmStepCore.cpp:79-83、AsmToolsCalib.cpp:150、AsmTriggerHub.cpp:172）。
- PLC 运动里通信层超时不会置 `pbTimeout`，最终报成配置错。非超时失败报配置错是 ADR 0016 定的口径。任何一层都没有重发（`IBvWordIo` 约定「绝不重发」，机械手同样）。

**调用方**：闭环 AsmToolsSteps.cpp:215-316；标定走位 AsmToolsCalib.cpp:130-320；拍照读轴 AsmStepCore.cpp:79；记抓取位 AsmTriggerHub.cpp:148-180；拾取示教 AsmToolsPick.cpp:161；精度体检 PrecisionWiring.cpp:586-662；向导「读当前」main.cpp:1983-2009。主干节点「运动输出」（`AsmMotionOutTool`）只算目标，不碰适配器。

**线程**：调用线程四类——装配工位运行器线程、精度体检作业线程（PrecisionCheckJob.h:213）、界面线程（向导读位姿、记抓取位）、机器人请求监听线程。互斥靠 `AsmTriggerHub::borrow`。`AsmRuntime::setMotion/motion` 在锁内存取，但 `motion()` 交出裸指针（AsmRuntime.cpp:136-144）。

**超时来源不统一**：闭环与标定走位用节点参数 `moveTimeoutMs`（缺省 10000，范围 100–120000；AsmToolsSteps.cpp:186/220，AsmToolsCalib.cpp:96/148）；`motion.timeoutMs` 只用在精度体检（PrecisionWiring.cpp:654）和机械手「≥ 应答时限 + 500」的校验（AssemblyDef.cpp:997）。Q9a 设计 §1.4 写的是「总时限 = motion.nTimeoutMs」，与代码不符。

## B. 选择与接线

**方案 JSON**：装配工位定义里的 `motion` 段（AssemblyDef.cpp:404-449 读，660-698 写）。键：`kind`（none/sim/plc/robot）、`channel`、`base`（100）、`timeoutMs`（10000）；`sim{gain, delayMs, start{x,y,d}, scene}`；`robot{move, ack, error, done, getPos, pos, posFields, waitDone, z, rx, ry, decimals, inPosMm, inPosDeg, ackTimeoutMs, pollMs}`（只在 kind 为 robot 时写）。平台构型在 `platform.type`：XYD / UVW / DXY / ROBOT（:495-516）。种类枚举 `AsmMotionKind`（AsmTypes.h:57-63），整数值只许末尾追加。

**校验（`AssemblyDef::validate`）**：非 XYθ 平台必须有运动输出（:956）；plc 要有通道（:974）；robot 要有通道、平台必须是机械手、协议本身要合法（:978-985）；基址 ≤ 65535 −（48 或 54）+ 1（:986-994）；`timeoutMs` > 0（:995）；仿真走到率在 (0, 1.5]，耗时 ≥ 0（:1002-1005）；机器人请求不能与机械手运动输出用同一条文本通道（:1026）。机械手平台配 PLC 或仿真运动没有规则禁止。

**组合根 `AssemblyAssembler::build` ④（AssemblyAssembler.cpp:279-349）**：先算 `bPhys = stage != Xyd`。Sim：起始位姿按读数余量逆解成实轴，建 `AsmSimStage`，物理平台包一层 `AsmStageMotion`，XYθ 直接用。Robot：`commPool().textChannel` → `TextLineIo` → `AsmRobotDrive`，一律包 `AsmStageMotion`。Plc：通道不读写字（`maxWordsPerRequest() <= 0`）就拒（:337）→ `BvChannelWordIo` → `AsmPlcMotion(io, base, 10, 实轴根数)`，物理平台包一层。每个工位的持有物在 `Slot`（AssemblyAssembler.h:78-92）。文本通道「一条一个用处」跨工位核（:383-389 → AsmCreate.cpp:489-513）。对外访问器 `simStage()`（:660）、`robotStatusText()`（:593-619）。调用顺序 main.cpp `assembleOnly`（:174-224）：upgradeTrunks → prepare → SolutionAssembler::build → 主从 → 对位 → AssemblyAssembler::build。向导通道候选 main.cpp:1943-1945 → `asmWordChannels` / `asmTextChannels`（:566-591）。

**向导**：运动输出目录 `asmMotionChoices`（AsmCreate.cpp:515-524）只有三项：sim、plc（要字读写通道）、robot（要机械手平台 + 文本通道）。**运动目录里没有任何灰掉的 fieldbus / Q11 项。** 灰掉的在触发来源目录（:444-451）：bv 另一条线、io 写 Q13、opcua 写「OPC UA 触发在 Q15 提供」。缺省定义：方案有通道就走 PLC，否则仿真（:225-230）。改设置的合并清单（:303-308）、相同判定（:351-353）、审计文字（:128-136）都要跟着新种类改。`AsmWizardModel`：`setMotion`（:533-557）、`motionId`（:564-572）、`motionChoices`（:618-621）；换平台时 robot 输出或「无」自动回仿真（:389-416）；生效前核通道还在不在（:684-699）。`AsmWizardPage`：运动行 :576-601，机械手协议区 :602-670，`syncMotionRow` :1233-1268，通道候选按种类写死二选一（:1122）。

**显示**：A 面看板 AsmDashboard.cpp:300-323、493-499；脚注 `motionNote` 是对种类的 switch（AsmDashboardRows.cpp:42-63），实轴行 `stageMotionRows`（:65 起）。阶段板「机器人」链路按钮和「记抓取位」（AsmStageBoard.cpp:630-653，main.cpp:1736）。设备窗口只有 相机 / 工位 / IO / 采集序列 四页（DeviceWindow.cpp:183-187），没有通信或运动页；通道只能手改 JSON（AsmCreate.cpp:36-44 的界面文字自己也这么说）。

## C. Q4 A-7 未完成的那一半

- **漏洞**：`AsmSimStage::moveAbsolute/currentAxis`（.cpp:79-82、133-141）和 `AsmPlcMotion::moveAbsolute/currentAxis`（.cpp:45-51、127-137）只核「轴数 = 3」，不核构型。三轴的 θXY、UVW（X1X2Y 或 XY1Y2）、机械手平台上的仿真 / PLC 驱动，被直接当虚拟 XYθ 用时都不会拒（虚拟位姿当实轴下发、实轴读数当虚拟位姿返回）；四轴的会因为轴数不符被拒。
- **现在的防线**：组合根三处包层（AssemblyAssembler.cpp:317-318、330、345-346）；测试夹具重复同一规则（AsmTestSupport.h:436-439）；钉住它的用例 TestAsmAssembler.cpp:433、TestAsmRobotAssembler.cpp:204（`dynamic_cast<AsmStageMotion*>`）。
- **能绕过防线的口子**：① `AsmRuntime::setMotion(shared_ptr<IAsmMotion>)`（AsmRuntime.cpp:136）不核构型；② `AssemblyAssembler::simStage()` 返回 `shared_ptr<AsmSimStage>`，它本身就是 `IAsmMotion`（.h:61），目前只有用例在用（TestAsmFollowMount.cpp:820 直接调 `moveAbsolute`，那里是 XYθ）；③ 每加一种适配器都要手抄一遍 `bPhys` 分支；④ `AsmStageMotion` 构造不核驱动轴数是否等于构型轴数；⑤ `AsmRuntime::setDef` 换了构型只记一条日志（:71-74），生产代码不调它。
- Q9a 没有做这项修正，只是让 `AsmRobotDrive` 不实现 `IAsmMotion` 绕开了；Q4 裁定之后的文档里再没提过 A-7。

## D. 通信层

- **`ICommChannel`**（ICommChannel.h:20-54）：名字、链路状态、带失败分类 `CommErrorKind` 的读写字、`readWordsNoLinkOpen`、`reopenIfFaulted`、`maxWordsPerRequest`、`sendBytes`；任意线程可调，实现须线程安全。
- **主站 `MasterChannel`**：独占一条线程；单次请求时限钳到 [50, 2000] ms；超时即断链，按 1/2/4/8/10 s 退避重连或固定间隔 [100, 10000] ms，可选「超时不断链」；绝不重发；有重启工厂。
- **从站 `SlaveChannel`**：只支持 Modbus TCP；算子读写在调用者线程直接碰寄存器映像，PLC 自己来取；单次上限 = 映像字数（缺省 512）。因此 PLC 运动今天就能跑在从站上【推断：没有用例；装配期也不核基址是否放得进映像】。
- **文本通道 `TextChannel`**：一行一问一答 + 对端主动来的行排队；单次时限 [50, 2000] ms，从写完算起；不读写字；只走 tcpClient / tcpServer。
- **协议与传输**：协议 modbusTcp / modbusRtu / mc3e / pcLink / pcLinkBv / ascii / text（CommPool.cpp:21-29、88-117；CommConfig.cpp:253-261）；传输 tcpClient / tcpServer / serial / udp；JSON 形状 CommConfig.h:11-36。
- **适配器（组合根 10应用）**：`BvChannelWordIo`（CommErrorKind ↔ BvIoError 逐值映射，AlignAssembler.h:59-82）；`TextLineIo`（TextLineIo.h）。
- **分层规则**：01 只能包含 00 / 01abi / 02 / 03 / 05（TestSourceRules.cpp:177），所以 `06检测工具/00公共/PlcWordCodec.h` 的 f32 编解码装配模块用不上。
- **工业总线**：src 里没有任何 OPC UA / ADS / EtherCAT / Profinet / EtherNet/IP 代码，唯一相关的是那个灰掉的 opcua 触发项。界面只读链路状态（main.cpp:675-692），没有通道编辑入口。BV 兼容线的 MMVA（`BvLink`）也是运动，但走自己的协议，不经 `IAsmMotion`。

## E. 可承载厂商驱动的插件模式

- **工具插件**（ToolPluginAbi.h，`kAbiVersion = 4`）：指纹逐字段严格相等（MSVC、Qt、HALCON 版本、Debug 标志）；ADR 0002 已裁定主干工步要宿主服务（含运动适配器），不走插件。**不适合承载厂商运动驱动。**
- **相机 / IO 的 C ABI（适合照抄）**：CameraAbi.h（v1.1）、IoAbi.h（v1.0）——主版本必须相等、次版本可 ≤ 宿主；函数表首字段是表大小，按 V10 / V11 大小宏判版本；各导出两个符号；线程约定写在头注（IoAbi.h:7-9）。
- **加载**：`PluginDllLoader`（同名 json 清单的 runtimeDirs、SEH 包住 LoadLibrary、加载成功绝不卸载）；`CameraPluginHost` / `IoPluginHost` 按品牌登记、`vtableOf(brand)` 取函数表；插件目录 `Paths::pluginsCameras/pluginsIo`（Paths.h:18-20）；启动时加载 main.cpp:440-448；注入装配器 `setIoHost`（main.cpp:546、HeadlessRunner.cpp:190）。
- **假插件**：`插件/假相机`（含 1.0 兼容清单）、`插件/假IO`（设备「sim」，8 入 8 出 4 路光源，输出回环到同号输入）。用例 TestIoDevice、TestIoAssembly、TestCameraPluginHost、TestPluginCamera、TestCameraAbi。脚手架 `scripts/new_camera.ps1 -Kind Camera|Io`；docs/SDK-插件.md §9。设备窗口接设备的样板：`IoDevice` 包装 + `DeviceIoHooks.h installIoHooks`。

## F. 提及 Q11、现场总线等的位置

- AsmMotion.h:2-3：「运动输出适配器接口……实现有仿真平台与 PLC 寄存器，机器人与现场总线在 Q9 / Q11」。AsmTypes.h:57、AssemblyDef.h:50、src/tests/CMakeLists.txt:771。
- **TestAsmDef.cpp:162-163：`{"motion": {"kind": "fieldbus"}}` 会被拒，原因里点名 robot——加现场总线种类时要翻这个锚点。**
- AsmCreate.cpp:450-451、TestAsmCreate.cpp:254：OPC UA 触发灰，写 Q15。AsmRobotProtocol.h:6：「品牌原生协议另写驱动，D12」。CONTEXT.md:206-207：运动输出适配器定义（PLC 寄存器、机器人控制器、现场总线）。
- Q4 裁定 2026-10-11-quartz-q4-rulings.md:91：A-7 原文。docs/superpowers/research/2026-10-12-q9-code-survey.md：:18、:36 原稿「机器人法兰浮点偏移的 Profinet 周期写入」「通过 Profinet/EtherCAT 下发电机脉冲与机器人法兰偏置」；:29、:34 Q11 = PLC 寄存器 → 机器人控制器 → 现场总线（D13）；:202 Q11 是适配器框架，与 Q10 重叠部分先划清。
- HANDOFF.md:231、:357；ADR 0002:3；Q9a 设计 :4；docs/竞品对比与缺口存档-2026-09-09.md:292、:316（工业以太网列为远期）；docs/reference/bettervision/notes/comm-03.md:62、161、253、258（BV 里的 ADS 是编译不过的死头文件）。src 里没有任何 TODO。

## G. 现有用例与夹具

- **TestAsmMotion.cpp**：编解码；仿真平台走到率、超时、停止；PLC 四相握手、第 0 相；四轴扩展字；UVW / θXY / 机械手平台换算；Q4R-A5、A7（只覆盖做了的那一半：轴数钳位）、A11。
- **TestAsmRobotDrive / TestAsmRobotProtocol / TestAsmRobotAssembler**：协议、驱动、组合根接线；含「PLC 运动配到文本通道被拒」（:430）。
- **TestAsmAssembler**：仿真图像级全流程；FakePlc 走 Modbus TCP 的命令字端到端；UVW / θXY 下运动输出确实包了换算（:424-462）。
- 其他：TestAsmDef、TestAsmCreate、TestAsmWizardModel、TestAsmUi；TestAsmDashboardRows（:97、309、419）；TestAsmLoop（:97 停止 / 没有运动输出）、TestAsmCalib、TestAsmTrigger（:1429、1508、1564 记抓取位）；TestAsmPickSection、TestAsmPickSim；TestPrecisionWiring、TestAsmFollowMount。
- **夹具与替身**：FakePlc（TCP，自带寄存器）、FakeRobot（TCP 文本行）；AsmMemoryIo（AsmTestSupport.h:39）、AsmMemoryLineIo、BvMemoryIo；AsmStepRig / AsmVirtualScene / AsmScenePort；FailAtMotion / StopAtMotion（TestAsmCalib）、BrokenMotion（TestAsmTrigger）、PickBrokenMotion / PickNanMotion / PickNanLaterMotion（TestAsmPickSection）。
- **缺的用例**：运动输出跑在从站通道上；A-7「该拒却没拒」；机械手平台 + PLC 运动的运行级正向用例（只按 grep 查过）。

## H. 缺口与落点

**缺口**：① 没有注册表——种类是闭集，switch 散在 5 处（AssemblyDef.cpp:90 / 404，AssemblyAssembler.cpp:284，AsmCreate.cpp:130，AsmWizardModel.cpp:565，AsmDashboardRows.cpp:45）；② 契约不全：没有构型、能力、链路状态查询，没有 halt，失败只分「超时 / 不是超时」；③ A-7 还开着；④ 超时三个来源互不一致，PLC 运动用墙钟；⑤ 没有周期寄存器 / 现场总线式适配器，装配模块里没有 f32 编码；⑥ 没有运动插件 ABI；⑦ 通道与运动设备都没有界面；⑧ 机械手特有行为按 `StageKind::Robot` 判而不是按适配器能力（AsmToolsCalib.cpp:163 / 308、AsmCalibCore.cpp:159）；⑨ PLC 轮询周期写死，从站映像大小与基址不在装配期核。

**落点**：
1. `AsmMotion.h`：给 `IAsmAxisDrive` 加 `driveInfo()`（构型、轴名、能力位如 stopHaltsMotion / cyclic），可选 `halt()`，加失败分类枚举；把线程、时限、不重发写成契约。
2. 新建 `装配/AsmMotionFactory.*`：`asmMakeMotion(drive, stage)`（XYθ 直通 / 非 XYθ 包换算 / 轴数不符拒）+ 种类注册表（键 → 显示名、需要的资源类型、工厂、读写 JSON、校验）。
3. `AsmSimStage.*`、`AsmPlcMotion.*`：去掉 `IAsmMotion` 基类，或构造时记住构型、非 XYθ 拒虚拟接口（A-7 的修法）。
4. `AsmStageMotion` 构造时核轴数；`AsmRuntime::setMotion` 核构型；`simStage()` 改成返回驱动类型。
5. `AsmTestSupport.h` 的 `AsmStepRig::init` 改用同一个工厂；`TestAsmMotion.cpp` 补 A-7 的「拒」用例。
6. `AsmTypes.h` `AsmMotionKind` 末尾追加新种类，`AsmMotionDef` 加子段，`AssemblyDef.cpp` 的 motionKey / readMotion / 写 JSON / validate ⑧ 跟上，翻 TestAsmDef:162 的锚点。
7. `AssemblyAssembler::build` ④ 改走注册表；`Slot` 持有物通用化；`robotStatusText` 推广成运动链路状态；文本通道独占核查推广成通用通道独占核查。
8. 新建 `装配/AsmCyclicMotion.*`（`IAsmAxisDrive` over `IBvWordIo`）：设定值块 int32 或 f32，控制字带翻转位或序号，状态字给到位、故障、回显；可跑在从站或主站上。f32 编解码要从 06 下沉到 00，或在 `AsmPlcCodec` 里补一份。
9. 新建 `03相机/MotionAbi.h` + `MotionPluginHost` + `Paths::pluginsMotion()` + `插件/假运动` + `new_camera.ps1 -Kind Motion` + `PluginMotionDrive`；照 `setIoHost` 的方式注入装配器。
10. `AsmCreate.cpp`：`asmMotionChoices`、审计文字、改设置的合并清单与相同判定。
11. `AsmWizardModel` 的 setMotion / 提交校验，`AsmWizardPage` 的运动行与 `syncMotionRow` / `motionChannelFor`。
12. `AsmDashboardRows::motionNote`、`AsmStageBoard.cpp:630-653` 跟上新种类。
13. `DeviceWindow` 加「运动」页，10应用加一份照 `DeviceIoHooks` 写的运动钩子（读实轴与链路、点动经中枢借用并记审计）。
14. 统一时限与错误口径：AsmToolsSteps.cpp:186 / 305、AsmToolsCalib.cpp:96 / 305、PrecisionWiring.cpp:654、AssemblyDef.cpp:995-1000；把按 Robot 构型的特判改成按适配器能力位。
15. `motion.pollMs` 替换 AssemblyAssembler.cpp:344 的写死值，并在装配期核从站映像能否放下基址区。
