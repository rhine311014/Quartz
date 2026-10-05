# alignlib-vsBaseAlignTool-02 对位算法基类：关联标定、二维码/全局二维码标定、标定求精、目标平台坐标（vsBaseAlignTool.cpp 9910–19362）

> 源：`vsAlignTool10/vsBaseAlignTool.cpp`（UTF-8 BOM）。分到的行范围 9910–19362 已逐段全部读完；9910 处于 `ExecuteFCBSCalibrateSingleCamEX`（起于 9757）中间，为理解上下文补读了 9757–9909。
> 记号：`M = m_iMarkNum`（每个产品的位置数）；`nRem = nIdx % M`；`nEx = nIdx / M`（多标定扩展的产品序号）；“对象位置”= 序号 `< M/2`，“目标位置”= 序号 `≥ M/2`（目标/对象相机分离 `m_bTargetObjectCamSeparate` 时）。
> 所有 H 都是 3×3 行主序 `h[0..8]`，`sfHomographyProject(p,h) = ((h0x+h1y+h2)/(h6x+h7y+h8), (h3x+h4y+h5)/(h6x+h7y+h8))`（由 15536–15546 的 `H=H2·H1` 行主序乘法反推）；2×2 “转换矩阵” `A = [[h0,h1],[h3,h4]]`。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseAlignTool::ExecuteFCBSCalibrateSingleCamEX | 9757–10631（本片覆盖 9910 起） | XYPD 分离时前半位置借 +M/2 位置的“关联标定”：不读轴→像素到基准位置像素 H；读轴→像素到平台 H 或 2 点相似变换 |
| vcBaseAlignTool::ExecuteCalibrateDmCode | 10633–10707 | 二维码靶标关联的分派：按中间平台类型选 Target/Object 版 |
| vcBaseAlignTool::ExecuteCalibrateSingleCamDmCodeTarget | 10710–11365 | XYD：目标相机（≥M/2）用二维码多点与对象相机关联 |
| vcBaseAlignTool::ExecuteCalibrateSingleCamDmCodeObject | 11368–12025 | XY+D(XYPD)：对象相机（<M/2）用二维码多点与目标相机关联 |
| vcBaseAlignTool::SetCalibBoardResult | 12028–12042 | 把各位置靶标（棋盘格）搜索结果拍平压入 `m_vCalibBoardResults[pos]` |
| vcBaseAlignTool::SetCalibBoardSize | 12044–12047 | 设靶标格距 `m_vCalibBoardSize` |
| vcBaseAlignTool::ExecuteCalibrateBoardSingleCamEX | 12055–12754 | “2 对 4”固定坐标靶标标定：位置 M/2 建虚拟平台，其余目标位置经靶标归一到它 |
| vcBaseAlignTool::ExecuteCalibrateDmCodeBoard | 12756–12798 | 9 点标定下二维码靶标的分派（对象/目标） |
| vcBaseAlignTool::ExecuteCalibrateDmCodeSingleCamEX | 12802–13006 | 对象相机：图像→二维码坐标 H |
| vcBaseAlignTool::ExecuteCalibrateDmCodeBoardSingleCamEX | 13008–13217 | 目标相机：图像→二维码坐标 H |
| vcBaseAlignTool::SetCalibCamPlatformPos(int,ptr) | 13222–13259 | 记单个相机轴初始位，并重建该位置的标定信息 |
| vcBaseAlignTool::GetCalibCamPlatformPos(int) | 13261–13266 | 取相机轴初始位 |
| vcBaseAlignTool::SetCalibCamAxisPlatformAxisPos(int,ptr) | 13269–13306 | 记“相机轴所在平台”初始位 |
| vcBaseAlignTool::GetCalibCamAxisPlatformAxisPos(int) | 13308–13313 | 取之 |
| vcBaseAlignTool::SetCalibCamPlatformPos(vector) | 13316–13335 | 批量设相机轴初始位 |
| vcBaseAlignTool::GetCalibCamPlatformPos() | 13337–13340 | 批量取 |
| vcBaseAlignTool::SetCalibObjectFitPlatformPos | 13343–13363 | 对象贴合位“小轴+大轴”初始位（Summer0310），深拷贝为 XY 轴位 |
| vcBaseAlignTool::GetCalibObjectFitPlatformPos | 13365–13368 | 取之 |
| vcBaseAlignTool::SetCalibTargetFitPlatformPos | 13371–13391 | 目标贴合位初始位 |
| vcBaseAlignTool::GetCalibTargetFitPlatformPos | 13393–13396 | 取之 |
| vcBaseAlignTool::SetCalibObjectFitRealPlatformPos | 13399–13419 | 对象贴合位实时位 |
| vcBaseAlignTool::GetCalibObjectFitRealPlatformPos | 13421–13424 | 取之 |
| vcBaseAlignTool::SetCalibTargetFitRealPlatformPos | 13427–13447 | 目标贴合位实时位 |
| vcBaseAlignTool::GetCalibTargetFitRealPlatformPos | 13449–13452 | 取之 |
| （注释掉）GetCalibCameraMovePos / SetCalibCameraMoveSearchResult | 13455–13547 | 相机平移标定走位与结果收集（死代码） |
| vcBaseAlignTool::ExecuteCalibrateWholeDmCodeBoardImgToBoard | 13553–13697 | 全局二维码标定第 1 步：每相机图像→靶标 H1 |
| （注释掉）旧版 ExecuteCalibrateWholeDmCodeBoardImgToBoard(int,vec,vec) | 13700–13857 | 单相机版（带畸变校正），死代码 |
| vcBaseAlignTool::ExecuteCalibrateWholeDmCodeBoardBoardToPlat | 13860–13939 | 第 2 步分派：按平台类型/拾取类型选 XYD/XD/YD/XYPD 版 |
| vcBaseAlignTool::ExecuteCalibWholeDmCodeBoard | 13942–14470 | 第 3 步：虚拟 9 点 + 旋转走位拟合旋转中心，写基准 Mark 平台坐标 |
| （注释掉）旧版 ExecuteCalibWholeDmCodeBoard | 14473–15356 | 用单 Mark 图像点经 H1/H2 拟合旋转中心，死代码 |
| vcBaseAlignTool::ExecuteCalibrateSingleCamWholeDmCodeBoardBoardToPlat | 15359–15588 | XYD 族：9 个平移走位拟合靶标→平台 H2，合成 H=H2·H1 |
| vcBaseAlignTool::ExecuteCalibrateSingleCamXDWholeDmCodeBoardBoardToPlat | 15590–15813 | XD：只用 X 一个平移 |
| vcBaseAlignTool::ExecuteCalibrateSingleCamYDWholeDmCodeBoardBoardToPlat | 15815–16035 | YD：只用 Y 一个平移 |
| vcBaseAlignTool::ExecuteCalibrateSingleCamXYPDWholeDmCodeBoardBoardToPlat | 16037–16274 | XYPD：同 XYD，另存旋转位图像点 |
| （注释掉）ExecuteCalibrateBenchMarkRgisterPlace / ExecuteCalibrateBenchMarkRgister | 16276–16353 | 基准注册标定，死代码 |
| vcBaseAlignTool::ExecuteCalibrateFCBR | 16356–16433 | 两 Mark 平台坐标+靶标坐标求靶标→平台 H（无外部调用） |
| vcBaseAlignTool::ConvertImagePosToBoardPos | 16436–16482 | 图像点→靶标坐标（仿射，不考虑轴） |
| vcBaseAlignTool::ExecuteDisCorPoint(int,CCoordPos,CCoordPos&) | 16484–16521 | 单点（含辅助点）畸变校正 |
| vcBaseAlignTool::ExecuteDisCorPoint(int,vector,vector&) | 16523–16544 | 点列畸变校正 |
| （注释掉）IsExecuteCalibrateRefine | 16552–16556 | 死代码 |
| vcBaseAlignTool::IsRefineFinished | 16561–16586 | 旧求精流程是否结束（无外部调用） |
| vcBaseAlignTool::GetCalibRefineMovePos | 16590–16635 | 旧求精：单角度补偿走位（无外部调用） |
| vcBaseAlignTool::SetRefineImgCoordPos | 16639–16642 | 旧求精：压入图像点 |
| vcBaseAlignTool::ExecuteCalibrateRefine | 16647–16721 | 旧求精：迭代更新基准 Mark 平台坐标（无外部调用） |
| vcBaseAlignTool::GetCalibPlatformRefineMovePos | 16725–16943 | XYD 求精：±D 旋转 + XY 补偿 + 回基准 3 个轴位 |
| vcBaseAlignTool::SetCalibPlatformRefineMoveSearchResult | 16946–16960 | 收集求精 3 位图像结果 |
| vcBaseAlignTool::ExecuteCalibratePlatformRefine | 16963–17047 | XYD 求精计算：新基准 Mark 平台坐标 |
| vcBaseAlignTool::GetCalibRefineMarkPlatformPos | 17050–17061 | 求精 3 位图像→平台坐标 |
| vcBaseAlignTool::ConvertCalibRefineImagePosToCurPlatformPos | 17064–17133 | 不含轴补偿的像素→平台换算（求精专用） |
| （注释掉）ExecuteCamCalibrate(int)/(void)/ExecuteCamCalibrateSingleCam | 17139–17425 | 相机平台（相机自带 XY 轴）标定，死代码 |
| vcBaseAlignTool::ConvertSrcPosToDstPos(int,sc2Vector,sc2Vector&) | 17427–17446 | 用产品标定 H 投影一点 |
| vcBaseAlignTool::ConvertSrcPosToDstPos(vec&,vec&,src,dst&,BOOL,int) | 17451–17571 | 临时由点对拟合 H 再投影一点（可选畸变校正） |
| （注释掉）旧 4 参 ConvertSrcPosToDstPos | 17575–17605 | 死代码 |
| vcBaseAlignTool::ConvertSrcPosToDstPos(const vec&,const vec&,vec&,vec&) | 17607–17627 | 拟合 H 后批量投影 |
| vcBaseAlignTool::GetCalibratedInfo | 17630–17666 | 补齐空槽后返回工作标定信息数组 |
| vcBaseAlignTool::GetSingleCalibratedInfo | 17668–17674 | 取单个 |
| vcBaseAlignTool::SetSameCalibrateInfo | 17677–17701 | 把一个位置的标定信息复制到多个位置 |
| vcBaseAlignTool::InitCalibratedInfos | 17706–17729 | 深拷贝初始化工作标定信息 |
| vcBaseAlignTool::SetProductCalibratedInfo | 17731–17754 | 深拷贝写产品标定信息 `m_vAlignerCalibInfos` |
| vcBaseAlignTool::SetProductCalibratedInfoSingleCam | 17756–17781 | 单个写入 |
| vcBaseAlignTool::SetTargetPlatformPos(vector) | 17791–17813 | 目标拍照时平台轴位整组替换（只收 XYD 型） |
| vcBaseAlignTool::GetTargetPlatformPos() | 17815–17818 | 取整组 |
| vcBaseAlignTool::SetTargetPlatformPos(ptr,int) | 17820–17846 | 单个设（不够长先 resize；非 XYD 留 NULL） |
| vcBaseAlignTool::GetTargetPlatformPos(int) | 17848–17859 | 单个取，越界/空返回 NULL |
| vcBaseAlignTool::SetTargetCameraPos(ptr,int) | 17861–17882 | 目标拍照时相机轴位（单个，XY 型拷贝） |
| vcBaseAlignTool::SetTargetCameraPos(vector) | 17884–17902 | 整组替换（跳过 NULL，会压缩下标） |
| vcBaseAlignTool::SetTargetCameraPos(vector,int) | 17904–17945 | 尺寸不同整组替换，相同只换 nCamPos |
| vcBaseAlignTool::GetTargetCameraPos | 17947–17950 | 取整组 |
| vcBaseAlignTool::SetTargetCamAxisPlatformAxisPos(vector) | 17952–17971 | 相机轴所在平台轴位整组替换 |
| vcBaseAlignTool::SetTargetCamAxisPlatformAxisPos(ptr,int) | 17973–17994 | 单个设 |
| vcBaseAlignTool::GetTargetCamAxisPlatformAxisPos | 17996–17999 | 取整组 |
| vcBaseAlignTool::SetTargetCamAxisPos_MultiEx(ptr,int) | 18001–18028 | 多标定扩展：按 `GetAlignExProductIndex()` 存相机轴位 |
| vcBaseAlignTool::SetTargetCamAxisPos_MultiEx(vv) | 18030–18068 | 整表替换，NULL 补默认 XY 轴位 |
| vcBaseAlignTool::SetTargetCamAxisPlatformAxisPos_MultiEx(ptr,int) | 18070–18092 | 同上（相机轴所在平台），单个 |
| vcBaseAlignTool::SetTargetCamAxisPlatformAxisPos_MultiEx(vv) | 18094–18133 | 同上，整表 |
| vcBaseAlignTool::SetTargetMarkSearchResults | 18135–18138 | 存目标图像搜索结果 |
| vcBaseAlignTool::GetTargetMarkSearchResults | 18140–18143 | 取之 |
| vcBaseAlignTool::SetTargetMarkPlatformPos | 18145–18153 | 外部直接写目标平台坐标（尺寸须一致） |
| vcBaseAlignTool::GetTargetMarkPlatformPosForAlign | 18156–18273 | 对位用：目标图像→平台坐标 |
| vcBaseAlignTool::GetTargetMarkPlatformPos | 18278–18356 | 同上（无死代码块） |
| vcBaseAlignTool::GetTargetMarkPlatformPosForCheck | 18359–18650 | 检查用：换算后归一到标定轴位、目标重构、位置虚拟 |
| （注释掉）旧 GetTargetMarkPlatformPosForCheck | 18652–19361 | 内联的目标重构（辅助点连线求交）旧实现，死代码 |

