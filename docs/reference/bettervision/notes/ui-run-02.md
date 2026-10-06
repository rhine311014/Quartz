# ui-run-02 系统设置 / 通信 / 日志 / 光源 / 资源监控 / 登录密码 / 运行界面头

> 分片范围：`VisionASM10/` 下 DlgSysCommSetting、DlgSysDataRecord、DlgSysEnvironSetting、DlgSysOption、DlgSysOptionLightSetting、DlgSysOptionSetting、DlgSysRegister、DlgSysResStatistics、DlgSysSerialCommSetting、DlgSysSocketCommSetting、DlgSysStatusInfo、DlgSystemInfo、DlgSysUserLogin、DlgSysUserPasswordSetting 各 .h/.cpp 全文，加 DlgVisionRun.h（仅头文件）。共约 15.7k 行，已逐段全部读完。
> 行号格式：`文件:行`，文件名省略 `VisionASM10/` 前缀；`.h`/`.cpp` 写全。

## 覆盖清单

### DlgSysCommSetting（旧版"通信设置"独立对话框）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 IDD_SYS_COMM_CONFIG=1025 | .h:15 | 对话框资源号 |
| class CDlgSysCommSetting | .h:18-88 | 每个工位一个子页的容器 |
| ::EnableSysKeyboard / SetSysInfoStringsRef（内联） | .h:84-85 | 设屏幕键盘开关 / 语言串表 |
| ::CDlgSysCommSetting | .cpp:21-35 | 构造；m_nCommIndex=0 |
| ::InitDlgItem | .cpp:38-271 | 状态栏、按钮配色、布局；按 m_CommParamInfo[0].m_eCommType 为每工位建串口或网口子页 |
| ::UpdateDialogLanguage | .cpp:273-332 | 按 LANGID 读 Language\ENG/CHT/CHS.xml 替换控件文字 |
| ::DoDataExchange | .cpp:334-347 | DDX：按钮、工位单选 |
| MESSAGE_MAP | .cpp:350-357 | 4 个工位单选→OnPlatformChange |
| ::OnInitDialog | .cpp:362-371 | 调 InitDlgItem+语言 |
| ::OnPlatformChange | .cpp:373-396 | 显示所选工位子页 |
| ::DestroyWindow | .cpp:398-428 | 释放状态栏、图标、子页 |
| ::UpdateStatusBar | .cpp:430-435 | 状态栏图标+两段文字 |
| ::OnOK | .cpp:437-446 | 每工位子页 UpdateDlgData(TRUE)+SaveCommInfo() |
| ::OnCancel | .cpp:448-456 | 每工位 LoadCommInfo() 回滚 |

### DlgSysDataRecord（日志/存图页）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysDataRecord | .h:16-188 | 日志设置子页 |
| ::EnableSysKeyboard / SetSysInfoStringsRef / SetParentWnd（内联） | .h:71-73 | 注入 |
| ::CDlgSysDataRecord | .cpp:23-94 | 构造，默认值（见原理 §4） |
| ::UpdateDialogLanguage | .cpp:96-157 | g_vsLanguage.LoadWindowRes |
| ::DoDataExchange | .cpp:159-203 | 控件↔成员；起始小时 DDV 0..23 |
| MESSAGE_MAP | .cpp:206-252 | 消息表 |
| ::OnInitDialog | .cpp:257-314 | 填 4 个组合框，权限刷新，载入数据 |
| ::UpdateDlgData | .cpp:316-490 | 成员↔SysDataRecord 双向映射 + 控件显隐 |
| ::GetSysDataRecord / SetSysDataRecord | .cpp:492-500 | 取/设结构 |
| ::PreTranslateMessage | .cpp:502-510 | 吞 Alt+F4、Esc、Enter |
| ::OnEnSetfocusEditSaveFailedImageNum / Kill… | .cpp:513-548 / 551-560 | NG 图数量，钳位 0..500 |
| ::OnBnClickedCheckImageSave | .cpp:563-577 | 存 NG 图勾选，写操作日志 |
| ::OnBnClickedCheckAlignerSearchPltfmInfo | .cpp:580-592 | 流程日志勾选 |
| ::OnBnClickedCheckCommunication | .cpp:595-607 | 通信日志勾选 |
| ::OnEnSetfocusEditDataRecordTimeNum / Kill… | .cpp:610-631 / 633-642 | 保留目录数 ≥1 |
| ::OnBnClickedCheckDataRecordTime | .cpp:644-666 | 按时间存图开关，联动控件 |
| ::OnEnSetfocusEditDiskSpaceMaxUsePercent / Kill… | .cpp:668-689 / 691-709 | 磁盘上限 %，钳位 |
| ::SetPlatformIndex | .cpp:711-714 | 记工位号（拼路径用） |
| ::OnBnClickedBtnSetLogPath | .cpp:718-772 | 选目录，禁 C 盘，追加 \VSLog\WS<n> |
| ::OnBnClickedChkCustomLogPath | .cpp:775-793 | 自定义路径开关 |
| ::OnCbnSelchangeCmbImageFormat | .cpp:796-815 | 仅 JPEG 显示质量 |
| ::OnEnSetfocusEditQuality / Kill… | .cpp:818-838 / 841-858 | JPG 质量 1..100 |
| ::SetGroupBoxStatus | .cpp:861-898 | 组框内子控件批量启用/显隐（左上或右下角落入即算） |
| ::UpdateDlgByAuthorize | .cpp:900-1010 | 按权限树刷新 5 个组 |
| ::OnBnClickedCheckSaveVdbFile | .cpp:1013-1036 | 存 VDB 勾选 |
| ::OnEnSetfocusEditSaveVdbNum2 / Kill… | .cpp:1039-1074 / 1077-1086 | VDB 最大数 0..500 |
| ::OnSetfocusEditSaveAllImageNum / OnKillfocus… | .cpp:1089-1119 / 1122-1132 | 全部图数量 0..500 |
| ::OnBnClickedCheckAllImageSave | .cpp:1135-1152 | 存全部图勾选 |
| ::OnBnClickedRaRecordByHour | .cpp:1153-1167 | 按小时/按天单选 |
| ::OnEnKillfocusEditStartHourByDayRecord / Setfocus… | .cpp:1168-1176 / 1177-1200 | 按天起始小时 0..23 |
| ::OnSetfocusEditVdbQuality / OnKillfocus… | .cpp:1203-1224 / 1227-1249 | VDB 内 JPG 质量 1..100 |
| ::OnSelchangeCmbVdbFormat | .cpp:1252-1273 | VDB 内图片格式联动 |
| ::OnEnSetfocusEditVdbQuality2 / Kill… | .cpp:1276-1296 / 1298-1314 | 压缩质量 1..100 |
| ::OnCbnSelchangeCmbVdbFileFormat | .cpp:1316-1358 | VDB 文件格式联动 |
| ::OnCbnSelchangeComboCompressType | .cpp:1360-1376 | 压缩方式联动 |
| ::OnBnClickedCheckEnableCustomParam | .cpp:1378-1390 | 自定义线宽字号开关 |
| ::OnEnSetfocusEditLineWidth / Kill… | .cpp:1392-1412 / 1414-1430 | 线宽 1..5 |
| ::OnEnSetfocusEditFontSize / Kill… | .cpp:1432-1452 / 1454-1470 | 字号 5..30 |
| ::OnEnSetfocusEditLabelFontSize / Kill… | .cpp:1472-1492 / 1494-1510 | 标签字号 5..30（控件隐藏） |
| ::OnEnSetfocusEditThreadSaveVdbImageCacheCount / Kill… | .cpp:1513-1533 / 1536-1556 | 线程存 VDB 缓存数 |
| ::OnBnClickedChkThreadSaveVdbImageEnable | .cpp:1559-1573 | 线程存 VDB 开关 |

