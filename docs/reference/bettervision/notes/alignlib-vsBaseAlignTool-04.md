# alignlib-vsBaseAlignTool-04 对位算法基类（第 4/5 段，vsBaseAlignTool.cpp 28413–37912）

本段覆盖：5VS5 产品位姿尾段与位姿分派、对象 Mark 的五类坐标补偿（Mark/平台/混合/对角1/对角2）、补偿总控、对位总控 `ExecuteAlign` 与四种求解流程（不分离 / 分离 / 尺寸虚拟 / 点胶）、八字补偿、目标补偿与目标固定补偿、XYPD 两次求解、输出偏差换算（方向、XDPY、反向、贴合轴、D 轴直线驱动）、拾取平台修正、像素→平台坐标的几个入口、日志落盘。
文件均为 `vsAlignTool10/vsBaseAlignTool.cpp`（下文只写行号），其它文件写全名。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseAlignTool::GetProductPosAngle_5VS5（尾段） | 28160–28936（本段 28413 起） | 5 点产品中心与角度：权重=1 分支尾部（CH3/CH4 为圆）+ 权重≠1 分支（四角矩形求中心）+ Custom |
| vcBaseAlignTool::GetProductPosAngle | 28938–29039 | 按 分离/不分离 + Mark 数分派到 1VS1..5VS5 |
| vcBaseAlignTool::MarkCoordOffsetRotationObjectPlatformPos | 29042–29175 | Mark 坐标系角度补偿：绕产品中心旋转对象点（含辅助点） |
| vcBaseAlignTool::MarkCoordOffsetXYObjectPltfmPt（2 参） | 29178–29329 | Mark 坐标系平移补偿：沿产品角度方向平移对象点 |
| vcBaseAlignTool::MarkCoordOffsetXYObjectPltfmPt（4 参，八字） | 29333–29402 | 同上但补偿量由参数给定，不做方向/对调处理 |
| vcBaseAlignTool::MarkCoordDiagonalOffsetRotationObjectPlatformPos | 29409–30397 | 对角补偿-旋转：绕 P0P1 中点旋转（3/6 点分支中心退化为原点） |
| vcBaseAlignTool::MarkCoordDiagonalOffsetXYObjectPltfmPt | 30401–31484 | 对角补偿-平移：沿“P0→P1 方向 − 对角线角”平移 |
| vcBaseAlignTool::PltfmCoordOffsetRotationObjectPltfmPt | 31490–31571 | 平台坐标系角度补偿：绕平台原点旋转 |
| vcBaseAlignTool::PltfmCoordOffsetXYObjectPltfmPt | 31576–31693 | 平台坐标系平移补偿：直接加 XY |
| vcBaseAlignTool::ConvertImagePosToCurPlatformPosBoard | 31698–31915 | 靶标标定用：图像坐标→当前平台坐标（含轴偏移、可选畸变校正） |
| vcBaseAlignTool::GetAlignProductOffset | 31917–31940 | 产品偏差输出（轴方向 + XDPY 的 Y 取反） |
| vcBaseAlignTool::GetAlignProductOffsetXYPD | 31942–31960 | XYPD 产品偏差输出（只做轴方向） |
| vcBaseAlignTool::GetAlignPlatformOffset | 31961–31992 | 平台偏差输出（轴方向 + XDPY + 贴合轴） |
| vcBaseAlignTool::GetAlignFitPlatformOffset | 31995–32093 | 贴合轴（大小轴）示教/实际差导致的附加 XY |
| vcBaseAlignTool::GetAlignPlatformPosOffset | 32096–32175 | 下发给运动的平台偏差（方向、XDPY、反向开关、贴合轴、D 直线驱动换算） |
| vcBaseAlignTool::GetAlignPlatformPosOffsetPickRevise | 32177–32245 | 拾取修正量的同口径输出（无贴合轴） |
| vcBaseAlignTool::AlignToolLogRecord | 32250–32337 | 详细日志落盘 D:\VisionASMLog\AlignToolInf_*.txt |
| （注释掉）AlignToolLogRecord(path,…) / AlignToolLogRecordFormat | 32339–32397 / 32399–32451 | 死代码 |
| vcBaseAlignTool::AlignToolLogRecordProduct | 32453–32524 | 每片产品一行汇总日志 AlignToolProductInfo_Platform%d.txt |
| vcBaseAlignTool::CalculateCalibTargetProcessData | 32526–32630 | 目标/对象相机图像坐标互映射（标定目标界面显示用） |
| vcBaseAlignTool::IsExecuteCoordinateCompensation | 32632–32646 | 任一补偿分量 |·|>1e-6 才需补偿 |
| vcBaseAlignTool::ExecuteCoordinateCompensation | 32648–33017 | 补偿总控：按补偿坐标系类型调度旋转+平移 |
| vcBaseAlignTool::GetAlignOffsetRevise | 33020–33102 | XD/YD 缺轴平台的拾取回转修正 XY |
| vcBaseAlignTool::ExecuteAlign | 33107–33156 | 对位总入口，按模式分派 Case1/2/3/7、FVAL、Pick |
| vcBaseAlignTool::IsWeightAlign | 33161–33177 | 是否权重对位（4VS4/5VS5 若干类型） |
| vcBaseAlignTool::GetProductBaseAndWeightPosInfo | 33179–33200 | 返回 对象/目标 基准点（+权重点） |
| vcBaseAlignTool::ExecuteAlign_Case1 | 33204–34069 | 目标对象不分离的对位求解 |
| vcBaseAlignTool::ExecuteAlign_Case2 | 34072–35033 | 目标对象分离的对位求解 |
| vcBaseAlignTool::ExecuteAlign_Case3 | 35036–36553 | 分离 + 按产品尺寸虚拟对象/目标两点（仅 4VS4 八相机） |
| vcBaseAlignTool::ExecuteAlign_Case5 | 36556–36559 | 高低平面对位：空桩 return FALSE |
| vcBaseAlignTool::ExecuteAlign_Case6 | 36562–36565 | 八字对位：空桩 return FALSE |
| vcBaseAlignTool::ExecuteAlign_Case7 | 36568–37444 | 分离 + 点胶对位（目标、对象同一组相机） |
| vcBaseAlignTool::ConvertImagePosToCurPlatformPos（3 参） | 37450–37527 | 图像→平台（标定姿态下，不含轴偏移、不做畸变） |
| （注释掉）ConvertImagePosToCurPlatformPos 4/5 参 | 37531–37543 | 死代码 |
| vcBaseAlignTool::ConvertImagePosToCurPlatformPos（6 参） | 37547–37551 | 转调 Common |
| vcBaseAlignTool::ConvertImagePosToCurPlatformPosCommon | 37560–37702 | 主点+辅助点逐点转换，畸变校正，汇总 |
| vcBaseAlignTool::ConvertImagePosToCurPlatformPosMainPos（前段） | 37704–37912（续至下一分片） | 单点转换；本段只覆盖“分离且目标不做轴标定（H 映射）”分支前半 |

