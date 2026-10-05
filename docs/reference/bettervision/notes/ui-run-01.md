# ui-run-01 系统/运行界面对话框 1 组：通信选项·通信类型·寄存器地址·手动触发指令·光源·手动测量·相机通道·运行信息·权限树·工位拷贝·重命名 + 自绘控件库

> 范围：VisionASM10 下 32 个文件共 17 866 行，全部逐行读完。`DlgPatterCornerMulCircleSearchTool.cpp` 标 dead（未参与编译），只记要点。
> BCMenu / BtnST 是第三方开源控件（Brent Corkum 的 BCMenu 3.02、Davide Calabro 的 CButtonST 3.9），与视觉/协议无关，只在覆盖清单里一句带过。
> 为了把界面字段讲清楚，额外查阅（不在本分片）：`vsVisionAlignDef.h:1574-1611 / 1790-2020 / 2024-2194`、`CommProtocolProcess.h:642-708`、`CBBInclude/CommProRegDef.h:16-148`、`CBBInclude/vsComm.h:30-36`、`CommProtocolXYDFast.cpp:3782-3860 / 7322-7355`、`vsBaseVisionAlign.cpp:50165-50191 / 54183-54204`、`vsXYDVisionAlign.cpp:1271-1360`、`Bin/x64/Language/CmdRemark.xml`。

## 覆盖清单

### 通信选项页 CDlgCommParamSetting（.h 74 行 / .cpp 599 行）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) SetSysInfoStringsRef / EnableSysKeyboard / SetParentWnd / SetVisionASMRef | h:21-27 | 内联设置器 |
| CDlgCommParamSetting::CDlgCommParamSetting | 14-33 | 字段清零；误写 `m_pParentWnd=NULL`（应为 m_pParent） |
| CDlgCommParamSetting::~CDlgCommParamSetting | 35-37 | 空 |
| CDlgCommParamSetting::DoDataExchange | 39-50 | 6 个整数编辑框 + 数据长度下拉 + “使用平台通信设置”勾选 |
| CDlgCommParamSetting::IsStringNumerical | 73-95 | 判数字串（首位可 ±，允许 '.'）；本类未被调用 |
| CDlgCommParamSetting::UpdateDialogLanguage | 97-157 | `LoadWindowRes` 加载多语言；其余为注释掉的旧实现 |
| CDlgCommParamSetting::OnEnSetfocusEditCommXUnitExp / OnEnKillfocusEditCommXUnitExp | 159-185 / 188-199 | 软键盘输入并记操作日志；失焦时 X 单位幂 <1 钳到 1 并立即下发 |
| CDlgCommParamSetting::OnEnSetfocusEditCommYUnitExp / OnEnKillfocusEditCommYUnitExp | 202-228 / 231-242 | 同上（Y） |
| CDlgCommParamSetting::OnEnSetfocusEditCommDUnitExp / OnEnKillfocusEditCommDUnitExp | 245-272 / 275-286 | 同上（θ） |
| CDlgCommParamSetting::OnEnSetfocusEditCommTimeout / OnEnKillfocusEditCommTimeout | 289-315 / 318-329 | 超时(ms)，<0 钳到 0 |
| CDlgCommParamSetting::OnEnSetfocusEditCommReSendTimes / OnEnKillfocusEditCommReSendTimes | 332-358 / 361-372 | 重发次数，<0 钳到 0 |
| CDlgCommParamSetting::OnEnSetfocusEditCommDelay / OnEnKillfocusEditCommDelay | 375-401 / 404-415 | 发送延时(ms)，<0 钳到 0 |
| OnInitDialog | 418-430 | InitDlgItem→语言→UpdateDlgData(FALSE)，焦点给分组框 |
| InitDlgItem | 432-440 | 数据长度下拉：0=变化长度 1=固定长度 |
| GetCommOptionInfo / SetCommOptionInfo | 442-445 / 446-449 | 存取 m_commOptionInfo |
| UpdateDlgData | 451-505 | TRUE：界面→结构→`m_pVisionASM->SetCommOptionInfo` 立即生效；FALSE：结构→界面并按勾选启用控件 |
| OnCbnSelchangeComboCommDataLenType | 507-511 | 改数据长度即下发 |
| OnBnClickedChkUsePlatformCommSetting | 514-538 | 未勾选“使用平台通信设置”时 7 个参数控件全部禁用 |
| SetGroupBoxStatus | 542-579 | 分组框内控件按权限显隐/启停（左上或右下角落在框内即算） |
| UpdateDlgByAuthorize | 581-599 | 权限项 eCommAuthorize_CommDelaySet 控制 IDC_STATIC_GRP_COMM |

### 寄存器地址对话框 CDlgCommRegAddrSetting（.h 108 / .cpp 491）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) SetSysInfoStringsRef / EnableSysKeyboard / SetVisionASMRef / SetParentWnd | h:21-24 | 内联设置器 |
| CDlgCommRegAddrSetting::CDlgCommRegAddrSetting | 14-45 | 读写上限 200/200、读相机轴地址 2000 等初值 |
| CDlgCommRegAddrSetting::~CDlgCommRegAddrSetting | 47-49 | 空 |
| CDlgCommRegAddrSetting::DoDataExchange | 51-82 | 绑定 CCommRegAddr / CommCimDataSend 全部字段 |
| CDlgCommRegAddrSetting::OnInitDialog | 107-116 | UpdateDlgData(FALSE)+语言 |
| CDlgCommRegAddrSetting::OnBnClickedOk | 119-125 | UpdateDlgData(TRUE) 写回 vsConfig 后关闭 |
| CDlgCommRegAddrSetting::OnBnClickedCancel | 128-132 | 直接关闭 |
| CDlgCommRegAddrSetting::UpdateDialogLanguage | 133-138 | 多语言 |
| CDlgCommRegAddrSetting::UpdateDlgData | 140-246 | `Get/SetParamCommRegAddr(m_nCommIndex)`；读写上限取 max(abs(x),2) |
| CDlgCommRegAddrSetting::EnableShareCommControl | 249-253 | 禁用读写上限编辑框（调用处已注释） |
| OnEnSetfocusEditMaxCommReadNum / OnEnSetfocusEditMaxCommWriteNum / OnEnSetfocusEditQrRegNum / OnEnSetfocusEditQrRegAddr / OnEnSetfocusEditAoidataRegAddr | 255-272 / 275-292 / 295-312 / 315-332 / 335-352 | 软键盘输入 |
| CDlgCommRegAddrSetting::OnBnClickedCheckCimDataSend | 354-360 | 翻转 CIM 总开关并启停分组 |
| CDlgCommRegAddrSetting::SetDlgStatus | 362-396 | 分组框内控件（完全落在框内）统一启停 |
| CDlgCommRegAddrSetting::UpdateDlgCimCtrlStatus | 398-404 | 精度/标准差/产品序号/软件版本 4 个地址框随各自勾选启停 |
| OnBnClickedChkPrecisionSend / OnBnClickedChkProductTolSend / OnBnClickedChkProductIndexSend / OnBnClickedChkSoftwareVersionSend | 407-412 / 415-420 / 423-428 / 431-436 | 翻转对应开关 |
| CDlgCommRegAddrSetting::OnBnClickedChkEnableRwObj | 438-444 | 翻转“跨工位传递对象平台信息”并启停分组 |
| OnEnSetfocusEditObjPlatformDataRegAddr / OnEnSetfocusEditReadCamaxisRegAddr | 446-463 / 465-482 | 软键盘 |
| CDlgCommRegAddrSetting::OnBnClickedChkEnableReadCamAxis | 484-490 | 翻转“读相机轴”开关 |

### 通信类型页 CDlgCommTypeSetting（.h 87 / .cpp 905）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) SetSysInfoStringsRef / EnableSysKeyboard / SetParentWnd / SetVisionASMRef / GetCommIndex | h:22-36 | 内联 |
| CDlgCommTypeSetting::CDlgCommTypeSetting | 13-29 | 初值、权限标志全 true |
| CDlgCommTypeSetting::~CDlgCommTypeSetting | 31-33 | 空 |
| CDlgCommTypeSetting::DoDataExchange | 35-47 | 串口/网口单选、单/双字、协议、扩展协议、DM/EM/ZF、XYD/YXD、特殊握手、通信1/2 |
| CDlgCommTypeSetting::GetCCommParamInfo / SetCCommParamInfo | 61-64 / 66-69 | 存取 |
| CDlgCommTypeSetting::UpdateDialogLanguage | 71-131 | 多语言（大段注释旧实现） |
| CDlgCommTypeSetting::InitDlgItem | 133-316 | 构建“协议枚举值↔显示名”表、扩展协议下拉、多通信单选显隐 |
| CDlgCommTypeSetting::UpdateDlgData(BOOL) | 318-461 | 当前通信索引的界面↔`vsConfig->m_CommParamInfo[idx]`；保存后 SetParamToXYDCommProtocol |
| CDlgCommTypeSetting::UpdateDlgData(int,BOOL) | 463-596 | 同上，显式通信索引 |
| CDlgCommTypeSetting::SetCommIndex | 598-608 | 设 m_nRdCommIndex 并刷新单选 |
| CDlgCommTypeSetting::OnInitDialog | 610-622 | Init→语言→UpdateDlgData(FALSE) |
| CDlgCommTypeSetting::PreTranslateMessage | 625-632 | 吞 Alt+F4/Esc/Enter |
| CDlgCommTypeSetting::ShowPLCProtocolType | 634-646 | 寄存器协议才显示“存储区类型/单双字” |
| CDlgCommTypeSetting::OnCbnSelchangeComboProtocolType | 648-727 | 切协议：立即写配置、重建协议对象、UpdateCommTool |
| CDlgCommTypeSetting::ShowShareCommControl | 730-739 | 禁用全部子控件（直到遇到通信1/2单选为止） |
| CDlgCommTypeSetting::OnBnClickedRadSerialType / OnBnClickedRadSocketType | 741-746 / 749-754 | 切换串口/网口 |
| CDlgCommTypeSetting::ChangeCommType | 756-789 | 类型变化才 `m_pVisionASM->ChangeCommType`+父页切换 |
| CDlgCommTypeSetting::SetGroupBoxStatus | 791-828 | 权限显隐 |
| CDlgCommTypeSetting::UpdateDlgByAuthorize | 830-853 | eCommAuthorize_CommTypeSet / eCommAuthorize_OtherSet |
| CDlgCommTypeSetting::UpdateShareDlgData | 855-883 | 共享通信目标工位：从源工位复制参数并下发 |
| CDlgCommTypeSetting::OnBnClickedRadioComm1 | 885-904 | 切通信1/2；共享多通信时同步类型 |

