# process-05 对位流程扩展（FOBC 拍后自动对位尾段 / FACO 结果回写 / Mark 图像坐标 CSV / FPRD 轴位记录 / FCHB 检测 / FCCI 标定复制 / 手动选点 / CIM 上传）

源文件：`VisionASM10/vsXYDVisionAlign_Liande.cpp` 第 9755–11523 行（全部读完）。
为解释本段行为，交叉读了：同文件 176–417、540–630（指令分发）、776–965（`GetSearchMarkPos`/`ResetMarkImgStatus`）、1680–1839（FOBC 调用点）、3338–3475（触发位/读轴位）、9300–9700（本段函数的唯一调用者）；`CommProtocolXYDFast_LianDe.cpp` 217–1009、5897–6305（打包函数）；`RegisterAddressDef.h` 132–163；`CommProtocolXYDFast.cpp` 7322–7355（`PackPlcParam`）；`vsBaseAlignTool.cpp` 26366–26440、31917–32116、17677–17701；`vsBaseVisionAlign.cpp` 39322–39471、52180–52398、59291–59357；`CommProtocolProcess.h` 610–615、649–692。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcXYDVisionAlign::OnlineAlignExFACOAfterSearch_LianDe（尾段） | 9701–10281（本分片 9755–10281） | 拍照后自动对位的计算体：确定对象/目标是否到齐 → 安全检查 → 设补偿索引 → 跨 PC 目标信息 → 尺寸/角度检查 → 区域补偿 → `ExecuteAlign` → 运动量超限 → 精度判定（决定 OK 还是"需再对位"） |
| vcXYDVisionAlign::ReportAlignResultAfterGrabOver_LianDe | 10284–10361 | 把对位结果写回 PLC：先写 0118 起的轴移动量，再写 0100 起的 8 个双字（触发位=1、指令码=11、结果 1/2/3） |
| vcXYDVisionAlign::SaveImageSearchMarkPos | 10363–10623 | 对象/目标拍照成功后，把各位置 Mark 图像坐标追加到 CSV（无文件先写表头） |
| vcXYDVisionAlign::OnlinePLCTriggerAxisPosRead | 10625–10751 | FPRD（指令值 12）：读 PLC 当前轴位，追加到 `PLCTrigger_AxisPosReadInfo{n}.csv`，不回写 PLC |
| vcXYDVisionAlign::OnlineInspectCandidateExFCHB_LianDe | 10753–10802 | FCHB（指令值 13）入口：安全检查 + 解析位置码 → 调串行检测 |
| vcXYDVisionAlign::OnSerialCameraInspectCandidateExFCHB_LianDe | 10804–11078 | FCHB 主体：曝光切换 → 延时 → 采图 → 检测模板（候选模板顺序/同步）搜索 → 显示/VDB → 回复 |
| vcXYDVisionAlign::ReportInspectResultFCHB_LianDe | 11080–11131 | FCHB 回复：0102 起 7 个双字（指令码 13，结果 1/2），再单独置 0100=1 |
| （注释掉）vcXYDVisionAlign::GetAlnObjectSearchResults_ForLianDeFalp | 11134–11155 | 死代码：取拾取对象搜索工具全部结果 |
| （注释掉）vcXYDVisionAlign::GetAlnObjectSearchResultNumber_ForLianDeFalp | 11157–11172 | 死代码：取拾取对象搜索工具结果数 |
| vcXYDVisionAlign::OnlineCopyCalibrateInfo_LianDe | 11176–11239 | FCCI（指令值 14）：把扩展 P1 的全部位置标定复制到扩展 P2，生效并落盘，回复 |
| vcXYDVisionAlign::ReportCopyCalibrateInfoFCCI_LianDe | 11241–11279 | FCCI 回复：格式同 FCHB（指令码 14） |
| vcXYDVisionAlign::SetPlcManualSearch_LianDe | 11281–11307 | 手动选点框弹出/关闭时写 0114（预留1）= 1/0 通知 PLC |
| vcXYDVisionAlign::ExcuteManualSearch_LianDe | 11310–11370 | 对未成功的位置逐个弹手动选点（对象=1/目标=0/折弯检测=2），同步阻塞 |
| vcXYDVisionAlign::CimDataSendProcess | 11372–11523 | CIM 上传线程体：每秒检测数据变化，变化时把精度/标准差/产品号/版本号写到绝对地址寄存器 |

本范围无宏、全局表或结构体定义。涉及的外部常量：`INSPECTCANDIDATENUM = 5`（CBBInclude/vsAlignToolDef.h:30）、`PLC_CMD_VAL_TRIGGERED=1 / NOT_TRIGGERED=0`（RegisterAddressDef.h:274–275）、指令值 `eCmdFACO_LD=11, eCmdFPRD_LD=12, eCmdFCHB_LD=13, eCmdFCCI_LD=14`（CommProtocolProcess.h:612–615）。

## 工作原理

### 1. 调用链与触发场景（谁会走到本段）

