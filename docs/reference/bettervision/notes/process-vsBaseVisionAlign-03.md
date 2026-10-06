# process-vsBaseVisionAlign-03 视觉对位基类（第 3/6 段：Job.xml 读写尾段、数据记录目录、初始化、通信打开/心跳、相机参数）

> 范围：`VisionASM10/vsBaseVisionAlign.cpp` 第 23511–33709 行（共 10199 行，已逐段全部读完）。
> 本段**不含任何 PLC 指令（FTGT/FOBJ/FACO/FALG/FAAL/FCLB/FCBS/FALP/FGLU/FCHB/FWEL…）的处理函数**；它提供的是这些指令运行时依赖的"底座"：产品参数（Job.xml）的持久化格式、通信口的建立/重连/心跳、通信整数化倍率的来源、日志与存图目录、相机曝光增益下发、每个位置的运行期状态数组初始化。指令执行步骤见其他分片（vsXYDVisionAlign*.cpp、CommProtocol*）。

## 覆盖清单

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| vcBaseVisionAlign::LoadProductDataInfo（尾段） | 20969–25559（本段 23511–25559） | 从 `Jobs\NNN\Job.xml` 读产品参数；本段读模板/候选/虚拟对象/关联/检测/各类搜索曝光/二维码标定参数，收尾写入产品表 |
| vcBaseVisionAlign::SaveProductDataInfo | 25561–27271 | 把一个产品的 CAlignerParam 全量写成 `Jobs\%03d\Job.xml` |
| （注释掉）vcBaseVisionAlign::LoadTotalProductDataInfoOld | 27273–27366 | 旧版 Jobs.xml 迁移加载，已整体注释 |
| （注释掉）vcBaseVisionAlign::LoadTotalCalibDataInfoOld | 27368–27466 | 旧版 JobCalibs.xml 迁移加载，已整体注释 |
| vcBaseVisionAlign::IsSaveTotalCalibDataInfoOK | 27470–27503 | 校验 JobCalibs.xml 存在且含 PlatType/JobCalibNum/CurIndex |
| vcBaseVisionAlign::IsSaveTotalProductDataInfoOK | 27505–27542 | 校验 Jobs.xml 存在且含 PlatType/JobNum/CurIndex |
| vcBaseVisionAlign::LoadTotalProductName | 27544–27645 | 从 Jobs.xml 读大/小品种名称表 |
| vcBaseVisionAlign::LoadTotalCalibName | 27647–27749 | 从 JobCalibs.xml 读大/小标定品种名称表 |
| vcBaseVisionAlign::DeletePlatformInfo | 27752–27759 | 释放 m_pVisionASMConfig->m_pPlatformInfo |
| vcBaseVisionAlign::DeleteDlgSearchToolInfo | 27762–27769 | 释放 m_pDlgSearchToolInfo |
| vcBaseVisionAlign::DeleteAlignerTypeInfo | 27772–27779 | 释放 m_pAlignerTypeInfo |
| vcBaseVisionAlign::DeleteMidPlatformInfo | 27782–27789 | 释放中间平台信息 |
| vcBaseVisionAlign::DeleteCameraPlatformInfo | 27792–27802 | 释放相机平台信息 |
| vcBaseVisionAlign::DeleteFitPlatformInfo | 27805–27815 | 释放贴合平台信息 |
| vcBaseVisionAlign::DeleteCommInfo | 27818–27859 | 按串口/网口具体类型释放 m_pCommParam[idx] |
| vcBaseVisionAlign::DeleteSysPlatformInfo | 27862–27869 | 释放 m_pPlatformInfo |
| vcBaseVisionAlign::DeleteVisionASMConfig | 27872–27879 | 释放 m_pVisionASMConfig |
| vcBaseVisionAlign::SetSystemOptionConfig | 27883–27886 | 记下系统选项指针 |
| vcBaseVisionAlign::SetSysPlatformInfo | 27889–27899 | 整体覆盖系统平台信息 |
| vcBaseVisionAlign::GetSysPlatformInfo | 27901–27911 | 拷出系统平台信息 |
| vcBaseVisionAlign::GetSysPlatformInfoEx | 27913–27918 | 返回系统平台信息引用 |
| vcBaseVisionAlign::GetVSconfig | 27921–27931 | 返回总配置指针 |
| vcBaseVisionAlign::SetDlgSearchToolData | 27934–27940 | 覆盖定位工具对话框信息 |
| vcBaseVisionAlign::GetDlgSearchToolData | 27942–27947 | 取定位工具对话框信息引用 |
| vcBaseVisionAlign::SetAlignerTypeInfo | 27950–27956 | 覆盖对位类型信息 |
| vcBaseVisionAlign::GetAlignerTypeInfo | 27958–27963 | 取对位类型信息引用 |
| vcBaseVisionAlign::SetSysDataRecord | 27966–27970 | 覆盖数据记录配置 |
| vcBaseVisionAlign::GetSysDataRecord | 27973–27977 | 取数据记录配置引用 |
| vcBaseVisionAlign::UpdateDataRecordTxtAddr | 27981–28278 | 不分时间目录时，建 VSLog\WSn 下各目录并设定全部日志文件路径 |
| vcBaseVisionAlign::UpdateDataRecordTxtAddr_ForTxtLog | 28280–28410 | "自定义路径但取消文本日志自定义"时把文本日志改回 VSLog\WSn |
| vcBaseVisionAlign::GetWarningInfoFilePath | 28412–28415 | 返回 WarningInfo.txt 路径 |
| vcBaseVisionAlign::UpdateDataRecordTxtAddrTime | 28418–28677 | 按小时/按天子目录建目录并设定日志与存图路径 |
| vcBaseVisionAlign::UpdateDataRecordTxtAddrTime_ForTxtLog | 28679–28801 | 同上的"文本日志回落 VSLog"版本 |
| vcBaseVisionAlign::CheckRemoveFolderImage | 28803–28972 | 存图目录按磁盘占用率/目录数滚动删除 |
| vcBaseVisionAlign::CheckRemoveFolder | 28974–29143 | 日志目录按磁盘占用率/目录数滚动删除 |
| （#if 0）vcBaseVisionAlign::CheckRemoveFolder 旧版 | 29144–29378 | 旧算法（按时长阈值+循环删到磁盘达标），未编译 |
| vcBaseVisionAlign::CheckRemoveFolderThread | 29381–29398 | 每 1 s 调两个清理函数的后台线程 |
| vcBaseVisionAlign::SetMainWnd | 29413–29425 | 设主窗口，返回旧值 |
| vcBaseVisionAlign::GetMainWnd | 29427–29430 | 取主窗口 |
| vcBaseVisionAlign::SetMainRunWnd | 29433–29445 | 设运行窗口 |
| vcBaseVisionAlign::SetMainFrameWnd | 29447–29459 | 设主框架窗口（CVisionASMDlg） |
| vcBaseVisionAlign::SetOperatingInfoShowWnd | 29461–29470 | 设操作信息显示窗口 |
| vcBaseVisionAlign::InitVisionASM | 29473–30152 | 平台总初始化：目录→相机→位置状态数组→图像变换→通信协议/口→工具→点胶路径→工作线程 |
| vcBaseVisionAlign::UpdateCurVisionASMTool | 30155–30206 | 按当前产品（或整个大品种）初始化搜索/对位工具 |
| vcBaseVisionAlign::UpdateVisionASMTool | 30210–30270 | 对指定产品依次初始化 6 类搜索工具库与对位工具 |
| vcBaseVisionAlign::GetTotalProuductData | 30274–30284 | 返回产品总表指针 |
| vcBaseVisionAlign::GetTotalCalibData | 30287–30297 | 返回标定总表指针 |
| vcBaseVisionAlign::SetMidPlatformInfo | 30300–30340 | 按中间平台类型深拷贝平台信息 |
| vcBaseVisionAlign::GetMidPlatformInfo | 30342–30345 | 取中间平台信息 |
| vcBaseVisionAlign::InitComm | 30351–30418 | 创建串口/网口通信对象（含共享通信） |
| vcBaseVisionAlign::UninitComm | 30421–30440 | 删除通信对象（共享时不删） |
| vcBaseVisionAlign::SetCommParam | 30443–30510 | 深拷贝串口/网口参数 |
| vcBaseVisionAlign::GetCommParam | 30513–30521 | 取通信参数指针 |
| vcBaseVisionAlign::UpdateCommTool | 30524–30527 | 等价 OpenComm |
| vcBaseVisionAlign::OpenComm | 30530–30844 | 设协议类型/超时/终止符/PLC 基址并打开口 |
| vcBaseVisionAlign::ReOpenComm | 30847–30956 | 心跳周期内掉线重连 |
| vcBaseVisionAlign::CloseComm | 30959–30990 | 关闭通信口 |
| vcBaseVisionAlign::StartReceiveComm | 30992–31020 | 开始接收 |
| vcBaseVisionAlign::StopReceiveComm | 31023–31051 | 停止接收（状态置 eCommStop） |
| （注释掉）vcBaseVisionAlign::ReceiveCommInfo | 31054–31131 | 旧单通信版收报，已注释 |
| （注释掉）vcBaseVisionAlign::ReceiveCommInfo2 | 31136–31228 | 旧收报（带前导串），已注释 |
| （注释掉）vcBaseVisionAlign::SendCommInfo | 31231–31321 | 旧发报，已注释 |
| vcBaseVisionAlign::IsCommOpen | 31324–31346 | 通信是否有效（含共享） |
| vcBaseVisionAlign::WaitCommInfo | 31349–31373 | 轮询等待一帧，返回 0/1/2 |
| vcBaseVisionAlign::ReCreateInitCameras | 31379–31414 | 重建全部相机对象并初始化 |
| vcBaseVisionAlign::InitShareTargetCamera | 31418–31436 | 共享目标相机直接借用源平台相机指针 |
| vcBaseVisionAlign::InitCamera | 31440–31482 | 按设备号（序列号）初始化相机 |
| vcBaseVisionAlign::GetCameraShareType | 31485–31493 | 取相机共享类型 |
| vcBaseVisionAlign::DestroyCamera | 31496–31519 | 断开相机硬件 |
| vcBaseVisionAlign::IsShareCameraPlatform | 31522–31535 | 本平台是否有任何共享相机 |
| vcBaseVisionAlign::DestroyPreShareCamera | 31538–31562 | 改序列号前断开旧相机 |
| vcBaseVisionAlign::UninitPreShareCamera | 31565–31585 | 改序列号前删除旧相机对象 |
| vcBaseVisionAlign::UninitCamera | 31587–31618 | 释放相机对象与回调对象 |
| vcBaseVisionAlign::UninitPos | 31621–31934 | 释放某位置的搜索/存图/曝光对象与事件 |
| vcBaseVisionAlign::GetCameraNum | 31937–31945 | 相机数 |
| vcBaseVisionAlign::GetPosNum | 31948–31956 | 位置数 |
| vcBaseVisionAlign::GetTargetPosNum | 31959–31972 | 目标位置数（分离时为一半） |
| vcBaseVisionAlign::GetObjectPosNum | 31975–31988 | 对象位置数（分离时为一半） |
| vcBaseVisionAlign::SetPlatformOptionInfo | 31990–32000 | 设平台选项 |
| vcBaseVisionAlign::GetPlatformOptionInfo | 32002–32012 | 取平台选项 |
| vcBaseVisionAlign::SetCommParamInfo | 32014–32024 | 设通信参数信息 |
| vcBaseVisionAlign::GetCommParamInfo | 32025–32035 | 取通信参数信息 |
| vcBaseVisionAlign::SetPlatformLayoutInfo | 32037–32047 | 设布局信息 |
| vcBaseVisionAlign::GetPlatformLayoutInfo | 32049–32059 | 取布局信息 |
| vcBaseVisionAlign::SetCommOptionInfo | 32062–32082 | 设通信选项并刷新协议参数 |
| vcBaseVisionAlign::GetCommOptionInfo | 32083–32093 | 取生效的通信选项 |
| vcBaseVisionAlign::GetCommOptionInfoXML | 32095–32105 | 取 XML 原值通信选项 |
| vcBaseVisionAlign::UpdateCommOptionInfo | 32107–32139 | 决定整数化倍率/超时/重发并下发到两个协议对象 |
| vcBaseVisionAlign::SetCameraParam | 32142–32157 | 写相机参数 |
| vcBaseVisionAlign::GetCameraParam | 32160–32202 | 读相机参数（共享目标合并源相机曝光增益等） |
| vcBaseVisionAlign::GetCameraShareSrcParam | 32205–32222 | 共享源读自身相机参数 |
| vcBaseVisionAlign::SetPosCameraParam | 32224–32230 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosCameraParam | 32233–32239 | 位置→相机转发 |
| vcBaseVisionAlign::SetPosInfo | 32243–32258 | 设位置信息 |
| vcBaseVisionAlign::GetPosInfo | 32261–32276 | 取位置信息 |
| vcBaseVisionAlign::GetPosCameraIndex | 32278–32286 | 位置所用相机号 |
| vcBaseVisionAlign::GetCameraFirstPosIndex | 32288–32304 | 某相机的第一个位置 |
| vcBaseVisionAlign::IsCameraFirstPosIndex | 32306–32325 | 该位置是否是其相机的首位置 |
| vcBaseVisionAlign::GetSearchResult | 32328–32342 | 返回对象/目标整体搜索结果标志 |
| vcBaseVisionAlign::GetSearchResultv | 32344–32352 | 追加拷出每位置搜索成功数组 |
| vcBaseVisionAlign::SetCameraVideoMode | 32355–32378 | 设视频模式（5=自定义 ROI） |
| vcBaseVisionAlign::SetCameraFrameRate | 32382–32397 | 设帧率参数 |
| vcBaseVisionAlign::SetCameraShutter | 32399–32422 | 设曝光参数（共享目标写源平台） |
| vcBaseVisionAlign::SetCameraGain | 32424–32448 | 设增益参数（共享目标写源平台） |
| vcBaseVisionAlign::SetPosCameraVideoMode | 32451–32457 | 位置→相机转发 |
| vcBaseVisionAlign::SetPosCameraFrameRate | 32461–32467 | 位置→相机转发 |
| vcBaseVisionAlign::SetPosCameraShutter | 32469–32475 | 位置→相机转发 |
| vcBaseVisionAlign::SetPosCameraGain | 32477–32483 | 位置→相机转发 |
| vcBaseVisionAlign::SetPosCameraGamma | 32486–32496 | 设位置图像变换的 Gamma |
| vcBaseVisionAlign::SetCameraWhiteBalanceRatio | 32498–32525 | 设白平衡（共享目标写源平台） |
| vcBaseVisionAlign::GetCameraWhiteBalanceRatio | 32527–32553 | 取白平衡（共享目标取源平台） |
| vcBaseVisionAlign::SetPosWhiteBalanceRatio | 32554–32560 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosWhiteBalanceRatio | 32561–32567 | 位置→相机转发 |
| vcBaseVisionAlign::SetImageROIParam | 32570–32727 | 设图像旋转/镜像/Gamma/预处理（单相机时作用全部位置） |
| vcBaseVisionAlign::GetImageROIParam | 32730–32750 | 取 ImageRoi |
| vcBaseVisionAlign::SetPosImageROIParam | 32753–32865 | 对同相机的后续位置设 ImageRoi 并同步共享相机 |
| vcBaseVisionAlign::GetPosImageROIParam | 32868–32883 | 取位置 ImageRoi |
| vcBaseVisionAlign::UpdateCameraStatus | 32888–32920 | 下发触发模式/曝光/增益/白平衡 |
| vcBaseVisionAlign::UpdateCameraVideo | 32923–33081 | 视频模式更新（实际只重设曝光） |
| vcBaseVisionAlign::UpdateCameraFrameRate | 33084–33168 | 空实现（全部注释），恒 TRUE |
| vcBaseVisionAlign::UpdateCameraShutter | 33171–33223 | Freeze→SetCurShutter→Grab |
| vcBaseVisionAlign::UpdateCameraGain | 33226–33283 | Freeze→SetCurGain→Grab |
| vcBaseVisionAlign::UpdateCameraWhiteBalance | 33285–33337 | Freeze→SetWhiteBalanceRatio→Grab |
| vcBaseVisionAlign::UpdateCameraToCeartainStatus | 33340–33386 | 无校验地下发曝光+增益 |
| vcBaseVisionAlign::GetCameraVideoMode | 33389–33416 | 仅检查在线，恒 TRUE |
| vcBaseVisionAlign::GetCameraFrameRate | 33419–33461 | 空实现，恒 TRUE |
| vcBaseVisionAlign::GetCameraShutter | 33464–33507 | 从相机读当前/最小/最大曝光 |
| vcBaseVisionAlign::GetCameraGain | 33509–33551 | 从相机读当前/最小/最大增益 |
| vcBaseVisionAlign::GetCameraPixelFormat | 33554–33587 | 从相机读像素格式 |
| vcBaseVisionAlign::UpdatePosCameraStatus | 33590–33596 | 位置→相机转发 |
| vcBaseVisionAlign::UpdatePosCameraVideo | 33599–33605 | 位置→相机转发 |
| vcBaseVisionAlign::UpdatePosCameraFrameRate | 33608–33615 | 位置→相机转发 |
| vcBaseVisionAlign::UpdatePosCameraShutter | 33618–33624 | 位置→相机转发 |
| vcBaseVisionAlign::UpdatePosCameraGain | 33627–33633 | 位置→相机转发 |
| vcBaseVisionAlign::UpdatePosCameraToCeartainStatus | 33638–33644 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosCameraVideoMode | 33647–33653 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosCameraFrameRate | 33656–33662 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosCameraShutter | 33665–33671 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosCameraGain | 33673–33679 | 位置→相机转发 |
| vcBaseVisionAlign::GetPosCameraGamma | 33681–33691 | 取位置 Gamma |
| vcBaseVisionAlign::GetPosCameraPixelFormat | 33694–33700 | 位置→相机转发 |
| vcBaseVisionAlign::SetCameraShutterByProduct | 33702–33711（本段止于 33709） | 把产品的 5 类"位置×候选"搜索曝光表拷到运行态 |