### 通信设置页基类 CDlgSysBaseCommSetting（.h 99 / .cpp 119）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) SetCommIndex / EnableSysKeyboard / SetSysInfoStringsRef / SetParentWnd / SetVisionASMRef / SetVisible / IsVisible / ShowShareCommControl | h:70-93 | 内联虚函数；纯虚：UpdateDialogLanguage/InitDlgItem/UpdateDlgData/ReportCommStatus/UpdateCommStatus/UpdateControlShow/UpdateDlgByAuthorize/UpdateShareDlgData |
| CDlgSysBaseCommSetting::CDlgSysBaseCommSetting(pParent) | 19-38 | 成员清零，m_pParent=pParent |
| CDlgSysBaseCommSetting(nIDTemplate,pParent) | 40-56 | 同上（派生类模板 ID） |
| DoDataExchange | 58-64 | 空 |
| SetGroupBoxStatus | 75-119 | 权限显隐；读寄存器值框 IDC_EDIT_REG_READ_VALUE / IDC_EDIT_READ_REG_VALUE 永远禁用 |

### 手动触发指令 CDlgManualTriggerCmd（.h 115 / .cpp 861）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) SetParentWnd / SetVisionAlignerRef / SetKeyBoard | h:27-29 | 内联 |
| CDlgManualTriggerCmd::CDlgManualTriggerCmd | 13-17 | 仅 m_nLanguage=0 |
| CDlgManualTriggerCmd::~CDlgManualTriggerCmd | 19-21 | 空 |
| CDlgManualTriggerCmd::DoDataExchange | 23-28 | 说明列表 + 指令下拉 |
| CDlgManualTriggerCmd::UpdateDialogLanguage | 31-42 | 英文→m_nLanguage=1 |
| CDlgManualTriggerCmd::OnBnClickedOk / OnBnClickedCancel | 96-100 / 103-107 | 关闭 |
| OnBnClickedBtnFobc / OnBnClickedBtnFtgc / OnBnClickedBtnFaco / OnBnClickedBtnFaac / OnBnClickedBtnFclb | 110-127 / 130-146 / 149-165 / 168-185 / 188-205 | 拼 `STX+Fxxx+' '+P1[+' '+P2]+ETX` → ManualTriggerCmd |
| CDlgManualTriggerCmd::OnBnClickedBtnTrigger | 208-226 | 下拉选中指令首字母改 'F' + 自由参数串 |
| CDlgManualTriggerCmd::OnInitDialog | 229-238 | 语言→InitDlgItem→缺省参数 |
| CDlgManualTriggerCmd::InitDlgItem | 240-334 | 读 CmdRemark.xml 五类指令填说明表与下拉 |
| CDlgManualTriggerCmd::SetInstructParam | 337-362 | 各编辑框缺省值 |
| OnBnClickedBtnValg / OnBnClickedBtnVcbs / OnBnClickedBtnVchb / OnBnClickedBtnVspc | 364-375 / 378-392 / 395-408 / 411-424 | 发 FALG / FCBS / FCHB / FSPC |
| CDlgManualTriggerCmd::OnEnSetfocusEdit_Keyboard | 427-449 | 记旧值；启用软键盘时弹数字键盘 |
| CDlgManualTriggerCmd::OnEnKillfocusEdit | 451-464 | 非纯数字则回滚旧值 |
| CDlgManualTriggerCmd::IsStringNumerical | 466-497 | 只允许 0-9（不许符号、小数点） |
| OnEnSetfocusEditFobcP1 / OnEnKillfocusEditFobcP1 / OnEnSetfocusEditFobcP2 / OnEnKillfocusEditFobcP2 | 499-503 / 506-510 / 513-517 / 520-524 | 转调通用函数 |
| OnEnSetfocusEditFtgcP1 / OnEnKillfocusEditFtgcP1 / OnEnSetfocusEditFtgcP2 / OnEnKillfocusEditFtgcP2 | 527-531 / 534-538 / 541-545 / 548-552 | 同上 |
| OnEnSetfocusEditFacoP1 / OnEnKillfocusEditFacoP1 | 555-559 / 562-567 | 同上（VacoP2 两个处理已注释 570-581） |
| OnEnSetfocusEditFaacP1 / OnEnSetfocusEditFaacP2 / OnEnSetfocusEditValgP1 | 584-588 / 591-595 / 598-602 | 同上（ValgP2 已注释 605-609） |
| OnEnSetfocusEditFclbP1 / OnEnSetfocusEditFclbP2 / OnEnSetfocusEditVcbsP1 / OnEnSetfocusEditVcbsP2 | 612-616 / 619-623 / 626-630 / 633-637 | 同上 |
| OnEnSetfocusEditVchbP1 / OnEnSetfocusEditVchbP2 / OnEnSetfocusEditVspcP1 / OnEnSetfocusEditVspcP2 | 640-644 / 647-651 / 654-658 / 661-665 | 同上 |
| OnEnKillfocusEditFaacP1 / OnEnKillfocusEditFaacP2 / OnEnKillfocusEditValgP1 | 670-674 / 677-681 / 684-688 | 同上（ValgP2 已注释 691-695） |
| OnEnKillfocusEditFclbP1 / OnEnKillfocusEditFclbP2 / OnEnKillfocusEditVcbsP1 / OnEnKillfocusEditVcbsP2 | 698-702 / 705-709 / 712-716 / 719-723 | 同上 |
| OnEnKillfocusEditVchbP1 / OnEnKillfocusEditVchbP2 / OnEnKillfocusEditVspcP1 / OnEnKillfocusEditVspcP2 | 726-730 / 733-737 / 740-744 / 747-751 | 同上 |
| CDlgManualTriggerCmd::OnBnClickedButtonOpenCommandDocument | 754-770 | ShellExecute 打开 exe 同目录 `通讯指令说明.chm` |
| CDlgManualTriggerCmd::PreTranslateMessage | 773-779 | 吞 Esc/Enter |
| CDlgManualTriggerCmd::OnEnChangeEditOtherCmd | 781-806 | 空（校验已注释） |
| OnEnSetfocusEditOtherCmd / OnEnKillfocusEditOtherCmd | 809-827 / 830-861 | 全键盘输入；失焦只允许数字和空格，否则回滚 |

### 光源控制 CDlgLightCtrlSetting（.h 48 / .cpp 322）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgLightCtrlSetting::CDlgLightCtrlSetting / ~CDlgLightCtrlSetting | 13-18 / 20-22 | 初值 |
| CDlgLightCtrlSetting::DoDataExchange | 24-69 | 8 控制器单选 + 8 通道滑条/当前值/上下限/名称 |
| SetSystemOptionLightConfig / GetSystemOptionLightConfig | 89-92 / 95-98 | 存取 |
| CDlgLightCtrlSetting::InitDlgItem | 100-111 | 控制器单选：已启用且已连接才可用 |
| CDlgLightCtrlSetting::UpdateDlgData | 113-159 | 保存滑条位置与通道名 / 载入范围与当前值 |
| CDlgLightCtrlSetting::UpdateShowStatus | 161-195 | 通道控件按 启用∧已连接∧通道号≤最大通道∧通道打开 启停 |
| CDlgLightCtrlSetting::OnInitDialog | 198-210 | 初始化 |
| CDlgLightCtrlSetting::OnBnClickedOk / OnBnClickedCancel | 213-219 / 222-226 | 保存 / 不保存 |
| CDlgLightCtrlSetting::OnBnClickedRdLightControl1 | 228-238 | 切控制器前先保存上一个 |
| CDlgLightCtrlSetting::OnVScroll | 240-322 | 拖滑条即 `SetChannelIntensityValue(ctrl,ch,pos)` 实时下发 |

