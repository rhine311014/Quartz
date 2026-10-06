# config-01 系统 / 平台信息 / 选项配置 / 光源 / 日志 / 资源监视 / 自定义配置工具（第 1 段）

> 范围：manifest `config-01` 的 25 个文件，全部逐行读完。路径相对 `E:/DevelopmentTools/参考软件/BetterVision`。
> 简写：`SPI.h`=VisionASM10/SysPlatformInfo.h，`SC.cpp`=VisionASM10/SystemConfigure.cpp，`SOC.*`=VisionASM10/SystemOptionConfig.*，`LC.cpp`=VisionASM10/LightController.cpp，`LFS.cpp`=VisionASM10/LogFileSave.cpp，`SSI.cpp`=VisionASM10/SystemStatusInfo.cpp，`CTD.cpp`=VisionConfig10/VisionASMConfigToolDlg.cpp。
> GBK 头文件（VisionConfig10 的 stdafx.h / targetver.h / VisionASMConfigTool.h / VisionASMConfigToolDlg.h）已转码到 `notes/_tmp/config01_*` 后阅读，行号与原文件一致。
> 旁证：`Bin/x64/VSConfig/{Config.xml,UserCustomPlatformInfo.xml,DefaultPlatformInfo.xml}`、`Bin/x64_VerBox/VSConfig/*`、`Bin/x64/VSLog/OperationLog.txt`（13470 行）只做抽查对照，属于 runtime 分片的正式范围。

## 覆盖清单

