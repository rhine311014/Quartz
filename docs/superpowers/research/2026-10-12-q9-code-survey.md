# Q9「机械手」只读代码摸底（2026-10-12，基于 q8 工作树 d44c44c）

> 子代理产出（只读），主会话存盘。行号以 Q8 分支的 d44c44c 为准（Q8 评审修正之后部分行号有挪动，按文件名 + 符号名找）。Q9 拆成 Q9a / Q9b 两段，两段共用这一份摸底。

**结论先说：**
- 除 Q8 那一个显示用的圆环外，机械手在代码里全是占位，HALCON 手眼一行都没有。
- 现有的 XYθ 求解链对平面机械手（SCARA，或锁住 Z/Rx/Ry 的六轴）可以原样复用。所以 Q9 最省力的落点是：照 Q4 的两层结构加一种构型 `StageKind::Robot`，再加一个实轴驱动，走通用 TCP 文本协议。
- 通信层要新建「一行一问一答」的文本通道。

## 0. 结论速览

1. **只有占位，没有实体。** 已有：`AsmSource::Robot=4`；`AsmMount::Follow`（validate 按 Q10 拒）；向导和阶段板上灰掉的「机械手 / 拾取 / 贴装 / 机器人请求 / 手眼标定」，都写着「Q9」；Q8 的 `machine.robot` 圆环（只管显示，Q8-R4 写明由 Q9 接管并迁移）。缺的：`AsmMotionKind` 只有 None / Sim / Plc；`motion.kind="robot"` 读入即拒，有用例钉着。
2. **HALCON 手眼一行都没有。** src 里搜 `calibrate_hand_eye`、`hand_eye_*`、`tool_in_base_pose`、`base_in_cam_pose` 全部 0 处。HALCON 标定只做了相机内参和板位姿：`create_calib_data('calibration_object',1,1)`、`set_calib_data_observ_points`、`calibrate_cameras`、`HPose / PoseToHomMat3d / SetOriginPose / ImagePointsToWorldPlane`。对位库纯 2D（Vec2、Pose、Axis3、Homography、CalibInfo），没有 3D 位姿。像素 → 平台只支持固定相机（SepFix），其余 NotSupported。精度体检第 6 步「手眼映射」只是读上次九点标定的残差。
3. **平面机械手就是一台 XYθ。** 在「逻辑平台恒为虚拟 XYθ」（ADR 0011）口径下，SCARA 或锁住 Z/Rx/Ry 的六轴就是 XYθ：旋转中心是法兰（或当前 TCP）轴线，跟着 X/Y 走。现有标定走位（九点 + ±θ + 回基准，共 12 步，外加求精）本身就是 2D「眼在手外」手眼标定。像素 → 世界、补偿、求解、判定、闭环、复检、EWMA、体检走位、机台示意都能复用。机台系就是机器人基座系（零位旋转中心 = 机器人 X=Y=0 时的法兰轴线）。Q4 A-7 早已为这一层留了口子。
4. **通信层没有「一行一问一答」的文本通道。** `ICommChannel` 只有字读写和单向 `sendBytes`（不收应答）。`AsciiTemplate` 有意不支持字读写。主站请求时限钳在 ≤ 2000 ms，超时绝不重发。没有「对端主动发来报文 → 触发」的路径（`CommTrigger` 在 04 README 标 ❌ 未做）。分层规则不许 01 包含 04：照 `IBvWordIo` / `BvChannelWordIo` 分三处：04 文本通道，01 行读写接口，10 适配器。
5. **两条不用写新代码的旁路（都没有用例覆盖）。** 机器人会当 Modbus TCP 主站，可直接连 Quartz 的 `SlaveChannel` 用现成 `AsmPlcPoller` 通用映射（B+0..53）完成「机器人请求 → 回目标」；运动输出也可组合 `StageKind::Robot` + `AsmMotionKind::Plc`，由 PLC 转发。
6. **仿真世界模型现成可用，缺几样。** `AsmVirtualScene` / `AsmSceneRenderer`：目标固定、对象随平台、相机固定、正交成像 = 「眼在手外 + 夹爪上零件」的 2D 真值。缺：相机装在法兰上（眼在手上）、料盘零件（拾取）、Z 高度、文本协议的假机器人、三维手眼合成观测（套路见 `TestCalibSolver.cpp`）。
7. **BV 里没有「机器人法兰偏移」功能，这几个字出自原稿**（原意 Profinet 周期写入机器人法兰偏置）。BV 能借：拾取功能、字符串协议（§7）。Quartz 的 BV 复刻没做拾取（P3），导入时拒。

## 1. 桌面《机器视觉探索.md》里与机械手相关的要求

