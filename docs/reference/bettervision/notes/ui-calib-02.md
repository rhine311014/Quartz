# ui-calib-02 标定相关对话框（第 2 批）：关联（目标↔对象）、靶标/二维码固定坐标关联、畸变校正、手动选点、标定评价、跨工位复制

范围：`VisionASM10/` 下 20 个文件（约 14 000 行，全部逐行读完）。`DlgCopyOtherWSCalibInfo.*` 为 GBK，已转存 `_tmp/uicalib02_DlgCopyOtherWSCalibInfo.{h,cpp}` 阅读。`DlgSysKindCalibSetting.h` 只有声明（实现 .cpp 不在本分片）。

术语：N = 平台位置数 `GetPosNum()`；目标/对象相机分离（`m_bTargetObjectCamSeparate`）时，位置 `[0,N/2)` 是**对象**位置，`[N/2,N)` 是**目标**位置。ex = 多标定扩展序号（下拉框 `IDC_COMBO_EXPRODUCT_INDEX` 的 `GetCurSel()`）。标定信息下标一律为 **`pos + N*ex`**。

## 覆盖清单

### DlgCalibTargetEx.cpp（关联主界面，4256 行；头文件不在本分片，枚举引自 DlgCalibTargetEx.h:13-22）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgCalibTargetEx::CDlgCalibTargetEx | 17-77 | 成员清零；移动位置 1/2 十字颜色红/绿；`m_dShutterList[MAXPOSNUM]` 清 0 |
| CDlgCalibTargetEx::~CDlgCalibTargetEx | 79-255 | 二维码模式下先从显示移除标定图形，再释放显示窗与全部十字/文字 |
| CDlgCalibTargetEx::DoDataExchange | 257-324 | 绑定 24 个搜索按钮、计算/取轴位置按钮、扩展序号下拉框、提示标签 |
| BEGIN_MESSAGE_MAP(CDlgCalibTargetEx) | 327-344 | 搜索按钮区间、曝光按钮区间、双击显示、发送/获取目标坐标、加载上次 Mark、二维码参数、计算 |
| CDlgCalibTargetEx::SetVisionAlignerRef | 349-375 | 接管视觉对象：保存并置空各位置原显示窗、把主窗口换成本对话框 |
| CDlgCalibTargetEx::OnInitDialog | 379-404 | 初始化控件→开通信→开采集→起线程→语言→切关联曝光 |
| CDlgCalibTargetEx::InitDlgItem | 406-432 | 判二维码模式、取平台信息、`m_vbCalibTargetPosSuccess` 调为 N/2 |
| CDlgCalibTargetEx::InitStatusBar | 434-454 | 三段状态栏 {20,300,-1} + 成功/失败图标（纯界面） |
| CDlgCalibTargetEx::InitButtonStyle | 456-497 | 按钮主题；提示条“请确保各拍照位置的平台θ轴位置一致” |
| CDlgCalibTargetEx::InitGuiDisplay | 500-742 | 建对象/目标显示窗、每窗 4 个移动位置十字与标题；二维码模式切曝光 |
| CDlgCalibTargetEx::InitDlgItemStatus | 745-1021 | 按配置启停/隐藏按钮（分离+位置数合法、无轴关联、扩展、二维码、跨 PC） |
| CDlgCalibTargetEx::InitDlgLayout | 1023-1044 | 按 N∈{2,4,6,8,10} 分派布局 |
| CDlgCalibTargetEx::InitDlgLayoutByPosNum2 | 1046-1096 | 1 对象 + 1 目标横排（纯布局） |
| CDlgCalibTargetEx::InitDlgLayoutByPosNum4 | 1098-1157 | 对象一行、目标一行（纯布局） |
| CDlgCalibTargetEx::InitDlgLayoutByPosNum6 | 1159-1241 | 行 1：对象 0、1 + 目标 0、1；行 2：对象 2 + 目标 2（纯布局） |
| CDlgCalibTargetEx::InitDlgLayoutByPosNum8 | 1243-1327 | 两行，每行 2 对象 + 2 目标（纯布局） |
| CDlgCalibTargetEx::InitDlgLayoutByPosNum10 | 1329-1444 | 三行：2+2、2+2、1+1（纯布局） |
| CDlgCalibTargetEx::UpdateStatusBar | 1446-1451 | 刷新状态栏图标与两段文字 |
| CDlgCalibTargetEx::UpdateDialogLanguage | 1453-1622 | 载入语言资源；按二维码/普通模式改按钮文字 |
| CDlgCalibTargetEx::UpdateCameraShutter | 1625-1659 | 非二维码：各位置切到“关联曝光”，未设置时取系统曝光 |
| CDlgCalibTargetEx::ResetCameraShutter | 1662-1690 | 退出时恢复各相机系统曝光/增益与 Gamma |
| CDlgCalibTargetEx::SetCalibTargetShutter | 1694-1744 | 弹曝光滑条对话框，确定则写 `m_dCalibTargetShutter` 并存盘 |
| CDlgCalibTargetEx::UpdateMarkImageShow | 1746-1915 | 按已有 Mark 结果画十字（4 点模式画辅助点） |
| CDlgCalibTargetEx::OpenComm | 1918-1924 | 通信 0 未开则打开 |
| CDlgCalibTargetEx::GrabCamera | 1926-2016 | 采集/停止切换，失败回滚 |
| CDlgCalibTargetEx::CreateThread | 2019-2023 | 起工作线程 + 手动复位事件 |
| CDlgCalibTargetEx::ThreadReceiveData | 2025-2104 | 100 ms 轮询 `m_nEvent` 执行搜索/取轴/收发坐标 |
| CDlgCalibTargetEx::DmCodeSearch | 2107-2164 | 二维码关联搜索；PLC 交换模式下取 9 点图像/板坐标 |
| CDlgCalibTargetEx::SearchObjectMovePos1 | 2167-2266 | 对象位置“移动位置 1”拍照定位 |
| CDlgCalibTargetEx::SearchObjectMovePos2 | 2269-2369 | 对象位置“移动位置 2”拍照定位 |
| CDlgCalibTargetEx::SearchTargetMovePos1 | 2372-2468 | 目标位置“移动位置 1”拍照定位 |
| CDlgCalibTargetEx::SearchTargetMovePos2 | 2471-2564 | 目标位置“移动位置 2”拍照定位 |
| CDlgCalibTargetEx::CommGetBasePlatformAxisPos | 2566-2576 | 通信读平台基准轴位置 |
| CDlgCalibTargetEx::CommSendTargetImagePos | 2578-2624 | 目标端把各目标位置 9 点板坐标发给 PLC |
| CDlgCalibTargetEx::CommGetTargetImagePos | 2627-2678 | 对象端从 PLC 取目标位置 9 点图像/板坐标 |
| CDlgCalibTargetEx::SetCalibTargetSearchTool | 2680-2698 | 停该相机采集→开模板设置→恢复采集 |
| CDlgCalibTargetEx::OpenDlgSearch | 2700-2772 | 打开关联模板（CDlgSearch，模式 eCalibObjectModel）并保存 |
| CDlgCalibTargetEx::CalibCaluTarget | 2775-3012 | 非 XYPD 平台：按目标位置执行关联计算 |
| CDlgCalibTargetEx::CalibCaluObject | 3015-3211 | XYPD 平台：按对象位置执行 FCBS 计算 |
| CDlgCalibTargetEx::CreateMultipleDirectory | 3213-3247 | 逐级建目录 |
| CDlgCalibTargetEx::PreTranslateMessage | 3249-3262 | 吞掉 Enter/Esc |
| CDlgCalibTargetEx::SaveCalibSearchImage | 3265-3281 | 以“时间戳+名字”存 BMP |
| CDlgCalibTargetEx::GetCalibResultCString | 3283-3365 | 拼关联结果 CSV 行（h0..h8 + 最大误差） |
| CDlgCalibTargetEx::SaveCSVFile | 3368-3404 | 追加写 `<dir>\<name>.csv`，首次写表头 |
| CDlgCalibTargetEx::WindowProc | 3407-3458 | 处理刷新图像/状态栏/标定图形/手动选点消息 |
| CDlgCalibTargetEx::OnDestroy | 3461-3506 | 停线程（5 s 超时强杀）、停接收、冻结相机、还原显示与主窗 |
| CDlgCalibTargetEx::OnGuiDisplayDblClk | 3508-3555 | 双击显示窗进入该位置关联模板设置（有禁用条件） |
| CDlgCalibTargetEx::OnBnClickSearch | 3557-3649 | 24 个搜索按钮→置事件号与位置序号 |
| CDlgCalibTargetEx::OnBnClickSetCameraShutter | 3651-3690 | 12 个曝光按钮→SetCalibTargetShutter |
| CDlgCalibTargetEx::OnBnClickedBtnCommGetPlatformAxisPos | 3692-3700 | 提示确认基准位置后置事件 5 |
| CDlgCalibTargetEx::OnBnClickedBtnSendTargetImagePos | 3703-3708 | 置事件 6 |
| CDlgCalibTargetEx::OnBnClickedBtnGetTarImagePos | 3711-3716 | 置事件 7 |
| CDlgCalibTargetEx::OnBnClickedBtnLoadLastCalibmark | 3719-3770 | 复用视觉对象里上次的关联 Mark 结果并重画 |
| CDlgCalibTargetEx::OnBnClickedBtnSetDmcodeParam | 3773-3797 | 停采→二维码参数对话框→恢复采集 |
| CDlgCalibTargetEx::OnCbnSelchangeComboExproductIndex | 3800-3806 | 空实现 |
| CDlgCalibTargetEx::OnBnClickedBtnCalibCalc | 3808-3819 | XYPD→CalibCaluObject，否则 CalibCaluTarget |
| CDlgCalibTargetEx::OnBnClickedOk | 3822-3976 | 全部成功才保存/复制标定、写记录、清 Mark、恢复曝光、关闭 |
| CDlgCalibTargetEx::OnBnClickedCancel | 3979-3999 | 清二维码工具状态、恢复曝光、关闭 |
| CDlgCalibTargetEx::RecordCalibTargetVisionAlign | 4001-4205 | 写关联过程日志（矩阵、像素分辨率、轴夹角、基准 Mark、误差） |
| CDlgCalibTargetEx::RecordCalibTargetAlignToolData | 4207-4256 | 写逐点“目标转对象 / 对象转目标”残差日志 |