| 类::函数 / 定义 | 起止行 | 一句话作用 |
|---|---|---|
| **base64.h** `base[]`（全局常量表） | 6 | Base64 字母表，第 64 位是 `=` |
| base64.h 函数声明 / `static find_pos` 声明 | 9-18 | 编解码声明；头里声明 static，等于每个包含它的 TU 都有一份 |
| base64_encode_str | base64.cpp 6-18 | 包装 base64_encode 返回 CString 并 free |
| base64_encode | base64.cpp 21-85 | 标准 Base64 编码（3 字节→4 字符，`=` 补齐），malloc 返回 |
| find_pos | base64.cpp 88-92 | 字符在字母表中的下标（strrchr） |
| base64_decode_str | base64.cpp 94-106 | 包装 base64_decode 返回 CString |
| base64_decode | base64.cpp 109-181 | 标准 Base64 解码，按末尾 `=` 个数定长度 |
| **LightController.h** class CLightController | 8-86 | 光源控制器单例：8 路控制器、每路一把锁 |
| CLightController::CLightController | LC.cpp 6-9 | 预分配 MAXLightControl(8) 个空指针 |
| CLightController::~CLightController | LC.cpp 12-23 | 逐个 CloseConnect + DestroyLightControl |
| CLightController::GetInstance | LC.cpp 26-31 | Meyers 单例 |
| CLightController::GetIntensityRange(LightControlType,…)（static） | LC.cpp 33-44 | 临时创建该型号对象查询亮度范围后销毁 |
| CLightController::OpenConnect(SystemOptionLightConfig&) | LC.cpp 47-58 | 8 路逐一 OpenConnect，最后缓存整份配置 |
| CLightController::OpenConnect(int,bool,LightCtrlParam&,int) | LC.cpp 61-155 | 单路：参数变则重连；串口/网口打开；下发通道开关与亮度 |
| CLightController::IsOpen | LC.cpp 158-163 | 指针非空即视为已打开 |
| CLightController::CloseConnect | LC.cpp 165-175 | 关闭并销毁单路 |
| CLightController::SetChannelSwitchState | LC.cpp 181-196 | 通道开关（下发通道号 = 下标+1） |
| CLightController::IsSupportSetChannelSwitchState | LC.cpp 198-215 | 能力查询 |
| CLightController::SetAllChannelSwitchState | LC.cpp 217-233 | 全通道开关 |
| CLightController::IsSupportSetAllChannelSwitchState | LC.cpp 235-251 | 能力查询 |
| CLightController::SetChannelIntensityValue | LC.cpp 253-280 | 设亮度；通道关闭时强制下发 0 |
| CLightController::IsSupportSetChannelIntensityValue | LC.cpp 282-297 | 能力查询 |
| CLightController::GetChannelIntensityValue | LC.cpp 299-315 | 读亮度（通道号+1） |
| CLightController::IsSupportGetChannelIntensityValue | LC.cpp 317-333 | 能力查询 |
| CLightController::GetIntensityRange(int,…) | LC.cpp 335-351 | 已打开控制器的亮度范围 |
| CLightController::SetMultiChannelIntensityValue | LC.cpp 353-369 | 透传多通道批量设亮度（调用方给 1 基通道号） |
| CLightController::GetMultiChannelIntensityValue | LC.cpp 371-392 | 透传多通道批量读 |
| CLightController::SetAllMultiChannelIntensityValue | LC.cpp 394-496 | 按平台把其两路控制器的"已开通道"全部设成同一亮度，并记录耗时 |
| **LogFileSave.h** class CLogFileSave / `extern g_opLogFile` | 5-41 / 43 | 文本日志 + 内存环形记录 |
| 全局 `g_opLogFile` | LFS.cpp 5 | 操作日志对象，路径 `<exe>\VSLog\OperationLog.txt`，上限 5 MB |
| 宏 MAXOPERATIONLOGCOUNT | LFS.cpp 7 | 内存记录上限 200 |
| CLogFileSave::CLogFileSave() | LFS.cpp 8-14 | 默认路径 "operator.txt"、5 MB、禁用 |
| CLogFileSave::CLogFileSave(CString,long) | LFS.cpp 15-21 | 指定路径与上限 |
| CLogFileSave::~CLogFileSave | LFS.cpp 24-27 | 删除临界区 |
| CLogFileSave::SetLogFilePath | LFS.cpp 30-33 | 设路径 |
| CLogFileSave::SetLogFileSizeMax | LFS.cpp 35-38 | 设上限（MB） |
| CLogFileSave::EnableLogFileSave | LFS.cpp 40-43 | 设使能 |
| CLogFileSave::SaveLogText(int,char*,…) | LFS.cpp 45-54 | printf 风格（1023 字节截断）转调 |
| CLogFileSave::SaveLogText(CString,int) | LFS.cpp 56-123 | 主写入：入内存 deque + 追加写文件（**不看使能**） |
| CLogFileSave::GetOperationLogInfo | LFS.cpp 124-129 | 加锁复制 deque |
| CLogFileSave::ClearOperationLogInfo | LFS.cpp 130-135 | 清空 deque |
| CLogFileSave::SaveLogTimeAndText | LFS.cpp 137-183 | 用给定时间戳写文件（看使能，前缀 "..."） |
| CLogFileSave::SaveLogText(CString,CString,int) | LFS.cpp 185-194 | 把 head 拼到 text **之后**再写（看使能） |
| CLogFileSave::SaveLogText(CString,BOOL,long,vector<int>,int) | LFS.cpp 196-223 | 寄存器收发日志：" Addr%d:%d " |
| CLogFileSave::SaveLogRecord | LFS.cpp 224-261 | `[MM_DD_hh_mm_ss_mmm]` 前缀写文件；bTime=FALSE 只写空行 |
| CLogFileSave::ShowLogRecord | LFS.cpp 262-272 | 只入内存 deque（push 在锁外） |
| **OperationInfoUiThread.h** class COperationInfoUiThread | 7-32 | 操作信息窗口的 UI 线程 |
| IMPLEMENT_DYNCREATE / BEGIN_MESSAGE_MAP | OperationInfoUiThread.cpp 10 / 107-108 | MFC 样板 |
| COperationInfoUiThread::COperationInfoUiThread | 同上 12-15 | new CDlgOperationInfo |
| COperationInfoUiThread::~COperationInfoUiThread | 17-19 | 空 |
| COperationInfoUiThread::InitInstance | 21-34 | 无父窗口 Create、居中、隐藏 |
| COperationInfoUiThread::ExitInstance | 36-49 | 销毁并 delete 对话框 |
| COperationInfoUiThread::GetOperationDlgPointer | 51-59 | 取对话框指针 |
| COperationInfoUiThread::SetOperationDlgShown | 61-70 | 显示/隐藏 |
| COperationInfoUiThread::SetParentWndPointer | 72-75 | 转调 |
| COperationInfoUiThread::SetVisionASMRef | 77-80 | 转调 |
| COperationInfoUiThread::SetPlatformNum | 82-85 | 转调 |
| COperationInfoUiThread::InitDlgItem | 87-90 | 转调 |
| COperationInfoUiThread::SetCurrentWorkPath | 92-95 | 转调（报警文件路径） |
| COperationInfoUiThread::SetOperationLogFilePath | 97-100 | 转调 |
| COperationInfoUiThread::SetOperationDlgCenterWindow | 102-105 | 居中 |
| VisionConfig10/stdafx.h 宏块 | 8-21, 48-56 | `_SECURE_ATL`、`VC_EXTRALEAN`、`_AFX_ALL_WARNINGS`、Common-Controls 6 manifest（仅 _UNICODE，本工程 MBCS 不生效） |
| VisionConfig10/stdafx.cpp | 1-8 | 预编译头 |
| VisionConfig10/targetver.h | 1-8 | SDKDDKVer.h |
| **SysConfigManager.h** class CSysConfigManager | 12-18 | 空壳类 |
| CSysConfigManager::CSysConfigManager / ~ | SysConfigManager.cpp 19-22 / 24-27 | **dead**（不在 vcxproj） |
| **SPI.h** enum ModifyStatus | 11-16 | 0 未改/1 需删 WS/2 需重启 |
| 常量 SEARCHTOOLSIZE | 18 | 58（定位工具 vector 容量） |
| struct tagSysPlatformInfo（SysPlatformInfo） | 21-479 | 平台（工位）静态配置 |
| SysPlatformInfo::SysPlatformInfo | 124-189 | 字段缺省值 |
| SysPlatformInfo::CheckModifStatus | 192-222 | 判断改动是否需要删 WS 目录或重启 |
| SysPlatformInfo::SaveModelToFile | 224-268 | 写 29 个元素（UserCustomSet 格式） |
| SysPlatformInfo::LoadModelFromFile | 270-478 | 按键读，缺键保持缺省 |
| struct tagDlgSearchToolInfo（ctor 489-534） | 483-537 | 定位工具类型→(XML 键,(字符串 ID,缺省启用)) |
| struct tagAligner2Vs2TypeInfo（2 个 ctor 548-561） | 541-563 | 2v2 对位方式条目 |
| struct tagAligner3Vs3TypeInfo（ctor 573-586） | 566-588 | 3v3 条目 |
| struct tagAligner4Vs4TypeInfo（ctor 598-611） | 591-613 | 4v4 条目 |
| struct tagAligner5Vs5TypeInfo（ctor 626-640） | 617-642 | 5v5 条目 |
| struct tagAlignerTypeInfo::tagAlignerTypeInfo | 646-740 (654-739) | 对位方式下拉表（9/4/13/6 项） |
| **SystemConfigure.h** struct tagSystemInfo（ctor 27-33） | 21-34 | 系统：名、序号、平台偏移、平台数 |
| class CSystemConfigure（含 inline AllowUserSetting 77） | 36-107 | 系统/平台配置管理 |
| CSystemConfigure::CSystemConfigure | SC.cpp 19-80 | 建 VSConfig 目录、定路径、定制初始化、写默认、读用户 |
| CSystemConfigure::~CSystemConfigure | SC.cpp 82-85 | 空 |
| CSystemConfigure::GetSoftwareVersion | SC.cpp 88-92 | 标准版本 + "." + 项目版本 |
| CSystemConfigure::GetSoftwareStandardVersion | SC.cpp 95-98 | 取标准版本 |
| CSystemConfigure::GetSoftwareProjectVersion | SC.cpp 101-104 | 取项目版本 |
| CSystemConfigure::GetSystemNum | SC.cpp 107-110 | 系统数 |
| CSystemConfigure::GetSystemInfo | SC.cpp 113-122 | 越界返回 FALSE |
| CSystemConfigure::GetCurSystemIndex | SC.cpp 125-128 | 当前系统号 |
| CSystemConfigure::LoadUserSetPlatformInfo | SC.cpp 132-455（220-454 为注释旧代码） | 读 UserCustomPlatformInfo.xml 覆盖平台表 |
| CSystemConfigure::SaveUserSetPlatformInfo | SC.cpp 457-530 | 写 UserCustomPlatformInfo.xml（主程序内无调用者） |
| （注释掉的旧版 Load/SaveUserSetPlatformInfo） | SC.cpp 531-895 | 死代码，旧键 EnableSingleProduct* |
| CSystemConfigure::SaveDefaultPlatformInfo | SC.cpp 897-981 | 每次启动写 DefaultPlatformInfo.xml（DefaultSet 旧格式） |
| CSystemConfigure::ConfigCustomPlatformInfo（内含 enum SysCompanyName 1000-1044） | SC.cpp 983-1767 | 版本号、按公司编号硬编码平台表（当前 eCOMPANY_M2） |
| CSystemConfigure::LoadSystemConfigInfo | SC.cpp 1769-2226 | 读 SysConfig 导出格式（**无调用者**） |
| CSystemConfigure::SaveSystemConfigInfo | SC.cpp 2229-2460 | 导出 SysConfigs(<版本>).xml |
| CSystemConfigure::GetSysPlatformInfo(int,…) | SC.cpp 2462-2495 | 当前系统内第 n 个平台 |
| CSystemConfigure::SetSysPlatformInfo | SC.cpp 2497-2529 | 同上写回 |
| CSystemConfigure::GetSysPlatformInfo(int,int,…) | SC.cpp 2532-2547 | 指定系统+平台 |
| CSystemConfigure::GetPlatformNum | SC.cpp 2551-2563 | 当前系统平台数 |
| CSystemConfigure::SetPlatformNum | SC.cpp 2565-2582 | 0..15，resize（无调用者） |
| **SOC.h** 宏 MaxPlatformCustomNameNum/MAXFaJobNums/MAXChildJobNums/MAXLightControl/MAXLightChannelNum | 16-20 | 6 / 10 / 5 / 8 / 8 |
| struct SearchResultCrossSize（ctor 39-56） | 22-57 | 主界面定位十字/训练框/其他 GUI 样式 |
| struct AlignOffsetByAreaGui（ctor 65-71） | 59-72 | 按区域补偿 GUI 样式 |
| struct tagLightCtrlParam：ctor / 拷贝 / = / != / == | 87-213（102-126 / 128-148 / 151-172 / 174-206 / 208-211） | 单路光源控制器参数 |
| struct tagSystemOptionLightControlConfig：ctor / 拷贝 / = / != / == | 216-272（221-227 / 229-236 / 238-247 / 249-265 / 267-270） | 8 路光源配置 |
| struct tagSystemOptionConfig | 275-387 | Config.xml 全部选项 |
| class CSystemOptionConfig | 391-401 | 加载/保存 Config.xml |
| GetCpuInfo | SOC.cpp 23-87 | 注册表读 CPU 名/主频（未被调用） |
| Getcpuidex | SOC.cpp 89-109 | cpuid（x64 用 intrinsic） |
| Getcpuid | SOC.cpp 111-114 | ECX=0 包装 |
| cpu_getbrand | SOC.cpp 120-133 | 取 48 字节 CPU 品牌串 |
| tagSystemOptionConfig::tagSystemOptionConfig | SOC.cpp 135-270 | 全部缺省值 |
| tagSystemOptionConfig::~tagSystemOptionConfig | SOC.cpp 272-279 | delete m_pTempPlatformInfo |
| tagSystemOptionConfig::tagSystemOptionConfig(const&) | SOC.cpp 281-390 | 拷贝（漏拷若干字段） |
| tagSystemOptionConfig::operator= | SOC.cpp 392-512 | 赋值（同样漏拷） |
| CSystemOptionConfig::CSystemOptionConfig | SOC.cpp 515-531 | 路径 `<exe>\VSConfig\Config.xml` |
| CSystemOptionConfig::~CSystemOptionConfig | SOC.cpp 533-535 | 空 |
| CSystemOptionConfig::LoadAdminPassword | SOC.cpp 537-578 | 读 Code/Code2 |
| CSystemOptionConfig::SaveAdminPassword | SOC.cpp 580-604 | 写 Code/Code2 |
| CSystemOptionConfig::LoadSystemOption | SOC.cpp 606-1659 | 读 Config.xml 全部选项 |
| CSystemOptionConfig::SaveSystemOption | SOC.cpp 1661-2382 | 读-改-写 Config.xml |
| **SystemStatusInfo.h** 注释掉的 cTimer | 7-26 | 死代码 |
| class SystemStatusInfoUiThread（inline GetMainFrameDlg 35） | 28-41 | 资源监视窗 UI 线程 |
| class CSystemStatusInfo（inline getter 51-57） | 44-110 | CPU/内存/磁盘/句柄/GDI 监视 |
| （注释掉的 cTimer 实现） | SSI.cpp 7-38 | 死代码 |
| SystemStatusInfoUiThread::SystemStatusInfoUiThread / ~ | SSI.cpp 42-45 / 46-60 | new / 销毁对话框 |
| SystemStatusInfoUiThread::InitInstance | SSI.cpp 61-84 | 窗口贴父窗口右上角显示 |
| SystemStatusInfoUiThread::ExitInstance | SSI.cpp 85-101 | 销毁 |
| SystemStatusInfoUiThread::SetParentWndPos / SetOwner | SSI.cpp 103-106 / 108-111 | 设置 |
| CSystemStatusInfo::CSystemStatusInfo / ~ | SSI.cpp 112-130 / 133-137 | 初值、auto-reset 事件 / StopMonitor |
| CSystemStatusInfo::MonitorFunc | SSI.cpp 140-161 | 采样线程，循环间隔 100 ms（CPU 采样自带 1 s） |
| CSystemStatusInfo::UpdateShowFunc | SSI.cpp 163-176 | 每 1500 ms 投递刷新消息 |
| CSystemStatusInfo::StopMonitor | SSI.cpp 178-234 | 先恢复再退出线程，超时 5 s/10 s 强杀 |
| CSystemStatusInfo::CacuDriveName | SSI.cpp 236-250 | 枚举逻辑盘 |
| CSystemStatusInfo::CacuDriveUsedInfo | SSI.cpp 252-274 | 盘使用率 = 1 − 空闲/总 |
| CSystemStatusInfo::GetDiskUsedRate | SSI.cpp 276-288 | 按 "X:\" 前缀匹配 |
| CSystemStatusInfo::CacuMemoryUsedInfo | SSI.cpp 290-349 | 系统内存使用率 + 进程私有工作集 MB |
| CSystemStatusInfo::CacuHandleUsedCount | SSI.cpp 351-369 | 进程句柄数 |
| CSystemStatusInfo::CacuGDIUsedCount | SSI.cpp 371-384 | 进程 GDI 对象数 |
| CSystemStatusInfo::CacuCpuUsedInfo | SSI.cpp 385-405 | 1 s 窗口内 (k+u−idle)/(k+u) |
| CSystemStatusInfo::DiffFileTime | SSI.cpp 407-416 | FILETIME 差（高位拼接有缺陷） |
| CSystemStatusInfo::PostMessageUpdateSystemStatusInfo | SSI.cpp 418-432 | PostMessage WM_UPDATE_SYSTEM_RESOURCE_INFO |
| CSystemStatusInfo::BeginMonitor | SSI.cpp 434-457 | 起 UI 线程、采样线程、刷新线程 |
| CSystemStatusInfo::SuspendMonitor | SSI.cpp 459-489 | 挂起线程并隐藏窗口 |
| CSystemStatusInfo::ResumeMonitor | SSI.cpp 490-519 | 恢复并显示 |
| CSystemStatusInfo::ShowUIWindow | SSI.cpp 521-553 | 显隐窗口 + 挂起/恢复刷新线程 |
| CSystemStatusInfo::IsSysMemoryUsedRateWarning | SSI.cpp 555-567 | 阈值比较 |
| CSystemStatusInfo::IsDiskUsedRateWarning | SSI.cpp 568-582 | 阈值比较 |
| CSystemStatusInfo::IsCpuUsedRateWarning | SSI.cpp 584-595 | 阈值比较 |
| CSystemStatusInfo::IsHandleUsedCountWarning | SSI.cpp 596-607 | 阈值比较 |
| CSystemStatusInfo::IsGDIUsedCountWarning | SSI.cpp 608-619 | 阈值比较 |
| **vc_mutex.hpp** vcMutex（ctor/dtor/lock/unLock） | 4-28（7-10/11-14/16-19/21-24） | CRITICAL_SECTION 包装（可重入） |
| vcMutexLock（ctor/dtor） | 30-45（33-37/39-42） | RAII 锁 |
| **VisionASMConfigTool.h** class CVisionASMConfigToolApp | 18-34 | 配置工具 App |
| BEGIN_MESSAGE_MAP / theApp | VisionASMConfigTool.cpp 16-18 / 58 | 样板 |
| CVisionASMConfigToolApp::CVisionASMConfigToolApp | 同上 23-45 | 互斥检查：主程序在跑就拒绝启动 |
| CVisionASMConfigToolApp::~CVisionASMConfigToolApp | 47-54 | 释放互斥 |
| CVisionASMConfigToolApp::InitInstance | 63-116 | 模态显示主对话框 |
| **VisionASMConfigToolDlg.h** 宏 MAX_EXPROD_LIMIT / MAX_SHARE_COMM_LIMIT；class | 13 / 15；17-156 | 3 / 3 |
| CAboutDlg（类 / ctor / DoDataExchange / MESSAGE_MAP） | CTD.cpp 20-34 / 36-38 / 40-43 / 45-46 | 关于框 |
| CVisionASMConfigToolDlg::CVisionASMConfigToolDlg | CTD.cpp 54-135 | 路径、平台类型名表 |
| CVisionASMConfigToolDlg::DoDataExchange | CTD.cpp 137-172 | DDX 绑定 |
| BEGIN_MESSAGE_MAP | CTD.cpp 174-197 | 消息映射 |
| CVisionASMConfigToolDlg::OnInitDialog | CTD.cpp 202-276 | 初始化 UI，缺文件则创建 |
| CVisionASMConfigToolDlg::OnSysCommand | CTD.cpp 278-289 | 关于框 |
| CVisionASMConfigToolDlg::OnPaint | CTD.cpp 295-318 | 样板 |
| CVisionASMConfigToolDlg::OnQueryDragIcon | CTD.cpp 322-325 | 样板 |
| CVisionASMConfigToolDlg::OnBnClickedOk | CTD.cpp 327-406 | 判改动→删 WS 目录→保存→TerminateProcess(0x1010) |
| CVisionASMConfigToolDlg::OnBnClickedCancel | CTD.cpp 408-437 | 首次创建则删两份文件 |
| CVisionASMConfigToolDlg::InitUI | CTD.cpp 439-452 | 依次初始化控件与树 |
| InitPlatformTypeUI / InitCamNumUI / InitPosNumUI | CTD.cpp 454-461 / 463-473 / 475-485 | 15 种平台、1..10 相机、1..10 位置 |
| InitCamType / InitPickCamType | CTD.cpp 487-500 / 502-510 | 相机/拾取相机安装方式下拉 |
| InitExProductNums / InitDisplayTypeShow | CTD.cpp 512-522 / 524-533 | 扩展数 1..3；显示模式 |
| InitShareComm / InitAlignTargetMoveType | CTD.cpp 535-546 / 548-556 | 共享通道 1..3；目标是否随平台 |
| InitTreeUI | CTD.cpp 558-580 | 空（样式代码已注释） |
| InitTreeData | CTD.cpp 582-610 | 读两份文件，选一份灌入树 |
| CheckDataValid | CTD.cpp 612-670 | 组合合法性校验 |
| SetTreeData | CTD.cpp 672-804 | 生成树、改写 m_nPlatformIndex、同步 Tmp 副本 |
| LoadDefaultPlatformInfo / LoadUserPlatformInfo | CTD.cpp 806-810 / 812-815 | 转调 LoadPlatformInfo |
| LoadPlatformInfo | CTD.cpp 817-1145（907-1141 注释） | 解析 UserCustomSet 结构 |
| SavePlatformInfo | CTD.cpp 1147-1246 | 总是以 UserCustomSet 根写出 |
| UpdatePlatformInfoData | CTD.cpp 1248-1364 | 平台→控件，联动显隐 |
| OnNMClickTreePlatformInfo | CTD.cpp 1366-1464 | 点树节点换选中系统/平台 |
| OnBnClickedBtnSet | CTD.cpp 1466-1527 | 控件→Tmp 平台 |
| OnBnClickedBtnPlatformMoveDown / MoveUp | CTD.cpp 1529-1544 / 1546-1560 | 交换相邻平台 |
| OnBnClickedBtnPlatformDelete | CTD.cpp 1562-1599 | 删平台（逻辑有缺陷） |
| OnBnClickedBtnPlatformCreate | CTD.cpp 1601-1635 | 复制当前平台追加，单系统上限 6 |
| OnBnClickedBtnSysDefaultSet | CTD.cpp 1637-1645 | 恢复默认表 |
| OnBnClickedCheckPickEnable / EnableExProduct / TarObjCamSeparate | CTD.cpp 1647-1657 / 1659-1665 / 1667-1675 | 勾选联动 |
| （注释掉的 CheckResetPlatformStatus） | CTD.cpp 1677-1686 | 死代码 |
| OnBnClickedBtnSystemAdd / BtnSystemDelete | CTD.cpp 1688-1704 / 1707-1741 | 加/删系统（删末尾） |
| OnBnClickedCheckEnableGlue / EnableProductFaChi | CTD.cpp 1743-1751 / 1754-1759 | 勾选联动 |
| PreTranslateMessage | CTD.cpp 1762-1770 | 吞掉 Alt+F4 / Esc / Enter |
| OnBnClickedCheckEnableShareComm / EnableMultiComm | CTD.cpp 1772-1779 / 1781-1786 | 勾选联动 |