### DlgSysEnvironSetting（"系统设置"主框，7 个页签）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 MaxPlatformNum=6 | .h:10 | 最多 6 工位按钮 |
| class CDlgSysEnvironSetting | .h:37-163 | 主框；持有各子页与 m_SysOptionConfig 副本 |
| ::EnableSysKeyboard / SetSysInfoStringsRef（内联） | .h:135-136 | 注入 |
| ::CDlgSysEnvironSetting | .cpp:22-53 | 构造；当前工位=m_nPlatformDispIdx-1；LoadSystemOption |
| ::~CDlgSysEnvironSetting | .cpp:55-58 | 空 |
| ::InitDlgItem | .cpp:60-741 | 建状态栏、图像显示、十字、全部子页（见 §1） |
| ::MoveDlgItem | .cpp:743-938 | OnSize 时重排所有子页 |
| ::OnGuiDisplayDragStop | .cpp:940-967 | 拖十字后写 ImageRoi.m_dCrossX/Y |
| ::OnGuiDisplayMouseMove | .cpp:969-1008 | 状态栏显示像素坐标与 RGB |
| ::UpdateStatusBar | .cpp:1010-1015 | 状态栏 |
| ::UpdateDialogLanguage | .cpp:1017-1077 | LoadWindowRes |
| ::DoDataExchange | .cpp:1079-1104 | 工位单选、页签单选 |
| MESSAGE_MAP | .cpp:1106-1128 | 消息表 |
| ::OnInitDialog | .cpp:1133-1159 | 自定义工位名、权限页签显隐、铺满视图区 |
| ::OnSelchangeTab | .cpp:1161-1264 | 全部注释，仅置 *pResult=0 |
| ::OnPlatformChange | .cpp:1266-1576 | 切工位：旧工位各页提交到内存，新工位各页载入 |
| ::DestroyWindow | .cpp:1578-1698 | 释放子页，恢复各对位工具主窗口 |
| ::OnOK | .cpp:1700-1876 | 提交并全部落盘、重设日志路径与删目录线程 |
| ::OnCancel | .cpp:1878-2014 | 全部从文件重载并重新初始化通信 |
| ::PreTranslateMessage | .cpp:2016-2024 | 吞 Alt+F4/Esc/Enter |
| ::OnSize | .cpp:2026-2032 | 调 MoveDlgItem |
| ::OnBnClickedRadioEnviron | .cpp:2034-2168 | 页签切换显隐+操作日志 |
| ::OnBnClickedRadioEnvironCam/Comm/Platform/Log/SearchTool | .cpp:2170-2197 | 转调 OnBnClickedRadioEnviron |
| ::UpdateControlShow | .cpp:2199-2217 | 转给当前工位通信子页 |
| ::ChangeCommType(CommType) | .cpp:2219-2328 | 全部注释，恒返回 TRUE |
| ::ChangeCommType(CommType,int) | .cpp:2330-2443 | 改串口/网口：重建子页并同步共享通信目标工位 |
| ::ChangeCommIndex | .cpp:2445-2478 | 通信 1/通信 2 切换 |
| ::OnBnClickedRadioEnvironAuthorizeset / Layout | .cpp:2480-2489 | 转调 |
| ::OnDisplaychange | .cpp:2492-2497 | 分辨率变化重算视图区 |
| ::OnTimer | .cpp:2500-2510 | 定时器 1：FitImage 一次 |

### DlgSysOption（"选项"主框）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysOption | .h:11-88 | 基础设置 + 光源设置两页 |
| IMPLEMENT_DYNAMIC | .cpp:14 | — |
| ::CDlgSysOption / ~ | .cpp:16-38 / 40-42 | 构造时 LoadSystemOption，失败用默认 |
| ::DoDataExchange | .cpp:44-53 | — |
| MESSAGE_MAP | .cpp:56-64 | — |
| ::InitDlgItem / DeInitDlgItem | .cpp:70-77 / 80-84 | 建/拆 |
| ::InitUIStyle | .cpp:86-124 | 按钮样式 |
| ::CreateOptionDialog / DestroyOptionDialog | .cpp:127-149 / 150-166 | 建两个子页 |
| ::CreateDlgLayout / DestroyDlgLayout | .cpp:169-262 / 265-291 | CLayout 布局 |
| ::OnInitDialog | .cpp:294-306 | 铺满视图区 |
| ::PreTranslateMessage | .cpp:309-314 | 透传 |
| ::OnBnClickedOk | .cpp:317-356 | 收集两页，切系统提示，重连光源，落盘 |
| ::OnBnClickedCancel | .cpp:359-367 | 用旧光源配置重连（回滚实时调光） |
| ::OnBnClickedBtnApply | .cpp:370-373 | 空 |
| ::OnBnClickedRdOptBaseSetting | .cpp:376-406 | 页切换 |
| ::OnDestroy / OnSize | .cpp:409-415 / 418-439 | — |
| ::UpdateDlgByAuthorize | .cpp:441-463 | 光源页权限（只看工位 0 的权限树） |

### DlgSysOptionLightSetting（光源控制器页）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysOptionLightSetting | .h:9-105 | 8 路控制器 × 8 通道 |
| ::EnableSysKeyboard（内联） | .h:23 | — |
| ::ctor / dtor | .cpp:15-24 / 26-28 | — |
| ::DoDataExchange | .cpp:30-86 | 8 滑条、8 名称等 |
| MESSAGE_MAP | .cpp:89-116 | — |
| ::OnInitDialog | .cpp:122-134 | 初始化并载入控制器 0 |
| ::PreTranslateMessage | .cpp:137-142 | 透传 |
| 光源类型枚举注释 | .cpp:145-155 | 厂家编码 |
| ::InitDlgItem | .cpp:156-203 | 类型、通信、COM、波特率组合框 |
| ::UpdateDlgData(int,bool) | .cpp:206-312 | 某控制器参数 ↔ 控件 |
| ::GetSystemOptionLightConfig / Set… | .cpp:315-319 / 321-324 | 取（先提交当前页）/设 |
| ::UpdateShowStatus | .cpp:326-420 | 按启用/已连接/通道数/通道开关刷新控件 |
| ::OnBnClickedRdLightControl1 | .cpp:422-433 | 切控制器：提交旧、载入新 |
| ::OnCbnSelchangeComboLightType | .cpp:436-473 | 换类型→改亮度范围 |
| ::OnCbnSelchangeComboCommType | .cpp:476-493 | 串口/网口控件显隐 |
| ::OnBnClickedBtnOpen | .cpp:496-592 | 打开/关闭连接，查重 |
| ::OnBnClickedChkEnable | .cpp:595-601 | 启用控制器 |
| ::OnVScroll | .cpp:604-686 | 拖滑条实时下发亮度 |
| ::OnBnClickedBtnOpenAll | .cpp:689-701 | 全部通道开 |
| ::OnBnClickedBtnOpenChannel1..8 | .cpp:704-773 | 单通道开关切换 |
| ::UpdateDlgByAuthorize | .cpp:775-843 | 权限 |
| ::SetGroupBoxStatus | .cpp:845-882 | 组框批量（两角都在框内才算） |
| ::OnBnClickedBtnCloseAll | .cpp:885-897 | 全部通道关 |
| ::OnEnSetfocusEditPort / OnEnKillfocusEditPort | .cpp:900-921 / 923-935 | 端口；<0 回退 |
| ::OnSetfocusIpaddress | .cpp:937-982 | 屏幕键盘逐段输 IP |

