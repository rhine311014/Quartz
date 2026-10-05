# ui-align-04 产品浏览（品种管理 + 模板总览）/ 虚拟对象模板页 / 目标固定补偿对话框

范围（全部逐行读完）：

| 文件 | 行数 | 备注 |
|---|---|---|
| VisionASM10/DlgSysKindAlignView.cpp | 1–7736 | 产品浏览页（「产品」页签的第 0 子页），UTF-8 BOM |
| VisionASM10/DlgSysKindAlignVirtualObject.h | 1–139 | 虚拟对象模板子页声明 |
| VisionASM10/DlgSysKindAlignVirtualObject.cpp | 1–1562 | 虚拟对象模板子页实现 |
| VisionASM10/DlgTargetFixOffsetSetting.h | 1–54 | 目标固定补偿对话框声明 |
| VisionASM10/DlgTargetFixOffsetSetting.cpp | 1–313 | 目标固定补偿对话框实现 |

辅助参考（不在分片内，只为弄清语义而读）：DlgSysKindAlignView.h（全 268 行）、VisionASM.rc 中三个对话框模板（GB18030 解码后的副本在 `_tmp/ui-align-04_rc.txt`）、常量定义 vsAlignToolDef.h:21-30、vsBaseVisionAlign.h:117。

## 覆盖清单

### DlgSysKindAlignView.cpp（类 `CDlgSysKindAlignView : CDialog`，IDD = IDD_SYS_KIND_ALIGN_VIEW）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CDlgSysKindAlignView::CDlgSysKindAlignView | 17–55 | 构造：各变更标志清零、索引清零、m_bIfBigProduct=true、权限缺省可见可用 |
| CDlgSysKindAlignView::~CDlgSysKindAlignView | 57–60 | 析构里调 DestroyWindow |
| CDlgSysKindAlignView::DoDataExchange | 62–97 | 绑定 10 个位置标签、4 个拷贝下拉、4 个只读名称框、两张产品列表 |
| BEGIN_MESSAGE_MAP(CDlgSysKindAlignView) | 100–128 | 双击显示控件、列表单击/双击/右键/自绘、拷贝按钮与下拉的消息映射 |
| CDlgSysKindAlignView::OnInitDialog | 134–194 | 收集各工位 CTotalProductData、算模块目录、建控件与布局、刷新数据、记录打开日志 |
| CDlgSysKindAlignView::InitDlgItem | 197–351 | 建列表列；为 10 个位置各建目标/对象基准显示 + 5 个候选显示（共 120 个 scGuiDisplay） |
| CDlgSysKindAlignView::MoveDlgItem | 353–546 | 按权限与大小品种模式显隐控件；按位置数显隐模板显示 |
| CDlgSysKindAlignView::UpdateDlgData | 548–804 | TRUE 分支几乎空；FALSE 分支：无产品则建空产品并落盘，加载定位工具，刷新名称与模板缩略图 |
| （注释）UpdateCalibDlgData | 807–840 | 已注释掉 |
| CDlgSysKindAlignView::UpdateDlgTempData | 843–969 | 只刷新目标/对象子页临时数据与缩略图（切页签时用） |
| CDlgSysKindAlignView::UpdateProductListDisplay | 971–1077 | 重建大/小品种列表与 4 个拷贝下拉，选中当前项并滚动可见 |
| CDlgSysKindAlignView::UpdateDialogLanguage | 1079–1082 | 按语言资源重载控件文字 |
| （注释）GetNewDefName / IsNameUnique / IsNameLegal | 1084–1142 | 已注释掉的默认名与重名校验 |
| CDlgSysKindAlignView::IsProductChanged | 1144–1186 | 汇总本页与 6 个子页的变更标志 |
| CDlgSysKindAlignView::IsSearchToolSelected | 1188–1228 | 按定位工具类型查「界面启用的工具」表，决定是否显示该模板缩略图 |
| CDlgSysKindAlignView::IsStringNumerical | 1230–1252 | 宽松数字串校验 |
| CDlgSysKindAlignView::CreateDirectoryPro | 1254–1292 | 逐级建目录 |
| CDlgSysKindAlignView::ClearDirectoryPro | 1294–1330 | 递归清空目录内容（保留目录本身） |
| CDlgSysKindAlignView::RemoveDirectoryPro | 1332–1351 | 清空后删除目录；目录不存在返回 TRUE |
| CDlgSysKindAlignView::RenameDirecotryPro | 1353–1386 | SHFileOperation 重命名目录 |
| （注释）旧版 SaveSearchToolInfo | 1388–1462 | 已注释掉 |
| CDlgSysKindAlignView::SavePrevProduct | 1465–1511 | 保存「前一个产品」：各子页参数→同大品种全部小品种 Job→Jobs.xml→模板文件 |
| CDlgSysKindAlignView::SaveSearchTool | 1513–1635 | 按模板类型选子目录，每个位置一个线程并行存模板，最长等 300 s |
| （注释）OnButtonNewProductFa / OnButtonNewProduct / NewProduct / OnBnClickedButtonNewProductMultiple / OnBtnCloneProduct / OnButtonDeleteCurProduct() / OnButtonDeleteCurProduct(int) | 1637–2316 | 新建、批量新建、克隆、删除产品——均已注释（产品数固定，只能清空不能增删） |
| CDlgSysKindAlignView::ClearProductData | 2318–2393 | 清空指定工位指定产品的产品数据与标定数据，并按参数决定立即落盘或延后 |
| CDlgSysKindAlignView::OnBnClickedButtonClearProductPre | 2396–2492 | 按大品种清空（混用模式入口），可跨工位 |
| CDlgSysKindAlignView::OnBnClickedButtonClearProduct | 2494–2697 | 按产品文件索引清空，可跨工位 |
| （注释）OnBnClickedButtonClearProduct() / OnBtnProductRename / OnBtnProductRenameFa | 2699–2916 | 旧按钮版本，已注释 |
| CDlgSysKindAlignView::OnGuiDisplayDblClk | 2919–3026 | 双击某个模板缩略图→判定是目标/对象、基准/候选→ShowModelDlg |
| CDlgSysKindAlignView::ShowModelDlg | 3028–3265 | 磁盘检查→弹 CDlgSearch 训练模板→回写模板库、曝光参数、缩略图、变更标志 |
| CDlgSysKindAlignView::SetCurPlatformIndex | 3267–3380 | 切换工位：询问保存/回退，落盘 Jobs/JobCalibs 概要，重排界面 |
| CDlgSysKindAlignView::OnPlatformChange | 3383–3392 | 工位号变了才调 SetCurPlatformIndex |
| （注释）OnSetfocusEditNewProductNum / OnKillfocusEditNewProductNum | 3394–3423 | 批量数输入（钳位 1..200），已注释 |
| CDlgSysKindAlignView::OnClickListProduct | 3425–3464 | 小品种列表单击/双击→内存检查→SetCurProductIndex |
| CDlgSysKindAlignView::OnClickListProductFa | 3467–3510 | 大品种列表单击→取该大品种「上次的小品种」→SetCurProductIndex |
| CDlgSysKindAlignView::SetCurProductIndex | 3512–3792 | 切换产品的完整流程（含多工位一键同步切换） |
| CDlgSysKindAlignView::CheckMemUseRateWarning | 3795–3834 | 内存告警且目标产品模板未加载时阻止切换 |
| CDlgSysKindAlignView::SetProductListSelect | 3836–3844 | 设置本页与标定页列表选中 |
| CDlgSysKindAlignView::ResetProductChangeStatus | 3847–3856 | 清 5 个变更标志并同步标定页 |
| CDlgSysKindAlignView::RestoreProductModify | 3858–3931 | 放弃修改：从磁盘重载产品、删新建产品、重载模板 |
| CDlgSysKindAlignView::FreePreProductMem | 3934–3996 | 按内存策略释放其他产品的定位工具 |
| CDlgSysKindAlignView::GetProductChangeTipText | 3998–4020 | 生成「大/小品种切换中/成功」提示语 |
| CDlgSysKindAlignView::OnRClickListProduct | 4022–4246 | 小品种右键菜单：清空 / 重命名 / 跨工位拷贝 |
| CDlgSysKindAlignView::OnRClickListProductFa | 4248–4500 | 大品种右键菜单：清空 / 重命名 / 跨工位拷贝 |
| CDlgSysKindAlignView::DestroyWindow | 4503–4556 | 释放 120 个显示控件、布局、字体 |
| CDlgSysKindAlignView::OnMyOK | 4559–4597 | 有变更则 SavePrevProduct，否则只存 Jobs/JobCalibs 概要 |
| CDlgSysKindAlignView::CancelProductChange | 4599–4719 | 取消：重载被改产品、删新建产品、回到打开时的产品 |
| CDlgSysKindAlignView::OnMyCancel | 4721–4744 | 产品变了则切回原产品（不提示）并存概要 |
| CDlgSysKindAlignView::OnOK | 4746–4754 | OnMyOK 成功才关闭 |
| CDlgSysKindAlignView::OnCancel | 4756–4764 | OnMyCancel 成功才关闭 |
| CDlgSysKindAlignView::OnClose | 4766–4771 | 注销 Ctrl+P 热键后关闭 |
| CDlgSysKindAlignView::OnSize | 4774–4788 | 布局重排 |
| CDlgSysKindAlignView::CopyProductCalibData | 4791–4803 | 标定页 CopyCalibData + 拷 CalibMoveImagePos.xml |
| CDlgSysKindAlignView::OnBnClickedBtnCopyProductDataFa | 4805–4977 | 「复制产品大」按钮：单工位走 CopyJobFaFunc，多工位逐工位 MulitWSCopyJobFaFunc |
| CDlgSysKindAlignView::OnBnClickedBtnCopyProductData | 4979–5074 | 「复制产品」按钮：内存/磁盘检查后 CopyProductData |
| CDlgSysKindAlignView::CopyProductData | 5076–5605 | 本工位产品整体拷贝（参数 + 5 类模板 + XML），延后落盘 |
| CDlgSysKindAlignView::ClipMouseCursor | 5607–5625 | 把鼠标锁在 1×1 像素内防误操作 |
| CDlgSysKindAlignView::CopyXMLDataFile(int,int) | 5628–5691 | 拷 SearchData.xml、Camera.xml、（点胶时）GluePathPlan.xml |
| CDlgSysKindAlignView::CopyCalibXMLDataFile(int,int) | 5693–5745 | 拷 JobCalibs 下 CalibMoveImagePos.xml |
| CDlgSysKindAlignView::OnCbnSelchangeComboProductSrc | 5746–5758 | 记源小品种下拉选择并写日志 |
| CDlgSysKindAlignView::OnCbnSelchangeComboProductSrcFa | 5760–5782 | 源大品种变→重填源小品种下拉，选 0 |
| CDlgSysKindAlignView::OnCbnSelchangeComboProductDst | 5785–5797 | 记目的小品种下拉 |
| CDlgSysKindAlignView::OnCbnSelchangeComboProductDstFa | 5799–5819 | 目的大品种变→重填目的小品种下拉 |
| CDlgSysKindAlignView::PreTranslateMessage | 5821–5838 | 吞掉 Alt+F4 / Esc / Enter 与**所有** WM_KEYDOWN |
| （注释）OnHotKey / 旧版 LoadSearchToolInfo | 5842–5907 | 已注释 |
| CDlgSysKindAlignView::UpdateDlgByAuthorize | 5909–5924 | 读权限树「产品列表」项的显示/可用 |
| CDlgSysKindAlignView::UpdateViewLayout | 5926–6092 | 用 CHorizontalLayout/CVerticalLayout 组装界面（纯布局） |
| CDlgSysKindAlignView::UpdateAlignControl | 6094–6173 | 按目标模板区宽度的百分比摆放拷贝控件（纯布局） |
| CDlgSysKindAlignView::SaveSearchToolInfo | 6175–6193 | 只存 m_nPrevPlatformIdx 工位 |
| CDlgSysKindAlignView::SaveSearchToolInfo_Platform | 6195–6284 | 遍历该工位所有产品，按 6 类变更标志调用 SaveSearchTool |
| CDlgSysKindAlignView::LoadSearchToolInfo | 6286–6305 | 只重载 m_nPrevPlatformIdx 工位 |
| CDlgSysKindAlignView::LoadSearchToolInfo_Platform | 6307–6433 | 按内存策略过滤后，按变更标志从磁盘重载模板 |
| CDlgSysKindAlignView::OnNMCustomdrawListProductFa | 6436–6477 | 选中行白字蓝底 RGB(49,106,197) |
| CDlgSysKindAlignView::OnNMCustomdrawListProduct | 6480–6520 | 同上（小品种列表） |
| CDlgSysKindAlignView::OnBnClickedWSCopy | 6523–6670 | 跨工位拷贝模板对话框流程 |
| CDlgSysKindAlignView::CopySearchTool | 6672–6995 | 源工位当前产品→目标工位当前产品的模板拷贝并立即落盘 |
| CDlgSysKindAlignView::MulitWS_CopyProductData | 6997–7369 | 指定工位内产品整体拷贝，立即落盘不可回退 |
| CDlgSysKindAlignView::MulitWS_CopyProductCalibData | 7371–7381 | 指定工位标定拷贝 + XML |
| CDlgSysKindAlignView::CopyCalibXMLDataFile(int,int,int) | 7383–7435 | 指定工位版本 |
| CDlgSysKindAlignView::CopyXMLDataFile(int,int,int) | 7437–7500 | 指定工位版本（点胶文件拷贝顺序与两参版不同） |
| CDlgSysKindAlignView::CheckDiskUseRateWarning | 7502–7529 | 磁盘告警：提示 + 置错误码 -2 |
| CDlgSysKindAlignView::CopyJobFaFunc | 7531–7585 | 大品种→大品种：按 min(小品种数) 逐对 CopyProductData |
| CDlgSysKindAlignView::MulitWSCopyJobFaFunc | 7587–7639 | 指定工位版本，逐对 MulitWS_CopyProductData |
| CDlgSysKindAlignView::GetAuthorizeManagement | 7641–7664 | 读目标工位 5 类模板设置的显示/可用权限 |
| （注释）CopyProductName / CopyProductNameFa | 7667–7737 | 已注释 |

