# process-04 联得(LianDe)定制流程：工作线程 / 拍照 / 对位 / 标定 / 拾取 / 换型复位（vsXYDVisionAlign_Liande.cpp 第 1–9754 行）

> 源文件：`VisionASM10/vsXYDVisionAlign_Liande.cpp`（UTF-8 BOM，全文件 11522 行，本分片 1–9754）。下文“L数字”均指该文件行号；引用其它文件时写全名。
> 本分片是联得定制（寄存器协议、`m_bEnableCommCustomization=TRUE`）的**全部在线指令执行体**：指令分发线程 + SNAP(FOBC/FTGC/拾取拍照) + FACO(对位/拾取取料) + FCLB(先拍后移标定) + FSPC + FRST + 心跳。FCHB/FCCI/FPRD/手动搜索的实现在 process-05（L9755 之后）。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `#ifdef _DEBUG … DEBUG_NEW` | 16–20 | MFC 调试 new 宏 |
| `void VCRemoveFile(CString)` 声明 | 22 | 外部函数前置声明（日志写完后调用，见疑点） |
| `vcXYDVisionAlign::WorkThread_LianDe` | 25–772 | 每个通信口一个工作线程：心跳、轮询 PLC 指令、按指令码分发、挂起/退出写状态 |
| `vcXYDVisionAlign::GetSearchMarkPos` | 776–819 | 把十进制“位置码”(如 12、345、78、10)拆成 0 基位置索引列表并校验 |
| `vcXYDVisionAlign::ResetSymbol` | 821–863 | FRST 复位：清标定计数与标定图像点、按基准选项清对象/目标拍照状态 |
| `vcXYDVisionAlign::ResetMarkImgStatus` | 865–965 | 拍照前：若检查模式开启且上一轮所有点均 OK，则清空该侧状态（开始新一轮） |
| `vcXYDVisionAlign::OnlineAlnObjectSearchCandidateExFOBC_LianDe` | 968–1073 | 对象拍照(FOBC)入口：安全检查、读产品ID、解码位置、调用串行搜索 |
| `vcXYDVisionAlign::OnSerialCameraAlignerObjectSearchCandidateExFOBC_LianDe` | 1078–1883 | 对象拍照主体：曝光→取轴位→延时→采图→候补模板搜索→重试→手动→检查→回复 |
| `vcXYDVisionAlign::ReportObjectSearchResultFOBC_LianDe` | 1885–1942 | 写对象拍照结果寄存器 + 置视觉触发位 |
| `vcXYDVisionAlign::SingleCameraAlignerObjectSearchExFOBJ_LianDe` | 1945–2211 | 单位置对象搜索（无 PLC 回复）；**无调用者，死代码** |
| `vcXYDVisionAlign::GetCalibAlignerBenchPickPlatformAxisPos_LianDe` | 2213–2312 | 读当前轴位存为拾取基准 `m_BenchPickPlatformAxisPos`；**无调用者，死代码** |
| `vcXYDVisionAlign::OnlineAlnTargetSearchCandidateExFTGC_LianDe` | 2315–2490 | 目标拍照(FTGC)入口：扩展号校验、解码位置、78 位置特殊清状态 |
| `vcXYDVisionAlign::OnSerialCameraAlignerTargetSearchCandidateExFTGC_LianDe` | 2495–3292 | 目标拍照主体（与对象对称，含分离相机单应映射显示） |
| `vcXYDVisionAlign::ReportTargetSearchResult_LianDe` | 3294–3335 | 写目标拍照结果 + 触发位 |
| `vcXYDVisionAlign::SetVisionPlatformTrigger_LianDe` | 3338–3362 | 写“视觉指令触发寄存器”(base+0100)=1 |
| `vcXYDVisionAlign::CommParamGetPlatformAxisAbsPos_LianDe` | 3366–3377 | 取指令参数里携带的轴位（协议对象缓存 `m_CurPlatformXYDAxisPos`） |
| `vcXYDVisionAlign::CommuciateGetPlatformAxisAbsPos_LianDe` | 3379–3586 | 读 PLC 当前轴位寄存器(base+0018 起 3 个值) |
| `vcXYDVisionAlign::CommuciateDrivePlatformAxisMove_LianDe` | 3589–3927 | 写标定下一目标轴位（只写不等到位） |
| `vcXYDVisionAlign::OnlineAlignFACO_LianDe` | 3931–3950 | FACO 包装，转调 Ex，恒返回 TRUE |
| `vcXYDVisionAlign::OnlineAlignExFACO_LianDe` | 3952–5041 | 对位主体：状态检查、尺寸角度检查、分区补偿、ExecuteAlign、超限、精度判定、回写、CSV |
| `vcXYDVisionAlign::OnlineAlignMulExFACO_LianDe` | 5043–5639 | 函数体全部注释，仅 `return TRUE`；死代码 |
| `vcXYDVisionAlign::ReportAlignResultFACO_LianDe` | 5641–5713 | 写对位轴位 + 写结果块(含触发位) |
| `vcXYDVisionAlign::ReportAlignResultFACOOver_LianDe` | 5715–5796 | 同上，但 `bOver==1` 时结果码=3（未达精度，需再移动） |
| `vcXYDVisionAlign::OnlineCalibrateFCLB_LianDe` | 5801–6060 | FCLB 入口：切软触发、隐藏 GUI、调单步标定、按计数决定回复码、恢复触发 |
| `vcXYDVisionAlign::OnlineSingleCameraCalibrateFCLB_LianDe` | 6062–7280 | “先拍照再移动”的单步标定：每条 FCLB 拍一点并下发下一点轴位，最后一点做标定计算 |
| `vcXYDVisionAlign::ReportCalibResult_LianDe` | 7282–7342 | 标定回复：1=完成 2=失败 3=继续移动 |
| `vcXYDVisionAlign::OnlineAlignExFALP_LianDe` | 7346–7709 | 单头拾取：拍照阶段(搜索/空盘)或计算阶段(对位-拾取基准) |
| `vcXYDVisionAlign::ReportObjectSearchResultFALP_LianDe` | 7711–7750 | 拾取拍照回复：取料方式、结果、换盘信号 |
| `vcXYDVisionAlign::ReportAlignResultFALP_LianDe` | 7752–7811 | 单个拾取轴位回复；**仅被注释代码引用，死代码** |
| `vcXYDVisionAlign::OnlineSearchAndAlignMultiFALP_LianDe` | 7814–8523 | 双头拾取 SNAP：空盘/搭边检测→多结果按夹爪分配→逐个对位→缓存结果 |
| `vcXYDVisionAlign::OnlineRepoAlignMultiFALP_LianDe` | 8525–8601 | 双头拾取 FACO：把 SNAP 缓存的多组轴位一次回写 |
| `vcXYDVisionAlign::ReportAlignResultMultiFALP_LianDe` | 8603–8665 | 多组拾取轴位 + 结果块 + 触发位 |
| `vcXYDVisionAlign::OnlineEmptyTrayAndDisInspect_LianDe` | 8668–8748 | 灰度矩形检测工具做空盘/搭边计数 |
| `vcXYDVisionAlign::OnlineSetProductIndex_LianDe` | 8750–8873 | FSPC 换型 |
| `vcXYDVisionAlign::ReportSetProductIndexFSPC_LianDe` | 8875–8927 | FSPC 回复 |
| `vcXYDVisionAlign::SendResetResult_LianDe` | 8929–8968 | FRST：ResetSymbol + 隐藏 GUI + 回复 |
| `vcXYDVisionAlign::ReportResetResult_LianDe` | 8970–9022 | FRST 回复 |
| `vcXYDVisionAlign::SendCommConnectStatus_LianDe` | 9025–9061 | 心跳：交替写 1/0 到 base+0010 |
| `vcXYDVisionAlign::ExecuteAlignAfterFOBCAndFTGC_LianDe` | 9064–9699 | “拍照后直接对位”：对象拍照成功后立即算对位并回写（替代 FOBC 回复） |
| `vcXYDVisionAlign::OnlineAlignExFACOAfterSearch_LianDe` | 9701–9754（**本分片只到函数开头**，余下在 process-05） | 拍后对位的计算体；开头置 `m_bContinueAlign=FALSE`、设扩展号、按虚拟位置模式求对象/目标 OK |

