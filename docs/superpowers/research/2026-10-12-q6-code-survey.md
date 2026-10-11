# Q6 精度体检：代码摸底（2026-10-12）

> 两轮只读子代理勘察的报告原文（行号以 worktree-q5-easytouch 分支尖为准；Q6 分支从 f650ebe 开，同一份代码）。
> 第一轮（03:15）：九步各自能复用什么、要新写什么；第二轮（05:20）：不发布的运行路径、走位、标定校验、调机子页、拟合残差、导出的细节与三大风险。
> 设计取舍见 `docs/superpowers/specs/2026-10-12-quartz-q6-precision-check-design.md`。

## 第一轮

根目录 R=E:\DevelopmentTools\Quartz\.claude\worktrees\q5-easytouch\src\（下文路径都接在 R 后面）

**1 成像质量 / 金标**
- 已有：06检测工具\30成像质量\ImageQualityTool.cpp（类型 ImageQuality）。outputFields 在 L51-58，输出 clipHigh / clipLow / sharpness（Tenengrad 除以均值²，L29）/ contrast / mean / deviation。第 1 步要的灰度、清晰度可以直接用。
- 缺：边缘梯度宽度、梯度峰值没有现成算法。卡尺和拟合直线只有打开「幅值曲线」才出 profile / edgeAmp（03卡尺\CaliperTool.cpp L35-44，12拟合直线\FitLineTool.cpp L51-54），可以在这上面新写。29差分比对是方差模型，不是指标比对。
- 金标巡检：只放了一个灰按钮。09界面\装配\AsmDashboard.cpp L197-204 里 m_pBtnGolden / m_pBtnDiag 都是 setEnabled(false)，没接槽、没有金样存取、也没有比对逻辑。tests\TestAsmUi.cpp L1740-1741 断言这两个键是灰的，Q6 要一起改。

**2 统计**
- 09界面\统计\SpcMath.h：computeLimits（L30，σ̂=MR̄/d₂）、computeCapability（L59，Cpk，样本 σ 分母 n−1）。纯算术，但编在界面库里。
- 07适配层\ImageSetStats.h 的 imageSetStats：按检查项给 n / 均值 / 总体 σ，配合 BatchRunner 用。
- 10应用\评测\EvalReport.cpp：L20 popStdDevOf、L125 的 3σ，都是文件内私有函数。
- 结论：「50 张 3σ」能算，建议抽一个纯函数。SpcStore 吃的是生产记录，不要混用。

**3 拟合残差**
- 找圆只有 roundness、拟合直线只有 straightness（都是最小包容带宽度），卡尺没有残差字段。三者都不出 RMS，FitLineParams.cpp L89 注明是有意不用 RMS。
- 有 RMS 的地方：27轮廓缺陷的 fitResidual（ContourDefectTool.cpp L85）；00公共\BvCaliper.h L376 的 dRms 已经算出来，但 48粗定位节点没有输出它。

**4 标定**
- 01视觉内核\CalibSolver.h：solvePlate（L151）报告里有 dHalconErrorPx（L74），只写进 note，不落盘；residual（参考姿态回算的 RMS，px 和 mm）落进 calib.json（CalibTable.cpp L721）；holdoutValidate（L158，实现 CalibSolver.cpp L558-664）做的正是「固定内参、新图找板、算 RMS」，可抽出来拿现有 calib.json 验一张满视野点阵板；verifyKnownLength（L162）用已知长度做实物校验。
- 像素转 mm：CalibTable.h 的 CalibResidual（L45）、residual()（L139）；九点标定的逐点残差在 CalibPointSession。
- 装配：01视觉内核\装配\AsmCalibStore.h 的 AsmCalibExtra（L21）存 vecResidual / dMaxResidual（mm），用 extraFor（L48）取；这个残差来自 AsmCalibCore.cpp L167-187，是九点拟合的样本内残差，不是反向验证；旋转中心 B = CalibInfo.vBenchPlatform（对位\数学\AlignTypes.h L344）；评价表是 CalibEvaluation（AlignCalib.h L167）；手眼标定：没有，向导里灰着写 Q9（AsmWizardModel.cpp L427）。