### 手动测量 CDlgManualMeasure（.h 137 / .cpp 1265）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) 常量 ePointToPointDistance…eLineSegToEllipseDistance | h:14-25 | 12 种测距模式 0..11 |
| (.h) EnableSysKeyboard / SetSysInfoStringsRef | h:93-94 | 内联 |
| (cpp) `const long EPSINON` | 9 | 被截断成 0 |
| CDlgManualMeasure::CDlgManualMeasure | 15-42 | 输入比例缺省 0.005 |
| CDlgManualMeasure::~CDlgManualMeasure | 44-67 | 释放状态栏/图标，清容器 |
| CDlgManualMeasure::DoDataExchange | 69-84 | 模式单选、比例、距离、相机单选等 |
| CDlgManualMeasure::OnInitDialog | 126-238 | 建显示控件、状态栏(20/400/-1)、相机按钮、读标定比例 |
| CDlgManualMeasure::UpdateStatusBar | 240-245 | 刷新三栏 |
| CDlgManualMeasure::DestroyWindow | 249-269 | 冻结相机、还原旧显示与主窗口 |
| CDlgManualMeasure::WindowProc | 273-316 | 处理 WM_UPDATE_DISPLAY_IMAGE / 相机插拔 |
| CDlgManualMeasure::OnBnClickedButtonContinuGrab | 318-402 | 连续采集/停止；停止时抓当前帧为测量图 |
| OnBnClickedButtonLoadImage / OnBnClickedButtonSaveImage | 404-430 / 433-447 | 载入/保存 BMP |
| CDlgManualMeasure::OnBnClickedButtonExecute | 450-608 | 按模式调 sfDistance* 计算并计时 |
| CDlgManualMeasure::OnEnSetfocusEditInputValue | 611-629 | 带小数点数字键盘 |
| CDlgManualMeasure::OnCbnSelchangeComboInputOrResultImage | 632-636 | 切输入/结果图 |
| CDlgManualMeasure::UpdateDialogLanguage | 639-642 | 多语言 |
| CDlgManualMeasure::UpdateBtnDisplay | 645-671 | 按采集状态启停按钮 |
| CDlgManualMeasure::UpdateGuiDisplay | 673-689 | 显示输入图 |
| CDlgManualMeasure::SetVisionASMRef | 693-721 | 接管各位置显示指针与主窗口（旧值存档） |
| CDlgManualMeasure::InitMeasureElems | 723-766 | 按图像尺寸缩放默认图元 |
| CDlgManualMeasure::UpdateMeasureElems | 769-920 | 按模式把两种图元放进交互容器 |
| CDlgManualMeasure::UpdateDisplay | 922-1031 | 结果图模式：显示结果线段与两端小圆，图元锁定 |
| CDlgManualMeasure::UpdateResult(d) / UpdateResult(d,v1) / UpdateResult(d,v1,v2) | 1033-1063 / 1065-1095 / 1097-1126 | 像素距离→实际距离，生成结果图元 |
| CDlgManualMeasure::OnGuiDisplayMouseMove | 1129-1168 | 状态栏显示坐标与 RGB |
| CDlgManualMeasure::OnBnClickedMeasureRadioChange | 1171-1178 | 换模式清结果 |
| CDlgManualMeasure::OnCameraChange | 1181-1211 | 冻结旧相机、启动新相机连续采集 |
| CDlgManualMeasure::GetCalibratedInfoToMeasure | 1213-1248 | 取当前标定 H 的 h[0] 作 mm/px |
| OnBnClickedRadioInputValue / ShowControl | 1250-1255 / 1257-1265 | “输入比例/标定比例”两种模式切换显隐 |

### 运行信息窗口 CDlgOperationInfo（.h 91 / .cpp 1149）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (cpp) `#define OPERATION_REFRESH_TIME 500` | 13 | 操作日志刷新周期 ms |
| CDlgOperationInfo::CDlgOperationInfo / ~CDlgOperationInfo | 15-33 / 35-37 | 初值 |
| CDlgOperationInfo::DoDataExchange | 39-47 | 工位下拉、报警/操作单选、两个列表 |
| CDlgOperationInfo::OnInitDialog | 62-67 | InitDlgItem |
| SetParentWndPointer / SetVisionASMRef / SetPlatformNum | 69-74 / 76-83 / 85-88 | 设置器 |
| CDlgOperationInfo::InitDlgItem | 90-109 | 工位下拉“工位%d”(从 0 起)、列表、错误码表 |
| InitInfoList / InitErrCodeInfoList | 111-117 / 119-168 | 列表样式与错误码清单（CErrCodeInfo::GetErrCodeList） |
| CDlgOperationInfo::InitListType | 171-220 | 4 列：时间/类型/描述/错误码，预置 20 空行 |
| CDlgOperationInfo::InitListContent | 222-251 | 读当前工位报警文件到 m_vstrWarningInfo |
| CDlgOperationInfo::UpdateDialogLanguage | 253-318 | 语言+重建错误码表 |
| CDlgOperationInfo::UpdateDlgItem | 320-332 | 隐藏“清空”按钮 |
| CDlgOperationInfo::UpdateCurDlgLanguage | 334-364 | 刷新下拉与表头文字（UpdateCurShowInfo 等已注释 366-457、621-681） |
| CDlgOperationInfo::UpdateCurShowWarningInfo | 460-537 | 增量刷新报警（'*' 分隔） |
| CDlgOperationInfo::UpdateCurShowOperationInfo | 539-619 | 增量刷新操作日志（'-' 分隔 3 段） |
| UpdateCurShowWarningInfoAll / UpdateCurShowOperationInfoAll | 683-743 / 745-795 | 全量刷新 |
| CDlgOperationInfo::LoadWarningInfoFromFile | 797-823 | 把文件行插入列表（未被调用） |
| SetWarningInfoFilePath / SetCurrentWorkPath / SetOperationLogFilePath | 825-832 / 834-840 / 842-849 | 路径设置（空串忽略） |
| SetCurrentShowPlatform / GetCurrentShowPlatform / GetCurrentShowInfoType | 851-860 / 862-865 / 867-870 | 切工位与查询 |
| CDlgOperationInfo::ClearItemContent | 872-892 | 超 20 行删除，其余清空 |
| CDlgOperationInfo::CheckChange | 894-921 | 新队列首条在旧队列的位置 = 滚出条数 |
| CDlgOperationInfo::Split | 923-943 | 按单字符切分 |
| CDlgOperationInfo::PreTranslateMessage | 945-953 | 吞 Alt+F4/Esc/Enter/Space |
| CDlgOperationInfo::WindowProc | 955-998 | WM_SHOW_OPERATION_DLG 显示；WM_UPDATE_WARNING_INFO 刷新 |
| OnBnClickedBtnClearInfo / OnBnClickedBtnClose / DestroyWindow | 1001-1026 / 1029-1036 / 1038-1041 | 清空/隐藏/销毁 |
| CDlgOperationInfo::OnCbnSelchangeComboPlatformIndex | 1044-1079 | 切工位全量刷新报警，记类型切换日志 |
| CDlgOperationInfo::OnBnClickedRadioShowInfoType | 1082-1125 | 报警/操作日志切换，操作日志开 500ms 定时器 |
| CDlgOperationInfo::OnTimer | 1127-1149 | 定时拉取操作日志增量 |

### 相机通道设置 CDlgSetCameraSerial（.h 253 / .cpp 2058）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) `#define MaxPlatformNum 6`；EnableSysKeyboard | h:17 / h:173 | 最大工位数；内联 |
| CDlgSetCameraSerial::CDlgSetCameraSerial / ~CDlgSetCameraSerial | 23-50 / 53-68 | 初值、临界区；析构 delete[] 两个数组 |
| CDlgSetCameraSerial::SetInitErrorCode | 70-73 | 引用主窗口的初始化错误码数组 |
| CDlgSetCameraSerial::ConfigShareCamInfo | 76-169 | 共享相机：按序列号相同推导 源/目标 关系 |
| CDlgSetCameraSerial::SaveAndInvalidateAll | 170-553 | 确定：校验→重建相机→写位置信息→保存 |
| CDlgSetCameraSerial::UpdateDialogLanguage | 555-558 | 多语言 |
| CDlgSetCameraSerial::IsShareCameraSystem | 561-575 | 任一工位 m_bShareCamSystem 即为共享系统 |
| CDlgSetCameraSerial::DoDataExchange | 576-651 | 10 通道旧/新序列号、10 位置旧/新通道、有效勾选、工位单选 |
| CDlgSetCameraSerial::WindowProc | 696-757 | WM_UPDATE_DISPLAY_IMAGE → 显示测试图（插拔处理已注释 710-754） |
| CDlgSetCameraSerial::OnInitDialog | 759-1189 | 美化按钮、布局、枚举总线相机、备份旧配置、显示初始化失败信息 |
| CDlgSetCameraSerial::OnPlatformChange | 1191-1348 | 先存上一工位界面值再载入新工位 |
| CDlgSetCameraSerial::OnOK / OnCancel | 1350-1373 / 1375-1420 | 保存 / 还原旧序列号与位置信息并落盘 |
| CDlgSetCameraSerial::DestroyWindow / OnClose | 1422-1468 / 1470-1475 | 还原主窗口；关闭置 m_bNotEnterApp |
| CDlgSetCameraSerial::GrabImageFinishedCallback | 1477-1535 | 采集回调：Bayer→RGB24 或灰度 |
| CDlgSetCameraSerial::ImageProcess | 1536-1544 | 存帧并 PostMessage |
| CDlgSetCameraSerial::OnBtnGrab | 1546-1634 | 按选中序列号单独开相机试采/停止 |
| OnCbnSelchangeCmbCh0NewSerialNumber / OnCbnSelchangeCmbCh1NewSerialNumber / OnCbnSelchangeCmbCh2NewSerialNumber / OnCbnSelchangeCmbCh3NewSerialNumber | 1636-1649 / 1652-1665 / 1668-1681 / 1684-1697 | 只记操作日志 |
| OnCbnSelchangeCmbCh4NewSerialNumber / OnCbnSelchangeCmbCh5NewSerialNumber / OnCbnSelchangeCmbCh6NewSerialNumber / OnCbnSelchangeCmbCh7NewSerialNumber | 1700-1713 / 1716-1729 / 1732-1745 / 1748-1761 | 只记操作日志 |
| CDlgSetCameraSerial::OnCbnSelchangeCmbSerialNumber | 1764-1777 | 只记日志 |
| OnCbnSelchangeCmbPos0NewCamIndex / OnCbnSelchangeCmbPos1NewCamIndex / OnCbnSelchangeCmbPos2NewCamIndex / OnCbnSelchangeCmbPos3NewCamIndex | 1780-1797 / 1800-1816 / 1819-1835 / 1838-1854 | 只记日志（旧值空时当作 CH1） |
| OnCbnSelchangeCmbPos4NewCamIndex / OnCbnSelchangeCmbPos5NewCamIndex / OnCbnSelchangeCmbPos6NewCamIndex / OnCbnSelchangeCmbPos7NewCamIndex | 1857-1873 / 1876-1892 / 1895-1911 / 1914-1930 | 只记日志 |
| OnBnClickedCheckPos0Enable / OnBnClickedCheckPos1Enable / OnBnClickedCheckPos2Enable / OnBnClickedCheckPos3Enable | 1933-1946 / 1949-1962 / 1965-1978 / 1981-1994 | 只记日志 |
| OnBnClickedCheckPos4Enable / OnBnClickedCheckPos5Enable / OnBnClickedCheckPos6Enable / OnBnClickedCheckPos7Enable | 1997-2010 / 2013-2026 / 2029-2042 / 2045-2058 | 只记日志 |

