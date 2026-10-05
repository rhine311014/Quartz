# dead-SystemConfigure-2 旧版 CSystemConfigure：硬编码「客户项目目录」+ 旧 SysConfigs.xml 读写（未参与编译）

> 文件：`VisionASM10/SystemConfigure-2.cpp`，27 158 行、1 221 489 字节、UTF-8 带 BOM，`dead:true`。
> 对照的现行文件：`VisionASM10/SystemConfigure.cpp`（2 582 行）+ `VisionASM10/SystemConfigure.h`（109 行）。
> 读法：20 个函数中，除 `ConfigCustomPlatformInfo` 外全部逐行读过（1–460、25 160–27 158）；`ConfigCustomPlatformInfo`（25 163 行，97% 是同构赋值）用 python 逐行分类（每个非空非注释行都归入「公司分支 / 项目 case / 系统 / 平台字段赋值 / push_back」之一，**未归类行 = 0**），并另外逐行精读了 16 段代表性区间（856–1035、2096–2515、3730–3880、4574–4973、10349–10473、11870–11975、17932–18241、19140–19274、19895–20104、20580–20699、20699–20858、21127–21296、21622–21766、22440–22848、22990–23449、23592–23686、23900–24117、24100–24169、25036–25254），全部 1 072 行非平凡注释也已通读。
> difflib（逐行、空白归一）：整体相似度 0.0508，相同行 755 行；8 个小访问函数逐字相同，其余见下文「差异」。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| 文件头 `#include` / `THIS_FILE` / `DEBUG_NEW` | 1–13 | 与现行相同 |
| `CSystemConfigure::CSystemConfigure` | 19–39 | 置系统数 1、当前系统 0、平台数 0；XML 路径 = exe 目录 + `\VSConfig\SysConfigs.xml`；版本默认 "1.0.0"/"1.1.0"；调 `ConfigCustomPlatformInfo` |
| `CSystemConfigure::~CSystemConfigure` | 41–44 | 空 |
| `CSystemConfigure::GetSoftwareVersion` | 47–51 | 版本 = 标准版本 + "." + 项目版本（每次重算并回写成员） |
| `CSystemConfigure::GetSoftwareStandardVersion` | 54–57 | 取标准版本 |
| `CSystemConfigure::GetSoftwareProjectVersion` | 60–63 | 取项目版本 |
| `CSystemConfigure::GetSystemNum` | 66–69 | 取系统数 |
| `CSystemConfigure::GetSystemInfo` | 72–81 | 下标越界（<0、≥m_nSystemNum、≥vector.size）返回 FALSE，否则拷出 |
| `CSystemConfigure::GetCurSystemIndex` | 84–87 | 取当前系统序号 |
| `CSystemConfigure::ConfigCustomPlatformInfo` | 92–25254 | **硬编码项目目录**：按 `nCompanyName` + `nProjectIndex` 选中 1 个项目，填系统表与平台表 |
| └ `if (0)` 测试系统块（"测试系统1.9.0.1"，2016.11.01） | 115–203 | 死代码：1 系统 2 平台、Socket + CmdFast、PLC 基址 100 |
| └ 局部 `enum enumSysCompanyName` / `SysCompanyName` | 207–244 | 35 家客户编号（0 博视 … 38 易天），编译期写死 `nCompanyName = eCOMPANY_JiYin`（248） |
| └ 各公司分支（详表见「项目目录」） | 251–25253 | 34 个 `if (eCOMPANY_X == nCompanyName)` 块、197 个 case |
| `CSystemConfigure::LoadPlatformInfo` | 25256–25558 | v0 格式：在成员 `m_XMLConfigurator` 当前层找 `<WSn>` 读 37 个键（大多必有，缺即 FALSE） |
| `CSystemConfigure::SavePlatformInfo` | 25560–25801 | v0 格式：写同一组 37 个键 |
| `CSystemConfigure::LoadSystemConfigInfo()` | 25803–25833 | v0：读 `SysConfigs.xml` → `<SysConfig><WSNum>`（1..15）→ 逐个 `LoadPlatformInfo("WS%d")` |
| `CSystemConfigure::SaveSystemConfigInfo()` | 25835–25861 | v0：删旧 `<SysConfig>`、写 `WSNum` 与各 `WSn`，再存盘 |
| `CSystemConfigure::LoadSystemConfigInfo(CString)` | 25864–26675 | v1：`SysConfig/Sys%d/WS%d` 全量 108 键读入（全部可选键） |
| `CSystemConfigure::SaveSystemConfigInfo(CString)` | 26678–27056 | v1：同一 108 键写出 |
| `CSystemConfigure::GetSysPlatformInfo(int, SysPlatformInfo&)` | 27058–27091 | 当前系统内第 n 个平台 = 全局表[off + n]（与现行逐字相同） |
| `CSystemConfigure::SetSysPlatformInfo` | 27093–27105 | **按全局下标直接写**（现行改为按当前系统偏移写） |
| `CSystemConfigure::GetSysPlatformInfo(int, int, SysPlatformInfo&)` | 27108–27123 | 指定系统+平台（与现行相同） |
| `CSystemConfigure::GetPlatformNum` | 27127–27139 | 当前系统的平台数（与现行相同） |
| `CSystemConfigure::SetPlatformNum` | 27141–27158 | 0≤n<16 才生效；resize，新增项存储路径 `\VSConfig\WS%d`（与现行相同） |

