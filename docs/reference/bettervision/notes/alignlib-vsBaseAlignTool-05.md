# alignlib-vsBaseAlignTool-05 对位算法基类（图像→平台坐标收尾、产品位姿 1v1..5v5、对位偏差求解、平台变换、错误码、自选点）

范围：`vsAlignTool10/vsBaseAlignTool.cpp` 37913–42413（UTF-8 BOM），全部逐行读完。
本段起点落在 `ConvertImagePosToCurPlatformPosMainPos`（37704 起）的中部；为理解上下文额外读了 37560–37912（属分片 04，不计入覆盖）。
辅助核对（只读）：`vsAlignBase.cpp:109`（`vfGetTransformRotateShiftPoint`）、`Include/svHomography.h`、`Include/svAngle.h`、`Include/svLine.h`（GBK，已转存 `_tmp/`）、`Include/vsAlignToolParam.h`、`vsAlignToolParam.cpp:3310-3330`、`VisionASM10/VisionAlignErrCode.h:150-159`、`VisionASM10/vsBaseVisionAlign.cpp:54073-54160`。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseAlignTool::ConvertImagePosToCurPlatformPosMainPos（后半） | 37704–38577（本段 37913–38577） | 单个图像点→当前平台坐标：分支一（目标/对象相机分离且不做轴标定）的 H 投影收尾+相机轴项；分支二（常规）完整流程 |
| vcBaseAlignTool::GetAlignProductPosAngle_1VS1 | 38580–38592 | 产品位置=点0，角度恒 0 |
| vcBaseAlignTool::GetAlignProductPosAngle_2VS2 | 38594–38770 | 两点：中心/基准1/基准2/辅助边/边对边交点 共 9 种 |
| vcBaseAlignTool::GetAlignProductPosAngle_3VS3 | 38772–38916 | 三点：质心或某点为位置，角度=θ01、θ02 平均 |
| vcBaseAlignTool::GetAlignProductPosAngle_4VS4 | 38918–39392 | 四点矩形：中线交点、长边对平均角、权重辅助圆、单角点基准、自选点 |
| vcBaseAlignTool::GetAlignProductPosAngle_5VS5 | 39394–40193 | 五点（4 角+1 圆）：按圆所在相机选矩形，中线交点/圆点为位置 |
| vcBaseAlignTool::GetAlignProductPosAngle | 40195–40297 | 按 m_iMarkNum 与是否分离分派到 1VS1..5VS5 |
| vcBaseAlignTool::GetAlginOffset | 40302–40866 | 对位总入口：选最优化/权重/几何算法，得产品偏差与平台移动量，并推算对位后对象/目标平台坐标 |
| vcBaseAlignTool::GetAlginOffset_Optimize_Weight | 40868–41153 | 5 点：去掉圆所在点，用其余 4 点做最小二乘刚体对位 |
| vcBaseAlignTool::GetAlginOffset_Optimize | 41155–41299 | N 点全部参与最小二乘刚体对位（产品偏差+平台移动量） |
| vcBaseAlignTool::GetAlginOffset_Geometry | 41303–41517 | 由对象/目标的单一位姿直接算偏差；含垂直模式、平台类型分支 |
| vcBaseAlignTool::PlatformTransformRotateShiftObject | 41521–41557 | 按平台类型对对象点做“绕原点转 θ 再平移 t”或仅平移 |
| vcBaseAlignTool::PlatformTransformRotateShiftTarget | 41560–41591 | XY+D 平台目标点绕原点转 θ，其余平台目标不动 |
| vcBaseAlignTool::PlatformTransform | 41593–41610 | 以上两者组合 |
| （注释掉）ExacuteBenchMarkFix ×2 / GetCalibCenterPlatformMovePosNum | 41612–41629 | 死代码注释块 |
| vcBaseAlignTool::GetCalibPlatformPickMovePosNum | 41634–41637 | 基类桩，返回 0（XY+D 拾取 XY） |
| vcBaseAlignTool::GetCalibCenterPlatformPickMovePosNum | 41640–41643 | 基类桩，返回 0（XY+D 拾取 D） |
| vcBaseAlignTool::GetCalibPlatformPickMovePos | 41646–41650 | 基类桩，返回空 vector |
| vcBaseAlignTool::GetCalibCenterPlatformPickMovePos | 41653–41657 | 基类桩，返回空 vector |
| vcBaseAlignTool::GetCalibPlatformPickMovePos_XYD | 41660–41664 | 基类桩，返回空 vector（相机装在 XYD 机械手） |
| vcBaseAlignTool::ExecuteCalibratePickSingleCamEX | 41667–41670 | 基类桩 FALSE（XY+D 拾取 XY 9 点 H 标定） |
| vcBaseAlignTool::ExecuteCalibrateCenterPickSingleCamEX | 41673–41676 | 基类桩 FALSE（XY+D 拾取 D 标定） |
| vcBaseAlignTool::ExecuteCalibrateXYSingleCamPickEX | 41679–41682 | 基类桩 FALSE（XY 拾取 9 点） |
| vcBaseAlignTool::ExecuteCalibrateXYSingleCamPick | 41685–41688 | 基类桩 FALSE（XY 拾取 5 点） |
| vcBaseAlignTool::ExecuteCalibrateSingleCamXYWholeDmCodeBoardBoardToPlatPick | 41691–41694 | 基类桩 FALSE |
| vcBaseAlignTool::ExecuteCalibrateSingleCamWholeDmCodeBoardBoardToPlatPick | 41697–41700 | 基类桩 FALSE |
| vcBaseAlignTool::ExacuteBenchMarkPick | 41702–41707 | 基类桩 NULL |
| vcBaseAlignTool::ExecuteAlignPick | 41709–41712 | 基类桩 FALSE |
| vcBaseAlignTool::ExeBendInsInfoCalcu | 41714–41717 | 基类桩 FALSE（折弯检测） |
| vcBaseAlignTool::SetBendAlignProcess | 41719–41722 | 基类桩，空 |
| vcBaseAlignTool::GetAlignErrInfo | 41723–41800 | m_nAlignErrNum(-1..-10)→“Err:%d ”+中文描述 |
| vcBaseAlignTool::GetAlignErrInfo1 | 41802–41891 | 同上但返回整数（-1..-10，其余 0） |
| vcBaseAlignTool::SetGluePlatform / GetGluePlatform | 41894–41903 | 点胶系统开关 m_bPlatformGlue |
| vcBaseAlignTool::SetGlueCamPlatformType / GetGlueCamPlatformType | 41906–41914 | 点胶相机安装方式 m_eGlueCamPlatformType |
| vcBaseAlignTool::ExecuteCameraToGlue | 41917–41920 | 基类桩 FALSE |
| vcBaseAlignTool::ExacuteGlueTeach | 41922–41925 | 基类桩 false |
| vcBaseAlignTool::GetObjectMarkGluePlatformPos / GetTargetMarkGluePlatformPos | 41927–41937 | 基类桩，返回默认构造 |
| vcBaseAlignTool::ConvertImagePosToPlatformPos | 41940–41943 | 基类桩 false |
| vcBaseAlignTool::ConvertPlatformPosToGlueTeachPlatformPos | 41945–41948 | 基类桩 false |
| vcBaseAlignTool::ExecuteGlueAlign | 41951–41954 | 基类桩 FALSE |
| vcBaseAlignTool::GetGluePlatformPos | 41957–41962 | 基类桩，返回 size=1 的默认 CCoordPos 数组 |
| vcBaseAlignTool::GetGluePlatformMovementResults | 41965–41969 | 基类桩，返回空 |
| （注释掉）InitErrCode / SetErrCodeCmd / SetErrCodeProc / SetErrCodeType×3 / SetErrCodeProcTime / ShowErrInfo | 41971–42041 | 已迁到 VisionASM10 的错误码死代码 |
| vcBaseAlignTool::GetCenterPointAndAngle | 42043–42260 | “自选点”对位：子集质心表 + 两两连线角度组合平均表 + 2 点重构，按索引取位置/角度 |
| vcBaseAlignTool::ExecutePlatformPosRestruct_CalculatePosAngle | 42262–42413 | 2 点重构：用辅助点重建角点（投影到公共边），返回中点与连线角 |

