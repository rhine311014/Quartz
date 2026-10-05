# ui-search-02 搜索工具对话框（第 2 批）：粗定位复合工具外壳页 + 矩形四边找线页

> 范围：`VisionASM10/DlgBaseRectTool.cpp`（整文件），以及 10 个 `CDlgBaseRough*Tool` 外壳对话框的 .h/.cpp（Blob 检测、圆、组合、角+圆、角、DM 码、灰度检测、灰度矩形、线、QR 码），外加 `DlgBaseRoughRectSearchTool.h`（只有头文件在本分片）。全部参与编译（由 `DlgSearch.h:43-53` 包含、`DlgSearch.cpp:68-78` new）。
>
> 读法说明：`DlgBaseRectTool.cpp`、`DlgBaseRoughBlobInspectTool.h/.cpp`、`DlgBaseRoughGrayRectSearchTool.h/.cpp` 用 Read 逐行读完；其余 8 个 .cpp 和 9 个 .h 与 Blob 文件是同一模板复制而来（相似度 0.82–0.91），用 `_tmp/ui_search_02_diff.py` 把类名/参数类名/工具枚举名规范化后做**逐行全量 diff**，读完全部差异行（`_tmp/d_*.txt`），差异以外的行与基线逐字相同；关键差异处再回原文件 Read 核对。下文"=B"表示与 Blob 模板同名函数逐行一致（仅类名、参数类名、工具枚举不同）。
>
> 本分片是纯界面层：**不涉及 PLC 指令、寄存器、通信**；它决定的是"哪些参数从界面进入定位工具的 TrainData/TrainGui/SearchData/SearchGui 参数对象"，以及调试时 Train/Search 走工具链的哪一段（`m_nBaseSearchToolIndex`）。

## 覆盖清单

### 头文件（类声明）

| 类::函数（声明） | 起止行 | 一句话作用 |
|---|---|---|
| CDlgBaseRoughBlobInspectTool（类声明） | DlgBaseRoughBlobInspectTool.h:12-116 | IDD_DLG_BASE_ROUGH_BLOB_INSPECT_TOOL；子页 Pattern/Quick/Empty/InspectArea/BlobInspect + m_imageMask；9 个 *Base 转发 + 9 个本地接口；私有显隐标志 m_bTrainDisplay/m_bSearchDisplay/m_bSearchSortDisplay 与 3 个显隐函数；DDX 成员（通道、类型、掩模、二次标记、分数、个数、清晰度、坐标排序）；消息处理声明 |
| CDlgBaseRoughCircleSearchTool（类声明） | DlgBaseRoughCircleSearchTool.h:13-117 | =B；子页 CircleTool/CircleInspectTool；前置声明 class CDlgSearch |
| CDlgBaseRoughCombineSearchTool（类声明） | DlgBaseRoughCombineSearchTool.h:11-118 | =B；子页 CombineRoughSearchTool/CombineRoughInspectTool（无 Empty 页）；另 m_bFixWithSearch1、m_bEnableFindLine 与两个处理函数（:114-117） |
| CDlgBaseRoughCornerCircleSearchTool（类声明） | DlgBaseRoughCornerCircleSearchTool.h:14-119 | =B；子页 CornerTool/CircleTool/CornerCircleInspectTool |
| CDlgBaseRoughCornerSearchTool（类声明） | DlgBaseRoughCornerSearchTool.h:14-121 | =B；子页 CornerTool/CornerInspectTool/GrayInspectTool(:40, 20250409)；另 m_bEnableGray(:120) |
| CDlgBaseRoughDMCodeReadTool（类声明） | DlgBaseRoughDMCodeReadTool.h:11-114 | =B；子页 m_dlgBadeDMCodeReadTool（拼写 Bade） |
| CDlgBaseRoughGrayInspectTool（类声明） | DlgBaseRoughGrayInspectTool.h:12-116 | =B；子页 InspectArea/GrayInspectTool |
| CDlgBaseRoughGrayRectSearchTool（类声明） | DlgBaseRoughGrayRectSearchTool.h:10-116 | 子页 Quick/Pattern/GrayArea/Rect（无 Empty）；另 4 个 OnKillfocus*（空实现） |
| CDlgBaseRoughLineSearchTool（类声明） | DlgBaseRoughLineSearchTool.h:11-114 | =B；子页 LineTool |
| CDlgBaseRoughQRCodeReadTool（类声明） | DlgBaseRoughQRCodeReadTool.h:11-114 | =B；子页 m_dlgBadeQRCodeReadTool |
| CDlgBaseRoughRectSearchTool（类声明） | DlgBaseRoughRectSearchTool.h:13-118 | =B；IDD_DLG_BASE_ROUGH_RECT_SEARCH_TOOL；子页 RectTool/RectInspectTool/CombineRoughSearchTool（.cpp 不在本分片） |

### DlgBaseRectTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRectTool） | 12 | MFC 动态类宏 |
| CDlgBaseRectTool::CDlgBaseRectTool | 14-56 | 缺省：参数相同=TRUE，卡尺序0，局外点10，对比度10，滤波半宽1，极性LightToDark，双边缘关，按分数排序开，拟合点序0，卡尺数20，掩模关，显示卡尺关，显示拟合点关，显示模式0；4 条线临时数组同值；m_bEnableRect=TRUE |
| CDlgBaseRectTool::~CDlgBaseRectTool | 58-60 | 空 |
| CDlgBaseRectTool::DoDataExchange | 62-85 | DDX：参数相同、卡尺1-4单选、局外点、对比度、滤波半宽、极性单选、双边缘、按分数排序、拟合点序、卡尺数、掩模、显示卡尺、显示拟合点、线/线段单选、找线使能 |
| MESSAGE_MAP（CDlgBaseRectTool） | 88-113 | 消息映射：参数相同、卡尺切换×4、显示拟合点/卡尺/模式、掩模、取图/训练/搜索、卡尺数 EN_CHANGE、5 个软键盘、找线使能 |
| CDlgBaseRectTool::UpdateControlDisplay | 118-134 | 仅 GrayRect/SpeciPick 类型显示并使能"找线使能"勾选 |
| CDlgBaseRectTool::UpdateTrainData | 136-470 | 按工具类型(SpeciPick/Rect/GrayRect)把当前卡尺页写入临时数组再整体写入 4 条线 TrainData/TrainGui，或反向回显；找线使能控制子控件使能 |
| CDlgBaseRectTool::UpdateSearchData | 472-612 | 显示拟合点/显示模式(线或线段) 4 条线 ⇄ SearchGuiParam；GrayRect 只有拟合点(m_bShowLineFitPoint) |
| CDlgBaseRectTool::UpdateSearchResult | 614-617 | →UpdateSearchData(false) |
| CDlgBaseRectTool::CheckDlgDataValidation | 619-645 | 卡尺数<2→3；局外点∉[0,卡尺数-2]→0；对比度∉[0,255]→10；半宽<1→1；拟合点序<0→0 |
| CDlgBaseRectTool::SetSearchToolLevel | 647-650 | 空 |
| CDlgBaseRectTool::RemoveImage | 652-655 | 空 |
| CDlgBaseRectTool::ClearScreen | 657-660 | 空 |
| CDlgBaseRectTool::UpdateDlgItem | 662-665 | 空 |
| CDlgBaseRectTool::OnInitDialog | 667-677 | 仅给父窗发 WM_SETFOCUS |
| CDlgBaseRectTool::OnBnClickedCheckLineParaSame | 679-705 | 把当前页参数复制到 4 条线后 UpdateTrainData(true) |
| CDlgBaseRectTool::OnCaliperChange | 708-782 | 切卡尺页：参数相同则先广播；保存旧页、加载新页、记 m_nLinePreCaliperIndex |
| CDlgBaseRectTool::OnBnClickedCheckShowFitpoint | 784-803 | 参数相同则广播；UpdateSearchData(true)+刷新显示 |
| CDlgBaseRectTool::OnBnClickedChkShowLineCaliper | 805-820 | 参数相同则广播；→OnBnClickedBtnGetTrainImage |
| CDlgBaseRectTool::OnBnClickedRadioLineShowMode | 822-839 | 参数相同则广播；UpdateSearchData(true)+刷新显示 |
| CDlgBaseRectTool::OnBnClickedCheckLineMask | 841-856 | 参数相同则广播；→OnBnClickedBtnGetTrainImage |
| CDlgBaseRectTool::OnBnClickedBtnGetTrainImage | 858-912 | index：SpeciPick/Rect=1，GrayRect=2，其它报"定位工具类型异常"；写参数，训练图=输入图 |
| CDlgBaseRectTool::OnBnClickedBtnTrain | 914-1004 | 参数相同则广播；设 index；SetTrainImage→UpdateTrainData→Train |
| CDlgBaseRectTool::OnBnClickedBtnSearch | 1006-1079 | 设 index；写搜索参数→计时 Search→状态栏 "T:%.1fms" |
| CDlgBaseRectTool::OnEnChangeEdtLineCalipernum | 1081-1109 | 卡尺数∈[2,1000] 才写回（参数相同则广播） |
| CDlgBaseRectTool::OnSetfocusEdtLineCalipernum | 1111-1128 | 软键盘(数字+点) |
| CDlgBaseRectTool::OnSetfocusEdtLineOutlineNum | 1130-1147 | 软键盘(数字+点) |
| CDlgBaseRectTool::OnSetfocusEdtLineContrastThre | 1149-1166 | 软键盘(数字+点) |
| CDlgBaseRectTool::OnSetfocusEdtLineFilterHalfwidth | 1168-1186 | 软键盘(数字+点) |
| CDlgBaseRectTool::OnSetfocusEdtFindLineIndex | 1188-1205 | 软键盘(纯数字) |
| CDlgBaseRectTool::OnBnClickedCheckLineUse | 1208-1233 | 翻转 m_bEnableRect，除自身外全部子控件按之使能，→OnBnClickedBtnGetTrainImage |

### DlgBaseRoughBlobInspectTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughBlobInspectTool） | 14 | MFC 动态类宏 |
| CDlgBaseRoughBlobInspectTool::CDlgBaseRoughBlobInspectTool | 16-40 | 缺省值：分数0.8/个数1/清晰度0.5(关)/排序间隔64/排序方式0/X,Y序0；训练组、搜索组展开，排序组折叠 |
| CDlgBaseRoughBlobInspectTool::~CDlgBaseRoughBlobInspectTool | 42-44 | 空 |
| CDlgBaseRoughBlobInspectTool::DoDataExchange | 46-70 | DDX：通道单选、粗定位类型下拉、Tab、掩模、二次标记、分数、个数、清晰度开关与阈值、坐标排序5项 |
| MESSAGE_MAP（CDlgBaseRoughBlobInspectTool） | 73-98 | 消息映射：下拉/Tab/掩模/中心/清晰度/全图/排序方式/取图/训练/搜索/三组折叠/4个编辑框软键盘 |
| CDlgBaseRoughBlobInspectTool::UpdateControlDisplayBase | 103-110 | 依次调自身与各子页 UpdateControlDisplay |
| CDlgBaseRoughBlobInspectTool::UpdateTrainDataBase | 112-119 | 依次调自身与各子页 UpdateTrainData(bValidate) |
| CDlgBaseRoughBlobInspectTool::UpdateSearchDataBase | 121-128 | 依次调自身与各子页 UpdateSearchData(bValidate) |
| CDlgBaseRoughBlobInspectTool::UpdateSearchResultBase | 130-137 | 依次调自身与各子页 UpdateSearchResult |
| CDlgBaseRoughBlobInspectTool::CheckDlgDataValidationBase | 139-146 | 依次调自身与各子页 CheckDlgDataValidation |
| CDlgBaseRoughBlobInspectTool::SetSearchToolLevelBase | 148-155 | 依次调自身与各子页 SetSearchToolLevel |
| CDlgBaseRoughBlobInspectTool::RemoveImageBase | 157-164 | 依次调自身与各子页 RemoveImage |
| CDlgBaseRoughBlobInspectTool::ClearScreenBase | 166-173 | 依次调自身与各子页 ClearScreen |
| CDlgBaseRoughBlobInspectTool::UpdateDlgItemBase | 175-182 | 依次调自身与各子页 UpdateDlgItem |
| CDlgBaseRoughBlobInspectTool::UpdateControlDisplay | 184-262 | 运行中(m_bIsRun_DlgSearch)禁用取图/训练/中心/全图；训练图为RGB才显示通道单选；掩模控件使能 |
| CDlgBaseRoughBlobInspectTool::UpdateTrainData | 264-302 | 通道/掩模开关/粗定位类型 ⇄ TrainDataParam(m_nImageChannel,m_bMaskEnable,m_nBaseRoughSearchToolIndex) |
| CDlgBaseRoughBlobInspectTool::UpdateSearchData | 304-353 | 分数/个数/清晰度/坐标排序 ⇄ SearchDataParam；清晰度编辑框随开关使能 |
| CDlgBaseRoughBlobInspectTool::UpdateSearchResult | 355-358 | 空 |
| CDlgBaseRoughBlobInspectTool::CheckDlgDataValidation | 360-381 | 越界复位：分数∉[0,1]→0.8；个数<1→1；清晰度∉[0,1]→0.5；间隔<0→64 |
| CDlgBaseRoughBlobInspectTool::SetSearchToolLevel | 383-386 | 空 |
| CDlgBaseRoughBlobInspectTool::RemoveImage | 388-391 | 空 |
| CDlgBaseRoughBlobInspectTool::ClearScreen | 393-396 | 空 |
| CDlgBaseRoughBlobInspectTool::UpdateDlgItem | 398-558 | 读 Tab 号→写 m_nBaseSearchToolIndex，切换子页与按钮显隐，有输入图则自动取训练图 |
| CDlgBaseRoughBlobInspectTool::UpdateTrainControlDisplay | 560-567 | 训练组显隐（二次标记恒隐藏） |
| CDlgBaseRoughBlobInspectTool::UpdateSearchControlDisplay | 569-580 | 搜索组显隐（个数恒隐藏） |
| CDlgBaseRoughBlobInspectTool::UpdateSearchSortControlDisplay | 582-596 | 坐标排序组恒隐藏 |
| CDlgBaseRoughBlobInspectTool::OnInitDialog | 598-690 | 加载语言资源；建 Tab(粗定位/检测区域/Blob检测)；下拉 Quick/Pattern/无；排序方式4项；创建5个子页 |
| CDlgBaseRoughBlobInspectTool::OnCbnSelchangeCmbSearchtoolType | 692-718 | 类型变化才处理：清 Quick/Pattern 子页图形，index=0，SetTrainState(false)，UpdateDlgItem |
| CDlgBaseRoughBlobInspectTool::OnTcnSelchangeTabBaseRoughTool | 720-727 | →UpdateDlgItem |
| CDlgBaseRoughBlobInspectTool::OnBnClickedChkEnableMask | 729-745 | 掩模按钮使能并 UpdateTrainData(true) |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnSetMaskImage | 747-776 | GetProcessImage→掩模编辑对话框→SetMaskImage |
| CDlgBaseRoughBlobInspectTool::OnBnClickedChkSecondMark | 778-788 | 有输入图则重取训练图 |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnSetCenter | 790-890 | 已训练时打开参考点设置对话框，写回 m_ModelPoint 并 Train |
| CDlgBaseRoughBlobInspectTool::OnBnClickedChkEnableSharpness | 892-897 | 清晰度编辑框使能（未先 UpdateData，滞后一拍） |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnFullImageSearch | 899-933 | 训练搜索框=整幅训练图；已训练则自动重训 |
| CDlgBaseRoughBlobInspectTool::OnCbnSelchangeComboCoordSortMethod | 935-942 | 记录排序方式下标 |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnGetTrainImage | 944-1017 | 校验类型→index=0→校验+写参数→训练图=输入图→掩模尺寸不符则释放→显示训练图 |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnTrain | 1019-1150 | SetTrainImage 后按粗定位类型(0 Quick/1 Pattern/其它)写参数并 Train，显示训练结果图 |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnSearch | 1152-1219 | index=0，写搜索参数，计时 Search(输入图)，状态栏 "T:%.1fms" |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnGrpTrainConfig | 1221-1249 | 训练组 >>/<< 折叠（Tab1 时不响应） |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnGrpSearchConfig | 1251-1279 | 搜索组 >>/<< 折叠（Tab1 时不响应） |
| CDlgBaseRoughBlobInspectTool::OnBnClickedBtnGrpCoordSortDisplay | 1281-1309 | 排序组 >>/<< 折叠（Tab1 时不响应） |
| CDlgBaseRoughBlobInspectTool::OnSetfocusEdtAcceptScore | 1311-1334 | 软键盘(数字+点)输入分数 |
| CDlgBaseRoughBlobInspectTool::OnSetfocusEdtSearchNum | 1336-1359 | 软键盘(纯数字)输入个数 |
| CDlgBaseRoughBlobInspectTool::OnSetfocusEdtSharpness | 1361-1384 | 软键盘输入清晰度，变化写操作日志 level 6 |
| CDlgBaseRoughBlobInspectTool::OnSetfocusEdtCoordSortGap | 1386-1403 | 软键盘(数字+点+符号)输入排序间隔 |

### DlgBaseRoughCircleSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughCircleSearchTool） | 15 | =B |
| CDlgBaseRoughCircleSearchTool::CDlgBaseRoughCircleSearchTool | 17-41 | =B |
| CDlgBaseRoughCircleSearchTool::~CDlgBaseRoughCircleSearchTool | 43-45 | =B |
| CDlgBaseRoughCircleSearchTool::DoDataExchange | 47-71 | =B |
| MESSAGE_MAP（CDlgBaseRoughCircleSearchTool） | 74-99 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateControlDisplayBase | 104-111 | =B（子页 CircleTool/CircleInspectTool） |
| CDlgBaseRoughCircleSearchTool::UpdateTrainDataBase | 113-120 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateSearchDataBase | 122-129 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateSearchResultBase | 131-138 | =B |
| CDlgBaseRoughCircleSearchTool::CheckDlgDataValidationBase | 140-147 | =B |
| CDlgBaseRoughCircleSearchTool::SetSearchToolLevelBase | 149-156 | =B |
| CDlgBaseRoughCircleSearchTool::RemoveImageBase | 158-165 | =B |
| CDlgBaseRoughCircleSearchTool::ClearScreenBase | 167-174 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateDlgItemBase | 176-183 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateControlDisplay | 185-263 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateTrainData | 265-305 | =B（二次标记两行注释掉） |
| CDlgBaseRoughCircleSearchTool::UpdateSearchData | 307-356 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateSearchResult | 358-361 | =B |
| CDlgBaseRoughCircleSearchTool::CheckDlgDataValidation | 363-384 | =B |
| CDlgBaseRoughCircleSearchTool::SetSearchToolLevel | 386-389 | =B |
| CDlgBaseRoughCircleSearchTool::RemoveImage | 391-394 | =B |
| CDlgBaseRoughCircleSearchTool::ClearScreen | 396-399 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateDlgItem | 401-567 | Tab1=圆定位(CircleTool)，Tab2=定位结果(CircleInspectTool)；"无"分支多 UpdateWindow |
| CDlgBaseRoughCircleSearchTool::UpdateTrainControlDisplay | 569-576 | =B |
| CDlgBaseRoughCircleSearchTool::UpdateSearchControlDisplay | 578-589 | 搜索组显隐，个数可见 |
| CDlgBaseRoughCircleSearchTool::UpdateSearchSortControlDisplay | 591-605 | 排序组随开关显隐 |
| CDlgBaseRoughCircleSearchTool::OnInitDialog | 607-699 | Tab：粗定位/圆定位工具/定位结果 |
| CDlgBaseRoughCircleSearchTool::OnCbnSelchangeCmbSearchtoolType | 701-727 | =B |
| CDlgBaseRoughCircleSearchTool::OnTcnSelchangeTabBaseRoughTool | 729-736 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedChkEnableMask | 738-754 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnSetMaskImage | 756-785 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedChkSecondMark | 787-795 | 空（全部注释） |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnSetCenter | 797-898 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedChkEnableSharpness | 900-905 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnFullImageSearch | 907-941 | =B |
| CDlgBaseRoughCircleSearchTool::OnCbnSelchangeComboCoordSortMethod | 943-950 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnGetTrainImage | 952-1025 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnTrain | 1027-1158 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnSearch | 1160-1227 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnGrpTrainConfig | 1229-1257 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnGrpSearchConfig | 1259-1287 | =B |
| CDlgBaseRoughCircleSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1289-1317 | =B |
| CDlgBaseRoughCircleSearchTool::OnSetfocusEdtAcceptScore | 1319-1342 | =B |
| CDlgBaseRoughCircleSearchTool::OnSetfocusEdtSearchNum | 1344-1367 | =B |
| CDlgBaseRoughCircleSearchTool::OnSetfocusEdtSharpness | 1369-1392 | =B |
| CDlgBaseRoughCircleSearchTool::OnSetfocusEdtCoordSortGap | 1394-1411 | =B |

### DlgBaseRoughCombineSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughCombineSearchTool） | 14 | =B |
| CDlgBaseRoughCombineSearchTool::CDlgBaseRoughCombineSearchTool | 16-42 | =B，另 m_bFixWithSearch1=m_bEnableFindLine=FALSE |
| CDlgBaseRoughCombineSearchTool::~CDlgBaseRoughCombineSearchTool | 44-46 | =B |
| CDlgBaseRoughCombineSearchTool::DoDataExchange | 48-74 | =B，另 IDC_CHK_ENABLE_FIX_WITH_SEARCH1、IDC_CHECK_ENABLE_FIND_LINE |
| MESSAGE_MAP（CDlgBaseRoughCombineSearchTool） | 77-104 | =B，另两个勾选框 |
| CDlgBaseRoughCombineSearchTool::UpdateControlDisplayBase | 109-116 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateTrainDataBase | 118-125 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateSearchDataBase | 127-134 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateSearchResultBase | 136-143 | =B |
| CDlgBaseRoughCombineSearchTool::CheckDlgDataValidationBase | 145-152 | =B |
| CDlgBaseRoughCombineSearchTool::SetSearchToolLevelBase | 154-161 | =B |
| CDlgBaseRoughCombineSearchTool::RemoveImageBase | 163-170 | =B |
| CDlgBaseRoughCombineSearchTool::ClearScreenBase | 172-179 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateDlgItemBase | 181-188 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateControlDisplay | 190-268 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateTrainData | 270-314 | =B，另 二次标记⇄m_bAux0ModelPointVisible、找线⇄TrainData.m_bEnableFindLine |
| CDlgBaseRoughCombineSearchTool::UpdateSearchData | 316-365 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateSearchResult | 367-370 | =B |
| CDlgBaseRoughCombineSearchTool::CheckDlgDataValidation | 372-393 | =B |
| CDlgBaseRoughCombineSearchTool::SetSearchToolLevel | 395-398 | =B |
| CDlgBaseRoughCombineSearchTool::RemoveImage | 400-403 | =B |
| CDlgBaseRoughCombineSearchTool::ClearScreen | 405-408 | =B |
| CDlgBaseRoughCombineSearchTool::UpdateDlgItem | 410-570 | 先隐藏找线勾选，Tab0 再显示；Tab1=检查工具，Tab2=定位结果；类型≥2 分支显示 Quick 页但隐藏三按钮 |
| CDlgBaseRoughCombineSearchTool::UpdateTrainControlDisplay | 572-579 | 二次标记随开关可见 |
| CDlgBaseRoughCombineSearchTool::UpdateSearchControlDisplay | 581-592 | 个数可见 |
| CDlgBaseRoughCombineSearchTool::UpdateSearchSortControlDisplay | 594-608 | 排序组随开关显隐 |
| CDlgBaseRoughCombineSearchTool::OnInitDialog | 610-696 | 下拉只有 Quick/Pattern（无"无"）；Tab 粗定位/检查工具/定位结果 |
| CDlgBaseRoughCombineSearchTool::OnCbnSelchangeCmbSearchtoolType | 698-725 | =B |
| CDlgBaseRoughCombineSearchTool::OnTcnSelchangeTabBaseRoughTool | 727-734 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedChkEnableMask | 736-752 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnSetMaskImage | 754-783 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedChkSecondMark | 785-793 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnSetCenter | 795-896 | =B，另启用第二参考点 m_Aux0ModelPoint |
| CDlgBaseRoughCombineSearchTool::OnBnClickedChkEnableSharpness | 898-903 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnFullImageSearch | 905-939 | =B |
| CDlgBaseRoughCombineSearchTool::OnCbnSelchangeComboCoordSortMethod | 941-948 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnGetTrainImage | 950-1023 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnTrain | 1025-1139 | =B，但 default 分支不调 Train，仅清图并报成功 |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnSearch | 1141-1208 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnGrpTrainConfig | 1210-1238 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnGrpSearchConfig | 1240-1268 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1270-1298 | =B |
| CDlgBaseRoughCombineSearchTool::OnSetfocusEdtAcceptScore | 1300-1323 | =B |
| CDlgBaseRoughCombineSearchTool::OnSetfocusEdtSearchNum | 1325-1348 | =B |
| CDlgBaseRoughCombineSearchTool::OnSetfocusEdtSharpness | 1350-1373 | =B |
| CDlgBaseRoughCombineSearchTool::OnSetfocusEdtCoordSortGap | 1375-1392 | =B |
| CDlgBaseRoughCombineSearchTool::OnBnClickedChkEnableFixWithSearch1 | 1395-1399 | 只翻转成员，不写任何参数（外层死开关） |
| CDlgBaseRoughCombineSearchTool::OnBnClickedCheckEnableFindLine | 1401-1408 | 翻转后 index=0 并 UpdateTrainData(true) |

### DlgBaseRoughCornerCircleSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughCornerCircleSearchTool） | 15 | =B |
| CDlgBaseRoughCornerCircleSearchTool::CDlgBaseRoughCornerCircleSearchTool | 17-41 | =B |
| CDlgBaseRoughCornerCircleSearchTool::~CDlgBaseRoughCornerCircleSearchTool | 43-45 | =B |
| CDlgBaseRoughCornerCircleSearchTool::DoDataExchange | 47-71 | =B |
| MESSAGE_MAP（CDlgBaseRoughCornerCircleSearchTool） | 74-99 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateControlDisplayBase | 105-113 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateTrainDataBase | 115-123 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateSearchDataBase | 125-133 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateSearchResultBase | 135-143 | =B |
| CDlgBaseRoughCornerCircleSearchTool::CheckDlgDataValidationBase | 145-153 | =B |
| CDlgBaseRoughCornerCircleSearchTool::SetSearchToolLevelBase | 155-163 | =B |
| CDlgBaseRoughCornerCircleSearchTool::RemoveImageBase | 165-173 | =B |
| CDlgBaseRoughCornerCircleSearchTool::ClearScreenBase | 175-183 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateDlgItemBase | 185-193 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateControlDisplay | 195-273 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateTrainData | 275-312 | =B（赋值顺序不同） |
| CDlgBaseRoughCornerCircleSearchTool::UpdateSearchData | 314-363 | =B，但参数强转为 CBaseRoughCornerSearch* 类型（疑误） |
| CDlgBaseRoughCornerCircleSearchTool::UpdateSearchResult | 365-368 | =B |
| CDlgBaseRoughCornerCircleSearchTool::CheckDlgDataValidation | 370-392 | =B |
| CDlgBaseRoughCornerCircleSearchTool::SetSearchToolLevel | 394-397 | =B |
| CDlgBaseRoughCornerCircleSearchTool::RemoveImage | 399-402 | =B |
| CDlgBaseRoughCornerCircleSearchTool::ClearScreen | 404-407 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateDlgItem | 409-610 | 4 个 Tab：0 粗定位/1 角(CornerTool)/2 圆(CircleTool)/3 定位结果，index=Tab 号 |
| CDlgBaseRoughCornerCircleSearchTool::UpdateTrainControlDisplay | 612-619 | =B |
| CDlgBaseRoughCornerCircleSearchTool::UpdateSearchControlDisplay | 621-631 | 个数可见 |
| CDlgBaseRoughCornerCircleSearchTool::UpdateSearchSortControlDisplay | 633-647 | 排序组随开关显隐 |
| CDlgBaseRoughCornerCircleSearchTool::OnInitDialog | 649-748 | LoadWindowRes 误用 CORNER_SEARCH 资源名；Tab 4 页 |
| CDlgBaseRoughCornerCircleSearchTool::OnTcnSelchangeTabBaseRoughTool | 750-757 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnCbnSelchangeCmbSearchtoolType | 759-786 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedChkEnableMask | 788-804 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnSetMaskImage | 806-835 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedChkSecondMark | 837-840 | 空 |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnSetCenter | 842-942 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedChkEnableSharpness | 944-949 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnFullImageSearch | 951-985 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnCbnSelchangeComboCoordSortMethod | 987-994 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnGetTrainImage | 996-1066 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnTrain | 1068-1193 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnSearch | 1195-1262 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnGrpTrainConfig | 1264-1293 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnGrpSearchConfig | 1295-1323 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1325-1353 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnSetfocusEdtAcceptScore | 1355-1378 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnSetfocusEdtSearchNum | 1380-1403 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnSetfocusEdtSharpness | 1405-1428 | =B |
| CDlgBaseRoughCornerCircleSearchTool::OnSetfocusEdtCoordSortGap | 1430-1447 | =B |

### DlgBaseRoughCornerSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughCornerSearchTool） | 15 | =B |
| CDlgBaseRoughCornerSearchTool::CDlgBaseRoughCornerSearchTool | 17-42 | =B，另 m_bEnableGray=FALSE |
| CDlgBaseRoughCornerSearchTool::~CDlgBaseRoughCornerSearchTool | 44-46 | =B |
| CDlgBaseRoughCornerSearchTool::DoDataExchange | 48-73 | =B，另 IDC_CHK_ENABLE_GRAY |
| MESSAGE_MAP（CDlgBaseRoughCornerSearchTool） | 76-101 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateControlDisplayBase | 106-115 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateTrainDataBase | 117-126 | =B，但灰度检测子页误调 UpdateControlDisplay（非 UpdateTrainData） |
| CDlgBaseRoughCornerSearchTool::UpdateSearchDataBase | 128-137 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateSearchResultBase | 139-148 | =B |
| CDlgBaseRoughCornerSearchTool::CheckDlgDataValidationBase | 150-159 | =B |
| CDlgBaseRoughCornerSearchTool::SetSearchToolLevelBase | 161-170 | =B |
| CDlgBaseRoughCornerSearchTool::RemoveImageBase | 172-181 | =B |
| CDlgBaseRoughCornerSearchTool::ClearScreenBase | 183-192 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateDlgItemBase | 194-203 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateControlDisplay | 205-283 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateTrainData | 285-322 | =B（赋值顺序不同） |
| CDlgBaseRoughCornerSearchTool::UpdateSearchData | 324-377 | =B，另 灰度开关⇄SearchData.m_bEnableGray |
| CDlgBaseRoughCornerSearchTool::UpdateSearchResult | 379-382 | =B |
| CDlgBaseRoughCornerSearchTool::CheckDlgDataValidation | 384-406 | =B |
| CDlgBaseRoughCornerSearchTool::SetSearchToolLevel | 408-411 | =B |
| CDlgBaseRoughCornerSearchTool::RemoveImage | 413-416 | =B |
| CDlgBaseRoughCornerSearchTool::ClearScreen | 418-421 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateDlgItem | 423-637 | 4 个 Tab：1 角(CornerTool) 2 灰度检测(GrayInspect，显示灰度勾选) 3 定位结果(index 也=2，取图调 CornerTool，疑误) |
| CDlgBaseRoughCornerSearchTool::UpdateTrainControlDisplay | 639-646 | =B |
| CDlgBaseRoughCornerSearchTool::UpdateSearchControlDisplay | 648-658 | 个数可见 |
| CDlgBaseRoughCornerSearchTool::UpdateSearchSortControlDisplay | 660-674 | 排序组随开关显隐 |
| CDlgBaseRoughCornerSearchTool::OnInitDialog | 676-777 | Tab：粗定位/角定位/灰度检测/定位结果；建 GrayInspect 子页(20250409) |
| CDlgBaseRoughCornerSearchTool::OnTcnSelchangeTabBaseRoughTool | 779-786 | =B |
| CDlgBaseRoughCornerSearchTool::OnCbnSelchangeCmbSearchtoolType | 788-815 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedChkEnableMask | 817-833 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnSetMaskImage | 835-864 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedChkSecondMark | 866-869 | 空 |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnSetCenter | 871-971 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedChkEnableSharpness | 973-978 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnFullImageSearch | 980-1014 | =B |
| CDlgBaseRoughCornerSearchTool::OnCbnSelchangeComboCoordSortMethod | 1016-1023 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnGetTrainImage | 1025-1095 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnTrain | 1097-1234 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnSearch | 1236-1303 | =B，但调用 Search(输入图, tmpResultImg) 重载 |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnGrpTrainConfig | 1305-1334 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnGrpSearchConfig | 1336-1364 | =B |
| CDlgBaseRoughCornerSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1366-1394 | =B |
| CDlgBaseRoughCornerSearchTool::OnSetfocusEdtAcceptScore | 1396-1419 | =B |
| CDlgBaseRoughCornerSearchTool::OnSetfocusEdtSearchNum | 1421-1444 | =B |
| CDlgBaseRoughCornerSearchTool::OnSetfocusEdtSharpness | 1446-1469 | =B |
| CDlgBaseRoughCornerSearchTool::OnSetfocusEdtCoordSortGap | 1471-1488 | =B |

### DlgBaseRoughDMCodeReadTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughDMCodeReadTool） | 14 | =B |
| CDlgBaseRoughDMCodeReadTool::CDlgBaseRoughDMCodeReadTool | 16-40 | =B |
| CDlgBaseRoughDMCodeReadTool::~CDlgBaseRoughDMCodeReadTool | 42-44 | =B |
| CDlgBaseRoughDMCodeReadTool::DoDataExchange | 46-70 | =B |
| MESSAGE_MAP（CDlgBaseRoughDMCodeReadTool） | 73-98 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateControlDisplayBase | 104-110 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateTrainDataBase | 112-118 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateSearchDataBase | 120-126 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateSearchResultBase | 128-134 | =B |
| CDlgBaseRoughDMCodeReadTool::CheckDlgDataValidationBase | 136-142 | =B |
| CDlgBaseRoughDMCodeReadTool::SetSearchToolLevelBase | 144-150 | =B |
| CDlgBaseRoughDMCodeReadTool::RemoveImageBase | 152-158 | =B |
| CDlgBaseRoughDMCodeReadTool::ClearScreenBase | 160-166 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateDlgItemBase | 168-174 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateControlDisplay | 176-254 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateTrainData | 256-296 | =B，另 二次标记⇄m_bAux0ModelPointVisible |
| CDlgBaseRoughDMCodeReadTool::UpdateSearchData | 298-347 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateSearchResult | 349-352 | =B |
| CDlgBaseRoughDMCodeReadTool::CheckDlgDataValidation | 354-375 | =B |
| CDlgBaseRoughDMCodeReadTool::SetSearchToolLevel | 377-380 | =B |
| CDlgBaseRoughDMCodeReadTool::RemoveImage | 382-385 | =B |
| CDlgBaseRoughDMCodeReadTool::ClearScreen | 387-390 | =B |
| CDlgBaseRoughDMCodeReadTool::UpdateDlgItem | 392-518 | 只有 2 个 Tab：0 粗定位/1 DM 读取(index=1) |
| CDlgBaseRoughDMCodeReadTool::UpdateTrainControlDisplay | 520-527 | 二次标记随开关可见 |
| CDlgBaseRoughDMCodeReadTool::UpdateSearchControlDisplay | 529-540 | 个数可见 |
| CDlgBaseRoughDMCodeReadTool::UpdateSearchSortControlDisplay | 542-556 | 排序组随开关显隐 |
| CDlgBaseRoughDMCodeReadTool::OnInitDialog | 558-643 | 下拉第3项=固定位置定位(IDS_CMB_BASE_ROUGH_FIX_POS_SEARCH_TOOL)；Tab 粗定位/DM读取 |
| CDlgBaseRoughDMCodeReadTool::OnCbnSelchangeCmbSearchtoolType | 645-671 | =B |
| CDlgBaseRoughDMCodeReadTool::OnTcnSelchangeTabBaseRoughTool | 673-680 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedChkEnableMask | 682-698 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnSetMaskImage | 700-729 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedChkSecondMark | 731-741 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnSetCenter | 743-851 | =B，另 case2 以整图为 ROI，支持第二参考点 |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedChkEnableSharpness | 853-858 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnFullImageSearch | 860-894 | =B |
| CDlgBaseRoughDMCodeReadTool::OnCbnSelchangeComboCoordSortMethod | 896-903 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnGetTrainImage | 905-981 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnTrain | 983-1105 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnSearch | 1107-1175 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnGrpTrainConfig | 1177-1205 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnGrpSearchConfig | 1207-1235 | =B |
| CDlgBaseRoughDMCodeReadTool::OnBnClickedBtnGrpCoordSortDisplay | 1237-1265 | =B |
| CDlgBaseRoughDMCodeReadTool::OnSetfocusEdtAcceptScore | 1267-1290 | =B |
| CDlgBaseRoughDMCodeReadTool::OnSetfocusEdtSearchNum | 1292-1309 | =B |
| CDlgBaseRoughDMCodeReadTool::OnSetfocusEdtSharpness | 1311-1334 | =B |
| CDlgBaseRoughDMCodeReadTool::OnSetfocusEdtCoordSortGap | 1336-1353 | =B |

### DlgBaseRoughGrayInspectTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughGrayInspectTool） | 15 | =B |
| CDlgBaseRoughGrayInspectTool::CDlgBaseRoughGrayInspectTool | 17-41 | =B |
| CDlgBaseRoughGrayInspectTool::~CDlgBaseRoughGrayInspectTool | 43-45 | =B |
| CDlgBaseRoughGrayInspectTool::DoDataExchange | 47-71 | =B |
| MESSAGE_MAP（CDlgBaseRoughGrayInspectTool） | 74-99 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateControlDisplayBase | 104-111 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateTrainDataBase | 113-120 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateSearchDataBase | 122-129 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateSearchResultBase | 131-138 | =B |
| CDlgBaseRoughGrayInspectTool::CheckDlgDataValidationBase | 140-147 | =B |
| CDlgBaseRoughGrayInspectTool::SetSearchToolLevelBase | 149-156 | =B |
| CDlgBaseRoughGrayInspectTool::RemoveImageBase | 158-165 | =B |
| CDlgBaseRoughGrayInspectTool::ClearScreenBase | 167-174 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateDlgItemBase | 176-183 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateControlDisplay | 185-263 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateTrainData | 265-303 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateSearchData | 305-354 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateSearchResult | 356-359 | =B |
| CDlgBaseRoughGrayInspectTool::CheckDlgDataValidation | 361-382 | =B |
| CDlgBaseRoughGrayInspectTool::SetSearchToolLevel | 384-387 | =B |
| CDlgBaseRoughGrayInspectTool::RemoveImage | 389-392 | =B |
| CDlgBaseRoughGrayInspectTool::ClearScreen | 394-397 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateDlgItem | 399-560 | Tab1=检测区域(InspectArea)，Tab2=灰度检测(GrayInspect) |
| CDlgBaseRoughGrayInspectTool::UpdateTrainControlDisplay | 562-569 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateSearchControlDisplay | 571-582 | =B |
| CDlgBaseRoughGrayInspectTool::UpdateSearchSortControlDisplay | 584-598 | =B |
| CDlgBaseRoughGrayInspectTool::OnInitDialog | 600-692 | Tab：粗定位/检测区域/灰度检测工具 |
| CDlgBaseRoughGrayInspectTool::OnCbnSelchangeCmbSearchtoolType | 694-721 | =B |
| CDlgBaseRoughGrayInspectTool::OnTcnSelchangeTabBaseRoughTool | 723-730 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedChkEnableMask | 732-748 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnSetMaskImage | 750-779 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedChkSecondMark | 781-784 | 空 |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnSetCenter | 786-886 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedChkEnableSharpness | 888-893 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnFullImageSearch | 895-929 | =B |
| CDlgBaseRoughGrayInspectTool::OnCbnSelchangeComboCoordSortMethod | 931-938 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnGetTrainImage | 940-1008 | =B，但缺 m_pSearchTool 判空 |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnTrain | 1010-1142 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnSearch | 1144-1211 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnGrpTrainConfig | 1213-1241 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnGrpSearchConfig | 1243-1271 | =B |
| CDlgBaseRoughGrayInspectTool::OnBnClickedBtnGrpCoordSortDisplay | 1273-1301 | =B |
| CDlgBaseRoughGrayInspectTool::OnSetfocusEdtAcceptScore | 1303-1326 | =B |
| CDlgBaseRoughGrayInspectTool::OnSetfocusEdtSearchNum | 1328-1351 | =B |
| CDlgBaseRoughGrayInspectTool::OnSetfocusEdtSharpness | 1353-1376 | =B |
| CDlgBaseRoughGrayInspectTool::OnSetfocusEdtCoordSortGap | 1378-1395 | =B |

### DlgBaseRoughGrayRectSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughGrayRectSearchTool） | 15 | MFC 动态类宏 |
| CDlgBaseRoughGrayRectSearchTool::CDlgBaseRoughGrayRectSearchTool | 17-41 | 缺省值同 B 模板 |
| CDlgBaseRoughGrayRectSearchTool::~CDlgBaseRoughGrayRectSearchTool | 43-45 | 空 |
| CDlgBaseRoughGrayRectSearchTool::DoDataExchange | 47-71 | 同 B 模板的 DDX |
| MESSAGE_MAP（CDlgBaseRoughGrayRectSearchTool） | 74-101 | 同 B，另 4 个编辑框 KILLFOCUS（空实现） |
| CDlgBaseRoughGrayRectSearchTool::UpdateControlDisplayBase | 105-112 | 自身+Quick/Pattern/GrayArea/Rect 子页 |
| CDlgBaseRoughGrayRectSearchTool::UpdateTrainDataBase | 114-122 | 同上 UpdateTrainData |
| CDlgBaseRoughGrayRectSearchTool::UpdateSearchDataBase | 124-131 | 同上 UpdateSearchData |
| CDlgBaseRoughGrayRectSearchTool::UpdateSearchResultBase | 133-140 | 同上 UpdateSearchResult |
| CDlgBaseRoughGrayRectSearchTool::CheckDlgDataValidationBase | 142-149 | 同上 CheckDlgDataValidation |
| CDlgBaseRoughGrayRectSearchTool::SetSearchToolLevelBase | 151-158 | 同上 SetSearchToolLevel |
| CDlgBaseRoughGrayRectSearchTool::RemoveImageBase | 160-167 | 同上 RemoveImage |
| CDlgBaseRoughGrayRectSearchTool::ClearScreenBase | 169-176 | 同上 ClearScreen |
| CDlgBaseRoughGrayRectSearchTool::UpdateDlgItemBase | 178-185 | 同上 UpdateDlgItem |
| CDlgBaseRoughGrayRectSearchTool::UpdateControlDisplay | 187-265 | 同 B 模板 |
| CDlgBaseRoughGrayRectSearchTool::UpdateTrainData | 267-304 | 通道/类型/掩模 ⇄ CBaseRoughGrayRectSearchTrainDataParam |
| CDlgBaseRoughGrayRectSearchTool::UpdateSearchData | 306-355 | 分数/个数/清晰度/排序 ⇄ CBaseRoughGrayRectSearchSearchDataParam |
| CDlgBaseRoughGrayRectSearchTool::UpdateSearchResult | 357-360 | 空（注释） |
| CDlgBaseRoughGrayRectSearchTool::CheckDlgDataValidation | 362-383 | 同 B 模板钳位 |
| CDlgBaseRoughGrayRectSearchTool::SetSearchToolLevel | 385-388 | 空 |
| CDlgBaseRoughGrayRectSearchTool::RemoveImage | 390-393 | 空 |
| CDlgBaseRoughGrayRectSearchTool::ClearScreen | 395-398 | 空 |
| CDlgBaseRoughGrayRectSearchTool::UpdateDlgItem | 400-546 | 判空；Tab0 粗定位(类型2 显 Quick 页但隐搜索钮)/Tab1 灰度区域/Tab2 矩形(RectTool)，不自动取图 |
| CDlgBaseRoughGrayRectSearchTool::UpdateTrainControlDisplay | 549-563 | 训练组显隐，含取图/训练按钮；二次标记、设中心恒隐藏 |
| CDlgBaseRoughGrayRectSearchTool::UpdateSearchControlDisplay | 565-575 | 搜索组显隐，个数可见 |
| CDlgBaseRoughGrayRectSearchTool::UpdateSearchSortControlDisplay | 577-591 | 排序组随开关显隐 |
| CDlgBaseRoughGrayRectSearchTool::OnInitDialog | 593-681 | Tab：粗定位/灰度区域定位工具/矩形定位工具；下拉 Quick/Pattern/无；建4个子页 |
| CDlgBaseRoughGrayRectSearchTool::OnTcnSelchangeTabBaseRoughTool | 683-690 | →UpdateDlgItem |
| CDlgBaseRoughGrayRectSearchTool::OnCbnSelchangeCmbSearchtoolType | 692-713 | 类型变化：清子页图形→UpdateDlgItem→自动取训练图（不 SetTrainState） |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedChkSecondMark | 715-719 | 空 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnGetTrainImage | 721-769 | 判空/判输入图→index=0→校验+写参数→训练图=输入图→显示（无类型校验、无成功提示） |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnTrain | 771-894 | index=0；0 Quick/1 Pattern 训练；"无"分支先报成功再 UpdateTrainData+Train(20240905) |
| CDlgBaseRoughGrayRectSearchTool::OnCbnSelchangeComboCoordSortMethod | 896-903 | 记录排序方式下标 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnSetCenter | 905-983 | 整体注释掉，空操作 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnFullImageSearch | 985-1017 | 搜索框=整图；重训失败时 m_bStatusBarFlag 仍置 TRUE（疑误） |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedChkEnableMask | 1019-1035 | 掩模按钮使能+UpdateTrainData(true) |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnSetMaskImage | 1037-1066 | 掩模编辑对话框→SetMaskImage |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnSearch | 1068-1116 | index=0；写搜索参数→Search；状态栏不带耗时 |
| CDlgBaseRoughGrayRectSearchTool::OnSetfocusEdtAcceptScore | 1118-1141 | 软键盘输入分数 |
| CDlgBaseRoughGrayRectSearchTool::OnKillfocusEdtAcceptScore | 1143-1146 | 空 |
| CDlgBaseRoughGrayRectSearchTool::OnSetfocusEdtSearchNum | 1148-1171 | 软键盘输入个数 |
| CDlgBaseRoughGrayRectSearchTool::OnKillfocusEdtSearchNum | 1173-1176 | 空 |
| CDlgBaseRoughGrayRectSearchTool::OnSetfocusEdtSharpness | 1178-1201 | 软键盘输入清晰度并记操作日志 |
| CDlgBaseRoughGrayRectSearchTool::OnKillfocusEdtSharpness | 1203-1206 | 空 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedChkEnableSharpness | 1208-1213 | 清晰度编辑框使能（滞后一拍） |
| CDlgBaseRoughGrayRectSearchTool::OnSetfocusEdtCoordSortGap | 1215-1232 | 软键盘输入排序间隔 |
| CDlgBaseRoughGrayRectSearchTool::OnKillfocusEdtCoordSortGap | 1234-1238 | 空 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnGrpTrainConfig | 1240-1269 | 训练组折叠 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnGrpSearchConfig | 1271-1299 | 搜索组折叠 |
| CDlgBaseRoughGrayRectSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1301-1329 | 排序组折叠 |

### DlgBaseRoughLineSearchTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughLineSearchTool） | 14 | =B |
| CDlgBaseRoughLineSearchTool::CDlgBaseRoughLineSearchTool | 16-40 | =B |
| CDlgBaseRoughLineSearchTool::~CDlgBaseRoughLineSearchTool | 42-44 | =B |
| CDlgBaseRoughLineSearchTool::DoDataExchange | 46-71 | =B |
| MESSAGE_MAP（CDlgBaseRoughLineSearchTool） | 74-99 | =B |
| CDlgBaseRoughLineSearchTool::UpdateControlDisplayBase | 104-110 | =B |
| CDlgBaseRoughLineSearchTool::UpdateTrainDataBase | 112-118 | =B |
| CDlgBaseRoughLineSearchTool::UpdateSearchDataBase | 120-126 | =B |
| CDlgBaseRoughLineSearchTool::UpdateSearchResultBase | 128-134 | =B |
| CDlgBaseRoughLineSearchTool::CheckDlgDataValidationBase | 136-142 | =B |
| CDlgBaseRoughLineSearchTool::SetSearchToolLevelBase | 144-150 | =B |
| CDlgBaseRoughLineSearchTool::RemoveImageBase | 152-158 | =B |
| CDlgBaseRoughLineSearchTool::ClearScreenBase | 160-166 | =B |
| CDlgBaseRoughLineSearchTool::UpdateDlgItemBase | 168-174 | =B |
| CDlgBaseRoughLineSearchTool::UpdateControlDisplay | 176-254 | =B |
| CDlgBaseRoughLineSearchTool::UpdateTrainData | 256-296 | =B（二次标记两行注释） |
| CDlgBaseRoughLineSearchTool::UpdateSearchData | 298-347 | =B |
| CDlgBaseRoughLineSearchTool::UpdateSearchResult | 349-352 | =B |
| CDlgBaseRoughLineSearchTool::CheckDlgDataValidation | 354-375 | =B |
| CDlgBaseRoughLineSearchTool::SetSearchToolLevel | 377-380 | =B |
| CDlgBaseRoughLineSearchTool::RemoveImage | 382-385 | =B |
| CDlgBaseRoughLineSearchTool::ClearScreen | 387-390 | =B |
| CDlgBaseRoughLineSearchTool::UpdateDlgItem | 392-518 | 只有 2 个 Tab：0 粗定位/1 线定位(LineTool) |
| CDlgBaseRoughLineSearchTool::UpdateTrainControlDisplay | 520-527 | =B |
| CDlgBaseRoughLineSearchTool::UpdateSearchControlDisplay | 529-540 | 个数可见 |
| CDlgBaseRoughLineSearchTool::UpdateSearchSortControlDisplay | 542-556 | 排序组随开关显隐 |
| CDlgBaseRoughLineSearchTool::OnInitDialog | 558-643 | Tab：粗定位/线定位工具 |
| CDlgBaseRoughLineSearchTool::OnCbnSelchangeCmbSearchtoolType | 645-671 | =B |
| CDlgBaseRoughLineSearchTool::OnTcnSelchangeTabBaseRoughTool | 673-680 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedChkEnableMask | 682-698 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnSetMaskImage | 700-729 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedChkSecondMark | 731-739 | 空（注释） |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnSetCenter | 741-842 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedChkEnableSharpness | 844-849 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnFullImageSearch | 851-885 | =B |
| CDlgBaseRoughLineSearchTool::OnCbnSelchangeComboCoordSortMethod | 887-894 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnGetTrainImage | 896-969 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnTrain | 971-1102 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnSearch | 1104-1171 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnGrpTrainConfig | 1173-1201 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnGrpSearchConfig | 1203-1231 | =B |
| CDlgBaseRoughLineSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1233-1261 | =B |
| CDlgBaseRoughLineSearchTool::OnSetfocusEdtAcceptScore | 1263-1286 | =B |
| CDlgBaseRoughLineSearchTool::OnSetfocusEdtSearchNum | 1288-1311 | =B |
| CDlgBaseRoughLineSearchTool::OnSetfocusEdtSharpness | 1313-1336 | =B |
| CDlgBaseRoughLineSearchTool::OnSetfocusEdtCoordSortGap | 1338-1355 | =B |

### DlgBaseRoughQRCodeReadTool.cpp

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC（CDlgBaseRoughQRCodeReadTool） | 14 | =B |
| CDlgBaseRoughQRCodeReadTool::CDlgBaseRoughQRCodeReadTool | 16-40 | =B |
| CDlgBaseRoughQRCodeReadTool::~CDlgBaseRoughQRCodeReadTool | 42-44 | =B |
| CDlgBaseRoughQRCodeReadTool::DoDataExchange | 46-70 | =B |
| MESSAGE_MAP（CDlgBaseRoughQRCodeReadTool） | 73-98 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateControlDisplayBase | 103-109 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateTrainDataBase | 111-117 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateSearchDataBase | 119-125 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateSearchResultBase | 127-133 | =B |
| CDlgBaseRoughQRCodeReadTool::CheckDlgDataValidationBase | 135-141 | =B |
| CDlgBaseRoughQRCodeReadTool::SetSearchToolLevelBase | 143-149 | =B |
| CDlgBaseRoughQRCodeReadTool::RemoveImageBase | 151-157 | =B |
| CDlgBaseRoughQRCodeReadTool::ClearScreenBase | 159-165 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateDlgItemBase | 167-173 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateControlDisplay | 175-253 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateTrainData | 255-295 | =B，另 二次标记⇄m_bAux0ModelPointVisible |
| CDlgBaseRoughQRCodeReadTool::UpdateSearchData | 297-346 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateSearchResult | 348-351 | =B |
| CDlgBaseRoughQRCodeReadTool::CheckDlgDataValidation | 353-374 | =B |
| CDlgBaseRoughQRCodeReadTool::SetSearchToolLevel | 376-379 | =B |
| CDlgBaseRoughQRCodeReadTool::RemoveImage | 381-384 | =B |
| CDlgBaseRoughQRCodeReadTool::ClearScreen | 386-389 | =B |
| CDlgBaseRoughQRCodeReadTool::UpdateDlgItem | 391-517 | 只有 2 个 Tab：0 粗定位/1 QR 读取(index=1) |
| CDlgBaseRoughQRCodeReadTool::UpdateTrainControlDisplay | 519-526 | 二次标记随开关可见 |
| CDlgBaseRoughQRCodeReadTool::UpdateSearchControlDisplay | 528-539 | 个数可见 |
| CDlgBaseRoughQRCodeReadTool::UpdateSearchSortControlDisplay | 541-555 | 排序组随开关显隐 |
| CDlgBaseRoughQRCodeReadTool::OnInitDialog | 557-642 | 下拉第3项=固定位置定位；Tab 粗定位/QR读取 |
| CDlgBaseRoughQRCodeReadTool::OnCbnSelchangeCmbSearchtoolType | 644-670 | =B |
| CDlgBaseRoughQRCodeReadTool::OnTcnSelchangeTabBaseRoughTool | 672-679 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedChkEnableMask | 681-697 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnSetMaskImage | 699-728 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedChkSecondMark | 730-740 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnSetCenter | 742-850 | =B，另 case2 以整图为 ROI，支持第二参考点 |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedChkEnableSharpness | 852-857 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnFullImageSearch | 859-893 | =B |
| CDlgBaseRoughQRCodeReadTool::OnCbnSelchangeComboCoordSortMethod | 895-902 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnGetTrainImage | 904-976 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnTrain | 978-1099 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnSearch | 1101-1167 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnGrpTrainConfig | 1169-1197 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnGrpSearchConfig | 1199-1227 | =B |
| CDlgBaseRoughQRCodeReadTool::OnBnClickedBtnGrpCoordSortDisplay | 1229-1257 | =B |
| CDlgBaseRoughQRCodeReadTool::OnSetfocusEdtAcceptScore | 1259-1282 | =B |
| CDlgBaseRoughQRCodeReadTool::OnSetfocusEdtSearchNum | 1284-1301 | =B |
| CDlgBaseRoughQRCodeReadTool::OnSetfocusEdtSharpness | 1303-1326 | =B |
| CDlgBaseRoughQRCodeReadTool::OnSetfocusEdtCoordSortGap | 1328-1345 | =B |

## 工作原理

### 1. 架构：外壳页 + Tab 子页，Tab 号就是"调试时走工具链哪一段"

