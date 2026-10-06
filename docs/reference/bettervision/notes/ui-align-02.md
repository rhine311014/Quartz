# ui-align-02 产品设置对话框（第 2 组）：补偿页、对角补偿计算、实时补偿、补偿方向、标记点微调、产品管理主框、对象/关联/检测模板页

> 范围：VisionASM10 下 18 个文件全部逐行读完（约 15 500 行）。全部 UTF-8 BOM，无需 GBK 转码。
> `DlgSysKindAlignSetting.h` 是**死代码**：它的 .cpp 不在 VisionASM.vcxproj 中，`DlgSysKind.h:11` 对它的 include 也被注释掉了，只作为字段清单参考。
> 其余 .cpp 都在 vcxproj 中（vcxproj:182-360）。界面资源文本取自 `VisionASM.rc`（GBK），摘录放在 `_tmp/ui-align-02_rc.txt`。

## 覆盖清单

### DlgKindAlignSetting_Offset.cpp（CDlgKindAlignSetting_Offset，产品设置-补偿页，83 个函数）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgKindAlignSetting_Offset::CDlgKindAlignSetting_Offset | 21-84 | 各成员缺省值，补偿字符串缺省 "0.000000" |
| CDlgKindAlignSetting_Offset::~CDlgKindAlignSetting_Offset | 86-88 | 空 |
| CDlgKindAlignSetting_Offset::DoDataExchange | 90-130 | 编辑框/复选框/组合框 ↔ 成员变量（见“控件表”） |
| （消息映射） | 133-200 | 按钮、组合框、编辑框获得/失去焦点、双击事件 |
| CDlgKindAlignSetting_Offset::OnBnClickedButtonOffsetCalculate | 205-252 | 打开对角补偿计算对话框（按钮文字“产品尺寸设置”），把产品尺寸和虚拟位置参数传进传出 |
| CDlgKindAlignSetting_Offset::OnBnClickedButtonProductOffset | 254-280 | 打开“补偿方向设置”，带入/带回 6 个布尔量 |
| CDlgKindAlignSetting_Offset::OnCbnSelchangeComboAlignerOffsetIndex | 282-327 | 切换“其他补偿 6..25”：先把编辑框存回旧下标，再载入新下标并记日志 |
| CDlgKindAlignSetting_Offset::OnCbnSelchangeComboAlignerOffsetCoordType | 329-371 | 切换补偿坐标类型；决定“产品尺寸设置”按钮是否可用；记日志 |
| CDlgKindAlignSetting_Offset::PreTranslateMessage | 373-380 | 屏蔽 Alt+F4、Esc、Enter |
| CDlgKindAlignSetting_Offset::OnInitDialog | 383-399 | 取平台号，依次调 InitDlgItem、语言、UpdateDlgData(FALSE) |
| CDlgKindAlignSetting_Offset::InitDlgItem | 401-462 | 填坐标类型（5 项）、其他补偿下标 6..25、下料补偿下标 1..25，以及备注 |
| CDlgKindAlignSetting_Offset::UpdateDialogLanguage | 464-524 | 加载多语言资源（大段已注释） |
| CDlgKindAlignSetting_Offset::UpdateDlgData | 543-1165 | 双向：TRUE 时界面写入产品，FALSE 时产品回显界面（含 um/mm 换算、产品为空时自动建产品） |
| CDlgKindAlignSetting_Offset::LoadOffsetDirectionPicture | 1168-1212 | 加载补偿方向示意 BMP（平台目录 + 选项中的路径） |
| CDlgKindAlignSetting_Offset::DestroyWindow | 1215-1220 | 释放位图 |
| CDlgKindAlignSetting_Offset::ShowTipSysKeyboard | 1222-1266 | 双击备注标签时弹软键盘修改补偿备注 |
| CDlgKindAlignSetting_Offset::OnLButtonDblClk | 1268-1280 | 选项允许显示且允许修改备注时，转给 ShowTipSysKeyboard |
| CDlgKindAlignSetting_Offset::OnCbnSelchangeComboAlignerBenchOffsetIndex | 1283-1309 | 切换下料补偿 1..25（逻辑同其他补偿） |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXBaseOffset, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYBaseOffset, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDBaseOffset | 1312-1337, 1339-1364, 1366-1391 | 软键盘输入补偿 0（基础补偿）的 X/Y/D，改了就记日志，然后调对应 KillFocus 校验 |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXOffset, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYOffset, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDOffset | 1393-1418, 1420-1445, 1447-1472 | 同上，补偿 1 |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXOffset2, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYOffset2, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDOffset2 | 1475-1500, 1502-1527, 1529-1554 | 同上，补偿 2 |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXOffset3, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYOffset3, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDOffset3 | 1558-1583, 1585-1610, 1612-1637 | 同上，补偿 3 |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXOffset4, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYOffset4, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDOffset4 | 1641-1666, 1668-1693, 1695-1720 | 同上，补偿 4 |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXOffset5, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYOffset5, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDOffset5 | 1725-1750, 1752-1777, 1779-1804 | 同上，补偿 5 |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXOffset6, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYOffset6, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDOffset6 | 1809-1834, 1836-1861, 1863-1888 | 同上，其他补偿（日志里带 下标+6） |
| CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerXBenchOffset, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerYBenchOffset, CDlgKindAlignSetting_Offset::OnSetfocusEditAlignerDBenchOffset | 1891-1916, 1918-1943, 1945-1970 | 同上，下料补偿（日志里带 下标+1） |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXBaseOffset, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYBaseOffset, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDBaseOffset | 1972-1988, 1990-2006, 2008-2024 | 校验：非数字或超过上限就回退旧值，否则格式化为 %.6f |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXOffset, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYOffset, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDOffset | 2027-2043, 2045-2061, 2063-2079 | 同上，补偿 1 |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXOffset2, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYOffset2, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDOffset2 | 2083-2099, 2101-2117, 2119-2135 | 同上，补偿 2 |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXOffset3, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYOffset3, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDOffset3 | 2138-2154, 2156-2172, 2174-2190 | 同上，补偿 3 |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXOffset4, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYOffset4, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDOffset4 | 2194-2210, 2212-2228, 2230-2246 | 同上，补偿 4 |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXOffset5, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYOffset5, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDOffset5 | 2250-2266, 2268-2284, 2286-2302 | 同上，补偿 5 |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXOffset6, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYOffset6, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDOffset6 | 2306-2329, 2331-2354, 2356-2379 | 校验并立即写回 m_saAlignerOffset?[当前下标] |
| CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerXBenchOffset, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerYBenchOffset, CDlgKindAlignSetting_Offset::OnKillfocusEditAlignerDBenchOffset | 2383-2406, 2408-2431, 2433-2456 | 校验并立即写回 m_saAlignerBenchOffset?[当前下标] |
| CDlgKindAlignSetting_Offset::IsStringNumerical | 2479-2501 | 判断字符串：非空，只含 0-9 和 '.'，首字符可为 +/- |
| CDlgKindAlignSetting_Offset::IsStringOverMaxX | 2503-2517 | 判断 \|v\| > optionInfo.m_dOffsetMaxX |
| CDlgKindAlignSetting_Offset::IsStringOverMaxY | 2518-2532 | 同上，Y |
| CDlgKindAlignSetting_Offset::IsStringOverMaxD | 2533-2547 | 同上，D |
| CDlgKindAlignSetting_Offset::OnEnSetfocusEditAlignerTargetXOffset, CDlgKindAlignSetting_Offset::OnEnKillfocusEditAlignerTargetXOffset | 2549-2575, 2578-2595 | “使用目标补偿多次对位”的 X：软键盘输入，再按 MaxX 校验 |
| CDlgKindAlignSetting_Offset::OnEnSetfocusEditAlignerTargetYOffset, CDlgKindAlignSetting_Offset::OnEnKillfocusEditAlignerTargetYOffset | 2598-2624, 2627-2644 | 同上，Y |
| CDlgKindAlignSetting_Offset::GetDlgTempData | 2646-2805 | 界面值写入临时产品，**只写一部分字段**（见“三条保存路径”） |
| CDlgKindAlignSetting_Offset::SavePrevProduct | 2807-3033 | 界面值写回“前一个”产品（m_nPrevPlatformIdx/m_nPrevProductIdx），字段最全 |
| CDlgKindAlignSetting_Offset::IsProductChanged | 3035-3367 | 逐字段比较界面与产品，判断是否有改动 |
| CDlgKindAlignSetting_Offset::OnBnClickedBtnTarFixOffset | 3370-3415 | 打开“目标固定补偿”子对话框，25 组 XYD 加使能和类型，带入带回 |
| CDlgKindAlignSetting_Offset::UpdateDlgItem | 3417-3456 | 刷新 6 个备注标签 |
| CDlgKindAlignSetting_Offset::MoveDlgItem | 3458-3513 | 按坐标类型和选项决定“产品尺寸”“实时补偿”按钮是否可用，并刷新备注 |
| CDlgKindAlignSetting_Offset::OnPlatformChange | 3515-3539 | 平台分离时才显示“目标固定补偿”按钮；重载数据，同步前/当前下标 |
| CDlgKindAlignSetting_Offset::UpdateDlgByAuthorize | 3541-3589 | 读权限树 eProductAuthorize_Offset，得到 m_bShowOffset/m_bEnableOffset |
| CDlgKindAlignSetting_Offset::SetGroupBoxStatus | 3591-3653 | 组框内（左上或右下角落在组框矩形内）的控件统一显隐和启停 |
| CDlgKindAlignSetting_Offset::OnBnClickedButtonOnlineOffset | 3655-3725 | 打开实时补偿；确定后可选把计算出的补偿累加到基础补偿，或清零基础补偿 |

