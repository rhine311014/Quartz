# alignlib-vsBaseAlignTool-01 对位算法基类（标定走位、标定计算）第 1/5 段（vsBaseAlignTool.cpp 1–9909）

> 源文件：`vsAlignTool10/vsBaseAlignTool.cpp`（UTF-8 BOM，全文 42412 行，本分片 1–9909 已逐段读完）。
> 结论先行：本段**只有“标定”**——位置容器类、`vcBaseAlignTool` 构造/析构与参数注入、**各平台标定走位生成**、**标定搜索结果登记**、**各平台单相机标定计算（H 矩阵 / 2×2 矩阵 / 旋转中心）**、**目标-对象分离时的关联标定**、**棋盘格靶标标定**。
> **不含**对位求解（1v1..5v5、几何/最优化/权重）、补偿合成、精度判定、像素→平台的运行期换算——这些在后续分片（vsBaseAlignTool-02..05）。`ExecuteFCBSCalibrateSingleCamEX` 从 9757 起、到 10631 才结束，本段只覆盖到 9909（后半在 -02）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| 宏 `THIS_FILE` / `DEBUG_NEW`（`#ifdef _DEBUG`） | 18–22 | MFC 调试内存跟踪 |
| `CMulMarkPos::SetMarkImagePosNum` / `CMulMarkPos::GetMarkImagePosNum` | 26–34 | 二维码多点容器 `m_vvPos`（每相机一组点）尺寸 |
| `CMulMarkPos::SetMarkImagePos` / `CMulMarkPos::GetMarkImagePos` | 36–63 | 越界返回 FALSE / 空向量（Debug 下先 ASSERT） |
| `CMarkImagePos::SetMarkImagePosNum` / `CMarkImagePos::GetMarkImagePosNum` / `CMarkImagePos::Reset` | 67–82 | `m_vPos`+`m_vbOK` 同步 resize / clear |
| `CMarkImagePos::SetMarkImagePos` / `CMarkImagePos::GetIsMarkImagePosOK` / `CMarkImagePos::GetMarkImagePos` | 84–124 | 按序号读写，越界返回 FALSE / 默认 CCoordPos |
| `CMarkImagePos::IsAllMarkImagePosOK()` / `CMarkImagePos::IsAllMarkImagePosOK(vector<int>)` | 126–144 | 全部 / 指定序号是否都 OK（后者 `.at` 越界抛异常） |
| `CMarkImagePos::ResetAllMarkImagePosState` | 146–152 | 全部置 FALSE（**忽略参数 bState**） |
| `CMarkPlatformPos::SetMarkPlatformPosNum` / `CMarkPlatformPos::GetMarkPlatformPosNum` / `CMarkPlatformPos::Reset` | 156–171 | 平台坐标容器，同上 |
| `CMarkPlatformPos::SetMarkPlatformPos` / `CMarkPlatformPos::GetIsMarkPlatformPosOK` / `CMarkPlatformPos::GetMarkPlatformPos` / `CMarkPlatformPos::IsAllMarkPlatformPosOK` | 173–223 | 同上 |
| `CMarkPlatformPos::operator=` | 225–245 | 深拷贝 `m_vPos`、`m_vbOK` |
| `vcBaseAlignTool::vcBaseAlignTool` | 256–362 | 缺省值（见“缺省参数”） |
| `vcBaseAlignTool::~vcBaseAlignTool` | 364–685 | 释放所有 new 出的轴位、标定信息、虚拟位、多扩展容器 |
| `vcBaseAlignTool::SetPlatformIndex` / `vcBaseAlignTool::GetPlatformIndex` | 690–698 | 工位号（日志用） |
| `vcBaseAlignTool::SetMarkNum` | 701–752 | 设位置数 M，并 resize 全部按位置的容器 |
| `vcBaseAlignTool::SetCamNum` / `vcBaseAlignTool::GetCamNum` | 755–763 | 相机数 |
| `vcBaseAlignTool::SetMidPlatformType` / `vcBaseAlignTool::GetMidPlatformType` | 766–774 | 平台类型（决定走位与标定算法） |
| `vcBaseAlignTool::SetAlignerTargetMoveType` / `vcBaseAlignTool::GetAlignerTargetMoveType` / `vcBaseAlignTool::SetAlignerObjectMoveType` / `vcBaseAlignTool::GetAlignerObjectMoveType` | 777–796 | 目标/对象移动方式 |
| `vcBaseAlignTool::SetTargetObjectCamSeparate` / `vcBaseAlignTool::GetTargetObjectCamSeparate` | 799–807 | 目标/对象相机是否分离 |
| `vcBaseAlignTool::SetTarObjCamSepNoAxisCalib` / `vcBaseAlignTool::GetTarObjCamSepNoAxisCalib` | 810–818 | 分离时目标标定是否“不读轴”（仅图像关联） |
| `vcBaseAlignTool::SetEnablePositionVirtualMode` / `vcBaseAlignTool::GetEnablePositionVirtualMode` | 854–862 | 目标/对象虚拟位置模式 |
| `vcBaseAlignTool::SetCalibSendRelativePos` / `vcBaseAlignTool::GetCalibSendRelativePos` | 875–883 | 标定走位发相对量 |
| `vcBaseAlignTool::SetCalibrateChangeXYDDirection` / `vcBaseAlignTool::GetCalibrateChangeXYDDirection` | 886–899 | 标定走位时 X/Y/D 方向取反 |
| `vcBaseAlignTool::SetTargetUseFixedVirtualCoordinates` / `vcBaseAlignTool::GetTargetUseFixedVirtualCoordinates` | 911–919 | 目标用固定虚拟坐标 |
| `vcBaseAlignTool::SetEnableMultiCalibExtension` / `vcBaseAlignTool::GetEnableMultiCalibExtension` / `vcBaseAlignTool::SetMultiCalibExtensionMaxNum` / `vcBaseAlignTool::GetMultiCalibExtensionMaxNum` | 922–940 | 单产品多标定扩展及扩展数 E |
| `vcBaseAlignTool::SetPlatformPick` / `vcBaseAlignTool::GetPlatformPick` | 943–951 | 是否拾取系统 |
| `vcBaseAlignTool::SetFitPlatform` / `vcBaseAlignTool::GetFitPlatform` | 954–962 | 贴合轴注册 |
| `vcBaseAlignTool::SetAlignAccordingToPickPlatformEnable` / `vcBaseAlignTool::GetAlignAccordingToPickPlatformEnable` | 965–973 | 拾取按上料对位 |
| `vcBaseAlignTool::SetPickCamPlatformType` / `vcBaseAlignTool::GetPickCamPlatformType` | 976–984 | 拾取相机安装方式 |
| `vcBaseAlignTool::SetTarAutoCalibAlignMode` / `vcBaseAlignTool::GetTarAutoCalibAlignMode` | 988–996 | 目标自动标定对位模式 |
| `vcBaseAlignTool::SetIsReadTargetPlatformPos` | 999–1002 | 是否从 PLC 读目标平台坐标 |
| `vcBaseAlignTool::SetEnablePickPosUpdate` / `vcBaseAlignTool::GetEnablePickPosUpdate` | 1006–1014 | 拾取旋转中心修正 |
| `vcBaseAlignTool::SetHomographyDOF` / `vcBaseAlignTool::GetHomographyDOF` | 1017–1030 | H 拟合自由度，越界钳为 eAuto |
| `vcBaseAlignTool::SetCalibParam` / `vcBaseAlignTool::GetCalibParam` | 1033–1041 | 当前标定参数指针（别名，不拥有） |
| `vcBaseAlignTool::SetCalibParams` / `vcBaseAlignTool::GetCalibParams` | 1043–1078 | 按位置深拷贝 CCalibrateParam（尺寸须等于 M） |
| `vcBaseAlignTool::SetPlatformParam` / `vcBaseAlignTool::GetPlatformParam` | 1081–1143 | 按平台类型 new 对应 Info 副本 |
| `vcBaseAlignTool::SetCamPlatformParam` / `vcBaseAlignTool::GetCamPlatformParam` | 1146–1162 | 相机平台信息副本 |
| `vcBaseAlignTool::SetFitPlatformParam` / `vcBaseAlignTool::GetFitPlatformParam` | 1165–1181 | 贴合平台信息副本 |
| `vcBaseAlignTool::SetLogRecordEnable` / `vcBaseAlignTool::GetLogRecordEnalbe` | 1184–1191 | 日志开关 |
| `vcBaseAlignTool::SetProductAlignerParam` / `vcBaseAlignTool::GetProductAlignerParam` | 1194–1202 | 产品对位参数（值拷贝） |
| `vcBaseAlignTool::SetCalibPlatformPos` / `vcBaseAlignTool::GetCalibPlatformPos` | 1204–1272 | 标定基准轴位（按类型 new 副本） |
| `vcBaseAlignTool::GetCalibPlatformMovePosNum` | 1275–1445 | 按拾取/平台类型返回走位数 |
| `vcBaseAlignTool::GetCalibPlatformXYDMovePosNum` / `vcBaseAlignTool::GetCalibPlatformXYMovePosNum` / `vcBaseAlignTool::GetCalibPlatformXDMovePosNum` / `vcBaseAlignTool::GetCalibPlatformYDMovePosNum` / `vcBaseAlignTool::GetCalibPlatformXDPYMovePosNum` / `vcBaseAlignTool::GetCalibPlatformXDPY1MovePosNum` / `vcBaseAlignTool::GetCalibPlatformXYPD_XYMovePosNum` / `vcBaseAlignTool::GetCalibPlatformXYPD_DMovePosNum` / `vcBaseAlignTool::GetCalibPlatformXMovePosNum` / `vcBaseAlignTool::GetCalibPlatformYMovePosNum` | 1447–1570 | 各平台走位点数（表 2） |
| `vcBaseAlignTool::GetCalibPlatformMovePos(int nMarkType)` | 1575–1868 | 旧版：只 XYD、用位置 0 参数、不做方向取反 |
| `vcBaseAlignTool::GetCalibPlatformMovePos(int nPosIndex,int nMarkType)` | 1870–1952 | 按平台类型分派到下列生成器 |
| `vcBaseAlignTool::GetCalibPlatformXYDMovePos` | 1954–2222 | XYD 12/8 点走位 |
| `vcBaseAlignTool::GetCalibPlatformUVWMovePos` | 2224–2494 | UVW（X1X2Y/XY1Y2/X1X2Y1Y2）同 XYD 但不支持相对量 |
| `vcBaseAlignTool::GetCalibPlatformXYMovePos` | 2495–2742 | XY 10/6 点 |
| `vcBaseAlignTool::GetCalibPlatformXDMovePos` / `vcBaseAlignTool::GetCalibPlatformYDMovePos` | 2744–3189 | XD / YD 6 点 |
| `vcBaseAlignTool::GetCalibPlatformXDPYMovePos` / `vcBaseAlignTool::GetCalibPlatformXDPY1MovePos` | 3191–3696 | XD+Y 9 点 / XD+Y1 7 点 |
| `vcBaseAlignTool::GetCalibPlatformXYPD_XYMovePos` / `vcBaseAlignTool::GetCalibPlatformXYPD_DMovePos` | 3698–4143 | XY+D：XY 段 10/6 点、D 段 4 点 |
| `vcBaseAlignTool::GetCalibPlatformXMovePos` / `vcBaseAlignTool::GetCalibPlatformYMovePos` | 4145–4542 | 单 X / 单 Y 4 点 |
| `vcBaseAlignTool::GetCalibPlatformMoveSearchResult` | 4546–4554 | 取某标定位置的全部图像结果 |
| `vcBaseAlignTool::SetCalibPlatformMoveSearchResult(…,int nCalibPos)` | 4557–4570 | 非 XYPD：按走位顺序展平登记 |
| `vcBaseAlignTool::SetCalibPlatformMoveSearchResult(…,int nMarkType,int nClibPos)` | 4573–4726 | XYPD：XY 槽 0–9、D 槽 10–13 |
| `vcBaseAlignTool::SetWholeDmCodeCalibImageResult(…,nCalibPos)` / `vcBaseAlignTool::SetWholeDmCodeCalibBoardResult(…,nCalibPos)` | 4728–4754 | 全局二维码：展平登记图像点 / 靶标点 |
| `vcBaseAlignTool::SetWholeDmCodeCalibImageResult(…,nMarkType,nCalibPos)` / `vcBaseAlignTool::SetWholeDmCodeCalibBoardResult(…,nMarkType,nCalibPos)` | 4760–4973 | 全局二维码 XYPD 版（拾取时 0/1 含义对调） |
| `vcBaseAlignTool::ExecuteCalibrate(int nCalibPos)` | 4975–5182 | “机器人应用”/FCBP 关联用的标定分派 |
| `vcBaseAlignTool::ExecuteCalibrate(int nCalibPos,int nMarkType)` | 5184–5619 | “视觉流程”（FCLB）标定分派 |
| `vcBaseAlignTool::ExecuteCalibrateFCBS` | 5621–5695 | FCBS（XY+D）分派，nMarkType 须 =2 |
| `vcBaseAlignTool::ExecuteCalibrateBoardEX` | 5698–5737 | 棋盘格靶标分派 |
| `vcBaseAlignTool::ExecuteCalibrateSingleCamEX(int)` | 5740–5976 | **XYD 9 点 H + 旋转中心**（主路径） |
| `vcBaseAlignTool::ExecuteCalibrateSingleCam(int)` | 5979–6187 | XYD 5 点 2×2 矩阵（死路径） |
| `vcBaseAlignTool::ExecuteCalibrateXYSingleCamEX` | 6190–6417 | XY 9 点 H，Mark 平台坐标=0 |
| `vcBaseAlignTool::ExecuteCalibrateXYSingleCam` | 6420–6540 | XY 5 点 2×2（死路径、泄漏） |
| `vcBaseAlignTool::ExecuteCalibrateXDSingleCamEX` / `vcBaseAlignTool::ExecuteCalibrateYDSingleCamEX` | 6543–7002 | XD/YD：2 点相似变换 H + 旋转中心 |
| `vcBaseAlignTool::ExecuteCalibrateXDPYSingleCamEX` / `vcBaseAlignTool::ExecuteCalibrateXDPY1SingleCamEX` | 7005–7449 | XD+Y：5 点 / XD+Y1：3 点相似 H + 旋转中心 |
| `vcBaseAlignTool::ExecuteCalibrateSingleCamTarget(int,int)` | 7452–7728 | XY+D 9 点 H + D 段旋转中心 |
| `vcBaseAlignTool::ExecuteCalibrateSingleCam(int,int)` | 7731–7983 | XY+D 5 点（死路径、有未初始化读） |
| `vcBaseAlignTool::ExecuteCalibrateXSingleCamEX` / `vcBaseAlignTool::ExecuteCalibrateYSingleCamEX` | 7986–8186；8353–8478 | 单轴 2 点 H，Mark 平台坐标=0 |
| `vcBaseAlignTool::ExecuteCalibrateXSingleCam` | 8189–8349 | X 5 点（无调用者、公式错） |
| `vcBaseAlignTool::ExecuteCalibrateSingleCamTarget(int)` | 8483–8660 | 高低平面：只存目标平面 12 个图像点 |
| `vcBaseAlignTool::ExecuteCalibrateBoardSingleCamEX(int)` | 8663–8885 | 棋盘格：2 点相似 2×2，靶标坐标即“平台坐标” |
| `vcBaseAlignTool::ExecuteCalibrateSingleCamEX(int,int)` | 8892–9752 | **目标相机关联标定**（不读轴/读轴 × 普通/4 点关联） |
| `vcBaseAlignTool::ExecuteFCBSCalibrateSingleCamEX`（前段） | 9757–9909（续至 10631） | XY+D 关联标定：角色对调；本段读到 4 点关联取点 |