引用到、定义在范围外的宏/枚举：`CALIBMOVEPOSNUM=12`（vsAlignToolParam.h:94）、`CALIBBOARDMARKPOSNUM=2`（同 :95）、`CALIBMOVEPOS_XYNUM=10`、`CALIBMOVEPOS_DNUM=4`（vsBaseAlignTool.h:24–25）、`HomographyDOF{eAuto=0,eScaleRotate,eScaleXYRotateXY,eProject,eScaleRotateMirror}`（Include/svHomography.h:9–16）。

## 工作原理

### 0 公共约定

- **两套标定信息**：`m_vAlignerCalibInfos`（产品已存的标定结果，持久化来源）与 `m_vCalibratedInfos`（本次标定的工作副本）。几乎每个标定函数开头都执行同一“重置惯用法”：对需要保留的槽，删掉旧工作副本后 `new CCalibratedInfo(*m_vAlignerCalibInfos[k])` 复制产品值；产品值为空则 `new CCalibratedInfo(平台类型, 相机平台类型)`。多标定扩展 `m_bEnableMultiCalibExtension` 时，对 `j≠nEx` 的全部 `k+M·j` 槽做此复制（例 9801–9830）。
- **CCalibratedInfo 字段（本片用到）**：`SetPlatformTransferMatrix(A)`、`SetPlatformTransferH(h)`（像素→平台的主 H）、`H1`（图像→靶标）、`H2`（靶标→平台）、`MarkImgCoordPos`（基准 Mark 图像坐标）、`MarkPlatformCoordPos`（基准 Mark 平台坐标，相对旋转中心）、`PlatformAxisPos`（基准时平台轴位）、`CamPlatformAxisPos`、`MarkPlatformCoordPosRefineOffset[/H1/H2]`（误差或求精偏移）、`m_cpObjectMarkImgCoordPos[]/m_cpTargetMarkImgCoordPos[]`（走位图像点存档）、`m_dImageToPlatformAnlge`、`m_result`（畸变标定结果）、`SetValid`。
- **“关联偏差” GuanlianOffset**（10052–10076 等）：`m_dPosX = m_dPosY = dis`（最大映射误差），`m_vdAuxiliaryPosX/Y[0..3]` = 前 4 个点的误差向量，写进 `SetMarkPlatformCoordPosRefineOffset`。`sfGetHomographyMaxError` 在目标空间度量误差，`…InverseProject` 在源空间度量误差（由函数名推断，定义在 svHomography.h:45–46）。
- **畸变校正开关**：每位置 `m_vpCalibrateParam[nRem]->m_nEnableDisCor`；开启时先记录 15 个非线性参数和 RMS（`GetNonlinearProjectResult(p)`，日志 `P0..P14` + `P15=RMS`），再 `ExecuteDisCorPoint`。
- **离群剔除开关**（二维码类）：`m_AlignermentParam.m_bEnableCalibTargetDMCodeOutLine`，剔除个数 `nOut = (int)(N × m_dCalibTargetDMCodeOutLinePercent)`（截断取整），调用 `sfGetHomographyOutLine(src,dst,h,nOut,used,eProject)`，再只用 `used=true` 的点算最大误差（10947–10978）。
- **图像→平台夹角**（10610–10621，12335–12346，12736–12747）：`θ = ½[atan(a21/a11) + atan(−a12/a22)]`（度）。H 型标定（多点单应）直接置 `m_dImageToPlatformAnlge=0`。

