# process-01 对位基础扩展（在线补偿 / 错误码 / 视觉对位基类声明 / 对位数据定义，第 1 段）

> 范围（全部逐行读完）：
> - `VisionASM10/VisionAlignErrCode.h` 1–682（全文）
> - `VisionASM10/vsBaseOnlineOffset.cpp` 1–1061（全文）
> - `VisionASM10/vsBaseVisionAlign.h` 1–2625（全文）
> - `VisionASM10/vsVisionAlignDef.h` 1–2633（全文）
>
> 结论先行：
> 1. 本分片**唯一含真实指令流程逻辑**的是 `vsBaseOnlineOffset.cpp`：**FACO 内嵌的「AOI 在线补偿」闭环**——每次 FACO 在条件检查之后、`ExecuteAlign()` 之前，从 PLC 读 13 个双字（触发位 + 12 个 AOI 测量值），若触发位≠0 则清触发位、按「四边角度 + 角点 XY + 圆孔加权」算出相对补偿，**累加**进当前产品的基础补偿（BaseOffset）并落盘，再进入正常对位计算（调用点 `vsXYDVisionAlign.cpp:34702`，所在函数 `OnlineAlignExFACO` 起于 34097）。
> 2. `VisionAlignErrCode.h` 的 `ErrType` 错误码**只用于界面状态栏/报警列表/日志**，不进入通信协议层（CommProtocol*.cpp/h 中 grep `ErrCode|ErrType` 为 0 处）；回 PLC 的结果码在协议层另有定义。
> 3. 两个大头文件是声明与数据结构：给出了跨指令共享状态（各位置 Mark 图像坐标缓存、拍照轴位置缓存、多目标/扩展产品缓存、补偿序号、对位次数等）、轮询/心跳/超时常量、整数化倍率缺省值（X/Y 10^4、D 10^5）、寄存器地址类配置及其 XML 键名、平台选项的缺省值（行程限位 ±5、补偿上限 1/1/0.5 等）。FTGT/FOBJ/FAAL/FCLB 等指令本身的执行步骤**不在本分片**，在 `vsXYDVisionAlign.cpp` / `vsBaseVisionAlign.cpp`（见其它分片）。

## 覆盖清单

### VisionAlignErrCode.h

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `typedef enum enumSysWorkCmdType SysWorkCmdType` | 7 | 前置声明，指令枚举实体在 `CommProtocolProcess.h:289` |
| `enum ErrType` | 9–225 | 全部视觉错误码（0/-1、1000 系统、2000 产品/定位、3000 相机、4000 通信、5000 指令、6000 标定关联、7000 对位/拾取/点胶/折弯/焊接、8000 对位参数、9000 系统资源） |
| `struct ErrCode`（`_tagErrCode`） | 229–236 | 最近一次错误：指令、位置位掩码、错误码、耗时、过程文字 |
| `CErrCodeInfo::CErrCodeInfo` | 245–551 | 填两张表：错误码→(中文,英文)；指令枚举→(流程中文名,英文名) |
| `CErrCodeInfo::~CErrCodeInfo` | 553–557 | 清表、删临界区 |
| `CErrCodeInfo::GetString` | 560–660 | 生成状态栏两段文字：「流程名」与「[位置k]…过程[错误码]」或「过程[耗时:Nms]」 |
| `CErrCodeInfo::GetErrCodeList` | 663–675 | 导出全部错误码及文字（操作信息对话框用） |
| `CErrCodeInfo` 成员 `m_mpErrInfo / m_mpVisionProcess / m_cs` | 678–681 | 两张 map + 临界区 |

### vsBaseOnlineOffset.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `VCRemoveFile1`（全局） | 15–23 | 文件 > 5,000,000 字节则整个删除 |
| `vcXYDVisionAlign::VisionAlignLogRecord_OnlineOffset` | 25–66 | 写 `D:\VisionASMLog\OnlineOffset_Platform%d.txt`，前缀 `[MM_DD_HH_MM_SS_mmm]` |
| `vcXYDVisionAlign::SetBaseOffset` | 69–111 | 基础补偿 = 旧基础补偿 + 本次相对补偿；写产品与对位工具，保存产品 |
| `vcXYDVisionAlign::CalculateOffsetOnline` | 113–222 | 在线补偿总流程：开关检查→读 PLC→写测量值→`ExecuteOffset5v5`→`SetBaseOffset`→CSV |
| `vcXYDVisionAlign::CommunicateGetAlignOffsetOnline` | 224–292 | 读 13 双字；触发位为 0 则放弃；否则去掉触发位并清 PLC 触发 |
| `vcXYDVisionAlign::ClearPlcOffsetTrigger` | 294–318 | 往触发寄存器写 0（实际发送两次） |
| `vcXYDVisionAlign::ExecuteOffset5v5` | 320–393 | 角度→边 XY→（4/5 位置时）圆孔 XY 加权→取反→乘系数 |
| `vcXYDVisionAlign::CalcVisionOffsetAngle` | 395–441 | 四边各自角度取启用边的平均 |
| `vcXYDVisionAlign::CalcVisionOffsetX` | 443–491 | 四个角点的 X 补偿取平均 |
| `vcXYDVisionAlign::CalcVisionOffsetY` | 493–539 | 四个角点的 Y 补偿取平均 |
| `vcXYDVisionAlign::CalcAngleWithSide` | 541–622 | 单边角度 = asin(两点差/边长)，按大小关系定号 |
| `vcXYDVisionAlign::CalcRotationOffsetXY` | 624–638 | 产品矩形左下角绕中心转 θ 后的 X/Y 位移绝对值 |
| `vcXYDVisionAlign::CalcOffsetX` | 640–725 | 单角点 X 补偿（含旋转修正） |
| `vcXYDVisionAlign::CalcOffsetY` | 727–795 | 单角点 Y 补偿（含旋转修正） |
| `vcXYDVisionAlign::CalcVisionCircleOffsetX` | 797–828 | 左/右孔 X 补偿平均 |
| `vcXYDVisionAlign::CalcVisionCircleOffsetY` | 830–863 | 上/下孔 Y 补偿平均 |
| `vcXYDVisionAlign::CalcCircleRotationOffsetXY` | 865–900 | 圆孔用的旋转位移（半尺寸取自 SpcSize[2..5]） |
| `vcXYDVisionAlign::CalcOffsetCircle` | 902–972 | 单孔补偿（含旋转修正） |
| `vcXYDVisionAlign::OnlineOffsetRecordCsv` | 974–1061 | 追加 `OnlineOffsetRecord{平台+1}.csv` |

### vsBaseVisionAlign.h（1–820：宏、枚举、辅助结构）

| 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `PLC_QUERY_PERIOD_TIME 80` / `HEART_BEAT_CYCLE_TIME 1500` | 39–40 | 轮询 PLC 间隔 80 ms、心跳间隔 1500 ms |
| `WM_UPDATE_*` / `WM_CAMERA_*` / `WM_SAVE_VDB_*` 等消息号 | 44–113 | 工作线程→主界面的 WM_USER+n 消息 |
| `MAXWARNINGCOUNT` / `INITSEARCHTOOLTHREAD_WAITINGTIME` / `SAVESEARCHTOOLTHREAD_WAITINGTIME` | 115–117 | 报警上限 1000；模板加载/保存线程最长等 300000 ms |
| `COMM_WAIT_TIME 30000` / `WAIT_THREAD_QUIT_TIME 5000` / `WAIT_THREAD_SUSPEND_TIME 10000` | 119–121 | 通信等待、线程退出、线程挂起超时 |
| `TARGETSIZEMAXNUM 6` / `OBJECTSIZEMAXNUM 6` / `MUTITARGETMAXNUM 8` | 123–125 | 尺寸项上限、多目标上限 |
| `EXTRA_GRAPHICS_NUM_*` | 129–137 | 额外 GUI 图元数量（25，常量文本 5） |
| `INIT_SUCCEED / INIT_CAMERA_FAILED … INIT_CREATE_THREAD_FAILED` | 140–145 | `InitVisionASM()` 返回的失败位掩码 |
| `*_SEARCH_TOOL_CHECK_` | 149–154 | 模板有效性检查位：目标 1、对象 2、检测 4、虚拟对象 8、标定 0x10 |
| `enum CamPixelFormat` | 159–168 | -1 未知、0 灰度、1–4 Bayer、5 RGBPacked |
| `enum SizeCheckStatus` | 171–176 | 0 未检、1 OK、2 NG |
| `enum SearchMode` | 178–190 | -1 无、0 标定、1 目标、2 基准、3 对象、4 虚拟、5 关联、6 检测、7 自动关联、8 全局二维码 |
| `enum SearchModel` | 193–201 | 模板库种类 0 标定对象…5 检测 |
| `enum CameraExposureType` | 203–215 | 按搜索类型切曝光，7 = 二维码 |
| `tabBendInspectResultInfo::tabBendInspectResultInfo` / `operator=` | 219–333（构造 252–288，赋值 291–330） | 折弯检测结果：Lx/Rx/Ly/Ry、左右中心、距离、圆半径[3]、轴 XYD、ID |
| `enum RobotEvent` | 337–355 | 机器人事件（本平台不用） |
| `CSaveSearchToolRepositoryThreadParam`（3 个构造、`Set/GetSearchToolSaveResult`、`Set/GetAllSearchToolSaveResult`、`SetIsSaveTimeOut/GetIsSaveTimeOut`） | 359–454 | 保存模板线程参数 |
| `CInitSearchToolThreadParam`（3 个构造、拷贝构造 508–527、`Set/GetSearchToolInitResult`、`SetIsInitTimeOut/GetIsInitTimeOut`） | 457–557 | 加载模板线程参数（缺省候补数 5） |
| `TagAlignerProcessInfo::TagAlignerProcessInfo` / `operator=` | 559–610 | 对位耗时、次数、结果、平台移动量、产品偏移 |
| `tagAlignerTargetSizeInfo` / `tagAlignerTargetAngleInfo` / `tagAlignerObjectSizeInfo` / `tagAlignerObjectAngleInfo` 构造 | 612–682 | 6 项尺寸/角度 + 检查状态 |
| `stUploadData::stUploadData` | 684–697 | 存档路径缺省 `E:\2DCodeRecord`、上传 `E:\UploadData`、间隔 5 |
| `tagAlignerAxisInfo::tagAlignerAxisInfo` | 699–706 | 3 轴值 |
| `CCameraCallbackObject` / `CSearchObject` / `CCameraExposureObject` / `CSaveImageObject` 构造与析构 | 710–762 | 线程/回调携带的 owner + 位置/相机/模板序号 |
| `CSaveVDBImageObject::CSaveVDBImageObject` / 析构 | 765–784 | 存 VDB 任务 |
| `CImageFormatTransfer`（构造/析构；`Read`×3、`Write`×3 声明） | 791–805 | bmp/jpeg/png 读写 |
| `CWorkThreadObject` 构造/析构 | 808–816 | 工作线程参数（owner + 通信序号） |

