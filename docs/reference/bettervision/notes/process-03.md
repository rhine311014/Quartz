# process-03 对位扩展流程：折弯 FBPF（Foam 检测 + 预对位）/ 新折弯对位 FAAL / 虚拟对象对位 FVAL / 跨工位传递 / 对位 CSV

> 源文件：`VisionASM10/vsXYDVisionAlign_Ex.cpp`（UTF-8 BOM，全文件 5567 行），本分片覆盖 1–5567 行，已按 ≤660 行一段逐段读完。
> 下文行号不带文件名时均指该文件。为了把含义说清，少量引用了其他文件（标注了文件名）：调度器 `vsXYDVisionAlign.cpp`、协议 `CommProtocolXYDFast.cpp`、`vsBaseVisionAlign.cpp`、`vsAlignTool10/vsBaseAlignTool.cpp`。
> 本文件只有 `vcXYDVisionAlign` 的成员函数，是 2025-09 到 2026-03 期间由作者 “wm” 为 M2 折弯项目补上的定制流程。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| 文件头 `#include`、`THIS_FILE`、`DEBUG_NEW` | 1–19 | MFC 调试内存宏 |
| `vcXYDVisionAlign::OnlineAlignExFBPF_Ex` | 21–279 | **FBPF 指令主体**：读轴位，按 P2 模式先做 Foam/折弯检测再做预对位，最后回 PLC 一次 |
| 注释掉的旧版 `OnlineAlignExFBPF` | 281–474 | 旧流程是先对位、后检测，已整段注释（死代码） |
| `vcXYDVisionAlign::OnlineAlignExFBPF_PreAlign` | 476–1127 | FBPF 预对位：对象候补搜索（FOBC），然后一次对位或多次迭代对位，并驱动平台 |
| `vcXYDVisionAlign::OnlineAlignExFBPF_FoamInspection` | 1129–1569 | 旧版 Foam 检测，不复拍；能编译但没有调用者（死代码） |
| `vcXYDVisionAlign::OnlineAlignExFBPF_FoamInspection_Ex` | 1571–2196 | 新版 Foam/折弯检测：采图→候补搜索→复拍→手动选点→折弯计算，返回三态 |
| `vcXYDVisionAlign::ReportAlignResultFBPF` | 2198–2308 | 回 FBPF 结果（寄存器协议或 ASCII 协议），结果有四态 |
| `vcXYDVisionAlign::CheckAllInfoValidBeforeFlow` | 2310–2372 | 流程开始前统一检查：系统参数、产品、相机采集，再按位掩码检查各定位工具 |
| `vcXYDVisionAlign::OnlineAlignExFAAL_BendAlign_Ex` | 2375–3405 | **FAAL 打开「折弯对位检测」时的新流程**：上料判定、压合阈值、精度判定方式、单步限幅 |
| `#define FVAL_BENCH_ALIGN 0` | 3407 | 编译开关，为 0 时 FVAL 里的居中基准、目标补偿、XYPD 代码全部关掉 |
| `vcXYDVisionAlign::OnlineAlignExFVALGetPlatformPos` | 3409–3514 | FVAL 每轮取「对象」平台轴位，写到对象平台位 |
| `vcXYDVisionAlign::OnlineAlignExFVAL` | 3516–4680 | **FVAL 虚拟对象对位**：对象平台坐标来自别的工位（寄存器），目标现场拍，下发**相对**移动量 |
| `vcXYDVisionAlign::ReportAlignResultFVAL` | 4682–4795 | 回 FVAL 结果（0 / −1） |
| `vcXYDVisionAlign::OnlineObjectPlatformWRInDifferentWS` | 4797–4945 | 跨工位读写「对位后的对象平台坐标」，寄存器从 `m_nObjAddr` 起 |
| `vcXYDVisionAlign::OnlineSetAllCamAxisPosInPorcess` | 4947–5187 | 读取全部相机轴（小轴 + 大轴）位置；模式 0 写基准并重算标定，模式 1 只写实时位置 |
| `vcXYDVisionAlign::SaveAlignResult` | 5189–5390 | 往 `AlignResult{n}.csv` 追加一行对位记录（只有 2 个位置且对象目标不分离的结构才有点位列） |
| `vcXYDVisionAlign::OnlineAlignVirtualMarkAndOnlineMarkPos` | 5392–5409 | 按 `TransmitMode` 分到 Send 或 Read |
| `vcXYDVisionAlign::OnlineAlignVirtualMarkAndOnlineMarkPos_Send` | 5411–5496 | 拍在线对象 Mark，算出虚拟 Mark 相对它的偏移，写到 PLC 临时寄存器 |
| `vcXYDVisionAlign::OnlineAlignVirtualMarkAndOnlineMarkPos_Read` | 5498–5567 | 从 PLC 临时寄存器读回虚拟 Mark 偏移，交给对位工具做折弯检测 |

相关枚举定义在 `vsXYDVisionAlign.h:16-30`：
- `FoamInsepctionStatus`：`Status_Unkown=0`、`Status_OK=1`、`Status_InspectionNG=2`（检测值超差）、`Status_NormalNG=3`（其余失败）。
- `FBPFCmdStatus`：`FBPFStatus_Unkown=0`、`FBPFStatus_OK=1`、`FBPFStatus_InspectionNG=2`、`FBPFStatus_PreAlignNG=3`。

工具检查位掩码定义在 `vsBaseVisionAlign.h:149-154`：`UNKOWN=0x00`、`TARGET=0x01`、`OBJECT=0x02`、`INSPECT=0x04`、`VIRTUALOBJECT=0x08`（本函数不查这一位）、`CALIBRATE=0x10`。候补模板数 `INSPECTCANDIDATENUM=5`（`CBBInclude/vsAlignToolDef.h:30`）。

## 工作原理

### 1. 指令入口与参数映射（调度器在 vsXYDVisionAlign.cpp）

| 指令 | 调度位置 | 参数 → 形参 | 进入前设置的状态 |
|---|---|---|---|
| FBPF（`eCmdFBPF`） | `vsXYDVisionAlign.cpp:1438-1491` | `nStartIndex = P1−1`（起始模板号）；`nExecuteMode = P2`；`nOffsetIndex = P3−1`；`nExProudctIndex = P4`（**只用来显示折弯平台号**，不是扩展产品号） | `m_bAutoAlign=TRUE`。`m_bCmdParamAxisPosEanble`：ASCII 协议且 `m_nPType==7`（带 X Y D）时为 TRUE；寄存器协议且 `m_bReadWriteAxisPosWithCmd` 时也为 TRUE |
| FAAL | `OnlineAlignExFAAL_Base`（`vsXYDVisionAlign.cpp:56214`）先查产品；产品的 `GetBendInfo().m_bBendAlignInspect` 为真时走 `OnlineAlignExFAAL_BendAlign_Ex`（56261），否则走普通 FAAL | `nOffsetIndex`、`nBenchOffsetIndex`、`nExProductIndex`、`nTarFixOffsetIndex`，与普通 FAAL 相同（见别的分片） | 同 FAAL |
| FVAL（`eCmdAutoAlignFVAL`） | `vsXYDVisionAlign.cpp:3438-3562` | `nOffsetIndex=P1−1`；`nP2−1` 在开了多目标时是多目标序号，否则是下料补偿号 `nBenchOffsetIndex`；`nP3−1` 在开了多标定扩展且 `m_bAlignExProduct` 时是扩展产品号，否则是目标固定补偿号。**ASCII 协议不解析参数**（3460 行注释写明「暂不支持无协议」） | `m_bAutoAlign=TRUE`；调用前 `m_pAlignerTool->SetFVALProcessAlign(true)`，调用后改回 false |

### 2. FBPF：折弯 Foam 检测加预对位（OnlineAlignExFBPF_Ex，21–279）

**P2 = nExecuteMode 的含义**（32–46、191、248）