### 1 两点相似变换求解（多处共用：10557–10603、12661–12728）

已知一对图像位移 `Δp=(dx,dy)` 与平台位移 `ΔP=(dX,dY)`，构造 4×4 方程（第二组用 `dX2=dX1, dY2=dY1`）：

```
[ dx  dy   0   0 ] [a11]   [dX]
[ dy -dx   0   0 ] [a12] = [dY]
[ 0   0  -dy  dx ] [a21]   [dX]
[ 0   0   dx  dy ] [a22]   [dY]
```

`MatrixInvert(A,4)==0`（奇异）→ 返回 FALSE。解析解：`n=dx²+dy²`，`a=(dx·dX+dy·dY)/n`，`b=(dy·dX−dx·dY)/n`，`A=[[a,b],[−b,a]]`（无镜像的旋转+等比缩放）。存 `A` 与 `H=[[a11,a12,0],[a21,a22,0],[0,0,1]]`，夹角按 §0 公式。

### 2 关联标定 ExecuteFCBSCalibrateSingleCamEX（9757–10631）

用途：XYPD 平台（`ExecuteCalibrateFCBS`，5621–5676，`nMarkType==2`，目标/对象分离）中，序号 `< M/2` 的位置看不到可标定的平台运动，借对应的 `+M/2` 位置（已按常规标定）建立标定。即 `nCamIndex` = 前半位置（检查 `nRem > M/2` 才拒绝，`=M/2` 漏网），`nBaseCamIndex = nCamIndex + M/2`（要求 `M/2 ≤ nRemBase ≤ M`）。源码里把 `nCamIndex` 的点叫 “Target”、基准位置的点叫 “Object”，与全局“对象/目标”叫法相反，阅读时注意。图像数据取自 `m_vCalibPlatformMoveResults[nRem].at(M·i + 位置)`，`i=0,1` 为两次移动；被重置的“其它槽”是 `[M/2+M·nEx, M+M·nEx)`。

