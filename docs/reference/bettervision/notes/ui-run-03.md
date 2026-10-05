# ui-run-03 运行主界面 / 运行信息页 / 主视图 / 显示位置对话框

范围：`VisionASM10/` 下 DlgVisionRun.cpp、DlgVisionRunAlignInfo、DlgVisionRunAlignModifyInfo、DlgVisionRunBendInspectInfo、DlgVisionRunCommInfo、DlgVisionRunGlueInfo、DlgVisionRunProductInfo、DlgVisionView2、DlgVisionViewShow{1,2,3,4,5,6,10}Pos（.h+.cpp）与 DlgVisionViewShow8Pos.h。全部 UTF-8 BOM，全部逐行读完（共约 17 500 行）。控件文字取自 VisionASM.rc（仅作对照，不在本分片）。

## 覆盖清单

### DlgVisionRun.cpp（1302 行；类声明在 DlgVisionRun.h，不在本分片）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgVisionRun::CDlgVisionRun | 27-56 | 初值：m_nRadioParam=0、m_nPlatformID=-1、m_bIfBigProduct=TRUE、m_nFunctionNum=0 |
| CDlgVisionRun::~CDlgVisionRun | 58-109 | 删除布局，销毁 5 个子页 |
| CDlgVisionRun::DoDataExchange | 111-119 | 小/大品种 combo、tab、5 选 1 radio → m_nRadioParam |
| BEGIN_MESSAGE_MAP | 122-139 | 5 个页签 radio 共用 OnBnClickedRadioParam |
| CDlgVisionRun::InitUILayout | 145-180 | 产品栏(高 30)+分隔线+radio 行(宽 m_nFunctionNum×60)+tab 区 |
| CDlgVisionRun::InitUIShow | 182-187 | 语言、字体、InitTabUI |
| CDlgVisionRun::InitTabUI | 189-244 | 建 5 个子页：对位信息(显示)/对位参数/通信/产品/折弯检测 |
| CDlgVisionRun::OnInitDialog | 246-262 | 布局→刷新→SetTimer(0,1000) |
| CDlgVisionRun::SetItemFont | 264-285 | 宋体 16（未实际应用） |
| CDlgVisionRun::OnCreate / CDlgVisionRun::DestroyWindow | 288-296 / 299-304 | 空壳 |
| CDlgVisionRun::WindowProc | 307-490 | 运行引擎 → 界面的消息分发（见原理 §1.3） |
| CDlgVisionRun::PreTranslateMessage | 493-502 | 屏蔽 Alt+F4/Esc/Enter/Space |
| CDlgVisionRun::OnSize | 505-521 | 布局重排 |
| CDlgVisionRun::SetParentWnd | 527-532 | |
| CDlgVisionRun::SetVisionASMRef | 536-558 | 先 UpDateRadioShow，再把引擎指针下发 5 子页，刷新并加载补偿方向图 |
| CDlgVisionRun::SetPlatformID(LPCTSTR) / CDlgVisionRun::SetPlatformID(int) / CDlgVisionRun::GetPlatformID | 560-573 | |
| CDlgVisionRun::EnableSysKeyboard | 576-600 | 虚拟键盘开关下发到 4 个子页 |
| CDlgVisionRun::UpdateCurProductAlignInfo | 602-641 | 换产品后全页刷新 |
| CDlgVisionRun::UpdateDlgData | 644-682 | 填大/小品种 combo，"%03d|名称" |
| CDlgVisionRun::UpdateAlignPrecisionInfo / CDlgVisionRun::UpdateAlignOffsetInfo / CDlgVisionRun::UpdateAlignOffsetInfo_VisionRun | 685-717 | 转发给对位信息/对位参数页 |
| CDlgVisionRun::UpdateAlignerProcessInfo / CDlgVisionRun::UpdateAlignerProcessInfodResult | 719-738 | 过程量→对位信息页；结果行→对位参数页 |
| CDlgVisionRun::GetCommCommandInfo | 741-747 | 置通信页脏标志 |
| CDlgVisionRun::UpdateDialogLanguage | 751-754 | |
| CDlgVisionRun::UpdateDlgProductInfo | 756-844 | 大小品种/共享相机可见性、子页语言、tab 文字 |
| CDlgVisionRun::OnCbnSelchangeComboProduct | 847-867 | 选小品种 → 加载 + 操作日志 |
| CDlgVisionRun::OnCbnSelchangeComboProductFa | 869-889 | 选大品种 → 回填该大品种上次的小品种 → 加载 |
| CDlgVisionRun::OnBnClickedBtnLoadProduct | 891-966 | **换产品核心**（含多工位联动） |
| CDlgVisionRun::OnBnClickedRadioProductInfo | 969-979 | 未映射消息的死代码 |
| CDlgVisionRun::EnableDlgItem / CDlgVisionRun::UpdateUserType | 981-998 | combo 与对位信息页使能 |
| CDlgVisionRun::UpdateDlgParamItem | 1000-1017 | 子页可编辑性 + 补偿图 |
| CDlgVisionRun::GetDlgCtrlString | 1019-1076 | 从 Language\WndResource.xml 取控件 CHS/ENG 文本 |
| CDlgVisionRun::OnBnClickedBtnSinglePlatformProductManage | 1078-1111 | 打开本工位产品管理，回来恢复环境曝光 |
| CDlgVisionRun::OnTimer | 1116-1131 | 空壳（内容全注释） |
| CDlgVisionRun::SetRunCommInfoShow | 1133-1151 | 强制切到通信页“指令信息” |
| CDlgVisionRun::OnBnClickedRadioOffsetDirection | 1153-1159 | 仅 UpdateData |
| CDlgVisionRun::OnBnClickedRadioParam | 1161-1221 | 5 页切换 + 日志 |
| CDlgVisionRun::UpDateRadioShow | 1223-1302 | 按配置决定 5 个页签是否显示 |

### DlgVisionRunAlignInfo.h（182）/ .cpp（3338）——「对位信息」页

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionRunAlignInfo（.h） | h:11-181 | 12 个绿字 CLabel、两个非模态校验窗指针、点胶信息窗指针、m_hBmpOffsetDir |
| CDlgVisionRunAlignInfo::CDlgVisionRunAlignInfo | 31-86 | 显示串初值 "0"/"0.0000"，补偿序号 "1" |
| CDlgVisionRunAlignInfo::~CDlgVisionRunAlignInfo | 88-122 | 销毁非模态窗、位图、点胶窗 |
| CDlgVisionRunAlignInfo::DoDataExchange | 124-177 | 12 个 label |
| BEGIN_MESSAGE_MAP | 180-228 | 14 按钮 + WM_DLGDESTROY + WM_CALCSIZE |
| CDlgVisionRunAlignInfo::OnBnClickedOk / CDlgVisionRunAlignInfo::OnBnClickedCancel | 234-245 | |
| CDlgVisionRunAlignInfo::SetItemFont | 249-368 | 黑底绿字粗体 12 号 |
| CDlgVisionRunAlignInfo::SetVisionASMRef / CDlgVisionRunAlignInfo::SetParentWnd / CDlgVisionRunAlignInfo::SetKeybordEnable | 371-385 | |
| CDlgVisionRunAlignInfo::UpdateDlgParamItem | 387-502 | 分支体全注释，实际空操作 |
| CDlgVisionRunAlignInfo::UpdateAllAlignInfo | 505-511 | 补偿+精度+过程 |
| （注释的旧 UpdateAlignOffsetInfo） | 514-562 | 死代码 |
| CDlgVisionRunAlignInfo::UpdateAlignOffsetInfo | 564-661 | 显示当前补偿序号与补偿 XYD |
| CDlgVisionRunAlignInfo::UpdateAlignPrecisionInfo / CDlgVisionRunAlignInfo::UpdateCurPlatformAxisPosInfo | 663-711 / 713-730 | 函数体全注释 |
| CDlgVisionRunAlignInfo::UpdateAlignerProcessInfo | 732-809 | 对位耗时/次数/平台移动/产品偏差 |
| CDlgVisionRunAlignInfo::UpdateCheckAlignerTargetSizeInfo | 812-871 | 关联(目标)验证窗刷新图像/平台坐标 |
| CDlgVisionRunAlignInfo::UpdateCheckAlignerObjectSizeInfo | 873-935 | 标定(对象)验证窗刷新 |
| CDlgVisionRunAlignInfo::InitBtnLayout | 937-1101 | 5 行×≤3 个按钮(120×35)+补偿图(高 120)，1024-1100 注释旧布局 |
| CDlgVisionRunAlignInfo::SetDlgItemVisible | 1103-1299 | 按钮可见性规则 |
| CDlgVisionRunAlignInfo::EnableDlgItem | 1301-1477 | 按钮可用性规则 |
| CDlgVisionRunAlignInfo::OnInitDialog | 1479-1493 | |
| CDlgVisionRunAlignInfo::PreTranslateMessage | 1496-1508 | 判 message==VK_DOWN（写错，无效） |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalcuVirtualObjectPos | 1511-1589 | CDlgCalcuVirtualObject |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalibTargetPos | 1592-1656 | 关联计算(目标) |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalcuBenchPick | 1659-1693 | CDlgCalcuBenchPick |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalibObjectPos | 1696-1768 | 关联计算(对象)，与上一个几乎相同 |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalibCheckBySize | 1770-1815 | 对象尺寸验证（非模态，类型 0） |
| CDlgVisionRunAlignInfo::OnBnClickedBtnRelevanceCheckBySize | 1818-1856 | 目标尺寸验证（非模态，类型 1） |
| CDlgVisionRunAlignInfo::IsStringPositiveNumerical / CDlgVisionRunAlignInfo::IsStringNumerical | 1859-1905 | 字符串数值校验 |
| CDlgVisionRunAlignInfo::IsStringOverMaxX / CDlgVisionRunAlignInfo::IsStringOverMaxY / CDlgVisionRunAlignInfo::IsStringOverMaxD | 1907-1952 | |v| > optionInfo.m_dOffsetMaxX/Y/D |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalibCheckByFixedTarget | 1956-1994 | 对位过程验证（非模态） |
| （注释的 22 个旧编辑框 SetFocus/KillFocus 处理器） | 1996-2717 | 已迁移到 AlignModifyInfo，死代码 |
| CDlgVisionRunAlignInfo::OnSize | 2719-2728 | |
| CDlgVisionRunAlignInfo::OnDlgdestroy | 2731-2781 | 非模态验证窗关闭回调 |
| CDlgVisionRunAlignInfo::OnCalcProductSize | 2784-3009 | 验证窗每采一次的数据回填与日志 |
| CDlgVisionRunAlignInfo::LoadOffsetDirectionPicture | 3011-3056 | 加载补偿方向示意 bmp |
| CDlgVisionRunAlignInfo::UpdateDialogLanguage | 3058-3073 | |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalibObject | 3076-3151 | 对象手动标定（二维码/标定板） |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalcuCamToGlue | 3153-3186 | 示教点胶头位置 |
| CDlgVisionRunAlignInfo::OnBnClickedBtnGlueTeachPath | 3189-3219 | 点胶路径规划 |
| CDlgVisionRunAlignInfo::OnBnClickedBtnShowGlueInfo | 3222-3249 | 点胶信息浮窗 |
| CDlgVisionRunAlignInfo::OnBnClickedBtnAlignOffsetByAreaSet | 3250-3283 | 分区补偿设置 |
| CDlgVisionRunAlignInfo::OnBnClickedBtnManualTriggerCmd | 3289-3321 | 手动触发指令 |
| CDlgVisionRunAlignInfo::OnBnClickedBtnCalibInfo | 3324-3337 | 对象标定信息 |