## 工作原理

### 1. 这是哪个年代的版本（历史定位）

- 标准版本写死 `V1.98.1`（95），现行是 `V1.102.26`（SystemConfigure.cpp:986）；项目注释日期 2016.01.04 – 2019.03.01（2016 年 43 个、2017 年 109 个、2018 年 41 个、2019 年 1 个）。文件时间戳 2026-01 只是拷贝时间，内容是 2019 年前的旧版。
- **它已无法对现行头文件编译**：用到的 `m_strXMLFilePath`（29–30）在现行头里被注释掉（SystemConfigure.h:97）；`LoadPlatformInfo/SavePlatformInfo` 与无参 `Load/SaveSystemConfigInfo` 在头里标「暂时废弃」并注释（SystemConfigure.h:42–43、80–81）；大量 `SysPlatformInfo` 字段在现行 `SysPlatformInfo.h` 中已不存在（见 §6）。
- 现行版的设计转向：项目目录被砍到 3 个公司各 1 个 case（`VisionTest/LianDe/M2`，SystemConfigure.cpp:1000–1219），新增「用户自定义平台配置」`UserCustomPlatformInfo.xml` / `DefaultPlatformInfo.xml`（SystemConfigure.cpp:58–79、132–530、897–981），通信相关字段整体迁出 `SysPlatformInfo` 进入 `CCommParamInfo`（vsVisionAlignDef.h:2024–2034）。旧版这两样都没有。

### 2. 系统 / 平台两级模型（与现行一致，旧版是原型）

- `CSystemInfo`：`m_strSystemName`、`m_nSystemIndex`、`m_nSystemOffsetIndex`、`m_nSystemPlatformNum`（SystemConfigure.h:21–34）。一个软件包可内置多套可选「系统」，运行时由 `CSystemOptionConfig::m_nCurSystemIndex` 选择当前系统（99–105：先 `LoadSystemOption()`，失败则 `SaveSystemOption()` 生成默认）。
- 偏移公式（每个 case 都同样写，如 130、276）：
  - $\mathrm{off}_0 = 0$，$\mathrm{off}_k = \mathrm{off}_{k-1} + \mathrm{platnum}_{k-1}$
  - 全局平台下标 $g = \mathrm{off}_s + p$；平台目录 `\VSConfig\WS{g}`（166 等 410 处；仅风华 2.203/2.206 写成 `WS{p}`，4970 等，单系统时等价）。
- 访问：`GetSysPlatformInfo(n)` 先把越界的当前系统号钳成 0，再要求 `0 ≤ n < size` 且 `n < platnum_cur`，返回 `vec[off_cur + n]`（27058–27078）。`GetPlatformNum()` 返回 `platnum_cur`（27127–27139）。

### 3. ConfigCustomPlatformInfo：硬编码项目目录的结构

**选择机制（编译期写死）**：
1. `nCompanyName` 局部变量写死为 `eCOMPANY_JiYin`（248）。
2. 每个公司块内 `int nProjectIndex = N; switch(nProjectIndex)`，`case N:` 填配置后 `return;`；`default:` 直接 `return;`（例 2499–2503）。
3. 因此整个软件只会落到一个项目；本文件编译时会得到 **集银 13.221**（23086–23350）：2 系统（3 平台 + 2 平台），三菱 Q 网口二进制。

