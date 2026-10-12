# Q9c「拾取 / 贴装」只读调研（子代理报告原文，worktree-q9b-handeye @ f90fdbf，2026-10-13 01:45）

路径缩写：K = src\01视觉内核\装配\；U = src\09界面\装配\；M = src\01视觉内核\对位\数学\；T = src\tests\；A = src\10应用\；
02 / 03 / 07 / 10 = docs\reference\bettervision\ 下对应编号文档；PK = docs\reference\bettervision\notes\alignlib-03.md

## 0 结论
- 工艺模板实际只有 guidePlace 一种。主干生成不读 strTemplate，validate 只收 guidePlace。拾取 / 贴装只是向导里两个灰芯片，原因文案还写着「Q9b」。
- 现有主干没有拾取的概念。每个点必须恰好一个目标、一个对象；对象就是随平台走的 Mark。平台只在闭环对位和标定走位里真正动。
- 机械手协议没有抓取 / 放下的信号：Z 只是恒定值，Rz 也不展开。
- 仿真里没有「被抓」这个状态：目标永远固定，对象永远随平台；机械手运动输出也不接图像级场景。
- BV 的拾取功能全部没做：S-PK-01..05、S-CAL-18、S-OUT-08 都排在 P3；导入时拒绝，引擎按「未实现」处理。

## 1 工艺模板
- 定义：K/AssemblyDef.h:124 strTemplate="guidePlace"；读 K/AssemblyDef.cpp:464（任何字符串都能读进来），写 :586；validate :702-705 不是 guidePlace 就报「不认识」；CONTEXT.md:42-43 把工艺模板定义为引导 / 拾取 / 贴装 / 复检的组合。
- 主干生成：K/AsmTrunk.cpp:54-78 guidePlaceSpecs() 是唯一的规格表；presentSpecs :101-108 只按可选工段过滤；generateTrunk :230、trunkMatches :277、upgradeAssemblyTrunks :191 都从这张表出发、不看模板；「复检」是可选工段 sections.bRecheck（K/AssemblyDef.h:91-94；K/AsmTrunk.cpp:164-174）。
- 向导第 1 步：K/AsmCreate.cpp:347-357 asmTemplateChoices：guide、recheck 可选；pick、place 不可选，原因 laterText(…,"Q9b")（:32-34）；U/AsmWizardPage.cpp:221-247 建芯片（guide 强制按下 :228-231，不可选的灰掉 :232-234，recheck 接 setRecheck :235-241）；syncStep1 只同步复检芯片（:973-978）；U/AsmWizardModel.h:89、:120 只有 setRecheck 与 templateChoices；applyAssemblySettings（K/AsmCreate.cpp:282-316）、sameAssemblySettings（:318-345）都不管模板——向导现在改不了模板。
- 写着 Q9 的占位：K/AsmCreate.cpp:348、353、355 写「Q9b」（Q9b 设计 :15 已改划 Q9c）；钉现状的用例 T/TestAsmCreate.cpp:227-235（只查含 "Q9"）、T/TestAsmTrunk.cpp:144（主干 19 个节点）。

## 2 主干与动作
- 动作：K/AsmTypes.h:9-17 定义 0 无 … 6 标定；整数值就是 PLC 命令字、只能末尾追加（:2-3）。actionFromInt 只认 1–6（K/AsmTypes.cpp:78-85）；中枢 K/AsmTriggerHub.cpp:67-78、PLC 轮询 K/AsmPlcPoller.cpp:185-190、机器人请求 K/AsmRobotListener.cpp:20-32、55、头节点枚举 K/AsmToolsAction.cpp:42-44 都靠它；K/AsmTriggerHub.h:61 写明新动作要改主干生成。
- 段与动作（K/AsmTrunk.cpp:138-149；actionAvailable :176-189）：拍目标 = 1、5；拍对象 = 2；计算 = 3；闭环 = 5；复检 = 4、5；标定 = 6。
- 节点序列（K/AsmTrunk.cpp:55-75；节点名 K/AsmTrunk.h:20-40，类型 :44-56）：动作(0) → 门·拍目标 → 拍照定位·目标(2) → 门·拍对象 → 拍照定位·对象(2) → 门·计算 → 像素转世界 → 补偿 → 对位求解 → 超限与精度判定 → 运动输出(2) → 门·闭环 → 闭环对位(3，可选) → 门·复检 → 复检(4，可选) → 门·标定 → 标定走位 → 标定求解 → 存标定(5)。阶段 1 没有主干工步、只挂卡槽（K/AssemblyDef.cpp:909-913）；拍照工步的用途按段锁死（:90-92、:257-265）。
- 配对：位置 ≤16、点号 1–8（K/AsmTypes.h:82-83）；每点恰好一目标一对象（K/AssemblyDef.cpp:776-797）；标定点点号 0 不配对（:731-738、:945-954）；captureRole 按点号写 mapTargets / mapObjects（K/AsmStepCore.cpp:13-50）；computeInputOf 按点号升序两侧各取一个、标定按（相机，用途）取（:274-305）；像素转世界目标轴修正 T'=T−s⊙(A_obj−A_tar)（K/AsmPipeline.cpp:148-167），a0 取最后一个对象的拍照轴位（:168）；求解 1 点几何法带角度、2–5 点 solveAlign、6 点起刚体最小二乘（:262-309）。
- 运动：「运动输出」只算目标轴位 A、运动量 O、增量与实轴并写回引擎变量，不动平台（K/AsmToolsCompute.cpp:318-351）；真下发只有闭环对位（K/AsmToolsSteps.cpp:187-310，moveAbsolute :282，第一轮必动）与标定走位（K/AsmToolsCalib.cpp:282）。回复（K/AsmTriggerHub.cpp:271-284）：计算取运动输出的 A、全流程取闭环最后一次的 A、复检取残差；缺轴位 / 实轴 / 残差不回 OK（:301-324）。
- 加拾取要动的地方：动作枚举与 actionText（K/AsmTypes.cpp:7-19）及 actionFromInt 使用方；阶段板动作条 U/AsmStageBoard.cpp:324-325；中枢按动作取结果 K/AsmTriggerHub.cpp:268-330；AsmSection 与 kSections（K/AsmToolsAction.cpp:23）；presentSpecs 是按模板分派规格表的入口；新节点类型进 kType*、K/AsmToolRegistry.cpp:16-30、重放 K/AsmReplay.cpp:312-346、检查器说明 U/AsmInspectorRows.cpp:61-108；示教数据可放 AsmVarsData（K/AsmVars.h:37-62，按工位 × 品种存、带 extra）——Q9b 摸底的建议（research/2026-10-12-q9b-code-survey.md:82），不是现成代码。