- `CDlgSearch`（定位工具设置主对话框）为每种复合定位工具持有一个外壳对话框指针（`DlgSearch.h:174-184`），构造时 new（`DlgSearch.cpp:68-78`），按工具类型 `Create` 到主 Tab 控件里（如 `DlgSearch.cpp:2597-2598`）。
- 外壳页自身只管"粗定位"那一段的公共参数（通道、粗定位类型、掩模、分数、个数、清晰度、坐标排序），其余精定位/检测参数放在嵌入 `m_TabBaseRoughTool` 的子页对话框里（`OnInitDialog` 中 `Create(IDD_xxx, &m_TabBaseRoughTool)`，子页矩形 = Tab 客户区 `rect.top += 20`，Blob:657-684）。
- **Tab 号 ⇄ `m_pSearchTool->m_nBaseSearchToolIndex`**（`BaseSearchTool.h:265` 注释"基础工具，TapCtrl 索引"）。`UpdateDlgItem` 每次切 Tab 都写这个索引（Blob:404-557）。工具的 `Train()/IsTrained()/SetTrainState()/Search()` 都按它分派（`BaseRoughBlobInspectTool.cpp:2213/2349/2381/4138`）：
  - `-1` = 运行态全流程（缺省值 `BaseSearchTool.cpp:25`；`CDlgSearch::OnOK/OnCancel/OnBtnSearchExe/OnBnClickedBtnSearchExe2/3` 都复位为 -1：`DlgSearch.cpp:1123/1285/3370/3522/3714`）。搜索时 -1 再按粗定位类型走 `BaseQuickToolSearch/BasePatternToolSearch/BaseBlobToolSearch` 的完整链（`BaseRoughBlobInspectTool.cpp:4140-4157`）。
  - `0` = 只训练/只搜索粗定位段：再按 `TrainData.m_nBaseRoughSearchToolIndex` 0/1/2 走 `QuickToolTrain/PatternToolTrain/BaseToolTrain`（`BaseRoughBlobInspectTool.cpp:2222-2239`）。
  - `1..3` = 对应子页工具（检测区域、圆、角……），由子页自己的取图/训练/搜索按钮驱动。
- 粗定位类型下拉 `IDC_CMB_SEARCHTOOL_TYPE`：0 = 几何快速（`IDS_CMB_QUICK_SEARCH_TOOL`，子页 `CDlgBaseQuickTool`），1 = 灰度模板（`IDS_CMB_PATTERN_SEARCH_TOOL`，子页 `CDlgBasePatternTool`），2 = "无"（子页 `CDlgBaseEmptyTool`）或 DM/QR 里的"固定位置定位"（`IDS_CMB_BASE_ROUGH_FIX_POS_SEARCH_TOOL`）。组合工具只有前两项（Combine:655-657，没有"无"）。

各外壳页的 Tab 与差异一览（文件:行）：

| 外壳页 | Tab0 | Tab1 | Tab2 | Tab3 | 个数/排序组 | 二次标记 | 其它 |
|---|---|---|---|---|---|---|---|
| BlobInspect | 粗定位 | 检测区域 InspectArea | Blob 检测 | – | 恒隐藏 (Blob:575-595) | 隐藏 | 基线 |
| GrayInspect | 粗定位 | 检测区域 InspectArea | 灰度检测 | – | 恒隐藏 | 隐藏 | 取图缺判空 |
| CircleSearch | 粗定位 | 圆定位 CircleTool | 定位结果 CircleInspect | – | 可见 (Circle:584-604) | 隐藏 | |
| LineSearch | 粗定位 | 线定位 LineTool | – | – | 可见 | 隐藏 | |
| CombineSearch | 粗定位 | 检查工具 CombineRoughSearch | 定位结果 CombineRoughInspect | – | 可见 | **可见且接 Aux0** | 找线勾选、FixWithSearch1 |
| CornerSearch | 粗定位 | 角定位 CornerTool | 灰度检测 GrayInspect | 定位结果 CornerInspect | 可见 | 隐藏 | 灰度勾选 m_bEnableGray |
| CornerCircleSearch | 粗定位 | 角定位 | 圆定位 | 定位结果 CornerCircleInspect | 可见 | 隐藏 | |
| DMCodeRead / QRCodeRead | 粗定位 | DM / QR 读取 | – | – | 可见 | **可见且接 Aux0** | 第 3 类型=固定位置 |
| GrayRectSearch | 粗定位 | 灰度区域 GrayArea | 矩形 RectTool | – | 可见 | 隐藏 | 见 §5 |

### 2. 参数：控件 ↔ 配置字段 ↔ 含义/单位/缺省/校验

参数对象读写一律"读-改-写"：`m_pSearchTool->GetXxxParam(m_pDlgParent->m_pXxxParam)` 拉出整份参数到父窗共享缓冲 → 强转成具体类型 → **只改本页负责的字段** → `SetXxxParam` 写回（Blob:271-289, 311-335）。多个子页因此能各改各的字段而互不覆盖；复刻时参数对象必须支持这种局部更新。

| 控件 | 字段（参数对象） | 含义 / 取值 | 缺省（界面构造） | 校验 `CheckDlgDataValidation` |
|---|---|---|---|---|
| `IDC_RADIO_CHANNEL_GRAY/R/G/B`（DDX_Radio） | TrainData `m_nImageChannel` | 0 灰度、1 R、2 G、3 B；仅训练图为 RGB24/RGB32 时显示（Blob:210-223,233-246） | 0 | 无 |
| `IDC_CMB_SEARCHTOOL_TYPE` | TrainData `m_nBaseRoughSearchToolIndex` | 粗定位类型 0/1/2，见 §1 | 0 | 无 |
| `IDC_CHK_ENABLE_MASK` + `IDC_BTN_SET_MASK_IMAGE` | TrainData `m_bMaskEnable`；掩模图经 `SetMaskImage` | 训练掩模开关；按钮仅在开时可用 | FALSE | 无 |
| `IDC_CHK_SECOND_MARK` | TrainGui `m_bAux0ModelPointVisible` | 第二参考点（辅助 Mark 点）；只在 Combine/DM/QR 接线（Combine:288,305；DM:274,289） | FALSE | 无 |
| `IDC_EDT_ACCEPT_SCORE` | SearchData `m_dAcceptScore` | 匹配分数阈值，无量纲 | 0.8 | ∉[0,1] → 0.8 |
| `IDC_EDT_SEARCH_NUM` | SearchData `m_nSearchNum` | 搜索个数 | 1 | <1 → 1 |
| `IDC_CHK_ENABLE_SHARPNESS` / `IDC_EDT_SHARPNESS` | SearchData `m_bEnableSharpness` / `m_dSharpThre` | 清晰度判定开关与阈值（无量纲） | FALSE / 0.5 | 阈值∉[0,1] → 0.5 |
| `IDC_CHK_COORD_SORT_ENABLE` | SearchData `m_bCoordSortEnable` | 多结果按坐标排序开关 | FALSE | 无 |
| `IDC_COMBO_COORD_SORT_METHOD` | SearchData `m_nCoordSortMethod`（`CoordSortMethod`） | 0 `eCoordXOnly` 按 X；1 `eCoordYOnly` 按 Y；2 `eCoordXFirst` 先 X 后 Y；3 `eCoordYFirst` 先 Y 后 X（`Include/svDef.h:143-149`） | 0 | 无 |
| `IDC_EDT_COORD_SORT_GAP` | SearchData `m_dCoordSortGap` | 分行/分列容差，像素 | 64 | <0 → 64 |
| `IDC_RADIO_COORD_SORT_ORDER_X_DE/AS`、`_Y_DE/AS` | SearchData `m_nCoordSortOrderX/Y`（`SortOrder`） | 0 `eDescending` 降序，1 `eAscending` 升序（`svDef.h:136-140`） | 0（但工具参数缺省是 eAscending，`BaseRoughBlobInspectTool.h:159-160`，回显后为升序） | 无 |
| `IDC_CHECK_ENABLE_FIND_LINE`（仅 Combine） | TrainData `m_bEnableFindLine` | 组合工具启用找线（Combine:292,310,1401-1408） | FALSE | 无 |
| `IDC_CHK_ENABLE_FIX_WITH_SEARCH1`（仅 Combine 外壳） | 外壳页**不写任何参数**（Combine:1395-1399） | 真正生效的是内层 `DlgBaseCombineRoughSearchTool.cpp:404/434` 写的 SearchData `m_bFixWithSearch1`，算法在 `BaseRoughCombineSearchTool.cpp:4621` 等处用 | FALSE | 无 |
| `IDC_CHK_ENABLE_GRAY`（仅 Corner，Tab2 显示） | SearchData `m_bEnableGray` | 角定位后做灰度检测（Corner:353,373,571） | FALSE | 无 |

持久化：本层不直接读写配置文件；参数对象由工具类序列化（如 `BaseRoughCombineSearchTool.cpp:919/1177-1181` 的 XML 读写），属于其它分片。

### 3. 按钮动作与调用链（Blob 模板，其余 =B 除非另注）

**获取训练图** `OnBnClickedBtnGetTrainImage`（Blob:944-1017）
1. `m_pSearchTool` 为空直接返回；输入图无效 → 状态栏"获取训练图像失败/输入图像数据为空"。
2. 工具类型必须是本页对应的 `eBaseRoughXxxTool`，否则状态栏"定位工具类型异常"并 `m_bTrainDataUpdated=FALSE`；类型对则 `m_nBaseSearchToolIndex = 0`。
3. `m_dlgBaseQuickTool.m_bBaseQuickToolFeature = FALSE`（取图阶段不提特征）；依次 `CheckDlgDataValidation` 自身/Quick/Pattern，`UpdateTrainData(true)` 自身/Quick/Pattern。
4. `m_imageTrain = m_imageInput`；掩模开着且尺寸与训练图不符 → `m_imageMask.Release()`。
5. `m_comboDisplayType.SetCurSel(1)`（1 = 显示训练图）→ `UpdateGuiDisplay` → 刷新控件 → 状态栏硬编码"获取训练图像成功"（Blob:1014）。

**训练** `OnBnClickedBtnTrain`（Blob:1019-1150）：校验训练图、类型 → index=0 → 三处校验 → `SetTrainImage(m_imageTrain)` → 按 `m_nSearchToolType`：
- 0：`m_bBaseQuickToolFeature = TRUE`，写自身 + Quick 训练参数 → `Train()`；成功则 `GetTrainResultImage` 贴到 Quick 子页模板预览、状态栏"训练成功"、`m_bTrainDataUpdated=TRUE`、`m_bSearchDataUpdated=FALSE`；失败则 `GetResultErrInfo()` 进状态栏。
- 1：同上但写 Pattern 参数、预览贴到 Pattern 子页。
- 其它（"无"/固定位置）：写自身参数后 `Train()`（Combine 例外：不训练直接报成功，Combine:1122-1136）。

**搜索** `OnBnClickedBtnSearch`（Blob:1152-1219）：类型校验 → index=0 → 校验 → `UpdateData(TRUE)` → 写自身/Quick/Pattern 搜索参数 → `scTimer t` → `Search(m_imageInput)`（Corner 用 `Search(m_imageInput, tmpResultImg)` 重载，Corner:1273-1274）→ 无论成败 `m_imageResult = m_imageInput`、`SetCurSel(2)`（2 = 显示结果图）；成功状态栏附 `"T:%.1fms"`（`t.GetTimeMilli(TRUE)`），失败附 `GetResultErrInfo()`；`m_bSearchDataUpdated` 置成败。