本段引用的宏/常量（定义不在本段）：`TARGETCANDIDATENUM=OBJECTCANDIDATENUM=INSPECTCANDIDATENUM=5`、`ALIGNOFFSETNUM=25`、`CALIBSEPARATECAMMOVENUM=2`（CBBInclude/vsAlignToolDef.h:22-30）；`BENCH_FIX_POSNUM=4`、`CALIBMOVEPOSNUM=12`、`CALIBBOARDMARKPOSNUM=2`（CBBInclude/vsAlignToolParam.h:94-95,932）；`MUTITARGETMAXNUM=8`、`INIT_CAMERA_FAILED=0x80000000`、`INIT_CAMERA_PARAM_FAILED=0x40000000`、`INIT_COMMU_FAILED=0x20000000`、`INIT_VISION_ALIGN_TOOL_FAILED=0x10000000`、`INIT_CREATE_THREAD_FAILED=0x08000000`、`HEART_BEAT_CYCLE_TIME=1500`（vsBaseVisionAlign.h:40,125,141-145）。本段无新的宏/全局表/结构体定义。

## 工作原理

### 1. Job.xml（单个产品参数）的格式与读写规则

**路径**：`<EXE目录><PlatformDetailSavePath>\Jobs\NNN\Job.xml`，`NNN = %03d(nIndex+1)`，即产品 0 存到 `001`（vsBaseVisionAlign.cpp:27234-27236, 27270）。Save 时逐级 `CreateDirectory` 补齐不存在的父目录（27239-27268）。根元素 `JobConfig`，下有两个一级节点：`AlignParam`（对位参数）与 `CalibDMcodeParam`（二维码标定参数）（25607-25611, 26658-26662）。实样 `Bin/x64/VSConfig/WS0/Jobs/001/Job.xml`（UTF-8 带 BOM，CRLF）已核对：一级节点正是这两个，AlignParam 下 152 个二级元素，顺序与 SaveProductDataInfo 一致。数值以 `%f` 六位小数文本写出（如 `0.010000`）。

