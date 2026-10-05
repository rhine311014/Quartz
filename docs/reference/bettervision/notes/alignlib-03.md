# alignlib-03 对位算法库：vcXYDAlignTool（拾取 / 拾取标定 / 折弯检测坐标 / 点胶）

> 范围：`vsAlignTool10/vsXYDAlignTool.cpp` 全文 1–8196 行（已逐段读完）。类声明见 `vsAlignTool10/Include/vsXYDAlignTool.h`（UTF-8 BOM）。
> 本文件是 `vcBaseAlignTool` 的 XYD 子类，只覆盖“拾取（Pick）”“拾取标定走位/求解”“折弯检测坐标换算（FAAL/FCHB/FVAL）”“点胶（Glue）”四块；常规对位（1v1..5v5、几何/最优化）不在本文件。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| 宏 `THIS_FILE` / `new DEBUG_NEW` | 14–18 | MFC 调试内存跟踪 |
| vcXYDAlignTool::vcXYDAlignTool | 24–27 | 空构造 |
| vcXYDAlignTool::~vcXYDAlignTool | 29–32 | 空析构 |
| vcXYDAlignTool::ExacuteBenchMarkPick | 41–506 | 基准拾取示教：求“拾取轴位相对 Mark 中点”的 Mark 坐标系偏移，可选回写标定 |
| vcXYDAlignTool::ConvertImagePosToCurPickPlatformPos | 511–699 | 拾取模式的像素→“轴全局”平台坐标（含畸变校正、2×2/H/H1H2） |
| vcXYDAlignTool::CalcuObjectPlatformPosToPickPlatformPos | 701–795 | 用实时 Mark 对 + 示教偏移，反求应拾取的平台 XY |
| vcXYDAlignTool::GetPickPlatformPos | 797–843 | 轴位→平台坐标（仅乘轴方向符号） |
| vcXYDAlignTool::ExecuteAlignPick | 846–1290 | 拾取对位主函数：输出相对移动量 m_PlatformOffset / 产品偏差 |
| vcXYDAlignTool::GetObjectMarkPickPlatformPos | 1292–1322 | 逐 Mark 调 1) 的换算，填 m_ObjectMarkPlatformPos |
| （整段注释）GetCalibCenterPlatformMovePosNum | 1325–1357 | 死代码 |
| vcXYDAlignTool::GetCalibPlatformPickMovePosNum | 1360–1367 | 固定返回 10（XY 段走位数） |
| vcXYDAlignTool::GetCalibCenterPlatformPickMovePosNum | 1370–1377 | 固定返回 4（D 段走位数） |
| vcXYDAlignTool::GetCalibPlatformPickMovePos | 1381–1642 | XY+D 拾取（相机在 XY 上）XY 段标定走位表 |
| vcXYDAlignTool::GetCalibCenterPlatformPickMovePos | 1645–1908 | XY+D 拾取 D 段（旋转中心）走位表 |
| vcXYDAlignTool::GetCalibPlatformPickMovePos_XYD | 1911–2185 | 相机装在 XYD 机械手上的 12 点走位表（含标定方向翻转） |
| vcXYDAlignTool::ExecuteCalibratePickSingleCamEX | 2187–2377 | XY+D 拾取 XY 段：9 点拟合 H（无调用者） |
| vcXYDAlignTool::ExecuteCalibrateCenterPickSingleCamEX | 2380–2596 | XY+D 拾取 D 段：正反转求基准 Mark 相对旋转中心（无调用者） |
| vcXYDAlignTool::ExecuteCalibrateXYSingleCamPickEX | 2599–2826 | XY 平台拾取 9 点 H 标定 |
| vcXYDAlignTool::ExecuteCalibrateXYSingleCamPick | 2829–3004 | XY 平台拾取“5 点”2×2 矩阵标定 |
| vcXYDAlignTool::ExecuteCalibrateSingleCamXYWholeDmCodeBoardBoardToPlatPick | 3006–3268 | 全局二维码板：靶标→平台 H2，合成 H=H2·H1（XY 平台，置 Valid） |
| vcXYDAlignTool::ExecuteCalibrateSingleCamWholeDmCodeBoardBoardToPlatPick | 3270–3532 | 同上（相机 ShareXY 版，不置 Valid） |
| vcXYDAlignTool::GetBendInsTargetPlatformPos | 3536–3893 | 折弯检测：目标 Mark 平台坐标 + 轴位归一化 |
| vcXYDAlignTool::GetBendInsObjectPlatformPos | 3895–4162 | 折弯检测：对象 Mark 平台坐标，可换算虚拟 Mark |
| vcXYDAlignTool::ExeBendInsInfoCalcu | 4164–4476 | 折弯检测：目标坐标系下的对象两点 + 两个间距 |
| （注释掉的 4 参版）ConvertBendDmCodeImagePosToPlatformPos | 4478–4482 | 死代码 |
| vcXYDAlignTool::ConvertBendDmCodeImagePosToPlatformPos | 4484–4488 | 转调 Common |
| vcXYDAlignTool::ConvertBendDmCodeImagePosToPlatformPosCommon | 4491–4633 | 畸变校正 + 主点/4 个辅助点逐点换算 |
| vcXYDAlignTool::ConvertBendDmCodeImagePosToPlatformPosMainPos | 4636–7236 | 单点像素→平台（5 个近似重复分支，见下） |
| vcXYDAlignTool::SetBendAlignProcess | 7238–7241 | 置 m_bBendAlignProcess |
| vcXYDAlignTool::ExecuteCameraToGlue | 7245–7323 | 求“相机↔胶针”位置关系 C2G |
| vcXYDAlignTool::ExacuteGlueTeach | 7325–7483 | 点胶示教三种录入方式互算 |
| vcXYDAlignTool::GetObjectMarkGluePlatformPos | 7485–7520 | 点胶对象 Mark 平台坐标 |
| vcXYDAlignTool::GetTargetMarkGluePlatformPos | 7522–7557 | 点胶目标 Mark 平台坐标 |
| vcXYDAlignTool::ConvertImagePosToPlatformPos | 7559–7676 | 点胶用像素→平台（物体随平台，仅 9 点 H） |
| vcXYDAlignTool::ConvertPlatformPosToGlueTeachPlatformPos | 7679–7731 | 平台坐标→点胶轴坐标 |
| vcXYDAlignTool::ConvertGlueTeachPlatformPosToPlatformPos | 7734–7775 | 点胶轴坐标→平台坐标 |
| vcXYDAlignTool::ConvertPlatformPosToMarkPlatformPos | 7778–7904 | 平台点→Mark 坐标系（带符号投影） |
| vcXYDAlignTool::ConvertMarkPlatformPosToPlatformPos | 7907–7956 | Mark 坐标系→平台点 |
| vcXYDAlignTool::ExecuteGlueAlign | 7960–8136 | 点胶对位：生成每个胶点的绝对轴位 |
| vcXYDAlignTool::GetGluePlatformPos | 8138–8151 | 返回 m_vGlueAbsolutePlatformPos（参数未用） |
| vcXYDAlignTool::GetGluePlatformMovementResults | 8154–8197 | 把胶点转成 new 出的 CPlatformXYDAxisPos 列表 |