引用的外部宏（非本文件定义，供复刻取值）：`PLC_QUERY_PERIOD_TIME=80`ms、`HEART_BEAT_CYCLE_TIME=1500`ms（vsBaseVisionAlign.h:39-40）；`OBJECTCANDIDATENUM=TARGETCANDIDATENUM=5`（vsAlignToolDef.h:24-25）；`EXTRA_GRAPHICS_NUM_POS=25`（vsBaseVisionAlign.h:129）；寄存器偏移见 RegisterAddressDef.h:136-160（下文“协议速查”）。

## 工作原理

### 1. 工作线程与指令分发（WorkThread_LianDe，L25–772）

- 启动：`vsXYDVisionAlign.cpp:30799-30823`，当 `m_pPlatformInfo->m_bEnableCommCustomization` 时用本线程替代标准 `WorkThread`；通信口 0 必建，`m_bEnableMultiComm` 再建通信口 1。两个线程**共享同一个 vcXYDVisionAlign 对象**（拍照状态、标定计数等全部共用）。
- 启动延时 `Sleep(2000)`（L47），每圈末 `Sleep(5)`（L720）。
- 每圈顺序（L58–720）：
  1. 若正在执行“固定目标关联验证/尺寸验证”（`m_bIsExecuteFixTargetCheck||m_bIsExecuteSizeCheck`）直接 `continue`（**无 Sleep，忙等**，L67-71）。
  2. 未挂起时：手动搜索弹窗/产品管理/主界面调曝光期间 `Sleep(2)` 跳过（L79-83）；恢复运行后首圈重新读平台选项（L86-90）。
  3. 仅通信口 0：按小时切换数据记录文件（L93-106）。
  4. **心跳**：距上次 >1500 ms 时 `bHeart` 取反；PLC 寄存器协议下 `ReOpenComm` 成功且 `m_bVisionOnLineStatus` 时调用 `SendCommConnectStatus_LianDe(nCommIndex,bHeart)`（L110-160）。共享通信口时只有令牌持有者/并行模式才写。
  5. 仅通信口 0：逐相机检查掉线，掉线则 PostMessage 并 `Sleep(2000)`（L163-173）。
  6. **收指令**：非手动触发模式下 `SetReadWriteAxisPosWithCmd(optionInfo.m_bReadWriteAxisPosWithCmd)`，清翻译缓存，`ReceiveCommPlcReg(sysWorkCmdType,nCommIndex)`；共享非并行时没收到指令就交出令牌（L177-218）。手动触发模式仅通信口 0 解析文本指令（L226-230）。没收到则 `Sleep(80)` 再轮询（L236-240）。
  7. 收到后：`InitErrCode`、`SetErrCodeCmd`；若在自动标定显示中且指令不是 FCBP，则关标定图形（L267-271）。
- **指令分发表**（L277-630）：

