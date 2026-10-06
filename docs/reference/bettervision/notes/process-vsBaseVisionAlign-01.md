# process-vsBaseVisionAlign-01 视觉对位基类（第 1/6 段：线程/图像读写/构造析构/通信收发与日志/WorkStationConfig.xml 持久化）

> 范围：`VisionASM10/vsBaseVisionAlign.cpp` 第 1–11976 行（全文 59357 行的第 1 段），已逐段读完。
> 结论先行：**本段不含任何 PLC 指令（FTGT/FOBJ/FACO/FALG/FAAL/FCLB/FCBS/FALP/FGLU/FCHB/FWEL…）的执行流程**。
> 本段提供的是指令处理共用的底座：①通信收发包装 `SendCommInfo/ReceiveCommInfo(2)`（含「发前清收缓冲」「发送延时」「接收延时」时序）；②三类通信日志（原始帧/寄存器译文/指令译文）与 `PackRece/SendTranslateInfo` 的指令译文格式；③工位配置文件 `WorkStationConfig.xml` 的完整读写（含寄存器首地址、整数化倍率 `CommX/Y/DUnitExp`、精度/补偿/行程限位、回复标志 `RePlcSymbol` 等指令处理要读的键）；④模板库加载/保存线程。
> 指令本身的执行在 `vsXYDVisionAlign.cpp`（见「接口与调用关系」）。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| `#ifdef _DEBUG … THIS_FILE / DEBUG_NEW` | 23–27 | MFC 调试 new 宏 |
| `vcBaseVisionAlign::InitSearchToolRepositoryThread` | 35–75 | 线程：按 `Pos%d_M%d` 目录逐个候补模板建工具并 `LoadModelFromFile` |
| `vcBaseVisionAlign::SaveSearchToolRepositoryThread` | 78–116 | 线程：逐个已改动模板 `SaveModelToFile`，空工具则删目录 |
| `VCRemoveFile`（全局） | 118–126 | 文件 > 5,000,000 字节就删除（日志滚动） |
| `CImageFormatTransfer::Read(…, scImageGray&, …)` | 128–178 | 按 bmp/jpeg/png 读灰度图 |
| `CImageFormatTransfer::Read(…, scImageRGB&, …)` | 180–230 | 同上，读 RGB |
| `CImageFormatTransfer::Read(…, cpImage&, …)` | 232–282 | 同上，读 cpImage |
| `CImageFormatTransfer::Write(…, const scImageGray&, …, nQuality)` | 284–334 | 写灰度图（jpeg 用 nQuality） |
| `CImageFormatTransfer::Write(…, const scImageRGB&, …)` | 336–386 | 写 RGB |
| `CImageFormatTransfer::Write(…, cpImage&, …)` | 388–438 | 写 cpImage |
| 静态成员 `vcBaseVisionAlign::m_ShareCommInfoArray` | 442 | 跨工位共享通信信息表（定义） |
| `vcBaseVisionAlign::vcBaseVisionAlign` | 444–706 | 构造：成员缺省值、临界区、手动触发事件 |
| `vcBaseVisionAlign::~vcBaseVisionAlign` | 708–923 | 析构：停相机、释放位置/通信/平台/对位工具/临界区 |
| `vcBaseVisionAlign::DestroyWorkThread` | 925–928 | 空函数 |
| `vcBaseVisionAlign::ReceiveCommInfo2` | 930–1007 | 接收（带「前一帧」strFrontInfo）+ 日志 |
| `vcBaseVisionAlign::ReceiveCommInfo` | 1010–1069 | 接收（或 bReset 清缓冲）+ 接收延时 + 日志 |
| `vcBaseVisionAlign::SendCommInfo` | 1071–1125 | 发送：PLC 协议先清收缓冲 → 发送延时 → SendData → 日志 |
| `vcBaseVisionAlign::ShowOriginalCommCommandInfo` | 1127–1179 | 原始帧日志：界面显示 + 落盘（通信状态帧单独文件） |
| `vcBaseVisionAlign::ShowTranslateCommCommandInfo` | 1181–1213 | 指令译文日志 |
| `vcBaseVisionAlign::ShowRegisterCommCommandInfo` | 1215–1273 | 寄存器读写译文日志（仅 PLC 协议） |
| `vcBaseVisionAlign::ShowAlignResultInfo` | 1275–1284 | 对位结果历史日志 |
| `vcBaseVisionAlign::PackReceTranslateInfo` | 1286–1347 | 把收到的寄存器指令拼成 `STX CMD n… d…ETX` 译文 |
| `vcBaseVisionAlign::PackSendTranslateInfo` | 1349–1410 | 把回复拼成 `CMD n… d…` 译文 |
| `vcBaseVisionAlign::SetPlatformInfo` | 1413–1435 | 用传入 XYD 平台信息重建 m_pPlatformInfo |
| `vcBaseVisionAlign::GetPlatformInfo` | 1437–1445 | 取对位平台信息 |
| `vcBaseVisionAlign::SetCamPlatformInfo` | 1448–1457 | 拷贝设置相机平台信息 |
| `vcBaseVisionAlign::GetCamPlatformInfo` | 1460–1468 | 取相机平台信息 |
| `vcBaseVisionAlign::SetFitPlatformInfo` | 1471–1480 | 拷贝设置贴合平台信息 |
| `vcBaseVisionAlign::GetFitPlatformInfo` | 1483–1491 | 取贴合平台信息 |
| `vcBaseVisionAlign::VisionAlignLogRecord` | 1494–1532 | 追加一行带时间戳的文本日志 |
| `vcBaseVisionAlign::LoadVisionASMConfig` | 1535–4634 | 启动总加载：建目录、读整个 WorkStationConfig.xml、末尾回写 |
| `vcBaseVisionAlign::SaveVisionASMConfig` | 4636–6743 | 从空文档重写整个 WorkStationConfig.xml |
| `vcBaseVisionAlign::LoadPlatformInfo` | 6746–6896 | 只读 `PlatInfo`（严格：缺键即失败） |
| `vcBaseVisionAlign::SavePlatformInfo` | 6898–7012 | 只改写 `PlatInfo` |
| `vcBaseVisionAlign::LoadMidPlatformInfo` | 7015–7057 | 按中间平台类型分派 4 种 Load |
| `vcBaseVisionAlign::SaveMidPlatformInfo` | 7059–7099 | 按类型分派 Save（有缺 break 缺陷） |
| `vcBaseVisionAlign::LoadMidPlatformXYDInfo` | 7101–7249 | 读 `PlatXYDInfo` |
| `vcBaseVisionAlign::SaveMidPlatformXYDInfo` | 7251–7363 | 写 `PlatXYDInfo` |
| `vcBaseVisionAlign::LoadMidPlatformXY1Y2Info` | 7365–7557 | 读 `PlatXY1Y2Info` |
| `vcBaseVisionAlign::SaveMidPlatformXY1Y2Info` | 7559–7693 | 写 `PlatXY1Y2Info` |
| `vcBaseVisionAlign::LoadMidPlatformX1X2YInfo` | 7695–7886 | 读 `PlatX1X2YInfo` |
| `vcBaseVisionAlign::SaveMidPlatformX1X2YInfo` | 7888–8022 | 写 `PlatX1X2YInfo` |
| `vcBaseVisionAlign::LoadMidPlatformX1X2Y1Y2Info` | 8024–8243 | 读 `PlatX1X2Y1Y2Info` |
| `vcBaseVisionAlign::SaveMidPlatformX1X2Y1Y2Info` | 8245–8408 | 写 `PlatX1X2Y1Y2Info` |
| `vcBaseVisionAlign::LoadCamPlatformInfo` | 8410–8648 | 读 `CamPlatInfo`（相机轴/相机所在平台轴方向） |
| `vcBaseVisionAlign::SaveCamPlatformInfo` | 8650–8842 | 写 `CamPlatInfo` |
| `vcBaseVisionAlign::LoadFitPlatformInfo` | 8845–9016 | 读 `FitPlatInfo`（贴合轴方向） |
| `vcBaseVisionAlign::SaveFitPlatformInfo` | 9018–9150 | 写 `FitPlatInfo` |
| `vcBaseVisionAlign::LoadCommInfo` | 9152–9532 | 读 `CommParamInfo0/1`（串口/网口、寄存器首地址） |
| `vcBaseVisionAlign::SaveCommInfo` | 9534–9839 | 写 `CommParamInfo0/1` + git 提交 |
| `vcBaseVisionAlign::LoadCommOptionInfo` | 9841–9934 | 读 `CommOptionInfo`（延时/超时/重发/单位幂） |
| `vcBaseVisionAlign::SaveCommOptionInfo` | 9936–10044 | 写 `CommOptionInfo` + git 提交 |
| `vcBaseVisionAlign::LoadCameraInfo` | 10046–10386 | 读 `CamParam`（严格版） |
| `vcBaseVisionAlign::SaveCameraInfo` | 10388–10666 | 写 `CamParam` + git 提交 |
| `vcBaseVisionAlign::LoadPosInfo` | 10668–10774 | 读 `PosInfo`（有字段错配缺陷） |
| `vcBaseVisionAlign::SavePosInfo` | 10776–10869 | 写 `PosInfo` + git 提交 |
| `vcBaseVisionAlign::LoadImageRoiInfo` | 10871–11075 | 读 `CamDisp`（镜像/旋转/Gamma/十字/预处理） |
| `vcBaseVisionAlign::SaveImageRoiInfo` | 11077–11247 | 写 `CamDisp` + git 提交 |
| `vcBaseVisionAlign::LoadDataRecordInfo` | 11249–11574 | 读 `LogParam` 并切换按日期分目录/清理线程 |
| `vcBaseVisionAlign::SaveDataRecordInfo` | 11576–11895 | 写 `LogParam` + git 提交 |
| `vcBaseVisionAlign::LoadAlignerTypeInfo` | 11897–（续入分片 02） | 读 `AlignerTypeInfo` 各对位方式开关；本段读到 4Vs4 结束处 |