### vsBaseVisionAlign.h（821–2623：`class vcBaseVisionAlign` 声明，按段列全部成员函数）

| 段 / 成员函数 | 行 | 作用 |
|---|---|---|
| `vcBaseVisionAlign` / `~vcBaseVisionAlign` | 824–825 | 构造/析构 |
| 工作线程：`CreateWorkThread`(纯虚) `WorkThread` `CimDataSendThread` `CimDataSendProcess`(纯虚) `DestroyWorkThread` `SuspendWorkThread` `ResumeWorkThread` `StopNow` | 843–858 | 每个通信口一个工作线程（数组[2]）、Cim 上传线程[2] |
| 相机：`GrabImageFinishedCallback` `ImageProcess` `SetCameraCallback` `GetCameraCallback` `UninitCamera` `UninitPos` `SnapSearchImage` `SetPosInfo` `GetPosInfo` `GetPosCameraIndex` `GetCameraFirstPosIndex` `IsCameraFirstPosIndex` `GetSearchResult` `GetSearchResultv` `InitCamera` `DestroyCamera` `GrabAllCameras` `FreezeAllCameras` `GrabPosCamera` `FreezePosCamera` `GrabCamera` `FreezeCamera` `SnapCamera` `SnapPosCamera` `IsCameraInitSuccess` `IsPosCameraInitSuccess` `IsCameraGrabbing` `IsPosCameraGrabbing` `IsCameraOnlineStatus` `IsPosCameraOnlineStatus` `GetCameraOnlineStatus` `UpdateCameraOnLineInfo` `SetCameraParam` `GetCameraParam` `GetCameraShareSrcParam` `SetPosCameraParam` `GetPosCameraParam` | 881–938 | 相机采集/状态 |
| 相机参数：`SetCameraVideoMode` `GetCameraVideoMode` `UpdateCameraVideo` `SetPosCameraVideoMode` `GetPosCameraVideoMode` `UpdatePosCameraVideo` `SetImageROIParam` `GetImageROIParam` `SetPosImageROIParam` `GetPosImageROIParam` `SetCameraFrameRate` `GetCameraFrameRate` `UpdateCameraFrameRate` `SetPosCameraFrameRate` `GetPosCameraFrameRate` `UpdatePosCameraFrameRate` `SetCameraShutter` `GetCameraShutter` `UpdateCameraShutter` `SetPosCameraShutter` `GetPosCameraShutter` `UpdatePosCameraShutter` `SetCameraGain` `GetCameraGain` `UpdateCameraGain` `SetPosCameraGain` `GetPosCameraGain` `UpdatePosCameraGain` `SetPosCameraGamma` `GetPosCameraGamma` `SetCameraWhiteBalanceRatio` `GetCameraWhiteBalanceRatio` `UpdateCameraWhiteBalance` `AutoBalance` `SetCameraWhiteBalanceRatioDefault` `SetPosWhiteBalanceRatio` `GetPosWhiteBalanceRatio` `SetPosAutoBalance` `SetPosCameraWhiteBalanceRatioDefault` `GetCameraPixelFormat` `GetPosCameraPixelFormat` `UpdateCameraStatus` `UpdatePosCameraStatus` `UpdateCameraToCeartainStatus` `UpdatePosCameraToCeartainStatus` | 941–1010 | 视频模式/ROI/帧率/曝光/增益/Gamma/白平衡 |
| 触发：`SetCameraTriggerMode`×2 `SetCameraTriggerParam` `UpdateCameraTriggerMode` `SendSoftTrigger` | 1014–1018 | 软/硬/连续采集模式 |
| 共享相机：`GetTransferredImage` `GetCameraShareType` `InitShareTargetCamera` `ReCreateInitCameras` `UninitPreShareCamera` `DestroyPreShareCamera` `IsShareCameraPlatform` `IsShareCamTransferSame` `UpdateShareCamTransferSame`×2 `SetShareCameraOnLine` `IsCamTransferSame` `GetSameTransferPosIndex` | 1022–1036 | 一台相机供多位置/多平台 |
| 显示：`PostMessageUpdateDisplayImage` `UpdateDisplayImage` `SetCameraDisplay` `GetCameraDisplay` `SetPosDisplay` `GetPosDisplay` `SetPosSearchToolDisplay` | 1040–1049 | 刷图 |
| 搜索/存图：`SearchThread` `SearchProcess` `SearchMark` `SaveImageThread` `SaveImageProcess` `SaveVDBImageThread` `SaveVDBImageProcess` `StartSaveImage` `WaitSaveImage` `SaveSearchNGImage` `SaveSearchAllImage` `SaveImage` `SaveSearchVDBFile` `SaveVDBFile` `SaveVDBFileFunc` `ExeSaveVDBFile` `PostMessageSaveVDBFile` `SaveVDBFileFuncResult` `SaveSearchVDBFileResult` `ExeSaveVDBFileResult` `PostMessageSaveVDBFileResult` | 1093–1125 | 每位置一个搜索线程；`SearchMark(位置列表, 模式列表)` 阻塞到全部完成 |
| 曝光：`CameraExposureThread` `CameraExposureProcess` `CameraExposureSetting` `SetCameraShutterByProduct` `SwitchToSearchShutter` `SwitchToTargetSearchShutter` `SwitchToObjectSearchShutter` `SwitchToCalibTargetSearchShutter` `SwitchToVirtualObjectSearchShutter` `SwitchToInspectSearchShutter` `SwitchToDmCodeSearchShutter` | 1191–1202 | 按模板/候补切曝光 |
| 手动选点：`ExecuteManualSearchMark` `ExcuteCalibManualSearch` `ExcuteManualSearch` `ExecuteManualSelectMark` `ExecuteCalibManualSelectMark` | 1231–1238 | 搜索失败后手动选标 |
| 删目录：`CheckRemoveFolderThread` `CheckRemoveFolder` `CheckRemoveFolder_ForTxtLog` `CheckRemoveFolderImage` | 1258–1262 | 按时间滚动删日志/图 |
| 初始化/日志：`VisionAlignLogRecord` `AlignLogRecord` `AlignXmlLog` `SearchProcessLogRecord` `SetMainWnd` `SetMainRunWnd` `SetMainFrameWnd` `SetOperatingInfoShowWnd` `GetMainWnd` `GetMainFrameWnd` `InitVisionASM` `SetVisionAlignOther` `GetVisionAlignOther` | 1274–1289 | |
| 配置加载/保存：`LoadVisionASMConfig` `SaveVisionASMConfig` `LoadPlatformInfo` `SavePlatformInfo` `LoadMidPlatformInfo` `SaveMidPlatformInfo` `LoadMidPlatformXYDInfo` `SaveMidPlatformXYDInfo` `LoadMidPlatformXY1Y2Info` `SaveMidPlatformXY1Y2Info` `LoadMidPlatformX1X2YInfo` `SaveMidPlatformX1X2YInfo` `LoadMidPlatformX1X2Y1Y2Info` `SaveMidPlatformX1X2Y1Y2Info` `LoadCamPlatformInfo` `SaveCamPlatformInfo` `LoadFitPlatformInfo` `SaveFitPlatformInfo` `LoadCommInfo` `SaveCommInfo` `LoadCommOptionInfo` `SaveCommOptionInfo` `LoadCameraInfo` `SaveCameraInfo` `LoadPosInfo` `SavePosInfo` `LoadImageRoiInfo` `SaveImageRoiInfo` `LoadDataRecordInfo` `SaveDataRecordInfo` `LoadAlignerTypeInfo` `SaveAlignerTypeInfo` `LoadSearchToolDataInfo` `SaveSearchToolDataInfo` `LoadPlatformOptionInfo` `SavePlatformOptionInfo` `LoadPlatformLayoutInfo` `SavePlatformLayoutInfo` `LoadAuthorizeManagement` `SaveAuthorizeManagement` `LoadJobCameraInfo` `SaveJobCameraInfo` `LoadCalibMoveImagePosInfo` `SaveCalibMoveImagePosInfo` `LoadImageIndexInfo` `SaveImageIndexInfo` `LoadTargetPosInfo` `SaveTargetPosInfo` `LoadObjectPosInfo` `SaveObjectPosInfo` `LoadTargetFitInfo` `SaveTargetFitInfo` `LoadObjectFitInfo` `SaveObjectFitInfo` `LoadQRCodeOption` `SaveQRCodeOption` `InitTotalProductDataInfo` `InitTotalCalibDataInfo` `ReSetTotalDataInfo` `LoadTotalCalibDataInfo` `SaveTotalCalibDataInfo` `LoadTotalProductDataInfo` `SaveTotalProductDataInfo` `LoadCalibDataInfo`×2 `SaveCalibDataInfo` `LoadProductDataInfo`×2 `SaveProductDataInfo` `IsSaveTotalCalibDataInfoOK` `IsSaveTotalProductDataInfoOK` `LoadTotalProductName` `LoadTotalCalibName` | 1310–1439 | S0–S14 各配置节 |
| 通信：`InitComm` `UninitComm` `WaitCommInfo` `UpdateCommTool` `ChangeCommType` `ReInitComm` `SetComm` `GetComm` `OpenComm` `ReOpenComm` `CloseComm` `StartReceiveComm` `StopReceiveComm` `ReceiveCommInfo` `ReceiveCommInfo2` `SendCommInfo` `IsCommOpen` `CommShakeHands` `OMLIsOnCommShakeHands`(内联 1472) | 1447–1472 | `WaitCommInfo` 返回 0 失败/1 成功/2 超时 |
| 共享通信：`GetShareCommInfoArray` `AddPlatShareComm` `GetShareCommType` `IsShareCommPlatformParalle` `IsShareCommCurPlatform` `ShareCommNextPlatform` `LockShareComm` `UnlockShareComm` | 1477–1496 | 多平台共用一个口：串行令牌或并行加锁 |
| `struct _tagCommObj`（构造 1517–1522）+ `m_CommObj[2]` | 1501–1526 | 每口：vcComm、有效标志、状态、`CCommProtocolXYDFast`、6 个日志对象 |
| 对位参数：`GetTotalProuductData` `GetTotalCalibData` `GetProductAlignerParam` `GetObjectMultiMarkMode` `GetTargetMultiMarkMode` `SearchProcess_TargetMultiMarkMode` `SearchProcess_ObjectMultiMarkMode` `SearchProcess_PickMultiMarkMode` `SearchProcess_OmitRePick` `SetPosGuiInvisible_TargetMultiMark` `SetPosSearchResult_TargetMultiMark` `SnapSearchImage_TargetMultiMark` `SetPosGuiInvisible_ObjectMultiMark` `SetPosSearchResult_ObjectMultiMark` `SnapSearchImage_ObjectMultiMark` `GetVirtualObjectMarkEnable` `SetProductCameraShutter`(纯虚) `GetDataRecordDirectory` `SetCurProductIndex` `SetCurCalibDataIndex` `SetCurProductVirtualAln` `UpdateChangeProductSetDisplay` `SetCurCalibDataAndProductIndex` `ProductEmpty` `ProductCopy` `ProductNew` `CopyXMLDataFile` `CopyCalibXMLDataFile` `SetAlignerPrecision` `SetAlignerMaxTime` `SetCurAlignerOffsetIndex` `SetCurAlignerOffset` `GetCalibTargetMarkPatternMode` `GetProductCalibTargetMarkPatternMode` `GetCalibMarkPatternMode` `GetWholeCalibCacuPos` `GetWholeCalibCacuPosEnable` `GetAlignerProcessInfo` `SetAlignCheckInfo`×2 `InitAlignerSizeInfo` `PostMessageUpdateAlignerTargetSizeInfo` `GetAlignerTargetSizeInfo` `PostMessageUpdateAlignerObjectSizeInfo` `GetAlignerObjectSizeInfo` `PostMessageUpdateAlignerTargetStdSizeInfo` `GetAlignerTargetStdSizeInfo` `PostMessageUpdateAlignerObjectStdSizeInfo` `GetAlignerObjectStdSizeInfo` `PostMessageUpdateAlignerTargetAngleInfo` `GetAlignerTargetAngleInfo` `PostMessageUpdateAlignerObjectAngleInfo` `GetAlignerObjectAngleInfo` `PostMessageUpdateAlignerTargetStdAngleInfo` `GetAlignerTargetStdAngleInfo` `PostMessageUpdateAlignerObjectStdAngleInfo` `GetAlignerObjectStdAngleInfo` | 1545–1627 | 产品/补偿/精度/次数/尺寸检查 |
| 功能设置：`GetCameraNum` `GetPosNum` `GetTargetPosNum` `GetObjectPosNum` `GetSysPlatformIndex` `SetPlatformInfo` `GetPlatformInfo` `SetCamPlatformInfo` `GetCamPlatformInfo` `SetFitPlatformInfo` `GetFitPlatformInfo` `SetMidPlatformInfo` `GetMidPlatformInfo` `SetDlgSearchToolData` `GetDlgSearchToolData` `SetAlignerTypeInfo` `GetAlignerTypeInfo` `SetCommParam` `GetCommParam` `SetSysPlatformInfo` `GetSysPlatformInfo` `GetSysPlatformInfoEx` `GetVSconfig` `SetSysDataRecord` `GetSysDataRecord` `SetPlatformOptionInfo` `GetPlatformOptionInfo` `SetPlatformLayoutInfo` `GetPlatformLayoutInfo` `SetCommParamInfo` `GetCommParamInfo` `SetCommOptionInfo` `GetCommOptionInfo` `GetCommOptionInfoXML` `UpdateCommOptionInfo` `SetSystemOptionConfig` `SetParamToXYDCommProtocol` `SetParamCommRegAddr` `GetParamCommRegAddr` `IsSysMemoryUsedRateWarning` `IsDiskUsedRateWarning` `SetSysStatusInfo`(内联 1706) `UpdateDataRecordTxtAddr` `UpdateDataRecordTxtAddrTime` `UpdateDataRecordTxtAddr_ForTxtLog` `UpdateDataRecordTxtAddrTime_ForTxtLog` `SinglePlatformProductManage` `CalibrateParam_LogRecord` `CalibrateResult_LogRecord` `IsAxisMoveOverRun` `ConvertXYD2UvwrAndJudge` `CheckProductDataCalibDataConsistency` | 1645–1726 | `IsAxisMoveOverRun(cp)` 行程限位判定；`ConvertXYD2UvwrAndJudge` 转 UVW 判超限 |
| 释放：`DeletePlatformInfo` `DeleteCameraPlatformInfo` `DeleteFitPlatformInfo` `DeleteMidPlatformInfo` `DeleteDlgSearchToolInfo` `DeleteAlignerTypeInfo` `DeleteCommInfo` `DeleteSysPlatformInfo` `DeleteVisionASMConfig` | 1730–1738 | |
| Cim：`SetCurrentCimData` `GetCurrentCimData` `UpdateCimDataInfo` | 1757–1759 | |
| 模板工具：`InitSearchToolRepositoryThread` `SaveSearchToolRepositoryThread` `ProductSearchToolLoadState` `UpdateCurVisionASMTool` `UpdateVisionASMTool` `CreateSearchTool` `CloneSearchTool` | 1832–1840 | |
| 对象模板/轴缓存：`InitAlnObjectSearchToolRepository` `SaveAlnObjectSearchToolRepository` `AddRepoAlnObjectSearchTool` `DeleteRepoAlnObjectSearchTool` `UninitAlnObjectSearchToolRepository` `SetRepoAlnObjectSearchTool` `GetRepoAlnObjectSearchTool`×2 `GetRepoAlnObjectSearchToolCount` `GetAlnObjectSearchCandidatePatShutterEnable` `GetAlnObjectSearchCandidatePatEnable` `ExecuteAlnObjectSearch` `GetAlnObjectSearchResult` `GetAlnObjectSearchResults` `GetAlnObjectSearchResultNumber` `InitObjectPlatformAxisPos` `UnInitObjectPlatformAxisPos` `InitObjectCamAxisPos` `UnInitObjectCamAxisPos` `InitObjectCamAxisPlatformAxisPos` `UnInitObjectCamAxisPlatformAxisPos` `SetTempObjectPlatformAxisPos` `SetTempObjectCamAxisPos` `SetTempObjectCamAxisPlatformAxisPos` `SetTempObjectPlatformAxisPos_MultiEx` `SetTempObjectMarkSearchResults_MultiEx` `SetObjectMarkSearchResults` `SetObjectPlatformPos`×2 `SetObjectCamPlatformPos`×2 `SetObjectCamAxisPlatformAxisPos` `SetObjectCamPlatformPos_MultiEx` `SetObjectCamAxisPlatformAxisPos_MultiEx` `SetObjectInfoToAlignTool_MultiEx` | 1849–1905 | |
| 虚拟对象：`InitAlnVirtualObjectSearchToolRepository` `SaveAlnVirtualObjectSearchToolRepository` `AddRepoAlnVirtualObjectSearchTool` `DeleteRepoAlnVirtualObjectSearchTool` `UninitAlnVirtualObjectSearchToolRepository` `SetRepoAlnVirtualObjectSearchTool` `GetRepoAlnVirtualObjectSearchTool`×2 `GetRepoAlnVirtualObjectSearchToolCount` `ExecuteAlnVirtualObjectSearch` `GetAlnVirtualObjectSearchResult` | 1944–1958 | |
| 目标模板/轴缓存：`InitAlnTargetSearchToolRepository` `SaveAlnTargetSearchToolRepository` `AddRepoAlnTargetSearchTool` `DeleteRepoAlnTargetSearchTool` `UninitAlnTargetSearchToolRepository` `SetRepoAlnTargetSearchTool` `GetRepoAlnTargetSearchTool`×2 `GetRepoAlnTargetSearchToolCount` `GetAlnTargetSearchCandidatePatShutterEnable` `GetAlnTargetSearchCandidatePatEnable` `ExecuteAlnTargetSearch` `GetAlnTargetSearchResult` `GetAlnTargetSearchResults` `GetAlnTargetSearchResultNumber` `ExecuteAlnCrossBenchSearch` `InitTargetPlatformAxisPos` `UnInitTargetPlatformAxisPos` `InitTargetCamAxisPos` `UnInitTargetCamAxisPos` `InitTargetCamAxisPlatformAxisPos` `UnInitTargetCamAxisPlatformAxisPos` `InitCrossBenchTargetPlatformAxisPos` `UnInitCrossBenchTargetPlatformAxisPos` `SetTempTargetPlatformAxisPos` `SetTempTargetCamAxisPos` `SetTempTargetCamAxisPlatformAxisPos` `SetTempMutiTargetPlatformPos` `SetTempCrossBenchTargetPlatformAxisPos` `SetTempTargetPlatformAxisPos_MultiEx` `SetTempTargetMarkSearchResults_MultiEx` `SetTargetMarkSearchResults` `SetTargetPlatformPos`×2 `SetTargetCamPlatformPos`×3 `SetTargetCamAxisPlatformAxisPos` `SetTargetCamPlatformPos_MultiEx` `SetTargetCamAxisPlatformAxisPos_MultiEx` `SetTargetInfoToAlignTool_MultiEx` | 1979–2043 | |
| 关联模板：`InitAlnCalibTargetSearchToolRepository` `SaveAlnCalibTargetSearchToolRepository` `AddRepoAlnCalibTargetSearchTool` `DeleteRepoAlnCalibTargetSearchTool` `UninitAlnCalibTargetSearchToolRepository` `SetRepoAlnCalibTargetSearchTool` `GetRepoAlnCalibTargetSearchTool`×2 `GetRepoAlnCalibTargetSearchToolCount` `ExecuteAlnCalibTargetSearch` `GetAlnCalibTargetSearchResult` `GetCalibSearchResult` `ExecuteAlnCalibTargetAutoSearch` | 2090–2107 | |
| 检测模板：`InitAlnInspectSearchToolRepository` `SaveAlnInspectSearchToolRepository` `AddRepoAlnInspectSearchTool` `DeleteRepoAlnInspectSearchTool` `UninitAlnInspectSearchToolRepository` `SetRepoAlnInspectSearchTool` `GetRepoAlnInspectSearchTool`×2 `GetRepoAlnInspectSearchToolCount` `GetAlnInspectSearchCandidatePatEnable` `ExecuteAlnInspectSearch` `GetAlnInspectSearchResult` `GetAlnInspectSearchResults` | 2137–2153 | |
| 标定模板：`InitCalibObjectSearchToolRepository` `SaveCalibObjectSearchToolRepository` `AddRepoCalibObjectSearchTool` `DeleteRepoCalibObjectSearchTool` `UninitCalibObjectSearchToolRepository` `SetRepoCalibObjectSearchTool` `GetRepoCalibObjectSearchTool`×2 `GetRepoCalibObjectSearchToolCount` `ExecuteCalibTargetSearch` `GetCalibTargetSearchResult` | 2175–2189 | |
| 状态栏/报警：`GetAlnSearchPatIndex` `GetAlnSearchResult` `HideObjTarGuiResultInSpect` `ShowOriginalCommCommandInfo` `ShowTranslateCommCommandInfo` `ShowRegisterCommCommandInfo` `ShowAlignResultInfo` `PackReceTranslateInfo` `PackSendTranslateInfo` `GetWarningInfoFilePath` `AddWarningInfo` `ClearWarningInfo` `GetWarningInfo` `PostMessageUpdateAlignerWarningInfo` `SetStatusBarInfo` `GetStatusBarInfo` `PostMessageUpdateStatusBarInfo` `PostMessageUpdateAlignerProcessInfo` `PostMessageUpdateCurProductAlignInfo` `PostMessageUpdateAlignPrecisionInfo` `PostMessageUpdateAlignOffsetInfo` `PostMessageUpdateCommCommandInfo` `PostMessageUpdateAlignerProcessInfodResult` `ShowPlatformMovmentInGUi` `PostMessageShowMutiTargetImagePosToDisplay` `SendMessageTimeOutUpdateChangeProductSetDisplay` | 2215–2260 | 换品种时改用 SendMessageTimeout(10000 ms) 交主线程设 GuiDisplay |
| 对位工具：`InitAlignTool`(纯虚)/`InitAlignTool(int)` `UnInitAlignTool`×2 `GetAlignTool`(内联 2304) `ExecuteCalibrateWholeDmcodeMarkPosInfo`×2 `ExecuteCalibWholeDmCodeBoardImgToBoard` `ExecuteCalibrateWholeDmcodeBoardBoardToPlat`×2 `ExecuteCalibWholeDmCodeBoard` `CalculateObjectToVirtualMarkOffset` `SetObjectMarkToVirtualMarkOffset` `CalculateObjectToVirtualMarkOffset_NoVitualSearch` `SetAlignExProductIndex` `GetAlignExProductIndex` `ExecuteAlign` `IsWeightAlign` `GetProductBaseAndWeightPosInfo` `SetCalibPlatformPos` `GetCalibPlatformAxisMovePos`×2 `GetCalibCenterPlatformAxisMovePos` `ExecuteCalibrateTarget` `ExecuteCalibrateDmCodeBoard` `ExecuteCalibrateDmCode`×2 `ExecuteCalibrate`×2 `ExecuteCalibrateFCBS` `ExecuteCopyCalibrateData` `ExecuteCalibrateWholeDmcodeBoardBoardToPlatFCBS` `ExecuteCalibrateBoard` `ExcutePlatformCalibrateRefine`(纯虚) `SetCalibCamPlatformPos` `GetAllCalibratedInfo` `SetSameCalibrateInfo` `CaculateTargetFixOffset` `IsAlignFinished` `IsAlignSucceed` `IsAlignPrecisionFinished` `IsBendingAlignFinished` `GetAlignPlatformMovementResults` `GetAlignPlatformMovementResults_ForBendAlign` `GetAdjustAlignPlatformMovementResults` `GetAlignProductOffset` `GetAlignProductOffsetXYPD` `GetAlignPlatformOffset` `GetAlignPlatformPosOffset` `GetAlignPlatformPickRevise` `GetAlignCameraMovementResults` `GetAlignFitPlatformOffset` `SetCurCalibratedInfo` `SaveCalibratedInfoToCurProduct` `SetVirtualPlatformPos`×2 `SetVirtualCamPlatformPos` `SetVirtualMarkSearchResults` | 2298–2447 | 指令调对位库的入口（见下「对位工具接口」） |
| 二维码标定 GUI：`AddAllGuiCalibrateGraphicsToDisplay` `RemoveAllGuiCalibrateGraphicsFromDisplay` `AddGuiCalibrateGraphicsToDisplay` `RemoveGuiCalibrateGraphicsFromDisplay` `ShowAllGuiCalibrateGraphics` `ShowGuiCalibrateGraphics` `SetCalibrateTargetMarkGuiPos` `PostMessageUpdateGuiCalibrateTargetGraphics` `ExecuteAlnCalibTargetDmCodeSearch` | 2462–2474 | |
| 折弯：`BendingAlignProcessInfo` `BendingCircleProcessInfo` `GetBendInspectResult` `PostMessageUpdateBendingProcessInfo` `PostMessageUpdateBendingCircleInfo` `PostMessageUpdateBendingDetalInfo` `VisionInspectBendRecord` | 2498–2505 | |
| `GetPlatformOffsetFromImageOffset` | 2532 | 图像偏差→平台偏差 |
| 点胶：`LoadGluePathPlanInfo` `SaveGluePathPlanInfo` `UpdateCurVisionGluePath` `SetAlignParamGlueTeachInfo` `InitCurVisionGluePath` `ExecuteCameraToGlue` `ExecuteBenchMarkGlue` `GetObjectPlatformPos` `GetObjectMarkPlatformPos` `GetTargetPlatformPos` `GetTargetMarkSearchResults` | 2543–2557 | |
| 杂项：`ExecuteGitCommit` `InitErrCode` `SetErrCodeCmd` `SetErrCodeProc` `SetErrCodeType`×3 `SetErrCodeTypeWithManualMark` `SetErrCodeProcTime` `ShowErrInfo` `ShowAlignErrInfo` `SetManualTriggerCmdEnable` `RecvManualTriggerCmd` `ManualTriggerCmd` `SaveUseTimeStatic` `GetDlgSearchWnd` `SetDlgSearchWnd` `SetGuiDisplay_DlgSearch` `UpdateDisplayImage_DlgSearch` `PostMessageUpdateDisplayImage_DlgSearch` | 2571–2611 | 错误码记录、手动注入指令、耗时统计 |

