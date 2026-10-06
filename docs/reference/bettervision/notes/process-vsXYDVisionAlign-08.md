# process-vsXYDVisionAlign-08 对位主流程（各 PLC 指令执行体）第 8/8 段（行 66824–71447）

> 范围：`VisionASM10/vsXYDVisionAlign.cpp` 第 66824–71447 行（共 4624 行），已逐行读完。下文行号**未注明文件的一律指该文件**；引用别的文件时写全名。
> 本段主体：FCHC（检测候选搜索）尾段、FVAS（虚拟 Mark 开关）、FDRP（基准拾取计算）、FMCO（一次算多组补偿）、FACO 外壳、产品 ID / 二维码读取、**点胶全套**（FGTH 胶针示教、FGLU 路径计算下发、GluePathPlan.xml 读写、路径超限与单调性校验），以及全文件共用的 `Check*` 前置检查族。
> 为说清寄存器与数值，额外核对了 `CommProtocolXYDFast.cpp`、`RegisterAddressDef.h`、`vsBaseVisionAlign.cpp`、`vsAlignTool10/vsXYDAlignTool.cpp`、`vsAlignTool10/vsBaseAlignTool.cpp` 的相关函数（只读取证，不属本分片覆盖范围）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcXYDVisionAlign::OnSerialCameraACFInspectCandidateExFCHC(int, std::vector&lt;int&gt;, int, int) | 66726–67001（本段只含 66824–67001 尾部） | FCHC 多位置检测：延时→采图→按候选区间搜索→显示/VDB→回报 |
| vcXYDVisionAlign::OnlineSetProductVirtualAln | 67004–67110 | FVAS：打开/关闭当前产品的虚拟对象 Mark 并存盘 |
| vcXYDVisionAlign::OnlineExFDRP | 67113–67293 | FDRP：读拾取轴位→拍对象→计算并保存基准拾取信息 |
| vcXYDVisionAlign::OnlineAlignExFMCO | 67296–67799 | FMCO：用第 0..N-1 组补偿各算一次对位，汇总回报 |
| vcXYDVisionAlign::ReportMulAlignPosResultFMCO | 67802–67915 | FMCO 回报（PLC：临时区写多组偏差+状态+触发；字符串：一帧） |
| （注释掉）vcXYDVisionAlign::OnlineAlignFACO 旧版 | 67917–67935 | **死代码**：旧 FACO 分派（多结果 / 单结果） |
| vcXYDVisionAlign::OnlineAlignFACO | 67937–67958 | FACO 外壳：直接转 `OnlineAlignExFACO`（34097，见分片 04） |
| （注释掉）vcXYDVisionAlign::OnlineAlignMulExFACO | 67960–68571 | **死代码**：一张图多个搜索结果逐个对位、一次发多组结果 |
| vcXYDVisionAlign::CommunicateGetAlignProcessProductID | 68574–68635 | 从 PLC 二维码寄存器读产品 ID（单 ID） |
| vcXYDVisionAlign::CommunicateGetAlignProcessProductDoubleID | 68637–68680 | 读双 ID（寄存器区前一半 / 后一半） |
| （注释掉）vcXYDVisionAlign::CommunicateGetAlignProcessProductID(CString&amp;) 旧版 | 68682–68759 | **死代码**：旧版 9 个双字解 36 字节 |
| vcXYDVisionAlign::SingleCameraGlueTargetSearchExFTGT | 68761–69053 | 点胶示教用的目标位单次搜索（读轴、取当前帧、目标候选模板搜索） |
| vcXYDVisionAlign::GetCurProductTeachInfo | 69056–69065 | 取当前产品第 nEx 套点胶示教信息 |
| vcXYDVisionAlign::GetAlignToolTeachInfo | 69067–69075 | 取对位工具里第 nEx 套点胶示教信息 |
| vcXYDVisionAlign::ExecGlueAlign | 69078–69081 | 转调 `m_pAlignerTool->ExecuteGlueAlign()` |
| vcXYDVisionAlign::GetGluePathPlanInfoFileName | 69084–69121 | 拼 `…\Jobs\%03d\GluePathPlan.xml`，存时建目录、读时查存在 |
| vcXYDVisionAlign::LoadGluePathPlanInfo | 69124–69315 | 读 GluePathPlan.xml 到产品 `m_vcAlnGluePath`（错误码 1–8） |
| vcXYDVisionAlign::SaveGluePathPlanInfo | 69317–69465 | 写 GluePathPlan.xml（错误码 1–7） |
| vcXYDVisionAlign::LoadCGluePathToolParam | 69467–69643 | 读路径工具级参数（有效位、相机-胶针偏移、Mark 坐标/轴位） |
| vcXYDVisionAlign::SaveCGluePathToolParam | 69645–69722 | 写路径工具级参数（"%.3f"） |
| vcXYDVisionAlign::LoadCGlueElementData | 69724–69898 | 读单个路径元素的 30 个字段 |
| vcXYDVisionAlign::SaveCGlueElementData | 69900–69933 | 写单个路径元素的 30 个字段 |
| vcXYDVisionAlign::SaveGlueTeachInfo | 69935–69970 | 把对位工具中的示教结果写回产品并存 xml，失败回滚 |
| vcXYDVisionAlign::OnlineProductGlueFGLU | 69972–70430 | FGLU：可选先对位→点胶对位→路径超限/顺序校验→回报路径 |
| vcXYDVisionAlign::JugeGlueMoveAxisIsWarning | 70433–70565 | 路径各点轴坐标是否在 [Min,Max]（真=合格） |
| vcXYDVisionAlign::JugeGlueMoveAxisOrderIsOk | 70568–70739 | 每条路径点序列 X、Y 都须单调（升或降） |
| vcXYDVisionAlign::OnlineGetCurGluePathParamData | 70742–70782 | 取点胶计算结果填入路径副本（数量须一致） |
| vcXYDVisionAlign::UpdateGluePathData | 70785–70886 | 按"每元素 3×(起偏+终偏+1)"布局把结果轴位写回元素 |
| vcXYDVisionAlign::OnlineProductGlueFGTH | 70889–71085 | FGTH：胶针拍照→目标转对象像素→读备份轴→算相机-胶针关系→存 |
| vcXYDVisionAlign::ReportProductGlueFGLU | 71089–71221 | FGLU 回报（偏差可选、路径分块写、状态、触发） |
| vcXYDVisionAlign::ReportProductGlueFGTH | 71223–71280 | FGTH 回报（状态+触发 / 字符串一帧） |
| vcXYDVisionAlign::CheckSysParamIsSafe | 71283–71331 | 平台信息/配置/相机数/位置数/通信 0/对位工具非空 |
| vcXYDVisionAlign::CheckProductIsSafe | 71333–71360 | 当前产品号在范围内、产品与对位参数非空 |
| vcXYDVisionAlign::CheckAllCameraIsGrabing | 71362–71371 | 全部位置相机都在采集 |
| vcXYDVisionAlign::CheckCameraIsGrabing | 71373–71393 | 指定位置相机采集检查，失败位置记入位掩码 |
| vcXYDVisionAlign::CheckObjectSearchToolValid | 71396–71407 | `m_bValidObjectSearchTool` |
| vcXYDVisionAlign::CheckTargetSearchToolValid | 71409–71420 | `m_bValidTargetSearchTool` |
| vcXYDVisionAlign::CheckInspectSearchToolValid | 71422–71433 | `m_bValidInspectSearchTool` |
| vcXYDVisionAlign::CheckCalibrateSearchToolValid | 71434–71445 | `m_bValidCalibSearchTool` |

