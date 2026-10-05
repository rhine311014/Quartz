# ui-align-01 对位 / 品种设置对话框（实时补偿、对位点、按区域补偿、十字显示、八字、对位参数、检查模式）第 1 部分

范围：`VisionASM10/` 下 Dlg4V4Offset.h/.cpp、Dlg5V5Offset.h/.cpp、DlgAlignCenterSet.h/.cpp、DlgAlignOffsetByAreaSet.h/.cpp、DlgCrossSetting.h/.cpp、DLGEightShapeAlignSetting.h/.cpp、DlgKindAlignSetting_AlignParam.h/.cpp、DlgKindAlignSetting_CheckMode.h/.cpp、DlgKindAlignSetting_Offset.h（仅头文件；.cpp 在下一分片）。全部文件已逐行读完（含注释掉的死代码），控件文字取自 `VisionASM.rc`（GBK，已转存 `_tmp/ui-align-01_rc.txt`）。下文 `5V5:3018` 即 `Dlg5V5Offset.cpp:3018`，其余同理（AP=DlgKindAlignSetting_AlignParam.cpp，CM=DlgKindAlignSetting_CheckMode.cpp，ACS=DlgAlignCenterSet.cpp，AREA=DlgAlignOffsetByAreaSet.cpp，CROSS=DlgCrossSetting.cpp，EIGHT=DLGEightShapeAlignSetting.cpp，P.h=CBBInclude/vsAlignToolParam.h）。

## 覆盖清单

### Dlg4V4Offset.h / .cpp（类 CDlg4V4Offset，IDD_DLG_ONLINE_OFFSET_4V4）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 头文件 1-21 / cpp 1-31 | — | 向导生成的旧骨架，整段注释掉 |
| `#define M_PI` | cpp 46 | 圆周率宏（本文件实际无人用） |
| CDlg4V4Offset::CDlg4V4Offset / CDlg4V4Offset::~CDlg4V4Offset | 53-57 / 59-61 | 空构造、空析构（m_bShowRemarkInfo 未初始化） |
| CDlg4V4Offset::DoDataExchange | 63-70 | DDX：启用编辑勾选、X/Y/D 取反三个勾选 |
| BEGIN_MESSAGE_MAP | 73-106 | 名称/标准值/测量值/长短边编辑框 SETFOCUS、勾选、两个按钮 |
| CDlg4V4Offset::OnStnClickedStaticOffset | 112-115 | 空 |
| CDlg4V4Offset::OnInitDialog | 116-206 | 加 About 菜单；从 exe 目录读 offset4v4.bmp 贴到两个图片框；Lodconfig+InitDlgItem |
| CDlg4V4Offset::OnEnSetfocusEditName1、CDlg4V4Offset::OnEnSetfocusEditName2、CDlg4V4Offset::OnEnSetfocusEditName3、CDlg4V4Offset::OnEnSetfocusEditName4、CDlg4V4Offset::OnEnSetfocusEditName6、CDlg4V4Offset::OnEnSetfocusEditName5、CDlg4V4Offset::OnEnSetfocusEditName8、CDlg4V4Offset::OnEnSetfocusEditName7 | 212-222、225-235、238-248、251-261、264-274、277-287、290-300、303-313 | 名称框获焦弹字符串软键盘（ShowStringNormal），无条件弹 |
| CDlg4V4Offset::OnEnSetfocusEditBaseVal1、CDlg4V4Offset::OnSetfocusEditBaseVal2、CDlg4V4Offset::OnSetfocusEditBaseVal3、CDlg4V4Offset::OnSetfocusEditBaseVal4、CDlg4V4Offset::OnSetfocusEditBaseVal5、CDlg4V4Offset::OnSetfocusEditBaseVal6、CDlg4V4Offset::OnSetfocusEditBaseVal7、CDlg4V4Offset::OnSetfocusEditBaseVal8 | 316-327、329-340、342-353、355-366、368-379、381-392、394-405、407-418 | 标准值框获焦弹带符号小数键盘（ShowSignDotNum） |
| CDlg4V4Offset::OnSetfocusEditMeasuredVal1、CDlg4V4Offset::OnSetfocusEditMeasuredVal2、CDlg4V4Offset::OnSetfocusEditMeasuredVal3、CDlg4V4Offset::OnSetfocusEditMeasuredVal4、CDlg4V4Offset::OnSetfocusEditMeasuredVal5、CDlg4V4Offset::OnSetfocusEditMeasuredVal6、CDlg4V4Offset::OnSetfocusEditMeasuredVal7、CDlg4V4Offset::OnSetfocusEditMeasuredVal8 | 420-431、433-444、446-457、459-470、472-483、485-496、498-509、511-522 | 测量值框同上 |
| CDlg4V4Offset::OnEnSetfocusEditShortSideVal / CDlg4V4Offset::OnEnSetfocusEditLongSideVal | 524-535 / 537-548 | 垂边/横边尺寸框同上 |
| CDlg4V4Offset::OnBnClickedCheckIsrebase4v4 | 550-638 | 手动翻转 m_IsReBase4V4，启用/禁用名称、标准值、启用勾选、长短边、保存按钮 |
| CDlg4V4Offset::UpdateGUIShow | 640-725 | 同上，按当前 m_IsReBase4V4 刷新（参数 bValidate 未用） |
| CDlg4V4Offset::Lodconfig | 727-731 | 直接 return true（原 C4V4SystemSetting 已删） |
| CDlg4V4Offset::OnBnClickedBtnSaveBaseVal | 733-773 | 函数体全部注释掉——按钮无动作 |
| CDlg4V4Offset::InitDlgItem | 775-790 | 依次初始化四组控件表，UpdateData(FALSE) |
| CDlg4V4Offset::InitGroupSPCCtrl | 792-820 | 名称/启用控件 ID 表，顺序 1,2,5,6,3,4,7,8 |
| CDlg4V4Offset::InitGroupBaseValCtrl | 822-862 | 标准值 ID 表（同序），全部置 "0.000"；长短边 "0.000" |
| CDlg4V4Offset::InitGroupMeasuredValCtrl | 864-902 | 测量值静态/编辑 ID 表（同序），置 "0.000" |
| CDlg4V4Offset::InitGroupCalcOffsetCtrl | 904-914 | 结果 X/Y/Q 框置 "0.000" |
| CDlg4V4Offset::UpdateGroupSPCCtrlData / CDlg4V4Offset::UpdateGroupBaseValCtrlData | 916-929 / 931-945 | 函数体注释掉，空 |
| CDlg4V4Offset::UpdateCtrlStatus / CDlg4V4Offset::UpdateCtrlName | 947-959 / 961-966 | 按启用显隐标准值与测量值、改测量标签（无人调用） |
| CDlg4V4Offset::OnBnClickedBtnClearMeasuredVal | 968-976 | 清空 8 个测量值为 "0.000" |
| 注释掉的计算函数 | 978-1372 | OnBnClickedBtnCalcOffset、CalcVisionOffsetAngle/X/Y、CalcAngle{Top,Bottom,Right,Left}Side、CalcRotationOffsetXY、CalcOffset{LeftTop,LeftBottom,RightTop,RightBottom}X、CalcOffset{TopLeft,TopRigth,BottomLeft,BottomRight}Y——头文件 70-92 仍声明但无定义 |