- PLC 发 SNAP/FOBC 拍对象（`P2==1` 或默认），走 `OnlineAlnObjectSearchCandidateExFOBC_LianDe`；对象搜索成功并通过尺寸/角度检查后，若平台选项 `m_bEnableAlignAfterSearch` 打开，转 `ExecuteAlignAfterFOBCAndFTGC_LianDe(nCommIndex,1)`（vsXYDVisionAlign_Liande.cpp:1829–1831）。
- 后者在 9332 行调 `OnlineAlignExFACOAfterSearch_LianDe(nCommIndex, 0)`——补偿索引恒为 0，`nBenchOffsetIndex=-1`、`nExProductIndex=0`、`nTarFixOffsetIndex=0`。
- 根据返回值和 `m_bContinueAlign` 决定回复（9495–9645）：
  - 返回 TRUE → `ReportAlignResultAfterGrabOver_LianDe(..., bResult=TRUE, bOver=0)` → 结果码 **1**（OK），CSV 记 `OK`。
  - 返回 FALSE 且 `m_bContinueAlign==TRUE`（只在精度未达时置位）→ `bOver=1` → 结果码 **3**（需再对位），附带本次移动量，CSV 记 `RETRY`。
  - 返回 FALSE 且 `m_bContinueAlign==FALSE`（任何检查失败、计算失败、运动量超限）→ 移动量与绝对位**全部置 0**，`bResult=FALSE, bOver=0` → 结果码 **2**（NG）（9631–9641）。
  - 以上回复只在 `m_bObjectSearchTest` 为真时发出（9497）。
- 注意：PLC 直接发的 FACO（指令值 11）不走本函数，而是 `OnlineAlignFACO_LianDe`（:407）；本函数专用于"拍对象后自动对位"路径，但回写时指令码仍填 **11（FACO）**（CommProtocolXYDFast_LianDe.cpp:453/469）。

### 2. OnlineAlignExFACOAfterSearch_LianDe 尾段（9755–10281）

**2.1 判定对象/目标 Mark 是否到齐（9755–9795）**

位置虚拟模式（产品参数 `ProductPositionVirtualInfo` 且对位工具 `GetEnablePositionVirtualMode()` 同时为真）时，只检查"实拍"的位置：

| 模式值 | 对象实拍索引（`m_nObjectPositionVirtualMode`） | 目标实拍索引（`m_nTargetPositionVirtualMode`） |
|---|---|---|
| 0 | {0,1}（12 拍 34 虚拟） | {4,5}（56 拍 78 虚拟） |
| 1 | {2,3} | {6,7} |
| 2 | {0,2} | {4,6} |
| 3 | {1,3} | {5,7} |

目标索引写死 4–7，即隐含"4 对象 + 4 目标、目标对象分离"的 8 位置布局（9763–9789）。非虚拟模式时 `IsAllMarkImagePosOK()` 检查全部位置（9759/9793）。结果分别存 `m_bObjectMarkSearchSucceed`、`m_bTargetMarkSearchSucceed`。

**2.2 多目标（9802–9817）**：`optionInfo.m_bEnableMutiTarget` 时，用缓存 `m_vbMutiTargetMarkOK[m_nMutiTargetCurIndex]` 覆盖目标成功标志；成功则把该组缓存的图像坐标（`m_vMutiTargetMarkImagePos`）与各位置目标轴位（`m_vpMutiTargetPlatformAxisPos`）灌进对位工具（`SetTargetPlatformPos`、`SetTempTargetPlatformAxisPos`），并刷新显示。

**2.3 前置安全检查（9819–9880）**，任一失败就 `SetErrCodeProc + ShowErrInfo` 并返回 FALSE（由调用者回 NG）：
`CheckSysParamIsSafe` → `CheckProductIsSafe` → `CheckAllCameraIsGrabing` → `CheckObjectSearchToolValid` → 当前产品号越界（`eProductDataIsNull`）→ 产品指针为空（`eAlignOffsetIndexIsErr`）。

**2.4 补偿索引（9882–9895）**：在临界区 `m_csAlignerOffset` 内，对"产品数据里的对位参数"和"对位工具里的对位参数"两份同时设置：`CurAlignerOffsetIndex = nOffsetIndex`、`CurAlignerBenchOffsetIndex = nOffsetIndex`（注意是 nOffsetIndex，不是 nBenchOffsetIndex）、`CurAlignerTarFixOffsetIndex = nTarFixOffsetIndex`，并把产品的"自选点方式"`AlignPosSet` 复制给对位工具（20240826 新增）。

**2.5 目标信息来源（9901–9996）**，由平台选项 `m_nTarInfoCommModeInDiffPC`（目标与对象不在同一台 PC 时如何交换目标信息）决定：
- **2 = 经 PLC 交换目标图像坐标 + 轴位**：`SetIsReadTargetPlatformPos(FALSE)`，`CommuciateGetTargetImagePos`（vsXYDVisionAlign.cpp:41340）读回 `(位置号, 图像坐标, 轴位)` 列表；每个位置号必须满足 `PosNum/2 ≤ idx < PosNum`（即目标那一半），否则 `eCmdParamIsError` 返回；合法则写入目标轴位、临时轴位和 `m_mpTargetMarkImagePos`，最后 `SetTargetMarkSearchResults`。
- **1 = 经 PLC 交换目标平台坐标 + 轴位**：`SetIsReadTargetPlatformPos(TRUE)`，`CommuciateGetTargetPlatformPos`（:41548）；取对位工具现有 `TargetMarkPlatformPos`，**先把全部 `m_vbOK` 置 TRUE**，再逐个覆盖读到的位置；同样做位置号范围检查。
- **其他（0）= 本机搜索**：`SetIsReadTargetPlatformPos(FALSE)`；要求 `m_bTargetMarkSearchSucceed`，否则 `eTargetSearchErr`。
- 模式 1/2 不再检查本机目标搜索是否成功。