本段无宏、无全局表、无结构体定义、无条件编译（已用脚本扫描 66824–71447 行首 `#`）。用到的外部常量：`ALIGNOFFSETNUM=25`、`ALIGNBENCHOFFSETNUM=25`、`INSPECTCANDIDATENUM=5`（vsAlignTool10/Include/vsAlignToolDef.h:22/23/30），`MUTITARGETMAXNUM=8`（vsBaseVisionAlign.h:125）。

## 工作原理

### 0. 本段指令一览

| 指令 | 分派处（本文件） | 参数换算 | 执行体 | 回报 |
|---|---|---|---|---|
| FCHC 检测候选 | 4620–4642，置 `m_bObjectSearchTest=TRUE` | pos=P1-1, start=P2-1, end=P3-1 | `OnlineACFInspectCandidateExFCHC`（66196），pos==11 走本段向量版 | `ReportACFInspectResultFCHC`（44353） |
| FVAS 虚拟 Mark | 5423–5438 | P1≠0 → 开 | `OnlineSetProductVirtualAln` 67004 | `ReportSetProductVirtualAlnFVAS` |
| FDRP 基准拾取 | 1690–1717 | 角度号=P1（须 1–4）；扩展开时 ex=P2-1，越界归 0 | `OnlineExFDRP` 67113 | `ReportResultFDRP`（44412 起） |
| FMCO 多组补偿 | 4071–4089 | N=P1，负数取绝对值 | `OnlineAlignExFMCO` 67296 | `ReportMulAlignPosResultFMCO` 67802 |
| FACO | 3206 | 见分片 01/04 | `OnlineAlignFACO` 67937 → `OnlineAlignExFACO` | 分片 04 |
| FGTH 胶针示教 | 1772–1800 | pos=P1-1, pat=P2-1；扩展开时 ex=P3-1（越界归 0） | `OnlineProductGlueFGTH` 70889 | `ReportProductGlueFGTH` 71223 |
| FGLU 点胶 | 4519–4556 | glueOffset=P1-1；扩展开且扩展协议=`eExProReserved1` 时 ex=P2-1（P2≤0 先改 1）；选项"对位后算路径"开时 alignOffset=P3-1（P3∉[1,5] 改 3） | `OnlineProductGlueFGLU` 69972 | `ReportProductGlueFGLU` 71089 |

### 1. 公共前置检查与"成功/失败"判定机制

- `CheckSysParamIsSafe`（71283）：先 `SetErrCodeType(eOK)`，再依次要求 `m_pPlatformInfo`、`m_pVisionASMConfig` 非空、`m_nCamNum>0`、`m_nPositionNum>0`、**`m_CommObj[0].m_pComm` 非空**（只查 0 号通信口，不管当前 nCommIndex）、`m_pAlignerTool` 非空。错误类型依次为 ePlatformInfoIsNull / ePlatfromConfigIsNull / ePlatformCamNumError / ePlatformPosNumError / eCommToolIsNull / eAlignToolIsNull。
- `CheckProductIsSafe`（71333）：当前产品号 ∈ [0, Count)，产品指针、对位工具里的 `CAlignerParam` 非空（直接解引用 `m_pAlignerTool`，依赖前一项已查）。
- `CheckCameraIsGrabing`（71373）：逐位置 `IsPosCameraGrabbing`，不在采集的位置号收集起来，`SetErrCodeType(eCameraNotGrab, vnPos)` 会把它们按位或进 `m_LastErrCode.nPos`（vsBaseVisionAlign.cpp:54003–54016）。
- 四个 `Check*SearchToolValid`（71396–71445）只看对应 `m_bValid*SearchTool` 布尔量。
- **状态栏成败由错误码决定**：`ShowErrInfo()` 里 `m_bStatusBar = (m_LastErrCode.nErrCode == eOK)`（vsBaseVisionAlign.cpp:54058）。所以"先 SetErrCodeType 再 ShowErrInfo"决定了后面用 `m_bStatusBar` 作回报结果的指令（如 FMCO）是成功还是失败。`ShowAlignErrInfo` 先把对位工具 `GetAlignErrInfo1()` 的 −1/−2/−3/−4… 映射成 eCalibEmpty/eCalibErro/eObjectImageSearchErr/eTargetImageSearchErr 等（54073 起）。

### 2. FCHC 检测候选搜索（尾段 66824–67001）

前半段（66726–66823，在分片 07）做完检查、组 `vsmSearchMode=eInspectSearch`、可选检测曝光切换。本段：

1. **延时**：`Sleep(GetObjectSearchDelayTime())`（66841–66843）——注意用的是**对象**搜索延时，不是检测专用延时。
2. 隐藏检测/目标图形（66851–66852）；`SnapSearchImage(vnPosIndex)` 采图，失败 → 回报失败、IDS_SB_GRAB_FAILED（66854–66862）。
3. **候选模板区间**（66866–66941），设 s=nStartPatIndex、e=nEndIndex（均已减 1）：
   - 若 s ≥ e：所有位置只搜模板 s（起止都设 s），`SearchMark` 一次。
   - 否则若产品参数 `GetInspectCandidateSyncEnable()`（"检测候选同步"）为真：起点 t = s（当 0≤s<5）、= 位置 vnPosIndex[0] 上次成功的模板号（当 s==9，即 P2=10）、否则 0；对 j=t..e 逐个"所有位置同用模板 j"调 `SearchMark`，**第一次成功即停**。
   - 否则（非同步）：每个位置各自设区间 [t_i, e]（t_i 规则同上，s==9 时取各位置自己的上次成功号），只调一次 `SearchMark`，由搜索层在区间内逐候选尝试。