本范围无宏/结构体定义。引用到的常量：`MAXPOSNUM=10`（Include/vsAlignToolDef.h:21）、`MaxAuxiliaryPosNum=4`（同:57）、`eDirectNegative=-1/eDirectPositive=1/eDirectNone=2`（同:362-367）、`eDriveDirect=0/eDriveLine=1`、`eDriveLineFixed=0/eDriveLineShift=1`（同:376-387）、平台类型枚举（同:318-337，XYD=0, XY=3, XD=7, YD=8, XDPY=9, XDPY1=10, XYPD=11, X=12, Y=13）、补偿坐标系 `eMarkCoord=0, ePlatformCoord=1, eMarkPlatformCoord=2, eMarkCoordDiagonal=3, eMarkCoordDiagonal2=4`（Include/vsAlignToolParam.h:426-433）、`eTargetNoMove=0/eTargetMoveByPlatform=1`（Include/vsBaseAlignTool.h:106-110）。

## 工作原理

### 0. 坐标约定与两个基础变换

- 全局平台坐标系：X 右为正、Y 下为正、D 顺时针为正（左手系，图像同向）（Include/vsAlignToolDef.h:352-358 注释）。各轴实际方向用 `m_nPlatformX/Y/DCoordType`（±1）描述，反向即乘 −1。
- 旋转平移 `vfGetTransformRotateShiftPoint(p, θ, sx, sy, c)`（vsAlignBase.cpp:109-120）：
  p' = c + R(θ)(p − c) + (sx, sy)，R(θ) = [[cosθ, −sinθ],[sinθ, cosθ]]，θ 为度。在 Y 向下坐标中 θ>0 视觉上为顺时针。
- 沿角度平移 `vfGetTransformShiftAlongRotateAnglePoint(p, α, dx, dy)`（vsAlignBase.cpp:124-133）：p' = p + R(α)(dx, dy)，即在“以 α 为 X 轴”的产品坐标系里平移。
- `CCoordPos` 缺省构造：X=Y=D=0，辅助点 4 个全 0（Include/vsAlignToolDef.h:61-70）；`Offset(dx,dy)` 同时平移主点与全部辅助点（同:212-218）。

### 1. 产品位置与角度（补偿的旋转中心与平移方向）

`GetProductPosAngle`（28938-29039）分派：
- 分离（`m_bTargetObjectCamSeparate`）：`m_iMarkNum` = 2/4/6/8/10 → 1VS1/2VS2/3VS3/4VS4/5VS5；
- 不分离：1/2/3/4/5 → 同上；其它返回 FALSE。各子函数在前一分片。

`GetProductPosAngle_5VS5` 本段部分（28413-28936）：
- 权重=1 分支尾部（28400-28512）：圆辅助点在 CH3/CH4 时，产品位置 = 该圆点；角度取其余四个角点构成矩形的一条边。
- 权重≠1 分支（28515-28916）：`GetAlignerCirclePos()` 0..4（缺省 0）指出圆在哪个通道，其余 4 点视作矩形四角 A,B,C,D（A–B 横边、A–C 竖边、C–D/B–D 为对边）。
  - 中心：L1 = 直线(mid(A,B), mid(C,D))，L2 = 直线(mid(A,C), mid(B,D))，中心 = L1∩L2（`sfInterSectLineLine`，平行则返回 FALSE）。各情形四角取法：圆在 CH0→角点(1,2,3,4)；CH1→(0,2,3,4)；CH2→(0,1,3,4)；CH3→(0,1,2,4)；CH4→(0,1,2,3)（28548-28915）。
  - 角度：|AC| > 1.1·|AB| 时认为“竖边更长”，用竖边：θ = NormMod180(∠(A→C))∈[0,180)，若 θ>45 则 θ−=90；否则用横边 θ = SignedNormMod180(∠(A→B))∈[−90,90)。阈值 1.1 为魔数。
- `eAlignerPos12345_Custom`：调 `GetCenterPointAndAngle`（42043），但**缺 break 落入 default 返回 FALSE**（28920-28930）。

### 2. 对象 Mark 的补偿（五个原语）