- §0 L30：运动输出做成适配器（PLC 寄存器、机器人控制器、现场总线，Q11）；L34：凌云光官网没写机械手法兰运动学；L51：机械手、1–16 相机与随动、运动输出适配器都纳入（Q9–Q12）。
- §1 L75–76：凌云光运控平台两类：机械手与模组；L145：MERLIC 手册里查不到手眼和机器人；L173、L178：Quartz 目标「模组 + 机械手；引导、拾取、贴装、复检；输出目标位姿或轴位，经 PLC、机器人控制器或现场总线执行」，通信加「机器人控制器协议」。
- §2.1 L196–197：复用九点 / 十二点、求精、求旋转中心做标定节点，「再扩到机械手的手眼标定与随动相机」；数值上先去中心、归一化。
- §3 L299、L316：第 6 步「手眼映射残差」，9 / 12 点反向验证，空间残差 < 10 µm，需要走位，「机械手看手眼残差」；L747（§9.6）有对位工位时第 6 步取上次标定记录。
- §4.1 L329–330：免连线理由之一：误删节点可能让平台或机械手按错误轴位运动。
- §5.1 L381、L386–389：触发来源 PLC、IO、机器人、手动；Stage 2「取当前轴位 / 机械手位姿 → … → 像素→世界（相机标定、手眼标定）→ … → 运动输出（XYD、UVW 逆解、机械手位姿）」；Stage 3「触发（… 机器人请求 …）；下发目标、等到位；闭环对位；拾取 / 贴装衔接；回复」；标定「标定走位 → 标定求解（相机、旋转中心、手眼）→ 存标定」（4 步向导第 3 步）。
- §6.1 L439–446：检测工具新增节点含「机械手」；`quartz_align_math`「加机械手手眼标定与工具坐标」；`quartz_comm`「加机器人控制器协议」；相机插件随动时随帧记「轴位或机械手位姿」（Q10）。
- §6.2 Q9（L460）：「手眼标定（先眼在手外，再眼在手上）、工具坐标与法兰偏置、拾取 / 贴装引导；接机器人控制器（先通用 TCP 文本协议，品牌驱动按现场加）【D12】｜仿真用例 + 实机｜**实机演示**」。Q10（L461）：拍照时机械手位姿参与换算。Q11（L462）：PLC 寄存器 → 机器人控制器 → 现场总线【D13】。
- §6.4 L496：fitAffine 落在 Q2、Q9、Q10；**L506：「机器人法兰浮点偏移 → 做：机械手是凌云光两类运控平台之一。包括手眼标定、工具坐标与法兰偏置、拾取 / 贴装引导 → Q9【D12】」**；L529：引导、拾取、贴装、复检全流程落在 Q1、Q9。
- §7.1 / §9.4 L566、L693：A 面运动输出「平台轴位或机械手位姿」（D8：绝对目标 + 本次增量）。
- §9.4 L711：4 步向导：① 选工艺模板（引导 / 拾取 / 贴装 / 复检）、运控平台（模组 / 机械手）与相机 → ② 生成主干、挂卡槽 → ③ 标定（相机、旋转中心、手眼）→ ④ 一键调优与试跑。
- §9 文首 L619、L622：效果原型 A 面能切「UVW 模组 / 机械手」，锚点 `#robot`。
- §8 决策：D2（L598）触发来自 PLC、IO、机器人或手动；**D5（L601）Q9 结束是停点，要起软件给用户看**（注：用户 10-11 指令「直接从Q2开始开发到Q16」覆盖了中途停点，实机演示并到 Q16 交付）；D8（L604）平台轴位与机械手位姿都用 mm / 度，界面显示绝对目标与本次增量，写出时按协议换算；**D12（L608）「已定（10-10，按推荐）：先做眼在手外（固定相机），再做眼在手上；控制器先接通用的 TCP 文本协议（坐标串收发），再按现场品牌加专用驱动，具体品牌到时由用户点名」**；D13（L609）PLC → 机器人控制器 → 现场总线。
- §9.1 L636–638、L655–656：Stage 2 含「取当前轴位 / 机械手位姿」与「运动输出（… 机械手位姿）」；Stage 3 含「拾取 / 贴装衔接」。§9.8 L765、L769：凌云光负责机械手，MERLIC 没有。
- 原稿 `机器视觉探索.原稿.md`：L18「手眼随动」；L39「初步内置 UVW、机械手法兰运动学逆解」；L367「机器人法兰浮点偏移的 Profinet 周期写入」；L590「通过 Profinet/EtherCAT 下发电机脉冲与机器人法兰偏置」。
- 评审交接 `交接-机器视觉探索评审-1011.md`：L97 急停和安全回路归 PLC 或机器人控制器；L124 非 BV 工位（UVW、机械手、EWMA）先上新引擎。

## 2. 装配库里的机械手占位

### 01视觉内核/装配
- `AsmTypes.h`：L20–26 `enum class AsmSource { Unknown=0, Manual=1, Plc=2, Io=3, Robot=4 }`（L25「Q9 才接」）；L35–38 `AsmMount { Fixed=0, Follow=1 }`；L41–45 `AsmMotionKind { None=0, Sim=1, Plc=2 }`（没有机器人）；L9–17 `AsmAction` 到 `Calibrate=6`；L4「整数值只能在末尾追加」。
- `AsmTypes.cpp`：L28 `sourceText` Robot 显示「机器人」；L79 `actionFromInt` 只认 1–6；L88 `sourceFromInt` 认到 Robot。
- `AsmToolsAction.cpp` L53–54：头节点隐藏参数 source 的枚举「软触发 / 手动 / PLC / IO / 机器人」。
- `AsmTriggerHub.h`：L3「手动按钮、PLC 命令字、机器人请求（Q9）都经它发动作」；L18–23 `struct AsmRequest { AsmAction eAction; AsmSource eSource; int nProduct; quint64 nPartNo; }`；L57 `bool fire(const AsmRequest&, quint64* pReqId, AsmErr*, QString*)`（机器人请求可直接复用）。
- `AsmMotion.h` L3「机器人与现场总线在 Q9 / Q11」；`AsmPipeline.h` L107–108、`AsmToolsCompute.h` L59「机械手在 Q9」；`AsmCalibCore.h` L8 没有对象位置的相机标不了「Q9 / Q10 另有办法」。
- `AssemblyDef.h`：L22–30 `AsmPosition`（L27 `AsmMount eMount`）；L41–47 `AsmMotionDef { eKind; strChannel; nBase=100; nTimeoutMs=10000; AsmSimDef sim; }`；L87–110 `AsmMachineDef`（L98 `bRobot`、L99–100 `dRobotX/Y`、L101–102 `dRobotRMin=0 / dRobotRMax=500`）；L115 `strTemplate="guidePlace"`。
- `AssemblyDef.cpp`：L364–368 `readMotion` 只认 none / sim / plc；L294–357 `machine.robot{on,x,y,rMin,rMax}` 读写；L788–813 机械手范围校验；L568–570 工艺模板只认 `guidePlace`；L599–602 随动安装按 Q10 拒；L652–656 物理平台必须有运动输出。
- `AsmMachine.h/.cpp`（Q8）：h L78–81 `bRobot / vRobot / dRobotRMin / dRobotRMax`；cpp L240–250 圆环；L309–312 包围盒。
- `AsmCreate.cpp`：L31–33 `laterText`「%1在 %2 提供」；L263–273 工艺模板 pick / place 灰（L268–271）；L275–284 平台 robot 灰（L281–282）；L286–293 安装 follow 灰（Q10）；L295–309 触发 robot 灰（L304–305）；L311–317 运动输出只有 sim / plc；L77–88 `settingsText`、L48–74 `platformText` 对 MotionKind / StageKind switch（加枚举值会被 /w44062 报出来）。`AsmCreate.h` L18–23 `struct AsmChoice { strId; strLabel; bAvailable; strWhyNot; }`。

