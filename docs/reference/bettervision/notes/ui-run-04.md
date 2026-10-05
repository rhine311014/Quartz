# ui-run-04 主程序入口 / 主对话框 / 运行图形层 / 布局与通用控件 / 显示变换（第 4 部分）

范围：`VisionASM10/` 下 42 个文件，共约 18 330 行，全部逐行读完（编码均为 UTF-8 BOM，没有需要转 GBK 的文件）。
核心业务文件是 `VisionASMDLG.cpp`（主窗口：启动顺序、运行/停止状态机、登录、单工位产品管理、平台布局）、`VisionAlignGui.cpp`（运行时结果图形层与**分区域补偿索引判定**）、`vsDisplayModule.cpp`（采集图像的旋转、镜像、Gamma、Bayer、形态学预处理）。其余是第三方或通用 MFC 控件（CLabel、CButtonST 主题、SplashScreen、CDynDialogEx、Layout），以及少量死代码。

---

## 覆盖清单

### DlgVisionViewShow8Pos.cpp（8 位置显示选择对话框）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgVisionViewShow8Pos::CDlgVisionViewShow8Pos | 13-18 | m_nAll8Pos=0 |
| CDlgVisionViewShow8Pos::~CDlgVisionViewShow8Pos | 20-22 | 空 |
| CDlgVisionViewShow8Pos::DoDataExchange | 24-28 | DDX_Radio(IDC_RADIO_INDEX1_8POS ↔ m_nAll8Pos) |
| CDlgVisionViewShow8Pos::OnInitDialog | 38-46 | 空 |

### DlgVisionViewShowInfo.h / .cpp（多位置显示选择面板，已编译但无人实例化）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgVisionViewShowInfo::CDlgVisionViewShowInfo | 17-32 | 指针置空，8 个单选值置 0 |
| CDlgVisionViewShowInfo::~CDlgVisionViewShowInfo | 34-41 | delete m_pMainLayout（实际永远为 NULL） |
| CDlgVisionViewShowInfo::DoDataExchange | 43-54 | 8 组 DDX_Radio（ALL_1POS…ALL_10POS） |
| (消息映射) | 57-129 | 每组「全部/单位置/组合」单选都映射到同一个 OnBnClickedRadioAllNpos |
| CDlgVisionViewShowInfo::SetVisionASMRef | 134-137 | 保存对位流程指针 |
| CDlgVisionViewShowInfo::SetParentWnd | 139-142 | 保存父窗口 |
| CDlgVisionViewShowInfo::InitBtnLayout | 144-210 | 按 m_nPositionNum 分派 1/2/3/4/5/6/8/10 位置布局 |
| CDlgVisionViewShowInfo::InitBtnLayout_1Pos | 212-255 | 竖排 3 行：标题/全部/单位置，每行高 40 |
| CDlgVisionViewShowInfo::InitBtnLayout_2Pos | 257-301 | 同上，第 3 行 2 个单选 |
| CDlgVisionViewShowInfo::InitBtnLayout_3Pos | 303-347 | 同上，3 个 |
| CDlgVisionViewShowInfo::InitBtnLayout_4Pos | 349-405 | 4 单选 + “12/34” 组合行 |
| CDlgVisionViewShowInfo::InitBtnLayout_5Pos | 407-450 | 5 单选（全部按钮误用 ALL_6POS） |
| CDlgVisionViewShowInfo::InitBtnLayout_6Pos | 452-518 | 3+3 单选 + “123/456” 组合 |
| CDlgVisionViewShowInfo::InitBtnLayout_8Pos | 520-587 | 4+4 + “1234/5678” |
| CDlgVisionViewShowInfo::InitBtnLayout_10Pos | 589-698 | 5+5 + 6 种组合行 |
| CDlgVisionViewShowInfo::SetDlgItemVisible | 700-705 | Hide→Show→Layout |
| CDlgVisionViewShowInfo::SetItemHide | 707-803 | 隐藏全部控件 |
| CDlgVisionViewShowInfo::SetItemShow | 805-937 | 只显示当前位置数那一组 |
| CDlgVisionViewShowInfo::OnSize | 939-949 | m_pMainLayout->OnSize（永远不执行） |
| CDlgVisionViewShowInfo::OnInitDialog | 951-964 | Hide/Show/Layout |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll1pos | 967-970 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll2pos | 973-976 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll3pos | 979-982 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll4pos | 985-988 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll5pos | 991-994 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll6pos | 997-1000 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll8pos | 1003-1006 | 空 |
| CDlgVisionViewShowInfo::OnBnClickedRadioAll10pos | 1009-1020 | 空（注释掉的 PostMessageUpdateViewLayOut） |

### DlgWSCustomName.h / .cpp（工位自定义名称）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CDlgWSCustomName::EnableSysKeyboard（.h 内联） | h:21 | 置软键盘开关（本对话框未使用） |
| CDlgWSCustomName::CDlgWSCustomName | 13-23 | 工位数=1；6 个默认名 “工位%d” |
| CDlgWSCustomName::~CDlgWSCustomName | 25-27 | 空 |
| CDlgWSCustomName::DoDataExchange | 29-35 | 勾选框 ↔ m_bPlatformCustomNameEnable；列表、编辑框 |
| CDlgWSCustomName::OnNMDblclkListWsName | 52-99 | 双击第 1 列：编辑框覆盖单元格进入编辑 |
| CDlgWSCustomName::OnNMClickListWsName | 102-114 | 单击：提交编辑文本到列表并隐藏编辑框 |
| CDlgWSCustomName::OnEnSetfocusEditListItem | 117-137 | 软键盘代码已注释，只取窗口矩形 |
| CDlgWSCustomName::OnInitDialog | 140-169 | 两列（NO. 占 2/6 宽、名称占 4/6 宽），每个工位一行 |
| CDlgWSCustomName::PreTranslateMessage | 172-180 | 屏蔽 Alt+F4/Esc/Enter/Space |
| CDlgWSCustomName::OnBnClickedOk | 183-195 | 把第 1 列逐行写回 m_strPlatformCustomName[] |
| CDlgWSCustomName::UpdateDialogLanguage | 197-200 | 加载多语言窗口资源 |
| CDlgWSCustomName::OnNMCustomdrawListWsName | 202-242 | 选中行白字蓝底(49,106,197)，其余黑字白底 |
| CDlgWSCustomName::OnNMKillfocusListWsName | 245-250 | 空 |
| CDlgWSCustomName::OnEnKillfocusEditListItem | 253-264 | 失焦时把编辑文本写回 m_LastItem 行 |

### DynDialogEx.h / .cpp、DynDialogItemEx.h / .cpp（运行时内存模板对话框，第三方）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 STYLE_*/EXSTYLE_*、ROWSTEPSIZE=12、FIRSTROW1=10、FIRSTROW2=37、FIXEDCOL1=10、FIXEDCOL2=120、INPUTCOL=150、GROWLIMIT=6、MAX_COLS_PER_DESCR=25 | DynDialogEx.h:13-58 | 控件风格与对话框单位坐标 |
| CDynDialogEx::GetNumberOfConrols（内联） | h:104 | 控件数 |
| CDynDialogEx::CDynDialogEx | 15-39 | 模板 WS_CAPTION/SYSMENU/VISIBLE/DS_SETFONT，当前行=10 |
| CDynDialogEx::~CDynDialogEx | 41-55 | 删除控件项、自建字体 |
| CDynDialogEx::GetParent | 57-60 | 返回构造时的父窗口 |
| CDynDialogEx::AddStyles | 62-65 | 加风格 |
| CDynDialogEx::RemoveStyles | 67-70 | 去风格 |
| CDynDialogEx::DoDataExchange | 72-86 | 逆序调用每个控件项的 DDX |
| CDynDialogEx::OnCreate | 100-137 | 无字体时建 MS Sans Serif 8；创建非子类化控件 |
| CDynDialogEx::OnInitDialog | 139-160 | MapDialogRect 后摆放控件，居中 |
| CDynDialogEx::DoModal | 162-311 | 在 LocalAlloc 缓冲里拼 DLGTEMPLATE，Indirect 模态或非模态创建 |
| CDynDialogEx::SetFont | 313-316 | 设字体指针 |
| CDynDialogEx::GetFont | 318-321 | 取字体 |
| CDynDialogEx::SetFontSize | 323-326 | 设字号 |
| CDynDialogEx::GetFontSize | 328-331 | 取字号 |
| CDynDialogEx::SetUseSystemButtons | 333-336 | 是否自动加 确定/取消 |
| CDynDialogEx::GetDlgRect | 338-345 | 模板矩形 |
| CDynDialogEx::SetDlgRect | 347-356 | 写模板矩形 |
| CDynDialogEx::SetDlgRectangle | 358-376 | 按新控件外扩对话框（右/下 +5） |
| CDynDialogEx::AddDlgControl（按类型） | 378-412 | 默认矩形 (10,row,120,row+12)，行号 +12 |
| CDynDialogEx::AddDlgControl（按类名） | 414-449 | 同上，默认再加宽 150 |
| CDynDialogEx::AddSubclassedDlgControl | 451-486 | 进模板的子类化控件，cdit++ |
| CDynDialogEx::AddSystemButtons | 488-500 | “确定”IDOK、“取消”IDCANCEL（相距 100） |
| CDynDialogEx::SetWindowTitle | 502-505 | 标题 |
| CDynDialogEx::SetUseModeless | 507-510 | 非模态开关 |
| CDynDialogEx::OnCancel | 512-520 | 非模态 DestroyWindow |
| CDynDialogEx::OnOK | 522-530 | 同上 |
| CDynDialogEx::OnCommand | 532-566 | IDOK/IDCANCEL 自处理；其余 WM_COMMAND 同步转发父窗口 |
| CDynDialogEx::OnHelpMsg | 569-586 | F1→OnHelp |
| CDynDialogEx::OnHelp | 590-593 | 基类帮助 |
| 枚举 DLGITEMTEMPLATECONTROLS | DynDialogItemEx.h:12-33 | BUTTON=0x80…COMBOBOX=0x85，其余顺延 |
| CDynDialogItemEx::GetControlID/GetControlType/GetCaptionLength/IsDlgItemSubclassed/GetClassName（内联） | h:76-80 | 取值 |
| glb_nNextID / GetNewUniqueID | 14-20 | 自动控件 ID 从 WM_USER+4096 起递增 |
| CDynDialogItemEx::CDynDialogItemEx | 26-37 | 清零 |
| CDynDialogItemEx::DoDataExchange | 39-118 | 按控件类型选 DDX_Radio/Check/Text/Slider/DateTime 等 |
| CDynDialogItemEx::GetClassNameByType | 125-168 | 类型→窗口类名 |
| CDynDialogItemEx::GetClassTypeByName | 170-231 | 类名前缀 memcmp→类型 |
| CDynDialogItemEx::InitDialogItem（按类型） | 233-257 | 记录参数，ID 为 0 时自动分配 |
| CDynDialogItemEx::InitDialogItem（按类名） | 259-283 | 同上 |
| CDynDialogItemEx::CreateEx | 285-303 | 未知类型延迟；pData 是 CWnd 时由它创建 |
| CDynDialogItemEx::SetWindowPos | 305-325 | 对话框单位→像素后摆放 |
| CDynDialogItemEx::SetFont | 327-335 | 设字体 |
| CDynDialogItemEx::FillBufferWithItemTemplate | 337-373 | 写 DLGITEMTEMPLATE + 0xFFFF 原子 + 宽字符标题 |
| CDynDialogItemEx::IsDataMemberPointerToWnd | 375-409 | pData 是否 CWnd*（单选/勾选/编辑/静态等为否） |