**设置参考点（Mark 点）** `OnBnClickedBtnSetCenter`（Blob:790-890）——界面里藏着的坐标换算：
- 前提 `IsTrained()`，否则状态栏"打开提取界面失败/定位工具未训练"。index=0。
- 训练 ROI 外接矩形 `rcTrain`：类型 0 取 `TrainGui.m_QuickTrainAffineRect.BoundingBox()`，类型 1 取 `m_PatternTrainRect.BoundingBox()`，DM/QR 类型 2 取整幅训练图 `scRect(0,0,W,H)`（DM:776-781）；`imagePattern = imageTrain.GetSubImage(rcTrain)`。
- 换到 ROI 局部坐标：$p_{roi} = p_{model} - UL(rcTrain)$，其中 $p_{model}$ = `TrainGui.m_ModelPoint`；Combine/DM/QR 若 `m_bAux0ModelPointVisible` 再追加 $p^{aux}_{roi} = p^{aux}_{model} - UL$。
- 打开 `CDlgPatternCenterSet(imagePattern, vecModelPointRoi, imageTrain, rcTrain, TRUE, this)`（第 5 参 TRUE；GrayRect 被注释的旧版传 FALSE），OK 后 `GetPatternCenter(vec, nType)`，写回 $p_{model} = vec[0] + UL$（辅助点 $= vec[1] + UL$），`SetTrainGuiParam` → **立即 `Train()` 重训**（不看返回值）→ 显示训练图。

**全图搜索** `OnBnClickedBtnFullImageSearch`（Blob:899-933）：训练图有效时 index=0，`TrainGui.m_SearchRect.Set(0, 0, W, H)`（整幅训练图），刷新；若已训练则自动重训，状态栏"全图搜索设置成功，模板已重新训练"或"全图搜索设置失败/模板重新训练失败"；未训练则不提示、等用户训练。

**掩模编辑** `OnBnClickedBtnSetMaskImage`（Blob:747-776）：建与训练图同尺寸的 Gray8 图，`GetProcessImage(m_pTrainDataParam, m_imageTrain, tmp)`（按所选通道处理后的图）作参考底图；本地掩模尺寸不符先释放，再用工具里的掩模 `GetMaskImage` 初始化；`CDlgMaskEdit` OK 后 `SetMaskImage` + `UpdateGuiDisplay`。

**切换粗定位类型** `OnCbnSelchangeCmbSearchtoolType`（Blob:692-718）：新旧相同直接返回；清 Quick/Pattern 子页图形与图像；index=0 且 **`SetTrainState(false)`（使已训练状态失效，必须重训）**；`UpdateDlgItem`（有输入图时会顺带取训练图并写入新类型）。GrayRect 版不调 `SetTrainState`、改为直接 `OnBnClickedBtnGetTrainImage`（GrayRect:692-713）。

**切 Tab** `UpdateDlgItem`（Blob:398-558）：先 `UpdateData(TRUE)`；Tab0 按类型显示 Quick/Pattern/Empty 子页及三组按钮（"无"时隐藏三个折叠按钮和三组控件，但保留取图/训练/搜索），然后若有输入图**自动调用本页取训练图**；Tab≥1 隐藏外壳页全部控件，只显示对应子页，并调用**子页的** `OnBnClickedBtnGetTrainImage`。注意：切 Tab 就会用当前输入图覆盖 `m_imageTrain`。

**折叠按钮** `OnBnClickedBtnGrp*`（Blob:1221-1309）：按钮文字 ">>" ↔ "<<" 互换并切显隐标志；Tab1 时不响应。Blob/GrayInspect 的排序组、个数、二次标记在显隐函数里写死 FALSE，折叠也打不开。

**软键盘** `OnSetfocusEdt*`：`m_bSysKeyboardEnabled` 时先给父窗 `WM_SETFOCUS`，再按编辑框矩形弹出 `ShowNumeralDotKeyBoard`（分数、清晰度）、`ShowNumeralKeyBoard`（个数）、`ShowNumeralDotSymbolKeyBoard`（排序间隔，可输负号）；清晰度变化写操作日志 `"修改[清晰度分数]由%s到%s\n"`，`g_opLogFile.SaveLogText(strLog, 6)`（Blob:1376-1381）。

**控件显示** `UpdateControlDisplay`（Blob:184-262）：`m_pVisionASM->m_bIsRun_DlgSearch`（运行中）时禁用取图/训练/设中心/全图四个按钮；掩模勾选仅在有训练图时可用。

### 4. `CDlgBaseRectTool`：矩形定位的四边卡尺找线页

被 `CDlgBaseRoughRectSearchTool`、`CDlgBaseRoughGrayRectSearchTool`、`CDlgBaseRoughSpeciPickSearchTool` 嵌入（`DlgBaseRoughRectSearchTool.h:35`、`DlgBaseRoughGrayRectSearchTool.h:32`、`DlgBaseRoughSpeciPickSearchTool.h:33`）。四条边 = `BASE_RECT_LINE_TOOL_NUM = 4`（`BaseSearchTool.h:47`）。

参数（界面变量 → 4 元数组字段，缺省见构造 :14-56）：

| 界面变量 / 控件 | 写入字段 | 含义 | 缺省 |
|---|---|---|---|
| `m_nLineOutPointNum` / `IDC_EDT_LINE_OUTLINE_NUM` | TrainData `m_nLineOutPointNum[i]` | 拟合时允许剔除的局外点数 | 10 |
| `m_dLineContrastThre` / `IDC_EDT_LINE_CONTRAST_THRE` | TrainData `m_dLineContrastThre[i]` | 边缘对比度阈值（灰度差） | 10 |
| `m_lLineFilterHalfWidth` / `IDC_EDT_LINE_FILTER_HALFWIDTH` | TrainData `m_lLineFilterHalfWidth[i]` | 边缘滤波器半宽，像素 | 1 |
| `m_nLinePolarityMode` / `IDC_RAD_LINE_POLARITY_MODE0..` | TrainData `m_edgePropertyLine[i]`（`EdgePolarity`） | 0 暗→亮、1 亮→暗、2 不关心（`svDef.h:159-164`） | 1 `eLightToDark` |
| `m_bLineEnableDualEdge` / `IDC_CHK_ENABLE_DUAL_EDGE` | TrainData `m_bLineEnableDualEdge[i]` | 双边缘 | FALSE |
| `m_bLineSortByScore` / `IDC_CHECK_SORT_BY_SCORE` | TrainData `m_bLineSortByScore[i]` | 卡尺候选按分数排序 | TRUE |
| `m_nLineFitPointIndex` / `IDC_EDT_FIND_LINE_INDEX` | TrainData `m_nLineFitPointIndex[i]` | 取第几个边缘点参与拟合 | 0 |
| `m_nLineCaliperNum` / `IDC_EDT_LINE_CALIPERNUM` | TrainGui `m_nLineCaliperNum[i]` | 卡尺个数 | 20 |
| `m_bLineEnableMask` / `IDC_CHECK_LINE_MASK` | TrainGui `m_bLineEnableMask[i]` | 卡尺掩模 | FALSE |
| `m_bLineShowCaliper` / `IDC_CHK_SHOW_LINE_CALIPER` | TrainGui `m_bLineCaliperVisible[i]` | 显示卡尺 | FALSE |
| `m_bLineShowFitPoint` / `IDC_CHECK_SHOW_FITPOINT` | SearchGui `m_bLineShowFitPoint[i]`（GrayRect 叫 `m_bShowLineFitPoint[i]`） | 显示拟合点 | FALSE |
| `m_nLineSearchShowMode` / `IDC_RADIO_SHOW_LINE`、`_LINESEG` | SearchGui `m_nLineSearchShowMode[i]`（GrayRect 无此字段） | 0 画直线、1 画线段 | 0 |
| `m_bLineParaSame` / `IDC_CHECK_LINE_PARA_SAME` | TrainData `m_bLineParaSame`（Rect、SpeciPick；GrayRect 不读写） | 四边参数相同 | TRUE |
| `m_nLineCaliperIndex` / `IDC_RADIO_CALIPER_1..4` | 不持久化 | 当前编辑第几条边 | 0 |
| `m_bEnableRect` / `IDC_CHECK_LINE_USE` | TrainGui `m_bEnableRect`（GrayRect、SpeciPick） | "找线使能"，关掉后其余控件全部禁用 | TRUE |

状态机（每边一份临时数组 `m_*Temp*[4]` 作为编辑缓存）：
- **写回**（`UpdateTrainData(true)`，:155-199 / :268-310 / :360-402）：`UpdateData(TRUE)` → 当前页值存入 `Temp[m_nLineCaliperIndex]` → 4 个 Temp 全量写入参数数组 → Set → `UpdateGuiDisplay` → `m_bTrainDataUpdated=TRUE, m_bSearchDataUpdated=FALSE`。
- **回显**（`false`）：参数数组 → Temp → 取 `Temp[m_nLineCaliperIndex]` 到界面变量 → `UpdateData(FALSE)`；GrayRect/SpeciPick 同时按 `m_bEnableRect` 遍历所有子窗口（除 `IDC_CHECK_LINE_USE` 外）设使能（:207-223, :439-455）。
- **切边** `OnCaliperChange`（:708-782）：`UpdateData(TRUE)`；若"参数相同"，先把当前值广播到 4 条边；再把当前值存入**旧边** `Temp[m_nLinePreCaliperIndex]`；加载新边 `Temp[m_nLineCaliperIndex]` 到界面；`m_nLinePreCaliperIndex = m_nLineCaliperIndex`。切边**不**写参数对象，要等后续取图/训练/勾选事件。
- **参数相同**：勾选时（:679-705）以及训练前（:932-954）把当前页值复制到 4 条边；显示类勾选（拟合点、卡尺、掩模、显示模式）在"参数相同"时也只广播对应那一项。
- 卡尺数编辑框 `EN_CHANGE`（:1081-1109）：只有 $2 \le N \le 1000$ 才写回（参数相同则广播），越界静默忽略。
- 校验 `CheckDlgDataValidation`（:619-645）：$N<2 \Rightarrow N=3$；局外点 $\notin[0, N-2] \Rightarrow 0$；对比度 $\notin[0,255] \Rightarrow 10$；半宽 $<1 \Rightarrow 1$；拟合点序 $<0 \Rightarrow 0$。
- 索引：取图/训练/搜索按工具类型设 `m_nBaseSearchToolIndex`：SpeciPick、Rect → 1；GrayRect → 2（与 GrayRect 的 Tab2 一致）；其它类型报"定位工具类型异常"（:876-901）。训练 = 广播（若相同）→ 设索引 → 校验 → `SetTrainImage(m_imageTrain)` → `UpdateTrainData(true)` → `Train()`（:914-1004）；搜索 = 设索引 → `UpdateSearchData(true)` → 计时 `Search(m_imageInput)` → `"T:%.1fms"`（:1006-1079）。
- "找线使能" `OnBnClickedCheckLineUse`（:1208-1233）：`m_bEnableRect` 取反 → 遍历子窗口设使能 → 走取训练图（从而 `UpdateTrainData(true)` 把 `m_bEnableRect` 写进 TrainGui）。注释 20240905 wm：灰度矩形定位工具增加"取消找线"（:124）。

### 5. `CDlgBaseRoughGrayRectSearchTool`（灰度矩形定位外壳页）的不同之处

