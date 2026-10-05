# process-vsXYDVisionAlign-03 对位主流程第 3/8 段：对象拍照族指令（FOBJ / FOBC / FTOC / FOBG / FGAP / FCNT）+ FCNO 尾段（vsXYDVisionAlign.cpp 第 19072–29416 行）

> 源文件：`VisionASM10/vsXYDVisionAlign.cpp`（UTF-8 BOM）。分给本分片的 19072–29416 已逐段读完（含两大段整段注释的旧代码 21164–21492、22513–23825）。19072 接上一分片 `OnSerialCameraAlignerTargetSearchExFCNO(int)` 的中途，29416 止于 `OnSerialCameraAlignerObjectSearchExFCNT(int, vector)` 的对象距离检查之后（目标设中心、回报在分片 04）。
> 下文行号**未写文件名的一律指 vsXYDVisionAlign.cpp**。为说明协议，少量引用了 `CommProtocolXYDFast.cpp`、`vsBaseVisionAlign.cpp` 等别的文件，均写全名。
> 本段没有对位计算本体（FAAL/FACO/FALG 在分片 01/04），只有「拍照 → 定位 → 把结果交给对位工具 → 回 PLC」这半程；「拍照后直接对位」只做了转发（`ExecuteAlignAfterFOBJAndFTGT` / `ExecuteAlignAfterFOBCAndFTGC`，在 43603 起，属别的分片）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcXYDVisionAlign::OnSerialCameraAlignerTargetSearchExFCNO(int)（尾段） | 18582–19270（本段 19072–19270） | FCNO 全部位置：单应映射、目标距离/角度检查、把对象设为图像中心，仅测试旗为真时回报 |
| vcXYDVisionAlign::OnSerialCameraAlignerTargetSearchExFCNO(std::vector&lt;int&gt;, int) | 19272–19957 | FCNO 指定位置集合：拍目标、候补、重试、手动、检查，对象=图像中心，回报 |
| vcXYDVisionAlign::ReportTargetSearchResultFCNO | 19959–20018 | FCNO 回报：PLC 写结果字 + 置触发位；字符串协议发一帧 |
| vcXYDVisionAlign::OnlineAlnObjectSearchExFOBJ | 20024–20237 | FOBJ 入口：位置码解码成位置集合，调用 OnSerial…FOBJ |
| vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchExFOBJ | 20240–20869 | FOBJ 本体：取轴位、延时、拍照、候补搜索、重试、手动、检查、可选拍完即对位 |
| `#if NDEBUG … #endif`（预处理块） | 20268–20278 | 只有 Release 才检查相机在采集（20250930 wm 为调试屏蔽） |
| vcXYDVisionAlign::ReportObjectSearchResult | 20871–20934 | FOBJ 回报 |
| vcXYDVisionAlign::SingleCameraAlignerObjectSearchExFOBJ | 20936–21162 | 单位置对象搜索（供基准拾取/虚拟对象/点胶路径等对话框调用），不回报 |
| （整段注释）旧版 SingleCameraAlignerObjectSearchExFOBJ(int) | 21164–21492 | 死代码，与上一函数几乎相同 |
| vcXYDVisionAlign::OnlineAlnObjectSearchCandidateExFOBC | 21496–21727 | FOBC 入口：位置码解码（比 FOBJ 多 21/22 两个码） |
| vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchCandidateExFOBC | 21729–22446 | FOBC 本体：读产品 ID、按起始候补号搜索、检查距离/角度、可选拍完即对位 |
| vcXYDVisionAlign::ReportObjectSearchResultFOBC | 22448–22511 | FOBC 回报（候补号+1 传入，但打包函数实际忽略） |
| （整段注释）旧版 OnlineAlnSearchCandidateExFTOC(int,int) | 22513–23825 | 死代码：10 位置/8 位置两种布局的对象+目标同拍旧表 |
| vcXYDVisionAlign::OnlineAlnSearchCandidateExFTOC | 23827–23952 | FTOC 入口：只支持 10 位置分离工位，按码段分发到“同拍”或“单拍” |
| vcXYDVisionAlign::OnlineAlnObjectSearchCandidateExFTOC | 23955–24680 | FTOC 码 50–149：对象单拍 / 目标单拍的组合表 |
| vcXYDVisionAlign::OnlineAlnTargetSearchCandidateExFTOC | 24683–25038 | FTOC 目标单拍旧表（调用点已注释，实际不可达） |
| vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchCandidateExFTOC | 25041–25790 | FTOC 本体：对象/目标混合一次 SearchMark，失败一律回报 |
| `#ifdef RELEASE … #endif`（预处理块） | 25070–25081 | 只有定义 RELEASE 宏时才检查相机在采集 |
| vcXYDVisionAlign::ReportObjectSearchResultFTOC | 25792–25856 | FTOC 回报：成功码 = 配置 `m_nFTOCRePlcSymbol`，失败 −1 |
| vcXYDVisionAlign::ReportObjectSearchResultFOBCALGOrACO | 25858–25957 | FOBC 拍完即对位的回报：轴位/偏移 + 结果码 |
| vcXYDVisionAlign::OnlineGetObjectImagePosFOBG | 25961–26065 | FOBG：不拍照，直接回读上次对象 Mark 的图像坐标 |
| vcXYDVisionAlign::ReportGetObjectImagePosFOBG | 26067–26149 | FOBG 回报：X/Y 写到平台移动寄存器 + 结果字 + 触发 |
| vcXYDVisionAlign::OnlineAlnSearchExFGAP | 26153–26189 | FGAP 入口（直接转单位置实现） |
| vcXYDVisionAlign::OnSingleCameraAlignerSearchExFGAP | 26191–26802 | FGAP：单位置对象搜索，回报 Mark 相对图像中心的像素偏移 |
| vcXYDVisionAlign::ReportSearchResultFGAP | 26804–26887 | FGAP 回报：dx/dy/d 写平台移动寄存器 + 结果字 + 触发 |
| vcXYDVisionAlign::OnlineAlnObjectSearchExFCNT | 26891–26965 | FCNT 入口：位置码解码 |
| vcXYDVisionAlign::OnSingleCameraAlignerObjectSearchExFCNT | 26967–27700 | FCNT 单位置：拍对象，把目标设为图像中心 |
| vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchExFCNT(int) | 27702–28658 | FCNT 全部位置；单相机两位置时第二个目标点放在图像右边缘 |
| vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchExFCNT(int, std::vector&lt;int&gt;)（前段） | 28660–29567（本段 28660–29416） | FCNT 指定位置集合：取轴、拍照、候补、对象距离检查（后半在分片 04） |
| 宏 OBJECTCANDIDATENUM / TARGETCANDIDATENUM（引用） | CBBInclude/vsAlignToolDef.h:24–25 | 对象/目标候补模板数，均为 5 |