MainPos 内部 5 个分支（python 逐行比对确认）：A=FAAL+BendAlignDmCode 4680–5186；B=FAAL 非二维码 5187–5697；C=FCHB+BendingInspect&&BendInspectDmCode 5702–6207；D=FCHB 其它 6208–6719；E=未启用产品扩展 6723–7233。**A≡C、B≡D≡E**（仅注释缩进不同），A 与 B 只差 3 处（见 §5）。

## 工作原理

### 0. 记号与约定
- 平台坐标系：X 右+、Y 下+、D 顺时针+（7678 注释）。角度单位一律“度”，`scLine::GetRotation` ∈(−180°,180°]。
- 轴方向符号 `s_X,s_Y,s_D`：`m_nPlatform?CoordType == eDirectNegative(-1)` 时为 −1，否则 +1（`eDirectPositive=1`, `eDirectNone=2`，`vsAlignToolDef.h:362-366`）。**平台坐标 = s·轴坐标**，下文 `s∘a` 表示逐分量相乘。
- 第 n 个标定信息 `C_n = m_vAlignerCalibInfos[n]`，`n = i + m_iMarkNum·ex`（i=Mark 序号，ex=产品扩展序号）。其字段：A（2×2 `GetPlatformTransferMatrix`）、H（3×3 `m_PlatformTranferH`）、H1/H2（全局二维码板两级）、M_b（`GetMarkPlatformCoordPos`，基准 Mark 平台坐标，相对旋转中心）、I_b（`GetMarkImgCoordPos`）、Q_b（`GetPlatformAxisPos`，标定时轴位）、α（`m_dImageToPlatformAnlge`）。
- `H(v)` = `sfHomographyProject(v,h)`，即齐次投影 (h0x+h1y+h2, h3x+h4y+h5)/(h6x+h7y+h8)。
- Mark 坐标系（两 Mark 时）：P0、P1 为 Mark0/1 平台坐标，M=(P0+P1)/2，w=P1−P0，u=w/|w|，n=(−u_y,u_x)（u 逆时针转 90°，在 Y 下+ 坐标里即顺时针视觉），θ=atan2(w_y,w_x)。