活函数定义共 46 个（Set/Get 成对各算 2 个）。

## 工作原理

### 0. 记号与约定

- 平台坐标：以**当前旋转中心为原点**的平台坐标系（`GetAlginOffset` 注释 40744、40814）。单位 mm，角度单位“度”。
- `scDegree`/`scRadian`：`SignedNorm()` 归一到 [-180,180) / [-π,π)；`SignedNormMod180()` 到 [-90,90)（svAngle.h:93-97）。`scLine::GetRotation()` 返回 (-π,π]，= atan2(y2−y1, x2−x1)，P1→P2 方向（svLine.h:75-77）。
- 记 θ(a,b) = atan2(b.y−a.y, b.x−a.x)，Mid(a,b)=(a+b)/2，R(φ) 为逆时针旋转矩阵。
- `vfGetTransformRotateShiftPoint(p, φ, tx, ty, c=0)` = R(φ)(p−c)+c+(tx,ty)（vsAlignBase.cpp:109-121），φ 以度传入、内部转弧度。
- `sfHomographyProject(v,h[9])`：3×3 单应投影（库为二进制，svHomography.h:38）。注意本段**对像素偏移量 Δu 做投影**而不是绝对坐标——H 在标定时就是用“图像偏移 vs 平台移动量”拟合的（vsBaseAlignTool.cpp:5836-5853，原点对 (0,0)），所以 H 的平移项≈0。
- `sfGetRigidTransformation(src,dst,tx,ty,θ,O=(0,0),eAverageDistance)`：以 O 为旋转中心的刚体最小二乘，dst≈R(θ)(src−O)+O+t（svHomography.h:49 注释“平台轴运动量”）。
- `sfGetRigidTransformationProduct(src,dst,tx,ty,θ)`：以 src 质心为旋转中心的刚体最小二乘（svHomography.h:50 注释“产品偏移量”）。两者均为二进制库，复刻时用二维 Procrustes 闭式解：去质心后 θ=atan2(Σ(x_i y'_i − y_i x'_i), Σ(x_i x'_i + y_i y'_i))；Product：t = c' − c；平台（O=0）：t = c' − R(θ)c。（推定，需用 BetterVision 运行日志数值对拍）