## 工作原理

### 1. 模板库加载/保存线程（35–116）
- 模板目录：`<m_strPatternsDir>\Pos{nPosIndex}_M{i}`，i 为候补模板序号 0…`m_nCandidateModelsNum-1`（35:46–47, 78:95–96）。
- 加载：仅处理 `m_vbSearchToolChanged[i]==true` 的项（42–45）；`CBaseSearchTool::GetSearchToolTypeFromFile(dir)` 取工具类型 → `m_pBaseVisionAlign->CreateSearchTool(type,&p)` → `p->LoadModelFromFile(dir)`；任一步失败 `delete` 并记 `false`（50–69）；成功写入 `m_vpAlnSearchToolRepo[i]`（71）。线程尾 `SetIsInitTimeOut(false)` 作为「按时完成」标志（73），调用方据此判断超时。
- 保存：仅已改动项；工具非空 → `SaveModelToFile`，结果与 `AllSearchToolSaveResult` 做逻辑与累计（101–105）；工具为空 → `RemoveDirectoryPro(dir)` 删除该候补目录（109）。尾部 `SetIsSaveTimeOut(false)`（114）。
- 复刻：模板以「位置×候补」二维组织，按改动位增量加载/保存，并有超时看门狗。

### 2. 图像读写 `CImageFormatTransfer`（128–438）
六个重载结构完全一致：`eBmp`/default 走 `scDIB::Init/GetImage|Write`，`eJpeg` 走 `scJpeg::Read/Write(path,img,nQuality)`（缺省 100），`ePng` 走 `scPng`。失败返回 false。用于存图/VDB（`LogParam.ImageFormat/ImageQuality`）。