### Dlg5V5Offset.h / .cpp（类 CDlg5V5Offset，IDD_DLG_ONLINE_OFFSET_5V5）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 头文件 1-21 / cpp 1-33 | — | 旧骨架整段注释 |
| `#define M_PI` | 45 | π=3.14159265358979323846 |
| CDlg5V5Offset::CDlg5V5Offset / CDlg5V5Offset::~CDlg5V5Offset | 50-57 / 59-62 | 三个系数置 0，m_pParent=NULL |
| CDlg5V5Offset::DoDataExchange | 64-143 | 12 名称、12 标准值、12 测量值、6 尺寸、12 启用、结果 XYQ、圆权重、XYD 系数的 DDX |
| BEGIN_MESSAGE_MAP | 146-239 | SETFOCUS（键盘）、KILLFOCUS（全部指向 OnEnKillfocusData）、启用编辑、补偿计算 |
| CDlg5V5Offset::OnEnKillfocusData | 244-671 | 失焦校验：逐个读 36 个框，非法回填旧值，合法格式化成 %.3f |
| CDlg5V5Offset::OnInitDialog | 673-825 | 贴 offset.bmp×2、circle.bmp×2；关编辑；UpdateGUIShow；从父对象装数据；同步测量标签 |
| CDlg5V5Offset::UpdateDlgData | 827-887 | TRUE：界面→父 m_OnlineOffset；FALSE：父→界面且结果清 0 |
| CDlg5V5Offset::OnSetfocusEditName15v5、CDlg5V5Offset::OnSetfocusEditName25v5、CDlg5V5Offset::OnSetfocusEditName35v5、CDlg5V5Offset::OnSetfocusEditName45v5、CDlg5V5Offset::OnSetfocusEditName55v5、CDlg5V5Offset::OnSetfocusEditName65v5、CDlg5V5Offset::OnSetfocusEditName75v5、CDlg5V5Offset::OnSetfocusEditName85v5、CDlg5V5Offset::OnSetfocusEditName95v5、CDlg5V5Offset::OnSetfocusEditName105v5、CDlg5V5Offset::OnSetfocusEditName115v5、CDlg5V5Offset::OnSetfocusEditName125v5 | 889-927、930-966、969-1006、1009-1048、1051-1088、1091-1129、1132-1168、1171-1207、1210-1247、1250-1287、1290-1327、1330-1367 | 系统键盘开启时弹字符串键盘，改动写操作日志（级别 5），然后 UpdateMearsureName |
| CDlg5V5Offset::OnSetfocusEditBaseVal15v5、CDlg5V5Offset::OnSetfocusEditBaseVal25v5、CDlg5V5Offset::OnSetfocusEditBaseVal35v5、CDlg5V5Offset::OnSetfocusEditBaseVal45v5、CDlg5V5Offset::OnSetfocusEditBaseVal55v5、CDlg5V5Offset::OnSetfocusEditBaseVal65v5、CDlg5V5Offset::OnSetfocusEditBaseVal75v5、CDlg5V5Offset::OnSetfocusEditBaseVal85v5、CDlg5V5Offset::OnSetfocusEditBaseVal95v5、CDlg5V5Offset::OnSetfocusEditBaseVal105v5、CDlg5V5Offset::OnSetfocusEditBaseVal115v5、CDlg5V5Offset::OnSetfocusEditBaseVal125v5 | 1370-1404、1407-1440、1443-1476、1479-1512、1515-1548、1551-1583、1586-1619、1622-1655、1658-1691、1693-1726、1729-1762、1765-1797 | 弹带符号小数键盘，记"修改[标准值n]"日志，再 OnEnKillfocusData |
| 全局 `int test = 0;` 与注释掉的 OnSetfocusEditMeasuredVal15v5 | 1799 / 1800-1839 | 调试残留 |
| CDlg5V5Offset::OnSetfocusEditMeasuredVal25v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal35v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal45v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal55v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal65v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal75v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal85v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal95v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal105v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal115v5、CDlg5V5Offset::OnSetfocusEditMeasuredVal125v5 | 1841-1876、1879-1914、1917-1952、1955-1990、1993-2028、2031-2066、2069-2104、2106-2141、2143-2178、2180-2215、2217-2252 | 测量值键盘 + 日志 + 校验 |
| CDlg5V5Offset::OnEnSetfocusEditShortSideVal5v5 / CDlg5V5Offset::OnEnSetfocusEditLongSideVal5v5 | 2254-2289 / 2291-2326 | 无符号小数键盘（ShowDotNum），日志名"垂直边尺寸""水平边尺寸" |
| CDlg5V5Offset::OnEnSetfocusEditCtolsSideVal5v5 / CDlg5V5Offset::OnEnSetfocusEditCtoldSideVal5v5 / CDlg5V5Offset::OnEnSetfocusEditCtollSideVal5v5 / CDlg5V5Offset::OnEnSetfocusEditCtolrSideVal5v5 | 2328-2363 / 2365-2400 / 2402-2437 / 2439-2474 | 圆心距上/下/左/右边缘尺寸，无符号键盘 |
| CDlg5V5Offset::UpdateGUIShow | 2476-2613 | 按 m_IsReBase5V5 启用名称/标准值/启用/尺寸框，显隐取反勾选、"*"号和 XYD 系数框 |
| CDlg5V5Offset::OnBnClickedCheckIsrebase5v5 | 2615-2740 | 翻转编辑开关并 UpdateGUIShow（后半段注释掉的旧实现） |
| 注释掉的旧函数 | 2742-3016 | Lodconfig、InitDlgItem、InitGroup*、UpdateGroup*、UpdateCtrlStatus、UpdateCtrlName、OnBnClickedBtnClearMeasuredVal5v5（头文件 62-71 仍声明） |
| CDlg5V5Offset::OnBnClickedBtnCalcOffset5v5 | 3018-3055 | "补偿计算"按钮：取界面→算角度、四边 XY、圆孔 XY→加权→取反→写回父对象并显示 |
| CDlg5V5Offset::CalcVisionOffsetAngle | 3057-3097 | 四条边各自角度的平均 |
| CDlg5V5Offset::CalcVisionOffsetX / CDlg5V5Offset::CalcVisionOffsetY | 3099-3141 / 3143-3185 | 已启用边距点的 X/Y 补偿平均 |
| CDlg5V5Offset::CalcAngleWithSide | 3187-3279 | 单边角度 asin(差值/边长) 及符号规则 |
| 注释掉的 CalcAngle{Top,Bottom,Right,Left}Side | 3280-3358 | 旧版 |
| CDlg5V5Offset::CalcRotationOffsetXY | 3360-3374 | 矩形角点绕中心转 θ 后的 |ΔX|、|ΔY| |
| 注释掉的 CalcOffset*X / *Y 旧版 | 3375-3451、3542-3617 | 旧版（读控件） |
| CDlg5V5Offset::CalcOffsetX / CDlg5V5Offset::CalcOffsetY | 3453-3540 / 3619-3710 | 单点 X/Y 补偿 |
| CDlg5V5Offset::CalcVisionCircleOffsetX / CDlg5V5Offset::CalcVisionCircleOffsetY | 3712-3740 / 3742-3773 | 圆孔左右/上下两点平均 |
| CDlg5V5Offset::CalcCircleRotationOffsetXY | 3775-3810 | 圆孔版旋转修正量 |
| 注释掉的 CalcOffsetCircle{Left,Right}X / {Top,Bottom}Y | 3811-3887 | 旧版 |
| CDlg5V5Offset::CalcOffsetCircle | 3889-3979 | 圆孔单点补偿 |
| CDlg5V5Offset::OnEnSetfocusEditCircleWight | 3981-4015 | 圆孔权重键盘（控件在 rc 里 WS_DISABLED，实际点不到） |
| CDlg5V5Offset::OnEnSetfocusEditMeasuredVal15v5 | 4018-4044 | 测量值 1 键盘 |
| CDlg5V5Offset::UpdateMearsureName | 4046-4085 | 把 12 个名称框文字抄到测量区标签 |
| CDlg5V5Offset::OnEnSetfocusEditTesttt | 4088-4108 | 隐藏调试框的键盘 |
| CDlg5V5Offset::OnEnSetfocusEditXRatio / CDlg5V5Offset::OnEnSetfocusEditYRatio / CDlg5V5Offset::OnEnSetfocusEditDRatio | 4111-4142 / 4145-4174 / 4177-4206 | X/Y/D 补偿系数键盘，键盘结果不在 [0,1] 直接丢弃 |
| CDlg5V5Offset::CheckValueValid | 4208-4223 | 空壳（只有越界下标的无效表达式） |

### DlgAlignCenterSet.h / .cpp（类 CDlgAlignCenterSet，IDD_DLG_ALIGN_POINT_SET "对位点设置"）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgAlignCenterSet::CDlgAlignCenterSet / CDlgAlignCenterSet::~CDlgAlignCenterSet | 13-25 / 27-48 | 动态勾选指针清零 / delete 全部勾选与字体 |
| CDlgAlignCenterSet::DoDataExchange | 50-59 | 4 个组合框 + 2 个"仅选择点尺寸检查"勾选 |
| BEGIN_MESSAGE_MAP | 62-68 | 两组 ON_CONTROL_RANGE（位置勾选）、OK、两勾选 |
| CDlgAlignCenterSet::UpdateDialogLanguage | 72-75 | 多语言 |
| CDlgAlignCenterSet::OnInitDialog | 77-159 | 先 CreateControl；按位置数显示"位置n"勾选并默认全勾；清组合框；UpdateDlgData(FALSE) |
| CDlgAlignCenterSet::PreTranslateMessage | 162-172 | 吞 Alt+F4/Esc/Enter/Space |
| CDlgAlignCenterSet::CreateControl | 174-237 | 在两个分组框里各动态建 MAXPOSNUM(=10) 个勾选，5 列，80×20 |
| CDlgAlignCenterSet::OnBnClickedObjectPosList / CDlgAlignCenterSet::OnBnClickedTargetPosList | 239-251 / 252-263 | 勾选变化→重建对象/目标组合框 |
| CDlgAlignCenterSet::OnBnClickedOk | 264-269 | UpdateDlgData(TRUE) 后 OnOK |
| CDlgAlignCenterSet::UpdateDlgData | 271-308 | CAlignPosSet ↔ 勾选与组合框下标 |
| CDlgAlignCenterSet::UpdateCombox | 310-494 | **核心：按位掩码生成"对位位置/对位角度"列表** |
| CDlgAlignCenterSet::UpdateObjectCombox / CDlgAlignCenterSet::UpdateTargetCombox | 496-537 / 539-584 | 收集勾选位置→UpdateCombox→恢复已存下标（越界置 0） |
| CDlgAlignCenterSet::OnBnClickedChkOnlyUsedTarget / CDlgAlignCenterSet::OnBnClickedChkOnlyUsedObject | 586-590 / 593-597 | 手动翻转成员（随后 UpdateData(TRUE) 会覆盖，等于无效操作） |

