# ui-calib-03 标定设置页 CDlgSysKindCalibSetting（标定产品参数 / 模板 / 拷贝 / 结果查看 / 畸变校正）

源文件：`VisionASM10/DlgSysKindCalibSetting.cpp`（10512 行，UTF-8 BOM，已逐行读完 1–10512）；对照阅读了头文件 `VisionASM10/DlgSysKindCalibSetting.h`（634 行）。
本页是「产品设置」窗口 `CDlgSysKind` 下的一个子页（`IDD_SYS_KIND_CALIB_SETTING`，由 `DlgSysKind.cpp:585-589` 创建），负责**每个工位、每个标定产品（JobCalibs）**的标定参数编辑。**本文件不直接收发 PLC 指令**；它配置的移动量、求精、延时等参数由标定执行流程（`vsXYDVisionAlign.cpp`、`vsBaseVisionAlign.cpp`、`vsBaseAlignTool.cpp`，属于其它分片）发给 PLC。

## 覆盖清单

宏、全局表与注释掉的函数：

| 类::函数 / 宏 | 起止行 | 作用 |
|---|---|---|
| IMPLEMENT_DYNAMIC(CDlgSysKindCalibSetting, CDialog) | 24 | MFC 动态类型 |
| BEGIN_MESSAGE_MAP … END_MESSAGE_MAP | 365-634 | 10 个标签双击、80 个 SETFOCUS、70 个 KILLFOCUS、radio/check、畸变勾选与按钮、GuiDisplay 消息（双击、自定义菜单 1/2/3）、列表 click/dblclk/rclick/customdraw、拷贝按钮与下拉、标定方式/H 自由度/全局位置 |
| （注释）CDlgSysKindCalibSetting::CheckDlgData | 1250-1256 | 已注释，残留对位次数钳位 [1,10] |
| （注释）CDlgSysKindCalibSetting::UpdateDlgTempData / UpdateStatusBar | 1670-1680 | 已注释 |
| （注释）CDlgSysKindCalibSetting::UpdateAlignControl | 10417-10497 | 已注释的老布局代码 |