## 工作原理

### 1. 指令与本段函数的对应、位置码约定

WorkThread（分片 01）把 PLC 参数先减一再传进来：FOBJ `OnlineAlnObjectSearchExFOBJ(P1-1)`（2776）、FOBC `(P1-1, P2-1)`（2966）、FCNT `(P1-1)`（3045）、FTOC `(P1-1, P2-1)`（3102）；**FOBG、FGAP 不减**（2988、3010）。下表的“码”指函数收到的 nPosIndex（= P1−1，FOBG/FGAP 除外）。

| 码 | FOBJ (20067–20232) | FOBC (21543–21721) | FCNT (26920–26961) |
|---|---|---|---|
| 0–3 | 单位置 {n} | 单位置 {n} | 单位置实现 OnSingle…FCNT |
| 4 | 全部 0..N−1 | 全部 0..N−1 | 全部实现 OnSerial…FCNT(int) |
| 11 | 前一半 0..N/2−1；若 `m_bEnableTargetAndObjectPositionVirtualMode` 且产品启用对象虚拟模式：模式 0→{0,1}、1→{2,3}、2→{0,2}、3→{1,3}，其他值 return FALSE（不报错不回复） | 同 FOBJ | 前一半（无虚拟模式） |
| 19 | 第一个四分之一 0..N/4−1，并置 `m_nCheckObjectDistanceIndex=19` | 同集合，但不置距离索引 | — |
| 20 | 第二个四分之一 N/4..N/2−1，置索引 20 | 同集合，不置索引 | — |
| 21 / 22 | — | {0,2} / {1,3} | — |
| ≥256 | 掩码 m = n−255 = P1−256，第 i 位为 1 则含位置 i（i < N） | 同 | 同 |
| 其他 | `eCmdParamIsError`，return FALSE（不回复） | 同 | **什么也不做**，直接返回上次的 `m_bObjectMarkSearchSucceed`（不回复） |

- FOBJ/FOBC 入口先 `SetDefaultObjectSearchMarkPos(TRUE)`（20052、21522；实现在 31602：分离工位把对象数组后一半填 (0,0,0)+OK、轴位清零，作为占位）；FCNT 还多一个 `SetDefaultTargetSearchMarkPos(TRUE)`（26917–26918）。
- 多标记点（`GetObjectMultiMarkMode()` 为 Mode1 或 Mode2）：FOBJ 先对 {0} 跑一次，**然后继续按码再跑一次**（20058–20073）；FOBC 只跑 {0} 就返回（21530–21541）。
- FOBJ 结束把 `m_nCheckObjectDistanceIndex` 复位为 0（20233）；WorkThread 之后把 `m_nManualObjectSearchIndex = P1-1`（2780）。

### 2. 所有拍照指令共用的执行骨架

每条拍照指令都按同一流水线走，差异见第 3–8 节：

1. **状态栏清空**，然后依次检查 `CheckSysParamIsSafe`（失败串 IDS_SB_PLATFORM_SET_PARAM_FAILED）、`CheckProductIsSafe`（IDS_SB_GET_CUR_PRODUCT_ALIGN_INFO_FAILED）、`CheckAllCameraIsGrabing`（IDS_SB_CAMERA_GRAB_FAILED）、`CheckObjectSearchToolValid`（IDS_SB_OBJECT_SEARCH_TOOL_INVALID）；位置集合为空 → `eCmdParamIsError`。
2. **曝光切换**（仅 `optionInfo.m_bEnableSearchShutter`）：每个位置配一个类型（对象 `eObjectSearchCameraExposure`，目标 `eTargetSearchCameraExposure`），调 `CameraExposureSetting(v, types[, 候补号])`（vsBaseVisionAlign.cpp:40151）。失败**只报错不中止**。
3. **取当前平台轴位**（XYD 三轴，CPlatformXYDAxisPos），决策表见下。
4. **写轴位槽**：对象 `SetObjectPlatformPos(axis, i)`，首轮或手动时再 `SetTempObjectPlatformAxisPos(i, axis)`；部分指令另写 `_MultiEx` 槽；目标侧写 `SetTargetPlatformPos` + `SetTempTargetPlatformAxisPos`。日志 IDS_DR_XYD_OBJECT_SEARCH_PLATFORM_POS（X,Y,D）。
5. **拍照延时**（见下表），然后隐藏旧结果图形。
6. **采图** `SnapSearchImage(v)`（vsBaseVisionAlign.cpp:35918）；失败 IDS_SB_GRAB_FAILED。
7. **设候补范围**：写 `m_vnObjectSearchStartPatIndex[i]` / `m_vnObjectSearchEndPatIndex[i]`（目标侧写 Target 版），再 `SearchMark(v, modes)`（vsBaseVisionAlign.cpp:39719）。
8. **失败重试**：`optionInfo.m_bSearchTimes` 为真时最多再试 `m_nSearchTimes` 次，每次**重新采图**再搜（FGAP/FCNT 单位置在重采前若启用延时 2 再 `Sleep(delay2)`）。
9. **手动选点**：仍失败且 `m_bManualAfObjSearchFail`（目标侧 `m_bManualAfTarSearchFail`）时，若 `m_bSetVisionManualSearchToPLC` 先 `SetPlcManualSearch(n, TRUE)` 通知 PLC 弹框，`ExcuteManualSearch(1=对象/0=目标, v)` 同步弹对话框（vsBaseVisionAlign.cpp:49243，对 OK=FALSE 的位置逐个 SendMessage），再 `SetPlcManualSearch(n, FALSE)`。手动成功即视为搜索成功。
10. **显示结果**、可选存 VDB（`m_DataRecord.m_bSaveVDBFile`）。
11. **把结果交给对位工具**：`SetObjectMarkSearchResults(m_mpObjectMarkImagePos)`（目标侧 `SetTargetMarkSearchResults`），并 `SaveObjectPosInfo / SaveTargetPosInfo(当前产品号)` 落盘。
12. **合理性检查**：对象距离 `CheckObjectDistance`、对象角度 `CheckObjectAngle`、两位置角度 `CheckObjectAngle_TwoPosition`、目标距离/角度（均在 vsXYDVisionAlignCheck.cpp）。
13. **回报 PLC**（第 9 节）。