补偿量来源（`m_AlignermentParam`）：`GetAlignerOffset()`（当前补偿序号的 X/Y/D）+ `GetAlignerBaseOffset()`（基础补偿）；内部基准对位 `m_bInnerAlignBench` 时 Mark 原语改用 `GetAlignerBenchOffset()`。开关：`m_ProductOffsetInfo.m_bEnableProductOffsetX/Y/DDirection`（取反）、`m_bEnableProductOffsetXSetting`（X/Y 对调）。

**2.1 Mark 角度补偿** `MarkCoordOffsetRotationObjectPlatformPos`（29042-29175）
- (c, α) = GetProductPosAngle(输入点)（返回值未检查）。
- D = off.D + base.D；innerBench 时 D = bench.D；DDirection 开 → D = −D。
- 每个对象点及其辅助点：p' = c + R(D)(p − c)。分离时只处理前 `m_iMarkNum/2` 个，否则 `m_iMarkNum` 个。输出点的 `m_dAngle` 被置 0（新建 CCoordPos 只拷 XY）。

**2.2 Mark 平移补偿** `MarkCoordOffsetXYObjectPltfmPt`（29178-29329）
- (c, α) = GetProductPosAngle(**已旋转的点**)——平移方向包含了 2.1 的补偿角。
- (dx, dy) = off + base（innerBench → bench）；XDirection/YDirection 各自取反；XSetting 开 → 交换 dx/dy。顺序：先取反后交换。
- p' = p + R(α)(dx, dy)（辅助点同）。
- 4 参重载（29333-29402，八字用）：(dx,dy) 由参数直接给定，不取反不交换。

**2.3 平台角度补偿** `PltfmCoordOffsetRotationObjectPltfmPt`（31490-31571）
- D 同 2.1（不看 bench）；p' = R(D)·p（绕平台坐标原点，即 D 轴旋转中心）。
- 辅助点只在 2VS2 类型 ∈ {MainPosP1_AuxiPosL2(3), Auxi_L12L1(5), Auxi_L12L2(6)} 时旋转，否则输出辅助点为 0（代码把 3 写了两遍，漏了 AuxiPosL1_MainPosP2(4)）。

**2.4 平台平移补偿** `PltfmCoordOffsetXYObjectPltfmPt`（31576-31693）：(dx,dy) 同 2.2 的取反/对调规则（不看 bench），p' = p + (dx, dy)；辅助点规则同 2.3。注释称偏移量是“全局平台坐标系方向，X 右 Y 下 D 顺时针”。

**2.5 对角补偿**（20160510 新增）
- 对角线角 `AngleDiagonalCalculate(L1, W1, mode)`（vsAlignBase.cpp:353-380）：mode0 对角线 (−L/2,−W/2)→(L/2,W/2)，mode1 (L/2,−W/2)→(−L/2,W/2)；γ = SignedNormMod180(∠)，即 mode0 γ=atan(W1/L1)，mode1 γ=−atan(W1/L1)。mode∉{0,1} 或尺寸≤0 → false。
- 两对角线夹角 `AngleOffsetCalculate(L1,W1,L2,W2,mode)`（vsAlignBase.cpp:287-325）：对象对角线与目标对角线之间的角（`sfAngleLine2Line`）。
- 尺寸差平移 `XYOffsetCalculate`（vsAlignBase.cpp:329-350）：dx = ((L2−L1−F1) − F1)/2 = (L2−L1)/2 − F1，dy = (W2−W1)/2 − F2（F1/F2 为左/上留边）。
- 旋转原语 `MarkCoordDiagonalOffsetRotationObjectPlatformPos(θ, …)`（29409-30397）：2 点（不分离）/4 点（分离）：c = (P0+P1)/2，p' = c + R(θ)(p−c)；3 点/6 点：中心计算整段被注释，c 留在 (0,0)（绕原点旋转）。不处理辅助点；其它点数直接 return（输出保持调用方初值）。
- 平移原语 `MarkCoordDiagonalOffsetXYObjectPltfmPt(pts, dirPts, (dx,dy), out)`（30401-31484）：γ 同上（失败直接 return）；2/4 点：β = SignedNormMod180(∠(dirP0→dirP1)) − γ（度）；p' = p + R(β)(dx, dy)。3/6 点：β 的计算被注释，变量未初始化即使用（UB）。

### 3. 补偿总控 `ExecuteCoordinateCompensation`（32648-33017）

- bOffset = 六个分量（base X/Y/D、cur X/Y/D）中任一 |·|>1e-6（同 `IsExecuteCoordinateCompensation` 32632-32646）。bOffset 为假时输出 = 输入（对角模式仍先做尺寸校验）。
- 旋转输入：`GetVirtualObjectMarkEnable()` 为真时用虚拟 Mark 坐标 `vVirtualObjectPlatformPos`，否则用实测点；平移输入总是上一步旋转结果。
- 按 `GetAlignerOffsetCoordType()`：
  - eMarkCoord：2.1 → 2.2。
  - ePlatformCoord：2.3 → 2.4。
  - eMarkPlatformCoord（混合）：2.1 → 2.4。
  - eMarkCoordDiagonal：先校验 L1,W1,L2,W2>0 且 mode∈{0,1}，否则 FALSE。θ = AngleOffsetCalculate(...) + D'，D' = ±(off.D+base.D)（DDirection 取反）；旋转用 θ，方向参考点 = 旋转前的点；(dx,dy)=(off+base)，取反、对调后，若 `ProductSizeInfo.m_bOffsetXYEnable` 再加 XYOffsetCalculate 的 (dx,dy)；然后 2.5 平移。若 2VS2 类型为 3/4/5/6（辅助点类）→ 补偿后仍返回 FALSE。
  - eMarkCoordDiagonal2：同上，但方向参考点 = 原始点只绕中点转 D'（不含对角夹角）。
  - 其它：FALSE。