| 模式 | 检测 | 预对位 | 预对位第 0 轮是否拍对象 | 开始前查哪些工具 |
|---|---|---|---|---|
| 1 | 否 | 是 | 是（bGrab=TRUE） | OBJECT |
| 2 | 是 | 否 | — | INSPECT |
| 3 | 是（先做） | 是（后做） | **否**，直接用检测得到的对象点 | INSPECT（对象工具那一行被注释掉了，35 行；到 PreAlign 内部才查 OBJECT，482 行） |
| 其他值 | 否 | 否 | — | 什么都不查 → 只读轴位就回 OK（见缺陷） |

**执行步骤**

1. 清空状态栏（24–27），按上表算掩码，调 `CheckAllInfoValidBeforeFlow`；失败就回 `FBPFStatus_InspectionNG` 并返回（49–54）。
2. 隐藏 Inspect 和 Target 两类图形（66–67）。模式 2 时把 `m_nBendInspectPlatfromIndex = P4` 显示成「折弯平台:%d」，开了 `m_bInspectTitle` 时用 `m_strInspectTitle1` 作前缀（70–86）。
3. **读当前平台轴位**（90–188）。位置集合：对象目标分离时取前 `GetPosNum()/2` 个，否则取全部。
   - `m_bObjectPosSame` 打开时：如果 `m_bAskStagePosEachMove && m_bAutoAlign && m_nAlignTime>1`，就通信读轴位；否则复制已缓存的 `m_vpObjectPlatformAxisPos[vnPosIndex[0]]`，缓存为空算失败。
   - `m_bObjectPosSame` 关闭时：`m_bCmdParamAxisPosEanble` 为真，就在全自动且 `m_nAlignTime>1` 时通信读，否则用指令参数里的轴位（`CommParamGetPlatformAxisAbsPos`）；为假则一律通信读。
   - 读到后，对每个位置同时写**对象**和**目标**两套平台位，包括 `SetObjectPlatformPos`、`SetTempObjectPlatformAxisPos_MultiEx`、（首次或手动时）`SetTempObjectPlatformAxisPos`、`SetTargetPlatformPos`、`SetTempTargetPlatformAxisPos`、`SetTempTargetPlatformAxisPos_MultiEx`、`SetTempMutiTargetPlatformPos`（163–177）。也就是说，FTGT 当时记下的目标平台位会被 FBPF 时刻的轴位**覆盖**。
   - 读失败就提示 `IDS_SB_GET_CUR_PLATFORM_POS_FAILED`，回 `InspectionNG`（180–187）。
4. 模式 2 或 3 时做**检测**（191–245）：先把 `m_mpTargetMarkImagePos` 的坐标和 OK 标志备份到 `vTmpTargetPos/vTmpTargetResult`，再调 `OnlineAlignExFBPF_FoamInspection_Ex(nCommIndex, nStartIndex, bGrab=TRUE)`。无论成功失败都还原目标图像点，并调 `SetTargetMarkSearchResults`。检测不是 `Status_OK` 就回 `InspectionNG` 并返回。旧的不复拍版本在 `#if 0` 里（207–221）。
   - 注意：只还原**目标**点。检测里写进 `m_mpObjectMarkImagePos` 和对位工具的对象点**保留下来**，模式 3 的预对位第 0 轮正是用这组对象点做对位。
5. 模式 1 或 3 时做**预对位**（248–265）：`bGrab = (模式==1)`，调 `OnlineAlignExFBPF_PreAlign(nCommIndex, bGrab, nStartIndex, 0 /*扩展产品号写死为 0*/, nOffsetIndex, bAlignBench, PreAlignPos, pBench…, pTargetOffset…)`；失败回 `FBPFStatus_PreAlignNG`。
6. 全部成功后显示「对位检测成功」及总耗时，回 `ReportAlignResultFBPF(OK, bAlignBench, PreAlignPos, pBench, pTargetOffset)`（268–275）。

**时序要点**：FBPF 只在**最后**回一次结果。预对位中途每次驱动平台都走 `CommuciateDrivePlatformAxisMove` 的 MMVA 写位置、等到位握手（见 §6），PLC 必须在 FBPF 执行期间响应这些移动请求。

### 3. FBPF 预对位（OnlineAlignExFBPF_PreAlign，476–1127）

输入参数：`bGrab`（第 0 轮是否拍对象）、`nStartIndex`（对象候补起始号）、`nOffsetIndex`。输出参数：`bAlignBench`、`platOffset`（引用传出），以及 `BenchPlatformXYDAxisPos`、`TargetOffsetPlatformXYDAxisPos`（**按值传入的指针**，函数里给它们赋值不会传回调用者，见缺陷 D1）。

前置步骤（482–553）：
- 查 OBJECT 工具；`m_pAlignerParam` 为空就失败。`SetAlignExProductIndex(0)`，再把对象和目标信息装进对位工具（`SetObjectInfoToAlignTool_MultiEx` / `SetTargetInfoToAlignTool_MultiEx`）。多目标代码被注释掉了（503–520）。
- 在 `m_csAlignerOffset` 临界区里，把产品参数和对位工具参数的当前补偿号都设成 `nOffsetIndex`（下料补偿号、目标固定补偿号不设，522–532）。
- `SetIsReadTargetPlatformPos(FALSE)`。`m_bTargetMarkSearchSucceed` 为假就报「请先保证目标定位成功」并失败（541–547）。
- `m_pAlignerTool->SetBendAlignProcess(TRUE)`（553），本函数里**不再复位**。