## 3 BV 拾取规格（原样）
- 拾取换算（PK:63-71；02:399、:522）：P = M_b + O + H(u − I_b)，θ_P = θ_img + α；SepFix O = s⊙Q_b（标定时轴位），ShareXY / ShareXYD O = s⊙a（当前轴位），加的是轴绝对位；ShareXYD 没考虑相机随 D 转的朝向变化（XAT:626-627）。
- Mark 坐标系（PK:61）：M=(P0+P1)/2，u=(P1−P0)/|P1−P0|，n=(−u_y,u_x)。
- 示教 ExacuteBenchMarkPick（PK:73-81；02:929）：输入两个 Mark 像点、拍照轴位、示教拾取轴位 K_axis、角度槽 0..3（0/90/180/270°）；K=s⊙K_axis，k_d'=s_D·k_d；XYD 只收 2 个 Mark：off=((K−M)·u, (K−M)·n, k_d')；XY 平台 off=K−M̄ 写满 4 槽；dx、dy 或 ΔX 恰为 0 时直接失败（实现伪影）；EnablePickPosUpdate（只在槽 0）把 off 加进活动标定的 M_b（坐标系混用）。
- 拾取对位 ExecuteAlignPick（PK:83-96；02:930）：象限槽 φ=|Norm(θ_img,Mark0)|：≤45→0、(45,135]→1、(135,225]→2、(225,315)→3、≥315→0；补偿号：区域补偿开着用当前序号，否则 4·ex+象限，按 Mark 坐标系补偿（02:645 类型 0）；目标拾取点 K_t=M_obj+off_x·u_obj+off_y·n_obj；K_c=s⊙（对象 Mark1 的拍照轴位），K_b=s⊙（示教拾取轴位）；Δθ=SN₉₀(∠(L_bench,L_obj))，范围 [−90°,90°)；平台偏差 =(K_t.x−K_c.x, K_t.y−K_c.y, K_b.d+Δθ−K_c.d)，只移 XY 时 ΔD=0；产品偏差 = 示教 Mark 中点 − 实时 Mark 中点。
- 指令（03）：FDRP 一步示教（:998-1011：读 PLC 轴位 → 拍对象 → 计算 → 落盘；缺陷 X-24 角度号错位，不开扩展时 4 个角度都写进槽 0（10:522））；FDRS 分步示教（:1343-1353：1 拍照、2 取轴、3 计算；其它功能号直接回成功）；FALP 拾取对位（:837-865：单结果版只支持两位置；要求 PickMoveSearchMark 与拍照方式一致；固定相机时内部重拍；按象限取基准 B_k；Δ=A−B_k，超限按 Δ 判；RelativeOffset 开着回 Δ，否则回 A；另有末颗 / 空盘 / 多结果模式）；FCBS 拾取共享 XY 的分步标定（:520-539）；规格条目 S-PK-01..05 在 10:438-442；空盘与失败同码 X-30 在 10:528；待现场确认 QF-09 在 10:701。
- 拾取标定（相机装在运动轴上）（02:393-399；PK:98-120；S-CAL-18 在 10:178）：轴走 +δ、Mark 在图里表现为 −δ；ShareXY 走位 XY 段 10 点（基、(−,−)、(−,0)、(−,+)、(0,+)、(+,+)、(+,0)、(+,−)、(0,−)、基）+ D 段 4 点（基、+dD、−dD、基）；ShareXYD 12 点：前 9 点同上，再 −dD、+dD、基，并按 CalibrateChange{X,Y,D}Direction 取反；九点拟合的平台向量取走位位移的相反数，B=0，α=0；D 段 M_b=(M₊+M₋)/2；5 点版符号相反，Quartz 不实现（10:763）；对照 Quartz 固定相机 12 步走位 M/AlignCalib.cpp:187 起。
- 配置项：07:270-271、:301 PlatformPick、PickCamPlatformType 0..5（配置工具只开放 0/1/5）；拾取设置子页 07:527-535 LastPickSetting、EnablePickPosUpdate、OmitRePickObjectEnable + RePickOffsetMaxX/Y（缺省 10 px）、PickAlignRelativeOffset、PickMoveSearchMark、EnableEdgeTray、InspectAndSearchUseSameImage；AlignAccordingToPickEnable（07:486）；BenchTargetMarkPickInfo（07:684）；缺轴拾取修正 S-OUT-08（10:232；02:871-877）。
- Quartz BV 复刻里的拒绝点：src\01视觉内核\对位\引擎\AlignEngineCheck.cpp:504-521 platformPickOrGlue（只用来跳过两位置角度复核 :465-469）；…\对位\导入\BvImportSystem.cpp:69-83 PlatformPick 非 0 标「拾取工位（P3）已启用，暂不支持」；R-096（docs\reference\bettervision\差异登记表.md:464）；FDRP / FDRS / FALP 不在 P1（…\对位\协议\BvCommandTable.cpp:32-33、62），引擎按未实现（BvLink.h:116）；CamPlatformType 没有 ShareXY / ShareXYD（M/AlignTypes.h:125-130），非 SepFix 像素换算一律 NotSupported（M/AlignPixelToPlatform.cpp:23-24、187-188）。

