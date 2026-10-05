# process-vsBaseVisionAlign-06 视觉对位基类（采图、搜索、坐标、状态、结果）第 6/6 段

> 范围：`VisionASM10/vsBaseVisionAlign.cpp` 第 53989–59357 行（7 次分段 Read 全部读完，无跳读）。
> 记号：下文 `L12345` 一律指 `VisionASM10/vsBaseVisionAlign.cpp:12345`；其它文件写相对 BetterVision 根的全名。
> 起点 53989 是空行，紧接在 `SetErrCodeCmd`（53985–53988，属第 5 段）之后；终点 59357 是文件末尾 `UpdateCimDataInfo` 的右花括号。
>
> 本段**不直接解析任何 PLC 指令**，内容分五块：
> ① 状态栏错误码记录（只上界面、**从不回写 PLC**）；② 手动触发指令（人工面板模拟 PLC 串口指令）；
> ③ 多标记点 / 忽略重复拾取 —— 被 FTGT/FTGC/FOBJ/FOBC/FALP 的搜索线程调用；
> ④ 产品（Job.xml）与标定（JobCalib.xml）的**轻量重载**与默认创建/补全；⑤ 杂项（搜索对话框显示、耗时日志、CIM 数据）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseVisionAlign::SetErrCodeProc | 53990–53993 | 写 `m_LastErrCode.strProcess`（状态栏流程文字） |
| vcBaseVisionAlign::SetErrCodeType(ErrType) | 53995–54001 | 只写错误码，不动位置掩码（含无用局部 `int i`） |
| vcBaseVisionAlign::SetErrCodeType(ErrType, vector<int>) | 54003–54016 | 向量为空直接返回（不写码）；否则逐个 `nPos |= 1<<pos` 再写码 |
| vcBaseVisionAlign::SetErrCodeTypeWithManualMark | 54018–54034 | 手动选点成功后从失败掩码中清掉该位；掩码清零则码置 eOK |
| vcBaseVisionAlign::SetErrCodeType(ErrType, int) | 54036–54040 | 单位置置位 + 写码 |
| vcBaseVisionAlign::SetErrCodeProcTime | 54042–54045 | 写 `m_LastErrCode.nTime`（ms） |
| vcBaseVisionAlign::ShowErrInfo | 54047–54071 | 按语言格式化 ErrCode → 状态栏（eOK 绿）+ 报警列表 |
| vcBaseVisionAlign::ShowAlignErrInfo | 54073–54181 | 把对位库 `GetAlignErrInfo1()` 的 −1..−10 映射为 7100..7109 后同 ShowErrInfo |
| vcBaseVisionAlign::SetManualTriggerCmdEnable | 54183–54186 | 置手动触发模式开关 |
| vcBaseVisionAlign::RecvManualTriggerCmd | 54188–54198 | 工作线程取手动指令：等事件最多 1000 ms |
| vcBaseVisionAlign::ManualTriggerCmd | 54200–54204 | 面板写入指令串并 SetEvent |
| vcBaseVisionAlign::SearchProcess_TargetMultiMarkMode | 54206–54321 | 目标多标记点：把位置 0 的辅助点/虚拟点展开到其它目标位置结果槽 |
| vcBaseVisionAlign::SearchProcess_ObjectMultiMarkMode | 54323–54407 | 对象多标记点（贴合类，非拾取）同上 |
| vcBaseVisionAlign::SearchProcess_PickMultiMarkMode | 54409–54446 | 拾取平台、位置 0：辅助点或虚拟点 → 位置 1 |
| vcBaseVisionAlign::SearchProcess_OmitRePick | 54448–54579 | 拾取"忽略拿不起来的料"：多结果去重选第一片未拾过的 |
| vcBaseVisionAlign::SetPosGuiInvisible_TargetMultiMark | 54581–54610 | 隐藏全部目标位置（分离时连同对应对象位置）十字 |
| vcBaseVisionAlign::SetPosSearchResult_TargetMultiMark | 54612–54646 | 同一位置集刷新结果图形 + 可选存 VDB |
| vcBaseVisionAlign::SnapSearchImage_TargetMultiMark | 54648–54675 | 帧有效显示模式下补采其它目标位置图像（仅显示用） |
| vcBaseVisionAlign::SetPosGuiInvisible_ObjectMultiMark | 54677–54706 | 隐藏全部对象位置十字 |
| vcBaseVisionAlign::SetPosSearchResult_ObjectMultiMark | 54708–54741 | 刷新对象结果图形 + 可选存 VDB |
| vcBaseVisionAlign::SnapSearchImage_ObjectMultiMark | 54743–54770 | 补采其它对象位置图像 |
| vcBaseVisionAlign::InitTotalProductDataInfo | 54772–54839 | 加载失败时按 Config 默认数量新建全部产品并落盘 |
| vcBaseVisionAlign::InitTotalCalibDataInfo | 54841–54907 | 同上，标定 |
| vcBaseVisionAlign::ReSetTotalDataInfo | 54909–55113 | Config 调大大/小产品数后补齐产品+标定（只增不减） |
| vcBaseVisionAlign::LoadCalibDataInfo(int) | 55115–56038 | 单个 JobCalib.xml 轻量重载（**失败也返回 TRUE**） |
| vcBaseVisionAlign::LoadProductDataInfo(int) | 56040–59195 | 单个 Job.xml 轻量重载（不含多标记点模式两项） |
| vcBaseVisionAlign::GetVirtualObjectMarkEnable | 59197–59214 | 虚拟对象启用；平台选项未开则**强制写回 FALSE** |
| vcBaseVisionAlign::SaveUseTimeStatic | 59215–59228 | printf 风格耗时日志（开关 `m_bUseTimeStaticsLog`） |
| vcBaseVisionAlign::PostMessageUpdateDisplayImage_DlgSearch | 59230–59239 | 向搜索对话框 Post 刷新消息 |
| vcBaseVisionAlign::UpdateDisplayImage_DlgSearch | 59240–59274 | 在 `m_vcsResource[n]` 锁内把输入图贴到对话框显示控件 |
| vcBaseVisionAlign::SetGuiDisplay_DlgSearch | 59277–59280 | 保存显示控件指针 |
| vcBaseVisionAlign::SetDlgSearchWnd | 59282–59285 | 保存对话框窗口指针 |
| vcBaseVisionAlign::GetDlgSearchWnd | 59286–59289 | 取对话框窗口指针 |
| vcBaseVisionAlign::CimDataSendThread | 59291–59300 | CIM 发送线程入口 → `CimDataSendProcess(nCommIndex)` |
| vcBaseVisionAlign::SetCurrentCimData | 59302–59315 | CIM 数据变化则置发送标志（只认通信 0/1） |
| vcBaseVisionAlign::GetCurrentCimData | 59317–59320 | 取当前 CIM 数据 |
| vcBaseVisionAlign::UpdateCimDataInfo | 59322–59357 | 用当前产品精度/距离阈值/序号/版本刷新 CIM 数据 |

