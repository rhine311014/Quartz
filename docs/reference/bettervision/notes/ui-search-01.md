# ui-search-01 定位工具子页对话框（第 1 批：Blob / 圆 / 组合 / 角 / 读码 / 固定点 / 灰度 / 线 / 区域 / 几何 / 矩形检测）

**范围**：`VisionASM10/` 下 19 对 `DlgBase*Tool.h/.cpp` + `DlgBaseRectTool.h`（其 .cpp 在下一分片），共 39 个文件、18 246 行，已逐行读完。全部 UTF-8 BOM，无乱码。控件文字取自 `VisionASM.rc`（GBK），已解码另存 `notes/_tmp/ui-search-01_rc.txt`（下文引用写作 rc:行号）。

**定位**：这些都是“子页”——被 `CDlgBaseRough*Tool` 宿主页（ui-search 其他分片）放进 TabCtrl。它们**不碰 PLC / 通信 / 标定**，只做一件事：把界面控件和定位工具 `CBaseRough*Tool` 的四类参数结构（TrainData / TrainGui / SearchData / SearchGui）互相搬运，并触发工具的 `Train()` / `Search()`。算法本体见 search-01…14。

**文件缩写**（正文引用用）：Blob=DlgBaseBlobInspectTool.cpp，CirI=DlgBaseCircleInspectTool.cpp，Cir=DlgBaseCircleTool.cpp，CRI=DlgBaseCombineRoughInspectTool.cpp，CRS=DlgBaseCombineRoughSearchTool.cpp，CCI=DlgBaseCornerCircleInspectTool.cpp，CorI=DlgBaseCornerInspectTool.cpp，Cor=DlgBaseCornerTool.cpp，DM=DlgBaseDMCodeReadTool.cpp，Fix=DlgBaseFixTool.cpp，GA=DlgBaseGrayAreaTool.cpp，GI=DlgBaseGrayInspectTool.cpp，IA=DlgBaseInspectAreaTool.cpp，Line=DlgBaseLineTool.cpp，Pat=DlgBasePatternTool.cpp，QR=DlgBaseQRCodeReadTool.cpp，Qk=DlgBaseQuickTool.cpp，RI=DlgBaseRectInspectTool.cpp；头文件加 `.h`。

## 覆盖清单

共 478 个函数定义（另列每个类的头文件声明、IMPLEMENT_DYNAMIC、消息映射表）。“起止行”指 .cpp 行号；“空实现”指函数体为空。

### DlgBaseBlobInspectTool.h / DlgBaseBlobInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseBlobInspectTool（头文件声明） | h:7–102 | 成员与消息处理声明（IDD_DLG_BASE_BLOB_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseBlobInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseBlobInspectTool) | cpp:98–120 | 控件消息→处理函数映射 |
| CDlgBaseBlobInspectTool::CDlgBaseBlobInspectTool | 14–62 | 缺省：同步TRUE、逻辑与、阈值80、有效面积[10,100000]、缺陷面积关/50；10×10 临时数组同值 |
| CDlgBaseBlobInspectTool::~CDlgBaseBlobInspectTool | 64–66 | 析构（空） |
| CDlgBaseBlobInspectTool::DoDataExchange | 68–95 | DDX：控件↔成员绑定 |
| CDlgBaseBlobInspectTool::UpdateControlDisplay | 125–128 | 空实现 |
| CDlgBaseBlobInspectTool::UpdateTrainData | 130–181 | 仅202：TrainGui.m_nRowIndex/ColIndex=当前格（高亮用） |
| CDlgBaseBlobInspectTool::UpdateSearchData | 183–294 | 仅202：当前格写临时数组→整组 10×10+同步/逻辑写 SearchData；反向回读并取当前格 |
| CDlgBaseBlobInspectTool::UpdateSearchResult | 296–299 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseBlobInspectTool::CheckDlgDataValidation | 301–331 | 阈值∉[0,255]→80；面积按 0..255 校验（抄灰度代码）；缺陷面积<Min→Min；实际被随后 UpdateData(TRUE) 覆盖 |
| CDlgBaseBlobInspectTool::SetSearchToolLevel | 333–336 | 空实现 |
| CDlgBaseBlobInspectTool::RemoveImage | 338–341 | 空实现 |
| CDlgBaseBlobInspectTool::ClearScreen | 343–346 | 空实现 |
| CDlgBaseBlobInspectTool::UpdateDlgItem | 348–351 | 空实现 |
| CDlgBaseBlobInspectTool::OnInitDialog | 353–381 | 行/列号下拉 1..10；缺陷颜色 0白/1黑 |
| CDlgBaseBlobInspectTool::OnBnClickedCheckGrayInspectParaSame | 383–406 | 勾选同步则当前值铺满全部格，再提交训练参数 |
| CDlgBaseBlobInspectTool::OnCbnSelchangeComboGrayAreaRowIndex | 408–469 | 切换行号：(同步先铺满)存旧格→载新格→刷新→获取训练图像 |
| CDlgBaseBlobInspectTool::OnCbnSelchangeComboGrayAreaColIndex | 471–532 | 切换列号：同上 |
| CDlgBaseBlobInspectTool::OnCbnSelchangeComboDefectColorType | 534–552 | 缺陷颜色变更，同步时铺满 |
| CDlgBaseBlobInspectTool::OnBnClickedCheckMaxDefectArea | 554–570 | 缺陷面积启用变更，同步时铺满 |
| CDlgBaseBlobInspectTool::OnBnClickedBtnGetTrainImage | 572–614 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseBlobInspectTool::OnBnClickedBtnTrain | 616–674 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseBlobInspectTool::OnBnClickedBtnSearch | 676–741 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseBlobInspectTool::OnEnChangeEdtBinaryThre | 743–764 | 编辑即读回，同步时铺满全部格 |
| CDlgBaseBlobInspectTool::OnEnChangeEdtMaxArea | 767–788 | 编辑即读回，同步时铺满全部格 |
| CDlgBaseBlobInspectTool::OnEnChangeEdtMinArea | 791–812 | 编辑即读回，同步时铺满全部格 |
| CDlgBaseBlobInspectTool::OnEnChangeEdtMaxDefectArea | 815–836 | 编辑即读回，同步时铺满全部格 |
| CDlgBaseBlobInspectTool::OnSetfocusEdtBinaryThre | 839–856 | 软键盘(小数) |
| CDlgBaseBlobInspectTool::OnSetfocusEdtMaxArea | 859–876 | 软键盘(小数) |
| CDlgBaseBlobInspectTool::OnSetfocusEdtMinArea | 879–896 | 软键盘(小数) |
| CDlgBaseBlobInspectTool::OnSetfocusEdtMaxDefectArea | 899–916 | 软键盘(小数) |

### DlgBaseCircleInspectTool.h / DlgBaseCircleInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCircleInspectTool（头文件声明） | h:8–81 | 成员与消息处理声明（IDD_DLG_BASE_CIRCLE_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCircleInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCircleInspectTool) | cpp:63–80 | 控件消息→处理函数映射 |
| CDlgBaseCircleInspectTool::CDlgBaseCircleInspectTool | 14–34 | 缺省全 0/FALSE |
| CDlgBaseCircleInspectTool::~CDlgBaseCircleInspectTool | 36–38 | 析构（空） |
| CDlgBaseCircleInspectTool::DoDataExchange | 40–60 | DDX：控件↔成员绑定 |
| CDlgBaseCircleInspectTool::UpdateControlDisplay | 85–88 | 空实现 |
| CDlgBaseCircleInspectTool::UpdateTrainData | 90–133 | 104：无训练参数，只提交并置标志 |
| CDlgBaseCircleInspectTool::UpdateSearchData | 135–260 | 104：结果模式/圆心偏移/半径检测 ↔ SearchData；按模式刷新说明标签 |
| CDlgBaseCircleInspectTool::UpdateSearchResult | 262–265 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCircleInspectTool::CheckDlgDataValidation | 267–270 | 空实现 |
| CDlgBaseCircleInspectTool::SetSearchToolLevel | 272–275 | 空实现 |
| CDlgBaseCircleInspectTool::RemoveImage | 277–280 | 空实现 |
| CDlgBaseCircleInspectTool::ClearScreen | 282–285 | 空实现 |
| CDlgBaseCircleInspectTool::UpdateDlgItem | 287–290 | 空实现 |
| CDlgBaseCircleInspectTool::OnInitDialog | 292–311 | 结果模式下拉 0圆心/1水平直径/2垂直直径；说明标签青底 |
| CDlgBaseCircleInspectTool::OnCbnSelchangeComboCircleResult | 313–373 | 切换结果模式并刷新说明文字 |
| CDlgBaseCircleInspectTool::OnBnClickedBtnGetTrainImage | 375–427 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseCircleInspectTool::OnBnClickedBtnTrain | 429–487 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseCircleInspectTool::OnBnClickedBtnSearch | 489–556 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseCircleInspectTool::OnSetfocusEdtOffsetPixelX | 558–575 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEdtOffsetPixelY | 578–595 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEdtOffsetRadiusX | 598–615 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEdtOffsetRadiusY | 618–635 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEdtAngle | 638–655 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEdtRadius | 658–675 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEditRadiusMin | 678–695 | 软键盘(带符号小数) |
| CDlgBaseCircleInspectTool::OnSetfocusEditRadiusMax | 698–715 | 软键盘(带符号小数) |

### DlgBaseCircleTool.h / DlgBaseCircleTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCircleTool（头文件声明） | h:6–95 | 成员与消息处理声明（IDD_DLG_BASE_CIRCLE_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCircleTool) | cpp:13 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCircleTool) | cpp:84–105 | 控件消息→处理函数映射 |
| CDlgBaseCircleTool::CDlgBaseCircleTool | 15–55 | 缺省：卡尺20、忽略10、对比度10、半宽1、亮到暗、向心、按分数排序、同步TRUE |
| CDlgBaseCircleTool::~CDlgBaseCircleTool | 57–59 | 析构（空） |
| CDlgBaseCircleTool::DoDataExchange | 61–81 | DDX：控件↔成员绑定 |
| CDlgBaseCircleTool::UpdateControlDisplay | 110–113 | 空实现 |
| CDlgBaseCircleTool::UpdateTrainData | 115–316 | 104/302：当前卡尺写临时数组→TrainData/TrainGui（找圆参数、向心性、掩模、显示卡尺）；反向回读 |
| CDlgBaseCircleTool::UpdateSearchData | 318–409 | 104/302：拟合点显示 ↔ SearchGui |
| CDlgBaseCircleTool::UpdateSearchResult | 411–414 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCircleTool::CheckDlgDataValidation | 416–437 | 卡尺<2→3；忽略∉[0,卡尺-2]→0；对比度∉[0,255]→10；半宽<1→1（实际被覆盖） |
| CDlgBaseCircleTool::SetSearchToolLevel | 439–442 | 空实现 |
| CDlgBaseCircleTool::RemoveImage | 444–447 | 空实现 |
| CDlgBaseCircleTool::ClearScreen | 449–452 | 空实现 |
| CDlgBaseCircleTool::UpdateDlgItem | 454–457 | 空实现 |
| CDlgBaseCircleTool::OnInitDialog | 459–469 | 初始化 |
| CDlgBaseCircleTool::OnBnClickedCheckParaSame | 471–496 | 无论勾否都把当前值铺满所有卡尺并提交（未先 UpdateData） |
| CDlgBaseCircleTool::OnCaliperChange | 498–569 | 切换卡尺页：同步则铺满→存旧→载新 |
| CDlgBaseCircleTool::OnBnClickedCheckShowFitPoint | 571–589 | 拟合点显示→提交搜索参数→重绘 |
| CDlgBaseCircleTool::OnBnClickedChkShowCaliper | 591–606 | 显示卡尺→获取训练图像（重绘） |
| CDlgBaseCircleTool::OnRadInwardMode | 608–623 | 向心/离心变更（同步用旧值）→获取训练图像 |
| CDlgBaseCircleTool::OnBnClickedBtnGetTrainImage | 626–684 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseCircleTool::OnBnClickedBtnTrain | 686–773 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseCircleTool::OnBnClickedBtnSearch | 775–847 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseCircleTool::OnEnChangeEdtCaliperNum | 849–876 | 卡尺数∈[2,1000] 时即时提交训练参数（实时重画卡尺） |
| CDlgBaseCircleTool::OnSetfocusEdtCaliperNum | 879–896 | 软键盘(小数) |
| CDlgBaseCircleTool::OnSetfocusEdtOutlineNum | 899–916 | 软键盘(小数) |
| CDlgBaseCircleTool::OnSetfocusEdtContrastThre | 919–936 | 软键盘(小数) |
| CDlgBaseCircleTool::OnSetfocusEdtFilterHalfwidth | 939–956 | 软键盘(小数) |