**A. 不读轴 `m_bTarObjCamSepNoAxisCalib`**（9764–10109）：
- 4 点模式 `eSinglePatternGuanlian4Point`：移动 0 取辅助点 0、1，移动 1 取辅助点 2、3，共 4 点，再加 4 点质心作第 5 点（9881–9924）；否则只取 2 次移动的主点。
- 两侧可选畸变校正后 `H = sfGetHomography(目标图像点, 对象图像点)`（9 参 eAuto），存 `PlatformTransferH`。4 点模式再求最大误差写 GuanlianOffset，并存两次移动的对象/目标图像点。
- 结果含义：**本位置像素 → 基准位置像素** 的映射；不写平台坐标。

**B. 读轴**（10110–10628），需要 `m_PlatformAxisPos`（平台进到本位置相机能看见 Mark 的“镜像位置”轴位）：
- 基准位置图像点 → 平台坐标：`ConvertImagePosToCurPlatformPos(out, nBaseCamIndex, img, m_pTargetPlatformAxisPos[nRemBase])`（定义在 24635，见其它分片）。
- 轴位差补偿（10333–10345，注释举例 96.192/95.192/97.192）：`ΔX = X_tgtAxis[nRem] − X_m_PlatformAxisPos`，若 `m_nPlatformXCoordType==eDirectNegative` 取反，平台点 `X += ΔX`；Y 同理。
- 4 点模式：基准 = 4 个图像点质心 / 4 个平台点质心；各点减去基准得偏移（含质心自身的零向量共 5 对），`H = homography(图像偏移→平台偏移)`，`MaxErrorInverseProject` 写 GuanlianOffset；`A=[[h0,h1],[h3,h4]]`，夹角置 0；`PlatformAxisPos = m_PlatformAxisPos`（10380–10451）。要求对象位置标定 `IsValid()`。
- 2 点模式：`MarkImg = 图像点0`，`MarkPlat = 平台点0`，按 §1 求相似变换（10551–10625）。

### 3 二维码靶标关联（10633–12025）

分派 `ExecuteCalibrateDmCode(nCalibPos, tar, obj)`（10633）：不分离 → FALSE；中间平台 XY → 只处理目标位置，`Target(nCalibPos, nCalibPos−M/2)`；XYPD → 只处理对象位置，`Object(nCalibPos, nCalibPos+M/2)`；其它 → 对象位置走 Object、目标位置走 Target（9 点/非 9 点两支代码完全相同）。

`…Target`（10710）：`nRem ≥ M/2`，`0 ≤ nRemBase < M/2`，两侧点数都 ≥4（只查下限，不查相等）。
- 不读轴：两侧畸变校正（**直接改写调用者传入的 `tarImgPos/objImgPos` 引用**），`H: 目标像素 → 对象像素`，可选离群剔除，GuanlianOffset 写前 4 点误差；日志“关联映射矩阵”“关联矩阵映射误差:%.3f”。
- 读轴：对象点 → 平台（不加轴位差），目标点只做畸变校正；**基准取第 `N/2` 个点**（不是质心，11244–11255）；各点减基准后拟合 `H: 图像偏移 → 平台偏移`，误差用 `InverseProject`；`A=[[h0,h1],[h3,h4]]`，夹角 0。

`…Object`（11368）：XYPD 用，镜像版：`nRem < M/2`，`M/2 ≤ nRemBase ≤ M`；读轴分支对平台点**加**与 §2B 相同的轴位差补偿（11864–11876）；其余同 Target。

### 4 “2 对 4”固定坐标靶标 ExecuteCalibrateBoardSingleCamEX（12055–12754）

方案（注释 12049–12053）：位置 0、1 为对象，2–5 为目标；目标位置 2 与“虚拟平台”关联——虚拟平台与位置 2 图像坐标同向、零偏移，只有像素当量不同；位置 3、4、5 通过靶标与位置 2 关联。要求 `m_eCalibTargetMarkPatternMode == eFixCoordinateBoardCalib`。参数 `nBaseCamIndex` 视为余数，内部 `+M·nEx`。靶标物理坐标 = `m_vCalibBoardResults[...]` × `m_vCalibBoardSize`（X、Y 分别乘）。

