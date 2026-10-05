# ui-search-03 定位工具对话框（第 3 组）：定位模板设置主窗 CDlgSearch、粗定位三对话框、几何/区域定位页、掩膜/复制/十字设置

> 范围：VisionASM10 下 26 个文件（约 19 000 行），全部逐行读完。行号缩写：
> **R**=DlgBaseRoughSearchTool.cpp，**RR**=DlgBaseRoughRectSearchTool.cpp，**SP**=DlgBaseRoughSpeciPickSearchTool.cpp，
> **QS**=DlgQuickSearchTool.cpp，**PS**=DlgPatternSearchTool.cpp，**DS**=DlgSearch.cpp，**ME**=DlgMaskEdit.cpp，
> **CP**=DlgSearchToolCopyPos.cpp，**GS**=DlgSearchGrapchSetting.cpp，**PPD**=DlgPatternPosPosDistanceTool.cpp，**ML**=DlgSearchToolModelLibrary.h。
> 本分片是“界面层”：不含任何 PLC 指令/寄存器，算法都委托给 `CBaseSearchTool` 派生类（search-xx 分片）。真正要复刻的是**参数↔配置字段的映射、校验/复位规则、训练/搜索/保存的状态机**。

## 覆盖清单

### 文件状态

| 文件 | 行数 | 状态 |
|---|---|---|
| DlgBaseRoughRectSearchTool.cpp | 1431 | 编译（.h 在别的分片） |
| DlgBaseRoughSearchTool.h / .cpp | 113 / 1342 | 编译 |
| DlgBaseRoughSecondSearchTool.h / .cpp | 40 / 104 | .h 被 DlgSearch.h:62 包含；.cpp 在 vcxproj 但除 `#include "stdafx.h"` 外**全部注释**，DlgSearch 只持有恒为 NULL 的指针（DS:86） |
| DlgBaseRoughSpeciPickSearchTool.h / .cpp | 124 / 1549 | 编译（“拾取专用定位工具”，20240627 新增） |
| DlgBaseSecondSearchTool.h / .cpp | 63 / 449 | **整文件注释**（20250925 “二次粗定位”半成品） |
| DlgMaskEdit.h / .cpp | 59 / 167 | 编译，所有掩膜按钮共用 |
| DlgPatternPosPosDistanceTool.h / .cpp | 203 / 1629 | **死代码**：不在 VisionASM.vcxproj，无引用 |
| DlgPatternSearchTool.h / .cpp | 123 / 1061 | 编译（“2. 区域定位工具”页） |
| DlgQuickSearchTool.h / .cpp | 132 / 1367 | 编译（“1. 几何定位工具”页） |
| DlgSearch.h / .cpp | 239 / 3889 | 编译（“定位模板设置”主对话框） |
| DlgSearchFailWarning.h / .cpp | 21 / 33 | 编译但**无任何引用**（空壳） |
| DlgSearchGrapchSetting.h / .cpp | 40 / 233 | 编译，被 DlgSysOptionSetting.cpp:1117 调用 |
| DlgSearchToolCopyPos.h / .cpp | 73 / 323 | 编译，被 6 个 DlgSysKind*（目标/对象/虚拟对象/关联/检测/标定）调用 |
| DlgSearchToolModelLibrary.h | 324 | 只读头文件（.cpp 在别的分片） |

### 函数与声明（逐个）