## 工作原理

### 1. 常量与核心数据结构

- 常量：`CALIBPOS=10`（最多 10 个标定位置槽）、`CALIBMOVEPOS_XYNUM=10`、`CALIBMOVEPOS_DNUM=4`（Include/vsBaseAlignTool.h:22–25）；`CALIBMOVEPOSNUM=12`、`CALIBBOARDMARKPOSNUM=2`（vsAlignToolParam.h:94–95）。
- `m_vCalibPlatformMoveResults[CALIBPOS]`：每个标定位置一条 `vector<CCoordPos>`，按走位顺序存 Mark 图像坐标（像素，X 列 Y 行由搜索工具定义）。关联/靶标模式下改为“每走一步存 M 个（所有位置）”，取值用 `at(M·i + 相机位)`（8764、9010、9069）。
- `m_vCalibratedInfos`：标定结果（尺寸 M 或 M·(E+1)，SetMarkNum 701–726），每项 `CCalibratedInfo` 关键字段：`m_PlatformTranferH[9]`（图像差→平台差 H）、`m_PlatformTranferMatrix`（2×2）、`m_cpMarkImgCoordPos`（基准 Mark 像素）、`m_cpMarkPlatformCoordPos`（基准 Mark 平台坐标）、`m_pPlatformAxisPos`（标定时基准轴位）、`m_dImageToPlatformAnlge`、`m_cpObjectMarkImgCoordPos[12]` / `m_cpTargetMarkImgCoordPos[12]`、`m_cpRefineOffset`、`m_bValid`（vsAlignToolParam.h:186–211）。
- `m_vAlignerCalibInfos`：外部注入的“现用”标定信息。**每次标定前都先把全部 `m_vCalibratedInfos[k]` 用 `m_vAlignerCalibInfos[k]` 的副本重建**（无则新建空对象），再只覆写当前位置（如 5764–5814）。扩展模式下下标 = `k + M·j`，j∈[0,E]。
- 多标定扩展：nCamIndex 可 ≥ M；`nRem = nCamIndex % M` 取参数与搜索结果，`nCamIndex` 本身作为结果下标（5746、5761、5828）。