**轴位来源决策表**（FOBJ 20343–20390；FOBC 21859–21904；FCNT 单/全/集合 27095–27142、27830–27877、28790–28837 同构；FTOC 无“同位”分支 25199–25221）：

| 条件（按顺序判断） | 轴位来源 |
|---|---|
| `!m_bAskStagePosEachMove && m_bAutoAlign && m_nAlignTime>1` | 复用 `m_CurPlatformAxisPos`（对位算出的当前位，不通信） |
| `m_bObjectPosSame` 且 (`m_bAskStagePosEachMove && auto && 次数>1`) | 通信读 PLC `CommuciateGetPlatformAxisAbsPos` |
| `m_bObjectPosSame` 其余情况 | 复制已缓存 `m_vpObjectPlatformAxisPos[首位置]`；槽为空 → 失败 |
| `m_bCmdParamAxisPosEanble`（指令里带了轴位）且 auto && 次数>1 | 通信读 PLC |
| `m_bCmdParamAxisPosEanble` 其余 | `CommParamGetPlatformAxisAbsPos`（取指令参数里的 XYD） |
| 否则 | 通信读 PLC |

- FOBJ 额外：`m_pPlatformInfo->m_bEnableCommCustomization` 为真时无条件改用 `CommuciateGetPlatformAxisAbsPos_LianDe`（20393–20396，联得定制）。
- **XY+D 平台角度不累加**：`ePlatformXYPD` 且 auto && 次数>1 时，把读到的 D 覆盖为缓存的对象轴位角度（FOBJ 20402–20417 用 `[v0]`；FOBC 21909–21931 分离工位且 `m_bTargetAngleMulAlignerXYPD` 时**保留**读数；FCNT 全部用 `[size/2−1]`（分离）或 `[size−1]` 27881–27896）。
- 失败一律 IDS_SB_GET_CUR_PLATFORM_POS_FAILED。
- FOBC 另把轴位抄进 `m_AlignerAxisInfo.m_vdAxis[0..2] = X, Y, D`（21991–21993）。

**拍照延时**（产品参数 `m_pAlignerParam`，单位 ms）：

| 指令 | 延时 |
|---|---|
| FCNO（目标） | `GetSearchDelayTime()`（19448） |
| FOBJ/FOBC/FGAP/FCNT | 自动对位中且 `GetEnableObjectSearchDelayTime2()`：第 1 次 `GetObjectSearchDelayTime()`，之后 `GetObjectSearchDelayTime2()`；否则一律延时 1（20504–20530 等） |
| FTOC | 只用对象延时 1（25292–25295） |
| SingleCameraAlignerObjectSearchExFOBJ | 不按产品延时；开快门切换时固定 `Sleep(200)`（21040） |

**候补模板范围**（OBJECTCANDIDATENUM = TARGETCANDIDATENUM = 5，CBBInclude/vsAlignToolDef.h:24–25）：

| 指令 | 规则 |
|---|---|
| FCNO、FOBJ、FCNT（全部/集合） | 先看系统开关 `m_bEnableSearchCindidate`：关 → [0,0]；开且产品候补关 → [0,0]；产品候补开且“成对同步” → j=0..4 依次把所有位置设成 [j,j] 搜一次，j>0 且该候补未启用（`GetAln…SearchCandidatePatEnable(j)`）跳过，成功即停；不同步 → 每位置 [0,4] 一次搜完。FOBJ 多标记点不走同步分支（20585） |
| FOBC | **不看系统开关**，只看产品开关；起始号 s：0≤P2−1<5 → s=P2−1；P2−1==9（即 P2=10）→ s=上次成功号 `m_vnObjectSearchSuccessPatIndex[位置]`（同步时取首位置）；其余 → 0。同步：j=s..4 逐个试；不同步：[s,4]（22097–22173） |
| FTOC | 对象、目标各自按 FOBC 的起始号规则设 [s,4]，**无同步分支**（25339–25410） |
| FGAP | P2 不减一：产品候补关时 P2 必须为 0，否则 IDS_WARNING_PROCESSING_POSNUMERROR 参数错；候补开时 1≤P2<5 → 只搜 [P2,P2]，否则 [0,0]（26490–26531） |
| FCNT 单位置 | 恒 [0,0]，无候补（27344–27345） |

### 3. FCNO 尾段（目标拍照，对象 = 图像中心）