### 权限设置 CDlgAuthorizeSet（.h 55 / .cpp 409）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) SetVisionASMRef / SetParentWnd | h:21-22 | 内联；`IsCheckState` 只声明无定义 |
| CDlgAuthorizeSet::CDlgAuthorizeSet / ~CDlgAuthorizeSet | 13-18 / 20-37 | 空 |
| CDlgAuthorizeSet::DoDataExchange | 39-43 | 树控件 |
| CDlgAuthorizeSet::OnInitDialog | 54-88 | 带勾选树，根“权限管理” |
| CDlgAuthorizeSet::UpdateDialogLanguage / PreTranslateMessage | 89-93 / 95-102 | 语言；吞按键 |
| CDlgAuthorizeSet::SetChildCheck | 104-135 | 子节点统一勾选并回写绑定 bool，记日志 |
| CDlgAuthorizeSet::SetParentCheck | 137-176 | 兄弟全同态才改父节点，递归向上 |
| CDlgAuthorizeSet::BandingTreeCtrl | 178-269 | CTree<CPermissionEntries*> → 树；每项挂“启用/显示”两个勾选叶 |
| CDlgAuthorizeSet::OnNMClickTreeAuthorizeSetInfo | 271-317 | 点勾选框：新值=!旧值，回写并联动 |
| CDlgAuthorizeSet::OnDestroy | 320-331 | 释放状态图像列表 |
| CDlgAuthorizeSet::InitTreeCtrl | 333-345 | 重建树 |
| CDlgAuthorizeSet::OnBnClickedButtonDefault | 347-369 | 确认后 DefaultAuthorizeSet 并重建 |
| OnBnClickedButtonOpenvsclose / ExpendTreeItem | 372-388 / 391-409 | 全部展开/合并 |

### 其余小对话框与控件
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (DialogCopyWS.h) `#define MAX_WS_NUMS 6` | h:3 | 最大工位数 |
| CDialogCopyWS::CDialogCopyWS / ~CDialogCopyWS / DoDataExchange | 13-31 / 33-35 / 37-53 | 6 类模板勾选 + 6 工位勾选 |
| CDialogCopyWS::OnInitDialog | 65-100 | 显示“当前工位”，隐藏多余工位、禁用当前工位 |
| CDialogCopyWS::OnBnClickedOk / OnBnClickedCancel / UpdateDialogLanguage | 103-117 / 120-125 / 127-193 | 写 m_vbSelectWS / 关闭 / 语言 |
| CDlgProductRename::CDlgProductRename | 21-34 | 旧名=新名 |
| CDlgProductRename::UpdateDialogLanguage / DoDataExchange | 37-40 / 42-51 | |
| CDlgProductRename::OnOK | 63-111 | 长度>32 或空则拒绝；重名检查已注释 |
| CDlgProductRename::OnInitDialog / OnSetfocusEditNewName | 113-130 / 132-154 | 主题按钮；全键盘输入 |
| (DlgProductRename.h) EnableSysKeyboard / SetSysInfoStringsRef / GetNewName | h:63-66 | 内联 |
| CComboBoxColor::CComboBoxColor / ~CComboBoxColor | 12-15 / 17-19 | 空 |
| CComboBoxColor::DrawItem | 33-111 | 按文本查颜色填充每项，第 16 项固定灰 |
| CComboBoxColor::AddString / InsertString / ResetContent | 112-117 / 118-122 / 124-129 | 同步维护 文本→颜色 map |
| CComboBoxColor::OnDestroy / PreSubclassWindow | 130-135 / 138-145 | 清理 / 透传 |

### DEAD：CDlgPatternCornerMulCircleSearchTool（.h 163 / .cpp 1268，未编译）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) `DLG_PATTERN_CIRCLE_NUM 2`、`DLG_PATTERN_LINE_NUM 2` | h:9-10 | 2 圆 2 线 |
| CDlgPatternCornerMulCircleSearchTool::CDlgPatternCornerMulCircleSearchTool / ~CDlgPatternCornerMulCircleSearchTool / DoDataExchange | 18-86 / 88-90 / 92-143 | 缺省：精度1、粗化 CoarseScale8-1、角度±5、卡尺20、剔除10、对比度10、接受0.6、混淆0.8、个数1 |
| UpdateDialogLanguage / UpdateControlDisplay | 203-257 / 260-295 | 旧式 XML 语言；采集中禁用训练按钮 |
| UpdateTrainData / UpdateSearchData | 297-434 / 436-497 | 界面↔训练/搜索参数（Accuracy=1<<idx） |
| CheckDlgDataValidation | 500-564 | 参数校验与回落默认 |
| OnInitDialog / OnBnClickedChkEnableMask / OnBnClickedBtnSetMaskImage | 567-630 / 633-648 / 651-677 | 初始化；掩膜编辑 |
| OnBnClickedRadioCircleIndex1 | 679-712 | 切圆索引时存取临时数组 |
| OnBnClickedRadCirclePolarityMode0 / OnBnClickedRadCircleInwardMode0 / OnBnClickedCheckSortByScore1 / OnBnClickedCheckShowLinePoint / OnCbnSelchangeComboLineAngleType | 715-721 / 724-730 / 733-737 / 740-746 / 748-753 | 即时写训练/搜索参数 |
| OnBnClickedBtnGetTrainImage / OnBnClickedBtnTrain / OnBnClickedBtnFullImageSearch | 755-782 / 785-826 / 829-859 | 取图、训练、全图搜索区域（861-918 为注释掉的旧处理） |
| OnEnChangeEdtCircleCalipernum / OnSetfocusEdtCircleCalipernum / OnSetfocusEdtCircleOutlineNum / OnSetfocusEdtCircleContrastThre | 921-937 / 939-956 / 959-976 / 979-996 | 卡尺数 2..1000 才生效；软键盘 |
| OnSetfocusEdtAcceptThre / OnSetfocusEdtSearchNum / OnSetfocusEdtSearchConfusionThre / OnSetfocusEdtAngleLow / OnSetfocusEdtAngleHigh / OnEnSetfocusEdtConfusionThre | 999-1016 / 1019-1036 / 1038-1053 / 1056-1073 / 1076-1093 / 1097-1113 | 软键盘 |
| OnBnClickedRadioLineIndex1 / OnEnSetfocusEdtLineCalipernum / OnEnSetfocusEdtLineOutlineNum / OnEnSetfocusEdtLineContrastThre / OnEnChangeEdtLineCalipernum | 1116-1142 / 1152-1168 / 1171-1187 / 1190-1206 / 1209-1224 | 线参数同理 |
| OnBnClickedCheckLineShowLinePoint / OnBnClickedCheckLineSortByScore / OnBnClickedRadLinePolarityMode1 / OnBnClickedCheckLineEnableMask / OnBnClickedChkShowLineCaliper / OnBnClickedChkShowCircleCaliper | 1227-1232 / 1235-1239 / 1242-1246 / 1249-1254 / 1257-1261 / 1264-1268 | 勾选即写参数 |