### DlgVisionRunAlignModifyInfo.h（115）/ .cpp（1575）——「对位参数」页

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionRunAlignModifyInfo（.h） | h:8-114 | 精度/补偿/相对补偿编辑串、结果列表 |
| CDlgVisionRunAlignModifyInfo::CDlgVisionRunAlignModifyInfo / CDlgVisionRunAlignModifyInfo::~CDlgVisionRunAlignModifyInfo | 17-43 / 45-52 | 精度最多次数 "1"，其余 "0.0000" |
| CDlgVisionRunAlignModifyInfo::DoDataExchange | 54-69 | 11 个 Edit + 列表 |
| BEGIN_MESSAGE_MAP | 72-103 | |
| CDlgVisionRunAlignModifyInfo::SetVisionASMRef / CDlgVisionRunAlignModifyInfo::SetParentWnd / CDlgVisionRunAlignModifyInfo::SetKeybordEnable / CDlgVisionRunAlignModifyInfo::UpdateDialogLanguage | 108-139 | |
| CDlgVisionRunAlignModifyInfo::UpdateAllAlignInfo | 141-145 | |
| CDlgVisionRunAlignModifyInfo::UpdateAlignCurOffsetInfo | 147-199 | 显示补偿，并 SendMessage 让对位信息页同步 |
| CDlgVisionRunAlignModifyInfo::UpdateAlignPrecisionInfo | 201-250 | 显示最多对位次数与精度 |
| CDlgVisionRunAlignModifyInfo::UpdateAlignMoveReusltInfo | 252-317 | 组一行对位结果 |
| CDlgVisionRunAlignModifyInfo::UpdateAlignResultListDisplay | 319-407 | 追加到结果列表（≤41 行滚动） |
| CDlgVisionRunAlignModifyInfo::InitBtnLayout / CDlgVisionRunAlignModifyInfo::OnInitDialog | 409-421 / 423-454 | 列：时间/结果/X/Y/D |
| CDlgVisionRunAlignModifyInfo::OnBnClickedBtnAlignResultClear | 456-465 | 清列表 |
| CDlgVisionRunAlignModifyInfo::IsStringPositiveNumerical / CDlgVisionRunAlignModifyInfo::IsStringNumerical / CDlgVisionRunAlignModifyInfo::IsStringOverMaxX / CDlgVisionRunAlignModifyInfo::IsStringOverMaxY / CDlgVisionRunAlignModifyInfo::IsStringOverMaxD | 467-562 | 同对位信息页 |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValAlignPrecisionMaxTimes / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValAlignPrecisionMaxTimes | 564-592 / 595-625 | 最多对位次数 1..50 |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValAlignPrecisionX / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValAlignPrecisionX | 628-657 / 660-699 | 精度 X |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValAlignPrecisionY / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValAlignPrecisionY | 702-730 / 733-773 | 精度 Y |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValAlignPrecisionD / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValAlignPrecisionD | 776-804 / 807-847 | 精度 θ |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValCurOffsetIndex / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValCurOffsetIndex | 850-878 / 881-912 | 补偿序号 1..25 |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValCurOffsetX / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValCurOffsetX | 915-943 / 946-989 | 补偿 X |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValCurOffsetY / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValCurOffsetY | 992-1020 / 1023-1064 | 补偿 Y（Kill 缺 m_bKillFocusEnabled 判断） |
| CDlgVisionRunAlignModifyInfo::OnSetfocusEditValCurOffsetD / CDlgVisionRunAlignModifyInfo::OnKillfocusEditValCurOffsetD | 1067-1095 / 1098-1140 | 补偿 θ |
| CDlgVisionRunAlignModifyInfo::UpdateDlgParamItem | 1142-1169 | m_bMainframeSetAlignParam 控制 8 个框可编辑 |
| CDlgVisionRunAlignModifyInfo::OnSize | 1173-1193 | 列宽 25/15/20/20/20 % |
| （注释的 6 个空处理器） | 1196-1229 | |
| CDlgVisionRunAlignModifyInfo::OnEnKillfocusEditXVersusoffset / CDlgVisionRunAlignModifyInfo::OnEnSetfocusEditXVersusoffset | 1231-1257 / 1259-1284 | 相对补偿 X |
| CDlgVisionRunAlignModifyInfo::OnEnKillfocusEditYVersusoffset / CDlgVisionRunAlignModifyInfo::OnEnSetfocusEditYVersusoffset | 1286-1312 / 1314-1339 | 相对补偿 Y |
| CDlgVisionRunAlignModifyInfo::OnEnKillfocusEditDVersusoffset / CDlgVisionRunAlignModifyInfo::OnEnSetfocusEditDVersusoffset | 1341-1368 / 1370-1395 | 相对补偿 θ |
| CDlgVisionRunAlignModifyInfo::OnBnClickedButtonXAdd / CDlgVisionRunAlignModifyInfo::OnBnClickedButtonYAdd / CDlgVisionRunAlignModifyInfo::OnBnClickedButtonDAdd | 1398-1454 / 1457-1514 / 1517-1571 | “+X/+Y/+θ”：绝对补偿 += 相对补偿 |

### DlgVisionRunBendInspectInfo.h（120）/ .cpp（1556）——「检测信息」(折弯)页

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| MAX_ITEM_NUM / MAX_COL_NUM | h:10-11 | 2000 / 30 |
| class CDlgVisionRunBendInspectInfo（含内联 EnableSysKeyboard） | h:13-119 | 三张表数据 CString[2000][30]；m_bSimpleOK/m_bCircleOK 声明为 double[2000][2000] |
| CDlgVisionRunBendInspectInfo::CDlgVisionRunBendInspectInfo / CDlgVisionRunBendInspectInfo::~CDlgVisionRunBendInspectInfo | 17-61 / 63-65 | 全表 "0.000"，m_nRecordNumMax=100 |
| CDlgVisionRunBendInspectInfo::DoDataExchange | 67-79 | |
| BEGIN_MESSAGE_MAP | 82-99 | |
| CDlgVisionRunBendInspectInfo::SetParentWnd / CDlgVisionRunBendInspectInfo::SetVisionASMRef | 104-114 | |
| CDlgVisionRunBendInspectInfo::UpdateDlgParamItem | 116-125 | m_bShowBendDlg = optionInfo.m_bShowBend |
| CDlgVisionRunBendInspectInfo::UpdateDialogLanguage / CDlgVisionRunBendInspectInfo::SetItemFont | 127-188 / 190-193 | |
| CDlgVisionRunBendInspectInfo::IsStringPositiveNumerical / CDlgVisionRunBendInspectInfo::IsStringNumerical | 195-217 / 219-241 | |
| CDlgVisionRunBendInspectInfo::UpdateBendBaseInfo | 243-407 | 折弯基准/公差 ↔ 产品 CBendInfo（TRUE 时保存产品） |
| CDlgVisionRunBendInspectInfo::UpdateBendBaseResult | 409-482 | 测量值写入表 |
| CDlgVisionRunBendInspectInfo::UpdateBendBaseListColor | 484-535 | OK/NG 判定 |
| CDlgVisionRunBendInspectInfo::UpdateCircleBaseInfo / CDlgVisionRunBendInspectInfo::UpdateCircleResultSimple / CDlgVisionRunBendInspectInfo::UpdateCircleBaseListColor | 537-586 / 588-611 / 613-635 | 圆半径检测同上 |
| CDlgVisionRunBendInspectInfo::UpdateBendResultDetal | 637-806 | 明细日志表插顶行 |
| CDlgVisionRunBendInspectInfo::ClearListDetalAllItem | 808-812 | |
| （注释的旧 OnInitDialog） | 814-948 | |
| CDlgVisionRunBendInspectInfo::OnInitDialog | 950-1084 | 建三张表的列/行 |
| CDlgVisionRunBendInspectInfo::OnCustomdrawListBendSimple / CDlgVisionRunBendInspectInfo::OnDblclkListBendSimple / CDlgVisionRunBendInspectInfo::OnClickListBendSimple | 1087-1125 / 1128-1178 / 1181-1220 | NG 标红；双击就地编辑；单击提交并保存 |
| CDlgVisionRunBendInspectInfo::OnKillfocusEditBendShow / CDlgVisionRunBendInspectInfo::OnSetfocusEditBendShow | 1221-1240 / 1242-1266 | 就地编辑框 %.3f |
| CDlgVisionRunBendInspectInfo::OnCustomdrawListBendCircle / CDlgVisionRunBendInspectInfo::OnDblclkListBendCircle / CDlgVisionRunBendInspectInfo::OnClickListBendCircle | 1269-1307 / 1309-1358 / 1360-1398 | |
| CDlgVisionRunBendInspectInfo::OnKillfocusEditCircleShow / CDlgVisionRunBendInspectInfo::OnSetfocusEditCircleShow | 1401-1422 / 1425-1448 | |
| CDlgVisionRunBendInspectInfo::OnKillfocusEditMaxRecordNum / CDlgVisionRunBendInspectInfo::OnSetfocusEditMaxRecordNum | 1450-1468 / 1471-1493 | 记录上限 0..1999 |
| CDlgVisionRunBendInspectInfo::OnBnClickedBtnDetalClear | 1495-1500 | |
| CDlgVisionRunBendInspectInfo::OnBnClickedRadioBendInspect | 1504-1555 | 折弯/圆/日志 三表切换 |