### 2. 缺省参数（构造 256–362）

`m_HomographyDOF=eAuto`；`m_PlatformCalibType=ePlatformCalib9Point`（**全工程唯一赋值**，见疑点 1）；`m_eAlignerTargetMoveType=eTargetNoMove`；`m_eAlignerObjectMoveType=eObjectMoveByPlatform`；分离/不读轴/相对量/方向取反/拾取/多扩展/贴合 全 FALSE；`m_ePickCamPlatformType=ePickCamPlatformSepFix`；`m_eMidPlatformType=ePlatformXYD`；`m_vCalibBoardSize=(1,1)`；`m_eTarAutoCalibAlignMode=eAlignDefort`；`m_bBendAlignProcess=TRUE`。

配置来源（调用方 `vsXYDVisionAlign.cpp:30625–30665`）：`m_pPlatformInfo->{m_bTargetObjectCamSeparate, m_bPlatformPick, m_ePickCamPlatformType, m_bEnableMultiCalibExtension, m_nMultiCalibExtensionMaxNum, m_nPositionNum→SetMarkNum, m_nCamNum}`；`optionInfo.{m_bTarObjCamSepNoAxisCalib, m_bTargetUseFixedVirtualCoordinates, m_eTarAutoCalibAlignMode, m_bEnableTargetAndObjectPositionVirtualMode, m_bAlignAccordingToPickEnable, m_bEnablePlatformFit, m_bCalibrateChangeX/Y/DDirection, m_bCalibSendRelativePos}`；`CCalibData::GetCalibHomographyDOF()`、`m_vpCalibrateParam`（每位置：`m_dPlatformCalibMovement{m_dPosX,m_dPosY (mm), m_dAngle (度)}`、`m_eCalibMarkPatternMode`、`m_nEnableDisCor`）。注意 SetEnableMultiCalibExtension 必须先于 SetMarkNum（30631→30634 正是此序）。