**AlignParam 下的写出顺序（SaveProductDataInfo 25616-26588）**——要与 BetterVision 互读就必须保持同名同层级：
1. `AlignMaxTime`（最大对位次数，CAlignerParam::m_nAlignerMaxTime）、`AlignerPrecisionType`、`AlignPrecision{X,Y,D}`（对位精度阈值，单位 mm/度）（25616-25624）。
2. `SearchDelayTime`、`ObjectSearchDelayTime`、`ObjectSearchDelayTime2`、`EnableObjectSearchDelayTime2`（ms）（25626-25629）。
3. `ProductOffsetInfo{EnableProductOffset{X,Y,D}Direction, EnableProductOffset{X,Y,D}Setting}`（补偿方向反转、XY 对调）（25635-25645）。
4. `AlignOffsetCoordType`（0=Mark 坐标系，1=平台坐标系，见 vsAlignToolParam.h:1972）、`AlignBaseOffset{X,Y,D}`、`AlignOffset0..N-1{X,Y,D,Tip}`（N=GetAlignerOffsetNum，实样为 25）（25648-25676）。
5. 多次对位目标补偿：`EnableAlnTargetOffset`、`EnableAlnSendTargetOffsetToPLC`、`AlnTargetOffsetX/Y`（25679-25682）；下料补偿 `AlignBenchOffset0..N-1{X,Y,D}`（25685-25700）。
6. `AlignCheckInfo{MultiCalibExtensionMaxNum, CheckInfo_k{...}}`：每个 CheckInfo 含 `CheckTargetAndObjectDis, CheckMode, CheckTargetDis, TargetDisThreshold, TargetDis0..5, NewTargetDis0..5, CheckObjectDis, ObjectDisThreshold, ObjectDis0..5, NewObjectDis0..5, CheckTargetAngle, TargetAngleThreshold, TargetAngle0..5, CheckObjectAngle, ObjectAngleThreshold, ObjectAngle0..5`（25707-25776）——这是对位前"目标/对象 Mark 间距与角度"校验的基准与阈值。
7. `AlignPosSet`（自选点对位，由 m_AlignPosSet.SaveModelToFile 写出：`List_EnableObjectPos/Pos k`、`List_EnableTargetPos/Pos k`、`eObjectAlignPos`… 见实样）（25779-25791）。
8. `Aligner2Vs2Type..Aligner5Vs5Type`、`AlignerWeight`、`AlignerCirclePos`、`AlignerMoveType`、`AlignAngleVecticalMode`（0：目标角−对象角=+90°；1：=−90°；2：0°，vsAlignToolParam.h:1969）（25794-25806）。
9. `AlnOffsetReverseX/Y/D`（对位偏差方向取反）（25811-25813）；`EnableAlnTargetFixOffset`、`TargetFixOffsetType`、`AlnTargetFixOffset0..24{X,Y,D}`（固定 ALIGNOFFSETNUM=25 个）（25816-25830）。
10. `PositionModeInfo`（对角 Mark 补偿方式）、`ProductSizeInfo{ObjectL1,ObjectW1,TargetL2,TargetW2,OffsetXYEnable,OffsetF1,OffsetF2}`（25833-25847）。
11. `OnlineOffsetInfo{EnableOnlineOffset,ReverseX/Y/D,CircleWeight,dRatioOffsetX/Y/D,SpcName0..11,SpcEnable0..11,SpcValue0..11,MeasureValue0..11,SpcSize0..5}`（实时补偿，按 i 交错写四个键）（25851-25886）。
12. `ProductPositionVirtualInfo{EnableObjectPositionVirtualMode,EnableTargetPositionVirtualMode,ObjectPositionVirtualMode,TargetPositionVirtualMode}`（25889-25897）。
13. 焊接 `WeldInfo{EnableWeld,MovementRatioX/Y/D,AmmendRatioX/Y,WeldTargetSearchTimes,WeldSearchBench,WeldAngleBench}`（无 AmmendRatioD）（25901-25914）——FWEL 相关参数落盘处。
14. 八字对位 `EnableEightShapeAlign`、`EightShapeAlignMode`、`EightShapeAngle`（25917-25919）。
15. 折弯 `BendInfo{AlignBendInfo{…}, BendInspectBaseInfo{…}, CircleInspectBaseInfo{…}}`（25923-26029）——FCHB/折弯检测参数落盘处：
    - AlignBendInfo：`EnableBendInspect, BendType, BendImageRadio, BendAlignDmCode, BendDisOffset, BendTargetDisOffset, BendObjectDisOffset, BendResultOffset, BendLeftDisOffsetX/Y, BendRightDisOffsetX/Y, BendThreOffset, BendStanderThreX/Y, BendPressPara, BendPressOKYmin/max, BendPressNGYmin/max, BendLoadThre, BendLoadThreX/Y, BendingInspect, BendingProductID, BendInspectDmCode, BendPrecisionJudeMode, EnableAxisMoveLimit, MaxMoveX/Y/D`（最后 4 个是 2025-10 加的"折弯最大移动量"）。
    - BendInspectBaseInfo：对 LX、LY、LDis、RX、RY、RDis、TargetDis、ObjectDis、SubtractX、SubtractY 各写三键 `Base<名>`=标准值[0]、`Base<名>Low`=[1]、`Base<名>High`=[2]。CircleInspectBaseInfo 同样写 `BaseCircleRadius{,Low,High}`。