| 指令枚举 | 日志标签 | 参数取法 | 执行体 |
|---|---|---|---|
| `eCmdLianDeTargetObject` | SNAP | `P1`=位置码，`P2`=1对象/2目标/其它→对象，`nP3`=“是否对位”(仅记日志，未使用)；`m_bReadWriteAxisPosWithCmd` 时 `P3,P4,P5`=X/Y/D 轴位并置 `m_bCmdParamAxisPosEanble` | 拾取工位：单头 `OnlineAlignExFALP_LianDe(c,0)`，开扩展(`m_bEnableMultiCalibExtension`)则双头 `OnlineSearchAndAlignMultiFALP_LianDe(c,0)`；非拾取：P2=2→FTGC(扩展号传 **-1**)，否则 FOBC。非拾取时先置 `m_bTargetSearchTest=m_bObjectSearchTest=TRUE`（=需要回复 PLC）。结束 `m_nManualTargetSearchIndex=P1`、`m_nAlignType=-1`（L282-376） |
| `eCmdLianDeFACO` | FACO | `P1-1` 算出补偿号但**未使用**（L382） | 拾取：单头先 `m_nAlignNum_Ex=1` 再 `OnlineAlignExFALP_LianDe`；双头 `OnlineRepoAlignMultiFALP_LianDe`。非拾取：`OnlineAlignFACO_LianDe(c,0,0,0,0)`（补偿/基准补偿/扩展/固定目标补偿全 0）（L378-411） |
| `eCmdLianDeCalibrate` | FCLB | 标定类型**写死 1(对象)**；`m_CALBParam.P2`=位置码；`m_nPType==5` 时 `P3..P5` 为轴位 | `OnlineCalibrateFCLB_LianDe(P2,1,c)`（L488-520） |
| `eCmdLianDeFSPC` | FSPC | `P1-1`=品种号(0基) | `OnlineSetProductIndex_LianDe`（L524-546） |
| `eCmdLianDeFRST` | FRST | 无 | `SendResetResult_LianDe`，界面报 OK（L548-561） |
| `eCmdLianDeFPRD` | FPRD | 无 | `OnlinePLCTriggerAxisPosRead`（process-05）（L564-581） |
| `eCmdLianDeFCHB` | FCHB | `P1`=位置码（**不减 1**，交给 GetSearchMarkPos 解码），起始模板固定 0 | `OnlineInspectCandidateExFCHB_LianDe`（L583-599） |
| `eCmdLianDeFCCI` | FCCI | `P1-1`,`P2-1` | `OnlineCopyCalibrateInfo_LianDe`（L601-617） |
| `eCmdUnknow` | — | — | 报 `eCmdCommCommandUnknow`，**不回复 PLC**（L620-626） |
| RGST | — | 整段注释（L412-486） | 原意：按对象/目标基准选项注册基准 |

- 每条指令后 `SaveImageIndexInfo()`，共享非并行模式交令牌（L632-644）。
- **挂起分支**（L647-718）：通信口 0 释放标定临时图像点 `m_vvpMarkImagePos`、`m_nCurCalibrateIndex=0`；只写一次视觉状态寄存器 = `eVsConneted_EX`(=0)。**线程退出**时同样写 0（L723-768）。

### 2. 位置码解码 GetSearchMarkPos（L776–819）

把 `nPosIndex` 用 `%d` 转字符串后逐字符取：字符 `'1'` 后紧跟 `'0'` 时取两位“10”；每段 `atoi` 后 >0 则推入 `段值-1`，0 被丢弃；最后任一索引 ∉ [0, m_nPositionNum) 返回 FALSE。
例：12→{0,1}；345→{2,3,4}；78→{6,7}；10→{9}；110→{0,9}；20→{1}；负号 `'-'` 被当 0 丢弃（-5→{4}）。**0 或空串得到空列表且返回 TRUE**（见疑点）。FOBC/FTGC/FCLB/FCHB 共用此规则——同一条指令可同时拍多个位置/多相机。

### 3. 拍照状态机（跨指令状态）

- `m_mpObjectMarkImagePos` / `m_mpTargetMarkImagePos`：每个位置一个（图像坐标 x,y,θ + OK 标志）。多条 SNAP 分批（如先 12 再 345）**累积**到同一结构，FACO 时检查“全部 OK”。
- 清空时机：
  - 任一拍照失败（含检查失败）→ 该侧 **全部位置** `ResetAllMarkImagePosState(FALSE)`（L1095 等十余处、L2515 等）。注释说明（L1074-1077、L2491-2494）：避免“345 成功、12 失败后再拍 234 时提示先拍照成功”的错配，于是失败即整轮作废。
  - 拍照前 `ResetMarkImgStatus`（L865-965）：对象位置集合 = 分离相机? [0,N/2) : [0,N)，目标 = 分离? [N/2,N) : [0,N)。**仅当**当前产品检查信息 `m_bCheckTargetAndObjectDis && m_bCheckObjectDis` 都开启，且该侧所有位置都 OK 时清空并存盘；否则不动（L905-909）。
  - FTGC 第一个位置为 6 或 7（即 PLC 位置 7/8）时无条件清空全部目标状态（联得 B7 7+7 专用，L2453-2458）。
  - FACO 成功后：`!m_bBenchObject` 清对象、`!m_bBenchTarget` 清目标（L4999-5011）；FRST 同（L845-860）。
- `m_vpObjectPlatformAxisPos[pos]` / `m_vpTargetPlatformAxisPos[pos]`：拍该位置时的平台轴位（对位库用其把图像点转平台坐标）。
- `m_vnObjectSearchSuccessPatIndex[pos]`：上次成功的候补模板号（起始模板 = 9 时从它开始）。

### 4. 对象拍照 FOBC（L968–1883）

入口（L968-1073）：`CheckSysParamIsSafe`/`CheckProductIsSafe` 失败时，仅当 `m_bObjectSearchTest` 为真才回复 FALSE。多标记点模式（Mode1/Mode2）只搜位置 0；否则 `GetSearchMarkPos` → 越界回复 FALSE“位置参数超限” → `ResetMarkImgStatus(eObjectSearch)` → `SetDefaultObjectSearchMarkPos(TRUE)` → 串行搜索。若 `m_DataRecord.m_bImageName` 先读产品 ID，读失败**直接 return、不回复 PLC**（L1010-1020）。

