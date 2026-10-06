# ui-calib-01 标定相关对话框（第 1 组）

范围：`VisionASM10/` 下 25 个文件、17 224 行，全部逐段读完（都是 UTF-8 带 BOM）。涉及 13 个对话框：示教点胶位置、计算基准拾取位置、计算虚拟对象位置（2 版 + 4 版）、标定轴方向取反、固定目标验证、尺寸验证、用棋盘格靶标标定对象、用二维码标定对象、标定评价、标定结果图与诊断、二维码标定参数，以及只给了头文件的 `CDlgCalibTargetEx`。
界面上的中文标签取自 `VisionASM.rc` 中的对话框模板（已抽到 `_tmp/ui-calib-01_rc.txt`）。

## 覆盖清单

下表由脚本从源码抽出每个函数定义及其起止行（`_tmp/gen_cov.py`），描述是精读后写的；重复的编辑框、单选处理函数并为一行，函数名全部列出。

| 类::函数 | 起止行 | 一句话作用 |
|---|---|---|
| **DlgCalcCamToGlue.cpp** | | |
| CDlgCalcCamToGlue::CDlgCalcCamToGlue | 14-41 | 构造：m_nMarkSearchType=1(自动)，线程/状态栏字段清零（m_bGetGlueAxisSuccess 未初始化） |
| CDlgCalcCamToGlue::~CDlgCalcCamToGlue | 43-49 | 析构：CleanDisplayUI |
| CDlgCalcCamToGlue::DoDataExchange | 51-60 | 绑定按钮、单选 m_nMarkSearchType、扩展序号下拉 |
| CDlgCalcCamToGlue::SetVisionAlignerRef | 78-104 | 接管引擎各位置 display 与主窗口，保存旧值以便还原 |
| CDlgCalcCamToGlue::OnInitDialog | 106-126 | InitDlgItem → OnCamGrab 开始采集 → 起轮询线程 → 语言 |
| CDlgCalcCamToGlue::InitStatusUI | 128-147 | 三段状态栏 {20,300,-1} 与成功/失败图标 |
| CDlgCalcCamToGlue::InitButtonStyle | 149-155 | 按钮主题（纯外观） |
| CDlgCalcCamToGlue::InitCbbUI | 157-188 | 扩展序号下拉：启用多标定扩展时 1..Max+1，否则仅 "1" |
| CDlgCalcCamToGlue::CleanDisplayUI | 190-236 | 释放 display、十字、文本图元 |
| CDlgCalcCamToGlue::GetLanguageType | 238-260 | LANGID → 0 英文 / 1 中文 |
| CDlgCalcCamToGlue::InitDisplayUI | 262-337 | 建 pos0 显示窗：自动结果绿十字、手动蓝色可拖十字(300,300,50×50)、文字 |
| CDlgCalcCamToGlue::InitDlgItem | 339-354 | 通信未开则 OpenComm(0)；依次初始化状态栏/按钮/下拉/显示 |
| CDlgCalcCamToGlue::UpdateStatusBar | 356-361 | 刷新状态栏图标与两段文字 |
| CDlgCalcCamToGlue::OnDestroy | 363-371 | StopThread → CleanResoure → RestoreStatus |
| CDlgCalcCamToGlue::StopThread | 373-382 | 置退出标志、StopReceiveComm(0)、等待超时则 TerminateThread |
| CDlgCalcCamToGlue::RestoreStatus | 384-402 | 停采集，还原 display 与主窗口 |
| CDlgCalcCamToGlue::CleanResoure | 404-421 | 释放状态栏与图标 |
| CDlgCalcCamToGlue::WindowProc | 423-444 | 刷新图像；状态栏消息取引擎状态并清空 Info1 |
| CDlgCalcCamToGlue::OnCamGrab | 447-527 | 前 2 相机开/停采集切换，部分失败回滚 |
| CDlgCalcCamToGlue::SearchTargetPos | 652-701 | 点胶 Mark 搜索 SingleCameraGlueTargetSearchExFTGT(0,pos,0,pat)，临时改 SaveAlignPos/AutoAlign |
| CDlgCalcCamToGlue::CommGetCamToGluePlatformAxisPos | 705-716 | GetCalibAlignerTargetPlatformAxisPos(0) 通信取当前轴位 |
| CDlgCalcCamToGlue::UpdateDialogLanguage | 718-721 | 载入多语言资源 |
| CDlgCalcCamToGlue::OnBnClickedRdMarkSearchTypeAuto | 723-735 | 切换自动/手动十字可见性（单选在资源中不可见） |
| CDlgCalcCamToGlue::OnBnClickedRdMarkSearchTypeManual | 737-750 | 同上 |
| CDlgCalcCamToGlue::OnBnClickedBtnGlueSearch | 752-757 | “点胶定位”：m_nEvent=1 |
| CDlgCalcCamToGlue::OnBnClickedBtnGetGlueAxis | 759-764 | “胶针位置”：m_nEvent=2（取轴） |
| CDlgCalcCamToGlue::OnBnClickedBtnGlueCalu | 766-815 | “点胶计算”：前置检查后 ExecuteCameraToGlue(0,nEx) |
| CDlgCalcCamToGlue::OnBnClickedOk | 817-862 | 计算成功才 SaveGlueTeachInfo(nEx) 并关闭 |
| CDlgCalcCamToGlue::OnBnClickedCancel | 864-868 | 直接关闭 |
| CDlgCalcCamToGlue::ThreadReceiveData | 870-904 | 10 ms 轮询事件：1=搜索(需 m_bPlatformGlue, pat=1)，2=取轴 |
| **DlgCalcuBenchPick.cpp** | | |
| CDlgCalcuBenchPick::CDlgCalcuBenchPick | 14-59 | 构造：m_nRadio=0(0°)，各容器/标志清零 |
| CDlgCalcuBenchPick::~CDlgCalcuBenchPick | 61-130 | 析构：释放 display、十字、文本 |
| CDlgCalcuBenchPick::DoDataExchange | 132-146 | 绑定按钮、角度单选 m_nRadio、扩展下拉 |
| CDlgCalcuBenchPick::SetVisionAlignerRef | 171-197 | 接管引擎 display 与主窗口 |
| CDlgCalcuBenchPick::OnInitDialog | 199-234 | InitDlgItem → 开始采集 → 起线程 → 语言 |
| CDlgCalcuBenchPick::InitDlgItem | 236-511 | OpenComm；4 段状态栏；≤2 显示窗+绿十字；XY 中间平台禁用角度单选；扩展下拉 |
| CDlgCalcuBenchPick::UpdateStatusBar | 513-518 | 刷新状态栏 |
| CDlgCalcuBenchPick::OnDestroy | 521-569 | 停线程、释放、停采集、还原 display |
| CDlgCalcuBenchPick::WindowProc | 572-603 | WM_UPDATE_DISPLAY_IMAGE → UpdateDisplayImage |
| CDlgCalcuBenchPick::UpdateBtnLiveGrab | 607-661 | 死代码（未调用，引用不存在的 IDC_BTN_LIVE_GRAB） |
| CDlgCalcuBenchPick::UpdateShutterDisplay | 663-717 | 函数体全部注释（曝光滑条旧逻辑） |
| CDlgCalcuBenchPick::SetGUI | 722-754 | 死代码（未调用；对空容器 .at() 会抛异常） |
| CDlgCalcuBenchPick::UpdateGuiDisplay | 757-769 | 死代码（未调用） |
| CDlgCalcuBenchPick::OnBnClickedBtnSerialGrab | 771-875 | 前 2 相机开/停采集切换+回滚（日志文字与动作相反） |
| CDlgCalcuBenchPick::OnBnClickedBtnSearchObjectPos0 | 878-885 | “搜索基准对象Mark”(资源不可见)：事件 1 |
| CDlgCalcuBenchPick::OnBnClickedBtnSearchVirtualObjectPos0 | 888-895 | “获取拾取平台位置”：事件 2 → 通信取轴 |
| CDlgCalcuBenchPick::OnBnClickedBtnSearchObjectPos1 | 898-905 | “搜索基准对象位置1”：事件 3 → 搜 pos0 |
| CDlgCalcuBenchPick::OnBnClickedBtnSearchVirtualObjectPos1 | 908-915 | “搜索基准对象位置2”：事件 4 → 搜 pos1（多 Mark 时 pos0） |
| CDlgCalcuBenchPick::OnBnClickedBtnCalcuVirtualObject | 918-989 | “计算基准拾取位置”：轴位/拍照位一致性校验后 ExecuteBenchMarkPick(0,角度,nEx) |
| CDlgCalcuBenchPick::OnBnClickedOk | 992-1031 | 计算成功才 SaveBenchMarkPick() 并关闭 |
| CDlgCalcuBenchPick::OnBnClickedCancel | 1034-1042 | 记日志后关闭（注意计算时引擎已落盘） |
| CDlgCalcuBenchPick::OnTimer | 1046-1050 | 空 |
| CDlgCalcuBenchPick::ThreadReceiveData | 1054-1127 | 10 ms 轮询事件 1/2/3/4 |
| CDlgCalcuBenchPick::SearchObjectPos | 1129-1216 | 对象搜索 SingleCameraAlignerObjectSearchExFOBJ(pos,0)，画结果，临时改 SaveAlignPos/AutoAlign |
| CDlgCalcuBenchPick::SearchVirtualObjectPos | 1218-1245 | 死代码（未调用，虚拟十字容器为空） |
| CDlgCalcuBenchPick::CommGetBenchPickPlatformAxisPos | 1248-1272 | GetCalibAlignerBenchPickPlatformAxisPos(0) 通信取拾取平台轴位 |
| CDlgCalcuBenchPick::UpdateDialogLanguage | 1274-1277 | 语言资源 |
| CDlgCalcuBenchPick::OnGuiDisplayMouseMove | 1279-1323 | 状态栏第 3 段显示鼠标图像坐标与 RGB |
| CDlgCalcuBenchPick::OnBnClickedRadio | 1325-1337 | 角度单选变化写操作日志 |
| **DlgCalcuVirtualObject.cpp** | | |
| CDlgCalcuVirtualObject::CDlgCalcuVirtualObject | 15-72 | 构造：4 个编辑框缺省 "0.0000"，m_nVirtualMarkMode=0，两组成功标志各 2 个 false |
| CDlgCalcuVirtualObject::~CDlgCalcuVirtualObject | 74-143 | 析构：释放 GUI |
| CDlgCalcuVirtualObject::DoDataExchange | 145-164 | 绑定按钮、扩展下拉、4 个虚拟 Mark 编辑框、模式单选 |
| CDlgCalcuVirtualObject::SetVisionAlignerRef | 198-224 | 接管 display 与主窗口 |
| CDlgCalcuVirtualObject::OnInitDialog | 226-263 | 初始化 → 开采 → 起线程 → 语言 → 按模式刷新使能 |
| CDlgCalcuVirtualObject::InitDlgItem | 265-534 | 对象/虚拟对象各 ≤2 显示窗(+2 偏移)，提示条、状态栏、扩展下拉 |
| CDlgCalcuVirtualObject::UpdateStatusBar | 536-541 | 刷新状态栏 |
| CDlgCalcuVirtualObject::OnDestroy | 544-591 | 停线程/采集，还原 display |
| CDlgCalcuVirtualObject::WindowProc | 594-629 | 刷新图像并把对象窗图像复制到同位置虚拟窗 |
| CDlgCalcuVirtualObject::UpdateBtnLiveGrab | 633-687 | 死代码（未调用） |
| CDlgCalcuVirtualObject::UpdateShutterDisplay | 689-743 | 函数体全注释 |
| CDlgCalcuVirtualObject::SetGUI | 748-780 | 死代码 |
| CDlgCalcuVirtualObject::UpdateGuiDisplay | 783-795 | 死代码 |
| CDlgCalcuVirtualObject::OnBnClickedBtnSerialGrab | 797-900 | 采集开/停切换（按钮在资源中不可见） |
| CDlgCalcuVirtualObject::OnBnClickedBtnSearchObjectPos0 | 903-910 | 事件 1：搜对象位置1 |
| CDlgCalcuVirtualObject::OnBnClickedBtnSearchVirtualObjectPos0 | 913-920 | 事件 2：搜虚拟对象位置1 |
| CDlgCalcuVirtualObject::OnBnClickedBtnSearchObjectPos1 | 923-930 | 事件 3：搜对象位置2 |
| CDlgCalcuVirtualObject::OnBnClickedBtnSearchVirtualObjectPos1 | 933-940 | 事件 4：搜虚拟对象位置2 |
| CDlgCalcuVirtualObject::OnBnClickedBtnCalcuVirtualObject | 943-1038 | 校验搜索标志后按模式调用 CalculateObjectToVirtualMarkOffset[_NoVitualSearch] |
| CDlgCalcuVirtualObject::OnBnClickedOk | 1041-1080 | 计算成功才 SetAndSaveVirtualMarkOffset(0,偏移,扩展序号) |
| CDlgCalcuVirtualObject::OnBnClickedCancel | 1083-1091 | 记日志后关闭 |
| CDlgCalcuVirtualObject::OnTimer | 1095-1099 | 空 |
| CDlgCalcuVirtualObject::ThreadReceiveData | 1103-1139 | 10 ms 轮询事件 1..4 |
| CDlgCalcuVirtualObject::SearchObjectPos | 1141-1189 | SetDefaultObjectSearchMarkPos + SingleCameraAlignerObjectSearchExFOBJ(pos,0)，置 vbPosIndex |
| CDlgCalcuVirtualObject::SearchVirtualObjectPos | 1191-1238 | SetDefaultVirtualObjectSearchMarkPos + SingleCameraAlignerVirtualObjectSearchExFVOJ(0,pos) |
| CDlgCalcuVirtualObject::UpdateDialogLanguage | 1240-1243 | 语言资源 |
| CDlgCalcuVirtualObject::OnCbnSelchangeComboExproductIndex | 1260-1271 | 记录扩展序号变化并更新 m_nPreExProductIndex |
| IsStringPositiveNumerical | 1273-1295 | 全局函数：首字符可 ±，其余只允数字与 "."（名不副实） |
| CDlgCalcuVirtualObject::HandleEditSetFocus | 1298-1315 | 弹 vcKeyboard::ShowSignDotNum 软键盘后走失焦校验 |
| CDlgCalcuVirtualObject::HandleEditKillFocus | 1318-1334 | 校验合法则 %.4f 回写成员，否则还原 |
| CDlgCalcuVirtualObject::OnEnSetfocusEditMark1X<br>CDlgCalcuVirtualObject::OnEnKillfocusEditMark1X<br>CDlgCalcuVirtualObject::OnEnSetfocusEditMark1Y<br>CDlgCalcuVirtualObject::OnEnKillfocusEditMark1Y<br>CDlgCalcuVirtualObject::OnEnSetfocusEditMark2X<br>CDlgCalcuVirtualObject::OnEnKillfocusEditMark2X<br>CDlgCalcuVirtualObject::OnEnSetfocusEditMark2Y<br>CDlgCalcuVirtualObject::OnEnKillfocusEditMark2Y | 1336-1382（8 个） | 4 个虚拟 Mark 编辑框获/失焦 → HandleEditSetFocus/KillFocus |
| CDlgCalcuVirtualObject::SetDlgStatus | 1384-1415 | 使能某组框矩形内的全部子控件 |
| CDlgCalcuVirtualObject::OnBnClickedRadioVirtualMarkMode1 | 1417-1427 | 模式切换：手动输入时禁用虚拟搜索按钮、使能坐标偏移组框 |
| **DlgCalcuVirtualObject4.cpp** | | |
| CDlgCalcuVirtualObject4::CDlgCalcuVirtualObject4 | 13-45 | 构造：字段清零 |
| CDlgCalcuVirtualObject4::~CDlgCalcuVirtualObject4 | 47-117 | 析构：释放 GUI |
| CDlgCalcuVirtualObject4::DoDataExchange | 119-139 | 绑定 8 个搜索按钮与扩展下拉 |
| CDlgCalcuVirtualObject4::OnInitDialog | 161-181 | 初始化 → 采集 → 语言 → 起线程 |
| CDlgCalcuVirtualObject4::OnDestroy | 183-233 | 停线程/采集，还原 display |
| CDlgCalcuVirtualObject4::ThreadReceiveData | 235-303 | 事件 1..8：奇数搜对象 pos=(e-1)/2，偶数搜虚拟对象 |
| CDlgCalcuVirtualObject4::SearchObjectPos | 305-333 | SetDefaultObjectSearchMarkPos(TRUE,11) + 对象搜索 |
| CDlgCalcuVirtualObject4::SearchVirtualObjectPos | 335-364 | 虚拟对象搜索 |
| CDlgCalcuVirtualObject4::UpdateDialogLanguage | 366-369 | 语言资源 |
| CDlgCalcuVirtualObject4::SetVisionAlignerRef | 371-398 | 接管 display |
| CDlgCalcuVirtualObject4::UpdateStatusBar | 400-405 | 刷新状态栏 |
| CDlgCalcuVirtualObject4::InitDlgItem | 407-584 | ≤4 对象窗 + ≤4 虚拟窗(+4)，扩展下拉 |
| CDlgCalcuVirtualObject4::SerialCamGrab | 586-675 | ≤4 相机开/停采集+回滚 |
| CDlgCalcuVirtualObject4::OnBnClickedBtnSearchObjectPos0<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchVirtualObjectPos0<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchObjectPos1<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchVirtualObjectPos1<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchObjectPos2<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchVirtualObjectPos2<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchObjectPos3<br>CDlgCalcuVirtualObject4::OnBnClickedBtnSearchVirtualObjectPos3 | 678-758（8 个） | 8 个搜索按钮：设事件 1..8 并写日志（POS2/3 日志仍写“位置1/2”） |
| CDlgCalcuVirtualObject4::OnBnClickedBtnCalcuVirtualObject | 761-799 | 无前置检查直接 CalculateObjectToVirtualMarkOffset |
| CDlgCalcuVirtualObject4::OnBnClickedOk | 801-838 | SetAndSaveVirtualMarkOffset(0,偏移) —— 未传扩展序号 |
| CDlgCalcuVirtualObject4::WindowProc | 842-876 | 刷新并复制图像到虚拟窗；处理状态栏消息 |
| CDlgCalcuVirtualObject4::OnBnClickedCancel | 882-889 | 记日志后关闭 |
| CDlgCalcuVirtualObject4::OnCbnSelchangeComboExproductIndex | 892-902 | 日志（%s 格式化 int，未更新 Pre 序号） |
| **DlgCalibAxisDirection.cpp** | | |
| CDlgCalibAxisDirection::CDlgCalibAxisDirection | 13-20 | 构造：三个取反标志 FALSE |
| CDlgCalibAxisDirection::~CDlgCalibAxisDirection | 22-24 | 空析构 |
| CDlgCalibAxisDirection::DoDataExchange | 26-32 | X/Y/D 取反复选框 ↔ m_bReverseX/Y/D |
| CDlgCalibAxisDirection::OnInitDialog | 42-50 | 仅载入语言 |
| CDlgCalibAxisDirection::UpdateDialogLanguage | 52-55 | 语言资源 |
| CDlgCalibAxisDirection::PreTranslateMessage | 57-64 | 屏蔽 Alt+F4/Esc/Enter |
| **DlgCalibCheckByFixedTargetAligner.cpp** | | |
| CDlgCalibCheckByFixedTargetAligner::CDlgCalibCheckByFixedTargetAligner | 15-33 | 构造：m_nGetAxisOption=1(手输)，m_nSeachNums=4，标志数组清零 |
| CDlgCalibCheckByFixedTargetAligner::~CDlgCalibCheckByFixedTargetAligner | 35-39 | 空析构（置空指针） |
| CDlgCalibCheckByFixedTargetAligner::DoDataExchange | 41-49 | 轴来源单选、两表格、扩展下拉(DDX_CBIndex) |
| CDlgCalibCheckByFixedTargetAligner::OnBnClickedRadioGetAxisByComm | 162-195 | 按轴来源把轴编辑框设只读/可写（只读循环 59 个 ID，可写 40 个） |
| CDlgCalibCheckByFixedTargetAligner::OnBnClickedRadioGetAxisByInput | 198-233 | 与上函数逻辑完全相同 |
| CDlgCalibCheckByFixedTargetAligner::UpdateStatisticsList | 235-314 | 统计表：每列最大/最小/极差(%.3f) |
| CDlgCalibCheckByFixedTargetAligner::UpdateListColsOrder | 317-333 | 重排序号列 %03d |
| CDlgCalibCheckByFixedTargetAligner::InitDialogBtnAndEditControl | 335-398 | 按搜索位置数(2/3)隐藏多余按钮行 |
| CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnTargetSearchPos1<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnTargetSearchPos2<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnTargetSearchPos3<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnTargetSearchPos4 | 401-426（4 个） | “目标N拍照”：记当前序号并 ExeTargetSearch(N-1) |
| CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnObject2SearchPos1<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnObject2SearchPos2<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnObject2SearchPos3<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnObject2SearchPos4 | 429-458（4 个） | “对象N拍照”：非候补，ExeObjectSearch(N-1) |
| CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnObjectAlignerCalc | 461-495 | “对位”：全部搜索成功后 OnlineAlignExFACO(0,nEx,0,nEx,0)，成功通知父窗刷新 |
| CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnCandidate5ObjectSearchPos1<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnCandidate5ObjectSearchPos2<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnCandidate5ObjectSearchPos3<br>CDlgCalibCheckByFixedTargetAligner::OnBnClickedBtnCandidate5ObjectSearchPos4 | 498-527（4 个） | “对象N对位后拍照”：候补搜索(起始模板 4) |
| CDlgCalibCheckByFixedTargetAligner::OnNMRClickListObjectSearchImagepos | 530-545 | 图像坐标表右键菜单 |
| CDlgCalibCheckByFixedTargetAligner::OnListDelItem2 | 548-566 | 删除选中行，同步 m_nExecuteCheckTimes |
| CDlgCalibCheckByFixedTargetAligner::OnListClearAllItem2 | 569-579 | 清空图像坐标表 |
| CDlgCalibCheckByFixedTargetAligner::SetVisionAlignerRef | 581-585 | 保存引擎指针 |
| CDlgCalibCheckByFixedTargetAligner::PreTranslateMessage | 587-595 | 屏蔽 Alt+F4/Esc/Enter/Space |
| CDlgCalibCheckByFixedTargetAligner::OnInitDialog | 598-688 | 计算搜索位置数、按钮文字、扩展下拉、无 PLC 协议隐藏通信单选、初始化表与轴 |
| CDlgCalibCheckByFixedTargetAligner::OnOK | 691-695 | 通知父窗 WM_DLGDESTROY(2) |
| CDlgCalibCheckByFixedTargetAligner::OnCancel | 698-702 | 同上 |
| CDlgCalibCheckByFixedTargetAligner::ClearListCtrl | 705-720 | 清空表格数据列 |
| CDlgCalibCheckByFixedTargetAligner::InitDlgListControl | 724-777 | 建图像坐标表(拍照次数+每位置 X/Y)与统计表 3 行 |
| CDlgCalibCheckByFixedTargetAligner::InitAxisData | 781-1023 | 偏差框置 0；用当前产品标定数据的平台轴位填对象/目标行(UVW 平台换算) |
| CDlgCalibCheckByFixedTargetAligner::InitAxisTextInfo | 1025-1056 | UVW 平台改轴标签 X1/X2/Y 或 X/Y1/Y2 |
| CDlgCalibCheckByFixedTargetAligner::UpdateTargetAxisInfo | 1058-1084 | 父窗回调：把 PLC 轴位写入当前目标行 |
| CDlgCalibCheckByFixedTargetAligner::UpdateObjectAxisInfo | 1086-1141 | 父窗回调：把 PLC 轴位写入当前对象行或候补行 |
| CDlgCalibCheckByFixedTargetAligner::ExeObjectSearch | 1143-1260 | 手输轴写入协议当前轴位后 OnSerialCameraAlignerObjectSearchCandidateExFOBC(0,{pos},候补?4:0) |
| CDlgCalibCheckByFixedTargetAligner::ExeTargetSearch | 1262-1353 | 同上，目标 OnSerialCameraAlignerTargetSearchCandidateExFTGC({pos(+半数)},0,0) |
| CDlgCalibCheckByFixedTargetAligner::UpdateProcessInfo | 1355-1506 | 显示对位移动量；手输模式下候补轴=对象轴+移动量 |
| CDlgCalibCheckByFixedTargetAligner::UpdateImagePosDataList | 1508-1567 | 候补搜索结果按行累积到图像坐标表 |
| CDlgCalibCheckByFixedTargetAligner::UpdateDialogLanguage | 1569-1572 | 语言资源 |
| CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEdit_Keyboard | 1574-1600 | 可写时记旧值并弹数字键盘 |
| CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEdit | 1602-1614 | 非数字回填旧值 |
| CDlgCalibCheckByFixedTargetAligner::IsStringNumerical | 1616-1638 | 首字符可 ±，其余数字与 "." |
| CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisX1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisY1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisD1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisX2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisY2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisD2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisX3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisY3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisD3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisX4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisY4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosTargetAxisD4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisX1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisY1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisD1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisX2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisY2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisD2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisX3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisY3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisD3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisX4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisY4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosObjectAxisD4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisX1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisY1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisD1<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisX2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisY2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisD2<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisX3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisY3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisD3<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisX4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisY4<br>CDlgCalibCheckByFixedTargetAligner::OnEnSetfocusEditValPosCandidateObjectAxisD4 | 1640-1822（36 个） | 36 个轴编辑框获焦 → OnEnSetfocusEdit_Keyboard(本 ID) |
| CDlgCalibCheckByFixedTargetAligner::OnCbnSelchangeComboExproductCheckBySize | 1824-1842 | 切换扩展：重载轴、清表、清搜索标志 |
| CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisX1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisY1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisD1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisX2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisY2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisD2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisX3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisY3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisD3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisX4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisY4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosTargetAxisD4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisX1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisY1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisD1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisX2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisY2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisD2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisX3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisY3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisD3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisX4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisY4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosObjectAxisD4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisX1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisY1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisD1<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisX2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisY2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisD2<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisX3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisY3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisD3<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisX4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisY4<br>CDlgCalibCheckByFixedTargetAligner::OnEnKillfocusEditValPosCandidateObjectAxisD4 | 1845-2027（36 个） | 36 个轴编辑框失焦 → OnEnKillfocusEdit(本 ID) |
| **DlgCalibCheckBySize.cpp** | | |
| CDlgCalibCheckBySize::CDlgCalibCheckBySize | 13-30 | 构造：轴来源=1(手输)，m_nSeachNums=4，m_nDistanceNums=4 |
| CDlgCalibCheckBySize::~CDlgCalibCheckBySize | 32-37 | 空析构 |
| CDlgCalibCheckBySize::DoDataExchange | 39-49 | 四张表、轴来源单选、扩展下拉 |
| CDlgCalibCheckBySize::OnInitDialog | 102-251 | 算搜索位置数、标题(对象/目标尺寸验证)、日志文件名、扩展、初始化表与轴 |
| CDlgCalibCheckBySize::InitDialogBtnAndEditControl | 255-369 | 关联验证改按钮为“目标%d拍照”；按位置数隐藏行 |
| CDlgCalibCheckBySize::InitDlgListControl | 372-686 | 图像/平台坐标表 5 列；按位置数决定距离名与距离个数 |
| CDlgCalibCheckBySize::OnBnClickedBtnObjectSearchPos1 | 689-693 | 搜索位置 0 |
| CDlgCalibCheckBySize::ClearListCtrl | 696-711 | 清空表格数据列 |
| CDlgCalibCheckBySize::UpdateImagePosDataList | 712-746 | 换位置先清表，再追加一行图像/平台坐标(%.2f) |
| CDlgCalibCheckBySize::UpdateStatisticsList | 747-826 | 每列最大/最小/极差 |
| CDlgCalibCheckBySize::OnBnClickedBtnObjectSearchPos2 | 830-834 | 搜索位置 1 |
| CDlgCalibCheckBySize::OnNMRClickListObjectSizeShow | 837-852 | 尺寸表右键菜单 |
| CDlgCalibCheckBySize::OnListDelItem | 855-872 | 删除尺寸表选中行并同步检查次数 |
| CDlgCalibCheckBySize::OnNMRClickListImagepos | 875-890 | 图像表右键菜单 |
| CDlgCalibCheckBySize::OnListDelItem2 | 895-905 | 删除图像表选中行 |
| CDlgCalibCheckBySize::UpdateListColsOrder | 909-925 | 重排序号列 |
| CDlgCalibCheckBySize::OnListClearAllItem2 | 928-934 | 清空图像表 |
| CDlgCalibCheckBySize::OnListClearAllItem | 937-946 | 清空尺寸表并同步检查次数 |
| CDlgCalibCheckBySize::SetVisionAlignerRef | 948-951 | 保存引擎指针 |
| CDlgCalibCheckBySize::OnCancel | 953-958 | 通知父窗 WM_DLGDESTROY(1) |
| CDlgCalibCheckBySize::OnOK | 961-966 | 同上 |
| CDlgCalibCheckBySize::PreTranslateMessage | 969-977 | 屏蔽 Alt+F4/Esc/Enter/Space |
| CDlgCalibCheckBySize::UpdateAlignerObjectSizeInfo | 980-996 | 父窗回调：对象尺寸追加一行(%.2f) |
| CDlgCalibCheckBySize::UpdateAlignerTargetSizeInfo | 998-1012 | 父窗回调：目标尺寸追加一行 |
| CDlgCalibCheckBySize::OnBnClickedRadioGetAxisByComm | 1015-1052 | 轴编辑框只读/可写切换(19 个 ID) |
| CDlgCalibCheckBySize::InitAxisData | 1055-1193 | 用当前产品标定轴位填编辑框（标定/关联、分离、扩展区分） |
| CDlgCalibCheckBySize::InitAxisTextInfo | 1195-1214 | UVW 平台轴标签 |
| CDlgCalibCheckBySize::OnBnClickedRadioGetAxisByInput | 1216-1250 | 与上同逻辑 |
| CDlgCalibCheckBySize::ExeSearch | 1252-1430 | 手输轴写协议后按标定/关联、多 Mark 规则调用对象/目标候补搜索 |
| CDlgCalibCheckBySize::UpdateAxisInfo | 1432-1458 | 父窗回调：PLC 轴位写入当前行 |
| CDlgCalibCheckBySize::OnBnClickedBtnObjectSearchPos3 | 1462-1466 | 搜索位置 2 |
| CDlgCalibCheckBySize::OnBnClickedBtnObjectSearchPos4 | 1469-1473 | 搜索位置 3 |
| CDlgCalibCheckBySize::OnBnClickedBtnObjectSizeCalc | 1476-1530 | “尺寸计算”：全部搜索成功 → PostMessage(父,WM_CALCSIZE,1) → 清标志 |
| CDlgCalibCheckBySize::UpdateDialogLanguage | 1532-1535 | 语言资源 |
| CDlgCalibCheckBySize::OnEnSetfocusEdit_Keyboard | 1537-1562 | 可写时记旧值并弹键盘 |
| CDlgCalibCheckBySize::OnEnKillfocusEdit | 1564-1576 | 非数字回填旧值 |
| CDlgCalibCheckBySize::IsStringNumerical | 1578-1600 | 数字校验 |
| CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisX1<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisY1<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisD1<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisX2<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisY2<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisD2<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisX3<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisY3<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisD3<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisX4<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisY4<br>CDlgCalibCheckBySize::OnEnSetfocusEditValPosAxisD4 | 1602-1671（12 个） | 12 个轴编辑框获焦 → OnEnSetfocusEdit_Keyboard |
| CDlgCalibCheckBySize::OnCbnSelchangeComboExproductCheckBySize | 1673-1741 | 切换扩展：重载轴、清两表、清标志、写日志“当前扩展序号” |
| CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisX1<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisY1<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisD1<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisX2<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisY2<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisD2<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisX3<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisY3<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisD3<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisX4<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisY4<br>CDlgCalibCheckBySize::OnEnKillfocusEditValPosAxisD4 | 1744-1813（12 个） | 12 个轴编辑框失焦 → OnEnKillfocusEdit |
| **DlgCalibObjectUseBoard.cpp** | | |
| CDlgCalibObjectUseBoard::CDlgCalibObjectUseBoard | 13-64 | 构造：16 个板坐标缺省 "0.0000"，m_nSearchMode=0 |
| CDlgCalibObjectUseBoard::~CDlgCalibObjectUseBoard | 66-118 | 析构：释放 display、十字、板/图像坐标容器 |
| CDlgCalibObjectUseBoard::DoDataExchange | 120-149 | 扩展下拉、板尺寸 X/Y、对象1..4 位置0/1 的列号X/行号Y、搜索模式单选 |
| CDlgCalibObjectUseBoard::OnDestroy | 210-258 | 停线程/采集，还原 display |
| CDlgCalibObjectUseBoard::SetVisionAlignerRef | 260-286 | 接管 display 与主窗口 |
| CDlgCalibObjectUseBoard::UpdateDialogLanguage | 288-291 | 语言资源 |
| CDlgCalibObjectUseBoard::InitDlgItem | 294-418 | 对象位置显示窗、状态栏、扩展、按模式显隐按钮、建 2 组板/图像坐标容器 |
| CDlgCalibObjectUseBoard::SetGUI | 420-477 | 每窗两个可拖十字“移动位置1/2” |
| CDlgCalibObjectUseBoard::CameraGrab | 479-566 | 全部位置相机开/停采集切换+回滚 |
| CDlgCalibObjectUseBoard::UpdateDlgData | 568-787 | TRUE：编辑框→板坐标与板尺寸；FALSE：标定数据→编辑框 |
| CDlgCalibObjectUseBoard::UpdateDlgItem | 789-880 | 按对象位置数隐藏多余窗与编辑框 |
| CDlgCalibObjectUseBoard::ThreadReceiveData | 882-924 | 100 ms 轮询：1 手动取点，2/3 自动搜移动位置1/2 |
| CDlgCalibObjectUseBoard::SearchObjectPosManual | 926-996 | 把两个十字中心作为各位置两组图像点 |
| CDlgCalibObjectUseBoard::SearchObjectPosAuto1 | 998-1025 | SingleCameraCalibBoardSearch(0,pos,0)，十字移到结果 |
| CDlgCalibObjectUseBoard::SearchObjectPosAuto2 | 1027-1054 | SingleCameraCalibBoardSearch(0,pos,1) |
| CDlgCalibObjectUseBoard::UpdateStatusBar | 1057-1062 | 刷新状态栏 |
| CDlgCalibObjectUseBoard::IsStringNumerical | 1064-1086 | 数字校验 |
| CDlgCalibObjectUseBoard::OnInitDialog | 1088-1117 | 初始化、显隐、GUI、读数据、采集、语言、通信、起线程 |
| CDlgCalibObjectUseBoard::WindowProc | 1122-1146 | 刷新图像与状态栏 |
| CDlgCalibObjectUseBoard::OnBnClickedRadioManualSearch | 1148-1183 | 手动/自动模式切换按钮显隐（两单选共用） |
| CDlgCalibObjectUseBoard::OnBnClickedBtnSearchObjectAll | 1185-1190 | 事件 1（手动取点） |
| CDlgCalibObjectUseBoard::OnBnClickedBtnAutoSearchObjectPos1 | 1193-1198 | 事件 2 |
| CDlgCalibObjectUseBoard::OnBnClickedBtnAutoSearchObjectPos2 | 1201-1206 | 事件 3 |
| CDlgCalibObjectUseBoard::OnBnClickedBtnCalibObjectPos | 1212-1403 | “标定对象位置”：检查点齐全后逐位置 ExecuteCalibrateBoard(...,pos+PosNum*nEx,1) |
| CDlgCalibObjectUseBoard::OnBnClickedOk | 1406-1489 | 全部成功→自动复制或 SetCurCalibratedInfo+SaveCalibratedInfoToCurProduct |
| CDlgCalibObjectUseBoard::OnKillfocusEditValCalibBoardSizeX<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibBoardSizeY<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject1PosY0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject1PosX0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject2PosY0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject2PosX0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject1PosY1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject1PosX1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject2PosY1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject2PosX1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject3PosY0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject3PosX0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject4PosY0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject4PosX0<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject3PosY1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject3PosX1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject4PosY1<br>CDlgCalibObjectUseBoard::OnKillfocusEditValCalibrationObject4PosX1 | 1492-2393（18 个） | 板尺寸/行列号编辑框失焦：数字校验，%.4f 回写成员 |
| CDlgCalibObjectUseBoard::OnSetfocusEditValCalibBoardSizeX<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibBoardSizeY<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject1PosY0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject1PosX0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject2PosY0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject2PosX0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject1PosY1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject1PosX1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject2PosY1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject2PosX1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject3PosY0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject3PosX0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject4PosY0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject4PosX0<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject3PosY1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject3PosX1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject4PosY1<br>CDlgCalibObjectUseBoard::OnSetfocusEditValCalibrationObject4PosX1 | 1514-2423（18 个） | 获焦：弹数字键盘，改动写日志，再走失焦校验 |
| CDlgCalibObjectUseBoard::OnBnClickedButtonPos1CameraShutter<br>CDlgCalibObjectUseBoard::OnBnClickedButtonPos2CameraShutter<br>CDlgCalibObjectUseBoard::OnBnClickedButtonPos3CameraShutter<br>CDlgCalibObjectUseBoard::OnBnClickedButtonPos4CameraShutter | 2431-2452（4 个） | 曝光按钮：空实现（资源中不可见） |
| **DlgCalibObjectUseCode.cpp** | | |
| CDlgCalibObjectUseCode::CDlgCalibObjectUseCode | 14-46 | 构造：字段清零 |
| CDlgCalibObjectUseCode::~CDlgCalibObjectUseCode | 48-67 | 析构：移除标定图元后删除 display |
| CDlgCalibObjectUseCode::DoDataExchange | 69-75 | 提示条与扩展下拉 |
| CDlgCalibObjectUseCode::SetVisionAlignerRef | 99-127 | 接管 display 与主窗口 |
| CDlgCalibObjectUseCode::SetSysInfoStringsRef | 130-133 | 保存字符串表指针 |
| CDlgCalibObjectUseCode::EnableSysKeyboard | 135-138 | 软键盘开关 |
| CDlgCalibObjectUseCode::InitDlgItem | 141-242 | 显示窗+标定图元、状态栏、扩展；启用搜索曝光时按产品 DM 参数切曝光 |
| CDlgCalibObjectUseCode::UpdateDlgItem | 244-290 | 按对象位置数隐藏窗与按钮 |
| CDlgCalibObjectUseCode::WindowProc | 293-330 | 图像/状态栏/标定图元显示消息 |
| CDlgCalibObjectUseCode::ThreadReceiveData | 333-390 | 100 ms 轮询事件 1..4 → DmCodeSearch(0..3) |
| CDlgCalibObjectUseCode::CameraGrab | 393-483 | 全部相机开/停采集+回滚 |
| CDlgCalibObjectUseCode::DmCodeSearch | 486-504 | SingleCameraCalibDmCodeSearch(0,pos) |
| CDlgCalibObjectUseCode::UpdateStatusBar | 507-512 | 刷新状态栏 |
| CDlgCalibObjectUseCode::UpdateDialogLanguage | 514-517 | 语言资源 |
| CDlgCalibObjectUseCode::OnInitDialog | 520-545 | 初始化、采集、通信、起线程、语言 |
| CDlgCalibObjectUseCode::OnDestroy | 548-593 | 停线程/采集，还原 display |
| CDlgCalibObjectUseCode::OnBnClickedButtonPos1CameraShutter | 596-599 | 空实现 |
| CDlgCalibObjectUseCode::OnBnClickedButtonPos2CameraShutter | 602-605 | 空实现 |
| CDlgCalibObjectUseCode::OnBnClickedBtnSearchObject0MovePos0 | 608-613 | 事件 1 |
| CDlgCalibObjectUseCode::OnBnClickedBtnSearchObject1MovePos0 | 616-621 | 事件 2 |
| CDlgCalibObjectUseCode::OnBnClickedBtnSearchObject2MovePos0 | 623-628 | 事件 3 |
| CDlgCalibObjectUseCode::OnBnClickedBtnSearchObject3MovePos0 | 631-636 | 事件 4 |
| CDlgCalibObjectUseCode::OnBnClickedBtnSetDmcodeParam | 640-663 | 停采集→弹 DM 码参数对话框(靶标标定模式)→恢复采集 |
| CDlgCalibObjectUseCode::OnBnClickedBtnCalibObjectPos | 666-785 | 逐位置取角点图像/标签坐标 → ExecuteCalibrateDmCodeBoard(...,图像中心) |
| CDlgCalibObjectUseCode::OnBnClickedOk | 788-861 | 全部成功→复制或保存标定，并清空 DM 码工具结果 |
| **DlgCalibrateEvaluate.cpp** | | |
| CDlgCalibrateEvaluate::CDlgCalibrateEvaluate | 13-18 | 构造 |
| CDlgCalibrateEvaluate::~CDlgCalibrateEvaluate | 20-23 | 析构 |
| CDlgCalibrateEvaluate::DoDataExchange | 25-29 | 绑定评价表 |
| CDlgCalibrateEvaluate::SetVisionAlignerRef | 39-42 | 保存引擎指针 |
| CDlgCalibrateEvaluate::OnInitDialog | 45-260 | 建 17 行评价项、按位置/扩展建列，逐列 ShowCalibrateResult |
| CDlgCalibrateEvaluate::FixCalibrateResultImageAnaysisData | 262-1218 | 基于 12 个标定图像点按平台类型做 9 项走位分析（阈值 20 px） |
| CDlgCalibrateEvaluate::ShowCalibrateResult | 1220-1376 | 取标定结果，写 h0/h4、基准坐标、轴位、旋转中心误差、分辨率、轴夹角、视野 |
| **DlgCalibResult.cpp** | | |
| tfGet3PointCenter | 10-30 | 全局函数：三点外接圆圆心（线性方程组 Cramer 解） |
| CDlgCalibResult::CDlgCalibResult<br>CDlgCalibResult::CDlgCalibResult | 36-39; 41-52 | 两个构造：默认构造不初始化任何成员；带参构造保存引擎与位置 |
| CDlgCalibResult::~CDlgCalibResult | 54-57 | 析构 |
| CDlgCalibResult::DoDataExchange | 59-64 | 扩展、位置下拉 |
| CDlgCalibResult::OnBnClickedOk | 80-84 | 关闭 |
| CDlgCalibResult::OnInitDialog | 87-137 | 拆出扩展序号与位置序号，填两下拉，ShowCalibResult |
| CDlgCalibResult::OnCbnSelchangeComboCalibResultExtent | 140-145 | 切换扩展后重画 |
| CDlgCalibResult::OnCbnSelchangeComboCalibResultPos | 147-152 | 切换位置后重画 |
| CDlgCalibResult::OnBnClickedBtnCalibResultDetail | 154-168 | GetCalibratedResultDetailDescription 文本框 |
| CDlgCalibResult::CalibResultDiagnose | 170-367 | 5 条诊断规则生成“异常信息/详细信息” |
| CDlgCalibResult::OnBnClickedBtnCalibResultDiagnose | 369-388 | 开关 m_bIsShowCalibrateEvaluate：弹评价表或诊断文本 |
| CDlgCalibResult::OnShowWindow | 391-396 | 空 |
| CDlgCalibResult::ShowCalibResult | 398-578 | 画训练图、12 点轨迹、旋转中心与半径线，静默诊断 |
| CDlgCalibResult::UpdateDialogLanguage | 580-583 | 语言资源 |
| **DlgCalibTargetDmCodeParam.cpp** | | |
| CDlgCalibTargetDmcodeParam::CDlgCalibTargetDmcodeParam | 14-58 | 构造：字段缺省(个数1/时间1000/单元1/阈值16/镜像2/方法0/采样1/尺寸20~500)，建 GUID、10 个临界区 |
| CDlgCalibTargetDmcodeParam::~CDlgCalibTargetDmcodeParam | 60-86 | 析构：删临界区、状态栏、图标、清 GUI 容器 |
| CDlgCalibTargetDmcodeParam::DoDataExchange | 88-116 | 全部参数控件、位置单选、显示类型、复制源与 10 个目标勾选 |
| CDlgCalibTargetDmcodeParam::OnInitDialog | 174-183 | 语言 → InitDlgItem → 读当前位置参数 → 开始采集 |
| CDlgCalibTargetDmcodeParam::UpdateStatusBar | 184-189 | 刷新状态栏 |
| CDlgCalibTargetDmcodeParam::OnDestroy | 191-197 | 空 |
| CDlgCalibTargetDmcodeParam::OnEnSetfocusEditValDMCodeMaxNum<br>CDlgCalibTargetDmcodeParam::OnEnSetfocusEditValDMCodeMaxTime<br>CDlgCalibTargetDmcodeParam::OnEnSetfocusEditValDMCodeGridSize<br>CDlgCalibTargetDmcodeParam::OnEnSetfocusEditValDMCodeGridThre<br>CDlgCalibTargetDmcodeParam::OnEnSetfocusEditSampleLevel<br>CDlgCalibTargetDmcodeParam::OnEnSetfocusEditMinBarSize<br>CDlgCalibTargetDmcodeParam::OnEnSetfocusEditMaxBarSize | 199-1695（7 个） | 参数编辑框获焦：弹键盘、写日志（采样/最小/最大三项末尾误调 MaxNum 的失焦） |
| CDlgCalibTargetDmcodeParam::OnEnKillfocusEditValDMCodeMaxNum<br>CDlgCalibTargetDmcodeParam::OnEnKillfocusEditValDMCodeMaxTime<br>CDlgCalibTargetDmcodeParam::OnEnKillfocusEditValCodeGridSize<br>CDlgCalibTargetDmcodeParam::OnEnKillfocusEditValCodeGridThre<br>CDlgCalibTargetDmcodeParam::OnEnKillfocusEditSampleLevel<br>CDlgCalibTargetDmcodeParam::OnEnKillfocusEditMinBarSize<br>CDlgCalibTargetDmcodeParam::OnEnKillfocusEditMaxBarSize | 229-1716（7 个） | 参数编辑框失焦：正数校验，整数项 %d / 浮点项 %.4f 回写（采样/尺寸三项误用 %.4f） |
| CDlgCalibTargetDmcodeParam::IsStringNumerical | 400-422 | 首字符可 ± |
| CDlgCalibTargetDmcodeParam::IsStringPositiveNumerical | 424-446 | 首字符只允 +，不接受负号 |
| CDlgCalibTargetDmcodeParam::OnBnClickedOk | 448-475 | 存当前位置→tmp 拷到正式参数与产品 m_vDMcodeCalib → SaveProductDataInfo |
| CDlgCalibTargetDmcodeParam::OnPosChange | 477-500 | 存旧位置参数、冻结旧相机、读新位置参数、开始采集新位置 |
| CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos1<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos2<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos3<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos4<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos5<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos6<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos7<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos8<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos9<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoPos10 | 501-644（10 个） | 位置单选 → OnPosChange |
| CDlgCalibTargetDmcodeParam::OnDmcodemirrorChange | 510-524 | 镜像模式变化写日志 |
| CDlgCalibTargetDmcodeParam::OnDeCodeMethodChange | 526-556 | 解码方法变化写日志 |
| CDlgCalibTargetDmcodeParam::OnBnClickedCheckDmcoderedecode | 558-572 | “重新检测”变化写日志 |
| CDlgCalibTargetDmcodeParam::OnBnClickedCheckDmcodeoutpoint | 575-589 | “显示外围点”变化写日志 |
| CDlgCalibTargetDmcodeParam::UpdateDialogLanguage | 647-650 | 语言资源 |
| CDlgCalibTargetDmcodeParam::SetLogLevel | 652-655 | 设置日志级别 |
| CDlgCalibTargetDmcodeParam::OnCancel | 657-690 | 全部位置曝光还原为进入前值 |
| CDlgCalibTargetDmcodeParam::DestroyWindow | 693-709 | 停采集，还原 display 与主窗口 |
| CDlgCalibTargetDmcodeParam::WindowProc | 712-742 | 当前位置新图像克隆到输入图并刷新；标定图元刷新 |
| CDlgCalibTargetDmcodeParam::UpdateBtnDisplay | 744-782 | 按采集状态切换按钮文字与使能 |
| CDlgCalibTargetDmcodeParam::OnBnClickedBtnGrabImage | 783-840 | 当前位置相机采集/停止切换 |
| CDlgCalibTargetDmcodeParam::OnBnClickedBtnLoadImage | 843-879 | 按扩展名读 bmp/jpg/png 到当前位置输入图 |
| CDlgCalibTargetDmcodeParam::OnCbnSelchangeComboImageType | 882-887 | 切换显示类型 |
| CDlgCalibTargetDmcodeParam::SetVisionASMRef | 888-965 | 接管 display，记录所有位置进入前曝光 |
| CDlgCalibTargetDmcodeParam::InitDlgItem | 967-1142 | 位置单选显隐/分机禁用、显示控件、两个搜索矩形缺省、状态栏、读参数、复制控件 |
| CDlgCalibTargetDmcodeParam::CopyParameter | 1144-1155 | 复制角点/解码参数、重检、两个矩形、图像尺寸（不含曝光） |
| CDlgCalibTargetDmcodeParam::UpdateDlgData | 1157-1218 | 控件 ↔ m_vtmpDmCodeParam（存到旧位置，读自当前位置） |
| CDlgCalibTargetDmcodeParam::UpdateTrainGui | 1220-1235 | 显示/隐藏两个搜索矩形，并按图像尺寸缩放 |
| CDlgCalibTargetDmcodeParam::AddGuiTrainGraphicsToDisplay | 1236-1248 | 把两个矩形加入交互容器 |
| CDlgCalibTargetDmcodeParam::UpdateResultGui | 1249-1314 | 显示/隐藏 DM 码结果图元 |
| CDlgCalibTargetDmcodeParam::CreateGUID | 1316-1324 | 生成 GUID 作为图元 key 前缀 |
| CDlgCalibTargetDmcodeParam::PostMessageUpdateGuiCalibrateTargetGraphics | 1325-1328 | 投递图元刷新消息 |
| CDlgCalibTargetDmcodeParam::OnBnClickedBtnTest | 1330-1369 | 用当前参数 SearchDmCode，显示角点数、码值、耗时 |
| CDlgCalibTargetDmcodeParam::AddGuiResultGraphicsToDisplay | 1371-1419 | 把 CGuiGraphics 的十字/折线加入静态容器 |
| CDlgCalibTargetDmcodeParam::UpdateGuiDisplay | 1421-1449 | 按显示类型 0/1/2 设置图像与图元 |
| CDlgCalibTargetDmcodeParam::OnBnClickedBtnDmcodeFullImage | 1453-1462 | DM 码区设为图像中心 98% 尺寸 |
| CDlgCalibTargetDmcodeParam::OnBnClickedBtnCornersFullImage | 1465-1474 | 角点区设为全图 |
| CDlgCalibTargetDmcodeParam::OnBnClickedBtnShutterSetting | 1477-1506 | 弹曝光子对话框，确定则写 m_dShutter，否则还原曝光 |
| CDlgCalibTargetDmcodeParam::SetGuiByImage | 1508-1526 | 图像尺寸变化 ≥10 px 时按比例缩放两个矩形 |
| CDlgCalibTargetDmcodeParam::SetIsBoardCalibrate | 1528-1531 | 设置是否靶标标定模式 |
| CDlgCalibTargetDmcodeParam::OnBnClickedRdoDmcodeMethodDefault<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoDecodeMethodVsb | 1534-1538; 1541-1545 | 解码方法单选 → OnDeCodeMethodChange |
| CDlgCalibTargetDmcodeParam::OnBnClickedRdoMirrorModeClose<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoMirrorModeOpen<br>CDlgCalibTargetDmcodeParam::OnBnClickedRdoMirrorModeAny | 1548-1552; 1555-1559; 1562-1566 | 镜像单选 → OnDmcodemirrorChange |
| CDlgCalibTargetDmcodeParam::OnBnClickedButtonCopy | 1719-1737 | 按勾选把源位置参数复制到目标位置 |