### Layout.h/.cpp、HorizontalLayout、VerticalLayout（自研布局器）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CLayout::LayoutType / SizePolicy / _Child_Ptr | Layout.h:8-59 | 水平/垂直/网格；Fixed=0/Expand=1/Preferred=2；子项默认 50×50、四边偏移 1、Preferred |
| CLayout::SetVisible/IsVisible/GetParent/GetParentLayout/SetAutoDeleteChild/SetLayoutType/GetLayoutType/GetLayoutRect/SetPaintBkColor/SetBkgroundColor（内联） | Layout.h:73-105 | 属性存取 |
| CLayout::CLayout | 5-15 | 默认可见、白底、自动删除子布局 |
| CLayout::~CLayout | 18-32 | 删除子布局（不删窗口） |
| CLayout::SetParent | 35-46 | 递归设宿主窗口 |
| CLayout::SetParentLayout | 49-57 | 设父布局并启用“用父布局尺寸” |
| CLayout::AddWnd | 59-75 | 加窗口子项（默认偏移 1） |
| CLayout::AddLayout | 78-95 | 加子布局（默认偏移 0） |
| CLayout::ResetWnd | 97-114 | 改窗口子项尺寸策略 |
| CLayout::ResetLayout | 117-134 | 改子布局尺寸策略 |
| CLayout::GetChildCount | 138-141 | 子项数 |
| CLayout::OnDraw | 144-172 | 绘背景（已注释）并递归 |
| CLayout::SetAllChildVisible | 174-187 | 批量显隐 |
| CLayout::SetChildVisible | 190-205 | 单项显隐 |
| CHorizontalLayout::CHorizontalLayout | HorizontalLayout.cpp:5-8 | 类型=水平 |
| CHorizontalLayout::~CHorizontalLayout | 11-13 | 空 |
| CHorizontalLayout::OnSize | 15-299 | 水平分配算法（见工作原理 §7） |
| CVerticalLayout::CVerticalLayout | VerticalLayout.cpp:5-8 | 类型=垂直 |
| CVerticalLayout::~CVerticalLayout | 11-13 | 空 |
| CVerticalLayout::OnSize | 16-297 | 垂直分配算法 |

### Keyboard.h / .cpp（软键盘包装）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CKeyBoard::CKeyBoard | 6-9 | 空 |
| CKeyBoard::~CKeyBoard | 11-14 | 空 |
| CKeyBoard::ShowNumeralKeyBoard | 16-20 | vcKeyboard::ShowNum |
| CKeyBoard::ShowStandardKeyBoard | 22-26 | ShowNormal（bSingalBtnActive 未用） |
| CKeyBoard::ShowPasswordStandardKeyBoard | 28-32 | ShowPasswordNormal |
| CKeyBoard::ShowNumeralDotKeyBoard | 34-38 | ShowDotNum |
| CKeyBoard::ShowNumeralDotSymbolKeyBoard | 40-44 | ShowSignDotNum |

### Label.h / .cpp（第三方 CLabel 1.6，NT Almond）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 NM_LINKCLICK=WM_APP+0x200；枚举 LinkStyle/FlashType/Type3D/BackFillMode | Label.h:10-24 | 链接/闪烁/3D/填充模式 |
| CLabel::CLabel | 119-144 | 系统色、默认刷子 |
| CLabel::~CLabel | 164-174 | 释放字体、刷子 |
| CLabel::UpdateSurface | 176-185 | 重绘自身与父窗口对应区域 |
| CLabel::ReconstructFont | 205-211 | 按 m_lf 重建字体 |
| CLabel::OnPaint | 239-410 | 双缓冲绘制；对齐、闪烁、旋转、3D 字 |
| CLabel::OnTimer | 431-439 | 翻转闪烁状态 |
| CLabel::OnSetCursor | 459-469 | 自定义光标 |
| CLabel::OnLButtonDown | 489-521 | 打开超链接/mailto，或向父窗口发 NM_LINKCLICK |
| CLabel::SetText | 547-556 | 设文本 |
| CLabel::SetTextColor | 576-583 | 文字色 |
| CLabel::SetFontBold | 603-610 | 粗体 |
| CLabel::SetFontUnderline | 632-639 | 下划线 |
| CLabel::SetFontItalic | 659-667 | 斜体 |
| CLabel::SetSunken | 687-696 | WS_EX_STATICEDGE |
| CLabel::SetBorder | 716-725 | WS_BORDER |
| CLabel::SetFontSize | 745-763 | 按磅值换算高度 |
| CLabel::SetBkColor | 784-806 | 纯色或渐变 |
| CLabel::SetFontName | 826-836 | 字体名与字符集 |
| CLabel::FlashText | 856-876 | 1000 ms 闪字 |
| CLabel::FlashBackground | 896-913 | 500 ms 闪底（绘制未实现） |
| CLabel::SetLink | 936-954 | 超链接与 SS_NOTIFY |
| CLabel::SetLinkCursor | 974-979 | 光标 |
| CLabel::SetTransparent | 999-1007 | 透明 |
| CLabel::SetFont3D | 1027-1036 | 3D 字 |
| CLabel::OnSysColorChange | 1038-1049 | 重建系统色刷子 |
| CLabel::SetRotationAngle | 1071-1090 | 旋转角 ×10 |
| CLabel::SetText3DHiliteColor | 1110-1117 | 3D 高光色 |
| CLabel::PreSubclassWindow | 1138-1157 | 继承对话框字体 |
| CLabel::PreCreateWindow | 1176-1179 | 基类 |
| CLabel::DrawGradientFill | 1198-1257 | 分段线性渐变（≤100 段，256 定点） |
| CLabel::SetFont | 1277-1284 | 用 LOGFONT 设字体 |
| CLabel::OnEraseBkgnd | 1286-1291 | 不擦背景 |
| CLabel::SetMailLink | 1310-1326 | mailto 链接 |
| CLabel::SetHyperLink | 1345-1350 | 链接目标 |

### SHA256.H / .CPP
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 常量表 k[64]、类型 uint/ubyte/ull | 9-23 | SHA-256 轮常量 |
| rrot | 25-29 | 32 位循环右移 |
| sha_256 | 31-107 | 标准 SHA-256，输出 64 位小写十六进制 |

### Splash.h/.cpp、SplashScreenEx.h/.cpp（启动画面）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 静态成员 c_bShowSplashWnd/c_pSplashWnd/c_uiIDSplashBMP；IDB_SPLASH 缺省 0xffffffff | Splash.cpp:21-27 | 旧版启动画面（全部调用点已注释） |
| CSplashWnd::CSplashWnd | 28-30 | 空 |
| CSplashWnd::~CSplashWnd | 32-38 | 清静态指针 |
| CSplashWnd::EnableSplashScreen | 48-51 | 开关 |
| CSplashWnd::ShowSplashScreen | 53-69 | 创建并置顶 |
| CSplashWnd::PreTranslateAppMessage | 71-91 | 键鼠按下即隐藏 |
| CSplashWnd::Create | 93-104 | 按位图尺寸建弹出窗 |
| CSplashWnd::HideSplashScreen | 106-115 | 销毁 |
| CSplashWnd::PostNcDestroy | 117-121 | delete this |
| CSplashWnd::OnCreate | 123-135 | 居中 |
| CSplashWnd::OnPaint | 137-153 | BitBlt 位图 |
| CSplashWnd::OnTimer | 155-159 | 隐藏 |
| CSplashWnd::SetSplashBMP | 162-165 | 设位图 ID |
| 宏 CSS_FADEIN/FADEOUT/FADE/SHADOW/CENTERSCREEN/CENTERAPP/HIDEONCLICK、CSS_TEXT_*、FN_ANIMATE_WINDOW | SplashScreenEx.h:6-19 | 风格位 |
| AW_HIDE/AW_BLEND/CS_DROPSHADOW 兜底宏 | SplashScreenEx.cpp:7-14 | 旧 SDK 兼容 |
| CSplashScreenEx::CSplashScreenEx | 19-41 | 取 AnimateWindow 函数指针，默认字体 |
| CSplashScreenEx::~CSplashScreenEx | 43-46 | 清指针 |
| CSplashScreenEx::Create | 48-98 | 注册“SplashScreenExClass”（失败去阴影重试），建置顶工具窗 |
| CSplashScreenEx::SetBitmap（资源 ID） | 100-134 | 载入位图、计算位置、按透明色裁窗口区域 |
| CSplashScreenEx::SetBitmap（文件） | 136-174 | 同上，从文件 |
| CSplashScreenEx::SetTextFont | 176-200 | 点阵字体+粗/斜/下划线 |
| CSplashScreenEx::SetTextDefaultFont | 202-209 | DEFAULT_GUI_FONT |
| CSplashScreenEx::SetText | 211-215 | 文本并重绘 |
| CSplashScreenEx::SetTextColor | 217-221 | 文字色 |
| CSplashScreenEx::SetTextRect | 223-227 | 文本矩形 |
| CSplashScreenEx::SetTextFormat | 229-232 | DrawText 格式 |
| CSplashScreenEx::Show | 234-247 | 500 ms 淡入；超时>0 时启动定时器 |
| CSplashScreenEx::Hide | 249-266 | 200 ms 淡出后销毁 |
| CSplashScreenEx::CreateRgnFromBitmap | 268-343 | 逐像素扫描生成非透明区域 |
| CSplashScreenEx::DrawWindow | 345-366 | 画位图与文字 |
| CSplashScreenEx::OnEraseBkgnd | 376-379 | 不擦 |
| CSplashScreenEx::OnPaint | 381-385 | DrawWindow |
| CSplashScreenEx::OnPrintClient | 387-392 | 动画用 DrawWindow |
| CSplashScreenEx::PreTranslateMessage | 394-414 | HIDEONCLICK 时键鼠隐藏 |
| CSplashScreenEx::OnTimer | 416-420 | 超时隐藏 |
| CSplashScreenEx::PostNcDestroy | 422-426 | delete this |

### StdAfx.h / .cpp
| 项 | 行 | 作用 |
|---|---|---|
| 预编译头、关闭 4786/4700/4996 警告、引入 XPStyleButtonST/ThemeHelperST/resource/vsLanguage/vsVisionAlignDef、extern g_hinstanceRes、Common-Controls 6.0 清单依赖 | StdAfx.h:1-54 | 全工程公共头 |
| StdAfx.cpp | 1-8 | 只含 stdafx.h |