主循环 `for i in 0..nMaxAlignTime`，共 `m_nAlignerMaxTime+1` 轮（565）：
1. `bGrab || i!=0` 时拍对象（570–616）：`m_nAlignTime=i+1`；对象目标分离时先 `SetDefaultObjectSearchMarkPos(TRUE)`，取前半位置，否则取全部；调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(nCommIndex, vnPosIndex, nStartIndex)`（FOBC 候补搜索），失败返回 FALSE。注意：`bGrab=FALSE` 时第 0 轮**不更新** `m_nAlignTime`。
2. 第 0 轮如果开了 `m_bEnableAlignBenchCenter`，先做**居中基准对位**（621–657）：目标换成图像中心十字（`SetDefaultCrossBenchTargetSearchMarkPos(TRUE)`，加上 `m_vpCrossBenchPlatformAxisPos` / `m_mpCrossBenchMarkImagePos`），`SetInnerAlignBench(TRUE)` 后 `ExecuteAlign(i)`；`platOffset = GetAlignPlatformOffset()`，基准绝对位置取 `GetAlignPlatformMovementResults()`；最后把目标换回实时的 `m_vpTargetPlatformAxisPos` / `m_mpTargetMarkImagePos`。
3. `ExecuteAlign(i)`，失败返回 FALSE（661–667）。
4. **一次对位**（`m_bAlignOneTime`，675–828）：
   - `cp = GetAlignPlatformOffset()`。开了目标补偿（`GetEnableAlnTargetOffset`）时，`cp.x += AlnTargetOffsetX`、`cp.y += AlnTargetOffsetY`（角度不加）。产品偏差 `cpProduct` 也照样加。
   - `IsAxisMoveOverRun(cp)` 超行程就失败。
   - 取绝对目标位 `GetAlignPlatformMovementResults()`。如果开了目标补偿但**不发**补偿到 PLC，先 `AddLastTargetOffsetForAln` 把补偿叠加到绝对位里（719–722）。
   - `CommuciateDrivePlatformAxisMove` 驱动平台。成功后更新 `m_CurPlatformAxisPos`：XYPD 平台只更新 X、Y，角度取最后一个对象位置的 D（分离时取前半的最后一个）；其他平台整体赋值（735–759）。
   - 按 `m_DataRecord` 的三个开关写对位精度、对位时间、平台轴位日志（773–810）。
   - 开了目标补偿且要发给 PLC 时，在这里才 `AddLastTargetOffsetForAln`。两个分支都令 `bAlignBench=TRUE`，然后返回 TRUE（812–826）。
5. **多次对位**：
   - 当 `i!=0` 且 `IsAlignFinished(i+1)` 时进入结束分支（831–1001）：`nTimes=i`；XYPD 平台的产品偏差改用 `GetAlignProductOffsetXYPD`。如果开了目标补偿、对位成功、且不发补偿到 PLC，就把 `cp`（加上补偿）做超行程检查，再把叠加了补偿的绝对位**额外驱动一次**（854–918）。`m_bStatusBar = IsAlignSucceed()`。成功且要发补偿时：超行程检查，算出 `TargetOffsetPlatformXYDAxisPos` 并叠加补偿（只是局部变量，传不回去）。`bAlignBench=FALSE`。失败时错误码记 `eMulAlignNumOver`。返回 `m_bStatusBar`。
   - 其余情况（包括 `i==0`）走移动分支（1002–1122）：`cp` 做超行程检查 → `GetAlignPlatformMovementResults()` → 驱动 → 更新 `m_CurPlatformAxisPos` → 写日志。下一轮会重新拍对象。
6. 循环自然结束时返回 TRUE（1126）。只有在 `nMaxAlignTime==0` 时才会走到这里，见 §7 的判定公式。

### 4. Foam/折弯检测（OnlineAlignExFBPF_FoamInspection_Ex，1571–2196）

返回 `FoamInsepctionStatus`。

1. 开始前检查（1574–1608）：INSPECT 工具；当前产品序号越界报 `eProductDataIsNull`，产品为空报 `eProductIndexIsOutRange`；产品的 `GetBendInfo().m_bBendingInspect` 必须打开，否则报 `eBendInspectionEnable`「折弯检测未开启!」。以上失败都返回 `NormalNG`。
2. 产品 ID（1610–1621）：开了 `m_bBendingProductID` 时，用 `CommunicateGetAlignProcessProductID` 从 PLC 读产品 ID，失败返回 NormalNG。读到的 ID 同时写入 `m_BendInspectResultInfo.m_strProductID` 和 `m_strProductID`（没开时写空串）。
3. 位置集合：对象目标分离时取前半，否则取全部；每个位置的搜索模式都是 `eInspectSearch`；隐藏 Inspect 和 Target 图形（1627–1659）。
4. 采图（`bGrab`，FBPF 恒传 TRUE，1662–1704）：
   - 开了 `m_bEnableSearchShutter` 时，把各位置曝光切到 `eInspectSearchCameraExposure`（`CameraExposureSetting(…, 0)`）。切换失败**只记日志、不中断**。
   - `Sleep(GetObjectSearchDelayTime())`。注意这里用的是**对象**搜索延时，不是检测延时。
   - `SnapSearchImage(vnPosIndex)` 失败返回 NormalNG。
5. **候补模板搜索**（1707–1789）。`m_vnInspectSearchStartPatIndex/EndPatIndex[pos]` 决定 `SearchMark` 在哪些模板里试：
   - 关闭检测候补（`GetInspectCandidateEnable()==FALSE`）：每个位置的起止都设成 `nStartIndex`（只试 P1−1 这一个模板）。
   - 打开候补并且同步（`GetInspectCandidateSyncEnable()`）：起始号 `s` 这样定——`0≤nStartIndex<5` 时取 `nStartIndex`；`nStartIndex==9`（即 P1=10）时取 `m_vnInspectSearchSuccessPatIndex[0]`（上次成功的模板）；其余取 0。然后 `j` 从 `s` 走到 4，`j>0` 且该候补没启用（`GetAlnInspectSearchCandidatePatEnable(j)` 为假）就跳过；每个 `j` 让所有位置都用同一个模板 `[j,j]` 跑 `SearchMark`，第一次成功就停。
   - 打开候补但不同步：每个位置各自定起始号（`nStartIndex==9` 时用该位置自己上次成功的模板），终止号都是 4，一次 `SearchMark` 让各位置分别遍历候补。
6. **复拍**（1791–1899）：失败且 `m_bSearchTimes` 打开时，最多再试 `m_nSearchTimes` 次。每次在状态栏显示「[VBPF]定位失败 / 100ms后准备执行第k次重定位」，`Sleep(100)` 固定 100 ms，`SnapSearchImage` 重新采图（**不再切曝光，也不再加搜索延时**），按第 5 步的规则重新搜索，成功就停。
7. 搜索成功时取坐标（1916–1962）：对每个位置，取搜索成功的模板号 `m_vnInspectSearchSuccessPatIndex[pos]` 对应的工具（`GetRepoAlnInspectSearchTool(prod,pos,pat)`）。如果工具类型是 `eBaseRoughCombineSearchTool`（粗精组合工具），就计数加一，并取 `GetResult(0)` 的两个辅助点：`m_vdAuxiliaryPos[0]` 写成**对象**图像点，`[1]` 写成**目标**图像点（角度都置 0）。旧版函数里这两个点的映射是**反过来**的（见 §9 D3）。
8. 搜索失败（含复拍后）时尝试**手动选点**（1973–2094）：
   - 按每个位置**第 0 号模板**的工具类型重新数 RoughCombine 工具的个数。凡是 `m_vbSearchSucceed[pos]` 为真的位置，用它成功模板的辅助点更新对象和目标图像点。
   - 当 `m_bManualAfTarSearchFail`（注意用的是「**目标**搜索失败后手动」这个开关）打开，且 RoughCombine 工具**恰好 2 个**时：如果开了 `m_bSetVisionManualSearchToPLC`，就先 `SetPlcManualSearch(nCommIndex, TRUE)` 通知 PLC 视觉弹出了手动框；然后 `ExcuteManualSearch(2, vnPosIndex)`，对 `m_mpInspectMarkImagePos` 里没 OK 的位置逐个弹 `WM_OBJ_TAR_MANUAL_SELECT_MARK`（`vsBaseVisionAlign.cpp:49279-49294`）；成功则 `bSearchSucceed=TRUE`；最后 `SetPlcManualSearch(FALSE)`。
9. 结果（2096–2168）：
   - 成功且 RoughCombine 工具恰好 2 个：
     1. `SetObjectMarkSearchResults` / `SetTargetMarkSearchResults` 把两组图像点送进对位工具。
     2. 如果开了 `m_bBendDataTransmit` 且 `m_nTransmitMode==1`（读模式）：调 `OnlineAlignVirtualMarkAndOnlineMarkPos`，从 PLC 读回虚拟 Mark 偏移，失败报 `eAlignVirtualMarkFailed` 并返回 NormalNG；成功则 `SetBendInspectTransmitAlign(true)`。
     3. 画对象到目标的连线；`SetBendAlignProcess(FALSE)` → `BendingAlignProcessInfo(strErr)` → `SetBendInspectTransmitAlign(false)` → `SetBendAlignProcess(TRUE)`。
     4. 检测结果写进 `bSearchSucceed`；`PostMessageUpdateBendingProcessInfo`；`VisionInspectBendRecord(FALSE,TRUE,FALSE,结果)` 写检测记录。
   - 圆检测分支（`vbBendCircleSearchTool.size()==2`）从来没有往这个容器里 push，是死代码。
   - 开了 `m_DataRecord.m_bSaveVDBFile` 时存 VDB 文件。
   - 返回值：成功且检测 OK 返回 `Status_OK`；成功但检测 NG 返回 `Status_InspectionNG`；搜索失败返回 `Status_NormalNG`。
   - 注意：搜索成功但 RoughCombine 工具不是 2 个时，**不做任何折弯计算**，直接返回 OK。

`BendingAlignProcessInfo` 在 `vsBaseVisionAlign.cpp:52613`。它算出左右两组距离：`Lx=|目标CH0.x−对象CH0.x|`，Ly、Rx、Ry 同理；可以加上偏置，再和区间 `[RangeL·[0]−[1], RangeL·[0]+[2]]` 比较。`m_bBendType` 为 0 时用平台坐标，为 1 时用图像坐标乘 `m_dBendImageRadio`。详见 vsBaseVisionAlign 的分片。

### 5. FBPF 结果回报（ReportAlignResultFBPF，2198–2308）

`bCurResult = (bResult==FBPFStatus_OK)`。

**寄存器协议**（2219–2287），按顺序：
1. 如果开了 `m_bEnableAlignBenchCenter`：`PackRePlcAlignResultInfoFBPFBenchAxisPos` 把 `platOffset`（居中基准相对量 X/Y/D，顺序可以是 XYD 或 YXD）写到 `PLC基址 + RREG_PLATFORM_MOVE_POS_X + 8` 起的 3 个字（`CommProtocolXYDFast.cpp:50616`）。
2. 如果结果 OK、开了目标补偿、而且要发补偿到 PLC：`PackPlcWriteDrivePlatformMoveToAbsPosBackup(pTargetOffset)` 写备用轴位寄存器。这个指针在 FBPF 里永远是 NULL，打包会返回 FALSE（`CommProtocolXYDFast.cpp:19221`），见 D1。
3. `PackRePlcAlignResultInfoFBPF(static_cast<int>(bResult))` 写结果码（`CommProtocolXYDFast.cpp:50428`）：
   - **结果码映射**：OK(1)→**0**，Unknown(0)→**−1**，InspectionNG(2)→**−1**，PreAlignNG(3)→**−2**。
   - `m_bReadWriteAxisPosWithCmd` 打开时，从 `RREG_VISION_CMD_TRIGGER` 起写 3 个字：`[VISION_CMD_VAL_TRIGGERED, 指令值, 结果码]`。
   - 关闭时，从 `RREG_VISION_CMD_DATA` 起写 2 个字：`[指令值, 结果码]`。
4. 如果没开 `m_bReadWriteAxisPosWithCmd`：`SetVisionPlatformTrigger` 置视觉触发位（握手完成）。
5. 用 `PackReAlignResultInfoFBPF` 生成一条译文，交给 `PackSendTranslateInfo` 显示在日志里。

**ASCII 协议**（2288–2304）：`PackReAlignResultInfoFBPF(strInfo, bResult, bAlignBench, platOffset, 是否发补偿, pTargetOffset)`，用 `SendCommInfo` 发出去。第一个参数的映射和上面相同（OK→0，NG→−1/−2，`CommProtocolXYDFast.cpp:51006`）。`bAlignBench` 为真且不发补偿时，回复里会带上 `platOffset` 的 X/Y/D。

任何一步通信失败都直接返回 FALSE，后面的步骤不再执行（PLC 会因此收不到结果）。

### 6. 驱动平台与相对移动（本文件调用的是 vsXYDVisionAlign.cpp:39959）

`CommuciateDrivePlatformAxisMove(nComm, pAbs, pPre=NULL)`：
- `pPre==NULL` 时写**绝对**轴位。
- `pPre!=NULL` 时打包函数 `PackPlatformAxisData` 先把两个位置各自换算成轴值，再写**差值** `axis(abs) − axis(pre)`（`CommProtocolXYDFast.cpp:16426-16435`）。XYD 平台按参数顺序决定 axis1/2/3 是 X/Y/D 还是 Y/X/D；其他平台先做 XY1Y2 等换算。
- 寄存器协议下，带轴位的指令用一个 `PackPlcWriteDrivePlatformMove` 包把轴位和指令一起写；不带时先写轴位，再写「开始运动」，再置触发位。之后轮询 `PackPlcReadDrivePlatformMoveCompleted` 等待到位，`m_bStopNow` 可以中止。
- 只有 FVAL 传了 `pPre`，所以 **FVAL 下发给 PLC 的是相对移动量**；FBPF 和 FAAL 发的是绝对位置。

### 7. 精度与结束判定（被调用者，vsBaseAlignTool.cpp:26442 起）

- `IsAlignFinished(nTimes)`（XYD 平台）：当 `nTimes ≤ MaxTime` 时，`|ProductOffset.x|≤Px ∧ |y|≤Py ∧ |θ|≤Pθ` 就结束并判成功，否则未结束。当 `nTimes > MaxTime` 时**一定结束**，成功与否仍按同样的精度判。XY、X、Y、XYPD 平台改用 `m_PlatformOffset` 只判 X/Y（XYPD 在多对位模式下还判角度）。
- `IsAlignTimeFinished(n) = (n > MaxTime)`。
- `IsBendingAlignFinished(n, mode, bBend)`（`vsBaseVisionAlign.cpp:39332`）的判定：

  | 模式 | 结束条件 |
  |---|---|
  | 0 | `IsAlignFinished(n)` |
  | 1 | `bBend ∨ (n>Max)` |
  | 2 | `(IsAlignFinished(n) ∧ bBend) ∨ (n>Max)` |

- 三个流程都在第 i 轮（从 0 数）调 `Finished(i+1)` 并且要求 `i≠0`。所以 i=0 一定会移动；i=Max 时 `i+1>Max`，一定结束。只有 `MaxTime==0` 时循环才会在「移动后」自然结束（见 D5）。
- `GetAlignPlatformOffset()` 是对位工具的平台偏差 `m_PlatformOffset` 按坐标方向取反（XDPY 平台再翻一次 Y），用于显示和超行程检查。`GetAlignPlatformPosOffset()` 在此基础上还要应用 `m_bAlignOffsetReverseX/Y/D`，用于输出控制（`vsBaseAlignTool.cpp:31961`、`32096`）。

### 8. 新折弯对位（OnlineAlignExFAAL_BendAlign_Ex，2375–3405）

1. 前置（2377–2479）：先检查 OBJECT 工具。失败时**先回 FAAL 失败**，再提示 `IDS_SB_PLATFORM_SET_PARAM_FAILED`。之后依次检查：AlignerParam 不能为空；产品必须开了 `m_bBendAlignInspect`，否则报 `eBendAlignInspectEnable`。然后：
   - 设 `SetAlignExProductIndex(nExProductIndex)`，装入对象和目标信息。
   - 开了多目标时，按 `m_nMutiTargetCurIndex` 取那一组目标的图像点和平台位（2432–2447）。
   - 在临界区里设三个补偿号：对位补偿、下料补偿、目标固定补偿。
   - 目标必须已经搜索成功。
   - 读出 `BendInfo`，`SetBendAlignProcess(TRUE)`。
2. 循环 `i = 0..Max`：
   - a. **每轮都拍对象**，用 `OnSerialCameraAlignerObjectSearchExFOBJ(vnPosIndex, nComm)`（FOBJ 单模板，不走候补）。对象目标分离时先 `SetDefaultObjectSearchMarkPos(TRUE)` 再取前半位置；不分离时取全部位置并画结果连线。失败报 `IDS_SB_OBJECT_SEARCH_FAILED`（2505–2543）。
   - b. 第 0 轮开了 `m_bEnableAlignBenchCenter` 时做居中基准对位，存下 `cpBenchOffset` 和 `benchPlatformXYDAxisPos`（值拷贝，2548–2584）。
   - c. **上料判定**（第 0 轮且开了 `m_bBendLoadThre`，2587–2671）：
     - 把目标换成图像中心十字，清空对位过程信息，调 `BendingAlignProcessInfo`。此时算出的是对象相对于**画面中心十字**的偏差。
     - 把 Lx、Ly、Rx、Ry 拷到 `m_dLCenterx/y`、`m_dRCenterx/y`，其他字段清零（把 `m_BendInspectResultInfo` 整体替换成一个新对象）。
     - 依次要求 `LCx<|Thre.x|`、`LCy<|Thre.y|`、`RCx<|Thre.x|`、`RCy<|Thre.y|`（严格小于；阈值是 `m_scBendLoadThre`）。不满足时按顺序报 `eLx_Error / eLy_Error / eRx_Error / eRy_Error`，回 FAAL 失败。
     - 通过后把目标换回实时目标，更新显示，写一条检测记录 `VisionInspectBendRecord(TRUE,TRUE,FALSE,b)`。
   - d. **压合阈值**（第 0 轮且开了 `m_bBendPressPara`，2678–2785）：
     - `ExecuteAlign(0)`，填写对位过程信息，`BendingAlignProcessInfo`；`m_nPrecisionJudgeMode==0` 时把 `bBendInspect` 强制为 TRUE；做超行程检查。
     - **NG 判定**：Ly 或 Ry 落在 `[NGYmin, NGYmax]` **以外**（`<min` 或 `>max`）就失败，分别报 `eLeftDistance_Error / eRightDistance_Error`。
     - **免对位 OK**：通过 NG 判定后，如果 Ly、Ry **都**在开区间 `(OKYmin, OKYmax)` 内，就写记录，回 FAAL 成功并返回，**平台不动**。状态栏显示「压合阈值内对位成功」。
     - 其他情况继续往下走。
   - e. **一次对位**（`m_bAlignOneTime` 且 i==0，2789–2966）：
     - `ExecuteAlign(0)`（如果压合阈值那步已经做过，这里会**再算一遍**）；`cp` 加上目标补偿；做折弯计算并写记录（只是记录，**不影响成败**）。
     - 超行程检查 → 绝对位（开了补偿但不发给 PLC 时叠加补偿）→ 驱动 → 更新 `m_CurPlatformAxisPos`、写日志。
     - 回 FAAL：`ReportAlignResultFAAL(TRUE, m_bEnableAlignBenchCenter, cpBenchOffset, &bench[, 补偿后绝对位])`。
   - f. 常规：`ExecuteAlign(i)`，算折弯（模式 0 时强制为 TRUE），写记录（2970–2994）。
   - g. **折弯精度提前结束**：`mode==1 ∧ bBendInspect` 时（**包括 i==0**）立即回 FAAL，结果等于 `bBendInspect`，不再移动。开了补偿且要发 PLC 时附带补偿后的绝对位（2997–3034）。
   - h. **结束分支**：`i≠0 ∧ IsBendingAlignFinished(i+1, mode, bBend)` 时进入（3038–3245）。
     - 总结果：mode 0 取 `IsAlignSucceed()`，mode 1 取 `bBend`，mode 2 取两者之与。
     - 开了补偿、结果 OK、且不发 PLC 时：叠加补偿再驱动一次。
     - 结果 OK 时回 `ReportAlignResultFAAL(TRUE, FALSE, cpBenchOffset, &bench[, 补偿后绝对位])`；NG 时报 `eMulAlignNumOver`，回失败。
     - 写最终精度和总时间日志，返回结果。
   - i. **移动分支**（3246–3398）：
     - `cp=GetAlignPlatformOffset()`。
     - 当 `i≠0` 且开了 `m_bEnableAxisMoveLimit` 时做**单步限幅**：对每个轴，若 `abs(cp.v) > abs(Max_v)`，就令 `cp.v = (cp.v>0 ? Max_v : −Max_v)`；三个轴的上限分别是 `m_dBendMaxMoveX/Y/D`。有任何一个轴被限幅时，绝对位改用 `GetAlignPlatformMovementResults_ForBendAlign(cp)` 按限幅后的偏差推算，否则用常规绝对位。第 0 轮**不限幅**。
     - 超行程检查（用限幅后的 cp）→ 驱动 → 更新 `m_CurPlatformAxisPos` → 写日志。
3. 循环自然结束（只在 MaxTime==0 时发生）：回 FAAL 成功（3402–3404）。

### 9. FVAL 虚拟对象对位（OnlineAlignExFVAL，3516–4680）

**用途**（由代码推断）：上游工位 A 执行 FACO（`OnlineAlignExFACOAfterSearch`，`vsXYDVisionAlign.cpp:34080-34091`），在开了 `m_bEnableRWObj` 且 `m_nObjMode==0` 时，把「对位后的对象平台坐标」写到寄存器。本工位 B 用 FVAL 把这组坐标读回来，当成「虚拟对象」；目标在现场拍；对位只动 B 的平台，**下发的是相对量**。对位完成后可以选择拍 B 上真实的对象 Mark，把虚拟 Mark 相对真实 Mark 的偏移写到临时寄存器，供下游 FBPF 读回来做折弯检测（§10）。

1. 前置（3518–3635）：
   - `CheckAllInfoValidBeforeFlow()` 掩码为 0，**不检查任何工具**。
   - **对象目标分离的结构不支持**，直接回失败。
   - AlignerParam 不能为空；必须开了 `m_bBendAlignInspect`。
   - 多目标选择、三个补偿号的设置与 FAAL 相同。
   - 检查「目标定位成功」的代码被注释掉了（3618–3629）。
   - `SetBendAlignProcess(TRUE)`。
   - 准备两个变量：`cpFirstRelativeOffset`；`cpPreAbsolutePos` 记「上一次的绝对位」，初值是全 0 的 XYD。
2. 循环 `i = 0..Max`：
   - a. 对象来源（3668–3705）：
     - `optionInfo.m_bFVALOnlineGrab`（XML 键 `FVALOnlineGrab`）为真时：`SetFVALProcessAlign(false)`（**这一改动在本次调用里一直保留**），每轮用 FOBC 拍全部位置，起始模板 0。失败时**不回 PLC**，直接返回 FALSE。
     - 为假时只在 i==0 做两件事：一是 `OnlineObjectPlatformWRInDifferentWS(m_CommRegAddr[n].m_nObjMode, n)` 读入对象平台坐标，失败回 FVAL 失败「对象平台坐标跨工位操作失败!」；二是如果开了 `m_bReadCamAxis`，调 `OnlineSetAllCamAxisPosInPorcess(1)` 写入各相机轴的实时位置（返回值不检查）。
   - b. **每轮都拍目标**，用 FTGC 拍全部位置，起始模板 0。失败时**不回 PLC**，直接返回 FALSE（3709–3721）。
   - c. `m_BendInspectResultInfo.m_strProductID = m_strProductID`；`OnlineAlignExFVALGetPlatformPos(n)` 刷新对象平台轴位，**返回值被忽略**（3723–3725）。
   - d. 居中基准对位被 `#if FVAL_BENCH_ALIGN`（=0）关掉了。
   - e. 上料判定：和 FAAL 相同，只是回报函数换成 FVAL（3773–3857）。
   - f. 压合阈值（i==0，3864–3990）：**不执行** `ExecuteAlign`，注释说明执行了会导致多次补偿；对位过程信息的移动量和偏差全部清零后显示出来。折弯计算、NG 区间、OK 区间的规则与 FAAL 相同。落在 OK 区间时，如果开了 `m_bBendDataTransmit`，先做虚拟 Mark 传递（失败则回 FVAL 失败），再回 FVAL 成功。
   - g. **一次对位**（i==0，3994–4204）：
     - `ExecuteAlign(0)`，`cp` 不加目标补偿，`bResult=true`；做折弯计算；`SaveAlignResult(true)`（**在超行程检查之前**就写成了 OK）；mode 0 时折弯结果强制为 TRUE；写记录；超行程检查。
     - 绝对位 `abs = GetAlignPlatformMovementResults()`；`rel = GetAlignPlatformPosOffset()`；`pre = abs − rel`（X、Y、D 逐项相减）。
     - 驱动平台时实际写给 PLC 的是 `axis(abs) − axis(pre)`；在 XYD 平台上这就等于 `rel`。
     - 成功后 `m_CurPlatformAxisPos = abs`，写日志；开了 `m_bBendDataTransmit` 时做虚拟 Mark 传递（失败回失败）；回 `ReportAlignResultFVAL(TRUE)`。
   - h. 常规：`ExecuteAlign(i)`，算折弯，写记录。`mode==1` 且折弯 OK 时（包括 i==0）立即回 FVAL，结果为折弯结果（4207–4276）。
   - i. **结束分支**（`i≠0 ∧ IsBendingAlignFinished`，4279–4498）：
     - 总结果的取法和 FAAL 相同；写入 `m_apAlignerProcesInfo.bResult`；`SaveAlignResult(结果)`。
     - 补偿相关代码都被宏关掉了。
     - 结果 OK 且开了 `m_bBendDataTransmit` 时做虚拟 Mark 传递；然后回 FVAL 结果。
     - 结果 NG 时报 `eMulAlignNumOver`。
   - j. **移动分支**（4499–4672）：
     - 单步限幅和 FAAL 相同；`bResult=false`；`SaveAlignResult(false)`，CSV 里记为 `Retry`；超行程检查。
     - 绝对位：有轴被限幅时用 `…_ForBendAlign(cp)`，否则用常规绝对位。
     - **i==0 时**：`pre = abs − cp`。注意这里的 `cp` 是 `GetAlignPlatformOffset()` 得到的显示用偏差，不是一次对位里用的 `PosOffset`。
     - 驱动平台，发 `axis(abs)−axis(pre)`；之后 `pre = abs`（4671）。
     - 第 i≥1 轮发出去的是 `abs_i − abs_{i−1}`。因为第 c 步在 `m_nAlignTime>1` 且没开 `m_bAskStagePosEachMove` 时，会直接用 `m_CurPlatformAxisPos = abs_{i−1}` 作当前位置，所以 `abs_i = abs_{i−1} + Δ_i`，发出的相对量就是本轮的 Δ_i。