**每个 case 的固定骨架**（以 256–362 为例）：项目版本串 → `m_nSystemNum` → 逐系统：填 `CSystemInfo` → `push_back` → `{ m_nPlatformNum = n; SysPlatformInfo sysPlatformInfo; 逐平台：一串字段赋值 → 存储路径 → push_back }` → `return`。

**字段继承语义（复刻 catalog 时最容易踩）**：同一系统内多个平台**复用同一个 `sysPlatformInfo` 对象**，后一平台只覆盖它显式赋值的字段，没写的沿用前一平台的值；只有进入下一个系统的 `{}` 才重新构造。全文件有 22 处继承，其中改变语义的：
- 诚亿 1.19 系统1 平台1 继承了平台0 的 `m_eExProtocolType = eExProReserved1`、`m_bEnableMultiCalibExtension = TRUE`、`m_nMultiCalibExtensionMaxNum = 2`（2146–2148 → 2169）。
- 风华 2.13 平台1/2 继承 `m_bPlatformPick = TRUE`（3782 → 3804、3838），注释只说平台0 是拾取。
- 鑫三力 6.61 平台3/4 继承 `m_bAreaInspectToolEnable = TRUE`（17986 → 18029、18060）。
- 鑫三力 6.161「共享相机」平台2/3 继承 `m_bShareCamSystem = TRUE`（20015 → 20027、20057），即三平台全部共享相机。

**项目目录总量**：34 个公司块（13 个空块：深科达、诺峰、风华一部/五部、先河、华鑫精工、德尚、信科、三齐、普天达、中易恒、大川，以及无块的博视 0），22 家有项目，**197 个 case、414 个平台定义、24 个多系统 case**。

| 公司（编号） | 行区间 | case | 写死的 nProjectIndex | 主要协议（平台数） |
|---|---|---|---|---|
| 诚亿 ChengYi(1) | 251–2507 | 1–16、18、19 | 19（5 系统） | CmdFast 24、Yamaha 14、Q 二进制 1、松下 1 |
| 风华二部 FengHua_2(2) | 2508–5658 | 1–16、18、19、201–206 | 205 | 横河网口 ASCII 39、CmdFast 10、松下 3、Q 二进制 2 |
| 福和达(3) | 5659–6438 | 1–8 | 8 | CmdFast 13 |
| 三钻(5) | 6439–6525 | 1 | **0（无此 case → 空配置）** | CmdFast |
| 鑫三力(6) | 6526–20099 | 1–41、101–145、61、146–161 | 147 | 基恩士网口上位链路 117、CmdFast 95、Q 二进制 8、基恩士串口上位链路 6 |
| 凯达扬(7) | 20100–20693 | 1–6 | 4 | CmdFast 7、三菱 FX 串口 2 |
| 四维(8) | 20694–22035 | 1–11、20 | 9 | CmdFast 22 |
| 精运达(9) | 22036–22507 | 1–3 | 1 | CmdFast |
| 鼎晶(10) | 22508–22685 | 1–2 | 2 | CmdFast |
| 盛德鑫(11) | 22686–22809 | 1 | **0（空配置）** | 基恩士网口（双字） |
| 劲拓(12) | 22810–23083 | 1–3 | 3 | CmdFast（三个 case 都没设项目版本） |
| 集银(13) | 23084–23434 | 221、201 | 221（全局选中） | Q 二进制 6 |
| 联得(16) | 23441–23677 | 1–3 | 2 | CmdFast/基恩士/Q 二进制 |
| 鑫义合(18)/吉特(19)/智云(20)/仕诺微(21)/安德瑞(30) | 23683–24246 | 各 1 | 1 | 基恩士 / CmdFast / **Epson** / CmdFast / CmdFast |
| 振力达(31) | 24247–24686 | 1–3 | 1 | 基恩士网口 7 |
| 成大(36) | 24705–25040 | 1 | 1（3 系统） | CmdFast |
| 春和(37) | 25041–25161 | 1 | 1 | Q 二进制，基址 1000 |
| 易天(38) | 25162–25253 | 1 | 1 | 基恩士网口 |

**鑫三力 case 编号规律**：1–41 是 RS232「指令」版（`eSerial + eProCmdFast`），101–141 是**同一批机型**改成「读写寄存器」版（11888 注释「读写寄存器」，`eSocket + eProRegKeyenceSocketPCLink + m_bRegiterType=FALSE`），版本号 6.1xx 对应 6.xx。说明同一套视觉流程可由「指令协议」或「PLC 寄存器链路」任选一种驱动，二者共用平台/相机/对位配置。

