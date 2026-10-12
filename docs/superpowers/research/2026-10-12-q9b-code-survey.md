# Q9b 只读摸底（工作树 q9a-robot-stage @ b6a0a2f）

> 子代理产出（只读），主会话存盘。路径相对工作树根；旧摸底 `docs/superpowers/research/2026-10-12-q9-code-survey.md`（Q9a / Q9b 共用）之后的行号以 Q9a 树为准。

## 0. 结论速览

- **眼在手外（2D）在机械手上已经能用。** 用例 `src/tests/TestAsmCalib.cpp` L607 走完「标定 → 全流程 → 复检」，真残差 < 5 µm。还缺三样：每台相机一个基准位、只拍目标的相机也能标、用读回的轴位来拟合。
- **对位库里没有能用的「移动相机」路径。** 只有枚举值和 BV 导入时原样保留的字段。眼在手上要新写：换算公式、标定拟合（步长取反、±θ 反解）、存储语义。
- **工具坐标在代码里一处都没有。** 落点在 `AlignStage.cpp` 机械手分支的 `stageInverse`、`stageForward`、`robotReachMm` 三处。
- **体检第 6 步的走位基础设施都在**（借中枢、预检、走位、拍 Mark 换平台坐标、回起点）。只差把第 6 步改成走位步，并定判据。
- **工艺模板目前不起作用。** `generateTrunk` 不看 `strTemplate`，`validate` 只收 `guidePlace`。
- **HALCON 手眼在 src 里 0 处。** 26.05 的文档和 SCARA 示例本机都有。

## 1. 装配标定走位

**分组**：`AsmCalibCore.cpp` L78–99 `AsmErr asmCalibTargets(const AssemblyDef&, QVector<AsmCalibTarget>*, QString*)`。
- 按相机在位置表里第一次出现的顺序排，每台相机取 `eRole==Object` 的位置里点号最小的那个。
- 没有对象位置的相机报 `AsmErr::Config`。理由见 L91 注释（裁定 Q2a-4）：走位时动的是平台带着走的对象 Mark，只看目标的相机视野里没有会动的东西。
- 向导同口径：`src/09界面/装配/AsmWizardModel.cpp` L520–524 写「要用标定板标定（Q9b / Q10 提供）」；L550–555 手眼行 `he.bCanCalib=false`。

**设置**：`AsmCalibWalkSettings`（h L32–41）与「标定走位」节点参数一一对应（`AsmToolsCalib.cpp` L79–98）：stepX / stepY 0.2 mm [0.001, 50]；stepD 0.5° [0.01, 30]；refineTimes 0 [0, 10]；refineDeg 0.5°；settleMs 100；captureTimeoutMs 3000；moveTimeoutMs 10000。
- 「标定求解」只有一个参数 `dof`（Expert）：0 自动 / 1 相似 / 2 仿射 / 3 射影。「存标定」只有 `targetFollowsObject`（缺省 true）。节点名、类型：`AsmTrunk.h` L37–40、L53–55，阶段号 5。

**走位计划**：`asmCalibWalkPlan`（cpp L101–114）调 `align::generateCalibMovePositions`（`AlignCalib.cpp` L187–245），共 12 点：基、(+,+)、(+,0)、(+,−)、(0,−)、(−,−)、(−,0)、(−,+)、(0,+)、D+、D−、回基；都乘轴向 s，直线驱动换算；非 XYD 或 `ShareX` 报 NotSupported。求精：`asmCalibRefinePlan` → `generateRefineMovePositions`（L363–409）：基 + s⊙(I−R(±θr))·B_est 加 ±θr，最后回基。

**执行**（`AsmToolsCalib.cpp` L118–305）：只读一次当前轴位当所有相机共用的基准（L143–147）；`checkReach` 用 `stageInverse` 逐点核，机械手报「够不着」（L150–167）；12 步每步一次并行拍全部相机（L257–264）；求精按相机逐台串行（L279–298）；走位记录 `AsmCalibWalk{axisBase, settings, vecCams}` 放进本轮 `AsmRound`。

**求解** `asmSolveCalibCam(const AsmCalibCamWalk&, const Axis3& axisBase, const AsmCalibWalkSettings&, HomographyDof, qint64, AsmCalibCamResult*, QString*, int nRefineUsed=-1)`（cpp L131–197）：① `calibrateNinePoint`：H 用不带符号的命令步长拟合；B 取 ±Δθ 两个中心的平均；m=m0，Q=基准，φ=0（`AlignCalib.cpp` L282–344）；② `asmPhiFromH` 极分解求 φ，行列式 < 0 记镜像；③ `executeRefine` 逐次更新 B；④ `evaluateCalibXyd` 出评价表（只提示不拦）；⑤ 九宫格逐点残差 ‖H(Δu_k) − 步长_k‖。
**陷阱**：拟合用的是命令步长；读回的 `vecAxes` 只存档，不参与拟合。机械手重复性 ±10–20 µm 会直接混进 H。

