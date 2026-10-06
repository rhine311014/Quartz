# ui-align-03 对位/品种设置对话框：设置页容器、目标模板页、旧版单页设置（死代码）、视图页声明

> 范围：`VisionASM10/DlgSysKindAlignSetting.cpp`（dead，1–10458 全读）、`DlgSysKindAlignSettingEx.h/.cpp`、`DlgSysKindAlignTarget.h/.cpp`、`DlgSysKindAlignView.h`。全部 UTF-8 BOM，无 GBK 文件。
> 结论标注格式：`文件名:行号`（省略 `VisionASM10/` 前缀）。

## 覆盖清单

### 头文件声明

DlgSysKindAlignSettingEx.h（87 行）

| 类::函数 / 定义 | 行 | 说明 |
|---|---|---|
| `class CDlgSysKindAlignSettingEx : CDialogEx` | 15-87 | "对位设置"Tab 容器，IDD=IDD_SYS_KIND_ALIGN_SETTING_TAB（:24） |
| 前置声明 CDlgSysKind / CDlgKindAlignSetting_Offset / _AlignParam / _CheckMode / CDLGEightShapeAlignSetting / CCDlgWeldInfo / CDlgBendSetting | 6-13 | 6 个子页类型（PCB 已注释 :10） |
| `CDlgSysKindAlignSettingEx::CDlgSysKindAlignSettingEx` / `~CDlgSysKindAlignSettingEx` | 20-21 | 构造/析构 |
| `CDlgSysKindAlignSettingEx::DoDataExchange` | 27 | DDX |
| 成员 m_pParent / m_pParentKind / m_nPlatformIndex / m_nPrevProductIdx / m_nCurProductIdx / m_nPrevPlatformIdx / m_bSysKeyboardEnabled / m_tabKindAlignSetting | 31-45 | 主窗、品种窗、平台与产品索引、软键盘开关、Tab |
| `CDlgSysKindAlignSettingEx::EnableSysKeyboard`（内联） | 42 | 设软键盘开关 |
| `CDlgSysKindAlignSettingEx::OnInitDialog` / `PreTranslateMessage` / `UpdateDialogLanguage` | 46-49 | — |
| 子页指针 m_dlgKindAlignSetting_Offset / _CheckMode / _AlignParam / _WeldInfo / _BendSetting / _EightShapeAlignSetting | 51-57 | 6 子页 |
| `CDlgSysKindAlignSettingEx::OnTcnSelchangeTabKindAlignSetting` / `InitDlgItem` / `UpdateDlgItem` / `MoveDlgItem` | 59-63 | — |
| `CDlgSysKindAlignSettingEx::SavePrevProduct` / `IsProductChanged` / `OnPlatformChange` / `UpdateDlgData` / `GetDlgTempData` / `DestroyWindow` | 65-74 | 数据生命周期 |
| `CDlgSysKindAlignSettingEx::OnBnClickedRadioParam` / m_nRadioParam / m_nFunctionNum / m_vbFunctionShow / `InitBtnLayout` / `UpDateRadioShow` / m_pMainLayout | 77-85 | 功能单选与布局 |

DlgSysKindAlignTarget.h（131 行）

| 类::函数 / 定义 | 行 | 说明 |
|---|---|---|
| `class CDlgSysKindAlignTarget : CDialog` | 11-131 | 目标模板页，IDD=IDD_SYS_KIND_ALIGN_TARGET（:20） |
| `CDlgSysKindAlignTarget::CDlgSysKindAlignTarget` / `~CDlgSysKindAlignTarget` | 16-17 | — |
| 成员 m_themeHelper / m_pParent / m_pParentKind / m_TargetmultiMarkMode / m_vvpTargetGuiDisplay / m_vpLabelPos / m_pCurTargetViewLayout | 24-33 | 多标记点模式结构、10×5 显示格、位置标签、布局 |
| 成员 m_nPlatformIndex / m_nPrevProductIdx / m_nCurProductIdx / m_nPrevPlatformIdx / m_strModuleDir / m_bProdPatternChanged / m_bProdNameChanged / m_bProdNewCreate / m_bCalibInfoChanged | 35-46 | 索引与修改标志 |
| 成员 m_psaSysInfoStrings / m_bSysKeyboardEnabled / m_ctrlKeyboard / m_bKillFocusEnabled | 51-54 | 系统选项 |
| `CDlgSysKindAlignTarget::UpdateDlgData` / `GetDlgTempData` / `InitDlgItem` / `MoveDlgItem` | 57-60 | — |
| `CDlgSysKindAlignTarget::SavePrevProduct` / `IsProductChanged` / `IsSearchToolSelected` / `UpdateDialogLanguage` | 63-66 | — |
| `CDlgSysKindAlignTarget::AdjustDisplayShow` / `UpdateDisplayShow` / `EnableWindowByAuthorizeset` / `UpdateTargetViewLayout` / `UpdateAlignControl` | 68-73 | 显示与布局 |
| `CDlgSysKindAlignTarget::EnableSysKeyboard` / `SetSysInfoStringsRef`（内联） | 75-76 | — |
| `CDlgSysKindAlignTarget::DoDataExchange` | 82 | — |
| DDX 变量 m_nTargetCandidateEnable / m_nTargetCandidateSync / m_bTargetCandidateOffsetEnable1..4 / m_labelPos0..9 / m_comboMultiMark / m_nTargetMultiMark | 89-107 | 页面参数 |
| `CDlgSysKindAlignTarget::OnInitDialog` / `DestroyWindow` / `PreTranslateMessage` / `OnSize` | 110-114 | — |
| `CDlgSysKindAlignTarget::OnGuiDisplayDblClk` / `OnGuiDisplayMenuCustom1` / `OnGuiDisplayMenuCustom2` / `OnGuiDisplayMenuCustom3` | 115-118 | 模板格交互 |
| `CDlgSysKindAlignTarget::OnPlatformChange` / `OnBnClickedRadioTargetcSearchModeChange` / `OnBnClickedRadioTargetcSearchSyncChange` / `OnBnClickedCheckAlignerTargetcOffsetEnable1..4` / `OnCbnSelchangeComboTargetMultiMark` | 120-129 | 控件消息 |

DlgSysKindAlignView.h（268 行，只有声明；实现在 DlgSysKindAlignView.cpp，属其他分片）

| 类::函数 / 定义 | 行 | 说明 |
|---|---|---|
| `#define WM_HOTKEY_CTL_P WM_USER+6000` | 10 | 热键消息号（Ctrl+P 类） |
| `class CDlgSysKindAlignView : CDialog`，IDD=IDD_SYS_KIND_ALIGN_VIEW | 15-268 | 产品（品种）列表/切换/拷贝页 |
| 保护成员：m_vpLabelPos、m_vpTargetGuiDisplay、m_vpObjectGuiDisplay、m_vvpObjectGuiDisplay、m_vvpTargetGuiDisplay、m_vvpGuiSelectRect、m_vpObjectPatSel、m_vpTargetPatSel、m_strModuleDir、四个修改标志、系统选项、m_fontChangeProduct | 28-54 | — |
| `CDlgSysKindAlignView::UpdateDlgData` / `InitDlgItem` / `MoveDlgItem` / `UpdateProductListDisplay` / `IsStringNumerical` | 57-64 | — |
| `CDlgSysKindAlignView::CreateDirectoryPro` / `ClearDirectoryPro` / `RemoveDirectoryPro` / `RenameDirecotryPro` | 73-76 | 目录工具 |
| `CDlgSysKindAlignView::SavePrevProduct` / `SaveSearchToolInfo` / `SaveSearchToolInfo_Platform` | 78-80 | 保存上一产品、模板库 |
| 公有索引 m_nPlatformIndex / m_nPrevProductIdx / m_nCurProductIdx / m_nOldProductIdx / m_nPrevPlatformIdx / m_nSrcProductIndex / m_nDstProductIndex；m_pParent / m_pParentKind / m_vpTotalProductData / m_pCurViewLayout | 84-95 | 其他页都从这里取平台/产品索引 |
| `CDlgSysKindAlignView::UpdateDlgTempData` / `EnableSysKeyboard` / `SetSysInfoStringsRef` | 98-100 | — |
| `CDlgSysKindAlignView::OnMyOK` / `OnMyCancel` / `CancelProductChange` / `SetCurProductIndex(int,bool bToastInfo=true,bool bSaveProduct=true)` / `CheckMemUseRateWarning` / `CheckDiskUseRateWarning` | 103-108 | 确认/取消、切换产品、资源告警 |
| `CDlgSysKindAlignView::SetProductListSelect` / `ResetProductChangeStatus` / `RestoreProductModify` / `FreePreProductMem` / `GetProductChangeTipText` / `SetCurPlatformIndex` | 110-117 | — |
| `CDlgSysKindAlignView::IsProductChanged` / `IsSearchToolSelected` / `UpdateDialogLanguage` / `SaveSearchTool` | 118-121 | — |
| `CDlgSysKindAlignView::CopyXMLDataFile`（2 重载）/ `CopyCalibXMLDataFile`（2 重载） | 125-129 | 拷产品时同拷 SearchData.xml / Camera.xml |
| `CDlgSysKindAlignView::ClipMouseCursor` / `LoadSearchToolInfo` / `LoadSearchToolInfo_Platform` / `UpdateDlgByAuthorize` / `UpdateViewLayout` / `UpdateAlignControl` | 131-137 | — |
| 下拉/列表 m_comboProductSrcFa/DstFa、m_listctrlProductFa/m_listctrlProduct、m_comboProductSrc/Dst；名字串 m_strCurProductNameFa 等；m_nSrcProductIndexFa / m_nDstProductIndexFa | 145-166 | 大小产品两级列表 |
| m_labelPos0..9 | 179-188 | — |
| `CDlgSysKindAlignView::OnInitDialog` / `DestroyWindow` / `OnOK` / `OnCancel` / `PreTranslateMessage` | 192-196 | — |
| `CDlgSysKindAlignView::OnGuiDisplayDblClk` / `OnClickListProduct` / `OnRClickListProduct` / `OnSize` / `OnPlatformChange` / `OnClose` | 199-209 | — |
| `CDlgSysKindAlignView::OnBnClickedBtnCopyProductData` / `OnCbnSelchangeComboProductSrc` / `OnCbnSelchangeComboProductDst` / `OnClickListProductFa` / `OnRClickListProductFa` / `OnCbnSelchangeComboProductSrcFa` / `OnCbnSelchangeComboProductDstFa` / `OnBnClickedBtnCopyProductDataFa` | 210-221 | 拷贝产品（小/大） |
| `CDlgSysKindAlignView::OnBnClickedButtonClearProduct(int nIndex,BOOL bConfirm=TRUE)` / `OnBnClickedButtonClearProductPre` / `ClearProductData(int,int,BOOL)` / `CopyProductData` / `CopyProductCalibData` / `MulitWS_CopyProductData` / `MulitWS_CopyProductCalibData` | 228-235 | 清空/拷贝产品（含多工位） |
| m_bShowProductList / m_bEnableProductList；`OnNMCustomdrawListProductFa` / `OnNMCustomdrawListProduct`；m_bCopyChanged / m_bIfBigProduct | 237-242 | — |
| `CDlgSysKindAlignView::OnBnClickedWSCopy` / `CopySearchTool(nWS_Src,nWS_Tar,6 个 BOOL,CString&)` / `CopyJobFaFunc` / `MulitWSCopyJobFaFunc` / `SetProdPatternChanged`（内联） | 243-250 | 工位间整体拷模板 |
| `CDlgSysKindAlignView::GetAuthorizeManagement` / `ShowModelDlg(nShowTarget,bStandard,nSIndex,nCIndex)` | 252-253 | 模板界面权限、打开模板制作对话框（1 目标/0 对象；是否基准；基准号；候补号） |
| m_bShowTarget/EnableTarget、Object、VirtualObject、CalibTarget、Inspect 共 10 个权限布尔 | 258-267 | 各模板页显示/使能权限 |