全部函数定义（278 个，行号由脚本按花括号配对得出）：

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| CDlgSysKindCalibSetting::CDlgSysKindCalibSetting | 26-188 | 构造：10 位置缺省参数（平台/相机移动量 0.5、校正角度 0.5、校正次数 0、搜索延时 30）与权限、改动标志的初值 |
| CDlgSysKindCalibSetting::~CDlgSysKindCalibSetting | 190-193 | 析构：调 DestroyWindow |
| CDlgSysKindCalibSetting::DoDataExchange | 195-362 | DDX：80 个编辑框、10 radio/10 check、10 畸变勾选、列表、5 个下拉、全局位置勾选 |
| CDlgSysKindCalibSetting::OnInitDialog | 640-690 | 收集各工位 CTotalCalibData；语言/控件/布局初始化；读当前产品到界面；记旧名称 |
| CDlgSysKindCalibSetting::InitDlgItem | 694-968 | 建产品列表列；按分离/位置数填「标定方式」下拉；H 自由度下拉；建 10 个模板显示窗和右键菜单 |
| CDlgSysKindCalibSetting::MoveDlgItem | 970-1248 | 按权限、位置数、相机平台类型、大小品种决定控件显隐/可用 |
| CDlgSysKindCalibSetting::UpdateDlgData | 1258-1604 | TRUE：界面→CCalibData；FALSE：CCalibData→界面（含空工位自动建产品、加载定位工具、显示模板图） |
| CDlgSysKindCalibSetting::UpdateDlgPatternData | 1606-1667 | 只刷新各位置标定模板图（不做 IsSearchToolSelected 过滤） |
| CDlgSysKindCalibSetting::UpdateProductListDisplay | 1682-1786 | 刷新大/小品种列表与 4 个拷贝下拉；目标下拉锁为当前品种 |
| CDlgSysKindCalibSetting::UpdateDialogLanguage | 1788-1791 | 加载 IDD_SYS_KIND_CALIB_SETTING 多语言资源 |
| CDlgSysKindCalibSetting::IsProductChanged | 1793-1873 | 5 个改动标志之一为真，或界面值≠已存值（逐字段精确比较），返回 TRUE |
| CDlgSysKindCalibSetting::IsSearchToolSelected | 1876-1915 | 定位工具类型在「显示定位工具」配置表中是否勾选 |
| CDlgSysKindCalibSetting::IsStringNumerical | 1917-1939 | 带正负号的数字串校验（全文件无调用，死代码） |
| CDlgSysKindCalibSetting::SavePrevProduct | 1941-2018 | 界面写回前一产品；落盘该大品种的全部小品种和总表（失败时提示，再重试一次） |
| CDlgSysKindCalibSetting::SaveSearchToolInfo | 2020-2052 | 把标定模板存到 JobCalibs\%03d（无调用，死代码；越界判断误写成 &&） |
| CDlgSysKindCalibSetting::SetProductListSelect | 2054-2058 | 设置大/小品种列表选中行 |
| CDlgSysKindCalibSetting::ResetProductChangeStatus | 2060-2067 | 清 5 个改动标志 |
| CDlgSysKindCalibSetting::RestoreProductModify | 2069-2118 | 放弃改动：重载该大品种全部小品种的标定数据和总名称；重载模板；清标志 |
| CDlgSysKindCalibSetting::FreePreProductMem | 2120-2170 | 单产品/单大品种加载模式下，释放旧产品（或其它大品种）的标定定位工具 |
| CDlgSysKindCalibSetting::SetCurProductInfo | 2174-2187 | 设当前标定索引、记旧名称、更新大品种的「最后使用小品种」索引 |
| CDlgSysKindCalibSetting::SetProductChangeTipInfoStart | 2190-2194 | 显示并设置切换/拷贝提示文字 |
| CDlgSysKindCalibSetting::SetProductChangeTipInfoEnd | 2197-2200 | 设置提示文字（结束） |
| CDlgSysKindCalibSetting::SetCalibProductName | 2202-2209 | 改小品种名称并置名称改动标志 |
| CDlgSysKindCalibSetting::SetCalibProductNameFa | 2211-2216 | 改大品种名称并置名称改动标志 |
| CDlgSysKindCalibSetting::OnGuiDisplayMenuCustom1 | 2218-2274 | 右键「清空定位工具」：确认后删除该位置的标定模板 |
| CDlgSysKindCalibSetting::OnGuiDisplayMenuCustom2 | 2277-2338 | 右键「拷贝定位工具到…」：CDlgSearchToolCopyPos + ExeCopyPatternFunc |
| CDlgSysKindCalibSetting::OnGuiDisplayMenuCustom3 | 2341-2485 | 右键「获取模板库定位工具」：内存/磁盘管控后从模板库取工具 |
| CDlgSysKindCalibSetting::OnGuiDisplayDblClk | 2488-2617 | 双击模板窗：磁盘管控后打开 CDlgSearch 训练该位置的标定模板 |
| CDlgSysKindCalibSetting::OnPlatformChange | 2620-2668 | 切换工位：重排控件和布局，重读数据与列表，记开/关日志 |
| CDlgSysKindCalibSetting::OnClickListProduct | 2670-2701 | 点小品种列表：内存检查后交给 AlignView::SetCurProductIndex 切换 |
| CDlgSysKindCalibSetting::OnClickListProductFa | 2703-2744 | 点大品种列表：取该大品种最后用过的小品种，交给 AlignView 切换 |
| CDlgSysKindCalibSetting::SetComboCalibCopySrcIndex | 2746-2750 | 设小品种拷贝源下拉（调用处已注释，死代码） |
| CDlgSysKindCalibSetting::SetComboCalibCopyDstIndex | 2752-2756 | 设小品种拷贝目标下拉（调用处已注释，死代码） |
| CDlgSysKindCalibSetting::SetCurProductIndex | 2758-2945 | 本对话框自带的切换产品流程（外部调用都已注释，实际是死代码） |
| CDlgSysKindCalibSetting::DestroyWindow | 2947-2968 | 释放 10 个显示窗与布局对象 |
| CDlgSysKindCalibSetting::OnMyOK | 2972-3006 | 有改动则 SavePrevProduct，否则只保存总表 |
| CDlgSysKindCalibSetting::CancelProductChange | 3009-3111 | 取消：按标志重载标定数据，当前索引回到 AlignView::m_nOldProductIdx |
| CDlgSysKindCalibSetting::OnMyCancel | 3114-3234 | 退出时询问是否保存；不保存则还原名称和标定后信息；释放旧产品的工具 |
| CDlgSysKindCalibSetting::OnOK | 3236-3267 | OnMyOK 成功后关闭 |
| CDlgSysKindCalibSetting::OnCancel | 3269-3364 | OnMyCancel 成功后关闭 |
| CDlgSysKindCalibSetting::OnClose | 3366-3371 | 默认处理 |
| CDlgSysKindCalibSetting::OnSize | 3374-3386 | 调布局对象 OnSize |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement1 | 3387-3412 | 软键盘：位置1 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement1 | 3414-3439 | 软键盘：位置1 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement1 | 3441-3466 | 软键盘：位置1 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement1 | 3468-3493 | 软键盘：位置1 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement1 | 3495-3520 | 软键盘：位置1 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement1 | 3524-3549 | 软键盘：位置1 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime1 | 3552-3577 | 软键盘（整数）：位置1 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime1 | 3579-3604 | 软键盘（整数）：位置1 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement2 | 3609-3634 | 软键盘：位置2 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement2 | 3636-3661 | 软键盘：位置2 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement2 | 3663-3688 | 软键盘：位置2 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement2 | 3690-3715 | 软键盘：位置2 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement2 | 3717-3742 | 软键盘：位置2 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement2 | 3746-3771 | 软键盘：位置2 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime2 | 3774-3799 | 软键盘（整数）：位置2 校正次数；误调了 KillfocusRefineTime1 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime2 | 3801-3826 | 软键盘（整数）：位置2 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement3 | 3830-3855 | 软键盘：位置3 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement3 | 3857-3882 | 软键盘：位置3 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement3 | 3884-3909 | 软键盘：位置3 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement3 | 3911-3936 | 软键盘：位置3 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement3 | 3938-3963 | 软键盘：位置3 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement3 | 3967-3992 | 软键盘：位置3 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime3 | 3995-4020 | 软键盘（整数）：位置3 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime3 | 4022-4047 | 软键盘（整数）：位置3 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement4 | 4052-4077 | 软键盘：位置4 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement4 | 4079-4104 | 软键盘：位置4 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement4 | 4106-4131 | 软键盘：位置4 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement4 | 4133-4158 | 软键盘：位置4 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement4 | 4160-4185 | 软键盘：位置4 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement4 | 4189-4214 | 软键盘：位置4 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime4 | 4217-4242 | 软键盘（整数）：位置4 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime4 | 4244-4269 | 软键盘（整数）：位置4 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement5 | 4273-4298 | 软键盘：位置5 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement5 | 4300-4325 | 软键盘：位置5 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement5 | 4327-4352 | 软键盘：位置5 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement5 | 4354-4379 | 软键盘：位置5 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement5 | 4381-4406 | 软键盘：位置5 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement5 | 4410-4435 | 软键盘：位置5 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime5 | 4438-4463 | 软键盘（整数）：位置5 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime5 | 4465-4490 | 软键盘（整数）：位置5 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement6 | 4496-4521 | 软键盘：位置6 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement6 | 4523-4548 | 软键盘：位置6 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement6 | 4550-4575 | 软键盘：位置6 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement6 | 4577-4602 | 软键盘：位置6 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement6 | 4604-4629 | 软键盘：位置6 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement6 | 4633-4658 | 软键盘：位置6 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime6 | 4661-4686 | 软键盘（整数）：位置6 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime6 | 4688-4713 | 软键盘（整数）：位置6 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement7 | 4717-4742 | 软键盘：位置7 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement7 | 4744-4769 | 软键盘：位置7 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement7 | 4771-4796 | 软键盘：位置7 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement7 | 4798-4823 | 软键盘：位置7 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement7 | 4825-4850 | 软键盘：位置7 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement7 | 4854-4879 | 软键盘：位置7 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime7 | 4882-4907 | 软键盘（整数）：位置7 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime7 | 4909-4934 | 软键盘（整数）：位置7 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement8 | 4936-4961 | 软键盘：位置8 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement8 | 4963-4988 | 软键盘：位置8 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement8 | 4990-5015 | 软键盘：位置8 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement8 | 5017-5042 | 软键盘：位置8 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement8 | 5044-5069 | 软键盘：位置8 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement8 | 5071-5096 | 软键盘：位置8 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime8 | 5098-5123 | 软键盘（整数）：位置8 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime8 | 5125-5150 | 软键盘（整数）：位置8 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement9 | 5155-5180 | 软键盘：位置9 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement9 | 5182-5207 | 软键盘：位置9 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement9 | 5209-5234 | 软键盘：位置9 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement9 | 5236-5261 | 软键盘：位置9 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement9 | 5263-5288 | 软键盘：位置9 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement9 | 5290-5315 | 软键盘：位置9 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime9 | 5317-5342 | 软键盘（整数）：位置9 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime9 | 5344-5369 | 软键盘（整数）：位置9 搜索延迟 |
| CDlgSysKindCalibSetting::OnSetfocusEditXAxisMovement10 | 5374-5399 | 软键盘：位置10 平台X 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditYAxisMovement10 | 5401-5426 | 软键盘：位置10 平台Y 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditDAxisMovement10 | 5428-5453 | 软键盘：位置10 平台θ 移动量（小数键盘），记日志后调同名 KillFocus |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraXAxisMovement10 | 5455-5480 | 软键盘：位置10 相机X 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditCameraYAxisMovement10 | 5482-5507 | 软键盘：位置10 相机Y 移动量 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineDAxisMovement10 | 5509-5534 | 软键盘：位置10 校正角度 |
| CDlgSysKindCalibSetting::OnSetfocusEditRefineTime10 | 5536-5561 | 软键盘（整数）：位置10 校正次数 |
| CDlgSysKindCalibSetting::OnSetfocusEditSearchDelayTime10 | 5563-5588 | 软键盘（整数）：位置10 搜索延迟 |
| CDlgSysKindCalibSetting::OnBnClickedBtnCopyCalibDataFa | 5592-5638 | 大品种拷贝：单工位调 CopyCalibJobFaFunc；开多工位一键时逐工位调 MulitWSCopyCalibJobFaFunc |
| CDlgSysKindCalibSetting::OnBnClickedBtnCopyCalibData | 5640-5703 | 小品种拷贝：内存检查后 CopyCalibData |
| CDlgSysKindCalibSetting::CopyCalibData | 5705-5865 | 产品级标定拷贝：CopyItem + 逐位置复制标定模板 + 按加载模式释放内存 |
| CDlgSysKindCalibSetting::OnCbnSelchangeComboCalibSrc | 5868-5879 | 记录小品种拷贝源变化 |
| CDlgSysKindCalibSetting::OnCbnSelchangeComboCalibSrcFa | 5881-5906 | 按源大品种重填源小品种下拉，选第 0 项 |
| CDlgSysKindCalibSetting::OnCbnSelchangeComboCalibDst | 5908-5920 | 记录小品种拷贝目标变化 |
| CDlgSysKindCalibSetting::OnCbnSelchangeComboCalibDstFa | 5922-5945 | 按目标大品种重填目标小品种下拉 |
| CDlgSysKindCalibSetting::OnBnClickedBtnCopyPattern | 5947-6055 | 位置间复制：把源位置的模板、标定参数和标定结果（含扩展）复制到勾选位置 |
| CDlgSysKindCalibSetting::PreTranslateMessage | 6058-6067 | 屏蔽 Alt+F4 / Esc / Enter |
| CDlgSysKindCalibSetting::OnDblclkStaticPos0 | 6070-6073 | 双击「位置1」标签→ShowCalibratedResult(0) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos1 | 6075-6078 | 双击「位置2」标签→ShowCalibratedResult(1) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos2 | 6080-6083 | 双击「位置3」标签→ShowCalibratedResult(2) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos3 | 6085-6088 | 双击「位置4」标签→ShowCalibratedResult(3) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos4 | 6090-6093 | 双击「位置5」标签→ShowCalibratedResult(4) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos5 | 6095-6098 | 双击「位置6」标签→ShowCalibratedResult(5) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos6 | 6100-6103 | 双击「位置7」标签→ShowCalibratedResult(6) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos7 | 6105-6108 | 双击「位置8」标签→ShowCalibratedResult(7) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos8 | 6110-6113 | 双击「位置9」标签→ShowCalibratedResult(8) |
| CDlgSysKindCalibSetting::OnDblclkStaticPos9 | 6115-6118 | 双击「位置10」标签→ShowCalibratedResult(9) |
| CDlgSysKindCalibSetting::GetCalibratedResultDetailDescription | 6120-6919 | （static）生成某位置标定结果文本：H/H1/H2、畸变系数、基准坐标、轴位、质量判据 |
| CDlgSysKindCalibSetting::ShowCalibratedResult_Original | 6921-7349 | 旧版结果弹窗（含 2×2 矩阵；无调用，死代码） |
| CDlgSysKindCalibSetting::ShowCalibratedResult | 7350-7415 | 结果弹窗；XYD 类平台可进入 CDlgCalibResult，否则可弹 CDlgCalibrateEvaluate |
| CDlgSysKindCalibSetting::OnBnClickedRadioPosChange | 7417-7430 | 记录「被复制位置」radio 变化（字符串表只有 8 项） |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos1 | 7434-7447 | 记录复制目标「位置1」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos2 | 7450-7463 | 记录复制目标「位置2」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos3 | 7466-7479 | 记录复制目标「位置3」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos4 | 7482-7495 | 记录复制目标「位置4」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos5 | 7498-7511 | 记录复制目标「位置5」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos6 | 7514-7527 | 记录复制目标「位置6」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos7 | 7530-7543 | 记录复制目标「位置7」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos8 | 7546-7559 | 记录复制目标「位置8」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos9 | 7561-7574 | 记录复制目标「位置9」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedCheckPos10 | 7576-7589 | 记录复制目标「位置10」勾选变化 |
| CDlgSysKindCalibSetting::OnBnClickedBtnDmcodeSetting | 7593-7645 | 二维码参数：先切换各位置的二维码曝光，弹 CDlgCalibTargetDmcodeParam，关闭后恢复相机曝光 |
| CDlgSysKindCalibSetting::OnCbnSelchangeComboHDof | 7647-7651 | 空函数 |
| CDlgSysKindCalibSetting::OnCbnSelchangeCmbCalibmode | 7653-7693 | 标定方式切换：切换二维码按钮和全局计算位置控件的显隐，重排布局 |
| CDlgSysKindCalibSetting::DistorCorrImage | 7695-7816 | 畸变校正：弹 CDlgDistorCorrImage，回写参数与结果（可复制到其它位置），可存图与 CSV |
| CDlgSysKindCalibSetting::SaveCSVFile | 7819-7854 | 追加写 DistorReslut.csv（首次写表头） |
| CDlgSysKindCalibSetting::SaveCalibSearchImage | 7857-7873 | 以时间戳为前缀存 bmp |
| CDlgSysKindCalibSetting::CreateMultipleDirectory | 7884-7918 | 逐级 CreateDirectory |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex1 | 7920-7924 | 畸变校正按钮→DistorCorrImage(0) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex2 | 7927-7931 | 畸变校正按钮→DistorCorrImage(1) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex3 | 7934-7938 | 畸变校正按钮→DistorCorrImage(2) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex4 | 7941-7945 | 畸变校正按钮→DistorCorrImage(3) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex5 | 7948-7952 | 畸变校正按钮→DistorCorrImage(4) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex6 | 7955-7959 | 畸变校正按钮→DistorCorrImage(5) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex7 | 7962-7966 | 畸变校正按钮→DistorCorrImage(6) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex8 | 7969-7973 | 畸变校正按钮→DistorCorrImage(7) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex9 | 7975-7979 | 畸变校正按钮→DistorCorrImage(8) |
| CDlgSysKindCalibSetting::OnBnClickedBtnDistorcorrIndex10 | 7981-7985 | 畸变校正按钮→DistorCorrImage(9) |
| CDlgSysKindCalibSetting::ClipMouseCursor | 7987-8005 | 拷贝期间把鼠标锁在 1×1 像素内，防止误操作 |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex1 | 8007-8020 | 位置1 畸变启用勾选→按钮可用（受 m_bEnableXYD 控制） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex2 | 8023-8035 | 位置2 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex3 | 8038-8050 | 位置3 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex4 | 8053-8065 | 位置4 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex5 | 8068-8080 | 位置5 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex6 | 8083-8095 | 位置6 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex7 | 8098-8110 | 位置7 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex8 | 8113-8125 | 位置8 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex9 | 8127-8139 | 位置9 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedCheckDistorcorrIndex10 | 8141-8153 | 位置10 畸变启用勾选→按钮可用（恒 TRUE） |
| CDlgSysKindCalibSetting::OnBnClickedChkWholeCalibCacuPos | 8156-8168 | 全局二维码「指定计算位置」勾选→位置下拉可用 |
| CDlgSysKindCalibSetting::IsStringPositiveNumerical | 8171-8193 | 非负小数串校验：只允许数字、小数点、首位 + |
| CDlgSysKindCalibSetting::IsStringPositiveIntNumerical | 8195-8217 | 非负整数串校验：只允许数字、首位 + |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement1 | 8219-8235 | 校验位置1 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement2 | 8237-8253 | 校验位置2 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement3 | 8255-8271 | 校验位置3 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement4 | 8273-8289 | 校验位置4 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement5 | 8291-8307 | 校验位置5 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement6 | 8309-8325 | 校验位置6 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement7 | 8327-8343 | 校验位置7 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement8 | 8345-8361 | 校验位置8 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement9 | 8363-8379 | 校验位置9 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditXAxisMovement10 | 8381-8397 | 校验位置10 平台X：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement1 | 8400-8416 | 校验位置1 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement2 | 8418-8434 | 校验位置2 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement3 | 8436-8452 | 校验位置3 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement4 | 8454-8470 | 校验位置4 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement5 | 8472-8488 | 校验位置5 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement6 | 8490-8506 | 校验位置6 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement7 | 8508-8524 | 校验位置7 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement8 | 8526-8542 | 校验位置8 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement9 | 8544-8560 | 校验位置9 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditYAxisMovement10 | 8562-8578 | 校验位置10 平台Y：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement1 | 8581-8597 | 校验位置1 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement2 | 8600-8616 | 校验位置2 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement3 | 8618-8634 | 校验位置3 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement4 | 8636-8652 | 校验位置4 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement5 | 8654-8670 | 校验位置5 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement6 | 8672-8688 | 校验位置6 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement7 | 8690-8706 | 校验位置7 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement8 | 8708-8724 | 校验位置8 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement9 | 8726-8742 | 校验位置9 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditDAxisMovement10 | 8744-8760 | 校验位置10 平台D：非负小数→%.3f，否则回滚 |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement1 | 8763-8779 | 校验位置1 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement2 | 8781-8797 | 校验位置2 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement3 | 8799-8815 | 校验位置3 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement4 | 8817-8833 | 校验位置4 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement5 | 8835-8851 | 校验位置5 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement6 | 8853-8869 | 校验位置6 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement7 | 8871-8887 | 校验位置7 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement8 | 8889-8905 | 校验位置8 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement9 | 8907-8923 | 校验位置9 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineAxisDMovement10 | 8925-8941 | 校验位置10 校正角度：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime1 | 8943-8959 | 校验位置1 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime2 | 8961-8977 | 校验位置2 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime3 | 8979-8995 | 校验位置3 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime4 | 8997-9013 | 校验位置4 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime5 | 9015-9031 | 校验位置5 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime6 | 9033-9049 | 校验位置6 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime7 | 9051-9067 | 校验位置7 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime8 | 9069-9085 | 校验位置8 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime9 | 9087-9103 | 校验位置9 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditRefineTime10 | 9105-9121 | 校验位置10 校正次数：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement1 | 9124-9140 | 校验位置1 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement2 | 9142-9158 | 校验位置2 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement3 | 9160-9176 | 校验位置3 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement4 | 9178-9194 | 校验位置4 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement5 | 9196-9212 | 校验位置5 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement6 | 9214-9230 | 校验位置6 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement7 | 9232-9248 | 校验位置7 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement8 | 9250-9266 | 校验位置8 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement9 | 9268-9284 | 校验位置9 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraXAxisMovement10 | 9286-9302 | 校验位置10 相机X：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement1 | 9305-9321 | 校验位置1 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement2 | 9323-9339 | 校验位置2 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement3 | 9341-9357 | 校验位置3 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement4 | 9359-9375 | 校验位置4 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement5 | 9377-9393 | 校验位置5 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement6 | 9395-9411 | 校验位置6 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement7 | 9413-9429 | 校验位置7 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement8 | 9431-9447 | 校验位置8 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement9 | 9449-9465 | 校验位置9 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditCameraYAxisMovement10 | 9467-9483 | 校验位置10 相机Y：非负小数→%.3f |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime1 | 9485-9501 | 校验位置1 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime2 | 9503-9519 | 校验位置2 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime3 | 9521-9537 | 校验位置3 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime4 | 9539-9555 | 校验位置4 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime5 | 9557-9573 | 校验位置5 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime6 | 9575-9591 | 校验位置6 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime7 | 9593-9609 | 校验位置7 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime8 | 9611-9627 | 校验位置8 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime9 | 9629-9645 | 校验位置9 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::OnEnKillfocusEditSearchDelayTime10 | 9647-9663 | 校验位置10 搜索延迟：非负整数→%d |
| CDlgSysKindCalibSetting::LoadSearchToolInfo | 9665-9690 | 从 JobCalibs\%03d 重载前一产品的标定模板 |
| CDlgSysKindCalibSetting::SetGroupBoxStatus | 9692-9729 | 按分组框矩形批量显隐子控件（无调用，死代码） |
| CDlgSysKindCalibSetting::UpdateDlgByAuthorize | 9731-9767 | 读权限树：「XYD 步长」「拷贝标定」「标定产品列表」三项的显隐/可用 |
| CDlgSysKindCalibSetting::OnNMCustomdrawListProductFa | 9769-9809 | 选中行白字蓝底 (49,106,197) |
| CDlgSysKindCalibSetting::OnNMCustomdrawListProduct | 9812-9852 | 同上（小品种列表） |
| CDlgSysKindCalibSetting::OnNMRClickListProductFa | 9855-9870 | 右键后恢复当前大品种的选中 |
| CDlgSysKindCalibSetting::OnNMRClickListProduct | 9873-9888 | 右键后恢复选中（误用了大品种列表控件） |
| CDlgSysKindCalibSetting::MulitWS_CopyCalibData | 9890-10030 | 多工位版产品标定拷贝：拷贝后立即落盘标定和模板（不可撤销） |
| CDlgSysKindCalibSetting::CopyCalibJobFaFunc | 10032-10090 | 大品种拷贝：按源小品种数逐个 CopyCalibData，带内存/磁盘检查 |
| CDlgSysKindCalibSetting::MulitWSCopyCalibJobFaFunc | 10092-10137 | 多工位大品种拷贝：按 min(源, 目标) 小品种数逐个 MulitWS_CopyCalibData |
| CDlgSysKindCalibSetting::UpdateViewLayout | 10140-10415 | 用 CHorizontalLayout/CVerticalLayout 重建整页布局（纯布局） |
| CDlgSysKindCalibSetting::OnBnClickedBtnCopyOtherWsCalib | 10498-10512 | 弹 CDlgCopyOtherWSCalibInfo（从其它工位拷贝标定） |

