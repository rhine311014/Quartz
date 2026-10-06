# process-vsXYDVisionAlign-04 对位主流程（各 PLC 指令执行体）第 4/8 段（行 29417–38660）

> 范围：`VisionASM10/vsXYDVisionAlign.cpp` 第 29417–38660 行，已逐行读完。下文行号**未注明文件的一律指该文件**；引用别的文件时写全名。
> 本段主体：FCNT 尾部与回报、FVPC、FGTW / FGTP（目标拍照取坐标）、FACO（对位计算并下发）、FACOAfterSearch（FOBC/FTGC、FOBJ/FTGT 拍完直接对位用）、FAFO/FGTP/FGTW 三个回报函数、标定关联搜索（FCBP 第 0/1 步、FTGT 对话框版、标定板、二维码）、基准拾取（FDRS/FDRP）、虚拟对象搜索 FVOJ，以及对位工具初始化、工作线程、按产品切相机曝光等基础设施。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchExFCNT(int, std::vector&lt;int&gt;) | 28660–29567（本段只含 29417–29567 尾部） | FCNT：对象拍照后把目标设为图像中心，存位置、写日志，测试模式下回报 |
| vcXYDVisionAlign::ReportObjectSearchResultFCNT | 29569–29630 | FCNT 结果回报（PLC 寄存器三段式 / 字符串协议一帧） |
| vcXYDVisionAlign::OnlineBendInsSpeciFBIS（**整段注释，死代码**） | 29638–29977 | 折弯贴合后检测 FBIS，已废弃 |
| vcXYDVisionAlign::ReportBendInsSpeciFBIS（**整段注释，死代码**） | 29979–30033 | FBIS 回报，已废弃 |
| vcXYDVisionAlign::OnlineSetPositionVirtualIndex | 30035–30227 | FVPC：切换对象/目标"虚拟点"模式，并经 PLC 读产品长宽 |
| vcXYDVisionAlign::SetSystemOptionConfig | 30230–30248 | 保存系统选项指针，并同步给两个通信口的协议对象 |
| vcXYDVisionAlign::SetProductCameraShutter | 30250–30558 | 按产品 Camera.xml 设置各相机的曝光、增益、触发，并回写平台配置 |
| vcXYDVisionAlign::InitAlignTool() | 30560–30580 | 用当前产品号初始化对位工具 |
| vcXYDVisionAlign::InitAlignTool(int) | 30585–30780 | 新建 vcXYDAlignTool，灌入平台、标定、产品参数；清空并重新载入拍照状态 |
| vcXYDVisionAlign::CreateWorkThread | 30782–30981 | 创建通信、CIM、手动搜索、搜索、存图、VDB、曝光、清理目录等线程 |
| vcXYDVisionAlign::SuspendWorkThread | 30983–31007 | 挂起工作线程后把触发相机切回连续采集 |
| vcXYDVisionAlign::ResumeWorkThread | 31010–31033 | 恢复各相机原触发模式后再恢复线程 |
| vcXYDVisionAlign::ReportCalTargetFixOffsetFAFO(6 参) | 31035–31122 | FAFO 结果回报（位置、平台坐标、轴位、标定板坐标） |
| vcXYDVisionAlign::ReportGetTargetImagePosFGTP | 31124–31234 | FGTP 回报：目标图像坐标 + 轴位 |
| vcXYDVisionAlign::ReportGetTargetPlatformPosFGTW | 31236–31345 | FGTW 回报：目标平台坐标 + 轴位 |
| vcXYDVisionAlign::GetObjectMarkImagePos | 31355–31358 | 取对象 Mark 图像坐标集合 |
| vcXYDVisionAlign::GetTargetMarkImagePos | 31368–31371 | 取目标 Mark 图像坐标集合 |
| vcXYDVisionAlign::GetVirtualObjectMarkImagePos | 31373–31376 | 取虚拟对象 Mark 图像坐标集合 |
| vcXYDVisionAlign::SetDefaultTargetSearchMarkPos | 31379–31433 | 分离相机：把目标数组中不归目标相机的那一半填默认值 |
| vcXYDVisionAlign::SetDefaultCrossBenchTargetSearchMarkPos | 31437–31525 | 图像中心十字基准目标搜索（居中对位 / 焊接） |
| vcXYDVisionAlign::IsObjectMarksZeroAngle | 31527–31563 | 单相机两位置：对象两点连线是否接近水平（≤45°） |
| vcXYDVisionAlign::IsTargetMarksZeroAngle | 31564–31598 | 同上，针对目标 |
| vcXYDVisionAlign::SetDefaultObjectSearchMarkPos | 31602–31626 | 分离相机：把对象数组的上半（目标相机位）填默认值 |
| vcXYDVisionAlign::SetDefaultVirtualObjectSearchMarkPos | 31629–31653 | 分离相机：把虚拟对象数组的上半填默认值 |
| vcXYDVisionAlign::SingleCameraCalibAlignerTargetSearchExFTGT | 31657–32623 | 标定关联：单位置、单移动步的关联模板搜索（对话框调用） |
| vcXYDVisionAlign::OnlineAlnSearchExFGTW | 32625–32676 | FGTW：位置码转位置列表 |
| vcXYDVisionAlign::OnSerialCameraAlignerSearchExFGTW | 32678–33430 | FGTW 主体：读轴→延时→拍照→候选搜索→检查→回报平台坐标 |
| vcXYDVisionAlign::OnlineAlignExFACOAfterSearch | 33433–34095 | 搜索后直接对位（不回报），供 FOBC/FTGC、FOBJ/FTGT 组合指令用 |
| vcXYDVisionAlign::OnlineAlignExFACO | 34097–35142 | FACO：检查→在线补偿→对位计算→超限/精度判定→回报→清拍照状态→写 CSV |
| vcXYDVisionAlign::OnlineAlnSearchExFGTP | 35144–35193 | FGTP：位置码转位置列表 |
| vcXYDVisionAlign::OnSerialCameraAlignerSearchExFGTP | 35195–35854 | FGTP 主体：同 FGTW，但回报图像坐标、不做尺寸角度检查 |
| vcXYDVisionAlign::SerialCameraCalibAlignerTargetSearch | 35856–35900 | FCBP 第 0 步：隐藏图形后按模式分派到普通 / 二维码关联搜索 |
| vcXYDVisionAlign::SingleCameraCalibAlignerTargetSearchEx(int)（**整段注释，死代码**） | 35902–35997 | 旧版两步关联搜索 |
| vcXYDVisionAlign::SerialCameraCalibAlignerTargetSearchEx | 35999–36353 | 多位置自动关联搜索（逐位置 SearchMark） |
| vcXYDVisionAlign::SingleCameraCalibDmCodeSearch | 36356–36752 | 对话框：单位置二维码标定搜索（对象侧 / 目标侧） |
| vcXYDVisionAlign::SingleCameraCalibAlignerTargetSearchExDmCode | 36754–37145 | 对话框：单位置二维码关联搜索（带读轴） |
| vcXYDVisionAlign::SerialCameraCalibAlignerTargetSearchExDmCode | 37147–37417 | FCBP 第 0 步二维码版：多位置一次 SearchMark |
| vcXYDVisionAlign::SingleCameraCalibBoardSearch | 37419–37870 | 对话框：标定板搜索（对象侧标定工具 / 目标侧关联工具） |
| vcXYDVisionAlign::GetCalibMarkImagPos | 37872–37875 | 取各移动步的标定 Mark 图像坐标集合 |
| vcXYDVisionAlign::GetCalibAlignerTargetPlatformAxisPos | 37877–38039 | FCBP 第 1 步：读轴位存为关联基准轴位 |
| vcXYDVisionAlign::GetCalibAlignerBenchPickPlatformAxisPos | 38041–38187 | FDRS/FDRP：读拾取基准轴位 |
| vcXYDVisionAlign::ExecuteBenchMarkPick | 38190–38277 | 计算基准拾取信息并写入产品 |
| vcXYDVisionAlign::SearchPlatfromAxisIsSamePick | 38279–38287 | 两个对象位置拍照时轴位是否相同（-1/0/1） |
| vcXYDVisionAlign::SaveBenchMarkPick | 38290–38352 | 保存基准拾取信息，可选把拾取平台坐标写回标定数据 |
| vcXYDVisionAlign::SingleCameraAlignerVirtualObjectSearchExFVOJ | 38360–38662（本段到 38660） | 虚拟对象 Mark 搜索（对话框调用） |

