# Q2 调研：对位数学、标定与 FACO 求解链

> 只读子代理 10-11 调研原文（分支 worktree-q2-align-bface，基于 main 50e0ad3）。行号会随代码变，用前核对。

下文只写"文件名:行号"（全仓文件名唯一）。目录对照：
- `数学/` = `E:\DevelopmentTools\Quartz\.claude\worktrees\q2-align-bface\src\01视觉内核\对位\数学\`（`引擎/`、`配置/` 与它同级）
- `装配/` = `…\src\01视觉内核\装配\`
- 粗定位 = `…\src\06检测工具\48粗定位\`
- 用例 = `…\src\tests\`

## 1. 标定
**结论：** 数学库只有一套 XYD「九点 + 旋转中心 + 求精」，全是纯函数，可以直接复用。所谓"12 点"就是 9 点拟合 H，第 9、10 点正反转 Δθ 求旋转中心，第 11 点回基准，没有另一套 12 点算法。手眼和其它平台一律返回 NotSupported。

- **走位：** `generateCalibMovePositions(base, CalibParam, PlatformParam, CalibMoveOption, vector<Axis3>*)`，AlignCalib.h:61；`lineDriveDelta` 在 :50。
- **九点 + 中心：** `calibrateNinePoint(vector<Vec2> img, CalibParam, Axis3 base, HomographyDof, CalibInfo*)`，AlignCalib.h:83。
  - H 由名义步长拟合，不用回读的轴位（AlignCalib.cpp:305-309）。
  - φ 恒写 0（AlignCalib.cpp:341）。
  - 单独求中心用 `calcBenchMarkPlatformPos`，:73。
- **求精：** `isRefineApplicable` :92、`generateRefineMovePositions(base, vBenchEstimate, deg, plat, opt, out)` :99、`executeRefine(3 个像点, deg, CalibInfo*)` :115。
- **评价 / 诊断：** `evaluateCalibXyd` :211、`diagnoseCalibXyd` :240，两者都要 12 个存档像点。
- **H 工具：** `fitHomography` AlignHomography.h:35、`projectH` :39、`inverseProjectH` :45。
- **像素→世界：** `imageToPlatform(CalibInfo, PlatformParam, CalibMarkPatternMode, CoordPos img, Axis3 axisCur, CoordPos* out, const Axis3* benchOverride=nullptr)`，AlignPixelToPlatform.h:49。
  - 公式 P = B − Z(s⊙(a−Q)) + H(u−m)；角度 θ = θ_img + φ，不规范化。
  - 另有按槽号的 `imageToPlatformSlot` :74，逆变换 `platformToImage` :103。
- **CalibInfo 字段（AlignTypes.h:340-360）：**
  - h：像素偏移 → 平台偏移
  - B（vBenchPlatform）：基准 Mark 相对旋转中心的平台坐标
  - m（vBenchImage）：基准像点
  - Q（axisBench）：标定基准轴位
  - φ（dImageToPlatformDeg）、bValid
  - arrObjectImg[12]：走位像点存档
  - vRefineOffset：求精增量
  - 其余字段是 P6 的往返保留。
- **存储有两套：**
  - 对位侧 AlignCalibRecord（AlignCalibRecord.h:40）：文件 `recipes/align/<工位>/calib/NNN.json`，按品种存，槽号 c = i + N·e。键 positions[] 在 .cpp:96-107，slots[] 在 :246-267（valid/h/benchPlatform/benchImage/axisBench/imageToPlatformDeg/objectImg/refineOffset/evaluation…）。
  - 装配侧 AsmCalibStore（AsmCalibStore.cpp:45-64、137-139）：文件 `recipes/assembly/<工位>/calib.json`，结构 `{version:1, positions:{位置名:{h[9],B[2],m[2],Q[3],phi,valid}}}`。不分品种，**不存 12 像点、求精量和评价**。

## 2. 求解链
**结论：** FACO 的顺序在 `AlignEngine::runAlignment`（AlignEngineAlign.cpp:259）里，每一步都是对对象 / 目标两组 CoordPos 调一个库函数，可以拆开单独调。

- **链路（AlignEngineAlign.cpp 行号）：**
  1. 标定槽检查 342-365，两侧定位 OK 检查 366-378
  2. 对象像素→平台 `objectPlatformPosForAlign` 400
  3. 对象重构 `restructPoints` 420
  4. 补偿 `applyOffsetCompensation` 468
  5. 目标像素→平台 `imageToPlatformSlot` 507，加目标轴修正 `targetAxisCorrection` 546-551
  6. 目标重构 557；八字 570-593；目标补偿 596；目标固定补偿 599-602
  7. 求解 `solveAlign` 609
  8. 输出：a0 + `computeAlignOutputs` 618-628
  9. cmdFaco 里再做：超限（判 C + 目标补偿）836-843，一次对位精度 852
- **求解：**
  - `solveAlign(obj, tar, AlignLayout, AlignSolveParam, PlatformType, bInner, AlignSolveResult*)`，AlignSolve.h:211，只收 1v1–5v5。
  - `solveGeometry(Pose obj, Pose tar, param, type, bInner, Pose* prod, Pose* plat)` :160。
  - `solveOptimizePoints(vector<Vec2>, vector<Vec2>, AlignMoveType, PlatformType, RigidMethod, Pose*, Pose*)` :176；刚体 `rigidTransform` / `rigidTransformProduct` 在 AlignRigid.h:29/35。
  - **库里没有"单点 + 角度"求解**：1v1 的 θ 恒为 0（AlignSolve.h:60）。
- **补偿：** `applyOffsetCompensation(obj, layout, solve, OffsetCompensationParam, out, applied*)`，AlignOffset.h:144，参数结构 :114-123。
  - 只处理 alignPairCount 个点；补过的点角度清零（K-05，:140）。
  - 另有 `composeOffset` :82、`addTargetOffsetToDelta` :185。
- **输出 / 超限：** `computeAlignOutputs(prodRaw, platRaw, OutputContext, AlignOutputs*)`，AlignOutput.h:79；`isAxisMoveOverRun(Pose C, AxisMoveLimit)` :106（带符号、严格不等）。
- **精度：** `isAlignPrecisionFinished(prod, plat, AlignPrecision)`，AlignIterate.h:41（|v| ≤ ε）；`isAlignFinished` :36；`decideIterateRound` :88。

## 3. 装配现状
**结论：** 整条链压在纯函数 `computeAssembly` 里，四个工步只是"读引擎变量 → 调它 → 写结果表"。

- **签名与结构体：** `AsmErr computeAssembly(const AsmComputeIn&, AsmComputeOut*, QString*)`，AsmCompute.h:43。
  - AsmPointIn{nPoint, bValid, img, axis, calib, strPosition}
  - AsmComputeIn{vecTargets, vecObjects, plat, offset, limit}
  - AsmComputeOut{out(P/C/O/A), bOverrun, nBranch, nPoints}（:16-40）
- **内部顺序（AsmCompute.cpp）：**
  1. 对象换算 77-85
  2. 补偿，只在 N=2..5 做，86-97
  3. 目标换算 + 轴修正（不分离、目标不随平台）98-117
  4. 求解：N=1 自拼 Pose 调 solveGeometry 123-128；N=2..5 调 solveAlign 129-135；N=6..8 调 solveOptimizePoints 再 SN 136-148
  5. a0 取对象轴位最后一个，算输出 152-160；超限判 C 161
- **computeFromVars**（AsmStepCore.h:28；实现 .cpp:92-130）：按点号取引擎变量里的 Mark，标定按位置名取；算成功后写回 axisOutput 和 poseProduct。
- **四个工步（AsmToolsSteps.cpp）：**

| 工步（节点名） | 参数 | 输出（结果表键 = 节点名.字段） | 行号 |
|---|---|---|---|
| 拍照定位·目标 / ·对象（AsmCapture） | role（隐藏）、timeoutMs | point/position/x/y/angle/score/found 列表（轴名 position）、axisX/Y/D、ok、err | 164-189 |
| 对位计算（AsmSolve） | 无 | dX/dY/dD、cX/cY/cD、moveX/Y/D、axisX/Y/D、overrun、ok、err | 214-228 |
| 闭环对位（AsmClosedLoop） | maxTimes、precX/Y/D、两个超时 | loops、converged、dX/dY/dD、axisX/Y/D、ok、err | 262-281 |
| 复检（AsmRecheck） | tolX/Y/D、timeoutMs | dX/dY/dD、ok、err | 398-412 |

## 4. 标定走位
**结论：** FCLB 是引擎里的一段顺序脚本。可复用的是走位生成和求解这些纯函数；下发和拍照是引擎私有的，不能直接拿来用。

- **cmdFclb**（AlignEngineCalib.cpp:97）流程：
  1. 只做 nMarkType=1（对象 / 平台标定），107-117。
  2. 基准轴位 Q：指令带了就用，否则读 PLC 的 B+14，143-149。
  3. 生成 12 个走位，186。
  4. 逐点：`driveMmva` → 等 100 ms + 搜索延时 → `calibSnap`，198-217。calibSnap 用位置的**专用标定节点**、只用模板 0（:55-57）。
  5. `calibrateNinePoint`，219。
  6. 求精 nRefineTimes 次：每次按**当前 B** 重新生成 3 个走位，下发、等 500 ms + 延时、拍照，再 `executeRefine`，227-268。
  7. 评价 274-283；后处理 286-363；`saveCalib` 落盘 366；作废该位置的目标缓存 374-378。
- **cmdFcci**（:387）：`copyCalibInfo` 后落盘。
- **复用边界：** `driveMmva`（AlignEngine.h:484）绑在 BV 协议链路上；装配侧对应的是 `IAsmMotion::moveAbsolute`（AsmMotion.h:14），**只有绝对量**，标定的相对量模式不能直接用。

## 5. 定位节点
**结论：** 只有一个节点类型 `BvRoughLocate`（BvRoughLocateTool.h:62，显示名"BV 粗定位"）。精定位不是独立节点，而是它内部按模板 toolType 跑的一段：`runFineStage` 在 BvFineStage.h:49；101 = 只粗定位，102/103/104/105/302 = 粗定位后再卡尺找线 / 找圆。

- **参数**（BvRoughLocateParams.h:24-46）：
  - 节点级：imageFrom、candStart/candEnd/candMask、gamma、product/products、rotation 等取图变换
  - 模板级：mode、refImage、modelRoi、searchRoi、acceptScore、toolType、fine
- **输出**（BvRoughLocateTool.cpp:127-172）：x = 列、y = 行（px）、angle（度，BV 正向 = −φ_HALCON）、score、aux0–3 的 x/y/angle、auxMask、candidate、err、errText、imageWidth/Height、found、多结果列表。
- **位置工位：** `makePositionStation`（AsmTrunk.cpp:256-274）建"图像源"（ImageSource）→ "Mark"（BvRoughLocate，未训练）。端口按 AlignPortKeys（AssemblerPositionPort.h:60-110）取值；装配只留 x/y/angle/score/ok 进 AsmMark（AsmStepCore.cpp:57-67）。

## 6. 黄金值
**结论：** 要保住两类：装配与 AlignEngine FACO 逐位相等，以及数学库的规格样例。

- **逐位比对：** TestAsmVsAlignEngine.cpp:47。N=2/4，拍目标 → 平台动 (0.5,−0.3,0.2) → 拍对象 → FACO，用 `==` 比 A/P/O 全部分量和 C 的 x、D。**C.dY 漏比**（:104-105）。
- **计算核心：**
  - TestAsmCompute.cpp:46：N=1/2/4/6 摆到 A 后残差 < 1e-6 mm/°，P.dDeg == sD·(−0.8)。
  - 同文件 :66（目标在别的轴位拍）、:103（补偿只收 2–5 点）、:126（超限严格不等）。
- **闭环 / 图像级：** TestAsmLoop.cpp:21；TestAsmAssembler.cpp:180（图像级，N=1 角度 < 0.1°，其余 < 0.005）。
- **标定：**
  - TestAlignCalib.cpp:107 / 153 / 197：走位、直线驱动、相对量。
  - :297：旋转中心 B = (−11.769328, 3.252968)，±2e-5。
  - :335：求精结果 (−11.76933, 3.252974)。
  - :434：H 逐元素 ≤ 5e-5。
  - TestAlignEngineLoop.cpp:105（FCLB 12 次下发 = 生成器输出）、:266（σ 0.05 px：H 逐元素吻合，B ≤ 0.05 mm）、:341（标定后 FACO 收敛）。
  - TestAsmVars.cpp:203：标定存取往返逐位相同。

## 7. 拆成五个节点最容易出问题的点
1. **跨触发的中间量。**
   - 结果表每轮新建（ResultTable.h:13-14），而拍目标、拍对象、计算是三次触发（AsmVars.h:3-4）。
   - 目标轴修正要用对象拍照轴位（AlignPixelToPlatform.h:139-147），所以拍对象之前，目标的世界坐标定不下来。
   - 像素→世界、补偿、求解应在"计算"那一次里从引擎变量现算，不能靠上游节点的结果表字段传。
2. **单点角度与 φ。**
   - 真标定写 φ=0，而换算出的角度 = 像素角 + φ（AlignPixelToPlatform.cpp:99）。
   - 测试用的 trueCalib 把 φ 设成相机转角（AsmTestSupport.h:164），而且同一点的目标和对象共用一台相机（:118）。
   - 所以真标定下、目标和对象用不同相机（或 H 带镜像）时，N=1 的角度差会错一个相机转角，或者符号反。
   - 标定求解节点要从 H 求出 φ。另外补偿会把角度清零（K-05），会吃掉单点的角。
3. **N 个位置的数组。**
   - 每个点是 CoordPos：主点、角度、4 个辅助点和 4 个辅助角（AlignTypes.h:91-96），在结果表里要拆成同轴名的平行列表（FieldDesc.h:11-17），按点号升序、目标对象等长。
   - 现在 A_obj 和 a0 都隐式取"对象最后一个轴位"（AsmCompute.cpp:99-102、155）。以后允许对象分次拍时，节点之间要显式传。
4. **原始量还是乘过 s 的输出量。**
   - 求解给的是原始量；精度判定比绝对值，用哪种都行；但超限带符号、上下限独立，必须判 C（AlignOutput.h:103-106）。
   - 直线驱动下 A.dD 是 mm，而 AsmSolve 的 axisD 单位写死成"°"（AsmToolsSteps.cpp:225）。
   - 角度区间不统一：solveAlign 是 [−180,180)，刚体和 lineAngleDeg 是 (−180,180]，需要统一归一化。
5. **标定节点。**
   - H 用名义步长拟合，仿真平台走到率 < 1（AssemblyDef.h:33）会把 H 标歪。
   - 开求精时每轮走位依赖上一轮的 B，"走位 → 求解 → 存"不是单向流水。
   - AsmCalibStore 不存评价要用的数据，重启后评价无法复算；而且按位置名存，位置改名标定就丢。