### DlgBaseCombineRoughInspectTool.h / DlgBaseCombineRoughInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCombineRoughInspectTool（头文件声明） | h:8–67 | 成员与消息处理声明（IDD_DLG_BASE_COMBINE_ROUGH_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCombineRoughInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCombineRoughInspectTool) | cpp:45–55 | 控件消息→处理函数映射 |
| CDlgBaseCombineRoughInspectTool::CDlgBaseCombineRoughInspectTool | 14–24 | 缺省：模式0、距离检查关、像素当量1.0、范围[0,10]mm（未初始化 m_pDlgParent） |
| CDlgBaseCombineRoughInspectTool::~CDlgBaseCombineRoughInspectTool | 26–28 | 析构（空） |
| CDlgBaseCombineRoughInspectTool::DoDataExchange | 30–42 | DDX：控件↔成员绑定 |
| CDlgBaseCombineRoughInspectTool::UpdateControlDisplay | 60–63 | 空实现 |
| CDlgBaseCombineRoughInspectTool::UpdateTrainData | 65–108 | 301：无训练参数 |
| CDlgBaseCombineRoughInspectTool::UpdateSearchData | 110–233 | 301：结果模式+Mark 距离参数 ↔ SearchData；模式0才显示距离控件 |
| CDlgBaseCombineRoughInspectTool::UpdateSearchResult | 235–238 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCombineRoughInspectTool::CheckDlgDataValidation | 240–262 | 负值复位；Max>Min 反而复位 10/0（条件写反，且被覆盖） |
| CDlgBaseCombineRoughInspectTool::SetSearchToolLevel | 264–267 | 空实现 |
| CDlgBaseCombineRoughInspectTool::RemoveImage | 269–272 | 空实现 |
| CDlgBaseCombineRoughInspectTool::ClearScreen | 274–277 | 空实现 |
| CDlgBaseCombineRoughInspectTool::UpdateDlgItem | 279–282 | 空实现 |
| CDlgBaseCombineRoughInspectTool::ShowControlBtn | 284–301 | 显隐距离检查相关 13 个控件 |
| CDlgBaseCombineRoughInspectTool::OnInitDialog | 303–321 | 结果模式下拉：0粗定位连线中点/1粗定位检查/2粗定位二次定位 |
| CDlgBaseCombineRoughInspectTool::OnCbnSelchangeComboCornerResult | 323–397 | 切换模式，刷新说明与距离控件显隐 |
| CDlgBaseCombineRoughInspectTool::OnBnClickedBtnGetTrainImage | 399–451 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseCombineRoughInspectTool::OnBnClickedBtnTrain | 453–511 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseCombineRoughInspectTool::OnBnClickedBtnSearch | 513–580 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseCombineRoughInspectTool::OnSetfocusEdtPixelRatio | 583–600 | 软键盘(小数) |
| CDlgBaseCombineRoughInspectTool::OnSetfocusEdtDistanceMax | 603–620 | 软键盘(小数) |
| CDlgBaseCombineRoughInspectTool::OnSetfocusEdtDistanceMin | 623–640 | 软键盘(小数) |

### DlgBaseCombineRoughSearchTool.h / DlgBaseCombineRoughSearchTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCombineRoughSearchTool（头文件声明） | h:10–115 | 成员与消息处理声明（IDD_DLG_BASE_COMBINE_ROUGH_SEARCH_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCombineRoughSearchTool) | cpp:14 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCombineRoughSearchTool) | cpp:77–102 | 控件消息→处理函数映射 |
| CDlgBaseCombineRoughSearchTool::CDlgBaseCombineRoughSearchTool | 16–42 | 缺省：工具0几何、分数0.8、个数1、清晰度关/0.5、排序关/64、修正1关 |
| CDlgBaseCombineRoughSearchTool::~CDlgBaseCombineRoughSearchTool | 44–46 | 析构（空） |
| CDlgBaseCombineRoughSearchTool::DoDataExchange | 48–74 | DDX：控件↔成员绑定 |
| CDlgBaseCombineRoughSearchTool::UpdateControlDisplay | 170–207 | 运行中(m_bIsRun_DlgSearch)禁用取图/训练/提取标记/全图；按训练图有无使能掩模控件 |
| CDlgBaseCombineRoughSearchTool::UpdateTrainData | 209–367 | 301/105：工具类型、掩模、第二标记点、内嵌几何/区域参数 ↔ TrainData/Gui 的 *1 字段 |
| CDlgBaseCombineRoughSearchTool::UpdateSearchData | 369–531 | 301/105：分数/个数/清晰度/排序/修正1(301)/检查启用(105)/角度缩放 ↔ SearchData *1 |
| CDlgBaseCombineRoughSearchTool::UpdateSearchResult | 533–536 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCombineRoughSearchTool::CheckDlgDataValidation | 538–614 | 改内嵌页与本页成员（范围见正文），随后被 UpdateData(TRUE) 覆盖 |
| CDlgBaseCombineRoughSearchTool::SetSearchToolLevel | 616–652 | 等级0/1/2：几何 Grau=2/4/8；区域速度下拉=等级+3 |
| CDlgBaseCombineRoughSearchTool::RemoveImage | 654–658 | 清内嵌两页模板缩略图 |
| CDlgBaseCombineRoughSearchTool::ClearScreen | 660–664 | 清内嵌两页缩略图图形 |
| CDlgBaseCombineRoughSearchTool::UpdateDlgItem | 666–704 | 按工具类型显隐几何/区域子页与分组；有输入图则获取训练图像 |
| CDlgBaseCombineRoughSearchTool::UpdateTrainControlDisplay | 706–713 | 显隐“训练设置”分组控件 |
| CDlgBaseCombineRoughSearchTool::UpdateSearchControlDisplay | 715–726 | 显隐“搜索设置”分组控件 |
| CDlgBaseCombineRoughSearchTool::UpdateSearchSortControlDisplay | 728–742 | 排序分组恒隐藏（忽略参数） |
| CDlgBaseCombineRoughSearchTool::OnInitDialog | 744–803 | 多语言；工具下拉 几何/区域/无；排序方法下拉；在 Tab 内创建几何/区域子页 |
| CDlgBaseCombineRoughSearchTool::OnCbnSelchangeCmbSearchtoolType | 805–855 | 换工具类型：清缩略图，索引1(301)/3(105)，SetTrainState(false) |
| CDlgBaseCombineRoughSearchTool::OnTcnSelchangeTabBaseRoughTool | 857–864 | Tab 切换→UpdateDlgItem |
| CDlgBaseCombineRoughSearchTool::OnBnClickedChkEnableMask | 866–882 | 启用掩模→使能“设置掩模”→提交训练参数 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnSetMaskImage | 884–913 | 取处理后灰度图→掩模编辑器→SetMaskImage1 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedChkSecondMark | 915–923 | 第二标记点开关→获取训练图像 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnSetCenter | 925–1132 | 提取标记点：ROI 子图→中心设置对话框→回写 ModelPoint1/Aux0ModelPoint1→Train() |
| CDlgBaseCombineRoughSearchTool::OnBnClickedChkEnableSharpness | 1134–1139 | 用旧成员值使能清晰度编辑框 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnFullImageSearch | 1141–1214 | SearchRect1=(0,0,W,H)；已训练则立即重训 |
| CDlgBaseCombineRoughSearchTool::OnCbnSelchangeComboCoordSortMethod | 1216–1223 | 读排序方法下拉 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnGetTrainImage | 1225–1295 | 索引1/3；关特征显示；提交训练参数；训练图=输入图；尺寸不符释放掩模 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnTrain | 1297–1409 | 索引1/3；几何/区域：Train()+缩略图；“无”：不训练直接报成功 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnSearch | 1411–1481 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnGrpTrainConfig | 1483–1511 | “>>/<<”折叠训练分组 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnGrpSearchConfig | 1513–1541 | “>>/<<”折叠搜索分组 |
| CDlgBaseCombineRoughSearchTool::OnBnClickedBtnGrpCoordSortDisplay | 1543–1571 | “>>/<<”折叠排序分组（实际恒隐藏） |
| CDlgBaseCombineRoughSearchTool::OnSetfocusEdtAcceptScore | 1573–1596 | 软键盘(小数) |
| CDlgBaseCombineRoughSearchTool::OnSetfocusEdtSearchNum | 1598–1621 | 软键盘(整数) |
| CDlgBaseCombineRoughSearchTool::OnSetfocusEdtSharpness | 1623–1646 | 软键盘(小数)，改值写操作日志(级别6) |
| CDlgBaseCombineRoughSearchTool::OnSetfocusEdtCoordSortGap | 1648–1665 | 软键盘(带符号小数) |

### DlgBaseCornerCircleInspectTool.h / DlgBaseCornerCircleInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCornerCircleInspectTool（头文件声明） | h:9–53 | 成员与消息处理声明（IDD_DLG_BASE_CORNER_CIRCLE_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCornerCircleInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCornerCircleInspectTool) | cpp:32–36 | 控件消息→处理函数映射 |
| CDlgBaseCornerCircleInspectTool::CDlgBaseCornerCircleInspectTool | 14–18 | 空构造（m_pDlgParent 未初始化） |
| CDlgBaseCornerCircleInspectTool::~CDlgBaseCornerCircleInspectTool | 20–22 | 析构（空） |
| CDlgBaseCornerCircleInspectTool::DoDataExchange | 24–29 | 只绑定说明标签 |
| CDlgBaseCornerCircleInspectTool::UpdateControlDisplay | 41–44 | 空实现 |
| CDlgBaseCornerCircleInspectTool::UpdateTrainData | 46–89 | 302：无参数 |
| CDlgBaseCornerCircleInspectTool::UpdateSearchData | 91–144 | 302：无参数（夹角字段已注释） |
| CDlgBaseCornerCircleInspectTool::UpdateSearchResult | 146–149 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCornerCircleInspectTool::CheckDlgDataValidation | 151–154 | 空实现 |
| CDlgBaseCornerCircleInspectTool::SetSearchToolLevel | 156–159 | 空实现 |
| CDlgBaseCornerCircleInspectTool::RemoveImage | 161–164 | 空实现 |
| CDlgBaseCornerCircleInspectTool::ClearScreen | 166–169 | 空实现 |
| CDlgBaseCornerCircleInspectTool::UpdateDlgItem | 171–174 | 空实现 |
| CDlgBaseCornerCircleInspectTool::OnInitDialog | 176–208 | 固定说明：主点=两线交点、角=粗定位角、辅1/2=线中点、辅3=圆心 |
| CDlgBaseCornerCircleInspectTool::OnBnClickedBtnGetTrainImage | 211–263 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseCornerCircleInspectTool::OnBnClickedBtnTrain | 266–324 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseCornerCircleInspectTool::OnBnClickedBtnSearch | 327–394 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |

### DlgBaseCornerInspectTool.h / DlgBaseCornerInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCornerInspectTool（头文件声明） | h:8–63 | 成员与消息处理声明（IDD_DLG_BASE_CORNER_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCornerInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCornerInspectTool) | cpp:44–53 | 控件消息→处理函数映射 |
| CDlgBaseCornerInspectTool::CDlgBaseCornerInspectTool | 14–24 | 缺省全 0/FALSE |
| CDlgBaseCornerInspectTool::~CDlgBaseCornerInspectTool | 26–28 | 析构（空） |
| CDlgBaseCornerInspectTool::DoDataExchange | 30–41 | DDX：控件↔成员绑定 |
| CDlgBaseCornerInspectTool::UpdateControlDisplay | 58–61 | 空实现 |
| CDlgBaseCornerInspectTool::UpdateTrainData | 63–106 | 103：无训练参数 |
| CDlgBaseCornerInspectTool::UpdateSearchData | 108–163 | 103：夹角检测/真值/范围/修正模式/输出角来源 ↔ SearchData |
| CDlgBaseCornerInspectTool::UpdateSearchResult | 165–169 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCornerInspectTool::CheckDlgDataValidation | 171–174 | 空实现 |
| CDlgBaseCornerInspectTool::SetSearchToolLevel | 176–179 | 空实现 |
| CDlgBaseCornerInspectTool::RemoveImage | 181–184 | 空实现 |
| CDlgBaseCornerInspectTool::ClearScreen | 186–189 | 空实现 |
| CDlgBaseCornerInspectTool::UpdateDlgItem | 191–194 | 空实现 |
| CDlgBaseCornerInspectTool::OnInitDialog | 196–225 | 固定说明：主点=两线交点、角=粗定位角、辅1/2=线1/2中点 |
| CDlgBaseCornerInspectTool::OnBnClickedBtnGetTrainImage | 227–279 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseCornerInspectTool::OnBnClickedBtnTrain | 281–339 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseCornerInspectTool::OnBnClickedBtnSearch | 341–408 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseCornerInspectTool::OnSetfocusEditLineAngleReal | 410–427 | 软键盘(带符号小数) |
| CDlgBaseCornerInspectTool::OnSetfocusEditLineAngleRange | 429–446 | 软键盘(带符号小数) |