> 重复族的一致性已用脚本做归一化比对（把编号替换成 N 后比较函数体）：80 个 SetFocus、70 个 KillFocus、10 个双击、10 个畸变按钮的函数体完全同构；只有两处偏差，见「疑点」第 6、7 条。

## 工作原理

### 1. 数据模型、索引与持久化
- 每个工位一个 `CTotalCalibData`（OnInitDialog 中按 `m_vpVisionASM[i]->GetTotalCalibData()` 收集，640-653）。产品用**全局索引** nProd 表示，通过 `GetDlgCalibIndex(nProd, Fa, Chd)` / `GetCalibIndex(Fa, Chd)` 与「大品种 Fa / 小品种 Chd」互换（例如 677、1383、1388）。
- `CCalibData`（一个标定产品）在本页用到这些字段：
  - 产品级：`CalibMarkPatternMode`、`CalibHomographyDOF`、`WholeCalibCacuPos`、`WholeCalibCacuPosEnable`；
  - `m_vpCalibrateParam[pos]`（每位置一份 `CCalibrateParam`）；
  - `m_vpCalibratedInfo[pos + ex·N]`（标定结果，N = 位置数，ex = 扩展号，0 表示主标定）；
  - `m_vvpCalibObjectSearchToolRepo`（标定 Mark 模板，候选数 `CALIBOBJECTCANDIDATENUM`=1，vsAlignToolDef.h:26）。
