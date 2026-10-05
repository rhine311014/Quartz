# comm-02 通信：联得定制双字寄存器协议 / 寄存器地址表 / 对位平台基础类型

> 分片范围（全部逐段读完）：
> - `VisionASM10/CommProtocolXYDFast_LianDe.cpp` 1–6305（UTF-8 BOM，8 段 × ≤800 行）
> - `VisionASM10/RegisterAddressDef.h` 1–281
> - `CBBInclude/vsAlignBase.h` 1–100
> - `CBBInclude/vsAlignToolDef.h` 1–1754
>
> 为写清协议语义，额外核对了本分片之外的少量定义（只读、只引用行号）：`CommProtocolXYDFast.cpp`（PackPlcParam / GetReadDataNum / TransAxisCmdData / ConvertToPlatformXYDAxisPos / PackPlcReadSysWorkCmd）、`CommProtocolXYDFast.h`（指令参数结构体）、`CommProtocolProcess.h`（指令值枚举、VisionStatus、单位幂缺省值）、`vsXYDVisionAlign_Liande.cpp`（调用时序）、`vsXYDVisionAlign.cpp`（轮询/清触发）。这些文件的细节归 comm-01 / process-04 / process-05 / alignlib-01 分片。

## 覆盖清单

### A. CommProtocolXYDFast_LianDe.cpp（45 个函数，全部为 `CCommProtocolXYDFast::` 成员，文件头 1–14 为 include 与 DEBUG_NEW）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| PackRePlcObjectSearchFOBC_LianDe | 17–74 | 对象拍照(FOBC)结果：从 0102 写 7 个 DWORD，cmd=SNAP 值 1，0110 结果 1/2（nSuccessPatIndex==2 时 4） |
| PackReObjectSearchFOBC_LianDe | 77–117 | 同上的界面显示串 `FOBC 0 0 0 R` |
| PackRePlcTargetSearchFTGC_LianDe | 120–173 | 目标拍照(FTGC)结果：0102 起 7 DWORD，0110=1/2 |
| PackReTargetSearchFTGC_LianDe | 176–214 | 显示串 `FTGC 0 0 0 R` |
| PackPlcWriteSetVisionCmdTrigger_LianDe | 217–257 | 写 0100（视觉响应触发）1 个 DWORD = 1/0；单字分支全注释 |
| PackPlcWriteSetPlcCmdAlignTrigger_LianDe | 259–308 | 函数体全注释，直接返回 TRUE（死代码，无调用者） |
| PackPlcGetPlatformAbsPos_LianDe | 311–342 | 打包读 0018 起 3 个 DWORD（当前轴位）；单字分支为空 |
| AnalyzeAswPlcGetGetPlatformAbsPos_LianDe | 345–439 | 解析上面的回复→XYD 轴位；可选记录 UVW 原始值 |
| PackRePlcAlignResultInfoFACO_LianDe | 443–500 | FACO 结果：从 0100 写 8 DWORD（含触发位=1、cmd=11、0110=1/2） |
| PackRePlcAlignResultInfoFACOOVER_LianDe | 502–600 | 同上但 bOver==1 时 0110=3（精度未达标需再对位） |
| PackRePlcAlignResultInfoFACOAxisPos_LianDe | 603–1009 | FACO 偏移量写 0118 起：XYD 3 DWORD / X1X2Y1Y2 8 DWORD（旋转+平移分开） |
| PackReAlignResultInfoFACO_LianDe | 1012–1367 | FACO 显示串（7 个头参数 + 3/8 个轴参数） |
| PackReAlignResultInfoFACOOver_LianDe | 1369–1767 | FACO(over) 显示串 |
| PackReAlignResultInfoAfterGrabOver_LianDe | 1771–2181 | “拍照后直接对位”显示串，名字用 FOBC/FTGC |
| PackPlcWriteDrivePlatformMoveToAbsPos_LianDe | 2184–3021 | MMVA：把目标轴位写 0118 起（3 或 8 DWORD），无触发、无握手 |
| PackPlcWriteDrivePlatformMove_LianDe（带轴位重载） | 3024–3633 | 标“暂未修改不使用”；用旧标准地址 0052，实际因 TransAxisCmdData 尺寸校验必失败 |
| PackPlcWriteDrivePlatformMove_LianDe（无参重载） | 3636–3693 | 标“不使用”；写 0102 = SNAP 值（调用处已注释） |
| PackDrivePlatformMoveToAbsPos_LianDe | 3696–4156 | MMVA 显示串 |
| PackRePlcCalibrateFCLB_LianDe | 4160–4217 | FCLB 结果：0102 起 7 DWORD，cmd=3，0110=1/2，nMoveMode==3 时 3 |
| PackReCalibrateFCLB_LianDe | 4220–4267 | FCLB 显示串 |
| PackRePlcAlignResultInfoFALP_LianDe | 4271–4324 | 拾取对位结果：0102 起 7 DWORD，cmd=**11**，0108 取料方式，0110 结果，0112 换盘 |
| PackRePlcObjectSearchFALP_LianDe | 4326–4379 | 拾取流程对象拍照结果：同格式但 cmd=1 |
| PackReObjectSearchForFALP_LianDe | 4381–4418 | 显示串 `FOBC 0 0 pick R tray` |
| PackRePlcAlignResultInfoFALPAxisPos_LianDe | 4421–4778 | FALP 绝对轴位写 0118 起 3 DWORD |
| PackRePlcAlignResultInfoMultiFALPAxisPos_LianDe | 4780–4974 | 多工位 FALP：从 0116 起每组 4 DWORD（序号, X, Y, D） |
| PackReMulAlignPosInfoFALP_LianDe | 4976–5122 | 多工位 FALP 显示串 |
| PackReAlignResultInfoFALP_LianDe | 5125–5328 | 单工位 FALP 显示串 |
| PackRePlcSetProductIndexFSPC_LianDe | 5331–5386 | FSPC 结果：cmd **硬编码 5**，0110=1/2 |
| PackReSetProductIndexFSPC_LianDe | 5388–5432 | FSPC 显示串 |
| PackRePlcResetFRST_LianDe | 5435–5493 | FRST 结果：只写 0102=9 一个 DWORD（不写结果位） |
| AnalyzePlcDoubleWordSysWorkCmdReceived_LianDe | 5495–5701 | 解析 PLC 区 0000 起 N 个 DWORD：判触发、按指令值分派并填参数 |
| PackPlcWriteSetVisionStatus_LianDe | 5704–5764 | 写心跳 0010 = VisionStatus（联得用 1/0 交替） |
| PackPlcReadAlignOffsetOnline | 5766–5791 | 在线补偿：从**绝对地址** m_nOnlineOffsetDataRegAddr 读 13 DWORD |
| AnalyzeAswPlcAlignOffsetOnline | 5793–5827 | 解析 13 DWORD：[0] 原样，其余 ÷10^XUnitExp |
| PackPlcWriteSetPlcOffsetTrigger_LianDe | 5829–5853 | 在线补偿触发位写 0/1（绝对地址，1 DWORD） |
| TestLogRecord | 5855–5894 | 往 D:\VisionASMLog\test.txt 追加带时间戳日志，>5 MB 删除 |
| PackReInspectFCHB_LianDe | 5897–5938 | FCHB 显示串 |
| PackRePlcInspectFCHB_LianDe | 5940–5996 | FCHB 结果：0102 起 7 DWORD，cmd=13，0110=1/2 |
| PackRePlcCopyCalibrateInfoFCCI_LianDe | 5999–6049 | FCCI 结果：0102 起 7 DWORD，cmd=14，0110=1/2 |
| PackReCopyCalibrateInfoFCCI_LianDe | 6051–6089 | FCCI 显示串 |
| PackPlcWriteSetManualSearch_LianDe | 6091–6133 | 0114 写 1/0：手动搜索弹窗显示中/已关 |
| PackPlcCimDataSend_XYDPrecision | 6135–6196 | CIM：X/Y/D 精度三个 float 拆 16 位字，每个后隔一个 0 寄存器 |
| PackPlcCimDataSend_ProductTOL | 6198–6251 | CIM：目标/对象 TOL 两个 float，同上格式 |
| PackPlcCimDataSend_ProductIndex | 6253–6277 | CIM：产品序号 1 个 DWORD |
| PackPlcCimDataSend_SoftwareVersion | 6279–6305 | CIM：版本字符串每 2 字符一个寄存器 |