### 1. 图像点 → 当前平台坐标（ConvertImagePosToCurPlatformPosMainPos）

调用者 `ConvertImagePosToCurPlatformPosCommon`（37650）对主点和每个辅助点各调一次，辅助点调用时临时关日志。i = nIndex（含多标定扩展的产品序号），r = i mod M，M = m_iMarkNum。

**分支一**（37715 进入；本段 37913–38119 为其后半）：相机分离 且 `m_bTarObjCamSepNoAxisCalib`，且（非 XY+D 时 i 为目标侧 r≥M/2；XY+D 时为对象侧 r<M/2）。先用本相机 `m_PlatformTranferH`（此处语义是“本相机图像→基相机图像”的绝对坐标映射，37817）把像点映射到基相机图像，再以基索引 b（非 XY+D：b=i−M/2；XY+D：b=i+M/2）的标定做常规换算。37913–37924：
- P = P_b' + (proj Δu)，θ_P = θ_img + φ_i（注意 φ 取**本索引 i** 的 `m_dImageToPlatformAnlge`，不是 b，37924）。
- 相机轴项（37928–38112）使用 **i 的** 相机轴基准 `GetCamPlatformAxisPos()` 与转移矩阵 K_i，平台基准则用 b 的。

**分支二（常规，38120–38574）**，步骤：
1. 校验（38122–38158）：启用多标定扩展时 0≤i<M·(N_ext+1)，否则 0≤i<M；i<m_vAlignerCalibInfos.size()；指针非空；`m_PlatformCalibType == ePlatformCalib9Point`（否则直接失败）；`!m_bReadTargetPlatformPos` 时要求 `IsValid()`。
2. 基准轴位：A_b = 标定时平台轴位。特例（38188–38192）：相机分离、做轴标定、非 XY+D、i 为目标侧、`m_eTarAutoCalibAlignMode == eAlignOnObject` → A_b 改用对应对象位置（i−M/2）的标定轴位（注释 38179-38181：目标标定常在贴合位，用对象拍照位代替避免目标平台坐标过大）。
3. 平台平移量 ΔA = (A.x−A_b.x, A.y−A_b.y)，各轴方向 `m_nPlatformXCoordType/YCoordType == eDirectNegative(-1)` 时取反（38211–38215）。再按中间平台类型清零（38218–38247）：
   - XDPY / XDPY1：ΔA.y = 0；
   - XYPD / XY / X / Y：ΔA = 0（世界固定坐标系）；
   - 其他（XYD、UVW 等）：若标定 Mark 模式为 `eCalibManualUseDmCode` 或 `eCalibManualUseBoard` 则 ΔA=0。
4. **P_b' = P_b − ΔA**（38254，“平台 XY 平移对基准 Mark 平台坐标影响方向相反”：坐标系原点随旋转中心走，世界固定视野点的平台坐标反向变化）。
5. Δu = u − u_b（u_b = 标定基准 Mark 像素 `GetMarkImgCoordPos`）。Δp = H(Δu)；若 `GetCalibMarkPatternMode()==eWholeDmcodeBoardCalib` 则 Δp = H2(H1(Δu))（先到靶标再到平台）。相机分离时的选择（38275–38357）：
   - XY+D：目标侧可走 H1→H2，对象侧只用 H；
   - 非 XY+D：对象侧可走 H1→H2，目标侧只用 H；
   - 不分离：可走 H1→H2。
6. P = P_b' + Δp；θ_P = θ_img + φ_i（**不归一化**，38386）。
7. 相机运动项，仅当相机安装方式 ∈ {SepX(1), SepXY(2), ShareX(3)}（38389；eCamPlatformSepFix=0 分支在块内不可达）。设 s(·) 为相机方向系数（`GetCamDirectX/Y(r)`，-1 取反，eDirectNone=2 表示该轴不参与）：
   - **相机轴项 c**（需相机基准轴位与当前相机轴位指针都非空才计算，38412）：
     - ShareX（相机装在平台 X 轴上）：c = (s_x·(A.x − A_b.x), 0)——用的是**平台轴**而非相机轴的位移（38441）；与第 3 步 −ΔA.x 相互抵消（相机随 X 走）。
     - SepXY：Δc = (Ac.x−Ac_b.x, Ac.y−Ac_b.y)（None 轴为 0），按方向取反，c = K·Δc，即 c.x = K11Δc.x + K12Δc.y，c.y = K21Δc.x + K22Δc.y（K = `GetCamPlatformTransferMatrix()`，38458–38480）。
     - SepX：Δc.x 同上，c = (K11·Δc.x, **K12**·Δc.x)（38505–38506，见疑点）。
   - **相机轴所在轴项 e**（`GetCamAxisPlatformAxisPos`，需指针非空，38514）：ShareX：e=(s·ΔX, 0)（Y 先算后清零）；SepXY：两轴差值按 None/方向处理；SepX：e=0；不经矩阵直接相加。
   - P += c + e（38567–38568）。