### DlgCalibTargetShutterSetting.h / .cpp（关联曝光滑条）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgCalibTargetShutterSetting（.h） | h:8-40 | IDD 复用 IDD_DLG_DMCODE_SHUTTER_SETTING；成员 m_dDmCodeShutter/m_dEnvironmentShutter/m_nPosIndex |
| CDlgCalibTargetShutterSetting::SetSysInfoStringsRef（.h 内联） | h:26 | 存字符串表指针 |
| CDlgCalibTargetShutterSetting::CDlgCalibTargetShutterSetting | 14-22 | 初值 0（漏初始化 m_pVisionASM） |
| CDlgCalibTargetShutterSetting::~CDlgCalibTargetShutterSetting | 24-26 | 空 |
| CDlgCalibTargetShutterSetting::DoDataExchange | 28-32 | 绑定滑条 |
| BEGIN_MESSAGE_MAP | 35-38 | HSCROLL、复位按钮 |
| CDlgCalibTargetShutterSetting::OnBnClickedBtnReset | 43-55 | 滑条回到环境曝光并下发 |
| CDlgCalibTargetShutterSetting::OnInitDialog | 58-95 | 标题“位置%d相机曝光设置”；按相机范围设滑条 |
| CDlgCalibTargetShutterSetting::OnHScroll | 96-127 | 滑条值×0.01 ms 实时下发并记日志 |
| CDlgCalibTargetShutterSetting::UpdateDialogLanguage | 129-132 | 载入语言 |
| CDlgCalibTargetShutterSetting::SetVisionAlignerRef | 134-137 | 存视觉指针 |

### DlgCalibTargetUseBoard.h / .cpp（棋盘格固定坐标关联，模式 6）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgCalibTargetUseBoard（.h） | h:9-162 | 成员：两组十字、自动/手动/板坐标三组 CMarkImagePos、板尺寸、16 个板坐标字符串、搜索模式 |
| CDlgCalibTargetUseBoard::EnableSysKeyboard / SetSysInfoStringsRef（.h 内联） | h:68-69 | 设置软键盘开关 / 字符串表 |
| CDlgCalibTargetUseBoard::CDlgCalibTargetUseBoard | 13-66 | 板坐标默认 "0.0000"，板尺寸空串 |
| CDlgCalibTargetUseBoard::~CDlgCalibTargetUseBoard | 68-120 | 释放显示窗、十字、自建的板/图像 Mark 容器 |
| CDlgCalibTargetUseBoard::DoDataExchange | 122-151 | 2 个尺寸 + 16 个坐标编辑框、搜索模式单选 |
| BEGIN_MESSAGE_MAP | 154-206 | 18 对焦点事件、模式单选、自动 1/2、手动、计算、确定 |
| CDlgCalibTargetUseBoard::OnDestroy | 211-259 | 停线程、冻结相机、还原显示 |
| CDlgCalibTargetUseBoard::SetVisionAlignerRef | 261-287 | 同 TargetEx |
| CDlgCalibTargetUseBoard::UpdateDialogLanguage | 289-292 | 载入语言 |
| CDlgCalibTargetUseBoard::InitDlgItem | 294-418 | 只为目标位置建显示窗；建 2 组板/图像 Mark 容器 |
| CDlgCalibTargetUseBoard::SetGUI | 420-478 | 每窗 2 个可拖动十字（初始 (100,100)/(200,100)） |
| CDlgCalibTargetUseBoard::CameraGrab | 480-567 | 采集/停止切换 |
| CDlgCalibTargetUseBoard::UpdateDlgData | 569-794 | 界面↔板坐标/板尺寸互传 |
| CDlgCalibTargetUseBoard::UpdateDlgItem | 796-887 | 按目标位置数隐藏显示窗与编辑框（纯界面） |
| CDlgCalibTargetUseBoard::ThreadReceiveData | 889-930 | 事件 1 手动取点 / 2、3 自动搜 Mark1、Mark2 |
| CDlgCalibTargetUseBoard::SearchObjectPosManual | 932-1002 | 读十字中心作为两个 Mark 的图像坐标 |
| CDlgCalibTargetUseBoard::SearchObjectPosAuto1 | 1004-1054 | SingleCameraCalibBoardSearch(…,0) |
| CDlgCalibTargetUseBoard::SearchObjectPosAuto2 | 1056-1106 | SingleCameraCalibBoardSearch(…,1) |
| CDlgCalibTargetUseBoard::UpdateStatusBar | 1109-1114 | 状态栏 |
| CDlgCalibTargetUseBoard::IsStringNumerical | 1116-1138 | 允许首位 ±、数字与点 |
| CDlgCalibTargetUseBoard::OnInitDialog | 1140-1168 | 初始化→读配置→开采集→开通信→起线程 |
| CDlgCalibTargetUseBoard::WindowProc | 1173-1198 | 刷新图像/状态栏 |
| CDlgCalibTargetUseBoard::OnBnClickedRadioManualSearch | 1200-1235 | 手动/自动切换按钮可见性 |
| CDlgCalibTargetUseBoard::OnBnClickedBtnSearchObjectAll | 1237-1242 | 事件 1 |
| CDlgCalibTargetUseBoard::OnBnClickedBtnAutoSearchObjectPos1 | 1245-1250 | 事件 2 |
| CDlgCalibTargetUseBoard::OnBnClickedBtnAutoSearchObjectPos2 | 1253-1258 | 事件 3 |
| CDlgCalibTargetUseBoard::OnBnClickedBtnCalibObjectPos | 1264-1457 | 校验后对每个目标位置 ExecuteCalibrateBoard |
| CDlgCalibTargetUseBoard::OnBnClickedOk | 1460-1543 | 全成功才保存/复制 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibBoardSizeX | 1546-1565 | 校验数字，%.4f 回写 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibBoardSizeX | 1568-1596 | 软键盘输入并记日志 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibBoardSizeY | 1601-1619 | 同上（Y） |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibBoardSizeY | 1622-1649 | 同上（Y） |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject1PosY0 | 1655-1673 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject1PosY0 | 1676-1703 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject1PosX0 | 1710-1728 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject1PosX0 | 1731-1758 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject2PosY0 | 1763-1781 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject2PosY0 | 1784-1811 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject2PosX0 | 1814-1832 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject2PosX0 | 1835-1862 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject1PosY1 | 1865-1884 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject1PosY1 | 1887-1914 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject1PosX1 | 1917-1935 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject1PosX1 | 1938-1965 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject2PosY1 | 1968-1986 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject2PosY1 | 1989-2016 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject2PosX1 | 2019-2037 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject2PosX1 | 2040-2067 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject3PosY0 | 2070-2088 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject3PosY0 | 2091-2118 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject3PosX0 | 2121-2140 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject3PosX0 | 2143-2170 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject4PosY0 | 2173-2191 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject4PosY0 | 2194-2221 | 同上模式 |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject4PosX0 | 2224-2242 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject4PosX0 | 2245-2272 | 同上模式（日志文字误写“行号”） |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject3PosY1 | 2275-2293 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject3PosY1 | 2296-2323 | 同上模式（日志误写“对象3位置1”） |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject3PosX1 | 2326-2345 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject3PosX1 | 2348-2375 | 同上模式（日志误写） |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject4PosY1 | 2378-2396 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject4PosY1 | 2399-2426 | 同上模式（日志误写） |
| CDlgCalibTargetUseBoard::OnKillfocusEditValCalibrationObject4PosX1 | 2429-2447 | 同上模式 |
| CDlgCalibTargetUseBoard::OnSetfocusEditValCalibrationObject4PosX1 | 2450-2477 | 同上模式（日志误写） |