`SetHomographyDOF`（1017）：只接受 `eAuto(0)..eProject(3)`，其余（含 `eScaleRotateMirror=4`）一律改 eAuto。

### 3. 坐标约定

- “平台坐标”是假想**左手系：X 向右、Y 向下、顺时针为正**（vsAlignToolDef.h:355–361 注释），单位 mm / 度。
- 轴方向类型 `eDirectNegative=-1 / eDirectPositive=1`；XYD 缺省 `X=+1, Y=-1, D=-1`（vsAlignToolDef.h 944 类构造）。
- 标定的 H 一律拟合 **“像素差 → 平台坐标差”**，平台差用的是**未乘方向符号**的 `m_dPlatformCalibMovement`（5842–5853），即 H 直接落在平台坐标系；方向符号只用于把平台量换成轴指令。
- 平台坐标原点 = **基准轴位下的旋转中心**：`m_cpMarkPlatformCoordPos` 是“旋转中心→基准 Mark”的向量（由 §6 求出）。

### 4. 标定走位生成（发给 PLC 的目标轴位，FCLB/FCBS 用）

入口 `GetCalibPlatformMovePos(nPosIndex,nMarkType)`（1870）按 `m_eMidPlatformType` 分派；`nPosIndex∉[0,M)` 返回空；相机平台类型为 `eCamPlatformShareX` 时一律返回空（1976）。返回 `vector<CPlatformAxisPos*>`，元素统一 new 成 `CPlatformXYDAxisPos{m_dPosX,m_dPosY,m_dAngle}`，由本对象持有（下次调用或析构时 delete）。

**预处理（每个生成器相同，以 1978–2042 为例）**：
1. Δx,Δy,Δθ ← `m_vpCalibrateParam[nPosIndex]->m_dPlatformCalibMovement`；(X0,Y0,D0) ← `m_PlatformAxisPos`（SetCalibPlatformPos 存的当前轴位）。
2. 若 `m_bCalibSendRelativePos`：X0=Y0=D0=0。
3. 方向：`XCoordType==-1 ⇒ Δx=-Δx`，Y、D 同理。
4. **D 轴直线驱动**（`m_nPlatformDDriveType==eDriveLine` 且 L=`m_dPlatformRotationLength`>DBL_EPSILON）：把角度增量换成直线轴增量（mm）：
   - 滑动型 `eDriveLineShift`：θ0 = asin(D0/L)（度），ΔD = L·[sin(θ0+Δθ) − sin θ0]；
   - 固定型：θ0 = atan(D0/L)，ΔD = L·[tan(θ0+Δθ) − tan θ0]；
   之后用 ΔD 取代 Δθ（2004–2021）。