### vsVisionAlignDef.h

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| 宏 `PRECISIONXYUNIT 1000.0` `PRECISIONDUNIT 1.0` `PRECISIONXYDOTNUM 2` `PRECISIONDDOTNUM 4` `GUANLIANBOARDNUM 9` | 44–48 | 界面显示 XY 用 μm（×1000）；关联靶标 9 点 |
| typedef `VecUINT` `VpSearchTool` `VpGuiText` `VbSearchToolChanged` | 49–52 | |
| `CCalibData`：构造×3、析构、`operator=`、`IsValid` `IsCalibrateInfoValid` `GetCalibrateParamNum` `GetpCalibratedInfoNum` `DeleteObjectSearchTools` `ResetObjectSearchTools` `SetCalibMarkPatternMode` `GetCalibMarkPatternMode` `SetCalibHomographyDOF` `GetCalibHomographyDOF` `SetWholeCalibCacuPos` `GetWholeCalibCacuPos` `SetWholeCalibCacuPosEnable` `GetWholeCalibCacuPosEnable` | 71–128 | 单个标定：各位置标定参数/结果、模板/二维码模式、单应自由度、全局二维码旋转中心位置 |
| `CTotalCalibData`：构造/析构 `GetCount` `SetItem` `SetItemGrow` `GetItem` `GetItemPtr` `AddItem` `RemoveItem` `ClearItem` `CopyItem` `Clear` `GetCurCalibIndex`(内联 152) `SetCurCalibIndex`(内联 153) `RemoveInvalidItems` `SetCalibIndex` `GetCalibIndex` `GetCalibCountFa`(内联 168) `GetCalibCountChd` `GetDlgCalibIndex` `GetCurDlgCalibIndex`(内联 172) `SetCalibNameFa` `GetCalibNameFa` `SetCalibNameCh` `GetCalibNameCh` `AddCalibLastChdIndex`(内联 180) `UpdateCalibLastChdIndex` `GetCalibLastChdIndex` | 131–190 | 标定集合 + 大/小品种二级索引 |
| `enum eGlueGuiGraphicType` | 192–199 | 0 点、1 偏移起点、2 偏移终点、3 线段、4 圆弧 |
| `tagGluePathElementData::tagGluePathElementData` | 201–251 | 点胶元素：Mark/轴/平台/图像 三点、速度 50、角度、类型、偏移距离 |
| `CGluePathElement`：构造×4、`operator=`、析构、`SetDisplay` `UpdateGuiData` `SetLineWidth` `SetLineColor` `SetSelected` `IsSelected` `GetPathType` `SetCoordOffset` `SetGluePathElementData` `GetGluePathElementData` `SetParentPath` `AddStartOffsetPoint` `AddEndOffsetPoint` `GetStartOffsetPointCount` `GetEndOffsetPointCount` `GetStartOffsetPoint`×2 `GetEndOffsetPoint`×2 `RemoveOffsetPoint` `GetOffsetPoint` `GetTeachMarkCount` `GetTeachMarkElement` `CreateGUID` `DeleteGuiGraphic` `CreateGuiGraphic` `GetCircularArc` | 253–320 | 点胶路径元素（带起/终偏移点子元素） |
| `CGluePathTool`：构造×2、析构、`operator=`、`GetAlignPathElementImageStartPoint/EndPoint/MidPoint` `GetAlignPathElementPlatformStartPoint/EndPoint/MidPoint` `SetAlignPathElementPlatformStartPoint/EndPoint/MidPoint` `GetGlueTeachMarkNum` `GetGlueSearchMarkNum` `SetGlueSearchMarkImagePos` `GetGlueSearchMarkImagePos` `SetProductMarkPos` `GetGlueSearchMarkPlatformPos` `SetGlueSearchMarkAxisPos` `GetGlueSearchMarkAxisPos` `GetGlueTeachPosOffset` `GetGlueTeachPointAxisPos` `GetGlueTeachPointPlatformPos` `GetGlueTeachPointAngle` `LoadModelFromFile` `SaveModelToFile` `IsValid` `GetPathElementCount` `GetPathElementPtr` `GetPathElementType` `ClearElement` `CreateGUID` `SetGuiDisplay` `GetGuiDisplay` `SetImage` `GetImage` `UpdateProductMarkShow` `CreatePlatformCoord` `CreateMarkCoord` `SetCamToGlueOffset` `GetCamToGlueOffset` `AddFixedGui` `CleanFixedGui` | 322–432 | 点胶路径工具：2 个定位 Mark、胶针-相机偏置、示教点 |
| `CProductData`：构造×3、析构、`operator=` `IsValid` `DeleteTargetSearchTools` `DeleteObjectSearchTools` `DeleteVirtualObjectSearchTools` `DeleteCalibTargetSearchTools` `DeleteInspectSearchTools` `DeleteGluePathTools` `ResetTargetSearchTools` `ResetObjectSearchTools` `ResetVirtualObjectSearchTools` `ResetCalibTargetSearchTools` `ResetInspectSearchTools` `GetObjectSearchToolChanged` `GetTargetSearchToolChanged` `GetVirtualObjectSearchToolChanged` `GetCalibTargetSearchToolChanged` `GetInspectSearchToolChanged` `GetCalibObjectSearchToolChanged` `SetObjectSearchToolChanged`×2 `SetTarSetSearchToolChanged`×2 `SetVirtualObjectSearchToolChanged`×2 `SetCalibTarSetSearchToolChanged`×2 `SetInspectSearchToolChanged`×2 `SetCalibObjectSearchToolChanged`×2 `IsSearchToolChanged` | 436–521 | 单个产品：对位参数指针、5 类模板库[位置][候补]、点胶路径[扩展]、改动标记 |
| `CTotalProductData`：构造/析构 `GetCount` `SetItem` `SetItemGrow` `GetItem` `GetItemPtr` `AddItem` `RemoveItem` `ClearItem` `CopyItem` `Clear` `GetCurProductIndex`(内联 546) `SetCurProductIndex`(内联 547) `RemoveInvalidItems` `SetProductIndex` `GetProductIndex` `GetProductCountFa`(内联 562) `GetProductCountChd` `GetDlgProductIndex` `GetCurDlgProductIndex`(内联 566) `SetProductNameFa` `GetProductNameFa` `SetProductNameCh` `GetProductNameCh` `AddLastChdIndex`(内联 574) `UpdateLastChdIndex` `GetLastChdIndex` | 526–584 | 产品集合 + 大/小品种二级索引 |
| `tagPosInfo::tagPosInfo`（`CPosInfo`） | 587–596 | 位置有效、相机号 |
| `enum CShareCamType` / `tagShareCamInfo::tagShareCamInfo` | 599–616 | 相机共享 |
| `enum CImageType` | 619–624 | 0 bmp、1 jpeg、2 png |
| `tagImgPreProcessParam`：构造、`operator=` `operator==` `operator!=` | 627–676 | 图像预处理（形态学 0–7、结构元 0–6） |
| `tagCameraParam`：构造、`operator=` | 679–790 | 相机参数 |
| `tagImageRoi`：构造、`operator=` | 793–840 | 镜像/旋转/十字线/Gamma/预处理 |
| `tagSysDataRecord`：构造、`operator=` | 844–1032 | 日志/存图/VDB 配置 |
| `tagOffSetShowParam`：构造、`operator=` | 1038–1057 | 补偿备注显示 |
| `tagPlatformOption`：构造、`operator=`（`CPlatformOptionInfo`） | 1060–1547 | 平台选项（对位/标定/通信/补偿/拾取/拍照/点胶） |
| `tagPlatformPosLayoutInfo`：构造、`operator=` | 1550–1571 | 视图布局 |
| `tagCommOptionInfo`：构造、`operator=` | 1574–1611 | 发送延时、超时、重发、**X/Y/D 单位幂**、数据长度类型 |
| `enum ShareCommType` / `tagPlatShareComm::tagPlatShareComm` | 1614–1633 | |
| `tagShareCommInfo`：构造、析构、`Lock` `Unlock` | 1636–1661 | |
| `CShareCommInfoArray`：构造/析构 `ClearPlatShareCommInfo` `AddPlatShareComm` `GetShareCommType` `GetShareCommIndex` `GetShareCommSrcPlatformIndex` `SetCurCommPlatformIndex` `GetCurCommPlatformIndex` `GetNextCommPlatformIndex` `LockCurPlatformIndex` `UnlockCurPlatformIndex` | 1665–1707 | |
| `tagCimData`：构造、`operator=` `operator!=` `operator==` | 1710–1788 | Cim 上传数据 |
| `tagCommRegAddr`：构造、`operator=` `SaveModelToFile` `LoadModelFromFile` | 1790–2020 | 寄存器地址类配置（含在线补偿地址） |
| `tagCommParamInfo`：构造、`operator=` `SaveModelToFile` `LoadModelFromFile` | 2024–2194 | 通信类型/协议/寄存器单双字 |
| `tagPermissionEntries`：构造、`SaveModelToFile` `LoadModelFromFile` | 2197–2328 | 权限项 |
| `Group_Max_Num` / `enum CAuthorizeGroup` / `enum CAuthorizeItem` | 2329–2439 | 权限分组与条目编号（组×100+序号） |
| `template CTree`：构造×2、`AddChild`×2 | 2441–2474 | 权限树 |
| `MaxCodeNums 12` | 2477 | 最大指令码个数 |
| `CVisionASMConfig`：构造 `CheckProductDataCalibDataConsistency` `CreateAuthorizeTree` `DeleteTree` `DeleteTreeChild` `FindItem` `GetCheckedByItem` `SaveToXML` `LoadFromXML` `SetItemValue` `DefaultAuthorizeSet` | 2480–2531 | 单平台运行参数总容器（通信 ×2） |
| `DMCODECORNERSNUM 200` / `CGuiGraphics` 构造/析构 | 2533–2559 | 标定图元 |
| 全局 `DirectoryIsExist` `CreateDirectoryPro` `ClearDirectoryPro` `RemoveDirectoryPro` `RenameDirecotryPro` | 2568–2572 | 目录工具 |
| 注释掉的 `AngleOffsetCalculate` / `XYOffsetCalculate` / `AngleDiagonalCalculate` | 2575–2620 | 死代码（对角补偿） |
| 全局 `GetSysInfoString` `GetLogDirecotryPath` | 2631–2633 | |