**头文件里的宏、类型和内联函数**

| 名称 | 位置 | 作用 |
|---|---|---|
| `MAXDMCODENUM` = 10（旧值 8 已注释） | DlgCalibTargetDmCodeParam.h:16-17 | DM 码参数数组和位置单选的上限 |
| `ThreadEvent` 枚举：0 无、1 对象移动位置1搜索、2 目标移动位置1搜索、3 对象移动位置2、4 目标移动位置2、5 取基准轴位、6 发送目标图像坐标、7 获取目标图像坐标 | DlgCalibTargetEx.h:12-22 | 目标关联对话框后台线程的事件码 |
| CDlgCalcCamToGlue::SetSysInfoStringsRef / CDlgCalcuBenchPick::SetSysInfoStringsRef / CDlgCalcuVirtualObject::SetSysInfoStringsRef / CDlgCalcuVirtualObject4::SetSysInfoStringsRef / CDlgCalibTargetDmcodeParam::SetSysInfoStringsRef / CDlgCalibTargetEx::SetSysInfoStringsRef | 各 .h 内联（26 / 72 / 73 / 110 / 80 / 39） | 保存字符串表指针（基本未用，语言统一走 g_vsLanguage） |
| CDlgCalibCheckByFixedTargetAligner::EnableSysKeyboard / CDlgCalibCheckBySize::EnableSysKeyboard / CDlgCalibObjectUseBoard::EnableSysKeyboard / CDlgCalibTargetDmcodeParam::EnableSysKeyboard / CDlgCalibTargetEx::EnableSysKeyboard | .h:33 / 35 / 67 / 75 / 38 | 软键盘开关 |
| CDlgCalibAxisDirection::SetSysInfoStringsRef | DlgCalibAxisDirection.h:24-25 | 整段被注释 |
| CDlgCalibCheckBySize::UpdateImagePosAndPlatformPosInfo | DlgCalibCheckBySize.h:97 | 只有声明没有实现 |
| CDlgCalcuBenchPick::GetManualSearchResult、CDlgCalcuVirtualObject::GetManualSearchResult | .h:76 / 77 | 只有声明没有实现 |
| CDlgCalibTargetEx：SetVisionAlignerRef、EnableSysKeyboard、SetSysInfoStringsRef、InitDlgItem、InitStatusBar、InitButtonStyle、InitGuiDisplay、InitDlgItemStatus、InitDlgLayout、InitDlgLayoutByPosNum2/4/6/8/10、UpdateStatusBar、UpdateDialogLanguage、UpdateCameraShutter、ResetCameraShutter、SetCalibTargetShutter、UpdateMarkImageShow、OpenComm、GrabCamera、CreateThread、ThreadReceiveData、DmCodeSearch、SearchObjectMovePos1/2、SearchTargetMovePos1/2、CommGetBasePlatformAxisPos、CommSendTargetImagePos、CommGetTargetImagePos、SetCalibTargetSearchTool、OpenDlgSearch、CalibCaluTarget、CalibCaluObject、CreateMultipleDirectory、SaveCalibSearchImage、GetCalibResultCString、SaveCSVFile、OnBnClickedOk、OnBnClickedCancel、OnInitDialog、PreTranslateMessage、WindowProc、OnDestroy、OnGuiDisplayDblClk、OnBnClickSearch、OnBnClickSetCameraShutter、OnBnClickedBtnCommGetPlatformAxisPos、OnBnClickedBtnSendTargetImagePos、OnBnClickedBtnGetTarImagePos、OnBnClickedBtnLoadLastCalibmark、OnBnClickedBtnSetDmcodeParam、OnCbnSelchangeComboExproductIndex、OnBnClickedBtnCalibCalc、RecordCalibTargetVisionAlign、RecordCalibTargetAlignToolData | DlgCalibTargetEx.h:37-236 | 只有声明，实现在 .cpp（不在本分片） |