### 4. 字段全集与取值分布（含枚举数值，便于读旧 XML）

| 字段 | 取值分布（414 个平台） | 枚举数值 / 含义（定义处） |
|---|---|---|
| `m_ePlatformType` | 全是 ePlatformXYD | 0 |
| `m_eMidPlatformType`（实际轴型） | XYD 314、XYPD 55、XY 21、X 8、X1X2Y 5、XDPY 5、XD 2、YD 2、XDPY1 1、XY1Y2 1 | XYD=0、X1X2Y=1、XY1Y2=2、XY=3、XD=7、YD=8、XDPY=9（Y 向标定用相机轴，三力）、XDPY1=10（Y 向标定在 Y 平台吸放，风华）、XYPD=11、X=12（四维焊接）（CBBInclude/vsAlignToolDef.h:318–337） |
| `m_eCommType` | Socket 222、Serial 192 | eSerial=0、eSocket=1、eCCLink=2（vsComm.h:30–36） |
| `m_eProtocolType` | CmdFast 198、KeyenceSocketPCLink 129、YokogawaSocketAscii 39、MitsubishiQSocketBinary 20、CmdYamaha 14、KeyenceSerialPCLink 6、PanasonicSerialMewtocol 4、MitsubishiFXSerialAscii 2、CmdEpson 2 | CmdFast=0、CmdVS=1、CmdYamaha=2、CmdEpson=3、RegBase=10、Panasonic 串口=21、Q 网口二进制=34、FX 串口=41、横河网口 ASCII=51、基恩士串口上位链路=62、基恩士网口上位链路=65（CBBInclude/CommProRegDef.h:16–57） |
| `m_eExProtocolType` | eExProReserved1 ×4（诚亿 1.19、四维 8.9） | Default=0、Reserved1=1「扩展通用指令 Fast 及相应寄存器指令」（CommProRegDef.h:139–148） |
| `m_eCmdParamOrderType` | XYD 403、YXD 11（诚亿雅马哈机器人、风华 2.1–2.5） | XYD=0、YXD=1：指令参数轴发送顺序（CommProtocolProcess.h:642–646） |
| `m_nPlcBaseRegAddr` | 0 ×366；6300×10、6200×9、6000×4、6100×4、1000×3、6400、6500、2000、2100、2200、2300、2400 各 1；11 个平台未赋值（雅马哈 + 诚亿 1.10） | PLC 寄存器基址（只在横河/三菱/松下/一处 CmdFast 用到非 0） |
| `m_bRegiterType` | FALSE 142（基恩士网口 117、Q 二进制 8、基恩士串口 6、CmdFast 10、松下 1）、TRUE 2（盛德鑫） | 现行注释：读写 PLC 寄存器单字/双字，**默认 TRUE=双字**（vsVisionAlignDef.h:2030、2044）；旧注释 2472「单字节」即单字 |
| `m_eMotionControlType` | eMCNo 400、eMCYamahaRobot 10、eMCYamahaRobot340 4 | 现行已删除该枚举与字段 |
| `m_nCamNum / m_nPositionNum` | (1,2) 228、(2,2) 116、(4,4) 41、(3,4) 8、(2,4) 8、(6,8) 4、(6,6) 3、(8,8) 2、(3,3) 1、(3,8) 1、(1,1) 1 | 位置数一般 = 2×每侧 Mark 数 |
| `m_eCamPlatformType` | 全是 eCamPlatformSepFix | 0「独立固定安装」（vsAlignToolDef.h:291–299） |
| `m_eAlignerTargetType` | 全是 eTargetOnline | 现行枚举已注释掉（CBBInclude/vsAlignToolParam.h:369–373） |
| `m_eAlignerTargetMoveType` | NoMove 252、MoveByPlatform 162 | 0 不随平台移动、1 随平台移动（CBBInclude/vsBaseAlignTool.h:106–110） |
| `m_eAlignerObjectType` | Online 378、Virtual 25、Bench 11 | 现行枚举已注释掉（vsAlignToolParam.h:377–382） |
| `m_eAlignerObjectMoveType` | 全是 MoveByPlatform | 1 |
| `m_eAlignerMode` | 全是 eDotToDotAligner | 现行枚举已注释（还曾有点到线/线到点/线到线/优化，vsAlignToolParam.h:386–393） |
| `m_bTargetObjectCamSeparate` | TRUE 68 | 目标/对象相机分离 |
| `m_bTarObjCamSepNoAxisCalib` | TRUE 14 | 分离时不做轴标定 |
| `m_bTarCamWithDiffObjCam` | TRUE 2（四维 8.9） | — |
| `m_bPlatformPick` / `m_ePickCamPlatformType` | Pick TRUE 16（显式），相机全 SepFix | 拾取 |
| `m_bDiffPosWithSameCalibInfoEnabled` | TRUE 29 | 多位置共用一套标定；几乎都出现在 X/XY 无 D 平台（IC 上料、焊接） |
| `m_bInspectEnable` | TRUE 6（鑫三力 6.61、6.146） | 检测功能 |
| `m_bEnableObjectCalibBench` / `m_nObjectCalibBenchIndex` | TRUE 1（四维 8.2）/ 1 | 对象标定基准 |
| `m_bTargetCalibUseBoard` | TRUE 1（四维 8.2） | 目标用标定板 |
| `m_bEnableMultiCalibExtension` / `MaxNum` | 2 处，MaxNum 2 / 1 | 单产品多标定扩展 |
| 位置虚拟/方向模式 | 凯达扬 7.6 一处：Obj 位置数 2、Tar 位置数 4、对象虚拟模式开、两个 DirectionMode=1 | 20619–20626：「0：位置56水平；1：位置56竖直」（目标）、「0：位置12水平；1：位置12竖直」（对象） |
| `m_nDisplayArrayMode[0..7]` | 4 处：诚亿 1.16（6 相机 6 位置）= [1,0,6,2,4,3,7,5]（1973–1980）；凯达扬 7.6 = [2,0,3,1,6,4,7,5]（20667–20674）；四维 8.9 两系统 = [0,1,4,5,2,3,6,7]（21687、21745） | 位置→显示窗映射，缺省恒等；注意 1.16 只有 6 个位置却给了 8 项映射 |
| `m_nPositionShowMode` | 1 处为 1（精运达 9.3 平台3） | — |
| 授权类 | ExpireWarning TRUE 41、UseDongleID TRUE 32、UseSpecialComm TRUE 18（全在诚亿）、UseDongleAuthorize TRUE 2、RegisterSuccess 全 FALSE | `UseSpecialComm` 现行注释「与 PLC 使用特殊握手命令，诚亿定制」（vsVisionAlignDef.h:2033） |
| 定位工具开关 | 9 个基础工具（Quick/Pattern/Line/Corner/Circle/FixedPos/Cross/PatCorner/ProCircle）几乎全 TRUE；风华 2.203–2.206 显式写了 24 个新工具开关（4944–4967） | 工具菜单裁剪 |