## 工作原理

### 1. FACO 内嵌的 AOI 在线补偿（vsBaseOnlineOffset.cpp）

**定位**：唯一调用点是 `vcXYDVisionAlign::OnlineAlignExFACO`（`vsXYDVisionAlign.cpp:34097` 起），位于条件检查与 CSV 表头处理之后、`ExecuteAlign()` 之前（`vsXYDVisionAlign.cpp:34700–34706`，注释写明「放在执行对位计算之前、各种条件检查之后，以防止多次触发 FACO 时重复补偿」）。联得版两处调用已注释（`vsXYDVisionAlign_Liande.cpp:4561,10108`）。**返回值被忽略**：补偿失败或没触发时 FACO 照常对位。

**时序（每次 FACO 一轮）**（vsBaseOnlineOffset.cpp:113–222）：
1. 取当前产品；为空则返回（:141）。
2. 开关：平台选项 `m_bEnableOnlineOffset`（WorkStationConfig 的 `EnableOnlineOffset`，缺省 FALSE，vsVisionAlignDef.h:1254）**且**产品级 `GetOnlineOffsetEnable()`（产品 XML `OnlineOffsetInfo/EnableOnlineOffset`）都为真才继续；否则只记一行日志返回（:147–156）。
3. 读 PLC（`CommunicateGetAlignOffsetOnline`，:224–292）：
   - 打包读：起始地址 `m_nOnlineOffsetDataRegAddr`（`CCommRegAddr`，缺省 **300**，XML 键 `OnlineOffsetDataRegAddr`，vsVisionAlignDef.h:1816/1892），**13 个数据、强制按双字**读（即 26 个字寄存器）（`CommProtocolXYDFast_LianDe.cpp:5766–5791`）。
   - 解析：`v[0]` = 原始整数（触发位）；`v[i] = raw_i / 10^{CommXUnitExp}`（i=1..12，**12 个全用 X 的单位幂**，缺省 4）（`CommProtocolXYDFast_LianDe.cpp:5793–5827`）。打包失败设 `eCommProRegPackReadErr(4005)`，解析失败设 `eCommProRegAnalysizeReadDataErr(4006)`；收发失败直接返回 FALSE（:233–261）。
   - `(int)v[0] == 0` → 日志「触发位未写触发，不进行计算」，返回 FALSE（:279–283）。
   - 否则删除 `v[0]`，剩 12 个测量值；调用 `ClearPlcOffsetTrigger` 往**同一起始地址**写 1 个值 `PLC_CMD_VAL_NOT_TRIGGERED = 0`（`RegisterAddressDef.h:274`；写入时单/双字取决于 `m_bRegType`，`CommProtocolXYDFast_LianDe.cpp:5829–5853`）。该写操作在 :300–305 与 :311 **连发两次**，第一次结果被丢弃。