### DlgOffsetCalculate.h / .cpp（CDlgOffsetCalculate，对角对位补偿计算设置，36 个函数）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgOffsetCalculate::EnableSysKeyboard, CDlgOffsetCalculate::SetSysPlatformInfo, CDlgOffsetCalculate::SetPlatformOptionInfo | .h:23, 28, 31 | 内联注入 |
| CDlgOffsetCalculate::CDlgOffsetCalculate | 16-38 | 缺省值：字符串 "0.0"，数值 0，m_nRadioPosMode=0 |
| CDlgOffsetCalculate::~CDlgOffsetCalculate | 40-42 | 空 |
| CDlgOffsetCalculate::DoDataExchange | 44-65 | 两组 Radio：拍照位置模式、对象/目标虚拟模式，加 L/W/F 编辑框 |
| CDlgOffsetCalculate::OnInitDialog | 105-175 | 按平台选项“目标对象位置虚拟”切换显示；L/W 格式化为 %.3f、F 为 %.4f |
| CDlgOffsetCalculate::ShowImage | 178-197 | 按位置模式显示示意图 0 或 1 |
| CDlgOffsetCalculate::OnBnClickedRadioPosMode1, CDlgOffsetCalculate::OnBnClickedRadioPosMode2 | 200-208, 211-219 | 位置模式置 0 或 1，记日志 |
| CDlgOffsetCalculate::OnBnClickedButtonOffsetCalculate | 222-249 | 算角度补偿初值并显示（按钮已隐藏） |
| CDlgOffsetCalculate::OnBnClickedOk | 252-301 | 校验后保存退出；非虚拟模式下尺寸必须能算出角度 |
| CDlgOffsetCalculate::OnBnClickedCheckXyEnable | 304-311 | 翻转平移设置使能，F1/F2 跟着启停 |
| CDlgOffsetCalculate::OnEnSetfocusEditL1, CDlgOffsetCalculate::OnEnSetfocusEditW1, CDlgOffsetCalculate::OnEnSetfocusEditL2, CDlgOffsetCalculate::OnEnSetfocusEditW2, CDlgOffsetCalculate::OnEnSetfocusEditF1, CDlgOffsetCalculate::OnEnSetfocusEditF2 | 314-340, 343-368, 371-396, 399-424, 427-452, 455-480 | 软键盘输入，记日志，然后调 KillFocus 校验 |
| CDlgOffsetCalculate::UpdateDialogLanguage | 483-486 | 加载语言资源 |
| CDlgOffsetCalculate::OnBnClickedCancel | 489-496 | 记日志后取消 |
| CDlgOffsetCalculate::OnEnChangeEditAngleResult | 499-527 | 结果框内容一变就弹软键盘（缺陷） |
| CDlgOffsetCalculate::IsStringPositiveNumerical | 529-551 | 只允许数字、'.'，首字符可为 '+' |
| CDlgOffsetCalculate::OnEnKillfocusEditL1, CDlgOffsetCalculate::OnEnKillfocusEditW1, CDlgOffsetCalculate::OnEnKillfocusEditL2, CDlgOffsetCalculate::OnEnKillfocusEditW2, CDlgOffsetCalculate::OnEnKillfocusEditF1, CDlgOffsetCalculate::OnEnKillfocusEditF2 | 554-570, 573-589, 592-608, 611-627, 630-646, 649-665 | 校验并格式化为 %.3f；F2 有缺陷，见疑点 |
| CDlgOffsetCalculate::OnBnClickedCheckObjectPositionVitualMode, CDlgOffsetCalculate::OnBnClickedCheckTargetPositionVitualMode | 667-675, 678-686 | 翻转对象/目标位置虚拟使能 |
| CDlgOffsetCalculate::OnBnClickedRadioObject12positionVirtual, CDlgOffsetCalculate::OnBnClickedRadioObject34positionVirtual, CDlgOffsetCalculate::OnBnClickedRadioObject13positionVirtual, CDlgOffsetCalculate::OnBnClickedRadioObject24positionVirtual | 689-696, 699-706, 709-716, 719-726 | 对象虚拟模式依次置 1/0/3/2 |
| CDlgOffsetCalculate::OnBnClickedRadioTarget56positionVirtual, CDlgOffsetCalculate::OnBnClickedRadioTarget78positionVirtual, CDlgOffsetCalculate::OnBnClickedRadioTarget57positionVirtual, CDlgOffsetCalculate::OnBnClickedRadioTarget68positionVirtual | 729-736, 739-746, 749-756, 759-766 | 目标虚拟模式依次置 1/0/3/2 |

### DlgOnlineOffset.h / .cpp（CDlgOnlineOffset，在线实时补偿设置，6 个函数 + 内联）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgOnlineOffset::EnableSysKeyboard, CDlgOnlineOffset::SetSysInfoStringsRef, CDlgOnlineOffset::SetSysPlatformInfo, CDlgOnlineOffset::SetPlatformOptionInfo | .h:20, 24, 27, 30 | 内联注入 |
| CDlgOnlineOffset::CDlgOnlineOffset | 13-20 | 两个子页指针置空 |
| CDlgOnlineOffset::~CDlgOnlineOffset | 22-37 | delete 4v4 和 5v5 子页 |
| CDlgOnlineOffset::DoDataExchange | 39-44 | Tab 控件，加“启用实时补偿”复选框 |
| CDlgOnlineOffset::OnInitDialog | 55-99 | 按“分离/位置数”在 Tab 中创建 4v4 页或 5v5 页 |
| CDlgOnlineOffset::OnBnClickedOk | 102-112 | 只回收 5v5 页的数据（UpdateDlgData(TRUE) 后 CheckValueValid） |
| CDlgOnlineOffset::IsStringPositiveNumerical | 114-147 | 数值字符串校验；NoUsed=TRUE 时首字符只允许 '+' |

### DlgPatternCenterSet.h / .cpp（CDlgPatternCenterSet，“标记点设置”，31 个函数 + 内联）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgPatternCenterSet::EnableSysKeyboard, CDlgPatternCenterSet::SetSysInfoStringsRef | .h:103-104 | 内联 |
| CDlgPatternCenterSet::CDlgPatternCenterSet（单点版） | 23-57 | 传入模板图和一个标记点 |
| CDlgPatternCenterSet::CDlgPatternCenterSet（多点版） | 59-105 | 传入模板图、ROI 内标记点数组、训练全图和训练矩形；算全图坐标 = ROI 坐标 + rcTrain.UL |
| CDlgPatternCenterSet::InitDlgItem | 107-265 | 状态栏、显示控件、十字线（1000×1000）、选点区域组合框；缺省步长 1 |
| CDlgPatternCenterSet::UpdateStatusBar | 266-271 | 状态栏图标和文字 |
| CDlgPatternCenterSet::GetPatternCenter（单点） | 272-284 | 返回 ROI 相对坐标（全图模式下减去 UL） |
| CDlgPatternCenterSet::GetPatternCenter（多点） | 286-305 | 同上，按向量返回（会原地改 m_vecMarkXY） |
| CDlgPatternCenterSet::UpdateRadioButtonShow | 307-363 | 按标记点数（1~4）显示序号单选框和“全部显示” |
| CDlgPatternCenterSet::CheckMoveStepValid | 365-408 | 步长：非空、只含数字和 '.'、最多一个 '.' |
| CDlgPatternCenterSet::UpdateDialogLanguage | 410-472 | 语言资源 |
| CDlgPatternCenterSet::DoDataExchange | 474-492 | 步长、移动方式（0 连续 / 1 单步）、选点区域、序号 |
| CDlgPatternCenterSet::OnInitDialog | 519-529 | 先语言，再 InitDlgItem |
| CDlgPatternCenterSet::OnBtnUp, CDlgPatternCenterSet::OnBtnDown, CDlgPatternCenterSet::OnBtnLeft, CDlgPatternCenterSet::OnBtnRight | 610-646, 648-683, 685-723, 725-763 | 按钮单击：十字线按步长移动 1 次（上 y−s、下 y+s、左 x−s、右 x+s），同步两套坐标，记日志 |
| CDlgPatternCenterSet::OnUp, CDlgPatternCenterSet::OnDown, CDlgPatternCenterSet::OnLeft, CDlgPatternCenterSet::OnRight | 765-798, 800-833, 835-870, 872-906 | 定时器调用的连续移动版（不记日志） |
| CDlgPatternCenterSet::OnGuiDisplayDrapStop | 908-1017 | 拖动结束：取被选十字线的中心，同步 ROI 和全图两套坐标，并启动 200 ms 定时器恢复提示 |
| CDlgPatternCenterSet::OnGuiDisplayDrapStart | 1019-1030 | 拖动开始时关闭提示文字 |
| CDlgPatternCenterSet::OnSetfocusEditStepLength | 1032-1051 | 软键盘输入步长 |
| CDlgPatternCenterSet::DestroyWindow | 1053-1091 | 释放状态栏、图标、十字线和文字 |
| CDlgPatternCenterSet::OnTimer | 1093-1134 | 定时器 1~4 对应连续上/下/左/右，定时器 5 恢复提示 |
| CDlgPatternCenterSet::PreTranslateMessage | 1136-1193 | 连续模式下按下方向按钮开 25 ms 定时器，松开关掉 |
| CDlgPatternCenterSet::OnBnClickedOk, CDlgPatternCenterSet::OnBnClickedCancel | 1196-1203, 1206-1214 | 确定/取消并记日志 |
| CDlgPatternCenterSet::OnCbnSelchangeComboMarkTypeSel | 1217-1302 | 在 ROI 和全图之间切换显示图像和十字线坐标 |
| CDlgPatternCenterSet::OnBnClickedRadioIndex1 | 1304-1345 | 切换当前操作的标记点（只处理序号 0 和 1） |
| CDlgPatternCenterSet::OnBnClickedBtnShowAll | 1348-1358 | 全部十字线可见，线型按序号区分 |
| CDlgPatternCenterSet::MarkPosUpdate | 1360-1381 | ROI 坐标和全图坐标同时加 (dx,dy) |