本段引用的宏/类型（定义不在本段，列出以便复刻）：`ALIGNOFFSETNUM=25`、`ALIGNBENCHOFFSETNUM=25`、`TARGETCANDIDATENUM=OBJECTCANDIDATENUM=INSPECTCANDIDATENUM=5`（CBBInclude/vsAlignToolDef.h:22–30）；`CALIBMOVEPOSNUM=12`、`CALIBBOARDMARKPOSNUM=2`（CBBInclude/vsAlignToolParam.h:94–95）；`BENCH_FIX_POSNUM=4`（同文件 932）；`MaxAuxiliarySearchResultNum=4`（VisionASM10/BaseSearchTool.h:193）；`ErrCode{nCmd,nPos,nErrCode,nTime,strProcess}`（VisionASM10/VisionAlignErrCode.h:229–236）；`eMultiMarkMode{None=0,Mode1=1,Mode2=2}`（vsAlignToolParam.h:1079–1085）。

## 工作原理

### 1. 错误码记录（ErrCode）——纯界面，不进协议

- 结构：`nCmd`（指令枚举，由第 5 段 `SetErrCodeCmd` 写）、`nPos`（**位掩码**，bit i = 第 i 个位置，0 基）、`nErrCode`、`nTime`（ms）、`strProcess`（VisionAlignErrCode.h:229–236）。
- 每条指令开始时工作线程调 `InitErrCode()`（L53971，清零并清状态栏），见 vsXYDVisionAlign.cpp:1341。
- 置位：`SetErrCodeType(e, pos)` → `nPos |= 1<<pos`（L54038）；向量版逐个置位，但**向量为空时连错误码也不写**（L54005–54008）。
- 手动选点补救：`ExcuteManualSearch`（L49243 起）弹人工选点成功后调 `SetErrCodeTypeWithManualMark(pos)`：`nPos ← nPos − (nPos & (1<<pos))`，即清该位；`nPos==0` 时 `nErrCode=eOK`（L54027–54033）。`pos ≥ m_nPositionNum` 直接忽略（L54021）。
- 显示：`ShowErrInfo` 取语言（英文 LANGID→1，否则 0），`m_ErrCodeInfo.GetString` 得两行文字：
  - 行 1 = 指令流程名（按 nCmd 查表，如"对象拍照[VOBC]"，查不到为"未知指令流程"）；
  - 行 2：码为 0 时 `"<strProcess>[耗时:<nTime>ms]"`；否则 `"[位置i+1]…" + "<strProcess>[<nErrCode>]"`（VisionAlignErrCode.h:560–610）。
  - 状态栏颜色 `m_bStatusBar = (nErrCode==eOK)`；随后 `AddWarningInfo(行1, 行2, "%d" 码)` 进报警列表（L54058–54070）。
- `ShowAlignErrInfo`：对位计算失败专用。对位库 `vcBaseAlignTool::m_nAlignErrNum` 由 `GetAlignErrInfo1()` 原样返回（vsAlignTool10/vsBaseAlignTool.cpp:41802–41890，default 返回 0）。映射（L54079–54160）：

| 对位库码 | ErrType | 值 | 含义（对位库置码处，vsBaseAlignTool.cpp:33214 起） |
|---|---|---|---|
| −1 | eCalibEmpty | 7100 | 某 Mark 的标定信息指针为空 |
| −2 | eCalibErro | 7101 | 标定信息 `IsValid()` 为假 |
| −3 | eObjectImageSearchErr | 7102 | 对象 Mark 图像坐标不全 OK |
| −4 | eTargetImageSearchErr | 7103 | 目标 Mark 图像坐标不全 OK |
| −5 / −6 / −7 | 7104 / 7105 / 7106 | | 对象平台坐标 / 重构点 / 对象补偿计算失败 |
| −8 / −9 / −10 | 7107 / 7108 / 7109 | | 目标平台坐标 / 重构点 / 平台偏差计算失败 |
| 其它（含 0） | eUnKnowError | −1 | |

  调用者（grep）：FACO/FAAC/FAAL/FAAL_BendAlign/FALG/FALP/FWEL/FSOL/FXYA/FMCO/FGLU/FVAL/FBPF 等对位指令在 `ExecuteAlign()` 返回 FALSE 后统一 `SetErrCodeProc(IDS_SB_EXCUTE_ALIGN_CALCULATE_FAILED)` + `ShowAlignErrInfo()` + `return FALSE`（例 vsXYDVisionAlign.cpp:33931–33943）。**PLC 收到的 NG 码由各指令自己的 Report 函数决定，与 7100 系列无关**——`m_LastErrCode` 全工程只在本段与 .h 中出现（grep 证实）。

### 2. 手动触发指令（调试面板模拟 PLC）