### DlgCalibTargetUseCode.h / .cpp（二维码固定坐标关联，模式 5）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgCalibTargetUseCode（.h，前 1-21 行是注释掉的旧声明） | h:32-115 | 显示窗、扩展下拉框、成功标志、线程、采集 |
| CDlgCalibTargetUseCode::CDlgCalibTargetUseCode | 14-46 | 成员清零 |
| CDlgCalibTargetUseCode::~CDlgCalibTargetUseCode | 48-67 | 移除标定图形并释放显示窗 |
| CDlgCalibTargetUseCode::DoDataExchange | 69-75 | 提示标签、扩展下拉框 |
| BEGIN_MESSAGE_MAP | 78-93 | 参数、两个空曝光按钮、4 个目标搜索、计算、确定 |
| CDlgCalibTargetUseCode::SetVisionAlignerRef | 99-127 | 同 TargetEx |
| CDlgCalibTargetUseCode::SetSysInfoStringsRef | 130-133 | 存指针 |
| CDlgCalibTargetUseCode::EnableSysKeyboard | 135-138 | 软键盘开关 |
| CDlgCalibTargetUseCode::InitDlgItem | 141-243 | 目标位置显示窗+标定图形；启用定位曝光时切二维码曝光 |
| CDlgCalibTargetUseCode::UpdateDlgItem | 245-291 | 按目标位置数隐藏控件（纯界面） |
| CDlgCalibTargetUseCode::WindowProc | 294-337 | 刷新图像、标定图形 |
| CDlgCalibTargetUseCode::ThreadReceiveData | 340-397 | 事件 1..4 → DmCodeSearch(N/2+0..3) |
| CDlgCalibTargetUseCode::CameraGrab | 400-490 | 采集/停止切换 |
| CDlgCalibTargetUseCode::DmCodeSearch | 493-522 | SingleCameraCalibDmCodeSearch(0,pos) |
| CDlgCalibTargetUseCode::UpdateStatusBar | 525-530 | 状态栏 |
| CDlgCalibTargetUseCode::UpdateDialogLanguage | 532-535 | 载入语言 |
| CDlgCalibTargetUseCode::OnInitDialog | 538-565 | 初始化→采集→通信→线程 |
| CDlgCalibTargetUseCode::OnDestroy | 568-613 | 停线程、还原 |
| CDlgCalibTargetUseCode::OnBnClickedButtonPos1CameraShutter | 616-619 | 空实现 |
| CDlgCalibTargetUseCode::OnBnClickedButtonPos2CameraShutter | 622-625 | 空实现 |
| CDlgCalibTargetUseCode::OnBnClickedBtnSearchTarget0MovePos0 | 628-633 | 事件 1 |
| CDlgCalibTargetUseCode::OnBnClickedBtnSearchTarget1MovePos0 | 636-641 | 事件 2 |
| CDlgCalibTargetUseCode::OnBnClickedBtnSearchTarget2MovePos0 | 643-648 | 事件 3 |
| CDlgCalibTargetUseCode::OnBnClickedBtnSearchTarget3MovePos0 | 651-656 | 事件 4 |
| CDlgCalibTargetUseCode::OnBnClickedBtnSetDmcodeParam | 660-683 | 二维码参数（板标定模式 SetIsBoardCalibrate(true)） |
| CDlgCalibTargetUseCode::OnBnClickedBtnCalibTargetPos | 686-807 | 每目标位置 ExecuteCalibrateDmCodeBoard |
| CDlgCalibTargetUseCode::OnBnClickedOk | 810-883 | 全成功才保存/复制，清二维码工具状态 |

### DlgCopyOtherWSCalibInfo.h / .cpp（跨工位复制标定，GBK）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgCopyOtherWSCalibInfo（.h） | h:7-56 | 6 个下拉框、复制类型单选、源/目的索引 |
| CDlgCopyOtherWSCalibInfo::CDlgCopyOtherWSCalibInfo | 13-25 | 初值 0 |
| CDlgCopyOtherWSCalibInfo::~CDlgCopyOtherWSCalibInfo | 27-30 | 空 |
| CDlgCopyOtherWSCalibInfo::DoDataExchange | 32-49 | 下拉框 CBIndex、单选 m_nCopyPosType |
| BEGIN_MESSAGE_MAP | 51-58 | OK/Cancel/4 个下拉变更 |
| CDlgCopyOtherWSCalibInfo::OnBnClickedOk | 64-79 | 确认“不可退操作”→锁鼠标→复制→解锁 |
| CDlgCopyOtherWSCalibInfo::OnBnClickedCancel | 81-85 | 关闭 |
| CDlgCopyOtherWSCalibInfo::OnInitDialog | 87-110 | 填工位列表“工位%d”，选中当前工位 |
| CDlgCopyOtherWSCalibInfo::SetCurSelectInfo | 112-190 | 按工位刷新大/小品种标定列表（"%03d|名称"） |
| CDlgCopyOtherWSCalibInfo::OnCbnSelchangeComboWsSrc | 192-196 | 刷新源 |
| CDlgCopyOtherWSCalibInfo::OnCbnSelchangeComboWsDst | 198-202 | 刷新目的 |
| CDlgCopyOtherWSCalibInfo::OnCbnSelchangeComboCalibSrcFa | 204-214 | 小品种选回 0 |
| CDlgCopyOtherWSCalibInfo::OnCbnSelchangeComboCalibDstFa | 216-226 | 小品种选回 0 |
| CDlgCopyOtherWSCalibInfo::OnCopyCalibInfoSrcToDst | 228-326 | 自身防复制、按类型生成位置表、算标定索引、复制 |
| CDlgCopyOtherWSCalibInfo::CopyCalibData | 328-364 | 同下标 CCalibratedInfo 整体赋值，SaveCalibDataInfo 存盘 |
| CDlgCopyOtherWSCalibInfo::ClipMouseCursor | 366-383 | 把鼠标锁在 1×1 像素/解锁 |

### DlgDistorCorrImage.h / .cpp（畸变校正）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgDistorCorrImage（.h） | h:22-133 | 输入/角点/结果图、Tile、阈值、结果 m_result、复制位置勾选 |
| CDlgDistorCorrImage::EnableSysKeyboard / SetSysInfoStringsRef（.h 内联） | h:107,109 | 软键盘/字符串表 |
| CDlgDistorCorrImage::CDlgDistorCorrImage | 13-30 | Tile=1、阈值=16、m_vbCopyPos=10×FALSE |
| CDlgDistorCorrImage::~CDlgDistorCorrImage | 32-34 | 空 |
| CDlgDistorCorrImage::DoDataExchange | 36-55 | TileX/Y、阈值、输出离群点、下拉、扩展序号、8 个复制勾选 |
| BEGIN_MESSAGE_MAP | 58-80 | 含 ON_WM_PAINT/QUERYDRAGICON（未实现，走基类） |
| CDlgDistorCorrImage::OnInitDialog | 84-165 | 系统菜单 About、显示窗接管、复制勾选默认值 |
| CDlgDistorCorrImage::UpdateDialogLanguage | 167-170 | 载入语言 |
| CDlgDistorCorrImage::InitDlgItem | 172-229 | 四段状态栏；模式下拉 3 项；图像下拉 3 项；扩展 |
| CDlgDistorCorrImage::OnBnClickedBtnLoadImage | 231-266 | 读 .bmp/.jpg/.png |
| CDlgDistorCorrImage::OnBnClickedBtnCalibrate | 269-406 | 棋盘/网格线/圆点三种标定 + 非线性投影校正 |
| CDlgDistorCorrImage::UpdateResultDate | 408-458 | 显示 16 个结果系数 |
| CDlgDistorCorrImage::OnEnSetfocusEditTileX | 460-480 | 软键盘 |
| CDlgDistorCorrImage::OnEnSetfocusEditTileY | 484-505 | 软键盘 |
| CDlgDistorCorrImage::OnEnSetfocusEditThre | 507-528 | 软键盘 |
| CDlgDistorCorrImage::OnEnKillfocusEditTileX | 530-550 | 正数校验，%.4f |
| CDlgDistorCorrImage::OnEnKillfocusEditTileY | 553-573 | 正数校验，%.4f |
| CDlgDistorCorrImage::OnEnKillfocusEditThre | 576-596 | 正数校验，atoi |
| CDlgDistorCorrImage::IsStringNumerical | 598-620 | 允许首位 ± |
| CDlgDistorCorrImage::IsStringPositiveNumerical | 622-644 | 只允许首位 + |
| CDlgDistorCorrImage::UpdateDisplay | 646-698 | 按下拉显示输入/角点十字/结果 |
| CDlgDistorCorrImage::OnGuiDisplayMouseMove | 700-738 | 状态栏第 4 段显示像素坐标与 RGB |
| CDlgDistorCorrImage::OnCreate | 740-765 | 只调基类（旧状态栏代码已注释） |
| CDlgDistorCorrImage::OnDestroy | 767-814 | 释放、冻结相机、还原显示 |
| CDlgDistorCorrImage::OnCbnSelchangeComboImageList | 816-820 | 刷新显示 |
| CDlgDistorCorrImage::OnBnClickedOk | 822-847 | RMS==0 提示；收集复制勾选 |
| CDlgDistorCorrImage::OnBnClickedCancel | 850-854 | 关闭 |
| CDlgDistorCorrImage::OnBnClickedBtnGrabImage | 857-940 | 采集/停止并把当前帧克隆为输入图 |
| CDlgDistorCorrImage::SetVisionASMRef | 942-952 | 接管某位置显示窗 |
| CDlgDistorCorrImage::UpdateStatusBar | 954-959 | 状态栏 |
| CDlgDistorCorrImage::OnBnClickedButtonImageWarp | 961-1034 | 用已有结果重新校正当前输入图 |