## 4 仿真
- 步进场景 AsmVirtualScene（T/AsmTestSupport.h:113-186）：目标 vecTarget / vecTargetDeg 固定；对象 vecObject0 / vecObjectDeg0 随平台：objectWorld = rotCenter(a) + R(sD·aD)(o0−rc0)，rotCenter = rc0 + (sX·aX, sY·aY)（:142-151）；相机固定（:105-111；worldToPixel :152-156；trueCalib :158-169）；markPixel(…, bTarget, a) 二选一（:171-183）；residual 按点比对象与目标（:278-287）；端口 Bind{nCam, nPoint, bTarget}（:254），snapAndSearch 按此刻位姿出像素（:219-251）；夹具 AsmRigPos.bTargetMark（:297）；init 绑定并补真标定（:371-390）。
- 图像级 K/AsmSceneRenderer：AsmScenePoint 只有 vTarget（.h:31-35）；对象 = 目标 + partError（.cpp:226-238、:216-219）；renderAt 每点画固定目标方框 + 随平台对象方块（:338-357）；fromJson 键 :157-200；组合根只在仿真运动 + 有场景时建场景（A/AssemblyAssembler.cpp:123-168），到位后经 AsmSimStage::setMovedFn 重画（:244-257；K/AsmSimStage.h:28-29）；机械手运动分支不接场景（:262-273），图像级只能靠 FakeRobot 回调（T/FakeRobot.h:32-34）。
- 上看 / 下看夹具（T/TestAsmCalib.cpp:1095-1137）：零件当对象 Mark、一开局就在夹爪上（相当于已抓住）。
- 要支持「料盘零件不随平台、被抓后才随平台」：场景 objectWorld / objectDeg / markPixel / residual；Bind 与 AsmRigPos.bTargetMark 二值要能表示「被持有」；渲染器 AsmScenePoint、objectWorld、renderAt、residualMm；抓取时机没有事件（AsmSimStage 只有轴位与到位回调，FakeRobot 只按收到的行回应）；Q9b 摸底 :55 草案 AsmSimTrayPart{vWorld,dDeg,bHeld,vInTcp,dDegInTcp}（建议，无代码）。

## 5 机械手现成件
- 平台构型：M/AlignStage.h:61 StageKind::Robot；:95-100 RobotParam（轴向缺省 (+1,−1,−1)、基座、内外半径）；逆解 = sign⊙pose，下发目标时核工作范围（M/AlignStage.cpp:427-439）；正解 :468-472 不展开 Rz（Q9b 设计 :75 划给 Q9c）；驱动 angleDiffDeg 只用于到位判定（K/AsmRobotDrive.cpp:34-39、129）。
- 运动输出协议（K/AsmRobotProtocol.h:17-39）：MOVE 模板只认 {x}{y}{z}{rx}{ry}{rz}（.cpp:33-36、57-71；Q9b-T6 增量占位当时未落盘）；Z / Rx / Ry 恒定（.h:27-29；格式化 .cpp:192-203）；一笔一个 MOVE、从不重发（K/AsmRobotDrive.h:3-12）；没有逐步变化的 Z、没有接近 / 抬升高度、没有抓取 / 放下指令。
- 机器人请求 robotReq（K/AsmRobotProtocol.h:41-57）：请求行 `REQ <动作> [品种] [件号]`（K/AsmRobotListener.cpp:39-72）；OK 回复占位 {cmd}{x}{y}{rz}{dx}{dy}{dd}{loops}{part}（格式化 :74-102，x/y/rz 实轴目标即控制器坐标、没有写 0，偏差按控制器轴向换算）；NG 回复 {cmd}{err}{part}（:104-110）；回复里没有 Z、没有抓放标志、没有空盘码；x/y/rz 只对计算与全流程有意义（ADR 0016:11）。
- 通道：IAsmLineIo（K/AsmLineIo.h:19-30）；一条文本通道一个用处（K/AsmCreate.cpp:394-418；K/AssemblyDef.cpp:885-901）；PLC 命令字与机器人请求只能开一个；PLC 映射没有抓放字（K/AsmPlcCodec.h:13-37）；ADR 0016:17 Z / Rx / Ry 只写恒定值。

## 6 界面占位
- 向导：第 1 步模板芯片 U/AsmWizardPage.cpp:221-247（拾取 / 贴装灰）；第 2 步说明 :658-659、闭环 / 复检开关 :663-673（模型 U/AsmWizardModel.cpp:496-510）；第 3 步说明 :699-701，手眼行「眼在手上在 Q10 提供」（U/AsmWizardModel.cpp:580-586）；第 4 步试跑写死「拍目标 → 拍对象 → 计算」三发（U/AsmWizardPage.cpp:1638-1640、1677）；安装方式「随动」灰、写 Q10（K/AsmCreate.cpp:369-376、U/AsmPositionTable.cpp:163-170；定义校验也拒 K/AssemblyDef.cpp:743-746）。
- 阶段板：六个动作键 U/AsmStageBoard.cpp:324-332；「机器人」键 :333-339，亮灭与原因 :600-612；固定文案「主干由工艺模板「引导贴装」生成并锁定」（:506）；列 = 四个贴装阶段 + 标定（U/AsmBoardRows.cpp:18-29、82-93）；U/AsmStageBoard.h:5 注释「机器人按钮灰（Q9）」已过时。
- A 面看板：单次触发只在全流程 / 计算之间选（U/AsmDashboardRows.cpp:297-305）。
- 机台示意：「旁边的机械手（示意）」U/AsmMachinePanel.cpp:141-167（机械手平台时灰掉加说明 :148-152）；图例两种叫法 U/AsmMachineRows.cpp:104-108；K/AssemblyDef.h:97 注释「机械手工作范围（占位，Q9 接管）」。