### DlgSysKindAlignVirtualObject.h / .cpp（类 `CDlgSysKindAlignVirtualObject : CDialog`，IDD = IDD_SYS_KIND_ALIGN_VIRTUAL_OBJECT）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgSysKindAlignVirtualObject（声明） | .h 11–139 | 成员：10×5 显示、10 个「复制到标定」按钮、m_nVirtualObjectCandidateEnable 等 |
| CDlgSysKindAlignVirtualObject::CDlgSysKindAlignVirtualObject | .cpp 22–47 | 构造，开关缺省 0（关） |
| ~CDlgSysKindAlignVirtualObject | 49–52 | 调 DestroyWindow |
| DoDataExchange | 54–87 | 单选组 IDC_RADIO_VIRTUAL_OBJECTC_SEARCH_MODE0 ↔ m_nVirtualObjectCandidateEnable；标签与按钮绑定 |
| BEGIN_MESSAGE_MAP(CDlgSysKindAlignVirtualObject) | 90–119 | 双击、3 个自定义右键菜单、10 个复制按钮、2 个单选 |
| OnInitDialog | 124–144 | 取视图页的工位号，建控件与布局，刷新数据 |
| InitDlgItem | 148–228 | 建 10×5 显示控件，注册 3 个右键菜单项（清空/拷贝到/从模板库获取） |
| MoveDlgItem | 230–337 | 按「是否支持虚拟对象」与权限、选项显隐；只显示前 min(位置数,4) 个位置 |
| UpdateDlgData | 339–426 | TRUE：写 VirtualObjectMarkEnable；FALSE：刷新缩略图与开关 |
| GetDlgTempData | 430–434 | 把开关写进传入的产品 |
| UpdateDialogLanguage | 437–440 | 语言资源 |
| IsProductChanged | 443–470 | 模板改了或开关与已存值不同即视为改了（有副作用，见缺陷） |
| IsSearchToolSelected | 472–511 | 同视图页 |
| （注释）CreateDirectoryPro / ClearDirectoryPro / RemoveDirectoryPro / RenameDirecotryPro | 514–644 | 已注释 |
| SavePrevProduct | 647–667 | 把开关写回前一个产品 |
| （注释）OnButtonNewProduct / OnBtnCloneProduct | 669–678 | 已注释 |
| OnGuiDisplayMenuCustom1 | 682–767 | 右键「清空定位工具」 |
| OnGuiDisplayMenuCustom2 | 769–839 | 右键「拷贝定位工具到…」→ CDlgSearchToolCopyPos → ExeCopyPatternFunc |
| OnGuiDisplayMenuCustom3 | 842–996 | 右键「获取模板库定位工具」→ CDlgSearchToolModelLibrary |
| OnGuiDisplayDblClk | 1000–1168 | 开关为「开」时双击训练虚拟对象模板 |
| OnPlatformChange | 1170–1189 | 工位切换后重排与刷新 |
| DestroyWindow | 1191–1213 | 释放显示控件与布局 |
| （注释）OnOK / OnCancel / OnClose | 1215–1230 | 已注释 |
| OnSize | 1233–1245 | 布局重排 |
| CopyObjectToCalib | 1247–1290 | 把位置 i 的虚拟对象模板（候选 0）复制为标定对象模板 |
| OnBnClickedBtnCopyObjectToCalib0 | 1292–1297 | 调 CopyObjectToCalib(0) |
| OnBnClickedBtnCopyObjectToCalib1 | 1300–1305 | 调 CopyObjectToCalib(1) |
| OnBnClickedBtnCopyObjectToCalib2 | 1308–1313 | 调 CopyObjectToCalib(2) |
| OnBnClickedBtnCopyObjectToCalib3 | 1316–1321 | 调 CopyObjectToCalib(3) |
| OnBnClickedBtnCopyObjectToCalib4 | 1324–1329 | 调 CopyObjectToCalib(4) |
| OnBnClickedBtnCopyObjectToCalib5 | 1332–1337 | 调 CopyObjectToCalib(5) |
| OnBnClickedBtnCopyObjectToCalib6 | 1339–1344 | 调 CopyObjectToCalib(6) |
| OnBnClickedBtnCopyObjectToCalib7 | 1347–1352 | 调 CopyObjectToCalib(7) |
| OnBnClickedBtnCopyObjectToCalib8 | 1354–1359 | 调 CopyObjectToCalib(8) |
| OnBnClickedBtnCopyObjectToCalib9 | 1361–1366 | 调 CopyObjectToCalib(9) |
| PreTranslateMessage | 1370–1378 | 吞 Alt+F4 / Esc / Enter |
| OnBnClickedRadioVirtualObjectcSearchMode0 | 1380–1395 | 开关变化→按权限重新启用控件、写日志 |
| EnableWindowByAuthorizeset | 1397–1435 | 遍历全部子控件按「权限 && 支持 && 开关」启用 |
| UpdateVObjectViewLayout | 1437–1563 | 纯布局 |