4. 把 12 个值写入产品 `COnlineOffset::m_dMeasureVal[0..11]`，`SetOnlineOffset` 回产品，并复制到 `m_CurOnlineOffsetInfo`（:177–188）。
5. `ExecuteOffset5v5` 算相对补偿 (ΔX, ΔY, Δθ)（:199）。
6. `SetBaseOffset(Δ)`：在 `m_csAlignerOffset` 内读当前产品基础补偿 B，令 B' = B + Δ（三分量逐项相加），写回产品 `m_pAlignerParam` 与对位工具 `m_pAlignerTool->GetProductAlignerParam()`，出锁后 `SaveProductDataInfo(当前产品)` 落盘（:69–111）。**无上限钳位**。
7. 记耗时 `SaveUseTimeStatic(1, "在线补偿计算耗时…")`，写 CSV（:215–217）。

**测量量下标约定**（由各计算函数的取值反推）：

| 下标 | 含义 | 参与 |
|---|---|---|
| M0 / M1 | 上边左点 / 上边右点（Y 向边距） | 上边角度；Y：左上 / 右上 |
| M2 / M3 | 右边上点 / 右边下点（X 向边距） | 右边角度；X：右上 / 右下 |
| M4 / M5 | 下边左点 / 下边右点 | 下边角度；Y：左下 / 右下 |
| M6 / M7 | 左边上点 / 左边下点 | 左边角度；X：左上 / 左下 |
| M8 / M9 / M10 / M11 | 上孔 Y / 右孔 X / 下孔 Y / 左孔 X | 圆孔补偿 |