- 面板（VisionASM10/DlgManualTriggerCmd.cpp）把指令拼成 `STX(0x02) + "FXXX" + " " + P1 [+ " " + P2] + ETX(0x03)`，可发 FOBC/FTGC/FACO/FAAC/FCLB/FALG/FCBS/FCHB/FSPC，或下拉任意指令（首字母强制改 'F'）。即**无协议文本帧**格式。
- `ManualTriggerCmd` 存串 + `SetEvent(m_hManualTriggerCmdEvent)`（自动复位事件，L677 创建）。
- 工作线程 `vcXYDVisionAlign::WorkThread`（vsXYDVisionAlign.cpp:1274–1329）：`m_bManualTriggerCmdEnable` 为真时**不再轮询 PLC**，且只有 `nCommIndex==0` 调 `RecvManualTriggerCmd`，后者 `WaitForSingleObject(…,1000)`，超时返回 false → 线程再 `Sleep(PLC_QUERY_PERIOD_TIME)`。
- 开关由 `CDlgVisionRunAlignInfo::OnBnClickedBtnManualTriggerCmd` 在模态对话框前后置 true/false（DlgVisionRunAlignInfo.cpp:3299/3320）。

### 3. 多标记点（MultiMark）结果展开

用途：上料/贴合中只拍**一个视野**（位置 0，或分离时目标的第一个位置），由一个能输出辅助点的工具同时给出多个 Mark，展开成 N 个位置的"Mark 图像坐标"，再交给 2v2/4v4 对位。调用点：每工位搜索线程 `SearchProcess` 在目标搜索成功后（L45325）、对象搜索成功后（L45542/45547）。

记号：N = `m_nPositionNum`；S = `m_bTargetObjectCamSeparate`（目标对象相机分离：前 N/2 为对象位置、后 N/2 为目标位置）；P = 当前成功位置 `nPosIndex`；R = `m_vSeachResults[P]`，`aux[k]` = `R.m_vdAuxiliaryPosX/Y/Angle[k]`。每写一个位置 t 都做三件事：`m_mp{Target|Object}MarkImagePos.SetMarkImagePos(t, m_vbSearchSucceed[P], cp)`、`m_vn…SearchSuccessPatIndex[t]=nPatIndex`、`m_vn…SearchResultNumber[t]=Get…SearchResultNumber(P,nPatIndex)`。

**Mode1（辅助点）**——要求当前产品 (P,pat) 的工具类型（L54215 / L54333）：

| 场景 | 工具类型 | 目标侧写入（L54219–54304） | 对象侧写入（L54338–54393） |
|---|---|---|---|
| 2 位置 Mark（S 且 N=4，或非 S 且 N=2） | `eBaseRoughSearchTool`(101 基础粗定位) 或 `eBaseRoughRectSearchTool`(105 基础矩形) | t = s+1 … N−1 ← `aux[t−s−1]`，s = S?N/2:0 | t = 1 … E−1 ← `aux[t−1]`，E = S?N/2:N，且 t−1<4 |
| 4 位置 Mark（S 且 N=8，或非 S 且 N=4） | 仅 `eBaseRoughRectSearchTool` | t = s … N−1 ← `aux[t−s]`（**连起始位置也被 aux[0] 覆盖**） | t = 0 … E−1 ← `aux[t]`（位置 0 主点被 aux[0] 覆盖） |

工具不符合、或 N 不在上表时什么也不做（静默）。

**Mode2（角度虚拟点）**——不看工具类型（L54307–54318、L54396–54406）：
令 θ = R.m_dAngle（度），则第二点
  x₁ = x₀ + 100·cos θ，y₁ = y₀ + 100·sin θ，角度 = θ（`sc2Vector(100, scRadian(scDegree(θ)))`，单位：图像像素）。
写入位置 P+1，且**强制 `m_vbSearchSucceed[P+1]=TRUE`**。注释说明只支持"2 位置不分离 / 4 位置分离"。

**拾取版**（L54409–54446）：仅 `m_bPlatformPick && P==0`。Mode1：位置 1 ← aux[0]；Mode2：位置 1 ← 上式虚拟点；两者都置 `m_vbSearchSucceed[1]=TRUE`。调用者在"拾取且 P==0"时优先走它，否则在"非拾取、P==0、Mode1/2"时走对象版（L45540–45548）。

### 4. 忽略重复拾取（OmitRePick，FALP 用）

启用条件（L54455–54460）：拾取平台 && 拾取相机类型 ∈ {`ePickCamPlatformSepFix`, `ePickCamPlatformShareXYD`} && 平台选项 `m_bOmitRePickObjectEnable` && P==0 && 对象多标记点模式 ≠ None。
算法（L54467–54527）：
1. 取对象工具 (P, nPatIndex) 的**全部**结果 `V`（工具须设足够大的结果数）。
2. 持久缓存 `m_vObjectSearchedSeachResults`（已发出去拾取过的图像坐标）。对每个 V[i]，若存在缓存 c 使 |V[i].x−c.x| < `m_dRePickOffsetMaxX` 且 |V[i].y−c.y| < `m_dRePickOffsetMaxY`（严格小于，像素，缺省 10/10，vsVisionAlignDef.h:1316–1317）→ 视为"上次没拿起来、还在原位"，跳过。
3. 取**第一个**未重复者为本次结果并 push 进缓存；`nTempPickNum` = 未重复的总数（剩余可拾片数）。
4. 成功：写位置 0 结果（含 aux 向量），`m_vnObjectSearchResultNumber[0]=nTempPickNum`；再按 Mode1/Mode2 写位置 1（结果数同样 = nTempPickNum）。
5. 全部重复：`bSuccess=FALSE`、`m_vbSearchSucceed[0]=FALSE`，位置 0 与位置 1 坐标写 0（L54556–54578）。

缓存生命周期（vsXYDVisionAlign.cpp `OnlineAlignExFALP`）：对象搜索失败时清空（51048–51052）；"最后一片"（所有位置结果数都 ==1，且 `m_bLastPickSetting`）时 `ReportAlignResultNumberFALP(…,1)` 发换盘信号后清空（51214–51245）。因此结果数 = 剩余可拾片数，是"换盘"判据的来源。