本段无宏、无全局表、无结构体定义；只有一处条件编译 `#ifdef RELEASE`（34238–34248）。

## 工作原理

### 1. 各指令共用的骨架

**1.1 前置检查（顺序固定）**：`CheckSysParamIsSafe` → `CheckProductIsSafe` → `CheckAllCameraIsGrabing` → `Check{Object|Target}SearchToolValid`。任一项失败：若该指令要回报就先回报 FALSE，再 `SetErrCodeProc(语言串) + ShowErrInfo()`，返回 FALSE（例：32689–32727、34218–34261）。

**1.2 "测试标志"决定是否回报**：FGTW/FGTP/FCNT 内部的回报都包在 `if (m_bTargetSearchTest)` / `if (m_bObjectSearchTest)` 里（32632、33403、35843、29565）。工作线程收到 FGTW/FGTP 时先置标志为 TRUE，执行完再清零（4829/4974、5071/5205）；组合指令内部调用这些函数时标志为 FALSE，所以**不重复回报**。复刻时要做成"独立指令才回报"。

**1.3 PLC 回报三段式**（ReportObjectSearchResultFCNT 29576–29609；FAFO 31049–31104；FGTP 31151–31215；FGTW 31262–31326）：
1. 结果为真才写**数据寄存器**（`PackRePlc...Pos`：位置号、坐标、轴位等）；
2. 写**结果寄存器**（`PackRePlc...(strSend, bResult)`）；
3. `SetVisionPlatformTrigger` 置**视觉触发位**（告诉 PLC 结果已就绪）；
4. 再按字符串协议格式打一份"翻译日志"（`PackSendTranslateInfo`，只记日志）。

每步都经 `CommunicateSendWriteRegStr` 发出并校验 PLC 应答，失败即返回 FALSE（不再置触发位）。**非 PLC（字符串）协议**只打一帧 `PackRe...` 再 `SendCommInfo`。最后记"回复指令耗时"。只有 FCNT 失败时设了错误码（`eCommProRegPackWriteErr` / `eCommPackSendDataErr` / `eCommSendDataErr`，29586/29616/29623），其余回报函数失败时不设错误码。

**1.4 轴位来源三选一**（FGTW 32784–32809；FGTP 35309–35334）：
- `optionInfo.m_bTargetPosSame`：不读 PLC，直接复用上次存在 `m_vpTargetPlatformAxisPos[vnPosIndex[0]]` 的轴位（为空则算失败）；
- `m_bCmdParamAxisPosEanble`（工作线程在 `m_bReadWriteAxisPosWithCmd` 为真、或字符串协议带足参数时置位，取指令参数 P3/P4/P5 作 X/Y/D，4955–4961、5137–5143）：`CommParamGetPlatformAxisAbsPos`；
- 否则 `CommuciateGetPlatformAxisAbsPos`（向 PLC 读轴位寄存器，39130 定义）。
联得定制（`m_bEnableCommCustomization`）的部分标定函数改走 `CommuciateGetPlatformAxisAbsPos_LianDe`（36894、38122）。

**1.5 候选模板搜索策略**（FGTW 32947–33025，FGTP 35472–35550 相同；`TARGETCANDIDATENUM = 5`，见 CBBInclude/vsAlignToolDef.h:24）。`nStartPatIndex` 来自指令 P2−1（4834）：
- 产品没开"目标候选"：每个位置的模板区间都设成 [0,0]，调用一次 `SearchMark(vnPos, eTargetSearch)`；
- 开了候选并且"同步"：起始模板 s = nStartPatIndex（若在 [0,5) 内）；若等于 9 则取 `m_vnTargetSearchSuccessPatIndex[vnPos[0]]`（上次成功的模板）；其余情况取 0。然后从 j=s 到 4 依次尝试，j>0 且该候选模板未启用就跳过；每次把**所有位置**的区间设成 [j,j] 再 SearchMark，成功即停；
- 开了候选但"不同步"：每个位置各自算起点（9 时用该位置自己上次成功的模板），区间设成 [s,4]，只调用一次 SearchMark，由它在各位置内部逐个尝试。