## 工作原理

### 1. 落盘布局与编码

- 目录：所有配置在 `<exe目录>\VSConfig\`；工位细节目录 `VSConfig\WS<n>`，n 是**全局平台序号**（系统偏移 + 系统内序号），见 SC.cpp:205、SC.cpp:1097、CTD.cpp:892。日志在 `<exe>\VSLog\`（`GetLogDirecotryPath()`，vsVisionAlignDef.cpp:3137-3148）。
- 三个系统级文件：
  - `Config.xml`：全局选项（CSystemOptionConfig），根 `<Config>`，SOC.cpp:521。
  - `DefaultPlatformInfo.xml`：主程序每次启动都重写的出厂平台表（根 `<DefaultSet>`，旧格式），SC.cpp:61-62, 897-981。
  - `UserCustomPlatformInfo.xml`：用户自定义平台表（根 `<UserCustomSet>`），以它为准，SC.cpp:58-59, 132-218。
- 另有导出文件 `SysConfigs(<版本>).xml`（根 `<SysConfig>`），由"保存详细系统信息"按钮写到用户选的目录（DlgSystemInfo.cpp:801-819 → SC.cpp:2229）。
- 实物编码（抽查 Bin/x64）：XML 无 `<?xml?>` 声明、无 BOM、CRLF、中文为 UTF-8（`<SystemName>` 字节 e7b3bb e7bb9f="系统"）；浮点写成 `%f` 六位小数（如 `0.800000`）。`OperationLog.txt` 则是 **GBK** 原始字节（MBCS 程序 `WriteFile(GetLength()*sizeof(char))`，LFS.cpp:117）。
- XML 读写器 `vcXMLConfigurator`（Include/svXMLConfigurator.h）只有头文件，实现在二进制库。接口形似 CMarkup：`FindElem/EnterElem/LeaveElem/AddElem/SetElemData/GetElemData`，`Save(path, iEncodeMode=0)` 0=UTF-8。**FindElem 是否只向后查找无法从源码确认**，下文凡是"读取顺序与写入顺序不一致"的地方都标了风险。

### 2. 系统 / 平台模型（CSystemConfigure + SysPlatformInfo）

**层次**：软件可兼容多套"系统"（CSystemInfo），每个系统含若干"平台/工位"（SysPlatformInfo）。所有平台平铺在 `m_vSysPlatformInfo`，系统 i 的平台占 `[offset_i, offset_i + num_i)`，其中 offset_i = Σ_{k<i} num_k（SC.cpp:189-193）。当前系统号来自 Config.xml 的 `CurSystemIndex`（SC.cpp:996）。`GetSysPlatformInfo(n)` 取 `m_vSysPlatformInfo[offset_cur + n]`，n 超出 `num_cur` 返回 FALSE；当前系统号越界时静默改成 0（SC.cpp:2462-2482）。

**CSystemInfo 字段**（SystemConfigure.h:21-34）：`m_strSystemName`（缺省 "系统1"）、`m_nSystemIndex`（0）、`m_nSystemOffsetIndex`（0）、`m_nSystemPlatformNum`（1）。

**启动时序**（主对话框成员 `CSystemConfigure m_SystemConfigure`，VisionASMDLG.h:223，随对话框构造执行）：
1. 取 exe 目录，若 `VSConfig` 不是目录就创建，失败弹框并**直接 return**（SC.cpp:30-56）。
2. 定两份平台文件路径（SC.cpp:58-62）；版本先置 "1.0.0"/"1.1"（SC.cpp:64-66）。
3. `ConfigCustomPlatformInfo()`（SC.cpp:983-1219）：
   - 标准版本定为 `V1.102.26`（SC.cpp:986）。
   - 构造一个 CSystemOptionConfig 并 `LoadSystemOption()`，失败则 `SaveSystemOption()` 补写；取 `m_nCurSystemIndex`（SC.cpp:990-996）。
   - 公司编号**写死** `eCOMPANY_M2`（=2，SC.cpp:1048）。三个有效分支几乎相同：1 个系统"视觉对位系统"、1 个平台：PlatformIndex 0、`m_ePlatformType=m_eMidPlatformType=ePlatformXYD`、相机 1、位置 2、目标/对象都 `MoveByPlatform`、路径 `\VSConfig\WS0`、`m_bAllowUserSetPlatformInfo=TRUE`。差别只在项目版本与通信开关：VisionTest "0.103" 与 LianDe "1.1.0" 打开 `m_bEnableMultiComm` + `m_bEnableCommCustomization`（联得定制通信），M2 "2.1.0" 两者都关（SC.cpp:1061-1095, 1118-1152, 1175-1209）。
   - 最终软件版本 = `V1.102.26.2.1.0`（`GetSoftwareVersion()` 每次重算，SC.cpp:88-92）。
4. 若系统数 == 1：`SaveDefaultPlatformInfo()` 再 `LoadUserSetPlatformInfo()`（SC.cpp:73-79）。

**LoadUserSetPlatformInfo（SC.cpp:132-218）**：需 `AllowUserSet` 且两张表都非空。读 `UserCustomSet/SystemNum` = N → `m_nSystemNum=N`，`m_vSystemInfo.resize(N)`，**清空平台表**；对每个 `Sys<i>`：读 `PlatformNum`、`SystemName`，算 offset，再对每个 `Platform<j>` 用**全新的默认构造** SysPlatformInfo 调 `LoadModelFromFile`，路径改成 `\VSConfig\WS<offset+j>`。注意：
- 文件中没有的字段取的是**结构体缺省**（如目标移动类型 eTargetNoMove），不是 M2 定制缺省（eTargetMoveByPlatform）。实物 UserCustom 中 `AlignerTargetMoveType=0`，DefaultPlatformInfo 中为 1，正好印证两套缺省不同。
- `m_ePlatformType` 不在文件里 → 永远是 `ePlatformXYD`；`m_eAlignerObjectMoveType` 同样只用缺省 MoveByPlatform。
- 文件不存在/无根元素 → 直接 return，保留代码定制值。
- `m_nPlatformNum` 不更新（`GetPlatformNum()` 用的是 `m_vSystemInfo[cur].m_nSystemPlatformNum`，所以不影响）。

**两种平台类型的分工**：`m_ePlatformType` 决定对位算法对象，`InitPlatformVisionASM` 对任何值都 new `vcXYDVisionAlign`（VisionASMDLG.cpp:4314-4345）；`m_eMidPlatformType` 是**物理中间平台**（XYD/UVW 等），通信协议据它做轴映射（CommProtocolProcess.cpp:99-110、CommProtocolXYDFast.cpp 多处 `switch(m_eMidPlatformType)`）。也就是"逻辑永远按 XYD 算，物理轴由 Mid 类型换算"。

**PlatformType 枚举**（vsAlignToolDef.h:318-337）：0 XYD、1 X1X2Y、2 XY1Y2、3 XY、4 YX1X2PD、5 YDPX1X2、6 DXY、7 XD、8 YD、9 XDPY、10 XDPY1、11 XYPD、12 X、13 Y、14 X1X2Y1Y2。配置工具下拉表顺序与之一一对应（CTD.cpp:111-125），存的是整数。

**SysPlatformInfo 字段**（SPI.h:21-189；"键"为 UserCustomSet 格式里的 XML 元素名，SPI.h:224-268）：

| 成员 | 键 | 类型/取值 | 结构缺省 | 含义 |
|---|---|---|---|---|
| m_nPlatformIndex | PlatformIndex | int | 0 | 系统内平台序号（配置工具 SetTreeData 会改写成 jt，CTD.cpp:710） |
| m_strPlatformName | PlatformName | 串 | "" | 平台名 |
| m_ePlatformType | （不持久化；导出格式 PlatType） | PlatformType | XYD | 逻辑平台 |
| m_eMidPlatformType | MidPlatformType | PlatformType | XYD | 物理中间平台 |
| m_nPositionNum | PosNum | int | 2 | 位置数（相机数>1 时被忽略的"移动拍摄位置数"，SPI.h:33） |
| m_nCamNum | CamNum | int | 1 | 相机数 |
| m_eCamPlatformType | CamPlatformType | -1/0 SepFix/1 SepX/2 SepXY/3 ShareX | 0 | 相机安装方式 |
| m_bShareCamSystem | ShareCamSystem | 0/1 | 0 | 共享相机系统 |
| m_bEnableCameraTriggerModeSet | EnableCameraTriggerModeSet | 0/1 | 0 | 相机硬触发 |
| m_eAlignerTargetMoveType | AlignerTargetMoveType | 0 不随平台 / 1 随平台 | 0 | 目标 Mark 是否随平台动 |
| m_eAlignerObjectMoveType | （不持久化） | 0/1 | 1 | 对象 Mark 随平台 |
| m_bTargetObjectCamSeparate | TargetObjectCamSeparate | 0/1 | 0 | 目标/对象相机分离 |
| m_bEnableObjectCalibBench / m_nObjectCalibBenchIndex | （仅导出格式） | — | 0 / 0 | 对象标定基准位置 |
| m_bLoadSingleProductSearchToolEnable | LoadSingleProductSearchToolEnable | 0/1 | **1** | 只加载当前品种的定位工具 |
| m_bProductFaChd | EnableProductFaChd | 0/1 | 0 | 大小品种 |
| m_bLoadSingleProductSearchToolEnableFaChd | LoadSingleProductSearchToolEnableFaChd | 0/1 | 0 | 只加载当前大品种下的全部小品种 |
| m_strPlatformDetailSavePath | （不入 UserCustom；导出有） | 串 | "" | `\VSConfig\WS<n>`，相对 exe |
| m_bPlatformShareShow / m_nShareShowPlatformIndex | PlatformShareShow / ShareShowPlatformIndex | 0/1, int | 0 / 0 | 共享显示工位 |
| m_nShowMode | DisplayShowMode | 0 按位置 / 1 按相机 | 0 | 视窗排布 |
| m_bPlatformGlue | EnableGlue | 0/1 | 0 | 点胶系统 |
| m_bPlatformPick | PlatformPick | 0/1 | 0 | 拾取系统 |
| m_ePickCamPlatformType | PickCamPlatformType | 0 SepFix/1 ShareXY/2 SepX/3 SepY/4 SepXY/5 ShareXYD | 0 | 拾取相机安装 |
| m_bEnableMultiCalibExtension / m_nMultiCalibExtensionMaxNum | EnableMultiCalibExtension / MultiCalibExtensionMaxNum | 0/1, int | 0 / 0 | 单产品多标定扩展（工具限 1..3） |
| m_bTargetInDifferentComputer / m_bObjectInDifferentComputer | 同名 | 0/1 | 0 / 0 | 目标端 / 对象端分机 |
| m_bShareCommEnable / m_nShareCommIndex / m_bShareCommPlatformParallel | 同名 | 0/1, int(-1 起), 0/1 | 0 / −1 / 0 | 多工位共享同一通信口；同组标识号相同；并行=各工位近似并行、实际收发仍串行（SPI.h:113-119） |
| m_bEnableMultiComm / m_bEnableMultiCommShare | EnableMultiComm / EnableMultiCommShare | 0/1 | 0 / 0 | 双通信 / 双通信共享 |
| m_bEnableCommCustomization | EnableCommCustomization | 0/1 | 0 | 联得定制通信流程 |

单品种加载三种用法（SPI.h:50-71）：①只载当前品种：LoadSingle=1；②启用大小品种时只载当前大品种全部小品种：FaChd=1、LoadSingleFaChd=1、LoadSingle=0（切大品种时释放其它大品种）；③全载：LoadSingle=0（且 FaChd 时 LoadSingleFaChd=0），内存随品种数线性增长。

**ModifyStatus 判定**（SPI.h:192-222，配置工具按"新表.CheckModifStatus(旧表)"调用，CTD.cpp:350）：
- `eNeedDeleteWS`(1)：PosNum、CamNum、ShareCamSystem、PlatformPick、EnableMultiCalibExtension、MultiCalibExtensionMaxNum、ProductFaChd、PlatformGlue 任一变化 —— 这些决定 WS 目录内文件的结构，必须删掉旧 WS 目录。
- `eNeedReStart`(2)：MidPlatformType、CamPlatformType、AlignerTargetMoveType、TargetObjectCamSeparate、PickCamPlatformType、ShowMode、LoadSingle*、EnableMultiComm、EnableMultiCommShare 任一变化。
- 其余（名称、共享通信、CommCustomization、触发模式…）`eUnChange`(0)。

**三种平台表 XML 格式对比**：

| 格式 | 根 | 层次 | 平台键名风格 | 写入者 |
|---|---|---|---|---|
| UserCustomSet | `UserCustomSet` | `SystemNum` → `Sys<i>{PlatformNum, SystemName, Platform<j>{…29 键}}` | SPI.h:224-268 | 配置工具 CTD.cpp:1147-1246；主程序 SaveUserSetPlatformInfo SC.cpp:457-530（无调用者） |
| DefaultSet | `DefaultSet` | `PlatformNum` → `Platform<j>{…19 键}`（只写系统 0） | 旧键 `EnableSingleProduct`/`EnableSingleProductFaChd` 代替 LoadSingle* | 主程序每次启动 SC.cpp:897-981 |
| SysConfig 导出 | `SysConfig` | `SoftwareVersion, SoftwareStandardVersion, SoftwareProjectVersion, SystemNum, CurSystemIndex, Sys<i>{SystemName, SystemIndex, SystemOffsetIndex, SystemPlatformNum, WS<j>{PlatName, PlatIndex, PlatType, MidPlatType, ShareComm*, CamNum, PosNum×2, CameraHardTriggerMode, ShareCamSystem, AlignerTargetMoveType, AlignerObjectMoveType, TargetObjectCamSeparate, PlatformPick, PickCamPlatformType, EnableObjectCalibBench, ObjectCalibBenchIndex, EnableMultiCalibExtension, MultiCalibExtensionMaxNum, LoadSingle…, ProductFaChd, LoadSingle…FaChd, PlatformDetailSavePath, ShowMode, ObjectInDifferentComputer, TargetInDifferentComputer}}` | 另一套键名（PlatType、CameraHardTriggerMode、ProductFaChd…） | SC.cpp:2229-2460 |

实物佐证：Bin/x64 的 UserCustom 为 1 系统 3 平台、全部 XYD、相机 1、位置 2、ShareCamSystem=1、目标不随平台；Bin/x64_VerBox 为 1 平台、ShareCamSystem=0、EnableMultiComm=1；x64_VerBox 的 DefaultPlatformInfo.xml 根却是 `UserCustomSet`（配置工具写出的，见缺陷 D6）。

**对位方式下拉表**（SPI.h:646-739）：表下标即枚举值（vsAlignToolParam.h:819-883）。2v2 共 9 项（0 中心、1 基准1、2 基准2、3 定位点1+辅助边2、4 辅助边1+定位点2、5/6 边对边基准边1/2、7 辅助点中心、8 辅助点垂直中心；带权重的 9-11 已注释）；3v3 共 4 项（0 最优、1/2/3 基准 C1/C2/C3，C3 的 bOpen=FALSE）；4v4 共 13 项（0-3 最优/几何×定位点/辅助点，4-7 三点基准 C1-C4，8-11 带权重，12 自选点）；5v5 共 6 项（0 最优、1-4 带权重、5 自选点）。

**定位工具清单**（SPI.h:483-537）：`map<工具类型, (XML 启用键, (字符串 ID, 缺省启用))>`，缺省关闭的有 DmCodeCalibrate、BaseRoughGrayRect、BaseRoughDMCodeRead、BaseRoughQRCodeRead；其余 12 种缺省开启。给 DlgPlatformOptionSearchToolList / DlgPlatformOptionParamEx 用。

### 3. 全局选项 Config.xml（CSystemOptionConfig）

**读取规则**（SOC.cpp:606-1659）：`Load` → `ResetDocElemPos` → `Config` → 逐键 FindElem。一部分键缺失会置 `bSucceed=FALSE`（"必需键"），另一部分缺失给默认值且不算失败。返回 FALSE 时调用方补写：`ConfigCustomPlatformInfo`（SC.cpp:991-994）与 `CVisionASMApp::InitInstance`（VisionASM.cpp:284-289，还会把语言强制成简体中文再保存）。
**保存规则**（SOC.cpp:1661-2382）：先 Load 已有文件，对每个键"找不到就 AddElem，再 SetElemData"——**读-改-写**，保留文件中其它未知键。

字段表（顺序即保存顺序；"必需"= 缺失时 Load 返回 FALSE；实物=Bin/x64 Config.xml）：

| 键 | 成员 | 缺省 | 必需 | 实物 | 说明 |
|---|---|---|---|---|---|
| Language | m_lgidLanguage | 2052 (zh-CN) | 是 | 2052 | LANGID |
| Code / Code2 | m_strAdminPassword / 2 | SHA-256("vision") / SHA-256("123456") | 是 | 同缺省 | 小写十六进制，已用 hashlib 核对 |
| CurSystemIndex | m_nCurSystemIndex | 0 | 是 | 0 | |
| SysKeyboardEnabled | m_bSysKeyboardEnabled | 0 | 是 | 0 | 虚拟键盘 |
| CameraEnabled | m_bStartUpShowCamSNSetting | 0 | 是 | 0 | 键名与含义不符：启动时显示相机 SN 设置 |
| DisplayMode / DisplayIndex | | 0 / 5 | 是 | 0 / 5 | 实时显示第 n 帧 |
| **CommXYUnitExp** | m_nCommXYUnitExp | **4** | 是 | **3** | XY 整数化幂次（×10^n） |
| **CommDUnitExp** | m_nCommDUnitExp | **5** | 是 | **3** | D 整数化幂次 |
| CommDataLenType | | 0 | 是 | 0 | 0 实际长度，1 定长 |
| CommDelay | | 0 | 否（缺→0） | 0 | 发送延时 |
| CommTimeOut | | 30 | 是 | 30 | 串口超时 |
| CommReSendTimes | | 3 | 是 | 3 | 重发次数 |
| ShowRunCommandDetail | | 0 | 是 | 1 | 命令记录 |
| MainframeSetAlignParam | | 0 | 是 | 1 | 主界面可设对位参数 |
| CommRecDelayEnable / CommRecDelayTime | | 0 / 0 | **只写不读** | 0 / 0 | 接收延时；CPU 型号含 "847E" 的两个分支赋值完全相同（SOC.cpp:176-185） |
| ShowSepTargetPos | | 0 | 是 | 0 | |
| Change2um / ChangeProduct2um | | 0 / 0 | 否 | 0 / 0 | μm 显示 |
| ShowSearchResult | | 1 | 是 | 1 | 主界面 OK/NG |
| CheckModeOnly | m_bCheckModeOnly | 0 | 是 | 1 | **读到就强制 TRUE，写时永远写 1**（20250325，SOC.cpp:872-877, 1853-1858）；缺键时保持 0 |
| PlatformLayoutType / ShowFullScreen | | 0 / 0 | 否 | 0 / 0 | |
| DBLMakeSearchTool / DBLSetShutter | | 0 / 0 | 否 | 0 / 0 | 双击建模/改曝光 |
| GUIShowPlatformMovement / GUIShowSearchImageText / GUIShowSearchToolText | | 0 | 否 | 1/1/1 | |
| EnableMulitWS | | 0 | 否 | 0 | 一键多工位 |
| nMaxFAJobNums / MaxChildJobNums | | 10 / 5 | 否 | 10 / 1 | 大品种数 / 每大品种小品种数（注释写 100 与实际 10 不符） |
| nLoginTimeSet | | 120 | 否 | 120 | 秒，免密再登录窗口 |
| SaveVDBPostMessage | | 0 | 否 | 0 | |
| EnableGetSystemResourceUse / IsThreValid | | 0 / 0 | 否 | 0 / 0 | 资源监视开关、阈值是否生效 |
| Max{Cpu,Disk,Mem}PercentUseThre | | 0.5 / 0.90 / 0.8 | 否 | 同 | 告警阈值（0..1）；**保存顺序 Mem,Cpu,Disk，读取顺序 Cpu,Disk,Mem** |
| Max{Handle,GDI}CountUseThre | | 1500 / 1500 | 否 | 同 | |
| {Cpu,Disk,Mem}ThreMaxValue / {Handle,GDI}ThreMaxValue | | 0.7/0.9/0.8 / 5000/5000 | 否 | 同 | 显示上限 |
| PlatformCustomNameEnable | | 0 | 是 | 1 | |
| ShowCalibrateEvaluate | | 0 | 否 | 0 | 标定评价界面 |
| ThreadSaveVdbImageCacheCount | | 50 | 否 | 50 | 类型是 BOOL 但当 int 用 |
| PlatformCustomName1..6 | | "工位1".."工位6" | 是 | 预对位/对位/… | 工位自定义名 |
| TarCrossSize{…} | m_TarSearchResultCrossSize | 红色(255)、宽 1、长 150、旋转 0、ShowDefortTargetGui 1、ShowTrainRectGui 0、ShowOtherGui 0、TrainRect/OtherUI 色 16711680(蓝)、宽 1 | 是 | | **保存先 Color 后 Width，读取先 Width 后 Color** |
| ObjCrossSize{…} | m_ObjSearchResultCrossSize | 绿(65280)、长 100、旋转 45°，其余同上 | 是 | | 同上顺序问题 |
| AlignOffsetByAreaGui{LineWidth 1, LightLineWidth 2, NormalLineColor 16711680, LightLineColor 43775} | m_AlignOffsetAreaGui | | 是 | 同 | 颜色 COLORREF=0x00BBGGRR 整数 |
| SystemOptionLightControl{LightControl0..7{…}} | m_sysOptLightConfig | 见 §4 | 子键缺失置 false | LightControl0 的 LightType=0 | |

颜色读取用 b=n>>16、g=(n⊕b<<16)>>8、r=n⊕b<<16⊕g<<8 再 `RGB(r,g,b)`，对 24 位值是恒等变换（SOC.cpp:1138-1141）。

**不持久化**：`m_strLastRunDate / m_strSysExpireDate / m_strSysRegID("16100") / m_strRestDate("NzMw"=Base64("730")，注释写 720) / m_strRestSecond`（授权模块 vsAuthorizeXMLTool.cpp 用 base64 编码后另存）、`m_eTempPlatformType=XY1Y2` + `new CPlatformXY1Y2Info`（SOC.cpp:192-215）。

**通信单位幂的真正去向**（不在本分片，但决定 PLC 兼容）：工位通信选项 `m_commOptionInfo.m_bUsePlatformComm == FALSE` 时，用 Config.xml 的 CommDataLenType/CommDelay/CommTimeOut/CommReSendTimes/CommXYUnitExp（同时赋给 X 与 Y）/CommDUnitExp 覆盖工位值（vsBaseVisionAlign.cpp:32107-32135）。文本协议打包 `PackParam`：值 ×10^exp，`%.0lf` 取整，非负数前置 '+'；CommDataLenType=1 时为 `+%010.0lf` / `%011.0lf` 定长（CommProtocolXYDFast.cpp:3782-3856）。现场样例 XY、D 都是 10³。

### 4. 光源控制（CLightController + LightCtrlParam）

**LightCtrlParam 字段与缺省**（SOC.h:87-126；XML 键见 SOC.cpp:1441-1633）：CommType 0 串口/1 网口；SerialPort 0；BaundRate 19200；IPAddr{IP0..3}=192.168.0.10（各一字节）；Port 2000；ConnectTimeOut 1000 ms；CommTimeOut 100 ms；LightType −1（0 乐视、1 乐视2、10/11 康视达、20-22 菲视特、30/31 奥普特、40 蓝科胜，SOC.h:74-84）；MaxChannels 8；Channel0..7 亮度 0；IsOpen0..7 关；LightName0..7 "光源1".."光源8"。`m_bLightCtrlUsed[8]` 全 false。`!=` 逐字段比较（含名称）。

**打开单路（LC.cpp:61-155）**：
1. `bUsed=false` → 关闭并销毁该路，返回 true。
2. 已存在且新参数 ≠ 缓存参数 → 先关闭销毁（重连）。
3. 不存在 → 按 LightType 工厂创建；`SetConnectTimeOut(ConnectTimeOut/1000)`（**整除成秒**，1000 ms→1）；`SetCommTimeOut(CommTimeOut)`（ms）；CommType 0 → `OpenConnect(串口号, 波特率)`，否则 `OpenConnect(IP[4], 端口)`；失败销毁并返回 false。
4. 缓存 used/param。
5. 对 j∈[0, MaxChannels)：若支持通道开关 → `SetChannelSwitchState(j, IsOpen[j])`。
6. 对 j∈[0, MaxChannels)：nChannelIndex 选择规则（"Summer0216"）：0=初始化，只给**已打开**通道下发亮度；1..8=只下发第 nChannelIndex 通道；9=全部通道。下发 `SetChannelIntensityValue(j, ChannelValue[j])`。
- 设备侧通道号一律 = 数组下标 + 1（LC.cpp:195, 276, 279, 314）。

**SetChannelIntensityValue 的屏蔽规则（LC.cpp:253-280）**：查的是**缓存配置**里的 IsOpen；通道关闭时，不论是否支持开关，最终都向设备下发亮度 0（支持开关的分支写的是 `FALSE`，即 0）。每路一个 CRITICAL_SECTION（可重入，所以内部再调 IsSupport* 不死锁）。

**指令期间的"光源置满/置零"（运行期时序，调用点在 vsXYDVisionAlign.cpp）**：工作线程对 9 个"特定指令"——FCLB、FSPC、FCBP、FTGT、FTGC、FTOC、FOBJ、FOBC、FGAP（vsXYDVisionAlign.cpp:1076-1098）——在执行前调 `SetAllMultiChannelIntensityValue(cfg, 平台号, 255, 耗时表)`（:1411-1414），执行完调同函数置 0（:5568-5571）。该函数（LC.cpp:394-496）：
- 亮度须在 [0,255]，否则 false。
- 平台 0 → 控制器 0、1；平台 1 → 控制器 2、3；**其它平台什么也不做直接返回 true**。
- 对已使用的控制器，收集"已打开"通道（1 基号），全部设同一亮度，并把亮度写回**传入的配置**（不是单例缓存）；批量下发失败立即返回 false；成功则把该路耗时（ms，scTimer）压入耗时表。

### 5. 日志（CLogFileSave）

- 主写入 `SaveLogText(CString text, int nLayer)`（LFS.cpp:56-123），**不检查使能标志**：
  1. 内存记录：`"MM/DD hh:mm:ss:mmm" + "-" + ("操作" 若 nLayer>0，否则 "系统") + "-" + text` 推入 deque；推入前若 size>200 弹出最旧一条 → 实际最多 201 条。
  2. 文件行：`"[YYYY/MM/DD hh:mm:ss:mmm]："`（全角冒号）+ `"...."×nLayer` + text + `"\r\n"`。
  3. 写前若文件大小 > 上限 MB×1024×1024，**直接删除整个文件**（无备份/滚动）。
  4. `CreateFile(GENERIC_WRITE, 共享模式 0, OPEN_ALWAYS, FILE_FLAG_WRITE_THROUGH)`，移到末尾追加，每条一开一关。
- 实物样例（OperationLog.txt，GBK，48.6 万字节）：`[2026/01/30 11:27:37:779]：....点击[运行]开始`；层级 3 的子项用 12 个点。不少调用方在 text 末尾自带 "\n"，所以文件里有空行。
- 其它重载：`SaveLogTimeAndText` 用调用方给的时间、前缀是 "..."（三个点）且检查使能；`SaveLogText(head,text)` 把 head 拼在 text 之后；寄存器日志 `SaveLogText(head, bRegType, addr, data)` 逐项追加 `" Addr%d:%d "`，地址步长 bRegType?2:1（即 32 位双字寄存器每值占 2 个地址）；`SaveLogRecord` 前缀 `[MM_DD_hh_mm_ss_mmm]`；`ShowLogRecord` 只进内存（通信原始/翻译/寄存器信息窗用，vsBaseVisionAlign.cpp:1140-1144、DlgVisionRunCommInfo.cpp:239-302）。
- 全局 `g_opLogFile` = `<exe>\VSLog\OperationLog.txt`，5 MB，主界面、各设置对话框都往里写操作轨迹（例 DlgSystemInfo.cpp:801-819 的 层级 3/4）。

### 6. 系统资源监视（CSystemStatusInfo）

- `BeginMonitor`（SSI.cpp:434-457）：先 Stop；建 UI 线程（窗口贴父窗口右上，SSI.cpp:68-74），`Sleep(200)`；起采样线程 MonitorFunc 和刷新线程 UpdateShowFunc。由主对话框在"显示资源统计"打开时调用（VisionASMDLG.cpp:4151-4170）。
- 采样循环（SSI.cpp:146-156）：盘 → 内存 → CPU（内部 `WaitForSingleObject(事件,1000)`，即 1 s 采样窗）→ 句柄 → GDI → `Sleep(100)`。实际周期 ≈1.1 s。刷新线程每 1500 ms 投递 `WM_USER+1100`。
- 公式：盘使用率 = 1 − TotalFree/Total（GetDiskFreeSpaceEx 第三个输出）；系统内存使用率 = (TotalPhys − AvailPhys)/TotalPhys；进程内存 = 私有（Shared==0）工作集页数 × 页大小 / 2²⁰（整数除，MB）；CPU = (Δkernel + Δuser − Δidle)/(Δkernel + Δuser)（kernel 含 idle）。
- 告警：`m_bThreValid` 且值 > 阈值（Mem 0.8、Disk 0.9、Cpu 0.5、Handle 1500、GDI 1500）。
- 停止（SSI.cpp:178-234）：挂起的线程先 Resume，置退出标志，等 5 s 不退就 TerminateThread；UI 线程投 WM_QUIT，等 10 s。

### 7. 自定义配置工具 VisionConfig10（独立 exe，MBCS）

- 单实例/互斥：构造时创建命名互斥 `"Vision-YS Already Running"`（与主程序同名，VisionASM.cpp:183）；已存在则提示"视觉对位系统正在运行，请先关闭"并 `exit(183)`（VisionASMConfigTool.cpp:38-44）。第一个检查（32-37）读的是上一条 API 的 GetLastError，属于残留。
- 启动（CTD.cpp:202-276）：先 `InitUI()`（里面已读文件并建树），再判断：默认文件不存在 → 用当前默认表写出（**根写成 UserCustomSet**）并标记首建；用户文件不存在 → 复制默认表写出。
- `InitTreeData`（CTD.cpp:582-610）：两份都读到→用用户表；只有默认→默认；只有用户→用户；都失败→默认（SetTreeData 遇空表会塞一个结构缺省平台和 "系统1"）。
- 校验（CTD.cpp:612-670）：位置数 ≥ 相机数；拾取工位必须 相机=1 且 位置=2；目标/对象分离需相机 ≥2 且位置为偶数 4..16（下拉最大 10，所以实际 4/6/8/10）；不分离时位置 ≤8；扩展数 1..3。单系统平台上限 6（CTD.cpp:1604）。
- 界面互斥联动：拾取/点胶/目标对象分离三者互斥显示；位置数 >2 时隐藏拾取（CTD.cpp:1334-1353）。相机安装方式下拉只有两项：0→SepFix(0)、1→SepXY(**2**)（CTD.cpp:1479-1486, 1266-1273）。
- 确定（CTD.cpp:327-406）：对 min(新,旧) 个平台算 ModifyStatus；若 ShareCamSystem 变了且平台总数有变化也算需删。有任何需删 → 弹确认；确认后对需删的平台以及**超出旧/新较短表长度的平台**执行 `cmd.exe /C rd /s /q VSConfig\WS<n>`（相对当前工作目录，ShellExecute 隐藏窗口，返回值不检查）；保存用户文件；最后 `TerminateProcess(自身, 0x1010)`。`eNeedReStart` 不做任何处理。
- 取消（CTD.cpp:408-437）：本次首建了默认文件就把两份文件都删掉。

### 8. 其它小件

- Base64（base64.cpp）：标准 RFC 4648 字母表；编码每 3 字节出 4 字符，不足补 `=`（用下标 64 取 `base[64]='='`）；解码数末尾 `=` 个数（最多查 3 个），按 6 位拼接还原。只被授权模块用来混淆剩余天数/秒数/最后运行日期。
- vcMutex/vcMutexLock（vc_mutex.hpp）：CRITICAL_SECTION + RAII。
- COperationInfoUiThread：把"操作信息/报警"对话框放在独立 UI 线程（防止主界面卡顿时也能弹出），所有 Set* 只是转调。
- SysConfigManager：空类，cpp 未编译（dead）。

## 接口与调用关系

本范围调用：
- `vcXMLConfigurator`（Include/svXMLConfigurator.h，二进制库）——全部 XML 读写。
- `vcLightControlBase::CreateLightControl/DestroyLightControl` 及其 Open/Set*/Get*（vsLightControlBase.h，vsLightControl10.dll）。
- `scTimer`（svTimer.h）——光源耗时。
- `CPlatformXY1Y2Info/CPlatformX1X2YInfo/CPlatformX1X2Y1Y2Info`（平台信息类，m_pTempPlatformInfo）。
- `CDlgOperationInfo`、`CDlgSysStatusInfo`（对话框，其它分片）。
- `GetLogDirecotryPath()`（vsVisionAlignDef.cpp:3137）。
- Win32：GetSystemTimes、GlobalMemoryStatusEx、QueryWorkingSet、GetProcessHandleCount、GetGuiResources、GetDiskFreeSpaceEx、cpuid、ShellExecute、CreateMutex。

谁调用本范围：
- CSystemConfigure：主对话框成员（VisionASMDLG.h:223），`GetSysPlatformInfo` 被大量设置对话框调用（DlgKindAlignSetting_*.cpp、DLGBendSetting.cpp、CDlgWeldInfo.cpp 等）；`InitPlatformVisionASM`（VisionASMDLG.cpp:4314）；`SaveSystemConfigInfo` ← DlgSystemInfo.cpp:814；`LoadSystemConfigInfo` 无活调用（VisionASM.cpp:83/147/281 均注释）。
- CSystemOptionConfig：VisionASM.cpp:284（启动）、SC.cpp:991、DlgSysOption.cpp:31/353、DlgSysOptionSetting.cpp:55/639（含通信幂次编辑 484-489）、DlgSysEnvironSetting.cpp:50/1756/1983、DlgAlignOffsetByAreaSet.cpp:105、DlgSysUserLogin.cpp:38/220、DlgSysUserPasswordSetting.cpp:162/253/259；`vcBaseVisionAlign::UpdateCommOptionInfo`（vsBaseVisionAlign.cpp:32107）、`vcXYDVisionAlign::SetSystemOptionConfig`（vsXYDVisionAlign.cpp:30230）。
- CLightController：DlgSysOption.cpp:345/364、DlgSysImgRoiParam.cpp:2593、DlgSysOptionLightSetting.cpp:581-735、DlgLightCtrlSetting.cpp:132-316、vsXYDVisionAlign.cpp:1414/5571。
- CLogFileSave：g_opLogFile 被几十个 Dlg*.cpp 使用；通信对象成员 `m_cLogOriginalCommInfo` 等（vsBaseVisionAlign.h:1508）。
- CSystemStatusInfo：VisionASMDLG.cpp:4151-4170。
- COperationInfoUiThread：VisionASMDLG.cpp:4449 一带。
- SysPlatformInfo::SaveModelToFile/LoadModelFromFile/CheckModifStatus：SC.cpp、CTD.cpp。

## 复刻要点

1. **文件位置与格式保持一致**：`<exe>\VSConfig\Config.xml`、`UserCustomPlatformInfo.xml`、`DefaultPlatformInfo.xml`、`WS<全局序号>\`；UTF-8 无 BOM、无 XML 声明、CRLF、元素即值、布尔写 0/1、浮点 `%f`。如果 Quartz 要读入现场 BetterVision 的配置做迁移，按"父元素下按名查找、与顺序无关"解析（这对两种 FindElem 语义都兼容）。
2. **PLC 数值整数化来自 Config.xml**：XY 用 `CommXYUnitExp`（X、Y 共用），D 用 `CommDUnitExp`；仅当工位通信选项未勾"使用平台通信参数"时生效。代码缺省 4/5，现场样例 3/3 —— 迁移时必须读现场值，不能用代码缺省。文本协议的取整与符号格式见 §3 末。
3. **平台类型**：逻辑对位一律 XYD；物理中间平台 `MidPlatformType` 的整数编码 0..14 必须与 vsAlignToolDef.h 一致（首期 XYD=0）。相机安装方式 "独立 XY" 存 2 不是 1。
4. **WS 序号**：全局平台序号 = 系统偏移 + 系统内序号，决定工位目录名；`PlatformIndex` 键存的是系统内序号。
5. **改动分级**：PosNum/CamNum/ShareCam/Pick/扩展/大小品种/点胶 改了要清空该 WS 目录；MidPlatformType/相机安装/目标随动/分离/拾取相机/显示/单品种加载/双通信 改了要重启。Quartz 的工位配置编辑若要对标，同样分"破坏性改动"与"需重启改动"。
6. **组合约束**：位置≥相机；拾取=1 相机 2 位置；分离≥2 相机且位置偶数 4..10；非分离位置≤8；每系统平台≤6；扩展 1..3。
7. **光源时序**：FCLB/FSPC/FCBP/FTGT/FTGC/FTOC/FOBJ/FOBC/FGAP 执行前把本平台（0→控制器0/1，1→控制器2/3）所有已开通道设 255，执行后设 0；平台 ≥2 不处理。亮度 0..255；通道号 1 基；关闭的通道下发 0。
8. **日志格式**：`[YYYY/MM/DD hh:mm:ss:mmm]：` + 每层 4 个点 + 文本；超 5 MB 删档重写。若 Quartz 要提供"与 BetterVision 同格式的操作日志"给现场工具，按此复刻；编码在原程序里是 GBK。
9. **默认值二义**：同一字段有"结构缺省"和"公司定制缺省"两套（如 AlignerTargetMoveType 0 vs 1）。用户文件缺键时用结构缺省。
10. **管理员密码**：存 SHA-256 小写十六进制，缺省两组为 "vision" / "123456"。

## 疑点与缺陷

- D1 **FindElem 顺序依赖**（实现不可见）：若 vcXMLConfigurator 的 FindElem 只从当前位置向后找（CMarkup 语义，配置工具里连续两次 EnterElem 仍能工作也符合 CMarkup 语义，CTD.cpp:845-848），则：① `LoadSystemOption` 读 TarCrossWidth 后再找排在前面的 TarCrossColor 必失败 → **每次都返回 FALSE**，导致启动时 VisionASM.cpp:284-289 把语言强制改回简体中文并重写，十字颜色永远是缺省；② `LoadModelFromFile` 在 EnableMultiCommShare 之后才找 DisplayShowMode（文件中它在前面），`DisplayShowMode=1` 永远读不回；③ Mem/Cpu/Disk 阈值顺序颠倒，Mem 读不回。若 FindElem 从父元素起点查找，则都没问题。需要拿二进制库实测才能定论。
- D2 `LoadSystemConfigInfo`：先 `AddElem("Sys%d")` 再 FindElem（SC.cpp:1837），读入路径里在改文档；"项目版本"读的仍是 `SoftwareStandardVersion`（SC.cpp:1807-1811）；整个函数无活调用。
- D3 `SaveSystemConfigInfo` 把 `PosNum` 写两次，漏写 `CamPlatType`，而 Load 端要读 `CamPlatType`（SC.cpp:2332-2335 vs 1960）。
- D4 `CommRecDelayEnable/Time` 只写不读（SOC.cpp:1788-1798）；"847E" CPU 判断两分支相同（SOC.cpp:176-185）；`cpu_getbrand` 失败时 chCPU 未初始化即转 CString（SOC.cpp:173-175）。
- D5 拷贝构造与 `operator=` 漏拷 `m_strAdminPassword2`、`m_AlignOffsetAreaGui`、授权相关 5 个串（SOC.cpp:281-512）→ 拷贝后的对象再 `SaveSystemOption` 会把 Code2 写成空串、区域补偿 GUI 恢复缺省。
- D6 配置工具 `SavePlatformInfo` 无论目标是哪份文件都写根 `UserCustomSet`（CTD.cpp:1157），而 `LoadDefaultPlatformInfo` 要求根 `DefaultSet` → 工具自己写的默认文件读不回；主程序写的 DefaultSet 是旧格式（无 SystemNum）→ 工具读到 0 个平台但返回 true。结果"恢复默认"按钮恢复的是结构缺省（目标不随平台），不是代码定制缺省。实物 x64_VerBox/DefaultPlatformInfo.xml 的根就是 UserCustomSet。
- D7 `OnInitDialog` 无条件 `m_bFirstCreatFileUser = true`（CTD.cpp:274）→ 取消时只要默认文件是本次新建，就连同用户文件一起删。
- D8 `OnBnClickedBtnPlatformDelete` 总是先删全表最后一个元素，再对非末尾系统做错位挪动，且挪动循环上界 `size()-2` 少挪一位（CTD.cpp:1577-1595）；多系统时极易删错平台。
- D9 删除 WS 目录用相对路径 `VSConfig\WS%d` 且依赖当前工作目录，ShellExecute 返回值不检查（CTD.cpp:368-373）；保存后用 `TerminateProcess(…, 0x1010)` 退出，析构与互斥释放都不执行。
- D10 `SaveUserSetPlatformInfo` 与 `SetPlatformNum` 在主程序中无调用者；`m_vDlgSearchToolInfo`、`m_XMLConfigurator` 成员未使用（SystemConfigure.h:94-96）。
- D11 `CSystemConfigure` 构造中建目录失败直接 return，后续平台表为空，`GetPlatformNum()` 会访问 `m_vSystemInfo[0]` 越界（SC.cpp:47-54, 2559）。
- D12 `LoadUserSetPlatformInfo`：文件有 SystemNum 但缺 `Sys<i>` 时平台表被清空而系统平台数仍是 1 → 所有 GetSysPlatformInfo 失败（SC.cpp:168-214）。
- D13 光源：`SetConnectTimeOut(ms/1000)` 整除，配 <1000 ms 变 0（LC.cpp:90）；`SetChannelIntensityValue` 判断用缓存配置而不是调用方配置；`SetAllMultiChannelIntensityValue` 只支持平台 0/1（LC.cpp:401-492），第 3 个工位的光源在指令期间不会被置满/置零；`m_bLightCtrlUsed` 是 bool 却与 1 比较（LC.cpp:412）。
- D14 日志：`SaveLogText(CString,int)` 忽略使能（LFS.cpp:58-61 被注释）；`SaveLogText(head,text)` 把 head 接到末尾（LFS.cpp:192）；`SaveLogRecord(bTime=FALSE)` 丢弃正文只写空行（LFS.cpp:234-237）；`ShowLogRecord` 的 push_back 在锁外（LFS.cpp:269-270）；`CFileStatus` 在文件不存在时 m_size 未定义；超限直接删档。
- D15 资源监视：`DiffFileTime` 对 32 位 DWORD 左移 32 位（未定义行为，MSVC 实际等于不移位后按位或），高位跨越时 CPU 率错误（SSI.cpp:410-412）；`delete pBuf` 应为 `delete[]`（SSI.cpp:335）；`OpenProcess(PROCESS_ALL_ACCESS)` 取自身句柄多余；StopMonitor 超时 TerminateThread 后还 `delete m_pUiThread`，未超时分支不 delete（泄漏，SSI.cpp:221-229）。
- D16 注释与实现不符：`MAXFaJobNums` 注释 100 实为 10（SOC.cpp:268）；`m_strRestDate` 注释 720 实为 730；键名 `CameraEnabled` 实际含义是"启动显示相机 SN 设置"；SysPlatformInfo `m_nShowMode` 的显示排列注释（SPI.h:82-100）对应的成员已删除。
- D17 配置工具 App 构造里第一次 `GetLastError()==ERROR_ALREADY_EXISTS` 检查对应的 CreateMutex 已注释，判断的是不相干的上一个错误码（VisionASMConfigTool.cpp:31-37）。