### DlgSysOptionSetting（基础设置页）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysOptionSetting | .h:21-193 | — |
| ::SetSysInfoStringsRef（内联） | .h:83 | — |
| ::ctor | .cpp:25-99 | 默认值；自定义工位名"工位%d" |
| ::SetSystemOptionConfig / GetSystemOptionConfig | .cpp:102-124 / 126-130 | 设置/取回（先 UpdateDlgData(TRUE)） |
| ::UpdateDialogLanguage | .cpp:132-192 | LoadWindowRes |
| ::DoDataExchange | .cpp:194-236 | — |
| MESSAGE_MAP | .cpp:239-277 | — |
| ::OnInitDialog | .cpp:282-310 | 记下组合框旧文本供操作日志 |
| ::InitDlgItem | .cpp:312-420 | 组合框内容、系统选择列表 |
| （MoveDlgItem 已注释） | .cpp:422-453 | — |
| ::UpdateDlgData | .cpp:455-589 | 控件 ↔ CSystemOptionConfig |
| ::OnOK | .cpp:591-642 | 整体 #if 0，空 |
| ::PreTranslateMessage | .cpp:644-651 | 吞 Alt+F4/Esc/Enter |
| ::IsStringNumerical | .cpp:653-675 | 数字串判断 |
| ::InitPlatformModeShow | .cpp:677-700 | 6 种工位布局预览 |
| 通信超时 Setfocus/Kill | .cpp:702-728 / 730-739 | ≥0 |
| 重发次数 Setfocus/Kill | .cpp:741-767 / 769-778 | ≥0 |
| XY 单位幂 Setfocus/Kill | .cpp:780-806 / 808-817 | ≥1 |
| θ 单位幂 Setfocus/Kill | .cpp:819-845 / 847-856 | ≥1 |
| ::OnBnClickedCheckSysKeyboard | .cpp:858-870 | 日志 |
| ::OnSize | .cpp:872-878 | 空 |
| ::OnBnClickedBntRegister | .cpp:880-911 | 打开注册框 |
| 发送延时 Kill/Setfocus | .cpp:913-922 / 924-950 | ≥0 |
| ::OnBnClickedBtnSystemInfo | .cpp:952-966 | 打开系统信息框 |
| ::OnBnClickedRadioChineseSimplified | .cpp:968-981 | 语言单选日志 |
| ::OnBnClickedCheckCameraSnSetting | .cpp:983-995 | 日志 |
| 4 个 OnCbnSelchange…（显示模式/命令记录/数据长度类型/系统） | .cpp:997-1060 | 仅写操作日志 |
| ::OnBnClickedCheckMainframeSetAlignParam | .cpp:1062-1074 | 日志 |
| （OnBnClickedCheckShowProductInfo 注释，.h:137 声明无定义） | .cpp:1076-1088 | — |
| ::OnBnClickedCheckShowSepTargetPos | .cpp:1090-1102 | 日志 |
| ::OnBnClickedCancel | .cpp:1104-1113 | 日志+取消 |
| ::OnBnClickedBtnCrossSetting | .cpp:1115-1137 | 目标/对象十字样式框 |
| ::OnBnClickedCheckChangeToUm / OnBnClickedChkChangesizeToUm | .cpp:1139-1159 | 日志 |
| ::OnBnClickedBtnSysResStatistics | .cpp:1161-1169 | 打开资源统计框 |
| ::OnDestroy | .cpp:1171-1195 | 释放布局预览 |
| ::SetGroupBoxStatus | .cpp:1197-1234 | 组框批量（AND） |
| ::UpdateDlgByAuthorize | .cpp:1236-1306 | 8 个权限项 |
| 登录有效时间 Kill/Setfocus | .cpp:1309-1320 / 1323-1349 | 0..3600 s |
| ::OnDisplaychange | .cpp:1351-1356 | — |
| ::OnBnClickedButtonWsRename | .cpp:1357-1379 | 工位自定义名框 |

### DlgSysRegister（软件注册，空壳）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysRegister | .h:11-53；内联 .h:31-32 | — |
| IMPLEMENT_DYNAMIC / ctor / dtor | .cpp:13 / 15-25 / 27-29 | ID 默认 "16100" |
| ::DoDataExchange / MESSAGE_MAP | .cpp:31-36 / 39-45 | — |
| ::OnEnSetfocusEditCode | .cpp:54-76 | 键盘输入注册码（明文写日志） |
| ::OnBnClickedBtnRegister | .cpp:79-104 | 函数体全注释 |
| ::OnEnSetfocusEditId | .cpp:108-131 | — |
| ::OnInitDialog / UpdateDialogLanguage | .cpp:134-153 / 156-159 | — |
| ::OnBnClickedOk / Cancel | .cpp:161-175 / 178-185 | 仅日志 |

### DlgSysResStatistics（系统资源统计）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysResStatistics | .h:10-77；内联 .h:23-24 | — |
| ::ctor / dtor | .cpp:13-27 / 29-31 | — |
| ::DoDataExchange / MESSAGE_MAP | .cpp:33-45 / 48-64 | — |
| ::SetParent | .cpp:66-73 | 取主框的 CSystemStatusInfo |
| ::IsStringNumerical | .cpp:76-98 | — |
| ::UpdateDialogLanguage / InitDlgItem | .cpp:100-104 / 106-119 | 1 s 定时刷新 |
| ::UpdateDlgData | .cpp:121-227 | 阈值 ↔ 配置 |
| ::OnInitDialog / OnCancel / OnOK / OnDestroy / OnTimer | .cpp:229-281 | — |
| ::UpdateSystemResourceInfoText | .cpp:283-485 | 读 CPU/内存/磁盘/句柄/GDI 并红绿着色 |
| ::OnBnClickedCheckGetSysResourceUse | .cpp:489-556 | 只 UpdateData |
| CPU/内存/磁盘/句柄/GDI 阈值 Setfocus+Kill | .cpp:559-872 | 校验与范围（见 §6） |
| ::OnCtlColor | .cpp:875-907 | 全注释 |
| ::CacuFunc（静态线程） | .cpp:908-926 | 1 s 循环统计；实际未启动 |
| ::OnBnClickedChkThreValid | .cpp:929-996 | 阈值控件启用 |

### DlgSysSerialCommSetting（串口子页）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysSerialCommSetting | .h:18-134 | 继承 CDlgSysBaseCommSetting |
| ::ctor | .cpp:22-46 | 寄存器首址 "100"、临时区 "200"、双字模式 |
| ::InitDlgItem | .cpp:49-226 | 组合框；PLC 协议才显示寄存器区 |
| ::ThreadReceiveData（静态） | .cpp:228-248 | 10 ms 轮询收数据 |
| ::UpdateReceiveData | .cpp:250-325 | 显示接收区 |
| ::UpdateDlgData | .cpp:327-526 | 控件 ↔ vcSerialCommInfo |
| ::UpdateDialogLanguage | .cpp:528-588 | — |
| ::DoDataExchange / MESSAGE_MAP | .cpp:590-619 / 622-654 | — |
| ::OnInitDialog | .cpp:659-703 | 起接收线程 |
| ::OnButtonCloseComm | .cpp:705-755 | 打开/关闭串口 |
| ::OnButtonManualsend | .cpp:757-834 | 手动发送 |
| ::OnButtonCleanRxdata / CleanTxdata / OnSetfocusEditTxdata | .cpp:836-880 | — |
| ::DestroyWindow | .cpp:882-905 | 停线程 |
| 7 个 OnSelchange…（口/波特率/校验/数据位/停止位/命令终止符/通信终止符） | .cpp:908-1146 | 每改一项立即重开串口 |
| ::PreTranslateMessage | .cpp:1148-1156 | — |
| ::ReportCommStatus | .cpp:1158-1161 | 空 |
| ::TestReceiveCommRepeat | .cpp:1163-1179 | 3000 ms 等回复 |
| ::TestIsSuccessReceived | .cpp:1181-1222 | 发→等→判 |
| ::OnKillfocusEdtSerialRegAddress / OnSetfocus… | .cpp:1225-1228 / 1231-1253 | — |
| ::OnEnSetfocusEditReadRegAddrValue / WriteRegAddrValue / WriteRegValue | .cpp:1269-1330 | — |
| ::OnBnClickedButtonReadReg | .cpp:1333-1400 | 读 1 个寄存器测试 |
| ::OnBnClickedButtonWriteReg | .cpp:1403-1460 | 写 1 个寄存器测试 |
| ::OnEnKillfocusEditReadRegAddrValue / Write… | .cpp:1463-1494 | 双字须偶地址 |
| ::OnKillfocusEdtTempRegAddress / OnSetfocus… | .cpp:1496-1520 | — |
| ::UpdateCommStatus | .cpp:1523-1526 | 空 |
| ::UpdateControlShow | .cpp:1529-1581 | 共享目标工位禁寄存器测试 |
| ::UpdateDlgByAuthorize | .cpp:1623-1660 | eCommAuthorize_ParamSet |
| ::OnBnClickedBtnOtherSetting | .cpp:1662-1672 | 打开寄存器地址设置框 |
| ::UpdateShareDlgData | .cpp:1674-1708 | 从源工位复制串口参数 |
| ::ShowShareCommControl | .cpp:1710-1742 | 双通信共享时锁控件 |