### DlgAlignOffsetByAreaSet.h / .cpp（类 CDlgAlignOffsetByAreaSet，IDD_DLG_ALIGN_OFFSET_BY_AREA_SET "按区域补偿设置"）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| `#define MAX_AREA_RECT_NUM 25` | h:11 | 最多 25 个分区矩形 |
| CDlgAlignOffsetByAreaSet::SetParentWnd / SetKeyBoard（内联） | h:27 / h:29 | 设父窗口、软键盘开关 |
| CDlgAlignOffsetByAreaSet::CDlgAlignOffsetByAreaSet / CDlgAlignOffsetByAreaSet::~CDlgAlignOffsetByAreaSet | 14-37 / 39-41 | 缺省 1 行 1 列、起点 (0,0)、300×300、线宽 1 |
| CDlgAlignOffsetByAreaSet::DoDataExchange | 43-58 | 行列、起点、宽高、颜色按钮、启用、两线宽、搜索类型单选 |
| BEGIN_MESSAGE_MAP | 61-85 | OK/Cancel/Destroy、拖拽消息、各编辑框 CHANGE/SETFOCUS、颜色按钮 |
| CDlgAlignOffsetByAreaSet::OnBnClickedOk | 91-112 | 写回参数→SaveProductDataInfo(当前品种)→SaveSystemOption，失败弹框 |
| CDlgAlignOffsetByAreaSet::OnBnClickedCancel | 115-119 | 直接取消 |
| CDlgAlignOffsetByAreaSet::OnInitDialog | 122-136 | 建状态栏和显示控件、开相机采集、装数据 |
| CDlgAlignOffsetByAreaSet::InitDlgItem | 139-145 | 状态栏 + 显示 |
| CDlgAlignOffsetByAreaSet::InitStatusUI | 148-167 | 三段状态栏、成功/失败图标 |
| CDlgAlignOffsetByAreaSet::InitDisplayUI | 169-228 | 建 scGuiDisplay，挂到位置 0；可拖的绿色"搜索区域"矩形 + 25 个蓝色"区域n"静态矩形 |
| CDlgAlignOffsetByAreaSet::CleanDisplayUI | 231-256 | 移除图元并销毁显示控件 |
| CDlgAlignOffsetByAreaSet::UpdateAreaRectShow | 258-289 | 按行列把搜索区域等分并显示 |
| CDlgAlignOffsetByAreaSet::UpdateSearchRectToGui / CDlgAlignOffsetByAreaSet::UpdateSearchRectFromGui | 291-297 / 300-306 | 编辑框→矩形 / 矩形→编辑框 |
| CDlgAlignOffsetByAreaSet::UpdateGuiStyle | 308-318 | 分区矩形线宽、颜色 |
| CDlgAlignOffsetByAreaSet::SetVisionAlignerRef | 320-346 | 暂存并接管对位器各位置的显示窗口与主窗口 |
| CDlgAlignOffsetByAreaSet::UpdateDlgData | 348-433 | AlignOffsetByAera（品种）与 AlignOffsetByAreaGui（系统选项）的双向同步 |
| CDlgAlignOffsetByAreaSet::OnCamGrab | 435-514 | 开/停位置 0~1 相机采集，失败回滚 |
| CDlgAlignOffsetByAreaSet::RestoreStatus | 517-535 | 停所有相机、还原显示窗口与主窗口 |
| CDlgAlignOffsetByAreaSet::UpdateStatusBar | 537-542 | 刷新状态栏 |
| CDlgAlignOffsetByAreaSet::UpdateDialogLanguage / CDlgAlignOffsetByAreaSet::GetLanguageType | 545-548 / 550-569 | 多语言；显示控件语言 0=英 1=中 |
| CDlgAlignOffsetByAreaSet::OnDestroy | 571-587 | 清显示、还原、删状态栏 |
| CDlgAlignOffsetByAreaSet::WindowProc | 590-605 | WM_UPDATE_DISPLAY_IMAGE → UpdateDisplayImage(位置) |
| CDlgAlignOffsetByAreaSet::OnDisplayDragStart / CDlgAlignOffsetByAreaSet::OnDisplayDragStop | 608-612 / 615-627 | 拖动结束且选中搜索矩形→回填编辑框并重画分区 |
| CDlgAlignOffsetByAreaSet::OnEnChangeEditRowNum / CDlgAlignOffsetByAreaSet::OnEnChangeEditColNum | 629-653 / 656-680 | 行/列为 0 回退；行×列>25 弹"不支持区域数超过25"并回退 |
| CDlgAlignOffsetByAreaSet::OnBnClickedBtnNormalColor / CDlgAlignOffsetByAreaSet::OnBnClickedBtnLightColor | 683-697 / 700-713 | 颜色对话框选正常色/高亮色 |
| CDlgAlignOffsetByAreaSet::OnEnChangeEditLineWidth / CDlgAlignOffsetByAreaSet::OnEnChangeEditLightLineWidth | 716-735 / 738-755 | 线宽为 0 回退 |
| CDlgAlignOffsetByAreaSet::OnEnChangeEditStartX / CDlgAlignOffsetByAreaSet::OnEnChangeEditStartY | 758-767 / 770-780 | 刷新矩形 |
| CDlgAlignOffsetByAreaSet::OnEnChangeEditHeight / CDlgAlignOffsetByAreaSet::OnEnChangeEditWidth | 783-800 / 803-821 | ≤10 回退 |
| CDlgAlignOffsetByAreaSet::OnEnSetfocusEditRowNum、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditColNum、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditStartX、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditStartY、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditHeight、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditWidth、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditLineWidth、CDlgAlignOffsetByAreaSet::OnEnSetfocusEditLightLineWidth | 824-841、844-861、864-881、884-901、904-921、924-941、944-961、964-981 | 软键盘：行列/线宽用整数键盘，起点宽高用小数键盘 |

### DlgCrossSetting.h / .cpp（类 CDlgCrossSetting，IDD_DLG_CROSS_SETTING，子页）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgCrossSetting::CDlgCrossSetting / CDlgCrossSetting::~CDlgCrossSetting | 15-39 / 41-43 | 全部 0，主界面显示=TRUE |
| CDlgCrossSetting::DoDataExchange | 45-62 | 十字颜色单选/线长/线宽/样式、三显示勾选、训练矩形与其他图形的颜色单选+线宽 |
| BEGIN_MESSAGE_MAP | 64-96 | — |
| CDlgCrossSetting::UpdateDlgdata | 98-221 | true：界面→m_Cross；false：m_Cross→界面（颜色反推单选） |
| CDlgCrossSetting::SetCrossSize | 223-226 | 赋值 m_Cross |
| CDlgCrossSetting::UpdateDialogLanguage | 229-232 | 多语言 |
| CDlgCrossSetting::IsStringNumerical | 234-256 | 数字串判定（首位可 ±），本类未调用 |
| CDlgCrossSetting::OnInitDialog | 261-297 | 记三个颜色预览块位置，UpdateDlgdata(false) |
| CDlgCrossSetting::OnBnClickedRadRed / CDlgCrossSetting::OnBnClickedRadGreen / CDlgCrossSetting::OnBnClickedRadBlue / CDlgCrossSetting::OnBnClickedRadColorSetting | 300-308 / 354-362 / 365-373 / 376-388 | 十字颜色：红/绿/蓝/自定义（CColorDialog） |
| CDlgCrossSetting::OnCtlColor | 311-351 | 三个预览块按当前颜色刷背景（每次新建画刷） |
| CDlgCrossSetting::OnBnClickedOk | 391-396 | 仅 OnOK（数据由父页收） |
| CDlgCrossSetting::OnEnChangeEditLineWidth / CDlgCrossSetting::OnEnChangeEditLineLength | 399-410 / 413-426 | 线宽钳到 [1,5]；线长钳到 [1,20000] |
| CDlgCrossSetting::OnEnSetfocusEditLineWidth / CDlgCrossSetting::OnEnSetfocusEditLineLength | 429-454 / 457-480 | 软键盘 + 日志（级别 4） |
| CDlgCrossSetting::PreTranslateMessage / CDlgCrossSetting::DestroyWindow | 485-491 / 494-499 | 吞 Esc/Enter；默认销毁 |
| CDlgCrossSetting::OnLineColorChange / CDlgCrossSetting::OnTrainRectLineColorChange / CDlgCrossSetting::OnOtherUILineColorChange | 501-512 / 515-526 / 529-540 | 颜色单选变化写日志 |
| CDlgCrossSetting::OnBnClickedRadCrosszero / CDlgCrossSetting::OnBnClickedRadCross45 / CDlgCrossSetting::OnBnClickedCheckShowDefortGui | 542-553 / 556-567 / 570-578 | 正/斜十字、主界面显示的日志 |
| CDlgCrossSetting::OnBnClickedRadTrainRectRed / CDlgCrossSetting::OnBnClickedRadTrainRectGreen / CDlgCrossSetting::OnBnClickedRadTrainRectBlue / CDlgCrossSetting::OnBnClickedRadTrainRectColorSetting | 582-590 / 592-600 / 603-611 / 614-626 | 训练矩形颜色 |
| CDlgCrossSetting::OnEnChangeEditTrainRectLineWidth / CDlgCrossSetting::OnEnSetfocusEditTrainRectLineWidth | 629-640 / 642-667 | 线宽 [1,5] / 键盘 |
| CDlgCrossSetting::OnBnClickedRadOtherUIRed / CDlgCrossSetting::OnBnClickedRadOtherUIGreen / CDlgCrossSetting::OnBnClickedRadOtherUIBlue / CDlgCrossSetting::OnBnClickedRadOtherUIColorSetting | 671-679 / 681-689 / 691-699 / 702-714 | 其他图形颜色 |
| CDlgCrossSetting::OnEnChangeEditOtherUILineWidth / CDlgCrossSetting::OnEnSetfocusEditOtherUILineWidth | 717-728 / 731-756 | 线宽 [1,5] / 键盘 |