### 09界面/装配（文案带 Q9）
- `AsmWizardModel.cpp`：L168 拒选灰平台；L170–173 只认 xyd / uvw / dxy；L398–401 只拍目标的相机「要用标定板标定（Q9 / Q10 提供）」；**L427–432 手眼标定行 `he.bCanCalib=false`「机械手平台才有：Q9 提供」**。
- `AsmWizardPage.cpp` L520–521 第 3 步说明；`AsmStageBoard.cpp` L332–335 `m_pBtnRobot`（灰，「机器人请求在 Q9 接入」）；`AsmDashboardRows.h` L44、`.cpp` L135–142「逻辑平台不是 XYθ：不算运动输出（机械手在 Q9 提供）」；`AsmMachinePanel.cpp` L105–121 机械手范围一栏（L109）；`AsmMachineRows.h` L52 `Robot = 7`；`AsmMachineView.cpp` L264–270 圆环。

### 文档里留给 Q9 的事
| 出处 | 留给 Q9 的事 |
|---|---|
| Q8 设计 L60 | Q8-R4「Q9 可能改字段，要迁一次（迁移写进 Q9 设计）」 |
| ADR 0015 L20 | 机械手范围到 Q9 定义机械手时迁移 |
| Q4 rulings L91 | A-7「以后加机械手、现场总线适配器时要记得包这一层（Q9 / Q11 落地时一并做『驱动记住构型、非 XYθ 拒虚拟接口』）」 |
| Q6 设计 L39 | 手眼反向验证留给 Q9 |
| Q7 设计 L32；ADR 0014 L29 | EWMA 偏置加在机械手位姿上 |
| ADR 0008 L10–11 | 标定板标定和手眼标定按「相机 × 用途」存 |
| Q2e 设计 L19–26、L74–90 | 四个灰掉的选项与手眼标定行 |
| Q1 设计 L31、L48、L158、L195 | 机器人请求入口与灰按钮 |
| HANDOFF.md L121 | 同 A-7 |

## 3. 现有标定与位姿代码

### 3.1 没有手眼
- src 里没有任何 hand-eye 算子调用。唯一叫 HandEye 的是精度体检：`src/01视觉内核/体检/PrecisionCheck.h` L22 `HandEye = 6`、L76 `dHandEyeUm = 10`；`src/07适配层/PrecisionCheckJob.cpp` L377–392 `stepHandEye` 只经 `fnCalibResidual` 读上次九点标定的逐点残差（钩子在 `src/10应用/PrecisionWiring.cpp` L644 起）。

### 3.2 已有 HALCON 标定（01视觉内核）
- `CalibSolver.h` L149–216 静态函数：`solveScale`、`solveNPoint(const QVector<CalibPointPair>&, bool bProjective, CalibTable*, QString*)`、`solveCodedBoard`、`solvePlate`、`holdoutValidate`、`plateReprojection`、`verifyKnownLength`、`startCamPar`、`planarPoseMethodFor`、`liftPlanePose`、`halconErrorHint`。
- `CalibSolver.cpp`：`CreateCalibData("calibration_object",1,1)` L414、647、731、873；`SetCalibDataObservPoints` L900；`CalibrateCameras` L456、904；`GetCalibData("camera",0,"params")` L458、906；`"calib_obj_pose"` L472、915；`VectorToPose` L197、898；`HPose.PoseToHomMat3d` L288–291；`SetOriginPose` L315、476。
- `CalibTable.h`：L32 `CalibMode { None, Scale, NPoint, Plate }`；L83–91 `CalibPlateData { strCameraType; vecCamPar; vecPose(7 元); strPlateDescr; nImageWidth/Height; nPoseCount }`；L94–102 `calibMakeCamParTuple / calibSplitCamParTuple / calibTupleToVec / calibVecToTuple`；L132–133 `pixelToWorldMm / worldMmToPixel`；L166 `fitApproxAffineOnGrid`；L190–191 `HPose m_hoPose; HHomMat3D m_hoWorldToCam`。`CalibTable.cpp` L432–433、L567 `ImagePointsToWorldPlane`，L601 `AffineTransPoint3d`。
- `CalibQuality.h` L86 `calibSlantPanDeg(const HPose&, double*, double*)`；`CalibCodedBoard.h` L41 `CalibCodedBoardSpec`、L115–119 `detect`；`CalibPointSession.h` L14–16「平台或机械手走到 N 个已知机械坐标」、L43 `CalibCoordSource { Manual, Upstream, Comm }`（Comm 只是标记，见 `src/09界面/标定页/CalibWizard.cpp` L152「适合机械手抓取」）。
- 合成真值套路：`src/tests/TestCalibSolver.cpp` L151–226（已知 `HPose` → `PoseToHomMat3d().AffineTransPoint3d` → `HCamPar::Project3dPoint` 得观测，再 `VectorToPose` 解回比对）；L458、467 HPose 小工具。