### 3. 构造与析构（444–923）
- 构造关键缺省（444–706）：`m_nAlignTime=1`、`m_bAutoAlign=FALSE`（613/612）；`m_nMutiTargetCurIndex=0`（549）；`m_nCheckTarget/ObjectDistanceIndex=0`（512–513）；`m_nAlignType=-1`、`m_nOffsetIndex=0`（637–638）；`m_nManualSearchMarkMode=eNoSearch`，手动搜索索引 -1（545–547）；`m_bExecuteGitCommit=TRUE`（667）；`m_bSetTriggerModeToGrab=TRUE`（671）；`m_bOMLCommShakeHands=false`（675）；手动触发指令事件 `m_hManualTriggerCmdEvent=CreateEvent(自动复位, 初始无信号)`、`m_strManualTriggerCmd=""`、`m_bManualTriggerCmdEnable=false`（677–679）；VDB 存图线程初始「退出+挂起」（682–686）；`m_nBendInspectPlatfromIndex=0`（705）；系统/平台/功能号 `m_nSystemNo_EX=m_nPlatformNo_Ex=m_nFunctionNo_Ex=1`（615–617）。
- 临界区：资源、通信、报警、精度、最大时间、补偿、对位检查、多通信（20230524 双通信）、状态栏（582–595）。
- `m_strEXEDir` = exe 所在目录（557–560）。
- 析构顺序：冻结全部相机 → 逐相机 `DestroyCamera/UninitCamera` → 逐位置 `UninitPos` → `DeleteCommInfo(0/1)` → 删平台/中间平台/相机平台/贴合平台信息 → 释放标定 Mark 像点表 `m_vpmpCalibMarkImagePos`、`m_vvpMarkImagePos` → `UnInit*AxisPos`（目标/对象/相机轴/十字基准）→ `UninitComm(0)`，若 `m_bEnableMultiComm` 再 `UninitComm(1)` → `UnInitAlignTool` → 删临界区 → 删系统平台/定位工具/对位方式信息 → `m_pVisionASMConfig->DeleteTree()` 后删除（710–921）。

### 4. 通信收发包装（930–1125）——指令处理共用时序
通道：`m_CommObj[nCommIndex]`，nCommIndex ∈ {0,1}（1 为第二通信口，`m_bEnableMultiComm`）。每个对象含 `m_pComm`、`m_CommStatus`、`m_XYDCommProtocol`、三套日志器。

**接收 `ReceiveCommInfo(idx, str, bReset, bLog, bCommStatus)`（1010–1069）**
1. `m_pComm==NULL` → FALSE。
2. 若本工位是共享通信的「目标方」(`GetShareCommType()==eShareCommTar`)，或开启 `m_bEnableMultiCommShare` 且 idx==1，则每次先 `InitComm(idx)`（重新挂到共享源通信对象）（1018–1027）。
3. `bReset==TRUE`：仅 `ClearRecievedData()` 清接收缓冲，返回 TRUE（1029–1036）。
4. `m_CommStatus = m_pComm->RecieveData(str)`；非 `eCommSucceed` → FALSE（1040–1044）。
5. 若系统选项 `m_bCommRecDelayEnable`，`Sleep(m_nCommRecDelayTime)` 毫秒（接收后延时）（1047–1050）。
6. 日志：前缀 `"输入:"` + `"%02d-%02d-%03d "`（分-秒-毫秒）+ 原文，写原始帧日志；再写寄存器译文日志（1053–1066）。

`ReceiveCommInfo2`（930–1007）同上，但调用 `RecieveData2(str, strFrontInfo)`；`strFrontInfo` 非空时先把它按同样格式记一条（980–987），无接收延时以外差异（同样有延时）。

**发送 `SendCommInfo(idx, str, bLog, bCommStatus)`（1071–1125）**
1. 同接收第 1、2 步。
2. **若为 PLC 寄存器协议（`IsPlcProtocolType()`），发送前先 `ReceiveCommInfo(idx,tmp,TRUE…)` 清空接收缓冲**（1090–1094）——防止上一轮残留应答被误当本轮应答。
3. `GetCommOptionInfo` → `m_nCommDelay>0` 则 `Sleep(m_nCommDelay)`（发送前延时，ms，XML `CommDelay`，缺省 0）（1096–1101）。
4. `m_pComm->SendData(str)` 失败 → `m_CommStatus=eCommUnConnect`，返回 FALSE（1112–1116）。
5. 日志前缀 `"输出:"`，同格式（1104–1122）。注意时间戳取在发送前（1107–1110）。