### B. RegisterAddressDef.h（只有宏，无函数）

| 宏/块 | 行 | 作用 |
|---|---|---|
| PLC_BASE_REG | 6 | 字符串 "000000"，本仓库未被使用（基地址实际用 m_nPLCBaseRegAddr） |
| 旧版 DWORD 地址表（整段注释） | 13–66 | 历史布局：备份轴位 0020–0024、第二组 0026–0030、二维码 0020~0037、移动备份 0070–0074 等 |
| RREG_PLC_CMD_TRIGGER … RREG_PLC_CMD_PARAM_P5 | 73–79 | 标准 DWORD：PLC→视觉 触发/指令/P1–P5 = 0000/0002/…/0012 |
| RREG_PLATFORM_CURRENT_POS_X/Y/D/TEMP 及 _BACKUP、…2 | 82–96 | 当前轴位 0014/0016/0018/0020，备份 0022–0028，第二组 0030–0036 |
| RREG_VISION_CMD_TRIGGER … PARAM_P5 | 100–106 | 视觉→PLC 触发/指令/P1–P5 = 0050/0052/…/0062 |
| RREG_PLATFORM_MOVE_POS_* | 109–123 | 移动轴位 0064–0070，备份 0072–0078，第二组 0080–0086 |
| RREG_VISION_STATUS | 126 | 视觉状态 0048 |
| RREG_VISION_PLATFORM_TEMP_POS | 129 | 视觉临时寄存器 0100（与联得 0100 触发位冲突，见疑点） |
| 联得定制地址 RREG_VISION_CONNECT_STATUS … RREG_PLATFORM_MOVE_POS_MY2 | 132–163 | 见下文“联得寄存器地图” |
| 旧版 WORD 地址表（整段注释） | 171–221 | 历史单字布局（运行标志 0039、临时 0050 等） |
| RREG_*_WORD 现行单字表 | 227–268 | 单字协议地址（见下文） |
| PLC_CMD_VAL_(NOT_)TRIGGERED / VISION_CMD_VAL_(NOT_)TRIGGERED | 274–280 | 触发值 1，未触发 0 |

### C. vsAlignBase.h（11 个导出函数声明，实现在 `vsAlignTool10/vsAlignBase.cpp`，归 alignlib-01）

| 函数 | 行 | 作用 |
|---|---|---|
| MatrixInvert | 10 | 4×4 矩阵求逆（n 阶） |
| vf2MatrixProject | 13 | 2×2 矩阵 × 2 维向量 |
| vfGetTransformRotateShiftPoint | 17–18 | 点绕中心旋转 degRotate 后再平移 (dShiftX,dShiftY) |
| vfGetTransformShiftAlongRotateAnglePoint | 21–22 | 沿给定角度方向平移点 |
| vfCalibBenchMarkPlatformPos（2×2 矩阵版） | 28–30 | 由旋转前后 Mark 像素坐标、转角、2×2 矩阵求基准 Mark 相对 D 轴旋转中心的平台坐标 |
| vfCalibBenchMarkPlatformPos（H 矩阵版） | 34–36 | 同上，用 3×3 单应 h[9] |
| vfGetCalibRefineBenchMarkMoveOffset | 41–42 | 求精标定时需要的 XY/D 移动量（左手系，未考虑轴方向） |
| vfCalibRefineBenchMarkPlatformPos | 46–48 | 由 ± 转角后的 Mark 平台坐标求精旋转中心偏移 |
| AngleOffsetCalculate | 65 | 对角拍照模式下由对象/目标长宽求对角线角度偏移（nPosMode 0=左上+右下，1=右上+左下） |
| XYOffsetCalculate | 84 | 对角补偿的 XY 偏移 |
| AngleDiagonalCalculate | 98 | 对角线角度 |
| `#pragma pack(push,8)` / `pop` | 7 / 100 | 包住上述声明；注意 vsAlignToolDef.h 在 push **之前** include |