- **全部位置版尾段（19072–19270）**：分离工位且 `m_bShowSepTargetPos` 时，用对位工具 `ConvertTarImgPosToObjImgPosUsingImageHomographyProject(Obj, idx, Tar)` 把目标图像坐标映射进对象相机图像，写回 `m_mpTargetMarkImagePos[idx − N/2]`（映射失败只报 eExecuteConvertTarImgPosToObjImgPosFailed，不中止）。搜索失败：IDS_SB_TARGET_SEARCH_FAILED。成功：`SetTargetMarkSearchResults` + `SaveTargetPosInfo`；`CheckTargetDistance` 失败 IDS_TARGET_LEN_OVERFLOW 并按需存 NG 图；`CheckTargetAngle` 失败 IDS_SB_TARGET_ANGLE_OVERFLOW。
- **对象 = 图像中心**：对每个拍照位置写 `m_mpObjectMarkImagePos[i] = (⌊W/2⌋, ⌊H/2⌋, 0)`、OK=TRUE（19206–19216、19892–19902；W/H 来自 `GetPosDisplay(i)->GetImageWidth/Height()`，返回 LONG，整数除法），再 `SetObjectMarkSearchResults`，首轮或手动时 `SaveObjectPosInfo`。效果：后续 FACO 计算出的位移把目标 Mark 移到相机视野中心。
- **集合版（19272–19957）**：与全部位置版同流程，差别：先检查的是**对象**搜索工具（报的却是“目标工具无效”串，19308–19316）；轴位只有“目标同位”（`m_bTargetPosSame` → 复制 `m_vpTargetPlatformAxisPos[v0]`）/指令参数/读 PLC 三档（19367–19390）；写 `SetTargetPlatformPos` + `SetTempTargetPlatformAxisPos`（19414–19415）；`vnAllPosIndex` 对每个 ≥N/2 的位置成对放入 (i−N/2, i) 供显示；手动选点用 `ExcuteManualSearch(0, v)`（19717）。
- 回报时机：集合版在采图失败、搜索失败、检查失败、成功处**无条件**回报（19523、19823、19845、19881、19954）；只有入口几项检查失败才看 `m_bTargetSearchTest`。全部位置版尾段只在测试旗为真时回报（19138、19160、19196、19267）。

### 4. FOBJ（对象拍照）

`OnSerialCameraAlignerObjectSearchExFOBJ`（20240–20869）在第 2 节骨架上的特殊处：

- 轴位写入后还有 `SetTempObjectPlatformAxisPos_MultiEx`（20442）；多标记点且首位置是 0 时，把同一轴位复制到位置 1..nSetPosNum−1（nSetPosNum = 位置数，分离工位取一半）（20451–20471）。
- 多标记点且最后一个位置是 0：隐藏/显示改用 `SetPosGuiInvisible_ObjectMultiMark` / `SetPosSearchResult_ObjectMultiMark`；显示模式 `m_nDisplayMode==1` 且位置数>1 时多采一次 `SnapSearchImage_ObjectMultiMark()`（20563–20566）。
- 手动选点仅在非多标记点时（20744）。
- 成功：`SetErrCodeProcTime(耗时)` + IDS_SB_OBJECT_SEARCH_SUCCEED；`SetObjectMarkSearchResults` + `SetTempObjectMarkSearchResults_MultiEx`；首轮/手动 `SaveObjectPosInfo`；记录日志 `MarkPos%d(%.2f,%.2f) (%.2f,%.2f)(%.2f,%.2f)`（主点 + 两个辅助点）。
- 对象距离检查只在 `!m_bExeObjectCheckModeWhenAlign` 时做（20825），失败 IDS_OBJECT_LEN_OVERFLOW；FOBJ **不做角度检查**。
- **拍完即对位**：`m_bEnableAlignAfterSearch && m_nAlignType != -1` → `return ExecuteAlignAfterFOBJAndFTGT(n, 1)`（20837–20840），由它调 `OnlineAlignExFACOAfterSearch(m_nOffsetIndex, …)` 并用 `ReportObjectSearchResultFOBJALGOrACO` 回轴位（43699 起）。`m_nAlignType` 由 WorkThread 按 P4 设：0<P4<100 → 补偿号 P4−1、绝对位（1）；P4>100 → 补偿号 P4−101、相对偏移（2）；其余 −1（参照 FTGT 1852–1867 的同款逻辑）。
- 失败分支照样把（带失败标志的）结果写入对位工具并 `SaveObjectPosInfo`（20851–20861）。

**SingleCameraAlignerObjectSearchExFOBJ（20936–21162）**：对话框用（DlgCalcuBenchPick.cpp:1169、DlgCalcuVirtualObject.cpp:1155、DlgCalcuVirtualObject4.cpp:319、DlgGluePathPlan.cpp:930，均传 comm=0），不回报。总是读 PLC 轴位；开快门 → `SwitchToObjectSearchShutter(n)` + `Sleep(200)` + 采图，否则在临界区把实时图 `m_vImageInput[n]` 拷到 `m_vImageSearch[n]`；直接 `ExecuteAlnObjectSearch(n, 0)`（候补 0），结果 `GetAlnObjectSearchResult(n,0)`。多标记点且 n==0：
- Mode1：位置 1 取第一个辅助点 `m_vdAuxiliaryPosX/Y/Angle[0]`（21078–21084）；
- Mode2：位置 1 = 主点沿角度方向平移 100 像素：(x + 100·cos θ, y + 100·sin θ)，θ 为结果角度（度）（21085–21093）。
- 失败把两处都写 (0,0,0)+FALSE，`eObjectSearchToolInvalid`。

### 5. FOBC（带起始候补号的对象拍照）

`OnSerialCameraAlignerObjectSearchCandidateExFOBC`（21729–22446）在 FOBJ 基础上：

- **读产品 ID**：`m_DataRecord.m_bImageName` 时 `CommunicateGetAlignProcessProductID(n, id)`（68574），失败只在状态栏写“产品ID读取失败”并记入 `m_strIDData`，**不中止**（21800–21826）。
- 曝光切换带候补号（21846）。
- 无 LianDe 覆盖；20240904 wm 去掉了多标记点重复采图（22083–22088）。
- 检查（22379–22412，均受 `!m_bExeObjectCheckModeWhenAlign` 控制）：距离仅在位置数>1 或多标记点时做；角度 `CheckObjectAngle` 仅位置数>1；位置数==2 再做 `CheckObjectAngle_TwoPosition`（注释“仅支持 2V2”），失败 IDS_SB_OBJECT_ANGLE_OVERFLOW。
- 拍完即对位走 `ExecuteAlignAfterFOBCAndFTGC(n, v, 1)`（22419），它在成功/失败时调 `ReportObjectSearchResultFOBCALGOrACO(n, b, −1, 轴位)`（43658/43662）。
- 普通成功 `ReportObjectSearchResultFOBC(n, TRUE, −1)`，失败用默认候补号 0。

