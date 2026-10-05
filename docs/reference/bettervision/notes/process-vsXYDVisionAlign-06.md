# process-vsXYDVisionAlign-06 对位主流程（各 PLC 指令执行体）第 6/8 段（行 48499–57308）

> 范围：`VisionASM10/vsXYDVisionAlign.cpp` 第 48499–57308 行，已逐行读完（另为确认语义旁读了少量范围外代码，均注明文件:行号）。下文行号**未注明文件的一律指该文件**。
> 本段主体：FAFO 尾部（目标固定补偿三分支派发）、二维码标定板 图像↔靶标 映射、FINS（产品有无检测，轮询式）、FSPE（按产品切曝光）、FCPI（切工位）、FALP（拾取对位：单结果 / 多结果多扩展）、FSOL / FWEL（焊接对位：视觉自驱平台多次对位 + 图像中心十字基准）、FALG（拍完后一次对位计算并下发）、FAAL_Base 分派、旧版折弯对位 FAAL_BendAlign（本段只到 57308，函数在下一段 57420 结束）。另有大量整段注释的死代码（FOBC 合拍、Check*/OnFailed* 辅助、旧 FALP、FAAO、FABO）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcXYDVisionAlign::OnlineCalTargetFixOffsetFAFO | 48483–48656（本段从 48499） | FAFO：安全检查后按 nType 分派到 目标拍照 / 对象拍照 / 计算目标固定补偿 |
| vcXYDVisionAlign::GetDmCodeImageBoardPos | 48658–48758 | 二维码标定板：目标侧 3×3 网格图像点→靶标坐标；对象侧 靶标坐标→图像点（关联标定对话框用） |
| （注释）vcXYDVisionAlign::OnSerialCameraAlignerTargetAndObjectSearchFOBC | 48760–49693 | 死代码：一次拍照同时搜目标+对象 |
| （注释）vcXYDVisionAlign::CheckCalibratePreparation | 49695–49785 | 死代码：标定前检查（通信、标定工具、相机采集、标定位置号范围） |
| （注释）vcXYDVisionAlign::CheckVisionASMConfig | 49788–49816 | 死代码：配置指针判空 |
| （注释）vcXYDVisionAlign::CheckPlatformInfo | 49818–49846 | 死代码：平台信息判空 |
| （注释）vcXYDVisionAlign::CheckCommuciation | 49848–49873 | 死代码：通信对象判空 |
| （注释）vcXYDVisionAlign::CheckCommuciationValid | 49875–49886 | 死代码：通信有效，否则 eCommToolIsNull |
| （注释）vcXYDVisionAlign::CheckAlignerSearchTool | 49888–49906 | 死代码：对位工具判空 |
| （注释）vcXYDVisionAlign::CheckObjectSearchTool | 49908–49925 | 死代码：对象定位工具有效 |
| （注释）vcXYDVisionAlign::CheckTargetSearchTool | 49927–49944 | 死代码：目标定位工具有效 |
| （注释）vcXYDVisionAlign::CheckInspectSearchTool | 49946–49962 | 死代码：检测工具有效 |
| （注释）vcXYDVisionAlign::OnFailedCameraExposureSetting | 49964–49976 | 死代码：曝光设置失败提示 |
| （注释）vcXYDVisionAlign::OnFailedCommuciateGetPlatformAxisAbsPos | 49978–49991 | 死代码：读轴位置失败提示 |
| （注释）vcXYDVisionAlign::OnFailedGetCalibPlatformAxisMovePos | 49993–50006 | 死代码：取标定移动位置失败提示 |
| （注释）vcXYDVisionAlign::OnFailedCommuciateDrivePlatformAxisMove | 50008–50020 | 死代码：驱动平台到位失败提示 |
| （注释）vcXYDVisionAlign::OnFailedSnapSearchImage | 50022–50035 | 死代码：采图失败提示 |
| （注释）vcXYDVisionAlign::OnFailedCalibSearch | 50037–50049 | 死代码：标定搜索失败提示 |
| （注释）vcXYDVisionAlign::OnFailedCommuciateGetCamPlatformAxisAbsPos | 50051–50061 | 死代码：读相机平台轴位失败提示 |
| （注释）vcXYDVisionAlign::OnFailedCommuciateDriveCamPlatformAxisMove | 50063–50074 | 死代码：驱动相机平台失败提示 |
| （注释）vcXYDVisionAlign::OnFailedSetSameCalibrateInfo | 50076–50087 | 死代码：复制标定信息失败提示 |
| vcXYDVisionAlign::OnlineProductInspectFINS | 50089–50173 | FINS 入口：位置号只接受 0..3 |
| vcXYDVisionAlign::OnSingleCameraProductInspectExFINS | 50175–50509 | FINS 主体：100 ms 轮询实时图像搜索，直到找到或超时 |
| vcXYDVisionAlign::OnlineSetProductExposureFSPE | 50512–50601 | FSPE 入口：位置码（单/全部/半边/位掩码）解码 |
| vcXYDVisionAlign::OnSerialCameraSetProductExposureExFSPE | 50604–50758 | FSPE 主体：参数校验后调 CameraExposureSetting |
| vcXYDVisionAlign::OnlineSetPCBPrecisionFCPI | 50760–50874 | FCPI（名不副实，实为"切换工位"）：PostMessage WM_CHANGEPLATFORM |
| vcXYDVisionAlign::OnlineAlignPickExFALP | 50876–50895 | FALP 分派：多结果/多扩展且单相机→Mul 版，否则单结果版 |
| vcXYDVisionAlign::OnlineAlignExFALP(int,int) | 50897–51275 | FALP 单结果拾取对位：相对拾取基准位的偏差、末颗判定 |
| （注释）vcXYDVisionAlign::OnlineAlignExFALP(int) | 51277–51591 | 死代码：旧版 FALP（无相对偏差） |
| vcXYDVisionAlign::OnlineAlignExFSOL | 51595–52849 | FSOL 焊接对位：视觉驱动平台多次对位，结束时用图像中心十字求基准偏差 |
| vcXYDVisionAlign::OnlineAlignExFWEL | 52854–54519 | FWEL 焊接对位：同 FSOL，另加"角度基准"（图像中心线与 Mark 连线夹角） |
| （注释）vcXYDVisionAlign::OnlineAlignExFAAO | 54536–54787 | 死代码：对象拍照后直接对位 |
| （注释）vcXYDVisionAlign::OnlineAlignExFABO | 54789–55120 | 死代码：对象相对图像中心十字对位 |
| vcXYDVisionAlign::OnlineAlignExFALG | 55122–55649 | FALG：用已缓存的对象/目标结果一次对位，回报绝对轴位，随后清拍照状态 |
| vcXYDVisionAlign::OnlineMulAlignPickExFALP | 55651–56212 | FALP 多结果：同图多个产品逐个对位，可跨多扩展，空盘检测 |
| vcXYDVisionAlign::OnlineAlignExFAAL_Base | 56214–56269 | FAAL 分派：启用折弯检测→FAAL_BendAlign_Ex，否则 OnlineAlignExFAAL |
| vcXYDVisionAlign::OnlineAlignExFAAL_BendAlign | 56271–57420（本段到 57308） | 旧版折弯对位（**已无调用者**）：拍对象→上料判定→压合判定→一次/多次对位 |

