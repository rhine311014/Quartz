# Q10b 摸底：随动安装与眼在手上（2026-10-14）

> 只读子代理在工作树 `q10b-follow-mount` @4257991 上摸的底；凡标「推导」的是按代码推出的数学结论，不是代码里写着的事实。
> 路径缩写：内核 = `src/01视觉内核/`，装配 = `内核/装配/`，对位 = `内核/对位/`，应用 = `src/10应用/`，测试 = `src/tests/`，BV = `docs/reference/bettervision/`。
> 前一份 Q10 共用摸底 `2026-10-13-q10-code-survey.md`（C、D、G 节）。

## 1. 换算公式现状

- 主公式（对位/数学/AlignPixelToPlatform.h:6-11）：P = B − Z(s⊙(a−Q)) + H(u−m) [+c+e]，θ_P = θ_img + φ。
  B 基准 Mark 相对旋转中心的平台坐标；Z 清零规则 applyZeroRule（.cpp:66-80，XYD 原样）；s 轴向；a 拍照轴位；Q 标定基准轴位（pBenchOverride 可换，.cpp:97）；
  H 像素→平台 3×3；u 像点；m 基准像点；φ dImageToPlatformDeg（装配侧由 H 极分解求，AsmCalibCore.cpp:335-340）；c、e 相机运动项没实现（.h:11）；a 的 D 分量不参与（.h:9）；运行时不扣 H(0)；θ 不规范化。
- 实现：shiftedBench 算 B′ = B − Z(s⊙(a−Q))（.cpp:34-40），P = B′ + H(u−m)（.cpp:86-119）；逆变换 platformToImage 同一张清零表（.cpp:221-242）。
- P 的原点是拍照那一刻的旋转中心；机台系 = P + s⊙a = B + s⊙Q + H(u−m)，与 a 无关（装配/AsmMachine.h:5-9）。
- NotSupported：checkConvertSupported（.cpp:17-31）拒平台 ≠ XYD、eCam ≠ SepFix、全局二维码标定；imageToPlatformSlot 另拒畸变（:153-155）、相机分离走像素映射（:159-161）；objectPlatformPosForAlign 非 XYD 或非 SepFix 整体拒（:187-189）。
- CalibInfo（对位/数学/AlignTypes.h:344-364）：换算用 h、B、m、Q（含 D）、φ、bValid；存档 arrObjectImg[12]、vRefineOffset；导入保留 arrTargetImg、h1–h3、arrA、distortion 等；
  三个相机轴字段 arrCamA（K）、vCamAxisBench（Q^cam）、vCamAxisPlatformBench（Q^cax）只有 BV 导入与 JSON 往返读写，没有数学用（P6 原意）。
- CamPlatformType（AlignTypes.h:124-131）：Unknown、SepFix、SepX、SepXY、ShareX；没有 ShareXY / ShareXYD。装配侧从不设 eCam（AssemblyDef.cpp:491-523），恒 SepFix；一个装配工位只有一份 PlatformParam。

## 2. 装配侧用到拍照轴位 a / 假定相机固定的地方

- asmPixelToWorld（AsmPipeline.cpp:104-171）：对象按各自标定与 o.axis 换算；目标先按目标轴位换算再做轴修正 T′ = T − s⊙(A_obj − A_tar)（不分离、XYD、目标不随平台）；a0 取最后一个对象的轴位；全部点用工位级 in.plat；AsmPointIn 没有安装方式（AsmCompute.h:16-23）。
  推导：只随 XY 走时 −s⊙(a−Q) 项消掉（等价 Z=0）；随 D 转时 B+H(u−m) 还要乘 R(s_D·(a_d−Q_d))、θ 加同一角；目标轴修正本身仍成立。