5. 方向取反开关 `m_bCalibrateChangeX/Y/DDirection` 再各自取负（2024–2042；旧版 1575 无此步）。

**走位序列**（Pk 为第 k 次发送；“基”= 基准轴位副本；dx,dy,dD 为预处理后的量）：

| 平台 | 9 点模式序列（实际唯一生效） | 点数 |
|---|---|---|
| XYD / UVW | 基,(+dx,+dy),(+dx,0),(+dx,−dy),(0,−dy),(−dx,−dy),(−dx,0),(−dx,+dy),(0,+dy),D0+dD,D0−dD,基 | 12 |
| XY / XYPD-XY 段 | 同上前 9 个 + 基（无 D 步） | 10 |
| XD | 基,(+dx),(X0),D+,D−,基 | 6 |
| YD | 基,(+dy),(Y0),D+,D−,基 | 6 |
| XDPY | 基,+dx,−dx,D+,D−,基,+dy,−dy,基（Y 段注释“放到 Y 平台再吸起”） | 9 |
| XDPY1 | 基,+dx,X0,D+,D−,基,+dy | 7 |
| XYPD-D 段 | 基,D+,D−,基 | 4 |
| X / Y | 基,+d,−d,基 | 4 |

5 点模式（`ePlatformCalib5Point`，死路径）：XYD 8 点 = 基,(+,+),(−,−),(−,+),(+,−),D+,D−,基；XY 6 点 = 前 5 + 基；其余平台两模式相同（1741–1813、2676–2737）。

**相对量模式**（2130–2142）：先按 X0=Y0=D0=0 生成绝对序列，再倒序做差 `P[i] ← P[i] − P[i−1]`（i 从末到 1），`P[0]=0`；即 PLC 收到“相对上一步的增量”。**UVW 生成器整段注释掉了相对量处理**（2258–2263、2401–2414），UVW 永远发绝对值。

点数查询 `GetCalibPlatformMovePosNum`（1275）：拾取 SepFix/ShareXYD→XYD 12 或 XY 10；拾取 ShareXY + XYD→nMarkType 1 取 `GetCalibCenterPlatformPickMovePosNum`、0 取 `GetCalibPlatformPickMovePosNum`（在 vsXYDAlignTool.cpp:1360 起）；非拾取按上表，XYPD 的 nMarkType 0=XY 段 / 1=D 段。

### 5. 搜索结果登记

- 非 XYPD（4557）：清空槽 nCalibPos，按 ImageResults 顺序、每个 `CMarkImagePos::m_vPos` 逐个追加（普通单相机标定每步 1 个点，故下标 = 走位序号）。
- XYPD（4573）：槽 resize 为 14；nMarkType 0 要求恰好 10 组，写入 0–9；1 要求 4 组，写入 10–13；组数不符直接 return（**静默**）。每组内多点时后者覆盖前者。
- 全局二维码（4728–4973）：同理但元素为一组点 `vector<sc2Vector>`；XYPD 版在 **拾取** 时 nMarkType 0=旋转 4 组→槽 10–13、1=XY 10 组→槽 0–9，**与非拾取相反**。

### 6. XYD 9 点标定 `ExecuteCalibrateSingleCamEX(int)`（5740–5976）

前置：槽内结果 < 11 个返回 FALSE（防 FCLB 拾取 ShareXY 崩溃，5748）。
1. 取 m_i = img[i]（i=0..10）。令 u_i = m_i − m_0（i=0..8），p_i 为平台差：(0,0),(+Δx,+Δy),(+Δx,0),(+Δx,−Δy),(0,−Δy),(−Δx,−Δy),(−Δx,0),(−Δx,+Δy),(0,+Δy)。
2. `sfGetHomography(u, p, h, dof)`，dof = `GetHomographyDOF()`（日志打印算法名）。**H 把像素差映射到平台坐标差**，含 (0,0)→(0,0) 点，故 H(0)≈0。
3. 旋转中心（`vfCalibBenchMarkPlatformPos`，vsAlignBase.cpp:190–237）：令 R(θ)=[[cosθ,−sinθ],[sinθ,cosθ]]；以 bench=start=m_0：
   Δ(θ) = H(m_rot − m_0) − H(0)，P(θ) = (R(θ) − I)⁻¹ · Δ(θ)。
   推导：绕中心 C 转 θ，Mark 相对 C 的向量 P 变为 R P，平台坐标位移 Δ = (R−I)P。
   用 +Δθ（m_9）与 −Δθ（m_10）各算一次，`MarkPlatformCoordPos = (P(+Δθ)+P(−Δθ))/2`（5944–5946）。(R−I) 不可逆（θ=0）时返回 FALSE。
4. 存：`MarkImgCoordPos = m_0`；`PlatformAxisPos = m_PlatformAxisPos`；`PlatformTransferH = h`；`m_cpObjectMarkImgCoordPos[0..11] = img[0..11]`（**要求槽内有 12 个**，见疑点）；`m_dImageToPlatformAnlge = 0`；Valid=TRUE。
5. 平台坐标系图示：平台坐标 = 以旋转中心为原点；Mark 当前像素 m 对应平台点 ≈ `MarkPlatformCoordPos + H(m − MarkImgCoordPos)`（运行期换算函数 `ConvertImagePosToCurPlatformPos` 不在本段，此式为本段数据的语义推断）。

### 7. 2×2 矩阵算法（5 点模式，死路径但保留）

