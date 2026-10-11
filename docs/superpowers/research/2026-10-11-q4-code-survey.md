# Q4 调研：平台运动学（UVW / 其它构型）的现状与落点

> 只读子代理 10-11 调研原文（工作树 q3-a-face，代码 = main e23f4cd + Q3；对位数学库与装配引擎 Q3 没动）。行号会随代码变，用前核对。

## A. 对位数学库

**A1 结论：** 15 个平台类型的枚举值都已定义，但有 6 个入口只放行 XYD；其余按类型分支的地方把 UVW 当 XYD 处理。仓库里没有任何 UVW 正逆解代码。

- 枚举取值（AlignTypes.h:103-120）：−1 未知，0 XYD，1 X1X2Y，2 XY1Y2，3 XY；4 YX1X2PD，5 YDPX1X2，6 DXY（BV 不支持）；7 XD，8 YD，9 XDPY，10 XDPY1，11 XYPD，12 X，13 Y，14 X1X2Y1Y2。
- 非 XYD 直接返回 NotSupported 的 6 处：AlignOutput.cpp:178（computeAlignOutputs）、AlignCalib.cpp:194 / :371（标定与求精走位）、AlignPixelToPlatform.cpp:19（像素↔平台）/ :187（objectPlatformPosForAlign）、AlignSolve.cpp:753（solveAlign）。
- UVW 落进 XYD 分支：AlignPixelToPlatform.cpp:56、:66-80、:301-324；AlignSolve.cpp:658、:715、:739、:897；AlignIterate.cpp:36-41、:209-215；AlignOffset.cpp:764。
- 明确收 UVW：isRefineApplicable（AlignCalib.cpp:356-360，X1X2Y1Y2 只在单位置标定时）。不含 UVW：运动版 O 的直线驱动换算（AlignOutput.cpp:14-17）。
- PlatformParam（AlignTypes.h:295-302）只有 eType、sign、eDDrive、eDLine、dRotationLength、eCam；没有连接点、滑块、每轴 σ、轴数。
- 穷举 AlignStatus 的 switch：AsmCalibCore.cpp:27-34、AsmPipeline.cpp:26-33、BvLink.cpp:52、AlignEngineCalib.cpp:31-39（追加状态码要一并补）。

**A2 结论：** A = a0 + s⊙平台偏差，算出来就是绝对轴位，直接下发。UVW 的逆解应插在 A 算出之后、下发或回 PLC 之前，与 BV 在通讯层做逆解一致（02-对位算法库与标定数学.md:830）。

- OutputContext（AlignOutput.h:71-76）：plat、reverse、axisBase（a0）、vFitOffset。P / C / O / A 见 AlignOutput.cpp:78-169；乘 s：P/C/O 在 AlignPixelToPlatform.cpp:52-60，A 在 AlignOutput.cpp:94-96。
- a0：BV 引擎用 absoluteBaseAxisIndex（AlignOutput.cpp:46-72）；装配取最后一个对象的拍照轴位（AsmPipeline.cpp:165、:44-49）。
- isAxisMoveOverRun（AlignOutput.cpp:205-217）：判 C，有符号、严格不等；Uvwr 模式恒不超限；NaN 判超限。
- 轴结构只有 Axis3（AlignTypes.h:70-74），没有 4 轴结构。

**A3 结论：** 两个走位生成器都直接把 XYD 轴位当载荷下发。generateCalibMovePositions（AlignCalib.cpp:187-245）：基准 + s⊙步长、D 轴经 lineDriveDelta、再过取反开关、可差分成相对量；ShareX 拒（:198）。generateRefineMovePositions（:363-409）同理。calibrateNinePoint 把原始轴位存成 Q（:335）。

**A4 结论：** 当前轴位只用来按 XY 平移基准点（B' = B − Z(s⊙(a−Q))，D 不参与，AlignPixelToPlatform.cpp:34-40、:97-98），所以 UVW 必须先正解；a 与 Q 必须是同一空间的虚拟位姿。

## B. BV 参考文档

**B1 结论：** BV 的逻辑平台恒为 XYD，UVW 是物理上的「中间平台」，只在通讯层做换算。

- 类型与能力表：02:161-174。中间平台只实现 XYD、XY1Y2、X1X2Y、X1X2Y1Y2（07-配置数据模型与持久化.md:253、299）。
- UVW 参数：SliderType 0 固定滑块（缺省，未知值也按它）/ 1 移动滑块；每轴方向 σ = ±1；连接点 mm、相对旋转中心、按 Y 向上解释不翻转；四轴另有 RelativeOffset（缺省 FALSE）。
- 缺省连接点（02:854）：X1X2Y：X1(67.5,−57)、X2(67.5,57)、Y(−57,67.5)；XY1Y2：Y1(−78.5,79)、Y2(78.5,79)、X(70,−78.5)；X1X2Y1Y2：X1(67.5,−57)、X2(−67.5,57)、Y1(57,67.5)、Y2(−57,−67.5)。
- σ 缺省文档没写，测试向量全按 +1；UVW 面板上 Y「向下」存 −1，与 XYD 相反（ui-platform-02.md:400-409）。