**已注释掉的旧实现**（不参与编译）：CamToGlue 里的 `SearchObjectPos`、旧版 `SearchTargetPos`、旧版 `ThreadReceiveData`（DlgCalcCamToGlue.cpp:530-649、906-963）；VirtualObject 里的 `OnBnClickedRadioExProductIndex0`（DlgCalcuVirtualObject.cpp:1245-1257）；BenchPick 与 VirtualObject 两份 `UpdateShutterDisplay` 的函数体。

## 工作原理

### 0. 各对话框共用的框架

- **接管显示**：`SetVisionAlignerRef` 把引擎每个位置的 `GetPosDisplay(i)` 存起来，换成 NULL 或本窗口自己的 display，再把 `SetMainWnd(this)`，让引擎的 `WM_UPDATE_DISPLAY_IMAGE` 和 `WM_UPDATE_STATUSBAR_INFO` 投到本窗口；`OnDestroy` 或 `RestoreStatus` 时原样还原（例如 DlgCalcCamToGlue.cpp:78-104、384-402）。复刻时要做成“临时借用引擎显示通道，退出必还”。
- **后台轮询线程**：按钮只设 `m_nEvent`，`ThreadReceiveData` 每 10 ms（拾取、点胶、虚拟对象）或 100 ms（靶标、二维码）检查一次，处理完把事件清 0（DlgCalcuBenchPick.cpp:1054-1127）。所有搜索和通信都在这个线程里跑。退出流程：`m_bExitThread=TRUE` → `StopReceiveComm(0)` → 等 `WAIT_THREAD_QUIT_TIME`，超时就 `TerminateThread`。
- **采集开关**：进入对话框时调一次“采集切换”，开始连续采集；两路（或 4 路、全部位置）相机逐个 Grab/Freeze，只要一路失败，就把成功的那几路回滚到原状态，并在状态栏列出失败的位置（DlgCalcCamToGlue.cpp:447-527）。
- **扩展序号（单平台多标定扩展）**：`SysPlatformInfo.m_bEnableMultiCalibExtension` 为真时显示下拉框，选项是 1..`m_nMultiCalibExtensionMaxNum+1`，内部用 0 起的序号。存储下标的公式是 `标定下标 = 位置 + PosNum × 扩展序号`（DlgCalibObjectUseBoard.cpp:1305、DlgCalibrateEvaluate.cpp:238）。
- **搜索时临时开关**：拾取和点胶对话框在搜索前把 `optInfo.m_bSaveAlignPos=TRUE`、`m_bAutoAlign=FALSE`，让引擎把轴位存下来而且不自动对位，搜完再恢复（DlgCalcuBenchPick.cpp:1162-1215）。
- **`SetDefaultObjectSearchMarkPos(TRUE)`**：只在对象相机和目标相机分开（`m_bTargetObjectCamSeparate`）时生效。它把后一半位置（≥ PosNum/2）的对象 Mark 设成 OK、坐标 (0,0)、轴位为 0，好让 `IsAllMarkImagePosOK()` 能通过（vsXYDVisionAlign.cpp:31602-31623）。第二个参数 `nIndex` 在函数里没用到，所以 4 位版传进去的 11 不起作用。
- **数值校验**：`IsStringNumerical` 允许首字符是 ±，其余只能是数字和 '.'，对点的个数不做限制。`IsStringPositiveNumerical` 有两份：DmCode 版只允许首字符是 '+'；DlgCalcuVirtualObject.cpp:1273 那份全局函数允许 ±（名不副实）。校验失败时回填旧值，通过时按 `%.4f` 或 `%d` 格式化后写回。软键盘开启时，获得焦点先弹键盘，再手动调用失焦校验。
- **日志**：`g_opLogFile.SaveLogText(str, level)` 记录用户操作，如“点击[…]”“修改[…]由%s到%s”“[保存退出]…”。