### DlgDmCodeCalibrateTool.h / .cpp（二维码标定定位工具参数页，嵌在 CDlgSearch 的 Tab 中）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgDmCodeCalibrateTool（.h） | h:8-71 | 解码/角点参数成员 |
| CDlgDmCodeCalibrateTool::CDlgDmCodeCalibrateTool | 13-30 | 参数缺省值 |
| CDlgDmCodeCalibrateTool::~CDlgDmCodeCalibrateTool | 32-34 | 空 |
| CDlgDmCodeCalibrateTool::DoDataExchange | 36-51 | 12 个控件 |
| BEGIN_MESSAGE_MAP | 54-68 | 训练图、焦点、全图、训练、解码方式 |
| CDlgDmCodeCalibrateTool::OnBnClickedBtnGetTrainImage | 74-96 | 输入图→训练图 |
| CDlgDmCodeCalibrateTool::UpdateControlDisplay | 97-158 | 彩色图才显示通道单选 |
| CDlgDmCodeCalibrateTool::UpdateTrainData | 160-180 | 通道参数双向同步 |
| CDlgDmCodeCalibrateTool::UpdateSearchData | 182-247 | 搜索参数双向同步 |
| CDlgDmCodeCalibrateTool::SetSearchToolLevel | 249-257 | 只做取值校验，实际无动作 |
| CDlgDmCodeCalibrateTool::UpdateDialogLanguage | 259-263 | 载入语言 |
| CDlgDmCodeCalibrateTool::CheckDlgDataValidation | 265-299 | 钳到缺省值 |
| CDlgDmCodeCalibrateTool::OnInitDialog | 302-331 | 语言、按钮主题 |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditValDmcodemaxnum | 334-356 | 软键盘“识别个数” |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditValDmcodemaxtime | 359-381 | 软键盘“解码时间” |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditValDmcodegridthre | 384-406 | 软键盘“强度阈值” |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditValDmcodegridsize | 409-431 | 软键盘“单元尺寸” |
| CDlgDmCodeCalibrateTool::OnBnClickedBtnDmcodeFullimage | 434-448 | 二维码搜索框设为全图 |
| CDlgDmCodeCalibrateTool::OnBnClickedBtnCornersFullimage | 451-465 | 角点搜索框设为全图 |
| CDlgDmCodeCalibrateTool::OnBnClickedBtnTrain | 468-505 | 校验→同步→训练 |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditSampleLevel | 508-530 | 软键盘“采样水平” |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditMinBarSize | 533-555 | 软键盘“最小尺寸” |
| CDlgDmCodeCalibrateTool::OnEnSetfocusEditMaxBarSize | 558-580 | 软键盘“最大尺寸” |
| CDlgDmCodeCalibrateTool::OnDmcodeMethodChange | 582-603 | 只 UpdateData（启停逻辑已注释） |
| CDlgDmCodeCalibrateTool::OnBnClickedRdoDmcodeMethodDefault | 604-608 | 转调 |
| CDlgDmCodeCalibrateTool::OnBnClickedRdoDecodeMethodVsb | 611-615 | 转调 |

### DlgDmCodeShutterSetting.h / .cpp（二维码参数界面的曝光滑条）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgDmCodeShutterSetting（.h） | h:8-35 | m_pParent=CDlgCalibTargetDmcodeParam |
| CDlgDmCodeShutterSetting::SetSysInfoStringsRef（.h 内联） | h:26 | 存指针 |
| CDlgDmCodeShutterSetting::CDlgDmCodeShutterSetting | 14-21 | pParent 强转为父对话框 |
| CDlgDmCodeShutterSetting::~CDlgDmCodeShutterSetting | 23-25 | 空 |
| CDlgDmCodeShutterSetting::DoDataExchange | 27-31 | 滑条 |
| BEGIN_MESSAGE_MAP | 34-37 | HSCROLL、复位 |
| CDlgDmCodeShutterSetting::OnBnClickedBtnReset | 42-53 | 回到环境曝光 |
| CDlgDmCodeShutterSetting::OnInitDialog | 56-88 | 滑条范围/位置 |
| CDlgDmCodeShutterSetting::OnHScroll | 89-120 | 实时下发 |
| CDlgDmCodeShutterSetting::UpdateDialogLanguage | 122-125 | 载入语言 |

### DlgManualSearchCalib.h / .cpp（手动选点）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| #define GUICROSSXYSIZE 100; | h:13 | 带分号的宏，未被使用 |
| class CDlgManualSearchCalib（.h） | h:15-142 | 十字列表、步长、Mark 类型、搜索图 |
| CDlgManualSearchCalib::EnableSysKeyboard / SetTipInfo（.h 内联） | h:73,80 | 软键盘/标题备注 |
| CDlgManualSearchCalib::CDlgManualSearchCalib | 13-53 | 步长 0.5、步长档 2、连续模式 0 |
| CDlgManualSearchCalib::~CDlgManualSearchCalib | 55-87 | 释放显示窗 |
| CDlgManualSearchCalib::DoDataExchange | 89-107 | 步长编辑、步长档 0..3、移动方式 0..1、线交叉勾选 |
| BEGIN_MESSAGE_MAP | 110-125 | 采集、OK/Cancel、定时器、方向键、拖动/双击/移动 |
| CDlgManualSearchCalib::SetVisionAlignerRef | 131-153 | 接管一个位置的显示窗与主窗 |
| CDlgManualSearchCalib::OnInitDialog | 155-172 | 语言→控件→十字 |
| CDlgManualSearchCalib::InitDlgItem | 174-328 | 标题（4 种类型）、显示搜索图、十字标签 |
| CDlgManualSearchCalib::UpdateStatusBar | 330-335 | 状态栏 |
| CDlgManualSearchCalib::OnDestroy | 338-375 | 未采集则恢复采集、还原显示与主窗 |
| CDlgManualSearchCalib::WindowProc | 378-399 | 刷新图像/状态栏 |
| CDlgManualSearchCalib::UpdateBtnLiveGrab | 401-455 | 死代码（无调用者） |
| CDlgManualSearchCalib::SetGUI | 457-484 | 摆放 m_nMarkNum 个十字 |
| CDlgManualSearchCalib::OnBnClickedBtnSerialGrab | 486-540 | 单相机采集/停止 |
| CDlgManualSearchCalib::OnBnClickedOk | 543-618 | 十字中心→m_mpMarkImagePos |
| CDlgManualSearchCalib::OnBnClickedCancel | 621-625 | 关闭 |
| CDlgManualSearchCalib::OnTimer | 629-649 | 定时器 1..4→上下左右 |
| CDlgManualSearchCalib::SetMarkType | 652-655 | 设 m_nType |
| CDlgManualSearchCalib::OnBnClickedBtnUp | 658-662 | y−步长 |
| CDlgManualSearchCalib::OnBnClickedBtnDown | 665-670 | y+步长 |
| CDlgManualSearchCalib::OnBnClickedBtnLeft | 673-679 | x−步长 |
| CDlgManualSearchCalib::OnBnClickedBtnRight | 682-689 | x+步长 |
| CDlgManualSearchCalib::OnUp | 692-723 | 转调（旧实现已注释） |
| CDlgManualSearchCalib::OnDown | 725-744 | 转调 |
| CDlgManualSearchCalib::OnLeft | 746-765 | 转调 |
| CDlgManualSearchCalib::OnRight | 767-786 | 转调 |
| CDlgManualSearchCalib::CheckMoveStepValid | 788-848 | 校验编辑框，但步长最终由档位决定 |
| CDlgManualSearchCalib::PreTranslateMessage | 850-905 | 连续模式：按下起 25 ms 定时器，抬起停 |
| CDlgManualSearchCalib::OnEnSetfocusEditStepLength | 908-926 | 软键盘 |
| CDlgManualSearchCalib::UpdateDialogLanguage | 928-931 | 载入语言 |
| CDlgManualSearchCalib::OnGuiDisplayDrapStop | 933-954 | 被选中的十字执行 Dragging() |
| CDlgManualSearchCalib::OnGuiDisplayDoubleClick | 957-998 | 只有 1 个十字时双击处即十字中心 |
| CDlgManualSearchCalib::OnGuiDisplayMouseMove | 1000-1039 | 状态栏显示坐标与 RGB |
| CDlgManualSearchCalib::MoveCrossFunc | 1042-1064 | 移动选中（单十字时无需选中）的十字 |
| CDlgManualSearchCalib::OnBnClickedCheckEnableLineCross | 1068-1079 | 十字/直线交叉模式切换 |
| CDlgManualSearchCalib::SetSearchImage | 1081-1093 | 设置待选点图像（无效图返回 FALSE） |
| CDlgManualSearchCalib::RestoreDisplay | 1095-1107 | 同 OnDestroy 的还原部分 |

### DlgShowCalibrateInfo.h / .cpp（标定结果评价表）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgShowCalibrateInfo（.h） | h:8-39 | 列表控件 + 图标表 |
| CDlgShowCalibrateInfo::CDlgShowCalibrateInfo | 13-17 | 指针置空 |
| CDlgShowCalibrateInfo::~CDlgShowCalibrateInfo | 19-22 | 指针置空 |
| CDlgShowCalibrateInfo::DoDataExchange | 24-28 | 列表 |
| BEGIN_MESSAGE_MAP | 31-32 | 空 |
| CDlgShowCalibrateInfo::SetVisionAlignerRef | 37-40 | 存指针 |
| CDlgShowCalibrateInfo::FixCalibrateResultImageAnaysisData | 42-1024 | 12 点标定走位 8 项评价（XD/YD/XY 分支在 386-1016 整段注释） |
| CDlgShowCalibrateInfo::ShowCalibrateResult | 1026-1225 | 矩阵、基准坐标、轴位置、分辨率、视野 7 项 |
| CDlgShowCalibrateInfo::OnInitDialog | 1227-1433 | 建 15 行 + 每位置两列，逐列填充 |

### DlgSysKindCalibSetting.h（仅声明，634 行）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgSysKindCalibSetting | h:13-634 | “品种-标定”设置页声明（实现不在本分片） |
| CDlgSysKindCalibSetting::SetProdPatternChangedStatus（内联） | h:71 | 置模板改动标志 |
| CDlgSysKindCalibSetting::EnableSysKeyboard（内联） | h:105 | 软键盘开关 |

## 工作原理