### D. vsAlignToolDef.h

| 类型::成员 | 行 | 作用 |
|---|---|---|
| VS_ALIGN_API 宏 | 2–6 | 导出/导入切换 |
| MAXPOSNUM=10, ALIGNOFFSETNUM=25, ALIGNBENCHOFFSETNUM=25, TARGETCANDIDATENUM=5, OBJECTCANDIDATENUM=5, CALIBOBJECTCANDIDATENUM=1, VIRTUALOBJECTCANDIDATENUM=1, CALIBSEPARATECAMMOVENUM=2, ALNCALIBTARGETCANDIDATENUM=5, INSPECTCANDIDATENUM=5 | 21–30 | 全局容量常量（补偿表 25 组、候补 5 个等） |
| enumPlatformCalibType | 33–38 | -1 未知 / 0 五点(2×2) / 1 九点(H) |
| enumCoordPosType | 42–51 | -2 全部点 / -1 全部辅助点 / 0 主点 / 1–4 辅助点 |
| MaxAuxiliaryPosNum=4 | 57 | 辅助点上限 |
| CCoordPos::CCoordPos()、CCoordPos(const CCoordPos&)、CCoordPos(double,double,double,double,double) | 61–93 | 构造：主点+4 个辅助点（X,Y,角度°） |
| CCoordPos::operator== / operator!= | 95–127 | 逐分量精确比较 |
| CCoordPos::GetPosX/GetPosY/GetAngle/GetAuxiliaryPosX/GetAuxiliaryPosY/GetAuxiliaryAngle/GetPos/GetAuxPos | 130–140 | 取值（越界返回 0） |
| CCoordPos::SetPos(×2)/SetPosAngle(×2)/SetAuxPos(×2)/SetAuxPosAngle(×2) | 142–196 | 设值 |
| CCoordPos::Offset(×2) | 199–222 | 主点和辅助点同时平移 |
| CCoordPos::Map / InvMap | 225–258 | 线性变换 c·p+t 及其逆（sc2XformLinear） |
| CCoordPos::ToString | 261–277 | `PosX:%.3f,PosY:…,AuxiliaryPos%d:…` |
| enumCamPlatformType | 292–299 | 相机安装：-1/0 固定/1 独立X/2 独立XY/3 共享平台X |
| enumPickCamPlatformType | 303–313 | 拾取相机安装 -1…5 |
| enumPlatformType | 318–337 | 平台类型 -1…14（XYD=0, X1X2Y=1, XY1Y2=2, XY=3, YX1X2PD=4, YDPX1X2=5, DXY=6, XD=7, YD=8, XDPY=9, XDPY1=10, XYPD=11, X=12, Y=13, X1X2Y1Y2=14） |
| enumGlueCamPlatformType | 341–349 | 点胶相机安装 -1…3 |
| enumPlatformAxisDirectType | 362–367 | -1 反向 / 1 同向 / 2 不动 |
| enumPlatformUVWSliderType | 369–373 | 0 固定滑块 / 1 移动滑块 |
| enumPlatformDDriveType / enumPlatformDDriveLineType | 376–387 | D 轴直驱/直线驱动；直线驱动固定/滑动 |
| CPlatformAxisPos::CPlatformAxisPos/~CPlatformAxisPos/GetPlatformType(纯虚) | 390–398 | 轴位抽象基类 |
| CPlatformUVWAxisPos::CPlatformUVWAxisPos/~CPlatformUVWAxisPos | 402–424 | 四轴量：m_d1..m_d4 平移量，m_rd1..m_rd4 旋转量（2023-11 加） |
| CPlatformXYAxisPos / CPlatformXAxisPos / CPlatformYAxisPos / CPlatformXYDAxisPos / CPlatformXYPDAxisPos：各自 ctor、virtual dtor、operator==、operator!=、GetPlatformType | 427–569 | 各平台轴位（X/Y mm，角度°） |
| CPlatformYX1X2PDAxisPos / CPlatformYDPX1X2AxisPos：ctor、拷贝 ctor、operator=、operator==、operator!=、dtor、GetPlatformType | 572–674 | 双 X 轴平台轴位 |
| CPlatformX1X2YAxisPos / CPlatformXY1Y2AxisPos / CPlatformX1X2Y1Y2AxisPos / CPlatformDXYAxisPos / CPlatformXDPYAxisPos / CPlatformXDPY1AxisPos：ctor、dtor、operator==、operator!=、GetPlatformType | 677–857 | UVW 与其他平台轴位 |
| CPlatformInfo::CPlatformInfo/~CPlatformInfo/GetPlatformType(纯虚) | 860–869 | 平台参数基类 |
| CPlatformXYInfo / CPlatformXInfo / CPlatformYInfo：ctor、dtor、GetPlatformType | 873–940 | 缺省 X=+1、Y=-1 |
| CPlatformXYDInfo::CPlatformXYDInfo/~/GetPlatformType | 944–980 | 缺省 X=+1, Y=-1, D=-1, 直驱, 旋转半径 100 mm |
| CPlatformXYPDInfo / CPlatformXDPYInfo / CPlatformXDPY1Info：ctor、dtor、GetPlatformType | 983–1090 | 同上缺省 |
| CPlatformYX1X2PDInfo / CPlatformYDPX1X2Info：ctor、dtor、GetPlatformType | 1093–1163 | X 轴两路方向，直线驱动 |
| CPlatformX1X2YInfo::ctor/dtor/GetPlatformType/SetX1X2YPos/GetX1X2YPos/GetX1Pos/GetX2Pos/GetYPos/ConvertX1X2YPltfmPosToXYDPltfmPos(声明)/ConvertXYDPltfmPosToX1X2YPltfmPos(声明) | 1168–1226 | UVW(X1X2Y)：缺省 X1(67.5,-57) X2(67.5,57) Y(-57,67.5)，固定滑块 |
| CPlatformXY1Y2Info::ctor/dtor/GetPlatformType/SetXY1Y2Pos/GetXY1Y2Pos/GetY1Pos/GetY2Pos/GetXPos/ConvertXY1Y2PltfmPosToXYDPltfmPos/ConvertXYDPltfmPosToXY1Y2PltfmPos | 1232–1290 | 缺省 Y1(-78.5,79) Y2(78.5,79) X(70,-78.5) |
| CPlatformX1X2Y1Y2Info::ctor/dtor/GetPlatformType/SetX1X2Y1Y2Pos/GetX1X2Y1Y2Pos/SetEnableRelativeOffset/GetEnableRelativeOffset/GetX1Pos/GetX2Pos/GetY1Pos/GetY2Pos/ConvertX1X2Y1Y2PltfmPosToXYDPltfmPos/ConvertXYDPltfmPosToX1X2Y1Y2PltfmPos | 1293–1374 | 缺省 X1(67.5,-57) X2(-67.5,57) Y1(57,67.5) Y2(-57,-67.5)，相对偏移关 |
| CPlatformDXYInfo::ctor/dtor/GetPlatformType | 1378–1412 | DXY 平台 |
| CCamPlatformInfo::ctor/拷贝ctor/dtor/SetCamNumPlatformType/GetCamNum/GetCamPlatformType/SetCamDirectX/SetCamPlatformAxisDirectX/SetCamDirectY/SetCamPlatformAxisDirectY/GetCamPlatformNum/GetCamPlatformXNum/GetCamPlatformYNum/GetCamDirectX/GetCamDirectY/GetCamPlatformAxisDirectX/GetCamPlatformAxisDirectY | 1415–1545 | 相机平台：缺省 2 相机、固定安装；各相机 X/Y 方向表 |
| CFitPlatformInfo::ctor/拷贝ctor/dtor/GetFitEnable/SetFitPlatformType/SetObjectFitDirectX/Y/X2/Y2/SetTargetFitDirectX/Y/X2/Y2/GetObjectFitDirectX/Y/X2/Y2/GetTargetFitDirectX/Y/X2/Y2 | 1548–1674 | 贴合平台方向（缺省 eDirectNone） |
| CreatePlatformAxisPos / CreateClonePlatformAxisPos / PlatformAxisPosIsEqual（声明，无 VS_ALIGN_API） | 1677–1681 | 工厂/克隆/比较 |
| tagPosPatInfo（整段注释）及对角补偿注释块 | 1688–1751 | 死注释 |