### 1. 拾取模式的像素→平台（ConvertImagePosToCurPickPlatformPos，511–699）
1. 校验 `nIndex%MarkNum` 合法、`C_n`、`m_vpCalibrateParam[nIndex%MarkNum]` 非空（513–520）。
2. 若 `m_nEnableDisCor`：日志打印 15 个畸变参数 + RMS，`ExecuteDisCorPoint` 先校正像素（522–563）。
3. 9 点标定（`ePlatformCalib9Point`）时 C_n 必须 Valid（566–572）。
4. 轴偏移 O（611–636）：`ePickCamPlatformSepFix` → 取**标定时轴位** Q_b 的 X/Y；`ShareXY`、`ShareXYD` → 取**当前轴位** a 的 X/Y；其它类型返回 false。然后 O = s∘O。
5. d = I − I_b；Δ = A·d（652–655）；若 9 点：Δ = H(d)，`eWholeDmcodeBoardCalib` 时 Δ = H2(H1(d))（664–684）。
6. **P = M_b + O + Δ，θ_P = θ_img + α**（691–694）。

含义：相机随 XY 走时，P 是“以轴零点为原点”的全局坐标（轴绝对位 + 视野内偏移）；ShareXYD 未考虑 D 转动对相机朝向的影响。

### 2. 基准拾取示教（ExacuteBenchMarkPick，41–506）
输入：各 Mark 像素、拍照轴位、示教拾取轴位 K_axis、槽号 nIndex（0..3，对应 4 个角度象限补偿槽，`BENCH_FIX_POSNUM=4`，`vsAlignToolParam.h:932`）、原信息、扩展序号。
- 新建 `CBenchTargetMarkPickInfo`（拷贝原信息）。启用多标定扩展且 `MaxNum>=0` 时 MarkNum 设为 `m_iMarkNum·(MaxNum+1)`，否则 ex 强制 0（63–72）。
- 逐 Mark：相机平台类型非 SepX/SepXY 用 §1 换算，否则用基类 `ConvertImagePosToCurPlatformPos`（81–88）；保存拍照轴位、拾取轴位、像素、平台坐标。XY 平台时写满 4 个槽（90–99）。
- **XY 平台**（111–156）：M̄=各 Mark 平台坐标均值；K=s∘K_axis；偏移 = (K_x−M̄_x, K_y−M̄_y, 0)，写入 4 槽并置有效，直接返回。
- **XYD，仅支持 2 Mark**（否则返回 NULL）：K=(s_X k_x, s_Y k_y)，k_d'=s_D k_d。
  偏移 off = ( (K−M)·u , (K−M)·n , k_d' )（159–306）。代码实现为“投影到 Lx/Ly 求距离，再按 dx、dy 与 ΔX=P0x−P1x 的符号定正负”，数学上恒等于上式（与 SetFromLineSeg 方向约定无关）；但 **dx==0、dy==0 或 ΔX==0 时直接 return FALSE**（Mark 连线竖直、或拾取点恰在中垂线/连线上即失败）。
- 拾取位修正（318–502）：`m_bEnablePickPosUpdate && nIndex==0` 时，把 off.x/off.y **加到活动标定 `C_n` 的 M_b 上**，然后用新标定重算 Mark 坐标与 off（沿用第一遍的 dDegLx），覆盖槽 0。
- 返回指针；调用方存回产品参数。

### 3. 拾取对位（ExecuteAlignPick，846–1290）
- 错误码 `m_nAlignErrNum`：−1 标定为空、−2 标定无效、−3 对象搜索不全（856–876）；之后的失败只返回 FALSE，不写错误码。
- **象限槽 nMinIndex**（907–928）：φ=|Norm(θ_img,Mark0)|∈[0,360)：φ≤45→0；(45,135]→1；(135,225]→2；(225,315)→3；≥315→0。
- 对象 Mark 平台坐标：`GetObjectMarkPickPlatformPos()`（§1 逐 Mark，`m_vbOK` 一律 TRUE）。
- 补偿（986–1103）：补偿序号 = 区域补偿开启时 `GetCurAlignerOffsetIndex()`，否则 `BENCH_FIX_POSNUM·ex + nMinIndex`；临时 `SetCurAlignerOffsetIndex`，若基准补偿或补偿任一分量非 0，先 `MarkCoordOffsetRotationObjectPlatformPos` 再 `MarkCoordOffsetXYObjectPltfmPt`（基类，别的分片），最后恢复原序号。
- 目标拾取点 K_t = `CalcuObjectPlatformPosToPickPlatformPos`（701–795）：XY 平台 K_t = M̄_obj + off；两 Mark 时 **K_t = M_obj + off.x·u_obj + off.y·n_obj**（用“过 Px 作 θ+90° 直线，把 Py 投影上去”实现，与此式等价）。off 取槽 nMinIndex、下标 `0+MarkNum·ex`。
- 基准：目标点 = 示教时 Mark 平台坐标（槽 nMinIndex）；基准拾取 K_b = `GetPickPlatformPos(示教拾取轴位)` = s∘(x,y,d)。
- XYD 两 Mark（1199–1268）：
  - Δθ = SignedNormMod180(∠(L_bench→L_obj)) ∈[−90°,90°)，`sfAngleLine2Line(L0,L1)`，L0=示教 Mark 线，L1=实时对象 Mark 线；返回值 bIsOK 被忽略。
  - 当前拾取位 K_c = `GetPickPlatformPos(对象 Mark1 的拍照轴位)`。
  - **ΔX = K_t.x − K_c.x，ΔY = K_t.y − K_c.y，ΔD = K_b.d + Δθ − K_c.d**；`eAlignerMove_XY` 时 ΔD=0。
  - 产品偏差 = 示教 Mark 中点 − 实时 Mark 中点，D=ΔD。
- XY 平台（1167–1198）：K_c 取最后一个 Mark 的拍照轴位，ΔD=0，产品偏差=平台偏差。
- 输出 `m_PlatformOffset=(ΔX,ΔY,ΔD)`（平台坐标系相对量，轴方向/类型“在获取对位结果时计算”）、`m_ProductOffset`、`m_ProductOffsetXYPD=0`。

### 4. 拾取标定走位与求解
**走位基准**（三个生成函数共用，1381–1456 等）：X0,Y0,D0 = `m_PlatformAxisPos`（`m_bCalibSendRelativePos` 时为 0）；步长 dx,dy,dD = `m_CalibrateParam->m_dPlatformCalibMovement`（平台坐标，mm/度），先乘 s 变成轴向量；相机平台类型为 ShareX 时返回空表。
**D 轴直线驱动**（`eDriveLine`，旋转臂长 L=`m_dPlatformRotationLength`>DBL_EPSILON）：
- 滑动型 `eDriveLineShift(1)`：θ0=asin(D0/L)，dD ← L·(sin(θ0+dD) − sin θ0)
- 固定型 `eDriveLineFixed(0)`：θ0=atan(D0/L)，dD ← L·(tan(θ0+dD) − tan θ0)
（D0 为线性轴读数 mm，相对发送模式下 θ0=0）

| 函数 | 9 点（`ePlatformCalib9Point`） | 非 9 点 |
|---|---|---|
| GetCalibPlatformPickMovePos | 10 点：P0=基准, (−dx,−dy),(−dx,0),(−dx,+dy),(0,+dy),(+dx,+dy),(+dx,0),(+dx,−dy),(0,−dy), P9=(0,0)；D 恒 D0 | 8 点：基准,(+,+),(−,−),(−,+),(+,−),(0,0,+dD),(0,0,−dD),基准 |
| GetCalibCenterPlatformPickMovePos | 4 点：(X0,Y0,D0),(X0,Y0,D0+dD),(X0,Y0,D0−dD),基准 | 同上 8 点 |
| GetCalibPlatformPickMovePos_XYD | 12 点：P0–P8 同上 9 点，P9=(0,0,−dD)，P10=(0,0,+dD)，P11=基准；dx/dy/dD 另按 `m_bCalibrateChange{X,Y,D}Direction` 再取反（1979–1997） | 空表 |

`m_bCalibSendRelativePos` 时整表改为“相邻差分”：P[i]←P[i]−P[i−1]（倒序），P0=0（1550–1563）。计数函数恒返回 10 / 4。

**9 点 H 拟合**（2187–2377、2599–2826）：d_k = I_k − I_0（k=0..8）；对应的平台量 m_k 依次为 (0,0),(+X,+Y),(+X,0),(+X,−Y),(0,−Y),(−X,−Y),(−X,0),(−X,+Y),(0,+Y)，X/Y 为平台坐标步长——**恰为走位表平台位移的相反数**（注释 2282：相机随轴动，视作物体反向动）。`sfGetHomography(d,m,h,dof)`，dof=`GetHomographyDOF()`，合法值 eAuto/eScaleRotate/eScaleXYRotateXY/eProject，其它（含 `eScaleRotateMirror`）记日志后改 eAuto。PickEX 恒用 dof；XYPickEX 仅 `m_bPlatformPick` 时用 dof、否则用默认重载。结果：SetPlatformTransferH(h)、I_b=I_0、Q_b=当前轴位、`m_cpObjectMarkImgCoordPos[0..8]`=9 个像素；XYPickEX 另置 M_b=(0,0)、α=0、Valid。最后把本结果复制到同一扩展组的所有 Mark（单相机拾取）（2352–2360）。开头都会用 `m_vAlignerCalibInfos` 刷新 `m_vCalibratedInfos`（深拷贝或按平台/相机类型新建）。

**5 点 2×2**（ExecuteCalibrateXYSingleCamPick，2829–3004）：取像素 1..4（来自 8 点表 P1..P4）。
平台位移 D1=(−2X,−2Y)（P1→P2），D2=(+2X,−2Y)（P3→P4）；像素差 e1=I2−I1，e2=I4−I3。解
`[e1x e1y 0 0; 0 0 e1x e1y; e2x e2y 0 0; 0 0 e2x e2y]·[a11 a12 a21 a22]ᵀ = [D1x D1y D2x D2y]ᵀ`（`MatrixInvert` 4×4，奇异返回 FALSE）。注意此处用**正向**位移，与 9 点版的“取反”约定相反。M_b=0，α=0，Valid。

**旋转中心（D 段，ExecuteCalibrateCenterPickSingleCamEX，2380–2596）**：要求结果数 = `CALIBMOVEPOS_XYNUM+CALIBMOVEPOS_DNUM = 10+4`（`vsBaseAlignTool.h:24-25`）。I0=XY 段基准像素，I10=起点，I11=正转 δ，I12=反转 −δ（δ=`m_dPlatformCalibMovement.m_dAngle`），h 取**已提交的** C_n 的 H。`vfCalibBenchMarkPlatformPos`（`vsAlignBase.cpp:190-236`）：
T(δ)=R(δ)−I，S=H(I10−I0)，R±=H(I11/12−I0)，B=H(0)；p± = T(±δ)⁻¹(R± − S)（起点相对旋转中心）；M± = p± + B − S；**M_b = (M+ + M−)/2**。α=0，Valid；`m_cpObjectMarkImgCoordPos[9..11]` = 像素 11/12/13（`CALIBMOVEPOSNUM=12`）。

**全局二维码板 H2**（3006–3532）：b_k = H1(I_k)（H1 取刷新后的 C_n）；用 b_k−b_0 对 m_k（同 9 点取反模式）拟合 H2；**H = H2·H1**（3×3 行优先矩阵乘，3204–3214）；`sfGetHomographyMaxErrorInverseProject` 得最大反投影误差 dis，存 `SetMarkPlatformCoordPosRefineOffsetH2((dis,dis))`；SetPlatformTransferH(H)，M_b=0，α=0。XY 版置 Valid，ShareXY 版 `SetValid` 被注释（3517）。两版都未设 I_b。

### 5. 折弯检测坐标（FAAL / FCHB / FVAL）
**标定槽选择**（Target/Object 两函数一致，3569–3760、3928–4113）：
- 未启用产品扩展 → 槽 `i+Mark·m_nAlignnExProductIndex`；
- 扩展 & `m_bBendAlignProcess`（缺省 TRUE，`vsBaseAlignTool.cpp:355`；FAAL 等常规流程）：`BendAlignDmCode` → 最大扩展槽 `i+Mark·MaxNum`，否则当前扩展槽；
- 扩展 & FCHB（`OnSerialCameraACFInspectCandidateExFCHB` 在调用检测前置 FALSE、后复位 TRUE，`vsXYDVisionAlign.cpp:665-667`）：`m_bBendingInspect && m_bBendInspectDmCode` → 最大扩展槽，否则当前扩展槽。
- 相机平台 SepX/SepXY 时，先把相机小轴/大轴实时位置从 `m_vv…MultiEx[所选扩展]` 拷入，再走 6 参换算。

**单点换算 MainPos**：
- 常规分支（B/D/E）：P = M_b − mask∘s∘(a − Q_b) + Δ' + c + e，θ=θ_img+α。mask：XDPY/XDPY1 置 y=0；XYPD/XY/X/Y 置 x=y=0；其它（XYD）保留。目标对象分离、非 XYPD、目标 Mark（i%Mark ≥ Mark/2）、`!m_bTarObjCamSepNoAxisCalib` 且 `m_eTarAutoCalibAlignMode==eAlignOnObject` 时，Q_b 改用对应对象槽 `n−Mark/2` 的轴位（5245–5249）。
- 二维码分支（A/C）：轴偏移算了但被丢弃，**M_b 强制 0，d = I（绝对像素，不减 I_b）**，没有 eAlignOnObject 替换。
- Δ' 选择：未分离 → 9 点用 H/H2∘H1，否则 A·d；目标对象分离时，“9 点侧”（XYPD 下为目标 Mark，其它平台为对象 Mark）用 H/H2∘H1，另一侧若 `CalibTargetMarkPatternMode ∈ {eSinglePatternGuanlian4Point, eDmCodeCalib}` 或 `eTarAutoCalibAlignMode != eAlignDefort` 用 H，否则把 A 嵌成 [A 0;0 1] 投影（等于 A·d）。
- 相机运动项（仅相机平台 ∈ {SepXY, SepX, ShareX}）：c：ShareX → (s_cx·(a_x−Q_b,x), 0)；SepXY → m=按 `GetCamDirectX/Y`（None 轴为 0）取相机轴差并乘方向号，c = A_cam·m；SepX → c=(m_x·A_cam11, m_x·A_cam12)。e（相机所在大轴）：ShareX → (s·Δb_x, 0)；SepXY → 按 `GetCamPlatformAxisDirectX/Y` 取差乘号；SepX → 0。P += c + e。
- Common（4491–4633）：主点 + `MaxAuxiliaryPosNum=4` 个辅助点（`CCoordPos` 缺省即带 4 个 (0,0) 辅点，`vsAlignToolDef.h:57,67`）逐点换算，辅点用主点角度、换算时暂关日志；任一点失败（&& 短路）返回 false。

**目标归一化**（3762–3884）：T_i −= s∘(A_obj,k − A_tgt,i)（仅 XY），k：`eTargetMoveByPlatform` → i；目标对象分离 → `size/2−1`；否则 `size−1`。扩展 & 二维码模式（FAAL BendAlignDmCode / FCHB 双开关）时该偏移置 0。

**虚拟 Mark**（4115–4159）：`m_bBendInspectTransmitAlign` 且 2 Mark 时，V_i = P_i + R(θ_obj)·`m_BendInspectObjectVirtualMarkOffset[i]`，返回虚拟点。

**ExeBendInsInfoCalcu**（4164–4476）：先按同样的槽选择校验标定（−1 空 / −2 无效；FCHB 这里只看 `m_bBendInspectDmCode`）。目标点：分离时取 Mark2/3，否则 0/1；对象点：`m_bFVALProcess` 时取 `m_ObjectMarkPlatformPos_Aligned_ForBendInspect`，否则 Mark0/1。
c_T = 目标中点，θ_T = 目标连线角，D_T、D_O = 两点距离。目标系：T0'=(−D_T/2,0)，T1'=(+D_T/2,0)；对象：**O' = R(−θ_T)(O − c_T)**，即 x'=x cosθ+y sinθ，y'=−x sinθ+y cosθ。输出 vTarget={T0',T1'}，vObject={O0',O1'}，vdDistance={D_T,D_O}。

### 6. 点胶
- **像素→平台（物体随平台）**（7559–7676）：P = M_b − s∘(a − Q_b) + [9 点 ? H(I−I_b) : 0]，θ=θ_img+α。非 9 点时像素项为 0（不用 A）。
- 点胶轴号 s'：轴方向为 `eDirectPositive` 时 −1，否则 +1（7298、7707、7766）。
- **C2G**（ExecuteCameraToGlue 7245–7323）：P = 目标 Mark nCam 的平台坐标；**C2G = A_teach − s'∘P**，A_teach=`m_PlatformAxisPos`（出胶示教轴位），存 `GlueTeachInfo(ex).SetCameraToGlueOffset`。
- 平台→点胶轴：**G = C2G + s'∘P**；点胶轴→平台：**P = s'∘(G − C2G)**（角度均不处理）。
- 平台↔Mark 系：x_m=(P−M)·u，y_m=(P−M)·n（退化时置 0，见疑点）；逆：P = M + x_m·u + y_m·n（7907–7956）。
- **ExacuteGlueTeach**（7325–7483）：Mark 平台坐标来自 GlueTeachInfo 的示教像素/轴位（要求 2 或 4 Mark，仅用 Mark0/1）。type 0：输入绝对轴位 G_i → P_i → Mark 偏移；type 1：输入 Mark 偏移 → P_i → G_i；type 2：输入平台坐标 P_i → Mark 偏移与 G_i。全部回写 GlueTeachInfo（PosOffset / PlatformRelCoordPos / PlatformAbsCoordPos）。
- **ExecuteGlueAlign**（7960–8136）：对象 Mark 平台坐标（§6 像素换算，槽含扩展）→ 有补偿时同 §3 两步补偿（不切换补偿序号）→ 实时 Mark 系；对每个胶点 k：P_k = M + off_k 的 Mark 系逆变换，再绕平台原点旋转 `GetGlueTeachPlatformPosAngle(k)`（`vfGetTransformRotateShiftPoint(P,ang,0,0)`，`vsAlignBase.cpp:109-121`），G_k = C2G + s'∘P_k'；角度分量保持缺省 0。结果 `m_vGlueAbsolutePlatformPos`，`GetGluePlatformMovementResults` 原样转为轴位对象（bAbsPos 未用）。

## 接口与调用关系
本范围调用：
- 基类 `vsBaseAlignTool.cpp`：`ConvertImagePosToCurPlatformPos`、`ExecuteDisCorPoint`、`MarkCoordOffsetRotationObjectPlatformPos`、`MarkCoordOffsetXYObjectPltfmPt`、`GetHomographyDOF`、`GetCalibrateChangeXYDDirection`(893–899)、`AlignToolLogRecord`。
- `vsAlignBase.cpp`：`vfCalibBenchMarkPlatformPos`（h 版 190–236）、`vfGetTransformRotateShiftPoint`(109–121)。
- svHomography：`sfGetHomography`、`sfHomographyProject`、`sfGetHomographyMaxErrorInverseProject`；svMeasure：`sfAngleLine2Line`；`MatrixInvert`；scLine/scDegree（`Include/svLine.h:62,77,89`，`svAngle.h:92-96`）。

调用本范围：
- `VisionASM10/vsXYDVisionAlign.cpp:38253` → ExacuteBenchMarkPick（失败报 `eBenchMarkPickInfoIsNull`）。
- `vsBaseAlignTool.cpp:33116-33118` ExecuteAlign：`m_bPlatformPick` 时 → ExecuteAlignPick。
- `vsBaseVisionAlign.cpp:36827/36831/36843/36895` → GetCalibPlatformPickMovePos / GetCalibCenterPlatformPickMovePos / _XYD（ShareXY 时 nMarkType 0=XY、1=D；ShareXYD → _XYD）。
- `vsBaseAlignTool.cpp:1304/1309` → 两个计数函数。
- `vsBaseAlignTool.cpp:5204-5232`：`m_bPlatformPick` 且 SepFix/ShareXYD、nMarkType==1、XY 平台 → XYSingleCamPickEX（9 点）/ XYSingleCamPick。ShareXY 拾取标定实际走 `ExecuteCalibrateSingleCamTarget`（5634–5643，别的分片）。
- ExecuteCalibratePickSingleCamEX、ExecuteCalibrateCenterPickSingleCamEX、两个 WholeDm…Pick：全仓 .cpp 无调用（仅基类空实现 `vsBaseAlignTool.cpp:41667-41697`）。
- `vsBaseVisionAlign.cpp:52656` → ExeBendInsInfoCalcu；`vsXYDVisionAlign.cpp:665-667,744-746` → SetBendAlignProcess。
- `DlgCalcCamToGlue.cpp:793`→`vsBaseVisionAlign.cpp:53539`、`vsXYDVisionAlign.cpp:71042` → ExecuteCameraToGlue；`vsBaseVisionAlign.cpp:53553` → ExacuteGlueTeach；`vsXYDVisionAlign.cpp:69080` → ExecuteGlueAlign；`70758` → GetGluePlatformMovementResults。

## 复刻要点
1. 符号：平台坐标 = s·轴坐标（s 仅在 eDirectNegative 时为 −1）；点胶链用的是“eDirectPositive 取反”的 s'，二者不能混用。
2. 9 点拾取标定的平台目标向量是走位表平台位移的**相反数**，顺序固定（0,(+,+),(+,0),(+,−),(0,−),(−,−),(−,0),(−,+),(0,+)），像素用相对 I_0 的差；5 点版用正向位移。
3. 拾取像素换算加的是**轴绝对位**（ShareXY/XYD）或**标定轴位**（SepFix），不是轴差；物体随平台的换算（折弯/点胶）是“减轴差”。
4. 两 Mark 的 Mark 系：x 轴沿 Mark0→Mark1，y 轴为其 +90°；拾取示教在 dx/dy/ΔX 恰为 0 时失败，点胶版置 0——要复刻成两种不同的退化行为。
5. ΔD = K_b.d + SignedNormMod180(θ_obj−θ_bench) − K_c.d，范围 [−90°,90°)；对位 ΔX/ΔY 用对象 **Mark1** 的拍照轴位作为“当前拾取位”。
6. 象限槽阈值：≤45、≤135、≤225、<315 的开闭区间按 §3 原样实现；补偿序号 = 4·ex + 象限（区域补偿开启时直接用当前序号）。
7. 走位表点数与顺序、相对模式的倒序差分、D 直线驱动 sin/tan 换算、_XYD 的标定方向翻转，PLC 只认这些数值，必须逐点一致。
8. 旋转中心：用正、反两次旋转各解一次再取平均；H 取已提交标定。
9. 折弯二维码模式：M_b=0、绝对像素、不做轴补偿、不做目标归一化；常规模式要按平台类型屏蔽轴偏移分量。
10. 折弯检测输出在“目标坐标系”：目标两点固定为 (∓D_T/2,0)。
11. 点胶输出只有 XY，D 恒 0；胶点角度只用于把点绕平台原点转。

## 疑点与缺陷
1. ExacuteBenchMarkPick 所有 `return FALSE` 分支都泄漏已 new 的 pBenchFixInfo（178、231、311、498 等）；返回 FALSE 即 NULL 指针。
2. 拾取位修正（329–338）把 **Mark 坐标系偏移**直接加到活动标定的平台坐标 M_b 上（坐标系混用），且原地改写 m_vAlignerCalibInfos。
3. GetObjectMarkPickPlatformPos / 点胶两个 GetXxxGluePlatformPos 忽略换算返回值，`m_vbOK` 恒 TRUE，后续 `IsAllMarkPlatformPosOK()` 检查失效（1317、7513、7548）。
4. ShareXYD 与 ShareXY 同样处理（626–627），相机随 D 转动的影响未补偿。
5. 计数函数恒返回 10/4，但非 9 点 XY 段生成 8 点；_XYD 生成 12 点却没有对应计数覆盖，非 9 点时返回空表（2108–2180 被注释）。
6. 走位生成先解引用 `m_PlatformAxisPos`（1412）后才判空（1458），判空无意义。
7. `HomographyDOF::eScaleRotateMirror` 被当作非法值改成 eAuto（2319–2322 等）。
8. 5 点 2×2 用正向位移，9 点 H 用反向位移；同一 XY 拾取分派（SepFix 与 ShareXYD 都会进）两种算法得到相反符号的映射，需现场核对。
9. PickSingleCamEX / CenterPickSingleCamEX / 两个 WholeDm…Pick 无调用者（死代码）；ShareXY 版 WholeDm 不置 Valid（3517）。
10. 2554–2555 连续两次 Format，第一条日志被覆盖。
11. MainPos SepX 相机项用 A_cam12 求 Y（5118 等），SepXY 用 A_cam21（5092），行列不一致，疑为笔误。
12. MainPos 二维码分支算出的轴偏移被立即丢弃（4806 后 4813 置 0）；5 个分支 2600 行复制粘贴，改一处易漏。
13. ExeBendInsInfoCalcu 的 FCHB 校验只看 `m_bBendInspectDmCode`（4221），而取坐标看 `m_bBendingInspect && m_bBendInspectDmCode`，可能校验的槽与使用的槽不同；只有一条错误路径设 `m_eAlignLogType`（4189）。
14. GetBendInsObjectPlatformPos 在 Mark≠2 且开启虚拟 Mark 时 dDegLx 未初始化（4117）。
15. 点胶像素换算在非 9 点标定下像素项恒 0（7651）；ExecuteCameraToGlue 判 `m_vCalibratedInfos` 非空却用 `m_vAlignerCalibInfos`（7252/7259），`GetGlueTeachInfo` 返回值不判空（7311）。
16. ExacuteGlueTeach 先用原 nExIndex 取 GlueTeachInfo，再在未启用扩展时把 nExIndex 置 0（7328–7338）；GetTargetMarkGluePlatformPos 槽号不含扩展偏移（7537）。
17. 多处 `Format("…X=%f,Y=%f,D=%f", x, y)` 少一个实参（7604、7614、7621、7632、7710、7717、7724），未定义行为。
18. ConvertPlatformPosToMarkPlatformPos 的 Ly 段：dy>0 且 ΔX==0 时保留无符号长度（7878–7891）；Mark 连线竖直时 x 恒 0。
19. 拾取/常规换算对全局二维码板用 H2(H1(I−I_b))：H1 是“绝对像素→靶标”映射，作用在差向量上只有 I_b=(0,0) 时才正确；两个 WholeDm…Pick 标定函数都不设 I_b，依赖上游二维码标定把 I_b 置 0（未在本范围核实）（674、4853 等）。
20. ExecuteAlignPick 用固定长度 6 的数组；`sfAngleLine2Line` 返回值未检查（1213）；象限判定在 ≥315° 回到 0，与 4 槽“近 0/90/180/270”的语义一致但边界 45/135/225 归入较小槽。