### 第三方：BCMenu（.h 391 / .cpp 3095）——自绘菜单，与业务无关
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) class BCMenuData（构造 36-37、GetWideString 40）、struct CMenuItemInfo（构造 60-64）、enum BC_MenuDrawMode/BC_Seperator、A/W 宏、BCMenu 内联 SetMenuDrawMode/SetSelectDisableMode/SetXPBitmap3D/GetXPBitmap3D、class BCMenuToolBar（构造 295、LoadToolBar 297-299、GetIconSize 301）、class BCMenuMemDC（BCMenuMemDC 构造 330-352、~BCMenuMemDC 析构 355-371、operator-> 374、operator BCMenuMemDC* 377） | h:32-387 | 数据结构与内联 |
| (cpp) BCMENU_GAP、OBM_CHECK、CPInfo、静态成员初值、enum Win32Type、g_Shell、struct CToolBarData（items 3024-3026） | 36-66 / 106 / 3018-3027 | 全局 |
| IsShellType | 69-104 | 判断 Windows 版本 |
| BCMenuData::SetAnsiString / GetString / ~BCMenuData / SetWideString | 108-112 / 114-128 / 193-199 / 202-214 | 文本存取 |
| BCMenu::BCMenu / ~BCMenu / IsNewShell / IsWinXPLuna / IsLunaMenuStyle | 145-160 / 163-166 / 168-171 / 173-180 / 182-191 | 构造与风格判定 |
| BCMenu::IsMenu(CMenu*) / IsMenu(HMENU) / DestroyMenu / GetMenuDrawMode / GetSelectDisableMode | 216-224 / 226-234 / 236-265 / 267-271 / 273-277 | |
| BCMenu::DrawItem / DrawItem_Win9xNT2000 / LightenColor / DarkenColor / DrawItem_WinXP / GetBitmapFromImageList / MeasureItem / SetIconSize | 291-306 / 308-560 / 562-575 / 577-590 / 593-878 / 880-907 / 921-986 / 988-992 | 绘制 |
| BCMenu::AppendODMenuA / AppendODMenuW / AppendODMenuA(il) / AppendODMenuW(il) | 994-999 / 1002-1044 / 1046-1051 / 1053-1086 | 追加自绘项 |
| BCMenu::InsertODMenuA / InsertODMenuW / InsertODMenuA(il) / InsertODMenuW(il) | 1088-1093 / 1096-1150 / 1152-1157 / 1159-1199 | 插入自绘项 |
| BCMenu::ModifyODMenuA / ModifyODMenuW（icon、imagelist、bitmap、color、option-text 五组 A/W） | 1201-1205 / 1207-1252 / 1254-1258 / 1260-1298 / 1300-1304 / 1306-1316 / 1319-1323 / 1325-1344 / 1347-1352 / 1354-1383 | 修改项 |
| NewODMenu / LoadToolbars / LoadToolbar / LoadFromToolBar / FindMenuItem / FindAnotherMenuOption / FindMenuOption(id) / FindMenuOption(text) | 1385-1416 / 1418-1426 / 1428-1462 / 1464-1483 / 1486-1506 / 1509-1543 / 1545-1567 / 1569-1595 | |
| LoadMenu(int) / LoadMenu(LPCTSTR) / GetMenuStart / RemoveTopLevelOwnerDraw / InsertSpaces / LoadCheckmarkBitmap / GetMenuText | 1598-1601 / 1603-1720 / 1722-1747 / 1749-1767 / 1769-1826 / 1828-1844 / 1848-1865 | |
| DrawRadioDot / DrawCheckMark / FindMenuList / InitializeMenuList / DeleteMenuList / SynchronizeMenu / UpdateMenu / FindKeyboardShortcut | 1868-1882 / 1884-1912 / 1914-1923 / 1925-1929 / 1931-1938 / 1940-1994 / 1996-2004 / 2006-2030 | |
| DitherBlt / GetFadedBitmap / GetShadowBitmap / AddBitmapToImageList / SetBitmapBackground / UnSetBitmapBackground / AddFromToolBar | 2032-2114 / 2116-2148 / 2150-2183 / 2186-2235 / 2237-2241 / 2243-2246 / 2251-2295 | |
| Draw3DCheckmark / DrawXPCheckmark / DitherBlt2 / SetDisableOldStyle / UnSetDisableOldStyle / GetDisableOldStyle / NumBitmapColors / LoadSysColorBitmap | 2297-2314 / 2316-2326 / 2328-2376 / 2378-2381 / 2383-2386 / 2388-2391 / 2394-2410 / 2412-2436 | |
| BCMenu::RemoveMenu(id) / DeleteMenu(id) | 2438-2492 / 2494-2552 | 按位置/命令删除并维护列表 |
| BCMenu::AppendMenuA / AppendMenuW（icon、imagelist、bitmap 三组） | 2555-2559 / 2561-2564 / 2566-2570 / 2572-2575 / 2577-2581 / 2583-2593 | 转调 AppendODMenu |
| BCMenu::InsertMenuA / InsertMenuW（三组） | 2595-2599 / 2601-2604 / 2606-2610 / 2612-2615 / 2617-2621 / 2623-2633 | 转调 InsertODMenu |
| BCMenu::AppendODPopupMenuW / AppendODPopupMenuA / ImageListDuplicate / GetSubMenu(int) / GetSubMenu(name) / GetSubBCMenu(char*) / GetSubBCMenu(wchar_t*) | 2637-2647 / 2651-2655 / 2657-2680 / 2686-2689 / 2691-2706 / 2708-2712 / 2714-2725 | |
| GetMenuPosition(char*/wchar_t*) / RemoveMenu(text×2) / DeleteMenu(text×2) / SetMenuText / ColorBitmap / IsWindowsClassicTheme / GlobalImageListOffset / CanDraw3DImageList / AddToGlobalImageList | 2730-2734 / 2736-2756 / 2758-2762 / 2764-2789 / 2791-2795 / 2797-2822 / 2825-2847 / 2850-2889 / 2891-2922 / 2924-2935 / 2937-2946 / 2948-3010 | |
| BCMenuToolBar::LoadToolBar / LoadBitmap | 3029-3070 / 3072-3095 | |

### 第三方：CButtonST（.h 335 / .cpp 2725）——自绘按钮（本工程的 CXPStyleButtonST 基础）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| (.h) BTNST_OK…BTNST_INVALIDPRESSEDSTYLE 返回码、BTNST_AUTO_GRAY/AUTO_DARKER、BTNST_DISABLETYPE_*（本工程扩展的禁用图标类型）、ST_ALIGN_*/BTNST_COLOR_*/BTNST_PRESSED_* 枚举、STRUCT_ICONS/BITMAPS/CALLBACK/SOUND、内联 GetVersionI(187)/GetVersionC(188)、m_bIsRadioButton 等扩展成员 | h:42-330 | 声明 |
| (cpp) BS_TYPEMASK、TTM_SETTITLE、TTS_BALLOON、BTNST_PRESS_WHEN_CHECKED | 19-35 | 宏 |
| CButtonST::CButtonST / ~CButtonST / FreeResources / PreSubclassWindow / OnGetDlgCode / PreTranslateMessage / CtlColor / OnSysColorChange | 37-113 / 115-134 / 160-182 / 184-221 / 223-243 / 245-254 / 256-259 / 261-268 | 初始化，识别 checkbox/radio（本工程扩展） |
| OnSetStyle / OnSetCheck / OnGetCheck / OnMenuChar / OnMeasureItem / OnEnable / OnKillFocus / OnActivate / OnCancelMode / OnSetCursor / CancelHover / OnMouseMove / OnMouseLeave | 270-290 / 292-308 / 310-314 / 317-325 / 329-341 / 344-358 / 360-364 / 366-370 / 372-376 / 378-388 / 390-401 / 403-442 / 445-449 | 消息处理 |
| OnClicked | 451-559 | checkbox 翻转；radio 手动清同组；弹菜单或打开 URL |
| DrawItem / PaintBk / CreateBitmapMask / PrepareImageRect / DrawTheIcon / DrawTheBitmap / DrawTheText | 561-636 / 638-658 / 660-698 / 718-787 / 789-826 / 828-897 / 899-960 | 绘制 |
| CreateGrayscaleBitmap / CreateDarkerBitmap / CreateUnionIcon / CreateGrayscaleIcon / CreateDarkerIcon / DarkenColor | 980-1037 / 1039-1094 / 1114-1204 / 1223-1291 / 1305-1371 / 1373-1388 | 图像派生（灰度 0.299R+0.587G+0.114B，加暗 25%，棋盘 Union） |
| SetIcon(×3) / SetBitmaps(×2) / SetFlat / SetAlign / SetPressedStyle / SetCheck / GetCheck / SetDefaultColors / SetColor / GetColor / OffsetColor | 1419-1472 / 1495-1498 / 1521-1624 / 1650-1679 / 1704-1776 / 1792-1798 / 1819-1834 / 1853-1872 / 1888-1903 / 1913-1920 / 1932-1944 / 1968-1978 / 1995-2003 / 2027-2068 | 外观设置 |
| SetAlwaysTrack / SetBtnCursor / DrawBorder / DrawFlatFocus / InitToolTip / SetTooltipText(×2) / ActivateTooltip / EnableBalloonTooltip / GetDefault / DrawTransparent / SetBk / SetURL | 2084-2088 / 2105-2128 / 2143-2150 / 2164-2171 / 2173-2185 / 2195-2203 / 2213-2232 / 2240-2247 / 2256-2260 / 2270-2273 / 2286-2301 / 2303-2333 / 2346-2358 | |
| SetMenu(非 BCMenu 版，未编译) / SetMenu(BCMenu 版) / SetMenuCallback / SizeToContent / SetSound / OnDrawBackground / OnDrawBorder | 2380-2409 / 2444-2487 / 2516-2523 / 2528-2545 / 2571-2600 / 2619-2648 / 2665-2723 | |

## 工作原理

### 1. 通信选项（CDlgCommParamSetting）—— 整数化倍率的来源
结构 `CCommOptionInfo`（vsVisionAlignDef.h:1574-1611），界面字段一一对应（DlgCommParamSetting.cpp:461-468）：

| 字段 | 界面 | 缺省 | 界面校验 | 含义 |
|---|---|---|---|---|
| m_bUsePlatformComm | “使用平台通信设置”勾选 | FALSE | — | FALSE 时下面 7 个控件全禁用（:494-500、:530-536） |
| m_nCommDelay | 延时(ms) | 0 | <0→0（:410） | 发送前延时 |
| m_nCommTimeOut | 超时(ms) | 30 | <0→0（:324） | 收发超时 |
| m_nCommReSendTimes | 重发次数 | 3 | <0→0（:367） | 超时重发 |
| m_nCommXUnitExp | X 单位幂 | 4 | <1→1（:194） | X 量整数化倍率 10^n |
| m_nCommYUnitExp | Y 单位幂 | 4 | <1→1（:237） | Y 同上 |
| m_nCommDUnitExp | θ 单位幂 | 5 | <1→1（:281） | 角度同上 |
| m_nCommDataLenType | 数据长度下拉 | 0 | — | 0=变化长度，1=固定长度（:435-436） |