## 7 Q9c 最小可交付的建议切分（子代理建议）
1. 拾取数学：对位库纯函数实现 S-PK-01 示教偏置与拾取求解（象限槽、K_t、Δθ），修掉 X-24 错槽与零分量退化，补 Rz ±180° 展开，配合成真值用例。
2. 拾取模板主干：strTemplate 收 pick（validate、presentSpecs 按模板分派、trunkMatches / 升级），全链路追加动作「拾取示教」=7 与拾取求解工步，示教结果按品种存进引擎变量。
3. 料盘仿真：步进场景与图像级渲染器加「料盘零件不随平台、被抓后随 TCP」与抓取事件，跑通「示教 → 拾取 → 回复」端到端。
4. 贴装模板：把「机械手 + 引导贴装主干（上看二次定位、开环放置）」模板化，定下回复 / MOVE 要不要加 Z 与抓放字段。
5. 界面与收尾：放开向导芯片（定模板互斥规则、文案 Q9b 改 Q9c），加示教入口，阶段板 / 看板 / 试跑按模板走；译文、术语、ADR、截图、评审。

## 8 风险 / 不清楚
- 模板组合语义没定：CONTEXT 说四者组合，代码里引导固定勾上、复检是可选工段；拾取与贴装互斥还是可叠加？「贴装」与现名「引导贴装」怎么区分？要先裁定。
- 数据模型冲突（推测）：料盘零件 Mark 不随平台、也不和目标配对；示教 K 是轴位不是 Mark；「每点一目标一对象」的校验、computeInputOf、目标轴修正都要分叉。
- 料盘相机怎么标（推测）：固定安装、视野里没有随平台动的东西，只能靠 Q9b 的标定点；BV 拾取常用相机装在轴上（ShareXY / ShareXYD），Quartz 随动在 Q10，Q9c 大概只能先做固定相机（SepFix）。
- Rz 不展开（M/AlignStage.cpp:468-472），90 / 180 / 270° 角度槽一定会碰上。
- 抓取动作没人管：协议只有恒定 Z、没有抓放信号，「下降 → 抓 → 抬升」现在只能由机器人程序自己做；视觉要不要下发 Z / 抓放需要裁定。
- BV 现场行为待核：QF-09 空盘怎么判断、示教用 FDRS 还是 FDRP。
- 范围待定：多吸头分配 / 托盘状态机（S-PK-05）、忽略重复拾取（S-PK-04）进不进 Q9c。

## 第二份：Q9c 落点摸底（子代理只读报告原文，worktree-q9b-handeye 含第 2 批未提交改动 = 2d13f89，2026-10-13 04:2x）

路径缩写：K = src\01视觉内核\装配\，U = src\09界面\装配\，A = src\10应用\，T = src\tests\。【二值】= 「不是目标就是对象」的写法：加了 Part 不报错，但会走错分支。

### 1 AsmRole
结论：约 40 处。最危险的有两类：一是【二值】写法，会把 Part 当成对象或目标；二是 points() 没排除 Part，配对、计算点序和校验都会跟着错。

内核
- K\AsmTypes.h:29-35 枚举定义。K\AsmTypes.cpp:68-76 roleText，switch 没写 default，/w44062 会报漏项。
- K\AssemblyDef.cpp：:78-86 roleKey；:248-255 读用途只认 target/object/calib（:254 报错文字、:255 只给 Calib 设缺省点号）；:285 写用途；:731-738 点号规则（Calib 0，其余 1–8；Part 要 1–2）；
  :755-775 `else bProd=true` 会把 Part 算作生产位置；:776-797 配对校验【二值】（:782-783、:787、:793），Part 会被计成对象；:921-933 卡槽只拒 Calib；:945-954 points() 只排除 Calib，必须同时排除 Part。
- K\AsmTrunk.cpp:32 tableText【二值】；:94-96 captureRoleOf【二值】。
- K\AsmToolsSteps.cpp:113-114 role 枚举只有 {0,1}，值 3 会被参数校验拒；:143、:145 也是【二值】。
- K\AsmStepCore.cpp：:15 只拒 Calib；:42【二值】`Target?mapTargets:mapObjects`（料的 Mark 会写进 mapObjects，污染下一次计算——最危险）；:280-301 computeInputOf 的点集取自 points()。
- K\AsmCalibCore.cpp：:141-151、:196-226 标定来源只认 Calib/Object；:228-235 asmCalibRoleOf 对非 Calib 原样返回；:237-249 asmCalibSaveRoles 只看 Object/Target（只有料加标定点的相机得空表，「存标定」一份都不写也不报错）。
- K\AsmCalibStore.cpp:303-308 keyOf【二值】（Part 落到「相机/target」）；:181-186 keyLooksRight 只认 object/target；:344-349 旧格式迁移同样。
- K\AsmToolsCalib.cpp:576-596 存标定后只作废 mapTargets。K\AsmRuntime.cpp:264-280 标定指纹经 keyOf。K\AsmAutoTune.cpp:23 只跳过 Calib。
- K\AsmMachine.cpp：:97-123 视野、:132-133 Mark【二值】、:166 基线、:339-351 目标质心（注释 AsmMachine.h:32/44/55）——料的 Mark 不会被画出来。
- K\AsmCreate.cpp:347-349 asmPairPoint 对非目标/对象返回 0（界面会因此把 Part 的点号改成 0）；:200-213 缺省位置表「目标1/对象1」。