串行搜索主体步骤（L1078-1883）：
1. 检查：系统参数、产品、相机采集中、对象搜索工具有效、位置数>0（`eCmdParamIsError`）。
2. 曝光：`m_bEnableSearchShutter` 时 `CameraExposureSetting(vnPos, eObjectSearchCameraExposure, nStartPatIndex)`，失败只报警不中断（L1177-1196）。
3. **取轴位**（L1199-1246），优先级：
   - `!m_bAskStagePosEachMove && m_bAutoAlign && m_nAlignTime>1` → 用 `m_CurPlatformAxisPos`；
   - `m_bObjectPosSame`：自动且非首次且每次询问 → 通信读；否则用缓存 `m_vpObjectPlatformAxisPos[vnPos[0]]`（空则失败）；
   - `m_bCmdParamAxisPosEanble`（SNAP 带轴位）：自动非首次 → 通信读，否则 `CommParamGetPlatformAxisAbsPos`（注意是**非 _LianDe 的基类版**）；
   - 否则 `CommuciateGetPlatformAxisAbsPos_LianDe` 通信读。
   - XY+D 平台(`ePlatformXYPD`)自动非首次：D 不累加，用缓存对象角度覆盖（分离且 `m_bTargetAngleMulAlignerXYPD` 除外）（L1257-1279）。
   - 写入：每个位置 `SetTempObjectPlatformAxisPos_MultiEx`、`SetObjectPlatformPos`，手动或自动首次再 `SetTempObjectPlatformAxisPos`；多标记点且位置 0 时复制到 1..(分离? N/2 : N)-1；`m_AlignerAxisInfo.m_vdAxis[0..2]=X,Y,D`。
4. **拍照延时**（L1364-1399，拾取且“检测与搜索同图”时跳过）：自动对位且启用延时2 → 首次 `ObjectSearchDelayTime`、之后 `ObjectSearchDelayTime2`；其余情况一律 `ObjectSearchDelayTime`（ms，产品对位参数）。
5. 隐藏结果图形；`SnapSearchImage(vnPos)` 采图（拾取同图时跳过，复用空盘检测那张图）。
6. **候补模板搜索**（L1450-1546），`SearchMark(vnPos, eObjectSearch)`：
   - 未启用候补：每位置起止模板 = 0；
   - 启用候补且“成对同步”且非多标记：j 从起始模板到 4 逐个试，j>0 未启用的跳过，**所有位置同用模板 j**，一成功即停；
   - 否则每位置区间 [起始, 4] 一次搜完（工具内部逐个试）。
   - 起始模板：`nStartPatIndex∈[0,5)` 用之，=9 用上次成功号，其它=0。
7. 失败重试：`m_bSearchTimes` 时最多 `m_nSearchTimes` 次“重新采图+同样搜索”（L1548-1679）。
8. 仍失败且 `m_bManualAfObjSearchFail` 且非多标记：可选先写 PLC“弹出手动框”（`SetPlcManualSearch_LianDe(c,TRUE)`），`ExcuteManualSearch_LianDe(1,vnPos)`，再写关闭（L1682-1703）。
9. GUI、VDB 存图。
10. 成功（L1732-1860）：`SetObjectMarkSearchResults(m_mpObjectMarkImagePos)`（**送进对位库**），扩展缓存，手动/首次存盘，`SaveImageSearchMarkPos`；若 `!m_bExeObjectCheckModeWhenAlign`（拍照时检查）：`CheckObjectDistance`（尺寸）→`CheckObjectAngle`→（恰 2 个位置时）`CheckObjectAngle_TwoPosition`，任一失败回复 FALSE 并清全部对象状态；若 `m_bEnableAlignAfterSearch` → `return ExecuteAlignAfterFOBCAndFTGC_LianDe(c,1)`（不再发 FOBC 回复）；否则 `m_bObjectSearchTest` 时回复 TRUE。
11. 失败：回复 FALSE，仍把结果送对位库并存盘，然后清全部对象状态。

### 5. 目标拍照 FTGC（L2315–3292）

与对象对称，差异点：
- 入口开多标定扩展时校验扩展号：`m_bTargetSearchExProduct` 时须 ∈[0, MaxNum+1] 并 `SetAlignExProductIndex`；否则须 ∈[99,103]；不满足报 `eCmdParamIsError`（L2345-2383）。SNAP 传入 -1，故**开扩展的非拾取工位 FTGC 必失败**（疑点）。
- 多标记点只搜 (分离? N/2 : 0)。
- 取轴位只有三档：`m_bTargetPosSame` 用缓存；带轴位用 `CommParamGetPlatformAxisAbsPos_LianDe`；否则通信读（L2618-2643）。无自动对位分支。`SetTempTargetPlatformAxisPos` 每次都写；多目标 `m_bEnableMutiTarget` 另存 `SetTempMutiTargetPlatformPos`。
- 延时只有一个 `GetSearchDelayTime()`（L2726-2727）。
- 手动搜索 `ExcuteManualSearch_LianDe(0,…)`，开关 `m_bManualAfTarSearchFail`。
- 分离相机且 `m_bShowSepTargetPos`：对每个 OK 的目标位置用 `ConvertTarImgPosToObjImgPosUsingImageHomographyProject` 把目标图像点映射到对象图像，写入 `m_mpTargetMarkImagePos[pos-N/2]`（仅供显示）（L3044-3085）。
- 成功：送对位库、多目标缓存 `m_vMutiTargetMarkImagePos[m_nMutiTargetCurIndex]`、**每次都存盘**（L3133、L3215 两次）；拍照时检查 `CheckTargetDistance`/`CheckTargetAngle`/（2 位置）`CheckTargetAngle_TwoPosition`；回复 TRUE。**目标侧“拍后对位”被注释**（L3217-3221）。

### 6. 对位 FACO（OnlineAlignExFACO_LianDe，L3952–5041）