## 工作原理

### 1. 何时走联得协议
- 工作线程每轮调 `ReceiveCommPlcReg`，当平台选项 `m_bEnableCommCustomization` 为真时，用 `AnalyzePlcDoubleWordSysWorkCmdReceived_LianDe` 解析（vsXYDVisionAlign.cpp:6888–6896），线程主体是 `WorkThread_LianDe`（vsXYDVisionAlign_Liande.cpp:25）。
- 文件头注释明确“只针对双字通信进行了修改”（CommProtocolXYDFast_LianDe.cpp:1–2）：几乎所有函数的单字分支（`m_bRegType==FALSE`）为空或注释；解析函数在单字模式直接返回 eCmdUnknow 且 bTriggered=FALSE（5506–5510）。**联得协议 = 双字（32 位有符号整数，每个占 2 个 PLC 字寄存器）**。
- 所有地址 = `m_nPLCBaseRegAddr + atoi("0xxx")`（十进制偏移，单位是 PLC 字寄存器号），例如基址 D1000 时视觉触发位是 D1100–D1101。例外：在线补偿与 CIM 地址是**绝对地址**，不加基址（5782、5838、6142、6205、6260、6286）。
- 字内/双字内的字节序、字序由具体 PLC 协议对象 `m_pCommProRegBase`（三菱 MC、基恩士、欧姆龙 FINS、Modbus 等，见 CBBInclude/CommProReg*.h，归 comm-01）决定，本文件只给出“地址 + int 值序列”。

### 2. 联得寄存器地图（RegisterAddressDef.h:132–163，基址相对，DWORD）

PLC → 视觉（视觉读）：

| 偏移 | 含义 | 来源 |
|---|---|---|
| 0000 | PLC 触发（≠0 即触发；视觉读到后立即写 0） | :73, 5529 |
| 0002 | 指令值 | :74, 5539 |
| 0004 | P1（SNAP 位置号 / FCLB 标定序号 / FSPC 产品号 / FACO 补偿号 / FCHB 位置 / FCCI 源 / MNPS） | 5547 等 |
| 0006 | P2（SNAP 1=对象 2=目标 / FSPC 小品种 / FCCI 目标位置） | 5548 |
| 0008 | P3（SNAP nP3：取料方式/是否对位） | 5549 |
| 0010 | **视觉心跳**（视觉写，PLC 读）；但仍落在 7 DWORD 读窗内，被当成 SNAP 的 nP4 | :136, 5550 |
| 0012 | SNAP nP5 | 5551 |
| 0018 / 0020 / 0022 / 0024 | 当前轴位 X1/X2/Y1/Y2（XYD 平台：X/Y/D）；只读前 3 个 | :137–140, 323–324 |

视觉 → PLC（视觉写）：

| 偏移 | 宏 | 含义 |
|---|---|---|
| 0100 | RREG_VISION_CMD_TRIGGER_EX | 视觉响应触发，写 1；**视觉从不写 0，由 PLC 清** |
| 0102 | RREG_VISION_CMD_DATA_EX | 回显指令值 |
| 0104 / 0106 | RREG_VISION_CMD_P1/P2 | 响应参数，联得各指令一律写 0 |
| 0108 | RREG_VISION_CMD_GETPRODUCT_METHOD | 取料方式（仅拾取；NG 时 0） |
| 0110 | RREG_VISION_CMD_RESULT | 结果码（见 §5） |
| 0112 | RREG_VISION_CMD_EXCHANGE_TRAY | 换盘信号（仅拾取） |
| 0114 | RREG_VISION_CMD_RESERVE1 | 手动搜索弹窗标志 1/0（6100）；7/8 DWORD 响应块会把它覆盖成 0 |
| 0116 | RREG_VISION_CMD_RESERVE2 | 多工位 FALP 第一组序号（4793 的 “RX1−2”） |
| 0118/0120/0122/0124 | RREG_PLATFORM_MOVE_POS_RX1/RX2/RY1/RY2 | XYD：X/Y/D；X1X2Y1Y2：旋转分量 X1/X2/Y1/Y2；拾取 A 组 |
| 0126/0128/0130/0132 | RREG_PLATFORM_MOVE_POS_MX1/MX2/MY1/MY2 | X1X2Y1Y2：平移分量；拾取 B 组（多工位） |
| 0010 | RREG_VISION_CMD_SATUTS_EX = CONNECT_STATUS | 心跳 1/0 交替 |