8. 返回 true；日志“平台坐标值： X = %f , Y = %f , D = %f”。

完整公式（常规分支）：
P = P_b − D_type(S_A·(A − A_b)) + H(u − u_b) + c + e，θ_P = θ_img + φ。

### 2. 产品位姿（GetAlignProductPosAngle_*）

输入为 N 个平台点（主点 m_dPosX/Y + 辅助点 m_vdAuxiliaryPosX/Y），输出产品位置 v 与角度 θ（度）。分派（40195–40297）：分离时 M=2/4/6/8/10 → 1/2/3/4/5VS5；不分离时 M=1..5 → 同名；其他 → FALSE。头文件缺省 `bAuxiliary=FALSE, bCurObject=TRUE`（vsBaseAlignTool.h:1076）。

**1VS1**（38580）：v = p0，θ = 0。

**2VS2**（38604，`GetAligner2Vs2Type()`，枚举值见 vsAlignToolParam.h:819-827）：
| 值 | 枚举 | v | θ |
|---|---|---|---|
| 0/7/8 | MainPos_Center / AuxiPos_Center / AuxiPos_VerticalCenter | Mid(p0,p1) | θ(p0,p1) |
| 1 | MainPos_C1 | p0 | θ(p0,p1) |
| 2 | MainPos_C2 | p1 | θ(p0,p1) |
| 3 | MainPosP1_AuxiPosL2 | p0 | θ(aux1[0], aux1[1]) |
| 4 | AuxiPosL1_MainPosP2 | p1 | θ(aux0[0], aux0[1]) |
| 5 | Auxi_L12L1 | 直线(aux0[0],aux0[1]) ∩ 直线(aux1[0],aux1[1]) | θ(aux0[0],aux0[1]) |
| 6 | Auxi_L12L2 | 同上交点 | θ(aux1[0],aux1[1]) |
| 其他 | — | 返回 FALSE | |
θ 为 `scDegree(GetRotation())`，范围 (-180,180]，未再归一。交点失败或空 → FALSE。7/8 在此与 0 相同：辅助点替换在上游重构步骤做（vsBaseAlignTool.cpp:20058 起，分片 03）。

**3VS3**（38785）：0 Optimize：v = (p0+p1+p2)/3；1/2/3 = p0/p1/p2。θ 一律 = SignedNorm( deg( (rad θ01 + rad θ02)/2 ) )（弧度先平均再转度）。line12 算了没用。

**4VS4**（38934，布局 CH0 左上、CH1 右上、CH2 左下、CH3 右下）：
- 0/1/2/3（Main/Auxi × Optimize/Geometry）：若 Mid01==Mid23 或 Mid02==Mid13 → FALSE；v = 直线(Mid01,Mid23) ∩ 直线(Mid02,Mid13)；d1=|p0p1|，d2=|p0p2|；d1>d2 → θ=avg(θ01,θ23)，否则 θ=avg(θ13,θ02)（avg = 弧度平均→度→SignedNorm）。
- 8/9/10/11（_Weight）：bAuxiliary=FALSE 同上（不查退化）；bAuxiliary=TRUE：圆所在相机 k=`GetAlignerCirclePos()`（0..3，非法→按 0），v = 第 k 点的 aux[2]（圆心）；θ：k=0 avg(θ01,θ02)，k=1 avg(θ01,θ13)，k=2 avg(θ23,θ02)，k=3 avg(θ23,θ13)。注意先把 4 个点的 aux[0..2] 全部 `.at()` 读出（39109-39135）。
- 4 MainPos_123C1：v=p0，avg(θ01,θ02)；5 124C2：v=p1，avg(θ01,θ13)；6 134C3：v=p2，avg(θ02,θ23)；7 234C4：v=p3，avg(θ13,θ23)。
- 12 Custom：`GetCenterPointAndAngle(..., bTargePoint = !bCurObject)`。

**5VS5**（39413，枚举 vsAlignToolParam.h:876-883）：
- 0 MainPos_Optimize：空 case，返回 TRUE 但不写 v/θ。
- 1..4（_Weight）：k=圆所在相机 0..4（非法→FALSE），其余 4 点构成矩形：

| k | 矩形 (TL,TR,BL,BR) | v（bAux=FALSE） | d1 / d2 | θ（d1>d2 / 否则） |
|---|---|---|---|---|
| 0 | (1,2,3,4) | (Mid12,Mid34)∩(Mid13,Mid24) | |p1p2| / |p1p3| | avg(θ12,θ34) / avg(θ13,θ24) |
| 1 | (0,2,3,4) | (Mid02,Mid34)∩(Mid03,Mid24) | |p0p2| / |p0p3| | avg(θ02,θ34) / avg(θ03,θ24) |
| 2 | (0,1,3,4) | (Mid01,Mid34)∩(Mid03,Mid14) | |p0p1| / |p0p3| | avg(θ01,θ34) / avg(θ03,θ14) |
| 3 | (0,1,2,4) | (Mid01,Mid24)∩(Mid02,Mid14) | |p0p1| / |p0p2| | avg(θ01,θ24) / avg(θ02,θ14) |
| 4 | (0,1,2,3) | (Mid01,Mid23)∩(Mid02,Mid13) | |p0p1| / |p0p2| | avg(θ01,θ23) / avg(θ02,θ13) |
  bAuxiliary=TRUE：v = p_k（圆相机的**主点**，与 4VS4 用 aux[2] 不同），θ 同表。