### 1. 关联界面的选择与前提（调用方 DlgVisionRunAlignInfo.cpp:1610-1645、1715-1745）
- 只在 `m_bTargetObjectCamSeparate` 为真时可进入。按 `GetCalibTargetMarkPatternMode()` 选界面：5 `eFixCoordinateDmCodeCalib`→CDlgCalibTargetUseCode；6 `eFixCoordinateBoardCalib`→CDlgCalibTargetUseBoard；其余（0 单模板单 Mark、1 双模板单 Mark、2 单模板多 Mark、3 `eSinglePatternGuanlian4Point`、4 `eDmCodeCalib`）→CDlgCalibTargetEx（枚举见 CBBInclude/vsAlignToolParam.h:411-421）。
- 三个界面都调用 `SetVisionAlignerRef`：把视觉对象各位置原显示窗存起来并置空、主窗口换成自己；关闭时还原（DlgCalibTargetEx.cpp:349-375、3498-3505）。视觉对象通过向主窗口发 `WM_UPDATE_DISPLAY_IMAGE / WM_UPDATE_STATUSBAR_INFO / WM_UPDATE_CALIBRATE_TARGET_GRAPHIC / WM_CALIB_MANUAL_SELECT_MARK(=WM_USER+85)` 驱动界面（DlgCalibTargetEx.cpp:3407-3458；宏定义 vsBaseVisionAlign.h:105）。

### 2. CDlgCalibTargetEx：目标↔对象“关联”流程
**启用条件**：分离且 N∈{2,4,6,8,10}，否则确定/计算/取轴/全部搜索按钮禁用（DlgCalibTargetEx.cpp:755-813）。

**按钮→线程事件**（UI 只写 `m_nEvent` 与 `m_nSearchPosIndex`，工作线程每 100 ms 轮询执行，DlgCalibTargetEx.cpp:2025-2104、3557-3649）：

| 事件 | 值 | 按钮 | 执行 |
|---|---|---|---|
| ObjectSearchMovePos1 | 1 | 对象 i 移动位置 1 | 二维码：DmCodeSearch(i)；否则 SearchObjectMovePos1(i) |
| TargetSearchMovePos1 | 2 | 目标 i 移动位置 1 | 二维码：DmCodeSearch(i+N/2)；否则 SearchTargetMovePos1(i+N/2) |
| ObjectSearchMovePos2 | 3 | 对象 i 移动位置 2 | SearchObjectMovePos2(i) |
| TargetSearchMovePos2 | 4 | 目标 i 移动位置 2 | SearchTargetMovePos2(i+N/2) |
| GetBasePlatformAxis | 5 | 获取平台基准位置 | `GetCalibAlignerTargetPlatformAxisPos(0)`（vsXYDVisionAlign.cpp:37877），结果存 `m_bCommGetPlatformAxisPosSuccess` |
| SendTargetImagePos | 6 | 发送目标靶标坐标 | CommSendTargetImagePos |
| GetTargetImagePos | 7 | 获取目标靶标坐标 | CommGetTargetImagePos |

取基准轴位置前弹框“请确认平台轴当前位置为对位拍照基准位置（平台对象拍照位置）!”（DlgCalibTargetEx.cpp:3697）。

**单次定位**（DlgCalibTargetEx.cpp:2167-2564）：四个 Search* 都调 `SingleCameraCalibAlignerTargetSearchExFTGT(0, pos, moveIdx)`（vsXYDVisionAlign.cpp:31657），moveIdx=0/1 对应“移动位置 1/2”。成功后 `m_vpmpCalibMarkImagePos = GetCalibMarkImagPos()`（指向视觉对象内部的 `vector<CMarkImagePos*>`，外层下标=移动位置，内层=位置）。画十字：
- 普通模式：取 `GetMarkImagePos(pos)` 的主点 (PosX,PosY)，对象十字转 45°、目标 0°，尺寸 100×100；移动位置 1 红色，2 绿色。
- `eSinglePatternGuanlian4Point`：一个模板给多个辅助点；移动位置 1 显示辅助点 0、1，移动位置 2 显示辅助点 2、3（DlgCalibTargetEx.cpp:2196-2206、2298-2307）。与手动选点 `m_nType==2` 的写法一致（移动 0 写辅助点 i，移动 1 写辅助点 i+2，DlgManualSearchCalib.cpp:556-585）。
- 状态栏文字固定为“位置%d,对象/目标搜索成功/失败”（%d=pos+1）。

**计算**（DlgCalibTargetEx.cpp:3808-3819）：`m_eMidPlatformType==ePlatformXYPD` 走 CalibCaluObject，否则 CalibCaluTarget。共同前提：
1. 若 `optionInfo.m_bTarObjCamSepNoAxisCalib` 为假（需读轴关联），必须先取到基准轴位置，否则“标定失败 / 请获取平台轴位置”（2795-2812、3034-3051）。
2. 非二维码：`m_vpmpCalibMarkImagePos.size()>=2`，且每个移动位置 × 全部 N 个位置的 Mark 都 OK（2937-2964）。
3. 循环 i∈[0,N/2)：
   - CalibCaluTarget：`ExecuteCalibrate(marks, i+N/2+N*ex, 1)`（vsBaseVisionAlign.cpp:37490；内部先 `SetCalibPlatformMoveSearchResult(marks, nCalibPos%N)` 再调对位工具 `ExecuteCalibrate(nCalibPos, nMarkType)`）。
   - CalibCaluObject：`ExecuteCalibrateFCBS(marks, i+N*ex, 2)`（vsBaseVisionAlign.cpp:37566）。
   - 二维码（非 PLC 交换）：要求 `m_vDmCodeCalibTool[k].IsSearchValid()` 全真；Target 版 `ExecuteCalibrateDmCode(i+N/2+N*ex, i+N*ex)`，Object 版参数对调 `ExecuteCalibrateDmCode(i+N*ex, i+N/2+N*ex)`（2893、3086）。
   - 二维码 + `m_nTarInfoCommModeInDiffPC==2`（PLC 交换图像坐标）：要求 `m_vDmCodeImagePos[k]` 每个都有 9 点（`GUANLIANBOARDNUM=9`，vsVisionAlignDef.h:48）且全 OK；`ExecuteCalibrateDmCode(target, object, 目标 9 点图像坐标, 对象 9 点图像坐标)`（2868-2890）。
4. 结果：每位置成功标志写 `m_vbCalibTargetPosSuccess[i]`；状态栏第 2 段逐个拼“目标位置%d标定成功！/失败！”（%d = i+1+N/2），第 1 段全成功才“标定成功”。

**确定**（DlgCalibTargetEx.cpp:3822-3976）：
1. 全部 `m_vbCalibTargetPosSuccess` 为真才保存，否则“保存失败”并留在界面。
2. `m_bAutoCopyCalibData`：`ExecuteCopyCalibrateData(XYPD?1:2, ex)`——类型 1 以“扩展块内第一个对象位置”为源复制到其余对象位置，类型 2 以第一个目标位置为源复制到其余目标位置，随后 SetCurCalibratedInfo + SaveCalibratedInfoToCurProduct（vsBaseVisionAlign.cpp:37512-37563）；否则直接 SetCurCalibratedInfo(全部) + SaveCalibratedInfoToCurProduct(全部)。
3. RecordCalibTargetVisionAlign 写过程日志（见下）。
4. 把视觉对象里全部关联 Mark 的 `m_vbOK` 清为 FALSE（3884-3897），所以成功保存后“加载上次 Mark”会失败。
5. 二维码 + `m_bSaveCalibData`：存记录到 `<DataRecordDirectory>\CalibRecordData\ProdcutIndex%d\GuanLian\Ex%d`（拼写 Prodcut 原样），每个二维码工具存输入图“`YYYYMMDD_HH_MM_SS Pos%d_ImageInput.bmp`”、角点文件“`YYYYMMDD_HH_MM_SS Pos%d_InterCrossPoint.txt`”（内容 `\n<点数>\n` 后每行 `%0.2lf,%0.2lf`），以及 `GuanLian_Result.csv`（3907-3948）。
6. 二维码：所有二维码工具 SetSearchValid(FALSE)、清搜索/关联结果；ResetCameraShutter；OnOK。

**取消**：只清二维码工具状态、ResetCameraShutter（3979-3999），已算出的标定结果不会回滚（已在视觉对象内存里，只是未存盘/未下发）。

**加载上次 Mark**（3719-3770）：视觉对象的关联 Mark 只要有任何一个 OK，就整体拿来复用并重画（UpdateMarkImageShow），不要求齐全。

**双击显示窗改模板**（3508-3555、2680-2772）：模式 4（二维码）、1（双模板单 Mark）不响应；启用“定位时设置相机曝光”（`m_bEnableSearchShutter`）时拒绝（“无法在关联界面中修改模板”）。否则冻结该相机、暂停刷新、打开 CDlgSearch（标题“位置%d关联模板设置”，`m_nModeType=eCalibObjectModel`），确定后 `SetRepoAlnCalibTargetSearchTool(product,pos,0,tool)` + `SaveAlnCalibTargetSearchToolRepository(product)`。内存或磁盘使用率告警且该位置还没有模板时禁止新建（“注意 / 磁盘不足”）。