### 3. 标准（非联得）地址表（同文件，供其他协议复用）
- DWORD（:73–129）：PLC 触发 0000、指令 0002、P1–P5 0004–0012、当前轴 X/Y/D/T 0014/0016/0018/0020、备份 0022–0028、第二组 0030–0036；视觉状态 0048；视觉触发 0050、指令 0052、P1–P5 0054–0062；移动轴 X/Y/D/T 0064–0070、备份 0072–0078、第二组 0080–0086；临时 0100。
- WORD（:227–268）：PLC 触发 0000、指令 0001、P1–P4 0002–0005；当前轴 X/Y/D/T 0006/0008/0010/0012（各占 2 字）、备份 0014–0018；视觉触发 0020、指令 0021、P1–P4 0022–0025；移动轴 0026/0028/0030/0032、备份 0034–0038；状态 0048。
- 读窗大小 `GetReadDataNum()`（CommProtocolXYDFast.cpp:45797）：DWORD 7（带轴位 10）、WORD 6（带轴位 12）。联得读 0000 起 7 个 DWORD = 0000…0012。

### 4. 数值编码（整数化）
- 写：`PackPlcParam(int&, double v, e)`（CommProtocolXYDFast.cpp:7336）：e>0 时 `t = v·10^e`，否则 t=v；`n = (int)(t+0.5)`（t≥0）或 `(int)(t−0.5)`（t<0），即**四舍五入远离零**。整数版（:7322）`n=(int)(n·10^e)`（e>0）。
- 读：`v = n / 10^e`（double，不舍入）（ConvertToPlatformXYDAxisPos，:7060）。
- 指数（CommProtocolProcess.h:21–25 缺省，可在通信参数里改，X 最小 1）：`m_nCommUnitExp=0`（指令值/结果码，仓库内从不改，等于不缩放）、`m_nCommXUnitExp=4`、`m_nCommYUnitExp=4`（mm×10⁴）、`m_nCommDUnitExp=5`（°×10⁵）。
- 参数顺序 `m_eCmdParamOrderType`：eCPOrderYXD 时写入/读出数组下标 0↔1 互换（Y 在前，X 在后，D 仍第三）。

### 5. 指令解析（5495–5701）
步骤：读窗必须恰好 nDataNum 个（否则 unknown）→ `[0]==0` 视为未触发 → `[1]` 与各参数结构的 `m_nCmdVal` 比较（顺序固定）：

| 值 | 名 | 返回 | 参数填充 |
|---|---|---|---|
| 1 | SNAP（显示名 GRAB/FOBC/FTGC） | eCmdLianDeTargetObject | P1=[2], P2=[3], nP3=[4], nP4=[5], nP5=[6]；m_bReadWriteAxisPosWithCmd 时另取末 3 个为轴位→P3/P4/P5 并存 m_CurPlatformXYDAxisPos，失败返回 unknown；m_nPType=8 或 5 |
| 3 | FCLB | eCmdLianDeCalibrate | P1=1，P2=[2]（标定序号），P3–P5=0，m_nPType=m_nPNum=2 |
| 5 | FSPC | eCmdLianDeFSPC | P1=[2]（1 基产品号），P2=[3] |
| 9 | FRST | eCmdLianDeFRST | 无 |
| 11 | FACO（联得） | eCmdLianDeFACO | P1=[2] |
| 13 | FCHB | eCmdLianDeFCHB | P1=[2] |
| 14 | FCCI | eCmdLianDeFCCI | P1=[2], P2=[3] |
| 2 | MNPS | eCmdGetPosMNPS | P1=[2] |
| 12 | FPRD | eCmdLianDeFPRD | 无 |
| 其他 | — | eCmdUnknow（bTriggered 仍为 TRUE） | — |

指令值来源：`CommProtocolProcess.h:608–615`（eCmdTOC_LD=1, Calibrate=3, FSPC=5, FRST=9, FACO=11, FPRD=12, FCHB=13, FCCI=14）与 `eCmdValGetPosMNPS=2`(:415)；结构体缺省在 CommProtocolXYDFast.h:100–260，**无配置项可改**。

### 6. 响应块格式（全部 DWORD）

**7-DWORD 块，起址 0102**（FOBC/FTGC/FALP/FCLB/FSPC/FCHB/FCCI）：
`[0102]=cmd, [0104]=0, [0106]=0, [0108]=取料方式, [0110]=结果, [0112]=换盘, [0114]=0`

| 函数 | cmd | 0108 | 0110 | 0112 |
|---|---|---|---|---|
| FOBC 17 | 1 | 0 | OK 1 / NG 2 / nSuccessPatIndex==2→4 | 0 |
| FTGC 120 | 1 | 0 | 1/2 | 0 |
| FALP 对象 4326 | 1 | PickMode | 1/2 | nExchangeTray |
| FALP 对位 4271 | **11** | PickMode | 1/2 | nExchangeTray |
| FCLB 4160 | 3 | 0 | 1/2；nMoveMode==3 → 3 | 0 |
| FSPC 5331 | **5（硬编码）** | 0 | 1/2 | 0 |
| FCHB 5940 | 13 | 0 | 1/2 | 0 |
| FCCI 5999 | 14 | 0 | 1/2 | 0 |

**8-DWORD 块，起址 0100**（FACO，443/502）：`[0100]=1（触发位同包写）, [0102]=11, [0104..0108]=0, [0110]=结果, [0112]=0, [0114]=0`。结果：OK 1 / NG 2 / bOver==1 → 3。