本段无宏、无全局表、无结构体定义。条件编译只有一处 `#if NDEBUG`（56308–56318，Release 才检查相机采集）。行 54525–54534 是一段说明"对位 8 步"的注释（收指令→定位对象→算运动量→驱动平台→等到位→复检精度→不达标重复 3–7→达标或超次数回报）。

## 工作原理

### 1. 各指令共用骨架（本段反复出现）

1. 状态栏清空（如 50177–50180）。
2. 安全检查链，任一失败立即 `Report…(FALSE)` + `SetErrCodeProc` + `ShowErrInfo` 返回：`CheckSysParamIsSafe`（平台参数）→ `CheckProductIsSafe`（当前产品）→ `CheckAllCameraIsGrabing`（全相机在采集）→ `CheckObjectSearchToolValid`（对象定位工具）。不同指令顺序略不同（FALG 为 SysParam→ObjTool→AllCam→Product，55242–55280）。
3. 设补偿量索引：同时写 产品参数 和 对位工具内的产品参数副本，FALP/FALG/MulFALP/FAAL 在 `m_csAlignerOffset` 临界区内写（50960–50964、55286–55295），**FSOL/FWEL 不加锁**（51756–51759、53011–53014）；随后 `PostMessageUpdateAlignOffsetInfo`。
4. 失败回报所带的轴位：FALP/FALG 在入口先取一次 `GetAlignPlatformMovementResults()`（50913、55240），即**上一次对位结果**，失败时把它写回 PLC。`GetAlignPlatformMovementResults` 返回的是基类成员副本 `m_AlignPlatformMovementAxisPos` 的指针，每次调用都会被刷新（vsBaseVisionAlign.cpp:39386–39396）；而 `GetAdjustAlignPlatformMovementResults` 直接返回对位工具内部指针（vsBaseVisionAlign.cpp:39411–39419）。
5. 超限判定 `IsAxisMoveOverRun(cp)`：默认模式下 cp 的 X/Y/D 任一 > 上限 或 < 下限 即超限（上下限分开配置，`m_dAxisMoveMaxX/Y/D` 与 `…_LowerLimit`）；`m_nMoveLimitJudgeMode==1` 时改为 UVWR 换算判定（vsBaseVisionAlign.cpp:52180–52207）。注意判的是**有符号值**，不是绝对值。

### 2. FAFO 尾部：目标固定补偿派发（48499–48656）

- PLC 参数（派发处 4986–4988、5059）：P1=nType，P2=位置（传入时 −1），P3=补偿序号（−1），P4=扩展号（启用多标定扩展时 nExProductIndex=P4−1）。
- 有效检查：SysParam、Product、AllCam（48558–48586）；当前产品指针为空 → `eProductDataIsNull`（48604）。
- nType=0 目标：若内部位置==11（即 PLC P2=12）则位置列表 = 后半 `[N/2, N)`，否则**空列表**，调 `TargetSearchForTarFixOffset`（47546，前一段）（48615–48627）。
- nType=1 对象：P2=12 → 前半 `[0, N/2)`，调 `ObjectSearchForTarFixOffset`（47936）（48631–48643）。
- nType=2 计算：`CaculateTarFixOffset(nCommIndex, nOffsetIndex)`（48323）（48646–48649）。
- 其他 nType：返回 FALSE 且**不回报**（48655）。nExProductIndex 形参未使用（`SetAlignExProductIndex` 已注释，48491）。

### 3. 二维码标定板 图像↔靶标 映射 GetDmCodeImageBoardPos（48658–48758）

供 `DlgCalibTargetEx.cpp:2148/2157`（关联标定对话框）调用，nIndex=位置号。

- 前提：`m_vDmCodeCalibTool[nIndex].IsSearchValid()`，否则直接 FALSE（无错误码）。
- **目标端 nType=0**：取该位置输入图宽 W、高 H，构造 3×3 网格图像点
  $p_{ij}=(\tfrac{W}{4}(1+j),\ \tfrac{H}{4}(1+i)),\ i,j\in\{0,1,2\}$，按 `i*3+j` 写进 imagePos（共 `GUANLIANBOARDNUM=9` 个，vsVisionAlignDef.h:48）（48679–48689）。再取二维码工具识别到的角点图像坐标与其标签（靶标）坐标，调 `m_pAlignerTool->ConvertSrcPosToDstPos(角点图像, 角点靶标, 网格图像, 输出靶标)`（48692）——用角点对拟合 图像→靶标 映射再作用于网格点；失败 `eCalibImageToBoardErr`。结果写入 boardPos（48705–48711）。