### DlgVisionRunCommInfo.h（78）/ .cpp（541）——「通信信息」页

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionRunCommInfo（.h） | h:8-77 | m_nCommShowInfo(0 通信数据/1 指令信息/2 寄存器)、m_nCommIndex |
| CDlgVisionRunCommInfo::CDlgVisionRunCommInfo / CDlgVisionRunCommInfo::~CDlgVisionRunCommInfo / CDlgVisionRunCommInfo::DoDataExchange | 20-31 / 33-46 / 48-58 | |
| BEGIN_MESSAGE_MAP | 61-74 | |
| CDlgVisionRunCommInfo::OnBnClickedOk / CDlgVisionRunCommInfo::OnBnClickedCancel / CDlgVisionRunCommInfo::OnInitDialog / CDlgVisionRunCommInfo::PreTranslateMessage / CDlgVisionRunCommInfo::OnSize | 80-132 | OnInitDialog 起 1 s 定时器 |
| CDlgVisionRunCommInfo::InitUIStyle / CDlgVisionRunCommInfo::InitLayout | 135-141 / 143-175 | |
| CDlgVisionRunCommInfo::SetParentWnd / CDlgVisionRunCommInfo::SetVisionASMRef | 177-210 | 双通信时显示“通信一/二” |
| CDlgVisionRunCommInfo::SetSimpleCommShow | 213-220 | 切到“指令信息” |
| CDlgVisionRunCommInfo::UpdateLogCommCommand | 223-328 | 拼接日志显示（330-367 旧版注释） |
| CDlgVisionRunCommInfo::GetCommCommandInfo | 369-375 | 仅置脏标志（377-410 注释） |
| CDlgVisionRunCommInfo::OnBnClickedBtnCommandClear | 413-428 | 清三种日志（430-444 注释） |
| CDlgVisionRunCommInfo::OnTimer | 447-460 | 1 s 节流刷新 |
| CDlgVisionRunCommInfo::UpdateDialogLanguage | 462-521 | |
| CDlgVisionRunCommInfo::OnBnClickedRadioOriginalCommInfo / CDlgVisionRunCommInfo::OnBnClickedRadioComm1 | 523-530 / 533-540 | |

### DlgVisionRunGlueInfo.h（46）/ .cpp（154）——点胶信息浮窗

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionRunGlueInfo（.h） | h:9-45 | m_dGlueSpeed / m_nGlueLineCount / m_dLineOffset |
| CDlgVisionRunGlueInfo::CDlgVisionRunGlueInfo / CDlgVisionRunGlueInfo::~CDlgVisionRunGlueInfo / CDlgVisionRunGlueInfo::DoDataExchange | 13-20 / 22-24 / 26-32 | |
| CDlgVisionRunGlueInfo::OnBnClickedOk / CDlgVisionRunGlueInfo::OnBnClickedCancel | 46-58 | Cancel=隐藏 |
| CDlgVisionRunGlueInfo::OnInitDialog | 61-69 | 置顶 |
| CDlgVisionRunGlueInfo::UpdateDialogLanguage / CDlgVisionRunGlueInfo::SetParentWnd / CDlgVisionRunGlueInfo::SetVisionASMRef | 71-86 | |
| CDlgVisionRunGlueInfo::OnShowWindow | 89-145 | 从点胶路径算速度/条数/间距 |
| CDlgVisionRunGlueInfo::OnClose | 148-153 | 仅隐藏 |

### DlgVisionRunProductInfo.h（254）/ .cpp（2946）——「产品信息」(检查模式尺寸)页

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionRunProductInfo（含内联 EnableSysKeyboard） | h:9-253 | 对象/目标 × 尺寸 0..5 + 角度 0..3 的标准值、当前值、状态灯 |
| CDlgVisionRunProductInfo::CDlgVisionRunProductInfo / CDlgVisionRunProductInfo::~CDlgVisionRunProductInfo | 14-71 / 73-75 | |
| CDlgVisionRunProductInfo::DoDataExchange | 77-180 | 含 DDX_CBIndex(扩展产品序号) |
| BEGIN_MESSAGE_MAP | 183-234 | 20 SetFocus + 20 KillFocus + combo |
| CDlgVisionRunProductInfo::SetParentWnd / CDlgVisionRunProductInfo::SetVisionASMRef / CDlgVisionRunProductInfo::OnSize / CDlgVisionRunProductInfo::PreTranslateMessage / CDlgVisionRunProductInfo::MoveDlgItem | 238-278 | MoveDlgItem 空壳 |
| CDlgVisionRunProductInfo::UpdateCurProductInfo | 281-518 | 读 AlignCheckInfo 标准值、表头单位、状态灯全黄 |
| CDlgVisionRunProductInfo::UpdateDialogLanguage | 520-580 | |
| CDlgVisionRunProductInfo::UpdateAlignerTargetSizeInfo / CDlgVisionRunProductInfo::UpdateAlignerObjectSizeInfo | 584-652 / 655-720 | 当前尺寸 + 状态色 |
| CDlgVisionRunProductInfo::UpdateAlignerTargetStdSizeInfo / CDlgVisionRunProductInfo::UpdateAlignerObjectStdSizeInfo | 723-774 / 777-829 | 标准尺寸 |
| CDlgVisionRunProductInfo::UpdateAlignerTargetStdAngleInfo / CDlgVisionRunProductInfo::UpdateAlignerObjectStdAngleInfo | 831-882 / 884-935 | 标准角度 |
| CDlgVisionRunProductInfo::UpdateAlignerTargetAngleInfo / CDlgVisionRunProductInfo::UpdateAlignerObjectAngleInfo | 937-1005 / 1007-1071 | 当前角度 + 状态色 |
| CDlgVisionRunProductInfo::UpdateDlgItem | 1074-1261 | 位置数 → 显示几个尺寸行 |
| CDlgVisionRunProductInfo::UpdateDlgParamItem | 1263-1316 | m_bMainframeSetAlignParam 控制 20 个标准值可编辑 |
| CDlgVisionRunProductInfo::UpdateDlgItemText | 1318-1484 | 尺寸/角度名称 |
| CDlgVisionRunProductInfo::SetAlignerObjectSizeStr / CDlgVisionRunProductInfo::SetAlignerTargetSizeStr / CDlgVisionRunProductInfo::SetAlignerObjectAngleStr / CDlgVisionRunProductInfo::SetAlignerTargetAngleStr | 1487-1535 | 越界返回 FALSE |
| CDlgVisionRunProductInfo::OnInitDialog / CDlgVisionRunProductInfo::SetItemFont | 1538-1550 / 1552-1579 | |
| CDlgVisionRunProductInfo::IsStringPositiveNumerical / CDlgVisionRunProductInfo::IsStringNumerical | 1581-1603 / 1605-1627 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdSize0 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdSize0 | 1629-1655 / 1657-1688 | 目标尺寸 0（日志名“目标尺寸12”） |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdSize1 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdSize1 | 1690-1716 / 1718-1748 | “目标尺寸34” |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdSize2 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdSize2 | 1750-1776 / 1778-1809 | “目标尺寸13” |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdSize3 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdSize3 | 1811-1837 / 1839-1869 | “目标尺寸24” |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdSize4 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdSize4 | 1871-1897 / 1899-1930 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdSize5 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdSize5 | 1932-1958 / 1960-1991 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdAngle0 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdAngle0 | 1994-2019 / 2021-2043 | 目标角度 1 |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdAngle1 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdAngle1 | 2045-2070 / 2072-2094 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdAngle2 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdAngle2 | 2096-2121 / 2123-2145 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValTargetStdAngle3 / CDlgVisionRunProductInfo::OnEnKillfocusEditValTargetStdAngle3 | 2147-2172 / 2174-2196 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdSize0 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdSize0 | 2203-2229 / 2231-2262 | 对象尺寸（“对象尺寸12/34/13/24/4/5”） |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdSize1 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdSize1 | 2264-2290 / 2292-2323 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdSize2 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdSize2 | 2325-2351 / 2353-2384 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdSize3 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdSize3 | 2386-2412 / 2414-2445 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdSize4 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdSize4 | 2447-2473 / 2475-2505 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdSize5 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdSize5 | 2507-2533 / 2535-2566 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdAngle0 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdAngle0 | 2569-2594 / 2596-2618 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdAngle1 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdAngle1 | 2621-2646 / 2648-2670 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdAngle2 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdAngle2 | 2672-2697 / 2699-2721 | |
| CDlgVisionRunProductInfo::OnEnSetfocusEditValObjectStdAngle3 / CDlgVisionRunProductInfo::OnEnKillfocusEditValObjectStdAngle3 | 2723-2748 / 2750-2772 | |
| CDlgVisionRunProductInfo::OnCbnSelchangeCombo1 | 2775-2872 | 切扩展产品序号 → 读该序号标准值 |
| CDlgVisionRunProductInfo::UpdateStdSizeExProduct | 2873-2944 | 同上（运行中自动跟随） |