- `nRem == M/2`（位置 2）：两次移动的图像点（可畸变校正）与靶标点；`r = |Δboard| / |Δimg|`（任一 `< DBL_EPSILON` → FALSE），`A = diag(r,r)`，`H = diag(r,r,1)`，`MarkImg = 图像点0`，`PlatformAxisPos = 全零 XYD 轴位`，`MarkPlat = (0,0)`；**同时写回 `m_vAlignerCalibInfos[nCamIndex]`**（12350–12359）。
- 其它目标位置：`h1 = homography(位置2靶标点 → 位置2图像点)`（只 2 点），把本位置的 2 个靶标点经 h1 投到位置 2 图像，再 `ConvertImagePosToCurPlatformPosBoard(…, nBaseCamIndex, …, 位置2的PlatformAxisPos, TRUE)`（31698）得虚拟平台坐标，用本位置图像位移按 §1 求相似变换；`MarkImg=图像点0`，`MarkPlat=虚拟平台点0`，`PlatformAxisPos=位置2的`。`h2`（图像→靶标）算了没用。

### 5 二维码靶标 9 点（12756–13217）

`ExecuteCalibrateDmCodeBoard`：仅 `m_PlatformCalibType == ePlatformCalib9Point`；`nMarkNum = 分离 ? M/2 : M`；`nCalibPos < nMarkNum` → `DmCodeSingleCamEX`，否则 `DmCodeBoardSingleCamEX`（`nMarkType`、`scImageCenter` 未用）。两者都：可选畸变校正（改写调用者 `vImagePos`）→ `H: 图像 → 二维码坐标`（可选离群剔除）→ 最大误差写 GuanlianOffset → `MarkImg = MarkPlat = (0,0)` → Valid。差别：对象版在离群分支**不写** `A`（12930–12956），目标版两支都写 `A=[[h0,h1],[h3,h4]]`。此时“平台坐标”= 二维码坐标，后续平台/旋转中心关系由其它步骤补。

### 6 全局二维码标定（三步）

**数据**：`m_vvWholeDmCodeCalibMoveImageResults[k][i]` / `…BoardResults[k][i]` = 相机 k、走位 i 时视野内全部二维码角点的图像坐标与靶标坐标（容量 `CALIBMOVEPOS_XYNUM+DNUM = 14`，填充见 4760）。`m_vCalibPlatformMoveResults[k][i]` = 走位 i 时跟踪点的图像坐标。

**第 1 步 ImgToBoard**（13553）：重置所有槽；对 `k < nMarkNum`：`H1_k = homography(img[k][0] → board[k][0])`（走位 0，不做畸变校正），最大误差 `dis` → `RefineOffsetH1=(dis,dis)`；写入工作与产品两套（产品为空先 new）。

**第 2 步 BoardToPlat**（分派 13860）：拾取平台 `m_bPlatformPick` 且拾取相机类型为 `ePickCamPlatformSepFix/ShareXYD` 时只支持 XYD/X1X2Y/XY1Y2/X1X2Y1Y2；非拾取：XYD 族 → 15359，XD → 15590，YD → 15815，XYPD → 16037；其余 FALSE。
- 平台走位量 `(dx,dy) = m_vpCalibrateParam[k]->m_dPlatformCalibMovement`，9 位顺序（15447–15455）：`0:(0,0) 1:(+dx,+dy) 2:(+dx,0) 3:(+dx,−dy) 4:(0,−dy) 5:(−dx,−dy) 6:(−dx,0) 7:(−dx,+dy) 8:(0,+dy)`。XD 只用 `0,(+dx,0)`；YD 只用 `0,(0,+dy)`。
- 每相机：`B_i = H1_k(m_vCalibPlatformMoveResults[k][i])`，取 `B_i − B_0`；所有相机的数据拼在一起，**共用一个** `H2 = sfGetHomography(ΔB → 平台走位, eScaleRotate)`（只含旋转缩放）；`MaxErrorInverseProject` → `RefineOffsetH2=(dis,dis)`。
- 每相机合成 `H = H2 · H1`（行主序 3×3 乘），写 `PlatformTransferH=H`、`MarkImg=(0,0)`、`PlatformAxisPos=m_PlatformAxisPos`、`H2`、`RefineOffsetH2`（两套）；存档 `m_cpObjectMarkImgCoordPos[m]`：XYD 存 0..11 走位，XD/YD 存 0..5，XYPD 存 0..8 走位 + `[9..11] ← 走位 11..13`。

**第 3 步 旋转中心 ExecuteCalibWholeDmCodeBoard**（13942）：
1. 每相机 `H0_k = homography(img[k][0] → board[k][0])`。
2. 取 9 个虚拟像素点（W,H = `m_ImageSizes.GetMarkImagePos(k)`）：中心 `(W/2,H/2)`，步长 `(W/4,H/4)`，顺序 `C,(+,+),(+,0),(+,−),(0,−),(−,−),(−,0),(−,+),(0,+)`。
3. 每个虚拟点 → 走位 0 的靶标坐标 `b_j`：`ConvertSrcPosToDstPos(img0, board0, p_j, b_j, TRUE, idx)`（§9，局部拟合 H）。
4. 对旋转走位 `i`：XYD 族 `9,10,11`；XD/YD `3,4,5`；XYPD `11,12,13`。`q = ConvertSrcPosToDstPos(board_i, img_i, b_j, ·, FALSE, idx)`（靶标点在走位 i 时出现在哪个像素），`f = H0_k(q)` 为拟合点；每个虚拟点 3 个点一组，`vFitSize` 压 3。
5. `sfGetRotationCenter(全部拟合点, 每组个数, center, dMaxRms)`（多组同心圆联合求心，每组 ≥3）。
6. `center_plat = H2(center)`（取 `m_vAlignerCalibInfos[M·nEx]` 的 H2）；所有 `i < nMarkNum` 写 `MarkPlatformCoordPos = (−center_plat.x, −center_plat.y, 0)`，Valid（两套）。日志“基准中心平台坐标：(%.4f,%.4f)”。
- 含义：`H` 把像素映射到“以靶标原点为原点”的平台坐标，加 `MarkPlat=−center` 后即为相对旋转中心的平台坐标（`MarkImg=(0,0)`）。

### 7 FCBR 与靶标坐标（16356–16482）

