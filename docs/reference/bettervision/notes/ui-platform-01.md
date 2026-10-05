# ui-platform-01 平台 / 产品选项对话框（对位、拾取、点胶、折弯、焊接、通信、拍照、标定，第 1 部分）

> 范围：manifest `ui-platform-01` 的 39 个文件（19 个 .cpp + 20 个 .h），共 14,369 行，全部逐行读完。
> 编码：全部 UTF-8 BOM；**`DlgPlatformOption_Align_Set.cpp` 是"UTF-8 被当 GBK 再存成 UTF-8"的双重编码乱码**，阅读时另存了解码对照件 `_tmp/Align_Set_fixed.cpp`（行号与原文件一一对应）。
> 死代码：`DlgSysPlatformOptionParam.h`（及同名 .cpp）**不在 `VisionASM.vcxproj` 中**，是旧版"单页平台选项"的残留，不参与编译，只用来佐证字段含义。
> 控件中文标题取自 `VisionASM.rc`（GBK）中对应 IDD 的资源（整理件 `_tmp/ui-platform-01_rc.txt`）。

## 覆盖清单

### 头文件（类声明 / 内联函数）

| 文件 | 起止行 | 内容 |
|---|---|---|
| CDlgWeldInfo.h | 7-94 | `class CCDlgWeldInfo`（IDD_DLG_WELD_SETTING）；内联 SetSysInfoStringsRef/EnableSysKeyboard |
| DLGBendSetting.h | 8-136 | `class CDlgBendSetting`（IDD_DLG_BENDING_SETTING）；122-129 折弯最大移动量成员注释 |
| DlgGlueOtherParamSet.h | 7-39 | `class CDlgGlueOtherParamSet`（IDD_DLG_GLUE_OTHER_PARAM_SET） |
| DlgGluePathPlan.h | 11-256 | `class CDlgGluePathPlan`（IDD_DLG_GLUE_PATH_PLAN）；内联 SetSysInfoStringsRef/SetKeyBoardEnable/GetGluePathTool；静态 ThreadReceiveData |
| DlgGluePathTypeList.h | 7-59 | `class CDlgGluePathTypeList`（IDD_DLG_GLUE_PATH_TYPE_LIST） |
| DlgPlatformLayoutMode.h | 6-56 | `class CDlgPlatformLayoutMode`（IDD_DLG_PLATFORM_LAYOUT_MODE）；内联 SetSysInfoStringsRef |
| DlgPlatformOption_Align_Set.h | 6-127 | `class CDlgPlatformOption_Align_Set`（IDD_SYS_PLATFORM_OPTION_ALIGN_SET）；22-23 两个 `vector<pair<int,CString>>` 下拉值表；内联 SetParentWnd/EnableSysKeyboard |
| DlgPlatformOption_Calibrate.h | 7-80 | `class CDlgPlatformOption_Calibrate`（IDD_SYS_PLATFORM_OPTION_CALIBRATE_SET） |
| DlgPlatformOption_Comm.h | 6-41 | `class CDlgPlatformOption_Comm`（IDD_SYS_PLATFORM_OPTION_COMM_SET） |
| DlgPlatformOption_Glue.h | 7-58 | `class CDlgPlatformOption_Glue`（IDD_SYS_PLATFORM_OPTION_GLUE_SET） |
| DlgPlatformOption_MultiEx.h | 6-37 | `class CDlgPlatformOption_MultiEx`（IDD_SYS_PLATFORM_OPTION_MULTIEX_SET） |
| DlgPlatformOption_Offset.h | 6-69 | `class CDlgPlatformOption_Offset`（IDD_SYS_PLATFORM_OPTION_OFFSET）；内联 SetVisionASMRef |
| DlgPlatformOption_Pick.h | 6-53 | `class CDlgPlatformOption_Pick`（IDD_SYS_PLATFORM_OPTION_PICK_SET） |
| DlgPlatformOption_SnapSet.h | 6-79 | `class CDlgPlatformOption_SnapSet`（IDD_SYS_PLATFORM_OPTION_SNAP_SET）；25 声明 IsStringPositiveNumerical 但 .cpp 无定义（从未调用） |
| DlgPlatformOptionParamEx.h | 19-98 | `class CDlgPlatformOptionParamEx`（IDD_SYS_PLATFORM_OPTION_PARAM1，9 子页容器）；内联 EnableSysKeyboard/SetParentWnd/SetVisionASMRef/SetPlatformOptionInfo |
| DlgPlatformOptionSearchToolList.h | 7-60 | `class CDlgPlatformOptionSearchToolList`（IDD_SYS_PLATFORM_OPTION_SEARCHTOOL） |
| DlgPosSelect.h | 6-35 | `class CDlgPosSelect`；内联 SetPosIndex(19)/GetSelectPosIndex(20)=`m_vnPosIndex[m_nRdPosIndex]` |
| DlgProductShutter.h | 9-49 | `class CDlgProductShutter`（IDD_DLG_PRODUCT_SHUTTER）；成员 CameraParamSet ×3、CameraParamEnable |
| DlgSysLayoutParamSetting.h | 10-68 | `class CDlgSysLayoutParamSetting`（IDD_DLG_SYS_LAYOUT_PARAM_SETTING）；内联 SetSysInfoStringsRef/SetParentWnd/EnableSysKeyboard |
| DlgSysPlatformOptionParam.h | 12-289 | **未编译** `class CDlgSysPlatformOptionParam`（旧单页平台选项）；字段注释可作语义佐证（72-73, 114-119, 128-130, 157, 246-247） |

### 消息映射宏（控件 → 处理函数）

| 文件 | 起止行 | 要点 |
|---|---|---|
| CDlgWeldInfo.cpp | 59-80 | 5 个编辑框 Set/KillFocus、启用复选、9 个单选 |
| DLGBendSetting.cpp | 118-155 | 18 个编辑框 Set/KillFocus（复选、单选无处理函数） |
| DlgGlueOtherParamSet.cpp | 40-47 | OK/Cancel + 4 个 SetFocus |
| DlgGluePathPlan.cpp | 131-163 | OK/Cancel、4 个显示消息、插入/删除/上移/下移、对象搜索1/2、Mark坐标系计算、画布尺寸、偏移列表右键/双击、关闭、其他参数、扩展序号、路径备份/加载；**IDC_BTN_LOAD_GLUE_PIC 映射被注释（150）** |
| DlgGluePathTypeList.cpp | 55-68 | 4 个类型单选 + 2 个偏移复选 + 4 个 SetFocus |
| DlgPlatformLayoutMode.cpp | 36-39 | OK/Cancel |
| DlgPlatformOption_Align_Set.cpp | 119-157 | 6 个上下限编辑框；UVWR 16 个映射与判定单选映射全部注释（134-154）；2 个下拉 |
| DlgPlatformOption_Calibrate.cpp | 63-72 | 3 个编辑框、"设置标定轴方向反置"按钮、映射方式下拉 |
| DlgPlatformOption_Comm.cpp | 36-37 | 空 |
| DlgPlatformOption_Glue.cpp | 39-48 | 4 个编辑框 |
| DlgPlatformOption_MultiEx.cpp | 34-35 | 空 |
| DlgPlatformOption_Offset.cpp | 51-65 | 6 个编辑框 + "设置补偿示意图" |
| DlgPlatformOption_Pick.cpp | 45-50 | 2 个编辑框 |
| DlgPlatformOption_SnapSet.cpp | 79-82 | 重定位次数编辑框 |
| DlgPlatformOptionParamEx.cpp | 97-108 | Tab 切换 + 9 个功能单选共用 OnBnClickedRadioParam |
| DlgPlatformOptionSearchToolList.cpp | 36-44 | 恢复默认、全选、两个列表 NM_CLICK、3 个速度等级单选 |
| DlgPosSelect.cpp | 31-33 | OK |
| DlgProductShutter.cpp | 43-49 | WM_HSCROLL、重置、3 个启用复选 |
| DlgSysLayoutParamSetting.cpp | 48-53 | OK/Cancel、运行窗口宽度 Set/KillFocus |

### 函数定义（.cpp，含注释掉的死函数，共 442 条：417 条有效 + 25 条整段注释）

**CDlgWeldInfo.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CCDlgWeldInfo::CCDlgWeldInfo | 15-38 | 构造：成员缺省值 |
| CCDlgWeldInfo::~CCDlgWeldInfo | 40-42 | 析构(空) |
| CCDlgWeldInfo::DoDataExchange | 44-56 | DDX 控件↔成员 |
| CCDlgWeldInfo::OnInitDialog | 86-94 | UpdateDialogLanguage |
| CCDlgWeldInfo::OnKillfocusEditWeldMovementRatioX | 97-113 | KillFocus：校验/格式化 |
| CCDlgWeldInfo::UpdateDialogLanguage | 115-118 | g_vsLanguage.LoadWindowRes 多语言 |
| CCDlgWeldInfo::OnSetfocusEditWeldMovementRatioX | 120-148 | SetFocus：软键盘→KillFocus |
| CCDlgWeldInfo::OnKillfocusEditWeldMovementRatioY | 154-170 | KillFocus：校验/格式化 |
| CCDlgWeldInfo::OnSetfocusEditWeldMovementRatioY | 173-202 | SetFocus：软键盘→KillFocus |
| CCDlgWeldInfo::OnKillfocusEditWeldAmmendMovementRatioX | 207-223 | KillFocus：校验/格式化 |
| CCDlgWeldInfo::OnSetfocusEditWeldAmmendMovementRatioX | 226-255 | SetFocus：软键盘→KillFocus |
| CCDlgWeldInfo::OnKillfocusEditWeldAmmendMovementRatioY | 260-276 | KillFocus：校验/格式化 |
| CCDlgWeldInfo::OnSetfocusEditWeldAmmendMovementRatioY | 279-308 | SetFocus：软键盘→KillFocus |
| CCDlgWeldInfo::OnOK | 311-318 | 写日志"[保存]退出"后 CDialog::OnOK |
| CCDlgWeldInfo::OnCancel | 321-328 | 写日志"[取消]退出" |
| CCDlgWeldInfo::OnBnClickedCheckEnableWeld | 331-339 | UpdateData+写日志 |
| CCDlgWeldInfo::OnTargetSearchTimesChange | 340-352 | 目标定位次数单选变化只写操作日志(old→new) |
| CCDlgWeldInfo::OnWeldSearchBenchChange | 353-364 | XY 基准单选变化只写日志 |
| CCDlgWeldInfo::OnWeldAngleBenchChange | 365-376 | 角度基准单选变化只写日志 |
| CCDlgWeldInfo::OnBnClickedRadioWeldTargetMulSearch | 378-383 | →OnTargetSearchTimesChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldTargetOneSearch | 386-390 | →OnTargetSearchTimesChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldTargetZeroSearch | 393-397 | →OnTargetSearchTimesChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldObjectBench | 400-404 | →OnWeldSearchBenchChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldTargetBench | 407-411 | →OnWeldSearchBenchChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldNoBench | 414-418 | →OnWeldSearchBenchChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldObjectAngleBench | 421-425 | →OnWeldAngleBenchChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldTargetAngleBench | 428-432 | →OnWeldAngleBenchChange |
| CCDlgWeldInfo::OnBnClickedRadioWeldNoAngleBench | 435-439 | →OnWeldAngleBenchChange |
| CCDlgWeldInfo::IsStringPositiveNumerical | 441-463 | 正数串校验(首位仅+) |
| CCDlgWeldInfo::OnEnKillfocusEditWeldMovementRatioD | 465-482 | KillFocus：校验/格式化 |
| CCDlgWeldInfo::OnEnSetfocusEditWeldMovementRatioD | 485-515 | 带符号软键盘，但 KillFocus 仍按正数校验 |
| CCDlgWeldInfo::SavePrevProduct | 517-554 | 把界面值写入"上一平台/上一产品"的 CWeldInfo |
| CCDlgWeldInfo::IsProductChanged | 556-619 | 逐字段与产品比较(double 精确 !=) |
| CCDlgWeldInfo::OnPlatformChange | 621-642 | 切平台：UpdateDlgData(FALSE)+同步索引 |
| CCDlgWeldInfo::UpdateDlgData | 644-767 | TRUE 写当前产品/FALSE 读产品(无产品则建空产品并存盘)+权限显隐 |
| CCDlgWeldInfo::GetDlgTempData | 769-795 | 界面值写进调用方给的 CProductData |
| CCDlgWeldInfo::GetNewDefName | 797-812 | （整段注释，死代码）旧默认名 Job%d |
| CCDlgWeldInfo::EnableWindowByAuthorizeset | 814-824 | 权限显隐全部子控件 |
| CCDlgWeldInfo::PreTranslateMessage | 826-833 | 吞 Alt+F4/Esc/Enter |

