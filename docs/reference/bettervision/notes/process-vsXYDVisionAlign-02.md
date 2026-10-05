# process-vsXYDVisionAlign-02 对位主流程第 2/8 段：标定族指令（FCLB 尾段 / FCBS / FCPR / FCBP / FCAR）+ 目标拍照族指令（FTGT / FTOC / FTGC / FGTC / FTGG / FCNO）（vsXYDVisionAlign.cpp 第 8256–19071 行）

> 源文件：`VisionASM10/vsXYDVisionAlign.cpp`（UTF-8 BOM）。本分片 8256–19071 已逐段读完（8256 起接上一分片 `OnlineSingleCameraCalibrateFCLB` 的后半，19071 止于 `OnSerialCameraAlignerTargetSearchExFCNO(int)` 中途，其余在下一分片）。
> 行号均指本文件，另注明者除外。「PLC 值」指寄存器里 PLC 写入的原始参数；分发器（WorkThread，见分片 01）普遍先做 `-1` 再传进来，本文同时给出两种值。
> 本范围**没有**对位迭代 / 精度判定（FAAL/FACO/FALG/FALP/FGLU/FCHB/FWEL 不在此段）；目标拍照族在这里写下**目标缓存**，供后续对位指令使用。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `vcXYDVisionAlign::OnlineSingleCameraCalibrateFCLB`（后半） | 7994–8818（本段 8256–8818） | FCLB 单位置标定：逐点走位拍照→`ExecuteCalibrate`→对象旋转求精→保存→对象基准/虚拟拷贝/自动拷贝→作废该位目标缓存 |
| `vcXYDVisionAlign::OnlineSingleCameraCalibrateFCLB_WholeDmCode` | 8820–9606 | FCLB 全局二维码靶标标定：走位采集二维码点，计算位时求 h1/h2/旋转中心 |
| `vcXYDVisionAlign::ExcutePlatformCalibrateRefine` | 9608–9968 | 平台旋转求精：对位库给 3 个求精位，走位拍照后交 `ExecuteCalibratePlatformRefine` |
| `vcXYDVisionAlign::ReportCalibResult` | 9970–10035 | FCLB 回复（寄存器 `PackRePlcCalibrateFCLB` / 字符串 `PackReCalibrateFCLB`） |
| `vcXYDVisionAlign::OnlineCalibrateFCBS` | 10038–10178 | FCBS 入口：限拾取共享 XY 或 XYPD 平台；分派二维码/传统实现；成功统一回复 |
| `vcXYDVisionAlign::OnlineSingleCameraCalibrateFCBS` | 10180–10958 | FCBS 分步标定：0=XY 平移采集，1=D 旋转采集（用目标模板），2=只计算并保存 |
| `vcXYDVisionAlign::OnlineSingleCameraCalibrateFCBS_WholeDmCode` | 10960–11784 | FCBS 全局二维码版：5=立即整板计算，2=计算位才算，0/1=走位采集二维码 |
| `vcXYDVisionAlign::ReportCalibResultFCBS` | 11786–11850 | FCBS 回复 |
| `vcXYDVisionAlign::OnlineFCPRCalibrate` | 11854–12490 | FCPR 相机轴注册：读相机小轴/大轴 XY，按位置写基准或实时相机轴 |
| `vcXYDVisionAlign::ReportCamCalibResult` | 12492–12551 | FCPR 回复（无条件再置触发） |
| `vcXYDVisionAlign::OnlineFCBPCalibrate` | 12555–12804 | FCBP 目标关联标定：0=关联拍照（位置码/掩码），1=取基准轴，2=关联计算 |
| `vcXYDVisionAlign::ReportCalibResultFCBP` | 12806–12864 | FCBP 回复 |
| `vcXYDVisionAlign::OnlineFCARCalibrate` | 12867–13253 | FCAR 贴合轴注册：读 2/4 组 XY，写目标/对象贴合基准或实时轴 |
| `vcXYDVisionAlign::ReportCalibFitResult` | 13255–13309 | FCAR 回复 |
| `vcXYDVisionAlign::OnlineCalibrate_CheckByAxisMove` | 13312–13760 | FCLB「轴移动验证」模式：九宫格×正反转走位，每点做对象拍照并记日志 |
| `vcXYDVisionAlign::ExecuteCalibrate_ObjectBench` | 13762–13875 | 对象标定基准位：非基准位的标定 = 基准位标定 + 轴位差 |
| `vcXYDVisionAlign::ExecuteCalibrate_CopyInfo_SingleCamera` | 13877–13918 | 单相机时把本位标定复制到同扩展内其余位置 |
| `vcXYDVisionAlign::ExecuteCalibrate_CopyInfo_VirtualMode` | 13920–14047 | 2VS4 虚拟位置模式：按模式把标定拷到配对位置 |
| `vcXYDVisionAlign::OnlineAlnTargetSearchExFTGT` | 14052–14344 | FTGT 入口：扩展号、多标记点、位置码解码→串行目标拍照 |
| `vcXYDVisionAlign::OnSerialCameraAlignerTargetSearchExFTGT` | 14347–14994 | FTGT 主体：曝光、取轴、写目标轴位槽、拍照、候补搜索、重试、手动、检查、缓存、回复 |
| `vcXYDVisionAlign::ReportTargetSearchResultFTGT` | 14996–15062 | FTGT 回复 |
| 注释掉的旧版 `ReportTargetSearchResultFTGTALGOrACO(BOOL,CPlatformAxisPos*)` | 15064–15218 | 死代码（含拾取修正量回写） |
| `vcXYDVisionAlign::ReportTargetSearchResultFTGTALGOrACO` | 15220–15322 | FTGT「拍照后对位」回复：轴位+结果 |
| `vcXYDVisionAlign::OnlineAlnObjectTargetSearchCandidateExFTOC` | 15324–15957 | 10 位置平台 FTOC：按码同时拍对象+目标（EGL/B7 线体） |
| `vcXYDVisionAlign::OnlineAlnTargetSearchCandidateExFTGC` | 15960–16273 | FTGC 入口：同 FTGT 位置码再加 21/22、点胶前半 |
| `vcXYDVisionAlign::OnSerialCameraAlignerTargetSearchCandidateExFTGC` | 16275–16986 | FTGC 主体：读 ID、曝光（带模板号）、取轴、候补起始模板、回复 |
| `vcXYDVisionAlign::ReportTargetSearchResult` | 16988–17054 | FTGC 回复（候补号 +1 上送） |
| 注释掉的旧版 `ReportTargetSearchResultFTGCALGOrACO(BOOL,int,CPlatformAxisPos*)` | 17056–17204 | 死代码 |
| `vcXYDVisionAlign::ReportTargetSearchResultFTGCALGOrACO` | 17206–17304 | FTGC「拍照后对位」回复 |
| `vcXYDVisionAlign::OnlineAlnSearchExFGTC` | 17307–17339 | FGTC 入口（不查位置范围，直接转单相机） |
| `vcXYDVisionAlign::OnSingleCameraAlignerSearchExFGTC` | 17341–17729 | FGTC：单位置目标模板搜索，回复相对图像中心的像素偏差 |
| `vcXYDVisionAlign::ReportSearchResultFGTC` | 17731–17810 | FGTC 回复：先写坐标寄存器再写结果 |
| `vcXYDVisionAlign::OnlineGetTargetImagePosFTGG` | 17815–17901 | FTGG：不拍照，直接回报缓存的目标图像坐标 |
| `vcXYDVisionAlign::ReportGetTargetImagePosFTGG` | 17903–17982 | FTGG 回复 |
| `vcXYDVisionAlign::OnlineAlnTargetSearchExFCNO` | 17986–18053 | FCNO 入口：目标拍照并把对象设为图像中心 |
| `vcXYDVisionAlign::OnSingleCameraAlignerTargetSearchExFCNO` | 18055–18580 | FCNO 单位置实现 |
| `vcXYDVisionAlign::OnSerialCameraAlignerTargetSearchExFCNO(int)`（前段） | 18582–19071（续至下一分片） | FCNO 全部位置实现：取轴、拍照、候补、重试、手动、单应映射 |

