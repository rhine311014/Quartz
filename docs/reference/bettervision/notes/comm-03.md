# comm-03 通信传输层 / 采集与光源 / 对位工具参数头文件（CBBInclude 第 3 批）

> 范围：`CBBInclude/` 下 16 个头文件，全部逐行读完（合计约 5731 行）。GBK 文件（vsCommProADS.h、vsGrab*.h、vsLightControlBase.h、vsTimer.h、vsXMLConfigurator.h）已转码到 `_tmp/comm03/` 后阅读。
> 关键事实：这些是**预编译 CBB 动态库的导出头**。`vsComm10.dll / vsGrab10.dll / vsGrabBase10.dll / vsLightControl10.dll / vsKeyboard10.dll` 在仓库里**只有头文件 + lib/dll，没有源码**（CBBLib/x64、Bin/x64）；只有对位工具 `vsAlignTool10` 有源码，且 `vsAlignTool10/Include/` 里的 6 个同名头与 CBBInclude 版本**逐字节相同**（python difflib 比对 0 差异）。因此通信传输层的“行为”只能由：头文件声明 + 应用层调用点（VisionASM10）+ `Bin/x64/vsComm10.dll` 内的字符串/导出符号三方印证。凡属推断处均标“推断”。

## 覆盖清单

### vsComm.h（通信基类，110 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `SERIAL_MAX_IN/OUT_BUFFER`、`NETWORK_MAX_IN/OUT_BUFFER` | 21–26 | 串口/网口收发缓冲 4096 字节 |
| `enum CommType` | 30–36 | eCommUnknown=-1, eSerial=0, eSocket=1, eCCLink=2 |
| `enum CommStatus` | 39–46 | eCommSucceed=0, eCommErr=1, eCommUnConnect=2, eCommStop=3, eCommTimeOut=4 |
| `tagCommInfo(vcCommInfo)::GetCommType`（纯虚）/ `~tagCommInfo` | 49–54 | 各通信参数结构的多态基类 |
| `vcComm::vcComm / ~vcComm` | 64–65 | 构造/析构（实现在 DLL） |
| `vcComm::{GetCommType, Open, Close, SendData, StartRecieveData, StopRecieveData, RecieveData, RecieveData2, ClearRecievedData, IsValid, SetTimeout, SetPlatformIndex, SetProtocolType, GetProtocolType}` | 67–80, 102–104 | 纯虚传输接口 |
| `vcComm::RecieveDataAll / RecieveDataLength` | 76–77 | 非纯虚，接收全部 / 至少 N 字节 |
| `vcComm::SplitCmdMsg` | 81–82 | 按“通信终止符 + 命令终止符”切分无协议指令（静态） |
| `vcComm::SplitCmdMsgMitsQSocketAscii / SplitCmdMsgMitsQSocketBinary` | 84–87 | 三菱 MC 3E ASCII/二进制应答切帧 |
| `vcComm::SplitCmdMsgModbusSocketTcp` | 88–89 | Modbus TCP 切帧 |
| `vcComm::SplitCmdMsgKeneyceSocketAscii / SplitCmdMsgKeneyceSocketBinary` | 92–96 | 基恩士（MC 3E 兼容）切帧 |
| `vcComm::SplitCmdMsgFuJiSPHSocket` | 99–100 | 富士 SPH 切帧 |
| `vcComm::AlignLogRecord / AlignLogRecord1` | 105–106 | 按平台序号写通信日志 |

### vsSerialComm.h（串口，179 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `enum SerialParity` | 20–27 | 0 无/1 奇/2 偶/3 Mark/4 Space（与 Win32 NOPARITY…SPACEPARITY 数值一致） |
| `enum SerialStopBits` | 30–35 | 0=1 位，1=1.5 位，2=2 位（与 Win32 ONESTOPBIT… 一致） |
| `tagSerialCommInfo::tagSerialCommInfo()` | 50–61 | 缺省 COM 序号 0、9600、无校验、1 停止位、8 数据位、终止符空、寄存器首址 100、临时寄存器 200 |
| `tagSerialCommInfo::tagSerialCommInfo(const&)` / `operator=` / `operator==` | 63–74 / 76–94 / 96–109 | 逐字段拷贝/比较 |
| `tagSerialCommInfo::GetCommType` | 111–114 | 返回 eSerial |
| `vcSerialComm::{vcSerialComm, ~vcSerialComm, GetCommType, Open, Close, SendData, StartRecieveData, StopRecieveData, RecieveData, RecieveData2, RecieveDataAll, RecieveDataLength, ClearRecievedData, IsValid, SetPlatformIndex, SetProtocolType, GetProtocolType, AlignLogRecord, SetTimeout}` | 124–144 | 串口实现（DLL 内） |
| `vcSerialComm::ReadBlock / WriteBlock / CommThread`（private） | 149–151 | 重叠 IO 读写与接收线程 |
| 成员（m_hFile、m_osWrite/m_osRead、m_RecievedMsgArray、m_phReceiveEvents[3]、m_nTimeout…） | 154–175 | 见“工作原理 §3” |

### vsSocketComm.h（网口，193 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `enum SocketType` | 20–25 | eSTUnknown=-1, eSTServer=0, eSTClient=1 |
| `enum SocketProtoType` | 27–32 | eSPTUnknown=-1, eSPTProtoTCP=0, eSPTProtoUDP=1 |
| `tagSocketCommInfo::tagSocketCommInfo()` | 48–59 | 缺省类型未知、TCP、端口 2000、监听 10、IP 0.0.0.0、寄存器 100/200 |
| `tagSocketCommInfo(const&)` / `operator=` / `operator==` | 61–75 / 77–99 / 101–117 | 逐字段拷贝/比较 |
| `tagSocketCommInfo::GetCommType` | 119–122 | 返回 eSocket |
| `vcSocketComm::{InitWSA, UnInitWSA, GetHostName, GetHostIPAddr}`（静态） | 139–142 | Winsock 初始化/本机名与 IP |
| `vcSocketComm::{vcSocketComm, ~vcSocketComm, GetCommType, Open, Close, SendData, StartRecieveData, StopRecieveData, RecieveData, RecieveData2, RecieveDataAll, RecieveDataLength, ClearRecievedData, IsValid, SetPlatformIndex, SetProtocolType, GetProtocolType, SetTimeout}` | 132–159 | 网口实现 |
| `vcSocketComm::ServerCommThread / ClientCommThread` | 161–162 | 服务端/客户端接收线程 |

### vsCCLinkComm.h（127 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `enum CCLinkCmdType` | 5–12 | eCClinkCmdUnkown=-1, WriteReg=1, ReadReg=2, RepeatReg=3（typedef 无名） |
| `tagCCLinkCommInfo()` / `(const&)` / `operator=` / `GetCommType` | 21–27 / 29–35 / 37–49 / 51–54 | 通道 151、网络 1、站 1、寄存器类型索引 0；返回 eCCLink |
| `vsCCLinkComm::SendData(long,int,vector<int>,bool)` / `RecieveData(long,int,vector<int>&,bool)` | 66–67 | 寄存器级读写（三菱 MdFunc32 SDK） |
| `vsCCLinkComm::{vsCCLinkComm, ~vsCCLinkComm, Open, Close, SendData(CString), StartRecieveData, StopRecieveData, RecieveData(CString&), RecieveData2, ClearRecievedData, IsValid, SetPlatformIndex, SetProtocolType, GetProtocolType, SetTimeout}` | 61–82 | 基类接口实现 |
| 成员 m_bClose、m_lnPath、m_snChannelNumber/StationNumber/NetWorkNumber/RegDataTypeIndex、m_strReplyInfo | 90–98 | 板卡路径与站参数、写后伪应答串 |

### vsCommProADS.h（109 行，**死头文件**）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `tagADSCommInfo()` / `(const&)` / `operator=` / `GetCommType` | 17–28 / 30–41 / 43–61 / 62–65 | AMS NetID 6 字节缺省 192.168.1.1.1.1、端口 851、寄存器 100/200；返回未定义的 `eADS` |
| `CCommProADS::{CCommProADS, ~CCommProADS, GetCommType, Open, Close, IsValid, SetTimeout, SendData(long,int,vector<int>,bool), RecieveData(long,int,vector<int>&,bool), SendData(CString), StartRecieveData, StopRecieveData, RecieveData, RecieveData2, ClearRecievedData, SetPlatformIndex, SetProtocolType, GetProtocolType}` | 73–100 | 倍福 TwinCAT ADS 通信（Pimpl：CCommProADSEx） |

