# config-02 平台信息自定义工具（旧版）、授权 / 注册码加解密、多语言资源、相机类别名

> 分片范围（全部逐行读完）：
> - `VisionConfig10/VisionASMConfigToolDlg-old.cpp` 1–1504（**dead**：VisionASMConfigTool.vcxproj 只编 `VisionASMConfigToolDlg.cpp`，见 VisionConfig10/VisionASMConfigTool.vcxproj:136）。源文件是 GBK，已转码到 `notes/_tmp/config02_ConfigToolDlg-old.cpp` 阅读，行号与原文件一致。
> - `VisionASM10/vsAuthorizeXMLTool.h` 1–82（未进 vcxproj，仅被 dead 的 .cpp 包含）
> - `VisionASM10/vsAuthorizeXMLTool.cpp` 1–1286（**dead**，且已无法编译：用到的 `SysPlatformInfo::m_bRegisterSuccess` 在 SysPlatformInfo.h:75 已被注释掉；`m_bExpireWarningEnabled`/`m_bUseDongleID` 只在 SystemConfigure-2.cpp 出现；VisionASMDLG.h:299 的成员 `vcAuthorizeXMLTool m_AuthorizeXMLTool` 也被注释）
> - `VisionASM10/vsCamera.h` 1–19、`vsEn_Decrypt.h` 1–21、`vsEn_Decrypt.cpp` 1–414、`vsLanguage.h` 1–30、`vsLanguage.cpp` 1–152、`vsRegisterString.h` 1–13、`vsRegisterString.cpp` 1–270（这几份都在 VisionASM.vcxproj:334–336、568–571 编译）
>
> 本分片**不含**运行日志、Job/WS 配置，也**不涉及 PLC 指令/寄存器**。与「配置数据模型」相关的是：平台信息 XML（UserCustomPlatformInfo.xml / DefaultPlatformInfo.xml）的旧版格式与改动分级、Config.xml 里的授权键、Language 资源文件格式。

## 覆盖清单

### VisionConfig10/VisionASMConfigToolDlg-old.cpp（dead）

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| class CAboutDlg（类定义） | 20–34 | 关于框，IDD_ABOUTBOX1 |
| CAboutDlg::CAboutDlg | 36–38 | 构造 |
| CAboutDlg::DoDataExchange | 40–43 | 空 DDX |
| BEGIN_MESSAGE_MAP(CAboutDlg) | 45–46 | 空消息表 |
| CVisionASMConfigToolDlg::CVisionASMConfigToolDlg | 54–131 | 初始化成员、建 `VSConfig` 目录、拼两份 XML 路径、填 15 种平台类型名表、改动状态向量 6 个 eUnChange |
| CVisionASMConfigToolDlg::DoDataExchange | 133–164 | 控件与成员绑定（树、名称、相机数/位置数、各复选框/下拉框） |
| BEGIN_MESSAGE_MAP(CVisionASMConfigToolDlg) | 166–186 | 按钮/树/复选框消息映射 |
| CVisionASMConfigToolDlg::OnInitDialog | 191–262 | 建界面并加载；默认/自定义 XML 不存在则先写出 |
| CVisionASMConfigToolDlg::OnSysCommand | 264–275 | 系统菜单「关于」 |
| CVisionASMConfigToolDlg::OnPaint | 281–304 | 最小化时画图标 |
| CVisionASMConfigToolDlg::OnQueryDragIcon | 308–311 | 拖动光标 |
| CVisionASMConfigToolDlg::OnBnClickedOk | 313–394 | 改动分级→提示→删 WS 目录→保存→自杀进程 0x1010 |
| CVisionASMConfigToolDlg::OnBnClickedCancel | 396–425 | 本次新建的两份 XML 一并删除后关闭 |
| CVisionASMConfigToolDlg::InitUI | 427–440 | 依次初始化各下拉框与树 |
| CVisionASMConfigToolDlg::InitPlatformTypeUI | 442–449 | 平台类型下拉 = 15 项名表 |
| CVisionASMConfigToolDlg::InitCamNumUI | 451–461 | 相机数下拉 1..10 |
| CVisionASMConfigToolDlg::InitPosNumUI | 463–473 | 位置数下拉 1..10 |
| CVisionASMConfigToolDlg::InitCamType | 475–488 | 相机安装：独立固定 / 独立XY轴（两项） |
| CVisionASMConfigToolDlg::InitPickCamType | 490–500 | 拾取相机安装：固定 / 共享XY / 共享XYD |
| CVisionASMConfigToolDlg::InitExProductNums | 502–512 | 扩展数下拉 1..MAX_EXPROD_LIMIT(3) |
| CVisionASMConfigToolDlg::InitDisplayTypeShow | 514–523 | 视窗显示：按位置数 / 按相机数 |
| CVisionASMConfigToolDlg::InitShareComm | 525–536 | 共享通信通道 通道1..3（旧版界面未用） |
| CVisionASMConfigToolDlg::InitAlignTargetMoveType | 538–546 | 目标移动类型：不随 / 随平台移动 |
| CVisionASMConfigToolDlg::InitTreeUI | 548–570 | 空（样式代码全注释） |
| CVisionASMConfigToolDlg::InitTreeData | 572–599 | 读自定义+默认，按 4 种成功组合选数据源填树 |
| CVisionASMConfigToolDlg::CheckDataValid | 601–653 | 5 条组合合法性校验 |
| CVisionASMConfigToolDlg::SetTreeData | 655–766 | 按平台向量重建树，重写 m_nPlatformIndex，拷贝到临时向量 |
| CVisionASMConfigToolDlg::LoadDefaultPlatformInfo | 768–772 | 读默认文件（根 DefaultSet） |
| CVisionASMConfigToolDlg::LoadUserPlatformInfo | 774–777 | 读自定义文件（根 UserCustomSet） |
| CVisionASMConfigToolDlg::LoadPlatformInfo | 779–1060 | 逐键严格读取 PlatformN 节点 |
| CVisionASMConfigToolDlg::SavePlatformInfo | 1062–1123 | 写出 18 键/平台的 XML（根恒为 UserCustomSet） |
| CVisionASMConfigToolDlg::UpdatePlatformInfoData | 1125–1251 | 平台→界面控件，并按互斥规则显隐 |
| CVisionASMConfigToolDlg::OnNMClickTreePlatformInfo | 1253–1297 | 点树的一级节点切换当前平台 |
| CVisionASMConfigToolDlg::OnBnClickedBtnSet | 1299–1372 | 校验后把界面值写回临时向量当前项 |
| CVisionASMConfigToolDlg::OnBnClickedBtnPlatformMoveDown | 1374–1389 | 当前平台与下一项互换 |
| CVisionASMConfigToolDlg::OnBnClickedBtnPlatformMoveUp | 1391–1405 | 当前平台与上一项互换 |
| CVisionASMConfigToolDlg::OnBnClickedBtnPlatformDelete | 1407–1421 | 删**最后一个**平台（至少留 1） |
| CVisionASMConfigToolDlg::OnBnClickedBtnPlatformCreate | 1423–1437 | 复制当前平台追加（上限 6） |
| CVisionASMConfigToolDlg::OnBnClickedBtnSysDefaultSet | 1439–1445 | 临时向量恢复为默认 |
| CVisionASMConfigToolDlg::OnBnClickedCheckPickEnable | 1447–1457 | 拾取勾选→显隐拾取相机类型/分离/点胶 |
| CVisionASMConfigToolDlg::OnBnClickedCheckEnableExProduct | 1459–1465 | 扩展勾选→显隐扩展数 |
| CVisionASMConfigToolDlg::OnBnClickedCheckTarObjCamSeparate | 1467–1475 | 分离勾选→显隐拾取/点胶 |
| CVisionASMConfigToolDlg::CheckResetPlatformStatus | 1477–1486 | 逐平台调 CheckModifStatus 得改动等级 |
| CVisionASMConfigToolDlg::OnBnClickedCheckEnableGlue | 1488–1496 | 点胶勾选→显隐拾取/分离 |
| CVisionASMConfigToolDlg::OnBnClickedCheckEnableProductFaChi | 1499–1504 | 大小品种勾选→显隐「加载单个大品种」 |