**1.6 重拍重试与手动兜底**：首次失败且 `m_bSearchTimes` 为真，就再"拍照 + 按 1.5 搜索"，最多 `m_nSearchTimes` 轮，成功即停（33027–33134）。仍失败且 `m_bManualAfTarSearchFail` 为真：若 `m_bSetVisionManualSearchToPLC`，先 `SetPlcManualSearch(nComm, TRUE)` 通知 PLC 弹出了手动框，然后 `ExcuteManualSearch(0, vnPos)`，结束后再写 FALSE（33146–33165）。

**1.7 目标、对象相机分离时的单应映射（只为显示）**：`m_bTargetObjectCamSeparate && m_bShowSepTargetPos` 时，对每个搜索成功的目标位置 p，用 `m_pAlignerTool->ConvertTarImgPosToObjImgPosUsingImageHomographyProject` 把目标图像坐标映射成对象图像坐标，写到目标数组下标 `p − PosNum/2`（33171–33202）。映射失败只报错不返回，仍写入一个默认构造的坐标。数组约定：**对象相机占下半 [0, N/2)，目标相机占上半 [N/2, N)**。

**1.8 存图命名**（31977–31999 等多处）：目录为 `m_strDataRecord\AlignTool`。失败图名为 `YYYY-MM-DD-hh-mm-ss-mmm-CH%02d-ImageCalibTargetSearchFailed.bmp`；若 `m_bDataRecordTime` 为假，改用循环编号 `ImageCalibTargetSearchFailed-CH%02d-%03d.bmp`，编号超过 `m_nSaveFailedImageNum` 就归零。全量存图（`m_bSaveAllImage`）用 `ImageCalibTargetSearch`，规则相同（32598–32619）。

### 2. FGTW / FGTP：拍目标并取回坐标

**位置码**（P1−1，4833）：

| nPosIndex | FGTW（32650–32671） | FGTP（35169–35186） |
|---|---|---|
| 0–3 | {n} | **不处理 → 列表为空 → 参数错误** |
| 4 | 全部 [0, N) | 全部 [0, N) |
| 11 | 上半 [N/2, N) | 上半 [N/2, N) |
| 14–17 | {n−10}，即位置 4–7 | {n−10} |
| 其他 | 列表为空 → `eCmdParamIsError` | 列表为空 → `eCmdParamIsError`（提示语为 IDS_SB_CMD_PARAM_ERROR） |

**FGTW 步骤**（32678–33430）：
1. 四项前置检查；FGTW 多查一项 `CheckTargetSearchToolValid`（32719），FGTP 不查。
2. 若 `m_bEnableSearchShutter`：`CameraExposureSetting(vnPos, 全部 eTargetSearchCameraExposure, nStartPatIndex)`；失败只报错，**继续执行**（32757–32780）。
3. 按 1.4 取一次轴位，**所有位置写同一个轴位**：`SetTargetPlatformPos` / `SetTempTargetPlatformAxisPos` / `..._MultiEx` / `SetTempMutiTargetPlatformPos`（32836–32848）；若开了数据记录，再写一条轴位日志。
4. `Sleep(产品参数 GetSearchDelayTime())`，单位毫秒（32872–32873），即"读轴后等多久再拍"。
5. 隐藏相关位置的图形（分离相机时连同对应的对象下标一起隐藏），然后 `SnapSearchImage(vnPos)`（32929）。
6. 按 1.5 搜索，按 1.6 重试 / 手动兜底；再按 1.7 映射；开了 VDB 就 `ExeSaveVDBFile`。
7. 失败：回报 FALSE，返回。成功：`SetTargetMarkSearchResults`、`SetTempTargetMarkSearchResults_MultiEx`；若开多目标，存进 `m_vMutiTargetMarkImagePos[m_nMutiTargetCurIndex]` 并置 OK（33277–33284）。
8. 若一次搜齐了全部目标位置（分离相机为 N/2 个，否则为 N 个），再做 `CheckTargetDistance` 和 `CheckTargetAngle`，任一失败就回报 FALSE（33287–33328）。
9. `SaveTargetPosInfo`（持久化），写 `TargetSearch: MarkPos%d(%.2f,%.2f)` 日志。
10. `mpTargetMarkPos = m_pAlignerTool->GetTargetMarkPlatformPosForCheck()`，要求每个请求位置的 `GetIsMarkPlatformPosOK` 都为真；回报内容为 vCoordPos[i] = 该位置的 **Mark 平台坐标**，vAxis[i] = `m_vpTargetPlatformAxisPos[pos]`。全真则回报 TRUE；否则 `eGetIsMarkPlatformPosError` 并回报 FALSE（33366–33428）。

**FGTP**（35195–35854）与 FGTW 的差别：不查目标工具有效性；没有第 8 步的尺寸 / 角度检查；回报的是**图像坐标**，`vImagePos[i] = m_mpTargetMarkImagePos.GetMarkImagePos(pos)`（35840）。函数返回值都写入 `m_bTargetMarkSearchSucceed`（32673、35190）。

### 3. FACO：对位计算并下发（34097–35142）

**状态输入**：
- 先设扩展产品号 `SetAlignExProductIndex(nExProductIndex)`，把 MultiEx 缓存的对象 / 目标信息灌进对位工具（34110–34112）。
- **虚拟点模式**（总开关 `GetEnablePositionVirtualMode`，加上产品里对象 / 目标各自的开关）下，只检查"实拍"的那两个位置是否 OK：
  - 对象：模式 0→{0,1}，1→{2,3}，2→{0,2}，3→{1,3}；
  - 目标：模式 0→{4,5}，1→{6,7}，2→{4,6}，3→{5,7}。
  其余情况用 `IsAllMarkImagePosOK()`（34126–34192）。注意 FACO 是**按逐位置的 OK 标志重新计算**成功与否的，不沿用全局标志。