界面
- U\AsmPositionTable.cpp：:147-157 用途下拉；:160-164、:205-215 点号范围只分 Calib 和其余；:312 摘要会把 Part 算进点数；:355【二值】；:461-463 roleOf 缺省为目标。
- U\AsmWizardPage.cpp:1222-1229 第 1 步用途下拉；:1235-1237 换用途时给点号（Part 会得 0）；:1267-1277 syncPointSpin。
- U\AsmWizardModel.cpp：:21 roleWord【二值】；:24-32 calibSourceOf；:515-594 calibRowsOf 只出目标/对象行（料相机不会出现）；:626 缺省位置名的正则；:641【二值】；:651、:656、:661 nPaired 把 Part 算进去。
- U\AsmStageBoard.cpp:261-265 卡槽的位置下拉会列出 Part；U\AsmBoardRows.cpp:401-410 卡槽缺省位置（pick 模板下会落到 Part）。
- U\AsmMachineRows.cpp:76-85 图例【二值】；U\AsmMachineView.cpp:311、:330-336、:341-357 画法【二值】。
- src\09界面\模板制作\TemplateEntries.cpp:100-108 switch；:163-167 标签写「点%3」。U\AsmWizardHooks.h:24。

组合根
- A\main.cpp:1969 解析标定键【二值】。A\AssemblyAssembler.cpp:139-165 自动补标定按 p.eRole 写。
- A\PrecisionWiring.cpp：:220/428/662/722 用 asmCalibRoleOf；:224 bMarkMoves（料不动，判断对）；:551【二值】（料位置的诊断拍按「拍对象」下发阶段）；:146-161 Part 也会被列成体检对象。
- A\评测\AsmBench.cpp:109、:126-145 二值写法，只在评测里用。

用例：T\AsmTestSupport.h:171-183、:192、:254、:297、:335、:381、:387-390；T\AsmImageRig.h:72、:113；T\TestAsmDef.cpp:899-903 断言报错文字里列出的用途。

### 2 AsmAction
结论：动作的上限硬编码在 4 处，漏改任何一处表现各不相同（参数校验拒成配置错、中枢不核对这一段……）。
- K\AsmTypes.h:9-17 枚举、:92 注释；K\AsmTypes.cpp:7-19 actionText、:78-85 actionFromInt（上界 Calibrate）。
- K\AsmToolsAction.cpp：:23 kSections 固定 6 段；:42-44 参数枚举 {0..6}（不加 7、8 中枢下发的临时参数会被拒 → Rejected → 配置错）。
- K\AsmTrunk.cpp：:142-153 sectionRuns、:155-166 sectionField、:225 trunkSteps 循环 `<=Calibrate`（不改则拾取段的 vecActions 为空、中枢不核对、门标题空）、:180-193 actionAvailable；节点名 / 类型 / 段枚举 AsmTrunk.h:19-66。
- K\AsmTriggerHub.cpp：:67-71、:77、:104；:268-284 按动作取输出（没有 Pick 分支）；:288-299 核对「本动作该跑的工步」靠 trunkSteps；:301-316「必须给出轴位 / 实轴」只核 Compute 和 Full；:319、:351。K\AsmTriggerHub.h:19 注释「只认 1–5」、:33-38 完成结构。
- K\AsmRuntime.cpp:162 只有 Compute/Full 作废 EWMA 令牌。K\AsmToolsSteps.cpp:330 只认 Full。
- PLC：K\AsmPlcPoller.cpp:185-190 解析命令字；:92-149 结果块按 bHasStageAxes/bHasAxis/bHasDev 写 B+20..32（抓取位放进 axisOut/stageAxes 可直接复用）；K\AsmPlcCodec.h:13 注释。
- 机器人：K\AsmRobotListener.cpp:20-32 动作名字表、:56 报错文字写「1–6」、:74-102 OK 回复取轴位；注释 AsmRobotListener.h:28、AsmRobotProtocol.h:43。
- 界面：U\AsmStageBoard.cpp:324-325 动作按钮固定 6 个、:332 主色给全流程、:593-599 按 actionAvailable 灰显（注释 AsmStageBoard.h:139）；U\AsmBoardRows.cpp:100、:209、:280、:242【二值】；
  U\AsmDashboardRows.cpp:297-305 单次触发只发 Full 或 Compute（A 面看板是一颗按钮：U\AsmDashboard.cpp:224、:444-449、:583）；U\AsmWizardPage.cpp:1082 文案「动作1–6」、:1693、:1741、:1779 试跑固定三发；U\AsmInspectorRows.cpp:68 头节点说明。
- 重放：K\AsmReplay.cpp:309-365 按节点类型分支，新类型会落到「不认得，不能重放」。追踪通用（K\AsmRuntime.cpp:153-158、:217）。
- 会失败的用例：T\TestAsmDef.cpp:397-408；T\TestAsmTrigger.cpp:182-190（断言 7 回「未知命令」）；T\TestAsmEngine.cpp:123-147、:149-163（断言 7 在参数层被拒）、:177-182；T\TestAsmTrunk.cpp:207-247（7×6 期望表、size==6、19 个节点）、:514-543；T\TestAsmUi.cpp:430-502。拿 9 当坏命令的用例不受影响。