**1-DWORD**（FRST 5435）：`[0102]=9`，结果位不写。

结果码语义（结合调用方）：1=成功完成；2=失败；3=“需要 PLC 再动一次再触发”（FCLB 未到最后标定点，vsXYDVisionAlign_Liande.cpp:7290–7295；FACO 精度未达标，四轴平台或开了 m_bOneAlignPrecision，:4822–4831）；4=对象拍照空盘（调用方从不传 2，实际不出现）。

### 7. 握手时序
1. 轮询：未收到触发时每 `PLC_QUERY_PERIOD_TIME=80 ms` 读一次 0000 起 7 DWORD（vsBaseVisionAlign.h:39；vsXYDVisionAlign_Liande.cpp:236–239）。
2. `[0]≠0` → 视觉**先**写 0000=0（ClearPlcPlatformTrigger，vsXYDVisionAlign.cpp:42147，用标准 RREG_PLC_CMD_TRIGGER），再执行指令。
3. 执行完写响应：
   - 普通指令：写 7-DWORD 块（0102）→ 写 0100=1（SetVisionPlatformTrigger_LianDe，vsXYDVisionAlign_Liande.cpp:3338）。
   - FALP：写轴位（0118 起 3 DWORD，或多工位 0116 起 4N DWORD）→ 写 7-DWORD 块 → 写 0100=1（:7766–7795、8623–8653）。
   - FACO：写偏移（0118 起 3 或 8 DWORD）→ 写 8-DWORD 块（触发位与结果同一包）（:5641–5700）。
   - FRST：写 0102=9 → 0100=1。
   - 未知指令 / MNPS(2)：工作线程 switch 无对应分支，**不写任何响应**（:620–629）。
4. 0100 由 PLC 读完后自行清零（视觉侧没有任何写 0100=0 的调用）。
5. 每次写都等 PLC 应答，接收超时 `COMM_WAIT_TIME=30000 ms`（vsBaseVisionAlign.h:119）。
6. 心跳：每 `HEART_BEAT_CYCLE_TIME=1500 ms` 翻转 bHeart，在线状态开启时写 0010：bHeart=0→1（eVsConneted），bHeart=1→0（eVsConneted_EX）（vsXYDVisionAlign_Liande.cpp:110–148、9025–9062）；线程挂起时写一次 0、退出时写 0（:670–767）。
7. 手动搜索：定位失败弹窗显示时写 0114=1，结束写 0（:1689–1700、11281）。

### 8. 视觉下发轴位（MMVA / FACO / FALP）

**MMVA（2184–3021）**——联得版只做一件事：把目标轴位写到 0118 起；没有指令码、没有触发位、不等到位（调用方 CommuciateDrivePlatformAxisMove_LianDe 里写指令和查询运动完成的代码全注释，vsXYDVisionAlign_Liande.cpp:3646–3700）。只用于标定（vsXYDVisionAlign.h:774 注释）：FCLB 每步拍完→写下一标定位到 0118→回 FCLB 结果 3→PLC 走到位后再触发 FCLB（:6782–6829 与 7290）。`m_bReadWriteAxisPosWithCmd` 为真时改走标准 `PackPlcWriteDrivePlatformMove`（:3610–3626，不在本分片）。

按中间平台类型 `m_eMidPlatformType`（m_pMidPlatformInfo 为空按 XYD）：
- XYD / 其他：`[X,Y,D]`（YXD 序为 `[Y,X,D]`），绝对值，忽略 pPre。
- XY1Y2：`(Y1,Y2,X)=C₂(X,Y,D)`，写 `[X, Y1, Y2]`；有 pPre 时减去前一位置的换算值（相对量）。
- X1X2Y：`(X1,X2,Y1)=C₁(X,Y,D)`，写 `[X1,X2,Y1]` 3 DWORD；另算 `Y2 = −2Y₀−Y1`（Y 方向 +1）或 `2Y₀−Y1` 但不发送；同时写 test.txt 日志。
- X1X2Y1Y2：旋转 `(X1A,X2A,Y1A)=C₁(0,0,D)`、`Y2A=−Y1A`；平移 `(X1,X2,Y1)=C₁(X,Y,0)`、`Y2=Y1`；有 pPre 时各自减去前值；写 8 DWORD `[X1A,X2A,Y1A,Y2A,X1,X2,Y1,Y2]`。
  （C₁/C₂ = CPlatformX1X2YInfo / CPlatformXY1Y2Info 的 ConvertXYDPltfmPosTo…，UVW 运动学见 alignlib-01/02。）

**FACO 偏移（603–1009）**：pPlatformXYDAixisPos 为空或无中间平台信息 → 直接写 platOffset `[ΔX,ΔY,ΔD]`（**相对偏移**）。否则令 E=传入轴位、S=E−offset：
- XYD：同上写偏移。XY1Y2：写 `C₂(E)−C₂(S)` 的 `[X,Y1,Y2]`。X1X2Y：写 `C₁(E)−C₁(S)` 的 `[X1,X2,Y1]`（3 DWORD）。
- X1X2Y1Y2：旋转差 `C₁(0,0,D_E)−C₁(0,0,D_S)`、`Y2r=−Y1r`；平移差 `C₁(X_E,Y_E,0)−C₁(X_S,Y_S,0)`、`Y2t = −2ΔY−Y1t`（YCoordType=+1）否则 `2ΔY−Y1t`；写 8 DWORD；pUVW 回填 m_d1..4（平移）、m_rd1..4（旋转）。

**FALP 轴位（4421–4778）**：写**绝对**目标 `[X,Y,D]`；bResult 为假或无中间平台 → 原样 XYD；XY1Y2 → `[X,Y1,Y2]=C₂`；X1X2Y → `[X1,X2,Y1]=C₁`；X1X2Y1Y2 无专门分支，按 XYD 发。
**多工位 FALP（4780–4974）**：起址 0116，第 i 组 `[i+1, X, Y, D]`（YXD 序 `[i+1, Y, X, D]`），共 4N DWORD；N=2 时恰好 0116=1, 0118–0122=A, 0124=2, 0126–0130=B，与地址表注释“拾取 A/B”吻合。