**2.6 对象/目标几何检查（9997–10030）**：对象必须成功（否则 `eObjectSearchErr`）→ `CheckObjectDistance`（对象尺寸，失败 `IDS_OBJECT_LEN_OVERFLOW`）→ `CheckTargetDistance`（目标尺寸）→ `CheckTargetAngle`（目标角度）。三个检查实现在 vsXYDVisionAlignCheck.cpp:14/2338/4631（不在本分片）。

**2.7 区域补偿（10037–10064，威创达 DM 定制）**：产品参数 `AlignOffsetByArea.m_bEnable` 打开，且**目标对象不分离、位置数 = 2** 时：
取两个 Mark 的图像坐标中点 $p_{mid} = \tfrac{1}{2}(p_0 + p_1)$（`m_nSearchType=0` 用对象，`=1` 用目标），由 GUI 区域网格 `GetAlignOffsetByArea(p_mid)`（VisionAlignGui.cpp:2371，返回 `m_vpAlignOffsetAreaGui[0]->WithIn(p)`，无网格则 0）得到新的补偿索引，再按 2.4 重设一次。区域参数：`m_nAreaRow/m_nAreaCol`（缺省 1×1）、`m_dSearchStartX/Y`（缺省 10）、`m_dSearchWidth/Height`（缺省 300）（vsAlignToolParam.h:1054–1077）。

**2.8 对位计算（10112–10148）**：`ExecuteAlign()` → `m_pAlignerTool->ExecuteAlign(0, TRUE)`（vsBaseVisionAlign.cpp:38580）。失败 → `IDS_SB_EXCUTE_ALIGN_CALCULATE_FAILED` + `ShowAlignErrInfo`，返回 FALSE。
成功后填界面过程信息 `m_apAlignerProcesInfo`：
- 产品偏差 `cpProduct = GetAlignProductOffset()`：对位工具内部 `m_ProductOffset`，按平台方向配置取反（X/Y/D 任一轴 `eDirectNegative` 则该分量 ×(−1)；`ePlatformXDPY/XDPY1` 再把 Y 取反）（vsBaseAlignTool.cpp:31917–31940）。
- 平台移动量 `cp = GetAlignPlatformOffset()`：`m_PlatformOffset` 同样取反，另外若开贴合轴且目标对象分离，再加贴合轴补偿（:31961–31992）。
- 若产品参数 `EnableAlnTargetOffset`，两者的 X、Y 都加 `AlnTargetOffsetX/Y`（不做方向取反）。
- `nTimes = 1`，`dTime` = 从 10033 起到此的毫秒数。

**2.9 运动量超限（10150–10171）**：`IsAxisMoveOverRun(cp)`（vsBaseVisionAlign.cpp:52180）：
- `m_nMoveLimitJudgeMode == 1`（UVWR 管控）→ `ConvertXYD2UvwrAndJudge()`，其实现全部被注释，恒返回 FALSE（52397），即**永不超限**。
- 否则超限条件：$x > X_{max} \lor y > Y_{max} \lor d > D_{max} \lor x < X_{low} \lor y < Y_{low} \lor d < D_{low}$，参数 `m_dAxisMoveMaxX/Y/D` 与 `m_dAxisMoveMaxX/Y/D_LowerLimit`，超限时 `SetErrCodeType(ePlatformMoveOverFlow)`。
- 超限：报 `IDS_PLATFORM_MOVE_OVERFLOW` 返回 FALSE。`m_bContinueAlign` 仍是入口处置的 FALSE，所以调用者回 **NG(2) 且全零**。

**2.10 成功记录（10173–10220）**：状态栏"对位成功 + 次数/耗时"；`DataRecord.m_bAlignerPrecision` 时把 `dXMove/dYMove/dDMove` 以"最终对位精度"格式写过程日志；`m_bAlignerTime` 时写"总次数 0、总耗时"。随后取 `GetAlignPlatformMovementResults()`（对位后平台应到的绝对轴位）与 `GetAlignPlatformPosOffset()`（输出给轴的偏差，方向处理同上），开目标偏移时 `AddLastTargetOffsetForAln` 给绝对位加 $(\pm dx, \pm dy)$（X/Y 方向为负则取反、XDPY 平台 Y 再取反，vsXYDVisionAlign.cpp:63831–63870）。这两个局部量在本函数里**没有被使用**，调用者会重新取一次。

**2.11 精度判定，决定是否"再对一次"（10225–10257）**：
- 只有中间平台为 `ePlatformX1X2Y1Y2`（四轴）**或**平台选项 `m_bOneAlignPrecision`（"FACO 多次对位"）打开时才判精度；否则一次计算即 `bResult=true`、返回 TRUE（结果码 1）。
- 判据 `IsAlignPrecisionFinished()`（vsBaseAlignTool.cpp:26366），按产品参数 `m_nAlignPrecisionType`：
  - 0（产品偏差）：$|\Delta\theta_p| \le \varepsilon_D \land |\Delta y_p| \le \varepsilon_Y \land |\Delta x_p| \le \varepsilon_X$，用原始 `m_ProductOffset`；
  - 1（平台偏差）：同式，用原始 `m_PlatformOffset`；
  - 其他：FALSE（永远不达标）。
  - $\varepsilon$ 来自 `GetAlignerPrecision()`（产品对位精度 X/Y/D）。传入的对位次数参数被忽略，这里**没有最大次数限制**。