### 5. 多标记点辅助：隐藏/刷新/补采

| 函数 | 非分离位置集 | 分离位置集 |
|---|---|---|
| SetPosGuiInvisible/SetPosSearchResult_TargetMultiMark | 0…N−1 | 对每个 t∈[N/2,N)：t 与 t−N/2 交替（目标十字也画在对象图上） |
| SetPosGuiInvisible/SetPosSearchResult_ObjectMultiMark | 0…N−1 | 0…N/2−1 |
| SnapSearchImage_TargetMultiMark | 1…N−1 | N/2+1…N−1 |
| SnapSearchImage_ObjectMultiMark | 1…N−1 | 1…N/2−1 |

- Snap 两个仅在 `m_nDisplayMode==1`（"帧有效"显示）时执行（L54651/54746），只为刷新显示，不参与定位；调用者另有 `N>1 && 多标记点 && DisplayMode==1` 判断（vsXYDVisionAlign.cpp:14617–14621）。
- SetPosSearchResult_* 在 `m_DataRecord.m_bSaveVDBFile` 时 `ExeSaveVDBFile(位置集, eTargetSearch/eObjectSearch)`（L54642–54645、L54737–54740）。
- 调用者：FTGT（vsXYDVisionAlign.cpp:14589/14620/14713/14865）、FTGC（16558/16587/16690/16853）、FOBJ（20565/20659/20771）、FOBC（22195/22316），以及 _Liande 变体。

### 6. 产品 / 标定集合的默认创建与补全

启动顺序（VisionASMDLG.cpp:4400–4433）：`LoadTotalCalibDataInfo()` 失败 → `InitTotalCalibDataInfo()`；`LoadTotalProductDataInfo()` 失败 → `InitTotalProductDataInfo()`；然后**总是** `ReSetTotalDataInfo()`，最后 `InitVisionASM()`。

- F = `m_nMaxFAJobNums`（>1 才生效，否则 1），C = `m_nMaxChildJobNums`（同）。样例 Config.xml：`nMaxFAJobNums=10`、`MaxChildJobNums=1`，3 个工位 × 10 = 30 份 Job.xml。
- `Init*`（L54772–54907）：启用大/小品种（`m_bProductFaChd`）时 job 序号 n = f·C + c，`SetProductIndex(f,c,n)`，每个大品种 `AddLastChdIndex(0)`；否则 n = f、`SetProductIndex(f,0,f)`。每个 job 用平台信息构造缺省 `CProductData/CCalibData` 并立即 `Save*DataInfo(n)` 落盘；当前产品置 0；`SaveTotal*DataInfo(FALSE)`。启动画面消息 `WM_UPDATE_JOB_INIT_SPLASH_SHOW, wParam=MAKELONG(平台号, 1=产品/0=标定), lParam=序号`。
- `ReSetTotalDataInfo`（L54909–55113）：产品数≠标定数、或各大品种下子数不一致 → 返回 FALSE 不处理。启用大小品种时：取各大品种最小子数 c_min；若 C > c_min，给每个大品种补到 C 个（新 job 序号接在全表末尾，并非连续），再补新增大品种；否则只补大品种。不启用时总数 < F 才补。**只增不删**。

### 7. LoadCalibDataInfo(int)——JobCalib.xml 轻量重载（L55115–56038）

路径：`<EXE目录> + m_strPlatformDetailSavePath + "\JobCalibs\" + "%03d"(n+1) + "\JobCalib.xml"`（L55148），样例为 `Bin/x64/VSConfig/WS0/JobCalibs/001/JobCalib.xml`。用途：标定设置对话框"恢复/取消修改"时重读某个产品（DlgSysKindCalibSetting.cpp:2086/3025）；启动加载走 2 参版本 `LoadCalibDataInfo(n, name)`（L19422），二者读取的键**完全相同**（脚本比对）。

键表（R=缺失即失败；O=可缺省）：

| 键 | 必需 | 去向 / 含义 / 缺省 |
|---|---|---|
| CalibMarkPatternMode | R | 0 传统模板、1 二维码、2 全局二维码靶标、3/4 手动 |
| CalibHomographyDOF | R | 0 Auto、1 缩放旋转、2 XY 分别缩放旋转、3 射影、4 缩放旋转镜像（Include/svHomography.h:9） |
| WholeCalibCacuPos / WholeCalibCacuPosEnable | R | 整体标定计算位置 |
| CalibParam/CalibParam{i} | R（i < m_vpCalibrateParam.size()） | 每位置标定参数 |
| └ PlatMove{DX,DY,DD} | O | 平台标定步距（mm, mm, 度）→ m_dPlatformCalibMovement |
| └ CamMove{DX,DY} | O | 相机轴单独运动步距 |
| └ PlatCalibRefineTime / PlatCalibRefineMoveD | O | 求精次数 / 求精旋转量 |
| └ SearchDelayTime | O | 标定每步到位后搜索延时 ms |
| └ DistorCorrParam{TileX,TileY,EnableOutPoints,Thre,IsEnableDisCor} | O | 畸变校正参数 |
| └ CalibMarkPatternMode | O | 缺省 eTraditionalCalib |
| CalibedResult/CalibedResult{i} | R | 标定结果 |
| └ Valid | R | 是否有效 |
| └ PlatTM{A00,A01,A10,A11} | R | 2×2 旧矩阵（样例恒为单位阵） |
| └ PlatTMH{h0..h8} | R | 图像→平台 3×3 单应（行主序，h8=1）→ SetPlatformTransferH |
| └ PlatTMH1{h10..h18} / PlatTMH2{h20..h28} | O | 全局靶标：图像→靶标 / 靶标→平台 |
| └ PlatTMH3{h30..h38} | O | 高低平面：目标平面↔对象平面 |
| └ DistorCorrResult{p0..p14,RMS} | O | 非线性投影结果 15 参数 |
| └ PlatRefineOffset / …H1 / …H2 {X,Y} | O | 求精偏移，缺省 0 |
| └ MarkPlatCoord{X,Y} / MarkImgCoord{X,Y} | R | 基准 Mark 的平台坐标 / 图像坐标 |
| └ ObjectMarkImgCoord / TargetMarkImgCoord {X0..X11,Y0..Y11} | O | 标定 12 个运动点的图像坐标 |
| └ CalibBoardMarkImgCoordPos / …BoardCoordPos {X0,Y0,X1,Y1} | O | 靶标关联 2 个 Mark |
| └ CalibBoardSize{SizeX,SizeY} | O | 缺省 1.0 |
| └ PlatAxisPos{X,Y,D} | R | 标定基准处平台轴位 |
| └ Anlge（原文拼写） | R | 图像坐标系与平台坐标系夹角 |
| └ CamTM{A00..A11} | R | 相机坐标→平台 2×2 |
| └ CamPlatAxisPos{CamPlatType,X[,Y]} | R | CamPlatType 必须等于平台配置，SepFix(0) 无轴；SepX(1) 必需 X；SepXY(2) X 必需、Y 可缺；ShareX 及其它 → 失败 |
| └ CamAxisPlatformAxisPos{X[,Y]} | O | 同上结构，无类型字段 |