### 9. 读当前轴位（311–439）
读 0018 起 3 DWORD → `ConvertToPlatformXYDAxisPos`：XYD 直接 ÷10^e；XY1Y2/X1X2Y 先当作 (Y1,Y2,X)/(X1,X2,Y) 再逆运动学；X1X2Y1Y2 取 X1,X2,Y1 且 Y2 置 0 再逆解（CommProtocolXYDFast.cpp:7212–7246）。传入 pUVW 时另存原始值：m_d1=r0/10^X，m_d2=r1/10^Y，m_d3=r2/10^Y（382–389）。

### 10. 在线补偿（AOI）（5766–5853）
- 从绝对地址 `m_nOnlineOffsetDataRegAddr`（缺省 300，vsVisionAlignDef.h:1816；寄存器地址设置对话框可改）读 13 DWORD，**无论单双字一律按双字**。
- `[0]` 原样作触发标志；`[1..12]` 全部 ÷10^XUnitExp（角度也用 X 指数）。调用方 `[0]==0` 不处理，否则去掉 [0] 并写 `[addr]=0` 清触发（vsBaseOnlineOffset.cpp:279–286；清零被连发两次，:294–315）。

### 11. CIM 数据（6135–6305，地址绝对，缺省 CommProtocolProcess.h:683–690）
- XYD 精度（缺省 5200）、TOL（5300）：每个 float 按 IEEE-754 取 `u_Int16[0]`（低 16 位）、`u_Int16[1]`（高 16 位），再补 1 个 0 → 每值占 3 个**单字**寄存器（`eDataInt16`），即 `[lo, hi, 0, lo, hi, 0, …]`。注释：PLC 端 CIM 地址不连续，两两间隔一个寄存器（6143）。
- 产品序号（5600）：1 个 DWORD。
- 版本（5700）：字符串每 2 字符一个寄存器，寄存器数 `(len+1)/2`，`eDataChar`。

### 12. 显示串（PackRe*，“无协议，用于主界面通信信息显示”）
仅给界面看，不上线。格式 `m_strHead + 名 + 分隔 + 参数… + m_strTail`，参数用 `PackParam`（按 m_nCommDataLenType 定长/实长）。FACO 类：7 个头参数（第 4 个为结果）+ 3 或 8 个轴参数；FALP：10 个；多工位 FALP：6 个头 + 每组 4 个。

### 13. 平台基础类型要点（vsAlignToolDef.h）
- `CCoordPos`：主点 (X,Y,角°) + 4 个辅助点；Offset 同步平移所有点；Map/InvMap 走 sc2XformLinear。
- 方向枚举：`eDirectNegative=-1, eDirectPositive=1, eDirectNone=2`；算法假想坐标为左手系（X 右、Y 下、顺时针为正，:352–358）。
- `CPlatformXYDInfo` 缺省：X=+1、Y=−1、D=−1、直驱、旋转中心到电机轴 100 mm（:948–959）。
- `CPlatformUVWAxisPos`：联得四轴分开下发时 m_d* 为平移量、m_rd* 为旋转量（:402–424）。

## 接口与调用关系
- 本范围调用：`CCommProRegBase::PackWriteRegInfo / PackReadRegInfo / AnalyzeAswReadReg / PackWriteRegInfo_Template`（CBBInclude/CommProRegBase.h:83–119）；`CCommProtocolXYDFast::PackPlcParam / PackParam / ConvertToPlatformXYDAxisPos / GetReadDataNum / TransAxisCmdData / SetWriteRegTranslateResultInfo / SetReadRegTranslateResultInfo / SetAnalyzeAswReadRegTransInfo`（CommProtocolXYDFast.cpp）；`CPlatformX1X2YInfo::ConvertXYDPltfmPosToX1X2YPltfmPos`、`CPlatformXY1Y2Info::ConvertXYDPltfmPosToXY1Y2PltfmPos`（vsAlignTool10/vsAlignToolDef.cpp:49、102）；`DataTypeConvert` 联合体（CommProRegBase.h:46）。
- 调用本范围：
  - `vsXYDVisionAlign.cpp:6891` → AnalyzePlcDoubleWordSysWorkCmdReceived_LianDe；`:39159/39190` → 读轴位；`:62162` → 心跳。
  - `vsXYDVisionAlign_Liande.cpp`：ReportObjectSearchResultFOBC_LianDe(1885)、ReportTargetSearchResult_LianDe(3294)、SetVisionPlatformTrigger_LianDe(3338)、CommuciateGetPlatformAxisAbsPos_LianDe(3379)、CommuciateDrivePlatformAxisMove_LianDe(3589)、ReportAlignResultFACO_LianDe(5641)、ReportAlignResultFACOOver_LianDe(5715)、ReportCalibResult_LianDe(7282)、ReportObjectSearchResultFALP_LianDe(7711)、ReportAlignResultFALP_LianDe(7752)、ReportAlignResultMultiFALP_LianDe(8603)、ReportSetProductIndexFSPC_LianDe(8875)、ReportResetResult_LianDe(8970)、SendCommConnectStatus_LianDe(9025)、ReportAlignResultAfterGrabOver_LianDe(10284)、ReportInspectResultFCHB_LianDe(11080)、ReportCopyCalibrateInfoFCCI_LianDe(11241)、SetPlcManualSearch_LianDe(11281)，以及 CIM 发送。
  - `vsBaseOnlineOffset.cpp:233/256/301` → 在线补偿三函数。
  - 无外部调用者：PackPlcWriteSetPlcCmdAlignTrigger_LianDe；PackPlcWriteDrivePlatformMove_LianDe 两个重载（唯一调用处 vsXYDVisionAlign_Liande.cpp:3649 已注释）；TestLogRecord 只被本文件 MMVA 的 X1X2Y / X1X2Y1Y2 分支调用（2488、2612、3905）。