### 1. 示教点胶位置 CDlgCalcCamToGlue（IDD_DLG_CALC_CAM_TO_GLUE）

- 界面：只有一个显示窗（pos0），按钮是“胶针位置”“点胶定位”“点胶计算”“保存退出”“不保存退出”，外加扩展序号。资源里的“手动选点/自动选点”单选设了 `NOT WS_VISIBLE`，用户看不到，`m_nMarkSearchType` 固定为 1（自动）。
- 流程：
  1. **胶针位置**（事件 2）：`GetCalibAlignerTargetPlatformAxisPos(0)` 通过通信读平台当前绝对轴位（vsXYDVisionAlign.cpp:37877，内部是 `CommuciateGetPlatformAxisAbsPos`），结果存到 `m_bGetGlueAxisSuccess`。
  2. **点胶定位**（事件 1）：只有 `m_bPlatformGlue` 为真才执行。调用 `SingleCameraGlueTargetSearchExFTGT(0, pos=0, move=0, pat=1)`，用的是目标模板第 1 号，结果取 `GetCalibMarkImagPos().at(0)`，画一个 45° 的十字（DlgCalcCamToGlue.cpp:652-701）。
  3. **点胶计算**：必须先取到轴位，否则报“请获取平台轴位置”；pos0 的图像点必须 OK，否则报“请获取对象、目标位置”。满足后调 `ExecuteCameraToGlue(0, nEx)`，这个函数直接转给 AlignTool（vsBaseVisionAlign.cpp:53532）。状态栏文字“关系计算成功/失败”是硬编码的。
  4. **保存**：计算成功后调 `SaveGlueTeachInfo(nEx)`（vsXYDVisionAlign.cpp:69935），否则提示“保存失败”。