### 5. 通信日志三件套（1127–1284）
- **原始帧** `ShowOriginalCommCommandInfo`：`m_nShowRunCommandDetail==1` 时上界面；`DataRecord.m_bCommunication`（XML `LogParam/CommEnabled`）为真时落盘。`bCommStatus==TRUE`（通信状态/心跳帧）写独立文件 `…_CommStatus`（20250402 分离）（1160–1173）。落盘调用模式恒为先 `SaveLogRecord("",FALSE)` 再 `SaveLogRecord(str,TRUE)`。
- **寄存器译文** `ShowRegisterCommCommandInfo`：仅 PLC 协议；向 `m_XYDCommProtocol.GetTranslateResultInfo(s,TRUE)` 取「读寄存器,地址:100-113,字类型:双字,个数:7」之类译文，空则不记（1229–1238）。
- **指令译文** `ShowTranslateCommCommandInfo`：由下面两个 Pack 函数调用。
- 对位结果 `ShowAlignResultInfo`：`m_cLogAlignPastInfo` 显示+落盘（1275–1284）。

**指令译文格式（复刻日志/调试器时照抄）**（1286–1410）
- 收：`"输入:" + 时间 + "\x02" + CMD + " " + ints + doubles + "\x03"`；ints 以 `%d`、空格分隔；doubles 每个 `%.5f`、**每个前面带一个空格**（含第一个，1335）。
- 发：`"输出:" + 时间 + CMD + " " + ints + doubles`（STX/ETX 被注释掉，1364–1365, 1404–1406）。
- 只在 PLC 协议下记录（1288–1291, 1351–1354）。
- 实样（`Bin/x64/VSLog/WS0/AlignProcess/TranslateCommInfo.txt`）：`输入:41-19-301 \x02FCLB 1 1\x03`、`输入:41-19-323 \x02MNPS 0 0.00000 0.00000 0.00000\x03`（=ints[0] + 3 个 double），与上式逐字一致。同一时刻原始帧为 Keyence 上位链路 `RDS DM00100.H 0014`（读 DM100 起 14 字=7 双字），寄存器译文 `读寄存器,地址:100-113,字类型:双字,个数:7`，应答数据 `1,10,1,1,0,0,0`，随后 `WRS DM00100.H 0002 0000 0000`（把触发双字清 0）。说明 PLC 轮询口 = `RegAddress`（WS0=100）。

### 6. 文本日志 `VisionAlignLogRecord`（1494–1532）
先 `VCRemoveFile`（>5,000,000 B 即删整文件，非滚动截断）；时间前缀 `"[%02d_%02d_%02d_%02d_%02d_%03d]"`=月_日_时_分_秒_毫秒（bLogTimeEnable 可关）；`fopen(path,"a+t")` 追加一行。

### 7. 启动加载 `LoadVisionASMConfig`（1535–4634）
前置：`m_pVisionASMConfig/m_pPlatformInfo/m_pDlgSearchToolInfo/m_pAlignerTypeInfo` 非空，`m_strPlatformDetailSavePath` 非空，否则 FALSE（1537–1561）。

**目录（不存在则建，失败弹框返回 FALSE）**（1578–1756）：
- `<exe><PlatformDetailSavePath>`（如 `\VSConfig\WS0`）；
- `<exe>\VSLog`；`m_strDataRecord=<exe>\VSLog\<WSn>`（取 SavePath 最后一级，1632）；
- `<DataRecord>\VDB文件`、`\Image文件`、`\AlignProcess`、`\AlignTool`。
- 二维码上传保存路径 `m_stUploadData.strSavePath=m_strDataRecord`（1761）。
- 配置文件 `m_strConfigPath=<exe><SavePath>\WorkStationConfig.xml`（1762）。

**文件缺失或根元素不是 `WorkStationConfig`**（1773–1902）：要求平台类型为 XYD（否则 FALSE）；新建缺省 XYD 平台、按 `SysPlatformInfo.m_eMidPlatformType` 新建中间平台（XYD/XY1Y2/X1X2Y/X1X2Y1Y2，未知按 XYD）；相机平台按 `m_eCamPlatformType` 设方向（SepX/SepXY 各轴 `eDirectPositive`，Fix/ShareX 无，其它类型 FALSE）；新建贴合平台；两路通信按 `m_CommParamInfo[i].m_eCommType` 建串口/网口参数；缺省 `CCommOptionInfo`；`m_vPosInfo/m_vImageRoi` 推入 `m_nPositionNum` 个、`m_vCameraParam` 推入 `m_nCamNum` 个缺省值。之后弹「是/否」框：选「否」→ `exit(0)`；选「是」继续（4601–4627）。

**正常读取**（1903–4596），1 级 `WorkStationConfig` 下依次（键表见 §9）：PlatInfo → Plat*Info（中间平台）→ CamPlatInfo → FitPlatInfo → CommParamInfo0/1 → CommOptionInfo → CamParam → PosInfo → CamDisp → LogParam → AlignerTypeInfo → SearchToolParam → PlatformOptionInfo → PlatformLayoutInfo → AuthorizeManagement。缺键一般保持结构体缺省值（非严格）。最后 `UpdateDataRecordTxtAddr()`（4598）并**无条件 `SaveVisionASMConfig()` 回写**（4631）——启动后文件总会被规范化重写一次，缺失键以缺省值补齐。