### 3 模板与工段
结论：全仓只有一张规格表 guidePlaceSpecs；sectionPresent 写死「目标、对象、计算、标定段总在」；validate 只认 guidePlace；向导改设置时既不合并模板，比对也不看模板。
- K\AssemblyDef.h:91-94 AsmSections、:124 strTemplate。K\AssemblyDef.cpp：:464/586 template 读写；:565-569 读 sections；:690-694 只写关掉的键（bPick 缺省假 → 应「为真才写 pick」）；:702-705 只认 guidePlace。
- K\AsmTrunk.cpp：:58-82 规格表；:105-112 presentSpecs 不看模板；:168-178 sectionPresent；:184、:189 两条提示文案；:195-213 升级、:281-327 结构校验都依赖 generateTrunk。注册新工具 K\AsmToolRegistry.cpp:16-30。
- K\AsmCreate.cpp：:367-377 模板芯片（pick/place 置灰，原因写「Q9b」）；:128-147 审计文字没有模板和拾取段；:282-316 合并清单不含 strTemplate（:288 注释写明取方案现行那份——向导建好后再改模板不会生效）、:308 sections 整体合并；:318-345 sameAssemblySettings 只比 bLoop/bRecheck；:200-222 缺省位置表。AsmCreate.h:20、:37-43。
- U\AsmWizardPage.cpp：:225-246 模板芯片（guide 固定按下）；:983-987 只同步复检芯片；:662-679 第 2 步两个勾选；:1297-1316 按下标 0/1 取工段；:704-706 第 3 步说明；:1629-1640 标定门要求有对象位置（pick 模板在这里卡死）；:1732-1805 第 4 步试跑。
- U\AsmWizardModel.cpp：:105；:174-175（没有 setTemplate/setPick）；:497-511；:596-600 完成条件要试跑过。另见 AsmWizardModel.h:23-24、:92-93、:147，AsmWizardPage.h:6-9。
- U\AsmStageBoard.cpp:506 固定文案「主干由工艺模板「引导贴装」生成并锁定」。
- U\AsmBoardRows.cpp：:18-29 阶段名；:82-112 排列（:93 丢弃阶段号 > 5 的工步、:108-110 卡槽占位）；:128-134 asmIsGate 用缺省定义判断（拾取门认不出，会在 :305 被画上时间轴）；AsmBoardRows.h:29 kAsmBoardStages=5。
- U\AsmDashboardRows.cpp:149 bHasCur 只看目标/对象 Mark；:218。
- 用例：T\TestAsmCreate.cpp:227-235、:259-888；T\TestAsmDef.cpp:83-88；T\TestAsmTrunk.cpp:144、:226；T\TestAsmBoardRows.cpp:72-110（:88）；T\TestAsmUi.cpp:478。

### 4 AsmShot
结论：取值表在 3 处；只加 Pick=4、不改参数枚举的话，挂了影响回复卡槽的料位置会整拍失败。
- K\AsmTypes.h:74-79；K\AsmTypes.cpp:57-66。K\AsmToolsSlot.cpp:27-43 phase 枚举 {0..3}、:45-52 输出字段、:61-72 运行（:71 incoming 只认 Target||Object）。
- K\AsmStepCore.cpp:84-89 下发 phase、:93-96 只记录卡槽的阶段；K\AsmToolsSteps.cpp:145、:225、:419；K\AsmToolsCalib.cpp:334；K\AsmSlots.cpp:47-61、:78（AsmSlots.h:6）；A\PrecisionWiring.cpp:447-449、:551；K\AssemblyDef.cpp:921-933 卡槽规则。

### 5 仿真与夹具
结论：两套世界模型都只有「固定的目标 + 随平台的对象」，用 bool bTarget 区分；最小改法是各加一组「料点 + 抓取状态」（抓取那一刻相对旋转中心的位姿），把 bool 换成三态。
- T\AsmTestSupport.h：:113-186 AsmVirtualScene（:142-151 对象随平台、:158-169 trueCalib 通用）；:171-183 markPixel(bool)【二值】；:192、:254 Bind{bool}【二值】（:235 调用处）；:290-300 AsmRigPos.bTargetMark；:325-343 缺省位置表；:371-390 建位置、补真标定。
- K\AsmSceneRenderer.h：:30-35 场景点只有目标点；:46-61 带 bool bTarget 的函数；:51-52、:81 的 partError 指「对象工件的放偏量」，和新的 Part（料）重名，容易混。
- K\AsmSceneRenderer.cpp：:157-200 场景键（cameras{name,folder,width,height,scale,rotDeg,centerX,centerY}、points{point,camera,x,y}、rotCenter、partError、refDir、targetOuterPx、targetInnerPx、objectPx；autoCalib 由 A\AssemblyAssembler.cpp:130 读）；
  :226-238 对象位姿；:256-269 trueCalib；:271-295 参考图名 ref_target_/ref_object_；:320-336 写参考图；:338-357 renderAt。
- 最小改动：加新场景键（名字别用 part…，例如 trayParts）；加带锁的抓取状态和 grab/release；加 partWorld；renderAt、writeReferences、markRect、refImage* 改成三态。
- A\AssemblyAssembler.cpp:116-172 建场景、写参考图、出首帧、自动补标定；:243-257 到位回调里调 renderAt（抓取后料会跟着渲染器状态走）；:605 scene() 拿渲染器；目前没有触发「抓」的入口。
- T\FakeRobot.h:32-34 通用一问一答；模拟「抓」要改机器人程序 T\TestAsmRobotAssembler.cpp:39-115（:71-76 重画）。T\AsmImageRig.h:58-79 场景 JSON、:111-129 按目标/对象配模板【二值】。
- 演示：场景在 recipes\demo_assembly.json:35-79（motion.sim.scene），位置表与 template 在 :100-143；文件由 T\TestAsmDemo.cpp:51-117 生成、:141-164 逐字节比对。

### 6 读当前位姿
结论：「记抓取位」直接照搬 A\main.cpp:1931-1959（借中枢 → currentAxis → RAII 归还）；动作内部不用借中枢，直接调 rt.motion()->currentAxis；拍照结果本身也带着拍照时的轴位。
- 钩子与界面：U\AsmWizardHooks.h:63-65；U\AsmWizardPage.cpp:1461-1473、:1475-1496、:1396-1398；用例假钩子 T\TestAsmUi.cpp:3734。中枢借还 K\AsmTriggerHub.cpp:126-156、AsmTriggerHub.h:59-65。
- 接口 K\AsmMotion.h:20-21；仿真 K\AsmSimStage.cpp:133-141；PLC K\AsmPlcMotion.cpp:127-137（B+4..9）；机械手 K\AsmRobotDrive.cpp:180-217 经 K\AsmStageMotion.cpp:67-83；组合根 A\AssemblyAssembler.cpp:228-289。
- 动作内读位姿的现成写法：K\AsmStepCore.cpp:64-72；K\AsmToolsCalib.cpp:149-153。
- 注意：AssemblyHooks 里没有这个钩子，阶段板和检查器要用得自己加；读到的是平台坐标的虚拟位姿，要机械手控制器坐标还得经 K\AssemblyDef.cpp:1078-1081 换。