- 手动十字（蓝色、可拖动，初始 300,300、50×50）从头到尾没参与计算，是一项没做完的功能。

### 2. 计算基准拾取位置 CDlgCalcuBenchPick（IDD_DLG_CALCU_BENCH_PICK）

- 界面上能看到的按钮和它们实际触发的事件对照如下（控件 ID 命名与功能对不上，要以资源文字为准）：

| 资源文字 | 控件 ID | 事件 | 动作 |
|---|---|---|---|
| 搜索基准对象位置1 | IDC_BTN_SEARCH_OBJECT_POS1 | 3 | SearchObjectPos(0) |
| 搜索基准对象位置2 | IDC_BTN_SEARCH_VIRTUAL_OBJECT_POS1 | 4 | SearchObjectPos(1)，对象启用多 Mark 时改为 0 |
| 获取拾取平台位置 | IDC_BTN_SEARCH_VIRTUAL_OBJECT_POS0 | 2 | GetCalibAlignerBenchPickPlatformAxisPos(0) |
| 计算基准拾取位置 | IDC_BTN_CALCU_VIRTUAL_OBJECT | — | 见下文 |
| 搜索基准对象Mark（不可见） | IDC_BTN_SEARCH_OBJECT_POS0 | 1 | 多 Mark 时只搜 0，否则逐位置搜 |

- “拾取位置角度”单选 `m_nRadio`：0=0°、1=90°、2=180°、3=270°，原样作为 `ExecuteBenchMarkPick` 的 `nIndex` 传入。中间平台类型是 `ePlatformXY`（没有 θ 轴）时 4 个单选全部禁用；如果此时对象位置数为 1，还会隐藏“位置2”按钮（DlgCalcuBenchPick.cpp:399-410）。
- **取轴**：`GetCalibAlignerBenchPickPlatformAxisPos`（vsXYDVisionAlign.cpp:38041-38187）要求系统参数、产品、全部相机都处于采集状态。随后通信取绝对轴位：开了 `m_bEnableCommCustomization` 走 `CommuciateGetPlatformAxisAbsPos_LianDe`，否则走 `CommuciateGetPlatformAxisAbsPos`，结果存到 `m_BenchPickPlatformAxisPos`。
- **计算前的校验**（DlgCalcuBenchPick.cpp:931-969）：
  - 必须已取到轴位；
  - 设 `same = SearchPlatfromAxisIsSamePick()`：两个对象拍照位的 XYD 轴位完全相等返回 1，不等返回 0，数组长度不是 2 返回 −1（vsXYDVisionAlign.cpp:38279-38287）；
  - `m_bPickMoveSearchMark=false`（不移动拍照）且 same==0 时报错“当前不移动拍照模式，当前两个Mark拍照位不一致”；
  - `m_bPickMoveSearchMark=true` 且 same==1 时报错“当前移动拍照模式，当前两个Mark拍照位一致”；
  - same 为 −1 时两条检查都放行。
- **计算**：`ExecuteBenchMarkPick(0, 角度序号, nEx)`（vsXYDVisionAlign.cpp:38190-38276）要求全部对象 Mark 图像点 OK、当前产品标定有效。它把对象图像点、对象平台轴位、拾取平台轴位交给 `AlignTool::ExacuteBenchMarkPick`，算出 `CBenchTargetMarkPickInfo`，写进产品的 AlignerParam，并 `SetBenchTargetMarkPickEnable(TRUE)`，**当场 `SaveProductDataInfo` 落盘**。
- **保存**：`SaveBenchMarkPick()` 再写一次产品数据；如果 `m_bEnablePickPosUpdate` 为真，还用拾取信息覆盖标定数据里每个位置的 `m_cpMarkPlatformCoordPos`，并 `SaveCalibDataInfo`（38290-38352）。
- 状态栏分 4 段 {20,300,650,-1}，第 3 段显示鼠标处的图像坐标和 RGB 值，格式 `(%.0f,%.0f)  (%d,%d,%d)`。

### 3. 计算虚拟对象位置 CDlgCalcuVirtualObject（2 位）与 CDlgCalcuVirtualObject4（4 位）