- 落盘函数是 `vcBaseVisionAlign::SaveCalibDataInfo(nProd)`（vsBaseVisionAlign.cpp:20446 起），XML 根节点为 `JobCalibConfig`，键名如下：
  - 产品级：`CalibMarkPatternMode`、`CalibHomographyDOF`、`WholeCalibCacuPos`、`WholeCalibCacuPosEnable`（20491-20494）；
  - 每位置：`CalibParam/CalibParam%d/` 下有
    - `PlatMove/{DX,DY,DD}`、`CamMove/{DX,DY}`；
    - `PlatCalibRefineTime`、`PlatCalibRefineMoveD`、`SearchDelayTime`；
    - `DistorCorrParam/{TileX,TileY,EnableOutPoints,Thre,IsEnableDisCor}`；
    - `CalibMarkPatternMode`（20496-20606）。
- 模板目录为 `<exe目录><m_strPlatformDetailSavePath>\JobCalibs\%03d`，其中 %03d = 全局产品索引 + 1（2035-2037、9680-9682）。

### 2. 每位置参数（位置 k = 1..10，`MAXPOSNUM`=10，只显示前 `m_nPositionNum` 个）

| 界面名（日志用词） | 控件（位置1；位置k = 位置1 + 16·(k-1)） | CCalibrateParam 字段 / XML | 含义 / 单位 | 构造缺省 | 校验 / 显示 |
|---|---|---|---|---|---|
| 平台X移动 | IDC_EDIT_X_AXIS_MOVEMENT1=28001 | m_dPlatformCalibMovement.m_dPosX / PlatMove/DX | 标定时平台 X 轴步长 mm | 0.5 | 非负小数，%.3f |
| 平台Y移动 | …Y_AXIS_MOVEMENT1=28003 | .m_dPosY / PlatMove/DY | 平台 Y 步长 mm | 0.5 | 同上 |
| 平台θ移动 | …D_AXIS_MOVEMENT1=28005 | .m_dAngle / PlatMove/DD | 平台 θ 步长（度） | 0.5 | 同上 |
| 相机X移动 | …CAMERA_X_AXIS_MOVEMENT1=28007 | m_dCameraCalibMovement.m_dPosX / CamMove/DX | 相机独立轴 X 步长 | 0.5 | 同上 |
| 相机Y移动 | …CAMERA_Y_AXIS_MOVEMENT1=28009 | .m_dPosY / CamMove/DY | 相机 Y 步长（保存时 m_dAngle 强制为 0，1305） | 0.5 | 同上 |
| 校正角度 | …REFINE_AXIS_D_MOVEMENT1=28013 | m_dPlatformCalibRefineMoveD / PlatCalibRefineMoveD | 求精时 D 方向移动量（度） | 0.5 | 同上 |
| 校正次数 | …REFINE_TIME1=28015 | m_nPlatformCalibRefineTime / PlatCalibRefineTime | 求精次数（注释：不是移动次数） | 0 | 非负整数，%d |
| 搜索延迟 | …SEARCH_DELAY_TIME1=28011 | m_nSearchDelayTime / SearchDelayTime | 平台到位后延时多少 ms 再拍照搜索 | 30 | 非负整数，%d |
| 畸变校正（勾选） | IDC_CHECK_DISTORCORR_INDEX1+i | m_nEnableDisCor / IsEnableDisCor | 是否对该位置启用畸变校正 | 0 | — |
| （隐藏，只经畸变对话框） | — | m_dTileX / m_dTileY / m_bOutPoints / m_iThre | 棋盘格 X/Y 格长、是否启用外围点、校正强度 | — | 由 CDlgDistorCorrImage 决定 |