样例（30 份 JobCalib.xml，脚本比对）：27 份是出厂缺省 `PlatMove DX=DY=0.2, DD=0.5, RefineTime=3, SearchDelayTime=100, Valid=0, H=单位阵`；3 份改为 `DX=DY=5, DD=8, RefineTime=0, SearchDelayTime=1000`；4 份有效结果：`h0≈0.08951, h4≈0.08943`（≈0.0895 mm/px），`h6≈5.1e−5, h7≈−1.0e−5`（含透视项）。12 个运动点 = 3×3 网格（中心 + 8 邻，步距约 56.8 px ≈ 5 mm）+ 3 个旋转点（X9..X11）。

### 8. LoadProductDataInfo(int)——Job.xml 轻量重载（L56040–59195）

路径：`…\Jobs\%03d\Job.xml`（L56093）；根 `JobConfig`，一级 `AlignParam`（必需）与 `CalibDMcodeParam`（可选）。用途：产品设置界面恢复/取消修改时对当前大品种下全部小品种重读（DlgSysKindAlignView.cpp:3876/4614），及检查模式对话框"更新对象/目标距离"按钮（DlgKindAlignSetting_CheckMode.cpp:1311/1364）。与启动用的 2 参版本 `LoadProductDataInfo(n,name)`（L20969）相比**只少读 `TargetMultiMarkMode` 与 `ObjectMultiMarkMode` 两项**（脚本比对 FindElem 键集合），并且不重建搜索工具。

AlignParam 下各键（R 必需；O 可选；数值类型 i=int、d=double、b=BOOL）：