3. 循环自然结束（MaxTime==0）时回 FVAL 成功。

**OnlineAlignExFVALGetPlatformPos**（3409–3514）的取位优先级：
1. 如果 `¬m_bAskStagePosEachMove ∧ m_bAutoAlign ∧ m_nAlignTime>1`，直接用 `m_CurPlatformAxisPos`（上一轮下发的绝对位），**不通信**。
2. 否则如果开了 `m_bObjectPosSame`：在每次都要问轴位、全自动、且不是第一次时通信读；其余情况复制 `m_vpObjectPlatformAxisPos[0]`。
3. 否则如果开了 `m_bCmdParamAxisPosEanble`：全自动且不是第一次时通信读，其余用指令参数里的轴位。
4. 其余情况通信读。

读取失败时（`m_bObjectSearchTest` 为真才 `ReportObjectSearchResult(FALSE)`）返回 FALSE。成功时对 `GetPosNum()` 个位置（**不对半分**）都写对象平台位，以及 MultiEx 和 Temp 两套缓存（Temp 只在第一次或手动时写）；按开关写日志「对象搜索平台位置」。

**ReportAlignResultFVAL**（4682–4795）：寄存器协议下，补偿和基准相关的写入都被宏关掉了，只用 `PackRePlcAlignResultInfoFVAL(bResult)` 写结果码：`bResult ? 0 : −1`。写入的寄存器位置与 FBPF 相同：带轴位的指令写 TRIGGER 起的 `[触发值, 指令值, 结果]`，否则写 DATA 起的 `[指令值, 结果]` 再置触发位（`CommProtocolXYDFast.cpp:29894`）。然后生成译文。ASCII 协议用 `PackReAlignResultInfoFVAL` 发送。