### 7 检查器附加内容
结论：「运动输出两种滑块对比表」「编辑这个位置的模板」全仓搜不到。现成写法两类：纯文本附加行；只在某个节点页上屏的整块控件（补偿量表、EWMA）——示教槽表照后者做。
- 文本附加行：U\AsmInspectorRows.cpp:147-171；U\AsmInspector.cpp:137-138、:227-229。
- 整块控件：U\AsmInspector.cpp:94-127 建控件、:348-414 refreshOffsets（`bShow = node==kCompensate`，数据取 fnStatus().vars，改动经 fnSetOffset 写入）、:449-482 EWMA；AsmInspector.h:65-73、:98-112。
- 钩子样板：U\AssemblyHooks.h:36、:69-75；注入 A\main.cpp:1834-1850；运行时 K\AsmRuntime.cpp:388-424。
- 最小要碰：AsmInspector.h/.cpp；AsmInspectorRows.h/.cpp（节点描述 :61-108）；AssemblyHooks.h；A\main.cpp；K\AsmRuntime.h/.cpp；K\AsmTrunk.h；阶段板卡片行 U\AsmBoardRows.cpp:151-213。

### 8 AsmVarsData
结论：ewma 是唯一现成的样板；putMarks 对空表也写键——parts 照 targets 那样写，老文件存一次都会多出 "parts":{}，必须判空。
- K\AsmVars.h:37-62；K\AsmVars.cpp:170-194；:203-254 写（:206-207 targets/objects 总是写、:229-251 ewma 判空后才写）；:256-315 读（:259-262 已知键表，不加的话新键进 extra 再原样写回；:299-312 ewma 读坏只丢这一段）。判空样板 K\AsmEwma.cpp:35-39；用例 T\TestAsmEwma.cpp:150-195。
- 最小改：结构里加 mapParts、pick 段和各自的 isEmpty；toJson 两段各自判空再写；fromJson 已知键表加两项、两段解析（pick 段照 ewma 读坏只丢本段）。
- 消费方另接：U\AsmDashboardRows.cpp:149、K\AsmMachine.cpp:132、U\AsmBoardRows.cpp:154、K\AsmToolsCalib.cpp:582-596。

### 9 风险与不清楚
1. 不报错的错误，最该先处理的四处：K\AsmStepCore.cpp:42（料 Mark 写进 mapObjects）；AssemblyDef.cpp:945-954 加 :782-783（Part 被当对象配对）；AsmTrunk.cpp:95（拾取拍照的用途被写成目标）；AsmCalibCore.cpp:237-249（料相机的标定不存）。
2. 上限散在 4 处：AsmTypes.cpp:80、AsmToolsAction.cpp:42-44、AsmTrunk.cpp:225、AsmToolsSlot.cpp:36-38。
3. 料相机的标定存成哪份：keyOf 把所有非对象都落到 target；新增 part 键旧版本的 keyLooksRight 会整份判坏；按「目标」存最兼容，但 asmCalibSaveRoles、asmCalibRoleOf、main.cpp:1969 要一起改。
4. 向下兼容：旧版本读到 role:"part" 或 template:"pick"/"place" 会拒收（AssemblyAssembler.cpp:122、:194 整份方案装不上）。
5. 拾取段的阶段号：阶段板只认 1–5；放进阶段 1 会改变来料预检列和卡槽占位；另开一列要改 kAsmBoardStages 和列标题。
6. pick 模板会在 4 处卡住：第 3 步标定门、试跑三发、单次触发、完成条件。
7. 命名冲突：场景渲染器的 partError 指对象工件；A\ManualPickBroker.*（手动选点）也叫 Pick。
8. 还没定的设计问题：抓取位放在 AsmCompletion 和 PLC 结果块的哪组字；PickTeach 要不要回 PLC；Part 位置能不能挂卡槽；bPick 叠加在 guidePlace 上时 Part 点号和目标/对象点号是不是共用同一套编号。
9. 译文：resources\i18n\quartz_en.ts 要跟着补。

## 附录 A 拾取口径复算（numpy，2026-10-13）

结论：BV S-PK-01 的式子 `K_t = M' + R(Δθ)(s⊙K_xy − M_b)`、`a_xy = s⊙K_t`、`a_d = K_d + s_D·Δθ` 在**以旋转中心为原点**的平台坐标里（对位库 imageToPlatform 的口径）就是刚体运动：
吸嘴偏离旋转中心 0 / 5 / 5 mm、料转 10° / −23° / 175°，吸嘴都落在新料的同一点上（误差 1e-14 mm 量级）。旋转中心不在原点的坐标里照搬同一个式子差 |rc|·2 sin(Δθ/2)（最大 27.8 mm）。
设计初稿曾以为 BV 口径在吸嘴偏心时有 |t|·Δθ 误差，是把旋转中心放在原点以外算的，已更正（设计 §3、裁定 Q9c-R3）。

