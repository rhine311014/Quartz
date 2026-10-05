# process-vsXYDVisionAlign-07 对位主流程（各 PLC 指令执行体）第 7/8 段（行 57309–66823）

> 范围：`VisionASM10/vsXYDVisionAlign.cpp` 第 57309–66823 行，已逐行读完。下文行号**未注明文件的一律指该文件**。
> 本段主体：FAAL 主体（非折弯版 `OnlineAlignExFAAL`）、FXYA（候补模板多次对位）、产品切换/保存/查询（FSPC/FSSV/FGSP）、对位参数读写（FGAL/FALL/FGAC/FALC/FGOF/FOFS/FGPO）、复位/握手/连接状态、标定复制 FCCI、十几个"打包→写寄存器→触发"回报函数、手动选点线程、目标补偿 `AddLastTargetOffsetForAln`、平台坐标查询 FWLD/FWDR、拍照取对象平台坐标 FGOW、ACF 检测 FCHB/FCHC。
> 段首 57309–57421 是 **`OnlineAlignExFAAL_BendAlign`（起点 56271）的尾部**；段尾 66726 起的 `OnSerialCameraACFInspectCandidateExFCHC(vector)` 在 66823 处被截断（该函数止于 67001，后半归下一分片）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcXYDVisionAlign::OnlineAlignExFAAL_BendAlign（**死代码**，仅尾部） | 56271–57421（本段 57309–57421） | 旧折弯对位 FAAL：循环尾记日志、注释掉的"折弯精度判定直接结束"、循环外报成功；调用点 56260 已注释，被 `_BendAlign_Ex` 取代 |
| vcXYDVisionAlign::OnlineAlignExFAAL | 57424–58885 | FAAL 主体：校验→设补偿索引→取目标(本机/远端)→循环[拍对象→(基准居中)→对位计算→判精度→驱动平台]→回报 |
| vcXYDVisionAlign::OnlineAlignExFXYA | 58887–60049 | FXYA：同 FAAL 骨架，但对象用候补模板 FOBC、可每轮重拍目标 FTGC、支持 XYPD 拍照位偏差补偿 |
| vcXYDVisionAlign::OnlineAlignExFAHL（**整段注释，死代码**） | 60051–60787 | 旧"十字中心分层对位" FAHL，固定对位两次，已废弃 |
| vcXYDVisionAlign::ReportSaveQRCodeFQRC | 60790–60836 | 二维码保存结果回报（仅 PLC 寄存器协议有动作） |
| vcXYDVisionAlign::SaveCSVToDisk | 60838–60888 | Win32 CreateFile 追加写 CSV（新建/追加两种打开方式） |
| vcXYDVisionAlign::OnlineSetProductIndex | 60890–61094 | FSPC：切换当前产品（含标定、曝光），内存告警时检查工具加载 |
| vcXYDVisionAlign::OnlineSaveProductIndex | 61096–61212 | FSSV：把指定/当前产品写盘 |
| vcXYDVisionAlign::OnlineGetProductIndex | 61215–61293 | FGSP：回报当前产品号（1 基） |
| vcXYDVisionAlign::OnlineGetAlignPrecisionFGAL | 61296–61369 | FGAL：回报对位精度 X/Y/D |
| vcXYDVisionAlign::OnlineSetAlignPrecisionFALL | 61371–61509 | FALL：用"轴位置寄存器/指令参数"的 XYD 作为新精度（须全 >0） |
| vcXYDVisionAlign::OnlineGetAlignTimeFGAC | 61511–61583 | FGAC：回报最大对位次数 |
| vcXYDVisionAlign::OnlineSetAlignTimeFALC | 61585–61679 | FALC：设置最大对位次数（1~50） |
| vcXYDVisionAlign::OnlineGetAlignOffsetFGOF | 61681–61783 | FGOF：回报第 n 组补偿（-1=基础补偿） |
| vcXYDVisionAlign::OnlineSetAlignOffsetFOFS（旧三参版，**注释**） | 61785–61862 | 废弃 |
| vcXYDVisionAlign::OnlineSetAlignOffsetFOFS | 61864–62075 | FOFS：轴位置 XYD 作为补偿写入第 n 组/基础补偿并存盘 |
| vcXYDVisionAlign::OnlineGetPlatformOffsetFGPO | 62077–62095 | FGPO：回报最近一次产品偏差 `GetAlignProductOffset` |
| vcXYDVisionAlign::SendResetResult | 62097–62120 | 复位：隐藏目标/对象图形并回报复位成功 |
| vcXYDVisionAlign::SendCommResultFCHK | 62122–62151 | 握手 FCHK：回报成功 |
| vcXYDVisionAlign::SendCommConnectStatus | 62154–62187 | 寄存器协议下写"视觉已连接"状态字（联得定制另一打包） |
| vcXYDVisionAlign::OnlineCopyCalibrateInfo | 62191–62251 | FCCI：把位置 src 的标定复制到 dst，下发对位工具并存产品 |
| vcXYDVisionAlign::ReportCopyCalibrateInfoFCCI | 62253–62311 | FCCI 回报 |
| vcXYDVisionAlign::ReportSetPositionVirtualFVPC | 62314–62373 | FVPC（位置虚拟设置）回报 |
| vcXYDVisionAlign::ReportSetProductIndexFSPC | 62375–62430 | FSPC 回报 |
| vcXYDVisionAlign::ReportSaveProductIndexFSSV | 62432–62487 | FSSV 回报 |
| vcXYDVisionAlign::ReportGetProductIndexFGSP | 62489–62544 | FGSP 回报（产品号+辅助号） |
| vcXYDVisionAlign::ReportGetAlignPrecisionFGAL | 62546–62615 | FGAL 回报（先写 XYD 数据寄存器，再写结果） |
| vcXYDVisionAlign::ReportSetAlignPrecisionFALL | 62617–62673 | FALL 回报 |
| vcXYDVisionAlign::ReportGetAlignTimeFGAC | 62675–62730 | FGAC 回报 |
| vcXYDVisionAlign::ReportSetAlignTimeFALC | 62732–62787 | FALC 回报 |
| vcXYDVisionAlign::ReportGetAlignOffsetFGOF | 62789–62857 | FGOF 回报（数据+结果两次写） |
| vcXYDVisionAlign::ReportSetAlignOffsetFOFS | 62859–62914 | FOFS 回报 |
| vcXYDVisionAlign::ReportGetPlatformOffsetFGPO | 62916–62983 | FGPO 回报（数据+结果两次写） |
| vcXYDVisionAlign::ManualSearchThread | 62986–62994 | 手动搜索线程入口（静态，转调成员函数） |
| vcXYDVisionAlign::ManualSearchThreadFunc | 62997–63021 | 每 1000 ms 轮询 `m_nManualSearchMarkMode`，执行手动目标/对象选点 |
| vcXYDVisionAlign::ManualTargetSearchEx | 63025–63438 | 按位置编码解出位置集，对未成功的位置弹手动选点，保存目标结果 |
| vcXYDVisionAlign::ManualObjectSearchEx | 63444–63764 | 同上，对象版 |
| vcXYDVisionAlign::UpdateTargetPosAfterRoate | 63768–63829 | XYPD 平台 D 轴转动后，用对位工具重算的旋转后图像坐标刷新目标 |
| vcXYDVisionAlign::AddLastTargetOffsetForAln | 63831–63875 | 把"对位目标补偿 X/Y"按轴方向符号加到绝对轴位 |
| vcXYDVisionAlign::ReportGetSearchWorldPosFWLD | 63878–63954 | FWLD 回报（写 X/Y 两个寄存器+结果） |
| vcXYDVisionAlign::OnlineGetSearchWorldPosFWLD | 63957–64087 | FWLD：取目标/对象某位置的平台坐标 |
| vcXYDVisionAlign::ReportGetSearchWorldRadiusFWDR | 64090–64179 | FWDR 回报（写 1 个寄存器+结果） |
| vcXYDVisionAlign::OnlineGetSearchWorldRadiusFWDR | 64182–64376 | FWDR：平台坐标到旋转中心的半径 √(x²+y²) |
| vcXYDVisionAlign::ReportGetObjectWorldPosFGOW | 64379–64468 | FGOW 回报（写 X/Y+结果） |
| vcXYDVisionAlign::OnlineAlnSearchExFGOW | 64470–64502 | FGOW 入口：位置合法才转单相机版 |
| vcXYDVisionAlign::OnSingleCameraAlignerSearchExFGOW | 64505–65220 | FGOW：取轴位→延时→拍→候补搜索/重试/手动→算对象平台坐标→可选取反→回报 |
| vcXYDVisionAlign::OnlineACFInspectCandidateExFCHB | 65222–65357 | FCHB 入口：位置编码分派；模板参数 100–130 走"模板位掩码" |
| vcXYDVisionAlign::OnSingleCameraACFInspectCandidateExFCHB | 65360–65586 | 单位置 ACF 检测 |
| vcXYDVisionAlign::OnSerialCameraACFInspectCandidateExFCHB(int,int) | 65589–65858 | 全部位置 ACF 检测（同步/非同步候补） |
| vcXYDVisionAlign::OnSerialCameraACFInspectCandidateExFCHB(int,vector,int) | 65861–66194 | 指定位置集 ACF 检测 |
| vcXYDVisionAlign::OnlineACFInspectCandidateExFCHC | 66196–66243 | FCHC 入口（带起止模板） |
| vcXYDVisionAlign::OnSingleCameraACFInspectCandidateExFCHC | 66246–66446 | 单位置 FCHC |
| vcXYDVisionAlign::OnSerialCameraACFInspectCandidateExFCHC(int,int,int) | 66449–66723 | 全部位置 FCHC |
| vcXYDVisionAlign::OnSerialCameraACFInspectCandidateExFCHC(int,vector,int,int) | 66726–67001（本段至 66823） | 指定位置集 FCHC（本段只到曝光切换） |