### DLGEightShapeAlignSetting.h / .cpp（类 CDLGEightShapeAlignSetting，IDD_DLG_EIGHT_SHAPE_ALIGN）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| SetSysInfoStringsRef / EnableSysKeyboard（内联） | h:24 / h:26 | — |
| CDLGEightShapeAlignSetting::CDLGEightShapeAlignSetting / CDLGEightShapeAlignSetting::~CDLGEightShapeAlignSetting | 14-26 / 28-30 | 缺省不启用、顺八字、角度 0 |
| CDLGEightShapeAlignSetting::DoDataExchange | 32-38 | 启用勾选、顺/逆单选、角度 |
| BEGIN_MESSAGE_MAP | 41-53 | — |
| CDLGEightShapeAlignSetting::OnInitDialog / CDLGEightShapeAlignSetting::UpdateDialogLanguage | 59-67 / 69-72 | 只做语言 |
| CDLGEightShapeAlignSetting::OnBnClickedOk / CDLGEightShapeAlignSetting::OnBnClickedCancel | 74-81 / 84-92 | 记日志后关（Cancel 调了两次 OnCancel） |
| CDLGEightShapeAlignSetting::OnBnClickedCheckEightShapeAlign / CDLGEightShapeAlignSetting::OnBnClickedRadioPositiveEight | 95-108 / 111-125 | 变更日志 |
| CDLGEightShapeAlignSetting::OnEnSetfocusEditEighitAngle / CDLGEightShapeAlignSetting::OnEnKillfocusEditEighitAngle | 128-155 / 158-178 | 带符号小数键盘；数字串则格式化 %.6f，否则回填 |
| CDLGEightShapeAlignSetting::IsStringNumerical | 180-202 | 首位可 ± 的数字串 |
| CDLGEightShapeAlignSetting::IsProductChanged | 204-235 | 三个字段与前一品种比较 |
| CDLGEightShapeAlignSetting::OnPlatformChange | 237-256 | 切平台刷新 |
| CDLGEightShapeAlignSetting::GetDlgTempData | 258-271 | 界面→传入 product |
| CDLGEightShapeAlignSetting::UpdateDlgData | 273-366 | 保存/装载当前品种；无品种自动建空品种并落盘；按权限显隐 |
| CDLGEightShapeAlignSetting::SavePrevProduct | 385-407 | 写回前一品种 |
| CDLGEightShapeAlignSetting::PreTranslateMessage | 409-416 | 吞键 |
| CDLGEightShapeAlignSetting::EnableWindowByAuthorizeset | 418-428 | 所有子控件统一 Enable/Show |

### DlgKindAlignSetting_AlignParam.h / .cpp（类 CDlgKindAlignSetting_AlignParam，IDD_SYS_KIND_ALIGN_SETTING_ALIGN_SET）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| EnableSysKeyboard（内联） | h:104 | — |
| CDlgKindAlignSetting_AlignParam::CDlgKindAlignSetting_AlignParam / CDlgKindAlignSetting_AlignParam::~CDlgKindAlignSetting_AlignParam | 17-48 / 50-52 | 最多次数 1、精度类型 0、权重 "0.800000"、垂直模式 2 |
| CDlgKindAlignSetting_AlignParam::DoDataExchange | 54-85 | 见下"对位参数"表 |
| BEGIN_MESSAGE_MAP | 88-123 | 注意 X/Y/D 精度没有 KILLFOCUS 映射 |
| CDlgKindAlignSetting_AlignParam::IsStringPositiveNumerical | 128-150 | 非负数字串（首位可 '+'） |
| CDlgKindAlignSetting_AlignParam::IsStringNumerical | 152-174 | 首位可 ± |
| CDlgKindAlignSetting_AlignParam::IsStringOverMaxX / CDlgKindAlignSetting_AlignParam::IsStringOverMaxY / CDlgKindAlignSetting_AlignParam::IsStringOverMaxD | 176-190 / 192-206 / 208-222 | |值| 是否超平台选项 m_dOffsetMaxX/Y/D |
| CDlgKindAlignSetting_AlignParam::InitDlgItem | 224-373 | 填 2/3/4/5vs5 组合框（只放已开放类型，ItemData=枚举值）；圆孔位置 1..N；按位置数显隐 |
| CDlgKindAlignSetting_AlignParam::UpdateDlgData | 375-864 | 保存/装载；um/mm 换算；组合框回选与兜底；权重/圆孔/自选点按钮显隐 |
| CDlgKindAlignSetting_AlignParam::MoveDlgItem | 866-954 | 切平台时组合框显隐 |
| CDlgKindAlignSetting_AlignParam::UpdateDialogLanguage / CDlgKindAlignSetting_AlignParam::PreTranslateMessage / CDlgKindAlignSetting_AlignParam::OnSize / CDlgKindAlignSetting_AlignParam::OnInitDialog | 957-960 / 962-969 / 971-977 / 979-995 | 常规（OnSize 里刷新权限与显隐；OnInitDialog：InitDlgItem→语言→装载） |
| CDlgKindAlignSetting_AlignParam::SavePrevProduct | 998-1057 | 写回前一品种 |
| CDlgKindAlignSetting_AlignParam::IsProductChanged | 1059-1170 | 全字段比较 |
| CDlgKindAlignSetting_AlignParam::OnPlatformChange | 1172-1265 | 显隐 + 重新装载 |
| CDlgKindAlignSetting_AlignParam::GetDlgTempData | 1267-1317 | 界面→product |
| CDlgKindAlignSetting_AlignParam::UpdateDlgByAuthorize / CDlgKindAlignSetting_AlignParam::SetGroupBoxStatus | 1320-1376 / 1378-1483 | 权限 eProductAuthorize_AlignToolParamSet 控三个分组；按分组矩形遍历子控件 |
| CDlgKindAlignSetting_AlignParam::OnBnClickedCheck / CDlgKindAlignSetting_AlignParam::OnAlignerAngleVerticalChange / CDlgKindAlignSetting_AlignParam::OnAlignerMoveTypeChange | 1488-1501 / 1503-1516 / 1518-1530 | 变更日志 |
| CDlgKindAlignSetting_AlignParam::OnSetfocusEditAlignerMaxTimes / CDlgKindAlignSetting_AlignParam::OnSetfocusEditAlignerXPrecision / CDlgKindAlignSetting_AlignParam::OnSetfocusEditAlignerYPrecision / CDlgKindAlignSetting_AlignParam::OnSetfocusEditAlignerDPrecision | 1532-1557 / 1559-1584 / 1586-1611 / 1613-1638 | 键盘（次数=整数键盘，精度=小数键盘）+ 日志 + 调对应 Killfocus |
| CDlgKindAlignSetting_AlignParam::OnKillfocusEditAlignerMaxTimes / CDlgKindAlignSetting_AlignParam::OnKillfocusEditAlignerXPrecision / CDlgKindAlignSetting_AlignParam::OnKillfocusEditAlignerYPrecision / CDlgKindAlignSetting_AlignParam::OnKillfocusEditAlignerDPrecision | 1640-1648 / 1650-1666 / 1668-1684 / 1686-1702 | 次数钳 [1,50]；精度非负，格式 %.6f |
| CDlgKindAlignSetting_AlignParam::OnEnSetfocusEditSearchDelayTime / CDlgKindAlignSetting_AlignParam::OnEnSetfocusEditObjectSearchDelayTime / CDlgKindAlignSetting_AlignParam::OnSetfocusEditObjectSearchDelayTime2 | 1704-1730 / 1732-1758 / 1760-1787 | 整数键盘 + 日志 |
| CDlgKindAlignSetting_AlignParam::OnEnKillfocusEditSearchDelayTime / CDlgKindAlignSetting_AlignParam::OnEnKillfocusEditObjectSearchDelayTime / CDlgKindAlignSetting_AlignParam::OnKillfocusEditObjectSearchDelayTime2 | 1789-1798 / 1800-1809 / 1811-1821 | 负数钳 0 |
| CDlgKindAlignSetting_AlignParam::OnCbnSelchangeComboAligner2vs2Type / CDlgKindAlignSetting_AlignParam::OnCbnSelchangeComboAligner3vs3Type / CDlgKindAlignSetting_AlignParam::OnCbnSelchangeComboAligner4vs4Type / CDlgKindAlignSetting_AlignParam::OnCbnSelchangeComboAligner5vs5Type | 1823-1915 / 1917-2005 / 2007-2109 / 2111-2213 | 权重/圆孔/自选点按钮显隐（4vs4 选权重类型时把圆孔位置补足到 4 项）+ 变更日志 |
| CDlgKindAlignSetting_AlignParam::OnSelchangeComboAligner4vs4Circlepos | 2215-2234 | 圆心位置变更日志 |
| CDlgKindAlignSetting_AlignParam::OnSetfocusEditAlignerWieght4vs4 / CDlgKindAlignSetting_AlignParam::OnKillfocusEditAlignerWieght4vs4 | 2236-2263 / 2265-2298 | 权重键盘；校验并钳 [0,1] |
| CDlgKindAlignSetting_AlignParam::OnBnClickedBtnCustomSelPos | 2300-2316 | 弹 CDlgAlignCenterSet，OK 后取回 m_AlignPosSet |