- 开多目标时，用 `m_vMutiTargetMarkImagePos[cur]` 和 `m_vpMutiTargetPlatformAxisPos[cur][i]` 覆盖当前目标（34199–34214）。

**步骤**：
1. 前置检查失败时回报 `ReportAlignResultFACO(nComm, (0,0,0), FALSE)`。**取像检查只在定义了 `RELEASE` 宏时才编译**（34238–34248）。
2. 进入临界区 `m_csAlignerOffset`：产品参数和对位工具参数同时设置 `CurAlignerOffsetIndex = nOffsetIndex`、`BenchOffsetIndex = nBenchOffsetIndex`、`TarFixOffsetIndex`，以及 `AlignPosSet`（自选点方式）（34266–34287）。
3. **异地目标模式** `m_nTarInfoCommModeInDiffPC`（34289–34397）：
   - **2**：经 PLC 读"目标图像坐标 + 轴位"（`CommuciateGetTargetImagePos`）。位置号必须落在 [N/2, N)，否则报 `eCmdParamIsError`。写入目标轴位和目标图像坐标，并 `SetIsReadTargetPlatformPos(FALSE)`；
   - **1**：经 PLC 读"目标平台坐标 + 轴位"（`CommuciateGetTargetPlatformPos`）。先把对位工具里目标平台坐标的**所有 OK 标志置 TRUE**，再写入读到的各位置，`SetTargetMarkPlatformPos`，并 `SetIsReadTargetPlatformPos(TRUE)`（让对位工具直接使用平台坐标）；
   - **0**：本机目标。除非正在做"固定目标标定验证"或"尺寸验证"（`m_bIsExecuteFixTargetCheck` / `m_bIsExecuteSizeCheck`），否则要求 `m_bTargetMarkSearchSucceed`，不满足报 `eTargetSearchErr`。
4. 对象必须 OK（同样的两种验证模式除外），否则报 `eObjectSearchErr`。
5. 不在"固定目标验证"时依次检查：`CheckObjectDistance`、`CheckObjectAngle`、`CheckObjectAngle_TwoPosition`、`CheckTargetDistance`、`CheckTargetAngle`；N==2 时再查 `CheckTargetAngle_TwoPosition`（34413–34476）。任一失败回报 FALSE。
6. **分区域补偿**（`GetAlignOffsetByArea().m_bEnable`，客户定制）：仅在**不分离、N==2** 时取中点 p = ((x0+x1)/2, (y0+y1)/2)（图像像素）。m_nSearchType=0 用对象两 Mark，=1 用目标两 Mark。`nOffsetIndex = GUI.GetAlignOffsetByArea(p)`（VisionAlignGui.cpp:2371），随后**补偿号和基准补偿号都改成这个 nOffsetIndex**（34480–34515）。
7. **图像中心十字基准**（`m_bEnableAlignBenchCenter`）：`SetDefaultCrossBenchTargetSearchMarkPos(TRUE)`，用十字基准作目标并 `SetInnerAlignBench(TRUE)` 跑一次 `ExecuteAlign`。取 `benchAxis = GetAlignPlatformMovementResults()`、`cpBenchOffset = GetAlignPlatformPosOffset()`，再恢复真实目标（34526–34560）。
8. 准备 CSV（第 6 节）：首次建文件时写表头，失败则用 **`ReportAlignResultFACO_LianDe`** 回报 FALSE（34681）。
9. **在线补偿** `CalculateOffsetOnline(nComm)`（vsBaseOnlineOffset.cpp:113）。注释说明：放在各项检查之后、对位计算之前，是为了防止多次触发 FACO 时重复补偿（34700–34703）。
10. `ExecuteAlign()`，失败回报 FALSE，错误信息为"对位失败"（34706）。
11. **目标补偿量与符号**：令 dX = `GetAlnTargetOffsetX()`、dY = `GetAlnTargetOffsetY()`；若平台 X（或 Y）坐标类型为 `eDirectNegative`，对应分量取负（34721–34727）。启用目标补偿时：
    - 产品偏差 P = `GetAlignProductOffset()` + (dX, dY, 0)，写入 `dX/dY/dDOffset`；
    - 平台偏差 C = `GetAlignPlatformOffset()` + (dX, dY, 0)，写入 `dX/dY/dDMove`，`nTimes = 1`；
    - 下发量 O = `GetAlignPlatformPosOffset()` + (dX, dY, 0)，并调用 `AddLastTargetOffsetForAln(movementAxis)`（34806–34817）。
12. **超限判定** `IsAxisMoveOverRun(C)`（vsBaseVisionAlign.cpp:52180）：`m_nMoveLimitJudgeMode == 1` 时换算成 UVW 再判（`ConvertXYD2UvwrAndJudge`）；否则判 C.x > MaxX、C.y > MaxY、C.d > MaxD，或低于各自下限（`m_dAxisMoveMax*_LowerLimit`），满足任一即超限，并设 `ePlatformMoveOverFlow`。超限时回报 `ReportAlignResultFACO(O', FALSE, 移动后轴位)`，其中 O' **没有做符号翻转**（34755–34775）。
13. **一次对位精度**（`m_bOneAlignPrecision`）：若 `IsAlignPrecisionFinished()` 为假，则 `bResult = false`，回报 `ReportAlignResultFACOOver(nComm, O, TRUE, 1, 移动轴位, cpBenchOffset, &benchAxis, &cUVW)`（即"成功但需再走一次"），提示 IDS_SB_ALIGN_SUCCEED_NEEDMOVE，CSV 记为 RETRY，**函数返回 FALSE，且不清拍照状态**（34954–35043）。
14. 正常路径：`m_bAlignAccordingToPickEnable` 为假时回报 `ReportAlignResultFACO(nComm, O, TRUE, 移动后轴位, cpBenchOffset, &benchAxis)`；为真时回报 `ReportAlignPickReviseResultFACO`，多带一项 `GetAlignPlatformPickRevise()`（35050–35059）。各量如何编码进寄存器，见回报函数（44981、44874，属其他分片）。
15. **消耗拍照状态**：`m_bBenchObject` 为假时，对象数组 `ResetAllMarkImagePosState(FALSE)` 并 `SaveObjectPosInfo`；`m_bBenchTarget` 为假时目标同理（35105–35117）。所以除非把对象 / 目标设为"基准"（固定不变），**每次 FACO 之前都必须重新拍对象和目标**。
16. 写 CSV 行。