4. 显示结果；`m_DataRecord.m_bSaveVDBFile` 为真时同步 `ExeSaveVDBFile`（66950–66956）。
5. 失败 → `ReportACFInspectResultFCHC(nComm, FALSE)`，提示 IDS_SB_DISTANCE_INSPECT_FAIL（66965–66974）。成功 → 状态栏 IDS_ACF_INSPECT_SUCCESS；若 `m_bObjectSearchTest`（独立 FCHC 指令时为真）则 `ReportACFInspectResultFCHC(TRUE,-1)`（66998）——**参数错位，见疑点 1**。
6. 回报寄存器（CommProtocolXYDFast.cpp:35887–35950）：双字模式且 `m_bReadWriteAxisPosWithCmd` 时写 base+50 起 3 个值 [VISION_CMD_VAL_TRIGGERED, cmdVal, 0/−1]（自带触发，不再单独置触发位）；否则写 base+52 起 [cmdVal, 0/−1]（第 3 个值留 0，"成功模板号"写入已被注释），随后 `SetVisionPlatformTrigger`。

### 3. FVAS 虚拟 Mark 开关（67004–67110）

检查系统/产品 → 产品数 >0（否则 eProductDataIsNull）→ `SetCurProductVirtualAln(b)`：把当前产品 `m_pAlignerParam->SetVirtualObjectMarkEnable(b)` 并 **立即 `SaveProductDataInfo` 落盘**（vsBaseVisionAlign.cpp:40445–40470）→ `PostMessageUpdateCurProductAlignInfo` → 回报成功；状态栏显示 IDS_VALN_SETTING_ON/OFF。没有拍照、不碰位置槽。耗时标签"打开/关闭虚拟mark耗时"。

### 4. FDRP 基准拾取计算（67113–67293）

1. `CheckSysParamIsSafe`；角度号 nAngleIndex 必须 ∈ {1,2,3,4}，否则 eCmdParamIsError 回报失败（67283–67290）。
2. `GetCalibAlignerBenchPickPlatformAxisPos(nComm)`：读 PLC 当前轴位存为 `m_BenchPickPlatformAxisPos`（38041，分片 04）；失败 → IDS_WARNING_PROCESSING_GETBENCHPICKPLATAXISPOSFAILED。
3. 拍对象：对象多 Mark 模式（`GetObjectMultiMarkMode().m_nMultiMarkMode != eMultiMark_None`）只拍位置 0；否则拍 **0..m_nPositionNum-1 全部位置**，都走 `OnSerialCameraAlignerObjectSearchExFOBJ(vnPos, nComm)`，**返回值被忽略**（67171–67232）。此时 `m_bObjectSearchTest` 为假，FOBJ 内部不回报。
4. `ExecuteBenchMarkPick(nAngleIndex-1, nExProductIndex)`（67234）→ 成功再 `SaveBenchMarkPick()` → 成功提示 `IDS_CALCU_0_SUCCESS + 角度号-1`、记耗时、回报 TRUE；任一失败提示 `IDS_CALCU_0_FAILE + 角度号-1`、回报 FALSE。
   - **签名是 `ExecuteBenchMarkPick(nCommIndex, nIndex, nEx=0)`**（38190），实参错位：角度号-1 落到 nCommIndex，扩展号落到 nIndex（角度槽），nEx 恒为 0。对位库 `ExacuteBenchMarkPick` 用 nIndex 作角度槽写 `SetFixPlatformPos/…(…, nIndex)`（vsXYDAlignTool.cpp:102–105）。**结果：不开扩展时 4 个角度号都写进角度槽 0**（分片 04 疑点 1 已提）。

### 5. FMCO 一次计算多组补偿（67296–67799、回报 67802–67915）

**用途**：同一次对象/目标拍照结果，分别套用第 0、1、…、N-1 组"对位补偿 + 基准补偿"各算一次平台偏差，一次回给 PLC（例如同一产品多个贴合位）。

步骤：
1. 检查：系统、产品、全部相机采集中、对象搜索工具有效、产品号/产品指针（67373–67446）。`m_pAlignerTool->SetIsReadTargetPlatformPos(FALSE)`（67449）。
2. **未开多目标**（`!m_bEnableMutiTarget`）：要求 `m_bTargetMarkSearchSucceed`，否则 eTargetSearchErr；`CheckTargetDistance()`、`CheckTargetAngle()`（67454–67502）。
3. 对象：要求 `m_bObjectMarkSearchSucceed`（eObjectSearchErr），`CheckObjectDistance()`（67507–67538）。**不做对象角度检查**。
4. 循环 i = 0 .. min(N, 25, 25)-1（67545）：
   - 开多目标且 i<8：`m_nMutiTargetCurIndex=i`，从缓存取第 i 组目标——`m_vbMutiTargetMarkOK[i]`、`m_vMutiTargetMarkImagePos[i]`、`m_vpMutiTargetPlatformAxisPos[i][pos]`，写入目标结果、目标轴位、临时目标轴位，刷新显示，再做目标尺寸/角度检查；该组未成功 → 提示"第 i+1 组多目标搜索失败"，整条指令失败（67549–67608）。i≥8 时沿用上一组目标。
   - 临界区 `m_csAlignerOffset` 内把**产品参数与对位工具参数**的 CurAlignerOffsetIndex、CurAlignerBenchOffsetIndex 都设为 i（67610–67617）。
   - 选项 `m_bEnableAlignBenchCenter`：先以图像中心十字为目标（`SetDefaultCrossBenchTargetSearchMarkPos(TRUE)`、`SetInnerAlignBench(TRUE)`）算一次"居中对位"，取 `pBenchPlatformXYDAxisPos/cpBenchOffset`，再恢复真实目标（67622–67667）。**这两个结果在 FMCO 里后面没用到**。
   - `ExecuteAlign()`（默认 nAlnIndex=0、bInspect=TRUE，vsBaseVisionAlign.cpp:38580）；失败 → 整条失败。
   - 结果：cp = `GetAlignPlatformOffset()`，若产品参数 `GetEnableAlnTargetOffset()` 则 cp.x += AlnTargetOffsetX、cp.y += AlnTargetOffsetY（角度不加）。界面量 dX/dY/dDOffset 用 `GetAlignProductOffset()` 同样加偏。
   - `vpPlatformXYDOffset.push_back((cp, i))` **先入列**，再 `IsAxisMoveOverRun(cp)`：超限 → 置 `bPlatformMoveOverflow=TRUE` 并 break（67712–67732）。
   - 记录精度/时间日志（`m_bAlignerPrecision`、`m_bAlignerTime`）。