### DlgSysSocketCommSetting（网口子页）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysSocketCommSetting | .h:17-131 | — |
| ::ctor | .cpp:25-53 | 端口 "5000"、客户端、首址 "100"、临时 "200" |
| ::InitDlgItem | .cpp:55-205 | — |
| ::ThreadReceiveData（静态） | .cpp:207-236 | 握手期间跳过接收 |
| ::UpdateReceiveData | .cpp:238-315 | — |
| ::UpdateDlgData | .cpp:317-487 | 控件 ↔ vcSocketCommInfo |
| ::UpdateDialogLanguage / ReportCommStatus | .cpp:489-550 / 552-583 | — |
| ::TestReceiveCommRepeat / TestIsSuccessReceived | .cpp:585-603 / 605-647 | 同串口 |
| ::DoDataExchange / MESSAGE_MAP / OnInitDialog | .cpp:649-676 / 679-713 / 719-743 | — |
| ::OnButtonCloseComm | .cpp:745-820 | 打开/关闭 |
| ::OnButtonManualsend | .cpp:822-912 | 发送并阻塞等回复 |
| ::OnButtonCleanTxdata / Rxdata / OnSetfocusEditTxdata / OnSetfocusEdtPort / OnSetfocusIpaIpaddress | .cpp:914-1033 | — |
| ::DestroyWindow | .cpp:1037-1060 | — |
| ::OnSocketTypeChange | .cpp:1062-1135 | 服务端/客户端切换立即重开 |
| ::OnKillfocusEdtPort / OnKillfocusIpaIpaddress | .cpp:1137-1190 / 1192-1255 | 体全注释 |
| ::OnSelchangeComboCommCmdStopChar / CommStopChar | .cpp:1257-1383 | 只写日志 |
| ::PreTranslateMessage | .cpp:1385-1393 | — |
| ::OnKillfocusEdtRegAddress / OnSetfocus… | .cpp:1396-1437 | 键盘模式下立即生效 |
| ::OnEnSetfocusEditRegWriteValue | .cpp:1454-1474 | — |
| ::OnBnClickedButtonRegRead / RegWrite | .cpp:1477-1541 / 1544-1598 | 寄存器测试 |
| 测试地址 Setfocus/Kill ×2 | .cpp:1601-1687 | 偶地址校验 |
| ::OnKillfocusEdtTempRegAddress / OnSetfocus… | .cpp:1689-1725 | — |
| ::UpdateCommStatus | .cpp:1728-1775 | 按钮/灯/状态栏 |
| ::UpdateControlShow / UpdateDlgByAuthorize | .cpp:1777-1832 / 1873-1917 | — |
| ::OnBnClickedBtnOtherSetting | .cpp:1919-1929 | — |
| ::UpdateShareDlgData / ShowShareCommControl | .cpp:1931-1963 / 1965-1995 | — |

### DlgSysStatusInfo（主界面资源条）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 WM_UPDATE/SHOW/HIDE/QUIT_SYSTEM_RESOURCE_INFO… | .h:4-7 | WM_USER+1100..1103 |
| class CDlgSysStatusInfo | .h:9-43 | — |
| IMPLEMENT_DYNAMIC / ctor / dtor / DDX / MESSAGE_MAP | .cpp:12-36 | — |
| ::WindowProc | .cpp:42-77 | 4 个自定义消息分派 |
| ::SetOwner | .cpp:78-81 | 指向 CSystemStatusInfo |
| ::UpdateSystemResourceInfoText | .cpp:82-191 | Cpu/Mem/Disk 文本，超阈值闪烁 |
| ::OnInitDialog / InitDlgItem | .cpp:194-203 / 204-241 | 三标签宽度 1.1:1.2:2.7 |
| ::OnEraseBkgnd / OnDestroy / DestroyWindow | .cpp:243-265 | OnDestroy 里 PostQuitMessage |

### DlgSystemInfo（系统信息树）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSystemInfo | .h:9-47；内联 .h:25-26 | — |
| IMPLEMENT_DYNAMIC / ctor / dtor / DDX / MESSAGE_MAP | .cpp:11-39 | — |
| ::OnInitDialog / UpdateDialogLanguage | .cpp:45-57 / 59-62 | — |
| （GetSysInfoString 注释） | .cpp:63-80 | — |
| 全局 GetLevelString | .cpp:82-140 | 层级缩进+编号前缀 |
| 全局 GetOpenDir | .cpp:142-155 | 选目录 |
| 全局 GetSystemBuildTime | .cpp:157-172 | exe 修改时间当编译时间 |
| ::UpdateDlgSystemInfoTree | .cpp:178-799 | 生成树与简版文本 |
| ::OnBnClickedBtnSaveSystemInfo | .cpp:801-819 | SaveSystemConfigInfo 到 SysConfigs(ver).xml |
| ::OnBnClickedBtnSaveSimpleSystemInfo | .cpp:822-850 | 写 SimpleSysConfigs(ver).txt |
| ::OnBnClickedOk / Cancel | .cpp:853-875 | 日志 |

### DlgSysUserLogin / DlgSysUserPasswordSetting
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysUserLogin | Login.h:15-72；内联 .h:70-71 | — |
| ::ctor | Login.cpp:22-52 | 一般密码仍为出厂 "123456" 时预填 |
| ::UpdateDialogLanguage / DDX / MESSAGE_MAP / OnInitDialog | Login.cpp:54-162 | 密码最长 16 |
| ::OnBtnResetPassword | Login.cpp:164-181 | 改超级密码（mode 0） |
| ::OnSetfocusEditCode | Login.cpp:183-201 | 密码键盘（明文写日志） |
| ::OnOK | Login.cpp:203-257 | 校验密码定权限 |
| ::PreTranslateMessage / OnCommand | Login.cpp:259-268 / 270-292 | 加速键（已废） |
| ::OnBtnResetPassword2 | Login.cpp:294-311 | 改一般密码（mode 1） |
| class CDlgSysUserPasswordSetting | Pwd.h:15-67；内联 .h:64-65 | — |
| ::ctor / UpdateDialogLanguage / DDX / MESSAGE_MAP / OnInitDialog | Pwd.cpp:23-84 | — |
| ::OnSetfocusEditOldCode / NewCode / NewCodeConfirm | Pwd.cpp:86-153 | 键盘（明文写日志） |
| ::OnOK | Pwd.cpp:155-270 | 校验旧密码、长度 2..16、SHA-256 存盘 |
| ::OnBnClickedCancel | Pwd.cpp:273-280 | — |

### DlgVisionRun.h（仅头，实现在别的分片）
| 项 | 行 | 作用 |
|---|---|---|
| 宏 WM_DLGDESTROY=WM_USER+300、WM_CALCSIZE=WM_USER+301 | .h:13-14 | 销毁非模态窗、算产品尺寸 |
| 前置声明 5 个 Tab 子页 + 2 个标定检查框 | .h:18-26 | — |
| class CDlgVisionRun | .h:28-157 | 每工位运行面板：产品下拉（大/小品种）、Tab（对位信息/对位修正/产品尺寸/通信/折弯检测）、UpdateAlignerProcessInfodResult(AlignExProductIndex,bPickAlign)、UpdateUserType、UpDateRadioShow 等声明 |

## 工作原理