配套配置（`COnlineOffset`，`CBBInclude/vsAlignToolParam.h:454–692`）：`m_bEnableUsed[12]`（E_i，缺省全 TRUE）、`m_dSpcVal[12]`（标准值 S_i，缺省 0.1）、`m_dSpcSize[6]`（缺省 10；[0]=短边/竖边 W，[1]=长边/横边 L，[2..5] 圆孔四边距）、`dRatioOffsetX/Y/D`（类缺省 0.7，但产品 XML 缺键时读成 1，`vsBaseVisionAlign.cpp:21970–21998`）、`m_dCircleWeight`（缺省 0.8）、`m_bReverseX/Y/D`。产品 XML 节点 `OnlineOffsetInfo` 下键：`EnableOnlineOffset ReverseX ReverseY ReverseD CircleWeight dRatioOffsetX/Y/D SpcName%d SpcEnable%d SpcValue%d MeasureValue%d (0..11) SpcSize%d (0..5)`（`vsBaseVisionAlign.cpp:25850–25886`）。

**角度**（`CalcAngleWithSide`，:541–622；`CalcVisionOffsetAngle`，:395–441），单位度：

- 上边（E0∧E1）：θ_T = asin(|M0−M1| / L)·180/π，符号：M0 < M1 取 +，否则 −。
- 下边（E4∧E5）：θ_B = asin(|M4−M5| / L)，M4 > M5 取 +。
- 右边（E2∧E3）：θ_R = asin(|M2−M3| / W)，M2 < M3 取 +。
- 左边（E6∧E7）：θ_L = asin(|M6−M7| / W)，M6 > M7 取 +。
- θ = 参与边的算术平均；无参与边时 θ = 0。注意判定用的是**严格不等**，相等时取 −0（数值即 0）。

**旋转位移**（`CalcRotationOffsetXY`，:624–638）：a = L/2，b = W/2，把矩形左下角 (−a, −b) 绕中心转 θ：
δx = |a(1−cosθ) + b·sinθ|，δy = |b(1−cosθ) − a·sinθ|。

**角点 X/Y 补偿**（`CalcOffsetX` :640–725，`CalcOffsetY` :727–795；s(θ<0) 表示 θ<0 时取 −δ 否则 +δ）：

| 角点 | X（用 δx） | Y（用 δy） |
|---|---|---|
| 左上 | c = M6 + s(θ<0)·δx；返回 c − S6 | c = M0 + s(θ<0)·δy；返回 c − S0 |
| 左下 | c = M7 + s(θ>0)·δx；返回 c − S7 | c = M4 + s(θ>0)·δy；返回 S4 − c |
| 右上 | c = M2 + s(θ>0)·δx；返回 S2 − c | c = M1 + s(θ>0)·δy；返回 c − S1 |
| 右下 | c = M3 + s(θ<0)·δx；返回 S3 − c | c = M5 + s(θ<0)·δy；返回 S5 − c |

参与条件：X 用 E2(右上) E3(右下) E6(左上) E7(左下)；Y 用 E0(左上) E1(右上) E4(左下) E5(右下)。ΔX_edge、ΔY_edge = 参与项平均，无参与为 0（:443–539）。

**圆孔**（:797–972）：a' = (SpcSize2 + SpcSize3)/2（两分支相同），b' = |SpcSize4 − SpcSize5|/2，同式算 δx'、δy'。
左孔(E11)：c = M11 + s(θ<0)δx'，返回 c − S11；右孔(E9)：c = M9 + s(θ>0)δx'，返回 S9 − c；上孔(E8)：c = M8 + s(θ<0)δy'，返回 c − S8；下孔(E10)：c = M10 + s(θ>0)δy'，返回 S10 − c。
CX = **−** mean(左, 右)，CY = **−** mean(上, 下)（:344–345 乘 −1）。

**合成**（`ExecuteOffset5v5`，:320–393）：
- 若（目标对象不分离且位置数 = 4 或 5）或（分离且位置数 = 8 或 10），则 ΔX = ΔX_edge(1−w) + CX·w，ΔY 同理（w = CircleWeight）；否则只用边。
- 取反：ReverseX/Y/D 为真则对应量乘 −1。
- 乘系数：ΔX·rX、ΔY·rY、Δθ·rD。结果另存回 `m_CurOnlineOffsetInfo.dOffsetX/Y/D`。

**这是一个积分闭环**：每片产品的 AOI 结果只产生「相对量 × 系数」，累加进基础补偿，基础补偿永久保存在产品里。

**日志与 CSV**：
- 文本日志 `D:\VisionASMLog\OnlineOffset_Platform{平台号，0 起}.txt`，超 5,000,000 字节整个删掉（:15–23, 25–66）。
- CSV `{m_stUploadData.strSavePath，缺省 E:\2DCodeRecord}\OnlineOffsetRecord{平台号+1}.csv`；首次写表头 `DATE,TIME,ID,Current_OffsetX/Y/D,Total_OffsetX/Y/D,AOI_X1,AOI_Y1,…,AOI_X4,AOI_Y4,AOI_CU,AOI_CR,AOI_CD,AOI_CL`（2 位置不分离或 4 位置分离时无孔列）；行：日期 `YYYY.MM.DD`、时间 `HH:MM:SS:mmm`、`m_strProductID1`（对象 ID）、本次 Δ（%.4f）、累加后总量（%.4f）、AOI 列按 **X1=M4, Y1=M0, X2=M2, Y2=M1, X3=M3, Y3=M7, X4=M5, Y4=M6, CU=M8, CR=M9, CD=M10, CL=M11** 写出（:1036–1044）。

### 2. 错误码体系（VisionAlignErrCode.h）

- `ErrCode`：`nCmd`（当前指令枚举）、`nPos`（位置位掩码，第 i 位 = 位置 i+1）、`nErrCode`、`nTime`（ms）、`strProcess`（:229–236）。
- 写入接口在 `vsBaseVisionAlign.cpp:53971–54179`：`InitErrCode` 清零；`SetErrCodeType(e, pos)` 把位置位 **或** 进掩码；`SetErrCodeTypeWithManualMark(pos)` 手动选点成功后从掩码中去掉该位，掩码清空时错误码回 `eOK`；`ShowAlignErrInfo` 把对位库 `GetAlignErrInfo1()` 的 −1…−10 映射为 7100–7109，其它为 −1。
- 显示（`GetString`，:560–660）：
  - 流程名：按 `nCmd` 查 `m_mpVisionProcess`，查不到为「未知指令流程」；-2 = 「空闲流程」。
  - 成功：`"{strProcess}[耗时:{nTime}ms]"`；失败：对 i=0..MAXPOSNUM−1（MAXPOSNUM=10，`vsAlignToolDef.h:21`）每个置位输出 `[位置{i+1}]`，再接 `"{strProcess}[{nErrCode}]"`。
- 流程名表（:448–550）：界面一律显示 **V 前缀**（如 `目标拍照[VTGT]`、`对位计算[VAAL]`、`标定[VCLB]`、`功能指令[VCHB]`），而 PLC 侧指令是 F 前缀；联得定制指令显示原名（`GRAB` `FCLB` `VRST` `VSPC` `RGST` `FCHB` `FCCI` `FOBC` `FTGC` `FACO` `FALP` `FPRD`）。
- **错误码只走界面**：`ShowErrInfo` 写状态栏并 `AddWarningInfo(流程名, 文字, "%d")`；协议层不引用 `ErrType`。

错误码速查（与指令相关的部分）：

| 码 | 名 | 用途 |
|---|---|---|
| 0 / −1 | eOK / eUnKnowError | |
| 1000–1007 | 未注册、平台信息/配置空、相机数/位置数错、通信/对位工具空、系统配置错 | |
| 2000–2023 | 产品索引越界、产品/对位参数/标定空、各类模板无效（2010 对象、2011 目标、2012 检测、2013 虚拟、2014 关联、2015 标定）、大小品种操作失败 | FSPC 等 |
| 2024–2030 | 对象/目标产品尺寸、角度、图像尺寸、图像中心偏差报警 | 检查模式 |
| 2031–2036 | 定位参数错、**搜索失败 2032**、标定定位失败、候补未开、设置虚拟 Mark 失败 | 拍照类指令 |
| 2037 | 多工位同步时不支持指令切产品 | FSPC |
| 2038–2040 | 灰度矩形空盘检测：搭边 / 空盘 / 数量不一致 | 空盘检测 |
| 2041 | eFalpPickSearchFirst：取拾取数据前未拍照 | **FALP** |
| 3000–3003, 3010–3011 | 相机未采集 / 采集超时 / 掉线 / 采集失败；曝光参数错 / 曝光超时 | |
| 4000–4011, 4021–4023 | 轴位置空、收发失败/超时、寄存器读写打包/解析失败、远程目标位置索引错、非寄存器协议、贴合轴位置空 | 通信 |
| 5000 / 5001 | 指令参数错 / 未知指令 | |
| 6000–6017 | 全局二维码、靶标映射、标定计算失败、求精轴位置数错、**非 XY+D 平台 6006**、关联模板未开、基准 Mark 拾取信息空、**FCBP 不支持目标对象不分离 6016**、二维码定位失败 | FCLB/FCBS/FCBP |
| 7000–7002 | 目标未定位 / 对象未定位 / **偏差量超限 7002** | 对位类 |
| 7100–7109 | 对位库细分错误 | `ShowAlignErrInfo` |
| 7200–7203 | 拾取轴位置相同/不同、未开多标记点、基准注册标定失败 | FALP |
| 7300–7310 | 点胶路径无效、位置空、数量不一致、轴顺序错、起/中/终点 X/Y 超限、胶针-相机关系失败 | FGLU |
| 7400–7412 | 折弯：参数未启用、Lx/Rx/Ly/Ry/Ld/Rd/目标/对象尺寸超限、水平/竖直偏差超限、未启用折弯检测、虚拟 Mark 失败 | 折弯 |
| 7500 | 未启用焊接参数 | **FWEL** |
| 8001–8016 | 精度获取失败/为负、设置次数失败、补偿获取/超限/设置失败、ACF 检测失败、二维码读/存/结果/检测失败、建路径/写 CSV 失败、目标补偿未开、Mark 位置无效、**有限次数内未达精度 8016** | FALL/FALC/FOFS/FCHB… |
| 9000 / 9001 | 内存 / 硬盘使用率报警 | |