### DlgSysKindAlignSettingEx.cpp（873 行，编入工程）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `CDlgSysKindAlignSettingEx::CDlgSysKindAlignSettingEx` | 21-38 | 构造：索引清零、6 个子页指针置 NULL（m_pMainLayout 未初始化） |
| `CDlgSysKindAlignSettingEx::~CDlgSysKindAlignSettingEx` | 40-89 | 析构：delete 6 子页与 m_pMainLayout |
| `CDlgSysKindAlignSettingEx::DoDataExchange` | 91-97 | 绑定 Tab 控件与功能单选组 m_nRadioParam |
| `CDlgSysKindAlignSettingEx::OnInitDialog` | 114-126 | 取 View 平台号→InitDlgItem→语言→UpdateDlgData(FALSE) |
| `CDlgSysKindAlignSettingEx::PreTranslateMessage` | 129-136 | 吞掉 Alt+F4 / Esc / Enter |
| `CDlgSysKindAlignSettingEx::UpdateDialogLanguage` | 138-198 | LoadWindowRes("IDD_SYS_KIND_ALIGN_SETTING_TAB")（其余旧 XML 代码注释） |
| `CDlgSysKindAlignSettingEx::OnTcnSelchangeTabKindAlignSetting` | 200-205 | 转 UpdateDlgItem（Tab 已不插页，实际由单选驱动） |
| `CDlgSysKindAlignSettingEx::UpdateDlgItem` | 207-299 | 按 m_nRadioParam(0..5) 只显示对应子页 |
| `CDlgSysKindAlignSettingEx::InitDlgItem` | 301-404 | new 6 个子页并 Create 到 Tab 客户区（右缩 3px） |
| `CDlgSysKindAlignSettingEx::InitBtnLayout` | 406-426 | UpDateRadioShow 后用横向布局排 6 个单选（80×25），总宽 n×80+20 |
| `CDlgSysKindAlignSettingEx::MoveDlgItem` | 428-449 | 同步平台号，转发 MoveDlgItem 给补偿/检查/对位三页 |
| `CDlgSysKindAlignSettingEx::SavePrevProduct` | 451-495 | 依次调 6 个子页 SavePrevProduct，&& 短路累计结果 |
| `CDlgSysKindAlignSettingEx::IsProductChanged` | 497-545 | 任一子页 IsProductChanged 为真即真 |
| `CDlgSysKindAlignSettingEx::OnPlatformChange` | 547-591 | 同步平台/产品索引，转发 6 子页，InitBtnLayout |
| `CDlgSysKindAlignSettingEx::UpdateDlgData` | 593-677 | FALSE 时把当前产品索引压给子页再转发；TRUE 直接转发；最后 InitBtnLayout |
| `CDlgSysKindAlignSettingEx::GetDlgTempData` | 679-720 | 转发 6 子页 GetDlgTempData（View 侧调用已注释） |
| `CDlgSysKindAlignSettingEx::DestroyWindow` | 722-762 | delete 6 个子页 |
| `CDlgSysKindAlignSettingEx::OnBnClickedRadioParam` | 772-788 | UpdateData 后 UpdateDlgItem 切页 |
| `CDlgSysKindAlignSettingEx::UpDateRadioShow` | 790-872 | 权限树×平台选项决定 6 个功能单选显隐，选中项被隐藏则改选第一个可见项，统计可见数 |
| 消息映射 BEGIN_MESSAGE_MAP | 100-108 | Tab 切换 + 6 个功能单选共用 OnBnClickedRadioParam |
| （注释）UpdateJobsName | 764-770 | 已注释 |

### DlgSysKindAlignTarget.cpp（1594 行，编入工程）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `CDlgSysKindAlignTarget::CDlgSysKindAlignTarget` | 23-50 | 构造：DDX 变量清零、标志 FALSE、布局指针 NULL |
| `CDlgSysKindAlignTarget::~CDlgSysKindAlignTarget` | 52-55 | 析构：DestroyWindow |
| `CDlgSysKindAlignTarget::DoDataExchange` | 57-80 | 绑定候选搜索/成对搜索单选、候选1..4 有效勾选、位置标签 0..9、多标记点下拉 |
| `CDlgSysKindAlignTarget::OnInitDialog` | 105-125 | 取模块目录与平台号→语言→InitDlgItem→布局→UpdateDlgData(FALSE) |
| `CDlgSysKindAlignTarget::InitDlgItem` | 129-198 | 创建 10×5=50 个 scGuiDisplay（右键菜单 3 项）、多标记下拉 3 项、按位置数显隐 |
| `CDlgSysKindAlignTarget::MoveDlgItem` | 201-220 | UpdateDisplayShow + 焦点归还父窗 |
| `CDlgSysKindAlignTarget::UpdateDlgData` | 222-373 | TRUE：写候选/成对/多标记/候选有效到当前产品；FALSE：读回并加载 50 格模板图 |
| `CDlgSysKindAlignTarget::GetDlgTempData` | 376-423 | 把 4 类参数写进调用方 product |
| `CDlgSysKindAlignTarget::UpdateDialogLanguage` | 425-428 | LoadWindowRes("IDD_SYS_KIND_ALIGN_TARGET") |
| `CDlgSysKindAlignTarget::IsProductChanged` | 430-540 | 模板已改 / 产品 TargetSearchToolChanged / 4 类参数任一不同即真；副作用 SetCurProductIndex |
| `CDlgSysKindAlignTarget::IsSearchToolSelected` | 542-582 | 按工具类型查 DlgSearchToolInfo 映射的 second.second（未找到默认 TRUE） |
| `CDlgSysKindAlignTarget::SavePrevProduct` | 584-639 | 把 4 类参数写回上一平台的上一产品，清 m_bProdPatternChanged |
| `CDlgSysKindAlignTarget::OnGuiDisplayMenuCustom1` | 653-742 | 右键"清空定位工具"：确认→清曝光参数→DeleteRepoAlnTargetSearchTool→标记已改 |
| `CDlgSysKindAlignTarget::OnGuiDisplayMenuCustom2` | 744-809 | 右键"拷贝定位工具到..."：CDlgSearchToolCopyPos→DlgSysKind::ExeCopyPatternFunc |
| `CDlgSysKindAlignTarget::OnGuiDisplayMenuCustom3` | 811-968 | 右键"获取模板库定位工具"：内存/磁盘守卫→SetRepoAlnTargetSearchTool→曝光→显示→标记已改 |
| `CDlgSysKindAlignTarget::OnGuiDisplayDblClk` | 971-1136 | 双击格子：磁盘守卫(仅新建)→CDlgSearch 训练/编辑模板→回写工具与曝光→显示→标记已改 |
| `CDlgSysKindAlignTarget::OnPlatformChange` | 1138-1158 | MoveDlgItem→布局→UpdateDlgData(FALSE)→同步索引 |
| `CDlgSysKindAlignTarget::DestroyWindow` | 1161-1183 | delete 50 个显示控件与布局 |
| `CDlgSysKindAlignTarget::OnSize` | 1186-1201 | 布局 OnSize + UpdateAlignControl |
| `CDlgSysKindAlignTarget::PreTranslateMessage` | 1204-1212 | 吞掉 Alt+F4 / Esc / Enter |
| `CDlgSysKindAlignTarget::OnBnClickedRadioTargetcSearchModeChange` | 1215-1229 | 候选搜索 关/开 变化记日志 |
| `CDlgSysKindAlignTarget::OnBnClickedRadioTargetcSearchSyncChange` | 1231-1244 | 成对搜索 关/开 变化记日志 |
| `CDlgSysKindAlignTarget::OnBnClickedCheckAlignerTargetcOffsetEnable1` | 1246-1259 | 候选1 有效勾选记日志 |
| `CDlgSysKindAlignTarget::OnBnClickedCheckAlignerTargetcOffsetEnable2` | 1262-1275 | 候选2 有效勾选记日志 |
| `CDlgSysKindAlignTarget::OnBnClickedCheckAlignerTargetcOffsetEnable3` | 1278-1291 | 候选3 有效勾选记日志 |
| `CDlgSysKindAlignTarget::OnBnClickedCheckAlignerTargetcOffsetEnable4` | 1294-1307 | 候选4 有效勾选记日志 |
| `CDlgSysKindAlignTarget::EnableWindowByAuthorizeset` | 1309-1327 | 遍历子窗使能；多标记点两控件还受 m_bShowMultiMarkMode 控制 |
| `CDlgSysKindAlignTarget::AdjustDisplayShow` | 1329-1395 | bEqual? 只显示第 nPosNum-1 个位置 : 显示前 nPosNum 个位置的标签/图格/勾选 |
| `CDlgSysKindAlignTarget::OnCbnSelchangeComboTargetMultiMark` | 1397-1402 | UpdateData + UpdateDisplayShow |
| `CDlgSysKindAlignTarget::UpdateDisplayShow` | 1404-1427 | 多标记 Mode1/2：分离相机显示第 N/2 位置，否则只显示位置0；否则显示全部 N 个位置 |
| `CDlgSysKindAlignTarget::UpdateTargetViewLayout` | 1429-1561 | 左参数列(210px)+分隔+右 10 列×(标签/基准/候选1..4) 网格布局 |
| `CDlgSysKindAlignTarget::UpdateAlignControl` | 1563-1594 | 把候选有效勾选框夹在相邻两行标题之间，并把多标记下拉垂直居中到其标签 |
| 消息映射 BEGIN_MESSAGE_MAP | 83-99 | 显示控件双击/3 个自定义菜单、OnSize、单选/勾选/下拉 |
| （注释）OnButtonNewProduct / OnBtnCloneProduct | 641-649 | 已注释 |