- 5 Custom：同 4VS4。

### 3. 对位求解总入口 GetAlginOffset（40302）

输入对象平台点 O_i、目标平台点 T_i（含辅助点和角度），输出产品偏差 cpProductOffset、平台移动量 cpPlatformOffset 以及对位后理论点。算法选择（按顺序，40335–40726）：

| 分支 | 条件（不分离 M / 分离 M） | 算法 |
|---|---|---|
| A 最优化 | 3vs3=0；4vs4=0 或 1；5vs5=0（M=3/4/5 或 6/8/10） | `GetAlginOffset_Optimize` |
| B 4 点最优化+权重 | 4vs4=8 或 9（M=4 / 8） | 基础=Optimize(全部 4 点)；权重=几何(圆) |
| C 5 点最优化+权重 | 5vs5=1 或 2（M=5 / 10） | 基础=Optimize_Weight(去圆后 4 点)；权重=几何(圆) |
| D 几何+权重 | 4vs4=10/11 或 5vs5=3/4 | 基础=几何(GetAlignProductPosAngle, bAux=FALSE)；权重=几何(bAux=TRUE) |
| E 几何 | 其余全部（1v1、2v2 全部、3v3 C1..C3、4v4 Geometry 2/3 与 C1..C4/Custom、5v5 Custom） | `GetAlignProductPosAngle(O,FALSE,TRUE)`、`(T,FALSE,FALSE)` → `GetAlginOffset_Geometry` |

**权重合成**（B/C/D，40437–40448 等）：w = `m_AlignermentParam.m_dAlignerWeight`（缺省 0.8，vsAlignToolParam.cpp:3324）。
- 产品：Δθ_p = Δθ_p,base；ΔXY_p = (1−w)·ΔXY_p,base + w·(T_w − O_w)。
- 平台：θ = θ_base；XY = (1−w)·XY_base + w·XY_w，其中 XY_w 由 `PlatformTransform(O_w, T_w, θ_base, t=0)` 后 T'_w − O'_w：XYD 类 XY_w = T_w − R(θ_base)O_w；XY+D XY_w = R(θ_base)T_w − O_w；XY/X/Y XY_w = T_w − O_w。
- 权重分支先调 `GetAlginOffset_Geometry(O_w,T_w)` 只为得到 ΔXY_p,w（其平台结果被覆盖）。

D、E 分支额外写入 `m_ObjectBasePos/m_TargetBasePos`（D 还写 `m_ObjectWeightPos/m_TargetWeightPos`），供 `GetProductBaseAndWeightPosInfo()`（33179）显示；A/B/C 不更新。

**输出**（40729–40742）：cpProductOffset = (ΔX_p, ΔY_p, SignedNorm(Δθ_p))；cpPlatformOffset = (X, Y, SignedNorm(θ))。日志“XYD方向产品偏差(目标位置-对象位置) X=%f,Y=%f,D=%f”“XYD方向平台移动量 X=%f,Y=%f,D=%f”（日志里的 D 为未归一值）。

**对位后理论点**（40745–40860）：对象每个主点与辅助点经 `PlatformTransformRotateShiftObject(θ,t)`，目标经 `PlatformTransformRotateShiftTarget(θ)`；对位后目标主点前 10 个（MAXTARGETPOS=10，vsBaseAlignTool.h:21）存 `m_dTargetX/Y[i]`。FVAL 流程（`m_bFVALProcess`，40782–40810）：`m_ObjectMarkPlatformPos_Aligned_ForBendInspect` 中前 nPosNum 个点仅绕原点转 θ（不平移），角度直接置为 θ，供折弯检测（vsXYDAlignTool.cpp:4359 读取）。

### 4. GetAlginOffset_Optimize（41155）与 _Optimize_Weight（40868）

1. 取各点主坐标组成 Obj、Tgt（Optimize：全部 N 点；Optimize_Weight：要求 N≤5 且实际 `.at(0..4)` 需 5 点，去掉圆相机 k 的点，剩 4 点，k 非法→FALSE）。
2. 产品偏差：`sfGetRigidTransformationProduct(Obj→Tgt)` → (ΔX_p, ΔY_p, Δθ_p)（绕对象质心）。
3. 平台移动量：
   - XY+D，MoveType==XY(1)：Δθ_p := 0；平台 = (ΔX_p, ΔY_p, 0)。
   - XY+D，其他：θ_d = rigid(Tgt→Obj, O=0) 的角度（D 在目标侧，目标转向对象，≈ −Δθ_p）；Tgt' = R(θ_d)·Tgt；(X,Y) = rigid(Obj→Tgt', O=0) 的平移（忽略其角度）；平台=(X,Y,θ_d)。
   - 非 XY+D，MoveType==XY：同上置零，平台=产品偏差。
   - 非 XY+D，其他：rigid(Obj→Tgt, O=0) → (X,Y,θ) 直接作平台量（绕旋转中心转 θ 再平移）。
   只特判 eAlignerMove_XY；XD/YD/X/Y/D（值 2..6，vsAlignToolParam.h:397-406）在本段不处理。最优化路径**不应用**垂直角度模式。