**DLGBendSetting.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgBendSetting::CDlgBendSetting | 19-70 | 构造：成员缺省值 |
| CDlgBendSetting::~CDlgBendSetting | 72-74 | 析构(空) |
| CDlgBendSetting::DoDataExchange | 76-115 | DDX 控件↔成员 |
| CDlgBendSetting::IsStringNumerical | 160-183 | 数字串校验(首位可±) |
| CDlgBendSetting::OnInitDialog | 187-206 | 按 m_bEnableMultiCalibExtension 显隐两个二维码复选 |
| CDlgBendSetting::OnSetfocusEditBendPixelSize | 209-234 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::UpdateDialogLanguage | 236-239 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgBendSetting::OnKillfocusEditBendPixelSize | 243-262 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditTargetDistanceOffset | 265-287 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditTargetDistanceOffset | 290-308 | KillFocus：**错写 m_strThreOffsetX**（缺陷） |
| CDlgBendSetting::OnSetfocusEditObjectDistanceOffset | 311-334 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditObjectDistanceOffset | 337-355 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditLeftOffsetX | 358-382 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditLeftOffsetX | 385-404 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditLeftOffsetY | 407-430 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditLeftOffsetY | 433-451 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditRightOffsetX | 453-476 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditRightOffsetX | 479-497 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditRightOffsetY | 499-522 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditRightOffsetY | 525-544 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditThreOffsetX | 548-572 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditThreOffsetX | 575-595 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditThreOffsetY | 598-622 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditThreOffsetY | 625-643 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditPressOkMinY | 646-671 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditPressOkMinY | 674-692 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditPressOkMaxY | 695-719 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditPressOkMaxY | 722-741 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditPressNgMinY | 744-768 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditPressNgMinY | 771-790 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditPressNgMaxY | 793-815 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditPressNgMaxY | 818-836 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnKillfocusEditBendLoadX | 840-858 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditBendLoadX | 861-884 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnKillfocusEditBendLoadY | 887-905 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnSetfocusEditBendLoadY | 908-931 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::PreTranslateMessage | 934-941 | 吞 Alt+F4/Esc/Enter |
| CDlgBendSetting::EnableWindowByAuthorizeset | 943-953 | 权限显隐全部子控件 |
| CDlgBendSetting::GetNewDefName | 955-970 | （整段注释，死代码） |
| CDlgBendSetting::SavePrevProduct | 973-1040 | 界面值写入上一产品 CBendInfo |
| CDlgBendSetting::IsProductChanged | 1042-1212 | 逐字段比较 CBendInfo |
| CDlgBendSetting::OnPlatformChange | 1214-1233 | 切平台刷新 |
| CDlgBendSetting::GetDlgTempData | 1235-1293 | 界面值写入给定产品 |
| CDlgBendSetting::UpdateDlgData | 1295-1480 | TRUE 写/FALSE 读 CBendInfo + 权限 BendSet&&m_bShowBend |
| CDlgBendSetting::OnEnSetfocusEditMaxMoveX | 1483-1504 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnEnKillfocusEditMaxMoveX | 1507-1524 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnEnSetfocusEditMaxMoveY | 1527-1548 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnEnKillfocusEditMaxMoveY | 1551-1568 | KillFocus：校验/格式化 |
| CDlgBendSetting::OnEnSetfocusEditMaxMoveD | 1571-1592 | SetFocus：软键盘→KillFocus |
| CDlgBendSetting::OnEnKillfocusEditMaxMoveD | 1595-1612 | KillFocus：校验/格式化 |

**DlgGlueOtherParamSet.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgGlueOtherParamSet::CDlgGlueOtherParamSet | 13-22 | 构造：成员缺省值 |
| CDlgGlueOtherParamSet::~CDlgGlueOtherParamSet | 24-26 | 析构(空) |
| CDlgGlueOtherParamSet::DoDataExchange | 28-37 | DDX 控件↔成员 |
| CDlgGlueOtherParamSet::OnBnClickedOk | 53-59 | UpdateData(TRUE) 后关闭 |
| CDlgGlueOtherParamSet::OnBnClickedCancel | 62-66 | 取消 |
| CDlgGlueOtherParamSet::OnInitDialog | 69-85 | 当前/新线距 %.3f 显示，偏移点类型 combo 选 0 |
| CDlgGlueOtherParamSet::UpdateDialogLanguage | 87-90 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgGlueOtherParamSet::OnEnSetfocusEditCurLineOffset | 92-108 | 软键盘输入(无校验) |
| CDlgGlueOtherParamSet::OnEnSetfocusEditNewLineOffset | 111-127 | 软键盘输入(无校验) |
| CDlgGlueOtherParamSet::OnEnSetfocusEditSpeed | 130-146 | 软键盘输入(无校验) |
| CDlgGlueOtherParamSet::OnEnSetfocusEditOffsetPointDis | 149-165 | 软键盘输入(无校验) |

**DlgGluePathPlan.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgGluePathPlan::CDlgGluePathPlan | 16-60 | 默认构造(成员清零, m_nPreExProSel=0) |
| CDlgGluePathPlan::CDlgGluePathPlan | 62-106 | 带 CGluePathTool 的构造(拷贝路径工具) |
| CDlgGluePathPlan::~CDlgGluePathPlan | 108-117 | CleanResource + delete 全部路径元素 |
| CDlgGluePathPlan::DoDataExchange | 119-128 | DDX 控件↔成员 |
| CDlgGluePathPlan::OnInitDialog | 169-185 | InitDlgItem；若 !IsCommOpen(0) 则 OpenComm(0)；起轮询线程；建退出事件 |
| CDlgGluePathPlan::UpdateDialogLanguage | 187-190 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgGluePathPlan::InitDlgItem | 192-202 | 依次初始化列表/偏移列表/combo/状态栏/显示/扩展序号/其他/路径数据 |
| CDlgGluePathPlan::InitCbbUI | 205-213 | 画布尺寸 combo 7 档 16*12…1024*768 |
| CDlgGluePathPlan::InitListUI | 215-257 | 路径列表 10 列(序号/类型/角度/示教起中终/轴起中终/速度) |
| CDlgGluePathPlan::InitOffsetListUI | 260-289 | 偏移点列表 6 列 |
| CDlgGluePathPlan::InitStatusUI | 291-316 | 3 栏状态栏 + 成功/失败图标 |
| CDlgGluePathPlan::SetStatusImagePos | 319-327 | 状态栏第 3 栏显示 (x,y) |
| CDlgGluePathPlan::SetSBStatus | 329-336 | 状态栏图标+第 2 栏文字 |
| CDlgGluePathPlan::InitDisplayUI | 338-447 | 建 2 个相机显示(绿色十字)+路径画布；SetPosDisplay(0/1) |
| CDlgGluePathPlan::InitCbbProductExIndex | 449-479 | 多标定扩展时扩展序号 1..Max+1，否则仅 "1" 且隐藏 |
| CDlgGluePathPlan::InitOtherUI | 481-485 | 隐藏两个列表内编辑框 |
| CDlgGluePathPlan::InitPathData | 488-528 | 从 pProduct->m_vcAlnGluePath[ex] 载入路径、画布尺寸、元素 |
| CDlgGluePathPlan::UpdateButtonStatus | 531-543 | 采集中禁用编辑/搜索/计算/OK/Cancel |
| CDlgGluePathPlan::CleanResource | 545-549 | 释放状态栏与显示 |
| CDlgGluePathPlan::CleanStatusRes | 551-569 | 释放状态栏/图标（失败图标后错置成功图标指针） |
| CDlgGluePathPlan::CleanDisplay | 571-599 | 释放 3 个显示与十字 |
| CDlgGluePathPlan::OnDisplayMouseMove | 601-630 | 画布鼠标→图像坐标显示 |
| CDlgGluePathPlan::OnDisplayDragStart | 632-658 | 拖拽开始同步列表选中 |
| CDlgGluePathPlan::OnDisplayDragStop | 661-689 | 拖拽结束刷新该元素列表行 |
| CDlgGluePathPlan::OnDisplayClick | 692-717 | 点击画布：同步选中或恢复上次选中 |
| CDlgGluePathPlan::SetVisionAlignerRef | 721-770 | 接管视觉对象显示/主窗口；备份各扩展序号示教信息与路径 |
| CDlgGluePathPlan::RestoreASMStatus | 773-791 | 停采集、还原显示与主窗口 |
| CDlgGluePathPlan::OnGrabCamImage | 794-872 | 前 2 相机连续采集/停止切换(失败回滚) |
| CDlgGluePathPlan::OnBnClickedBtnGrabImage | 874-885 | "采集图像/停止采集"按钮 |
| CDlgGluePathPlan::SearchTargetPos | 887-889 | 空函数 |
| CDlgGluePathPlan::SearchObjectPos | 891-978 | 临时开 SaveAlignPos、关 AutoAlign，调 SingleCameraAlignerObjectSearchExFOBJ(n,0) 记 Mark 像素与拍照轴位 |
| CDlgGluePathPlan::OnDestroy | 981-998 | 停线程(StopReceiveComm(0)、超时 TerminateThread)，删元素，还原 |
| CDlgGluePathPlan::WindowProc | 1001-1022 | WM_UPDATE_DISPLAY_IMAGE→UpdateDisplayImage |
| CDlgGluePathPlan::OnBnClickedBtnInsertPath | 1025-1058 | 弹路径类型对话框→InsertElementPath |
| CDlgGluePathPlan::GetSelectedElement | 1060-1073 | 取首个选中元素 |
| CDlgGluePathPlan::GetSelectElementIndex | 1075-1088 | 取选中元素下标(-1) |
| CDlgGluePathPlan::GetElementIndex | 1091-1104 | 指针→下标 |
| CDlgGluePathPlan::UpdateElementDataShow | 1107-1148 | 元素数据→列表 10 列 + 刷偏移列表 |
| CDlgGluePathPlan::UpdateElementDataShow | 1150-1154 | 按下标调用上一个 |
| CDlgGluePathPlan::UpdateListAllItemData | 1158-1170 | 按下标取数据刷新行 |
| CDlgGluePathPlan::UpdateListAllItemData | 1173-1226 | 数据→列表行(%.3f,%.3f) |
| CDlgGluePathPlan::SetElementSelect | 1228-1243 | 切换选中元素并刷新 |
| CDlgGluePathPlan::InsertElementPath | 1252-1318 | 按类型生成数据→建元素(点/线/弧入列表，偏移点挂父)→ExecTeach(2)→同步 |
| CDlgGluePathPlan::CreateElementPathData | 1321-1635 | 核心几何：点/偏移点/线(平行/垂直/连接)/弧的平台坐标生成 |
| CDlgGluePathPlan::CreateOffsetPointData | 1638-1767 | 给定父线段按距离求起/终点偏移点 |
| CDlgGluePathPlan::DeleteElementPath | 1769-1802 | 删元素+列表行，重刷，选中第 0 行 |
| CDlgGluePathPlan::MoveElementPathUp | 1806-1817 | 与上一项交换指针并刷新(不重示教) |
| CDlgGluePathPlan::MoveElementPathDown | 1820-1833 | 与下一项交换 |
| CDlgGluePathPlan::DeleteAllElementPath | 1837-1848 | 删全部元素与列表 |
| CDlgGluePathPlan::UpdateElementPath | 1851-1854 | SetGluePathElementData 包装 |
| CDlgGluePathPlan::InsertElementPath | 1858-1886 | 拷贝已有元素入列表(载入时用) |
| CDlgGluePathPlan::UpdateElementFromList | 1888-1910 | 列表文本→选中元素数据(名称/角度/示教/轴/速度) |
| CDlgGluePathPlan::UpdateList | 1915-1921 | 全部行刷新 |
| CDlgGluePathPlan::DeleteListItem | 1923-1926 | 删列表行 |
| CDlgGluePathPlan::Transfrom | 1928-1936 | "x,y" 字符串→sc2Vector |
| CDlgGluePathPlan::OnLvnItemchangedListGluePath | 1938-1957 | 列表选中变化→SetElementSelect |
| CDlgGluePathPlan::OnNMDblclkListGluePath | 1960-2031 | 双击单元格编辑(软键盘或内嵌编辑框)→更新并按列示教 |
| CDlgGluePathPlan::OnEnKillfocusEditListItem | 2034-2063 | 内嵌编辑框失焦→写回+示教+偏移点重算 |
| CDlgGluePathPlan::PreTranslateMessage | 2068-2085 | 吞 Esc/Enter |
| CDlgGluePathPlan::OnBnClickedBtnDeletePath | 2088-2099 | 删除选中路径 |
| CDlgGluePathPlan::OnBnClickedBtnPathUp | 2102-2120 | 上移(首项提示) |
| CDlgGluePathPlan::OnBnClickedBtnPathDown | 2123-2141 | 下移(末项提示) |
| CDlgGluePathPlan::OnBnClickedBtnTargetSearch | 2146-2164 | 空(FTGT 目标搜索被注释) |
| CDlgGluePathPlan::OnBnClickedBtnLoadGluePic | 2167-2188 | 载入 bmp 到画布(消息映射已注释=死代码) |
| CDlgGluePathPlan::OnBnClickedBtnTargetSearch1 | 2191-2195 | m_nEvent=1(对象搜索位置1) |
| CDlgGluePathPlan::OnBnClickedBtnTargetSearch2 | 2198-2202 | m_nEvent=2(对象搜索位置2) |
| CDlgGluePathPlan::ThreadReceiveData | 2204-2230 | 100ms 轮询 m_nEvent→SearchObjectPos(0/1) |
| CDlgGluePathPlan::OnBnClickedBtnGlueCalcu | 2232-2249 | "Mark坐标系计算"：取 Mark 平台坐标→SetProductMarkPos→CreateMarkCoord |
| CDlgGluePathPlan::ExecTeach | 2251-2280 | 路径写回产品→SetAlignParamGlueTeachInfo→ExecuteBenchMarkGlue(type,ex)，失败回滚 |
| CDlgGluePathPlan::OnBnClickedOk | 2282-2324 | 校验→写回路径与画布尺寸→SaveGluePathPlanInfo→SetAlignParamGlueTeachInfo |
| CDlgGluePathPlan::OnBnClickedCancel | 2327-2344 | 还原全部扩展序号的路径与示教信息 |
| CDlgGluePathPlan::OnCbnSelchangeCbbProductSize | 2346-2350 | →UpdateProductSize |
| CDlgGluePathPlan::UpdateProductSize | 2353-2387 | 按 "W*H" 建白色画布，重建平台/Mark 坐标系，元素原点设画布中心 |
| CDlgGluePathPlan::SetGluePathTool | 2390-2393 | 设置路径工具 |
| CDlgGluePathPlan::UpdateGluePathData | 2396-2514 | 按示教表索引把 Mark/平台/轴三套坐标同步回元素 |
| CDlgGluePathPlan::UpdateCurrentPathOffsetPointToList | 2517-2535 | 列出当前路径的起/终偏移点 |
| CDlgGluePathPlan::UpdateOffsetPointInfoToList | 2537-2557 | 偏移点→偏移列表 6 列 |
| CDlgGluePathPlan::ExecGlueTeachFromModifyList | 2559-2592 | 列3-5→示教类型1；列6-8→类型0 |
| CDlgGluePathPlan::OnNMRClickListGluePathOffset | 2597-2620 | 右键确认后删除偏移点 |
| CDlgGluePathPlan::OnNMDblclkListGluePathOffset | 2623-2683 | 偏移列表单元格编辑 |
| CDlgGluePathPlan::OnEnKillfocusEditOffsetListItem | 2686-2697 | 偏移列表编辑框失焦→写回+示教 |
| CDlgGluePathPlan::UpdateOffsetElementFromList | 2701-2742 | 偏移列表→偏移点数据；列5 改距离则重算位置 |
| CDlgGluePathPlan::ExecGlueTeachFromModifyOffsetList | 2745-2785 | 列3→类型1；列4→类型0(缺 break 落入)；列5→类型2 |
| CDlgGluePathPlan::OnClose | 2787-2803 | × 关闭同 Cancel 还原 |
| CDlgGluePathPlan::OnNMClickListGluePath | 2806-2819 | 点空白时默认选中第 0 行 |
| CDlgGluePathPlan::GetParallelLinesDis | 2822-2869 | 前两条路径是否平行(|Δθ|≤0.001rad)及带符号间距 |
| CDlgGluePathPlan::ResetParallelLinesDis | 2872-2914 | 按新间距平移第 i 条路径 Δ·i |
| CDlgGluePathPlan::GetFirstPathSpeed | 2917-2929 | 取第 0 条路径速度 |
| CDlgGluePathPlan::ResetPathSpeed | 2933-2962 | 统一设置全部路径与偏移点速度 |
| CDlgGluePathPlan::GetFirstPathOffsetPointDis | 2965-2984 | 取第 0 条路径第 0 个偏移点名称与距离 |
| CDlgGluePathPlan::ResetPathOffsetPointDis | 2987-3028 | 按名称统一改偏移距离并重算位置 |
| CDlgGluePathPlan::OnBnClickedBtnOtherParamSet | 3032-3106 | "其他参数"：平行线间距/速度/偏移点统一修改→ExecTeach(2) |
| CDlgGluePathPlan::OnCbnSelchangeCbbMulProductIndex | 3109-3133 | 切扩展序号：先存旧序号路径再载入新序号 |
| CDlgGluePathPlan::OnBnClickedBtnPathSaveAs | 3136-3155 | "路径备份"：SaveGluePathPlanInfo(idx,path,true) |
| CDlgGluePathPlan::OnBnClickedBtnPathLoad | 3158-3184 | "路径加载"：LoadGluePathPlanInfo(idx,path,true)→InitPathData |
| CDlgGluePathPlan::UpdateStatusBar | 3186-3195 | 按 m_bStatusBarFlag 刷状态栏 |