### DlgKindAlignSetting_CheckMode.h / .cpp（类 CDlgKindAlignSetting_CheckMode，IDD_SYS_KIND_ALIGN_SETTING_CHECKMODE）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| EnableSysKeyboard（内联）；OnCbnSelchangeComboExproductIndex（h:73 只声明，无定义无映射） | h:31 / h:73 | — |
| CDlgKindAlignSetting_CheckMode::CDlgKindAlignSetting_CheckMode / CDlgKindAlignSetting_CheckMode::~CDlgKindAlignSetting_CheckMode | 14-36 / 38-40 | 四阈值 "0.010000"，四开关 FALSE |
| CDlgKindAlignSetting_CheckMode::DoDataExchange | 42-60 | 扩展序号、搜索距离有效、模式单选、四开关、四阈值 |
| BEGIN_MESSAGE_MAP | 63-78 | — |
| CDlgKindAlignSetting_CheckMode::OnInitDialog / CDlgKindAlignSetting_CheckMode::PreTranslateMessage / CDlgKindAlignSetting_CheckMode::UpdateDialogLanguage | 84-94 / 97-104 / 106-166 | 常规（语言函数后半是注释掉的旧 XML 实现） |
| CDlgKindAlignSetting_CheckMode::InitDlgItem | 169-240 | 扩展序号组合框 "标准/扩展1..N"；仅检查模式时禁用 |
| CDlgKindAlignSetting_CheckMode::OnSetfocusEditTargetDisThre / CDlgKindAlignSetting_CheckMode::OnKillfocusEditTargetDisThre | 243-270 / 273-291 | 小数键盘；非负则 %.6f |
| CDlgKindAlignSetting_CheckMode::OnSetfocusEditObjectDisThre / CDlgKindAlignSetting_CheckMode::OnKillfocusEditObjectDisThre | 295-322 / 325-343 | 同上 |
| CDlgKindAlignSetting_CheckMode::OnSetfocusEditTargetAngleThre / CDlgKindAlignSetting_CheckMode::OnKillfocusEditTargetAngleThre | 346-373 / 376-403 | 同上，另限 [0,360] |
| CDlgKindAlignSetting_CheckMode::OnSetfocusEditObjectAngleThre / CDlgKindAlignSetting_CheckMode::OnKillfocusEditObjectAngleThre | 406-433 / 436-465 | 同上 |
| CDlgKindAlignSetting_CheckMode::OnBnClickedCheckTargetDisThre / CDlgKindAlignSetting_CheckMode::OnBnClickedCheckObjectDisThre / CDlgKindAlignSetting_CheckMode::OnBnClickedCheckTargetAngleThre / CDlgKindAlignSetting_CheckMode::OnBnClickedCheckObjectAngleThre | 468-484 / 487-502 / 505-519 / 522-536 | 变更日志 |
| CDlgKindAlignSetting_CheckMode::IsStringPositiveNumerical | 538-560 | 非负数字串 |
| CDlgKindAlignSetting_CheckMode::UpdateDlgItem / CDlgKindAlignSetting_CheckMode::MoveDlgItem | 562-577 / 579-595 | 仅检查模式时禁用模式单选 |
| CDlgKindAlignSetting_CheckMode::SavePrevProduct | 597-665 | 当前扩展槽写入字符串数组→全部槽写回 CAlignCheckInfo |
| CDlgKindAlignSetting_CheckMode::IsProductChanged | 667-766 | 逐槽比较（浮点用 DBL_EPSILON） |
| CDlgKindAlignSetting_CheckMode::UpdateDlgData | 785-1037 | 保存/装载；仅检查模式强制；角度项显隐条件 |
| CDlgKindAlignSetting_CheckMode::OnPlatformChange | 1039-1117 | 重建组合框并装载 |
| CDlgKindAlignSetting_CheckMode::GetDlgTempData | 1119-1180 | 界面→product（四开关取错数组，见缺陷） |
| CDlgKindAlignSetting_CheckMode::UpdateDlgByAuthorize | 1182-1287 | 权限 eProductAuthorize_CheckMode |
| CDlgKindAlignSetting_CheckMode::OnBnClickedBtnUpdateobjectdis / CDlgKindAlignSetting_CheckMode::OnBnClickedBtnUpdatetargetdis | 1290-1338 / 1341-1385 | "对象/目标尺寸更新"：把最近一次实测尺寸设为标准尺寸 |

### DlgKindAlignSetting_Offset.h（类 CDlgKindAlignSetting_Offset 声明，IDD_SYS_KIND_ALIGN_SETTING_OFFSET；实现在下一分片）

| 成员 | 行 | 含义 |
|---|---|---|
| OnBnClickedButtonOffsetCalculate、m_dObjectL1/W1、m_dTargetL2/W2、m_dF1/F2、m_bOffsetXYEnable、m_nPosMode | 34-42 | "产品尺寸设置"（对角补偿，20160510）；XML ObjectL1/ObjectW1/TargetL2/TargetW2/OffsetXYEnable/OffsetF1/OffsetF2 |
| m_bEnable{Object,Target}PositionVirtualMode、m_n{Object,Target}PositionVirtualMode | 43-46 | 产品位置虚拟模式 |
| OnBnClickedButtonProductOffset、m_bEnableProductOffset{X,Y,D}Direction / {X,Y,D}Setting | 48-56 | "补偿方向设置"（方向取反、XY 对调） |
| m_strAlignerBaseOffsetX/Y/D、m_strAlignerOffsetX..D6、m_saAlignerOffsetX/Y/D、m_comboAlignerOffsetIndex、m_nPrevAlignerOffsetIndex | 58-81、110、125-127 | 补偿 0（基础补偿）+ 补偿 1~6 +"其他补偿"下拉（按索引的补偿表，按区域补偿的区域号即选它） |
| m_comboAlignerOffsetCoordType、OnCbnSelchangeComboAlignerOffsetCoordType | 80、83 | 补偿坐标类型 |
| m_strAlignerBenchOffsetX/Y/D、m_saAlignerBenchOffset*、m_comboAlignerBenchOffsetIndex | 85-87、129-134 | 下料补偿表 |
| m_strAlnTargetOffsetX/Y、m_bCheckTargetOffsetEnable、m_bEnableSendTargetOffsetToPLC | 89-97 | 目标补偿（"使用目标补偿多次对位"、"发送补偿PLC"） |
| m_bEnableTarFixOffset、m_nTarFixOffsetType、m_saTarFixOffsetX/Y/D、OnBnClickedBtnTarFixOffset | 98-102、204 | 目标固定补偿（0 产品算、1 二维码算） |
| m_vstrOffSetTip、m_bShowOffsetTips、m_bSetOffsetTip、ShowTipSysKeyboard、OnLButtonDblClk | 119-123、141-142 | 补偿备注（双击改） |
| LoadOffsetDirectionPicture、m_hBmpOffsetDir、DestroyWindow | 137-139 | 方向示意图 |
| 24 个 OnSetfocus / 24 个 OnKillfocus（Base/1~6/Bench × XYD） | 144-192 | 键盘 + 校验 |
| IsStringNumerical、IsStringOverMaxX/Y/D、GetDlgTempData、SavePrevProduct、IsProductChanged、UpdateDlgItem、MoveDlgItem、OnPlatformChange、UpdateDlgByAuthorize、SetGroupBoxStatus | 195-215 | 与 AlignParam 同构的生命周期函数 |
| OnBnClickedButtonOnlineOffset、m_cOnlineOffset、m_bCheckOnlineOffset | 216-220 | "实时补偿设置"→CDlgOnlineOffset（内含 CDlg5V5Offset / CDlg4V4Offset） |

## 工作原理

### 1 实时补偿（SPC 回灌）——CDlg5V5Offset

**用途**：产品贴完后由 AOI/人工测出 8 个边距 + 4 个圆孔边距，与标准值比较，反算下一片要补的 ΔX/ΔY/Δθ，叠加进对位补偿。宿主 CDlgOnlineOffset（DlgOnlineOffset.cpp:64-88）：非分离 4 位或分离 8 位显示"4v4补偿计算"页（CDlg4V4Offset，计算全被注释掉，纯摆设）；非分离 5 位、分离 10 位、**分离 4 位**显示"5v5补偿计算"页。父对话框 OK 时调 `UpdateDlgData(TRUE)` + `CheckValueValid()`（DlgOnlineOffset.cpp:103-111）。

**数据结构 COnlineOffset**（P.h:454-690）：`m_strSpcName[12]`（缺省 "P1".."P12"）、`m_bEnableUsed[12]`（缺省 TRUE）、`m_dSpcVal[12]`（标准值，缺省 0.1 mm）、`m_dMeasureVal[12]`（测量值，缺省 0）、`m_dSpcSize[6]`（缺省 10 mm）、`dOffsetX/Y/D`（结果，缺省 0）、`dRatioOffsetX/Y/D`（补偿系数，缺省 0.7）、`m_dCircleWeight`（缺省 0.8）、`m_bReverseX/Y/D`（缺省 FALSE）。`operator==` 不比较 dOffset*。持久化（品种 XML `OnlineOffsetInfo`，vsBaseVisionAlign.cpp:25855-25885）：EnableOnlineOffset、ReverseX/Y/D、CircleWeight、dRatioOffsetX/Y/D、SpcName%d、SpcEnable%d、SpcValue%d、MeasureValue%d（i=0..11）、SpcSize%d（i=0..5）；读取时缺 dRatioOffset* 则取 1（vsBaseVisionAlign.cpp:21970-21977），与构造缺省 0.7 不一致。

**12 个点的索引**（由计算代码 5V5:3057-3979 与 rc 控件位置共同确定）：

| idx | 位置（示意图） | 方向 | rc 缺省标签 |
|---|---|---|---|
| 0 / 1 | 上边 左点 / 右点 | 测 Y | Y1 / Y2 |
| 2 / 3 | 右边 上点 / 下点 | 测 X | X2 / X3 |
| 4 / 5 | 下边 左点 / 右点 | 测 Y | X3 / Y4（标签有误） |
| 6 / 7 | 左边 上点 / 下点 | 测 X | X1 / X4 |
| 8 / 9 / 10 / 11 | 圆孔 上 S / 右 R / 下 D / 左 L | Y / X / Y / X | S / R / D / L |

尺寸 `m_dSpcSize`：[0] 垂边尺寸（短边，H，日志名"垂直边尺寸"）、[1] 横边尺寸（长边，W，"水平边尺寸"）、[2] 圆心距上边缘（CTOLS）、[3] 圆心距下边缘（CTOLD）、[4] 圆心距左边缘（CTOLL）、[5] 圆心距右边缘（CTOLR）（rc 文字与 5V5:2355/2392/2429/2466 日志一致）。全部单位 mm、角度单位度。