- 未达标：`m_bContinueAlign = TRUE`，`m_bClearObjectGui = FALSE`，`bResult=false`，提示 `IDS_SB_ALIGN_SUCCEED_NEEDMOVE`（对位成功需移动），返回 FALSE → 调用者回结果码 3 和本次移动量；PLC 移动后重新触发 FOBC 拍对象，再走一遍。
- 达标：`bResult=true`，返回 TRUE。
- 10262–10275 被注释的"对位完成后清拍照状态"不生效：对位结束后对象/目标的 Mark 状态**保留**。

### 3. ReportAlignResultAfterGrabOver_LianDe —— 对位结果回写协议（10284–10361）

- `m_bIsExecuteFixTargetCheck`（正在做标定关联验证）时直接返回 TRUE，不回写。
- 仅 PLC 寄存器协议才回写；非 PLC 协议什么也不发（返回 TRUE）。
- 寄存器均为双字，相对 PLC 基址 `m_nPLCBaseRegAddr`，一个值占 2 个地址（0100~0101…）。

**第 1 次写：移动量**（`PackRePlcAlignResultInfoFACOAxisPos_LianDe`，CommProtocolXYDFast_LianDe.cpp:603–1009）
- 地址 `base+0118`，XYD 平台写 3 个双字：`0118=X, 0120=Y, 0122=D`，取值是 **`platOffset`（相对移动量）**，不是绝对轴位（`pPlatformXYDAxisPos` 在 XYD 分支没被用）。
- 若 `m_eCmdParamOrderType == eCPOrderYXD`，X 与 Y 交换（0118=Y，0120=X）。
- 整数化 `PackPlcParam(int&, double, exp)`（CommProtocolXYDFast.cpp:7336）：$v = d\cdot10^{e}$（仅 e>0 时乘），然后**四舍五入、远离零**：$v\ge0 \Rightarrow \lfloor v+0.5\rfloor$，$v<0 \Rightarrow \lceil v-0.5\rceil$（`(int)(v-0.5)` 向零截断）。X 用 `m_nCommXUnitExp`、Y 用 `m_nCommYUnitExp`、D 用 `m_nCommDUnitExp`。现场配置样例为 X=Y=4、D=5（即 0.1 µm、1e-5°）。
- XY1Y2 / X1X2Y：先把起点（绝对位 − 偏差）与终点（绝对位）分别经平台模型换算成各物理轴位，写各轴差值；X1X2Y1Y2 写 0118 起 8 个双字（转角与平移分开）。

**第 2 次写：结果块**（地址 `base+0100`，8 个双字，一次写完）

| 地址 | 0100 | 0102 | 0104 | 0106 | 0108 | 0110 | 0112 | 0114 |
|---|---|---|---|---|---|---|---|---|
| 含义 | 视觉响应触发位 | 指令码 | P1 | P2 | 取料方式 | 结果 | 换盘 | 预留1 |
| 值 | 1 | 11（FACO） | 0 | 0 | 0 | 1=OK / 2=NG / 3=需再对位 | 0 | 0 |

- `bOver==1` → `PackRePlcAlignResultInfoFACOOVER_LianDe`，结果固定 3（不看 bResult）；否则 `PackRePlcAlignResultInfoFACO_LianDe`，结果 = bResult ? 1 : 2（:443–600）。
- 整型参数也走 `PackPlcParam(int&, int, m_nCommUnitExp)`：e>0 时会乘 $10^{e}$。`m_nCommUnitExp` 缺省 0（CommProtocolProcess.h:21），配置文件里也没有这个键，所以实际不缩放。
- **时序**：移动量先写，触发位与结果同一帧后写；PLC 看到 0100=1 时移动量已就绪。任一次写失败（`CommunicateSendWriteRegStr` 返回 FALSE 或状态非 `eCommSucceed`）立即返回 FALSE，不重试、不补发。
- 最后 `PackReAlignResultInfoAfterGrabOver_LianDe` 只生成界面"指令翻译"文本。
- `platBenchOffset`、`pBenchPlatformXYDAxisPos`、`pUVW`（XYD 下）未使用；基准中心对位的写入整段被注释（10300–10314）。

### 4. SaveImageSearchMarkPos —— Mark 图像坐标 CSV（10363–10623）

- 调用点：对象拍照成功（:1773）与目标拍照成功（:3154），均在 `SetObject/TargetMarkSearchResults` 之后，所以读到的是对位工具里的 `m_ObjectSearchResults / m_TargetSearchResults`。
- 路径 `m_stUploadData.strSavePath`，文件名：对象 `ObjectSearch-MarkResults{平台号+1}.csv`；目标 `TargetSearch-MarkResults{n}.csv`；其他 `SearchMarkResults{n}.csv`。
- 文件不存在时先写表头（`SaveCSVToDisk(...,TRUE)`）：按位置数分 2v2/3v3/4v4/5v5（"分离"时总位置数翻倍），列为 `DATE,TIME,ID,Pos1_X,Pos1_Y,...`；分离且为目标搜索时列名从 `Pos{N+1}` 开始。表头写失败直接返回 FALSE。
- 数据行：`yyyy.MM.dd`, `HH:mm:ss:fff`, ID（对象用 `m_strProductID1`，目标用 `m_strProductID`），然后对 $i\in[0,N)$：本次拍照的位置（在 `vnPosIndex` 里）写 `%.4lf,%.4lf,`，其他位置写 `0,0,`；目标的索引是 $i + N_{tgc}$（分离时 $N_{tgc}=N$，否则 0）。

### 5. FPRD：PLC 触发记录轴位（OnlinePLCTriggerAxisPosRead，10625–10751）