本范围无宏、全局表、结构体定义。引用的常量：`TARGETCANDIDATENUM = 5`（`CBBInclude/vsAlignToolDef.h:24`）；`m_CommObj` 是 `CommObj m_CommObj[2]`（`vsBaseVisionAlign.h:1526`）；`GetPosDisplay()` 返回 `scGuiDisplay*`，其 `GetImageWidth()/GetImageHeight()` 返回 `LONG`（`Include/svGuiDisplay.h:145`）。

## 工作原理

### 1. 公共骨架（本段所有指令共用）

- **前置检查顺序**：`CheckSysParamIsSafe` → `CheckProductIsSafe` → `CheckAllCameraIsGrabing` → 搜索工具有效（标定 `CheckCalibrateSearchToolValid` / 目标 `CheckTargetSearchToolValid`）→ 位置/类型参数范围。任一失败：发失败回复（部分分支漏发，见「疑点」）+ `SetErrCodeProc` + `ShowErrInfo`。FTGC 主体的相机检查包在 `#if NDEBUG` 里（16303–16312），Debug 构建跳过。
- **轴位来源**（每次拍照记录「拍照时平台在哪」）：
  1. `optionInfo.m_bTargetPosSame` 为真：不通信，直接复制已存的 `m_vpTargetPlatformAxisPos[vnPosIndex[0]]`（14444–14456、16420–16432；FCNO 单位置用 `[nPosIndex]` 18136–18147；FCNO 全部位置要求 `size()==N` 用 `[0]` 18671–18682）。
  2. 否则 `m_bCmdParamAxisPosEanble`（分发器在指令自带轴位时置位）→ `CommParamGetPlatformAxisAbsPos`；否则 `CommuciateGetPlatformAxisAbsPos` 读 PLC。
  3. FTGT 额外：`m_bEnableCommCustomization`（联得）时一律改用 `CommuciateGetPlatformAxisAbsPos_LianDe`（14472–14475）。
- **曝光切换**：`optionInfo.m_bEnableSearchShutter` 时按 `eTargetSearchCameraExposure` 切；FTGC/FGTC 额外把起始候补模板号传给 `CameraExposureSetting(...,nStartPatIndex)`（16406、17421），即每个候补模板可有自己的曝光。二维码标定（`eCalibUseDmCode`/`eWholeDmcodeBoardCalib`）切 `eDmCodeSearchCameraExposure`，且注释说明**不受**分步曝光开关控制（8971–8992、11257–11279）。曝光失败只报警不中断。
- **拍照延时**：目标拍照 `Sleep(m_pAlignerParam->GetSearchDelayTime())`；标定每个走位点 `Sleep(100)` 再 `Sleep(m_vpCalibrateParam[nRem]->m_nSearchDelayTime)`；求精每点 `Sleep(500)` + 同一标定延时（9735–9745）。FGTC 重试时每次再 `Sleep(nDelayTime)`（17530），FTGT/FTGC/FCNO 重试不再延时。
- **搜索失败兜底**：`m_bSearchTimes` → 最多 `m_nSearchTimes` 次「重新抓图+重新搜索」；仍失败且 `m_bManualAfTarSearchFail`（且非多标记点）→ 弹手动搜索 `ExcuteManualSearch(0, vnPosIndex)`；`m_bSetVisionManualSearchToPLC` 时前后各调 `SetPlcManualSearch(n, TRUE/FALSE)` 告诉 PLC 正在人工介入（14794–14816 等）。
- **耗时日志**：每步 `SaveUseTimeStatic(1, "xxx耗时: %.3fms")`，步名固定：获取轴位置 / 延时拍照 / 采集图像 / 定位搜索 / 保存VDB文件 / 畸变校正 / 标定计算 / 旋转求精[i] / 平台求精计算 / 曝光切换 / 目标尺寸检查 / 目标角度检查 / 关联拍照 / 获取基准轴位置 / 关联计算 / 写入相机(全部)基准|实时轴位置 / 写入贴合基准|实时轴位置 / 回复指令。运行日志按这些串切分耗时。

### 2. 回复函数（协议层次）

所有 `ReportXxx` 结构相同：寄存器协议（`IsPlcProtocolType()`）→ `PackRePlcXxx` 打包 → `CommunicateSendWriteRegStr` 写寄存器并核对响应 → 置「视觉指令触发」`SetVisionPlatformTrigger` → 打包翻译串 `PackSendTranslateInfo`（界面日志）；字符串协议 → `PackReXxx` + `SendCommInfo`。差异必须照搬：

| 回复函数 | 打包函数（寄存器） | 何时额外置触发 |
|---|---|---|
| `ReportCalibResult`（FCLB） | `PackRePlcCalibrateFCLB` | 仅 `!m_bReadWriteAxisPosWithCmd`（9996–10003） |
| `ReportCalibResultFCBS` | `PackRePlcCalibrateFCBS` | 仅 `!RW`（11812–11819） |
| `ReportCamCalibResult`（FCPR，FCAR 未启用时也借用） | `PackRePlcCamCalibrateFCPR` | **无条件**（12523） |
| `ReportCalibResultFCBP` | `PackRePlcCalibrateFCBP` | 无条件（12836） |
| `ReportCalibFitResult`（FCAR） | `PackRePlcFitPlatFCAR` | 无条件（13281） |
| `ReportTargetSearchResultFTGT` | `PackRePlcTargetSearchFTGT` | 仅 `!RW`（15021） |
| `ReportTargetSearchResult`（FTGC） | `PackRePlcTargetSearchFTGC(…, nSuccessPatIndex+1)` | 仅 `!RW`（17017） |
| `ReportTargetSearchResultFTGTALGOrACO` | RW：一次写 `PackRePlcTargetSearchFTGT_ALG_ACO`（结果+轴位）；非 RW：先 `PackRePlcAlignAfterSearchAxisPos`（轴位）再 `PackRePlcTargetSearchFTGT`（结果） | 仅 `!RW` |
| `ReportTargetSearchResultFTGCALGOrACO` | RW：`PackRePlcObjectSearchFTGC_ALG_ACO`；非 RW：轴位包 + `PackRePlcTargetSearchFTGC` | 仅 `!RW` |
| `ReportSearchResultFGTC` | 先 `PackRePlcAlignResultInfoFGTCAxisPos`（图像偏差写进轴位寄存器）再 `PackRePlcAlignResultInfoFGTC`（结果） | 无条件 |
| `ReportGetTargetImagePosFTGG` | 先 `PackRePlcAlignResultInfoFTGGAxisPos` 再 `PackRePlcAlignResultInfoFTGG` | 无条件 |