### vsGrabDef.h / vsGrabBase.h / vsGrab.h（采集）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `VS_GRABBASE_API` | GrabDef 10–14 | 导出宏 |
| `enum CameraInterfaceType` | GrabDef 19–27 | 0 未知/1 1394/2 GigE/3 USB2/4 USB3/5 CamLink |
| `enum CameraType` | GrabDef 31–88 | 厂家×接口 0–54（26 海康线阵、42 海康、44 海康 GigE、45 Bsl…） |
| `tagPTCameraInfo::tagPTCameraInfo()` | GrabDef 105–115 | 相机信息缺省（序号 -1 存进 unsigned） |
| `enum VideoMode` | GrabDef 119–146 | DCAM 视频模式（遗留） |
| `PTGrabImageMode / PTTriggerMode / PTTriggerSource / PTTriggerActivation / PTPixelFormat / PTStatus / PTGrabThreadStatus` | GrabDef 172–228 | 采集/触发/像素/状态枚举 |
| `typedef PTGrabbedCallback` | GrabDef 248–249 | 采集完成回调 (pOwner,status,pImage,w,h,fmt) |
| `typedef vfGrabInitSystem / vfGrabFreeSystem / vfGrabGetBusCameraCount / vfGrabEnumerateBusCameras / vfGrabCheckSystemCameraType / vfGrabGetSystemCameraValid / vfGrabCreateCamera / vfGrabDeleteCamera` | GrabDef 252–260 | 厂家插件 DLL 导出函数指针 |
| `CAMERAGRABOKTIME / WAITGRABOKTIME / AutoBalanceCycleNumber / AutoBalanceCycleTimer` | GrabDef 262–266 | 2000 ms / 4000 ms / 100 次 / 20 ms |
| `SetHigherLevelXmlFilePathEnable / GetHigherLevelXmlFilePathEnable` | GrabBase 7–8 | 全局：配置 XML 是否在上级目录 |
| `vcGrabBase::{vcGrabBase, ~vcGrabBase, GetCameraInfo, SetOwner, SetSendCallbackEnable, GetSendCallbackEnable, InitFromSerial, InitFromIndex, IsOnline, Destroy, SetFeature, Grab, Freeze, IsGrabbing, SetGrabTimeout, Snap, IsAcquireSuccess, Start, Stop, SnapImage, SetTriggerMode, GetTriggerMode, CloseTriggerMode, IsTrigger, SendSoftTrigger, TriggerSnap, GetImagePixelFormat, GetImageWidth, GetImageHeight, GetImageDataSize, GetImageData, SetCurFrameRate, GetCurFrameRate, GetFrameRateRange, SetCurShutter, GetCurShutter, GetShutterRange, SetCurGain, GetCurGain, GetGainRange, AutoBalance, GetWhiteBalanceRatioDefault, SetWhiteBalanceRatioDefault, GetWhiteBalanceRatio, SetWhiteBalanceRatio, GetCamPixelFormat, GetSensorSizeMax, GetImageWidthRange, GetImageHeightRange, GetImageOffsetXRange, GetImageOffsetYRange, SetImageRoi, SetGammaEnable, GetGammaEnable, SetCurGamma, GetCurGamma, GetGammaRange, GetPointCloudGenerateTool, SnapStart, SnapEnd, SetCameraFreeCollectionMode, GetXmlConfigFreeCollectionMode, CheckSystemCameraType, GetSystemCameraType, SetLineRate, GetLineRate, EnableFrameRateSet, GetFrameRateMax, IsSupportSpeedLevel, SetCameraPara×4, GetCameraPara×4}` | GrabBase 14–155 | 厂家插件基类虚接口 |
| `vcGrabBase::{InitSystem, FreeSystem, GetBusCameraCount, EnumerateBusCameras, CreateCamera, DeleteCamera}`（静态）/ `RecordCameraLog / FindSub` | GrabBase 159–171 | 插件工厂与日志 |
| `tagGrabSystemInfo::tagGrabSystemInfo()` | Grab 34–50 | 一个采集系统（厂家 DLL）的句柄+8 个函数指针，全置空 |
| `vcGrab::{InitSystem, FreeSystem, GetGrabSystemNames, GetCheckDelayTime, GetBusCameraCount, EnumerateBusCameras, EnableCameraOfflineMode}`（静态） | Grab 63–70 | 多厂家聚合入口 |
| `vcGrab::{vcGrab, ~vcGrab, SetOwner … GetCameraPara（与 vcGrabBase 同名的整套接口）, GetGrabSystemName}` | Grab 58–202 | 对外门面，转发给 m_pGrabBase |
| `vcGrab::{CreateCamera, CreateSingleTypeCamera, DeleteCamera, IsCameraPointerValid, RecordGrabLog, FindSub}` | Grab 205–213 | 按序列号在各系统中查找并创建相机 |

### vsLightControlBase.h / vsKeyboard.h / vsTimer.h / vsXMLConfigurator.h
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `enum LightControlType` | Light 16–30 | LTS=0/1，CST=10/11/12，FST=20/21/22，OPT=30/31，LKS=40 |
| `g_mapLightControlType` | Light 32 | 类型→名称表（DLL 内） |
| `vcLightControlBase::{CreateLightControl, DestroyLightControl}`（静态） | Light 44, 53 | 工厂 |
| `vcLightControlBase::{vcLightControlBase, ~vcLightControlBase, GetLightControlType, OpenConnect(串口), OpenConnect(网口), CloseConnect, SetChannelSwitchState, IsSupportSetChannelSwitchState, SetAllChannelSwitchState, IsSupportSetAllChannelSwitchState, SetChannelIntensityValue, IsSupportSetChannelIntensityValue, GetChannelIntensityValue, IsSupportGetChannelIntensityValue, GetIntensityRange, SetConnectTimeOut, SetCommTimeOut, SetMultiChannelIntensityValue, GetMultiChannelIntensityValue}` | Light 56–212 | 光源控制器虚接口 |
| `vcKeyboard::{vcKeyboard, ~vcKeyboard, ShowNormal, ShowNum, ShowDotNum, ShowSignDotNum, ShowPasswordNormal, ShowStringNormal, ShowAllNormal, SetShowTitle, GetShowTitle}` | Keyboard 10–29 | 触屏软键盘 |
| `scTimer::{scTimer, Reset, GetTime}` / `GetTimeMilli`（内联）/ `GetTimeMicro`（内联） | Timer 7–19 / 13 / 14 | 高精度计时（秒→毫秒×1000、微秒×1e6） |
| `XML_ELEM_NAME_LEN / XML_DATA_CACHE_NUM` | XML 10–11 | 128 / 16 |
| `vcXMLConfigurator::{vcXMLConfigurator, ~vcXMLConfigurator, Load, Save, SetDoc, FindElem, ResetDocElemPos, ResetCurElemPos, EnterElem, LeaveElem, HasChild, HasAttribute, AddElem×3, SetElemData×3, GetElemData×3, DeleteElem, GetElemTagName, GetAttributeCnt, GetAttributeName, AddAttribute×3, SetAttribute×3, GetAttribute×3}` | XML 14–72 | XML 读写（Save 的 iEncodeMode 0=UTF-8、1=UTF-16） |

### vsUVW.h（264 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `enum UVWAxisDirectType` / `enum UVWSliderType` | 13–17 / 20–24 | 轴方向 −1/+1；滑块 0 固定/1 移动 |
| `CX1X2Y::CX1X2Y` / `~CX1X2Y` | 30–42 / 44 | 缺省 X1(67.5,−57)、X2(67.5,57)、Y(−57,67.5)，方向全 +1，固定滑块 |
| `CX1X2Y::{SetX1X2YPos, GetX1X2YPos, GetX1Pos, GetX2Pos, GetYPos, SetX1X2YAxisCoordType, GetX1X2YAxisCoordType, SetSliderType, GetSliderType}`（内联） | 47–80 | 存取 |
| `CX1X2Y::ConvertX1X2YToXYD / ConvertXYDToX1X2Y` | 82–83 | 声明，实现在 vsUVW.cpp:366/127 |
| `CXY1Y2::CXY1Y2` / `~CXY1Y2` | 106–118 / 120 | 缺省 Y1(−78.5,79)、Y2(78.5,79)、X(70,−78.5) |
| `CXY1Y2::{SetXY1Y2Pos, GetXY1Y2Pos, GetY1Pos, GetY2Pos, GetXPos, SetXY1Y2AxisCoordType, GetXY1Y2AxisCoordType, SetSliderType, GetSliderType}` | 123–152 | 存取 |
| `CXY1Y2::ConvertXY1Y2ToXYD / ConvertXYDToXY1Y2` | 154–155 | 声明，实现 vsUVW.cpp:585/764 |
| `CX1X2Y1Y2::CX1X2Y1Y2` / `~CX1X2Y1Y2` | 177–193 / 195 | 缺省 X1(67.5,−57)、X2(−67.5,57)、Y1(57,67.5)、Y2(−57,−67.5)，相对补偿关 |
| `CX1X2Y1Y2::{SetX1X2Y1Y2Pos, GetX1X2Y1Y2Pos, GetX1Pos, GetX2Pos, GetY1Pos, GetY2Pos, SetX1X2Y1Y2AxisCoordType, GetX1X2Y1Y2AxisCoordType, SetSliderType, GetSliderType, SetEnableRelativeOffset, GetEnableRelativeOffset}` | 198–241 | 存取 |
| `CX1X2Y1Y2::ConvertX1X2Y1Y2ToXYD / ConvertXYDToX1X2Y1Y2` | 243–244 | 声明，实现 vsUVW.cpp:829/937 |