4. 日志“GetAlginOffset_Optimize Begin/End”“Objpts.at(%d)...”“sfGetRigidTransformation success/fail”。

### 5. GetAlginOffset_Geometry（41303）

1. 垂直模式 `GetAlignAngleVecticalMode()`（字段 m_nAlignAngleVerticalMode，缺省 2，vsAlignToolParam.cpp:3329）：0 → θ_T := SN(SN(θ_T) − 90)；1 → θ_T := SN(SN(θ_T)+90)；2 → 不变。旧开关 GetEnableAlignAngleVectical 已注释（41332-41350）。
2. Δθ_p = SN(θ_T − θ_O)；ΔXY_p = T − O（41354-41356）。
3. 平台量（按中间平台类型 GetMidPlatformType）：
   - XY+D 且 !m_bInnerAlignBench：MoveXY→Δθ_p=0；θ = −Δθ_p；XY = R(θ)·T − O。
   - XY+D 且 m_bInnerAlignBench（内部图像十字中心基准，缺省 FALSE，vsBaseAlignTool.cpp:310）：Δθ_p **强制 0**（不论移动类型）；θ=0；XY = T − O。
   - XY / X / Y：MoveXY→Δθ_p=0；θ = Δθ_p（无 D 轴也照填）；XY = T − O。
   - 其他（XYD/UVW/DXY/XD/YD/XDPY…）：MoveXY→Δθ_p=0；θ = Δθ_p；XY = T − R(θ)·O。
4. 恒返回 TRUE。

### 6. 平台运动学（PlatformTransform*，41521–41610）

模型：平台坐标原点 = 旋转中心。
- 对象：XY+D / XY / X / Y：O' = O + t，角度不变；其他：O' = R(θ)·O + t，角度 += θ。
- 目标：XY+D：T' = R(θ)·T（D 转的是目标侧），角度 += θ；其他：不变。
这正好使几何解满足 O' = T'（XYD：T = R(θ)O + t；XY+D：R(θ)T = O + t）。

### 7. 自选点对位（GetCenterPointAndAngle 42043 / ExecutePlatformPosRestruct_CalculatePosAngle 42262）

配置 `CAlignPosSet`（vsAlignToolParam.h:1317-1323，MAXPOSNUM=10）：`m_EnableObjectPos[]`/`m_EnableTargetPos[]`（缺省仅 0、1 启用）、`m_eObjectAlignPos/m_eObjectAlignAngle/m_eTargetAlignPos/m_eTargetAlignAngle`（缺省 0），XML 持久化。
1. 选出启用索引 S（对象/目标按 bTargePoint），n=|S|，要求 2 ≤ n ≤ 点数，否则 FALSE；索引越界 FALSE。
2. 位置表：对 k = 0..2ⁿ−2，掩码 m=k+1，表项 = S 中位为 1 的点的算术平均。即 0={s0}，1={s1}，2={s0,s1}，3={s2}，4={s0,s2}，5={s1,s2}，6={s0,s1,s2}…
3. 位置索引取 `m_eObjectAlignPos`（或目标），须 < 2ⁿ−1（**在追加重构点之前检查**）。
4. 直线表：按掩码从小到大取恰好 2 位的组合：L0=(0,1)、L1=(0,2)、L2=(1,2)、L3=(0,3)、L4=(1,3)、L5=(2,3)…，共 n(n−1)/2 条。
5. 角度表：对 k=0..2^L−2，掩码 k+1 选线，角度 = 所选各线 SN(GetRotation) 转度后的**算术平均**（无周期处理）。
6. n==2 时调重构：追加重构中心到位置表末尾、重构角到角度表末尾（角度索引 1 即重构角）。
7. 角度索引取 `m_eObjectAlignAngle`（或目标），越界 FALSE；输出 v = 位置表[pos]，θ = SN(角度表[ang])。日志类型 eLogCustomAlignRestruct。

重构（两点，各需辅助点 aux[0]、aux[1]）：主点连线角 a = SNMod180(θ(p0,p1))，|a|<45° 视为水平。
- 水平：公共边直线 L0 过 aux0[0]、aux1[0]；新 p0 = aux0[1] 在 L0 上的投影，新 p1 = aux1[1] 在 L0 上的投影（实现为“过点向 L0 作垂线再求交”）。
- 垂直：L0 过 aux0[1]、aux1[1]；投影 aux0[0]、aux1[0]。
- 求交失败则保留原主点。v = Mid(新 p0, 新 p1)，θ = deg θ(新 p0, 新 p1)（(-180,180]）。恒返回 TRUE。