### DlgProductOffsetSetting.h / .cpp（CDlgProductOffsetSetting，“补偿方向设置”，13 个函数 + 内联）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgProductOffsetSetting::EnableSysKeyboard, CDlgProductOffsetSetting::SetSysInfoStringsRef | .h:27, 31 | 内联 |
| CDlgProductOffsetSetting::CDlgProductOffsetSetting | 14-35 | 6 个布尔量缺省 FALSE（*Old 系列未初始化） |
| CDlgProductOffsetSetting::~CDlgProductOffsetSetting | 37-39 | 空 |
| CDlgProductOffsetSetting::DoDataExchange | 41-57 | 6 个复选框 |
| CDlgProductOffsetSetting::OnInitDialog | 81-118 | 记日志并加载语言（组合框版已注释） |
| CDlgProductOffsetSetting::UpdateDialogLanguage | 120-123 | 语言资源 |
| CDlgProductOffsetSetting::OnBnClickedCancel, CDlgProductOffsetSetting::OnBnClickedOk | 175-182, 185-194 | 记日志后退出 |
| CDlgProductOffsetSetting::OnBnClickedCheckProductOffsetXDirection, CDlgProductOffsetSetting::OnBnClickedCheckProductOffsetYDirection, CDlgProductOffsetSetting::OnBnClickedCheckProductOffsetDDirection | 197-209, 212-224, 227-239 | X/Y/θ 取反勾选变化时记日志 |
| CDlgProductOffsetSetting::OnBnClickedCheckProductOffsetXSetting, CDlgProductOffsetSetting::OnBnClickedCheckProductOffsetYSetting, CDlgProductOffsetSetting::OnBnClickedCheckProductOffsetDSetting | 242-254, 257-269, 272-284 | “X 与 Y 对调”以及隐藏的 Y/D 设置，变化时记日志 |

### DlgSysKind.h / .cpp（CDlgSysKind，产品管理主框，32 个函数 + 宏）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 MaxPlatformNum | .h:35 | 6，工位按钮数 |
| CDlgSysKind::EnableSysKeyboard, CDlgSysKind::SetSysInfoStringsRef | .h:99-100 | 内联 |
| CDlgSysKind::CDlgSysKind | 14-87 | 收集各平台的 TotalProduct/TotalCalib 指针；初始工位 = 主界面显示工位−1，并做钳位 |
| CDlgSysKind::~CDlgSysKind | 89-150 | 释放 10 个布局对象 |
| CDlgSysKind::DoDataExchange | 152-177 | 按钮绑定；功能 Radio m_nRadioKind、工位 Radio m_nPlatformIndex |
| CDlgSysKind::OnInitDialog | 212-238 | 初始化、语言、Radio 显隐、布局；按需替换工位自定义名称 |
| CDlgSysKind::InitDlgItem | 379-620 | 权限表、工位按钮显隐、按钮配色；创建“产品浏览”和“标定设置”两页 |
| CDlgSysKind::InitBtnLayout | 622-649 | 功能按钮布局（死代码，调用处已注释） |
| CDlgSysKind::InitKindLayout | 653-796 | 顶部功能按钮、右侧工位按钮和确定/取消、各子页布局 |
| CDlgSysKind::MoveDlgItem | 799-904 | 旧的手工摆位（未被调用） |
| CDlgSysKind::OnBnClickedRadioKind | 906-1049 | 切换 8 个功能页：隐藏旧页，按需创建并刷新新页 |
| CDlgSysKind::OnPlatformChange | 1051-1183 | 切换工位：刷新权限和显隐；当前页被隐藏就退回第 0 页；通知各子页 |
| CDlgSysKind::DestroyWindow | 1185-1240 | delete 各子页 |
| CDlgSysKind::OnSize | 1242-1274 | 布局 OnSize |
| CDlgSysKind::OnCancel | 1276-1354 | 有改动则询问是否保存：是→OnMyOK；否→从磁盘重载模板并回滚产品/标定 |
| CDlgSysKind::OnOK | 1356-1379 | View->OnMyOK() 成功后关闭 |
| CDlgSysKind::PreTranslateMessage | 1381-1389 | 屏蔽 Alt+F4、Esc、Enter |
| CDlgSysKind::UpdateDialogLanguage | 1391-1394 | 语言资源 |
| CDlgSysKind::CheckDlgAlignSettingIsCreated, CDlgSysKind::CheckDlgAlignTargetIsCreated, CDlgSysKind::CheckDlgAlignObjectIsCreated, CDlgSysKind::CheckDlgAlignVirtualObjectIsCreated, CDlgSysKind::CheckDlgAlignCalibTargetIsCreated, CDlgSysKind::CheckDlgAlignInspectIsCreated | 1396-1418, 1420-1440, 1442-1463, 1465-1486, 1488-1508, 1510-1530 | 懒创建子页并挂布局 |
| CDlgSysKind::CheckAllDlgIsCreated | 1532-1540 | 一次创建全部子页 |
| （注释掉的 InitSearchToolChanged 等） | 1541-1721 | 死代码 |
| CDlgSysKind::LoadSearchTool | 1723-1827 | 每个位置开一个线程，从磁盘重载定位工具，只替换带“已修改”标志的工具 |
| CDlgSysKind::LoadSearchToolInfo | 1829-1840 | 委托给 View 重载，失败时弹窗提示 |
| CDlgSysKind::GetOptionText | 1843-1852 | 8 个功能页名称 |
| CDlgSysKind::CopyPatternToPosFunc | 1854-2284 | 模板拷贝核心：源（位置、候选、类型）→ 勾选的目标位置（候选、类型） |
| CDlgSysKind::ExeCopyPatternFunc | 2286-2381 | 按目标类型选对应页的显示控件数组，再调拷贝 |
| CDlgSysKind::GetModelTypeName | 2383-2426 | 模板类型名称 |
| CDlgSysKind::OnDisplaychange | 2428-2433 | 显示器分辨率变化时重算视图矩形 |
| CDlgSysKind::UpdateDataBtn | 2435-2466 | 按平台类型启停关联/虚拟按钮（死代码） |
| CDlgSysKind::UpDateRadioShow | 2468-2513 | 按权限和平台类型显隐 5 个模板页按钮并计数 |