- 输入组装（AsmStepCore.cpp:352-383）：轴位取每个 Mark 的 axis，标定 calibFor(相机, 用途)。
- capturePositions（AsmStepCore.cpp:65-191）：拍前读一次轴位、一拍共用；视觉不下发拍照位姿；端口按相机去重。
- 料（asmPartFrameOf，AsmStepCore.cpp:303-350；asmPartAbs，AsmPick.cpp:30-36）：imageToPlatform 再加 s⊙a，角度原样；拾取在绝对坐标里刚体运算；拍料轴位当实轴增量起点（AsmToolsPick.cpp:139-153,234）。随 D 转的项缺（即 BV ShareXYD 漏掉那一项）。
- 机台示意（AsmMachine.cpp）：pixelToMachine 按 a=0（:29-44）；视野与基准点按 a=0（:47-81）；Mark 不用 m.axis（:156）；只有旋转中心用 axisCurrent（:292-301）。
- 体检：bMarkMoves = (对象或标定点) && 固定（PrecisionWiring.cpp:222-227）；第 6 步要求它（PrecisionCheck.cpp:162-165），第 4/7/8 步不满足时报「…相机随动…」（:181-190）；各步数学假定 Mark 随平台走（PrecisionCheckJob.cpp:573-797）。
- 闭环（AsmToolsSteps.cpp:248-305）只重拍对象，目标沿用第一次；复检只拍对象（:442）。随动时「谁在图里会动」反过来。
- 标定存取：键「相机/object|target」（AsmCalibStore.cpp:303-309）；Q 三元含 D 已落盘（:80-82）；安装方式不在键、CalibInfo、附带信息里。
- 指纹：calibFingerprint（AsmRuntime.cpp:259-289）、partFingerprint（:397-424）不含安装方式——只改安装方式不重标，EWMA 偏置与示教不作废。
- 其它：AsmCompute.h:4 注释「只支持 XYD + 固定相机」；重放用胶囊 computeIn 重算（AsmReplay.cpp:341），没有安装方式。

## 3. 标定流程

- 走位 generateCalibMovePositions（AlignCalib.cpp:187-245）：基准、八邻点、D+、D−、回基准；相对清零 → 乘 s → 直线驱动换算 → 方向取反；ShareX 拒。装配侧 asmCalibWalkPlan（AsmCalibCore.cpp:256-269）；
  求精每次 +θr、−θr、回基准，XY 跟随 (I−R)·B_F（AlignCalib.h:129-135；AsmCalibCore.cpp:271-284）。每步：下发到位 → 等稳 → capturePositions（AsmToolsCalib.cpp:316-342），每台相机记像点与读回轴位（:355-408）。
  分组按基准位（AsmCalibCore.cpp:159-194；AsmToolsCalib.cpp:185-204）；单独基准位那组 Q 用第 0 步读回（:364-371）；先核够得着（:156-217）。
- 拟合：命令口径 calibrateNinePoint（AlignCalib.cpp:289-351）Δu 对不带符号的步长，B 由 m9(+Δθ)/m10(−Δθ) 两解平均，φ=0；读回口径 calibrateNinePointMeasured（:353-454）Δu 对 s⊙(a_k−a_0)，补 (R−I)B，D± 用读回转角扣平移残量（AsmCalibCore.cpp:46-54,309-327），Q = 第 0 步读回。
  口径：自动时机械手读回、其它命令（AsmCalibCore.cpp:113-119）。两种口径都按「Mark 随平台走」定符号——推导：相机随动时世界固定 Mark 在图里表现为 −Δ、−θ，H 整体变号，行列式不变（镜像判定不受影响），极分解的 φ 差 180°。
- 标定来源 asmCalibTargets（AsmCalibCore.cpp:131-157）：标定点优先，其次点号最小的对象，都没有报错。推导：随动时同载体的 Mark 在图里不动、不能当来源；能用的是世界里固定的 Mark（目标或料）。
- 存哪几份 asmCalibSaveRoles（:238-254）；存完作废目标 Mark、EWMA 归零、落盘（AsmToolsCalib.cpp:525-628）。文件 v2，每份 h、B、m、Q(x,y,d)、phi、valid、img、g、axes、residual、maxResidual、ts、position、size（AsmCalibStore.cpp:68-141）。
- 老版本：键不对（keyLooksRight）或版本号不认识 → 整份文件判坏、另存 .bad（:181-186,233-253）；一份里加新字段 → 静默忽略、下次存盘丢掉（老版本会把随动标定当固定用）。