**DlgGluePathTypeList.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgGluePathTypeList::CDlgGluePathTypeList | 13-31 | 构造：成员缺省值 |
| CDlgGluePathTypeList::~CDlgGluePathTypeList | 33-35 | 析构(空) |
| CDlgGluePathTypeList::DoDataExchange | 37-52 | DDX 控件↔成员 |
| CDlgGluePathTypeList::OnBnClickedCancel | 74-78 | 取消 |
| CDlgGluePathTypeList::OnBnClickedOk | 81-150 | 单选/复选→m_nPathType/角度关系/连接关系/距离/名称 |
| CDlgGluePathTypeList::OnInitDialog | 153-169 | 所选路径非线段则禁用"偏移点"；默认按"点"布局 |
| CDlgGluePathTypeList::UpdateDialogLanguage | 171-174 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgGluePathTypeList::OnBnClickedRdPoint | 176-192 | "点"：禁用全部选项 |
| CDlgGluePathTypeList::OnBnClickedRdOffsetPoint | 194-209 | "偏移点"：启用偏移选项 |
| CDlgGluePathTypeList::OnBnClickedRdLineseg | 213-233 | "线段"：平行/垂直/线距/线数仅当选中线段；连接仅当有选中 |
| CDlgGluePathTypeList::OnBnClickedRdCirclearc | 236-254 | "圆弧"：只允许连接选项 |
| CDlgGluePathTypeList::OnBnClickedChkPointOffsetStart | 259-265 | 起点偏移与终点偏移互斥 |
| CDlgGluePathTypeList::OnBnClickedChkPointOffsetEnd | 268-274 | 终点偏移与起点偏移互斥 |
| CDlgGluePathTypeList::OnEnSetfocusEditOffsetStartDis | 279-295 | 软键盘输入(无校验) |
| CDlgGluePathTypeList::OnEnSetfocusEditOffsetEndDis | 298-314 | 软键盘输入(无校验) |
| CDlgGluePathTypeList::OnEnSetfocusEditOffsetLineDis | 317-333 | 软键盘输入(无校验) |
| CDlgGluePathTypeList::OnEnSetfocusEditLineNum | 336-352 | 软键盘输入(无校验) |

**DlgPlatformLayoutMode.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformLayoutMode::CDlgPlatformLayoutMode | 15-23 | 构造：成员缺省值 |
| CDlgPlatformLayoutMode::~CDlgPlatformLayoutMode | 25-28 | 析构(空) |
| CDlgPlatformLayoutMode::DoDataExchange | 30-33 | DDX 控件↔成员 |
| CDlgPlatformLayoutMode::OnBnClickedOk | 45-49 | OnOK |
| CDlgPlatformLayoutMode::OnBnClickedCancel | 52-56 | OnCancel |
| CDlgPlatformLayoutMode::OnInitDialog | 59-67 | 空 |
| CDlgPlatformLayoutMode::PreTranslateMessage | 70-87 | 吞 Esc/Enter |
| CDlgPlatformLayoutMode::UpdateShow | 92-104 | 按(类型,平台数)重建布局并显隐 6 个工位框 |
| CDlgPlatformLayoutMode::FreeResource | 106-113 | 删布局对象 |
| CDlgPlatformLayoutMode::InitLayout | 117-140 | 按平台数分发 |
| CDlgPlatformLayoutMode::InitLayoutPlatformNum1 | 144-153 | 1 工位：类型0 |
| CDlgPlatformLayoutMode::InitLayoutPlatformNum2 | 157-177 | 2 工位：0水平/1垂直 |
| CDlgPlatformLayoutMode::InitLayoutPlatformNum3 | 181-262 | 3 工位：0..5 六种 |
| CDlgPlatformLayoutMode::InitLayoutPlatformNum4 | 266-312 | 4 工位：0 2×2/1 水平/2 垂直 |
| CDlgPlatformLayoutMode::InitLayoutPlatformNum5 | 316-397 | 5 工位：0/1/2/4（缺 3） |
| CDlgPlatformLayoutMode::InitLayoutPlatformNum6 | 401-448 | 6 工位：0 2行3列/1 3行2列 |
| CDlgPlatformLayoutMode::SetStVisible | 451-465 | 前 N 个框显示 |
| CDlgPlatformLayoutMode::LayoutIsValid | 468-471 | 布局对象非空即有效 |
| CDlgPlatformLayoutMode::UpdateDialogLanguage | 473-476 | g_vsLanguage.LoadWindowRes 多语言 |

**DlgPlatformOption_Align_Set.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_Align_Set::CDlgPlatformOption_Align_Set | 13-62 | 构造：成员缺省值 |
| CDlgPlatformOption_Align_Set::~CDlgPlatformOption_Align_Set | 64-66 | 析构(空) |
| CDlgPlatformOption_Align_Set::DoDataExchange | 68-116 | DDX 控件↔成员 |
| CDlgPlatformOption_Align_Set::SetPlatformJudgeModeShow | 161-175 | 空壳返回 TRUE(UVWR 判定显隐已注释) |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxX1 | 177-203 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxX1 | 205-222 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxX2U | 224-250 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxX2U | 252-269 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxY1 | 271-297 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxY1 | 299-316 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxY2U | 318-344 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxY2U | 346-363 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMinX1 | 365-391 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMinX1 | 393-411 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMinX2 | 413-439 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMinX2 | 441-458 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMinY1 | 460-486 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMinY1 | 488-505 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMinY2 | 507-533 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMinY2 | 535-552 | （整段注释，死代码） |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxX | 554-580 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxX | 582-599 | 上限 X：须 > 下限，%f |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxY | 601-627 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxY | 629-646 | 上限 Y：须 > 下限 |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxD | 648-674 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxD | 676-693 | 上限 θ：须 > 下限 |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxX2 | 695-721 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxX2 | 723-741 | 下限 X：须 < 上限 |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxY2 | 743-769 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxY2 | 771-788 | 下限 Y：须 < 上限 |
| CDlgPlatformOption_Align_Set::OnEnSetfocusEditAxisMoveMaxD2 | 790-816 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Align_Set::OnEnKillfocusEditAxisMoveMaxD2 | 818-835 | 下限 θ：须 < 上限 |
| CDlgPlatformOption_Align_Set::IsStringNumerical | 837-859 | 数字串校验(首位可±) |
| CDlgPlatformOption_Align_Set::EnableWindowByAuthorizeset | 861-875 | 按权限显隐(跳过 CIM 复选) |
| CDlgPlatformOption_Align_Set::PreTranslateMessage | 877-884 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_Align_Set::OnInitDialog | 887-919 | 回复标志 combo {2,3}、FTOC {0,1} |
| CDlgPlatformOption_Align_Set::UpdateDialogLanguage | 922-982 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgPlatformOption_Align_Set::OnBnClickedRdoPlatformXydJudge | 984-1011 | （整段注释）XYD/UVWR 判定切换 |
| CDlgPlatformOption_Align_Set::OnCbnSelchangeCmbReplcSymbol | 1014-1032 | combo→m_nOneAlignPrecisionRePlcSymbol |
| CDlgPlatformOption_Align_Set::UpdateDlgData | 1034-1069 | FALSE：两个回复标志值→combo 索引 |
| CDlgPlatformOption_Align_Set::OnCbnSelchangeCmbReplcSymbolFtoc | 1071-1092 | combo→m_nFTOCRePlcSymbol |

**DlgPlatformOption_Calibrate.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_Calibrate::CDlgPlatformOption_Calibrate | 13-31 | 构造：成员缺省值 |
| CDlgPlatformOption_Calibrate::~CDlgPlatformOption_Calibrate | 33-35 | 析构(空) |
| CDlgPlatformOption_Calibrate::DoDataExchange | 37-60 | DDX 控件↔成员 |
| CDlgPlatformOption_Calibrate::OnInitDialog | 78-109 | 三个 combo 填项并选 0 |
| CDlgPlatformOption_Calibrate::PreTranslateMessage | 112-119 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_Calibrate::OnEnSetfocusEditValAxisMoveRangeX | 121-138 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Calibrate::OnEnKillfocusEditValAxisMoveRangeX | 140-156 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Calibrate::OnEnSetfocusEditValAxisMoveRangeY | 158-175 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Calibrate::OnEnKillfocusEditValAxisMoveRangeY | 177-193 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Calibrate::OnEnSetfocusEditValAxisMoveRangeD | 195-212 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Calibrate::OnEnKillfocusEditValAxisMoveRangeD | 214-230 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Calibrate::IsStringPositiveNumerical | 232-254 | 正数串校验(首位仅+) |
| CDlgPlatformOption_Calibrate::EnableWindowByAuthorizeset | 256-332 | 权限显隐 + 目标对象分离时三个 combo 联动 |
| CDlgPlatformOption_Calibrate::OnBnClickedButtonSetCalibDirection | 334-348 | 弹 CDlgCalibAxisDirection 设 X/Y/D 标定反向 |
| CDlgPlatformOption_Calibrate::UpdateDialogLanguage | 351-410 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgPlatformOption_Calibrate::OnCbnSelchangeCmbObjTarSepImage | 412-447 | 映射方式切换→从属 combo 复位与显隐 |

**DlgPlatformOption_Comm.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_Comm::CDlgPlatformOption_Comm | 13-20 | 构造：成员缺省值 |
| CDlgPlatformOption_Comm::~CDlgPlatformOption_Comm | 22-24 | 析构(空) |
| CDlgPlatformOption_Comm::DoDataExchange | 26-33 | DDX 控件↔成员 |
| CDlgPlatformOption_Comm::EnableWindowByAuthorizeset | 41-51 | 权限显隐全部子控件 |
| CDlgPlatformOption_Comm::PreTranslateMessage | 53-60 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_Comm::OnInitDialog | 63-71 | UpdateDialogLanguage |
| CDlgPlatformOption_Comm::UpdateDialogLanguage | 73-134 | g_vsLanguage.LoadWindowRes 多语言 |