**5 运动与走位**
- 装配\AsmMotion.h：IAsmMotion::moveAbsolute / currentAxis 管虚拟 XYD 位姿；IAsmAxisDrive::moveAxes 管实轴。实现有 AsmSimStage、AsmPlcMotion、AsmStageMotion（UVW）。没有增量接口，走增量要 currentAxis 加 Δ 再 moveAbsolute。
- 运行时取服务：AsmRuntime.h 的 motion()（L56）、positionPort()（L54）。
- 标定走位 AsmToolsCalib.cpp L205-241：moveAbsolute → waitSettle（L34）→ capturePositions（AsmStepCore.h L33）。只在生产轮里跑，由 AsmTriggerHub::fire(Calibrate) 触发。第 4/7/8 步可照这个模式写；capturePositions 本身不检查是不是生产轮，可在工作线程里直接调；asmCalibWalkPlan / asmCalibRefinePlan（AsmCalibCore.h L71/74）、homographyMaxError 能复用。

**6 调机态页面**
- 09界面\运行画面\RunWindow 的 m_nSetupPage 三页：0 工作台、1 模板制作（setTemplatePage，RunWindow.cpp L1169）、2 新建装配工位（setAsmWizardPage，L1192）。加第 3 页改 setSetupPage（L1306）和 setupCoverPage（L1253）。
- 顶栏 TopBar.cpp L232-252 只有「工作台 | 模板制作」两段，setSetupPage（L510）只认 0/1。向导入口在编辑器顶栏（RunWindow.cpp L1221）。
- 组合根接法参照 10应用\main.cpp L1930-1932。A 面按钮跳 B 面可照 openAsmTraceRun（L3355）。

**7 报告导出**
- CSV：10应用\存储\RecordExport.h（带 BOM，csvField）；EvalReport 能出 CSV / Markdown / JSON；07适配层\DiagBundle 出目录加 zip。仓库里没有 PDF / HTML，也没用过 QTextDocument / QPdfWriter。

**8 取帧**
- RunWindow::latestFrame（RunWindow.cpp L2308）：节流后的最近一帧，可能为空，只够取单张。
- 连拍：StationRunner::requestRun（01视觉内核\StationRunner.h L190），保证拿请求之后的第一帧，并回传 lstCaptureNodes 的标量；工位运行器从 SolutionAssembler::runner（L93）取。装配工位用 positionPort()->snapAndSearch（对位\引擎\IPositionPort.h L139），PosResult 里有 dX / dY / dAngleDeg。
- 离线：LocalFlowRunner（试跑）、BatchRunner（图集批跑）。

**Q6 落地建议**
- 直接复用：ImageQuality；SpcMath / ImageSetStats；requestRun / snapAndSearch；留出法核心；标定走位的 step 模式和 homographyMaxError；RunWindow 子页机制；csvField。
- 要新写：金样存取 + 一个共用的比对纯函数（A 面金标巡检同调）；边缘梯度宽度 / 梯度峰值；各拟合工具的 RMS 字段；单图标定板验证；手眼反向验证、拟合圆求偏心、±20 µm 步进的线性度和死区；可中止的诊断执行器；精度体检页和顶栏第三段；报告先出 CSV / Markdown（PDF 要新引 PrintSupport）。
- 风险：
  1. requestRun 跑完照常发布（StationRunner.h L189），连拍 50 张会进记录库、SPC、计数，还会打 IO 结果脉冲。RunRecord 里没有「诊断」标记。
  2. 绕开中枢自己走位，会和 PLC 触发并发；中枢只有 busy()，没有占用接口。改成新增 AsmAction 又要改 AsmTrunk 主干生成，老方案得重新生成。
  3. UVW 平台的线性度和死区应按实轴测，用虚拟 XYD 测会把正逆解的误差混进来。
  4. HALCON 重投影误差不落盘；标定没有平台指纹、没有过期标记（Q4 裁定 B-12 已指派给 Q6）。
  5. 第 9 步手工录入需要新的存储和审计。

## 第二轮