### 5. 由目录归纳出的现场工位拓扑（复刻时要能配出来）

| 拓扑 | 典型字段 | 例 |
|---|---|---|
| 单相机上料 | cam1/pos2、Tmv、Online | 鑫三力 6.1（6531）、联得 16.1 |
| 双相机预压（FOG/COG） | cam2/pos2、Tfix、Online 或 **Virtual 对象** | 诚亿 1.1 平台0（256）、精运达 9.1 |
| 「双平台三相机全自动」 | 平台0 = 双相机预压 Tfix+Virtual；平台1 = 单相机上料 Tmv | 诚亿 1.1、福和达 3.3、仕诺微 21.1、振力达 31.1 |
| 四相机贴合（背光/液晶） | cam4/pos4、Tfix、TargetObjectCamSeparate | 诚亿 1.10、鑫三力 6.24 |
| 3 相机 4 位置 | 2 固定相机拍目标 + 1 相机移动拍对象两位置（4578 注释） | 风华 2.201 |
| 2 相机 4 位置 | 目标、对象各 1 相机，大视野拍两点（23121 注释） | 集银 13.221 |
| 6 相机 8 位置「2VS4」 | 对象 2 相机、目标 4 相机，对象位置虚拟、显示映射 | 凯达扬 7.6（20580） |
| 拾取 | PlatformPick、Tfix | 易天 38.1、鑫三力 6.27、集银 13.221 平台1/2（「背光拾取，拍一次，定位多个，发送多个拾取位置」23207） |
| 焊接（只有 X 轴） | MidPlatform=X、DiffPosWithSameCalibInfo | 风华 2.16（4 平台基址 2100–2400）、四维 8.5、劲拓 12.3 |
| IC 上料（XY 无 D） | MidPlatform=XY、DiffPosWithSameCalibInfo | 鑫三力 6.15 |
| X+XYD 上料（基准台对象） | AlignerObjectType=Bench、Tmv | 鑫三力 6.31（10391）、成大 36.1 |