### 6. FTOC（10 位置分离工位：对象/目标同拍或单拍）

入口 `OnlineAlnSearchCandidateExFTOC`（23827–23952）：要求分离工位（否则“系统配置参数错误”`eSysConfigError`），对象或目标启用多标记点即报 `eMultiMarkModeEnable`；先 `SetDefaultObjectSearchMarkPos(TRUE)` + `SetDefaultTargetSearchMarkPos(TRUE)`。只处理 `m_nPositionNum==10`：码 < 50 → `OnlineAlnObjectTargetSearchCandidateExFTOC`（15324，同拍表，分片 02），并置 `m_bCurrentReadId=true`（要读双 ID）；50 ≤ 码 < 150 → `OnlineAlnObjectSearchCandidateExFTOC`，`m_bCurrentReadId=false`；码 ≥150 或位置数≠10 → return FALSE **且不回复**。

相机布局（注释图 23962–23976）：对象 CH0–CH3 四角 + CH4 圆孔，目标 CH5–CH8 四角 + CH9 圆孔。产品参数 `GetAlignerWeight()`（圆孔权重）> 1e−6 时圆孔需单独拍，组合里不带 4/9。

**单拍码表**（码 = P1−1；括号为权重=0 时追加的圆孔相机）：

| 码 | 位置 | 码 | 位置 |
|---|---|---|---|
| 69 / 129 / 134 | 对象 0,1 (+4) | 135 | 对象 2,3,4 |
| 70 / 130 | 对象 2,3 (+4) | 136 | 对象 0,1,2,3,4 |
| 131 | 对象 0,2 (+4) | 137 | 对象 0,1,2,3（20251212 B7 新增） |
| 132 | 对象 1,3 (+4) | 104 | 目标 9 |
| 55 / 133 | 对象 4 | 119 | 目标 5,6 (+9) |
| — | — | 120 | 目标 7,8 (+9) |

其他码 → 参数错。注意注释（23917–23932）写的是 PLC 值（70/71/120/121/105），代码用 P1−1（69/70/119/120/104），只有“对象 4”注释写 55、代码也是 55（即 PLC 要发 56），与同拍表的 “5：对象4 目标9” 一样差一。

**本体 `OnSerialCameraAlignerObjectSearchCandidateExFTOC`（25041–25790）**：输入 vnPosIndex（对象在前、目标在后）、vnObjIndex、vnTarIndex、各位置的 SearchMode。

- 每个失败点**无条件**回报 `ReportObjectSearchResultFTOC(n, FALSE)`（不看测试旗）。
- `m_bImageName && m_bCurrentReadId` 时读双 ID `CommunicateGetAlignProcessProductDoubleID(n, 目标ID, 对象ID)`（68637），失败**直接 return FALSE 且不回复**（25137–25147）。
- 轴位同时写对象槽（含 `_MultiEx`）与目标槽（含 `SetTempTargetPlatformAxisPos_MultiEx`）（25246–25266）。
- 搜索前（20250306 wm）：若 `!m_bExeTargetCheckModeWhenAlign`，按本次包含的模式调用 `ResetMarkImgStatus(eTargetSearch / eObjectSearch)` 清掉上次拍照状态（25413–25423；实现在 vsXYDVisionAlign_Liande.cpp:865）。
- 一次 `SearchMark(vnPosIndex, 混合模式)`；重试同骨架。
- 手动（20251104 wm）：按 `m_mpObjectMarkImagePos.m_vbOK` / `m_mpTargetMarkImagePos.m_vbOK` 分别判断对象、目标是否全 OK，各自在开关打开时 `ExcuteManualSearch(1, 对象)` / `(0, 目标)`，最终成功 = 两者都成功（25532–25590）。
- VDB 用 `ExeSaveVDBFileResult(成功, 位置, 模式)` 分别存对象、目标，中间 `Sleep(10)`。
- 成功：对象结果写入 + `SaveObjectPosInfo`（首轮/手动），对象距离/角度检查（受 `m_bExeObjectCheckModeWhenAlign`）；目标结果写入 + `SetTempTargetMarkSearchResults_MultiEx` + `SaveTargetPosInfo`（无条件），目标距离/角度检查（受 `m_bExeTargetCheckModeWhenAlign`）；最后 `ReportObjectSearchResultFTOC(n, TRUE, −1)`。
- 失败：回报 FALSE 后仍把两边结果写入对位工具并保存。

### 7. FOBG（回读对象 Mark 图像坐标）

`OnlineGetObjectImagePosFOBG`（25961–26065）**不拍照**：位置 n（PLC 原值，0..N−1）越界即参数错；检查系统参数、产品、**目标**搜索工具有效；读 `m_mpObjectMarkImagePos[n]` 的 X、Y、D（上次对象搜索留下的值）；若 |X| > W 或 |Y| > H → `eObjectImageSizeWarn`（报“目标搜索失败”串）；成功回报 X、Y（D 不进寄存器）。

### 8. FGAP（对象 Mark 相对图像中心的像素偏移）

`OnSingleCameraAlignerSearchExFGAP`（26191–26802）：单位置，**不读轴位**。检查后切曝光（带 P2 候补号）、延时、按 `m_nShowMode` 隐藏图形（0：分离工位隐藏本位置对象和成对的目标显示，不分离隐藏本位置对象+目标；1：全部隐藏）、采图、按第 2 节 FGAP 规则搜索、重试、手动。失败报 IDS_SB_IN_CAM_PLATFORM_OBJECT_SEARCH_FAILED（带位置号+1）。成功后 `SetObjectMarkSearchResults`，`SaveObjectPosInfo` **只在 `optionInfo.m_bSaveAlignPos` 为真**时（26690–26694，与其他指令不同）。

输出公式（26732–26741）：
- c_x = ⌊W/2⌋，c_y = ⌊H/2⌋；
- dx = x − c_x，dy = y − c_y，d = 0（角度不回报）；
- |dx| > 2c_x 或 |dy| > 2c_y → `eObjectImageSizeWarn` 失败；否则回报 (dx, dy, 0)，单位像素。