### svGuiCrossVar.h / .cpp（可拖动十字/双线交点控件，DlgManualSearchCalib 用）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| svGuiCrossVar::SetKeyText / IsSelected（内联） | h:63-65 | 关键字前缀；任一子图元选中即选中 |
| svGuiCrossVar::svGuiCrossVar | 7-17 | 子图元置空，m_bEnableLineCross=FALSE |
| svGuiCrossVar::~svGuiCrossVar | 19-53 | 删除 6 个图元与字体 |
| svGuiCrossVar::SetDisplay | 56-60 | 记录显示控件 |
| svGuiCrossVar::SetText | 63-75 | 全部注释，空 |
| svGuiCrossVar::SetFixText | 78-101 | 全部注释，空 |
| svGuiCrossVar::SetCenterXYWidthHeight | 104-231 | 建竖线/横线/45° 十字(长 2000)/两条延长线/坐标文本 |
| svGuiCrossVar::GuiCrossToLineseg | 234-266 | 按十字旋转角把十字转成两条线段 |
| svGuiCrossVar::Dragging | 269-334 | 拖线→求交点重置十字；拖十字→平移两条线 |
| svGuiCrossVar::GetLineCross | 337-403 | 线段∩线段→线段∩直线→直线∩线段→直线∩直线 逐级求交 |
| svGuiCrossVar::GetLinesegContinePos | 406-420 | 返回线段上离交点较近的端点（延长线起点） |
| svGuiCrossVar::CrossMoveSet | 423-430 | 角度在 (-90,0] 或 (90,180) 时的四端点 |
| svGuiCrossVar::CrossMoveSet90 | 433-440 | 其余角度的四端点 |
| svGuiCrossVar::GetCenterXY | 443-449 | 十字中心 |
| svGuiCrossVar::GetCenter | 452-457 | 十字中心 |
| svGuiCrossVar::GetHLineCenter | 460-465 | 横线中点 |
| svGuiCrossVar::GetVLineCenter | 467-472 | 竖线中点 |
| svGuiCrossVar::GetHLineAngle | 474-477 | 横线角（°，±90 内） |
| svGuiCrossVar::GetVLineAngle | 479-482 | 竖线角 |
| svGuiCrossVar::SetCrossCenter | 485-521 | 设中心并平移两线与延长线 |
| svGuiCrossVar::SetCrossLabelText | 524-533 | 十字标签 “X:%.0f,Y:%.0f” |
| svGuiCrossVar::SetCrossLabelText2 | 536-545 | 文本放在中心上方 40 px |
| svGuiCrossVar::SetEnableLineCross | 547-553 | 显隐两线（参数被忽略） |

### ThemeHelperST、XPStyleButtonST（第三方 XP 主题按钮）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| CThemeHelperST::GetVersionI/GetVersionC/OpenThemeDataFail/CloseThemeDataFail/DrawThemeBackgroundFail/DrawThemeTextFail/IsAppThemedFail/IsThemeActiveFail（内联） | ThemeHelperST.h:60-82 | 版本与失败桩 |
| CThemeHelperST::CThemeHelperST | 10-15 | LoadLibrary UxTheme.dll |
| CThemeHelperST::~CThemeHelperST | 17-22 | FreeLibrary |
| CThemeHelperST::GetProc | 24-32 | 取函数地址 |
| CThemeHelperST::OpenThemeData | 34-38 | 转调 |
| CThemeHelperST::CloseThemeData | 40-44 | 转调 |
| CThemeHelperST::DrawThemeBackground | 46-50 | 转调 |
| CThemeHelperST::DrawThemeText | 52-56 | 转调 |
| CThemeHelperST::IsAppThemed | 58-62 | 转调 |
| CThemeHelperST::IsThemeActive | 64-68 | 转调 |
| 宏 BP_PUSHBUTTON/PBS_* 兜底 | XPStyleButtonST.cpp:7-18 | 无 tmschema.h 时自定义 |
| CXPStyleButtonST::GetVersionI/GetVersionC（内联） | XPStyleButtonST.h:51-52 | 版本 |
| CXPStyleButtonST::CXPStyleButtonST | 26-30 | 无主题助手 |
| CXPStyleButtonST::~CXPStyleButtonST | 32-34 | 空 |
| CXPStyleButtonST::OnDrawBorder | 52-60 | 无主题时基类画边框 |
| CXPStyleButtonST::OnDrawBackground | 78-116 | 有主题时按状态画主题背景 |
| CXPStyleButtonST::SetThemeHelper | 118-121 | 设主题助手 |

### VisionAlignGui.h / .cpp（运行时结果图形层）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 MAX_GUI_COUNT_PER_POS=50、MAX_GUI_COMBINE_COUNT_PER_POS=2、MAX_GUI_AREA_COUNT_PER_POS=25、MAX_GUI_EXTRA_TEXT_NUMS=5、MAX_GUI_COLOR_INDEX_NUMS=2 | h:3-8 | 每位置图元容量 |
| CVisionAlignGui::CVisionAlignGui | 6-10 | 置空 |
| CVisionAlignGui::~CVisionAlignGui | 12-57 | 删除各位置图形对象（共享文本对象不删） |
| CVisionAlignGui::SetVisionRef | 60-178 | 按位置数建对象/目标/连线/分区图形；文本图形可跨工位或按相机共享 |
| CVisionAlignGui::SetVisionDisplay | 181-194 | 把每位置图形挂到该位置显示控件 |
| CVisionAlignGui::SetAllPosGuiInvisible | 197-207 | 全部位置隐藏 |
| CVisionAlignGui::SetPosGuiInvisible | 210-266 | 按搜索模式清对象或目标图形，文本复位为“(---,---)” |
| CVisionAlignGui::PostMessagePosGuiInvisible | 269-293 | 投递 WM_UPDATE_ALIGNER_GUI_SHOW(可见=0) |
| CVisionAlignGui::UpdatePosGuiInvisible | 295-341 | UI 线程真正隐藏并刷新文本 |
| CVisionAlignGui::SetAllPosSearchResult | 345-422 | 按模式与“对象目标相机分离/点胶”选位置集合 |
| CVisionAlignGui::SetPosSearchResult（位置） | 425-436 | 取每位置当前候补索引后转调 |
| CVisionAlignGui::SetPosSearchResult（位置+候补） | 438-492 | 设十字属性，按模式分派，投递显示 |
| CVisionAlignGui::SetPosSearchResult（位置+九宫格点） | 494-513 | 九宫格标定入口 |
| CVisionAlignGui::SetPosSearchResult（位置+候补+九宫格点） | 515-549 | 仅 eCalibSearch |
| CVisionAlignGui::SetPosSearchResult（位置+多位置九宫格点） | 552-571 | 多位置同时标定入口 |
| CVisionAlignGui::SetPosSearchResult（位置+候补+多位置九宫格点） | 573-607 | 仅 eCalibSearch |
| CVisionAlignGui::SetObjectPosSearchResult | 609-818 | 对象结果：坐标文本、OK/错误、工具名、相似度 |
| CVisionAlignGui::SetVirtualObjectPosSearchResult | 914-981 | 虚拟对象结果 |
| CVisionAlignGui::SetTargetPosSearchResult | 983-1203 | 目标结果；分离相机时前半位置画虚线 |
| CVisionAlignGui::SetCalibPosSearchResult（普通） | 1324-1391 | 标定定位结果 |
| CVisionAlignGui::SetCalibPosSearchResult（九宫格） | 1393-1596 | 每个九宫格点画一个十字 |
| CVisionAlignGui::SetCalibPosSearchResult（多位置九宫格） | 1599-1802 | 每位置各自一组九宫格点 |
| CVisionAlignGui::SetInspectPosSearchResult | 1805-1847 | 检测结果（非组合） |
| CVisionAlignGui::SetInspectPosSearchCombineResult | 1849-1896 | 多候补检测结果拼接 |
| CVisionAlignGui::SetCalibTargetSearchResult | 1898-1944 | 关联定位结果 |
| CVisionAlignGui::PostMessagePosSearchResult | 1948-1960 | 投递 WM_UPDATE_ALIGNER_GUI_SHOW(可见=1) |
| CVisionAlignGui::SetPosShowExtraText | 1962-1982 | 写右下角额外文本并重设两种颜色 |
| CVisionAlignGui::PostMessageShowExtraText | 1984-2002 | 投递 WM_UPDATE_EXTRA_TEXT_GUI_SHOW |
| CVisionAlignGui::UpdatePosExtraText | 2004-2009 | UI 线程显示某一额外文本 |
| CVisionAlignGui::SetAllPosExtraTextInvisible | 2011-2019 | 投递隐藏 |
| CVisionAlignGui::PostMessagePosExtraTextInvisible | 2021-2028 | 投递 WM_UPDATE_EXTRA_TEXT_GUI_HIDE |
| CVisionAlignGui::UpdatePosExtraTextInvisible | 2030-2035 | UI 线程隐藏 |
| CVisionAlignGui::UpdatePosSearchResult | 2037-2089 | UI 线程把结果画上去 |
| CVisionAlignGui::SetAllPosObjectToTargetResultLine | 2096-2114 | 非分离相机才画对象→目标连线 |
| CVisionAlignGui::SetPosObjectToTargetResultLine | 2116-2154 | 连线数据（对象点→目标点） |
| CVisionAlignGui::PostMessagePosObjectToTargetResultLine | 2158-2170 | 投递 WM_UPDATE_ALIGNER_COMBINE_GUI_SHOW(1) |
| CVisionAlignGui::UpdatePosObjectToTargetResultLine | 2173-2182 | UI 线程显示连线 |
| CVisionAlignGui::SetAllPosObjectToTargetResultLineInvisible | 2185-2199 | 全部位置隐藏连线 |
| CVisionAlignGui::SetPosObjectToTargetResultLineInvisible | 2202-2212 | 清连线并投递 |
| CVisionAlignGui::PostMessagePosObjectToTargetResultLineGuiInvisible | 2215-2228 | 投递(0) |
| CVisionAlignGui::UpdatePosObjectToTargetLineGuiInvisible | 2231-2240 | UI 线程隐藏连线 |
| CVisionAlignGui::SetAllPosAlignOffsetByArea（单点） | 2242-2268 | 按当前产品分区参数建网格并高亮点所在格 |
| CVisionAlignGui::SetAllPosAlignOffsetByArea（多点） | 2269-2294 | 同上，多点各自高亮 |
| CVisionAlignGui::PostMessageAlignOffsetByAreaShow | 2295-2308 | 投递 WM_UPDATE_ALINGER_OFFSET_AREA_GUI_SHOW(1) |
| CVisionAlignGui::UpdateAllPosAlignOffsetByAreaShow | 2311-2320 | UI 线程显示网格 |
| CVisionAlignGui::SetAllPosAlignOffsetByAreaInvisible | 2322-2341 | 隐藏网格 |
| CVisionAlignGui::PostMessageAlignOffsetByAreaInvisible | 2344-2357 | 投递(0) |
| CVisionAlignGui::UpdateAllPosAlignOffsetByAreaInvisible | 2360-2369 | UI 线程隐藏 |
| CVisionAlignGui::GetAlignOffsetByArea | 2371-2379 | **以位置 0 的网格判定点在第几格→补偿索引** |
| CVisionAlignGui::SetConstTextShow | 2381-2396 | 空壳 switch |
| CVisionAlignGui::Changelanguage | 2398-2423 | 重置并重画目标、对象结果与分区网格 |
| CVisionAlignGui::GetVisionAlignConstGui | 2426-2433 | 取某位置固定文本图形 |
| CVisionAlignGui::SetBendInspectPlatforVisible | 2435-2443 | 折弯检测平台号文本显隐 |
| CVisionAlignGui::SetBendInspectPlatformShow | 2445-2453 | 设折弯检测平台号文本 |
| CVisionAlignPosGui::CVisionAlignPosGui（默认） | 2456-2461 | NG 色红，InitGui |
| CVisionAlignPosGui::CVisionAlignPosGui（拷贝） | 2463-2468 | 不拷数据，只重新 InitGui |
| CVisionAlignPosGui::~CVisionAlignPosGui | 2471-2475 | FreeGui |
| CVisionAlignPosGui::InitGui | 2477-2676 | 50×(主十字+4 辅助十字+2 夹爪十字+文本+线+线段+圆+搜索框+结果框) 不可交互 |
| CVisionAlignPosGui::FreeGui | 2679-2690 | 移出显示并删字体 |
| CVisionAlignPosGui::SetGuiDisplay | 2693-2699 | 换显示控件 |
| CVisionAlignPosGui::SetGuiProperty | 2702-2705 | 十字尺寸/颜色属性 |
| CVisionAlignPosGui::AddGuiToGuiDisplay | 2708-2796 | 用 GUID 前缀作键加入静态容器 |
| CVisionAlignPosGui::RemoveGuiFromGuiDisplay | 2798-2853 | 按键移除 |
| CVisionAlignPosGui::SetGuiData | 2855-3146 | 把 CSearchResult 摊到各类图元槽位 |
| CVisionAlignPosGui::SetCoordPosLineStyle | 3148-3156 | 某主十字实线/虚线 |
| CVisionAlignPosGui::SetGuiInvisible | 3159-3181 | 全部可见标志清零 |
| CVisionAlignPosGui::UpdateGuiInvisible | 3183-3210 | 应用可见标志并刷新 |
| CVisionAlignPosGui::SetGuiResultText | 3213-3218 | 文本 0 显示 OK/NG |
| CVisionAlignPosGui::UpdateGuiShow | 3220-3452 | 应用位置/颜色/线宽/标签到图元 |
| CVisionAlignMarkPosGui::CVisionAlignMarkPosGui（默认） | 3458-3591 | 按屏幕分辨率建 10 个字体，默认文本 |
| CVisionAlignMarkPosGui::CVisionAlignMarkPosGui（拷贝） | 3593-3598 | 只清指针 |
| CVisionAlignMarkPosGui::~CVisionAlignMarkPosGui | 3601-3605 | FreeGui |
| CVisionAlignMarkPosGui::InitExtraTextGui | 3607-3622 | 颜色 0 绿、1 红；额外文本先隐藏 |
| CVisionAlignMarkPosGui::InitTargetGui | 3624-3639 | 目标坐标文本(隐)与目标工具结果(显) |
| CVisionAlignMarkPosGui::InitObjectGui | 3641-3659 | 对象坐标文本、对象工具结果、折弯平台号 |
| CVisionAlignMarkPosGui::FreeGui | 3663-3706 | 移出并删字体 |
| CVisionAlignMarkPosGui::SetGuiDisplay | 3709-3715 | 换显示控件 |
| CVisionAlignMarkPosGui::AddGuiToGuiDisplay | 3718-3758 | 加入常量容器（不随图像缩放） |
| CVisionAlignMarkPosGui::RemoveGuiFromGuiDisplay | 3760-3785 | 移除 |
| CVisionAlignMarkPosGui::SetGuiTextPos | 3788-3824 | 计算 4 个角文本坐标 |
| CVisionAlignMarkPosGui::SetExtraText | 3826-3857 | 设额外文本并右对齐重排 |
| CVisionAlignMarkPosGui::SetExtraTextColor | 3859-3863 | 颜色表项 |
| CVisionAlignMarkPosGui::SetObjectMarkPos | 3865-3868 | 写对象坐标串（≤511 字节） |
| CVisionAlignMarkPosGui::SetBendInspectPlatformInfo | 3870-3873 | 写折弯平台号串 |
| CVisionAlignMarkPosGui::UpdateBendInspectPlatformVisible | 3875-3878 | 显隐 |
| CVisionAlignMarkPosGui::SetTargetMarkPos | 3880-3883 | 写目标坐标串 |
| CVisionAlignMarkPosGui::SetObjectSearchToolResult | 3885-3890 | 写对象结果串与颜色 |
| CVisionAlignMarkPosGui::SetTargetSearchToolResult | 3892-3897 | 写目标结果串与颜色 |
| CVisionAlignMarkPosGui::UpdateGuiShow | 3899-3996 | 按两个系统选项显隐坐标文本与工具结果文本 |
| CVisionAlignMarkPosGui::UpdateExtraTextGuiShow | 3998-4011 | 显示某额外文本并套颜色 |
| CVisionAlignMarkPosGui::SetAllPosExtraTextInvisible | 4013-4024 | 隐藏全部额外文本 |
| CVisionAlignMarkPosGui::UpdateAllGuiVisible | 4026-4037 | 统一显隐（无调用方） |
| CVisionAlignPosCombineGui::CVisionAlignPosCombineGui（默认） | 4045-4050 | InitGui |
| CVisionAlignPosCombineGui::CVisionAlignPosCombineGui（拷贝） | 4052-4057 | InitGui |
| CVisionAlignPosCombineGui::~CVisionAlignPosCombineGui | 4059-4063 | FreeGui |
| CVisionAlignPosCombineGui::InitGui | 4065-4080 | 2 条带箭头线段 |
| CVisionAlignPosCombineGui::FreeGui | 4082-4085 | 移出 |
| CVisionAlignPosCombineGui::SetGuiDisplay | 4087-4093 | 换显示 |
| CVisionAlignPosCombineGui::SetGuiProperty | 4095-4098 | 属性 |
| CVisionAlignPosCombineGui::SetGuiData | 4100-4127 | 对象点[i]→目标点[i] 线段 |
| CVisionAlignPosCombineGui::SetGuiInvisible | 4129-4135 | 清标志 |
| CVisionAlignPosCombineGui::UpdateGuiInvisible | 4137-4148 | 应用 |
| CVisionAlignPosCombineGui::UpdateGuiShow | 4150-4173 | 画线 |
| CVisionAlignPosCombineGui::AddGuiToGuiDisplay | 4175-4193 | 加入 |
| CVisionAlignPosCombineGui::RemoveGuiFromGuiDisplay | 4195-4209 | 移除 |
| CVisionAlignPosOffsetAeraGui::CVisionAlignPosOffsetAeraGui（默认） | 4216-4221 | InitGui |
| CVisionAlignPosOffsetAeraGui::CVisionAlignPosOffsetAeraGui（拷贝） | 4224-4229 | InitGui |
| CVisionAlignPosOffsetAeraGui::~CVisionAlignPosOffsetAeraGui | 4232-4236 | FreeGui |
| CVisionAlignPosOffsetAeraGui::InitGui | 4238-4281 | 25 个矩形，标签“区域%d”，粗体字 |
| CVisionAlignPosOffsetAeraGui::FreeGui | 4282-4285 | 移出 |
| CVisionAlignPosOffsetAeraGui::SetGuiDisplay | 4287-4293 | 换显示 |
| CVisionAlignPosOffsetAeraGui::SetGuiProperty | 4295-4298 | 普通/高亮色与线宽 |
| CVisionAlignPosOffsetAeraGui::SetAlignOffsetByArea | 4300-4318 | 按行列切分搜索矩形 |
| CVisionAlignPosOffsetAeraGui::WithIn | 4321-4332 | 返回首个包含该点的格号，找不到返回 0 |
| CVisionAlignPosOffsetAeraGui::SetGuiData（单点） | 4334-4353 | 普通色+高亮点所在格 |
| CVisionAlignPosOffsetAeraGui::SetGuiData（多点） | 4355-4378 | 多点各自高亮 |
| CVisionAlignPosOffsetAeraGui::SetGuiInvisible | 4380-4386 | 清标志 |
| CVisionAlignPosOffsetAeraGui::UpdateGuiInvisible | 4388-4399 | 应用 |
| CVisionAlignPosOffsetAeraGui::UpdateGuiShow | 4402-4417 | 画矩形 |
| CVisionAlignPosOffsetAeraGui::AddGuiToGuiDisplay | 4419-4437 | 加入 |
| CVisionAlignPosOffsetAeraGui::RemoveGuiFromGuiDisplay | 4440-4454 | 移除 |
| （已注释的旧版）SetObjectPosSearchResult / SetTargetPosSearchResult | 820-912 / 1205-1322 | 死代码 |