**存储**：`AsmCalibStore`，`recipes/assembly/<工位>/calib.json`，`{version:2, calibs:{"相机/object|target": {...}}}`，字段 h[9]、B、m、Q[3]、phi、valid、img[24]、g、axes[3n]、residual[]、maxResidual、ts、position、可选 size（`AsmCalibStore.cpp` L73–137）；`AsmCalibExtra`（h L21–31）：vecAxes、vecResidual、dMaxResidual、nTsMs、strPosition、nImageW/H。
**陷阱**：`keyLooksRight`（L181–186）只认 object / target 两种用途——加「相机/handeye」这类键整份文件会被判坏、另存 .bad；另起顶层段可以避开，但 `save` 只写 version 和 calibs，那一段会丢。
「存标定」（L401–490）：总写对象那份；这台相机也管目标位置、且开着「目标沿用对象」时抄一份给目标；作废这些相机上已存的目标 Mark，EWMA 归零，记审计。

**「每台相机一个基准位」要改**：① `AsmCalibWalk::axisBase` 下放到 `AsmCalibCamWalk`（求解节点 L356、`AsmReplay.cpp` L208 / L342、走位节点输出 baseX/Y/D L105–107 / L209 都读单一基准）；② 配置来源（按相机字段或「示教当前位姿」），校验有限数与够得着（`stageInverse` 余量 0）；③ 走位按相机串行：走到基准 k → 12 步只拍这台 → 求精 → 下一台 → 回起始位姿（相机之间是大跨度移动，不受 `def.limits` 约束，只核够不着；中途停在别的相机基准位，原因要说清）；④ 只拍目标的相机：要一个机械手能带进视野的「标定 Mark」节点（`PosRequest.strMarkNode` 可按请求换，`AsmPosition` 只有一个 `strMarkNode`），放宽 `asmCalibTargets`，存标定时直接写目标那份；⑤ 各相机 Q 不同不影响换算（`axisBench` 按相机存）。

## 2. CalibInfo 与像素 → 平台

- `Homography` L339–341；`CalibInfo` L344–364（h、vBenchPlatform B、vBenchImage m、axisBench Q、dImageToPlatformDeg φ、bValid、arrObjectImg[12]、vRefineOffset；P6 字段 `arrCamA / vCamAxisBench / vCamAxisPlatformBench` 只做导入往返）；`CamPlatformType{SepFix, SepX, SepXY, ShareX}` L125–131（没有 BV 拾取用的 ShareXY / ShareXYD，那是另一套 0..5 的枚举）。
- 换算 `imageToPlatform`（`AlignPixelToPlatform.cpp` L86 起）：P = B − Z(s⊙(a−Q)) + H(u−m)，θ_P = θ_img + φ；非 XYD、非 SepFix、全局二维码报 NotSupported（L17–31）。装配侧 `asmPixelToWorld`（`AsmPipeline.cpp` L104–171）：镜像标定先把图里角度取反；目标轴修正固定按 NoMove（L148–152）。
- **现有移动相机路径：没有能用的。** 换算 NotSupported（L23、L187）；`AlignConfig.cpp` L605 拒非 SepFix；`AlignCalib.cpp` L198 只拒 ShareX；唯一认拾取相机的是 `diagnoseCalibXyd(..., bPickShareXY)`（h L240，cpp L749）；BV 拾取导入一律拒（`BvImportSystem.cpp` L71、`AlignEngineCheck.cpp` L504–521）。
- **眼在手上（平面，相机在法兰上，绕 TCP 轴转）的数学**：Δ = s_D(a_D − Q_D)，v = 标定位姿 Q 下从 TCP 轴到像点 m 落点的向量；机台系 W = s⊙a_xy + R(Δ)·(v + H(u − m))；平台相对式 P(a) = R(Δ)(v + H(u−m))，θ_P = θ_img + φ + Δ。BV 的 ShareXY / XYD 写 P = B + s⊙a + H(u−m)、B=0，**漏了 R(Δ) 和 v**（XAT:626-627 缺陷）。标定同样 12 点（BV ShareXYD 顺序 P9 = −dD、P10 = +dD，与固定相机相反），拟合目标取步长的相反数（XAT:2282），v 由 ±θ 两步求（预计可复用 `calcBenchMarkPlatformPos` 并把转角取反，要拿合成真值核）。
- 眼在手上连带：评价表第 0、1 行（方向判据）恒报 NG；目标轴修正失去意义；`AsmMachine` 的「机台系与轴位无关」只对固定相机成立；存储里 B 的含义不同、要记安装方式；建议不复用 `align::CamPlatformType`，挂在 `AsmMount::Follow` + 机械手平台上。