### VisionASM10/vsAuthorizeXMLTool.h / .cpp（dead）

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| enum AuthorizeXMLStatus | .h 6–12 | Valid=0 / Error=1 / Warning=2 / Expire=3 |
| class vcAuthorizeXMLTool（声明） | .h 14–82 | 授权检测工具类 |
| vcAuthorizeXMLTool::vcAuthorizeXMLTool | .cpp 11–32 | 路径 `<exe>\VSConfig\Config.xml`，警告天数 3 |
| vcAuthorizeXMLTool::~vcAuthorizeXMLTool | 34–37 | 关检测线程 |
| vcAuthorizeXMLTool::SetOwner | 39–42 | 设主窗口（CVisionASMDlg） |
| vcAuthorizeXMLTool::SetWarningDayNumber | 44–47 | 设提前警告天数 |
| vcAuthorizeXMLTool::EnableAuthorizeCheck | 49–52 | 起线程 |
| vcAuthorizeXMLTool::DisableAuthorizeCheck | 54–57 | 停线程 |
| vcAuthorizeXMLTool::CreatAuthorizeCheckThread | 59–76 | AfxBeginThread |
| vcAuthorizeXMLTool::CloseAuthorizeCheckThread | 78–93 | 置退出标志，等 5 s，超时 TerminateThread |
| vcAuthorizeXMLTool::CheckDateTimeIsValid | 95–103 | 年≥1900、月日时分秒范围检查（未被调用） |
| vcAuthorizeXMLTool::AuthorizeCheckThread | 105–488 | 100 ms 周期的到期监控状态机 |
| vcAuthorizeXMLTool::CheckAuthorize | 490–720 | 单次授权检测，返回 AuthorizeXMLStatus |
| vcAuthorizeXMLTool::Register | 722–829 | 校验注册码并重置剩余天数/秒数 |
| vcAuthorizeXMLTool::GetUseDongleID | 831–844 | 取加密狗 ID（GetDongleID） |
| vcAuthorizeXMLTool::GetSystemRegisterCode | 846–860 | 注册码 = Config/ExpireDate 原文 |
| vcAuthorizeXMLTool::GetSystemRegID | 862–884 | 机器 ID：狗 ID 或 Config/RegisterID |
| vcAuthorizeXMLTool::GetSystemRestDate | 886–899 | base64 解码 Config/RestDate |
| vcAuthorizeXMLTool::GetSystemRestSecond | 901–914 | base64 解码 Config/RestSecond |
| vcAuthorizeXMLTool::GetSystemLastRundate | 916–929 | base64 解码 Config/LastRunDate |
| vcAuthorizeXMLTool::GetExpiredate | 931–951 | Decryptstr(注册码, ID) → 到期日 |
| vcAuthorizeXMLTool::GetCurrenttime | 953–962 | 本地日期 "YYYYMMDD" |
| vcAuthorizeXMLTool::LoadSystemExpireDate / SaveSystemExpireDate | 964–998 / 1000–1018 | 读写 Config/ExpireDate |
| vcAuthorizeXMLTool::LoadSystemRegID / SaveSystemRegID | 1020–1054 / 1056–1074 | 读写 Config/RegisterID |
| vcAuthorizeXMLTool::LoadSystemRestDate / SaveSystemRestDate | 1076–1110 / 1112–1130 | 读写 Config/RestDate |
| vcAuthorizeXMLTool::LoadSystemRestSecond / SaveSystemRestSecond | 1132–1166 / 1168–1186 | 读写 Config/RestSecond |
| vcAuthorizeXMLTool::LoadSystemLastRundate | 1188–1236 | 读 LastRunDate，用 exe 目录修改日期做下限 |
| vcAuthorizeXMLTool::SaveSystemLastRundate | 1238–1256 | 写 LastRunDate |
| vcAuthorizeXMLTool::GetLastDateOfDir | 1258–1286 | exe 目录最后写入日期 "YYYYMMDD"，失败 "30001231" |

### VisionASM10/vsEn_Decrypt.h / .cpp