- 每步写日志“Mark角度补偿后平台坐标%d…”等。
- 物理含义：补偿是把**对象**点虚拟移动 c，再让虚拟对象与目标重合，于是真实产品最终落在“目标 − c”（八字补偿处的注释 33756-33759 明确了这一点：想让对象向下 ΔY，就补偿 −ΔY）。

### 4. 像素 → 平台坐标

记标定结果（`m_vAlignerCalibInfos[i]`）：基准 Mark 平台坐标 Pb、基准 Mark 图像坐标 Ib、2×2 矩阵 A、9 点 H（`m_PlatformTranferH`）、标定时轴位置 Ab、图像→平台夹角 φ（`m_dImageToPlatformAnlge`）。`m_PlatformCalibType`：0=5 点（2×2），1=9 点（H）。

**4.1 3 参版**（37450-37527）：校验 0≤i<m_iMarkNum·(m_nMultiCalibExtensionMaxNum+1)，9 点须 IsValid。
Δi = I − Ib；Δp = A·Δi，若 9 点则 Δp = H(Δi)（`sfHomographyProject` 作用在**偏差向量**上）；P = Pb + Δp；角度 = 图像角 + φ。**不扣轴偏移、不做畸变校正**（轴偏移代码已注释 37489-37497），即“标定姿态下”的平台坐标。

**4.2 Board 版**（31698-31915，仅 `ExecuteCalibrateBoardSingleCamEX` 12640 调用）：
1. 若 !DistortionCorrected 且 `m_nEnableDisCor`：日志打印 15 个非线性参数和 RMS，`ExecuteDisCorPoint`（16484）校正主点与辅助点。
2. ΔA = (Acur − Ab)，按轴方向乘 ±1；平台类型修正：XDPY/XDPY1 → ΔA.y=0；XYPD/XY/X/Y → ΔA=0。
3. Pb' = Pb − ΔA（“平台平移对基准 Mark 平台坐标影响方向相反”）。
4. Δp = A·Δi；9 点时：分离模式只对对象侧（i < m_iMarkNum/2）改用 H，目标侧仍用 A；不分离一律用 H。
5. P = Pb' + Δp，角度 = 图像角 + φ。全程详细日志。

**4.3 Common**（37560-37702）：畸变校正（按 `m_vpCalibrateParam[i%m_iMarkNum]->m_nEnableDisCor`）；把主点 + 辅助点（辅助点角度取主点角度）展开成数组，逐点调 MainPos（辅助点转换期间临时关日志），任一失败 → false 并记“NG”；结果主点 = 第 0 个，辅助点依次回填（角度取各自转换结果）。

**4.4 MainPos 前段**（37704-37912）：分离 && `m_bTarObjCamSepNoAxisCalib` && [(非 XYPD 且为目标位 i%n ≥ n/2) 或 (XYPD 且为对象位 i%n < n/2)] 时：
- 基索引 nB = XYPD ? i + n/2 : i − n/2（目标图像映射到对象相机平台系；XYPD 反过来）。
- 必须 9 点标定；`m_bReadTargetPlatformPos` 为假时两组标定都须 IsValid。
- I' = H_i(I)（本相机的 H 在此模式下是“本相机图像→基相机图像”的映射）。
- ΔA = (Acur − Ab[nB])·方向；XDPY → Y=0；XYPD/XY/X/Y → 0；缺省分支若基相机标定图案为手动二维码/手动标定板 → 0。Pb' = Pb[nB] − ΔA。
- Δi = I' − Ib[nB]；Δp = H_nB(Δi)，若基相机图案为 `eWholeDmcodeBoardCalib(2)`，Δp = H2(H1(Δi))。
- P = Pb' + Δp；角度 = 图像角 + φ_i；随后（37927 起，下一分片）叠加相机轴运动影响。

### 5. 标定辅助 `CalculateCalibTargetProcessData`（32526-32630）

输入目标相机 nCam、基（对象）相机 nBase 的点集，输出两侧互映射的图像坐标（供 `CDlgCalibTargetEx::RecordCalibTargetVisionAlign` 显示，VisionASM10/DlgCalibTargetEx.cpp:4202）。前置：四个向量非空、tar/obj 等长、两输出等长（但不校验输入与输出等长）。
- NoAxisCalib 模式：tar→obj = H(t)；obj→tar = H⁻¹(o)。
- 否则：tar→obj：Δ = H(t − Ib_t) + Pb_t − Pb_o + s∘(Ab_t − Ab_o)（s 直接用轴方向整数值相乘），像点 = H_o⁻¹(Δ) + Ib_o；obj→tar：Po = ConvertImagePosToCurPlatformPos(nBase, o, 当前目标轴位[nBase%n])，像点 = H⁻¹(Po − Pb_t) + Ib_t。

### 6. 对位总入口 `ExecuteAlign`（33107-33156）与错误码

先置 `m_eAlignLogType = eLogDefault`。分派顺序：
1. `m_bFVALProcess` → `ExecuteAlign_FVAL`（vsAlignTool_FVAL.cpp:67）；
2. `m_bPlatformPick` → `ExecuteAlignPick`（41709）；
3. 不分离 且 未开“尺寸虚拟” → Case1；
4. 分离 且 非点胶 且 未开尺寸虚拟 → Case2；
5. 分离 且 开尺寸虚拟：对象或目标任一虚拟 → Case3，否则 Case2；
6. 分离 且 点胶 且 未开尺寸虚拟 → Case7；
7. 其余（例如不分离却开了尺寸虚拟）→ FALSE。参数 `bInspect` 未使用。