`ExecuteCalibrateSingleCam(int)`（5979–6187）：取 1→2、3→4 两段（平台差 (−2Δx,−2Δy)、(+2Δx,−2Δy)，像素差 (dx1,dy1)=m2−m1、(dx2,dy2)=m4−m3），解
`[X;Y] = A·[x;y]`，未知向量 (a11,a12,a21,a22)，4×4 系数矩阵 [[dx1,dy1,0,0],[0,0,dx1,dy1],[dx2,dy2,0,0],[0,0,dx2,dy2]]，右端 (X1,Y1,X2,Y2)，`MatrixInvert`（vsAlignBase.cpp:15，全主元 Gauss-Jordan，|主元|+1==1 视为奇异返回 0）。旋转中心同 §6 用 2×2 版（vsAlignBase.cpp:139），旋转点为 m_5 / m_6。
图像-平台夹角：θ_img = ½·[atan(a21/a11) + atan(−a12/a22)]（度，6179–6184）；H 路径一律置 0。

### 8. 其它平台的单相机标定

| 函数 | 拟合点（像素差→平台差） | dof | Mark 平台坐标 | 旋转图像 |
|---|---|---|---|---|
| XY `…XYSingleCamEX`（6190） | 同 XYD 9 点 | **eAuto（不用配置 dof）** | 固定 (0,0) | 无 |
| XD `…XDSingleCamEX`（6543） | (0,0),(+Δx,0) | eScaleRotate | 旋转中心法 | m3(+), m4(−) |
| YD `…YDSingleCamEX`（6774） | (0,0),(0,+Δy) | eScaleRotate | 同上 | m3, m4 |
| XDPY（7005） | 0,+Δx(m1),−Δx(m2),+Δy(m6),−Δy(m7) | eScaleRotate | 同上 | m3, m4 |
| XDPY1（7235） | 0,+Δx(m1),+Δy(m6) | eScaleRotate | 同上 | m3, m4 |
| X / Y `…SingleCamEX`（7986/8353） | (0,0),(±单轴) | eAuto（2 点） | (0,0) | 无 |

XD/YD 存 `m_cpObjectMarkImgCoordPos[0..5]`；XDPY/XDPY1 不存。

**XY+D `ExecuteCalibrateSingleCamTarget(int,int)`（7452–7728）**：槽须恰为 14 个且轴位非空。H 用槽 0–8 的 9 点拟合（dof=eAuto）。D 段：bench=槽 0（XY 基准像素），start=槽 13（D 段末尾回基准），rot+=槽 11，rot−=槽 12（槽 10 不用）。旋转中心式变为
`P = (R−I)⁻¹·[H(rot−bench) − H(start−bench)] + H(0) − H(start−bench)`，即先求 start 点相对中心，再扣回 start 与 bench 的平台差。存 `m_cpObjectMarkImgCoordPos[0..8]=槽0..8`、`[9..11]=槽11..13`。

**高低平面 `ExecuteCalibrateSingleCamTarget(int)`（8483–8660）**：只把 12 个走位像素存到 `m_cpTargetMarkImgCoordPos`（目标/下平面）；计算 H3（目标平面像素→对象平面像素）的块是 `if(0)` 死代码。

### 9. 标定分派（与 PLC 指令的关系）

- `ExecuteCalibrate(nCalibPos)`（4975，注释“机器人应用”；被 FCBP P1=2 关联 `vcBaseVisionAlign::ExecuteCalibrateTarget` 调用）：M=0→FALSE；**分离**时 `nCalibPos%M < M/2` 为对象位，按平台用各自单相机标定；否则为目标位，调 `ExecuteCalibrateSingleCamEX(n, n−M/2)` 关联；XYPD→FALSE。不分离→各平台单相机（XYD/UVW 9 点→§6）。
- `ExecuteCalibrate(nCalibPos,nMarkType)`（5184，注释“视觉流程”，FCLB：P1 0=目标、1=对象）：须 9 点模式且标定模板非手动二维码/手动靶标。
  - 拾取（SepFix/ShareXYD）：只接受 nMarkType=1；XYD→§6，XY→`ExecuteCalibrateXYSingleCamPickEX`（vsXYDAlignTool.cpp:2599）。
  - 非拾取 nMarkType=0：XYD/UVW→高低平面 §8，其它 FALSE。
  - nMarkType=1：分离时对象位同上；目标位若 `m_eTarAutoCalibAlignMode≠eAlignDefort`，XYD/UVW/XD/YD 直接自标定，XY/XDPY/XDPY1/X/Y 返回 FALSE；若 =eAlignDefort 则关联 `SingleCamEX(n, n−M/2)`。不分离→各平台单相机。XYPD 恒 FALSE。
- `ExecuteCalibrateFCBS`（5621）：nMarkType 必须 2。拾取 ShareXY→`SingleCamTarget(n,0)`；否则必须 XYPD：分离时目标半区（≥M/2）`SingleCamTarget(n,0)`，对象半区 `ExecuteFCBSCalibrateSingleCamEX(n, n+M/2)`；不分离 `SingleCamTarget(n,0)`。
- `ExecuteCalibrateBoardEX`（5698）：9 点模式；对象（n < M 或分离时 M/2）→`BoardSingleCamEX(n)`；目标→`BoardSingleCamEX(n, M/2)`（第二参数是常数 M/2，见疑点）。

### 10. 棋盘格靶标 `ExecuteCalibrateBoardSingleCamEX(int)`（8663–8885）