### 6. 被删 / 迁移的字段与功能（历史设计）

- **通信配置原本挂在平台上**：`m_eCommType / m_eProtocolType / m_eExProtocolType / m_nRegDataTypeIndex / m_bRegiterType / m_eCmdParamOrderType / m_bUseSpecialComm` 现行全部迁到 `CCommParamInfo`（vsVisionAlignDef.h:2024–2034）。
- **PLC 基址 `m_nPlcBaseRegAddr` 已删**，全仓库只在本死文件出现；现行改由通信对象的 `m_lRegAddress` 注入 `CCommProtocol::SetPLCBaseRegAddr`（vsBaseVisionAlign.cpp:30551、30564 等，CommProtocolProcess.h:983–988）。
- **雅马哈机器人运动控制** `m_eMotionControlType`（eMCYamahaRobot/340）+ 「机器人示教范围」加载已整段注释（VisionASMDLG.cpp:4382–4397）；但 `eProCmdYamaha` 协议分支仍在（CommProtocolXYDFast.cpp:253）。**Epson 协议**在通信类型下拉里被注释掉（DlgCommTypeSetting.cpp:193）。
- `AlignerTargetType / AlignerObjectType（Virtual、Bench） / AlignerMode（点线/线线）/ BenchMarkAmend` 已从现行 Load/Save 中注释（SystemConfigure.cpp:1985–2010），枚举定义也被注释。
- 位置虚拟模式、位置方向模式、`TargetGuanLianUse4Points`、`PositionShowMode`、`InspectEnable`、`VirtualObjectEnable`、`CalibTargetEnable`、注册/加密狗/到期提醒、30 余个工具开关都不再存在于 SysConfig XML（现行只剩 38 个键）。
- 现行新增而旧版没有的键：`ShareCommEnable / ShareCommIndex / ShareCommPlatformParallel / ProductFaChd / LoadSingleProductSearchToolEnableFaChd / ShowMode / ObjectInDifferentComputer / TargetInDifferentComputer`。

### 7. 旧版持久化格式（两代）

**v0（无参版，`SysConfigs.xml`，25803–25861 + 25256–25801）**
```
<SysConfig><WSNum>n</WSNum><WS0>…37 键…</WS0>…</SysConfig>
```
- 读：`WSNum` 必须 1..15，否则 FALSE（25819）；`SetPlatformNum(n)` 后逐个 `LoadPlatformInfo`，用 `bAll = bAll && Load(...)`，**第一个失败后后续平台不再读取**（短路，25830）。
- 每个 WSn 内必有键（缺一即 FALSE）：PlatType、MidPlatType、CommType、CamNum、PosNum、CamPlatType、AlignerTargetType、AlignerTargetMoveType、BenchMarkAmend、AlignerObjectType、AlignerObjectMoveType、AlignerMode、CmdParamOrderType、ProtocolType、RegDataTypeIndex、MotionControlType、TargetObjectCamSeparate、TarObjCamSepNoAxisCalib、TarCamWithDiffObjCam、EnableTargetBench、QuickSearchToolEnabled、PatternSearchToolEnabled、LineSearchToolEnabled、CornerSearchToolEnabled、CircleSearchToolEnabled、FixedPosSearchToolEnabled、PatternCornerSearchToolEnabled、PlatformDetailSavePath；可选键：ObjectPositionNum、TargetPositionNum、Target/ObjectPositionVirtualMode、EnableTarget/ObjectPositionVirtualMode、Target/ObjectPositionDirectionMode、TargetGuanLianUse4Points。**v0 没有 PlcBaseRegAddr、ExProtocolType、RegiterType**——那时基址只能靠硬编码。
- 写：要求 `m_nPlatformNum == vector.size()`（25837）；找到旧 `<SysConfig>` 先 `DeleteElem` 再重建；任一平台写失败则整份不存盘（25860）。