### DlgBaseCornerTool.h / DlgBaseCornerTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseCornerTool（头文件声明） | h:7–124 | 成员与消息处理声明（IDD_DLG_BASE_CORNER_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseCornerTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseCornerTool) | cpp:103–132 | 控件消息→处理函数映射 |
| CDlgBaseCornerTool::CDlgBaseCornerTool | 14–65 | 缺省同 Line（同步FALSE）+灰度判定 关/0/255/2/5+滤波 关/最大值/1；灰度临时数组未初始化 |
| CDlgBaseCornerTool::~CDlgBaseCornerTool | 67–69 | 析构（空） |
| CDlgBaseCornerTool::DoDataExchange | 71–100 | DDX：控件↔成员绑定 |
| CDlgBaseCornerTool::UpdateControlDisplay | 137–140 | 空实现 |
| CDlgBaseCornerTool::UpdateTrainData | 142–368 | 103：两条线参数含灰度判定 ↔ TrainData/Gui；302：同上不含灰度判定；同步标志不回读 |
| CDlgBaseCornerTool::UpdateSearchData | 370–482 | 103：拟合点/显示方式+滤波三参数；302：仅拟合点/显示方式 |
| CDlgBaseCornerTool::UpdateSearchResult | 484–488 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseCornerTool::CheckDlgDataValidation | 490–532 | 卡尺/忽略/对比度/半宽/拟合序号+灰度阈值钳位（低阈值>255 误置1；实际被覆盖） |
| CDlgBaseCornerTool::SetSearchToolLevel | 534–537 | 空实现 |
| CDlgBaseCornerTool::RemoveImage | 539–542 | 空实现 |
| CDlgBaseCornerTool::ClearScreen | 544–547 | 空实现 |
| CDlgBaseCornerTool::UpdateDlgItem | 549–552 | 空实现 |
| CDlgBaseCornerTool::OnInitDialog | 554–600 | 临时数组按标量铺满；滤波下拉 最大值/最小值/差值 |
| CDlgBaseCornerTool::OnBnClickedCheckLineParaSame | 602–634 | 无条件把当前值铺满两条线并提交 |
| CDlgBaseCornerTool::OnCaliperChange | 636–729 | 切换卡尺1(水平)/2(垂直)：存旧载新（含灰度判定） |
| CDlgBaseCornerTool::OnBnClickedCheckShowFitpoint | 731–749 | 显示拟合点→提交搜索参数→重绘 |
| CDlgBaseCornerTool::OnBnClickedChkShowLineCaliper | 751–767 | 显示卡尺→获取训练图像 |
| CDlgBaseCornerTool::OnBnClickedRadioLineShowMode | 769–786 | 直线/线段显示→提交搜索参数→重绘 |
| CDlgBaseCornerTool::OnBnClickedCheckLineMask | 788–803 | 掩模开关→获取训练图像 |
| CDlgBaseCornerTool::OnBnClickedBtnGetTrainImage | 805–863 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseCornerTool::OnBnClickedBtnTrain | 865–961 | 索引1；同步铺满；提交训练+搜索参数(20250530)→Train() |
| CDlgBaseCornerTool::OnBnClickedBtnSearch | 963–1058 | 索引1；103 用 Search(img,结果图) 显示滤波图；302 用 Search(img) |
| CDlgBaseCornerTool::OnEnChangeEdtLineCalipernum | 1060–1088 | 卡尺数∈[2,1000] 时即时提交训练参数 |
| CDlgBaseCornerTool::OnSetfocusEdtLineCalipernum | 1090–1107 | 软键盘(小数) |
| CDlgBaseCornerTool::OnSetfocusEdtLineOutlineNum | 1109–1126 | 软键盘(小数) |
| CDlgBaseCornerTool::OnSetfocusEdtLineContrastThre | 1128–1145 | 软键盘(小数) |
| CDlgBaseCornerTool::OnSetfocusEdtLineFilterHalfwidth | 1147–1165 | 软键盘(小数) |
| CDlgBaseCornerTool::OnSetfocusEdtFindLineIndex | 1167–1184 | 软键盘(整数) |
| CDlgBaseCornerTool::OnSetfocusEditJudgeGrayForwardLow1 | 1187–1205 | 软键盘(整数)，仅接受 0..255 |
| CDlgBaseCornerTool::OnSetfocusEditJudgeGrayForwardHigh1 | 1208–1226 | 软键盘(整数)，仅接受 0..255 |
| CDlgBaseCornerTool::OnSetfocusEditRangeStartForward1 | 1229–1245 | 软键盘(整数) |
| CDlgBaseCornerTool::OnSetfocusEditRangeLengthForward1 | 1248–1264 | 软键盘(整数) |
| CDlgBaseCornerTool::OnCbnSelchangeComboFlitermethod | 1267–1275 | 读滤波方式下拉 |
| CDlgBaseCornerTool::OnEnSetfocusEdtFliterWidth | 1278–1296 | 软键盘(整数)，仅接受 1..49 |
| CDlgBaseCornerTool::OnBnClickedCheckEnableFilter | 1299–1303 | 手动取反 m_bEnableFilter |

### DlgBaseDMCodeReadTool.h / DlgBaseDMCodeReadTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseDMCodeReadTool（头文件声明） | h:7–92 | 成员与消息处理声明（IDD_DLG_BASE_DMCODE_READ_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseDMCodeReadTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseDMCodeReadTool) | cpp:72–99 | 控件消息→处理函数映射 |
| CDlgBaseDMCodeReadTool::CDlgBaseDMCodeReadTool | 14–39 | 成员全0（OnInitDialog 用 FindDMCodePara 缺省覆盖）；排序 关/X/64/降/降 |
| CDlgBaseDMCodeReadTool::~CDlgBaseDMCodeReadTool | 41–43 | 析构（空） |
| CDlgBaseDMCodeReadTool::DoDataExchange | 45–69 | DDX：控件↔成员绑定 |
| CDlgBaseDMCodeReadTool::UpdateControlDisplay | 104–107 | 空实现 |
| CDlgBaseDMCodeReadTool::UpdateTrainData | 109–185 | 501：13 个读码参数 ↔ TrainData.m_FindDMCodePara；刷新使能矩阵 |
| CDlgBaseDMCodeReadTool::UpdateSearchData | 187–239 | 501：结果排序 5 参数 ↔ SearchData *Code |
| CDlgBaseDMCodeReadTool::UpdateSearchResult | 241–244 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseDMCodeReadTool::CheckDlgDataValidation | 246–267 | 空（整段注释） |
| CDlgBaseDMCodeReadTool::SetSearchToolLevel | 269–272 | 空实现 |
| CDlgBaseDMCodeReadTool::RemoveImage | 274–277 | 空实现 |
| CDlgBaseDMCodeReadTool::ClearScreen | 279–282 | 空实现 |
| CDlgBaseDMCodeReadTool::UpdateDlgItem | 284–287 | 空实现 |
| CDlgBaseDMCodeReadTool::UpdateControlEnable | 289–399 | 按读码方法 默认/VSB/VSC 使能/禁用各单选与采样等级 |
| CDlgBaseDMCodeReadTool::OnInitDialog | 401–437 | 排序下拉；FindDMCodePara 缺省填界面（方法=默认） |
| CDlgBaseDMCodeReadTool::OnBnClickedRadioCodeMethod | 439–446 | 读码方法单选→刷新使能 |
| CDlgBaseDMCodeReadTool::OnCbnSelchangeComboCoordSortMethod | 448–455 | 读排序方法下拉 |
| CDlgBaseDMCodeReadTool::OnBnClickedBtnFullImageSearch | 457–490 | 索引1；TrainCodeRect=(0,0,W,H)；已训练则重训（无空指针检查） |
| CDlgBaseDMCodeReadTool::OnBnClickedBtnGetTrainImage | 492–544 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseDMCodeReadTool::OnBnClickedBtnTrain | 546–604 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseDMCodeReadTool::OnBnClickedBtnSearch | 606–672 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseDMCodeReadTool::OnSetfocusEditSampleLevelGlobal | 674–693 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEditSampleLevelGlobal | 695–698 | 空实现 |
| CDlgBaseDMCodeReadTool::OnSetfocusEditCodemaxnum | 700–719 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEditCodemaxnum | 721–724 | 空实现 |
| CDlgBaseDMCodeReadTool::OnSetfocusEditSamplelevel | 726–745 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEditSamplelevel | 747–750 | 空实现 |
| CDlgBaseDMCodeReadTool::OnSetfocusEditMinbarsize | 752–771 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEditMinbarsize | 773–776 | 空实现 |
| CDlgBaseDMCodeReadTool::OnSetfocusEditMaxbarsize | 778–797 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEditMaxbarsize | 799–802 | 空实现 |
| CDlgBaseDMCodeReadTool::OnSetfocusEditWaittime | 804–823 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEditWaittime | 825–828 | 空实现 |
| CDlgBaseDMCodeReadTool::OnSetfocusEdtCoordSortGap | 830–849 | 软键盘(整数) |
| CDlgBaseDMCodeReadTool::OnKillfocusEdtCoordSortGap | 851–854 | 空实现 |

### DlgBaseEmptyTool.h / DlgBaseEmptyTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseEmptyTool（头文件声明） | h:7–27 | 成员与消息处理声明（IDD_DLG_BASE_EMPTY_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseEmptyTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseEmptyTool) | cpp:30–31 | 控件消息→处理函数映射 |
| CDlgBaseEmptyTool::CDlgBaseEmptyTool | 14–18 | 占位空页（粗定位选“无”时显示） |
| CDlgBaseEmptyTool::~CDlgBaseEmptyTool | 20–22 | 析构（空） |
| CDlgBaseEmptyTool::DoDataExchange | 24–27 | 无绑定 |

### DlgBaseFixTool.h / DlgBaseFixTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseFixTool（头文件声明） | h:7–49 | 成员与消息处理声明（IDD_DLG_BASE_FIX_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseFixTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseFixTool) | cpp:36–44 | 控件消息→处理函数映射 |
| CDlgBaseFixTool::CDlgBaseFixTool | 14–21 | 缺省两种固定点模式=1（任意点） |
| CDlgBaseFixTool::~CDlgBaseFixTool | 23–25 | 析构（空） |
| CDlgBaseFixTool::DoDataExchange | 27–33 | DDX：控件↔成员绑定 |
| CDlgBaseFixTool::UpdateControlDisplay | 49–52 | 空实现 |
| CDlgBaseFixTool::UpdateTrainData | 54–104 | 101：FixedPosMode/FixedPosMode2 ↔ TrainGui |
| CDlgBaseFixTool::UpdateSearchData | 106–147 | 101：无参数 |
| CDlgBaseFixTool::UpdateSearchResult | 149–152 | 空实现 |
| CDlgBaseFixTool::CheckDlgDataValidation | 154–157 | 空实现 |
| CDlgBaseFixTool::SetSearchToolLevel | 159–162 | 空实现 |
| CDlgBaseFixTool::RemoveImage | 164–167 | 空实现 |
| CDlgBaseFixTool::ClearScreen | 169–172 | 空实现 |
| CDlgBaseFixTool::UpdateDlgItem | 174–177 | 空实现 |
| CDlgBaseFixTool::OnInitDialog | 180–188 | 无额外初始化 |
| CDlgBaseFixTool::OnBnClickedRadFixedPosMode | 191–196 | 单选变更即提交训练参数 |
| CDlgBaseFixTool::OnBnClickedRadFixedPosMode2 | 199–204 | 单选变更即提交训练参数 |

### DlgBaseGrayAreaTool.h / DlgBaseGrayAreaTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseGrayAreaTool（头文件声明） | h:7–137 | 成员与消息处理声明（IDD_DLG_BASE_GRAY_AREA_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseGrayAreaTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseGrayAreaTool) | cpp:118–153 | 控件消息→处理函数映射 |
| CDlgBaseGrayAreaTool::CDlgBaseGrayAreaTool | 14–77 | 缺省：均分开、1×1、间距10；均值0..255；面积[100,10000]（临时数组却为[0,255]） |
| CDlgBaseGrayAreaTool::~CDlgBaseGrayAreaTool | 79–81 | 析构（空） |
| CDlgBaseGrayAreaTool::DoDataExchange | 83–115 | DDX：控件↔成员绑定 |
| CDlgBaseGrayAreaTool::UpdateControlDisplay | 158–161 | 空实现 |
| CDlgBaseGrayAreaTool::UpdateTrainData | 163–229 | 401：均分/行列数(下拉+1)/间距/当前格 ↔ TrainGui |
| CDlgBaseGrayAreaTool::UpdateSearchData | 231–390 | 401：10×10 格均值/面积/标准差/料盘均值 ↔ SearchData；EnableRect 时强制面积检测关 |
| CDlgBaseGrayAreaTool::UpdateSearchResult | 392–395 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseGrayAreaTool::CheckDlgDataValidation | 397–476 | 均值/标准差/面积/料盘均值都按 [0,255] 且 min<max 复位（实际被覆盖） |
| CDlgBaseGrayAreaTool::SetSearchToolLevel | 478–481 | 空实现 |
| CDlgBaseGrayAreaTool::RemoveImage | 483–486 | 空实现 |
| CDlgBaseGrayAreaTool::ClearScreen | 488–491 | 空实现 |
| CDlgBaseGrayAreaTool::UpdateDlgItem | 493–496 | 空实现 |
| CDlgBaseGrayAreaTool::OnInitDialog | 498–527 | 行列数、行列号下拉 1..10 |
| CDlgBaseGrayAreaTool::OnBnClickedCheckAverArea | 529–534 | →获取训练图像（重画网格） |
| CDlgBaseGrayAreaTool::OnCbnSelchangeComboRowNum | 536–543 | 取行数下拉→获取训练图像 |
| CDlgBaseGrayAreaTool::OnCbnSelchangeComboColNum | 545–552 | 取列数下拉→获取训练图像 |
| CDlgBaseGrayAreaTool::OnCbnSelchangeComboGrayAreaRowIndex | 554–637 | 切换行号：同步铺满→存旧格→载新格→获取训练图像 |
| CDlgBaseGrayAreaTool::OnCbnSelchangeComboGrayAreaColIndex | 639–721 | 切换列号：同上 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtRowDis | 723–740 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtRowDis | 742–753 | →获取训练图像 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtColDis | 755–772 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtColDis | 774–784 | →获取训练图像 |
| CDlgBaseGrayAreaTool::OnBnClickedCheckMeanRange | 786–804 | 开关变更，同步时铺满→获取训练图像 |
| CDlgBaseGrayAreaTool::OnBnClickedCheckStddevRange | 806–824 | 开关变更，同步时铺满→获取训练图像 |
| CDlgBaseGrayAreaTool::OnBnClickedCheckAreaRange | 826–844 | 开关变更，同步时铺满→获取训练图像 |
| CDlgBaseGrayAreaTool::OnBnClickedCheckTrayMeanRange | 846–864 | 开关变更，同步时铺满→获取训练图像 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtMinMean | 866–883 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtMinMean | 885–906 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtMaxMean | 908–925 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtMaxMean | 927–948 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtValuMinStddev | 950–967 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtValuMinStddev | 969–991 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtValuMaxStddev | 993–1010 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtValuMaxStddev | 1012–1033 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtValuMinArea | 1035–1052 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtValuMinArea | 1054–1075 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtValuMaxArea | 1077–1094 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtValuMaxArea | 1096–1117 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtTrayMinMean | 1119–1136 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtTrayMinMean | 1138–1159 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnSetfocusEdtTrayMaxMean | 1161–1178 | 软键盘(小数) |
| CDlgBaseGrayAreaTool::OnEnChangeEdtTrayMaxMean | 1180–1201 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayAreaTool::OnBnClickedBtnGetTrainImage | 1203–1227 | 索引1（无类型/空指针检查）；提交训练参数；训练图=输入图 |
| CDlgBaseGrayAreaTool::OnBnClickedBtnTrain | 1229–1270 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseGrayAreaTool::OnBnClickedBtnSearch | 1272–1317 | 索引1；搜索（计时器未显示） |
| CDlgBaseGrayAreaTool::OnBnClickedCheckGrayInspectParaSame | 1320–1323 | 空实现 |