| 分组 | 键（行号） | 含义 / 被谁用 |
|---|---|---|
| 精度与时序 | AlignMaxTime i R（56128） | 最大对位次数；FAAC/FAAL/FAAL_BendAlign/FWEL/FSOL/FXYA 读 `m_nAlignerMaxTime` |
| | AlignerPrecisionType i R（56135） | 0=按产品偏差判精度，1=按平台偏差；判据 \|Δx\|≤Px ∧ \|Δy\|≤Py ∧ \|Δθ\|≤Pd（含等号，vsAlignTool10/vsBaseAlignTool.cpp:26366–26405） |
| | AlignPrecision{X,Y,D} d R（56142） | 精度阈值，样例 0.01/0.01/0.01（一份 0.5） |
| | SearchDelayTime i R（56166） | 目标拍照前延时 ms（FTGT/FTGC/FGTC 读） |
| | ObjectSearchDelayTime / ObjectSearchDelayTime2 / EnableObjectSearchDelayTime2 R | 对象拍照延时与第二延时 |
| 补偿 | ProductOffsetInfo{EnableProductOffset{X,Y,D}Direction, …{X,Y,D}Setting} R | 补偿方向取反、XY 对调设置（转 bool） |
| | AlignOffsetCoordType i R（56257） | 0 Mark 系、1 平台系、2 混合（角度 Mark/XY 平台）、3/4 对角 Mark |
| | AlignBaseOffset{X,Y,D} R | 基础补偿 |
| | AlignOffset0..24{X,Y,D,Tip} R（56299–56344） | 25 组补偿，按指令参数里的补偿索引选用 |
| | EnableAlnTargetOffset b / EnableAlnSendTargetOffsetToPLC b / AlnTargetOffsetX/Y d R | 多次对位目标补偿 |
| | AlignBenchOffset0..24{X,Y,D} R（56376） | 25 组"下料/基准"补偿 |
| 检查 | AlignCheckInfo{MultiCalibExtensionMaxNum, CheckInfo_0..M} R（56418） | 共 M+1 组；每组 CheckTargetAndObjectDis、CheckMode(0 输入/1 检测)、CheckTargetDis+TargetDisThreshold+TargetDis0..5、NewTargetDis0..5(O)、CheckObjectDis+ObjectDisThreshold+ObjectDis0..5、NewObjectDis0..5(O)、CheckTargetAngle+阈值+TargetAngle0..5、CheckObjectAngle+阈值+ObjectAngle0..5 |
| 自选点 | AlignPosSet O（56800） | `m_AlignPosSet.LoadModelFromFile`：List_EnableObjectPos/TargetPos Pos0..9、eObject/TargetAlignPos/Angle、OnlyUsedObject/Target |
| 对位模式 | Aligner2Vs2Type…Aligner5Vs5Type i R | 2v2 取 0..8（中心/基准1/基准2/点边/边边/辅助中心/垂直中心）；4v4 取 0..12（最优/几何/基准/权重/自选点） |
| | AlignerWeight d R、AlignerCirclePos i R | 圆孔对位权重（样例 0.8）/圆所在位置 |
| | AlignerMoveType i R | 0 XYD、1 XY、2 XD、3 YD、4 X、5 Y、6 D |
| | AlignAngleVecticalMode i R | 样例 2 |
| | AlnOffsetReverseX/Y/D b R | 输出偏差取反 |
| | EnableAlnTargetFixOffset b、TargetFixOffsetType i、AlnTargetFixOffset0..24{X,Y,D} R | 目标对象分属不同控制器时的目标固定补偿 |
| | PositionModeInfo i R | 对角 Mark 补偿方式 |
| 在线补偿 | OnlineOffsetInfo O（56974） | EnableOnlineOffset(缺省 FALSE)、ReverseX/Y/D(FALSE)、CircleWeight(0.8)、dRatioOffsetX/Y/D(**缺省 1**，类构造缺省 0.7)、SpcName0..11("P1".."P12")、SpcEnable0..11(FALSE)、SpcValue0..11(0.1)、MeasureValue0..11(0.1)、SpcSize0..5(20) |
| 尺寸 | ProductSizeInfo{ObjectL1,ObjectW1,TargetL2,TargetW2,OffsetXYEnable,OffsetF1,OffsetF2} R | 对角补偿用的对象/目标长宽与平移 |
| | ProductPositionVirtualInfo{EnableObject/TargetPositionVirtualMode, Object/TargetPositionVirtualMode} R | 位置虚拟（后两项按 double 读后截为 int） |
| 焊接(FWEL) | WeldInfo{EnableWeld, MovementRatioX/Y/D, AmmendRatioX/Y, WeldTargetSearchTimes, WeldSearchBench, WeldAngleBench} R | 运动量系数、补偿系数、目标定位次数(多/一/零)、基准(对象/目标/无)、角度基准 |
| 八字 | EnableEightShapeAlign b、EightShapeAlignMode、EightShapeAngle d R | 八字对位 |
| 折弯 | BendInfo/AlignBendInfo R（57361） | EnableBendInspect(FAAL 中检测)、BendType(图像/平台系)、BendImageRadio(像素当量)、BendAlignDmCode、BendDisOffset+Target/ObjectDisOffset、BendResultOffset+Left/RightDisOffsetX/Y、BendThreOffset+StanderThreX/Y、BendPressPara+PressOK/NG Ymin/Ymax、BendLoadThre+X/Y、BendingInspect(FCHB 检测)、BendingProductID、BendInspectDmCode 全 R；BendPrecisionJudeMode O(缺省 2：0 对位精度/1 折弯精度/2 两者)；EnableAxisMoveLimit、MaxMoveX/Y/D O(写缺省 FALSE/0.01 但见缺陷) |
| | BendInfo/BendInspectBaseInfo R | LX/LY/LDis/RX/RY/RDis/TargetDis/ObjectDis/SubtractX/SubtractY 各"基准值 + Low + High"三元组 → `m_dRange*[0..2]` |
| | BendInfo/CircleInspectBaseInfo{BaseCircleRadius,Low,High} R | 圆孔半径检测范围 |
| 拾取 | BenchTargetMarkPickInfo O（57913） | 见下 |
| 分区补偿 | AlignOffsetByArea{Enable,AreaRowNum,AreaColNum,SearchStartX/Y,SearchWidth/Height,SearchType} R | 样例 1×1、起点 10、尺寸 300 |
| 候补模板 | TargetPatNum、TargetCandidateEnable、TargetCandidateSync、TargetCandidateOffset0..4{Enable} R | 目标候补模板数/启用/同步 |
| | ObjectPatNum、ObjectCandidateEnable、ObjectCandidateSync、ObjectCandidateOffset0..4{Enable} R | 对象同上 |
| 虚拟对象 | VObjectEnable R；VObjectOffset/Offset{j}{X,Y,D} O | j < VObjectPatNum；VObjectPatNum **不读文件**，= N 或 N·(M+1)（多标定扩展） |
| 关联模板 | CalibTargetMarkEnable、CalibTargetMarkPatternMode、CalibTargetDMCodeOutLineEnable、CalibTargetDMCodeOutLinePercent | **仅分离平台读且必需**；CalibTargetMarkPatternNum 不读文件，= N |
| 检测模板 | InspectCandidateEnable、InspectCandidateSyncEnable、InspectCandidateOffset0..4{Enable} R | InspectMarkPatternNum = N |
| 曝光 | AllTarget/AllObject/AllVirtualObject/AllCalibTarget/AllInspect SearchShutter O | 若该节存在，则 `PatIndex{i}_CandIndex{j}`（i<N，j<5）必需；每项两次 LoadModelFromFile：使能 bShutterEnable/bGainEnable/bGammaEnable + 数值 dShutter/dGain/dGamma（样例 0.001/0/1.0） |

拾取信息 `BenchTargetMarkPickInfo`（L57913–58262）：位置数 n = N（启用多标定扩展时 N·(M+1)），每位置 m=0..3（BENCH_FIX_POSNUM）四个固定位：
`FiducialTargetImgCoord/Mark{m}_{i}{X,Y,D}`、`FiducialTargetPlatCoord/Mark{m}_{i}`、`PlatAxisPos/PlatAxisPos{m}_{i}{PlatType,X,Y,D}`、`PickPlatAxisPos/PlatAxisPos{m}_{i}{…}`、`BenchPickPlatformOffset/BenchPickPlatformOffset{m}_{i}{X,Y,D,PickInfoValid}`、`CamPlatAxisPos{CamPlatType,Pos{k}{X[,Y]}}`、`Valid`。缺失的子元素在内存里 `AddElem` 补 0（不落盘）；`PlatType` 必须等于平台类型（XYD=0），否则失败。

`CalibDMcodeParam/DMcodeParam{i}`（i<N，L58725–58989）全可选：SearchShutter、ImageWidth/Height、CalibDMCodeSearchRect/CalibCornersSearchRect{OriginX,OriginY,SizeX,SizeY}（按 int 读，文件存 "25.000000"）、CalibDMCodeGridSize/GridThre、OutputOutPoints、MaxNum、MaxTime(ms)、Mirror、DecodeMethod、AppMode、DiscreteFlag、DistortionFlag、PolarityMode、RectangleFlag、Min/MaxBarSize、SampleLevel、DebugFlag、AdvanceParam/AdvanceParam2、CalibDMCodeRecode。样例 752×480 图、搜索框 (25,25,702,430)、GridThre=16、MaxNum=1、MaxTime=1000、Mirror=2、Polarity=2、Bar 20..500。机器人示教段整段注释掉（L58993–59135）。