16. 拾取 `BenchTargetMarkPickInfo`（仅指针非空时写，26033-26185）：`FiducialTargetNum=n`；`FiducialTargetImgCoord`/`FiducialTargetPlatCoord` 下 `Mark{m}_{i}{X,Y,D}`（m∈0..3=BENCH_FIX_POSNUM，i∈0..n−1，注意名字是 **m 在前 i 在后**）；`PlatAxisPos`/`PickPlatAxisPos` 下 `PlatAxisPos{m}_{i}{PlatType,X,Y,D}`（指针空则 new 一个默认值写出）；`BenchPickPlatformOffset/BenchPickPlatformOffset{m}_{i}{X,Y,D,PickInfoValid}`；`CamPlatAxisPos{CamPlatType, Pos{i}{X[,Y]}}`（相机平台非 SepFix/Unknown 才写 Pos，SepXY 才写 Y）；`Valid`。
17. 分区域补偿 `AlignOffsetByArea{Enable,AreaRowNum,AreaColNum,SearchStartX,SearchStartY,SearchWidth,SearchHeight,SearchType}`（26189-26199）。
18. 模板数与候选：`TargetPatNum, TargetCandidateEnable, TargetCandidateSync, TargetMultiMarkMode{nMultiMarkMode, vbPosTar/PosSrc{s}_PosTar{t}…}, TargetCandidateOffset0..4{Enable}`；对象同构 `Object*`（26293-26354）。
19. 虚拟对象：`VObjectEnable, VObjectPatNum, VObjectOffset{Offset j{X,Y,D}}`（26358-26378）。
20. 关联（目标对象分离相机时的标定靶）：`CalibTargetMarkPatternNum, CalibTargetMarkEnable, CalibTargetMarkPatternMode, CalibTargetDMCodeOutLineEnable, CalibTargetDMCodeOutLinePercent`（26382-26386，**Save 总是写，Load 只在分离时读**）。
21. 检测：`InspectCandidateEnable, InspectCandidateSyncEnable, InspectCandidateOffset0..4{Enable}`（26391-26404）。
22. 五张"位置×候选"搜索曝光表：`AllTargetSearchShutter / AllObjectSearchShutter / AllVirtualObjectSearchShutter / AllCalibTargetSearchShutter / AllInspectSearchShutter`，各含 `PatIndex{i}_CandIndex{j}`，i∈0..PosNum−1、j∈0..4；每个元素依次由 m_vvb…（实样键 `bShutterEnable,bGainEnable,bGammaEnable`）与 m_vvd…（`dShutter,dGain,dGamma`）写入同一元素（26410-26588）。

**CalibDMcodeParam/DMcodeParam{i}**（26658-26851）：`SearchShutter, ImageWidth, ImageHeight, CalibDMCodeSearchRect{OriginX,OriginY,SizeX,SizeY}, CalibCornersSearchRect{同}, CalibDMCodeGridSize, CalibDMCodeGridThre, CalibDMCodeOutputOutPoints, CalibDMCodeMaxNum, CalibDMCodeMaxTime, CalibDMCodeMirror, DecodeMethod, AppMode, DiscreteFlag, DistortionFlag, PolarityMode, RectangleFlag, MinBarSize, MaxBarSize, SampleLevel, DebugFlag, AdvanceParam, AdvanceParam2, CalibDMCodeRecode`（实样：GridSize=1, GridThre=16, MaxNum=1, MaxTime=1000, Mirror=2, Polarity=2, MinBar=20, MaxBar=500, SampleLevel=1）。i 的个数=product.m_vDMcodeCalib.size()，Load 时 resize 成 PosNum（24191）。