- **对象端 nType=1**：输入 boardPos（通常就是目标端算出的 9 个靶标点），反向 `ConvertSrcPosToDstPos(角点靶标, 角点图像, 靶标点, 输出图像)`（48737），失败 `eCalibDmcodeToPlatErr`；结果写入 imagePos（48749–48755）。
- 意义：目标相机和对象相机同时看同一块二维码板时，用"同一组靶标点"在两相机里的图像坐标建立关联（关联标定），无需物理特征点重合。

### 4. FINS 产品有无检测（50089–50509）

- PLC：P1=nMarkType（1=对象相机，0=目标相机），P2=位置（1 起，派发处 −1），候选固定 0（4650–4659）。
- 入口 50118：内部位置仅接受 0..3，否则 `eCmdParamIsError` 且**不回报 PLC**（50124–50128）。
- 主体检查：SysParam、Product、AllCam、ObjTool、位置 ∈ `[0, GetPosNum())`（50181–50231）。
- 隐藏该位置对象、目标两类图形（50262–50263）。
- 超时取自产品参数：对象用 `GetObjectSearchDelayTime()`，目标用 `GetSearchDelayTime()`（50269–50270）——这里"延时"被当作**轮询超时**（ms）用。
- 轮询状态机（对象 50283–50390，目标 50395–50504 完全对称）：
  1. `m_bStopNow` → 回报失败 `eACFInspectError`；
  2. `Sleep(100)`；
  3. 临界区内把**实时采集图** `m_vImageInput[pos]` 拷到 `m_vImageSearch[pos]`（不触发拍照，依赖相机连续采集）；
  4. `ExecuteAlnObjectSearch(pos, 0)` / `ExecuteAlnTargetSearch(pos, 0)`（候选模板 0）；
  5. 成功：写 `m_vbSearchSucceed`、`m_vSeachResults`、成功模板号=0、对应 MarkImagePos，显示，回报 TRUE 返回；
  6. 失败：MarkImagePos 置 (0,0,0) 无效，状态栏"检测中"；若 `m_tTimer` 已过超时 → 回报 FALSE `eACFInspectError`。
- 时序：首次搜索在指令到达 ≥100 ms 后；最坏耗时 ≈ 超时 + 一次搜索。nMarkType 非 0/1 时走到 50507 直接返回 TRUE **且不回报**。

### 5. FSPE 按产品切曝光（50512–50758）

- PLC：P1=类型（1 对象曝光、0 目标曝光），P2=位置码（−1 后传入），P3=候选号（−1 后传入）（4734–4745）。
- 位置码解码（内部值 = P2−1）（50537–50598）：

| 内部值 | PLC P2 | 位置列表 |
|---|---|---|
| 0..3 | 1..4 | 单个位置 |
| 4 | 5 | 全部 `[0, N)` |
| 19 | 20 | 类型 0（目标）→ `[N/2, N)`；类型 1（对象）→ `[0, N/2)` |
| ≥256 | ≥257 | 掩码 m = 内部值 − 255 = P2 − 256，第 i 位为 1 则含位置 i（i<N） |
| 其他 | — | 返回 FALSE，**不回报** |

- 主体校验（50612–50685）：全相机采集；类型 ∈{0,1} 否则 `IDS_WARNING_P1_TYPE_PARAM_ERROR`；候选 ∈ `[0, min(OBJECTCANDIDATENUM, TARGETCANDIDATENUM))` = `[0,5)`（vsAlignToolDef.h:24–25）否则 P3 错误；位置数 ∈ `[1, N]`；相机数 >0。全部 `eCmdParamIsError`。
- 每个位置的曝光类型：目标 `eTargetSearchCameraExposure`，对象 `eObjectSearchCameraExposure`（50710–50724），调 `CameraExposureSetting(vnPos, vType, nCand)`（vsBaseVisionAlign.cpp:40151）。成功回报 TRUE，失败 `IDS_SB_CAMERA_SET_EXPOSURE_FAILED`。50754 的耗时统计在两条 return 之后，**永远执行不到**。

### 6. FCPI 切工位（50760–50874）

- 派发处注释为"切换工位号 FPCI"，枚举 `eCmdChangePlatformIndex`，P1 原样传入（不减 1）（5211–5222）。
- 检查 SysParam、Product、ObjTool；`nIndex > 系统工位数` → `eCmdParamIsError`（50797–50815）。
- `switch`：0..4（case 0 的 break 被注释，贯穿到 1..4）→ `PostMessage(主窗, WM_CHANGEPLATFORM, nIndex, 0)`，`Sleep(500)`，判成功（50820–50836）。负数或 >4 → 失败回报。
- 回报 TRUE 只代表消息已投递并等了 500 ms，不确认切换是否真正完成。

### 7. FALP 拾取对位

#### 7.1 分派（50876–50895）
`(选项 m_bSendMulAlignResult || m_nPickMutiExMode != 0) && 相机数==1` → `OnlineMulAlignPickExFALP`，否则 `OnlineAlignExFALP`；本函数总返回 TRUE。`m_nPickMutiExMode` 由派发处取 FALP 的 P2（4104–4128 有完整说明：0 关；1–99 只切扩展号；1xx 每扩展最多 xx 个结果，数据前移；2xx 同上但缺位补 0；100/200 时 xx 取扩展数，即 4283–4285 加上 `扩展数`；300 每扩展取 1 个结果）。