### DlgSysKindAlignCalibTarget.h / .cpp（CDlgSysKindAlignCalibTarget，关联模板页，43 个函数）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgSysKindAlignCalibTarget::EnableSysKeyboard, CDlgSysKindAlignCalibTarget::SetSysInfoStringsRef | .h:68-69 | 内联 |
| CDlgSysKindAlignCalibTarget::CDlgSysKindAlignCalibTarget | 23-53 | 缺省值，忽略点百分比缺省 5 |
| CDlgSysKindAlignCalibTarget::~CDlgSysKindAlignCalibTarget | 55-58 | 调 DestroyWindow |
| CDlgSysKindAlignCalibTarget::DoDataExchange | 60-95 | 关联开关 Radio、类型组合框、候选 Radio、忽略点复选框和百分比 |
| CDlgSysKindAlignCalibTarget::OnInitDialog | 139-161 | 初始化、布局、载入数据 |
| CDlgSysKindAlignCalibTarget::InitDlgItem | 165-282 | 关联类型 5 项或 7 项；10×5 个显示控件和右键菜单 |
| CDlgSysKindAlignCalibTarget::MoveDlgItem | 284-379 | 只在“目标对象相机分离”平台显示；每个位置显示 5 个候选 |
| CDlgSysKindAlignCalibTarget::UpdateDlgData | 381-503 | 双向同步 4 个参数；载入关联模板图 |
| CDlgSysKindAlignCalibTarget::GetDlgTempData | 507-516 | 4 个参数写入临时产品 |
| CDlgSysKindAlignCalibTarget::UpdateDialogLanguage | 518-521 | 语言 |
| CDlgSysKindAlignCalibTarget::IsProductChanged | 523-558 | 模板改过或参数不同就算改动（有副作用：SetCurProductIndex） |
| CDlgSysKindAlignCalibTarget::IsSearchToolSelected | 560-580 | 按配置判断该类定位工具是否启用，未启用就不显示图 |
| CDlgSysKindAlignCalibTarget::SavePrevProduct | 582-605 | 写回前一个产品 |
| CDlgSysKindAlignCalibTarget::OnGuiDisplayMenuCustom1 | 619-701 | 右键“清空定位工具” |
| CDlgSysKindAlignCalibTarget::OnGuiDisplayMenuCustom2 | 703-764 | 右键“拷贝定位工具到…” |
| CDlgSysKindAlignCalibTarget::OnGuiDisplayMenuCustom3 | 766-922 | 右键“获取模板库定位工具” |
| CDlgSysKindAlignCalibTarget::OnGuiDisplayDblClk | 924-1086 | 双击打开 CDlgSearch 训练关联模板 |
| CDlgSysKindAlignCalibTarget::OnPlatformChange | 1088-1108 | 重排、重载、按权限启停 |
| CDlgSysKindAlignCalibTarget::DestroyWindow | 1111-1133 | 释放显示控件和布局 |
| CDlgSysKindAlignCalibTarget::OnSize | 1136-1149 | 布局 |
| CDlgSysKindAlignCalibTarget::CopyObjectToCalib | 1151-1193 | 把**关联模板**（位置 i、候选 0）复制成标定模板 |
| CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib0, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib1, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib2, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib3, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib4, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib5, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib6, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib7, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib8, CDlgSysKindAlignCalibTarget::OnBnClickedBtnCopyObjectToCalib9 | 1195-1269 | 位置 0..9 的“复制到标定” |
| CDlgSysKindAlignCalibTarget::PreTranslateMessage | 1273-1281 | 屏蔽按键 |
| CDlgSysKindAlignCalibTarget::OnBnClickedRadioCalibTargetMarkChange | 1284-1300 | 关联开/关；按开关启停控件 |
| CDlgSysKindAlignCalibTarget::OnBnClickedRadioObjectcSearchModeChange, CDlgSysKindAlignCalibTarget::OnBnClickedRadioObjectcSearchSyncChange | 1303-1318, 1321-1336 | 只记日志（值从不保存） |
| CDlgSysKindAlignCalibTarget::OnCbnSelchangeComboCalibTargetMarkPatternMode | 1339-1377 | 类型为二维码（4）时才显示二维码参数区 |
| CDlgSysKindAlignCalibTarget::OnBnClickedBtnDmcodeParamSetting | 1443-1498 | 先切换到二维码曝光，再打开二维码搜索参数对话框，最后恢复曝光 |
| CDlgSysKindAlignCalibTarget::OnBnClickedChkEnableOutline | 1501-1517 | 忽略点使能，百分比控件跟着启停 |
| CDlgSysKindAlignCalibTarget::OnEnSetfocusEditOutlinePercent, CDlgSysKindAlignCalibTarget::OnEnKillfocusEditOutlinePercent | 1520-1546, 1549-1558 | 输入忽略点百分比（钳位条件永远为假） |
| CDlgSysKindAlignCalibTarget::EnableWindowByAuthorizeset | 1560-1602 | 启用 = 权限 ∧ 平台分离 ∧ 关联开（百分比还要 ∧ 忽略点开） |
| CDlgSysKindAlignCalibTarget::EnableWindowByCalibTargetSearchMode | 1604-1652 | 关联关时禁用整页 |
| CDlgSysKindAlignCalibTarget::UpdateCTViewLayout | 1654-1792 | 构建布局 |
| CDlgSysKindAlignCalibTarget::UpdateAlignControl | 1794-1822 | 校正二维码参数组框位置 |

### DlgSysKindAlignInspect.h / .cpp（CDlgSysKindAlignInspect，检测模板页，26 个函数）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgSysKindAlignInspect::EnableSysKeyboard, CDlgSysKindAlignInspect::SetSysInfoStringsRef | .h:40-41 | 内联 |
| CDlgSysKindAlignInspect::CDlgSysKindAlignInspect | 21-42 | 缺省值 |
| CDlgSysKindAlignInspect::~CDlgSysKindAlignInspect | 44-47 | DestroyWindow |
| CDlgSysKindAlignInspect::DoDataExchange | 49-73 | 候选搜索、成对搜索、候选 1..4 有效 |
| CDlgSysKindAlignInspect::UpdateDialogLanguage | 94-148 | 语言 |
| CDlgSysKindAlignInspect::InitDlgItem | 150-259 | 10×5 个显示控件和右键菜单 |
| CDlgSysKindAlignInspect::MoveDlgItem | 261-330 | 显示条件 = 权限 ∧ 选项 m_bShowInspectTemplate，按位置数显隐 |
| CDlgSysKindAlignInspect::UpdateDlgData | 332-435 | 双向同步 6 个参数，载入检测模板图 |
| CDlgSysKindAlignInspect::SavePrevProduct | 438-465 | 写回前一个产品 |
| CDlgSysKindAlignInspect::OnPlatformChange | 467-487 | 重排、重载 |
| CDlgSysKindAlignInspect::OnSize | 494-509 | 布局 |
| CDlgSysKindAlignInspect::OnInitDialog | 511-535 | 初始化 |
| CDlgSysKindAlignInspect::OnGuiDisplayDblClk | 537-695 | 双击训练检测模板 |
| CDlgSysKindAlignInspect::OnGuiDisplayMenuCustom1, CDlgSysKindAlignInspect::OnGuiDisplayMenuCustom2, CDlgSysKindAlignInspect::OnGuiDisplayMenuCustom3 | 697-781, 783-848, 850-1004 | 右键：清空 / 拷贝到 / 从模板库获取 |
| CDlgSysKindAlignInspect::IsProductChanged | 1006-1060 | 改动判断（有 SetCurProductIndex 副作用） |
| CDlgSysKindAlignInspect::IsSearchToolSelected | 1062-1101 | 同关联页 |
| CDlgSysKindAlignInspect::DestroyWindow | 1103-1125 | 释放 |
| CDlgSysKindAlignInspect::OnBnClickedRadioInspectSearchMode0 | 1127-1142 | 空（检测开关已废弃） |
| CDlgSysKindAlignInspect::OnBnClickedRadioInspectcSearchMode1, CDlgSysKindAlignInspect::OnBnClickedRadioInspectcSearchSync0 | 1144-1159, 1161-1174 | 记日志 |
| CDlgSysKindAlignInspect::GetDlgTempData | 1176-1188 | 写入临时产品 |
| CDlgSysKindAlignInspect::ShowAndEnableControl | 1237-1273 | 左侧参数区显隐和启停 |
| CDlgSysKindAlignInspect::EnableWindowByAuthorizeset | 1275-1297 | 整页按权限启停 |
| CDlgSysKindAlignInspect::UpdateInspectViewLayout, CDlgSysKindAlignInspect::UpdateAlignControl | 1299-1426, 1428-1449 | 布局，“有效”复选框夹在候选标签之间 |