## 复刻要点
1. 仅双字；地址 = 基址 + 十进制偏移；在线补偿与 CIM 用绝对地址。
2. 轮询读 0000 起 **7 个** DWORD；`[0]≠0` 即触发；**先写 0000=0 再干活**；未知指令与 MNPS 不回任何东西。
3. 响应写序必须一致：数据块先、0100=1 后（FACO 例外：轴位包 → 含触发位的 8 DWORD 包）。0100 不由视觉清零。
4. 回显的指令值不总等于请求值：FALP 对位结果回 **11**；“拍照后直接对位”（SNAP 流程）走 FACO 写法也回 **11**；FSPC 回硬编码 5；FRST 只回 0102=9、0110 不动。
5. 7-DWORD 块和 8-DWORD 块会把 0114（手动搜索标志）、0112 一并写 0。
6. 整数化：`round_half_away_from_zero(v·10^e)`，缺省 X/Y 指数 4、D 指数 5；e≤0 时不缩放；指令/结果值不缩放。
7. XYD 首期：FACO 写**相对偏移** `[ΔX,ΔY,ΔD]` 到 0118/0120/0122；FALP 写**绝对**目标；MMVA 写**绝对**目标（XYD 忽略 pPre）；YXD 序时前两项互换。
8. MMVA 无握手：Quartz 要“下发目标轴位、等到位再拍”，在联得兼容模式下只能复刻“写 0118 → 回 FCLB 结果 3 → 等 PLC 再触发”的节拍。
9. 心跳 0010：1.5 s 翻转 1/0；挂起/退出写 0。
10. 多工位 FALP：起址 0116，组格式 `[序号(1 基), X, Y, D]`。
11. CIM float：低字在前、高字在后、再补 0；产品序号 1 DWORD；版本 2 字符/寄存器。

## 疑点与缺陷
1. **0010 双重身份**：心跳地址(:136) 落在 PLC 指令读窗内，SNAP 的 nP4 读到的是心跳值（5550）；AfterGrabOver 显示串把 nP4 当参数显示（1815）。
2. **m_bReadWriteAxisPosWithCmd 与联得不兼容**：读窗变 10 时轴位取 [7..9]=0014/0016/0018，而联得轴位在 0018/0020/0022（5554–5556 vs :137–139）。
3. **0100 冲突**：标准表把 0100 定为视觉临时寄存器(:129)，联得把它当响应触发(:143)。
4. 头文件注释与宏值错位：X1_EX 宏 "0018" 注释写 0016~0017，其余同样差 2（:137–140）。
5. **X1X2Y1Y2 类型双关**：m_pMidPlatformInfo 实为 CPlatformX1X2Y1Y2Info（CommProtocolProcess.cpp:118–121），却被强转为 CPlatformX1X2YInfo*（871、1261、2523…）。按 MSVC x64 布局推断：m_YPos 实际取 m_Y1Pos，`m_nPlatformUVWSliderType` 实际取 m_Y2Pos.m_dPosX 的低 4 字节（缺省 −57.0 恰为 0），非“整”数坐标会读出垃圾滑块类型。
6. **XY1Y2 前值换算参数顺序错**（2300）：签名输出为 (Y1,Y2,X)，这里传 (dPreX1,dPreY1,dPreY2)，相对量变成 X−Y1pre 等。同函数的其他重载（3148、3439、3805）顺序是对的。
7. MMVA 的 X1X2Y1Y2：PLC 写入用 `Y2=Y1`（2541），显示串用 `±2Y₀−Y1`（3949–3956），两者不一致；显示串 4146–4147 第 4、5 个参数之间少一个分隔符。
8. **返回值类型混用**：BOOL 函数里 `return eAswUnkown;`（=5，真值）（2186–2194、3031–3034），空指针或非 XYD 时返回“成功”且 strInfo 为空；ConvertToPlatformXYDAxisPos 同病。
9. 多工位 FALP 的 UVW 分支单位指数错：XY1Y2 的 Y2、X1X2Y 的 X2/Y1 用了 Y/D 指数（4882–4886、4919–4923）。显示串 FALP 的 XY1Y2/X1X2Y 分支写进 strParam[1..3]，覆盖了头参数（5250–5285）。
10. PackPlcWriteDrivePlatformMove_LianDe 带轴位重载（3024–3633）：总缓冲长度 GetReadDataNum()−1 = 6 或 9（X1X2Y1Y2 再 +1），TransAxisCmdData(…,3/4) 要求长度恰为 3/4，且未开 m_bReadWriteAxisPosWithCmd 时直接 FALSE（CommProtocolXYDFast.cpp:45823 起），所以必返回 FALSE；X1X2Y1Y2 也无对应 case。标注“暂未修改 不使用”。
11. FOBC 结果 4（空盘）不可达：调用方不传 nSuccessPatIndex（vsXYDVisionAlign_Liande.cpp:1896）；FCHB 传入的 nSuccessPatIndex+1 被忽略。
12. 单字分支：PackPlcGetPlatformAbsPos_LianDe 单字为空却返回 TRUE（335–338），对应解析分支却按单字地址解析（402–438）。
13. AnalyzeAswPlcGetGetPlatformAbsPos_LianDe 中 nRegAdrr 计算后未用；pUVW 第 2/3 值统一用 Y 指数。
14. 在线补偿读按双字，翻译信息却用 m_bRegType（5788）；12 个数据全用 X 指数，含角度时需注意。
15. TestLogRecord 在 MMVA 关键路径同步写 D 盘文件，且路径写死；CIM 函数无谓 new/delete 联合体；int16 推入 vector<int> 会符号扩展（6165–6176），是否截断取决于模板实现。
16. vsAlignToolDef.h：`CCoordPos::SetAuxPos` 越界判断用 `>` 而非 `>=`（150、163），index==4 会越界写；5 参构造忽略 dLineAngle1/2（84）；`CFitPlatformInfo::m_bEnableFit` 从未初始化、拷贝构造也不拷（1551–1574、1664）；ToString 用 `.at(it)` 固定循环 4 次。CreatePlatformAxisPos 等三函数声明缺 VS_ALIGN_API（1677–1681）。
17. vsAlignBase.h 的 `#pragma pack(push,8)` 在 include vsAlignToolDef.h 之后，后者的类布局不受该 pack 约束（4、7）。