**v1（带路径版，25864–27056；现行同名函数是其删减版）**
```
<SysConfig><SoftwareVersion/><SoftwareStandardVersion/><SoftwareProjectVersion/>
  <SystemNum/><CurSystemIndex/>
  <Sys0><SystemName/><SystemIndex/><SystemOffsetIndex/><SystemPlatformNum/>
        <WS0>…</WS0>…</Sys0>…</SysConfig>
```
- 平台元素名是**系统内序号** `WS%d`（不是全局下标）；平台键全部 `FindElem` 可选，缺则保留结构体默认值；108 个键的完整顺序：PlatName、PlatIndex、PlatType、MidPlatType、CommType、CamNum、PosNum、ObjectPositionNum … PlcBaseRegAddr、RegiterType … DisplayArrayMode{DisplayArrayMode0..7}、PlatformDetailSavePath（26746–27044）。
- `DisplayArrayMode` 读入时若某个 `DisplayArrayMode%d` 缺失，取恒等值 i（26645–26653）；循环上限 `MAXPOSNUM`。
- 与现行相比的行为差异：旧版**进函数就清空** `m_vSystemInfo/m_vSysPlatformInfo`（25866–25867），中途失败会留下半张表；现行改为临时 vector、全部成功后再替换（SystemConfigure.cpp:1777–1781、2223–2224）。

### 8. 访问器差异

- `SetSysPlatformInfo`：旧版按全局下标写 `vec[n]`（27093–27105）；现行与 Get 对称，按 `vec[off_cur + n]` 写并检查 `n < platnum_cur`（SystemConfigure.cpp:2497–2529）。多系统时旧版会写错平台。
- 构造函数：旧版不建 `VSConfig` 目录、不读写用户自定义 XML、`m_strSoftwareProjectVersion` 缺省 "1.1.0"（现行 "1.1"）。

## 接口与调用关系

- 本范围调用：`CSystemOptionConfig::LoadSystemOption/SaveSystemOption/m_nCurSystemIndex`（SystemOptionConfig.h；99–105）、`vcXMLConfigurator::Load/Save/FindElem/AddElem/EnterElem/LeaveElem/GetElemData/SetDoc/DeleteElem/ResetDocElemPos`（svXMLConfigurator.h）、`SysPlatformInfo` 结构体（SysPlatformInfo.h，旧字段集）、`GetModuleFileName`。
- 谁调用（现行同名接口，旧版签名一致）：`GetSysPlatformInfo` 被大量对话框调用（CDlgWeldInfo.cpp:627、DLGBendSetting.cpp:1220 等）；`SetSysPlatformInfo` 被授权工具调用（vsAuthorizeXMLTool.cpp:135–409）——旧版的「全局下标写」在多系统下会被这些调用触发；`SaveSystemConfigInfo(path)` 被系统信息导出调用（DlgSystemInfo.cpp:814）；`SysConfigs.xml` 与无参 Load/Save 在现行仓库已无任何调用。
- 通信侧对应物：`CCommProtocol::SetPLCBaseRegAddr`（CommProtocolProcess.cpp:149），现行由 vsBaseVisionAlign.cpp:30551/30564/30613/30626/30720/30775 用通信配置 `m_lRegAddress` 设置；测试路径写死 100（vsBaseVisionAlign.cpp:30024、30084），与本文件 `if(0)` 测试块的基址 100（158）一致。

## 复刻要点

1. **PLC 链路必须按「平台」独立配置**：协议类型、通信类型、寄存器基址、单字/双字、指令参数轴顺序都可能逐平台不同；同一机台的不同平台可混用指令协议与寄存器协议（风华 2.13：平台0 串口 CmdFast 基址 6000、平台1/2 三菱 Q 网口二进制基址 6100，3766–3820）。
2. **多个平台可共用同一基址**（风华 2.204 四个平台都是 6300，5040 起；春和两平台都是 1000，25090/25127；横河项目成对出现 6200/6300、6000/6100、6400/6500）。说明基址之外还有按平台区分的机制（各平台独立连接/独立 PLC，或协议内带平台号）——复刻前要在通信分片里确认，不能假设「基址唯一标识平台」。
3. **单字/双字缺省值**：结构体缺省是双字（TRUE），而基恩士上位链路 / 三菱 Q 二进制的现场项目几乎都显式设成单字（FALSE）。Quartz 的寄存器读写要同时支持 16 位与 32 位，且默认值要对齐 BetterVision（双字），否则老现场 XML 缺键时会读错数。
4. **指令参数轴顺序 YXD**：`eCPOrderYXD=1` 时指令里轴值顺序为 Y、X、D（雅马哈机器人项目及风华早期 CmdFast 项目），必须原样支持。
5. **扩展协议 eExProReserved1**：「扩展通用指令 Fast 及相应寄存器指令」，与多标定扩展一起出现（诚亿 1.19、四维 8.9）——说明有一套扩展指令集与多标定绑定，需在协议分片确认。
6. **全局平台下标与目录**：$g = \mathrm{off}_s + p$，平台数据目录 `\VSConfig\WS{g}`，多系统共享一张平台表；导入老配置时按此映射。
7. **版本串**：`标准版本 + "." + 项目版本`，例 "V1.98.1.13.221.0"；若 PLC 侧有软件版本上传（CommCimDataSend 的 `m_bEnableSoftwareVersionSend`，CommProtocolProcess.h:658），版本格式要能自定义成 BetterVision 的样子。
8. **读取老 SysConfig XML 的兼容**：v1 键名和顺序见 §7；v0 用 `WSNum` 根键。读时一律「缺键用默认」，不要像 v0 那样缺键即整体失败。