**B2 公式与协议**

- 方向约定（02:833-836）：x = X0，y = −Y0，θ = −D0·π̃/180，π̃ = 3.14159265。逆解末尾乘 σ，正解开头乘 σ。
- 逆解（02:840-845）：移动滑块 u = (c−1)ax − s·ay + x，w = s·ax + (c−1)ay + y；固定滑块 u = k·ax − t·ay + t·y + x，w = t·ax + k·ay − t·x + y（k = secθ − 1）。
- 正解（02:847-852）：两根同向轴之差解一元二次，取绝对值小的根；|B|≈0 走退化分支；**判别式 < 0 时 BV 直接 return、不写输出**；XY1Y2 角色对调；X1X2Y1Y2 的 Y2 不参与。
- 轴增量：IK(P_end) − IK(P_end − O)，不能对偏差直接逆解（02:856）。
- 标定走位：UVW 生成器给 12 个虚拟 XYD 绝对位、不做相对量（02:262）；开了相对量时流程层把上一点作为 pPre、由通讯层两次逆解求差；X1X2Y1Y2 在第 9、10 点先回第 0 点再走（process-vsXYDVisionAlign-02.md:91-92）。
- PLC 写轴值（05-PLC通信协议与寄存器.md:524-530）：B+64/66/68、第 4 轴 B+70；单字模式从 B+26 起、第 4 轴 B+32；顺序 X1X2Y = [X1,X2,Y]、XY1Y2 = [X,Y1,Y2]、X1X2Y1Y2 = [X1,X2,Y1,Y2]；X 类轴用 X 指数、Y 类轴用 Y 指数整数化；四轴非相对模式时 Y2 用镜像式 ∓2ΔY0 − ΔY1。
- PLC 读当前轴：B+14/16/18、第 4 轴 B+20，读回后正解；只收 3 个值，四轴的 Y2 置 0。

**B3 缺陷清单相关条目**（10-复刻规格与缺陷清单.md）：S-OUT-07（:231）UVW 正逆解与增量 ±1e-6；S-PF-02（:458）方向约定与测试向量；X-05（:500）θ = ±90° 发散，【修】拒发；X-06（:501）正解判别式 < 0 静默不写，【修】报错；QZ-03（:727）两类统一报错、拒发、记日志；X-50（:548）UVWR 超限管控永不超限，照抄；C-15（:133）UVW 标定相对量两次逆解求差；QF-03（:695）两处 DCType 方向相反、θ 符号待真机核对；S-PIX-02（:185）、S-ITR-01（:239）、S-CAL-08（:168）UVW 与 XYD 同处理；S-LOG-03（:431）CSV 里 UVW 列恒为 0。

**B4 测试向量**（σ 全 +1、缺省连接点、标准方向输入；02:858-869，带 * 的出自 alignlib-02.md:157-160）：

| 构型 | 滑块 | 输入 | 输出 |
|---|---|---|---|
| X1X2Y | 固定 | (1.2,−0.7,0.3) | X1 0.898806，X2 1.495714，Y 1.005663 |
| X1X2Y | 固定 | (0,0,1) | −0.984657，1.005221，1.005221 |
| X1X2Y | 两种 | (0,1,0) | 0，0，−1 |
| X1X2Y | 移动 | (1.2,−0.7,0.3) | 0.900625，1.497525，0.997525 |
| X1X2Y* | 移动 | (0,0,1) | −1.005068，0.984507，0.984507 |
| XY1Y2 | 固定 | (1.2,−0.7,0.3) | Y1 1.118395，Y2 0.296337，X 0.786266 |
| XY1Y2* | 固定 | (0,0,1) | 1.382257，−1.358189，−1.359560 |
| XY1Y2* | 移动 | (1.2,−0.7,0.3) | 1.109940，0.287894，0.788017 |
| XY1Y2 | 移动 | (0,0,1) | 1.357982，−1.382046，−1.380675 |

增量例：X1X2Y 固定滑块，P_end = (1.2,−0.7,0.3)、Δ = (0.1,0.05,0.2) → ΔX1 = −0.100504、ΔX2 = 0.297436、ΔY = 0.154156。（10-11 主会话用 Python 原型逐组复算，全部吻合。）

## C. 装配侧