- 任何一个编辑框失焦或下拉变更，都走 `UpdateDlgData(TRUE)`→`m_pVisionASM->SetCommOptionInfo()`（:469），**改了就生效，无“确定”按钮**。
- 倍率与长度的用法（在 CommProtocolXYDFast.cpp，非本分片，供复刻对照）：
  - PLC 寄存器：`n = (int)(v·10^exp ± 0.5)`（正数 +0.5，负数 −0.5，即四舍五入、半数远离零）（CommProtocolXYDFast.cpp:7336-7351）。缺省下 X/Y 以 1e-4 mm、θ 以 1e-5 度为 1 个计数。
  - Fast 字符串协议：v·10^exp 后按 printf 的 `%.0lf` 舍入（|x|<DBL_EPSILON 视为 +0）；固定长度（类型 1）正数 `'+' + %010.0lf`、负数 `%011.0lf`（负号占 1 位，共 11 字符）；变化长度（类型 0）正数 `'+' + %.0lf`、负数 `%.0lf`（:3821-3864；整数重载 :3782-3820 同理用 %010d/%d）。printf 对恰好 .5 的舍入随 CRT 版本可能不同，复刻时需实测对齐。
  - 注意结构体注释（vsVisionAlignDef.h:1583）“0 实际长度 1 固定长度”与 CommProtocolProcess.h:25 的注释“0 固定 1 实际”相反；以界面与 PackParam 为准：**1 = 固定长度**。
- 日志等级：倍率修改记 3 级，延时/超时/重发记 2 级（:179、:309）。

### 2. 通信类型与协议（CDlgCommTypeSetting）
结构 `CCommParamInfo`（vsVisionAlignDef.h:2024-2049），存放在 `vsConfig->m_CommParamInfo[通信索引]`，XML 键：CommType、CmdParamOrderType、ProtocolType、ExProtocolType、RegDataTypeIndex、RegiterType、UseSpecialComm（vsVisionAlignDef.h:2070-2190）。

| 字段 | 控件 | 取值 |
|---|---|---|
| m_eCommType | 串口/网口单选 | eSerial=0、eSocket=1（vsComm.h:30-36；还有 eCCLink=2 界面不出） |
| m_eCmdParamOrderType | 发送轴顺序单选 | eCPOrderXYD=0、eCPOrderYXD=1（CommProtocolProcess.h:642-646） |
| m_eProtocolType | 协议下拉（**下拉序号≠枚举值**，靠 pair 表映射） | 见下表 |
| m_eExProtocolType | 扩展协议下拉 | 0 原通信协议、1..5 扩展通用指令 1..5 |
| m_bRegiterType | 单字/双字单选 | 0=单字(16 位)、1=双字(32 位，缺省) |
| m_nRegDataTypeIndex | DM / EM / ZF 单选 | 0=D/DM、1=EM/ZR、2=ZF |
| m_bUseSpecialComm | “特殊握手”勾选 | 诚亿定制握手 |

协议下拉内容（按出现顺序，InitDlgItem :189-253；枚举值以 CommProRegDef.h:16-57 为准）：
`0 标准通用无协议Fast`、`2 雅马哈机器人无协议`（共享通信时这两项被清除，只剩寄存器协议 :217-221）、`11 Modbus 串口 ASCII`、`13 Modbus TCP`、`21 松下串口 Mewtocol`、`22 松下网口 Mewtocol`、`31 三菱 Q 串口 MC ASCII`、`33 三菱 Q 网口 MC(3E) ASCII`、`34 三菱 Q 网口 MC(3E) Binary`、`41 三菱 FX 串口 MC ASCII`、`51 横河网口 ASCII`、`61 基恩士 KV 串口 ASCII`、`62 基恩士 KV 串口上位链路`、`63 基恩士网口 MC(3E) ASCII`、`64 基恩士网口 MC(3E) Binary`、`65 基恩士网口上位链路`、`71 富士 SPH`（源码注释写 91，是旧值）。
Epson/RTU/FX-1E/横河 Binary/欧姆龙/台达均被注释剔除。

规则：
- 协议值 > `eProRegBase(10)` 即“PLC 直读写寄存器协议”，才显示存储区与单双字控件（:263-265、:634-646）。
- 存储区显示规则（:387-426、:676-714）：只有 62/65/34 显示第二个单选；62/65 时第一个叫 “DM”，否则叫 “D”；34 时第二个叫 “ZR”，否则 “EM”；ZF 只在 62/65 显示；**不在 {62,65,34} 时强制 m_nRegDataTypeIndex=0**。
- 切协议立即：写 vsConfig、`SetParamToXYDCommProtocol(idx)` 重建协议对象、`UpdateCommTool(idx)`（:716-723）。
- 切串口/网口：类型真的变化才 `m_pVisionASM->ChangeCommType(type, idx)` + 父页切换串口页/网口页（:756-789）。
- 多通信：`m_bEnableMultiComm` 才显示“通信1/通信2”单选（:200-215）；`m_bEnableMultiCommShare` 且选通信 2 时整页禁用（通信 2 跟随通信 1，:456-459、:898-901）。
- 共享通信（一个物理口给多个工位）：本工位为 `eShareCommTar(=2)` 时参数从 `GetVisionAlignOther()` 的配置复制并禁用编辑（:351-365、:855-883）。
- 扩展协议下拉只在 `m_bEnableMultiCalibExtension` 时显示；若启用且 `m_nMultiCalibExtensionMaxNum>0`，显示时强制选 1（:438-441）。

### 3. 寄存器地址（CDlgCommRegAddrSetting）—— PLC 寄存器地图的“附加区”
由串口页/网口页的按钮打开（DlgSysSerialCommSetting.cpp:1665-1671、DlgSysSocketCommSetting.cpp:1922-1928），按 `m_nCommIndex` 读写 `CCommRegAddr`（vsVisionAlignDef.h:1790-2020）。确定才写回（:119-125）。

| 字段（XML 键） | 缺省 | 含义 / 界面规则 |
|---|---|---|
| m_nMaxReadRegAddrNum（MaxReadRegAddrNum） | 200 | 单次最多读寄存器数，保存时 `max(abs(x),2)`（:147） |
| m_nMaxWriteRegAddrNum（MaxWriteRegAddrNum） | 200 | 单次最多写寄存器数，同上（:148） |
| m_nQrDataRegAddr / m_nQrDataRegAddrNum（QrDataRegAddr / QrDataRegAddrNum） | 0 / 0 | 二维码字符串存放起址与长度 |
| m_bHighLowerAddrChange（HightLowerChange，注意拼写） | FALSE | 双字高低字交换 |
| m_nOnlineOffsetDataRegAddr（OnlineOffsetDataRegAddr） | 300 | 实时读取的补偿数据地址（界面标签 AOIDATA） |
| m_cCommCimDataSend（CimData 子节点） | 见下 | CIM 上传 |
| m_bEnableRWObj / m_nObjMode / m_nObjAddr（EnableRWObj / RWObjMode / RWObjAddr） | FALSE / 0 / 1000 | 跨工位传递对象平台信息；模式 0=写 1=读 |
| m_bReadCamAxis / m_nReadCamAxisAddr（EnableReadCamAxis / ReadCamAxisAddr） | FALSE / 2000 | 从 PLC 读相机轴位置 |

CIM 上传（CommProtocolProcess.h:649-692），总开关 + 8 个分项，每项一个起始地址：运动量 5000、补偿 5100、精度 5200、标准差(TOL) 5300、相机曝光增益 5400、夹角检测 5500、产品序号 5600、软件版本 5700。界面只对精度/标准差/产品序号/软件版本四个地址框做“分项勾选∧总开关”启停（:398-404），其余四项只受总开关分组控制。

### 4. 手动触发指令（CDlgManualTriggerCmd）—— 等价于 PLC 发来一条 Fast 指令
打开流程（DlgVisionRunAlignInfo.cpp:3289-3321）：`SetManualTriggerCmdEnable(true)` → 模态对话框 → 关闭后若“联得定制 + 多通信”则 `ClearPlcPlatformTrigger(1)` → `SetManualTriggerCmdEnable(false)`。

帧格式（DlgManualTriggerCmd.cpp:113-125）：
```
0x02 + 4 字母指令 + ' ' + P1 [+ ' ' + P2] + 0x03
```
`ManualTriggerCmd` 只是把字符串存进 `m_strManualTriggerCmd` 并 SetEvent（vsBaseVisionAlign.cpp:54200-54204）。工作线程（vsXYDVisionAlign.cpp:1271-1358）在手动模式下**停掉对 PLC 的轮询**，只在通信 0 上用 `RecvManualTriggerCmd`（等事件 1000 ms）取串，然后无论当前是不是寄存器协议，都按 Fast 字符串用 `AnalyzeSysWorkCmdReceived` 解析——所以手动指令就是 Fast 协议文本帧。

按钮与缺省参数（:337-362）：

| 按钮 | 实发指令 | 缺省 P1 P2 | CmdRemark 语义 |
|---|---|---|---|
| FOBC | FOBC | 5 1 | 有候补对象拍照：位置序号、候补序号 |
| FTGC | FTGC | 5 1 | 有候补目标拍照 |
| FACO | FACO | 1 | 一次对位相对轴位置：补偿量序号 |
| FAAC | FAAC | 1 1 | 多次对位：补偿量序号、候补序号 |
| FCLB | FCLB | 1 1 | 标定：Mark 类型、位置序号 |
| VALG | **FALG** | 1 | 一次对位绝对轴位置（只发 P1） |
| VCBS | **FCBS** | 0 1 | 分步标定 |
| VCHB | **FCHB** | 5 1 | ACF 检测 |
| VSPC | **FSPC** | 1 1 | 切换产品：产品编号、辅助编号 |
| 触发（下拉+自由参数） | 下拉项首字母改 'F' | “1 1” | 任意指令 |

校验：固定按钮的参数框只允许纯数字 0-9（无负号、无小数点，:466-497）；自由参数框只允许数字和空格（:830-861）。所以手动界面**发不出负数参数**。