- 分发处（:564–581）：指令值 12，无参数。成功时置 `eOK`，提示"获取当前轴位置成功"。
- 文件 `PLCTrigger_AxisPosReadInfo{平台号+1}.csv`；表头按平台：X1X2Y → `AxisPos_X1,AxisPos_X2,AxisPos_Y,Convert_X,Convert_Y,Convert_D`；XY1Y2 → `AxisPos_X,AxisPos_Y1,AxisPos_Y2,Convert_*`；其他 → `AxisPos_X,AxisPos_Y,AxisPos_D`。写失败 → `eWriteCSVFileError` + "文件操作失败,请确认文件是否被打开"。
- 读轴：`CommuciateGetPlatformAxisAbsPos_LianDe`（:3379）读 `base+0018` 起 3 个双字；UVW 平台另存原始值 $u_k = raw_k / 10^{e}$（d1 用 X 指数，d2、d3 用 Y 指数，CommProtocolXYDFast_LianDe.cpp:383–389），再换算成 XYD。
- 行内容：日期、时间、`m_strProductID1`，UVW 平台写 6 个 `%.4lf`（3 个原始 + 3 个换算），其他写 3 个。
- **不回写 PLC**：既不写结果也不置 0100。PLC 的触发在接收时已由 `ClearPlcPlatformTrigger` 清掉（vsXYDVisionAlign.cpp:6914），这就是唯一的应答。

### 6. FCHB：检测（OnlineInspectCandidateExFCHB_LianDe / OnSerialCamera…，10753–11078）

**参数**：指令值 13；寄存器只解析 P1（CommProtocolXYDFast_LianDe.cpp:5634–5636），P2 恒为缺省 1；分发处 `nPosIndex = P1`（**不减 1**），`nStartPatIndex = 1 - 1 = 0` 写死（:587–595）。

**位置码解析** `GetSearchMarkPos`（:776–819）：P1 按十进制逐位拆，每一位是 1 起的位置号，`'1'` 后紧跟 `'0'` 视为 10；`0` 位跳过；结果减 1 后必须落在 `[0, m_nPositionNum)`，否则失败。例：12→{0,1}，34→{2,3}，10→{9}，0→{}（空 → 后面以 `eCmdParamIsError` 回 NG）。

**步骤**：
1. `CheckSysParamIsSafe`、`CheckProductIsSafe`（入口和串行函数各查一次）；位置码非法 → 回 NG + "位置参数超限！"。
2. `ResetMarkImgStatus(eInspectSearch)`：对检测模式只记日志，不清任何状态（:912–963 的 switch 走 default）。
3. 串行函数：`CheckAllCameraIsGrabing`、`CheckInspectSearchToolValid`，位置数 ≤0 → `eCmdParamIsError`。
4. 平台选项 `m_bEnableSearchShutter` 时，切到检测曝光 `eInspectSearchCameraExposure`（候选序号 = nStartPatIndex）；失败**只报警不中止**。
5. `Sleep(ObjectSearchDelayTime)`：用的是产品的**对象**搜索延时（ms）。
6. 隐藏对象/目标结果图形 → `SnapSearchImage(vnPosIndex)`，采图失败回 NG（`IDS_SB_GRAB_FAILED`）。
7. 搜索（`SearchMark(vnPosIndex, eInspectSearch...)`），按产品参数：
   - 不启用候选（`InspectCandidateEnable=FALSE`）：每个位置起止模板都是 nStartPatIndex，搜一次。
   - 启用候选 + 同步（`InspectCandidateSyncEnable=TRUE`）：起始 $s$ = nStartPatIndex（∈[0,5)）；=9 时取首个位置上次成功的模板 `m_vnInspectSearchSuccessPatIndex[vnPosIndex[0]]`；其他取 0。对 $j=s..4$：$j>0$ 且该候选未启用（`GetAlnInspectSearchCandidatePatEnable(j)`）则跳过；所有位置用同一模板 j 搜，任一轮成功即停。
   - 启用候选 + 非同步：每个位置单独算起点（9 → 该位置上次成功模板），终点 4，一次 `SearchMark`，由搜索工具内部轮询候选。
8. 显示结果、按 `m_bSaveVDBFile` 存 VDB；成功提示 `IDS_ACF_INSPECT_SUCCESS`，失败 `IDS_ACF_INSPECT_FAILE`。

**回复** `ReportInspectResultFCHB_LianDe`（11080–11131）：
- `PackRePlcInspectFCHB_LianDe`（:5940–5996）写 `base+0102` 起 7 个双字：`0102=13, 0104=0, 0106=0, 0108=0（取料方式，NG 也发 0）, 0110=结果(1 OK/2 NG), 0112=0（换盘）, 0114=0`。
- 再 `SetVisionPlatformTrigger_LianDe` 单独写 `0100 = 1`（:3338–3362）。即**先数据后触发位，分两帧**。
- `nSuccessPatIndex+1` 被传进打包函数但没写进寄存器。

### 7. FCCI：复制标定（OnlineCopyCalibrateInfo_LianDe，11176–11279）