- 依据：构造缺省 44-133；DDX 210-299；保存 1298-1317；读入 1492-1518。字段注释见 vsAlignToolParam.h:69-91。
- 资源 ID 布局：每个位置 16 个 ID。位置 1 的块内顺序是「延时 +10/+11、校正角度 +12/+13、校正次数 +14/+15」，位置 2 起是「校正角度 +10/+11、校正次数 +12/+13、延时 +14/+15」（resource.h:5168-5199）。因此 UpdateViewLayout 要对 i==0 单独处理（10233-10260）。MoveDlgItem 用 `IDC_STATIC_AXIS_X1 + 16·i + j`（j<16）整块显隐（1168-1172）。
- 转换规则：
  - 保存：`atof`/`atoi` 直接解析编辑框文本（1298-1310）。
  - 读入：用 `%.3f`/`%d` 格式化（1493-1511）。
  - 所以经界面往返后，存盘值是 3 位小数。

### 3. 产品级参数
- **标定方式** `IDC_CMB_CALIBMODE`：下拉项的下标就是 `CalibMarkPatternMode` 的枚举值（vsAlignToolParam.h:20-29）：
  - 0 模板(自动) = eTraditionalCalib
  - 1 二维码(自动) = eCalibUseDmCode
  - 2 全局二维码(自动) = eWholeDmcodeBoardCalib
  - 3 二维码(手动) = eCalibManualUseDmCode
  - 4 棋盘格(手动) = eCalibManualUseBoard
- 下拉项的可选范围（InitDlgItem 719-754，源码注释为「10位置分离，不支持对象二维码标定」）：
  - 目标/对象相机分离（`m_bTargetObjectCamSeparate`）且位置数 ∈ {2,4,6,8}：5 项；
  - 不分离且位置数 < 4：5 项；
  - 其它情况：只有 0–2。
- 保存时，同一个模式既写进产品级字段，也写进每个位置的 CCalibrateParam（1283、1319）。读入时先按产品级设置下拉（1405），再在逐位置循环里被每个位置的值覆盖（1521），所以**最终显示的是最后一个位置的模式**。
- **二维码参数按钮** `IDC_BTN_DMCODE_SETTING`：模式 ∈ {1,2,3} 时显示（1439-1451、7658-7667）。
- **全局二维码计算位置**（只在模式 2 下显示，1453-1479、7669-7691）：
  - 勾选框 `IDC_CHK_WHOLE_CALIB_CACU_POS` ↔ `m_bEnableWholeCalibCacuPos` ↔ `WholeCalibCacuPosEnable`；
  - 下拉 `IDC_COMBO_WHOLE_CALIB_POS` 列出「位置1..N」（字符串资源 `IDS_STR_POS_1+i`），选中项的 0 基下标 ↔ `WholeCalibCacuPos`；
  - 勾选后下拉才可用（8156-8168）。
- **标定算法（H 自由度）** `IDC_COMBO_H_DOF`：0 eAuto、1 eScaleRotate、2 eScaleXYRotateXY、3 eProject（svHomography.h:9-16；枚举 4 eScaleRotateMirror 界面不提供），763-766。下拉变化回调是空函数（7647）。显示条件中的 `bPlatformType` 恒为真（见疑点 1），所以只受 XYD 权限控制。

### 4. 显隐、权限与相机平台类型
- `UpdateDlgByAuthorize`（9731-9767）读权限树三项（vsVisionAlignDef.h:2404-2406）：
  - `eCalibrateAuthorize_XYDMove` → `m_bShowXYD/m_bEnableXYD`：参数区、模板窗、畸变控件、标定方式、H 自由度；
  - `eCalibrateAuthorize_CopyCalib` → 拷贝区；
  - `eCalibrateAuthorize_CalibList` → 产品列表。
  - 二维码相关的权限行已注释，`m_bShowDmCodeSet/m_bEnableDmCodeSet` 恒为 true。
- 相机轴编辑框的可用性按 `m_eCamPlatformType` 决定（1174-1201）：

| 相机平台类型 | 相机X | 相机Y |
|---|---|---|
| SepFix | 禁用 | 禁用 |
| SepX | 可用（恒 TRUE） | 禁用 |
| SepXY | 受 XYD 权限控制 | 受 XYD 权限控制 |
| ShareX | 受 XYD 权限控制 | 禁用 |

- 畸变按钮可用 = XYD 权限 && 该位置已启用畸变（1203-1225、1519）。
- 大小品种 `m_bProductFaChd`：关闭时隐藏小品种列表和小品种拷贝控件，并把大品种拷贝按钮改用小品种按钮的文字（1089-1136）。
- **拷贝目标恒为当前产品**：目标大品种下拉被禁用（1050），目标小品种下拉被禁用并选中当前小品种（1757-1762）。
- 产品列表显示格式为 `%03d|名称`（1398-1399、1708-1715）。

### 5. 标定 Mark 模板管理（按钮/菜单 → 真实动作）
- **显示**：取 `GetRepoCalibObjectSearchTool(prod, pos, 0)` 的 `GetPatternImage`。只有当该工具类型在「显示定位工具」表 `GetDlgSearchToolData().m_mapDlgSearchToolInfo[type].second.second` 中被勾选时才显示（1582-1597、1876-1915）。
- **双击模板窗**（2488-2617）：
  1. 若该位置原本没有工具、且 `IsDiskUsedRateWarning(exe目录)` 为真：弹「磁盘…无法新建模板！」，并设置 `SetErrCodeCmd(-2)`、`SetErrCodeType(eSysDiskUsedRateWarning)`、`SetErrCodeProc(盘符+提示)`。
  2. 否则打开 `CDlgSearch`：`m_nModeType = eCalibObjectModel`，标题为 `IDS_STR_POS_CANDIDATE_NAME(pos+1, 0, 类型名)`。
  3. 点 OK 后 `SetRepoCalibObjectSearchTool(prod, pos, 0, tool)`，置 `m_bProdPatternChanged`，并调 `CProductData::SetCalibObjectSearchToolChanged(TRUE, pos, 0)`（之后保存时据此写盘）。