`Language/CmdRemark.xml` 的指令清单（V 前缀是 VisionSmart 版命名，Fast 版把首字母换成 F，后三字母相同）：
- 拍照：VOBC(位置,候补)、VOBJ(位置,拍照并检测)、VOBG(位置)取已拍对象图像坐标、VGAP(位置,候补)对象相对图像中心偏差、VCNT(位置)、VTGT(位置,多目标索引或检测)、VTGC(位置,候补)、VTGG(位置)、VGTC(位置,候补)、VCNO(位置)。
- 标定：VCLB(Mark类型,位置)、VCBS(Mark类型,位置)分步、VCPR(位置,轴位置类型)相机轴标定、VCBP(关联拍照/取基准轴/关联计算,位置)、VDRP(基准角度,扩展索引)计算基准拾取位、VDRS(拍照/取基准轴/计算,位置)、VGTH(位置,候补)点胶示教。
- 对位计算：VACO 相对轴位置、VALG 绝对轴位置、VAAL 无候补多次对位、VAAC 多次对位、VXYA、VAHL 高低平面、VMCO(目标补偿最大数)全部目标、VALP(补偿量序号,扩展序号轴位置)拾取绝对轴位置、VWEL/VSOL 焊接多次对位、VGLU(补偿量序号,扩展索引)点胶路径。
- 功能：VRST 复位、VCHK(辅助编号)握手、VCHB/VCHC ACF 检测、VINS 检测有无、VQRC 读存二维码、VQRI 二维码识别、VSPE 曝光切换、VWLD 取平台坐标、VWDR 对象/目标到旋转中心距离、VGOW/VGTW 取对象/目标平台坐标、VAFO 计算目标固定补偿、VGTP 取目标图像坐标及轴位置、VCPI(平台编号)切换显示。
- 对位参数：VSPC 切产品、VGSP 取当前产品号、VSSV 保存产品、VGAL/VALL 取/设对位精度、VGAC/VALC 取/设最大对位次数、VGOF/VOFS 取/设补偿量、VGPO 多次对位最终精度、VVAS 虚拟 Mark 开关、VPEP 清模板、VPCP 产品拷贝、VPRN 产品重命名、VCCI 拷贝标定信息、VVPC 2vs4 虚拟点模式。

### 5. 光源控制（CDlgLightCtrlSetting）
- 由图像参数页打开（DlgSysImgRoiParam.cpp:2579-2594），传入 `SystemOptionLightConfig`：`MAXLightControl=8` 台控制器 × `MAXLightChannelNum=8` 通道（SystemOptionConfig.h:19-20）。
- 滑条范围 = `CLightController::GetIntensityRange(控制器类型)`（:132），当前值 = `m_lightCtrlParam[i].m_nChannelValue[ch]`。
- **拖动滑条立即下发** `CLightController::GetInstance().SetChannelIntensityValue(控制器, 通道, 值)`（:253 等）。
- 确定：存滑条值与通道名（:118-124）；调用方再写回系统配置（暂不落盘，退出系统设置时决定）。取消：调用方 `OpenConnect(原配置)` 把亮度恢复（DlgSysImgRoiParam.cpp:2590-2594）。
- 通道可调条件：控制器启用 ∧ 已连接 ∧ 通道号 ≤ m_nMaxChannels ∧ m_bChannelIsOpen[ch]（:163-194）。

### 6. 手动测量（CDlgManualMeasure）
- 入口：图像参数页“手动测量”（DlgSysImgRoiParam.cpp:1980-1992）。对话框把所有位置的显示控件指针摘下，自己当主窗口；退出还原（:693-721、:249-269）。
- 12 种模式（.h:14-25）对应算法库函数：点-点 `sfDistancePoint2Point`、点-线段、点-直线、点-圆、点-椭圆、直线-圆、直线-椭圆、圆-圆、线段-线段、线段-直线、线段-圆、线段-椭圆（:471-585）。各函数返回像素距离 d 与最近点 Vector1/Vector2。
- 换算：实际距离 = d × k，k 二选一（:1038-1047）：
  - 输入比例（m_bPixelValueMode=0）：用户输入，缺省 0.005 mm/px；
  - 标定比例（=1）：`k = h[0]`，其中 h 是当前产品当前位置标定结果 `GetPlatformTransferH` 的 3×3 矩阵（:1234-1241），格式 `%.6f `。
  - 显示均为 `%.3f`；d 为 0（见缺陷：EPSINON=0）时显示 “0.0” 且不画结果。
- 默认图元按 752×480（30 万像素相机）设计，缩放 `zoomX = W/752`、`zoomY = H/480`（整数除，最小 1）（:726-764）。
- 状态栏三栏宽 20/400/余下；鼠标移动显示 `(x,y) (R,G,B)`（:1159）；执行耗时 `执行耗时：%.2f ms`。

### 7. 相机通道与位置设置（CDlgSetCameraSerial）
入口在主窗口启动阶段（VisionASMDLG.cpp:1199-1213）：用户点关闭（×）会置 `m_bNotEnterApp`，调用方据此不进主程序。
1. 打开：备份每台相机参数 `m_vPreCameraParam`、旧序列号 `m_paulOldSN`、旧位置信息 `m_paulOldPosInfo`（:885-1127）；用 `scPTGrab2::GetBusCameraCount/EnumerateBusCameras` 枚举总线相机 `m_cDeviceID`，填入 10 个“新序列号”下拉（MAXPOSNUM=10）；无相机时下拉只有 “***”，有效起始序号 nMinValidSNIdx=1（:1064-1088、:182）。
2. 切工位：先把界面值写回上一工位（camParam.m_strDeviceID、posInfo.m_nCamIndex=下拉序号、m_bPosEnable），再载入新工位（:1207-1329）。位置的“相机通道”下拉为 `CH1..CHn`，序号即 0 基相机索引。
3. 确定 `SaveAndInvalidateAll`（:170-553）：
   - 有旧 ID 且新旧不同 → 弹窗列出 “工位%d 原相机ID 新相机ID” 问是否保存（:215-245）。
   - 总线无相机 → 失败。
   - 共享相机系统（任一工位 m_bShareCamSystem）：只禁止**同一工位内**两个通道同 SN；先销毁旧共享相机，再 `ConfigShareCamInfo`：按工位、通道顺序，对每个非目标相机在后面各工位里找**第一个**同 SN 的通道，找到则本相机为 eShareSrc（m_nShareCamNum=目标数，m_vShareCamInfo=目标列表），目标为 eShareTar（指回源），否则 eNoShare；最后各工位 `ReCreateInitCameras`（:76-169、:303-382）。
   - 非共享系统：任意两个通道（跨工位也算）同 SN 即报 “CHx、… 相机序列号相同！”（:383-428）。
   - 全部 DestroyCamera 后逐个 InitCamera + UpdateCameraStatus；错误码 `pvdwInitErrCode[工位]`：bit i = 第 i 台失败，`0x80000000` 有相机初始化失败，`0x40000000` 有相机参数失败（vsBaseVisionAlign.h:141-142；:449-492）；无初始化失败才 SaveCameraInfo。
   - 写当前工位位置信息并对所有工位 SavePosInfo；若有失败信息则再次全部 DestroyCamera 并返回 FALSE（对话框不关，:534-551）。
4. 取消：恢复旧 SN 和位置信息并落盘（:1386-1411）。
5. 采集测试：按选中 SN `InitFromSerial`+Grab，回调里 Bayer BG8/GB8/RG8/GR8 → `cpBayerFilter::Bayer2RGB24`，灰度直接用（:1499-1534）；采集期间禁用确定/取消。

### 8. 运行信息窗口（CDlgOperationInfo）
- 独立 UI 线程创建（OperationInfoUiThread.cpp:21-34；主窗口先设引用再 CreateThread，VisionASMDLG.cpp:4441-4451）。
- 报警一行格式（vsBaseVisionAlign.cpp:50185-50189）：`MM/DD hh:mm:ss:mmm*类型*内容*错误码`，错误码 "0" 不记；队列超过 `MAXWARNINGCOUNT=1000` 时丢最旧；写文件时不带时间。列表 4 列：时间/类型/描述/错误码。
- 操作日志：`g_opLogFile.GetOperationLogInfo`，'-' 分隔取前 3 段；500 ms 定时器轮询（:1110、:1127-1146）。
- 报警刷新靠 `WM_UPDATE_WARNING_INFO`（wParam=工位号），仅当前显示工位、未勾“停止刷新”、非清空中、报警页时刷新（:973-991）。
- 增量刷新：列表满且新旧条数相同，用 CheckChange 求新队列首条在旧队列的位置 nPos，删头 nPos 条、尾部补 nPos 条（:511-531）。
- 错误码页：`CErrCodeInfo::GetErrCodeList(vErr, vStr, 语言)` 列出全部码（:149-160）。

### 9. 权限树（CDlgAuthorizeSet）与各页 UpdateDlgByAuthorize
- 数据：`vsConfig->m_cTreeAuthorizeManagement`（CTree<CPermissionEntries*>）。节点字段：m_StrName、m_nIndex、m_bGroup、m_bEnable、m_bShow、m_bEnableAllowSet、m_bShowAllowSet；显示名优先 `m_MapAuthorizeItem[m_nIndex]` 的字符串资源（:199-203）。
- 非分组节点且允许设置时，挂“启用”“显示”两个勾选叶，item data = 在 `m_vpItemCheck`（bool* 表）中的 1 基序号（:226-264）。
- 点击勾选框时（NM_CLICK 早于状态翻转），新值 = !当前勾选，写回 bool 并联动子/父（:282-312）。
- 消费端：`vsConfig->GetCheckedByItem(权限项, 树, 名称, show, enable)` 找到即对整个分组框显隐/启停。本分片用到：eCommAuthorize_CommDelaySet（通信选项）、eCommAuthorize_CommTypeSet、eCommAuthorize_OtherSet（通信类型）。