`ExecuteCalibrateFCBR(P1,P2,img1,img2)`：仅 `M==2` 且不分离、两产品标定非空；`board_i = ConvertImagePosToBoardPos(i, img_i)`；`H = homography(board → 平台)`（2 点）；两相机 `PlatformTransferH = H`、`MarkImg = img_i`、`MarkPlat = board_i`。`ConvertImagePosToBoardPos`：`board = MarkPlat + A·(img − MarkImg)`，用**产品**标定 `m_vAlignerCalibInfos`。全工程无外部调用。

### 8 畸变校正 ExecuteDisCorPoint（16484–16544）

`scImageWarp(m_vAlignerCalibInfos[nIndex]->m_result, (W,H)=m_ImageSizes.m_vPos[nRem], false).ExecuteProjectAndLensWarpPoints(in, out, false)`；CCoordPos 版把主点与全部辅助点一起校正。每次调用都 new/delete 一个 warp 对象。

### 9 临时映射 ConvertSrcPosToDstPos（17427–17627）

- `(nCalibPos, src, dst)`：产品标定必须有效，`dst = H_product(src)`。
- `(srcv&, dstv&, src, dst&, bImageDisCor, nIndex)`：若该位置开畸变校正：`bImageDisCor=TRUE` 校正 `srcv` 全部点和 `src`（源是图像）；否则校正 `dstv`（目的是图像）。再 `H = homography(srcv → dstv)`，`dst = H(src)`。**`srcv/dstv` 是引用，校正结果写回调用者容器**。
- `(srcv, dstv, vSrc, vDst&)`：拟合后批量投影。

### 10 标定求精

**旧单相机流程**（16561–16721，无外部调用）：`GetCalibRefineMovePos` 以 `B=(X0,Y0)=MarkPlatformCoordPos`、`θ=标定移动角` 计算补偿 `ΔXY = (I−R(θ))·B`，即 `[[1−cosθ, sinθ],[−sinθ, 1−cosθ]]·B`；按 X/Y/D 坐标类型取反；D 直线驱动 `ΔD = tan(θ°)·L`；**直接累加到 `m_PlatformAxisPos`**。`ExecuteCalibrateRefine`：`n` = 已收图像数；`n=1` 成功；`n=2` 用 `d1=img0−MarkImg, d2=img1−img0`，`n≥3` 用最近两段；`D=A·d`；若 `dX1·dX2<0` 或 `dY1·dY2<0` 判失败；否则 `MarkPlat += D2`，`m_PlatformAxisPos = m_PlatformRefineAxisPos`，`dX2<1.0 && dY2<1.0` 置满足。`IsRefineFinished`：`n<2` 否，`n≥5` 是，其余看满足标志。

**XYD ±D 求精（在用，被 vsXYDVisionAlign.cpp:9631/9912/9915 调用）**：
- `GetCalibPlatformRefineMovePos(nPos)`（16725）：`B = MarkPlatformCoordPos`，`θ = GetPlatformCalibRefineMoveD()`（度）。`vfGetCalibRefineBenchMarkMoveOffset(B, θ, dX, dY, dD)`（vsAlignBase.h:41，“默认左手坐标系，未考虑轴方向”）。轴向换算：X/Y/D 坐标类型为 `eDirectNegative` 时取反 → D 直线驱动（`L = m_dPlatformRotationLength > DBL_EPSILON`）：
  - `eDriveLineShift`：`α0 = asin(D0/L)`（度），`ΔD = L·(sin(α0+dD) − sin α0)`；
  - 否则：`α0 = atan(D0/L)`，`ΔD = L·(tan(α0+dD) − tan α0)`；
  - 再按 `GetCalibrateChangeXYDDirection`（893）三个标志取反。
- 产出 3 个轴位：`[0] = 基准 + (+θ 的补偿)`，`[1] = 基准 + (−θ 的补偿)`，`[2] = 基准（m_PlatformAxisPos 拷贝）`。`m_bCalibSendRelativePos` 时改为相对量：`[2]−=[1]`、`[1]−=[0]`（自后向前，用原值）、`[0]−=基准`，即 基准→+θ→−θ→基准 的增量序列。
- `ExecuteCalibratePlatformRefine(nPos)`（16963）：取 3 张图结果，`P± = ConvertCalibRefineImagePosToCurPlatformPos(img±)`，`vfCalibRefineBenchMarkPlatformPos(P+, P−, θ, B_old, B_new)`（vsAlignBase.h:46）；`RefineOffset = B_new − B_old`，`MarkPlatformCoordPos = B_new`，Valid。原理（推导，非源码）：若补偿基于错误的 B，旋转后 Mark 实际落在 `B + (R(±θ)−I)(p−B)`，由 `P+−P−` 可解出真实 `p`。
- `ConvertCalibRefineImagePosToCurPlatformPos`（17064）：`P = B + A·(img − MarkImg)`；9 点标定改为 `P = B + H(img − MarkImg)`（H 作用于**偏移向量**）；`angle = img.angle + 产品标定的 m_dImageToPlatformAnlge`。不做轴位补偿。

### 11 目标 Mark 平台坐标（18156–18650）