> 起止行均指该类自己的 .cpp（类名去掉前缀 C 即文件名）；头文件内联函数与声明在表尾单独标出文件。“同 R”= 与 `CDlgBaseRoughSearchTool` 同名函数逻辑一致（RR/SP 由其复制而来）。共 346 个 .cpp 函数定义 + 全注释函数 + 头文件内联/结构体，全部列出。

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| `CDlgBaseRoughRectSearchTool::CDlgBaseRoughRectSearchTool` | 16–40 | 成员缺省：分数0.8/个数1/清晰度0.5/排序间距64/排序方式0/X,Y降序；训练组、搜索组展开，排序组折叠 |
| `CDlgBaseRoughRectSearchTool::~CDlgBaseRoughRectSearchTool` | 42–44 | 空 |
| `CDlgBaseRoughRectSearchTool::DoDataExchange` | 46–70 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateControlDisplayBase` | 103–111 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateTrainDataBase` | 113–121 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateSearchDataBase` | 123–131 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateSearchResultBase` | 133–141 | 同 R |
| `CDlgBaseRoughRectSearchTool::CheckDlgDataValidationBase` | 143–151 | 同 R |
| `CDlgBaseRoughRectSearchTool::SetSearchToolLevelBase` | 153–161 | 同 R |
| `CDlgBaseRoughRectSearchTool::RemoveImageBase` | 163–171 | 同 R |
| `CDlgBaseRoughRectSearchTool::ClearScreenBase` | 173–181 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateDlgItemBase` | 183–191 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateControlDisplay` | 193–271 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateTrainData` | 273–313 | 同 R，但不写第二标记点(m_bAux0ModelPointVisible 被注释) |
| `CDlgBaseRoughRectSearchTool::UpdateSearchData` | 315–364 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateSearchResult` | 366–369 | 同 R |
| `CDlgBaseRoughRectSearchTool::CheckDlgDataValidation` | 371–392 | 同 R |
| `CDlgBaseRoughRectSearchTool::SetSearchToolLevel` | 394–397 | 同 R |
| `CDlgBaseRoughRectSearchTool::RemoveImage` | 399–402 | 同 R |
| `CDlgBaseRoughRectSearchTool::ClearScreen` | 404–407 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateDlgItem` | 409–610 | 4 个 Tab：0粗定位/1矩形工具/2定位结果(RectInspect)/3检查工具(CombineRough)；子工具2=“无”(Empty) |
| `CDlgBaseRoughRectSearchTool::UpdateTrainControlDisplay` | 612–619 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateSearchControlDisplay` | 621–632 | 同 R |
| `CDlgBaseRoughRectSearchTool::UpdateSearchSortControlDisplay` | 634–648 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnInitDialog` | 650–749 | 同 R；Tab 4 页，下拉第3项硬编码“无”，额外建 Empty/Rect/RectInspect/CombineRough 子对话框 |
| `CDlgBaseRoughRectSearchTool::OnCbnSelchangeCmbSearchtoolType` | 751–777 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnTcnSelchangeTabBaseRoughTool` | 779–786 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedChkEnableMask` | 788–804 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnSetMaskImage` | 806–835 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedChkSecondMark` | 837–845 | 空（全注释） |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnSetCenter` | 847–930 | 同 R 但仅一个标记点，子工具只有 0/1 |
| `CDlgBaseRoughRectSearchTool::OnBnClickedChkEnableSharpness` | 932–937 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnFullImageSearch` | 939–973 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnCbnSelchangeComboCoordSortMethod` | 975–982 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnGetTrainImage` | 984–1057 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnTrain` | 1059–1178 | 同 R；default(“无”)分支 UpdateTrainData 后仍调 Train() |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnSearch` | 1180–1247 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnGrpTrainConfig` | 1249–1277 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnGrpSearchConfig` | 1279–1307 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnBnClickedBtnGrpCoordSortDisplay` | 1309–1337 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnSetfocusEdtAcceptScore` | 1339–1362 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnSetfocusEdtSearchNum` | 1364–1387 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnSetfocusEdtSharpness` | 1389–1412 | 同 R |
| `CDlgBaseRoughRectSearchTool::OnSetfocusEdtCoordSortGap` | 1414–1431 | 同 R |
| `CDlgBaseRoughSearchTool::CDlgBaseRoughSearchTool` | 17–41 | 成员缺省：分数0.8/个数1/清晰度0.5/排序间距64/排序方式0/X,Y降序；训练组、搜索组展开，排序组折叠 |
| `CDlgBaseRoughSearchTool::~CDlgBaseRoughSearchTool` | 43–45 | 空 |
| `CDlgBaseRoughSearchTool::DoDataExchange` | 47–72 | DDX 映射（见“粗定位三对话框参数表”） |
| `CDlgBaseRoughSearchTool::UpdateControlDisplayBase` | 105–110 | 组合扇出：自身+各子对话框 UpdateControlDisplay |
| `CDlgBaseRoughSearchTool::UpdateTrainDataBase` | 112–118 | 组合扇出 UpdateTrainData(bValidate) |
| `CDlgBaseRoughSearchTool::UpdateSearchDataBase` | 120–126 | 组合扇出 UpdateSearchData(bValidate) |
| `CDlgBaseRoughSearchTool::UpdateSearchResultBase` | 128–134 | 组合扇出 UpdateSearchResult |
| `CDlgBaseRoughSearchTool::CheckDlgDataValidationBase` | 136–142 | 组合扇出 CheckDlgDataValidation |
| `CDlgBaseRoughSearchTool::SetSearchToolLevelBase` | 144–150 | 组合扇出 SetSearchToolLevel（自身为空，实际由子对话框处理） |
| `CDlgBaseRoughSearchTool::RemoveImageBase` | 152–158 | 组合扇出 RemoveImage |
| `CDlgBaseRoughSearchTool::ClearScreenBase` | 160–166 | 组合扇出 ClearScreen |
| `CDlgBaseRoughSearchTool::UpdateDlgItemBase` | 168–174 | 组合扇出 UpdateDlgItem |
| `CDlgBaseRoughSearchTool::UpdateControlDisplay` | 176–254 | 连续采集中禁用 获取/训练/提取标记点/全图 按钮；有训练图才可勾掩膜；彩色图才显示 灰/R/G/B 通道单选 |
| `CDlgBaseRoughSearchTool::UpdateTrainData` | 256–296 | true: 界面→TrainData(通道/掩膜/子工具索引)+GuiParam，UpdateGuiDisplay，TrainDataUpdated=1、SearchDataUpdated=0；false: 参数→界面 |
| `CDlgBaseRoughSearchTool::UpdateSearchData` | 298–347 | true: 界面→SearchData(分数/个数/清晰度/坐标排序)，SearchDataUpdated=1；false: 反向 |
| `CDlgBaseRoughSearchTool::UpdateSearchResult` | 349–352 | 空 |
| `CDlgBaseRoughSearchTool::CheckDlgDataValidation` | 354–375 | 越界复位：分数∉[0,1]→0.8；个数<1→1；清晰度∉[0,1]→0.5；间距<0→64 |
| `CDlgBaseRoughSearchTool::SetSearchToolLevel` | 377–380 | 空 |
| `CDlgBaseRoughSearchTool::RemoveImage` | 382–385 | 空 |
| `CDlgBaseRoughSearchTool::ClearScreen` | 387–390 | 空 |
| `CDlgBaseRoughSearchTool::UpdateDlgItem` | 392–484 | 按 Tab 页/子工具类型切子对话框显隐、写 m_nBaseSearchToolIndex；输入图有效则自动“获取训练图像” |
| `CDlgBaseRoughSearchTool::UpdateTrainControlDisplay` | 486–493 | 训练组控件显隐 |
| `CDlgBaseRoughSearchTool::UpdateSearchControlDisplay` | 495–506 | 搜索组控件显隐 |
| `CDlgBaseRoughSearchTool::UpdateSearchSortControlDisplay` | 508–522 | 坐标排序组控件显隐 |
| `CDlgBaseRoughSearchTool::OnInitDialog` | 524–602 | 加载语言资源、建 Tab 页、子工具下拉、排序方式下拉，在 Tab 内创建子对话框 |
| `CDlgBaseRoughSearchTool::OnCbnSelchangeCmbSearchtoolType` | 604–630 | 换子工具：清快速/区域子窗图像，索引置0、SetTrainState(false)，重排界面 |
| `CDlgBaseRoughSearchTool::OnTcnSelchangeTabBaseRoughTool` | 632–639 | 切 Tab → UpdateDlgItem |
| `CDlgBaseRoughSearchTool::OnBnClickedChkEnableMask` | 641–657 | 同步“设置掩膜”按钮使能并 UpdateTrainData(true) |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnSetMaskImage` | 659–688 | GetProcessImage 出灰度参考图→CDlgMaskEdit 模态编辑→SetMaskImage |
| `CDlgBaseRoughSearchTool::OnBnClickedChkSecondMark` | 690–700 | 输入图有效则重新获取训练图（使第二标记点生效） |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnSetCenter` | 702–810 | 提取标记点：ROI 外接框裁模板、点转 ROI 相对坐标→CDlgPatternCenterSet→写回 m_ModelPoint 并重训 |
| `CDlgBaseRoughSearchTool::OnBnClickedChkEnableSharpness` | 812–817 | 仅切换清晰度编辑框使能（未先 UpdateData，读到旧值） |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnFullImageSearch` | 819–853 | SearchRect=(0,0,W,H) 整幅训练图；若已训练则 Train() 重训并报状态 |
| `CDlgBaseRoughSearchTool::OnCbnSelchangeComboCoordSortMethod` | 855–862 | 记录排序方式索引 |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnGetTrainImage` | 864–940 | 校验工具类型→推全部训练参数→m_imageTrain=m_imageInput→显示训练图 |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnTrain` | 942–1082 | SetTrainImage→按子工具(0快速/1区域/2固定点)推参数→Train()→模板图显示/错误信息 |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnSearch` | 1084–1152 | 推搜索参数→计时 Search(m_imageInput)→结果图+“T:%.1fms” |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnGrpTrainConfig` | 1154–1182 | “>>/<<”折叠训练组（矩形 Tab 下无效） |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnGrpSearchConfig` | 1184–1212 | “>>/<<”折叠搜索组 |
| `CDlgBaseRoughSearchTool::OnBnClickedBtnGrpCoordSortDisplay` | 1214–1242 | “>>/<<”折叠坐标排序组 |
| `CDlgBaseRoughSearchTool::OnSetfocusEdtAcceptScore` | 1244–1267 | 软键盘（数字+小数点）输入分数 |
| `CDlgBaseRoughSearchTool::OnSetfocusEdtSearchNum` | 1269–1292 | 软键盘（整数）输入个数 |
| `CDlgBaseRoughSearchTool::OnSetfocusEdtSharpness` | 1294–1317 | 软键盘输入清晰度并写操作日志(级别6) |
| `CDlgBaseRoughSearchTool::OnSetfocusEdtCoordSortGap` | 1319–1336 | 软键盘（带符号）输入排序间距 |
| `CDlgBaseRoughSpeciPickSearchTool::CDlgBaseRoughSpeciPickSearchTool` | 15–41 | 成员缺省：分数0.8/个数1/清晰度0.5/排序间距64/排序方式0/X,Y降序；训练组、搜索组展开，排序组折叠 |
| `CDlgBaseRoughSpeciPickSearchTool::~CDlgBaseRoughSpeciPickSearchTool` | 43–45 | 空 |
| `CDlgBaseRoughSpeciPickSearchTool::DoDataExchange` | 47–74 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateControlDisplayBase` | 106–114 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateTrainDataBase` | 116–124 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchDataBase` | 126–133 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchResultBase` | 135–143 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::CheckDlgDataValidationBase` | 145–153 | 组合扇出（不含 CombineRough） |
| `CDlgBaseRoughSpeciPickSearchTool::SetSearchToolLevelBase` | 155–163 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::RemoveImageBase` | 165–173 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::ClearScreenBase` | 175–182 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateDlgItemBase` | 184–191 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateControlDisplay` | 193–271 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateTrainData` | 273–329 | 同 R，另写 m_bDoublePick、ShieldHand1/2 = 勾选 && 双头拾取 |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchData` | 331–380 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchResult` | 382–385 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::CheckDlgDataValidation` | 387–408 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::SetSearchToolLevel` | 410–413 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::RemoveImage` | 415–418 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::ClearScreen` | 420–423 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateDlgItem` | 425–617 | 3 个 Tab（case 3 不可达）；子工具 0/1 显示双拾取组 |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateTrainControlDisplay` | 619–626 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchControlDisplay` | 628–642 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchDoublePickControlDisplay` | 644–649 | 双头拾取/夹爪屏蔽 3 个勾选框显隐 |
| `CDlgBaseRoughSpeciPickSearchTool::UpdateSearchSortControlDisplay` | 651–665 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnInitDialog` | 668–768 | 误用 RR 的语言资源键；3 Tab；下拉只有快速/区域；滚动条 nPage=20,nMax=40 |
| `CDlgBaseRoughSpeciPickSearchTool::OnCbnSelchangeCmbSearchtoolType` | 770–796 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnTcnSelchangeTabBaseRoughTool` | 798–805 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedChkEnableMask` | 807–823 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnSetMaskImage` | 825–854 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedChkSecondMark` | 856–864 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnSetCenter` | 866–949 | 同 RR，仅一个标记点 |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedChkEnableSharpness` | 951–956 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnFullImageSearch` | 958–992 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnCbnSelchangeComboCoordSortMethod` | 994–1001 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnGetTrainImage` | 1003–1076 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnTrain` | 1078–1197 | 同 RR |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnSearch` | 1199–1266 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnGrpTrainConfig` | 1268–1296 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnGrpSearchConfig` | 1298–1326 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedBtnGrpCoordSortDisplay` | 1328–1356 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnSetfocusEdtAcceptScore` | 1358–1381 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnSetfocusEdtSearchNum` | 1383–1406 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnSetfocusEdtSharpness` | 1408–1431 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnSetfocusEdtCoordSortGap` | 1433–1450 | 同 R |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedChkDoublePick` | 1452–1464 | 翻转双头拾取标志、联动夹爪勾选使能，再获取训练图 |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedChkDoubleShieldHand1` | 1467–1476 | 翻转夹爪1屏蔽标志并获取训练图 |
| `CDlgBaseRoughSpeciPickSearchTool::OnBnClickedChkDoubleShieldHand2` | 1479–1487 | 翻转夹爪2屏蔽标志并获取训练图 |
| `CDlgBaseRoughSpeciPickSearchTool::OnVScroll` | 1490–1549 | 对话框竖向滚动条（每行3px，翻页5行） |
| `CDlgMaskEdit::CDlgMaskEdit` | 19–27 | 缺省语言简中 |
| `CDlgMaskEdit::UpdateDialogLanguage` | 30–89 | 按 LANGID 读 exe 目录 Language\ENG/CHT/CHS.xml，键 IDD_DLG_MASK_EDIT 改控件文字 |
| `CDlgMaskEdit::DoDataExchange` | 91–98 | 绑定 应用/取消 按钮 |
| `CDlgMaskEdit::OnInitDialog` | 109–142 | 在 IDC_STC_MASK_EDIT 位置创建 scGuiMaskEdit，设按钮文字 |
| `CDlgMaskEdit::SetSysInfoStringsRef` | 144–147 | 注入字符串表 |
| `CDlgMaskEdit::OnCancel` | 150–157 | 写日志“[取消]退出” |
| `CDlgMaskEdit::OnOK` | 160–167 | 写日志“[保存]退出” |
| `CDlgPatternPosPosDistanceTool::CDlgPatternPosPosDistanceTool` | 24–77 | 【死代码】缺省：3 套区域工具参数(±5°、0.6/0.8、精度1速度3)、像素当量1、距离上限1=5 |
| `CDlgPatternPosPosDistanceTool::~CDlgPatternPosPosDistanceTool` | 79–81 | 【死代码】空 |
| `CDlgPatternPosPosDistanceTool::DoDataExchange` | 83–137 | 【死代码】DDX：3 套工具参数+像素当量+3 组距离上下限 |
| `CDlgPatternPosPosDistanceTool::OnInitDialog` | 196–311 | 【死代码】3 个模板预览窗、3 套精度/速度下拉 |
| `CDlgPatternPosPosDistanceTool::UpdateControlDisplay` | 314–370 | 【死代码】按 IsPosCameraGrabbing 禁用按钮，掩膜使能 |
| `CDlgPatternPosPosDistanceTool::UpdateTrainData` | 373–470 | 【死代码】3 套 Accuracy/CoarseScale/掩膜/角度 ⇄ TrainData |
| `CDlgPatternPosPosDistanceTool::UpdateSearchData` | 473–582 | 【死代码】3 套搜索阈值+距离测量参数 ⇄ SearchData |
| `CDlgPatternPosPosDistanceTool::UpdateDialogLanguage` | 584–639 | 【死代码】VSConfig\Language\*.xml |
| `CDlgPatternPosPosDistanceTool::CheckDlgDataValidation` | 643–699 | 【死代码】工具1/2 阈值、角度复位（不校验主工具） |
| `CDlgPatternPosPosDistanceTool::OnCbnSelchangeComboPrecision1` | 702–706 | 【死代码】记录精度/速度索引 |
| `CDlgPatternPosPosDistanceTool::OnCbnSelchangeComboSpeed1` | 709–713 | 【死代码】记录精度/速度索引 |
| `CDlgPatternPosPosDistanceTool::OnCbnSelchangeComboPrecision2` | 716–720 | 【死代码】记录精度/速度索引 |
| `CDlgPatternPosPosDistanceTool::OnCbnSelchangeComboSpeed2` | 723–727 | 【死代码】记录精度/速度索引 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnGetImg` | 730–765 | 【死代码】输入图→训练图 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnTrain` | 768–822 | 【死代码】设 3 张掩膜→Train→3 个模板图 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnSetMark1` | 825–863 | 【死代码】提取对应工具标记点并重训 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnSetMark2` | 866–904 | 【死代码】提取对应工具标记点并重训 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnTool1Searchall` | 907–935 | 【死代码】对应 SearchRect 置整图并重训 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnTool2Searchall` | 938–966 | 【死代码】对应 SearchRect 置整图并重训 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnSetMask1` | 969–993 | 【死代码】CDlgMaskEdit 编辑对应掩膜（只存本地） |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnSetMask2` | 996–1020 | 【死代码】CDlgMaskEdit 编辑对应掩膜（只存本地） |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckEnableMask1` | 1023–1036 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckEnablemask2` | 1039–1052 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtAngleLow1` | 1056–1071 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtAngleHigh1` | 1073–1088 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtSearchNum1` | 1090–1106 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtAcceptThre1` | 1108–1123 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtConfusionThre1` | 1125–1140 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtAngleLow2` | 1143–1158 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtAngleHigh2` | 1160–1175 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtSearchNum2` | 1177–1193 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtAcceptThre2` | 1195–1210 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnSetfocusEdtConfusionThre2` | 1212–1227 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::PreTranslateMessage` | 1230–1237 | 【死代码】吞按键 |
| `CDlgPatternPosPosDistanceTool::UpdateSearchResult` | 1239–1248 | 【死代码】读 m_resultPosPosDistanceTool.m_dDistanceMM0..2 显示 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckFirstSerchToolConstPoint` | 1250–1254 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckSecondSerchToolConstPoint` | 1257–1261 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckDistanceMax1` | 1264–1268 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckDistanceMin1` | 1271–1275 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtPixelRatio` | 1278–1295 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtDistanceMax1` | 1298–1315 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtDistanceMin1` | 1318–1335 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckDistanceMax2` | 1338–1342 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckDistanceMin3` | 1345–1349 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckDistanceMax3` | 1352–1356 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckDistanceMin4` | 1359–1363 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtDistanceMax2` | 1366–1383 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtDistanceMin3` | 1386–1403 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtDistanceMax3` | 1406–1423 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEdtDistanceMin4` | 1426–1444 | 【死代码】软键盘输入后 UpdateSearchData(TRUE) |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckEnablePosposDist` | 1447–1451 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnSetMask` | 1454–1478 | 【死代码】CDlgMaskEdit 编辑对应掩膜（只存本地） |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckEnableMask` | 1481–1494 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnSetCenter` | 1497–1536 | 【死代码】提取对应工具标记点并重训 |
| `CDlgPatternPosPosDistanceTool::OnCbnSelchangeComboPrecision` | 1539–1543 | 【死代码】记录精度/速度索引 |
| `CDlgPatternPosPosDistanceTool::OnCbnSelchangeComboSpeed` | 1546–1551 | 【死代码】记录精度/速度索引 |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEditLow` | 1554–1570 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnEnSetfocusEditHigh` | 1573–1589 | 【死代码】软键盘输入 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedCheckEnableFirstCoarsePattern` | 1593–1597 | 【死代码】勾选→UpdateSearchData(TRUE) 或掩膜按钮使能 |
| `CDlgPatternPosPosDistanceTool::OnBnClickedBtnFullImageSearch` | 1600–1629 | 【死代码】对应 SearchRect 置整图并重训 |
| `CDlgPatternSearchTool::CDlgPatternSearchTool` | 24–47 | 缺省：个数1/相似度1 0.6/相似度2 0.8/分数0.8/角度±5/精度1/速度3/周期1/清晰度0.5 |
| `CDlgPatternSearchTool::DoDataExchange` | 50–72 | DDX（见区域定位参数表） |
| `CDlgPatternSearchTool::UpdateControlDisplay` | 99–194 | 采集中禁用按钮；掩膜使能；区域工具且彩色图才显示通道 |
| `CDlgPatternSearchTool::UpdateRadioButtonDisplay` | 196–245 | 仅刷新通道单选显隐（无工具类型判断） |
| `CDlgPatternSearchTool::UpdateTrainData` | 247–295 | 通道、Accuracy=1<<idx、CoarseScale=idx+1、掩膜、角度上下限、周期数 ⇄ TrainData |
| `CDlgPatternSearchTool::UpdateSearchData` | 297–336 | 个数/相似度1/相似度2/分数/清晰度 ⇄ SearchData |
| `CDlgPatternSearchTool::SetSearchToolLevel` | 338–347 | 等级0/1/2→速度下拉 3/4/5（2/4/8倍速） |
| `CDlgPatternSearchTool::UpdateDialogLanguage` | 349–407 | LoadWindowRes(IDD_DLG_PATTERNSEARCH_TOOL)，旧 XML 逻辑注释 |
| `CDlgPatternSearchTool::CheckDlgDataValidation` | 409–448 | 个数/相似度/清晰度/角度/周期[1,8] 越界复位 |
| `CDlgPatternSearchTool::OnBtnGetTrainImage` | 450–479 | 校验→训练图=输入图→显示训练图 |
| `CDlgPatternSearchTool::OnBtnTrain` | 481–525 | 校验→推训练参数→SetTrainImage→Train→模板图 |
| `CDlgPatternSearchTool::OnBtnSetMaskImage` | 527–574 | 处理图→CDlgMaskEdit→SetMaskImage |
| `CDlgPatternSearchTool::OnChkEnableMask` | 577–600 | 日志+按钮使能+UpdateTrainData(true) |
| `CDlgPatternSearchTool::OnInitDialog` | 602–662 | 模板预览窗、精度/速度下拉 |
| `CDlgPatternSearchTool::OnSelchangeComboAccuracyMode` | 665–676 | 记录精度并写变更日志 |
| `CDlgPatternSearchTool::OnSelchangeComboSpeedMode` | 678–689 | 记录速度并写变更日志 |
| `CDlgPatternSearchTool::OnBtnSetCenter` | 691–815 | 函数体全注释：按钮无动作 |
| `CDlgPatternSearchTool::OnSetfocusEdtAngleLow` | 817–838 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnSetfocusEdtAngleHigh` | 840–861 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnSetfocusEdtSearchNum` | 863–885 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnSetfocusEdtAcceptThre` | 887–908 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnSetfocusEdtConfusionThre` | 911–932 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnBtnFullImageSearch` | 934–964 | SearchRect=整图，已训练则重训 |
| `CDlgPatternSearchTool::PreTranslateMessage` | 966–974 | 吞 Alt+F4/Esc/Enter |
| `CDlgPatternSearchTool::OnBnClickedChkEnableSharpness` | 977–986 | UpdateData+日志+编辑框使能 |
| `CDlgPatternSearchTool::OnEnSetfocusEdtSharpnessThre` | 989–1011 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnEnSetfocusEdtAcceptScore` | 1014–1036 | 软键盘+日志 |
| `CDlgPatternSearchTool::OnEnSetfocusEdtCycleNumber` | 1039–1061 | 软键盘+日志 |
| `CDlgQuickSearchTool::CDlgQuickSearchTool` | 23–47 | 缺省：Grau2/Noise10/TotalMag500/Length20/相似度0.6/角度±5/缩放1~1/清晰度0.5 |
| `CDlgQuickSearchTool::DoDataExchange` | 50–76 | DDX（见几何定位参数表）+3 个滑条 |
| `CDlgQuickSearchTool::OnGuiDisplayDblClk` | 111–125 | 双击模板预览窗：显示 3 个滑条并开启“实时重训”(m_bifRefresh) |
| `CDlgQuickSearchTool::UpdateControlDisplay` | 127–222 | 同区域工具（判 eQuickSearchTool） |
| `CDlgQuickSearchTool::UpdateRadioButtonDisplay` | 224–273 | 通道单选显隐 |
| `CDlgQuickSearchTool::UpdateTrainData` | 275–327 | 通道/Grau/Noise/TotalMag/掩膜/Length + GuiParam.m_bFeaturelet_Da ⇄ TrainData，同步滑条 |
| `CDlgQuickSearchTool::UpdateSearchData` | 329–372 | 个数/相似度/角度/缩放/清晰度 ⇄ SearchData |
| `CDlgQuickSearchTool::SetSearchToolLevel` | 374–396 | 等级0/1/2→Grau 2/4/8 |
| `CDlgQuickSearchTool::UpdateDialogLanguage` | 398–456 | LoadWindowRes(IDD_DLG_QUICKSEARCH_TOOL) |
| `CDlgQuickSearchTool::CheckDlgDataValidation` | 458–515 | Grau[1,19]、Noise[1,255]、TotalMag≥0、缩放[0.8,1.2] 等复位 |
| `CDlgQuickSearchTool::OnBtnGetTrainImage` | 517–552 | 校验→m_bFeaturelet_Da=FALSE→推参数→训练图=输入图 |
| `CDlgQuickSearchTool::OnBtnTrain` | 554–601 | 校验→m_bFeaturelet_Da=TRUE→推参数→Train→模板图 |
| `CDlgQuickSearchTool::OnBtnSetMaskImage` | 603–651 | 处理图→CDlgMaskEdit→SetMaskImage |
| `CDlgQuickSearchTool::OnChkEnableMask` | 653–695 | 变化才写日志；按钮使能；UpdateTrainData(true) |
| `CDlgQuickSearchTool::OnInitDialog` | 697–765 | 滑条范围 Grau1~8/Noise1~255/Length0~200；预览窗注册双击消息 |
| `CDlgQuickSearchTool::OnBtnSetCenter` | 767–890 | 函数体全注释：按钮无动作 |
| `CDlgQuickSearchTool::OnSetfocusEdtGrau` | 892–915 | 软键盘+日志“修改[速度]” |
| `CDlgQuickSearchTool::OnKillfocusEdtGrau` | 917–921 | 仅 TRACE |
| `CDlgQuickSearchTool::OnSetfocusEdtNoisethre` | 923–944 | 软键盘+日志“修改[对比度]” |
| `CDlgQuickSearchTool::OnSetfocusEdtTotalMag` | 946–967 | 软键盘+日志“修改[边缘强度]” |
| `CDlgQuickSearchTool::OnSetfocusEdtSearchNum` | 969–991 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnSetfocusEdtAcceptThre` | 993–1014 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnSetfocusEdtAngleLow` | 1016–1037 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnSetfocusEdtAngleHigh` | 1039–1060 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnSetfocusEdtSizeLow` | 1064–1085 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnSetfocusEdtSizeHigh` | 1087–1108 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnBtnFullImageSearch` | 1110–1140 | SearchRect=整图，已训练则重训 |
| `CDlgQuickSearchTool::PreTranslateMessage` | 1142–1150 | 吞 Alt+F4/Esc/Enter |
| `CDlgQuickSearchTool::WindowProc` | 1152–1170 | 焦点消息 TRACE |
| `CDlgQuickSearchTool::OnBnClickedChkEnableSharpness` | 1172–1189 | 变化写日志；编辑框使能 |
| `CDlgQuickSearchTool::OnEnSetfocusEdtSharpnessThre` | 1191–1213 | 软键盘+日志 |
| `CDlgQuickSearchTool::OnHScroll` | 1215–1254 | 拖滑条即改 Grau/Noise/Length 并立刻 OnBtnTrain() |
| `CDlgQuickSearchTool::OnEnChangeEdtGrau` | 1256–1281 | 编辑框→滑条(钳到1~8)，实时模式下重训 |
| `CDlgQuickSearchTool::OnEnChangeEdtNoisethre` | 1283–1308 | 编辑框→滑条(1~255)，实时模式下重训 |
| `CDlgQuickSearchTool::OnEnSetfocusEdtLengthThre` | 1310–1334 | 软键盘+日志“修改[轮廓长度]” |
| `CDlgQuickSearchTool::OnEnKillfocusEdtLengthThre` | 1336–1339 | 空 |
| `CDlgQuickSearchTool::OnEnChangeEdtLengthThre` | 1341–1367 | 编辑框→滑条(0~200)，实时模式下重训 |
| `CDlgSearch::CDlgSearch` | 21–88 | 初值(模式=标定模板、标题“定位模板设置”)、工作目录、new 全部工具子对话框 |
| `CDlgSearch::~CDlgSearch` | 90–198 | delete 全部子对话框 + DestoryItems |
| `CDlgSearch::InitDlgItem` | 200–322 | 按工具使能表填工具下拉、显示类型下拉、主显示窗、4 段状态栏、相机按钮使能、预览模式 |
| `CDlgSearch::OnGuiDisplayMouseMove` | 324–363 | 状态栏第4段显示 (x,y) 与 RGB |
| `CDlgSearch::OnGuiDisplayDblClk` | 365–375 | 双击主图：显出 加载多/向后搜/向前搜 隐藏按钮 |
| `CDlgSearch::UpdateStatusBar` | 377–403 | 两个重载：图标+两段文字 |
| `CDlgSearch::UpdateGuiDisplay` | 405–450 | 显示类型 0输入/1训练/2结果 切图与 GUI 叠加 |
| `CDlgSearch::UpdateSearchToolDisplay` | 452–523 | 编辑已有工具：选中对应类型、拷贝构造工具、参数→界面、输入图=训练图 |
| `CDlgSearch::UpdateStatusBar` | 525–530 | 两个重载：图标+两段文字 |
| `CDlgSearch::SetSysInfoStringsRef` | 532–539 | 注入字符串表并取语言 |
| `CDlgSearch::GetSearchTool` | 541–544 | 返回编辑结果工具指针 |
| `CDlgSearch::SetVisionASMRef` | 546–621 | 登记 DlgSearch 窗口/显示到对位对象，记采集状态，启用产品曝光时读环境曝光/增益/Gamma |
| `CDlgSearch::UpdateDialogLanguage` | 623–626 | LoadWindowRes(IDD_DLG_SEARCH) |
| `CDlgSearch::DestoryItems` | 628–670 | 释放状态栏/参数对象/工具/图标 |
| `CDlgSearch::DestroyWindow` | 673–719 | 注销 DlgSearch 钩子；启用产品曝光时恢复环境曝光/增益/Gamma |
| `CDlgSearch::DoDataExchange` | 721–735 | DDX 按钮/下拉/Tab/显示类型 |
| `CDlgSearch::WindowProc` | 762–824 | 相机图像刷新消息、相机插拔消息 |
| `CDlgSearch::OnInitDialog` | 826–858 | 产品曝光按钮显隐、初始化、加载工具、写“进入[...]”日志 |
| `CDlgSearch::OnSelchangeCmbDisplayType` | 860–871 | 切显示类型并写日志 |
| `CDlgSearch::OnBtnLoadImage` | 873–913 | 读 bmp/jpg/png 到输入图，清训练/结果图 |
| `CDlgSearch::OnBtnGrabImage` | 917–1056 | 连续采集开关：切产品/环境曝光、1s 定时关自适应、锁按钮；停采时冻结并取最后帧 |
| `CDlgSearch::OnSelchangeCmbSearchToolType` | 1058–1114 | 换工具类型：销毁子窗、新建子窗与“新工具” |
| `CDlgSearch::OnOK` | 1116–1276 | 按工具类型校验+推搜索参数→必须搜索成功(检测类除外)→内存告警拦截→OK |
| `CDlgSearch::OnCancel` | 1278–1316 | 有改动则问 是/否/取消；预览模式直接关 |
| `CDlgSearch::OnClose` | 1318–1328 | 写关闭日志 |
| `CDlgSearch::OnBnClickedBtnLoadImage2` | 1331–1419 | 加载一张并枚举同目录 bmp/jpg/png 成测试序列 |
| `CDlgSearch::OnBnClickedBtnGrabSearchImage` | 1422–1567 | “采集并定位”开关：10ms 定时器循环取当前帧搜索 |
| `CDlgSearch::OnTimer` | 1570–1609 | 定时器1：采集中取帧+OnBtnSearchExe；定时器2：关自适应窗口 |
| `CDlgSearch::GetProductSearchShutterInfoShutter` | 1612–1622 | 产品曝光<0.001 则返回环境值 |
| `CDlgSearch::GetProductSearchShutterInfoEnable` | 1624–1627 | 返回曝光/增益/Gamma 启用标志 |
| `CDlgSearch::SetProductSearchShutterInfo` | 1629–1659 | 注入产品曝光，过小值回落到环境值 |
| `CDlgSearch::OnBnClickedBtnProductShutterSetting` | 1662–1709 | CDlgProductShutter：确定则采纳，取消则把相机参数恢复为进入前 |
| `CDlgSearch::DestroyAllDlg` | 1711–1819 | 销毁当前所有工具子对话框（清预览图） |
| `CDlgSearch::UpdateSearchToolParam` | 1821–2515 | 编辑已有工具：拷贝构造+Restore*Param+参数对象+训练图/模板图/掩膜回填各子对话框 |
| `CDlgSearch::CreateToolDlg` | 2517–2653 | 按工具名在 Tab 区创建对应子对话框 |
| `CDlgSearch::UpdateToolDlgControlDisplay` | 2655–2740 | 记相机采集状态日志，刷新子对话框控件 |
| `CDlgSearch::InitSearchTooParam` | 2742–3132 | 新建工具：new 默认工具，界面缺省参数推入(含搜索等级) |
| `CDlgSearch::UpdateDlgSearchToolData` | 3134–3241 | 按工具名做 校验+UpdateData+UpdateSearchData(true) |
| `CDlgSearch::OnGuiDisplayDrapStop` | 3243–3361 | GUI 拖拽结束：分支全注释，恒返回0 |
| `CDlgSearch::OnBtnSearchExe` | 3363–3505 | 单次搜索：推参数→Search（角工具双参）→结果+“X/Y/D/S/T” |
| `CDlgSearch::OnBnClickedBtnSearchExe2` | 3508–3698 | 测试序列向后（下一张）搜索 |
| `CDlgSearch::OnBnClickedBtnSearchExe3` | 3701–3890 | 测试序列向前（上一张）搜索 |
| `CDlgSearchFailWarning::CDlgSearchFailWarning` | 13–17 | 空壳对话框（无引用） |
| `CDlgSearchFailWarning::~CDlgSearchFailWarning` | 19–21 | 空 |
| `CDlgSearchFailWarning::DoDataExchange` | 23–26 | 空 |
| `CDlgSearchGrapchSetting::CDlgSearchGrapchSetting` | 14–18 | m_nPrevIndex=0（子窗指针未初始化） |
| `CDlgSearchGrapchSetting::~CDlgSearchGrapchSetting` | 20–24 | 空（delete 注释） |
| `CDlgSearchGrapchSetting::DoDataExchange` | 26–30 | 绑 Tab |
| `CDlgSearchGrapchSetting::OnInitDialog` | 43–60 | 两页：目标十字/对象十字 |
| `CDlgSearchGrapchSetting::InitDlgItem` | 62–94 | 创建两个 CDlgCrossSetting 子页并注入十字参数 |
| `CDlgSearchGrapchSetting::UpdataDlgdata` | 97–100 | 空 |
| `CDlgSearchGrapchSetting::UpdateDialogLanguage` | 102–105 | LoadWindowRes |
| `CDlgSearchGrapchSetting::OnTcnSelchangeTab1` | 107–132 | 切页+日志 |
| `CDlgSearchGrapchSetting::OnBnClickedOk` | 135–149 | 两子页 UpdateDlgdata(TRUE)→回写 m_TarCross/m_ObjCross |
| `CDlgSearchGrapchSetting::OnBnClickedButton5` | 152–190 | 恢复默认：目标红/3000/0°，对象绿/100/45° |
| `CDlgSearchGrapchSetting::PreTranslateMessage` | 193–199 | 吞 Esc/Enter |
| `CDlgSearchGrapchSetting::DestroyWindow` | 202–220 | delete 两子页 |
| `CDlgSearchGrapchSetting::OnCancel` | 223–233 | 日志“[不保存]退出” |
| `CDlgSearchToolCopyPos::CDlgSearchToolCopyPos` | 13–24 | m_nPosNum=MAXPOSNUM(10)，m_vbCopyPos 全 FALSE |
| `CDlgSearchToolCopyPos::~CDlgSearchToolCopyPos` | 26–28 | 空 |
| `CDlgSearchToolCopyPos::DoDataExchange` | 30–46 | 10 个位置勾选、候选下拉、模板类型下拉 |
| `CDlgSearchToolCopyPos::OnInitDialog` | 70–143 | 按位置数显隐勾选；候选 基准/候选1~4；模板类型 6 种；标定/虚拟对象类型隐藏候选 |
| `CDlgSearchToolCopyPos::OnBnClickedOk` | 146–170 | 读勾选→m_vbCopyPos，读候选→m_nCandidateIndex |
| `CDlgSearchToolCopyPos::UpdateDialogLanguage` | 172–175 | LoadWindowRes |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos1` | 177–184 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos2` | 187–194 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos3` | 197–204 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos4` | 207–214 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos5` | 217–224 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos6` | 227–234 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos7` | 237–244 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos8` | 247–254 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos9` | 256–263 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCheckPos10` | 265–272 | 勾选日志 |
| `CDlgSearchToolCopyPos::OnBnClickedCancel` | 275–282 | 日志“[取消]退出，未复制” |
| `CDlgSearchToolCopyPos::OnCbnSelchangeComboCandidateIndex` | 285–304 | 记录目标候选并写日志 |
| `CDlgSearchToolCopyPos::OnCbnSelchangeComboModelType` | 307–323 | 目标模板类型变化→候选下拉显隐 |
| `CDlgBaseRoughSecondSearchTool::CDlgBaseRoughSecondSearchTool` | DlgBaseRoughSecondSearchTool.cpp:16–21 | 【全注释】清空子工具向量 |
| `CDlgBaseRoughSecondSearchTool::~CDlgBaseRoughSecondSearchTool` | DlgBaseRoughSecondSearchTool.cpp:23–26 | 【全注释】空 |
| `CDlgBaseRoughSecondSearchTool::DoDataExchange` | DlgBaseRoughSecondSearchTool.cpp:28–32 | 【全注释】绑 Tab |
| `CDlgBaseRoughSecondSearchTool::InitialDlgInfo` | DlgBaseRoughSecondSearchTool.cpp:43–62 | 【全注释】两页“第一/第二粗定位工具”，各建一个 CDlgBaseSecondSearchTool |
| `CDlgBaseRoughSecondSearchTool::UpdateDlgItem` | DlgBaseRoughSecondSearchTool.cpp:64–82 | 【全注释】只显示当前页子窗 |
| `CDlgBaseRoughSecondSearchTool::OnInitDialog` | DlgBaseRoughSecondSearchTool.cpp:84–95 | 【全注释】InitialDlgInfo+UpdateDlgItem |
| `CDlgBaseRoughSecondSearchTool::OnTcnSelchangeTabBaseRoughTool` | DlgBaseRoughSecondSearchTool.cpp:98–104 | 【全注释】切页 |
| `CDlgBaseSecondSearchTool::CDlgBaseSecondSearchTool` | DlgBaseSecondSearchTool.cpp:9–34 | 【全注释】同 CDlgBaseRoughSearchTool 缺省值 |
| `CDlgBaseSecondSearchTool::UpdateControlDisplayBase` | DlgBaseSecondSearchTool.cpp:36–41 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::UpdateTrainDataBase` | DlgBaseSecondSearchTool.cpp:43–49 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::UpdateSearchDataBase` | DlgBaseSecondSearchTool.cpp:51–57 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::UpdateSearchResultBase` | DlgBaseSecondSearchTool.cpp:59–65 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::CheckDlgDataValidationBase` | DlgBaseSecondSearchTool.cpp:67–73 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::SetSearchToolLevelBase` | DlgBaseSecondSearchTool.cpp:75–81 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::RemoveImageBase` | DlgBaseSecondSearchTool.cpp:83–89 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::ClearScreenBase` | DlgBaseSecondSearchTool.cpp:91–97 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::UpdateDlgItemBase` | DlgBaseSecondSearchTool.cpp:99–105 | 【全注释】组合扇出 |
| `CDlgBaseSecondSearchTool::UpdateControlDisplay` | DlgBaseSecondSearchTool.cpp:107–185 | 【全注释】同 R 版，父指针换成 m_pDlgSearch |
| `CDlgBaseSecondSearchTool::UpdateTrainData` | DlgBaseSecondSearchTool.cpp:187–227 | 【全注释】同 R 版 |
| `CDlgBaseSecondSearchTool::UpdateSearchData` | DlgBaseSecondSearchTool.cpp:229–278 | 【全注释】同 R 版 |
| `CDlgBaseSecondSearchTool::UpdateSearchResult` | DlgBaseSecondSearchTool.cpp:280–283 | 【全注释】空 |
| `CDlgBaseSecondSearchTool::CheckDlgDataValidation` | DlgBaseSecondSearchTool.cpp:285–306 | 【全注释】同 R 版 |
| `CDlgBaseSecondSearchTool::SetSearchToolLevel` | DlgBaseSecondSearchTool.cpp:308–311 | 【全注释】空 |
| `CDlgBaseSecondSearchTool::RemoveImage` | DlgBaseSecondSearchTool.cpp:313–316 | 【全注释】空 |
| `CDlgBaseSecondSearchTool::ClearScreen` | DlgBaseSecondSearchTool.cpp:318–321 | 【全注释】空 |
| `CDlgBaseSecondSearchTool::UpdateDlgItem` | DlgBaseSecondSearchTool.cpp:323–412 | 【全注释】同 R 版（不写 m_nBaseSearchToolIndex） |
| `CDlgBaseSecondSearchTool::UpdateTrainControlDisplay` | DlgBaseSecondSearchTool.cpp:414–421 | 【全注释】 |
| `CDlgBaseSecondSearchTool::UpdateSearchControlDisplay` | DlgBaseSecondSearchTool.cpp:423–434 | 【全注释】 |
| `CDlgBaseSecondSearchTool::UpdateSearchSortControlDisplay` | DlgBaseSecondSearchTool.cpp:436–450 | 【全注释】 |
| `CDlgBaseSecondSearchTool::SetSecondSearchParentDlg（头内联）` | DlgBaseSecondSearchTool.h:38–48 | 【全注释】设父对话框并取其 CDlgSearch |
| `CDlgSearch::SetIsPreviewTool（头内联）` | DlgSearch.h:196 | 预览模式标志（模板库预览时置 true） |
| `CDlgSearch::EnableSysKeyboard（头内联）` | DlgSearch.h:206 | 软键盘开关 |
| `CDlgSearchToolCopyPos::EnableSysKeyboard（头内联）` | DlgSearchToolCopyPos.h:31 | 软键盘开关 |
| `CDlgSearchToolCopyPos::SetSysInfoStringsRef（头内联）` | DlgSearchToolCopyPos.h:32 | 字符串表 |
| `CDlgSearchToolModelLibrary::SetSysInfoStringsRef（头内联）` | DlgSearchToolModelLibrary.h:231 | 字符串表 |
| `CDlgSearchToolModelLibrary::EnableSysKeyboard（头内联）` | DlgSearchToolModelLibrary.h:232 | 软键盘开关 |
| `tagLoadSearchToolTrainImageInfoThreadParam::tagLoadSearchToolTrainImageInfoThreadParam（缺省构造）` | DlgSearchToolModelLibrary.h:31–41 | 位置序号缺省 8、候补数 0、超时标志 true |
| `tagLoadSearchToolTrainImageInfoThreadParam::~tagLoadSearchToolTrainImageInfoThreadParam` | DlgSearchToolModelLibrary.h:42–44 | 空 |
| `tagLoadSearchToolTrainImageInfoThreadParam::tagLoadSearchToolTrainImageInfoThreadParam（6 参构造）` | DlgSearchToolModelLibrary.h:45–56 | 对位对象/模板目录/位置/候补数/工具库/是否缓存 |
| `tagLoadSearchToolTrainImageInfoThreadParam::SetIsInitTimeOut` | DlgSearchToolModelLibrary.h:58–61 | 设超时标志 |
| `tagLoadSearchToolTrainImageInfoThreadParam::GetIsInitTimeOut` | DlgSearchToolModelLibrary.h:63–66 | 取超时标志 |
| `tagLoadSearchToolTrainImageInfoThreadParam::IsImageExist` | DlgSearchToolModelLibrary.h:68–78 | 判 <dir>\Model.bmp 是否存在（_access） |
| `tagLoadSearchToolTrainImageThreadParam::tagLoadSearchToolTrainImageThreadParam（缺省构造）` | DlgSearchToolModelLibrary.h:286–294 | 4 路向量预分配 |
| `tagLoadSearchToolTrainImageThreadParam::~tagLoadSearchToolTrainImageThreadParam` | DlgSearchToolModelLibrary.h:295–301 | 释放全部图像 |
| `tagLoadSearchToolTrainImageThreadParam::tagLoadSearchToolTrainImageThreadParam（4 参构造）` | DlgSearchToolModelLibrary.h:302–311 | 工具/目录/是否读图/是否读缓存 |
| `tagLoadSearchToolTrainImageThreadParam::SetIsInitTimeOut` | DlgSearchToolModelLibrary.h:313–316 | 设超时标志 |
| `tagLoadSearchToolTrainImageThreadParam::GetIsInitTimeOut` | DlgSearchToolModelLibrary.h:318–321 | 取超时标志 |
| 宏 `BASE_ROUGH_TOOL_COUNT`=2 | DlgBaseRoughSecondSearchTool.h:4 | 第二粗定位工具页数（仅被注释代码使用） |
| 类声明 `CDlgBaseRoughSearchTool` | DlgBaseRoughSearchTool.h:10–113 | 含 Pattern/Quick/Fix 三个子对话框成员与参数成员 |
| 类声明 `CDlgBaseRoughSecondSearchTool` | DlgBaseRoughSecondSearchTool.h:8–40 | 声明可编译，实现全被注释；IDD 只在 AFX_DESIGN_TIME 下定义 |
| 类声明 `CDlgBaseRoughSpeciPickSearchTool` | DlgBaseRoughSpeciPickSearchTool.h:11–124 | 比 R 多 Rect/RectInspect 子窗与双拾取 3 个 BOOL |
| 类声明 `CDlgBaseSecondSearchTool` | DlgBaseSecondSearchTool.h:1–63 | 整文件注释 |
| 类声明 `CDlgMaskEdit` | DlgMaskEdit.h:15–54 | 内嵌 scGuiMaskEdit |
| 类声明 `CDlgPatternPosPosDistanceTool` | DlgPatternPosPosDistanceTool.h:17–203 | 死代码（不在 vcxproj） |
| 类声明 `CDlgPatternSearchTool` / `CDlgQuickSearchTool` | DlgPatternSearchTool.h:24–118 / DlgQuickSearchTool.h:24–127 | 区域/几何定位工具页 |
| 类声明 `CDlgSearch` | DlgSearch.h:70–234 | 定位模板设置主对话框，持有 16 种工具子对话框指针 |
| 类声明 `CDlgSearchFailWarning` / `CDlgSearchGrapchSetting` / `CDlgSearchToolCopyPos` | DlgSearchFailWarning.h:6–21 / DlgSearchGrapchSetting.h:8–40 / DlgSearchToolCopyPos.h:8–73 |  |
| 结构体 `CLoadSearchToolTrainImageInfoThreadParam` / `CLoadSearchToolTrainImageThreadParam`；类 `CDlgSearchToolModelLibrary` | DlgSearchToolModelLibrary.h:14–80 / 277–324 / 83–275 | 模板库（cpp 不在本分片） |

## 工作原理

### 1. CDlgSearch：定位模板设置主对话框

#### 1.1 调用协议（外部如何使用）
以目标模板为例（DlgSysKindAlignTarget.cpp:1068-1126），其他 5 类模板同构：
1. 取仓库里的现有工具 `pSearchTool = GetRepoAlnTargetSearchTool(产品, 位置i, 候选j)`（可为 NULL），先按语言 `SetLanguage(0英/1中)`。
2. `CDlgSearch dlg(this, pSearchTool)` → `EnableSysKeyboard` → `SetVisionASMRef(vision, 位置i)` → `m_nModeType = eTargetModel` → 标题 `IDS_STR_POS_CANDIDATE_NAME`=“位置%d候选%d-%s”（i+1, j, 模板类型名）。
3. 若平台选项 `m_bEnableSearchShutter`：`SetProductSearchShutterInfo(产品参数.GetEnableTargetSearchShutter(i,j), GetTargetSearchShutter(i,j))`。
4. `DoModal()==IDOK` 后：写回产品曝光（`GetProductSearchShutterInfoEnable/Shutter`）；`SetRepoAlnTargetSearchTool(产品,i,j, dlg.GetSearchTool())`——仓库**先 delete 旧工具再 CloneSearchTool 深拷贝**（vsBaseVisionAlign.cpp:42880-42892），所以对话框析构时 `DestoryItems` 删除自己的 `m_pSearchTool` 是安全的；最后标记 `SetTarSetSearchToolChanged`。
5. 模板类型 `SearchModel`（vsBaseVisionAlign.h:193-201）：0 标定模板 / 1 目标 / 2 对象 / 3 虚拟对象 / 4 关联 / 5 检测。`m_nModeType` 只影响“产品曝光”按钮显隐（DS:835-842：启用曝光且≠标定模板才显示）。
6. 模板库预览：DlgSearchToolModelLibrary.cpp:1435-1439 以 `SetIsPreviewTool(true)` 打开，此时 OK/采集/采集并定位/工具下拉全部禁用，标题改“定位工具模板预览”（DS:293-320），取消直接关闭不提示（DS:1287-1291）。

#### 1.2 工具注册表与下拉框
- 下拉内容来自 `GetDlgSearchToolData().m_mapDlgSearchToolInfo`（DS:202-212），定义在 SysPlatformInfo.h:487-532：`map<int 工具类型, pair<XML键, pair<IDS, 是否启用>>>`。**std::map 按键升序**，所以下拉顺序=枚举值顺序，只加入“启用”的项：

| 枚举(BaseSearchTool.h:65-99) | 名称 | XML 使能键 | 缺省 |
|---|---|---|---|
| 0 eQuickSearchTool | 1. 几何定位工具 | QuickSearchToolEnabled | 启用 |
| 1 ePatternSearchTool | 2. 区域定位工具 | PatternSearchToolEnabled | 启用 |
| 23 eDmCodeCalibrateTool | 23. 二维码定位工具 | DmCodeCalibrateToolEnabled | 禁用 |
| 101 eBaseRoughSearchTool | 101. 基础粗定位工具 | BaseRoughSearchToolEnabled | 启用 |
| 102 / 103 / 104 / 105 | 基础线 / 角 / 圆 / 矩形定位工具 | BaseRough{Line,Corner,Circle,Rect}SearchToolEnabled | 启用 |
| 106 eBaseRoughSpeciPickSearchTool | 303. 拾取专用定位工具 | BaseRoughSpeciPickSearchToolEnabled | 启用 |
| 107 eBaseRoughSecondSearchTool | 106. 基础二次粗定位工具 | （注册行被注释，SysPlatformInfo.h:510） | 不出现 |
| 201 / 202 | 基础灰度检测 / Blob 检测 | BaseRough{Gray,Blob}InspectToolEnabled | 启用 |
| 301 / 302 | 基础组合粗定位 / 角圆组合 | BaseRough{Combine,CornerCircle}SearchToolEnabled | 启用 |
| 401 | 灰度矩形定位工具 | BaseRoughGrayRectSearchToolEnabled | 禁用 |
| 501 / 502 | DM / QR 读码 | BaseRough{DMCode,QRCode}ReadToolEnabled | 禁用 |

- 所有分支判断都用“**本地化显示字符串相等**”`strSelText == g_vsLanguage.GetString(IDS_xxx)`（DS:1136-1243、1860-2511、2526-2652 …），复刻时应改用枚举。
- 显示类型下拉：0 输入图像 / 1 训练图像 / 2 结果图像（DS:214-216）。

#### 1.3 两条进入路径
**A. 编辑已有工具**（`m_pDefSearchTool≠NULL`，`UpdateSearchToolDisplay` DS:452-523 → `UpdateSearchToolParam` DS:1821-2515）
1. 若该类型在注册表中被禁用 → 选第 0 项走新建路径（DS:471-476）。
2. `m_pSearchTool = new 具体类型(*m_pDefSearchTool)`（拷贝构造），再 `RestoreTrainParam()`、`RestoreSearchParam()`。
3. new 四个参数对象并 `Get{Train,Search}{Data,Gui}Param` 填充；取 `GetTrainImage→m_imageTrain`、`GetTrainResultImage→模板小图`、`GetMaskImage→子对话框.m_imageMask`；矩形/组合工具另取 `GetTrainResultImage1/GetMaskImage1` 给“检查工具”子页（DS:2108-2114、2358-2364）。
4. `SetDisplay(&m_guiDisplay)`、`SetTrainResultDisplay(模板预览窗)`，隐藏训练/结果 GUI。
5. 子对话框 `UpdateTrainData(false)/UpdateSearchData(false)`（参数→界面），按 `m_nBaseRoughSearchToolIndex`(0 快速/1 区域) 把模板图放进对应预览窗。
6. **`m_imageInput = m_imageTrain`**，显示类型置 1（DS:503-505）。所以直接点“确定”会在训练图上复搜一次。

**B. 新建工具**（下拉切换，`OnSelchangeCmbSearchToolType` DS:1058-1114 → `InitSearchTooParam` DS:2742-3132）
1. 记日志“修改[定位工具类型]由[旧]到[新]”，销毁全部子对话框，`m_imageTrain.Release()`，两个 Updated 标志清零。
2. `new 具体类型`（全缺省），先 `SetSearchToolLevel(optionInfo.m_nSearchToolLevel)`，再 `UpdateTrainData(true)/UpdateSearchData(true)`——**把对话框构造时的缺省值推入新工具**（所以 UI 缺省值就是新工具的事实缺省值，见 §2.2/§3/§4 的“缺省”列）。
3. 搜索等级 `m_nSearchToolLevel`：平台选项页单选 0/1/2=“等级1（低速）/等级2（中速）/等级3（高速）”（DlgPlatformOptionSearchToolList.cpp:998-1016），持久化键 `SearchToolLevel`（vsBaseVisionAlign.cpp:6657-6661）。**只在新建工具时生效**：几何工具 Grau=2/4/8，区域工具速度下拉=3/4/5（2/4/8 倍速）；粗定位对话框自身为空实现，交给子对话框。

#### 1.4 显示（`UpdateGuiDisplay` DS:405-450）
| 类型 | 主窗图像 | 叠加 |
|---|---|---|
| 0 输入 | m_imageInput | 关训练 GUI、关结果 GUI |
| 1 训练 | m_imageTrain | `SetGuiByCam(输入宽,高)`；训练 GUI 仅在训练图有效时显示；随后刷新当前子对话框控件 |
| 2 结果 | m_imageResult | 结果 GUI 仅在结果图有效时显示 |
最后 `FitImage()`。鼠标移动在状态栏第 4 段显示 `"(%.0f,%.0f)  (%d,%d,%d)"`（图像坐标+RGB，越界置 0，DS:324-363）；状态栏 4 段宽 {20,400,750,-1}（DS:246）。

#### 1.5 图像来源
- **加载图像**（DS:873-913）：按扩展名 `.bmp/.jpg/.png`（大小写敏感、`.jpeg` 不认）读入 m_imageInput，清训练/结果图，显示类型 0。
- **加载多张**（隐藏按钮，主图双击才显出，DS:365-375；实现 DS:1331-1419）：读选中文件后枚举同目录 `*.*`，只收 `IsArchived()` 且末 3 字符为小写 bmp/jpg/png 的文件，按枚举顺序入 `m_vectorTest1FileNames`，当前文件的序号写入 `m_nTestImage1Index`，状态 `m_nTestImageIndexStatus=0`。
- **向后搜/向前搜状态机**（DS:3508-3698 / 3701-3890），idx=当前序号、st=状态(0 初始/1 刚向后/2 刚向前)、N=总数：
  - 向后：若 st==2 先 idx+=1；若 idx+1>N → st=1、弹“Search Completed!”；idx<0 返回；搜 file[idx]；**idx+=1，st=1**。
  - 向前：若 st==1 先 idx-=2；若 idx<0 → st=2、弹“Search Completed!”；搜 file[idx]；**idx-=1，st=2**。
  - 两者都按 `GrayRect` 工具视为检测工具（失败也算成功），状态栏 `"搜索成功:文件名"`+`X/Y/D/S/T`。
- **采集图像**（开关，DS:917-1056）：相机在线才可用。开：`m_bIsRun_DlgSearch=TRUE`→若相机未采集则 `GrabPosCamera`；启用产品曝光时按 `m_bEnableSearchShutter` 三个开关分别下发**产品值或环境值**（曝光/增益要 `UpdatePos*`，Gamma 用 `SetPosCameraGamma`）；`SetAutoFit(TRUE)`+定时器 2(1000 ms) 到点关闭自适应；锁住加载/搜索/确定/取消/显示类型。对位核心在 `m_bIsRun_DlgSearch && 位置==m_nPosIndex_DlgSearch` 时 PostMessage `WM_UPDATE_DISPLAY_IMAGE_DLGSEARCH` 把相机帧刷到本窗口（vsBaseVisionAlign.cpp:35492-35515、59230-59275）。关：仅当**进入对话框时相机原本不在采集**（`m_bIsPosCameraGrabbing`，DS:603）才 `FreezePosCamera`；把显示控件当前帧 Clone 成 m_imageInput。
- **采集并定位**（DS:1422-1567）：同上开关，额外 `SetTimer(1,10ms)`；定时器 1 每 10 ms 若相机在采集则取当前显示帧→`OnBtnSearchExe()`（DS:1573-1597）。

#### 1.6 搜索（`OnBtnSearchExe` DS:3363-3505）
1. `m_nBaseSearchToolIndex=-1`（告诉组合工具“执行整条链”，子页训练时才设 0..3）。
2. `UpdateDlgSearchToolData`：当前工具页 `CheckDlgDataValidation→UpdateData(TRUE)→UpdateSearchData(true)`（DS:3134-3241）。
3. 角定位工具调 `Search(input, result)`（结果图由工具产出），其余 `Search(input)` 后 `m_imageResult=m_imageInput`。
4. 成功且有结果：状态栏 `"X:%.1f,Y:%.1f,D:%.3f,S:%.2f,T:%.1fms"`（结果 0 的 PosX/PosY/Angle/Score/耗时）；`m_bSearchDataUpdated=TRUE`。失败：`GetResultErrInfo()`，标志清零。随后对粗定位类工具调 `UpdateSearchResultBase()`。

#### 1.7 保存 / 取消
- **确定**（DS:1116-1276）：`m_nBaseSearchToolIndex=-1` → 按工具类型做“校验+UpdateData+UpdateSearchData(true)”（只推搜索参数，训练参数在训练时已推）→ `Search(m_imageInput)`；**失败且不是检测类（灰度矩形/灰度检测/Blob 检测）则弹“搜索失败”并拒绝保存**；成功后若 `IsSysMemoryUsedRateWarning()` 弹内存不足并拒绝保存；否则 `SetDisplay(NULL)` 并关闭。
- **取消**（DS:1278-1316）：预览模式直接关；否则若 `m_bTrainDataUpdated||m_bSearchDataUpdated` 问“是否保存对当前定位工具的修改？”是→走 OnOK，取消→留下。注意一次成功的测试搜索就会置 `m_bSearchDataUpdated=TRUE`，因而触发询问。
- 采集中“确定/取消”被禁用（DS:989-990、1533-1534）；按 Win32 DefDlgProc 惯例 IDCANCEL 禁用时 WM_CLOSE 也不关窗（推断），必须先停采。

#### 1.8 产品曝光（按模板切换曝光/增益/Gamma）
- 结构：`CameraParamSet{m_dShutter 缺省0.001, m_dGain 0, m_dGamma 1}`，`CameraParamEnable{三个 BOOL 缺省 FALSE}`，XML 键 dShutter/dGain/dGamma、bShutterEnable/bGainEnable/bGammaEnable（CBBInclude/vsAlignToolParam.h:217-364）。
- 进入时（`SetVisionASMRef`，DS:604-619）读相机当前值为**环境值** `m_dEnvironmentShutter`（Gamma 取 ImageRoi.m_dGamma）。
- `SetProductSearchShutterInfo`（DS:1629-1659）：曝光 <0.0011、增益 <0.001、Gamma <0.001 时用环境值替代。`GetProductSearchShutterInfoShutter`（DS:1612-1622）：产品曝光 <0.001 时返回**整套环境值**。
- “曝光设置”按钮（DS:1662-1709）：先存相机参数与 Gamma，打开 CDlgProductShutter；确定→采纳产品值与三开关；取消→把相机恢复为进入前参数。
- 销毁（DS:673-719）：清 `m_bIsRun_DlgSearch`、DlgSearch 窗口/显示指针；启用产品曝光时**无条件**把相机恢复到环境曝光/增益/Gamma。

### 2. 粗定位三对话框（R 基础粗定位 / RR 基础矩形 / SP 拾取专用）
三者结构几乎逐行相同，是“外壳 + Tab 内子工具对话框”的组合：`xxxBase()` 方法把同名调用扇出给自己和所有子对话框（R:105-174、RR:103-191、SP:106-191）。子对话框（CDlgBaseQuickTool/PatternTool/FixTool/RectTool/RectInspectTool/CombineRoughSearchTool/EmptyTool）在其它分片。

#### 2.1 Tab 与子工具
- `m_pSearchTool->m_nBaseSearchToolIndex` = 当前 Tab 序号，决定工具 GUI 显示/训练哪一个子工具；确定/取消/主搜索时被设为 -1。
- R：1 个 Tab“粗定位工具”；子工具下拉 0 几何(Quick) / 1 区域(Pattern) / 2 固定位置(Fix)（R:550-568）。固定位置时隐藏搜索组和排序组（R:446-466）。
- RR：4 个 Tab：0 粗定位工具 / 1 矩形工具(RectTool，找 4 条线) / 2 定位结果(RectInspectTool) / 3 检查工具(CombineRoughSearchTool，第二模板)（RR:676-692）；子工具下拉 0 几何 / 1 区域 / 2 **硬编码“无”**(EmptyTool，RR:699)。Tab 1~3 隐藏外壳的训练/搜索按钮，由子页自带。
- SP：3 个 Tab（同 RR 前三个）；子工具只有几何/区域（“无”被注释，SP:717）；UpdateDlgItem 的 case 3 不可达。
- **副作用**：`UpdateDlgItem`（切 Tab、切子工具都会调用）只要输入图有效就自动执行对应页的“获取训练图像”——即 `m_imageTrain = m_imageInput` 并把全部训练参数推入工具（R:468-471、RR:495-498/529-532/562-565/595-598）。
- 切子工具（R:604-630）：清几何/区域预览窗，`m_nBaseSearchToolIndex=0`，`SetTrainState(false)`（工具变未训练）。

#### 2.2 外壳参数表（R:47-72，RR:46-70，SP:47-74）

| 控件 | 成员 | 去向字段 | 含义/单位 | 缺省 | 校验（CheckDlgDataValidation） |
|---|---|---|---|---|---|
| IDC_RADIO_CHANNEL_GRAY/R/G/B | m_nImageChannel | TrainData.m_nImageChannel | 0=(R+G+B)/3 灰度,1=R,2=G,3=B（BaseSearchTool.h:109）；只在训练图为 RGB24/32 时显示 | 0 | — |
| IDC_CMB_SEARCHTOOL_TYPE | m_nSearchToolType | TrainData.m_nBaseRoughSearchToolIndex | 子工具 | 0 | — |
| IDC_CHK_ENABLE_MASK | m_bEnableMask | TrainData.m_bMaskEnable | 启用掩膜 | FALSE | — |
| IDC_CHK_SECOND_MARK | m_bSecondMark | TrainGui.m_bAux0ModelPointVisible | 第二参考点（R、SP；RR 注释掉且控件恒隐藏 RR:617） | FALSE | — |
| IDC_EDT_ACCEPT_SCORE | m_dAcceptScore | SearchData.m_dAcceptScore | 接受分数 | 0.8 | ∉[0,1]→0.8 |
| IDC_EDT_SEARCH_NUM | m_nSearchNum | SearchData.m_nSearchNum | 搜索个数 | 1 | <1→1 |
| IDC_CHK_ENABLE_SHARPNESS | m_bEnableSharpness | SearchData.m_bEnableSharpness | 启用清晰度判定 | FALSE | — |
| IDC_EDT_SHARPNESS | m_dSharpnessThre | SearchData.m_dSharpThre | 清晰度阈值 | 0.5 | ∉[0,1]→0.5 |
| IDC_CHK_COORD_SORT_ENABLE | m_bCoordSortEnable | SearchData.m_bCoordSortEnable | 多结果坐标排序 | FALSE | — |
| IDC_COMBO_COORD_SORT_METHOD | m_nCoordSortMethod | SearchData.m_nCoordSortMethod | 0 仅X / 1 仅Y / 2 先X后Y / 3 先Y后X（svDef.h:143） | 0 | — |
| IDC_EDT_COORD_SORT_GAP | m_dCoordSortGap | SearchData.m_dCoordSortGap | 分行/分列间距，像素 | 64 | <0→64 |
| IDC_RADIO_COORD_SORT_ORDER_X_DE/AS | m_nCoordSortOrderX | SearchData.m_nCoordSortOrderX | 0 降序 / 1 升序（svDef.h:136） | 0 | — |
| IDC_RADIO_COORD_SORT_ORDER_Y_DE/AS | m_nCoordSortOrderY | SearchData.m_nCoordSortOrderY | 同上 | 0 | — |
| SP: IDC_CHK_DOUBLE_PICK | m_bCheckDoublePick | TrainGui.m_bDoublePick | 启用双头拾取 | FALSE（工具自身缺省 true，BaseRoughSpeciPickSearchTool.h:195） | — |
| SP: IDC_CHK_DOUBLE_SHIELD_HAND1/2 | m_bCheckShieldHand1/2 | TrainGui.m_bSearchShieldHand1/2 | 夹爪 1/2 隐藏区域启用；**写入值 = 勾选 && 双头拾取**（SP:298-299）；仅双头拾取时可勾 | FALSE | — |

注意 SDK 的 `SortByCoordXY` 缺省是 `eCoordYFirst/eAscending`，而界面缺省是 0（仅X、降序）——新建工具会被界面缺省覆盖。

#### 2.3 按钮动作（以 R 为准，RR/SP 差异见覆盖清单）
- **获取训练图像**（R:864-940）：工具类型必须等于本对话框对应枚举，否则状态栏“训练失败/定位工具类型异常”；`m_dlgBaseQuickTool.m_bBaseQuickToolFeature=FALSE`（主图不画几何特征轮廓）；全部子页校验 + `UpdateTrainData(true)`；`m_imageTrain=m_imageInput`；掩膜尺寸与新训练图不符则释放；显示类型 1；状态“获取训练图像成功”。
- **训练**（R:942-1082）：训练图必须有效 → 类型检查 → 校验 → `SetTrainImage(m_imageTrain)` → 按子工具：0 几何（先置 Feature=TRUE）推外壳+几何页参数后 `Train()`，成功则 `GetTrainResultImage` 放几何预览窗；1 区域同理；2 固定点推外壳+Fix 页参数后 `Train()`（无预览图）。成功：`m_bTrainDataUpdated=TRUE`、`m_bSearchDataUpdated=FALSE`；失败：状态栏显示 `GetResultErrInfo()`。
- **搜索**（R:1084-1152）：类型检查 → 校验 → 推外壳+全部子页搜索参数 → `scTimer` 计时 `Search(m_imageInput)` → 结果图=输入图、显示类型 2、状态 `"T:%.1fms"`。
- **提取标记点**（R:702-810）：须已训练。取训练 GUI 参数，ROI 外接框 `rc`：几何用 `m_QuickTrainAffineRect.BoundingBox()`，区域用 `m_PatternTrainRect.BoundingBox()`，固定点用整图 `(0,0,W,H)`；裁出模板子图；参考点转 ROI 相对坐标
  `p_roi = m_ModelPoint − rc.UL`（第二点 `m_Aux0ModelPoint` 同理，仅当可见）；打开 `CDlgPatternCenterSet(子图, 点列, 训练图, rc, TRUE)`；确定后 `m_ModelPoint = 结果[0] + rc.UL`（第二点 = 结果[1] + rc.UL），`SetTrainGuiParam`、**立即 `Train()` 重训**、显示类型 1。未训练则状态栏“打开提取界面失败/定位工具未训练”。
- **全图搜索**（R:819-853）：`TrainGui.m_SearchRect = (0,0,训练图W,H)`；若已训练则自动重训，状态“全图搜索设置成功，模板已重新训练”或“全图搜索设置失败/模板重新训练失败”。
- **掩膜**（R:641-688）：勾选“启用掩膜”即 `UpdateTrainData(true)`；“设置掩膜”：建与训练图同尺寸 Gray8 图，`GetProcessImage(训练参数, 训练图, tmp)`（按通道取灰度）作为参考图；尺寸不符释放本地掩膜，再 `GetMaskImage` 从工具取当前掩膜；`CDlgMaskEdit` 确定后 `SetMaskImage` 写回工具并刷新 GUI。
- **折叠组**：按钮文字 `">>"` 表示展开，点后变 `"<<"` 并隐藏该组；Tab=1 时不响应（R:1154-1242）。训练、搜索组缺省展开，排序组缺省折叠（R:38-40）。
- SP 的勾选框：“双头拾取”“夹爪1/2”点击时先手动翻转成员再调“获取训练图像”（SP:1452-1487），后者内部 `UpdateData(TRUE)` 又按控件真实状态覆盖成员，所以最终以控件为准。

### 3. 几何定位页 CDlgQuickSearchTool（QS）

| 控件 | 成员 | 字段 | 含义 | 缺省 | 校验（QS:458-515） |
|---|---|---|---|---|---|
| IDC_RADIO_CHANNEL_* | m_nImageChannel | TrainData.m_nImageChannel | 通道 | 0 | — |
| IDC_EDT_GRAU | m_dGrau | TrainData.m_dGrau | 粒度（日志称“速度”），越大越粗越快 | 2.0 | ∉[1,19]→2；滑条范围 1~8 |
| IDC_EDT_NOISETHRE | m_lNoiseThre | TrainData.m_lNoiseThre | 噪声/对比度阈值（灰度级） | 10 | ∉[1,255]→10 |
| IDC_EDT_TOTAL_MAG | m_lTotalMag | TrainData.m_lTotalMag | 边缘强度总量 | 500 | <0→500 |
| IDC_EDT_LENGTH_THRE | m_lLengthThre | TrainData.m_lLengthThre | 轮廓最小长度 | 20 | **无校验**（0~200 的校验被注释）；滑条 0~200 |
| IDC_CHK_ENABLE_MASK | m_bEnableMask | TrainData.m_bMaskEnable | 掩膜 | FALSE | — |
| （无控件） | m_bFeaturelet_Da | TrainGui.m_bFeaturelet_Da | 主图是否画几何特征大轮廓：获取训练图时 FALSE，训练时 TRUE | true | — |
| IDC_EDT_SEARCH_NUM | m_nSearchNum | SearchData.m_nSearchNum | 个数 | 1 | <1→1 |
| IDC_EDT_ACCEPT_THRE | m_dAcceptThre | SearchData.m_dAcceptThre | 相似度阈值 | **0.6**（构造） | ∉[0,1]→**0.8** |
| IDC_EDT_ANGLE_LOW/HIGH | m_dAngleLow/High | **SearchData**.m_dAngleLow/High | 角度范围（度） | −5/+5 | low>high→−5/+5 |
| IDC_EDT_SIZE_LOW/HIGH | m_dSizeLow/High | SearchData.m_dSizeLow/High | 缩放范围 | 1.0/1.0 | 各自 ∉[0.8,1.2]→1.0；low>high→1/1 |
| IDC_CHK_ENABLE_SHARPNESS / IDC_EDT_SHARPNESS_THRE2 | m_bEnableSharpness / m_dSharpnessScore | SearchData.m_bEnableSharpScore / m_dSharpThre | 清晰度 | FALSE / 0.5 | ∉[0,1]→0.5 |

- 搜索等级（QS:374-396）：0→Grau 2，1→4，2→8。
- **实时调参**：双击模板预览窗（QS:111-125）显出 3 个滑条并置 `m_bifRefresh=true`；此后拖滑条（QS:1215-1254，非 SB_ENDSCROLL 每次）或改编辑框（QS:1256-1367，编辑框值钳到滑条范围显示）都**立即 `OnBtnTrain()` 重训**。
- “提取标记点”函数体全注释（QS:767-890）→ 按钮无动作；“训练”不再单独 SetMaskImage（掩膜在“设置掩膜”时已写入工具，Summer0201）。

### 4. 区域定位页 CDlgPatternSearchTool（PS）

| 控件 | 成员 | 字段 | 含义 | 缺省 | 校验（PS:409-448） |
|---|---|---|---|---|---|
| IDC_RADIO_CHANNEL_* | m_nImageChannel | TrainData.m_nImageChannel | 通道 | 0 | — |
| IDC_COMBO_ACCURACY_MODE | m_nPatAccuracyMode | TrainData.m_Accuracy = **1<<idx** | 0 精细→1(AccuracyVeryFine) / 1 标准→2(AccuracyFine) / 2 粗略→4(AccuracyCoarse)（svDef.h:271） | idx 1 | — |
| IDC_COMBO_SPEED_MODE | m_nPatSpeedMode | TrainData.m_CoarseScale = **idx+1** | 0 1/4倍速→1 原始分辨率 / 1 1/2倍速→2 / 2 标准→3(1/4采样) / 3 2倍速→4(1/8) / 4 4倍速→5(1/16) / 5 8倍速→6(1/32)（svDef.h:279） | idx 3 | — |
| IDC_CHK_ENABLE_MASK | m_bEnableMask | TrainData.m_bMaskEnable | 掩膜 | FALSE | — |
| IDC_EDT_ANGLE_LOW/HIGH | m_dAngleLow/High | **TrainData**.m_dAngleLow/High | 角度范围（度），属训练参数，改了需重训 | −5/+5 | low>high→±5 |
| IDC_EDT_CYCLE_NUMBER | m_nCycleNumber | TrainData.m_nCycleNumber | 周期数（Summer0208） | 1 | 钳到 [1,8] |
| IDC_EDT_SEARCH_NUM | m_nSearchNum | SearchData.m_nSearchNum | 个数 | 1 | <1→1 |
| IDC_EDT_ACCEPT_THRE | m_dAcceptThre | SearchData.m_dAcceptThre | 相似度1（粗筛） | 0.6 | ∉[0,1]→0.6 |
| IDC_EDT_CONFUSION_THRE | m_dConfusionThre | SearchData.m_dConfusionThre | 相似度2（终判/混淆） | 0.8 | ∉[0,1]→0.8；**相似度1>相似度2 时两者复位 0.6/0.8** |
| IDC_EDT_ACCEPT_SCORE | m_dAcceptScore | SearchData.m_dAcceptScore | 相似度(分数) | 0.8 | **无校验** |
| IDC_CHK_ENABLE_SHARPNESS / IDC_EDT_SHARPNESS_THRE | m_bEnableSharpness / m_dSharpnessScore | SearchData.m_bEnableSharpScore / m_dSharpThre | 清晰度 | FALSE / 0.5 | ∉[0,1]→0.5 |

- 反向映射：`idx = m_Accuracy/2`（1→0、2→1、4→2），`idx = m_CoarseScale−1`（PS:277-278）。
- 搜索等级（PS:338-347）：速度下拉 = 等级+3。
- “提取标记点”函数体全注释（PS:691-815），按钮无动作。
- 精度/速度改变写日志（PS:665-689）。

### 5. 掩膜编辑 CDlgMaskEdit（ME）
内嵌 `scGuiMaskEdit`（SDK 掩膜画笔控件），在占位控件 IDC_STC_MASK_EDIT 处创建（ME:113-118）。调用方先 `SetRefImage(参考灰度图)`、`SetMaskImage(现有掩膜)`，确定后 `GetMaskImage`。确定/取消只写操作日志（ME:150-167）。语言由 exe 目录下 `Language\ENG.xml/CHT.xml/CHS.xml` 中 `Key="IDD_DLG_MASK_EDIT"` 的 Id/Value 对替换控件文字（ME:30-89）。

### 6. 复制定位工具到其它位置 CDlgSearchToolCopyPos（CP）
- 输入：`m_nPosNum`（平台位置数，≤MAXPOSNUM=10，vsAlignToolDef.h:21）、`m_nSrcCandidateIndex`（源候选，0 基准 / 1~4 候选；TARGETCANDIDATENUM=5）、`m_nModeType`（源模板类型）。
- 界面：10 个位置勾选（超出位置数的隐藏），候选下拉“基准/候选1~4”，目标模板类型下拉 6 项（IDS_SEARCH_MODEL_CALIB_OBJECT+0..5）。目标类型为标定模板或虚拟对象模板时隐藏候选下拉（CP:133-137、312-321）。
- 输出：`m_vbCopyPos[i]`（勾选），`m_nCandidateIndex`（目标候选），`m_nModeType`（目标类型）。调用方 `ExeCopyPatternFunc(平台, 产品, 源位置, 源候选, 源类型, m_vbCopyPos, 目标候选, 目标类型)`（DlgSysKindAlignTarget.cpp:779-797）。

### 7. 搜索结果十字设置 CDlgSearchGrapchSetting（GS）
两页“目标十字/对象十字”，各一个 CDlgCrossSetting 子页（GS:62-94）。确定回写 `m_TarCross/m_ObjCross`（GS:135-149），调用方存入 `SysOptionConfig.m_Tar/ObjSearchResultCrossSize`（DlgSysOptionSetting.cpp:1115-1137），字段 `SearchResultCrossSize{nLineWidth=1,nLineLength=100,nLineColor=绿,nRotation=0,训练框线宽/颜色,其它GUI线宽/颜色,三个显示开关}`（SystemOptionConfig.h:22-45）。“恢复默认”（GS:152-190）：目标十字 红 RGB(255,0,0)、长 3000、旋转 0°；对象十字 绿 RGB(0,255,0)、长 100、旋转 45°；其余字段取结构体构造缺省。

### 8. 模板库头文件（ML，仅数据结构）
- 每页 16 个预览（`m_vcpImage` 最多 16），最多 6 个平台（`m_bIsLoadPlatformTool[6]`），按平台/产品(大小产品)/模板类型(标定/目标/对象/关联/检测/虚拟 六个筛选开关)过滤出 `m_vnPreviewImageIndex` 再分页（ML:93-172）。
- 读信息线程参数：对位对象、模板目录、候补数、位置序号（缺省 8）、工具库、是否读缓存、超时标志；`IsImageExist(dir)` 判 `dir\Model.bmp`（ML:14-80）。读图像线程参数：4 路（候选）目录/是否读图/是否读缓存，析构释放图像（ML:277-324）。
- 选中输出：平台/产品/模板类型/位置/候补位置/工具类型与 `CBaseSearchTool*`，以及 `m_cameraParamEnable/m_cameraParamSet`（随模板复制曝光）。

### 9. 死代码与半成品（不需复刻，留作设计参考）
- **CDlgPatternPosPosDistanceTool**（PPD，未编译）：“区域定位 + 两点距离测量”工具，3 套区域定位参数（主/工具1/工具2，编码同 §4），像素当量 `m_dPixelRatio`（mm/像素，缺省 1），3 组距离上下限 `m_dDistanceMax/Min[0..2]` 与启用开关，结果读 `m_resultPosPosDistanceTool.m_dDistanceMM0..2`（PPD:1239-1248），“首个粗模板”开关 `m_bEnableFirstCoarsePattern`。
- **二次粗定位**（CDlgBaseRoughSecondSearchTool / CDlgBaseSecondSearchTool）：设计为 2 个 Tab“第一/第二粗定位工具”，每页一个继承自 CDlgBaseRoughSearchTool 的子窗；DlgSearch 中所有相关分支都已注释（DS:1160-1165、1976-2014、2558-2565、2686-2689、2863-2883）。
- **CDlgSearchFailWarning**：只有 IDD，无逻辑无调用。
- `OnGuiDisplayDrapStop`（DS:3243-3361）：所有分支注释，恒返回 0。

### 10. 通用交互模式
- 触屏软键盘：编辑框获焦且 `m_bSysKeyboardEnabled` 时，PostMessage `WM_SETFOCUS` 给父窗（把焦点移走防重入），按编辑框矩形弹 `ShowNumeralKeyBoard`（整数）/`ShowNumeralDotKeyBoard`（小数）/`ShowNumeralDotSymbolKeyBoard`（带符号小数），确定后 SetDlgItemText，值变化写操作日志 `g_opLogFile.SaveLogText(…, 6)`。采集/采集并定位期间临时关闭软键盘（DS:919-920、1053）。
- 操作日志级别：进出模板设置 4/5，参数修改 6，相机状态 7，采集成功 9。
- 所有工具页 `PreTranslateMessage` 吞掉 Alt+F4/Esc/Enter，防止子页被意外关闭。

## 接口与调用关系
**本范围调用（外部）**
- 定位工具基类 `CBaseSearchTool`（BaseSearchTool.h）：Get/Set{Train,Search}{Data,Gui}Param、SetTrainImage、Train、Search(img)/Search(img,result)、IsTrained、SetTrainState、GetTrainImage、GetTrainResultImage(1)、Get/SetMaskImage(1)、GetProcessImage、GetResult/GetResultNum/GetResultErrInfo、SetDisplay/SetTrainResultDisplay(1)、ShowTrainGui/ShowSearchResultGui/UpdateGuiDisplay/ClearAllGui/SetGuiByCam、RestoreTrainParam/RestoreSearchParam、SetLanguage、成员 `m_nBaseSearchToolIndex`。
- 对位对象 `vcBaseVisionAlign`：GetDlgSearchToolData、GetPlatformOptionInfo（m_bEnableSearchShutter、m_nSearchToolLevel）、IsPosCameraInitSuccess/IsPosCameraGrabbing/GrabPosCamera/FreezePosCamera、Get/SetPosCameraShutter/Gain/Gamma/Param、UpdatePosCameraShutter/Gain、Get/SetPosImageROIParam、SetDlgSearchWnd、SetGuiDisplay_DlgSearch、UpdateDisplayImage_DlgSearch、m_bIsRun_DlgSearch/m_nPosIndex_DlgSearch、IsSysMemoryUsedRateWarning、GetStatusBarInfo、GetCameraDisplay、GetPosCameraIndex。
- 其它对话框：CDlgPatternCenterSet（提取标记点）、CDlgMaskEdit、CDlgProductShutter、CDlgCrossSetting、CDlgBase{Quick,Pattern,Fix,Rect,RectInspect,CombineRoughSearch,Empty}Tool、16 种工具页（DlgBaseRough*Tool、DlgDmCodeCalibrateTool）。
- 基础设施：g_vsLanguage（LoadWindowRes/GetString/GetLanguageType）、g_opLogFile、CKeyBoard、scDIB/scJpeg/scPng、scTimer、scGuiDisplay/scGuiMaskEdit。

**谁调用本范围**
- CDlgSearch：DlgSysKindAlignTarget.cpp:1068、DlgSysKindAlignObject.cpp:1121、DlgSysKindAlignVirtualObject.cpp:1099、DlgSysKindAlignCalibTarget.cpp:1022、DlgSysKindAlignInspect.cpp:626、DlgSysKindCalibSetting.cpp:2569、DlgCalibTargetEx.cpp:2753、DlgSysKindAlignView.cpp:3076、DlgVisionView2.cpp:3800、DlgSearchToolModelLibrary.cpp:1435（预览）。
- CDlgSearchToolCopyPos / CDlgSearchToolModelLibrary：上述 6 个 DlgSysKind* 文件（右键菜单“拷贝定位工具到…”）。
- CDlgSearchGrapchSetting：DlgSysOptionSetting.cpp:1117。
- CDlgMaskEdit：本范围所有“设置掩膜”及各子工具页。
- 粗定位/几何/区域页：只由 CDlgSearch::CreateToolDlg/UpdateSearchToolParam/InitSearchTooParam 创建（DS:2517-2652）。

## 复刻要点
1. **新建 vs 编辑**两条路径语义必须保留：编辑=深拷贝原工具+Restore 参数，绝不就地改仓库对象；保存时仓库再深拷贝一次。新建工具的事实缺省值=界面缺省值（§2.2/§3/§4 表格的“缺省”列），并在推入前应用“搜索等级”（几何 Grau 2/4/8；区域速度 idx 3/4/5）。
2. **保存闸门**：确定前用当前输入图（编辑时即训练图）再搜一次，失败（检测类工具除外）禁止保存；内存使用率告警也禁止保存。取消时“训练或测试搜索过”即询问是否保存。
3. 区域定位编码：`Accuracy = 1<<idx`（1/2/4），`CoarseScale = idx+1`（1..6），反解 `/2` 与 `−1`；几何定位角度/缩放属于**搜索参数**，区域定位角度属于**训练参数**——影响“改角度后是否需重训”。
4. 各字段越界复位值逐个照抄（几何相似度构造 0.6 但复位 0.8；区域 相似度1>相似度2 同时复位；几何轮廓长度不校验；区域分数不校验；周期钳 [1,8]）。
5. 坐标排序：方法 0 仅X/1 仅Y/2 先X后Y/3 先Y后X，间距像素缺省 64，X/Y 顺序 0 降序 1 升序，界面缺省（0,降,降）覆盖 SDK 缺省。
6. 提取标记点坐标换算 `p = p_roi + rc.UL`，确定后立即重训；全图搜索只改 SearchRect，已训练才重训。
7. SP 夹爪屏蔽写入 = 勾选 && 双头拾取。
8. 产品曝光：0.001/0.0011 两个回落阈值、取消即恢复进入前参数、关窗无条件恢复环境值、只有进入时相机不在采集才在停采时 Freeze。
9. 测试图序列前后步进状态机（§1.5）与状态栏格式 `X:%.1f,Y:%.1f,D:%.3f,S:%.2f,T:%.1fms` 可直接复用到 Quartz 的离线回放。
10. Quartz 侧建议用枚举/字段名而非本地化字符串分派工具，避免 BetterVision 的“按显示文本比较”。

## 疑点与缺陷
1. **R/RR/SP `OnBnClickedChkEnableSharpness` 不先 UpdateData**（R:812-817、RR:932-937、SP:951-956）：用的是旧的 `m_bEnableSharpness`，编辑框使能状态滞后一拍（几何/区域页没这个问题）。
2. **提取标记点提前 return 泄漏** `new` 出的 TrainGuiParam（R:768-771、RR:895-898、SP:914-917）。
3. SP 构造函数**未初始化 `m_bCheckShieldHand2`**（SP:15-41 只初始化了 DoublePick/ShieldHand1），OnInitDialog 前若被读取为随机值。
4. SP OnInitDialog 用了 RR 的语言资源键 `IDD_DLG_BASE_ROUGH_RECT_SEARCH_TOOL`（SP:674）；SP 只有 3 个 Tab 但 UpdateDlgItem 有 case 3（SP:578-607，不可达）。
5. DS `UpdateSearchToolParam` 的拾取专用分支把训练参数强转成 `CBaseRoughLineSearchTrainDataParam*` 读索引（DS:2291、2295），依赖两结构体布局一致。
6. `DestoryItems` 销毁失败图标后把 `m_hIconSucceed` 置 NULL（DS:668，应为 m_hIconFailed）；`UpdateGuiDisplay` case 0 / case 1 在判空前就调用 `m_pSearchTool->`（DS:416、423）；`OnInitDialog` 不判 `m_pVisionASM` 空（DS:832）。
7. 加载图像扩展名比较大小写敏感，`.BMP/.JPEG` 静默不加载（m_imageInput 保持旧图却提示“图像加载成功”，DS:886-911）。多图枚举还要求 Archive 属性、未排序。
8. 向后搜在“刚向前且已到头（idx=−1,st=2）”时会把第 0 张再搜一遍（DS:3536-3541）。
9. `OnBtnSearchExe` 的检测类豁免被注释为恒 FALSE（DS:3384-3386），但向前/向后搜仍豁免灰度矩形工具——三处行为不一致；OnOK 的豁免列表（灰度矩形/灰度检测/Blob）又是第三种。
10. 几何页编辑框 `OnEnChange*` 在 `UpdateData(FALSE)` 时也会触发，实时模式下一次滑条变动可能连续触发多次重训；Grau 允许 1~19 但滑条只 1~8。
11. 区域/几何页的“提取标记点”按钮仍可点但函数体全注释（PS:691-815、QS:767-890）；区域页 `m_dAcceptScore` 不校验。
12. CP：模板类型切到标定/虚拟对象时 `m_nCandidateIndex=0` 但下拉却选回源候选，OnOK 再从下拉读回 → 实际输出源候选而非 0（CP:317-321 vs 163）。
13. GS：子页指针在构造函数未初始化；`DestroyWindow` 直接 delete 仍有 HWND 的子对话框。
14. 工具名字符串编号与枚举不一致（拾取专用显示“303.”但枚举 106；二次粗定位显示“106.”但枚举 107）。
15. 死代码 PPD：`ZeroMemory(&m_dDistance2, sizeof(DECIMAL))` 对 8 字节 double 写 16 字节（PPD:46）；`m_dConfusionThre2 = m_dConfusionThre1`（PPD:499）；主工具下拉用工具1 的索引回显（PPD:430-431）；掩膜启用标志与掩膜图错位（PPD:744-760 vs 788-799）。