### 10. 其它
- 工位拷贝 CDialogCopyWS：模板类型 6 选（对象/目标/标定对象/标定目标/检测/虚拟对象），目标工位最多 6 个，当前工位禁用；调用方把当前产品的所选模板拷到各目标工位**各自的当前产品**（DlgSysKindAlignView.cpp:6526-6573）。
- 产品重命名：`GetLength()>32` 拒绝（MBCS 字节数，约 16 个汉字），空名拒绝，**不查重名**（:66-75、:77-109）。
- CComboBoxColor：资源统计页用的“色块下拉”，颜色按项文本查 map。

## 接口与调用关系
- 调用出去：
  - `vcBaseVisionAlign`：SetCommOptionInfo、GetVSconfig、Get/SetParamCommRegAddr、SetParamToXYDCommProtocol、UpdateCommTool、ChangeCommType、GetShareCommInfoArray/GetShareCommType/GetSysPlatformIndex/GetVisionAlignOther、GetSysPlatformInfo、ManualTriggerCmd、Get/SetCameraParam、Get/SetPosInfo、DestroyCamera/InitCamera/UpdateCameraStatus/SaveCameraInfo/SavePosInfo、DestroyPreShareCamera/UninitPreShareCamera/ReCreateInitCameras、SetMainWnd、Set/GetPosDisplay、Grab/Freeze/IsPosCamera*、GetTotalCalibData、GetWarningInfo/ClearWarningInfo/GetWarningInfoFilePath。
  - `CVisionASMConfig`：m_CommParamInfo[]、m_cTreeAuthorizeManagement、m_MapAuthorizeItem、GetCheckedByItem、DefaultAuthorizeSet。
  - `CLightController`：GetInstance、IsOpen、GetIntensityRange、SetChannelIntensityValue。
  - `scPTGrab2`：GetBusCameraCount、EnumerateBusCameras、InitFromSerial、Grab、Freeze、GetCamPixelFormat；`cpBayerFilter::Bayer2RGB24`。
  - 算法库 sfDistance*；`CCmdRemarkRes`（CmdRemark.xml）；`CErrCodeInfo::GetErrCodeList`；`g_opLogFile`；`g_vsLanguage`；`CDlgSysEnvironSetting::UpdateControlShow / ChangeCommType / ChangeCommIndex`。
- 被谁调用：CDlgCommParamSetting/CDlgCommTypeSetting/CDlgAuthorizeSet ← DlgSysEnvironSetting.cpp（:597-604、:697-717）；CDlgCommRegAddrSetting ← DlgSysSerialCommSetting.cpp:1665、DlgSysSocketCommSetting.cpp:1922；CDlgSysBaseCommSetting ← 串口/网口/通信设置页派生；CDlgManualTriggerCmd ← DlgVisionRunAlignInfo.cpp:3303；CDlgLightCtrlSetting、CDlgManualMeasure ← DlgSysImgRoiParam.cpp:2579 / 1980；CDlgSetCameraSerial ← VisionASMDLG.cpp:1199；CDlgOperationInfo ← OperationInfoUiThread.cpp、VisionASMDLG.cpp；CDialogCopyWS ← DlgSysKindAlignView.cpp:6526；CDlgProductRename ← DlgSysKindAlignSetting.cpp、DlgSysKindAlignView.cpp；CComboBoxColor ← DlgSysResStatistics.h。

## 复刻要点
1. **倍率与取整**：X/Y/θ 单位幂缺省 4/4/5，界面下限 1；寄存器值 = 四舍五入（半数远离零）的 v·10^n；Fast 文本固定长度 = 符号 + 10 位补零。PLC 程序依赖这些，必须同值同算法。
2. **数据长度类型**：1 = 固定长度，0 = 变化长度（以 PackParam 和界面为准，忽略两处互相矛盾的注释）。
3. **协议枚举值**：配置文件里存的是枚举值（0/2/11/13/21/22/31/33/34/41/51/61-65/71），不是下拉序号；富士 SPH 现行值 71。寄存器存储区 0/1/2 = D(DM)/EM(ZR)/ZF，只有 62/65（DM/EM/ZF）与 34（D/ZR）允许非 0，其余强制 0。
4. **单/双字**：缺省双字（TRUE）；高低字交换开关单独在寄存器地址页。
5. **读写块上限** ≥2，缺省 200；CIM 上传缺省地址 5000/5100/…/5700；读相机轴 2000；跨工位对象 1000；在线补偿 300；XML 键名照抄（含拼错的 `HightLowerChange`、`RegiterType`）。
6. **手动指令 = Fast 文本帧** `STX 指令 P1 P2 ETX`，空格分隔，只在通信 0 处理；手动期间停 PLC 轮询；V 系列按钮实际发 F 前缀。
7. **改了就生效**：通信选项、通信类型、光源亮度都是即时下发；寄存器地址页、相机通道页要“确定”才生效；光源取消靠重新 OpenConnect 回滚。
8. **相机 SN 校验**：非共享系统全局唯一；共享系统仅工位内唯一，跨工位同 SN 自动成为“源/目标”共享；初始化错误码位定义照抄（bit i、0x80000000、0x40000000）。
9. 手动测量比例取 H[0]（只在无旋转时等于 mm/px），复刻时建议用 √(h0²+h3²) 但需另设开关以兼容旧行为。
10. 报警行格式 `MM/DD hh:mm:ss:mmm*类型*内容*错误码`，上限 1000 条，错误码 "0" 不记。

## 疑点与缺陷
1. `DlgManualMeasure.cpp:9` `const long EPSINON = 0.0000001;` 截断为 0，判“重合”实为 d==0。
2. `DlgManualMeasure.cpp:666` 停止采集时改的是 `IDC_BTN_LIVE_GRAB` 的文字，本对话框没有该控件，GetDlgItem 返回 NULL → 空指针崩溃风险。
3. `DlgManualMeasure.cpp:468` `bSuccess` 未初始化，default 分支后读取未定义值。
4. `DlgManualMeasure.cpp:1241` 标定比例只取 h[0]，平台有旋转时偏小（h0 = s·cosθ）。
5. `DlgCommTypeSetting.cpp:655` 守卫 `nSel<0 && nSel>=size` 永假；nSel=-1 时 `.at(-1)` 抛 out_of_range。
6. `DlgCommTypeSetting.cpp:265` `m_pParent->UpdateControlShow` 未判空（:670 处判了）。
7. `DlgCommParamSetting.cpp:28` 构造里清的是基类 `m_pParentWnd`，自己的 `m_pParent` 未初始化；软键盘分支直接 PostMessage 给它。
8. `DlgCommRegAddrSetting.cpp:14-45` 未初始化 m_bSysKeyboardEnabled/m_pVisionASM/m_pParent/m_nOnlineOffsetDataRegAddr；对话框 m_nObjAddr 初值 0 而结构缺省 1000（被 UpdateDlgData(FALSE) 覆盖，无实害）。
9. `DlgManualTriggerCmd.cpp:13-17` 构造只设 m_nLanguage；m_pParentWnd/m_pVisionASM/m_bKeyboardEnable 靠调用方设置（DlgVisionRunAlignInfo.cpp:3304-3307），m_bKillFocusEnabled 从不初始化（也无人读取）；软键盘分支经 `m_pParentWnd->m_pParent` 二级指针发消息。VALG 按钮只发 P1，P2（多目标索引/下料补偿）无法用固定按钮给，只能走“触发”自由参数。
10. `CmdRemark.xml` VSPE / VWLD 两行属性写坏（`EnParam2=" PosIndex"" EnParam2="EnRemark=`），XML 解析器若严格会整文件失败，说明表变空。
11. `DlgSetCameraSerial.cpp:61` 析构 delete[] `m_paulOldPosInfo`，构造未置 NULL（OnInitDialog 前销毁会崩）；`:1090` `delete pPTCameraInfo` 应为 delete[]；`:2023` 位置 6 的日志写成“位置5”。
12. `DlgSetCameraSerial.cpp:1399/1409` 取消时在循环内反复 SaveCameraInfo / SavePosInfo（功能对，效率差）。
13. `DlgOperationInfo.cpp:98` 工位下拉“工位%d”从 0 编号，而 UpdateCurDlgLanguage 用 i+1；`InitDlgItem` 不防重入，若再经 `COperationInfoUiThread::InitDlgItem`（OperationInfoUiThread.cpp:87-90，主窗口当前未调用）二次调用会重复加下拉项与列。`SetParentWnd(CDlgVisionRun*)` 只声明未定义；`m_pParentDlg` 构造未初始化，`SetParentWndPointer` 首次返回野指针。
14. `DlgAuthorizeSet.cpp:347-369` 恢复默认后 `m_vpItemCheck` 不清空，旧 bool* 留存且序号继续增长；`IsCheckState` 无定义。展开按钮文字硬编码中文。
15. `DlgLightCtrlSetting.cpp:102-110` 控制器单选 ID 数组固定 8 个，依赖 MAXLightControl==8。
16. `DlgCommRegAddrSetting.cpp:388` 与其它页的 SetGroupBoxStatus 判“在框内”口径不一（这里要求左上与右下都在框内，CommParamSetting 只要一角在内）。
17. DEAD 文件 `DlgPatterCornerMulCircleSearchTool.cpp:555-558` 混淆阈值越界时错把接受阈值改成 0.8；`:178-179` 同一编辑框挂了两个 SETFOCUS 处理。
18. `BtnST.cpp:1464-1467` SetIcon 的 BTNST_DISABLETYPE_NORMAL 分支缺 break 直接落入 default，且对 HICON 做 MAKEINTRESOURCE（第三方改动遗留）。