### 3.3 HALCON 26.05 手眼接口（本机文档 `doc\html\reference\operators\calibrate_hand_eye.html` 核过）
- 建模：`create_calib_data(Setup, 1, 1)`，Setup ∈ `'hand_eye_moving_camera' | 'hand_eye_stationary_camera' | 'hand_eye_scara_moving_camera' | 'hand_eye_scara_stationary_camera'`。
- 设参：`set_calib_data(ID,'model','general','optimization_method','linear'|'nonlinear'|'stochastic')`；`set_calib_data(ID,'tool',i,'tool_in_base_pose',Pose)`。
- 出结果：`calibrate_hand_eye(ID) → Errors` = [平移 RMS, 旋转 RMS, 平移最大, 旋转最大]（单位跟输入位姿：米、度）。
- 取结果：手上相机 `get_calib_data('camera',0,'tool_in_cam_pose')`、`('calib_obj',0,'obj_in_base_pose')`；手外相机 `('camera',0,'base_in_cam_pose')`、`('calib_obj',0,'obj_in_tool_pose')`；另有 `_deviations` / `_covariances`。
- SCARA 两个限制：相机必须先标好；Z 平移有歧义，要按文档用 `pose_invert / pose_compose / set_origin_pose` 修正。

### 3.4 对位库与装配标定（纯 2D）
- `AlignTypes.h`（纯 C++20）：L40 `Vec2`；L63 `Pose{dX,dY,dDeg}`；L70 `Axis3`；L78 `AxisSign{1,-1,-1}`；L103–120 `PlatformType`（无机器人）；L123–129 `CamPlatformType{SepFix,SepX,SepXY,ShareX}`（无 ShareXYD）；L297 `PlatformParam`；L337 `Homography`；L342–362 `CalibInfo`；L449 `AlignOutputs{P,C,O,A}`。
- `AlignPixelToPlatform.h` L6–11 `P = B − Z(s⊙(a−Q)) + H(u−m)`，只做 SepFix；L49 `imageToPlatform(...)`。
- `AlignStage.h` L46 `AxisVec`（≤ 4）；L52–56 `StageKind{Xyd,Uvw,Dxy}`；L89–93 `StageParam`；L147 `stageInverse`、L158 `stageForward`、L163 `stageIncrement`。
- `AlignCalib.h` L61 `generateCalibMovePositions`、L83 `calibrateNinePoint`、L99 `generateRefineMovePositions`、L115 `executeRefine`；`AlignOutput.h` L58 `absoluteTargetAxis`、L79 `computeAlignOutputs`、L106 `isAxisMoveOverRun`。
- 装配标定 `AsmCalibCore.h`：L32 `AsmCalibWalkSettings`；L46 `AsmCalibTarget`；L51 `asmCalibTargets`（cpp L92–94 拒没有对象位置的相机）；L54–68 `AsmCalibCamWalk / AsmCalibWalk`；L71 `asmCalibWalkPlan`、L74 `asmCalibRefinePlan`；L88 `asmSolveCalibCam`。`AsmCalibStore.h` L21 `AsmCalibExtra{…,nImageW/H}`；L46 `keyOf`；L48–50 `calibFor / setCalibFor`。

## 4. 运动输出

```cpp
class IAsmMotion {   // AsmMotion.h L15–22：引擎看到的是虚拟 XYD
  virtual bool moveAbsolute(const align::Axis3& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) = 0;
  virtual bool currentAxis(align::Axis3* pOut, QString* pErr) = 0;
};
class IAsmAxisDrive { // L25–34：1–4 根实轴
  virtual int axisCount() const = 0;
  virtual bool moveAxes(const align::AxisVec& target, int nTimeoutMs, const std::atomic_bool* pStop, bool* pbTimeout, QString* pErr) = 0;
  virtual bool readAxes(align::AxisVec* pOut, QString* pErr) = 0;
};
```
- `AsmSimStage`（h L14–47，同时实现两个接口；cpp L84–131 `moveAxes`：模拟耗时、停止旗、走到率插值，到位回调 `MovedFn` 重画场景）。
- `AsmPlcMotion`（h L13–35，`AsmPlcMotion(align::IBvWordIo*, int nBase, int nPollMs=10, int nAxes=3)`；cpp L53–125 四相握手：等到位字 0 → 写目标 B+40..45（四轴 B+52..53）→ 请求字 1 → 等到位 1 → 请求字 0 → 等到位清 0；L139–164 读当前轴 B+4..9（四轴到 B+49））。
- `AsmStageMotion`（h L15–29，`AsmStageMotion(std::shared_ptr<IAsmAxisDrive>, const align::StageParam&)`）：下发前逆解、读轴后正解。
- `AsmRuntime.h` L55 `setMotion`、L56 `motion()`。调用点：`AsmStepCore.cpp` L56–64 拍照前 `currentAxis` 记进 `AsmMark.axis`；`AsmToolsSteps.cpp` L192、L282 闭环 `moveAbsolute`（L270 先 `asmStageOut` 核逆解）；`AsmToolsCalib.cpp` L125、L144 `currentAxis`，L150–161 逐点核 `stageInverse`，L222 `moveAbsolute`；`PrecisionWiring.cpp` L567–576 `fnCurrentAxis`、L581–612 `fnCheckMove`、L614–643 `fnMovePlatform`。
- 组装：`AssemblyAssembler.cpp` L196–247 `switch (def.motion.eKind)`：Sim（XYθ 直接 `AsmSimStage`，物理平台包 `AsmStageMotion`）；Plc（`BvChannelWordIo` 绑通道 → `AsmPlcMotion`，物理平台照样包）。接线槽 `Slot` 在 `AssemblyAssembler.h` L66–78。
- 最自然的接入点：① `AlignStage.h` 的 `StageKind` 末尾追加 `Robot=3`（参照 UVW 加参数），夹具 / 看板 `stageMotionRows` / PLC 回复实轴 / 标定走位逐点逆解核查 / 体检走位 / 机台示意本来就按 StageKind 与 stageInverse/Forward 分支，/w44062 会列出要补 case 的 switch（AlignStage、AsmCreate、AsmMachine、AsmStageMotion、AssemblyDef、AsmMachineRows、AsmWizardModel）；② 新实轴驱动 `AsmRobotDrive : IAsmAxisDrive`（文本协议）；③ `AssemblyAssembler.cpp` L201 的 switch 加 `case AsmMotionKind::Robot`，包 `AsmStageMotion`；④ 驱动只实现 `IAsmAxisDrive`（还 Q4 A-7 的债）。`StageKind::Robot` 配 `Sim` / `Plc` 不用新通信代码就能用。