### 10. 跨工位数据传递

**对象平台坐标**（OnlineObjectPlatformWRInDifferentWS，4797–4945）：
- 日志写到 `D:\VisionASMLog\TransmitObjectPlatformInfoLog_WS{平台号}.txt`。
- 前提：必须是寄存器协议，必须开了 `m_bEnableRWObj`，且传入的 `bRead` 必须等于配置的 `m_nObjMode`；否则返回 FALSE。
- 写模式（`m_nObjMode==0`）：从对位工具取 `GetObjectMarkPlatformPos_Aligned(v)`（对位后的对象 Mark 平台坐标），打包后写出去。
- 读模式（`m_nObjMode==1`）：读 `1+2N` 个字，N 取 `GetPosNum()`，然后 `SetObjectMarkPlatformPos_Aligned(v)`。
- 寄存器布局（`CommProtocolXYDFast.cpp:30019-30110`）：从 `m_nObjAddr` 起依次是 `[N, X1, Y1, X2, Y2, …]`。X 和 Y **都按 `m_nCommXUnitExp` 整数化**：写入时由 `PackPlcParam` 把 `v·10^exp` 转成整数（取整方式见 comm 分片），读出时 `v = 整数/10^exp`；读出时不使用首字 N，但要求返回的字数是 `1+2N` 且为奇数、不少于 3。
- 失败时设置的错误码：打包读失败设 `eCommRecvDataTimeOut`，发送失败设 `eCommRecvDataErr`，解析失败设 `eCommProRegAnalysizeReadDataErr`。