### VisionASM.h / .cpp（应用入口）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| typedef lpFunc；宏 vas1000=1001、vas2000=2002 | h:21-23 | 旧授权 DLL 校验值（已不用） |
| CVisionASMApp::CVisionASMApp | 35-254 | 单实例互斥锁；加密狗/授权/禁 C 盘代码全部注释 |
| CVisionASMApp::~CVisionASMApp | 256-263 | 释放互斥锁 |
| CVisionASMApp::InitInstance | 272-376 | 读系统选项（失败写简中默认）、设语言、模态运行主对话框 |
| CVisionASMApp::PreTranslateMessage | 378-384 | 基类 |

### VisionASMDLG.h / .cpp（主窗口）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| typedef VpGuiDisplay/VpGuiRect；MaxPlatformNum=6；枚举 WSShowMode；WM_CHANGEPLATFORM=WM_USER+900、WM_UPDATE_JOB_LOAD_SPLASH_SHOW=+901、WM_UPDATE_JOB_INIT_SPLASH_SHOW=+902、WM_UPDATE_DISPLAY_RC=+903 | h:32-52 | 主窗口常量 |
| CSuspendResumeWorkThreadObject（内联构造/析构） | h:64-72 | 线程参数：所属对话框、工位号 |
| g_hinstanceRes | 38 | 资源句柄全局量 |
| CAboutDlg::CAboutDlg | 65-69 | 关于框 |
| CAboutDlg::DoDataExchange | 71-76 | 空 |
| CVisionASMDlg::CVisionASMDlg | 87-222 | 成员初值、硬编码管理员密码、启动画面、读选项、开光源、相机库 InitSystem |
| CVisionASMDlg::InitLayoutUI | 241-252 | 主布局：视图区(扩展,边距 5) + 底部按钮区(高 80) |
| CVisionASMDlg::InitTitleLayout | 255-289 | 标题栏布局（当前未被调用） |
| CVisionASMDlg::InitShowViewLayout | 291-297 | 视图区布局（未被调用） |
| CVisionASMDlg::InitFuncBtnLayout | 300-358 | 左：设置/产品/选项/登录/运行 + 退出/关机；右：全部+工位1-6+显示模式+软件信息 |
| CVisionASMDlg::InitUIStyle | 377-381 | 标题与按钮风格 |
| CVisionASMDlg::InitTitleStyle | 441-484 | 工位按钮图标颜色；自定义工位名；共享显示工位禁用按钮（索引错位） |
| CVisionASMDlg::InitFunBtnStyle | 487-515 | 全部注释 |
| CVisionASMDlg::InitUIData | 518-522 | 标题与按钮数据 |
| CVisionASMDlg::InitTitleData | 525-640 | 全部注释（公司信息/标题） |
| CVisionASMDlg::InitFunBtnData | 642-673 | 从 WndResource.xml 取按钮文字、设图标 |
| CVisionASMDlg::InitRunWindow | 676-702 | 每工位建 CDlgVisionRun，设工位名/号、软键盘 |
| CVisionASMDlg::InitViewWindow | 704-767 | 每工位建 CDlgVisionView2；共享显示工位的运行面板挂到目标视图 |
| CVisionASMDlg::InitSingleViewLayout | 769-778 | 每工位一个单视图布局 |
| CVisionASMDlg::InitViewLayout | 781-810 | 按非共享视图数建候选布局 |
| CVisionASMDlg::InitViewLayoutPlatformNum1 | 812-819 | 1 种 |
| CVisionASMDlg::InitViewLayoutPlatformNum2 | 821-838 | 横排/竖排 |
| CVisionASMDlg::InitViewLayoutPlatformNum3 | 841-901 | 6 种 |
| CVisionASMDlg::InitViewLayoutPlatformNum4 | 904-936 | 2×2/1×4/4×1 |
| CVisionASMDlg::InitViewLayoutPlatformNum5 | 939-999 | 4 种 |
| CVisionASMDlg::InitViewLayoutPlatformNum6 | 1002-1036 | 2 行 3 列 / 3 行 2 列 |
| CVisionASMDlg::UpdateViewLayoutShow | 1039-1079 | 0=全工位布局，k=只显示第 k 工位 |
| CVisionASMDlg::UpdateAllViewLayout | 1082-1087 | 取选项 m_nPlatformLayoutType 后刷新 |
| CVisionASMDlg::UpdateViewDisplayLayout | 1091-1109 | 视图内布局类型/运行区宽度变化才重排 |
| CVisionASMDlg::EnumCamera | 1113-1178 | 等总线相机数达到配置总数（≤5 s + 延时） |
| CVisionASMDlg::EnableDlgItem | 1182-1194 | 主按钮整体使能 |
| CVisionASMDlg::CameraSerialNumConfig | 1197-1217 | 相机序列号对话框，可选“不进入程序” |
| CVisionASMDlg::CreateGrayscaleIcon | 1220-1285 | 彩色图标转灰度（0.299/0.587/0.114，未用） |
| CVisionASMDlg::UpdateDialogLanguage | 1287-1336 | 加载主窗口语言资源 |
| CVisionASMDlg::GetDlgCtrlString | 1338-1408 | 每次解析 Language\WndResource.xml 取控件文字 |
| CVisionASMDlg::GetOperationDlgHwnd | 1410-1413 | 运行信息窗口句柄 |
| CVisionASMDlg::DestroyWindow | 1415-1578 | 停线程(5 s 超时强杀)、销毁对位流程/视图/布局/图标、FreeSystem |
| CVisionASMDlg::UpdateInitErrInfoDisplay | 1587-1636 | 初始化错误码→状态栏文字（按优先级） |
| CVisionASMDlg::PreTranslateMessage | 1638-1654 | 屏蔽热键；处理 WM_UPDATE_SINGLE_PLATFORM_INFO |
| CVisionASMDlg::DoDataExchange | 1656-1695 | 控件绑定；DDX_Radio 工位选择 |
| CVisionASMDlg::OnInitDialog | 1750-1938 | **启动顺序**（见 §1） |
| CVisionASMDlg::OnSysCommand | 2162-2173 | 关于框 |
| CVisionASMDlg::OnPaint | 2179-2202 | 最小化图标 |
| CVisionASMDlg::OnQueryDragIcon | 2206-2209 | 图标 |
| CVisionASMDlg::OnCreate | 2212-2234 | 基类（状态栏已注释） |
| CVisionASMDlg::OnSize | 2236-2253 | 主布局与视图布局重排 |
| CVisionASMDlg::OnBtnUserLogin | 2256-2322 | 登录、启动免密定时器、解锁设置按钮 |
| CVisionASMDlg::OnBtnEnvironmentSet | 2324-2471 | 环境设置后重建对位工具、刷新相机状态、补开通信 |
| CVisionASMDlg::OnBtnCalibrationSet | 2473-2476 | 空 |
| CVisionASMDlg::OnBtnProductManage | 2478-2519 | 产品管理后每工位 UpdateCurVisionASMTool |
| CVisionASMDlg::ExecuteSinglePlatformProductManage | 2521-2525 | 用 10 ms 定时器异步进入单工位产品管理 |
| CVisionASMDlg::SinglePlatformProductManage | 2527-2640 | 停该工位→相机改连续→产品对话框→重建工具→恢复触发与运行 |
| CVisionASMDlg::UpdateSinglePlatformInfo | 2642-2685 | 单工位产品信息与状态栏 |
| CVisionASMDlg::OnBtnCommunicationSet | 2688-2708 | 通信设置（消息映射已注释，死代码） |
| CVisionASMDlg::OnBtnOptionSet | 2710-2908 | 选项对话框后的语言/工位名/全屏/资源监视刷新 |
| CVisionASMDlg::OnRadioShowPlatform1 | 3097-3139 | 显示工位 1 |
| CVisionASMDlg::OnRadioShowPlatform2 | 3141-3183 | 显示工位 2 |
| CVisionASMDlg::OnRadioShowPlatform3 | 3185-3227 | 显示工位 3 |
| CVisionASMDlg::OnRadioShowPlatform4 | 3229-3270 | 显示工位 4 |
| CVisionASMDlg::OnRadioShowPlatform5 | 3272-3287 | 显示工位 5 |
| CVisionASMDlg::OnRadioShowPlatform6 | 3289-3303 | 显示工位 6 |
| CVisionASMDlg::OnRadioShowPlatformAll | 3305-3335 | 显示全部 |
| CVisionASMDlg::OnBtnShowCtrlPannel | 3337-3405 | 显隐底部控制面板（旧布局，按钮已不在主界面） |
| CVisionASMDlg::VisionSuspendResumeWorkThread | 3406-3553 | **每工位运行/停止执行线程**（见 §2） |
| CVisionASMDlg::OnBtnAlignerRun | 3554-3790 | **运行/停止切换**（见 §2） |
| CVisionASMDlg::OnCancel | 3792-3809 | 确认后退出 |
| CVisionASMDlg::OnBtnShutDownWindows | 3811-3845 | 确认后提权强制关机 |
| CVisionASMDlg::OnEraseBkgnd | 3852-3857 | 基类 |
| CVisionASMDlg::AddTitleWarningMsg | 3862-3952 | 全部注释 |
| CVisionASMDlg::OnTimer | 3954-3988 | 定时器 1=单工位产品管理；2=登录免密计时 |
| CVisionASMDlg::WindowProc | 3991-4143 | WM_CHANGEPLATFORM、启动画面进度、视图矩形 |
| CVisionASMDlg::UpdateGetSystemResourceInfo | 4145-4161 | 资源监视窗显隐 |
| CVisionASMDlg::InitGetSystemResourceInfo | 4163-4174 | 开始监视（窗口右侧让出 460） |
| CVisionASMDlg::ExitGetSystemResourceInfo | 4176-4179 | 停止监视 |
| CVisionASMDlg::InitCameraSerialSetting | 4181-4245 | 选项要求或有相机初始化失败时弹序列号设置 |
| CVisionASMDlg::InitSuspendResumeWorkThread | 4247-4297 | 每工位起一个运行/停止线程 |
| CVisionASMDlg::InitPlatformCameraShareInfo | 4299-4312 | 登记共享通信表 |
| CVisionASMDlg::InitPlatformVisionASM | 4314-4437 | 每工位 new vcXYDVisionAlign 并载入配置/标定/产品 |
| CVisionASMDlg::InitOperationInfoWindow | 4439-4452 | 运行信息 UI 线程 |
| CVisionASMDlg::InitPlatformVisionASMGui | 4454-4486 | 视图/运行面板绑定对位流程，建图形层 |
| CVisionASMDlg::InitAuthorize | 4488-4516 | 全部注释 |
| CVisionASMDlg::ThreadUpload | 4518-4656 | 二维码 CSV 定时搬运（被 if(0) 关闭） |
| CVisionASMDlg::CheckProductDataCalibDataConsistency | 4658-4676 | 产品/标定索引一致性检查（被 if(0) 关闭） |
| CVisionASMDlg::OnBnClickedBtnDisplayModeSet | 4678-4693 | 实时显示 ↔ 帧有效切换并保存 |
| CVisionASMDlg::GetAllWSType | 4696-4700 | 取多工位品种类型 |
| CVisionASMDlg::OnDisplaychange | 4702-4719 | 分辨率变化重设窗口 |
| CVisionASMDlg::OnBnClickedBtnSysteminformation | 4721-4735 | 软件信息对话框 |
| （已注释的旧版）InitLayoutUI / InitFuncBtnLayout / InitTitleStyle / UpdateStatusBar / OnInitDialog / OnBtnOptionSet | 224-238 / 361-374 / 384-438 / 1580-1585 / 1940-2160 / 2910-3095 | 死代码 |