1. `SetAlignExProductIndex(nEx)`，`SetObjectInfoToAlignTool_MultiEx`/`SetTargetInfoToAlignTool_MultiEx`。
2. 判拍照完成（L3985-4062）：对位库开启位置虚拟模式时只看实拍位置——对象模式 0:{0,1} 1:{2,3} 2:{0,2} 3:{1,3}；目标模式 0:{4,5} 1:{6,7} 2:{4,6} 3:{5,7}（写死 8 位置布局）；否则要求所有位置 OK。多目标模式改用 `m_vbMutiTargetMarkOK[cur]` 并把缓存目标点/轴位送回对位库。
3. 检查失败都回复 FALSE：系统参数、对象工具有效、（仅 `#ifdef RELEASE`）相机采集、产品。
4. 在 `m_csAlignerOffset` 内把补偿号/基准补偿号/固定目标补偿号写入**产品参数与对位库参数两处**，并 `SetAlignPosSet`（自选点方式）（L4135-4149）。
5. 目标来源 `m_nTarInfoCommModeInDiffPC`：2=通过 PLC 读目标图像坐标+轴位（`CommuciateGetTargetImagePos`，位置须在 [N/2,N)）；1=读目标平台坐标（`CommuciateGetTargetPlatformPos`，`SetIsReadTargetPlatformPos(TRUE)`）；0=本机，要求目标已拍成功（`eTargetSearchErr`）。随后要求对象已拍成功（`eObjectSearchErr`）。
6. “对位时检查”模式（`m_bExeObjectCheckModeWhenAlign` / `m_bExeTargetCheckModeWhenAlign`）在此做尺寸/角度/两点角度检查（L4274-4339）。
7. 分区补偿（`GetAlignOffsetByArea().m_bEnable`，2 位置非分离）：取对象(或目标)两点中点 → `m_cVisionAlignGui.GetAlignOffsetByArea(mid)` 得补偿号，补偿号与基准补偿号同设（L4343-4378）。
8. CSV 表头（不存在时写）：`AlignResult{平台号+1}.csv`，列随 2v2/3v3/4v4/5v5、平台类型（UVW 列）与是否权重对位变化（L4434-4557）。
9. `ExecuteAlign()`（对位库）失败 → 回复 FALSE“对位失败”（L4565-4572）。
10. 结果量（L4580-4612）：
    - 目标补偿 (dx,dy)=`GetAlnTargetOffsetX/Y`，平台 X/Y 坐标方向为 `eDirectNegative` 时各自取反；
    - 产品偏差 `cpProduct=GetAlignProductOffset()`、平台偏差 `cp=GetAlignPlatformOffset()`，启用目标补偿时各加 (dx,dy)；用于界面与超限判断。
11. **超限**：`IsAxisMoveOverRun(cp)` → 把绝对轴位与偏移都**置 0** 后回复 FALSE（20240911，L4615-4645）。
12. 回写量：`pPlatformXYDAxisPos=GetAlignPlatformMovementResults()`（目标绝对轴位），`cpOffset=GetAlignPlatformPosOffset()`+(dx,dy)，并 `AddLastTargetOffsetForAln(pos)`（L4673-4684）。
13. **精度判定**（L4823-4924）：仅当四轴 X1X2Y1Y2 平台或选项 `m_bOneAlignPrecision`：`IsAlignPrecisionFinished()` 为假 → `ReportAlignResultFACOOver_LianDe(…,bOver=1)`（结果码 3，同时写轴位）、CSV 记 RETRY、**不清拍照状态**、返回 FALSE；否则结果视为成功。XYD + 未开选项时**不判精度**，一次即 OK。
14. 成功：`m_bAlignAccordingToPickEnable` 为假 → `ReportAlignResultFACO_LianDe(c,cpOffset,TRUE,pos,…)`；为真 → 基类 `ReportAlignPickReviseResultFACO`（带 `GetAlignPlatformPickRevise`）。CSV 记 OK，按基准选项清拍照状态，写 CSV。

### 7. 标定 FCLB——“先拍照再移动”（L5801–7342）

**时序**（每条 FCLB 只处理一个标定点，`m_nCurCalibrateIndex` 跨指令计数，记 n=`GetCalibPlatformMovePosNum(nMarkType)`，注释表明 n=12）：

```
PLC: 平台在基准位 → FCLB(P2=位置码)
视觉: idx==0 → 读轴位(或指令带轴位) → SetCalibPlatformPos(基准)
      列表 vp = GetCalibPlatformAxisMovePos(pos%N, type)（vp[0]=基准，长度须 = n）
      Sleep(100)+Sleep(标定参数 m_nSearchDelayTime) → 采图 → SearchMark(eCalibSearch)
      图像点(可选畸变校正 ExecuteDisCorPoint)压入 m_vvpMarkImagePos[i]
      idx < n-1 → 写下一点绝对轴位 vp[idx+1]（CommuciateDrivePlatformAxisMove_LianDe，不等到位）
      idx++ ; idx<n → 回复结果 3(继续)        ← PLC 移动到写入的轴位后再发 FCLB
      ……
      最后一点(idx 变为 n) → 每个位置 ExecuteCalibrate(m_vvpMarkImagePos[i], pos_i, type)
      → SetCurCalibratedInfo + SaveCalibratedInfoToCurProduct → (可选)自动复制标定数据
      → 清 m_vvpMarkImagePos → 回复 1(完成)，idx=0；未开搜索曝光则逐相机 UpdateCameraShutter+Sleep(50)
任一失败: idx=0，回复 2；入口失败时清 m_vvpMarkImagePos
```