## 3. 体检第 6 步「手眼」

- 现状：`PrecisionCheckJob.cpp` L377–392 `stepHandEye` 只调 `fnCalibResidual` 取 `AsmCalibExtra` 的逐点 / 最大残差（`PrecisionWiring.cpp` L644–700）；不走位、不借中枢；`run()` 分派 L151；步说明 `PrecisionCheck.cpp` L123–128；适用性 L185–189；阈值 `dHandEyeUm = 10`（h L76）。
- 可复用：`runMotion`（L395–452 借中枢 → 读起点 → 走 → 无论成败回起点 → 还中枢）、`checkMoves`（L454–464）、`snapPlatAverage`（L471–498）、`fnCurrentAxis`（Wiring L567–576）、`fnCheckMove`（L581–612：`isAxisMoveOverRun(platformOffsetDisplay(...), def.limits)` → `absoluteTargetAxis`；非 XYD 再核 `stageInverse`）、`fnMovePlatform`（L614–643）、`fnSnapMark`（L397–480：拍前读当前轴位，按固定相机公式 `imageToPlatform`）。
- 真正的 9 / 12 点反向验证要改：① `bNeedsMotion = true`，适用性要求 `bHasMotion && bMarkMoves && bHasCalib`（`bMarkMoves` 见 Wiring L221）；② `run()` 第 6 步改走 `runMotion`（L420–422 加分支），新写 `stepHandEyeVerify`；③ 算法：起点拍 P0；九宫格 (±sx, ±sy, 0)：随平台走的 Mark 在平台坐标（相对当前旋转中心）预测不变，e_k = |P_k − P0|；12 点再加 ±θ（XY 跟随 (I−R)P0，同第 7 步 L549–556），预测 R(θ)P0（混进旋转中心误差，与第 7 步重叠，要定口径）；也可在像素域比（`platformToImage` h L103）；判 max e ≤ 10 µm，报 RMS 与不确定度；④ 参数：`PrecisionParams`（h L107–119）加网格步长、转角、每点张数；体检页 `PrecisionCheckPage.cpp` L411、L450；步长可取 `pRt->nodeParams(trunk::kCalibWalk)`；⑤ 陷阱：SCARA 重复性 ±10–20 µm 已超 10 µm 阈值（照第 7 步报「测不准」或按平台给阈值）；DONE 不等于停稳（加 settle）；眼在手上时 `fnSnapMark` 的换算不对。

## 4. 仿真

- `AsmVirtualScene`（`src/tests/AsmTestSupport.h` L113–186）：rotCenter(a) = rc0 + s⊙a_xy；对象 = rotCenter(a) + R(sD·aD)(O0 − rc0)；相机固定，worldToPixel(nCam, w)（L152）；trueCalib(nCam, q)：H = scale·R(rot)、B = 视野中心 − rotCenter(q)、φ = rot（L158–169）；markPixel 已接收轴位 a（L171）。`AsmScenePort`（L189–266）：`Bind{nCam, nPoint, bTarget}`，`setPoseFn`。`AsmStepRig`（L291–396）：物理平台分支把场景与定义的轴向设成 {1,1,1}，端口按 `virtualPoseOf` 取位姿。图像级 `AsmSceneRenderer`（h L20–28；cpp fromJson L157–200、objectWorld L226–233、worldToPixel L240–243、trueCalib L256–269、writeReferences L320–336、renderAt L338–357）。组合根 `AssemblyAssembler.cpp` L130–166 用 `trueCalib(…, Axis3{})` 补标定，L246–256 到位后重画；**Robot 运动分支（L262–272）不挂场景**，图像级只能靠 FakeRobot 的 responder 驱动。
- 加眼在手上：相机加 `bOnFlange`、`vOffset`；中心 = rotCenter(a) + R(sD·aD)·vOffset，转角 = rot0 + sD·aD；`worldToPixel` 加轴位参数（场景与渲染器两份）；`trueCalib` 法兰分支：H = scale·R(rot0 + sD·qD)，v = R(sD·qD)·vOffset；参考图在约定位姿上画；`fromJson` 加键。
- 加料盘拾取：`AsmSimTrayPart{vWorld, dDeg, bHeld, vInTcp, dDegInTcp}`；抓取时 vInTcp = R(−sD·aD)(part − rotCenter(a))，之后随 TCP 走；`Bind` 加 Tray；抓取触发：步进夹具挂 `AsmSimStage` 到位回调，或 FakeRobot 收到 GRIP 行；真值：抓取时 TCP 与示教抓取点之差。

## 5. 随动安装（Follow）与固定相机假设