### 9. 回报协议（本段各 Report 函数）

PLC 寄存器协议（`IsPlcProtocolType()`）都是“打包 → `CommunicateSendWriteRegStr` 写寄存器并校验应答 → 按规则 `SetVisionPlatformTrigger`（写视觉指令触发=1，42173）→ 打包翻译串 `PackSendTranslateInfo` 记日志”；字符串协议只打包一帧 `SendCommInfo`。结果字的取值来自 CommProtocolXYDFast.cpp（属通信分片，这里只摘与本段相关的）：

| 回报函数 | PLC 写入内容 | 结果字 | 置触发位 |
|---|---|---|---|
| ReportTargetSearchResultFCNO | 指令值 + 结果（CommProtocolXYDFast.cpp:21649） | 双字 0/−1；单字 1/2 | 总是 |
| ReportObjectSearchResult（FOBJ） | 带轴位模式：触发值+指令值+结果 三字一次写；否则 指令值+结果（21394） | 双字 0/−1；单字 1/2 | 仅 `!m_bReadWriteAxisPosWithCmd` |
| ReportObjectSearchResultFOBC | 同 FOBJ，传入 `候补号+1` 但打包函数**忽略**它（21928 注释掉了） | 双字 0/−1；单字 1/2 | 仅 `!m_bReadWriteAxisPosWithCmd` |
| ReportObjectSearchResultFTOC | 同上结构 | 双字：成功 = `m_nFTOCRePlcSymbol`（系统选项 0 或 1，缺省 0），失败 −1（21713） | 仅 `!m_bReadWriteAxisPosWithCmd` |
| ReportObjectSearchResultFOBCALGOrACO | 带轴位模式：`PackRePlcObjectSearchFOBC_ALG_ACO` 一次写轴位+结果；否则先 `PackRePlcAlignAfterSearchAxisPos` 写轴位再 `PackRePlcObjectSearchFOBC` 写结果 | 同 FOBC | 仅 `!m_bReadWriteAxisPosWithCmd` |
| ReportGetObjectImagePosFOBG | 先把 (X,Y) 写到 `RREG_PLATFORM_MOVE_POS_X` 起 2 个寄存器（按 X/Y 单位倍率，41410），再写指令值+结果（41471） | 双字 0/−1；单字 1/2 | 总是 |
| ReportSearchResultFGAP | 先把 (dx,dy,d) 写到 `RREG_PLATFORM_MOVE_POS_X` 起 3 个寄存器（X/Y/D 各自倍率，34760），再写指令值+结果（34860） | 双字 0/−1；单字 1/2 | 总是 |

顺序要点：**先写数据寄存器、再写结果字、最后置触发位**；任何一步写失败立即 return FALSE（不重试、不补发）。耗时记 “回复指令耗时”。

“仅测试旗为真才回报”的含义：`m_bObjectSearchTest` / `m_bTargetSearchTest` 由 WorkThread 在执行对应指令前置 TRUE、执行后清 FALSE（FOBJ 2610/2779、FOBC 2790/2969、FGAP 2999/3012、FCNT 3024/3048、FTOC 3059 起），所以 PLC 下发的指令都会回复；同一函数被自动对位流程内部调用时（旗为 FALSE）则不回复。

### 10. FCNT（对象拍照，目标 = 图像中心）

与 FCNO 镜像：拍对象，把**目标**设成图像中心，后续 FACO 会把对象 Mark 移到视野中心。

- **单位置（26967–27700）**：轴位缓存读 `m_vpObjectPlatformAxisPos[n]`（带越界检查）；分离工位时目标槽用 sep = n + N/2（越界 → IDS_POS_NUMBER_OUT_RANGE），`SetTargetPlatformPos(sep)` + `SetTempTargetPlatformAxisPos(sep)`，否则用 n；只搜候补 0；目标 = sep（或 n）相机的 (⌊W/2⌋, ⌊H/2⌋, 0)；**无距离/角度检查**；写入对象、目标结果，`SaveObjectPosInfo`（条件）+ `SaveTargetPosInfo`；成功回报。
- **全部位置（27702–28658）**：轴位“同位”要求缓存数组长度 == 位置数且 [0] 非空；对每个 j 同时写对象、目标两套轴位槽；候补规则同 FOBJ；搜索后 `CheckObjectDistance()` **无条件**检查（不看 CheckModeWhenAlign），失败存 NG 图后返回；目标点：
  - 位置数 == 2 且相机数 == 1（单相机两次拍）：位置 0 目标 = (⌊W/2⌋, ⌊H/2⌋)，位置 1 目标 = (W, ⌊H/2⌋)，即两目标水平相距 W/2 像素，用来给出角度基准（28512–28532）；
  - 其余：各位置目标 = 图像中心。
  - 分离且 `m_bShowSepTargetPos`：把 N/2..N−1 的目标映射进对象图像（28549–28601）。
- **集合版前段（28660–29416）**：入口检查失败回报的是 **FOBC** 的回报函数（28679、28688）；位置集合为空用 FCNT 回报 + IDS_WARNING_PROCESSING_POSNUMERROR；轴位/目标槽写法同单位置（分离用 sep）；延时不计时；候补同 FOBJ；对象距离检查失败存 NG 图。后续目标设中心与回报见分片 04。

### 11. 跨指令状态