#### 7.2 单结果 OnlineAlignExFALP（50897–51275）
1. 检查链（失败回报带上一结果轴位）；设补偿序号（加锁）。
2. 要求对象轴位槽 `m_vpObjectPlatformAxisPos.size()==2`，否则 `ePlatformPosNumError`（50968–50976）。即 FALP 只支持两位置平台。
3. 拍照方式一致性（选项 `m_bPickMoveSearchMark`）：
   - 未勾选（大视野、相机固定拍照）且两位置轴位**不同** → `ePlatformDifferent`（50984–50993）；
   - 勾选（拾取移动到两处拍照）且两位置轴位**相同** → `ePlatformSame`（50997–51006）。
4. 两位置轴位相同（固定相机）时在 FALP **内部重新搜对象**：多标记模式（Mode1/Mode2）只搜位置 0 并 `CheckObjectDistance`，否则搜全部位置，均调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(nCommIndex, 位置, 0)`（51008–51044）。移动拍照模式依赖之前 FOBC/FOBJ 留下的 `m_bObjectMarkSearchSucceed`。
5. 对象未成功：若 `m_bOmitRePickObjectEnable`（忽略拾取失败）则清空 `m_vObjectSearchedSeachResults`；回报 FALSE `eSearchToolSearchFailed`（51046–51061）。
6. 分区域补偿（产品 `AlignOffsetByArea.m_bEnable`）：中点 $m=\tfrac12(P_0+P_1)$（对象两 Mark 图像坐标），由 GUI 区域表查补偿序号并重设（51072–51088）。
7. `ExecuteAlign()`，失败 `IDS_SB_EXCUTE_ALIGN_CALCULATE_FAILED`（51090–51098）。
8. 拾取基准位：取对象 Mark0 角度 θ，`a = |Norm(θ)|`（Norm 归一到 [0,360)，svAngle.h:92），按 a 选象限 k：a≤45→0；45<a≤135→1；135<a≤225→2；225<a<315→3；其余→0（51103–51124）。基准轴位 = 产品 `BenchTargetMarkPickInfo->GetPickPlatformPos(N × 扩展号, k)`（51127–51128）。
9. 相对偏差 $\Delta = P_{move} - P_{bench}$（X、Y、D 分量各减），写主界面过程信息（次数 1、Δ、耗时）（51133–51148）。
10. `IsAxisMoveOverRun(Δ)`——**用相对基准位的偏差判超限**；超限时重取结果，若 `m_bPickAlignRelativeOffset` 则回报值也换成相对量，回报 FALSE（51150–51166）。
11. 记录精度/时间到 `m_strAlignProcessData`（51174–51207）。
12. 回报（51212–51269）：最终值 = `GetAlignPlatformMovementResults()`；勾 `m_bPickAlignRelativeOffset` 则换成相对基准位的差值。若勾 `m_bLastPickSetting` 且所有位置的 `m_vnObjectSearchResultNumber[i]==1`（每个位置都只剩 1 个产品；空数组算否）→ `ReportAlignResultNumberFALP(…, 1)`（"末颗"标志），并按需清 `m_vObjectSearchedSeachResults`；否则 `ReportAlignResultFALP(…, TRUE)`。

#### 7.3 多结果 OnlineMulAlignPickExFALP（55651–56212）
1. 检查链（失败回报空二维数组）；设补偿序号。
2. 必须 两位置轴位相同（固定相机）——注释 55850–55852 说明固定相机/随轴一次拍照模式不会先发 FOBC，故 FALP 内部必须拍；且**不能**用 `m_bObjectMarkSearchSucceed` 判断（InitAlignTool 会把它置真）。多标记模式→`FOBC(nComm, {0}, 0)`；非多标记或轴位不同 → `ePlatformDifferent`（55848–55886）。
3. 搜索失败 → **空盘检测**：位置 0 用检测模板 0..4 做 `SearchMark(eInspectSearch)`，命中则 `ReportAlignResultNumberFALP(…, 零轴位, 2)`（2=无产品）`IDS_WARNING_NO_PRODUCT_TO_PICK`；否则回报 FALSE（55890–55933）。
4. 取位置 0 成功模板的全部结果 `GetAlnObjectSearchResults(0, pat)` 与数量 nSearchNum（55947–55949）。
5. 扩展循环：nExNum = 1（模式 0）或 `m_nMultiCalibExtensionMaxNum+1`；nMaxResultNum = 1000 或 `模式 % 100`（55955–55961）。每个扩展先 `SetAlignExProductIndex(ex)`。
6. 结果循环 i < min(nSearchNum, `EXTRA_GRAPHICS_NUM_POS`=25)（vsBaseVisionAlign.h:129）：模式 300 只取 i==ex；1xx/2xx 跳过 i≥xx。
   - CH0 = 第 i 个结果 (x,y,θ)；
   - CH1：Mode1 取该结果辅助点 0；Mode2 构造虚拟点 $CH1 = CH0 + 100\,(\cos\theta,\ \sin\theta)$，θ 单位度，长度 100 像素；其他模式 → `eMultiMarkModeEnable`（55985–56020）。
   - 写入对象 Mark 0/1（成功标志用 `m_vbSearchSucceed[0]`），`CheckObjectDistance`，分区域补偿（中点入 `vvAreaPoint`），`ExecuteAlign(i)`（把结果序号作为对位序号传给对位库），之后把 `m_bObjectMarkSearchSucceed=FALSE`（消费掉本次搜索）；`IsAxisMoveOverRun(GetAlignPlatformOffset())` 任一超限则整条指令失败；否则把绝对轴位压入本扩展结果（56023–56181）。
7. 模式 300：把每个扩展的唯一结果依次并到第 0 个扩展列表，遇到不是恰好 1 个结果的扩展即停，最后只保留第 0 个列表（56185–56202）。
8. `ReportMulAlignPosResultFALP(nComm, vv, TRUE)`（46114，数据布局见 4104–4128）。循环结束后扩展号**不恢复**（停在最后一个）。

### 8. FSOL / FWEL 焊接对位（视觉自驱平台的闭环）

PLC：P1=补偿序号（−1），P2=起始候选模板（−1）；派发处置 `m_bAutoAlign=TRUE`（4446–4510）。参数全来自产品 `GetWeldInfo()`：

| 字段 | 含义 |
|---|---|
| `m_bEnableWeld` | 焊接功能开关；与系统选项 `m_bShowFWEL` 同时为真才执行，否则 `eWELEnable` |
| `m_nWeldTargetSearchTimes` | 目标搜索次数：0=每轮都搜；1=只第 1 轮搜；2=不搜（要求之前 `m_bTargetMarkSearchSucceed` 为真，否则 `eTargetSearchErr`） |
| `m_nWeldSearchBench` | XY 基准：0=对象相对图像中心；1=目标相对图像中心；2=无基准（偏差 0） |
| `m_nWeldAngleBench` | 角度基准（仅 FWEL 用）：0=对象连线；1=目标连线；2=无 |
| `m_WeldMovementRatio` (X,Y,D) | 平台运动量缩放（FSOL 用 XYD，FWEL 只用 XY） |
| `m_WeldAmmendMovementRatio` (X,Y) | 基准偏差缩放 |

#### 8.1 循环骨架（FSOL 51841–52657；FWEL 53213–54342）
`for i = 0 … m_nAlignerMaxTime`（含上界，共 max+1 轮）：`m_nAlignTime=i+1` → 按搜索次数做目标搜索 `OnSerialCameraAlignerTargetSearchCandidateExFTGC(全部位置, 起始模板, nComm)`（16275）→ 对象搜索 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(nComm, 全部位置, 起始模板)`（21729）→ `ExecuteAlign(i)`。