### 3. 视觉对位基类中跨指令的状态（vsBaseVisionAlign.h）

指令之间靠这些成员传递状态（实现见 vsXYDVisionAlign.cpp / vsBaseVisionAlign.cpp）：

- **Mark 图像坐标缓存**：`m_mpTargetMarkImagePos`、`m_mpObjectMarkImagePos`（每位置一条，目标/对象拍照写、FACO/FAAL 读，:2053, 1915）；固定 Mark `m_mpFixTargetMarkImagePos / m_mpFixObjectMarkImagePos`（:2054, 1916）；`m_mpVirtualMarkImagePos`（:1964）、`m_mpCalibTargetMarkImagePos`（:2113）、`m_mpInspectMarkImagePos`（:2159）、`m_mpCalibMarkImagePos`（:2194）、目标旋转后 `m_mpTargetRotatedMarkImagePos`、十字基准 `m_mpCrossBenchMarkImagePos`（:2056–2057）。
- **拍照时轴位置缓存**：`m_vpTargetPlatformAxisPos / m_vpTargetCamAxisPos / m_vpTargetCamAxisPlatformAxisPos`（:2061–2063），对象同名三组（:1918–1920），十字基准 `m_vpCrossBenchPlatformAxisPos`（:2064）；写入口 `SetTemp*AxisPos(nPosIndex, …)`。
- **扩展产品（MultiEx）缓存**：`m_vvp…_MultiEx[扩展][位置]`、`m_vmpTarget/ObjectMarkImagePos_MultiEx[扩展]`（:1922–1926, 2059, 2066–2068）。
- **多目标**：`m_nMutiTargetCurIndex`、`m_vbMutiTargetMarkOK`、`m_vMutiTargetMarkImagePos`、`m_vpMutiTargetPlatformAxisPos`，上限 `MUTITARGETMAXNUM = 8`（:2070–2073, 125）。
- **搜索结果簿记**：每位置候补起止/成功序号、结果数 `m_vn{Object,Target,Virtual,CalibTarget,Inspect,Calib}Search{Start,End,Success}PatIndex`、`m_vnObject/TargetSearchResultNumber`；`m_vbSearchSucceed`、`m_vSeachResults`；成功标志 `m_bTarget/ObjectMarkSearchSucceed`；`m_bObjSearchResult / m_bTarSearchResult`（int）。
- **对位过程**：`m_nOffsetIndex`（拍照并对位的补偿序号）、`m_nAlignType`（1 绝对移动量、2 相对移动量）、`m_bAutoAlign`、`m_nAlignTime`、`m_bCmdParamAxisPosEanble`、`m_AlignerAxisInfo`（3 轴）、`m_AlignPlatformMovementAxisPos`、`m_apAlignerProcesInfo`（耗时/次数/结果/移动量/产品偏移）与 `m_vAlignerProcessInfo`（拾取工位按扩展）（:1802–1818, 1773–1774）。
- **产品 ID**：`m_strProductID`（目标 ID）、`m_strProductID1`（对象 ID）（:1747–1748）。
- **联得参数**：`m_nSystemNo_EX / m_nPlatformNo_Ex / m_nFunctionNo_Ex / m_nAlignNum_Ex`（拾取：区分拍照还是计算对位）（:1825–1828）。
- **标定**：`m_vvpMarkImagePos`（各位置标定时图像坐标，:2604）、`m_bIsAutoCalibrating`、`m_bGetAutoCalibrateBaseAxisSucceed`、`m_nCalibTargetMovePosIndex`、`m_vmmCalibTargetType`（各移动位置关联模式）、二维码标定 `m_bIsFirstCalibPos`、`m_vDmCodeCalibBoardPos`、`m_mpDmCodeImagePos/BoardPos`、`m_vBoardPosForTarFixOffset`（:2116–2122, 2478–2488）。
- **双通信**：`m_CommObj[2]`（各自协议实例与日志）、`m_pWorkThread[2]`、`m_bSuspendWorkThread[2]`、`m_csMultiComm`（单链接双通信锁）（:860–871, 1526–1532）。
- **手动注入指令**：`m_bManualTriggerCmdEnable`、`m_hManualTriggerCmdEvent`、`m_strManualTriggerCmd`（:2592–2599）。
- **常量**：轮询 PLC 间隔 80 ms、心跳 1500 ms（:39–40；`vsXYDVisionAlign.cpp:1213` 注释写「800ms」与宏不符），通信等待 30000 ms（:119）。

**对位工具接口**（指令调用对位库的门面，:2298–2447）：`ExecuteAlign(nAlnIndex=0, bInspect=TRUE)` 算偏差；`IsAlignFinished(nAlignTime, bMulAligner)` / `IsAlignPrecisionFinished(nAlignTime=0)` / `IsAlignSucceed()` 判精度与结束；`IsBendingAlignFinished(…, nBendingJudgeMode, bBendingSuccess, …)` 折弯专用判定；`GetAlignPlatformMovementResults(bUseOffset)` 取平台目标绝对位置，`GetAdjustAlignPlatformMovementResults(rX, rY, rD=1.0)` 按比例缩放，`GetAlignPlatformPosOffset()` 取输出给轴的偏差量，`GetAlignPlatformPickRevise()` 拾取修正，`GetAlignCameraMovementResults()` 独立相机下次拍照位置；标定 `ExecuteCalibrate(…, nCalibPos[, nMarkType])`、`ExecuteCalibrateFCBS`、`ExecuteCalibrateTarget(nEx)`（关联）、`ExcutePlatformCalibrateRefine(nIndex, nCommIndex)`（纯虚，求精）、`CaculateTargetFixOffset`；点胶 `ExecuteCameraToGlue / ExecuteBenchMarkGlue`；虚拟 Mark `CalculateObjectToVirtualMarkOffset`；行程 `IsAxisMoveOverRun(cp)`、`ConvertXYD2UvwrAndJudge()`。

### 4. 通信相关配置（vsVisionAlignDef.h）

**整数化倍率** `CCommOptionInfo`（:1574–1611）：`m_nCommXUnitExp = 4`、`m_nCommYUnitExp = 4`、`m_nCommDUnitExp = 5`，即寄存器整数 = 实数 × 10^exp（X/Y 0.1 μm 级，D 1e−5 度）；`m_nCommDelay = 0`（发送延时）、`m_nCommTimeOut = 30`、`m_nCommReSendTimes = 3`、`m_nCommDataLenType = 0`（0 实际长度、1 固定长度）、`m_bUsePlatformComm`。`CVisionASMConfig` 同时持有实际值 `m_commOptionInfo` 与 XML 值 `m_commOptionInfoXML`（:2512–2513）。

**寄存器地址类** `CCommRegAddr`（:1790–2020），XML 位于 `CommParamInfo{i}` 节内（`vsBaseVisionAlign.cpp:5162–5167`）：

| 字段 | 缺省 | XML 键 |
|---|---|---|
| m_nMaxReadRegAddrNum / m_nMaxWriteRegAddrNum | 200 / 200 | MaxReadRegAddrNum / MaxWriteRegAddrNum |
| m_nQrDataRegAddr / m_nQrDataRegAddrNum | 0 / 0 | QrDataRegAddr / QrDataRegAddrNum |
| m_bHighLowerAddrChange（双字高低字交换） | FALSE | **HightLowerChange**（原拼写） |
| m_nOnlineOffsetDataRegAddr | 300 | OnlineOffsetDataRegAddr |
| m_cCommCimDataSend | — | 子节点 CimData |
| m_bEnableRWObj / m_nObjMode（0 写、1 读）/ m_nObjAddr | FALSE / 0 / 1000 | EnableRWObj / RWObjMode / RWObjAddr |
| m_bReadCamAxis / m_nReadCamAxisAddr | FALSE / 2000 | EnableReadCamAxis / ReadCamAxisAddr |

**通信参数** `CCommParamInfo`（:2024–2194）：`CommType`（缺省 eSerial）、`CmdParamOrderType`（eCPOrderXYD=0）、`ProtocolType`（eProCmdFast=0）、`ExProtocolType`（eExProDefault=0）、`RegDataTypeIndex`（0；DM/EM 区）、`RegiterType`（TRUE=双字）、`UseSpecialComm`（FALSE）。`CVisionASMConfig` 中 `m_pCommParam[2] / m_CommParamInfo[2] / m_CommRegAddr[2]` 支持两个通信口（:2496–2498）。

**共享通信**（:1614–1707）：多平台共用一口时，`CShareCommInfo` 记录口号、平台数、当前可通信平台号（令牌）与平台列表；串行方式下 `ShareCommNextPlatform` 交令牌，并行方式下 `LockShareComm/UnlockShareComm` 加锁。

### 5. 平台选项中影响指令行为的项（`CPlatformOptionInfo`，:1060–1547）