**LoadProductDataInfo 本段的读取规则（23529-25559）**：
- 必需键（缺失即 `goto LoadFailed`，整个产品加载失败）：TargetPatNum、TargetCandidateEnable、TargetCandidateSync、TargetCandidateOffset0..4/Enable、Object 同组、VObjectEnable、（分离时）CalibTargetMarkEnable/PatternMode/DMCodeOutLineEnable/DMCodeOutLinePercent、InspectCandidateEnable、InspectCandidateSyncEnable、InspectCandidateOffset0..4/Enable；以及**若存在** All*SearchShutter 节点，则其中每个 `PatIndex{i}_CandIndex{j}`（i<当前 PosNum）都必需（23529-24031）。
- 可选键：TargetMultiMarkMode、ObjectMultiMarkMode、VObjectOffset（每个 Offset j 可缺，但存在时 X/Y/D 必需）、All*SearchShutter 整节、CalibDMcodeParam 整节及其每个子键。
- 计算而非读取：`VirtualObjectMarkPatternNum = PosNum`，若启用多标定扩展则 `= PosNum·(1+MultiCalibExtensionMaxNum)`（23703-23710）；`CalibTargetMarkPatternNum = PosNum`（23754）；`InspectMarkPatternNum = PosNum`（23793）。XML 里的 `VObjectPatNum`、`CalibTargetMarkPatternNum` 写了但不读。
- 候选偏移只读 Enable（X/Y/D 已废弃，注释掉 23573-23589）。
- 二维码矩形的 OriginX/Y、SizeX/Y 以 **int** 读（24243-24268），但 Save 写的是 double 文本（26690-26696）。
- 收尾：用读到的 pAlignerParam 深拷贝替换 product.m_pAlignerParam（24180-24188）；`product.IsValid()` 为真才 `m_TotalProductData.SetItemGrow(nIndex, product)`，否则 LoadFailed（25461-25468）；两个出口都释放临时指针（25471-25558）。
- 标定结果（CalibedResult：PlatTM、PlatTMH/H1/H2、DistorCorrResult p0..p14+RMS、PlatRefineOffset(H1/H2)、MarkPlatCoord/MarkImgCoord(Bat)、Object/TargetMarkImgCoord X0..X11、CalibBoard*、PlatAxisPos、Anlge、CamTM、CamPlatAxisPos、CamAxisPlatformAxisPos）与机器人示教信息的读/写在 Load（24459-25457）与 Save（26856-27222）里**全部注释掉**——标定结果已不在 Job.xml，而在 JobCalibs（其他分片）。

### 2. Jobs.xml / JobCalibs.xml 名称表（27470-27749）
- `IsSaveTotal…OK`：只验证文件能载入、根 `Jobs`/`JobCalibs` 下有 `PlatType`、`JobNum`/`JobCalibNum`、`CurIndex` 三键（27470-27542）。
- `LoadTotalProductName`：`Jobs/FaJobList/FaJobNum` 必须等于内存中的大品种数，否则 FALSE；逐个 `FaJob{k}`（k 从 1 起）读 `FaJobName`、`ChdJobNum`（须等于内存小品种数）、`ChdJobList/ChdJobName{j}`（j 从 1 起）（27563-27639）。
- `LoadTotalCalibName` 同构：`JobCalibs/FaJobCalibList/FaJobCalibNum`、`FaJobCalib{k}/{FaJobCalibName, ChdJobCalibNum, ChdJobCalibList/ChdJobCalibName{j}}`，数量同样须与内存一致（27668-27743；代码里多了一对花括号，层级与产品版相同）。
- 两个函数都只更新名称，不读产品/标定本体；任何一处数量不符直接返回 FALSE（名称保持旧值）。