### 8. 规范重写 `SaveVisionASMConfig`（4636–6743）
`SetDoc("")` 从空文档写，顺序同上；平台必须为 XYD，中间平台指针类型须与 `SysPlatformInfo.m_eMidPlatformType` 一致，相机平台 `GetCamNum()==m_nPositionNum` 且类型一致，`m_pCommParam[i]->GetCommType()==m_CommParamInfo[i].m_eCommType`，任一不符 `return FALSE` 且**不写文件**（4671–4711, 5007–5011, 5157–5160）。最后 `Save(m_strConfigPath)`（6731）。

单节读写函数（6746–11895）模式统一：`Load` 文件 → `ResetDocElemPos` → 找 `WorkStationConfig` → 进入目标节逐键 `FindElem/Get` 或「找不到就 `AddElem`」后 `SetElemData` → `Save`；每步 `AlignXmlLog(函数名,"Load:/Save:"+路径,结果)`。`SaveCommInfo/SaveCommOptionInfo/SaveCameraInfo/SavePosInfo/SaveImageRoiInfo/SaveDataRecordInfo` 保存后调 `ExecuteGitCommit("工位{idx+1}<函数>_Save:<路径>")`（9832–9836 等）——BetterVision 用 git 对配置做版本留痕。单节 Load 多为**严格**：缺任一必需键即 `return FALSE`（如 6800–6881, 9219–9322）。

### 9. WorkStationConfig.xml 键表（复刻配置兼容用）
（`默认` = 缺键时的取值；`构造缺省` 指结构体构造函数值，未在本段定义的标“外部”。实样取自 `Bin/x64/VSConfig/WS0`。）