### DlgTargetFixOffsetSetting.h / .cpp（类 `CDlgTargetFixOffsetSetting : CDialogEx`，IDD = IDD_DLG_TARGET_FIX_OFFSET）

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| class CDlgTargetFixOffsetSetting（声明） | .h 7–54 | 启用开关、补偿类型、25 组 X/Y/D 字符串数组 |
| 构造 | .cpp 14–31 | 三个 CStringArray 设为 ALIGNOFFSETNUM=25 项；类型缺省 0 |
| 析构 | 33–35 | 空 |
| DoDataExchange | 37–46 | 勾选框、X/Y/D 编辑框、序号下拉、类型单选 |
| BEGIN_MESSAGE_MAP | 49–58 | 三个编辑框焦点进/出、下拉切换、IDOK |
| CDlgTargetFixOffsetSetting::OnEnSetfocusEditTargetFixOffsetX | 64–90 | 触屏软键盘输入 X 并记日志，再调 KillFocus 校验 |
| CDlgTargetFixOffsetSetting::OnEnKillfocusEditTargetFixOffsetX | 93–109 | 校验 X，合法则格式化 `%.6f`，非法恢复旧值 |
| CDlgTargetFixOffsetSetting::OnEnSetfocusEditTargetFixOffsetY | 112–138 | 同上（Y） |
| CDlgTargetFixOffsetSetting::OnEnKillfocusEditTargetFixOffsetY | 141–157 | 同上（Y） |
| CDlgTargetFixOffsetSetting::OnEnSetfocusEditTargetFixOffsetD | 160–186 | 同上（D） |
| CDlgTargetFixOffsetSetting::OnEnKillfocusEditTargetFixOffsetD | 189–205 | 校验 D，但读写的是 X 的成员（缺陷 #1） |
| OnInitDialog | 208–231 | 下拉填 1..25，显示第 0 组 |
| IsStringNumerical | 233–255 | 同视图页 |
| UpdateDialogLanguage | 257–260 | 语言资源 |
| OnCbnSelchangeCmbTarFixOffsetIndex | 265–295 | 先把编辑框值存进上一组，再显示新组 |
| OnBnClickedOk | 298–313 | 把编辑框值存进当前组后关闭 |

## 工作原理

### 1. 产品（Job）与品种模型

- **扁平产品索引**（代码里叫「文件索引」）`nProductIndex`，从 0 起，对应磁盘目录 `Jobs\%03d`（索引+1）。每个工位有一个 `CTotalProductData`（产品参数）和一个**同索引并行**的 `CTotalCalibData`（标定数据，目录 `JobCalibs\%03d`）。（DlgSysKindAlignView.cpp:6224-6234, 3902-3903）
- **大小品种**（`SysPlatformInfo::m_bProductFaChd`）：扁平索引 ↔ (大品种 Fa, 小品种 Chd) 的双向映射由 `GetDlgProductIndex(idx, fa, chd)` / `GetProductIndex(fa, chd)` 提供；`GetLastChdIndex(fa)` / `UpdateLastChdIndex(fa, chd)` 记住每个大品种上一次选中的小品种。点大品种时切到「该大品种上次的小品种」。（:3496-3497）
- 单层结构（非大小品种）时隐藏小品种列表和小品种拷贝控件，把小拷贝按钮的文字搬到大拷贝按钮上，大列表列名改为「产品名称」。（:432-465）
- 名称显示格式统一 `"%03d|%s"`（1 基序号 + 名称），当前产品/当前标定名各有大、小两个只读框。（:678-685）
- **产品数是固定的**：新建、批量新建、克隆、删除全部注释掉（:1637-2316），菜单里也只剩「清空」「重命名」「跨工位拷贝」三项。唯一的自动新建：当前工位产品数为 0 时，`UpdateDlgData(FALSE)` 用 `CProductData(platformInfo)` 建一个空产品并立即存 Jobs.xml、Job 数据、相机曝光配置，并置 `m_bProdNewCreate`。（:624-646）
- **多工位类型** `nAllWSType`（`CVisionASMDlg::GetAllWSType`，注释写明）：0 = 全部单一品种；1 = 全部大小品种；2 = 混用。（:3653, 4811）
- **多工位一键同步开关** `m_SysOptionConfig.m_bEnableMulitWS`：开启后切换产品、清空、重命名、大品种拷贝会作用到所有工位。

### 2. 磁盘布局（模板与随产品文件）