**控件规则**：
- "启用编辑"勾选（m_IsReBase5V5，进入时强制 FALSE，5V5:817）关闭时：名称、标准值、启用勾选、尺寸框全部禁用；X/Y/D 取反勾选、"*"号与三个系数框**隐藏**（5V5:2476-2613）。测量值框始终可编辑。圆孔权重框在 rc 中 WS_DISABLED 且代码从不启用（rc 482；5V5:2531 注释掉）——权重只能靠 XML 改。
- 软键盘仅在父对象 `m_bSysKeyboardEnabled` 时弹：名称=字符串键盘；标准值/测量值=带符号小数键盘；尺寸/系数=无符号小数键盘。改动写操作日志 `g_opLogFile.SaveLogText(…,5)`。
- 系数键盘：结果 <0 或 >1 时**不写回**（5V5:4127-4130），但手工直接键入不受此限。
- 失焦校验 OnEnKillfocusData（5V5:244-671）：任何一个框失焦都会把 36 个框全部重校一遍。规则：标准值、测量值用 `IsStringPositiveNumerical(s)`（首位允许 ±），尺寸/权重/系数用 `IsStringPositiveNumerical(s, TRUE)`（只允许首位 '+'，即不允许负号）；判定只看字符集（0-9 和 '.'），多个小数点也算合法（DlgOnlineOffset.cpp:114-145）。非法→回填"旧值"（取对话框成员，成员只在 UpdateDlgData 时才更新，所以回填的是上次装载/计算时的值），合法→`atof` 后 `%.3f` 格式化（截成 3 位小数）。

**补偿计算算法**（按钮"补偿计算"，5V5:3018-3055）。记 m_i 测量值、s_i 标准值、e_i 启用、W=size[1]、H=size[0]、w=圆孔权重：

1. 先 `UpdateDlgData(TRUE)`（界面→父对象，含测量值）。
2. 单边角度（度，5V5:3187-3279）：
   - 上边：θ_T = asin(|m0−m1|/W)·180/π，m0<m1 取 +，否则取 −；
   - 下边：θ_B = asin(|m4−m5|/W)·180/π，m4>m5 取 +；
   - 右边：θ_R = asin(|m2−m3|/H)·180/π，m2<m3 取 +；
   - 左边：θ_L = asin(|m6−m7|/H)·180/π，m6>m7 取 +。
   一条边参与当且仅当两点都启用（上 e0∧e1、下 e4∧e5、左 e6∧e7、右 e2∧e3）。θ = 参与边的算术平均，无参与边则 0（5V5:3057-3097）。
3. 旋转修正量（5V5:3360-3374）：取角点 (dx,dy)=(−W/2,−H/2)，θ 转弧度 r，X'=dx·cos r − dy·sin r，Y'=dx·sin r + dy·cos r，ΔX=|X'−dx|，ΔY=|Y'−dy|（恒非负）。
4. 单点补偿（5V5:3453-3710），先把测量值修正成"转正后的边距" c，再与标准值比：
   - X：左上 idx6：c=m6+(θ<0?−ΔX:+ΔX)，x₆=c−s6；左下 idx7：c=m7+(θ>0?−ΔX:+ΔX)，x₇=c−s7；右上 idx2：c=m2+(θ>0?−ΔX:+ΔX)，x₂=s2−c；右下 idx3：c=m3+(θ<0?−ΔX:+ΔX)，x₃=s3−c。
   - Y：左上 idx0：c=m0+(θ<0?−ΔY:+ΔY)，y₀=c−s0；右上 idx1：c=m1+(θ>0?−ΔY:+ΔY)，y₁=c−s1；左下 idx4：c=m4+(θ>0?−ΔY:+ΔY)，y₄=s4−c；右下 idx5：c=m5+(θ<0?−ΔY:+ΔY)，y₅=s5−c。
   - X_edge = mean{x_i | i∈{2,3,6,7} 且 e_i}；Y_edge = mean{y_i | i∈{0,1,4,5} 且 e_i}；集合空则 0（5V5:3099-3185）。注意这里只要单点启用即参与，不要求整条边。
5. 圆孔（5V5:3712-3979）：圆孔旋转修正用 halfShort=|size4−size5|/2、halfLong=(size2+size3)/2，代入第 3 步（dx=−halfLong，dy=−halfShort）得 ΔXc、ΔYc。左 idx11：c=m11+(θ<0?−ΔXc:+ΔXc)，x₁₁=c−s11；右 idx9：c=m9+(θ>0?−ΔXc:+ΔXc)，x₉=s9−c；上 idx8：c=m8+(θ<0?−ΔYc:+ΔYc)，y₈=c−s8；下 idx10：c=m10+(θ>0?−ΔYc:+ΔYc)，y₁₀=s10−c。X_c = −mean{x₁₁(e11), x₉(e9)}，Y_c = −mean{y₈(e8), y₁₀(e10)}（**整体再取负**，5V5:3028-3029）。
6. 融合：X = X_edge·(1−w) + X_c·w，Y 同理（5V5:3033-3034）；θ 不融合。
7. 取反：m_bReverseX/Y/D 为真则对应量乘 −1（5V5:3036-3038）。
8. 写父对象 `m_OnlineOffset.dOffsetX/Y/D` 并以 `%.3f` 显示（5V5:3041-3054）。**对话框计算不乘补偿系数**；运行时 `vcXYDVisionAlign::ExecuteOffset5v5`（vsBaseOnlineOffset.cpp:320-385）重复同一套计算，但只在 4/5 位（分离 8/10 位）平台才融合圆孔，取反之后再乘 dRatioOffset{X,Y,D}；DlgKindAlignSetting_Offset.cpp:3697 显示的总补偿 = 基础补偿 + 系数×dOffset。

### 2 CDlg4V4Offset（旧 8 点版）

只有界面：初始化把所有框写 "0.000"（4V4:822-914），保存/计算全注释。控件 ID 表顺序是 1,2,5,6,3,4,7,8（上/下/右/左各两点，4V4:792-889），注释掉的旧算法按此顺序取下标：Y 用 GetSpcEnable(0..3)、X 用 (4..7)，并且旧 CalcVisionOffsetY 把右上点误写成 `CalcOffsetTopLeftY`（4V4:1090），5V5 已改正为 eRightTop（5V5:3151）。不必复刻。

### 3 对位点设置（自选点）——CDlgAlignCenterSet

由对位参数页"对位点设置"按钮打开（AP:2300-2316），传入位置数 m_nPosNum、是否目标对象相机分离、当前 CAlignPosSet；OK 后回写。按钮只在 4vs4 选"位置1234_自选点"(枚举 12) 且非分离 4 位/分离 8 位、或 5vs5 选"位置12345_自选点"(枚举 5) 且 5/10 位时显示（AP:830-847、2051-2065、2156-2170），且平台位置数 ≥4（分离 ≥8）（AP:364-372）。

**CAlignPosSet**（P.h:1330-1555）：`m_EnableObjectPos[10]`、`m_EnableTargetPos[10]`（缺省仅 0、1 为 TRUE）、`m_eObjectAlignPos`、`m_eObjectAlignAngle`、`m_eTargetAlignPos`、`m_eTargetAlignAngle`（组合框下标，缺省 0）、`m_bOnlyUsedObject/Target`（"仅选择点尺寸检查"，缺省 TRUE）。XML（品种 `AlignPosSet` 节点）：`List_EnableObjectPos/Pos0..Pos9`、`List_EnableTargetPos/Pos0..Pos9`、`eObjectAlignPos`、`eObjectAlignAngle`、`eTargetAlignPos`、`eTargetAlignAngle`、`OnlyUsedObject`、`OnlyUsedTarget`。

**勾选**：对象/目标各显示 nLim 个"位置k"勾选，nLim = 分离 ? posNum/2 : posNum；分离时目标勾选的文字编号从 nLim+1 开始，但内部下标仍 0..nLim−1（ACS:84-126）。

**组合框编码（必须逐位复刻，存的是下标，运行时按同一规则解码）**（ACS:310-494）：设已勾选位置下标升序为 P[0..n−1]，n<2 时两个组合框都空、函数返回 FALSE（此时 GetCurSel=−1 被存盘）。
- 对位位置列表：k=1..2ⁿ−1，第 k−1 项对应子集 {P[i] | k 的第 i 位为 1}；单点显示"位置a"，多点显示"位置abc中点"（编号 = P[i]+1+偏移，目标且分离时偏移 = posNum/2）。
- 线段列表：同样按 k=1..2ⁿ−1 递增扫描，取恰好两位为 1 的 k，依次得到线段 L[0..m−1]，m=n(n−1)/2。例 n=3：k=3→{0,1}，k=5→{0,2}，k=6→{1,2}。
- 对位角度列表：j=1..2ᵐ−1，第 j−1 项为线段子集 {L[t] | j 的第 t 位为 1}；单线"线ab角度"，多线"线ab_线cd_…_平均角度"。
- 垂直中心：n==2 且两点下标对 nCalPos（分离时 posNum/2，否则 posNum）取模后**不是** {0,3}、{0,4}、{1,2}、{1,4} 之一时，两个组合框末尾各追加一项"位置ab垂直中心对位"/"位置ab垂直中心角度"（ACS:448-488），即中心下标 3、角度下标 1。
- 规模：n=2→3(+1) 中心、1(+1) 角度；n=3→7、7；n=4→15、63；n=5→31、1023。
- 装载时已存下标越界则选 0（ACS:518-535、564-582）。

### 4 对位参数页——CDlgKindAlignSetting_AlignParam

品种设置多页对话框 CDlgSysKindAlignSettingEx 的子页（DlgSysKindAlignSettingEx.cpp:351）。所有字段存进当前品种 `CProductData::m_pAlignerParam`（CAlignerParam），由宿主统一 SaveProductDataInfo。