`m_nAlignErrNum`：−1 标定信息空；−2 标定无效；−3 对象搜索未全 OK；−4 目标搜索未全 OK；−5 对象平台坐标未全 OK；−6 对象点重构失败；−7 坐标补偿失败；−8 目标平台坐标未全 OK；−9 目标点重构失败；−10 `GetAlginOffset` 失败。以下失败返回 FALSE 但不设错误码：虚拟 Mark 转换、八字距离、拾取修正、Case3 参数校验。标定索引一律 `i + m_iMarkNum·m_nAlignnExProductIndex`（多产品扩展）。

### 7. Case1：目标对象不分离（33204-34069）

1. 校验 i∈[0,n) 标定；对象、目标搜索结果全 OK。
2. 对象平台坐标 `GetObjectMarkPlatformPosForAlign()`（21387）；可选对象点重构 `ExecuteObjectPlatformPosRestruct`（23611）。
3. 对象补偿，逐点 i：取实测（或虚拟 Mark，`ConvertObjectPltfmPtToVirtualPltfmPt` 24480）；非 innerBench：需补偿时调用总控（每个 i 都整体重算一遍，取第 i 个）；innerBench：bench 补偿任一分量非 0 → 2.1+2.2（bench 口径，**不分补偿坐标系类型**，`if(1/*eMarkCoord…*/)`）。
4. 目标平台坐标 `GetTargetMarkPlatformPosForAlign()`（18156）。
5. 目标轴修正，逐点：Δ = s∘(A_obj − A_tar[i])，其中 A_obj = `m_eAlignerTargetMoveType==eTargetMoveByPlatform` ? 对象轴位[i] : 对象轴位[最后一个]；按平台类型：XDPY/XDPY1 → Δy=0；XYPD/X/Y → 0；XY → 若单相机 且 n≠1 且 未开焊接 则 Δ = −s∘(A_obj[last] − A_tar[i])，否则 0；其它类型（XYD 等）若该相机标定图案为手动二维码/手动板 → 0。T' = T − Δ（`Offset(−Δx,−Δy)`，含辅助点）。
6. 可选目标点重构 `ExecuteTargetPlatformPosRestruct`（20841）。
7. 八字补偿（见 §10）。
8. 目标补偿：`m_bCheckAlnTargetOffsetEnable` 且非 innerBench 且 (dx,dy)≠0 → 全部目标点 −(m_dAlnTargetOffsetX, m_dAlnTargetOffsetY)。（Case1 没有“目标固定补偿”。）
9. 清零三组偏差；nPos = n；对象 = vcpObjPlatPos[0..n)、目标 = vcpTarPlatPos[0..n)。XYPD 先做一次辅助求解（§11），再 `GetAlginOffset(obj, tar, m_ProductOffset, m_PlatformOffset, alignedObj, alignedTar)`（40302）。
10. `m_bAccordingToPickPlatformEnable` → `GetAlignOffsetRevise`（§13）。
11. 产品汇总日志；20260130 新增：`m_ObjectMarkPlatformPos_Aligned[i] = alignedObj[i] − (m_PlatformOffset.x, .y)`（原始偏差口径）。

### 8. Case2：分离（34072-35033）

与 Case1 的差异：
- 对象位 [0,n/2)，目标位 [n/2,n)；`m_bReadTargetPlatformPos`（目标平台坐标由外部读回）时不校验目标标定与目标搜索，也不重新转换目标、不重构目标。
- 目标轴修正：若读回目标坐标，先把重构时的轴偏移加回：非 MoveByPlatform 时 T += s∘(A_tar[last] − A_tar[i])（XYPD 为 0）。再算 Δ：MoveByPlatform → A_obj[i % (n/2)]；否则 A_obj[size/2 − 1]；类型规则同 Case1 但 XY 也直接置 0；缺省分支额外：`m_bTargetUseFixedVirtualCoordinates && m_bTarObjCamSepNoAxisCalib` 也置 0。若 `m_bEnableAlnTargetFixOffset`：Δ −= s∘(Ab_obj[0] − Ab_tar[n/2])（两组标定轴位差）。T' = T − Δ。
- 八字补偿、目标补偿同 Case1；之后清零 `m_ObjectBasePos/WeightPos/TargetBasePos/WeightPos`（只有 Case2 清）。
- 目标固定补偿（功能应用3）：非 innerBench 且 `m_bEnableAlnTargetFixOffset` 且 `GetCurTargetFixOffset()` 非 0 → 每个目标点与辅助点 T' = R(fD)·T + (fX, fY)（绕平台原点）。
- 求解：nPos = n/2，对象 = obj[k]，目标 = tar[n/2 + k]（innerBench 也一样，注释说明曾用 tar[k] 导致相机轴场景偏差巨大而改）。
- 贴合轴开启时把含贴合轴的平台移动量写到**平台 0** 日志（35020-35025）。

### 9. Case3：分离 + 按产品尺寸虚拟（35036-36553）

仅适用 4VS4 八相机（索引写死 0..7，临时数组长度 8）。参数：`ProductPositionVirtualInfo.m_bEnableObject/TargetPositionVirtualMode`、`m_nObject/TargetPositionVirtualMode`、`ProductSizeInfo.m_dObjectL1/W1`、`m_dTargetL2/W2`（虚拟侧须 >0，否则 FALSE 且日志写 "3"/"4"）。