### VisionASMMESSAGE.h（死头文件：不在 vcxproj，也没有任何文件包含它）
| 项 | 行 | 作用 |
|---|---|---|
| 宏 xxx=WM_USER+100；枚举 VBVisionTool/VBCamera/VBCalibrate/VBSearchType/VBInspectType/VBDistanceInsp；宏 sfGenVBObjectType/sfGenVBObjectKey/sfIsVB*/sfGetVBObject* | 7-85 | 旧对象编号规则：工具类型<<24 \| 子类型<<16 \| 序号 |

### vsDisplayModule.h / .cpp（采集图像显示变换）
| 类::函数 | 起止行 | 作用 |
|---|---|---|
| 宏 _USE_CUSTOM_ROTATION | 16 | 定义了但没用 |
| vcDisplayModule::vcDisplayModule | 22-34 | 旋转 0、镜像 -1（不镜像）、关 Gamma/Bayer，Bayer 类型 RG8 |
| vcDisplayModule::~vcDisplayModule | 36-39 | 空 |
| vcDisplayModule::SetImagePreProcessParam | 41-44 | 预处理参数 |
| vcDisplayModule::GetImagePreProcessParam | 46-49 | 取 |
| vcDisplayModule::SetGammaCorrectionEnable | 51-54 | Gamma 开关 |
| vcDisplayModule::GetGammaCorrectionEnable | 56-59 | 取 |
| vcDisplayModule::SetGammaPara | 61-64 | Gamma 值 |
| vcDisplayModule::GetGammaPara | 66-69 | 取 |
| vcDisplayModule::SetBayerFilterEnable | 72-75 | Bayer 开关 |
| vcDisplayModule::GetBayerFilterEnable | 77-80 | 取 |
| vcDisplayModule::SetBayerFilterType | 82-85 | Bayer 排列 |
| vcDisplayModule::GetBayerFilterType | 87-90 | 取 |
| vcDisplayModule::SetRotationType | 93-113 | 0/90/180/270 → 0/π/2/π/3π/2 |
| vcDisplayModule::GetRotationType | 115-118 | 取 |
| vcDisplayModule::SetMirrorType | 120-123 | 镜像 |
| vcDisplayModule::GetMirrorType | 125-128 | 取 |
| vcDisplayModule::SetROI（x,y,w,h） | 130-138 | 负数拒绝 |
| vcDisplayModule::SetROI（scRect） | 140-147 | 截成整数后转调 |
| vcDisplayModule::GetROI（scRect） | 149-152 | 取 |
| vcDisplayModule::GetROI（x,y,w,h） | 154-160 | 取 |
| vcDisplayModule::GetDisplayImage（灰度/cpImage） | 162-287 | Gamma→(Bayer 转彩色)→旋转镜像→形态学预处理 |
| vcDisplayModule::GetDisplayImage（RGB） | 289-323 | 旋转镜像→Gamma→ROI 裁剪 |
| vcDisplayModule::GetProcessPt | 325-421 | 原图点→显示图点坐标（无调用方） |
| vcDisplayModule::RotateMirror（cpImage） | 423-535 | 调 sfRotateMirror2（#else 分支为旧手写版） |
| vcDisplayModule::RotateMirror（RGB） | 537-679 | 手写逐像素旋转与镜像 |

---

## 工作原理

### 1. 程序启动顺序（必须照此复刻的时序）
1. `CVisionASMApp` 构造：建命名互斥锁 `"Vision-YS Already Running"`，已存在则弹“另一个实例已经在运行！”并 `exit(ERROR_ALREADY_EXISTS)`（VisionASM.cpp:183-253）。加密狗、授权 DLL（vsa1000/vsa2000，返回 1001/2002 才算授权）、禁止 C 盘启动的代码全部被注释（40-180）。
2. `InitInstance`：`LoadSystemOption` 失败就把语言设为简体中文并保存；设置全局语言；模态运行主对话框（272-376）。
3. `CVisionASMDlg` 构造（VisionASMDLG.cpp:87-222）：
   - 启动画面：`CSplashScreenEx`，超时 0（不自动消失），淡入淡出+屏幕居中+阴影；位图透明色品红 (255,0,255)；字体 “MS Shell Dlg” 120、文本框 (10,220,350,104)、蓝字（150-173）。
   - 依次显示“软件启动中”→读系统选项（失败写简中默认）→`CLightController::OpenConnect(m_sysOptLightConfig)` 开光源控制器→`scPTGrab2::InitSystem()` 初始化相机库（182-219）。每步之间 `Sleep(10)`。
   - 硬编码：`m_strAdminPassword="vision"`、`m_strAdminPassword2="123456"`、`m_nUsePassWordMode=1`（一般权限）（114, 137-138）。
