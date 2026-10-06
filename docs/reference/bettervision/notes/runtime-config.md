# runtime-config 真实运行配置样例（Bin/x64 运行目录 + VSConfig 三工位）

> 范围：manifest `runtime-config` 共 109 个文件、61 744 行，全部是数据 / 说明文件，**没有 C++ 函数定义**。
> 读法：代表文件（Config.xml、UserCustom/DefaultPlatformInfo、WS0 的 WorkStationConfig / Jobs / Job 001 / JobCalibs / JobCalib 001 / CalibMoveImagePos / SearchData / Camera / 全部 Model.xml、WS2 InspectModel、CameraType.xml、各 ini/txt）用 Read 逐行读完（约 5.3k 行）；其余同构文件用 python md5 分组 + diff 全文比对，只记差异。为解释字段含义，对源码做了 grep + 小段阅读（行号见各条），那些源码本身归别的分片。
> 路径简写：`VS/` = `Bin/x64/VSConfig/`；`vsBase` = `VisionASM10/vsBaseVisionAlign.cpp`；`Def.h` = `VisionASM10/vsVisionAlignDef.h`。

## 覆盖清单

本分片无函数，下表把"代表文件的每个顶层段 / ini 节"当作覆盖单元；全部 109 个文件的逐个处理方式见表 B。

### A. 结构段

| 文件::段 | 起止行 | 一句话作用 |
|---|---|---|
| CameraType.xml::头部 | 1–9 | 9 个相机厂商插件，`CameraTypeFirstIndex=1`，`LogRecordEnable=1`，内存上限 50 |
| CameraType.xml::CameraType0 DaHeng | 10–46 | vsGrabDaHengCam10.dll，3 个型号 |
| CameraType.xml::CameraType1 Hik | 47–164 | vsGrabHikCam10.dll，12 个型号（含现场用的 MV-CU013-A0UM，72–80） |
| CameraType.xml::CameraType2 Huaray | 165–189 | 2 个型号 |
| CameraType.xml::CameraType3 Bsl | 190–252 | Basler，6 个型号 |
| CameraType.xml::CameraType4 Flir | 253–304 | 5 个型号 |
| CameraType.xml::CameraType5 VSA | 305–527 | 自家 USB 相机，24 个型号 |
| CameraType.xml::CameraType6 VSB / 7 VSC / 8 OptNew | 528–684 | 8 / 5 / 2 个型号 |
| CameraType.xml::3D 缺省 | 685–688 | 像元 0.005、系数 0.0005、偏移 0 |
| CommonParameters.ini::[COMMON]/[GIGE]/[U3V]/[CAML]/[IMG_PROCESSING] | 4–11 / 14–21 / 24–26 / 29 / 32–36 | 海康 MVS SDK 全局参数 |
| DongleConfig.ini::[Note][Create][LogDog][SoftWare][Sense][RY3][Camera] | 1–14 | 4 种加密狗开关 |
| Config.xml::标量键 | 2–57 | 语言、口令哈希、通信倍率、界面、资源监控、工位自定义名 |
| Config.xml::TarCrossSize / ObjCrossSize | 58–70 / 71–83 | 目标 / 对象十字线外观 |
| Config.xml::AlignOffsetByAreaGui | 84–89 | 区域补偿界面线型 |
| Config.xml::SystemOptionLightControl | 90–467 | 8 个光源控制器 × 8 通道（全未启用） |
| DefaultPlatformInfo.xml::Platform0 | 3–22 | 出厂缺省平台拓扑 |
| UserCustomPlatformInfo.xml::Sys0/Platform0..2 | 3–99（6–36 / 37–67 / 68–98） | 用户自定义：1 系统 3 工位 |
| WorkStationConfig.xml::PlatInfo | 2–10 | 对位平台类型与轴方向 |
| ::PlatXYDInfo | 11–19 | 中间平台（XYD）类型与轴方向 |
| ::CamPlatInfo / FitPlatInfo | 20–25 / 26–39 | 相机平台（空）/ 贴合拟合轴类型 |
| ::CommParamInfo0 / CommParamInfo1 | 40–88 / 89–138 | 主通信（网口）/ 第二通信（串口，未启用） |
| ::CommOptionInfo | 139–148 | 工位级通信倍率（本例被系统级覆盖） |
| ::CamParam / PosInfo / CamDisp | 149–186 / 187–196 / 197–228 | 相机参数、位置→相机映射、显示变换 |
| ::LogParam | 229–267 | 日志、存图、VDB |
| ::AlignerTypeInfo / SearchToolParam | 268–309 / 310–327 | 可选对位模式、可用定位工具 |
| ::PlatformOptionInfo | 328–447 | 平台选项（补偿上限、防撞、拍照、折弯传输等） |
| ::PlatformLayoutInfo / AuthorizeManagement | 448–452 / 453–958 | 布局、权限树 |
| Job.xml::AlignParam 标量 | 3–27、178–181、390–402、528 | 对位次数 / 精度 / 延时 / 补偿坐标系等 |
| Job.xml::AlignOffset0..24 / AlignBenchOffset0..24 / AlnTargetFixOffset0..24 | 28–177 / 182–306 / 403–527 | 25 组补偿表 |
| Job.xml::AlignCheckInfo / AlignPosSet | 307–357 / 358–389 | 尺寸检查、启用位置 |
| Job.xml::ProductSizeInfo / OnlineOffsetInfo / ProductPositionVirtualInfo / WeldInfo | 529–537 / 538–601 / 602–607 / 608–618 | 尺寸、在线补偿 SPC、虚拟位置、焊接 |
| Job.xml::八字 / BendInfo / AlignOffsetByArea | 619–621 / 622–693 / 694–703 | 八字对位、折弯检测基准、按区域补偿 |
| Job.xml::Target/Object 候选与多 Mark | 704–877 | Pat 数、候选、多 Mark 映射矩阵 8×8 |
| Job.xml::VObject / CalibTarget / Inspect 候选 | 878–913 | 虚拟对象偏移、关联、检测候选 |
| Job.xml::All*SearchShutter（5 组） | 914–1323 | 每 Pat×候选 的曝光 / 增益 / Gamma |
| Job.xml::CalibDMcodeParam | 1325–1398 | 二维码标定板参数（2 位置） |
| JobCalib.xml::头部 | 2–5 | 标定 Mark 模式、单应自由度、整体标定 |
| JobCalib.xml::CalibParam0/1 | 7–28 / 29–50 | 每位置标定运动量、精修、延时、畸变 |
| JobCalib.xml::CalibedResult0/1 | 53–227 / 228–402 | 标定结果矩阵与 12 点像素坐标 |
| Jobs.xml / JobCalibs.xml | 1–110 | 品种 / 标定品种目录与大小品种树 |
| CalibMoveImagePos.xml | 1–82 | 每位置标定运动采到的像素点序列 + 图像尺寸 |
| SearchData.xml | 1–134 | 目标 / 对象上次搜索结果 |
| Camera.xml | 1–37 | 品种级相机参数 |
| Model.xml（101 型） | 1–78 | 粗定位模板参数 |
| InspectModels Model.xml（301 型） | 1–223 | 组合定位（双模板 + 两组卡尺） |
| ImageIndexInfo.xml | 1–74 | 各类存图 / VDB 序号（续号用） |
| 说明.txt / OptDriverSet.ini / ReadMe.txt / operator.txt | 3 / 7 / 88 / 150 行 | 依赖 DLL 说明 / OPT 驱动 / MFC 向导模板 / 操作日志 |