### DlgSysKindAlignObject.h / .cpp（CDlgSysKindAlignObject，对象模板页，43 个函数）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgSysKindAlignObject::EnableSysKeyboard, CDlgSysKindAlignObject::SetSysInfoStringsRef | .h:74-75 | 内联 |
| CDlgSysKindAlignObject::CDlgSysKindAlignObject | 22-51 | 缺省值 |
| CDlgSysKindAlignObject::~CDlgSysKindAlignObject | 53-56 | DestroyWindow |
| CDlgSysKindAlignObject::DoDataExchange | 58-92 | 候选、成对、候选 1..4 有效、多标记点模式 |
| CDlgSysKindAlignObject::OnInitDialog | 127-146 | 初始化 |
| CDlgSysKindAlignObject::InitDlgItem | 149-247 | 显示控件、多标记点组合框（3 项）、按位置数显隐 |
| CDlgSysKindAlignObject::MoveDlgItem | 249-267 | 调 UpdateDisplayShow |
| CDlgSysKindAlignObject::UpdateDlgData | 270-425 | 双向同步 7 个参数，载入对象模板图 |
| CDlgSysKindAlignObject::GetDlgTempData | 429-471 | 写入临时产品 |
| CDlgSysKindAlignObject::UpdateDialogLanguage | 474-477 | 语言 |
| CDlgSysKindAlignObject::IsProductChanged | 480-595 | 改动判断（含 product.GetObjectSearchToolChanged()） |
| CDlgSysKindAlignObject::IsSearchToolSelected | 597-636 | 同上 |
| CDlgSysKindAlignObject::SavePrevProduct | 640-695 | 写回前一个产品 |
| CDlgSysKindAlignObject::OnGuiDisplayMenuCustom1, CDlgSysKindAlignObject::OnGuiDisplayMenuCustom2, CDlgSysKindAlignObject::OnGuiDisplayMenuCustom3 | 711-799, 801-865, 868-1023 | 右键：清空 / 拷贝到 / 从模板库获取 |
| CDlgSysKindAlignObject::OnGuiDisplayDblClk | 1026-1191 | 双击训练对象模板 |
| CDlgSysKindAlignObject::OnPlatformChange | 1193-1217 | 重排、重载 |
| CDlgSysKindAlignObject::DestroyWindow, CDlgSysKindAlignObject::OnSize | 1220-1242, 1245-1260 | 释放 / 布局 |
| CDlgSysKindAlignObject::CopyObjectToCalib | 1262-1309 | 对象模板（位置 i、候选 0）复制为标定模板 |
| CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib0, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib1, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib2, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib3, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib4, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib5, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib6, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib7, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib8, CDlgSysKindAlignObject::OnBnClickedBtnCopyObjectToCalib9 | 1311-1385 | 位置 0..9 的“复制到标定” |
| CDlgSysKindAlignObject::PreTranslateMessage | 1388-1396 | 屏蔽按键 |
| CDlgSysKindAlignObject::OnBnClickedRadioObjectcSearchMode0, CDlgSysKindAlignObject::OnBnClickedRadioObjectcSearchSync0 | 1399-1412, 1416-1429 | 记日志 |
| CDlgSysKindAlignObject::OnBnClickedCheckAlignerObjectcOffsetEnable1, CDlgSysKindAlignObject::OnBnClickedCheckAlignerObjectcOffsetEnable2, CDlgSysKindAlignObject::OnBnClickedCheckAlignerObjectcOffsetEnable3, CDlgSysKindAlignObject::OnBnClickedCheckAlignerObjectcOffsetEnable4 | 1431-1444, 1447-1460, 1463-1476, 1479-1492 | 记日志 |
| CDlgSysKindAlignObject::EnableWindowByAuthorizeset | 1494-1512 | 按权限启停；多标记点控件还要看选项 m_bEnableMultiMarkMode |
| CDlgSysKindAlignObject::AdjustDisplayShow | 1514-1575 | 前 nPosNum 列可见 |
| CDlgSysKindAlignObject::UpdateDisplayShow | 1577-1588 | 多标记点模式 1/2 时只显示第 1 列 |
| CDlgSysKindAlignObject::OnCbnSelchangeComboObjectMultiMark | 1590-1595 | 立即刷新显示 |
| CDlgSysKindAlignObject::UpdateObjectViewLayout, CDlgSysKindAlignObject::UpdateAlignControl | 1597-1735, 1738-1768 | 布局 |

### DlgSysKindAlignSetting.h（CDlgSysKindAlignSetting，未编译的旧版）
| 项 | 行 | 说明 |
|---|---|---|
| class CDlgSysKindAlignSetting 声明 | 11-513 | 旧版单页“产品设置”，已被 CDlgSysKindAlignSettingEx（分 Tab）取代 |
| CDlgSysKindAlignSetting::EnableSysKeyboard, CDlgSysKindAlignSetting::SetSysInfoStringsRef | 142-143 | 内联 |
| 字段清单 | 19-53, 166-508 | 对角补偿、虚拟位置、补偿方向；2v2/3v3/4v4 类型、圆心位置、移动类型、坐标类型、XYD 精度、最大次数；补偿 0~6、下料补偿、搜索延时；目标补偿、角度垂直、4v4 权重、目标固定补偿；发给 PLC 的 XYD 反置（330-332）、发送目标补偿；产品扩展序号、检查距离/角度阈值；PCB、焊接、八字、折弯参数（450-507） |

## 工作原理

### 1. 产品管理主框 CDlgSysKind
- **8 个功能页**（`m_nRadioKind`，DlgSysKind.cpp:916、1845）：0 产品浏览（View）、1 标定设置、2 产品设置（AlignSettingEx，“补偿页”是它的一个 Tab）、3 目标模板、4 对象模板、5 虚拟对象模板、6 关联模板、7 检测模板。切页时先 `ShowWindow(SW_HIDE)` 旧页，再按需懒创建新页（CheckDlg*IsCreated），平台变了就调子页的 OnPlatformChange（:930-1046）。切到标定页时，如果对象/虚拟/关联页做过“复制到标定”，就刷新标定页的模板图（:946-962）。
- **6 个工位按钮**（MaxPlatformNum=6）。初始工位 = 主界面显示工位 − 1，<0 时取 0；该工位产品数 <1 时也取 0（:51-59）。`OnInitDialog→InitDlgItem` 末尾调了 OnPlatformChange，但因为下标没变，在 :1055 就提前返回，所以子页一律**懒创建**。
- **页按钮显隐**（UpDateRadioShow :2468-2513；OnPlatformChange :1062-1105）：
  - 5 个模板页的显示/启用来自权限树 `eProductAuthorize_{Target,Object,VirtualObject,CalibTarget,Inspect}TemplateSet`。
  - 虚拟对象页还要求：(不分离 ∧ 位置数=2) ∨ (分离 ∧ 位置数=4)，并且选项 `m_bShowVirtualObjectTemplate` 为真。
  - 关联页要求平台 `m_bTargetObjectCamSeparate`。检测页要求选项 `m_bShowInspectTemplate`。
  - 切换工位后，若当前页（≥3）的按钮已不可见，强制退回第 0 页。
- **确定/取消**：OnOK 走 `View->OnMyOK()`（真正落盘，在其他分片）（:1356-1379）。OnCancel 时，若 View 或标定页有改动就问“是否保存”：是→OnMyOK；否→`LoadSearchToolInfo()` 从磁盘重载模板，再调 `View/CalibSetting->CancelProductChange()`；没改动→`View->OnMyCancel()`（:1276-1354）。
- **LoadSearchTool**（:1723-1827）：子目录名按模式区分——TargetModels、VirtualObjectModels、ObjectModels、CalibTargetModels、InspectModels、CalibModels。每个位置开一个线程跑 `vcBaseVisionAlign::InitSearchToolRepositoryThread`，`WaitForMultipleObjects` 全部等待，超时 `INITSEARCHTOOLTHREAD_WAITINGTIME`=300000 ms（vsBaseVisionAlign.h:116）。只有 `vvbSearchToolChanged[j][i]` 为真的工具，才 delete 旧的、换成线程载入的新的。超时返回 false。
- **模板拷贝 CopyPatternToPosFunc**（:1854-2284），状态逻辑如下：
  1. 校验平台和产品下标。按源类型取源工具（标定对象 / 目标 / 对象 / 虚拟 / 关联 / 检测）以及源曝光参数。
  2. 源不为空时：系统内存超阈值→弹窗，返回 FALSE。磁盘超阈值→弹窗，并置 `SetErrCodeCmd(-2)`、`SetErrCodeType(eSysDiskUsedRateWarning)`、`SetErrCodeProc(盘符+提示)`，返回 FALSE。
  3. 对每个勾选的目标位置 k（k<10）：类型、位置、候选三者都和源相同则跳过。
  4. 源为空时：若选项“分步曝光”`m_bEnableSearchShutter` 开、且源和目标都不是标定类型，就把目标的曝光重置成缺省 CameraParamSet/Enable，并置 View 的 `m_bCopyChanged`。然后删除目标工具、清屏；目标本来为空则 `continue`（不置标志、不记日志）。
  5. 源不为空时：曝光规则同上，但复制的是源曝光。然后 `SetRepo*SearchTool(prod,k,cand,src)`，并显示模板图。
  6. 置对应的 `Set*SearchToolChanged(TRUE,k,cand)`，记日志“将位置%d候选%d-%s复制到位置%d候选%d-%s”。返回值为各次 bRet 的或。
- **ExeCopyPatternFunc**（:2286-2381）按目标类型选显示控件数组。目标为标定对象时候选固定为 0，成功后刷新标定页。允许跨类型拷贝（例如对象模板拷到目标模板）。

### 2. 补偿页 CDlgKindAlignSetting_Offset（产品设置 Tab）
**常量**：`ALIGNOFFSETNUM`=25、`ALIGNBENCHOFFSETNUM`=25（vsAlignToolDef.h:22-23）；`PRECISIONXYUNIT`=1000.0、`PRECISIONDUNIT`=1.0、`PRECISIONXYDOTNUM`=2、`PRECISIONDDOTNUM`=4（vsVisionAlignDef.h:44-47）。