- **一次对位**（系统选项 `m_bAlignOneTime`）：超限判 `GetAlignPlatformOffset()`；取绝对轴位，比例≠1 时换 `GetAdjustAlignPlatformMovementResults`；`CommuciateDrivePlatformAxisMove(nComm, 轴位)`（39959，视觉写目标轴位并等待 PLC 到位）；成功后 `m_CurPlatformAxisPos=轴位`、更新界面与日志 → 求基准偏差（8.2）→ 回报成功并返回（FSOL 51936–52230；FWEL 53322–53734）。
- **多次对位**：`IsAlignFinished(i+1)`（转发对位库，vsBaseVisionAlign.cpp:39364）为真 → 更新界面；`IsAlignSucceed()` 为真 → 求基准偏差并回报成功；否则回报失败；返回（FSOL 52237–52534；FWEL 53739–54203）。为假 → 超限检查 → 按比例取轴位 → 驱动平台 → 记日志 → 下一轮（FSOL 52535–52655；FWEL 54204–54340）。
- 循环自然结束（理论上不该发生）后仍会再求一次基准偏差并**回报成功**（FSOL 52660–52847；FWEL 54345–54517）。

#### 8.2 图像中心十字基准偏差（两指令相同）
- 基准 0（对象）：再搜一次对象 → `IsObjectMarksZeroAngle()`（两 Mark 连线是否接近水平，31527）→ `SetDefaultCrossBenchTargetSearchMarkPos(TRUE, 是否水平)`（31437，用图像中心十字生成虚拟目标）→ 对位工具目标 = 十字基准，`SetInnerAlignBench(TRUE)` → `ExecuteAlign` → 偏差 = `GetAlignPlatformOffset()` → 关内部基准并把对象、目标还原为实时数据（52056–52130）。
- 基准 1（目标）：再搜一次目标 → `IsTargetMarksZeroAngle()` → 十字作目标，**把目标数据当对象**送进对位工具，求"目标相对图像中心"的偏差（52132–52218）。
- 基准 2：偏差 (0,0,0)。
- 缩放：$\Delta X' = \Delta X\cdot r_x^{amend}$，$\Delta Y' = \Delta Y\cdot r_y^{amend}$；角度：FSOL 保留 ΔD，FWEL 一次对位分支保留 ΔD、多次对位分支与循环后分支**强制 0**（54091、54176、54417、54502）。
- 回报 `ReportAlignResultFSOL/FWEL(nComm, TRUE, TRUE, ΔX',ΔY',ΔD)`（bAlignBench=TRUE）。

#### 8.3 FWEL 的角度基准（53357–53468、53759–53909）
仅当 `位置数==2 && 相机数==1` 才计算：
1. Mark0、Mark1（对象或目标）连线 L，其方向角 $\varphi = \mathrm{SignedNormMod180}(L)$ ∈ [−90°, 90°)（svAngle.h:96）。
2. 图像中心线 C 过 $(W/2, H/2)$（位置 0 显示窗口图像尺寸），方向 $|\varphi|\le45°$ 取 0°，否则 90°。
3. $\delta = \mathrm{SignedNormMod180}(\angle(C, L))$ 转度（`sfAngleLine2Line`）；D 轴方向 `m_nPlatformDCoordType==eDirectNegative` 时 δ 取反。
4. 一次对位分支：目标 D = 对象位置 0 的轴角 + δ（X、Y 用对位结果×比例）。角度基准=2：D = 对象位置 0 轴角。
5. 多次对位"已完成"分支：首轮（自动且第 1 次或手动）X、Y = 对象位置 0 的轴位、D = 其轴角 + δ；非首轮 X、Y、D 取 `m_CurPlatformAxisPos`，D 再 + δ。即最后一步**只转角不平移**。
6. **只有角度基准为 0/1 时才驱动平台并回报**（53471、53914）；角度基准=2 的一次对位分支不驱动、不回报，直接落到后面的多次对位逻辑。
7. 多次对位"未完成"分支：中间各步 D 固定为当前角（首轮取对象位置 0 轴角，否则 `m_CurPlatformAxisPos.D`），即中间只平移（54242–54250，注释"FPC多次对位时角度为当前轴角度"）。