### 3. 日志/存图目录结构与滚动清理（27981-29398）
**根目录**：`strDataRecord = <EXE>\VSLog\<WSn>`，WSn 取 PlatformDetailSavePath 最后一个反斜杠后的部分（27992-27993）。存图根 `m_strImageDataRecord` 默认同上；若 `m_bCustomLogPath && m_strDataRecordPath!=""` 则存图改到自定义路径（日志仍在 VSLog）（27995-27999）。
**时间子目录**（m_bDataRecordTime=TRUE 时用 UpdateDataRecordTxtAddrTime）：
- `m_nDataRecordTimeMode==1`（按天）：目录名 `%04d-%02d-%02d`，日期取 `now − m_nStartHourRecordByDay 小时`（即每天从 StartHour 点换目录）（28431-28437）；
- 否则（按小时）：`%04d-%02d-%02d-%02d`（28440）。
- 日志目录 `VSLog\WSn\<时间>`，存图目录 `<自定义路径>\<时间>` 或同日志目录（28449-28463）。
**子目录与文件**（两种模式相同）：
- 存图：`VDB文件\NG`、`VDB文件\OK`、`Image文件\NGImage文件`（28069-28174 / 28505-28585）。
- `AlignProcess\`：`AlignProcessData.txt`、`IDInfo.txt`、`WarningInfo.txt`、`ProductSize.txt`；通信 0：`UseTimeStatics.txt`、`OriginalCommInfo.txt`、`TranslateCommInfo.txt`、`RegisterCommInfo.txt`、`OriginalCommInfo_CommStatus.txt`、`RegisterCommInfo_CommStatus.txt`；通信 1 同名加 `2`（28212-28236 / 28617-28639）。
- `AlignTool\CalibrateLog1..5.txt`（28263-28267）；`m_stUploadData.strSavePath = m_strDataRecord`。
- 若 `m_bCustomLogPath && m_bCancelCustomPath`，再调 `_ForTxtLog` 版本把文本日志改回 VSLog 下（28272-28275, 28671-28674）。
**清理线程**（CheckRemoveFolderThread，29381-29398）：循环直到 m_bExitCheckRemoveFolderThread，每轮 `CheckRemoveFolder()`（日志根，固定 VSLog\WSn）+ `CheckRemoveFolderImage()`（存图根），`Sleep(1000)`。线程在 vsXYDVisionAlign.cpp:30965 由 AfxBeginThread 启动。单次清理算法（28803-29143）：
1. 列出根下名字合规的子目录：按天模式要求长度 10、第 5/8 位为 `-`，构造时间 `(Y,M,D,StartHour)`；按小时要求长度 13、第 5/8/11 位为 `-`、0≤H<24；且该时间 ≤ now；字典序升序排序（即时间升序）。
2. 磁盘占用率 $u = 1 - \dfrac{\text{FreeBytesAvailableToCaller}}{\text{TotalBytes}}$（GetDiskFreeSpaceEx）。
3. 若列表为空或最新目录 ≠ 当前时间目录名：若取盘成功则置 `m_bNeedUpdateAddrTime=TRUE` 后返回（让工作线程建新目录，vsXYDVisionAlign.cpp:1191-1198 在 `年/月/日/时变化 || m_bNeedUpdateAddrTime` 时调 UpdateDataRecordTxtAddrTime 并清标志于 28668）。
4. 若 $u > \text{MaxUsePercent}/100$：多于 1 个目录→删最早一个；仅 1 个且非当前→删；仅 1 个且是当前→只清空内容（日志清 AlignProcess、AlignTool；存图清 VDB文件、Image文件）。
5. 否则若目录数 > `m_nDataRecordMaxDirNum`→删最早一个。
每次调用最多删一个目录，靠 1 s 周期逐步收敛。

### 4. InitVisionASM：平台初始化顺序（29473-30152）
返回值是错误位掩码（0=全成功）：
1. 释放旧相机（UninitCamera 全部）；按 m_bDataRecordTime 调 UpdateDataRecordTxtAddr 或 …Time（29481-29496）。
2. 清空并按 `nPatternNum = PositionNum` 重建所有"每位置"运行态（29509-29711）。对后续指令有意义的初值：
   - Mark 图像坐标容器（各 `SetMarkImagePosNum(PosNum)`）：Calib/Target/FixTarget/Object/FixObject/Virtual/CalibTarget/Inspect/TargetRotated/CrossBench（29537-29546）；多目标 `m_vMutiTargetMarkImagePos[8]`、`m_vbMutiTargetMarkOK[8]=FALSE`（29550-29556）；多标定扩展 `m_vmpObject/TargetMarkImagePos_MultiEx` 大小 `1+MultiCalibExtensionMaxNum`（29559-29571）；`m_vpmpCalibMarkImagePos` 追加 2 个（CALIBSEPARATECAMMOVENUM）（29576-29582）。
   - 轴位容器 Init*PlatformAxisPos / Init*CamAxisPos（29591-29597，定义在别处）。
   - 搜索状态：`m_vbSearchSucceed=FALSE`、`m_vbSearchFinished=TRUE`、`m_vbImageProcessFinished=TRUE`；搜索/存图/曝光/抓图线程的 start/end/exit/suspend 标志与事件；`m_vsmSearchMode=eNoSearch`。
   - 模板序号状态：Calib/Target/Object/Virtual/CalibTarget/Inspect 的 `Start/EndPatIndex=-1`；`SuccessPatIndex`：Target、Object 为 **0**，其余 −1；`TargetSearchResultNumber/ObjectSearchResultNumber/InspectSearchResultNumber=-1`（29678-29706）。
   - 存图计数器（失败/成功/VDB 各 6 类）置 0 后 `LoadImageIndexInfo()` 恢复（29615-29635）。
3. 每台相机（29724-29805）：共享目标相机（eShareTar）不 new，指针留空（之后 InitCamera 内借用源平台的）；否则 new scPTGrab2 + 回调对象，`SetOwner(..., GrabImageFinishedCallback)`。InitCamera 失败→`dwReturn |= 0x80000000 | (1<<i)` 并跳过；UpdateCameraStatus 失败→`|= 0x40000000`。循环后 SaveCameraInfo()。
4. 每个位置 new CSearchObject / CSaveImageObject / CCameraExposureObject（含 PosIndex、CamIndex=m_vPosInfo[i].m_nCamIndex），并创建手动复位、初始无信号的事件（29820-29891）。运行态曝光表 `m_vv d*SearchShutter` 预设成 PosNum×5（29848-29876）。
5. 二维码标定工具、标定类型表（2 组×PosNum，初值 eSinglePatternSingleMark）、标定绘图对象（29893-29915）。
6. 每位置图像变换 `m_vImageTransfer`（29920-29998）：旋转 `m_nRotation` 0/1/2/3 → 0°/90°/180°/270°（其他值按 0°）；镜像：水平+垂直→eHorVerMirror，仅垂直→eVerMirror，仅水平→eHorMirror；Gamma 开关与值；预处理参数。
7. 通信 0（及启用 m_bEnableMultiComm 时的通信 1）协议对象配置（30006-30122）：`SetPlatformIndex`、`SetMidPlatformInfo`、`SetCmdParamOrderType`、`SetProtocolType`、`SetPLCRegType(m_bRegiterType)`、`SetPLCRegDataTypeIndex`、二维码寄存器 `SetQrDataRegAddr/Num/HightLowerChange`、**`SetPLCBaseRegAddr(100)`（随后 OpenComm 用配置的 m_lRegAddress 覆盖）**、`SetAOIDataRegAddr(m_nOnlineOffsetDataRegAddr)`、`SetCimDataRegAddr`、读写对象（m_bEnableRWObj/m_nObjMode/m_nObjAddr）、读相机轴（m_bReadCamAxis/m_nReadCamAxisAddr）。然后 InitComm、OpenComm；OpenComm 失败→`|= 0x20000000`。
8. 取当前产品（空则 `|= 0x10000000`），`UpdateCurVisionASMTool(TRUE,TRUE)` 失败同位；`InitCurVisionGluePath()`（点胶路径，FGLU 用）失败同位；`CreateWorkThread()` 失败→`|= 0x08000000`（30125-30151）。

### 5. 工具初始化（30155-30270）
- `UpdateCurVisionASMTool`：若未开"只加载单产品"且启用大小品种 + "只加载单个大产品"，则对当前大品种下所有小品种先逐个 UpdateVisionASMTool、最后再对当前产品做一次（保证当前产品的工具最后生效）；否则只做当前产品。结果按 `&=` 累积（30177-30204）。
- `UpdateVisionASMTool(nProduct)` 依次：InitCalibObjectSearchToolRepository（可选）、InitAlnTargetSearchToolRepository、InitAlnObjectSearchToolRepository、InitAlnVirtualObjectSearchToolRepository、（分离时）InitAlnCalibTargetSearchToolRepository、InitAlnInspectSearchToolRepository、InitAlignTool；每步结果写入对应 `m_bValid*Tool` 标志（指令执行时据此判工具可用）（30221-30269）。注释说明不再因产品为空提前返回，以保证 m_pAlignerTool 被创建（30167-30174）。

### 6. 通信口：创建、打开、重连、心跳（30351-31373）
- **共享**：`eShareCommTar` 平台不自建通信，直接用 `m_pVisionAlignOther->GetComm(idx)`；`m_bEnableMultiCommShare` 时通信 1 直接复用通信 0 的对象，打开/关闭/开始停止接收都短路（30354-30379 等）。
- **InitComm**：类型须与 `m_CommParamInfo[idx].m_eCommType` 一致；串口 new vcSerialComm，网口 new vcSocketComm 并 `InitWSA()`（30385-30410）。
- **OpenComm**（30657-30843，持 LockShareComm）：
  - `SetPlatformIndex`、`SetProtocolType`；超时：PLC 寄存器协议（`IsPlcProtocolType()`）`SetTimeout(800)`，无协议 `SetTimeout(30000)`（ms；注释写 200ms 已过时）（30684-30691）。
  - 终止符文本 `"CR"`→`\r`，`"CRLF"`→`\r\n`（30701-30713, 30756-30768）。
  - `SetPLCBaseRegAddr(m_lRegAddress)`、`SetPLCTempBaseRegAddr(m_lTempRegAddress)`——PLC 寄存器区基址来自通信配置（30720-30721, 30775-30776）。
  - 串口：Open 失败再重试 1 次；网口：三菱 Q 系列 UDP（ASCII/Binary）强制 UDP，其余一律 TCP；先 Close 再 Open，不重试（30723-30790）。欧姆龙 FINS 握手已屏蔽（30792-30807）。
  - 结果映射 `m_CommStatus = eCommSucceed / eCommUnConnect`。
- **ReOpenComm**（30847-30956）：由工作线程每 `HEART_BEAT_CYCLE_TIME=1500 ms` 调一次（vsXYDVisionAlign.cpp:1211-1241）。PLC 协议：状态既非 Succeed 也非 Stop（**超时也算掉线**）则 OpenComm；无协议：再排除 TimeOut。重连失败后等待至多 50×10 ms（m_bStopNow 可打断）。**非共享路径恒返回 TRUE**，因此工作线程在 `m_bVisionOnLineStatus` 打开时每 1.5 s 必发一次 `SendCommConnectStatus`（视觉在线心跳）。
- **Start/StopReceiveComm**：成功分别置 eCommSucceed / eCommStop（30992-31051）；Stop 后 ReOpenComm 不会自动重连。
- **WaitCommInfo(time, str, idx)**：通信对象空或无效返回 0；每 1 ms 轮询 RecieveData，收到返回 1，超过 time ms 返回 2（31349-31373）。

### 7. 通信整数化倍率与超时参数（32062-32139）
`UpdateCommOptionInfo`：若平台选项 `m_bUsePlatformComm==FALSE`，用系统选项覆盖：`DataLenType, Delay, TimeOut, ReSendTimes`，**X 与 Y 的单位幂都取系统的 `m_nCommXYUnitExp`**，D 取 `m_nCommDUnitExp`；然后把 `{TimeOut, ReSendTimes, XUnitExp, YUnitExp, DUnitExp, DataLenType}` 下发到两个通信的协议对象。结构缺省（CommProtocolProcess.h:19-28）：X/Y 幂 4、D 幂 5、DataLenType 0（定长）、TimeOut 30、ReSend 3。协议端解码为 $v = n / 10^{\text{Exp}}$（CommProtocolXYDFast_LianDe.cpp:386，dBase 推断为 10），即缺省 XY 分辨率 0.0001 mm、D 0.00001°。

### 8. 相机参数与共享相机（31379-33711）
- **InitCamera**：按 `CameraParam.m_strDeviceID`（序列号字符串）`InitFromSerial`；之前先 DestroyCamera（在线才 Destroy）（31440-31482）。共享目标相机直接取 `m_vpVisionASM[srcPlat]->m_vpCamera[srcCam]`（31418-31436）。
- **UpdateCameraStatus**（32888-32920）：`m_bSetTriggerModeToGrab` 时先下发触发模式；`Sleep(50)`→曝光；`Sleep(50)`→增益；像素格式是 Bayer(BG8/GB8/RG8/GR8) 或 RGBPacked 时下发白平衡。返回值不含触发模式结果。
- 单项下发统一时序：若正在采集先 `Freeze()`+`Sleep(10)`，设参数，失败也会恢复 `Grab()`（33171-33337）。
- **共享目标相机的参数写入会转写到源平台配置**：SetCameraShutter/Gain/WhiteBalance（32411-32418, 32436-32443, 32510-32519）；GetCameraParam 合并源相机的 `m_dShutter, m_dCalibTargetShutter, m_dGain, 触发模式/极性/源/延时, 白平衡`（32174-32199）。
- **SetCameraShutterByProduct**：把产品的 `m_vvd{Target,Object,CalibTarget,VirtualObject,Inspect}SearchShutter` 整表拷到运行态（33702-33710），供各搜索按"位置×候选"切曝光（SwitchToSearchShutter 在 33713 起，属下一分片）。
- **ImageRoi**：SetImageROIParam 在单相机多位置时把同一 ImageRoi 写到全部位置（32583-32654）；SetPosImageROIParam 只更新 `i≥nPosIndex` 且同相机的位置，并刷新共享相机"变换是否相同"标志及各共享目标平台（32770-32863）。
- 位置/相机索引：`GetTargetPosNum = GetObjectPosNum = PosNum/2`（目标对象分离相机时），否则 = PosNum（31959-31988）；`IsCameraFirstPosIndex` = 此前没有位置用同一相机（32306-32325）。
- `GetSearchResult(eObjectSearch)→m_bObjSearchResult`，`eTargetSearch→m_bTarSearchResult`，其他也返回对象结果（32328-32342）。
- `SetCameraVideoMode` 只接受 0..5，5 为自定义区域（记录起点与宽高）（32355-32378）；帧率/视频模式的硬件下发已全部注释，GetCameraFrameRate/GetCameraVideoMode 恒 TRUE。

## 接口与调用关系
**本段调用**：vcXMLConfigurator（FindElem/EnterElem/LeaveElem/AddElem/SetElemData/GetElemData/Save/Load）；CAlignerParam 的 Get/Set 与子对象 `SaveModelToFile/LoadModelFromFile`（m_TargetMultiMarkMode、m_ObjectMultiMarkMode、m_AlignPosSet、m_vvb/m_vvd*SearchShutter）；CTotalProductData/CTotalCalibData；CreateDirectoryPro/RemoveDirectoryPro/ClearDirectoryPro/DirectoryIsExist；CLog 类 SetLogFilePath；Init*SearchToolRepository、InitAlignTool、InitCurVisionGluePath、CreateWorkThread、LoadImageIndexInfo、SaveCameraInfo、UpdateCameraTriggerMode、IsShareCamTransferSame/UpdateShareCamTransferSame（vsBaseVisionAlign.cpp:35530 等，其他分片）；vcSerialComm/vcSocketComm（Open/Close/SetTimeout/StartRecieveData/StopRecieveData/RecieveData/IsValid）；CommProtocol 的 SetPLCBaseRegAddr/SetPLCTempBaseRegAddr/SetCommProtocolParam/IsPlcProtocolType 等；scPTGrab2（InitFromSerial/Destroy/IsOnline/IsGrabbing/Freeze/Grab/SetCurShutter/SetCurGain/SetWhiteBalanceRatio/GetCurShutter/GetShutterRange/GetCurGain/GetGainRange/GetCamPixelFormat/SetTriggerMode）。
**谁调用本段**：VisionASMDLG.cpp:4433 `InitVisionASM`；VisionASMDLG.cpp:2496/2586/2604 `UpdateCurVisionASMTool(TRUE,TRUE)`、:2760 `UpdateCommOptionInfo`；vsXYDVisionAlign.cpp:1197 与 vsXYDVisionAlign_Liande.cpp:99 `UpdateDataRecordTxtAddrTime`；vsXYDVisionAlign.cpp:1223/1234 与 _Liande.cpp:124-152 `ReOpenComm`；vsXYDVisionAlign.cpp:30965 启动 CheckRemoveFolderThread；vsXYDVisionAlign.cpp:896-897 `StopReceiveComm(0/1)`；vsXYDVisionAlignCheck.cpp 大量 `SaveProductDataInfo(nCurProductIndex)`（对位校验写回基准）、vsBaseOnlineOffset.cpp:108（实时补偿写回）；各设置对话框（DlgKindAlignSetting_*、DLGBendSetting、CDlgWeldInfo、DlgVisionRunBendInspectInfo 等）保存产品；DlgVisionView2.cpp:3835-3865 `SaveProductDataInfo + SetCameraShutterByProduct`；DlgSysKind*Setting `LoadTotalProductName/LoadTotalCalibName`；标定对话框 `GetTargetPosNum`、`StopReceiveComm(0)`。

## 复刻要点
1. **Job.xml 互通**：若 Quartz 要读写 BetterVision 的产品文件，键名、层级、顺序须与第 1 节一致；目录 `Jobs\%03d(idx+1)\Job.xml`；数值文本 `%f`；元素名里的拼写错误必须原样保留（`AlignAngleVecticalMode`、`BendPrecisionJudeMode`、`AmmendRatioX`、`CalibDMCodeRecode`、`BendImageRadio`、`Mark{m}_{i}` 的下标顺序）。
2. **加载容错边界**：All*SearchShutter 存在时每个 `PatIndex{i}_CandIndex{j}`（i<当前 PosNum, j<5）缺一即整个产品加载失败→位置数增加后旧产品无法加载（失败后的兜底处理在 LoadTotalProductDataInfo，属其他分片；已注释的旧版 27338-27349 是置为空产品并改名"------"）；候选偏移 0..4 的 Enable 必须齐全。Quartz 若兼容读取应在此处至少给出同样的"失败"判定或明确的迁移策略。
3. **派生量**：虚拟对象模板数 = PosNum（多标定扩展时 PosNum·(1+Max)）；关联/检测模板数 = PosNum；不要信 XML 里的 `VObjectPatNum/CalibTargetMarkPatternNum`。
4. **PLC 通信**：寄存器基址取通信配置 `m_lRegAddress`（InitVisionASM 先临时置 100）；临时区基址 `m_lTempRegAddress`；PLC 协议读超时 800 ms、无协议 30000 ms；三菱 Q UDP 两种协议强制 UDP，其余 TCP；串口终止符 "CR"/"CRLF" 文本要转成控制字符。
5. **整数化倍率**：未勾"使用平台通信参数"时 X、Y 共用系统 `m_nCommXYUnitExp`，D 用 `m_nCommDUnitExp`；缺省 X=Y=4、D=5，DataLenType=0，TimeOut=30，ReSend=3；值 = 整数 / 10^Exp。
6. **心跳/重连**：PLC 协议下每 1500 ms 检查一次（注释写 800 ms，以宏为准）；超时也触发重连；`m_bVisionOnLineStatus` 开时每周期都写一次视觉在线状态（因 ReOpenComm 恒 TRUE）——现场 PLC 若依赖该心跳，Quartz 必须以同周期写同一寄存器。
7. **日志/存图目录**：按天模式以 `now−StartHour` 计日期；目录名格式与清理规则（占用率阈值、最大目录数、每秒最多删一个、仅剩当前目录时只清空）需要原样实现，否则会和现场运维脚本/习惯不一致。通信日志文件名（OriginalCommInfo/TranslateCommInfo/RegisterCommInfo/UseTimeStatics 及 `2` 后缀）是 runtime-logs 分析的依据。
8. **初始化错误码**：InitVisionASM 的 DWORD 位掩码（相机失败位还按位或上 `1<<相机号`）要保留语义，界面据此提示。
9. **曝光下发时序**：Freeze→10 ms→设参→Grab；状态整体下发时曝光、增益前各等 50 ms；仅彩色格式下发白平衡。
10. **运行态初值**：Target/Object 的 SuccessPatIndex 初值 0（其余 −1），搜索结束/处理结束标志初值 TRUE，搜索成功初值 FALSE——指令处理里"上一次成功模板序号"会从 0 起。

## 疑点与缺陷
1. **二维码参数串值**（24191-24452）：`dmCodeParam` 声明在函数开头（21011）而非循环内，若某个 `DMcodeParam{i}` 缺失，`m_vDMcodeCalib[i]` 会被赋成上一个位置的参数（或默认值）。
2. **矩形坐标截断**：OriginX/Y、SizeX/Y 以 int 读回，Save 写 double；非整数会被截断（24243-24268 vs 26690-26711）。
3. **Save 与 Load 不对称**：`VObjectPatNum`、`CalibTargetMarkPatternNum` 只写不读（26362, 26382 vs 23703-23754）；`CalibTargetMark*` 四键 Save 总写、Load 仅在 m_bTargetObjectCamSeparate 时读（23757-23789）；AlignPosSet 在全新文档上先 FindElem 再 AddElem（25779-25791），分支多余但无害。
4. **InitVisionASM 空指针返回 FALSE=0**（29475-29478）：返回类型是错误位掩码，0 恰好表示"全部成功"。
5. **重复初始化泄漏/串位**：`m_phPosEvent = new HANDLE[...]`（29713）不释放旧值；`m_vpmpCalibMarkImagePos`、`m_vImageTransfer`、`m_vPTCameraIsOnLine(Pre)` 只 push_back 不清空（29576-29582, 29997, 29769-29770）——再次调用 InitVisionASM 时索引 0..n−1 仍是旧对象。目前只在 VisionASMDLG.cpp:4433 调一次，风险潜伏。
6. **UninitCamera 未判空先调 SetTriggerMode**（31595-31598）：相机对象为 NULL 时崩溃；共享目标相机会改动源平台相机的触发模式。
7. **ReOpenComm 恒 TRUE**（30955）：调用方无法得知重连失败，在线心跳照发；CloseComm 在多通信共享时返回 `IsCommOpen(0)`（30968-30971），语义与"关闭成功"相反。
8. **超时注释与代码不符**：`SetTimeout(800)` 注释"200ms"（30686）；心跳注释"800ms"而宏为 1500（vsXYDVisionAlign.cpp:1213 vs vsBaseVisionAlign.h:40）。
9. **UpdateDataRecordTxtAddr 文件名笔误**：通信 1 的耗时日志写成 `UseTimeStatics.txt2`（28229），按时间版本为 `UseTimeStatics2.txt`（28633）。按时间模式下自定义存图目录创建失败时，报错信息打印的是日志目录 strDataRecord（28495）。
10. **磁盘占用率在取盘失败时**：`GetDiskFreeSpaceEx` 失败时 qw* 未初始化仍参与计算（28921-28923, 29092-29094）。
11. **按天模式边界**：目录有效性用 `(Y,M,D,StartHour) ≤ now` 判断，当前目录名用 `now−StartHour` 的日期，二者一致；但 m_nStartHourRecordByDay 中途修改会让旧目录被误判"未来目录"而不参与清理。
12. **SetPosImageROIParam 只改 i≥nPosIndex**（32772）：从非首位置调用时，同相机的前面位置不会同步；且 `m_vbShareCamTransferSame.at(nCameraIndex)` 在 GetPosCameraIndex 返回 −1 时越界（32845）。
13. **索引检查顺序**：UpdateCameraShutter/Gain/WhiteBalance/GetCameraShutter 等先 `m_vpCamera.at(nIndex)->IsOnline()` 再检查范围（33174-33189 等），越界会先抛异常/空指针。
14. **GetSearchResult 默认分支**返回对象结果（32340），对其他搜索模式无意义。
15. **死代码**：CalibedResult/RobotTeachInfo 的读写、LoadTotal*Old、旧 ReceiveCommInfo/SendCommInfo、`#if 0` 旧 CheckRemoveFolder、UpdateCameraFrameRate/GetCameraFrameRate/GetCameraVideoMode 的实体、欧姆龙 FINS 握手均已注释或空实现。