| 函数 | 起止行 | 一句话作用 |
|---|---|---|
| 声明 7 个自由函数 | .h 9–21 | 见下 |
| Encryptstr | .cpp 6–138 | ID+8 位日期 → 注册码（长度 = len(ID)+10） |
| Decryptstr | 140–302 | 注册码+ID → 8 位日期，ID 不符返回 FALSE |
| IsLeap | 305–308 | 闰年判断（有缺陷） |
| StringToDate | 312–322 | "YYYYMMDD" → 年月日并做合法性检查 |
| DayInYear | 325–336 | 年内第几天 |
| DaysBetween2Date | 338–383 | 返回 date1 − date2 天数（有 −1 哨兵） |
| CheckIfDateInvalid | 385–414 | 名字反了：8 位数字且 ≥ 今天才返回 TRUE |

### VisionASM10/vsLanguage.h / .cpp

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| struct StringNode | .h 3–9 | strId / strDef / strCHS / strENG |
| class vsLanguage（声明） | .h 11–26 | 字符串表 + 当前 LANGID |
| vsLanguage::SetLanguageType（内联） | .h 21 | 设 LANGID |
| vsLanguage::GetLanguageType（内联） | .h 22 | 取 LANGID |
| extern g_vsLanguage | .h 29 | 全局单例声明 |
| 全局 g_vsLanguage 定义 | .cpp 5 | 静态构造期即加载字符串表 |
| vsLanguage::vsLanguage | .cpp 7–12 | 默认简体中文 0x0804，调 LoadStringRes |
| vsLanguage::~vsLanguage | 15–17 | 空 |
| vsLanguage::LoadStringRes | 19–60 | 读 `<exe>\Language\StringResource.xml` 到按 Id 下标的数组 |
| vsLanguage::LoadWindowRes | 62–129 | 读 `WndResource.xml`，按对话框 Key 改标题与控件文字 |
| vsLanguage::GetString | 132–152 | 按 Id 取英文或中文 |

### VisionASM10/vsRegisterString.h / .cpp

| 函数 | 起止行 | 一句话作用 |
|---|---|---|
| EncodeRegisterString（声明/定义） | .h 7 / .cpp 5–123 | ID+生成日期+到期日期(16 位) → 注册码（长度 len(ID)+18） |
| DecodeRegisterString（声明/定义） | .h 13 / .cpp 125–270 | 逆运算，输出生成日期/到期日期 |

### VisionASM10/vsCamera.h

| 定义 | 行 | 作用 |
|---|---|---|
| `#define scPTGrab2 vcGrab` | 18 | 把旧采集类名映射到 CBBInclude/vsGrab.h:55 的 `vcGrab`；库链接 pragma 全注释（7–15） |

## 工作原理

### 1. 平台信息自定义工具（旧版，dead）

#### 1.1 文件与路径
- 工具是独立 exe（Bin/x64 下的 `VisionConfig10.exe`），主程序 VisionASM10 不启动它（全仓 grep 不到 `ConfigTool`/`0x1010` 的调用方）。
- 构造时以 exe 所在目录为根：建 `<exe>\VSConfig`（不存在则 CreateDirectory，失败直接 return，后续路径为空串）（-old.cpp:85–96）；
  自定义文件 `<exe>\VSConfig\UserCustomPlatformInfo.xml`、默认文件 `<exe>\VSConfig\DefaultPlatformInfo.xml`（98–102）。
- 工位配置目录约定 `VSConfig\WS<i>`，i 为 **0 起**的平台序号（361 行的 `rd` 命令；Bin/x64/VSConfig 下实际有 WS0/WS1/WS2）。

#### 1.2 XML 结构（旧版写出格式，SavePlatformInfo 1062–1123）
```
<UserCustomSet>            ← 根，默认文件也被写成这个（缺陷，见疑点 D1）
  <PlatformNum>N</PlatformNum>
  <Platform0> … 18 个子键 … </Platform0>
  …
  <Platform{N-1}> … </Platform{N-1}>
</UserCustomSet>
```
每个 PlatformN 的 18 个子键（顺序即写出与读取顺序，全部整数，PlatformName 为字符串）：

| # | 键 | 成员 | 取值 / 含义 | 构造缺省（SysPlatformInfo.h:124 起） | 界面来源 |
|---|---|---|---|---|---|
| 1 | PlatformIndex | m_nPlatformIndex | 0 起序号；**加载后被 SetTreeData 按位置重写**（673） | 0 | 不可改（825 注释） |
| 2 | PlatformName | m_strPlatformName | 字符串，可空（样例 `<PlatformName/>`） | "" | 编辑框 |
| 3 | MidPlatformType | m_eMidPlatformType | PlatformType 0–14，见 1.3 | 0 (XYD) | 下拉 = 枚举值 |
| 4 | PosNum | m_nPositionNum | 1–10 | 2 | 下拉序号+1 |
| 5 | CamNum | m_nCamNum | 1–10 | 1 | 下拉序号+1 |
| 6 | CamPlatformType | m_eCamPlatformType | 0 固定 / 2 独立XY（界面只给这两种） | 0 | 下拉 0→0，1→2（1312–1319） |
| 7 | ShareCamSystem | m_bShareCamSystem | 0/1 共享相机 | 0 | 复选 |
| 8 | AlignerTargetMoveType | m_eAlignerTargetMoveType | 0 不随平台 / 1 随平台 | 0 | 下拉 = 枚举值 |
| 9 | TargetObjectCamSeparate | m_bTargetObjectCamSeparate | 0/1 目标对象相机分离 | 0 | 复选 |
| 10 | PlatformPick | m_bPlatformPick | 0/1 拾取工位 | 0 | 复选 |
| 11 | PickCamPlatformType | m_ePickCamPlatformType | 0 固定 / 1 共享XY / 5 共享XYD | 0 | 下拉 0/1/2 → 0/1/5（1326–1341） |
| 12 | EnableMultiCalibExtension | m_bEnableMultiCalibExtension | 0/1 单产品多标定扩展 | 0 | 复选 |
| 13 | MultiCalibExtensionMaxNum | m_nMultiCalibExtensionMaxNum | 启用时 1–3，否则强制 0（1344–1352） | 0 | 下拉序号+1 |
| 14 | EnableProductFaChd | m_bProductFaChd | 0/1 大小品种（父子 Job） | 0 | 复选 |
| 15 | DisplayShowMode | m_nShowMode | 0 按位置数显示 / 1 按相机数显示 | 0 | 下拉 |
| 16 | EnableGlue | m_bPlatformGlue | 0/1 点胶工位 | 0 | 复选（**但 Set 不写回**，见 D3） |
| 17 | EnableSingleProduct | m_bLoadSingleProductSearchToolEnable | 0/1 只加载当前品种的定位工具 | **1** | 复选 |
| 18 | EnableSingleProductFaChd | m_bLoadSingleProductSearchToolEnableFaChd | 0/1 只加载当前大品种 | 0 | 复选（仅大小品种启用时可见） |