- 指令值 14；`src = P1-1`，`dst = P2-1`（:605–613），两个都是"扩展号"。
- 标定信息按"扩展 × 位置"平铺：第 e 个扩展的第 i 个位置下标 = $i + N_{pos}\cdot e$（`N_pos = GetPosNum()`）。对每个 $i\in[0,N_{pos})$ 调 `SetSameCalibrateInfo(i+N·src, {i+N·dst})`：越界或源为空返回 FALSE；目标为空则新建，再整体赋值（vsBaseAlignTool.cpp:17677–17701）。各位置结果用 `&&` 累积，一旦失败后续位置**短路不再复制**。
- 失败：`eCmdParamIsError` + `IDS_COPY_CALIBRATE_INFO_FAILE`，回 NG。
- 成功：`GetAllCalibratedInfo` → `SetCurCalibratedInfo`（设进对位工具）→ `SaveCalibratedInfoToCurProduct`（写入当前产品及配置文件）→ 回 OK → 状态栏"复制扩展{src+1}标定到扩展{dst+1}"。
- 回复格式与 FCHB 相同（`PackRePlcCopyCalibrateInfoFCCI_LianDe`，:5999–6049）：`0102=14, 0110=1/2`，其余 0，再置 `0100=1`；打包失败时 `eCommProRegPackWriteErr`。

### 8. 手动选点（11281–11370）

- `SetPlcManualSearch_LianDe(bShow)`：写 `base+0114`（`RREG_VISION_CMD_RESERVE1`）一个双字 = 1（弹框）/ 0（关框）（CommProtocolXYDFast_LianDe.cpp:6091–6133）。只在平台选项 `m_bSetVisionManualSearchToPLC` 打开时调用；手动选点本身受 `m_bManualAfObjSearchFail`（对象，:1684）等选项控制，多标记点模式不支持。
- `ExcuteManualSearch_LianDe(nMarkType, vnPos)`：对每个位置，若对应的 `m_vbOK[pos]` 为 FALSE（类型 1 查对象、0 查目标、2 查折弯检测 `m_mpInspectMarkImagePos`），就 `SendMessage(主窗口, WM_OBJ_TAR_MANUAL_SELECT_MARK, 类型, pos)`。这是同步调用，会阻塞工作线程直到用户操作完；返回 0（用户取消）立即整体返回 FALSE；`m_bStopNow` 时返回 FALSE。至少做过一次手动选点则 `SetErrCodeType(eOK)` 并返回 TRUE；所有位置本来都 OK 时返回 FALSE。

### 9. CIM 数据上传线程（CimDataSendProcess，11372–11523）

- 线程入口 `vcBaseVisionAlign::CimDataSendThread`（vsBaseVisionAlign.cpp:59291）；只支持 `nCommIndex ∈ {0,1}`。
- 循环直到 `m_bExitCimDataSendThread[n]`；每轮读 `m_CommRegAddr[n].m_cCommCimDataSend`。以下任一不满足就 `Sleep(1000)` 后继续：总开关 `EnableCimDataSend`；PLC 寄存器协议；协议类型为 `eProRegKeyenceSocketPCLink` 或 `eProRegMitsubishiQSocketBinary`。
- `UpdateCimDataInfo`（:59322）：收集当前精度 `GetAlignerPrecision()`、TOL[0]=对象尺寸阈值 `m_dObjectDisThreshold`、TOL[1]=目标尺寸阈值 `m_dTargetDisThreshold`（扩展 0 的检查参数）、产品号 = 当前序号 + 1、软件版本 `GetSoftwareStandardVersion()`；与上次 `m_pCimData` 不同才置 `m_bCimDataSendThreadStart[n]=TRUE`（只有变化时才发）。
- Start 为真时清掉它，然后按开关依次写：

| 项 | 开关 / 地址键（缺省） | 编码 |
|---|---|---|
| XYD 精度 | `EnableXYDPrecisionSend` / `XYDPrecisionAddr`（5200） | X、Y、D 各转 IEEE754 float，拆成 2 个 int16（低字 `u_Int16[0]` 在前）+ 1 个 0 间隔，共 9 个字 |
| 产品标准差 | `EnableProductTOLSend` / `ProductTOLAddr`（5300） | 先目标 TOL[1] 后对象 TOL[0]，同上每值 3 字，共 6 字 |
| 产品序号 | `EnableProductIndexSend` / `ProductIndexAddr`（5600） | 1 个值（`PackWriteRegInfo` 默认字宽），值为 1 起的产品号 |
| 软件版本 | `EnableSoftwareVersionSend` / `SoftwareVersionAddr`（5700） | 字符串每 2 字符一个寄存器（`eDataChar`），寄存器数 = ⌈len/2⌉ |

- CIM 地址是**绝对地址**，不加 PLC 基址。任一项打包或发送失败：`Sleep(10)` 后 `continue`（跳过后续项，也不置 Finished）。
- 一轮结束置 `m_bCimDataSendThreadFinished[n]=TRUE`，`Sleep(1000)`。
- 配置键（XML，CommProtocolProcess.h:723–）：`EnableCimDataSend, EnablePlatfromXYDSend, EnableOffsetSend, EnableXYDPrecisionSend, EnableProductTOLSend, EnableCamExporseSend, EnableModelAngleLimitSend, EnableProductIndexSend, EnableSoftwareVersionSend, PlatformXYDAddr(5000), OffsetAddr(5100), XYDPrecisionAddr(5200), ProductTOLAddr(5300), CamExporseAddr(5400), ModelAngleLimitAddr(5500), ProductIndexAddr(5600), SoftwareVersionAddr(5700)`。运动量、补偿、曝光、夹角四项本线程未实现。

### 10. 耗时日志关键字（便于与运行日志对照）

`SaveUseTimeStatic(1, ...)`："曝光切换耗时"、"延时拍照耗时"、"采集图像耗时"、"定位搜索耗时"、"保存VDB文件耗时"、"回复指令耗时"、"拷贝标定信息耗时"；分发层 `SaveUseTimeStatic(0, "+指令[FCHB]:开始执行" / "-指令[FCHB]:执行结束 耗时:%.3fms")`，FPRD、FCCI 同格式。调用者有 `SaveUseTimeStatic(2, "拍照后对位耗时")`。