- **C1** 「平台只认 XYD」卡在 fromJson（AssemblyDef.cpp:232-243，type 不是 "XYD" 读入即拒 :237-239；toJson 写死 "XYD" :294；validate 只查轴向 ±1 :409-414）。
- **C2** IAsmMotion（AsmMotion.h:10-17）三轴绝对位：moveAbsolute 阻塞到位、currentAxis；单位 mm / mm / °。仿真平台（AsmSimStage.cpp:42-78）每轴 axis += gain·(target − axis)，走到率 (0, 1.5]（AssemblyDef.cpp:440），到位回调重画场景。PLC 四相握手（AsmPlcMotion.cpp:44-112）：先等到位清 0 → 写目标 B+40..45 → 请求 B+46 → 等到位 B+47 → 请求 0 → 等清 0；编码 ×1000、int32、低字在前（AsmPlcCodec.cpp:9-71）；当前轴读 B+4..9；地址表 kSpan = 48（AsmPlcCodec.h:12-33）。
- **C3** asmPixelToWorld 拒非 XYD（AsmPipeline.cpp:111-114），目标轴修正与求解三处写死 XYD（:148、:259、:264、:275）；A 由 asmJudge / asmMotionOut 调 computeAlignOutputs（:291、:303）；运动输出字段 axisX/Y/D = A、moveX/Y/D = O、incX/Y/D = A − a0（AsmReplay.cpp:160-169）；闭环每轮拍对象 → 计算 → 判精度 → 判超限 → moveAbsolute(A)（AsmToolsSteps.cpp:204-269）；PLC「计算」回复把 A 写到 B+20（AsmTriggerHub.cpp:206；AsmPlcPoller.cpp:96-115）；拍照轴位调 currentAxis、失败则拍照失败（AsmStepCore.cpp:57-64）。
- **C4** 标定三节点（AsmTrunk.h:36-40）：基准取 currentAxis（AsmToolsCalib.cpp:141-144），走位用缺省 CalibMoveOption（绝对量，AsmCalibCore.cpp:106）、逐点 moveAbsolute（AsmToolsCalib.cpp:202、226-233），求精逐相机 3 步（:235-252）；Q 存原始轴位（AsmCalibCore.cpp:139）。
- **C5** 向导：平台选项 xyd 可选、uvw 灰（Q4）、robot 灰（Q9）（AsmCreate.cpp:223-232）；向导模型只有 setSign（AsmWizardModel.cpp:121-130）；页面只有 xyd 与三颗轴向按钮（AsmWizardPage.cpp:217-248）；审计 / 合并 / 比较只处理轴向（AsmCreate.cpp:48-61、176-183、205-208）。
- **C6** 虚拟场景按 XYD：旋转中心 = rc0 + s⊙(aX,aY)，对象转 sD·aD；trueCalib 同（AsmSceneRenderer.cpp:226-263）；用例世界模型相同（AsmTestSupport.h:99-184）。

## D. 用例锚点

- 「非 XYD 被拒」要翻的：TestAsmDef:150-162、TestAsmCreate:227-230、TestAsmWizardModel:271-274、TestAsmDashboardRows:151-154、TestAsmPipeline:234-237、TestAsmCompute:103。
- XYD 回归锚点：TestAsmVsAlignEngine:117（四个量逐位相同）。
- 夹具：AsmTestSupport.h 内存寄存器（:35）、XYD 世界模型（:111）、场景端口（:187）、AsmStepRig（:269）。

## E. 界面

- 对位设置页 platform / midPlatform 两个类型下拉（15 项，提示只支持 XYD），无 UVW 专用字段（AlignFieldSpec.cpp:144-170、247-248）。BV 导入：中间平台非 0 记不支持（BvImportSystem.cpp:101-104），UVW 的 Plat*Info 原样存 midPlatformExtra（BvImportWorkstation.cpp:489-503），装配期拒（AlignConfig.cpp:597-604）。
- 装配：向导第 1 步（AsmWizardPage.cpp:217-248）；看板非 XYθ 时写「UVW 在 Q4」（AsmDashboardRows.cpp:82-86）。

## 落点建议（调研员原话摘要）

1. 正逆解放数学库新文件，纯 C++、返回 AlignStatus，π̃ = 3.14159265；PlatformParam 只追加字段。
2. 架构照 BV：计算链、标定、a0、Q 留在虚拟 XYD；装配侧加 IAsmMotion 的装饰器（currentAxis 正解、moveAbsolute 逆解，两处都校验奇点与允许转角）。
3. 最容易错的：两层符号（A 已乘 s，逆解又按标准方向解释 → UVW 时虚拟 s 固定 +1、物理方向全放 σ）；增量不能对偏差直接逆解（incX/Y/D 与看板「A − 当前」在 UVW 下只是虚拟位姿差）；第 4 轴硬塞会盖掉 B+10 / B+26 / B+46；静默失败（判别式 < 0、θ → ±90°、读轴失败当 0）；标定 Q 与走位必须是虚拟位姿、UVW 要禁直线驱动；XYD 路径保持 TestAsmVsAlignEngine 逐位不变。