- 注释掉（旧版既不读也不写）的键：TarObjCamSepNoAxisCalib、ShareCommEnable/ShareCommIndex/ShareCommPlatformParallel、EnableCameraTriggerModeSet、EnableTargetBench、EnableObjectCalibBench/ObjectCalibBenchIndex、LoadSingleProductSearchToolEnable(FaChd)（被 EnableSingleProduct(FaChd) 替代）、TargetInDifferentComputer/ObjectInDifferentComputer、TarObjCamSepAutoCalibTar（888–1028、1092–1114）。1044–1051 注明「系统默认、配置软件不可改」的字段：m_strPlatformDetailSavePath、m_nDisplayArrayMode、m_bRegisterSuccess、m_bPlatformShareShow、m_nShareShowPlatformIndex、m_eAlignerObjectMoveType、m_ePlatformType。
- 读取（LoadPlatformInfo 779–1060）：根必须是 `UserCustomSet`（自定义）或 `DefaultSet`（默认）（791–804）；先读 PlatformNum；对 i=0..N−1 找 `Platform<i>`，找不到就 **break**（不报错）（819–822）；进入后 18 个键任一缺失立即 `return false`（但此前已 push_back 的平台留在向量里）。`vcXMLConfigurator`（Include/svXMLConfigurator.h:14，预编译 svCore 库）的 FindElem 推测为 CMarkup 语义——从当前位置向后找、顺序敏感，所以写文件时应保持上表顺序。
- 编码：`Save(path, iEncodeMode=0)` 写 UTF-8（svXMLConfigurator.h:22），实测样例**无 BOM、无 `<?xml?>` 声明、CRLF**（Bin/x64/VSConfig/UserCustomPlatformInfo.xml 首行即 `<UserCustomSet>`，「系统1」字节为 E7 B3 BB E7 BB 9F）。

#### 1.3 枚举数值（需原样兼容）
- PlatformType（CBBInclude/vsAlignToolDef.h:318–335；界面名表 -old.cpp:107–121 下标即枚举值）：0 XYD，1 X1X2Y，2 XY1Y2，3 XY，4 YX1X2PD，5 YDPX1X2，6 DXY，7 XD，8 YD，9 XDPY（Y 向标定用相机轴，三力设备），10 XDPY1（Y 平台吸放，风华设备），11 XYPD，12 X（四维焊接专用），13 Y，14 X1X2Y1Y2；−1 未知。
- CamPlatformType（vsAlignToolDef.h:292–299）：−1 未知，0 SepFix 独立固定，1 SepX，2 SepXY，3 ShareX（YX1X2+D、YD+X1X2 用）。
- PickCamPlatformType（vsAlignToolDef.h:303–312）：−1，0 SepFix，1 ShareXY，2 SepX，3 SepY，4 SepXY，5 ShareXYD。
- AlignerTargetMoveType（CBBInclude/vsBaseAlignTool.h:106–110）：0 eTargetNoMove，1 eTargetMoveByPlatform。
- ModifyStatus（SysPlatformInfo.h:11–16）：0 eUnChange，1 eNeedDeleteWS，2 eNeedReStart。
- 常量：MAX_EXPROD_LIMIT=3、MAX_SHARE_COMM_LIMIT=3（VisionConfig10/VisionASMConfigToolDlg.h:13,15）；MaxPlatformCustomNameNum=6（SystemOptionConfig.h:16）；平台数上限 6 写死在 1426。

#### 1.4 启动与加载回退
1. 构造（54–131）→ OnInitDialog（191–262）：先 `InitUI()`（223），其中 `InitTreeData()` 已经去读文件（580–581，先读自定义再读默认）。
2. InitTreeData 选数据源（583–598）：两份都读成功 → 用自定义；只有默认成功 → 用默认；只有自定义成功 → 用自定义；都失败 → 用默认向量（此时为空，SetTreeData 会往这个**引用参数**里 push 一个构造缺省平台，661–664）。
3. 回到 OnInitDialog：若默认文件不存在 → 用 m_vDefaultPlatformInfo 写出默认文件，失败弹「配置文件1创建失败」并关窗；置 m_bFirstCreatFileDefault=true（230–241）。若自定义文件不存在 → m_vUserPlatformInfo = m_vDefaultPlatformInfo（244 的条件 `m_strDefaultPlatformPath != ""` 恒真），写出自定义文件，失败弹「配置文件2创建失败」（242–259）。
4. 第 260 行**无条件**置 m_bFirstCreatFileUser=true。

#### 1.5 校验规则（CheckDataValid 601–653，「设置」按钮时触发）
令 P=位置数、C=相机数、E=扩展数（下拉序号+1，无选中时为 0）：
1. P ≥ C，否则「位置数不能小于相机数」；
2. 拾取工位 ⇒ C=1 且 P=2；
3. 目标对象分离 ⇒ C ≥ 2；
4. 不分离 ⇒ P ≤ 4；
5. 启用扩展 ⇒ 1 ≤ E ≤ 3（3 硬编码，提示文字用 MAX_EXPROD_LIMIT）。