旁证（协议层，非本段）：`CommProtocolXYDFast.cpp:21017–21080` 的 `PackRePlcTargetSearchFTGC` 在双字模式下 RW 分支从 `RREG_VISION_CMD_TRIGGER` 起写 `[触发值, 指令值, 结果]`，非 RW 分支从 `RREG_VISION_CMD_DATA` 起写 `[指令值, 结果]`，结果成功 0 / 失败 -1，**候补号实际没写**（被注释）。所以「RW 模式不再置触发」是因为打包时已带触发字。字符串协议才把候补号带出。

### 3. FCLB 单位置标定（后半，8256–8818）

接上一分片：已取基准轴位 `SetCalibPlatformPos` 与走位列表 `vpPlatformAxisPos = GetCalibPlatformAxisMovePos(nRem, nMarkType)`（数量必须等于 `m_pAlignerTool->GetCalibPlatformMovePosNum(nMarkType)`），`nRem = nCalibPos % N`，扩展号 `ex = nCalibPos / N`。

1. 取标定数据 `m_TotalCalibData[当前产品]` 与 `m_vpCalibrateParam[nRem]`，空则 `eCalibDataIsNull/eCalibParamIsNull` 失败（8281–8302）。
2. 对 k = 0…M-1 走位（8313–8577）：
   - 相对位移模式：`optionInfo.m_bCalibSendRelativePos` 且平台为 X1X2Y / XY1Y2 / X1X2Y1Y2 时，把上一点 `pos[k-1]`（k=0 用 `pos[0]`）作为 `pPre` 传给 `CommuciateDrivePlatformAxisMove(n, pCur, pPre)`；XYD 平台 `pPre` 恒为 NULL（绝对位）。
   - UVW（`m_eMidPlatformType == ePlatformX1X2Y1Y2`，2025-03-04 加）：k==9 或 10（注释「旋转标定第一、二个位置」）先回 `pos[0]` 再去目标点（8338–8355）。
   - 到位后 `Sleep(100)+m_nSearchDelayTime` → `SnapSearchImage({nRem})` → `m_vnCalibSearchStart/EndPatIndex[nRem]=0` → 二维码模式 `m_bIsFirstCalibPos = (k==0)` → `SearchMark({nRem},{eCalibSearch})` → 可选 `ExeSaveVDBFile`。
   - 结果收集：二维码模式直接取 `m_mpCalibMarkImagePos[nRem]`（畸变在 SearchProcess 里已校）；否则 `m_nEnableDisCor` 为真时 `m_pAlignerTool->ExecuteDisCorPoint(nCalibPos, 原点, 校正点)` 并存**校正后**的点，否则存原点（8492–8524）。
   - 任一点抓图/搜索失败：`ReportCalibResult(FALSE)`，状态栏「第 k 个移动/旋转位置搜索失败」，返回。
3. `ExecuteCalibrate(vpMarkImagePos, nCalibPos, nMarkType)`（基类 `vsBaseVisionAlign.cpp:37490`）失败 → 回复失败（8603–8632）。
4. **旋转求精**：仅 `nMarkType==1`（对象）且平台为 XYD/X1X2Y/XY1Y2/X1X2Y1Y2，循环 `GetPlatformCalibRefineTime()` 次调 `ExcutePlatformCalibrateRefine(nCalibPos, n)`；日志记录求精前后 `GetMarkPlatformCoordPos` 与 `GetMarkPlatformCoordPosRefineOffset`（8660–8740）。
5. `SetCurCalibratedInfo(GetAllCalibratedInfo())` + `SaveCalibratedInfoToCurProduct`（写产品配置）；`m_CommRegAddr[n].m_bReadCamAxis` 时 `OnlineSetAllCamAxisPosInPorcess(0, n)`（`vsXYDVisionAlign_Ex.cpp:4947`）顺带登记相机轴（8743–8755）。
6. `ExecuteCalibrate_ObjectBench(nCalibPos)` → `ExecuteCalibrate_CopyInfo_VirtualMode(nCalibPos)` → `m_bAutoCopyCalibData && !m_bEnableTargetAndObjectPositionVirtualMode` 时 `ExecuteCopyCalibrateData(1, ex)`（8759–8800）。单相机拷贝在此被注释掉（8768–8773）。
7. **作废目标缓存**：`m_bTargetMarkSearchSucceed=FALSE`，`m_mpTargetMarkImagePos[nRem]` 置 NG，`SetTargetMarkSearchResults` + `SaveTargetPosInfo`（8803–8806）——标定后必须重拍目标。
8. 返回 TRUE；成功回复由上层 `OnlineCalibrateFCLB` 统一发（分片 01）。

#### 平台旋转求精 `ExcutePlatformCalibrateRefine`（9608–9968）
走位来自对位库 `GetCalibPlatformRefineMovePos(nCalibPos)`，**必须恰好 3 个**，否则 `eCalibPlatformRefineMovePosErr`。每点：绝对走位（驱动失败会自己回复一次 FALSE）、`Sleep(500)+延时`、抓图、`eCalibSearch` 搜索、可选畸变校正。3 点结果交 `SetCalibPlatformRefineMoveSearchResult` → `ExecuteCalibratePlatformRefine(nCalibPos)`（算法在对位库）。

### 4. FCLB 全局二维码靶标版（8820–9606）

- 合法 `nMarkType ∈ {0,1,5}`；位置上限非扩展 N、扩展 N·(MaxNum+1)；必须处于 `eWholeDmcodeBoardCalib` 模式。
- `nMarkType==5`（且平台不是 X/XY/Y）：**先**计算——h1 图像→靶标 `ExecuteCalibWholeDmCodeBoardImgToBoard`，h2 靶标→平台旋转缩放 `ExecuteCalibrateWholeDmcodeBoardBoardToPlat`，旋转中心 `ExecuteCalibWholeDmCodeBoard`，然后保存；**之后照常进入走位循环**（没有 return）。
- 走位循环同第 3 节但：不支持相对位移与 UVW 回原；每点另收 `m_mpDmCodeImagePos[nRem]`、`m_mpDmCodeBoardPos[nRem]`（二维码点的图像坐标与靶标坐标，`CMulMarkPos`）。
- 循环后 `ExecuteCalibrateWholeDmcodeMarkPosInfo(图像点, 靶标点, 标记点, nCalibPos)` 存入对位库（失败 `eCalibDmcodeToPlatErr`）。
- 只有 `GetWholeCalibCacuPosEnable() && nRem == GetWholeCalibCacuPos()`（选定的「计算位」）才做 h1/h2/旋转中心 + 保存 + ObjectBench + 单相机拷贝 + 虚拟拷贝 + 自动拷贝 + 作废目标缓存（9505–9603）。非计算位只采集即返回 TRUE。