### 8. 对位错误码（GetAlignErrInfo / GetAlignErrInfo1）

`m_nAlignErrNum`（在 vsBaseAlignTool.cpp 61 处、vsXYDAlignTool.cpp 14 处赋值）：
| m_nAlignErrNum | 文本 | VisionASM10 ErrType（vsBaseVisionAlign.cpp:54079 映射） |
|---|---|---|
| -1 | 标定结果为空 | eCalibEmpty 7100 |
| -2 | 标定信息无效 | eCalibErro 7101 |
| -3 | 对象图像坐标定位失败 | eObjectImageSearchErr 7102 |
| -4 | 目标图像坐标定位失败 | eTargetImageSearchErr 7103 |
| -5 | 对象平台坐标计算失败 | 7104 |
| -6 | 对象平台坐标重构点计算失败 | 7105 |
| -7 | 对象补偿计算失败 | 7106 |
| -8 | 目标平台坐标计算失败 | 7107 |
| -9 | 目标平台坐标重构点计算失败 | 7108 |
| -10 | 平台偏差计算失败 | 7109 |
| 其他 | GetAlignErrInfo 返回空串；GetAlignErrInfo1 返回 0 | eUnKnowError -1 |
文本格式 “Err:%d ”+描述（41726）。

## 接口与调用关系

本段调用：
- `vsAlignBase.cpp:109 vfGetTransformRotateShiftPoint`；`svHomography.h sfHomographyProject / sfGetRigidTransformation / sfGetRigidTransformationProduct`（二进制库）；`svIntersect.h:16 sfInterSectLineLine`；`svMeasure.h:19 sfDistancePoint2Point`；`scLine::SetFromLineSeg/SetFromStartEnd/GetRotation/Project`。
- `CAlignerParam::GetAligner2Vs2Type..5Vs5Type / GetAlignerCirclePos / GetAlignerMoveType / GetAlignAngleVecticalMode / GetAlignPosSet / m_dAlignerWeight`（vsAlignToolParam.cpp:4066-4117）。
- `CCalibratedInfo`：GetPlatformAxisPos、GetMarkPlatformCoordPos、GetMarkImgCoordPos、m_PlatformTranferH/H1/H2、m_dImageToPlatformAnlge、GetCamPlatformAxisPos、GetCamAxisPlatformAxisPos、GetCamPlatformTransferMatrix、IsValid。
- `m_pCamPlatformInfo`：GetCamPlatformType、GetCamDirectX/Y、GetCamPlatformAxisDirectX/Y。
- `AlignToolLogRecord`（日志）。

谁调用本段：
- `ConvertImagePosToCurPlatformPosMainPos` ← `ConvertImagePosToCurPlatformPosCommon`（vsBaseAlignTool.cpp:37650）。
- `GetAlginOffset` ← vsBaseAlignTool.cpp:25219、26291/26304、33973/33991、34972/34988、36500/36516、37392/37408（XY+D 先用“上次对位后目标”vcpPreTargetPlatformPos 算 m_ProductOffsetXYPD，再算正式偏差）；vsAlignTool_FVAL.cpp:546。
- `GetAlignProductPosAngle` ← 本段及 vsBaseAlignTool.cpp:33034/33041。
- `GetCenterPointAndAngle` ← 4VS4/5VS5 Custom 及 vsBaseAlignTool.cpp:28144、28922。
- `GetAlignErrInfo1` ← VisionASM10/vsBaseVisionAlign.cpp:54079（ShowAlignErrInfo）；`GetAlignErrInfo` ← vsBaseVisionAlign.cpp:52658。
- 拾取/点胶/折弯桩函数均由 `vcXYDAlignTool` 重写（Include/vsXYDAlignTool.h:45-136），基类版本只是缺省。`m_dTargetX/Y` 读取点 26282 等处在 `if(1)` 的 else 中，实为死路径（26273）；19430 有读取。

## 复刻要点