### DlgVisionView2.h（268）/ .cpp（4653）——工位主视图

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionView2（含内联 GetCameraNumber） | h:16-267 | 三套主布局、显示布局表、测量模式数组[MAXPOSNUM] |
| CDlgVisionView2::CDlgVisionView2 / CDlgVisionView2::~CDlgVisionView2 / CDlgVisionView2::DoDataExchange | 31-73 / 75-124 / 126-136 | m_nVisionRunWidth=440 |
| BEGIN_MESSAGE_MAP | 139-154 | |
| CDlgVisionView2::InitTabRunInfo | 159-185 | 共享工位时 tab "工位%d" |
| CDlgVisionView2::InitUILayout | 189-275 | 标题栏 + 显示区 + 运行信息区（右 440 宽 / 下 440 高 两套） |
| CDlgVisionView2::InitDisplayLayout | 279-315 | 按显示数分派 |
| CDlgVisionView2::InitDisplayLayoutPos1 / CDlgVisionView2::InitDisplayLayoutPos2 / CDlgVisionView2::InitDisplayLayoutPos3 / CDlgVisionView2::InitDisplayLayoutPos4 / CDlgVisionView2::InitDisplayLayoutPos5 / CDlgVisionView2::InitDisplayLayoutPos6 / CDlgVisionView2::InitDisplayLayoutPos7 / CDlgVisionView2::InitDisplayLayoutPos8 / CDlgVisionView2::InitDisplayLayoutPos10 | 317-334 / 336-364 / 366-441 / 443-466 / 468-508 / 510-563 / 565-568 / 570-607 / 609-1035 | “全部显示”时的排布种类（811-1033 注释掉 4 种） |
| CDlgVisionView2::InitPosShowMode | 1039-1078 | 默认显示模式号 |
| CDlgVisionView2::InitPosShowMode_1Pos / CDlgVisionView2::InitPosShowMode_2Pos / CDlgVisionView2::InitPosShowMode_3Pos / CDlgVisionView2::InitPosShowMode_4Pos / CDlgVisionView2::InitPosShowMode_5Pos / CDlgVisionView2::InitPosShowMode_6Pos / CDlgVisionView2::InitPosShowMode_8Pos / CDlgVisionView2::InitPosShowMode_10Pos | 1080-1089 / 1091-1100 / 1102-1111 / 1113-1140 / 1142-1151 / 1153-1200 / 1202-1291 / 1293-1531 | 单位置/组合位置布局 |
| CDlgVisionView2::UpdatePosShowLayout | 1535-1601 | 隐藏全部再分派 |
| CDlgVisionView2::UpdatePosShowLayout_1Pos / CDlgVisionView2::UpdatePosShowLayout_2Pos / CDlgVisionView2::UpdatePosShowLayout_3Pos / CDlgVisionView2::UpdatePosShowLayout_4Pos / CDlgVisionView2::UpdatePosShowLayout_5Pos / CDlgVisionView2::UpdatePosShowLayout_6Pos / CDlgVisionView2::UpdatePosShowLayout_8Pos / CDlgVisionView2::UpdatePosShowLayout_10Pos | 1603-1630 / 1632-1669 / 1671-1719 / 1721-1800 / 1802-1869 / 1871-1972 / 1974-2123 / 2125-2363 | 模式号 → 显示哪些窗 |
| CDlgVisionView2::UpdateDlgLayoutPos | 2365-2393 | 读/写 optionInfo.m_nViewShowInfo |
| CDlgVisionView2::UpdateGuiPos | 2395-2413 | FitImage + 文字重定位 |
| CDlgVisionView2::GetVisionRunWidth / CDlgVisionView2::SetVisionRunWidth / CDlgVisionView2::GetViewLayoutType / CDlgVisionView2::SetViewLayoutType / CDlgVisionView2::GetCurMainLayoutIndex / CDlgVisionView2::SetCurMainLayoutIndex | 2416-2494 | |
| CDlgVisionView2::UpdateViewLayout / CDlgVisionView2::UpdateMainLayout | 2496-2504 / 2506-2523 | （2526-2579 旧版注释） |
| CDlgVisionView2::SetVisionRunDlg / CDlgVisionView2::AddVisionRunDlg | 2585-2594 | |
| CDlgVisionView2::OnInitDialog | 2597-2749 | 建 scGuiDisplay、右键菜单、十字/测量线/文字 |
| CDlgVisionView2::OnCreate / CDlgVisionView2::DestroyWindow | 2752-2760 / 2763-2814 | |
| CDlgVisionView2::PreTranslateMessage | 2817-2830 | 单击状态栏弹操作对话框 |
| CDlgVisionView2::WindowProc | 2833-3149 | 引擎→视图消息（见原理 §8.4） |
| CDlgVisionView2::OnSize | 3152-3178 | |
| CDlgVisionView2::SetCameraNumber | 3185-3197 | 显示数 = 按位置 ? 位置数 : 相机数 |
| CDlgVisionView2::SetParentWnd / CDlgVisionView2::SetVisionASMRef | 3199-3204 / 3208-3259 | 位置 ↔ 显示窗映射 |
| CDlgVisionView2::SetPlatformID(LPCTSTR) / CDlgVisionView2::GetPlatformIDString / CDlgVisionView2::UpdatePlatformID / CDlgVisionView2::SetPlatformID(int) / CDlgVisionView2::GetPlatformID | 3261-3296 | |
| CDlgVisionView2::UpdateManualSearchButton / CDlgVisionView2::UpdateMenuMakeSearchToolVisible | 3300-3338 / 3341-3351 | |
| CDlgVisionView2::UpdateStatusBar() / CDlgVisionView2::UpdateOtherPlatformStatusBar() | 3353-3393 / 3396-3414 | |
| CDlgVisionView2::UpdateStatusBar(BOOL,LPCTSTR,LPCTSTR) / CDlgVisionView2::UpdateOtherPlatformStatusBar(BOOL,LPCTSTR,LPCTSTR) | 3416-3430 | |
| CDlgVisionView2::UpdateCrossInfo | 3434-3463 | 图像十字中心 |
| CDlgVisionView2::UpdateDialogLanguage / CDlgVisionView2::UpdateShowLanguage | 3465-3528 / 3530-3561 | |
| CDlgVisionView2::OnBnClickedBtnDisplayVision | 3564-3627 | 折叠/展开运行信息区 |
| CDlgVisionView2::OnEraseBkgnd | 3630-3637 | |
| CDlgVisionView2::OnBnClickedBtnManualTargetSearch / CDlgVisionView2::OnBnClickedBtnManualObjectSearch | 3640-3657 | 手动目标/对象搜索 |
| CDlgVisionView2::SetSearchTool | 3676-3888 | 主界面右键改模板 |
| CDlgVisionView2::IsSharePlatform / CDlgVisionView2::GetSameCameraPos / CDlgVisionView2::GetClickGuiIndex / CDlgVisionView2::GetSelectPosIndex | 3890-3969 | |
| CDlgVisionView2::OnGuiDisplayDblClk | 3973-4011 | 双击调曝光 |
| CDlgVisionView2::OnGuiDisplayMenuCustom1 / CDlgVisionView2::OnGuiDisplayMenuCustom2 / CDlgVisionView2::OnGuiDisplayMenuCustom3 | 4016-4075 / 4078-4132 / 4135-4182 | 对象模板/目标模板/测量模式 |
| CDlgVisionView2::OnGuiDisplayClick / CDlgVisionView2::OnGuiDisplayMouseMove | 4185-4259 / 4260-4287 | 两点测距 |
| CDlgVisionView2::SetCameraShutter | 4289-4363 | 主界面调曝光对话框 |
| CDlgVisionView2::OnTcnSelchangeTabRunInfo | 4365-4380 | |
| CDlgVisionView2::OnBnClickedBtnViewShow | 4383-4608 | 弹显示位置对话框并保存 |
| CDlgVisionView2::ReSetOffset | 4611-4653 | 10 位第 5 种布局的半宽偏移 |