**DlgPlatformOption_Glue.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_Glue::CDlgPlatformOption_Glue | 13-22 | 构造：成员缺省值 |
| CDlgPlatformOption_Glue::~CDlgPlatformOption_Glue | 24-26 | 析构(空) |
| CDlgPlatformOption_Glue::DoDataExchange | 28-36 | DDX 控件↔成员 |
| CDlgPlatformOption_Glue::OnEnSetfocusEditGlueAxisMoveXMin | 53-73 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Glue::OnEnKillfocusEditGlueAxisMoveXMin | 74-91 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Glue::OnEnSetfocusEditGlueAxisMoveXMax | 92-112 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Glue::OnEnKillfocusEditGlueAxisMoveXMax | 113-130 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Glue::OnEnSetfocusEditGlueAxisMoveYMin | 131-151 | 软键盘→**错调 XMax 的 KillFocus** |
| CDlgPlatformOption_Glue::OnEnKillfocusEditGlueAxisMoveYMin | 152-169 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Glue::OnEnSetfocusEditGlueAxisMoveYMax | 170-190 | 软键盘→**错调 XMax 的 KillFocus** |
| CDlgPlatformOption_Glue::OnEnKillfocusEditGlueAxisMoveYMax | 192-209 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Glue::IsStringNumerical | 211-233 | 数字串校验(首位可±) |
| CDlgPlatformOption_Glue::UpdateDialogLanguage | 235-295 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgPlatformOption_Glue::OnInitDialog | 297-305 | UpdateDialogLanguage |
| CDlgPlatformOption_Glue::PreTranslateMessage | 308-315 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_Glue::EnableWindowByAuthorizeset | 317-328 | 权限显隐全部子控件 |

**DlgPlatformOption_MultiEx.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_MultiEx::CDlgPlatformOption_MultiEx | 13-19 | 构造：成员缺省值 |
| CDlgPlatformOption_MultiEx::~CDlgPlatformOption_MultiEx | 21-23 | 析构(空) |
| CDlgPlatformOption_MultiEx::DoDataExchange | 25-31 | DDX 控件↔成员 |
| CDlgPlatformOption_MultiEx::EnableWindowByAuthorizeset | 39-49 | 权限显隐全部子控件 |
| CDlgPlatformOption_MultiEx::PreTranslateMessage | 51-58 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_MultiEx::OnInitDialog | 61-69 | UpdateDialogLanguage |
| CDlgPlatformOption_MultiEx::UpdateDialogLanguage | 71-75 | g_vsLanguage.LoadWindowRes 多语言 |

**DlgPlatformOption_Offset.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_Offset::CDlgPlatformOption_Offset | 13-29 | 构造：成员缺省值 |
| CDlgPlatformOption_Offset::~CDlgPlatformOption_Offset | 31-34 | 析构(空) |
| CDlgPlatformOption_Offset::DoDataExchange | 36-48 | DDX 控件↔成员 |
| CDlgPlatformOption_Offset::OnEnSetfocusEditOffsetMaxX | 70-96 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Offset::OnEnKillfocusEditOffsetMaxX | 98-115 | 正数校验 %f |
| CDlgPlatformOption_Offset::OnEnSetfocusEditOffsetMaxY | 117-143 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Offset::OnEnKillfocusEditOffsetMaxY | 145-162 | 带符号校验 %f(与 X 不一致) |
| CDlgPlatformOption_Offset::OnEnSetfocusEditOffsetMaxD | 164-190 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Offset::OnEnKillfocusEditOffsetMaxD | 192-209 | 带符号校验 %f |
| CDlgPlatformOption_Offset::OnBnClickedBtnSetOffsetPicture | 211-237 | 选 BMP 拷入平台目录并显示缩略图 |
| CDlgPlatformOption_Offset::ShowOffsetthumbnail | 239-256 | LoadImage 缩放到控件显示 |
| CDlgPlatformOption_Offset::GetAndCheckOffsetPicturePath | 258-287 | exe目录+m_strPlatformDetailSavePath 是否为目录 |
| CDlgPlatformOption_Offset::IsStringPositiveNumerical | 289-311 | 正数串校验(首位仅+) |
| CDlgPlatformOption_Offset::IsStringNumerical | 313-335 | 数字串校验(首位可±) |
| CDlgPlatformOption_Offset::EnableWindowByAuthorizeset | 337-347 | 权限显隐全部子控件 |
| CDlgPlatformOption_Offset::PreTranslateMessage | 349-356 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_Offset::UpdateDialogLanguage | 358-417 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgPlatformOption_Offset::OnInitDialog | 420-428 | UpdateDialogLanguage |
| CDlgPlatformOption_Offset::OnEnKillfocusEditXmaxversusoffset | 431-434 | （注释掉的空实现） |
| CDlgPlatformOption_Offset::OnEnSetfocusEditXmaxversusoffset | 437-440 | （注释掉的空实现） |
| CDlgPlatformOption_Offset::OnEnKillfocusEditYmaxversusoffset | 443-446 | （注释掉的空实现） |
| CDlgPlatformOption_Offset::OnEnSetfocusEditYmaxversusoffset | 449-452 | （注释掉的空实现） |
| CDlgPlatformOption_Offset::OnEnKillfocusEditDmaxversusoffset | 455-458 | （注释掉的空实现） |
| CDlgPlatformOption_Offset::OnEnSetfocusEditDmaxversusoffset | 461-464 | （注释掉的空实现） |
| CDlgPlatformOption_Offset::OnEnKillfocusEditXmaxversusoffset | 466-483 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Offset::OnEnSetfocusEditXmaxversusoffset | 486-512 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Offset::OnEnKillfocusEditYmaxversusoffset | 515-532 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Offset::OnEnSetfocusEditYmaxversusoffset | 535-561 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Offset::OnEnKillfocusEditDmaxversusoffset | 564-581 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Offset::OnEnSetfocusEditDmaxversusoffset | 584-610 | SetFocus：软键盘→KillFocus |

**DlgPlatformOption_Pick.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_Pick::CDlgPlatformOption_Pick | 13-24 | 构造：成员缺省值 |
| CDlgPlatformOption_Pick::~CDlgPlatformOption_Pick | 26-28 | 析构(空) |
| CDlgPlatformOption_Pick::DoDataExchange | 30-42 | DDX 控件↔成员 |
| CDlgPlatformOption_Pick::OnEnSetfocusEditRepickOffsetMaxX | 54-80 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Pick::OnEnKillfocusEditRepickOffsetMaxX | 82-99 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Pick::OnEnSetfocusEditRepickOffsetMaxY | 101-127 | SetFocus：软键盘→KillFocus |
| CDlgPlatformOption_Pick::OnEnKillfocusEditRepickOffsetMaxY | 129-146 | KillFocus：校验/格式化 |
| CDlgPlatformOption_Pick::IsStringNumerical | 149-171 | 数字串校验(首位可±) |
| CDlgPlatformOption_Pick::EnableWindowByAuthorizeset | 173-183 | 权限显隐全部子控件 |
| CDlgPlatformOption_Pick::PreTranslateMessage | 185-192 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_Pick::OnInitDialog | 195-203 | UpdateDialogLanguage |
| CDlgPlatformOption_Pick::UpdateDialogLanguage | 205-266 | g_vsLanguage.LoadWindowRes 多语言 |

**DlgPlatformOption_SnapSet.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOption_SnapSet::CDlgPlatformOption_SnapSet | 13-35 | 构造：成员缺省值 |
| CDlgPlatformOption_SnapSet::~CDlgPlatformOption_SnapSet | 37-39 | 析构(空) |
| CDlgPlatformOption_SnapSet::DoDataExchange | 41-76 | DDX 控件↔成员 |
| CDlgPlatformOption_SnapSet::OnSetfocusEditSearchtime | 86-113 | 整数键盘输入重定位次数 |
| CDlgPlatformOption_SnapSet::OnKillfocusEditSearchtime | 115-126 | 重定位次数钳位 [1,10] |
| CDlgPlatformOption_SnapSet::EnableWindowByAuthorizeset | 128-138 | 权限显隐全部子控件 |
| CDlgPlatformOption_SnapSet::PreTranslateMessage | 140-147 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOption_SnapSet::OnInitDialog | 150-158 | UpdateDialogLanguage |
| CDlgPlatformOption_SnapSet::UpdateDialogLanguage | 160-220 | g_vsLanguage.LoadWindowRes 多语言 |

**DlgPlatformOptionParamEx.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOptionParamEx::CDlgPlatformOptionParamEx | 20-25 | 构造(子页指针未置 NULL) |
| CDlgPlatformOptionParamEx::~CDlgPlatformOptionParamEx | 27-87 | delete 9 个子页与布局 |
| CDlgPlatformOptionParamEx::DoDataExchange | 89-94 | DDX 控件↔成员 |
| CDlgPlatformOptionParamEx::OnInitDialog | 114-124 | InitDlgItem→语言→UpdateDlgData(FALSE) |
| CDlgPlatformOptionParamEx::InitDlgItem | 126-257 | 创建 9 个子页(同一矩形叠放) |
| CDlgPlatformOptionParamEx::InitBtnLayout | 259-278 | 9 个功能单选按钮右对齐水平布局(80×25) |
| CDlgPlatformOptionParamEx::PreTranslateMessage | 280-288 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOptionParamEx::UpdateDialogLanguage | 290-350 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgPlatformOptionParamEx::UpdateDlgData | 352-800 | 权限→单选显隐；TRUE 子页→CPlatformOptionInfo；FALSE 反向 |
| CDlgPlatformOptionParamEx::OnTcnSelchangeTabPlatformOption | 802-807 | →UpdateDlgItem |
| CDlgPlatformOptionParamEx::UpdateDlgItem | 809-934 | 按 m_nRadioParam 显示 0..8 子页之一 |
| CDlgPlatformOptionParamEx::GetDlgSearchToolData | 936-939 | getter |
| CDlgPlatformOptionParamEx::SetDlgSearchToolData | 941-944 | setter |
| CDlgPlatformOptionParamEx::GetAlignerTypeInfo | 946-949 | getter |
| CDlgPlatformOptionParamEx::SetAlignerTypeInfo | 951-954 | setter |
| CDlgPlatformOptionParamEx::GetPlatformOptionInfo | 956-959 | getter |
| CDlgPlatformOptionParamEx::DestroyWindow | 961-1019 | 先删子页再销毁 |
| CDlgPlatformOptionParamEx::OnBnClickedRadioParam | 1021-1037 | 功能单选切换+日志(标签错写"拾取位置角度") |
| CDlgPlatformOptionParamEx::UpDateRadioShow | 1039-1053 | 按 m_vbFunctionShow 显隐单选并计数 |
| CDlgPlatformOptionParamEx::SetVisionASMRefChild | 1055-1066 | 把视觉对象下发给定位工具页/补偿页 |

**DlgPlatformOptionSearchToolList.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPlatformOptionSearchToolList::CDlgPlatformOptionSearchToolList | 13-20 | 构造：成员缺省值 |
| CDlgPlatformOptionSearchToolList::~CDlgPlatformOptionSearchToolList | 22-24 | 析构(空) |
| CDlgPlatformOptionSearchToolList::DoDataExchange | 26-33 | DDX 控件↔成员 |
| CDlgPlatformOptionSearchToolList::OnBnClickedButtonResetSearchTool | 50-194 | "恢复默认设置"：只勾默认定位工具集合 |
| CDlgPlatformOptionSearchToolList::OnBnClickedCheckSelectAll | 197-224 | "全选"(取消勾选不做任何事) |
| CDlgPlatformOptionSearchToolList::IsAllSearchToolSelected | 226-239 | 临时表是否全选 |
| CDlgPlatformOptionSearchToolList::GetDlgSearchToolData | 241-244 | getter |
| CDlgPlatformOptionSearchToolList::SetDlgSearchToolData | 246-249 | setter |
| CDlgPlatformOptionSearchToolList::GetAlignerTypeInfo | 251-254 | getter |
| CDlgPlatformOptionSearchToolList::SetAlignerTypeInfo | 256-259 | setter |
| CDlgPlatformOptionSearchToolList::OnInitDialog | 261-387 | 建两个复选列表：定位工具 / 对位方式(按位置数选 NvsN) |
| CDlgPlatformOptionSearchToolList::PreTranslateMessage | 390-397 | 吞 Alt+F4/Esc/Enter |
| CDlgPlatformOptionSearchToolList::UpdateDlgSearchToolDataState | 400-415 | 工具勾选状态→列表 |
| CDlgPlatformOptionSearchToolList::UpdateAlignerTypeInfoState | 417-475 | 对位方式勾选状态→列表 |
| CDlgPlatformOptionSearchToolList::UpdateDlgData | 477-623 | TRUE 临时表→正式表；FALSE 正式表→临时表 |
| CDlgPlatformOptionSearchToolList::EnableWindowByAuthorizeset | 625-635 | 权限显隐全部子控件 |
| CDlgPlatformOptionSearchToolList::OnNMClickSearchToolList | 637-719 | 点复选框切换工具，至少保留 1 个 |
| CDlgPlatformOptionSearchToolList::OnNMClickListAlignerType | 722-935 | 点复选框切换对位方式，至少保留 1 个 |
| CDlgPlatformOptionSearchToolList::UpdateDialogLanguage | 938-997 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgPlatformOptionSearchToolList::OnBnClickedRadioLevel | 999-1016 | 搜索速度等级单选+日志(标签错写) |

**DlgPosSelect.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPosSelect::CDlgPosSelect | 13-18 | 构造：成员缺省值 |
| CDlgPosSelect::~CDlgPosSelect | 20-22 | 析构(空) |
| CDlgPosSelect::DoDataExchange | 24-28 | DDX 控件↔成员 |
| CDlgPosSelect::OnInitDialog | 39-66 | 最多 4 个单选，文字"位置%d"(下标+1)，多余隐藏 |
| CDlgPosSelect::OnBnClickedOk | 69-76 | UpdateData 后关闭 |
| CDlgPosSelect::UpdateDialogLanguage | 78-81 | g_vsLanguage.LoadWindowRes 多语言 |