### DlgBaseGrayInspectTool.h / DlgBaseGrayInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseGrayInspectTool（头文件声明） | h:7–109 | 成员与消息处理声明（IDD_DLG_BASE_GRAY_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseGrayInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseGrayInspectTool) | cpp:100–125 | 控件消息→处理函数映射 |
| CDlgBaseGrayInspectTool::CDlgBaseGrayInspectTool | 14–65 | 缺省：同步TRUE、与；亮度/均匀度范围启用 0..255、不翻转 |
| CDlgBaseGrayInspectTool::~CDlgBaseGrayInspectTool | 67–69 | 析构（空） |
| CDlgBaseGrayInspectTool::DoDataExchange | 71–97 | DDX：控件↔成员绑定 |
| CDlgBaseGrayInspectTool::UpdateControlDisplay | 130–159 | 103(角定位)隐藏行列号/同步/逻辑（20250409）；其他显示 |
| CDlgBaseGrayInspectTool::UpdateTrainData | 161–212 | 201：当前格 → TrainGui.m_nRowIndex/ColIndex |
| CDlgBaseGrayInspectTool::UpdateSearchData | 214–427 | 201/103：10×10 格亮度/均匀度范围、翻转、结果串+同步/逻辑 ↔ SearchData（StdInvert 未写） |
| CDlgBaseGrayInspectTool::UpdateSearchResult | 429–432 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseGrayInspectTool::CheckDlgDataValidation | 434–474 | 均值/标准差 [0,255] 且 min<max 否则复位（实际被覆盖） |
| CDlgBaseGrayInspectTool::SetSearchToolLevel | 476–479 | 空实现 |
| CDlgBaseGrayInspectTool::RemoveImage | 481–484 | 空实现 |
| CDlgBaseGrayInspectTool::ClearScreen | 486–489 | 空实现 |
| CDlgBaseGrayInspectTool::UpdateDlgItem | 491–494 | 空实现 |
| CDlgBaseGrayInspectTool::OnInitDialog | 496–520 | 行列号下拉 1..10 |
| CDlgBaseGrayInspectTool::OnBnClickedCheckGrayInspectParaSame | 522–547 | 勾选同步则铺满→提交训练参数 |
| CDlgBaseGrayInspectTool::OnCbnSelchangeComboGrayAreaRowIndex | 549–616 | 切换行号（载新格时 MeanInvert 取错数组）→获取训练图像 |
| CDlgBaseGrayInspectTool::OnCbnSelchangeComboGrayAreaColIndex | 618–685 | 切换列号→获取训练图像 |
| CDlgBaseGrayInspectTool::OnBnClickedChkMeanNotInvalid | 687–705 | 开关变更，同步时铺满 |
| CDlgBaseGrayInspectTool::OnBnClickedChkMeanInvert | 707–725 | 开关变更，同步时铺满 |
| CDlgBaseGrayInspectTool::OnBnClickedChkStddevNotInvalid | 727–745 | 开关变更，同步时铺满 |
| CDlgBaseGrayInspectTool::OnBnClickedChkStddevInvert | 747–764 | 开关变更，同步时铺满 |
| CDlgBaseGrayInspectTool::OnBnClickedBtnGetTrainImage | 766–814 | 201/103→索引2（无空指针检查）；提交；训练图=输入图 |
| CDlgBaseGrayInspectTool::OnBnClickedBtnTrain | 816–879 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseGrayInspectTool::OnBnClickedBtnSearch | 881–950 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseGrayInspectTool::OnEnChangeEdtMinMean | 952–973 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayInspectTool::OnEnChangeEdtMaxMean | 975–996 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayInspectTool::OnEnChangeEdtMinStddev | 998–1019 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayInspectTool::OnEnChangeEdtMaxStddev | 1021–1042 | 编辑即读回，同步时铺满 |
| CDlgBaseGrayInspectTool::OnSetfocusEdtMinMean | 1044–1061 | 软键盘(小数) |
| CDlgBaseGrayInspectTool::OnSetfocusEdtMaxMean | 1063–1080 | 软键盘(小数) |
| CDlgBaseGrayInspectTool::OnSetfocusEdtMinStddev | 1083–1100 | 软键盘(小数) |
| CDlgBaseGrayInspectTool::OnSetfocusEdtMaxStddev | 1103–1120 | 软键盘(小数) |

### DlgBaseInspectAreaTool.h / DlgBaseInspectAreaTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseInspectAreaTool（头文件声明） | h:8–68 | 成员与消息处理声明（IDD_DLG_BASE_INSPECT_AREA_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseInspectAreaTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseInspectAreaTool) | cpp:48–63 | 控件消息→处理函数映射 |
| CDlgBaseInspectAreaTool::CDlgBaseInspectAreaTool | 14–24 | 缺省：均分开、1×1、间距100 |
| CDlgBaseInspectAreaTool::~CDlgBaseInspectAreaTool | 26–28 | 析构（空） |
| CDlgBaseInspectAreaTool::DoDataExchange | 30–45 | DDX：控件↔成员绑定 |
| CDlgBaseInspectAreaTool::UpdateControlDisplay | 68–71 | 空实现 |
| CDlgBaseInspectAreaTool::UpdateTrainData | 73–176 | 201/202：均分/行列数(+1)/行列间距 ↔ TrainGui |
| CDlgBaseInspectAreaTool::UpdateSearchData | 178–242 | 201/202：无参数 |
| CDlgBaseInspectAreaTool::UpdateSearchResult | 244–247 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseInspectAreaTool::CheckDlgDataValidation | 249–252 | 空实现 |
| CDlgBaseInspectAreaTool::SetSearchToolLevel | 254–257 | 空实现 |
| CDlgBaseInspectAreaTool::RemoveImage | 259–262 | 空实现 |
| CDlgBaseInspectAreaTool::ClearScreen | 264–267 | 空实现 |
| CDlgBaseInspectAreaTool::UpdateDlgItem | 269–272 | 空实现 |
| CDlgBaseInspectAreaTool::OnInitDialog | 274–311 | 行列数下拉 1..10；备注“参数/GUI 改动需重新训练” |
| CDlgBaseInspectAreaTool::OnBnClickedCheckAverArea | 313–351 | 索引1、SetTrainState(false)→获取训练图像 |
| CDlgBaseInspectAreaTool::OnCbnSelchangeComboRowNum | 353–398 | 行数有变才处理：索引1、置未训练→获取训练图像 |
| CDlgBaseInspectAreaTool::OnCbnSelchangeComboColNum | 400–445 | 列数有变才处理：同上 |
| CDlgBaseInspectAreaTool::OnBnClickedBtnGetTrainImage | 447–496 | 索引1（无空指针检查）；提交；训练图=输入图 |
| CDlgBaseInspectAreaTool::OnBnClickedBtnTrain | 498–562 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseInspectAreaTool::OnBnClickedBtnSearch | 564–633 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseInspectAreaTool::OnEnChangeEdtRowDis | 635–678 | 索引1、置未训练→获取训练图像 |
| CDlgBaseInspectAreaTool::OnEnChangeEdtColDis | 681–724 | 索引1、置未训练→获取训练图像 |
| CDlgBaseInspectAreaTool::OnSetfocusEdtRowDis | 726–743 | 软键盘(小数) |
| CDlgBaseInspectAreaTool::OnSetfocusEdtColDis | 745–762 | 软键盘(小数) |

### DlgBaseLineTool.h / DlgBaseLineTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseLineTool（头文件声明） | h:7–105 | 成员与消息处理声明（IDD_DLG_BASE_LINE_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseLineTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseLineTool) | cpp:89–112 | 控件消息→处理函数映射 |
| CDlgBaseLineTool::CDlgBaseLineTool | 14–58 | 缺省：同步TRUE、卡尺20、忽略10、对比度10、半宽1、亮到暗、按分数排序、角度类型0 |
| CDlgBaseLineTool::~CDlgBaseLineTool | 60–62 | 析构（空） |
| CDlgBaseLineTool::DoDataExchange | 64–86 | DDX：控件↔成员绑定 |
| CDlgBaseLineTool::UpdateControlDisplay | 117–120 | 空实现 |
| CDlgBaseLineTool::UpdateTrainData | 122–235 | 102：找线参数（含角度类型）↔ TrainData/TrainGui |
| CDlgBaseLineTool::UpdateSearchData | 237–295 | 102：拟合点显示/显示方式 ↔ SearchGui |
| CDlgBaseLineTool::UpdateSearchResult | 297–301 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseLineTool::CheckDlgDataValidation | 303–329 | 卡尺<2→3；忽略∉[0,卡尺-2]→0；对比度→10；半宽≥1；拟合序号≥0（实际被覆盖） |
| CDlgBaseLineTool::SetSearchToolLevel | 331–334 | 空实现 |
| CDlgBaseLineTool::RemoveImage | 336–339 | 空实现 |
| CDlgBaseLineTool::ClearScreen | 341–344 | 空实现 |
| CDlgBaseLineTool::UpdateDlgItem | 346–349 | 空实现 |
| CDlgBaseLineTool::OnInitDialog | 351–366 | 角度类型下拉 任意/水平/垂直 |
| CDlgBaseLineTool::OnBnClickedCheckLineParaSame | 368–395 | 无条件铺满并提交 |
| CDlgBaseLineTool::OnCaliperChange | 397–475 | 切换卡尺页存旧载新（只有 1 条线，实际无用） |
| CDlgBaseLineTool::OnBnClickedCheckShowFitpoint | 477–495 | 显示拟合点→提交→重绘 |
| CDlgBaseLineTool::OnBnClickedChkShowLineCaliper | 497–513 | 显示卡尺→获取训练图像 |
| CDlgBaseLineTool::OnBnClickedRadioLineShowMode | 515–532 | 直线/线段→提交→重绘 |
| CDlgBaseLineTool::OnCbnSelchangeComboLineAngleType | 534–537 | 空实现（值靠 DDX 取） |
| CDlgBaseLineTool::OnBnClickedCheckLineMask | 539–554 | 掩模→获取训练图像 |
| CDlgBaseLineTool::OnBnClickedBtnGetTrainImage | 556–608 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseLineTool::OnBnClickedBtnTrain | 610–693 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseLineTool::OnBnClickedBtnSearch | 695–761 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseLineTool::OnEnChangeEdtLineCalipernum | 763–791 | 卡尺数∈[2,1000] 时即时提交 |
| CDlgBaseLineTool::OnSetfocusEdtLineCalipernum | 793–810 | 软键盘(小数) |
| CDlgBaseLineTool::OnSetfocusEdtLineOutlineNum | 812–829 | 软键盘(小数) |
| CDlgBaseLineTool::OnSetfocusEdtLineContrastThre | 831–848 | 软键盘(小数) |
| CDlgBaseLineTool::OnSetfocusEdtLineFilterHalfwidth | 850–868 | 软键盘(小数) |
| CDlgBaseLineTool::OnSetfocusEdtFindLineIndex | 870–887 | 软键盘(整数) |

### DlgBasePatternTool.h / DlgBasePatternTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBasePatternTool（头文件声明） | h:7–56 | 成员与消息处理声明（IDD_DLG_BASE_PATTERN_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBasePatternTool) | cpp:13 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBasePatternTool) | cpp:46–50 | 控件消息→处理函数映射 |
| CDlgBasePatternTool::CDlgBasePatternTool | 15–25 | 缺省：角度±5、周期1、精度下标1、速度下标3 |
| CDlgBasePatternTool::~CDlgBasePatternTool | 27–29 | 析构（空） |
| CDlgBasePatternTool::DoDataExchange | 31–43 | DDX：控件↔成员绑定 |
| CDlgBasePatternTool::UpdateControlDisplay | 55–58 | 空实现 |
| CDlgBasePatternTool::UpdateTrainData | 60–572 | 13 种工具类型统一：Accuracy=1<<下标、CoarseScale=下标+1、角度、周期 ↔ TrainData（非 *1 字段） |
| CDlgBasePatternTool::UpdateSearchData | 574–892 | 13 种类型：无参数，仅提交/刷新 |
| CDlgBasePatternTool::UpdateSearchResult | 894–897 | 空实现 |
| CDlgBasePatternTool::CheckDlgDataValidation | 900–921 | UpdateData(TRUE)→角度 low>high 复位±5、周期钳[1,8]→UpdateData(FALSE)（有效） |
| CDlgBasePatternTool::SetSearchToolLevel | 923–932 | 等级0/1/2 → 速度下拉=等级+3 |
| CDlgBasePatternTool::RemoveImage | 934–937 | 清模板缩略图 |
| CDlgBasePatternTool::ClearScreen | 939–942 | 清缩略图图形 |
| CDlgBasePatternTool::UpdateDlgItem | 944–947 | 空实现 |
| CDlgBasePatternTool::OnInitDialog | 950–992 | 创建缩略图控件、语言、精度3档、速度6档下拉 |
| CDlgBasePatternTool::OnSetfocusEdtAngleLow | 995–1018 | 软键盘(带符号小数) |
| CDlgBasePatternTool::OnSetfocusEdtAngleHigh | 1020–1043 | 软键盘(带符号小数) |
| CDlgBasePatternTool::OnSetfocusEdtCycleNumber | 1045–1068 | 软键盘(整数) |