**元素顺序**：样例文件里 `ProductSizeInfo` 写在 `OnlineOffsetInfo` 之前（保存函数 L25838/L25853 即此序），而两种加载函数都先找 OnlineOffsetInfo、再"必需地"找 ProductSizeInfo；启动加载失败会触发全部重建（§6），现场却正常 → `vcXMLConfigurator::FindElem` 必然是"同级内按名查找、可回绕"，不是严格向前游标（该类只有头文件 CBBInclude/vsXMLConfigurator.h，无源码，此为推断）。

运行配置差异（30 份 Job.xml 脚本比对，仅 33 个叶子有差异）：1 份 `AlignMaxTime=10、AlignPrecision=0.5/0.5/0.5、ObjectSearchDelayTime=200、ObjectSearchDelayTime2=200、EnableObjectSearchDelayTime2=1、VObjectEnable=1、VObjectOffset0=(8.4738,−8.3101)、Offset1=(−8.2015,−8.3179)`；3 份开检测模式（CheckMode=1、距离检测阈值 200）；2 份记录了 NewTargetDis0≈28.6、NewObjectDis0≈46.0（本次产品实测尺寸）；2 份 EnableBendInspect=1、1 份 BendingInspect=1、1 份 BendPrecisionJudeMode=0。其余全为缺省值。所有样例 `TargetMultiMarkMode/ObjectMultiMarkMode` 的 `nMultiMarkMode=0`、无 `BenchTargetMarkPickInfo`。

### 9. 杂项

- `GetVirtualObjectMarkEnable`（L59197–59214）：若 `m_PlatformOptionInfo.m_bShowVirtualObjectTemplate` 为假，直接把当前产品的 VirtualObjectMarkEnable **改写为 FALSE** 并返回 FALSE；否则返回产品值。调用者含 FVOJ（vsXYDVisionAlign.cpp `SingleCameraAlignerVirtualObjectSearchExFVOJ`）与 `SaveProductDataInfo`（于是保存时会把该值持久化为 0）。
- `SaveUseTimeStatic(nLayer, fmt, …)`：`m_DataRecord.m_bUseTimeStaticsLog` 为真时 vsnprintf 到 1024 字节缓冲（最多 1023 字符），写 `m_CommObj[0].m_cLogUseTimeStatics`（所有工位都写到通信 0 的日志对象）；关闭时恒返回 true。全工程 661 处调用。
- 搜索对话框显示：Post `WM_UPDATE_DISPLAY_IMAGE_DLGSEARCH(nIndex)` → `CDlgSearch` 回调 `UpdateDisplayImage_DlgSearch`：持 `m_vcsResource[nIndex]` 锁，尺寸相同且已有图则 `SetImage(img,FALSE)`（不重置视图），否则 `SetImage(img,TRUE)`；控件首次有图时 `FitImage()`。
- CIM：`UpdateCimDataInfo(nCommIndex)`（仅 vsXYDVisionAlign_Liande.cpp:11420 调用）在 `m_bStopNow` 或线程挂起时跳过；刷新 精度 `GetAlignerPrecision()`、TOL[0]=CheckInfo_0.ObjectDisThreshold、TOL[1]=CheckInfo_0.TargetDisThreshold、产品序号(1 基)、软件版本；`SetCurrentCimData` 只在数据 `!=` 旧值时置 `m_bCimDataSendThreadStart[n]=TRUE`；`nCommIndex>1` 一律忽略。

## 接口与调用关系

本范围调用：
- `m_ErrCodeInfo.GetString`（VisionAlignErrCode.h:560）、`SetStatusBarInfo`/`PostMessageUpdateStatusBarInfo`/`AddWarningInfo`（L50165）、`m_pAlignerTool->GetAlignErrInfo1`（vsAlignTool10/vsBaseAlignTool.cpp:41802）。
- `GetTargetMultiMarkMode`/`GetObjectMultiMarkMode`、`GetRepoAlnTarget/ObjectSearchTool`、`GetAlnTarget/ObjectSearchResultNumber`（L44372/L44908）、`GetAlnObjectSearchResults`（L44883）、`GetPlatformOptionInfo`、`CMarkImagePos::SetMarkImagePos`。
- `m_cVisionAlignGui.SetPosGuiInvisible/SetPosSearchResult`、`ExeSaveVDBFile`、`SnapSearchImage(vector)`（第 1–5 段）。
- `CTotalProductData/CTotalCalibData::AddItem/SetProductIndex/SetCalibIndex/AddLastChdIndex/…`、`Save{Product,Calib}DataInfo`（L25561/L20446）、`SaveTotal*DataInfo`。
- `vcXMLConfigurator`（CBBInclude/vsXMLConfigurator.h）、`CAlignerParam` 的各 Set*（vsAlignTool10/vsAlignToolParam.cpp）、`CCalibratedInfo::SetPlatformTransferH/H1/H2/H3`、`m_result.SetNonlinearProjectResult`。
- `CimDataSendProcess`（vsXYDVisionAlign.cpp）。