### B. 全部 109 个文件的处理方式（"读"= Read 逐行；"比"= 与括号内代表文件 python/diff 全文比对，差异写在正文）

- **读**：`Bin/x64/CameraType.xml`(689)、`Bin/x64/CommonParameters.ini`(36)、`Bin/x64/DongleConfig.ini`(14)、`Bin/x64/VSConfig/Config.xml`(468)、`Bin/x64/VSConfig/DefaultPlatformInfo.xml`(23)、`Bin/x64/VSConfig/UserCustomPlatformInfo.xml`(100)、`Bin/x64/VSConfig/WS0/ImageIndexInfo.xml`(74)、`Bin/x64/VSConfig/WS0/JobCalibs/001/CalibMoveImagePos.xml`(82)、`Bin/x64/VSConfig/WS0/JobCalibs/001/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/JobCalibs.xml`(110)、`Bin/x64/VSConfig/WS0/Jobs/001/Camera.xml`(37)、`Bin/x64/VSConfig/WS0/Jobs/001/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/001/ObjectModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/Jobs/001/SearchData.xml`(134)、`Bin/x64/VSConfig/WS0/Jobs/Jobs.xml`(110)、`Bin/x64/VSConfig/WS0/WorkStationConfig.xml`(959)、`Bin/x64/VSConfig/WS2/Jobs/001/InspectModels/Pos0_M0/Model.xml`(223)、`Bin/x64/说明.txt`(3)、`VisionASM10/DongleConfig.ini`(14)、`VisionASM10/OptDriverSet.ini`(7)、`VisionASM10/ReadMe.txt`(88)、`VisionASM10/operator.txt`(150)
- **比（WS0 Object Pos0 Model.xml）**：`Bin/x64/VSConfig/WS0/JobCalibs/001/CalibModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/JobCalibs/001/CalibModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/Jobs/001/ObjectModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/Jobs/001/TargetModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/Jobs/001/TargetModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/Jobs/001/VirtualObjectModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS0/Jobs/001/VirtualObjectModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS1/JobCalibs/001/CalibModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS1/JobCalibs/001/CalibModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS1/Jobs/001/ObjectModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS1/Jobs/001/ObjectModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS1/Jobs/001/TargetModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS1/Jobs/001/TargetModels/Pos1_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS2/JobCalibs/001/CalibModels/Pos0_M0/Model.xml`(78)、`Bin/x64/VSConfig/WS2/JobCalibs/001/CalibModels/Pos1_M0/Model.xml`(78)
- **比（WS0/JobCalibs/001）**：`Bin/x64/VSConfig/WS0/JobCalibs/002/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/003/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/004/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/005/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/006/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/007/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/008/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/009/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS0/JobCalibs/010/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/001/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/002/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/003/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/004/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/005/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/006/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/007/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/008/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/009/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS1/JobCalibs/010/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/001/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/002/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/003/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/004/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/005/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/006/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/007/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/008/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/009/JobCalib.xml`(404)、`Bin/x64/VSConfig/WS2/JobCalibs/010/JobCalib.xml`(404)
- **比（WS0/Jobs/001）**：`Bin/x64/VSConfig/WS0/Jobs/002/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/003/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/004/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/005/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/006/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/007/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/008/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/009/Job.xml`(1399)、`Bin/x64/VSConfig/WS0/Jobs/010/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/001/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/002/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/003/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/004/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/005/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/006/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/007/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/008/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/009/Job.xml`(1399)、`Bin/x64/VSConfig/WS1/Jobs/010/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/001/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/002/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/003/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/004/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/005/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/006/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/007/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/008/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/009/Job.xml`(1399)、`Bin/x64/VSConfig/WS2/Jobs/010/Job.xml`(1399)
- **比（WS0 ImageIndexInfo）**：`Bin/x64/VSConfig/WS1/ImageIndexInfo.xml`(74)、`Bin/x64/VSConfig/WS2/ImageIndexInfo.xml`(74)
- **比（WS0 CalibMoveImagePos）**：`Bin/x64/VSConfig/WS1/JobCalibs/001/CalibMoveImagePos.xml`(82)、`Bin/x64/VSConfig/WS2/JobCalibs/001/CalibMoveImagePos.xml`(82)
- **比（WS0/JobCalibs/JobCalibs.xml）**：`Bin/x64/VSConfig/WS1/JobCalibs/JobCalibs.xml`(110)、`Bin/x64/VSConfig/WS2/JobCalibs/JobCalibs.xml`(110)
- **比（WS0 Camera.xml）**：`Bin/x64/VSConfig/WS1/Jobs/001/Camera.xml`(33)、`Bin/x64/VSConfig/WS2/Jobs/001/Camera.xml`(33)
- **比（WS0 SearchData）**：`Bin/x64/VSConfig/WS1/Jobs/001/SearchData.xml`(134)
- **比（WS0/Jobs/Jobs.xml）**：`Bin/x64/VSConfig/WS1/Jobs/Jobs.xml`(110)、`Bin/x64/VSConfig/WS2/Jobs/Jobs.xml`(110)
- **比（WS0 WorkStationConfig）**：`Bin/x64/VSConfig/WS1/WorkStationConfig.xml`(955)、`Bin/x64/VSConfig/WS2/WorkStationConfig.xml`(955)
- **比（WS2 Inspect Pos0）**：`Bin/x64/VSConfig/WS2/Jobs/001/InspectModels/Pos1_M0/Model.xml`(223)