### 9. FALG 一次对位并下发（55122–55649）

1. `SetAlignExProductIndex(扩展号)`，`SetObjectInfoToAlignTool_MultiEx()` / `SetTargetInfoToAlignTool_MultiEx()`（vsBaseVisionAlign.cpp:38101）把缓存的图像坐标与轴位灌入对位工具（55134–55136）。
2. 重新判定成功标志（55139–55216）：启用位置虚拟模式时只检查实拍位置——对象模式 0→{0,1}，1→{2,3}，2→{0,2}，3→{1,3}；目标模式 0→{4,5}，1→{6,7}，2→{4,6}，3→{5,7}；否则检查全部位置（`IsAllMarkImagePosOK`）。
3. 多目标（`m_bEnableMutiTarget`）：用第 `m_nMutiTargetCurIndex` 组目标结果与轴位覆盖当前目标（55222–55237）。
4. 检查链；三个序号（补偿、基准补偿、目标固定补偿）加锁写入（55286–55297）。
5. 异机目标信息（`m_nTarInfoCommModeInDiffPC`，55301–55398）：
   - 1：经 PLC 读目标**平台坐标**+轴位 `CommuciateGetTargetPlatformPos`（41548），`SetIsReadTargetPlatformPos(TRUE)`；位置号须在 `[N/2, N)`，否则 `eGetTargetMarkPlatformPosIndexErr`；全部目标平台位置标 OK 后写入对位工具。
   - 2：经 PLC 读目标**图像坐标**+轴位 `CommuciateGetTargetImagePos`（41340），越界 `eCmdParamIsError`。
   - 0：本机目标，要求 `m_bTargetMarkSearchSucceed`，否则 `eTargetSearchErr`。
6. 要求对象成功（`eObjectSearchErr`），依次 `CheckObjectDistance`、`CheckTargetDistance`、`CheckTargetAngle`、`CheckObjectAngle_TwoPosition`（后两者报同一条"目标角度超限"）（55400–55449）。
7. 分区域补偿：搜索类型 0 用对象中点、1 用目标中点，仅"非分离相机且 N==2"时查表；**把补偿序号与基准补偿序号都设成查到的值**（55452–55482）。条件不满足时 ptMid 为默认值仍会送 GUI。
8. 若选项 `m_bEnableAlignBenchCenter`：先以图像中心十字为目标对位一次，记下其绝对轴位 benchPos 与 `GetAlignPlatformPosOffset()` 偏差，再还原（55491–55527）。
9. 正式 `ExecuteAlign()`（55529）。
10. 目标补偿（`GetEnableAlnTargetOffset`）：$(d_x, d_y)$ = 产品 `AlnTargetOffsetX/Y`，X/Y 轴方向为 `eDirectNegative` 时取反，加到产品偏差和平台偏差（界面显示与超限判定用）（55553–55579）。
11. 超限判定 → 失败回报最新轴位（55589–55597）；日志；
12. 回报：绝对轴位，目标补偿启用时先 `AddLastTargetOffsetForAln`（63831）；`ReportAlignResultFALG(nComm, 轴位, TRUE, 基准偏差, &基准轴位)`（55628–55633）。
13. **清拍照状态**：系统选项未勾 `m_bBenchObject` 时把对象 Mark 全部置无效并 `SaveObjectPosInfo`；未勾 `m_bBenchTarget` 时同样处理目标（55636–55646）。目的：防止下一次没重拍就用旧 Mark 对位。

### 10. FAAL 分派与旧版折弯对位