### 5. FCBS（XY+D 拾取/XYPD 平台分步标定，10038–11850）

入口 `OnlineCalibrateFCBS(nCalibPos=P2-1, nMarkType=P1)`：隐藏对象/目标图形；平台须为「拾取 + 相机装在 XY 上」（`m_bPlatformPick && m_ePickCamPlatformType==ePickCamPlatformShareXY`）或 `ePlatformXYPD`，否则 `eInitializationPlatformtypeErr` 失败回复。按是否 `eWholeDmcodeBoardCalib` 选两个实现；**成功时**入口统一 `ReportCalibResultFCBS(TRUE)`，状态栏 0「平台XY轴平移标定成功」/1「平台D轴旋转标定成功」/2「平台标定计算成功」。

`OnlineSingleCameraCalibrateFCBS`（传统模板 + 局部二维码）：
- `nMarkType ∈ {0,1,2,5}`；分离工位时 `nCalibPos += N/2`（只用后半，即目标侧相机）（10264–10267）。
- `nMarkType==2`：不拍照，`ExecuteCalibrateFCBS(空, nCalibPos, 2)` 计算 → 保存 → ObjectBench → `ExecuteCalibrate_CopyInfo_SingleCamera` → 自动拷贝 `ExecuteCopyCalibrateData(2, ex)` → 作废目标缓存（10281–10388）。
- `nMarkType 0/1`：取基准轴、取走位、逐点走位（绝对位）；搜索模式：二维码模式一律 `eCalibSearch`；否则 0→`eCalibSearch`（标定模板），1→`eTargetSearch`（**用目标模板**，即压头/吸嘴 Mark，结果取 `m_mpTargetMarkImagePos`）（10632–10646、10770–10815）。全部点交 `ExecuteCalibrateFCBS(vp, nCalibPos, nMarkType)`（`vsBaseVisionAlign.h:2359`），**不保存**——保存只在 2（计算）时做。即 PLC 时序：FCBS(0) 采 XY → FCBS(1) 采 D → FCBS(2) 计算。

`OnlineSingleCameraCalibrateFCBS_WholeDmCode`：
- `5`：立即整板计算（h1/h2/旋转中心）+ 保存 + ObjectBench + 单相机拷贝 + 虚拟拷贝 + 自动拷贝 `(1, ex)`（不判虚拟模式）+ 作废目标缓存，返回；X/XY/Y 平台直接失败（11071–11181）。
- `2`：仅当本位是计算位才算并保存，否则直接返回 TRUE（11184–11254）。
- `0/1`：二维码曝光 → 取轴 → 走位采集（统一 `eCalibSearch`）→ `ExecuteCalibrateWholeDmcodeMarkPosInfo(…, nMarkType)`。

### 6. FCPR 相机轴注册（11854–12551）

分发：`OnlineFCPRCalibrate(nCalibPos = P1-1, nCalibType = P2)`。用于相机装在独立 XY 轴上的机型（相机轴 = 「小轴」，相机所在平台轴 = 「大轴」）。

- `SetAlignExProductIndex(nCalibPos / N)`。
- 位置合法性：`nCalibPos ≥ 49`（PLC P1 ≥ 50）只允许类型 3/4，且扩展号 `ex = nCalibPos − 49`（PLC P1 = 50+ex），`ex > MaxNum` 报错；`MaxNum==0` 时 ex=0。否则要求 `0 ≤ nCalibPos < (MaxNum+1)·N`（不看是否启用扩展）。
- 类型 0（单位置基准）：`CommuciateGetCamPlatformAxisAbsPos` 读 2 组 XY：`[0]` 小轴、`[1]` 大轴。写入对位库基准 `SetCalibCamPlatformPos(nCalibPos, 小)`、`SetCalibCamAxisPlatformAxisPos(nCalibPos, 大)`；再按位置归属写实时槽：分离时后半→目标槽（`SetTargetCamPlatformPos` / `SetTempTargetCamAxisPos` / `_MultiEx(用 nRem)` 及大轴三件套）+`SaveTargetPosInfo`，前半→对象槽 +`SaveObjectPosInfo`；不分离→目标、对象两边都写。最后 `SetCurCalibratedInfo` + `SaveCalibratedInfoToCurProduct`（基准存在标定数据里）。
- 类型 1（单位置实时）：同上但不碰对位库基准、不存标定数据，只存目标/对象位置文件。
- 类型 3（全部位置基准）：`CommuciateGetCamPlatformAxisAbsPosAll` 读 2N 组：**先顺序 N 个小轴，再 N 个大轴**；i<N：基准 `SetCalibCamPlatformPos(i + ex·N)`（启用扩展时）并写对象、目标小轴槽（索引 i，不带扩展）；i≥N：基准大轴索引 `i − N (+ex·N)`，对象/目标大轴槽 `i−N`。存两份位置文件 + 标定数据。
- 类型 4（全部位置实时）：同 3 的读法，只写对象/目标槽，不碰标定数据。
- 其它类型：P2 参数错误。

### 7. FCBP 目标关联标定（12555–12864）

分发：`OnlineFCBPCalibrate(n, nCalibPos = P2-1, nMarkType = P1, ex)`，分发器同时置 `m_bIsAutoCalibrating=TRUE`、`m_nCalibTargetMovePosIndex = P3-1`。

- 只允许目标对象分离工位，否则 `eFCBPNoTargetObjectCamSeparate`（**不回复**）。
- 标定相机临时切非触发：`nCalibCameraIndex = GetPosCameraIndex(nCalibPos / N)`，`m_PTTriggerMode != ePTNotTrigger` 则切 `ePTNotTrigger`，结束后恢复原触发模式（12600–12610、12793–12802）。
- 类型 0（关联拍照）→ `SerialCameraCalibAlignerTargetSearch(n, vnPos)`（35856），位置码：

| nCalibPos（PLC P2） | 拍照位置 |
|---|---|
| 0…N-1（1…N） | 单个位置（先于下列判断，N≥10 时 9 就是单位） |
| 9（10） | 全部 |
| 11（12） | 前半 0…N/2-1 |
| 12（13） | 后半 N/2…N-1 |
| 19…26（20…27），仅 N==8 | 19:{0,1} 20:{2,3} 21:{0,2} 22:{1,3} 23:{4,5} 24:{6,7} 25:{4,6} 26:{5,7}；N≠8 报错 |
| ≥256（≥257） | 位掩码 m = P2−256，第 i 位为 1 拍位置 i |
| 其它 | 参数错误 |

- 类型 1 → `GetCalibAlignerTargetPlatformAxisPos(n)`（37877）取关联基准轴，结果存 `m_bGetAutoCalibrateBaseAxisSucceed`。
- 类型 2 → `ExecuteCalibrateTarget(ex)`（`vsBaseVisionAlign.cpp:36906`）关联计算。
- 统一按 bSucceed 回复 `ReportCalibResultFCBP`。

### 8. FCAR 贴合轴注册（12867–13309）

分发：`OnlineFCARCalibrate(n, nTargetOrObject = P1, nCalibType = P2)`；P1：0 全部 / 1 目标 / 2 对象；P2：0 基准 / 1 实时。须开 `optionInfo.m_bEnablePlatformFit`。