**PlatInfo / PlatXYDInfo**（1919–1969, 1982–2033）：`PlatType`(只写不读，0=XYD) `XCType` `YCType` `DCType`（`PlatformAxisDirectType`，实样 1/-1/1，即 ±1 方向）`DDType` `DDLineType` `RLength`（旋转中心到电机轴距离，double，实样 100）。中间平台 XYD 实样 `DCType=-1`，与主平台不同。
**PlatXY1Y2Info**（2042–2111）：`SliderType XCType Y1CType Y2CType XPosX XPosY Y1PosX Y1PosY Y2PosX Y2PosY`。
**PlatX1X2YInfo**（2120–2189）：`SliderType X1CType X2CType YCType X1PosX X1PosY X2PosX X2PosY YPosX YPosY`。
**PlatX1X2Y1Y2Info**（2198–2296）：四轴方向 + 四个轴位置 + `RelativeOffset`。
**CamPlatInfo**（2366–2545）：`CamPlatInfo{i}/CamXCType,CamYCType`（相机轴方向，仅 SepX/SepXY 有）、`CamPlatAxisInfo{i}/CamPXCType,CamPYCType`（相机所在平台轴方向）；整节缺失则全设 `eDirectPositive`（2481–2545）。实样为空元素（固定相机）。
**FitPlatInfo**（2551–2658）：`ObjectFitPlatInfo` 与 `TargetFitPlatInfo` 各含 `FitXType FitYType FitXType2 FitYType2`（小/大 X/Y）。子节缺 → 用 `iFitDirect=1`；整节缺 → 全 0（2645–2657）。实样全为 2。
**CommParamInfo{0,1}**（2663–2899）：先由 `m_CommParamInfo[i].LoadModelFromFile` 与 `m_CommRegAddr[i].LoadModelFromFile`（外部，`vsVisionAlignDef.h`）读通用键（实样：`CommType=1`(网口) `CmdParamOrderType ProtocolType=65 ExProtocolType RegDataTypeIndex RegiterType=1 UseSpecialComm MaxReadRegAddrNum=200 MaxWriteRegAddrNum=200 QrDataRegAddr QrDataRegAddrNum HightLowerChange OnlineOffsetDataRegAddr=300 CimData{…5000–5700} EnableRWObj RWObjMode RWObjAddr=1100 EnableReadCamAxis ReadCamAxisAddr=2000`），再读：
- 串口 `SerialCommInfo`：`ComPort`(从 0 起) `BaudRate Parity StopBits ByteSize CommEnd CmdEnd RegAddress TempRegAddress`（2685–2765）。
- 网口 `SocketCommInfo`：`SocketType`(实样 1) `IP`(按 `.` 拆成 4 字节，`_ttoi`) `IPPort`(实样 40001) `ListenNum`(10) `CommEnd CmdEnd RegAddress`(**PLC 寄存器首地址**) `TempRegAddress`（2779–2865）。
- `WriteRegMaxNum/ReadRegMaxNum` 已注释停用。
**CommOptionInfo**（2904–2966）：`UsePlatformComm`(0) `CommDelay`(发送前延时 ms，0) `CommTimeout`(30) `CommReSendTimes`(3) `CommXUnitExp`(4) `CommYUnitExp`(4) `CommDUnitExp`(5) `CommDataLenType`(0)。括号内为 `CCommOptionInfo` 构造缺省（`vsVisionAlignDef.h:1584–1594`），与实样相同。UnitExp 即协议整数化的 10 的幂（X/Y 1e-4、D 1e-5 分辨率）——具体乘除与取整在协议类中，不在本段。
**CamParam/CamParam{i}**（2973–3179）：`DeviceID SN Mode`；**载入读 `W/H` 作原始宽高、再读 `X Y W H` 作 ROI**，而保存写 `Width/Height`（见缺陷 D1）；`WhiteBalanceRatioR/G/B FrameRate Shutter CalibTargetShutter Gain ShutterMax ShutterMin GainMax GainMin PTTriggerMode PTTriggerActivation PTTriggerSource ulTriggerDelay ShareCamType ShareCamNum ShareCam{g}/SharePlatformIndex,ShareCameraIndex`。实样曝光 `Shutter=15`、`ShutterMax=50`、`ShutterMin=0.01`（单位本段未定义，由相机层解释）、`PTTriggerMode=-1`。
**PosInfo/PosInfo{i}**（3184–3214）：`PosEnable CamIndex`。实样 2 个位置共用相机 0。
**CamDisp/CamDisp{i}**（3221–3329）：`MH MV R`(镜像/旋转) `GammaCorrectionEnable`(缺省 FALSE) `Gamma`(缺省 1.0) `CrossVisible CrossX CrossY UsePreProcessParam MorphType MorphStructType CustomCoreWidth CustomCoreHeight`。
**LogParam**（3332–3587）：`ASEnabled CommEnabled AlignToolLog UseTimeStaticsLog ImageName SaveNGImage SaveFailedImageNum SaveAllImage SaveAllImageNum SaveAllImageType ImageFormat ImageQuality SaveVDBFile SaveVDBMaxNums ThreadSaveVDBFileEnable ThreadSaveVDBMaxCacheCount VBDImageType VDBQuality SaveVDBType CompressMode CompressQuality EnableCustomParam CustomLineWidth CustomFontSize CustomLabelFontSize EnableCustomLogPath EnableCancelCustomPath`(缺省 FALSE) `bDataRecordTime DataRecordTimeMode StartHourRecordByDay nDataRecordMaxDirNum dDiskSpaceMaxUsePercent strDataRecordPath APEnabled ATEnabled EnableCameraOffLineLog EnableCameraSwitchShutterLog`。`strDataRecordPath` 以 `C:` 开头时强制改成 `D:\VSLog\WS{m_nPlatformIndex}`（3534–3539, 11488–11493）。
**AlignerTypeInfo**（3590–3649）：`Aligner2Vs2/3Vs3/4Vs4/5Vs5TypeInfo` 下以对位方式枚举名为键（如 `eAlignerPos12_MainPos_Center`、`eAlignerPos1234_MainPos_Optimize`），值 `_ttoi` 为开关。实样 2Vs2 9 种、3Vs3 4 种（123C3 关）、4Vs4 13 种、5Vs5 6 种。
**SearchToolParam**（3652–3677）：以 `m_mapDlgSearchToolInfo` 中名字为键（如 `QuickSearchToolEnabled PatternSearchToolEnabled BaseRough*ToolEnabled`），若全为 0 则强制第一个为 TRUE（3671–3674）。
**PlatformOptionInfo**（3680–4538）——指令处理会读的开关/阈值（单位：mm / 度，按 UI 语义）：
- 流程：`EnableAlignAfterSearch`（搜完即对位）、`SendMulAlignResult`、`AlignOneTime`、`AskStagePosEachMove`（多次对位每次重询轴位）、`SaveAlignPos`、`OneAlignPrecision`、`ReadWriteAxisPosWithCmd`、`EnableMutiTarget`、`EnableSearchCindidate`、`EnableSearchTimes/SearchTimes`(实样 1)、`EnableSearchShutter`、`TargetPosSame/ObjectPosSame`、`BenchObject/BenchTarget`、`ManualAfTar/ObjSearchFail(+ShowButton)`、`SetVisionManualSearchToPLC`、`VisionOnLineStatus`。
- 限幅：`OffsetMaxX/Y/D`(1/1/0.5) `VersusOffsetMaxX/Y/D`(0.01/0.01/0.005，20250306 相对补偿) `AxisMoveMaxX/Y/D` 与 `…LowerLimit`(±500) `MoveLimitJudgeMode`(0) `AxisMoveMaxX1/X2/Y1/Y2` 与下限(±5，UVW 平台) `RePickOffsetMaxX/Y`(10) `OmitRePickObjectEnable`。
- 点胶：`EnableAlignAfterGluePath GlueAxisMoveMinX/MaxX/MinY/MaxY`(0/10/0/10)。
- 标定检查：`EnableCalibrateCheckByAxisMoveOption`（**每次载入强制改 FALSE**，3983）`CalibrateCheckAxisMoveRangeX/Y/D`(2) `CalibrateChangeX/Y/DDirection` `EnableCalibrateCheckBySize` `EnableRelevanceCheckBySize` `EnableCalibrateCheckByFixedTargetAligner` `CalibSendRelativePos` `EnableAllPosCalibrate` `SaveCalibData ShowCalibInfo AutoCopyCalibData` `TargetAutoCalibAlignMode`。
- 拾取/贴合：`EnablePlatformFit AlignAccordingToPickEnable LastPickSetting EnablePickPosUpdate PickMoveSearchMark PickAlignRelativeOffset ObjMulSearchPosXYPD TargetAngleMulAlignerXYPD`。
- 新功能（缺键有显式缺省）：`EnableOnlineOffset`(FALSE，实时补偿) `FVALOnlineGrab`(FALSE) `BendDataTransmit`(FALSE) `TransmitMode`(0) `EnableCimDataSend`(FALSE) **`RePlcSymbol`(缺省 2，FACO 一次对位精度回复标志，UI 只给 2/3) `RePlcSymbolFTOC`(缺省 0，FTOC 回复标志，UI 0/1)**（4230–4307）。
- 其余：`EnableEdgeTray InspectAndSearchUseSameImage ExeObject/TargetCheckModeWhenAlign EnableAlignBenchCenter` 标题/显示类 `Enable*Title *Title1/2 ShowFWEL ShowBend ShowEightShapeAlign SearchToolLevel ShowVirtualObjectTemplate ShowInspectTemplate ViewShowInfo`；`OffSetShowParam/{ShowOffsetTips,SetOffsetTip}`。
**PlatformLayoutInfo**（4541–4582）：`ViewDisplayLayout`(0) `ViewVisionRunWidth`(500) `ViewMainLayoutType`(0)。
**AuthorizeManagement**（4585–4592）：权限树，`m_pVisionASMConfig->LoadFromXML/SaveToXML` 递归（外部）。