### vsAlignToolParam.h（2177 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `enum CalibMarkPatternMode` | 20–29 | 0 传统模板/1 二维码/2 全局二维码靶标/3 手动二维码/4 手动靶标 |
| `CCalibrateParam::{CCalibrateParam, ~CCalibrateParam, CCalibrateParam(const&), operator=, operator==, operator!=, SetPlatformCalibMovement, GetPlatformCalibMovement, SetCameraCalibMovement, GetCameraCalibMovement, SetPlatformCalibRefineMoveD, GetPlatformCalibRefineMoveD, SetPlatformCalibRefineTime, GetPlatformCalibRefineTime, SetSearchDelayTime, GetSearchDelayTime, SetCalibMarkPatternMode, GetCalibMarkPatternMode}` | 32–91 | 标定运动量/求精/搜索延时/畸变参数 |
| `CALIBMOVEPOSNUM=12 / CALIBBOARDMARKPOSNUM=2` | 94–95 | 标定移动位置上限、靶标关联 Mark 数 |
| `CCalibratedInfo::{CCalibratedInfo×3, operator=, operator==, operator!=, ~CCalibratedInfo, SetPlatformTransferMatrix, GetPlatformTransferMatrix, SetPlatformTransferH/H1/H2/H3, GetPlatformTransferH/H1/H2/H3, Set/GetMarkPlatformCoordPosRefineOffset(H1/H2), Set/GetMarkPlatformCoordPos, Set/GetMarkImgCoordPos, Set/GetTargetMarkImgCoordPos, Set/GetObjectMarkImgCoordPos, Set/GetPlatformAxisPos, Set/GetCamPlatformTransferMatrix, Set/GetCamPlatformAxisPos, Set/GetCamAxisPlatformAxisPos, Set/GetCalibBoardMarkImgCoordPos, Set/GetCalibBoardMarkBoardCoordPos, Set/GetCalibBoardSize, Set/GetCameraToGlueOffset, SetValid, IsValid, ToString}` | 97–215 | 单相机标定结果（4 个 3×3 H 阵等） |
| `tagCameraParamSet::{ctor, operator=, SaveModelToFile, LoadModelFromFile}` | 223–228 / 230–242 / 244–268 / 269–289 | 曝光/增益/Gamma；XML 键 dShutter/dGain/dGamma |
| `tagCameraParamEnable::{ctor, operator=, SaveModelToFile, LoadModelFromFile}` | 299–304 / 306–318 / 320–343 / 344–363 | 三开关；键 bShutterEnable/bGainEnable/bGammaEnable |
| `enum AlignerMoveType` | 397–406 | 0 XYD/1 XY/2 XD/3 YD/4 X/5 Y/6 D |
| `enum CalibTargetMarkPatternMode` | 411–422 | 关联模板 0–6 |
| `enum AlignerOffsetCoordType` | 426–433 | 0 Mark/1 平台/2 混合/3 对角/4 对角 2 |
| `CProductSizeInfo::CProductSizeInfo` | 437–450 | 对角补偿产品尺寸 |
| `COnlineOffset::COnlineOffset` / `operator==` / `operator!=` | 549–580 / 605–626 / 628–649 | 实时补偿（12 点边距/孔） |
| `enum PosType` | 695–707 | 实时补偿位置类型 |
| `CProductOffsetInfo::CProductOffsetInfo` / `CProductPositionVirtualInfo::CProductPositionVirtualInfo` / `CAlignCheckInfo::CAlignCheckInfo` | 710–724 / 728–736 / 738–812 | 补偿方向、位置虚拟、尺寸/角度检查 |
| `enum Aligner2Vs2Type / Aligner3Vs3Type / Aligner4Vs4Type / Aligner5Vs5Type` | 817–832 / 839–846 / 852–870 / 874–886 | 多相机对位模式 |
| `enum AlignLogType` | 903–911 | 日志类型 |
| `CWeldInfo::CWeldInfo` | 914–928 | 焊接参数 |
| `BENCH_FIX_POSNUM=4`；`CBenchTargetMarkPickInfo::{ctor×3, ~, operator=}` + Set/Get（附录）+ 内联 `IsValid`(973)、`Validate`(974) | 932–994 | 拾取基准（0/90/180/270 四角度） |
| `TagBendInspectRangeInfo::TagBendInspectRangeInfo` | 1013–1050 | 折弯检测范围 [基准, 下限, 上限] |
| `_tagAlignOffsetByArea::_tagAlignOffsetByArea` | 1065–1075 | 分区补偿 |
| `enum eMultiMarkMode` | 1079–1085 | 多标记点 0/1/2 |
| `TagMultiMarkMode::{ctor, operator=, operator==, SaveModelToFile, LoadModelFromFile}` | 1091–1099 / 1101–1111 / 1113–1118 / 1120–1152 / 1154–1186 | 8×8 vbPosTar |
| `CBendInfo::CBendInfo` | 1190–1238 | 折弯参数（FAAL/FCHB 检测） |
| `CGlueTeachInfo::{ctor×2, ~, ctor(const&), operator=, operator==, operator!=}` + 20 个 Set/Get（附录）+ 内联 `IsValid`(1290)、`Validate`(1291) | 1241–1311 | 点胶示教 |
| `tagAlignPosSet::{ctor, operator=, operator==, SaveModelToFile, LoadModelFromFile}` | 1328–1347 / 1349–1368 / 1370–1387 / 1389–1473 / 1474–1554 | 自选点对位位置/角度 |
| `CAlignerParam::{CAlignerParam, ~CAlignerParam, CAlignerParam(const&), operator=}` + 177 个同名去重后的方法（全名见文末附录）；内联 `GetCalibTargetDMCodeOutLineEnable`(1814)、`GetCalibTargetDMCodeOutLinePercent`(1817)、`GetMultiCalibExtensionMaxNum`(2149)、`GetAlignPosSet`(2174)、`SetAlignPosSet`(2175) | 1558–2176 | 单产品对位参数总表（精度、次数、延时、补偿、候补模板、曝光、折弯/焊接/点胶子参数） |

### vsBaseAlignTool.h（1406 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `MAXTARGETPOS=10 / CALIBPOS=10 / CALIBMOVEPOS_XYNUM=10 / CALIBMOVEPOS_DNUM=4` | 21–25 | 数组上限 |
| `TagscDMCodeParam::{ctor, operator=}` | 43–55 / 57–76 | 二维码标定参数（752×480 缺省） |
| `enum AlignerTargetMoveType / AlignerObjectMoveType / TargetAutoCalibAlignMode` | 106–110 / 114–118 / 121–127 | 目标/对象是否随平台动；九宫格自动标定对位方式 |
| `CMarkImagePos::{ctor(134), ~(135), operator=(136–147), SetMarkImagePosNum, GetMarkImagePosNum, Reset, SetMarkImagePos, GetIsMarkImagePosOK, GetMarkImagePos, IsAllMarkImagePosOK×2, ResetAllMarkImagePosState}` | 131–167 | 一次触发所有相机的图像结果 |
| `CMarkPlatformPos::{ctor(173), ~(174), operator=(175 声明), SetMarkPlatformPosNum, GetMarkPlatformPosNum, Reset, SetMarkPlatformPos, GetIsMarkPlatformPosOK, GetMarkPlatformPos, IsAllMarkPlatformPosOK}` | 170–193 | 平台坐标结果 |
| `CMulMarkPos::{ctor(199), ~(200), operator=(202–212), SetMarkImagePosNum, GetMarkImagePosNum, SetMarkImagePos, GetMarkImagePos}` | 196–226 | 多 Mark（二维码） |
| `vcBaseAlignTool::{vcBaseAlignTool, ~vcBaseAlignTool}` + 322 个同名去重后的方法（全名见文末附录），内联 `GetFVALProcessAlign`(877)、`GetBendInspectTransmitAlign`(880)；分组：系统配置 248–360、平台标定 442–589、求精 625–638、相机/贴合标定 668–696、实时目标 717–767、实时对象 798–840、对位后对象/FVAL 862–889、虚拟对象 897–928、对位计算 945–1220（ExecuteAlign/_FVAL/_Case1..7、GetAlginOffset_*、坐标补偿、GetAlignPlatformMovementResults…）、测量 1225、拾取 1286–1306、折弯 1313–1316、日志/错误 1327–1340、点胶 1346–1378、自选点 1401–1402 | 234–1403 | 对位工具基类（实现见 vsAlignTool10/vsBaseAlignTool.cpp） |

### vsXYDAlignTool.h（140 行）
| 类::函数 / 定义 | 起止行 | 作用 |
|---|---|---|
| `vcXYDAlignTool::{vcXYDAlignTool, ~vcXYDAlignTool, GetCalibPlatformPickMovePosNum, GetCalibCenterPlatformPickMovePosNum, GetCalibPlatformPickMovePos, GetCalibCenterPlatformPickMovePos, GetCalibPlatformPickMovePos_XYD, ExecuteCalibratePickSingleCamEX, ExecuteCalibrateCenterPickSingleCamEX, ExecuteCalibrateXYSingleCamPickEX, ExecuteCalibrateXYSingleCamPick, ExecuteCalibrateSingleCamXYWholeDmCodeBoardBoardToPlatPick, ExecuteCalibrateSingleCamWholeDmCodeBoardBoardToPlatPick, ExacuteBenchMarkPick, CalcuObjectPlatformPosToPickPlatformPos, GetPickPlatformPos, GetObjectMarkPickPlatformPos, ConvertImagePosToCurPickPlatformPos, ExecuteAlignPick, GetBendInsTargetPlatformPos, GetBendInsObjectPlatformPos, ConvertBendDmCodeImagePosToPlatformPos, ConvertBendDmCodeImagePosToPlatformPosCommon, ConvertBendDmCodeImagePosToPlatformPosMainPos, SetBendAlignProcess, ExeBendInsInfoCalcu, ExecuteCameraToGlue, ExacuteGlueTeach, GetObjectMarkGluePlatformPos, GetTargetMarkGluePlatformPos, ConvertImagePosToPlatformPos, ConvertPlatformPosToGlueTeachPlatformPos, ConvertGlueTeachPlatformPosToPlatformPos, ConvertPlatformPosToMarkPlatformPos, ConvertMarkPlatformPosToPlatformPos, ExecuteGlueAlign, GetGluePlatformPos, GetGluePlatformMovementResults}` | 19–138 | XYD 平台对位工具：拾取、折弯、点胶专用重载 |

## 工作原理

### 1. 哪些头真正参与编译（复刻时可忽略的先剔除）
用 `#include` 反查（全仓 .h/.cpp）：
- **在用**：vsComm.h（经 CommProRegBase.h 等 10 处）、vsSerialComm.h / vsSocketComm.h（vsBaseVisionAlign.cpp/.h、CommProtocolProcess.cpp、两个通信设置对话框）、vsGrab.h（vsCamera.h:18 `#define scPTGrab2 vcGrab`、DlgSetCameraSerial.cpp）、vsLightControlBase.h（LightController.h、SystemOptionConfig.h）、vsKeyboard.h（4 处）、vsAlignToolParam.h / vsBaseAlignTool.h / vsXYDAlignTool.h / vsUVW.h（对位工具及应用层）。
- **未被任何源文件包含**：vsCCLinkComm.h、vsCommProADS.h、vsGrabBase.h（厂家插件 DLL 内部用）、vsTimer.h（应用实际用 `Include/svTimer.h` 的同名 `scTimer`）、vsXMLConfigurator.h（应用与对位工具用 `Include/svXMLConfigurator.h` 的同名 `vcXMLConfigurator`，见 vsAlignToolParam.h:16）。
- vsCommProADS.h 甚至无法编译：返回 `eADS`（vsCommProADS.h:64），而 `CommType` 枚举里没有该值（vsComm.h:30–36）；`Bin/x64/vsComm10.dll` 里也找不到任何 ADS 符号（虽然 Bin 里放着 TcAdsDll.dll）。