- 入口（L5801-6060）：标定期间把涉及相机切到 `ePTNotTrigger`（软触发/连续），结束恢复原触发模式；拾取分离固定相机与普通工位都走 `OnlineSingleCameraCalibrateFCLB_LianDe`（标定验证/整板二维码分支被注释）。
- 单步体检查（L6064-6227）：标定类型须为 0、1 或 5；位置不得 ≥N（开扩展时 ≥N×(Max+1)）；`idx∈[0,n)`；分离相机且目标九宫格自动对位模式为 `eAlignDefort` 时位置须 < N/2。
- 二维码标定（`eCalibUseDmCode`/`eWholeDmcodeBoardCalib`）：仅 idx==0 时切 `eDmCodeSearchCameraExposure`；`m_bIsFirstCalibPos=(k-1==0)`；图像点直接取 `m_mpCalibMarkImagePos`（畸变在搜索内部处理）。
- 相对移动：`m_bCalibSendRelativePos` 且平台为 X1X2Y/XY1Y2 时带上一位置 `vp[k-1]` 供协议算相对量（L6791-6802）。
- 回复（`ReportCalibResult_LianDe` L7282-7342）：`nMoveMode=3` 当 `bResult && idx != GetCalibPlatformMovePosNum(0)`；结果码 = 3(继续) / 1(成功完成) / 2(失败)，写 base+0102 起 7 个值后再置触发位。

### 8. 拾取 FALP

**单头**（OnlineAlignExFALP_LianDe，L7346-7709），由 `m_nAlignNum_Ex` 区分阶段：
- =0（SNAP）：检查失败均回复“拾取拍照 FALSE”；不移动搜索(`!m_bPickMoveSearchMark`)时位置 1、2 的轴位必须相同（`ePlatformDifferent`），移动搜索时必须不同（`ePlatformSame`）；两位置轴位相同（固定相机/一次拍照）则在此执行对象串行搜索（多标记只搜 {0} 并查尺寸）。搜索失败先做空盘检测：`SearchMark({0}, eInspectSearch)` 模板 0..4，**检测成功=空盘** → 回复(FALSE, 取料方式 0, 换盘 1)；否则回复 FALSE；成功回复 TRUE。
- ≠0（FACO）：分区补偿 → `ExecuteAlign()` → 消费掉 `m_bObjectMarkSearchSucceed=FALSE` → 拾取基准 `B=BenchTargetMarkPickInfo->GetPickPlatformPos(0,0)` → 显示与超限判断用 `cp = 结果轴位 − B`（X、Y、D 分别相减）→ 超限回复 FALSE → **把对位库内部的结果轴位对象就地改成相对量** `结果−B` 后回写 `ReportAlignResultMultiFALP_LianDe(c,{结果−B},TRUE)`。

**双头**（SNAP=OnlineSearchAndAlignMultiFALP_LianDe L7814-8523；FACO=OnlineRepoAlignMultiFALP_LianDe L8525-8601）：
1. `OnlineEmptyTrayAndDisInspect_LianDe`（L8668-8748）：位置 0 用检测模板 0..4，延时 `ObjectSearchDelayTime`，采图（置 `m_bEmptyTraySnapFinished`），工具类型为 `eBaseRoughGrayRectSearchTool` 时读 `m_nCurProductNum/m_nEdgeProductNum/m_nEmptyProductNum`。
2. `m_bEnableEdgeTray` 且有搭边 → 回复(FALSE,0,0)；正常品数 <1 → 回复(FALSE,0,1)并 `m_bDoublePickExchangeTray=TRUE`。
3. 必须两位置轴位相同且开多标记点，然后对象串行搜索 {0}（同图模式下直接用空盘检测那张图）。
4. 定位结果数须等于检测正常品数（`eGrayRectInspectToolNumDiff`）；扩展数 Max+1 须 ≤2；定位工具须为 `eBaseRoughSpeciPickSearchTool`。
5. 对每个夹爪 e∈{0,1}：`SetAlignExProductIndex(e)`，在前 25 个结果里找第一个 `m_nResultPickIndex == e+1` 的结果；位置 0 = 主点，位置 1 = Mode1 辅助点 / Mode2 主点沿角度方向 100 像素的虚拟点 `p1 = p0 + 100·(cosθ, sinθ)`；送对位库→`CheckObjectDistance`→分区补偿→`ExecuteAlign(i)`。
6. 拾取基准按角度象限选：`a=|Norm(θ°)|`，a≤45→0，(45,135]→1，(135,225]→2，(225,315)→3，其余→0；`B=GetPickPlatformPos(GetPosNum()*e, 象限)`；输出 `结果轴位−B`；超限回复 FALSE；CSV 行 `Hand_{e+1}`。
7. 每爪仅取第一个结果；无结果的爪补一个全 0 轴位；合并为 `[爪1, 爪2]`。夹爪状态 `nStatus = (爪1有料?1:0) | (爪2有料?2:0)`；`m_bLastPickSetting` 时 `(正常品≤2 且 状态=3) 或 正常品≤1` → 置换盘。
8. SNAP 回复 `ReportObjectSearchResultFALP_LianDe(c,TRUE,nStatus,换盘)`，缓存 `m_vDoublePickXYDAAxisPos/m_nDoublePickStatus`，`m_bPickSearchFinished=TRUE`。
9. FACO：未完成 SNAP → `eFalpPickSearchFirst`“请先确保拍照已完成!”；否则直接回写缓存（多组轴位 + 状态 + 换盘），清 `m_bPickSearchFinished`。

### 9. 拍后对位（ExecuteAlignAfterFOBCAndFTGC_LianDe，L9064-9699）

对象拍照成功且 `m_bEnableAlignAfterSearch`：重算两侧全 OK 标志（不考虑虚拟模式）→ CSV 表头 → `OnlineAlignExFACOAfterSearch_LianDe(c,0)` → 回写量同 FACO（偏移加**未按方向取反**的原始目标补偿）。仅 `nObject==1 && m_bObjectSearchTest` 时回复：成功 → `ReportAlignResultAfterGrabOver_LianDe(…,TRUE,0)`；失败但 `m_bContinueAlign`（process-05 L10233：精度未满足而其它条件 OK）→ `(…,TRUE,1)` 即“需再移动”并记 RETRY；否则轴位/偏移置 0 回复 FALSE。