5. 循环后：超限 → 提示 IDS_PLATFORM_MOVE_OVERFLOW（`ShowErrInfo` 因错误码 ePlatformMoveOverFlow 把 `m_bStatusBar` 置假）；否则状态栏成功。最后 `ReportMulAlignPosResultFMCO(n, 列表, m_bStatusBar)`。

**数值要点**
- `GetAlignPlatformOffset`（vsBaseAlignTool.cpp:31961）与 FACO 下发用的 `GetAlignPlatformPosOffset`（32096）区别：后者再按 `m_bAlignOffsetReverseX/Y/D` 取反。**FMCO 回给 PLC 的是不含"补偿量取反"开关的显示版偏差**，复刻时要原样保留。两者都含：坐标轴方向 eDirectNegative 取反、XDPY 类平台 Y 取反、贴合平台补偿。
- `IsAxisMoveOverRun`（vsBaseVisionAlign.cpp:52180）：`m_nMoveLimitJudgeMode==1` 走 UVWR 换算判定；否则逐轴有符号比较 `x>MaxX ∨ y>MaxY ∨ d>MaxD ∨ x<MaxX_LowerLimit ∨ …`（配置键 AxisMoveMaxX/Y/D、AxisMoveMaxXLowerLimit…，vsBaseVisionAlign.cpp:3809 起）。

**回报（PLC 寄存器协议，67827–67900）**
- 成功：① 临时区 `m_nPLCTempBaseRegAddr` 起写 1+4N 个值：[N, (i+1, X, Y, D)×N]；命令参数顺序为 YXD 时组内改为 (i+1, Y, X, D)（CommProtocolXYDFast.cpp:37496–37764，单字模式同址 37777）；X/Y/D 分别用 `m_nCommXUnitExp/YUnitExp/DUnitExp` 整数化，序号用 `m_nCommUnitExp`。② 状态：双字 base+52 写 [cmdVal, 0]；单字 base+21 写 [VCmdValue, 1]（38039–38097）。③ `SetVisionPlatformTrigger`。④ 翻译日志。
- 失败：只写状态（双字 [cmdVal, −1] / 单字 [VCmdValue, 2]）→ 触发。不写偏差。
- 字符串协议：一帧 `头 + FMCO + 分隔 + 结果(0/−1) + 分隔 + N + Σ(分隔 序号 分隔 X 分隔 Y 分隔 D) + 尾`（CommProtocolXYDFast.cpp:2841–3179）。
- 任何一次写寄存器失败（未收到/状态非成功）立即 `return FALSE`，后续步骤（含触发）不再执行。

### 6. FACO 外壳与死代码

- `OnlineAlignFACO`（67937）只有一行：转 `OnlineAlignExFACO(n, offset, bench, ex, tarFix)`。
- 67917–67935 与 67960–68571 整段注释：旧"多结果对位" `OnlineAlignMulExFACO`——取对象位置 0 当前成功模板的全部搜索结果（主点 + 辅助点作位置 1），逐个设对象结果、`SetObjectInfoToAlignTool_MultiEx/SetTargetInfoToAlignTool_MultiEx`、可选"按区域选补偿号"（两 Mark 中点 → `GetAlignOffsetByArea`）、居中对位、对位、超限判定、收集 `vcpOffset` 与拾取修正，最后 `ReportAlignMulResultFACO`。另含"通过 PLC 交换目标图像坐标 / 平台坐标"（`m_nTarInfoCommModeInDiffPC==2/1`）的分支。均不参与编译，复刻可忽略，但说明曾有"一图多料一次回多组结果"的需求。

### 7. 产品 ID / 二维码读取（68574–68680）

- 读：`PackPlcReadQRCode`——**无论单/双字设置一律按单字读**，从 `m_nQRRegAddr` 读 ⌈`m_nQRRegAddrNum`/2⌉ 个字（CommProtocolXYDFast.cpp:34234–34269）。`m_nQRRegAddrNum` 实为字符数。
- 解：每字拆 2 字节，默认低字节在前，`m_bHightLowerAddrChange` 为真时高字节在前；若字节总数 ≠ 字符数（奇数个字符）把最后一字节置 0（34580–34603）。
  - 单 ID（`IntQRCodeToString`，34540）：每字节 32≤c<128 原样，否则替换为全角"？"（**不会去掉**，所以尾部补 0 的寄存器会变成一串"？"）。
  - 双 ID（`IntQRCodeToDoubleString`，34402）：字节序列前一半→ID、后一半→ID1；32≤c<128 且不是 `" * / : < > ? \ |` 才保留，其余**删除**（文件名非法字符过滤）。
- 落变量：单 ID 版按通信口存——口 0 → `m_strProductID1`，口 1 → `m_strProductID`；未开多通信时 `m_strProductID = m_strProductID1`（68618–68631，注释"20231221 wm 单通信时只读取一个 id"）。双 ID 版：`m_strProductID`=前半、`m_strProductID1`=后半。
- 调用方：折弯带产品 ID（316，`GetBendInfo().m_bBendingProductID`）、图片按 ID 命名（16363、21802，`m_DataRecord.m_bImageName`）、双 ID（25139，`m_bCurrentReadId`）、FQRC 存二维码（46423）、vsXYDVisionAlign_Ex.cpp:1163/1613、vsXYDVisionAlign_Liande.cpp:1010/2393。

### 8. 点胶数据模型与 GluePathPlan.xml

**文件位置**（69084–69121）：`<exe 目录>\<m_strPlatformDetailSavePath>\Jobs\<产品号+1 三位补零>\GluePathPlan.xml`。保存时目录不存在就建；读取时用 `_access` 查文件存在。