须 `m_eCalibMarkPatternMode==eCalibManualUseBoard`。取 2 个 Mark：像素 (x_i,y_i)=槽 `M·i+nRem`，靶标坐标 (X_i,Y_i)=`m_vCalibBoardResults` 同位 × `m_vCalibBoardSize`（靶标格单位→mm）。只用一个向量 d=(dx,dy)、D=(DX,DY) 解**无镜像相似变换**：
a11 = a22 = (dx·DX + dy·DY)/(dx²+dy²)，a12 = −a21 = (dy·DX − dx·DY)/(dx²+dy²)
（4×4 系数阵 [[dx,dy,0,0],[dy,−dx,0,0],[0,0,−dy,dx],[0,0,dx,dy]]、右端 (DX,DY,DX,DY)，8805–8835）。H = [[a11,a12,0],[a21,a22,0],[0,0,1]]；`MarkImgCoordPos`=第 0 个 Mark 像素；`MarkPlatformCoordPos`=(X_0,Y_0) mm；轴位存全零 XYD 轴位；夹角按 §7 公式。

### 11. 目标相机关联标定 `ExecuteCalibrateSingleCamEX(nCam,nBase)`（8892–9752）

前提：分离；nCam 在后半区（≥M/2），nBase 在前半区。重建 m_vCalibratedInfos（扩展时跳过当前扩展号 j）。走 2 步（i=0,1），每步对象相机与目标相机都拍同一 Mark：目标像素 = 槽 `M·i+nRemCam`，对象像素 = 槽 `M·i+nRemBase`。

**A. 不读轴（`m_bTarObjCamSepNoAxisCalib`）**：拟合 **目标像素 → 对象像素** 的 H（`sfGetHomography(vTarget, vObject)`，dof=eAuto）。
- 普通：2 对点。
- `eSinglePatternGuanlian4Point`（关联 4 点）：步 0 取辅助点 0、1，步 1 取辅助点 2、3，再加 4 点质心 → 5 对点；拟合后 `sfGetHomographyMaxError` 得最大误差 dis 与各点偏差，写入 `RefineOffset`：`m_dPosX=m_dPosY=dis`，`m_vdAuxiliaryPosX/Y[0..3]`=各点偏差（9178–9196）。
- 畸变校正：`m_nEnableDisCor` 时用 `ExecuteDisCorPoint` 先校正目标/对象像素（9080–9156），日志打印 15 个非线性参数和 RMS。
- 存两步的对象/目标像素到 `m_cpObject/TargetMarkImgCoordPos[0..1]`（或 4 点模式 [0..3]）。

**B. 读轴**：先用对象相机已有标定把对象像素换成平台坐标：`ConvertImagePosToCurPlatformPos(out, nBase, objImg, m_pTargetPlatformAxisPos[nRemBase])`。
- 关联 4 点：须对象位标定 Valid；目标像素 4 点+质心（可先畸变校正），对象平台 4 点+质心；`MarkImgCoordPos`=目标质心、`MarkPlatformCoordPos`=平台质心；以质心为原点做差后拟合 H（目标像素差→平台差，eAuto）；误差 `sfGetHomographyMaxErrorInverseProject` → RefineOffset；2×2 取 (h0,h1,h3,h4)；夹角 0。
- 普通：2 点，同 §10 的无镜像相似解（9664–9700），`MarkPlatformCoordPos`=第 0 步对象平台点，`MarkImgCoordPos`=第 0 步目标像素，夹角按 §7。

`ExecuteFCBSCalibrateSingleCamEX`（9757 起）：XY+D 版，角色对调——nCam 在前半区、nBase 在后半区，重建的是后半区；本段读到“关联 4 点”取点（步 0 辅助点 0/1、步 1 辅助点 2/3），后续计算见 -02 分片。

## 接口与调用关系

- 本段调用：`vsAlignBase.cpp:139/190 vfCalibBenchMarkPlatformPos`（旋转中心）、`vsAlignBase.cpp:15 MatrixInvert`；`svHomography.h sfGetHomography / sfGetHomographyMaxError / sfGetHomographyMaxErrorInverseProject / sfHomographyProject`（二进制库，无源码）；`ExecuteDisCorPoint`、`ConvertImagePosToCurPlatformPos`、`AlignToolLogRecord`、`SetProductCalibratedInfoSingleCam`（本文件后段）；`vsXYDAlignTool.cpp:1360 GetCalibPlatformPickMovePosNum`、`:2599 ExecuteCalibrateXYSingleCamPickEX`、`GetCalibCenterPlatformPickMovePosNum`。
- 谁调用本段：`VisionASM10/vsXYDVisionAlign.cpp:30625–30665`（参数注入）；`vsXYDVisionAlign.cpp:6985 OnlineMulPosCameraCalibrateFCLB`（7149 取走位、7553 计算）、`:7994 OnlineSingleCameraCalibrateFCLB`（8603）、`:10180 OnlineSingleCameraCalibrateFCBS`（10285/10871）、`vsXYDVisionAlign_Liande.cpp:5947/6974`；`vsBaseVisionAlign.cpp:36782 SetCalibPlatformPos`、`36801/36819 GetCalibPlatformAxisMovePos`、`36906 ExecuteCalibrateTarget`（FCBP 关联）、`37376/37490 ExecuteCalibrate`、`37566 ExecuteCalibrateFCBS`、`37673 ExecuteCalibrateBoard`、`52424 ExecuteCalibrateWholeDmcodeMarkPosInfo`、`15063 LoadCalibMoveImagePosInfo`；`DlgCalibTargetEx.cpp:2974/3173`（手动关联标定对话框）。
- 子类：`vcXYDAlignTool` 只补拾取类走位/标定，不覆盖本段的生成器与 ExecuteCalibrate。

## 复刻要点