### 10. FSPC / FRST / 心跳

- FSPC（L8750-8873）：多工位一键开启(`m_bEnableMulitWS`)不支持；内存占用告警时若不是“单品种加载”模式则要求该品种搜索工具已加载；**当标定号与品种号都 ≠ 目标号时**才 `SetCurCalibDataAndProductIndex` + `SetProductCameraShutter` + 刷新界面；回复 TRUE。
- FRST（L8929-9022）：`ResetSymbol`（L821-863：idx=0、清标定图像点、按基准选项清拍照状态，日志 `D:\VisionASMLog\ResetMarkImgLog_Platfrom%d.txt`）+ 隐藏所有位置对象/目标/标定图形 + 回复。
- 心跳（L9025-9061）：`nHeart==0` 写 `eVsConneted`(=1)，否则写 `eVsConneted_EX`(=0)，即每 1.5 s 在 base+0010 交替 0/1；挂起/退出写 0。

### 11. 协议速查（寄存器值在 CommProtocolXYDFast_LianDe.cpp，详见 comm 分片）

偏移相对 `m_nPLCBaseRegAddr`，每个值占 2 个寄存器，整数化倍率 `m_nCommUnitExp`（`PackPlcParam`）：0010 心跳；0018/0020/0022 读当前 X/Y/D；0100 视觉触发；0102 回显指令值；0104/0106 P1/P2；0108 取料方式；0110 结果；0112 换盘；0118 起结果轴位。
- 拍照/标定/拾取拍照/换型/复位：先写 0102 起的数据块，**再单独写 0100=1**（`SetVisionPlatformTrigger_LianDe`）。FOBC 结果 1=OK/2=NG（L52-56 of protocol；=4 的分支因调用不传参而不可达）；FCLB 1/2/3；FALP 0108=取料方式(夹爪状态)、0110=1/2、0112=换盘。
- FACO：先写轴位，再写**从 0100 开始**的 8 值块 `[1, 指令值, 0,0,0, 结果]`——触发位与结果同一次写入，不再另写 0100；结果 1 成功/2 失败/3 未达精度需再移动。
- 读轴位：`PackPlcGetPlatformAbsPos_LianDe` 读 0018 起 3 个值。

## 接口与调用关系

- **谁调用本范围**：`vsXYDVisionAlign.cpp:30803/30815` 启动 `WorkThread_LianDe`；`vsXYDVisionAlign.cpp:25418/25422` 调 `ResetMarkImgStatus`；`vsXYDVisionAlign.cpp:14474/20395/36896/38124` 调 `CommuciateGetPlatformAxisAbsPos_LianDe`；`vsXYDVisionAlign.cpp:34681` 调 `ReportAlignResultFACO_LianDe`；process-05 段：`GetSearchMarkPos`(L10778)、`ResetMarkImgStatus`(L10792)、`CommuciateGetPlatformAxisAbsPos_LianDe`(L10705)、`SetVisionPlatformTrigger_LianDe`(L11115/11268)、`ReportAlignResultFACO_LianDe`(L10471)。
- **本范围调用**：
  - 通信：`ReceiveCommPlcReg`、`CommunicateSendWriteRegStr`、`CommunicateSendReadRegStr`、`ReOpenComm`、`PackReceTranslateInfo/PackSendTranslateInfo`、`CCommProtocolXYDFast::Pack*_LianDe / AnalyzeAswPlcGetGetPlatformAbsPos_LianDe`（CommProtocolXYDFast_LianDe.cpp）。
  - 搜索/相机：`SearchMark`、`SnapSearchImage`、`CameraExposureSetting`、`SetCameraTriggerMode`、`UpdateCameraShutter`、`ExecuteAlnObjectSearch`、`GetAlnObjectSearchResults`、`GetAlnInspectSearchResults`、`GetRepoAln*SearchTool`。
  - 对位库（m_pAlignerTool / 基类包装）：`SetObjectMarkSearchResults`、`SetTargetMarkSearchResults`、`ExecuteAlign()/ExecuteAlign(i)`、`GetAlignPlatformMovementResults`、`GetAlignPlatformPosOffset`、`GetAlignPlatformOffset`、`GetAlignProductOffset`、`IsAxisMoveOverRun`、`IsAlignPrecisionFinished`、`AddLastTargetOffsetForAln`、`ConvertTarImgPosToObjImgPosUsingImageHomographyProject`、`ExecuteDisCorPoint`、`ExecuteCalibrate`、`GetCalibPlatformAxisMovePos`、`GetCalibPlatformMovePosNum`、`SetCalibPlatformPos`、`SetCurCalibratedInfo`、`SaveCalibratedInfoToCurProduct`、`ExecuteCopyCalibrateData`。
  - 检查：`CheckObjectDistance/Angle/Angle_TwoPosition`、`CheckTargetDistance/Angle/Angle_TwoPosition`。
  - process-05：`OnlineInspectCandidateExFCHB_LianDe`、`OnlineCopyCalibrateInfo_LianDe`、`OnlinePLCTriggerAxisPosRead`、`ExcuteManualSearch_LianDe`、`SetPlcManualSearch_LianDe`、`ReportAlignResultAfterGrabOver_LianDe`、`SaveImageSearchMarkPos`。
  - 基类非联得版：`CommParamGetPlatformAxisAbsPos`、`ReportAlignPickReviseResultFACO`、`SendCommConnectStatus`。

## 复刻要点