## 接口与调用关系

**本范围调用**
- 对位库（vsAlignTool10/vsBaseAlignTool.cpp）：`ExecuteAlign`(33107)、`IsAlignPrecisionFinished`(26366)、`GetAlignProductOffset`(31917)、`GetAlignPlatformOffset`(31961)、`GetAlignPlatformPosOffset`(32096)、`GetAlignPlatformMovementResults`(26581)、`SetSameCalibrateInfo`(17677)、`SetTargetMarkPlatformPos`、`SetIsReadTargetPlatformPos`、`GetProductAlignerParam`。
- vsBaseVisionAlign.cpp：`IsAxisMoveOverRun`(52180)、`SnapSearchImage`(35918)、`SearchMark`(39719)、`CameraExposureSetting`(40151)、`HideObjTarGuiResultInSpect`(51883)、`GetAlnInspectSearchCandidatePatEnable`(44433)、`UpdateCimDataInfo`(59322)、`SetCurCalibratedInfo`(37837)。
- vsXYDVisionAlign.cpp：`CommuciateGetTargetImagePos`(41340)、`CommuciateGetTargetPlatformPos`(41548)、`CommunicateSendWriteRegStr`(41976)、`SaveCSVToDisk`(60838)、`AddLastTargetOffsetForAln`(63831)、`CheckSysParamIsSafe`(71283)、`CheckProductIsSafe`(71333)、`CheckAllCameraIsGrabing`(71362)、`CheckObjectSearchToolValid`(71396)、`CheckInspectSearchToolValid`(71422)；vsXYDVisionAlignCheck.cpp：`CheckTargetDistance`(14)、`CheckObjectDistance`(2338)、`CheckTargetAngle`(4631)。
- 同文件：`GetSearchMarkPos`(776)、`ResetMarkImgStatus`(865)、`SetVisionPlatformTrigger_LianDe`(3338)、`CommuciateGetPlatformAxisAbsPos_LianDe`(3379)。
- 协议（CommProtocolXYDFast_LianDe.cpp）：`PackRePlcAlignResultInfoFACOAxisPos_LianDe`(603)、`PackRePlcAlignResultInfoFACOOVER_LianDe`(502)、`PackRePlcAlignResultInfoFACO_LianDe`(443)、`PackReAlignResultInfoAfterGrabOver_LianDe`(1771)、`PackRePlcInspectFCHB_LianDe`(5940)、`PackReInspectFCHB_LianDe`(5897)、`PackRePlcCopyCalibrateInfoFCCI_LianDe`(5999)、`PackReCopyCalibrateInfoFCCI_LianDe`(6051)、`PackPlcWriteSetManualSearch_LianDe`(6091)、`PackPlcCimDataSend_XYDPrecision/ProductTOL/ProductIndex/SoftwareVersion`(6135/6198/6253/6279)。
- GUI：`CVisionAlignGui::GetAlignOffsetByArea`(VisionAlignGui.cpp:2371)、`SetPosSearchResult`；主窗口消息 `WM_OBJ_TAR_MANUAL_SELECT_MARK`。

**谁调用本范围**
- `OnlineAlignExFACOAfterSearch_LianDe`、`ReportAlignResultAfterGrabOver_LianDe` ← `ExecuteAlignAfterFOBCAndFTGC_LianDe`（:9332/9501/9554/9639）← FOBC 成功且 `m_bEnableAlignAfterSearch`（:1831）。
- `SaveImageSearchMarkPos` ← 对象拍照（:1773）、目标拍照（:3154）。
- `OnlinePLCTriggerAxisPosRead` ← 分发 `eCmdLianDeFPRD`（:570）。
- `OnlineInspectCandidateExFCHB_LianDe` ← 分发 `eCmdLianDeFCHB`（:595）。
- `OnlineCopyCalibrateInfo_LianDe` ← 分发 `eCmdLianDeFCCI`（:613）。
- `SetPlcManualSearch_LianDe` / `ExcuteManualSearch_LianDe` ← 对象搜索失败（:1689–1700）、目标搜索失败（:3022–3033）。
- `CimDataSendProcess` ← `vcBaseVisionAlign::CimDataSendThread`（vsBaseVisionAlign.cpp:59298）。

## 复刻要点