| 模式 | 对象 拍照→虚拟 | 目标 拍照→虚拟 | 矩形构造（Po, x 长, y 长, xRot 归一化, skew） |
|---|---|---|---|
| 0 | 12 → 34 | 56 → 78 | (P1, |P1P2|, W, SignedNormMod180, 0) |
| 1 | 34 → 12 | 78 → 56 | (P3, |P3P4|, W, SignedNormMod180, π) |
| 2 | 13 → 24 | 57 → 68 | (P1, |P1P3|, L, NormMod180, π) |
| 3 | 24 → 13 | 68 → 57 | (P2, |P2P4|, L, NormMod180, 0) |

`scAffineRect::SetCornerPoLengthsRotAndSkew` 后取 Po/Px/Py/Popp 四角，Py、Popp 为虚拟点（库在二进制中，按 Cognex 约定推断：y 轴方向 = xRot + 90° + skew，skew=π 即翻到另一侧）。虚拟点角度沿用原数组值。只做位置虚拟，补偿/目标补偿/目标固定补偿同 Case2，**没有八字补偿**。
目标轴修正（36043-36150）：基础 Δ 用 A_obj[size/2−1]（MoveByPlatform 分支被注释）；只要有一侧虚拟，Δ = s∘(A_obj* − A_tar*)，A_obj* = 对象虚拟时取拍照基点轴位（模式 0:0, 1:2, 2:0, 3:1）否则 A_obj[i%(n/2)]，A_tar* = 目标虚拟时取（0:4, 1:6, 2:4, 3:5）否则 A_tar[i]。

### 9b. Case7：分离 + 点胶（36568-37444）

- 对象位与目标位**都是** [0,n/2)（点胶时同一组相机先看目标再看对象，标定校验循环写了两遍）。
- 目标轴修正（36963-37048）：读回目标时同 Case2 先加回重构偏移；Δ 选取同 Case2；置 0 规则与 Case2 不同：`m_bTargetUseFixedVirtualCoordinates && m_bTarObjCamSepNoAxisCalib` → 0，XYPD → 0，XY → 0；**没有** XDPY 去 Y、也没有手动标定板置 0；`m_bEnableAlnTargetFixOffset` 时同样减去两组标定轴位差（Ab_obj[0] − Ab_tar[n/2]）。
- 有八字补偿与目标补偿；目标固定补偿：开启且非 0 → R(fD)·T + f；**未开启**时 `GetDefaultTargetFixOffset`（20929）给出的缺省偏移直接 `Offset` 到所有目标点（仅平移）。
- 求解：obj[k] ↔ tar[k]，k∈[0,n/2)；XYPD 两次求解同其它 Case。

### 10. 八字补偿（Case1 33684-33776、Case2 34617-34709、Case7 37078-37170）

`GetEnableEightShapeAlign()`：dT = `GetTargetMarkPlatformDistance`（19365），dO = `GetObjectMarkPlatformDistance`（22743），α = `GetEightShapeAngle()`（度）。α≠0 时：
- 顺八字（mode 0）：ΔY = (dT − dO) / (2·tan α)；逆八字（mode 1）：ΔY = (dO − dT) / (2·tan α)。
- ΔY≠0：对象点经 4 参 MarkCoordOffsetXY 平移 (0, −ΔY)（沿产品角）。含义：产品比目标窄/宽时，让真实对象沿产品 Y 方向偏 +ΔY 贴到八字斜边。

### 11. XYPD 两次求解（Case1/2/3/7 共有）

平台类型 XYPD（XY + 独立 D）时，先用“上次旋转后的目标”求一次产品偏差：nAlnIndex==0 用本次目标，否则用 `m_dTargetX/Y[j]`（上一轮保存，字段注释写“图像坐标”实为平台坐标）→ 结果只写 `m_ProductOffsetXYPD`，平台偏差丢弃；然后照常对本次目标求 `m_ProductOffset/m_PlatformOffset`。日志里 XYPD 打印的是 XYPD 产品偏差。

### 12. 输出偏差换算（PLC 下发前的口径）

记 s_X, s_Y, s_D 为轴方向（±1）。
- `GetAlignProductOffset`（31917）：(s_X·x, s_Y·y, s_D·d)，XDPY/XDPY1 时 y 再取反。
- `GetAlignProductOffsetXYPD`（31942）：只乘方向。
- `GetAlignPlatformOffset`（31961）：同产品偏差口径作用于 m_PlatformOffset，再加贴合轴偏差（§12.1）。不含反向开关、不含直线驱动。
- `GetAlignPlatformPosOffset`（32096，实际给运动的量）：乘方向 → XDPY/XDPY1 的 y 取反 → `m_bAlignOffsetReverseX/Y/D` 各自取反 → 加贴合轴 → 平台类型 ∈ {XYD, XYPD, XD, YD, XDPY, XDPY1} 且 `m_nPlatformDDriveType==eDriveLine` 时把 D 由角度换成直线行程：
  R = `m_dPlatformRotationLength`，L_end = `GetAlignPlatformMovementResults()->m_dAngle`（目标绝对 D 直线位置），Δθ = 上一步的 D（度）；
  - 移动滑块（eDriveLineShift=1）：θ_end = asin(L_end/R)，ΔL = L_end − R·sin(θ_end − Δθ)；
  - 固定滑块（eDriveLineFixed=0）：θ_end = atan(L_end/R)，ΔL = L_end − R·tan(θ_end − Δθ)；
  - R ≤ DBL_EPSILON → D 输出 0。
  在不开 ReverseD 时等价于 ΔL = R·f(θ_s+Δθ) − R·f(θ_s)，f=sin/tan，θ_s 为当前直线位置对应角（与 26662-26677 的绝对量一致）。
- `GetAlignPlatformPosOffsetPickRevise`（32177）：对 `m_PlatformOffsetRevise` 做同样处理，不加贴合轴。