## 4. 机械手平台（Q9a）

- 读回链：AsmRobotDrive::readAxes（X/Y/Rz，AsmRobotDrive.cpp:180）→ AsmStageMotion::currentAxis 正解（AsmStageMotion.cpp:67-83）→ 平台位姿 = sign⊙控制器位姿（AlignStage.cpp:468-472）。机械手轴向强制 +1、D 直接驱动、必须有运动输出（AssemblyDef.cpp:523,881-903）。
- 旋转中心 = 控制器当前工具的 TCP 轴线；工具坐标不做，B 吸收 TCP 与法兰之差（Q9b R3）；机台系 = 机器人基座系。
- 现在的标定是眼在手外：机械手把夹爪上的标定点带进固定相机视野，12 点 + 求精，读回拟合。
- 推导（眼在手上）：相机随 Rz 绕 TCP 转；换算乘 R(s_D·(a_d−Q_d)) 再加 s⊙a；标定来源换成世界固定的 Mark、走位符号反；工作范围核的是 TCP 不是视野；闭环 / 复检 / 体检里谁会动反过来；拍照位姿要由机器人自己走到（视觉只读当前位姿）。

## 5. 仿真

- 步进场景（测试/AsmTestSupport.h:103-272）：AsmSimCamera 只有 vCenterWorld、dScale、dRotDeg、图幅；worldToPixel 固定中心；trueCalib 里 B = c − rotCenter(q)；markPixel 只给对象用 a。
- 图像级（AsmSceneRenderer）：AsmSceneCamera.vCenter 固定；renderAt 只动对象；参考图与模板框按对好时相机固定画（:367-444）。
- autoCalib（AssemblyAssembler.cpp:130-168）按 trueCalib(相机, 0) 写；到位回调按虚拟位姿重画（:243-257）。
- 最少改动：相机结构加安装方式与法兰偏置；两个 worldToPixel 收 a（中心 = rotCenter(a) + R(s_D·a_d)·偏置，转角 = rot0 + s_D·a_d）；两个 trueCalib 出随动真值；renderAt / markPixel 传 a；参考图与模板框定一个拍照位姿；autoCalib 按随动真值。
  Q9 摸底给过字段草案 bOnFlange、vOffsetInFlange、dRotInFlange、trueHandEye（research/2026-10-12-q9-code-survey.md:133）。

## 6. 界面

- 向导：asmMountChoices 随动灰「随动安装在 Q10 提供」（AsmCreate.cpp:32-34,422-429）；向导页安装方式是工位级一排按钮，固定恒选、随动灰（AsmWizardPage.cpp:484-501），草稿里没有这个字段；向导位置表四列，无安装方式。
- 装配页位置表（AsmPositionTable.cpp）：每行「安装」下拉（第 5 列），随动灰「随动安装（相机装在运动轴上）在 Q10 做」（:185-196）；回读写 eMount（:236）；测试钩子 followSelectable / followTip（:512-522）。
- 钉住现状的用例：TestAsmUi.cpp:4726、TestAsmWizardModel.cpp:272-276、TestAsmDef.cpp:235-240、TestPrecisionWiring.cpp:152-157。

## 7. BV 的 ShareXY / ShareXYD