4. `OnInitDialog`（1750-1938）严格顺序：语言资源 → 主布局 → 按钮风格与文字 → `EnumCamera` → `Sleep(2000)` → 建运行面板 `InitRunWindow` → 建视图 `InitViewWindow` → 视图布局 → 单工位布局 → `InitPlatformCameraShareInfo` → `InitPlatformVisionASM`（载入配置） → 关启动画面 → 运行信息窗口线程 → `InitCameraSerialSetting` → `InitPlatformVisionASMGui` → `UpdateAllViewLayout` → `InitSuspendResumeWorkThread` → `Sleep(200)` → **`OnBtnAlignerRun()`（开机即自动进入运行）** → `UpdateInitErrInfoDisplay` → 窗口全屏或工作区大小 → 资源监视 → 计算多工位品种类型。
5. `EnumCamera`（1113-1178）：$N_{cfg}=\sum_i m\_nCamNum_i$；读总线相机数 $N_{bus}$，若 $N_{bus}<N_{cfg}$ 每 1 s 重查，最多 5 次；仍不足再 `Sleep(vcGrab::GetCheckDelayTime())` 后查一次；最后 `EnumerateBusCameras` 枚举一次（结果直接丢弃，只为让驱动完成发现）。
6. `InitPlatformVisionASM`（4314-4437）：不论平台类型配置是什么都 `new vcXYDVisionAlign`（其它平台类型的分支全被注释）；注入系统选项、平台信息、状态信息、视图/运行面板/主窗口指针；若本工位是共享通信的“目标”，`SetVisionAlignOther(源工位)`；`LoadVisionASMConfig` 失败弹框；`LoadTotalCalibDataInfo` / `LoadTotalProductDataInfo` 失败**不提示**，直接 `InitTotal…` 生成默认；`ReSetTotalDataInfo`；`m_vdwInitErrCode[i] = InitVisionASM()`。
7. `InitCameraSerialSetting`（4181-4245）：系统选项 `m_bStartUpShowCamSNSetting` 为真，或任一工位错误码含 `INIT_CAMERA_FAILED`，就先销毁全部相机再弹序列号对话框；用户取消则再次销毁全部相机（离线运行）。最后每工位 `UpdateShareCamTransferSame`。
8. 多工位品种类型 `m_nAllWSType`（1897-1935）：逐工位比较 `m_bProductFaChd`（是否大小品种）：全为否→0（大品种）；全为是→1（大小品种）；混合→2。

### 2. 运行 / 停止状态机（`OnBtnAlignerRun` 3554-3790 + 线程 3406-3553）
- 每工位一个常驻线程，每 10 ms 轮询 `m_vbStartSuspendResume[i]`。主线程按“运行”按钮时：所有工位 `SuspendResumeWorkThreadSucc=FALSE`、`m_vbStartSuspendResume=TRUE`，然后忙等所有工位都成功，超时 `WAIT_THREAD_SUSPEND_TIME=10000 ms`（vsBaseVisionAlign.h:121）。
- 线程读到请求后看主窗口 `m_bIsRunning`：
  - **当前在运行 → 停止**：对每个相机，触发模式（`m_PTTriggerMode != ePTNotTrigger`）的相机**跳过**（保持采集）；非“目标共享”相机若在采集则 `FreezeCamera`，若平台选项 `m_bEnableSearchShutter` 为真，`Sleep(10)` 后把曝光、增益恢复成环境设置值，并把该相机第一位置的 ROI 重设一次；“目标共享”相机只重设 ROI。然后 `m_bEnableSingleFrameShowMode=FALSE`，`SuspendWorkThread()`（工作线程挂起 → 不再处理 PLC 指令），结果写回成功标志（3426-3493）。
  - **当前停止 → 运行**：`m_bEnableSingleFrameShowMode=TRUE`，对非目标共享相机若未采集则 `GrabCamera`，`ResumeWorkThread()`；若通信口 0 已开（多通信时口 1 亦可）清除 `INIT_COMMU_FAILED`（3494-3547）。
- 主线程拿到全部成功后：
  - 进入运行：按钮文字“停止”、图标 IDI_ICON_STOP；运行面板禁用、权限置一般；登录/退出/关机/环境设置/标定/产品管理/选项/测试按钮全部禁用；状态栏清空（3724-3774）。失败则状态栏显示“开始失败”。
  - 进入停止：`m_bAuthorized=FALSE`，所以停止后**只**恢复登录/退出/关机三个按钮，设置类按钮必须重新登录才能用（3585, 3649-3674）。
  - 两个方向都会先把 `m_nUsePassWordMode` 复位为 1（一般权限）（3561），并按 `m_nDisplayMode` 刷新“帧有效/实时显示”按钮文字（3573-3574）。
- 退出时 `DestroyWindow` 置退出标志后每线程等 `WAIT_THREAD_QUIT_TIME=5000 ms`，超时 `TerminateThread`（1424-1433）。

### 3. 登录与免密窗口（2256-2322, 3954-3988）
- 若 `m_bPasswordReEnter==FALSE`（仍在免密期），按当前权限把内存里的明文管理员密码预填进登录框（`m_nUsePassWordMode==0` 填 "vision"，`==1` 填 "123456"）。
- 登录成功：取对话框返回的权限模式，`SetTimer(2,1000)`，开放设置类按钮，`m_bAuthorized=TRUE`，各运行面板 `UpdateUserType(mode,TRUE)`。
- 定时器 2 每秒 `m_nSeconds++`：$m\_nSeconds \le m\_nLoginTimeSet$ 时免密；超过就复位计数、要求重输并停定时器（另有一个 $> 5\times$ 的冗余判断）。
- 密码在登录对话框里以 `sha_256` 摘要比较，配置文件存 64 位小写十六进制（DlgSysUserLogin.cpp:33-44 调用本分片的 SHA256.CPP:31-107）。SHA-256 实现是标准算法：输入字节按大端装入 32 位字，补 0x80，末尾 64 位大端长度，64 轮压缩，输出用 `%08x` 拼接。

### 4. 设置类按钮对运行态的影响
- **环境设置**（2324-2471）：对话框确定后每工位 `InitAlignTool()` 维护 `INIT_VISION_ALIGN_TOOL_FAILED`；重画目标结果；刷新运行面板补偿图示/产品信息；对每台相机 `UpdateCameraStatus(j)`，任一失败置 `INIT_CAMERA_PARAM_FAILED`；重读选项（失败把软键盘设为开并保存）。随后不论确定还是取消，都对每工位检查通信口 0（多通信时还有口 1），未开就 `OpenComm`，成功清除 `INIT_COMMU_FAILED`。
- **产品管理**（2478-2519）：`CDlgSysKind` 模态返回后，每工位 `UpdateCurVisionASMTool(TRUE,TRUE)` 维护工具错误位，重绑视图、刷新运行面板、重画目标结果。
- **单工位产品管理**（运行面板发起，`ExecuteSinglePlatformProductManage` 用 10 ms 定时器转到主线程，2521-2640）：
  1. `SinglePlatformProductManage(TRUE)`；若在运行：`StopNow(TRUE)`，冻结正在采集的相机，**把触发模式相机临时改成连续采集**（`ePTNotTrigger`），关单帧显示。
  2. 弹 `CDlgSysKind`（只针对该工位）。
  3. `UpdateCurVisionASMTool(TRUE,TRUE)`，投递 `WM_UPDATE_SINGLE_PLATFORM_INFO`；多工位联动（`m_bEnableMulitWS`）时给其它工位也投递该消息。
  4. 若在运行：开单帧显示，把原本是触发模式的相机恢复原触发模式，未采集的相机重新 Grab，`StopNow(FALSE)`；最后 `SinglePlatformProductManage(FALSE)`。
- **选项**（2710-2908）：若选了新系统（`m_bSelNewSystem`）则锁住除退出外的所有按钮直接返回（需重启）。否则重读选项并下发到每个对位流程（`SetSystemOptionConfig` + `UpdateCommOptionInfo`），刷新精度/补偿显示、工位名；按“改前值”比较只在变化时做：命令详情显示布局、语言切换（含图形层 `Changelanguage`）、产品尺寸单位(2 µm)、资源监视、全屏、允许主界面改对位参数。
- **显示模式按钮**（4678-4693）：`m_nDisplayMode` 0↔1（0=实时显示，1=帧有效），立即 `SaveSystemOption`。

### 5. 初始化错误码与状态栏（1587-1636、2642-2685）
错误码位（vsBaseVisionAlign.h:140-145）：`INIT_SUCCEED=0`、`INIT_CAMERA_FAILED=0x80000000`、`INIT_CAMERA_PARAM_FAILED=0x40000000`、`INIT_COMMU_FAILED=0x20000000`、`INIT_VISION_ALIGN_TOOL_FAILED=0x10000000`、`INIT_CREATE_THREAD_FAILED=0x08000000`。状态栏只显示**最高优先级的一条**：相机初始化失败 > 相机参数设置失败 > 打开通信接口失败 > 对位工具初始化失败 > 工作线程创建失败；其余未知位按成功显示。

### 6. 工位显示切换与 PLC 指令 FCPI
- 工位按钮是一组单选（DDX_Radio：0=全部，k=工位 k）。`UpdateViewLayoutShow(0)` 显示所有非共享显示工位并使用候选布局 `m_vpViewLayout[m_nViewShowMode]`；`k>0` 只显示第 k 个视图（1039-1079）。
- `m_nViewShowMode` 来自系统选项 `m_nPlatformLayoutType`，越界回 0。候选布局按**非共享视图数**建立：1 个：单格；2 个：0 横排、1 竖排；3 个：0 横排、1 竖排、2 左1右2、3 左2右1、4 上2下1、5 上1下2；4 个：0 两行两列、1 一行四列、2 四行一列；5 个：0 上3下2、1 上2下3、2 左2右3、3 左3右2；6 个：0 两行三列、1 三行两列（812-1036）。
- **PLC 侧**：`vcXYDVisionAlign::OnlineSetPCBPrecisionFCPI(nCommIndex, nIndex)`（vsXYDVisionAlign.cpp:50760）在 nIndex∈{0,1,2,3,4} 时向主窗口 `PostMessage(WM_CHANGEPLATFORM, nIndex)` 并 `Sleep(500)`，主窗口 `WindowProc` 收到后与上次索引不同才切换（VisionASMDLG.cpp:4064-4075）。即 PLC 能用 FCPI 切换主界面显示哪个工位（0=全部）。
- 自定义工位名：系统选项 `m_bPlatformCustomNameEnable` + `m_strPlatformCustomName[6]`（`MaxPlatformCustomNameNum=6`，SystemOptionConfig.h:16）；未启用时运行面板显示 “%d”（从 1 开始），视图显示 “工位”+编号。编辑入口是选项对话框的“工位重命名”（DlgSysOptionSetting.cpp:1357-1379）→ `CDlgWSCustomName`。