#### 1.6 界面互斥（UpdatePlatformInfoData 1125–1251 + 四个复选框处理 1447–1504）
- 拾取 / 点胶 / 目标对象分离 三者互斥：勾一个就隐藏另外两个的复选框（1231–1245、1454–1456、1471–1474、1492–1495）。
- 拾取复选框和拾取相机类型只在 P ≤ 2 时显示（1226–1240）。
- 扩展数下拉只在启用扩展时显示；「加载单个大品种」只在启用大小品种时显示（1222、1241–1242、1503）。
- 拾取相机类型回显：0→项 0、1→项 1、5→项 2，其余→项 0（1166–1183）；扩展数回显 `m_nExProductNums = MaxNum − 1`（1191，未启用时为 −1 = 不选中）。
- 树里显示相机平台类型用 `(int)type ? "独立XY轴" : "固定安装"`（688），任何非 0 都显示成 XY。

#### 1.7 编辑操作（都只改临时向量 m_vTmpPlatformInfo，再 SetTreeData 重建树）
- 设置（1299–1372）：先校验，再把名称/类型/相机数/位置数/安装类型/共享相机/目标移动类型/分离/拾取/拾取相机类型/扩展/大小品种/显示模式/单品种两项写回当前项；点胶那行被注释（1355），共享通信两行也注释（1356–1357）。
- 上移/下移（1374–1405）：与相邻项整体互换，当前选中跟随。
- 新增（1423–1437）：≥6 个拒绝；复制**当前选中**平台追加到末尾并选中它。
- 删除（1407–1421）：≤1 个拒绝；删的是 `begin()+(m_nPlatNum−1)` 即**最后一个**，不是选中项；选中回到 0。
- 恢复默认（1439–1445）：临时向量 = 默认向量。
- 点树（1253–1297）：只响应根下一级节点，按兄弟序数求下标后回显；点二级节点则恢复原选中。

#### 1.8 确定（保存）流程（OnBnClickedOk 313–394）
1. `CheckResetPlatformStatus()`（1477–1486）：对 i < min(旧数量, 新数量, 6)，`status[i] = 旧[i].CheckModifStatus(新[i])`。CheckModifStatus（SysPlatformInfo.h:192 起）分级：
   - **需删工位配置 eNeedDeleteWS**：PosNum、CamNum、ShareCamSystem、PlatformPick、EnableMultiCalibExtension、MultiCalibExtensionMaxNum、EnableProductFaChd、EnableGlue 任一不同；
   - **只需重启 eNeedReStart**：MidPlatformType、CamPlatformType、AlignerTargetMoveType、TargetObjectCamSeparate、PickCamPlatformType、DisplayShowMode、两个单品种开关、EnableMultiComm、EnableMultiCommShare 任一不同；
   - 其余（含 **PlatformName**）→ eUnChange。
2. 汇总提示：每个 DeleteWS 平台一行「工位%d已修改，需删除配置，且不可还原」，每个 ReStart 平台一行「无需删除配置」；数量变化加一行「工位变动」（323–349，工位号 1 起）。
3. 有任一提示 → MB_OKCANCEL；取消则直接 return（不退出）；确定则对每个 DeleteWS 平台 `ShellExecute("cmd.exe", "/C rd /s /q VSConfig\WS<i>", SW_HIDE)`（i 0 起，**相对当前工作目录**，异步），返回值 < 32 弹「工位%d配置重置失败」但继续；随后保存临时向量到自定义文件，失败弹框 return（351–387）。
4. 无任何改动 → **不保存**。
5. `m_vUserPlatformInfo = m_vTmpPlatformInfo`，然后 `TerminateProcess(GetCurrentProcess(), 0x1010)` 硬退出（388–391）。

#### 1.9 取消（396–425）
若 m_bFirstCreatFileDefault && m_bFirstCreatFileUser（后者恒真）→ 删除自定义与默认两份文件，失败弹框；然后 OnCancel。

#### 1.10 与现行版的差异（仅作对照，现行版属其他分片）
现行 `VisionASMConfigToolDlg.cpp` 多了「系统」层：根下 `SystemNum`、`Sys<k>`{PlatformNum, SystemName, Platform<i>…}（现行版 1157–1187），平台节点改由 `SysPlatformInfo::SaveModelToFile` 写 29 个键（新增 EnableMultiComm、EnableMultiCommShare、EnableCommCustomization、ShareComm*、EnableCameraTriggerModeSet、LoadSingleProductSearchToolEnable(FaChd)、Target/ObjectInDifferentComputer、PlatformShareShow、ShareShowPlatformIndex），不再写 EnableSingleProduct(FaChd)。现场样例（python 比对）：
- Bin/x64/VSConfig/UserCustomPlatformInfo.xml：1 系统「系统1」×3 平台，三者只差 PlatformIndex；XYD、P=2、C=1、固定安装、ShareCamSystem=1、ShareCommIndex=−1、LoadSingleProductSearchToolEnable=1，其余 0。
- Bin/x64/VSConfig/DefaultPlatformInfo.xml：根 `DefaultSet`、旧版 18 键格式（含 EnableSingleProduct=1），AlignerTargetMoveType=1。
- Bin/x64_VerBox/VSConfig/DefaultPlatformInfo.xml：根却是 `UserCustomSet`（印证 D1：默认文件被「保存」函数写成自定义根），单平台，EnableMultiComm=0；同目录 UserCustomPlatformInfo.xml 与之只差 EnableMultiComm=1。

### 2. 授权（dead，但说明 Config.xml 里曾有/可能有的键）

#### 2.1 Config.xml 授权键（`<exe>\VSConfig\Config.xml`，根 `<Config>`）
| 键 | 存储形式 | 含义 |
|---|---|---|
| ExpireDate | 明文 | **实际存的是注册码**（GetSystemRegisterCode 846–860 直接把它当注册码） |
| RegisterID | 明文 | 机器/加密狗 ID；缺省 "16100"（SystemOptionConfig.cpp:142） |
| RestDate | base64(十进制天数) | 剩余天数；缺省 "NzMw" = "730"（SystemOptionConfig.cpp:141，注释写 720） |
| RestSecond | base64(十进制秒数) | 剩余秒数 |
| LastRunDate | base64("YYYYMMDD") | 最后运行日期 |
- 读：每次 Load 整个文件、ResetDocElemPos、FindElem("Config")→EnterElem→FindElem(key)（964–1236）。写：Load（忽略失败）→ 无 Config 则 AddElem → 无键则 AddElem → SetElemData → Save（1000–1256）。
- 现场样例 Bin/x64/VSConfig/Config.xml 里**一个授权键都没有**（只有 Language=2052、Code、Code2、CurSystemIndex…），与「授权工具未编译」一致。现行 HASP 相关 include 也全部注释（VisionASM.cpp:8–9、VisionASMDLG.h:29、DlgSysRegister.h:7）。