### 1 系统设置主框（CDlgSysEnvironSetting）的结构与提交语义
- **页签编号**（DlgSysEnvironSetting.cpp:1454）：0 相机、1 通信、2 平台、3 日志、4 平台选项、5 布局、6 权限管理。页签 6 仅在 `m_nUsePassWordMode==0`（超级权限）时显示（:1148-1149）。
- **子页一次性全建**（:60-741），按工位存放：平台参数页与中间平台参数页按 `PlatformInfo::GetPlatformType()` 选类（:357-541，XYD 页额外 SetFitPlatformInfo）；通信子页为二维 `m_vpCommSettingDlg[2][工位]`（两条通信通道），按 `vsConfig->m_CommParamInfo[ch].m_eCommType` 选串口/网口（:627-669）；通信类型页、权限页每工位一个；相机 ROI、日志、平台选项、通信选项、布局页只有一个，切工位时换数据源。
- **切工位**（OnPlatformChange :1266-1576）：先把旧工位各页 UpdateDlgData(TRUE) 写回对位对象**内存**（SetPlatformInfo、SetCamPlatformInfo、SetFitPlatformInfo、SetMidPlatformInfo、SetSysDataRecord、SetDlgSearchToolData、SetAlignerTypeInfo、SetPlatformOptionInfo、SetPlatformLayoutInfo），再给新工位载入；相机正在采集时冻结旧工位全部相机、在新工位开 `GrabPosCamera(index)`（越界回 0）（:1279-1290）；最后 `SetTimer(1,10)` 让图像自适应（:1575, :2500-2510）。
- **确定**（OnOK :1700-1876）：只提交"当前工位"各页到内存，然后**对所有工位**依次 FreezeAllCameras 并调用 14 个 Save*（相机、作业相机、ROI、平台、相机平台、拟合平台、中间平台、日志、搜索工具、平台选项、通信选项、布局、权限、对位类型），期间 `m_bExecuteGitCommit=FALSE`，最后置 TRUE 再 SaveCommInfo（:1780-1801）——即把一次"确定"压成一次配置版本提交。随后按 `m_bDataRecordTime`：关→`UpdateDataRecordTxtAddr()` 并挂起删目录线程；开→`UpdateDataRecordTxtAddrTime()` 并恢复线程（:1806-1831）；最后各工位 `UpdateShareCamTransferSame()`。
- **取消**（OnCancel :1878-2014）：所有工位 Load* 全部重读、刷新相机状态、重设各位置 ROI（触发旋转镜像恢复），然后 `LoadCommInfo → ReInitComm(0) → SetParamCommRegAddr(0, GetParamCommRegAddr(0)) → SetParamToXYDCommProtocol(0)`；若 `m_bEnableMultiComm` 再对通道 1 做一遍；`InitAlignTool()`；主框 `m_SysOptionConfig.LoadSystemOption()`（回滚光源）。
- **十字线标定辅助**：显示区上有一个绿色十字 `ViewGuiCross0`（:252-259），拖动结束把中心写入 `ImageRoi.m_dCrossX/Y`（显示 `%.01f`）并立即 `SetImageROIParam(相机号)`（:940-967）。鼠标移动在状态栏第 4 段显示 `(x,y) (R,G,B)`，越界显示 0（:969-1008）。
- **通信类型变更**（ChangeCommType :2330-2443）：只接受 eSocket/eSerial；销毁并重建该工位该通道子页；再遍历所有工位，凡 `GetVisionAlignOther()==当前工位` 且自身是 `eShareCommTar` 的，调用其 `ChangeCommType(type, ch)`、重建子页、并把 `m_CommParamInfo[ch]` 整体从源工位复制过去。
- **通道切换**（ChangeCommIndex :2445-2478）：隐藏另一通道页前先 UpdateDlgData(TRUE) 保存，再载入并刷新目标通道；通道 1 页始终调用 `ShowShareCommControl()`。

### 2 串口/网口通信子页
**串口参数**（DlgSysSerialCommSetting.cpp:49-110, 327-389）