1. **走位序列与顺序必须逐点一致**（表 4），包括首尾“基准”两次、9 点的 (+,+) 起顺时针绕行顺序、D+ 先于 D−；图像结果按同序号对应，H 只用前 9 个点，旋转用第 9/10 个。
2. 方向处理顺序：`轴方向符号 → 直线驱动换算 → 标定方向取反`；拟合时平台差**不带**任何符号（用原始 Δx,Δy,Δθ）。
3. 直线驱动：θ0 由当前 D 轴读数反推（asin 或 atan），D− 一步直接用 `D0 − ΔD(+Δθ)`（不是重新算 −Δθ 的直线量）；相对量模式下 D0 已被清零，θ0≡0。
4. 相对量模式：倒序差分、首元素 0；UVW 不支持（发绝对值）。
5. 旋转中心 = 正反两次 `(R(±Δθ)−I)⁻¹·Δ` 的平均；R 用标准 [[c,−s],[s,c]]（平台系为左手系，正角=顺时针）。
6. H 自由度：XYD 9 点用配置 dof（钳到 0..3）；XY/X/Y/XYPD 用 eAuto；XD/YD/XDPY/XDPY1 强制 eScaleRotate。复刻时需对应：eScaleRotate≈相似变换（HALCON `vector_to_similarity`）、eScaleXYRotateXY≈仿射（`vector_to_hom_mat2d`）、eProject≈射影（`vector_to_proj_hom_mat2d`）；eAuto 的选择规则在二进制库内，需用实测标定数据比对确认。
7. XY/X/Y 平台的 Mark 平台坐标固定 (0,0)，夹角 0。
8. 棋盘格与读轴 2 点关联是**无镜像**相似变换的闭式解；若相机成像镜像会得到错误结果，复刻须保持同样行为（或加检测但不改数值）。
9. 关联 4 点：5 对点（4 + 质心），误差写进 `RefineOffset`（X、Y 都放最大误差，辅助位放各点偏差）。
10. 标定前重建全部 `m_vCalibratedInfos` 为现用信息副本——单个位置标定失败不会污染其它位置；结果需外部再“采纳”才生效（采纳逻辑在别的分片）。
11. 失败返回值只有 BOOL，无错误码；PLC 侧的标定结果码由调用方根据 TRUE/FALSE 打包（见 comm 分片 FCLB/FCBS 回复）。

## 疑点与缺陷

1. **5 点模式全部是死代码**：`m_PlatformCalibType` 只在构造中赋 9 点（288），全工程无其它赋值；所有 `ePlatformCalib5Point` 分支、`ExecuteCalibrateSingleCam(int)`、`(int,int)`、`XYSingleCam` 都走不到。`ExecuteCalibrateXSingleCam` 更是无任何调用者。
2. `ExecuteCalibrateXSingleCam`（8275–8314）公式错：用 dx1=m1−m0（实际位移 +Δx）却配平台差 −2Δx，得到 a11 = −2×真实比例；且 A 矩阵在 dy=0 时奇异会直接返回 FALSE。
3. `ExecuteCalibrateSingleCam(int,int)`（7812–7929）：`MarkdX[6]` 从未赋值即用作反转点（未初始化读）；旋转点取的是 XY 段槽 5，与 D 段无关；“保存 D 段 4 点”实际存的是槽 0–3。
4. `ExecuteCalibrateXYSingleCam`（6436–6451）：参数/结果不取模，直接 `new` 覆盖指针不 delete（泄漏）。
5. §6 只检查 `size()<11`，但随后 `at(m)` 读到 m=11（5954–5958）；若槽内恰 11 个会抛 `std::out_of_range`。
6. 生成器把任意平台的 `m_pPlatformParam` 强转 `CPlatformXYDInfo*`、把 `m_PlatformAxisPos` 强转 `CPlatformXYDAxisPos*`（1973、1984）。XY/X/Y/X1X2Y 等 Info 类各自独立继承 `CPlatformInfo`、字段布局不同（vsAlignToolDef.h:873–1293），读取 `m_nPlatformDCoordType / m_nPlatformDDriveType / m_dPlatformRotationLength / m_dAngle` 属越界未定义行为；能跑通依赖调用方总传 XYD 轴位/参数。复刻时按真实类型取字段。
7. 直线驱动 D− 一步不对称（见要点 3），而旋转中心计算按 −Δθ，θ0≠0 时会带入系统误差。
8. `m_bCalibrateChangeX/Y/DDirection` 只翻转标定指令、不翻转拟合用的平台差，相当于把 H 拟合到“反向”的平台系；对位输出端是否有对称处理需在对位分片核对，否则会出现方向相反。
9. `ExecuteCalibrateBoardEX`（5724）目标位传 `nBaseCamIndex = M/2`（常数），而非 n−M/2；`ExecuteFCBSCalibrateSingleCamEX` 越界判断用 `>` 而非 `>=`（9782、9787）。
10. `ResetAllMarkImagePosState(bState)` 无视参数恒置 FALSE（146–152）。
11. `SetCalibPlatformMoveSearchResult`（XYPD）组数不符时静默返回，旧结果保留；全局二维码 XYPD 版拾取/非拾取的 nMarkType 0/1 含义相反（4767–4864），易与普通版（不区分拾取）混淆。
12. 日志格式串多一个 `D: %.3f` 却只给 3 个实参（5962、7647），可变参越界读（只影响日志）。
13. 关联 4 点路径在 H 计算完成后又往 `vTargetMark / vObjectMark` push 点（9203–9227、9513–9537），无用代码。
14. 多处 `str.Format` 连写两次只记录第二条（6166–6168 等），基准像素坐标未入日志。
15. 注释“将 10 个位置压入”与实际 4 点不符（4039、4240、4442）。