**三工位实样差异**（python 逐行比对 WS1/WS2 对 WS0）：仅 `RegAddress` 100/200/300、`TempRegAddress` 200/1000/1000、`RWObjMode/EnableRWObj/RWObjAddr`、共享相机角色（WS0 `ShareCamType=1` 共享给 WS1/WS2，后两者 `=2` 指回 WS0 相机 0）、`EnableAlignAfterSearch`(1/0/0)、`AutoCopyCalibData`、`FVALOnlineGrab/BendDataTransmit/TransmitMode/ShowBend`（WS1/WS2 为折弯工位）、`InspectTitle1`。三工位共用同一 socket `127.0.0.1:40001`。

### 10. 单节 Load 的附带行为
- `LoadDataRecordInfo`（11249–11574）：读完后若 `bDataRecordTime==FALSE` → `UpdateDataRecordTxtAddr()` 并挂起清理目录线程；否则 `UpdateDataRecordTxtAddrTime()`（日志改到 `VSLog\WSn\YYYY-MM-DD\…`，实样目录印证）并恢复清理线程（11546–11571）。实样 `nDataRecordMaxDirNum=48`、`dDiskSpaceMaxUsePercent=90`、`StartHourRecordByDay=8`。
- `LoadCameraInfo`（10046–10386）：白平衡缺键缺省 **1000.0**（10213–10231，与总加载/实样 1.0 不一致）；`CalibTargetShutter/ShutterMax…` 非必需。
- `LoadMidPlatformXYDInfo` 不校验 `PlatType`（7160–7164 注释），其它三型校验类型不符即 FALSE。

## 接口与调用关系
- 本段调用（外部）：`CreateSearchTool`、`CBaseSearchTool::GetSearchToolTypeFromFile/LoadModelFromFile/SaveModelToFile`、`RemoveDirectoryPro/CreateDirectoryPro`；`InitComm/UninitComm/DeleteCommInfo/GetShareCommType/GetCommOptionInfo/GetCommOptionInfoXML/SetCommOptionInfo`；`m_XYDCommProtocol.IsPlcProtocolType/GetTranslateResultInfo`（`CommProtocolXYDFast.cpp`）；`vcComm::RecieveData/RecieveData2/SendData/ClearRecievedData`；`PostMessageUpdateCommCommandInfo`；`Get/SetSysPlatformInfo/PlatformOptionInfo/PlatformLayoutInfo/CameraParam`；`UpdateDataRecordTxtAddr(Time)`；`AlignXmlLog`；`ExecuteGitCommit`；`CCommParamInfo/CCommRegAddr::Load/SaveModelToFile`（`vsVisionAlignDef.h` ~2020–2024 起）；`CVisionASMConfig::LoadFromXML/SaveToXML/DeleteTree`；`vcXMLConfigurator`（`Include/svXMLConfigurator.h`，实现为二进制 DLL）。
- 谁调用本段：`VisionASMDLG.cpp:4372` 调 `LoadVisionASMConfig()`；`DlgSysEnvironSetting.cpp:1885–1897,1957` 在取消/恢复时调各单节 Load；`DlgSysCommSetting.cpp:452` 调 `LoadCommInfo`；`SendCommInfo` 被 `vsXYDVisionAlign.cpp` 引用 180 处、`ReceiveCommInfo` 38 处；`PackReceTranslateInfo` 86 处、`PackSendTranslateInfo` 89 处（如 `vsXYDVisionAlign.cpp:1483/1521/1555` 对 FBPF/FCLB/FCBS 收指令记译文）；`VisionAlignLogRecord` 全工程约 700 处；模板线程由 `DlgSysKind.cpp`/`DlgSysKindAlignView.cpp` 与本文件后段启动。
- 本段配置键在指令处理中的消费点（供后续分片对照）：`m_bAlignOneTime` → `vsXYDVisionAlign.cpp:6268,51936,53322,56781`；`m_bAskStagePosEachMove` → `:20343,21859`（条件 `m_bAutoAlign && m_nAlignTime>1`）；`m_nOneAlignPrecisionRePlcSymbol` → `:44924/44957` FACO 结束回复 `PackRePlcAlignResultInfoFACOOVER`；`m_nFTOCRePlcSymbol` → `:25805` FTOC 回复；`m_bOneAlignPrecision` → `:34954`；`m_dOffsetMaxX/Y/D` → `:61966` 超补偿上限判定；`m_bSaveAlignPos` → `:17644`；`m_nSearchTimes` → `:14699` 等重复搜索循环；`m_bReadWriteAxisPosWithCmd` → `:1278` 下发到协议对象；`m_nMoveLimitJudgeMode` → 本文件 `:52187`；PlatformOptionInfo 另有一份单节加载在本文件 ~12996（分片 02）。