- 用途：先求“对象 Mark 到虚拟 Mark 的偏移”，对位时用虚拟 Mark 代替对象 Mark。对象和虚拟对象用同一台相机：`WindowProc` 把对象显示窗的图像直接复制到同位置的虚拟显示窗（DlgCalcuVirtualObject.cpp:599-617）。
- 2 位版事件：1、3 分别搜对象位置 1、2，调 `SingleCameraAlignerObjectSearchExFOBJ(pos,0)`；2、4 分别搜虚拟对象位置 1、2，先 `SetDefaultVirtualObjectSearchMarkPos(TRUE)`，再调 `SingleCameraAlignerVirtualObjectSearchExFVOJ(0,pos)`。成功或失败分别写入 `vbPosIndex[pos]` 和 `vbVirtualPosIndex[pos]`。
- 模式 `m_nVirtualMarkMode`（20260209 新增）：0=在线搜索，1=手动输入。手动输入时禁用两个“搜索虚拟对象”按钮，并使能“坐标偏移( mm )”组框里 4 个编辑框（虚拟Mark1-X/Y、虚拟Mark2-X/Y，缺省 0.0000，单位 mm）。
- 计算（DlgCalcuVirtualObject.cpp:943-1038）：
  - 前置条件：两个对象位置都搜成功；模式 0 下两个虚拟位置也都要搜成功；
  - 模式 0 调 `CalculateObjectToVirtualMarkOffset(offs, nEx)`；
  - 模式 1 调 `CalculateObjectToVirtualMarkOffset_NoVitualSearch(offs, {(X1,Y1),(X2,Y2)}, nEx)`。
  - 两个函数都先 `SetAlignExProductIndex(nEx)`，再交给 AlignTool（vsBaseVisionAlign.cpp:38502-38524）。
- 保存：`SetAndSaveVirtualMarkOffset(0, offs, m_nPreExProductIndex)`，其中 `m_nPreExProductIndex` 在下拉框变化时更新，等于当前选中的扩展序号。
- 4 位版：最多 4 个对象显示窗 + 4 个虚拟显示窗（ID 偏移 +4）；事件 1..8，奇数搜对象、偶数搜虚拟对象。计算前**不检查**搜索标志。保存调用的是 `SetAndSaveVirtualMarkOffset(0, offs)`，**没有传扩展序号**。主界面上调用它的代码已注释（DlgVisionRunAlignInfo.cpp:1533），实际不会用到。

### 4. 标定轴方向取反 CDlgCalibAxisDirection

- 3 个复选框“X方向取反/Y方向取反/D方向取反”，分别对应 `m_bReverseX/Y/D`。调用方在 DoModal 前填入 `m_bCalibrateChangeXDirection/Y/D`，用户点 IDOK 后写回（DlgPlatformOption_Calibrate.cpp:334-348，DlgSysPlatformOptionParam.cpp:2745-2756）。含义是“标定过程中反置轴的方向”，即标定走位时各轴取反，这个标志由平台选项持久化。对话框里没有任何计算，屏蔽 Alt+F4、Esc、Enter。

### 5. 标定验证—固定目标验证 CDlgCalibCheckByFixedTargetAligner（非模态）

- 父窗是 `CDlgVisionRunAlignInfo`，只有平台选项 `m_bEnableCalibrateCheckByFixedTargetAligner` 打开时才会创建（DlgVisionRunAlignInfo.cpp:1973-1991）。用途是在固定目标的条件下反复“目标拍照 → 对象拍照 → 对位 → 对位后再拍照”，检验对位后候补点的重复性。
- 界面分三步：Step1 目标1..4 拍照 + 拍照位轴；Step2 对象1..4 拍照 + “对位” + 平台偏差（只读）；Step3 对象N对位后拍照 + 对位后轴（只读）。右侧是图像坐标表和统计表。
- **控件 ID 规律**（resource.h:4168-4210 已核对）：每行占 5 个连续 ID，依次是按钮 B、静态 B+1、X 或 U 编辑框 B+2、Y 或 V 编辑框 B+3、D 或 W 编辑框 B+4。三组的基址分别是目标 7213、对象 7233、候补 7253，代码靠“基址 + 5·i + 2..4”访问编辑框。
- **搜索位置数 m_nSeachNums**：PosNum=2 → 2；PosNum=4 且对象目标分离 → 2，不分离 → 4；PosNum=3 且不分离 → 3；PosNum=6 且分离 → 3；PosNum=8 且分离 → 4；其它情况保持 4。位置数为 2 时从 POS3 起隐藏 10 个 ID，为 3 时从 POS4 起隐藏 5 个。
- **轴来源 m_nGetAxisOption**：0 表示“PLC提供轴数据”，编辑框只读，点搜索时弹框提示 `IDS_MB_PLEASE_PLC_SEND_CUR_PLATFORM_POS`，由 PLC 随指令送来当前轴位；1 表示“输入轴数据”（构造时的缺省值），编辑框可写。没有 PLC 协议（`!IsPlcProtocolType()`）时隐藏通信单选，注释说这是为了“修复无协议时获取轴卡顿”。
- **初始化轴数据**：从当前产品标定数据 `m_vpCalibratedInfo[nEx·PosNum + i]` 读出平台轴位填进编辑框（对象行取 0..nEnd，分离时只到 PosNum/2；目标行在分离时取 PosNum/2..PosNum），候补行和偏差框填 0.0000。UVW 平台换算方式：
  - XY1Y2 平台调 `ConvertXYDPltfmPosToXY1Y2PltfmPos(x,y,d → Y1,Y2,X)`，按 X、Y1、Y2 的顺序显示；
  - X1X2Y 平台调 `ConvertXYDPltfmPosToX1X2YPltfmPos(→ X1,X2,Y)`；
  - 轴标签相应改为 X1(mm)/X2(mm)/Y(mm) 或 X(mm)/Y1(mm)/Y2(mm)；XYD 平台标签为 X(mm)/Y(mm)/D(°)。所有数值都用 `%.4f`。