本段没有宏 / 全局表 / 结构体定义。引用到的常量：`OBJECTCANDIDATENUM = 5`、`INSPECTCANDIDATENUM = 5`（`CBBInclude/vsAlignToolDef.h:25,30`）；`m_CommObj[2]`（`vsBaseVisionAlign.h:1526`，只有 0/1 两个通信对象）。

## 工作原理

### 1. 公共骨架：检查 → 执行 → 回报

几乎每个指令执行体都按同一顺序做前置检查，任一失败即 `Report<指令>(nCommIndex, FALSE)` + `SetErrCodeProc(提示)` + `ShowErrInfo()` 后返回 FALSE：

1. `CheckSysParamIsSafe()`（平台参数）→ 提示 `IDS_SB_PLATFORM_SET_PARAM_FAILED`
2. `CheckProductIsSafe()`（当前产品）→ `IDS_SB_GET_CUR_PRODUCT_ALIGN_INFO_FAILED`
3. `CheckAllCameraIsGrabing()`（需拍照的指令）→ `IDS_SB_CAMERA_GRAB_FAILED`
4. `CheckObjectSearchToolValid()` / `CheckInspectSearchToolValid()`（对象/检测工具）

（实现在 71283–71422，属其它分片。）

**回报函数统一模板**（如 62375–62430）：
- 若 `m_CommObj[nCommIndex].m_XYDCommProtocol.IsPlcProtocolType()`（寄存器直读写协议）：
  1. 带数据的指令（FGAL/FGOF/FGPO/FWLD/FWDR/FGOW）**先写数据寄存器**（`PackRePlc…AxisPos` / `…Radius`）→ `CommunicateSendWriteRegStr`；
  2. 再写结果寄存器 `PackRePlc<指令>(strSend, bResult)` → `CommunicateSendWriteRegStr`；
  3. `SetVisionPlatformTrigger(nCommIndex)` 置"视觉指令触发"位（FCHB/FCHC/FAAL 在 `m_bReadWriteAxisPosWithCmd` 时**不**置触发，见 43817、44353、45590）；
  4. 生成翻译串 `PackRe<指令>` → `PackSendTranslateInfo` 仅供界面显示。
- 否则（字符串协议）：`PackRe<指令>(strInfo, …)` → `SendCommInfo` 发一帧。
- 末尾 `SaveUseTimeStatic(1,"回复指令耗时: %.3fms")`。
- 写失败直接 `return FALSE`，上层多数不再处理。只有 FCCI/FVPC 回报会设 `eCommProRegPackWriteErr / eCommPackSendDataErr / eCommSendDataErr`（62271、62298、62305、62333…）。

数据寄存器的格式（以 `CommProtocolXYDFast.cpp` 为例）：FWLD 写 `RREG_PLATFORM_MOVE_POS_X` 起 2 个寄存器（X、Y，按 `m_nCommXUnitExp / m_nCommYUnitExp` 整数化），D **不写**（CommProtocolXYDFast.cpp:14387–14410）；FWDR 只写 1 个寄存器（X 位置存半径，CommProtocolXYDFast.cpp:34943–34970）；FGOW 写 X、Y 2 个（CommProtocolXYDFast.cpp:35315–35340）。

### 2. FAAL 主体 `OnlineAlignExFAAL`（57424–58885）

入口：分派器 `eCmdAutoAlignFAAL`（3306 起）置 `m_bAutoAlign=TRUE`、`m_bCmdParamAxisPosEanble=FALSE`，解析：`nOffsetIndex=P1-1`；`nP2-1` 在多目标模式下给 `m_nMutiTargetCurIndex` 否则给 `nBenchOffsetIndex`；`nP3-1` 在多标定扩展（PLC 协议还要 `m_bAlignExProduct`）下给 `nExProductIndex` 否则给 `nTarFixOffsetIndex`；带轴位置（`m_bReadWriteAxisPosWithCmd` 或字符串协议 PType≥4）时 `m_bCmdParamAxisPosEanble=TRUE`。再经 `OnlineAlignExFAAL_Base`（56214）判断：产品 `BendInfo.m_bBendAlignInspect` 为真走 `OnlineAlignExFAAL_BendAlign_Ex`（vsXYDVisionAlign_Ex.cpp:2375），否则走本函数（56261–56265）。指令结束后分派器复位 `m_bCmdParamAxisPosEanble=FALSE`、`m_bAutoAlign=FALSE`（3431–3432）。