**结构**（Load 69124–69315 / Save 69317–69465）：
```
Config
 ├ GluePathToolCount          = 扩展数（须 = m_nMultiCalibExtensionMaxNum+1 才允许保存）
 └ GluePathTool{i}
    ├ Valid, ImageSizeType, CamToGlueOffsetX, CamToGlueOffsetY
    ├ MarkPlatformPos1{X,Y}, MarkPlatformPos2{X,Y}, MarkImagePos1{X,Y}, MarkImagePos2{X,Y}
    ├ MarkAxisPos{k}{X,Y,D}   k=1..m_vpProductMarkAxisPos.size()
    ├ ElementCount
    └ GluePathElement{j}: 元素字段 + StartOffsetPointCount + StartOffsetPoint{k}(元素字段) + EndOffsetPointCount + EndOffsetPoint{k}(元素字段)
```
**元素字段**（69724–69933）：PathType、PathTypeName，以及 Mark/Axis/Platform/Image 四套坐标各自的 Start/Mid/End 的 X、Y（共 24 个 double），AxisSpeed（int）、RotationAngle（int）、OffsetDis（double）。路径类型：`eGlueGuiType_Point` 只用 Start；`LineSeg` 用 Start、End；`CircularArc` 用 Start、Mid、End。工具级字段保存为 `"%.3f"`（69654–69717），元素字段用 `AddElem(double)` 默认格式。

**载入细节**：先清空当前产品所有路径工具的元素；按 `min(GluePathToolCount, 产品扩展数)` 读取；元素用 `new CGluePathElement(NULL, PathType)` 创建，起/终偏移点 `SetParentPath` 挂到主元素；缺失的工具级字段取 0/false；`MarkAxisPos` 读成临时对象后 `SetGlueSearchMarkAxisPos(i,p)` 再 delete（69610–69640）。错误码：1 产品号<0、2 无配置、3 产品号越界、4 无平台信息、5 文件不存在、6 产品空、7 xml 载入失败、8 缺 Config/GluePathToolCount；保存另有 6 扩展数不符、7 写文件失败。成败都写过程日志"-----加载点胶配置…"。

**示教信息**：`GetCurProductTeachInfo/GetAlignToolTeachInfo`（69056/69067）分别取产品参数和对位工具参数里的 `CGlueTeachInfo`。`SaveGlueTeachInfo(nEx)`（69935）：备份旧示教信息与旧路径工具 → 把对位工具里的示教信息写进产品参数 → 路径工具 `SetCamToGlueOffset(示教的相机-胶针偏移)`、`m_bIsValid=true` → `SaveGluePathPlanInfo(当前产品)`；失败时恢复两者并置 eGluePathInvalid。

### 9. FGTH 胶针示教（70889–71085，搜索体 68761–69053）

**目的**：求"相机 → 胶针"的平台坐标偏移 `CameraToGlueOffset`，供 FGLU 由对象 Mark 推算点胶轴位。

**设计意图**（按对话框调用 DlgCalcCamToGlue.cpp:680 的正确参数顺序理解）：
1. P1 位置必须在目标半区：`posNum/2 ≤ pos < posNum`，否则 eCmdParamIsError（70893–70909）。`SetAlignExProductIndex(nEx)`。
2. **目标位搜索** `SingleCameraGlueTargetSearchExFTGT(nComm, nCalibPos, nMoveIndex, nPatIndex)`：
   - 检查系统、`nMoveIndex < m_vpmpCalibMarkImagePos.size()`（越界直接返 FALSE，不提示）、产品、全部相机采集。
   - `CommuciateGetPlatformAxisAbsPos(nComm)` 读当前轴位（base+14 起 X/Y/D）→ `SetTargetPlatformPos(axis, nCalibPos)` + `SetTempTargetPlatformAxisPos`（68888–68929）。
   - 取标定槽 `m_vpmpCalibMarkImagePos[nMoveIndex]`，先把该位置标记无效；**不重新采图**，临界区内把当前连续采集帧 `m_vImageInput[pos]` 拷到 `m_vImageSearch[pos]`（68955–68960）。
   - `ExecuteAlnTargetSearch(pos, nPatIndex)`：用**目标搜索工具的第 nPatIndex 个候选**搜索；成功写 `m_vSeachResults[pos]` 和标定槽；失败 → eTargetSearchToolInvalid、IDS_CMB_GLUE_SEARCH_FAILED。
   - 可选存图 `…-CHxx-ImageCalcGlueToCamSearch.bmp`（需 `m_bSaveAllImage && m_bAlignerSearchPltfmInfo && m_bCommunication`，循环编号上限 `m_nSaveFailedImageNum`）。
   - `SetTargetMarkSearchResults(*标定槽)`——把**整个标定槽**（含其他位置的旧值）设成目标结果。`nAutoMode` 未使用。
3. `pTeach = GetTargetPlatformPos(pos)` → `SetCalibPlatformPos(pTeach)`：这就是"胶针示教时的轴位" `m_PlatformAxisPos`（70932–70970）。
4. 目标像素 → 对象像素：`ConvertTarImgPosToObjImgPosUsingImageHomographyProject(cpObj, pos, cpTar)`。只在对象/目标相机分离时可用；`m_bTarObjCamSepNoAxisCalib` 时用关联标定的单应矩阵 `m_PlatformTranferH`（XYPD 平台用逆投影，索引 pos−markNum/2）；否则经平台坐标中转（vsBaseAlignTool.cpp:19440–19500）。
5. `CommuciateGetPlatformAxisAbsPosBackup` 读**备份轴位**（双字 base+22 起，单字 base+14 起，CommProtocolXYDFast.cpp:15942–15969），作为对象相机侧的"关联轴位置"。
6. 改写对位工具输入：目标结果位置 0 = cpObj（OK），目标轴位[0] = 备份轴位（71024–71039）。
7. `m_pAlignerTool->ExecuteCameraToGlue(0, nEx)`（vsXYDAlignTool.cpp:7245–7323）：
   - P = ImageToPlatform(标定索引 0+nEx·markNum, 目标结果[0], 目标轴位[0])；
   - 若 X/Y 轴坐标类型为 `eDirectPositive`，P 对应分量取反（注意是"正向取反"）；
   - **CameraToGlue = (Teach.x − P.x, Teach.y − P.y)**，写入 `GlueTeachInfo(nEx)`。
8. `SaveGlueTeachInfo(nEx)`；成功 → 状态栏 IDS_CMB_GLUE_TEACH_SUCCEED、回报 TRUE。

**实际代码**（70915）：`SingleCameraGlueTargetSearchExFTGT(nPosIndex, 0, nStartPattern)` 少传了 nCommIndex，见疑点 2。

**回报**（71223–71280）：PLC 写状态（双字 base+52 [cmdVal, 0/−1]；单字 base+21 [VCmd, 1/2]）→ 触发 → 翻译日志；字符串：`头 FGTH 分隔 0/−1 尾`（CommProtocolXYDFast.cpp:6745–6773）。