时间记录：`stAlignTimer` 从第 7 步之前开始计时，到 ExecuteAlign 结束（34519、34717）。

### 4. FACOAfterSearch（33433–34095）与 FACO 的差别

供 `ExecuteAlignAfterFOBCAndFTGC`（43630）和 `ExecuteAlignAfterFOBJAndFTGT`（43710）调用，即"拍完立即对位"。它本身**不回报 PLC**，只返回 TRUE/FALSE，回报由调用方负责。与 FACO 的差别：
- 基准补偿号写的是 **nOffsetIndex**，传入的 nBenchOffsetIndex 被忽略（33671、33675）；
- 不看虚拟点模式，直接用调用方已设好的全局 `m_bTarget/ObjectMarkSearchSucceed`；
- 检查项少：不查对象角度、两位置角度，也没有"固定目标验证"的例外；
- 没有在线补偿，不写 CSV，不清拍照状态，目标补偿量**不做符号翻转**（33949–33964）；
- 改为调用 `SaveAlignResult(true)`；
- 末尾若 `m_CommRegAddr[nComm].m_bEnableRWObj`，调用 `OnlineObjectPlatformWRInDifferentWS(m_nObjMode, nComm)`（vsXYDVisionAlign_Ex.cpp:4797），做对象平台坐标的跨工位读写（34081–34090）。

### 5. FVPC：虚拟点切换 + 产品尺寸（30035–30227）

- 参数：P1 为对象虚拟号，P2 为目标虚拟号，取值超出 [0,4] 时调度层改成 0（5531–5539）。
- 若平台选项 `m_bEnableTargetAndObjectPositionVirtualMode` 为真：号码 0 表示关闭；k∈1..4 表示开启，模式号 = k−1，同时要读产品尺寸。结果同时写入产品参数和对位工具参数（30088–30120）。
- 若选项为假：本指令**只用来读产品尺寸**，供对角补偿使用（30121–30124 及 30080 的注释）。
- 读尺寸：`CommuciateGetProductSize(nComm, 2 个 XY)`。第 0 个的 (X, Y) 存为对象的 L1、W1，第 1 个存为目标的 L2、W2（30185–30188）。
- 最后 `SaveProductDataInfo`，再回报 `ReportSetPositionVirtualFVPC(TRUE)`。

### 6. FACO 的 CSV 日志

- 文件：`m_stUploadData.strSavePath\AlignResult{平台号+1}.csv`。文件不存在时先写表头（34573–34695）。
- 表头：`DATE,TIME,OBC_ID,TGC_ID,ALIGN_RESULT,ALIGN_X,ALIGN_Y,ALIGN_Q,UVW,AlignModeInfo,OBC_PLAT_XY1..n,TGC_PLAT_XY1..n,OBC_IMG_XY1..n,TGC_IMG_XY1..n`，n 取 2/3/4/5，对应位置数（分离相机时是一半）。其中两个占位符会被替换：
  - UVW：X1X2Y 平台为 `UVW_X1,UVW_X2,UVW_Y`；XY1Y2 为 `UVW_X,UVW_Y1,UVW_Y2`；X1X2Y1Y2 为 8 列（rX1..rY2 与 mX1..mY2）；其余平台为空；
  - AlignModeInfo：权重对位时为 6 列（Object_BASE_XY、Object_WEIGHT_XY、Object_D，Target 同样三列），否则 4 列（Object_XY、Object_D、Target_XY、Target_D）。
- 数据行：日期 `%04d.%02d.%02d`、时间 `%02d:%02d:%02d:%03d`、`m_strProductID1`（对象 ID）、`m_strProductID`（目标 ID）、结果（OK / RETRY）、C 的 X/Y/D（`%.4lf`）、UVW、点位信息；然后依次是对象平台坐标、目标平台坐标、对象图像坐标、目标图像坐标，每个写成 `(%.4lf，%.4lf),`，**括号里用的是全角逗号**，这样一对坐标不会被拆成两列（34820–34949）。分离相机时目标取下标 i+n。

### 7. FCNT 尾部（29417–29630）

- 只有非自动对位，或自动对位的第 1 轮（`m_nAlignTime == 1`），才 `SaveObjectPosInfo`。
- 把每个对象位置对应的目标设为**本相机图像中心** (W/2, H/2, 0)。分离相机时写在 p+N/2，用的也是 p+N/2 那台相机的宽高（29424–29447）。
- 随后照 1.7 映射、刷新界面，`SetTargetMarkSearchResults`，`SaveTargetPosInfo`，写 `ObjectSearch:` 日志；若 `m_bObjectSearchTest`，回报 TRUE。

### 8. FAFO 回报（31035–31122）

结果为真时，一包写入"位置、平台坐标、轴位、标定板坐标"（`PackRePlcCalTargetFixOffsetFAFOPos`；单独写标定板坐标的那一包已注释掉，31073–31081），然后写结果、置触发位。只有 2 个参数的重载版本在 44817（其他分片）。

### 9. 标定关联搜索

- **CalibTargetMarkPatternMode（关联模式）**：
  - `eSinglePatternSingleMark`：每个移动步都用第 0 号模板；
  - `eDoublePatternSingleMark`：模板号 = 移动步号；切曝光时也带上移动步号；
  - `eSinglePatternMultiMark`：搜一次得两个点，主结果记为移动步 0，`aux[0]` 记为移动步 1；
  - `eSinglePatternGuanlian4Point`：移动步 0 取 `aux[0..1]`，移动步 1 取 `aux[2..3]`，主坐标照常写入；
  - `eDmCodeCalib`、`eFixCoordinateDmCodeCalib`：二维码；
  - `eFixCoordinateBoardCalib`：标定板。