| 状态 | 写入方（本段） | 读取方 / 用途 |
|---|---|---|
| `m_mpObjectMarkImagePos` / `m_mpTargetMarkImagePos`（每位置像素坐标 + OK） | 所有搜索；FCNO 写对象中心，FCNT 写目标中心 | `SetObject/TargetMarkSearchResults` 交给对位工具；FOBG 回读；FTOC 手动判断 |
| 对象轴位槽 `SetObjectPlatformPos` / `SetTempObjectPlatformAxisPos` / `_MultiEx` | FOBJ/FOBC/FCNT/FTOC | 对位计算用“拍照时的轴位”；`m_bObjectPosSame` 时下次直接复用 `m_vpObjectPlatformAxisPos` |
| 目标轴位槽 `SetTargetPlatformPos` / `SetTempTargetPlatformAxisPos` | FCNO、FCNT、FTOC | 同上 |
| `m_CurPlatformAxisPos` | （对位流程写） | 自动对位第 2 次起、不每次询问时直接当轴位 |
| `m_vnObject/TargetSearchStart/EndPatIndex[pos]` | 所有搜索 | SearchMark 的候补范围 |
| `m_vnObject/TargetSearchSuccessPatIndex[pos]` | SearchMark 内部 | FOBC/FTOC P2=10 时作为起始候补 |
| `m_bObjectMarkSearchSucceed` / `m_bTargetMarkSearchSucceed` | FOBJ/FOBC/FCNT/FTOC 入口 | FAAC 等“先拍了吗”判断；FCNT 两者同值 |
| `m_nCheckObjectDistanceIndex` | FOBJ 码 19/20 时设 19/20，结束清 0 | `CheckObjectDistance` 选择检查哪组距离 |
| `m_bCurrentReadId` | FTOC 入口 | FTOC 本体是否读双 ID |
| `m_AlignerAxisInfo.m_vdAxis[0..2]` | FOBC | 对位工具轴信息 |
| `m_nAlignType` / `m_nOffsetIndex` | WorkThread | 拍完即对位开关与补偿号 |
| `m_vSaveAlignerObject/TargetSearchImageFailIndex[pos]` | 距离检查失败存图 | NG 图循环编号，超过 `m_nSaveFailedImageNum` 归 0 |

### 12. 数据记录