1. **轮询/心跳节拍**：无指令时每 80 ms 轮询一次；心跳每 1500 ms 在 base+0010 交替写 0/1（首次写 0）；运行停止/软件退出写 0。启动后 2 s 才开始工作。
2. **回复顺序**：除 FACO 外，都是“数据块(0102 起) → 触发 0100=1”两次写；FACO 是“轴位 → 0100 起含触发的结果块”。写失败即放弃后续写（不重试）。
3. **位置码**按十进制位拆分，“10”代表第 10 个位置，0 位被忽略；FOBC/FTGC/FCLB/FCHB 统一。
4. **失败即整侧作废**：任何对象(目标)拍照失败或检查 NG 都清该侧全部位置 OK 标志；FACO 前要求该侧(或虚拟模式下实拍子集)全部 OK，否则结果 2。
5. FACO 只在四轴平台或 `m_bOneAlignPrecision` 时判精度，未达精度回结果 3 并同时下发轴位；XYD 默认一次出结果 1。运动超限时结果 2 且轴位全 0。
6. 目标补偿：界面/超限用“按坐标方向取反后”的补偿；回写偏移同样用取反后的值（FACO 正常路径 L4680），但超限路径和拍后对位路径加的是**原始未取反值**（L4626、L9473）——复刻时要决定是否照抄这一不一致。
7. FCLB 是**每条指令一个点**、视觉主动写下一点绝对轴位、回 3 让 PLC 走；第 n 条做标定计算回 1。失败一律回 2 并归零计数。标定类型恒为 1（对象）。
8. FALP 输出是**相对拾取基准位的增量** `结果−基准`（X、Y、D 逐分量相减），双头时基准按产品角度四象限选择，夹爪状态位 bit0/bit1、换盘信号规则见 §8。
9. 延时：对象 `ObjectSearchDelayTime`(及自动对位第二次起的 Delay2)、目标 `SearchDelayTime`、标定 100 ms + 标定参数延时、FOBJ 曝光切换后 200 ms。
10. CSV 日志格式（列名、全角逗号“，”括号坐标、`%.4lf`）若要兼容下游分析需原样复刻。

## 疑点与缺陷

1. **`m_nAlignNum_Ex` 从不复位也未初始化**：仅 L391 置 1，全工程无其它赋值（vsBaseVisionAlign.h:1828 只声明）。单头拾取首次 FACO 之后，所有 SNAP 都会走“计算阶段”而不再拍照（L7385）。
2. **`ReportCalibResult_LianDe` 参数颠倒**：L5820 `ReportCalibResult_LianDe(nCommIndex, FALSE)`，签名是 `(BOOL bResult,int nCommIndex)`。通信口 1 时会在口 0 上回“成功且继续(3)”。
3. FCLB 切触发模式用 `GetPosCameraIndex(pos / GetPosNum())`（L5830、L6044），应为 `%`；普通位置恒取位置 0 的相机。隐藏目标图形用编码后的 `nCalibPos % nPosNum`（L5864），语义错误。
4. `ReportCalibResult_LianDe` 用 `GetCalibPlatformMovePosNum(0)` 判是否最后一点（L7292），而计数用的是类型 1；两类型点数不同则回复码错。
5. GetSearchMarkPos 对 0/空串返回 TRUE + 空列表；FTGC 紧接着 `vnPosIndex.at(0)`（L2453）会抛 `std::out_of_range`，SNAP P1=0、P2=2 会让工作线程异常。
6. SNAP 给 FTGC 传扩展号 -1（L358 前 L306），开多标定扩展的非拾取工位 FTGC 必失败。
7. FTGC 入口前两项检查用的是 `m_bObjectSearchTest`（L2319、L2329），应为目标标志。
8. FOBC 多标记点角度检查第二条件误调 `CheckObjectDistance`（L1802）。
9. FOBC/FTGC 读产品 ID 失败直接 return，不回复 PLC，PLC 只能超时（L1010-1020、L2393-2403）；FALP 双头扩展数>2 也不回复（L8008-8016）；`eCmdUnknow` 不回复。
10. FACO 中 `cUVWAlignOffset`、`cpBenchOffset`、`benchPlatformXYDAxisPos` 从未计算，CSV 的 UVW 列恒 0，并作为 pUVW 传给打包函数（四轴/三轴平台需核实是否因此写 0）。`strAlignResultLog` 始终为空串仍被显示。
11. FACO P1(补偿号) 被解析但未使用（L382），PLC 不能选补偿组。
12. 分离相机映射：映射失败时仍以 (0,0) 置 OK 写回（L3071-3079）。
13. 空盘检测用对象成功模板号 `m_vnObjectSearchSuccessPatIndex[0]` 取检测结果（L8722）；工具类型不符时计数保持 0 → 被当成空盘换盘。
14. FSPC 切换条件用 `&&`（L8832）：标定号或品种号只要一个已等于目标号就不切换。内存告警分支设了错误码但继续执行。
15. `#ifdef RELEASE`（L4107）——MSVC 默认不定义 RELEASE，FACO 的相机采集检查大概率被编译掉。
16. 两个通信线程共用全部状态且无锁（拍照状态、`m_nCurCalibrateIndex`、`m_vvpMarkImagePos`），并行触发有竞争。
17. 标定日志循环读的是新建空对象 `pMarkImagePos`（L6875），永远打印 0；日志路径 `"D://LianDeCalibrateLog.txt "` 末尾带空格。多处日志 `fopen` 后紧接 `VCRemoveFile(strPath)`（L2301、L7669…），语义需在别处确认（疑为按大小轮转）。
18. 单头拾取超限时计算了相对轴位却回写空向量（L7632-7637），PLC 只得结果 2。
19. 死代码：`SingleCameraAlignerObjectSearchExFOBJ_LianDe`、`GetCalibAlignerBenchPickPlatformAxisPos_LianDe`、`ReportAlignResultFALP_LianDe`、`OnlineAlignMulExFACO_LianDe`（体全注释）、L7198 `if (0)` 块、RGST 分支、L1152-1168/L2569-2585 的“345 计数”逻辑。
20. 拍照时检查与对位时检查互斥（`m_bExe*CheckModeWhenAlign`），但 FOBC 的尺寸检查不受位置数限制（`nPosNum>1` 被注释），单位置拍照也会做尺寸检查（依赖检查函数内部容错）。