### 3. 关联曝光（CDlgCalibTargetEx + CDlgCalibTargetShutterSetting）
- 配置键：`vsConfig->m_vCameraParam[cam].m_dCalibTargetShutter`（单位 ms）。打开界面时（非二维码）对每个位置：先读系统曝光 `GetPosCameraShutter`，若关联曝光 ≤0.01 则用系统曝光替代（只改内存），再 `SwitchToSearchShutter(pos, 关联曝光)`（DlgCalibTargetEx.cpp:1625-1659）。
- 二维码模式：曝光取 `pProductData->m_vDMcodeCalib[pos].m_dShutter`（≥0.001 才切），`m_bEnableSearchShutter` 判断被注释（Summer0213），总是切（DlgCalibTargetEx.cpp:713-733）。启用定位曝光或二维码时隐藏 12 个曝光按钮（995-1019）。
- 曝光按钮：对象 k→pos=k，目标 k→pos=k+N/2（3651-3672）。滑条：位置 `pos=int((t+0.005)/0.01)`，范围 `[ceil(min/0.01), floor(max/0.01)]`，值 `t=pos×0.01` ms，拖动即 `SwitchToSearchShutter`，日志“修改位置%d[曝光]由%lf到%lf”（等级 6）（DlgCalibTargetShutterSetting.cpp:58-127）。“复位”回到调用方传入的 `m_dEnvironmentShutter`（弹框前 GetPosCameraShutter 的值）。
- 确定→写 `m_dCalibTargetShutter` 并 `SaveCameraInfo()+SaveJobCameraInfo()` 存盘；取消→切回打开前的关联曝光（DlgCalibTargetEx.cpp:1730-1743）。
- 退出（OK/Cancel）`ResetCameraShutter`：每相机 `UpdateCameraShutter(j)`、`UpdateCameraGain(j)`，每位置按 `m_vImageRoi[cam].m_dGamma` 设 Gamma（1662-1690）。
- CDlgDmCodeShutterSetting 与之同构，只是位置与视觉指针从父对话框 CDlgCalibTargetDmcodeParam 取；调用方确定后写 `m_vtmpDmCodeParam[pos].m_dShutter`（DlgCalibTargetDmCodeParam.cpp:1492-1505）。

### 4. 二维码关联跨 PC 交换（`m_nTarInfoCommModeInDiffPC`：0 不交换、1 交换平台坐标和轴位置、2 交换图像坐标和轴位置；vsVisionAlignDef.h:1071 等）
- `m_bObjectInDifferentComputer` 为真 = 本机是**对象端**：显示“获取目标靶标坐标”，隐藏全部目标搜索与目标曝光按钮；`m_bTargetInDifferentComputer` 为真 = 本机是**目标端**：显示“发送目标靶标坐标”，隐藏对象按钮、计算与确定（DlgCalibTargetEx.cpp:904-990）。
- DmCodeSearch 成功后（模式 2）：目标端搜目标位置→`GetDmCodeImageBoardPos(0,pos,img,board)`；对象端搜对象位置→`GetDmCodeImageBoardPos(1,…)`（2140-2161；实现 vsXYDVisionAlign.cpp:48658）。
- 发送（目标端，2578-2624）：遍历 `m_vDmCodeBoardPos` 的后半（目标位置），每个必须恰 9 点且全 OK，收集位置号与 9 个板坐标→`CommuciateSendDmCodeBoardAbsPos(0, 位置表, 板坐标)`（vsXYDVisionAlign.cpp:40997）。
- 获取（对象端，2627-2678）：`CommuciateGetDmCodeBoardAbsPos(0, 位置表, 图像坐标, 板坐标)`（vsXYDVisionAlign.cpp:40815）；位置号必须在 [N/2,N)；第 k 个位置的第 j 点取 `vImagePos[k*9+j]`→`m_vDmCodeImagePos[pos]`，板坐标→`m_vDmCodeBoardPos[pos−N/2]`。

### 5. 关联记录格式
**CSV**（GetCalibResultCString + SaveCSVFile，DlgCalibTargetEx.cpp:3283-3404）：文件 `<dir>\GuanLian_Result.csv`，以追加打开，文件原不存在才写表头 `关联时间,位置,h0,h1,h2,h3,h4,h5,h6,h7,h8`。每次一行起头 `YYYY-MM-DD-HH-MM-SS-mmm,`，随后对每个目标位置 p∈[N/2,N)（扩展时取信息 `p+ex*N`）：`p+1,` + h0..h8 各 `%.6f,`；分离且模式 3 或 4 时再加最大误差 `GetMarkPlatformCoordPosRefineOffset().GetPosX()` 的 `%.3f,`；然后 `\n,`。整行最后再补 `\n`。H 读不到时默认单位阵。

**过程日志**（RecordCalibTargetVisionAlign，4001-4205）：仅当 `vsConfig->m_DataRecord.m_bAlignerSearchPltfmInfo`。写入 `m_strCalibrateProcessPath3`。对每个 i∈[0,N/2)：object=i+N*ex，target=i+N/2+N*ex。
- 无轴关联（`m_bTarObjCamSepNoAxisCalib`）：target 的 H 是“目标图像→对象图像”的关联矩阵 Hc，object 的 H 是“对象图像→对象平台”的标定矩阵 Hb，记录 **H = Hb·Hc**（目标图像→对象平台）；否则直接记录 target 的 H。
- 像素分辨率 r = (√(h0²+h1²) + √(h3²+h4²)) / 2（%.2f）；“轴夹角” = (atan2(h0,h1) + atan2(h4,−h3)) / 2（弧度，%.2f）；基准 Mark 平台/图像坐标；模式 4 再记最大图像误差点（辅助点 0=目标点、1=对象点）与误差值。
- 随后 `CalculateCalibTargetProcessData(target, object, 目标点, 对象点, 目标→对象, 对象→目标)`（vsBaseAlignTool.cpp:32526），只用 `IsAllMarkImagePosOK()` 的移动位置的主点；RecordCalibTargetAlignToolData 逐点写“对象图像 / 目标转对象图像 / 差值”和“目标图像 / 对象转目标图像 / 差值”，差值 = 变换值 − 实测值（4207-4256）。

### 6. CDlgCalibTargetUseBoard：棋盘格固定坐标关联（模式 6）
- 只为目标位置建显示窗：第 i 个窗挂到位置 `i+m_nTargetPosNum`（DlgCalibTargetUseBoard.cpp:306-319）。
- **参数**（每目标位置 k=0..3，两枚板上 Mark m=0/1）：编辑框 `CalibrationObject{k+1}Pos{X,Y}{m}`，日志把 X 叫“列号”、Y 叫“行号”，即 Mark 在棋盘格上的列/行坐标；`CalibBoardSize{X,Y}` 日志名“靶标尺寸间隔设置”，即格距。显示/存储 `%.4f`；失焦校验 `IsStringNumerical`（首位可 ±），非法则回写旧值（1546-2477）。
- 存储：保存方向写 `m_vpmpCalibMarkBoardPos[m]->SetMarkImagePos(k+nTarget, TRUE, (X,Y))`，板尺寸→`m_vCalibBoardSize`；加载方向从当前产品 `m_vpCalibratedInfo[k+nTarget]->GetCalibBoardMarkBoardCoordPos()` 读，板尺寸只从 k=0 读，缺失时坐标 "0.0000"、尺寸 "1.0"（569-794）。
- **两种取点**（单选 `m_nSearchMode` 0 手动 / 1 自动）：手动=用户拖动每窗两个十字（标签“移动位置1/2”，实为 Mark1/2），点“搜索”后读十字中心写入 `m_vpmpCalibMarkImagePos[m].m_vPos[j+nTarget]`，**全部 N 个位置都置 OK**（含未用的对象位置 (0,0)）（932-1002）；自动=对每个目标位置 `SingleCameraCalibBoardSearch(0,pos,m)`（vsXYDVisionAlign.cpp:37419），结果引用视觉对象的 `GetCalibMarkImagPos()`。
- **计算**（1264-1457）：要求正在采集且对位工具非空；`UpdateDlgData(TRUE)`；检查所选 Mark 容器至少 2 个且目标位置全 OK；对每个目标位置 `ExecuteCalibrateBoard(图像 Mark, 板 Mark, 板尺寸, pos+N*ex, 1)`（vsBaseVisionAlign.cpp:37673：设置搜索结果、板尺寸、板坐标后调 `ExecuteCalibrateBoardEX`）。状态文字“目标位置%d标定成功！”（%d=pos+1）。
- **确定**：全部目标位置成功才保存；自动复制时 `ExecuteCopyCalibrateData(1, ex)`，否则 SetCur + SaveToCurProduct（1460-1543）。

### 7. CDlgCalibTargetUseCode：二维码固定坐标关联（模式 5）
- 目标位置显示窗 + 标定图形（AddGuiCalibrateGraphicsToDisplay）；启用定位曝光时按产品 `m_vDMcodeCalib[i].m_dShutter`（≥0.001）切曝光（DlgCalibTargetUseCode.cpp:141-243）。
- 4 个搜索按钮→事件 1..4→`SingleCameraCalibDmCodeSearch(0, N/2+k)`（vsXYDVisionAlign.cpp:36356）。两个曝光按钮为空实现。
- **计算**（686-807）：要求采集中、对位工具非空、目标位置的二维码工具搜索有效；对每个目标位置取二维码工具的角点图像坐标 `GetCornersImagePos` 与标签坐标 `GetCornersLabelPos`，图像中心 = (显示图宽/2, 高/2)，`ExecuteCalibrateDmCodeBoard(pos+N*ex, 1, 图像点, 板点, 中心)`（vsBaseVisionAlign.cpp:37170）。
- 确定同 UseBoard（复制类型也是 1），成功后清二维码工具状态。无取消处理（基类 OnCancel，不清二维码状态、不恢复曝光）。