### DlgBaseQRCodeReadTool.h / DlgBaseQRCodeReadTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseQRCodeReadTool（头文件声明） | h:7–91 | 成员与消息处理声明（IDD_DLG_BASE_QRCODE_READ_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseQRCodeReadTool) | cpp:11 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseQRCodeReadTool) | cpp:71–99 | 控件消息→处理函数映射 |
| CDlgBaseQRCodeReadTool::CDlgBaseQRCodeReadTool | 13–38 | 方法=1(VSB)，其余0；排序 关/X/64/降/降 |
| CDlgBaseQRCodeReadTool::~CDlgBaseQRCodeReadTool | 40–42 | 析构（空） |
| CDlgBaseQRCodeReadTool::DoDataExchange | 44–68 | DDX：控件↔成员绑定 |
| CDlgBaseQRCodeReadTool::UpdateControlDisplay | 104–107 | 空实现 |
| CDlgBaseQRCodeReadTool::UpdateTrainData | 109–187 | 502：读码参数 ↔ TrainData.m_FindQRCodePara（QR 类型不改）；刷新使能 |
| CDlgBaseQRCodeReadTool::UpdateSearchData | 189–241 | 502：结果排序 5 参数 ↔ SearchData *Code |
| CDlgBaseQRCodeReadTool::UpdateSearchResult | 243–246 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseQRCodeReadTool::CheckDlgDataValidation | 248–269 | 空（整段注释） |
| CDlgBaseQRCodeReadTool::SetSearchToolLevel | 271–274 | 空实现 |
| CDlgBaseQRCodeReadTool::RemoveImage | 276–279 | 空实现 |
| CDlgBaseQRCodeReadTool::ClearScreen | 281–284 | 空实现 |
| CDlgBaseQRCodeReadTool::UpdateDlgItem | 286–289 | 空实现 |
| CDlgBaseQRCodeReadTool::UpdateControlEnable | 291–401 | 同 DM 的使能矩阵 |
| CDlgBaseQRCodeReadTool::OnInitDialog | 403–440 | 排序下拉；FindQRCodePara 缺省填界面（方法=VSB） |
| CDlgBaseQRCodeReadTool::OnBnClickedRadioCodeMethod | 442–449 | 读码方法单选→刷新使能 |
| CDlgBaseQRCodeReadTool::OnCbnSelchangeComboCoordSortMethod | 451–458 | 读排序方法下拉 |
| CDlgBaseQRCodeReadTool::OnBnClickedBtnFullImageSearch | 460–493 | 索引1；TrainCodeRect=(0,0,W,H)；已训练则重训（无空指针检查） |
| CDlgBaseQRCodeReadTool::OnBnClickedBtnGetTrainImage | 495–547 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseQRCodeReadTool::OnBnClickedBtnTrain | 549–607 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseQRCodeReadTool::OnBnClickedBtnSearch | 609–675 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |
| CDlgBaseQRCodeReadTool::OnSetfocusEditSampleLevelGlobal | 677–696 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEditSampleLevelGlobal | 698–701 | 空实现 |
| CDlgBaseQRCodeReadTool::OnSetfocusEditCodemaxnum | 703–722 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEditCodemaxnum | 724–727 | 空实现 |
| CDlgBaseQRCodeReadTool::OnSetfocusEditSamplelevel | 729–748 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEditSamplelevel | 750–753 | 空实现 |
| CDlgBaseQRCodeReadTool::OnSetfocusEditMinbarsize | 755–774 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEditMinbarsize | 776–779 | 空实现 |
| CDlgBaseQRCodeReadTool::OnSetfocusEditMaxbarsize | 781–800 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEditMaxbarsize | 802–805 | 空实现 |
| CDlgBaseQRCodeReadTool::OnSetfocusEditWaittime | 807–826 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEditWaittime | 828–831 | 空实现 |
| CDlgBaseQRCodeReadTool::OnSetfocusEdtCoordSortGap | 833–852 | 软键盘(整数) |
| CDlgBaseQRCodeReadTool::OnKillfocusEdtCoordSortGap | 854–857 | 空实现 |

### DlgBaseQuickTool.h / DlgBaseQuickTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseQuickTool（头文件声明） | h:6–69 | 成员与消息处理声明（IDD_DLG_BASE_QUICK_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseQuickTool) | cpp:14 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseQuickTool) | cpp:58–74 | 控件消息→处理函数映射 |
| CDlgBaseQuickTool::CDlgBaseQuickTool | 16–32 | 缺省：Grau2、对比度10、长度20、显示特征TRUE、角度±5、缩放1..1 |
| CDlgBaseQuickTool::~CDlgBaseQuickTool | 34–36 | 析构（空） |
| CDlgBaseQuickTool::DoDataExchange | 38–55 | DDX：控件↔成员绑定 |
| CDlgBaseQuickTool::UpdateControlDisplay | 79–82 | 空实现 |
| CDlgBaseQuickTool::UpdateTrainData | 84–570 | 13 种类型统一：Grau/NoiseThre/LengthThre→TrainData，QuickFeature→TrainGui（非 *1 字段） |
| CDlgBaseQuickTool::UpdateSearchData | 572–1019 | 13 种类型统一：角度/缩放范围 ↔ SearchData（非 *1） |
| CDlgBaseQuickTool::UpdateSearchResult | 1021–1024 | 空实现 |
| CDlgBaseQuickTool::CheckDlgDataValidation | 1026–1064 | UpdateData(TRUE)→Grau∈[1,19]、对比度∈[1,255]、角度、缩放[0.8,1.2]→UpdateData(FALSE)（有效） |
| CDlgBaseQuickTool::SetSearchToolLevel | 1066–1090 | 等级0/1/2 → Grau=2/4/8，同步滑条 |
| CDlgBaseQuickTool::RemoveImage | 1092–1095 | 清特征缩略图 |
| CDlgBaseQuickTool::ClearScreen | 1097–1100 | 清缩略图图形 |
| CDlgBaseQuickTool::UpdateDlgItem | 1102–1105 | 空实现 |
| CDlgBaseQuickTool::OnInitDialog | 1108–1155 | 缩略图控件(注册双击)；滑条 Grau1..8、对比度1..255、长度0..200 |
| CDlgBaseQuickTool::OnGuiDisplayDblClk | 1157–1174 | 双击缩略图：开实时重训模式，显示三个滑条 |
| CDlgBaseQuickTool::OnHScroll | 1176–1213 | 拖滑条：写参数并调 m_pDlgBaseRoughSearchTool->OnBnClickedBtnTrain() 实时重训 |
| CDlgBaseQuickTool::OnSetfocusEdtGrau | 1215–1239 | 软键盘(小数) |
| CDlgBaseQuickTool::OnEnChangeEdtGrau | 1241–1269 | 同步 Grau 滑条(钳1..8)；实时模式下重训 |
| CDlgBaseQuickTool::OnSetfocusEdtNoisethre | 1272–1295 | 软键盘(整数) |
| CDlgBaseQuickTool::OnEnChangeEdtNoisethre | 1297–1325 | （错把 Grau 滑条同步）；实时模式下重训 |
| CDlgBaseQuickTool::OnSetfocusEdtLengthThre | 1328–1352 | 软键盘(整数) |
| CDlgBaseQuickTool::OnEnChangeEdtLengthThre | 1354–1383 | 同步长度滑条(钳0..200)；实时模式下重训 |
| CDlgBaseQuickTool::OnSetfocusEdtAngleLow | 1385–1408 | 软键盘(带符号小数) |
| CDlgBaseQuickTool::OnSetfocusEdtAngleHigh | 1410–1433 | 软键盘(带符号小数) |
| CDlgBaseQuickTool::OnSetfocusEdtSizeLow | 1435–1458 | 软键盘(小数) |
| CDlgBaseQuickTool::OnSetfocusEdtSizeHigh | 1460–1483 | 软键盘(小数) |

### DlgBaseRectInspectTool.h / DlgBaseRectInspectTool.cpp

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseRectInspectTool（头文件声明） | h:8–54 | 成员与消息处理声明（IDD_DLG_BASE_RECT_INSPECT_TOOL） |
| IMPLEMENT_DYNAMIC(CDlgBaseRectInspectTool) | cpp:12 | MFC 动态类型宏 |
| BEGIN/END_MESSAGE_MAP(CDlgBaseRectInspectTool) | cpp:34–41 | 控件消息→处理函数映射 |
| CDlgBaseRectInspectTool::CDlgBaseRectInspectTool | 14–19 | 缺省模式0（m_pDlgParent 未初始化） |
| CDlgBaseRectInspectTool::~CDlgBaseRectInspectTool | 21–23 | 析构（空） |
| CDlgBaseRectInspectTool::DoDataExchange | 25–31 | DDX：控件↔成员绑定 |
| CDlgBaseRectInspectTool::UpdateControlDisplay | 46–49 | 空实现 |
| CDlgBaseRectInspectTool::UpdateTrainData | 51–119 | 106/105：无训练参数 |
| CDlgBaseRectInspectTool::UpdateSearchData | 121–523 | 106/105：m_nCornerResult ↔ SearchData；按 0..10 刷新说明 |
| CDlgBaseRectInspectTool::UpdateSearchResult | 525–529 | = UpdateSearchData(false)，回读工具写回的当前值 |
| CDlgBaseRectInspectTool::CheckDlgDataValidation | 531–534 | 空实现 |
| CDlgBaseRectInspectTool::SetSearchToolLevel | 536–539 | 空实现 |
| CDlgBaseRectInspectTool::RemoveImage | 541–544 | 空实现 |
| CDlgBaseRectInspectTool::ClearScreen | 546–549 | 空实现 |
| CDlgBaseRectInspectTool::UpdateDlgItem | 551–554 | 空实现 |
| CDlgBaseRectInspectTool::OnInitDialog | 556–581 | 输出模式下拉 11 项（交点/四交点/中心/四角/四边中点） |
| CDlgBaseRectInspectTool::OnCbnSelchangeComboCornerResult | 583–756 | 切换模式并刷新说明 |
| CDlgBaseRectInspectTool::OnBnClickedBtnGetTrainImage | 758–811 | 获取训练图像：设页签索引→提交训练参数→训练图=输入图→显示训练图 |
| CDlgBaseRectInspectTool::OnBnClickedBtnTrain | 813–872 | 训练：设页签索引→SetTrainImage→提交训练参数→Train()→状态栏 |
| CDlgBaseRectInspectTool::OnBnClickedBtnSearch | 874–942 | 搜索：设页签索引→提交搜索参数→计时 Search(输入图)→显示结果→回读 |

### DlgBaseRectTool.h（本分片只含头文件）

| 类::函数 | 起止行 | 作用 |
|---|---|---|
| class CDlgBaseRectTool（头文件声明） | h:6–107 | 矩形四找线页：BASE_RECT_LINE_TOOL_NUM=4 条线临时数组、同步、显示参数、m_bEnableRect（启用矩形定位，IDC_CHECK_LINE_USE）；实现在下一分片 |

## 工作原理

### 1. 宿主、工具类型与页签索引 `m_nBaseSearchToolIndex`

工具类型枚举（BaseSearchTool.h:65–99）：101 基础粗定位、102 线、103 角、104 圆、105 矩形、106 拾取专用、201 灰度检测、202 Blob 检测、301 组合粗定位、302 角圆组合、401 灰度矩形、501 DM、502 QR。

宿主页 → 子页（各宿主 .h 中的成员，grep 所得）：

| 宿主（CDlgBaseRough…Tool） | 类型 | 本分片子页 |
|---|---|---|
| SearchTool | 101 | Pattern、Quick、Fix |
| LineSearchTool | 102 | Pattern、Quick、Empty、Line |
| CornerSearchTool | 103 | Quick、Pattern、Empty、Corner、CornerInspect、GrayInspect（20250409） |
| CircleSearchTool | 104 | Pattern、Quick、Empty、Circle、CircleInspect |
| RectSearchTool | 105 | Pattern、Quick、Empty、Rect、RectInspect、CombineRoughSearch（粗定位检查） |
| SpeciPickSearchTool | 106 | Pattern…；RectInspect 代码里也处理 106 |
| GrayInspectTool | 201 | Pattern、Quick、Empty、InspectArea、GrayInspect |
| BlobInspectTool | 202 | Pattern、Quick、Empty、InspectArea、BlobInspect |
| CombineSearchTool | 301 | Pattern、Quick、CombineRoughSearch、CombineRoughInspect |
| CornerCircleSearchTool | 302 | Quick、Pattern、Empty、Corner、Circle、CornerCircleInspect |
| GrayRectSearchTool | 401 | Quick、Pattern、GrayArea、Rect |
| DMCodeReadTool / QRCodeReadTool | 501/502 | Pattern、Quick、Empty、DMCodeRead / QRCodeRead |

`m_nBaseSearchToolIndex`（BaseSearchTool.h:265，构造 −1）= 当前页签号。子页在“获取训练图像 / 训练 / 搜索”前把它设成自己的页号，工具的 `Train()/Search()/IsTrained()` 据此只训练/搜索“这一步”；运行态为 −1 走完整流水线（search-09 §2、BaseRoughCombineSearchTool.cpp:8312–8460）。子页设定值：

| 子页 | 工具类型 → 索引 | 出处 |
|---|---|---|
| Quick / Pattern / Fix / Empty | 不设（宿主设 0） | — |
| Line | 102→1 | Line:579/658/709 |
| Circle | 104→1；302→2 | Cir:649/655、732/738、789/795 |
| Corner | 103→1；302→1 | Cor:828/834、918/924、977/983 |
| CircleInspect | 104→2 | CirI:398/452/503 |
| CornerInspect | 103→2 | CorI:250/304/355 |
| GrayInspect | 201→2；103→2（与 CornerInspect 同页号） | GI:784/790、839/845、895/901 |
| CornerCircleInspect | 302→3 | CCI:234/289/341 |
| CombineRoughSearch | 301→1；105→3 | CRS:833/840、1248/1254、1320/1326、1425/1431 |
| CombineRoughInspect | 301→2 | CRI:422/476/527 |
| RectInspect | 105、106→2 | RI:782/837/889 |
| InspectArea | 201、202→1 | IA:465/471 等 |
| BlobInspect | 202→2 | Blob:590/639/690 |
| GrayArea | 不判类型，恒 1 | GA:1216/1247/1281 |
| DM / QR | 501/502→1 | DM:463/515/569/620；QR:466/518/572/623 |