- `OnlineAlignExFAAL_Base`（56214–56269）：只做 Product 检查；产品 `BendInfo.m_bBendAlignInspect` 为真 → `OnlineAlignExFAAL_BendAlign_Ex`（vsXYDVisionAlign_Ex.cpp:2375，20251009 新流程），否则 `OnlineAlignExFAAL`（57424，下一段）。
- `OnlineAlignExFAAL_BendAlign`（56271 起）**已无调用者**（56260 的调用被注释），但仍参与编译。流程摘要：
  1. 检查链（相机采集检查只在 Release 编译，56308）；对齐参数为空 `eAlignParamIsNull`；灌入扩展数据与多目标；三序号；`SetIsReadTargetPlatformPos(FALSE)`；要求目标成功；`m_bBendAlignInspect` 为假 → `eBendAlignInspectEnable` 但**不回报**（56470–56476）；`SetBendAlignProcess(TRUE)`。
  2. 每轮：分离相机时把对象数组上半填默认值、拍前半位置，否则拍全部位置，均 `OnSerialCameraAlignerObjectSearchExFOBJ`（20240）（56502–56540）。
  3. 首轮且 `m_bEnableAlignBenchCenter`：十字基准对位，记 `cpBenchOffset=GetAlignPlatformOffset()` 与基准轴位（注意 FALG 用的是 `GetAlignPlatformPosOffset`）（56545–56581）。
  4. 首轮且 `m_bBendLoadThre`（上料判定）：十字作目标，过程信息清零，`BendingAlignProcessInfo`（vsBaseVisionAlign.cpp:52613）算出左右偏差后仅保留中心 Lx/Ly/Rx/Ry；判 $L_x<|T_x|$、$L_y<|T_y|$、$R_x<|T_x|$、$R_y<|T_y|$（T=`m_scBendLoadThre`），任一不满足回报失败，错误码依次 `eLx_Error/eLy_Error/eRx_Error/eRy_Error`（56586–56670）。
  5. 首轮且 `m_bBendPressPara`（压合判定）：对位计算；精度判定方式 1/2 时 `BendingAlignProcessInfo`；超限判定；左/右 Y 距离 `m_dLy/m_dRy` 超出 `[NGYmin, NGYmax]` → 失败 `eLeftDistance_Error/eRightDistance_Error`；两者都在开区间 `(OKYmin, OKYmax)` → 回报**成功**直接结束（不移动）；介于 OK 与 NG 之间则继续常规对位（56677–56777）。
  6. 首轮且一次对位：算偏差（目标补偿直接加 X/Y，**不按轴方向取反**，与 FALG 不同）；超限判定；目标补偿启用但不发 PLC 时先 `AddLastTargetOffsetForAln` 再驱动平台；XYPD 平台（XY+独立 D）更新当前轴位时 D 不累加，取对象最后一个拍照位置的轴角（分离相机取 `size/2-1`），`m_bShowSepTargetPos` 时 `UpdateTargetPosAfterRoate`；回报成功（发 PLC 模式附带目标补偿后轴位作第 6 参）（56781–56966）。
  7. 常规：`ExecuteAlign(i)`；`i!=0 && IsAlignFinished(i+1)` 才可能结束（首轮必移动一次）；结束时次数记为 i（不是 i+1），XYPD 用 `GetAlignProductOffsetXYPD`；对位成功且目标补偿不发 PLC → 补偿后再驱动一次；最终回报 = 对位成功 && 折弯检测通过（但"发 PLC"分支回报只看对位成功）（56969–57221）；未结束 → 记录、超限、驱动平台、更新当前轴位（57223–，延续到下一段）。

## 接口与调用关系

**谁调用本段**（vsXYDVisionAlign.cpp 通信线程派发 switch）：FALG 3303、FAAL_Base 3429、OnlineAlignPickExFALP 4291、FWEL 4473、FSOL 4510、FINS 4659、FSPE 4745、FAFO 5059、FCPI 5222；`OnlineMulAlignPickExFALP` 仅由 50887 调用；`GetDmCodeImageBoardPos` 由 DlgCalibTargetEx.cpp:2148/2157 调用；`OnlineAlignExFAAL_BendAlign` 无调用者。

**本段调用**（主要）：
- 搜索：`OnSerialCameraAlignerObjectSearchCandidateExFOBC`（21729）、`OnSerialCameraAlignerTargetSearchCandidateExFTGC`（16275）、`OnSerialCameraAlignerObjectSearchExFOBJ`（20240）、`ExecuteAlnObjectSearch/ExecuteAlnTargetSearch`、`SearchMark`、`TargetSearchForTarFixOffset`（47546）、`ObjectSearchForTarFixOffset`（47936）、`CaculateTarFixOffset`（48323）。
- 对位库（经基类转发）：`ExecuteAlign`（vsBaseVisionAlign.cpp:38580）、`IsAlignFinished`/`IsAlignSucceed`（39364/39375）、`GetAlignPlatformMovementResults`（39386）、`GetAdjustAlignPlatformMovementResults`（39411）、`GetAlignPlatformOffset`、`GetAlignPlatformPosOffset`、`GetAlignProductOffset`、`m_pAlignerTool->SetInnerAlignBench / SetTarget…/SetObject… / ConvertSrcPosToDstPos / SetIsReadTargetPlatformPos / SetBendAlignProcess`。
- 十字基准：`SetDefaultCrossBenchTargetSearchMarkPos`（31437）、`IsObjectMarksZeroAngle`（31527）、`IsTargetMarksZeroAngle`（31564）、`SetDefaultObjectSearchMarkPos`（31602）。
- 检查：`CheckObjectDistance`（vsXYDVisionAlignCheck.cpp:2338）、`CheckTargetAngle`（4631）、`CheckObjectAngle_TwoPosition`（6504）、`IsAxisMoveOverRun`（vsBaseVisionAlign.cpp:52180）。
- 通信：`CommuciateDrivePlatformAxisMove`（39959）、`CommuciateGetTargetPlatformPos`（41548）、`CommuciateGetTargetImagePos`（41340）、`AddLastTargetOffsetForAln`（63831）。
- 回报：`ReportCalTargetFixOffsetFAFO`（44817）、`ReportProductInspectFINS`（44533）、`ReportSetProductExposureFSPE`（43882）、`ReportPCBPrecisionFCPI`（44194）、`ReportAlignResultFALP`（46314）、`ReportAlignResultNumberFALP`（46241）、`ReportMulAlignPosResultFALP`（46114）、`ReportAlignResultFSOL`（44067）、`ReportAlignResultFWEL`（43993）、`ReportAlignResultFALG`（45992）、`ReportAlignResultFAAL`（45590）。PLC 寄存器协议下均为"先写轴位寄存器→再写结果寄存器→置视觉触发位"三段式（如 44083–44114）。
- 其他：`CameraExposureSetting`（vsBaseVisionAlign.cpp:40151）、`BendingAlignProcessInfo`（52613）、`VisionInspectBendRecord`（53116）、`SaveObjectPosInfo/SaveTargetPosInfo`、`m_cVisionAlignGui.GetAlignOffsetByArea`。

## 复刻要点