### 10. FGLU 点胶路径计算与下发（69972–70430）

**输入**：glueOffset（点胶计算用补偿号）、nEx（扩展/路径工具号）、alignOffset（先对位用补偿号）。
1. `SetAlignExProductIndex(nEx)`；检查系统、产品、对象搜索工具；`m_vcAlnGluePath[nEx].IsValid()`，否则 eGluePathInvalid "请先示教点胶头"（70084–70096）。
2. `SetObjectInfoToAlignTool_MultiEx()` / `SetTargetInfoToAlignTool_MultiEx()`：把第 nEx 套对象/目标图像坐标与轴位灌进对位工具（vsBaseVisionAlign.cpp:38101/38209）。
3. 对象须已找到 + `CheckObjectDistance`。
4. 选项 **`m_bEnableAlignAfterCalcGluePath`**（配置键 `EnableAlignAfterGluePath`，vsBaseVisionAlign.cpp:3940）为真时：
   - `SetIsReadTargetPlatformPos(FALSE)`；目标须已找到 + `CheckTargetAngle`（**不查目标尺寸**）。
   - 补偿号设为 alignOffset → `ExecuteAlign()`；cp = `GetAlignPlatformOffset()` + AlnTargetOffset(X,Y)；`IsAxisMoveOverRun(cp)` 超限 → 回报失败（偏差不发）。
5. 补偿号改为 glueOffset → `ExecGlueAlign()`（对位库 vsXYDAlignTool.cpp:7960–8136）：
   - 对象各 Mark 平台坐标（若当前补偿号的基准补偿/对位补偿非零，先做 Mark 坐标系旋转+平移补偿）；
   - 对每个示教点 k：平台点 = ConvertMarkPlatformPosToPlatformPos(Obj0, Obj1, 示教 Mark 系偏移_k)，绕原点旋转示教角 θ_k，再 ConvertPlatformPosToGlueTeachPlatformPos(ex) 得**点胶轴绝对位置**；
   - `GetGluePlatformMovementResults` 把它们包成 XYD 轴位列表。
6. `OnlineGetCurGluePathParamData(path, nEx)`（70742）：复制产品路径工具；要求 `path.GetGlueTeachMarkNum() == 结果数`（否则清空、epGlueAxisPosIsDifferent）；对每个元素 `UpdateGluePathData`。
   - 每个元素的示教点数 `GetTeachMarkCount = 3·(起偏点数 + 终偏点数 + 1)`（vsVisionAlignDef.cpp:4083），点型元素三点相同。
   - 元素 e 内布局：起偏点 i 用结果[base+3i, +1, +2] 作 AxisStart/Mid/End；终偏点 i 用 [base+3·nStart+3i …]；主元素用 [base+3(nStart+nEnd) …]。只取 X、Y（角度丢弃）。
   - **base 的计算是 `e × GetTeachMarkCount(本元素)`**（70794–70797），见疑点 6。
7. 有效时：cpOffset = 选项开 ? `GetAlignPlatformPosOffset()` : 0（**不加 AlnTargetOffset**，与超限判定口径不同）。
8. `JugeGlueMoveAxisIsWarning`（70433）：逐元素检查用到的轴点（点：Start；线：Start、End；弧：Start、Mid、End；起/终偏移点：各自 AxisStart）满足 `MinX ≤ x ≤ MaxX`、`MinY ≤ y ≤ MaxY`（配置键 GlueAxisMoveMinX/MaxX/MinY/MaxY），首个违规即失败，错误类型区分 Start/Mid/End 与 X/Y。返回真=合格（名字反）。
9. `JugeGlueMoveAxisOrderIsOk`（70568）：对每条路径构造**下发点序列**（与协议完全一致）：
   `S_1..S_ns, P_1..P_{m−1}, E_1(若有), P_m, E_2..E_ne`
   其中 P 为主元素点（点 1 个、线 2 个、弧 3 个），S/E 为起/终偏移点的 AxisStart。要求 X 序列整体非降或非升（相邻差容差 1e−6），Y 同样；任一轴既不升也不降 → eJugeGlueMoveAxisOrderErr。
10. 两项校验失败都回报 FALSE（但字符串协议仍带全部路径数据，见下）；通过 → 回报 TRUE，状态栏 IDS_CMB_GLUE_PATH_PLANNING_SUCCEED。

**回报**（71089–71221）
- PLC，失败或路径无效：写状态 [cmdVal, −1]/[VCmd, 2] → 触发 → 翻译日志。
- PLC，成功：
  1. 若 bSendOffset（=选项"对位后算路径"开）：用 FACO 的打包函数写 cpOffset 到 base+64 起（`RREG_PLATFORM_MOVE_POS_X`，CommProtocolXYDFast.cpp:24066–24090，轴位传 NULL）。
  2. 路径数据：`[路径条数, 对每条路径: 速度(int), X_1, Y_1, X_2, Y_2, …]`，X/Y 用 X/Y 单位倍率；地址双字模式 = `m_nPLCTempBaseRegAddr`，单字模式 = `m_nPLCTempBaseRegAddr + 100`（46511–46714）。用 `CommunicateWriteReg(…, bRegType=true, bOffsetAddr=false)` 分块写：每块 = `m_CommRegAddr[0].m_nMaxWriteRegAddrNum / 2` 个值（未配或 <2 时 100），第 i 块地址 = 起址 + 2·块长·i，每块等 PLC 应答（42040–42130）。**每条路径的点数不下发**，PLC 只能按自己已知的路径形状解析。
  3. 状态 [cmdVal, 0]/[VCmd, 1] → 触发 → 翻译日志。
- 字符串：`头 FGLU 分隔 结果 [分隔 X 分隔 Y 分隔 D] 分隔 条数 Σ(分隔 速度 Σ(分隔 X 分隔 Y)) 尾`；路径无效时只有 `头 FGLU 分隔 −1 尾`（CommProtocolXYDFast.cpp:6560–6742）。

### 11. 跨指令状态