**相机轴位**（OnlineSetAllCamAxisPosInPorcess，4947–5187）：
- 前提：`m_bReadCamAxis` 打开，且相机平台类型是 `eCamPlatformSepX` 或 `eCamPlatformSepXY`，否则返回 FALSE。
- 用 `CommuciateGetCamPlatformAxisAbsPosAll` 一次读 `2·m_nPositionNum` 组 XY：前 N 组是各位置的**小轴**，后 N 组是**大轴**。
- 模式 0（基准，在 FCLB 里调用，`vsXYDVisionAlign.cpp:8754`）：
  - 小轴同时写入标定相机平台位 `SetCalibCamPlatformPos(i)`、对象和目标的相机平台位，以及 Temp、MultiEx 两套缓存。
  - 大轴写入 `SetCalibCamAxisPlatformAxisPos(i−N)`，以及对象和目标的相机轴平台位。
  - 保存对象和目标的位置信息，然后 `GetAllCalibratedInfo → SetCurCalibratedInfo → SaveCalibratedInfoToCurProduct`，重算标定结果并存盘。
- 模式 1（实时）：只写对象和目标的小轴、大轴，并存盘，**不碰标定**。
- 每一步后都会释放 new 出来的轴位对象。

**虚拟 Mark 偏移**（5392–5567）：只有开了 `m_bBendDataTransmit`（XML 键 `BendDataTransmit`）才执行，`m_nTransmitMode`（键 `TransmitMode`）决定方向。
- Send（模式 0）：
  - 要求对位工具处在 FVAL 流程中（`GetFVALProcessAlign()`）。
  - 用 FOBC 拍全部位置的**在线对象 Mark**。
  - `ExecuteVirtualObjectPosBasedOnlineObjectCoordSystem(v)` 算出「虚拟对象点在在线对象坐标系里的偏移」。
  - 写到 `m_nPLCTempBaseRegAddr` 起的 `[N, X1, Y1, …]`，X 按 X 指数、Y 按 Y 指数整数化（`CommProtocolXYDFast.cpp:30112`）。
  - 译文指令名 `VirOffset`。
  - 日志写到 `D:\VisionASMLog\TransmitVirtualMarkOffset_WS{n}.txt`。
- Read（模式 1）：从同一地址读 `1+2N` 个字，**用解析对象坐标的函数** `AnalyzeAswPlcGetObjectPlatformPosFVAL` 来解，所以 X、Y 都按 X 指数；然后 `SetBendInspectObjectVirtualMarkOffset(v)`。
- 调用点：FBPF 检测里只在 `TransmitMode==1` 时调用（读）；FVAL 里在成功路径上无条件调用（模式 0 发，模式 1 读）。

### 11. 对位 CSV（SaveAlignResult，5189–5390）

- 文件：`{m_stUploadData.strSavePath}\AlignResult{平台序号+1}.csv`。文件不存在时先写表头。
- 表头只在「2 个位置且对象目标不分离」时有内容：`DATE,TIME,ID,ALIGN_RESULT,ALIGN_X,ALIGN_Y,ALIGN_Q,Object_XY,Object_D,Target_XY,Target_D,OBC_PLAT_XY1,OBC_PLAT_XY2,TGC_PLAT_XY1,TGC_PLAT_XY2,OBC_IMG_XY1,OBC_IMG_XY2,TGC_IMG_XY1,TGC_IMG_XY2`。UVW 列由 `#if 0` 关掉，替换成空串。
- 每行内容：
  - 日期格式 `YYYY.MM.DD`，时间格式 `HH:MM:SS:mmm`；`m_strProductID`；结果为 `OK` 或 `Retry`。
  - `GetAlignPlatformOffset()` 的 X、Y、D，都用 `%.4lf`。
  - `GetProductBaseAndWeightPosInfo()` 的第 0、1 项：基础点和权重点，各输出 `(x，y),角度`。
  - 2v2 结构下再写：对位工具里对象和目标的平台坐标 `m_ObjectMarkPlatformPos/m_TargetMarkPlatformPos`，以及图像坐标 `m_ObjectSearchResults/m_TargetSearchResults`，每点格式 `(x，y),`。
  - 坐标里的逗号是**全角「，」**，这样一个点在 CSV 里只占一格。