**步骤**：
1. 状态栏清空；`m_pAlignerTool==NULL` → 记 `eAlignToolIsNull`，**不回报 PLC** 直接返回（57443–57457）。
2. `SetAlignExProductIndex(nExProductIndex)`；`SetObjectInfoToAlignTool_MultiEx()`、`SetTargetInfoToAlignTool_MultiEx()`（vsBaseVisionAlign.cpp:38101/38209）把该扩展产品缓存的目标/对象图像坐标和轴位灌进对位工具（57466–57468）。
3. **目标/对象搜索成功标志重算**（57539–57617）：若对位工具"位置虚拟"总开关 + 对象虚拟开关都开，只检查拍照位子集：对象模式 0→{0,1}、1→{2,3}、2→{0,2}、3→{1,3}；目标模式 0→{4,5}、1→{6,7}、2→{4,6}、3→{5,7}（位置号 0 基）。否则检查全部位置 `IsAllMarkImagePosOK()`。
4. **多目标**（`m_bEnableMutiTarget`）：以 `m_vbMutiTargetMarkOK[m_nMutiTargetCurIndex]` 覆盖目标成功标志；成功则用该槽的图像坐标 `m_vMutiTargetMarkImagePos[k]` 与轴位 `m_vpMutiTargetPlatformAxisPos[k][i]` 覆盖目标缓存并刷新显示（57619–57634）。
5. 四项前置检查（57685–57723）。
6. 在临界区 `m_csAlignerOffset` 内把 `nOffsetIndex / nBenchOffsetIndex / nTarFixOffsetIndex` 同时写入"产品数据"和"对位工具参数"两份（57793–57805）。
7. **目标来源**（`optionInfo.m_nTarInfoCommModeInDiffPC`，57815–57949）：
   - `==2`：目标在另一台 PC，经 PLC 交换**目标图像坐标+轴位**：`CommuciateGetTargetImagePos` 得 (位置号, 图像坐标, 轴位) 列表；位置号必须在 `[PosNum/2, PosNum)`，否则记 `eGetTargetMarkPlatformPosIndexErr` 返回（**此处没回报 FAAL**，57842–57857）；逐个 `SetTargetPlatformPos / SetTempTargetPlatformAxisPos / m_mpTargetMarkImagePos.SetMarkImagePos(pos,TRUE,img)`，最后 `SetTargetMarkSearchResults`。`SetIsReadTargetPlatformPos(FALSE)`。
   - `==1`：经 PLC 交换**目标平台坐标+轴位**：`CommuciateGetTargetPlatformPos`；先把对位工具当前目标平台坐标的 `m_vbOK` 全置 TRUE，再逐个写入，`m_pAlignerTool->SetTargetMarkPlatformPos(...)`；`SetIsReadTargetPlatformPos(TRUE)`。越界时会回报 FAAL FALSE。
   - 其它（本机）：要求 `m_bTargetMarkSearchSucceed`（之前 FTGT/FTGC 成功），否则 FAAL FALSE + `eTargetSearchErr`。
8. `nMaxAlignTime = m_nAlignerMaxTime`；循环 `i = 0 … nMaxAlignTime`（共 nMax+1 轮，57975）：
   - `m_nAlignTime = i+1`（供拍照函数判断"是否首轮"）。
   - **拍对象**：
     - 目标对象分离（`m_bTargetObjectCamSeparate`）：`SetDefaultObjectSearchMarkPos(TRUE)`；位置集 = 对象虚拟模式子集（同第 3 步；非法模式值直接 `return FALSE` 不回报）；若虚拟总开关开但对象虚拟关 → `{PosNum/2 … PosNum-1}`（见缺陷）；总开关关 → `{0 … PosNum/2-1}`。
     - 非分离：全部位置 `{0 … PosNum-1}`。
     - 调 `OnSerialCameraAlignerObjectSearchExFOBJ(vnPosIndex, nCommIndex)`（20240）；失败 → FAAL FALSE，提示"对位失败"。
   - **基准居中**（`m_bEnableAlignBenchCenter` 且 i==0，58160–58208）：`SetDefaultCrossBenchTargetSearchMarkPos(TRUE)` 生成图像十字中心虚拟目标，目标换成 `m_vpCrossBenchPlatformAxisPos / m_mpCrossBenchMarkImagePos`，`SetInnerAlignBench(TRUE)` 后 `ExecuteAlign(i)`；成功取 `cpBenchOffset = GetAlignPlatformOffset()`、`benchPlatformXYDAxisPos = *GetAlignPlatformMovementResults()`；之后恢复内部基准=FALSE 与实时目标。失败 → FAAL FALSE。
   - **对位计算** `ExecuteAlign(i)`（vsBaseVisionAlign.cpp:38580）；失败 → FAAL FALSE，`ShowAlignErrInfo()`。
   - **一次对位模式**（`m_bAlignOneTime`，58242–58434）：
     - `cp = GetAlignPlatformOffset()`（平台应移动量），启用目标补偿时 `cp.X += AlnTargetOffsetX, cp.Y += AlnTargetOffsetY`；`cpProduct` 同理加补偿，写进 `m_apAlignerProcesInfo`（nTimes=i+1、dTime、dX/Y/DMove、dX/Y/DOffset）刷新界面。
     - `IsAxisMoveOverRun(cp)` → 超限则 FAAL FALSE + `IDS_PLATFORM_MOVE_OVERFLOW`（并在 vsBaseVisionAlign.cpp:52180 记 `ePlatformMoveOverFlow`）。
     - `p = GetAlignPlatformMovementResults()`（绝对轴位，返回成员副本 `m_AlignPlatformMovementAxisPos` 的指针，vsBaseVisionAlign.cpp:39386）；"启用目标补偿且**不**发给 PLC"时先 `AddLastTargetOffsetForAln(p)` 把补偿叠进运动量。
     - `CommuciateDrivePlatformAxisMove(nCommIndex, p)`（39959：写目标绝对轴位+移动指令+触发，等 PLC 到位）；失败 → FAAL FALSE。
     - 更新 `m_CurPlatformAxisPos`（见 §4）；写日志；"启用补偿且发给 PLC"时先 `AddLastTargetOffsetForAln(p)` 再 `ReportAlignResultFAAL(nComm, TRUE, m_bEnableAlignBenchCenter, cpBenchOffset, &bench, p)`（p 作为"目标补偿后绝对位"写入备用轴位寄存器）；否则 `ReportAlignResultFAAL(nComm, TRUE, m_bEnableAlignBenchCenter, cpBenchOffset, &bench)`。返回 TRUE。**一次对位不判精度**。
   - **多次对位判定**：`if (i != 0 && IsAlignFinished(i+1))`（58437）——首轮(i=0)无论偏差多小都会先移动一次。
     - `IsAlignFinished(n)`（vsAlignTool10/vsBaseAlignTool.cpp:26442）：XYD 平台用**产品偏差** `m_ProductOffset`，条件 |X|≤精度X 且 |Y|≤精度Y 且 |D|≤精度D；`n ≤ 最大次数` 时满足即"完成且成功"，不满足"未完成"；`n > 最大次数` 时一律"完成"，成功与否看是否满足。XYPD/XY/X/Y 平台只比**平台偏差**的 X、Y。
     - 完成时：`nTimes = i`（= 已移动次数）；XYPD 平台产品偏差改用 `GetAlignProductOffsetXYPD()`。
     - 成功且"启用补偿、不发 PLC"：`cp = 平台偏差 + 补偿` 做超限检查，`p = GetAlignPlatformMovementResults()`（残差修正后的绝对位）+ `AddLastTargetOffsetForAln` → **再驱动一次**（残差+目标补偿），更新当前位。
     - `m_bStatusBar = IsAlignSucceed()`；成功：若"补偿发 PLC"→ 超限检查后 `p` 加补偿，`ReportAlignResultFAAL(TRUE, FALSE, cpBenchOffset, &bench, p)`；否则 `ReportAlignResultFAAL(TRUE, FALSE, …)`。注意此处 `bAlignBench` 传 FALSE（一次对位模式传选项值）。
     - 失败（次数用尽）：`ReportAlignResultFAAL(FALSE)` + `eMulAlignNumOver` + "对位失败"。
     - 写"最终对位精度/总次数总时间"日志，返回 `m_bStatusBar`。
   - **未完成**（58656–58879）：记录过程信息；`IsAxisMoveOverRun(cp)`（不含补偿）；`p = GetAlignPlatformMovementResults()`；驱动平台；更新当前位；状态 "第 n 次对位成功"+耗时；日志。进入下一轮。