**DlgProductShutter.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgProductShutter::CDlgProductShutter | 15-25 | 构造：父指针强转 CDlgSearch* |
| CDlgProductShutter::~CDlgProductShutter | 27-29 | 析构(空) |
| CDlgProductShutter::DoDataExchange | 31-40 | DDX 控件↔成员 |
| CDlgProductShutter::OnInitDialog | 55-174 | 读相机曝光/增益/ROI Gamma 范围，按产品或环境值设滑块 |
| CDlgProductShutter::UpdateDialogLanguage | 177-180 | g_vsLanguage.LoadWindowRes 多语言 |
| CDlgProductShutter::OnHScroll | 182-258 | 滑块→即时下发曝光/增益/Gamma 到相机+日志 |
| CDlgProductShutter::OnBnClickedBtnReset | 261-293 | "重置"：全部恢复环境(系统)值并下发 |
| CDlgProductShutter::OnBnClickedCheckShutterEnableSet | 296-319 | 取消勾选→恢复环境曝光并下发 |
| CDlgProductShutter::OnBnClickedCheckGainEnableSet | 322-340 | 取消勾选→恢复环境增益 |
| CDlgProductShutter::OnBnClickedCheckGammaEnableSet | 343-364 | 取消勾选→恢复环境 Gamma |

**DlgSysLayoutParamSetting.cpp**

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgSysLayoutParamSetting::CDlgSysLayoutParamSetting | 14-25 | 构造：成员缺省值 |
| CDlgSysLayoutParamSetting::~CDlgSysLayoutParamSetting | 27-37 | 删 8 个布局预览 |
| CDlgSysLayoutParamSetting::DoDataExchange | 39-45 | DDX 控件↔成员 |
| CDlgSysLayoutParamSetting::OnBnClickedOk | 59-63 | OnOK |
| CDlgSysLayoutParamSetting::OnBnClickedCancel | 66-70 | OnCancel |
| CDlgSysLayoutParamSetting::OnInitDialog | 73-84 | 语言→建布局预览→UpdateDlgData(FALSE) |
| CDlgSysLayoutParamSetting::PreTranslateMessage | 87-96 | 吞 Alt+F4/Esc/Enter/空格 |
| CDlgSysLayoutParamSetting::SetPlatformLayoutInfo | 99-102 | setter |
| CDlgSysLayoutParamSetting::SetVisionASMRef | 104-107 | setter |
| CDlgSysLayoutParamSetting::GetPlatformLayoutInfo | 109-112 | getter |
| CDlgSysLayoutParamSetting::UpdateDlgData | 114-154 | TRUE 界面→CPlatformLayoutInfo；FALSE 反向+布局类型可用性 |
| CDlgSysLayoutParamSetting::IsStringPositiveNumerical | 157-179 | 正数串校验(首位仅+) |
| CDlgSysLayoutParamSetting::InitViewPosLayoutMode | 182-218 | 建 VIEW_LAYOUT_TYPE_NUM 个 CDlgViewPosLayoutMode 预览 |
| CDlgSysLayoutParamSetting::OnEnSetfocusEditVisionRunDlgWidth | 220-237 | 整数键盘 |
| CDlgSysLayoutParamSetting::OnEnKillfocusEditVisionRunDlgWidth | 240-257 | 正数校验后 %d(atoi) |
| CDlgSysLayoutParamSetting::UpdateDialogLanguage | 259-262 | g_vsLanguage.LoadWindowRes 多语言 |

## 工作原理

### 0. 三类界面与共性机制

**A. 产品级子页**（挂在 `CDlgSysKindAlignSettingEx` 的 Tab 下，DlgSysKindAlignSettingEx.cpp:361-376 创建）：焊接 `CCDlgWeldInfo`、折弯 `CDlgBendSetting`。数据落在 `CProductData::m_pAlignerParam->Get/SetWeldInfo()`、`Get/SetBendInfo()`，随产品(Job)XML 保存。统一五件套：
- `UpdateDlgData(TRUE)`：UpdateData→写**当前**产品（`pView->m_vpTotalProductData.at(平台)->GetCurProductIndex()`）；`(FALSE)`：读当前产品显示。产品数为 0 时就地 `new CProductData(platformInfo)`、`AddItem`、`SetCurProductIndex(0)`、`SetProductIndex(0,0,0)` 并立即 `SaveTotalProductDataInfo(FALSE)` + `SaveProductDataInfo(idx)` 落盘（CDlgWeldInfo.cpp:711-725；DLGBendSetting.cpp:1394-1408）。
- `SavePrevProduct()`：按 `pView->m_nPrevPlatformIdx/m_nPrevProductIdx` 写"切换前"的产品（CDlgWeldInfo.cpp:517-554）。
- `IsProductChanged()`：逐字段 `!=` 比较（double 也精确比较）。
- `GetDlgTempData(product)`：写入调用方给的临时产品。
- 显隐：`vsConfig->GetCheckedByItem(eProductAuthorize_WeldSet / _BendSet, …)` 得 (bShow,bEnable)，再与平台选项 `optionInfo.m_bShowFWEL / m_bShowBend` 相与（CDlgWeldInfo.cpp:755-764；DLGBendSetting.cpp:1468-1477）。

**B. 平台选项容器** `CDlgPlatformOptionParamEx`（挂在 `CDlgSysEnvironSetting`，DlgSysEnvironSetting.cpp:682-692 创建；切平台 1529-1547；确定 1764-1767）。9 个子页叠放在同一矩形，用 9 个单选切换；全部字段汇总进 `CPlatformOptionInfo`，由 `vcBaseVisionAlign::SaveVisionASMConfig()` 写平台 VSConfig XML（vsBaseVisionAlign.cpp:4636-6746）。

**C. 工具弹窗**：点胶路径规划（+路径类型、其他参数）、产品曝光、位置选择、平台布局预览、视图布局参数。

**编辑框通用状态机**（几乎每个数值框都一样）：
1. `SetFocus`：若启用系统软键盘 → `m_bKillFocusEnabled=FALSE` → 向父窗 `PostMessage(WM_SETFOCUS)` 抢走焦点 → 弹软键盘（`ShowNumeralDotKeyBoard`=无符号小数，`ShowNumeralDotSymbolKeyBoard`=带符号小数，`ShowNumeralKeyBoard`=整数，`ShowStandardKeyBoard`=文本）→ 回填 → 值变化写操作日志 → `m_bKillFocusEnabled=TRUE` → **手动调用** 对应 KillFocus。
2. `KillFocus`（仅当 m_bKillFocusEnabled）：校验失败 → 回填成员里的上一次合法值；成功 → `Format` 后回填并更新成员。产品页用 `"%.6f"`，平台选项页用 `"%f"`（同为 6 位小数），宽度类用 `"%d"`。
3. 校验函数：`IsStringNumerical` = 非空、每个字符 ∈ `[0-9.]`，仅首字符允许 `+`/`-`；`IsStringPositiveNumerical` = 同上但首字符只许 `+`。不检查小数点个数，`"1.2.3"`、`"+"`、`"."` 都算合法，随后 `atof` 取前缀（得 1.2 / 0 / 0）。
4. `EnableWindowByAuthorizeset(bShow,bEnable)`：遍历全部子控件统一 Enable/Show。
5. `PreTranslateMessage`：吞掉 Alt+F4、Esc、Enter（布局参数页另吞空格）。
6. 操作日志：`g_opLogFile.SaveLogText(str, level)`，格式多为 `修改[字段]由%s到%s`。

### 1. 焊接参数页 CCDlgWeldInfo（FSOL 焊接对位用）

| 控件(中文标题) | 成员 | CWeldInfo 字段 | 产品 XML 键（WeldInfo 下） | 缺省/校验 |
|---|---|---|---|---|
| IDC_CHECK_ENABLE_WELD 焊接机参数设置 | m_bEnableWeld | m_bEnableWeld | EnableWeld | ctor 未初始化 |
| EDIT_WELD_MOVEMENT_RATIO_X/Y/D 运动量系数 X/Y/D | m_strWeldMovementRatioX/Y/D | m_WeldMovementRatio=(X,Y,D) | MovementRatioX/Y/D | "1.000000"，正数校验，%.6f |
| EDIT_WELD_AMMEND_MOVEMENT_RATIO_X/Y X/Y 轴补偿系数 | m_strWeldAmmendMoveRatioX/Y | m_WeldAmmendMovementRatio=(X,Y,0) | AmmendRatioX/Y | "1.000000"，正数校验 |
| 单选 目标多次/一次/零次定位 | m_nWeldTargetSearchTimes | 0/1/2 | WeldTargetSearchTimes | 0 |
| 单选 (X、Y)以对象/以目标/无基准 | m_nWeldSearchBench | 0/1/2 | WeldSearchBench | 0 |
| 单选 角度以对象/以目标/无基准 | m_nWeldAngleBench | 0/1/2 | WeldAngleBench | 0 |

（XML 键见 vsBaseVisionAlign.cpp:25903-25913。）运行期消费者是 `vcXYDVisionAlign::OnlineAlignExFSOL`（vsXYDVisionAlign.cpp:51595 起）：51773-51775 读三个单选；51961-51966 **只要三个运动量系数中任一 ≠ 1.0（精确比较）** 就改用 `GetAdjustAlignPlatformMovementResults(rx,ry,rd)` 缩放平台运动量；52123-52128 把对位基准偏移 `cpAlignBenchOffset.X/Y` 分别乘补偿系数 X/Y，角度不乘。界面的单选/复选处理函数只写日志，不做逻辑。

### 2. 折弯参数页 CDlgBendSetting

| 控件(中文标题) | 成员 → CBendInfo 字段 | 产品 XML 键（BendInfo/AlignBendInfo 下） | 说明 |
|---|---|---|---|
| CHECK_BEND_INSPECT 折弯参数 | m_bBendAlignInspect | EnableBendInspect | 总开关 |
| 单选 平台检测(0)/图像检测(1) | m_bBendType（BOOL 当 int） | BendType | |
| EDIT_BEND_PIXEL_SIZE 像素当量 | m_dBendImageRadio | BendImageRadio | 图像检测用；无符号软键盘，但校验允许负 |
| CHECK_BEND_DISTANCE_OFFSET 距离补偿；目标/对象距离补偿 | m_bBendDisOffset, m_dBendTargetDisOffset, m_dBendObjectDisOffset | BendDisOffset, BendTargetDisOffset, BendObjectDisOffset | 带符号 |
| CHECK_BEND_RESULT_OFFSET 结果修正；左/右侧修正 X、Y | m_bBendResultOffset, m_scBendLeftDisOffset, m_scBendRightDisOffset | BendResultOffset, BendLeft/RightDisOffsetX/Y | |
| CHECK_BEND_THRE_OFFSET 阈值修正 X、Y | m_bBendThreOffset, m_scBendStanderThre | BendThreOffset, BendStanderThreX/Y | |
| CHECK_BEND_PRESS_PARAMETER 折弯压合参数：压合阈值 Ymin/Ymax、报警阈值 Ymin/Ymax | m_bBendPressPara, m_dBendPressOKYmin/max, m_dBendPressNGYmin/max | BendPressPara, BendPressOK/NGYmin/Ymax | |
| CHECK_BEND_LOAD_THRE 来料管控 X、Y | m_bBendLoadThre, m_scBendLoadThre | BendLoadThre, BendLoadThreX/Y | |
| CHECK_BENDING_INS FCHB执行折弯检测 | m_bBendingInspect | BendingInspect | |
| CHECK_BENDING_PRODUCT_ID 产品ID读取 | m_bBendingProductID | BendingProductID | |
| CHECK_BEND_ALIGN_DMCODE 检测时使用二维码标定信息 / CHECK_BEND_INSPECT_DMCODE FCHB二维码标定信息检测 | m_bBendAlignDmCode / m_bBendInspectDmCode | BendAlignDmCode / BendInspectDmCode | 仅 m_bEnableMultiCalibExtension 时显示（DLGBendSetting.cpp:193-202） |
| 单选 对位精度管控(0)/折弯阈值管控(1)/对位精度-折弯阈值管控(2) | m_nPrecisionJudgeMode | BendPrecisionJudeMode（原拼写） | XML 缺失时载入为 2（vsBaseVisionAlign.cpp:22501-22509） |
| CHECK_BEND_MAXMOVE_LIMIT 防拉扯管控；X/Y/D | m_bEnableAxisMoveLimit, m_dBendMaxMoveX/Y/D | EnableAxisMoveLimit, MaxMoveX/Y/D | 20251015 新增，带符号 |

（XML 键见 vsBaseVisionAlign.cpp:25925-25972。）所有编辑框缺省 "0.000000"、`%.6f`；像素当量用无符号键盘，其余用带符号键盘；本页无日志。

### 3. 平台选项容器 CDlgPlatformOptionParamEx

**子页、单选与权限**（UpdateDlgData 352-440；UpdateDlgItem 809-934）：

| m_nRadioParam | 单选 | 子页 | 显示条件 |
|---|---|---|---|
| 0 | IDC_RADIO_SEARCHTOOL 定位工具设置 | CDlgPlatformOptionSearchToolList | ePlatformOptionAuthorize_SearchTool |
| 1 | IDC_RADIO_OFFSET 补偿设置 | CDlgPlatformOption_Offset | _OffSet |
| 2 | IDC_RADIO_ALIGN_PLAT 对位设置 | CDlgPlatformOption_Align_Set | _AlignOption |
| 3 | IDC_RADIO_CALIBRATE 标定关联设置 | CDlgPlatformOption_Calibrate | _CalibrationSet |
| 4 | IDC_RADIO_SNAP 拍照设置 | CDlgPlatformOption_SnapSet | _SnapSet |
| 5 | IDC_RADIO_PICK 拾取设置 | CDlgPlatformOption_Pick | _PickSet && platformInfo.m_bPlatformPick |
| 6 | IDC_RADIO_COMM 平台通信设置 | CDlgPlatformOption_Comm | _PlatformComm |
| 7 | IDC_RADIO_GLUE 点胶设置 | CDlgPlatformOption_Glue | _Glue && m_bPlatformGlue |
| 8 | IDC_RADIO_MULTIEX 扩展设置 | CDlgPlatformOption_MultiEx | _MultiEx && m_bEnableMultiCalibExtension |