- **固定虚拟坐标**（`m_bTargetUseFixedVirtualCoordinates && 分离 && NoAxisCalib`）：把 `m_pTargetPlatformAxisPos[k]` 改写为产品标定 `(k mod M/2) + M·m_nAlignnExProductIndex` 的 `PlatformAxisPos`：XYD 改 X、Y、D；YD 改 Y、D；XD 改 X、D（18197–18231）。效果：换算时轴位差为 0。
- 换算：相机平台类型不是 `eCamPlatformSepX/SepXY` → `ConvertImagePosToCurPlatformPos(out, i+M·ex, img_i, 目标平台轴位_i)`；否则带相机轴位与相机轴所在平台轴位（多扩展时先从 `_MultiEx[ex][i]` 拷入）。`m_vbOK[i]` 一律 TRUE（不看返回值）。ForAlign 里另有 `if(0)` 的“高低平面”H3 预映射死块。
- **ForCheck 归一化**（18406–18445）：分离且 `m_eAlignerTargetMoveType == eTargetMoveByPlatform` 时 `ΔX = X_calib(i mod M/2) − X_tgt(i)`（X 负向取反），Y 同；XYPD 强制 0；主点与辅助点都 `−= Δ`。然后 `IsTargetReConstruct()` → `ExecuteTargetPlatformPosRestruct`（20841）。
- **目标位置虚拟**（8 位、分离、启用目标位置虚拟与 `m_bEnableTargetAndObjectPositionVirtualMode`，“易天覆膜机”）：`L2/W2 = ProductSizeInfo.m_dTargetL2/W2`，任一 ≤0 记错误并提前返回。用 `scAffineRect::SetCornerPoLengthsRotAndSkew(Po, xLen, yLen, xRot, skew)`，`Popp` 为对角点：
  - 模式 0（拍 5、6，虚拟 7、8）：`Po=5`，`xLen=|6−5|`，`yLen=W2`，`xRot=∠(6−5)` SignedNormMod180，skew 0；`7=Py, 8=Popp`。
  - 模式 1（拍 7、8，虚拟 5、6）：`Po=7`，`xLen=|8−7|`，`yLen=W2`，skew π；`5=Py, 6=Popp`。
  - 模式 2（拍 5、7，虚拟 6、8）：`Po=5`，`xLen=|7−5|`，`yLen=L2`，`xRot=∠(7−5)` NormMod180，skew π；`6=Py, 8=Popp`。
  - 模式 3（拍 6、8，虚拟 5、7）：`Po=6`，`xLen=|8−6|`，`yLen=L2`，NormMod180，skew 0；`5=Py, 7=Popp`。
  只改 X、Y，不改角度。函数入口置 `m_eAlignLogType=eLogForCheck`，出口复位 `eLogDefault`。

### 12 死代码里可借鉴的旧算法

- 旧 ForCheck（18652–19361）内联的目标重构：4v4 `eAlignerPos1234_AuxiPos_{Optimize,Geometry}[_Weight]` 用 4 个位置各自的辅助点 0/1 连成 4 条边线，两两求交得 4 个角点覆盖主点；2v2 `eAlignerPos12_AuxiPos_Center/VerticalCenter` 先按公共边连线角 `|angle|<45°` 判水平/垂直，再用“辅助点–主点连线”或“辅助点向公共边作垂线”与公共边求交。现由 `ExecuteTargetPlatformPosRestruct` 实现。
- 旧相机平台标定（17163–17425）：相机自带轴按 −x,+x,−y,+y 走，`A_cam = ΔP / (−2·m_dCameraCalibMovement)`；`eDirectNone` 方向置单位。

## 接口与调用关系

调用（本范围 → 外部）：`sfGetHomography / sfGetHomographyOutLine / sfHomographyProject / sfGetHomographyMaxError[InverseProject] / sfGetRotationCenter`（Include/svHomography.h）；`MatrixInvert`；`arctan`、`scDegree/scRadian`；`scImageWarp::ExecuteProjectAndLensWarpPoints`；`scAffineRect`（Include/svAffineRect.h:59）；`vfGetCalibRefineBenchMarkMoveOffset / vfCalibRefineBenchMarkPlatformPos`（vsAlignBase.h:41/46）；本文件 `ConvertImagePosToCurPlatformPos`（24635/37450/37547）、`ConvertImagePosToCurPlatformPosBoard`（31698）、`GetCalibrateChangeXYDDirection`（893）、`ExecuteTargetPlatformPosRestruct`（20841）、`GetAlignExProductIndex`（24914）、`AlignToolLogRecord`。

被调用（grep）：
- `ExecuteFCBSCalibrateSingleCamEX` ← vsBaseAlignTool.cpp:5670/5674（`ExecuteCalibrateFCBS`，XYPD、`nMarkType==2`、前半位置）；`ExecuteCalibrateBoardSingleCamEX` ← 同文件 5719–5733、8663，VisionASM10/vsBaseVisionAlign.cpp:37722。
- `ExecuteCalibrateDmCode` ← DlgCalibTargetEx.cpp:2878/2893/3086，vsBaseVisionAlign.cpp:36971–37349；`ExecuteCalibrateDmCodeBoard` ← DlgCalibObjectUseCode.cpp:748，DlgCalibTargetUseCode.cpp:768，vsBaseVisionAlign.cpp:37170/37177。
- 全局二维码：`ImgToBoard` ← vsBaseVisionAlign.cpp:52471；`BoardToPlat` ← 37431/37472/52493；`ExecuteCalibWholeDmCodeBoard` ← 52504/52518，vsXYDVisionAlign.cpp:8952/9534/11098/11213。
- 求精：`GetCalibPlatformRefineMovePos` ← vsXYDVisionAlign.cpp:9631；`SetCalibPlatformRefineMoveSearchResult` ← 9912；`ExecuteCalibratePlatformRefine` ← 9915。
- `SetCalibBoardResult/Size` ← vsBaseVisionAlign.cpp:37713/37712；`SetSameCalibrateInfo` ← vsBaseVisionAlign.cpp:37550/37820/37827，vsXYDVisionAlign.cpp 多处；`SetProductCalibratedInfo` ← vsBaseVisionAlign.cpp:37849/39565，vsXYDVisionAlign.cpp:30662/30675；`InitCalibratedInfos` ← vsXYDVisionAlign.cpp:30661。
- `GetTargetMarkPlatformPosForAlign` ← 本文件 25048/33542/34438/35698/36894，vsAlignTool_FVAL.cpp:300，vsXYDVisionAlign.cpp:33368；`…ForCheck` ← vsXYDVisionAlignCheck.cpp 十余处、DlgVisionRunAlignInfo.cpp:854/2870/2937、vsXYDVisionAlign.cpp:33367/47876。
- 无外部调用：`ExecuteCalibrateFCBR`、`ConvertImagePosToBoardPos`（仅 FCBR 用）、`IsRefineFinished/GetCalibRefineMovePos/SetRefineImgCoordPos/ExecuteCalibrateRefine`。

## 复刻要点