组合工具（301）中：页 0 = 粗定位 0（字段无后缀），页 1 = 粗定位 1（字段后缀 `1`），页 2 = 组合输出（Search 与 −1 相同）。界面文字“粗定位1/粗定位2”是 1 起编号，分别对应工具内部 0/1。

### 2. 三个公共按钮的时序（各页同构，以 Blob:572–741 为例）

**获取训练图像**：①输入图无效 → 状态栏红字“获取训练图像失败/输入图像数据为空”返回；②按类型设页签索引，类型不符 → “训练失败/定位工具类型异常”，`m_bTrainDataUpdated=FALSE` 返回；③`CheckDlgDataValidation()`；④`UpdateTrainData(true)`（`UpdateData(TRUE)`→写参数→`SetTrainDataParam/SetTrainGuiParam`→`UpdateGuiDisplay`→`m_bTrainDataUpdated=TRUE、m_bSearchDataUpdated=FALSE`）；⑤`m_imageTrain = m_imageInput`（整幅复制）；⑥显示下拉置 1（训练图 + 训练 GUI），`UpdateGuiDisplay`；⑦多数页报绿字“获取训练图像成功”（Blob/GA/GI/IA 不报）。很多控件变更（行列数、间距、掩模、显示卡尺、向心性…）直接调用本函数来“提交参数 + 重画 ROI”。

**训练**：工具空 → 返回；训练图无效 → “训练失败/训练图像数据为空”；（Line/Cir/Cor 若同步勾选先把当前值铺满所有卡尺）；设索引；`CheckDlgDataValidation`；`SetTrainImage(m_imageTrain)`；`UpdateTrainData(true)`（Cor 另加 `UpdateSearchData(true)`，Cor:945，20250530）；`Train()`；成功→`UpdateGuiDisplay`、“训练成功”、`TrainUpdated=TRUE/SearchUpdated=FALSE`；失败→“训练失败”+`GetResultErrInfo()`、`TrainUpdated=FALSE`。

**搜索**：工具空 → 返回；设索引；`CheckDlgDataValidation`；`UpdateData(TRUE)`；`UpdateSearchData(true)`（`SearchUpdated=TRUE`）；`scTimer t`；`Search(m_imageInput)`（Cor 的 103 用 `Search(input, tmpResultImg)` 取回滤波后图像，Cor:1005–1035）；`m_imageResult = 输入图`（或 tmpResultImg）；显示下拉置 2；成功→“搜索成功” + `T:%.1fms`（只计 Search 本身；GA/GI/IA 不填时间）；失败→“搜索失败”+`GetResultErrInfo()`、`SearchUpdated=FALSE`；最后 `UpdateSearchResult()`=`UpdateSearchData(false)`，把工具在搜索里写回 SearchDataParam 的“当前值”（当前均值/面积/半径/距离/夹角/检测结果/错误类型）刷到只读框。

显示下拉（DlgSearch.cpp:214–216、413–443）：0 输入图；1 训练图 + `ShowTrainGui`；2 结果图 + `ShowSearchResultGui`。

### 3. 公共机制

**3.1 校验基本无效**。除 Pattern/Quick 外，各页 `CheckDlgDataValidation()` 只改成员变量、不回写控件，紧接着的 `UpdateTrainData/UpdateSearchData` 里 `UpdateData(TRUE)` 又用控件文本覆盖成员（例 Blob:605–606、Cor:939–943、CRS:1446–1448）——**校正值全部丢失**，等同不校验。Pat:900–921、Qk:1026–1064 自己用 `UpdateData(TRUE)…UpdateData(FALSE)` 包住，才真正生效，但只在宿主调用它们时（如 DlgBaseRoughSearchTool.cpp:980–981）。各页“意图范围”见下文表格“校验”列。DDX 遇到非数字文本会弹 MFC 报错框且 `UpdateData` 返回 FALSE，代码从不检查返回值。

**3.2 软键盘**。`m_bSysKeyboardEnabled` 为真时，编辑框获焦先 `PostMessage(WM_SETFOCUS)` 把焦点还给 DlgSearch，再弹 `m_ctrlKeyboard` 三种数字键盘之一（整数 / 小数 / 带符号小数，类型见覆盖清单），确认后 `SetDlgItemText`。键盘层校验只有 Cor 灰度阈值 0..255（Cor:1200、1221）、滤波半宽 1..49（Cor:1291）；CRS 清晰度改值写操作日志级别 6（CRS:1638–1643）。

**3.3 多实例参数状态机**（卡尺页 Line/Circle/Corner，格子页 GI/Blob/GA）：界面只显示一套标量（当前卡尺 / 当前格），后台 `m_nTemp*/m_dTemp*` 数组存全部实例。
- 切换实例：`UpdateData(TRUE)` →（若同步）当前标量铺满全部实例 → 当前标量存入“旧索引”槽 → 从“新索引”槽载入 → `UpdateData(FALSE)` → 旧索引=新索引（格子页再调“获取训练图像”重画高亮格）。
- 格子页编辑框 EN_CHANGE：同步时立即把该字段铺满全部格（Blob:743–836 等）。
- `UpdateXxxData(true)`：当前标量写当前槽 → 整个数组拷进参数结构；`(false)`：参数结构 → 数组 → 当前槽 → 标量。
- 下标 `[行 j][列 i]`，循环外层列、内层行（Blob:40–57），与工具存盘键 `Para_<j><i>` 对应（search-01/07）。
- “参数同步”框：Line/Circle 资源里隐藏且禁用（rc:436、102），缺省 TRUE；Corner 资源禁用（rc:226）、缺省 FALSE、加载时不回读（Cor:219、324，工具侧也强制 0，search-05:311）；格子页可用、缺省 TRUE。
- 卡尺数常量（BaseSearchTool.h:46–51）：角 2、矩形 4、线 1、圆 1、格子 10×10。Line/Circle 的“卡尺2–4”单选在资源里隐藏禁用（rc:104–106、408–410），所以长度为 1 的数组不会越界。

**3.4 搜索等级**（DlgSearch.cpp:2856/2898/2918/2940，取系统选项 `optionInfo.m_nSearchToolLevel`）：宿主 `SetSearchToolLevelBase` → 子页 `SetSearchToolLevel(level)`，仅 level∈{0,1,2} 生效：Quick `Grau = 2/4/8` 并同步滑条（Qk:1066–1090），Pattern 速度下拉 = level+3 → CoarseScale 4/5/6（Pat:923–932）；CRS 对内嵌两页做同样的事（CRS:616–652）；其余页空实现。

### 4. 粗定位页：几何（Quick）、区域（Pattern）、固定点（Fix）

两页对 13 种工具类型一视同仁，写的都是**无后缀字段**（粗定位 0）（Qk:84–1019、Pat:60–892）。

**Quick（几何定位，rc“几何参数设置”）**

| 控件（rc 文字） | 成员 | 写入 | 含义 / 单位 | 缺省 | 校验（意图） |
|---|---|---|---|---|---|
| 速度 IDC_EDT_GRAU | m_dGrau | TrainData.m_dGrau | 特征粒度，越大越快越粗 | 2.0 | [1,19] 否则 2；滑条 1..8 |
| 对比度 IDC_EDT_NOISETHRE | m_lNoiseThre | TrainData.m_lNoiseThre | 边缘对比阈值（灰度） | 10 | [1,255] 否则 10；滑条 1..255 |
| 轮廓长度 IDC_EDT_LENGTH_THRE | m_lLengthThre | TrainData.m_lLengthThre | 最短轮廓（像素） | 20 | 无；滑条 0..200 |
| （无控件） | m_bBaseQuickToolFeature | TrainGui.m_bQuickFeature | 训练后显示特征轮廓 | TRUE | — |
| 角度下限/上限（−180～180） | m_dAngleLow/High | **SearchData**.m_dAngleLow/High | 搜索角度范围，度 | −5/+5 | low>high → ±5 |
| 缩放下限/上限（0.8～1.2） | m_dSizeLow/High | SearchData.m_dSizeLow/High | 尺度范围，倍 | 1.0/1.0 | 各自∉[0.8,1.2]→1；low>high→1/1 |

**实时重训**：双击缩略图（`WM_SV_DISPLAY_DBLCLICK`，Qk:1157–1174）→ `m_bRefreshTrainFearture=TRUE`、显示三根滑条；此后拖滑条（Qk:1176–1213）或改三个编辑框（Qk:1241–1383）都会调 `m_pDlgParent->m_pDlgBaseRoughSearchTool->OnBnClickedBtnTrain()`。该宿主训练函数只接受 101 类型（DlgBaseRoughSearchTool.cpp:960–977），**其他工具类型里的 Quick 页实时重训一律报“定位工具类型异常”**。

**Pattern（区域定位，rc“区域参数设置”）**

| 控件 | 成员 | 写入 | 换算 | 缺省 | 校验 |
|---|---|---|---|---|---|
| 精细（下拉 精细/标准/粗糙） | m_nPatAccuracyMode | TrainData.m_Accuracy | `Accuracy = 1<<下标` → 1 VeryFine / 2 Fine / 4 Coarse；回读下标 = Accuracy/2 | 下标 1 → 2 | — |
| 速度（下拉 1/4倍速、1/2倍速、标准、2倍速、4倍速、8倍速） | m_nPatSpeedMode | TrainData.m_CoarseScale | `CoarseScale = 下标+1` → 1 原始 … 6 1/32 金字塔；回读下标 = CoarseScale−1 | 下标 3（2倍速 → 4 = 1/8） | — |
| 角度下限/上限 | m_dAngleLow/High | **TrainData**.m_dAngleLow/High | 度 | −5/+5 | low>high → ±5 |
| 周期 | m_nCycleNumber | TrainData.m_nCycleNumber | 旋转对称周期 | 1 | 钳 [1,8] |

枚举值见 svDef.h:271–287。注意 Quick 的角度范围是**搜索**参数，Pattern 的角度范围是**训练**参数。

**Fix（固定点，101）**：两组单选“固定点模式 / 第二标记点固定点模式”：0 `eImageCenter` 图像中心、1 `eAnyPoint` 任意点（BaseSearchTool.h:57–62），写 TrainGui.m_FixedPosMode / m_FixedPosMode2，缺省 1；点单选立即 `UpdateTrainData(true)`（Fix:191–204）。语义：图像中心取 (W/2, H/2) 整数除（search-11:282/309）。

### 5. 组合 / 矩形工具的“粗定位 1 / 粗定位检查”页（CRS）

同一对话框服务两种工具：301 组合（页 1）与 105 矩形（页 3，“粗定位检查”）。内嵌一个 Quick 页和一个 Pattern 页（放在 TabCtrl 区域里，按“工具选择”下拉 几何/区域 显示其一，选“无”两者都不显示，CRS:666–704、744–803），但**不调用它们的 UpdateTrainData**，而是直接读其成员写 `*1` 字段：

| 控件（rc） | 成员 | 写入（301 与 105 同名） | 缺省 | 校验 |
|---|---|---|---|---|
| 工具选择 几何/区域/无 | m_nSearchToolType | TrainData.m_nBaseRoughSearchToolIndex1 | 0 | — |
| 启用掩模 + 设置掩模 | m_bEnableMask | TrainData.m_bMaskEnable1 | FALSE | — |
| 第二标记点（仅 301） | m_bSecondMark | TrainGui.m_bAux0ModelPointVisible1 | FALSE | — |
| 内嵌 Quick：速度/对比度/长度 | m_dlgBaseQuickTool.* | TrainData.m_dGrau1 / m_lNoiseThre1 / m_lLengthThre1；TrainGui.m_bQuickFeature1 | 2/10/20 | Grau[1,19]、对比度[1,255] |
| 内嵌 Quick：角度、缩放 | 同上 | SearchData.m_dAngleLow1/High1、m_dSizeLow1/High1（**两种工具类型都取 Quick 页**） | ±5、1..1 | 同 Quick |
| 内嵌 Pattern：精度/速度/角度/周期 | m_dlgBasePatternTool.* | TrainData.m_Accuracy1=1<<i、m_CoarseScale1=i+1、m_dAngleLow1/High1、m_nCycleNumber1 | 同 Pattern | 周期 [1,8] |
| 相似度(0.1～1.0) | m_dAcceptScore | SearchData.m_dAcceptScore1 | 0.8 | [0,1] 否则 0.8 |
| 个数 | m_nSearchNum | m_nSearchNum1 | 1 | ≥1 |
| 清晰度分数(0～1.0) 勾选+值 | m_bEnableSharpness / m_dSharpnessThre | m_bEnableSharpness1 / m_dSharpThre1 | FALSE/0.5 | [0,1] 否则 0.5 |
| 粗定位修正1（仅 301） | m_bFixWithSearch1 | SearchData.m_bFixWithSearch1 | FALSE | — |
| 启用（检查工具，仅 105） | m_bRoughCheckTool | SearchData.m_bRoughCheckTool1 | FALSE | — |
| 搜索结果位置排序（分组恒隐藏，CRS:728–742） | m_bCoordSortEnable / m_nCoordSortMethod / m_dCoordSortGap / OrderX / OrderY | m_bCoordSortEnable1 / m_nCoordSortMethod1 / m_dCoordSortGap1 / m_nCoordSortOrderX1 / Y1 | 关 / 0 按X / 64 / 0 降序 / 0 降序 | 间隔<0→64 |

“粗定位修正1”语义（search-03）：用工具 0 的结果 P1 修正工具 1 的搜索框。“检查工具”语义（search-09/10）：矩形工具在期望位置跑第二个模板，失败则整次搜索返回 false。