| 控件（rc 文字） | 成员 | CAlignerParam / XML 键（JobConfig/AlignParam/…） | 单位 / 缺省 / 校验 |
|---|---|---|---|
| 目标搜索延时(ms) | m_nSearchDelayTime | SetSearchDelayTime / SearchDelayTime | ms，<0 钳 0（AP:1789-1798） |
| 对象搜索延时(ms) | m_nObjectSearchDelayTime | ObjectSearchDelayTime | 同上 |
| 对象搜索延时2(ms) 勾选 + 框 | m_bEnableObjectSearchDelayTime2 / m_nObjectSearchDelayTime2 | EnableObjectSearchDelayTime2 / ObjectSearchDelayTime2 | 同上 |
| 设定精度类型：产品偏差/平台偏差 | m_nAlignPrecisionType 0/1 | AlignerPrecisionType | 缺省 0；PLC 的 FGAL/FALL 指令 P1 也携带精度类型（vsXYDVisionAlign.cpp:5300-5332） |
| 设定精度 X/Y/θ | m_strAlignerPrecisionX/Y/D | SetAlignerPrecision(CCoordPos) / AlignPrecision/X,Y,D | 内部 mm、度；`m_bChange2um` 时 X/Y 显示 = mm×1000（`%.2f`，PRECISIONXYUNIT=1000、PRECISIONXYDOTNUM=2），θ×1（`%.4f`）并改单位标签为 um；否则 `%.6f`（AP:511-566）；保存时 um 值 ÷1000（AP:406-417）。校验：非负数字串，否则回填，`%.6f` |
| 最多对位次数(次) | m_nAlignerMaxTimes | AlignMaxTime | 钳 [1,50]（AP:1645） |
| 2VS2/3VS3/4VS4/5VS5对位模式 | 组合框 ItemData=枚举值 | Aligner2Vs2Type…Aligner5Vs5Type | 只列 `GetAlignerTypeInfo()` 中 m_bOpenAligner 的类型；仅与平台位置数匹配的那个组合框可见：2vs2=非分离2/分离4，3vs3=3/6，4vs4=4/8，5vs5=5/10 |
| 圆孔位置 | m_comboAlignerCirclePos 下标 | AlignerCirclePos | 选项"位置1..位置N"，N 随位置数（AP:286-350） |
| 圆孔权重系数 | m_strAlignerWeight | AlignerWeight | 缺省 0.8；仅 4vs4 选 8..11（*_Weight）或 5vs5 选 1..4 时显示（AP:792-823）；校验数字串且 |w|≤平台 m_dOffsetMaxX（误用），再钳 [0,1]（AP:2274-2295） |
| 轴移动类型 XYD/XY | m_nAlignMoveType 0/1 | AlignerMoveType | 缺省取品种值；XY 模式下 θ 轴不参与移动（具体由对位工具分片实现，本范围只存值） |
| 对象到目标Mark角度（顺时针为正）+90°/−90°/0° | m_nAlignAngleVerticalMode 0/1/2 | AlignAngleVecticalMode | 缺省 2；运行时目标角 θ_T'=norm(θ_T−90°)（模式 0）或 norm(θ_T+90°)（模式 1），norm 为有符号归一化（vsBaseAlignTool.cpp:41315-41330） |
| 对位偏差方向 X/Y/D 方向取反 | m_bAlignOffsetReverseX/Y/D | AlnOffsetReverseX/Y/D | 平台移动量按轴取反 |
| 对位点设置 | m_AlignPosSet | AlignPosSet（见 §3） | — |

**装载回选**（AP:634-778）：按品种存的枚举值在类型表里找；若该类型已被关闭，则改选第一个开放类型并写回 product（只有 2vs2 分支调用了 `pTotalProduct->SetItem`，3/4/5vs5 改了局部 product 却没写回）。
**生命周期**：`UpdateDlgData(FALSE)` 装载（品种数为 0 时自动建空品种并 SaveTotalProductDataInfo/SaveProductDataInfo，AP:469-481）；`UpdateDlgData(TRUE)` 写当前品种；切换品种时宿主先调 `IsProductChanged` 再 `SavePrevProduct` 写前一品种；`GetDlgTempData` 给"另存"类操作。
**权限**：`eProductAuthorize_AlignToolParamSet` 同时控制"对位精度设置""对位模式设置""对位计算设置"三组（AP:1354-1363）。

### 5 检查模式页——CDlgKindAlignSetting_CheckMode

数据为每个"扩展产品序号"一份 `CAlignCheckInfo`（P.h:738-812；缺省值见 vsAlignToolParam.cpp:47-…，阈值与各距离均 0.01，开关 FALSE，模式 0）。下标 0="标准"，1..N="扩展k"，N=平台 m_nMultiCalibExtensionMaxNum（CM:173-220）。

| 控件 | 字段 | XML（AlignCheckInfo 节点，按扩展序号循环） | 校验 |
|---|---|---|---|
| 输入模式/检查模式 | m_nCheckMode 0/1 | CheckMode | — |
| 搜索距离是否有效 | m_bCheckTargetAndObjectDis | CheckTargetAndObjectDis | — |
| 对象/目标最大距离差(mm) + 开 | m_d{Object,Target}DisThreshold、m_bCheck{Object,Target}Dis | ObjectDisThreshold / TargetDisThreshold、CheckObjectDis / CheckTargetDis | 非负，`%.6f` |
| 对象/目标最大角度差（rc 误标 mm，实为度）+ 开 | m_d{Object,Target}AngleThreshold、m_bCheck{Object,Target}Angle | — | 非负且 ≤360 |

- 界面值先存进 10 个 CStringArray（每槽一个字符串，开关 "%d"、阈值 "%.6f"），保存时把当前组合框槽写入，再把**所有槽**解析回 CAlignCheckInfo（CM:813-869）。
- 角度项可见条件（CM:1018-1022）：(分离且 8 相机 8 位) 或 (非分离 4 相机 4 位) 或 分离 10 位 或 非分离 5 位 或 (非分离 2 位且非拾取非点胶) 或 (分离 4 位且非拾取非点胶)。
- 系统选项 `m_bCheckModeOnly` 为真：装载时强制模式=1、搜索距离有效=开、目标/对象距离检查=开（所有槽），并禁用这些控件（CM:974-998、1220-1254）。
- 运行时语义（vsXYDVisionAlignCheck.cpp:169-232）：输入模式下每次对位都把实测尺寸写成标准尺寸并存盘；检查模式下判定 |实测_i − 标准_i| ≤ 阈值。
- "对象尺寸更新/目标尺寸更新"按钮（CM:1290-1385）：确认框 →`LoadProductDataInfo(m_nPlatformIndex)` →`GetAligner{Object,Target}StdSizeInfo` →把 `m_dNew*Dis0..5`（最近一次拍照尺寸）拷到 `m_d*Dis0..5`（标准）→`SetAlignCheckInfo(checkInfo)` →`PostMessageUpdateAlignerTargetStdSizeInfo`。

### 6 八字对位——CDLGEightShapeAlignSetting

字段：启用八字型对位 `EnableEightShapeAlign`、模式 `EightShapeAlignMode`（0 顺八字 / 1 逆八字）、八字角度 `EightShapeAngle`（度，`%.6f`，允许负号，无范围限制）。显示条件：权限 `eProductAuthorize_EightSharpSet` 且平台选项 `m_bShowEightShapeAlign`（EIGHT:351-363）。运行时（vsBaseAlignTool.cpp:33716-33733）：L_tgt=目标两 Mark 距离、L_obj=对象两 Mark 距离，θ≠0 时 ΔY = (L_tgt − L_obj)/(2·tan θ)（顺八字），逆八字取反；θ=0 时 ΔY=0。

### 7 按区域补偿——CDlgAlignOffsetByAreaSet

从运行信息页打开（DlgVisionRunAlignInfo.cpp:3265-3283），模态，打开期间接管对位器显示并开启位置 0、1 相机连续采集（AREA:435-514；停止时只停位置 0）。
- 品种参数 `AlignOffsetByAera`（P.h:1053-1077，XML `AlignOffsetByArea/Enable, AreaRowNum, AreaColNum, SearchStartX, SearchStartY, SearchWidth, SearchHeight, SearchType`，vsBaseVisionAlign.cpp:26189-26199）：启用、行、列、搜索类型（0 对象定位 / 1 目标定位）、搜索区域起点与宽高（像素）。结构缺省起点 (10,10)、300×300，对话框缺省起点 (0,0)。
- 系统选项 `AlignOffsetByAreaGui`（SystemOptionConfig.h:60-72）：正常线宽 1、高亮线宽 2、正常色 RGB(0,0,255)、高亮色 RGB(255,170,0)。
- 分区：区宽 w=W/列，区高 h=H/行；第 r 行第 c 列的区号 = r·列 + c（0 起），矩形 (x0+c·w, y0+r·h, w, h)（AREA:271-286）。
- 约束：行、列 ≠0；行×列 ≤25；宽、高 >10；线宽 ≠0（AREA:629-821）。
- OK：写品种参数并同步到 `m_pAlignerTool->GetProductAlignerParam()`（AREA:387），再 SaveProductDataInfo + SaveSystemOption。
- 运行时（vsXYDVisionAlign.cpp:33852-33880）：仅非分离 2 位平台生效；取对象（类型 0）或目标（类型 1）两个 Mark 图像坐标中点，查落在哪个区 → 该区号直接作为"补偿索引""下料补偿索引"（即选 DlgKindAlignSetting_Offset 里的补偿 n）。

### 8 十字 / 显示设置——CDlgCrossSetting