- `AsmTypes.h` L35–38 `AsmMount{Fixed, Follow}`；`AssemblyDef.cpp` L705–708 validate 拒任何平台的随动（原因写 Q10）；读写 L247–251、L266。
- 依赖固定相机：`AsmCreate.cpp` L364–371「随动」灰（Q10）；`AsmWizardPage.cpp` L480–495 只勾「固定」；`AsmPositionTable.cpp` L157–166 随动项禁用；`asmCalibTargets` 只认对象位置、九点拟合用正步长；`asmPixelToWorld` 只走 SepFix、目标轴修正按 NoMove、`a0 = vecObjAxis.back()`（`AsmCompute.h` L4 写明只支持 XYD + 固定相机）；`AsmMachine.h` L6–8 机台系与轴位无关、视野按静态框画（cpp L46–120）；`PrecisionWiring.cpp` L221 `bMarkMoves` 要求固定安装；存标定的「目标沿用对象」（`AsmToolsCalib.cpp` L428–437）；场景、渲染器、自动补标定只有固定相机；`AsmStepCore.cpp` L56–64 拍前读一次轴位、一拍里所有位置共用；ADR 0008 L10–11。

## 6. BV 拾取（02 §2.3.10 / §2.10.1、S-PK-01、03）

- 拾取标定（相机随轴）：轴走 +δ、Mark 在图里表现为 −δ；ShareXY 的 XY 段 10 点：基、(−,−)、(−,0)、(−,+)、(0,+)、(+,+)、(+,0)、(+,−)、(0,−)、基；D 段 4 点；ShareXYD 12 点：前 9 点同上，然后 (0,0,−dD)、(0,0,+dD)、基，并叠加标定方向取反（XAT:1979-1997）；拟合：平台向量取走位位移的相反数，M_b（B）= (0,0)，α（φ）= 0，结果复制到同扩展组全部 Mark；D 段求中心：用 I10 / I11 / I12 和已提交的 H，M_b = (M₊ + M₋)/2；换算 P = M_b + O + H(u−m)，O = s⊙Q（SepFix）或 s⊙a（ShareXY / XYD）；缺陷：ShareXYD 不计相机随 D 转（XAT:626-627）；5 点 2×2 用正向位移，与 9 点相反（02-Q8，不实现）。
- 示教（S-PK-01，XAT:41-506）：M = (P0+P1)/2，u = (P1−P0)/|P1−P0|，n = (−u_y, u_x)；K = s⊙K_axis（含 D：k_d' = s_D·k_d）；off = ((K−M)·u, (K−M)·n, k_d')；角度槽 0 / 90 / 180 / 270° → 0..3；XY 平台：off = K − M̄，写满 4 槽；XYD 只支持 2 个 Mark；源码在 dx==0、dy==0 或 ΔX==0 时直接失败（实现伪影，应修）；可选 `EnablePickPosUpdate`（只在槽 0）把 off 加进活动标定的 B（坐标系混用）。
- 拾取对位（FALP，XAT:846-1290）：象限 φ = |Norm(θ_img,Mark0)|：≤45 → 0，(45,135] → 1，(135,225] → 2，(225,315) → 3，其余 → 0；补偿号 = 开了区域补偿 ? 当前序号 : 4e + 象限，按 Mark 坐标系补偿；K_t = M_obj + off_x·u_obj + off_y·n_obj；K_c = s⊙（对象 Mark1 的拍照轴位）；K_b = s⊙（示教拾取轴位）；Δθ = SN₉₀(∠(L_bench, L_obj)) ∈ [−90°, 90°)；平台偏差 ΔX = K_t.x − K_c.x，ΔY = K_t.y − K_c.y，ΔD = K_b.d + Δθ − K_c.d（只移 XY 时 ΔD=0）；产品偏差 = 示教 Mark 中点 − 实时 Mark 中点；FALP 回复：基准 B_k，Δ = A − B_k，超限按 Δ 判；开相对偏差时回 Δ，否则回 A；单结果版只支持两位置；`PickMoveSearchMark` 要与拍照方式一致；固定相机时 FALP 内部重拍。
- 指令与缺陷：FDRP（64/74）一步示教（读 PLC 轴位当拾取基准、拍对象、计算落盘；X-24 / 03-D5：角度号被当成通信口，不开扩展时 4 个角度都写进槽 0）；FDRS（203）分步示教（1 拍、2 取轴、3 算；未知功能号回成功 D19）；FALP（38/29）拾取对位（空盘编码成失败 X-30 / D13；多结果版失败时置触发条件写反 D12）。Quartz 现状：S-PK-01..05、S-CAL-18、S-OUT-08 都在 P3，没做。

## 7. 工具偏置（TCP 相对法兰）