## 5. 通信
- `ICommChannel.h` L20–54：`readWords / writeWords / readWordsNoLinkOpen / reopenIfFaulted / maxWordsPerRequest / sendBytes`（`sendBytes` 单向：`MasterChannel.cpp` L355–369 发完即成功）。
- `IProtocol.h` L17–64：`frameLength(buf, Pending)` 分帧；`wrapPayload` 给单向字节套外壳。
- `协议/AsciiTemplate.h` L22–27 `AsciiTemplateOptions{strStart; strEnd="\r"; strSep=","; Checksum}`；L29–52 有意不支持字读写（`maxWordsPerRequest()=0`）。
- `MasterChannel`：h L8–14 请求时限钳 ≤ 2000 ms、「超时唯一处置是断连 + 退避，绝不重发」；h L32–53 选项；cpp L23–24 `Exchange::Kind{ReadWords,WriteWords,SendBytes}`；cpp L234 `exchangeFrame(request, Pending, nTimeoutMs, QByteArray* pFrame, QString*, CommErrorKind*)` 通用，**可拿来做文本问答**。
- 传输：`TcpServerTransport.h` L1–8 只保留一个活动连接（新连接踢旧）；`TcpClientTransport.h`、`UdpTransport`、`SerialTransport`。`SlaveChannel.h`：Modbus 从站。
- `CommConfig.h` L11–32 JSON 形状；L43–73 `ChannelConfig`（协议 `modbusTcp|modbusRtu|mc3e|pcLink|pcLinkBv|ascii`；kind master / slave）。`CommPool.cpp` L20–30 `makeProtocol`、L49–61 `makeTransport`、L72–105 `build`；`CommPool.h` L46 `channel(name)`。`README.md`：`CommTrigger` ❌ 未做。
- `src/01视觉内核/abi/ICommAccess.h` L11–31：`readWords / writeWords / sendBytes / triggerStation`；`src/06检测工具/20发送结果/SendResultTool.cpp` L23–56 单向发模板报文。
- BV 字读写 `IBvWordIo.h` L63–82；适配器 `src/10应用/AlignAssembler.h` L59–82 `BvChannelWordIo`（`bind(comm::ICommChannel*)`，`toBvError`）。
- 装配器接通道：`AssemblyAssembler.cpp` L236–246（运动 → `BvChannelWordIo` → `AsmPlcMotion`）；L251–258（PLC 命令字 → `AsmPlcPoller(hub, io, base, pollMs, nStageAxes)`）；L417–429 `asmWordChannels(comm)`（排除 ascii）；`main.cpp` L1893 `wizHooks.fnChannels = asmWordChannels(solution.comm)`。
- 分层 `TestSourceRules.cpp` L174–184 `mapAllow`：01 可含 00 / 01abi / 02 / 03 / 05，不可含 04；04 只可含 00 / 01abi；09 不可含 04 / 10。机器人协议接口放 01，实现放 04 或 10。
- 05主从：`LinkFrame` 二进制帧（"QZLK"）、`LinkSession` 握手 / 心跳 / 退避；可借鉴：不依赖 04、传输注入；不自起线程，`poll(nNowUs)` 可确定测试。
- 缺：「发一行、等一行」问答；对端主动来行（机器人当客户端）的接收与排队；运动 > 2 s 要拆成「下发 → ACK → 轮询或等 DONE」并在 01 里分片等待；文本协议模板化格式与解析。

## 6. 仿真
- `AsmSceneRenderer.h` L1–9 世界模型（对象 = `rotCenter(a)+R(sD·aD)(O0−rc0)`，`rotCenter(a)=rc0+s⊙a`；相机正交：像素当量 + 转角 + 视野中心）；L20–28 `AsmSceneCamera`（只有固定相机）；L49 `renderAt(Axis3)`；L55 `trueCalib`；cpp L226–243 世界坐标、L256–269 真标定、L338–357 渲染；组合根 `AssemblyAssembler.cpp` L115–148 按场景补真标定、L218–231 到位后重画。
- `AsmTestSupport.h`：L37–99 `AsmMemoryIo`；L105–111 `AsmSimCamera`；L113–186 `AsmVirtualScene`（setupPoints / rotCenter / objectWorld / worldToPixel / trueCalib / markPixel 带噪声）；L189–259 `AsmScenePort`（L196 `setPoseFn`）；L262 `virtualPoseOf`。
- 能扩成「机械手 + 相机」：「眼在手外 + 夹爪上的零件」已是现成模型（`rc0` = 零位法兰轴线；`vecObject0 − rc0` = 工具偏置；`trueCalib` 的 B = 视野中心 − 旋转中心）。
- 要新加：① 眼在手上（相机 `bOnFlange`、`vOffsetInFlange`、`dRotInFlange`；`worldToPixel(cam, w, a)` 相机中心 = `rotCenter(a)+R(sD·aD)·offset`、转角 = `rot0+sD·aD`；`renderAt` 按轴位换相机位姿；`trueHandEye`）；② 拾取（料盘零件不随动，被抓后才随动；真值 = 零件基座系位姿 + 示教抓取偏置）；③ 假机器人（内存版 `AsmMemoryLineIo` + 脚本钩子：收到 MOVE 驱动 `AsmSimStage` 再回 DONE；TCP 版 `FakeRobot` 照 `src/tests/FakePlc.h`，故障注入：静默 / 断开 / 迟到 DONE / 乱码 / 第 N 笔失败）；④ 三维手眼合成观测（已知 base_in_cam、obj_in_tool、一组 tool_in_base；板 3D 点 `GetCalibData('calib_obj',0,'x/y/z')`；`Project3dPoint` 投影加噪声喂 `set_calib_data_observ_points`；`calibrate_hand_eye` 比真值）；⑤ 可选 Z 高度（只记录不成像）。