**控件 ↔ 字段**（DoDataExchange :90-130，界面文字取自 rc）：
| 界面 | 控件 | 产品字段（AlignerParam） | 单位/范围 |
|---|---|---|---|
| 坐标类型 | COMBO_ALIGNER_OFFSET_COORD_TYPE | AlignerOffsetCoordType：0 Mark 坐标系、1 平台坐标系、2 Mark+平台混合（角度用 Mark，XY 用平台）、3 对角 Mark、4 对角 Mark2（vsAlignToolParam.h:426-433） | 枚举 |
| 补偿0（基础补偿） | EDIT_ALIGNER_{X,Y,D}_BASE_OFFSET | AlignerBaseOffset | mm 或 um / ° |
| 补偿1~5 | EDIT_ALIGNER_{X,Y,D}_OFFSET[2..5] | AlignerOffset[0..4] | 同上 |
| 其他补偿（下拉 6..25） | EDIT_*_OFFSET6 + COMBO_ALIGNER_OFFSET_INDEX | AlignerOffset[5..24]，缓存在 m_saAlignerOffset?（20 项） | 同上 |
| 下料补偿（下拉 1..25） | EDIT_*_BENCH_OFFSET + COMBO_ALIGNER_BENCH_OFFSET_INDEX | AlignerBenchOffset[0..24] | **固定 mm / °**，%.6f |
| 使用目标补偿多次对位 | CHK_SALN_OFFSET、EDIT_ALIGNER_TARGET_{X,Y}_OFFSET | EnableAlnTargetOffset、AlnTargetOffsetX/Y | 固定 mm |
| 发送补偿 PLC | CHECK_ENABLE_SEND_OFFSET | EnableAlnSendTargetOffsetToPLC | 布尔 |
| 目标固定补偿设置 | BTN_TAR_FIX_OFFSET（仅分离平台可见） | EnableAlnTargetFixOffset、TargetOffsetType（0 产品计算 / 1 二维码计算）、AlnTargetFixOffset[0..24] | mm / ° |
| 产品尺寸设置 | BUTTON_OFFSET_CALCULATE | ProductSizeInfo、PositionModeInfo、ProductPositionVirtualInfo | 见 §3 |
| 补偿方向设置 | BUTTON_PRODUCT_OFFSET | ProductOffsetInfo | 见 §4 |
| 实时补偿设置 | BUTTON_ONLINE_OFFSET | OnlineOffset、OnlineOffsetEnable | 见 §5 |
| 补偿备注 | STATIC_TIP1..6（双击编辑） | AlignerOffsetTip[0..24] | 字符串 |

**um 显示模式**（`m_SysOptionConfig.m_bChange2um`）：
- 回显：XY 显示值 = 存储值 × 1000，格式 `%.2f`；D 显示值 = 存储值 × 1，格式 `%.4f`；单位标签分别改成 um 和 °（:907-1065）。mm 模式一律 `%.6f`。
- 保存：XY 存储值 = 显示值 / 1000（:609-720）。
- 下料补偿、目标补偿、目标固定补偿**不参与换算**。
- KillFocus 的格式化固定是 `%.6f`，不受 um 模式影响（:1984 等）。

**输入校验**：IsStringNumerical（:2479-2501）+ `|atof(s)| > optionInfo.m_dOffsetMax{X|Y|D}`（平台选项，:2503-2547）。不通过就把编辑框回退为成员里的旧字符串；通过则成员 = `Format("%.6f", atof(s))`。

**三条保存路径的字段差异**（复刻时要注意哪些字段会被丢掉）：
| 字段 | UpdateDlgData(TRUE) | GetDlgTempData | SavePrevProduct |
|---|---|---|---|
| 坐标类型、基础补偿、补偿 0~24、下料补偿、目标补偿、发送 PLC、目标固定补偿 | ✓ | ✓ | ✓ |
| 补偿备注 | 仅在显示备注时 | ✗ | ✓（总是写） |
| OnlineOffset 参数 | ✓ | ✗ | ✓ |
| OnlineOffsetEnable | **✗** | ✗ | ✓（:2987） |
| 产品尺寸、位置模式、虚拟位置、补偿方向 | ✓ | ✗ | ✓ |

**按钮启用条件**：
- 产品尺寸：坐标类型 ∈ {3,4} 或选项 `m_bEnableTargetAndObjectPositionVirtualMode`，并且有补偿权限（:875-891, :3473-3474）。
- 实时补偿：UpdateDlgData 中要求选项 `m_bEnableOnlineOffset` ∧ 分离 ∧ 位置数 ∈ {4,10}（:896-905）；MoveDlgItem 中只看选项（:3477）。

**实时补偿累加**（:3655-3725）：
- 传入 `m_dCircleWeight = atof(AlignParam 页的 m_strAlignerWeight)`；在 (不分离 ∧ 位置数 2) ∨ (分离 ∧ 位置数 4) 时置 0。
- 确定后若勾了“启用”，弹框“是否将该次手动计算补偿结果累加?”，选是则对每个轴 a∈{X,Y,D}：
  `Base_a ← atof(Base_a字符串) + dRatioOffset_a · dOffset_a`，结果格式化为 `%.6f`。
- 若由“勾选”变为“未勾选”，弹框“是否清除…”，选是则 **Base X/Y/D 全部置 0**。

**补偿方向示意图**：路径 = exe 目录 + `platInfo.m_strPlatformDetailSavePath` + "\" + `optionInfo.m_strOffsetPicturePath`，BMP 按静态控件尺寸缩放（:1168-1212）。
**产品为空时**：UpdateDlgData(FALSE) 会新建一个空产品，并立即 `SaveTotalProductDataInfo(FALSE)` 和 `SaveProductDataInfo(0)` 落盘（:828-843）。
**权限**：`eProductAuthorize_Offset` 控制组框 STATIC_GRP_ALIGN_OFFSET 和 STATIC_OTHER_OFFSET_SET 内全部控件（:3578-3586）。
**日志**：`g_opLogFile.SaveLogText(…,4)`，格式如“修改[补偿值1]的[X]由%s到%s”“修改[其他补偿]由%d到%d”。

**运行时怎么用这些补偿**（交叉引用 vsBaseAlignTool.cpp:29052-29221）：
1. 总补偿 = 当前选中的 `AlignerOffset`（下标在运行时选定，待协议分片核实）+ `AlignerBaseOffset`；下料模式（m_bInnerAlignBench）**只用** BenchOffset，不加基础补偿。
2. D 取反（DDirection）→ X、Y 分别取反 → 若 XSetting 为真则交换 X 和 Y。
3. Mark 坐标系下，角度补偿 dOffsetD 绕产品中心旋转对象点（:29114-29173）。

**XML 持久化键**（vsBaseVisionAlign.cpp:25636-25900 写，:21125-22158 / :56201+ 读）：`ProductOffsetInfo/EnableProductOffset{X,Y,D}{Direction,Setting}`、`AlignOffsetCoordType`、`AlignBaseOffset/{X,Y,D}`、`AlignOffset%d/{X,Y,D,Tip}`（%d=0..24）、`EnableAlnTargetOffset`、`EnableAlnSendTargetOffsetToPLC`、`AlnTargetOffsetX/Y`、`AlignBenchOffset%d/{X,Y,D}`、`EnableAlnTargetFixOffset`、`TargetFixOffsetType`、`AlnTargetFixOffset%d/{X,Y,D}`、`PositionModeInfo`、`ProductSizeInfo/{ObjectL1,ObjectW1,TargetL2,TargetW2,OffsetXYEnable,OffsetF1,OffsetF2}`、`OnlineOffsetInfo/{EnableOnlineOffset,ReverseX/Y/D,CircleWeight,dRatioOffsetX/Y/D,SpcName%d,SpcEnable%d,SpcValue%d,MeasureValue%d,…}`、`ProductPositionVirtualInfo/{Enable{Object,Target}PositionVirtualMode,{Object,Target}PositionVirtualMode}`。

### 3. 对角补偿计算 CDlgOffsetCalculate（“对角对位补偿计算设置”）
- **可见控件**（rc）：对象水平长度 L1、对象垂直长度 W1、目标水平长度 L2、目标垂直长度 W2，单位 mm；拍照位置模式 1/2（`m_nRadioPosMode`=0/1）。F1/F2、平移使能、角度计算按钮和结果框在 rc 中都是 NOT WS_VISIBLE。
- 选项“目标对象位置虚拟”开启时：隐藏位置模式，改为显示虚拟模式（:131-153）。
  - 对象虚拟：0=12 拍照 34 虚拟、1=34 拍照 12 虚拟、2=13 拍照 24 虚拟、3=24 拍照 13 虚拟。
  - 目标虚拟：0=56 拍照 78 虚拟、1=78 拍照 56 虚拟、2=57 拍照 68 虚拟、3=68 拍照 57 虚拟。
  - 以上取值由 rc 中的 Radio 顺序和处理函数共同确认。
- **校验**：L/W/F 必须满足 IsStringPositiveNumerical（不允许负号）。KillFocus 格式化为 `%.3f`，Init 时 F 用 `%.4f`。
- **OK 流程**（:252-301）：
  1. 字符串校验；
  2. 虚拟模式直接保存；
  3. 否则必须 `AngleOffsetCalculate` 成功（要求 L1,W1,L2,W2 > 0 且模式 ∈ {0,1}）；
  4. 若平移使能，还要 `XYOffsetCalculate` 成功。
  - 两个计算结果都**被丢弃**，只存尺寸和模式。真正的补偿在运行时重算（vsBaseAlignTool.cpp:32806-32973，坐标类型 3/4）。