宿主 CDlgSearchGrapchSetting 建目标、对象两页，OK 时各自 `UpdateDlgdata(TRUE)` 并取 m_Cross（DlgSearchGrapchSetting.cpp:72-141）。`SearchResultCrossSize`（SystemOptionConfig.h:22-57）：十字线宽 1、线长 100（像素）、颜色绿、旋转 0；训练矩形线宽 1、蓝；其他图形线宽 1、蓝；主界面显示 TRUE、显示其他图形 FALSE、显示训练矩形 FALSE。单选 0/1/2/3 = 红/绿/蓝/自定义，装载时按 RGB 精确比较反推；样式单选 0=正十字（rotation 0）、1=斜十字（rotation 45）。钳位：线宽 [1,5]、线长 [1,20000]。纯显示参数，与协议无关。

## 接口与调用关系

- 本范围调用：`CDlgOnlineOffset::IsStringPositiveNumerical / m_bSysKeyboardEnabled / m_OnlineOffset`（DlgOnlineOffset.cpp）；`g_opLogFile.SaveLogText`（LogFileSave）；`vcKeyboard / CKeyBoard` 各键盘；`vcBaseVisionAlign::GetTotalProuductData / SaveProductDataInfo / SaveTotalProductDataInfo / LoadProductDataInfo / GetAlignerTypeInfo / GetPlatformOptionInfo / GetVSconfig / SetPosDisplay / GrabPosCamera / FreezePosCamera / FreezeAllCameras / UpdateDisplayImage / GetAligner{Object,Target}StdSizeInfo / SetAlignCheckInfo / PostMessageUpdateAlignerTargetStdSizeInfo`；`m_pSystempOptionConfig->SaveSystemOption`；`CAlignerParam` 的各 Get/Set（vsAlignTool10/vsAlignToolParam.cpp）；`CVisionASMConfig::GetCheckedByItem`（权限）；`CDlgAlignCenterSet`（由 AP 调）。
- 调用本范围：CDlgOnlineOffset（DlgOnlineOffset.cpp:64-111）→ CDlg4V4Offset / CDlg5V5Offset；CDlgSysKindAlignSettingEx（DlgSysKindAlignSettingEx.cpp:329-382）→ Offset / CheckMode / AlignParam / EightShape 子页；CDlgSysKindAlignSetting.cpp:10360 也模态弹八字对话框；CDlgVisionRunAlignInfo.cpp:3265 → CDlgAlignOffsetByAreaSet；CDlgSearchGrapchSetting.cpp:72-184 → CDlgCrossSetting；AP:2307 → CDlgAlignCenterSet。
- 运行时使用这些参数：vsBaseOnlineOffset.cpp:320-971（实时补偿的同构实现）、vsXYDVisionAlign.cpp:33852（分区补偿）、vsXYDVisionAlignCheck.cpp（尺寸检查）、vsBaseAlignTool.cpp:33716 / 41315（八字、垂直角度）。

## 复刻要点

1. **实时补偿公式逐字复刻**：边/角度索引表、符号判断（`<`/`>` 严格比较，θ=0 时 ΔX=ΔY=0 不影响）、ΔX/ΔY 取绝对值、边角度要求两点都启用而 XY 只要单点启用、圆孔结果整体取负、权重线性融合、先取反后乘系数（运行时）。圆孔旋转量的"长半=(上+下)/2、短半=|左−右|/2 且长半当作 x"这一怪异用法也要照抄，否则数值对不上。
2. 角度单位一律度，asin 后 ×180/π；M_PI 取 3.14159265358979323846。|Δm|>边长时 asin 得 NaN，原系统不拦——复刻时可加拦截但需记录与原行为差异。
3. 所有显示格式化：补偿界面 `%.3f`（失焦时会把输入**截成 3 位小数存回**），精度/阈值/权重 `%.6f`，um 模式 X/Y `%.2f`、θ `%.4f`。界面格式化即改变存储值，复刻需保持相同舍入（printf 四舍五入）。
4. 对位点组合框下标编码（§3）必须完全一致，包括垂直中心项追加在末尾、禁用对 {0,3}{0,4}{1,2}{1,4}、越界回 0、n<2 时存 −1。
5. 分区补偿区号 = 行优先 r·cols+c，且区号直接当补偿表索引；上限 25。
6. 默认值：精度类型 0、最多对位次数 1（范围 1~50）、垂直模式 2（0°）、权重 0.8、检查阈值 0.01、补偿系数构造 0.7 但 XML 缺省读 1。
7. 检查模式"输入模式"会每拍覆盖标准尺寸并存盘；"尺寸更新"按钮=把最近一次实测设为标准。
8. 八字：ΔY=(L_tgt−L_obj)/(2tanθ)，模式 1 反号，θ 用度。
9. 垂直角度修正：模式 0 目标角 −90°，模式 1 +90°，均做有符号归一化（−180,180]。
10. 本范围不直接读写 PLC 寄存器；唯一与协议相关的是精度类型（FGAL/FALL 的 P1）与按区域/实时补偿最终叠加进对位输出量。

## 疑点与缺陷

1. **圆孔旋转修正维度混用**（5V5:3782-3798，运行时 vsBaseOnlineOffset.cpp:865 同构）：x 方向用 (上+下)/2（是孔到上下边距之和的一半，不是偏心量），y 方向用 |左−右|/2；两个 if 分支计算相同（加法交换律），疑似原意为 (左−右)/2 与 (上−下)/2。
2. **X 系数失焦校验回填错**（5V5:639）：非法时 `SetDlgItemText(IDC_EDIT_X_RATIO, strVal)` 写回的是非法串本身而非旧值。
3. 圆孔权重框 rc 为 WS_DISABLED 且无启用代码，权重在界面不可改（rc 482、5V5:2531 注释）。"清空测量值"按钮的消息映射被注释（5V5:192），按钮无反应；"保存标准值"按钮 rc 隐藏且禁用。
4. `CheckValueValid` 是空壳，且访问 `m_dSpcVal[12]` 等越界下标（5V5:4210-4215），父对话框 OK 时会调用。
5. 补偿系数构造缺省 0.7，XML 缺键缺省 1（vsBaseVisionAlign.cpp:21972）；对话框计算结果不乘系数，与运行时实际补偿量不同，界面显示的"补偿值"≠下发量。
6. 测量区静态标签缺省文字错位（rc 469-480：idx4 标 X3 与 idx3 重复）；虽被 UpdateMearsureName 用名称覆盖。
7. CDlg4V4Offset：在 4/8 位平台作为唯一页显示，但计算、保存全注释（4V4:733-773、978-1372）——4 位非分离平台界面上无法算补偿；m_bShowRemarkInfo 未初始化；头文件声明的十几个 Calc* 无定义。
8. `IsStringPositiveNumerical` 只校字符集：`1.2.3`、`+`、`.` 都判合法，`atof` 后成 1.2 / 0。
9. AP：X/Y/D 精度编辑框没有 ON_EN_KILLFOCUS 映射（AP:92-104），只有走软键盘才校验；直接键入负数可存盘。
10. AP：`OnSetfocusEditObjectSearchDelayTime2` 末尾调用的是 `OnEnKillfocusEditObjectSearchDelayTime`（AP:1785），延时 2 的负数钳位不生效。
11. AP：权重校验用 `IsStringOverMaxX`（与平台 X 最大补偿比较，AP:2274），语义错误；之后又钳 [0,1]。
12. AP：类型兜底只有 2vs2 写回品种（AP:661-662），3/4/5vs5 改了局部变量后丢弃；`SelectString(nFind−1, …)` 依赖"从 nFind−1 之后找"的语义，nFind=0 时传 −1 等价全表找，结果正确但写法脆弱。
13. AP：各 OnCbnSelchange 中"旧值 vs 新值"比较的是**下标**与**枚举值**（AP:1906、1998、2103、2207），日志判定不可靠。
14. AP：IsProductChanged 重复比较精度类型两次（AP:1077-1085）；um 模式下 KillFocus 仍按 `%.6f` 格式化，与装载时 `%.2f` 不一致。
15. CM：组合框"扩展产品序号"没有 SELCHANGE 处理（h:73 声明无定义、消息映射无项），切换序号不刷新界面，保存时会把当前显示值写入新选的槽——多扩展场景下参数串槽。
16. CM：`GetDlgTempData` 把四个检查开关都从 `m_saMult_CheckMode` 取（CM:1166-1169），应分别取 CheckTargetDisThre 等数组。
17. CM：尺寸更新按钮调用 `LoadProductDataInfo(m_nPlatformIndex)`（CM:1311、1364），把平台号当品种号传入，疑似错误；且结果只 SetAlignCheckInfo 到对位器、不经品种对话框保存（相关保存代码注释掉）。
18. CM：rc 把角度阈值标成"(mm)"（rc 257-258），实为度。
19. ACS：`OnBnClickedChkOnlyUsed*` 手动翻转成员后又被 UpdateData(TRUE) 覆盖，属无效代码；n≥6 时角度组合项数 2^15−1 起爆炸式增长（位置上限 10 → 2^45），UI 实际只允许 ≤5 个可见位置才可用。
20. AREA：停止采集只循环 i<1（位置 0），启动循环 i<2（AREA:443 vs 480）；对话框与结构体缺省起点不一致（0 vs 10）；行列编辑非数字时 DDX 弹 MFC 警告框。
21. CROSS：`OnCtlColor` 每次重绘 `CreateSolidBrush` 不释放，GDI 句柄泄漏（CROSS:322、333、344）；OK 本身不收数据，依赖父页。
22. EIGHT：`OnBnClickedCancel` 连调 `CDialog::OnCancel` 与 `CDialogEx::OnCancel`（EIGHT:90-91）；八字角度无范围检查，θ=90° 时 tanθ 极大使 ΔY≈0，θ 极小时放大误差。