1. **参数 1 起→0 起**：FINS/FSPE/FAFO 的位置、候选、补偿序号在派发处统一减 1；FCPI 的 P1 不减。FSPE 位置码表（第 5 节）与 FAFO 的"P2=12→半边"必须原样。
2. **对象在前半、目标在后半**：位置号 `[0,N/2)` 为对象，`[N/2,N)` 为目标（FAFO、FSPE=20、FALG 异机目标的越界判定、虚拟模式 4..7）。
3. **FINS 是轮询而非触发**：周期 100 ms，用连续采集的最新帧，超时取产品"搜索延时"参数（对象/目标各一个），`m_bStopNow` 可中断。
4. **FCPI**：只投递切工位消息并固定等待 500 ms 后回报成功。
5. **FALP**：两位置平台；固定相机时 FALP 内部重拍，移动拍照时依赖前面的 FOBC；拾取基准位按对象 Mark0 角度的 4 象限（45/135/225/315 分界，含右不含左，315 以上归 0）选取；超限用"相对基准位偏差"判；`m_bPickAlignRelativeOffset` 决定回报绝对值还是相对值；"所有位置都恰好 1 个结果"→结果号 1（末颗）；Mul 版空盘检测命中→结果号 2；多扩展输出布局按 P2 模式（4104–4128）。Mode2 虚拟第二点 = 第一点沿其角度方向 100 像素。
6. **FSOL/FWEL 是视觉自驱闭环**：循环 max+1 轮，每轮按配置搜目标/对象、计算、`CommuciateDrivePlatformAxisMove`（下发目标轴位并等待到位）再拍；结束时以图像中心十字为基准求偏差，XY 乘修正比例后随成功回报（bAlignBench=TRUE）。FWEL 多次对位中间步只平移不转角，最终步只转角不平移；角度 δ 公式见 8.3（含 D 轴取反）。
7. **FALG**：只算不动；回报绝对目标轴位 + （可选）图像中心十字基准偏差与基准轴位；目标补偿按 X/Y 轴方向取反；**回报后清除对象/目标拍照状态**（除非设为基准对象/基准目标），下一次必须重拍。
8. **失败回报带轴位**：FALP/FALG 失败时写回的是上一次对位结果（或超限时的本次结果），PLC 侧可能读到非零轴位，复刻时保持"失败也写轴位寄存器"的三段式时序。
9. 位置虚拟模式与多目标模式下的"成功"判定以缓存的 MarkImagePos 状态为准，而不是上一条指令的返回值。

## 疑点与缺陷

1. **FSOL/FWEL 失败回报调用错位（严重）**：几乎所有失败分支写成 `ReportAlignResultFSOL(FALSE, TRUE)` / `ReportAlignResultFWEL(FALSE, TRUE)`，而声明是 `(int nCommIndex, BOOL bResult, BOOL bAlignBench=FALSE, CCoordPos=0)`（vsXYDVisionAlign.h:426/430）——实际是**向 0 号通信口回报"成功"**，偏差为 0。只有 FSOL 52525 写对了。现场若在 0 号口，PLC 收到的是成功；若在其他口，PLC 收不到任何回复（超时）。复刻时建议修正，并评估现场 PLC 是否依赖此行为。
2. **FWEL 循环变量被覆盖（严重）**：53227/53253/53642/54099 在循环体里用同名 `i` 构建位置列表，循环结束后 i==N；之后 `ExecuteAlign(i)`、次数 `i+1`、`IsAlignFinished(i+1)` 都错，目标搜索次数=0 时外层循环可能永不按次数结束。FSOL 在 52136/52429 同病，但随即 return，只影响 `ExecuteAlign(i)` 参数与 52530 的状态栏次数。
3. 不回报 PLC 的失败分支：FAFO 未知 nType（48655）、FINS 位置越界（50124–50128）、FINS 类型非 0/1（50507 还返回 TRUE）、FSPE 未识别位置码（50600）、FAAL_BendAlign 未启用折弯（56470–56476）。
4. FSOL 产品序号越界报 `eProductDataIsNull`、指针为空报 `eProductIndexIsOutRange`，两个错误码疑似互换（51693/51711）。
5. FALP 中 `abs(Norm(θ))` 的 abs 多余（Norm 已在 [0,360)），象限 3 上界用 `<315`，315 恰好归 0（51103–51124）。
6. FALG 分区域补偿把**基准补偿序号**也改成查到的补偿序号（55474/55478），覆盖了 PLC 下发的 nBenchOffsetIndex；且条件不满足时用未初始化/默认的 ptMid 调 GUI（55469）。
7. 目标补偿方向不一致：FALG 按 X/Y 轴方向取反（55558–55559），FAAL_BendAlign 一次对位直接相加（56800–56804）。
8. FAAL_BendAlign 上料判定只比较 $L_x<|T|$ 未取测量值绝对值，负偏差永远通过（56619–56661）；`#if NDEBUG` 使 Debug 版跳过相机检查；结束时次数记 i 而非 i+1（56989）；"目标补偿发 PLC"分支回报不考虑折弯检测结果（57141）。整函数已无调用者。
9. FSPE 主体中 50754 的耗时统计不可达；FCPI 函数名 "PCBPrecision" 与功能（切工位）不符；case 0 的 break 被注释（50822–50825）。
10. MulFALP 循环中 `SetAlignExProductIndex` 改了全局扩展号且不恢复；非多标记模式的错误提示复用"位置1、2轴位不同"文案（55863–55866），容易误导。
11. FSOL/FWEL 设补偿序号不加 `m_csAlignerOffset` 锁，与其他指令不一致。
12. FWEL 一次对位分支在比例≠1 时改写 `GetAdjustAlignPlatformMovementResults` 返回指针所指对象的 D 值（53351/53406）；该指针直接来自对位工具（vsBaseVisionAlign.cpp:39418），可能污染对位工具内部结果（比例=1 时改的只是基类副本，无害）。