- **公式**（vsAlignBase.cpp:287-350）：
  - 模式 0：对象对角线 P1=(−L1/2, −W1/2)→P2=(L1/2, W1/2)，方向 (L1, W1)；目标同理，方向 (L2, W2)。
  - 模式 1：对象 P1=(L1/2, −W1/2)→P2=(−L1/2, W1/2)，方向 (−L1, W1)；目标方向 (−L2, W2)。
  - Δθ = `sfAngleLine2Line(objLine, tgtLine)`，转成度后 `SignedNormMod180`。按“从对象线转到目标线”理解，模式 0 下 Δθ = atan2(W2,L2) − atan2(W1,L1)，模式 1 符号相反（符号约定待在 svLine 中核实）。
  - 平移（模式无关）：ΔX = ((L2 − L1 − F1) − F1)/2 = (L2 − L1)/2 − F1；ΔY = (W2 − W1)/2 − F2。

### 4. 补偿方向 CDlgProductOffsetSetting（“补偿方向设置”）
- 可见复选框（rc）：X 方向取反、Y 方向取反、θ 方向取反、X 方向与 Y 方向对调。另有“补偿值为 X”“补偿值为 θ”（Y/D Setting）在 rc 中隐藏，运行时也只用 XSetting（vsBaseAlignTool.cpp:29211）。
- 对话框本身只负责收值、记日志，没有业务计算。

### 5. 实时补偿 CDlgOnlineOffset（“在线实时补偿设置”）
- Tab 页的创建规则（:65-90）：
  - “4v4 补偿计算”：(不分离 ∧ 位置数 4) ∨ (分离 ∧ 位置数 8)；
  - “5v5 补偿计算”：(不分离 ∧ 位置数 5) ∨ (分离 ∧ 位置数 10) ∨ (分离 ∧ 位置数 4)。
  - 两页的具体计算在 Dlg4V4Offset / Dlg5V5Offset（其他分片）。
- OK 时只调 `m_dlg5v5->UpdateDlgData(TRUE)` 和 `CheckValueValid()`，**4v4 页的输入不回收**。
- COnlineOffset 结构（vsAlignToolParam.h:454-640）：
  - 12 个测点：名称 P1..P12、启用、标准值 0.1、测量值 0；尺寸 m_dSpcSize[6]=10；
  - dOffsetX/Y/D=0；dRatioOffsetX/Y/D=0.7；m_dCircleWeight=0.8；ReverseX/Y/D=FALSE。
  - operator==/!= **不比较** dOffsetX/Y/D，XML 也不保存它们。

### 6. 标记点设置 CDlgPatternCenterSet
- 调用方：粗定位工具的训练对话框，例如 DlgBaseRoughSearchTool.cpp:773 等 14 处。传入 ROI 相对坐标的主点（加上可选的辅助点 Aux0），确定后调用方把结果 + rcTrain.UL 写回 `m_ModelPoint/m_Aux0ModelPoint`，再 `Train()`（DlgBaseRoughSearchTool.cpp:776-792）。
- 两套坐标：`m_vecCurrentRoiMarkXY`（模板图坐标）和 `m_vecCurrentModelMarkXY`（训练全图坐标），两者满足 Model = Roi + UL。任何移动都用 MarkPosUpdate 同时平移两套（:1360-1381）；拖动结束按差值同步（:940-965）。
- 选点区域：0 = 在 ROI 上选取（显示模板图），1 = 在全图上选取（显示训练图）。**返回值总是 ROI 相对坐标**（:272-305）。
- 微调：步长单位为像素，缺省 1。
  - 单步模式（Radio 1，缺省）：每次单击移动一步。
  - 连续模式（Radio 0）：按下方向按钮启 25 ms 定时器连续移动，松开即停（:1136-1193）。
  - 十字线画成 1000×1000；坐标显示格式 `(%.2f, %.2f)`。

### 7. 对象 / 关联 / 检测模板页（三页结构相同）
- **网格**：10 个位置 × 5 个候选（候选 0 是主模板，1..4 是候补；`OBJECTCANDIDATENUM`=`ALNCALIBTARGETCANDIDATENUM`=`INSPECTCANDIDATENUM`=5，vsAlignToolDef.h:24-30）。显示控件 ID = DISPLAY0 + i·5 + j。只显示前 m_nPositionNum 列。
- **双击**（例如 Object :1026-1191）：
  1. 该格还没有工具且磁盘超阈值→拒绝“无法新建模板”，置错误码 −2；
  2. 打开 `CDlgSearch(this, tool)`，`SetVisionASMRef(平台, 位置 i)`，`m_nModeType` 设为对应类型，标题“位置%d候选%d-类型名”；
  3. 若开启分步曝光，传入该格的曝光参数；
  4. 确定后写回曝光，调 `SetRepoAln*SearchTool(prod,i,j,tool)`，显示模板图，并置 Changed 标志。
- **右键菜单**：
  1. 清空：先确认；若开启分步曝光就重置曝光；有工具则 `DeleteRepo…` 并置标志。
  2. 拷贝到：弹 `CDlgSearchToolCopyPos`（位置数、源候选、源类型），确定后调 `CDlgSysKind::ExeCopyPatternFunc`。
  3. 模板库：弹 `CDlgSearchToolModelLibrary`（来源模式、位置、候选），经内存和磁盘检查后 `SetRepo…`，曝光取自模板库对话框，再记日志。
- **复制到标定**：先 `InitCalibObjectSearchToolRepository(prod)`，再 `DeleteRepoCalibObjectSearchTool(prod,i,0)`，最后 `SetRepoCalibObjectSearchTool(prod,i,0, 源工具)`。源取自对象模板（Object :1285），或关联模板（CalibTarget :1174）。完成后置标定页的 PatternChanged；这一步**不立即落盘**（:1289-1290 注释说明是为了修复“取消后拷贝仍生效”）。
- **对象页参数**：
  - `ObjectCandidateEnable` 候选搜索 0 关 / 1 开；`ObjectCandidateSync` 成对搜索；`ObjectCandidateOffset{1..4}/Enable` 每个候选是否“有效”；
  - `ObjectMultiMarkMode`：0 不启用、1 = 把位置 1 的辅助点设为其他位置的主点、2 = 位置 1 主点沿角度方向平移后作为其他位置的主点（vsAlignToolParam.h:1079-1085）。模式 1/2 下界面只显示位置 1（:1577-1588）。多标记点控件受选项 `m_bEnableMultiMarkMode` 控制。
- **关联页参数**：
  - `CalibTargetMarkEnable` 0 关 / 1 开；
  - `CalibTargetMarkPatternMode`（CalibTargetMarkPatternMode 枚举）：0 单模板单 Mark、1 双模板单 Mark、2 单模板多 Mark、3 单模板 4 点、4 二维码、5 二维码坐标系对位（固定补偿）、6 棋盘格坐标系对位。5 和 6 只在位置数 ∈ {2,4,6,8} 时才出现在下拉里（:178-197）。
  - `CalibTargetDMCodeOutLineEnable`、`CalibTargetDMCodeOutLinePercent`：界面上是整数百分比，存储为 /100（缺省 5 → 0.05），回显 ×100 后截断成 int。
  - 二维码搜索参数按钮：对每个位置，若 `DMcodeCalib[i].m_dShutter ≥ 0.001` 就先 `SwitchToSearchShutter(i, shutter)`；接着打开 CDlgCalibTargetDmcodeParam（日志级别 5）；关闭后对每台相机 `Sleep(10)` 再 `UpdateCameraShutter(j)`，恢复环境曝光（:1443-1498）。
- **检测页参数**：`InspectCandidateEnable`、`InspectCandidateSyncEnable`、`InspectCandidateOffset{1..4}`。
- **XML 键**（vsBaseVisionAlign.cpp:26320-26400）：ObjectPatNum、ObjectCandidateEnable、ObjectCandidateSync、ObjectMultiMarkMode、ObjectCandidateOffset%d/Enable、CalibTargetMarkPatternNum、CalibTargetMarkEnable、CalibTargetMarkPatternMode、CalibTargetDMCodeOutLineEnable/Percent、InspectCandidateEnable、InspectCandidateSyncEnable、InspectCandidateOffset%d。

### 8. PLC 相关
本分片没有直接读写寄存器。和协议有关的只有两处：
- 产品字段 `EnableAlnSendTargetOffsetToPLC`（“发送补偿 PLC”），以及旧头文件中的 `m_bAlignOffsetReverse{X,Y,D}`（“发送给 PLC 的平台移动量 X/Y/D 方向反置”，DlgSysKindAlignSetting.h:330-332），它们在 AlignParam 页设置、在运行时使用；
- 拷贝和训练失败时的 `SetErrCodeCmd(-2)`（是否回报给 PLC，待在通信分片核实）。