1. **拍后自动对位的结果码**：1=OK、2=NG（一切失败，且移动量与绝对位清零后发）、3=精度未达需再对位（附本次移动量）。指令码字段写 11（FACO），哪怕触发的是 FOBC。
2. **结果帧布局与顺序**：先写 `base+0118` 的 X/Y/D 相对移动量（双字，YXD 顺序可配）；再一次写 `base+0100..0114` 共 8 个双字：`[1, 11, 0, 0, 0, result, 0, 0]`。PLC 以 0100=1 判定"视觉已应答"。
3. **整数化**：$\text{int} = \text{round\_half\_away}(v\cdot10^{e})$，X/Y/D 各自用 `CommX/Y/DUnitExp`；整型字段用 `m_nCommUnitExp`（实为 0）。负数用 `(int)(v-0.5)`。
4. **FCHB/FCCI 回复**：先写 `base+0102` 起 7 个双字 `[cmd, 0, 0, 0, result, 0, 0]`，再单独写 `0100=1`；cmd 分别为 13、14。FCHB 的 P2 不读，成功模板号不上报。
5. **FPRD**：只读 `base+0018` 三个双字并落 CSV，不写任何应答。
6. **位置码**：十进制每位一个 1 起位置号，"10" 特殊处理为第 10 位；越界整条命令失败。
7. **精度判定开关**：只有四轴平台或 `m_bOneAlignPrecision` 才可能回 3；用 `|偏差| ≤ 精度`（含等号），判据类型 0 用产品偏差、1 用平台偏差；不含 `AlnTargetOffset`；无最大次数，循环次数由 PLC 控制。
8. **运动量超限**：在精度判定之前；按方向修正和目标偏移之后的 `GetAlignPlatformOffset` 与上下限比较（严格大于 / 小于才算超限）；UVWR 管控模式（1）实际不限。
9. **补偿索引**：偏差、基准、目标固定三种索引在对位前写入产品参数与对位工具两处；区域补偿只在 2 位置且不分离时按 Mark 中点重算。
10. **跨 PC 目标模式 1** 会把所有目标位置标为 OK（未收到的用旧值）——复刻时保持一致或显式告警。
11. **CIM**：绝对地址；float 拆成 2 个 int16 低字在前 + 1 个 0 间隔；仅数据变化时才发；仅 MC 二进制与 Keyence PC-Link socket 两种协议。
12. **手动选点通知**：0114=1/0，夹住整个手动选点过程，工作线程同步阻塞。
13. **CSV 格式**：日期 `yyyy.MM.dd`、时间 `HH:mm:ss:fff`、坐标 `%.4lf`、未拍位置写 `0,0`；文件名带平台号+1。

## 疑点与缺陷

1. **对象/目标虚拟模式值超出 0–3**：位置向量为空，`IsAllMarkImagePosOK(空)` 很可能为真，会放过未拍的 Mark（9763–9789）。
2. **目标虚拟索引写死 4–7**：只适用于 8 位置分离布局，其他布局会越界或查错位置。
3. **`nBenchOffsetIndex` 未使用**：基准补偿索引被设成 `nOffsetIndex`（9884、10056）；`nOffsetIndex` 在调用路径上恒为 0。分发处的 FACO 也算了 `P1-1` 却不用（:382）。
4. **跨 PC 模式 1 把全部 `m_vbOK` 置 TRUE**（9957–9960）：没收到的目标位置会用陈旧平台坐标参与对位。
5. **超限分支里的 `AddLastTargetOffsetForAln`**（10164）改的是缓存副本，结果被丢弃，属死代码；成功路径 10206–10220 同理（调用者会重新取）。
6. **精度日志的字段错配**：标题是"最终对位精度"，填的却是平台移动量 `dXMove/dYMove/dDMove`（10184）；时间日志的次数写 0 而 `nTimes=1`（10198）。
7. **`IsAlignPrecisionFinished` 忽略次数参数**（vsBaseAlignTool.cpp:26366）：拍后自动对位没有最大次数保护，靠 PLC 限次。
8. **`ConvertXYD2UvwrAndJudge` 恒 FALSE**：UVWR 运动量管控模式等于关闭超限保护（vsBaseVisionAlign.cpp:52397）。
9. **FCHB 的 P2 不解析、`nStartPatIndex` 写死 0、成功模板号不上报**；"=9 用上次成功模板"在这条路径上不可达。
10. **FCHB 用对象搜索延时**（10924），没有检测专用延时；曝光切换失败只报警继续拍（10902–10906）。
11. **FCHB 安全检查重复**：入口和串行函数各查一次（10755–10773 与 10815–10833），无害但冗余。
12. **FPRD 内存泄漏**：`new CPlatformXYDAxisPos` 在读轴失败时直接 `return FALSE` 未释放（10702–10710）；读轴失败也没有设置错误提示。
13. **UVW 原始值指数**：X1X2Y 平台的 X2 用了 Y 指数换算（CommProtocolXYDFast_LianDe.cpp:387）；X/Y 指数相同时无影响。
14. **SaveImageSearchMarkPos**：位置数不在 2–5（或其分离翻倍）时，数据列数为 0，但表头仍走 else 写 `Pos1,Pos2`；未知 `nSearchMode` 时数据行没有日期/时间/ID 前缀；10373–10374 是无效语句；`cUVWAlignOffset` 未用。
15. **FCCI 部分失败不回滚**：前面位置已在对位工具内存里被覆盖，但没有保存，内存与配置不一致直到重载；`&&` 短路导致后续位置不再尝试；11195 的首次 `GetAllCalibratedInfo` 结果没被使用。
16. **CIM 线程**：
    - 发送失败后 Start 已清零、不置 Finished，剩余项跳过且数据未变就**永不重发**。
    - `m_pCimData` 是两个通信口共用的一份，第二个口检测不到变化，双口时只有先更新的那个口会发。
    - 读写 `m_pCimData` 没有加锁。
    - 结构体缺省构造里 `m_bEnableXYDPrecisionSend` 被赋值两次（CommProtocolProcess.h:675/677），无害。
17. **ExcuteManualSearch_LianDe** 的返回值含义是"做过手动选点"，不是"全部位置都已成功"：用户只补了部分位置也返回 TRUE（只要没有取消）。`SendMessage` 在工作线程里同步等待 UI，界面线程阻塞时会死锁风险。
18. **ReportAlignResultAfterGrabOver_LianDe 不重试**：两次写之间失败时 PLC 可能已拿到新移动量，但 0100 没置位，表现为超时；非 PLC 协议完全不回复。