### 2. 传输层抽象 vcComm（vsComm.h）
分两层：**vcComm 只负责“字节串”的收发与切帧**；寄存器读写帧的组装/解析在 `CCommProReg*` 协议类（CommProRegBase.h 等，另一分片）。两者以 `CString` 交接。
- 字符类型：DLL 导出名里是 `CStringT<char, StrTraitMFC_DLL<char>>`（MBCS），即**每个字符 = 一个字节**；二进制协议（MC 3E Binary、Modbus TCP）的帧也装在 CString 里逐字节传递。复刻时直接用 `QByteArray` 即可等价。
- 打开：`Open(vcCommInfo*)`，参数结构由 `GetCommType()` 区分实际类型（vsComm.h:51、69）。
- 接收是**后台线程 + 队列**模型：`StartRecieveData` 起线程，线程把收到的字节按协议切成完整“指令/应答”压入 `deque<CString> m_RecievedMsgArray`（vsSerialComm.h:167、vsSocketComm.h:178），`RecieveData` 取队首，`RecieveData2` 额外带回“前置数据”（推断：同一次读入、排在目标帧前面的那段），`ClearRecievedData` 清空队列与缓存。等待超时由 `SetTimeout(ms)` 决定，超时返回 `eCommTimeOut`。
- 切帧依据 `SetProtocolType(ProtocolType)`（vsComm.h:103）。DLL 提供 7 个静态切帧器（vsComm.h:81–100）：
  - `SplitCmdMsg(strRecieve, strCommStop, strCmdStop, cmdArray, strRemain)`：无协议文本指令，先按“通信终止符”再按“命令终止符”切，剩余半帧回写 strRemain。
  - MC 3E 二进制（三菱 Q / 基恩士 KV 二进制兼容）——**推断（按协议标准）**：应答副头 `D0 00` + 网络号 1 + PC 号 1 + IO 号 2 + 站号 1 共 7 字节，随后（0 起偏移 7–8）为小端“应答数据长 L”（含 2 字节结束码），整帧长 = 9 + L。
  - MC 3E ASCII——推断：副头 `"D000"`，第 15–18 字符为 4 位十六进制长度 L，整帧长 = 18 + L。
  - Modbus TCP——推断：MBAP 头 6 字节，第 5–6 字节大端长度 L（单元标识起算），整帧长 = 6 + L。
  - 富士 SPH——帧格式在 DLL 内，头文件无信息。
  - 注意：**没有** 基恩士上位链路（PC-Link，协议号 62/65）、松下 Mewtocol、横河、欧姆龙的专用切帧器，这些应走终止符切帧（PC-Link 应答以 CR LF 结尾；推断）。
- `RecieveDataAll` / `RecieveDataLength(nMinimumLength)`（vsComm.h:76–77）在 DLL 有实现，但应用层无调用点（全仓 grep 0 处）。

### 3. 串口 vcSerialComm（vsSerialComm.h）
- 参数（tagSerialCommInfo，vsSerialComm.h:40–48）：`m_uiComPort` 从 0 起算（推断 0→COM1）、波特率 9600、校验/停止位枚举数值与 Win32 DCB 常量一一相同、数据位 8、`m_strCommStop`（通信终止符）、`m_strCmdStop`（协议命令终止符）、`m_lRegAddress`（PLC 寄存器首地址，缺省 100）、`m_lTempRegAddress`（临时寄存器首地址，缺省 200，用于二维码、一次发多个对位位置等）。
- 实现：重叠 IO（`OVERLAPPED m_osWrite/m_osRead`，vsSerialComm.h:158–159）+ 接收线程 `CommThread`；DLL 字符串里有 `SetupComm / SetCommState / SetCommTimeouts / SetCommMask / WaitCommEvent / PurgeComm / ClearCommError / GetOverlappedResult`，即“等 EV_RXCHAR 事件→读→切帧→入队”的经典结构。`m_phReceiveEvents[3]` = [0] 收到事件、[1] 停止事件、[2] 线程出错（注释把第三个写成 [3]）。
- 应用层打开（vsBaseVisionAlign.cpp:30696–30743）：配置里终止符写字面量 `"CR"` 时替换成 0x0D，`"CRLF"` 替换成 0x0D 0x0A；把 `m_lRegAddress`/`m_lTempRegAddress` 交给协议层 `SetPLCBaseRegAddr / SetPLCTempBaseRegAddr`；`Open` 失败**再重试 1 次**；成功置 `eCommSucceed`，否则 `eCommUnConnect`。

### 4. 网口 vcSocketComm（vsSocketComm.h）
- 参数（tagSocketCommInfo，vsSocketComm.h:38–46）：`m_socketType`（0 服务端 / 1 客户端，缺省 -1）、`m_socketProtoType`（TCP/UDP）、`m_byAddr[4]`、`m_uiPort`（缺省 2000）、`m_uiListenNum`（服务端最大连接数，缺省 10）、终止符两项、寄存器首址 100、临时寄存器 200。
- 实现要点（DLL 字符串印证）：服务端线程 `select(nSock+1, &rfd, 0,0,0)` 无限等待，`accept` 新连接压入 `m_hAcceptArray`，满 `m_uiListenNum` 后不再接收（推断，依据日志串 `m_hAcceptArray.size() < / == m_uiListenNum`）；某客户端 recv 返回 ≤0 即 `closesocket` 并从数组移除；发送日志形如 `send(hTmpSocket(%d), %s, len:%d` 且带循环下标 j，**推断服务端发送是向所有已接入客户端逐个发送**。客户端线程 `ClientCommThread`。使用 Winsock 1.1（`<winsock.h>` + wsock32.lib，vsSocketComm.h:12–14），用前须静态 `InitWSA()`。
- 应用层打开（vsBaseVisionAlign.cpp:30751–30833）：同样做 CR/CRLF 替换与寄存器首址下发；**协议号 35/36（三菱 Q 网口 ASCII/二进制 UDP）强制 UDP，其余一律 TCP**（30778–30787），即 `m_socketProtoType` 不入配置、每次打开时由协议推导；先 `Close()` 再 `Open()`，**不重试**（重试代码被注释，30814–30824）。
- 配置持久化键（vsBaseVisionAlign.cpp:5225–5277）：`SocketCommInfo/{SocketType, IP("a.b.c.d"), IPPort, ListenNum, CommEnd, CmdEnd, RegAddress, TempRegAddress}`；串口（5170–5221）：`SerialCommInfo/{ComPort, BaudRate, Parity, StopBits, ByteSize, CommEnd, CmdEnd, RegAddress, TempRegAddress}`。外层 `CommParamInfo%d` 还含 `CommType / ProtocolType / ...`（另一分片）。
- 真实配置样例（Bin/x64/VSConfig/WS0..2/WorkStationConfig.xml）：通信 0 = 网口客户端（SocketType=1）、ProtocolType=65（基恩士 KV 网口上位链路）、`127.0.0.1:40001`、RegAddress 分别 100 / 200 / 300（三个工位错开寄存器区）、TempRegAddress 200 / 1000 / 1000；通信 1 = 串口、ProtocolType=0（Fast 无协议），全缺省。

### 5. 三菱 CC-Link IE（vsCCLinkComm.h）
- 通过三菱 MELSEC 数据链接函数库 `MdFunc32.dll`（Bin/x64/说明.txt 第 1 行）；vsComm10.dll 引用的是 `mdOpen / mdClose / mdSend / mdReceive`（非 Ex 版）。
- 参数：通道号缺省 151（三菱惯例 151–154 为 CC-Link IE 控制器网络板卡；推断）、网络号 1、站号 1、寄存器类型索引 0（vsCCLinkComm.h:23–26）。
- 寄存器级接口 `SendData(nRegAddr, nDataNum, vWriteData, bDWord)` / `RecieveData(...)`（vsCCLinkComm.h:66–67）：bDWord=true 时每个值占 2 个字（32 位）。`m_strReplyInfo`（98）注释“发送后需要回复的字符串”——推断：CC-Link 写入没有应答帧，DLL 在写成功后伪造一条应答串放进接收队列，让上层沿用“发帧→收应答→AnalyzeAswWriteReg”的流程。
- **本版应用层并不能用 CC-Link**：`InitComm` 只 `new vcSerialComm / vcSocketComm`，其它类型直接 `return FALSE`（vsBaseVisionAlign.cpp:30392–30410），VisionASM10 全目录无 CCLink 字样。协议号 `eProRegCCLink=81`（CommProRegDef.h:55）只在 DLL 侧存在。