1. **图像→平台公式必须原样**：P = P_b − D_type(S_A·(A−A_b)) + H(u−u_b) + c + e；H 作用于**像素偏移**；角度 θ_P = θ_img + φ 不归一。平台类型清零规则（XDPY 清 Y；XYPD/XY/X/Y 全清；其余手动 DmCode/Board 标定全清）照搬。
2. 方向系数：eDirectNegative=-1 取反、eDirectNone=2 该轴不参与（vsAlignToolDef.h:364-366）；平台轴方向来自 `CPlatformXYDInfo::m_nPlatformXCoordType/YCoordType`，相机方向按 r=i mod M 取。
3. 相机安装：SepFix=0 无项；SepX=1：c=(K11Δx, K12Δx)；SepXY=2：c=K·Δc；ShareX=3：c=(s·ΔA_x 平台轴,0)；相机轴所在轴项不经矩阵。这些项只有在调用方传了相机轴位指针时才生效。
4. 对位算法选择表（第 3 节）与枚举整数值必须一致，配置文件里存的是整数；缺省 2v2=0、3v3=0、4v4=0、5v5=0、w=0.8、圆位置 0、移动类型 XYD(0)、垂直模式 2。
5. 角度平均是**先弧度相加/2 再转度再 SignedNorm**，不做圆周平均；自选点则是“每线先 SignedNorm 转度再算术平均”。两者在 ±180° 附近会跳变，若要逐数值兼容就照搬，不要“修好”。
6. 几何法：XYD 类 XY = T − R(Δθ)O；XY+D：θ=−Δθ、XY = R(θ)T − O；XY/X/Y：XY = T − O 且 θ 仍=Δθ。最优化法：产品偏差绕对象质心、平台量绕原点。
7. 权重合成只合成 XY，角度取基础解；权重平台 XY 必须先按基础角度旋转再求差。
8. 输出角度统一 SignedNorm 到 [-180,180)；日志中的 D 是未归一值（核对日志时注意）。
9. MoveType==XY 时会把**产品偏差角**也清零（影响后续精度判定），XY+D 内部基准模式下无论移动类型都清零。
10. 错误码 -1..-10 → 7100..7109 映射要保留（界面/告警），具体何时赋值见分片 03/04 与 vsXYDAlignTool.cpp:849-874、4188-4269。
11. 日志关键字（用于与现场 BetterVision 日志对拍）：“图像像素平台移动量”“平台坐标值”“GetAlginOffset Begin”“(基础点)XYD方向产品偏差”“(权重点)XYD方向平台移动量”“权重系数”“XYD方向平台移动量”。

## 疑点与缺陷

1. **对位后对象角度未初始化**（40759-40763）：`PlatformTransformRotateShiftObject` 的输出角写回了输入变量 `degTempObjectPlatformAngle`，而 `SetPosAngle` 用的是从未赋值的 `degTempAlginedObjectPlatformAngle`（scDegree 默认构造不初始化，svAngle.h:23）→ 对位后对象点角度是垃圾值；辅助点同（40772-40776）。目标辅助点（40852-40856）同样写错变量，结果沿用主点对位后角度。位置正确。
2. **Optimize_Weight 的 XY+D 分支越界**（41092-41094）：循环 `i<nPosNumber(=5)` 访问只有 4 个元素的 tempTgtpts，`.at(4)` 抛 std::out_of_range——XY+D 平台 + 5 点最优化权重必崩。另外 N<5 时 40886-40897 的 `.at(4)` 也会抛异常（“>5 返回 FALSE”的检查不够）。
3. SepX 相机项用 K12 计算 Y（38047、38506），而 SepXY 的同一分量用 K21（38020、38480），行/列约定不一致，疑似 bug（除非 SepX 的矩阵另有存法，需核对分片 01-03 的相机轴标定）。
4. 5VS5 MainPos_Optimize（39415）空 case 返回 TRUE 却不写输出；若有调用方走几何路径会用到未初始化值（GetAlginOffset 走最优化路径不受影响，但 33034 处另一调用方可能受影响）。
5. 4VS4 Weight + bAuxiliary=TRUE 先把 4 个点的 aux[0..2] 全读（39109-39135），任一点辅助点不足 3 个就抛异常，即使圆只在一个相机。
6. 4VS4 Optimize 分支 `sfInterSectLineLine` 只判返回值不判 ptCenter.size()（38970-38976），平行时 `.at(0)` 可能抛异常（2VS2 的交点分支有判）；Weight 分支也不查中点重合退化。
7. 自选点：位置索引检查在追加 2 点重构中心之前（42147 vs 42232），重构中心永远选不到，只有重构角可选；n 大时 2^(n(n−1)/2) 组合会爆内存/整型（Custom 仅 4/5 点时尚可：最多 1023）。
8. `ExecutePlatformPosRestruct_CalculatePosAngle` 的“修正前后差”日志恒为 0（42379-42380 自己减自己）；重构结果的投影交点即投影点，注释所说“与角点连线”方案未实现；永远返回 TRUE。
9. 分支一中角度 φ 与相机轴基准取本索引 i 的标定，平台基准取 b 的标定，混用两套标定（37924、37935）；越界检查不看 `m_bEnableMultiCalibExtension`（37741）。
10. 相机运动块内 `eCamPlatformSepFix` 分支不可达（外层条件已排除），SepX 中对 Y 方向取反作用于 0（38503）属无效代码；40835-40836 对 vTempTargetPlatformPos 的赋值无用。
11. XY/X/Y 平台几何法仍把 Δθ 写进平台 D 量（41428、41453、41477），下发前是否屏蔽需看上游；最优化法对 XD/YD/X/Y/D 移动类型无特判。
12. 角度“弧度平均”在边方向接近 ±180° 时（例如 CH1 在 CH0 左侧的平台坐标布局）会给出与真实相差 180° 的结果，属稳健性隐患。
13. GetAlignErrInfo1 内格式化的 strErrInfo 未使用（41804-41805）；`GetGluePlatformPos` 基类返回 size=1 的默认值而非空，调用方据 size 判断时需注意。