- 全库没有任何工具偏置；`RobotParam`（`AlignStage.h` L95–100）只有 sign、vBase、dRMin、dRMax；设计口径：旋转中心 = 控制器当前工具的 TCP 轴线（L94；ADR 0016 第 1 条）；眼在手外时夹爪到 Mark 的偏置已被 B 吸收。
- 逆解分支（`AlignStage.cpp` L427–439）：out = sign ⊙ pose；余量 0 时核 `robotReachMm`。
- 落点：控制器用法兰坐标时，逆解 Flange = sign⊙(x,y) − Rc(Rz)·t，正解（L468–472）反过来；`robotReachMm`（L479–483）改为核法兰 / 腕点；`validateStageParam`（L362–372）问题种类末尾追加；JSON（`AssemblyDef.cpp` L196、约 L482）、`AsmCreate` 的 `platformText` L61 / `sameStage` L159、向导参数区 `AsmWizardPage.cpp` L378、机台示意跟着加字段；放在 AlignStage 里，`AsmStageMotion` 对 Sim / Plc / Robot 三种运动输出一并生效（`AssemblyAssembler.cpp` L228–289）；`AsmRobotDrive` 不用改（`{x}{y}{rz}` 格式化在 `AsmRobotProtocol.cpp` L192–203）。
- 陷阱：`stageForward` 不展开 Rz——控制器给 ±180°，逻辑 D 会跳 360°，拾取的 90 / 180 / 270° 槽一定会碰上（驱动里的 `angleDiffDeg` L34–39 只用在到位判定）；平台系 Y 向下、D 顺时针为正，控制器右手系——旋转工具向量要统一在一个系里做。

## 8. 工艺模板与主干

- `AssemblyDef.h` L120 `strTemplate="guidePlace"`；读 L435、写 L557；validate L674–676 只收 guidePlace。
- 主干生成不看模板：`guidePlaceSpecs`（`AsmTrunk.cpp` L49–73）→ `presentSpecs`（L96–103，只有闭环、复检两段可选）→ 连线 L107–122 → `generateTrunk`（L225–270，门整体锁参数、拍照工步锁 role）；`trunkMatches`（L272–318）与装配前 `upgradeAssemblyTrunks`（L186–204）拿生成器结果比，结构不一致时装配前自动重生成。
- 段与动作：`AsmSection` 0..5（h L59–66）；`sectionRuns / sectionField / sectionPresent`（cpp L133–169）；`trunkSteps` 只循环到 Calibrate（L216）；头节点 `AsmToolsAction.cpp` L23、L42–43、L63、L85。
- 向导：`asmTemplateChoices`（`AsmCreate.cpp` L342–352）pick / place 灰（「在 Q9b 提供」）；`AsmWizardPage.cpp` L224–245 只处理 guide（强制勾上）与 recheck（→ `sections.bRecheck`）；模型里没有 `setTemplate`；`applyAssemblySettings` 模板取方案现行那份——**向导现在改不了模板**。
- 加拾取模板要动：模板值（如 "pick"）进 validate；`presentSpecs` 按模板分派新规格表（拍对象（料盘相机）→ 像素转世界 → 拾取求解（S-PK-01）→ 判定 → 运动输出（绝对拾取位姿，不闭环），再加示教段）；新动作 `PickTeach=7`（`actionFromInt` 只认 1–6：`AsmTypes.cpp` L77–79；`AsmPlcPoller` L186、`AsmTriggerHub` L69、`AsmRobotListener` L23 / L55 跟着改）；新工具类型与注册；示教数据按品种存，建议放 `AsmVarsData` 新键（h L37–60，有 `extra`，往返不丢）。

## 9. HALCON 手眼