### DlgVisionViewShow{1,2,3,4,5,6,10}Pos（.h+.cpp）与 DlgVisionViewShow8Pos.h

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgVisionViewShow1Pos … 10Pos（.h） | 1Pos h:6-26；2Pos h:6-27；3Pos h:6-25；4Pos h:6-24；5Pos h:6-25；6Pos h:6-25；8Pos h:6-27；10Pos h:6-27 | 只有一个 int m_nAllNPos |
| CDlgVisionViewShow1Pos::CDlgVisionViewShow1Pos / CDlgVisionViewShow1Pos::~CDlgVisionViewShow1Pos / CDlgVisionViewShow1Pos::DoDataExchange / CDlgVisionViewShow1Pos::OnInitDialog | 13-18 / 20-22 / 24-28 / 38-46 | DDX_Radio(IDC_RADIO_INDEX1_1POS) |
| CDlgVisionViewShow2Pos::CDlgVisionViewShow2Pos / CDlgVisionViewShow2Pos::~CDlgVisionViewShow2Pos / CDlgVisionViewShow2Pos::DoDataExchange / CDlgVisionViewShow2Pos::OnInitDialog | 17-22 / 24-26 / 28-32 / 42-50 | |
| CDlgVisionViewShow3Pos::CDlgVisionViewShow3Pos / CDlgVisionViewShow3Pos::~CDlgVisionViewShow3Pos / CDlgVisionViewShow3Pos::DoDataExchange / CDlgVisionViewShow3Pos::OnInitDialog | 13-18 / 20-22 / 24-28 / 38-46 | |
| CDlgVisionViewShow4Pos::CDlgVisionViewShow4Pos / CDlgVisionViewShow4Pos::~CDlgVisionViewShow4Pos / CDlgVisionViewShow4Pos::DoDataExchange / CDlgVisionViewShow4Pos::OnInitDialog | 13-18 / 20-22 / 24-28 / 38-46 | |
| CDlgVisionViewShow5Pos::CDlgVisionViewShow5Pos / CDlgVisionViewShow5Pos::~CDlgVisionViewShow5Pos / CDlgVisionViewShow5Pos::DoDataExchange / CDlgVisionViewShow5Pos::OnInitDialog | 13-18 / 20-22 / 24-28 / 38-46 | |
| CDlgVisionViewShow6Pos::CDlgVisionViewShow6Pos / CDlgVisionViewShow6Pos::~CDlgVisionViewShow6Pos / CDlgVisionViewShow6Pos::DoDataExchange / CDlgVisionViewShow6Pos::OnInitDialog | 13-18 / 20-22 / 24-28 / 38-46 | |
| CDlgVisionViewShow10Pos::CDlgVisionViewShow10Pos / CDlgVisionViewShow10Pos::~CDlgVisionViewShow10Pos / CDlgVisionViewShow10Pos::DoDataExchange / CDlgVisionViewShow10Pos::OnInitDialog | 13-17 / 19-21 / 23-27 / 37-45 | |

## 工作原理

### 1. 运行主窗 CDlgVisionRun（每工位一个）

**1.1 五个页签及可见性**（UpDateRadioShow，DlgVisionRun.cpp:1223-1302）。radio 序号 m_nRadioParam：0 对位信息、1 通信信息、2 产品信息、3 检测信息(折弯)、4 对位参数（DlgVisionRun.cpp:1161-1209；控件 ID 5195..5199 连续，代码依赖 `IDC_RADIO_RUN_ALIGN + i`）。
- 对位信息、通信信息、对位参数：恒显示（:1241,1244,1269；对位参数页“是否允许改”由 m_bMainframeSetAlignParam 控制可编辑，不控可见，见 :1266 注释）。
- 产品信息：权限树 eProductAuthorize_CheckMode 的 bShow && bEnable && 当前产品 `GetAlignCheckInfo(0).m_bCheckTargetAndObjectDis`（:1251-1258）。
- 检测信息：`optionInfo.m_bShowBend`（:1264）；切到该页时实际显示还取决于 m_bShowBendDlg（同一开关，:1199-1200）。
- 若当前选中页被隐藏，回退到第一个可见页（:1281-1294）；radio 行宽 = 可见数 × 60 px（:174）。
- 日志：`修改[运行界面信息]由%s到%s`，名字表 {对位信息,通信信息,产品信息,检测信息,对位参数}（:1216-1218）。

**1.2 产品切换**（OnBnClickedBtnLoadProduct，:891-966）
1. 内存产品号 `idx = TotalProductData.GetProductIndex(大品种 sel, 小品种 sel)`（:900-902）。
2. `SetCurCalibDataIndex(idx)` → `SetCurProductIndex(idx)`，成功则 UpdateCurProductAlignInfo（:906-911）；随后 `SetProductCameraShutter(idx)`（:914，在判空之外）。
3. 多工位一键切换：仅当主窗 `m_SysOptionConfig.m_bEnableMulitWS`（:925）。全局工位类型 `GetAllWSType`：0 单一品种 / 1 大小品种 / 2 混用（:920）。混用且本次是改小品种（m_bIfBigProduct==false）→ 不联动直接返回（:921-924）。否则对其余每个工位 it：目标号默认用**本工位**的 (fa,chd) 换算；混用时改用“同一大品种 + 目标工位自己的 GetLastChdIndex(fa)”（:944-949）；对该工位 SetCurCalibDataIndex/SetCurProductIndex，成功则 `PostMessage(主窗, WM_UPDATE_SINGLE_PLATFORM_INFO, it, 0)`，再 SetProductCameraShutter（:951-963）。
4. 大品种 combo 变化：小品种列表重建并选中 `GetLastChdIndex(fa)`（上次用过的小品种），然后加载（:869-889）；小品种变化记日志 `主界面修改[当前产品]工位%d产品%d由%s到%s`（:864）。combo 项格式 `"%03d|名称"`，序号 1 起（:665,674）。
5. 「产品设置」按钮：`ExecuteSinglePlatformProductManage(platformIndex)`（VisionASMDLG.cpp:2521），返回后若 `m_bEnableSearchShutter`，对每台相机 `Sleep(10); UpdateCameraShutter(j)` 恢复环境曝光（:1100-1107）。共享相机工位隐藏该按钮（:773-780）；`m_bProductFaChd` 为假时隐藏小品种 combo（:764-771）。

**1.3 引擎 → 主窗消息**（WindowProc，:307-490；仅 m_pVisionASM 非空时处理）

| 消息 | 处理 |
|---|---|
| WM_UPDATE_VISION_RUN_ALIGN_OFFSET_INFO (WM_USER+101) | 对位信息页刷新补偿 |
| WM_UPDATE_ALIGNER_PROCESS_INFO | 对位信息页刷新过程量 |
| WM_UPDATE_ALIGNER_PROCESS_INFO_RESULT (WM_USER+6) | lParam=MAKELONG(扩展产品号, bPick)（vsBaseVisionAlign.cpp:38659）；LOWORD/HIWORD 拆开 → 对位参数页加一行结果 |
| WM_UPDATE_CUR_PRODUCT_ALIGN_INFO | 全页刷新 |
| WM_UPDATE_ALIGN_PRECISION | 刷新精度，**无 break**，贯穿执行 WM_UPDATE_ALIGN_OFFSET 分支 |
| WM_UPDATE_COMM_COMMAND_INFO | 通信页置脏 |
| WM_UPDATE_BEND_INSPECT_RESULT (WM_USER+80) / _CIRCLE_ / _DETAL_ | GetBendInspectResult + GetAlignerProcessInfo 后刷新对应表 |
| WM_UPDATE_ALIGNER_TARGET/OBJECT_SIZE_INFO、_ANGLE_INFO | 产品信息页当前值 + 对位信息页里的尺寸验证窗 |
| WM_UPDATE_ALIGNER_TARGET/OBJECT_STD_SIZE/ANGLE_INFO | 产品信息页标准值（输入模式） |

### 2. 对位信息页（只读显示 + 工艺/标定入口）

**2.1 显示格式**：耗时 `%.1f`（ms，dTime 来自 GetTimeMilli，vsXYDVisionAlign_Ex.cpp:685）、次数 `%d`、平台移动量 dXMove/dYMove/dDMove 与产品偏差 dXOffset/dYOffset/dDOffset 均 `%.4f`（:739-778）；显示后把本地缓存 memset 清零（:807）。补偿量：`GetAlignerOffset()` 与 `GetCurAlignerOffsetIndex()+1`；`m_bChange2um` 为真时 X/Y 显示 = mm×PRECISIONXYUNIT(1000)、格式 `%.2f`、单位 um，θ 显示 = °×1、格式 `%.4f`；否则三者 `%.4f` mm/°（:586-621；宏见 vsVisionAlignDef.h:44-47）。

**2.2 按钮 → 动作**（全部先写操作日志，多数先 `m_pParent->SetRunCommInfoShow()` 把运行区切到“通信信息/指令信息”，便于看到指令往来）

| 按钮(rc 文字) | 动作 | 行 |
|---|---|---|
| 计算虚拟对象位置 | CDlgCalcuVirtualObject 模态 | 1511-1589 |
| 关联计算（目标） | 需目标/对象相机分离；按 `GetCalibTargetMarkPatternMode()`：eFixCoordinateDmCodeCalib→CDlgCalibTargetUseCode，eFixCoordinateBoardCalib→CDlgCalibTargetUseBoard，其余→CDlgCalibTargetEx；退出后若 m_bEnableSearchShutter 或模式==eDmCodeCalib 则恢复环境曝光；`AddAllGuiCalibrateGraphicsToDisplay()` | 1592-1656 |
| 关联计算（对象） | 与上相同（同三种对话框），恢复曝光条件只看 m_bEnableSearchShutter | 1696-1768 |
| 计算基准拾取位置 | CDlgCalcuBenchPick | 1659-1693 |
| 对象尺寸验证 / 目标尺寸验证 | 非模态 CDlgCalibCheckBySize，m_nTypeIndex 0/1；置引擎 m_bIsExecuteSizeCheck=TRUE；窗口居中、高度×1.1；三个验证按钮同时禁用 | 1770-1856 |
| 对位过程验证 | 非模态 CDlgCalibCheckByFixedTargetAligner；m_bIsExecuteFixTargetCheck=TRUE | 1956-1994 |
| 对象手动标定 | 每组位置数(分离时 /2) > 4 直接返回；eCalibManualUseDmCode→CDlgCalibObjectUseCode，eCalibManualUseBoard→CDlgCalibObjectUseBoard | 3076-3151 |
| 示教点胶头位置 | CDlgCalcCamToGlue | 3153-3186 |
| 点胶路径规划 | CDlgGluePathPlan，`SetGluePathTool(当前产品 m_vcAlnGluePath[0])` | 3189-3219 |
| 显示点胶信息 | 非模态单例 CDlgVisionRunGlueInfo | 3222-3249 |
| 分区补偿设置 | CDlgAlignOffsetByAreaSet；关闭后 `GetAlignOffsetByArea().m_bEnable` 真→`m_cVisionAlignGui.SetAllPosAlignOffsetByArea(空)`，否则隐藏 | 3250-3283 |
| 手动触发指令 | `SetManualTriggerCmdEnable(true)` → 切资源句柄 g_hinstanceRes → CDlgManualTriggerCmd → 若 `m_bEnableCommCustomization && m_bEnableMultiComm`（联得定制双通信）则 `ClearPlcPlatformTrigger(1)` 清第二通信的 PLC 触发 → `SetManualTriggerCmdEnable(false)` | 3289-3321 |
| 对象标定信息 | CDlgShowCalibrateInfo | 3324-3337 |