| 字段 | 缺省 | 影响 |
|---|---|---|
| m_dAxisMoveMaxX/Y/D，…_LowerLimit | +5 / −5 | 防撞：平台单次移动量上下限（超出 → 7002 类） |
| m_dAxisMoveMaxX1/X2/Y1/Y2 及下限 | ±5 | UVW 平台各轴限位 |
| m_nMoveLimitJudgeMode | 0 | 限位判定方式（XYD 或换算 UVW） |
| m_bEnableAlignAfterSearch | FALSE | FOBC/FOBJ/FTGC/FTGT 拍完直接对位 |
| m_bEnableAlignBenchCenter | FALSE | FAAL/FALG/FACO 另写「居中对位」轴位置到指定寄存器 |
| m_bReadWriteAxisPosWithCmd | FALSE | 轴位置随指令参数一并读写 |
| m_bOneAlignPrecision / m_nOneAlignPrecisionRePlcSymbol | FALSE / 2 | FACO 一次对位精度判定及其回复标志值 |
| m_nFTOCRePlcSymbol | 0 | FTOC 回复标志 |
| m_bFVALOnlineGrab | FALSE | FVAL 对位中在线抓图 |
| m_bEnableOnlineOffset | FALSE | 本节在线补偿总开关 |
| m_bAlignOneTime / m_bSendMulAlignResult / m_bEnableMutiTarget / m_bEnableMultiMarkMode | FALSE | 一次对位、多结果、多目标、多标记点 |
| m_bAskStagePosEachMove | TRUE | 每次平台移动前询问平台位置 |
| m_bSaveAlignPos | TRUE | 保存对位位置 |
| m_bBenchTarget / m_bBenchObject | TRUE / FALSE | 对位完成后清目标/对象拍照状态 |
| m_bEnableSearchCindidate / m_bSearchTimes / m_nSearchTimes | FALSE / FALSE / 1 | 候补、失败重拍次数 |
| m_bEnableSearchShutter | FALSE | 搜索时切曝光 |
| m_bManualAf{Tar,Obj}SearchFail(+ShowButton) | FALSE | 失败后手动选标 |
| m_bExe{Object,Target}CheckModeWhenAlign | FALSE | 检查模式推迟到对位时执行 |
| m_dOffsetMaxX/Y/D | 1 / 1 / 0.5 | 补偿上限 |
| m_dVersusOffsetMaxX/Y/D | 0.01 / 0.01 / 0.005 | 相对补偿上限（在线补偿**未**使用） |
| m_bOmitRePickObjectEnable / m_dRePickOffsetMaxX/Y | FALSE / 10 / 10 | FALP 忽略重复拾取 |
| m_bPickAlignRelativeOffset / m_bPickMoveSearchMark / m_bEnablePickPosUpdate / m_bLastPickSetting | FALSE | 拾取选项 |
| m_bEnableAlignAfterCalcGluePath / m_dGlueAxisMove{Min,Max}{X,Y} | FALSE / 0 / 10 | FGLU 算完后对位、点胶绝对位置防撞范围 |
| m_bCalibSendRelativePos | FALSE | 标定时发送相对位置 |
| m_bCalibrateChange{X,Y,D}Direction | FALSE | 标定中反置轴方向 |
| m_eTarAutoCalibAlignMode | eAlignDefort | 目标也 9 宫格标定时的对位模式 |
| m_bObjectSearchExProduct / m_bTargetSearchExProduct / m_bAlignExProduct | TRUE | 指令是否携带扩展产品序号参数（兼容老版） |

### 6. 其它数据结构要点

- 产品/标定容器：`CTotalProductData` / `CTotalCalibData` 用 `m_vProductIndexFaChd[i][j]` 把「大品种 i、小品种 j」映射到全局产品号（0 起），并记每个大品种最后选中的小品种（:578–583, 184–189）。`CProductData` 的模板库是 `vector<VpSearchTool>`，下标 [位置][候补]（:478–482）；拷贝是浅拷贝（:435 注释）。
- `tagCameraParam` 缺省：640×480、7.5 fps、曝光 10、增益 0，曝光范围 0.01–50，增益 0–100，关联曝光 0.01，触发 ePTNotTrigger / 上升沿 / Line0 / 延时 1 μs（:719–752）。
- `tagImageRoi`：旋转 0/1/2/3 = 0°/90°/180°/270°（:797）。
- `tagSysDataRecord` 缺省：按天模式起始 8 点、最多 48 个时间目录、磁盘上限 90%（:946–949）。
- `CimData`：精度、检查模式最大差值 [对象, 目标]、产品号（缺省 1）、软件版本（:1710–1788）。

## 接口与调用关系

- 本分片调用：
  - `CommProtocolXYDFast_LianDe.cpp:PackPlcReadAlignOffsetOnline / AnalyzeAswPlcAlignOffsetOnline / PackPlcWriteSetPlcOffsetTrigger_LianDe`（:5766, 5793, 5829）；
  - `vcXYDVisionAlign::CommunicateSendReadRegStr / CommunicateSendWriteRegStr`（vsXYDVisionAlign.cpp）；
  - `vcBaseVisionAlign::SaveProductDataInfo / SetErrCodeType / SaveUseTimeStatic / GetSysPlatformInfo / GetPlatformOptionInfo`（vsBaseVisionAlign.cpp）；
  - `CAlignerParam::Get/SetAlignerBaseOffset / Get/SetOnlineOffset / GetOnlineOffsetEnable`（vsAlignTool10）；
  - `SaveCSVToDisk`（vsXYDVisionAlign 系列）。
- 调用本分片：
  - `vcXYDVisionAlign::OnlineAlignExFACO` → `CalculateOffsetOnline`（vsXYDVisionAlign.cpp:34702）；
  - `vcBaseVisionAlign::ShowErrInfo / ShowAlignErrInfo` → `CErrCodeInfo::GetString`（vsBaseVisionAlign.cpp:54055, 54164）；`DlgOperationInfo.cpp:152` → `GetErrCodeList`；
  - `vsBaseVisionAlign.cpp:2673–2674 / 5166–5167 / 9198–9199 / 9621–9622` → `CCommParamInfo / CCommRegAddr` 的 Load/Save；`vsBaseVisionAlign.cpp:30025, 30085, 52093` → 把 `m_nOnlineOffsetDataRegAddr` 下发协议（`SetAOIDataRegAddr`）。
- 结构体实现：`vsVisionAlignDef.cpp`（CCalibData / CProductData / CGluePathTool / CShareCommInfoArray / CVisionASMConfig 等）、`vsBaseVisionAlign.cpp`（类成员）。

## 复刻要点

1. **在线补偿只挂在 FACO**：位置必须在条件检查之后、对位计算之前；失败不影响 FACO 后续流程，也不改变 FACO 回 PLC 的结果。
2. **寄存器格式**：从 `OnlineOffsetDataRegAddr`（缺省 300）起读 13 个**双字有符号整数**（无论全局单/双字设置），第 0 个为触发位，其余 12 个除以 10^{XUnitExp}（缺省 10^4，**Y 值也用 X 的幂**）。触发位非 0 才计算；计算前先往同一地址写 0 清触发（写入宽度跟随 `RegiterType`）。PLC 侧时序（据代码推断，源码无文档）：AOI 结果到后先写 12 个数据、再写触发位 ≠0，之后某次 FACO 顺带消费；视觉清 0 即表示「已消费」，没有单独的应答寄存器。
3. **数学必须逐项照抄**：asin（非 atan）、符号判定的严格不等式、旋转位移取绝对值再按 θ 正负加减、左/上用 c−S、右/下用 S−c、圆孔结果再乘 −1、位置数条件（4/5 不分离、8/10 分离）才混合圆孔、先取反后乘系数、最终**累加**进基础补偿且无钳位。
4. 系数缺省值有二义：类构造 0.7，XML 缺键为 1；按产品 XML 实际值复刻，迁移旧配置时缺键按 1。
5. 基础补偿变化后要同时更新对位工具里的参数并立即保存产品（BetterVision 每片 FACO 都写一次产品 XML）。
6. CSV 列序与「AOI_X1=M4, Y1=M0…」这一奇怪映射若要给现场既有分析表使用，需原样保留。
7. 错误码数值（2032 搜索失败、7002 超限、8016 次数用尽等）只用于界面/报警/日志；Quartz 若要与现场排障习惯一致，可保留同号，但**不得**写入 PLC。
8. 整数化倍率缺省 X/Y=4、D=5；寄存器配置键名照原拼写（`HightLowerChange`、`RegiterType`）读写，便于直接导入旧配置。
9. 轮询 PLC 间隔 80 ms、心跳 1500 ms、通信等待 30 s 是现场时序基线。

## 疑点与缺陷

1. **单字配置下不清触发位**：`PackPlcWriteSetPlcOffsetTrigger_LianDe` 仅在 `m_bRegType` 为真时打包（`CommProtocolXYDFast_LianDe.cpp:5836`），否则返回 TRUE 但报文为空，触发位永不清 → 之后每次 FACO 都会用同一组 AOI 数据重复累加补偿。读却强制双字，读写宽度不一致。
2. `ClearPlcOffsetTrigger` 把同一写报文连发两次，第一次结果丢弃（vsBaseOnlineOffset.cpp:300–311）。
3. `SetBaseOffset` 没有任何上限检查（`m_dOffsetMaxX/Y/D` 和相对上限 `m_dVersusOffsetMax*` 都未使用），异常 AOI 值会无限累加。
4. `asin` 参数未钳到 [−1, 1]：两点差大于边长（或 SpcSize 配成 0）时得 NaN，NaN 会写进基础补偿并落盘。
5. `OnlineOffsetRecordCsv` 无条件 `vAOIData.at(8..11)`（:1044），在判断「无孔列」之前取值；若数据少于 12 个会抛 `std::out_of_range`（当前协议固定 12 个，暂不触发）。
6. 日志文字与代码不符：`CalcVisionOffsetX` 日志把 [2][3][6][7] 标为「左上/左下/右上/右下」，代码实际是右上/右下/左上/左下（:451 vs :456–477）；`CalcVisionOffsetY` 末尾日志写「平均补偿X」（:535）。
7. `CalcCircleRotationOffsetXY` 的 if/else 两分支对长半边完全相同（:881–888），短半边取差的一半——疑似原意是「较大减较小」，与命名「Half」不完全吻合；圆孔几何定义没有文档，需按原式复刻。
8. 文本日志用平台号 0 起（`OnlineOffset_Platform%d`），CSV 用平台号 +1，命名口径不一。
9. `VCRemoveFile1` 超 5 MB 直接删除整个日志，不轮转。
10. `CErrCodeInfo` 构造中 `eCalibErro` 插入两次（:385, 436），map 保留第一次；若干英文文案张冠李戴（如 `eProductsizeIsNull`、`eCalibExecuteFailed` 的英文都是 "Platform Move Is Over Flow"，`eCalibIndexIsErr` 英文为 "Product Index Out Range"）。`eCommGetCamAxisPosIsNull=4011` 夹在 4000 与 4001 之间声明，编号不连续。
11. `ShowAlignErrInfo` 连续两次 `GetString`，第二次固定中文覆盖第一次（`vsBaseVisionAlign.cpp:54164–54165`），英文界面下对位错误仍显示中文。
12. `CInitSearchToolThreadParam` 拷贝构造未复制 `m_vbSearchToolChanged`（vsBaseVisionAlign.h:508–527）。
13. `tagSysDataRecord::m_strImageDataRecordPath` 既不初始化也不在 `operator=` 中复制，全工程无其它引用（vsVisionAlignDef.h:888），属死字段。
14. `tagCommParamInfo::m_bRegiterType` 声明为 `bool` 却以 `(BOOL)` 读入（:2030, 2181），无害但类型混用。
15. `vsXYDVisionAlign.cpp:1213` 注释说心跳「间隔 800ms」，宏 `HEART_BEAT_CYCLE_TIME` 实为 1500。
16. `PRECISIONXYUNIT/PRECISIONDUNIT` 仅用于界面显示（`DlgVisionRunAlignInfo.cpp:596–598`），不影响协议数值。