- PickCamPlatformType 0 SepFix、1 ShareXY、2 SepX、3 SepY、4 SepXY、5 ShareXYD；配置工具只开放 0/1/5（BV/07:271,301）。核心：轴走 +δ，相机跟着走，Mark 在图里 −δ（BV/02:395）。
- 走位：ShareXY = XY 段 10 点 + D 段 4 点（FCBS 分两次采）；ShareXYD = _XYD 12 点 + 方向取反（alignlib-03.md:107-109；process-04:337-344）。
- 拟合：平台向量是走位位移的相反数（「相机随轴动，视作物体反向动」，BV/02:397）；ShareXYD 在 XYD 平台上走普通 XYD 九点（B 由 D± 求），ShareXY 走 FCBS → SingleCamTarget（D 段单独求中心）。
- B=0 写死在 XY 平台拾取九点（坐标原点 = 标定时基准 Mark = s⊙Q），φ=0。
- 换算 P = B + O + H(u−m)：SepFix 时 O = s⊙Q_b，ShareXY / ShareXYD 时 O = s⊙a（加轴绝对位，全局坐标）。
- 「漏了随 D 转」：ShareXYD 与 ShareXY 用同一段代码（XAT:626-627），拍照时 D ≠ Q_d 相机坐标轴已转过 s_D·(a_d−Q_d)，应当 R(…)·(B+H(u−m))、角度也加这一角，BV 两样都没做。

## 8. 混用与历史数据

- 安装方式挂在位置上，标定按相机 / 用途存：一台相机一份对象、一份目标标定同时服务固定与随动位置；机台示意每台相机每用途一个视野；指纹不含安装方式；validate 现在一律拒随动兜底，没有「同一台相机安装方式一致」的检查。
- 历史 follow：读入接受、mount 总写盘；现在 validate 拒、build 失败（HeadlessRunner 退出码 4）；主干升级跳过（AsmTrunk.cpp:231）。解封后立刻按随动生效，旧标定被直接用、指纹不作废。follow 在界面上一直选不了，只可能来自手改 JSON 或用例。

## 改动落点清单

| 文件 | 函数 / 位置 | 现在假定 |
|---|---|---|
| 对位/数学/AlignTypes.h:124-131,305,344-364 | CamPlatformType、eCam、CalibInfo | 无 ShareXY/XYD；相机轴字段只存；安装方式不进标定 |
| 对位/数学/AlignPixelToPlatform.cpp | checkConvertSupported、shiftedBench、imageToPlatform、platformToImage | 只认 SepFix；减 s⊙(a−Q)；D 不参与 |
| 对位/数学/AlignCalib.cpp/.h | 走位生成、两种九点拟合、求精 | 按 Mark 随平台走定符号 |
| 装配/AsmTypes.h、AssemblyDef.h/.cpp | AsmMount、eMount、validate | 不分只随 XY / 也随 D；随动一律拒 |
| 装配/AsmCompute.h、AsmPipeline.cpp | AsmPointIn、asmPixelToWorld | 无安装方式；按固定换算 |
| 装配/AsmStepCore.cpp、AsmPick.cpp | capturePositions、asmPartFrameOf、computeInputOf、asmPartAbs | 一拍一个轴位；料只加 s⊙a |
| 装配/AsmMachine.cpp | pixelToMachine、addFov、buildMarks | a=0、视野固定 |
| 装配/AsmCalibCore.cpp、AsmToolsCalib.cpp、AsmCalibStore.cpp | 标定来源、拟合、存取 | 来源 = 随平台走的 Mark；键只认 object/target |
| 装配/AsmToolsSteps.cpp | 闭环、复检 | 只重拍对象 |
| 装配/AsmRuntime.cpp | calibFingerprint、partFingerprint | 不含安装方式 |
| 装配/AsmReplay.cpp | 重放 | computeIn 无安装方式 |
| 应用/PrecisionWiring.cpp；体检 | 适用性与各步 | Mark 随平台 |
| 测试/AsmTestSupport.h；装配/AsmSceneRenderer；应用/AssemblyAssembler.cpp | 仿真相机、autoCalib | 相机固定 |
| 装配/AsmCreate.cpp；界面 AsmWizardPage、AsmPositionTable | 选项、按钮、下拉 | 随动灰掉 |