- Tab：0 粗定位、1 灰度区域定位（`CDlgBaseGrayAreaTool`）、2 矩形定位（`CDlgBaseRectTool`）（GrayRect:615-637, 656-674）。没有 Empty 子页：类型选"无"时 Tab0 仍显示 Quick 子页，但隐藏"搜索"按钮（:455-473）。
- `UpdateDlgItem` 先判 `m_pSearchTool` 空（:402-405），切 Tab 时**不**自动取训练图（三处均注释，:475-478/503-506/531-534）。
- 取图/训练按钮由 `UpdateTrainControlDisplay` 一起显隐（:560-561），"设中心"和"二次标记"恒隐藏；`OnBnClickedBtnSetCenter` 整体注释掉（:905-983），空操作。
- 取图不校验工具类型、不弹成功提示，直接 index=0（:721-769）。
- 训练"无"分支（20240905 wm "针对无粗定位情况"）：先清 Quick/Pattern 图形并**先报"训练成功"**，再 `UpdateTrainData(true)` + `Train()`，再按结果二次报状态（:852-890）。
- 搜索状态栏不带耗时（`strInfo` 为空，:1098）。
- 全图搜索：不设 index；重训失败也把 `m_bStatusBarFlag` 置 TRUE（:1009）。

### 6. 父窗标志位与显示协议（复刻 UI 行为时需要）

- `m_bTrainDataUpdated`：训练参数有改动或训练成功置 TRUE，失败/类型异常置 FALSE；`m_bSearchDataUpdated`：训练参数一改就置 FALSE，搜索参数写入或搜索成功置 TRUE。
- `m_comboDisplayType`：1 = 显示训练图，2 = 显示结果图。
- 状态栏：`UpdateStatusBar(bOK, info1, info2)` 或先设 `m_bStatusBarFlag/m_strStatusBarInfo1/2` 再 `UpdateStatusBar()`；文字取自 `g_vsLanguage.GetString(IDS_SB_*)`。
- 语言：`OnInitDialog` 先 `g_vsLanguage.LoadWindowRes(this, "IDD_...")`，Tab 名按 `GetLanguageType()` 英文/中文硬编码（第一个 switch 各分支为空，Blob:607-617）。

## 接口与调用关系

**谁调用本范围**（`CDlgSearch`，以 Blob 为例，其余外壳页同构）：
- `CreateToolDlg` → `m_pDlgParent = this`、`Create`、`MoveWindow`、`ShowWindow`（`DlgSearch.cpp:2597-2598`）。
- `InitSearchTooParam` / `UpdateSearchToolParam` → `SetSearchToolLevelBase`、`UpdateTrainDataBase(false)`、`UpdateSearchDataBase(false)`、`UpdateDlgItemBase`、`UpdateControlDisplayBase`，并直接访问 `m_dlgBaseQuickTool`、`m_dlgBasePatternTool`、`m_imageMask`。
- `OnOK` / `UpdateDlgSearchToolData` → `UpdateData`、`CheckDlgDataValidationBase`、`UpdateSearchDataBase(true)`。
- `OnBtnSearchExe` / `OnBnClickedBtnSearchExe2/3` → `UpdateSearchResultBase`；`UpdateToolDlgControlDisplay` → `UpdateControlDisplayBase`；`DestroyAllDlg` → `ClearScreenBase`、`RemoveImageBase`、`DestroyWindow`。

**本范围调用谁**：
- 定位工具基类接口（`BaseSearchTool.h`）：`GetSearchToolType`、`Get/SetTrainDataParam`、`Get/SetTrainGuiParam`、`Get/SetSearchDataParam`、`Get/SetSearchGuiParam`、`SetTrainImage/GetTrainImage`、`Train`、`IsTrained`、`SetTrainState`、`Search`（Corner 用双参重载）、`GetResultErrInfo`、`GetTrainResultImage`、`GetProcessImage`、`Get/SetMaskImage`、`UpdateGuiDisplay`、成员 `m_nBaseSearchToolIndex`。
- 具体参数类：`CBaseRough{BlobInspect,CircleSearch,CombineSearch,CornerCircleSearch,CornerSearch,DMCodeRead,GrayInspect,GrayRectSearch,LineSearch,QRCodeRead,RectSearch,SpeciPickSearch}{Train,Search}{Data,Gui}Param`（各 `BaseRough*Tool.h`）。
- 子页对话框：`CDlgBaseQuickTool`（`m_bBaseQuickToolFeature`、`m_GuiPatternDisplay`）、`CDlgBasePatternTool`、`CDlgBaseEmptyTool`、`CDlgBaseInspectAreaTool`、`CDlgBaseBlobInspectTool`、`CDlgBaseCircleTool`、`CDlgBaseCircleInspectTool`、`CDlgBaseCombineRoughSearchTool/InspectTool`、`CDlgBaseCornerTool/CornerInspectTool/CornerCircleInspectTool`、`CDlgBaseGrayInspectTool`、`CDlgBaseGrayAreaTool`、`CDlgBaseLineTool`、`CDlgBaseDMCodeReadTool`、`CDlgBaseQRCodeReadTool`、`CDlgBaseRectTool` 的同名九接口与 `OnBnClickedBtnGetTrainImage`。
- 模态对话框：`CDlgMaskEdit`（`m_GuiMaskEdit.SetRefImage/SetMaskImage/GetMaskImage`）、`CDlgPatternCenterSet`（`EnableSysKeyboard`、`GetPatternCenter`）。
- 全局：`g_vsLanguage`、`g_opLogFile.SaveLogText(..., 6)`、`scTimer::GetTimeMilli`、父窗 `m_ctrlKeyboard.ShowNumeral*KeyBoard`。

## 复刻要点

1. **调试分段索引**：界面里的取图/训练/搜索只作用于当前 Tab 对应的工具段（index = Tab 号，Corner 的 Tab3 例外为 2），关闭/确定/主界面执行搜索时必须复位为 -1 走全流程。Quartz 里应把"段索引"做成调试态参数，绝不能让它泄漏到运行态。
2. **粗定位类型**：0 几何快速、1 灰度模板、2 无/固定位置；DM、QR 的第 3 项是"固定位置定位"，设参考点时 ROI 取整图。切换类型必须令工具"未训练"（`SetTrainState(false)`）。
3. **分数/个数/清晰度/排序的缺省与钳位**：分数 0.8∈[0,1]，个数 ≥1 缺省 1，清晰度 0.5∈[0,1]（缺省关闭），排序间隔 64 px（<0 回 64），排序方式枚举 0..3 与升降序 0 降/1 升的编码要原样保留（参数会进配置文件，编码不同会导致老配置读错）。
4. **四边找线缺省**：卡尺 20、局外点 10、对比度 10、半宽 1、极性亮→暗、按分数排序开、拟合点序 0；校验规则 $N<2\Rightarrow3$、局外点 $\le N-2$、对比度 $\le255$。"四边参数相同"缺省为开。
5. **参考点换算**：$p_{roi}=p_{model}-UL(\text{BoundingBox}(\text{训练 ROI}))$，编辑后 $p_{model}=p_{roi}'+UL$，并立即重训。"全图搜索"= 训练搜索框设为 $(0,0,W,H)$，已训练则自动重训。
6. **参数对象局部更新**：每个页只读-改-写自己的字段（见 §2），Quartz 参数模型也要允许子页局部写入而不覆盖兄弟页字段。
7. **运行中锁定**：运行态（`m_bIsRun_DlgSearch`）禁用取图、训练、设中心、全图搜索按钮。
8. **通道选择**：只有彩色训练图才出现 灰/R/G/B 选项，取值 0..3。
9. 本分片**没有** PLC/寄存器/通信相关内容，协议兼容性不受本层影响。

## 疑点与缺陷

1. **界面校验实际失效**：`CheckDlgDataValidation` 只改成员变量，紧接着的 `UpdateTrainData(true)/UpdateSearchData(true)` 内部先 `UpdateData(TRUE)`，又把编辑框里的原值读回来覆盖（Blob:984-988、1181-1183；RectTool:903-904、984-988、1043-1045）。越界值会原样进参数对象，只能靠工具类自身校验。复刻时应在写入参数前真正钳位。
2. `OnBnClickedChkEnableSharpness` 没先 `UpdateData(TRUE)`，用的是上一拍的 `m_bEnableSharpness`，编辑框使能滞后一次点击（Blob:892-897，各文件同）。
3. `OnBnClickedBtnSetCenter` 里 `new` 出的 `pTrainGuiParam` 在 `imagePattern` 无效/ROI 空时提前 `return`，内存泄漏（Blob:801、849-852）；`vecModelPointResult[0]/[1]` 未判长度直接取（Blob:863-864；Combine/DM/QR 的 Aux0 分支取 `[1]`）。
4. `CDlgBaseRoughCornerCircleSearchTool::UpdateSearchData` 把参数强转成 `CBaseRoughCornerSearchSearchDataParam*`（CornerCircle:324-325），类型不符，依赖两者内存布局巧合一致；同文件 `LoadWindowRes` 用了 `"IDD_DLG_BASE_ROUGH_CORNER_SEARCH_TOOL"`（:655），多语言资源会加载错。
5. `CDlgBaseRoughCornerSearchTool::UpdateTrainDataBase` 对灰度检测子页调用的是 `UpdateControlDisplay()` 而不是 `UpdateTrainData()`（Corner:125），该子页训练参数不会随外壳页回显/写回；Tab3"定位结果"也设 index=2 并调用角定位子页取图（Corner:594-626），与 Tab2 冲突，疑为复制遗留。
6. `CDlgBaseRoughCombineSearchTool::OnBnClickedBtnTrain` 的 default 分支不调 `Train()` 却报"训练成功"（Combine:1122-1136）；外壳页的 `m_bFixWithSearch1` 勾选只翻转成员、从不写参数（Combine:1395-1399），是死开关。两个勾选处理里的"取反"随后会被 `UpdateData(TRUE)` 覆盖，取反本身多余。
7. `CDlgBaseRoughGrayInspectTool::OnBnClickedBtnGetTrainImage` 缺 `m_pSearchTool` 判空就解引用（GrayInspect:940-953）。各模板版 `UpdateDlgItem`、`OnCbnSelchangeCmbSearchtoolType`、`OnBnClickedBtnSetCenter`、`OnBnClickedBtnFullImageSearch` 也都未判空（只有 GrayRect 的 `UpdateDlgItem` 判了）。
8. GrayRect：全图搜索重训失败仍 `m_bStatusBarFlag = TRUE`（GrayRect:1009），失败显示成成功色；训练"无"分支先报成功再训练（:852-890），失败时状态栏会闪一次成功。
9. `CDlgBaseRectTool::OnBnClickedBtnSearch` 类型异常时报的是"训练失败"并清 `m_bTrainDataUpdated`（:1032-1039），复制粘贴错误；GrayRect 分支的 `UpdateTrainData` 不读写 `m_bLineParaSame`（:352-461），"四边参数相同"对灰度矩形不持久化。
10. 卡尺数校验口径不一：`CheckDlgDataValidation` 把 $N<2$ 改成 3，而 `OnEnChangeEdtLineCalipernum` 接受 $[2,1000]$。
11. 切 Tab 即自动"获取训练图"，会用当前输入图悄悄覆盖已存在的训练图（Blob:480-483、512-515、544-547），容易让用户在错误图像上重训。
12. 硬编码中文提示"获取训练图像成功""定位工具类型异常"未走语言资源（Blob:1014、973）；`OnBnClickedCheckLineUse` 等处 `AfxGetMainWnd()`/`hwnd` 取了不用（RectTool:1213-1214）。
13. Combine 下拉没有"无"项，但 `UpdateDlgItem` 仍保留类型≥2 的分支（显示 Quick 页、隐藏三按钮），属死代码（Combine:470-491）。
14. Blob/GrayInspect 的"个数"与坐标排序组在显隐函数中写死隐藏（Blob:575-595），但这些值仍会被 `UpdateSearchData(true)` 写进参数（取界面缺省值 1、关），复刻时应确认工具端是否真的使用。