按钮/隐藏逻辑：
- **换工具类型**（CRS:805–855）：清缩略图，索引 1/3，`SetTrainState(false)`（必须重训）。
- **训练**（CRS:1297–1409）：几何→先置 `m_bBaseQuickToolFeature=TRUE` 再提交、`Train()`、`GetTrainResultImage1` 放进几何缩略图；区域→同理放进区域缩略图；**“无”→不调 Train()，直接报“训练成功”并置 TrainUpdated**。获取训练图像时置 `m_bBaseQuickToolFeature=FALSE`（CRS:1269），训练图尺寸变化时释放掩模（CRS:1276–1284）。
- **设置掩模**（CRS:884–913）：`GetProcessImage(TrainData, 训练图) → Gray8`（按通道配置转灰度）作参考图；`GetMaskImage1` 取现有掩模（尺寸不符先释放）→ `CDlgMaskEdit` 模态 → 确定后 `SetMaskImage1` + 重画（不自动重训）。
- **提取标记点**（CRS:925–1132）：需已训练。训练框 R = 几何 `m_QuickTrainAffineRect1.BoundingBox()` 或区域 `m_PatternTrainRect1.BoundingBox()`；子图 = 训练图裁 R；参考点相对坐标 p′ = ModelPoint1 − R.UL（301 且第二标记点可见时追加 Aux0ModelPoint1 − R.UL）；`CDlgPatternCenterSet` 返回新相对点 q′，写回 ModelPoint1 = q′₀ + R.UL（Aux 同理）→ `SetTrainGuiParam` → **立即 `Train()`** → 显示训练图。未训练→“打开提取界面失败/定位工具未训练”。
- **全图搜索**（CRS:1141–1214）：`TrainGui.m_SearchRect1 = (0,0,W训练图,H训练图)`；若已训练则立刻重训，成功报“全图搜索设置成功，模板已重新训练”，失败报“全图搜索设置失败/模板重新训练失败”。
- **运行中锁定**（CRS:170–207）：`m_pVisionASM->m_bIsRun_DlgSearch` 为真时禁用 获取训练图像 / 训练 / 提取标记点 / 全图搜索；无训练图时禁用掩模控件。
- “>>/<<”按钮折叠训练/搜索/排序分组（CRS:1483–1571）。

### 6. 组合输出页（CRI，301 页 2）

| 控件 | 成员 → SearchData | 含义 | 缺省 |
|---|---|---|---|
| 结果输出 下拉 | m_nCornerResult（存盘键 CombineResult） | 0 粗定位连线中点 / 1 粗定位检查 / 2 粗定位二次定位 | 0 |
| Mark距离检查 | m_bMarkDistance | 两标记距离检查开关（仅模式 0 显示） | FALSE |
| 像素当量 | m_dPixelRatio | mm/pixel | 1.0 |
| 最大值 / 最小值 | m_dMaxDistance / m_dMinDistance | mm | 10 / 0 |
| 当前值（只读） | m_dCurDistance | 上次搜索的距离 mm | 0 |

说明标签（CRI:158–223）与工具实现（search-03 §6）一致的真实输出：
- 模式 0：主点平移 = 粗定位 0 结果 P1；角度 = 辅助点 0（找线角点或 P1）→ P2 连线方向 `atan2` 换算到 [0,360)；辅助点 1 = P1（或角点），辅助点 2 = P2。**下拉文字“连线中点”与实际不符——不算中点**。
- 模式 1：主点 = 粗定位 0 的位置与角度；辅助点 1 = 粗定位 0 的第二参考点；粗定位 1 只作存在性检查。
- 模式 2：主点 = 粗定位 1 的位置与角度；辅助点 1 = 粗定位 1 的第二参考点。
- 距离（search-03:235）：d = |P1P2| · PixelRatio；`m_dCurDistance = atof("%.3f", d)`；用未取整 d 判 d>Max 或 d<Min → 错误码 −41。

### 7. 卡尺页：找线（Line，102）、找圆（Circle，104/302）、角两线（Corner，103/302）

共同参数（每条线/圆一套，写 TrainData/TrainGui 数组 `[i]`）：

| 控件（rc） | 成员 | 写入 | 缺省 | 校验（意图） |
|---|---|---|---|---|
| 卡尺数 | m_n…CaliperNum | TrainGui.m_n{Line,Circle}CaliperNum[i] | 20 | <2→3；EN_CHANGE 时 [2,1000] 内立即提交重画 |
| 忽略数 | m_n…OutLineNum/OutPointNum | TrainData.m_n{Line,Circle}OutPointNum[i] | 10 | ∉[0,卡尺数−2]→0 |
| 对比度 | m_d…ContrastThre | TrainData.m_d…ContrastThre[i] | 10 | ∉[0,255]→10 |
| 滤波半宽 | m_l…FilterHalfWidth | TrainData.m_l…FilterHalfWidth[i] | 1 | <1→1 |
| 极性 暗到亮/亮到暗/无极性 | m_n…PolarityMode | TrainData.m_edgeProperty{Line,Circle}[i]（EdgePolarity 0/1/2，svDef.h:159–164） | 1 亮到暗 | — |
| 启用双极性 | m_b…EnableDualEdge | TrainData.m_b…EnableDualEdge[i] | FALSE | — |
| 按分数排序 | m_b…SortByScore | TrainData.m_b…SortByScore[i] | TRUE | — |
| 启用掩模 | m_bLineEnableMask / m_bCircleCaliperMask | TrainGui.m_bLineEnableMask[i] / m_bCircleCaliperMask[i] | FALSE | — |
| 显示卡尺 | m_b…ShowCaliper | TrainGui.m_b{Line,Circle}CaliperVisible[i] | FALSE | — |
| 显示拟合点 | m_b…ShowFitPoint | SearchGui.m_b{Line,Circle}ShowFitPoint[i] | FALSE | — |
| 参数同步 | m_b…ParaSame | TrainData.m_b{Line,Circle}ParaSame | Line/Circle TRUE，Corner FALSE | — |

线类（Line、Corner）另有：拟合点序号 `m_nLineFitPointIndex`→TrainData.m_nLineFitPointIndex[i]（缺省 0，<0→0）；显示方式 直线/线段 `m_nLineSearchShowMode`→SearchGui.m_nLineSearchShowMode[i]（0/1）。

Line 独有：直线角度类型下拉 0 任意角度 / 1 水平 / 2 垂直 → TrainData.m_nLineAngleType[i]（只影响训练线段端点方向规整，search-08:266）。

Circle 独有：向心性 0 向心 `eInward` / 1 离心 `eOutward` → TrainGui.m_CircleCaliperInwardMode[i]（svDef.h:236–240），缺省向心。

Corner 独有（卡尺 1 = 水平线、卡尺 2 = 垂直线，rc:197–198）：
- 灰度判定（20240422，**只在 103 写入**，302 不写）：启动灰度判定 `m_bEnableJudgeGrayForward`（FALSE）、低阈值 `m_nJudgeGrayForwardLow`（0）、高阈值 `m_nJudgeGrayForwardHigh`（255，rc 误标“低阈值”）、起始位置 `m_nRangeStartForward`（2 像素）、像素跨度 `m_nRangeLengthForward`（5）→ TrainData 同名数组 [i]，由工具传给 `scFindLine::EnableJudgeGrayForward(...)`（search-05:205）。
- 滤波预处理（**只 103**，SearchData）：启用 `m_bEnableFilter`（FALSE）、方式 `m_nIndexImageFilterMode` 0 最大值 / 1 最小值 / 2 差值（最大−最小）、半宽 `m_nFilterHalfWidth`（1，键盘限 1..49）。103 的搜索按钮用 `Search(img, 结果图)` 把滤波后的图显示出来。
- 灰度阈值意图校验：低 <1→1、>255→1（应为 255，笔误）；高 <1→1、>255→255（Cor:516–531，实际被覆盖）。

### 8. 输出模式说明页

**CircleInspect（104 页 2）**：

| 控件（rc） | 成员 → SearchData | 含义 / 单位 | 缺省 |
|---|---|---|---|
| 结果输出 圆心/水平直径/垂直直径 | m_nCircleResult | 0 主点=圆心、角=粗定位角；1 主点=水平直径左端、辅 1=右端；2 主点=垂直直径上端、辅 1=下端 | 0 |
| 圆心结果偏移 | m_bCircleCenterOffset | 开关 | FALSE |
| 直角坐标系 / 极坐标系 | m_nCircleCenterCoordMode | 0 直角 / 1 极坐标 | 0 |
| 像素偏移 / 半径偏移 | m_nCircleCenterMoveMode | 直角下 0 像素 / 1 半径倍数 | 0 |
| X/Y 方向（像素） | m_dCircleCenterLengthX/Y | 像素 | 0 |
| X/Y 方向（倍） | m_dCircleCenterRadiusX/Y | 半径倍数 | 0 |
| 角度(0°~360°) / 半径(倍) | m_dCircleCenterAngle / m_dCircleCenterRadius | 度 / 倍 | 0 |
| 圆半径检测、最小值/最大值(pixel)、当前半径(只读) | m_bRadiusInspect / m_dRadiusMin/Max / m_dCurRadius | 像素 | FALSE/0/0 |

圆心偏移公式（search-02:338–344）：直角+像素 c←c+(Lx,Ly)；直角+半径倍 c←c+(Rx·r, Ry·r)；极坐标 c←c+ρ·r·(cos α, sin α)，α 为度、图像 y 向下。

**CornerInspect（103 页 2）**：启用夹角检测 `m_bCornerAngle`；夹角计算值 `m_dCornerAngle`（只读，3 位小数，度）；夹角真值 `m_dCornerAngleReal`、波动范围 `m_dCornerAngleRange`（度）；夹角修正 `m_nLineAngleMode` 0 无（=判定：|真值−实测| ≥ 范围即失败）/ 1 线1修正 / 2 线2修正（绕辅助点旋转该线使夹角等于真值）；搜索角度设置 `m_nCornerSearchAngle` 0 粗定位角 / 1 卡尺1(水平)线角（SignedNormMod180）/ 2 卡尺2(垂直)线角（NormMod180）。全部写 SearchData（CorI:131–136），语义见 search-05 §6。说明：主点=两线交点、角=粗定位角、辅1/2=线1/2中点（CorI:206–218）。

**CornerCircleInspect（302 页 3）**：无参数；说明：主点=两线交点、角=粗定位角、辅1/2=线1/2中点、辅3=圆心（CCI:186–201）。

**RectInspect（105/106 页 2）**：`m_nCornerResult` → SearchData.m_nCornerResult：

| 值 | 下拉文字（RI:562–572） | 说明标签 | 工具实际（search-10 §5） |
|---|---|---|---|
| 0 | （直线12交点）与（直线34交点） | 主点=线12交点、角=粗定位；辅1=线34交点 | Pos=P0、Aux0=P2 |
| 1 | 四条直线交点 | 主点=粗定位1结果；辅=12、23、34、41 交点（标签都写“辅助点1”） | Pos=粗定位点；Aux0..3=P0..P3 |
| 2 | 矩形中心 | 主点=矩形中心 | (P0+P1+P2+P3)/4 |
| 3–6 | 左上12 / 右上14 / 左下23 / 右下43 | 对应交点 | P0 / P3 / P1 / P2 |
| 7–10 | 上(线1中点) / 左(线2) / 下(线3) / 右(线4) | 主点=中点、角=该线角 | 两端交点中点、ang(Lk) |

卡尺 1–4 = 上/左/下/右（rc:546–549）。

### 9. 网格检测页（IA / GI / Blob / GA）

**InspectArea（201/202 页 1）**：区域等分设置 `m_bAverArea`（TRUE）、等分行数/列数下拉下标 → `TrainGui.m_nRowNum/ColNum = 下标+1`（1..10，回读减 1）、等分行间距/列间距 `m_dRowDis/m_dColDis`（像素，缺省 100）→ TrainGui。任何改动都 `SetTrainState(false)` 并重画（IA:313–445、635–724），备注“参数/GUI 改动需重新训练”。

**GrayInspect（201 页 2；103 的灰度页）** 每格 `[j][i]`：

| 控件（rc） | 成员 → SearchData 数组 | 缺省 | 意图校验 |
|---|---|---|---|
| 亮度范围 勾选 + 最小/最大 | m_bMeanRange / m_dMinMean / m_dMaxMean | TRUE / 0 / 255 | [0,255]、min<max，否则 0/255 |
| 均匀度范围 勾选 + 最小/最大 | m_bStdRange / m_dMinStd / m_dMaxStd | TRUE / 0 / 255 | 同上 |
| 结果翻转（两个，rc 隐藏禁用） | m_bMeanInvert（写）/ m_bStdInvert（**不写**） | FALSE | — |
| 当前值 / 检测结果 / 错误类型（只读） | m_dCurMean / m_dCurStd / m_strInspectResult / m_strErrorType | — | — |
| 检测参数同步、逻辑判定 与/或 | m_bGrayParaSame / m_nLogicIndex（0 与 / 1 或） | TRUE / 0 | — |
| 等分区域序号 行/列 | m_nRowIndex/ColIndex → TrainGui（201） | 0/0 | — |

103 下隐藏行列号、同步、逻辑控件（GI:130–159，20250409），只用 [0][0]；是否启用灰度检测由宿主页 `m_bEnableGray`（DlgBaseRoughCornerSearchTool.cpp:72/353）决定。

**BlobInspect（202 页 2）** 每格：缺陷颜色 0 白/1 黑 `m_nDefectType`（0）、分割阈值 `m_nBinaryThre`（80，[0,255]）、最大/最小有效面积 `m_dMaxAcceptArea/m_dMinAcceptArea`（100000/10 像素²）、最大允许缺陷面积 启用+值 `m_bDefectArea/m_dMaxDefectArea`（FALSE/50）；只读：最大/最小缺陷面积、最大/最小灰度、检测结果、错误类型；同步、逻辑同 GI。判定语义（search-01）：硬阈值分割（颜色决定是否反相）→ 面积过滤 → 格内须至少 1 个 Blob → 可选最大面积 ≤ 缺陷面积上限；逐格与/或合成。