9. 循环自然结束 → `ReportAlignResultFAAL(TRUE, FALSE, …)` 返回 TRUE（58883）。正常情况下不可达（最后一轮 i=nMax 时 `IsAlignFinished(nMax+1)` 必为"完成"），唯一可达情形是 `nMax==0`：只拍一次、移动一次、不判精度就报成功。

`ReportAlignResultFAAL`（45590，他段）在 PLC 协议下：若选项 `m_bEnableAlignBenchCenter` 为真，**无论 bAlignBench 参数**都先写基准轴位寄存器；若成功且"补偿发 PLC"写备用轴位 `PackPlcWriteDrivePlatformMoveToAbsPosBackup`；再写结果；非 `m_bReadWriteAxisPosWithCmd` 时置触发。

**耗时打点**：`远程获取目标位置耗时`、`执行居中对位[i]耗时`、`执行对位[i]耗时`（`SaveUseTimeStatic(1,…)`）。
**数据记录**（`m_DataRecord` 开关，写 `m_strAlignProcessData`）：`m_bAlignerPrecision` 记每轮偏差/最终精度，`m_bAlignerTime` 记每轮时间（总、对象搜索、计算），`m_bAlignerSearchPltfmInfo` 记执行后平台位。

#### 折弯旧版尾部（57309–57421，死代码）
与上面"未完成分支"相同的日志三件套；57353–57413 是已注释的"`BendInfo.m_nPrecisionJudgeMode==1` 且折弯检测 OK 时直接回报结束"（20250925 wm）；循环外报成功。

### 3. FXYA `OnlineAlignExFXYA`（58887–60049）

分派器 3739：`m_bAutoAlign=TRUE`；`nOffsetIndex=P1-1`、`nStartPatIndex=P2-1`；nP3/nP4 解析出的 `nBenchOffsetIndex / nTarFixOffsetIndex` **不传入**本函数（3902 只传 offset、startPat、exProduct）。