当前单选被隐藏时自动跳到第一个可见项（426-439）；单选控件 ID 以 `IDC_RADIO_SEARCHTOOL + i` 计算（要求资源 ID 连续）。`UpdateDlgData(TRUE)`（442-599）逐页 `UpdateData(TRUE)` 后把成员抄进 `m_platformOptionInfo`，字符串一律 `atof`；`(FALSE)`（600-797）反向，数值一律 `Format("%f")`。下拉索引直接当枚举/BOOL 用：`m_bTarObjCamSepNoAxisCalib = 映射方式下拉索引`（0 平台映射 / 1 像素映射）、`m_bTargetUseFixedVirtualCoordinates = 下拉索引`（0 默认 / 1 目标虚拟坐标系）、`m_eTarAutoCalibAlignMode = (TargetAutoCalibAlignMode)下拉索引`（0 默认 / 1 ON_OBJECT / 2 TO_TARGET）（521-523，711-713）。

**平台选项字段 ↔ 控件 ↔ VSConfig XML 键**（键名取自 vsBaseVisionAlign.cpp:5880-6712；"—"=本分片界面不可改）：

| 子页 | 控件中文标题 | CPlatformOptionInfo 字段 | XML 键 | 单位/取值 |
|---|---|---|---|---|
| 补偿 | 补偿最大值 X/Y/θ | m_dOffsetMaxX/Y/D | OffsetMaxX/Y/D | mm/mm/° |
| 补偿 | 相对补偿最大值 X/Y/θ | m_dVersusOffsetMaxX/Y/D | VersusOffsetMaxX/Y/D | 正数 |
| 补偿 | 显示补偿备注 / 修改补偿备注 | m_OffsetShowParam.m_bShowOffsetTips / m_bSetOffsetTip | ShowOffsetTips / SetOffsetTip | |
| 补偿 | 设置补偿示意图 | m_strOffsetPicturePath（仅文件名） | OffsetPicturePath | BMP 拷到 exe目录+m_strPlatformDetailSavePath |
| 对位 | 最大移动量 上限 X/Y/θ | m_dAxisMoveMaxX/Y/D | AxisMoveMaxX/Y/D | 须 > 下限 |
| 对位 | 最大移动量 下限 X/Y/θ | m_dAxisMoveMaxX/Y/D_LowerLimit | AxisMoveMaxX/Y/DLowerLimit | 须 < 上限，可负 |
| 对位 | 启用1次对位 | m_bAlignOneTime | AlignOneTime | |
| 对位 | 启用多标记点模式 | m_bEnableMultiMarkMode | EnableMultiMarkMode | 手表贴合 |
| 对位 | 启用拍照指令对位功能 | m_bEnableAlignAfterSearch | EnableAlignAfterSearch | FOBC/FOBJ/FTGC/FTGT 拍照后直接对位 |
| 对位 | 启用对位一次发送多个对位结果 | m_bSendMulAlignResult | SendMulAlignResult | |
| 对位 | 启用对象目标虚拟点模式 | m_bEnableTargetAndObjectPositionVirtualMode | EnableTargetAndObjectPositionVirtualMode | |
| 对位 | 启用多目标对位模式 | m_bEnableMutiTarget | EnableMutiTarget | |
| 对位 | 启用焊接 / 启用折弯 / 启用八字对位 | m_bShowFWEL / m_bShowBend / m_bShowEightShapeAlign | ShowFWEL / ShowBend / ShowEightShapeAlign | 控制产品页显隐 |
| 对位 | 启用XY+D平台多位置拍照 / 目标角度多次对位 | m_bObjMulSearchPosXYPD / m_bTargetAngleMulAlignerXYPD | ObjMulSearchPosXYPD / TargetAngleMulAlignerXYPD | |
| 对位 | 对象目标位于不同控制器：不交换(0)/交换目标平台坐标(1)/交换目标图像坐标(2) | m_nTarInfoCommModeInDiffPC | TargetInfoCommunicationModeInDifferentPC | 与 PLC 交换目标信息方式 |
| 对位 | 启用分区域补偿 | m_bEnableAlignOffsetMarkByAera | EnableAlignOffsetMarkByAera | |
| 对位 | 启用虚拟对象模板 / 检测模板 | m_bShowVirtualObjectTemplate / m_bShowInspectTemplate | ShowVirtualObjectTemplate / ShowInspectTemplate | |
| 对位 | 启用贴合轴注册功能 | m_bEnablePlatformFit | EnablePlatformFit | |
| 对位 | 启用拾取按照上料对位 | m_bAlignAccordingToPickEnable | AlignAccordingToPickEnable | |
| 对位 | 启用一次对位精度判定 | m_bOneAlignPrecision | OneAlignPrecision | |
| 对位 | 启用实时在线补偿 | m_bEnableOnlineOffset | EnableOnlineOffset | |
| 对位 | 对位回复判定标志 下拉{2,3} | m_nOneAlignPrecisionRePlcSymbol | RePlcSymbol | 缺省 2，**协议相关**（见 §8） |
| 对位 | 拍照回复判定标志 下拉{0,1} | m_nFTOCRePlcSymbol | RePlcSymbolFTOC | 缺省 0，**协议相关** |
| 对位 | 启用CIM数据上传 | m_bEnableCimDataSend | EnableCimDataSend | 不受权限显隐（861-875） |
| 对位 | FVAL对象位置实时拍照 | m_bFVALOnlineGrab | FVALOnlineGrab | |
| 对位 | 折弯->检测坐标传递；写入(0)/读取(1) | m_bBendDataTransmit / m_nTransmitMode | BendDataTransmit / TransmitMode | |
| 对位 | —（UVWR X1/X2/Y1/Y2 上下限、判定模式，DDX 已注释） | m_dAxisMoveMaxX1… / m_nMoveLimitJudgeMode | AxisMoveMaxX1… / MoveLimitJudgeMode | 仍原样往返保存 |
| 标定 | 主界面标定结果显示 | m_bShowCalibInfo | ShowCalibInfo | |
| 标定 | 自动复制标定关联结果 | m_bAutoCopyCalibData | AutoCopyCalibData | |
| 标定 | 标定发送上一次位置的相对量 | m_bCalibSendRelativePos | CalibSendRelativePos | 相对当前位置 |
| 标定 | 设置标定轴方向反置（弹窗） | m_bCalibrateChangeX/Y/DDirection | CalibrateChangeX/Y/DDirection | |
| 标定 | 映射方式 / 映射计算 / 目标虚拟坐标 下拉 | 见上 | TarObjCamSepNoAxisCalib / TargetAutoCalibAlignMode / TargetUseFixedVirtualCoordinates | 仅目标对象分离相机时可用 |
| 标定 | 启用对象尺寸验证标定 / 目标尺寸验证关联 / 目标固定对位验证标定 | m_bEnableCalibrateCheckBySize / m_bEnableRelevanceCheckBySize / m_bEnableCalibrateCheckByFixedTargetAligner | 同名键 | |
| 标定 | 启用移动轴拍照验证标定；平台 X/Y 移动(mm)、θ 移动(°) | m_bEnableCalibrateCheckByAxisMoveOption, m_dCalibrateCheckAxisMoveRangeX/Y/D | EnableCalibrateCheckByAxisMoveOption, CalibrateCheckAxisMoveRangeX/Y/D | 界面缺省 0.2，正数 |
| 标定 | 同时标定多个位置 | （**未接线**） | EnableAllPosCalibrate | 见缺陷 |
| 拍照 | 每次对位时都查询平台当前位置 | m_bAskStagePosEachMove | AskStagePosEachMove | |
| 拍照 | 目标/对象拍照的平台位置一致 | m_bTargetPosSame / m_bObjectPosSame | TargetPosSame / ObjectPosSame | |
| 拍照 | 启用拍照时记录相机固定点 | m_bRecordCamFixMarkPos | RecordCamFixMarkPos | |
| 拍照 | 启用定位时切换曝光 | m_bEnableSearchShutter | EnableSearchShutter | 产品级曝光（§6） |
| 拍照 | 启用定位失败后重新定位次数 + 次数 | m_bSearchTimes, m_nSearchTimes | EnableSearchTimes, SearchTimes | 整数，钳位 [1,10] |
| 拍照 | 目标/对象定位失败后手动选取Mark；显示…手动选择Mark按钮 | m_bManualAfTar/ObjSearchFail, …ShowButton | ManualAfTar/ObjSearchFail, ManualAfTar/ObjSearchFailShowButton | |
| 拍照 | 保持对位位置 | m_bSaveAlignPos | SaveAlignPos | 点胶路径规划搜索时被临时强制 TRUE |
| 拍照 | 是否启用候补定位(候补指令可忽略) | m_bEnableSearchCindidate | EnableSearchCindidate | |
| 拍照 | 对位时执行对象/目标检查模式；以目标/对象为基准 | m_bExeObject/TargetCheckModeWhenAlign, m_bBenchTarget(缺省TRUE)/m_bBenchObject | ExeObject/TargetCheckModeWhenAlign, BenchTarget/BenchObject | 控件 ID 用 IDS_ 前缀 |
| 拍照 | 目标/对象/检测 手动选点自定义标题 + 标题1/2 | m_bTarget/Object/InspectTitle, m_str…Title1/2 | EnableTarget/Object/InspectTitle, …Title1/2 | |
| 拾取 | 最后一次拾取判定 | m_bLastPickSetting | LastPickSetting | |
| 拾取 | 拾取旋转中心位置修正 | m_bEnablePickPosUpdate | EnablePickPosUpdate | |
| 拾取 | 忽略拾取不起来的产品(pixel)；X/Y(pixel) | m_bOmitRePickObjectEnable, m_dRePickOffsetMaxX/Y | OmitRePickObjectEnable, RePickOffsetMaxX/Y | 像素，界面缺省 5；X、Y 偏差同时小于阈值即判为重复拾取（DlgSysPlatformOptionParam.h:116-117） |
| 拾取 | 相对拾取偏差量 / 拾取移动拍照 | m_bPickAlignRelativeOffset / m_bPickMoveSearchMark | PickAlignRelativeOffset / PickMoveSearchMark | |
| 拾取 | 启用料盘搭边检测 / 定位使用检测图像 | m_bEnableEdgeTray / m_bEnableInspectAndSearchUseSameImage | EnableEdgeTray / InspectAndSearchUseSameImage | |
| 通信 | 轴位置随指令参数一并读写 | m_bReadWriteAxisPosWithCmd | ReadWriteAxisPosWithCmd | **协议相关**（§8） |
| 通信 | 视觉通信链接状态(寄存器通信) | m_bVisionOnLineStatus | VisionOnLineStatus | |
| 通信 | 对位完成发送居中对位结果(寄存器通信) | m_bEnableAlignBenchCenter | EnableAlignBenchCenter | |
| 通信 | 定位失败后通知PLC弹出手动定位框(寄存器通信) | m_bSetVisionManualSearchToPLC | SetVisionManualSearchToPLC | |
| 点胶 | 点胶计算后进行对位计算 | m_bEnableAlignAfterCalcGluePath | EnableAlignAfterGluePath | |
| 点胶 | 点胶路径规划绝对轴限 X/Y 最小/最大(mm) | m_dGlueAxisMoveMin/MaxX/Y | GlueAxisMoveMin/MaxX/Y | 带符号，无 min<max 校验 |
| 扩展 | 启用对象产品扩展 / 目标产品扩展 / 对位扩展 | m_bObjectSearchExProduct / m_bTargetSearchExProduct / m_bAlignExProduct | ObjectSearchExProduct / TargetSearchExProduct / AlignExProduct | 界面缺省全 TRUE；**协议相关** |
| 定位工具 | 搜索速度等级 等级1(低速)/2(中速)/3(高速) | m_nSearchToolLevel 0/1/2 | SearchToolLevel | |
| 定位工具 | 定位工具复选列表 | DlgSearchToolInfo.m_mapDlgSearchToolInfo[*].second.second | SearchToolParam（逐项） | 至少保留 1 项 |
| 定位工具 | 对位方式复选列表 | AlignerTypeInfo.m_vAligner{2,3,4,5}Vs{…}TypeInfo[*].m_bOpenAligner | Aligner2Vs2TypeInfo… | 至少保留 1 项 |

只存在于 XML、本分片界面不可见的平台选项键：SearchWithDistanceInspect、SendInsDistanceInSearchResult、EnableDmCodeCalib、SaveCalibData、OmitRePickObjectEnable_MM、RePickOffsetMaxX/Y_MM、EnableFACOMultiAlign（DDX 被注释）、AlignFinishClearSnapStatus、EnableCommMultiCalibExtension、OffsetMaxX/Y/DLowerLimit、ViewShowInfo。其含义只能从未编译的 DlgSysPlatformOptionParam.h 推断：线距检测仅支持 FOBC/FOBJ/FTGC/FTGT/FGTW/FGTP/FCHB（72），`_MM` 版本是毫米单位的重复拾取阈值（115-119），面积检测子结果写 PLC 备用寄存器仅支持 FCHB 候补模板索引 >100（157），`m_bCalibSendAbsPos` 缺省 TRUE=标定发绝对轴坐标、FALSE=相对基准轴位置（246）。