- **右键菜单 1「清空定位工具」**：确认后调 `DeleteRepoCalibObjectSearchTool`（2218-2274）。
- **右键菜单 2「拷贝定位工具到…」**：通过 `CDlgSearchToolCopyPos` 选目标位置、候选和模型类型，再由 `CDlgSysKind::ExeCopyPatternFunc` 执行；目标类型不是标定模型时，改去标记 AlignView 的模板改动（2277-2338）。
- **右键菜单 3「获取模板库定位工具」**：依次检查内存告警、磁盘告警（同双击的错误码），再从 `CDlgSearchToolModelLibrary` 取工具和图像（2341-2485）。

### 6. 位置间复制（「复制模板」按钮，5947-6055）
1. 先 `UpdateData(TRUE)` + `UpdateDlgData(TRUE)` 提交界面。
2. 源位置 = radio 选中项 `m_nRadioPosIndex`。
3. 对每个被勾选、且不等于源位置的 i（i < 位置数）：
   - 若系统内存告警则中止；
   - 删除位置 i 的模板，并设为源位置的工具；
   - `*m_vpCalibrateParam[i] = *m_vpCalibrateParam[src]`：**连移动量、延时等参数也一并覆盖**；
   - `*m_vpCalibratedInfo[i] = *[src]`：**连标定结果（H 矩阵等）也复制**；启用多标定扩展时，还复制 `i + N·(ex+1)`（ex < `m_nMultiCalibExtensionMaxNum`）；
   - 置 `m_bProdPatternChanged`、`m_bCopyChanged`，以及 `SetCalibObjectSearchToolChanged(TRUE, i, 0)`。
4. 最后 `UpdateDlgData(FALSE)` 刷新界面。

### 7. 产品间标定拷贝
- **CopyCalibData(src, dst)**（5705-5865），单工位、在内存中完成：
  1. 若 src、dst 有负数或二者相等，直接返回。
  2. 若 src 是当前产品且有改动，先 `SavePrevProduct`。
  3. 若 src 不是当前产品，先 `InitCalibObjectSearchToolRepository(src)` 把它的模板加载进来。
  4. 删除 dst 的工具，`CopyItem(src, dst)`，置 `m_bCopyChanged`，再 `ResetObjectSearchTools`。
  5. 逐位置、逐候选 `SetRepoCalibObjectSearchTool(dst, i, j, src 的工具)`；`SetCalibObjectSearchToolChanged(true)`；`m_bCalibObjectSearchToolInited=TRUE`。
  6. 按加载模式释放内存（见 §8）。
  7. 若 dst 是当前产品，刷新界面。
  - 这一步**不立即写盘**：要等 OK 或切换产品时的 `SavePrevProduct`。AlignView 的「产品拷贝」也会调用它，随后再用 `CopyCalibXMLDataFile` 复制 XML 文件（DlgSysKindAlignView.cpp:4790-4803）。
- **小品种拷贝按钮**（5640-5703）：系统内存告警，且不处于两种「只加载单产品」模式时，要求 src、dst 的 `ProductSearchToolLoadState` 都为真，否则弹「内存不足」并返回。拷贝期间用 `IDC_STATICPRODUCTCHANGE` 显示提示，并用 `ClipMouseCursor` 锁定鼠标。
- **大品种拷贝**（5592-5638）：
  - 若 `m_SysOptionConfig.m_bEnableMulitWS` 为假：`CopyCalibJobFaFunc`，按**源**小品种数循环（10062），每步先做 `CheckMemUseRateWarning(dst)` 和 `CheckDiskUseRateWarning`，任一告警就中止。
  - 若为真：对**每个工位**调 `MulitWSCopyCalibJobFaFunc`，按 min(源, 目标) 小品种数循环（10112）。其中 `MulitWS_CopyCalibData` 在 CopyItem 后**立即** `SaveCalibDataInfo(dst)`，并立即 `SaveCalibObjectSearchToolRepository(dst)`，注释写明「多工位拷贝不支持不保存退出」（9948-9990）。
- **从其它工位拷贝**：弹 `CDlgCopyOtherWSCalibInfo`，传入 `m_nCurWs`（10498-10512）。

### 8. 切换产品 / 保存 / 取消 的状态机
- 5 个改动标志：`m_bProdPatternChanged`、`m_bProdNameChanged`、`m_bProdNewCreate`、`m_bCalibInfoChanged`、`m_bCopyChanged`。`IsProductChanged` 在任一标志为真时返回 TRUE；否则读前一产品，把下拉值、全局计算位置、每个位置的全部字段与已存值逐一做 `!=` 比较（1793-1873）。
- **真正的切换入口**是 `CDlgSysKindAlignView::SetCurProductIndex`（DlgSysKindAlignView.cpp:3526-3642），它依次调用本页的：
  1. 设置 `m_nCurProductIdx`；
  2. `SetProductChangeTipInfoStart`；
  3. `IsProductChanged`；
  4. `FreePreProductMem`；
  5. `SetCurProductInfo`；
  6. `UpdateDlgData(FALSE)`；
  7. `UpdateProductListDisplay`。
  - 本页自带的 `SetCurProductIndex`（2758）已无人调用。
- **UpdateDlgData(FALSE)**（1325-1603）：
  - 把当前索引钳位到 [0, count-1]。
  - 若工位没有产品：用 `CCalibData(platformInfo)` 新建一个，`SetCalibIndex(0,0,0)`，立即 `SaveTotalCalibDataInfo(FALSE)` + `SaveCalibDataInfo(0)`，并置 `m_bProdNewCreate`。
  - 若启用大小品种、且「只加载单个大品种」开启而「只加载单产品」关闭：先对同一大品种下的其它小品种执行 `UpdateVisionASMTool(idx, TRUE, FALSE)`，再加载当前产品。
- **SavePrevProduct**（1941-2018）：
  1. 把界面值写回 `m_nPrevProductIdx`；
  2. 对该产品所在大品种的**全部**小品种调 `SaveCalibDataInfo`（避免大品种拷贝后有未保存的）；
  3. 调 `SaveTotalCalibDataInfo(FALSE)`，失败则弹「保存数据失败,请确保标定名称正确！」并再试一次；
  4. 清空旧名称。
- **OnMyOK**：有改动则 SavePrevProduct（失败弹 `IDS_MB_FAIL_TO_SAVE_PRODUCT` 并返回 FALSE），否则只保存总表（2972-3006）。
- **OnMyCancel**：
  - 弹「是否保存」（MB_YESNO）：选「是」则保存；选「否」则还原名称，并在 `m_bCalibInfoChanged` 时执行 `LoadCalibDataInfo(prev, 旧名)`。
  - 若 AlignView 的当前产品 ≠ 旧产品，按加载模式释放内存（3114-3234）。
- **CancelProductChange / RestoreProductModify**（AlignView 取消时调用）：
  - 拷贝或改名过：对该大品种全部小品种调 `LoadCalibDataInfo`，再 `LoadTotalCalibName`；
  - `m_bCalibInfoChanged`：重载标定后信息；
  - 清标志；当前索引回到 `m_nOldProductIdx`；
  - Restore 还会额外调 `LoadSearchToolInfo` 重载模板（3009-3111、2069-2118）。
- **内存释放策略**（FreePreProductMem 2120-2170、CopyCalibData 5823-5852）：
  - `m_bLoadSingleProductSearchToolEnable`：只保留当前产品的标定工具，其余 `DeleteObjectSearchTools`；
  - 否则若启用大小品种且 `m_bLoadSingleProductSearchToolEnableFaChd`：大品种变化时，释放其它所有大品种下全部小品种的工具。

### 9. 标定结果文本与质量判据（GetCalibratedResultDetailDescription 6120-6919）
1. **矩阵**：
   - 系统当前标定方式 ≠ 全局二维码：输出 H（3×3，图像→平台，h0..h8，`%.6f`）。
   - 否则输出 H1（图像→靶标）、H2（靶标→平台）、H（图像→平台）。
   - 矩阵初值为单位阵（6171-6189）。