**12.1 贴合轴** `GetAlignFitPlatformOffset`（31995-32093）：仅 `GetFitPlatform()` 且分离。对象/目标各有小轴(索引0)、大轴(索引1)，Δ = 实际轴位(`m_v*FitRealPlatformAxisPos`) − 示教轴位(`m_v*FitPlatformAxisPos`)。
O_x = Δo0.x ± Δo1.x（对象小/大轴 X 方向相同取 +，否则 −），O_y 同理；T 同理；最终 F_x = O_x ± T_x（对象与目标 X 方向相同 +，否则 −），F_y 同理；返回 (F_x, F_y, 0)，以“小轴”为基准。

### 13. 拾取回转修正 `GetAlignOffsetRevise`（33020-33102）

只用于不分离（分离直接返回 false）；对象/目标产品位姿只做日志。D1 = 原始平台偏差角（度），X1/Y1 = 原始平台偏差：
- XD 平台（无 Y 轴）：X2 = −sin(D1)·Y1，Y2 = cos(D1)·Y1；
- YD 平台（无 X 轴）：X2 = cos(D1)·X1，Y2 = sin(D1)·X1；
- XYD：(0,0)；其它：FALSE。结果 (X2, Y2, 0) 存 `m_PlatformOffsetRevise`，经 §12 PickRevise 口径输出（vsBaseVisionAlign.cpp:39486 `GetAlignPlatformPickRevise`）。开关 `m_bAccordingToPickPlatformEnable`（构造缺省 FALSE，357）。

### 14. 日志

- `AlignToolLogRecord`（32250-32337）：`m_bLogRecordEnable` 为真才写；行首 `[MM_DD_HH_MM_SS_mmm]`；目录 `D:\VisionASMLog`（不存在则建）；文件按类型（参数 eLogDefault 时取成员 `m_eAlignLogType`）：缺省 `AlignToolInf_Platform%d.txt`、`AlignToolInf_CustomRestruct_Platform%d.txt`、`AlignToolInf_CheckDis_Platform%d.txt`、`AlignToolInf_BendInspect_Platform%d.txt`；`a+t` 追加；文件 > 5 000 000 字节**直接删除**（不轮转）。
- `AlignToolLogRecordProduct`（32453-32524）：`AlignToolProductInfo_Platform%d.txt`，一片产品一行，字段以“,”连接：`,对位序号%d,%d位置对位,对象i轴位置 X:..,对象i图像坐标..,补偿前对象i平台坐标..,补偿类型:%d 补偿序号:%d X Y D,补偿后对象..,对象01距离角度 L D,…,目标…,修正后目标…,产品偏差 X Y D,平台偏差 X Y D,`（Case2/3/7 标题为“%d位置分离对位”或“…-产品尺寸虚拟”）。

## 接口与调用关系

本范围调用（主要）：
- 本文件：GetProductPosAngle_1VS1..4VS4（26957 起）、GetCenterPointAndAngle（42043）、GetAlignProductPosAngle（40195）、GetAlginOffset（40302）、GetObjectMarkPlatformPosForAlign（21387）、GetTargetMarkPlatformPosForAlign（18156）、ExecuteObject/TargetPlatformPosRestruct（23611/20841）、IsObject/TargetReConstruct（23633/…）、ConvertObjectPltfmPtToVirtualPltfmPt（24480）、Get*MarkPlatformDistance（19365/22743）、GetDefaultTargetFixOffset（20929）、ExecuteDisCorPoint（16484）、GetAlignPlatformMovementResults（26581，副作用：替换成员 m_pPlatformPos）、GetFitPlatform（959）、GetMidPlatformType（771）、ExecuteAlignPick（41709）。
- vsAlignTool_FVAL.cpp:67 `ExecuteAlign_FVAL`；vsAlignBase.cpp：vfGetTransformRotateShiftPoint / vfGetTransformShiftAlongRotateAnglePoint / AngleDiagonalCalculate / AngleOffsetCalculate / XYOffsetCalculate；库函数 sfHomographyProject / sfHomographyInverseProject / sfInterSectLineLine / scAffineRect。

调用本范围：
- `ExecuteAlign`：VisionASM10/vsBaseVisionAlign.cpp:38580（vcBaseVisionAlign::ExecuteAlign 转调），vsXYDVisionAlign.cpp 多处（29901 ReportObjectSearchResultFCNT、33900/33931 OnlineAlignExFACOAfterSearch、34535、34706、51090…52173）。
- `GetAlignPlatformPosOffset / GetAlignProductOffset(XYPD) / GetAlignPlatformOffset / GetAlignFitPlatformOffset`：vsBaseVisionAlign.cpp:39422-39483（同名转发），vsXYDVisionAlign.cpp:33921/33948/33959/33996/34069/34554…54720、vsXYDVisionAlign_Ex.cpp。
- `GetProductBaseAndWeightPosInfo / IsWeightAlign`：vsBaseVisionAlign.cpp:38590-38609、vsXYDVisionAlign.cpp:34665/35004/35084、vsXYDVisionAlign_Liande.cpp。
- `ExecuteCoordinateCompensation / GetProductPosAngle / AlignToolLogRecordProduct`：vsAlignTool_FVAL.cpp:188/193/1116/1324/1381/568。
- `ConvertImagePosToCurPlatformPosBoard`：本文件 12640（ExecuteCalibrateBoardSingleCamEX）。`CalculateCalibTargetProcessData`：VisionASM10/DlgCalibTargetEx.cpp:4202。`ConvertImagePosToCurPlatformPos` 全工程约 38 处调用。

## 复刻要点