- 读 `CommuciateGetCamPlatformAxisAbsPosAll`：P1=0 读 4 组，P1=1/2 读 2 组。下标约定：`[0]` 对象贴合小轴、`[1]` 目标贴合小轴、`[2]` 对象贴合大轴、`[3]` 目标贴合大轴。
- 基准（P2=0）：目标 `{[1],[3]}` 同时写 `SetCalibTargetFitRealPlatformPos` 与 `SetCalibTargetFitPlatformPos`，存 `SaveTargetPosInfo`+`SaveTargetFitInfo`；对象 `{[0],[2]}` 同理写基准+实时；最后 `SaveCalibDataInfo`。
- 实时（P2=1）：只写 `...FitRealPlatformPos` 与 `Save*FitInfo`。
- 回复 `ReportCalibFitResult`。

### 9. FCLB 轴移动验证模式 `OnlineCalibrate_CheckByAxisMove`（13312–13760）

由 `OnlineCalibrateFCLB` 在系统配置 `m_bEnableCalibrateCheckByAxisMove` 时调用（7890、7914），用于验证标定，不改标定数据，**自身不回复**（上层回成功）。
- 仅当 `optionInfo.m_bEnableCalibrateCheckByAxisMoveOption` 且平台为 XYD/X1X2Y/XY1Y2/X1X2Y1Y2/XY/XD/YD 才做；否则直接 TRUE。`m_bValidObjectSearchTool != TRUE` 时状态栏「标定验证过程中」并返回 FALSE。
- 步长：`dx = m_dCalibrateCheckAxisMoveRangeX`、`dy = …RangeY`、`dd = …RangeD`。角度组 XY 平台 {0}，其它 {0, +dd, −dd}。平移组（XYD 类与 XY）九宫格顺序：(0,0)(dx,dy)(dx,0)(dx,−dy)(0,−dy)(−dx,−dy)(−dx,0)(−dx,dy)(0,dy)；XD：(0,0)(dx,0)(0,0)；YD：(0,0)(0,dy)(0,0)。
- 轴方向为负（`eDirectNegative`）的轴把对应偏移取反。D 轴直线驱动（`eDriveLine`，`L = m_dPlatformRotationLength > ε`）把角度换成直线量：
  - 平移型（`eDriveLineShift`）：θ₀ = asin(D₀/L)（度），δᵢ' = [sin(θ₀+δᵢ) − sin θ₀]·L
  - 其它：θ₀ = atan(D₀/L)，δᵢ' = [tan(θ₀+δᵢ) − tan θ₀]·L
  - D₀ = 当前 D 轴读数；相对位移模式下 D₀ = 0。
