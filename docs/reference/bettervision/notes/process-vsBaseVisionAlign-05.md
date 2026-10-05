# process-vsBaseVisionAlign-05 视觉对位基类（搜索线程、存图/VDB、轴位缓存、折弯检测、点胶示教、通信参数、标定日志）第 5/6 段

> 范围：`VisionASM10/vsBaseVisionAlign.cpp` 第 44805–53988 行（全部逐段读完）。
> 起点 44805 落在 `ExecuteAlnObjectSearch`（44744 起）的尾部；终点 53988 恰为 `SetErrCodeCmd` 的结束花括号。
> 本段**不直接解析 PLC 指令**，它是各指令处理函数（在 `vsXYDVisionAlign*.cpp`）调用的"下层服务"：每工位搜索线程、模板候补循环、标记点结果槽、存图、轴位缓存、对位参数设定、通信锁、折弯检测判定、点胶示教打包等。下文"涉及指令"一栏均为 grep 到的真实调用者。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseVisionAlign::ExecuteAlnObjectSearch（尾部） | 44744–44843（本段 44805–44843） | 用对象工具在 `m_vImageSearch[nPos]` 上 Search；失败/成功都把 `m_bIsUse_ObjectSearch[nPos]` 清 FALSE |
| vcBaseVisionAlign::GetCalibSearchResult | 44846–44861 | 取当前产品标定对象工具第 0 个结果 |
| vcBaseVisionAlign::GetAlnObjectSearchResult | 44863–44878 | 取对象工具 (pos,pat) 第 0 个结果 |
| vcBaseVisionAlign::GetAlnObjectSearchResults | 44883–44904 | 取对象工具全部结果（0..GetResultNum-1） |
| vcBaseVisionAlign::GetAlnObjectSearchResultNumber | 44908–44924 | 对象工具结果个数 |
| vcBaseVisionAlign::ExecuteAlnVirtualObjectSearch | 44927–44955 | 虚拟对象工具搜索（图像无效/工具空即失败） |
| vcBaseVisionAlign::GetAlnVirtualObjectSearchResult | 44958–44973 | 虚拟对象工具第 0 个结果 |
| vcBaseVisionAlign::SearchThread | 44975–44992 | 线程入口：取 `CSearchObject` 的 owner/pos，转 SearchProcess |
| vcBaseVisionAlign::SearchProcess | 44995–45915 | **每工位搜索线程主循环**：按 `m_vsmSearchMode[pos]` 分 8 种模式执行候补搜索、写结果槽、存图、置 SearchEnd 事件 |
| vcBaseVisionAlign::SaveSearchNGImage | 45917–46226 | 各模式失败图命名与保存（滚动计数） |
| vcBaseVisionAlign::SaveSearchAllImage | 46228–46559 | 各模式"全部存图"（同步方式 type=0） |
| vcBaseVisionAlign::SaveImage | 46561–46633 | 按配置改扩展名、磁盘占用闸、写图 |
| vcBaseVisionAlign::SaveImageThread | 46636–46653 | 存图线程入口 |
| vcBaseVisionAlign::SaveImageProcess | 46655–46939 | 每工位存图线程（type=1 异步存全部图） |
| vcBaseVisionAlign::StartSaveImage | 46941–46947 | 拷贝搜索图到 `m_vSaveImage`，复位事件，置启动标志 |
| vcBaseVisionAlign::WaitSaveImage | 46950–46969 | 30 ms 轮询等存图事件，`m_bStopNow` 可中断 |
| vcBaseVisionAlign::SaveVDBImageThread | 46971–46976 | VDB 存储线程入口 |
| vcBaseVisionAlign::SaveVDBImageProcess | 46978–47090 | VDB 队列消费者（磁盘闸 + 按格式写） |
| vcBaseVisionAlign::InitTargetPlatformAxisPos | 47092–47144 | 分配目标平台轴位：普通 / 多目标 / 多标定扩展 |
| vcBaseVisionAlign::UnInitTargetPlatformAxisPos | 47148–47195 | 释放上述三组 |
| vcBaseVisionAlign::InitCrossBenchTargetPlatformAxisPos | 47198–47208 | 分配十字基准轴位 |
| vcBaseVisionAlign::UnInitCrossBenchTargetPlatformAxisPos | 47210–47221 | 释放十字基准轴位 |
| vcBaseVisionAlign::InitObjectPlatformAxisPos | 47223–47257 | 分配对象平台轴位 + 扩展 |
| vcBaseVisionAlign::InitObjectCamAxisPos | 47260–47292 | 分配对象相机轴位 + 扩展 |
| vcBaseVisionAlign::InitTargetCamAxisPos | 47295–47327 | 分配目标相机轴位 + 扩展 |
| vcBaseVisionAlign::InitObjectCamAxisPlatformAxisPos | 47330–47362 | 分配"对象拍照时相机轴对应的平台轴位" + 扩展 |
| vcBaseVisionAlign::InitTargetCamAxisPlatformAxisPos | 47366–47400 | 同上（目标） |
| vcBaseVisionAlign::UnInitObjectPlatformAxisPos | 47402–47432 | 释放对象平台轴位 + 扩展 |
| vcBaseVisionAlign::UnInitObjectCamAxisPos | 47433–47456 | 释放对象相机轴位 + 扩展 |
| vcBaseVisionAlign::UnInitObjectCamAxisPlatformAxisPos | 47458–47480 | 释放 |
| vcBaseVisionAlign::UnInitTargetCamAxisPos | 47481–47503 | 释放 |
| vcBaseVisionAlign::UnInitTargetCamAxisPlatformAxisPos | 47504–47526 | 释放 |
| vcBaseVisionAlign::SetTempTargetPlatformAxisPos | 47528–47559 | 缓存目标拍照时平台 XYD 轴位到槽 pos（扩展槽写入已注释） |
| vcBaseVisionAlign::SetTempTargetCamAxisPos | 47561–47581 | 缓存目标相机 XY 轴位 |
| vcBaseVisionAlign::SetTempObjectCamAxisPlatformAxisPos | 47583–47603 | 缓存对象拍照时"相机轴-平台轴位" |
| vcBaseVisionAlign::SetTempCrossBenchTargetPlatformAxisPos | 47605–47626 | 缓存十字基准拍照平台轴位 |
| vcBaseVisionAlign::SetTempObjectPlatformAxisPos | 47628–47659 | 缓存对象平台轴位，并同时写 `_MultiEx[当前扩展号]` |
| vcBaseVisionAlign::SetTempObjectCamAxisPos | 47661–47681 | 缓存对象相机 XY 轴位 |
| vcBaseVisionAlign::SetTempTargetCamAxisPlatformAxisPos | 47683–47703 | 缓存目标拍照"相机轴-平台轴位" |
| vcBaseVisionAlign::AddAllGuiCalibrateGraphicsToDisplay | 47706–47718 | 所有工位挂标定图形 |
| vcBaseVisionAlign::RemoveAllGuiCalibrateGraphicsFromDisplay | 47719–47731 | 所有工位摘标定图形 |
| vcBaseVisionAlign::AddGuiCalibrateGraphicsToDisplay | 47733–47798 | 把 6 类标定图形按 `Gui_Pos%d_Calibrate…%d` 名挂进静态容器 |
| vcBaseVisionAlign::RemoveGuiCalibrateGraphicsFromDisplay | 47800–47853 | 按同名规则摘除 |
| （注释掉的旧版 Add/Remove…） | 47855–47959 | 死代码，名字不带 Pos 号 |
| vcBaseVisionAlign::ShowGuiCalibrateGraphics | 47961–48033 | 显示：按各自 `m_vbShow…` 显隐；隐藏：先把 `m_vbShow…` 全清 FALSE |
| vcBaseVisionAlign::ShowAllGuiCalibrateGraphics | 48034–48045 | 每工位 PostMessage 刷新标定图形 |
| vcBaseVisionAlign::PostMessageSaveVDBFile | 48048–48064 | 每工位投 `WM_SAVE_VDB_FILE`（wParam=pos, lParam=mode） |
| vcBaseVisionAlign::PostMessageSaveVDBFileResult | 48066–48095 | 先记 OK/NG 到 `m_bObjSearchResult/m_bTarSearchResult`，再投 `WM_SAVE_VDB_FILE_RESULT` |
| vcBaseVisionAlign::SaveSearchVDBFile | 48098–48266 | 按模式拼 VDB 文件名（不分 OK/NG） |
| vcBaseVisionAlign::SaveSearchVDBFileResult | 48268–48546 | 按模式+结果拼 VDB 文件名（`VDB文件\OK\` / `\NG\`） |
| vcBaseVisionAlign::SaveVDBFile | 48549–48841 | 组装 scVDB（图+可见图形+文字坐标换算）并同步写或入线程队列 |
| （注释掉的旧版 SaveVDBFile） | 48842–49071 | 死代码 |
| vcBaseVisionAlign::PostMessageUpdateGuiCalibrateTargetGraphics | 49073–49083 | 投 `WM_UPDATE_CALIBRATE_TARGET_GRAPHIC` |
| vcBaseVisionAlign::SaveVDBFileFunc | 49085–49104 | 选显示窗口（ShowMode=1 时换算相机号）再 SaveSearchVDBFile |
| vcBaseVisionAlign::SaveVDBFileFuncResult | 49106–49125 | 同上，带结果版 |
| vcBaseVisionAlign::ExeSaveVDBFile | 49127–49154 | 投消息异步存 / 或每工位先 Sleep(max(延时2,50ms)) 再同步存 |
| vcBaseVisionAlign::ExeSaveVDBFileResult | 49156–49183 | 同上，带结果版 |
| vcBaseVisionAlign::StopNow | 49186–49189 | 置 `m_bStopNow`（各等待循环的中止开关） |
| vcBaseVisionAlign::ExcuteCalibManualSearch | 49225–49241 | SendMessage `WM_CALIB_MANUAL_SELECT_MARK`（wParam=MAKELONG(pos,move)） |
| vcBaseVisionAlign::ExcuteManualSearch | 49243–49303 | 对失败工位 SendMessage `WM_OBJ_TAR_MANUAL_SELECT_MARK` 让人工点选 |
| vcBaseVisionAlign::ExecuteManualSearchMark | 49306–49309 | 记录手动搜索模式 |
| vcBaseVisionAlign::SinglePlatformProductManage | 49312–49315 | 置 `m_bExecuteProductManage` |
| vcBaseVisionAlign::SetAlignerPrecision | 49318–49340 | 写产品+对位工具精度，存盘 |
| vcBaseVisionAlign::SetAlignerMaxTime | 49343–49365 | 写最大对位次数，存盘 |
| vcBaseVisionAlign::SetCurAlignerOffsetIndex | 49367–49389 | 写当前补偿索引，存盘 |
| vcBaseVisionAlign::SetCurAlignerOffset | 49391–49415 | 写补偿索引与补偿值，存盘 |
| vcBaseVisionAlign::GetCalibTargetMarkPatternMode | 49418–49427 | 当前产品关联靶标模式（默认单模板单 Mark） |
| vcBaseVisionAlign::GetCalibMarkPatternMode | 49429–49439 | 当前标定的标定模式（空则报 6000 并返回传统） |
| vcBaseVisionAlign::GetProductCalibTargetMarkPatternMode | 49443–49455 | 指定产品的关联靶标模式 |
| vcBaseVisionAlign::SetAlignCheckInfo(CAlignCheckInfo) | 49459–49493 | 写检查信息到"当前扩展号"并存盘 |
| vcBaseVisionAlign::SetAlignCheckInfo(CAlignCheckInfo,int) | 49494–49530 | 写检查信息到指定索引并存盘 |
| vcBaseVisionAlign::GetProductAlignerParam | 49532–49547 | 当前产品 `m_pAlignerParam`（失败返回 FALSE=NULL） |
| vcBaseVisionAlign::GetObjectMultiMarkMode | 49549–49561 | 对象多标记点模式 |
| vcBaseVisionAlign::GetTargetMultiMarkMode | 49563–49575 | 目标多标记点模式 |
| vcBaseVisionAlign::SetTempTargetMarkSearchResults_MultiEx | 49577–49590 | 把 `m_mpTargetMarkImagePos` 复制进扩展槽（参数被忽略） |
| vcBaseVisionAlign::SetTempObjectMarkSearchResults_MultiEx | 49592–49604 | 同上（对象） |
| （注释掉的 PackAndAddCommSimpleInfo / SetMultiEX…WithCombinationCode） | 49606–49821 | 死代码：STX/ETX 包、组合码 99–103 分组规则 |
| vcBaseVisionAlign::GetDataRecordDirectory | 49824–49827 | 返回 `m_strDataRecord` |
| vcBaseVisionAlign::GetShareCommInfoArray | 49829–49832 | 返回共享通信表指针 |
| vcBaseVisionAlign::AddPlatShareComm | 49835–49838 | 登记平台共享通信 |
| vcBaseVisionAlign::GetShareCommType | 49840–49843 | 本平台共享类型 |
| vcBaseVisionAlign::IsShareCommCurPlatform | 49845–49848 | 当前通信轮到本平台？ |
| vcBaseVisionAlign::ShareCommNextPlatform | 49850–49857 | 共享通信轮转到下一平台 |
| vcBaseVisionAlign::IsShareCommPlatformParalle | 49859–49888 | 共享通信是否并行 |
| vcBaseVisionAlign::LockShareComm | 49890–49908 | 进多通信临界区 + 并行时锁平台索引 |
| vcBaseVisionAlign::UnlockShareComm | 49910–49926 | 对称解锁 |
| vcBaseVisionAlign::GetSysPlatformIndex | 49928–49936 | 平台号（无信息 -1） |
| vcBaseVisionAlign::SetVisionAlignOther | 49940–49943 | 设另一个平台对象 |
| vcBaseVisionAlign::GetVisionAlignOther | 49946–49949 | 取另一个平台对象 |
| vcBaseVisionAlign::SetComm | 49953–49956 | 设通信指针 |
| vcBaseVisionAlign::GetComm | 49959–49962 | 取通信指针 |
| vcBaseVisionAlign::SendMessageTimeOutUpdateChangeProductSetDisplay | 49965–49982 | 切品种时把工具挂显示/删工具交主线程（1–6 直接返回 TRUE） |
| vcBaseVisionAlign::UpdateChangeProductSetDisplay | 49984–50131 | 主线程执行：1 标定/2 目标/3 对象/4 虚拟/5 关联/6 检测 SetDisplay；7 删产品工具；8 删标定工具 |
| vcBaseVisionAlign::CommShakeHands | 50134–50137 | 空实现，恒 FALSE |
| vcBaseVisionAlign::AddWarningInfo | 50165–50214 | 报警队列（错误码 "0" 不记），写 warning 日志 |
| vcBaseVisionAlign::InitAlignerSizeInfo | 50216–50226 | 从运行界面拷对象/目标尺寸信息 |
| vcBaseVisionAlign::CalibrateParam_LogRecord | 50242–50461 | 标定参数（镜像/旋转/平台类型/方向/步长/求精）写标定过程日志 |
| vcBaseVisionAlign::CalibrateResult_LogRecord | 50463–51881 | 按平台类型分析 12 点标定图像坐标并输出 H 矩阵、像素当量、视野、象限诊断 |
| vcBaseVisionAlign::HideObjTarGuiResultInSpect | 51883–51895 | 显隐对象/目标结果图形 |
| vcBaseVisionAlign::GetAlnSearchPatIndex | 51897–51929 | 按模式取成功模板号 |
| vcBaseVisionAlign::GetAlnSearchResult | 51931–51950 | 取 `m_vbSearchSucceed[pos]` |
| vcBaseVisionAlign::PostMessageShowMutiTargetImagePosToDisplay | 51952–52034 | 多目标结果显示（分离时用全部工位，否则前 nPosNum） |
| vcBaseVisionAlign::CheckProductDataCalibDataConsistency | 52036–52047 | 转调配置一致性检查（无配置视为通过） |
| vcBaseVisionAlign::SetParamToXYDCommProtocol | 52049–52077 | 下发参数顺序/协议/寄存器类型/数据类型，变化则重开通信 |
| vcBaseVisionAlign::SetParamCommRegAddr | 52079–52103 | 下发寄存器地址（二维码/AOI 补偿/CIM/读写对象/读相机轴） |
| vcBaseVisionAlign::GetParamCommRegAddr | 52105–52113 | 取寄存器地址配置 |
| vcBaseVisionAlign::ChangeCommType | 52115–52173 | 切串口/网口；共享目标平台直接复用对方 comm |
| vcBaseVisionAlign::ReInitComm | 52175–52178 | = InitComm |
| vcBaseVisionAlign::IsAxisMoveOverRun | 52180–52214 | 平台移动量上下限判定（超限报 7002） |
| vcBaseVisionAlign::ConvertXYD2UvwrAndJudge | 52217–52398 | UVWR 换算判定——函数体全注释，恒 FALSE |
| vcBaseVisionAlign::GetWholeCalibCacuPos | 52400–52409 | 全局靶标标定"计算旋转中心用的位置号" |
| vcBaseVisionAlign::GetWholeCalibCacuPosEnable | 52412–52421 | 是否启用上项 |
| vcBaseVisionAlign::ExecuteCalibrateWholeDmcodeMarkPosInfo（XYD/XD/YD 版） | 52424–52439 | 把走位搜索结果 + 二维码图像点/靶标点交给对位工具 |
| vcBaseVisionAlign::ExecuteCalibrateWholeDmcodeMarkPosInfo（XYPD 版） | 52442–52458 | 同上带 nMarkType |
| vcBaseVisionAlign::ExecuteCalibWholeDmCodeBoardImgToBoard | 52462–52479 | 建图像→靶标映射（失败 6001） |
| vcBaseVisionAlign::ExecuteCalibrateWholeDmcodeBoardBoardToPlat | 52482–52500 | 建靶标→平台映射（失败 6002） |
| vcBaseVisionAlign::ExecuteCalibWholeDmCodeBoard | 52504–52519 | 计算旋转中心（拾取单相机自动复制标定时特殊处理） |
| vcBaseVisionAlign::ExecuteGitCommit | 52521–52547 | 调试用 git 批处理（nEnable 恒 0，死代码） |
| vcBaseVisionAlign::BendingCircleProcessInfo | 52549–52611 | 折弯圆半径检测（判定条件写反，见缺陷） |
| vcBaseVisionAlign::BendingAlignProcessInfo | 52613–53077 | **折弯检测 10 项判定**（Lx/Rx/Ly/Ry/左右距/目标尺寸/对象尺寸/Lx−Rx/Ly−Ry） |
| vcBaseVisionAlign::GetBendInspectResult | 53079–53082 | 拷贝折弯结果 |
| vcBaseVisionAlign::PostMessageUpdateBendingProcessInfo | 53084–53092 | 投 `WM_UPDATE_BEND_INSPECT_RESULT` |
| vcBaseVisionAlign::PostMessageUpdateBendingCircleInfo | 53094–53102 | 投 `WM_UPDATE_BEND_CIRCLE_RESULT` |
| vcBaseVisionAlign::PostMessageUpdateBendingDetalInfo | 53105–53113 | 投 `WM_UPDATE_BEND_DETAL_RESULT` |
| vcBaseVisionAlign::VisionInspectBendRecord | 53116–53308 | 折弯检测 CSV：`D:\VisionASMLog\[yyyy_mm_dd]\Platform%d_Bend_Inspect.csv` |
| vcBaseVisionAlign::GetPlatformOffsetFromImageOffset | 53312–53321 | 图像偏移→平台偏移（转对位工具） |
| vcBaseVisionAlign::LoadGluePathPlanInfo | 53329–53332 | 基类空实现 FALSE |
| vcBaseVisionAlign::SaveGluePathPlanInfo | 53334–53338 | 基类空实现 FALSE |
| vcBaseVisionAlign::InitCurVisionGluePath | 53341–53411 | 点胶平台加载当前（及同大类其他小类）产品胶路 |
| vcBaseVisionAlign::UpdateCurVisionGluePath | 53413–53456 | 每产品只初始化一次：加载胶路→打包示教信息 |
| vcBaseVisionAlign::SetAlignParamGlueTeachInfo | 53459–53529 | `CGluePathTool` → `CGlueTeachInfo` → 写入对位参数，并同步到对位工具 |
| vcBaseVisionAlign::ExecuteCameraToGlue | 53532–53545 | 相机到胶针偏移计算（转对位工具） |
| vcBaseVisionAlign::ExecuteBenchMarkGlue | 53548–53561 | 点胶示教（转对位工具），成功后回写产品参数 |
| vcBaseVisionAlign::GetObjectPlatformPos | 53564–53571 | 对位工具中的对象平台位 |
| vcBaseVisionAlign::GetObjectMarkPlatformPos | 53573–53576 | 对象 Mark 点胶平台坐标 |
| vcBaseVisionAlign::GetTargetPlatformPos | 53578–53586 | 对位工具中的目标平台位 |
| vcBaseVisionAlign::GetTargetMarkSearchResults | 53589–53598 | 对位工具中的目标 Mark 图像结果 |
| vcBaseVisionAlign::IsCameraOnlineStatus | 53600–53608 | 相机状态 == ePTGrabOK |
| vcBaseVisionAlign::IsPosCameraOnlineStatus | 53610–53614 | 工位→相机号→在线 |
| vcBaseVisionAlign::GetCameraOnlineStatus | 53617–53626 | 越界视为 ePTGrabOK |
| vcBaseVisionAlign::UpdateCameraOnLineInfo | 53628–53682 | 相机状态→错误码 3001/3002/3003 或 OK |
| vcBaseVisionAlign::ExecuteManualSelectMark | 53685–53914 | 主线程弹手动选点对话框（对象/目标/折弯两点） |
| vcBaseVisionAlign::ExecuteCalibManualSelectMark | 53916–53968 | 标定手动选点对话框 |
| vcBaseVisionAlign::InitErrCode | 53971–53983 | 清错误码与状态栏 |
| vcBaseVisionAlign::SetErrCodeCmd | 53985–53988 | 记录错误码所属指令号 |

（共 141 个完整函数 + 1 个函数尾部；另有 4 处整块注释死代码已列出。）

## 工作原理

### 1. 每工位搜索线程状态机（SearchProcess 44995–45915）

线程数 = 工位数，每线程只服务一个 `nPosIndex`。外部（`SearchMark`，同文件 39718 起，不在本段）的握手：

1. 调用方对每个参与工位：`m_vsmSearchMode[pos]=模式`、`m_vbSearchEnd/Finished=FALSE`、`ResetEvent(m_vhSearchEndEvent[pos])`；然后统一置 `m_vbSearchStart[pos]=TRUE`；再 `WaitForMultipleObjects(全部,TRUE,120ms)` 轮询，`m_bStopNow` 可中止（39741–39780）。
2. 线程循环（45005–45914）：
   - 若 `m_bSuspendWorkThread[0]` 为真 → 记 `m_vbSearchThreadSuspended`，Sleep(1) 继续（45008–45013）。
   - 见 `m_vbSearchStart[pos]` → 立即清 FALSE（45017）；若"保存全部图 且 存图方式=1（线程存图）"先 `StartSaveImage(pos)`（45019–45022）。
   - 按模式执行（下节），每个分支结尾**统一顺序**：设 `m_vbSearchSucceed[pos]` → 写结果槽 `m_mp…MarkImagePos.SetMarkImagePos(pos, ok, cp)` → NG 存图 → 全部存图 → `m_vbSearchEnd[pos]=TRUE` → `SetEvent(m_vhSearchEndEvent[pos])` → `m_vbSearchFinished[pos]=TRUE`。
   - switch 后若存图方式=1，`WaitSaveImage(pos)` 阻塞直到存图线程置事件（45905–45908）。**注意：SearchEnd 事件已在存图前发出**，调用方不会被存图拖慢，但本线程下一次搜索要等存图完成。
   - 每圈 Sleep(1)（45913）。

调用方只看 `m_vbSearchSucceed[pos]` 与结果槽；失败时 cp 一律清 0（检测模式例外，见下）。

### 2. 候补模板循环（所有对位类模式通用）

对 `nPat = Start..End`（闭区间，`m_vn{Target|Object|VirtualObject|CalibTarget|Inspect|Calib}SearchStart/EndPatIndex[pos]`，由各指令处理函数设定，如 FTGT 在 `vsXYDVisionAlign.cpp:14634–14781` 按候补使能/指令参数设区间）：

- 目标/对象/检测：`nPat>0` 且该候补未启用（`GetAln…SearchCandidatePatEnable(nPat)`，取自产品 `AlignerParam::Get…CandidateOffsetEnable`）→ 跳过（45287、45489、45799）。**模板 0 永远参与**。
- 虚拟对象、关联靶标、标定传统模式：不检查候补使能，全区间依次试（45654、45722、45147）。
- 首个 Search 成功即 break，`nSuccessPatIndex=nPat`，结果取该工具第 0 个结果 `m_vSeachResults[pos]`。cp 复制 X、Y、Angle 以及辅助点数组 `m_vdAuxiliaryPosX/Y/Angle`。
- 成功：`m_vn…SuccessPatIndex[pos]=nPat`；失败：`=nStartPatIndex`（不是 -1）。
- 目标/对象成功额外记录 `m_vn…SearchResultNumber[pos]=工具结果个数`（45319、45535）；失败分支不更新（保留旧值）。

候补模板号随后被对位库用来选"候补补偿量"，所以复刻时成功模板号要原样回传。

### 3. 各模式执行细节

**eCalibSearch（标定走位搜索，FCLB/FCBS 走位时）45030–45208**
- 若标定模式为二维码（`eCalibUseDmCode`）或全局二维码靶标（`eWholeDmcodeBoardCalib`）：`ExecuteAlnCalibTargetDmCodeSearch(pos)` 取角点图像坐标 `vImagePos` 与板上标签坐标 `vBoardPos`，存入 `m_mpDmCodeImagePos/BoardPos`。
  - 第一个标定位置（`m_bIsFirstCalibPos`）：取图像中心 \(c=(W/2,H/2)\)，用对位库 `ConvertSrcPosToDstPos(vImagePos→vBoardPos, c, TRUE, pos)` 求板上坐标 \(b_0\) 存 `m_vDmCodeCalibBoardPos[pos]`；cp=图像中心（45041–45076）。
  - 后续位置：反向 `ConvertSrcPosToDstPos(vBoardPos→vImagePos, b_0, FALSE, pos)`，得到同一板点在当前图中的像素位置作为 cp（45077–45105）。
  - 含义：用"板上固定一点"做虚拟 Mark，跟踪它在每次走位后的像素坐标——这就是二维码标定把整板角点压成一个 Mark 的方法。映射失败则该位失败、cp 清零。
  - 失败存 NG；保存全部图时直接 `SaveSearchAllImage`（不看存图方式）。
- 否则传统模板：候补循环 `ExecuteCalibTargetSearch` → `GetCalibTargetSearchResult`，写 `m_mpCalibMarkImagePos`。

**eCalibWholeDmcodeBoard（全局靶标：图像→靶标映射用的二维码搜索）45211–45225**：仅当模式为全局靶标时执行二维码搜索，结果仅置 `m_vbSearchSucceed`；随后置事件并投递隐藏标定图形消息。

**eTargetSearch（FTGT/FTGC/FGTC/FCNO/FGTW/FGTP 等）45226–45396**
1. 若平台选项 `m_bRecordCamFixMarkPos` 且候补 4 **未**启用：用模板 4 做"相机固定标记点"搜索，结果写 `m_mpFixTargetMarkImagePos`（失败写 0 和 FALSE），并写搜索日志 `TargetFixMarkPos %d ( %.2f, %.2f )`（45230–45274）。即**模板槽 4 被挪作固定参考 Mark**。
2. 候补循环（45285–45297）；`bSync=GetTargetCandidateSyncEnable()` 读了但本段未使用（45278）。
3. 成功：写 `m_mpTargetMarkImagePos`，再调 `SearchProcess_TargetMultiMarkMode(pos,pat,cp)`（54206，第 6 段）处理多标记点（2v2 区域几何多标记/线圆、4v4 矩形工具）。
4. 失败：结果取"区间末模板"的结果，cp 的 XYθ 清 0 但**辅助点数组保留**末模板的值（45330–45336）。
5. 若 `m_bIsExecuteSizeCheck`（尺寸验证）或 `m_bIsExecuteFixTargetCheck`（目标固定验证）则无论成败都另存一张 `AlignTool\…_TargetSizeCheck_CH%02d_Times%03d.bmp` 等（45363–45386）。

**eObjectSearch（FOBJ/FOBC/FTOC/FCNT/FGAP 等）45397–45645**
1. 固定标记点（模板 4）同上，写 `m_mpFixObjectMarkImagePos`、日志 `ObjectFixMarkPos`。
2. **十字中心基准**：每次对象搜索都用模板 0 调 `ExecuteAlnCrossBenchSearch(pos,0,result)`，结果写 `m_mpCrossBenchMarkImagePos`（45453–45479）。
3. 候补循环 `ExecuteAlnObjectSearch`。
4. 成功分支：
   - 拾取平台（`m_bPlatformPick`）且拾取相机为分离固定/共享 XYD、`m_bOmitRePickObjectEnable`、对象多标记点启用、pos==0 → `SearchProcess_OmitRePick`（54448）：跳过已拾取失败过的产品（只看第一个 Mark 是否出现过、并结合换盘信号）。
   - 否则写 `m_mpObjectMarkImagePos`、成功模板号、结果数；pos==0 且拾取 → `SearchProcess_PickMultiMarkMode`；pos==0 且非拾取且多标记模式 1/2 → `SearchProcess_ObjectMultiMarkMode`。
5. 失败分支与目标相同（保留辅助点）。
6. 验证存图：尺寸验证、目标固定验证、`m_bEnableCalibrateCheckByAxisMoveOption`（标定走位验证尺寸）各一种文件名（45602–45636）。

**eVirtualSearch 45646–45711**：虚拟对象候补循环，写 `m_mpVirtualMarkImagePos`。

**eCalibTargetSearch（关联/靶标）45712–45775**：`ExecuteAlnCalibTargetSearch` 候补循环，写 `m_mpCalibTargetMarkImagePos`；全部存图不看存图方式。

**eInspectSearch（检测，FCHB/折弯检测等）45776–45869**
- `bInspectSearchCandidate = AlignerParam::GetInspectCandidateEnable()`；循环中记 `nLastPatIndex`=最后一个"工具存在且候补启用"的模板号。
- 失败时与其它模式不同：结果取 `nPat-1`（循环结束时即 End）模板的结果，**cp 保留该结果的 XYθ**（不清零），`m_vbSearchSucceed=FALSE`；成功模板号先赋 `nLastPatIndex` 随后又被 `nStartPatIndex` 覆盖（45839、45850）。

**eAutoCalibTargetSearch 45870–45899**：关联靶标模式为 `eDmCodeCalib/eFixCoordinateDmCodeCalib` → 二维码搜索；否则 `ExecuteAlnCalibTargetAutoSearch(pos)`（其内部置 `m_vbSearchSucceed`）。

### 4. 结果槽与跨指令状态（本段写入的成员）

| 成员 | 写入处 | 含义 / 被谁消费 |
|---|---|---|
| `m_vbSearchSucceed[pos]` | 各模式 | 本次搜索成败；`GetAlnSearchResult` 读出 |
| `m_vSeachResults[pos]` | 各模式 | 最近一次 CSearchResult |
| `m_mpTargetMarkImagePos` / `m_mpObjectMarkImagePos` / `m_mpVirtualMarkImagePos` / `m_mpCalibTargetMarkImagePos` / `m_mpInspectMarkImagePos` / `m_mpCalibMarkImagePos` | 各模式 | 每工位 (ok, X, Y, θ, 辅助点)；对位库 `SetObject/TargetMarkSearchResults` 的输入 |
| `m_mpFixTarget/FixObjectMarkImagePos` | 目标/对象模式 | 相机固定参考 Mark（模板 4） |
| `m_mpCrossBenchMarkImagePos` | 对象模式 | 十字中心基准（模板 0） |
| `m_vn…SearchSuccessPatIndex[pos]` | 各模式 | 成功候补号；`GetAlnSearchPatIndex` 读出 |
| `m_vn…SearchResultNumber[pos]` | 目标/对象成功 | 工具返回结果数（多产品/拾取用） |
| `m_vDmCodeCalibBoardPos[pos]`、`m_mpDmCode{Image,Board}Pos` | 二维码标定 | 首位置求得的板点；后续位置反算像素 |
| `m_vmpTarget/ObjectMarkImagePos_MultiEx[ex]` | `SetTemp…MarkSearchResults_MultiEx` | 多标定扩展：把当前结果槽整体复制到扩展号 `m_pAlignerTool->GetAlignExProductIndex()`（未启用扩展时写 0 号）；FTGT/FOBJ 等调用 |
| `m_vp{Target,Object,CrossBench}PlatformAxisPos[pos]`、`m_vp{Target,Object}CamAxisPos[pos]`、`m_vp{Target,Object}CamAxisPlatformAxisPos[pos]` | `SetTemp…` | 拍照时 PLC 回报的轴位缓存（平台 XYD、相机 XY），对位计算时转换图像坐标→平台坐标要用 |

轴位缓存分配规则（47092–47400）：每类 `nPositionNum` 个槽；多目标额外 `MUTITARGETMAXNUM × nPos`；多标定扩展 `nNums = 1 + (m_bEnableMultiCalibExtension && m_nMultiCalibExtensionMaxNum>=0 ? m_nMultiCalibExtensionMaxNum : 0)` 组，每组 nPos 槽。`SetTempObjectPlatformAxisPos` 同时写基础槽和 `_MultiEx[当前扩展号][pos]`，而目标那一份的扩展写入被注释掉（47550–47558）。所有 SetTemp 都做 pos 越界与空指针检查，槽为空则 new 后再赋值。

### 5. 存图规则（NG / 全部 / 线程）

配置项（`m_DataRecord`）：`m_bSaveNGImage`、`m_bSaveAllImage`、`m_bSaveAllImageType`（0=搜索线程内同步存；1=专用存图线程异步）、`m_bDataRecordTime`（文件名带时间戳/否则滚动序号）、`m_bImageName`（前缀产品 ID）、`m_nSaveFailedImageNum`、`m_nSaveAllImageNum`、`m_eImageFormat`(bmp/jpg/png)、`m_nImageQuility`。

- 目录：目标/对象/虚拟/检测 NG → `m_strImageDataRecord\Image文件\NGImage文件\`；全部 → `m_strImageDataRecord\Image文件\`；标定/关联 → `m_strDataRecord\AlignTool\`。线程存检测全部图例外地存到 `m_strImageDataRecord\` 根下（46914）。
- 命名：时间模式 `YYYY-MM-DD-hh-mm-ss-mmm-CH%02d-Image<Mode>Search[Failed].bmp`；序号模式 `Image<Mode>Search[Failed]-CH%02d-%03d.bmp`。目标/虚拟用 `m_strProductID` 做前缀，对象/检测用 `m_strProductID1`（产品 ID 非空且 `m_bImageName`）。
- 滚动序号：先 +1 再用，用后若 `> 上限` 归 0 → 实际序号循环 1..N+1。
- 全部存图在"尺寸验证/目标固定验证/标定走位验证"期间跳过（46280、46342）。
- `SaveImage`（46561）：把路径扩展名替换为配置格式；若磁盘占用告警 `IsDiskUsedRateWarning(m_strImageDataRecord)` → 错误码 9001（eSysDiskUsedRateWarning）+ 状态栏"<盘符>磁盘不足"，**不存**；否则 `m_vImageSaveTemp[pos].Write(path, img, format, quality)`。
- 线程存图：`StartSaveImage` 把搜索图拷进 `m_vSaveImage[pos]`、`ResetEvent`、置启动；`SaveImageProcess` 存完置 `m_vbSearchFinished=true` 并 `SetEvent(m_vhSaveImageEvent)`；`WaitSaveImage` 30 ms 轮询该事件。

### 6. VDB（图像+图形叠加）存储

- 触发：`ExeSaveVDBFile(vPos, mode)`（FTGT/FOBJ/FCLB/FCBS/FGLU 等多处调用）。`m_bSaveVDBPostMessage`=TRUE → 投消息给主窗口异步存；否则在当前（工作）线程中对每个工位先 `Sleep(max(GetObjectSearchDelayTime2(),50))` ms 再存（49137–49151）。**这会给指令响应时序加至少 50 ms/工位**，复刻时序需注意。
- 选窗口：`m_nShowMode==1` 且目标不随平台移动 → 显示窗口号=工位相机号，否则=工位号（49095–49098）。
- 文件名：`<Mode>Search-CH%02d-%03d.vdb` 或时间戳版；带结果版放 `VDB文件\OK\` 或 `VDB文件\NG\`（目标/对象/检测），产品 ID 前缀分隔符：目标/对象为 "-"，检测为 "_"。上限 `m_nSaveVDBMaxNums`。
- `SaveVDBFile`：图像按 `m_nVBDImageType` 0=bmp/1=png/2=jpeg 嵌入；静态容器中**可见**图形全部加入；常量容器中的文字把窗口客户区坐标换算到图像坐标：\(x' = W\,(x-l)/(r-l)\)，\(y' = H\,(y-t)/(b-t)\)。输出格式 `m_nSaveVDBType`：0 vdb、1 bmp、2 png、3 jpeg、4 tif（后两者带压缩模式/质量）。线程模式入队（上限 `m_nThreadSaveVDBMaxCacheCount`，满则丢弃），由 `SaveVDBImageProcess` 消费，消费前同样做磁盘闸。

### 7. 对位参数设定（与 FALL/FALC 的关系）

`SetAlignerPrecision / SetAlignerMaxTime / SetCurAlignerOffsetIndex / SetCurAlignerOffset / SetAlignCheckInfo` 的统一模式：取当前产品 → 在各自临界区内同时改"产品数据中的 AlignerParam"和"对位工具内的 AlignerParam 副本" → `SaveProductDataInfo(当前产品)` 落盘。调用者是界面对话框（`DlgVisionRunAlignModifyInfo`、`DlgKindAlignSetting_*`）。
PLC 指令 FALL（`OnlineSetAlignPrecisionFALL`，vsXYDVisionAlign.cpp:61440–61497）与 FALC（61630–61672）**没有走这两个基类函数**，而是自己内联写两份参数：FALL 要求 X、Y、D 精度均 > 0，否则回失败并报 `eAlignPrecisionIsNegative`；FALC 要求次数 ∈ [1,50]。它们不在本段，仅作对照。
`SetAlignCheckInfo(info)` 写到 `GetAlignExProductIndex()` 号；带索引版先校验 `0 <= Index < m_vAlignCheckInfo.size()`。

### 8. 平台移动量超限（FAAC/FACO/FAAL/FALP/FXYA/FMCO/FBPF… 共用）

`IsAxisMoveOverRun(cp)`，cp=对位算出的平台偏移量（含目标补偿，见 vsXYDVisionAlign.cpp:33958–33988）：
- `m_nMoveLimitJudgeMode==1`：走 `ConvertXYD2UvwrAndJudge()`，但其函数体整段注释、恒返回 FALSE ⇒ 永不超限（52187–52197、52397）。
- 否则：超限 ⇔ \(X>X_{max}\lor Y>Y_{max}\lor D>D_{max}\lor X<X_{low}\lor Y<Y_{low}\lor D<D_{low}\)（严格不等式，等于限值不算超；有符号比较，上下限独立配置 `m_dAxisMoveMax{X,Y,D}` / `…_LowerLimit`）。
- 超限置错误码 7002（ePlatformMoveOverFlow）并返回 TRUE。

### 9. 共享通信与寄存器参数

- `LockShareComm`：若启用"多通信共享"或任一通信口启用 CIM 数据上传（`m_CommRegAddr[0/1].m_cCommCimDataSend.m_bEnableCimDataSend`）→ 进 `m_csMultiComm`；若共享且并行 → `m_ShareCommInfoArray.LockCurPlatformIndex(平台号)`。解锁对称（49890–49926）。调用者：`OpenComm`、`ReceiveCommPlcReg`、`CommuciateDrivePlatformAxisMove` 等。
- `IsShareCommPlatformParalle`：本平台是共享"目标方"(eShareCommTar) 时以对方平台的设置为准；否则 `m_bShareCommEnable && m_bShareCommPlatformParallel`。
- `SetParamToXYDCommProtocol`：把 `m_CommParamInfo[i]` 的参数顺序类型、协议类型、PLC 寄存器类型、寄存器数据类型索引下发给 `m_XYDCommProtocol`，任一变化则 `CloseComm/OpenComm`。
- `SetParamCommRegAddr`（PLC 兼容关键配置项）：`m_nQrDataRegAddr`、`m_nQrDataRegAddrNum`、`m_bHighLowerAddrChange`（二维码数据高低字交换）、`m_nOnlineOffsetDataRegAddr`（AOI/在线补偿数据寄存器）、`m_cCommCimDataSend`、`m_bEnableRWObj / m_nObjMode / m_nObjAddr`（读写对象）、`m_bReadCamAxis / m_nReadCamAxisAddr`（读相机轴）。
- `ChangeCommType`：串口 `vcSerialComm` / 网口 `vcSocketComm`（并 `InitWSA`）；共享目标平台直接复用 `m_pVisionAlignOther->GetComm(i)`。

### 10. 标定日志诊断（FCLB / FCBS / 联得版调用 CalibrateResult_LogRecord）

12 个走位图像点 \(P_0..P_{11}\)（`CCalibratedInfo::m_cpObjectMarkImgCoordPos[]`）：XYD 类为 \(P_0\) 中心、\(P_1..P_8\) 九宫格、\(P_9..P_{11}\) 旋转点；XD/YD 为 \(P_0..P_2\) 平移、\(P_3..P_5\) 旋转。诊断项（只写日志 `m_strCalibrateProcessPath1`，不影响标定结果）：
- 九宫格走向：\(z=(P_1-P_0)\times(P_2-P_1)\)，\(z<0\) 判"逆时针走位，正确"。
- 旋转方向：\(z=(P_{10}-P_{11})\times(P_{11}-P_9)\)，\(z>0\) 判"先顺时针，正确"（XD/YD 用 \(P_4,P_5,P_3\)）。XD 平移：\(\Delta x_{01}>0\land\Delta x_{12}<0\) 正确；YD 同理看 y。
- X/Y 重复性：若干同向步长像素距离 \(|{\Delta}|\) 的极差 \(\max-\min\)；D：两条旋转半径之差；细分：\(|P_0P_2|/|P_1P_2|\) 与步长比 \(X_{step}/Y_{step}\) 之差。
- 结果：H 矩阵 h0..h8；像素当量 \(r=\tfrac12(\sqrt{h_0^2+h_1^2}+\sqrt{h_3^2+h_4^2})\)；轴夹角 \(\tfrac12(\operatorname{atan2}(h_0,h_1)+\operatorname{atan2}(h_4,-h_3))\)（弧度，日志未转度）；视野 \(W r\times H r\)；移动范围占比 \(\text{range}_x/W\)、\(\text{range}_y/H\)；标定基准平台坐标象限→旋转中心方位。
- `CalibrateParam_LogRecord`：镜像/旋转(0/90/180/270)、平台类型、XYD 方向、标定步长、求精次数与角度。

### 11. 全局二维码靶标标定（FCLB_WholeDmCode / FCBS_WholeDmCode）

扩展号 \(ex=\lfloor nCalibPos/nPositionNum\rfloor\)，余数为工位。流程（调用者 vsXYDVisionAlign.cpp:8931–8952、9435、9510–9534、11076–11213、11713）：
1. `ExecuteCalibrateWholeDmcodeMarkPosInfo`：把走位搜索结果、二维码图像角点、靶标角点交给对位库（XYPD 版多一个 nMarkType：0=XY、1=D）。
2. `ExecuteCalibWholeDmCodeBoardImgToBoard(ex)`：图像→靶标，失败 6001。
3. `ExecuteCalibrateWholeDmcodeBoardBoardToPlat(ex, markType)`：靶标→平台，失败 6002。
4. `ExecuteCalibWholeDmCodeBoard(ex, bPickDiffPosSameCalib)`：求旋转中心；`bPickDiffPosSameCalib = 拾取平台 && m_bAutoCopyCalibData && 相机数==1`。

### 12. 折弯检测（FCHB、FAAL_BendAlign、FBPF 泡棉检测等调用）

`BendingAlignProcessInfo(strInfo)`（52613–53077）。先 `m_pAlignerTool->ExeBendInsInfoCalcu(vTarPlat, vObjPlat, vdDis)` 得两侧目标/对象平台坐标及尺寸 `vdDis[0]=目标尺寸、[1]=对象尺寸`，失败直接返回 FALSE 并带对位库错误串。

取点：`m_bBendType==0`（平台检测）用平台坐标；`==1`（图像检测）用图像坐标 × `m_dBendImageRadio`，目标取工位 2/3（目标对象分离）或 0/1，对象取 0/1。记 \(T_0,T_1,O_0,O_1\)。

十项判定，每项区间 \([v_0-v_1,\ v_0+v_2]\)（`m_dRange…[0]` 标准值、`[1]` 下公差、`[2]` 上公差），闭区间：

| 项 | 公式 | 补偿 | 失败码 |
|---|---|---|---|
| Lx | \(|T_{0x}-O_{0x}|\) (+LeftDisOffset.x 若 `m_bBendResultOffset`) | 阈值偏置 | 7401 |
| Rx | \(|T_{1x}-O_{1x}|\) (+RightDisOffset.x) | 同上 | 7402 |
| Ly | \(|T_{0y}-O_{0y}|\) (+LeftDisOffset.y) | 同上 | 7403 |
| Ry | \(|T_{1y}-O_{1y}|\) (+RightDisOffset.y) | 同上 | 7404 |
| 左距 | \(\|T_0-O_0\|\) | 无 | 7405 |
| 右距 | \(\|T_1-O_1\|\) | 无 | 7406 |
| 目标尺寸 | vdDis[0] (+`m_dBendTargetDisOffset` 若 `m_bBendDisOffset`) | — | 7407 |
| 对象尺寸 | vdDis[1] (+`m_dBendObjectDisOffset`) | — | 7408 |
| X 偏差 | \(|L_x-R_x|\)（用补偿后的值） | — | 7409 |
| Y 偏差 | \(|L_y-R_y|\) | — | 7410 |

"阈值偏置"`m_bBendThreOffset`：若值 ≥ 上限则减 `m_scBendStanderThre`(x 或 y)，≤ 下限则加之，再判区间（52735–52745 等）——即把超差值硬拉一个固定量再判。结果写 `m_BendInspectResultInfo`；失败项名拼成 `"Lx_Error,Rx_Error,…"` 回填 strInfo；错误码只保留最后一个失败项（SetErrCodeType 覆盖）。返回值 = 所有项 AND。

`VisionInspectBendRecord`：仅当 `m_bAlignerSearchPltfmInfo`；CSV 头 `Time,Platform,Times,Result,MoveX,MoveY,MoveD,ProductX,ProductY,ProductD,ID,Lx,Ly,Rx,Ry,Left_Dis,Right_Dis,Tar_Dis,Obj_Dis,X_Sub,Y_Sub,Radius1,Radius2`；行首 `[MM_DD_hh_mm_ss_mmm]`；`m_nAlignTime==1`（本产品第一次）且非新建文件时前插空行；圆半径仅 `bBendCircle` 时写入否则 0。

### 13. 点胶示教（FGLU / FGTH / 胶路规划界面）

- `InitCurVisionGluePath`：仅点胶平台；若非"只加载单品种工具"且启用大小品种+只加载单大品种，则对同一大品种下其它小品种也 `UpdateCurVisionGluePath`；最后当前产品必做（结果只取当前产品那次）。
- `UpdateCurVisionGluePath`：`m_bAlnGluePathInited` 防重；`LoadGluePathPlanInfo`（基类空，派生类实现）→ `SetAlignParamGlueTeachInfo` → 标记已初始化。
- `SetAlignParamGlueTeachInfo`：对每个扩展号 `m_vcAlnGluePath[ex]` 打包 `CGlueTeachInfo`：示教点数、基准 Mark 数、两个 Mark 的图像坐标/平台坐标/轴坐标、相机到胶针偏移 `GetCamToGlueOffset`、每个点胶点的示教偏移、平台相对坐标、绝对轴位、对应旋转角、有效标志；写入产品 AlignerParam，最后把整个 AlignerParam 推给对位工具。
- `ExecuteCameraToGlue(calibPos, ex)` / `ExecuteBenchMarkGlue(teachType, ex)`：转对位库，后者成功后把工具里的示教信息回写产品。

### 14. 手动选点

工作线程调 `ExcuteManualSearch(markType, vPos)`：对每个**仍失败**的工位 `SendMessage(WM_OBJ_TAR_MANUAL_SELECT_MARK, markType, pos)`（同步阻塞，markType 0=目标 1=对象 2=折弯检测），任一返回 0 即整体 FALSE；成功的记 `SetErrCodeTypeWithManualMark(pos)`。主线程侧 `ExecuteManualSelectMark` 弹 `CDlgManualSearchCalib`，把点写回结果槽 `m_vbOK/m_vPos`；折弯检测类型连弹两次（第一点写目标槽，第二点写对象槽）。标定版 `ExcuteCalibManualSearch`→`ExecuteCalibManualSelectMark`：moveIndex∈{0,1}，markNum∈{1,2}，写 `m_vpmpCalibMarkImagePos[move]`。

### 15. 错误码与相机状态

`InitErrCode` 清 `m_LastErrCode{nCmd,nPos,nErrCode,strProcess}` 并清状态栏；`SetErrCodeCmd(n)` 记指令号。`UpdateCameraOnLineInfo(cam)`（DlgVisionView2 回调触发）：指令号置 −2，按 `ePTGrabFailed/ePTGrabTimeout/ePTOffline` 报 3003/3001/3002（带所有映射到该相机的工位），否则 OK。`AddWarningInfo`：错误码串为 "0" 不记；队列超 `MAXWARNINGCOUNT` 丢最旧；格式 `MM/DD hh:mm:ss:mmm*类型*消息*码`。

## 接口与调用关系

本段调用：
- 搜索工具仓库：`GetRepoAln{Object,Target,VirtualObject,Inspect,CalibTarget}SearchTool`、`GetRepoCalibObjectSearchTool`、`ExecuteAln{Target,Object,Inspect,CalibTarget,CrossBench,CalibTargetDmCode}Search`、`ExecuteAlnCalibTargetAutoSearch`、`ExecuteCalibTargetSearch`、`GetAln…CandidatePatEnable`（同文件 44200–44744 等，第 4 段）。
- 多标记点：`SearchProcess_TargetMultiMarkMode`(54206)、`SearchProcess_ObjectMultiMarkMode`(54323)、`SearchProcess_PickMultiMarkMode`(54409)、`SearchProcess_OmitRePick`(54448)（第 6 段）。
- 对位库 `m_pAlignerTool`：`ConvertSrcPosToDstPos`、`GetAlignExProductIndex`、`GetProductAlignerParam`、`SetCalibPlatformMoveSearchResult`、`SetWholeDmCodeCalib{Image,Board}Result`、`ExecuteCalibrateWholeDmCodeBoard{ImgToBoard,BoardToPlat}`、`ExecuteCalibWholeDmCodeBoard`、`ExeBendInsInfoCalcu`、`GetAlignErrInfo`、`CalculatePlatformOffset`、`ExecuteCameraToGlue`、`ExacuteGlueTeach`、`SetProductAlignerParam`、`Get{Object,Target}PlatformPos`、`GetObjectMarkGluePlatformPos`、`GetTargetMarkSearchResults`。
- 其它：`SaveProductDataInfo`、`SearchProcessLogRecord`、`VisionAlignLogRecord`、`IsDiskUsedRateWarning`、`ShowErrInfo`、`SetErrCodeType/Proc`、`OpenComm/CloseComm/InitComm/UninitComm/DeleteCommInfo`、`GetAllCalibratedInfo`、`m_cVisionAlignGui.SetPosSearchResult/SetPosGuiInvisible`。

谁调用本段（grep 结果）：
- `SearchMark`（vsBaseVisionAlign.cpp:39718）→ 搜索线程。
- FTGT/FTGC/FGTC/FCNO/FGTW/FGTP/FGOW（vsXYDVisionAlign.cpp:14804–35793、65032）→ `ExcuteManualSearch`、`SetTempTargetMarkSearchResults_MultiEx`、`ExeSaveVDBFile`。
- FOBJ/FOBC/FTOC/FCNT/FGAP（20752–29339）→ 对象版同上；FTOC 用 `ExeSaveVDBFileResult`（25613–25618）。
- FAAC/FACO/FALP/FAAL/FXYA/FMCO/FBPF/FAAL_BendAlign/FGLU 等（6297–70311、vsXYDVisionAlign_Ex.cpp）→ `IsAxisMoveOverRun`。
- FCHB（647–761、65551）、FAAL_BendAlign（56609–57249）、FBPF_FoamInspection（_Ex 1439–2138）→ `BendingAlignProcessInfo`、`BendingCircleProcessInfo`、`VisionInspectBendRecord`。
- FCLB/FCBS（7423–11713）→ `CalibrateResult_LogRecord`、WholeDmCode 系列、`ExeSaveVDBFile`。
- FGTH（71042）→ `ExecuteCameraToGlue`；`DlgGluePathPlan.cpp:2270` → `ExecuteBenchMarkGlue`；`DlgCalcCamToGlue.cpp:793` → `ExecuteCameraToGlue`。
- `DlgCommTypeSetting.cpp`、`DlgSysEnvironSetting.cpp` → `SetParamToXYDCommProtocol`；`DlgVisionView2.cpp:3092` → `UpdateCameraOnLineInfo`；`:4230` → `GetPlatformOffsetFromImageOffset`。
- `LoadProductDataInfo`/切品种流程（vsBaseVisionAlign.cpp:40351–43878）→ `SendMessageTimeOutUpdateChangeProductSetDisplay`。

## 复刻要点

1. **搜索握手**：每工位一线程（或等价任务），启动标志清零后才执行；先发 SearchEnd 事件再等存图；调用方 120 ms 粒度等全部工位完成并可被急停中断。
2. **候补模板语义**：区间闭合；模板 0 恒参与；目标/对象/检测跳过未启用候补，虚拟/关联/标定不跳；首个成功即停；失败时成功模板号回填区间起点；目标/对象失败保留末模板辅助点，检测失败保留末模板 XYθ。
3. **模板槽 4 = 相机固定参考 Mark**（`m_bRecordCamFixMarkPos` 且候补 4 未启用时）；**对象搜索每次附带模板 0 的十字中心基准搜索**。
4. **二维码标定的虚拟 Mark**：首位置把图像中心映射到板坐标并记住，后续位置把该板点反映射到像素作为 Mark——数值完全依赖对位库 `ConvertSrcPosToDstPos`，Quartz 侧需用同样的角点拟合（单应/仿射，由对位库分片确认）。
5. **超限判定**：有符号、严格不等、上下限独立；UVWR 模式下当前版本永不超限（照抄行为或显式标注差异）。
6. **折弯检测十项**：区间 \([v_0-v_1, v_0+v_2]\) 闭区间；结果补偿只作用于 Lx/Rx/Ly/Ry 与两尺寸，左右距不补偿；X/Y 偏差用补偿后（且阈值偏置后）的 Lx/Rx/Ly/Ry；阈值偏置的"拉回"规则；错误码 7401–7410；CSV 列序。
7. **VDB 同步存时序**：未开"投消息存 VDB"时每工位 ≥50 ms 延时会叠加到指令响应前（取决于调用点），复刻 PLC 时序时要么照做、要么改异步并确认 PLC 超时余量。
8. **存图命名与滚动序号**（循环 1..N+1）、目录结构、产品 ID 前缀（目标用 ID、对象/检测用 ID1）、磁盘告警即不存。
9. **寄存器地址类配置**（二维码数据地址/个数/高低字交换、在线补偿数据地址、读写对象模式与地址、读相机轴地址、CIM）属于 PLC 兼容面，Quartz 配置模型需一一对应。
10. 对位参数从界面改时"产品数据 + 对位工具副本"双写并立即落盘；FALL/FALC 走自己的路径（不在本段），两条路径的落盘行为需在对应分片核对。

## 疑点与缺陷

1. `SearchProcess` 对象失败分支：`bObjectEnableMultiMark` 只在成功分支赋值，失败分支恒 FALSE，"清空 pos+1 槽"代码永不执行（45501、45574–45583）；且它用 `m_vbSearchSucceed[nPosIndex]` 作为 pos+1 的 ok 值。
2. 检测失败分支 `m_vnInspectSearchSuccessPatIndex` 先赋 `nLastPatIndex`（注释说为 GUI 显示候补号）随即被 `nStartPatIndex` 覆盖，`nLastPatIndex` 形同虚设（45839、45850）。
3. 检测失败时 cp 保留末模板结果的坐标（不清 0），与其它模式不一致；下游若只看坐标不看 ok 会误用（45841–45849）。
4. 目标模式读了 `bSync=GetTargetCandidateSyncEnable()` 但未使用（45278）。
5. `SaveImageProcess` 结束时置的是 `m_vbSearchFinished=true` 而非 `m_vbSaveImageFinish`；后者在 `StartSaveImage` 置 FALSE 后再无人置 TRUE（46932、46943）。
6. 线程存检测图存到 `m_strImageDataRecord\` 根目录（缺 `Image文件`），且用 NG 上限 `m_nSaveFailedImageNum` 做滚动（46914–46915）；`SaveSearchAllImage` 关联模式也用 NG 上限（46469、46546）。
7. `SaveSearchVDBFileResult` 检测分支用 `m_vSaveAlignerTargetSearchVDBFileIndex` 判上限归零，而自增的是 Inspect 计数器——检测 VDB 序号永不回绕（48481、48514）。
8. `SaveSearchNGImage` eAutoCalibTargetSearch 用 CTime 格式化后立即被覆盖（46193–46200），冗余。
9. `InitObjectCamAxisPos` 等：基础槽 new `CPlatformXYAxisPos`，扩展槽 new `CPlatformXYDAxisPos`（47269 vs 47287 等），类型不一致；`UnInit…CamAxisPos` 内层 `int i` 遮蔽外层 i（47436 等）。
10. `SetTempTargetPlatformAxisPos` 未写多标定扩展槽（注释掉），而对象版写了——多扩展目标轴位只能靠别处维护（47550–47558 vs 47649–47657）。
11. `SetTemp…MarkSearchResults_MultiEx(CMarkImagePos)` 参数被忽略，实际复制成员结果槽（49577–49604）。
12. `GetProductAlignerParam` 返回指针却 `return FALSE`（49538、49542）；`GetCalibMarkPatternMode` 在 getter 里改错误码（49435）。
13. `SendMessageTimeOutUpdateChangeProductSetDisplay`：工具类型 1–6 直接返回 TRUE、不发消息（49967–49970），所以"挂显示"其实不经主线程；注释"超时返回成功"而代码返回 FALSE（49980）。
14. `ConvertXYD2UvwrAndJudge` 全注释恒 FALSE（"M3 定制暂时屏蔽"），UVWR 限位模式等于关闭超限保护（52217–52398）。
15. `BendingCircleProcessInfo` 判定写反：`r >= max && r <= min` 正常区间下永远不成立 → 有半径即判 NG（52584）；`strInfo` 未回填；`bInspect` 初值 FALSE 时若未开检测直接返回 FALSE。
16. `CalibrateResult_LogRecord` YD 平台第 5 项未 `distance.clear()`，打印的 DisXY01/02 实为上一项的 Y 偏差、极差也被污染（51071 前缺 clear）；XD/YD 比例项用 `X/X`、`Y/Y`=1 作比值（50928、51145）；轴夹角以弧度打印。
17. `ExecuteManualSelectMark` 折弯类型：检查的是 `m_mpInspectMarkImagePos`，写回却是目标槽与对象槽（53813、53845、53890），检测槽本身不更新——若有意为之（折弯两点分别当目标/对象）应在复刻时明确。
18. `ExecuteGitCommit` 调试残留，`nEnable` 恒 0（52524–52531）；`CommShakeHands` 空实现。
19. `VisionInspectBendRecord` 生成的 `strTemp1/strTemp`、`strBendProductID1` 未使用；格式串用反斜杠续行，字段间夹带制表符写进 CSV（53161–53163、53262–53266）。
20. `ExcuteManualSearch` 用 `SendMessage` 从工作线程同步等待主线程对话框——若主线程也在等该工作线程会死锁；`ExcuteCalibManualSearch` 未判 `m_pMainWnd` 空。