## 7. BetterVision 参考资料（`docs/reference/bettervision/`）
- 拾取标定（相机装在运动轴上）02 §2.3.10（L393–399）：`m_bPlatformPick`；`m_ePickCamPlatformType` ∈ SepFix / ShareXY / **ShareXYD（相机在 XYD 机械手上）**；轴走 +δ 时 Mark 图里表现为 −δ，九点拟合平台向量取走位位移相反数，B=(0,0)、φ=0；走位表 XY 段 10 点、D 段 4 点，相机在 XYD 上用 12 点、标定方向取反；换算 `P=B+O+H(u−m)`：SepFix `O=s⊙Q`，ShareXY/XYD `O=s⊙a`；**ShareXYD 没考虑相机随 D 转的朝向变化（XAT:626-627）**，Quartz 要修；函数 `notes/alignlib-03.md` L24 `GetCalibPlatformPickMovePos_XYD`；`notes/alignlib-vsBaseAlignTool-01.md` L142、L190。
- 基准拾取示教与拾取对位 02 §2.10.1（L929–930）；规格 `10-复刻规格与缺陷清单.md` L438 S-PK-01：Mark 坐标系 `M=(P0+P1)/2`、`u=(P1−P0)/|…|`、`n=(−uy,ux)`；示教偏置 `K=s⊙K_axis`、`off=((K−M)·u,(K−M)·n,K_d)`；角度槽 0 / 90 / 180 / 270° → 0..3；运行时 `K_t=M_obj+off_x·u_obj+off_y·n_obj`，Δθ 取两 Mark 连线夹角，平台偏差 = `K_t−K_c`。
- 指令 03：§2.21 FALP（L837–851）象限选基准 `B_k`、`Δ=A−B_k` 超限按 Δ 判；§2.31 FDRP（L998–1011）一步示教（BV 实参错位，4 个角度全写进槽 0）；§2.53 FDRS（L1343–1353）分步示教（1 拍照、2 取轴、3 计算）。
- 配置 07 L270–271、L301 `PlatformPick`、`PickCamPlatformType 0..5`（工具只开放 0 / 1 / 5）。Quartz 现状：没做拾取（`AlignEngineCheck.cpp` L504–521 `platformPickOrGlue`；差异登记表 L464 R-096 导入时拒）。
- 字符串协议 05 L134–136：协议 0 = eProCmdFast（STX / ETX、空格分隔）；2 = eProCmdYamaha（"S" / "E"）；3 = Epson（缺省分支）。05 §8（L702–731）帧：`头 + 4 字母名 + (分隔符 + 参数)* + 尾`，不带 CR，参数从后往前省略；数字定长 `+%010.0f`（11 字符）或实际长度 `+123`，`%.0f` 银行家舍入；MMVA 字符串版发 `STX MMVA a1 a2 a3 ETX`、回 `STX MMVA R ETX`，每 2 ms 收一次、30 s 超时、失败重发（Quartz 规则不重发）。`notes/comm-01.md` L160–163、L370；`notes/dead-SystemConfigure-2.md` L102、L105、L148、L190（雅马哈运动控制与「机器人示教范围」是死代码，但 YXD 参数序必须支持）；`notes/process-01.md` L71 `RobotEvent`；`notes/process-vsBaseVisionAlign-03.md` L196、L301 `RobotTeachInfo` 读写已注释。寄存器浮点写法 10 S-REG-08 L270：`round_half_away(v·10^e)`。
- 结论：「机器人法兰浮点偏移」BV 里没有，Q9 落成两件事：工具坐标（TCP 相对法兰）；按协议发「绝对法兰位姿」或「相对示教位的偏置」。

## 8. 界面里机械手要出现的地方
- 向导第 1 步 `AsmWizardPage.cpp buildStep1` L160–474：工艺模板芯片 L192–218（拾取、贴装）；运控平台按钮 L219–254（机械手；仿照 UVW 参数区 L255–348 加机械手参数区：构型、工具偏置、固定 Z/Rx/Ry、位姿约定）；安装方式 L390–407（随动只对机械手开放）；触发来源 L408–435（机器人请求加通道）；运动输出 L436–461（机械手 TCP 文本加通道）；模型 `AsmWizardModel.cpp` `setPlatform` L164–193、`setTrigger` L220–234、`setMotion` L236–250、`platformId/triggerId/motionId` L155–162、L252–253；`AsmWizardPage.h` L92 `pressPlatformUi`。
- 向导第 3 步 `buildStep3` L516–553：手眼行 `AsmWizardModel.cpp` L427–432 要放开；L398–401 文案改（机械手现场可由机械手带 Mark 进视野来标）；「全部开始」发动作 6；`AsmWizardModel.h` L30–36 `AsmWizardCalibRow`。第 2 步 L476–514 阶段板预览（主干随模板变）；第 4 步试跑。
- 阶段板 `AsmStageBoard.cpp` L320–335「机器人」按钮（接链路状态、最近一次机器人请求、连通测试 / 读当前位姿）；L359–361「机台」页；机台页设置栏 `AsmMachinePanel.cpp` L105–121 机械手范围迁进机械手定义（只读或联动）。
- 看板 `AsmDashboardRows.cpp` L40–58 `motionNote`（按 MotionKind switch）；L135–147 运动输出行（物理平台走 `stageMotionRows` L60 起；Robot 轴名给 X/Y/Rz 自动列出，按 D8 补 Z 与「机械手位姿」文案）。检查器 `AsmInspectorRows.cpp` L87–89（可加「法兰 vs TCP」对照）。钩子 `AssemblyHooks.h` L26–40 `AsmStatusView`、L43–81 `AssemblyHooks`（机器人链路状态要新增字段或钩子）。体检页 `PrecisionCheckPage.cpp` L411、L450 第 6 步展示。