2. **畸变**：该位置启用畸变时输出 15 个系数 p0..p14，再输出 RMS（标签写作 p15）（6249-6272）。
3. **基准值**：基准平台坐标 `MarkPlatformCoordPos(X,Y)`、基准图像坐标 `MarkImgCoordPos`、平台轴位置 X/Y/D（6276-6293）。
4. **相机轴**：相机平台类型为 SepXY/SepX/ShareX 时，追加相机小轴、大轴的基准轴位置；还追加对位工具记录的实时轴位置。分离模式下 pos ≥ N/2 取目标相机，否则取对象相机（6297-6366）。
5. **质量判据**（只作为提示文字，不自动判定是否合格）：
   - **分离、pos ≥ N/2，且** `m_eTarAutoCalibAlignMode == eAlignDefort`（目标标定），并且目标标定模式 ∈ {eSinglePatternGuanlian4Point, eDmCodeCalib, eFixCoordinateDmCodeCalib}：输出「差值(像素)」：MaxError = RefineOffset.X，外加 4 个辅助点的 (dx_i, dy_i)。阈值 **2 px**，超过建议重新关联（6376-6390）。
   - 上一条中目标标定模式为其它值时：输出比值 r = h0/h4，合格区间 **[0.95, 1.05]**（6393）。
   - 对象标定或不分离，按标定方式区分：
     - 0/1/3：输出求精前后的平台坐标差 (ΔX, ΔY)（mm），阈值 **5·h0**（即约 5 个像素对应的毫米数）；
     - 2：H1 差阈值 **5·h1[0]**，H2 差阈值 **2**；
     - 4：比值 h0/h4 ∈ [0.95, 1.05]（6404-6441、6474-6511）。
6. **多标定扩展**：`m_bEnableMultiCalibExtension` 时，对 ex = 0..MaxNum-1 读 `m_vpCalibratedInfo[pos + N·(ex+1)]`，以「扩展%d」（1 基）为标题重复以上内容。实时轴取 `m_vv*MultiEx.at(ex+1)`（6540-6915）。
7. **结果弹窗分派**（ShowCalibratedResult 7350-7415）：
   - 适用条件：不分离；或分离且（pos < N/2 且中间平台类型 ∈ {XYD, X1X2Y, XY1Y2, X1X2Y1Y2, XY, XD, YD}），或（pos ≥ N/2 且类型为 XYPD）。
   - 满足条件时：
     - 若类型 ∈ {XYD, X1X2Y, X1X2Y1Y2, XY1Y2}：弹 OK/Cancel 文本框，按 OK 进入 `CDlgCalibResult(visionASM, pos)`；
     - 否则若 `m_bIsShowCalibrateEvaluate`：弹 `CDlgCalibrateEvaluate`；
     - 否则只弹文本。
   - 不满足条件：只弹文本。
   - 标题为 `CalibratedResult%d`（1 基）。

### 10. 二维码参数按钮（7593-7645）
1. 取 `CTotalProductData` 的**对位产品**当前索引对应的 `CProductData`。
2. 对每个位置 i < GetPosNum()：若 `m_vDMcodeCalib[i].m_dShutter ≥ 0.001`，调 `SwitchToSearchShutter(i, shutter)`。
3. 弹 `CDlgCalibTargetDmcodeParam`（日志级别 5）。
4. 对话框关闭后，对每个相机 j 先 `Sleep(10)`，再 `UpdateCameraShutter(j)`，恢复环境设置中的曝光。

### 11. 畸变校正（DistorCorrImage 7695-7816）
- **对话框输入**：
  - 位置数、是否目标/对象分离；
  - `m_bCopyResult = optionInfo.m_bAutoCopyCalibData`；
  - 该位置缓存的 TileX/TileY/外围点/强度。
- **点 OK 后**：
  1. 把四个参数写回界面缓存，随 `UpdateDlgData(TRUE)`/`SavePrevProduct` 落盘。
  2. 取 ex = `Dlg.m_nCurExProductIndex`（仅在启用多标定扩展时）。
  3. 令 `m_vpCalibratedInfo[pos + ex·N]->m_result = Dlg.m_result`；`Dlg.m_vbCopyPos[k]` 为真的位置 k 同样赋值。
  4. 调 `SetCurCalibratedInfo` + `SaveCalibratedInfoToCurProduct`，结果立即生效。
  5. 置 `m_bProdPatternChanged`。
- **`m_bSaveCalibData` 为真时的数据记录**：
  - 目录：`<DataRecordDirectory>\CalibRecordData\ProdcutIndex%d\DistorCorr\Ex%d`（产品索引 0 基；拼写原样）。
  - 图像：`YYYYMMDD_HH_MM_SS_Pos%d_ImageInput.bmp` 与 `…_ImageResult.bmp`（pos 0 基）。
  - CSV `DistorReslut.csv`：表头为 `校正时间,位置,p0,…,p15,`；每行为 `YYYY-MM-DD-HH-MM-SS-mmm,pos,p0..p14,rms,`，行尾会多一个空行（7811、7850）。

### 12. 输入校验与软键盘
- **SetFocus 处理**（仅在 `m_bSysKeyboardEnabled` 时生效）：
  1. 先置 `m_bKillFocusEnabled=FALSE`，并向父窗口投递 WM_SETFOCUS，把焦点移走；
  2. X/Y/θ/相机/校正角度弹小数键盘 `ShowNumeralDotKeyBoard`，校正次数和搜索延迟弹整数键盘 `ShowNumeralKeyBoard`；
  3. 值有变化时记日志：`修改[位置k][平台X移动]由%s到%s`，级别 4；
  4. 恢复 `m_bKillFocusEnabled`，再手动调用对应的 KillFocus（3387-5588）。
- **KillFocus 处理**：
  - 小数项用 `IsStringPositiveNumerical`：只允许 0-9 和小数点，首字符可以是 `+`；**负数被拒绝**；没有上限，0 合法。通过后格式化为 `%.3f`。
  - 整数项用 `IsStringPositiveIntNumerical`，通过后格式化为 `%d`。
  - 校验失败时回滚为成员变量里的旧串（8219-9663）。

## 接口与调用关系
- **本页调用的 vcBaseVisionAlign 方法**：
  - 数据访问：GetTotalCalibData / GetTotalProuductData / GetSysPlatformInfo / GetPlatformOptionInfo；
  - 工具加载：UpdateVisionASMTool；
  - 保存与重载：SaveTotalCalibDataInfo / SaveCalibDataInfo / LoadCalibDataInfo / LoadTotalCalibName；
  - 模板仓库：Get/Set/DeleteRepoCalibObjectSearchTool / InitCalibObjectSearchToolRepository / SaveCalibObjectSearchToolRepository / ProductSearchToolLoadState；
  - 资源告警与错误码：IsSysMemoryUsedRateWarning / IsDiskUsedRateWarning / m_pSystemStatusInfo->GetDiskUsedRate / SetErrCodeCmd·Type·Proc；
  - 曝光：SwitchToSearchShutter / UpdateCameraShutter；
  - 标定结果：GetCalibMarkPatternMode / GetCalibTargetMarkPatternMode / SetCurCalibratedInfo / SaveCalibratedInfoToCurProduct；
  - 其它：GetDataRecordDirectory / GetAlignTool / GetPosNum / GetCameraNum / GetDlgSearchToolData / GetVSconfig。