1. 补偿顺序与中心：Mark 角度补偿绕“产品中心”（由 1V1..5V5 规则求得）转，平移方向用**旋转后**重新求得的产品角；平台补偿绕平台原点转、平移不带方向；混合 = Mark 旋转 + 平台平移。三种都先“取反”再“XY 对调”，角度只受 DDirection。
2. 补偿作用在对象上，真实产品结果 = 目标 − 补偿；八字补偿用 −ΔY；目标补偿是目标点直接减 (dx,dy)；目标固定补偿是对目标点 R(fD)·T + f（绕平台原点）。
3. 补偿阈值 1e-6；输出点角度被清 0（线 Mark 角度在补偿后丢失），这一行为若要逐值复刻需保留。
4. 目标轴修正的号：T' = T − s∘(A_obj − A_tar)；`eTargetMoveByPlatform` 用同序号对象轴位，否则用对象最后一个（分离：前半段最后一个）轴位；XDPY 去 Y，XYPD/X/Y（分离时还有 XY）置 0，不分离单相机 XY 平台取反号。手动二维码/手动标定板标定的相机不做轴修正。
5. 分离时求解用 obj[k] ↔ tar[n/2+k]；点胶 Case7 用 obj[k] ↔ tar[k]（同一组相机），且未开固定补偿时加 `GetDefaultTargetFixOffset` 的缺省偏移。
6. XYPD：nAlnIndex>0 时额外与上次目标（m_dTargetX/Y）求产品偏差；产品偏差日志/输出用 XYPD 版本。
7. 输出口径严格按 §12 的顺序：方向 → XDPY 取 Y 反 → ReverseX/Y/D → 贴合轴（未乘方向）→ D 直线驱动换算（仅 6 种平台类型；asin/atan 两种连杆）。产品偏差不含反向开关与贴合轴。
8. 像素→平台：偏差向量 Δi 先经 A 或 H 再加到基准 Mark 平台坐标；当前轴位相对标定轴位的偏移按方向符号**减去**；9 点时 H 作用于偏差向量（而非绝对点）；NoAxisCalib 模式先用本相机 H 把目标图像点映射到对象相机图像，再用对象相机标定换算。
9. 错误码 −1..−10 与日志文件名/格式（如需与现场日志对比）。
10. 5VS5 竖边判定 1.1 倍阈值、竖边角 >45° 减 90° 的折算规则。

## 疑点与缺陷

1. 28920-28930：`eAlignerPos12345_Custom` 分支无 break，落入 default 返回 FALSE，5VS5 自选点模式下 Mark 补偿得不到产品中心。
2. 28216-28217（前一分片，影响本段 28459-28512）：权重=1 分支 `case 4` 置的是 bCH0，CH4 为圆的代码永远不执行。
3. 29447-29881、29943-30377：对角旋转 3/6 点分支的中心计算整段被注释，绕 (0,0) 旋转；30431-30919、30968-31456：对角平移 3/6 点分支 `dDegLx` 未初始化即使用（UB）。
4. 31517-31520 等四处：辅助点条件把 `eAlignerPos12_MainPosP1_AuxiPosL2` 写了两次，疑漏 `AuxiPosL1_MainPosP2`；不满足条件时平台补偿把辅助点清零。
5. 29049/29184/29339：GetProductPosAngle 返回值未检查，失败时中心/角度为缺省值。
6. 33328-33372 等：对象补偿循环内对每个 i 都整体重算 ExecuteCoordinateCompensation 与虚拟 Mark 转换（O(n²)，结果一致但浪费）。Case2/3/7 循环到 n 而非 n/2，后半段补偿结果为缺省 0（未被使用）。
7. 34015：拾取修正日志 X 处打印的是 m_dPosY。34815-34828、36373-36386、37267-37280：6 点日志写 dLen[3]、覆盖 raAngle[0]，却打印 dLen[2]/raAngle[2]（未初始化）。Case3/7 日志数组 pt[4] 对 10 点会越界（Case3 本就只支持 8 点）。
8. 35025：贴合轴日志写到平台 0。`m_ObjectBasePos` 等只在 Case2 清零，其它 Case 可能沿用旧值。
9. IsWeightAlign（33161-33177）只认 4VS4 的 MainPos_Optimize_Weight(8) 与 AuxiPos_Geometry_Weight(11)，漏 9、10。
10. Board 版 31868-31887：分离且 9 点时，目标侧仍用 2×2 矩阵 A 而非 H，疑似遗漏。
11. 32592-32598：轴方向枚举值直接当系数相乘，若为 `eDirectNone(2)` 会放大两倍。CalculateCalibTargetProcessData 不检查输入与输出向量等长，`.at(i)` 可能抛异常；`nRemCamIndex` 未用。
12. D 直线驱动：开启 ReverseD 时 PosOffset 用取反后的 Δθ 反推，与 MovementResults 中“先换算再取反”不等价；|L_end|>R 时 asin 得 NaN。GetAlignPlatformPosOffset 每次调用都会替换成员 m_pPlatformPos，先前返回的指针失效。
13. vsAlignBase.cpp:322（本段依赖）：`angleOffset.SignedNormMod180();` 返回值未赋回（其它处都是 `x = x.SignedNormMod180()`），对角夹角可能未归一化。
14. GetAlignOffsetRevise 的产品位姿计算只用于日志；XD 分支先把 X1 置 0 再参与旋转。
15. ExecuteAlign 的 `bInspect` 未使用；Case5/Case6 是空桩；不分离 + 开尺寸虚拟时直接 FALSE 且不设错误码。
16. 37702 之后 MainPos 余下部分（相机轴影响等）在下一分片。