- 写失败时状态栏显示「对位文件存储操作失败」，返回 FALSE。

### 12. CheckAllInfoValidBeforeFlow（2310–2372）

按以下顺序检查，第一项失败就提示并返回 FALSE：
1. `CheckSysParamIsSafe`
2. `CheckProductIsSafe`
3. `CheckAllCameraIsGrabing`
4. 按掩码检查工具：OBJECT → `CheckObjectSearchToolValid`；TARGET → `CheckTargetSearchToolValid`；INSPECT → `CheckInspectSearchToolValid`；CALIB → `CheckCalibrateSearchToolValid`。

## 接口与调用关系

**本范围调用的函数**（大多在 `vsXYDVisionAlign.cpp` / `vsBaseVisionAlign.cpp`）：
- 搜索：`OnSerialCameraAlignerObjectSearchCandidateExFOBC`（`vsXYDVisionAlign.cpp:21729`）、`OnSerialCameraAlignerObjectSearchExFOBJ`（20240）、`OnSerialCameraAlignerTargetSearchCandidateExFTGC`（16275）、`SearchMark`、`SnapSearchImage`、`CameraExposureSetting`、`GetRepoAlnInspectSearchTool`、`GetAlnInspectSearchCandidatePatEnable`、`ExcuteManualSearch`（`vsBaseVisionAlign.cpp:49243`）、`SetPlcManualSearch`。
- 对位计算：`ExecuteAlign`、`IsAlignFinished` / `IsBendingAlignFinished` / `IsAlignSucceed`（`vsBaseVisionAlign.cpp:39332-39383`）、`GetAlignPlatformOffset` / `GetAlignPlatformPosOffset` / `GetAlignProductOffset(XYPD)`、`GetAlignPlatformMovementResults(_ForBendAlign)`、`IsAxisMoveOverRun`（52180）、`AddLastTargetOffsetForAln`（`vsXYDVisionAlign.cpp:63831`）、`BendingAlignProcessInfo`（`vsBaseVisionAlign.cpp:52613`）、`BendingCircleProcessInfo`。
- 对位工具接口：`SetBendAlignProcess`、`SetInnerAlignBench`、`SetFVALProcessAlign/GetFVALProcessAlign`、`SetBendInspectTransmitAlign`、`Get/SetObjectMarkPlatformPos_Aligned`、`ExecuteVirtualObjectPosBasedOnlineObjectCoordSystem`、`SetBendInspectObjectVirtualMarkOffset`、`SetCalibCamPlatformPos`、`SetCalibCamAxisPlatformAxisPos`。
- 通信：`CommuciateGetPlatformAxisAbsPos`、`CommParamGetPlatformAxisAbsPos`、`CommuciateDrivePlatformAxisMove`（`vsXYDVisionAlign.cpp:39959`）、`CommuciateGetCamPlatformAxisAbsPosAll`、`CommunicateGetAlignProcessProductID`、`CommunicateSendWriteRegStr/ReadRegStr`、`SendCommInfo`、`SetVisionPlatformTrigger`、`ReportAlignResultFAAL`、`ReportObjectSearchResult`。
- 协议打包：`CCommProtocolXYDFast::PackRePlcAlignResultInfoFBPF(+BenchAxisPos)`、`PackReAlignResultInfoFBPF`、`PackPlcWriteDrivePlatformMoveToAbsPosBackup`、`PackRePlcAlignResultInfoFVAL`、`PackReAlignResultInfoFVAL`、`PackRePlcObjectPlatformPosFVAL`、`PackPlcGetObjectPlatformPosFVAL`、`AnalyzeAswPlcGetObjectPlatformPosFVAL`、`PackRePlcAlignVirtualMarkOffsetFVAL`、`PackReAlignVirtualMarkOffsetFVAL`、`PackPlcGetVirtualObjectOffsetFVAL`。
- 记录：`VisionInspectBendRecord`、`VisionAlignLogRecord`、`ExeSaveVDBFile`、`SaveCSVToDisk`、`SaveUseTimeStatic`、`SaveObjectPosInfo/SaveTargetPosInfo`、`GetAllCalibratedInfo/SetCurCalibratedInfo/SaveCalibratedInfoToCurProduct`。

**调用本范围的地方**（grep 到的）：
- `OnlineAlignExFBPF_Ex` ← `WorkThread` 的 `case eCmdFBPF`（`vsXYDVisionAlign.cpp:1485`）。
- `OnlineAlignExFVAL` ← `case eCmdAutoAlignFVAL`（`vsXYDVisionAlign.cpp:3558`）。
- `OnlineAlignExFAAL_BendAlign_Ex` ← `OnlineAlignExFAAL_Base`（`vsXYDVisionAlign.cpp:56261`），后者由 FAAL 的 case（3429）调用。
- `OnlineSetAllCamAxisPosInPorcess(0)` ← `OnlineSingleCameraCalibrateFCLB`（`vsXYDVisionAlign.cpp:8754`）；模式 1 ← FVAL（3701）。
- `OnlineObjectPlatformWRInDifferentWS` ← `OnlineAlignExFACOAfterSearch`（`vsXYDVisionAlign.cpp:34083`，用于写）和 FVAL（3690，用于读）。
- `SaveAlignResult` ← FVAL（本文件）；`vsXYDVisionAlign.cpp:33979`（FACOAfterSearch 里的 `SaveAlignResult(true)`）。
- `OnlineAlignVirtualMarkAndOnlineMarkPos` ← FBPF 检测（2107）和 FVAL（3967、4187、4399）。
- `OnlineAlignExFBPF_FoamInspection`（旧版）：只在 `#if 0` 里和注释掉的代码里被引用，**没有实际调用者**。

## 复刻要点

1. **FBPF 参数与结果码**：`P1−1` 是起始模板号，`P1=10`（即 9）表示「从上次成功的模板开始」，其余越界值从 0 开始；`P2` 是模式 1/2/3；`P3−1` 是补偿号；`P4` 只用于显示。结果码：OK→0，检测 NG 或未知→−1，预对位 NG→−2。前置检查失败、轴位读取失败都按**检测 NG（−1）**回报。
2. **FBPF 模式 3 的数据流必须一致**：
   - 检测阶段把组合工具的两个辅助点映射为 `aux[0]`→对象、`aux[1]`→目标。
   - 检测结束后**只还原目标点**；预对位第 0 轮**不重新拍照**，直接用检测得到的对象点对位；第 1 轮起才用 FOBC 重新拍对象。
   - FBPF 开头读到的当前轴位会**同时**覆盖对象和目标两套平台位。
3. **复拍**：固定 100 ms 间隔，最多 `m_nSearchTimes` 次，只重新采图和搜索，不切曝光、不加延时。第一次采图前的延时用的是 `ObjectSearchDelayTime`。
4. **迭代对位的节拍**：共 `Max+1` 轮；第 0 轮一定会移动；从第 1 轮起每轮都是「拍对象 → 计算 → 判结束 → 没结束就移动」。结束判定用 `Finished(i+1)`，`nTimes` 在结束时记为 i。精度判定在 XYD 平台上用**产品偏差** `|Δx|≤Px ∧ |Δy|≤Py ∧ |Δθ|≤Pθ`（取等号算合格）。
5. **折弯精度判定方式** `m_nPrecisionJudgeMode`：0 只看对位精度，并把折弯结果强制为 OK；1 只要折弯 OK 就立即成功，**连第 0 轮也算**，平台不动；2 要求两者都 OK。次数用尽时，模式 1 和 2 的结果由各自的判定取值决定。
6. **压合阈值**的边界：NG 判定用闭区间 `[NGmin, NGmax]`，落在区间外就 NG；OK 判定用**开区间** `(OKmin, OKmax)`，Ly、Ry 都在区间内才算 OK 并跳过对位；介于两者之间的继续对位。**上料判定**用严格小于 `<|Thre|`。
7. **单步限幅**：第 0 轮不限；被限幅的轴取 `±Max`，符号跟随原值（`cp>0` 取 `+Max`，否则取 `−Max`），此时绝对位改用「按限幅后偏差推算」的版本。超行程检查用限幅后的值。
8. **FVAL 下发相对量**：
   - 一次对位：`pre = abs − PosOffset`，实际下发 `axis(abs)−axis(pre)`。
   - 多次对位第 0 轮：`pre = abs − PlatformOffset`。
   - 之后各轮：`pre = 上一轮的 abs`。
   - 下发后 `m_CurPlatformAxisPos = abs`，下一轮的「当前位置」直接取它，不重新读 PLC（除非开了每次都问轴位）。
   - 只有寄存器协议有效；FVAL 结果码只有 0 或 −1。