同内容组（md5）：三个 ImageIndexInfo、三个 CalibMoveImagePos、三个 JobCalibs/001/JobCalib.xml、六个 CalibModels/Model.xml 各自逐字相同；26 个 JobCalib.xml（WS0 003–010、WS1/WS2 002–010）= 未标定缺省模板；27 个 Job.xml（各 WS 002–010）= 新建品种缺省模板；WS1 的 Object/Target 模板与 WS0 同名文件逐字相同；WS1/WS2 的 Camera.xml、Jobs.xml、JobCalibs.xml 两两相同。

## 工作原理

### 1. 目录布局、加载链、保存时机

- 工位目录 = `\VSConfig\WS%d`，`%d = PlatformIndex + SystemOffsetIndex`（SystemConfigure.cpp:1097）。品种子目录 `Jobs\%03d`、标定子目录 `JobCalibs\%03d`，`%03d = 品种序号 + 1`（vsBase:16412、DlgSysKindAlignView.cpp:3902-3903）。模板目录 `{Object|Target|VirtualObject|Inspect}Models\Pos{k}_M0\`、`CalibModels\Pos{k}_M0\`，各含 Model.xml / Model.bmp / Model.pts。
- 启动时每个工位依次（VisionASMDLG.cpp:4372-4433）：`LoadVisionASMConfig`（vsBase:1535，整份 WorkStationConfig.xml 在函数内联解析，路径拼接 1762，通信选项 2902-2966；失败弹框）→ `LoadTotalCalibDataInfo`（18799；**失败则静默 `InitTotalCalibDataInfo` 建缺省**）→ `LoadTotalProductDataInfo`（19116，逐品种 `LoadProductDataInfo` 20969；**失败则静默 `InitTotalProductDataInfo`**）→ `ReSetTotalDataInfo`（Config.xml 的大 / 小品种数变大时补齐）→ `InitVisionASM`。另有分项 `LoadPlatformInfo` 6746、`LoadCommInfo` 9152、`LoadCommOptionInfo` 9841、`LoadCameraInfo` 10046、`LoadPlatformOptionInfo` 12294 供设置界面重载（DlgSysEnvironSetting.cpp:1888、1957）；`LoadJobCameraInfo` 14417（Camera.xml）、`LoadCalibMoveImagePosInfo` 15063、`LoadImageIndexInfo` 15366、`LoadTargetPosInfo` 16381（SearchData.xml）按品种 / 需要时调用。Config.xml 由 `SystemOptionConfig.cpp` 读（约 700–770）写（约 1735–1772）。
- 解析本身是"严格"的：Jobs.xml 的 `PlatType` 与平台类型不符、`JobNum/CurIndex/JobList/FaJobList` 任一缺失 → 返回 FALSE（vsBase:19136-19216）；WorkStationConfig 的 `PlatInfo` 缺 `XCType/YCType/DCType/DDType/RLength` 任一或 `PlatType≠0` → 失败（vsBase:6801-6881，`DDLineType` 可缺）。但调用方对品种 / 标定失败**不报错、直接重建缺省**（见疑点 14）。各 WS 的 002–010 缺省模板很可能就是这样生成的。
- 保存：Jobs.xml / JobCalibs.xml 由 `SaveTotalProductDataInfo` 19281 / `SaveTotalCalibDataInfo` 18972 **整文件重写**（新建品种被取消时先删目录再重写，DlgSysKindAlignView.cpp:3906-3914）；拷贝品种连带拷 SearchData.xml、Camera.xml、CalibMoveImagePos.xml（DlgSysKindAlignView.cpp:5601-5740）；存图时 `SaveImageIndexInfo`（vsXYDVisionAlign_Liande.cpp:632）。
- 写出格式：`vcXMLConfigurator`（CBBLib，无源码）。实测：根元素无 XML 声明（Model.xml 带 UTF-8 声明，CameraType.xml 声明 GB2312 但内容纯 ASCII），CRLF，**double 一律 6 位小数**（`0.089513`），布尔写 0/1，枚举写整数，空串写 `<X></X>` 或 `<X/>`。

### 2. 系统级 Config.xml（`VS/Config.xml`）

| 键（行） | 样例值 | 代码缺省（SystemOptionConfig.cpp） | 含义 |
|---|---|---|---|
| Language (2) | 2052 | zh-CN | Windows LCID |
| Code / Code2 (3–4) | 5944ae…151d / 8d969e…6c92 | 139–140 | 管理员口令 SHA-256："vision" / "123456" |
| CurSystemIndex (5) | 0 | 0 | 当前系统号 |
| CameraEnabled (7) | 0 | — | 0 = 不开相机（离线），配合 CameraType.xml 全部 LoadEnable=0 |
| DisplayMode / DisplayIndex (8–9) | 0 / 5 | 0 / 5（148–149） | 实时显示，每第 5 帧刷新 |
| **CommXYUnitExp / CommDUnitExp (10–11)** | **3 / 3** | 4 / 5（150–151） | 整数化倍率指数，见 §4.3 |
| CommDataLenType (12) | 0 | 0 | 0 实际长度，1 固定长度（无协议文本指令用） |
| CommDelay / CommTimeOut / CommReSendTimes (13–15) | 0 / 30 / 3 | 0 / 30 / 3 | 发送延时 / 超时 / 重发次数 |
| ShowRunCommandDetail (16) | 1 | 0 | 记录指令明细 |
| CheckModeOnly (24) | 1 | FALSE | 仅检查模式 |
| EnableMulitWS (32) | 0 | FALSE | 多工位开关（拼写原样） |
| nMaxFAJobNums / MaxChildJobNums (33–34) | 10 / 1 | 宏 10 / 5（SystemOptionConfig.h:17-18） | 大品种数 / 每大品种小品种数 |
| nLoginTimeSet (35) | 120 | 120 | 登录超时（推测为秒或分钟，代码另分片） |
| 资源监控 (37–48) | 关闭 | 同值 | CPU 0.5/0.7、内存 0.8、磁盘 0.9、句柄/GDI 1500/5000 |
| PlatformCustomName1..6 (52–57) | 预对位 / 折弯 / 检测 / 工位4..6 | "工位%d" | 工位显示名，`PlatformCustomNameEnable=1` |
| TarCross / ObjCross (58–83) | 颜色 255 / 65280，长 150 / 100，转角 0° / 45° | RGB(255,0,0) / RGB(0,255,0) | COLORREF=0x00BBGGRR：255 红、65280 绿、16711680 蓝、43775 橙 |
| LightControl0..7 (91–466) | 全 LightCtrlUsed=0；#0 LightType 0，其余 −1 | — | 每控制器 8 通道，缺省 192.168.0.10:2000、19200 bps、连接超时 1000、通信超时 100 |

### 3. 平台拓扑（UserCustomPlatformInfo.xml / DefaultPlatformInfo.xml）

- 字段与缺省见 `SysPlatformInfo.h:26-123`（缺省 125-188）。枚举：`MidPlatformType 0 = ePlatformXYD`（CBBInclude/vsAlignToolDef.h:321）；`CamPlatformType 0 = eCamPlatformSepFix 独立固定安装`（:295）；`AlignerTargetMoveType 0 = eTargetNoMove / 1 = eTargetMoveByPlatform`（CBBInclude/vsBaseAlignTool.h:108-110）。
- Default（出厂）：1 平台、PosNum 2、CamNum 1、目标随平台移动(1)、单品种加载(1)。
- UserCustom（本现场）：`SystemNum=1`、`系统1` 下 3 个平台，三者完全相同：PosNum 2、CamNum 1、**ShareCamSystem=1**、目标不随平台移动(0)、无点胶 / 拾取 / 多标定扩展 / 大小品种、无共享通信（ShareCommIndex −1）、`LoadSingleProductSearchToolEnable=1`（只把当前品种的定位工具载入内存）。
- 改动后果（`CheckModifStatus`，SysPlatformInfo.h:192-221）：改 PosNum/CamNum/ShareCam/Pick/MultiCalib/FaChd/Glue → `eNeedDeleteWS`（工位目录作废重建）；改 MidPlatformType/CamPlatformType/目标移动类型/分离/ShowMode/单品种加载/MultiComm → 需重启。

### 4. 工位配置 WorkStationConfig.xml（以 WS0 为准，差异见 §5）

**4.1 平台与轴方向**（vsBase:6793-6881；枚举 vsAlignToolDef.h:352-387）
- 内部假想坐标系：X 右为正、Y 下为正、D 顺时针为正；`*CType=1` 同向、`−1` 反向、`2` 不动。
- `PlatInfo`（对位用平台）：X=+1、**Y=−1**、**D=+1**、DDType 0 直驱、DDLineType 0、RLength 100 mm（旋转中心到电机轴距离，只在直线驱动 D 时用）。
- `PlatXYDInfo`（中间平台，供通信层换算，vsBase:7101 / 30009）：X=+1、Y=−1、**D=−1**。两段 D 方向相反，见疑点。
- `FitPlatInfo` 四个 FitType 都是 2（=不动？贴合轴注册功能 `EnablePlatformFit=0` 未启用）。

**4.2 主通信 CommParamInfo0（三工位协议完全一致）**
- `CommType 1 = eSocket`（CBBInclude/vsComm.h:30-36）；`SocketType 1 = eSTClient`（vsSocketComm.h:20-25）→ 视觉作 **TCP 客户端** 连 `127.0.0.1:40001`；`ListenNum 10` 仅服务端用；`CommEnd/CmdEnd` 空。
- `ProtocolType 65 = eProRegKeyenceSocketPCLink`：基恩士 KV 系列**网口上位链路**寄存器协议（CBBInclude/CommProRegDef.h:51；>10 都是"直接读写 PLC 寄存器"类，:26）。`ExProtocolType 0` 原协议。
- `CmdParamOrderType 0 = eCPOrderXYD`（参数按 X、Y、D 顺序，1 为 YXD；CommProtocolProcess.h:644-646）。
- `RegiterType 1`：读写**双字（32 位）**寄存器（Def.h:2030、2044）；日志里地址步长随之为 2（LogFileSave.cpp:205-213）。`RegDataTypeIndex 0` = DM 区（Def.h:2031）。
- `RegAddress` = 本工位寄存器基址：**WS0=100、WS1=200、WS2=300**，经 `SetPLCBaseRegAddr`（vsBase:30564）生效（vsBase:30024 先写死 100，随后被覆盖）。基址后的偏移表（RegisterAddressDef.h:73-129）：PLC 触发 +0、PLC 指令 +2、P1..P5 +4..+12、当前轴位 X/Y/D +14/+16/+18（备份 +22..+28、第二组 +30..+36）、视觉状态 +48、视觉触发 +50、视觉指令 +52、P1..P5 +54..+62、移动轴位 X/Y/D +64/+66/+68（备份 +72..+78、第二组 +80..+86）、视觉临时区 +100。即 WS0 的视觉回复触发在 DM150、移动目标 X 在 DM164。
- `TempRegAddress`：临时寄存器（二维码、一次发多个对位位置，vsSocketComm.h:45-46）：WS0=200、WS1=1000、WS2=1000。
- `MaxReadRegAddrNum / MaxWriteRegAddrNum 200`、`OnlineOffsetDataRegAddr 300`（实时在线补偿读取区）、`QrDataRegAddr 0`、`HightLowerChange 0`（缺省 Def.h:1810-1823）。
- `CimData`（5000/5100/…/5700 共 8 块）全部关闭。
- **跨工位传对象信息**：`EnableRWObj/RWObjMode/RWObjAddr`（Def.h:1802-1804，0 写 1 读）：WS0=1/写/DM1100，WS1=1/读/DM1100，WS2 关。即预对位工位把对象平台信息写到 DM1100，折弯工位从 DM1100 读。
- `EnableReadCamAxis 0 / ReadCamAxisAddr 2000`。
- `CommParamInfo1`：串口 COM0 9600 8 位、Protocol 0（Fast 无协议），仅 `EnableMultiComm=1` 时初始化（vsBase:30066），本例不用。

**4.3 通信选项与整数化（关键）**
- `CommOptionInfo` 里 `UsePlatformComm=0`。`UpdateCommOptionInfo`（vsBase:32107-32137）：为 0 时用**系统级** Config.xml 的值覆盖工位值，且 X、Y 都取 `CommXYUnitExp`。故本现场实际生效：**X、Y 倍率 10³，D 倍率 10³**，`CommDataLenType 0`，延时 0，重发 3；工位文件里的 4/4/5 只是结构体缺省（CommProtocolProcess.h:22-27），未生效。
- 线上整数 \(N_X = \mathrm{round}(X_{mm}\cdot 10^{e_{XY}})\)、\(N_D = \mathrm{round}(D_{deg}\cdot 10^{e_D})\)，本例即 µm 与 0.001°；32 位双字。取整与符号细节在 `PackPlcParam`（协议分片）。
- 接收超时实际用硬编码 `COMM_WAIT_TIME = 30000 ms`（vsBaseVisionAlign.h:119），轮询 2 ms；应答解析失败时重发最多 `min(CommReSendTimes, 10)` 次（vsXYDVisionAlign.cpp:39278-39315）。`CommTimeOut=30` 在这条路径上没看到使用。

**4.4 相机**
- `CamParam0.DeviceID = MV-CU013-A0UM(DA3245880)`（海康 USB3 130 万像素，CameraType.xml:72-80：FrameRate 30、上限 201、曝光 0.04–50、增益 0–15）。`Width/Height=640×480` 是结构体缺省（Def.h:724-729），实际图 1280×1024（Model.xml CamParam、CalibMoveImagePos ImageSize）。
- `Shutter 15`（ms）、`CalibTargetShutter 0.01`、`Gain 0`、范围 0.01–50 / 0–100；`PTTriggerMode −1` 不触发、`PTTriggerActivation 2` 上升沿、`Source 0` Line0、`ulTriggerDelay 1` µs（Def.h:714-717）。
- **共享相机**：WS0 `ShareCamType 1 = eShareSrc 主相机`，副相机 2 个 = (平台1,相机0)、(平台2,相机0)；WS1/WS2 `ShareCamType 2 = eShareTar`，ShareCamNum 1 指向主 (平台0,相机0)（Def.h:599-606、704-706）。一台物理相机服务三个工位。
- `PosInfo`：Pos0、Pos1 都 `CamIndex 0` → 单相机一视野拍两个 Mark；模板 `SearchRect` 把图左右分区（对象 Pos0 x∈[0,674]，Pos1 x∈[559.9,1234]）。
- `CamDisp`：镜像 MH/MV、旋转 R、Gamma、十字线、形态学预处理（类型表 Def.h:631-632），全为 0 / 关。

**4.5 PlatformOptionInfo 关键值**（字段注释 Def.h:1060-1224，缺省 1228-）
- 补偿上限 `OffsetMax X/Y/D = 1 / 1 / 0.5`，相对补偿上限 `0.01 / 0.01 / 0.005`。
- 防撞 `AxisMoveMax ±500`（缺省 ±5），`MoveLimitJudgeMode 0`；X1/X2/Y1/Y2 ±5。
- `AskStagePosEachMove 1`：每次平台移动前先问 PLC 当前轴位（Def.h:1176）。`SaveAlignPos 1`、`BenchTarget 1`（对位完成清目标拍照状态）、`BenchObject 0`。
- `EnableAlignAfterSearch`：WS0=1（FOBC/FOBJ/FTGC/FTGT 拍完直接对位，Def.h:1072），WS1/WS2=0。
- `AutoCopyCalibData`：WS0=1、WS1/WS2=0。
- `RePlcSymbol 2` → `m_nOneAlignPrecisionRePlcSymbol`，FACO 一次对位精度判定的回复标志（vsBase:4287-4291，用于 vsXYDVisionAlign.cpp:44924、44957）。
- 折弯数据传输（Def.h:1098-1100）：WS1 `FVALOnlineGrab 1`、`BendDataTransmit 1`、`TransmitMode 0`（写）；WS2 `BendDataTransmit 1`、`TransmitMode 1`（读）。
- `SearchTimes 1`、`EnableSearchShutter 0`、手动选标 0、`SearchToolLevel 1`、`ViewShowInfo 100`。
- `LogParam`：AS/Comm/AlignTool/AP/AT 日志开，不存 NG / 全部图，不存 VDB，数据记录目录上限 48、磁盘 90%。
- `AuthorizeManagement`：分组 nIndex 100（相机）/200（通信）/300（平台）/400（日志）/500（平台选项）/600（软件选项）/700（标定）/800（产品），子项 +1…；`bShowControl/bEnableControl` 为 0 的是隐藏项（如 203、204、403–405、609、701）。

### 5. 三工位角色与差异

| 项 | WS0 预对位 | WS1 折弯 | WS2 检测 |
|---|---|---|---|
| RegAddress / TempRegAddress | 100 / 200 | 200 / 1000 | 300 / 1000 |
| RWObj | 写 DM1100 | 读 DM1100 | 关（1000） |
| ShareCamType | 1 主（→WS1、WS2） | 2 副（→WS0） | 2 副（→WS0） |
| EnableAlignAfterSearch / AutoCopyCalib | 1 / 1 | 0 / 0 | 0 / 0 |
| FVALOnlineGrab / BendDataTransmit / TransmitMode | 0/0/0 | 1/1/0 | 0/1/1 |
| ShowBend / ShowVirtualObj / ShowInspect | 0/1/1 | 1/0/0 | 1/1/1 |
| InspectTitle1 | — | — | `foam旋转`（对应定制指令 FBPF=301 "M2折弯预对位&foam检测"，CommProtocolProcess.h:503、598） |
| Jobs CurIndex / JobCalibs CurIndex | 1 / 1（当前 002，空模板） | 0 / 0 | 0 / 0 |
| Job 001 | 尺寸检查开、虚拟对象开 | AlignMaxTime 10、精度 0.5、对象延时 200+200 ms、折弯检测开 | 折弯检测 + BendingInspect，无对位模板 |
| 模板目录 | Object/Target/VirtualObject | Object/Target | Inspect（301 组合工具） |

### 6. 品种：Jobs.xml 与 Job.xml

**Jobs.xml**（vsBase:19116-19279 读，19281- 写）：`PlatType`（须等于平台类型）、`JobNum`、`CurIndex`（0 起）、`JobList/JobK = "大品种序号 小品种序号"`（"只做提示用"，19174）、`FaJobList/FaJobNum/FaJobK{FaJobName, ChdJobNum, LastChdIndex, ChdJobList{ChdJobK=全局序号, ChdJobNameK}}`。名字缺省 `------`。本例 10 个品种、每大品种 1 个小品种。

**Job.xml**：根 `JobConfig` → `AlignParam` + `CalibDMcodeParam`。字段含义（CBBInclude/vsAlignToolParam.h:743-800、1946-2009）：

| 键 | WS0/001 | 缺省模板(002) | 含义 |
|---|---|---|---|
| AlignMaxTime | 1 | 1 | 最大对位次数（WS1=10） |
| AlignerPrecisionType / AlignPrecision X,Y,D | 0 / 0.01,0.01,0.01 | 同 | 对位精度（mm, mm, °）；WS1=0.5 |
| SearchDelayTime / ObjectSearchDelayTime(2) | 0 / 0,0 | 同 | 拍照前延时 ms（WS1 对象 200 + 第二次 200，开） |
| AlignOffsetCoordType | 0 | 0 | 补偿坐标系 0=Mark 坐标系、1=平台坐标系 |
| AlignBaseOffset、AlignOffset0..24(+Tip)、AlignBenchOffset0..24、AlnTargetFixOffset0..24 | 全 0 | 全 0 | 基础补偿 + 25 组按序号选用的补偿表 |
| EnableAlnSendTargetOffsetToPLC | 0 | 0 | 置 1 时不用 MMVA 驱动到绝对位，而把绝对位作为"备用轴位"发 PLC |
| AlignCheckInfo/CheckInfo_0 | 检查开、CheckMode 1、阈值 200 | 全关、0.01 | 目标 / 对象间距检查；`NewTargetDis0=28.597853`、`NewObjectDis0=46.081083` 是"本次拍照的产品尺寸"（mm） |
| AlignPosSet | Pos0、Pos1 启用；OnlyUsed=1 | 同 | 参与对位的位置 |
| Aligner2Vs2..5Vs5Type / AlignerWeight / CirclePos / MoveType | 0 / 0.8 / 0 / 0 | 同 | 多点对位算法选择（2 点时用 2Vs2 类型 0） |
| AlignAngleVecticalMode | 2 | 2 | 0：目标−对象=+90°；1：−90°；2：0°（不垂直） |
| AlnOffsetReverseX/Y/D | 0 | 0 | 平台移动量反置 |
| OnlineOffsetInfo | 关；比例 0.7；SPC P1..P12 0.1 | 同 | 实时在线补偿 |
| WeldInfo / 八字 / BendInfo / AlignOffsetByArea | 关 | 关 | 焊接、八字、折弯（WS1/WS2 `EnableBendInspect=1`）、按区域补偿 |
| Target/ObjectPatNum | 2 / 2 | 同 | Mark 数 |
| VObjectEnable / VObjectOffset0,1 | **1** / (8.473808,−8.310079)、(−8.201499,−8.317946) | 0 / 0 | 虚拟对象 Mark 相对真实对象 Mark 的偏移（mm 量级与 §8 像素差经标定换算吻合，约 ±8 mm） |
| All*SearchShutter PatIndex{0,1}_CandIndex{0..4} | 全不启用；曝光 0.001、增益 0、Gamma 1 | 同 | 每模板 × 候选的独立曝光 |
| CalibDMcodeParam/DMcodeParam0,1 | 752×480、搜索框 (25,25,702,430) | 同 | 二维码标定板参数，图像尺寸是别的相机的缺省，未随相机更新 |

### 7. 标定：JobCalibs.xml / JobCalib.xml / CalibMoveImagePos.xml

- JobCalibs.xml 与 Jobs.xml 同构（`JobCalibNum/CurIndex/JobCalibList/FaJobCalibList`，最后用 `CalibLastChdIndex`）。读写 vsBase:18799 / 18972。
- `CalibParam{k}`（每位置）：`PlatMove DX,DY (mm) / DD (°)`、`CamMove DX,DY`、`PlatCalibRefineTime`（精修次数）、`PlatCalibRefineMoveD`、`SearchDelayTime`（移动后到拍照 ms）、`DistorCorrParam`。缺省模板（003）= 0.2 / 0.2 / 0.5°、精修 3 次、100 ms；WS0/001 实调 = **5 / 5 / 8°、精修 0、1000 ms**。WS0/002 参数是缺省、结果却与 001 相同（自动拷贝）。
- `CalibedResult{k}`：`Valid`；`PlatTM` 2×2（本例单位阵）；**`PlatTMH` h0..h8 = 图像→平台的 3×3 单应（行主序）**；`PlatTMH1/2`（全局靶标：图像→靶标、靶标→平台）、`PlatTMH3`；`DistorCorrResult p0..p14 + RMS`；`PlatRefineOffset(H1/H2)`；`MarkPlatCoord`、`MarkImgCoord`；`ObjectMarkImgCoord X0..Y11`、`TargetMarkImgCoord`；`CalibBoard*`；`PlatAxisPos`；`Anlge`（拼写原样）；`CamTM`；`CamPlatAxisPos/CamPlatType`。
- 换算：\(X=\frac{h_0x+h_1y+h_2}{h_6x+h_7y+h_8},\;Y=\frac{h_3x+h_4y+h_5}{h_6x+h_7y+h_8}\)。本例 h = (0.089513, −0.000620, −0.054568, 0.000463, 0.089431, −0.040533, 0.000051, −0.000010, 1)，像素当量约 0.0895 mm/px。
- **12 点标定序列**（ObjectMarkImgCoord = CalibMoveImagePos/Pos0 MovePos0..11，`Count=12`）：P0 起点 (530.23, 474.33)；P1..P8 为 3×3 九宫格外圈，按图像坐标符号依次 (+,+)、(+,0)、(+,−)、(0,−)、(−,−)、(−,0)、(−,+)、(0,+)，步长约 56.8 px ≈ 5 mm = DX；P9、P10 为 ±DD 旋转两点；P11 回到起点（与 P0 差 (0.97, −0.06) px ≈ 0.087 mm，可作重复性指标）。
- `MarkPlatCoord (−11.769, 3.253)`：推断为 Mark 相对旋转中心的平台坐标。用存档 H 把 P0/P9/P10 换到平台并按 +8° 解旋转中心，得 P0−C ≈ (−10.96, 2.45)，方向与量级吻合（偏差可能来自 H 只存 6 位小数）。
- 只标了 Pos0（Pos1 `Count=0`），`CalibedResult1` 与 0 逐字相同——同一相机，结果被复制。`ImageSize_0/1 = 1280×1024`。WS1/WS2 的 JobCalib 001、CalibMoveImagePos、CalibModels 与 WS0 逐字相同。

### 8. 模板文件（Model.xml / .bmp / .pts）

- `ToolType 101 = eBaseRoughSearchTool 基础粗定位`，`301 = eBaseRoughCombineSearchTool 基础组合粗定位`（BaseSearchTool.h:74、88）。
- 101 型字段：`CamParam 1280×1024`；`TrainDataParam`：CoarseScale 5、Accuracy 2、角度 ±5°（标定模板 ±15°）、CycleNumber 1、Grau 4、NoiseThre 10、LengthThre 20、MaskEnable 0；`TrainGuiParam`：PatternTrainRect、QuickTrainAffineRect、SearchRect、ModelPoint（`FixedPosMode 1 = eAnyPoint`，BaseSearchTool.h:57-62）、SecondModelPoint；`SearchDataParam`：SearchNum 1、AcceptScore 0.8、角度 ±5、尺度 1–1、坐标排序关、Gap 64；`TrainResult`：ModelX/Y（= ModelPoint）、Sharpness。
- WS0/001 模板点（px）：目标 Pos0 (586.57, 318.44) / Pos1 (913.34, 337.17)；对象 (401.57, 530.27) / (923.56, 527.80)；虚拟对象 (494.38, 436.76) / (828.31, 433.99)；标定 (530.99, 475.00)，训练框 120×110。SearchData.xml 的上次结果（ImageX, ImageY, ImageD；D 推测为度）：目标 (602.68, 316.31, −0.030) / (929.65, 334.73, −0.115)，对象 (418.55, 527.73, −0.208) / (940.60, 525.26, −0.076)；WS1 的 SearchData 四个点整体 +8 px 左右（如目标 Pos0 (610.77, 315.15, −0.150)），是另一次拍照。每条结果还带 `PlatAxisPos/CamAxisPos/CamAxisPlatformAxisPos`（本例全 0，离线无轴位）和 4 组 `ImageAuxiliary*`。
- 301 型（WS2 检测，"foam旋转"）：两套子模板（无后缀与后缀 1）+ `LineParam0/1` 卡尺（20 个卡尺、投影长 8.51、搜索长 34.04、对比度 10、滤波 1、剔除 20%、按分数排序、极性 2、方向 π/2，掩模 20 槽）+ `CombineResult 0 / MarkDistance 0 / PixelRatio 1 / MaxDistance 10 / MinDistance 0 / FixWithSearch1 0`。多一个 `Model1.pts`。
- `.bmp` = 1280×1024 8 位灰度训练图（1078 B 头 + 1 310 720 B）；`.pts` 头串 `PatternSearchRotBinary_MaskRect_Cycle_Gray16`，是第三方定位库私有二进制（含整幅图），Quartz 无法复用，只能用 .bmp + 训练框重新训练。

### 9. 其它运行目录文件

- **CameraType.xml**：9 个插件 DLL，`LoadEnable` 全 0、`DelayTime 500`（单位推测 ms），型号表含 FrameRate/FrameRateMax/CamPixelFormat（按型号名推断：0 黑白，1–4 各种彩色格式）/Shutter/Gain 范围。源码无解析代码（在 CBBLib 采集库内）。
- **CommonParameters.ini**：海康 MVS SDK 全局：ImageNodeNum 1、GVCP 超时 500 ms、取流模式 0、U3V 包 1 MB、Bayer 插值 2（最优）4 线程。**修改后需重启**（ini:2）。
- **DongleConfig.ini**（GBK）：华睿软加密 / 深思数盾 / 飞天(RY3) / 华睿相机加密 四开关全 1；Bin 版 LogDog=0，VisionASM10 版 LogDog=1（唯一差异）。
- **说明.txt**：CCLink 依赖 MdFunc32.dll；光源依赖 CommonToolDll / ControllerDll / sControllerDll。
- **OptDriverSet.ini**：OPT 相机驱动日志 10 MB、`TriggerCMD=268439592`（0x10001028）、重发间隔 20。
- **ReadMe.txt**：MFC AppWizard 模板文字，无业务信息。
- **operator.txt**：`CLogFileSave` 操作日志（LogFileSave.cpp:10、224-261），格式 `\r\n\r\n[MM_DD_HH_MM_SS_mmm]`，50 条全是空正文时间戳（4/3–1/28），是开发机调试痕迹，**无指令序列**。超限按 `m_lFileSizeMax` MB 直接删文件重写。
- **运行时序（从配置能推出的部分）**：标定每步"发移动→等到位→延时 1000 ms→拍照"；对位每次移动前先读轴位（AskStagePosEachMove=1）；WS1 对象拍照前 200 ms（+第二次 200 ms）；收包上限 30 s。真实指令序列与耗时见 runtime-logs 分片（`Bin/x64/VSLog`）。

## 接口与调用关系

- 本范围被读写的入口（全部在 VisionASM10）：`vcBaseVisionAlign::LoadVisionASMConfig/SaveVisionASMConfig`（vsBase:1535/4636）、`LoadPlatformInfo/SavePlatformInfo`（6746/6898）、`LoadMidPlatformXYDInfo`（7101）、`LoadCommInfo/SaveCommInfo`（9152/9534）、`LoadCommOptionInfo`（9841）、`LoadCameraInfo`（10046）、`LoadPlatformOptionInfo`（12294）、`LoadJobCameraInfo/SaveJobCameraInfo`（14417/14772）、`LoadCalibMoveImagePosInfo`（15063）、`LoadImageIndexInfo/SaveImageIndexInfo`（15366/15643）、`LoadTargetPosInfo/SaveTargetPosInfo`（16381/16938）、`LoadTotalCalibDataInfo/SaveTotalCalibDataInfo`（18799/18972）、`LoadTotalProductDataInfo/SaveTotalProductDataInfo`（19116/19281）、`LoadCalibDataInfo/SaveCalibDataInfo`（19422/20446）、`LoadProductDataInfo/SaveProductDataInfo`（20969/25561）、`Save*SearchToolRepository`（41867–43889，模板目录）、`UpdateCommOptionInfo`（32107）。
- 系统级：`tagSystemOptionConfig`（SystemOptionConfig.cpp:135-270 缺省，~700/~1735 读写 Config.xml）；平台拓扑：`SystemConfigure.cpp:59`（UserCustomPlatformInfo 路径）、`SysPlatformInfo.h:224-`（单平台序列化）；配置工具 `VisionConfig10/VisionASMConfigToolDlg.cpp:103-106`。
- 字段结构体：`Def.h` 的 `tagCommRegAddr`（1790）、`tagCommParamInfo`（2024）、`tagCommOptionInfo`（1574）、`tagPlatformOption`（1060）、`tagCameraParam`（679）；`CBBInclude/vsSocketComm.h:35-59`、`CommProRegDef.h:16-57`、`vsAlignToolParam.h:738-800/1946-2009`、`RegisterAddressDef.h:73-140`。
- 启动编排：`CVisionASMDlg` 初始化循环 VisionASMDLG.cpp:4372-4433（每工位 Load 配置 → 标定 → 品种 → ReSet → InitVisionASM）；设置界面重载 DlgSysEnvironSetting.cpp:1888/1957、DlgSysCommSetting.cpp:452。
- 品种操作 UI：`DlgSysKindAlignView.cpp:3902-3914`（取消新建）、`5601-5740`（拷贝品种连带文件）；`DlgCommParamSetting.cpp:458-480`（UsePlatformComm 勾选）。

## 复刻要点

1. **兼容现场配置的必备语义**：协议 65（KV 上位链路，TCP 客户端）、DM 区、双字寄存器、XYD 参数顺序、三工位基址 100/200/300、偏移表（触发 +0、指令 +2、P1..P5 +4..+12、当前轴位 +14..+18、视觉状态 +48、视觉触发 +50、视觉指令 +52、回复参数 +54..+62、移动目标 +64..+68、临时 +100）。
2. **倍率取系统级**：工位 `UsePlatformComm=0` 时 X、Y 都用 `CommXYUnitExp`、D 用 `CommDUnitExp`（本例 3/3），工位文件里的 4/4/5 不生效。复刻时必须实现同样的"系统级覆盖工位级"优先级，否则数值差 10–100 倍。
3. 坐标方向：对位平台 X=+1、Y=−1、D=+1（参照 X 右、Y 下、顺时针为正）；中间平台 D=−1。需要把两套方向都读进来，按 BetterVision 的用途分开用。
4. 品种 / 标定目录用 `%03d`（1 起），`CurIndex` 0 起；Jobs.xml 平台类型不符、缺段即整体加载失败——导入工具也要这样校验或明确报错。
5. 标定结果以 3×3 单应 `PlatTMH`（图像→平台、行主序、h8=1）为准，`PlatTM` 是旧的 2×2；12 点顺序：中心 → 外圈 8 点 → ±DD → 回中心。
6. 浮点存档 6 位小数；复刻导入时按 6 位解析即可；若 Quartz 自己存，应提高精度但仍能被 BetterVision 风格读取。
7. 共享相机：主相机所在工位负责打开相机，副工位按 (平台, 相机) 引用主相机。
8. 跨工位传对象：WS0 写、WS1 读 DM1100（RWObj），这是 PLC 侧不改程序时必须保留的数据通道。
9. 模板 .pts 不可复用，迁移只能用 .bmp + PatternTrainRect / ModelPoint / SearchRect / 角度范围 / AcceptScore 在 HALCON 重新训练；`ModelPoint` 是对外输出的参考点（FixedPosMode=1 任意点），不是训练框中心。

## 疑点与缺陷

1. **单应矩阵精度损失**：XML 写 6 位小数，`h6=0.000051`、`h7=−0.000010` 只剩 1–2 位有效数字；在 x≈1280 处舍入误差 5×10⁻⁷ 会让分母变化约 6×10⁻⁴，换算到 100 mm 量程约 0.06 mm。重启后用的就是被截断的矩阵。
2. 用存档 H 和 SearchData 复算目标间距得 27.23 mm、对象间距 43.90 mm，与 `NewTargetDis0=28.597853`、`NewObjectDis0=46.081083` 不一致；后两者应来自另一次拍照，不能拿来校验 H。
3. `PlatInfo.DCType=+1` 与 `PlatXYDInfo.DCType=−1` 相反，同一台 XYD 平台存在两套 D 方向，复刻时若混用会导致旋转补偿符号相反。
4. 寄存器区重叠风险：WS0 基址 100 + 临时区偏移 +100 = DM200，与 WS1 基址 DM200 重合；WS0 `TempRegAddress=200` 同样落在 WS1 区内；WS1、WS2 的 `TempRegAddress` 都是 1000，WS2 的 `RWObjAddr` 缺省也是 1000。只要用到临时区就会互相覆盖（具体是否用到见协议分片）。
5. 三个工位共用同一 `127.0.0.1:40001`，各自建一条 TCP 客户端连接；对端（KV 模拟器 / 真 PLC）需支持多连接。
6. WS0 当前品种 `CurIndex=1`（002），但 002 只有缺省 Job.xml、没有任何模板，启动即处于"无模板"品种。
7. `CamParam` 的 640×480 与实际 1280×1024 不符、`CalibDMcodeParam` 是 752×480：结构体缺省未随相机刷新（离线 `CameraEnabled=0` 时更明显）。
8. 工位级 `CommOptionInfo` 的 4/4/5 与系统级 3/3 并存，界面上看到的值取决于是否勾选 UsePlatformComm，容易误判现场倍率。
9. `CommTimeOut=30` 在接收循环里未使用，实际是硬编码 30 s；`SystemOptionConfig.h:94` 注释写 ms（那是光源结构）。
10. 拼写原样保留：`Anlge`、`AlignAngleVecticalMode`、`RegiterType`、`HightLowerChange`、`EnableMulitWS`、`EnablePlatfromXYDSend`、`CamExporse`、`CamremaAuthorizeNode`、`EnableSearchCindidate`、`BendPrecisionJudeMode`——导入器必须按原拼写匹配。
11. CameraType.xml 声明 `encoding="GB2312"`，而其余 XML 无声明、中文按 UTF-8 存（Config.xml 的"预对位"等），编码不统一。
12. `RLength=100` 只在 D 直线驱动时有意义，本例 DDType=0（直驱），属无效配置项。
13. `operator.txt` 只有时间戳没有正文，`SaveLogRecord` 的 `bTime=FALSE` 分支会把传入文本整个丢掉（LogFileSave.cpp:234-237）。
14. Jobs.xml / JobCalibs.xml 解析失败时启动流程静默调用 `InitTotalProductDataInfo / InitTotalCalibDataInfo` 重建缺省（VisionASMDLG.cpp:4399-4427，原弹框已注释"Summer0720 不进行提示"）：一个手改坏的 Jobs.xml 会让全部品种"消失"，之后任何保存都会用缺省覆盖原文件。Quartz 导入时应报错而不是静默重建。