## 接口与调用关系
- **本范围调用**：
  - vcBaseVisionAlign：GetRepoAln{Target,Object,VirtualObject,CalibTarget,Inspect}SearchTool / GetRepoCalibObjectSearchTool / 对应的 SetRepo… 和 DeleteRepo…、InitCalibObjectSearchToolRepository、SaveTotalProductDataInfo、SaveProductDataInfo、GetPlatformOptionInfo、GetSysPlatformInfo(Ex)、GetVSconfig、GetDlgSearchToolData、IsSysMemoryUsedRateWarning、IsDiskUsedRateWarning、SetErrCodeCmd/Type/Proc、SwitchToSearchShutter（vsBaseVisionAlign.h:1196）、UpdateCameraShutter、GetPosNum、GetCameraNum、InitSearchToolRepositoryThread；
  - CTotalProductData：GetItem / SetItem / GetItemPtr / Get(Set)CurProductIndex / AddItem / SetProductIndex；
  - vsAlignBase.cpp:287 AngleOffsetCalculate、:329 XYOffsetCalculate；
  - 子对话框：CDlgSearch、CDlgSearchToolCopyPos、CDlgSearchToolModelLibrary、CDlgCalibTargetDmcodeParam、CDlgTargetFixOffsetSetting、CDlg4V4Offset / CDlg5V5Offset、CKeyBoard；
  - CDlgSysKindAlignView：OnMyOK、OnMyCancel、CancelProductChange、IsProductChanged、UpdateDlgTempData、LoadSearchToolInfo。
- **谁调用本范围**：
  - VisionASMDLG.cpp:2490、2572 创建 CDlgSysKind（模态）；
  - DlgSysKindAlignSettingEx.cpp:330-337 创建补偿页，并在 :435、464、512、561、622、690 分别调 MoveDlgItem、SavePrevProduct、IsProductChanged、OnPlatformChange、UpdateDlgData、GetDlgTempData；
  - CDlgSysKind::LoadSearchTool 被 DlgSysKindAlignView.cpp:6394-6424 和 DlgSysKindCalibSetting.cpp:9687 调用；
  - ExeCopyPatternFunc 被目标、对象、虚拟、关联、检测各模板页以及 DlgSysKindCalibSetting.cpp:2313 调用；
  - CDlgPatternCenterSet 被 14 个 DlgBaseRough*Tool.cpp 调用。

## 复刻要点
1. **数据模型照搬**：补偿 25 组（下标 0..24，界面上 1..5 单独显示，6..25 走下拉）+ 基础补偿 1 组 + 下料补偿 25 组 + 目标固定补偿 25 组。内部单位一律是 mm 和 °。XML 键名必须一致，才能直接读取现场的 Job.xml。
2. **um 模式换算**：XY ×1000，显示 2 位小数；D 不换算，显示 4 位小数；下料补偿、目标补偿、目标固定补偿永远是 mm。要兼容 BV 的取整副作用就要注意：um 模式下“打开再保存”会把存储值取整到 1e-5 mm（显示时 %.2f um）。
3. **校验规则**：|值| ≤ 平台选项 m_dOffsetMax{X,Y,D}，否则回退旧值，不弹窗。数值字符串允许首字符为正负号、允许出现多个小数点（atof 截断）。
4. **运行时合成顺序**：total = Offset[idx] + Base（下料模式只用 Bench）→ D 取反 → X、Y 取反 → XSetting 时交换 X 和 Y。
5. **对角补偿公式**按 §3 原样实现（Δθ 归一化到 ±180°；ΔX = (L2−L1)/2 − F1，ΔY = (W2−W1)/2 − F2）。非虚拟模式下 L1、W1、L2、W2 必须 > 0 才能保存。
6. **实时补偿累加**：Base ← Base + ratio·offset（ratio 缺省 0.7），需二次确认；关闭时可选“全部清零”（会连手填的基础补偿一起清掉，按 BV 行为复刻或改进要在方案中明说）。
7. **关联类型枚举 0..6** 和可选条件（5、6 只在位置数 ∈ {2,4,6,8} 时出现）；忽略点百分比 /100。
8. **多标记点模式 0/1/2** 的语义和界面列数规则；候选 1..4 的“有效”标志是逐个独立的。
9. **模板拷贝语义**：跳过源格自身；源为空时清空目标（并重置曝光）；开启分步曝光时曝光随模板复制；允许跨类型拷贝；标定对象候选固定为 0；资源不足时拒绝，错误码 −2。
10. **标记点设置**返回 ROI 相对坐标，调用方加 rcTrain.UL；连续微调周期 25 ms，步长单位为像素。
11. **页面可见性**由“分离 / 位置数 / 平台选项 / 权限”四者共同决定（见 §1 和 §7），切换工位时页面被隐藏就退回首页。

## 疑点与缺陷
1. DlgOffsetCalculate.cpp:661 `OnEnKillfocusEditF2` 把格式化结果写进了 `m_strF1`，F2 永远不会被格式化，F1 反而被覆盖。
2. DlgOffsetCalculate.cpp:281-295 算出的角度和平移被丢弃；:499 `OnEnChangeEditAngleResult` 一变就弹软键盘（:248 的 SetWindowText 也会触发）。
3. 补偿页 :249-250、:1131-1133 格式化了 strInfo 却没有使用（死代码）。
4. um 模式：IsStringOverMax*（:2509）拿 um 值去比 mm 上限，限值实际收紧到 1/1000；实时补偿累加（:3697-3699）把 um 字符串和 mm 补偿直接相加；回显 `%.2f` 再保存会改变存储值，使 IsProductChanged 误判为“已改动”。
5. UpdateDlgData(TRUE) 不保存 OnlineOffsetEnable（只有 SavePrevProduct 在 :2987 保存）；GetDlgTempData 漏掉尺寸、位置模式、虚拟位置、方向、实时补偿和备注。
6. 补偿页 :341、:354 用 m_nPrevPlatformIdx 取选项和产品，而不是当前平台。
7. 实时补偿按钮的启用条件在 UpdateDlgData（:896-898）和 MoveDlgItem（:3477）里不一致；DlgOnlineOffset 的 OK（:105-110）不回收 4v4 页，4v4 页的配置会丢失。
8. 关闭实时补偿时选择清除，会把基础补偿置 0（:3713-3719），连手填的基础补偿一起抹掉。
9. COnlineOffset::operator== 不比较 dOffsetX/Y/D（vsAlignToolParam.h:605-626）。
10. DlgProductOffsetSetting 的 `b…Old` 成员未初始化（:202 等），首次点击时的日志判断是随机的。
11. DlgPatternCenterSet:
    - :1308-1337 只处理序号 0 和 1，3~4 个标记点时切换失效；
    - :1279 把十字线可见性设了两次，文字的可见性却没设；
    - :295-299 GetPatternCenter 原地修改 m_vecMarkXY，调用两次会重复减去 UL；
    - 单点构造函数没有初始化 m_rcTrain 和 m_imageTrain；
    - 连续模式下按钮的 BN_CLICKED 还会多走一步；
    - PreTranslateMessage 对每条消息都调 UpdateData(TRUE)。
12. DlgSysKind:
    - :1300 用 MB_YESNO 弹框却判断 IDCANCEL，该分支不可达；:1289 日志文字自相矛盾；
    - :603 `EnableWindow(SW_HIDE)` 实际是禁用而不是隐藏；
    - :1793 注释写“等待 1.5 分钟”，实际常量是 5 分钟；
    - LoadSearchTool 的句柄数组固定为 MAXPOSNUM（10），nPatternNum>10 会越界，=0 时 WaitForMultipleObjects 参数非法；
    - InitBtnLayout、MoveDlgItem、UpdateDataBtn 是死代码；
    - OnSize 不刷新目标/对象/虚拟/关联/检测的布局（那几页各自在 OnSize 中处理）。
13. 关联页 :1555 的钳位条件 `n<0 && n>100` 永远为假，百分比不做钳位；关联页的候选/成对 Radio（m_nObjectCandidateEnable/Sync）从不保存。三个模板页的 IsProductChanged 都带 `SetCurProductIndex` 副作用（CalibTarget :541、Inspect :1023、Object :498）。
14. 检测页消息映射（:83-88）有错：
    - :86 把 `IDC_RADIO_INSPECT_SEARCH_SYNC1`（少了 C）绑到“候选搜索”的处理函数；
    - :85 绑的是 `IDC_RADIO_INSPECTC_SEARCH_MODE1`，但 rc 里这组单选框实际是 MODE0（关）和 MODE2（开），所以点“候选搜索”的开/关都不会进处理函数。
    - 后果只是少记日志，DDX 照常取值。
    - 另外 ShowAndEnableControl 用了魔数 5（即 SW_SHOW）。
15. 关联页的“复制到标定”取的是关联模板而不是对象模板（:1174），源为空时会把已有的标定模板清掉；对象页同理（:1285-1287）。
16. 补偿页的组合框带 CBS_SORT，但用 InsertString 插入，下标不会被打乱（仅 AddString 会排序），复刻时需要保持“下标 = 补偿号 − 6 / 下料号 − 1”。