## 复刻要点
1. **发送前清接收缓冲**（PLC 协议）+ `CommDelay` 发送前延时 + 系统选项接收后延时，三者时序须照搬（1090–1101, 1047–1050）；发送失败立即把通道状态置「未连接」。
2. **共享通信**：目标方每次收发前重新 `InitComm` 绑定共享源；三工位实样共用一个 socket 端口，靠不同 `RegAddress`(100/200/300) 区分寄存器区——Quartz 多工位共用一个 PLC 连接时同样按工位基址偏移。
3. **整数化倍率缺省**：X/Y 幂 4、D 幂 5；超时 30、重发 3（单位以协议类为准）。配置兼容时键名大小写必须一致（`CommXUnitExp` 等）。
4. **RePlcSymbol 缺省 2（可选 3）、RePlcSymbolFTOC 缺省 0（可选 1）**：老配置无此键时须按此缺省，否则 FACO/FTOC 回复值会变。
5. 译文日志格式（`\x02CMD ints␠%.5f…\x03`、`MM-SS-mmm` 时间）若要与现场比对工具兼容，原样输出；时间戳只有分秒毫秒，没有小时。
6. 启动加载完毕**无条件规范化回写**整个 XML；Quartz 若读取 BetterVision 配置做迁移，应按「名字查找、与顺序无关」解析（见 D1 推断），并注意 `W/H` 与 `Width/Height` 的歧义。
7. 日志路径禁 C 盘，强制 `D:\VSLog\WS{idx}`；文本日志超 5 MB 整文件删除。
8. `EnableCalibrateCheckByAxisMoveOption` 每次启动强制关闭——复刻时保持「不持久生效」。
9. 模板目录 `Pos{p}_M{m}`、按改动增量存取、空模板删目录。

## 疑点与缺陷
- **D1 相机原始宽高读错键**：总加载读 `W/H`（3008–3017）而所有保存写 `Width/Height`（5382–5387, 10474–10485）。`vcXMLConfigurator::FindElem` 的语义只能从现象推断：`SaveVisionASMConfig` 在空文档上对 `ManualAfTarSearchFailShowButton` 连续两次「找不到就 Add」（6621–6631），而三份实样都只有 1 个该元素；`LoadCameraInfo` 先找 `SN` 再找 `DeviceID`（文件里 DeviceID 在前）仍被当作可用。由此推断 FindElem 是**同级按名查找、与当前位置无关**。在此语义下 `m_nRawWidth/Height` 实际取到自定义 ROI 的 `W/H`，ROI 与全幅不同时原始尺寸被污染；若反而是「只向后找」语义，则 `FrameRate`（文件里在白平衡之前）及 `X/Y/W/H` ROI 均读不到。两种都是缺陷。
- **D2 `SaveMidPlatformInfo` 缺 break**（7084–7095）：X1X2Y 会依次调 X1X2Y、X1X2Y1Y2、XYD 三个 Save，后两个把指针强转成错误类型写入 `PlatX1X2Y1Y2Info/PlatXYDInfo`；X1X2Y1Y2 同样落入 XYD。
- **D3 `LoadPosInfo` 字段错配**（10738–10742）：`CamIndex` 读出后赋给 `m_bPosEnable`，`m_nCamIndex` 从不赋值（总加载 3203–3206 是对的）。
- **D4 析构用 `DeleteObject` 关事件句柄**（919）：应为 `CloseHandle`，句柄泄漏（进程退出时才回收）。
- **D5 构造中 `m_vAlignerProcessInfo.resize` 的条件读的是刚 `new` 出的缺省 `SysPlatformInfo`**（694–697），此时开关必为缺省值，实质不执行（死代码/时序错误）。
- **D6 `SaveCameraInfo` 逗号运算符**（10661）：`strTmp += _T("SaveCameraInfo"), _T("Save:")+path;` 只拼上 "SaveCameraInfo"，git 提交信息缺路径。
- **D7 `ManualAfTarSearchFailShowButton` 重复读写**（4468–4479, 6621–6631），无害但冗余。
- **D8 `AlignerTypeInfo` 子节 `FindElem` 结果不检查就 `EnterElem`**（3594–3595 等），缺子节时会进入错误元素。
- **D9 白平衡缺省值不一致**：单节加载缺键用 1000.0（10213），总加载与实样为 1.0。
- **D10 `CommDataLenType` 注释矛盾**：`CommProtocolProcess.h:25` 写 0=固定/1=实际，`vsVisionAlignDef.h:1583` 写 0=实际/1=固定；需在协议实现处核实。
- **D11 `SaveCommInfo` 在 `SerialCommInfo/SocketCommInfo` 内额外写 `CommType`**（9637–9641, 9736–9740），总保存不写、所有加载不读；只是冗余键。
- **D12 单节严格 Load 的「部分写入」**：如 `LoadCamPlatformInfo/LoadFitPlatformInfo` 先 `Delete…Info()` 再新建，中途缺键即 `Delete…Info()` 并返回 FALSE（8513–8514, 8902–8903），之后内存中该平台信息指针为空，而调用方（`DlgSysEnvironSetting.cpp:1889–1890`）不检查返回值。
- 魔数：日志 5,000,000 B（122）；`ViewVisionRunWidth` 缺省 500（4565）；`RePlcSymbol` 缺省 2（4295）。
- 外部单节 Load（如 `LoadCameraInfo`）的返回值在 `DlgSysEnvironSetting.cpp` 中被忽略，失败时内存配置保持旧值，不会提示。