与 FAAL 的差异：
- 无 `m_pAlignerTool` 判空；`SetAlignExProductIndex` 调了两次（58901–58902）。
- 补偿索引只设 `nOffsetIndex`；没有远端目标模式，一律要求 `m_bTargetMarkSearchSucceed`。
- **每轮可重拍目标**：分离相机且 `m_bTargetAngleMulAlignerXYPD` 时，`SetDefaultTargetSearchMarkPos(TRUE)` 后对 `{PosNum/2 … PosNum-1}` 调 `OnSerialCameraAlignerTargetSearchCandidateExFTGC(vn, nStartPatIndex, nCommIndex)`（16275）。
- **对象用候补**：分离 → `{0…PosNum/2-1}`，否则全部，调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(nCommIndex, vn, nStartPatIndex)`（21729）。
- **XYPD 拍照位偏差补偿**（`m_bObjMulSearchPosXYPD`）：XYPD 平台、i==0、自动对位时 `m_pAlignerTool->CalculateTempPlatformPos()` 求"对象拍照位与标定位的轴位偏差"并记日志"轴位置偏差补偿量"；此后 `cp += GetCalculateTempPlatformPos()`（XY），运动量用 `GetAlignPlatformMovementResults(TRUE)`（带偏差）。
- 精度判定 `IsAlignFinished(i+1, bAngleMulAligner)`，`bAngleMulAligner = m_bTargetAngleMulAlignerXYPD`：XYPD 平台检查**平台偏差 X、Y、D** 三项（vsBaseAlignTool.cpp:26444–26486）。
- 目标补偿**总是**叠加进运动量（没有"发给 PLC"选项）。一次对位：`cp = 平台偏差 + 补偿 (+ 偏差补偿)`，超限检查后 `p = 结果(TRUE 或 默认)`，补偿开则 `AddLastTargetOffsetForAln(p)`，驱动，回报 `ReportAlignResultFXYA(TRUE, m_bEnableAlignBenchCenter, cpBenchOffset, &bench)`。
- 完成时：`cpProduct` 在 XYPD 且非角度多次时取 `GetAlignProductOffsetXYPD()`；若（补偿开 或 偏差补偿开）且成功：`cp` 加补偿/偏差 → 超限 → `p = GetAlignPlatformMovementResults(IsAlignSucceed())`（偏差补偿开时）或默认 → 加补偿 → **再驱动一次**；`nTimes=i`，dXMove 等记录的是**含补偿**的 cp（FAAL 记录不含）；成功 `ReportAlignResultFXYA(TRUE, m_bEnableAlignBenchCenter, …)`，失败 `ReportAlignResultFXYA(FALSE)`（**不设** `eMulAlignNumOver`）；日志末记 `m_CurPlatformAxisPos`。
- 未完成：`p = GetAlignPlatformMovementResults(FALSE)` 驱动。
- XYPD 当前位角度：分离且角度多次对位时取运动结果的 D，否则取对象拍照位的 D。

### 4. 跨轮/跨指令状态（本段读写的成员）

| 成员 | 含义 / 本段用法 |
|---|---|
| `m_mpTargetMarkImagePos`, `m_vpTargetPlatformAxisPos` | 目标图像坐标/拍照轴位缓存（来自 FTGT/FTGC 或远端交换），FAAL/FXYA 要求其全部 OK |
| `m_mpObjectMarkImagePos`, `m_vpObjectPlatformAxisPos` | 对象缓存；XYPD 当前角取 `m_vpObjectPlatformAxisPos[size/2-1]`（分离）或 `[size-1]` 的 D |
| `m_vbMutiTargetMarkOK / m_vMutiTargetMarkImagePos / m_vpMutiTargetPlatformAxisPos`, `m_nMutiTargetCurIndex` | 多目标槽位，FAAL/FXYA nP2/nP3-1 选槽（越界在分派器归 0） |
| `m_vpCrossBenchPlatformAxisPos / m_mpCrossBenchMarkImagePos` | 图像十字中心基准目标（居中对位） |
| `m_CurPlatformAxisPos` | 视觉"认为"的当前平台绝对位：每次驱动成功后更新。XYPD 平台只更新 X/Y，D 用对象拍照时的 D（"D 角度不累加"）；非 XYPD 整体赋值。下一轮拍对象时若 `!m_bAskStagePosEachMove && m_bAutoAlign && m_nAlignTime>1`，直接用它而不读 PLC（64569–64573） |
| `m_nAlignTime` | 当前对位轮次（1 基），决定延时 1/2、轴位来源 |
| `m_bAutoAlign`, `m_bCmdParamAxisPosEanble`, `m_bObjectSearchTest` | 分派器在指令前后设置/复位。`m_bObjectSearchTest=TRUE` 只出现在 FOBJ/FOBC/FGAP/FCNT/FTOC/FCHC/FGOW 期间 |
| `m_vnObjectSearchStart/EndPatIndex`, `m_vnInspectSearchStart/EndPatIndex` | 本次搜索的模板范围，交给 `SearchMark` |
| `m_vnObjectSearchSuccessPatIndex`, `m_vnInspectSearchSuccessPatIndex` | 上次成功的候补号；模板参数 = 9 时从它开始 |
| `m_AlignPlatformMovementAxisPos` | `GetAlignPlatformMovementResults` 的返回副本；`AddLastTargetOffsetForAln` 改的就是它 |
| `m_apAlignerProcesInfo` | 主界面"次数/时间/移动量/产品偏差" |
| 产品 `m_pAlignerParam` 的 CurAlignerOffsetIndex/BenchOffsetIndex/TarFixOffsetIndex | 本次对位用的补偿组号，受 `m_csAlignerOffset` 保护 |

### 5. 目标补偿 `AddLastTargetOffsetForAln`（63831–63875）

若产品 `GetEnableAlnTargetOffset()`：
- dx = `GetAlnTargetOffsetX()`，dy = `GetAlnTargetOffsetY()`（平台坐标单位 mm）；
- 平台 X 坐标方向 `m_nPlatformXCoordType == eDirectNegative` → dx = −dx；Y 同理；
- 中间平台类型为 `ePlatformXDPY` 或 `ePlatformXDPY1` → dy 再取反；
- `pos.X += dx; pos.Y += dy`，**角度不动**；返回 TRUE。未启用返回 FALSE。
- 注意函数内 `pAlignerParam` 判空在使用 `GetProductAlignerParam` 之后、但未对 `platformAxisPos` 判空。

### 6. 产品与对位参数指令

| 指令 | PLC 参数 → 内部 | 行为 | 失败分支 |
|---|---|---|---|
| FSPC | P1-1（大小品种模式：`GetProductIndex(P1-1,P2-1)`） | 多工位一键 `m_bEnableMulitWS` → 拒绝 `eVSPCMulPlatNoSupport`；内存告警 `IsSysMemoryUsedRateWarning()` 记 `eSysMemoryUsedRateWarning`，若不是"单产品加载工具"模式则需 `ProductSearchToolLoadState(idx)`；**仅当标定号≠idx 且 产品号≠idx** 时 `SetCurCalibDataAndProductIndex(idx)` + `SetProductCameraShutter(idx)` + 刷新界面；回报成功、`eOK` | 均回报 FALSE |
| FSSV | P1-1（同上） | idx ∈ [-1, count)，-1=当前产品；`SaveProductDataInfo(idx)` 写盘 | 产品空 `eProductDataIsNull`；越界 `eCmdParamIsError`；写盘失败 `eSaveProductDataFail` |
| FGSP | 无 | 回报 `cur+1`（1 基）；大小品种模式见缺陷 | 产品空 |
| FGAL | P1 精度类型（**未使用**） | 回报 `GetAlignerPrecision()` 的 X/Y/D | 产品指针空 |
| FALL | P1 类型（未用）；PType=4 时 P2..P4 为 XYD | 取 XYD：`m_bCmdParamAxisPosEanble` ? `CommParamGetPlatformAxisAbsPosBackup`（指令参数）: `CommuciateGetPlatformAxisAbsPosBackup`（读 PLC 备用轴位寄存器）；要求 X>0、Y>0、D>0；写入产品+对位工具两份，**不存盘** | 读轴位失败只在 `m_bObjectSearchTest` 时回报（FALL 期间恒 FALSE → **不回报**），错误码 `eSetAlignOffSetFail`（文案借用"设置补偿失败"）；有非正值 `eAlignPrecisionIsNegative` |
| FGAC | 无 | 回报 `GetAlignerMaxTime()` | 产品空时**不回报** |
| FALC | P1 次数 | 1 ≤ n ≤ 50 才写入产品+工具，**不存盘** | 产品空 / 越界均**不回报**（`eSetAlignerMaxTimeFail`） |
| FGOF | P1-1 | idx ∈ [-1, num)；-1（P1=0）回报基础补偿，否则第 idx 组 | 越界 `eAlignOffsetIndexIsErr` |
| FOFS | P1-1；PType=4 带 XYD | 取 XYD（同 FALL）；`|X|>m_dOffsetMaxX` 或 Y/D 超限 → `eBeyondAlignOffSetRange`；-1 写基础补偿，否则 `SetAlignerOffset(idx)`（两份）；`SaveProductDataInfo` 存盘 | 回报 FALSE |
| FGPO | 无 | 无检查，回报 `GetAlignProductOffset()`（最近一次对位产品偏差），恒成功 | — |
| FCCI | P1-1 源、P2-1 目的 | `SetSameCalibrateInfo(src,{dst})`；成功后 `GetAllCalibratedInfo` → `SetCurCalibratedInfo` + `SaveCalibratedInfoToCurProduct` | 复制失败 `eCmdParamIsError` |

单位：精度、补偿均为平台坐标（mm / 度），经寄存器时按协议单位指数整数化（他段）。

### 7. 手动选点（62986–63764）

- 线程 `ManualSearchThreadFunc`：`while(!m_bExitManualSearchThread)`，模式 `eTargetSearch`→`ManualTargetSearchEx(m_nManualTargetSearchIndex)`，`eObjectSearch`→`ManualObjectSearchEx(m_nManualObjectSearchIndex)`，执行后置 `eNoSearch`；每轮 `Sleep(1000)`（最大 1 s 响应延迟）。模式由 `ExecuteManualSearchMark`（vsBaseVisionAlign.cpp:49306）设置；线程在 30883 由 `AfxBeginThread` 创建。
- **位置编码**（与 FTGC/FOBC 位置参数同一套，错误时 `SetErrCodeCmd(eCmdTargetSearchFTGC / eCmdObjectSearchFOBC)`）：

| 编码 | 目标（ManualTargetSearchEx） | 对象（ManualObjectSearchEx） |
|---|---|---|
| 0–3 | 单个位置 n | 单个位置 n |
| 4 | 全部位置 | 全部位置 |
| 9–10 | 位置 n−7（2、3） | —（报参数错） |
| 11 | 后半（虚拟模式按目标模式 {4,5}/{6,7}/{4,6}/{5,7}；虚拟关→后半；点胶平台 `m_bPlatformGlue`→**前半**） | 前半（虚拟模式按对象模式子集） |
| 14–17 | 位置 n−10（4–7） | — |
| 19 | {PosNum/2 … PosNum/2+PosNum/4-1}（目标 5+6） | {0 … PosNum/4-1}（对象 1+2） |
| 20 | 目标 7+8 | 对象 3+4 |
| 21 / 22 | {4,6} / {5,7} | {0,2} / {1,3} |
| ≥256 | 掩码 m = n−255，第 i 位为 1 → 位置 i | 同 |

- 对每个位置（循环条件 `pos < PosNum`，遇到越界位置**整体停止**而非跳过）：已 OK 则提示"无需手动"跳过；否则 `SendMessage(主窗, WM_OBJ_TAR_MANUAL_SELECT_MARK, 0/1, pos)` 同步弹选点框。目标成功后，若分离相机且 `m_bShowSepTargetPos`，用 `ConvertTarImgPosToObjImgPosUsingImageHomographyProject` 把目标图像坐标经单应映射到对象相机图像，存到 `pos-PosNum/2`；然后 `SetTargetMarkSearchResults`、`SetTempTargetMarkSearchResults_MultiEx`、`SaveTargetPosInfo(当前产品)`。对象版对应 `SetObjectMarkSearchResults`、`SetTempObjectMarkSearchResults_MultiEx`、`SaveObjectPosInfo`。选点取消即返回 FALSE。

### 8. `UpdateTargetPosAfterRoate`（63768–63829）

对每个位置 i 取 `m_pAlignerTool->GetImageCoordPosAfterRotate(i)`（平台 D 转动后目标在图像中的新坐标）：分离相机时 i<PosNum/2 写入 `m_mpTargetMarkImagePos[i]`（OK）与 `m_mpTargetRotatedMarkImagePos[i]`（OK），i≥PosNum/2 只写旋转图（not OK）；非分离只写旋转图（OK）。随后隐藏全部目标图形。调用条件：XYPD 平台驱动成功后且 `m_bShowSepTargetPos`。

### 9. FWLD / FWDR（63878–64376）

- 分派器：`nMarkType = P1`（**不减 1**，0=目标、1=对象），`nPosIndex = P2-1`。
- FWLD：位置须 ∈ [0, PosNum)、类型 ∈ {0,1}；目标取 `m_pAlignerTool->GetTargetMarkPlatformPos().m_vPos[pos]`，对象取 `GetObjectMarkPlatformPos()`；**不检查该位置 OK 标志**；状态栏显示 X/Y/D。
- FWDR：同样取平台坐标，r = √(x²+y²)（平台坐标原点即旋转中心）；pos==4 时对全部位置的 X、Y、D 求均值再算 r。但前面已有 `pos >= PosNum` 拒绝，所以 pos==4 只有 PosNum>4（8 位置）时可达，此时与"位置 5"冲突。
- 两者的成功回报调用都**漏传 nCommIndex**（见缺陷），实际线上行为与意图不同。

### 10. FGOW：拍照取对象平台坐标（64470–65220）

分派器 4787：`m_bObjectSearchTest=TRUE`，`nPosIndex=P1-1`，`nPatIndex=P2-1`，PType=5 时 P3..P5 为轴位并置 `m_bCmdParamAxisPosEanble=TRUE`。
1. 入口只接受 `0 ≤ pos ≤ PosNum-1`，否则静默 FALSE（无回报）。
2. 四项检查（失败仅在 `m_bObjectSearchTest` 时回报）。
3. **取轴位**（64569–64616）：
   - `!m_bAskStagePosEachMove && m_bAutoAlign && m_nAlignTime>1` → 用 `m_CurPlatformAxisPos`；
   - 否则若 `m_bObjectPosSame`：每移动询问且自动且非首轮 → `CommuciateGetPlatformAxisAbsPos` 读 PLC；否则用缓存 `m_vpObjectPlatformAxisPos[pos]`（空则失败）；
   - 否则：`m_bCmdParamAxisPosEanble` 时，自动非首轮读 PLC，否则 `CommParamGetPlatformAxisAbsPos` 用指令参数；不带参数一律读 PLC。
   - XYPD 且自动非首轮：D 强制取对象缓存位的 D。
4. `SetObjectPlatformPos(p,pos)`；首轮自动或手动时 `SetTempObjectPlatformAxisPos`；对象多 Mark 模式且 pos==0 时把同一轴位也给 pos 1。
5. 延时：自动对位且启用延时 2 → 首轮 `ObjectSearchDelayTime`、其后 `ObjectSearchDelayTime2`；否则一律延时 1（ms，`Sleep`）。
6. `SnapSearchImage({pos})`；模板范围：产品"对象候补"关 → 只允许 nPatIndex==0（start=end=0），否则 `eCmdParamIsError`；候补开 → start = nPatIndex∈[0,5) ? nPatIndex : (nPatIndex==9 ? 上次成功号 : 0)，end = 4；`SearchMark`。
7. 失败重试：`m_bSearchTimes` 时最多 `m_nSearchTimes` 次（启用延时 2 时每次先 Sleep 延时 2，重新取图+搜索）。
8. 仍失败且 `m_bManualAfObjSearchFail`：可选 `SetPlcManualSearch(TRUE/FALSE)` 通知 PLC 弹/关手动框（需 `m_bSetVisionManualSearchToPLC`），`ExcuteManualSearch(1,{pos})`。
9. `m_bSaveVDBFile` → `PostMessageSaveVDBFile`。
10. 成功后**把除 pos 外所有位置的 OK 置 true**（65074–65080，凑齐才能算平台坐标），`SetObjectMarkSearchResults`；`m_bSaveAlignPos`（首轮自动或手动）时 `SaveObjectPosInfo`。
11. `mp = m_pAlignerTool->GetObjectMarkPlatformPos()`，若 pos OK：(X,Y,D) 按产品 `m_bAlignOffsetReverseX/Y/D` 逐项取反后回报；否则 `eGetIsMarkPlatformPosError`。

### 11. FCHB / FCHC：ACF（检测）搜索（65222–66823）

分派器：FCHB `pos=P1-1, pat=P2-1`（**FCHB 不置** `m_bObjectSearchTest`）；FCHC `pos=P1-1, start=P2-1, end=P3-1`，置 `m_bObjectSearchTest=TRUE`。

- **FCHB 入口**：
  - `100 ≤ pat ≤ 130`（P2=101..131）：位置 0–3 单个 / 4 全部 / 11 前半 / 12 后半；模板掩码 m = pat−99 ∈ 1..31，第 i 位（i=0..4）为 1 → 第 i 个模板（0=标准，1..4=候补）参与，转 `OnSerialCameraACFInspectCandidateExFCHB(nComm, vnPos, vnPatMask)`（216，他段）。
  - 其它：0–3 → 单相机；4 → 全部；11 → 前半；12 → 后半；其它编码只记 `eCmdParamIsError` **不回报**。
- **单相机 FCHB**：检查（注意查的是对象工具 `CheckObjectSearchToolValid`）；`m_bEnableSearchShutter` 时 `CameraExposureSetting({pos},{eInspectSearchCameraExposure}, pat)` 切检测曝光（失败只提示）；`Sleep(ObjectSearchDelayTime)`；取图；检测候补关 → start=end=pat；开 → start 同 §10 规则，**end = INSPECTCANDIDATENUM(=5)**；`SearchMark`；可选 `ExeSaveVDBFile`；成功 `ReportACFInspectResultFCHB(nComm, TRUE, -1)`（模板号写 −1+1 = 0）。
- **多相机 FCHB**（全部 / 指定集）：检测候补开时分两种：
  - 同步（`GetInspectCandidateSyncEnable`）：j 从 start 到 4 逐个模板，j>0 且 `GetAlnInspectSearchCandidatePatEnable(j)` 为假则跳过，所有位置同用模板 j，`SearchMark` 成功即停；start=9 时取 `m_vnInspectSearchSuccessPatIndex[第一个位置]`；
  - 非同步：每个位置各自 [start, 4] 一次 `SearchMark`。
  - 成功回报 `(nComm, TRUE, -1)`；失败 `(nComm, FALSE)`。
- **FCHC**：入口只接受 0–3、4、11，其它编码**静默 FALSE 无回报**。不看"检测候补"开关：`start ≥ end` → 只用 start；否则同步模式 j ∈ [start', end] 逐个（**不检查**候补使能），非同步每位置 [start', end]。失败提示 `IDS_SB_DISTANCE_INSPECT_FAIL`。多相机版曝光切换只作用于最后一个位置（见缺陷）。成功回报见缺陷（单相机漏 nCommIndex；多相机仅 `m_bObjectSearchTest` 时且漏 nCommIndex）。

### 12. 其它

- `ReportSaveQRCodeFQRC`：仅寄存器协议 `PackRePlcReadQRCode` → 写 → 触发；字符串协议什么也不发但返回 TRUE。
- `SaveCSVToDisk`：bCreateNew → `CREATE_ALWAYS + FILE_FLAG_WRITE_THROUGH`；否则 `OPEN_ALWAYS + FILE_ATTRIBUTE_NORMAL`；`SetFilePointer(FILE_END)` 后写 `GetLength()` 字节（MBCS 工程，按本地代码页 GBK 落盘）；写失败 `eWriteCSVFileError`；共享模式 0（独占）。
- `SendCommConnectStatus`：仅寄存器协议；`m_bEnableCommCustomization`（联得）用 `PackPlcWriteSetVisionStatus_LianDe`，否则 `PackPlcWriteSetVisionStatus(eVsConneted)`；`CommunicateSendWriteRegStr(…, TRUE)`；**不置触发**。调用于 1227/1238（连接建立）。
- `SendResetResult`：隐藏全部目标/对象图形 → `ReportResetResult(nComm, TRUE)`（44704）。`SendCommResultFCHK` → `ReportCommResultFCHK(nComm, TRUE)`（44761）。

## 接口与调用关系

**被调用（本段 → 外部）**：
- 对位工具 / 基类：`ExecuteAlign`（vsBaseVisionAlign.cpp:38580）、`IsAlignFinished/IsAlignSucceed`（39364 → vsAlignTool10/vsBaseAlignTool.cpp:26442/26575）、`GetAlignPlatformMovementResults`（39386）、`GetAlignProductOffsetXYPD`（39435）、`IsAxisMoveOverRun`（52180）、`SetObjectInfoToAlignTool_MultiEx/SetTargetInfoToAlignTool_MultiEx`（38101/38209）、`SearchMark`（39719）、`SnapSearchImage`（35918）、`CameraExposureSetting`（40151）、`SetCurCalibDataAndProductIndex`（40559）、`ProductSearchToolLoadState`（42541）、`SaveProductDataInfo`（25561）、`SetSameCalibrateInfo`（37820）、`ExcuteManualSearch`（49243）；`m_pAlignerTool->CalculateTempPlatformPos / GetImageCoordPosAfterRotate / GetTarget(Object)MarkPlatformPos / ConvertTarImgPosToObjImgPosUsingImageHomographyProject`。
- 本文件他段：`OnSerialCameraAlignerObjectSearchExFOBJ`（20240）、`…ObjectSearchCandidateExFOBC`（21729）、`…TargetSearchCandidateExFTGC`（16275）、`OnSerialCameraACFInspectCandidateExFCHB(vector,vector)`（216）、`SetProductCameraShutter`（30250）、`SetDefaultCrossBenchTargetSearchMarkPos`（31437）、`CommParamGetPlatformAxisAbsPos(Backup)`（38886/39399）、`CommuciateGetPlatformAxisAbsPos(Backup)`（39130/39715）、`CommuciateDrivePlatformAxisMove`（39959）、`CommuciateGetTargetImagePos/PlatformPos`（41340/41548）、`SetVisionPlatformTrigger`（42173）、`SetPlcManualSearch`（42199）、`ReportACFInspectResultFCHB/FCHC`（43817/44353）、`ReportResetResult`（44704）、`ReportCommResultFCHK`（44761）、`ReportAlignResultFAAL/FXYA`（45590/45709）、`Check*`（71283–71422）。
- 协议打包：`CXYDCommProtocol::PackRePlc*/PackRe*`（如 CommProtocolXYDFast.cpp:14387、34943、35315）。

**调用者（外部 → 本段）**：命令分派线程 `vsXYDVisionAlign.cpp`：FAAL 经 `OnlineAlignExFAAL_Base`（3429→56265）、FXYA 3902、FCHB 4612、FCHC 4637、FWLD 4763、FWDR 4781、FGOW 4816、FSPC 5251、FGSP 5263、FSSV 5289、FGAL 5305、FALL 5332、FGAC 5346、FALC 5361、FGOF 5376、FOFS 5403、FGPO 5417、FCCI 5513、复位 4570、FCHK 1374/4589、连接状态 1227/1238；`AddLastTargetOffsetForAln` 还被 6315/6412/6473/6547/34002/34076/34767/34816/55631/56859 使用；`UpdateTargetPosAfterRoate` 被 6351/6507/6710；`SaveCSVToDisk` 被 vsBaseOnlineOffset.cpp:1015/1055 与本文件 34676/35026/35126/46500/46517/47461–47494；`ReportSaveQRCodeFQRC` 被 46425–46537；`ReportSetPositionVirtualFVPC` 被 30049–30217。

## 复刻要点

1. **FAAL 时序**：每轮"拍对象 → 计算 → (i≥1 才判精度) → 未完成则驱动平台并等到位"。首轮必移动；完成判定用第 i+1 次；次数用尽报失败（`eMulAlignNumOver`）；报告的"对位次数" = i（已移动次数）。`nMax==0` 时只移动一次就报成功。
2. **精度判定**：XYD 平台比较产品偏差 |ΔX|、|ΔY|、|ΔD| ≤ 精度（含等号）；XYPD/XY/X/Y 平台只比较平台偏差 X、Y；FXYA 角度多次对位比较平台偏差 X/Y/D。
3. **目标补偿两种模式**：不发 PLC → 补偿叠进最后一次（或一次对位的那一次）运动量；发 PLC → 平台走到无补偿的位置，补偿后的绝对位写入"备用轴位寄存器"随成功应答给 PLC。符号：X/Y 坐标方向为负时取反，XDPY/XDPY1 平台 Y 再取反，角度不加。
4. 超限检查 `IsAxisMoveOverRun` 是**带符号上下限**（`X > MaxX || X < MaxX_LowerLimit` …），不是绝对值；一次对位时检查的量含目标补偿，多次对位中间轮不含。
5. **XYPD 当前位**：只更新 X/Y，D 用对象拍照时读到的 D；下一轮拍照若不要求"每次移动询问轴位"就直接用这个值，不读 PLC。
6. 位置虚拟模式的拍照子集（对象 0–3 / 目标 4–7 的四种组合）、远端目标两种交换模式（图像坐标 / 平台坐标，位置号必须在后半）要原样支持。
7. PLC 参数 1 基 → 内部 0 基（P−1）；例外：FWLD/FWDR 的 mark 类型不减 1；FGOF/FOFS/FSSV 的 P1=0 表示 -1（基础补偿 / 当前产品）。
8. 模板参数约定：0..4 指定起始候补，9 = 从上次成功的候补开始，其它值归 0；FCHB 的 P2=101..131 是 5 位模板掩码；位置编码表见 §7。
9. 回报顺序：数据寄存器 → 结果寄存器 → 触发位（FAAL/FCHB/FCHC 在"指令带轴位"模式下不置触发）。
10. FALL 精度、FALC 次数只改内存不存盘；FOFS 存盘；FSPC 仅在"标定号与产品号都不等于目标"时才真正切换。
11. **"不回报"分支要按原样复刻还是修正需决策**：FAAL 对位工具为空 / 远端目标位置号越界(模式 2) / 虚拟模式值非法；FALL 读轴位失败；FGAC/FALC 产品空；FALC 越界；FGOW 位置越界及所有非 `m_bObjectSearchTest` 失败；FCHB/FCHC 非法位置编码——这些情况下 BetterVision 不写结果寄存器，PLC 只能超时。
12. **漏传 nCommIndex 的应答**（见缺陷 1–5）：若要"线上字节级兼容"，须知道 BetterVision 实际是往**第 2 个通信对象（索引 1）**发、且数据错位；现场通常只配一路通信，PLC 实际收不到这些成功应答。建议 Quartz 按意图实现并在兼容说明里标注差异。

## 疑点与缺陷

1. **FWLD 成功应答参数错位**（64084）：`ReportGetSearchWorldPosFWLD(TRUE, X, Y, D)` 漏 nCommIndex → 实际 `nCommIndex=1, bResult=(int)X, X←Y, Y←D, D←0`；|X|<1 时结果位为 FALSE。
2. **FWDR 应答**（64373）：`ReportGetSearchWorldRadiusFWDR(TRUE, r)` → `nCommIndex=1, bResult=(int)r`，X/Y/D 全为默认 0，半径**根本没写出去**。
3. **FGOW 所有应答**（64525–65201）：`ReportGetObjectWorldPosFGOW(FALSE/TRUE, X, Y, D)` 漏 nCommIndex → 失败发往通信 0、结果位=(int)0；成功发往通信 1、结果位=(int)X、X←Y、Y←D。
4. **FCHC 成功应答**（66443、66720）：`ReportACFInspectResultFCHC(TRUE, -1)` → `nCommIndex=1, bResult=-1, 模板号=0+1`；多相机版还只在 `m_bObjectSearchTest` 时回报。
5. **FGSP 大小品种模式**（61279）：`ReportGetProductIndexFGSP(TRUE, Fa+1, Chd+1)` → `nCommIndex=1, bResult=Fa+1, 产品号=Chd+1, 辅助号=1`。
6. FXYA 一次对位（59501–59511）：`m_bObjMulSearchPosXYPD` 开但平台非 XYPD 时 `pPlatformXYDAxisPos` 保持 NULL，若启用目标补偿，`AddLastTargetOffsetForAln(NULL)` 直接解引用空指针崩溃；未启用补偿时 `CommuciateDrivePlatformAxisMove` 判空返回 FALSE（`eCommGetAxisPosIsNull`，39964–39968），FXYA 报失败。
7. FAAL 分离相机 + 虚拟总开关开 + 对象虚拟关时，对象拍照位置集取的是**后半** `{PosNum/2…}`（58084–58088），与手动对象搜索（63580–63584）的前半不一致，疑似 bug。
8. FAAL 一次对位回报 `bAlignBench = 选项值`，多次对位终报恒 FALSE；但寄存器协议下 `ReportAlignResultFAAL` 只看选项、不看该参数，字符串协议则会因此丢掉基准偏差字段——两种协议输出不一致。
9. `OnlineSetProductIndex` 切换条件用 `&&`（60993）：标定号或产品号任一已等于目标就不切换，若两者此前不同步会导致不切换。且无 idx 范围检查。
10. FALL 失败用 `eSetAlignOffSetFail` + "设置补偿失败"文案（61435–61436，复制粘贴）；FALL/FOFS 把函数返回值写回 `m_bCmdParamAxisPosEanble`（61412/61416、61906/61910），靠分派器指令后复位才不串到下一条指令。
11. 单相机 FCHB 候补模式 `End = INSPECTCANDIDATENUM`（65528），比合法最大下标 4 多 1，多相机版用 `-1`；单相机 FCHB 检查的是对象工具有效性而非检测工具（65397）。
12. FCHC 多相机两版的曝光切换只对 `nPosIndex`（循环结束后的最后一个位置）生效（66545、66813）。
13. FCHB 入口非法编码、FCHC 入口编码 12 等只记错/静默返回，**不回报**（65279–65286、66196–66243）。
14. FWDR 的 pos==4 平均分支在 PosNum≤4 时不可达（64209 已拒绝），PosNum=8 时与"位置 5"二义；FWLD/FWDR 都不检查 `m_vbOK`，可能回报旧值或 0。
15. FAAL 循环末 `ReportAlignResultFAAL(TRUE…)` 在 nMax≥1 时不可达；nMax==0 时不判精度即报成功。FXYA 同。
16. FGOW 成功后强行把其它位置 OK 置 true（65074–65080），会污染 `m_mpObjectMarkImagePos`，影响随后的 FAAL 判定（它们的图像坐标可能是旧值）。
17. FXYA 分派器解析出的 `nBenchOffsetIndex / nTarFixOffsetIndex` 被丢弃；`SetAlignExProductIndex` 重复调用（58901–58902）。
18. `ReportSaveQRCodeFQRC` 字符串协议下不发任何应答却返回 TRUE（60827–60833）。
19. 手动选点线程以 1000 ms 轮询，最长 1 s 才响应；位置循环遇越界位置即整体停止（63259、63657）。
20. 死代码：`OnlineAlignExFAAL_BendAlign`（调用已注释）、`OnlineAlignExFAHL`（60051–60787 整段注释）、旧 `OnlineSetAlignOffsetFOFS`（61785–61862 注释）、`OnlineGetAlignOffsetFGOF` 末尾注释"为什么会一直 return FALSE"（61781，2020-04-22 改为 TRUE）。