## 9. 用例约定与夹具
- `AsmStepRig`（`AsmTestSupport.h` L284–389）：`AsmStepRig(int nPoints, double dDx=0.3, double dDy=-0.2, double dDeg=0.8, bool bMotion=true, const align::StageParam& stageIn = {})`；成员 scene / pStage / pPort / pRt / registry / inst；`setParams`、`run(AsmAction, ResultTable* = nullptr, bool bProductionHook = true)`、`virtualPose()`。物理平台分支（L307–321、L341–343）已做「仿真平台存实轴；运行时包 `AsmStageMotion`；端口按 `virtualPoseOf` 取位姿」，传 `StageParam{Robot}` 基本零改动；需追加可选驱动注入（`std::shared_ptr<IAsmAxisDrive>`）与场景机械手模式。
- `AsmUiRig`（`TestAsmUi.cpp` L199–412）：`AsmUiRig(bool bPositionStations=false)`；子进程 `--asm-ui-child <场景> <根>`（分派 L2846–2897）；`expect(...)`、`std::_Exit`；可加 `AsmUiRigOptions` 或另起 `scenarioRobot`。
- 其他：`AsmImageRig.h` L37 起（图像级端到端）；`FakePlc.h`（TCP 假 PLC）；用例 `TEST_CASE("Q9-Tn …")`；新文件显式列 CMake。
- Q9 必须改的老用例：`TestAsmDef.cpp` L159–160（robot 被拒）；`TestAsmCreate.cpp` L227–253；`TestAsmWizardModel.cpp` L195–225、L271–273、L349–399；`TestAsmUi.cpp` L2730、L3036；`TestAsmTrigger.cpp` L187（若加动作 7）；`TestAsmMachine.cpp` L570–650、L790–817、`TestAsmMachineRows.cpp` L100–111、`TestAsmUi.cpp` L517–625（`machine.robot` 迁移）。