- **对象侧标定模式**：`eCalibManualUseDmCode`、`eCalibManualUseBoard`。
- `m_vpmpCalibMarkImagePos[move]`：每个移动步一份 CMarkImagePos，按标定位置号取下标。

**SingleCameraCalibAlignerTargetSearchExFTGT**（只有 DlgCalibTargetEx 调用，例如 2186 行）：
- 若不是"分离相机且不读轴"（`m_bTarObjCamSepNoAxisCalib`），先读轴，存为该位置的目标轴位并保存。
- 取图：开了搜索曝光且启用了关联模板时，切换关联曝光，`Sleep(200)`，拍照，再 `Sleep(200)`（31857–31897）；否则直接复制实时帧 `m_vImageInput → m_vImageSearch`。没启用关联模板一律报 `eCalibTargetMarkEnable`。
- 搜索：按上面的模式表执行；失败后调用 `ExcuteCalibManualSearch(pos, move[, 1|2])` 做手动兜底，成功就直接返回 TRUE（4 点模式除外，它会记下 `m_vmmPreCalibTargetType` 后继续往下走）；否则把该点置为 (0,0,0) 且 FALSE，按 1.8 存失败图。
- 日志：`CalibTargetSearch: MoveIndex%d MarkPos%d( %.2f , %.2f , %.3f )`。

**FCBP**（OnlineFCBPCalibrate，12555）：第 0 步走 `SerialCameraCalibAlignerTargetSearch`，第 1 步走 `GetCalibAlignerTargetPlatformAxisPos`（12753/12760）。
- 普通版 `SerialCameraCalibAlignerTargetSearchEx`：切到关联曝光（候选号 0），读轴后写入所有标定位置并保存，检查关联工具和关联开关，拍照，然后**逐个位置**调用 `SearchMark({p}, eAutoCalibTargetSearch)`。注释说这样写是为了修复自动关联时手动选点 SendMessage 的异常（36290）。任何一个位置失败就返回 FALSE。
- 二维码版：切二维码曝光，读轴，给每个位置设置 DM 参数，拍照，**一次性对所有位置** SearchMark。
- 第 1 步：读轴，再 `SetCalibPlatformPos(轴位)`。

**二维码 / 标定板对话框函数**：
- 用的是实时帧，不触发拍照（36473、36962、37541）；二维码要求角点数 ≥ 2（36534、37025）。
- 对象侧（p < N，分离相机时为 p < N/2）分两种：`eCalibManualUseDmCode` 走二维码，`eCalibManualUseBoard` 走 `ExecuteCalibTargetSearch(p, 0)`。
- 目标侧分两种：`eFixCoordinateDmCodeCalib` 走二维码，`eFixCoordinateBoardCalib` 走 `ExecuteAlnCalibTargetSearch(p, 0)`；两种都是主结果记为移动步 0、`aux[0]` 记为移动步 1。

### 10. 基准拾取（FDRS 152/180，FDRP 67152/67234）

- `GetCalibAlignerBenchPickPlatformAxisPos`：读轴（联得定制走 LianDe 版），存为 `m_BenchPickPlatformAxisPos`。
- `ExecuteBenchMarkPick(nComm, nIndex, nEx)`：
  - 要求对象各位置全部 OK（否则 `eSearchToolSearchFailed`），标定数据有效（否则 `eCalibDataIsNull`）；
  - 取全部对象图像坐标（原有的畸变校正已注释掉，38224–38236）；
  - `SetEnablePickPosUpdate`；
  - 调用 `m_pAlignerTool->ExacuteBenchMarkPick(对象图像坐标, 对象轴位, &拾取基准轴位, nIndex, 旧拾取信息, nEx)`，得到新的 `CBenchTargetMarkPickInfo`，为空则报 `eBenchMarkPickInfoIsNull`；
  - 写入产品并置启用，`SaveProductDataInfo`。
- `SaveBenchMarkPick`：再保存一次产品。若 `m_bEnablePickPosUpdate`，把拾取信息里各标定项的 `m_cpMarkPlatformCoordPos` 复制到标定数据，再 `SaveCalibDataInfo`（38336–38349）。
- `SearchPlatfromAxisIsSamePick`：对象轴位数组长度不是 2 时返回 −1；两个轴位相等返回 1，否则返回 0。对话框据此判断"拾取时移动拍照"的设定是否与实际一致（DlgCalcuBenchPick.cpp:951/961）。

### 11. FVOJ 虚拟对象（38360–38662，只有对话框调用）

需要虚拟工具有效，且产品启用了虚拟对象 Mark。步骤：读轴并 `SetVirtualPlatformPos(p)`；若开了搜索曝光，`SwitchToVirtualObjectSearchShutter` 后 `Sleep(200)` 再拍照，否则用实时帧；`ExecuteAlnVirtualObjectSearch(p, 0)`，结果写入 `m_mpVirtualMarkImagePos`；`SetVirtualMarkSearchResults`；写 `VirtualObjectSearch:` 日志。

### 12. 默认 Mark 填充（分离相机）与十字基准

- 分离相机时，对象数组的上半、目标数组的下半不归本侧相机，需要填 (0,0,0)、OK = bOK，并把对应轴位清零，这样 `IsAllMarkImagePosOK()` 才能通过（31609–31624、31386–31430）。
- 目标填充的范围受 `m_nCheckTargetDistanceIndex` 控制：等于 19 时填 [0, N/4)，等于 20 时填 [N/4, N/2)，其他值填 [0, N/2)。这两个值由在线 FTGT 的位置码 19/20 设置（14129–14137）。
- 十字基准：分离相机时，对上半各位置调用 `ExecuteAlnCrossBenchSearch(p, 0, r)`；不分离时，只有产品开启焊接（`GetWeldInfo().m_bEnableWeld`，即 FWEL）才对全部位置搜索，并带上 `bZeroAngle`。结果写入 `m_mpCrossBenchMarkImagePos`，轴位一律填零（`SetTempCrossBenchTargetPlatformAxisPos`）。
- `Is*MarksZeroAngle`：只在 N==2 且只有 1 台相机时判断。取两点连线的方向角，用 `SignedNormMod180` 归一到 (−90°, 90°]，|θ| ≤ 45° 返回 TRUE（视为水平），否则 FALSE。