| 状态 | 写入者（本段） | 读取者 / 用途 |
|---|---|---|
| `m_vnInspectSearchStart/EndPatIndex[pos]`、`m_vnInspectSearchSuccessPatIndex[pos]` | FCHC | 下次 FCHC 的 P2=10（s==9）取上次成功模板 |
| 产品 `VirtualObjectMarkEnable` | FVAS（落盘） | 对象搜索/对位走虚拟 Mark |
| `m_BenchPickPlatformAxisPos`、产品 `BenchTargetMarkPickInfo` | FDRP | 拾取类对位（分片 04 ExecuteBenchMarkPick/SaveBenchMarkPick） |
| CurAlignerOffsetIndex / BenchOffsetIndex（产品+对位工具两份） | FMCO 逐组改、FGLU 两次改 | **指令结束不复原**：FMCO 后停在 N−1，FGLU 后停在 glueOffset |
| `m_nMutiTargetCurIndex`、目标结果/目标轴位 | FMCO 多目标时逐组覆盖 | 结束后停在最后一组目标 |
| 目标结果位置 0、目标轴位[0]、`m_PlatformAxisPos`（标定平台轴位） | FGTH 改写 | FGTH 之后若不重拍目标直接 FACO，会用到被改写的目标 |
| 标定槽 `m_vpmpCalibMarkImagePos[move]` | 点胶目标搜索 | 与 FCBP 标定共用 |
| `m_strProductID / m_strProductID1` | ID 读取 | 存图命名、CSV、折弯 |
| 产品 `GlueTeachInfo(nEx)`、`m_vcAlnGluePath[nEx]` | FGTH（SaveGlueTeachInfo） | FGLU |

## 接口与调用关系

**本段调用**
- 本文件：`SnapSearchImage`、`SearchMark`（vsBaseVisionAlign.cpp:35918/39719）、`ExeSaveVDBFile`、`ReportACFInspectResultFCHC`（44353）、`ReportSetProductVirtualAlnFVAS`、`ReportResultFDRP`、`GetCalibAlignerBenchPickPlatformAxisPos`（38041）、`OnSerialCameraAlignerObjectSearchExFOBJ`、`ExecuteBenchMarkPick`（38190）、`SaveBenchMarkPick`、`SetDefaultCrossBenchTargetSearchMarkPos`（31437）、`OnlineAlignExFACO`（34097）、`CommuciateGetPlatformAxisAbsPos`、`CommuciateGetPlatformAxisAbsPosBackup`（39715）、`CommunicateSendReadRegStr`、`CommunicateSendWriteRegStr`（41976）、`CommunicateWriteReg`（42040）、`SetVisionPlatformTrigger`（42173）、`AddLastTargetOffsetForAln`（63831）。
- vsBaseVisionAlign.cpp：`ExecuteAlign`（38580）、`GetAlignPlatformOffset/PosOffset/ProductOffset`（39422–39470）、`IsAxisMoveOverRun`（52180）、`SetCurProductVirtualAln`（40445）、`SetObjectInfoToAlignTool_MultiEx`（38101）、`SetTargetInfoToAlignTool_MultiEx`（38209）、`SetAlignExProductIndex`（38559）、`ExecuteAlnTargetSearch`（44224）、`SetCalibPlatformPos`（36782）、`ShowErrInfo/ShowAlignErrInfo`（54047/54073）、`PackSendTranslateInfo`（1349）。
- 对位库：`vcXYDAlignTool::ExecuteGlueAlign`（7960）、`GetGluePlatformMovementResults`（8154）、`ExecuteCameraToGlue`（7245）、`vcBaseAlignTool::ConvertTarImgPosToObjImgPosUsingImageHomographyProject`（19440）。
- 协议（CommProtocolXYDFast.cpp）：`PackRePlcMulAlignPosResultInfoFMCOAxisPos`（37496）、`PackRePlcAlignResultInfoFMCO`（38039）、`PackReMulAlignPosInfoFMCO`（2841）、`PackPlcReadQRCode`（34234）、`AnalyzeAswPlcReadQRCode`（34384）、`AnalyzeAswPlcReadQRDoubleCode`（34365）、`PackRePlcAlignResultInfoFACOAxisPos`（24066）、`PackRePlcGlueResultInfoFGLUAxisPos`（46511）、`PackRePlcProductGlueFGLU`（46717）、`PackRePlcProductGlueFGTH`（46773）、`PackReProductGlueFGLU`（6560）、`PackReProductGlueFGTH`（6745）、`PackRePlcACFInspectFCHC`（35887）。
- 数据类：`CGluePathTool / CGluePathElement`（vsVisionAlignDef.cpp:4083、4456）、`vcXMLConfigurator`。

**谁调用本段**：工作线程分派（FDRP 1713、FGTH 1796、FACO 3206、FMCO 4087、FGLU 4555、FVAS 5437、FCHC 4637→66237）；`SingleCameraGlueTargetSearchExFTGT` 另被 DlgCalcCamToGlue.cpp:680 调用；产品 ID 读取见 §7；`Check*` 被全文件几乎所有指令入口调用。

## 复刻要点

1. **回报三步顺序**：（可选）数据区 → 状态字（双字 base+52 [cmdVal, 0 成功 / −1 失败]；单字 base+21 [VCmdValue, 1 成功 / 2 失败]）→ 置视觉触发位。任何一步写失败即放弃后续（包括触发），PLC 端将等不到触发。FCHC 在"指令带轴位"模式下改为 base+50 一次写 [已触发值, cmdVal, 结果] 三个字。
2. **FMCO 数据区**：临时区起 [N, (序号=i+1, X, Y, D)×N]，YXD 顺序交换 X/Y 槽位；偏差用 `GetAlignPlatformOffset` + AlnTargetOffset(X,Y)，**不受补偿取反开关影响**；N 上限 25；P1 负数取绝对值；多目标时第 i 组用多目标缓存第 i 组（i<8）。超限即整体失败、不写数据。
3. **FMCO 结束后补偿号停在最后一组**，FGLU 结束后停在 glueOffset——后续 FACO 若不带补偿号参数会沿用，需原样保留或明确改为指令内恢复（会改变行为）。
4. **FGLU 路径点序**：起偏点 → 主路径除最后一点 → 第一个终偏点 → 主路径最后一点 → 其余终偏点；速度为 int 用通用倍率，坐标用 X/Y 倍率；路径条数在首字；每条路径不带点数。分块大小、分块地址步长 = 2×块长（双字）必须一致，单字模式地址额外 +100。
5. **FGLU 校验**：轴坐标闭区间 [Min, Max]；点序 X、Y 各自单调（容差 1e−6，允许相等）。弧必须在单调象限内，否则被拒。
6. **FGTH 公式**：CameraToGlue = 胶针拍照时轴位 − ImageToPlatform(目标像素经单应映射到对象相机像素, 对象侧备份轴位)，`eDirectPositive` 轴先取反。要复刻"意图行为"而非错位实参（见疑点 2），并与用户确认现场是否只用对话框示教。
7. **FCHC 候选规则**：P2/P3 先各减 1；s ≥ e 时只搜 s；同步模式逐模板全位置一起试、首个成功即停；P2=10 表示从上次成功模板开始；搜索前等待"对象搜索延时"。
8. **二维码**：一律按单字读，字节序由"高低地址互换"决定，奇数长度末字节清零；单 ID 不可打印字符替换成全角"？"保留，双 ID 删除不可打印及 `"*/:<>?\|`。
9. **FVAS 每次都会写产品配置文件**；FDRP 角度号只接受 1–4。
10. **`ShowErrInfo` 决定状态栏成败**：错误码为 eOK 才算成功。复刻用统一错误码 → 回报结果的映射，不要靠局部布尔量。