1. **索引规则**：工作/产品标定数组下标 = `位置 + M·产品扩展序号`；分离时对象 `<M/2`、目标 `≥M/2`；走位图像结果按 `m_vCalibPlatformMoveResults[nRem].at(M·i + 位置)` 取。
2. **重置惯用法必须复刻**：每次标定前用产品值重建其它槽的工作副本，否则多位置先后标定会互相覆盖。
3. **两点相似变换**用 §1 的 4×4 方程（等价闭式 `A=[[a,b],[−b,a]]`），H 的 2×2 部分即 A、平移 0；夹角取两 atan 平均（度）。
4. **关联读轴**时的轴位差补偿：`Δ = 目标位置轴位 − 镜像位置轴位`，坐标类型负向取反，加到平台点上（FCBS 与 DmCodeObject 有，DmCodeTarget 没有——原样保留）。
5. **基准点选择**：FCBS 4 点用质心；二维码读轴用第 `N/2` 个点；2 点用第 0 个点；全局二维码 `MarkImg=(0,0)`、`MarkPlat=−H2(旋转中心)`。
6. **9 点 H 作用在偏移向量上**：`P = MarkPlat + H(img − MarkImg)`（17107–17116）。
7. **全局二维码**：H1 只用走位 0；H2 用 `eScaleRotate` 且全部相机共用；`H = H2·H1`；旋转中心用 9 个虚拟点 × 3 个旋转走位联合求心，走位下标 XYD 9–11、XD/YD 3–5、XYPD 11–13。
8. **离群剔除个数**截断取整 `int(N × 百分比)`；GuanlianOffset 只存前 4 点误差（点数 <4 时 `vOffset.at(i)` 会抛异常）。
9. **XYD 求精 3 轴位**的顺序（+θ、−θ、基准）、D 直线驱动两种换算公式、相对发送的差分方式必须一致，否则 PLC 走位不同。
10. **检查归一化**：`P −= sign·(标定轴位 − 目标轴位)`，只在分离 + 平台带目标运动时；XYPD 置零。
11. **位置虚拟**的四种模式、skew 0/π 与 `SignedNormMod180`（模式 0/1）/`NormMod180`（模式 2/3）的差别要原样保留。
12. 日志关键串（便于对拍）：“关联映射矩阵:”“关联矩阵映射误差:%.3f”“忽略点数:%d”“基准中心平台坐标：(%.4f,%.4f)”“h2矩阵映射误差:%.3f”“求精新基准点平台坐标”。

## 疑点与缺陷

1. 9954：日志 `Object[%d]` 把 `dTargetMarkdX` 打了两次（应为 X、Y）；且 “Object/Target” 标签与变量含义对调。
2. 10093–10102：FCBS 不读轴 2 点分支存档时 Object←`nRemCamIndex`、Target←`nRemBaseCamIndex`，与 4 点分支（10078–10087）相反。
3. 越界判断差一：`nRemBaseCamIndex > m_iMarkNum`（9787、11394、11693 应为 `>=`）；`nRemCamIndex > m_iMarkNum/2`（9782）允许 `=M/2`；`SetCalibCamPlatformPos` 的 `nRemIndex > m_iMarkNum`（13225）；`ExecuteCalibrateRefine` 用 `nCamIndex>m_iMarkNum` 且 `return NULL`（16649）。
4. 12526：位置 2 基准图像点畸变校正用了 `ExecuteDisCorPoint(nCamIndex, …)`，判断却按 `nRemBaseCamIndex` 的开关——应为 `nBaseCamIndex`。
5. 12192/12360：`AlignToolLogRecord(_T("...%d"), nCamIndex)` 把 `nCamIndex` 当平台号传入，格式串未展开。
6. 12930–12956：`DmCodeSingleCamEX` 离群分支不写转换矩阵 A，A 保留旧值。
7. 17451 起：`ConvertSrcPosToDstPos` 对引用参数做畸变校正，`ExecuteCalibWholeDmCodeBoard` 在循环中反复传入同一个成员容器 `m_vvWholeDmCodeCalibMoveImageResults[k].at(0)` / `.at(i)`，开启畸变校正时会**重复校正**同一批点（9 个虚拟点 × 每次）。日志格式 `%.6f, %.6f, %.6f` 只给 2 个参数（17485 等），属未定义行为。
8. 16379–16380：FCBR 直接 `new` 覆盖 `m_vCalibratedInfos[0/1]`，旧对象泄漏；`ExecuteCalibrateBoardSingleCamEX`/`DmCodeBoardSingleCamEX`/FCBS 读轴分支的多扩展重置中 else 分支不删旧对象也会泄漏（10170、12124、13038）。
9. 16609–16612：旧求精对角度用 `cos/sin(double)`（弧度语义），而 16626 又用 `tan(scDegree(...))`（度语义），单位不一致；该函数还直接改写 `m_PlatformAxisPos`。
10. 16712：求精满足判据 `dX2<1.0 && dY2<1.0` 没取绝对值，负位移恒判满足；阈值 1.0 为魔数。
11. 17806/17839：`SetTargetPlatformPos` 只接受 `ePlatformXYD` 类型轴位，其它类型被静默丢弃（单个版留下 NULL 槽）。
12. 18265/18350/18402：目标平台坐标 OK 标志一律置 TRUE，不检查 `ConvertImagePosToCurPlatformPos` 返回值。
13. 18419：ForCheck 归一化取 `m_vAlignerCalibInfos.at(i % (M/2))`，未加 `M·扩展序号`，多标定扩展下用错产品的标定轴位。
14. 12608：`h2`（图像→靶标）计算后未使用；13942 的 `dMaxRms` 未检查；`nMarkType` 参数在 12756/13860 未用。
15. 13263/13310/17670：多个 Getter 只接受 `< M` 的下标（不取模），多扩展下取不到 `M·ex` 之后的槽。
16. 10306：`for (i < vTargetMark.size()-1)` 用 size_t 减 1，空容器会下溢（前面已保证 5 点，实际不触发）。