`<exe目录><m_strPlatformDetailSavePath>\` 下：

| 路径 | 内容 | 来源 |
|---|---|---|
| `Jobs\NNN\TargetModels` | 目标模板 | :1543 |
| `Jobs\NNN\ObjectModels` | 对象模板 | :1557 |
| `Jobs\NNN\VirtualObjectModels` | 虚拟对象模板 | :1550 |
| `Jobs\NNN\CalibTargetModels` | 关联（标定目标）模板 | :1564 |
| `Jobs\NNN\InspectModels` | 检测模板 | :1571 |
| `JobCalibs\NNN\CalibModels` | 标定对象模板 | :1578, 6274 |
| `Jobs\NNN\SearchData.xml`、`Camera.xml`、`GluePathPlan.xml`（点胶平台） | 随产品的搜索参数、相机参数、点胶路径 | :5674-5680 |
| `JobCalibs\NNN\CalibMoveImagePos.xml` | 标定移动/图像位置 | :5739 |

NNN = 扁平索引+1，三位补零。Jobs.xml / JobCalibs.xml（概要）由 `SaveTotalProductDataInfo` / `SaveTotalCalibDataInfo` 写（:3912-3914 注释）。

### 3. 模板总览网格

- 常量：`MAXPOSNUM=10`、`TARGETCANDIDATENUM=5`、`OBJECTCANDIDATENUM=5`、`VIRTUALOBJECTCANDIDATENUM=1`、`ALNCALIBTARGETCANDIDATENUM=5`、`INSPECTCANDIDATENUM=5`、`ALIGNOFFSETNUM=25`（vsAlignToolDef.h:21-30）。
- 每个位置 i（0..9）有：目标「基准」大显示 + 5 个目标候选小显示，对象同样一套。控件 ID 连续：`IDC_STATIC_TARGET_DISPLAY0+i`、`IDC_STATIC_TARGETC_DISPLAY0 + i*5 + j`。（:259, 305, 328）
- **基准模板就是候选 0**：双击基准显示调 `ShowModelDlg(target, bStandard=1, i, 0)`；训练成功后基准显示与候选 0 显示同时刷新。（:2950, 3138-3145）基准显示显示的是候选 `m_vpTargetPatSel[i]`，该数组初始化为 0 且全文件从不修改，所以恒为候选 0。（:250-251, 706）
- 只显示前 `m_nPositionNum` 个位置，其余隐藏、位置标签变灰 RGB(100,100,100)，可见的标签为绿 RGB(0,255,0)。（:473-503）
- 缩略图只有在「该定位工具类型在界面启用表里为真」时才显示：查 `GetDlgSearchToolData().m_mapDlgSearchToolInfo[type].second.second`，查不到则缺省显示。（:1188-1228）
- 双击日志里对象候选误写成「目标候补模板」。（:3004）

### 4. 训练/编辑一个模板（ShowModelDlg，:3028-3265）

1. **磁盘空间闸**：`GetDiskUsedRate(模块目录)`，若 `IsDiskUsedRateWarning` 为真（条件里的 `pSearchTool==NULL` 此时恒真）→ 弹「注意 + 盘符 + 磁盘不足 + 无法新建模板！」，并给工位置错误码：`SetErrCodeCmd(-2)`、`SetErrCodeType(eSysDiskUsedRateWarning)`、`SetErrCodeProc(盘符+提示)`，直接返回。（:3036-3064）这组错误码会进入主界面状态/报警，复刻时要与 PLC 侧错误上报路径对齐（具体映射在通信分片）。
2. 取当前产品副本 `product`；`m_bEnableSearchShutter`（平台选项「按模板设置曝光」）为真时，把该 (位置, 候选) 的 `EnableTargetSearchShutter` 与 `TargetSearchShutter`（`CameraParamSet`：曝光、增益、Gamma 等）传给搜索对话框。（:3074-3099）
3. 弹 `CDlgSearch`，`m_nModeType = eTargetModel / eObjectModel`，标题 `IDS_STR_POS_CANDIDATE_NAME`（「位置%d候选%d-%s」，位置 1 基、候选 0 基）。（:3117）
4. IDOK：回写曝光参数到产品（`SetItem`），`SetRepoAlnTargetSearchTool(prod, i, j, tool)` 放入模板库（tool 可为 NULL＝删除），刷新缩略图，置 `m_bProdPatternChanged=TRUE`，并在产品对象上置 `SetTarSetSearchToolChanged(TRUE, i, j)`（细粒度变更位）。**此时不落盘**，等保存流程。（:3121-3227）

### 5. 变更跟踪与保存/回退状态机

本页 5 个标志：`m_bProdPatternChanged`（模板改）、`m_bProdNameChanged`（改名）、`m_bProdNewCreate`（新建）、`m_bCalibInfoChanged`、`m_bCopyChanged`（本工位拷贝）。`IsProductChanged()` 把目标/对象/虚拟对象/关联/检测 5 个子页的 `IsProductChanged()` 或进 `m_bProdPatternChanged`，再看其余标志，最后看对位设置页。（:1144-1186）标定页另有自己的 `IsProductChanged()`。

另外每个 `CProductData` 自带 6 类模板「已改」标志（目标/对象/虚拟对象/关联/检测/标定对象），且每类还有 [位置][候选] 二维细粒度位 `m_vvbAln*SearchToolChanged`。

**保存（SavePrevProduct，:1465-1511）** 针对 `m_nPrevPlatformIdx` 工位的 `m_nPrevProductIdx`：
1. `CheckAllDlgIsCreated()` 保证 7 个子页已创建；
2. 依次调对位设置、目标、对象、虚拟对象、关联、检测、标定设置页的 `SavePrevProduct()`（把界面值写回内存产品）；
3. 对**同一大品种下的全部小品种**逐个 `SaveProductDataInfo(idx)`（避免大品种拷贝后非当前小品种未保存）；
4. `SaveTotalProductDataInfo(FALSE)`，失败弹「保存数据失败,请确保产品名称正确！」后**再试一次**（不判第二次结果）；
5. `SaveSearchToolInfo()` → `SaveSearchToolInfo_Platform(prev工位)`：遍历该工位**所有**产品，凡 `IsSearchToolChanged()` 的，按类调用 `SaveSearchTool`，存完把该类标志清 false。（:6226-6281）
6. 清空 `m_strProductNameOld*`。

**SaveSearchTool（:1513-1635）**：先校验「工具数组尺寸 == 变更位尺寸」（两层都要一致，否则返回 false）；建子目录；**每个位置 j 一个线程** `vcBaseVisionAlign::SaveSearchToolRepositoryThread`，参数 `CSaveSearchToolRepositoryThreadParam(目录, j, 该位置的候选工具数组, 该位置变更位)`；`WaitForMultipleObjects(全部, TRUE, SAVESEARCHTOOLTHREAD_WAITINGTIME=300000 ms)`（vsBaseVisionAlign.h:117）。超时：对每个超时线程弹 `Pos%d_Thread<超时文案>`；否则逐个 (j,i) 查 `GetSearchToolSaveResult(i)`，失败弹 `Pos%d_M%d<失败文案>`。注意数组上限 `MAXPOSNUM`，位置数若超过 10 会越界（此处不检查）。

**放弃（RestoreProductModify，:3858-3931）**：
1. 标定页 `RestoreProductModify()`；
2. 若拷贝或改名过：对前一产品所在大品种的全部小品种 `LoadProductDataInfo(idx)` 从磁盘重载，再 `LoadTotalProductName()`；
3. 若是新建：清空 `Jobs\NNN` 与 `JobCalibs\NNN` 内容，`RemoveItem` 产品与标定，存 Jobs.xml / JobCalibs.xml；
4. 新建或改名过→刷新列表；标定信息改过→`LoadProductDataInfo(prev, 旧名)`；
5. `LoadSearchToolInfo()`：只对「在内存策略允许范围内」且标志为真的模板类从磁盘重载（:6359-6387），其余产品的标志直接清 false；
6. `ResetProductChangeStatus()`。

**取消（CancelProductChange，:4599-4719）** 与之类似但用 `m_nCurProductIdx` 删新建产品，最后 `m_nCurProductIdx = m_nOldProductIdx`（打开对话框时的产品）并 `SetCurProductIndex`；**不**调 `LoadSearchToolInfo`。

**OnMyOK（:4559-4597）**：本页或标定页有变更→`SavePrevProduct()`，失败弹 `IDS_MB_FAIL_TO_SAVE_PRODUCT` 并返回 FALSE；无变更→只存 Jobs.xml、JobCalibs.xml（各有一次失败重试）。
**OnMyCancel（:4721-4744）**：若当前产品 ≠ 打开时产品，`SetCurProductIndex(old, bToastInfo=false)`（仍可能弹「是否保存」），然后存两份概要。

### 6. 切换产品（SetCurProductIndex，:3512-3792）——运行时最关键的流程

输入 `nCurProdcutIndex`（扁平索引），`bToastInfo`（是否显示切换提示），`bSaveProduct`（是否询问保存）。

1. 取切换前 (Fa, Chd)；`m_nCurProductIdx = 新索引`，标定页 `m_nCurProductIdx` 同步。
2. 若新 ≠ `m_nPrevProductIdx`：
   1. 提示文字：大品种不同→`IDS_STR_DAD_PRODUCNT_CHANGING`，否则 `IDS_STR_CHILD_PRODUCNT_CHANGING`；同时推给标定页。（:3998-4020）
   2. 有变更且 `bSaveProduct`：弹「是否保存对当前产品的修改？」（YES/NO），是→`SavePrevProduct()`+清标志；否→`RestoreProductModify()`。
   3. `ClipMouseCursor(TRUE)`：把光标钳在当前点 1×1 矩形内（`ClipCursor`），防止切换期间误点。（:5607-5625）
   4. `FreePreProductMem(cur, prev, 工位)`（见 §7）。
   5. `UpdateLastChdIndex(旧Fa, 旧Chd)`→`SetCurProductIndex(新)`→重新取 (Fa, Chd) 并再 `UpdateLastChdIndex`；刷新 `m_strProductNameOld*`。
   6. 标定页 `SetCurProductInfo()`；本页 `UpdateDlgData(FALSE)`（内含 `UpdateVisionASMTool(idx, FALSE, TRUE)` 加载定位工具、`UpdateCurVisionGluePath`）；标定页 `UpdateDlgData(FALSE)`。
   7. **`SetProductCameraShutter(m_nCurProductIdx)`**：把随产品的相机曝光/增益下发到相机。（:3601）
   8. 刷新 6 个子页、两边列表；显示「切换成功」提示（`IDS_STR_*_CHANGE_SUCCEED`）。
3. **多工位一键同步**（:3652-3744）：
   - `nAllWSType==2 && 点的是小品种` → 不同步，解除光标锁，返回。
   - `m_bEnableMulitWS` 为真时遍历每个工位 it：
     - it == 当前工位：存 Jobs.xml、JobCalibs.xml，`m_nOldProductIdx = m_nCurProductIdx`（一键切换后不再回退）。
     - `nAllWSType==0`（全单一），或 `nAllWSType==1` 且点的是小品种：目标工位**直接切到同一扁平索引** `nCurProdcutIndex`；若已是该索引跳过。
     - 其余（点的是大品种，类型 1 或 2）：目标工位切到**同一大品种号**、该工位自己记忆的上次小品种 `GetLastChdIndex(Fa)`；若该工位当前大品种已相同则跳过。
     - 每个被切的工位：`SetCurProductIndex`、`UpdateLastChdIndex`、标定 `SetCurCalibIndex`+`UpdateCalibLastChdIndex`、`FreePreProductMem`、存 Jobs.xml、`SetProductCameraShutter(新索引)`、存 JobCalibs.xml。**注意：其他工位不弹保存询问，也不调用 `UpdateVisionASMTool` 加载工具**（只在本页 UpdateDlgData 里对当前工位加载）。
4. `ClipMouseCursor(FALSE)`。

入口：小品种列表单击/双击（`m_bIfBigProduct=false`，:3427）、大品种列表单击（`m_bIfBigProduct=true`，:3469）、标定页列表（DlgSysKindCalibSetting.cpp:2697, 2736）。两个入口都先 `CheckMemUseRateWarning`，被拒则恢复列表选中。

### 7. 内存策略（定位工具常驻与释放）

两个平台开关（SysPlatformInfo）：
- `m_bLoadSingleProductSearchToolEnable`：只在内存里保留当前产品的模板。
- `m_bLoadSingleProductSearchToolEnableFaChd`（需 `m_bProductFaChd`，且优先级低于上一个）：保留当前大品种下全部小品种的模板。
- 都关：全部产品模板常驻。

`FreePreProductMem`（:3934-3996）：单产品模式→删前一产品的 5 类工具（目标/对象/虚拟对象/关联/检测）；单大品种模式且大品种变了→删除**除当前大品种外所有**产品的 5 类工具；最后调标定页的同名函数（标定对象工具）。
`UpdateDlgData(FALSE)` 在单大品种模式下会把当前大品种的其他小品种也 `UpdateVisionASMTool` 加载进来。（:654-669）

`CheckMemUseRateWarning(dst, 工位)`（:3795-3834）：`dst <= 0` 直接放行；`IsSysMemoryUsedRateWarning()` 为真时，两种单加载模式都放行（它们本来就会释放内存）；全常驻模式下若 `ProductSearchToolLoadState(dst)` 为假（目标产品模板没在内存）→ 弹「切换产品失败：内存不足 + 原因 + 方案1」并阻止。拷贝按钮对源和目标都做同样判断（:4996-5025）。

### 8. 清空产品

核心是 `CTotalProductData::ClearItem(idx)` 与 `CTotalCalibData::ClearItem(idx)` 同时成功，然后把 6 类模板「已改」标志全置 true（这样下一次保存会把空模板写盘＝删掉旧模板文件）。（:2337-2344）

- `OnBnClickedButtonClearProduct(idx, bConfirm)`（:2494-2697）：多工位同步开→对每个工位用**同一扁平索引** idx 清空并**立即** `SaveSearchToolInfo_Platform(it)`；关→只清本工位，置 `m_bProdPatternChanged=TRUE`（延后保存，可回退）。
- `OnBnClickedButtonClearProductPre(Fa, bConfirm)`（:2396-2492，混用模式入口）：若最近点的是小品种（`m_bIfBigProduct==FALSE`）→ 只清本工位该大品种「上次的小品种」，延后保存；否则多工位同步开→每个工位清该大品种下所有小品种并立即保存（工位小品种数各自取）；关→清本工位该大品种全部小品种，延后保存。
- `ClearProductData(idx, ws, bEnableReturn)`：bEnableReturn=TRUE→置改动标志、不落盘；FALSE→不置标志、立即落盘。清的是当前显示产品时刷新所有子页、标定页模板显示。

右键菜单分派（:4134-4147, 4360-4393）：小品种右键「清空」→ 混用 ? `ClearProductPre(当前Fa)` : `ClearProduct(该产品)`；大品种右键「清空」→先确认，混用 ? `ClearProductPre(选中Fa, 不再确认)` : 对该 Fa 下每个小品种 `ClearProduct(idx, 不再确认)`。清空后名称不改（注释说「清空暂时不出来名称」，:4396-4406）。

### 9. 重命名

右键「重命名」弹 `CDlgProductRename`（`m_nParentType=1`），名称合法性在该对话框内部校验（不在本分片）。
- 小品种（:4148-4231）：多工位同步开且非混用→所有工位同时 `SetProductNameCh(Fa, Chd, 新名)` 与 `SetCalibNameCh`，**立即**存 Jobs.xml、JobCalibs.xml；否则只改本工位，置 `m_bProdNameChanged`（可回退）。是当前产品时刷新 `%03d|名` 显示。
- 大品种（:4409-4485）：多工位同步开（不看混用）→所有工位 `SetProductNameFa/SetCalibNameFa` 并立即存；否则本工位 + `m_bProdNameChanged`。
- 标定名与产品名始终同步改。

### 10. 本工位产品拷贝（CopyProductData，:5076-5605）

界面：两行「源下拉 ==>> 目的下拉 [复制]」，大品种一行、小品种一行。**目的下拉在 `UpdateProductListDisplay` 中被设为当前产品并禁用**（:1052-1053, 1068-1069），所以实际语义是「把选中的源拷到当前产品」（MoveDlgItem 按多工位开关启用目的下拉，但随后的列表刷新又禁用了它）。源小品种下拉每次刷新被重置为 0（:1062 调 `OnCbnSelchangeComboProductSrcFa` → :5779）。

步骤：
1. 源==目的或任一 <0 → 返回。
2. 源是当前产品且有变更→先 `SavePrevProduct()`。
3. 删除目的产品 5 类工具；`CopyItem(src, dst)`（产品参数整体拷贝，名称**也被拷过去**，原来的「还原名称」被注释掉，:5132-5138）；置 `m_bCopyChanged`；目的 5 类 `Reset*SearchTools()`（重建空容器）。
4. 对每类模板：源不是当前产品则先 `InitAln*SearchToolRepository(src)` 从磁盘加载；按「源的位置数 × 该类候选数」逐个 `GetRepo…(src,i,j)` → `SetRepo…(dst,i,j)`；置目的该类已改标志与 `m_bAln*SearchToolInited=TRUE`。关联模板只在 `GetSysPlatformInfoEx().m_bTargetObjectCamSeparate` 时拷。虚拟对象位置数用的是对象位置数 `GetObjectMarkPatternNum()`。
5. 按内存策略释放源/目的中不该常驻的工具（:5492-5564）。
6. 目的是当前产品→刷新所有子页。刷新列表。
7. `CopyXMLDataFile`（SearchData/Camera/点胶路径）、`CopyProductCalibData`（标定页 `CopyCalibData` + CalibMoveImagePos.xml）、`SetProductCameraShutter(当前产品)`。XML 与标定拷贝**立即生效且无法回退**（注释承认，:5600）。
8. 模板与参数本身延后到保存时落盘。

两参 `CopyXMLDataFile`（:5628-5691）：用 `CFileFind` 确认源、目的两个 Job 目录都存在，否则 FALSE；`CopyFile(..., FALSE)` 覆盖。

「复制产品大」（:4805-4977）：多工位开关关→`CopyJobFaFunc`：小品种按 `min(源数, 目的数)` 逐对拷贝，每对前做内存与磁盘检查；开→对**每个工位**调 `MulitWSCopyJobFaFunc`（含本工位），任一失败立即中止（之前的工位已落盘）。
「复制产品」（小品种，:4979-5074）：只在本工位，内存检查 + 磁盘检查（失败时置错误码 -2 并在提示框显示「模板未保存到磁盘！产品拷贝失败」）→ `CopyProductData`。

### 11. 多工位产品拷贝（MulitWS_CopyProductData，:6997-7369）

与 §10 结构相同，差别：
- 用目标工位自己的当前产品判定「是否需要从磁盘加载源」。
- `CopyItem` 后**立即** `SaveProductDataInfo(dst)`，失败直接返回。
- 每类模板拷完立即 `SaveAln*SearchToolRepository(dst)` 落盘并把标志清 false（「直接保存；不回滚」，:7088-7092）。
- 每类拷完后马上按内存策略释放。
- 结尾 `CopyXMLDataFile(…, 工位)`（点胶文件写法改成 `CopyFile(...) && bResult`，保证一定执行）、`MulitWS_CopyProductCalibData`、`SetProductCameraShutter(当前工位的当前产品)`。

### 12. 跨工位模板拷贝（OnBnClickedWSCopy + CopySearchTool，:6523-6995）

入口：右键菜单第 3 项「跨工位拷贝」——**仅当** 工位数>1、多工位同步开、`nAllWSType==0`，且（小品种右键要求本工位是大小品种；大品种右键要求本工位非大小品种）——这两个条件在 nAllWSType==0 时，小品种菜单项实际上永远出不来（见缺陷）。（:4052, 4067; 4273, 4292）

流程：
1. `CDialogCopyWS`：缺省勾选目标、对象、标定对象；用户选目标工位集合与模板类型集合。
2. 列出每个被选工位的**当前产品**，确认框「是否将【工位a-产品b】模板拷贝到【工位c-产品d】…模板?」。
3. 源工位内存告警或磁盘告警→中止。
4. 对每个目标工位调 `CopySearchTool(src, tar, 6 个类型开关)`：
   - 源、目标都取各自**当前产品**；`nPosLimit = min(源位置数, 目标位置数)`。
   - `GetAuthorizeManagement(tar)` 读目标工位权限树里 5 类模板设置的「显示」位，未显示的类型不拷。（:7641-7664）
   - 每个 (i<nPosLimit, j<候选数)：源为空且目标非空→`DeleteRepo…`；源非空→`SetRepo…(tar…)`；记局部变更位。标定对象只拷候选 0。
   - 各类按局部变更位 `SaveSearchTool` **立即落盘**。曝光参数（按模板 shutter）**不拷**（相关行被注释，:6805-6806, 6830-6831）。
5. 状态栏显示「拷贝成功」或汇总错误串。

### 13. 虚拟对象模板页（CDlgSysKindAlignVirtualObject）

- **支持条件** `bCheck = (位置数==2 && 目标对象相机不分离) || (位置数==4 && 分离)`（DlgSysKindAlignVirtualObject.cpp:259, 1405）。显示位置数 `min(位置数, 4)`（:271-276）。
- 「虚拟对象」开关：单选组首项 MODE0=「关」(0)，MODE1=「开」(1)（rc 文字确认），`m_nVirtualObjectCandidateEnable` ↔ `CAlignerParam::SetVirtualObjectMarkEnable/GetVirtualObjectMarkEnable`（:364, 420, 433, 660）。开关控件的启用 = `m_bEnableVirtualObjectTemplateSet（权限） && bCheck && optionInfo.m_bShowVirtualObjectTemplate（平台选项）`，显示同理用权限的显示位。（:261-268）
- `EnableWindowByAuthorizeset(bEnable)`：开关三控件启用 = bEnable && bCheck；**其余所有子控件**启用 = bEnable && bCheck && 开关为开；位置标签强制绿色。（:1397-1435）
- 每位置只用候选 0（VIRTUALOBJECTCANDIDATENUM=1），候选 1..4 的显示与标签强制隐藏。（:298-309）
- 双击（:1000-1168）：**仅开关为开**时响应；磁盘告警且该位置还没有模板时禁止新建（错误码 -2）；弹 `CDlgSearch(m_nModeType=eVirtualObjectModel)`，曝光按模板参数同 §4；IDOK 后 `SetRepoAlnVirtualObjectSearchTool`、`SetVirtualObjectSearchToolChanged(TRUE,i,j)`。
- 右键菜单（每个显示控件都注册了 3 个自定义项，:199-220）：
  - 「清空定位工具」：确认后若启用按模板曝光，先把该位置曝光参数重置为缺省 `CameraParamSet()`/`CameraParamEnable()`；模板为空则返回；否则 `DeleteRepoAlnVirtualObjectSearchTool` 并置变更位。（:682-767）
  - 「拷贝定位工具到…」：`CDlgSearchToolCopyPos`（源模式 `eVirtualObjectModel`，`m_nPosNum` 传完整位置数），确认后 `m_pParentKind->ExeCopyPatternFunc(工位, 产品, i, j, 源模式, 勾选位置数组, 目的候选号, 目的模式)`（DlgSysKind.cpp，不在本分片），成功置 `m_bProdPatternChanged`。（:769-839）
  - 「获取模板库定位工具」：`CDlgSearchToolModelLibrary`（来源模式 `eVirtualSearch`、位置 i、候选 j）；内存告警→拒绝（`IDS_STR_COPY_SEARCHTOOL_FAIL_OF_MEM_OUT`，位置 i+1、候选 j）；磁盘告警且该位置原本为空→拒绝；否则放入模板库，按需拷曝光参数，显示模板库图片，置变更位，记日志「将<模板库条目>复制到产品%d位置%d候选%d」（产品号未 +1）。（:842-996）
- 「复制到标定」按钮 0..9（:1247-1366）：`InitCalibObjectSearchToolRepository(当前产品)` 后，把虚拟对象位置 i 候选 0 的工具 `SetRepoCalibObjectSearchTool(产品, i, 0, tool)`（先 Delete 再 Set），置产品 `SetCalibObjectSearchToolChanged(TRUE,i,0)`、本页 `m_bCopyObjectToCalib=TRUE`、标定页 `SetProdPatternChangedStatus(TRUE)`。`m_bCopyObjectToCalib` 只用于切到「标定」页签时触发 `UpdateDlgPatternData`（DlgSysKind.cpp:946-962），从不复位。
- `IsProductChanged`（:443-470）：模板改过→TRUE；否则比较开关与「前一产品」已存值。

### 14. 目标固定补偿对话框（CDlgTargetFixOffsetSetting）

用途：目标与对象分属不同控制器（相机分离）时，对目标平台坐标叠加一组固定的 (X, Y, D) 补偿；共 25 组（`ALIGNOFFSETNUM`），由运行时的「当前补偿序号」选用（`CAlignerParam::GetCurTargetFixOffset()` = `GetAlnTargetFixOffset(GetCurAlignerTarFixOffsetIndex())`，vsAlignToolParam.cpp:4224-4228；序号如何被 PLC 指令设置见对位/通信分片）。

| 控件 | 成员 | 含义 / 单位 / 校验 |
|---|---|---|
| 勾选「启用目标固定补偿」IDC_CHK_TARGET_FIX_OFFSET | `m_bEnableTargetFixOffset` | 对应 `EnableAlnTargetFixOffset` |
| 单选「产品」/「二维码」IDC_RADIO_TARGET_FIX_OFFSET_PRODUCT/DMCODE | `m_nTargetOffsetType` 0/1 | 对应 `TargetFixOffsetType`；运行时 0→`CaculateTargetFixOffsetForProduct`，1→`CaculateTargetFixOffsetForDmCode`（vsBaseAlignTool.cpp:24920-24946） |
| 下拉「补偿序号」IDC_CMB_TAR_FIX_OFFSET_INDEX | 显示 1..25，内部 0..24 | 资源带 CBS_SORT，但用 InsertString 插入不排序，顺序正确（见缺陷 #3） |
| 编辑 X / Y / D | `m_strTargetFixOffsetX/Y/D` ↔ `m_saTarFixOffsetX/Y/D[序号]` | 字符串；校验通过后 `Format("%.6f", atof(s))`；X/Y 为平台坐标单位（mm），D 为角度（°，运行时用 `scDegree` 包装） |

- 打开：调用方（DlgSysKindAlignSetting.cpp:9574-9619，另有 DlgKindAlignSetting_Offset.cpp:3376-3400）把开关、类型与 25 组字符串拷入；对话框显示第 0 组。调用方存储时 `atof` 转回 `CCoordPos`（DlgSysKindAlignSetting.cpp:1505-1507 等），显示时 `%.6f`（:2311-2315）。
- 切序号：`UpdateData(TRUE)` 把编辑框当前值存进**上一序号**，再载入新序号显示。（:265-295）
- 保存（IDOK）：同样把编辑框值存进当前序号后 `OnOK`。取消不回写。
- 软键盘：`m_bSysKeyboardEnabled` 缺省 TRUE（构造函数），调用方会覆盖；焦点进入时弹 `ShowNumeralDotSymbolKeyBoard`，值变化记日志「修改[目标固定补偿][X]由a到b」。
- 持久化 XML 键（产品参数，vsBaseVisionAlign.cpp:25816-25829）：`EnableAlnTargetFixOffset`、`TargetFixOffsetType`、`AlnTargetFixOffset0..24` 下各 `X`、`Y`、`D`。
- 运行时作用（不在本分片，供复刻参考）：启用且当前组非零时，对每个目标平台点及辅助点做 `vfGetTransformRotateShiftPoint(p, scDegree(D), X, Y)`（旋转中心缺省原点，vsAlignBase.h:17-18；vsBaseAlignTool.cpp:34741-34761）。

### 15. 其他界面细节（一句带过）

- 布局：CHorizontalLayout / CVerticalLayout，左栏固定宽 200（产品列表），右侧位置标签/模板/候选/拷贝行；候选行按位置分组嵌套布局以修正 40 个候选宽度不能整除的偏移（:6004）；`UpdateAlignControl` 按目标模板区宽度 10%-30% / 35%-40% / 40%-60% / 65%-75% 摆放拷贝控件。
- 权限：`eCalibrateAuthorize_ProudctList` 控制产品列表与拷贝控件显示/可用（:5920）；`eProductAuthorize_*TemplateSet` 5 项控制跨工位拷贝能拷的类型。
- `PreTranslateMessage` 吞掉所有按键（:5827-5836），本页完全靠鼠标/触屏操作；注册了 Ctrl+P 热键但处理函数已注释（:139, 5842）。
- 列表自绘：选中行白字蓝底，其他黑字白底。
- 日志：`g_opLogFile.SaveLogText(文本, 级别)`，级别 2..6 表示菜单层级深度。

## 接口与调用关系

**本范围调用（主要）**
- `vcBaseVisionAlign`（VisionASM10/vsBaseVisionAlign.*）：`GetTotalProuductData`、`GetTotalCalibData`、`SaveTotalProductDataInfo`、`SaveTotalCalibDataInfo`、`SaveProductDataInfo`、`LoadProductDataInfo`、`LoadTotalProductName`、`SaveJobCameraInfo`、`UpdateVisionASMTool`、`UpdateCurVisionGluePath`、`SetProductCameraShutter`、`GetRepo/SetRepo/DeleteRepo{AlnTarget,AlnObject,AlnVirtualObject,AlnCalibTarget,AlnInspect,CalibObject}SearchTool`、`InitAln*SearchToolRepository`、`InitCalibObjectSearchToolRepository`、`SaveAln*SearchToolRepository`、`SaveSearchToolRepositoryThread`（静态线程函数）、`IsSysMemoryUsedRateWarning`、`ProductSearchToolLoadState`、`IsDiskUsedRateWarning`、`m_pSystemStatusInfo->GetDiskUsedRate`、`SetErrCodeCmd/Type/Proc`、`GetDlgSearchToolData`、`GetSysPlatformInfo(Ex)`、`GetPlatformOptionInfo`、`GetPosNum`、`GetVSconfig`。
- `CTotalProductData` / `CProductData` / `CTotalCalibData`：`ClearItem`、`CopyItem`、`RemoveItem`、`AddItem`、`GetItem/SetItem/GetItemPtr`、`Get/SetCurProductIndex`、`GetDlgProductIndex`、`GetCurDlgProductIndex`、`GetProductIndex`、`GetProductCountFa/Chd`、`Get/UpdateLastChdIndex`、`Get/SetProductNameFa/Ch`、`SetCalibNameFa/Ch`、`SetCurCalibIndex`、`UpdateCalibLastChdIndex`、`Delete*/Reset*SearchTools`、`Set*SearchToolChanged`。
- `CAlignerParam`：`GetTargetMarkPatternNum`、`GetObjectMarkPatternNum`、`GetCalibTargetMarkPatternNum`、`GetInspectMarkPatternNum`、`Get/Set{Enable}Target/Object/VirtualObjectSearchShutter`、`Get/SetVirtualObjectMarkEnable`。
- 兄弟页（DlgSysKind 子页）：`CDlgSysKindAlignSetting(Ex)`、`…AlignTarget`、`…AlignObject`、`…AlignCalibTarget`、`…AlignInspect`、`CDlgSysKindCalibSetting`（`CopyCalibData`、`MulitWS_CopyCalibData`、`FreePreProductMem`、`SetCalibProductName(Fa)`、`RestoreProductModify` 等）；`CDlgSysKind::CheckAllDlgIsCreated`、`LoadSearchTool`、`ExeCopyPatternFunc`、`GetModelTypeName`。
- 对话框：`CDlgSearch`、`CDlgProductRename`、`CDialogCopyWS`、`CDlgSearchToolCopyPos`、`CDlgSearchToolModelLibrary`、`CKeyBoard`。
- `CVisionASMDlg::GetAllWSType`（VisionASMDLG.cpp:4696）、`m_SysOptionConfig.m_bEnableMulitWS`。

**谁调用本范围**
- DlgSysKind.cpp：创建/摆放视图页（:337-348, 580-591, 873）、切页签时 `IsProductChanged`+`UpdateDlgTempData`（:935-937）、工位切换 `OnPlatformChange`（:1129-1130）、确定/取消 `OnMyOK`/`CancelProductChange`/`OnMyCancel`（:1279-1361）、`LoadSearchToolInfo`（:1832）、读 `m_bCopyChanged`（:2090, 2174）；虚拟对象页的创建、`OnPlatformChange`、`EnableWindowByAuthorizeset`（:1013-1019, 1154-1156, 1471-1475）、读 `m_bCopyObjectToCalib`（:953）。
- DlgSysKindCalibSetting.cpp：`SaveSearchTool`（:2045）、`SetProductListSelect`/`CheckMemUseRateWarning`/`SetCurProductIndex`（:2683-2736）、虚拟对象页 `UpdateDlgData`（:2928）。
- DlgSysKindAlignSetting.cpp:9574-9619、DlgKindAlignSetting_Offset.cpp:3376-3400：弹出目标固定补偿对话框。

## 复刻要点

1. **产品索引与目录**：扁平索引从 0 起，目录名 `%03d`=索引+1；产品与标定数据严格同索引；大小品种是在扁平索引上的二级映射，且每个大品种记忆「上次小品种」。Quartz 若要与现场已有配方目录互认，必须沿用 `Jobs\NNN` / `JobCalibs\NNN` 与上表子目录名、XML 文件名。
2. **基准 = 候选 0**；每位置目标 5 候选、对象 5 候选、虚拟对象 1、关联 5、检测 5、标定对象 1；最多 10 个位置。
3. **切换产品的副作用顺序**：询问保存→释放旧模板内存→改当前索引→加载新产品工具→**下发该产品相机曝光**（`SetProductCameraShutter`）→刷新界面；多工位同步时其他工位也下发曝光但不加载工具。PLC 发「切换产品」指令时的运行路径在其他分片，但界面手动切换的这套语义（尤其多工位按扁平索引还是按大品种号同步、混用模式小品种不同步）应一致复刻。
4. **保存是延后的**（模板、改名、本工位拷贝、非同步清空），**多工位操作是立即落盘不可回退的**（同步清空、同步改名、多工位大品种拷贝、跨工位模板拷贝）。复刻时保留这种区分，否则「取消」行为会不同。
5. **清空 = ClearItem + 全部模板类标脏**，靠下一次保存把空模板写盘。名称不清。
6. **拷贝语义**：本工位拷贝实际只能「源 → 当前产品」（目的下拉被锁）；产品名会随参数一起被拷过去；SearchData.xml / Camera.xml / GluePathPlan.xml / CalibMoveImagePos.xml 拷贝立即生效；大品种拷贝按 min(小品种数) 逐对。
7. **跨工位模板拷贝**：两边都用各自当前产品；位置取 min；源空则删目标；受目标工位权限「显示」位过滤；**不拷按模板曝光参数**。
8. **资源闸**：磁盘告警时禁止新建模板/拷贝，错误码 `-2` + `eSysDiskUsedRateWarning`；内存告警且全常驻模式下禁止切到未加载产品。
9. **模板保存并发**：每位置一线程、总超时 300 000 ms；失败逐个弹框。
10. **虚拟对象**只在 (2 位置不分离) 或 (4 位置分离) 下可用，开关 0=关/1=开，存在产品参数 `VirtualObjectMarkEnable`；「复制到标定」把虚拟对象候选 0 拷为标定对象模板。
11. **目标固定补偿**：25 组 X/Y/D（显示与存储都 `%.6f` 字符串→`atof`），类型 0 产品 / 1 二维码，XML 键 `EnableAlnTargetFixOffset`、`TargetFixOffsetType`、`AlnTargetFixOffset{0..24}/{X,Y,D}`；运行时按当前补偿序号取一组，对目标平台点做「绕原点旋转 D 再平移 (X,Y)」。

## 疑点与缺陷

| # | 位置 | 现象 |
|---|---|---|
| 1 | DlgTargetFixOffsetSetting.cpp:197-202 | D 编辑框失焦校验用的是 `m_strTargetFixOffsetX`：D 输入非法时 D 框被改成 **X 的值**并最终存为 D；合法时临时把 X 成员改成 D 值（随后 `UpdateData(TRUE)` 会覆盖，影响小）。复刻时应修正为 D。 |
| 2 | DlgTargetFixOffsetSetting.cpp:14-31 | `m_bKillFocusEnabled` 构造时未初始化：不开软键盘时失焦校验是否生效取决于未定义值。 |
| 3 | DlgTargetFixOffsetSetting rc（_tmp/ui-align-04_rc.txt:18） | 序号下拉带 `CBS_SORT`，但代码用 `InsertString`（CB_INSERTSTRING 不触发排序，只有 AddString 才排），所以 1..25 顺序正确、`GetCurSel()` 即 0 基序号。不是缺陷，只是资源样式有误导性；复刻时别改成 AddString。产品浏览页的 4 个拷贝下拉同理。 |
| 4 | IsStringNumerical（View:1230、FixOffset:233） | 只检查字符集：接受 "1.2.3"、"."、"+"，atof 后截断/为 0。 |
| 5 | View:672 | `UpdateCurVisionGluePath(m_nCurProductIdx)` 在 :688 更新 m_nCurProductIdx **之前**调用，切换时用的是旧索引。 |
| 6 | View:3955 | `FreePreProductMem` 单产品模式里用成员 `m_nPrevProductIdx` 而非参数 `nPreProductIndex`；多工位同步时会释放错工位/错产品的工具。 |
| 7 | View:7189 | `MulitWS_CopyProductData` 虚拟对象拷贝写入 `m_vpVisionASM.at(m_nPlatformIndex)`（当前工位）而非 `nPlatformIndex`；:7253 读平台信息也用了当前工位；:7367 下发的是当前工位曝光。 |
| 8 | View:6244-6275, 6392-6425 | `bSucceed = bSucceed && Save/Load(...)` 短路：某类保存失败后，后续类型**不再保存但标志仍被清 false**，导致改动静默丢失。 |
| 9 | View:2400, 2497 | `strLog.Format(_T("点击[清空]产品%d\n"))` 缺参数，未定义行为。 |
| 10 | View:4993 | 小品种拷贝日志参数顺序颠倒（大品种位置填了小品种号）。 |
| 11 | View:3797 | `CheckMemUseRateWarning` 对 `dst<=0` 放行，产品 0 永不检查（应为 `<0`）。 |
| 12 | View:4052 + 4067 | 小品种右键「跨工位拷贝」要求本工位为大小品种且 `nAllWSType==0`（全单一），两者矛盾，菜单项永远不出现；大品种右键要求非大小品种且全单一，可出现。 |
| 13 | View:4232-4237, 4486-4491 | case 10005 缺 `break`（落到 default，无害）。 |
| 14 | View:1497-1502, 3300-3304 等 | 保存失败后「再存一次」不检查结果；失败只弹框。 |
| 15 | View:3046 | 磁盘检查条件 `&& pSearchTool==NULL` 恒真，编辑已有模板也会被禁止（虚拟对象页 :1056 是真正判断「新建」）。 |
| 16 | View:1591-1599 | 线程句柄数组固定 `MAXPOSNUM`，未检查 nPatternNum ≤ 10；CreateThread 失败未检查。 |
| 17 | View:6786-6943 | `CopySearchTool` 变更位数组按目标产品的各类位置数分配，但循环上限是 `min(源,目标工位位置数)`；若某类模板位置数小于工位位置数会越界。 |
| 18 | VirtualObject:457-461 | `IsProductChanged` 有副作用：`pTotalProduct->SetCurProductIndex(m_nPrevProductIdx)`；且索引非法时返回 TRUE，与注释「认为未修改」相反。 |
| 19 | VirtualObject:722-747 | 清空时先重置曝光参数并 SetItem，再判断模板是否为空；空模板也会把曝光参数清掉而不置变更标志。 |
| 20 | VirtualObject:1027 | 双击循环到 `OBJECTCANDIDATENUM`(5) 而非 `VIRTUALOBJECTCANDIDATENUM`(1)，无害但不一致；:979 日志产品号未 +1。 |
| 21 | VirtualObject:1280 | `m_bCopyObjectToCalib` 置 TRUE 后从不复位，此后每次切到标定页都刷新模板。 |
| 22 | View:3004 | 对象候选双击日志写成「目标候补模板」。 |
| 23 | View:5132-5138 | 本工位产品拷贝会把源产品名也拷给目的（还原名称代码被注释），用户可能不期望。 |
| 24 | View:1052-1053, 1068-1069 vs 388/405 | MoveDlgItem 按多工位开关启用目的下拉，但列表刷新随即禁用；「目的可选」的设计意图与实际不符。 |