**2.3 可见/可用规则**（SetDlgItemVisible :1103-1299，EnableDlgItem :1301-1477）
- 计算虚拟对象：`GetVirtualObjectMarkEnable()`。
- 关联计算：`m_bTargetObjectCamSeparate && m_eTarAutoCalibAlignMode==eAlignDefort`；中间平台类型 ePlatformXYPD 显示“对象”版，否则“目标”版；可用还需当前产品 `GetCalibTargetMarkEnable()`。
- 对象手动标定：CalibMarkPatternMode ∈ {eCalibManualUseDmCode, eCalibManualUseBoard}。
- 基准拾取：m_bPlatformPick；点胶三钮：m_bPlatformGlue；分区补偿：m_bEnableAlignOffsetMarkByAera。
- 三个验证：各自 option 开关且位置数 ∉ {5,10}；**可用条件 = 开关 && !bEnable && 主窗 m_bIsRunning**（即只在运行且界面锁定时可点）。
- 手动触发指令：仅 `m_CommParamInfo[0].m_eProtocolType >= 10`（PLC 寄存器类协议，CommProRegDef.h:26 eProRegBase=10）才显示；可用 = m_bIsRunning。
- 标定信息：m_bShowCalibInfo && m_eMidPlatformType < 3。

**2.4 非模态验证窗协议**（WM_DLGDESTROY=WM_USER+300、WM_CALCSIZE=WM_USER+301，DlgVisionRun.h:13-14）
- 验证窗每采一次 Post WM_CALCSIZE(1=尺寸验证 / 2=过程验证)（DlgCalibCheckBySize.cpp:1521，DlgCalibCheckByFixedTargetAligner.cpp:491）。
- 类型 0（对象尺寸）：拷 `m_vdObjectSize`，`m_nExecuteCheckTimes = 列表行数`，日志 `第%d次对象尺寸验证` + 每项 `名:%f\n`，逐位置 `位置%d,图像坐标-平台坐标:` + 图像坐标 + `GetObjectMarkPlatformPosForCheck` 平台坐标，写 `m_strCalibrateProcessPath4`（:2797-2844）。
- 类型 1（目标尺寸）：位置基址 nBase = 分离 ? PosNum/2 : 0，平台坐标用 `GetTargetMarkPlatformPosForCheck`，名值以逗号分隔（:2847-2904）。
- 类型 2（过程验证）：GetAlignerProcessInfo，目标/对象各位置坐标日志 + `对位平台偏移量：X:%.3f,Y:%.3f,D:%.3f`，写 `m_strCalibrateProcessPath5`（:2916-2998）。
- 引擎每次刷新尺寸消息时同步到验证窗：轴位 `m_AlignerAxisInfo`（仅 m_nGetAxisOption==0）、当前搜索序号的图像坐标与平台坐标（:812-935）。
- 关闭：WM_DLGDESTROY(1/2) → 复位 m_bIsExecuteSizeCheck/m_bIsExecuteFixTargetCheck=FALSE、m_nExecuteCheckTimes=0，删窗，三按钮恢复可用（:2731-2781）。