### 6. 超时、重试、握手节拍（应用层如何用这些接口）
- 超时：`IsPlcProtocolType()`（= ProtocolType > 10，CommProtocolXYDFast.cpp:537–545）为真时 `SetTimeout(800)`，否则 `SetTimeout(30000)`（vsBaseVisionAlign.cpp:30684–30691；注释写“200ms”与代码 800 不符）。
- 发送 `SendCommInfo`（vsBaseVisionAlign.cpp:1071–1124）：PLC 协议下**发送前先 `ClearRecievedData` 清掉残留应答**（1090–1094）→ 若 `CCommOptionInfo::m_nCommDelay>0` 先 `Sleep` 该毫秒数（1096–1101）→ `SendData(CString)`，失败把状态置 `eCommUnConnect`。
- 接收 `ReceiveCommInfo / ReceiveCommInfo2`（1010–1069 / 930–1007）：`RecieveData` 返回非 0 即失败；成功后若启用“接收延时”再 `Sleep(m_nCommRecDelayTime)`。`bReset=TRUE` 时只清队列。
- 重连 `ReOpenComm`（30847–30940+）：PLC 协议下状态 ∉ {Succeed, Stop}（即 Err/UnConnect/**TimeOut**）都触发 `OpenComm` 重连；重连失败最多等 50×10 ms = 500 ms。无协议模式下 **TimeOut 不触发重连**（30906–30911），因为 30 s 等指令超时是常态。
- 一次 PLC 寄存器事务 = 清队列 → 发读/写帧 → 在 800 ms 内等一条完整应答 → 协议层解析结束码；任何一步失败 → 下一轮 ReOpenComm。

### 7. 对位参数里直接影响 PLC 交互的字段
- **对位移动类型** `AlignerMoveType`（vsAlignToolParam.h:397–406）：0 XYD、1 只 XY、2 只 XD、3 只 YD、4 只 X、5 只 Y、6 只 D——决定下发给 PLC 的轴偏移中哪些分量有效。缺省 XYD（vsAlignToolParam.cpp:3327）。
- **对位精度/次数**：`m_AlignerPrecision` 缺省 (0.01, 0.01, 0.01)（mm, mm, °），`m_nAlignerMaxTime` 缺省 1，`m_nAlignPrecisionType` 缺省 0=按产品偏差判定（vsAlignToolParam.cpp:3307–3311）。即缺省“拍一次、算一次、下发一次”。
- **搜索延时** `m_nSearchDelayTime / m_nObjectSearchDelayTime / m_nObjectSearchDelayTime2`（vsAlignToolParam.h:1950–1953）缺省 0 ms：PLC 报“到位”后到拍照之间的等待。标定的 `CCalibrateParam::m_nSearchDelayTime` 缺省 100 ms（vsAlignToolParam.cpp:139）。
- **多次对位目标补偿 + MMVA**（vsAlignToolParam.h:1679–1689、1986–1989）：`m_bCheckAlnTargetOffsetEnable` 打开时，最终位置在对位结果上再叠加 `(m_dAlnTargetOffsetX, m_dAlnTargetOffsetY)`。`m_bCheckAlnSendTargetOffsetToPLCEnable` 决定叠加方式：
  - 关（缺省）：视觉在 **MMVA 指令里直接带上补偿后的绝对轴位**驱动平台（vsXYDVisionAlign_Ex.cpp:717–727、854–880 `AddLastTargetOffsetForAln` → `CommuciateDrivePlatformAxisMove`）；
  - 开：MMVA 不带补偿，等对位成功后在**结果报告指令（FBPF/FVAL 等）的“备用轴位置寄存器”**里写入补偿后的绝对位置，由 PLC 自己去走（vsXYDVisionAlign_Ex.cpp:812–819、2285、4772 `PackReAlignResultInfoFBPF/FVAL(..., bSendTargetOffset, pTargetOffsetPlatformXYDAxisPos)`）。
  - 两条路径都先用 `IsAxisMoveOverRun(cp)` 检查行程，超限报“平台移动超限”并失败。
- **偏差取反** `m_bAlignOffsetReverseX/Y/D`（1997–1999）：下发前对平台移动量对应分量取负。
- **目标/对象分控**：`vcBaseAlignTool::m_bReadTargetPlatformPos`（vsBaseAlignTool.h:405）“目标平台坐标从 PLC 读取（对象与目标不在同一控制器）”；`m_bCalibSendRelativePos`（386）标定时下发相对量而非绝对位置；`m_bCalibrateChangeX/Y/DDirection`（387–389）标定过程中反置轴方向；`TargetAutoCalibAlignMode`（121–127）九宫格自动标定时 1=先在对象端对准再由 **PLC 移动固定距离**到目标端，2=直接对到目标。
- **标定握手次数**（每个位置 = 视觉下发轴位 → PLC 到位 → 拍照）：由 `GetCalibPlatform*MovePosNum` 决定（实现 vsBaseAlignTool.cpp:1447–1568）：XYD 9 点 12 次 / 5 点 8 次；XY 10/6；XD、YD 6；XD+Y 9；XD+Y1 7；XYPD 平移 10/6、旋转 4；X、Y 4；拾取 XY 10、D 4（vsXYDAlignTool.cpp:1360–1377）。数组上限 `CALIBMOVEPOSNUM=12`（vsAlignToolParam.h:94）恰为最大值。缺省运动量 X/Y 0.2 mm、D 0.5°，相机轴 0.2 mm（vsAlignToolParam.cpp:130–135）。
- **标定求精**：3 个位置（+D、−D、基准）（vsBaseAlignTool.h:631–634），`m_dPlatformCalibRefineMoveD` 缺省 0.5°，`m_nPlatformCalibRefineTime` 缺省 3 次。
- **折弯**（CBendInfo，vsAlignToolParam.h:1190–1238）：`m_bBendAlignInspect`=对位过程中检测（对应 FAAL），`m_bBendingInspect`=检测流程（FCHB），`m_nPrecisionJudgeMode` 缺省 2（对位+折弯精度）；`m_bEnableAxisMoveLimit` + `m_dBendMaxMoveX/Y/D`（缺省 0.01）限制单次下发量；`vcBaseAlignTool::m_bBendInspectTransmitAlign`（vsBaseAlignTool.h:867）开启后**从寄存器读取偏移值**计算对象 Mark 对位坐标。
- **实时补偿** COnlineOffset（454–692）：12 个测点（名 P1..P12、标准值 0.1、全部启用）、6 个规格尺寸缺省 10（前 2 为长宽、后 4 为圆心四边距）、补偿系数 X/Y/D 均 0.7、圆孔权重 0.8、三个取反开关。其测量数据区地址在通信参数 `OnlineOffsetDataRegAddr`（样例 300）。
- 对位/标定名字与 PLC 指令的对应（只作交叉索引）：`ExecuteCalibrateFCBS`（XY+D 标定，vsBaseAlignTool.h:488）、`ExecuteCalibrateFCBR`（关联标定输入两 Mark 平台坐标，576）、`ExecuteAlign_FVAL`（996）、FAAL/FCHB（CBendInfo 注释）、MMVA（1689 注释）。

### 8. 数据结构要点
- `CCalibratedInfo`：`m_PlatformTranferH[9]` 图像→平台 3×3 单应；`H1` 图像→靶标、`H2` 靶标→平台（全局二维码标定）、`H3` 高低平面目标→对象像素映射；另存基准 Mark 平台/图像坐标、标定时轴位置、相机→点胶头偏移等（vsAlignToolParam.h:186–214）。
- `CMarkImagePos / CMarkPlatformPos`：两条并行 vector（坐标 + 是否 OK），一次触发所有相机一组（vsBaseAlignTool.h:165–166、191–192）。
- `TagscDMCodeParam` 缺省：二维码搜索框 (25,25,702,430)、角点框 (0,0,752,480)、图像 752×480（vsBaseAlignTool.h:47–52）。
- 模板曝光：`m_vvdXxxSearchShutter[位置 MAXPOSNUM=10][候补 5]`，每格 CameraParamSet（曝光缺省 0.001、增益 0、Gamma 1）+ CameraParamEnable（全关）。
- XML 序列化格式（本文件内联实现）：`MultiMarkMode` 存 `nMultiMarkMode` 与 `vbPosTar/PosSrc%d_PosTar%d`（8×8=64 项，int）；`CAlignPosSet` 存 `List_EnableObjectPos/Pos0..Pos9`、`List_EnableTargetPos/Pos0..Pos9`、`eObjectAlignPos`、`eObjectAlignAngle`、`eTargetAlignPos`、`eTargetAlignAngle`、`OnlyUsedObject`、`OnlyUsedTarget`。读取均“键存在才覆盖”，缺键保留缺省。

### 9. 采集（vsGrab*.h）
- 插件式：`vcGrab` 静态维护 `m_vGrabSystemInfos`（每个厂家 DLL 一项：HINSTANCE + 8 个导出函数指针，vsGrab.h:17–52），`InitFromSerial(序列号)` 在各系统里枚举匹配后 `CreateCamera`。厂家插件 DLL 继承 `vcGrabBase`。
- 触发：`SetTriggerMode(mode, ulTimeout=2000, source=Line1, act=RisingEdge, ulTriggerDelay=1)`（vsGrab.h:110）；模式 −1 非触发/0 软触发/1 硬触发；软触发用 `SendSoftTrigger` 或 `TriggerSnap`，帧到达走 `PTGrabbedCallback`。状态 0 成功/1 失败/2 超时/3 掉线。
- 时间常数：`CAMERAGRABOKTIME 2000`、`WAITGRABOKTIME = 2000+2000`（vsGrabDef.h:262–263），应用层未直接引用（在插件内用）。
- 应用层调用：vsBaseVisionAlign.cpp:31597、34234、34304、34375（SetTriggerMode），34432–34451（SendSoftTrigger），33049 起（SetCurShutter）。

### 10. 光源 / UVW / 其余
- 光源：串口 `OpenConnect(port, baud=19200)` 或网口 `OpenConnect(ip[4], port)`；`SetConnectTimeOut` 单位秒（仅 CST/CST2），`SetCommTimeOut` 单位毫秒（LTS/OPT/FST/LKS）（vsLightControlBase.h:76–194）。
- UVW 三类平台只在头里给出几何缺省（驱动点相对旋转中心的位置，mm），正逆解在 vsUVW.cpp（另一分片）；首期 XYD 不涉及。

## 接口与调用关系
- 本范围调用：几乎全是声明；内联函数只调 `vcXMLConfigurator::{FindElem, AddElem, SetElemData, GetElemData, EnterElem, LeaveElem}`（来自 `Include/svXMLConfigurator.h`）。
- 调用本范围：
  - vcSerialComm/vcSocketComm：`vsBaseVisionAlign.cpp` InitComm(30392–30410)、OpenComm(30660–30844)、ReOpenComm(30847)、SendCommInfo(1071)、ReceiveCommInfo(1010)、ReceiveCommInfo2(930)、IsCommOpen(31324)、WaitCommInfo(31349，死代码)、配置读写(1868/2680–2850/5170–5277/9209–9467/9628–9727/52124–52160)；`CommProtocolProcess.cpp:253–342`（Set/GetServerCommInfo、LocalCommInfo 拷贝）；`DlgSysSerialCommSetting.cpp`、`DlgSysSocketCommSetting.cpp`；`vsXYDVisionAlign.cpp:891`（StopRecieveData）。
  - CAlignerParam / vcBaseAlignTool：VisionASM10 下对位流程（vsXYDVisionAlign*.cpp）、参数对话框（DlgKindAlignSetting_Offset.cpp:1093/3319、DlgSysKindAlignSetting.cpp:2297/3501 等）；实现在 vsAlignTool10/vsAlignToolParam.cpp、vsBaseAlignTool.cpp、vsXYDAlignTool.cpp；`vsXYDVisionAlign.cpp:30610` 设置回指针 `m_pVisionAlignerTool = this`。
  - vcGrab：vsCamera.h:18、VisionASMDLG.cpp:1134–1155（GetCheckDelayTime/GetBusCameraCount 轮询相机）、vsBaseVisionAlign.cpp 采集段。
  - vcLightControlBase：LightController.cpp/.h、SystemOptionConfig.h。

## 复刻要点
1. **状态码语义**：`CommStatus` 0=成功，非 0 全是失败（1 错误/2 未连接/3 停止/4 超时）。别把它当 BOOL（见缺陷 1）。
2. **超时与重连**：寄存器协议（ProtocolType>10）收应答超时 800 ms；无协议 30000 ms。寄存器协议遇 Err/UnConnect/TimeOut 都自动重连，失败退避 500 ms；无协议的超时不重连。串口打开失败重试 1 次，网口不重试。
3. **发送前清队列**：寄存器协议每次发帧前清空接收队列，防止上一笔迟到的应答被当成本笔应答；可选发送前延时 `m_nCommDelay`、接收后延时 `m_nCommRecDelayTime`。
4. **字节透明**：帧是单字节字符串（MBCS），二进制帧原样收发；Quartz 用 QByteArray，切帧按协议长度字段（MC 3E Binary：9+L；MC 3E ASCII：18+L；Modbus TCP：6+L——标准推断，需与现场抓包核对），无协议/上位链路按终止符。
5. **配置兼容**：沿用 XML 键名与数值编码（CommType 0/1；SocketType 0 服务端/1 客户端；Parity 0–4；StopBits 0–2；ByteSize；IP 用点分字符串；IPPort；ListenNum；CommEnd/CmdEnd 里 "CR"/"CRLF" 是字面量，打开时才换成控制字符；RegAddress/TempRegAddress）。UDP 不入配置，按协议号 35/36 推导。
6. **寄存器基址**：每个通信口两块区——基址 `RegAddress`（缺省 100，现场按工位错开 100/200/300）和临时区 `TempRegAddress`（缺省 200，现场 1000），协议层所有偏移都相对这两个基址。
7. **MMVA 与目标补偿**：目标补偿开 + “发 PLC”关 → 补偿量并入 MMVA 绝对轴位；“发 PLC”开 → MMVA 不含补偿，补偿后的绝对位置放在结果报告指令的备用轴位寄存器。两者都先做行程检查。
8. **AlignerMoveType** 屏蔽未参与轴；缺省精度 0.01/0.01/0.01、最大次数 1、搜索延时 0、标定搜索延时 100 ms、标定步距 0.2 mm/0.5°。
9. **标定步数** 必须与 PLC 程序的标定步序一致：XYD 9 点 12 步、5 点 8 步（其余平台见 §7）。
10. 首期可不实现：CC-Link（应用层未接通）、ADS（死头）、UVW、光源控制细节。

## 疑点与缺陷
1. **WaitCommInfo 逻辑反了**（vsBaseVisionAlign.cpp:31359–31372）：`BOOL bReceived = RecieveData(...)` 把 CommStatus 当 BOOL，成功(0) 被当成“未收到”而继续循环直到超时返回 2；失败反而立即返回 1。该函数无调用者（仅 vsBaseVisionAlign.h:1450 声明），属死代码，但复刻时别照抄。
2. **超时注释与代码不符**：`SetTimeout(800); // 寄存器通信超时200ms`（vsBaseVisionAlign.cpp:30686）。以代码 800 ms 为准。
3. **vsCommProADS.h 无法编译**：`eADS` 未在 `CommType` 中定义（vsCommProADS.h:64 vs vsComm.h:30–36）；DLL 中也无 ADS 实现。
4. **CC-Link 半成品**：DLL 有 vsCCLinkComm/CCommProRegCCLink，但应用层 InitComm 不认 eCCLink；配置里若写 CommType=2 会导致通信初始化失败。`typedef enum CCLinkCmdType {...};` 无别名（vsCCLinkComm.h:5–12），typedef 被忽略。
5. **同名类重复定义**：`scTimer`（vsTimer.h:7 与 Include/svTimer.h:7）、`vcXMLConfigurator`（vsXMLConfigurator.h:14 与 svXMLConfigurator.h）——同一编译单元同时包含会冲突；目前靠“只包含一个”规避。
6. **注释错误/拷贝粘贴**：`m_phReceiveEvents[3]` 注释写“[3]:线程出错”（vsSerialComm.h:173、vsSocketComm.h:187），应为 [2]；`SplitCmdMsgFuJiSPHSocket` 注释抄成三菱 Q（vsComm.h:100）；`Keneyce` 拼写；`PTTriggerSource ePTLine0 // Line1`（vsGrabDef.h:188）；`SetAlignerPrecisionType(BOOL)` 注释写“对位最大次数”且 Get 返回 int（vsAlignToolParam.h:1583–1584）；`SetAlnTargetOffsetY(double dAngle)` 参数名误导（1685）；`m_nCurAlignerOffsetIndex` 注释“对位补偿数量”实为索引（2005）；`m_eAlignerOffsetCoordType` 注释只说 0/1，实际 5 种（1972）；`GetLogRecordEnalbe` 拼写（vsBaseAlignTool.h:355）；CX1X2Y1Y2 的 Y2 注释写成 Y1（vsUVW.h:183）；CXY1Y2 的 X 轴方向注释前后矛盾（vsUVW.h:111 “向右为正” vs 161 “向左为正”）。
7. **无符号赋 −1**：`tagPTCameraInfo::m_uiIndex = -1`（vsGrabDef.h:107）存成 0xFFFFFFFF。
8. **类内多余限定**：`virtual void vcBaseAlignTool::SetTarAutoCalibAlignMode(...)`（vsBaseAlignTool.h:318–319）是 MSVC 扩展，标准 C++ 非法。
9. **COnlineOffset 比较不含补偿值**：`operator==/!=` 未比较 dOffsetX/Y/D（vsAlignToolParam.h:605–649），只比较配置项；若用它判断“参数是否变化”是合理的，但用来判断对象相等会出错。
10. **曝光单位不明**：`CameraParamSet::m_dShutter` 缺省 0.001（vsAlignToolParam.h:225），直接传给 `SetCurShutter(float)`；头文件未注明单位（ms 还是 µs），需在插件分片确认。
11. **BendInspectRangeInfo** 下限/上限缺省都是 0.1（vsAlignToolParam.h:1033–1049），说明这两格存的是容差绝对值而非区间端点，与注释“1:下限, 2:上限”的字面含义不一致。
12. 服务端模式发送是否广播给全部已接入客户端、`RecieveData2` 的“前置数据”确切含义、各 SplitCmdMsg 的边界处理，均无源码，只能抓包或黑盒测试确认。
13. `vcBaseAlignTool` 同时有 `m_pVisionAlignerTool`（240）和 `m_pVisionAlign`（507）两个 `vcBaseVisionAlign*`，后者在源码中未见赋值，前者仅在注释掉的代码中使用——对位工具 DLL 反向依赖应用层的遗留设计。

## 附：完整方法名清单（机检用；仅列上表用 Set/Get 简写或按区段概括的类，其余类上表已逐个列名）

- `vsAlignToolParam.h` **CCalibratedInfo**（44）：CCalibratedInfo, SetPlatformTransferMatrix, GetPlatformTransferMatrix, SetPlatformTransferH, GetPlatformTransferH, SetPlatformTransferH1, GetPlatformTransferH1, SetPlatformTransferH2, GetPlatformTransferH2, SetPlatformTransferH3, GetPlatformTransferH3, SetMarkPlatformCoordPosRefineOffset, GetMarkPlatformCoordPosRefineOffset, SetMarkPlatformCoordPosRefineOffsetH1, GetMarkPlatformCoordPosRefineOffsetH1, SetMarkPlatformCoordPosRefineOffsetH2, GetMarkPlatformCoordPosRefineOffsetH2, SetMarkPlatformCoordPos, GetMarkPlatformCoordPos, SetMarkImgCoordPos, GetMarkImgCoordPos, SetTargetMarkImgCoordPos, GetTargetMarkImgCoordPos, SetObjectMarkImgCoordPos, GetObjectMarkImgCoordPos, SetPlatformAxisPos, GetPlatformAxisPos, SetCamPlatformTransferMatrix, GetCamPlatformTransferMatrix, SetCamPlatformAxisPos, GetCamPlatformAxisPos, SetCamAxisPlatformAxisPos, GetCamAxisPlatformAxisPos, SetCalibBoardMarkImgCoordPos, GetCalibBoardMarkImgCoordPos, SetCalibBoardMarkBoardCoordPos, GetCalibBoardMarkBoardCoordPos, SetCalibBoardSize, GetCalibBoardSize, SetCameraToGlueOffset, GetCameraToGlueOffset, SetValid, IsValid, ToString
- `vsAlignToolParam.h` **CBenchTargetMarkPickInfo**（19）：CBenchTargetMarkPickInfo, SetMarkNum, GetMarkNum, SetMarkImageCoordPos, GetMarkImageCoordPos, SetMarkPlatformCoordPos, GetMarkPlatformCoordPos, SetFixPlatformPos, GetFixPlatformPos, SetPickPlatformPos, GetPickPlatformPos, SetPickPlatformOffset, GetPickPlatformOffset, SetFixCamPlatformPos, GetFixCamPlatformPos, IsValid, Validate, SetPickInfoValid, GetPickInfoValidate
- `vsAlignToolParam.h` **CGlueTeachInfo**（23）：CGlueTeachInfo, SetGlueTeachMarkNum, GetGlueTeachMarkNum, SetGlueBenchMarkNum, GetGlueBenchMarkNum, SetGlueTeachMarkImageCoordPos, GetGlueTeachMarkImageCoordPos, SetGlueTeachMarkPlatformCoordPos, GetGlueTeachMarkPlatformCoordPos, SetGlueTeachMarkAxisPos, GetGlueTeachMarkAxisPos, SetGlueTeachPlatformAbsCoordPos, GetGlueTeachPlatformAbsCoordPos, SetGlueTeachPlatformRelCoordPos, GetGlueTeachPlatformRelCoordPos, SetGlueTeachPosOffset, GetGlueTeachPosOffset, SetCameraToGlueOffset, GetCameraToGlueOffset, SetGlueTeachPlatformPosAngle, GetGlueTeachPlatformPosAngle, IsValid, Validate
- `vsAlignToolParam.h` **CAlignerParam**（178）：CAlignerParam, SetAlignerPrecision, GetAlignerPrecision, SetAlignerMaxTime, GetAlignerMaxTime, SetAlignerPrecisionType, GetAlignerPrecisionType, SetSearchDelayTime, GetSearchDelayTime, SetObjectSearchDelayTime, GetObjectSearchDelayTime, SetObjectSearchDelayTime2, GetObjectSearchDelayTime2, SetEnableObjectSearchDelayTime2, GetEnableObjectSearchDelayTime2, SetAligner2Vs2Type, GetAligner2Vs2Type, SetAligner3Vs3Type, GetAligner3Vs3Type, SetAligner4Vs4Type, GetAligner4Vs4Type, SetAligner5Vs5Type, GetAligner5Vs5Type, SetAlignerWeight, GetAlignerWeight, SetAlignerCirclePos, GetAlignerCirclePos, SetAlignerMoveType, GetAlignerMoveType, SetAlignAngleVecticalMode, GetAlignAngleVecticalMode, SetAlignerOffsetCoordType, GetAlignerOffsetCoordType, SetAlignerOffset, GetAlignerOffset, SetAlignerBaseOffset, GetAlignerBaseOffset, SetAlignerOffsetNum, GetAlignerOffsetNum, SetAlignerOffsetTip, GetAlignerOffsetTip, SetCurAlignerOffsetIndex, GetCurAlignerOffsetIndex, SetAlignerBenchOffsetNum, GetAlignerBenchOffsetNum, SetAlignerBenchOffset, GetAlignerBenchOffset, SetCurAlignerBenchOffsetIndex, GetCurAlignerBenchOffsetIndex, SetEightShapeAlignMode, GetEightShapeAlignMode, EnableEightShapeAlign, GetEnableEightShapeAlign, SetEightShapeAngle, GetEightShapeAngle, EnableMulMarkMode, GetMulMarkMode, EnableAlnTargetOffset, GetEnableAlnTargetOffset, SetAlnTargetOffsetX, GetAlnTargetOffsetX, SetAlnTargetOffsetY, GetAlnTargetOffsetY, EnableAlnSendTargetOffsetToPLC, GetEnableAlnSendTargetOffsetToPLC, EnableAlnOffsetReverseX, EnableAlnOffsetReverseY, EnableAlnOffsetReverseD, GetEnableAlnOffsetReverseX, GetEnableAlnOffsetReverseY, GetEnableAlnOffsetReverseD, EnableAlnTargetFixOffset, GetEnableAlnTargetFixOffset, SetTargetOffsetType, GetTargetOffsetType, SetCurAlignerTarFixOffsetIndex, GetCurAlignerTarFixOffsetIndex, SetAlnTargetFixOffset, GetAlnTargetFixOffset, GetCurTargetFixOffset, SetTargetMarkPatternNum, GetTargetMarkPatternNum, SetTargetCandidateEnable, GetTargetCandidateEnable, SetTargetCandidateSyncEnable, GetTargetCandidateSyncEnable, SetTargetCandidateOffsetEnable, GetTargetCandidateOffsetEnable, SetObjectMarkPatternNum, GetObjectMarkPatternNum, SetObjectCandidateEnable, GetObjectCandidateEnable, SetObjectCandidateSyncEnable, GetObjectCandidateSyncEnable, SetObjectCandidateOffsetEnable, GetObjectCandidateOffsetEnable, SetVirtualObjectMarkEnable, GetVirtualObjectMarkEnable, SetVirtualObjectMarkPatternNum, GetVirtualObjectMarkPatternNum, SetVirtualObjectMarkOffset, GetVirtualObjectMarkOffset, SetCalibTargetMarkEnable, GetCalibTargetMarkEnable, SetCalibTargetMarkPatternMode, GetCalibTargetMarkPatternMode, SetCalibTargetMarkPatternNum, GetCalibTargetMarkPatternNum, SetCalibTargetDMCodeOutLineEnable, GetCalibTargetDMCodeOutLineEnable, SetCalibTargetDMCodeOutLinePercent, GetCalibTargetDMCodeOutLinePercent, SetInspectCandidateEnable, GetInspectCandidateEnable, SetInspectCandidateSyncEnable, GetInspectCandidateSyncEnable, SetInspectMarkPatternNum, GetInspectMarkPatternNum, SetInspectCandidateOffsetEnable, GetInspectCandidateOffsetEnable, SetBenchTargetMarkPickEnable, GetBenchTargetMarkPickEnable, SetBenchTargetMarkPickInfo, GetBenchTargetMarkPickInfo, SetProductSizeInfo, GetProductSizeInfo, SetPositionModeInfo, GetPositionModeInfo, SetProductOffsetInfo, GetProductOffsetInfo, SetObjectSearchShutter, GetObjectSearchShutter, SetTargetSearchShutter, GetTargetSearchShutter, SetCalibTargetSearchShutter, GetCalibTargetSearchShutter, SetVirtualObjectSearchShutter, GetVirtualObjectSearchShutter, SetInspectSearchShutter, GetInspectSearchShutter, SetEnableObjectSearchShutter, GetEnableObjectSearchShutter, SetEnableTargetSearchShutter, GetEnableTargetSearchShutter, SetEnableCalibTargetSearchShutter, GetEnableCalibTargetSearchShutter, SetEnableVirtualObjectSearchShutter, GetEnableVirtualObjectSearchShutter, SetEnableInspectSearchShutter, GetEnableInspectSearchShutter, SetEnableMutiTarget, GetEnableMutiTarget, SetWeldInfo, GetWeldInfo, SetProductPositionVirtualInfo, GetProductPositionVirtualInfo, SetBendInfo, GetBendInfo, SetAlignOffsetByArea, GetAlignOffsetByArea, SetObjectMultiMarkMode, GetObjectMultiMarkMode, SetTargetMultiMarkMode, GetTargetMultiMarkMode, SetOnlineOffset, GetOnlineOffset, SetOnlineOffsetEnable, GetOnlineOffsetEnable, SetMultiCalibExtensionMaxNum, GetMultiCalibExtensionMaxNum, SetAlignCheckInfo, GetAlignCheckInfo, SetGlueTeachInfoEnable, GetGlueTeachInfoEnable, SetGlueTeachInfo, GetGlueTeachInfo, GetAlignPosSet, SetAlignPosSet
- `vsBaseAlignTool.h` **vcBaseAlignTool**（323）：vcBaseAlignTool, SetPlatformIndex, GetPlatformIndex, SetMarkNum, SetCamNum, GetCamNum, SetMidPlatformType, GetMidPlatformType, SetAlignerTargetMoveType, GetAlignerTargetMoveType, SetAlignerObjectMoveType, GetAlignerObjectMoveType, SetTargetObjectCamSeparate, GetTargetObjectCamSeparate, SetTarObjCamSepNoAxisCalib, GetTarObjCamSepNoAxisCalib, SetEnablePositionVirtualMode, GetEnablePositionVirtualMode, SetCalibSendRelativePos, GetCalibSendRelativePos, SetCalibrateChangeXYDDirection, GetCalibrateChangeXYDDirection, SetTargetUseFixedVirtualCoordinates, GetTargetUseFixedVirtualCoordinates, SetEnableMultiCalibExtension, GetEnableMultiCalibExtension, SetMultiCalibExtensionMaxNum, GetMultiCalibExtensionMaxNum, SetPlatformPick, GetPlatformPick, SetPickCamPlatformType, GetPickCamPlatformType, SetTarAutoCalibAlignMode, GetTarAutoCalibAlignMode, SetIsReadTargetPlatformPos, SetEnablePickPosUpdate, GetEnablePickPosUpdate, SetHomographyDOF, GetHomographyDOF, SetCalibParam, GetCalibParam, SetCalibParams, GetCalibParams, SetPlatformParam, GetPlatformParam, SetCamPlatformParam, GetCamPlatformParam, SetFitPlatformParam, GetFitPlatformParam, SetFitPlatform, GetFitPlatform, SetAlignAccordingToPickPlatformEnable, GetAlignAccordingToPickPlatformEnable, SetLogRecordEnable, GetLogRecordEnalbe, SetProductAlignerParam, GetProductAlignerParam, SetCalibPlatformPos, GetCalibPlatformPos, SetCalibPlatformMoveSearchResult, GetCalibPlatformMoveSearchResult, SetWholeDmCodeCalibImageResult, SetWholeDmCodeCalibBoardResult, GetCalibPlatformMovePosNum, GetCalibPlatformXYDMovePosNum, GetCalibPlatformXYMovePosNum, GetCalibPlatformXDMovePosNum, GetCalibPlatformYDMovePosNum, GetCalibPlatformXDPYMovePosNum, GetCalibPlatformXDPY1MovePosNum, GetCalibPlatformXYPD_XYMovePosNum, GetCalibPlatformXYPD_DMovePosNum, GetCalibPlatformXMovePosNum, GetCalibPlatformYMovePosNum, GetCalibPlatformMovePos, GetCalibPlatformXYDMovePos, GetCalibPlatformUVWMovePos, GetCalibPlatformXYMovePos, GetCalibPlatformXDMovePos, GetCalibPlatformYDMovePos, GetCalibPlatformXDPYMovePos, GetCalibPlatformXDPY1MovePos, GetCalibPlatformXYPD_XYMovePos, GetCalibPlatformXYPD_DMovePos, GetCalibPlatformXMovePos, GetCalibPlatformYMovePos, ExecuteCalibrate, ExecuteCalibrateFCBS, ExecuteCalibrateSingleCamEX, ExecuteCalibrateSingleCam, ExecuteCalibrateXYSingleCamEX, ExecuteCalibrateXYSingleCam, ExecuteCalibrateXDSingleCamEX, ExecuteCalibrateYDSingleCamEX, ExecuteCalibrateXDPYSingleCamEX, ExecuteCalibrateXDPY1SingleCamEX, ExecuteCalibrateSingleCamTarget, ExecuteCalibrateXSingleCamEX, ExecuteCalibrateXSingleCam, ExecuteCalibrateYSingleCamEX, ExecuteFCBSCalibrateSingleCamEX, ExecuteCalibrateDmCode, ExecuteCalibrateSingleCamDmCodeTarget, ExecuteCalibrateSingleCamDmCodeObject, SetCalibBoardSize, SetCalibBoardResult, ExecuteCalibrateBoardEX, ExecuteCalibrateBoardSingleCamEX, ExecuteCalibrateDmCodeBoard, ExecuteCalibrateDmCodeSingleCamEX, ExecuteCalibrateDmCodeBoardSingleCamEX, ExecuteCalibrateWholeDmCodeBoardImgToBoard, ExecuteCalibrateWholeDmCodeBoardBoardToPlat, ExecuteCalibrateSingleCamWholeDmCodeBoardBoardToPlat, ExecuteCalibrateSingleCamXDWholeDmCodeBoardBoardToPlat, ExecuteCalibrateSingleCamYDWholeDmCodeBoardBoardToPlat, ExecuteCalibrateSingleCamXYPDWholeDmCodeBoardBoardToPlat, ExecuteCalibWholeDmCodeBoard, ConvertSrcPosToDstPos, ExecuteCalibrateFCBR, ConvertImagePosToBoardPos, GetCalibratedInfo, GetSingleCalibratedInfo, SetSameCalibrateInfo, InitCalibratedInfos, SetProductCalibratedInfo, SetProductCalibratedInfoSingleCam, IsRefineFinished, GetCalibRefineMovePos, SetRefineImgCoordPos, ExecuteCalibrateRefine, GetCalibPlatformRefineMovePos, SetCalibPlatformRefineMoveSearchResult, ExecuteCalibratePlatformRefine, GetCalibRefineMarkPlatformPos, ConvertCalibRefineImagePosToCurPlatformPos, SetCalibCamPlatformPos, GetCalibCamPlatformPos, SetCalibCamAxisPlatformAxisPos, GetCalibCamAxisPlatformAxisPos, SetCalibObjectFitPlatformPos, GetCalibObjectFitPlatformPos, SetCalibTargetFitPlatformPos, GetCalibTargetFitPlatformPos, SetCalibObjectFitRealPlatformPos, GetCalibObjectFitRealPlatformPos, SetCalibTargetFitRealPlatformPos, GetCalibTargetFitRealPlatformPos, SetTargetPlatformPos, GetTargetPlatformPos, SetTargetCameraPos, GetTargetCameraPos, SetTargetCamAxisPlatformAxisPos, GetTargetCamAxisPlatformAxisPos, SetTargetCamAxisPos_MultiEx, SetTargetCamAxisPlatformAxisPos_MultiEx, SetTargetMarkSearchResults, GetTargetMarkSearchResults, SetTargetMarkPlatformPos, GetTargetMarkPlatformPos, GetTargetMarkPlatformPosForCheck, GetTargetMarkPlatformDistance, GetImageCoordPosAfterRotate, ConvertTarImgPosToObjImgPosUsingImageHomographyProject, ConvertCurPlatformPosToImagePos, IsTargetReConstruct, GetTargetMarkPlatformPosForAlign, ExecuteTargetPlatformPosRestruct, ExeTargetPlatformPosRestruct_2VS2, ExeTargetPlatformPosRestruct_4VS4, ExeTargetPlatformPosRestruct_5VS5, SetObjectPlatformPos, GetObjectPlatformPos, SetObjectCameraPos, GetObjectCameraPos, SetObjectCamAxisPlatformAxisPos, GetObjectCamAxisPlatformAxisPos, SetObjectCamAxisPos_MultiEx, SetObjectCamAxisPlatformAxisPos_MultiEx, SetObjectMarkSearchResults, GetObjectMarkSearchResults, GetObjectMarkPlatformPos, GetObjectMarkPlatformPosForCheck, GetObjectMarkPlatformDistance, IsObjectReConstruct, GetObjectMarkPlatformPosForAlign, ExecuteObjectPlatformPosRestruct, ExeObjectPlatformPosRestruct_2VS2, ExeObjectPlatformPosRestruct_4VS4, ExeObjectPlatformPosRestruct_5VS5, RecordVirtualMarkAndRealMarkInfo, AlignToolLogRecord_MarkRecord, SaveCSVMarkRecord, SetFVALProcessAlign, GetFVALProcessAlign, SetBendInspectTransmitAlign, GetBendInspectTransmitAlign, GetObjectMarkPlatformPos_Aligned, SetObjectMarkPlatformPos_Aligned, SetBendInspectObjectVirtualMarkOffset, ConvertCurPlatformPosToImagePos_FVAL, SetVirtualPlatformPos, SetVirtualMarkSearchResults, GetVirtualMarkSearchResults, GetVirtualPlatformPos, GetObjectMarkPlatformPosEX, GetVirtualMarkPltfmPos, GetVirtualMarkPltfmPosEX, SetVirtualCameraPos, GetVirtualCameraPos, CalculateObjectToVirtualMarkOffset, CalculateObjectToVirtualMarkOffset_NoVirtualSearch, SetObjectMarkToVirtualMarkOffset, ConvertObjectPltfmPtToVirtualPltfmPt, ConvertImagePosToCurPlatformPos, SetInnerAlignBench, GetInnerAlignBench, SetImageSize, GetImageSize, SetAlignExProductIndex, GetAlignExProductIndex, GetDefaultTargetFixOffset, CaculateTargetFixOffset, CaculateTargetFixOffsetForProduct, CaculateTargetFixOffsetForDmCode, ExecuteDisCorPoint, IsAlignFinished, IsAlignTimeFinished, IsAlignSucceed, IsAlignPrecisionFinished, IsWeightAlign, GetProductBaseAndWeightPosInfo, ExecuteAlign, ExecuteAlign_FVAL, ExecuteVirtualObjectPosBasedOnlineObjectCoordSystem, ExecuteAlign_Case1, ExecuteAlign_Case2, ExecuteAlign_Case3, ExecuteAlign_Case5, ExecuteAlign_Case6, ExecuteAlign_Case7, ConvertImagePosToCurPlatformPosCommon, ConvertImagePosToCurPlatformPosMainPos, ConvertImagePosToCurPlatformPosBoard, GetAlignOffsetRevise, GetAlignProductPosAngle, GetAlignProductPosAngle_1VS1, GetAlignProductPosAngle_2VS2, GetAlignProductPosAngle_3VS3, GetAlignProductPosAngle_4VS4, GetAlignProductPosAngle_5VS5, GetAlginOffset, GetAlginOffset_Optimize, GetAlginOffset_Optimize_Weight, GetAlginOffset_Geometry, PlatformTransformRotateShiftObject, PlatformTransformRotateShiftTarget, PlatformTransform, IsExecuteCoordinateCompensation, ExecuteCoordinateCompensation, ExecuteCoordinateCompensation_FVAL, MarkCoordOffsetRotationObjectPlatformPos_FVAL, MarkCoordOffsetXYObjectPltfmPt_FVAL, GetProductPosAngle, GetProductPosAngle_1VS1, GetProductPosAngle_2VS2, GetProductPosAngle_3VS3, GetProductPosAngle_4VS4, GetProductPosAngle_5VS5, MarkCoordOffsetRotationObjectPlatformPos, MarkCoordOffsetXYObjectPltfmPt, MarkCoordDiagonalOffsetRotationObjectPlatformPos, MarkCoordDiagonalOffsetXYObjectPltfmPt, PltfmCoordOffsetRotationObjectPltfmPt, PltfmCoordOffsetXYObjectPltfmPt, GetAlignProductOffset, GetAlignProductOffsetXYPD, GetAlignPlatformOffset, GetAlignPlatformPosOffset, GetAlignPlatformPosOffsetPickRevise, GetAlignPlatformMovementResults, GetAlignPlatformMovementResults_ForBendAlign, GetAdjustAlignPlatformMovementResults, GetAlignCameraMovementResults, GetAlignFitPlatformOffset, CalculateTempPlatformPos, GetCalculateTempPlatformPos, CalculatePlatformOffset, GetCalibPlatformPickMovePosNum, GetCalibCenterPlatformPickMovePosNum, GetCalibPlatformPickMovePos, GetCalibCenterPlatformPickMovePos, GetCalibPlatformPickMovePos_XYD, ExecuteCalibratePickSingleCamEX, ExecuteCalibrateCenterPickSingleCamEX, ExecuteCalibrateXYSingleCamPickEX, ExecuteCalibrateXYSingleCamPick, ExecuteCalibrateSingleCamXYWholeDmCodeBoardBoardToPlatPick, ExecuteCalibrateSingleCamWholeDmCodeBoardBoardToPlatPick, ExacuteBenchMarkPick, ExecuteAlignPick, ExeBendInsInfoCalcu, SetBendAlignProcess, AlignToolLogRecord, AlignToolLogRecordProduct, GetAlignErrInfo1, GetAlignErrInfo, CalculateCalibTargetProcessData, SetGlueCamPlatformType, GetGlueCamPlatformType, ExecuteCameraToGlue, ExacuteGlueTeach, GetObjectMarkGluePlatformPos, GetTargetMarkGluePlatformPos, ConvertImagePosToPlatformPos, ConvertPlatformPosToGlueTeachPlatformPos, ExecuteGlueAlign, GetGluePlatformPos, GetGluePlatformMovementResults, SetGluePlatform, GetGluePlatform, GetCenterPointAndAngle, ExecutePlatformPosRestruct_CalculatePosAngle