- 过程日志 `m_strAlignProcessData`（开关 `m_DataRecord.m_bAlignerSearchPltfmInfo`）：轴位一行；搜索结果 `TargetSearch:` / `ObjectSearch:` 后接 `MarkPos%d(%.2f,%.2f) `，FOBJ/FCNO 集合版带两个辅助点。
- ID 日志 `m_strIDData`：“产品ID读取成功，总耗时%.01fms;对象ID：…”；FTOC 为“目标ID：…:对象ID：…”。
- NG 图（`m_bSaveNGImage`）存到 `m_strImageDataRecord\`：目标 `ImageTargetSearchFailed-CH%02d-%03d-Check.bmp`；FCNT 对象 `%04d-%02d-%02d-%02d-%02d-%02d-%03d-CH%02d-ImageObjectSearchFailed-Check.bmp`（GetLocalTime，含毫秒），`m_bDataRecordTime==FALSE` 时改为 `ImageObjectSearchFailed-CH%02d-%03d-Check.bmp`；编号自增，> `m_nSaveFailedImageNum` 归 0。
- 各步耗时 `SaveUseTimeStatic(1, "曝光切换耗时/获取轴位置耗时/延时拍照耗时/采集图像耗时/定位搜索耗时/保存VDB文件耗时/对象尺寸检查耗时/…")`。

## 接口与调用关系

**本段调用**：
- 搜索与采图：vsBaseVisionAlign.cpp `SnapSearchImage`(35918)、`SearchMark`(39719)、`CameraExposureSetting`(40151)、`ExcuteManualSearch`(49243)、`SetPosGuiInvisible_ObjectMultiMark`(54677)、`SetPosSearchResult_ObjectMultiMark`(54708)；`ExecuteAlnObjectSearch` / `GetAlnObjectSearchResult`（单位置 FOBJ）。
- 轴位与通信：`CommuciateGetPlatformAxisAbsPos`(39130)、`CommParamGetPlatformAxisAbsPos`、`CommuciateGetPlatformAxisAbsPos_LianDe`、`SetVisionPlatformTrigger`(42173)、`SetPlcManualSearch`(42199)、`CommunicateGetAlignProcessProductID`(68574)、`CommunicateGetAlignProcessProductDoubleID`(68637)、`CommunicateSendWriteRegStr`、`SendCommInfo`、`PackSendTranslateInfo`。
- 检查：vsXYDVisionAlignCheck.cpp `CheckTargetDistance`(14)、`CheckObjectDistance`(2338)、`CheckTargetAngle`(4631)、`CheckObjectAngle`(5478)、`CheckObjectAngle_TwoPosition`(6504)；`CheckAllCameraIsGrabing`(71362)。
- 对位工具：`SetObject/TargetMarkSearchResults`、`SetTemp…MarkSearchResults_MultiEx`、`m_pAlignerTool->ConvertTarImgPosToObjImgPosUsingImageHomographyProject`；拍完即对位 `ExecuteAlignAfterFOBJAndFTGT`(43699)、`ExecuteAlignAfterFOBCAndFTGC`(43603)。
- 其他：`SetDefaultObject/TargetSearchMarkPos`(31602/31379)、`ResetMarkImgStatus`（vsXYDVisionAlign_Liande.cpp:865）、`OnlineAlnObjectTargetSearchCandidateExFTOC`(15324)、协议打包 CommProtocolXYDFast.cpp `PackRePlc…`。

**谁调本段**：WorkThread 分发（2776 FOBJ、2966 FOBC、2988 FOBG、3010 FGAP、3045 FCNT、3102 FTOC）；`OnlineAlnTargetSearchExFCNO`(18016/18029/18048) 调两个 FCNO 实现；对话框 DlgCalcuBenchPick.cpp:1169 / DlgCalcuVirtualObject.cpp:1155 / DlgCalcuVirtualObject4.cpp:319 / DlgGluePathPlan.cpp:930 调 `SingleCameraAlignerObjectSearchExFOBJ`；`ExecuteAlignAfterFOBCAndFTGC`(43658/43662) 调 `ReportObjectSearchResultFOBCALGOrACO`。

## 复刻要点

1. **位置码表原样搬**：P1−1 解码；4=全部，11=前一半（FOBJ/FOBC 的虚拟模式 0–3 四种对）、19/20 四分之一、21/22（仅 FOBC）、≥256 掩码（掩码值 = PLC 值 − 256）；FGAP/FOBG 用 PLC 原值。FTOC 只认 10 位置工位，码表见第 6 节，包括差一的 55/5。
2. **候补规则按指令区分**（第 2 节表）：FOBC/FTOC 的“P2=10 → 上次成功候补”；FGAP 的 P2 不减一且只搜单个候补；FCNT 单位置只搜候补 0；FOBC 不看系统候补开关。
3. **轴位来源决策表**与 XY+D 平台“角度不累加”必须一致，否则自动对位多轮时补偿会叠加。FOBJ 的联得定制覆盖要保留成可选项。
4. **延时**：对象延时 1/2 只在自动对位第 2 轮起切换；FGAP/FCNT 单位置重试前额外 `Sleep(delay2)`；SingleCamera 版快门切换后固定 200 ms。
5. **图像中心**一律整数 ⌊W/2⌋、⌊H/2⌋；FCNT 单相机两位置的第二目标在 (W, ⌊H/2⌋)；FGAP 输出 dx = x − ⌊W/2⌋、dy = y − ⌊H/2⌋、d=0，越界阈值是 W、H（不是 W/2）。
6. **多标记点 Mode2** 的虚拟第二点 = 主点 + 100 像素·(cos θ, sin θ)，θ 为度数结果角。
7. **回报字值**：双字协议成功 0、失败 −1（FTOC 成功值取配置 `m_nFTOCRePlcSymbol`）；单字协议成功 1、失败 2。FOBC 回报里的候补号不进寄存器。写顺序：数据寄存器 → 结果字 → 触发位；`m_bReadWriteAxisPosWithCmd` 时 FOBJ/FOBC/FTOC 不单独置触发（三字一次写里已含触发值），FCNO/FOBG/FGAP 总是置触发。
8. **何时回复**：PLC 发来的指令都要回复成功或失败；但原版有多处“不回复即返回”（见下节），Quartz 若想与现场 PLC 程序兼容，需判断现场是否依赖超时；建议对这些路径补发失败回复，并作为可配置的偏离。
9. **失败也写结果**：FOBJ/FOBC/FTOC 失败时仍把带失败标志的 Mark 结果交给对位工具并落盘，下一条 FACO 会因此判失败而不是用旧值。
10. **检查开关**：`m_bExeObjectCheckModeWhenAlign` / `m_bExeTargetCheckModeWhenAlign` 为真时拍照阶段不做距离/角度检查（留到对位时做）；FCNT 全部位置版的距离检查不受开关控制。
11. **手动选点**期间可选通知 PLC（弹框=TRUE、关框=FALSE 两次写），手动成功按成功回报。

## 疑点与缺陷

1. **FOBG 成功回报漏传 comm 号**（26052）：`ReportGetObjectImagePosFOBG(TRUE, x, y, d)` 实际变成 comm=1、bResult=(x≠0)、X=y、Y=d。双口工位会回到另一口，单口工位 `m_CommObj[1]` 可能未初始化；数值也错位。复刻时按本意 (n, TRUE, x, y, d) 实现，并记为与原版的已知偏差。
2. **FCNT 码非法不回复**（26920–26961 无 else）：返回陈旧的 `m_bObjectMarkSearchSucceed`，PLC 只能等超时。FOBJ/FOBC 的虚拟模式非法、产品为空也是 return FALSE 不回复（FOBJ 产品为空只设 `eProductDataIsNull` 20096–20100；虚拟模式非法 20144–20147；FOBC 21571–21574、21618–21621 连错误码都不设）；各入口的 `eCmdParamIsError` 分支同样不回复（20225–20232、21714–21721）。
3. **FTOC 不回复的路径**：入口非分离/多标记点/位置数≠10/码≥150（23849–23947）；读双 ID 失败直接 return（25137–25147）。
4. **FOBC 角度检查第二子句误用距离函数**（22392–22393）：多标记点时应检查角度却再查一次 `CheckObjectDistance`。
5. **FCNT 集合版入口检查失败用了 FOBC 的回报函数**（28679、28688），PLC 收到的是 FOBC 的指令值。
6. **FCNT 单位置分离工位的单应映射用错索引**（27517–27551）：`vnHomoPosIndex={n}`（对象号），而目标中心写在 sep=n+N/2；映射后写回 `n − N/2`（负数下标）。`vnAllPosIndex` 仅在 n ≥ N/2 时有内容，分离时界面不显示目标。
7. **FCNT 集合版 `vnAllPosIndex` 循环**（29009–29019）：按 j 循环 N 次却判断的是上一个循环留下的 nPosIndex，重复压入同一对。
8. **FCNO 集合版检查对象工具、报目标工具无效**（19308–19316）。
9. **FOBJ 多标记点重复搜索位置 0**（20058–20073）：先搜 {0}，再按码搜（码 0 或 4 时又搜一次）。
10. **FTOC 位置码注释与代码差一**：“对象 4”码 55/133、同拍“5”码（15710 `33 || 5`），按 P1−1 约定 PLC 实际要发 56/6；其余注释（70/71/105/120/121）与代码一致。
11. **`ResetMarkImgStatus(eObjectSearch)` 也受目标检查开关控制**（25420），疑为复制粘贴。
12. **SingleCameraAlignerObjectSearchExFOBJ 状态栏写“标定中，请稍候”**（20953–20956），文案与用途不符。
13. **FOBG 检查的是目标搜索工具**（26016），读取的却是对象坐标；越界报“目标搜索失败”。
14. **检查宏不一致**：FOBJ 用 `#if NDEBUG`（20268），FTOC 用 `#ifdef RELEASE`（25070），若工程没定义 RELEASE，FTOC 永远不检查相机采集状态。
15. **OnlineAlnTargetSearchCandidateExFTOC（24683–25038）不可达**：唯一调用在 23911–23915 被注释。两段整段注释的旧函数（21164–21492、22513–23825）也是死代码。
16. **FTOC 入口前两项检查失败用 FOBC 的回报函数**（23831、23841，且只在测试旗为真时），PLC 收到的是 FOBC 指令值；其后的“非分离/多标记点”失败则不回复。
17. **魔数**：100 像素（多标记点 Mode2）、200 ms（快门切换后）、10 ms（两次 VDB 之间）、1e−6（圆孔权重阈值）、候补号 9（“上次成功”）、码 50/150（FTOC 分段）。