**定位工具页细节**（CDlgPlatformOptionSearchToolList）：
- 列表行号 = `m_mapDlgSearchToolInfo` 的迭代序号；行文字 = `g_vsLanguage.GetString(值.second.first)`（字符串资源 ID）。界面改动先写临时表 `m_tmpDlgSearchToolInfo`，`UpdateDlgData(TRUE)` 再按序抄回正式表（477-545）。
- "恢复默认设置"（50-194）只勾选：QUICK、PATTERN、BASE_ROUGH、BASE_ROUGH_CORNER、BASE_ROUGH_RECT、BASE_ROUGH_SPECI_PICK、BASE_ROUGH_LINE、BASE_ROUGH_CIRCLE、BASE_ROUGH_GRAY_INSPECT、BASE_ROUGH_BLOB_INSPECT（IDS_CMB_*；CORNER/CIRCLE/FIXEDPOS/PATTERNCORNER/MPATTERN/MQUICK 等分支被注释，94-138）。
- 对位方式列表按位置数选型（328-373）：非目标对象分离且位置数 N，或分离且位置数 2N，则列出 NvsN（N=2..5）；都不满足显示"没有合适的对位方式"。
- 点击复选框（637-719、722-935）：用 `!GetCheck(nItem)` 作为新状态写临时表；若全部被取消，则把**点击前**第一个勾选项恢复为 TRUE 并弹框，随后 `UpdateDlgData(TRUE)` 立即提交（只有这种情况才立即提交）。

### 4. 点胶路径规划 CDlgGluePathPlan（+ CDlgGluePathTypeList、CDlgGlueOtherParamSet）

入口：主界面"点胶路径规划"按钮 `CDlgVisionRunAlignInfo`（DlgVisionRunAlignInfo.cpp:3190-3216）：`SetGluePathTool(m_vcAlnGluePath[0])` → `SetVisionAlignerRef(m_pVisionASM)` → DoModal。

**数据模型**：每个扩展序号 ex 一套 `CGluePathTool`（`pProduct->m_vcAlnGluePath[ex]`，含 `m_vpGluePathElement`、画布 `m_image`、`m_nImageSizeType`、Mark/平台坐标系）。元素 `CGluePathElement` 的数据 `CGluePathElementData`：`m_szPathType`（char 名称，用 strcpy 写，说明工程是 MBCS）、`m_nPathType`（eGlueGuiType_Point/LineSeg/CircularArc/OffsetStartPoint/OffsetEndPoint）、`m_nRotationAngle`（int）、三组起/中/终点：`m_vMark*`（"点胶示教点"=图纸/Mark 坐标系坐标）、`m_vPlatform*`（平台相对坐标，画布绘制用）、`m_vAxis*`（"点胶轴位置"=绝对轴坐标）、`m_nAxisSpeed`（mm/s）、`m_dPointOffsetDis`（mm）。偏移点是父路径的子元素，分"起点偏移点列表"和"终点偏移点列表"。

**画布**：下拉 7 档 `16*12, 32*24, 64*48, 128*96, 256*192, 512*384, 1024*768`，索引存 `m_nImageSizeType`。`UpdateProductSize`（2353-2387）解析 "W*H"（空串则 32×32）建全白 Gray8 图 → `CreatePlatformCoord()`、`CreateMarkCoord()` → 每个元素 `SetCoordOffset(W/2, H/2)`：平台坐标原点在画布中心，1 像素 = 1 个平台单位(mm)。

**操作时序**：
1. `SetVisionAlignerRef`（721-770）：保存并清空视觉对象各位置的显示、`SetMainWnd(this)` 接管消息；备份 nExNum 份（扩展开启时 `GetMultiCalibExtensionMaxNum()+1`，否则 1）的 `CGlueTeachInfo` 与 `CGluePathTool`，用于取消/关闭/示教失败时还原。
2. `OnInitDialog`（169-185）：若通信 0 未开则 `OpenComm(0)`；起线程 `ThreadReceiveData`（2204-2230），每 100 ms 看 `m_nEvent`：1→`SearchObjectPos(0)`，2→`SearchObjectPos(1)`。
3. "采集图像"（874）：前两个相机 `GrabPosCamera`/`FreezePosCamera` 切换，任一失败则把成功的回滚（794-872）。
4. "对象搜索1/2"：置 m_nEvent；`SearchObjectPos(n)`（891-978）临时令 `optInfo.m_bSaveAlignPos=TRUE`、`m_bAutoAlign=FALSE`，调 `SingleCameraAlignerObjectSearchExFOBJ(n, 0)`；成功则取 `GetObjectMarkImagePos()` 画 45° 十字（100×100），`SetGlueSearchMarkImagePos(n, 像素)`、`SetGlueSearchMarkAxisPos(n, GetObjectPlatformPos(n))`，`vbPosIndex[n]=true`；结束后两个开关复原。
5. "Mark坐标系计算"（2232-2249）：两位置都成功才提示成功，但**无论成败**都取 `GetObjectMarkPlatformPos()` 的位置 0/1 → `SetProductMarkPos(0/1)` → `CreateMarkCoord()`。
6. 插入/编辑路径 → 每次改动调 `ExecTeach(type, ex)`（2251-2280）：把列表元素深拷进 tool → `pProduct->m_vcAlnGluePath[ex]=tool` → `SetAlignParamGlueTeachInfo(pProduct)` → `ExecuteBenchMarkGlue(type, ex)`（vsBaseVisionAlign.cpp:53548，内部 `m_pAlignerTool->ExacuteGlueTeach`）。失败则回滚到第 1 步的备份。成功后 `UpdateGluePathData` 把三套坐标回填元素并刷新列表。
   - 示教类型：**0 = 已知轴坐标**（改列 6-8 / 偏移列 4）；**1 = 已知图纸 Mark 坐标**（改列 3-5 / 偏移列 3）；**2 = 已知平台坐标**（插入路径、改偏移距离、平行线间距）。
7. "保存退出"（2282-2324）：要求路径数 ≥1、当前产品存在、`m_vcAlnGluePath[ex].IsValid()`（否则"还未示教点胶针头!"）→ 写回元素与画布尺寸 → `SaveGluePathPlanInfo(idx)` → `SetAlignParamGlueTeachInfo`。"取消退出"/× 关闭：所有扩展序号还原备份（2327-2344、2787-2803）。
8. "路径备份/加载"：`SaveGluePathPlanInfo(idx, path, true)` / `LoadGluePathPlanInfo(idx, path, true)` 后 `InitPathData`。
9. 切换扩展序号（3109-3133）：先把当前列表存回 `m_vcAlnGluePath[旧序号]`，再载入新序号。

**示教表索引规则**（`UpdateGluePathData` 2396-2514）：设第 i 条路径有 S 个起点偏移点、E 个终点偏移点，前面各路径占用 k_i = Σ_{j<i} TeachMarkCount(j) 个条目。则起点偏移点 s 占 `k_i+3s+{0,1,2}`，终点偏移点 e 占 `k_i+3S+3e+{0,1,2}`，路径本身占 `k_i+3S+3E+{0,1,2}`（起/中/终）。每个条目同时提供 `GetGlueTeachPosOffset`→Mark 点、`GetGlueTeachPlatformRelCoordPos`→平台点、`GetGlueTeachPlatformAbsCoordPos`→轴点。示教信息点数为 0 时不同步。

**路径类型对话框**（CDlgGluePathTypeList，OnBnClickedOk 81-150）：单选 0 点 / 1 线段 / 2 圆弧 / 3 偏移点；"与选中路径平行"→角度关系 1，"垂直"→2（垂直覆盖平行）；"连接选中路径起点"→连接 1，"终点"→2（终点覆盖起点）；偏移点必须勾"起点偏移"或"终点偏移"之一（互斥），名称取偏移点类型下拉文字；线段的偏移距离取"线距"，线数 `m_nInputLineNum`（ctor 缺省 0）。资源提示："偏移正方向为路径方向顺时针旋转90度方向"。只有当前选中路径是线段时才允许选"偏移点"和"平行/垂直"。

**几何生成**（CreateElementPathData 1321-1635 / CreateOffsetPointData 1638-1767；记 P_s、P_m、P_e 为父路径平台起/中/终点，u = (P_e−P_s)/|P_e−P_s|，d = 偏移距离）：
- 新点：三点都 = (1,1)。新线段（无关系）：(1,1)、(10,1)、(19,1)。新圆弧（不连接）：(1,1)、(10,10)、(19,1)。名称缺省"点/直线/圆弧/起始偏移点/终点偏移点"。
- 起点偏移点：以 P_s 为圆心、|d| 为半径的圆与直线 P_sP_e 求交（`sfInterSectLineCircle`），按"离 P_e 远者 / 近者"选取，化简后 **Q = P_s − d·u**（d>0 在起点外延，d<0 向内缩）；交点不足 2 个（如 d=0）时 Q=P_s。三点都设为 Q。
- 终点偏移点：**Q = P_e + d·u**（d>0 外延），退化时 Q=P_e。
- 平行线（角度关系 1）：θ = 父线段方向角（度），对 i=1..N：每个点 + polar(d·i, θ+90°)；速度、名称照抄父路径；父路径的所有偏移点也按同样位移复制一份。画布是图像坐标（y 向下），θ+90° 在屏幕上即顺时针 90°，与资源提示一致。
- 平行间距读取（GetParallelLinesDis 2822-2869）：只看第 0、1 条路径；方向角差 > 0.001 rad 判为不平行；d = 两线段最短距离（`sfDistanceSegment2Segment`）；若 `start0 + polar(d, θ+90°)` 离 start1 比 `start0 + polar(d, θ−90°)` 更远则 d 取负（θ 取第 1 条的角度）。
- 平行间距重设（ResetParallelLinesDis 2872-2914）：Δ = d_new − d_old，|Δ| < 1e-4 忽略；第 i 条（i≥1）路径及其偏移点整体平移 polar(Δ·i, θ+90°)（假设等距平行线组）。
- 其他参数统一修改（OnBnClickedBtnOtherParamSet 3032-3106）：要求路径 ≥2；速度缺省 50 mm/s；偏移点按名称在所有路径中找第一个同名起/终偏移点、距离变了就重算位置；间距或偏移距离变了才 `ExecTeach(2)`；速度只改数据不示教。
- 列表编辑（OnNMDblclk… 1960-2031 / OnEnKillfocusEditListItem 2034-2063）：列 0 不可编辑；改完 → `UpdateElementFromList` → 按列示教 → 再把当前路径每个偏移点按"列 5 距离"重算并 `ExecTeach(2)`。偏移列表（2701-2742）把 Mark/轴的中、终点都设成起点；改列 5 时用 `CreateElementPathData(类型, 名称, 0, 0, d, 0)` 以当前选中路径为父重算位置。

### 5. 产品曝光 / 增益 / Gamma（CDlgProductShutter）

由定位工具设置界面打开（DlgSearch.cpp:1681-1705）：传入环境(系统)值 `m_dEnvironmentShutter`、产品值、启用标志。
- 曝光滑块：范围 [⌈min/0.01⌉, ⌊max/0.01⌋]，位置 `(int)((v+0.005)/0.01)`，值 = pos×0.01 ms，显示 `%.2fms`；增益同理（0.01 dB，`%.2fdb`）；Gamma 固定范围 0..10、步长 0.1，位置 `(int)((g+0.05)/0.1)`，仅当 ROI `m_bGammaCorrectionEnable` 时显示（OnInitDialog 55-174）。
- 初值：对应启用复选为真取产品值，否则取环境值。
- 拖动即生效（OnHScroll 182-258）：`SetPosCameraShutter`+`UpdatePosCameraShutter`、`SetPosCameraGain`+`UpdatePosCameraGain`、`SetPosCameraGamma`；变化写日志（曝光 level 6，增益/Gamma level 3）。
- "重置"与取消勾选：把相机恢复为环境值。调用方 OK 时保存产品值与三个启用位，Cancel 时用进入前读出的相机参数和 Gamma 还原相机。

### 6. 布局类

- **平台(工位)布局预览** CDlgPlatformLayoutMode：系统选项页建 6 个预览（DlgSysOptionSetting.cpp:678-698），`UpdateShow(type, 平台数)`。可用类型：1 工位{0 水平}；2{0 水平,1 垂直}；3{0 水平,1 垂直,2 左1右2,3 左2右1,4 上2下1,5 上1下2}；4{0 两行两列,1 水平,2 垂直}；5{0 上3下2,1 上2下3,2 左2右3,4 左3右2}（缺 3）；6{0 两行三列,1 三行两列}。布局对象为空=该类型不可选（单选禁用）。工位框 40×40。
- **视图布局参数** CDlgSysLayoutParamSetting：`m_nViewLayoutType`（8 种单选，可用性由 `CDlgViewPosLayoutMode::LayoutIsValid` 按位置/相机数决定）、`m_nViewVisionRunWidth`（运行信息窗口宽度，正整数，atoi）、`m_nViewMainLayoutType`（0 水平显示/1 垂直显示）；XML 键 ViewDisplayLayout / ViewVisionRunWidth / ViewMainLayoutType（vsBaseVisionAlign.cpp:6698-6712）。
- **位置选择** CDlgPosSelect：同一相机对应多个位置且 `m_nShowMode==1` 时双击显示弹出（DlgVisionView2.cpp:3953-3961），最多 4 项，返回所选位置下标。

### 7. 对外动作汇总（按钮 → 真实调用）

| 按钮 | 调用 |
|---|---|
| 点胶：采集图像 | vcBaseVisionAlign::GrabPosCamera / FreezePosCamera(0,1) |
| 点胶：对象搜索1/2 | SingleCameraAlignerObjectSearchExFOBJ(n,0)、GetObjectMarkImagePos、GetObjectPlatformPos |
| 点胶：Mark坐标系计算 | GetObjectMarkPlatformPos → CGluePathTool::SetProductMarkPos/CreateMarkCoord |
| 点胶：插入/改表/其他参数 | ExecuteBenchMarkGlue(type,ex) → m_pAlignerTool->ExacuteGlueTeach |
| 点胶：保存退出 / 备份 / 加载 | SaveGluePathPlanInfo(idx[,path,true]) / LoadGluePathPlanInfo(idx,path,true)、SetAlignParamGlueTeachInfo |
| 点胶：打开对话框 | IsCommOpen(0)/OpenComm(0)；关闭时 StopReceiveComm(0) |
| 曝光滑块/重置 | SetPosCameraShutter/Gain/Gamma + UpdatePosCameraShutter/Gain |
| 标定：设置标定轴方向反置 | 弹 CDlgCalibAxisDirection（仅改三个 BOOL） |
| 补偿：设置补偿示意图 | CopyFile 到平台配置目录 + LoadImage |
| 产品页无产品时 | SaveTotalProductDataInfo(FALSE) + SaveProductDataInfo(idx) |