#### 2.2 注册码算法（Encryptstr / Decryptstr，vsEn_Decrypt.cpp）
记 ID 为字符串 I（长度 L ≥ 5），到期日 D = "YYYYMMDD"（8 个 ASCII 数字），表 T = "A–Z a–z 0–9"（62 字符，下标 0–61；循环上界 63 让下标 62 落到串尾 `'\0'`）。
1. 日期混淆（44–67）：对每位 d_i 取 r_i = rand()%3：r=0 → 数字循环加 5（`'0'..'4'→'5'..'9'`，`'5'..'9'→'0'..'4'`）；r=1 → +49（`'0'..'9'→'a'..'j'`）；r=2 → +33（`'0'..'9'→'Q'..'Z'`）。三种输出区间互不重叠，可唯一逆。
2. ID 置换（69–88）：若 I_j 在 T 中下标 k，则 k' = k + 10 + (L−j)²，k' ≥ 63 时 k' ← k' mod 63，I'_j = T[k']；不在 T 中的字符原样保留。
3. 交织（93–126）：L ≥ 8 时输出 I'_0 D'_0 I'_1 D'_1 … I'_7 D'_7 I'_8 … I'_{L−1}；L < 8 时输出 I'_0 D'_0 … I'_{L−1} D'_{L−1} D'_L … D'_7。
4. 校验（41、99–131）：c = 0xFF ⊕ (所有输出字节)，前缀 `"%02X"`（大写两位十六进制）。总长 = L + 10。
- 解码（140–302）：长度必须 = L+10；重算校验；按同样规则拆出 ID 段与日期段；日期逆映射：`'0'..'9'` −5（<'0' 再 +10），`'a'..'y'` −49，`'A'..'Z'` −33，其它字符判失败；ID 逆映射 k ← k − 10 − (L−i)²，`while k<0: k += 63`；还原 ID 必须与传入 ID 完全相同。
- 已用 Python 复刻验证往返正确（`notes/_tmp/config02_crypt_check.py`）。例：ID="16100"、D="20271231"、r 全 0 → `B4Z7V5J7D2A6786`。
- 16 位版（vsRegisterString.cpp，现行代码无调用方）：日期段 = 生成日期 8 位 + 到期日期 8 位，共 16 位，交织阈值改为 16，总长 = L + 18（132），解码后 `Left(8)` 为生成日期、`Right(8)` 为到期日期（238–239）。

#### 2.3 日期函数
- StringToDate（312–322）：按位置截 0–3 年、4–5 月、6–7 日（注释说 yyyy-mm-dd，实际无分隔符）；要求 year ≥ 0、1 ≤ month ≤ 12、1 ≤ day ≤ 当月天数。
- DaysBetween2Date(d1, d2)（338–383）= d1 − d2（天）。同年同月：日差；同年：年内序数差；跨年且 y1 > y2：(y2 年剩余天数) + (d1 年内序数) + 中间整年天数；**y1 < y2 一律返回 −1**；任一日期非法也返回 −1。
- CheckIfDateInvalid(s)（385–414）：长度 8 且全数字，且 DaysBetween2Date(s, 今天) ≥ 0 才 TRUE。
- IsLeap（305–308）：`(y%4==0 || y%400==0) && y%100!=0`，2000 年被判为平年。

#### 2.4 单次检测状态机（CheckAuthorize 490–720）
仅当平台 0 的 m_bExpireWarningEnabled 为真才检测，否则直接返回 Error（719）。记今天 t、到期 e、最后运行 l、Δd = Days(e, t)、Δs = Δd·86400 + (12−h)·3600 − m·60 − s（= 距到期日 **12:00:00** 的秒数）。
1. 取注册码、ID、RestDate、RestSecond、LastRunDate；Decryptstr 失败 → 「注册信息丢失」、所有平台 RegisterSuccess=FALSE、返回 Error（533–545）；e 非法或已过 → 「软件未注册」、Error（547–558）。
2. Days(l, t) > 0（最后运行日晚于今天）→ 「系统时间异常」、Error；< 0 → 把 l 更新为今天并保存（566–584）。
3. 防回拨：Δd 与存储的 RestDate 取小（变小就写回），Δs 与 RestSecond 取小（变小就写回）（589–615）。
4. 分支：0 < Δd ≤ W(=3) → 「还有 Δd 天到期」、注册有效、Warning；Δd < 0 → 「已到期」、无效、Expire；Δd = 0 且 h ≥ 12 → 已到期、RestSecond 写 −1、Expire；Δd = 0 且 h < 12 → 「今天 12:00 到期」、有效、Warning；Δd > W → 有效、Valid（619–714）。
- 每个分支都把 m_bRegisterSuccess 写进 m_SystemConfigure 与每个 m_vpVisionASM[i]。

#### 2.5 守护线程（AuthorizeCheckThread 105–488）
- 启动前同样检查 6 项，任一失败设无效并**线程退出**（126–250）；其中第 237 行对 LastRunDate 调 CheckIfDateInvalid，要求 l ≥ 今天——昨天运行过就会被判「未注册」（缺陷 D10）。
- 循环（252–484）：每轮进入 pOwner->m_CSLanguage 临界区，Sleep(100)；Days(l, t) ≥ 1 → 时间异常（只提示一次，continue）；< 0 → 更新 l；RestDate 取小；RestSecond 只取小不写回；当天分支条件为 `h ≥ 12 || Δs < 0`，到期时把 Δs 写回 RestSecond。用 bfirstShow0..5 六个标志保证同一状态只调一次 AddTitleWarningMsg。