**GrayArea（401 页 1，“灰度穴位”）**：网格同 IA 但间距缺省 10、行列数**不**置未训练；当前格 `m_nRowIndex/ColIndex` → TrainGui。每格：定位亮度范围 `m_dMinMean/m_dMaxMean`（勾选 `m_bMeanRange` 隐藏恒 TRUE）、检测亮度范围 = 料盘均值 `m_dTrayMinMean/m_dTrayMaxMean`（勾选隐藏）、产品面积范围 `m_bAreaRange` + `m_dMinArea/m_dMaxArea`、标准差控件全隐藏（rc:336–354）。若 TrainGui.m_bEnableRect（矩形页“启用矩形定位”）为真，面积检测被强制关闭并禁用勾选框（GA:285–288、325–358）。判定语义（search-07）：料盘均值区分“空位”与“搭边”，面积=四角外接框面积。缺省不一致：构造面积 [100,10000]（GA:39–40），临时数组 [0,255]（GA:64–65），意图校验也按 255 钳——见缺陷。

### 10. 读码页（DM 501 / QR 502）

13 个参数 → `TrainData.m_FindDMCodePara` / `m_FindQRCodePara`（DM:132–145、QR:132–146），单选下标即枚举值（svCodeCalibrateDef.h:33–76）：

| 控件（rc） | 字段 | 取值 | 缺省（DM / QR） |
|---|---|---|---|
| 读码方法 默认/VSB/VSC | m_methodDecode | 0/1/2 | 默认 / VSB（QR 的“默认”单选禁用，rc:458） |
| 全局采样等级 | m_nSampleLevelGlobal | 整数 | 0 |
| 运行模式 一般/专业/快速 | m_modeApp | 0/1/2 | 一般 |
| 畸变标志 关/开 | m_flagDistortion | 0/1 | 关 |
| 镜像模式 关/开/任意 | m_modeMirror | 0/1/2 | 任意 |
| 离散标志 连续/离散/任意 | m_flagDiscrete | 0/1/2 | 连续 |
| 极性 白底黑码/黑底白码/任意 | m_modePolarity | 0/1/2 | 任意 |
| 矩形标志 正方形/长方形/任意 | m_flagRectangle | 0/1/2 | 正方形 |
| 最大个数 | m_nMaxCodeNum | 整数 | 1 |
| 最小 / 最大尺寸 | m_nMinBarSize / m_nMaxBarSize | 整数 | 20 / 500 |
| 采样等级 | m_nSampleLevel | 整数 | 1 |
| 读取超时(ms) | m_nWaitingTime | ms | 1000 |

缺省取自 `FindDMCodePara()`（svCodeDM.h:52–80）/ `FindQRCodePara()`（svCodeQR.h:46–72），在 OnInitDialog 里填界面（对话框构造的全 0 被覆盖）。使能矩阵（DM:289–399、QR:291–401，全局采样/个数/尺寸/超时始终可编辑）：

| 控件组 | 默认 | VSB | VSC |
|---|---|---|---|
| 采样等级 | 开 | 开 | 关 |
| 运行模式 | 关 | 开 | 开 |
| 畸变 | 关 | 开 | 关 |
| 镜像 | 开 | 开 | 关 |
| 离散 / 极性 | 关 | 开 | 开 |
| 矩形 | 关 | 开 | 关 |

结果排序（可见）：勾选 / 方法 0 按X、1 按Y、2 先X后Y、3 先Y后X / 间隔（缺省 64）/ X、Y 方向 降序=0、升序=1 → SearchData.m_bCoordSortEnableCode、m_nCoordSortMethodCode、m_dCoordSortGapCode、m_nCoordSortOrderXCode/YCode。全图搜索：`TrainGui.m_TrainCodeRect = (0,0,W,H)`，已训练则重训（DM:457–490）。

### 11. 持久化

子页本身不读写文件、不碰注册表；所有值经 `Set*Param` 进工具的 tmp 参数，由工具 `SaveModelToFile` 落 XML（键名见 search-01…14，如组合 `CombineResult/MarkDistance/PixelRatio/MaxDistance/MinDistance/FixWithSearch1`、矩形 `RoughCheckTool1/CornerResult`、圆 `CircleResult/CircleCenterCoordMode/...`、角 `CornerAngle/CornerAngleReal/CornerAngleRange/LineAngleMode/CornerSearchAngle`、灰度格 `Para_<j><i>/...`）。单选/下拉都按**下标原值**存为枚举整数，故配置里 `CoordSortOrderX=0` 即“降序”（`eDescending=0`，svDef.h:136–140；对话框缺省也是 0）——可回答 search-11:352 的疑问。唯一自带的副作用是 CRS 清晰度改值写操作日志（g_opLogFile 级别 6）。

## 接口与调用关系

**本范围调用**：
- 工具基类 `CBaseSearchTool`（BaseSearchTool.h）：`GetSearchToolType`、`Get/SetTrainDataParam`、`Get/SetTrainGuiParam`、`Get/SetSearchDataParam`、`Get/SetSearchGuiParam`、`UpdateGuiDisplay`、`SetTrainImage`、`GetTrainImage`、`Train`、`Search(img)` / `Search(img, out)`、`GetResultErrInfo`、`IsTrained`、`SetTrainState`、`GetProcessImage`、`GetMaskImage1/SetMaskImage1`、`GetTrainResultImage1`、成员 `m_nBaseSearchToolIndex`。
- 设置窗 `CDlgSearch`（DlgSearch.h/.cpp）：`m_pSearchTool`、`m_pTrainDataParam/m_pTrainGuiParam/m_pSearchDataParam/m_pSearchGuiParam`、`m_imageInput/m_imageTrain/m_imageResult`、`m_comboDisplayType`、`UpdateGuiDisplay`、`UpdateStatusBar`、`m_bStatusBarFlag/m_strStatusBarInfo1/2`、`m_bTrainDataUpdated/m_bSearchDataUpdated`、`m_bSysKeyboardEnabled`、`m_ctrlKeyboard.Show{Numeral,NumeralDot,NumeralDotSymbol}KeyBoard`、`m_pVisionASM->m_bIsRun_DlgSearch`、`m_pDlgBaseRoughSearchTool->OnBnClickedBtnTrain`（Quick 实时重训）。
- 其他：`CDlgMaskEdit`（掩模编辑）、`CDlgPatternCenterSet`（标记点提取）、`scTimer`、`g_vsLanguage`（多语言串、LoadWindowRes）、`g_opLogFile.SaveLogText`、`CLabel`（说明标签）、`scGuiDisplay`（缩略图）。

**调用本范围**：各宿主 `DlgBaseRough*SearchTool.cpp` 在 OnInitDialog 中 `Create` 子页并设 `m_pDlgParent`，经 `UpdateTrainDataBase/UpdateSearchDataBase/SetSearchToolLevelBase…` 统一调子页（如 DlgBaseRoughBlobInspectTool.cpp:150–154、DlgBaseRoughCircleSearchTool.cpp:151–152）；`DlgSearch.cpp:2856…2940` 传入搜索等级。CRS 自己内嵌 Quick/Pattern 两页（CRS.h:29–30、CRS:784–792）。

## 复刻要点

1. **参数映射照搬**：Pattern `Accuracy = 1<<下标`（1/2/4）、`CoarseScale = 下标+1`（1..6）及其逆运算（Accuracy/2、CoarseScale−1）；网格行列数 = 下拉下标 + 1；所有单选/下拉按下标原值存枚举（EdgePolarity 0 暗→亮、1 亮→暗、2 无；SortOrder 0 降序、1 升序；CoordSortMethod 0 X、1 Y、2 先X后Y、3 先Y后X；FixedPos 0 图像中心、1 任意点；读码各标志 0/1/2）。导入 BV 配置时必须按这些值解释。
2. **缺省值**照表（第 4–10 节），尤其 Pattern 速度下标 3、精度下标 1、Quick Grau 2/对比度 10/长度 20、找线卡尺 20/忽略 10/对比度 10/半宽 1/亮到暗/按分数排序、Blob 阈值 80/面积 [10,100000]、读码 VSB/默认 与 1000 ms 超时。
3. **字段归属**：Quick 角度/缩放是搜索参数，Pattern 角度是训练参数；组合/矩形检查页用 `*1` 后缀字段且其角度缩放永远取 Quick 页；Corner 的灰度判定与滤波只对 103 生效，302 不写。
4. **页签索引语义**：编辑态按页训练/搜索单步，运行态 −1 走全链；组合页 2 等同全链。Quartz 的“分步训练/试跑”应保留同样的分步语义（每步只训练对应子工具）。
5. **改动即置未训练**的场合：换粗定位工具类型（CRS:834/841）、网格行列/间距/均分（IA）；其余参数改动只提交不重训，需手动“训练”。提取标记点、全图搜索（已训练时）会**自动重训**。
6. **组合输出模式**按 search-03 的真实算法实现，不要按下拉文字“连线中点”去算中点；距离 = 像素距离×当量，3 位小数显示，用未取整值比较，越界错误码 −41。
7. **提取标记点坐标**：对话框里点是相对训练框外接矩形左上角的，写回时 + UL。
8. **计时**：状态栏 `T:%.1fms` 只覆盖 `Search()` 调用。
9. **校验**：BV 实际不生效（3.1），现场配置可能含越界值。Quartz 建议实现“意图范围”校验，但导入旧配置时不得静默改值（要提示），否则复刻结果会与 BV 不一致。
10. 本分片无 PLC 指令、寄存器、握手时序；协议兼容不受影响。

## 疑点与缺陷

1. **校验整体失效**：除 Pat/Qk 外 `CheckDlgDataValidation` 改的成员随即被 `UpdateData(TRUE)` 覆盖（Blob:605–606、Cir:670–671、Cor:939–943、CRS:1446–1448 等）；CRS 直接改内嵌页成员，之后 `m_dlgBaseQuickTool.UpdateData(TRUE)`（CRS:236、306、407）同样覆盖。
2. **Blob 面积按 0..255 校验**（Blob:308–324，从灰度页抄来）：若校验生效，缺省最大面积 100000 会被改成 255。
3. **CRI 距离校验条件写反**（CRI:257–261）：`Max > Min` 时反而复位为 10/0。
4. **CRI 下拉文字“粗定位连线中点”与实际输出不符**（CRI:309 对 CRI:166 及 search-03 §6）：主点是粗定位 0 的位置，不是中点。
5. **GI 切换行时 MeanInvert 取错数组**：`m_bMeanInvert = m_bTempMeanRange[..]`（GI:596）。
6. **GI 的 StdInvert 从不写入/读出参数结构**（GI:237–270、303–313），界面值只活在对话框里（控件已隐藏，影响有限）。
7. **Quick 实时重训只对 101 有效**（Qk:1187/1198/1208/1267/1323/1380 → DlgBaseRoughSearchTool.cpp:960–977 拒绝其他类型）。
8. **Qk 对比度编辑框同步错了滑条**（Qk:1308–1319 改的是 Grau 滑条）；Grau 滑条范围 1..8 与校验 1..19 不一致（Qk:1137 对 1030）。
9. **CRS 提取标记点内存泄漏**：`new` 出的 TrainGuiParam 在 `return` 早退路径不释放（CRS:947→997、1048→1088）；301 第二标记点可见时直接取 `vecModelPointResult[1]`，未检查返回个数（CRS:1014–1015）。
10. **CRS 清晰度开关用旧值**：`OnBnClickedChkEnableSharpness` 没先 `UpdateData(TRUE)`（CRS:1138），编辑框使能滞后一拍。
11. **CRS 选“无”训练直接报成功**（CRS:1395–1405），不调用 `Train()`；组合工具（301）在“无”时 Search 无匹配分支返回 false（search-03 §6）。
12. **CRS 分组折叠的“页签==1 则返回”判断永不成立**：Tab 未插入任何页（CRS:780–797 无 InsertItem），`GetCurSel()` 恒 −1（CRS:1487/1517/1547）。排序分组恒隐藏（CRS:728–742），其参数只能靠配置。
13. **CRS 对 105 隐藏“第二标记点”**（CRS:357），但 `UpdateTrainControlDisplay(TRUE)` 又会把它显示出来（CRS:711），界面不一致（值不写入，无害）。
14. **同步按钮逻辑**：Cir/Line/Cor 的“参数同步”处理函数不先 `UpdateData(TRUE)`、也不看勾选状态，无条件铺满（Cir:471–496、Line:368–395、Cor:602–634）；Cir 向心性单选同步用旧值（Cir:608–623）。
15. **Corner 灰度判定临时数组构造未初始化**（Cor:46–62，靠 OnInitDialog 570–574 补）；灰度低阈值 >255 被置 1（Cor:520–523，应为 255）；rc 把高阈值也标成“低阈值”（rc:228/230）；`OnBnClickedCheckEnableFilter` 手动取反（Cor:1302）与 DDX 并存。
16. **空指针风险**：GA:1216、GI:132/779、IA:460、DM:461–463、QR:464–466 在 `m_pSearchTool` 可能为空时直接解引用；CRI/CCI/RI 构造不初始化 `m_pDlgParent`（CRI:14–24、CCI:14–18、RI:14–19）。
17. **GA 缺省矛盾**：构造面积 [100,10000]、临时数组 [0,255]（GA:39–40 对 64–65），意图校验按 255 钳（GA:438–454）；与 search-07“缺省 MaxArea=255 导致全判面积异常”一致。GA 的“检测参数同步”处理函数为空（GA:1320–1323），GA 搜索不显示耗时（GA:1288–1300）。
18. **RI 说明标签**：模式 1 的四个辅助点都写成“辅助点1”（RI:184–193、376–385）。
19. **DM/QR 注释错位**：`IDC_EDIT_SAMPLELEVEL`（15.采样等级）被注释成“3.全局采样参数”（DM:296/349、QR:298/351）；全局采样等级始终可编辑。
20. **死代码**：CRS 的 `*Base` 系列函数整段注释（CRS:107–168）；Line 的卡尺切换在只有 1 条线时无意义；Line 角度类型下拉处理函数为空（Line:534–537）；多数 `SetSearchToolLevel/RemoveImage/ClearScreen/UpdateDlgItem/UpdateControlDisplay` 为空实现。