### 8. 与 PLC 协议直接相关的选项（复刻兼容必须照做）

- **RePlcSymbol（对位回复判定标志）**：FACO 的 OVER 回复里结果字 = 成功 0 / 失败 −1；若"精度到位"(bPrecision) 则写 `m_nOneAlignPrecisionRePlcSymbol`（2 或 3，缺省 2）（CommProtocolXYDFast.cpp:22304-22370，调用处 vsXYDVisionAlign.cpp:44924）。
- **RePlcSymbolFTOC（拍照回复判定标志）**：FTOC 回复成功写 `m_nFTOCRePlcSymbol`（0 或 1，缺省 0），失败写 −1（CommProtocolXYDFast.cpp:21713-21745，注释"双字模式下 成功回复0 失败回复-1"）。
- **ReadWriteAxisPosWithCmd（轴位置随指令参数一并读写）**：开 → 从 `RREG_VISION_CMD_TRIGGER` 起连写 3 个字：[触发值 1、指令值、结果]；关 → 从 `RREG_VISION_CMD_DATA` 起写 2 个字：[指令值、结果]（触发另写）（同上两处）。
- **ObjectSearchExProduct / TargetSearchExProduct / AlignExProduct**：控制对象拍照、目标拍照、对位指令是否带"扩展产品序号"参数；老版本扩展模式下拍照指令不带序号，靠此开关兼容（DlgSysPlatformOptionParam.h:128-130）。
- 另有 VisionOnLineStatus、EnableAlignBenchCenter、SetVisionManualSearchToPLC、SendMulAlignResult、TarInfoCommModeInDiffPC(0/1/2)、CalibSendRelativePos 等直接改变与 PLC 交换的数据内容，具体寄存器格式见 comm-* 分片。

## 接口与调用关系

**本范围调用**：
- vsBaseVisionAlign / vsXYDVisionAlign：GetSysPlatformInfo、Get/SetPlatformOptionInfo、GetVSconfig、GetTotalProuductData、SaveTotalProductDataInfo、SaveProductDataInfo、Get/SetPosDisplay、SetMainWnd、GetPosNum、GrabPosCamera、FreezePosCamera、FreezeAllCameras、IsCommOpen、OpenComm、StopReceiveComm、UpdateDisplayImage、SingleCameraAlignerObjectSearchExFOBJ、GetObjectMarkImagePos、GetObjectPlatformPos、GetObjectMarkPlatformPos、SetAlignParamGlueTeachInfo、ExecuteBenchMarkGlue（vsBaseVisionAlign.cpp:53548）、GetCurProductTeachInfo、SaveGluePathPlanInfo、LoadGluePathPlanInfo、GetPosCameraShutter/Gain、GetPosImageROIParam、SetPosCameraShutter/Gain/Gamma、UpdatePosCameraShutter/Gain。
- 数据类：CProductData / CAlignerParam(Get/SetWeldInfo、Get/SetBendInfo、Get/SetGlueTeachInfo、GetMultiCalibExtensionMaxNum)、CGluePathTool、CGluePathElement、CGlueTeachInfo、CPlatformOptionInfo、DlgSearchToolInfo、AlignerTypeInfo、CPlatformLayoutInfo、CVisionASMConfig::GetCheckedByItem。
- 几何库：scLine、scCircle、scLineSeg、sfInterSectLineCircle、sfDistanceSegment2Segment、sc2Vector(长度, 角)。
- 其他：CKeyBoard、g_vsLanguage、g_opLogFile、CHorizontalLayout/CVerticalLayout、CDlgCalibAxisDirection、CDlgViewPosLayoutMode、scGuiDisplay/scGuiCoordCross。

**谁调用本范围**：
- CDlgSysKindAlignSettingEx.cpp:361-376（焊接/折弯子页）；DlgSysKindAlignSetting.cpp:10314、10379（旧式模态用法）。
- CDlgSysEnvironSetting：.h:103/105 成员 `m_dlgPlatformOptionParamEx`、`m_dlgSysLayoutParamSetting`；.cpp:682-692、1529-1547、1764-1767。
- CDlgSysOptionSetting::InitPlatformModeShow（DlgSysOptionSetting.cpp:678-698）→ CDlgPlatformLayoutMode。
- CDlgVisionRunAlignInfo（DlgVisionRunAlignInfo.cpp:3190-3216）→ CDlgGluePathPlan。
- CDlgSearch（DlgSearch.cpp:1681）→ CDlgProductShutter。
- CDlgVisionView2（DlgVisionView2.cpp:3953）→ CDlgPosSelect。
- 运行期消费：OnlineAlignExFSOL（焊接）、PackRePlcAlignResultInfoFACOOVER / PackRePlcObjectSearchFTOC（回复标志）。

## 复刻要点

1. **配置兼容**：沿用上表 XML 键名与缺省值（RePlcSymbol=2、RePlcSymbolFTOC=0、BendPrecisionJudeMode 缺失按 2、SearchTimes 钳位 [1,10]、MultiEx 三项缺省 TRUE、BenchTarget 缺省 TRUE、标定验证范围缺省 0.2、重复拾取阈值缺省 5 px、焊接两组系数缺省 1.0）。注意原拼写 `BendPrecisionJudeMode`、`EnableAlignOffsetMarkByAera`、`EnableSearchCindidate`、`EnableMutiTarget`。
2. **协议开关**照 §8 原样实现：回复标志写入值、ReadWriteAxisPosWithCmd 决定 3 字/2 字写法与起始寄存器、产品扩展开关决定指令是否带扩展序号。
3. **焊接系数**：仅当任一运动量系数 ≠ 1.0（精确）时才缩放运动量；补偿系数只乘基准偏移 X/Y、不乘角度。
4. **数值格式**：产品页 `%.6f`、平台选项 `%f`、点胶列表 `%.3f,%.3f`、曝光 0.01 ms/0.01 dB/0.1 Gamma 量化并 +半步四舍五入。
5. **上下限关系**：最大移动量上限必须 > 下限、下限必须 < 上限（等号也拒绝）。真正按"非负"校验的只有：焊接两组系数、补偿最大值 X、相对补偿 X/Y/θ、标定验证范围、运行窗口宽度；最大移动量上限与像素当量虽弹无符号软键盘，KillFocus 却用带符号校验（手敲负数能通过）。
6. **点胶几何**：起点偏移 Q=P_s−d·u、终点偏移 Q=P_e+d·u；平行复制 +polar(d·i, θ+90°)（图像坐标系下为顺时针）；平行间距的符号规则与等距重设公式；画布原点 = 中心、1 px = 1 mm。
7. **点胶示教**：三种示教类型（0 轴 / 1 图纸 / 2 平台）、示教表 3 点一组的索引布局、失败回滚、对话框级备份与取消还原。
8. **选项页显隐**：拾取页要求平台支持拾取、点胶页要求支持点胶、扩展页要求开启多标定扩展；产品级焊接/折弯页还要平台选项"启用焊接/启用折弯"。
9. Quartz 侧无需复刻软键盘抢焦点、MFC 布局等界面细节，但"非法输入回退到上一次合法值"的语义值得保留。

## 疑点与缺陷

1. **折弯"目标距离补偿"框 KillFocus 写错成员**：回填与格式化用的是 `m_strThreOffsetX`（DLGBendSetting.cpp:300-305），非法输入时会显示阈值修正 X 的旧值。
2. 焊接/折弯 `IsProductChanged` 在索引非法时 `return TRUE`，注释却写"认为产品未被修改"（CDlgWeldInfo.cpp:565-568；DLGBendSetting.cpp:1051-1054）。
3. 焊接运动量系数 D 用带符号键盘，但 KillFocus 用正数校验，负数输不进（CDlgWeldInfo.cpp:472、500）。焊接页 `m_bEnableWeld` 等成员 ctor 未初始化。
4. 所有校验函数允许多个小数点、单独 "+"/"."，靠 atof 取前缀。
5. 折弯页二维码两个复选只在 `m_bEnableMultiCalibExtension` 为真时显示，而 Ex 容器创建折弯页时从不设置它（DlgSysKindAlignSettingEx.cpp:370-376），导致这两个选项在新界面中永远隐藏。
6. 折弯 MaxMove 载入时"缺失给 0.01"的分支随后又被 GetElemData 覆盖（vsBaseVisionAlign.cpp:22513-22535，属其他分片）。
7. 点胶 `InsertElementPath` 末尾 `m_vpGluePath[GetSelectElementIndex()]` 在无选中时下标 −1（DlgGluePathPlan.cpp:1316-1317）；插入偏移点时若无选中路径会解引用空指针（1289-1296、1345、1407）。
8. 点胶几何的可疑实现：平行复制 + "连接起点" 会把新线平移回原线上（1512-1518）；"连接终点"用的是新数据未赋值的 `m_vAxisStartPoint` 减父路径 `m_vAxisEndPoint`（1521、1567）；"垂直"混用轴/平台坐标且用未初始化的中点（1549-1554）；圆弧"连接起点"得到起点=终点的退化弧（1598-1602），"连接终点"把整条弧平移 (P_s−P_e)（1607-1611）。复刻时应按意图重写，不要照抄。
9. `ExecGlueTeachFromModifyOffsetList` 的 case 4 缺 `break`，改轴坐标后又执行一次平台示教(类型 2)（2763-2781）。
10. `ExecTeach` 失败时回滚到"打开对话框时"的备份，会丢掉本次会话中之前成功的修改（2270-2276）。
11. "Mark坐标系计算"在对象搜索失败时仍用旧/无效的 Mark 平台坐标建坐标系（2235-2248）。
12. 停止采集时把**路径画布**图像 Clone 到 `m_cGluePathTool.m_image`，而不是相机图（830-834）。
13. 路径上移/下移只交换指针、不重新示教，而示教表按路径顺序索引；随后直接"保存退出"不会重示教，示教信息与路径顺序可能错位（1806-1833 对比 2410-2413、2282-2324）。
14. 偏移点右键删除的提示语是"是否删除当前路径?"，且删除后不重示教（2601-2613）。
15. 路径备份/加载失败时状态栏仍用成功图标（3151、3180）；`CleanStatusRes` 销毁失败图标后把成功图标指针置空（566-567）。
16. 轮询线程标志 `m_nEvent` 非 volatile/无同步；退出事件在 `AfxBeginThread` 之后才创建（180-181）。
17. 路径类型对话框线数 `m_nInputLineNum` 缺省 0，不改就插入"平行线"会生成 0 条（DlgGluePathTypeList.cpp:26）；点/圆弧时 `m_dOffsetDis` 未初始化即被传出。
18. 5 工位布局缺类型 3（注释写"类型4"却判 `==4`）（DlgPlatformLayoutMode.cpp:378-379）。
19. `DlgPlatformOption_Align_Set.cpp` 整文件双重编码，运行期日志中文为乱码（如 574、667）；下拉回调的 `nSel<0 && nSel>=size` 恒假（1020、1078）。
20. 点胶选项页 Y 最小/最大的 SetFocus 末尾都调 `OnEnKillfocusEditGlueAxisMoveXMax`（DlgPlatformOption_Glue.cpp:149、188）；四个轴限无 min<max 校验。
21. 补偿页：X 最大补偿正数校验，Y/θ 却允许负数（DlgPlatformOption_Offset.cpp:105 对 152、199）；`if(dlg.DoModal())` 把取消也当确定，会把示意图路径清成空串（221-224）。
22. 拾取页 `m_bKillFocusEnabled` 初值 FALSE，不开软键盘时两个阈值框永不校验；`m_bPickAlignRelativeOffset`、`m_bPickMoveSearchMark` 未初始化（DlgPlatformOption_Pick.cpp:23）。
23. 拍照页三个"自定义标题"BOOL 未初始化；`IsStringPositiveNumerical` 只声明不定义。
24. 容器页：子页指针与 `m_pMainLayout` ctor 未置空（DlgPlatformOptionParamEx.cpp:20-25），`m_pVisionASM` 为空时析构会 delete 野指针；`InitBtnLayout` 每次 UpdateDlgData 都 new 一个布局而不释放（799、261）；切页日志标签误写"拾取位置角度"（1031），定位工具页速度等级日志同样误写（DlgPlatformOptionSearchToolList.cpp:1011）。
25. **标定页"同时标定多个位置"未接线**：`m_bEnableAllPosCalibrate` 只有 DDX（DlgPlatformOption_Calibrate.cpp:58），容器的存取两个方向都没有它（DlgPlatformOptionParamEx.cpp:514-530、705-722），界面修改不会生效，XML 键 EnableAllPosCalibrate 只能手改。
26. 定位工具页："恢复默认"先把所有行设为选中高亮（60）；"全选"取消勾选不做任何事（201-222）；映射为空时 `begin()` 解引用（321-325）；`m_nListLen` 为成员累加；撤销"全不选"时数据被改回但列表复选框显示仍是未勾选。
27. 视图布局参数：`InitViewPosLayoutMode` 中 ShowMode 0→相机数、1→位置数，而 `UpdateDlgData` 恰好相反（DlgSysLayoutParamSetting.cpp:197-205 对 138-146）；`m_pVisionASM` ctor 未初始化。
28. 曝光对话框"重置"与取消增益/Gamma 时，标签误用 "ms" 单位（DlgProductShutter.cpp:276、283、331）。
29. `DlgSysPlatformOptionParam.h/.cpp` 未进工程（死代码），其中的 `_MM` 重复拾取、线距检测、面积子结果、标定绝对坐标等选项在新界面中已无入口，但键仍被读写。