- 外层角度、内层九宫格，共 |角度|×|平移| 个点（XYD 为 27）。绝对模式目标 = 基准轴位 + (Δx, Δy, Δd)；相对模式第一点发 (0,0,0)，其后发展平序列中相邻两点之差。
- 每点 `InitErrCode; SetErrCodeCmd(eCmdCalibrateFCLB)`、走位、`Sleep(100)`，对前半（分离）或全部位置调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(n, 位置, 0)` 拍对象；成功把对象尺寸 `GetAlignerObjectSizeInfo` 与各位置 `m_mpObjectMarkImagePos` 写 `m_strCalibrateProcessPath2` 日志，失败记「搜索定位失败」并继续。扩展开启时 `SetAlignExProductIndex(nCalibPos/N)`。

### 10. 标定后处理三件套

- **对象基准位** `ExecuteCalibrate_ObjectBench`（13762–13875）：`sysPlatformInfo.m_bEnableObjectCalibBench` 才做。基准下标 b₀ = `m_nObjectCalibBenchIndex`；分离工位：XYPD 只对后半生效（前半直接返回）；其它平台若 `m_eTarAutoCalibAlignMode != eAlignDefort`，前半用 b₀、后半用 b₀+N/2，否则只对前半。设 p = nCalibPos、b = b₀ + ex·N，p≠b 且 b 的标定有效时：
  Δx = sₓ·(Aₚ.x − A_b.x)，Δy = s_y·(Aₚ.y − A_b.y)（s = −1 当轴方向为负）；
  Mₚ.x = M_b.x + Δx，Mₚ.y = M_b.y + Δy（Mₚ 其余字段保留自身值）；再把 Aₚ 改成 A_b。
  其中 A = `GetPlatformAxisPos()`（标定时基准轴位），M = `GetMarkPlatformCoordPos()`（Mark 平台坐标）。然后保存。
- **单相机拷贝** `ExecuteCalibrate_CopyInfo_SingleCamera`（13877–13918）：`m_bAutoCopyCalibData && m_nCamNum==1` 时把 p 的标定 `SetSameCalibrateInfo` 到同扩展 [ex·N, (ex+1)·N) 内其余位置。
- **虚拟位置拷贝** `ExecuteCalibrate_CopyInfo_VirtualMode`（13920–14047）：系统开 `m_bEnableTargetAndObjectPositionVirtualMode` 且产品开 `m_bEnableObjectPositionVirtualMode`。模式 0：位0→2、位1→3；1：2→0、3→1；2：0→1、2→3；3：1→0、3→2（均加 ex·N）；其它模式失败。

### 11. FTGT 目标拍照（14052–15062）

分发：`OnlineAlnTargetSearchExFTGT(nPosIndex = P1-1, ex)`，`m_bTargetSearchTest=TRUE`（只有它为真才发回复）。
1. 扩展：启用扩展且 `m_bTargetSearchExProduct` 时要求 0 ≤ ex ≤ MaxNum+1，合法则 `SetAlignExProductIndex(ex)`，否则失败回复。
2. 隐藏全部对象图形；`m_nCheckTargetDistanceIndex` 置 19/20/0；`SetDefaultTargetSearchMarkPos(TRUE)`。
3. 多标记点模式（目标 `eMultiMark_Mode1/2`）：无视位置码，只拍 0（分离为 N/2）。
4. 位置码（PLC P1 → 位置）：1–4→单位 0–3；5→全部；10/11→位 2/3；12→后半（2VS4 虚拟模式按目标虚拟模式 0:{4,5} 1:{6,7} 2:{4,6} 3:{5,7}，产品未开虚拟则后半）；15–18→位 4–7；20→N/2…N/2+N/4−1；21→N/2+N/4…N−1；≥257→掩码 P1−256；其余→参数错误（不回复）。
5. 主体 `OnSerialCameraAlignerTargetSearchExFTGT`：
   - `nSize > N` 报错；曝光；取轴位（第 1 节）；
   - **写目标轴位槽**：对每个拍照位置 i：`SetTargetPlatformPos(axis,i)`、`SetTempTargetPlatformAxisPos(i,axis)`、`SetTempTargetPlatformAxisPos_MultiEx(axis,i)`、`SetTempMutiTargetPlatformPos(axis,i)`（多目标槽，不再判开关）。多标记点时把同一轴位写满目标半区全部位置。
   - 延时 → 隐藏目标图形（分离时同时隐藏对应对象图像上的投影）→ 抓图（多标记点且 `m_nDisplayMode==1` 再 `SnapSearchImage_TargetMultiMark`）。
   - **候补搜索**：`m_bEnableSearchCindidate` 且产品 `GetTargetCandidateEnable()`：成对同步（`GetTargetCandidateSyncEnable()` 且非多标记）→ j=0…4 依次（j>0 未启用则跳过），所有位置用同一模板 j，第一次全成功即停；不同步 → 每位置 [0,4] 区间交 SearchMark 自己挑。否则只用模板 0。
   - 重试 / 手动（第 1 节）。
   - 分离且 `m_bShowSepTargetPos`：用 `ConvertTarImgPosToObjImgPosUsingImageHomographyProject` 把目标点投到对应对象图像（全部拍照时用整个后半），写回 `m_mpTargetMarkImagePos[i − N/2]`。
   - 成功：`SetTargetMarkSearchResults(m_mpTargetMarkImagePos)`（交对位库）、`SetTempTargetMarkSearchResults_MultiEx`、多目标时 `m_vMutiTargetMarkImagePos[m_nMutiTargetCurIndex]=结果`、`m_vbMutiTargetMarkOK[...]=TRUE`、`SaveTargetPosInfo`；检查（`!m_bExeTargetCheckModeWhenAlign` 时）`CheckTargetDistance`（`vsXYDVisionAlignCheck.cpp:14`）、`CheckTargetAngle`、两位置时 `CheckTargetAngle_TwoPosition`，不过则失败回复；`m_bEnableAlignAfterSearch && m_nAlignType != -1` → `ExecuteAlignAfterFOBJAndFTGT(n, 2)`（43699，内部用 `ReportTargetSearchResultFTGTALGOrACO` 回复）；否则回复成功。
   - 失败：回复失败，**仍然**把（失败的）结果写进对位库与配置文件。
   - 入口返回值赋给 `m_bTargetMarkSearchSucceed`——这是 FAAC/FAAL 等判「目标已拍好」的依据。

### 12. FTOC（10 位置平台，15324–15957）

`OnlineAlnSearchCandidateExFTOC` 在 N==10 且码 <50 时转来（23898–23901，同时置 `m_bCurrentReadId`）。相机布局：对象 CH0–CH4、目标 CH5–CH9，CH4/CH9 为第 5 个点（圆孔）。产品 `GetAlignerWeight()`（圆孔权重）> 1e-6 时圆孔要单独拍，前四组去掉 4/9。

| 码（PLC P1） | 对象 | 目标 |
|---|---|---|
| 19/29/34（20/30/35） | 0,1(+4) | 5,6(+9) |
| 20/30（21/31） | 2,3(+4) | 7,8(+9) |
| 31（32） | 0,2(+4) | 5,7(+9) |
| 32（33） | 1,3(+4) | 6,8(+9) |
| 33/5（34/6） | 4 | 9 |
| 35（36） | 2,3,4 | 7,8,9 |
| 36（37） | 0–4 | 5–9 |
| 37（38，2025-12 B7 新增） | 0–3 | 5–8 |

全部调 `OnSerialCameraAlignerObjectSearchCandidateExFTOC(n, 位置, 起始模板, 对象位, 目标位, 搜索模式)`（25041），结果同时赋给 `m_bObjectMarkSearchSucceed` 与 `m_bTargetMarkSearchSucceed`。

### 13. FTGC 目标候补拍照（15960–17054）

分发：`(n, P1-1, P2-1, ex)`。位置码同 FTGT，另加：12 且点胶平台 `m_bPlatformGlue` → **前半**；22→{4,6}；23→{5,7}。主体与 FTGT 差异：
- `m_DataRecord.m_bImageName` 时先 `CommunicateGetAlignProcessProductID` 读产品 ID 写 `m_strIDData` 日志（失败不中断）（16358–16387）。
- 校验每个位置 ∈ [0,N)。曝光带起始模板号。无联得分支。成功后另写 `m_AlignerAxisInfo.m_vdAxis[0..2] = X/Y/D`（16503–16505）。
- 起始候补 `nStartPatIndex`（P2−1）：0…4 用该号；**9（PLC P2=10）= 上次成功模板 `m_vnTargetSearchSuccessPatIndex`**；其它→0。同步模式从起始号扫到 4；不同步每位置 [起始,4]。
- 候补搜索不看 `m_bEnableSearchCindidate`（FTGT 看）。
- 成功回复 `ReportTargetSearchResult(n, TRUE, -1)` → 上送候补号 −1+1 = 0；失败用缺省 0 → 上送 1；拍照后对位走 `ExecuteAlignAfterFOBCAndFTGC(n, vnPos, 2)`（43603）。
- 失败时多目标 OK 标志置 FALSE（与 FTGT 相反）。

### 14. FGTC 单位置目标定位取像素偏差（17307–17810）

分发：`(nPos = P1-1, nPat = P2-1, n)`。单位置，`nPos ∈ [0,N)`。候补：未启用→模板 0；启用→起始同 FTGC 规则，**结束号 = TARGETCANDIDATENUM（5，不是 4）**。重试每次先 `Sleep(延时)`。成功后（`m_bSaveAlignPos` 且非自动对位或首轮对位时 `SaveTargetPosInfo`）：

  cx = ⌊W/2⌋，cy = ⌊H/2⌋（`LONG` 整除），dX = x − cx，dY = y − cy，dD = 0；
  |dX| > 2cx 或 |dY| > 2cy → `eImageCenterSizeWarn` 失败，否则回复成功 (dX, dY, 0)。

不写目标轴位槽、不做多目标与距离/角度检查。

### 15. FTGG 取缓存目标坐标（17815–17982）

不拍照：直接取 `m_mpTargetMarkImagePos[P1-1]` 的 (x, y, θ)；位置越界或 |x|>W、|y|>H 失败。意图是把上一次 FTGT/FTGC 的目标像素坐标回给 PLC（坐标写进轴位寄存器）。实现有严重参数错位，见「疑点」。

### 16. FCNO 目标拍照并把对象设为图像中心（17986–19071）

分发：`OnlineAlnTargetSearchExFCNO(P1-1, n)`，PType==4（字符串协议）时带轴位。先 `SetDefaultObjectSearchMarkPos/TargetSearchMarkPos(TRUE)`。位置码：1–4→单位；5→全部（`OnSerialCameraAlignerTargetSearchExFCNO(n)`）；12→后半（注释写「前一半」，代码是后半）；≥257→掩码；结果同时赋 `m_bTargetMarkSearchSucceed` 与 `m_bObjectMarkSearchSucceed`。

单位置实现：写 `SetTargetPlatformPos` / `SetTempTargetPlatformAxisPos`（不写 MultiEx/多目标槽）；候补无同步分支（[0,4]）；成功后 `SetTargetMarkSearchResults` + `SaveTargetPosInfo`；**把对象位置设为图像中心** (⌊W/2⌋, ⌊H/2⌋, 0)，`SetObjectMarkSearchResults`，非自动对位或首轮时 `SaveObjectPosInfo`；回复 `ReportTargetSearchResultFCNO`（19959）。效果：后续对位把目标 Mark 移到相机视野中心。

全部位置实现（18582 起）：要求 `m_nCamNum>0`；曝光对全部 N 个位置；轴位写全部 N 个目标槽；候补含同步分支；手动搜索成功也报成功；分离时单应映射整个后半——后续步骤在下一分片。

### 17. 跨指令状态（本段读写）

| 状态 | 写入者 | 读取者 / 含义 |
|---|---|---|
| `m_mpTargetMarkImagePos`（每位置目标像素坐标+OK） | FTGT/FTGC/FGTC/FCNO/FTOC；FCLB/FCBS 结束把 nRem 位置 NG | FTGG；对位库 `SetTargetMarkSearchResults` |
| `m_bTargetMarkSearchSucceed` | FTGT/FTGC 入口、FCNO、FTOC；FCLB/FCBS 置 FALSE | FAAC 等「先拍目标」判断（分片 01） |
| 目标轴位槽 `SetTargetPlatformPos` / `Temp…` / `_MultiEx` / `TempMuti…` | FTGT/FTGC（全部四种）、FCNO（前两种） | 对位计算用拍目标时的轴位；`m_bTargetPosSame` 时下次拍照直接复用 |
| 多目标 `m_vMutiTargetMarkImagePos[k]`、`m_vbMutiTargetMarkOK[k]`，k=`m_nMutiTargetCurIndex` | FTGT/FTGC | 对位时取槽（分片 01） |
| `m_vnTargetSearchSuccessPatIndex[pos]` | SearchMark（别处） | FTGC/FGTC 起始模板=9 |
| `m_vnTarget/CalibSearchStart/EndPatIndex[pos]` | 每次搜索前设 | SearchMark 的模板区间 |
| `m_nCheckTargetDistanceIndex` | FTGT（19/20，结束清 0） | `CheckTargetDistance` |
| 扩展号 `SetAlignExProductIndex` | FTGT/FTGC/FCPR/验证模式 | 全局对位扩展上下文 |
| `m_bGetAutoCalibrateBaseAxisSucceed` | FCBP 类型 1 | 关联计算前提 |
| `m_bIsFirstCalibPos` | 二维码标定走位 k==0 | 二维码搜索 |
| `m_AlignerAxisInfo.m_vdAxis` | FTGC | 其它模块 |
| 持久化 | `SaveCalibratedInfoToCurProduct`、`SaveTargetPosInfo`、`SaveObjectPosInfo`、`Save*FitInfo`、`SaveCalibDataInfo` | 产品配置文件 |

## 接口与调用关系

**被谁调用**：
- WorkThread 分发器（分片 01）：`OnlineFCPRCalibrate`(1585)、`OnlineFCBPCalibrate`(1683)、`OnlineFCARCalibrate`(1817)、`OnlineAlnTargetSearchExFTGT`(1961)、`OnlineAlnTargetSearchCandidateExFTGC`(2306)、`OnlineGetTargetImagePosFTGG`(2535)、`OnlineAlnSearchExFGTC`(2558)、`OnlineAlnTargetSearchExFCNO`(2594)；FCLB/FCBS 经 `OnlineCalibrateFCLB`（7721）/ `OnlineCalibrateFCBS`。
- `OnlineCalibrateFCLB` → `OnlineCalibrate_CheckByAxisMove`（7890、7914）、`OnlineSingleCameraCalibrateFCLB_WholeDmCode`；`OnlineMulPosCameraCalibrateFCLB` → `ExcutePlatformCalibrateRefine`（7667）。
- `OnlineAlnSearchCandidateExFTOC`（23900）→ `OnlineAlnObjectTargetSearchCandidateExFTOC`。
- `ExecuteAlignAfterFOBCAndFTGC`（43603，43677–43687）→ `ReportTargetSearchResultFTGCALGOrACO`；`ExecuteAlignAfterFOBJAndFTGT`（43699，43749–43754）→ `ReportTargetSearchResultFTGTALGOrACO`。

**调用谁**（定义在别处）：
- 基类 `vsBaseVisionAlign.cpp`：`ExecuteCalibrate`(37490)、`ExecuteCopyCalibrateData`(37512)、`SetSameCalibrateInfo`(37820)、`ExecuteCalibrateTarget`(36906)、`ExecuteCalibrateWholeDmcodeMarkPosInfo`(52424/52442)、`ExecuteCalibrateFCBS`、`ExecuteCalibWholeDmCodeBoardImgToBoard` / `ExecuteCalibrateWholeDmcodeBoardBoardToPlat` / `ExecuteCalibWholeDmCodeBoard`、`SearchMark`、`SnapSearchImage`、`CameraExposureSetting`、`ExcuteManualSearch`、`SetPlcManualSearch`、`Commuciate*`（读写轴、走位、相机轴）、`CommunicateSendWriteRegStr`、`SetVisionPlatformTrigger`。
- 对位库 `m_pAlignerTool`：`GetCalibPlatformMovePosNum`、`GetCalibPlatformRefineMovePos`、`SetCalibPlatformRefineMoveSearchResult`、`ExecuteCalibratePlatformRefine`、`ExecuteDisCorPoint`、`SetCalibCamPlatformPos`、`SetCalibCamAxisPlatformAxisPos`、`SetCalib{Target,Object}Fit{,Real}PlatformPos`、`ConvertTarImgPosToObjImgPosUsingImageHomographyProject`、`SetAlignExProductIndex`。
- 本文件其它分片：`SerialCameraCalibAlignerTargetSearch`(35856)、`GetCalibAlignerTargetPlatformAxisPos`(37877)、`OnSerialCameraAlignerObjectSearchCandidateExFOBC`(21729)、`OnSerialCameraAlignerObjectSearchCandidateExFTOC`(25041)、`ReportTargetSearchResultFCNO`(19959)、`OnSerialCameraAlignerTargetSearchExFCNO(vector,int)`(19272)、`ReportObjectSearchResultFOBC`；`vsXYDVisionAlignCheck.cpp:14 CheckTargetDistance`；`vsXYDVisionAlign_Ex.cpp:4947 OnlineSetAllCamAxisPosInPorcess`。
- 协议 `CCommProtocolXYDFast`：各 `PackRePlc*` / `PackRe*`（见第 2 节表）。

## 复刻要点

1. **位置码表原样搬**（第 7、11、12、13、16 节）：FTGT/FTGC/FCNO 的 `P1-1` 解码，`≥256` 掩码 = PLC 值 −256；FCBP 先判 `< N` 单位再判特殊码；FTOC 10 位置表与圆孔权重阈值 1e-6；FCPR `≥49` 的「全部位置 + 扩展号 = P1−50」。
2. **回复规则**：只有 `m_bTargetSearchTest`（分发器置位）时目标族才回；RW 模式（`m_bReadWriteAxisPosWithCmd`）FCLB/FCBS/FTGT/FTGC 不单独置触发，FCPR/FCBP/FCAR/FGTC/FTGG 总是置触发；FGTC/FTGG 先写坐标寄存器后写结果；拍照后对位时轴位与结果的先后顺序按第 2 节表。
3. **FTGC 回复候补号**：成功 0、失败 1（字符串协议可见）；寄存器双字模式实际只写 0/−1。
4. **标定时序**：每点 `Sleep(100)` + `m_nSearchDelayTime`；求精每点 `Sleep(500)` + 延时，恰好 3 点；求精只对对象（nMarkType=1）+ XYD 类平台，次数 `GetPlatformCalibRefineTime()`。
5. **相对位移标定**仅 X1X2Y/XY1Y2/X1X2Y1Y2；UVW 在 k=9、10 先回第 0 点（首期 XYD 不触发，但协议兼容时保留开关）。
6. **畸变校正**：非二维码模式且 `m_nEnableDisCor` 时把**校正后的点**交标定；二维码模式不另校。
7. **标定后清目标**：FCLB/FCBS 完成必须把该位目标置 NG、`m_bTargetMarkSearchSucceed=FALSE` 并存盘。
8. **FCBS 三步式**：0 采 XY、1 采 D（目标模板）、2 计算保存；分离工位位置自动 +N/2。
9. **FCPR 读数顺序**：先 N 个小轴后 N 个大轴；单位置 `[0]` 小轴 `[1]` 大轴；位置归属规则（分离：后半目标/前半对象；不分离：两边都写）；类型 0/3 才进标定数据。
10. **FCAR 下标**：`[0]` 对象小、`[1]` 目标小、`[2]` 对象大、`[3]` 目标大；基准注册同时覆盖实时。
11. **对象基准位公式**（第 10 节）含轴方向符号；只改 X/Y。
12. **FGTC/FCNO 的图像中心**用整数 ⌊W/2⌋、⌊H/2⌋；FGTC 结束模板号是 5（与别处 4 不同，越界与否取决于 SearchMark 内部）。
13. **验证模式**九宫格顺序、正反转、直线驱动换算公式（第 9 节）。
14. **轴位复用**：`m_bTargetPosSame` 时目标拍照不读 PLC，复用已存轴位。
15. 候补「成对同步」：所有位置共用同一模板号逐个试，第一组全成功即停；不同步时各位置独立在区间内找。

## 疑点与缺陷

1. **FTGT 永远回复到通信口 0**：头文件声明 `OnlineAlnTargetSearchExFTGT(int nCommIndex, int nPosIndex, int nExProductIndex = 0)`（`vsXYDVisionAlign.h:200`），定义却是 `(int nPosIndex, int nExProductIndex, int nCommIndex)`（14052）；分发器只传两个实参（1961），于是定义里的 `nCommIndex` 恒取缺省 0。双通信口时口 1 的 FTGT 结果会写到口 0。
2. **FTGG 参数整体错位**：多处调用 `ReportGetTargetImagePosFTGG(TRUE, X, Y, D)`（17831、17840、17849、17858、17867、17893），而签名是 `(int nCommIndex, BOOL bResult, X, Y, D)` → 实际 `nCommIndex=1`、`bResult=(int)X`（截断，|X|<1 视为失败）、上送 X 字段=图像 Y、Y 字段=角度、D=0。单口现场会写到未配置的口 1，PLC 收不到回复；前置检查失败分支也报「TRUE」。只有越界分支（17883）参数正确。复刻按意图实现，并与用户确认现场 PLC 是否实际依赖 FTGG。
3. **FCAR 单独注册目标或对象必越界**：P1=1/2 只分配 2 个元素，却访问 `at(3)` / `at(2)`（13048–13049、13057–13058、13201–13209）→ `std::out_of_range` 异常。实际只有 P1=0 可用。
4. **不回复即返回**（PLC 会等到超时）：FTGT/FTGC/FCNO/FTOC 位置码非法（14331–14338、16260–16267、18032 后无 else、15947–15954）；FCNO 非法码还返回陈旧的 `m_bTargetMarkSearchSucceed`；FCLB_WholeDmCode 位置越界（8890–8896）；FCBP 非分离工位（12558–12564）；FCAR 参数非法（12922–12926、13248–13249）；FCBS_WholeDmCode 平台类型不符（11171–11177、11240–11244）；验证模式多处。
5. **回复类型错用**：FCBS_WholeDmCode 多个失败分支发的是 FCLB 回复 `ReportCalibResult`（11078、11100、11121、11153、11195、11205、11215、11716）；FCAR 未启用时发 FCPR 回复（12876）；FTGC 入口前两项检查失败发 `ReportObjectSearchResultFOBC` 且以 `m_bObjectSearchTest` 为条件（15964、15974），FTGC 实际置的是 `m_bTargetSearchTest`，结果是不回复。
6. **重复回复**：求精内部驱动失败已 `ReportCalibResult(FALSE)`（9726），上层又发一次（8701）。FTGT 距离检查失败不看 `m_bTargetSearchTest` 直接回复（14928）。
7. **FTGT 失败却标多目标 OK**：失败分支 `m_vbMutiTargetMarkOK[k]=TRUE`（14983），FTGC 同处是 FALSE（16978）。多目标对位可能用到失败的目标。
8. `ExecuteCalibrate_CopyInfo_SingleCamera(nCommIndex, nCalibPos, nCommIndex)`（11129）把通信口号当 nMarkType 传（该参数函数内未用，无实害）。
9. FCBP 取标定相机用 `GetPosCameraIndex(nCalibPos / N)`（12600）——除法得到的是扩展号，非扩展时恒为位置 0 的相机；位置码 27（PLC 28）在 N=8 时得到空位置列表。
10. FCBS 非二维码模式 `nMarkType==5` 通过了类型检查但搜索模式表为空（10632–10646），行为未定义。
11. FCLB_WholeDmCode 的 `nMarkType==5` 先计算后仍进入走位循环（8925–8968 之后无 return），是否真走位取决于 `GetCalibPlatformMovePosNum(5)`（对位库，未核）。
12. FCPR 类型 0/1/3/4 的 NULL 检查对象是刚 new 出来的指针，形同虚设；FCPR 范围检查不看 `m_bEnableMultiCalibExtension`，扩展关闭时仍按 (MaxNum+1)·N 放行；类型 3 的扩展判断用 `m_nMultiCalibExtensionMaxNum` 非零而非启用开关。
13. 验证模式驱动失败时 `pPlatformAxisPos`、`pPlatformXYDAxisPosMove` 泄漏（13665–13670）；日志循环条件 `it<nPosIndex` 用的是循环外残值（13705）。
14. 多处 `vpPlatformAxisPos`（`GetCalibPlatformAxisMovePos` 返回）从未释放，需看该函数是否返回内部指针（未核）。
15. FGTC 结束模板号用 `TARGETCANDIDATENUM`（17506、17564），其它函数用 `TARGETCANDIDATENUM-1`，可能越界一格。
16. FTGT/FTGC 的扩展号上限 `MaxNum+1`（14081、15994），比标定侧 `MaxNum` 多一格。
17. FCNO 码 12 注释「前一半」与代码「后半」不符（18019）；FTGT 位置码 0–3 在 8 位置分离工位上是对象相机（注释写「编号 0～3 的相机中的一个」）。
18. FCBS 分发器注释（分片 01 记作「1 压头目标/0 玻璃对象/2 计算」）与本段状态栏文案「0 XY 平移 / 1 D 旋转 / 2 计算」含义不同；以代码为准：1 用目标模板做 D 轴旋转采集。