- **搜索**（ExeObjectSearch 1143-1260，ExeTargetSearch 1262-1353）：
  1. 手输模式：先 `m_bCmdParamAxisPosEanble=TRUE`；UVW 平台用 `m_XYDCommProtocol.ConvertToPlatformXYDAxisPos(三个字符串, &m_CurPlatformXYDAxisPos)` 换算，其它平台直接 atof 写入 `m_CurPlatformXYDAxisPos` 的 X、Y、Angle。也就是用手输轴位冒充 PLC 发来的轴位；
  2. 启用多扩展时调 `SetAlignExProductIndex(nEx)`；
  3. 对象搜索调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(0, {pos}, 候补 ? 4 : 0)`，第三个参数是候补模板的起始序号；目标搜索调 `OnSerialCameraAlignerTargetSearchCandidateExFTGC({分离 ? pos+PosNum/2 : pos}, 0, 0)`；
  4. 最后把 `m_bCmdParamAxisPosEanble` 复位为 FALSE。
- **对位**：所有对象和目标位置的搜索标志都为真，才调 `OnlineAlignExFACO(0, nEx, 0, nEx, 0)`。函数签名是 (comm, offsetIndex, benchOffsetIndex, exProductIndex, tarFixOffsetIndex)（vsXYDVisionAlign.cpp:34097），这里把补偿序号也传成了扩展序号。成功后 `PostMessage(父窗, WM_CALCSIZE, 2)`，父窗收到后取 `GetAlignerProcessInfo` 并调 `UpdateProcessInfo`（DlgVisionRunAlignInfo.cpp:2916-2926）。
- **UpdateProcessInfo**：把对位移动量（dXMove、dYMove、dDMove，UVW 平台先换算）用 `%.4f` 显示。手输模式下，每个位置的候补轴 = 对象轴编辑框值 + 移动量，即 X0=x+ΔX、Y0=y+ΔY、D0=d+ΔD。这样第 3 步“对位后拍照”就能直接用手输的“对位后轴”。
- **候补结果累积**（UpdateImagePosDataList）：父窗只在候补搜索时把对象图像坐标 (x,y) 传进来。表格列为 [拍照次数 %03d, 位置1 X, 位置1 Y, 位置2 X, …]，数值 `%.3f`。用 `m_vbIsUpdateAllPos` 判断：所有位置都填过就新起一行，否则写进最后一行。统计表的三行是各列的最大、最小、极差（`%.3f`）。
- 右键菜单可删除一行或清空，删除后同步 `m_pVisionASM->m_nExecuteCheckTimes = 行数`。切换扩展序号时重载轴位、清空表格、清零所有搜索标志。点 OK 或 Cancel 时 `PostMessage(父窗, WM_DLGDESTROY, 2)`，由父窗销毁本窗口。

### 6. 尺寸验证 CDlgCalibCheckBySize（非模态；标定验证 / 关联验证）

- `m_nTypeIndex` 由父窗设置：0 是标定验证，测对象 Mark 之间的距离；1 是关联验证，测目标 Mark 之间的距离，按钮文字改为“目标%d拍照”，分离时从 m_nSeachNums+1 开始编号。原理：标定或关联正确的话，同一工件在各位置测出的 Mark 间距应该不变，用极差判断。
- 位置数规则、轴来源、轴初始化、UVW 换算都与第 5 节相同。只读切换循环的是 `IDC_STATIC_POS_AXIS1` 起 19 个 ID；编辑框基址 `IDC_BTN_OBJECT_SEARCH_POS1`，步长同样是 5。PLC 模式下点搜索不再弹提示（那段已注释）。
- **ExeSearch**（1252-1430）：
  - 标定验证：对象启用多 Mark 时只允许搜位置 0，成功后把所有搜索标志都置 TRUE，点其它位置直接 return；否则调 `OnSerialCameraAlignerObjectSearchCandidateExFOBC(0,{pos},0)`。
  - 关联验证：分离时位置号 +PosNum/2；目标多 Mark 规则相同；调 `OnSerialCameraAlignerTargetSearchCandidateExFTGC({pos},0,0)`。
- **尺寸计算**：所有位置都搜成功才执行，否则提示“位置%d未完成搜索”（分离的关联验证编号要加 PosNum/2）。多 Mark 时先清空图像表，然后 `PostMessage(父窗, WM_CALCSIZE, 1)`，最后把所有搜索标志清 FALSE，防止同一组结果被重复统计。父窗 `OnCalcProductSize`（DlgVisionRunAlignInfo.cpp:2784-2905）做的事：
  1. 取 `GetAlignerObjectSizeInfo` 或 `GetAlignerTargetSizeInfo` 的 `m_vdObjectSize`/`m_vdTargetSize`，追加到尺寸表（`%.2f`）；
  2. 写日志到 `m_strCalibrateProcessPath4`：“第%d次对象尺寸验证”“名称:%f”，再逐位置写“位置%d,图像坐标-平台坐标:”；
  3. 同步检查次数 `m_nExecuteCheckTimes`。
- **距离名和距离个数**（InitDlgListControl 372-686）：
  - 搜索位置数 2 → 1 个距离，3 → 3 个，4 → 4 个；
  - 名称按 `m_nPositionNum` 取字符串：2 → ALN2P2V2；3 → ALN3P3V3；4 分离 → ALN4P2V2，4 不分离 → ALN4P4V4；6 → ALN6P3V3；8 分离 → ALN8P4V4；10 分离时对象用 ALN8P4V4，目标名硬编码为“尺寸67/尺寸89/尺寸68/尺寸79”；其它 → ALN2P2V2。
- **图像/平台坐标表**：父窗在每次搜索后填 `[图像X, 图像Y, 平台X, 平台Y]`。平台坐标是 AlignTool 的 `GetObjectMarkPlatformPos` 或 `GetTargetMarkPlatformPosForCheck`（DlgVisionRunAlignInfo.cpp:840-860、895-911）。表内 `%.2f`，换了位置先清表。统计行同样是最大、最小、极差。
- **日志文件**：`D:\VisionASMLog\工位%d_品种%03d_CalibrationVerificationLog.txt`（标定验证）或 `…_CorrelationVerificationLog.txt`（关联验证）；大小品种模式下文件名是 `工位%d_大品种%03d_小品种%03d_…`。启用多扩展时写一行“当前扩展序号: %3d;”。窗口关闭时 `WM_DLGDESTROY` 的参数是 1。

### 7. 用棋盘格靶标标定对象 CDlgCalibObjectUseBoard（“标定对象位置（棋盘格）”）

- 调用条件：`GetCalibMarkPatternMode()==eCalibManualUseBoard`，并且位置数（分离时取一半）≤4（DlgVisionRunAlignInfo.cpp:3100-3130）。
- 原理：标定板随平台移动到两个位置（CALIBBOARDMARKPOSNUM=2，见 CBBInclude/vsAlignToolParam.h:95）。每个对象相机在两个移动位置各取一个板上 Mark 的图像点，配上这个 Mark 在板上的行号、列号，再给出板格间距（mm）。引擎把图像点、板坐标和间距一起交给 `ExecuteCalibrateBoardEX` 求标定。
- 参数：
  - “靶标尺寸间隔设置(mm)”X/Y 对应 `m_strCalibBoardSizeX/Y`，存成 `m_vCalibBoardSize = sc2Vector(X,Y)`；
  - “靶标位置行列编号设置”里，对象k 位置1/位置2 的“列号X”“行号Y”写入 `m_vpmpCalibMarkBoardPos[移动位置].m_vPos[对象位置]`，`%.4f`，可以是小数；
  - 进入时从当前产品标定数据读 `GetCalibBoardMarkBoardCoordPos` 和 `GetCalibBoardSize`；没有数据时行列号填 0.0000、尺寸填 1.0。
- 取点方式 `m_nSearchMode`：0 是“手动选点”，把每个窗口上两个可拖动十字（“移动位置1”绿色、初始 100,100；“移动位置2”黄色、初始 200,100）的中心当作两组图像点；1 是“单模板双Mark定位”，两个按钮分别调 `SingleCameraCalibBoardSearch(0, pos, 0/1)`，从 `GetCalibMarkImagPos()[移动位置]` 取结果。
- **标定按钮**（1212-1403）：
  1. 必须正在采集，`m_pAlignerTool` 不能为空；
  2. 两组 × 每个对象位置的图像点都要 OK，否则提示“请获取对象位置的标记位置！”；
  3. 每个对象位置调 `ExecuteCalibrateBoard(图像点, 板点, 板尺寸, pos + PosNum·nEx, nMarkType=1)`。这个函数（vsBaseVisionAlign.cpp:37673）依次调 `SetCalibPlatformMoveSearchResult(图像点, idx % PosNum)`、`SetCalibBoardSize`、`SetCalibBoardResult(板点, idx)`、`ExecuteCalibrateBoardEX(idx, markType)`。
- **保存**：所有对象位置都成功才保存。打开 `m_bAutoCopyCalibData` 时调 `ExecuteCopyCalibrateData(1, nEx)`；否则依次 `GetAllCalibratedInfo` → `SetCurCalibratedInfo` → `SaveCalibratedInfoToCurProduct`。

### 8. 用二维码标定对象 CDlgCalibObjectUseCode（“对象标定（二维码）”）

- 调用条件：`eCalibManualUseDmCode`。每个对象位置有一个按钮“搜索对象N位置1”，调 `SingleCameraCalibDmCodeSearch(0, pos)`，结果放在引擎的 `m_vDmCodeCalibTool[pos]`。
- 初始化时，如果 `m_bEnableSearchShutter` 打开且产品 `m_vDMcodeCalib[i].m_dShutter ≥ 0.001`，先 `SwitchToSearchShutter(i, 曝光)`。
- “二维码标定参数设置”：先切换一次采集（等于停采），弹第 9 节的参数对话框（`SetIsBoardCalibrate(true)`，日志级别 3），关闭后再切换一次恢复采集。
- **标定**：
  1. 每个对象位置的 `IsSearchValid()` 都要为真；
  2. 取 `GetCornersImagePos(vImg)` 和 `GetCornersLabelPos(vBoard)`；
  3. 图像中心 c = (显示图像宽/2, 高/2)；
  4. 调 `ExecuteCalibrateDmCodeBoard(pos + PosNum·nEx, 1, vImg, vBoard, c)`（vsBaseVisionAlign.cpp:37170）。
- 保存方式与第 7 节相同；保存后把所有 DM 码工具的有效标志清 FALSE，清除搜索结果和关联结果。

### 9. 二维码（DM 码）标定参数 CDlgCalibTargetDmcodeParam（“[二维码]关联”）

每个位置一套 `scDMCodeParam`，存在产品数据 `CProductData::m_vDMcodeCalib[位置]` 里，点 OK 时 `SaveProductDataInfo(当前产品)` 持久化。

| 界面 | 字段 | 类型 / 缺省 | 说明 |
|---|---|---|---|
| 识别个数 | m_FindDMCodePara.m_nMaxCodeNum | int / 1 | |
| 解码时间(ms) | m_FindDMCodePara.m_nWaitingTime | int / 1000 | |
| 解码方法 方法一/方法二 | m_FindDMCodePara.m_methodDecode | DecodeMethod 0/1（VSB）/ 0 | |
| 图像镜像 关/开/任意 | m_FindDMCodePara.m_modeMirror | MirrorMode 0/1/2 / 2 | |
| 采样水平 / 最小尺寸 / 最大尺寸 | m_nSampleLevel / m_nMinBarSize / m_nMaxBarSize | int / 1, 20, 500 | 用 atoi 存 |
| 重新检测 | m_bEnableReDecode | BOOL | |
| 强度阈值 | m_FindCornerPara.m_dGridThre | double / 16 | 角点检测阈值 |
| 单元尺寸(mm) | m_FindCornerPara.m_dGridSize | double / 1 | DM 码模块的物理尺寸 |
| 显示外围点 | m_FindCornerPara.m_bOutputOutPoints | BOOL | |
| 二维码搜索区 / 角点搜索区 | m_DmCodeSearchRect / m_CornersSearchRect | 矩形；缺省中心 (376,240)，尺寸 702×430 和 752×480 | 可在图上拖动 |
| （隐含）训练时的图像尺寸 | m_dImageWidth / m_dImageHeight | | 图像尺寸变化 ≥10 px 时按比例缩放两个矩形 |
| 曝光设置 | m_dShutter | double | 来自曝光子对话框 |

- 参数在内存里分两份：`m_vtmpDmCodeParam[10]` 是编辑中的副本，`m_vDmCodeParam[10]` 是生效值。`UpdateDlgData(TRUE)` 把界面值写进 `m_nPrePosIndex`（切换前的旧位置），`UpdateDlgData(FALSE)` 从当前 `m_nPosIndex` 读出。切换位置时：先冻结旧相机，读新位置参数，再自动开始采集新位置。
- “测试执行”：`m_DmCodeCalibTool.SetSearchImage(输入图) + SetDmCodeParam(tmp) + SearchDmCode()`，状态栏显示角点数、码字符串和耗时 `%.1fms`，显示类型切到“结果图”。
- 全图按钮只在显示类型为 1（输入图）时有效：DM 码区设为图像中心、宽高各 98%；角点区设为整幅图。
- 曝光：进入时记下所有位置原曝光 `m_dSrcShutter`。子对话框 `CDlgDmCodeShutterSetting` 以当前曝光初始化，点 IDOK 就把 `m_dShutter` 写进 tmp，否则调 `SwitchToSearchShutter` 还原。整个对话框按 Cancel 时，所有位置曝光恢复到进入前的值。
- 分机部署（靶标标定模式下）：`m_bTargetInDifferentComputer` 时本机是目标端，禁用前半位置，并强制当前位置为 PosNum/2；`m_bObjectInDifferentComputer` 时禁用后半位置。
- 复制参数：源位置下拉，`==>>` 勾选目标位置；复制角点参数、解码参数、重新检测、两个矩形和图像尺寸，**不复制曝光**。

### 10. 标定评价 CDlgCalibrateEvaluate（只读质量报告）

输入是当前产品某位置标定结果里的 12 个图像点 `m_cpObjectMarkImgCoordPos[CALIBMOVEPOSNUM=12]`（vsAlignToolParam.h:94）。九宫格布局取自 DlgCalibResult.cpp:264-268 的注释（图像坐标，y 向下）：

```
P5 —— P4 —— P3        P0 中心；P1 右下起，屏幕上逆时针绕一圈到 P8 正下
P6    P0    P2        P9、P10、P11：旋转走位（P11 是 0° 回位点）
P7 —— P8    P1
```

单步向量记作 (sx, sy)，则 P1=(+1,+1)、P2=(+1,0)、P3=(+1,−1)、P4=(0,−1)、P5=(−1,−1)、P6=(−1,0)、P7=(−1,+1)、P8=(0,+1)。下面各项检查本身就隐含了这个布局。限值 nLimit=20 像素；判定结果中 1=OK，2=NG。

**XYD、XY1Y2、X1X2Y、XYPD、X1X2Y1Y2 平台**（FixCalib… 318-579）：

| 行 | 评价项 | 计算 | 判 OK 条件 |
|---|---|---|---|
| 0 | 九宫格走位 | z = (P1−P0) × (P2−P1) = Δx₁·Δy₂ − Δy₁·Δx₂ | z<0 → “逆时针” OK；否则“顺时针” NG |
| 1 | 角度顺逆 | z = (P10−P11) × (P11−P9) | z>0 → “先顺后逆” OK；否则 NG |
| 2 | X 步长一致 | {\|x3−x4\|, \|x4−x5\|, \|x7−x8\|, \|x8−x1\|, \|x0−x2\|, \|x0−x6\|} 的极差 | ≤20 |
| 3 | Y 步长一致 | {\|y1−y2\|, \|y2−y3\|, \|y5−y6\|, \|y6−y7\|, \|y0−y4\|, \|y0−y8\|} 的极差 | ≤20 |
| 4 | 对角距离 | {\|P0P1\|, \|P0P3\|, \|P0P5\|, \|P0P7\|} 的极差 | ≤20 |
| 5 | D 走位 | {\|P10P11\|, \|P9P11\|} 的极差；P9、P10 都不等于 P11 时再算 θ = ∠(直线 P11→P10, 直线 P9→P11)（sfAngleLine2Line，换成度） | 极差 ≤20，且 \|\|θ\| − 角度步长\| ≤ 2°，超了附加“旋转夹角…偏差…” |
| 6 | 起点终点 | \|x11−x0\|、\|y11−y0\| | 两者都 <20 |
| 7 | XY 步长比 | r = \|P0P2\| / \|P1P2\|，与 X 步长 / Y 步长 比较 | \|r − 比值\| ≤ 0.05；分母为 0 时 NG“移动范围过小” |
| 8 | 标定像素范围 | 12 个点 X 的极差、Y 的极差 | 总是 OK，仅显示 |

- 圆上三点 −θ、0、+θ 的两条弦之间夹角正好是 θ，所以第 5 行可以直接拿弦的夹角和角度步长比。
- 步长 dCalibMoveX/Y/D 取自 `GetAlignTool()->GetCalibParams()[pos % PosNum 或 pos]->GetPlatformCalibMovement()`，取不到时缺省为 1。
- **XD 平台**：P0→P1→P2 只走 X，x₁−x₀>0 且 x₂−x₁<0 判“先右后左” OK；P3、P4、P5 是旋转三点，P5 为基准；角度容差 0.05°；起止比较 \|P5−P0\|；步长比固定显示“1,1,0”；像素范围只取前 6 个点的 X，Y 范围直接等于 X 范围。
- **YD 平台**：与 XD 对称，用 Y：判“先下后上”。
- **XY 平台**：九宫格判断同上；角度行显示“无”，D 行显示“无角度走位”；起止比较 \|P9−P0\|；像素范围取前 10 个点。
- 其它平台类型：前 9 行留空。

**第 9..16 行**（ShowCalibrateResult 1220-1376），H 为 3×3 矩阵 `GetPlatformTransferH(h[9])`，按行主序，缺省单位阵：
- 第 9 行 h0、h4：显示 h0、h4、\|h0−h4\|；h0/h4 落在 [0.95, 1.05] 之外判 NG。
- 第 10..12 行：基准平台坐标 `GetMarkPlatformCoordPos`、基准图像坐标 `GetMarkImgCoordPos`、轴位 X/Y/D，都用 `%.4f`。
- 第 13 行 旋转中心误差：`GetMarkPlatformCoordPosRefineOffset`，用 `%.6f`；\|x\| > 5\|h0\| 或 \|y\| > 5\|h4\| 判 NG，大约相当于 5 像素。
- 第 14 行 像素分辨率：r = (√(h0²+h1²) + √(h3²+h4²)) / 2，单位 mm/px。
- 第 15 行 轴夹角：(atan2(h0,h1) + atan2(h4,−h3)) / 2，**结果是弧度**，理想值 π/2 ≈ 1.570796。
- 第 16 行 视野：图像宽 × r 乘以 图像高 × r，格式 `"%.3f*%.3f"`；图像尺寸取 `GetImageSize(pos % PosNum)`。

**列数**：AutoCopy 时每个扩展只显示 1 列（启用多扩展时共 Max+1 列）；否则显示位置数（分离时 PosNum/2）乘以扩展数。列标题是“扩展%d位置%d具体值”或“位置%d具体值”，XYPD 分离平台的位置号要加 PosNum/2。

### 11. 标定结果图与诊断 CDlgCalibResult（“标定信息”）

- 调用条件：XYD、X1X2Y、X1X2Y1Y2、XY1Y2 平台标定结束后，用户在提示框点 OK 时弹出（DlgSysKindCalibSetting.cpp:7380-7395）。构造参数 nPos 里同时编了扩展号和位置号：扩展号 = nPos / PositionNum，位置号 = nPos % PositionNum。
- **画图**（ShowCalibResult 398-578）：
  - 背景依次取：标定搜索工具的训练图（`GetRepoCalibObjectSearchTool(curCalibIndex,pos,0)`）；没有就按 `GetImageSize` 建一张空图；再没有就建 (maxX+minX)×(maxY+minY) 的空图；
  - 12 个点画红十字 16×16，标签“P%d:[%.1f, %.1f]”；相邻点之间画蓝色线段（拾取平台共享 XY 时跳过第 9 段）；
  - 旋转中心 c = HomographyInverseProject(−MarkPlatformCoordPos, H) + P0，画 30×30 十字，标签“旋转中心%.1f,%.1f”；从 c 到 P9..P11 画青色虚线“幅0..2”。
- **诊断 CalibResultDiagnose**（170-367）。开关 `m_bIsShowCalibrateEvaluate` 打开时改弹第 10 节的评价表。各条规则：
  1. θ₀ = angle(P1−P0)（度）。取不到就报“没有标定信息”；θ₀ ≤ 0 或 ≥ 90 报“九宫格移动方向错误”，提示检查图像镜像、旋转、平台轴正方向。
  2. 只有训练图存在时才检查：前 9 点 X 极差 / 图宽、Y 极差 / 图高，任一 < 0.25 报“标定范围小于视野 25%”。
  3. 不是“拾取 + 共享 XY”平台时：\|P0 − P11\| > 4 px 报“标定前后位置相差超过4像素”。
  4. 步长误差：X 组取 {\|x1−x8\|, \|Δx4\|, \|Δx5\|, \|Δx8\|}，Y 组取 {\|Δy2\|, \|Δy3\|, \|Δy6\|, \|Δy7\|}（Δ 是相对前一个点的差）。任一组极差 > 3 px 报异常。
  5. 旋转：c = 外接圆心(P9, P10, P11)，由 `tfGet3PointCenter` 求。a₁ = 有符号角 ∠(P11−c → P9−c)，a₂ = ∠(P11−c → P10−c)，单位度。a₁ < −1 或 a₂ > 1 报“旋转角度过小或方向有误”；否则 \|\|a₁\| − 参数\| > 0.2 或 \|\|a₂\| − 参数\| > 0.2 报“与标定参数差异超过0.2°”。参数 = \|GetCalibParams()[pos] 的角度步长\|。也就是说 P9 应在 +θ（正向），P10 应在 −θ（反向）。
- 外接圆心公式：a=2(x₂−x₁)，b=2(y₂−y₁)，c=x₂²+y₂²−x₁²−y₁²，d=2(x₃−x₂)，e=2(y₃−y₂)，f=x₃²+y₃²−x₂²−y₂²，g=b·d−e·a。g=0 时三点共线，返回 false；否则 cx=(b·f−e·c)/g，cy=(d·c−a·f)/g（DlgCalibResult.cpp:10-30）。
- “详细信息”按钮调 `CDlgSysKindCalibSetting::GetCalibratedResultDetailDescription` 生成文本（不在本分片）。

### 12. CDlgCalibTargetEx（只有头文件）

目标关联标定（含二维码关联）的主对话框，最多 6 对“对象/目标 × 移动位置 1/2”搜索按钮，线程事件见 `ThreadEvent`。从声明能看出的功能：获取基准轴位（事件 5）、分机部署时发送和获取目标图像坐标（事件 6、7，存在 `m_vDmCodeImagePos` 和 `m_vDmCodeBoardPos`）、目标与对象两套关联计算、保存搜索图像和 CSV、记录 AlignTool 数据，以及按位置数 2/4/6/8/10 切换界面布局。具体实现要看 .cpp 所在的分片。

## 接口与调用关系

- **本范围调用的引擎函数**（文件:行）：
  - 通信取轴：GetCalibAlignerTargetPlatformAxisPos（vsXYDVisionAlign.cpp:37877）、GetCalibAlignerBenchPickPlatformAxisPos（:38041）
  - 搜索：SingleCameraGlueTargetSearchExFTGT（:68761）、SingleCameraAlignerObjectSearchExFOBJ（:20936）、SingleCameraAlignerVirtualObjectSearchExFVOJ（:38360）、SingleCameraCalibBoardSearch（:37419）、SingleCameraCalibDmCodeSearch（:36356）、OnSerialCameraAlignerObjectSearchCandidateExFOBC（:21729）、OnSerialCameraAlignerTargetSearchCandidateExFTGC（:16275）
  - 计算：ExecuteCameraToGlue（vsBaseVisionAlign.cpp:53532）、ExecuteBenchMarkPick（vsXYDVisionAlign.cpp:38190）、SearchPlatfromAxisIsSamePick（:38279）、CalculateObjectToVirtualMarkOffset 与 _NoVitualSearch（vsBaseVisionAlign.cpp:38502、38514）、ExecuteCalibrateBoard（:37673）、ExecuteCalibrateDmCodeBoard（:37170）、OnlineAlignExFACO（vsXYDVisionAlign.cpp:34097）
  - 保存：SaveGlueTeachInfo（:69935）、SaveBenchMarkPick（:38290）、SetAndSaveVirtualMarkOffset（:38667）、ExecuteCopyCalibrateData（vsBaseVisionAlign.cpp:37512）、SetCurCalibratedInfo / SaveCalibratedInfoToCurProduct、SaveProductDataInfo
  - 其它：SwitchToSearchShutter（vsBaseVisionAlign.cpp:33713）、SetDefaultObjectSearchMarkPos（vsXYDVisionAlign.cpp:31602）；协议对象 `m_CommObj[0].m_XYDCommProtocol` 的 ConvertToPlatformXYDAxisPos、m_CurPlatformXYDAxisPos、IsPlcProtocolType
- **谁调用本范围**：
  - DlgVisionRunAlignInfo.cpp：:1564 虚拟对象（2 位版）、:1668 基准拾取、:3114 和 :3124 二维码/棋盘格对象标定、:3167 点胶示教；:1973 起创建固定目标验证（非模态），:862-932 和 :2784-2926 是它的回调；尺寸验证同样在这里，非模态
  - DlgSysKindCalibSetting.cpp:7391 → CDlgCalibResult，:7398 → CDlgCalibrateEvaluate；CDlgCalibResult 自己在 :375 也会弹 Evaluate
  - DlgPlatformOption_Calibrate.cpp:337、DlgSysPlatformOptionParam.cpp:2745 → CDlgCalibAxisDirection
  - CDlgCalibObjectUseCode → CDlgCalibTargetDmcodeParam；CDlgCalibTargetDmcodeParam → CDlgDmCodeShutterSetting
- **自定义消息**：WM_UPDATE_DISPLAY_IMAGE（wParam=位置）、WM_UPDATE_STATUSBAR_INFO、WM_UPDATE_CALIBRATE_TARGET_GRAPHIC（wParam=位置，lParam=是否显示）、WM_DLGDESTROY（1=尺寸验证，2=固定目标验证），以及被借用的系统消息 WM_CALCSIZE（1=尺寸计算，2=对位结果）。

## 复刻要点

1. **点胶、拾取、虚拟对象等工艺的数据流是“取轴 → 搜 Mark → 计算 → 保存”四步**。取轴靠 PLC 读当前绝对轴位（`CommuciateGetPlatformAxisAbsPos`），必须在相机连续采集时进行；计算前置条件和失败提示要原样保留。拾取计算这一步就已经把产品数据写盘了，所以“不保存退出”不会撤销计算结果，复刻时如果改成事务式保存，要在说明里写明行为差异。
2. **拾取角度序号** 0..3 对应 0/90/180/270°，原样传给工艺计算。平台类型为 XY 时禁用。还有“移动拍照”开关 `m_bPickMoveSearchMark` 与两个拍照位轴位是否相等的互斥校验：判等用的是 XYD 三个值精确相等，返回 −1 时两条校验都放行。
3. **扩展序号**：界面显示 1..Max+1，内部从 0 开始；标定下标 = 位置 + PosNum × 扩展号。
4. **固定目标验证和尺寸验证的“手输轴”机制**：手输的轴位直接写进协议对象的“当前平台轴位”，并打开 `m_bCmdParamAxisPosEanble`，让搜索时把它当作 PLC 送来的轴位；搜完立即关闭。UVW 平台要先换算成 XYD。显示顺序：XY1Y2 平台为 (X, Y1, Y2)，X1X2Y 平台为 (X1, X2, Y)。
5. **固定目标验证里“对位后轴 = 拍照轴 + 对位移动量”**，候补搜索的起始模板号是 4。尺寸验证在多 Mark 模式下只允许搜位置 0，搜到后所有位置都算成功。
6. **标定评价和诊断的阈值必须一致**：评价用 20 px，角度容差 2°（XYD 类）或 0.05°（XD、YD；XY 平台没有角度项），步长比容差 0.05，h0/h4 范围 [0.95,1.05]，旋转中心误差 5·h；诊断用视野 25%、首尾 4 px、步长 3 px、角度 1° 和 0.2°。九宫格点序和叉积符号约定见第 10 节（OK 条件：九宫格 z<0，旋转 z>0）。轴夹角输出的是弧度。
7. **DM 码参数随产品按位置保存**，10 个位置封顶；矩形按训练图尺寸自适应缩放（差 ≥10 px 才缩放）；曝光的进入值、取消还原逻辑要保留。
8. **靶标标定的板坐标**用行号、列号（可以是小数）加格距（mm）表示；固定 2 个移动位置；`nMarkType` 恒为 1。
9. **非模态验证对话框靠消息与父窗交互**（WM_CALCSIZE、WM_DLGDESTROY），复刻成 Qt 信号即可，但要保证“父窗在搜索完成后回写轴位和图像坐标”这一时序。

## 疑点与缺陷

- **CamToGlue**：`m_bGetGlueAxisSuccess` 在构造函数里没初始化；OnOK 在 `m_pVisionASM==NULL` 时提示后没有 return，会继续执行；单选控件不可见，手动十字没有参与计算，是死功能；InitDisplayUI 里两个十字的可见性都用 `!type`，和单选处理函数里的逻辑不一致；`m_nType`、`m_image0/1` 没用到。
- **BenchPick**：采集按钮的日志写反了（停止采集时记的是“点击[连续采集]”）；`SetGUI`、`UpdateBtnLiveGrab`、`UpdateGuiDisplay`、`SearchVirtualObjectPos` 都是死代码，而且一旦被调用会对空 vector 调 `.at()` 抛异常；按钮 ID 名与功能不对应；OnDestroy 没判 `m_pVisionASM` 就直接调用。
- **VirtualObject**：全局函数 `IsStringPositiveNumerical` 不是 static，名字叫“正数”却允许负号，还可能和其它翻译单元重名；搜索成功标志在切换扩展时不清零。**VirtualObject4**：下拉变化时用 `%s` 格式化 int（未定义行为，可能崩溃），且不更新 Pre 序号；保存时不带扩展序号，和计算时用的序号不一致；POS2、POS3 按钮的日志文字写错。
- **FixedTarget 和 CheckBySize**：`resize(n, FALSE)` 不会把已有元素清零，删除或清空后 `m_vbIsUpdateAllPos` 状态不复位（DlgCalibCheckByFixedTargetAligner.cpp:556、576）；只读循环 59 个 ID、可写循环 40 个，数量不对称，而且会碰到别的控件；`UpdateProcessInfo` 里 X 用了 `"%4f"`（少了点，应为 %.4f）；`OnlineAlignExFACO` 的补偿序号参数传的是扩展序号；父窗链 `m_pParent->m_pParent->m_pParent` 是写死的；借用 WM_CALCSIZE 做自定义消息；尺寸表填列时循环上界用的是 m_nSeachNums 而不是 m_nDistanceNums，条件里的 `&& GetItemCount()` 恒为真；位置数 8/10 不分离时没有给尺寸名赋值；`UpdateImagePosAndPlatformPosInfo` 只有声明。
- **UseBoard**：初始化循环把 pMarkBoardPos 设置了两遍，本该设置的 pMarkImagePos 漏掉了（DlgCalibObjectUseBoard.cpp:406-411）；“相机采集失败”“对位工具异常”刚写进 Info1 就被 `Format("")` 覆盖（1224-1225、1235-1236、1426-1427，UseCode 683-684、694-695 同样）；对象 3、4 的 SetFocus 日志文字错（2211、2262、2314、2365、2416）；4 个曝光按钮是空实现；m_vpmpAutoCalibMarkImagePos 直接持有引擎内部指针。
- **Evaluate**：启用多扩展且对象目标分离时 `ShowCalibrateResult` 被调用两次（238-243，第二块不在 else 里）；XD/YD 计算列下标 nColsIndex 的公式和 XYD 不一样（601、802 对比 348）；`Format("%.3f", 1, 1, 0)` 把 int 传给 %f，是未定义行为；h4=0 时除零；轴夹角输出弧度却没标单位。
- **CalibResult**：默认构造函数不初始化指针；`GetRepoCalibObjectSearchTool` 传的位置号没加扩展偏移；`dMinX` 初值 10000，图像大于 10000 px 时结果错误；Diagnose 里没判 `GetAlignTool()` 是否为空；“扩展标定 %d”的提示编号比下拉框文字大 1。
- **DmCodeParam**：采样水平、最小尺寸、最大尺寸三个编辑框的 SetFocus 末尾调用的都是 `OnEnKillfocusEditValDMCodeMaxNum`，校验错了字段；这三项的失焦用 `%.4f` 格式化整数；最小尺寸的日志写成了“采样水平”；`AddGui*ToDisplay` 的判空条件 `p==NULL && IsWindow(p->…)` 写反，传 NULL 会解引用空指针；矩形标签的语言 switch 用 `case 0/1` 去比 LANGID，永远走不到，始终显示中文；位置数大于 10 时数组越界；`m_vcsResource` 的 10 个临界区从未使用；`ON_WM_HSCROLL` 没有对应的处理函数。
- **全局**：所有轮询线程都直接读写跨线程共享的 `m_nEvent`、标志位，没有同步；停止线程靠 `TerminateThread`；状态栏的中文文字大量硬编码，没走语言资源。