**2.5 补偿方向图**：路径 = exe 目录 + `platInfo.m_strPlatformDetailSavePath`（如 `\VSConfig\WS0`）+ `\` + `optionInfo.m_strOffsetPicturePath`，按控件尺寸 LoadImage bmp（:3011-3056）。

### 3. 对位参数页（主界面直接改精度/补偿）

- 可编辑开关：`m_SysOptionConfig.m_bMainframeSetAlignParam`（:1142-1169）。
- 最多对位次数：正整数 1..50 → `SetAlignerMaxTime(n)`（:595-625）。
- 精度 X/Y/θ：只允许正数（键盘无负号），`%.4f`；um 模式下 X/Y/θ 都 `/PRECISIONXYUNIT 或 /PRECISIONDUNIT`；三值一起 `SetAlignerPrecision(CCoordPos)`（:660-847）。
- 补偿序号：1..ALIGNOFFSETNUM(25)（vsAlignToolDef.h:22）→ `SetCurAlignerOffsetIndex(n-1)`（:881-912）。
- 补偿 X/Y/θ：IsStringNumerical 且 |v| ≤ optionInfo.m_dOffsetMaxX/Y/D（同一数值直接与 mm 上限比）→ `%.4f` → um 时 /1000 → `SetCurAlignerOffset(序号-1, {X,Y,θ})`（:946-1140）。
- 相对补偿框：|v| > m_dVersusOffsetMaxX/Y/D 则清 0，否则 `%.4f`（:1231-1368）。“+X/+Y/+θ”：取当前补偿框三值，对应轴 += 相对值，若结果超 ±m_dOffsetMax 则该轴保持原值，写 SetCurAlignerOffset；日志区分成功 `由原绝对值%4f+相对补偿值%4f得到X最终绝对补偿值%4f` 与 `[绝对补偿值失败]`（:1398-1571）。
- 每次写补偿后 UpdateAlignCurOffsetInfo 回显，并 `SendMessage(父, WM_UPDATE_VISION_RUN_ALIGN_OFFSET_INFO)` 让对位信息页同步（:198）。
- 编辑交互：SetFocus 时若开虚拟键盘 → 先 PostMessage(主窗, WM_SETFOCUS) 抢焦点，弹数字键盘，变更写操作日志（`主界面修改工位%d产品%d[设置精度]的[X]由%s到%s` 等），再手动调 KillFocus 校验。
- 对位结果列表：每次 WM_UPDATE_ALIGNER_PROCESS_INFO_RESULT 加一行：时间 `%02d:%02d:%02d:%03d`、结果 `OK`/`Retry`（拾取对位且有扩展产品号时为 `Hand_%d`）、平台移动 X/Y/D `%.4f`；行数 >40 时先删首行（:252-407）。

### 4. 通信信息页
- 三种日志（每个通信对象 m_CommObj[idx]）：m_cLogOriginalCommInfo（原始报文）、m_cLogTranslateCommInfo（指令翻译）、m_cLogRegisterCommInfo（寄存器读写），`GetOperationLogInfo(deque<CString>)` 后 `\r\n` 拼接，滚动到底（:223-328）。
- `m_nShowRunCommandDetail==0` 时一律清空不显示；非 PLC 协议（`IsPlcProtocolType()` 假）只显示原始报文（:225-253）。
- 刷新节流：引擎只置脏标志，1 s 定时器检查后刷新（:369-375, :447-460）。双通信（m_bEnableMultiComm）显示“通信一/二”切换 m_nCommIndex（:182-210, :533-540）。清除：Sleep(100) 后清三种日志（:413-428）。

### 5. 产品信息页（检查模式：对象/目标尺寸与角度）
- 数据源：`CAlignCheckInfo = 产品.GetAlignCheckInfo(扩展产品号)`，字段 m_dTargetDis0..5、m_dObjectDis0..5、m_dTargetAngle0..3、m_dObjectAngle0..3；当前值来自 AlignerTarget/ObjectSizeInfo.m_vdTargetSize/m_vdObjectSize[0..5]、AngleInfo.m_vdTargetAngle/m_vdObjectAngle[0..3]（:404-463, :614-628, :967-981）。
- 状态灯：m_vnCheckStatus[i] 0→黄(255,255,0) 未检，1→绿 OK，2→红 NG（:638-648）。
- 显示行数（UpdateDlgItem :1084-1142）：位置数 2→1；3→不分离 3/分离 0；4→分离 1/不分离 4；6→分离 3/不分离 0；8→分离 4/不分离 0；10→4；其他 1。角度行的显示代码已整段注释，角度控件实际永不显示（:1162-1237）。
- 名称：尺寸名来自语言串 IDS_STR_STATIC_ALN{2P2V2,3P3V3,4P2V2,4P4V4,6P3V3,8P4V4}_*；角度名硬编码，如 4 位不分离 `角度12-24/24-43/43-31/31-12`，8 位分离目标 `角度56-68/68-87/87-75/75-56`，10 位分离目标尺寸覆写为 `尺寸67/89/68/79`、目标角度 `角度67-79/79-98/98-86/86-67`（:1318-1484）。
- 编辑：可编辑开关 m_bMainframeSetAlignParam；尺寸 KillFocus：正数 → `%.4f` → `m_bChangeProductSize2um` 时 /1000 → 写字段 → `SetAlignCheckInfo(info, m_nMultiCalibExtensionIndex)`；角度 KillFocus 直接 atof 写入（不换算）（:1657-2772）。
- um 显示：尺寸 ×1000 `%.2f`，表头改“标准值(um)/当前值(um)”（英文 Std/Cur Value(um)，繁体不改）（:349-392）。
- 多标定扩展（m_bEnableMultiCalibExtension）：combo 项 1..m_nMultiCalibExtensionMaxNum+1；运行中每次尺寸消息都把 combo 跟到 `GetAlignExProductIndex()` 并重读标准值（:589-599）；手动切换 combo 只读显示（%.4f，忽略 um）（:2775-2872）。

### 6. 检测信息页（折弯 / 圆）
- 简表 10 行 × 7 列：列 0 名称、1 基准、2 下公差、3 上公差、4 左、5 右、6 其它（:963-982）。行→字段：0 LX、1 LY、2 LDis（测量值在列 4）；3 RX、4 RY、5 RDis（列 5）；6 TargetDis、7 ObjectDis、8 SubtractX(LX−RX)、9 SubtractY（列 6）（:243-482）。
- 判定（与引擎 vsBaseVisionAlign.cpp:52731-52732 相同）：**OK ⇔ base − low ≤ v ≤ base + high**，结构注释“0:基准值,1:下限,2:上限”（vsAlignToolParam.h:998）；NG 格红底（:491-499, :1115-1119）。
- 圆表 1 行“半径”，m_dRangeCircleRadius[3]，测量 m_dCircleRadius[0]→列 4、[1]→列 5（:537-611）。
- 编辑：只允许双击列 1..3（:1143）；点击别处提交 → `SetBendInfo + SaveProductDataInfo(当前产品)`；若下公差 > 上公差，把下公差改成上公差再保存（:1196-1215）。持久化 XML 键（vsBaseVisionAlign.cpp:25977-26019）：`BendInspectBaseInfo/Base{LX,LY,LDis,RX,RY,RDis,TargetDis,ObjectDis,SubtractX,SubtractY}{,Low,High}`。
- 明细日志表 23 列：时间 `%02d:%02d:%02d`、产品 ID、对位次数、Move XYD、Product XYD、Lx Ly Rx Ry、L/R 距离、目标/对象距离、X/Y 差、左右中心 XY（均 `%.3f`），新记录插在第 0 行；超过记录上限(默认 100，0..1999)清空（:637-806）。

### 7. 点胶信息浮窗
当前产品 `m_vcAlnGluePath[0]` 中 eGlueGuiType_LineSeg 元素：条数 = 线段数；速度 = 第 1 条线 `m_nAxisSpeed`（mm/s）；线间距 = ‖第 2 条线 m_vMarkStartPoint − 第 1 条线 m_vMarkStartPoint‖（mm）（DlgVisionRunGlueInfo.cpp:99-136）。只读，不回写。

### 8. 工位主视图 CDlgVisionView2

**8.1 显示窗数与映射**：显示数 = m_nShowMode==0 ? 位置数 : 相机数（:3190）。按位置：位置 i ↔ 窗 i；按相机：位置 j 的 m_nCamIndex ↔ 窗；共享显示工位直接借宿主工位 `m_pDlgVisionView[m_nShareShowPlatformIndex]` 的窗（:3217-3256）。m_vvGuiMapPosIndex[窗] = 该窗承载的位置列表；按相机显示且多位置共窗时，右键操作弹 CDlgPosSelect 选位置（:3953-3960）。

**8.2 “显示位置”模式号**（radio 顺序取自 rc；默认 = “全部”）

| 显示数 | 0..N-1 | 组合 | 全部（默认） |
|---|---|---|---|
| 1 | 位置1=0 | — | 1 |
| 2 | 0,1 | — | 2 |
| 3 | 0..2 | — | 3 |
| 4 | 0..3 | 4=1,2；5=3,4 | 6 |
| 5 | 0..4 | — | 5 |
| 6 | 0..5 | 6=1,2,3；7=4,5,6 | 8 |
| 8 | 0..7 | 8=1-4；9=5-8；11=2,4,6,8；12=1,3,5,7（联得 7+7 POL-LAMI） | 10 |
| 10 | 0..9 | 10=1-5；11=6-10；12=2345/78910；13=1345/68910；14=1245/67910；15=1235/67810；16=1234/6789 | 17 |

选择持久化在平台选项 `m_nViewShowInfo`（100 表示未设置），确认后 SavePlatformOptionInfo（:2365-2393, :4383-4608）。“全部”时使用 m_vpDisplayLayout[m_nDisplayShowMode] 排布（越界归 0，:2457-2465）。

**8.3 交互功能**
- 测量模式（右键“进入/退出测量模式”）：三击状态机——第 1 击定起点（蓝线跟随鼠标），第 2 击定终点：Δ = 终点−起点（像素），`GetPlatformOffsetFromImageOffset(位置, Δ, Δplat)`，标签 `PixelDistance: %.3f  RealDistance: %.3f`（|Δ|、|Δplat|，红线）；第 3 击清除。点击坐标超出图像范围忽略（:4185-4287）。
- 双击调曝光：需运行中、`m_bDBLSetShutterEnable`、显示模式≠1(帧有效)；CDlgCalibTargetShutterSetting，OK → `vsConfig->m_vCameraParam[cam].m_dShutter = dlg.m_dDmCodeShutter`，`SaveCameraInfo + SaveJobCameraInfo`；取消 → `SwitchToSearchShutter(pos, 原曝光)`；期间 `m_bIsSetShutterInMain=TRUE`（:3973-4011, :4289-4363）。
- 右键改模板：需 `m_bDBLMakeToolEnable`、非共享平台、未启用 m_bEnableSearchShutter、有产品。对象/目标判定：分离时 pos < PosNum/2 为对象，否则目标；不分离时由菜单项决定。权限 eProductAuthorize_Object/TargetTemplateSet；新建模板（原工具为空）时内存或磁盘占用告警则拒绝并设错误码 SetErrCodeCmd(-2)/eSysDiskUsedRateWarning。CDlgSearch OK 后若产品已切换则不保存；保存前最多等 1000×10 ms 直到 `m_bIsUse_Object/TargetSearch[pos]` 为假，置 `m_bIsUse_*Save[pos]` → `SetRepoAln*SearchTool(prod,pos,0,tool)` → `SaveAln*SearchToolRepository(prod)`；启用搜索曝光时同时写产品搜索曝光并 SaveProductDataInfo + SetCameraShutterByProduct（:3676-3888）。
- 手动目标/对象搜索按钮：`ExecuteManualSearchMark(eTargetSearch/eObjectSearch)`；按钮显示受 m_bManualAfTar/ObjSearchFailShowButton，可用需运行中（:3300-3338, :3640-3657）。
- 单击状态栏：`PostMessage(操作对话框, WM_SHOW_OPERATION_DLG, 工位号)`（:2824-2828）。
- 十字线：中心 = `GetPosImageROIParam(pos).m_dCrossX/Y`，尺寸 30000×30000，可见 = 有图 && m_bCrossVisible（:3434-3463, :2888-2895）。
- 状态栏：成功绿字/失败红字，底色 RGB(66,69,70)，文本 `Info1:Info2`；共享显示时写到宿主的“其它工位状态”（成功底 (54,164,186)，失败底 (201,91,69)）（:3353-3414）。

**8.4 引擎 → 视图消息**（WindowProc :2833-3149）

| 消息 | 参数编码 | 动作 |
|---|---|---|
| WM_UPDATE_DISPLAY_IMAGE | w=位置 | 按相机显示时只有该相机第一个位置刷新（目标在另一台电脑且分离的目标位置除外）；共享显示且实时模式(m_nDisplayMode==0)不刷新；UpdateDisplayImage(pos) |
| WM_UPDATE_STATUSBAR_INFO | — | GetStatusBarInfo → 状态栏 |
| WM_UPDATE_CALIBRATE_TARGET_GRAPHIC | w=pos, l=bShow | ShowGuiCalibrateGraphics；帧有效模式重绘 |
| WM_CAMERA_REMOVAL / WM_CAMERA_ARRIVAL | w=pos | 清图 / 刷状态 |
| WM_CAMERA_OUTLINE_UPDATE | LOWORD(w)=相机 | 该相机所有位置 Post WM_CAMERA_REMOVAL，UpdateCameraOnLineInfo |
| WM_UPDATE_CHANGE_PRODUCT_SET_DISPLAY | w,l | UpdateChangeProductSetDisplay |
| WM_SAVE_VDB_FILE | w=pos, l=SearchMode | 按相机显示且目标非平台移动时窗号=相机号 → SaveSearchVDBFile |
| WM_SAVE_VDB_FILE_RESULT | 同上 | NG 图“按位置存”：GetSearchResultv()[窗号] → SaveSearchVDBFileResult |
| WM_UPDATE_ALIGNER_GUI_SHOW | LOWORD(w)=pos, HIWORD(w)=可见, l=SearchMode | UpdatePosSearchResult / UpdatePosGuiInvisible |
| WM_UPDATE_ALIGNER_COMBINE_GUI_SHOW | 同上 | 对象→目标连线 |
| WM_UPDATE_ALINGER_OFFSET_AREA_GUI_SHOW | 同上 | 分区补偿区域 |
| WM_OBJ_TAR_MANUAL_SELECT_MARK | w=MarkType, l=pos | ExecuteManualSelectMark，返回值即结果 |
| WM_CALIB_MANUAL_SELECT_MARK | LOWORD(w)=pos, HIWORD(w)=移动序号, l=Mark 数 | ExecuteCalibManualSelectMark |
| WM_UPDATE_EXTRA_TEXT_GUI_SHOW / _HIDE | LOWORD(w)=pos, HIWORD(w)=可见；LOWORD(l)=文本序号, HIWORD(l)=颜色 | 额外文字 |

**8.5 布局**：标题栏（工位名 80、状态、其它工位状态、显示位置 100、手动目标搜索 100、手动对象搜索 100、“<<”/“>>” 50）；主布局 0 = 运行信息区在右（宽 440），主布局 1 = 在下（高 440）（:189-275）。10 位第 5 种布局把位置 5、10 放在 3/4、8/9 中间，用位置 5/10 宽度一半做负边距（ReSetOffset :4611-4653）。

## 接口与调用关系

- 本范围调用（引擎 vcBaseVisionAlign / vcXYDVisionAlign）：GetTotalProuductData、SetCurCalibDataIndex、SetCurProductIndex、SetProductCameraShutter、UpdateCameraShutter、GetAlignerProcessInfo(info[,扩展号])、SetAlignerMaxTime、SetAlignerPrecision、SetCurAlignerOffsetIndex、SetCurAlignerOffset、SetAlignCheckInfo、GetAligner{Target,Object}{Size,Angle,StdSize,StdAngle}Info、GetBendInspectResult、SaveProductDataInfo、SetManualTriggerCmdEnable、ClearPlcPlatformTrigger(1)、AddAllGuiCalibrateGraphicsToDisplay、ExecuteManualSearchMark、ExecuteManualSelectMark、ExecuteCalibManualSelectMark、GetPlatformOffsetFromImageOffset、GetPosCameraShutter、SwitchToSearchShutter、SaveCameraInfo、SaveJobCameraInfo、SetRepoAln{Object,Target}SearchTool、SaveAln{Object,Target}SearchToolRepository、SaveSearchVDBFile(Result)、UpdateDisplayImage、SavePlatformOptionInfo、VisionAlignLogRecord(m_strCalibrateProcessPath4/5)、m_CommObj[i].m_cLog{Original,Translate,Register}CommInfo、m_cVisionAlignGui.*。
- 本范围打开的对话框：CDlgCalcuVirtualObject、CDlgCalcuBenchPick、CDlgCalibTargetUseCode/UseBoard/Ex、CDlgCalibObjectUseCode/UseBoard、CDlgCalibCheckBySize、CDlgCalibCheckByFixedTargetAligner、CDlgCalcCamToGlue、CDlgGluePathPlan、CDlgAlignOffsetByAreaSet、CDlgManualTriggerCmd、CDlgShowCalibrateInfo、CDlgSearch、CDlgCalibTargetShutterSetting、CDlgPosSelect、CDlgVisionViewShowNPos。
- 主窗 CVisionASMDlg：GetAllWSType（VisionASMDLG.cpp:4696）、ExecuteSinglePlatformProductManage（:2521）、AddVisionRunDlg/SetCameraNumber（:720-741）、m_SysOptionConfig.{m_bMainframeSetAlignParam,m_bChange2um,m_bChangeProductSize2um,m_bEnableMulitWS,m_nShowRunCommandDetail,m_bDBLSetShutterEnable,m_bDBLMakeToolEnable,m_nDisplayMode,m_bSysKeyboardEnabled}、m_bIsRunning。
- 引擎发消息的入口：vsBaseVisionAlign.cpp:38636-38664（过程信息/结果）、:53091（折弯结果）；验证窗回调 DlgCalibCheckBySize.cpp:956/964/1521、DlgCalibCheckByFixedTargetAligner.cpp:491/693/700。

## 复刻要点

1. **单位与格式**：um 显示 = mm×1000、`%.2f`；θ 始终 °、`%.4f`；mm 模式全部 `%.4f`；过程量 `%.4f`，耗时 ms `%.1f`；折弯一律 `%.3f`。写回时 um 值 /1000（仅尺寸、精度、补偿；产品角度不换算）。
2. **精度/补偿校验**：最多对位次数 1..50；补偿序号 1..25（内部 0 基）；精度只收正数；补偿 |v| ≤ m_dOffsetMaxX/Y/D；相对补偿超 m_dVersusOffsetMax 置 0；“+X”越界保持原值。
3. **折弯判据** base−low ≤ v ≤ base+high，XML 键名 `Base*`/`Base*Low`/`Base*High` 原样保留，修改即保存当前产品。
4. **产品切换时序**：SetCurCalibDataIndex → SetCurProductIndex → 刷新 → SetProductCameraShutter；多工位联动规则（混用只联动大品种，目标工位取自己的“上次小品种”）。
5. **手动触发指令**只对寄存器协议(类型≥10)开放；关闭时联得定制双通信要清 PLC 平台触发，并复位手动触发使能——这是与 PLC 交互的界面入口，复刻时应保持“进入置位、退出清位”。
6. **对位结果行**：结果 `OK`/`Retry`/`Hand_n`，列表最多约 41 行滚动；MAKELONG(扩展号,bPick) 的 16 位打包。
7. **显示位置模式号表**（§8.2）与 m_nViewShowInfo=100 未设置哨兵，需要原样兼容以读旧配置。
8. 非模态验证窗与引擎的标志位协议（m_bIsExecuteSizeCheck / m_bIsExecuteFixTargetCheck / m_nExecuteCheckTimes）及日志文本格式。
9. 主界面改模板：保存前“等搜索空闲（≤10 s）→ 置保存标志 → 存仓库 → 清标志”的互斥顺序。

## 疑点与缺陷

- DlgVisionRun.cpp:342-351 WM_UPDATE_ALIGN_PRECISION 缺 break，贯穿到补偿刷新（结果上无害，但不是意图）。
- DlgVisionRun.cpp:476-481 OBJECT_STD_ANGLE 消息调用了 GetAlignerObjectStdSizeInfo（笔误）。
- DlgVisionRun.cpp:1252 用 IDC_RADIO_EIGHT_SHAPE，其值 5198 恰好等于 IDC_RADIO_RUN_INSPECT（resource.h:2104/2118），随后 :1274 循环又覆盖，等于无效代码；:1288 回退时总勾选第 0 个 radio 而非 i。
- DlgVisionRun.cpp:851/872/914/963 在判空之前/之外解引用 m_pVisionASM / pVisionASM。
- DlgVisionRunAlignInfo.cpp:1499 `pMsg->message == VK_DOWN` 应为 WM_KEYDOWN，Esc/Enter 屏蔽无效。
- DlgVisionRunAlignInfo.cpp:387-502、663-711、713-730 函数体整段注释，是空函数。
- DlgVisionRunAlignModifyInfo.cpp:262 `Format("%d", double dTime)`，耗时串是垃圾值（未显示到列表，影响小）；:35 补偿序号初值 "0.0000"。
- 扩展产品号 -1 经 MAKELONG 打包后 LOWORD 收到 65535（DlgVisionRun.cpp:329），`AlignExProductIndex != -1` 永真，拾取对位会显示 `Hand_65536` 并以 65535 调 GetAlignerProcessInfo（DlgVisionRunAlignModifyInfo.cpp:256,274-277）。
- DlgVisionRunAlignModifyInfo.cpp:1023-1064 补偿 Y 的 KillFocus 缺 m_bKillFocusEnabled 判断（虚拟键盘期间会提前提交）。
- “+X/+Y/+θ”（:1398-1571）直接用编辑框文本，um 模式下未 /1000 就 SetCurAlignerOffset，补偿放大 1000 倍；+θ 上界误用 m_dOffsetMaxX（:1545）。um 模式下 IsStringOverMax* 拿 um 数值比 mm 上限，范围被缩小 1000 倍。
- 产品信息页 um 模式：标准/当前**角度**也 ×1000 显示（DlgVisionRunProductInfo.cpp:421-435, 864-867, 917-920, 967-970），而写回角度不 /1000，编辑一次角度即被放大；扩展号 combo 切换/UpdateStdSizeExProduct 又一律 `%.4f`（不看 um），三处口径不一致。
- 产品信息页 IsStringPositiveNumerical 与折弯页同款运算符优先级错误：`(i==0 && ch=='+') || ch=='-'`，任意位置的 '-' 都放行（DlgVisionRunBendInspectInfo.cpp:209、DlgVisionRunProductInfo.cpp:1595），“正数校验”名不副实。
- DlgVisionRunBendInspectInfo.h:64,88 m_bSimpleOK/m_bCircleOK 声明为 double[2000][2000]（各 32 MB，且应为 BOOL[2000][30]）；三张 CString[2000][30] 表另占约 18 万个 CString——每工位一个页签，内存极大。
- DlgVisionRunBendInspectInfo.cpp:653 下移数据时内层 j 从 MAX_COL_NUM(30) 开始，越界 1 列；:1209-1214 “下公差>上公差则改为上公差”对公差语义并无必要。
- DlgVisionRunCommInfo.cpp:193-205 ResetLayout 的对象 m_pBtnCommIndexLayout 从未加入主布局（加入的是局部 EX 布局），调整无效。
- DlgVisionRunGlueInfo：构造未初始化 m_pParent/m_pVisionASM；只有一条线时线间距 = 第一点到原点距离。
- DlgVisionView2.cpp:3014 先 `SearchResultv.at(nCamIndex)` 再判界，越界抛异常；:3110-3121 WM_CALIB_MANUAL_SELECT_MARK 切了资源句柄未恢复；:4150/4189/4262 GetClickGuiIndex 返回 -1 时直接下标访问；m_pSetOffsetPos34/89 构造未初始化（仅 10 位第 5 种布局时赋值）。
- DlgVisionView2.cpp:3752 提示文字“模板模板设置未启用”（应为目标模板）。
- DlgVisionRun.cpp:97-101 产品信息子页只 delete 未 DestroyWindow；AlignInfo 析构对点胶窗同样。