### 13. 基础设施

- **InitAlignTool(int)**：只支持 `ePlatformXYD`。依次完成：
  - 两个通信口的协议对象设置中间平台类型（30600）；
  - 对位工具设置平台号、移动类型、是否分离、拾取、多标定扩展、Mark 数、相机数、点胶、不读轴、固定虚拟坐标、自动标定模式、虚拟点模式、按拾取对位、平台拟合、标定时 XYD 方向反转、标定发相对量；
  - 标定数据必须有效（单应自由度 DOF、标定参数、标定结果），再 `LoadCalibMoveImagePosInfo`；
  - 产品必须有效，`SetCameraShutterByProduct`；
  - **先把所有对象 / 目标的 OK 标志清成 FALSE**（注释说明：防止切换产品后带着旧产品的拍照状态直接对位而偏位，30682–30709），再 `Load{Target,Object}{Pos,Fit}Info`；
  - 把轴位、搜索结果、相机轴位和 MultiEx 数据灌进对位工具，并据 `IsAllMarkImagePosOK` 设置两个全局成功标志。
- **CreateWorkThread**：
  - 通信线程：定制版用 `WorkThread_LianDe`，否则用 `WorkThread`；`m_bEnableMultiComm` 时开两路（通信口 0 和 1），均以挂起状态创建；
  - `CimDataSendThread` 创建后立即运行；
  - `ManualSearchThread` 立即运行；
  - 搜索、存图、VDB、曝光线程以挂起状态创建；
  - 清理目录线程：未启用"按时刻存图"（`m_bDataRecordTime`）时创建后立即挂起。
- **Suspend / ResumeWorkThread**：挂起后把触发相机改成 `ePTNotTrigger`（连续采集，便于界面实时看图）；恢复前先改回配置的触发模式（30993–31030）。
- **SetProductCameraShutter**：读取 `EXE目录 + 平台目录\Jobs\%03d(产品号+1)\Camera.xml`，文件不存在返回 TRUE。节点为 `CamParam/CamParam{i}`，其中 Shutter、Gain 必须有，其余可选：GammaEnable、Gamma、CalibTargetShutter、PTTriggerMode、PTTriggerActivation、PTTriggerSource、ulTriggerDelay。
  - 设置触发时的取图超时：连续采集为 2000 ms，硬触发 / 软触发为 INFINITE；
  - 若相机正在采集，先停，`SetTriggerMode` 后再恢复采集；然后设置曝光、增益；
  - 回写平台配置的 `WorkStationConfig/CamParam/CamParam{i}` 和 `CamDisp/CamDisp{i}`；
  - 同步内存中的 `m_vCameraParam`、`m_vImageRoi`。

## 接口与调用关系

**本段调用**（主要部分）：
- vsBaseVisionAlign.cpp：SearchMark 39719、SnapSearchImage 35918、CameraExposureSetting 40151、ExecuteAlign 38580、IsAxisMoveOverRun 52180、IsAlignPrecisionFinished 39322、ExcuteManualSearch 49243、ExcuteCalibManualSearch 49225、ExecuteAlnCalibTargetSearch 44390、ExecuteAlnVirtualObjectSearch 44927、ExecuteAlnCrossBenchSearch 44634、SwitchToCalibTargetSearchShutter 33924、Save{Target,Object}PosInfo 16938/18135、VCRemoveFile 118（文件大于 5 000 000 字节就删除）；
- 本文件：CommuciateGetPlatformAxisAbsPos 39130、CommParamGetPlatformAxisAbsPos 38886、CommuciateGetTargetImagePos 41340、CommuciateGetTargetPlatformPos 41548、CommuciateGetProductSize 41666、CommunicateSendWriteRegStr 41976、SetVisionPlatformTrigger 42173、SetPlcManualSearch 42199、ReportAlignResultFACOOver 44874、ReportAlignResultFACO 44981、ReportSetPositionVirtualFVPC 62314；
- 其他文件：vsXYDVisionAlign_Liande.cpp:3379（CommuciateGetPlatformAxisAbsPos_LianDe）、vsXYDVisionAlignCheck.cpp（CheckTargetDistance 14、CheckObjectDistance 2338、CheckTargetAngle 4631、CheckObjectAngle_TwoPosition 6504）、vsBaseOnlineOffset.cpp:113（CalculateOffsetOnline）、vsXYDVisionAlign_Ex.cpp:4797（OnlineObjectPlatformWRInDifferentWS）、VisionAlignGui.cpp:2371（GetAlignOffsetByArea）；
- 对位库 vcXYDAlignTool：GetTargetMarkPlatformPosForCheck、ConvertTarImgPosToObjImgPosUsingImageHomographyProject、Set{Target,Object}PlatformPos、SetInnerAlignBench、ExacuteBenchMarkPick、Get/SetTargetMarkPlatformPos、SetIsReadTargetPlatformPos。

**谁调用本段**：
- 工作线程分派：FGTW 4971、FGTP 5202、FVPC 5541；
- OnlineAlignFACO 67939 → OnlineAlignExFACO；
- ExecuteAlignAfterFOBCAndFTGC 43630、ExecuteAlignAfterFOBJAndFTGT 43710 → FACOAfterSearch；
- OnlineFCBPCalibrate 12753/12760；
- OnlineExFDRS 152/180/182，OnlineExFDRP 67152/67234/67236；
- FAFO 流程 47554–48595；
- 对话框：DlgCalibTargetEx、DlgCalibTargetUseBoard/Code、DlgCalibObjectUseBoard/Code、DlgCalcuBenchPick、DlgCalcuVirtualObject(4)、DlgCalibCheckByFixedTargetAligner:487（调用 FACO）。