#### 2.6 注册（Register 722–829）
Decryptstr(输入注册码, 输入 ID) → e；非法 → 「注册码错误」；l 取自 `pDlg->m_SysOptionConfig.m_strLastRunDate`（base64 解码）；l > 今天 → 时间异常；否则 l=今天写回；按 Δd、Δs 写 RestDate/RestSecond；Δd < 0 或（Δd = 0 且 h ≥ 12）→ 注册失败，否则提示成功（含到期年月日）。**注册码与 ID 本身并不在这里保存**（Save*ExpireDate/RegID 在本文件无调用方），`strRegDate` 输出参数从未赋值。

#### 2.7 「最后运行日」下限（LoadSystemLastRundate 1188–1236、GetLastDateOfDir 1258–1286）
读到的 l 若早于 exe 所在目录的最后写入日期，则用目录日期替代；键缺失或文件读不出也用目录日期。目录日期取 CreateFile(目录, FILE_FLAG_BACKUP_SEMANTICS) → GetFileTime 的 ftLastWrite → FileTimeToSystemTime（**UTC**）；打不开时返回 "30001231"（会立刻触发「时间异常」）。

### 3. 多语言（vsLanguage，现行编译，146 个源文件 / 约 4902 处 GetString 调用）
- 全局 `g_vsLanguage` 在静态初始化期构造：LANGID 缺省 MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_SIMPLIFIED)=0x0804=2052，立即 LoadStringRes（vsLanguage.cpp:5–12）。
- 启动时 VisionASM.cpp:283–293 读 SystemOptionConfig（`Config/Language`，整数 LANGID，SystemOptionConfig.cpp:623–627；读失败写回 2052）后 SetLanguageType；运行中改选项后 VisionASMDLG.cpp:2801–2804 再 SetLanguageType 并逐对话框 UpdateDialogLanguage。
- StringResource.xml（`<exe>\Language\`）：`<StringTable><String Id Key CHS ENG/>…`；数组先 SetSize(1500)，再按 `atoi(Id)` SetAtGrow（下标可超 1500，自动扩容），FreeExtra（19–60）。GetString(n)：越界返回 ""；LANGID==0x0409（英文）返回 ENG，其它（含繁中 0x0404 和任何未知值）返回 CHS（132–152）。
- WndResource.xml：`<ResourceBundle><Dialog Key=IDD名 CHS ENG><String Id=控件ID Key CHS ENG/>…`；LoadWindowRes 每次打开对话框都重新解析整份文件，按 Key 找到对话框后：标题取 **CHS** 属性（不论语言），非空串即 SetWindowTextA；控件按 `GetDlgItem(atoi(Id))` 设 ENG 或 CHS 文本（62–129）。
- 实测（Bin/x64/Language）：StringResource.xml 1484 条，Id 范围 0–70005（数组扩到 70006 项），63 条 Id 为空（atoi→0，都覆盖下标 0），64 条属性名拼成 `Ky`（strDef 为空，但 strDef 无人用），54 个重复 Id 但内容一致；WndResource.xml 208 个 Dialog / 6856 个 String，其中 35 个 Dialog 的 CHS=" "（空格）、95 个为空、78 个有标题。

### 4. vsCamera.h
仅一个宏 `scPTGrab2 → vcGrab`（18）。vcGrab 在 CBBInclude/vsGrab.h:55（静态 InitSystem/FreeSystem/GetBusCameraCount/EnumerateBusCameras，实例 InitFromSerial/InitFromIndex/Grab/Snap/SetTriggerMode/SendSoftTrigger/SetCurShutter/SetCurGain…）。被 vsVisionAlignDef.h:9、DlgSetCameraSerial.h:13/.cpp:11 包含。

## 接口与调用关系
- 本范围调用：
  - vcXMLConfigurator（Include/svXMLConfigurator.h：Load/Save/SetDoc/FindElem/EnterElem/LeaveElem/AddElem/GetElemData/SetElemData/ResetDocElemPos/GetAttribute）——旧配置工具、授权工具、vsLanguage 都用。
  - SysPlatformInfo::CheckModifStatus（SysPlatformInfo.h:192）、SysPlatformInfo 构造缺省（同文件 124 起）——旧配置工具。
  - base64_encode_str / base64_decode_str（VisionASM10/base64.cpp:6、94）、GetDongleID（vsHaspInfo，未编译）、GetSysInfoString、CVisionASMDlg::AddTitleWarningMsg（VisionASMDLG.h:300）、m_CSLanguage（VisionASMDLG.h:251）、m_SystemConfigure.Get/SetSysPlatformInfo、m_vpVisionASM[i]->SetSysPlatformInfo——授权工具。
  - Encryptstr 内用 rand()（未 srand）、pow。
- 调用本范围：
  - g_vsLanguage.GetString / LoadWindowRes / GetLanguageType：146 个现行源文件（如 CDlgWeldInfo.cpp:117、DialogCopyWS.cpp:129、DlgAuthorizeSet.cpp:91、DlgBasePatternTool.cpp:958–959）；SetLanguageType：VisionASM.cpp:293、VisionASMDLG.cpp:2804。
  - scPTGrab2：vsBaseVisionAlign.h:1056（`m_vpCamera`）、vsBaseVisionAlign.cpp:29735/31395（new）、VisionASMDLG.cpp:210/1163/1567、DlgSetCameraSerial.cpp:1046–1048/1596、vsXYDVisionAlign.cpp:30375。
  - Encryptstr/Decryptstr/DaysBetween2Date/CheckIfDateInvalid/StringToDate：**仅** dead 的 vsAuthorizeXMLTool.cpp；EncodeRegisterString/DecodeRegisterString：**无调用方**。
  - vcAuthorizeXMLTool：无（VisionASMDLG.h:299 成员已注释）。
  - 旧配置工具：无（未编译）。

## 复刻要点
1. **本分片与 PLC 协议无关**：没有寄存器、指令值或握手；授权模块是死代码，Quartz 不需要复刻 Config.xml 的 ExpireDate/RegisterID/RestDate/RestSecond/LastRunDate，也不需要注册码算法。若将来要导入带这些键的旧 Config.xml，读时忽略即可。
2. **平台信息导入/导出**（若要读写 BetterVision 的 UserCustomPlatformInfo.xml 以便现场无缝替换）：
   - 枚举数值必须按 1.3 原样：PlatformType 0–14、CamPlatformType {0,2}（界面只开放这两个）、PickCamPlatformType {0,1,5}、AlignerTargetMoveType {0,1}、DisplayShowMode {0,1}。首期 XYD = MidPlatformType 0。
   - 现行格式是「系统层」版（SystemNum / Sys<k> / PlatformNum / SystemName / Platform<i> 29 键）；旧版 18 键 + EnableSingleProduct(FaChd) 只存在于部分现场的 DefaultPlatformInfo.xml。读取时两种都要认：`EnableSingleProduct` ≡ `LoadSingleProductSearchToolEnable`，`EnableSingleProductFaChd` ≡ `LoadSingleProductSearchToolEnableFaChd`。
   - 写出时保持键顺序、UTF-8 无 BOM、无 XML 声明、CRLF；整数一律十进制。PlatformIndex 以在文件中的位置为准（加载后重编号）。
   - 缺省值：C=1、P=2、XYD、固定安装、不共享、不随平台移动、不分离、非拾取、拾取相机固定、无扩展（MaxNum=0）、无大小品种、按位置显示、非点胶、**加载单品种=1**、单大品种=0、ShareCommIndex=−1。
   - 合法性约束（1.5）与互斥（拾取/点胶/分离三选一，拾取要求 C=1 且 P=2）应在 Quartz 的工位向导里同样生效。
   - 改动分级（1.8）：改 P、C、共享相机、拾取、扩展开关/数量、大小品种、点胶 → 必须清空该工位配置目录 `VSConfig\WS<i>`（i 0 起）；改平台类型、相机安装、目标移动、分离、拾取相机类型、显示模式、单品种开关、多通信 → 只需重启。Quartz 迁移工具可沿用这套分级决定「保留方案」还是「重建方案」。
   - 平台数 1–6。
3. **工位目录命名** `WS0..WS5` 与平台序号一一对应；平台上下移动不会搬目录（见 D6），导入时以目录序号为准。
4. **多语言**：Quartz 自有 i18n，不必复刻 StringResource/WndResource 机制；如需对照中文提示原文，可按 Id 查 StringResource.xml（同 Id 多条时内容一致，取最后一条）。语言值 `Config/Language` 是 LANGID 整数（2052 简中、1033 英文）。

## 疑点与缺陷
- D1 默认文件根名错配：SavePlatformInfo 根恒为 `UserCustomSet`（1072），LoadDefaultPlatformInfo 却要求 `DefaultSet`（800）→ 工具自己写的默认文件下次永远读失败（x64_VerBox 样例即此状态）。
- D2 m_bFirstCreatFileUser 在 260 行无条件置真 → 只要本次新建了默认文件，点「取消」就会把**原本已存在**的自定义文件也删掉。
- D3 「设置」不写回点胶标志（1355 注释）→ 旧工具改不了点胶开关，但 CheckModifStatus 又把点胶列为需删工位。
- D4 只改平台名称属于 eUnChange，且无数量变化时 OnOk **根本不保存**（351 条件不成立）→ 改名丢失。
- D5 删除按钮删的是最后一个平台而非选中项（1416–1418）。
- D6 上移/下移只交换内存中的平台，不交换 `WS<i>` 目录；若交换后两平台关键字段相同则不提示，工位配置与平台错位。
- D7 新增时 `m_nPlatNum += m_nPlatNum`（1435）应为 `+= 1`；SetTreeData 随即用 size 覆盖，所以无实害。
- D8 `rd /s /q VSConfig\WS%d` 用相对路径（当前工作目录未必是 exe 目录）、ShellExecute 异步且只看返回值，删除尚未完成就保存并 TerminateProcess(0x1010) 硬退出（不析构、不刷缓冲）；0x1010 退出码无人读取。
- D9 m_eMidPlatformType 越界（−1 或 ≥15）时 `m_strPlatformTypeArray[...]` 直接越界（679、1133）；LoadPlatformInfo 中途失败会留下半截向量（不清空、tmpSPI 跨循环复用）。
- D10 授权线程 237 行用 CheckIfDateInvalid 检查 LastRunDate，要求最后运行日 ≥ 今天，正常跨天即判「未注册」；CheckIfDateInvalid 名字与语义相反。
- D11 DaysBetween2Date 在 y1<y2 时返回 −1（不是真实差值）；非法日期也返回 −1，与「差 1 天」无法区分。
- D12 IsLeap 把 2000 年判为平年（`|| y%400==0` 被外层 `&& y%100!=0` 抵消）。
- D13 注册码 ID 置换 mod 63 而表只有 62 个有效字符：k'=62 时映射到 `'\0'`。L=5 时 ID 首位为 'b'、第 2 位 'k'、第 3 位 'r'、第 4 位 'w'、第 5 位 'z' 都会产生 NUL（Python 验证），这类 ID 生成的注册码无法输入。
- D14 Encryptstr 用 rand() 且未 srand → 同一进程内序列固定；对解码无影响。
- D15 GetLastDateOfDir 用 UTC 日期（与其它处的本地日期混比，北京时间 0–8 点差一天），且对 INVALID_HANDLE_VALUE 也调用 CloseHandle。
- D16 Register 不保存注册码/ID，`strRegDate` 输出参数从未赋值；CheckDateTimeIsValid 从未被调用。
- D17 SystemOptionConfig.cpp:141 注释「720 剩余两年」，但 "NzMw" 解码是 "730"。
- D18 LoadWindowRes 标题总用 CHS 属性，35 个 Dialog 的 CHS 是一个空格 → 这些窗口标题被改成空格；英文界面下标题仍是中文。每开一个对话框重新解析 680 KB 的 WndResource.xml。
- D19 StringResource.xml 有 63 条空 Id 全部挤到下标 0、64 条 `Ky=` 拼写错误（不影响取值）。
- D20 vsAuthorizeXMLTool.h 在清单里标为非 dead，但它不在 vcxproj 中且只被 dead 的 .cpp 包含，实际同样是死代码。