## 疑点与缺陷

- **平台数与 push 数不符**：风华 2.13 `m_nSystemPlatformNum = 1`、`m_nPlatformNum = 1`，却 push 了 3 个平台（3752–3869）；`if(0)` 测试块同样 1 vs 2（131、135、167、198）。多出来的平台只能靠全局下标访问。
- **字段继承导致隐性配置**：见 §3（ExProtocol/多标定、Pick、AreaInspect、ShareCam 被后续平台继承）。
- **选中的项目号不存在**：三钻 `nProjectIndex = 0`（无 case 0）、盛德鑫 `nProjectIndex = 0`（22688）→ 落入 default 直接 return，系统表为空；之后 `GetPlatformNum()` 对空 vector 取 `[0]`（27135）是未定义行为（现行同样无空表保护）。
- **公司未匹配时同样空表**：`nCompanyName` 落在空公司块（如深科达）时函数结束不产生任何系统。
- **版本串错/缺**：鑫三力 case 127 版本写成 "6.27.0"（应 6.127.0）；风华 case 202 复用 "2.201.0" 且无注释；劲拓 3 个 case 与春和 1 个 case 没设项目版本 → 用构造缺省 "1.1.0"。
- **注释与代码不符**：诚亿 case 14 抬头写「1.13」（1712）；集银 case 221 抬头写「13.220」（23093）；成大 case 抬头写「9.01 大成科技」（24713）；鑫三力 6.156 抬头写「6.155」；平台注释「第2个平台」实际是 `m_nPlatformIndex = 0`（888、2128）。
- **疑似错配**：风华 2.202 平台0 `CamNum=1` 却 `TargetObjectCamSeparate=TRUE`（4806、4819）；串口协议跑在 Socket 上：诚亿 1.19 系统5（`eSocket + eProRegPanasonicSerialMewtocol`，2458–2469）、风华 2.203 两个平台同样（4919、4931）、鑫三力 6.41/6.141（`eSocket + eProRegKeyenceSerialPCLink`）——可能是串口服务器透传，也可能是笔误。
- **凯达扬 case 6 缺 `break;`**（20684–20685），落入 default 的 `return`，因 case 内已 return 无实际影响。
- **v0 LoadPlatformInfo 早退不 LeaveElem**：任一必需键缺失时直接 `return FALSE`（例 25276），XML 游标停在 `<WSn>` 内；外层又因 `&&` 短路不再读后续平台。
- **v1 Load 读项目版本用错键**：第二次 `FindElem("SoftwareStandardVersion")` 本应是 `SoftwareProjectVersion`（25899–25903），项目版本永远读不进；现行原样保留（SystemConfigure.cpp:1807–1811）。
- **v1 Load 先 AddElem 再 FindElem**（25929–25930）：读文件时向内存文档插入空 `Sys%d` 元素，靠「从当前位置向后找」才找到原元素；现行原样保留（SystemConfigure.cpp:1837–1838）。
- **现行版回退（由差异发现）**：旧 v1 Save 写 `CamPlatType`（26795），现行 Save 把它换成了第二次写 `PosNum`（SystemConfigure.cpp:2331–2335），导致现行导出的 SysConfig 不含 `CamPlatType`、却有两个 `PosNum`。
- **魔数**：平台上限 16（`SetPlatformNum` 的 `nNum >= 16`、v0 的 `WSNum >= 16`）；`MAXPOSNUM` 显示映射 8 项。