## 复刻要点

1. **回报时序**：结果为真时先写数据寄存器，再写结果寄存器，最后置视觉触发位；任何一步的应答失败就中止，触发位不置。PLC 程序依赖"触发位一置，数据必已就绪"。
2. **独立指令才回报**：FGTW/FGTP/FCNT 作为组合指令的子步骤时不写 PLC。
3. **FGTW 位置码**：0–3、4、11、14–17 的映射照表实现；FGTP 不认 0–3，会回报参数错误（是否兼容这一点需与现场确认）。nStartPatIndex = 9 的含义是"从上次成功的模板开始"。
4. **一次读轴，所有位置共用**；读轴之后 `Sleep(SearchDelayTime ms)` 再拍。标定关联切曝光时，前后各 `Sleep(200)`。
5. **FACO 数值**：
   - 平台 X/Y 坐标类型为负向时，把目标补偿取反后再相加；
   - 超限判定用的是平台偏差 C，下发的是 PosOffset 加补偿得到的 O，外加移动后的绝对轴位；
   - 超限分支的 O 不翻转符号；
   - 开了一次对位精度且精度未达标时，回报"成功 + 需再动（1）"，并返回 FALSE。
6. **FACO 成功后清拍照状态**（基准对象 / 基准目标除外），并持久化；RETRY 和失败路径都不清。
7. **FACO 起始用逐位置 OK 标志判定**；虚拟点模式下只检查实拍那两个位置（编号表见第 3 节）。
8. **FVPC**：号码 0 表示关闭，k 表示模式 k−1；无论哪种情况都会读两组产品长宽，存为 L1/W1（对象）、L2/W2（目标），然后保存产品。
9. **分离相机的数组约定**：对象在下半、目标在上半。不归本侧的那一半要用默认填充，使"全部 OK"判定能通过。
10. **CSV** 的列名、格式化精度（%.4lf）、全角逗号、OK/RETRY 写法都照原样复刻，方便现场沿用原有的分析脚本。
11. **补偿号的设置要在临界区内**，产品参数和对位工具参数两份同时写。

## 疑点与缺陷

1. **调用方参数错位**：43630、43710 以 4 个参数调用 `OnlineAlignExFACOAfterSearch(m_nOffsetIndex, -1, nEx, m_nOffsetIndex)`，但签名的第一个参数是 nCommIndex。实际效果：nCommIndex = 补偿号，nOffsetIndex = −1（`SetCurAlignerOffsetIndex` 接受 −1，vsAlignToolParam.cpp:4364），nEx = 补偿号。若补偿号 ≥ 2，`m_CommRegAddr[nComm]`（34081）会越界。同类问题：FDRP 67234 以 `ExecuteBenchMarkPick(nAngleIndex-1, nEx)` 调用，角度号被当成了 nCommIndex，nIndex 实际拿到的是 nEx。
2. FCNT 尾部（29451–29483）照搬了 FGTW 的映射段，但 vnPosIndex 是**对象**位置（下半）。于是映射源取的是目标数组的下半，写入下标 `p − N/2` 为负数（这对对象位置在下半时成立）。疑似复制粘贴错误。
3. 三个回报函数（31041、31130、31242）的长度校验写成 `a!=b && a!=c`：只有全部不等才拒绝，部分不等的情况会漏过去。
4. FACO 的失败分支用了 `ReportAlignResultFACO_LianDe`（34681）：标准流程下写的是联得版寄存器。
5. FACO 的成功回报没有传 `&cUVWAlignOffset`，CSV 里 OK 行的 UVW 列恒为 0；`strAlignResultLog` 从未赋值，`ShowAlignResultInfo` 收到的总是空串（35020、35099、35121）。
6. FVPC 读尺寸失败时回报的是 `ReportCamCalibResult(FALSE)`，不是 FVPC 的回报（30154、30170），PLC 可能收不到 FVPC 应答。
7. FACOAfterSearch 把基准补偿号写成了 nOffsetIndex（33671、33675），且目标补偿不做符号翻转，与 FACO 不一致；33888–33921 求出的 `cpBenchOffset` 和 `pBench...` 也没有用上。
8. FACO 的取像检查只在 `#ifdef RELEASE` 下编译，Debug 版跳过。
9. FGTP 的 `nPosIndex >= GetPosNum()` 校验（35240）中 nPosIndex 恒为 0，等于没有校验。
10. SetProductCameraShutter：相机原本在采集时，`GrabCamera` 被调用了两次（30397、30406）；CalibTargetShutter、Gamma 写进了 `m_XMLConfigator`（Camera.xml 的解析器，之后并不保存），而不是平台配置，因此**这两项不会持久化**（30450–30454、30513–30524）；多处 `return FALSE` 前没有 `LeaveElem`。
11. GetCalibAlignerBenchPickPlatformAxisPos 用 `fopen(.., _T("a+t"))` 写入 `sizeof(TCHAR)*len` 字节（38172–38176），Unicode 构建下编码会错。
12. SingleCameraCalibAlignerTargetSearchExDmCode 只调用了 `SetTargetPlatformPos`，没有写临时轴位、也没有保存，和其他标定函数不一致；二维码搜索失败报的是 `eCmdParamIsError`，语义不符。
13. 魔数：位置码 4、11、14–17、19、20，起始模板号 9，`Sleep(200)`，2000 ms 取图超时，45° 水平判定阈值，CSV 日志 5 MB 截断（VCRemoveFile）。
14. InitAlignTool 先清 OK 标志，随后 `Load*PosInfo` 很可能又从文件恢复出 OK 标志（取决于其实现，属其他分片）。"切换产品后不残留旧拍照状态"的修复是否真的生效，有待核实。
15. 注释掉的死代码：FBIS（29638–30033）、旧版 `SingleCameraCalibAlignerTargetSearchEx(int)`（35902–35997）、`m_nSepCamCalibTargetModelType` 分支（32299–32554）。