### 8. CDlgManualSearchCalib：手动选点（被 vsBaseVisionAlign.cpp:53711-53935 等处调用）
- `m_nType`：0 目标 Mark、1 对象 Mark、2 关联、3 检测；标题分别“平台%d-目标位置%d-手动选点%s / 对象位置 / 关联位置%d-移动位置%d / 检测位置%d-点%d”（DlgManualSearchCalib.cpp:211-229）。
- 关联入口 `ExecuteCalibManualSelectMark(pos, moveIdx, markNum)`：moveIdx∈{0,1}、markNum∈{1,2}，用该位置最近搜索图，确定后覆盖 `m_vpmpCalibMarkImagePos[moveIdx]` 的 `m_vbOK[pos]/m_vPos[pos]`（vsBaseVisionAlign.cpp:53916-53965）。CDlgCalibTargetEx 在收到 `WM_CALIB_MANUAL_SELECT_MARK` 时拆包 `LOWORD(wParam)=pos, HIWORD(wParam)=moveIdx, lParam=markNum` 转调（DlgCalibTargetEx.cpp:3443-3451）。
- 十字初始位置：第 it 个十字中心 x=100+400·(it%2)，y=100+300·⌊(it+0.5)/2⌋+moveIdx·200，宽高 4000（457-475）；标签关联时“移动位置%d-Mark%d”，否则“Mark%d”。
- 微调：方向键每次 ±步长；**步长由档位决定**：档 0→0.25、1→0.5、2→1、3→5 像素，编辑框只做格式校验（788-848）。移动方式 0=连续（按下起 25 ms 定时器，抬起停），1=单步（850-905）。多十字时只移动被选中的，单十字时总移动（1042-1064）。双击只在单十字时把十字移到双击处（957-998）。
- 确定（543-618）：结果 `m_mpMarkImagePos` 只有 1 个元素。关联：主点=Mark1，辅助点 moveIdx=0 写 [i]、=1 写 [i+2]；其他类型：主点=最后一个十字中心；启用“直线交叉”时辅助点 0=横线中心、1=竖线中心。
- 退出：若本对话框未处于采集，则 `GrabPosCamera` 恢复实时采集，还原显示与主窗（338-375）。

### 9. CDlgDistorCorrImage：镜头畸变/投影校正（调用方 DlgSysKindCalibSetting.cpp:7695-7760）
- 输入：Tile X/Y（格子物理尺寸，>0，缺省 1，`%.4f`）、阈值（缺省 16，整数）、输出离群点开关、模式（0 棋盘格 `sfCalibtareQuad(img,TileX,TileY,result,imgCorners,objCorners,thre,outPoints,param)`、1 网格线 `sfCalibtareGridLine`、2 圆点 `sfCalibtareDotTarget`）。`scFiducialParam` 的 m_bFiducial/m_bCenter 固定 FALSE。彩色图先转灰度（DlgDistorCorrImage.cpp:269-356）。
- 结果类型 `scCalibrateResult::eNonlinearProject`；用 `scImageWarp(result, (W,H)).ExecuteProjectAndLensWarp(in,out,false)` 生成校正图，状态栏“校正耗时：%.2f ms”。显示系数：XX、XY、XC、YX、YY、YC、DX、DY（投影 8 参）、K（`%.5f`，径向畸变）、TX、TY、SX、SY、Rotate°、Skew°（`%.4f`）、RMS（`%.2f`）（408-458）。
- “校正”按钮要求图像尺寸等于标定时尺寸、模式为非线性投影（961-1034）。
- 确定：RMS==0 时询问“未进行畸变校正，确定要保存数据？”；把复制勾选读入 `m_vbCopyPos`。调用方把 `m_result` 写入 `m_vpCalibratedInfo[pos+ex*N]->m_result`，并复制到勾选的位置；Tile/阈值/离群点写回 `m_vdCalibTileX/Y, m_vnThre, m_vbEnableOutPoints`。复制勾选的缺省：自动复制标定时，未分离则全勾；分离则只勾与当前位置同侧（对象或目标）的位置（84-158）。

### 10. CDlgDmCodeCalibrateTool：二维码标定定位工具参数（CDlgSearch Tab 页，DlgSearch.cpp:84、2543-2546）
| 控件 | 字段（CDmCodeCalibrateSearchDataParam.m_DmCodeSearchParam.*） | 缺省 | 校验（CheckDlgDataValidation） |
|---|---|---|---|
| 识别个数 | m_FindDMCodePara.m_nMaxCodeNum | 1 | <1→1 |
| 解码时间 | m_FindDMCodePara.m_nWaitingTime（ms） | 1000 | <0→1 |
| 强度阈值 | m_FindCornerPara.m_dGridThre | 16 | <0→（误写成 GridSize=16） |
| 单元尺寸 | m_FindCornerPara.m_dGridSize | 1 | <0→1 |
| 输出离群点 | m_FindCornerPara.m_bOutputOutPoints | FALSE | — |
| 重新解码 | m_bEnableReDecode | FALSE | — |
| 解码方式单选 | m_FindDMCodePara.m_methodDecode（0 默认 / VSB） | 0 | — |
| 镜像单选 | m_FindDMCodePara.m_modeMirror | 2 | — |
| 采样水平 | m_FindDMCodePara.m_nSampleLevel | 1 | ≤0→1 |
| 最小/最大尺寸 | m_nMinBarSize / m_nMaxBarSize | 20 / 500 | ≤0→20 / ≤0→500 |
| 通道单选（训练参数） | CDmCodeCalibrateTrainDataParam.m_nImageChannel（0 灰、R、G、B） | 0 | 训练图为 RGB24/32 才显示 |
“二维码全图/角点全图”把训练 GUI 参数的 `m_DmCodeSearchRect / m_CornersSearchRect` 设为 (0,0,W,H)。训练：校验→写参数→SetTrainImage→Train()（DlgDmCodeCalibrateTool.cpp:468-505）。

### 11. CDlgShowCalibrateInfo：标定评价表（调用方 DlgVisionRunAlignInfo.cpp:3333）
- 列数：分离时 N/2 个（扩展时 (Max+1)·N/2），否则 N 个（扩展 (Max+1)·N）；每个位置两列“具体值 / 评价结果”，图标 1=OK、2=NG（DlgShowCalibrateInfo.cpp:1314-1428）。数据取 `TotalCalibData.GetItemPtr(GetCurCalibIndex())->m_vpCalibratedInfo[it]`。
- **12 点走位评价**（仅 XYD/XY1Y2/X1X2Y/X1X2Y1Y2/XYPD 有效，42-385），点 P0..P11 = `m_cpObjectMarkImgCoordPos[CALIBMOVEPOSNUM]`。从比较的点对可推出布局：P0 中心；P1..P8 绕外圈（P1、P3、P5、P7 为角，P2、P4、P6、P8 为边中点；{1,2,3}、{5,6,7} 同列，{3,4,5}、{7,8,1} 同行）；P9/P10 为两个转角位，P11 回到起点（推断）。阈值 L=20 像素：

| 行 | 项目 | 计算 | OK 条件 |
|---|---|---|---|
| 0 | 九宫格走位 | z=(P1−P0)×(P2−P1) | z<0（“逆时针”）为 OK |
| 1 | 角度顺逆 | z=(P10−P11)×(P11−P9) | z>0（“先顺后逆”）为 OK |
| 2 | X 方向距离差 | {|x3−x4|,|x4−x5|,|x7−x8|,|x8−x1|,|x0−x2|,|x0−x6|} 的 max−min | ≤L |
| 3 | Y 方向距离差 | {|y1−y2|,|y2−y3|,|y5−y6|,|y6−y7|,|y0−y4|,|y0−y8|} 的 max−min | ≤L |
| 4 | XY 距离差 | {|P0P1|,|P0P3|,|P0P5|,|P0P7|} 的 max−min | ≤L |
| 5 | D 距离差 | {|P10P11|,|P9P11|} 的 max−min | ≤L |
| 6 | 起点终点 | |x11−x0|、|y11−y0| | 两者都 <L |
| 7 | XY 步长比 | |P0P2|/|P1P2| 与 平台 X/Y 移动量之比 | 差 ≤0.05 |
平台移动量取对位工具 `GetCalibParams()[pos%N]->GetPlatformCalibMovement()`；自动复制标定时取 [0]。`IsValid()` 为假时全部 NG。
- **结果 7 项**（行 8..14，1026-1225）：`h0:%.6f,h4:%.6f,偏差`（h0/h4 ∉[0.95,1.05] 判 NG）、基准平台坐标、基准图像坐标、轴位置 X/Y/D（%.4f）、像素分辨率 r（%.6f）、图像尺寸（对位工具 `GetImageSize(pos%N)`，缺省 640×480）、视野 = 图像尺寸 × r。

### 12. CDlgCopyOtherWSCalibInfo：跨工位复制标定（调用方 DlgSysKindCalibSetting.cpp:10502）
- 选择：源/目的工位、源/目的大品种（Fa）、小品种（Chd，只有 `m_bProductFaChd` 时显示）、复制类型单选 0 对象、1 目标、2 全部。
- 位置表：类型 0 取 [0,N/2)（未分离则全部），类型 1 取 [N/2,N)（未分离则全部），类型 2 全部（DlgCopyOtherWSCalibInfo.cpp:256-311）。
- 标定索引 = `m_TotalCalibData.GetCalibIndex(Fa, Chd)`（无大小品种时 Chd=0）。同工位同品种不复制。
- 复制：源、目的位置号**相同**才复制，整块 `*Dst[i] = *Src[i]`（CCalibratedInfo 赋值），再 `SaveCalibDataInfo(dstIndex)` 存盘，最后 `Sleep(1000)`；期间鼠标被 `ClipCursor` 锁在 1×1 像素（328-383）。