## 10. Q9 建议落点（子代理建议，待设计定）
### 原则
1. 逻辑平台恒为虚拟 XYθ（ADR 0011）；机械手是新运控平台构型，平台换算只做「TCP ↔ 控制器坐标」（工具偏置、方向），缺省恒等；逻辑轴向固定 +1（Q4-R2）。
2. 标定与手眼结果按「相机 × 用途」存（ADR 0008）。
3. 01 不含 04：协议格式化放 01，01 只认「发一行 / 收一行」接口，04 放文本通道，10 放适配器。
4. 不重发；单次请求 ≤ 2 s；运动「下发 → ACK → 轮询或等 DONE」，01 里按 ≤ 50 ms 分片等，停止旗只停「等」、停不了机器人。
5. 急停与安全回路归控制器或 PLC；视觉侧只核工作范围（迁来的圆环）、单次超限（`def.limits`）、够得着（逆解）。
6. 枚举只在末尾追加：`AsmMotionKind::Robot=3`、`StageKind::Robot=3`、新动作 `AsmAction::PickTeach=7`。
### 新文件与改动（建议）
- `AlignStage.h/.cpp`：`StageKind::Robot` + `RobotParam`（`stageInverse/Forward`：TCP ↔ 法兰、方向、工作范围；`stageAxisName` X / Y / Rz）。
- 01 装配新增：`AsmRobotLink.h`（`IAsmLineIo` + `AsmRobotProtocol`）、`AsmRobotTextCodec.h/.cpp`（纯函数，覆盖 BV Fast / Yamaha 口径）、`AsmRobotDrive.h/.cpp`（`IAsmAxisDrive`）、`AsmRobotListener.h/.cpp`（机器人请求，仿 `AsmPlcPoller`）、`AsmRobotPick.h/.cpp`（S-PK-01，修 BV 错位）、`AsmHandEye.h/.cpp`（HALCON 三维手眼，按现场）。
- 01 装配改：`AsmTypes`、`AssemblyDef`（`platform.type="ROBOT"`；`motion.robot`；`robotReq`；迁移 `machine.robot`）、`AsmCreate`、`AsmTrunk`（pick / place 主干）、`AsmCalibCore` / `AsmToolsCalib`（每台相机一个标定基准位；眼在手上走位）、`AsmCalibStore`（手眼条目）。
- 04：`TextChannel.h/.cpp`（一行一问一答，对端主动来的行进队列，独占 WorkerHost 线程）；`CommConfig`（kind "text"、终止符、编码）、`CommPool`（`textChannel(name)`）。
- 10：`RobotLineIo.h/.cpp`（`comm::TextChannel` → `assembly::IAsmLineIo`）；`AssemblyAssembler.cpp`（motion switch 加 Robot；`AsmRobotListener` 起停顺序；`asmTextChannels()`）；`PrecisionWiring`（第 6 步反向验证）。
- 09：向导、阶段板机器人按钮、看板、检查器、机台示意、钩子。
- tests：`TestAsmRobot.cpp`、`TestAsmRobotCodec.cpp`、`TestAsmRobotDrive.cpp`、`TestAsmRobotListener.cpp`、`TestAsmHandEye.cpp`、`TestTextChannel.cpp`、`FakeRobot.h/.cpp`、扩 `AsmTestSupport.h`、`TestAsmUi` robot 场景。
### 接口草案（摘）
```cpp
enum class StageKind : int { Xyd = 0, Uvw = 1, Dxy = 2, Robot = 3 };
struct RobotParam { AxisSign sign{1,-1,-1}; Vec2 vToolMm; double dToolDeg = 0.0; bool bControllerFlange = true; Vec2 vBase; double dRMin = 0.0, dRMax = 500.0; };
class IAsmLineIo { public: virtual ~IAsmLineIo() = default; virtual bool sendLine(const QByteArray&, QString*) = 0;
                   virtual bool readLine(QByteArray*, int nTimeoutMs, const std::atomic_bool* pStop, QString*) = 0; virtual void discardInput() {} };
struct AsmRobotProtocol { QByteArray head, tail = "\r\n", sep = ","; QString strMove = "MOVE{sep}{x}{sep}{y}{sep}{z}{sep}{rx}{sep}{ry}{sep}{rz}";
                          QString strGetPos = "GETPOS"; QString strAck = "OK", strDone = "DONE"; int nDecimals = 3; bool bPlus = false; int nFixedWidth = 0;
                          double dZ = 0, dRx = 180, dRy = 0; double dInPosMm = 0.005, dInPosDeg = 0.005; int nPollMs = 20; };
class AsmRobotDrive : public IAsmAxisDrive { /* axisCount 3：X / Y / Rz；moveAxes / readAxes */ };
class AsmRobotListener { /* 机器人请求 → AsmTriggerHub::fire(AsmRequest{a, AsmSource::Robot, p, n}) → 回「OK x y rz loops」/「NG err」；start / stop / quiesce / pollOnce */ };
class TextChannel final { /* start / stop / state；request(line, reply, timeout ≤ 2000 ms，不重发)；sendLine；takeLine（对端主动来的行） */ };
enum class AsmHandEyeSetup { Stationary, Moving, ScaraStationary, ScaraMoving };
// asmSolveHandEye：HALCON 手眼；运行时 plane + base_in_cam⁻¹ 在网格上拟等效 align::CalibInfo（仿 fitApproxAffineOnGrid），asmPixelToWorld 不改
```
### 任务切分（建议）
1. Q9-T1 机械手构型 + 仿真全链（`StageKind::Robot` / `RobotParam`；JSON `platform.type="ROBOT"`；迁移 `machine.robot`；向导放开「机械手」+ 仿真运动；看板 / 检查器 / 机台示意出机械手轴与范围；`AsmStepRig(…, StageParam{Robot})` 跑通「标定 → 全流程收敛 → 复检 → EWMA」+ 迁移往返用例）。
2. Q9-T2 文本协议核心（内存）：`AsmRobotTextCodec`、`IAsmLineIo`、`AsmRobotDrive`、`AsmMemoryLineIo`；到位、ACK、DONE 与轮询、超时、停止旗、乱码、不重发。
3. Q9-T3 04 文本通道 + 组合根 + 假机器人（`TextChannel`、`CommConfig` kind text、`RobotLineIo`、`AssemblyAssembler` Robot 分支、`FakeRobot` TCP；`AsmImageRig` 真 TCP 端到端：断线 / 迟到 / 静默）。
4. Q9-T4 机器人请求触发（`AsmRobotListener`；阶段板「机器人」按钮显示链路状态与最近请求；向导放开「机器人请求」；状态机用例 + UI 场景）。
5. Q9-T5 眼在手外手眼标定（2D）完善（每台相机一个标定基准位、按相机顺序走位、目标相机也能标；体检第 6 步反向验证 < 10 µm；真值场景恢复 H、B、φ）。
6. Q9-T6 工具坐标 / 法兰偏置 + 拾取 / 贴装模板（法兰 vs TCP 换算与输出口径（绝对位姿或相对示教偏置，D8）；拾取示教动作 S-PK-01 与拾取求解；pick / place 主干）。
7. Q9-T7 眼在手上（机械手平台放开 `AsmMount::Follow`；像素 → 基座按拍照时位姿换算；移动相机九点走位（BV 02 §2.3.10，修 D 转向）；场景加法兰相机；机台示意画随动视野；与 Q10 划界：Q9 只管装在机械手上的相机）。
8. Q9-T8（按现场）三维手眼（`AsmHandEye` 四种 setup；品牌位姿表示转换：ABB 四元数、KUKA ABC、Fanuc WPR、UR 旋转向量；合成真值用例）。
9. Q9-T9 收尾（译文、ADR（机械手作为构型、文本通道分层、手眼存储）、术语（手眼标定、眼在手外 / 眼在手上、TCP、法兰、法兰偏置、拾取示教）、裁定台账、闸门）。
### 主要风险
1. 没有实机怎么验收：自动化覆盖到「FakeRobot（TCP）+ 虚拟场景出图」图像级端到端；另做可单独运行的机器人仿真器（`10应用/评测` 或 `scripts/` 下）让真软件经真 TCP 连它演示；协议与时序用厂商虚拟控制器核（URSim 免费 Docker、ABB RobotStudio、Epson RC+、Yaskawa MotoSim、Fanuc ROBOGUIDE 收费）；品牌要用户点名（D12），机型（SCARA 还是六轴）、谁当服务端要提前问；实机演示排期；收发流水仿 D11 录下来回放做回归。
2. 手眼仿真真值：2D 用 `AsmVirtualScene` 的 `rc0`、`O0`、相机参数，加像素噪声、机械手重复性（±10–20 µm）、反向间隙，核 H、B、φ 与反向验证残差；3D 按 §6 第 4 条合成观测（注意 SCARA Z 歧义、SCARA 必须先标内参）。
3. 位姿约定：平台坐标左手系（X 右、Y 下、D 顺时针），机器人基座右手系；各品牌欧拉角顺序 / 四元数 / 旋转向量不同；HALCON 用米、Quartz 用毫米；每个品牌用固定数值向量钉住。
4. 通信约束：单次请求 ≤ 2 s、不重发，运动拆开做；机器人当客户端时只保留一个活动连接（新踢旧）；机器人程序重启会断链；停止旗停不了机器人，界面说清楚。
5. 标定平面高度：Mark 平面与作业面不同高时透视镜头有系统误差（同高治具、远心镜头或三维手眼）。
6. 范围边界：与 Q10（随动）、Q11（适配器框架）重叠，开工前在设计里划清；D13 把机器人控制器排成第二个适配器：Q9 交付，Q11 再泛化。
7. 迁移与老用例：Q8-R4 字段迁移与 §9 列的老用例同步改。
8. 安全：视觉侧做工作范围、单次限位、逆解核查，不自动重发运动；急停与安全回路归机器人控制器或 PLC。