| 控件 | 字段（vcSerialCommInfo） | 取值/编码 |
|---|---|---|
| 串口号 | m_uiComPort | 组合框序号 0..9 对应 COM1..COM10；载入时 >10 置 0（:477） |
| 波特率 | m_uiBaudRate | 文本转数：300,600,1200,2400,4800,9600,14400,19200,38400,56000,57600,115200；载入找不到用 9600（:480-483） |
| 校验 | m_Parity | 序号 0 无/1 奇/2 偶/3 标记/4 空格 |
| 数据位 | m_uiDataBits | 6/7/8（其它值显示为 8） |
| 停止位 | m_StopBits | 序号 0=1、1=1.5、2=2 |
| 命令终止符 | m_strCmdStop | 选"无"存空串，否则存字面量反斜杠 `\` |
| 通信终止符 | m_strCommStop | 存**字符串** "CR"/"CRLF"/空（不是控制字符，转换在通信层） |
| 寄存器首地址 | m_lRegAddress | 十进制，默认 100 |
| 临时寄存器地址 | m_lTempRegAddress | 十进制，默认 200 |

串口每个组合框一变就 `SetCommParam(info, ch)` + `UpdateCommTool(ch)`（等于立即按新参数重开），按钮/指示灯随返回值切换（:908-1146）。

**网口参数**（DlgSysSocketCommSetting.cpp:317-373）：`m_socketType` 单选（0=eSTServer、1=eSTClient，vsSocketComm.h:22-24；eSTUnknown 载入时按服务端显示）、`m_byAddr[4]`、`m_uiPort`（默认 5000）、两个终止符、两个寄存器地址。服务端时 IP 框禁用（:449-456）。与串口不同：只有"服务端/客户端"切换会立即重开（:1062-1135）；端口、IP、终止符的变化只在"打开"按钮（先 UpdateDlgData(TRUE)）或主框确定时生效（KillFocus 处理函数整体被注释 :1137-1255）；寄存器首地址/临时地址仅在屏幕键盘模式下立即 SetCommParam+UpdateCommTool（:1396-1407, 1689-1700）。打开失败时状态栏第二段：服务端→"端口被占用"，客户端→"服务器没有响应"。

**共享通信与双通信**：
- 本工位若是 `eShareCommTar`（共享通信的从工位），参数页全部禁用，显示的是 `GetVisionAlignOther()`（源工位）的参数（Serial :170-180, 412-465；Socket :125-135, 395-433）。保存时会 `UpdateCommTool`。
- `UpdateShareDlgData` 把源工位的串口/网口参数复制给本工位并重开，寄存器地址保留本工位的（Serial :1674-1708；Socket :1931-1963）。主框在切工位时对 `eShareCommSrc` 关系、在确定时对 `eShareCommTar` 关系调用它（Environ :1308-1323, 1731-1748）。
- `m_bEnableMultiCommShare`（单工位双通信共享）：通道 2 显示通道 0 的端口参数且控件锁定，只有寄存器地址独立（Serial :395-409, 521-522, 1710-1742）；保存通道 1 时调用 UpdateCommTool（:385-388）。

**接收线程**（Serial :228-248；Socket :207-236）：子页可见且端口已开时每 10 ms 调 `ReceiveCommInfo(ch, once)`，把本次内容追加到接收框；网口在 `OMLIsOnCommShakeHands()` 为真时不读（避免抢握手报文）。销毁时 `StopReceiveComm(ch)`，等 `WAIT_THREAD_QUIT_TIME`，超时强杀。

**寄存器读写测试**（PLC 协议才显示，`IsPlcProtocolType()`）：
- 数据个数固定 1。双字模式地址 = 输入值 + `atoi(RREG_PLC_CMD_TRIGGER)`；单字模式 = 输入值 + `atoi(RREG_PLC_CMD_TRIGGER_WORD)`；两个宏都是 "0000"（RegisterAddressDef.h:73, :227），所以就是输入的绝对地址（Serial :1347, 1374）。
- 读：`m_pCommProRegBase->PackReadRegInfo(str, addr, 1, bDword)` → 发送 → `AnalyzeAswReadReg(reply, 1, vec[, FALSE])`；写：`PackWriteRegInfo(str, addr, 1, {val}[, FALSE])` → `AnalyzeAswWriteReg`（Serial :1333-1460；Socket :1477-1598）。
- 等待回复：清空 `m_strDataReceivedOnce` 后发送，主线程 2 ms 轮询直到接收线程写入非空，最长 3000 ms，超时置 `eCommTimeOut` 并弹窗；不重发（TestReceiveCommRepeat/TestIsSuccessReceived）。
- 双字模式要求地址为偶数且 ≥0，否则提示"必须为偶数"并把编辑框文本改回寄存器首地址（Serial :1463-1494；Socket :1651-1687）。
- 网口"手动发送"发完后也阻塞等待 3 s 回复（Socket :822-837），串口手动发送不等（Serial :757-764）。

### 3 系统选项：通信全局参数与整数化倍率
CDlgSysOptionSetting 把下列字段写进 `CSystemOptionConfig`（DlgSysOptionSetting.cpp:455-524），持久化到 `exe目录\VSConfig\Config.xml`（SystemOptionConfig.cpp:521），元素名 CommXYUnitExp、CommDUnitExp、CommDataLenType、CommDelay、CommTimeOut、CommReSendTimes、CurSystemIndex、DisplayMode、ShowRunCommandDetail、MainframeSetAlignParam、Change2um、CheckModeOnly、PlatformLayoutType、MaxCpuPercentUseThre、MaxDiskPercentUseThre 等（SystemOptionConfig.cpp:1695-1959，属 config 分片）。

| 参数 | 字段 | 缺省（SystemOptionConfig.cpp:150-155） | 界面校验 |
|---|---|---|---|
| 超时（ms） | m_nCommTimeOut | 30 | <0→0（:730-739） |
| 重发次数 | m_nCommReSendTimes | 3 | <0→0 |
| 发送延时（ms） | m_nCommDelay | 0 | <0→0 |
| XY 单位幂 | m_nCommXYUnitExp | 4 | <1→1，无上限 |
| θ 单位幂 | m_nCommDUnitExp | 5 | <1→1，无上限 |
| 数据长度类型 | m_nCommDataLenType | 0 | 组合框 0=变化长度、1=固定长度 |

生效路径：选项框确定后主框对每工位 `SetSystemOptionConfig(&cfg)` + `UpdateCommOptionInfo()`（VisionASMDLG.cpp:2757-2761）。`UpdateCommOptionInfo`（vsBaseVisionAlign.cpp:32107-32139）：若工位通信选项 `m_bUsePlatformComm==FALSE`，用上面全局值覆盖工位值，且 **X、Y 单位幂都取 m_nCommXYUnitExp**；然后组成 `CommProtocolParam` 同时下发两条通道的 `m_XYDCommProtocol`。
整数化公式（CommProtocolXYDFast.cpp，comm 分片详述）：
- 文本协议 `PackParam(double)`：$v' = v\cdot 10^{e}$（e>0 时），固定长度时正数 `"+%010.0lf"`、负数 `"%011.0lf"`（:3821-3845）。
- 寄存器协议 `PackPlcParam(double)`：$n = \operatorname{int}(v\cdot 10^{e} + 0.5)$（v'≥0 时，:7336-7347）。
所以缺省 XY 以 $10^{-4}$ mm、θ 以 $10^{-5}$ 度为 1 个整数单位。

其它基础设置字段：语言（0 简中/1 英/2 繁中 ↔ LANGID）、屏幕键盘、启动显示相机序列号、图像显示模式（0 实时显示/1 帧有效）、运行命令记录显示（0/1）、允许主界面设置对位参数、显示目标虚拟 Mark、精度补偿切 um（m_bChange2um）、产品尺寸切 um、当前视觉系统序号、工位布局类型（6 种，单选仅在 `CDlgPlatformLayoutMode::LayoutIsValid()` 时可选，:677-700）、全屏、登录有效时间（0..3600 s，缺省 120）、双击建模板/双击设曝光、界面显示平台移动、存 VDB 用 PostMessage、显示搜索图像文字/工具文字、多工位操作、工位自定义名。**`m_bCheckModeOnly` 保存时强制写 TRUE**（:501，注释 20250325）。

切换"当前视觉系统"时（DlgSysOption.cpp:327-340）：弹确认，选是→`m_bSelNewSystem=TRUE`，主框随后把所有按钮禁用只留退出（VisionASMDLG.cpp:2736-2749），要求重启。

### 4 日志/存图设置（SysDataRecord）
结构定义见 vsVisionAlignDef.h:844-943。界面映射（DlgSysDataRecord.cpp:316-381）：

| 控件 | 字段 | 编码/范围 |
|---|---|---|
| 流程日志/通信日志/对位工具日志/耗时统计日志 | m_bAlignerSearchPltfmInfo / m_bCommunication / m_bAlignToolLog / m_bUseTimeStaticsLog | 布尔 |
| 产品 ID 命名图像 | m_bImageName | 布尔 |
| 存 NG 图 + 数量 | m_bSaveNGImage / m_nSaveFailedImageNum | 0..500 |
| 存全部图 + 数量 + 方式 | m_bSaveAllImage / m_nSaveAllImageNum / m_bSaveAllImageType | 0..500；方式 0 原始/1 线程 |
| 图像格式 | m_eImageFormat | 组合框序号直接转 CImageType：0 BMP、1 JPEG、2 PNG（vsVisionAlignDef.h:619-624） |
| JPG 质量 | m_nImageQuility | 文本 atoi；>100→100，≤0→1 |
| 存 VDB + 最大数 | m_bSaveVDBFile / m_nSaveVDBMaxNums | 0..500 |
| 线程存 VDB + 缓存数 | m_bThreadSaveVDBFileEnable / m_nThreadSaveVDBMaxCacheCount | <10 回退旧值；> 系统选项 m_nThreadSaveVdbImageCacheCount（缺省 50）时钳位 |
| VDB 内图片格式 | m_nVBDImageType | 序号 0 BMP、1 PNG、2 JPEG（与上面图像格式顺序不同！） |
| VDB 内 JPG 质量 | m_nVDBQuility | 1..100 |
| VDB 文件格式 | m_nSaveVDBType | 序号 0 VDB、1 BMP、2 PNG、3 JPEG（TIFF 项被注释） |
| 压缩方式 / 质量 | m_nCompressMode / m_nCompressQuality | 0 None、1 LZW、2 Zip、3 JPEG；质量 1..100；界面上仅文件格式=JPEG(3) 时显示（:964-965） |
| 自定义线宽/字号/标签字号 | m_bEnableCustomParam / m_nCustomLineWidth / m_nCustomFontSize / m_nCustomLabelFontSize | 1..5 / 5..30 / 5..30 |
| 自定义日志路径 / 取消自定义 | m_bCustomLogPath / m_bCancelCustomPath / m_strDataRecordPath | 见下 |
| 按时间存图 | m_bDataRecordTime / m_nDataRecordTimeMode / m_nStartHourRecordByDay / m_nDataRecordMaxDirNum / m_dDiskSpaceMaxUsePercent | 模式 0 小时/1 天；起始小时 0..23；目录数 ≥1（缺省 48）；磁盘 % 见下 |

- **日志路径**（:718-772）：选择目录后取首字符为盘符；空→提示无效，若原路径为空则设为 `D:\` + `\VSLog\WS<工位号>`；C 盘→拒绝；否则路径 = 所选目录 + `\VSLog\WS<工位号>`（工位号 0 起）。注意 `D:\` 与 `\VSLog` 拼接后中间是双反斜杠。
- **磁盘上限 %**（:691-709）：先 >99→99；若主框系统选项 `m_bThreValid`，再钳到 `m_dMaxDiskUseThre×100`（缺省 0.90→90）；最后 <1→1。
- 按时间存图开启时隐藏"数量"类编辑框（:655-659），即改为按目录数+磁盘占用滚动删除。
- 权限：5 个权限节点 `eLogAuthorize_Content/SaveImg/SaveVDB/PathSet/SaveByHour` 决定 5 组控件显隐与可用；构造时 VDB、路径、按时间三组默认**隐藏**（:49-60），只有权限树里勾了才出现（:900-1010）。

### 5 光源控制器
- 8 台控制器（`m_bLightCtrlUsed[i]`、`m_lightCtrlParam[i]`）× 每台最多 `MAXLightChannelNum` 通道；参数字段：m_nLightType（厂家编码）、m_nCommType（0 串口/1 网口）、m_nSerialPort（序号 0=COM1，只列 COM1..8）、m_nBaundRate（文本转数，12 档，缺省选 38400）、m_szIP[4]、m_nPort、m_nChannelValue[i]、m_strName[i]、m_bChannelIsOpen[i]、m_nMaxChannels（DlgSysOptionLightSetting.cpp:206-312）。
- 厂家编码（:145-170）：乐视 0、乐视2 1、康视达 10、康视达2 11、菲视特 20、菲视特2 21、菲视特3 22、奥普特 30、奥普特2 31、蓝科胜 40；亮度范围由 `CLightController::GetIntensityRange(type,min,max)` 给出。
- 实时动作：拖滑条→`SetChannelIntensityValue(ctrl, ch, pos)`（:604-686）；单通道开关→翻转 `m_bChannelIsOpen[k]` 后 `OpenConnect(ctrl, true, param, k+1)`；全开→`OpenConnect(ctrl,true,param)`；全关→第 4 参数 9（:689-897）。
- 打开前查重（:511-579）：与其它**已打开**且通信类型相同的控制器比较，网口 IP 四段全同→"IP 地址重复"，否则端口相同→"端口号重复"；串口号相同→"串口号重复"。
- 选项框确定时 `CLightController::GetInstance().OpenConnect(lightConfig)` 按新配置整体重连；取消时用旧配置重连以撤销试调（DlgSysOption.cpp:345, 364）。

### 6 系统资源监控
- 阈值存为 0..1 小数，界面显示 ×100、`%.2f`（DlgSysResStatistics.cpp:150-160）。失焦校验：非数字→恢复旧值；超出 `[0, 上限]`（上限为 `m_dCpuThreMaxValue / m_dMemThreMaxValue / m_dDiskThreMaxValue`（缺省 0.90）×100，句柄/GDI 为整数上限 `m_nHandleThreMaxValue / m_nGDIThreMaxValue`）→恢复并提示"超过阈值范围"；保存值 = 文本 /100（:588-872）。
- 刷新：每 1 s 从主框 `CSystemStatusInfo` 取 CPU、内存、各盘、句柄、GDI；`m_bThreValid` 且超阈值标红，否则绿（:283-485）。主界面小条（DlgSysStatusInfo）用相同判定，显示 "Cpu:%.0f%%"、"Mem:%.0f%%"、"Disk:" 加最多 3 个盘，超限时文字色 RGB(247,214,170) 闪烁（DlgSysStatusInfo.cpp:82-191）；它运行在独立 UI 线程，靠 WM_USER+1100..1103 驱动，销毁时 PostQuitMessage（:42-77, 251-256）。

### 7 登录与密码
- 存储：Config.xml `<Config><Code>`=超级密码、`<Code2>`=一般密码，均为 SHA-256 十六进制串（SystemOptionConfig.cpp:537-604）。
- 登录判定顺序（DlgSysUserLogin.cpp:203-257）：明文等于内置串→超级权限（0）；读不到 Code/Code2→"授权丢失"；`sha256(输入)==Code2`→一般权限（1）；`==Code`→超级权限（0）；都不等→"密码错误"。成功后主框保存本次明文密码以便下次预填（VisionASMDLG.cpp:2269-2283）；构造时若 Code2 仍等于 sha256("123456") 则预填 "123456"（DlgSysUserLogin.cpp:33-51）。
- 改密码（DlgSysUserPasswordSetting.cpp:155-270）：旧密码等于内置串或其哈希等于对应 Code/Code2 才通过；两次新密码一致；长度 2..16；存哈希并 SaveAdminPassword。
- 权限值 0/1 决定：环境设置的"权限管理"页签显隐、运行面板 `UpdateUserType(mode, bEnable)`。

### 8 系统信息树
UpdateDlgSystemInfoTree（DlgSystemInfo.cpp:178-799）逐系统、逐工位输出：软件版本+(Win32/Win64)、编译时间（exe 文件修改时间）、平台类型（**取 m_eMidPlatformType**，按 vsAlignToolDef.h:318-337 的枚举 −1..14 映射名称）、相机数、位置数、共享通信（是则加接口号、是否并行）、目标对象相机独立、拾取功能（是则加拾取平台类型 0..5）、相机平台类型（0 独立固定/1 独立X/2 独立XY/3 共享X 轴，显示文字写成"共享XY轴"）、窗口显示模式（0 按位置/1 按相机）、大小品种、单产品载入、单个大产品载入、相机共享、单产品扩展（及数量）、对象标定基准位置（及序号）、跨控制器目标端/对象端。同时拼成带层级编号的纯文本（一级无号、二级 "n."、三级 "(n)"，每级缩进 2 空格），可另存 `SimpleSysConfigs(版本).txt`；"保存详细"调用 `SaveSystemConfigInfo` 写 `SysConfigs(版本).xml`。

### 9 权限树
各页都调用 `vsConfig->GetCheckedByItem(节点枚举, m_cTreeAuthorizeManagement, name, bShow, bEnable)`，找到节点才覆盖缺省显隐。用到的节点：日志 `eLogAuthorize_Content/SaveImg/SaveVDB/PathSet/SaveByHour`；选项 `eOptionAuthorize_Language/StartSet/KeyBoard/LogShowSet/SystemSwitch/CommSet/Interface/WSlayout/LightControl`（选项类只看工位 0 的树，DlgSysOptionSetting.cpp:1238）；通信 `eCommAuthorize_ParamSet`。`SetGroupBoxStatus` 把组框矩形内的子控件一起启用/显隐：DataRecord 版用"左上或右下任一角在框内"（DlgSysDataRecord.cpp:891），其余版本要求两角都在框内（如 DlgSysOptionSetting.cpp:1227）。

## 接口与调用关系
- 谁调本范围：`CVisionASMDlg::OnBtnUserLogin`（VisionASMDLG.cpp:2256-2322）→CDlgSysUserLogin；`OnBtnEnvironmentSet`（:2324 起）→CDlgSysEnvironSetting；`OnBtnCommunicationSet`（:2688-2708）→CDlgSysCommSetting（确定后对未打开的通道 0 尝试 OpenComm，失败置 INIT_COMMU_FAILED）；`OnBtnOptionSet`（:2710 起）→CDlgSysOption，确定后 `SetSystemOptionConfig`+`UpdateCommOptionInfo`；`SystemStatusInfo.cpp:44` 创建 CDlgSysStatusInfo；CDlgSysOptionSetting 内部弹出 CDlgSysRegister、CDlgSystemInfo、CDlgSysResStatistics、CDlgSearchGrapchSetting、CDlgWSCustomName。
- 本范围调用（对位对象 vcBaseVisionAlign）：GetVSconfig、GetCommParam/SetCommParam、UpdateCommTool、OpenComm/CloseComm/IsCommOpen、SendCommInfo/ReceiveCommInfo/StopReceiveComm、OMLIsOnCommShakeHands、ChangeCommType、ReInitComm、Get/SetParamCommRegAddr、SetParamToXYDCommProtocol、Save*/Load* 一族、UpdateDataRecordTxtAddr(Time)、m_pCheckRemoveFolderThread、UpdateShareCamTransferSame、GetShareCommInfoArray、GetVisionAlignOther、FreezeAllCameras、GrabPosCamera、Get/SetImageROIParam、Get/SetPosImageROIParam、UpdateCameraStatus、InitAlignTool、SetMainWnd。
- 协议层：`m_CommObj[ch].m_XYDCommProtocol.IsPlcProtocolType()`、`m_pCommProRegBase->PackReadRegInfo/PackWriteRegInfo/AnalyzeAswReadReg/AnalyzeAswWriteReg`；参数整数化 `CCommProtocolXYDFast::PackParam/PackPlcParam`（CommProtocolXYDFast.cpp:3782-3845, 7322-7347）。
- 其它：CLightController（OpenConnect/CloseConnect/IsOpen/SetChannelIntensityValue/GetIntensityRange）、CSystemOptionConfig（Load/SaveSystemOption、Load/SaveAdminPassword）、CSystemConfigure（GetSystemNum/GetSystemInfo/GetSysPlatformInfo/GetSoftwareVersion/SaveSystemConfigInfo）、sha_256。

## 复刻要点
1. **通信参数整数化**：全局 XY 幂（缺省 4）同时用于 X、Y；θ 幂缺省 5；界面限制 ≥1；仅当工位未勾"使用工位通信参数"时全局值覆盖工位值。寄存器协议取整为 `int(v·10^e+0.5)`（正数），文本固定长度格式 `+%010.0lf` / `%011.0lf`。超时缺省 30、重发 3、延时 0。
2. **终止符以字面串保存**："CR"、"CRLF"、反斜杠；空串表示无。复刻配置读写须保持同样文本。
3. **串口序号即 COM 号−1**，载入 >10 归 0；波特率不在表内回 9600；网口 eSTUnknown 当服务端；缺省端口 5000、首址 100、临时区 200。
4. **寄存器测试**：只读/写 1 个数据，地址偏移 0；双字地址必须偶数；等待回复 3000 ms、无重发。可作为 Quartz"通信自检"按钮的行为基准。
5. **双通道/共享通信**：通道数组下标 0/1；共享从工位（eShareCommTar）参数全锁、跟随源工位；双通信共享时通道 2 只独立寄存器地址。改通信类型要级联到所有共享从工位并复制 `m_CommParamInfo[ch]`。
6. **设置框提交语义**：切工位只写内存；确定才落盘且所有工位一起保存；取消必须重读全部配置并重新初始化通信（ReInitComm→SetParamCommRegAddr→SetParamToXYDCommProtocol，双通信再来一遍）与对位工具。一次"确定"应只产生一次配置版本提交。
7. **日志路径**：禁止 C 盘；自动追加 `\VSLog\WS<工位序号(0起)>`；按时间存图模式切换必须同步更新文本路径并挂起/恢复清理线程。磁盘上限 = min(99, 资源阈值×100)，下限 1。
8. **组合框序号即枚举值**：图像格式 BMP/JPEG/PNG=0/1/2，而 VDB 内图片 BMP/PNG/JPEG=0/1/2——两者顺序不同，复刻配置兼容时必须分开映射。VDB 文件格式 0..3（4=TIF 界面不可选）。
9. **光源**：通道开关第 4 参数 1..8 为单通道、9 为全关；滑条实时下发；取消要按旧配置重连。
10. **密码**：Config.xml 的 Code/Code2 存 SHA-256 十六进制；一般权限=1，超级权限=0；新密码长度 2..16。复刻时不要沿用内置明文万能密码（见疑点）。
11. **m_bCheckModeOnly 恒为 TRUE**（20250325 起）——若读取旧配置为 FALSE，保存后也会变 TRUE。

## 疑点与缺陷
- **内置万能密码**：登录与改密码都接受硬编码明文串（DlgSysUserLogin.cpp:206、DlgSysUserPasswordSetting.cpp:159），可直接得到超级权限并重置任意密码；改密码时对内置串不校验 Code。安全缺陷，Quartz 不应复刻。
- **明文写操作日志**：注册码、登录密码、新旧密码在屏幕键盘输入时被原样写入 g_opLogFile（DlgSysRegister.cpp:71, DlgSysUserLogin.cpp:197, DlgSysUserPasswordSetting.cpp:102/125/148）。
- 平台参数页资源号交叉：ePlatformYDPX1X2 用 IDD_SYS_PLATFORM_YX1X2PD_PARAM，ePlatformYX1X2PD 用 IDD_SYS_PLATFORM_YDPX1X2_PARAM（DlgSysEnvironSetting.cpp:409-430、505-526），疑似写反或资源命名反了。
- `delete m_vpCommSettingDlg[i].at(i)` 用了平台下标当通道下标（DlgSysEnvironSetting.cpp:633），向量非空且 i≥2 时越界；首次调用时向量为空所以未暴露。
- ChangeCommType 边界 `m_nPlatformIndex > size()` 应为 `>=`（:2337）。
- 新建通信子页未判空：通信类型既非串口也非网口时 `pCommSettingDlg->MoveWindow` 空指针崩溃（DlgSysCommSetting.cpp:237；DlgSysEnvironSetting.cpp:664）。
- OnOK/OnCancel 的退出日志对页签 5 写成"平台选项"，取消时漏了 5、6 两个页签（DlgSysEnvironSetting.cpp:1862-1869、1986-2010）。
- 光源换类型时只比较 `m_sliderChannel[0]` 的旧范围，第一个循环就把它改掉了，所以只有通道 1 会归零（DlgSysOptionLightSetting.cpp:460）。
- 光源 UpdateDlgData 下标检查 `nIndex > MAXLightControl` 少了等号（:208）。
- IP 输入的 `byAddr >= 0 || byAddr <= 255` 恒真（DlgSysOptionLightSetting.cpp:962；DlgSysSocketCommSetting.cpp:1013），而且 byAddr 是 unsigned char，输入 300 会截成 44。
- 光源查重：IP 不同但端口相同也报"端口号重复"（:552-559），多台同端口不同 IP 的控制器无法同时打开。
- 光源端口编辑的日志文字写成"[通道1名称]"（:916）。
- DataRecord：VDB 文件格式组合框只有 4 项，所有 `GetCurSel()==4`（TIF）的分支是死代码（DlgSysDataRecord.cpp:957-959、1354-1356）；压缩方式按注释只对 TIF 有效，却在 JPEG 下显示（:964）。
- DataRecord 两处用不同的系统选项副本：磁盘阈值读主框的（:699），线程缓存上限读环境设置框自己 LoadSystemOption 的副本（:1550）。
- 默认日志路径拼成 `D:\\VSLog\WS%d`（双反斜杠，:750-753）。
- JPG 质量失焦时若数值合法则保留原文本（如 "50abc"），仅越界才规整（:847-856）。
- ResStatistics 构造未初始化 `m_bKillFocusEnabled`（DlgSysResStatistics.cpp:13-27）；阈值范围检查在 kill-focus 被禁用时也执行；`CacuFunc` 线程从未启动（:109-113 注释）；OnOK 先 EndDialog 再 UpdateDlgData（:249-255）。
- StatusInfo 磁盘标签背景色误设到内存标签上（DlgSysStatusInfo.cpp:185）；`WM_QUIT_SYSTEM_RESOURCE_INFO_UI` 定义里多了一个一元 `+`（.h:7，无害）；磁盘警告一旦某盘超限就保持，ResStatistics 则逐盘重置。
- 网口 UpdateShareDlgData 只把源工位 IP 显示到控件，未写入 `m_pCommInfo->m_byAddr`（DlgSysSocketCommSetting.cpp:1956），从工位 IP 依赖后续 UpdateDlgData(TRUE) 才同步。
- 网口读寄存器双字分支错误提示用 `GetSysInfoString(m_psaSysInfoStrings,…)`，而主框从未设置该指针（SetSysInfoStringsRef 被注释），只能取到空串（:1500）。
- 网口端口/IP/终止符的失焦处理全被注释，改了不点"打开"或"确定"就不生效，与串口"即改即重开"不一致。
- 系统信息树"窗口显示模式"项未 ReleaseBuffer（DlgSystemInfo.cpp:663）；目录选择取消时文件写到当前盘根（:809-814, 832-838）；平台类型显示的是中间平台类型而非主平台类型（:485）。
- CDlgSysCommSetting 只看通道 0，是双通道改造前的旧框，已被环境设置的通信页签取代但主框仍保留入口（VisionASMDLG.cpp:2688）。
- DlgSysRegister 注册逻辑全注释，按钮无动作；DlgSysOptionSetting::OnOK、CDlgSysOption::OnBnClickedBtnApply 为空函数。