## 疑点与缺陷

1. **FCHC 成功回报参数错位**（66998，同类 66443/66714–66720 在分片 07）：`ReportACFInspectResultFCHC(TRUE,-1)` 对应签名 `(nCommIndex, bResult, nSuccessPatIndex=0)`，实际 nCommIndex=1、bResult=−1（真）。成功回报**总是发往 1 号通信口**；单通信现场（`m_CommObj[2]` 的 1 号口未配置）PLC 收不到成功应答，只能超时。失败分支用的是正确的 nCommIndex。
2. **FGTH 搜索调用少传 nCommIndex**（70915）：`SingleCameraGlueTargetSearchExFTGT(nPosIndex, 0, nStartPattern)` 实为 nComm=位置号、nCalibPos=0、nMoveIndex=模板号、nPatIndex=0。后果：经错误口读轴、在**位置 0（对象相机）**用目标工具候选 0 搜索、写标定槽[模板号]；随后 `GetTargetPlatformPos(nPosIndex)` 与目标结果[nPosIndex] 取到的是旧值。对话框（DlgCalcCamToGlue.cpp:680）的调用顺序正确。
3. **FDRP 实参错位**（67234）：角度号被当成 nCommIndex，角度槽实际用扩展号、扩展号恒 0（分片 04 已述）。
4. **FDRP 忽略 FOBJ 返回值**（67178/67211）：依赖 FOBJ 失败时把 `m_mpObjectMarkImagePos` 置为非全 OK，否则会用旧对象结果计算基准。另外非多 Mark 时拍的是"全部位置"，含目标相机位。
5. **FCHC P2=10 实际几乎不生效**（66868）：s=9 时只要 e<9（P3≤9）就进入"只搜模板 s"分支，用模板号 9 搜索（候选上限 5）。s=−1、e=−1（P2=P3=0）同理搜模板 −1。e 也未限制在 <5。
6. **UpdateGluePathData 偏移基址错误**（70794–70797）：用 `e × 本元素 TeachMarkCount`，只在所有元素起/终偏移点数相同时正确；正确应为前面各元素 TeachMarkCount 之和。
7. **FGLU 偏差口径不一**：超限判定用 `GetAlignPlatformOffset + AlnTargetOffset`（70293–70311），实际下发用 `GetAlignPlatformPosOffset` 且不加 AlnTargetOffset（70377）。超限分支里算的 cpOffset 与 `AddLastTargetOffsetForAln`（会改对位工具内部的运动结果对象）对回报毫无作用（bSendOffset=FALSE）。
8. **FMCO 居中对位结果未使用**（67659–67660）：`pBenchPlatformXYDAxisPos/cpBenchOffset` 算了不用，只多花一次 `ExecuteAlign`。
9. **FMCO P1=0**：循环不执行，`bPlatformMoveOverflow` 初值为 TRUE（67543）→ 显示"平台移动量超限"，但错误码仍是 eOK → `m_bStatusBar` 为真 → 回报"成功、0 组"。提示与结果矛盾。
10. **FGTH 保存失败不回报**（71070 被注释）：PLC 收不到任何应答。成功时只 `SetStatusBarInfo`，没有 `PostMessageUpdateStatusBarInfo`（71082）。
11. **SaveGlueTeachInfo 只写 GluePathPlan.xml**：产品参数里的 `GlueTeachInfo` 只改内存，本函数不调 `SaveProductDataInfo`，持久化依赖别处。
12. **SaveGluePathPlanInfo 有副作用**（69375–69378）：未开扩展时把 `m_pPlatformInfo->m_nMultiCalibExtensionMaxNum` 改成 0；成功日志误写成"加载点胶配置成功"（69457）。
13. **SaveCGluePathToolParam 未定义行为**（69712–69717）：`Format("%.3f", 0)` 把 int 传给 %f。
14. **LoadCGlueElementData 复用同一临时对象**（69240/69247/69267）：xml 缺字段时继承上一个元素的值；`strcpy` 写 `m_szPathType` 无长度保护；`FindElem("GluePathTool%d")` 等结果未检查。
15. **JugeGlueMoveAxisOrderIsOk**：主路径点数为 0（未知类型）时 `vPathData.size()-1` 无符号下溢（70627）；单调要求对弧过严。函数名 `JugeGlueMoveAxisIsWarning` 返回真表示"无告警"，语义反。
16. **FGLU 下标未校验**：`m_vcAlnGluePath[nExIndex]`（70084）无上界检查；glueOffset=P1−1 可为 −1。
17. **FGLU 路径写地址**：双字模式写临时区首址、单字模式写首址+100，两种模式口径不一；分块用 `m_CommRegAddr[0]` 的上限，不随 nCommIndex。
18. **协议层顺带发现**：FMCO 打包在 XY 平台、YXD 顺序分支把 D 写到固定下标 `4 + 1*4`（CommProtocolXYDFast.cpp:37695、37960），多组时会覆盖第 2 组；`ConvertTarImgPosToObjImgPosUsingImageHomographyProject` 中 `!= SepX || != SepXY` 恒真（vsBaseAlignTool.cpp:19486）。
19. **其他小问题**：66848 一条被注释掉函数名后剩下的逗号表达式 `(vnPosIndex, FALSE);` 是空操作；`dInspectSearchTime`（66986）算了不用；FCHC 延时用对象延时参数；`CheckSysParamIsSafe` 只查 0 号通信；`CommunicateGetAlignProcessProductID` 口 0 存 `m_strProductID1`、口 1 存 `m_strProductID`，命名与口号相反；单 ID 解析把补零字节变成"？"；FVAS 中产品数检查与 `CheckProductIsSafe` 重复；FMCO 多目标块内的 `for (int i …)`（67558）遮蔽外层循环变量 i（作用域内无害）。