调用本范围：
- SearchProcess_* ← `vcBaseVisionAlign::SearchProcess`（L45325、L45516、L45542、L45547）。
- *_MultiMark ← FTGT/FTGC/FOBJ/FOBC（vsXYDVisionAlign.cpp 14589…22316）及 vsXYDVisionAlign_Liande.cpp。
- ShowAlignErrInfo ← 51 处对位指令（FSOL 7、FWEL 7、FAAL_BendAlign 4、FVAL 4、FACOAfterSearch 3 …）；SetErrCodeProcTime ← 69 处。
- SetErrCodeTypeWithManualMark ← `ExcuteManualSearch`（L49256/49271/49287）。
- RecvManualTriggerCmd ← `vcXYDVisionAlign::WorkThread`（vsXYDVisionAlign.cpp:1327）；ManualTriggerCmd ← DlgManualTriggerCmd.cpp 10 处。
- Init*/ReSetTotalDataInfo ← `CVisionASMDlg`（VisionASMDLG.cpp:4411/4426/4431）。
- LoadProductDataInfo(int) ← DlgSysKindAlignView.cpp:3876/4614、DlgKindAlignSetting_CheckMode.cpp:1311/1364；LoadCalibDataInfo(int) ← DlgSysKindCalibSetting.cpp:2086/3025。
- CimDataSendThread ← `CreateWorkThread`（vsXYDVisionAlign.cpp:30857/30867）。

## 复刻要点

1. **7100 系列与 ErrCode 位掩码只用于界面/报警列表，不得写进 PLC 结果寄存器**；PLC 结果码以各指令 Report 函数为准（其它分片）。界面文字格式："[位置i+1]…<流程>[<码>]"，成功"<流程>[耗时:Nms]"。
2. 多标记点 Mode2 的虚拟第二点：沿 Mark 角度 θ（度）平移 **100 像素**，角度不变，并强制该位置 succeed=TRUE。Mode1 映射表（§3）须逐字复刻，尤其 4 位置时**起始位置被 aux[0] 覆盖**、2 位置时起始位置保留主点。工具类型白名单：2 位置 {101,105}，4 位置 {105}。
3. 忽略重复拾取：严格小于、X 与 Y 同时满足、像素单位、缓存只在 FALP 失败或"最后一片"时清空；结果数 = 未重复数，所有位置都为 1 即发换盘（`ReportAlignResultNumberFALP(…,1)`）。
4. 精度判据（对位库）：类型 0 比产品偏差、1 比平台偏差，三轴同时 `|Δ| ≤ P`。
5. 若 Quartz 需要**写出 BetterVision 兼容的 Job.xml/JobCalib.xml**（例如回切 BV）：上表所有 R 键都必须存在，否则 BV 启动时 `LoadTotalProductDataInfo` 失败 → `InitTotalProductDataInfo` 以缺省值**重建并覆盖全部产品文件**（§6）。CamPlatType/PlatType 必须与平台配置一致。读 BV 文件时按名查找即可，不依赖元素顺序。
6. 文件编号 `%03d`(索引+1)；`TargetMultiMarkMode`/`ObjectMultiMarkMode` 只在启动全量加载时读取，界面"取消修改"不会回滚这两项。
7. 手动触发帧：`0x02 + 指令 + 空格 + 参数… + 0x03`，只投递给通信 0，等待 1 s 超时后线程休眠 `PLC_QUERY_PERIOD_TIME` 再等。
8. 虚拟对象：平台选项"显示虚拟对象模板"未开时，产品的虚拟对象开关会被强制清零并在下次保存时落盘。

## 疑点与缺陷

1. `ShowAlignErrInfo` 连调两次 `GetString`，第二次固定 `nLanguage=0`（L54164–54165）→ 英文界面下对位失败信息仍是中文。
2. `LoadCalibDataInfo(int)` 在 `LoadFailed:` 也 `return TRUE`（L56037），部分加载被当成功；2 参版本失败返回 FALSE（L20442）。
3. `AlignOffset{n}/Tip` 缺失时先赋 "---" 再被 `strTip = GetElemData()` 无条件覆盖（L56330–56334），实际取到的是当前元素（D）的文本。
4. `NewTargetDis0..5`/`NewObjectDis0..5`（L56517–56669）、`EnableAxisMoveLimit`、`MaxMoveX/Y/D`（L57570–57596）都是"缺失→赋缺省→仍然 GetElemData 覆盖"，缺省值无效，缺失时可能读到上一个元素的值（取决于 vcXMLConfigurator 失败后的游标语义）。
5. 拾取信息 `CamPlatAxisPos` 的循环上界用了刚被 `CamPlatType` 覆盖的 `nData`（L58207→L58215）：SepX 只读 Pos0、SepXY 只读 Pos0/Pos1，与保存端按位置数写（L26163）不一致；2 参版本同病（L23158）。
6. `GetVirtualObjectMarkEnable` 先 `alginParam->SetVirtualObjectMarkEnable` 再判空（L59205 早于 L59208）；且 getter 带写副作用。
7. `vnPosIndex1.size() < 0`（size_t 永假，L54604/54635/54668/54699/54730/54763）是死判断。
8. `SetErrCodeType(eType, vector)` 向量为空时连错误码都不写（L54005–54008），调用者若传空集合会丢失错误。
9. 目标 Mode1 4 位置分支、对象 Mode1 4 位置分支把起始位置主点覆盖为 aux[0]（L54279–54286、L54383–54390）——若矩形工具 aux[0] 不是第一个角点会错位，疑为有意但无注释。
10. `ReSetTotalDataInfo` 仅补大品种的分支（L55037–55069）没有 `AddLastChdIndex/AddCalibLastChdIndex`，与另一分支（L55025–55026）不对称，可能导致"上次子产品索引"表比大品种数短。
11. `SearchProcess_OmitRePick` 中 `pAlignerParam`（L54568）未使用；失败分支把位置 1 也写成 FALSE/0，但没有清 `m_vnObjectSearchResultNumber`，残留上一轮的计数。
12. `UpdateCimDataInfo` 未检查 `pCurProductData` 为空（L59342–59344）；`m_pCimData` 用 `p` 前缀却是值对象。
13. OnlineOffsetInfo 的 `dRatioOffsetX/Y/D` 缺失缺省 1（L57034），而类构造缺省 0.7（vsAlignToolParam.h:571），两处缺省不一致。
14. 范围外顺带：`m_hManualTriggerCmdEvent` 用 `DeleteObject` 释放（L919），应为 `CloseHandle`。