路径前缀 `E:\DevelopmentTools\Quartz\.claude\worktrees\q5-easytouch\src\`，下文省略为 `src\`。

## 三个最大的风险和阻塞点
1. **没有“只跑、不发布”的运行路径。** `StationRunner::requestRun` 先回复再照常 `publish`（src\01视觉内核\StationRunner.h:189；.cpp:528-534）。`RunRequest`（.h:81-90）和 `RunRecord`（RunRecord.h:14-34）都没有诊断标志。发布后依次发生：
   - 落库和存图；
   - 向 PLC 打 OK/NG IO 脉冲（src\10应用\SolutionAssembler.cpp:1207-1218）；
   - 经界面桥送到 SPC、报警、塔灯、历史和模板失败计数（src\10应用\main.cpp:653-707）；
   - 流程里的通信节点照常真发。

   装配侧还有两处副作用：“拍目标/拍对象”会改写引擎变量（装配\AsmStepCore.h:26-28）；“全流程/复检”的结果会进入 A 面残差环（AsmTriggerHub.cpp:301-302）。
   - 后果：步骤 1、2（50 连拍）、3 和金标巡检都会污染 SPC/Cpk，还会给 PLC 打 50 个脉冲。
   - 另外，连续触发和硬触发工位直接被拒（StationRunner.cpp:664-667），多帧采集工位也被拒（:669-672）。
   - 解决方向二选一：
     - 给 `RunRequest` 和 `RunRecord` 尾部追加诊断标志（宿主内部结构，不涉及 ABI），再在 `wrapPublisher`/界面桥处过滤；
     - 或者改走现成的不发布执行器 `LocalFlowRunner`（src\07适配层\LocalFlowRunner.h:99-108，通信写入会被 TrialCommAccess 拦下，:45-46）。但这样需要另造一个取帧口：软触发工位在没人等帧时会直接丢帧（StationRunner.cpp:375）。

2. **步骤 7（旋转中心偏心）和 8（±20 µm）只能放进装配主干。** 装配工步只在生产轮次里执行（装配\AsmToolsSteps.cpp:62-73）。动作之间的互斥只靠中枢的忙标志（AsmTriggerHub.cpp:78-82），没有对外“借用”接口；外部线程直接调 `motion()->moveAbsolute` 会和 PLC 命令并发走位。
   - 新增一个动作牵涉面很大（见第 5 节）；PLC 命令字 7 会被自动接受（AsmPlcPoller.cpp:182-183）；主干自动升级会让所有方案置脏。
   - 物理限制：标定转角默认只有 0.5°（AsmToolsCalib.cpp:84-85），±10° 很容易把 Mark 转出视野，或超出 UVW 平台允许的转角（逆解预检在 :149-164）。
   - 运动种类为 None 的工位根本没有运动能力（装配\AssemblyDef.h:42）。

3. **金样、单图重投影和 UI 入口都不存在。**
   - 全库没有任何金样存储或比对逻辑。
   - `holdoutValidate` 每次都要用至少 3 张图重解内参，不能“用文件里的内参 + 1 张新板图”。
   - 装配标定是九点 H，不用标定板，所以步骤 5 只对 Plate 模式的检测工位有意义。
   - 步骤 6 的逐点残差只有 v2 标定文件才有；Q1 旧标定读不到这部分，而且只存了最大值，没存 RMS。
   - 纯检测 A 面没有任何单次触发或金标按钮；RunWindow 不持有运行器（RunWindow.h:88-89）。需要在 main.cpp 新开钩子，并处理工位重建时的安全（SolutionAssembler.h:191-200）。

## 1. 单次触发与连拍
- 调用链：AsmDashboard::onSingleTrigger（装配\AsmDashboard.cpp:508-521）→ asmSingleTriggerAction（AsmDashboardRows.cpp:209-217：有闭环段发“全流程”，否则发“计算”）→ fnFire（main.cpp:1673-1682）→ AsmTriggerHub::fire（AsmTriggerHub.cpp:59-115：校验动作 → 抢忙标志 → 用临时参数改“动作”节点的 action/source → 回传全部非门工步 → 超时 2000 ms）→ requestRun（StationRunner.cpp:659 起）→ 工位线程 runOne（:410-535：应用临时参数 → 跑流程 → 恢复参数 → 一轮结束钩子 → 回复 → 发布）。
- 拍照工步经位置端口对每个位置工位各发一次 requestRun，位置工位的记录同样会发布。中枢的 PLC 轮询只回写自己发起的那个请求号（AsmPlcPoller.cpp:65、217），手动触发不回写 PLC。
- 诊断模式：不存在。“试跑”只指编辑器本地执行；“重放”（AssemblyHooks.h 的 fnReplay）不拍照，用上次的输入。
- UI 连拍 N 次：可以，但必须串行；上一次还没取到帧时再发会被拒（StationRunner.h:183-185）。读结果：设 lstCaptureNodes={"Mark"}，回复里取 scalars["Mark.x"] / ["Mark.y"]（.h:85、106）。回调在工位线程上（.h:111-114），要队列连接投回界面线程、不能阻塞。UI 只持有 Solution& / ToolRegistry& 和若干回调（RunWindow.h:465-466）；assembler.runner(name)（SolutionAssembler.h:93）每次 build() 换新对象，要挂拆工位钩子（:197-200）。位置工位约定由引擎独占触发（SolutionAssembler.h:181），UI 绕开中枢直接发请求会和 PLC 动作撞车。

## 2. 金样与成像质量
- ImageQualityTool：输出 clipHigh%、clipLow%、sharpness、contrast、mean、deviation、ok、items、overlay（30成像质量\ImageQualityTool.cpp:51-58）。参数（ImageQualityParams.cpp:10-64）：形状与三套 ROI（跟随基准）；highLevel 250、lowLevel 5、contrastPercent 5、imageFrom；sharpMetric tenengrad / variance；四个判定限（±1e9 不限）。算法：ROI 与图幅求交后取均值与 σ；削顶 / 压黑占比先缩域再阈值；对比度按百分位取 MinMaxGray、极差除以均值；清晰度 Tenengrad = 1000·E[|∇I|²]/均值²（:29-48）或 1000·σ²/均值²（:113-116）；每帧先把输出写成 NaN（:63-68）。
- 金样 / 金标 / golden：只命中 AsmDashboard、BV 报文回放测试 TestBvGolden.cpp、模板参考图注释，没有存储也没有比对。
- 按钮：AsmDashboard.cpp:197-202 建了“金标巡检”“精度体检”两颗，禁用、提示“Q6 提供”、没接槽；访问器 :623-626。TestAsmUi.cpp:1751-1752 断言两颗灰、提示含 "Q6"；同场景断言窗口宽 ≤ 1600（:1720）。
- 纯检测 A 面：没有等价按钮；布局控件的动作只有启停、下一帧、确认报警（运行画面\BoundLookup.h:42）；顶栏“下一帧”只是显示闸，不触发相机。

## 3. 调机子页
- RunWindow：m_nSetupPage 取 0/1/2（RunWindow.h:511）；setTemplatePage（.cpp:1169-1189）、setAsmWizardPage（1192-1219，入口在编辑器顶栏「＋新建装配工位」1227-1231）；setupCoverPage（1253-1257）、setSetupPage（1306-1315）；placeSetupLayout 摘挂覆盖页（1879-1903）；三处强制回第 0 页：1072、1237、3363。
- TopBar：两颗可按下按钮（TopBar.cpp:232-252）；setSetupPage 只认 0/1（510-516）；syncSetupPageButtons 按“调机态且有模板页”显隐（518-534）；注释警告多一颗按钮会撑宽窗口（523-524）。
- 加第 4 页要改：TopBar 新按钮 / setSetupPage / syncSetupPageButtons / 可用性 setter；RunWindow.h 新 QPointer 成员与 setDiagPage；RunWindow.cpp setDiagPage（照 1169）、setupCoverPage、setSetupPage 页号钳位、1879 摘除列表、权限回退（照 1233-1238）；A 面跳转照 openAsmTraceRun（3355-3369）。
- main.cpp 交页：模板页 TemplatePageController + new TemplatePage → setTemplatePage（796-797）；向导页 new AsmWizardPage → setHooks → setAsmWizardPage（1937-1939）；相关钩子在 1670-1818，经 s_pAsmAsm / assembler 现取。

## 4. 标定校验
- solvePlate(const CalibPlateInput&, CalibTable*) → CalibSolveReport（CalibSolver.h:151；.cpp:288）。holdoutValidate(const CalibPlateInput&, int nTrainPoses) → CalibHoldoutResult（.h:112-123、158）：前 nTrainPoses 张重解内参，其余固定内参、VectorToPose 解位姿后算误差（.cpp:538-671）；不能直接「单张新图 + 已有内参」，但 .cpp:558-656 可抽成新函数；误差相对板自身平面，衡量内参与畸变，不是生产外参。verifyKnownLength(const ICalibView&, r1, c1, r2, c2, nominal) 纯函数（.cpp:512-536）。都是无状态静态 HALCON 函数，可放工作线程；标定向导现在 UI 线程同步调（标定页\CalibWizard.cpp:450-453）。
- 检测工位标定：recipes\<工位>.calib.json（CalibWizardLogic.h:49），StationRunner 构造时载入、之后只读（StationRunner.h:177-180）；CalibResidual{nCount, dRmsPx, dMaxPx, dRmsMm, dMaxMm}（CalibTable.h:45-52）随标定落盘（:148）。
- 装配标定：recipes\assembly\<工位>\calib.json，键「相机/用途」（AsmCalibStore.h:3-6、42-50）；AsmCalibExtra{vecAxes, vecResidual(mm), dMaxResidual, nTsMs, strPosition}（:21-27），JSON 写法 AsmCalibStore.cpp:107-131；读法：运行时 calib()，或照 main.cpp:1884-1911 读盘。

## 5. 装配运动
- 接口：IAsmMotion::moveAbsolute 阻塞到位、currentAxis 读轴位；IAsmAxisDrive 实轴驱动（装配\AsmMotion.h:15-34）；PLC 实现四相握手（AsmPlcMotion.h:2-6）；AsmRuntime::motion() / positionPort()（AsmRuntime.h:53-56）装配期设定、之后只读。
- 从 UI 够不到：只有组合根的 s_pAsmAsm（main.cpp:161、556）经 runtime() / hub()（AssemblyAssembler.h:52-54）。
- 标定走位编排 AsmCalibWalkTool::run（AsmToolsCalib.cpp:117-280）：读当前轴位作基准（:143）→ 12 点走位计划（:162）→ 每步 moveAbsolute（:221）→ waitSettle（:227，定义 34-42）→ capturePositions(..., AsmShot::Calib, ...)（:233）→ 求精（:254-273）。触发 fire(AsmRequest{Calibrate, Manual, -1, 0})（main.cpp:1878）。偏心计算：旋转中心公式现成 calcBenchMarkPlatformPos（对位\数学\AlignCalib.h:68-74）。
- 动作枚举 1–6，只许尾部追加（AsmTypes.h:9-17）。新增 Diagnose=7 要改：AsmTypes.cpp:10-16、79；AsmToolsAction.cpp:23、41-43；AsmTrunk.h:36-66；AsmTrunk.cpp:51-70、133-185、216；AsmToolRegistry.cpp:26 附近；AsmStageBoard.cpp:320-321；译文；测试 TestAsmDef.cpp:401（断言 7 非法）、TestAsmTrunk.cpp:522。旧方案主干会自动升级并置脏（AsmTrunk.h:92-94）。AsmPipeline 只管计算段，走位不经过它。
- snapAndSearch（对位\引擎\IPositionPort.h:139-140）：不受生产轮次限制，只有拆工位门（AssemblerPositionPort.h:22-29）；阻塞、不能在 UI 线程调（IPositionPort.h:17-20）；返回每个位置的 PosResult（取图结局、定位成功否、像素 x/y、角度、分数、辅助点、图幅、帧时刻、错误号，:99-115）；每次调用同样让位置工位发布记录，且不占中枢忙标志。

## 6. 拟合残差
- 卡尺：只有单边 / 边对量测值，没有拟合残差（03卡尺\CaliperTool.cpp:35-44）。
- 拟合直线：straightness（px）（12拟合直线\FitLineTool.cpp:38-55），用内点 used_edges 的带符号法向距离 max−min（:236-266）；:259-264 同一循环累加 d² 即得 RMS。
- 找圆：roundness（04找圆\FindCircleTool.cpp:12-15），但用的是全部量测点含外点（:104-120）；RMS 同一循环可算，建议顺便改内点。
- 卡尺阵列：已有 stdDev（26卡尺阵列\CaliperArrayTool.cpp:36-45、132-153）。
- 加输出字段：不改结构布局，不升 kAbiVersion（abi\ToolPluginAbi.h:13-22）；插件版本号不参与比对（:61）。要过 TestFieldDecl.cpp:47 起、TestToolCatalog.cpp:37-40、TestI18n.cpp:85-104（tools_en.ts 必须全有译文）。

## 7. 统计与导出
- SpcMath：09界面\统计\SpcMath.h:30 computeLimits、:59-60 computeCapability（Cp/Cpk 组内 σ，Pp/Ppk 整体 s），属 quartz_ui（09界面\CMakeLists.txt:393-395）。ImageSetStats：07适配层\ImageSetStats.h:13-36，编进 quartz_ui（09界面\CMakeLists.txt:129）。
- EvalReport（10应用\评测\EvalReport.h:58-72：3σ 汇总、CSV、Markdown、JSON）与 RecordExport（10应用\存储\RecordExport.h:12-16：按日期导出 CSV、csvField）都编进 quartz 可执行文件（10应用\CMakeLists.txt:70-83），界面库用不了，要下沉或另写。
- 数据目录：Paths::recipes() = <root>\recipes（00工程底座\Paths.h:17）；惯例 recipes\<工位>.calib.json、recipes\assembly\<工位>\、recipes\assets\<工位>\、logs\audit.log。体检数据建议放 recipes\assembly\<工位>\diag\ 或 recipes\assets\<工位>\golden\。