### 7. 布局器算法（CHorizontalLayout::OnSize 15-299；垂直版对称）
设可用宽度 $W$（顶层取宿主客户区；子布局取父布局分给它的矩形）。只统计可见子项（窗口按 WS_VISIBLE，或 `bAreaInvisible` 为真也占位）：
$F=\sum_{Fixed} w_i$，$n_P$=Preferred 个数，$n_E$=Expand 个数。
- 若 $n_E=0$ 且 $n_P>0$：每个 Preferred 宽 $\lfloor (W-F)/n_P \rfloor$；
- 若 $n_E>0$ 且 $F<W$：每个 Expand 宽 $\lfloor (W-F)/n_E\rfloor$，此时 Preferred 宽为 0。
从左到右依次排列；Fixed 子项高度为 0 时占满，否则顶对齐取给定高度；不可见子项矩形置 0。最后每个子项矩形四边各按偏移收缩（左+L，右−R，上+T，下−B），子布局递归 OnSize，窗口 `MoveWindow(...,FALSE)`，最后宿主 `Invalidate`。整除余数留在末尾不分配。

### 8. 运行结果图形层（CVisionAlignGui）
**两阶段刷新**：搜索线程调用 `Set…` 只把数据写进各位置对象的成员数组，然后 `PostMessage` 到该工位视图窗口（`GetMainWnd()` = CDlgVisionView2），视图在 UI 线程调用对应 `Update…` 才真正改图元（DlgVisionView2.cpp:3023-3135 处理）。消息编码：
| 消息 | 值 | wParam | lParam |
|---|---|---|---|
| WM_UPDATE_ALIGNER_GUI_SHOW | WM_USER+68 | MAKELONG(位置号, 可见) | 搜索模式 |
| WM_UPDATE_ALIGNER_COMBINE_GUI_SHOW | WM_USER+69 | MAKELONG(位置号, 可见) | 0 |
| WM_UPDATE_ALINGER_OFFSET_AREA_GUI_SHOW | WM_USER+86 | MAKELONG(位置号, 可见) | 0 |
| WM_UPDATE_EXTRA_TEXT_GUI_SHOW | WM_USER+87 | MAKELONG(位置号, 可见) | MAKELONG(额外文本序号, 颜色序号) |
| WM_UPDATE_EXTRA_TEXT_GUI_HIDE | WM_USER+88 | 位置号 | 0 |

**位置集合**（SetAllPosSearchResult 345-422）：位置数 $N$。对象模式：对象/目标相机分离（`m_bTargetObjectCamSeparate`）时只取前半 $[0,N/2)$，否则全部。目标模式：分离且为点胶平台（`m_bPlatformGlue`）取前半，分离非点胶取后半 $[N/2,N)$，不分离取全部。其它模式不在这里自动刷新。分离相机时，目标结果画在 $pos<N/2$ 的位置用**虚线**（目标投影到对象相机上显示），其余实线（1135-1145）。

**文本图形共享**（SetVisionRef 126-161）：平台“共享显示”时直接复用 `m_nShareShowPlatformIndex` 工位的文本对象；按相机显示（`m_nShowMode==1`）时同一相机的各位置共用该相机第一个位置的文本对象；析构不删共享对象。

**结果文字格式**（609-818, 983-1203）：
- 左上：成功 “对象位置 %d:(%.3f,%.3f)”（位置号从 1 起，坐标是像素），失败 “对象位置 %d:(---,---)”；目标同理。
- 左下：成功 `"OK" + "；" + "工具名称：<工具类型名>" + "；" + "   相似度:%.1f%%"`（分数 ×100，全角分号）；失败为工具 `GetResultErrInfo()` 再拼 “；工具名称：…”；工具为空时“定位工具为空”。成功绿色 (0,255,0)，失败红色 (255,0,0)。
- 成功但搜索结果为空时，用 MarkImagePos 补一个结果（含 4 个辅助点）以便画十字。
- 检测模式：结果文字为 `GetResultErrNumber()==0 ? "OK" : 错误信息`；组合模式把多个候补的文字直接拼接；整体 OK/NG 用 `GetAlnSearchResult(pos, eInspectSearch)`。

**图元摊派**（SetGuiData 2855-3146，每类最多 50 个）：坐标 (0,0) 视为无效点不画；主十字、辅助点 0-3 用 `nLineColor`；夹爪 1/2 取料中心固定红色；训练搜索框用 `m_bShowRectGui`/`nTrainRectLineColor`；ACF 结果框、圆、直线、线段用 `m_bShowOtherGui`/`nOtherGuiLineColor`，ACF 框 `m_bFindRect!=1` 或直线 `m_bFindResult!=1` 用 NG 红。十字标签 “Pos_%d:(X:%.1f;Y:%.1f)”、“Aux0_%d…”、“Hand1_%d…”；十字由 `nRotation`(°)、`nLineLength`、`nLineWidth` 决定（3220-3452）。

**固定文本位置**（SetGuiTextPos 3788-3824，按屏幕分辨率定字号）：字宽 $w=\lfloor S_x/185\rfloor$，字高 $h=\lfloor S_x/185+5\,S_y/1080\rfloor$（1920×1080 → w=10,h=15）；行距 $s=1.5h$。目标坐标 (10,20)，对象坐标 (10,20+s)，折弯平台号 (10,20+2s)；目标工具结果 (10,bottom−3s)，对象工具结果 (10,bottom−2s)；5 行额外文本右对齐：$x=right-\max_k(w\cdot(len_k+3))$，$y=bottom-(5-k)s$。显隐由系统选项 `m_bGUIShowSearchImageText`（坐标文本）与 `m_bGUIShowSearchToolText`（工具结果）控制（3899-3996）。

**额外文本用途**：`vsBaseVisionAlign.cpp:38675-38715` 把平台运动量放在额外文本 1、2、3 行：“<平台运动量>X:%.3fmm”“Y:%.3fmm”“D:%.3f°”，颜色序号 1；`SetPosShowExtraText` 每次调用会把颜色表改成 [0]=目标十字的 `nOtherGuiLineColor`、[1]=目标十字的 `nLineColor`（1972-1977）。受选项 `m_bGUIShowPlatformMovement` 控制。

### 9. 分区域补偿（AlignOffsetByArea）——藏在图形层里的业务判定
参数结构（vsAlignToolParam.h:1054-1077）：`m_bEnable`(缺省否)、`m_nAreaRow`/`m_nAreaCol`(缺省 1×1)、`m_nSearchType`(0=按对象，1=按目标)、搜索矩形 `m_dSearchStartX/Y`(缺省 10,10)、`m_dSearchWidth/Height`(缺省 300,300)，单位为**图像像素**。
- 网格（4300-4318）：$w_a = W_s/C$，$h_a=H_s/R$；格号 $g = r\cdot C + c$，格矩形左上 $(x_0+c\,w_a,\; y_0+r\,h_a)$，尺寸 $w_a\times h_a$。
- 判定（4321-4332）：按格号从小到大找第一个 `Within(p)` 为真的格返回其号；**一个都不包含时返回 0**（不报错）。`CVisionAlignGui::GetAlignOffsetByArea` 永远用**位置 0** 的网格判定（2371-2379）。
- 调用方（vsXYDVisionAlign.cpp:33853-33872 等）：仅当启用、对象目标相机不分离、且位置数 = 2 时，取两个 Mark 图像坐标中点 $p=\tfrac12(P_0+P_1)$（对象或目标由 `m_nSearchType` 决定），格号直接作为本次对位的补偿索引 `SetCurAlignerOffsetIndex` 与基准补偿索引 `SetCurAlignerBenchOffsetIndex`。
- 显示：普通格 `m_clrNormal`/`m_nLineWidth`，命中格 `m_clrLight`/`m_nLightLineWidth`，标签“区域%d”（从 1 起）。

### 10. 采集图像显示变换（vcDisplayModule，每位置一个：vsBaseVisionAlign.h:1069）
灰度通道 `GetDisplayImage`（162-287）步骤：
1. 若启用 Gamma：**直接改源图** `ExecuteGammaCorrection(imgSource)`。
2. 若启用 Bayer：按 `m_eBayerFilterType` 转 RGB24，再 `sfRotateMirror2(旋转, 镜像)`（镜像值不在合法范围就当“不镜像”）；否则直接对源图旋转镜像。
3. 若启用预处理（`ImgPreProcessParam`，vsVisionAlignDef.h:627-642）且结果是单通道：
   - 结构元素类型 6（自定义核）且处理类型 <2：用 $W_k\times H_k$ 的全 255 掩模做 `sfFilterMorph`；
   - 否则结构元素类型 ≥6 一律改成横线，处理类型 0..7 依次调用 `sfGrayErode / sfGrayDilate / sfGrayOpen / sfGrayClose / sfWhTophat / sfBlkTophat / sfMorphGrad / sfMedian`。
   - 缺省：不启用、类型 0、横线、自定义核 1×1。
4. 本通道**不做 ROI 裁剪**（相关代码注释掉）；RGB 通道 `GetDisplayImage`（289-323）是 旋转镜像→Gamma→ROI 裁剪。
坐标映射 `GetProcessPt`（325-421，当前无调用方）：图像 $W\times H$，中心 $c=(W/2,H/2)$，旋转角 $\theta$：
$t_x=\cos\theta(x-c_x)+\sin\theta(y-c_y)+c_x$，$t_y=-\sin\theta(x-c_x)+\cos\theta(y-c_y)+c_y$；90°/270° 再加 $(c_y-c_x,\;c_x-c_y)$。例：90° 时 $(x,y)\to(y,\;W-x)$，与手写 RGB 旋转（dst(X=i,Y=j)=src(W−1−j,i)）一致，即**图像逆时针转 90°**。然后镜像：横镜像 $x\to W'-x$，竖镜像 $y\to H'-y$（W′、H′ 为旋转后尺寸），最后减 ROI 左上角。

### 11. 其它对话框与控件
- `CDlgVisionViewShow8Pos`：8 位置视图的“显示哪几个位置”选择，返回单选序号作为 `m_nPosShowMode`（DlgVisionView2.cpp:4550-4569 使用）。
- `CDlgWSCustomName`：两列列表就地编辑；确定时按行把第 1 列写回数组（最多 6 个），勾选框决定是否启用自定义名。
- `svGuiCrossVar`：手动选点标定用的可拖动十字；拖动线段时按“线段∩线段 → 竖线段∩横直线 → 横线段∩竖直线 → 两直线”逐级求交，得到的交点作为新的十字中心并画延长虚线；十字标签整数像素 “X:%.0f,Y:%.0f”，位于中心上方 40 px。
- `CDynDialogEx`：DlgSysPlatformOptionParam.cpp 有 6 处在运行时拼临时小对话框。
- `ThreadUpload`（4518-4656，未启用）：每 5 分钟（间隔 ≤5 取 5，≥10 取 10，其余按分钟）把 `<保存路径>\<工作类型>-2DCodeRecord.csv` 先改名为 `.tmp` 再改为 `<上传路径>\<工作类型>-YYYYMMDDhhmmss.csv`，日志写 `D:\UploadLog.txt`。

---