- src 里 0 处（只有体检的步名 HandEye）；现有用法：`CalibSolver.cpp` `CreateCalibData("calibration_object",1,1)` L414 / 647 / 731 / 873，`SetCalibDataCamParam`、`SetCalibDataCalibObject`，`FindCalibObject` L119 / L128，`SetCalibDataObservPoints` L900，`CalibrateCameras` L456 / L904，`GetCalibData` camera params（L458 / L906）、calib_obj_pose（L472）、calib_obj x/y（L148、L516）；`CalibQuality.cpp` L80、L247–248；公开接口 `CalibSolver.h` L150–217。
- HALCONROOT = `E:\DevelopmentTools\halcon\MvTec26\HALCON-26.05-Progress`；文档 `doc\html\reference\operators\calibrate_hand_eye.html`（同目录 `hand_eye_calibration.html`、`set_calib_data.html`、`get_calib_data.html`）；示例 `examples\hdevelop\Calibration\Hand-Eye\` 下 `calibrate_hand_eye_scara_{stationary,moving}_cam.hdev`、`…_scara_stationary_cam_approx.hdev`（无标定板、≥4 个 TCP 触点，相当于现有 N 点标定）、`pick_and_place_scara_stationary_cam.hdev`、`check_hand_eye_calibration_input_poses.hdev`；过程库 `procedures\general\hand_eye.hdpl`。
- 关键参数：`calibrate_hand_eye( : : CalibDataID : Errors)`（C++ `void CalibrateHandEye(const HTuple& CalibDataID, HTuple* Errors)`）；Errors 4 元 [平移 RMS, 旋转 RMS, 平移最大, 旋转最大]（单位跟输入位姿，一般米；角度为度）；Setup `hand_eye_moving_camera` / `hand_eye_stationary_camera` / `hand_eye_scara_moving_camera` / `hand_eye_scara_stationary_camera`；优化 `set_calib_data(ID,'model','general','optimization_method', linear / nonlinear / stochastic)`（stochastic 建议 ≥25 个位姿）；工具位姿 `set_calib_data(ID,'tool',i,'tool_in_base_pose',Pose)`；结果：相机在手上 `tool_in_cam_pose`、`obj_in_base_pose`，相机在手外 `base_in_cam_pose`、`obj_in_tool_pose`。
- SCARA 限制：必须先标好内参（手眼时从不内部标定）；Z 平移歧义（内部把 obj_in_base 或 obj_in_tool 的 Z 置 0）。位姿数量：至少 3 个、建议 ≥10；关节机械手要转 30–60° 以上、至少两根转轴；SCARA 一根转轴、转角也要大；已标过内参时可用 `excluded_settings='params'`。

## 10. 补充摸底：体检第 6 步与向导第 3 步（Q9b 工作树 @ a897976，子代理只读）

### 10.1 体检第 6 步「手眼」

- 声明：`PrecisionStep`（`src/01视觉内核/体检/PrecisionCheck.h` L16–26，HandEye = 6）；`PrecisionStepInfo`（L34–44，含 bNeedsMotion）；`PrecisionContext`（L51–64：bHasMotion、bHasCalib、bMarkMoves、bCalibResidual、bRequestable…）；
  `PrecisionThresholds`（L69–83，`dHandEyeUm = 10`，JSON 键 `handEyeUm`，PrecisionCheck.cpp L27）。`PrecisionParams`（`src/07适配层/PrecisionCheckJob.h` L107–119：nRepeat、dSettleAwayMm、nSettleMs、dTurnDeg 3、nShotsPerAngle 3、dStepUm 20、nSteps 5）。
- 钩子 `PrecisionHooks`（Job.h L69–104）：fnSnapMark(t, PrecisionMarkShot*, err)（shot：dPxX、dPxY、bPlat、dPlatX、dPlatY、strPlatWhy，L49–58）、fnBorrow / fnGiveBack、fnCurrentAxis、
  fnMovePlatform(strAsm, axisStart, dx, dy, dDeg, err)、fnCheckMove（同签名只核不走）、fnCalibResidual、fnSleep。
- 步说明 `precisionStepInfo`（PrecisionCheck.cpp L83–152；HandEye L123–128 没设 bNeedsMotion）；**bNeedsMotion 只是元数据**（只有 TestPrecisionCheck.cpp L56–61 断言 `{4,7,8}`）；
  分派写死在 Job.cpp L147–151，**`runMotion` 内部 else 默认是 stepLinearity（L420–422），加走位步必须加分支**。
- 适用性 `precisionApplicable`（PrecisionCheck.cpp L154–195）：走位三步（L168–177）判 bAsm、bHasMotion、bHasCalib、bMarkMoves、bRequestable；HandEye（L185–189）只判 bHasCalib、bCalibResidual。
  标志在 `PrecisionWiring.cpp` `contextOf`（L199–258）：bMarkMoves（L221）= 对象位置且固定安装；bCalibResidual（L223–227）。
- fnSnapMark（Wiring L397–480）：标定按「相机 + 角色」取（L425）；先读轴后拍（L428–435）；换算 `imageToPlatform(calib, def.platform, Traditional, img, axis)`（L467–470），**目标位置不做目标轴修正**。
- fnMovePlatform / fnCheckMove（Wiring L581–643）：(dx, dy, dDeg) 是平台坐标里**相对起始轴位**的增量（不累加），`absoluteTargetAxis(Pose{dx,dy,dDeg}, axisStart, def.platform, …)`；
  限位按 `platformOffsetDisplay` + `isAxisMoveOverRun(…, def.limits)`（缺省 ±5 mm / ±5°）；物理平台（含机械手）再 `stageInverse`（机械手核工作范围）。回起点跳过预检。
- 界面参数（`src/09界面/精度体检/PrecisionCheckPage.cpp` L344–413，HandEye L411 没参数；阈值 L450–452）；保存在 `<资产目录>/precision.json`（PrecisionPageController.cpp L234–257，参数键 L60–94），装配工位名下各位置共用。
- 用例：`TestPrecisionJob.cpp` 夹具 FakeStage（L38–98：实走 = cmd×(1+dScaleErr) − 间隙；shot() 给平台坐标 P = 世界 − (真中心 + ptCalibErr + cmd)、像素 = 100 + P×100）、AsmRig（L101–134）、endsAtStart（L157–161）；
  第 7 步 L191、第 8 步 L236、预检 L871；第 6 步旧口径在 L459 用例的 L490–509。图像级 `TestPrecisionWiring.cpp` L127–224（第 6 步 NotApplicable，L153、L221–223），UVW L517–572，限位 L483–513。
  建议：FakeStage::shot() 注入 H 误差 `P = P0 + (I+E)·实走 − cmd`，九宫格读出 E。

### 10.2 向导第 3 步与钩子

- 行 `AsmWizardCalibRow`（`src/09界面/装配/AsmWizardModel.h` L32–37：strTitle、strStatus、bDone、bCanCalib，**没有 key**）；输入 `AsmWizardCalibKey`（`AsmWizardHooks.h` L22–27）。
  `calibRowsOf`（AsmWizardModel.cpp L493–557）：目标行在相机没有对象位置时 bCanCalib=false（L520–524）；旋转中心行 L545–549；手眼行 L551–555（「Q9b 提供」）。用例 TestAsmWizardModel.cpp L195–231。
- 页面 `buildStep3`（AsmWizardPage.cpp L695–733：2 列只读表 + 「全部开始」）、`syncStep3`（L1242–1263）、`onCalibStart`（L1445–1460，fnFire(…, Calibrate)）、`onCalibTick`（L1462–1479）、
  `refreshCalibGate`（L1396–1407，至少要有一个对象位置）。测试入口 calibRowTexts（h L71）、pressCalibStart（h L89）。
- 钩子 `AsmWizardHooks`（h L30–63）全部只在界面线程调；main.cpp 接线 L1878–1987（fnFire L1918–1929、fnStatus L1930、fnCalibKeys L1932–1959）。
- 位置 API（AsmWizardModel.h L76–82）：def / setDef / positionCount / setPositionCount(1–16) / setPosition；`newRow`（cpp L565–579：目标、对象交替）。第 1 步表（AsmWizardPage.cpp L459–476、
  `rebuildPositionTable` L1154–1201；用途下拉 L1177–1186 只有目标 / 对象）。另一张 `AsmPositionTable`（6 列，用途下拉 cpp L146–147）。
- 逐行按钮可照对位窗口「虚拟对象」页（`src/09界面/对位页/AlignWindow.cpp` L1305–1323 setCellWidget + lambda 捕获行号）与向导第 4 步「去训练」（AsmWizardPage.cpp L1268–1288）。
- 读当前轴位：不阻塞的缓存 `AsmStatusView.vars.axisCurrent`（AsmVars.h L49，只在拍照时写）；实时读 `s_pAsmAsm->runtime(st)->motion()->currentAxis`（阻塞设备 I/O，机械手是 GETPOS 一问一答），
  `hub()` / `runtime()` 只许在界面线程查（PrecisionWiring prepare L82–114 的做法：界面线程拍快照，作业线程读）。

## 11. 补充摸底：加 `AsmRole::Calib = 2` 的全部落点（Q9b 工作树 @ a897976，子代理只读）

标记：【BUG】加了就出错；【需处理】要显式处理或定口径；【无害】维持。

### 11.1 最要紧的 6 处

1. `AssemblyDef.cpp` L78 / L264 `roleKey` 二分：Calib 写盘成 "target"——**数据损坏**；读（L240–245）只认 target / object，不认识的整份 fromJson 失败。
2. `AssemblyDef.cpp` L702 点号 1–8 拒 0；L880 `points()` 收进 0 → L717 配对与 `AsmStepCore.cpp` L272 计算都去找「点 0 的目标 / 对象」。
3. `AsmCalibStore.cpp` L305 `keyOf` 二分：Calib 落到「相机/target」；所有 `calibFor(p.strCamera, p.eRole)` 读写目标那份（标定指纹、体检、演示自动标定）。`keyLooksRight`（L181–186）只认两种，
   不认识的键整份清空另存 .bad——**不引入 "calib" 键**（老版本会丢全部标定）。
4. `AsmCalibCore.cpp` L88 只认 Object；`AsmToolsCalib.cpp` L417–452 存键与作废目标 Mark 要按来源改。
5. `AsmPositionTable.cpp` L146–153 用途两项、点号 1–8；L191–192 读回时任何一格编辑都把 Calib 读成 Target、点号成 1。
6. 自动补行：`AsmPositionTable.cpp` L329 把 Calib 当对象记账；`AsmWizardModel.cpp` L568 按行号单双数定用途。

### 11.2 01 视觉内核 / 装配

- `AsmTypes.h` L78–80 位置上限 16 含 Calib（定口径）；`AsmTypes.cpp` L68–75 `roleText` 缺分支（C4062 警告、返回 "2"），用到它：AssemblyDef L729/735、AsmStepCore L24/276、AsmMachine L53/141/146/154、AsmStageBoard L264。
- `AssemblyDef.cpp`：L690–692 位置数；L702–704 按用途分开校验（Calib = 0、其余 1–8）；L716–737 配对跳过 Calib，全表只有 Calib 时要「至少一对目标 / 对象」；L854–868 卡槽拒挂在 Calib 上；
  L880–886 `points()` 只收目标 / 对象；L888 `position(eRole, nPoint)` 无害。
- `AsmTrunk.cpp` L20–27 审计文字二分（Calib 记成「对象,点0」）；L85–87、L360–424 无害（Calib 也得到位置工位）。
- `AsmToolsSteps.cpp` L104–118 / L143–145 拍照工步 role 参数 {0,1}（不加 2）；`AsmStepCore.cpp` L34 入口拒 Calib（点 0 写进 mapObjects 会让变量文件读盘失败，AsmVars.cpp L186）。
- `AsmCalibCore.cpp` L78–99 标定来源；`AsmToolsCalib.cpp` L417–452 存键与作废。
- `AsmCalibStore.cpp` L342–361 `migrateLegacy` 迁移时跳过 Calib；`AsmRuntime.cpp` L258–285 标定指纹跳过 Calib（否则增删标定点让 EWMA 当成标定换了作废）；L48 open 时 migrateLegacy。
- `AsmMachine.cpp` L99–103 把 Calib 当目标（L123 误报「没有目标那份标定」）；L111–118 视野框要不要标 Calib（定口径）。
- `AsmSlots.cpp` 无害（靠 validate 拦卡槽）；`AsmAutoTune.cpp` L16–38 建议跳过 Calib；`AsmCreate.cpp` 无害。

### 11.3 09 界面

- `AsmPositionTable.cpp`：L146–148 加「标定点」；L191 读回；L152–154 / L192 Calib 行点号框禁用固定 0；L284–290 摘要「N 点」不数 0；L326–344 补行跳过 Calib；L420–426 setRole(Calib)。
- `AsmWizardPage.cpp`：L1177–1185 用途下拉（`Target?0:1` 把 Calib 显示成对象）；L1188–1195 点号框；L1396–1406 标定按钮门（对象或标定点任一即可）；L445–446 位置数滑块提示；L1270–1287 训练按钮含 Calib（需要）。
- `AsmWizardModel.cpp`：L20 `roleWord`；L493–557 `calibRowsOf`（只有 Calib 的相机不出行、「目标 + Calib」仍显示要标定板、旋转中心只看对象相机）；L565–578 `newRow` 按现有非 Calib 行推算；L139–145 setPositionCount 从尾部删（定口径）。
- `AsmStageBoard.cpp` L261–265 卡槽位置下拉阶段 1 排除 Calib；`AsmBoardRows.cpp` L401–406 缺省卡槽位置回退跳过 Calib；`TemplateEntries.cpp` L100–103 / L153–161 显示「标定点」不写点号（仍列出供训练）。
- 编辑器 NodeItem / FlowCanvas 的 eRole 是别的枚举，无关。

### 11.4 10 应用

- `AssemblyAssembler.cpp` L139–166 演示自动标定按 `p.eRole` 读写——跳过 Calib；L194 validate 失败整站装不上。
- `PrecisionWiring.cpp`：L149–157 体检为每个位置建测量对象（Calib 在生产时不在视野里，第 2 步会报没找到——定口径）；L218/225、L425、L658/663/678 按 eRole 取标定（Calib 映到存键约定）；
  L221 `bMarkMoves` 改为 Object 或 Calib；L547 拍照阶段（Calib → AsmShot::Calib）。
- `main.cpp` L1932–1947 向导解析标定键（不引入 calib 键就无害）；AsmMachineWiring L100 migrateLegacy。

### 11.5 tests

- 构造位置的辅助：TestAsmDef.cpp L33、TestAsmTrunk.cpp L36、TestAsmCalib.cpp L37、TestAsmVars.cpp L350；夹具 `bTarget ? Target : Object`：AsmTestSupport.h L336、AsmImageRig.h L72 等。
- 按 `pos.eRole` 写标定的夹具（加 Calib 会写进目标键）：AsmTestSupport.h L346、TestAsmUi.cpp L251、TestAsmEwma.cpp L449、TestAsmRobotAssembler.cpp L144、TestAsmReplay.cpp L133。
- 锁定二分法、要同步改的用例：TestAsmDef.cpp L150–167、L182–213；TestAsmCalib.cpp L120–143；TestAsmVars.cpp L410；TestAsmWizardModel.cpp L105–139、L195–231；TestAsmUi.cpp L1262–1268；TestAsmTrunk.cpp L203–204；TestI18n.cpp L85。
- 向前兼容：带 "calib" 用途的方案在老版本里整站失效（fromJson 失败）——写进 ADR。