- **本页弹出的对话框**：CDlgSearch、CDlgSearchToolCopyPos、CDlgSearchToolModelLibrary、CDlgCalibTargetDmcodeParam、CDlgDistorCorrImage、CDlgCalibResult、CDlgCalibrateEvaluate、CDlgCopyOtherWSCalibInfo。
- **父窗口 CDlgSysKind**：ExeCopyPatternFunc、LoadSearchTool、GetModelTypeName；以及 m_pDlgKindAlignView 的 SetCurProductIndex / CheckMemUseRateWarning / CheckDiskUseRateWarning / SetProductListSelect / m_nOldProductIdx / m_vpTotalProductData。
- **调用本页的地方**：
  - DlgSysKind.cpp：585-589 创建；943、961 显示并调 UpdateDlgPatternData；1173-1174 OnPlatformChange；1279、1328 IsProductChanged / CancelProductChange。
  - DlgSysKindAlignView.cpp：1483 SavePrevProduct；3526-3642 切换产品；3843 SetProductListSelect；3855 ResetProductChangeStatus；3861 RestoreProductModify；3995 FreePreProductMem；4176-4463 改名；4801 CopyCalibData；7379 MulitWS_CopyCalibData。
  - DlgCalibResult.cpp:160 调 GetCalibratedResultDetailDescription。
  - DlgSysKindAlignCalibTarget.cpp:1192、DlgSysKindAlignVirtualObject.cpp:1289、DlgSysKindAlignObject.cpp:1307 调 SetProdPatternChangedStatus。
- **参数的消费者（不在本分片）**：vsXYDVisionAlign.cpp、vsBaseVisionAlign.cpp、vsBaseAlignTool.cpp、vsAlignToolParam.cpp（标定执行时读取 Get*CalibMovement / RefineTime / SearchDelayTime）。

## 复刻要点
1. **参数集与缺省**：每个位置 8 个数值参数加 1 个畸变开关，缺省值为 0.5/0.5/0.5/0.5/0.5/0.5、次数 0、延时 30 ms，按位置独立保存。θ 和校正角度的单位是度，延时单位是 ms。
2. **校验规则要原样复刻**：
   - 移动量不允许负数（方向由标定算法决定）；
   - 次数和延时为非负整数；
   - 显示精度 3 位小数（%.3f）；
   - 没有上限。
3. **标定方式**的枚举值和可选范围（分离/位置数规则），H 自由度的 4 个选项，全局二维码计算位置为 0 基位置号；这些都是 XML 键 `CalibMarkPatternMode/CalibHomographyDOF/WholeCalibCacuPos(Enable)` 的取值，Quartz 读写 BetterVision 的 Job 配置时必须保持一致。
4. **复制语义**：「复制模板」会同时复制标定参数和**标定结果**（含扩展槽 pos + N·(ex+1)）。产品拷贝只在内存中完成，确认时才落盘；多工位大品种拷贝则逐工位、按 min(源,目标) 小品种数进行，并立即落盘。
5. **标定结果的索引布局**：`m_vpCalibratedInfo[pos + ex·N]`，ex=0 为主标定。畸变结果写入同一槽位的 `m_result`。
6. **质量判据提示**：像素差阈值 2 px、h0/h4 比值区间 [0.95, 1.05]、求精差阈值 5·h0（全局二维码模式下 H1 为 5·h1[0]、H2 为 2）。Quartz 的标定结果页可沿用这些判据，并升级为自动判定。
7. **文件命名**：模板目录 `JobCalibs\%03d`（1 基）；畸变记录目录 `ProdcutIndex%d\DistorCorr\Ex%d`（0 基，含拼写错误）；`DistorReslut.csv` 的列格式。若要与现场数据对接需保持原样。
8. **本页没有 PLC 交互**。与协议相关的部分（移动量怎么下发、到位后等多少毫秒再拍）在标定执行代码里，需要对照 §2 的字段名去读其它分片。

## 疑点与缺陷
1. **`bPlatformType` 恒为真**（1066-1070、1421-1425）：多个 `!=` 用 `||` 连接，结果恒为真。注释说要对 XD/YD/X/Y/XDPY 隐藏 H 自由度，实际从未隐藏。
2. **SaveSearchToolInfo 越界判断写反**（2025）：`<0 && >=count` 恒为假；而且该函数无人调用。
3. **MB_YESNO 却判断 IDCANCEL**（2778/2793、3119/3134）：取消分支不可达，用户无法取消退出或取消切换。
4. **列表行号误用**：SetCurProductIndex 用全局产品索引当小品种列表的行号（2795-2796）；OnNMRClickListProduct 用小品种行号去操作**大品种**列表（9883/9887）。
5. **标定方式下拉越界**：当下拉只有 3 项而产品存的是 3 或 4 时，`SetCurSel` 失败，`GetCurSel()` 返回 -1，保存时会写入 -1；IsProductChanged 也会一直返回 TRUE（1405、1283、1813）。
6. **OnSetfocusEditRefineTime2 调错函数**（3797）：调了 `OnEnKillfocusEditRefineTime1`，导致位置 2 的校正次数在软键盘输入后没有被校验/格式化。
7. **畸变勾选的可用性不一致**：OnBnClickedCheckDistorcorrIndex1 受 m_bEnableXYD 控制（8013），2–10 恒为 TRUE（8029 等），权限对 2–10 失效。
8. **OnBnClickedRadioPosChange 越界**：`strVal[]` 只有 8 个元素，位置 9/10 被选中时越界读取（7423-7427）。
9. **格式串缺 `%`**：ShowCalibratedResult_Original 扩展段写成 `"超过d"`（7306），后续参数错位（死代码）。
10. **日志参数顺序颠倒**（5652）：大/小品种号的参数顺序写反了。
11. **最后一个位置覆盖产品级模式**：读入时逐位置 SetCurSel，产品级的标定方式被最后一个位置的值覆盖（1521）。
12. **FreePreProductMem 忽略参数**：第一分支用的是成员 `m_nPrevProductIdx`，没有用参数 nPreProductIndex（2140）。
13. **菜单回调改写平台索引**：OnGuiDisplayMenuCustom2/3 用 AlignView 的值覆盖了 `m_nPlatformIndex`（2280、2344），属于副作用。
14. **大品种拷贝的循环次数不一致**：CopyCalibJobFaFunc 按源小品种数循环，`nDstProductNumChd` 未使用（10039-10062）；多工位版本则用 min。目标小品种不足时依赖 GetCalibIndex 返回负数来中止。
15. **相机平台为 SepX 时**，相机X 编辑框恒为可用，不受 XYD 权限控制（1183-1184）。
16. **两处模板刷新口径不一致**：UpdateDlgPatternData 不按 IsSearchToolSelected 过滤（1650），与 UpdateDlgData（1585）不同。
17. **缺空指针检查**：CopyCalibData 中 `pDstProduct->m_bCalibObjectSearchToolInited` 处（5821）；DistorCorrImage 中 `m_vpCalibratedInfo.at(...)->m_result` 处（7750、7760）；二维码按钮中 `m_vDMcodeCalib.at(i)` 未做尺寸检查（7619）。
18. **精确比较浮点**：IsProductChanged 用 `!=` 比较 `atof(界面串)` 和存储的 double；如果存储值超过 3 位小数（例如手改 XML），就会误报「已改动」（1834-1861）。
19. **校验过宽**：IsStringPositiveNumerical 接受 `"1.2.3"`、`"+"`、`"."`，atof 后变成截断值或 0（8171-8193）。
20. **结果文本的口径问题**：
    - 用的是系统**当前**标定方式 `GetCalibMarkPatternMode()`，而不是产品自身的设置（6194）；
    - 平台轴位置一律强转为 `CPlatformXYDAxisPos`（6289）；
    - ShowCalibratedResult_Original 的目标标定模式判断少了 eFixCoordinateDmCodeCalib（7081）。
21. **小问题**：CreateMultipleDirectory 只返回最后一层 CreateDirectory 的结果，目录已存在时返回 false，但返回值被忽略（7914）；`DistorReslut`、`ProdcutIndex` 两处拼写错误；CSV 每行后多一个空行。
22. **死代码**：IsStringNumerical、SaveSearchToolInfo、ShowCalibratedResult_Original、SetGroupBoxStatus、SetComboCalibCopySrc/DstIndex、本类的 SetCurProductIndex、OnCbnSelchangeComboHDof（空函数）。