### DlgSysKindAlignSetting.cpp（10458 行，**dead：未编入 VisionASM.vcxproj**）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `CDlgSysKindAlignSetting::CDlgSysKindAlignSetting` | 29-270 | 构造：全部 DDX 字符串/开关缺省值（见"旧版字段表"） |
| `CDlgSysKindAlignSetting::~CDlgSysKindAlignSetting` | 272-275 | 析构：DestroyWindow |
| `CDlgSysKindAlignSetting::DoDataExchange` | 277-385 | DDX：精度/补偿/下料补偿/次数/延时/检查模式/目标补偿/权重/扩展号/阈值 等控件绑定（见字段表） |
| `CDlgSysKindAlignSetting::OnInitDialog` | 562-622 | 取 View 的平台号与当前产品名→InitDlgItem→语言→UpdateDlgData(FALSE)；焦点给精度组，返回 FALSE |
| `CDlgSysKindAlignSetting::InitDlgItem` | 627-1019 | 按 AlignerTypeInfo(m_bOpenAligner) 填 2v2/3v3/4v4 下拉(ItemData=枚举值)；圆心/移动/坐标类型/补偿6..25/下料1..25 下拉；按平台显隐 |
| `CDlgSysKindAlignSetting::MoveDlgItem` | 1021-1243 | 大小产品时显示两个标定名框，否则把 FA 框拉宽隐藏子框；重复 2v2/3v3/4v4/焊接/折弯/八字/备注/检查模式显隐 |
| `CDlgSysKindAlignSetting::CheckDlgData` | 1245-1251 | 最大对位次数钳位到 [1,10]（无人调用） |
| `CDlgSysKindAlignSetting::UpdateDlgData` | 1253-2580 | 核心：TRUE=界面→CProductData 全字段写回；FALSE=产品→界面（含 um 换算、对位类型回选与回退、检查信息分扩展号展开） |
| `CDlgSysKindAlignSetting::UpdateCalibDlgData` | 2583-2616 | 仅刷新"三位序号+竖线+名称"格式的大/小标定名 |
| `CDlgSysKindAlignSetting::GetDlgTempData` | 2619-2961 | 把界面值写进调用方给的 product（不 SetItem）；检查信息四个开关误取 m_saMult_CheckMode |
| `CDlgSysKindAlignSetting::UpdateStatusBar` | 2963-2968 | 空函数（状态栏代码已注释） |
| `CDlgSysKindAlignSetting::UpdateProductListDisplay` | 2970-2996 | 空函数（产品列表移到 View） |
| `CDlgSysKindAlignSetting::UpdateDialogLanguage` | 2998-3001 | LoadWindowRes("IDD_SYS_KIND_ALIGN_SETTING") |
| `CDlgSysKindAlignSetting::GetNewDefName` | 3003-3037 | 直接返回 "------"；后续 Job%d 唯一名逻辑不可达 |
| `CDlgSysKindAlignSetting::IsNameUnique` | 3039-3056 | 恒返回 TRUE（实现全注释） |
| `CDlgSysKindAlignSetting::ShowTipSysKeyboard` | 3058-3103 | 双击补偿备注静态框(TIP1..6)弹标准键盘改备注；TIP6 对应 下拉选中号+5 |
| `CDlgSysKindAlignSetting::IsNameLegal` | 3105-3123 | 名称非空且不与本平台任何产品重名 |
| `CDlgSysKindAlignSetting::IsCalibratedInfosEqual` | 3125-3141 | 两组 CCalibratedInfo* 逐个 operator== 比较 |
| `CDlgSysKindAlignSetting::IsProductChanged` | 3143-3902 | 逐字段比较界面值与上一产品（含 um 换算、DBL_EPSILON 比阈值）；副作用：SetCurProductIndex、回写 m_saMult_* |
| `CDlgSysKindAlignSetting::IsStringNumerical` | 3904-3926 | 允许 0-9 . 及首位 +/- |
| `CDlgSysKindAlignSetting::IsStringOverMaxX` | 3928-3942 | abs(值) > 平台选项 m_dOffsetMaxX 即超限 |
| `CDlgSysKindAlignSetting::IsStringOverMaxY` | 3943-3957 | abs(值) > m_dOffsetMaxY |
| `CDlgSysKindAlignSetting::IsStringOverMaxD` | 3958-3972 | abs(值) > m_dOffsetMaxD |
| `CDlgSysKindAlignSetting::IsStringPositiveNumerical` | 3974-3996 | 允许 0-9 . 及首位 +（不允许负号） |
| `CDlgSysKindAlignSetting::CreateDirectoryPro` | 3998-4036 | 逐级创建多级目录；目录已存在返回 FALSE |
| `CDlgSysKindAlignSetting::ClearDirectoryPro` | 4038-4074 | 递归删目录下所有文件与子目录 |
| `CDlgSysKindAlignSetting::RemoveDirectoryPro` | 4076-4093 | 不存在视为成功；否则清空后删目录 |
| `CDlgSysKindAlignSetting::RenameDirecotryPro` | 4095-4128 | SHFileOperation(FO_RENAME, FOF_NOCONFIRMATION) 改目录名 |
| `CDlgSysKindAlignSetting::SavePrevProduct` | 4131-4536 | 把界面值写回 View 记录的"上一平台/上一产品"并 SetItem；含补偿备注 |
| `CDlgSysKindAlignSetting::OnButtonNewProduct` | 5172-5292 | 主体全注释，仅 UpdateDlgData(FALSE) |
| `CDlgSysKindAlignSetting::OnBtnCloneProduct` | 5295-5422 | 主体全注释，仅 UpdateDlgData(FALSE) |
| `CDlgSysKindAlignSetting::OnButtonDeleteCurProduct` | 5424-5478 | 空（全注释） |
| `CDlgSysKindAlignSetting::OnBtnProductRename` | 5480-5537 | 空（全注释） |
| `CDlgSysKindAlignSetting::OnGuiDisplayDblClk` | 5553-5712 | 空（模板双击逻辑已注释，迁到各模板页） |
| `CDlgSysKindAlignSetting::OnPlatformChange` | 5714-6181 | UpdateDlgByAuthorize→按新平台显隐(2v2/3v3/4v4、固定补偿、焊接/折弯/八字、扩展号、检查模式)→UpdateDlgData(FALSE)→同步索引→MoveDlgItem |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerMaxTimes` | 6183-6208 | Numeral 键盘输入最大对位次数并记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXPrecision` | 6210-6235 | NumeralDot 键盘输入[设定精度]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYPrecision` | 6237-6262 | NumeralDot 键盘输入[设定精度]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDPrecision` | 6264-6289 | NumeralDot 键盘输入[设定精度]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXBaseOffset` | 6291-6316 | NumeralDotSymbol 键盘输入[基础补偿(补偿值0)]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYBaseOffset` | 6318-6343 | NumeralDotSymbol 键盘输入[基础补偿(补偿值0)]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDBaseOffset` | 6345-6370 | NumeralDotSymbol 键盘输入[基础补偿(补偿值0)]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXOffset` | 6372-6397 | NumeralDotSymbol 键盘输入[补偿值1]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYOffset` | 6399-6424 | NumeralDotSymbol 键盘输入[补偿值1]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDOffset` | 6426-6451 | NumeralDotSymbol 键盘输入[补偿值1]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXOffset2` | 6454-6479 | NumeralDotSymbol 键盘输入[补偿值2]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYOffset2` | 6481-6506 | NumeralDotSymbol 键盘输入[补偿值2]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDOffset2` | 6508-6533 | NumeralDotSymbol 键盘输入[补偿值2]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXOffset3` | 6537-6562 | NumeralDotSymbol 键盘输入[补偿值3]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYOffset3` | 6564-6589 | NumeralDotSymbol 键盘输入[补偿值3]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDOffset3` | 6591-6616 | NumeralDotSymbol 键盘输入[补偿值3]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXOffset4` | 6620-6645 | NumeralDotSymbol 键盘输入[补偿值4]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYOffset4` | 6647-6672 | NumeralDotSymbol 键盘输入[补偿值4]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDOffset4` | 6674-6699 | NumeralDotSymbol 键盘输入[补偿值4]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXOffset5` | 6704-6729 | NumeralDotSymbol 键盘输入[补偿值5]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYOffset5` | 6731-6756 | NumeralDotSymbol 键盘输入[补偿值5]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDOffset5` | 6758-6783 | NumeralDotSymbol 键盘输入[补偿值5]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXOffset6` | 6788-6813 | NumeralDotSymbol 键盘输入[其他补偿(当前号 6..25)]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYOffset6` | 6815-6840 | NumeralDotSymbol 键盘输入[其他补偿(当前号 6..25)]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDOffset6` | 6842-6867 | NumeralDotSymbol 键盘输入[其他补偿(当前号 6..25)]D，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerXBenchOffset` | 6870-6895 | NumeralDotSymbol 键盘输入[下料补偿(当前号)]X，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerYBenchOffset` | 6897-6922 | NumeralDotSymbol 键盘输入[下料补偿(当前号)]Y，记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerDBenchOffset` | 6924-6949 | NumeralDotSymbol 键盘输入[下料补偿(当前号)]D，记日志 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerMaxTimes` | 6951-6959 | 最大对位次数钳位 [1,50] |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXPrecision` | 6961-6977 | 正数校验，合法则 %.6f 格式化，否则回填旧值 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYPrecision` | 6979-6995 | 同上（Y 精度） |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDPrecision` | 6997-7013 | 同上（θ 精度） |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXBaseOffset` | 7015-7031 | 数值且 abs≤OffsetMaxX→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYBaseOffset` | 7033-7049 | 数值且 abs≤OffsetMaxY→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDBaseOffset` | 7051-7067 | 数值且 abs≤OffsetMaxD→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXOffset` | 7070-7086 | 数值且 abs≤OffsetMaxX→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYOffset` | 7088-7104 | 数值且 abs≤OffsetMaxY→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDOffset` | 7106-7122 | 数值且 abs≤OffsetMaxD→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXOffset2` | 7126-7142 | 数值且 abs≤OffsetMaxX→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYOffset2` | 7144-7160 | 数值且 abs≤OffsetMaxY→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDOffset2` | 7162-7178 | 数值且 abs≤OffsetMaxD→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXOffset3` | 7181-7197 | 数值且 abs≤OffsetMaxX→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYOffset3` | 7199-7215 | 数值且 abs≤OffsetMaxY→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDOffset3` | 7217-7233 | 数值且 abs≤OffsetMaxD→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXOffset4` | 7237-7253 | 数值且 abs≤OffsetMaxX→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYOffset4` | 7255-7271 | 数值且 abs≤OffsetMaxY→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDOffset4` | 7273-7289 | 数值且 abs≤OffsetMaxD→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXOffset5` | 7293-7309 | 数值且 abs≤OffsetMaxX→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYOffset5` | 7311-7327 | 数值且 abs≤OffsetMaxY→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDOffset5` | 7329-7345 | 数值且 abs≤OffsetMaxD→%.6f，否则回填 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXOffset6` | 7349-7372 | 数值且 abs≤OffsetMaxX→%.6f，否则回填；存入当前号数组 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYOffset6` | 7374-7397 | 数值且 abs≤OffsetMaxY→%.6f，否则回填；存入当前号数组 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDOffset6` | 7399-7422 | 数值且 abs≤OffsetMaxD→%.6f，否则回填；存入当前号数组 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerXBenchOffset` | 7426-7449 | 数值且 abs≤OffsetMaxX→%.6f，否则回填；存入当前号数组 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerYBenchOffset` | 7451-7474 | 数值且 abs≤OffsetMaxY→%.6f，否则回填；存入当前号数组 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerDBenchOffset` | 7476-7499 | 数值且 abs≤OffsetMaxD→%.6f，否则回填；存入当前号数组 |
| `CDlgSysKindAlignSetting::OnClickListProduct` | 7513-7624 | 空（产品切换逻辑已注释） |
| `CDlgSysKindAlignSetting::DestroyWindow` | 7626-7670 | DeleteObject(m_hBmpOffsetDir) |
| `CDlgSysKindAlignSetting::OnOK` | 7672-7699 | 仅 CDialog::OnOK（保存逻辑已注释） |
| `CDlgSysKindAlignSetting::OnCancel` | 7701-7792 | 仅 CDialog::OnCancel |
| `CDlgSysKindAlignSetting::OnClose` | 7794-7799 | 仅 CDialog::OnClose |
| `CDlgSysKindAlignSetting::OnEnSetfocusEditSearchDelayTime` | 8192-8218 | 数字键盘输入目标搜索延迟，记操作日志 |
| `CDlgSysKindAlignSetting::OnEnKillfocusEditSearchDelayTime` | 8221-8230 | 目标搜索延迟 <0 置 0 |
| `CDlgSysKindAlignSetting::OnEnSetfocusEditObjectSearchDelayTime` | 8234-8260 | 数字键盘输入对象搜索延迟 |
| `CDlgSysKindAlignSetting::OnEnKillfocusEditObjectSearchDelayTime` | 8263-8272 | 对象搜索延迟 <0 置 0 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAlignerOffsetIndex` | 8275-8320 | 切换"其他补偿"号：旧号值存回 m_saAlignerOffset*，载入新号值与备注 TIP6 |
| `CDlgSysKindAlignSetting::OnSize` | 8323-8329 | UpdateDlgByAuthorize + MoveDlgItem |
| `CDlgSysKindAlignSetting::PreTranslateMessage` | 8332-8340 | 吞掉 Alt+F4 / Esc / Enter |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAlignerOffsetCoordType` | 8344-8398 | 坐标类型=3/4(对角) 或开虚拟位置模式时使能"补偿计算"按钮；记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedButtonOffsetCalculate` | 8401-8452 | 弹 CDlgOffsetCalculate 编辑产品尺寸 L1/W1/L2/W2/F1/F2、位置模式、虚拟位置模式 |
| `CDlgSysKindAlignSetting::OnBnClickedButtonProductOffset` | 8455-8499 | 弹 CDlgProductOffsetSetting 编辑补偿方向取反/XY 对调 6 个开关 |
| `CDlgSysKindAlignSetting::OnKillfocusEditObjectSearchDelayTime2` | 8503-8513 | 对象搜索延迟2 <0 置 0 |
| `CDlgSysKindAlignSetting::OnSetfocusEditObjectSearchDelayTime2` | 8516-8543 | 键盘输入对象搜索延迟2；尾部误调用延迟1 的 KillFocus |
| `CDlgSysKindAlignSetting::OnEnSetfocusEditAlignerTargetXOffset` | 8598-8624 | 键盘输入"使用目标补偿多次对位" X |
| `CDlgSysKindAlignSetting::OnEnKillfocusEditAlignerTargetXOffset` | 8627-8644 | 数值且 abs≤OffsetMaxX 才接受 |
| `CDlgSysKindAlignSetting::OnEnSetfocusEditAlignerTargetYOffset` | 8647-8673 | 键盘输入目标补偿 Y |
| `CDlgSysKindAlignSetting::OnEnKillfocusEditAlignerTargetYOffset` | 8676-8693 | 数值且 abs≤OffsetMaxY 才接受 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAlignerBenchOffsetIndex` | 8696-8722 | 切换下料补偿号：旧号值存回数组，载入新号值 |
| `CDlgSysKindAlignSetting::OnKillfocusEditAlignerWieght4vs4` | 8725-8758 | 权重：数值且≤OffsetMaxX，再钳位 [0,1] |
| `CDlgSysKindAlignSetting::OnSetfocusEditAlignerWieght4vs4` | 8761-8788 | 键盘输入比例权重系数 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAligner4vs4Type` | 8791-8877 | 4v4 选"带权重"类型时补齐圆心位置3/4并显示权重/圆心控件；记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedCheck` | 8879-8892 | "对象搜索延时2"勾选变化记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedCheckTargetAndObjectDis` | 8894-8919 | "搜索距离是否有效"写入当前扩展号数组并记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedChkSalnOffset` | 8948-8961 | "使用目标补偿多次对位"勾选变化记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedCheckTargetShutter` | 8980-8993 | 空（已注释） |
| `CDlgSysKindAlignSetting::OnBnClickedCheckObjectShutter` | 8996-9009 | 空（已注释） |
| `CDlgSysKindAlignSetting::OnBnClickedCheckAlignerAngleVertical` | 9044-9057 | "对象与目标 Mark 角度垂直"勾选记日志 |
| `CDlgSysKindAlignSetting::OnAlignCheckModeChange` | 9108-9121 | 输入模式(0)/检查模式(1) 切换记日志 |
| `CDlgSysKindAlignSetting::OnAlignerAngleVerticalChange` | 9124-9137 | 垂直方向 +90°(0)/-90°(1) 切换记日志 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAligner2vs2Type` | 9173-9264 | 2v2 选带权重类型时圆心位置裁到 2 项并显示权重控件；记日志 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAligner3vs3Type` | 9266-9353 | 3v3 选带权重类型时圆心位置调成 3 项并显示权重控件；记日志 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboAlignerMoveType` | 9355-9373 | 轴移动类型变化记日志 |
| `CDlgSysKindAlignSetting::OnSetfocusEditAmmendMovementRatioX` | 9469-9491 | 空（已注释） |
| `CDlgSysKindAlignSetting::OnKillfocusEditAmmendMovementRatioX` | 9493-9511 | 空（已注释） |
| `CDlgSysKindAlignSetting::OnSetfocusEditAmmendMovementRatioY` | 9515-9536 | 空（已注释） |
| `CDlgSysKindAlignSetting::OnKillfocusEditAmmendMovementRatioY` | 9538-9556 | 空（已注释） |
| `CDlgSysKindAlignSetting::OnBnClickedCheckEnableSendOffset` | 9561-9573 | "发送补偿PLC"勾选记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedBtnTarFixOffset` | 9574-9619 | 弹 CDlgTargetFixOffsetSetting 编辑目标固定补偿开关/类型/25 组 XYD |
| `CDlgSysKindAlignSetting::OnBnClickedBtnAlignOffsetSetting` | 9622-9640 | 弹 CDlgAlignOffsetDirectionSetting 编辑对位偏差 XYD 取反 |
| `CDlgSysKindAlignSetting::OnCbnSelchangeComboExproductIndex` | 9642-9705 | 切换扩展平台号：旧号检查参数存回 m_saMult_*，载入新号 |
| `CDlgSysKindAlignSetting::OnLButtonDblClk` | 9707-9718 | 允许设置备注时转 ShowTipSysKeyboard |
| `CDlgSysKindAlignSetting::OnSelchangeComboAligner4vs4Circlepos` | 9721-9741 | 圆心位置变化记日志 |
| `CDlgSysKindAlignSetting::LoadOffsetDirectionPicture` | 9743-9793 | 从 exe目录+平台保存路径+m_strOffsetPicturePath 加载补偿方向示意 BMP |
| `CDlgSysKindAlignSetting::OnSetfocusEditTargetDisThre` | 9859-9886 | 键盘输入目标最大距离差 |
| `CDlgSysKindAlignSetting::OnKillfocusEditTargetDisThre` | 9889-9907 | 非负数校验后 %.6f |
| `CDlgSysKindAlignSetting::OnSetfocusEditObjectDisThre` | 9911-9938 | 键盘输入对象最大距离差 |
| `CDlgSysKindAlignSetting::OnKillfocusEditObjectDisThre` | 9941-9959 | 非负数校验后 %.6f |
| `CDlgSysKindAlignSetting::OnSetfocusEditTargetAngleThre` | 9962-9989 | 键盘输入目标最大角度差 |
| `CDlgSysKindAlignSetting::OnKillfocusEditTargetAngleThre` | 9992-10010 | 非负数校验后 %.6f |
| `CDlgSysKindAlignSetting::OnSetfocusEditObjectAngleThre` | 10013-10040 | 键盘输入对象最大角度差 |
| `CDlgSysKindAlignSetting::OnKillfocusEditObjectAngleThre` | 10043-10061 | 非负数校验后 %.6f |
| `CDlgSysKindAlignSetting::OnBnClickedCheckTargetDisThre` | 10064-10080 | 目标最大距离差开关记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedCheckObjectDisThre` | 10083-10098 | 对象最大距离差开关记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedCheckTargetAngleThre` | 10101-10115 | 目标最大角度差开关记日志 |
| `CDlgSysKindAlignSetting::OnBnClickedCheckObjectAngleThre` | 10118-10132 | 对象最大角度差开关记日志 |
| `CDlgSysKindAlignSetting::SetGroupBoxStatus` | 10134-10219 | 按分组框矩形包含关系批量显隐/使能子控件，含若干特例（扩展号、角度阈值、权重、固定补偿、标定名） |
| `CDlgSysKindAlignSetting::UpdateDlgByAuthorize` | 10221-10276 | 按权限树 6 个节点（检查模式/补偿/延时精度/其他/特殊应用）调 SetGroupBoxStatus |
| `CDlgSysKindAlignSetting::OnBnClickedBtnPcbSetting` | 10278-10306 | 弹 CCDlgPCBSetting 编辑 PCB 检测精度/类型/显示（按钮恒隐藏） |
| `CDlgSysKindAlignSetting::OnBnClickedBtnWeldSetting` | 10308-10351 | 弹 CCDlgWeldInfo 编辑焊接 8 个参数 |
| `CDlgSysKindAlignSetting::OnBnClickedBtnEightShapeAlignSetting` | 10353-10373 | 弹 CDLGEightShapeAlignSetting 编辑八字对位开关/模式/角度 |
| `CDlgSysKindAlignSetting::OnBnClickedBtnBendSetting` | 10375-10458 | 弹 CDlgBendSetting 编辑折弯 20 余项参数 |
| 消息映射 BEGIN_MESSAGE_MAP | 388-556 | 约 100 条 SETFOCUS/KILLFOCUS/CBN/BN 映射 |
| （注释块）旧 SavePrevProduct | 4538-5170 | 含旧检查字段与模板落盘 Jobs\<名>\TargetModels\M%d 等 |
| （注释）OnBtnAmendBenchmark | 5539-5550 | 基准修正对话框 |
| （注释块）旧检查距离/像素距离 Set/KillFocus 共 16 个 | 7801-8189 | TargetAndObjectDis/TargetDis/ObjectDis/TargetAngle/PixelDisX1..Y2 |
| （注释）OnEnSetfocus/KillfocusEditEighitAngle | 8545-8595 | 八字角度编辑 |
| （注释）OnBnClickedCheckTargetAndObjectDis 旧版、TargetAngle、MulMarkMode、EnableMutiTarget、EightShapeAlign、TargetDis、ObjectDis、AlignCheckEightModeChange、PixelDis | 8922-9171 | 旧勾选日志 |
| （注释）OnEnSetfocus/KillfocusEditMovementRatioX/Y | 9375-9464 | X 平台运动量系数 |
| （注释）OnBnClickedCheckObjtarSeparateCheck / OnEnSet/KillfocusEditObjectCheckDis | 9795-9856 | 目标对象分离检查 |

## 工作原理

### 0. 三个类的地位

- **CDlgSysKindAlignSetting（死代码）**：未出现在 `VisionASM.vcxproj`（只编 `DlgSysKindAlignSettingEx.cpp`:278 与 `DlgSysKindAlignTarget.cpp`:292），`DlgSysKind.h:105` 的成员也已注释。它是"对位参数"一整页的旧实现，后来被拆成 Ex 容器下的 6 个子页（Offset / CheckMode / AlignParam / Weld / Bend / EightShape，属其他分片）。**它的价值是一张完整的"控件 ↔ CAlignerParam 字段 ↔ 单位/校验"对照表**，新子页基本沿用同一套 Setter（见第 3 节）。
- **CDlgSysKindAlignSettingEx（活）**：品种设置窗口第 2 页"对位设置"（`DlgSysKind.cpp:967-976`），只是一个按功能单选切换子页的壳，不直接碰产品字段。
- **CDlgSysKindAlignTarget（活）**：品种设置窗口第 3 页"目标模板"（`DlgSysKind.cpp:978-992`），管理 10 位置 × 5 模板（1 基准 + 4 候补）的目标 Mark 定位工具与 4 个候补/多标记参数。
- **CDlgSysKindAlignView（头）**：产品列表页，所有页面的"当前平台/当前产品/上一产品"索引都从它取（`DlgSysKindAlignView.h:84-94`）。

### 1. 数据生命周期（三个类共用的模式）

所有品种子页遵循同一协议，由 View 驱动（调用点见"接口与调用关系"）：

| 方法 | 方向 | 语义 |
|---|---|---|
| `UpdateDlgData(FALSE)` | 产品 → 界面 | 取 `View->m_vpTotalProductData[平台]->GetCurProductIndex()` 的产品显示；同时 `m_nCurProductIdx = m_nPrevProductIdx = 当前号` |
| `UpdateDlgData(TRUE)` | 界面 → 当前产品 | `GetItem` 拷贝 → 改字段 → `SetItem` 回写（内存，不落盘） |
| `SavePrevProduct()` | 界面 → **上一产品** | 用 `View->m_nPrevPlatformIdx / m_nPrevProductIdx` 定位，`m_pParent->m_vpVisionASM[prevPlat]->GetTotalProuductData()`，越界则什么都不做但返回 TRUE |
| `IsProductChanged()` | 比较 | 界面值 vs 上一产品；产品号越界返回 TRUE（注释写"认为未修改"，实际相反） |
| `GetDlgTempData(product&)` | 界面 → 调用方临时产品 | 不 SetItem |
| `OnPlatformChange()` | — | 平台切换后重载并把 Prev 索引对齐到新平台当前产品 |

落盘（SaveProductDataInfo 等）不在本范围，由 View 的 OK/切换产品流程负责（死代码中 `UpdateDlgData(FALSE)` 遇到 0 个产品时才直接落盘，见 3.9）。

### 2. CDlgSysKindAlignSettingEx：功能单选容器

**子页与单选映射**（`DlgSysKindAlignSettingEx.cpp:212-297`、`:410-412`）：

| m_nRadioParam | 单选控件 | 子页类 / 对话框资源 | 权限项（eProductAuthorize_*） | 平台选项附加条件 |
|---|---|---|---|---|
| 0 | IDC_RADIO_ALIGN_OFFSET | CDlgKindAlignSetting_Offset / IDD_SYS_KIND_ALIGN_SETTING_OFFSET | _Offset | — |
| 1 | IDC_RADIO_ALIGN_CHECKMODE | CDlgKindAlignSetting_CheckMode / IDD_SYS_KIND_ALIGN_SETTING_CHECKMODE | _CheckMode | — |
| 2 | IDC_RADIO_ALIGN_SET | CDlgKindAlignSetting_AlignParam / IDD_SYS_KIND_ALIGN_SETTING_ALIGN_SET | _AlignToolParamSet | — |
| 3 | IDC_RADIO_WELD_SET | CCDlgWeldInfo / IDD_DLG_WELD_SETTING | _WeldSet | optionInfo.m_bShowFWEL |
| 4 | IDC_RADIO_BEND_SET | CDlgBendSetting / IDD_DLG_BENDING_SETTING | _BendSet | optionInfo.m_bShowBend |
| 5 | IDC_RADIO_EIGHT_SHAPE | CDLGEightShapeAlignSetting / IDD_DLG_EIGHT_SHAPE_ALIGN | _EightSharpSet | optionInfo.m_bShowEightShapeAlign |
| 6 | （PCB，已注释） | CCDlgPCBSetting | — | — |

- 创建（`:301-404`）：6 个子页全部 `Create` 到 Tab 控件里，矩形 = Tab 客户区右边缩 3px，全部先 SW_SHOW，再 `UpdateDlgItem` 只留一个。Tab 本身已不再 InsertItem，切页完全由单选驱动（`OnTcnSelchange` 只是转调）。
- 可见性（`UpDateRadioShow` `:790-872`）：对每项调 `vsConfig->GetCheckedByItem(权限项, m_cTreeAuthorizeManagement, …, bShow, bEnable)`；`m_vbFunctionShow[k] = bShow && 平台选项`（0..2 只看权限）。若当前选中项不可见，改选第一个可见项；可见数记入 `m_nFunctionNum`。按钮按 `IDC_RADIO_ALIGN_OFFSET + k` 连号寻址（`:866`）。
- 布局（`InitBtnLayout` `:406-426`）：横排，每个单选 80×25，左侧弹簧；外层宽度 = `m_nFunctionNum × 80 + 20`，高 25。每次 `UpdateDlgData`/`OnPlatformChange` 都会重建。
- 数据扇出顺序固定：Offset → CheckMode → AlignParam → Weld → Bend → EightShape（`SavePrevProduct` `:462-486`、`IsProductChanged` `:512-543`、`UpdateDlgData` `:615-671`、`GetDlgTempData` `:688-714`、`OnPlatformChange` `:559-585`）。`UpdateDlgData(FALSE)` 先把 `m_nCurProductIdx/m_nPrevProductIdx` 压进各子页再调子页（EightShape 条件写反，见疑点）。
- `MoveDlgItem` 只转发给前三个子页（`:433-446`）。

### 3. 旧版单页 CDlgSysKindAlignSetting 的字段对照（死代码，但字段/单位/校验是复刻依据）

#### 3.1 单位换算（`m_SysOptionConfig.m_bChange2um`）

宏（`vsVisionAlignDef.h:44-47`）：`PRECISIONXYUNIT=1000.0`、`PRECISIONDUNIT=1.0`、`PRECISIONXYDOTNUM=2`、`PRECISIONDDOTNUM=4`。

- 存储单位恒为 mm / °。开启 um 显示时：显示 $x_{UI}=1000\,x$，格式 `%.2f`；$\theta_{UI}=\theta$，格式 `%.4f`；回写 $x = x_{UI}/1000$（`DlgSysKindAlignSetting.cpp:1320-1331`、`:1792-1796`）。关闭时一律 `%.6f`。
- 适用：设定精度、基础补偿、补偿 1..25。**不适用**：下料补偿（`:1469-1471`、`:2268-2270` 恒 `%.6f` mm）、目标补偿多次对位 X/Y、目标固定补偿、阈值。
- 单位标签随之改为 "um"/"mm"/"°"（`:1820-1822`、`:1853-1855`、`:2104-2229`）。

#### 3.2 精度 / 次数 / 延时

| 控件 | 成员（缺省） | CAlignerParam 写入 | 校验 |
|---|---|---|---|
| IDC_EDIT_ALIGNER_MAX_TIMES | m_nAlignerMaxTimes（1） | SetAlignerMaxTime | KillFocus 钳位 [1,50]（`:6956`）；CheckDlgData 钳位 [1,10]（`:1250`，无调用） |
| IDC_EDIT_ALIGNER_X/Y/D_PRECISION | m_strAlignerPrecisionX/Y/D（X 未初始化、Y/D "0.010000"，`:129-130`） | SetAlignerPrecision(CCoordPos) | `IsStringPositiveNumerical`（只许 0-9、`.`、首位 `+`）→ `%.6f` |
| IDC_EDIT_SEARCH_DELAY_TIME | m_nSearchDelayTime（0） | SetSearchDelayTime（目标搜索延迟） | <0 置 0 |
| IDC_EDIT_OBJECT_SEARCH_DELAY_TIME | m_nObjectSearchDelayTime | SetObjectSearchDelayTime | <0 置 0 |
| IDC_EDIT_OBJECT_SEARCH_DELAY_TIME2 + IDC_CHECK__OBJECT_SEARCH_DELAY_TIME2 | m_nObjectSearchDelayTime2 / m_bEnableObjectSearchDelayTime2 | SetObjectSearchDelayTime2 / SetEnableObjectSearchDelayTime2 | <0 置 0 |

#### 3.3 对位模式

- 2v2/3v3/4v4 下拉内容来自 `m_vpVisionASM[平台]->GetAlignerTypeInfo().m_vAligner{2Vs2,3Vs3,4Vs4}TypeInfo`，只放 `m_bOpenAligner==TRUE` 的项，显示文字 `g_vsLanguage.GetString(m_nAlignerTypeID)`，**ItemData = 枚举值 m_alignerType**（`:636-673`）。保存用 `GetItemData(GetCurSel())`（`:1335-1337`），不是下拉序号。
- 显隐（N=platformInfo.m_nPositionNum，sep=m_bTargetObjectCamSeparate，`:766-818`）：2v2 ⇔ (¬sep∧N=2)∨(sep∧N=4)；3v3 ⇔ (¬sep∧N=3)∨(sep∧N=6)；4v4 ⇔ (¬sep∧N=4)∨(sep∧N=8)。即"每侧位置数"决定用哪种。
- 加载时回选（`:1907-2020`）：若产品存的类型在表中但 `m_bOpenAligner=FALSE`，改选第一个开放类型并写回产品（2v2 还 SetItem，3v3/4v4 只改局部副本）。
- 权重与圆心（`:2029-2067`）：所选类型的显示文字等于下列任一 IDS 时才显示"比例权重系数"与"圆心位置"：2v2 `POS12_AUTO_WEIGHT/12C1_WEIGHT/12C2_WEIGHT`，3v3 `POS123_AUTO_WEIGHT/123C1_WEIGHT/123C2_WEIGHT/AUTO_L1C_WEIGHT`，4v4 `POS1234_1234_WEIGHT/COMBINE_WEIGHT`。权重 m_strAlignerWeight 缺省 0.8，KillFocus 钳位 $[0,1]$（`:8744-8755`），写 SetAlignerWeight；圆心下拉序号写 SetAlignerCirclePos（0=位置1…3=位置4，项数随 2/3/4 位置增减，`:723-806`、`:8802-8810`、`:9184-9193`、`:9277-9286`）。
- 轴移动类型 IDC_COMBO_ALIGNER_MOVE_TYPE：只列 0=XYD、1=XY（`:728-729`），序号直接强转 AlignerMoveType（枚举 0..6 = XYD/XY/XD/YD/X/Y/D，`CBBInclude/vsAlignToolParam.h:397-406`）。

#### 3.4 补偿

| 控件 | 写入 | 说明 |
|---|---|---|
| IDC_COMBO_ALIGNER_OFFSET_COORD_TYPE | SetAlignerOffsetCoordType | 0 eMarkCoord，1 ePlatformCoord，2 eMarkPlatformCoord（角度按 Mark 系、XY 按平台系），3 eMarkCoordDiagonal，4 eMarkCoordDiagonal2（`vsAlignToolParam.h:426-433`） |
| IDC_EDIT_ALIGNER_X/Y/D_BASE_OFFSET | SetAlignerBaseOffset | 日志名"补偿值0(基础补偿)"（`:6309`） |
| IDC_EDIT_ALIGNER_X/Y/D_OFFSET、OFFSET2..5 | SetAlignerOffset(0..4) | 界面"补偿值1..5" |
| IDC_COMBO_ALIGNER_OFFSET_INDEX + IDC_EDIT_*_OFFSET6 | SetAlignerOffset(k+5)，k=0..19 | 下拉显示 k+6，即"补偿 6..25"（`:744-749`，ALIGNOFFSETNUM=25）；值缓存在 m_saAlignerOffsetX/Y/D[k] |
| IDC_COMBO_ALIGNER_BENCH_OFFSET_INDEX + IDC_EDIT_*_BENCH_OFFSET | SetAlignerBenchOffset(k)，k=0..24 | "下料补偿 1..25"（ALIGNBENCHOFFSETNUM=25） |
| IDC_CHK_SALN_OFFSET、IDC_EDIT_ALIGNER_TARGET_X/Y_OFFSET | EnableAlnTargetOffset、SetAlnTargetOffsetX/Y | "使用目标补偿多次对位" |
| IDC_CHECK_ENABLE_SEND_OFFSET | EnableAlnSendTargetOffsetToPLC | "发送补偿PLC" |
| 按钮 IDC_BTN_TAR_FIX_OFFSET → CDlgTargetFixOffsetSetting | EnableAlnTargetFixOffset、SetTargetOffsetType、SetAlnTargetFixOffset(i)，i<25 | 仅 sep 平台显示（`:856-863`） |
| 按钮 IDC_BTN_ALIGN_OFFSET_DIRECTION_SETTING → CDlgAlignOffsetDirectionSetting | EnableAlnOffsetReverseX/Y/D | 对位平台移动量 XYD 方向取反 |
| 按钮 IDC_BUTTON_PRODUCT_OFFSET → CDlgProductOffsetSetting | CProductOffsetInfo 6 个 BOOL：m_bEnableProductOffset{X,Y,D}Direction / {X,Y,D}Setting | "补偿方向、X/Y 补偿值对调" |
| 按钮 IDC_BUTTON_OFFSET_CALCULATE → CDlgOffsetCalculate | CProductSizeInfo{L1,W1,L2,W2,F1,F2,m_bOffsetXYEnable}、SetPositionModeInfo、CProductPositionVirtualInfo 4 字段 | 对角补偿/虚拟位置；坐标类型为 3/4 或 optionInfo.m_bEnableTargetAndObjectPositionVirtualMode 时才使能 |
| IDC_CHECK_ALIGNER_ANGLE_VERTICAL + 单选 POSITIVE/NEGATIVE | SetEnableAlignAngleVectical、SetAlignAngleVecticalMode | 对象与目标 Mark 角度垂直，0=+90°、1=−90°（`:9130`） |
| IDC_CHK_ALIGN_ACCORDING_TO_PICK_ENABLE | SetAlignAccordingToPickPlatformEnable | 按拾取平台对位 |

补偿值校验（`:7015-7499`）：`IsStringNumerical`（0-9、`.`、首位 `+/-`）且 $|v|\le$ `optionInfo.m_dOffsetMaxX/Y/D`（按轴，`:3928-3972`），合格才 `%.6f` 写回，否则回填旧串；补偿 6 与下料补偿合格后同时写入当前号数组。比较用的是**界面数值**，um 模式下与 mm 上限混比（见疑点）。

补偿备注（`:902-945`、`:3058-3103`、`:9707-9718`）：`optionInfo.m_OffsetShowParam.m_bShowOffsetTips` 控制 TIP1..6 显示；TIP1..5 对应补偿 0..4，TIP6 对应"下拉号+5"；`m_bSetOffsetTip` 时双击备注弹标准键盘改写 `m_vstrOffSetTip[i]`，保存时 `SetAlignerOffsetTip(i)`（i<25）。

补偿方向示意图（`:9743-9793`）：路径 = exe 目录 + `platInfo.m_strPlatformDetailSavePath`（如 `\VSConfig\WS0`）+ `\` + `optionInfo.m_strOffsetPicturePath`，按静态框尺寸 LoadImage(BMP)。

#### 3.5 检查模式（按"扩展平台号"分组存）

- 组数 = `m_nMultiCalibExtensionMaxNum + 1`；下拉 IDC_COMBO_EXPRODUCT_INDEX 显示 1..Max+1，仅 `platformInfo.m_bEnableMultiCalibExtension` 时可见（`:967-993`）。每组一份 `CAlignCheckInfo`，界面只显示当前组，其余缓存在 `m_saMult_*` 字符串数组里，切组时先存旧组再载新组（`:9642-9705`）。

| 控件 | CAlignCheckInfo 字段 | 含义 |
|---|---|---|
| IDC_CHECK_TARGET_AND_OBJECT_DIS | m_bCheckTargetAndObjectDis | "搜索距离是否有效" |
| IDC_RADIO_ALIGN_CHECK_MODE0/1 | m_nCheckMode | 0 输入模式、1 检查模式（`:9114`） |
| IDC_CHECK/EDIT_TARGET_DIS_THRE | m_bCheckTargetDis / m_dTargetDisThreshold | 目标最大距离差（缺省 0.01） |
| IDC_CHECK/EDIT_OBJECT_DIS_THRE | m_bCheckObjectDis / m_dObjectDisThreshold | 对象最大距离差 |
| IDC_CHECK/EDIT_TARGET_ANGLE_THRE | m_bCheckTargetAngle / m_dTargetAngleThreshold | 目标最大角度差 |
| IDC_CHECK/EDIT_OBJECT_ANGLE_THRE | m_bCheckObjectAngle / m_dObjectAngleThreshold | 对象最大角度差 |

- 角度两项仅在 (sep∧相机=8∧位置=8) ∨ (¬sep∧相机=4∧位置=4) 时显示（`:2428-2435`、`:10185`）。
- 阈值校验：非负数（`IsStringPositiveNumerical`）→ `%.6f`。变化判定用 $|a-b|<$ DBL_EPSILON（`:3611-3621`）。
- 系统选项 `m_SysOptionConfig.m_bCheckModeOnly`：加载时所有组强制 CheckTargetAndObjectDis=1、CheckMode=1、CheckTargetDis=1、CheckObjectDis=1（角度未强制），并禁用这些控件（`:2384-2408`、`:995-1003`）。
- 注释掉的旧字段（`:4768-4840`）：m_dMaxTargetAndObjectDis、m_bEnableTarObjSeparateCheck/m_dMaxObjectDis、m_dTargetDis0、m_dObjectDis0、m_dMaxTargetAngle、m_bCheckPixelDis/m_dPixelDisX1..Y2，说明 CAlignCheckInfo 曾经有过像素距离检查。

#### 3.6 焊接 CWeldInfo（`:1622-1637`，按钮 → CCDlgWeldInfo）

| 字段 | 缺省 | 含义 |
|---|---|---|
| m_bEnableWeld | FALSE | 启用焊接参数 |
| m_WeldMovementRatio (X,Y,D) | 1,1,1 | 运动量系数 |
| m_WeldAmmendMovementRatio (X,Y,0) | 1,1 | 补偿系数（D 恒 0） |
| m_nWeldTargetSearchTimes | 0 | 目标多次 / 一次 / 零次定位 |
| m_nWeldSearchBench | 0 | 对象基准 / 目标基准 / 无基准 |
| m_nWeldAngleBench | 0 | 角度以对象 / 目标 / 无基准 |

#### 3.7 折弯 CBendInfo（`:1664-1701`，按钮 → CDlgBendSetting，另传 m_bEnableMultiCalibExtension）

m_bBendAlignInspect；m_bBendType；m_dBendImageRadio（界面"像素尺寸"）；m_bBendAlignDmCode；m_bBendDisOffset + m_dBendTargetDisOffset/m_dBendObjectDisOffset；m_bBendResultOffset + m_scBendLeftDisOffset(X,Y)/m_scBendRightDisOffset(X,Y)；m_bBendThreOffset + m_scBendStanderThre(X,Y)；m_bBendPressPara + m_dBendPressOKYmin/OKYmax/NGYmin/NGYmax；m_bBendLoadThre + m_scBendLoadThre(X,Y)；m_bBendingInspect；m_bBendingProductID；m_bBendInspectDmCode。全部缺省 FALSE / 0。

#### 3.8 八字对位与 PCB

- 八字：EnableEightShapeAlign、SetEightShapeAlignMode（0 顺八字、1 逆八字，`:9145`）、SetEightShapeAngle（度）。按钮仅 `optionInfo.m_bShowEightShapeAlign` 时显示。
- PCB：m_strPCBInsPreX/Y/D（0.01，um 模式下同 3.1 换算）、m_nPCBInsPreType、m_bPCBShowInspectResult、m_bShowPCB4To3Align；写入代码全部注释，按钮被强制隐藏（`:891`）。

#### 3.9 显示名与空产品

- 产品名显示 `"%03d-%03d|%s"`（大号+1、小号+1、名称），标定名 `"%03d|%s"`（`:1779-1784`）。
- 平台产品数为 0 时自动建一个 `CProductData(platformInfo)`，名字 `GetNewDefName()`="------"，`SetProductIndex(0,0,0)`，立即 `SaveTotalProductDataInfo(FALSE)` + `SaveProductDataInfo(0)` 落盘（`:1727-1744`）。当前号越界则夹到 $[0,n-1]$。

#### 3.10 权限分组（`UpdateDlgByAuthorize` `:10221-10276` / `SetGroupBoxStatus` `:10134-10219`）

权限节点 → 分组框：CheckMode→IDC_STATIC_GRP_ALIGN_CHECK；Offset→GRP_ALIGN_OFFSET、STATIC_TARGET_OFFSET、GRP_ALIGN_OFFSET7；AlignToolParamSet→GRP_ALIGN_PRECISION；AlignOther→STATIC_ALIGN_OTHER_SET；SpecialApplicationSet→STATIC_ALIGN_SPECIAL_APP_SET（AlignTypeSet 已注释）。`SetGroupBoxStatus` 以"子控件左上或右下角落在分组框矩形内"判定归属，统一 Enable/Show，例外项再叠加平台条件（扩展号、角度阈值、权重/圆心、固定补偿、大小产品标定名）。

### 4. CDlgSysKindAlignTarget：目标模板页

#### 4.1 网格与显示

- 显示格：`MAXPOSNUM=10` 位置 × `TARGETCANDIDATENUM=5`（`CBBInclude/vsAlignToolDef.h:21-24`），控件 ID = `IDC_STATIC_TARGETC_DISPLAY0 + i*5 + j`（`DlgSysKindAlignTarget.cpp:155`）。j=0 为"目标模板"（基准），j=1..4 为"候补模板1..4"。每格注册双击/单击/3 个自定义右键菜单："清空定位工具"、"拷贝定位工具到..."、"获取模板库定位工具"（`:156-177`）。
- 显示哪些位置（`UpdateDisplayShow` `:1404-1427` + `AdjustDisplayShow` `:1329-1395`），N=m_nPositionNum：
  - 多标记点 Mode1/Mode2：只显示一个位置，下标 $k = \text{sep} ? \lfloor N/2\rfloor : 0$（即目标那一半的第一个位置）；
  - 否则显示 $0..N-1$。显示位置的标签底色 RGB(0,255,0)，隐藏的 RGB(100,100,100)；整体可见性再乘 `m_pParentKind->m_bShowTargetTemplateSet`。
- 加载图（`UpdateDlgData(FALSE)` `:333-367`）：对 i < `GetTargetMarkPatternNum()`、j<5 取 `GetRepoAlnTargetSearchTool(当前产品,i,j)`，工具存在且 `IsSearchToolSelected` 为真才 `GetPatternImage` 显示。`IsSearchToolSelected` 查 `GetDlgSearchToolData().m_mapDlgSearchToolInfo[工具类型].second.second`，找不到默认 TRUE（`:542-582`）——即"系统里被禁用的定位工具类型不显示其模板图"。

#### 4.2 页面参数 ↔ 配置

| 控件 | 成员 | Setter（CAlignerParam） | Job XML 键（`vsBaseVisionAlign.cpp`） |
|---|---|---|---|
| IDC_RADIO_TARGETC_SEARCH_MODE0/1 | m_nTargetCandidateEnable（0 关 / 1 开，`:1221`） | SetTargetCandidateEnable | `TargetCandidateEnable`（:26294） |
| IDC_RADIO_TARGETC_SEARCH_SYNC0/1 | m_nTargetCandidateSync（0 关 / 1 开） | SetTargetCandidateSyncEnable | `TargetCandidateSync`（:26295） |
| IDC_CHECK_ALIGNER_TARGETC_OFFSET_ENABLE1..4 | m_bTargetCandidateOffsetEnable1..4 | SetTargetCandidateOffsetEnable(1..4) | `TargetCandidateOffset{1..4}/Enable`（:26305-26321；下标 0 也写但界面从不改） |
| IDC_COMBO_TARGET_MULTI_MARK | m_nTargetMultiMark（下拉序号 = eMultiMarkMode） | SetTargetMultiMarkMode | `TargetMultiMarkMode`（:26298-26303） |

eMultiMarkMode（`CBBInclude/vsAlignToolParam.h:1079-1085`）：0 不启用；1 "将位置1的辅助点设置到其他位置的主点"；2 "位置1主点沿角度方向平移后的点设为其他位置主点"。结构里还有预留的 8×8 `m_vbPosTar`（未用）。多标记下拉与标签的显隐受 `m_pParentKind->m_bShowMultiMarkMode` 控制（`:1315-1319`）。候补偏移 X/Y/D 编辑已全部注释，只剩"有效"开关。

运行时语义（读自 process 分片代码，供复刻对照）：需平台选项 `m_bEnableSearchCindidate`；候补关 → 只搜模板 0；候补开且成对开（且未开多标记）→ 按 j=0..4（跳过未勾选的 j>0）**所有位置同用模板 j** 搜，首个全成功的 j 生效；候补开成对关 → 每个位置各自 0..4 依次试，首个成功即停（`vsXYDVisionAlign.cpp:14625-14693`、`vsBaseVisionAlign.cpp:45276-45297`、`:44204-44220`）。

#### 4.3 模板格交互（真实动作）

1. **双击**（`OnGuiDisplayDblClk` `:971-1136`）：无产品直接返回；命中 (i,j)；若该格**尚无工具**且 `IsDiskUsedRateWarning(m_strModuleDir)` → 提示"…无法新建模板！"、`SetErrCodeCmd(-2)`、`SetErrCodeType(eSysDiskUsedRateWarning)`、`SetErrCodeProc(盘符+IDS_STR_DISK_OUT)` 并返回；按语言设工具语言；`CDlgSearch(this,tool)`，`SetVisionASMRef(vision,i)`、`m_nModeType=eTargetModel`、标题 `Format(IDS_STR_POS_CANDIDATE_NAME, i+1, j, GetModelTypeName(eTargetModel))`；若开 `m_bEnableSearchShutter` 先把该格曝光参数灌进对话框。IDOK 后：回写曝光（GetProductSearchShutterInfoEnable/Shutter → SetEnableTargetSearchShutter / SetTargetSearchShutter(i,j) → SetItem），`SetRepoAlnTargetSearchTool(prod,i,j,tool)`，刷新格图，`m_bProdPatternChanged=TRUE`，`GetItemPtr(prod)->SetTarSetSearchToolChanged(TRUE,i,j)`。
2. **清空**（Custom1 `:653-742`）：确认框 IDS_MB_MODEL_CLEAR_CONFIRM（否 → 记"点击[否]"返回）；开曝光选项时先把 (i,j) 曝光参数重置为默认构造值并 SetItem；工具为空即返回；否则 `DeleteRepoAlnTargetSearchTool(prod,i,j)`、清屏、置两个修改标志。
3. **拷贝到…**（Custom2 `:744-809`）：`CDlgSearchToolCopyPos`（m_nPosNum=N、m_nSrcCandidateIndex=j、m_nModeType=eTargetModel）；IDOK → `m_pParentKind->ExeCopyPatternFunc(平台, 产品, i, j, eTargetModel, dlg.m_vbCopyPos, dlg.m_nCandidateIndex, (SearchModel)dlg.m_nModeType)`，成功置 m_bProdPatternChanged。可跨模型类型、跨候补号拷。
4. **从模板库获取**（Custom3 `:811-968`）：`CDlgSearchToolModelLibrary`（全部平台 vision、当前平台、来源 eTargetSearch、位置 i、候补 j）；IDOK → 选中工具为空返回 S_FALSE；`IsSysMemoryUsedRateWarning()` → 提示"内存不足无法拷贝"返回；目标格为空且磁盘告警 → 同上错误码返回；`SetRepoAlnTargetSearchTool` 失败返回；开曝光则写入库里带来的 m_cameraParamEnable/m_cameraParamSet；`GetSelectedImage` 显示；置修改标志；记日志"将%s复制到产品%d位置%d候选%d"（产品号 0 基、位置 1 基）。

#### 4.4 生命周期细节

- `UpdateDlgData(TRUE)`（`:238-284`）只写 4 类参数到**当前**产品；`SavePrevProduct`（`:584-639`）写到**上一**产品并清 m_bProdPatternChanged；`IsProductChanged`（`:430-540`）先看 m_bProdPatternChanged，再看产品的 `GetTargetSearchToolChanged()`，再比 4 类参数；副作用 `SetCurProductIndex(m_nPrevProductIdx)`。
- DlgSysKind 显示本页时若 `IsProductChanged()` 为真就 `UpdateDlgData(FALSE)` 重载（`DlgSysKind.cpp:981-984`）。
- 布局（`:1429-1594`）：左列 210px 参数区（候补搜索、成对搜索、多标记、4 个"候补 k 有效"勾选），右侧每位置一列：标签/目标模板/图/候补1..4 标题与图；`UpdateAlignControl` 把第 k 个勾选框竖向夹在 `TARGETC_PATTERN0+k` 标题底与 `TARGETC_PATTERN1+k` 标题顶之间，使勾选紧贴对应候补行。

### 5. 操作日志

所有可改控件都记操作日志 `g_opLogFile.SaveLogText(str, 4)`，格式"修改[名称]由%s到%s\n"或"修改[名称]为选中状态/未选中状态\n"；模板库复制与"否"按钮用级别 5。Quartz 若要审计对齐，可沿用这些中文名（如"[最多对位次数]""[补偿值N]的[X]""[其他补偿]补偿%d""[下料补偿%d]""[候选搜索]""[成对搜索]""[候选k]"）。

## 接口与调用关系

本范围调用：
- `vcBaseVisionAlign`（m_vpVisionASM[平台]）：GetTotalProuductData、GetPlatformOptionInfo、GetSysPlatformInfo、GetVSconfig、GetAlignerTypeInfo、GetTotalCalibData、GetRepoAlnTargetSearchTool / SetRepoAlnTargetSearchTool / DeleteRepoAlnTargetSearchTool、GetDlgSearchToolData、IsSysMemoryUsedRateWarning、IsDiskUsedRateWarning、m_pSystemStatusInfo->GetDiskUsedRate、SetErrCodeCmd/Type/Proc、SaveTotalProductDataInfo、SaveProductDataInfo（死代码）。
- `CTotalProductData`：GetCount/GetItem/SetItem/GetItemPtr/GetCurProductIndex/SetCurProductIndex/GetDlgProductIndex/AddItem/SetItemName/SetProductIndex；`CProductData::SetTarSetSearchToolChanged / GetTargetSearchToolChanged`。
- `CAlignerParam`（product.m_pAlignerParam）：第 3、4 节列出的全部 Set/Get。
- 对话框：CDlgSearch、CDlgSearchToolCopyPos、CDlgSearchToolModelLibrary、CDlgOffsetCalculate、CDlgProductOffsetSetting、CDlgTargetFixOffsetSetting、CDlgAlignOffsetDirectionSetting、CCDlgWeldInfo、CDlgBendSetting、CDLGEightShapeAlignSetting、CCDlgPCBSetting、6 个 Ex 子页类。
- `CDlgSysKind`：ExeCopyPatternFunc、GetModelTypeName、m_bShowTargetTemplateSet、m_bShowMultiMarkMode、m_pDlgKindAlignView、m_strModuleDir；`CVisionASMConfig::GetCheckedByItem`（权限树）；g_vsLanguage、g_opLogFile、CKeyBoard。

调用本范围：
- `DlgSysKind.cpp:1401-1405` 创建 Ex、`:1425-1429` 创建 Target；`:967-992` 切到第 2/3 页时同步平台、Target 视情况重载、按 m_bEnableTargetTemplateSet 使能；`:1134-1142` 平台切换；`:2312` 借用 Target 的 m_vvpTargetGuiDisplay。
- `DlgSysKindAlignView.cpp:873`（Target::GetDlgTempData；Ex 的 :871 已注释）、`:1149`、`:1179`（IsProductChanged）、`:1476-1477`（两者 SavePrevProduct）、`:2356-2360`、`:2573-2577`、`:2640-2644`、`:3606-3611`、`:5571-5575`、`:7338-7342`（产品切换后 UpdateDlgData(FALSE)）。
- `DlgSysKindCalibSetting.cpp:2913-2918`（标定后刷新两页）。
- 子页回指：CCDlgWeldInfo / CDlgBendSetting / CDLGEightShapeAlignSetting / CDlgKindAlignSetting_* 均持 `m_pParentKindAlignSettingEx`。

## 复刻要点

1. **字段名与 XML 键原样保留**：目标页 4 类参数写入 `TargetCandidateEnable`、`TargetCandidateSync`、`TargetMultiMarkMode`、`TargetCandidateOffset{0..4}/Enable`；对位参数沿用第 3 节 Setter 对应的 Job 键（具体键名在 vsBaseVisionAlign 保存函数，属 process 分片）。Quartz 读写同一 Job.xml 时语义必须一致。
2. **存储单位恒为 mm/°**；um 显示仅是界面换算（XY×1000、`%.2f`；θ×1、`%.4f`），下料补偿、目标补偿、固定补偿、阈值不换算。
3. **补偿编号**：基础补偿独立（BaseOffset）；"补偿值1..25" ⇔ AlignerOffset 下标 0..24；下料补偿 1..25 ⇔ BenchOffset 0..24。PLC 选补偿号时要按这个偏移对齐（选号协议在 comm 分片）。
4. **对位类型保存的是枚举值不是下拉序号**；下拉只列 `m_bOpenAligner` 的类型，存量产品类型被关闭时回退到第一个开放类型。
5. **类型可用条件**按"每侧位置数"判定：非分离 N∈{2,3,4}，分离 N∈{4,6,8} 分别对应 2v2/3v3/4v4；权重 ∈[0,1] 且只对"带权重"类型生效；圆心位置下标 0..3。
6. **检查参数按扩展平台号成组**（Max+1 组）；`CheckModeOnly` 强制 CheckMode=1、搜索距离有效=1、目标/对象距离检查=1（角度两项不动）并锁定控件；角度阈值只在 4 相机 4 位置或分离 8 相机 8 位置时出现。
7. **候补搜索算法**照 4.2 的三分支实现，候补 j>0 未勾选即跳过；成对模式下所有位置共用同一候补号；多标记点模式下禁用成对。
8. **多标记点模式只在一个位置配目标模板**：分离相机时是位置 $\lfloor N/2\rfloor$，否则位置 0。
9. **资源守卫**：新建/从库导入模板前查磁盘占用（仅目标格为空时拦截），导入还查内存；拦截时错误码 Cmd=−2、Type=eSysDiskUsedRateWarning。
10. **校验规则**：补偿类允许负号且 $|v|\le$ 平台选项上限；精度/阈值只许非负；对位次数 [1,50]；延时 ≥0；非法输入回填旧值而不是报错。
11. **修改标志**：模板改动同时置页内 m_bProdPatternChanged 与产品级 `SetTarSetSearchToolChanged(TRUE,i,j)`，View 据此决定是否保存模板文件。

## 疑点与缺陷

1. `DlgSysKindAlignSettingEx.cpp:665`：EightShape 子页用 `if (bSaveAndValidate)` 压索引，其余 5 页都是 `== FALSE`，条件写反，FALSE 加载时八字页的 m_nCurProductIdx/m_nPrevProductIdx 不更新。
2. `DlgSysKindAlignSettingEx.cpp:464-485`：`bSucceed = bSucceed && x->SavePrevProduct()` 短路，前一子页失败后后面的子页**根本不保存**。
3. `DlgSysKindAlignSettingEx`：构造未初始化 `m_pMainLayout`（析构 `:84` 会 delete 野指针，若从未调过 InitBtnLayout）；`InitBtnLayout` 每次 new 新布局不释放旧的（泄漏，`:409`）。`UpDateRadioShow:852` 改选时总是 SetCheck 第 0 个单选（随后 UpdateData(FALSE) 纠正）。`IsProductChanged:510` 取了 product 不用。`DestroyWindow` 与析构双重 delete 有 NULL 保护。
4. `DlgSysKindAlignTarget.cpp:114` 注释"不加这句会崩溃"——依赖 Prev 平台号先初始化。`IsProductChanged:448` 在"比较"函数里 `SetCurProductIndex` 有副作用。`:444-447` 越界返回 TRUE 与注释"认为未修改"相反。
5. `DlgSysKindAlignTarget.cpp:698-700`：清空时先重置曝光再判断工具是否为空，空格也会被清曝光；DblClk 在 DoModal 前取的 product 副本在 IDOK 后整体 SetItem（`:1099`），会覆盖对话框期间对同一产品的其他修改。
6. `DlgSysKindAlignTarget.cpp:950`：日志"产品%d"用 0 基索引，位置用 1 基，不一致。`UpdateDlgData(FALSE)` 循环上限用 `GetTargetMarkPatternNum()`，若大于 MAXPOSNUM 会越界下标。
7. 死代码 `DlgSysKindAlignSetting.cpp:2865-2868`：GetDlgTempData 把四个检查开关都赋成 `m_saMult_CheckMode`，与 UpdateDlgData/SavePrevProduct 不一致。
8. 死代码：最大对位次数两处上限不一致（[1,10] vs [1,50]）；`m_strAlignerPrecisionX` 构造未初始化；`OnSetfocusEditObjectSearchDelayTime2:8541` 调错 KillFocus（延迟1）；权重校验借用 `IsStringOverMaxX`（`:8734`）；um 模式下补偿上限比较用界面 um 值对 mm 上限；对位类型回退时 3v3/4v4 只改局部副本不 SetItem（`:1974`、`:2012`）；`OnCbnSelchangeComboAligner2vs2/3vs3/4vs4Type` 用"下拉序号"与"ItemData 枚举值"比较判断是否变化（`:8868`、`:9255`、`:9346`），日志可能误报/漏报；扩展号切换日志打印 `m_nPrevAlignerOffsetIndex` 而非旧扩展号（`:9682`）；`ShowTipSysKeyboard` 改的是局部 product 副本（`:3088`、`:3097`），仅靠 m_vstrOffSetTip 间接生效；`GetNewDefName` 首行 return 使 Job%d 命名逻辑不可达；`IsProductChanged` 对补偿 6..25 未先把编辑框值同步进数组。
9. 死代码保存对位类型用 `GetItemData(GetCurSel())`：若产品存的类型不在 TypeInfo 表里，下拉无选中，`GetItemData(-1)` 返回 CB_ERR，类型会被存成 −1（`:1335-1337`、`:4162-4164`）。
10. 权重/圆心是否显示靠**多语言显示文字**比较（`:2036-2044`），切换语言包且字符串不一致时会失效——Quartz 复刻应改用枚举值判断。
11. 魔数：`ALIGNOFFSETNUM-5`（前 5 个补偿单独控件）、`i<5` 与 `IDC_STATIC_TIP1+i` 连号假设；Target 页大量 `IDC_xxx0 + i*5 + j` 连号假设；Ex 的 `IDC_RADIO_ALIGN_OFFSET + i` 连号假设。