```python
# Q9c 拾取数学复算：BV S-PK-01 的 Mark 坐标系偏移式，在「以旋转中心为原点」与「旋转中心不在原点」两种坐标里各算一遍
# 世界模型：轴位 0 时旋转中心在 rc0；平台上 x0 那一点在轴位 a 落在 rc0 + s⊙a + R(s_D·a_d)(x0 − rc0)
import numpy as np


def R(deg):
    t = np.radians(deg)
    return np.array([[np.cos(t), -np.sin(t)], [np.sin(t), np.cos(t)]])


def signed_norm(d):
    return (d + 180.0) % 360.0 - 180.0   # [-180, 180)


s = np.array([1.0, -1.0])   # XY 轴向
sD = -1.0                   # D 轴向
L0, L1 = np.array([-6.0, 1.5]), np.array([9.0, 1.5])   # 料上两个 Mark（料局部坐标）


def run(rc0):
    def F(a, x0):
        return rc0 + s * a[:2] + R(sD * a[2]) @ (x0 - rc0)

    def marks(W):
        return R(W[2]) @ L0 + W[:2], R(W[2]) @ L1 + W[:2]

    def frame(P0, P1):
        return (P0 + P1) / 2, np.degrees(np.arctan2((P1 - P0)[1], (P1 - P0)[0]))

    worst = 0.0
    for t_off in ([0.0, 0.0], [5.0, 0.0], [3.0, 4.0]):
        nozzle0 = rc0 + np.array(t_off)               # 吸嘴在平台上（轴位 0 时）的位置
        Wb = np.array([100.0, 50.0, 3.0])             # 示教时的料
        K = np.array([20.0, -15.0, 4.0])              # 示教的抓取位姿
        gl = R(-Wb[2]) @ (F(K, nozzle0) - Wb[:2])     # 抓取点在料局部
        Mb, thb = frame(*marks(Wb))
        for W1 in (np.array([103.0, 47.5, 13.0]), np.array([98.0, 52.0, -20.0]), np.array([101.0, 49.0, 178.0])):
            M1, th1 = frame(*marks(W1))
            dth = signed_norm(th1 - thb)
            Kt = M1 + R(dth) @ (s * K[:2] - Mb)       # BV：K_t = M' + R(Δθ)(s⊙K_xy − M_b)
            a = np.array([s[0] * Kt[0], s[1] * Kt[1], K[2] + sD * dth])
            err = np.linalg.norm(F(a, nozzle0) - (R(W1[2]) @ gl + W1[:2]))
            worst = max(worst, err)
            print('  rc0=%s nozzle=%s part=%s  a=(%.4f, %.4f, %.4f)  err=%.6f mm' % (rc0, t_off, W1, a[0], a[1], a[2], err))
    return worst


print('A. 坐标以旋转中心为原点（对位库口径）：')
wa = run(np.array([0.0, 0.0]))
print('B. 旋转中心放在 (12, -7)（把别的世界坐标照搬进来）：')
wb = run(np.array([12.0, -7.0]))
print('worst A = %.3g mm, worst B = %.3f mm' % (wa, wb))
print('槽号（norm360(θ + 45°) / 90° 取整）：', [(th, int(np.floor(((th + 45.0) % 360.0) / 90.0))) for th in (-44.9, 44.9, 45.1, 134.9, 135.1, 224.9, 225.1, 314.9, 315.1, -180.0)])
```

输出：

```
A. 坐标以旋转中心为原点（对位库口径）：
  rc0=[0. 0.] nozzle=[0.0, 0.0] part=[103.   47.5  13. ]  a=(30.2931, 0.8601, -6.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[0.0, 0.0] part=[ 98.  52. -20.]  a=(10.6840, -51.0408, 27.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[0.0, 0.0] part=[101.  49. 178.]  a=(183.7460, -76.8944, -171.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[5.0, 0.0] part=[103.   47.5  13. ]  a=(30.2931, 0.8601, -6.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[5.0, 0.0] part=[ 98.  52. -20.]  a=(10.6840, -51.0408, 27.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[5.0, 0.0] part=[101.  49. 178.]  a=(183.7460, -76.8944, -171.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[3.0, 4.0] part=[103.   47.5  13. ]  a=(30.2931, 0.8601, -6.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[3.0, 4.0] part=[ 98.  52. -20.]  a=(10.6840, -51.0408, 27.0000)  err=0.000000 mm
  rc0=[0. 0.] nozzle=[3.0, 4.0] part=[101.  49. 178.]  a=(183.7460, -76.8944, -171.0000)  err=0.000000 mm
B. 旋转中心放在 (12, -7)（把别的世界坐标照搬进来）：
  rc0=[12. -7.] nozzle=[0.0, 0.0] part=[103.   47.5  13. ]  a=(30.2931, 0.8601, -6.0000)  err=2.421613 mm
  rc0=[12. -7.] nozzle=[0.0, 0.0] part=[ 98.  52. -20.]  a=(10.6840, -51.0408, 27.0000)  err=5.539416 mm
  rc0=[12. -7.] nozzle=[0.0, 0.0] part=[101.  49. 178.]  a=(183.7460, -76.8944, -171.0000)  err=27.758443 mm
  rc0=[12. -7.] nozzle=[5.0, 0.0] part=[103.   47.5  13. ]  a=(30.2931, 0.8601, -6.0000)  err=2.421613 mm
  rc0=[12. -7.] nozzle=[5.0, 0.0] part=[ 98.  52. -20.]  a=(10.6840, -51.0408, 27.0000)  err=5.539416 mm
  rc0=[12. -7.] nozzle=[5.0, 0.0] part=[101.  49. 178.]  a=(183.7460, -76.8944, -171.0000)  err=27.758443 mm
  rc0=[12. -7.] nozzle=[3.0, 4.0] part=[103.   47.5  13. ]  a=(30.2931, 0.8601, -6.0000)  err=2.421613 mm
  rc0=[12. -7.] nozzle=[3.0, 4.0] part=[ 98.  52. -20.]  a=(10.6840, -51.0408, 27.0000)  err=5.539416 mm
  rc0=[12. -7.] nozzle=[3.0, 4.0] part=[101.  49. 178.]  a=(183.7460, -76.8944, -171.0000)  err=27.758443 mm
worst A = 4.67e-14 mm, worst B = 27.758 mm
槽号（norm360(θ + 45°) / 90° 取整）： [(-44.9, 0), (44.9, 0), (45.1, 1), (134.9, 1), (135.1, 2), (224.9, 2), (225.1, 3), (314.9, 3), (315.1, 0), (-180.0, 2)]
```