### 13. CDlgSysKindCalibSetting.h：品种标定设置页的参数面（实现不在本分片）
- 每位置 1..10 的编辑框字符串：平台标定移动量 X/Y/D（`m_strCalibMovementX/Y/D{n}`）、相机轴标定移动量 X/Y（`m_strCamCalibMovementX/Y{n}`）、求精 D 移动量（`m_strCalibRefineMoveD{n}`）、求精次数（`m_strCalibRefineTime{n}`）、搜索延时（`m_strSearchDelayTime{n}`），各有 SetFocus/KillFocus 处理（h:361-631）。
- 每位置：畸变校正启用 `m_nEnableDisCorIndex1..10` 与按钮（→DistorCorrImage(pos)）、位置单选 `m_nRadioPosIndex`、复制勾选 `m_bPos1..10`、位置标签双击（h:245-357）。
- 下拉：标定 Mark 模式 `m_comboCalibMarkPatternMode`、单应自由度 `m_comboHomographyDOF`、整体标定计算位置 `m_cmbWholeCalibCacuPos` + `m_bEnableWholeCalibCacuPos`；畸变参数缓存 `m_vdCalibTileX/Y, m_vbEnableOutPoints, m_vnThre`；大小品种列表、标定复制（Fa/Chd 源/目的）、复制模板、跨工位复制按钮；静态 `GetCalibratedResultDetailDescription(str, vision, pos)`（h:95）。

## 接口与调用关系
- 本范围调用：vsXYDVisionAlign.cpp：SingleCameraCalibAlignerTargetSearchExFTGT(31657)、SingleCameraCalibAlignerTargetSearchExDmCode(36754)、SingleCameraCalibDmCodeSearch(36356)、SingleCameraCalibBoardSearch(37419)、GetCalibAlignerTargetPlatformAxisPos(37877)、CommuciateGetDmCodeBoardAbsPos(40815)、CommuciateSendDmCodeBoardAbsPos(40997)、GetDmCodeImageBoardPos(48658)；vsBaseVisionAlign.cpp：ExecuteCalibrate(37490)、ExecuteCalibrateFCBS(37566)、ExecuteCopyCalibrateData(37512)、ExecuteCalibrateBoard(37673)、ExecuteCalibrateDmCodeBoard(37170)、ExecuteCalibrateDmCode(37186/37316)、SetCurCalibratedInfo(37837)、SaveCalibratedInfoToCurProduct(39512)、SaveCalibDataInfo(20446)、SwitchToSearchShutter(33713)、AddGuiCalibrateGraphicsToDisplay(47733)、ShowGuiCalibrateGraphics(47961)、ExecuteCalibManualSelectMark(53916)；vsBaseAlignTool.cpp：CalculateCalibTargetProcessData(32526)；CDlgSearch、CDlgCalibTargetDmcodeParam；算法库 sfCalibtareQuad/GridLine/DotTarget、scImageWarp。
- 谁调本范围：DlgVisionRunAlignInfo.cpp:1620/1628/1636、1725/1733/1741（三个关联界面）、3333（评价表）；DlgSysKindCalibSetting.cpp:7697（畸变）、10502（跨工位复制）；DlgSearch.cpp:84/1150/1932/2543（二维码工具页）；DlgCalibTargetDmCodeParam.cpp:1492（二维码曝光）；vsBaseVisionAlign.cpp:53711/53764/53817/53861/53935（手动选点），vsBaseVisionAlign.cpp:49235 发 WM_CALIB_MANUAL_SELECT_MARK。

## 复刻要点
1. 位置分区与下标：对象 [0,N/2)、目标 [N/2,N)；标定信息下标 `pos+N*ex`；目标 i 对应对象 i（`i+N/2` ↔ `i`）。扩展下拉项为 1..Max+1（`m_nMultiCalibExtensionMaxNum+1` 项）。
2. 关联计算路由：XYPD → `ExecuteCalibrateFCBS(对象, markType=2)` 且自动复制类型 1；其他平台 → `ExecuteCalibrate(目标, markType=1)` 且自动复制类型 2。二维码版参数顺序随平台对调。
3. 读轴关联前提：未勾“无轴关联”时必须先成功读一次基准轴位置；提示语强调该位置是“平台对象拍照位置”，且各拍照位置 θ 必须一致。
4. 关联至少 2 个移动位置；所有移动位置 × 所有 N 位置的 Mark 都要 OK 才允许计算；4 点模式每移动位置 2 个辅助点（移动 1→0、1；移动 2→2、3）。
5. 保存是“全成功或不保存”；成功保存后清空视觉对象的关联 Mark OK 标志。
6. 曝光：ms，步进 0.01 ms，四舍五入公式 `int((t+0.005)/0.01)`；关联曝光 ≤0.01 视为未设置；退出必恢复系统曝光、增益、Gamma。
7. 二维码 PLC 交换：每位置固定 9 点，按“位置序 × 9 点”平铺；位置号必须是目标位置。
8. 记录文件名、CSV 表头与字段格式（%.6f 矩阵、%.3f 误差、时间戳到毫秒）若要与现场工具兼容需原样复刻（含 `Prodcut` 拼写）。
9. 评价表阈值：20 像素、步长比 0.05、h0/h4 比 [0.95,1.05]；“九宫格逆时针”“角度先顺后逆”判 OK——说明标定走位顺序有约定，Quartz 的 12 点走位顺序要与此一致才能复用评价。
10. 手动选点步长档 0.25/0.5/1/5 像素，连续移动 25 ms/步。

## 疑点与缺陷
1. CDlgDistorCorrImage::OnInitDialog 循环 `i<MAXPOSNUM(=10)` 访问只有 8 个元素的 `m_vpCheckPos.at(i)`，i=8 时 else 分支也会 `at(8)` → 按当前宏会抛 out_of_range（DlgDistorCorrImage.cpp:129-158；MAXPOSNUM 见 CBBInclude/vsAlignToolDef.h:21）。
2. UseBoard / UseCode 只标定**目标**位置，却以复制类型 1（对象半区）调用 ExecuteCopyCalibrateData，自动复制时目标结果不会被扩散（DlgCalibTargetUseBoard.cpp:1511、DlgCalibTargetUseCode.cpp:844）。
3. CommGetTargetImagePos 把目标位置的板坐标写到 `m_vDmCodeBoardPos[pos−N/2]`（对象槽），而图像坐标写到 `[pos]`，下标口径不一致（DlgCalibTargetEx.cpp:2661-2670）；发送端只发板坐标，接收端却同时收图像与板坐标，需与通信分片核对。
4. 各 OnBnClickedOk 中 `m_pVisionASM==NULL` 分支只提示不 return，随后解引用（DlgCalibTargetEx.cpp:3829-3840、UseBoard:1468-1477、UseCode:814-823）；且 `m_vbCalibTargetPosSuccess.at(0)` 在 N/2==0 时越界。
5. CheckDlgDataValidation：GridThre<0 时错把 GridSize 设为 16（DlgDmCodeCalibrateTool.cpp:281-284）；解码时间 <0 钳成 1 而非缺省 1000。
6. UseBoard::InitDlgItem 第二个循环对 `pMarkBoardPos` 重复赋值，`pMarkImagePos` 未显式置 FALSE（DlgCalibTargetUseBoard.cpp:406-411）；手动取点把未用的对象位置也置 OK=(0,0)（991）。
7. UseBoard 日志文字多处写错位置/行列（2265、2316、2368、2419、2470）。
8. CDlgCopyOtherWSCalibInfo：小品种名用 `GetCalibNameCh(nChd,i)`（应为 nFa）；切换大品种后小品种列表不重建，只 SetCurSel(0)（DlgCopyOtherWSCalibInfo.cpp:149、183、204-226）；复制只覆盖同下标位置，且未刷新目的工位已加载的对位工具。
9. CDlgShowCalibrateInfo：扩展+分离时 FixCalibrate 的列映射 `p%N+(p/N)·(N/2)` 与 ShowCalibrateResult 的列 `p` 不一致，且数据按 `m_vpCalibratedInfo[it]` 顺序取（没有跳过对象半区/按扩展块换算），表头“扩展%d,位置%d”按 N 分组——多扩展时显示会错位（42-1433）。h0/h4 比用于判断，若某轴方向取反（比值为负）会被判 NG。
10. 线程通信用裸 `int m_nEvent` 无同步；忙时再次点击会被覆盖或丢失；TerminateThread 超时强杀（5000 ms，vsBaseVisionAlign.h:120）。
11. CDlgCalibTargetShutterSetting 构造未初始化 `m_pVisionASM`、`m_dDmCodeShutterOld`（首次日志比较用垃圾值）；“环境曝光”取的是弹框前 `GetPosCameraShutter` 的返回值，若该函数读相机当前值，则此时已被切成关联曝光，复位语义与名字不符（DlgCalibTargetEx.cpp:1707-1722；需与相机分片核对 GetPosCameraShutter 的数据来源）。
12. RecordCalibTargetAlignToolData 第 2 段先写了一个空的 `strTemp`（DlgCalibTargetEx.cpp:4242）；“轴夹角”以弧度输出且含 π/2 偏置（对纯旋转缩放矩阵 = θ+π/2）。
13. 关联保存目录用 `CString::Format(路径 + 格式串)`，路径含 `%` 会出错（DlgCalibTargetEx.cpp:3917）。
14. CDlgManualSearchCalib：PreTranslateMessage 每条消息都 UpdateData(TRUE)；步长编辑框值被档位覆盖（无效输入）；`nMoveIndex`、`m_nMarkNum` 构造未初始化；非关联类型多十字时只保留最后一个十字为主点；UpdateBtnLiveGrab 引用 IDC_BTN_LIVE_GRAB 且无人调用（死代码）。
15. CDlgCalibTargetUseCode 无取消处理，取消不清二维码状态、不恢复曝光；两个曝光按钮空实现。
16. CDlgCalibTargetEx 布局函数依赖控件 ID 连续（`IDC_BTN_SEARCH_OBJ0_MOVE_POS0+i` 等）；`OnCbnSelchangeComboExproductIndex` 空实现，切换扩展号不刷新任何显示。