9. **跨工位寄存器布局**：
   - 对象坐标：`m_nObjAddr` 起的 `[N, X1, Y1, …]`，X、Y 都用 X 单位指数。
   - 虚拟偏移：`m_nPLCTempBaseRegAddr` 起的 `[N, X1, Y1, …]`，写入时 Y 用 Y 指数，读出时却用 X 指数。
   - 两处都要**逐字照搬**，否则和现场 PLC 程序配合不上；如果现场 X、Y 指数相同，这个差异不会暴露。
10. **相机轴**：读 `2N` 组，前 N 组是小轴、后 N 组是大轴。模式 0 要同时更新标定用的相机位并重算标定，模式 1 只更新对象和目标的相机位。
11. **回报顺序**（寄存器协议）：基准相对量（`MOVE_POS_X+8` 起 3 个字）→ 备用绝对位 → 结果字（带轴位指令写 TRIGGER 起 3 个字，否则写 DATA 起 2 个字）→ 不带轴位时置触发位。
12. **CSV**：`AlignResult{n}.csv` 的列名、全角逗号、`%.4lf`、`OK/Retry` 和时间格式都照搬，方便现场继续用原来的统计工具。

## 疑点与缺陷

- **D1（严重）FBPF 的输出指针传不回来**：`OnlineAlignExFBPF_PreAlign` 的 `BenchPlatformXYDAxisPos`、`TargetOffsetPlatformXYDAxisPos` 是按值传的指针（`vsXYDVisionAlign.h` 里的签名，本文件 476–478）。函数里的赋值（650、717、944）对调用者无效，所以 FBPF 回报时这两个指针**永远是 NULL**。后果：一旦「开了目标补偿且要发给 PLC」，`ReportAlignResultFBPF` 里 `PackPlcWriteDrivePlatformMoveToAbsPosBackup(NULL)` 返回 FALSE（2246–2251），**结果字没写，PLC 一直等到超时**。另外，ASCII 回复里的补偿也不会带上。
- **D2** 指针 `BenchPlatformXYDAxisPos` 即使传回来，指向的也是 `vcBaseVisionAlign::m_AlignPlatformMovementAxisPos` 这个成员缓存（`vsBaseVisionAlign.cpp:39394`），之后再调一次 `GetAlignPlatformMovementResults` 就会被覆盖。FAAL 用的是值拷贝，没有这个问题。
- **D3** 旧版 `FoamInspection`（1380–1381）的映射是 `aux[0]`→目标、`aux[1]`→对象，还把对象和目标的平台位**设成全 0**（1383–1391）；新版 `_Ex`（1941–1942）把映射反过来，并注释掉了清零。旧版没有调用者，复刻时以 `_Ex` 为准。
- **D4** FBPF 的 `nExecuteMode` 不是 1/2/3 时，两个阶段都跳过，**直接回 OK**。复刻时建议回 NG，但要不要保持兼容需要和现场确认。
- **D5** 当 `m_nAlignerMaxTime==0` 时，三个流程都在「第 0 轮移动之后」自然退出循环。FBPF 预对位返回 TRUE，FAAL 和 FVAL **回成功**（1126、3402、4676），但对位精度从未验证。
- **D6** FVAL 在 FOBC/FTGC 搜索失败时（3678–3681、3717–3720）直接 `return FALSE`，**不回 PLC**（`m_bObjectSearchTest/m_bTargetSearchTest` 在 FVAL 里没有置位，所以搜索函数自己也不回）；`OnlineAlignExFVALGetPlatformPos` 的失败被忽略（3725）；`OnlineSetAllCamAxisPosInPorcess(1)` 的返回值也没检查。
- **D7** 打开 `m_bFVALOnlineGrab` 会执行 `SetFVALProcessAlign(false)`，使 `_Send` 里的 `GetFVALProcessAlign()` 为假。此时如果又开了 `BendDataTransmit` 且模式为 0，FVAL 成功路径上的虚拟 Mark 传递**一定失败**，回 FVAL 失败。
- **D8** 跨工位寄存器的单位指数前后不一致：对象坐标的 Y 也用 X 指数；虚拟偏移写入时 Y 用 Y 指数，读出时（借用对象坐标的解析函数）用 X 指数。只要 X、Y 指数不同，读写两端就差一个 10 的若干次方倍。
- **D9** FVAL 多次对位第 0 轮用 `GetAlignPlatformOffset()`（不含 `m_bAlignOffsetReverse*` 取反）来推算 `pre`，一次对位却用 `GetAlignPlatformPosOffset()`。开了补偿反向开关时，第 0 轮下发的相对量与真实 Δ 的符号可能不一致。
- **D10** 单步限幅用的是 `abs()`，参数是 double。如果编译器选中了 `int abs(int)`，小数部分会被截掉，限幅就会失效。MSVC 下 `<cmath>` 通常提供 double 重载，但需要确认。另外限幅值取的是 `±m_dBendMaxMove*` 的原值，如果配置成负数，方向会反。
- **D11** FAAL/FVAL 打开压合阈值后，一次对位会再执行一次 `ExecuteAlign(0)`（FAAL 2682 和 2793）。FVAL 已经去掉了前一次（3869–3879），FAAL 还保留着重复计算（当前结果相同，只是多耗时）。
- **D12** `SetBendAlignProcess(TRUE)` 在 PreAlign、FAAL、FVAL 里设了之后**不复位**，可能把「折弯对位」状态带到之后的普通指令里，取决于其他指令是否会重新设置。
- **D13** FoamInspection_Ex：搜索成功但组合工具不是 2 个（比如用的是普通模板工具）时，不做任何折弯计算就返回 OK；圆检测分支 `vbBendCircleSearchTool` 从来没有被填充，是死代码。手动选点用的开关是 `m_bManualAfTarSearchFail`（目标），不是对象或检测专用的开关。
- **D14** 一次对位里折弯检测的结果只写进记录，不影响 FAAL/FBPF 回报的成败；FVAL 一次对位在超行程检查**之前**就写了一行 `SaveAlignResult(true)`，所以超行程失败时 CSV 里仍然是 `OK`。
- **D15** FBPF 开头的取轴位逻辑在 `m_nAlignTime>1` 时会通信读轴位，而 `m_nAlignTime` 是**上一条指令**留下的旧值（FBPF 自己要到对象拍照时才改它）。
- **D16** `OnlineObjectPlatformWRInDifferentWS` 拿 `bool bRead` 和 `int m_nObjMode` 比较，FVAL 传入的就是 `m_nObjMode` 本身，所以「模式一致」这个检查永远通过。当 `m_nObjMode==0` 时，FVAL 第 0 轮执行的是**写**（把旧的对位结果写出去），而不是读，这很可能是配置错误。
- **D17** `SaveAlignResult` 在不是 2v2 的结构下表头为空，每行也没有点位列；`GetProductBaseAndWeightPosInfo().at(0/1)` 没有判断长度，长度不够会抛异常。
- **D18** 魔数与笔误：复拍间隔 100 ms 写死；状态栏文字把 FBPF 写成了「[VBPF]」；「P1=10 ⇒ 用上次成功的模板」这个约定只用于检测候补，没有注释说明。FBPF 里的 `bAlignBench` 在一次对位时**不管有没有开居中基准**都为 TRUE，所以 ASCII 回复总会带 `platOffset`（没开基准时是 0,0,0）。