## 接口与调用关系
本范围调用：
- 对位流程 `vcBaseVisionAlign` / `vcXYDVisionAlign`：`LoadVisionASMConfig`、`LoadTotalCalibDataInfo`、`LoadTotalProductDataInfo`、`InitTotal…`、`ReSetTotalDataInfo`、`InitVisionASM`、`InitAlignTool`、`UpdateCurVisionASMTool`、`SuspendWorkThread`/`ResumeWorkThread`、`StopNow`、`FreezeCamera`/`GrabCamera`/`SetCameraTriggerMode`/`UpdateCameraShutter`/`UpdateCameraGain`/`UpdateCameraStatus`/`DestroyCamera`、`IsCommOpen`/`OpenComm`、`SinglePlatformProductManage`、`AddAllGuiCalibrateGraphicsToDisplay`、`InitAlignerSizeInfo`、`GetAlnSearchPatIndex`、`GetRepoAln*SearchTool`、`GetAln*SearchResult(s)`、`m_mp{Object,Target,Calib}MarkImagePos`（VisionASMDLG.cpp、VisionAlignGui.cpp 各处）。
- 静态共享通信表 `vcBaseVisionAlign::m_ShareCommInfoArray`、`AddPlatShareComm`（4302-4369）。
- 相机库 `scPTGrab2::InitSystem/FreeSystem/EnumerateBusCameras`、`vcGrab::GetBusCameraCount/GetCheckDelayTime`；光源 `CLightController::OpenConnect`。
- 对话框：`CDlgSysUserLogin`、`CDlgSysEnvironSetting`、`CDlgSysKind`、`CDlgSysOption`、`CDlgSysCommSetting`、`CDlgSetCameraSerial`、`CDlgSystemInfo`、`CDlgVisionRun`、`CDlgVisionView2`、`COperationInfoUiThread`。
- 图像算子：`sfRotateMirror2`、`cpBayerFilter::Bayer2RGB24`、`cpGammaCorrection`、`sfGray*`/`sfFilterMorph`/`sfMedian`；几何：`sfInterSect*`。

谁调用本范围：
- `vsXYDVisionAlign.cpp:33853-33872, 34480-34498, 51072-51076`（及 `_Liande` 变体）：`GetAlignOffsetByArea`、`SetAllPosAlignOffsetByArea`。
- `vsXYDVisionAlign.cpp:50760-50833`（FCPI）→ `WM_CHANGEPLATFORM`。
- `vsBaseVisionAlign.cpp:18873, 19190` → `WM_UPDATE_JOB_LOAD_SPLASH_SHOW`；`:38715` → `SetPosShowExtraText`；`:34997-35389` → `vcDisplayModule`。
- `vsXYDVisionAlign_Ex.cpp:84-85` → 折弯检测平台号文本。
- `DlgVisionView2.cpp:2405-2408, 3023-3135` → `SetGuiTextPos`、各 `Update…`。
- `DlgVisionRun.cpp:1098` → `ExecuteSinglePlatformProductManage`；`DlgVisionRunAlignInfo.cpp:3274-3277` → 分区网格显示。
- `DlgSysKind.cpp:2430`、`DlgSysEnvironSetting.cpp:2494`、`DlgSysOptionSetting.cpp:1353` → `WM_UPDATE_DISPLAY_RC`；`DlgSysOptionSetting.cpp:1360` → `CDlgWSCustomName`。
- `DlgSysUserLogin.cpp:35,226`、`DlgSysUserPasswordSetting.cpp:170,246` → `sha_256`。
- `DlgManualSearchCalib.h:45` → `svGuiCrossVar`；`DlgSysPlatformOptionParam.cpp:3018-3461` → `CDynDialogEx`；`DlgVisionView2.cpp:4552` → `CDlgVisionViewShow8Pos`。

---

## 复刻要点
1. **开机自动运行**：初始化完成后立即进入“运行”，工作线程恢复后才响应 PLC；“停止”时工作线程挂起，PLC 指令得不到应答。Quartz 若要替换 BetterVision，停止态的“不应答”行为和 10 s 切换超时应一致。
2. **运行/停止对相机的处理**：停止时只冻结连续采集相机、触发模式相机不动；并按 `m_bEnableSearchShutter` 恢复环境设置的曝光/增益、重设第一位置 ROI；运行时 Grab 所有非“目标共享”相机。
3. **单工位产品管理**期间要把该工位触发模式相机改成连续采集，结束恢复原触发模式并 `StopNow(FALSE)`；其它工位不停。
4. **分区域补偿索引**：格号 $g=rC+c$，按格号顺序取第一个包含中点的格，找不到返回 0；只在“启用 + 不分离相机 + 2 位置”时生效，中点取对象或目标两 Mark 像素坐标的平均；同一索引同时用于补偿和基准补偿。格数超过 25 时 BetterVision 会越界（见缺陷），复刻时应限制 $R\cdot C\le25$ 并保持判定顺序。
5. **FCPI**：nIndex 0..4 切换主界面显示（0 = 全部工位），切换后 `Sleep(500)` 再回复 PLC。
6. **结果文本格式**（位置号从 1 起、坐标 `%.3f` 像素、相似度 `%.1f%%`、全角“；”分隔、OK 绿 NG 红）和平台运动量额外文本（`%.3fmm`、`%.3f°`）若要做到界面一致应原样复刻。
7. **分离相机时的位置划分**：对象在前半、目标在后半；点胶平台目标也在前半；目标投影到对象位置时画虚线。
8. **初始化错误码位值与显示优先级**按 §5 原样复刻（状态栏只显示一条）。
9. **登录免密**：`m_nLoginTimeSet` 秒内重复登录自动填密码；运行/停止会把权限复位为一般权限，停止后必须重新登录才能进设置。密码文件存 SHA-256 小写十六进制，如要导入 BetterVision 的密码配置需同算法。
10. **显示变换顺序**：Gamma（改源图）→ Bayer → 旋转镜像 → 形态学预处理；灰度通道不裁 ROI；90° 为逆时针。形态学类型编号按**代码**（0=腐蚀、1=膨胀），不要按头文件注释（注释写反了）。
11. **布局候选表**：`m_nPlatformLayoutType` 的序号含义按 §6 的列表；越界回 0。
12. 多工位品种类型 0/1/2 的计算口径（§1.8）。

---

## 疑点与缺陷
- `DlgVisionViewShowInfo.cpp:215,260,306,352,410,455,523,592`：各 `InitBtnLayout_xPos` 用局部变量 `CLayout* m_pMainLayout` 遮蔽成员，导致内存泄漏、`OnSize` 永远不重排（945）。该类全工程无人实例化，属死代码。
- `DlgVisionViewShowInfo.cpp:103`：消息映射重复 `IDC_RADIO_INDEX4_8POS`，漏了 `INDEX5_8POS`；`:424` 5 位置布局用了 `IDC_RADIO_ALL_6POS`；`:786-801, 910-927` 10 位置只隐藏/显示前 13 个控件，5 个组合单选既不隐藏也不显示。
- `DlgWSCustomName.cpp:159`：循环条件 `it<m_nPlatformNums && MaxPlatformCustomNameNum`（常量恒真），工位数 >6 时越界；`m_bShowEdit/m_LastItem/m_LastSubItem` 构造未初始化（`OnEnKillfocusEditListItem` 253-264 可能写到随机行）。
- `DynDialogEx.h:1-2`：include 守卫两个宏名不一致（`DYND90LOGEX` vs `DYNDIALOGEX`），全靠 `#pragma once`。`DynDialogEx.cpp:262` 写 `*(WORD*)(pdest+1)=0` 偏 1 字节（经典 CDynDialogEx 缺陷，LHND 已清零所以无害）。`DynDialogItemEx.cpp:339` `(DWORD)pdest` 在 x64 截断指针；`:367` `delete` 数组应为 `delete[]`；`GetRuntimeLicense` 只声明未定义。
- `SplashScreenEx.cpp:115-124`：资源位图版居中公式用 `/4`（文件版是 `/2`），启动画面偏左上。
- `svGuiCrossVar.cpp:547-553`：`SetEnableLineCross(bEnable)` 忽略参数，也不改成员；`SetCenterXYWidthHeight` 重复调用会泄漏上次 new 的图元；`:290` 横延长线 `SetSelected(TRUE)` 没有和 `m_bEnableLineCross` 相与（竖线有）。
- `vsDisplayModule.cpp:197-204`：算出了合法化的 `mtMirrorTypeTemp` 却传了原始 `m_eMirrorType`（缺省 −1）给 `sfRotateMirror2`；`:176` Gamma 直接改源图像（源图被污染，重复调用会叠加）；`:132` `y<0` 判断两次而漏了 `h<0`；`vsVisionAlignDef.h:631` 注释“0-膨胀，1-腐蚀”与代码 `case 0: sfGrayErode` 相反。
- `VisionASMMESSAGE.h:82`：`sfGetVBObjectType` 用逻辑与 `&&` 代替位与；整个头文件是死代码。
- `VisionAlignGui.cpp:3316`：夹爪 2 十字用了夹爪 1 的颜色数组；`:2881-3005` 某类图元满 50 个时 `continue` 会跳过本结果的其余所有图元类；`:1559-1566` 九宫格版对所有位置都用同一组点且只取每个 Mark 的第 0 位置。
- `VisionAlignGui.cpp:4304-4316, 4323`：行×列 >25 时写越界；`WithIn` 找不到返回 0，与“落在第 1 格”无法区分；`SetGuiData(sc2Vector)`（4334-4353）直接改图元可见性而不改 `m_vbVisibleAlnGuiAreaRect`，随后 `UpdateGuiShow` 会按旧标志覆盖，单点高亮版本的显隐可能不生效。
- `VisionAlignGui.cpp:3593-3598`：`CVisionAlignMarkPosGui` 拷贝构造不建字体，`std::vector` 若发生拷贝，`FreeGui` 删的字体指针来源不明。
- `VisionASMDLG.cpp:481`：`pButtonArray` 只有 6 个元素却用 `[i+2]`，共享显示工位禁用了错误的按钮，工位数 ≥5 时越界（旧版数组有 8 个元素，改版后没改下标）。
- `VisionASMDLG.cpp:1066`：`nViewDisplayId > 0 || nViewDisplayId <= m_nPlatformNum` 恒真（应为 `&&`）。
- `VisionASMDLG.cpp:2604`：多工位联动时循环里调用的是 `m_vpVisionASM.at(i)`（当前工位）而不是 `at(it)`，其它工位的对位工具不会刷新。
- `VisionASMDLG.cpp:4099-4120`：`WM_UPDATE_JOB_INIT_SPLASH_SHOW` 分支缺 `break`，落入 `WM_UPDATE_DISPLAY_RC` 覆盖 `m_rcViewRect`。
- `VisionASMDLG.cpp:137-138`：管理员明文密码硬编码（"vision"/"123456"），并在免密期内预填进登录框；`:4378` 配置加载失败提示用 `i`（从 0 起）而其它提示用 `i+1`。
- `VisionASMDLG.cpp:4322-4344`：平台类型一律创建 XYD 对位流程；`:4568` ThreadUpload 注释“0 则 1 秒上传”与代码（≤5 取 5 分钟）不符，且 `criticalUpload` 从未初始化（该线程被 `if(0)` 关闭）。
- `VisionASMDLG.cpp:1188, 2301`：使用 `IDC_BTN_TEST`、`IDC_BTN_CALIBRATION_SET` 等新界面上不可见的控件，若资源里已删则 `GetDlgItem` 返回 NULL 会崩（疑似，资源未核）。
- `VisionASMDLG.cpp:3979`：`m_nSeconds > 5×m_nLoginTimeSet` 分支永远到不了（前一分支已复位）。
- `VisionASMDLG.h:268` 声明的 `UpdateLanguageResource` 无定义；`OnBtnCommunicationSet`、`OnBtnShowCtrlPannel`、`CreateGrayscaleIcon`、`GetProcessPt`、`UpdateAllGuiVisible`、`SetConstTextShow` 均为死代码或空壳。
