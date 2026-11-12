// 20261019 ZJH Q14a 操作员界面设计器的界面用例（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md）。
// 同 TestAsmUi / TestToolFlowUi 的做法：本测试进程只有 QCoreApplication，界面在子进程里跑（自己这个 exe 带 --uidesign-ui-child <场景> <根目录>，
// TestMain 拦下、不进 doctest）；子进程 offscreen、设置与日志一律写临时根目录、uiChildExit 直接终止本进程收尾
// （20261026 ZJH 原来 std::_Exit，会在 DLL 卸载里偶发永久卡住，见 UiChildSupport.h）；父进程只看退出码与输出。
//
// 场景：
//   runplace  T3 生产态自由摆放：按登录角色挑运行视图；几何 = 设计矩形按比例映射；Z 顺序 = 先后；中央区改尺寸重算；
//             换运行视图不重建实例（同一个部件）；换文档整批重建；认不出的种类跳过；窗口实宽不变且不超过 1600 × 900
//   designer  T4 设计页：调机态打开成第 4 号子页、盖满中央区；控件库按类目、本视图已有的内建面板灰掉；双击插入 → 预览是真控件、属性面板改文字即生效；
//             停手 0.5 s 存盘；改宽守最小尺寸；撤销；方向键（接住快捷键覆盖）；鼠标拖动吸网格、拖手柄改大小、拉框多选；右键菜单可点项；
//             加视图、就地改名、主视图不能关；遮挡提示；「完成」→ 回工作台、收尾存盘、运行画面换成新文档、生产态按它摆；窗口实宽不变
//   designer2 T4 设计页的去留：回生产态先把改动交给运行画面、页面与撤销历史留着；再点「界面」不重开；换型（closeUiDesigner）存完关；
//             换成操作员（没有改界面权限）自动存完关
//   runplace2 评审修正：两个视图里同号的实例是两个部件（B-2）、按钮 / 灯 / 图像显示实例（B-13）、藏着的图像不白喂、上屏补喂（A-M12）、
//             种类表最小尺寸不小于部件下限（A-5）、生产态调 openUiDesigner 不开（B-12）、调机态改尺寸不被自由摆放改位置（B-10）
//   designer3 评审修正：页签就地改名（打了字再双击 / 关页先交、不闪退，A-S1）、没回车的输入交给原来的视图（A-I3）、被拒的值换回（A-M9）、
//             快捷键覆盖真的接住（B-5）、工作区交互（抖动点击、整群拖按抓的那个吸、Ctrl 拉框、右键先选中、守最小尺寸、拖放插入，B-20）、
//             推迟重建（B-4）、属性编辑器各分支（B-21）、多选对齐按钮（A-1）、复制后粘贴可点（A-3）、状态行选中说明（A-2）、
//             主视图页签不漏关闭叉（A-M2）、网格开关（B-22）、存不到要说并重试（A-7）、关页关掉开着的右键菜单（A-I1）、关窗先存（B-8）
//   system    Q14b 产线控制控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md）：没给运行时全灰；
//             执行控制启停 / 单次、按钮启停跟着变字（填了标题的不变）、执行状态两套配色、受控时灰、拨接管开关接管 / 交还（操作员拨不动）、
//             出错时连续那颗是复位、忙时全灰、确认报警按钮、设计页预览是真控件、属性重配（不显示单次、自定义字）；
//             评审补：点了排在事件循环里（点完当场还没执行）、悬停全等、交还撞车不说「已交还」、预览跟着属性重配
//   syswidgets Q14b 评审补（控件本身，不接运行画面）：横排单次在左 / 竖排单次在上、50 × 20 也按得中、背景；按下松开的判据（滑到另一颗、
//             按住期间变灰或换命令、灰着按下、双击只算一次、按住时藏起来）；悬停提示事件；取像素核图标随命令、灰掉、按下压暗；
//             字块（没有运行时只画破折号、出错 / 忙不用自定义字、三套字色、清空底色回落主题、字体与对齐）；开关（句柄位置与颜色、拨的判据、
//             高大于宽不出轨道）；认不出的动作永远灰、按钮不抢焦点；报警面板两条确认路
//   views     Q14d 视图组织（设计 docs/superpowers/specs/2026-10-19-quartz-q14d-views-design.md）：选项卡页按角色过滤（不放自己）、页里摆控件；
//             对话框按钮开对话框（标题 = 视图名、模态、同一视图只开一个、对话框里再开、关闭按钮关它所在的、嵌套的跟着关、换角色关掉无权的）；
//             只读视图里执行控制 / 启停按钮灰、确认报警照常；主画面里的「关闭」按钮灰；设计页访问权限三行（运行视图拒）、运行视图下拉按角色、
//             目标视图下拉、视图清单勾选与上下移、两种预览；对话框尺寸按屏幕缩
//   expose    Q14c 开放参数与结果控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14c-expose-widgets-design.md）：
//             三种参数控件显示方案值、范围、单位；箭头停下 / 回车写进方案（审计一条、通知编辑器、底栏说一句、连同一项的都跟上）；
//             同值不写；四舍五入后同值不写；正在改时刷新不覆盖；被拒（锁定）回显方案值；复选框、组合框（选项表、自定义清单）；
//             连了结果的标签 / 灯随记录变（无效值、没算到的说原因）；找不到的显示「—」；受控时灰、拒写，接管后可改；
//             操作员改要登录（取消不写）；属性面板的开放项下拉按种类过滤；预览是真控件
//   newsol    20261024 ZJH P2-a2「新建方案」框：缺省名与相机、对位行按点分相机、拒了红字不关框、加减行；方案库空时顶栏入口、权限闸、取消、建成即切过去
//   newsolchips 20261104 ZJH 调机界面重排 P4：「新建方案」框检测行的相机小签 +「＋ 加相机 ▾」（空着、打新名字、× 去掉、一台到八台）、对位行照旧、建出来绑的是选的相机
//   p4prod    20261104 ZJH 调机界面重排 P4：生产出厂去掉左栏、多工位并排、右栏不变、窗口最小不超 1600 × 900；存过的带左栏老布局照旧；「界面」页能加回左栏
//   p3h       20261028 ZJH P3-h：常驻折行说明收进 ⓘ——系统设置页（常规四项、标题旁一句、存储页数据根与「磁盘与清理」页签）、上下限总表表头、
//             「改工位名」小框；ⓘ 提示是原句、紧跟它解释的控件、普通标签不再带这些长句
//   p3z       20261028 ZJH P3-z 终审规范轴补缺：工具库类别图标、运行态 chip 不带字形（左状态图标 + 右下拉箭头）、
//             SPC 限线标签在右半边、数值框套主题后箭头还在（悬停 / 按下 / 到限的底色）、高分屏位图按缩放比建
//             （20261111 ZJH S5：原来还有「节点设置条按钮图标」，节点设置窗口撤了，该条随之删除）
//   p3gi      20261028 ZJH P3-g / i：调机态区块缝 8 px、工位列表 / 工具库 / 工具面板的区块标题条；生产画面检查项与工位节点栏的标题条；
//             判定块停着写「待机」（面板底 + 边框 + 次要字色）；报警面板空状态；工具面板「还没选工具」「还没试跑」空状态（试跑一帧发信号）；
//             评审补：答不出（--）同安静样式、取消选中切回快速信息页、上下限总表 / 流程清单空状态双向、回看藏标题条、试跑请求接到编辑器
//   stlist    20261024 ZJH P2-a3 调机态左栏工位列表：点行切工位、加检测 / 对位工位、产线闸拒、删工位确认 / 取消 / 被拒、操作员被挡、生产态不摆
//   strename  20261024 ZJH P2-a5 调机态左栏改工位名：没钩子不露、改成跟到新名、双击开框、撞名红字、产线闸拒、生产态不开
//   a4        20261024 ZJH P2-a4 顶栏方案 / 配方下拉：按方案过滤配方、调机态「＋ 新建配方…」（全缺省标未设定、底栏说号）、换方案、方案下拉里新建方案
//   undo      20261025 ZJH P2-b1 方案会话的撤销栈：两个工位上各加一个工具、换工位不清栈；Ctrl+Z / 顶栏「↶」撤到别的工位那一步时编辑器先切过去，
//             方案逐字节回到那一步之前；Ctrl+Y / Ctrl+Shift+Z 重做；悬停写哪一步；事后登记的改参能撤；重铺不清栈；栈外写入清栈、底栏说；
//             生产态按钮不露、快捷键不响应；生产时被改过，进调机态清栈
//   undostations 20261025 ZJH P2-b2a 加 / 删 / 改名工位进栈：底栏「撤销这一步」、删排第一的工位撤回按原位放回、改名撤回 = 反改名、
//             撤销被产线闸拒时栈不动、底栏按钮过时（之后又做了别的）不跳着撤
//   undorecipes 20261025 ZJH P2-b2b 配方进栈：照抄新建配方撤回 = 切回原来那份、没存的改动也回来；下拉切配方撤 / 重做；删工位撤回时同流程其它配方文件逐字节写回；
//             换到别的方案、PLC 直接换型清栈；20261104 ZJH U3：新建方案进栈（旧步作废、撤销 = 重新打开建之前那份且带着「脏则存」存下的改动、
//             重做 = 再打开新方案、跨方案撤 / 重做栈留着；在跑 / 原配方删了拒；新方案文件撤销后留在库里；外来换型、方案下拉照旧清；生产态建不进栈）
//   undonewsolboot 20261104 ZJH U3：开机没有方案建第一个不进栈（没有可回的）；从它再建第二个照常进栈、撤回第一个
//   undocmds  20261025 ZJH P2-b1 表驱动：编辑器各种命令（加工具、改参数值、加 / 删先后边、组群组 / 改名 / 拆开、开放 / 改名 / 取消开放、删工具）
//             各做一次 → 编辑器切到别的工位 → 撤（会话先切回来）→ 方案逐字节等于做之前 → 重做 → 逐字节等于做之后
#include <doctest/doctest.h>

#include "AppMode.h"            // 生产态 / 调机态
#include "BuiltinTools.h"       // 内置流程工具（编辑器接管调机态要它）
#include "FlowEditController.h"  // 编辑器（调机态盖页要接管了编辑器才摆）
#include "PluginHost.h"         // 插件注册表
#include "UiDesignCanvas.h"     // 被测：设计页工作区
#include "UiDesignerPage.h"     // 被测：设计页
#include "UiPropertyPanel.h"    // 被测：属性面板
#include "AppSettings.h"        // 设置作用域（子进程写临时目录）
#include "Audit.h"              // 20261019 ZJH Q14b：审计执行者（接管人记在它头上）
#include "DesignWidgets.h"      // 被测：标签 / 矩形
#include "ExposeBinding.h"      // 20261019 ZJH Q14c：开放项下拉的项
#include "ExposeWidgets.h"      // 20261019 ZJH Q14c 被测：数字调整框 / 复选框 / 组合框
#include "ViewWidgets.h"        // 20261019 ZJH Q14d 被测：对话框按钮 / 选项卡视图 / 对话框窗口
#include "ViewLayer.h"      // 20261027 ZJH P2-h6：对话框改成主窗口里的视图层
#include "WindowDepthProbe.h"   // 20261027 ZJH P2-h6：窗口层级量尺
#include "SystemSettingsPage.h"   // 20261027 ZJH P2-h6：系统设置页盖住视图层
#include "StorageSettingsPanel.h"   // 20261028 ZJH P3-h：存储页的说明 ⓘ（场景 p3h）
#include "UiI18n.h"             // 20261019 ZJH Q14g：译文
#include "I18n.h"               // 20261019 ZJH Q14g：程序装上的语言
#include <QScrollArea>          // 20261019 ZJH Q14g：100% 时的滚动区
#include <QScrollBar>           // 20261019 ZJH Q14g：滚动条
#include "DataVizWidgets.h"     // 20261019 ZJH Q14e 被测：表格 / 函数图 / 图片框 / 视图背景层
#include "InteractWidgets.h"    // 20261019 ZJH Q14f 被测：滑动条 / 单选按钮组 / 文本框
#include <QRadioButton>         // 20261019 ZJH Q14f：单选组的按钮
#include <QSlider>              // 20261019 ZJH Q14f：滑动条
#include <QDoubleSpinBox>       // 20261019 ZJH Q14e：小数编辑器
#include <QImage>               // 20261019 ZJH Q14e：造图
#include <QTableWidget>         // 20261019 ZJH Q14e：单元格编辑器的小表
#include <QListWidget>          // 20261019 ZJH Q14d：视图清单编辑器
#include <QTabBar>              // 20261019 ZJH Q14d：选项卡视图的页签
#include "SolutionInterface.h"  // 20261019 ZJH Q14c：节点上写开放项
#include "abi/ITool.h"          // 20261019 ZJH Q14c：假算子
#include "LineResults.h"        // 20261019 ZJH Q14b：结果汇集器（单次运行收尾）
#include "LineRuntime.h"        // 20261019 ZJH Q14b：产线运行时（场景 system）
#include "SystemWidgets.h"      // 20261019 ZJH Q14b 被测：执行控制 / 执行状态 / 接管开关
#include "UiEditSession.h"      // 20261019 ZJH Q14b：设计页预览（工作区 + 会话）
#include "BoundWidgets.h"       // 被测：数值
#include "Logger.h"             // 子进程日志写临时目录
#include "Paths.h"              // 子进程根目录
#include "PermGuard.h"          // 登录 / 注销（换运行视图）
#include "RailBar.h"            // 内建面板：工位节点栏
#include "RunWindow.h"          // 被测：运行画面
#include "StationTile.h"        // 被测：图像显示实例（件号核喂没喂到）
#include "StatusFooter.h"       // 底栏提示（设计页存不到时也说）
#include "Solution.h"           // 内存方案
#include "StationGrid.h"        // 内建面板：工位画面
#include "StatsPanel.h"         // 内建面板：统计
#include "Theme.h"              // 主题设置作用域
#include "ToolRegistry.h"       // 注册表
#include "UiCatalog.h"          // 缺省属性（uiDefaultProps）
#include "UiDoc.h"              // 画面文档
#include "UiGeometry.h"         // 映射（核几何）
#include "VerdictBlock.h"       // 内建面板：判定块
#include "AlarmCenter.h"        // 20261022 ZJH 界面 P1-b：报警中心（场景 uip1）
#include "AlarmPanel.h"         // 20261022 ZJH 界面 P1-b：报警面板（进右栏页签 / 单独摆）
#include "LogPanel.h"           // 20261022 ZJH 界面 P1-b：日志面板（单独摆：核换父到中央区）
#include "SideTabsPanel.h"      // 20261022 ZJH 界面 P1-b 被测：右栏页签
#include "TopBar.h"             // 20261022 ZJH 界面 P1-b / P1-d 被测：报警徽标、「单次」
#include "ElidedChip.h"         // 20261028 ZJH P3-c：顶栏里不该再有相机 chip
#include "QuartzStyle.h"        // 20261028 ZJH P3-d：代理样式
#include "Theme.h"              // 20261028 ZJH P3-d：样式表与令牌
#include <QCheckBox>            // 20261028 ZJH P3-d
#include <QRadioButton>         // 20261028 ZJH P3-d
#include <QTreeWidget>          // 20261028 ZJH P3-d
#include <QVBoxLayout>          // 20261028 ZJH P3-d
#include "IconNames.h"          // 20261028 ZJH P3 评审：图标名
#include "ThemedWidgets.h"      // 20261028 ZJH P3 部件被测
#include "ThemedStyle.h"        // 20261028 ZJH P3-e 被测：跟主题走的行内样式
#include "CheckItemTable.h"     // 20261028 ZJH P3-e 被测：检查项表的胶囊与色条
#include "ToolWorkspace.h"      // 20261028 ZJH P3-g / i 被测：工具面板的空状态与标题条（场景 p3gi）
#include "SetupSideColumn.h"    // 20261103 ZJH S1a：说明栏搬进整页右栏（场景 p3gi）
#include "SideParamPanel.h"     // 20261104 ZJH P2a：右栏上块的参数面板（「还没选工具」搬到这里，场景 p3gi）
#include "ToolBox.h"            // 20261028 ZJH P3-i 被测：工具库标题条（场景 p3gi）
#include "SpcChart.h"           // 20261028 ZJH P3-z 被测：SPC 限线标签挪到右端（场景 p3z）
#include "PreviewStrip.h"       // 20261111 ZJH S5 评审 S2 被测：调机图条按钮的图标 / 提示 / 对象名（场景 p3z ③）
#include "CalibWizard.h"        // 20261028 ZJH P3-z 被测：标定向导示意图按缩放比建（场景 p3z）
#include "LineStateView.h"      // 20261028 ZJH P3-z：运行态 chip 的产线视图（场景 p3z）
#include "ToolCatalog.h"        // 20261028 ZJH P3-z：类别色（场景 p3z）
#include <QStyleOptionSpinBox>  // 20261028 ZJH P3-z：数值框选项（场景 p3z）
#include <QPainter>             // 20261028 ZJH P3-z：让样式直接把数值框画进图里（场景 p3z）
#include "EditorToolBar.h"      // 20261028 ZJH P3-g 被测：「试跑一帧」请求接到编辑器（工具条提示区，场景 p3gi）
#include "HistoryPanel.h"       // 20261028 ZJH P3-i 被测：回看里的检查项表藏标题条（场景 p3gi）
#include "FlowListView.h"       // 20261028 ZJH P3-g 被测：流程清单空状态双向换（场景 p3gi）
#include "CommPage.h"           // 20261028 ZJH P3-e 被测：通讯页删除按钮的危险语气
#include "ExposePage.h"         // 20261028 ZJH P3-e 被测：开放页工具条「删除」的危险语气
#include "LinkStatusStrip.h"    // 20261028 ZJH P3-e 被测：主从件号错位横幅
#include <limits>               // 20261028 ZJH P3-e：缺值项的 NaN
#include "Icons.h"              // 20261028 ZJH P3 评审：themedIcon
#include <QSettings>            // 20261028 ZJH P3 评审：切主题前把设置换到临时目录
#include <QTemporaryDir>
#include <QFrame>               // 20261028 ZJH P3-c：组间竖线
#include "UndoSession.h"        // 20261025 ZJH P2-b1 被测：方案会话的撤销栈（场景 undo）
#include "FlowGroups.h"         // 20261025 ZJH P2-b1：场景 undocmds 读组出来的群组名
#include <QUndoStack>             // 20261025 ZJH P2-b1：场景 undo 往摘下来的会话栈里推一步
#include "LimitSheetPanel.h"    // 20261025 ZJH P2-b1：上下限总表写了之后登记一步
#include "ToolFlowView.h"       // 20261102 ZJH P3-3 / P3-4：工具流程区的页签（上下限页）
#include "RecordView.h"         // 20261102 ZJH P3-4：喂一条产线记录
#include "DisplayPack.h"        // 20261102 ZJH P3-4：记录里的显示包（检查项）
#include "PropertyPanel.h"      // 20261025 ZJH P2-b1：编辑器属性面板提交之后登记一步
#include <QTest>                // 20261025 ZJH P2-b1：按 Ctrl+Z / Ctrl+Y（走快捷键表，看撞没撞键）
#include <algorithm>            // 20261026 ZJH P2-f2a std::count_if：数标定点
#include "NewSolutionDialog.h"  // 20261024 ZJH P2-a2 被测：「新建方案」框（场景 newsol）
#include "RecipeDoc.h"          // 20261024 ZJH P2-a2：loadSolutionFile / flowDirOf / 临时空方案标记（场景 newsol）
#include "AssemblyDef.h"        // 20261024 ZJH P2-a2：建成的对位工位读回拍照位置表（场景 newsol）
#include "AsmTrunk.h"           // 20261109 ZJH G1：位置工位的所属键 kPositionOwnerKey（场景 designergrid）
#include "GridShape.h"          // 20261109 ZJH G1：生产网格的行列（场景 designergrid 核骨架照它排）
#include <QJsonObject>          // 20261109 ZJH G1：方案的相机段（场景 designergrid）
#include <QSet>                 // 20261109 ZJH G1：数骨架格子的行列（场景 designergrid）
#include "Station.h"            // 20261024 ZJH P2-a2：isAssemblyStation（场景 newsol）
#include <QDir>                 // 20261024 ZJH P2-a2：配方目录
#include <QJsonDocument>        // 20261024 ZJH P2-a2：读配方文件里写死的号
#include <QMessageBox>          // 20261024 ZJH P2-a2：没切过去的提示框
#include <functional>           // 20261024 ZJH P2-a2：等模态框的回调
#include "AddStationDialog.h"   // 20261024 ZJH P2-a3 被测：「加工位」小框（场景 stlist）
#include "RenameStationDialog.h"   // 20261024 ZJH P2-a5 被测：「改工位名」小框（场景 strename）
#include "SetupStationList.h"   // 20261024 ZJH P2-a3 被测：调机态左栏工位列表（场景 stlist）
#include "StepBar.h"            // 20261103 ZJH S1b：步骤条（场景 limitsheet 经「判定」进上下限总表）
#include "StepPages.h"          // 20261103 ZJH S1b：判定步骤页（场景 limitsheet 核中间那一格摆的是它）
#include <QAction>              // 20261103 ZJH S1b：工位列表「加工位 ▾」菜单里的项
#include "StationEdit.h"        // 20261024 ZJH P2-a3：组合根那一跳（场景 stlist 接真函数）
#include "NewRecipeDialog.h"    // 20261024 ZJH P2-a4 被测：「新建配方」小框（场景 a4）
#include <QListWidget>          // 20261024 ZJH P2-a3：工位列表的行
#include <QTabWidget>           // 20261022 ZJH 界面 P1-b：页签文字

#include <HalconCpp.h>           // 造一帧（喂图像显示）
#include "HalconView.h"          // 20261104 ZJH P3d：判定页自己的图（场景 judgepage 核它画的帧与叠加）
#include "SpcStore.h"            // 20261104 ZJH P3d：喂产线实测（场景 judgerecent「按最近 20 件」）
#include "CpkConfig.h"           // 20261109 ZJH CPK P1：统计项与规格（场景 cpkp1）
#include "CpkStats.h"            // 20261109 ZJH CPK P1：页签那一行与纯函数对账（场景 cpkp1）
#include "CpkStore.h"            // 20261109 ZJH CPK P1：喂件（场景 cpkp1）
#include "CpkPanel.h"            // 20261109 ZJH CPK P1 被测：右栏页签「CPK」（场景 cpkp1）
#include "CpkSettingsPanel.h"    // 20261109 ZJH CPK P1 被测：CPK 设置（场景 cpkp1）
#include "CpkHistogram.h"        // 20261109 ZJH CPK P3：直方图与纯函数对账（场景 cpkp3）
#include "CpkShifts.h"           // 20261109 ZJH CPK P3：班次（场景 cpkp3）
#include "CpkStatsPage.h"        // 20261109 ZJH CPK P3 被测：独立统计页（场景 cpkp3）
#include "CpkExport.h"           // 20261109 ZJH CPK P4：导出的表头 / 明细路径（场景 cpkp4 读回比对）
#include <QTimeEdit>             // 20261109 ZJH CPK P3：系统页的班次起止（场景 cpkp3）
#include <cmath>                 // 20261104 ZJH P3d：std::abs
#include <QGridLayout>           // 20261104 ZJH P3d：中央区网格（判定页摆在哪一格）
#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QKeyEvent>
#include <QFocusEvent>   // 20261019 ZJH Q14f 评审 A-M9：造窗口失活的失焦
#include "LocalFlowRunner.h"   // 20261112 ZJH 评审用例：等单跑回来
#include <QSignalSpy>    // 20261019 ZJH Q14f 评审 B-G4：控件发没发信号
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QSpinBox>
#include <QTabBar>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>   // 20261019 ZJH Q14g 评审：找属性面板的行名
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QHelpEvent>          // 20261019 ZJH Q14b 评审补：合成悬停提示事件
#include <QTableWidget>        // 20261019 ZJH Q14b 评审补：报警面板的确认格
#include <QHeaderView>         // 20261029 ZJH 审核 A7-5：检查项表各列的宽度模式
#include <QToolTip>            // 20261019 ZJH Q14b 评审补：核悬停提示的字
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QSettings>
#include <QTemporaryDir>
#include <QShortcut>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QStandardItemModel>   // 20261104 ZJH P4：新建方案框「＋ 加相机 ▾」列表里哪项灰着（场景 newsolchips）
#include <QDoubleSpinBox>      // 20261019 ZJH Q14c：数字调整框里面的框
#include <QMutex>              // 20261019 ZJH Q14c：内存日志槽的锁
#include <QJsonArray>          // 20261019 ZJH Q14c：锁定参数的清单
#include <QDialog>             // 20261019 ZJH Q14c 评审 A-1：数弹了几个登录框
#include <QWheelEvent>         // 20261019 ZJH Q14c 评审 A-3：组合框不吃滚轮
#include <cmath>
#include <cstdio>
#include <string>
#include <cstdlib>
#include <cstring>
#include <memory>

#ifdef _WIN32
#include <crtdbg.h>    // Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // SetErrorMode：崩溃不弹 WER 对话框
#endif
#include "UiChildSupport.h"   // 20261026 ZJH 子进程收尾（直接终止本进程）与父进程两段等待

using namespace quartz::ui;
namespace qv = quartz::vision;

namespace {

// ============================================================================
// 20261019 ZJH 子进程一侧
// ============================================================================

int g_nFails = 0;   // 20261019 ZJH 本场景失败条数

// 20261019 ZJH 断言：不过就打一行 FAIL 并计数（不中断场景，后面的照样跑）
void expect(bool bOk, const char* szWhat, const QString& strDetail = QString()) {
    std::printf("%s %s %s\n", bOk ? "ok  " : "FAIL", szWhat, bOk ? "" : qPrintable(strDetail));
    std::fflush(stdout);
    if (!bOk) ++g_nFails;
}

// 20261019 ZJH 推事件循环（含 deleteLater）
void pump(int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

// 20261019 ZJH 矩形写成字（不过时打出来）
QString rectText(const QRect& rc) {
    return QStringLiteral("(%1,%2 %3x%4)").arg(rc.x()).arg(rc.y()).arg(rc.width()).arg(rc.height());
}

// 20261019 ZJH 台架：两个本机检测工位的内存方案 + 运行画面（不接编辑器：生产态用例用不着）
struct DesignUiRig {
    qv::ToolRegistry registry;                                                  // 20261019 ZJH 空注册表（工位流程是空的）
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("ui-design"));   // 20261019 ZJH 内存方案
    std::unique_ptr<RunWindow> pWin;                                            // 20261019 ZJH 运行画面（堆上：_Exit 前不析构）
    std::unique_ptr<FlowEditController> pEditor;                               // 20261019 ZJH T4：编辑器（调机态盖页要接管了编辑器才摆）

    // 20261102 ZJH P3-3 / P3-4：fnExtra = 场景自己往方案里加的流程（建窗口与编辑器之前；缺省不加）
    bool setUp(bool bEditor = false, const QString& strRoot = QString(), const std::function<void(qv::Solution&)>& fnExtra = {}) {
        for (const char* sz : {"S1", "S2"}) {   // 20261019 ZJH 两个本机工位（名字 ASCII：日志里好认）
            qv::StationDef st;
            st.strName = QString::fromLatin1(sz);
            st.strExecutor = QStringLiteral("local");
            st.trigger = qv::TriggerMode::Software;
            sol.stations.push_back(st);
        }
        if (fnExtra) fnExtra(sol);   // 20261102 ZJH 场景自己加的（工位流程等）
        if (bEditor) {   // 20261019 ZJH 与组合根同口径：真插件 + 内置流程工具
            qv::PluginHost host;
            host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
            QString strErr;
            qv::registerBuiltinFlowTools(registry, &strErr);
        }
        pWin = std::make_unique<RunWindow>(sol, registry, QVector<qv::PluginRecord>());
        if (bEditor) {
            pEditor = std::make_unique<FlowEditController>(sol, registry, strRoot + QStringLiteral("/sol.json"));
            pWin->setFlowEditor(pEditor.get());
        }
        pWin->resize(1600, 900);
        pWin->show();
        pump(150);
        AppMode::instance().setMode(AppMode::Mode::Run);   // 20261019 ZJH 生产态（设置已指到临时目录，落盘不碰用户的）
        pump(100);
        return pWin->panelHost() != nullptr;
    }
    // 20261019 ZJH 中央区上的映射几何（与 FreePlacer 同一个函数）
    QRect mapped(const QRect& rcDesign, const QSize& szDesign = QSize(1200, 800)) const {
        return uiMapRect(rcDesign, szDesign, pWin->panelHost()->size());
    }
};

// 20261019 ZJH 两个视图的文档：view1（操作员）= 工位画面 + 判定块 + 矩形底框 + 叠在上面的标签 + 数值；view2（工程师、管理员）= 工位栏 + 统计
UiDoc twoViewDoc() {
    UiDoc doc;
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("操作员画面");
    QVariantMap mapLabel = uiDefaultProps(QStringLiteral("label"));
    mapLabel.insert(QStringLiteral("text"), QStringLiteral("一号线"));
    QVariantMap mapNum = uiDefaultProps(QStringLiteral("numeric"));
    mapNum.insert(QStringLiteral("station"), QStringLiteral("S1"));
    mapNum.insert(QStringLiteral("source"), QStringLiteral("找圆.diameter"));
    v1.vecWidgets << UiWidget{QStringLiteral("image"), QStringLiteral("image"), QRect(0, 0, 800, 800), {}}
                  << UiWidget{QStringLiteral("verdict"), QStringLiteral("verdict"), QRect(800, 0, 400, 200), {}}
                  << UiWidget{QStringLiteral("rect#1"), QStringLiteral("rect"), QRect(800, 200, 400, 600), uiDefaultProps(QStringLiteral("rect"))}
                  << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(820, 220, 200, 40), mapLabel}
                  << UiWidget{QStringLiteral("numeric#1"), QStringLiteral("numeric"), QRect(820, 300, 300, 200), mapNum}
                  << UiWidget{QStringLiteral("gauge#1"), QStringLiteral("gauge"), QRect(0, 0, 50, 50), {}};   // 20261019 ZJH 认不出的种类：跳过
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("工程师画面");
    v2.vecWidgets << UiWidget{QStringLiteral("rail"), QStringLiteral("rail"), QRect(0, 0, 300, 800), {}}
                  << UiWidget{QStringLiteral("stats"), QStringLiteral("stats"), QRect(300, 0, 900, 800), {}};
    doc.vecViews = {v1, v2};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view2"), QStringLiteral("view2")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 中央区里某个部件在孩子表里排第几（raise 会把它挪到末尾：排得越后越在上面）
int stackIndex(QWidget* pHost, QWidget* w) {
    return static_cast<int>(pHost->children().indexOf(w));
}

// 20261019 ZJH 场景 runplace（T3）
int scenarioRunPlace() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 工程师：看 view2
    pump(150);
    pWin->setUiDoc(twoViewDoc());
    pump(200);
    expect(pWin->runViewId() == QStringLiteral("view2"), "engineer sees the engineer run view", pWin->runViewId());
    auto* pRail = pWin->findChild<RailBar*>();
    auto* pStats = pWin->findChild<StatsPanel*>();
    auto* pVerdict = pWin->findChild<VerdictBlock*>();
    auto* pGrid = pWin->findChild<StationGrid*>();
    expect(pRail && pStats && pVerdict && pGrid, "built-in panels exist");
    if (!pRail || !pStats || !pVerdict || !pGrid) return 1;
    expect(pRail->isVisible() && pRail->geometry() == pRig->mapped(QRect(0, 0, 300, 800)), "rail is placed by the mapped design rect",
           rectText(pRail->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()));
    expect(pStats->isVisible() && pStats->geometry() == pRig->mapped(QRect(300, 0, 900, 800)), "stats is placed by the mapped design rect", rectText(pStats->geometry()));
    expect(pRail->parentWidget() == pHost && pStats->parentWidget() == pHost, "built-in panels stay children of the panel host");
    expect(!pVerdict->isVisible() && !pGrid->isVisible(), "panels not in the run view are hidden");
    expect(pWin->findChildren<LabelWidget*>().isEmpty(), "instances of the other view are not built yet");

    PermGuard::instance().logout();   // 20261019 ZJH 注销：操作员 → view1
    pump(200);
    expect(pWin->runViewId() == QStringLiteral("view1"), "operator sees the operator run view", pWin->runViewId());
    expect(pGrid->isVisible() && pGrid->geometry() == pRig->mapped(QRect(0, 0, 800, 800)), "image grid placed", rectText(pGrid->geometry()));
    expect(pVerdict->isVisible() && pVerdict->geometry() == pRig->mapped(QRect(800, 0, 400, 200)), "verdict placed", rectText(pVerdict->geometry()));
    expect(!pRail->isVisible() && !pStats->isVisible(), "the engineer view's panels are hidden");
    const QList<LabelWidget*> lstLabels = pWin->findChildren<LabelWidget*>();
    const QList<RectWidget*> lstRects = pWin->findChildren<RectWidget*>();
    const QList<NumericPanel*> lstNums = pWin->findChildren<NumericPanel*>();
    expect(lstLabels.size() == 1 && lstRects.size() == 1 && lstNums.size() == 1, "one label, one rectangle, one numeric built");
    if (lstLabels.size() != 1 || lstRects.size() != 1 || lstNums.size() != 1) return 1;
    QPointer<LabelWidget> pLabel = lstLabels.first();
    RectWidget* pRect = lstRects.first();
    NumericPanel* pNum = lstNums.first();
    expect(pLabel->parentWidget() == pHost && pRect->parentWidget() == pHost && pNum->parentWidget() == pHost, "instances are children of the panel host");
    expect(pLabel->text() == QStringLiteral("一号线"), "label text from props", pLabel->text());
    expect(pNum->station() == QStringLiteral("S1"), "numeric bound from props", pNum->station());
    expect(pLabel->geometry() == pRig->mapped(QRect(820, 220, 200, 40)), "label placed", rectText(pLabel->geometry()));
    expect(stackIndex(pHost, pVerdict) < stackIndex(pHost, pRect) && stackIndex(pHost, pRect) < stackIndex(pHost, pLabel)
               && stackIndex(pHost, pLabel) < stackIndex(pHost, pNum),
           "z order follows the widget order (later on top)");

    pWin->resize(1400, 800);   // 20261019 ZJH 中央区变小：按比例重算
    pump(250);
    expect(pLabel->geometry() == pRig->mapped(QRect(820, 220, 200, 40)), "label re-placed after the host resized", rectText(pLabel->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()));
    expect(pGrid->geometry() == pRig->mapped(QRect(0, 0, 800, 800)), "grid re-placed after the host resized", rectText(pGrid->geometry()));
    pWin->resize(1600, 900);
    pump(250);
    expect(pWin->width() == 1600 && pWin->height() <= 900, "window keeps its width and stays within 1600 x 900",
           QStringLiteral("%1 x %2").arg(pWin->width()).arg(pWin->height()));

    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 换回工程师：实例藏起、不删
    pump(200);
    expect(pLabel && !pLabel->isVisible(), "the operator view's label is hidden but kept");
    PermGuard::instance().logout();
    pump(200);
    expect(pLabel && pLabel->isVisible() && pWin->findChildren<LabelWidget*>().size() == 1, "switching back reuses the same label widget");

    pWin->setUiDoc(twoViewDoc());   // 20261019 ZJH 换文档：实例整批重建
    pump(200);
    expect(!pLabel, "a new document drops the old instance");
    expect(pWin->findChildren<LabelWidget*>().size() == 1, "and builds a fresh one");
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 开发时看样子用：设了环境变量 QUARTZ_UIDESIGN_SHOT（目录）就把窗口抓成 <目录>/<名字>.png；不设什么都不做（正式跑用例不截）
void devShot(QWidget* w, const char* szName) {
    const QString strDir = qEnvironmentVariable("QUARTZ_UIDESIGN_SHOT");
    if (strDir.isEmpty()) return;
    w->grab().save(strDir + QLatin1Char('/') + QLatin1String(szName) + QStringLiteral(".png"));
}

// 20261019 ZJH 存盘回调收到的（停手存盘、收尾存盘）
struct SaveLog {
    QVector<UiDoc> vecDocs;    // 20261019 ZJH 每次存的文档
    QVector<bool>  vecFinal;   // 20261019 ZJH 每次是不是收尾那一次
    QString        strFail;    // 20261019 ZJH 非空 = 这一次存不到（原因），不记进上面两张表
    int            nFailed = 0;   // 20261019 ZJH 存不到了几次
};

// 20261019 ZJH 打开设计页的上下文（检测出厂文档、两个工位、存盘记进 pLog）
UiDesignContext designContext(RunWindow* pWin, SaveLog* pLog) {
    UiDesignContext ctx;
    ctx.doc = pWin->uiDoc();
    ctx.lstStations = {QStringLiteral("S1"), QStringLiteral("S2")};
    ctx.lstGridTitles = pWin->gridTileTitles();   // 20261109 ZJH G1：与组合根同口径——工位画面骨架照生产网格此刻的格子画
    ctx.mapSources.insert(QStringLiteral("S1"), {QStringLiteral("找圆.diameter")});
    ctx.fnSave = [pLog](const UiDoc& doc, bool bFinal) {
        if (!pLog->strFail.isEmpty()) {   // 20261019 ZJH 注入失败
            ++pLog->nFailed;
            return pLog->strFail;
        }
        pLog->vecDocs << doc;
        pLog->vecFinal << bFinal;
        return QString();   // 20261019 ZJH 存好了
    };
    return ctx;   // 20261019 ZJH 返回上下文
}

// 20261019 ZJH 控件库里某种类的那一行
QTreeWidgetItem* libraryItem(QTreeWidget* pTree, const QString& strKind) {
    for (int c = 0; c < pTree->topLevelItemCount(); ++c) {
        QTreeWidgetItem* pCat = pTree->topLevelItem(c);
        for (int i = 0; i < pCat->childCount(); ++i) {
            if (pCat->child(i)->data(0, Qt::UserRole).toString() == strKind) return pCat->child(i);
        }
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 在工作区上按 / 拖 / 放（真鼠标事件：与用户拖动同一条路）
void mouseDrag(QWidget* w, const QPoint& ptFrom, const QPoint& ptTo, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(ptFrom), w->mapToGlobal(QPointF(ptFrom)), Qt::LeftButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &press);
    const QPoint ptMid = (ptFrom + ptTo) / 2;   // 20261019 ZJH 中途一下（超过拖动距离）
    QMouseEvent move1(QEvent::MouseMove, QPointF(ptMid), w->mapToGlobal(QPointF(ptMid)), Qt::NoButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &move1);
    QMouseEvent move2(QEvent::MouseMove, QPointF(ptTo), w->mapToGlobal(QPointF(ptTo)), Qt::NoButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &move2);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(ptTo), w->mapToGlobal(QPointF(ptTo)), Qt::LeftButton, Qt::NoButton, eMods);
    QApplication::sendEvent(w, &release);
}

// 20261019 ZJH 按一个键（直送部件：与有焦点时的按键同一个处理函数）
void sendKey(QWidget* w, int nKey, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    QKeyEvent press(QEvent::KeyPress, nKey, eMods);
    QApplication::sendEvent(w, &press);
}

// 20261019 ZJH 设计页里当前视图某控件的设计矩形
QRect designRect(UiDesignerPage* pPage, const char* szId) {
    const UiWidget* w = pPage->session() ? pPage->session()->currentView().find(QLatin1String(szId)) : nullptr;
    return w ? w->rc : QRect();
}

// 20261110 ZJH R1：设计页现在打开落在登录角色的运行视图（工程师 = view2）。本意是改主视图（view1）的老场景，打开之后显式切到第 0 个页签
void showMainView(RunWindow* pWin) {
    UiDesignerPage* pPage = pWin ? pWin->uiDesigner() : nullptr;   // 20261110 ZJH 设计页
    if (!pPage || !pPage->isOpen() || pPage->viewTabs()->count() < 1) return;   // 20261110 ZJH 没开着 / 没页签：不动
    pPage->viewTabs()->setCurrentIndex(0);   // 20261110 ZJH 同用户点第一个页签
    pump(30);
}

// 20261019 ZJH 场景 designer（T4）
int scenarioDesigner(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261019 ZJH 调机态
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    showMainView(pWin);   // 20261110 ZJH R1：这个场景改的是主视图（打开落在工程师的运行视图 view2，先切回第 0 个）
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return 1;
    expect(pWin->setupPage() == 4, "designer is setup page 4", QString::number(pWin->setupPage()));
    expect(pPage->isVisible() && pPage->parentWidget() == pWin->panelHost(), "designer covers the panel host in place (not a dialog)");
    expect(pPage->width() >= pWin->panelHost()->width() - 8, "designer spans the panel host", QStringLiteral("%1 / %2").arg(pPage->width()).arg(pWin->panelHost()->width()));
    expect(pWin->width() == 1600, "window keeps its width with the designer open", QString::number(pWin->width()));

    QTreeWidget* pLib = pPage->library();
    // 20261019 ZJH Q14b：五类（系统 / 运行面板 / 数据可视化 / 交互 / 样式），系统排第一（同 MERLIC）
    expect(pLib->topLevelItemCount() == 6, "library lists six categories (Q14d: view selection)", QString::number(pLib->topLevelItemCount()));
    expect(pLib->topLevelItemCount() > 0 && pLib->topLevelItem(0)->text(0) == QStringLiteral("系统"), "the system category comes first",
           pLib->topLevelItemCount() > 0 ? pLib->topLevelItem(0)->text(0) : QString());
    expect(libraryItem(pLib, QStringLiteral("runControl")) && libraryItem(pLib, QStringLiteral("lineState")) && libraryItem(pLib, QStringLiteral("takeOver")),
           "the library offers run control, line state and take-over");
    QTreeWidgetItem* pItVerdict = libraryItem(pLib, QStringLiteral("verdict"));
    QTreeWidgetItem* pItStats = libraryItem(pLib, QStringLiteral("stats"));
    expect(pItVerdict && !(pItVerdict->flags() & Qt::ItemIsEnabled), "a built-in already in the view is greyed out");
    expect(pItStats && (pItStats->flags() & Qt::ItemIsEnabled), "a built-in not in the view can be inserted");

    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261019 ZJH 双击：插到左上角
    pump(100);
    UiDesignCanvas* pCanvas = pPage->canvas();
    auto* pPrev = qobject_cast<LabelWidget*>(pCanvas->previewOf(QStringLiteral("label#1")));
    expect(pPrev != nullptr, "the preview of a label is a real LabelWidget");
    expect(designRect(pPage, "label#1") == QRect(0, 0, 160, 40), "inserted at the top-left with the default size", rectText(designRect(pPage, "label#1")));
    if (pPrev) expect(pPrev->geometry() == pCanvas->toScreen(QRect(0, 0, 160, 40)), "preview placed by the canvas scale", rectText(pPrev->geometry()));
    expect(pPage->session()->selection() == QStringList{QStringLiteral("label#1")}, "the new widget is selected");
    auto* pText = qobject_cast<QLineEdit*>(pPage->properties()->editorFor(QStringLiteral("prop:text")));
    expect(pText && pText->text() == QStringLiteral("标签"), "the property panel shows the label text", pText ? pText->text() : QStringLiteral("<no editor>"));
    if (!pText) return 1;
    pText->setText(QStringLiteral("一号线"));
    emit pText->editingFinished();   // 20261019 ZJH 同用户打完字回车
    pump(50);
    expect(pPage->session()->currentView().find(QStringLiteral("label#1"))->mapProps.value(QStringLiteral("text")).toString() == QStringLiteral("一号线"),
           "editing the property changes the document right away");
    if (pPrev) expect(pPrev->text() == QStringLiteral("一号线"), "the preview follows", pPrev->text());
    expect(pLog->vecDocs.isEmpty(), "nothing saved while still editing");
    pump(800);   // 20261019 ZJH 停手 0.5 s：存
    expect(pLog->vecDocs.size() == 1 && !pLog->vecFinal.value(0, true), "saved once after a 0.5 s pause", QString::number(pLog->vecDocs.size()));

    auto* pW = qobject_cast<QSpinBox*>(pPage->properties()->editorFor(QStringLiteral("geom:w")));
    expect(pW != nullptr, "width editor exists");
    if (!pW) return 1;
    pW->setValue(5);   // 20261019 ZJH 标签最小宽 16
    pump(50);
    expect(designRect(pPage, "label#1").width() == 16, "width is clamped to the minimum", rectText(designRect(pPage, "label#1")));
    expect(pW->value() == 16, "the editor shows the clamped value", QString::number(pW->value()));
    pPage->undo();
    pump(50);
    expect(designRect(pPage, "label#1").width() == 160, "undo restores the width", rectText(designRect(pPage, "label#1")));

    pCanvas->setFocus();
    QKeyEvent ov(QEvent::ShortcutOverride, Qt::Key_Right, Qt::NoModifier);   // 20261019 ZJH 窗口的「→ 下一帧」快捷键不抢：工作区接住覆盖
    QApplication::sendEvent(pCanvas, &ov);
    expect(ov.isAccepted(), "the canvas accepts the shortcut override for arrow keys");
    sendKey(pCanvas, Qt::Key_Right);
    pump(30);
    expect(designRect(pPage, "label#1").topLeft() == QPoint(1, 0), "right arrow nudges by one pixel", rectText(designRect(pPage, "label#1")));
    sendKey(pCanvas, Qt::Key_Down, Qt::ShiftModifier);
    pump(30);
    expect(designRect(pPage, "label#1").topLeft() == QPoint(1, 10), "shift + down nudges by one grid step", rectText(designRect(pPage, "label#1")));

    // 20261019 ZJH 鼠标拖动（吸网格）：从标签中间往右下拖
    const double dS = pCanvas->scale();
    const QRect rcScr = pCanvas->toScreen(designRect(pPage, "label#1"));
    mouseDrag(pCanvas, rcScr.center(), rcScr.center() + QPoint(qRound(57 * dS), qRound(33 * dS)));
    pump(50);
    const QRect rcMoved = designRect(pPage, "label#1");
    expect(rcMoved.x() % 10 == 0 && rcMoved.y() % 10 == 0 && rcMoved.x() >= 50 && rcMoved.y() >= 40, "a mouse drag moves the widget and snaps it to the grid", rectText(rcMoved));
    expect(rcMoved.size() == QSize(160, 40), "moving keeps the size", rectText(rcMoved));
    // 20261019 ZJH 拖右下角手柄改大小
    const QRect rcScr2 = pCanvas->toScreen(rcMoved);
    const QPoint ptHandle = rcScr2.topLeft() + QPoint(rcScr2.width(), rcScr2.height());
    mouseDrag(pCanvas, ptHandle, ptHandle + QPoint(qRound(44 * dS), qRound(26 * dS)));
    pump(50);
    const QRect rcResized = designRect(pPage, "label#1");
    expect(rcResized.topLeft() == rcMoved.topLeft() && rcResized.width() > 160 && (rcResized.x() + rcResized.width()) % 10 == 0, "dragging the corner handle resizes it on the grid", rectText(rcResized));
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    QMenu* pMenu = pCanvas->buildContextMenu(pPage);
    int nEnabled = 0;   // 20261019 ZJH 一个选中：剪切 / 复制 / 删除 / 四个层次可点，粘贴不可（没复制过），对齐不可
    QMenu* pAlignSub = nullptr;
    for (QAction* pAct : pMenu->actions()) {
        if (pAct->menu()) pAlignSub = pAct->menu();
        else if (!pAct->isSeparator() && pAct->isEnabled()) ++nEnabled;
    }
    expect(nEnabled == 7, "context menu: seven actions enabled for one selection", QString::number(nEnabled));
    expect(pAlignSub && !pAlignSub->isEnabled(), "context menu: align needs two");
    pMenu->deleteLater();

    pPage->addView();
    pump(100);
    QTabBar* pTabs = pPage->viewTabs();
    expect(pTabs->count() == 3 && pTabs->currentIndex() == 2, "a new view tab is added and current", QString::number(pTabs->count()));
    QTreeWidgetItem* pItVerdict2 = libraryItem(pLib, QStringLiteral("verdict"));
    expect(pItVerdict2 && (pItVerdict2->flags() & Qt::ItemIsEnabled), "in the empty view every built-in can be inserted");
    pPage->beginRenameView(2);
    QLineEdit* pRename = pPage->renameEditor();
    expect(pRename != nullptr, "renaming opens an inline editor on the tab");
    if (pRename) {
        pRename->setText(QStringLiteral("检查"));
        emit pRename->editingFinished();
        pump(50);
    }
    expect(pTabs->tabText(2) == QStringLiteral("检查"), "the tab is renamed in place", pTabs->tabText(2));
    // 20261019 ZJH 拉框（出厂视图被面板铺满、没有空白处，在这个空视图里拉）：插两个标签，从右下空白处往回框住它们
    pPage->insertFromLibrary(QStringLiteral("label"));
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(50);
    pPage->session()->clearSelection();
    mouseDrag(pCanvas, pCanvas->toScreen(QRect(600, 400, 1, 1)).topLeft(), pCanvas->toScreen(QRect(50, 20, 1, 1)).topLeft());
    pump(50);
    expect(pPage->session()->selection() == QStringList({QStringLiteral("label#1"), QStringLiteral("label#2")}), "a rubber band from empty space selects what it touches",
           pPage->session()->selection().join(QLatin1Char(',')));
    expect(pPage->session()->currentView().find(QStringLiteral("label#1"))->rc.topLeft() == QPoint(0, 0), "the band does not move anything");
    emit pTabs->tabCloseRequested(0);   // 20261019 ZJH 主视图不能关
    pump(30);
    expect(pTabs->count() == 3 && pPage->statusText().contains(QStringLiteral("主视图不能删")), "the main view cannot be closed", pPage->statusText());
    pTabs->setCurrentIndex(0);
    pump(50);
    expect(pPage->session()->currentViewIndex() == 0, "clicking a tab switches the view");

    // 20261019 ZJH 遮挡提示：插一个矩形挪到判定块上
    pPage->insertFromLibrary(QStringLiteral("rect"));
    pump(80);
    auto* pX = qobject_cast<QSpinBox*>(pPage->properties()->editorFor(QStringLiteral("geom:x")));
    auto* pY = qobject_cast<QSpinBox*>(pPage->properties()->editorFor(QStringLiteral("geom:y")));
    expect(pX && pY, "rect geometry editors exist");
    if (pX && pY) {
        pX->setValue(910);
        pY->setValue(10);
        pump(50);
    }
    expect(pPage->statusText().contains(QStringLiteral("「判定块」被上面的控件压住了")), "covering the verdict block is pointed out", pPage->statusText());
    devShot(pWin, "designer_view1");   // 20261019 ZJH 开发看样子：设计页（主视图 + 选中的矩形 + 遮挡提示）

    const int nSavesBefore = static_cast<int>(pLog->vecDocs.size());
    QPushButton* pFinish = nullptr;
    for (QPushButton* p : pPage->findChildren<QPushButton*>()) if (p->text() == QStringLiteral("完成")) pFinish = p;
    expect(pFinish != nullptr, "finish button exists");
    if (pFinish) pFinish->click();
    pump(200);
    expect(pWin->setupPage() == 0, "finish returns to the workbench", QString::number(pWin->setupPage()));
    expect(!pPage->isOpen() && !pPage->isVisible(), "the designer session is closed and the page hidden");
    expect(pLog->vecDocs.size() == nSavesBefore + 1 && pLog->vecFinal.last(), "finish saves the pending edits as the final save",
           QStringLiteral("%1 -> %2").arg(nSavesBefore).arg(pLog->vecDocs.size()));
    const UiView* pView1 = pWin->uiDoc().view(QStringLiteral("view1"));
    expect(pView1 && pView1->find(QStringLiteral("label#1")) && pView1->find(QStringLiteral("rect#1")), "the run window now holds the designed document");
    expect(pWin->uiDoc() == pLog->vecDocs.last(), "the run window holds exactly what was saved");
    expect(pWin->width() == 1600 && pWin->height() <= 900, "window keeps its width", QStringLiteral("%1 x %2").arg(pWin->width()).arg(pWin->height()));

    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261019 ZJH 生产态：操作员看 view1（有那个标签）
    PermGuard::instance().logout();
    pump(250);
    bool bShown = false;
    for (LabelWidget* p : pWin->findChildren<LabelWidget*>()) {
        if (p->parentWidget() == pWin->panelHost() && p->isVisible() && p->text() == QStringLiteral("一号线")) bShown = true;
    }
    expect(bShown, "production shows the designed label");
    devShot(pWin, "designer_production");   // 20261019 ZJH 开发看样子：生产态按设计摆
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 场景 designer2（T4）：设计页的去留
int scenarioDesigner2(const QString& strRoot) {
    auto* pRig = new DesignUiRig();
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(150);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage) return 1;
    // 20261019 ZJH 背景色经取色框选「和现在一样的颜色」：没改，不能报「颜色要写成 #rrggbb」（自查：曾在会话改完之后读改之前拿的视图引用）
    pPage->session()->clearSelection();
    pPage->properties()->rebuildNow();
    QToolButton* pPick = nullptr;
    if (QWidget* pBgEd = pPage->properties()->editorFor(QStringLiteral("view:bg"))) {
        for (QToolButton* p : pBgEd->findChildren<QToolButton*>()) if (p->text() == QStringLiteral("…")) pPick = p;
    }
    expect(pPick != nullptr, "the view background editor has a pick button");
    const auto pickColor = [&](const QString& strColor) {   // 20261019 ZJH 点「…」，取色框里选这个颜色再确定
        QTimer::singleShot(80, [strColor] {
            if (auto* pDlg = qobject_cast<QColorDialog*>(QApplication::activeModalWidget())) {
                pDlg->setCurrentColor(QColor(strColor));
                pDlg->accept();
            }
        });
        if (pPick) pPick->click();
        pump(80);
    };
    pickColor(QStringLiteral("#1e88e5"));
    expect(pPage->session()->currentView().strBg == QStringLiteral("#1e88e5"), "picking a colour sets the view background", pPage->session()->currentView().strBg);
    pickColor(QStringLiteral("#1e88e5"));   // 20261019 ZJH 再选同一个：不改、不报格式不对
    expect(!pPage->statusText().contains(QStringLiteral("#rrggbb")), "picking the same colour again is not reported as a bad format", pPage->statusText());
    // 20261019 ZJH Q14d 评审 A-I2 / A-M5（R7）：视图里有内建面板、对操作员只读——状态行说内建面板不受只读限制；改回读写就不说
    if (auto* pAcc = qobject_cast<QComboBox*>(pPage->properties()->editorFor(QStringLiteral("access:operator")))) {
        pAcc->setCurrentIndex(pAcc->findData(QStringLiteral("read")));
        pump(80);
        expect(pPage->statusText().contains(QStringLiteral("不受只读限制")), "a read-only view with built-in panels says they are not limited by it", pPage->statusText());
        pAcc = qobject_cast<QComboBox*>(pPage->properties()->editorFor(QStringLiteral("access:operator")));   // 20261019 ZJH 结构键变了：编辑器重建过
        if (pAcc) pAcc->setCurrentIndex(pAcc->findData(QStringLiteral("write")));
        pump(80);
        expect(!pPage->statusText().contains(QStringLiteral("不受只读限制")), "back to read/write the hint is gone", pPage->statusText());
    } else {
        expect(false, "the view access editor is there");
    }
    pPage->flushSave(false);   // 20261019 ZJH 取色那一处先存掉、记录清零：下面的存盘次数从这里数（不受停手存盘的计时影响）
    pLog->vecDocs.clear();
    pLog->vecFinal.clear();
    pPage->insertFromLibrary(QStringLiteral("rect"));   // 20261019 ZJH 改一处（插进当前视图；视图编号下面现取）
    pump(50);
    const QString strView = pPage->session()->currentView().strId;
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261019 ZJH 回生产态：改动先交给运行画面，页面留着
    pump(200);
    const UiView* pV = pWin->uiDoc().view(strView);
    expect(pV && pV->find(QStringLiteral("rect#1")), "leaving setup hands the edits to the run window");
    expect(pLog->vecDocs.size() == 1 && !pLog->vecFinal.last(), "and saves them (not final)", QString::number(pLog->vecDocs.size()));
    expect(pPage->isOpen() && pWin->setupPage() == 4, "the designer stays open on page 4 across production");
    expect(!pPage->isVisible(), "but the page itself is hidden in production (B-9)");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(200);
    expect(pPage->isVisible() && pPage->session() && pPage->session()->canUndo(), "back in setup the designer is still there with its undo history");
    UiDesignContext ctxAgain = designContext(pWin, pLog);
    ctxAgain.doc = UiDoc::factoryDoc(true);   // 20261019 ZJH 再点「界面」：不重开（不拿新上下文的文档）
    pWin->openUiDesigner(ctxAgain);
    pump(80);
    expect(pPage->session()->currentView().find(QStringLiteral("rect#1")), "opening again keeps the running session");
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(30);
    pPage->session()->selectAll();   // 20261019 ZJH 右键菜单建好、还开着（菜单 exec 期间 PLC 远程换型会走到下面的关闭）
    QMenu* pMenuOpen = pPage->canvas()->buildContextMenu(pPage);
    pWin->closeUiDesigner();   // 20261019 ZJH 换型时组合根这样关：存完再关
    pump(100);
    expect(!pPage->isOpen() && pWin->setupPage() == 0, "closeUiDesigner closes the page and returns to the workbench");
    expect(pLog->vecDocs.size() == 2 && pLog->vecFinal.last(), "and saves the pending edit as the final save", QString::number(pLog->vecDocs.size()));
    const UiDoc docClosed = pWin->uiDoc();
    int nTriggered = 0;   // 20261019 ZJH 会话已丢，再点菜单里每一项（含对齐子菜单）：不碰已丢的会话、什么也不改
    for (QAction* pAct : pMenuOpen->actions()) {
        if (pAct->menu()) {
            for (QAction* pSub : pAct->menu()->actions()) { pSub->trigger(); ++nTriggered; }
        } else if (!pAct->isSeparator()) {
            pAct->trigger();
            ++nTriggered;
        }
    }
    pump(50);
    expect(nTriggered == 14, "every context menu action was clicked after the session closed", QString::number(nTriggered));
    expect(pLog->vecDocs.size() == 2 && pWin->uiDoc() == docClosed && !pPage->isOpen(), "clicking a stale menu changes and saves nothing");
    pMenuOpen->deleteLater();
    // 20261019 ZJH 评审 B-7：换成管理员（也能改界面）不关设计页、撤销历史还在
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(100);
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(30);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Admin);
    pump(200);
    expect(pPage->isOpen() && pPage->session() && pPage->session()->canUndo(), "switching to an admin (who may edit layouts) keeps the designer and its history");
    // 20261019 ZJH 评审 B-3：换型重读——先存到打开时的方案旁边、关页，再读新方案的画面
    const int nBeforeReload = static_cast<int>(pLog->vecDocs.size());
    int nSavesAtLoad = -1;   // 20261019 ZJH 读新画面那一刻已经存了几次
    const UiDoc docNew = twoViewDoc();
    pWin->reloadUiDoc([&] {
        nSavesAtLoad = static_cast<int>(pLog->vecDocs.size());
        return docNew;
    });
    pump(100);
    expect(nSavesAtLoad == nBeforeReload + 1 && pLog->vecFinal.last(), "a recipe change saves the open designer before reading the new screens",
           QStringLiteral("%1 -> %2").arg(nBeforeReload).arg(nSavesAtLoad));
    expect(!pPage->isOpen() && pWin->uiDoc() == docNew, "and then shows the new document");
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(100);
    pPage->insertFromLibrary(QStringLiteral("rect"));
    pump(30);
    const int nBeforeLogout = static_cast<int>(pLog->vecDocs.size());
    PermGuard::instance().logout();   // 20261019 ZJH 换成操作员（没有改界面权限）：存完关
    pump(250);
    expect(!pPage->isOpen(), "logging out closes the designer");
    expect(pLog->vecDocs.size() == nBeforeLogout + 1 && pLog->vecFinal.last(), "after saving the pending edit", QString::number(pLog->vecDocs.size()));
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "the operator is back in production");
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 评审修正用的文档：view1（操作员）= 标签「一号线」+ 图像显示 S1 + 按钮 + 灯 + 判定块（放左下：调机态网格把它放右上）；
// view2（工程师、管理员）= 同号的标签「二号线」+ 同号的图像显示 S1
UiDoc instanceDoc() {
    UiDoc doc;
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("操作员画面");
    QVariantMap mapL1 = uiDefaultProps(QStringLiteral("label"));
    mapL1.insert(QStringLiteral("text"), QStringLiteral("一号线"));
    QVariantMap mapImg = uiDefaultProps(QStringLiteral("view"));
    mapImg.insert(QStringLiteral("station"), QStringLiteral("S1"));
    QVariantMap mapBtn = uiDefaultProps(QStringLiteral("button"));
    mapBtn.insert(QStringLiteral("action"), QStringLiteral("ackAlarms"));
    QVariantMap mapInd = uiDefaultProps(QStringLiteral("indicator"));
    mapInd.insert(QStringLiteral("station"), QStringLiteral("S1"));
    v1.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 300, 60), mapL1}
                  << UiWidget{QStringLiteral("view#1"), QStringLiteral("view"), QRect(0, 100, 400, 300), mapImg}
                  << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(500, 0, 200, 80), mapBtn}
                  << UiWidget{QStringLiteral("indicator#1"), QStringLiteral("indicator"), QRect(500, 100, 200, 200), mapInd}
                  << UiWidget{QStringLiteral("verdict"), QStringLiteral("verdict"), QRect(0, 600, 300, 200), {}};
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("工程师画面");
    QVariantMap mapL2 = mapL1;
    mapL2.insert(QStringLiteral("text"), QStringLiteral("二号线"));
    v2.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 300, 60), mapL2}
                  << UiWidget{QStringLiteral("view#1"), QStringLiteral("view"), QRect(0, 100, 400, 300), mapImg};
    doc.vecViews = {v1, v2};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view2"), QStringLiteral("view2")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 中央区上此刻看得见的某类部件
template <class W>
QList<W*> visibleOn(RunWindow* pWin) {
    QList<W*> lst;
    for (W* p : pWin->findChildren<W*>()) {
        if (p->parentWidget() == pWin->panelHost() && p->isVisible()) lst << p;
    }
    return lst;   // 20261019 ZJH 返回看得见的
}

// 20261019 ZJH 给工位喂一件（件号 nPartNo，走节流器交来的同一条路）
void feedPart(RunWindow* pWin, const char* szStation, quint64 nPartNo) {
    RecordView rv;
    rv.strStation = QString::fromLatin1(szStation);
    rv.bHasFrame = true;
    auto pFrame = std::make_shared<quartz::abi::Frame>();
    pFrame->nTsUs = static_cast<qint64>(nPartNo) * 1000;
    pFrame->nPartNo = nPartNo;
    pFrame->hoImage.GenImageConst("byte", 64, 48);
    rv.pFrame = pFrame;
    pWin->onFlushed(rv.strStation, rv, StationCounters());
}

// 20261019 ZJH 场景 runplace2（评审修正）
int scenarioRunPlace2() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    // 20261019 ZJH 评审 A-5：种类表的最小尺寸不小于部件自己钉死的下限（否则 setGeometry 被撑开、压到邻居）
    for (const UiKindSpec& k : uiKinds()) {
        QWidget* w = nullptr;           // 20261019 ZJH 这一种的运行时部件
        std::unique_ptr<QWidget> pOwn;  // 20261019 ZJH 现建的实例
        if (k.bSingleton) {
            w = pWin->panelWidgetOf(k.strKind);
            if (!w) continue;   // 20261019 ZJH 台架里没建的内建面板（只在别的方案类型里有）：跳过
        } else {
            if (k.strKind == QLatin1String("numeric")) pOwn.reset(new NumericPanel());
            else if (k.strKind == QLatin1String("indicator")) pOwn.reset(new IndicatorPanel());
            else if (k.strKind == QLatin1String("button")) pOwn.reset(new ButtonPanel());
            else if (k.strKind == QLatin1String("view")) pOwn.reset(new StationTile(QStringLiteral("S1")));
            else if (k.strKind == QLatin1String("label")) pOwn.reset(new LabelWidget());
            else if (k.strKind == QLatin1String("rect")) pOwn.reset(new RectWidget());
            else if (k.strKind == QLatin1String("runControl")) pOwn.reset(new RunControlWidget());   // 20261019 ZJH Q14b
            else if (k.strKind == QLatin1String("lineState")) pOwn.reset(new LineStateWidget());     // 20261019 ZJH Q14b
            else if (k.strKind == QLatin1String("takeOver")) pOwn.reset(new TakeOverWidget());       // 20261019 ZJH Q14b
            else if (k.strKind == QLatin1String("paramSpin")) pOwn.reset(new ParamSpinWidget());     // 20261019 ZJH Q14c
            else if (k.strKind == QLatin1String("paramCheck")) pOwn.reset(new ParamCheckWidget());   // 20261019 ZJH Q14c
            else if (k.strKind == QLatin1String("paramCombo")) pOwn.reset(new ParamComboWidget());   // 20261019 ZJH Q14c
            else if (k.strKind == QLatin1String("dialogButton")) pOwn.reset(new DialogButtonWidget());   // 20261019 ZJH Q14d
            else if (k.strKind == QLatin1String("tabView")) pOwn.reset(new TabViewWidget());   // 20261019 ZJH Q14d
            else if (k.strKind == QLatin1String("languageSelect")) pOwn.reset(new LanguageSelectWidget());   // 20261019 ZJH Q14g
            else if (k.strKind == QLatin1String("table")) pOwn.reset(new TableWidget());   // 20261019 ZJH Q14e
            else if (k.strKind == QLatin1String("functionPlot")) pOwn.reset(new FunctionPlotWidget());   // 20261019 ZJH Q14e
            else if (k.strKind == QLatin1String("pictureBox")) pOwn.reset(new PictureBoxWidget());   // 20261019 ZJH Q14e
            else if (k.strKind == QLatin1String("paramSlider")) pOwn.reset(new ParamSliderWidget());   // 20261019 ZJH Q14f
            else if (k.strKind == QLatin1String("paramRadio")) pOwn.reset(new ParamRadioWidget());   // 20261019 ZJH Q14f
            else if (k.strKind == QLatin1String("paramText")) pOwn.reset(new ParamTextWidget());   // 20261019 ZJH Q14f
            w = pOwn.get();
        }
        const std::string strWhat = "kind minimum covers the widget's own minimum: " + k.strKind.toStdString();
        expect(w && w->minimumSize().width() <= k.szMin.width() && w->minimumSize().height() <= k.szMin.height(), strWhat.c_str(),
               w ? QStringLiteral("%1 x %2 > %3 x %4").arg(w->minimumSize().width()).arg(w->minimumSize().height()).arg(k.szMin.width()).arg(k.szMin.height())
                 : QStringLiteral("no widget"));
    }
    // 20261019 ZJH 评审 B-23：标签 / 矩形按属性画（取像素核填充、边框、背景）
    {
        RectWidget rect;
        QVariantMap mapRect = uiDefaultProps(QStringLiteral("rect"));
        mapRect.insert(QStringLiteral("fill"), QStringLiteral("#ff0000"));
        mapRect.insert(QStringLiteral("border"), QStringLiteral("#00ff00"));
        mapRect.insert(QStringLiteral("borderPx"), 4);
        mapRect.insert(QStringLiteral("radiusPx"), 0);
        rect.configure(mapRect);
        rect.resize(100, 60);
        const QImage img = rect.grab().toImage();
        expect(img.pixelColor(50, 30) == QColor(QStringLiteral("#ff0000")) && img.pixelColor(1, 30) == QColor(QStringLiteral("#00ff00")),
               "the rectangle paints its fill and border colours", img.pixelColor(50, 30).name() + QLatin1Char(' ') + img.pixelColor(1, 30).name());
        LabelWidget lbl;
        QVariantMap mapLbl = uiDefaultProps(QStringLiteral("label"));
        mapLbl.insert(QStringLiteral("text"), QString());
        mapLbl.insert(QStringLiteral("background"), QStringLiteral("#0000ff"));
        lbl.configure(mapLbl);
        lbl.resize(100, 40);
        const QImage imgL = lbl.grab().toImage();
        expect(imgL.pixelColor(5, 5) == QColor(QStringLiteral("#0000ff")), "the label paints its background colour", imgL.pixelColor(5, 5).name());
    }
    // 20261019 ZJH 评审 B-6：没被人改过的出厂随方案类型换（检测方案收到装配出厂 → 检测出厂）
    pWin->setUiDoc(UiDoc::factoryDoc(true));
    pump(50);
    // 20261104 ZJH 调机界面重排 P4 评审修复第 1 条：装配出厂两代共用，看文档的出厂代号——本版的出厂文档回检测方案换成没有左栏的新出厂
    expect(pWin->uiDoc() == UiDoc::factoryDoc(false), "an untouched assembly factory document of this version follows the inspection solution (to the new factory without the rail)");
    // 20261104 ZJH 老文件（11-04 之前存的，带左栏那一代）里的装配出厂：回检测方案换成带左栏的检测出厂（存过的布局左栏照旧）
    UiDoc docAsmOld = UiDoc::factoryDoc(true);
    docAsmOld.nFactoryGen = kUiFactoryGenRail;
    pWin->setUiDoc(docAsmOld);
    pump(50);
    UiDoc docRailInsp = UiDoc::factoryDoc(false);   // 20261104 ZJH 视图编号、名字、运行视图同出厂
    docRailInsp.nFactoryGen = kUiFactoryGenRail;    // 20261104 ZJH 适配不改代号
    for (UiView& v : docRailInsp.vecViews) v.vecWidgets = uiViewFromLegacy(ScreenLayout::railFactoryLayout(), v.strId, v.strName).vecWidgets;   // 20261104 ZJH 控件换成带左栏的检测出厂
    expect(pWin->uiDoc() == docRailInsp, "an untouched assembly factory view of an old file follows the inspection solution (to the inspection factory of its generation, with the rail)");
    // 20261019 ZJH 评审 B-12：生产态调 openUiDesigner 不开（工程师也不开——操作员先被权限那道闸挡掉，照不出态那道闸；变异 R11）
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 工程师：view2
    pump(150);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(50);
    expect(!pWin->uiDesigner() || !pWin->uiDesigner()->isOpen(), "openUiDesigner does nothing in production, even for an engineer");
    pWin->setUiDoc(instanceDoc());
    pump(200);
    // 20261019 ZJH 评审 B-2：两个视图里同号的 label#1 是两个部件，各显示各的
    QList<LabelWidget*> lstLbl = visibleOn<LabelWidget>(pWin);
    expect(lstLbl.size() == 1 && lstLbl.first()->text() == QStringLiteral("二号线"), "the engineer sees view2's label#1",
           lstLbl.isEmpty() ? QString() : lstLbl.first()->text());
    QPointer<LabelWidget> pLbl2 = lstLbl.isEmpty() ? nullptr : lstLbl.first();
    QList<StationTile*> lstTile = visibleOn<StationTile>(pWin);
    expect(lstTile.size() == 1 && lstTile.first()->station() == QStringLiteral("S1"), "view2's image display is bound to S1");
    QPointer<StationTile> pTile2 = lstTile.isEmpty() ? nullptr : lstTile.first();
    feedPart(pWin, "S1", 7);
    pump(100);
    expect(pTile2 && pTile2->partNoText() == QStringLiteral("7"), "the visible image display is fed", pTile2 ? pTile2->partNoText() : QString());
    PermGuard::instance().logout();   // 20261019 ZJH 操作员：view1
    pump(200);
    lstLbl = visibleOn<LabelWidget>(pWin);
    expect(lstLbl.size() == 1 && lstLbl.first()->text() == QStringLiteral("一号线") && lstLbl.first() != pLbl2.data(), "the operator sees view1's own label#1, a different widget",
           lstLbl.isEmpty() ? QString() : lstLbl.first()->text());
    {
        auto* pVerdictZ = pWin->findChild<VerdictBlock*>();   // 20261019 ZJH view1 里判定块排在最后：要在实例上面（它是开机就建的，不 raise 就在最下面；变异 R01）
        expect(pVerdictZ && !lstLbl.isEmpty() && stackIndex(pHost, pVerdictZ) > stackIndex(pHost, lstLbl.first()), "a built-in later in the list is raised above earlier instances");
    }
    lstTile = visibleOn<StationTile>(pWin);
    QPointer<StationTile> pTile1 = lstTile.isEmpty() ? nullptr : lstTile.first();
    expect(pTile1 && pTile1 != pTile2.data(), "view1 has its own image display");
    expect(pTile1 && pTile1->partNoText() == QStringLiteral("7"), "a newly shown image display gets the latest part (A-M12)", pTile1 ? pTile1->partNoText() : QString());
    feedPart(pWin, "S1", 8);
    pump(100);
    expect(pTile1 && pTile1->partNoText() == QStringLiteral("8"), "the visible one follows", pTile1 ? pTile1->partNoText() : QString());
    expect(pTile2 && pTile2->partNoText() == QStringLiteral("7"), "the hidden one in view2 is not fed (A-M12)", pTile2 ? pTile2->partNoText() : QString());
    // 20261019 ZJH 评审 B-13：按钮、灯、图像显示的实例都以中央区为父
    const QList<ButtonPanel*> lstBtn = visibleOn<ButtonPanel>(pWin);
    const QList<IndicatorPanel*> lstInd = visibleOn<IndicatorPanel>(pWin);
    expect(lstBtn.size() == 1 && lstInd.size() == 1 && pTile1 && pTile1->parentWidget() == pHost, "button, indicator and image display instances live on the panel host");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261019 ZJH 换回 view2：补喂最近一件
    pump(200);
    expect(pTile2 && pTile2->partNoText() == QStringLiteral("8"), "switching back feeds the latest part to the shown image display", pTile2 ? pTile2->partNoText() : QString());
    // 20261019 ZJH 评审 A-M11：方案重铺（BV 导入等走 reloadStations）之后实例一律重建，新的那个也补喂最近一件
    pWin->reloadStations();
    pump(200);
    expect(!pTile2, "reloading the stations rebuilds the instances");
    lstTile = visibleOn<StationTile>(pWin);
    expect(lstTile.size() == 1, "and shows a fresh image display", QString::number(lstTile.size()));
    feedPart(pWin, "S1", 9);   // 20261019 ZJH 重铺清了各工位最近一件（旧方案的）：新实例接下一件
    pump(100);
    expect(lstTile.size() == 1 && lstTile.first()->partNoText() == QStringLiteral("9"), "the fresh image display is fed the next part",
           lstTile.isEmpty() ? QString() : lstTile.first()->partNoText());
    // 20261019 ZJH 评审 B-10：调机态里自由摆放放手——改窗口尺寸，判定块照调机网格摆（右上），不被拉回生产态的左下
    PermGuard::instance().logout();
    pump(150);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pWin->setUiDoc([] { UiDoc d = instanceDoc(); d.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")}; return d; }());   // 20261019 ZJH 工程师也看 view1（判定块在里面）
    pump(150);
    auto* pVerdict = pWin->findChild<VerdictBlock*>();
    expect(pVerdict && pVerdict->isVisible() && pVerdict->geometry().x() < pHost->width() / 2, "production places the verdict bottom-left");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(200);
    pWin->resize(1500, 850);
    pump(250);
    expect(pVerdict && pVerdict->geometry().x() > pHost->width() / 2, "in setup a resize leaves the verdict where the setup grid puts it",
           pVerdict ? rectText(pVerdict->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()) : QString());
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 工具条上按字找按钮
QToolButton* toolButton(QWidget* pRoot, const QString& strText) {
    for (QToolButton* p : pRoot->findChildren<QToolButton*>()) if (p->text() == strText) return p;
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 往部件里打字（真按键，带字）
void typeText(QWidget* w, const QString& strText) {
    for (const QChar c : strText) {
        int nKey = Qt::Key_unknown;   // 20261019 ZJH 数字 / 字母给真键码（数值框按键码认），别的字只带文字
        if (c.unicode() >= '0' && c.unicode() <= '9') nKey = Qt::Key_0 + (c.unicode() - '0');
        else if (c.unicode() < 128 && c.isLetter()) nKey = Qt::Key_A + (c.toUpper().unicode() - 'A');
        QKeyEvent ev(QEvent::KeyPress, nKey, Qt::NoModifier, QString(c));
        QApplication::sendEvent(w, &ev);
    }
}

// 20261019 ZJH 在工作区某个设计点按一下（左 / 右键，可带 Ctrl）
void clickAt(UiDesignCanvas* pCanvas, const QPoint& ptDesign, Qt::MouseButton eBtn = Qt::LeftButton, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    const QPoint pt = pCanvas->toScreen(QRect(ptDesign, QSize(1, 1))).topLeft();
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), pCanvas->mapToGlobal(QPointF(pt)), eBtn, eBtn, eMods);
    QApplication::sendEvent(pCanvas, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pt), pCanvas->mapToGlobal(QPointF(pt)), eBtn, Qt::NoButton, eMods);
    QApplication::sendEvent(pCanvas, &release);
}

// 20261019 ZJH 场景 designer3（评审修正）
int scenarioDesigner3(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    showMainView(pWin);   // 20261110 ZJH R1：这个场景改的是主视图（打开落在工程师的运行视图 view2，先切回第 0 个）
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return 1;
    UiDesignCanvas* pCanvas = pPage->canvas();
    UiPropertyPanel* pProps = pPage->properties();
    QTabBar* pTabs = pPage->viewTabs();
    pWin->activateWindow();   // 20261019 ZJH 下面几条要真焦点（offscreen 下激活窗口才有 focusWidget）
    pump(100);

    // ---- 评审 A-M2 / B-22：主视图页签没有关闭叉、别的有；重建几次不漏藏着的叉
    const auto eSide = static_cast<QTabBar::ButtonPosition>(pTabs->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, pTabs));
    expect(pTabs->tabButton(0, eSide) == nullptr && pTabs->tabButton(1, eSide) != nullptr, "the main view tab has no close button, the others do");
    for (int i = 0; i < 3; ++i) {   // 20261019 ZJH 每次增删都整排重建页签
        pPage->addView();
        pump(30);
        pPage->undo();
        pump(30);
    }
    pump(100);   // 20261019 ZJH deleteLater 落地
    int nCloseBtns = 0;   // 20261019 ZJH 关闭叉（滚动箭头是 QToolButton，不算）
    for (QAbstractButton* b : pTabs->findChildren<QAbstractButton*>(Qt::FindDirectChildrenOnly)) if (!qobject_cast<QToolButton*>(b)) ++nCloseBtns;
    expect(nCloseBtns == pTabs->count() - 1, "tab rebuilds do not leak hidden close buttons", QStringLiteral("%1 for %2 tabs").arg(nCloseBtns).arg(pTabs->count()));

    // ---- 评审 A-S1：改名框里打了字、没回车，直接再双击另一个页签：先交、不闪退；关页时同样先交再存
    pPage->beginRenameView(0);
    pump(30);
    QPointer<QLineEdit> pRen = pPage->renameEditor();
    expect(pRen && QApplication::focusWidget() == pRen.data(), "the rename box has the keyboard focus");
    if (pRen) typeText(pRen, QStringLiteral("甲"));
    pump(20);
    pPage->beginRenameView(1);   // 20261019 ZJH 原来在这里闪退（hide 时同步交名把指针置空，随后对空指针 deleteLater）
    pump(50);
    expect(pPage->doc().vecViews.at(0).strName == QStringLiteral("甲"), "the typed name is committed when another rename starts", pPage->doc().vecViews.at(0).strName);
    expect(!pRen, "the old rename box is gone");
    QPointer<QLineEdit> pRen2 = pPage->renameEditor();
    expect(pRen2 != nullptr, "a new rename box opens on the other tab");
    if (pRen2) {
        pRen2->setFocus();
        pump(20);
        typeText(pRen2, QStringLiteral("乙"));
    }
    pump(20);
    const int nBeforeClose = static_cast<int>(pLog->vecDocs.size());
    pWin->closeUiDesigner();   // 20261019 ZJH 关页：改名框里打了字也先交再存
    pump(50);
    expect(pLog->vecDocs.size() == nBeforeClose + 1 && pLog->vecDocs.last().vecViews.at(1).strName == QStringLiteral("乙"), "closing commits the open rename before the final save",
           QStringLiteral("%1 -> %2 ").arg(nBeforeClose).arg(pLog->vecDocs.size()) + (pLog->vecDocs.isEmpty() ? QString() : pLog->vecDocs.last().vecViews.at(1).strName));
    expect(pWin->uiDoc().vecViews.at(1).strName == QStringLiteral("乙"), "and the run window gets the renamed document", pWin->uiDoc().vecViews.at(1).strName);
    pWin->openUiDesigner(designContext(pWin, pLog));
    showMainView(pWin);   // 20261110 ZJH R1：这个场景改的是主视图（打开落在工程师的运行视图 view2，先切回第 0 个）
    pump(150);
    pWin->activateWindow();
    pump(50);

    // ---- 评审 A-I3：工作区宽里打了 1600 没回车，点另一个页签——值交给原来的视图；换目标之后迟到的交值丢掉
    pPage->session()->clearSelection();
    pProps->rebuildNow();
    auto* pW = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:w")));
    expect(pW != nullptr, "the view width editor exists");
    if (pW) {
        pW->setFocus();
        pump(20);
        expect(QApplication::focusWidget() == pW, "the width editor has the focus");
        sendKey(pW, Qt::Key_A, Qt::ControlModifier);   // 20261019 ZJH 全选
        typeText(pW, QStringLiteral("1600"));
        pump(20);
        expect(pPage->doc().vecViews.at(0).sz.width() == 1200, "typing without Enter does not apply yet");
        pTabs->setCurrentIndex(1);   // 20261019 ZJH 点另一个页签（页签不抢焦点）
        pump(80);
        expect(pPage->doc().vecViews.at(0).sz.width() == 1600 && pPage->doc().vecViews.at(1).sz.width() == 1200, "the pending width goes to the view it was typed for",
               QStringLiteral("%1 / %2").arg(pPage->doc().vecViews.at(0).sz.width()).arg(pPage->doc().vecViews.at(1).sz.width()));
    }
    auto* pW2 = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:w")));
    if (pW2) {   // 20261019 ZJH 第二个视图的宽里打 999 没回车，绕过设计页直接换视图：重建时拆掉的编辑器交出来的值丢掉
        pW2->setFocus();
        pump(20);
        sendKey(pW2, Qt::Key_A, Qt::ControlModifier);
        typeText(pW2, QStringLiteral("999"));
        pPage->session()->setCurrentView(0);
        pProps->syncFromSession();
        pump(80);
        expect(pPage->doc().vecViews.at(0).sz.width() == 1600 && pPage->doc().vecViews.at(1).sz.width() == 1200, "a late commit from a torn-down editor is dropped",
               QStringLiteral("%1 / %2").arg(pPage->doc().vecViews.at(0).sz.width()).arg(pPage->doc().vecViews.at(1).sz.width()));
        pTabs->setCurrentIndex(0);
        pump(50);
    }

    // ---- 评审 A-M9 / B-21：重名被拒——框里换回原名（有焦点也换）；打着字时别处改动不冲掉框里的字
    pPage->session()->clearSelection();
    pProps->rebuildNow();
    auto* pName = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("view:name")));
    const QString strName0 = pPage->doc().vecViews.at(0).strName;
    const QString strName1 = pPage->doc().vecViews.at(1).strName;
    if (pName) {
        pName->setFocus();
        pump(20);
        pName->setText(strName1);   // 20261019 ZJH 与另一个视图重名
        emit pName->editingFinished();
        pump(30);
    }
    expect(pPage->statusText().contains(QStringLiteral("已经有叫")), "a duplicate view name is refused and explained", pPage->statusText());
    expect(pName && pName->text() == strName0, "the refused name is replaced by the current one even while the editor has the focus", pName ? pName->text() : QString());
    if (pName) {
        pName->setFocus();
        pump(20);
        pName->setText(QStringLiteral("打到一半"));
        pPage->setGridShown(!pPage->doc().grid.bShow);   // 20261019 ZJH 别处改了一处：属性面板刷值
        pump(30);
        expect(pName->text() == QStringLiteral("打到一半"), "refreshing values does not overwrite text being typed", pName->text());
        pName->setText(strName0);   // 20261019 ZJH 收拾：改回原名再放焦点（不交）
        pName->clearFocus();
        pump(30);
    }

    // ---- 工作区交互都在一个空视图里做（出厂视图被面板铺满，没有空白处）
    pPage->addView();
    pump(50);
    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261019 ZJH label#1 (0, 0, 160, 40)
    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261019 ZJH label#2 (0, 0) → 挪到 (205, 67)
    pump(30);
    pPage->session()->commitGeometry({{QStringLiteral("label#2"), QRect(205, 67, 160, 40)}});
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    pCanvas->syncFromSession();
    pump(30);

    // ---- 评审 B-5：快捷键覆盖——发之前先 ignore（同 QShortcutMap），方向键 / Del / 编辑快捷键接住，别的键不接
    struct OvCase { int nKey; Qt::KeyboardModifiers eMods; bool bWant; const char* szWhat; };
    const OvCase arrOv[] = {{Qt::Key_Right, Qt::NoModifier, true, "shortcut override: right"}, {Qt::Key_Delete, Qt::NoModifier, true, "shortcut override: delete"},
                            {Qt::Key_Z, Qt::ControlModifier, true, "shortcut override: ctrl+z"}, {Qt::Key_C, Qt::ControlModifier, true, "shortcut override: ctrl+c"},
                            {Qt::Key_F, Qt::NoModifier, false, "shortcut override: f is not taken"}};
    for (const OvCase& c : arrOv) {
        QKeyEvent ov(QEvent::ShortcutOverride, c.nKey, c.eMods);
        ov.ignore();
        QApplication::sendEvent(pCanvas, &ov);
        expect(ov.isAccepted() == c.bWant, c.szWhat);
    }
    int nShortcutHits = 0;   // 20261019 ZJH 窗口上一个「→」快捷键（同「下一帧」）
    auto* pSc = new QShortcut(QKeySequence(Qt::Key_Right), pWin);
    pSc->setContext(Qt::WindowShortcut);
    QObject::connect(pSc, &QShortcut::activated, [&nShortcutHits] { ++nShortcutHits; });
    pCanvas->setFocus();
    pump(30);
    expect(QApplication::focusWidget() == pCanvas, "the canvas has the focus");
    {
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);   // 20261019 ZJH 非自发按键：Qt 先发快捷键覆盖，接住了才当普通按键送
        QApplication::sendEvent(pCanvas, &press);
    }
    pump(30);
    expect(nShortcutHits == 0, "the window shortcut for the right arrow does not fire while the canvas has the focus", QString::number(nShortcutHits));
    expect(designRect(pPage, "label#1") == QRect(1, 0, 160, 40), "the right arrow nudges the selected widget by one pixel", rectText(designRect(pPage, "label#1")));
    delete pSc;
    // ---- 评审 A-2：状态行说选中了谁、在哪
    expect(pPage->statusText().contains(QStringLiteral("选中「标签")) && pPage->statusText().contains(QStringLiteral("X 1")), "the status line describes the selection", pPage->statusText());
    // ---- 评审 A-3：键盘复制之后「粘贴」可点
    QToolButton* pBtnPaste = toolButton(pPage, QStringLiteral("粘贴"));
    expect(pBtnPaste && !pBtnPaste->isEnabled(), "paste is greyed out before anything was copied");
    sendKey(pCanvas, Qt::Key_C, Qt::ControlModifier);
    pump(30);
    expect(pBtnPaste && pBtnPaste->isEnabled(), "copying with Ctrl+C enables paste on the toolbar");

    // ---- 评审 B-20：带 1 px 抖动的点击不挪、不留撤销步
    pPage->session()->commitGeometry({{QStringLiteral("label#1"), QRect(0, 0, 160, 40)}});
    pCanvas->syncFromSession();
    UiGrid gJitter = pPage->session()->doc().grid;   // 20261019 ZJH 关掉吸附（吸网格会把小挪动吃掉，没有拖动阈值也照不出；变异 U05）
    gJitter.bSnap = false;
    pPage->session()->setGrid(gJitter);
    const UiDoc docBeforeClick = pPage->doc();
    const int nChangesBefore = pPage->session()->changeCount();
    {
        const QPoint pt = pCanvas->toScreen(QRect(0, 0, 160, 40)).center();
        QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), pCanvas->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &press);
        const QPoint ptJ = pt + QPoint(3, 0);   // 20261019 ZJH 3 px：比拖动距离小
        QMouseEvent move(QEvent::MouseMove, QPointF(ptJ), pCanvas->mapToGlobal(QPointF(ptJ)), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, QPointF(ptJ), pCanvas->mapToGlobal(QPointF(ptJ)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &release);
    }
    pump(30);
    expect(pPage->doc() == docBeforeClick && pPage->session()->changeCount() == nChangesBefore, "a click with a few pixels of jitter moves nothing (snapping off)");
    gJitter.bSnap = true;   // 20261019 ZJH 吸附打开回来（下面整群拖要吸网格）
    pPage->session()->setGrid(gJitter);
    // ---- Ctrl 点第二个、按住第一个拖：以抓的那个吸网格（不是主控件）
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    clickAt(pCanvas, QPoint(285, 87), Qt::LeftButton, Qt::ControlModifier);   // 20261019 ZJH Ctrl 点 label#2：加进选中（成为主控件）
    pump(20);
    expect(pPage->session()->selection() == QStringList({QStringLiteral("label#1"), QStringLiteral("label#2")}), "ctrl-click adds to the selection",
           pPage->session()->selection().join(QLatin1Char(',')));
    {
        const double dS = pCanvas->scale();
        const QPoint ptA = pCanvas->toScreen(QRect(0, 0, 160, 40)).center();
        mouseDrag(pCanvas, ptA, ptA + QPoint(qRound(57 * dS), qRound(33 * dS)));
    }
    pump(30);
    expect(designRect(pPage, "label#1").topLeft() == QPoint(60, 30), "a group drag snaps the widget under the mouse, not the primary", rectText(designRect(pPage, "label#1")));
    expect(designRect(pPage, "label#2").topLeft() == QPoint(265, 97), "the other one keeps its offset", rectText(designRect(pPage, "label#2")));
    // ---- Ctrl 拉框：加进已有的选中
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    mouseDrag(pCanvas, pCanvas->toScreen(QRect(800, 500, 1, 1)).topLeft(), pCanvas->toScreen(QRect(250, 90, 1, 1)).topLeft(), Qt::ControlModifier);
    pump(30);
    expect(pPage->session()->isSelected(QStringLiteral("label#1")) && pPage->session()->isSelected(QStringLiteral("label#2")), "a ctrl rubber band adds to the selection",
           pPage->session()->selection().join(QLatin1Char(',')));
    // ---- 右键先选中点到的那个
    pPage->session()->selectOnly({QStringLiteral("label#2")});
    clickAt(pCanvas, QPoint(80, 40), Qt::RightButton);
    pump(20);
    expect(pPage->session()->selection() == QStringList{QStringLiteral("label#1")}, "a right click selects the widget under the mouse", pPage->session()->selection().join(QLatin1Char(',')));
    {
        const auto idShown = [pProps](const QString& strId) {   // 20261019 ZJH 属性面板「编号」那一行此刻写的是不是它
            for (QLabel* l : pProps->tree()->findChildren<QLabel*>()) if (l->isVisible() && l->text() == strId) return true;
            return false;
        };
        pump(30);
        expect(idShown(QStringLiteral("label#1")), "the property panel shows the selected id");
        clickAt(pCanvas, QPoint(345, 117));   // 20261019 ZJH 换选同种类的 label#2（变异 U14：结构键不含选中就不重建、编号停在旧的）
        pump(30);
        expect(idShown(QStringLiteral("label#2")) && !idShown(QStringLiteral("label#1")), "selecting another widget of the same kind shows its id");
        clickAt(pCanvas, QPoint(80, 40));   // 20261019 ZJH 选回 label#1（下面拖它的手柄）
        pump(30);
    }
    // ---- 左上手柄往里拖过头：守最小尺寸（标签 16 × 12）
    {
        const QRect rcScr = pCanvas->toScreen(designRect(pPage, "label#1"));
        const double dS = pCanvas->scale();
        mouseDrag(pCanvas, rcScr.topLeft(), rcScr.topLeft() + QPoint(qRound(500 * dS), qRound(500 * dS)));
    }
    pump(30);
    expect(designRect(pPage, "label#1").size() == QSize(16, 12), "dragging the top-left handle past the other side keeps the minimum size", rectText(designRect(pPage, "label#1")));
    pPage->undo();   // 20261019 ZJH 收拾：改回 160 × 40
    pump(30);
    // ---- 从控件库拖进来：落点吸网格
    {
        auto* pMime = new QMimeData;
        pMime->setData(QLatin1String(kUiKindMime), QByteArray("rect"));
        const QPoint ptDrop = pCanvas->toScreen(QRect(433, 217, 1, 1)).topLeft();
        QDragEnterEvent enter(ptDrop, Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &enter);
        // 20261110 ZJH S1：这一条核的是「落点吸网格」。现在贴边优先于网格（这个落点会先贴上旁边控件的边），按住 Alt 关掉贴边、只留网格；贴边另见场景 snapui
        QDragMoveEvent move(ptDrop, Qt::CopyAction, pMime, Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(pCanvas, &move);
        QDropEvent drop(QPointF(ptDrop), Qt::CopyAction, pMime, Qt::LeftButton, Qt::AltModifier);
        QApplication::sendEvent(pCanvas, &drop);
        delete pMime;
    }
    pump(50);
    expect(designRect(pPage, "rect#1").topLeft() == QPoint(430, 220), "dropping a library item inserts it at the snapped drop point", rectText(designRect(pPage, "rect#1")));
    {
        const QPoint ptC = pCanvas->workspaceRect().center();
        const QPoint ptW = pCanvas->rect().center();
        expect(std::abs(ptC.x() - ptW.x()) <= 1 && std::abs(ptC.y() - ptW.y()) <= 1, "the workspace is centred in the canvas",
               QStringLiteral("(%1,%2) vs (%3,%4)").arg(ptC.x()).arg(ptC.y()).arg(ptW.x()).arg(ptW.y()));
    }

    // ---- 评审 A-1：多选时属性面板有一排对齐按钮
    pPage->session()->setWidgetRect(QStringLiteral("label#2"), QRect(265, 97, 100, 40));   // 20261019 ZJH 改窄：左对齐与右对齐才分得开（变异 U16）
    pPage->session()->selectOnly({QStringLiteral("label#2"), QStringLiteral("label#1")});   // 20261019 ZJH 主控件 label#1（x 60）
    pProps->rebuildNow();
    QToolButton* pAlignLeft = pProps->tree()->findChild<QToolButton*>(QStringLiteral("align%1").arg(static_cast<int>(UiAlign::Left)));
    expect(pAlignLeft != nullptr, "multiple selection shows the align buttons");
    if (pAlignLeft) pAlignLeft->click();
    pump(30);
    expect(designRect(pPage, "label#2").x() == designRect(pPage, "label#1").x(), "the left align button aligns to the primary", rectText(designRect(pPage, "label#2")));

    // ---- 评审 B-4：改工作区宽 = 结构变了，重建推迟一拍（不在数值框自己的信号里删它）
    pPage->session()->clearSelection();
    pProps->rebuildNow();
    QPointer<QSpinBox> pVw = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:w")));
    expect(!pVw.isNull(), "the view width editor exists in the new view");
    if (pVw) {
        pVw->setValue(1300);
        expect(pVw && pProps->editorFor(QStringLiteral("view:w")) == pVw.data(), "changing the width keeps its editor until the next turn");
        pump(50);
        expect(pProps->editorFor(QStringLiteral("view:w")) != nullptr && pProps->editorFor(QStringLiteral("view:w")) != pVw.data(), "and rebuilds it one turn later");
        expect(pPage->session()->currentView().sz.width() == 1300, "the view width changed", QString::number(pPage->session()->currentView().sz.width()));
    }

    // ---- 评审 B-21：属性编辑器各分支
    pProps->rebuildNow();
    if (QWidget* pBg = pProps->editorFor(QStringLiteral("view:bg"))) {   // 20261019 ZJH 背景色
        if (QLineEdit* pE = pBg->findChild<QLineEdit*>(QStringLiteral("colorEdit"))) {
            pE->setText(QStringLiteral("#112233"));
            emit pE->editingFinished();
        }
    }
    pump(30);
    expect(pPage->session()->currentView().strBg == QStringLiteral("#112233"), "the background colour editor sets the view background", pPage->session()->currentView().strBg);
    if (QWidget* pBg = pProps->editorFor(QStringLiteral("view:bg"))) {   // 20261019 ZJH 写错的背景色：拒并说怎么写
        if (QLineEdit* pE = pBg->findChild<QLineEdit*>(QStringLiteral("colorEdit"))) {
            pE->setText(QStringLiteral("blue"));
            emit pE->editingFinished();
        }
    }
    pump(30);
    expect(pPage->session()->currentView().strBg == QStringLiteral("#112233") && pPage->statusText().contains(QStringLiteral("#rrggbb")), "a wrong background colour is refused with the reason",
           pPage->statusText());
    if (auto* pRun = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("run:operator")))) {   // 20261019 ZJH 操作员的运行视图换成这个视图
        pRun->setCurrentIndex(pRun->findData(pPage->session()->currentView().strId));
    }
    pump(30);
    expect(pPage->doc().runViewId(Role::Operator) == pPage->session()->currentView().strId, "the run view combo sets the operator's run view", pPage->doc().runViewId(Role::Operator));
    pPage->session()->selectOnly({QStringLiteral("rect#1")});
    pProps->rebuildNow();
    if (auto* pH = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("geom:h")))) pH->setValue(150);
    pump(30);
    expect(designRect(pPage, "rect#1").height() == 150 && designRect(pPage, "rect#1").width() == 200, "the height editor changes the height only", rectText(designRect(pPage, "rect#1")));
    if (auto* pZ = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("geom:z")))) pZ->setValue(0);
    pump(30);
    expect(pPage->session()->currentView().indexOf(QStringLiteral("rect#1")) == 0, "the z editor moves it to the bottom");
    QLineEdit* pFillEdit = nullptr;
    if (QWidget* pFill = pProps->editorFor(QStringLiteral("prop:fill"))) pFillEdit = pFill->findChild<QLineEdit*>(QStringLiteral("colorEdit"));
    if (pFillEdit) {
        pFillEdit->setText(QStringLiteral("#445566"));
        emit pFillEdit->editingFinished();
    }
    pump(30);
    const auto fillOf = [pPage] { const UiWidget* w = pPage->session()->currentView().find(QStringLiteral("rect#1")); return w ? w->mapProps.value(QStringLiteral("fill")).toString() : QString(); };
    expect(fillOf() == QStringLiteral("#445566"), "the fill colour editor sets the fill", fillOf());
    if (pFillEdit) {   // 20261019 ZJH 评审 A-4 / A-M9：写错的颜色拒、说怎么写；框里换回原来的颜色（有焦点也换）
        pFillEdit->setFocus();
        pump(20);
        pFillEdit->setText(QStringLiteral("red"));
        emit pFillEdit->editingFinished();
    }
    pump(30);
    expect(fillOf() == QStringLiteral("#445566") && pPage->statusText().contains(QStringLiteral("#rrggbb")), "a wrong fill colour is refused with the reason", pPage->statusText());
    expect(pFillEdit && pFillEdit->text() == QStringLiteral("#445566"), "and the editor shows the colour in force again", pFillEdit ? pFillEdit->text() : QString());
    if (pFillEdit) pFillEdit->clearFocus();
    pPage->session()->selectOnly({QStringLiteral("label#1")});
    pProps->rebuildNow();
    if (auto* pBold = qobject_cast<QCheckBox*>(pProps->editorFor(QStringLiteral("prop:bold")))) pBold->setChecked(!pBold->isChecked());
    pump(30);
    if (auto* pAl = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:align")))) pAl->setCurrentIndex(pAl->findData(QStringLiteral("right")));
    pump(30);
    {
        const UiWidget* w = pPage->session()->currentView().find(QStringLiteral("label#1"));
        expect(w && w->mapProps.value(QStringLiteral("bold")).toBool() && w->mapProps.value(QStringLiteral("align")).toString() == QStringLiteral("right"),
               "the bold check box and the align combo set the label props");
    }
    pPage->insertFromLibrary(QStringLiteral("indicator"));   // 20261019 ZJH 灯：先绑 S1 的一个结果键，再选「整个工位的判定」
    pump(30);
    pPage->session()->setProp(QStringLiteral("indicator#1"), QStringLiteral("station"), QStringLiteral("S1"));
    pPage->session()->setProp(QStringLiteral("indicator#1"), QStringLiteral("source"), QStringLiteral("找圆.diameter"));
    pProps->rebuildNow();
    if (auto* pSrc = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:source")))) {
        expect(pSrc->count() >= 2 && pSrc->itemData(0).toString().isEmpty(), "the indicator source list starts with the whole-station verdict");
        emit pSrc->activated(0);
    }
    pump(30);
    {
        const UiWidget* w = pPage->session()->currentView().find(QStringLiteral("indicator#1"));
        expect(w && w->mapProps.value(QStringLiteral("source")).toString().isEmpty(), "picking the whole-station verdict clears the source key");
    }

    // ---- 评审 B-22：网格三件改到会话里
    QCheckBox* pChkGrid = nullptr;
    QCheckBox* pChkSnap = nullptr;
    for (QCheckBox* c : pPage->findChildren<QCheckBox*>()) {
        if (c->text() == QStringLiteral("显示网格")) pChkGrid = c;
        if (c->text() == QStringLiteral("吸附网格")) pChkSnap = c;
    }
    QSpinBox* pSpinGrid = nullptr;
    for (QSpinBox* s : pPage->findChildren<QSpinBox*>()) if (s->suffix() == QStringLiteral(" px")) pSpinGrid = s;
    expect(pChkGrid && pChkSnap && pSpinGrid, "grid controls exist");
    if (pChkGrid && pChkSnap && pSpinGrid) {
        const UiGrid g0 = pPage->doc().grid;
        pChkSnap->click();
        pump(20);
        expect(pPage->doc().grid.bSnap == !g0.bSnap && pPage->doc().grid.bShow == g0.bShow, "the snap check box toggles snapping only");
        pChkGrid->click();
        pump(20);
        expect(pPage->doc().grid.bShow == !g0.bShow, "the show check box toggles the grid display");
        pSpinGrid->setValue(20);
        pump(20);
        expect(pPage->doc().grid.nSize == 20, "the grid size spin box sets the size", QString::number(pPage->doc().grid.nSize));
    }
    QToolButton* pBtnUndo = toolButton(pPage, QStringLiteral("撤销"));
    expect(pBtnUndo && pBtnUndo->isEnabled(), "undo is enabled after edits");

    // ---- 评审 A-7：存不到要说、不记成已存；下一次重试成功
    pLog->strFail = QStringLiteral("磁盘满");
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(800);   // 20261019 ZJH 停手 0.5 s 存
    expect(pLog->nFailed >= 1 && pPage->statusText().contains(QStringLiteral("界面布局没存上：磁盘满")), "a failed save is reported on the status line", pPage->statusText());
    expect(pPage->savedChangeCount() != pPage->session()->changeCount(), "and is not counted as saved");
    {
        auto* pFooter = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 评审 A-M13：底栏也说（关页那一次状态行马上看不见）
        expect(pFooter && pFooter->hintText().contains(QStringLiteral("界面布局没存上")), "the footer says so too", pFooter ? pFooter->hintText() : QString());
    }
    pLog->strFail.clear();
    const int nSavedBefore = static_cast<int>(pLog->vecDocs.size());
    pPage->flushSave(false);
    expect(pLog->vecDocs.size() == nSavedBefore + 1 && pPage->savedChangeCount() == pPage->session()->changeCount(), "the next save retries and succeeds");

    // ---- 回生产态之前先交掉没回车的字：交给运行画面的那份要有它（页面藏起来时编辑框才失焦交值，那时文档已经拷走）
    {
        const QString strViewNow = pPage->session()->currentView().strId;   // 20261019 ZJH 这个视图里有 label#1
        pPage->session()->selectOnly({QStringLiteral("label#1")});
        pProps->rebuildNow();
        if (auto* pText = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("prop:text")))) {
            pText->setFocus();
            pump(20);
            pText->setText(QStringLiteral("生产前"));   // 20261019 ZJH 打了没回车
        }
        AppMode::instance().setMode(AppMode::Mode::Run);
        pump(150);
        const UiView* pV = pWin->uiDoc().view(strViewNow);
        const UiWidget* pLblW = pV ? pV->find(QStringLiteral("label#1")) : nullptr;
        expect(pLblW && pLblW->mapProps.value(QStringLiteral("text")).toString() == QStringLiteral("生产前"), "switching to production commits text being typed before handing the document over",
               pLblW ? pLblW->mapProps.value(QStringLiteral("text")).toString() : QString());
        AppMode::instance().setMode(AppMode::Mode::Setup);
        pump(200);
    }
    // ---- 评审 A-I1：右键菜单开着时设计页被关（菜单 exec 期间闲置降权 / 换型），菜单跟着关
    QMenu* pMenu = pCanvas->buildContextMenu(pPage);
    pMenu->popup(pCanvas->mapToGlobal(QPoint(20, 20)));
    pump(50);
    expect(pMenu->isVisible(), "the context menu is open");
    pWin->closeUiDesigner();
    pump(50);
    expect(!pMenu->isVisible(), "closing the designer closes an open context menu");
    pMenu->deleteLater();

    // ---- 评审 B-8：关窗之前把停手还没到 0.5 s 的改动存完
    pWin->openUiDesigner(designContext(pWin, pLog));
    showMainView(pWin);   // 20261110 ZJH R1：这个场景改的是主视图（打开落在工程师的运行视图 view2，先切回第 0 个）
    pump(150);
    pPage->insertFromLibrary(QStringLiteral("rect"));
    pump(30);
    const int nBeforeWinClose = static_cast<int>(pLog->vecDocs.size());
    pWin->close();
    pump(100);
    expect(pLog->vecDocs.size() == nBeforeWinClose + 1 && pLog->vecFinal.last(), "closing the window saves the pending edit as the final save",
           QStringLiteral("%1 -> %2").arg(nBeforeWinClose).arg(pLog->vecDocs.size()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 父进程一侧：起子进程跑一个场景
// 20261026 ZJH 改走共用的两段等待（见 UiChildSupport.h）
int runDesignUiChildProcess(const QString& strScenario, QString* pOut) {
    const int nRc = quartz::test::runUiChildProcess(QStringLiteral("--uidesign-ui-child"), strScenario, pOut);   // 20261026 ZJH 子进程退出码或 kUiChild* 负码
    const QString strDump = qEnvironmentVariable("QUARTZ_UIDESIGN_DUMP");   // 20261019 ZJH 开发查因用：设了目录就把子进程输出整份落盘（不设什么都不做）
    // 20261026 ZJH 子进程起来过才落盘（-100 / -101 时 pOut 没写）；超时 / 崩了也落（崩了的原始退出码在输出末尾 <crash exitCode=…>），末尾记交回的返回码
    if (!strDump.isEmpty() && nRc != quartz::test::kUiChildNoRoot && nRc != quartz::test::kUiChildNoStart) {
        QFile fDump(strDump + QLatin1Char('/') + strScenario + QStringLiteral(".txt"));
        if (fDump.open(QIODevice::WriteOnly)) fDump.write(pOut->toUtf8() + QByteArray("\nexit ") + QByteArray::number(nRc));
    }
    return nRc;   // 20261026 ZJH 子进程退出码或 kUiChild* 负码
}


// ============================================================================
// 20261019 ZJH Q14b 场景 system：产线控制控件（设计 docs/superpowers/specs/2026-10-19-quartz-q14b-line-control-design.md R2–R9）
// ============================================================================

// 20261019 ZJH 假产线（同 TestAsmUi 场景 linectl 的造法）：起停只改「在跑」；单次运行总成功；strBusy 非空 = 有装配动作在跑（优雅停止要等它）
struct SystemLineFake {
    bool    bStarted = false;   // 20261019 ZJH 装配器在跑
    bool    bStartOk = true;    // 20261019 ZJH 起不起得来
    QString strBusy;            // 20261019 ZJH 非空 = 有动作在跑

    qv::LineSteps steps() {
        qv::LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };   // 20261019 ZJH 装配总成功（装之前总是停着的）
        s.fnStart = [this](QString* pErr) {   // 20261019 ZJH 起：可设失败
            if (!bStartOk) {
                if (pErr) *pErr = QStringLiteral("camera X failed");
                return false;
            }
            bStarted = true;
            return true;
        };
        s.fnStop = [this] { bStarted = false; };       // 20261019 ZJH 停
        s.fnRelease = [this] { bStarted = false; };    // 20261019 ZJH 拆
        s.fnStarted = [this] { return bStarted; };     // 20261019 ZJH 在不在跑
        s.fnHasStations = [] { return true; };         // 20261019 ZJH 有工位
        s.fnBusyAction = [this] { return strBusy; };   // 20261019 ZJH 有没有动作在跑
        s.fnQuiesce = [] {};
        s.fnJobStations = [] { return QStringList{QStringLiteral("S1")}; };   // 20261019 ZJH 参与单次运行的工位只有 S1
        s.fnSingleStart = [this](const QStringList&, QString*) { bStarted = true; return true; };   // 20261019 ZJH 单次运行起：总成功
        s.fnSingleStop = [this] { bStarted = false; };   // 20261019 ZJH 单次运行停
        return s;
    }
};

// 20261019 ZJH 在部件上一点合成一次左键单击（按下 + 松开同一点：与用户点它同一条路）
void tapAt(QWidget* w, const QPoint& pt) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(w, &press);
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &release);
}

// 20261019 ZJH 过 nMs 毫秒点掉此刻弹着的模态框里字为 strButton 的按钮（同 TestAsmUi 的做法）
void answerModalLater(const QString& strButton, int nMs = 150) {
    QTimer::singleShot(nMs, [strButton] {
        QWidget* pModal = QApplication::activeModalWidget();   // 20261019 ZJH 此刻的模态框
        if (!pModal) {
            std::printf("info no modal to answer (%s)\n", qPrintable(strButton));
            return;
        }
        for (QAbstractButton* pBtn : pModal->findChildren<QAbstractButton*>()) {
            if (pBtn->text() == strButton) {
                pBtn->click();
                return;
            }
        }
        std::printf("info modal has no button %s\n", qPrintable(strButton));
    });
}

// 20261019 ZJH 过 nMs 毫秒在此刻弹着的菜单里选文字含 strText 的那一项（设为当前项、按回车：QMenu::exec 交回它；同 TestAsmUi 的做法）
void choosePopupLater(const QString& strText, int nMs = 150) {
    QTimer::singleShot(nMs, [strText] {
        auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());   // 20261019 ZJH 此刻的弹出菜单
        if (!pMenu) {
            std::printf("info no popup menu to choose from (%s)\n", qPrintable(strText));
            return;
        }
        for (QAction* pAct : pMenu->actions()) {   // 20261019 ZJH 逐项找
            if (!pAct->text().contains(strText)) continue;
            pMenu->setActiveAction(pAct);   // 20261019 ZJH 当前项
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);   // 20261019 ZJH 回车 = 选它
            QApplication::sendEvent(pMenu, &ev);
            return;
        }
        std::printf("info popup menu has no %s\n", qPrintable(strText));
        pMenu->close();   // 20261019 ZJH 没有这一项：关掉菜单（不卡住场景）
    });
}

// 20261019 ZJH 系统控件的文档：一个视图（三种角色都看它）= 执行控制 / 执行状态 / 接管 + 四颗按钮（启停没标题、启停有标题、金标巡检、确认报警）。
// bCustom：执行控制竖排、不显示单次；执行状态自定义两套字
UiDoc systemDoc(bool bCustom = false) {
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("sys");
    v.strName = QStringLiteral("产线控制");
    QVariantMap mapRun = uiDefaultProps(QStringLiteral("runControl"));
    QVariantMap mapState = uiDefaultProps(QStringLiteral("lineState"));
    if (bCustom) {
        mapRun.insert(QStringLiteral("layout"), QStringLiteral("vertical"));
        mapRun.insert(QStringLiteral("showSingle"), false);
        mapState.insert(QStringLiteral("textRunning"), QStringLiteral("生产中"));
        mapState.insert(QStringLiteral("textStopped"), QStringLiteral("待机"));
    }
    QVariantMap mapToggle = uiDefaultProps(QStringLiteral("button"));   // 20261019 ZJH 缺省动作 = 启停、没标题
    QVariantMap mapToggleLabeled = mapToggle;
    mapToggleLabeled.insert(QStringLiteral("label"), QStringLiteral("开关"));
    QVariantMap mapPatrol = uiDefaultProps(QStringLiteral("button"));
    mapPatrol.insert(QStringLiteral("action"), QStringLiteral("goldenPatrol"));
    QVariantMap mapAck = uiDefaultProps(QStringLiteral("button"));
    mapAck.insert(QStringLiteral("action"), QStringLiteral("ackAlarms"));
    v.vecWidgets << UiWidget{QStringLiteral("runControl#1"), QStringLiteral("runControl"), QRect(0, 0, 360, 160), mapRun}
                  << UiWidget{QStringLiteral("lineState#1"), QStringLiteral("lineState"), QRect(400, 0, 360, 110), mapState}
                  << UiWidget{QStringLiteral("takeOver#1"), QStringLiteral("takeOver"), QRect(800, 0, 160, 80), uiDefaultProps(QStringLiteral("takeOver"))}
                  << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(0, 300, 280, 100), mapToggle}
                  << UiWidget{QStringLiteral("button#2"), QStringLiteral("button"), QRect(300, 300, 280, 100), mapToggleLabeled}
                  << UiWidget{QStringLiteral("button#3"), QStringLiteral("button"), QRect(600, 300, 280, 100), mapPatrol}
                  << UiWidget{QStringLiteral("button#4"), QStringLiteral("button"), QRect(900, 300, 280, 100), mapAck};
    doc.vecViews = {v};
    doc.arrRunViews = {QStringLiteral("sys"), QStringLiteral("sys"), QStringLiteral("sys")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 按动作与有没有标题找按钮（视图里每种只摆一颗）
ButtonPanel* findButton(RunWindow* pWin, const char* szAction, bool bLabeled) {
    for (ButtonPanel* p : pWin->findChildren<ButtonPanel*>()) {
        if (p->actionKey() != QLatin1String(szAction)) continue;   // 20261019 ZJH 动作不对
        const bool bHasLabel = p->text() == QStringLiteral("开关");   // 20261019 ZJH 有标题的那颗写着「开关」
        if (bHasLabel == bLabeled) return p;
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 点按钮里那颗真 QPushButton（与用户点它同一条路；按钮经排队连接进运行画面，点完要转事件循环）
void clickButton(ButtonPanel* p) {
    if (QPushButton* pBtn = p ? p->findChild<QPushButton*>() : nullptr) pBtn->click();
}

// ============================================================================ Q14d 场景 views

// 20261019 ZJH 视图组织的文档：主（运行视图）= 三颗对话框按钮（开阈值、开工程、关闭）+ 选项卡视图（阈值、工程、主）；
// 阈值（操作员只读）= 执行控制 + 启停 + 确认报警 + 关闭 + 开工程；工程（操作员不能访问）= 一个标签
UiDoc viewsDoc() {
    const auto dlgBtn = [](const char* szText, const char* szTarget) {   // 20261019 ZJH 对话框按钮的属性
        QVariantMap m = uiDefaultProps(QStringLiteral("dialogButton"));
        m.insert(QStringLiteral("text"), QString::fromUtf8(szText));
        m.insert(QStringLiteral("target"), QString::fromLatin1(szTarget));
        return m;
    };
    UiDoc doc;
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("主");
    QVariantMap mapTab = uiDefaultProps(QStringLiteral("tabView"));
    mapTab.insert(QStringLiteral("views"), QStringList({QStringLiteral("view2"), QStringLiteral("view3"), QStringLiteral("view1")}));
    v1.vecWidgets << UiWidget{QStringLiteral("dialogButton#1"), QStringLiteral("dialogButton"), QRect(0, 0, 150, 50), dlgBtn("阈值", "view2")}
                  << UiWidget{QStringLiteral("dialogButton#2"), QStringLiteral("dialogButton"), QRect(200, 0, 150, 50), dlgBtn("工程", "view3")}
                  << UiWidget{QStringLiteral("dialogButton#3"), QStringLiteral("dialogButton"), QRect(400, 0, 150, 50), dlgBtn("关闭", "")}
                  << UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(0, 100, 1100, 650), mapTab};
    QVariantMap mapNonModal = dlgBtn("非模态", "view3");   // 20261019 ZJH 评审 B：非模态开工程
    mapNonModal.insert(QStringLiteral("modal"), false);
    v1.vecWidgets << UiWidget{QStringLiteral("dialogButton#4"), QStringLiteral("dialogButton"), QRect(600, 0, 150, 50), mapNonModal};
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("阈值");
    v2.sz = QSize(600, 400);
    v2.arrAccess = {UiAccess::Read, UiAccess::Write, UiAccess::Write};   // 20261019 ZJH 操作员只读
    QVariantMap mapToggle = uiDefaultProps(QStringLiteral("button"));
    QVariantMap mapAck = uiDefaultProps(QStringLiteral("button"));
    mapAck.insert(QStringLiteral("action"), QStringLiteral("ackAlarms"));
    QVariantMap mapNext = uiDefaultProps(QStringLiteral("button"));   // 20261019 ZJH 评审 B：下一帧（只读里灰、读写里可点）
    mapNext.insert(QStringLiteral("action"), QStringLiteral("nextFrame"));
    v2.vecWidgets << UiWidget{QStringLiteral("runControl#1"), QStringLiteral("runControl"), QRect(0, 0, 180, 80), uiDefaultProps(QStringLiteral("runControl"))}
                  << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(0, 100, 200, 80), mapToggle}
                  << UiWidget{QStringLiteral("button#2"), QStringLiteral("button"), QRect(220, 100, 200, 80), mapAck}
                  << UiWidget{QStringLiteral("button#3"), QStringLiteral("button"), QRect(440, 100, 140, 80), mapNext}
                  << UiWidget{QStringLiteral("dialogButton#1"), QStringLiteral("dialogButton"), QRect(0, 220, 150, 50), dlgBtn("关闭", "")}
                  << UiWidget{QStringLiteral("dialogButton#2"), QStringLiteral("dialogButton"), QRect(200, 220, 150, 50), dlgBtn("工程", "view3")};
    UiView v3;
    v3.strId = QStringLiteral("view3");
    v3.strName = QStringLiteral("工程");
    v3.sz = QSize(500, 300);
    v3.arrAccess = {UiAccess::None, UiAccess::Write, UiAccess::Write};   // 20261019 ZJH 操作员不能访问
    QVariantMap mapLbl = uiDefaultProps(QStringLiteral("label"));
    mapLbl.insert(QStringLiteral("text"), QStringLiteral("工程页"));
    v3.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 200, 40), mapLbl};
    QVariantMap mapTab3 = uiDefaultProps(QStringLiteral("tabView"));   // 20261019 ZJH 评审 B：工程里的选项卡（放阈值）——对话框里展开、选项卡页里不展开
    mapTab3.insert(QStringLiteral("views"), QStringList({QStringLiteral("view2")}));
    QVariantMap mapTile = uiDefaultProps(QString::fromLatin1(PanelId::kView));   // 20261019 ZJH 评审 A-I1：图像显示（S1）
    mapTile.insert(QStringLiteral("station"), QStringLiteral("S1"));
    v3.vecWidgets << UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(0, 50, 290, 250), mapTab3}
                  << UiWidget{QStringLiteral("view#1"), QString::fromLatin1(PanelId::kView), QRect(300, 50, 190, 240), mapTile};
    doc.vecViews = {v1, v2, v3};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 按文字找对话框按钮：在某个宿主（主窗口中央区 / 对话框 / 选项卡页）里
DialogButtonWidget* dialogButtonIn(QWidget* pRoot, const char* szText) {
    for (DialogButtonWidget* p : pRoot->findChildren<DialogButtonWidget*>()) {
        if (p->text() == QString::fromUtf8(szText)) return p;
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 开着的对话框（按标题）。20261027 ZJH P2-h6：对话框改成主窗口视图栈里的一层——在栈里就算开着（被上面一层压住时看不见）
ViewLayer* openDialog(const char* szTitle) {
    for (QWidget* w : QApplication::topLevelWidgets()) {
        auto* pRun = qobject_cast<RunWindow*>(w);
        if (!pRun) continue;
        for (ViewLayer* pLayer : pRun->viewLayers()) {
            if (pLayer->title() == QString::fromUtf8(szTitle)) return pLayer;
        }
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 场景 views（Q14d）
int scenarioViews() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pWin->setUiDoc(viewsDoc());
    pump(250);
    quartz::test::WindowDepthProbe probe;   // 20261027 ZJH P2-h6：量窗口层级（视图层开在主窗口里：不比此刻更深）
    const int nDepth0 = probe.maxDepth();   // 20261027 ZJH 此刻露着的窗口数（台架里可能不止主窗口一个）

    // ---- ① 选项卡：页 = 选定的视图里能访问的（不放自己），页签名 = 视图名，启动显示第一页，页里摆着那个视图的控件 ----
    auto* pTab = pHost->findChild<TabViewWidget*>();
    expect(pTab != nullptr, "the tab view is built");
    if (!pTab) return 1;
    expect(pTab->pageIds() == QStringList({QStringLiteral("view2"), QStringLiteral("view3")}), "pages are the selected views except its own", pTab->pageIds().join(QLatin1Char(',')));
    expect(pTab->tabBar()->count() == 2 && pTab->tabBar()->tabText(0) == QStringLiteral("阈值") && pTab->tabBar()->tabText(1) == QStringLiteral("工程"),
           "tab titles are the view names", pTab->tabBar()->tabText(0));
    expect(pTab->currentViewId() == QStringLiteral("view2"), "the first page is shown first");
    QWidget* pPage2 = pTab->pageHost(QStringLiteral("view2"));
    expect(pPage2 && pPage2->findChild<RunControlWidget*>() != nullptr && pPage2->findChild<ButtonPanel*>() != nullptr, "the page holds its view's widgets");
    expect(pTab->setCurrentViewId(QStringLiteral("view3")) && pTab->pageHost(QStringLiteral("view3"))->findChild<LabelWidget*>() != nullptr, "switching pages shows the other view");
    pTab->setCurrentViewId(QStringLiteral("view2"));

    // ---- ② 主画面的对话框按钮：开阈值可点、关闭灰（不在对话框里）----
    DialogButtonWidget* pOpen2 = nullptr;   // 20261019 ZJH 主画面的「阈值」
    DialogButtonWidget* pOpen3 = nullptr;   // 20261019 ZJH 主画面的「工程」
    DialogButtonWidget* pCloseMain = nullptr;   // 20261019 ZJH 主画面的「关闭」
    for (DialogButtonWidget* p : pHost->findChildren<DialogButtonWidget*>()) {   // 20261019 ZJH 只要直接摆在中央区上的（选项卡页里也有同名按钮）
        if (p->parentWidget() != pHost) continue;
        if (p->text() == QStringLiteral("阈值")) pOpen2 = p;
        else if (p->text() == QStringLiteral("工程")) pOpen3 = p;
        else if (p->text() == QStringLiteral("关闭")) pCloseMain = p;
    }
    expect(pOpen2 && pOpen3 && pCloseMain, "the three dialog buttons are on the main screen");
    if (!pOpen2 || !pOpen3 || !pCloseMain) return 1;
    expect(pOpen2->button()->isEnabled() && pOpen2->toolTip() == QStringLiteral("打开「阈值」"), "a dialog button that opens a view is enabled", pOpen2->toolTip());
    expect(!pCloseMain->button()->isEnabled() && pCloseMain->toolTip() == QStringLiteral("这个按钮关闭它所在的对话框：放在主画面里不起作用"),
           "a close button on the main screen is grey and says why", pCloseMain->toolTip());

    // ---- ③ 开对话框：标题 = 视图名、模态、里面是那个视图的控件；再点不开第二个 ----
    const int nRunBefore = static_cast<int>(pWin->findChildren<RunControlWidget*>().size());   // 20261019 ZJH 选项卡页里那一个
    pOpen2->button()->click();
    pump(200);
    ViewLayer* pDlg2 = openDialog("阈值");
    expect(pDlg2 != nullptr, "clicking opens a dialog titled with the view name");
    if (!pDlg2) return 1;
    // 20261027 ZJH P2-h6：不再是顶层窗口——主窗口里的一层，盖住生产画面（面板区藏起），不弹模态
    expect(!pDlg2->isWindow() && pDlg2->isVisible() && !pHost->isVisible() && QApplication::activeModalWidget() == nullptr,
           "the view opens in the main window over the production screen, not as a separate window");
    // 20261027 ZJH 系统设置页盖住视图层：一起藏；收起时视图层原样露回
    pWin->openSystemSettings(0);
    pump(100);
    expect(pWin->settingsPageOpen() && !pDlg2->isVisible(), "system settings cover an open view layer");
    pWin->settingsPage()->btnBack()->click();
    pump(100);
    expect(!pWin->settingsPageOpen() && pDlg2->isVisible() && !pHost->isVisible(), "closing settings shows the view layer again");
    expect(pDlg2->host()->findChild<RunControlWidget*>() != nullptr && pDlg2->host()->findChild<LabelWidget*>() == nullptr, "the dialog holds that view's widgets");
    expect(pWin->findChildren<RunControlWidget*>().size() == nRunBefore + 1, "the dialog has its own instances", QString::number(pWin->findChildren<RunControlWidget*>().size()));
    pOpen2->button()->click();
    pump(150);
    int nDialogs = 0;   // 20261019 ZJH 「阈值」对话框有几个（20261027 ZJH P2-h6：栈里的层）
    for (ViewLayer* pLayer : pWin->viewLayers()) nDialogs += (pLayer->title() == QStringLiteral("阈值")) ? 1 : 0;
    expect(nDialogs == 1, "clicking again does not open a second dialog for the same view", QString::number(nDialogs));
    // ---- ④ 对话框里开对话框（嵌套）；关闭按钮关它所在的那个，嵌套的跟着关；之后喂一件不出事 ----
    DialogButtonWidget* pOpen3InDlg = dialogButtonIn(pDlg2->host(), "工程");
    DialogButtonWidget* pCloseInDlg = dialogButtonIn(pDlg2->host(), "关闭");
    expect(pOpen3InDlg && pCloseInDlg && pCloseInDlg->button()->isEnabled() && pCloseInDlg->toolTip() == QStringLiteral("关闭这个对话框"), "inside a dialog the close button is enabled");
    if (!pOpen3InDlg || !pCloseInDlg) return 1;
    pOpen3InDlg->button()->click();
    pump(200);
    ViewLayer* pDlg3 = openDialog("工程");
    // 20261027 ZJH P2-h6：压在它上面一层（它藏起、新的露出）；全程只有主窗口一个窗口
    expect(pDlg3 && pWin->viewLayers() == QVector<ViewLayer*>({pDlg2, pDlg3}) && pDlg3->isVisible() && !pDlg2->isVisible(), "a dialog opened from a dialog stacks on it");
    expect(probe.maxDepth() <= nDepth0, "nested views never open another window", probe.windowsAtMax().join(QStringLiteral(", ")));
    // 20261028 ZJH 评审 4：栈 [阈值, 工程] 时从「工程」层里点开「阈值」——退到阈值那一层（不叠第二个）
    if (DialogButtonWidget* pOpen2In3 = pDlg3 ? dialogButtonIn(pDlg3->host(), "阈值") : nullptr) {
        pOpen2In3->button()->click();
        pump(200);
        expect(pWin->viewLayers() == QVector<ViewLayer*>({pDlg2}) && pDlg2->isVisible(), "opening a view already below goes back to it",
               QString::number(pWin->viewLayers().size()));
        pOpen3InDlg->button()->click();   // 20261028 ZJH 再压回「工程」（下面的关闭用例照旧）
        pump(200);
        pDlg3 = openDialog("工程");
    }
    pCloseInDlg->button()->click();
    pump(300);
    expect(!openDialog("阈值") && !openDialog("工程"), "closing a dialog closes the dialogs opened from it");
    expect(pWin->findChildren<RunControlWidget*>().size() == nRunBefore, "the dialog's instances are gone", QString::number(pWin->findChildren<RunControlWidget*>().size()));
    feedPart(pWin, "S1", 7);   // 20261019 ZJH 实例表里不能留指向已删部件的键
    pump(50);
    expect(true, "feeding after the dialogs closed does not crash");
    // ---- ⑤ 开着「工程」对话框时换成操作员（不能访问工程）：对话框关掉；页只剩阈值；开工程的按钮灰 ----
    pOpen3->button()->click();
    pump(200);
    expect(openDialog("工程") != nullptr, "the engineering dialog is open for the engineer");
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(300);
    expect(!openDialog("工程"), "switching to a role without access closes the dialog");
    pTab = pHost->findChild<TabViewWidget*>();
    expect(pTab && pTab->pageIds() == QStringList({QStringLiteral("view2")}), "the operator sees only the pages the operator may access", pTab ? pTab->pageIds().join(QLatin1Char(',')) : QString());
    DialogButtonWidget* pOpen3Op = nullptr;   // 20261019 ZJH 主画面的「工程」（同一个实例）
    for (DialogButtonWidget* p : pHost->findChildren<DialogButtonWidget*>()) if (p->parentWidget() == pHost && p->text() == QStringLiteral("工程")) pOpen3Op = p;
    expect(pOpen3Op && !pOpen3Op->button()->isEnabled() && pOpen3Op->toolTip() == QStringLiteral("没有权限打开「工程」"), "a button to an inaccessible view is grey and says why",
           pOpen3Op ? pOpen3Op->toolTip() : QString());
    // ---- ⑥ 只读视图（阈值对操作员只读）：执行控制、启停按钮灰、说只读；确认报警照常 ----
    QWidget* pPageOp = pTab ? pTab->pageHost(QStringLiteral("view2")) : nullptr;
    auto* pRunRo = pPageOp ? pPageOp->findChild<RunControlWidget*>() : nullptr;
    expect(pRunRo && !pRunRo->runEnabled() && !pRunRo->singleEnabled() && pRunRo->tipAt(pRunRo->runRect().center()) == QStringLiteral("这个视图对「操作员」只读"),
           "in a read-only view the run control is grey and says read-only", pRunRo ? pRunRo->tipAt(pRunRo->runRect().center()) : QString());
    ButtonPanel* pToggleRo = nullptr;   // 20261019 ZJH 页里的启停
    ButtonPanel* pAckRo = nullptr;      // 20261019 ZJH 页里的确认报警
    ButtonPanel* pNextRo = nullptr;     // 20261019 ZJH 页里的下一帧
    if (pPageOp) {
        for (ButtonPanel* p : pPageOp->findChildren<ButtonPanel*>()) {
            if (p->actionKey() == QLatin1String("toggleRun")) pToggleRo = p;
            else if (p->actionKey() == QLatin1String("ackAlarms")) pAckRo = p;
            else if (p->actionKey() == QLatin1String("nextFrame")) pNextRo = p;
        }
    }
    expect(pNextRo && !pNextRo->buttonEnabled() && pNextRo->tip() == QStringLiteral("这个视图对「操作员」只读"), "in a read-only view the next-frame button is grey",
           pNextRo ? pNextRo->tip() : QString());
    expect(pToggleRo && !pToggleRo->buttonEnabled() && pToggleRo->tip() == QStringLiteral("这个视图对「操作员」只读"), "in a read-only view the start/stop button is grey",
           pToggleRo ? pToggleRo->tip() : QString());
    expect(pAckRo && pAckRo->buttonEnabled(), "in a read-only view the ack button still works");
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(300);
    pTab = pHost->findChild<TabViewWidget*>();
    pPageOp = pTab ? pTab->pageHost(QStringLiteral("view2")) : nullptr;
    pRunRo = pPageOp ? pPageOp->findChild<RunControlWidget*>() : nullptr;
    expect(pRunRo && pRunRo->tipAt(pRunRo->runRect().center()) != QStringLiteral("这个视图对「工程师」只读"), "back to the engineer the view is writable again",
           pRunRo ? pRunRo->tipAt(pRunRo->runRect().center()) : QString());
    ButtonPanel* pNextRw = nullptr;   // 20261019 ZJH 同一页（换角色不重建实例）里的下一帧：回到读写可点（变异：恢复那一支删掉就一直灰）
    if (pPageOp) {
        for (ButtonPanel* p : pPageOp->findChildren<ButtonPanel*>()) if (p->actionKey() == QLatin1String("nextFrame")) pNextRw = p;
    }
    expect(pNextRw && pNextRw->buttonEnabled(), "back to read/write the next-frame button works again");
    expect(pTab && pTab->pageIds().size() == 2, "and the engineering page is back");

    // ---- ⑨ 评审 A-I1：藏着的页里的图像显示不喂；切到那一页、新开的对话框里的图像显示拿到最近一件 ----
    feedPart(pWin, "S1", 21);
    pump(80);
    QWidget* pPage3 = pTab ? pTab->pageHost(QStringLiteral("view3")) : nullptr;
    auto* pTilePage = pPage3 ? pPage3->findChild<StationTile*>() : nullptr;
    expect(pTilePage && pTilePage->partNoText() != QStringLiteral("21"), "an image display on a hidden page is not fed", pTilePage ? pTilePage->partNoText() : QString());
    if (pTab) pTab->tabBar()->setCurrentIndex(1);   // 20261019 ZJH 用户点第二个页签（发切页）
    pump(80);
    expect(pTilePage && pTilePage->partNoText() == QStringLiteral("21"), "switching to the page feeds its image display the latest part", pTilePage ? pTilePage->partNoText() : QString());
    auto* pNested = pPage3 ? pPage3->findChild<TabViewWidget*>() : nullptr;   // 20261019 ZJH 页里的选项卡视图：不展开
    expect(pNested && pNested->pageIds().isEmpty() && pNested->toolTip() == QStringLiteral("选项卡页里的选项卡视图不展开（只一层）"), "a tab view on a tab page is not expanded",
           pNested ? pNested->toolTip() : QString());
    if (pTab) pTab->tabBar()->setCurrentIndex(0);
    pump(50);
    QWidget* pPageGeo = pTab ? pTab->pageHost(QStringLiteral("view2")) : nullptr;   // 20261019 ZJH 页里控件的几何：设计矩形按视图尺寸映射到页宿主
    auto* pRunGeo = pPageGeo ? pPageGeo->findChild<RunControlWidget*>() : nullptr;
    expect(pRunGeo && pRunGeo->geometry() == uiMapRect(QRect(0, 0, 180, 80), QSize(600, 400), pPageGeo->size()), "widgets on a page are mapped from the view size to the page size",
           pRunGeo ? rectText(pRunGeo->geometry()) : QString());
    pOpen3->button()->click();
    pump(200);
    ViewLayer* pDlgE = openDialog("工程");
    auto* pTileDlg = pDlgE ? pDlgE->host()->findChild<StationTile*>() : nullptr;
    expect(pTileDlg && pTileDlg->partNoText() == QStringLiteral("21"), "an image display in a newly opened dialog gets the latest part", pTileDlg ? pTileDlg->partNoText() : QString());

    // ---- ⑩ 对话框里的选项卡视图展开；页里的「关闭」关这个对话框；之后喂一件不出事 ----
    auto* pTabInDlg = pDlgE ? pDlgE->host()->findChild<TabViewWidget*>() : nullptr;
    expect(pTabInDlg && pTabInDlg->pageIds() == QStringList({QStringLiteral("view2")}), "a tab view inside a dialog shows its pages",
           pTabInDlg ? pTabInDlg->pageIds().join(QLatin1Char(',')) : QString());
    DialogButtonWidget* pCloseInPage = pTabInDlg ? dialogButtonIn(pTabInDlg->pageHost(QStringLiteral("view2")), "关闭") : nullptr;
    expect(pCloseInPage && pCloseInPage->button()->isEnabled(), "a close button on a tab page inside a dialog is enabled");
    if (pCloseInPage) pCloseInPage->button()->click();
    pump(250);
    expect(!openDialog("工程"), "the close button on its page closes that dialog");
    feedPart(pWin, "S1", 22);
    pump(50);
    expect(true, "feeding after that does not crash");

    // ---- ⑪ 非模态：不挡别的窗口 ----
    DialogButtonWidget* pNonModal = dialogButtonIn(pHost, "非模态");
    expect(pNonModal && pNonModal->button()->isEnabled(), "the non-modal button is there");
    if (pNonModal) pNonModal->button()->click();
    pump(200);
    ViewLayer* pDlgN = openDialog("工程");
    // 20261027 ZJH P2-h6：模态 / 非模态不再有区别——都开在主窗口里（裁定 h-12）
    expect(pDlgN && pDlgN->isVisible() && QApplication::activeModalWidget() == nullptr, "modal = false also opens in the main window");
    // 20261028 ZJH 评审 5：层上 Esc = 返回（原来对话框按 Esc 关）——走层上那个快捷键
    if (pDlgN) {
        for (QShortcut* pSc : pDlgN->findChildren<QShortcut*>()) {
            if (pSc->key() == QKeySequence(Qt::Key_Escape)) emit pSc->activated();
        }
    }
    pump(200);
    expect(!openDialog("工程") && pHost->isVisible(), "back closes the layer and shows the production screen again");
    // 20261028 ZJH 评审 2：人点的返回——露出来的那块挡一个双击间隔的鼠标（双击第二下不点穿），之后照常
    expect(pHost->testAttribute(Qt::WA_TransparentForMouseEvents), "right after back the revealed screen ignores the mouse for a double-click interval");
    pump(QApplication::doubleClickInterval() + 150);
    expect(!pHost->testAttribute(Qt::WA_TransparentForMouseEvents), "then it takes the mouse again");

    // ---- ⑫ 评审 A-M2：同一视图关了马上又开——旧窗口里排队的「关闭」不关新开的那个 ----
    pOpen2->button()->click();
    pump(200);
    ViewLayer* pD1 = openDialog("阈值");
    DialogButtonWidget* pOldClose = pD1 ? dialogButtonIn(pD1->host(), "关闭") : nullptr;
    expect(pD1 && pOldClose, "the threshold dialog is open with its close button");
    DialogButtonWidget* pOldOpen3 = pD1 ? dialogButtonIn(pD1->host(), "工程") : nullptr;   // 20261028 ZJH 评审 6：旧层里的「工程」（打开）
    if (pD1 && pOldClose) {
        pD1->backButton()->click();   // 20261019 ZJH 关（层排着删，里面的实例还在表里）
        pOpen2->button()->click();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);   // 20261019 ZJH 只送排队的点击，不处理延迟删除
        ViewLayer* pD2 = openDialog("阈值");
        expect(pD2 && pD2 != pD1, "the same view opens again right after closing");
        pOldClose->button()->click();   // 20261019 ZJH 旧窗口里的「关闭」（排队）
        QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
        expect(pD2 && openDialog("阈值") == pD2, "a queued close click from the old dialog does not close the new one");
        if (pOldOpen3) {   // 20261028 ZJH 评审 6：旧层里排队的「打开」也不做（不压到新层上）
            pOldOpen3->button()->click();
            QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
            expect(!openDialog("工程") && pWin->viewLayers().size() == 1, "a queued open click from the old layer does nothing", QString::number(pWin->viewLayers().size()));
        }
        pump(200);   // 20261019 ZJH 旧窗口真删（按它的前缀摘实例：不能摘到新窗口的）
        DialogButtonWidget* pNewClose = pD2 ? dialogButtonIn(pD2->host(), "关闭") : nullptr;
        if (pNewClose) pNewClose->button()->click();
        pump(200);
        expect(pNewClose && !openDialog("阈值"), "after the old window is gone the new window's close button still works");
    }

    // ---- ⑬ 评审 B-41 / A-M2：进调机态关掉全部对话框；调机态里送到的排队点击不开对话框 ----
    pOpen2->button()->click();
    pump(200);
    expect(openDialog("阈值") != nullptr, "the threshold dialog is open before setup");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(250);
    expect(!openDialog("阈值"), "entering setup closes the dialogs");
    {   // 20261028 ZJH 评审 4：调机态里视图栈藏着、面板区露着
        QWidget* pStack = pWin->findChild<QWidget*>(QStringLiteral("viewStack"));
        expect(pStack && !pStack->isVisible() && pHost->isVisible(), "in setup mode the view stack is hidden and the panel area shows");
    }
    pOpen2->button()->click();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
    expect(!openDialog("阈值"), "a click queued into setup does not open a dialog");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(250);

    // ---- ⑭ 换角色：新角色能访问的对话框留着（只读压灰；「关闭」照常、开无权视图的灰），不能访问的关掉 ----
    pOpen2->button()->click();
    pump(200);
    pOpen3->button()->click();
    pump(200);
    expect(openDialog("阈值") && openDialog("工程"), "two dialogs are open");
    // 20261028 ZJH 评审 4：系统设置页开着时降权退掉了「工程」那层（只剩阈值）——关设置页露出的是阈值那层
    pWin->openSystemSettings(0);
    pump(100);
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(300);
    if (pWin->settingsPageOpen()) pWin->settingsPage()->btnBack()->click();   // 20261028 ZJH 操作员没有系统设置能力：多半已被收起
    pump(150);
    ViewLayer* pKeep = openDialog("阈值");
    expect(pKeep && pKeep->isVisible() && !pHost->isVisible() && !pWin->settingsPageOpen(), "after settings close the remaining layer shows");
    expect(pKeep && !openDialog("工程"), "switching role keeps the dialog the new role may access and closes the other");
    auto* pRunKeep = pKeep ? pKeep->host()->findChild<RunControlWidget*>() : nullptr;
    expect(pRunKeep && pRunKeep->isVisible() && !pRunKeep->runEnabled(), "its widgets stay visible and turn read-only");
    DialogButtonWidget* pCloseKeep = pKeep ? dialogButtonIn(pKeep->host(), "关闭") : nullptr;
    DialogButtonWidget* p3Keep = pKeep ? dialogButtonIn(pKeep->host(), "工程") : nullptr;
    expect(pCloseKeep && pCloseKeep->button()->isEnabled() && p3Keep && !p3Keep->button()->isEnabled(),
           "in a read-only dialog the close button works and the button to an inaccessible view is grey");
    ButtonPanel* pNextKeep = nullptr;   // 20261019 ZJH Q14d 变异 R19：对话框跨换角色一直开着（实例不重建）——下一帧只读灰、回到读写恢复
    if (pKeep) for (ButtonPanel* p : pKeep->host()->findChildren<ButtonPanel*>()) if (p->actionKey() == QLatin1String("nextFrame")) pNextKeep = p;
    expect(pNextKeep && !pNextKeep->buttonEnabled(), "in the read-only dialog the next-frame button is grey");
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(300);
    expect(pNextKeep && pNextKeep->buttonEnabled(), "back to read/write the same next-frame button works again");

    // ---- ⑮ 换文档：开着的对话框全关（之后实例都重建，上面的指针不再用）----
    expect(openDialog("阈值") != nullptr, "the threshold dialog is still open for the engineer");
    pWin->setUiDoc(viewsDoc());
    pump(300);
    expect(!openDialog("阈值"), "replacing the layout closes the dialogs");

    // ---- ⑦ 设计页：访问权限三行（运行视图拒）、运行视图下拉按角色、目标视图下拉、视图清单；预览 ----
    {
        UiEditSession session(viewsDoc());
        auto* pProps = new UiPropertyPanel;   // 20261019 ZJH 顶层属性面板（不释放）
        QString strStatus;   // 20261019 ZJH 状态行最近一句
        QObject::connect(pProps, &UiPropertyPanel::statusMessage, [&strStatus](const QString& s) { strStatus = s; });
        pProps->setCatalog({QStringLiteral("S1"), QStringLiteral("S2")}, {});
        pProps->setSession(&session);
        pProps->show();
        session.clearSelection();
        pProps->syncFromSession();
        pump(80);
        auto* pAccOp = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("access:operator")));
        expect(pAccOp && pAccOp->count() == 3 && pAccOp->currentData().toString() == QStringLiteral("write"), "the main view shows three access rows; operator can write");
        if (pAccOp) {
            pAccOp->setCurrentIndex(pAccOp->findData(QStringLiteral("none")));   // 20261019 ZJH 主视图是操作员的运行视图：拒
            pump(80);
            expect(session.doc().vecViews[0].access(Role::Operator) == UiAccess::Write && strStatus.contains(QStringLiteral("运行视图")),
                   "making the operator's run view inaccessible is refused with a reason", strStatus);
            pAccOp = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("access:operator")));
            expect(pAccOp && pAccOp->currentData().toString() == QStringLiteral("write"), "the refused choice snaps back");
        }
        session.setCurrentView(2);   // 20261019 ZJH 工程
        pProps->syncFromSession();
        pump(80);
        auto* pRunOp = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("run:operator")));
        expect(pRunOp && pRunOp->count() == 2 && pRunOp->findData(QStringLiteral("view3")) < 0, "the operator's run view list leaves out views the operator cannot access",
               pRunOp ? QString::number(pRunOp->count()) : QString());
        session.setCurrentView(1);   // 20261019 ZJH 阈值：对操作员改成不能访问——运行视图下拉跟着少一项（结构键带访问权限）
        pProps->syncFromSession();
        pump(80);
        if (auto* pAcc2 = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("access:operator")))) pAcc2->setCurrentIndex(pAcc2->findData(QStringLiteral("none")));
        pump(80);
        pProps->syncFromSession();
        pump(80);
        pRunOp = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("run:operator")));
        expect(pRunOp && pRunOp->count() == 1, "the run view list is rebuilt when an access changes", pRunOp ? QString::number(pRunOp->count()) : QString());
        session.setViewAccess(Role::Operator, UiAccess::Read);   // 20261019 ZJH 还原（只读）
        session.setCurrentView(0);
        session.selectOnly({QStringLiteral("dialogButton#1")});
        pProps->syncFromSession();
        pump(80);
        auto* pTarget = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:target")));
        expect(pTarget && pTarget->count() == 3 && pTarget->itemData(0).toString().isEmpty() && pTarget->findData(QStringLiteral("view1")) < 0
                   && pTarget->currentData().toString() == QStringLiteral("view2"), "the target list: close + other views, current target selected",
               pTarget ? QString::number(pTarget->count()) : QString());
        session.selectOnly({QStringLiteral("tabView#1")});
        pProps->syncFromSession();
        pump(80);
        QWidget* pViewsEd = pProps->editorFor(QStringLiteral("prop:views"));
        auto* pList = pViewsEd ? pViewsEd->findChild<QListWidget*>(QStringLiteral("viewList")) : nullptr;
        expect(pList && pList->count() == 3 && pList->item(0)->data(Qt::UserRole).toString() == QStringLiteral("view2") && pList->item(0)->checkState() == Qt::Checked,
               "the view list shows the selected views first, checked", pList ? QString::number(pList->count()) : QString());
        if (pList) {
            pList->item(1)->setCheckState(Qt::Unchecked);   // 20261019 ZJH 去勾「工程」
            pump(80);
            const UiWidget* pW = session.currentView().find(QStringLiteral("tabView#1"));
            expect(pW && pW->mapProps.value(QStringLiteral("views")).toStringList() == QStringList({QStringLiteral("view2"), QStringLiteral("view1")}),
                   "unchecking removes it from the selection", pW ? pW->mapProps.value(QStringLiteral("views")).toStringList().join(QLatin1Char(',')) : QString());
            QListWidget* pListBefore = pList;   // 20261019 ZJH 评审 A-M3：列表已经是这个值——设计页同步时不重填（不在它自己的 itemChanged 里删项）
            pProps->syncFromSession();   // 20261019 ZJH 设计页每次改完都同步
            pump(80);
            pViewsEd = pProps->editorFor(QStringLiteral("prop:views"));   // 20261019 ZJH 改完可能重建
            pList = pViewsEd ? pViewsEd->findChild<QListWidget*>(QStringLiteral("viewList")) : nullptr;
            expect(pList == pListBefore && pList && pList->count() == 3 && pList->item(1)->data(Qt::UserRole).toString() == QStringLiteral("view3")
                       && pList->item(1)->checkState() == Qt::Unchecked, "the list is not refilled with the value it already shows (the unchecked row stays put)");
            auto* pUp = pViewsEd ? pViewsEd->findChild<QToolButton*>(QStringLiteral("viewListUp")) : nullptr;
            auto* pDown = pViewsEd ? pViewsEd->findChild<QToolButton*>(QStringLiteral("viewListDown")) : nullptr;
            if (pList && pUp && pDown) {
                pList->setCurrentRow(2);   // 20261019 ZJH 主（第三行，勾着）
                pUp->click();   // 20261019 ZJH 挪过没勾的那一行：勾着的先后没变
                pump(80);
                pUp->click();   // 20261019 ZJH 再挪到最前
                pump(80);
                pW = session.currentView().find(QStringLiteral("tabView#1"));
                expect(pW && pW->mapProps.value(QStringLiteral("views")).toStringList() == QStringList({QStringLiteral("view1"), QStringLiteral("view2")}),
                       "moving up reorders the selection", pW ? pW->mapProps.value(QStringLiteral("views")).toStringList().join(QLatin1Char(',')) : QString());
                pList->setCurrentRow(pList->count() - 1);   // 20261019 ZJH 末行再下移：不动
                pDown->click();
                pump(80);
                pW = session.currentView().find(QStringLiteral("tabView#1"));
                expect(pList->currentRow() == pList->count() - 1 && pW
                           && pW->mapProps.value(QStringLiteral("views")).toStringList() == QStringList({QStringLiteral("view1"), QStringLiteral("view2")}),
                       "moving the last row down does nothing", QString::number(pList->currentRow()));
            }
        }
        auto* pCanvas = new UiDesignCanvas;   // 20261019 ZJH 顶层工作区（不释放）
        pCanvas->resize(1200, 800);
        pCanvas->setSession(&session);
        pCanvas->show();
        pump(200);
        auto* pPrevTab = qobject_cast<TabViewWidget*>(pCanvas->previewOf(QStringLiteral("tabView#1")));
        auto* pPrevBtn = qobject_cast<DialogButtonWidget*>(pCanvas->previewOf(QStringLiteral("dialogButton#1")));
        expect(pPrevTab && pPrevTab->tabBar()->count() == 1 && pPrevTab->tabBar()->tabText(0) == QStringLiteral("阈值"), "the tab preview shows tab names (not its own view)",
               pPrevTab ? QString::number(pPrevTab->tabBar()->count()) : QString());
        expect(pPrevBtn && pPrevBtn->button()->isEnabled() && pPrevBtn->text() == QStringLiteral("阈值"), "the dialog button preview looks clickable");
        // 20261019 ZJH 预览按管理员过滤（T2-d）：阈值对管理员不能访问——页签不显示它
        session.setCurrentView(1);
        session.setViewAccess(Role::Admin, UiAccess::None);
        session.setCurrentView(0);
        pCanvas->syncFromSession();
        pump(80);
        pPrevTab = qobject_cast<TabViewWidget*>(pCanvas->previewOf(QStringLiteral("tabView#1")));
        expect(pPrevTab && pPrevTab->tabBar()->count() == 0, "the tab preview leaves out views the admin cannot access",
               pPrevTab ? QString::number(pPrevTab->tabBar()->count()) : QString());
        // 20261019 ZJH 评审 A-M1 / B-10：删掉目标视图——目标下拉列「找不到」而不是「关闭」；视图清单列「找不到」、去勾即清掉
        session.setProp(QStringLiteral("tabView#1"), QStringLiteral("views"), QStringList({QStringLiteral("view2"), QStringLiteral("view3")}));
        session.selectOnly({QStringLiteral("dialogButton#2")});   // 20261019 ZJH 目标 view3
        pProps->syncFromSession();
        pump(80);
        QString strWhyRm;
        expect(session.removeView(2, &strWhyRm), "the engineering view is removed", strWhyRm);
        pProps->syncFromSession();
        pump(80);
        auto* pTarget2 = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:target")));
        expect(pTarget2 && pTarget2->count() == 3 && pTarget2->currentData().toString() == QStringLiteral("view3")
                   && pTarget2->currentText() == QStringLiteral("（找不到「view3」）"), "a target pointing at a removed view is listed as missing, not as close",
               pTarget2 ? pTarget2->currentText() : QString());
        session.selectOnly({QStringLiteral("tabView#1")});
        pProps->syncFromSession();
        pump(80);
        QWidget* pViewsEd3 = pProps->editorFor(QStringLiteral("prop:views"));
        auto* pList3 = pViewsEd3 ? pViewsEd3->findChild<QListWidget*>(QStringLiteral("viewList")) : nullptr;
        expect(pList3 && pList3->count() == 2 && pList3->item(1)->text() == QStringLiteral("（找不到「view3」）") && pList3->item(1)->checkState() == Qt::Checked,
               "a removed view in the list is shown as missing", pList3 && pList3->count() > 1 ? pList3->item(1)->text() : QString());
        if (pList3 && pList3->count() == 2) {
            pList3->item(1)->setCheckState(Qt::Unchecked);
            pump(80);
            const UiWidget* pW3 = session.currentView().find(QStringLiteral("tabView#1"));
            expect(pW3 && pW3->mapProps.value(QStringLiteral("views")).toStringList() == QStringList({QStringLiteral("view2")}), "unchecking it clears it");
        }
    }
    // ---- ⑧ 对话框尺寸：放得下原样、放不下按同一比例缩到可用区域的 90% ----
    expect(ViewDialog::fitContent(QSize(600, 400), QSize(1920, 1080)) == QSize(600, 400), "a dialog that fits keeps its design size");
    // 20261028 ZJH P2-h6 评审 4：生产画面里的视图层用 ViewLayer::fitInto（放得下原样、放不下同一比例缩、拿不到尺寸原样）
    expect(ViewLayer::fitInto(QSize(600, 400), QSize(1600, 900)) == QSize(600, 400), "a view layer that fits keeps its design size");
    expect(ViewLayer::fitInto(QSize(2000, 500), QSize(1000, 1000)) == QSize(1000, 250), "a view layer too wide is scaled on both sides",
           QStringLiteral("%1 x %2").arg(ViewLayer::fitInto(QSize(2000, 500), QSize(1000, 1000)).width()).arg(ViewLayer::fitInto(QSize(2000, 500), QSize(1000, 1000)).height()));
    expect(ViewLayer::fitInto(QSize(600, 400), QSize(0, 0)) == QSize(600, 400), "no area: the design size");
    expect(ViewDialog::fitContent(QSize(2000, 500), QSize(1000, 1000)) == QSize(900, 225), "only the width too big still scales both sides");
    expect(ViewDialog::fitContent(QSize(600, 400), QSize(0, 0)) == QSize(600, 400), "no available area: the design size");
    // ---- 选项卡换页：原来的当前页还在就留在它上面；页一样不重建（页宿主不换）----
    {
        auto* pTabPages = new TabViewWidget;   // 20261019 ZJH 顶层（不释放）
        pTabPages->setPages({qMakePair(QStringLiteral("a"), QStringLiteral("A")), qMakePair(QStringLiteral("b"), QStringLiteral("B"))});
        pTabPages->setCurrentViewId(QStringLiteral("b"));
        QWidget* pHostB = pTabPages->pageHost(QStringLiteral("b"));
        expect(!pTabPages->setPages({qMakePair(QStringLiteral("a"), QStringLiteral("A")), qMakePair(QStringLiteral("b"), QStringLiteral("B"))})
                   && pTabPages->pageHost(QStringLiteral("b")) == pHostB, "the same pages are not rebuilt");
        expect(pTabPages->setPages({qMakePair(QStringLiteral("c"), QStringLiteral("C")), qMakePair(QStringLiteral("b"), QStringLiteral("B"))})
                   && pTabPages->currentViewId() == QStringLiteral("b"), "new pages keep the current page when it is still there", pTabPages->currentViewId());
    }
    expect(ViewDialog::fitContent(QSize(3000, 2000), QSize(1000, 800)) == QSize(900, 600), "a dialog too big for the screen is scaled down",
           QStringLiteral("%1 x %2").arg(ViewDialog::fitContent(QSize(3000, 2000), QSize(1000, 800)).width()).arg(ViewDialog::fitContent(QSize(3000, 2000), QSize(1000, 800)).height()));
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================ Q14c 场景 expose

// 20261019 ZJH 假算子：计数 count（整数 0–100 ms）、增益 gain（小数 0.5–2、3 位）、开关 flag、模式 mode（选项 1 一 / 2 二）；输出 ok / score
class ExposeUiTool : public quartz::abi::ITool {
public:
    QString typeName() const override { return QStringLiteral("ExpoUi"); }
    QString displayName() const override { return QStringLiteral("开放界面"); }
    QString category() const override { return QStringLiteral("测试"); }
    const QVector<quartz::abi::ParamSpec>& paramSpecs() const override {
        static const QVector<quartz::abi::ParamSpec> s_vec = [] {
            const auto spec = [](const char* szKey, quartz::abi::ParamType eType, const QVariant& def) {   // 20261019 ZJH 造一条规格
                quartz::abi::ParamSpec p;
                p.strKey = QString::fromLatin1(szKey);
                p.strLabel = p.strKey;
                p.type = eType;
                p.varDefault = def;
                return p;
            };
            quartz::abi::ParamSpec count = spec("count", quartz::abi::ParamType::Int, 5);
            count.varMin = 0;
            count.varMax = 100;
            count.strSuffix = QStringLiteral("ms");
            quartz::abi::ParamSpec gain = spec("gain", quartz::abi::ParamType::Double, 1.0);
            gain.varMin = 0.5;
            gain.varMax = 2.0;
            gain.nDecimals = 3;
            quartz::abi::ParamSpec mode = spec("mode", quartz::abi::ParamType::Enum, 1);
            mode.lstEnumText = {QStringLiteral("一"), QStringLiteral("二")};
            mode.lstEnumValue = {QVariant(1), QVariant(2)};
            return QVector<quartz::abi::ParamSpec>{count, gain, spec("flag", quartz::abi::ParamType::Bool, false), mode,
                                                   spec("name", quartz::abi::ParamType::Text, QStringLiteral("abc")),   // 20261019 ZJH Q14f：文字参数（文本框）
                                                   spec("ratio", quartz::abi::ParamType::Double, 0.5)};   // 20261019 ZJH Q14f 评审 B-G10：没写范围的小数（滑动条灰）
        }();
        return s_vec;
    }
    QVector<quartz::abi::FieldDesc> outputFields() const override {
        quartz::abi::FieldDesc ok;
        ok.strName = QStringLiteral("ok");
        ok.nType = QMetaType::Bool;
        quartz::abi::FieldDesc score;
        score.strName = QStringLiteral("score");
        score.nType = QMetaType::Double;
        quartz::abi::FieldDesc text;   // 20261019 ZJH 评审 B-G10：文字结果（灯连不了）
        text.strName = QStringLiteral("text");
        text.nType = QMetaType::QString;
        quartz::abi::FieldDesc dists;   // 20261019 ZJH Q14e：一串小数（表格多值铺开、函数图「本件的多个值」）
        dists.strName = QStringLiteral("dists");
        dists.nType = QMetaType::QVariantList;
        dists.nElemType = QMetaType::Double;
        return {ok, score, text, dists};
    }
    bool applyParams(const quartz::abi::ParamSet&, QString*) override { return true; }
    quartz::abi::ToolStatus run(quartz::abi::ToolContext&) override { return quartz::abi::ToolStatus::Ok; }
    void save(QJsonObject&) const override {}
    void load(const QJsonObject&) override {}
};

// 20261019 ZJH 一项开放
qv::ExposeItem exposeItem(qv::ExposeKind eKind, const char* szRef, const QString& strName, qv::ExposeType eType, int nSlot) {
    qv::ExposeItem it;
    it.eKind = eKind;
    it.strRef = QString::fromLatin1(szRef);
    it.strName = strName;
    it.eType = eType;
    it.nSlot = nSlot;
    return it;
}

// 20261019 ZJH 一轮结果里的一项
qv::ExposedValue exposedValue(const char* szRef, const QString& strName, qv::ExposeType eType, const QVariant& value, quint8 nFlags) {
    qv::ExposedValue v;
    v.strName = strName;
    v.strNode = QStringLiteral("测");
    v.strRef = QString::fromLatin1(szRef);
    v.eType = eType;
    v.value = value;
    v.nFlags = nFlags;
    return v;
}

// 20261019 ZJH 开放项控件的文档：一个视图（三种角色都看它）
UiDoc exposeDoc() {
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("exp");
    v.strName = QStringLiteral("开放项");
    const auto props = [](const char* szKind, const QString& strExpose, const QVariantMap& mapMore = QVariantMap()) {   // 20261019 ZJH 缺省属性 + 开放项 + 其它
        QVariantMap m = uiDefaultProps(QLatin1String(szKind));
        m.insert(QStringLiteral("expose"), strExpose);
        for (auto it = mapMore.constBegin(); it != mapMore.constEnd(); ++it) m.insert(it.key(), it.value());
        return m;
    };
    v.vecWidgets << UiWidget{QStringLiteral("spin#1"), QStringLiteral("paramSpin"), QRect(0, 0, 300, 60), props("paramSpin", QStringLiteral("计数"))}
                  << UiWidget{QStringLiteral("spin#2"), QStringLiteral("paramSpin"), QRect(320, 0, 300, 60), props("paramSpin", QStringLiteral("增益"), {{QStringLiteral("decimals"), 2}})}
                  << UiWidget{QStringLiteral("spin#3"), QStringLiteral("paramSpin"), QRect(640, 0, 300, 60), props("paramSpin", QStringLiteral("没这个"))}
                  << UiWidget{QStringLiteral("check#1"), QStringLiteral("paramCheck"), QRect(0, 100, 300, 50), props("paramCheck", QStringLiteral("开关"))}
                  << UiWidget{QStringLiteral("combo#1"), QStringLiteral("paramCombo"), QRect(320, 100, 300, 60), props("paramCombo", QStringLiteral("模式"))}
                  << UiWidget{QStringLiteral("combo#2"), QStringLiteral("paramCombo"), QRect(640, 100, 300, 60),
                              props("paramCombo", QStringLiteral("计数"), {{QStringLiteral("items"), QStringLiteral("10=慢;50=中")}})}
                  << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 200, 300, 50), props("label", QStringLiteral("计数"))}
                  << UiWidget{QStringLiteral("label#2"), QStringLiteral("label"), QRect(320, 200, 300, 50), props("label", QStringLiteral("分数"), {{QStringLiteral("decimals"), 2}})}
                  << UiWidget{QStringLiteral("ind#1"), QStringLiteral("indicator"), QRect(640, 200, 200, 200), props("indicator", QStringLiteral("合格"))}
                  << UiWidget{QStringLiteral("ind#2"), QStringLiteral("indicator"), QRect(900, 200, 200, 200), props("indicator", QStringLiteral("增益"))}
                  << UiWidget{QStringLiteral("ind#3"), QStringLiteral("indicator"), QRect(900, 450, 200, 200), props("indicator", QStringLiteral("说明"))};   // 20261019 ZJH 评审 B-G10：灯连文字
    doc.vecViews = {v};
    doc.arrRunViews = {QStringLiteral("exp"), QStringLiteral("exp"), QStringLiteral("exp")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 按种类与开放项名找控件（每种每个名字只摆一个）
template <class W>
W* exposeWidget(RunWindow* pWin, const char* szName) {
    for (W* p : pWin->findChildren<W*>()) {
        if (p->exposeName() == QString::fromUtf8(szName)) return p;
    }
    return nullptr;   // 20261019 ZJH 没有
}

// 20261019 ZJH 给 S1 喂一件只带开放结果的记录（走节流器交来的同一条路）
void feedExposed(RunWindow* pWin, const QVector<qv::ExposedValue>& vec) {
    RecordView rv;
    rv.strStation = QStringLiteral("S1");
    rv.bHasFrame = true;
    rv.bOk = true;
    rv.vecExposed = vec;
    pWin->onFlushed(rv.strStation, rv, StationCounters());
}

// 20261019 ZJH 收审计行的内存日志槽（日志已在子进程入口起好，再挂一个）
struct ExposeMemSink : quartz::foundation::ILogSink {
    void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
    int count(const QString& strWhat) {   // 20261019 ZJH 带 strWhat 的审计行数（先等写线程写完）
        quartz::foundation::Logger::instance().flush();
        QMutexLocker l(&mutex);
        int n = 0;
        for (const QString& line : lines) n += (line.contains(QStringLiteral("audit")) && line.contains(strWhat)) ? 1 : 0;
        return n;
    }
    QMutex mutex;        // 20261019 ZJH 护 lines
    QStringList lines;   // 20261019 ZJH 收到的行
};

// ============================================================================ Q14f 场景 interact（用上面 Q14c 的假算子与造值函数）

// 20261019 ZJH 交互补齐的文档：两个滑动条（计数 / 增益）、两个单选组（模式 / 计数的自定义清单，矮）、三个文本框（计数 / 增益 / 名字）
UiDoc interactDoc() {
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("view1");
    v.strName = QStringLiteral("交互");
    const auto props = [](const char* szKind, const char* szExpose, const QVariantMap& mapMore = QVariantMap()) {   // 20261019 ZJH 缺省属性 + 开放项 + 其它
        QVariantMap m = uiDefaultProps(QLatin1String(szKind));
        m.insert(QStringLiteral("expose"), QString::fromUtf8(szExpose));
        for (auto it = mapMore.constBegin(); it != mapMore.constEnd(); ++it) m.insert(it.key(), it.value());
        return m;
    };
    v.vecWidgets << UiWidget{QStringLiteral("paramSlider#1"), QStringLiteral("paramSlider"), QRect(0, 0, 400, 40), props("paramSlider", "计数")}
                  << UiWidget{QStringLiteral("paramSlider#2"), QStringLiteral("paramSlider"), QRect(0, 60, 400, 40), props("paramSlider", "增益")}
                  << UiWidget{QStringLiteral("paramRadio#1"), QStringLiteral("paramRadio"), QRect(450, 0, 200, 78), props("paramRadio", "模式")}
                  << UiWidget{QStringLiteral("paramRadio#2"), QStringLiteral("paramRadio"), QRect(450, 100, 200, 60), props("paramRadio", "计数", {{QStringLiteral("items"), QStringLiteral("10=慢;50=中;90=快")}})}
                  << UiWidget{QStringLiteral("paramText#1"), QStringLiteral("paramText"), QRect(0, 200, 200, 40), props("paramText", "计数")}
                  << UiWidget{QStringLiteral("paramText#2"), QStringLiteral("paramText"), QRect(0, 260, 200, 40),
                              props("paramText", "增益", {{QStringLiteral("decimals"), 2}, {QStringLiteral("activeBackground"), QStringLiteral("#ffff00")}})}
                  << UiWidget{QStringLiteral("paramText#3"), QStringLiteral("paramText"), QRect(0, 320, 200, 40), props("paramText", "名字")}
                  << UiWidget{QStringLiteral("paramSlider#3"), QStringLiteral("paramSlider"), QRect(0, 130, 400, 40), props("paramSlider", "比例")};   // 20261019 ZJH 评审 B-G10：没写范围
    doc.vecViews = {v};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 场景 interact（Q14f）
int scenarioInteract() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    QString strErr;
    pRig->registry.registerTool(QStringLiteral("ExpoUi"), [] { return std::unique_ptr<quartz::abi::ITool>(new ExposeUiTool); }, &strErr);
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    {   // 20261019 ZJH S1 加一个假算子节点：开放计数、增益、模式、名字（参数）
        qv::FlowNode node;
        node.strName = QStringLiteral("测");
        node.strType = QStringLiteral("ExpoUi");
        node.params.set(QStringLiteral("count"), 42);
        qv::writeNodeExposes(node, {exposeItem(qv::ExposeKind::Param, "count", QStringLiteral("计数"), qv::ExposeType::DInt, 0),
                                    exposeItem(qv::ExposeKind::Param, "gain", QStringLiteral("增益"), qv::ExposeType::Real, 0),
                                    exposeItem(qv::ExposeKind::Param, "mode", QStringLiteral("模式"), qv::ExposeType::DInt, 1),
                                    exposeItem(qv::ExposeKind::Param, "name", QStringLiteral("名字"), qv::ExposeType::String, 0),
                                    exposeItem(qv::ExposeKind::Param, "ratio", QStringLiteral("比例"), qv::ExposeType::Real, 1)});   // 20261019 ZJH 评审 B-G10
        pRig->sol.stations[0].flow.nodes.push_back(node);
    }
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261019 ZJH 工程师：有「修改参数」
    int nCommitted = 0;   // 20261019 ZJH paramCommitted 发了几次
    QObject::connect(pWin, &RunWindow::paramCommitted, [&nCommitted](const QString&, const QString&, const QString&) { ++nCommitted; });
    const auto paramOf = [pRig](const char* szKey) { return pRig->sol.stations[0].flow.nodes[0].params.value(QString::fromLatin1(szKey)); };   // 20261019 ZJH 方案里此刻的值
    pWin->setUiDoc(interactDoc());
    pump(300);
    pWin->activateWindow();   // 20261019 ZJH 要焦点的几步先激活窗口（offscreen 子进程里不激活拿不到焦点）
    pump(50);

    // ---- ① 滑动条：句柄在方案值；拖动中不交、松手交一次；键盘停 400 ms 交一次；没焦点不吃滚轮 ----
    auto* pSlider = exposeWidget<ParamSliderWidget>(pWin, "计数");
    auto* pSliderGain = exposeWidget<ParamSliderWidget>(pWin, "增益");
    expect(pSlider && pSliderGain, "both sliders are built");
    if (!pSlider || !pSliderGain) return 1;
    expect(pSlider->slider()->value() == 42 && pSlider->shownValue() == 42.0 && pSlider->slider()->isEnabled(), "the slider handle sits at the solution value",
           QString::number(pSlider->slider()->value()));
    expect(pSlider->toolTip().contains(QStringLiteral("此刻 42 ms（0–100）")), "the slider tooltip tells the value and range", pSlider->toolTip());
    pSlider->slider()->setSliderDown(true);   // 20261019 ZJH 按住
    pSlider->slider()->setValue(60);   // 20261019 ZJH 拖
    pump(500);
    expect(nCommitted == 0 && paramOf("count").toInt() == 42, "dragging does not write", QString::number(nCommitted));
    pSlider->slider()->setSliderDown(false);   // 20261019 ZJH 松手
    pump(100);
    expect(nCommitted == 1 && paramOf("count").toInt() == 60, "releasing writes once", paramOf("count").toString());
    pSlider->slider()->setFocus();
    pump(30);
    for (int i = 0; i < 3; ++i) sendKey(pSlider->slider(), Qt::Key_Right);   // 20261019 ZJH 键盘挪 3 格
    pump(200);
    expect(nCommitted == 1, "arrow keys wait before writing", QString::number(nCommitted));
    pump(400);
    expect(nCommitted == 2 && paramOf("count").toInt() == 63, "arrow keys write once after they stop", paramOf("count").toString());
    pSlider->slider()->clearFocus();
    pump(30);
    // 20261019 ZJH 评审 B-G1：只滚一次（原来上下各一次正好抵消，拆了滚轮守卫也绿）
    QWheelEvent wheelUp(QPointF(10, 10), pSlider->slider()->mapToGlobal(QPointF(10, 10)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QApplication::sendEvent(pSlider->slider(), &wheelUp);
    pump(600);
    expect(pSlider->slider()->value() == 63 && nCommitted == 2, "the wheel does nothing without focus", QString::number(pSlider->slider()->value()));
    {   // 20261019 ZJH 评审 B-G1：有焦点时滚轮挪、停 400 ms 交一次（R4）；之后放回 63
        pSlider->slider()->setFocus();
        pump(30);
        QWheelEvent wheelFocus(QPointF(10, 10), pSlider->slider()->mapToGlobal(QPointF(10, 10)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pSlider->slider(), &wheelFocus);
        pump(150);
        expect(nCommitted == 2 && pSlider->slider()->value() != 63, "with focus the wheel moves the handle and waits", QString::number(pSlider->slider()->value()));
        pump(450);
        expect(nCommitted == 3 && paramOf("count").toInt() == pSlider->slider()->value(), "and writes once after it stops", paramOf("count").toString());
        pSlider->slider()->clearFocus();
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 63);   // 20261019 ZJH 放回（下面按 63 核）
        pWin->refreshParams();
        pump(30);
        nCommitted = 2;   // 20261019 ZJH 计数也放回（下面按 2 往上数）
    }
    {   // 20261019 ZJH 评审 A-I2 / B-D6：键盘挪了还没到 400 ms 就抓住句柄——拖动中不交；松手交一次
        pSlider->slider()->setFocus();
        pump(30);
        sendKey(pSlider->slider(), Qt::Key_Right);   // 20261019 ZJH 键盘挪一格（开始计时）
        expect(pSlider->toolTip().contains(QStringLiteral("将改为 64 ms")), "the tooltip follows the handle before it is written (review B-D4)", pSlider->toolTip());
        pump(100);
        pSlider->slider()->setSliderDown(true);   // 20261019 ZJH 抓住
        pSlider->slider()->setValue(66);   // 20261019 ZJH 拖
        pWin->refreshParams();   // 20261019 ZJH 拖动中刷新：句柄不回跳（评审 B-G5 / W08）
        pump(500);
        expect(nCommitted == 2 && pSlider->slider()->value() == 66, "grabbing the handle cancels the pending key write and a refresh does not move it",
               QString::number(nCommitted) + QStringLiteral(" / ") + QString::number(pSlider->slider()->value()));
        pSlider->slider()->setSliderDown(false);   // 20261019 ZJH 松手
        pump(100);
        expect(nCommitted == 3 && paramOf("count").toInt() == 66, "releasing writes once", paramOf("count").toString());
        expect(!pSlider->toolTip().contains(QStringLiteral("将改为")), "after the write the tooltip shows the value only", pSlider->toolTip());
        pSlider->slider()->clearFocus();
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 63);   // 20261019 ZJH 放回
        pWin->refreshParams();
        pump(30);
        nCommitted = 2;
    }
    {   // 20261019 ZJH 评审 B-D3：方案值在规格外——句柄贴边、悬停照实说（不撑量程）
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 150);
        pWin->refreshParams();
        pump(30);
        expect(pSlider->slider()->value() == pSlider->slider()->maximum() && pSlider->slider()->maximum() == 100 && pSlider->toolTip().contains(QStringLiteral("此刻 150 ms（0–100）")),
               "a value outside the spec range puts the handle at the edge and the tooltip says the real value", pSlider->toolTip());
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 63);   // 20261019 ZJH 放回
        pWin->refreshParams();
        pump(30);
    }
    {   // 20261019 ZJH 评审 B-G4 / W16：原位按下松手不交（控件就不发信号，不靠运行画面的同值判断）
        QSignalSpy spySlider(pSlider, &ParamSliderWidget::valueEdited);
        pSlider->slider()->setSliderDown(true);
        pSlider->slider()->setSliderDown(false);
        pump(50);
        expect(spySlider.count() == 0, "pressing and releasing in place emits nothing", QString::number(spySlider.count()));
    }
    {   // 20261019 ZJH 评审 B-G10：没写范围的小数——滑动条灰、悬停说用调整框（按 paramSlider 算状态）
        auto* pSliderRatio = exposeWidget<ParamSliderWidget>(pWin, "比例");
        expect(pSliderRatio && !pSliderRatio->slider()->isEnabled() && pSliderRatio->toolTip().contains(QStringLiteral("滑动条要量程")),
               "a slider on a param without a range is grey and says why", pSliderRatio ? pSliderRatio->toolTip() : QString());
    }
    expect(pSliderGain->slider()->maximum() == ParamSliderWidget::kRealSteps && pSliderGain->slider()->value() == 333, "a decimal param uses 1000 steps",
           QString::number(pSliderGain->slider()->value()));
    pSliderGain->slider()->setSliderDown(true);
    pSliderGain->slider()->setValue(ParamSliderWidget::kRealSteps);
    pSliderGain->slider()->setSliderDown(false);
    pump(100);
    expect(paramOf("gain").toDouble() == 2.0, "dragging a decimal slider to the end writes the top of the range", paramOf("gain").toString());
    // 20261019 ZJH 评审 A-M7 / B-D10 / W17：拖到中间某格——交的是按小数位取整的小数（0.5 + 1.5 × 44 / 1000 = 0.5660000000000001 → 0.566）
    pSliderGain->slider()->setSliderDown(true);
    pSliderGain->slider()->setValue(44);
    pSliderGain->slider()->setSliderDown(false);
    pump(100);
    expect(paramOf("gain").toDouble() == 0.566, "a decimal slider writes the value rounded to its decimals", QString::number(paramOf("gain").toDouble(), 'g', 17));
    pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("gain"), 2.0);   // 20261019 ZJH 放回（下面按 2.00 核）
    pWin->refreshParams();
    pump(30);

    // ---- ② 单选按钮组：一项一行、点了就交；自定义清单优先；放不下的藏起并悬停说 ----
    auto* pRadio = exposeWidget<ParamRadioWidget>(pWin, "模式");
    auto* pRadioCount = exposeWidget<ParamRadioWidget>(pWin, "计数");
    expect(pRadio && pRadioCount, "both radio groups are built");
    if (!pRadio || !pRadioCount) return 1;
    expect(pRadio->buttons().size() == 2 && pRadio->buttons().at(0)->text() == QStringLiteral("一") && pRadio->checkedIndex() == 0, "the option list with the current one checked",
           QString::number(pRadio->checkedIndex()));
    const int nBefore = nCommitted;
    pRadio->buttons().at(1)->click();
    pump(100);
    expect(paramOf("mode").toInt() == 2 && pRadio->checkedIndex() == 1 && nCommitted == nBefore + 1, "clicking an option writes it", paramOf("mode").toString());
    pRadio->buttons().at(1)->click();   // 20261019 ZJH 点已选的那项：不交
    pump(100);
    expect(nCommitted == nBefore + 1, "clicking the current option writes nothing");
    expect(pRadioCount->buttons().size() == 3 && pRadioCount->buttons().at(1)->text() == QStringLiteral("中"), "the custom list wins");
    expect(pRadioCount->hiddenCount() == 2 && pRadioCount->toolTip().contains(QStringLiteral("还有 2 项没显示")), "rows that do not fit are hidden and named",
           QString::number(pRadioCount->hiddenCount()));
    expect(pRadioCount->checkedIndex() == -1, "a value not in the list checks nothing");
    {   // 20261019 ZJH 评审 B-G6：同一个控件从「在清单里」变成「不在」——一项都不选（W30）
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 50);
        pWin->refreshParams();
        pump(30);
        expect(pRadioCount->checkedIndex() == 1, "a value in the list checks it");
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 63);
        pWin->refreshParams();
        pump(30);
        expect(pRadioCount->checkedIndex() == -1, "and when it leaves the list nothing stays checked", QString::number(pRadioCount->checkedIndex()));
        QSignalSpy spyRadio(pRadio, &ParamRadioWidget::valueEdited);   // 20261019 ZJH 评审 B-G4 / W19：点当前项控件就不发
        pRadio->buttons().at(pRadio->checkedIndex())->click();
        pump(30);
        expect(spyRadio.count() == 0, "clicking the checked option emits nothing");
    }
    {   // 20261019 ZJH 评审 B-G6：正好放下 / 正好藏一项 / 比一行还矮（W24 / W29 / W25）
        const QSize szOld = pRadioCount->size();
        pRadioCount->resize(szOld.width(), 70);   // 20261019 ZJH 30 + 10 + 30 = 70：第二项正好放下
        pump(30);
        expect(pRadioCount->hiddenCount() == 1 && pRadioCount->toolTip().contains(QStringLiteral("还有 1 项没显示")), "a row that fits exactly is shown and one hidden row is named",
               QString::number(pRadioCount->hiddenCount()));
        pRadioCount->resize(szOld.width(), 20);   // 20261019 ZJH 比一行矮：第一项照样显示
        pump(30);
        expect(pRadioCount->hiddenCount() == 2 && pRadioCount->buttons().at(0)->isVisible(), "the first row always shows");
        pRadioCount->resize(szOld);
        pump(30);
    }
    {   // 20261019 ZJH 评审 B-G6 / A-M4 / A-M5 / A-M8：独立的单选组——靠右、行高与间隔、& 照显、空清单一项灰「—」、外观没变不重建
        auto* pR = new ParamRadioWidget;   // 20261019 ZJH 顶层（不释放）
        pR->resize(300, 200);
        QVariantMap m = uiDefaultProps(QStringLiteral("paramRadio"));
        m.insert(QStringLiteral("expose"), QStringLiteral("x"));
        m.insert(QStringLiteral("align"), QStringLiteral("right"));
        m.insert(QStringLiteral("rowPx"), 20);
        m.insert(QStringLiteral("gapPx"), 5);
        pR->configure(m);
        ExposeWidgetState st;
        st.bBound = true;
        st.bEditable = true;
        st.vecItems = {ExposeChoice{QVariant(1), QStringLiteral("R&D")}, ExposeChoice{QVariant(2), QStringLiteral("二")}};
        st.value = 1;
        pR->setExposeState(st);   // 20261019 ZJH 不 show：顶层窗口会抢走活动窗口，后面的焦点用例落空（几何照样按尺寸摆）
        expect(pR->buttons().size() == 2 && pR->buttons().at(1)->y() == 25, "row height and gap place the rows", pR->buttons().size() == 2 ? QString::number(pR->buttons().at(1)->y()) : QString());
        expect(pR->buttons().at(0)->geometry().right() == 299, "right alignment", rectText(pR->buttons().at(0)->geometry()));
        expect(pR->buttons().at(0)->text() == QStringLiteral("R&&D"), "an ampersand is shown, not a mnemonic", pR->buttons().at(0)->text());
        QRadioButton* pFirst = pR->buttons().at(0);
        pR->configure(m);   // 20261019 ZJH 同样的属性再配一次（设计页每一步都配）
        expect(pR->buttons().at(0) == pFirst, "configuring with the same look does not rebuild the buttons");
        st.vecItems.clear();
        pR->setExposeState(st);
        expect(pR->buttons().size() == 1 && pR->buttons().at(0)->text() == QStringLiteral("—") && !pR->buttons().at(0)->isEnabled(), "an empty list shows one grey dash");
        m.insert(QStringLiteral("color"), QStringLiteral("#ff0000"));   // 20261019 ZJH 评审 B-W32：字色
        pR->configure(m);
        expect(pR->buttons().at(0)->styleSheet().contains(QStringLiteral("#ff0000")), "the radio text color is applied", pR->buttons().at(0)->styleSheet());
    }
    {   // 20261019 ZJH 评审 B-W18 / W34 / W35 / A-M3：滑动条的槽色与句柄色、文本框对齐、小数位按规格（不看值的存储类型）、上限 8
        auto* pS = new ParamSliderWidget;   // 20261019 ZJH 顶层（不释放）
        QVariantMap mS = uiDefaultProps(QStringLiteral("paramSlider"));
        mS.insert(QStringLiteral("background"), QStringLiteral("#112233"));
        mS.insert(QStringLiteral("handleColor"), QStringLiteral("#445566"));
        pS->configure(mS);
        const QString strCss = pS->slider()->styleSheet();
        expect(strCss.contains(QStringLiteral("groove:horizontal{background:#112233")) && strCss.contains(QStringLiteral("handle:horizontal{background:#445566")),
               "the slider groove and handle colors go to their parts", strCss);
        auto* pT = new ParamTextWidget;   // 20261019 ZJH 顶层（不释放）
        QVariantMap mT = uiDefaultProps(QStringLiteral("paramText"));
        mT.insert(QStringLiteral("align"), QStringLiteral("right"));
        pT->configure(mT);
        expect(pT->edit()->alignment() & Qt::AlignRight, "the text box alignment is applied");
        expect(ParamTextWidget::valueText(QVariant(1.234567891), 8) == QStringLiteral("1.23456789"), "eight decimals are allowed", ParamTextWidget::valueText(QVariant(1.234567891), 8));
        expect(ParamTextWidget::valueText(QVariant(qlonglong(2)), 3) == QStringLiteral("2.000"), "a decimal param read back as an integer still shows its decimals (review A-M3)");
        expect(ParamTextWidget::valueText(QVariant(7), -1) == QStringLiteral("7"), "integers show as they are");
    }
    {   // 20261019 ZJH Q14f 变异 W06 / W10 / W08b / W09：独立滑动条——格数与翻页、量程变了待交作废、交了还没回显时又抓住
        auto* pS = new ParamSliderWidget;   // 20261019 ZJH 顶层（不释放、不 show：不抢活动窗口）
        pS->configure(uiDefaultProps(QStringLiteral("paramSlider")));
        ExposeWidgetState st;
        st.bBound = true;
        st.bEditable = true;
        st.value = 500;
        st.dMin = 0;
        st.dMax = 1000;
        pS->setExposeState(st);
        expect(pS->slider()->maximum() == 1000 && pS->slider()->pageStep() == 100, "an integer slider has one step per unit and pages a tenth",
               QString::number(pS->slider()->maximum()) + QStringLiteral(" / ") + QString::number(pS->slider()->pageStep()));
        st.dMax = 1e6;
        pS->setExposeState(st);
        expect(pS->slider()->maximum() == 100000, "very wide integer ranges are capped at 100000 steps (ruling T1-i)", QString::number(pS->slider()->maximum()));
        st.value = 50;
        st.dMax = 100;
        pS->setExposeState(st);
        QSignalSpy spyS(pS, &ParamSliderWidget::valueEdited);
        pS->slider()->setValue(60);   // 20261019 ZJH 用户挪（计时起）
        st.dMax = 200;   // 20261019 ZJH 量程变了（别处改了规格 / 换型）
        pS->setExposeState(st);
        pump(500);
        expect(spyS.count() == 0 && pS->slider()->value() == 50, "a range change drops the pending write and shows the solution value (review A-M6)",
               QString::number(spyS.count()) + QStringLiteral(" / ") + QString::number(pS->slider()->value()));
        pS->slider()->setValue(60);   // 20261019 ZJH 挪
        pump(500);   // 20261019 ZJH 停 400 ms：交了（等回显）
        expect(spyS.count() == 1, "a key move writes after it stops", QString::number(spyS.count()));
        pS->slider()->setSliderDown(true);   // 20261019 ZJH 回显之前又抓住
        pS->slider()->setValue(70);
        st.value = 60;   // 20261019 ZJH 运行画面交回写进去的值
        pS->setExposeState(st);
        expect(pS->slider()->value() == 70, "while the handle is held the write-back does not move it (review A-I2)", QString::number(pS->slider()->value()));
        pS->slider()->setSliderDown(false);   // 20261019 ZJH 松手：交 70
        pump(50);
        expect(spyS.count() == 2 && spyS.last().at(1).toInt() == 70, "releasing writes the held position", QString::number(spyS.count()));
    }
    pWin->activateWindow();   // 20261019 ZJH 下面要焦点：主窗口确保是活动窗口
    pump(50);

    // ---- ③ 文本框：显示方案值（数字按小数位）；回车交；转不成数拒并回显；打字时刷新不冲掉；编辑时活动底色 ----
    auto* pText = exposeWidget<ParamTextWidget>(pWin, "计数");
    auto* pTextGain = exposeWidget<ParamTextWidget>(pWin, "增益");
    auto* pTextName = exposeWidget<ParamTextWidget>(pWin, "名字");
    expect(pText && pTextGain && pTextName, "the three text boxes are built");
    if (!pText || !pTextGain || !pTextName) return 1;
    expect(pText->shownText() == QStringLiteral("63") && pTextGain->shownText() == QStringLiteral("2.00") && pTextName->shownText() == QStringLiteral("abc"),
           "text boxes show the solution values", pTextGain->shownText());
    pText->edit()->setFocus();
    pump(30);
    expect(pText->activeLook() == true, "an edited text box uses the active background");
    pText->edit()->setText(QStringLiteral("abc"));
    sendKey(pText->edit(), Qt::Key_Return);
    pump(150);
    expect(paramOf("count").toInt() == 63 && pText->shownText() == QStringLiteral("63"), "text that is not a number is refused and the value comes back", pText->shownText());
    pText->edit()->setText(QStringLiteral("70"));
    sendKey(pText->edit(), Qt::Key_Return);
    pump(150);
    expect(paramOf("count").toInt() == 70 && pText->shownText() == QStringLiteral("70"), "a number typed and returned is written", paramOf("count").toString());
    pText->edit()->setText(QStringLiteral("8"));   // 20261019 ZJH 打字中（还没回车）
    pWin->refreshParams();
    pump(30);
    expect(pText->shownText() == QStringLiteral("8"), "a refresh does not wipe what is being typed", pText->shownText());
    pTextName->edit()->setFocus();   // 20261019 ZJH 换焦点：计数那个失焦交「8」
    pump(150);
    expect(paramOf("count").toInt() == 8 && !pText->activeLook(), "leaving the box writes it and drops the active background", paramOf("count").toString());
    pTextName->edit()->setText(QStringLiteral("xyz"));
    sendKey(pTextName->edit(), Qt::Key_Return);
    pump(150);
    expect(paramOf("name").toString() == QStringLiteral("xyz"), "a text param takes the typed text", paramOf("name").toString());
    auto* pFooter = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
    {   // 20261019 ZJH 评审 A-S1：有焦点、全选了还没打字——刷新不冲掉选区（全选后重打才不会接在后面）
        pText->edit()->setFocus();
        pump(30);
        pText->edit()->selectAll();
        pWin->refreshParams();
        pump(30);
        expect(pText->edit()->hasSelectedText(), "a refresh keeps the selection of a focused box");
        // 20261019 ZJH 评审 B-G2 / A-I1 / D8：「nan」不是数（不写、底栏照说）；150 被规格钳成 100 并说改正
        pText->edit()->setText(QStringLiteral("nan"));
        sendKey(pText->edit(), Qt::Key_Return);
        pump(150);
        expect(paramOf("count").toInt() == 8 && pFooter && pFooter->hintText() == QStringLiteral("「计数」没改：「nan」不是数"), "nan is refused with the reason",
               pFooter ? pFooter->hintText() : QString());
        pText->edit()->setText(QStringLiteral("150"));
        sendKey(pText->edit(), Qt::Key_Return);
        pump(150);
        expect(paramOf("count").toInt() == 100 && pText->shownText() == QStringLiteral("100") && pFooter && pFooter->hintText().startsWith(QStringLiteral("「计数」已改为 100 ms（")),
               "a value outside the spec range is clamped and the footer says so", pFooter ? pFooter->hintText() : QString());
        // 20261019 ZJH 评审 A-M9：窗口失活抢走焦点——打了半截的字不交、留着
        pText->edit()->setText(QStringLiteral("7"));
        QFocusEvent evOut(QEvent::FocusOut, Qt::ActiveWindowFocusReason);
        QApplication::sendEvent(pText->edit(), &evOut);
        pump(50);
        expect(paramOf("count").toInt() == 100 && pText->shownText() == QStringLiteral("7"), "losing the window does not write a half-typed value", paramOf("count").toString());
        QFocusEvent evIn(QEvent::FocusIn, Qt::ActiveWindowFocusReason);   // 20261019 ZJH 窗口回来
        QApplication::sendEvent(pText->edit(), &evIn);
        sendKey(pText->edit(), Qt::Key_Return);   // 20261019 ZJH 接着打完回车
        pump(150);
        expect(paramOf("count").toInt() == 7, "returning to it and pressing Return writes it", paramOf("count").toString());
    }
    {   // 20261019 ZJH 评审 B-G7：「增益」框获焦用编辑底色、失焦回平时的（子框样式表）
        pTextGain->edit()->setFocus();
        pump(30);
        expect(pTextGain->edit()->styleSheet().contains(QStringLiteral("#ffff00")), "the edited box uses the active background", pTextGain->edit()->styleSheet());
        pTextName->edit()->setFocus();
        pump(150);
        expect(!pTextGain->edit()->styleSheet().contains(QStringLiteral("#ffff00")), "and drops it on leaving", pTextGain->edit()->styleSheet());
    }
    {   // 20261019 ZJH 评审 B-G4 / W41：1.2345 按 2 位显示 1.23——不改直接回车，控件不发、参数不变（不被写成 1.23）
        pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("gain"), 1.2345);
        pWin->refreshParams();
        pump(30);
        expect(pTextGain->shownText() == QStringLiteral("1.23"), "a decimal shows its decimals", pTextGain->shownText());
        QSignalSpy spyText(pTextGain, &ParamTextWidget::valueEdited);
        pTextGain->edit()->setFocus();
        pump(30);
        sendKey(pTextGain->edit(), Qt::Key_Return);
        pump(100);
        expect(spyText.count() == 0 && paramOf("gain").toDouble() == 1.2345, "returning without a change writes nothing", paramOf("gain").toString());
        pTextName->edit()->setFocus();
        pump(100);
    }
    {   // 20261019 ZJH 评审 B-G3：锁定「增益」（同受控：改不了）——打到一半的框变灰、回显方案值、清焦点；滑动条也灰；解锁复原
        pTextGain->edit()->setFocus();
        pump(30);
        pTextGain->edit()->setText(QStringLiteral("1.9"));   // 20261019 ZJH 打到一半
        const QString strHintBefore = pFooter ? pFooter->hintText() : QString();   // 20261019 ZJH 变灰时不该有「没改」的说法（没交）
        pRig->sol.stations[0].flow.nodes[0].extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{QStringLiteral("gain"), QStringLiteral("mode")});
        pWin->onFlowChanged(QStringLiteral("S1"));   // 20261019 ZJH 流程换了（锁定跟着流程走）：重找、当场刷
        pump(100);
        expect(QApplication::focusWidget() == nullptr, "greying clears the focus instead of moving it to another box",
               QApplication::focusWidget() ? QString::fromLatin1(QApplication::focusWidget()->metaObject()->className()) : QString());
        Q_UNUSED(strHintBefore);   // 20261019 ZJH 换流程自己会在底栏说「流程已更新」：改核没有「增益没改」的说法
        expect(!pFooter || !pFooter->hintText().contains(QStringLiteral("「增益」没改")), "greying does not submit the half-typed text", pFooter ? pFooter->hintText() : QString());
        expect(!pRadio->buttons().at(0)->isEnabled(), "a locked param greys the radio group too");
        pRig->sol.stations[0].flow.nodes[0].extra.remove(QLatin1String(qv::kLockedParamsKey));   // 20261019 ZJH Q14f 变异 W12：滑动条有焦点时变灰——清焦点、不推给别的控件
        pWin->onFlowChanged(QStringLiteral("S1"));
        pump(100);
        pSliderGain->slider()->setFocus();
        pump(30);
        pRig->sol.stations[0].flow.nodes[0].extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{QStringLiteral("gain"), QStringLiteral("mode")});
        pWin->onFlowChanged(QStringLiteral("S1"));
        pump(100);
        expect(QApplication::focusWidget() == nullptr, "greying a focused slider clears the focus instead of moving it",
               QApplication::focusWidget() ? QString::fromLatin1(QApplication::focusWidget()->metaObject()->className()) : QString());
        expect(!pTextGain->edit()->isEnabled() && pTextGain->shownText() == QStringLiteral("1.23") && !pTextGain->edit()->hasFocus(), "locking greys a box being typed in and shows the solution value",
               pTextGain->shownText());
        expect(!pSliderGain->slider()->isEnabled(), "and greys the slider");
        expect(paramOf("gain").toDouble() == 1.2345, "nothing is written while greying");
        pRig->sol.stations[0].flow.nodes[0].extra.remove(QLatin1String(qv::kLockedParamsKey));
        pWin->onFlowChanged(QStringLiteral("S1"));
        pump(100);
        expect(pTextGain->edit()->isEnabled() && pSliderGain->slider()->isEnabled(), "unlocking brings them back");
    }

    // ---- ④ 只读视图：三种都灰、悬停说只读 ----
    {
        UiDoc dRo = interactDoc();
        dRo.vecViews[0].arrAccess[static_cast<int>(Role::Engineer)] = UiAccess::Read;
        pWin->setUiDoc(dRo);
        pump(300);
        auto* pS = exposeWidget<ParamSliderWidget>(pWin, "计数");
        auto* pR = exposeWidget<ParamRadioWidget>(pWin, "模式");
        auto* pT = exposeWidget<ParamTextWidget>(pWin, "名字");
        const QString strRo = QStringLiteral("这个视图对「工程师」只读");
        expect(pS && !pS->slider()->isEnabled() && pS->toolTip().startsWith(strRo), "read-only view: the slider is grey", pS ? pS->toolTip() : QString());
        expect(pR && !pR->buttons().isEmpty() && !pR->buttons().at(0)->isEnabled() && pR->toolTip().startsWith(strRo), "read-only view: the radio group is grey");
        expect(pT && !pT->edit()->isEnabled() && pT->toolTip() == strRo, "read-only view: the text box is grey", pT ? pT->toolTip() : QString());
    }

    // ---- ⑤ 设计页预览：运行时同一个类、示意状态 ----
    {
        UiEditSession session(interactDoc());
        auto* pCanvas = new UiDesignCanvas;   // 20261019 ZJH 顶层工作区（不释放）
        pCanvas->resize(1200, 800);
        pCanvas->setSession(&session);
        pCanvas->show();
        pump(200);
        auto* pPS = qobject_cast<ParamSliderWidget*>(pCanvas->previewOf(QStringLiteral("paramSlider#1")));
        auto* pPR = qobject_cast<ParamRadioWidget*>(pCanvas->previewOf(QStringLiteral("paramRadio#1")));
        auto* pPT = qobject_cast<ParamTextWidget*>(pCanvas->previewOf(QStringLiteral("paramText#3")));
        expect(pPS && pPS->slider()->value() == 50, "the slider preview sits in the middle");
        expect(pPR && pPR->buttons().size() == 1 && pPR->buttons().at(0)->text() == QStringLiteral("〈模式〉"), "the radio preview shows the expose name");
        auto* pPR2 = qobject_cast<ParamRadioWidget*>(pCanvas->previewOf(QStringLiteral("paramRadio#2")));
        expect(pPR2 && pPR2->buttons().size() == 3 && pPR2->checkedIndex() == 0, "a radio preview with a custom list shows its rows (review B-D5)");
        expect(pPS && pPS->slider()->maximum() == 100, "the slider preview range is 0-100");
        expect(pPT && pPT->shownText() == QStringLiteral("〈名字〉"), "the text preview shows the expose name", pPT ? pPT->shownText() : QString());
        pCanvas->setSession(nullptr);   // 20261019 ZJH 会话先于工作区析构：先摘
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH Q14g：三个视图——view1「主画面」（译名 Main）：标签（译文 Yield）、对话框按钮（开 view2，译文 Params）、语言选择、选项卡（view2 + view3）；
// view2「参数」（译名 Parameters）里一个标签「阈值」（没译文）；view3「明细」（没译名）
UiDoc i18nDoc() {
    UiDoc doc;
    doc.vecViews.clear();
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("主画面");
    v1.mapNames.insert(QStringLiteral("en"), QStringLiteral("Main"));
    QVariantMap mLbl = uiDefaultProps(QStringLiteral("label"));
    mLbl.insert(QStringLiteral("text"), QStringLiteral("良率"));
    mLbl = uiWithTranslation(mLbl, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("Yield"));
    QVariantMap mBtn = uiDefaultProps(QStringLiteral("dialogButton"));
    mBtn.insert(QStringLiteral("text"), QStringLiteral("参数"));
    mBtn.insert(QStringLiteral("target"), QStringLiteral("view2"));
    mBtn = uiWithTranslation(mBtn, QStringLiteral("en"), QStringLiteral("text"), QStringLiteral("Params"));
    QVariantMap mTab = uiDefaultProps(QStringLiteral("tabView"));
    mTab.insert(QStringLiteral("views"), QStringList{QStringLiteral("view2"), QStringLiteral("view3")});
    QVariantMap mLang = uiDefaultProps(QStringLiteral("languageSelect"));
    mLang.insert(QStringLiteral("fontPt"), 20);   // 20261019 ZJH 评审 B-G9：字号
    // 20261019 ZJH 评审 B-G1：表格固定文字、函数图标题、按钮标题也换
    QVariantMap mTbl = uiDefaultProps(QStringLiteral("table"));
    mTbl.insert(QStringLiteral("rows"), 1);
    mTbl.insert(QStringLiteral("cols"), 2);
    mTbl.insert(QStringLiteral("cells"), QVariantList{QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("长度")}}});
    mTbl = uiWithTranslation(uiNormalizeProps(QStringLiteral("table"), mTbl), QStringLiteral("en"), QStringLiteral("cells:0,0"), QStringLiteral("Length"));
    QVariantMap mPlot = uiDefaultProps(QStringLiteral("functionPlot"));
    mPlot.insert(QStringLiteral("title"), QStringLiteral("曲线"));
    mPlot = uiWithTranslation(mPlot, QStringLiteral("en"), QStringLiteral("title"), QStringLiteral("Curve"));
    QVariantMap mPush = uiDefaultProps(QStringLiteral("button"));
    mPush.insert(QStringLiteral("action"), QStringLiteral("ackAlarms"));
    mPush.insert(QStringLiteral("label"), QStringLiteral("复位报警"));
    mPush = uiWithTranslation(mPush, QStringLiteral("en"), QStringLiteral("label"), QStringLiteral("Reset alarms"));
    v1.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(20, 20, 300, 40), uiNormalizeProps(QStringLiteral("label"), mLbl)}
                  << UiWidget{QStringLiteral("dialogButton#1"), QStringLiteral("dialogButton"), QRect(20, 80, 150, 50), uiNormalizeProps(QStringLiteral("dialogButton"), mBtn)}
                  << UiWidget{QStringLiteral("languageSelect#1"), QStringLiteral("languageSelect"), QRect(200, 80, 180, 50), uiNormalizeProps(QStringLiteral("languageSelect"), mLang)}
                  << UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(20, 160, 600, 400), uiNormalizeProps(QStringLiteral("tabView"), mTab)}
                  << UiWidget{QStringLiteral("table#1"), QStringLiteral("table"), QRect(650, 20, 300, 60), uiNormalizeProps(QStringLiteral("table"), mTbl)}
                  << UiWidget{QStringLiteral("functionPlot#1"), QStringLiteral("functionPlot"), QRect(650, 100, 400, 200), uiNormalizeProps(QStringLiteral("functionPlot"), mPlot)}
                  << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(650, 320, 200, 80), uiNormalizeProps(QStringLiteral("button"), mPush)};
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("参数");
    v2.sz = QSize(400, 300);
    v2.mapNames.insert(QStringLiteral("en"), QStringLiteral("Parameters"));
    QVariantMap mLbl2 = uiDefaultProps(QStringLiteral("label"));
    mLbl2.insert(QStringLiteral("text"), QStringLiteral("阈值"));
    v2.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(10, 10, 200, 40), uiNormalizeProps(QStringLiteral("label"), mLbl2)};
    UiView v3;
    v3.strId = QStringLiteral("view3");
    v3.strName = QStringLiteral("明细");
    v3.sz = QSize(400, 300);
    doc.vecViews << v1 << v2 << v3;
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) doc.setRunView(r, QStringLiteral("view1"));
    return doc;
}

// 20261019 ZJH 场景 i18n（Q14g）
int scenarioI18n(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    auto pMem = std::make_shared<ExposeMemSink>();   // 20261019 ZJH 收审计（接收槽只能在日志没跑时挂：停了重起，照旧写临时根）
    quartz::foundation::Logger::instance().resetForTests();
    quartz::foundation::Logger::instance().addSink(pMem);
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    expect(quartz::foundation::Logger::instance().start(logCfg), "logger restarted with the memory sink");
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);   // 20261019 ZJH 操作员：语言选择不要能力
    quartz::foundation::Audit::setUser(QStringLiteral("op"));
    pWin->setUiDoc(i18nDoc());
    pump(300);
    const auto mainLabel = [pHost]() -> LabelWidget* {   // 20261019 ZJH 主窗口里那个标签（选项卡页里的不算）
        const auto lst = pHost->findChildren<LabelWidget*>(QString(), Qt::FindDirectChildrenOnly);
        return lst.isEmpty() ? nullptr : lst.first();
    };
    const auto langSelect = [pHost]() { return pHost->findChild<LanguageSelectWidget*>(QString(), Qt::FindDirectChildrenOnly); };
    const auto tabs = [pHost]() { return pHost->findChild<TabViewWidget*>(QString(), Qt::FindDirectChildrenOnly); };
    const auto choose = [&](const char* szCode) {   // 20261019 ZJH 用户在下拉里选一种语言（activated：同真点选；排队到运行画面）
        LanguageSelectWidget* p = langSelect();
        if (!p) return false;
        const int n = p->comboBox()->findData(QString::fromLatin1(szCode));
        if (n < 0) return false;
        p->comboBox()->setCurrentIndex(n);
        emit p->comboBox()->activated(n);
        pump(300);
        return true;
    };

    // ---- ① 起步：用户文字语言 = 程序装上的（中文），源文字 ----
    expect(pWin->uiLanguage() == quartz::ui::i18n::current() && pWin->uiLanguage() == QStringLiteral("zh"), "the user text language starts as the installed language", pWin->uiLanguage());
    expect(mainLabel() && mainLabel()->text() == QStringLiteral("良率"), "the label shows its source text", mainLabel() ? mainLabel()->text() : QString());
    expect(tabs() && tabs()->tabBar()->tabText(0) == QStringLiteral("参数"), "tab names are the view names");
    expect(langSelect() && langSelect()->currentLanguage() == QStringLiteral("zh"), "the language select shows the current language");
    if (!langSelect() || !tabs()) return 1;
    const int nEn = langSelect()->comboBox()->findData(QStringLiteral("en"));
    expect(nEn >= 0 && langSelect()->comboBox()->itemText(nEn) == QStringLiteral("English (en)"), "items read native name and code",
           nEn >= 0 ? langSelect()->comboBox()->itemText(nEn) : QString());
    {   // 20261019 ZJH 评审 B-G9：不抢焦点、没焦点不吃滚轮（滚过去一下就换语言、整个画面重建）、字号按属性
        QComboBox* pCombo = langSelect()->comboBox();
        expect(pCombo->focusPolicy() == Qt::NoFocus && pCombo->font().pointSize() == 20, "the language select takes no focus and uses its font size", QString::number(pCombo->font().pointSize()));
        QWheelEvent wheel(QPointF(10, 10), pCombo->mapToGlobal(QPointF(10, 10)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pCombo, &wheel);
        pump(100);
        expect(pCombo->currentIndex() == pCombo->findData(QStringLiteral("zh")) && pWin->uiLanguage() == QStringLiteral("zh"), "the wheel does not switch the language");
    }
    {   // 20261019 ZJH 评审 A-I2 / B-G12：系统设置里已改成 en（重启才生效），操作员选回中文——设置写回 zh、记审计，界面文字本来就是中文：不重建
        AppSettings::setLanguage(QStringLiteral("en"));
        QPointer<LabelWidget> pL0 = mainLabel();
        expect(choose("zh"), "chose Chinese while the setting says English");
        expect(AppSettings::language() == QStringLiteral("zh"), "the setting is written back to zh", AppSettings::language());
        expect(pMem->count(QStringLiteral("界面/语言选择")) == 1, "and audited", QString::number(pMem->count(QStringLiteral("界面/语言选择"))));
        expect(!pL0.isNull() && mainLabel() == pL0.data(), "without rebuilding the screen");
    }

    // ---- ② 选 English：标签 / 按钮 / 页签 / 对话框标题换英文（没译的照源文字）、写设置、记审计、底栏说程序文字重启后换 ----
    expect(choose("en"), "chose English");
    expect(pWin->uiLanguage() == QStringLiteral("en"), "choosing English switches the user text language", pWin->uiLanguage());
    expect(AppSettings::language() == QStringLiteral("en"), "and writes the same setting as the settings dialog", AppSettings::language());
    expect(pMem->count(QStringLiteral("界面/语言选择")) == 2, "the switch is audited once", QString::number(pMem->count(QStringLiteral("界面/语言选择"))));
    {   // 20261019 ZJH 评审 B-G4：审计说从哪种换到哪种（中文 → English）
        quartz::foundation::Logger::instance().flush();
        QMutexLocker l(&pMem->mutex);
        QString strLine;   // 20261019 ZJH 最后一条语言选择的审计
        for (const QString& s : pMem->lines) if (s.contains(QStringLiteral("界面/语言选择"))) strLine = s;
        const qsizetype nZh = strLine.indexOf(QStringLiteral("中文"));
        const qsizetype nEnPos = strLine.indexOf(QStringLiteral("English"));
        expect(nZh >= 0 && nEnPos > nZh, "the audit says from Chinese to English", strLine);
    }
    expect(mainLabel() && mainLabel()->text() == QStringLiteral("Yield"), "the label shows its English translation", mainLabel() ? mainLabel()->text() : QString());
    {   // 20261019 ZJH 评审 B-G1：表格固定文字、函数图标题、按钮标题
        auto* pTbl = pHost->findChild<TableWidget*>(QString(), Qt::FindDirectChildrenOnly);
        auto* pPlot = pHost->findChild<FunctionPlotWidget*>(QString(), Qt::FindDirectChildrenOnly);
        auto* pPush = pHost->findChild<ButtonPanel*>(QString(), Qt::FindDirectChildrenOnly);
        expect(pTbl && pTbl->shownAt(0, 0).strText == QStringLiteral("Length"), "a table cell shows its translation", pTbl ? pTbl->shownAt(0, 0).strText : QString());
        expect(pPlot && pPlot->title() == QStringLiteral("Curve"), "a plot title shows its translation", pPlot ? pPlot->title() : QString());
        expect(pPush && pPush->text() == QStringLiteral("Reset alarms"), "a button label shows its translation", pPush ? pPush->text() : QString());
    }
    expect(tabs() && tabs()->tabBar()->tabText(0) == QStringLiteral("Parameters") && tabs()->tabBar()->tabText(1) == QStringLiteral("明细"),
           "tab names use translated view names; untranslated ones keep the source", tabs() ? tabs()->tabBar()->tabText(0) + QStringLiteral(" / ") + tabs()->tabBar()->tabText(1) : QString());
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("下次启动")), "the footer says program text changes after a restart", pFooter ? pFooter->hintText() : QString());
    expect(langSelect() && langSelect()->currentLanguage() == QStringLiteral("en"), "the rebuilt select shows English");
    DialogButtonWidget* pBtn = dialogButtonIn(pHost, "Params");
    expect(pBtn != nullptr, "the dialog button shows its English text");
    expect(pBtn && pBtn->button()->toolTip().contains(QStringLiteral("Parameters")), "and its tip names the translated view (review A-M2)", pBtn ? pBtn->button()->toolTip() : QString());
    if (pBtn) pBtn->button()->click();
    pump(250);
    QPointer<ViewLayer> pDlg = openDialog("Parameters");
    expect(!pDlg.isNull(), "the dialog title is the translated view name");

    // ---- ③ 再选同一种：不重建（标签还是那一个、对话框开着）、不记审计 ----
    QPointer<LabelWidget> pLblBefore = mainLabel();
    expect(choose("en"), "chose English again");
    expect(!pLblBefore.isNull() && mainLabel() == pLblBefore.data(), "choosing the same language does not rebuild");
    expect(!pDlg.isNull() && pDlg->isVisible(), "and the dialog stays open");
    expect(pMem->count(QStringLiteral("界面/语言选择")) == 2, "and nothing more is audited", QString::number(pMem->count(QStringLiteral("界面/语言选择"))));
    {   // 20261019 ZJH 评审 B-G4（R7）：换文档、换角色——界面文字语言不变
        pWin->setUiDoc(i18nDoc());
        pump(300);
        PermGuard::instance().login(QStringLiteral("eng2"), Role::Engineer);
        pump(300);
        expect(pWin->uiLanguage() == QStringLiteral("en") && mainLabel() && mainLabel()->text() == QStringLiteral("Yield"), "a new document or role keeps the screen text language",
               mainLabel() ? mainLabel()->text() : QString());
        PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
        pump(300);
        if (DialogButtonWidget* pB2 = dialogButtonIn(pHost, "Params")) pB2->button()->click();   // 20261019 ZJH 换文档时对话框已关：再开一次（④ 核换语言关掉它）
        pump(250);
        pDlg = openDialog("Parameters");
        expect(!pDlg.isNull(), "the dialog opens again after the document change");
    }

    // ---- ④ 切回中文：文字回来、设置回 zh、对话框关掉（整批重建，取舍 T3-a）、底栏不说重启 ----
    pWin->setUiLanguage(QStringLiteral("fr"));   // 20261019 ZJH 评审 B-G4：认不出的代码回落缺省（中文）
    pump(300);
    expect(pWin->uiLanguage() == QStringLiteral("zh"), "an unknown code falls back to Chinese", pWin->uiLanguage());
    expect(mainLabel() && mainLabel()->text() == QStringLiteral("良率"), "back to the source text", mainLabel() ? mainLabel()->text() : QString());
    expect(tabs() && tabs()->tabBar()->tabText(0) == QStringLiteral("参数"), "and the source tab names");
    expect(AppSettings::language() == QStringLiteral("zh"), "the setting is back to zh", AppSettings::language());
    expect(pDlg.isNull() || !pDlg->isVisible(), "switching closes open dialogs (ruling T3-a)");
    expect(pFooter && !pFooter->hintText().contains(QStringLiteral("下次启动")), "switching back to the installed language does not ask for a restart", pFooter ? pFooter->hintText() : QString());

    // ---- ⑤ 设计页：翻译组改控件译文与视图名译文、导出 / 导入、100% 档位 ----
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261019 ZJH 调机态
    pump(300);
    auto* pLog = new SaveLog();
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(300);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return 1;
    UiEditSession* pSession = pPage->session();
    UiPropertyPanel* pProps = pPage->properties();
    pSession->selectOnly({QStringLiteral("label#1")});
    pProps->syncFromSession();
    pump(100);
    auto* pTrEdit = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("tr:en:text")));
    expect(pTrEdit && pTrEdit->text() == QStringLiteral("Yield") && pTrEdit->placeholderText() == QStringLiteral("良率"), "the translation row shows the translation with the source as placeholder",
           pTrEdit ? pTrEdit->text() + QStringLiteral(" / ") + pTrEdit->placeholderText() : QString());
    if (pTrEdit) {
        pTrEdit->setFocus();
        pTrEdit->setText(QStringLiteral("Yield rate"));
        emit pTrEdit->editingFinished();
    }
    pump(100);
    expect(uiTranslation(pSession->currentView().find(QStringLiteral("label#1"))->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield rate"),
           "editing the translation row writes the translation");
    expect(pProps->editorFor(QStringLiteral("tr:en:color")) == nullptr, "colors have no translation row");
    pSession->setProp(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("合格率"));   // 20261019 ZJH 评审 B-G8：源文字改了占位字跟着换
    pProps->syncFromSession();
    pump(50);
    pTrEdit = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("tr:en:text")));
    expect(pTrEdit && pTrEdit->placeholderText() == QStringLiteral("合格率"), "the placeholder follows the source text", pTrEdit ? pTrEdit->placeholderText() : QString());
    {   // 20261019 ZJH 评审 B-G8：函数图五行文字属性各一行译文、行名「标题（English）」、没有源语言那一行
        pSession->selectOnly({QStringLiteral("functionPlot#1")});
        pProps->syncFromSession();
        pump(100);
        int nRows = 0;
        for (const char* sz : {"title", "xLabel", "yLabel", "lowerLabel", "upperLabel"}) nRows += pProps->editorFor(QStringLiteral("tr:en:") + QLatin1String(sz)) ? 1 : 0;
        expect(nRows == 5 && pProps->editorFor(QStringLiteral("tr:zh:title")) == nullptr, "a plot has five translation rows and none for the source language", QString::number(nRows));
        bool bTitleRow = false;
        auto* pTree = pProps->findChild<QTreeWidget*>();
        for (QTreeWidgetItemIterator it(pTree); *it; ++it) bTitleRow = bTitleRow || (*it)->text(0) == QStringLiteral("标题（English）");
        expect(bTitleRow, "the row is named after the property and the language");
        pSession->selectOnly({QStringLiteral("label#1")});
        pProps->syncFromSession();
        pump(100);
    }
    pSession->clearSelection();
    pProps->syncFromSession();
    pump(100);
    auto* pNameTr = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("viewtr:en")));
    expect(pNameTr && pNameTr->text() == QStringLiteral("Main") && pNameTr->placeholderText() == QStringLiteral("主画面"), "the view properties have a translated name row");
    if (pNameTr) {
        pNameTr->setFocus();
        pNameTr->setText(QStringLiteral("Home"));
        emit pNameTr->editingFinished();
    }
    pump(100);
    expect(pSession->currentView().mapNames.value(QStringLiteral("en")) == QStringLiteral("Home"), "editing it writes the view name translation");
    pWin->activateWindow();   // 20261019 ZJH 评审 B-G10：下面要焦点——打了不交的字，导出时先交
    pump(50);
    pNameTr = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("viewtr:en")));
    if (pNameTr) {
        pNameTr->setFocus();
        pump(30);
        pNameTr->setText(QStringLiteral("Home page"));   // 20261019 ZJH 打了、没回车
    }
    {   // 20261019 ZJH 表格单元格的译文在单元格编辑器下面一行（跟着选中的格子；没写文字的格灰；翻译组里不列单元格）
        UiDoc dT = i18nDoc();
        QVariantMap mT = uiDefaultProps(QStringLiteral("table"));
        mT.insert(QStringLiteral("rows"), 2);
        mT.insert(QStringLiteral("cols"), 2);
        mT.insert(QStringLiteral("cells"), QVariantList{QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("长度")}},
                                                       QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("宽度")}},   // 20261019 ZJH 评审 B-G5：不在对角线上
                                                       QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 1}, {QStringLiteral("text"), QStringLiteral("高度")}, {QStringLiteral("expose"), QStringLiteral("计数")}}});   // 20261019 ZJH 评审 B-D1
        dT.vecViews[0].vecWidgets.removeIf([](const UiWidget& x) { return x.strId == QLatin1String("table#1"); });   // 20261019 ZJH 文档里已有一张：换成这一张
        dT.vecViews[0].vecWidgets << UiWidget{QStringLiteral("table#1"), QStringLiteral("table"), QRect(650, 20, 360, 100), uiNormalizeProps(QStringLiteral("table"), mT)};
        auto* pSessT = new UiEditSession(dT);   // 20261019 ZJH 不释放（面板一直拿着它）
        auto* pPropsT = new UiPropertyPanel;   // 20261019 ZJH 顶层（不释放、不 show）
        pPropsT->setSession(pSessT);
        pSessT->selectOnly({QStringLiteral("table#1")});
        pPropsT->syncFromSession();
        pump(50);
        QWidget* pCells = pPropsT->editorFor(QStringLiteral("prop:cells"));
        auto* pGridC = pCells ? pCells->findChild<QTableWidget*>(QStringLiteral("cellsGrid")) : nullptr;
        auto* pTrC = pCells ? pCells->findChild<QLineEdit*>(QStringLiteral("cellTr:en")) : nullptr;
        expect(pGridC && pTrC, "the cells editor has a translation row");
        if (pGridC && pTrC) {
            pGridC->setCurrentCell(0, 0);
            pump(30);
            expect(pTrC->isEnabled() && pTrC->placeholderText() == QStringLiteral("长度"), "the row shows the cell text as placeholder", pTrC->placeholderText());
            pTrC->setText(QStringLiteral("Length"));
            emit pTrC->editingFinished();
            pump(50);
            expect(uiTranslation(pSessT->currentView().find(QStringLiteral("table#1"))->mapProps, QStringLiteral("en"), QStringLiteral("cells:0,0")) == QStringLiteral("Length"),
                   "editing it writes the cell translation");
            pGridC->setCurrentCell(1, 1);
            pump(30);
            expect(!pTrC->isEnabled() && pTrC->text().isEmpty(), "a cell without text has nothing to translate");
            pGridC->setCurrentCell(0, 0);
            pump(30);
            expect(pTrC->text() == QStringLiteral("Length"), "going back shows its translation", pTrC->text());
            pGridC->setCurrentCell(1, 0);   // 20261019 ZJH 评审 B-G5：（1,0）——行列写反就落到（0,1）
            pump(30);
            expect(pTrC->isEnabled() && pTrC->placeholderText() == QStringLiteral("宽度"), "row 1 column 0 is that cell", pTrC->placeholderText());
            pTrC->setText(QStringLiteral("Width"));
            emit pTrC->editingFinished();
            pump(50);
            expect(uiTranslation(pSessT->currentView().find(QStringLiteral("table#1"))->mapProps, QStringLiteral("en"), QStringLiteral("cells:1,0")) == QStringLiteral("Width"),
                   "and its translation goes to that cell");
            pSessT->setTranslation(QStringLiteral("table#1"), QStringLiteral("cells:1,0"), QStringLiteral("en"), QStringLiteral("Width2"));   // 20261019 ZJH 别处改了（撤销 / 导入）
            pPropsT->syncFromSession();   // 20261019 ZJH 不强制的刷新
            pump(30);
            expect(pTrC->text() == QStringLiteral("Width2"), "a refresh shows a translation changed elsewhere", pTrC->text());
            pGridC->setCurrentCell(0, 1);   // 20261019 ZJH 评审 B-D1：连了开放项的格（运行时显示值）——不可翻
            pump(30);
            expect(!pTrC->isEnabled(), "a cell bound to an expose has nothing to translate");
        }
        expect(pPropsT->editorFor(QStringLiteral("tr:en:cells:0,0")) == nullptr, "cells are not listed in the translation group");
    }
    // 20261019 ZJH 导出：钩子给路径，写出来的是 .ts、带刚改的译文
    const QString strTs = strRoot + QStringLiteral("/Frontend@_en.ts");
    QString strSuggested;   // 20261019 ZJH 页面建议的文件名
    UiDesignerPage::setTsFilePickerForTests([&strSuggested, strTs](QWidget*, bool, const QString& strSug) { strSuggested = strSug; return strTs; });
    if (QToolButton* pExp = toolButton(pPage, QStringLiteral("导出翻译…"))) pExp->click();
    pump(100);
    QFile fTs(strTs);
    expect(fTs.open(QIODevice::ReadOnly), "the ts file is written", pPage->statusText());
    const QString strXml = QString::fromUtf8(fTs.readAll());
    fTs.close();
    expect(strSuggested.endsWith(QStringLiteral("Frontend@_en.ts")), "the suggested name follows MERLIC", strSuggested);
    expect(strXml.contains(QStringLiteral("<translation>Yield rate</translation>")) && strXml.contains(QStringLiteral("<translation>Home page</translation>")),
           "the export carries the translations, including one typed but not yet entered", strXml.left(400));
    // 20261019 ZJH 导入：改一条译文再读回，一步撤销
    QString strXml2 = strXml;
    strXml2.replace(QStringLiteral("<translation>Yield rate</translation>"), QStringLiteral("<translation>Pass rate</translation>"));
    expect(fTs.open(QIODevice::WriteOnly | QIODevice::Truncate) && fTs.write(strXml2.toUtf8()) > 0, "rewrote the ts file");
    fTs.close();
    pSession->selectOnly({QStringLiteral("label#1")});   // 20261019 ZJH Q14g 变异 C13：先选中标签（导入后看面板自己跟上）
    pProps->syncFromSession();
    pump(800);   // 20261019 ZJH 导出时交值排的存盘先落地（别让它冒充导入的那一次）
    const int nSavedBefore = pPage->savedChangeCount();   // 20261019 ZJH 导入前存到第几次
    if (QToolButton* pImp = toolButton(pPage, QStringLiteral("导入翻译…"))) pImp->click();
    pump(100);
    expect(uiTranslation(pSession->currentView().find(QStringLiteral("label#1"))->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Pass rate"),
           "importing writes the translations back", pPage->statusText());
    expect(pPage->statusText().contains(QStringLiteral("导入")), "the status line counts the import", pPage->statusText());
    {   // 20261019 ZJH 评审 B-G10：导入后属性面板自己跟上（不手动刷）、排一次存盘
        pump(800);   // 20261019 ZJH 停手 0.5 s 存
        auto* pTrNow = qobject_cast<QLineEdit*>(pProps->editorFor(QStringLiteral("tr:en:text")));
        expect(pTrNow && pTrNow->text() == QStringLiteral("Pass rate"), "the translation row shows the imported text", pTrNow ? pTrNow->text() : QString());
        expect(pPage->savedChangeCount() > nSavedBefore, "the import is saved", QString::number(pPage->savedChangeCount()));
    }
    pPage->undo();
    pump(50);
    {   // 20261019 ZJH 评审 A-I1：导出之后改了标签的字——再导入这一条不套、状态行说原文改过
        pSession->setProp(QStringLiteral("label#1"), QStringLiteral("text"), QStringLiteral("不良数"));
        pump(50);
        if (QToolButton* pImp = toolButton(pPage, QStringLiteral("导入翻译…"))) pImp->click();
        pump(100);
        expect(uiTranslation(pSession->currentView().find(QStringLiteral("label#1"))->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield rate"),
               "a stale translation is not applied");
        expect(pPage->statusText().contains(QStringLiteral("改过")), "the status line says the source changed", pPage->statusText());
        pPage->undo();   // 20261019 ZJH 撤销改字（这次导入没写进东西：没有撤销步）
        pump(50);
    }
    expect(uiTranslation(pSession->currentView().find(QStringLiteral("label#1"))->mapProps, QStringLiteral("en"), QStringLiteral("text")) == QStringLiteral("Yield rate"),
           "the import is one undo step");
    // 20261019 ZJH 不是 .ts：拒并说原因、文档不动
    expect(fTs.open(QIODevice::WriteOnly | QIODevice::Truncate) && fTs.write("<html/>") > 0, "wrote a non-ts file");
    fTs.close();
    const UiDoc docBefore = pSession->doc();
    if (QToolButton* pImp = toolButton(pPage, QStringLiteral("导入翻译…"))) pImp->click();
    pump(100);
    expect(pSession->doc() == docBefore && pPage->statusText().contains(QStringLiteral(".ts")), "a file that is not ts is refused", pPage->statusText());
    UiDesignerPage::setTsFilePickerForTests({});
    // 20261019 ZJH 100%：1:1、比窗口大出滚动条、点选位置对；Ctrl+0 回到适应窗口
    UiDesignCanvas* pCanvas = pPage->canvas();
    pWin->resize(1000, 700);   // 20261019 ZJH 窗口比工作区（1200 × 800）小
    pump(200);
    const double dFit = pCanvas->scale();
    expect(dFit < 1.0, "fit-to-window shrinks the workspace", QString::number(dFit));
    QToolButton* pZoom = toolButton(pPage, QStringLiteral("100%"));
    expect(pZoom && pZoom->isCheckable() && !pZoom->isChecked(), "the toolbar has a 100% toggle");
    if (pZoom) pZoom->click();
    pump(200);
    expect(pCanvas->actualSize() && pCanvas->scale() == 1.0, "100% draws the workspace one to one", QString::number(pCanvas->scale()));
    expect(pCanvas->width() >= 1200 + 16 && pCanvas->height() >= 800 + 16, "the workspace grows past the window", QStringLiteral("%1x%2").arg(pCanvas->width()).arg(pCanvas->height()));
    auto* pScroll = qobject_cast<QScrollArea*>(pCanvas->parentWidget() ? pCanvas->parentWidget()->parentWidget() : nullptr);
    expect(pScroll && pScroll->horizontalScrollBar()->maximum() > 0, "and the scroll area scrolls");
    pSession->clearSelection();
    clickAt(pCanvas, QPoint(30, 30));   // 20261019 ZJH 标签里的一点（设计坐标）
    pump(50);
    expect(pSession->selection() == QStringList{QStringLiteral("label#1")}, "clicking at 100% picks the widget under the point", pSession->selection().join(QLatin1Char(',')));
    pCanvas->setFocus();
    sendKey(pCanvas, Qt::Key_0, Qt::ControlModifier);
    pump(200);
    expect(!pCanvas->actualSize() && pCanvas->scale() < 1.0 && pZoom && !pZoom->isChecked(), "Ctrl+0 goes back to fit and the toggle follows", QString::number(pCanvas->scale()));
    sendKey(pCanvas, Qt::Key_0, Qt::ControlModifier);
    pump(200);
    expect(pCanvas->actualSize() && pZoom && pZoom->isChecked(), "Ctrl+0 again goes to 100%");
    pSession->setViewSize(QSize(1500, 800));   // 20261019 ZJH 评审 B-G3：100% 下改工作区尺寸——下限跟着撑
    pCanvas->syncFromSession();
    pump(100);
    expect(pCanvas->width() >= 1500 + 16, "at 100% the workspace follows a new view width", QString::number(pCanvas->width()));
    auto* pPrevLang = qobject_cast<LanguageSelectWidget*>(pCanvas->previewOf(QStringLiteral("languageSelect#1")));   // 20261019 ZJH 评审 B-G9：预览是语言选择本身
    expect(pPrevLang && pPrevLang->currentLanguage() == quartz::ui::i18n::current(), "the designer previews the language select with the installed language");
    pWin->closeUiDesigner();   // 20261019 ZJH 评审 A-M1 / B-G3：关页再开——回到适应窗口
    pump(200);
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(300);
    expect(pPage->canvas() && !pPage->canvas()->actualSize() && pZoom && !pZoom->isChecked(), "reopening the designer goes back to fit-to-window");
    {   // 20261019 ZJH 评审 A-S1：文件框开着时页被关了（闲置降权 / 换型）——回来不动（不闪退、不写文件），三颗按钮跟着灰
        const QString strLate = strRoot + QStringLiteral("/late.ts");
        UiDesignerPage::setTsFilePickerForTests([pWin, strLate](QWidget*, bool, const QString&) { pWin->closeUiDesigner(); return strLate; });
        if (QToolButton* pExp = toolButton(pPage, QStringLiteral("导出翻译…"))) pExp->click();
        pump(100);
        expect(!QFile::exists(strLate), "a page closed while the file dialog was open writes nothing");
        expect(pZoom && !pZoom->isEnabled() && toolButton(pPage, QStringLiteral("导出翻译…")) && !toolButton(pPage, QStringLiteral("导出翻译…"))->isEnabled(),
               "and its translation and zoom buttons are grey");
        UiDesignerPage::setTsFilePickerForTests({});
    }
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================ Q14e 场景 dataviz（用上面 Q14c 的假算子与造值函数）

// 20261019 ZJH 数据可视化的文档：主视图（背景色 + 背景图）= 表格 + 两张函数图 + 两个图片框（一个找不到）+ 开「明细」的对话框按钮；明细（背景色）= 一个标签
UiDoc datavizDoc(const QString& strImg) {
    UiDoc doc;
    UiView v1;
    v1.strId = QStringLiteral("view1");
    v1.strName = QStringLiteral("数据");
    v1.strBg = QStringLiteral("#203040");
    v1.strBgImage = strImg;
    v1.ptBgOffset = QPoint(100, 410);   // 20261019 ZJH 评审 B-G15：背景图放在没有控件的空白处（预览取像素看得到它）
    QVariantMap mapTable = uiDefaultProps(QStringLiteral("table"));
    mapTable.insert(QStringLiteral("rows"), 2);
    mapTable.insert(QStringLiteral("cols"), 5);
    mapTable.insert(QStringLiteral("decimals"), 3);   // 20261019 ZJH 评审 B 变异 28：小数位按属性
    mapTable.insert(QStringLiteral("cells"), QVariantList{
        QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("项目")}},
        QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 1}, {QStringLiteral("text"), QStringLiteral("计数")}},
        QVariantMap{{QStringLiteral("r"), 0}, {QStringLiteral("c"), 2}, {QStringLiteral("expose"), QStringLiteral("模式")}},   // 20261019 ZJH 评审 B-G2：选项型参数显示选项文字
        QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 0}, {QStringLiteral("text"), QStringLiteral("值")}},
        QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 1}, {QStringLiteral("expose"), QStringLiteral("计数")}},
        QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 2}, {QStringLiteral("expose"), QStringLiteral("分数")}},
        QVariantMap{{QStringLiteral("r"), 1}, {QStringLiteral("c"), 3}, {QStringLiteral("expose"), QStringLiteral("距离")}}});
    QVariantMap mapHist = uiDefaultProps(QStringLiteral("functionPlot"));
    mapHist.insert(QStringLiteral("curve1"), QStringLiteral("分数"));
    mapHist.insert(QStringLiteral("count"), 10);
    QVariantMap mapVals = uiDefaultProps(QStringLiteral("functionPlot"));
    mapVals.insert(QStringLiteral("curve1"), QStringLiteral("距离"));
    mapVals.insert(QStringLiteral("curve2"), QStringLiteral("分数"));
    mapVals.insert(QStringLiteral("curve3"), QStringLiteral("模式"));   // 20261019 ZJH Q14e 变异 R17：连了参数（设计页下拉不列；手改的文档才有。计数锁着，先报锁定）
    mapVals.insert(QStringLiteral("source"), QStringLiteral("values"));
    QVariantMap mapPic = uiDefaultProps(QStringLiteral("pictureBox"));
    mapPic.insert(QStringLiteral("image"), strImg);
    QVariantMap mapMiss = uiDefaultProps(QStringLiteral("pictureBox"));
    mapMiss.insert(QStringLiteral("image"), QStringLiteral("assets/ui/nope.png"));
    QVariantMap mapBtn = uiDefaultProps(QStringLiteral("dialogButton"));
    mapBtn.insert(QStringLiteral("text"), QStringLiteral("明细"));
    mapBtn.insert(QStringLiteral("target"), QStringLiteral("view2"));
    v1.vecWidgets << UiWidget{QStringLiteral("table#1"), QStringLiteral("table"), QRect(0, 0, 700, 100), mapTable}
                  << UiWidget{QStringLiteral("functionPlot#1"), QStringLiteral("functionPlot"), QRect(0, 150, 500, 250), mapHist}
                  << UiWidget{QStringLiteral("functionPlot#2"), QStringLiteral("functionPlot"), QRect(520, 150, 500, 250), mapVals}
                  << UiWidget{QStringLiteral("pictureBox#1"), QStringLiteral("pictureBox"), QRect(0, 450, 150, 150), mapPic}
                  << UiWidget{QStringLiteral("pictureBox#2"), QStringLiteral("pictureBox"), QRect(200, 450, 150, 150), mapMiss}
                  << UiWidget{QStringLiteral("dialogButton#1"), QStringLiteral("dialogButton"), QRect(400, 450, 150, 50), mapBtn};
    QVariantMap mapTabs = uiDefaultProps(QStringLiteral("tabView"));   // 20261019 ZJH 评审 B-G1：选项卡（空页 + 趋势页）
    mapTabs.insert(QStringLiteral("views"), QStringList({QStringLiteral("view4"), QStringLiteral("view3")}));
    v1.vecWidgets << UiWidget{QStringLiteral("tabView#1"), QStringLiteral("tabView"), QRect(560, 420, 600, 360), mapTabs};
    UiView v2;
    v2.strId = QStringLiteral("view2");
    v2.strName = QStringLiteral("明细");
    v2.sz = QSize(400, 300);
    v2.strBg = QStringLiteral("#405060");
    QVariantMap mapLbl = uiDefaultProps(QStringLiteral("label"));
    mapLbl.insert(QStringLiteral("text"), QStringLiteral("明细页"));
    QVariantMap mapDlgPlot = uiDefaultProps(QStringLiteral("functionPlot"));   // 20261019 ZJH 评审 B-G5：对话框里的趋势图（N = 30）
    mapDlgPlot.insert(QStringLiteral("curve1"), QStringLiteral("分数"));
    mapDlgPlot.insert(QStringLiteral("count"), 30);
    v2.vecWidgets << UiWidget{QStringLiteral("label#1"), QStringLiteral("label"), QRect(0, 0, 200, 40), mapLbl}
                  << UiWidget{QStringLiteral("functionPlot#1"), QStringLiteral("functionPlot"), QRect(0, 40, 400, 260), mapDlgPlot};
    UiView v3;   // 20261019 ZJH 趋势页（选项卡第二页）：N = 20 的趋势图
    v3.strId = QStringLiteral("view3");
    v3.strName = QStringLiteral("趋势");
    v3.sz = QSize(600, 330);
    v3.strBg = QStringLiteral("#304050");
    QVariantMap mapPagePlot = uiDefaultProps(QStringLiteral("functionPlot"));
    mapPagePlot.insert(QStringLiteral("curve1"), QStringLiteral("分数"));
    mapPagePlot.insert(QStringLiteral("count"), 20);
    v3.vecWidgets << UiWidget{QStringLiteral("functionPlot#1"), QStringLiteral("functionPlot"), QRect(0, 0, 600, 330), mapPagePlot};
    UiView v4;   // 20261019 ZJH 空页（选项卡第一页）
    v4.strId = QStringLiteral("view4");
    v4.strName = QStringLiteral("空");
    v4.sz = QSize(600, 330);
    doc.vecViews = {v1, v2, v3, v4};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")};
    return doc;   // 20261019 ZJH 返回文档
}

// 20261019 ZJH 一件 S1 的记录：分数（可无效）+ 距离（一串）
RecordView datavizRecord(double dScore, bool bValid, const QVariantList& lstDists) {
    RecordView rv;
    rv.strStation = QStringLiteral("S1");
    rv.bHasFrame = true;
    rv.bOk = true;
    rv.vecExposed << exposedValue("score", QStringLiteral("分数"), qv::ExposeType::Real, QVariant::fromValue(static_cast<float>(dScore)),
                                  bValid ? (qv::exposeflag::kComputed | qv::exposeflag::kValid) : qv::exposeflag::kComputed);
    qv::ExposedValue d = exposedValue("dists", QStringLiteral("距离"), qv::ExposeType::Real, lstDists.value(0), qv::exposeflag::kComputed | qv::exposeflag::kValid | qv::exposeflag::kMulti);
    d.lstValues = lstDists;
    rv.vecExposed << d;
    return rv;
}

// 20261019 ZJH 曲线写成字（失败时看得清）
QString curveText(const QVector<double>& vec) {
    QStringList lst;
    for (double d : vec) lst << (std::isnan(d) ? QStringLiteral("x") : QString::number(d));
    return lst.join(QLatin1Char(','));
}

// 20261019 ZJH 场景 dataviz（Q14e）
int scenarioDataViz(const QString& strRoot) {
    Q_UNUSED(strRoot);
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    QString strErr;
    pRig->registry.registerTool(QStringLiteral("ExpoUi"), [] { return std::unique_ptr<quartz::abi::ITool>(new ExposeUiTool); }, &strErr);
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    {   // 20261019 ZJH S1 加一个假算子节点：开放计数（参数）、分数、距离（结果）
        qv::FlowNode node;
        node.strName = QStringLiteral("测");
        node.strType = QStringLiteral("ExpoUi");
        node.params.set(QStringLiteral("count"), 42);
        qv::writeNodeExposes(node, {exposeItem(qv::ExposeKind::Param, "count", QStringLiteral("计数"), qv::ExposeType::DInt, 0),
                                    exposeItem(qv::ExposeKind::Result, "score", QStringLiteral("分数"), qv::ExposeType::Real, 0),
                                    exposeItem(qv::ExposeKind::Result, "dists", QStringLiteral("距离"), qv::ExposeType::Real, 1),
                                    exposeItem(qv::ExposeKind::Param, "mode", QStringLiteral("模式"), qv::ExposeType::DInt, 1)});
        node.extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{QStringLiteral("count")});   // 20261019 ZJH 评审 A-I1 / B-G2：计数锁定——表格照样显示
        pRig->sol.stations[0].flow.nodes.push_back(node);
    }
    // 20261019 ZJH 造一张 80 × 40 的图、拷进方案资产目录（同设计页选图）
    QTemporaryDir tmp;
    QImage img(80, 40, QImage::Format_RGB32);
    img.fill(Qt::green);
    const QString strSrc = tmp.filePath(QStringLiteral("logo.png"));
    expect(img.save(strSrc, "PNG"), "made a png");
    QString strWhyImg;
    const QString strImg = uiImportImage(strSrc, QStringLiteral("assets"), quartz::foundation::Paths::recipes(), &strWhyImg);
    expect(!strImg.isEmpty(), "imported the png", strWhyImg);
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pWin->setUiDoc(datavizDoc(strImg));
    pump(300);

    // ---- ① 表格：表头与固定文字、参数值、结果还没跑过 ----
    auto* pTable = pHost->findChild<TableWidget*>();
    expect(pTable != nullptr, "the table is built");
    if (!pTable) return 1;
    expect(pTable->shownAt(0, 0).strText == QStringLiteral("项目") && pTable->shownAt(1, 0).strText == QStringLiteral("值"), "fixed texts are shown");
    expect(pTable->shownAt(1, 1).strText == QStringLiteral("42 ms") && pTable->shownAt(1, 1).bValue, "a locked parameter cell still shows the solution value with its unit (review A-I1)",
           pTable->shownAt(1, 1).strText);
    expect(pTable->shownAt(0, 2).strText == QStringLiteral("一"), "an option parameter shows the option text (review B-D3)", pTable->shownAt(0, 2).strText);
    expect(pTable->shownAt(1, 2).strText == QStringLiteral("—") && pTable->shownAt(1, 2).strTip.contains(QStringLiteral("还没跑过")), "a result cell before any part shows a dash and says why",
           pTable->shownAt(1, 2).strTip);
    // ---- ② 来一件：分数按两位小数、距离多值往右铺、截掉的说一声 ----
    pWin->onFlushed(QStringLiteral("S1"), datavizRecord(0.875, true, {1.0, 2.0, 3.0, 4.0, 5.0}), StationCounters());
    pump(80);
    expect(pTable->shownAt(1, 2).strText == QStringLiteral("0.875"), "a result cell shows the latest part with the decimals", pTable->shownAt(1, 2).strText);
    expect(pTable->shownAt(1, 3).strText == QStringLiteral("1.000") && pTable->shownAt(1, 4).strText == QStringLiteral("2.000"), "multi-values spill to the right",
           pTable->shownAt(1, 4).strText);
    expect(pTable->shownAt(1, 4).strTip.startsWith(QStringLiteral("2.000\n")), "a value cell's tooltip starts with the full value (review B-D12)", pTable->shownAt(1, 4).strTip);
    expect(pTable->shownAt(1, 3).strTip.contains(QStringLiteral("还有 3 个没显示")), "the cut values are reported", pTable->shownAt(1, 3).strTip);
    pRig->sol.stations[0].flow.nodes[0].params.set(QStringLiteral("count"), 7);   // 20261019 ZJH 别处改了参数
    pWin->refreshParams();
    pump(30);
    expect(pTable->shownAt(1, 1).strText == QStringLiteral("7 ms"), "a parameter cell follows the solution", pTable->shownAt(1, 1).strText);

    // ---- ③ 函数图「本件的多个值」：距离那一串、分数一个点 ----
    FunctionPlotWidget* pHist = nullptr;   // 20261019 ZJH 最近 N 件
    FunctionPlotWidget* pVals = nullptr;   // 20261019 ZJH 本件的多个值
    for (FunctionPlotWidget* p : pHost->findChildren<FunctionPlotWidget*>(QString(), Qt::FindDirectChildrenOnly)) (p->source() == FunctionPlotWidget::Source::History ? pHist : pVals) = p;   // 20261019 ZJH 选项卡页里那张不算
    expect(pHist && pVals, "both plots are built");
    if (!pHist || !pVals) return 1;
    expect(pVals->series().value(0) == QVector<double>({1, 2, 3, 4, 5}), "the values plot draws the list of the latest part", curveText(pVals->series().value(0)));
    expect(pVals->series().value(1).size() == 1 && pVals->legendShown(), "a single value is one point; two curves show a legend");
    expect(!pHist->legendShown(), "one curve shows no legend");
    expect(pVals->series().value(2).isEmpty() && pVals->toolTip().contains(QStringLiteral("「模式」不是数值结果")), "a curve bound to a parameter is not drawn and the tip says why (review B-D7)",
           pVals->toolTip());
    {   // 20261019 ZJH 评审 A-I6 / B-G19：首值转不了（整项没有有效位）——整串照样显示，转不了的那个断线 / 「—」
        RecordView rv = datavizRecord(0.5, true, {});
        qv::ExposedValue d = exposedValue("dists", QStringLiteral("距离"), qv::ExposeType::Real, QVariant(), qv::exposeflag::kComputed | qv::exposeflag::kNotConvertible | qv::exposeflag::kMulti);
        d.lstValues = {QVariant(), 2.0f, 3.0f};
        rv.vecExposed[1] = d;
        pWin->onFlushed(QStringLiteral("S1"), rv, StationCounters());
        pump(80);
        const QVector<double> vecV = pVals->series().value(0);
        expect(vecV.size() == 3 && std::isnan(vecV.at(0)) && vecV.at(1) == 2, "a list whose first value failed still plots, with a gap", curveText(vecV));
        expect(pTable->shownAt(1, 3).strText == QStringLiteral("—") && pTable->shownAt(1, 4).strText == QStringLiteral("2.000"), "and the table shows the rest",
               pTable->shownAt(1, 4).strText);
    }
    // ---- ④ 函数图「最近 N 件」：全速记录逐件进、无效断线、只留最新 N；节流后的那条路不记 ----
    expect(pWin->trendStore().registeredCount() == 1, "the history plot registers its result", QString::number(pWin->trendStore().registeredCount()));
    for (int i = 1; i <= 12; ++i) pWin->noteTrendRecord(datavizRecord(i, i != 11, {}));   // 20261019 ZJH 12 件，第 11 件无效
    pump(250);   // 20261019 ZJH 合并重画（100 ms）
    const QVector<double> vecHist = pHist->series().value(0);
    expect(vecHist.size() == 10 && vecHist.first() == 3 && std::isnan(vecHist.at(8)) && vecHist.last() == 12, "the history plot keeps the newest N parts with a gap for the invalid one",
           curveText(vecHist));
    pWin->onFlushed(QStringLiteral("S1"), datavizRecord(99, true, {}), StationCounters());   // 20261019 ZJH 节流那条路：不进趋势
    pump(250);
    expect(pHist->series().value(0).last() == 12, "the throttled feed does not add trend points", curveText(pHist->series().value(0)));
    expect(pHist->range().dMin < 3 && pHist->range().dMax > 12, "the auto range covers the data");
    // ---- ④b 评审 A-I3 / B-G1 / G19 / G10：选项卡第二页的趋势图藏着时没画，切过去按缓存画（停线也看得到）；各取各的 N；页宿主画页视图的背景 ----
    auto* pTabs = pHost->findChild<TabViewWidget*>(QString(), Qt::FindDirectChildrenOnly);
    QWidget* pTrendPage = pTabs ? pTabs->pageHost(QStringLiteral("view3")) : nullptr;
    auto* pPagePlot = pTrendPage ? pTrendPage->findChild<FunctionPlotWidget*>() : nullptr;
    expect(pPagePlot && pPagePlot->series().value(0).isEmpty(), "a trend plot on a hidden page is not drawn yet");
    if (pTabs) pTabs->tabBar()->setCurrentIndex(1);   // 20261019 ZJH 用户点第二个页签
    pump(30);
    expect(pPagePlot && pPagePlot->series().value(0).size() == 12, "switching to the page draws its trend from the store (own N = 20)",
           pPagePlot ? curveText(pPagePlot->series().value(0)) : QString());
    auto* pPageBack = pTrendPage ? pTrendPage->findChild<ViewBackdrop*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    expect(pPageBack && pPageBack->color() == QStringLiteral("#304050"), "a tab page paints its view background");
    // ---- ④c 评审 B-G18：连续来件（每 50 ms 一件）时也按 100 ms 画（定时器不被每件重启）----
    QSet<double> setSeen;   // 20261019 ZJH 来件途中画出来的最后一个值
    for (int i = 0; i < 12; ++i) {
        pWin->noteTrendRecord(datavizRecord(100 + i, true, {}));
        pump(50);
        if (!pHist->series().value(0).isEmpty()) setSeen.insert(pHist->series().value(0).last());
    }
    expect(setSeen.size() >= 3, "the trend is redrawn while parts keep coming", QString::number(setSeen.size()));
    // ---- ④d 评审 B-G5：对话框里的趋势图也登记（N = 30）；关掉之后登记回到 20、缓存截到 20 ----
    if (DialogButtonWidget* pOpenD = dialogButtonIn(pHost, "明细")) pOpenD->button()->click();
    pump(250);
    for (int i = 0; i < 25; ++i) pWin->noteTrendRecord(datavizRecord(200 + i, true, {}));
    pump(250);
    ViewLayer* pDlgT = openDialog("明细");
    auto* pDlgPlot = pDlgT ? pDlgT->host()->findChild<FunctionPlotWidget*>() : nullptr;
    expect(pDlgPlot && pDlgPlot->series().value(0).size() == 30 && pHist->series().value(0).size() == 10, "each plot takes its own N from one store (dialog 30, main 10)",
           pDlgPlot ? QString::number(pDlgPlot->series().value(0).size()) : QString());
    if (pDlgT) pDlgT->backButton()->click();   // 20261027 ZJH P2-h6：「‹ 返回」
    pump(250);
    // 20261028 ZJH 评审 4：主画面被层盖住时趋势图不重画——回到主画面之后再核它取的是自己的 N
    expect(pHist->series().value(0).size() == 10, "back on the main screen its plot keeps its own N (10)", QString::number(pHist->series().value(0).size()));
    pump(250);
    expect(pWin->trendStore().series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("score")).size() == 20, "closing the dialog re-registers and trims the store (review B-D5)",
           QString::number(pWin->trendStore().series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("score")).size()));
    // ---- ④e 评审 B-G4：换型 / 重铺清掉趋势（登记留着），再来一件只有一个点 ----
    pWin->reloadStations();
    pump(250);
    expect(pWin->trendStore().series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("score")).isEmpty() && pWin->trendStore().registeredCount() == 1,
           "reloading the stations clears the trend but keeps the registration");
    pWin->noteTrendRecord(datavizRecord(5, true, {}));
    expect(pWin->trendStore().series(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("score")).size() == 1, "and the next part starts a new trend");
    {   // 20261019 ZJH Q14e 变异 R16（评审 A-I2）：流程整段替换、节点改了名——趋势按新节点重登，改名后来的件照样记
        pRig->sol.stations[0].flow.nodes[0].strName = QStringLiteral("测二");
        pWin->onFlowChanged(QStringLiteral("S1"));
        RecordView rvRenamed = datavizRecord(6, true, {});
        for (qv::ExposedValue& e : rvRenamed.vecExposed) e.strNode = QStringLiteral("测二");   // 20261019 ZJH 新流程出的件带新节点名
        pWin->noteTrendRecord(rvRenamed);
        expect(pWin->trendStore().series(QStringLiteral("S1"), QStringLiteral("测二"), QStringLiteral("score")).size() == 1, "after the node is renamed the trend follows the new node",
               QString::number(pWin->trendStore().series(QStringLiteral("S1"), QStringLiteral("测二"), QStringLiteral("score")).size()));
        pRig->sol.stations[0].flow.nodes[0].strName = QStringLiteral("测");
        pWin->onFlowChanged(QStringLiteral("S1"));
        pump(30);
    }
    pTable = pHost->findChild<TableWidget*>();   // 20261019 ZJH 重铺之后实例可能重建：重取
    if (!pTable) return 1;

    // ---- ⑤ 图片框：保持比例居中；找不到的画虚线框、悬停给路径 ----
    PictureBoxWidget* pPic = nullptr;   // 20261019 ZJH 有图的
    PictureBoxWidget* pMiss = nullptr;   // 20261019 ZJH 找不到的
    for (PictureBoxWidget* p : pHost->findChildren<PictureBoxWidget*>()) (p->missing() ? pMiss : pPic) = p;
    expect(pPic && pMiss, "both picture boxes are built");
    if (pPic) {
        const QSize szExp = QSize(80, 40).scaled(pPic->size(), Qt::KeepAspectRatio);
        expect(pPic->imageRect() == QRect(QPoint((pPic->width() - szExp.width()) / 2, (pPic->height() - szExp.height()) / 2), szExp), "keep-aspect pictures are centred",
               rectText(pPic->imageRect()));
    }
    expect(pMiss && pMiss->toolTip().contains(QStringLiteral("nope.png")), "a missing picture names its path", pMiss ? pMiss->toolTip() : QString());
    {   // 20261019 ZJH 评审 B-G9：拉伸 / 原尺寸；没设图的不算找不到
        auto* pFit = new PictureBoxWidget;   // 20261019 ZJH 顶层（不释放）
        pFit->resize(150, 150);
        QVariantMap mapFit = uiDefaultProps(QStringLiteral("pictureBox"));
        mapFit.insert(QStringLiteral("image"), strImg);
        mapFit.insert(QStringLiteral("fit"), QStringLiteral("stretch"));
        pFit->configure(mapFit, quartz::foundation::Paths::recipes());
        expect(pFit->imageRect() == QRect(0, 0, 150, 150), "stretch fills the box", rectText(pFit->imageRect()));
        mapFit.insert(QStringLiteral("fit"), QStringLiteral("original"));
        pFit->configure(mapFit, quartz::foundation::Paths::recipes());
        expect(pFit->imageRect() == QRect(35, 55, 80, 40), "original size is centred", rectText(pFit->imageRect()));
        pFit->resize(40, 20);
        expect(pFit->imageRect() == QRect(-20, -10, 80, 40), "original size larger than the box is centred and clipped", rectText(pFit->imageRect()));
        auto* pNone = new PictureBoxWidget;   // 20261019 ZJH 没设图
        pNone->configure(uiDefaultProps(QStringLiteral("pictureBox")), quartz::foundation::Paths::recipes());
        expect(!pNone->missing() && pNone->imageRect().isEmpty(), "a box without an image is not reported missing");
        // 20261019 ZJH Q14e 变异 W10：先配（文件还没到位 → 找不到），拷到位后同属性再配一次——重读（不停在「找不到」）
        auto* pLate = new PictureBoxWidget;   // 20261019 ZJH 顶层（不释放）
        pLate->resize(150, 150);
        QVariantMap mapLate = uiDefaultProps(QStringLiteral("pictureBox"));
        mapLate.insert(QStringLiteral("image"), QStringLiteral("assets/ui/late.png"));
        const QString strLate = quartz::foundation::Paths::recipes() + QStringLiteral("/assets/ui/late.png");
        QFile::remove(strLate);
        pLate->configure(mapLate, quartz::foundation::Paths::recipes());
        expect(pLate->missing(), "a picture that is not there yet is missing");
        expect(QFile::copy(strSrc, strLate), "the picture arrives later");
        pLate->configure(mapLate, quartz::foundation::Paths::recipes());
        expect(!pLate->missing() && !pLate->imageRect().isEmpty(), "configuring again reads a picture that arrived later");
        QFile::remove(strLate);
    }
    {   // 20261019 ZJH 评审 B-G8：固定量程与边界带（控件层：带里带外像素不同）
        auto* pBand = new FunctionPlotWidget;   // 20261019 ZJH 顶层（不释放）
        pBand->resize(400, 250);
        QVariantMap mapBand = uiDefaultProps(QStringLiteral("functionPlot"));
        mapBand.insert(QStringLiteral("autoY"), false);
        mapBand.insert(QStringLiteral("yMin"), -5.0);
        mapBand.insert(QStringLiteral("yMax"), 5.0);
        mapBand.insert(QStringLiteral("limits"), true);
        mapBand.insert(QStringLiteral("lower"), -1.0);
        mapBand.insert(QStringLiteral("upper"), 1.0);
        pBand->configure(mapBand);
        expect(pBand->range().dMin == -5.0 && pBand->range().dMax == 5.0, "a fixed range uses yMin / yMax");
        const QImage imgBand = pBand->grab().toImage();
        const int x = imgBand.width() / 2 + 7;   // 20261019 ZJH 避开竖网格线
        const QColor colIn = imgBand.pixelColor(x, imgBand.height() / 2 - 12);   // 20261019 ZJH 带里（值约 0.5，不在刻度线上）
        const QColor colOut = imgBand.pixelColor(x, imgBand.height() / 6);   // 20261019 ZJH 带外（值约 3.5）
        expect(colIn != colOut, "the band between the limits is shaded", colIn.name() + QStringLiteral(" ") + colOut.name());
        mapBand.insert(QStringLiteral("autoY"), true);
        mapBand.insert(QStringLiteral("lower"), -40.0);
        pBand->configure(mapBand);
        pBand->setSeries({{0.0, 1.0}});
        expect(pBand->range().dMin < -40.0, "an auto range includes the shown limits");
        // 20261019 ZJH Q14e 变异 W12：本件两个值——横轴刻度只落在整下标上（按 80 px 一格会想要 0.5 的步长：0、0.5、1）
        mapBand.insert(QStringLiteral("source"), QStringLiteral("values"));
        pBand->configure(mapBand);
        pBand->setSeries({{1.0, 2.0}});
        pBand->grab();
        bool bInt = !pBand->xTicks().isEmpty();
        QStringList lstTicks;
        for (double d : pBand->xTicks()) { bInt = bInt && d == std::floor(d); lstTicks << QString::number(d); }
        expect(bInt, "x ticks fall on whole indexes", lstTicks.join(QLatin1Char(',')));
    }

    // ---- ⑥ 视图背景：主窗口画背景色与背景图（随视图比例缩）；调机态藏；对话框里各画各的 ----
    auto* pBack = pHost->findChild<ViewBackdrop*>(QString(), Qt::FindDirectChildrenOnly);
    expect(pBack && pBack->isVisible() && pBack->color() == QStringLiteral("#203040") && pBack->hasImage(), "the main host paints the view background");
    if (pBack) {
        expect(pBack->geometry() == pHost->rect(), "the backdrop covers the host", rectText(pBack->geometry()));
        expect(pBack->imageRect() == uiMapRect(QRect(QPoint(100, 410), QSize(80, 40)), QSize(1200, 800), pHost->size()), "the background image is mapped like the widgets",
               rectText(pBack->imageRect()));
        expect(pHost->children().indexOf(pBack) == 0 || pHost->children().indexOf(pBack) < pHost->children().indexOf(pTable), "the backdrop is under the widgets");
    }
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(250);
    expect(pBack && !pBack->isVisible(), "setup mode does not paint the view background");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(250);
    expect(pBack && pBack->isVisible(), "back in production it is painted again");
    DialogButtonWidget* pOpen = dialogButtonIn(pHost, "明细");
    if (pOpen) pOpen->button()->click();
    pump(250);
    ViewLayer* pDlg = openDialog("明细");
    auto* pDlgBack = pDlg ? pDlg->host()->findChild<ViewBackdrop*>(QString(), Qt::FindDirectChildrenOnly) : nullptr;
    expect(pDlgBack && pDlgBack->color() == QStringLiteral("#405060") && !pDlgBack->hasImage(), "a dialog paints its own view background");
    if (pDlg) pDlg->backButton()->click();   // 20261027 ZJH P2-h6：「‹ 返回」
    pump(200);
    {   // 20261019 ZJH 评审 B-G10：换文档——背景跟着变；运行视图没有背景色与背景图时背景层藏起
        UiDoc dOther = datavizDoc(strImg);
        dOther.vecViews[0].strBg = QStringLiteral("#112233");
        dOther.vecViews[0].ptBgOffset = QPoint(0, 0);
        pWin->setUiDoc(dOther);
        pump(250);
        expect(pBack && pBack->color() == QStringLiteral("#112233") && pBack->imageRect() == uiMapRect(QRect(QPoint(0, 0), QSize(80, 40)), QSize(1200, 800), pHost->size()),
               "a new layout updates the background", pBack ? rectText(pBack->imageRect()) : QString());
        dOther.vecViews[0].strBg.clear();
        dOther.vecViews[0].strBgImage.clear();
        pWin->setUiDoc(dOther);
        pump(250);
        expect(pBack && !pBack->isVisible(), "a view without background colour or image hides the backdrop");
    }

    // ---- ⑦ 设计页：单元格编辑器、选图、背景图、小数编辑器、预览 ----
    {
        UiEditSession session(datavizDoc(strImg));
        auto* pProps = new UiPropertyPanel;   // 20261019 ZJH 顶层属性面板（不释放）
        QString strStatus;   // 20261019 ZJH 状态行最近一句
        QObject::connect(pProps, &UiPropertyPanel::statusMessage, [&strStatus](const QString& s) { strStatus = s; });
        pProps->setCatalog({QStringLiteral("S1"), QStringLiteral("S2")}, {}, uiExposeEntriesOf(pRig->sol, pRig->registry));
        pProps->setSession(&session);
        pProps->show();
        session.selectOnly({QStringLiteral("table#1")});
        pProps->syncFromSession();
        pump(80);
        QWidget* pCellsEd = pProps->editorFor(QStringLiteral("prop:cells"));
        auto* pGrid = pCellsEd ? pCellsEd->findChild<QTableWidget*>(QStringLiteral("cellsGrid")) : nullptr;
        auto* pText = pCellsEd ? pCellsEd->findChild<QLineEdit*>(QStringLiteral("cellText")) : nullptr;
        auto* pExp = pCellsEd ? pCellsEd->findChild<QComboBox*>(QStringLiteral("cellExpose")) : nullptr;
        expect(pGrid && pText && pExp && pGrid->rowCount() == 2 && pGrid->columnCount() == 5, "the cells editor shows the table's rows and columns");
        if (pGrid && pText && pExp) {
            expect(pGrid->item(1, 2) && pGrid->item(1, 2)->text() == QStringLiteral("〈分数〉"), "a bound cell shows the expose name", pGrid->item(1, 2) ? pGrid->item(1, 2)->text() : QString());
            expect(pExp->findData(QStringLiteral("计数")) > 0 && pExp->findData(QStringLiteral("距离")) > 0, "the cell expose list has parameters and results");
            pGrid->setCurrentCell(0, 4);   // 20261019 ZJH 选右上角那格
            pump(30);
            pText->setText(QStringLiteral("备注"));
            emit pText->editingFinished();
            pump(30);
            const QVector<UiTableCell> vecCells = uiTableCellsFromProp(session.currentView().find(QStringLiteral("table#1"))->mapProps.value(QStringLiteral("cells")), 2, 5);
            bool bHas = false;
            for (const UiTableCell& c : vecCells) bHas = bHas || (c.nRow == 0 && c.nCol == 4 && c.strText == QStringLiteral("备注"));
            expect(bHas, "typing in the cell text sets that cell");
            pGrid->setCurrentCell(1, 2);   // 20261019 ZJH 换到分数那格：两行跟着换
            pump(30);
            expect(pText->text().isEmpty() && pExp->currentData().toString() == QStringLiteral("分数"), "switching cells fills the two rows", pExp->currentText());
            // 20261019 ZJH 评审 B-G12：开放项框——选一项交数据、手填交字、「不连」且没文字这一格清掉
            pGrid->setCurrentCell(0, 3);
            pump(30);
            const auto cellAt = [&session](int r, int c) {   // 20261019 ZJH 会话里那一格
                for (const UiTableCell& x : uiTableCellsFromProp(session.currentView().find(QStringLiteral("table#1"))->mapProps.value(QStringLiteral("cells")), 50, 20))
                    if (x.nRow == r && x.nCol == c) return x;
                return UiTableCell{r, c, QString(), QString()};
            };
            const int nScore = pExp->findData(QStringLiteral("分数"));
            pExp->setCurrentIndex(nScore);
            emit pExp->activated(nScore);
            pump(30);
            expect(cellAt(0, 3).strExpose == QStringLiteral("分数"), "choosing an expose binds the cell");
            pExp->setEditText(QStringLiteral("新项"));
            emit pExp->lineEdit()->editingFinished();
            pump(30);
            expect(cellAt(0, 3).strExpose == QStringLiteral("新项"), "a typed expose name is stored as typed", cellAt(0, 3).strExpose);
            pExp->setCurrentIndex(0);   // 20261019 ZJH 「不连」
            emit pExp->activated(0);
            pump(30);
            bool bGone = true;
            for (const UiTableCell& c : uiTableCellsFromProp(session.currentView().find(QStringLiteral("table#1"))->mapProps.value(QStringLiteral("cells")), 50, 20)) bGone = bGone && !(c.nRow == 0 && c.nCol == 3);
            expect(bGone, "no expose and no text removes the cell");
        }
        session.setProp(QStringLiteral("table#1"), QStringLiteral("rows"), 3);
        pProps->syncFromSession();
        pump(50);
        pGrid = pCellsEd ? pCellsEd->findChild<QTableWidget*>(QStringLiteral("cellsGrid")) : nullptr;
        expect(pGrid && pGrid->rowCount() == 3, "the grid follows the row count", pGrid ? QString::number(pGrid->rowCount()) : QString());
        // 20261019 ZJH 选图：钩子给源文件——拷进资产目录、存相对路径；不认的格式说原因
        session.selectOnly({QStringLiteral("pictureBox#2")});
        pProps->syncFromSession();
        pump(50);
        QWidget* pImgEd = pProps->editorFor(QStringLiteral("prop:image"));
        auto* pPick = pImgEd ? pImgEd->findChild<QToolButton*>(QStringLiteral("imagePick")) : nullptr;
        UiPropertyPanel::setImagePickerForTests([strSrc](QWidget*) { return strSrc; });
        if (pPick) pPick->click();
        pump(50);
        expect(session.currentView().find(QStringLiteral("pictureBox#2"))->mapProps.value(QStringLiteral("image")).toString() == strImg, "picking an image stores the relative asset path");
        pProps->setAssetPrefix(QStringLiteral("assets/配方A"));   // 20261019 ZJH 评审 B-G14：资产前缀接得上
        pImgEd = pProps->editorFor(QStringLiteral("prop:image"));
        pPick = pImgEd ? pImgEd->findChild<QToolButton*>(QStringLiteral("imagePick")) : nullptr;
        if (pPick) pPick->click();
        pump(50);
        expect(session.currentView().find(QStringLiteral("pictureBox#2"))->mapProps.value(QStringLiteral("image")).toString().startsWith(QStringLiteral("assets/配方A/ui/")),
               "the image goes into the solution's asset folder");
        pProps->setAssetPrefix(QStringLiteral("assets"));
        const QString strGif = tmp.filePath(QStringLiteral("a.gif"));
        QFile fGif(strGif);
        if (fGif.open(QIODevice::WriteOnly)) { fGif.write("GIF89a"); fGif.close(); }
        UiPropertyPanel::setImagePickerForTests([strGif](QWidget*) { return strGif; });
        pImgEd = pProps->editorFor(QStringLiteral("prop:image"));
        pPick = pImgEd ? pImgEd->findChild<QToolButton*>(QStringLiteral("imagePick")) : nullptr;
        if (pPick) pPick->click();
        pump(50);
        expect(strStatus == QStringLiteral("只认 png / bmp / jpg 图片"), "an unknown format is refused with a reason", strStatus);
        auto* pClear = pImgEd ? pImgEd->findChild<QToolButton*>(QStringLiteral("imageClear")) : nullptr;
        if (pClear) pClear->click();
        pump(50);
        expect(session.currentView().find(QStringLiteral("pictureBox#2"))->mapProps.value(QStringLiteral("image")).toString().isEmpty(), "the clear button removes the image");
        UiPropertyPanel::setImagePickerForTests({});
        // 20261019 ZJH 视图背景图偏移、函数图的小数
        session.clearSelection();
        pProps->syncFromSession();
        pump(50);
        auto* pBgX = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:bgX")));
        if (pBgX) pBgX->setValue(30);
        pump(30);
        expect(session.currentView().ptBgOffset == QPoint(30, 410), "the background offset is edited in the view properties");
        auto* pBgY = qobject_cast<QSpinBox*>(pProps->editorFor(QStringLiteral("view:bgY")));
        if (pBgY) pBgY->setValue(420);
        pump(30);
        expect(session.currentView().ptBgOffset == QPoint(30, 420), "and the Y offset");
        // 20261019 ZJH 评审 B-G13：视图背景图——选图、去掉、再选回来
        QWidget* pBgImgEd = pProps->editorFor(QStringLiteral("view:bgImage"));
        expect(pBgImgEd != nullptr, "the view properties have a background image row");
        UiPropertyPanel::setImagePickerForTests([strSrc](QWidget*) { return strSrc; });
        if (auto* pClearBg = pBgImgEd ? pBgImgEd->findChild<QToolButton*>(QStringLiteral("imageClear")) : nullptr) pClearBg->click();
        pump(30);
        expect(session.currentView().strBgImage.isEmpty(), "the background image can be removed");
        pBgImgEd = pProps->editorFor(QStringLiteral("view:bgImage"));
        if (auto* pPickBg = pBgImgEd ? pBgImgEd->findChild<QToolButton*>(QStringLiteral("imagePick")) : nullptr) pPickBg->click();
        pump(30);
        expect(session.currentView().strBgImage == strImg, "and picked again", session.currentView().strBgImage);
        UiPropertyPanel::setImagePickerForTests({});
        session.selectOnly({QStringLiteral("functionPlot#1")});
        pProps->syncFromSession();
        pump(50);
        auto* pYMin = qobject_cast<QDoubleSpinBox*>(pProps->editorFor(QStringLiteral("prop:yMin")));
        expect(pYMin && pYMin->decimals() == 3, "a real property uses a decimal box");
        if (pYMin) pYMin->setValue(-2.5);
        pump(30);
        expect(session.currentView().find(QStringLiteral("functionPlot#1"))->mapProps.value(QStringLiteral("yMin")).toDouble() == -2.5, "the decimal box writes the value");
        auto* pCurve = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:curve1")));
        expect(pCurve && pCurve->findData(QStringLiteral("分数")) > 0 && pCurve->findData(QStringLiteral("计数")) < 0, "the curve list has numeric results only");
        auto* pCanvas = new UiDesignCanvas;   // 20261019 ZJH 顶层工作区（不释放）
        pCanvas->resize(1200, 800);
        pCanvas->setSession(&session);
        pCanvas->show();
        pump(200);
        auto* pPrevTable = qobject_cast<TableWidget*>(pCanvas->previewOf(QStringLiteral("table#1")));
        auto* pPrevPic = qobject_cast<PictureBoxWidget*>(pCanvas->previewOf(QStringLiteral("pictureBox#1")));
        auto* pPrevPlot = qobject_cast<FunctionPlotWidget*>(pCanvas->previewOf(QStringLiteral("functionPlot#1")));
        expect(pPrevTable && pPrevTable->shownAt(1, 1).strText == QStringLiteral("〈计数〉"), "the table preview shows the expose names");
        expect(pPrevPic && !pPrevPic->missing() && !pPrevPic->imageRect().isEmpty(), "the picture preview draws the image");
        expect(pPrevPlot && !pPrevPlot->series().value(0).isEmpty(), "the plot preview draws a sample curve");
        pCanvas->grab();   // 20261019 ZJH Q14e 变异 V01：画一次（背景图在画的时候读）
        const QRect rcWsBg = pCanvas->workspaceRect();   // 20261019 ZJH 工作区
        const double dSBg = pCanvas->scale();   // 20261019 ZJH 缩放
        const QRectF rcBgExp(rcWsBg.x() + 30 * dSBg, rcWsBg.y() + 420 * dSBg, 80 * dSBg, 40 * dSBg);   // 20261019 ZJH 偏移 (30, 420)、图 80 × 40
        expect(pCanvas->backgroundImageRect() == rcBgExp, "the designer paints the background image at its offset",
               QStringLiteral("%1,%2 %3x%4").arg(pCanvas->backgroundImageRect().x()).arg(pCanvas->backgroundImageRect().y()).arg(pCanvas->backgroundImageRect().width()).arg(pCanvas->backgroundImageRect().height()));
        // 20261019 ZJH 评审 B-G15：工作区画背景图（偏移 (30, 420)、80 × 40 绿图）：图里是绿、图外是背景色
        const QRect rcWs = pCanvas->workspaceRect();
        const double dScale = rcWs.width() / 1200.0;
        const QImage imgCv = pCanvas->grab().toImage();
        const QColor colImg = imgCv.pixelColor(rcWs.left() + qRound(63 * dScale), rcWs.top() + qRound(443 * dScale));
        const QColor colBg = imgCv.pixelColor(rcWs.left() + qRound(303 * dScale), rcWs.top() + qRound(443 * dScale));
        expect(colImg == QColor(Qt::green), "the designer paints the background image at its offset", colImg.name());
        expect(colBg == QColor(QStringLiteral("#203040")), "and the background colour around it", colBg.name());
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 场景 expose（Q14c）
int scenarioExpose(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    QString strErr;
    pRig->registry.registerTool(QStringLiteral("ExpoUi"), [] { return std::unique_ptr<quartz::abi::ITool>(new ExposeUiTool); }, &strErr);
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    {   // 20261019 ZJH S1 加一个假算子节点，开放 4 个参数、2 个结果（运行画面拿的是方案的引用，之后改的它都看得见）
        qv::FlowNode node;
        node.strName = QStringLiteral("测");
        node.strType = QStringLiteral("ExpoUi");
        node.params.set(QStringLiteral("count"), 42);
        qv::writeNodeExposes(node, {exposeItem(qv::ExposeKind::Param, "count", QStringLiteral("计数"), qv::ExposeType::DInt, 0),
                                    exposeItem(qv::ExposeKind::Param, "gain", QStringLiteral("增益"), qv::ExposeType::Real, 0),
                                    exposeItem(qv::ExposeKind::Param, "flag", QStringLiteral("开关"), qv::ExposeType::Bool, 0),
                                    exposeItem(qv::ExposeKind::Param, "mode", QStringLiteral("模式"), qv::ExposeType::DInt, 1),
                                    exposeItem(qv::ExposeKind::Result, "ok", QStringLiteral("合格"), qv::ExposeType::Bool, 0),
                                    exposeItem(qv::ExposeKind::Result, "score", QStringLiteral("分数"), qv::ExposeType::Real, 0),
                                    exposeItem(qv::ExposeKind::Result, "text", QStringLiteral("说明"), qv::ExposeType::String, 0)});
        pRig->sol.stations[0].flow.nodes.push_back(node);
    }
    auto pMem = std::make_shared<ExposeMemSink>();   // 20261019 ZJH 收审计（接收槽只能在日志没跑时挂：停了重起，照旧写临时根）
    quartz::foundation::Logger::instance().resetForTests();
    quartz::foundation::Logger::instance().addSink(pMem);
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    expect(quartz::foundation::Logger::instance().start(logCfg), "logger restarted with the memory sink");
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261019 ZJH 工程师：有「修改参数」
    quartz::foundation::Audit::setUser(QStringLiteral("eng"));
    int nCommitted = 0;   // 20261019 ZJH paramCommitted 发了几次
    QString strCommitted;   // 20261019 ZJH 最近一次「工位/节点.键」
    QObject::connect(pWin, &RunWindow::paramCommitted, [&nCommitted, &strCommitted](const QString& s, const QString& n, const QString& k) {
        ++nCommitted;
        strCommitted = s + QLatin1Char('/') + n + QLatin1Char('.') + k;
    });
    const auto paramOf = [pRig](const char* szKey) { return pRig->sol.stations[0].flow.nodes[0].params.value(QString::fromLatin1(szKey)); };   // 20261019 ZJH 方案里此刻的值
    auto* pFooter = pWin->findChild<StatusFooter*>();
    const QString strAuditCount = QStringLiteral("参数 S1/测.count");
    pWin->setUiDoc(exposeDoc());
    pump(250);
    auto* pSpinCount = exposeWidget<ParamSpinWidget>(pWin, "计数");
    auto* pSpinGain = exposeWidget<ParamSpinWidget>(pWin, "增益");
    auto* pSpinNone = exposeWidget<ParamSpinWidget>(pWin, "没这个");
    auto* pCheck = exposeWidget<ParamCheckWidget>(pWin, "开关");
    auto* pComboMode = exposeWidget<ParamComboWidget>(pWin, "模式");
    auto* pComboCount = exposeWidget<ParamComboWidget>(pWin, "计数");
    auto* pLabelCount = exposeWidget<LabelWidget>(pWin, "计数");
    auto* pLabelScore = exposeWidget<LabelWidget>(pWin, "分数");
    auto* pIndOk = exposeWidget<IndicatorPanel>(pWin, "合格");
    auto* pIndGain = exposeWidget<IndicatorPanel>(pWin, "增益");
    expect(pSpinCount && pSpinGain && pSpinNone && pCheck && pComboMode && pComboCount && pLabelCount && pLabelScore && pIndOk && pIndGain && pFooter,
           "all expose widgets are built");
    if (!pSpinCount || !pSpinGain || !pSpinNone || !pCheck || !pComboMode || !pComboCount || !pLabelCount || !pLabelScore || !pIndOk || !pIndGain || !pFooter) return 1;

    // ---- ① 一上屏就显示方案里的值、范围、单位、悬停 ----
    QDoubleSpinBox* pBoxCount = pSpinCount->spinBox();
    expect(pSpinCount->isVisible() && pSpinCount->geometry() == pRig->mapped(QRect(0, 0, 300, 60)), "the spin box is placed by its design rect", rectText(pSpinCount->geometry()));
    expect(pSpinCount->shownText() == QStringLiteral("42") && pBoxCount->isEnabled(), "the spin box shows the solution value", pSpinCount->shownText());
    expect(pBoxCount->minimum() == 0.0 && pBoxCount->maximum() == 100.0 && pBoxCount->suffix() == QStringLiteral(" ms") && pBoxCount->decimals() == 0,
           "range, unit and decimals come from the param spec", pBoxCount->suffix());
    expect(pSpinCount->toolTip() == QStringLiteral("开放参数「计数」（S1 · 测）：改了记审计、下一件起生效"), "the spin tip names what it changes", pSpinCount->toolTip());
    expect(pSpinGain->shownText() == QStringLiteral("1.00"), "a real param uses the widget's decimals and falls back to the spec default", pSpinGain->shownText());
    expect(pSpinNone->shownText() == QStringLiteral("—") && !pSpinNone->spinBox()->isEnabled() && pSpinNone->toolTip() == QStringLiteral("找不到开放项「没这个」"),
           "an unknown expose shows a dash, is grey and says why", pSpinNone->shownText() + QLatin1Char(' ') + pSpinNone->toolTip());
    expect(!pCheck->checkBox()->isChecked() && pCheck->checkBox()->isEnabled() && pCheck->checkBox()->text() == QStringLiteral("开关"), "the check box shows the bool and the expose name");
    expect(pComboMode->comboBox()->count() == 2 && pComboMode->comboBox()->currentText() == QStringLiteral("一"), "the combo lists the param's choices and shows the current one",
           pComboMode->comboBox()->currentText());
    expect(pComboCount->comboBox()->count() == 2 && pComboCount->comboBox()->itemText(0) == QStringLiteral("慢") && pComboCount->comboBox()->currentIndex() == -1,
           "a custom list wins; a value outside it shows blank", QString::number(pComboCount->comboBox()->currentIndex()));
    expect(pLabelCount->text() == QStringLiteral("42 ms") && pLabelCount->toolTip() == QStringLiteral("开放参数「计数」（S1 · 测）"), "a label on a param shows its value with the unit",
           pLabelCount->text());
    expect(pLabelScore->text() == QStringLiteral("—") && pLabelScore->toolTip() == QStringLiteral("「分数」还没有结果：工位「S1」还没跑过"), "a label on a result with no record shows a dash",
           pLabelScore->text() + QLatin1Char(' ') + pLabelScore->toolTip());
    expect(pIndOk->state() == IndicatorPanel::State::None, "a light on a result with no record is grey");
    expect(pIndGain->state() == IndicatorPanel::State::Ok, "a light on a non-zero param is green");
    expect(pSpinGain->spinBox()->singleStep() == 0.01, "a real spin box steps by 0.01 (review A-10)", QString::number(pSpinGain->spinBox()->singleStep()));
    auto* pIndText = exposeWidget<IndicatorPanel>(pWin, "说明");   // 20261019 ZJH 评审 B-G10：灯连文字结果
    expect(pIndText && pIndText->state() == IndicatorPanel::State::None && pIndText->toolTip() == QStringLiteral("「说明」是文字，正常 / 异常判不了"),
           "a light on a text result is grey and says why", pIndText ? pIndText->toolTip() : QString());

    // ---- ② 点箭头（值变了）停 400 ms 才写：审计一条、通知编辑器、底栏、连同一项的都跟上 ----
    pBoxCount->setValue(60);
    pump(150);
    expect(paramOf("count").toInt() == 42, "an arrow step is not written at once");
    pump(500);
    expect(paramOf("count").toInt() == 60, "the settled value is written", paramOf("count").toString());
    expect(pMem->count(strAuditCount) == 1, "one audit line for the write", QString::number(pMem->count(strAuditCount)));
    expect(nCommitted == 1 && strCommitted == QStringLiteral("S1/测.count"), "the editor is notified", strCommitted);
    expect(pFooter->hintText() == QStringLiteral("「计数」已改为 60 ms，下一件起生效"), "the footer says what changed", pFooter->hintText());
    expect(pLabelCount->text() == QStringLiteral("60 ms") && pSpinCount->shownText() == QStringLiteral("60"), "widgets on the same expose follow", pLabelCount->text());
    // ---- ③ 回车立刻写；再回车（没改）不写 ----
    pBoxCount->setValue(61);
    sendKey(pBoxCount, Qt::Key_Return);
    pump(80);
    expect(paramOf("count").toInt() == 61 && pMem->count(strAuditCount) == 2, "return writes at once", paramOf("count").toString());
    sendKey(pBoxCount, Qt::Key_Return);
    pump(500);
    expect(pMem->count(strAuditCount) == 2 && nCommitted == 2, "return on an unchanged value writes nothing", QString::number(nCommitted));
    // ---- ④ 交上来的值四舍五入后同方案值：不写；不同：写 ----
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(61.4));
    pump(80);
    expect(pMem->count(strAuditCount) == 2, "a value that rounds to the current one writes nothing");
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(61.6));
    expect(paramOf("count").toInt() == 61, "an edit is queued, not run inside the widget's signal");   // 20261019 ZJH 排队连接（登录框的嵌套事件循环不回到发信号的控件里）
    pump(80);
    expect(paramOf("count").toInt() == 62 && pMem->count(strAuditCount) == 3, "a value that rounds up is written as an int", paramOf("count").toString());
    expect(paramOf("count").typeId() == QMetaType::Int, "the written value is an int");

    // ---- ⑤ 正在改（箭头没停）时别处改了、画面刷新：不覆盖正在改的值；停下后照写 ----
    QDoubleSpinBox* pBoxGain = pSpinGain->spinBox();
    pBoxGain->setValue(1.5);   // 20261019 ZJH 用户正在点箭头
    QString strWhyGain;
    expect(pRig->sol.setParam(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("gain"), 0.8, pRig->registry, &strWhyGain), "gain changed elsewhere", strWhyGain);
    pWin->setLineRuntime(nullptr);   // 20261019 ZJH 刷一遍控件（摘运行时 = refreshLineWidgets）
    pump(50);
    expect(pSpinGain->shownText() == QStringLiteral("1.50"), "a refresh while the user is changing the value does not overwrite it", pSpinGain->shownText());
    pump(500);
    expect(qAbs(paramOf("gain").toDouble() - 1.5) < 1e-9 && pSpinGain->shownText() == QStringLiteral("1.50"), "the settled value is then written", paramOf("gain").toString());
    pRig->sol.setParam(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("gain"), 0.7, pRig->registry, &strWhyGain);   // 20261019 ZJH 别处又改了，这回没人在改
    pWin->setLineRuntime(nullptr);
    pump(50);
    expect(pSpinGain->shownText() == QStringLiteral("0.70"), "a refresh with nobody typing shows the new solution value", pSpinGain->shownText());
    // ---- ⑥ 被拒（参数刚被锁定）：底栏说原因、回显方案值 ----
    pRig->sol.stations[0].flow.nodes[0].extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{QStringLiteral("gain")});
    pBoxGain->setValue(1.8);
    sendKey(pBoxGain, Qt::Key_Return);
    pump(100);
    expect(qAbs(paramOf("gain").toDouble() - 0.7) < 1e-9, "a locked param is not written");
    expect(pFooter->hintText() == QStringLiteral("「增益」没改：参数「gain」已锁定"), "the footer says it is locked", pFooter->hintText());
    expect(pSpinGain->shownText() == QStringLiteral("0.70"), "the refused value is reverted", pSpinGain->shownText());
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261019 ZJH 评审 B-G5：调机再回生产（不换文档）——摆面板时开放项重新找
    pump(150);
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(250);
    expect(pSpinGain && !pSpinGain->spinBox()->isEnabled() && pSpinGain->toolTip() == QStringLiteral("参数「gain」已锁定"), "after setup and back a locked param is grey and says why",
           pSpinGain ? pSpinGain->toolTip() : QString());
    pRig->sol.stations[0].flow.nodes[0].extra.remove(QLatin1String(qv::kLockedParamsKey));
    pWin->setUiDoc(exposeDoc());
    pump(250);
    pSpinCount = exposeWidget<ParamSpinWidget>(pWin, "计数");
    pSpinGain = exposeWidget<ParamSpinWidget>(pWin, "增益");
    pCheck = exposeWidget<ParamCheckWidget>(pWin, "开关");
    pComboMode = exposeWidget<ParamComboWidget>(pWin, "模式");
    pComboCount = exposeWidget<ParamComboWidget>(pWin, "计数");
    pLabelCount = exposeWidget<LabelWidget>(pWin, "计数");
    pLabelScore = exposeWidget<LabelWidget>(pWin, "分数");
    pIndOk = exposeWidget<IndicatorPanel>(pWin, "合格");
    if (!pSpinCount || !pSpinGain || !pCheck || !pComboMode || !pComboCount || !pLabelCount || !pLabelScore || !pIndOk) return 1;

    // ---- ⑦ 复选框、组合框（选项表、自定义清单）----
    pCheck->checkBox()->click();
    pump(80);
    expect(paramOf("flag").toBool() && pCheck->checkBox()->isChecked(), "a click on the check box writes true");
    expect(pFooter->hintText() == QStringLiteral("「开关」已改为 是，下一件起生效"), "the footer names the bool as yes", pFooter->hintText());
    emit pComboMode->comboBox()->activated(1);
    pump(80);
    expect(paramOf("mode").toInt() == 2 && pComboMode->comboBox()->currentText() == QStringLiteral("二"), "choosing in the combo writes the choice value", paramOf("mode").toString());
    expect(pFooter->hintText() == QStringLiteral("「模式」已改为 二，下一件起生效"), "the footer names the choice", pFooter->hintText());
    const int nModeAudits = pMem->count(QStringLiteral("参数 S1/测.mode"));
    emit pComboMode->comboBox()->activated(1);
    pump(80);
    expect(pMem->count(QStringLiteral("参数 S1/测.mode")) == nModeAudits, "choosing the current item writes nothing");
    emit pComboCount->comboBox()->activated(0);
    pump(80);
    expect(paramOf("count").toInt() == 10 && pComboCount->comboBox()->currentIndex() == 0, "a custom item writes its value", paramOf("count").toString());
    expect(pSpinCount->shownText() == QStringLiteral("10") && pLabelCount->text() == QStringLiteral("10 ms"), "the spin box and label on the same expose follow the combo",
           pSpinCount->shownText());

    // ---- ⑧ 连了结果的标签 / 灯随记录变 ----
    using namespace qv::exposeflag;
    feedExposed(pWin, {exposedValue("ok", QStringLiteral("合格"), qv::ExposeType::Bool, false, kValid | kComputed),
                       exposedValue("score", QStringLiteral("分数"), qv::ExposeType::Real, 0.123f, kValid | kComputed)});
    pump(50);
    expect(pLabelScore->text() == QStringLiteral("0.12") && pLabelScore->toolTip() == QStringLiteral("开放结果「分数」（S1 · 测）"), "a result label shows the value with its decimals",
           pLabelScore->text());
    expect(pIndOk->state() == IndicatorPanel::State::Ng && pIndOk->toolTip() == QStringLiteral("开放结果「合格」（S1 · 测）"), "a false result lights red");
    expect(pLabelCount->text() == QStringLiteral("10 ms"), "a record does not touch a label on a param (only results are fed)", pLabelCount->text());
    pWin->refreshParams();   // 20261019 ZJH Q14c 变异 R05：刷一遍（别处改了参数）——连结果的标签照样按这个工位最近一件显示，不变成「还没有结果」
    pump(30);
    expect(pLabelScore->text() == QStringLiteral("0.12"), "a refresh shows results from the station's latest record", pLabelScore->text() + QLatin1Char(' ') + pLabelScore->toolTip());
    if (auto* pIndText2 = exposeWidget<IndicatorPanel>(pWin, "说明")) {   // 20261019 ZJH 评审 A-7 / B-D4：喂的那条路也不让灯连文字
        feedExposed(pWin, {exposedValue("text", QStringLiteral("说明"), qv::ExposeType::String, QStringLiteral("好"), kValid | kComputed)});
        pump(30);
        expect(pIndText2->toolTip() == QStringLiteral("「说明」是文字，正常 / 异常判不了"), "feeding a text result keeps the light's reason", pIndText2->toolTip());
        feedExposed(pWin, {exposedValue("ok", QStringLiteral("合格"), qv::ExposeType::Bool, false, kValid | kComputed),
                           exposedValue("score", QStringLiteral("分数"), qv::ExposeType::Real, 0.123f, kValid | kComputed)});
        pump(30);
    }
    feedExposed(pWin, {exposedValue("ok", QStringLiteral("合格"), qv::ExposeType::Bool, true, kValid | kComputed),
                       exposedValue("score", QStringLiteral("分数"), qv::ExposeType::Real, QVariant(), kComputed | kNodeFailed)});
    pump(50);
    expect(pIndOk->state() == IndicatorPanel::State::Ok, "a true result lights green");
    expect(pLabelScore->text() == QStringLiteral("—") && pLabelScore->toolTip() == QStringLiteral("「分数」这一件没有有效值：节点没跑成，值不可信"),
           "an invalid result shows a dash and the flag note", pLabelScore->toolTip());
    feedExposed(pWin, {});
    pump(50);
    expect(pIndOk->state() == IndicatorPanel::State::None && pIndOk->toolTip() == QStringLiteral("「合格」这一件没有算（节点没跑到）"), "a record without the item greys the light",
           pIndOk->toolTip());
    RecordView rvOther;   // 20261019 ZJH 别的工位的记录不碰它
    rvOther.strStation = QStringLiteral("S2");
    rvOther.vecExposed = {exposedValue("ok", QStringLiteral("合格"), qv::ExposeType::Bool, true, kValid | kComputed)};
    pWin->onFlushed(rvOther.strStation, rvOther, StationCounters());
    pump(50);
    expect(pIndOk->state() == IndicatorPanel::State::None, "another station's record does not drive it");

    // ---- ⑨ 受控没接管：参数控件灰、悬停说控制方；交上来的值拒写；接管后可改 ----
    auto* pFake = new SystemLineFake;   // 20261019 ZJH 假产线（不释放）
    auto* pRt = new qv::LineRuntime;    // 20261019 ZJH 产线运行时（不释放）
    pRt->setSteps(pFake->steps());
    pRt->setResultHub(new qv::LineResultHub);
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pWin->setLineRuntime(pRt);
    pump(50);
    pWin->activateWindow();   // 20261019 ZJH 要真焦点（offscreen 下激活窗口才有 focusWidget）
    pSpinCount->spinBox()->setFocus();   // 20261019 ZJH Q14c 变异 W11：有焦点时变灰——焦点不能被推给焦点链上的下一个数字框
    pump(30);
    const bool bHadFocus = pSpinCount->spinBox()->hasFocus();   // 20261019 ZJH 子进程里拿得到焦点才核
    pSpinCount->spinBox()->setValue(70);   // 20261019 ZJH 评审 A-4 / B-D1：用户点了箭头（400 ms 后才交），还没交产线就被 PLC 接回去
    pRt->setRemoteControlled(true);
    pump(100);
    if (bHadFocus) {
        // 20261019 ZJH 清了焦点就没有焦点控件；不清的话 Qt 把焦点推给焦点链上的下一个（之后的键盘 / 扫码输入落到那里）
        expect(QApplication::focusWidget() == nullptr, "greying a focused spin box clears focus instead of pushing it down the focus chain",
               QApplication::focusWidget() ? QString::fromLatin1(QApplication::focusWidget()->metaObject()->className()) : QStringLiteral("none"));
    } else {
        std::printf("info spin box did not get focus; W11 check skipped\n");
    }
    const QString strCtl = QStringLiteral("产线由 PLC 控制：接管后才能在本机操作");
    expect(!pSpinCount->spinBox()->isEnabled() && pSpinCount->toolTip() == strCtl, "remote: the spin box is grey and names the controller", pSpinCount->toolTip());
    expect(!pCheck->checkBox()->isEnabled() && !pComboMode->comboBox()->isEnabled(), "remote: the check box and combo are grey");
    expect(pSpinCount->shownText() == QStringLiteral("10") && pLabelCount->text() == QStringLiteral("10 ms"),
           "remote: values are still shown; the unsent arrow value is dropped (review A-4 / B-D1)", pSpinCount->shownText());
    pump(500);
    expect(paramOf("count").toInt() == 10, "remote: the arrow timer writes nothing", paramOf("count").toString());
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(20.0));   // 20261019 ZJH 灰之前就交上来的值（排在事件循环里）
    pump(80);
    expect(paramOf("count").toInt() == 10 && pFooter->hintText() == QStringLiteral("「计数」没改：") + strCtl, "remote: a queued edit is refused", pFooter->hintText());
    QString strWhyTake;
    expect(pRt->takeOver(QStringLiteral("eng"), qv::TakeOverOrigin::Manual, &strWhyTake), "taken over", strWhyTake);
    pump(100);
    expect(pSpinCount->spinBox()->isEnabled() && pCheck->checkBox()->isEnabled(), "taken over: editable again");
    {   // 20261019 ZJH 评审 A-2 / B-G1：点进点出（没改）不写
        const int nBefore = pMem->count(strAuditCount);
        pSpinCount->spinBox()->setFocus();
        pump(30);
        pSpinCount->spinBox()->clearFocus();
        pump(100);
        expect(pMem->count(strAuditCount) == nBefore && paramOf("count").toInt() == 10, "focus in and out without a change writes nothing", paramOf("count").toString());
    }
    // 20261019 ZJH 评审 B-G2：钳位改正——写进去的是规格上限、底栏说改正、调整框回显 100
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(150.0));
    pump(80);
    expect(paramOf("count").toInt() == 100, "an out-of-range value is clamped by setParam", paramOf("count").toString());
    expect(pFooter->hintText().startsWith(QStringLiteral("「计数」已改为 100 ms（")) && pFooter->hintText().endsWith(QStringLiteral("），下一件起生效")),
           "the footer names the correction", pFooter->hintText());
    expect(pSpinCount->shownText() == QStringLiteral("100"), "the spin box shows the corrected value", pSpinCount->shownText());
    // 20261019 ZJH 评审 B-G3：三条拒写——setParam 拒（选项表外）、值的类型不对、是开放结果
    emit pComboMode->valueEdited(QStringLiteral("模式"), QVariant(9));
    pump(80);
    expect(paramOf("mode").toInt() == 2 && pFooter->hintText().startsWith(QStringLiteral("「模式」没改：")), "setParam refusing a value outside the choices", pFooter->hintText());
    emit pSpinCount->valueEdited(QStringLiteral(" 计数 "), QVariant(QStringLiteral("x")));   // 20261019 ZJH Q14c 变异 R23：名字带空白——底栏用方案里的写法
    pump(80);
    expect(pFooter->hintText() == QStringLiteral("「计数」没改：「x」不是数"), "text that is not a number is refused (Q14f: strict text conversion)", pFooter->hintText());
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(QVariantList{1, 2}));   // 20261019 ZJH Q14f：类型不对的那条路（不是字、也转不成数）
    pump(80);
    expect(pFooter->hintText().startsWith(QStringLiteral("「计数」没改：值「")) && pFooter->hintText().endsWith(QStringLiteral("」不是这个参数要的类型")), "a value of the wrong type is refused",
           pFooter->hintText());
    emit pSpinCount->valueEdited(QStringLiteral("合格"), QVariant(true));
    pump(80);
    expect(pFooter->hintText() == QStringLiteral("「合格」没改：是开放结果，只能看"), "an exposed result is refused", pFooter->hintText());
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(20.0));
    pump(80);
    expect(paramOf("count").toInt() == 20, "taken over: the edit is written");
    pRt->release(qv::ReleaseReason::Manual);
    pRt->setRemoteControlled(false);
    pump(100);

    // ---- ⑩ 操作员没有「修改参数」：弹登录框，取消就不写、回显 ----
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(100);
    answerModalLater(QStringLiteral("取消"), 300);
    emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(30.0));
    pump(800);
    expect(paramOf("count").toInt() == 20, "an operator who cancels the login writes nothing", paramOf("count").toString());
    expect(pFooter->hintText() == QStringLiteral("当前用户不能改参数：换一个有「修改参数」权限的用户登录"), "the footer says the user cannot change params", pFooter->hintText());
    expect(pSpinCount->shownText() == QStringLiteral("20"), "the spin box shows the solution value", pSpinCount->shownText());
    answerModalLater(QStringLiteral("取消"), 300);   // 20261019 ZJH 评审 B-G4：复选框被拒弹回
    pCheck->checkBox()->click();
    pump(800);
    expect(pCheck->checkBox()->isChecked() && paramOf("flag").toBool(), "a refused check box click flips back", QString::number(pCheck->checkBox()->isChecked()));
    answerModalLater(QStringLiteral("取消"), 300);   // 20261019 ZJH 组合框被拒弹回
    pComboMode->comboBox()->setCurrentIndex(0);
    emit pComboMode->comboBox()->activated(0);
    pump(800);
    expect(pComboMode->comboBox()->currentText() == QStringLiteral("二") && paramOf("mode").toInt() == 2, "a refused combo choice flips back", pComboMode->comboBox()->currentText());
    {   // 20261019 ZJH 评审 A-1：登录框开着时（嵌套事件循环）又交上来一个值——丢掉，不再叠一个登录框
        struct DialogCounter : QObject {
            int nShown = 0;   // 20261019 ZJH 弹出过几个对话框
            bool eventFilter(QObject* pObj, QEvent* pEv) override {
                if (pEv->type() == QEvent::Show && qobject_cast<QDialog*>(pObj)) ++nShown;
                return false;
            }
        };
        auto* pCounter = new DialogCounter;   // 20261019 ZJH 不释放（_Exit 收尾）
        qApp->installEventFilter(pCounter);
        // 20261019 ZJH 子进程没接登录框（require 没有提权函数就直接返回假）：注入一个会弹模态框的提权函数，「取消」拒绝——同真登录框的嵌套事件循环
        PermGuard::instance().setElevateFn([](Capability) {
            QDialog dlg;
            auto* pCancel = new QPushButton(QStringLiteral("取消"), &dlg);
            QObject::connect(pCancel, &QPushButton::clicked, &dlg, &QDialog::reject);
            return dlg.exec() == QDialog::Accepted;
        });
        QPointer<ParamSpinWidget> pSpinSafe(pSpinCount);
        QTimer::singleShot(200, [pSpinSafe] { if (pSpinSafe) emit pSpinSafe->valueEdited(QStringLiteral("计数"), QVariant(31.0)); });
        answerModalLater(QStringLiteral("取消"), 500);
        answerModalLater(QStringLiteral("取消"), 900);   // 20261019 ZJH 万一叠了第二个也关掉（不卡住场景）
        emit pSpinCount->valueEdited(QStringLiteral("计数"), QVariant(30.0));
        pump(1300);
        qApp->removeEventFilter(pCounter);
        PermGuard::instance().setElevateFn(nullptr);   // 20261019 ZJH 恢复：没有提权函数
        expect(pCounter->nShown == 1, "a value arriving while the login dialog is open does not stack a second dialog", QString::number(pCounter->nShown));
        expect(paramOf("count").toInt() == 20, "nothing written after cancelling", paramOf("count").toString());
        pFooter->showHint(QStringLiteral("marker"), 0);   // 20261019 ZJH Q14c 变异 W21：操作员在组合框里选当前那一项——不交、不提权（底栏不说「不能改参数」）
        emit pComboMode->comboBox()->activated(pComboMode->comboBox()->currentIndex());
        pump(100);
        expect(pFooter->hintText() == QStringLiteral("marker"), "choosing the current combo item sends nothing (no login prompt)", pFooter->hintText());
    }
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(50);

    // ---- ⑩b 评审 A-1：交过、还没回显时再回车同一个值——不再交 ----
    {
        int nEmits = 0;   // 20261019 ZJH 调整框交了几次
        const auto conn = QObject::connect(pSpinCount, &ParamSpinWidget::valueEdited, [&nEmits](const QString&, const QVariant&) { ++nEmits; });
        pSpinCount->spinBox()->setValue(44);
        sendKey(pSpinCount->spinBox(), Qt::Key_Return);
        sendKey(pSpinCount->spinBox(), Qt::Key_Return);   // 20261019 ZJH 运行画面还没处理（排队）、没回显
        expect(nEmits == 1, "a second return before the echo does not send the same value again", QString::number(nEmits));
        QObject::disconnect(conn);
        pump(100);
        expect(paramOf("count").toInt() == 44, "the value is written once", paramOf("count").toString());
    }
    // ---- ⑩c 评审 A-8 / A-5 / B-D2 / B-G6：点完箭头接着打字——停掉箭头计时；打字时别处改了值、画面刷新——打的字不被冲掉；回车写打的字 ----
    {
        QDoubleSpinBox* pBox = pSpinCount->spinBox();
        pBox->setValue(46);   // 20261019 ZJH 点了箭头（400 ms 计时开始）
        pBox->selectAll();
        QKeyEvent key7(QEvent::KeyPress, Qt::Key_7, Qt::NoModifier, QStringLiteral("7"));   // 20261019 ZJH 接着打「7」
        QApplication::sendEvent(pBox, &key7);
        pump(500);
        expect(paramOf("count").toInt() == 44, "typing after an arrow stops the arrow timer", paramOf("count").toString());
        QString strWhyElse;
        pRig->sol.setParam(QStringLiteral("S1"), QStringLiteral("测"), QStringLiteral("count"), 12, pRig->registry, &strWhyElse);   // 20261019 ZJH 别处改了
        pWin->refreshParams();   // 20261019 ZJH 别处改参数的那条路（节点设置窗 / 编辑器 / 改判定限都走它）
        pump(30);
        expect(pSpinCount->shownText() == QStringLiteral("7"), "the typed text survives a refresh with a new solution value", pSpinCount->shownText());
        expect(pLabelCount->text() == QStringLiteral("12 ms"), "other widgets follow the change at once (review A-6)", pLabelCount->text());
        sendKey(pBox, Qt::Key_Return);
        pump(100);
        expect(paramOf("count").toInt() == 7 && pSpinCount->shownText() == QStringLiteral("7"), "return writes the typed value", paramOf("count").toString());
    }
    // ---- ⑩d 评审 A-3：组合框没焦点也不吃滚轮 ----
    {
        QComboBox* pCombo = pComboMode->comboBox();
        const int nIdx = pCombo->currentIndex();
        // 20261019 ZJH 两个方向都滚（Q14c 变异 W20：此刻选中的是最后一项，只往下滚本来就不动）
        QWheelEvent wheelDown(QPointF(10, 10), pCombo->mapToGlobal(QPointF(10, 10)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pCombo, &wheelDown);
        QWheelEvent wheelUp(QPointF(10, 10), pCombo->mapToGlobal(QPointF(10, 10)), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pCombo, &wheelUp);
        pump(100);
        expect(pCombo->currentIndex() == nIdx && paramOf("mode").toInt() == 2, "the wheel does not change the combo", QString::number(pCombo->currentIndex()));
    }
    // ---- ⑩e 评审 A-6：流程整段替换（节点改了名）——开放项重新找，照样显示、照样能改 ----
    {
        pRig->sol.stations[0].flow.nodes[0].strName = QStringLiteral("测二");
        pWin->onFlowChanged(QStringLiteral("S1"));
        pump(30);
        expect(pSpinCount->shownText() == QStringLiteral("7") && pSpinCount->spinBox()->isEnabled(), "after the flow is replaced the renamed node is found again",
               pSpinCount->shownText());
        expect(pSpinCount->toolTip() == QStringLiteral("开放参数「计数」（S1 · 测二）：改了记审计、下一件起生效"), "the tip names the new node", pSpinCount->toolTip());
        pRig->sol.stations[0].flow.nodes[0].strName = QStringLiteral("测");
        pWin->onFlowChanged(QStringLiteral("S1"));
        pump(30);
    }
    // ---- ⑩f 取舍 T3-d（评审 B-G7）：外框不按里面数字框的最小尺寸撑（DINT 的范围要一百多像素）----
    {
        auto* pBig = new ParamSpinWidget;   // 20261019 ZJH 顶层（不释放）
        pBig->configure(QVariantMap{{QStringLiteral("fontPt"), 28}});   // 20261019 ZJH 大字号：数字框的最小建议尺寸一定超过 80 × 40（Q14c 变异 W23）
        ExposeWidgetState stBig;
        stBig.bBound = true;
        stBig.bEditable = true;
        stBig.value = 1;
        stBig.dMin = -2147483648.0;
        stBig.dMax = 2147483647.0;
        stBig.strSuffix = QStringLiteral(" ms");
        pBig->setExposeState(stBig);
        pBig->resize(80, 40);
        pBig->show();
        pump(50);
        expect(pBig->minimumSize().width() <= 80 && pBig->minimumSize().height() <= 40 && pBig->size() == QSize(80, 40) && pBig->spinBox()->width() <= 80,
               "a wide-range spin box does not push its frame wider than the kind minimum",
               QStringLiteral("%1 x %2, box %3").arg(pBig->minimumSize().width()).arg(pBig->minimumSize().height()).arg(pBig->spinBox()->width()));
        pBig->hide();
    }

    // ---- ⑩g 评审 A-12（Q14c 变异 R20）：有焦点、正在改的调整框跟着文档换掉——藏起来时失焦交值要挡住（不写进新文档 / 新配方的同名项）----
    {
        const int nCountBefore = paramOf("count").toInt();
        pWin->activateWindow();   // 20261019 ZJH 要真焦点（⑩f 的顶层调整框显示过）
        pSpinCount->spinBox()->setFocus();
        pump(30);
        if (pSpinCount->spinBox()->hasFocus()) {
            pSpinCount->spinBox()->setValue(nCountBefore + 3);   // 20261019 ZJH 正在改（还没交）
            pWin->setUiDoc(exposeDoc());   // 20261019 ZJH 换文档：旧实例藏起来（失焦）、排到下一轮拆
            pump(600);
            expect(paramOf("count").toInt() == nCountBefore, "a focused spin box torn down with its document does not write", paramOf("count").toString());
        } else {
            std::printf("info spin box did not get focus; R20 check skipped\n");
        }
    }

    // ---- ⑪ 设计页：属性面板的开放项下拉按种类过滤；预览是真控件、画示意值 ----
    {
        UiEditSession session(exposeDoc());   // 20261019 ZJH 编辑会话
        auto* pProps = new UiPropertyPanel;   // 20261019 ZJH 顶层属性面板
        QVector<UiExposeEntry> vecEntries = uiExposeEntriesOf(pRig->sol, pRig->registry);   // 20261019 ZJH 组合根同一个函数
        pProps->setCatalog({QStringLiteral("S1"), QStringLiteral("S2")}, {}, vecEntries);
        pProps->setSession(&session);
        pProps->show();
        const auto exposeChoices = [&session, pProps](const char* szId) {   // 20261019 ZJH 选中一个控件，取开放项下拉的全部数据
            session.selectOnly({QLatin1String(szId)});
            pProps->syncFromSession();
            pump(80);
            QStringList lst;
            if (auto* pCombo = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:expose")))) {
                for (int i = 0; i < pCombo->count(); ++i) lst << pCombo->itemData(i).toString();
            }
            return lst;
        };
        expect(exposeChoices("spin#1") == QStringList({QString(), QStringLiteral("计数"), QStringLiteral("增益")}), "spin box: not linked + number params",
               exposeChoices("spin#1").join(QLatin1Char(',')));
        expect(exposeChoices("check#1") == QStringList({QString(), QStringLiteral("开关")}), "check box: not linked + bool params");
        expect(exposeChoices("combo#1") == QStringList({QString(), QStringLiteral("计数"), QStringLiteral("增益"), QStringLiteral("模式")}), "combo: params other than bool",
               exposeChoices("combo#1").join(QLatin1Char(',')));
        expect(exposeChoices("label#1").size() == 8, "label: every expose", exposeChoices("label#1").join(QLatin1Char(',')));
        expect(exposeChoices("ind#1").size() == 7 && !exposeChoices("ind#1").contains(QStringLiteral("说明")), "indicator: no text exposes",
               exposeChoices("ind#1").join(QLatin1Char(',')));
        exposeChoices("label#1");   // 20261019 ZJH 选回标签（下面几条核它的编辑器）
        auto* pComboEd = qobject_cast<QComboBox*>(pProps->editorFor(QStringLiteral("prop:expose")));
        expect(pComboEd && pComboEd->completer() == nullptr, "the expose editor does not autocomplete (review A-11)");
        expect(pComboEd && pComboEd->itemText(1) == QStringLiteral("计数 — S1 · 参数 DINT") && pComboEd->currentText().startsWith(QStringLiteral("计数")),
               "items show name, station, kind and type; the current one is selected", pComboEd ? pComboEd->currentText() : QString());
        if (pComboEd) {   // 20261019 ZJH 在下拉里选「分数」：会话里存名字
            emit pComboEd->activated(pComboEd->findData(QStringLiteral("分数")));
            pump(80);
            const UiWidget* pW = session.currentView().find(QStringLiteral("label#1"));
            expect(pW && pW->mapProps.value(QStringLiteral("expose")).toString() == QStringLiteral("分数"), "choosing an item stores the name");
        }
        auto* pCanvas = new UiDesignCanvas;   // 20261019 ZJH 顶层工作区
        pCanvas->resize(1200, 800);
        pCanvas->setSession(&session);
        pCanvas->show();
        pump(200);
        auto* pPrevSpin = qobject_cast<ParamSpinWidget*>(pCanvas->previewOf(QStringLiteral("spin#2")));
        auto* pPrevCombo = qobject_cast<ParamComboWidget*>(pCanvas->previewOf(QStringLiteral("combo#1")));
        auto* pPrevLabel = qobject_cast<LabelWidget*>(pCanvas->previewOf(QStringLiteral("label#1")));
        expect(pPrevSpin && pPrevSpin->shownText() == QStringLiteral("0.00"), "the spin preview is the real widget with a sample value and the decimals",
               pPrevSpin ? pPrevSpin->shownText() : QString());
        expect(pPrevCombo && pPrevCombo->comboBox()->currentText() == QStringLiteral("〈模式〉"), "the combo preview shows the expose name",
               pPrevCombo ? pPrevCombo->comboBox()->currentText() : QString());
        expect(pPrevLabel && pPrevLabel->text() == QStringLiteral("〈分数〉"), "a linked label preview shows the expose name", pPrevLabel ? pPrevLabel->text() : QString());
        expect(pPrevSpin && pPrevSpin->testAttribute(Qt::WA_TransparentForMouseEvents) && pPrevSpin->spinBox()->focusPolicy() == Qt::NoFocus, "previews take no mouse and no focus");
    }
    // ---- 20261019 ZJH Q14d 评审 B：视图对工程师只读——参数控件灰、悬停说只读（先核读写时可改：此刻不受控）----
    {
        const auto spinCount = [pWin] {   // 20261019 ZJH 上屏的「计数」调整框
            ParamSpinWidget* pFound = nullptr;
            for (ParamSpinWidget* p : pWin->findChildren<ParamSpinWidget*>()) if (p->isVisible() && p->exposeName() == QStringLiteral("计数")) pFound = p;
            return pFound;
        };
        pWin->setUiDoc(exposeDoc());
        pump(250);
        ParamSpinWidget* pSpinRw = spinCount();
        expect(pSpinRw && pSpinRw->spinBox()->isEnabled(), "read/write view: the spin can be edited", pSpinRw ? pSpinRw->toolTip() : QString());
        UiDoc dRo = exposeDoc();
        for (UiView& v : dRo.vecViews) v.arrAccess[static_cast<int>(Role::Engineer)] = UiAccess::Read;
        pWin->setUiDoc(dRo);
        pump(250);
        ParamSpinWidget* pSpinRo = spinCount();
        expect(pSpinRo && !pSpinRo->spinBox()->isEnabled() && pSpinRo->toolTip() == QStringLiteral("这个视图对「工程师」只读"), "read-only view: a parameter spin is grey and says so",
               pSpinRo ? pSpinRo->toolTip() : QString());
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261019 ZJH 场景 system（Q14b）
int scenarioSystem() {
    auto* pRig = new DesignUiRig();   // 20261019 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261019 ZJH 工程师：能接管
    quartz::foundation::Audit::setUser(QStringLiteral("eng"));   // 20261019 ZJH 换人时组合根设审计执行者（接管人记在它头上）；子进程里自己设
    pump(150);
    // ---- ① 没给运行时：全灰、说清楚 ----
    pWin->setUiDoc(systemDoc());
    pump(200);
    QPointer<RunControlWidget> pRun = pWin->findChild<RunControlWidget*>();
    QPointer<LineStateWidget> pState = pWin->findChild<LineStateWidget*>();
    QPointer<TakeOverWidget> pTake = pWin->findChild<TakeOverWidget*>();
    ButtonPanel* pToggle = findButton(pWin, "toggleRun", false);
    ButtonPanel* pToggleLabeled = findButton(pWin, "toggleRun", true);
    ButtonPanel* pPatrol = findButton(pWin, "goldenPatrol", false);
    ButtonPanel* pAck = findButton(pWin, "ackAlarms", false);
    expect(pRun && pState && pTake && pToggle && pToggleLabeled && pPatrol && pAck, "system widgets and the four buttons are built");
    if (!pRun || !pState || !pTake || !pToggle || !pToggleLabeled || !pPatrol || !pAck) return 1;
    expect(pRun->isVisible() && pState->isVisible() && pTake->isVisible(), "system widgets are on screen");
    expect(pRun->geometry() == pRig->mapped(QRect(0, 0, 360, 160)), "the run control is placed by its design rect", rectText(pRun->geometry()));
    const QString strNoLine = QStringLiteral("没有产线运行时");
    expect(!pRun->runEnabled() && !pRun->singleEnabled() && pRun->tipAt(pRun->runRect().center()) == strNoLine,
           "without a runtime the run control is grey and says why", pRun->tipAt(pRun->runRect().center()));
    expect(pState->shownText() == QStringLiteral("—") && pState->toolTip() == strNoLine, "without a runtime the state block shows a dash", pState->shownText());
    expect(!pTake->switchEnabled() && pTake->toolTip() == strNoLine, "without a runtime the switch is grey");
    expect(!pToggle->buttonEnabled() && pToggle->tip() == strNoLine, "without a runtime the start/stop button is grey", pToggle->tip());
    expect(pAck->buttonEnabled(), "the ack button does not need the line");

    // ---- ② 接上运行时（不受控、就绪）----
    auto* pFake = new SystemLineFake;   // 20261019 ZJH 假产线（不释放）
    auto* pRt = new qv::LineRuntime;    // 20261019 ZJH 产线运行时（不释放）
    pRt->setSteps(pFake->steps());
    auto* pHub = new qv::LineResultHub;   // 20261019 ZJH 结果汇集器（单次运行收尾要它；不释放）
    pRt->setResultHub(pHub);
    auto* pAudit = new QStringList;   // 20261019 ZJH 记下的审计（「做了什么 -> 到」，不释放）
    pRt->setAuditFn([pAudit](const QString&, const QString& w, const QString&, const QString& t) { pAudit->append(w + QStringLiteral(" -> ") + t); });
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pWin->setLineRuntime(pRt);
    pump(150);
    expect(pRun->runCommand() == qv::LineCommand::StartContinuous && pRun->runEnabled() && pRun->singleEnabled(), "ready: start and run-once are enabled");
    expect(pRun->tipAt(pRun->runRect().center()) == QStringLiteral("启动产线"), "ready: the run button tip is the top bar's", pRun->tipAt(pRun->runRect().center()));
    expect(pRun->tipAt(QPoint(1, 1)).isEmpty(), "no tip outside the two buttons");
    // 20261028 ZJH P3-e（审核 V8）：缺省色改成空 = 跟主题——停止那套是面板色、运行那套是 OK 色（原 MERLIC 灰 / 绿）
    expect(pState->shownText() == QStringLiteral("就绪") && pState->shownBackground() == Theme::instance().tokens().colorPanel,
           "ready: the state block uses the stopped look", pState->shownText() + QLatin1Char(' ') + pState->shownBackground().name());
    expect(!pTake->switchEnabled() && !pTake->isOn() && pTake->toolTip().contains(QStringLiteral("不用接管")), "uncontrolled: the switch is grey and says no takeover is needed");
    expect(pToggle->text() == QStringLiteral("启动") && pToggle->buttonEnabled(), "ready: the unlabeled start/stop button says start", pToggle->text());
    expect(pToggleLabeled->text() == QStringLiteral("开关") && pToggleLabeled->buttonEnabled(), "a labeled start/stop button keeps its label", pToggleLabeled->text());
    expect(!pPatrol->buttonEnabled() && pPatrol->tip().contains(QStringLiteral("没接上精度体检")), "no precision page: the patrol button is grey and says why", pPatrol->tip());
    expect(pPatrol->text() == QStringLiteral("金标巡检"), "a grey patrol button keeps its title (no text to change to)", pPatrol->text());   // 20261019 ZJH 变异表 M15
    // 20261019 ZJH 评审 B-T9：就绪时单次那颗的悬停全等（三条不能按的分支也都带「运行一次」几个字）
    expect(pRun->tipAt(pRun->singleRect().center()) == QStringLiteral("运行一次：参与工位各出一条结果，做完回到就绪"), "ready: the run-once tip is exact",
           pRun->tipAt(pRun->singleRect().center()));
    devShot(pWin, "sys_ready");   // 20261019 ZJH 开发看样子：就绪

    // ---- ③ 执行控制「连续」：启动 → 运行中 ----
    tapAt(pRun, pRun->runRect().center());
    // 20261019 ZJH 评审 B-T2：点了排在事件循环里——点完当场还没执行（控件自己的鼠标处理先返回；直连时这里已经在跑了）
    expect(pRt->state() == qv::LineState::Ready, "the click is queued: nothing has run before the event loop turns", qv::lineStateName(pRt->state()));
    pump(200);
    expect(pRt->state() == qv::LineState::Running, "the run control starts the line", qv::lineStateName(pRt->state()));
    expect(pRun->runCommand() == qv::LineCommand::Stop && pRun->runEnabled() && !pRun->singleEnabled(), "running: the run button stops and run-once is grey");
    expect(pState->shownText() == QStringLiteral("运行中") && pState->shownBackground() == Theme::instance().tokens().colorOk,   // 20261028 ZJH P3-e：缺省跟主题 OK 色
           "running: the state block uses the running look", pState->shownText());
    expect(pToggle->text() == QStringLiteral("停止") && pToggleLabeled->text() == QStringLiteral("开关"),
           "running: the unlabeled button says stop, the labeled one keeps its label", pToggle->text());
    devShot(pWin, "sys_running");   // 20261019 ZJH 开发看样子：运行中
    // ---- ④ 再点：停止；绑定按钮启停同一条路 ----
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "the run control stops the line", qv::lineStateName(pRt->state()));
    tapAt(pRun, QPoint(1, 1));   // 20261019 ZJH 点在两颗按钮外面：什么都不做
    pump(150);
    expect(pRt->state() == qv::LineState::Ready, "a click outside the buttons does nothing");
    clickButton(pToggle);
    expect(pRt->state() == qv::LineState::Ready, "the bound button is queued too: nothing has run yet");   // 20261019 ZJH 评审 B-T2
    pump(200);
    expect(pRt->state() == qv::LineState::Running, "the bound start/stop button starts the line");
    clickButton(pToggleLabeled);
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "the labeled start/stop button stops it");
    // ---- ④b 点了之后、排队那一拍之前产线已经起了（评审 A-I1）：「连续」那颗点的时候画的是「启动」，此刻按下去是「停止」——不执行、底栏说一句 ----
    {
        tapAt(pRun, pRun->runRect().center());   // 20261019 ZJH 看到的是「启动」（排队）
        pRt->submit(qv::LineCommand::StartContinuous, qv::LineCaller{qv::LineSource::Ui, QString()}, qv::LineArgs{}, [](const qv::LineResult&) {});   // 20261019 ZJH 别处先起了线
        expect(pRt->state() == qv::LineState::Running, "the line was started elsewhere before the queued click ran");
        pump(200);
        auto* pFooterRace = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
        expect(pRt->state() == qv::LineState::Running, "the queued click does not stop a line it saw as stopped", qv::lineStateName(pRt->state()));
        expect(pFooterRace && pFooterRace->hintText().contains(QStringLiteral("刚变了")), "the footer says the state just changed",
               pFooterRace ? pFooterRace->hintText() : QString());
        tapAt(pRun, pRun->runRect().center());   // 20261019 ZJH 这回看到的是「停止」
        pump(200);
        expect(pRt->state() == qv::LineState::Ready, "a fresh click stops it");
    }

    // ---- ⑤ 单次运行 ----
    tapAt(pRun, pRun->singleRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::SingleExecution, "run-once enters single execution", qv::lineStateName(pRt->state()));
    expect(pState->shownText() == QStringLiteral("单次运行") && pState->shownBackground() == Theme::instance().tokens().colorOk,   // 20261028 ZJH P3-e：缺省跟主题 OK 色
           "a single job uses the running look", pState->shownText());
    expect(!pRun->singleEnabled() && pRun->runCommand() == qv::LineCommand::Stop, "during the job run-once is grey and the run button stops");
    tapAt(pRun, pRun->singleRect().center());   // 20261019 ZJH 灰的那颗点了不算
    pump(150);
    expect(pRt->state() == qv::LineState::SingleExecution, "a grey run-once button does nothing");
    qv::RunRecord rec;   // 20261019 ZJH 参与工位出记录 → 汇集器说齐了
    rec.strStation = QStringLiteral("S1");
    rec.bHasFrame = true;
    rec.bOk = true;
    pHub->onRecord(rec);
    pump(300);
    expect(pRt->state() == qv::LineState::Ready, "the job finished: back to ready", qv::lineStateName(pRt->state()));
    expect(pRun->singleEnabled() && pState->shownText() == QStringLiteral("就绪"), "after the job the run control and the block are back to ready");

    // ---- ⑥ 受 PLC 控制：灰；拨开关接管 → 能控制；拨回交还 ----
    pRt->setRemoteControlled(true);
    pump(150);
    expect(!pRun->runEnabled() && !pRun->singleEnabled(), "remote: the run control is grey");
    // 20261019 ZJH 评审 B-T9：全等（连续那颗的悬停也带「PLC」）
    expect(pRun->tipAt(pRun->singleRect().center()) == QStringLiteral("产线由 PLC 控制：接管后才能在本机运行一次"), "remote: the run-once tip names the controller",
           pRun->tipAt(pRun->singleRect().center()));
    expect(pState->shownText() == QStringLiteral("就绪") && pState->toolTip().contains(QStringLiteral("PLC")),
           "remote: the block shows only the state, the tooltip names the controller", pState->shownText());
    expect(pTake->switchEnabled() && !pTake->isOn() && pTake->trackColor() == Theme::instance().tokens().colorTextDim,   // 20261028 ZJH P3-e：关的缺省跟主题次要字色
           "remote: the switch can be flipped and is off", pTake->trackColor().name());
    // ---- 20261019 ZJH Q14d 评审 B：视图对工程师只读——接管开关、金标巡检灰，悬停说只读（之后换回读写的文档，指针重取）----
    {
        UiDoc dRo = systemDoc();
        dRo.vecViews[0].arrAccess[static_cast<int>(Role::Engineer)] = UiAccess::Read;
        pWin->setUiDoc(dRo);
        pump(250);
        auto* pTakeRo = pWin->findChild<TakeOverWidget*>();
        ButtonPanel* pPatrolRo = findButton(pWin, "goldenPatrol", false);
        expect(pTakeRo && !pTakeRo->switchEnabled() && pTakeRo->toolTip() == QStringLiteral("这个视图对「工程师」只读"), "read-only view: the takeover switch is grey and says so",
               pTakeRo ? pTakeRo->toolTip() : QString());
        expect(pPatrolRo && !pPatrolRo->buttonEnabled() && pPatrolRo->tip() == QStringLiteral("这个视图对「工程师」只读"), "read-only view: the patrol button is grey",
               pPatrolRo ? pPatrolRo->tip() : QString());
        pWin->setUiDoc(systemDoc());
        pump(250);
        pRun = pWin->findChild<RunControlWidget*>();
        pState = pWin->findChild<LineStateWidget*>();
        pTake = pWin->findChild<TakeOverWidget*>();
        pToggle = findButton(pWin, "toggleRun", false);
        pToggleLabeled = findButton(pWin, "toggleRun", true);
        pPatrol = findButton(pWin, "goldenPatrol", false);
        pAck = findButton(pWin, "ackAlarms", false);
        if (!pRun || !pState || !pTake || !pToggle || !pToggleLabeled || !pPatrol || !pAck) return 1;
        expect(pTake->switchEnabled(), "back to read/write the switch can be flipped again");
    }
    expect(!pToggle->buttonEnabled(), "remote: the start/stop button is grey");
    tapAt(pRun, pRun->runRect().center());   // 20261019 ZJH 灰的连续那颗点了不算
    pump(150);
    expect(pRt->state() == qv::LineState::Ready, "a grey run button does nothing");
    tapAt(pTake, pTake->trackRect().center());
    pump(200);
    expect(pRt->takenOver(), "flipping the switch takes the line over");
    expect(pTake->isOn() && pTake->trackColor() == Theme::instance().tokens().colorOk, "taken over: the switch is on", pTake->trackColor().name());   // 20261028 ZJH P3-e：开的缺省跟主题 OK 色
    expect(pTake->toolTip().contains(QStringLiteral("eng")), "taken over: the tooltip names who took over", pTake->toolTip());
    expect(pRun->runEnabled() && pRun->singleEnabled() && pToggle->buttonEnabled(), "taken over: the run control and the button are enabled again");
    devShot(pWin, "sys_taken");   // 20261019 ZJH 开发看样子：接管
    expect(pAudit->join(QLatin1Char('|')).contains(QStringLiteral("接管产线")), "the takeover is audited", pAudit->join(QLatin1Char('|')));
    tapAt(pTake, pTake->trackRect().center());
    pump(200);
    expect(!pRt->takenOver() && !pTake->isOn(), "flipping back releases the line");
    expect(pAudit->join(QLatin1Char('|')).contains(QStringLiteral("交还控制")), "the release is audited");
    // ---- ⑥b 运行态菜单的「接管产线 / 交还」与开关是同一条路：菜单接管、开关跟着开；菜单交还、开关跟着关 ----
    if (auto* pBar = pWin->findChild<TopBar*>()) {
        choosePopupLater(QStringLiteral("接管产线"));
        emit pBar->runChipClicked();
        pump(300);
        expect(pRt->takenOver() && pTake->isOn(), "the chip menu takes over and the switch follows");
        choosePopupLater(QStringLiteral("交还"));
        emit pBar->runChipClicked();
        pump(300);
        expect(!pRt->takenOver() && !pTake->isOn(), "the chip menu returns control and the switch follows");
    } else {
        expect(false, "top bar exists");
    }
    // ---- ⑥b2 拨开关想接管、排队那一拍之前已经接管了（评审 B-D9）：什么都不做、不再说一遍「已接管」----
    {
        auto* pFooterTake = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
        if (pFooterTake) pFooterTake->showHint(QStringLiteral("marker"), 0);   // 20261019 ZJH 先打一个记号
        tapAt(pTake, pTake->trackRect().center());   // 20261019 ZJH 想接管（排队）
        QString strWhy;   // 20261019 ZJH 排队那一拍执行之前，别处已经接管了
        expect(pRt->takeOver(QStringLiteral("eng"), qv::TakeOverOrigin::Manual, &strWhy), "taken over elsewhere before the queued flip ran", strWhy);
        pump(200);
        expect(pRt->takenOver() && pTake->isOn(), "still taken over");
        expect(pFooterTake && pFooterTake->hintText() == QStringLiteral("marker"), "a queued take-over of a line already taken over says nothing",
               pFooterTake ? pFooterTake->hintText() : QString());
        pRt->release(qv::ReleaseReason::Manual);   // 20261019 ZJH 收回（下一段从没接管开始）
        pump(100);
    }
    // ---- ⑥c 拨开关与状态变化撞车（评审 B-T10）：「想交还」排在事件循环里时产线已经交还了——什么都不做、不说「已交还」----
    {
        QString strWhy;   // 20261019 ZJH 先接管回来
        expect(pRt->takeOver(QStringLiteral("eng"), qv::TakeOverOrigin::Manual, &strWhy) && pTake && pTake->isOn(), "taken over again for the race", strWhy);
        pump(100);
        auto* pFooterRace = pWin->findChild<StatusFooter*>();   // 20261019 ZJH 底栏
        if (pFooterRace) pFooterRace->showHint(QStringLiteral("marker"), 0);   // 20261019 ZJH 先打一个记号
        tapAt(pTake, pTake->trackRect().center());   // 20261019 ZJH 想交还（排队）
        pRt->release(qv::ReleaseReason::Manual);      // 20261019 ZJH 排队那一拍执行之前，产线已经交还了
        pump(200);
        expect(!pRt->takenOver(), "released");
        expect(pFooterRace && pFooterRace->hintText() == QStringLiteral("marker"), "a queued release after the line was already released says nothing",
               pFooterRace ? pFooterRace->hintText() : QString());
    }
    // ---- ⑦ 操作员没有接管能力：拨不动（没有提权函数时 require 直接拒），底栏说要谁 ----
    PermGuard::instance().logout();
    pump(200);
    expect(pTake && pTake->switchEnabled(), "the operator sees the same switch (flipping asks for a login)");
    tapAt(pTake, pTake->trackRect().center());
    pump(200);
    expect(!pRt->takenOver() && !pTake->isOn(), "an operator cannot take over: the switch stays off");
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("工程师或管理员")), "the footer says who may take over", pFooter ? pFooter->hintText() : QString());
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(200);
    pRt->setRemoteControlled(false);
    pump(150);

    // ---- ⑧ 出错：连续那颗是复位、字块用主题 NG 色 ----
    pFake->bStartOk = false;
    answerModalLater(QStringLiteral("OK"), 300);   // 20261019 ZJH 启动失败弹的警告框（标准按钮 OK）
    tapAt(pRun, pRun->runRect().center());
    pump(700);
    expect(pRt->state() == qv::LineState::Error, "a failing start enters error", qv::lineStateName(pRt->state()));
    expect(pRun->runCommand() == qv::LineCommand::Reset && pRun->runEnabled(), "error: the run button resets");
    expect(pState->shownText() == QStringLiteral("出错") && pState->shownBackground() == Theme::instance().tokens().colorNg,
           "error: the state block uses the theme NG colour", pState->shownText() + QLatin1Char(' ') + pState->shownBackground().name());
    expect(pState->toolTip().contains(QStringLiteral("camera X failed")), "error: the reason is in the tooltip", pState->toolTip());
    expect(pToggle->text() == QStringLiteral("复位"), "error: the start/stop button says reset", pToggle->text());
    devShot(pWin, "sys_error");   // 20261019 ZJH 开发看样子：出错
    pFake->bStartOk = true;
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "reset from the run control brings the line back to ready", qv::lineStateName(pRt->state()));
    // ---- ⑧b 卸载配方（Q14b 变异 R24：系统控件的事实里要带「已卸载」）：字块写「未装配（已卸载）」，复位装回来 ----
    pRt->submit(qv::LineCommand::UnprepareRecipe, qv::LineCaller{qv::LineSource::Ui, QString()}, qv::LineArgs{}, [](const qv::LineResult&) {});
    pump(150);
    expect(pRt->unprepared() && pState->shownText() == QStringLiteral("未装配（已卸载）"), "unprepared: the state block says the recipe was unloaded", pState->shownText());
    pRt->submit(qv::LineCommand::Reset, qv::LineCaller{qv::LineSource::Ui, QString()}, qv::LineArgs{}, [](const qv::LineResult&) {});
    pump(200);
    expect(pRt->state() == qv::LineState::Ready && !pRt->unprepared(), "a reset assembles again", qv::lineStateName(pRt->state()));

    // ---- ⑨ 忙（优雅停止在等装配动作）：全灰、字块用主题警示色 ----
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Running, "started again");
    pFake->strBusy = QStringLiteral("取料");
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->busy(), "the graceful stop waits for the action");
    expect(!pRun->runEnabled() && !pRun->singleEnabled() && !pToggle->buttonEnabled(), "busy: the run control and the button are grey");
    expect(pState->shownBackground() == Theme::instance().tokens().colorWarnFill && pState->shownTextColor() == Theme::instance().tokens().colorOnWarn,
           "busy: the state block uses the warning colours", pState->shownText());
    devShot(pWin, "sys_busy");   // 20261019 ZJH 开发看样子：忙
    pFake->strBusy.clear();
    const bool bStopped = [pRt] {
        QElapsedTimer t;
        t.start();
        while (t.elapsed() < 3000 && (pRt->busy() || pRt->state() != qv::LineState::Ready)) pump(50);
        return !pRt->busy() && pRt->state() == qv::LineState::Ready;
    }();
    expect(bStopped, "the stop completes once the action is done");
    expect(pRun->runEnabled() && pRun->runCommand() == qv::LineCommand::StartContinuous, "after the stop the run control can start again");

    // ---- ⑩ 确认报警按钮 ----
    auto* pAlarms = new AlarmCenter;   // 20261019 ZJH 报警台账（不释放）
    pWin->setAlarmCenter(pAlarms);
    pAlarms->raise(AlarmLevel::Warn, QStringLiteral("S1"), QStringLiteral("a"));
    pAlarms->raise(AlarmLevel::Error, QStringLiteral("S2"), QStringLiteral("b"));
    clickButton(pAck);
    pump(150);
    expect(pAlarms->activeCount() == 0, "the ack button acknowledges all alarms", QString::number(pAlarms->activeCount()));
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("已确认 2 条报警")), "the footer says how many", pFooter ? pFooter->hintText() : QString());

    // ---- ⑪ 属性重配：竖排、不显示单次；执行状态自定义两套字 ----
    pWin->setUiDoc(systemDoc(true));
    pump(200);
    pRun = pWin->findChild<RunControlWidget*>();
    pState = pWin->findChild<LineStateWidget*>();
    expect(pRun && pState, "the custom document rebuilds the widgets");
    if (!pRun || !pState) return 1;
    expect(!pRun->singleShown() && pRun->singleRect().isEmpty(), "showSingle off hides the run-once button");
    devShot(pWin, "sys_custom");   // 20261019 ZJH 开发看样子：竖排、不显示单次、自定义字
    expect(pState->shownText() == QStringLiteral("待机"), "the stopped look uses its own text", pState->shownText());
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Running && pState->shownText() == QStringLiteral("生产中"), "the running look uses its own text", pState->shownText());
    tapAt(pRun, pRun->runRect().center());
    pump(200);
    expect(pRt->state() == qv::LineState::Ready, "stopped again");

    // ---- ⑫ 设计页预览：三种都是真控件、画示意状态（就绪、能启动、能单次、可拨的关）、不收鼠标；
    //      评审 B-T8：用自定义的那份——预览按属性配（不显示单次、停止那套的字），会话里改了属性预览跟着变 ----
    {
        UiEditSession session(systemDoc(true));   // 20261019 ZJH 编辑会话（只给预览用）
        auto* pCanvas = new UiDesignCanvas;   // 20261019 ZJH 顶层工作区
        pCanvas->resize(1200, 800);
        pCanvas->setSession(&session);
        pCanvas->show();
        pump(200);
        auto* pPrevRun = qobject_cast<RunControlWidget*>(pCanvas->previewOf(QStringLiteral("runControl#1")));
        auto* pPrevState = qobject_cast<LineStateWidget*>(pCanvas->previewOf(QStringLiteral("lineState#1")));
        auto* pPrevTake = qobject_cast<TakeOverWidget*>(pCanvas->previewOf(QStringLiteral("takeOver#1")));
        expect(pPrevRun && pPrevState && pPrevTake, "the designer previews the three kinds with the real widgets");
        if (pPrevRun && pPrevState && pPrevTake) {
            expect(pPrevRun->runCommand() == qv::LineCommand::StartContinuous && pPrevRun->runEnabled() && pPrevRun->singleEnabled(), "preview: a ready line");
            expect(!pPrevRun->singleShown(), "preview: configured from the props (run-once hidden)");
            expect(pPrevState->shownText() == QStringLiteral("待机"), "preview: the stopped look with its own text", pPrevState->shownText());
            expect(!pPrevTake->isOn() && pPrevTake->switchEnabled(), "preview: a switch that could be flipped");
            expect(pPrevRun->testAttribute(Qt::WA_TransparentForMouseEvents) && pPrevTake->testAttribute(Qt::WA_TransparentForMouseEvents), "previews do not take the mouse");
            QString strWhy;   // 20261019 ZJH 会话里改属性：未接管时底色
            expect(session.setProp(QStringLiteral("takeOver#1"), QStringLiteral("bgOff"), QStringLiteral("#00ff00"), &strWhy), "set the off colour", strWhy);
            pCanvas->syncFromSession();   // 20261019 ZJH 工作区不自己接会话：设计页每次改完调它（UiDesignerPage），这里照做
            pump(150);
            auto* pPrevTake2 = qobject_cast<TakeOverWidget*>(pCanvas->previewOf(QStringLiteral("takeOver#1")));   // 20261019 ZJH 重建了就取新的
            expect(pPrevTake2 && pPrevTake2->trackColor() == QColor(QStringLiteral("#00ff00")), "the preview follows the edited prop",
                   pPrevTake2 ? pPrevTake2->trackColor().name() : QString());
        }
        pCanvas->setSession(nullptr);   // 20261019 ZJH 会话先于工作区析构：先摘
        delete pCanvas;
    }
    return g_nFails == 0 ? 0 : 1;
}

// ============================================================================
// 20261019 ZJH Q14b 评审补 场景 syswidgets：控件本身（不接运行画面）
// ============================================================================

// 20261019 ZJH 在部件上一点合成一次按下 / 松开 / 双击（分开发：造「按下之后状态变了再松开」的时序）
void mouseAt(QWidget* w, QEvent::Type eType, const QPoint& pt) {
    const Qt::MouseButtons eButtons = eType == QEvent::MouseButtonRelease ? Qt::MouseButtons() : Qt::MouseButtons(Qt::LeftButton);   // 20261019 ZJH 松开时没有按着的键
    QMouseEvent ev(eType, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, eButtons, Qt::NoModifier);
    QApplication::sendEvent(w, &ev);
}

// 20261019 ZJH 两个颜色是否近似（抗锯齿、透明度合成之后取像素）
bool nearColor(const QColor& a, const QColor& b, int nTol) {
    return std::abs(a.red() - b.red()) <= nTol && std::abs(a.green() - b.green()) <= nTol && std::abs(a.blue() - b.blue()) <= nTol;
}

// 20261019 ZJH 部件某一点此刻画出来的颜色（grab 整个部件再取像素；按设备像素比换算）
QColor pixelAt(QWidget* w, const QPoint& pt) {
    const QImage img = w->grab().toImage();
    const qreal dDpr = img.devicePixelRatio();
    return img.pixelColor(QPoint(qRound(pt.x() * dDpr), qRound(pt.y() * dDpr)));
}

// 20261019 ZJH 场景 syswidgets（Q14b 评审补）
int scenarioSysWidgets() {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    const LineWidgetState stReady = lineWidgetStatePreview();   // 20261019 ZJH 就绪、能启动、能单次、可拨的关
    // ---- 执行控制：布局（B-T4）、小尺寸（A-M4）、背景（B-T6）----
    RunControlWidget run;
    run.resize(200, 80);
    run.configure(uiDefaultProps(QStringLiteral("runControl")));
    run.setLineState(stReady);
    run.show();
    pump(50);
    const QPoint ptSingle = run.singleRect().center();
    const QPoint ptRun = run.runRect().center();
    expect(ptSingle.x() < ptRun.x() && std::abs(ptSingle.y() - ptRun.y()) <= 1, "horizontal: run-once on the left of run",
           rectText(run.singleRect()) + QLatin1Char(' ') + rectText(run.runRect()));
    QVariantMap mapV = uiDefaultProps(QStringLiteral("runControl"));
    mapV.insert(QStringLiteral("layout"), QStringLiteral("vertical"));
    RunControlWidget runV;
    runV.resize(80, 200);
    runV.configure(mapV);
    expect(runV.singleRect().center().y() < runV.runRect().center().y() && std::abs(runV.singleRect().center().x() - runV.runRect().center().x()) <= 1,
           "vertical: run-once above run", rectText(runV.singleRect()) + QLatin1Char(' ') + rectText(runV.runRect()));
    RunControlWidget runSmall;
    runSmall.resize(50, 20);
    runSmall.configure(uiDefaultProps(QStringLiteral("runControl")));
    expect(runSmall.singleRect().width() >= 12 && runSmall.runRect().width() >= 12, "50 x 20: both circles are big enough to hit",
           rectText(runSmall.singleRect()) + QLatin1Char(' ') + rectText(runSmall.runRect()));
    expect(run.shownBackground() == t.colorPanel, "an empty background follows the theme panel colour", run.shownBackground().name());
    QVariantMap mapBg = uiDefaultProps(QStringLiteral("runControl"));
    mapBg.insert(QStringLiteral("background"), QStringLiteral("#123456"));
    runSmall.configure(mapBg);
    expect(runSmall.shownBackground() == QColor(QStringLiteral("#123456")), "a configured background is used", runSmall.shownBackground().name());

    // ---- 按下 / 松开 / 双击（B-T5、A-I1、A-I2、A-M4）----
    int nRun = 0;      // 20261019 ZJH 连续那颗发了几次
    int nSingle = 0;   // 20261019 ZJH 单次那颗发了几次
    int nSeen = -1;    // 20261019 ZJH 最近一次带出来的命令
    QObject::connect(&run, &RunControlWidget::runClicked, [&nRun, &nSeen](int nCmd) { ++nRun; nSeen = nCmd; });
    QObject::connect(&run, &RunControlWidget::singleClicked, [&nSingle] { ++nSingle; });
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1 && nSeen == static_cast<int>(qv::LineCommand::StartContinuous), "a click on run emits once with the command it showed", QString::number(nSeen));
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nRun == 1 && nSingle == 0, "pressing one button and releasing on the other does nothing");
    mouseAt(&run, QEvent::MouseButtonPress, ptSingle);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nSingle == 1, "a click on run-once emits once");
    LineWidgetState stStop = stReady;   // 20261019 ZJH 在跑：连续那颗是停止
    stStop.eRunCmd = qv::LineCommand::Stop;
    stStop.strRunText = QStringLiteral("停止");
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    run.setLineState(stStop);   // 20261019 ZJH 评审 A-I1：按住期间命令换了
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1, "the command changed while pressed: releasing does nothing");
    LineWidgetState stGrey = stReady;   // 20261019 ZJH 连续那颗灰
    stGrey.bRunEnabled = false;
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);
    run.setLineState(stGrey);    // 20261019 ZJH 按住期间变灰
    run.setLineState(stReady);   // 20261019 ZJH 松开前又可按（同一条命令）
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1, "greyed while pressed cancels the press even if it is enabled again before release");
    run.setLineState(stGrey);
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);   // 20261019 ZJH 灰着按下
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 1, "pressed while grey: enabling before release does not make it a click");
    LineWidgetState stSingleGrey = stReady;   // 20261019 ZJH Q14b 变异 W05：单次那颗灰着按下、松开前变可按——同样不算
    stSingleGrey.bSingleEnabled = false;
    run.setLineState(stSingleGrey);
    mouseAt(&run, QEvent::MouseButtonPress, ptSingle);
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nSingle == 1, "run-once pressed while grey: enabling before release does not make it a click", QString::number(nSingle));
    LineWidgetState stNoSingle = stReady;   // 20261019 ZJH 单次那颗灰
    stNoSingle.bSingleEnabled = false;
    mouseAt(&run, QEvent::MouseButtonPress, ptSingle);
    run.setLineState(stNoSingle);
    run.setLineState(stReady);
    mouseAt(&run, QEvent::MouseButtonRelease, ptSingle);
    expect(nSingle == 1, "run-once greyed while pressed: nothing");
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);         // 20261019 ZJH 评审 A-I2：双击 = 按下、松开、双击、松开
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    mouseAt(&run, QEvent::MouseButtonDblClick, ptRun);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 2, "a double click counts as one click", QString::number(nRun));
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);         // 20261019 ZJH 评审 A-M4：按住时被藏起来
    run.hide();
    run.show();
    pump(30);
    mouseAt(&run, QEvent::MouseButtonRelease, ptRun);
    expect(nRun == 2, "hidden while pressed: the press is dropped");

    // ---- 悬停提示事件（变异表 M30）----
    {
        QHelpEvent ev(QEvent::ToolTip, ptSingle, run.mapToGlobal(ptSingle));   // 20261019 ZJH 停在单次那颗上
        QApplication::sendEvent(&run, &ev);
        pump(30);
        expect(QToolTip::text() == stReady.strSingleTip, "hovering run-once shows its own tip", QToolTip::text());
        QHelpEvent evRun(QEvent::ToolTip, ptRun, run.mapToGlobal(ptRun));      // 20261019 ZJH 停在连续那颗上
        QApplication::sendEvent(&run, &evRun);
        pump(30);
        expect(QToolTip::text() == stReady.strRunTip, "hovering run shows the top bar's tip", QToolTip::text());
        QHelpEvent evOut(QEvent::ToolTip, QPoint(1, 1), run.mapToGlobal(QPoint(1, 1)));   // 20261019 ZJH 两颗外面
        QApplication::sendEvent(&run, &evOut);
        pump(500);   // 20261019 ZJH QToolTip::hideText 过约 300 ms 才真正收起
        expect(!QToolTip::isVisible() || QToolTip::text().isEmpty(), "hovering outside the buttons hides the tip", QToolTip::text());
    }

    // ---- 画法：图标随命令、灰掉、按下压暗（B-T6 取像素）----
    run.setLineState(stReady);
    pump(20);
    expect(nearColor(pixelAt(&run, ptRun), t.colorOnAccent, 40), "start: the centre of the run button is the white play icon", pixelAt(&run, ptRun).name());
    LineWidgetState stReset = stReady;   // 20261019 ZJH 复位：只画一圈箭头，中心是按钮色
    stReset.eRunCmd = qv::LineCommand::Reset;
    run.setLineState(stReset);
    pump(20);
    expect(nearColor(pixelAt(&run, ptRun), t.colorPrimary, 12), "reset: the centre is the button colour (only the ring is drawn)", pixelAt(&run, ptRun).name());
    run.setLineState(stStop);
    pump(20);
    expect(nearColor(pixelAt(&run, ptRun), t.colorOnAccent, 40), "stop: the centre is the white square", pixelAt(&run, ptRun).name());
    LineWidgetState stStopGrey = stStop;   // 20261019 ZJH 灰掉：降透明度
    stStopGrey.bRunEnabled = false;
    run.setLineState(stStopGrey);
    pump(20);
    expect(!nearColor(pixelAt(&run, ptRun), t.colorOnAccent, 40), "grey: the icon is faded", pixelAt(&run, ptRun).name());
    run.setLineState(stReady);
    const QPoint ptRing = ptRun + QPoint(qRound(run.runRect().width() * 0.42), 0);   // 20261019 ZJH 圆里、图标外的一点（启动图标的环在 0.33 直径处）
    pump(20);
    expect(nearColor(pixelAt(&run, ptRing), t.colorPrimary, 12), "idle: the button colour", pixelAt(&run, ptRing).name());
    mouseAt(&run, QEvent::MouseButtonPress, ptRun);   // 20261019 ZJH 按住
    pump(20);
    expect(nearColor(pixelAt(&run, ptRing), t.colorPrimary.darker(130), 12), "pressed: the button is darker", pixelAt(&run, ptRing).name());
    mouseAt(&run, QEvent::MouseButtonRelease, QPoint(1, 1));   // 20261019 ZJH 松在外面（不算点）
    pump(20);
    expect(nearColor(pixelAt(&run, ptRing), t.colorPrimary, 12) && nRun == 2, "released outside: back to the button colour, no click", pixelAt(&run, ptRing).name());

    // ---- 执行状态字块（B-T6 / B-T7）----
    LineStateWidget blk;
    blk.resize(180, 55);
    QVariantMap mapS = uiDefaultProps(QStringLiteral("lineState"));
    mapS.insert(QStringLiteral("textStopped"), QStringLiteral("待机"));
    mapS.insert(QStringLiteral("textRunning"), QStringLiteral("生产中"));
    blk.configure(mapS);
    blk.setLineState(lineWidgetStateWithoutLine());
    expect(blk.shownText() == QStringLiteral("—"), "no runtime: a dash even with a custom stopped text", blk.shownText());
    LineViewInput in;
    in.eState = qv::LineState::Error;
    in.strLastError = QStringLiteral("x");
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("出错") && blk.shownTextColor() == t.colorOnAccent, "error: the state text in white, custom texts not used", blk.shownText());
    in.eState = qv::LineState::Running;
    in.bBusy = true;
    in.strBusyLabel = QStringLiteral("停止中");
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("停止中"), "busy: the busy label, custom texts not used", blk.shownText());
    in.bBusy = false;
    blk.setLineState(lineWidgetStateOf(in));
    // 20261028 ZJH P3-e（审核 V8）：缺省色改成空 = 跟主题——运行 OK 色白字、停止面板底主题字色（原 MERLIC 绿 / 灰）
    expect(blk.shownText() == QStringLiteral("生产中") && blk.shownTextColor() == t.colorOnAccent && blk.shownBackground() == t.colorOk,
           "running: its own text, white on the theme OK colour by default", blk.shownText());
    in.eState = qv::LineState::Ready;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownText() == QStringLiteral("待机") && blk.shownTextColor() == t.colorText && blk.shownBackground() == t.colorPanel,
           "stopped: its own text, theme text on the panel by default", blk.shownText());
    QVariantMap mapSet = mapS;   // 20261028 ZJH P3-e：配了两套底色照用（彩底白字）
    mapSet.insert(QStringLiteral("bgRunning"), QStringLiteral("#008000"));
    mapSet.insert(QStringLiteral("bgStopped"), QStringLiteral("#7f7f7f"));
    blk.configure(mapSet);
    expect(blk.shownTextColor() == t.colorOnAccent && blk.shownBackground() == QColor(QStringLiteral("#7f7f7f")), "stopped: white on a configured stopped colour",
           blk.shownBackground().name());
    in.eState = qv::LineState::Running;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownBackground() == QColor(QStringLiteral("#008000")), "running: a configured running colour", blk.shownBackground().name());
    in.eState = qv::LineState::Ready;
    blk.setLineState(lineWidgetStateOf(in));
    QVariantMap mapClr = mapS;   // 20261019 ZJH 清空两套底色：运行回落主题 OK 色、停止回落面板色 + 主题字色（T1-b）
    mapClr.insert(QStringLiteral("bgRunning"), QString());
    mapClr.insert(QStringLiteral("bgStopped"), QString());
    blk.configure(mapClr);
    expect(blk.shownBackground() == t.colorPanel && blk.shownTextColor() == t.colorText, "cleared stopped colour: panel background, theme text colour",
           blk.shownBackground().name() + QLatin1Char(' ') + blk.shownTextColor().name());
    in.eState = qv::LineState::Running;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownBackground() == t.colorOk && blk.shownTextColor() == t.colorOnAccent, "cleared running colour: the theme OK colour", blk.shownBackground().name());
    mapClr.insert(QStringLiteral("color"), QStringLiteral("#ff0000"));   // 20261019 ZJH 配了字色：运行 / 停止两套用它，出错不用
    blk.configure(mapClr);
    expect(blk.shownTextColor() == QColor(QStringLiteral("#ff0000")), "running: the configured text colour");
    in.eState = qv::LineState::Ready;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownTextColor() == QColor(QStringLiteral("#ff0000")), "stopped: the configured text colour");
    in.eState = qv::LineState::Halted;
    blk.setLineState(lineWidgetStateOf(in));
    expect(blk.shownTextColor() == t.colorOnAccent && blk.shownBackground() == t.colorNg, "halted: NG background, white text (the configured colour is not used)");
    expect(blk.shownFont().pointSize() == 20 && !blk.shownFont().bold() && blk.shownFont().family() == t.strFontFamily, "default font: theme family, 20 pt, not bold",
           blk.shownFont().family());
    expect(blk.shownAlignment() == (Qt::AlignHCenter | Qt::AlignVCenter), "default alignment: centred");
    QVariantMap mapF = mapS;
    mapF.insert(QStringLiteral("fontPt"), 30);
    mapF.insert(QStringLiteral("bold"), true);
    mapF.insert(QStringLiteral("align"), QStringLiteral("left"));
    mapF.insert(QStringLiteral("valign"), QStringLiteral("bottom"));
    blk.configure(mapF);
    expect(blk.shownFont().pointSize() == 30 && blk.shownFont().bold(), "configured font size and bold");
    expect(blk.shownAlignment() == (Qt::AlignLeft | Qt::AlignBottom), "configured alignment: left, bottom");
    mapF.insert(QStringLiteral("align"), QStringLiteral("right"));
    mapF.insert(QStringLiteral("valign"), QStringLiteral("top"));
    blk.configure(mapF);
    expect(blk.shownAlignment() == (Qt::AlignRight | Qt::AlignTop), "configured alignment: right, top");

    // ---- 接管开关（B-T5 / B-T6 / A-I1 / A-I2 / A-M4）----
    TakeOverWidget sw;
    sw.resize(80, 40);
    sw.configure(uiDefaultProps(QStringLiteral("takeOver")));
    sw.show();
    LineViewInput inR;   // 20261019 ZJH 受控没接管：可拨的关
    inR.eState = qv::LineState::Ready;
    inR.bRemote = true;
    const LineWidgetState stOff = lineWidgetStateOf(inR);
    inR.bTakenOver = true;   // 20261019 ZJH 已接管：开
    inR.strTakenBy = QStringLiteral("eng");
    const LineWidgetState stOn = lineWidgetStateOf(inR);
    LineViewInput inFree;   // 20261019 ZJH 不受控：灰
    inFree.eState = qv::LineState::Ready;
    const LineWidgetState stFree = lineWidgetStateOf(inFree);
    sw.setLineState(stOff);
    expect(sw.handleRect().center().x() < QRectF(sw.trackRect()).center().x(), "off: the handle is on the left");
    // 20261028 ZJH P3-e（审核 V8）：缺省色改成空 = 跟主题（关 = 次要字色、句柄彩底白字、开 = OK 色；原 MERLIC 的 #3c3c3c / #ffffff / #78cc00）
    expect(sw.trackColor() == t.colorTextDim && sw.handleColor() == t.colorOnAccent, "off: the default colours follow the theme");
    sw.setLineState(stOn);
    expect(sw.handleRect().center().x() > QRectF(sw.trackRect()).center().x(), "on: the handle is on the right");
    expect(sw.trackColor() == t.colorOk, "on: the default on colour is the theme OK colour");
    QVariantMap mapC = uiDefaultProps(QStringLiteral("takeOver"));   // 20261019 ZJH 清空两种底色、句柄配绿
    mapC.insert(QStringLiteral("bgOn"), QString());
    mapC.insert(QStringLiteral("bgOff"), QString());
    mapC.insert(QStringLiteral("handle"), QStringLiteral("#00ff00"));
    sw.configure(mapC);
    expect(sw.trackColor() == t.colorOk && sw.handleColor() == QColor(QStringLiteral("#00ff00")), "cleared on colour follows the theme; configured handle colour");
    sw.setLineState(stOff);
    expect(sw.trackColor() == t.colorTextDim, "cleared off colour follows the theme");
    mapC.insert(QStringLiteral("handle"), QString());
    sw.configure(mapC);
    expect(sw.handleColor() == t.colorOnAccent, "cleared handle colour follows the theme");
    int nWant = 0;           // 20261019 ZJH 发了几次「想要的开合」
    bool bLastWant = false;  // 20261019 ZJH 最近一次想要的
    QObject::connect(&sw, &TakeOverWidget::toggleRequested, [&nWant, &bLastWant](bool b) { ++nWant; bLastWant = b; });
    const QPoint ptT = sw.trackRect().center();
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1 && bLastWant, "flipping an off switch asks to take over");
    sw.setLineState(stFree);
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "a grey switch does nothing");
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, QPoint(0, 0));   // 20261019 ZJH 松在轨道外（轨道四周留 2 px）
    expect(nWant == 1, "releasing outside the track does nothing");
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    sw.setLineState(stFree);   // 20261019 ZJH 评审 A-I1：按住期间变得不可拨
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "greyed while pressed: nothing");
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    sw.setLineState(stOn);     // 20261019 ZJH 评审 A-I1：按住期间开合变了
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "flipped by someone else while pressed: nothing");
    sw.setLineState(stFree);   // 20261019 ZJH Q14b 变异 W20：灰着按下、松开前变得可拨——不算
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 1, "pressed while grey: becoming flippable before release does nothing", QString::number(nWant));
    sw.setLineState(stOff);
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);    // 20261019 ZJH 评审 A-I2：双击只算一次
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    mouseAt(&sw, QEvent::MouseButtonDblClick, ptT);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 2, "a double click flips once", QString::number(nWant));
    mouseAt(&sw, QEvent::MouseButtonPress, ptT);    // 20261019 ZJH 评审 A-M4：按住时被藏起来
    sw.hide();
    sw.show();
    pump(30);
    mouseAt(&sw, QEvent::MouseButtonRelease, ptT);
    expect(nWant == 2, "hidden while pressed: the press is dropped");
    TakeOverWidget swTall;   // 20261019 ZJH 评审 A-M4：高大于宽——句柄不出轨道、开关两个位置不重叠
    swTall.resize(40, 80);
    swTall.setLineState(stOff);
    const QRectF rcHandleOff = swTall.handleRect();
    swTall.setLineState(stOn);
    const QRectF rcHandleOn = swTall.handleRect();
    const QRectF rcTrackTall(swTall.trackRect());
    expect(rcTrackTall.contains(rcHandleOff) && rcTrackTall.contains(rcHandleOn) && !rcHandleOff.intersects(rcHandleOn), "a tall switch keeps the handle inside the track");

    // ---- 绑定按钮：认不出的动作永远灰（变异表 M16）、不抢焦点（A-M2）----
    ButtonPanel btn;
    btn.configure({{QStringLiteral("action"), QStringLiteral("explode")}});
    btn.setActionState(ActionButtonState{true, QStringLiteral("X"), QStringLiteral("tip"), false});
    expect(!btn.buttonEnabled(), "an unknown action stays grey even when told it may be pressed");
    QPushButton* pInner = btn.findChild<QPushButton*>();
    expect(pInner && pInner->focusPolicy() == Qt::NoFocus, "bound buttons do not take focus");

    // ---- 报警面板两条确认路（B-T11）----
    {
        AlarmCenter center;   // 20261019 ZJH 报警台账
        AlarmPanel panel;
        panel.setCenter(&center);
        panel.resize(700, 300);
        panel.show();
        center.raise(AlarmLevel::Warn, QStringLiteral("S1"), QStringLiteral("a"));
        center.raise(AlarmLevel::Error, QStringLiteral("S2"), QStringLiteral("b"));
        pump(350);
        QPushButton* pAll = nullptr;   // 20261019 ZJH 「确认全部」
        for (QPushButton* p : panel.findChildren<QPushButton*>()) if (p->text().contains(QStringLiteral("确认"))) pAll = p;
        expect(pAll != nullptr, "the panel has an ack-all button");
        if (pAll) pAll->click();
        pump(350);
        expect(center.activeCount() == 0, "ack all acknowledges every alarm", QString::number(center.activeCount()));
        center.raise(AlarmLevel::Warn, QStringLiteral("S3"), QStringLiteral("c"));
        center.raise(AlarmLevel::Warn, QStringLiteral("S4"), QStringLiteral("d"));
        pump(350);
        auto* pTable = panel.findChild<QTableWidget*>();
        const auto findRow = [pTable](bool bAcked) {   // 20261019 ZJH 找一行：没确认的（格子写「确认」）/ 已确认的（「已确认 …」）
            if (!pTable) return -1;
            for (int r = 0; r < pTable->rowCount(); ++r) {
                const QTableWidgetItem* pCell = pTable->item(r, 4);
                if (!pCell) continue;
                if (!bAcked && pCell->text() == QStringLiteral("确认")) return r;
                if (bAcked && pCell->text().startsWith(QStringLiteral("已确认"))) return r;
            }
            return -1;
        };
        const int nRowOpen = findRow(false);
        expect(pTable && nRowOpen >= 0, "an open alarm row is listed");
        if (pTable && nRowOpen >= 0) emit pTable->cellClicked(nRowOpen, 4);
        pump(350);
        expect(center.activeCount() == 1, "clicking a row's ack cell acknowledges that alarm", QString::number(center.activeCount()));
        const int nRowDone = findRow(true);
        expect(nRowDone >= 0, "an acknowledged row is listed");
        if (pTable && nRowDone >= 0) emit pTable->cellClicked(nRowDone, 4);
        pump(150);
        expect(center.activeCount() == 1, "clicking an acknowledged row changes nothing", QString::number(center.activeCount()));
    }
    return g_nFails == 0 ? 0 : 1;
}

}  // namespace

// ============================================================================
// 20261022 ZJH 界面 P1 场景 uip1（docs/界面审核-2026-10-22.md）：右栏页签、顶栏报警徽标、顶栏「单次」
// ============================================================================
int scenarioUiP1() {
    auto* pRig = new DesignUiRig();   // 20261022 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    auto* pCenter = new AlarmCenter();   // 20261022 ZJH 报警中心（不释放）
    pWin->setAlarmCenter(pCenter);
    pWin->setUiDoc(UiDoc());   // 20261022 ZJH 检测出厂（操作员：view1）
    pump(200);
    SideTabsPanel* pSide = pWin->sideTabsPanel();
    auto* pAlarmPanel = pWin->findChild<AlarmPanel*>();
    auto* pBar = pWin->findChild<TopBar*>();
    QTabWidget* pTabs = pSide ? pSide->findChild<QTabWidget*>() : nullptr;
    expect(pSide && pAlarmPanel && pBar && pTabs, "side tabs, alarm panel, top bar exist");
    if (!pSide || !pAlarmPanel || !pBar || !pTabs) return g_nFails;
    // ---- ① 出厂：右栏页签上屏、三页、报警面板住在页签里 ----
    expect(pSide->isVisible(), "factory: the side tabs are on screen");
    expect(pSide->hasPage(QStringLiteral("tplStatus")) && pSide->hasPage(QStringLiteral("history")) && pSide->hasPage(QStringLiteral("alarm")),
           "factory: template, history and alarm pages");
    expect(pSide->isAncestorOf(pAlarmPanel), "factory: the alarm panel lives in the tabs");
    expect(pSide->currentPageId() == QStringLiteral("tplStatus"), "factory: the template page is shown first", pSide->currentPageId());
    expect(pSide->geometry() == pRig->mapped(QRect(902, 602, 298, 198)), "factory: the tabs take the old template-status cell", rectText(pSide->geometry()));
    // ---- ② 报警：徽标与页签条数 ----
    expect(pBar->alarmChipText().isEmpty(), "no alarm: the badge is hidden");
    pCenter->raise(AlarmLevel::Error, QStringLiteral("工位 S1"), QStringLiteral("连续 NG 3 件"));
    pCenter->raise(AlarmLevel::Warn, QStringLiteral("相机 C1"), QStringLiteral("重连中"));
    pump(100);
    expect(pBar->alarmChipText().contains(QStringLiteral("报警 2")), "two unacked: the badge says 2", pBar->alarmChipText());
    expect(pTabs->tabText(2) == QStringLiteral("报警 2"), "two unacked: the alarm tab says 2", pTabs->tabText(2));
    // ---- ③ 点徽标：切到报警页（一步到位） ----
    QWidget* pChip = pBar->alarmChipWidget();
    tapAt(pChip, pChip->rect().center());
    pump(150);   // 20261022 ZJH 排队连接：下一轮事件循环才切
    expect(pSide->currentPageId() == QStringLiteral("alarm"), "a badge click opens the alarm page", pSide->currentPageId());
    expect(pAlarmPanel->isVisible(), "the alarm panel is visible after the click");
    // ---- ④ 全部确认：徽标藏起、页签去掉条数 ----
    pCenter->ackAll();
    pump(100);
    expect(pBar->alarmChipText().isEmpty(), "all acked: the badge is hidden again", pBar->alarmChipText());
    expect(pTabs->tabText(2) == QStringLiteral("报警"), "all acked: the alarm tab has no count", pTabs->tabText(2));
    // ---- ⑤ 报警单独摆：不进页签；按中央区坐标摆（原来以窗口为父、自由摆放不换父，落位被顶栏高度错开） ----
    UiDoc doc2;   // 20261022 ZJH 出厂 + 操作员视图左上单独摆一块报警、下面一块日志（日志从不进页签：它的父只靠构造时换到中央区）
    doc2.vecViews[0].vecWidgets << UiWidget{QStringLiteral("alarm"), QStringLiteral("alarm"), QRect(0, 0, 400, 200), {}}
                                << UiWidget{QStringLiteral("log"), QStringLiteral("log"), QRect(0, 200, 400, 200), {}};
    pWin->setUiDoc(doc2);
    pump(200);
    auto* pLogPanel = pWin->findChild<LogPanel*>();
    expect(pLogPanel && pLogPanel->parentWidget() == pHost, "the log panel placed on its own lives on the panel host");
    expect(pLogPanel && pLogPanel->geometry() == pRig->mapped(QRect(0, 200, 400, 200)), "the log panel sits at its mapped design rect",
           pLogPanel ? rectText(pLogPanel->geometry()) : QString());
    expect(!pSide->hasPage(QStringLiteral("alarm")) && pSide->hasPage(QStringLiteral("history")), "alarm placed on its own stays out of the tabs");
    expect(pAlarmPanel->parentWidget() == pHost, "the alarm panel is back on the panel host");
    expect(pAlarmPanel->isVisible(), "the alarm panel placed on its own is visible");
    expect(pAlarmPanel->geometry() == pRig->mapped(QRect(0, 0, 400, 200)), "the alarm panel sits at its mapped design rect", rectText(pAlarmPanel->geometry()));
    // ---- ⑥ 换回出厂：报警回到页签，当前页留在原来那一页 ----
    pWin->setUiDoc(UiDoc());
    pump(200);
    expect(pSide->hasPage(QStringLiteral("alarm")) && pSide->isAncestorOf(pAlarmPanel), "back to the factory: the alarm page is back");
    expect(pSide->currentPageId() == QStringLiteral("alarm"), "the current page survives a re-layout", pSide->currentPageId());
    // ---- ⑦ 调机态：页签不上屏，面板都交还中央区 ----
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(150);
    expect(!pSide->isVisible() && !pSide->isAncestorOf(pAlarmPanel), "setup mode: the tabs are off screen and hold no panel");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(150);
    expect(pSide->isVisible() && pSide->isAncestorOf(pAlarmPanel), "back to production: the tabs take the panels again");
    // ---- ⑧ 顶栏「单次」：没运行时不露面；就绪可按、点了走单次运行；运行态 chip 带 ▾ ----
    QPushButton* pSingle = pBar->singleRunButton();
    pBar->setRunControlAvailable(true);   // 20261022 ZJH 有启停能力、还没接产线运行时（组合根接线的先后）：「单次」要重算一次显隐（变异 B11）
    pump(20);
    expect(pSingle && !pSingle->isVisibleTo(pBar), "no runtime: no single-run button");
    if (!pSingle) return g_nFails;
    auto* pFake = new SystemLineFake;   // 20261022 ZJH 假产线（不释放）
    auto* pRt = new qv::LineRuntime;    // 20261022 ZJH 产线运行时（不释放）
    pRt->setSteps(pFake->steps());
    pRt->setResultHub(new qv::LineResultHub);   // 20261022 ZJH 单次运行收尾要它（不释放）
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pWin->setLineRuntime(pRt);
    pump(150);
    expect(pSingle->isVisibleTo(pBar) && pSingle->isEnabled(), "ready: the single-run button is shown and enabled");
    // 20261028 ZJH P3-z：菜单箭头从字里的「 ▾」换成 chip 右边的 chevron-down 图标
    auto* pRunChipArrow = dynamic_cast<ElidedChip*>(pBar->runChipWidget());   // 20261028 ZJH 运行态 chip
    expect(pRunChipArrow && pRunChipArrow->chipTrailingIconName() == QString::fromLatin1(icons::kChevronDown) && !pBar->runChipText().contains(QChar(u'▾')),
           "the run chip shows its menu arrow as a trailing icon", pBar->runChipText());
    pSingle->click();
    pump(300);
    expect(pFake->bStarted, "a click on single run starts a single job");
    expect(!pSingle->isEnabled(), "while the single job runs the button is grey", pSingle->toolTip());
    return g_nFails;
}

// 20261028 ZJH P3 评审：子进程里要切主题（Theme::apply 会写「ui/theme」设置）——先把设置换到临时目录的 ini、临时作用域，绝不写用户的注册表
void p3UseTempThemeSettings() {
    static QTemporaryDir* s_pDir = new QTemporaryDir();   // 20261028 ZJH 进程内常驻（子进程收尾一把杀）
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_pDir->path());
    Theme::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("P3Theme"));
}

// ============================================================================
// 20261028 ZJH P3-c 场景 p3c（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §3，用户选原型 A）：
// 顶栏分三组（四条竖线）；撤销 / 重做 / 配方管理 / 登录 / 系统设置 / 主题 / 退出只留图标、都有提示与无障碍名；启停按钮启动绿、停止红；
// 相机格在底栏、顶栏没有；调机态页面入口并成一组、按下的是当前页（主色）；顶栏按钮的字里不再有 ↶ ↷ ☾ ☀ ⚠ 这类字形
// ============================================================================
int scenarioTopBarP3c() {
    auto* pRig = new DesignUiRig();   // 20261028 ZJH 故意不释放（进程收尾一把杀）
    expect(pRig->setUp(), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    pump(200);
    auto* pBar = pWin->findChild<TopBar*>();
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pBar && pFooter, "top bar and footer exist");
    if (!pBar || !pFooter) return g_nFails;
    // ---- ① 四条组间竖线 ----
    const QList<QFrame*> lstSeps = pBar->findChildren<QFrame*>(QStringLiteral("tbSep"));
    expect(lstSeps.size() == 4, "the top bar has four group separators", QString::number(lstSeps.size()));
    // ---- ② 只留图标的按钮 ----
    for (const char* szName : {"tbUndo", "tbRedo", "tbRecipeManage", "tbLogin", "tbSettings", "tbTheme", "tbExit", "tbStats"}) {   // 20261109 ZJH CPK P3：「统计」同样只留图标
        auto* pB = pBar->findChild<QPushButton*>(QString::fromLatin1(szName));
        expect(pB != nullptr, "icon-only button exists", QString::fromLatin1(szName));
        if (!pB) continue;
        expect(pB->text().isEmpty() && !pB->icon().isNull(), "icon-only button has an icon and no text", QString::fromLatin1(szName) + QStringLiteral(" text=") + pB->text());
        expect(!pB->toolTip().isEmpty() && !pB->accessibleName().isEmpty(), "icon-only button has a tooltip and an accessible name", QString::fromLatin1(szName));
        expect(pB->property("ghost").toBool(), "icon-only button is a ghost button", QString::fromLatin1(szName));
    }
    // ---- ③ 顶栏按钮的字里不再有字形当图标 ----
    for (QPushButton* pB : pBar->findChildren<QPushButton*>()) {
        const QString strText = pB->text();
        bool bGlyph = false;
        for (const QChar c : QStringLiteral("↶↷☾☀⚠＋✓✕●○"))
            if (strText.contains(c)) bGlyph = true;
        expect(!bGlyph, "no glyph used as an icon in a top bar button", strText);
    }
    // ---- ④ 相机格在底栏、顶栏没有 ----
    expect(pFooter->cameraText().startsWith(QStringLiteral("相机")), "the footer shows the camera cell", pFooter->cameraText());
    bool bCamInBar = false;
    for (QLabel* pLabel : pBar->findChildren<QLabel*>()) {   // 20261028 ZJH ElidedChip 没有 Q_OBJECT，按 QLabel 找再认类型
        auto* pChip = dynamic_cast<ElidedChip*>(pLabel);
        if (pChip && pChip->chipText().startsWith(QStringLiteral("相机"))) bCamInBar = true;
    }
    expect(!bCamInBar, "the top bar no longer carries the camera chip");
    pFooter->setCameraLink(QStringLiteral("文件回放（不开相机）"), true);
    expect(pFooter->cameraText() == QStringLiteral("文件回放（不开相机）"), "the footer camera cell takes the text", pFooter->cameraText());
    // ---- ⑤ 启停语气：没运行时「启动」绿，接产线运行起来之后「停止」红 ----
    QPushButton* pRun = pBar->runButton();
    pBar->setRunControlAvailable(true);
    pBar->setRunning(false);
    pump(20);
    expect(pRun->property("tone").toString() == QStringLiteral("go") && !pRun->icon().isNull(), "stopped: the run button is the green start", pRun->property("tone").toString());
    pBar->setRunning(true);
    pump(20);
    expect(pRun->property("tone").toString() == QStringLiteral("stop"), "running: the run button is the red stop", pRun->property("tone").toString());
    // ---- ⑥ 分组的先后：启停在弹簧左边，报警 / 入口 / 退出在右边 ----
    auto* pExit = pBar->findChild<QPushButton*>(QStringLiteral("tbExit"));
    QWidget* pModeRight = pBar->findChild<QPushButton*>(QStringLiteral("tbRedo"));
    if (pExit && pModeRight) {
        expect(pRun->geometry().left() < pExit->geometry().left(), "the run button sits left of the exit button");
        expect(pBar->runChipWidget()->geometry().left() < pExit->geometry().left(), "the run chip sits with the line controls");
    }
    // ---- ⑦ 调机态：页面入口并成一组、首尾排好，按下的是当前页（20261028 ZJH 评审：原来整段包在「工作台露面才查」里，台架没有模板页时静默跳过）----
    QPushButton* pWork = nullptr;
    QPushButton* pTpl = nullptr;
    QPushButton* pDevice = nullptr;
    QPushButton* pUiEdit = nullptr;
    for (QPushButton* pB : pBar->findChildren<QPushButton*>()) {
        if (pB->text() == QStringLiteral("工作台")) pWork = pB;
        if (pB->text() == QStringLiteral("模板制作")) pTpl = pB;
        if (pB->text() == QStringLiteral("设备")) pDevice = pB;
        if (pB->text() == QStringLiteral("界面")) pUiEdit = pB;
    }
    expect(pWork && pTpl && pDevice && pUiEdit, "setup page entries exist");
    if (!pWork || !pTpl || !pDevice || !pUiEdit) return g_nFails;
    QWidget* pGroup = pWork->parentWidget();
    expect(pGroup != pBar && pTpl->parentWidget() == pGroup && pDevice->parentWidget() == pGroup && pUiEdit->parentWidget() == pGroup, "the page entries share one segment group");
    expect(!pGroup->isVisibleTo(pBar), "run mode: no entry shows, so the whole group is hidden");   // 20261028 ZJH 评审次要 10
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(200);
    expect(pGroup->isVisibleTo(pBar), "setup mode: the group shows");
    pBar->setSetupPagesAvailable(true);   // 20261028 ZJH 露出工作台 / 模板制作两段（只走这一条路时分段首尾也要重排——变异 c6）
    pump(50);
    expect(pWork->isVisibleTo(pBar) && pWork->property("segment").toString() == QStringLiteral("first"), "with template pages the workbench opens the group", pWork->property("segment").toString());
    expect(pDevice->property("segment").toString() == QStringLiteral("middle"), "the device entry sits in the middle", pDevice->property("segment").toString());
    expect(pUiEdit->property("segment").toString() == QStringLiteral("last"), "the UI entry closes the group", pUiEdit->property("segment").toString());
    pBar->setSetupPage(6);   // 20261028 ZJH RunWindow 报来「设备页」
    pump(20);
    expect(pDevice->isChecked() && pDevice->property("primary").toBool(), "page 6: the device entry is pressed in primary colour (mutant c5)");
    expect(!pWork->isChecked() && !pWork->property("primary").toBool(), "page 6: the workbench entry is released");
    pDevice->setChecked(false);   // 20261028 ZJH 模拟「点了但没切过去」之后的状态错位
    pUiEdit->setChecked(true);
    pBar->setSetupPage(6);        // 20261028 ZJH 再报一次当前页：按下态以它为准拨回
    pump(20);
    expect(pDevice->isChecked() && !pUiEdit->isChecked(), "the pressed entry follows the page RunWindow reports, not the click");
    pBar->setSetupPage(0);
    pump(20);
    expect(pWork->isChecked() && pWork->property("primary").toBool() && !pDevice->isChecked(), "page 0: back to the workbench");
    // ---- ⑧ 用户 chip 的说明提示不被 setChipText 冲掉（评审重要 5）----
    pBar->setUser(QStringLiteral("eng"), QStringLiteral("工程师"), true);
    auto* pUser = pBar->findChild<QLabel*>(QStringLiteral("tbUser"));
    expect(pUser && pUser->toolTip().startsWith(QStringLiteral("当前用户与角色")), "the user chip keeps its explanation tooltip", pUser ? pUser->toolTip() : QString());
    // ---- ⑨ SPC 判异单独一格，不占提示格（评审重要 4）----
    pFooter->showHint(QStringLiteral("相机 C1 重连中"), 0);
    pFooter->showSpcHint(QStringLiteral("SPC：工位1 直线度 连续 7 点上升（件号 26）"));
    expect(pFooter->spcText().startsWith(QStringLiteral("SPC")), "the SPC hint shows in its own cell", pFooter->spcText());
    expect(pFooter->hintText() == QStringLiteral("相机 C1 重连中"), "the SPC hint leaves the hint cell alone", pFooter->hintText());
    // ---- ⑩ 相机离线的红字跟主题（评审重要 2）：换到浅色主题后是浅色的 NG 文字色 ----
    pFooter->setCameraLink(QStringLiteral("相机 A 离线"), false);
    ElidedChip* pCam = nullptr;
    for (QLabel* pLabel : pFooter->findChildren<QLabel*>()) {
        auto* pChip = dynamic_cast<ElidedChip*>(pLabel);
        if (pChip && pChip->chipText() == QStringLiteral("相机 A 离线")) pCam = pChip;
    }
    expect(pCam != nullptr, "the camera cell is found");
    if (pCam) {
        expect(pCam->styleSheet().contains(Theme::instance().tokens().colorNgText.name()), "offline: red text of the current theme", pCam->styleSheet());
        p3UseTempThemeSettings();
        Theme::instance().apply(ThemeKind::Light);
        pump(50);
        expect(pCam->styleSheet().contains(lightTokens().colorNgText.name()), "after switching to light the red follows the light tokens", pCam->styleSheet());
        Theme::instance().apply(ThemeKind::Dark);
        pump(50);
    }
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    return g_nFails;
}

// ============================================================================
// 20261028 ZJH P3-d 场景 p3d（设计 §4，审核 V11）：装上代理样式与样式表后，勾上的勾选框 / 单选框画出强调色，
// 树的展开箭头画出次要字色的线性箭头（原生画法两样都没有这两个颜色）
// ============================================================================
int scenarioNativeP3d() {
    QApplication::setStyle(new QuartzStyle());                                   // 20261028 ZJH 只在本子进程里装（不走 Theme::apply：那会写设置）
    qApp->setStyleSheet(Theme::buildStyleSheet(Theme::instance().tokens()));     // 20261028 ZJH 当前令牌（缺省深色）的样式表
    const ThemeTokens& t = Theme::instance().tokens();
    auto* pHost = new QWidget();                                                  // 20261028 ZJH 故意不释放
    pHost->setStyleSheet(QStringLiteral("background-color: %1;").arg(t.colorPanel.name()));
    auto* pLay = new QVBoxLayout(pHost);
    auto* pCheck = new QCheckBox(QStringLiteral("只存 NG"), pHost);
    pCheck->setChecked(true);
    auto* pRadio = new QRadioButton(QStringLiteral("按件号"), pHost);
    pRadio->setChecked(true);
    auto* pTree = new QTreeWidget(pHost);
    pTree->setHeaderHidden(true);
    auto* pTop = new QTreeWidgetItem(pTree, QStringList{QStringLiteral("采集")});
    new QTreeWidgetItem(pTop, QStringList{QStringLiteral("图像源")});
    pLay->addWidget(pCheck);
    pLay->addWidget(pRadio);
    pLay->addWidget(pTree);
    pHost->resize(240, 220);
    pHost->show();
    pump(150);
    // 20261028 ZJH 一块区域里有没有接近给定颜色的像素（抗锯齿边缘差几级，容差 24）
    const auto fnHas = [](const QImage& img, const QRect& rc, const QColor& c) {
        const QImage a = img.convertToFormat(QImage::Format_ARGB32);
        for (int y = qMax(0, rc.top()); y <= qMin(a.height() - 1, rc.bottom()); ++y)
            for (int x = qMax(0, rc.left()); x <= qMin(a.width() - 1, rc.right()); ++x) {
                const QColor p = a.pixelColor(x, y);
                if (p.alpha() >= 128 && qAbs(p.red() - c.red()) + qAbs(p.green() - c.green()) + qAbs(p.blue() - c.blue()) <= 40) return true;   // 20261028 ZJH 评审：容差 40（抗锯齿）、只认大半不透明的
            }
        return false;
    };
    const QImage imgCheck = pCheck->grab().toImage();
    const QImage imgRadio = pRadio->grab().toImage();
    const QImage imgTree = pTree->viewport()->grab().toImage();
    const qreal dDpr = imgCheck.devicePixelRatio();
    const QRect rcLeft(0, 0, qRound(24 * dDpr), imgCheck.height());              // 20261028 ZJH 指示器在左边一截
    expect(fnHas(imgCheck, rcLeft, t.colorAccent), "a checked check box draws the accent fill");
    expect(fnHas(imgRadio, QRect(0, 0, qRound(24 * dDpr), imgRadio.height()), t.colorAccent), "a checked radio button draws the accent dot");
    const QRect rcBranch(0, 0, qRound(22 * imgTree.devicePixelRatio()), imgTree.height());   // 20261028 ZJH 展开箭头在左边缩进里
    expect(fnHas(imgTree, rcBranch, t.colorTextDim), "the tree draws its expand arrow in the dim text colour");
    // ---- 20261028 ZJH 评审 P3-bcd 严重 1：chip 挂图标、改两次语气后，胶囊的框没挪（内容边距不变、左缘一列是边框色）----
    auto* pChip = new ElidedChip(pHost);
    pChip->setObjectName(QStringLiteral("chip"));
    pChip->setChipText(QStringLiteral("报警 2"));
    pLay->addWidget(pChip);
    pump(30);
    const QMargins mrgBefore = pChip->contentsMargins();
    pChip->setChipIcon(QString::fromLatin1(icons::kAlarm), IconTone::Warn);
    pChip->setChipIcon(QString::fromLatin1(icons::kAlarm), IconTone::Ng);   // 20261028 ZJH 已 polish 之后再改一次
    pump(50);
    expect(pChip->contentsMargins() == mrgBefore, "a chip icon does not touch the contents margins");
    expect(pChip->indent() > 16, "the icon room is the label indent", QString::number(pChip->indent()));
    const QImage imgChip = pChip->grab().toImage();
    const int nMidY = imgChip.height() / 2;
    expect(fnHas(imgChip, QRect(0, nMidY - 1, qRound(2 * imgChip.devicePixelRatio()), 3), t.colorBorder), "the pill's left edge is still the border colour (the box did not move)");
    // ---- 20261028 ZJH 评审 P3-bcd 重要 6：图标引擎——按缩放比出位图、禁用取禁用字、勾上取彩底白、平时取正文 ----
    const QIcon icon = themedIcon(QString::fromLatin1(icons::kPlay));
    const QPixmap pmDis = icon.pixmap(QSize(16, 16), 2.0, QIcon::Disabled);
    expect(pmDis.width() == 32, "dpr 2: the icon pixmap is 32 device pixels wide", QString::number(pmDis.width()));
    expect(fnHas(pmDis.toImage(), pmDis.rect(), t.colorTextFaint), "disabled: the faint text colour");
    const QPixmap pmOn = icon.pixmap(QSize(16, 16), 1.0, QIcon::Normal, QIcon::On);
    expect(fnHas(pmOn.toImage(), pmOn.rect(), t.colorOnAccent), "checked: white for the primary fill");
    const QPixmap pmNormal = icon.pixmap(QSize(16, 16), 1.0, QIcon::Normal, QIcon::Off);
    expect(fnHas(pmNormal.toImage(), pmNormal.rect(), t.colorText), "normal: the text colour");
    // ---- 20261028 ZJH 评审：浅色主题同一个图标换色、勾选框换浅色强调色 ----
    p3UseTempThemeSettings();
    Theme::instance().apply(ThemeKind::Light);
    pump(100);
    const ThemeTokens& tl = Theme::instance().tokens();
    const QPixmap pmLight = icon.pixmap(QSize(16, 16), 1.0, QIcon::Normal, QIcon::Off);
    expect(fnHas(pmLight.toImage(), pmLight.rect(), tl.colorText), "light theme: the same icon redraws in the light text colour");
    const QImage imgCheckLight = pCheck->grab().toImage();
    expect(fnHas(imgCheckLight, QRect(0, 0, qRound(24 * imgCheckLight.devicePixelRatio()), imgCheckLight.height()), tl.colorAccent), "light theme: the checked box uses the light accent");
    Theme::instance().apply(ThemeKind::Dark);
    return g_nFails;
}

// ============================================================================
// 20261028 ZJH P3 部件场景 p3kit：横幅换级别换属性、没字就藏、动作按钮点得到；空状态标题 / 说明 / 主按钮；ⓘ 有提示、没提示就藏；
// 区块标题条 28 px、标题与右侧挂件
// ============================================================================
int scenarioThemedKitP3() {
    auto* pHost = new QWidget();                     // 20261028 ZJH 故意不释放
    auto* pLay = new QVBoxLayout(pHost);
    auto* pBanner = new InlineBanner(pHost);
    auto* pEmpty = new EmptyState(pHost);
    auto* pTip = new InfoTip(QString(), pHost);
    auto* pHead = new RegionHeader(QString::fromLatin1(icons::kLayers), QStringLiteral("工位"), pHost);
    for (QWidget* pW : {static_cast<QWidget*>(pHead), static_cast<QWidget*>(pBanner), static_cast<QWidget*>(pEmpty), static_cast<QWidget*>(pTip)}) pLay->addWidget(pW);
    pHost->resize(400, 400);
    pHost->show();
    pump(50);
    // ---- 横幅 ----
    expect(!pBanner->isVisibleTo(pHost), "an empty banner is hidden");
    pBanner->setMessage(InlineBanner::Level::Error, QStringLiteral("连不上 192.168.1.10:502：对方 3 s 没应答"));
    pump(20);
    expect(pBanner->isVisibleTo(pHost) && pBanner->property("level").toString() == QStringLiteral("error"), "an error banner shows with level=error");
    expect(pBanner->text().startsWith(QStringLiteral("连不上")), "the banner shows the text", pBanner->text());
    expect(!pBanner->actionButton()->isVisibleTo(pBanner), "no action unless asked");
    int nClicks = 0;
    pBanner->setAction(QStringLiteral("测试连接"), [&nClicks] { ++nClicks; });
    pump(20);
    expect(pBanner->actionButton()->isVisibleTo(pBanner), "the action button shows");
    pBanner->actionButton()->click();
    expect(nClicks == 1, "the action runs once per click", QString::number(nClicks));
    pBanner->setMessage(InlineBanner::Level::Warn, QStringLiteral("心跳周期比 PLC 扫描周期短"));
    expect(pBanner->property("level").toString() == QStringLiteral("warn") && pBanner->level() == InlineBanner::Level::Warn, "the level switches to warn");
    // ---- 空状态 ----
    pEmpty->setContent(QString::fromLatin1(icons::kEmptyImage), QStringLiteral("还没试跑"), QStringLiteral("点「单次」试跑一帧"));
    expect(pEmpty->title() == QStringLiteral("还没试跑") && pEmpty->description().contains(QStringLiteral("单次")), "the empty state shows title and description");
    expect(!pEmpty->actionButton()->isVisibleTo(pEmpty), "no primary action unless asked");
    pEmpty->setAction(QStringLiteral("试跑一帧"), [] {});
    expect(pEmpty->actionButton()->isVisibleTo(pEmpty) && pEmpty->actionButton()->property("primary").toBool(), "the primary action shows in primary colour");
    // ---- ⓘ ----
    expect(!pTip->isVisibleTo(pHost), "an info tip without text is hidden");
    pTip->setTip(QStringLiteral("视觉每隔这么久写一次心跳号"));
    expect(pTip->isVisibleTo(pHost) && pTip->toolTip().startsWith(QStringLiteral("视觉")) && !pTip->pixmap().isNull(), "an info tip shows its icon and tooltip");
    // ---- 区块标题条 ----
    expect(pHead->height() == 28 && pHead->title() == QStringLiteral("工位"), "the region header is 28 px with its title", QString::number(pHead->height()));
    auto* pBtn = new QPushButton(QStringLiteral("加工位"));
    pHead->addTrailing(pBtn);
    expect(pBtn->parentWidget() == pHead, "a trailing widget lives in the header");
    return g_nFails;
}

// ============================================================================
// 20261028 ZJH P3-h 场景 p3h（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §8，审核 V13：常驻折行说明收进 ⓘ）：
// ① 系统设置页：常规四项的说明、标题旁「不进撤销」那句都在 ⓘ 的提示里（原句原样，无障碍描述同一句）；ⓘ 紧跟在它解释的勾选框 / 数字框 / 字段名 / 标题右边、同一行，
//    常规页露着时 ⓘ 也露着；页上任何普通 QLabel 都不再带这些长句；存储页「数据根目录」的说明进了 ⓘ，「磁盘与清理」那页的说明挂在页签上；
// ② 上下限总表：改限口径进了表头右端的 ⓘ（在表格上方），表下不再常驻；③「改工位名」小框：说明是「改成」后面的 ⓘ，框里不再常驻
// ============================================================================
int scenarioInfoTipsP3h() {
    // 20261028 ZJH 某句说明所在的 ⓘ（提示全等）
    const auto fnTipOf = [](QWidget* pRoot, const QString& strText) -> InfoTip* {
        for (InfoTip* p : pRoot->findChildren<InfoTip*>()) {
            if (p->tip() == strText) return p;   // 20261028 ZJH 找到
        }
        return nullptr;   // 20261028 ZJH 没有
    };
    // 20261028 ZJH 提示里带着某一段的 ⓘ
    const auto fnTipWith = [](QWidget* pRoot, const QString& strPart) -> InfoTip* {
        for (InfoTip* p : pRoot->findChildren<InfoTip*>()) {
            if (p->tip().contains(strPart)) return p;   // 20261028 ZJH 找到
        }
        return nullptr;   // 20261028 ZJH 没有
    };
    // 20261028 ZJH 有没有普通 QLabel（不算 ⓘ）的字里还带着这一段——露没露都算（藏着的页也不该再有常驻段落）
    const auto fnLabelWith = [](QWidget* pRoot, const QString& strPart) -> QLabel* {
        for (QLabel* p : pRoot->findChildren<QLabel*>()) {
            if (!qobject_cast<InfoTip*>(p) && p->text().contains(strPart)) return p;   // 20261028 ZJH 还有常驻的
        }
        return nullptr;   // 20261028 ZJH 都收掉了
    };
    // 20261028 ZJH ⓘ 紧跟在主控件右边（间隔不超过 24 px）、两者竖向有重叠（同一行）
    const auto fnRightAfter = [](QWidget* pLead, QWidget* pTip) {
        if (!pLead || !pTip) return false;   // 20261028 ZJH 缺一个：不算
        const QRect rcLead(pLead->mapTo(pLead->window(), QPoint(0, 0)), pLead->size());   // 20261028 ZJH 主控件在窗口里的矩形
        const QRect rcTip(pTip->mapTo(pTip->window(), QPoint(0, 0)), pTip->size());       // 20261028 ZJH ⓘ 在窗口里的矩形
        const int nGap = rcTip.left() - (rcLead.x() + rcLead.width());                    // 20261028 ZJH 两者之间的空隙
        return nGap >= 0 && nGap <= 24 && rcTip.top() < rcLead.bottom() && rcTip.bottom() > rcLead.top();
    };
    // ---- ① 系统设置页 ----
    auto* pPage = new SystemSettingsPage();   // 20261028 ZJH 故意不释放（进程收尾一把杀）
    pPage->resize(1100, 720);
    pPage->show();
    pump(100);
    const QString strAutoStart = QStringLiteral("勾选：程序启动即装配并启动全部工位（无人值守产线用）；不勾选：启动后停在「已停止」，"
                                                "由顶栏「启动」手动开始（调试期用）。下次启动生效，本次运行不受影响。");
    const QString strLang = QStringLiteral("界面文字用哪种语言。重启 Quartz 后生效，本次运行不变；日志、审计与导出的记录不随语言变。");
    const QString strUndo = QStringLiteral("改了就生效、记进审计；系统设置不进调机的撤销（Ctrl+Z 撤的是方案 / 配方的改动），要回去就改回去");
    InfoTip* pTipAuto = fnTipOf(pPage, strAutoStart);   // 20261028 ZJH 「启动后自动运行工位」的 ⓘ
    InfoTip* pTipLang = fnTipOf(pPage, strLang);        // 20261028 ZJH 「界面语言」的 ⓘ
    InfoTip* pTipUndo = fnTipOf(pPage, strUndo);        // 20261028 ZJH 标题旁的 ⓘ
    InfoTip* pTipRun = fnTipWith(pPage, QStringLiteral("停手 0.3 秒就自动重跑这个节点"));   // 20261028 ZJH 「改参数后自动重跑」的 ⓘ
    InfoTip* pTipIdle = fnTipWith(pPage, QStringLiteral("到点前 30 秒底栏先提示"));         // 20261028 ZJH 「闲置退回操作员」的 ⓘ
    expect(pTipAuto && pTipLang && pTipUndo && pTipRun && pTipIdle, "every general-settings explanation lives in an info tip with its exact wording");
    if (!pTipAuto || !pTipLang || !pTipUndo || !pTipRun || !pTipIdle) return g_nFails;
    expect(pTipAuto->accessibleDescription() == strAutoStart && pTipLang->tip() == strLang, "tooltip and accessible description carry the same sentence");
    // 20261028 ZJH P3-h 评审 1（设计 §8 最宽 320 px）：长说明在悬停框里限宽折行——toolTip 包成固定宽的富文本、tip() 仍是原文；真弹一次量提示框
    expect(pTipAuto->tip() == strAutoStart && pTipAuto->toolTip().startsWith(QStringLiteral("<table width=\"320\">")), "a long explanation is wrapped to 320 px in the tooltip",
           pTipAuto->toolTip().left(40));
    QToolTip::showText(pTipAuto->mapToGlobal(QPoint(8, 8)), pTipAuto->toolTip(), pTipAuto);   // 20261028 ZJH 同悬停 / 点按弹出的那个框
    pump(50);
    QWidget* pTipBox = nullptr;   // 20261028 ZJH Qt 的提示框（QTipLabel，对象名 qtooltip_label）
    for (QWidget* w : QApplication::topLevelWidgets()) {
        if (w->objectName() == QStringLiteral("qtooltip_label") && w->isVisible()) pTipBox = w;
    }
    const int nTipLineH = QFontMetrics(QToolTip::font()).height();   // 20261028 ZJH 提示框一行字高
    expect(pTipBox && pTipBox->width() <= 380 && pTipBox->height() > 2 * nTipLineH, "the tooltip box stays about 320 px wide and wraps onto several lines",
           pTipBox ? QStringLiteral("%1x%2 line=%3").arg(pTipBox->width()).arg(pTipBox->height()).arg(nTipLineH) : QStringLiteral("no tooltip box"));
    QToolTip::hideText();
    InfoTip tipShort(QStringLiteral("短句不包"));   // 20261028 ZJH 一行放得下的短说明
    expect(tipShort.toolTip() == QStringLiteral("短句不包") && tipShort.tip() == QStringLiteral("短句不包"), "a short explanation stays plain (not stretched to 320 px)", tipShort.toolTip());
    expect(pTipAuto->isVisibleTo(pPage) && pTipLang->isVisibleTo(pPage) && pTipUndo->isVisibleTo(pPage) && pTipIdle->isVisibleTo(pPage),
           "with the general section showing, its info tips show");
    QCheckBox* pChkAuto = nullptr;   // 20261028 ZJH 「启动后自动运行工位」勾选框
    QCheckBox* pChkRun = nullptr;    // 20261028 ZJH 「改参数后自动重跑这个节点」勾选框
    for (QCheckBox* p : pPage->findChildren<QCheckBox*>()) {
        if (p->text() == QStringLiteral("启动后自动运行工位")) pChkAuto = p;
        if (p->text() == QStringLiteral("改参数后自动重跑这个节点")) pChkRun = p;
    }
    QLabel* pLblLang = nullptr;    // 20261028 ZJH 字段名「界面语言」
    QLabel* pLblTitle = nullptr;   // 20261028 ZJH 标题「系统设置」
    for (QLabel* p : pPage->findChildren<QLabel*>()) {
        if (p->text() == QStringLiteral("界面语言")) pLblLang = p;
        if (p->text() == QStringLiteral("系统设置")) pLblTitle = p;
    }
    QWidget* pGeneral = pPage->findChild<QWidget*>(QStringLiteral("generalSettingsPanel"));   // 20261028 ZJH 常规那一节
    QSpinBox* pSpinIdle = pGeneral ? pGeneral->findChild<QSpinBox*>() : nullptr;              // 20261028 ZJH 闲置分钟数（常规里唯一的数字框）
    expect(fnRightAfter(pChkAuto, pTipAuto), "the auto-start tip sits right after its check box");
    expect(fnRightAfter(pChkRun, pTipRun), "the auto-rerun tip sits right after its check box");
    expect(fnRightAfter(pSpinIdle, pTipIdle), "the idle tip sits right after the minutes box that ends that sentence");
    expect(fnRightAfter(pLblLang, pTipLang), "the language tip sits right after the field label");
    expect(fnRightAfter(pLblTitle, pTipUndo), "the undo note tip sits right after the page title");
    for (const QString& strPart : {QStringLiteral("无人值守产线用"), QStringLiteral("停手 0.3 秒"), QStringLiteral("到点前 30 秒"), QStringLiteral("不随语言变"),
                                   QStringLiteral("不进调机的撤销"), QStringLiteral("<数据根>/images"), QStringLiteral("按天删"), QStringLiteral("每次检测一行")}) {
        QLabel* pLeft = fnLabelWith(pPage, strPart);   // 20261028 ZJH 还带着这一段的普通标签
        expect(pLeft == nullptr, "no plain label on the settings page carries a moved explanation", strPart);
    }
    // 20261028 ZJH 存储页：数据根的说明在「数据根目录」后面的 ⓘ；「磁盘与清理」页的说明挂在页签上
    auto* pStorage = pPage->findChild<StorageSettingsPanel*>();
    expect(pStorage != nullptr, "the storage panel exists");
    if (pStorage) {
        expect(fnTipWith(pStorage, QStringLiteral("图放在 <数据根>/images/日期/工位/OK|NG")) != nullptr, "the data-root explanation is an info tip");
        expect(fnTipWith(pStorage, QStringLiteral("一条写图线程每秒约写 25 张")) != nullptr && fnTipWith(pStorage, QStringLiteral("10 件/秒一天约 0.9 GB")) != nullptr,
               "the image and record explanations are info tips");
        auto* pTabs = pStorage->findChild<QTabWidget*>();   // 20261028 ZJH 存储页的页签
        InfoTip* pTabTip = nullptr;                          // 20261028 ZJH 「磁盘与清理」页签上的 ⓘ
        for (int i = 0; pTabs && i < pTabs->count(); ++i) {
            if (pTabs->tabText(i) == QStringLiteral("磁盘与清理")) pTabTip = qobject_cast<InfoTip*>(pTabs->tabBar()->tabButton(i, QTabBar::RightSide));
        }
        expect(pTabTip && pTabTip->tip().startsWith(QStringLiteral("按天删：「留 N 天」")), "the disk page explanation hangs on its tab",
               pTabTip ? pTabTip->tip() : QString());
    }
    pPage->hide();
    // ---- ② 上下限总表 ----
    auto* pSheet = new LimitSheetPanel();   // 20261028 ZJH 故意不释放
    pSheet->resize(600, 320);
    pSheet->show();
    LimitSheetRow row;   // 20261028 ZJH 一行判定项（让表格露出来，好比位置）
    row.strNode = QStringLiteral("n1");
    row.strItem = QStringLiteral("d");
    pSheet->setRows(QStringLiteral("S1"), {row}, QString());
    pump(50);
    InfoTip* pSheetTip = fnTipWith(pSheet, QStringLiteral("双击下限 / 上限直接改"));   // 20261028 ZJH 改限口径的 ⓘ
    auto* pSheetTable = pSheet->findChild<QTableWidget*>();                            // 20261028 ZJH 总表
    expect(pSheetTip && pSheetTip->isVisibleTo(pSheet) && pSheetTip->tip().contains(QStringLiteral("生产 SPC 这一项会重新计数")), "the limit sheet explanation is a visible info tip");
    expect(pSheetTip && pSheetTable && pSheetTip->geometry().bottom() < pSheetTable->geometry().top(), "the limit sheet tip sits in the header row above the table");
    expect(fnLabelWith(pSheet, QStringLiteral("不单独存盘")) == nullptr, "no plain label under the limit table carries the explanation any more");
    pSheet->hide();
    // ---- ③ 改工位名小框 ----
    auto* pRename = new RenameStationDialog(QStringLiteral("工位1"), {}, nullptr);   // 20261028 ZJH 故意不释放
    pRename->show();
    pump(50);
    auto* pRenameTip = qobject_cast<InfoTip*>(pRename->noteLabel());   // 20261028 ZJH 用例入口交回的说明 = ⓘ
    expect(pRenameTip && pRenameTip->tip().contains(QStringLiteral("历史记录与已存的图按旧名留着")) && pRenameTip->isVisibleTo(pRename),
           "the rename note is the info tip after the new-name label");
    // 20261028 ZJH P3-h 评审 3：字段名「改成」手建之后伙伴还在（原来 addRow(字串, 字段) 自动设；Alt 快捷键、读屏靠它）
    QLabel* pLblNewName = nullptr;   // 20261028 ZJH 字段名「改成」
    for (QLabel* p : pRename->findChildren<QLabel*>()) {
        if (p->text() == QStringLiteral("改成")) pLblNewName = p;
    }
    expect(pLblNewName && qobject_cast<QLineEdit*>(pLblNewName->buddy()) != nullptr, "the new-name label keeps its buddy (the name box)");
    expect(fnLabelWith(pRename, QStringLiteral("发给 MES / PLC")) == nullptr, "no plain label in the rename box carries the note any more");
    pRename->hide();
    return g_nFails;   // 20261028 ZJH 失败条数（0 = 全过）
}

// ============================================================================
// 20261028 ZJH P3-e 场景 p3e（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §5，审核 V8 V9 V18）：
// ① 检查项表：NG 行判定格画红胶囊、首格左侧红条，缺值行琥珀胶囊写「缺值」、琥珀条，合格行绿胶囊、没有条，所有格子不再涂行底；
// ② 删除按钮带危险语气；主从件号错位是出错级的行内横幅，复位后藏起；
// ③ 行内样式跟主题：登记当场设上、再登记换函数不叠登记对象、清掉后不再设；切到浅色后按浅色令牌重设，检查项表的胶囊也换浅色
// ============================================================================
int scenarioStatusColorsP3e() {
    const ThemeTokens tDark = Theme::instance().tokens();   // 20261028 ZJH 起始主题（子进程缺省深色）的令牌，拷一份（切主题后引用会变）
    // ---- ① 检查项表 ----
    auto* pChecks = new CheckItemTable();   // 20261028 ZJH 故意不释放（进程收尾一把杀）
    pChecks->resize(560, 200);
    quartz::abi::CheckItem ciNg;   // 20261028 ZJH 超限：NG
    ciNg.strName = QStringLiteral("宽度");
    ciNg.strSource = QStringLiteral("卡尺.width");
    ciNg.dValue = 13.2;
    ciNg.dMax = 12.0;
    ciNg.bOk = false;
    quartz::abi::CheckItem ciMiss;   // 20261028 ZJH 量不到：缺值
    ciMiss.strName = QStringLiteral("角度");
    ciMiss.strSource = QStringLiteral("卡尺.angle");
    ciMiss.dValue = std::numeric_limits<double>::quiet_NaN();
    ciMiss.bOk = false;
    quartz::abi::CheckItem ciOk;   // 20261028 ZJH 合格
    ciOk.strName = QStringLiteral("高度");
    ciOk.strSource = QStringLiteral("卡尺.height");
    ciOk.dValue = 5.0;
    ciOk.dMin = 4.0;
    ciOk.dMax = 6.0;
    ciOk.bOk = true;
    pChecks->setContent({ciNg, ciMiss, ciOk}, {});
    pChecks->show();
    pump(80);
    auto* pTable = pChecks->findChild<QTableWidget*>();
    expect(pTable && pTable->rowCount() == 3, "the check table shows three rows", pTable ? QString::number(pTable->rowCount()) : QString());
    if (!pTable || pTable->rowCount() != 3) return g_nFails;   // 20261028 ZJH 下面按行取像素，行数不对就不往下走
    int nNg = -1, nMiss = -1, nOk = -1;   // 20261028 ZJH 三行各在第几行（按名字找，不赌顺序）
    for (int r = 0; r < pTable->rowCount(); ++r) {
        const QString strName = pTable->item(r, 1)->text();   // 20261028 ZJH 检查项名
        if (strName == QStringLiteral("宽度")) nNg = r;
        else if (strName == QStringLiteral("角度")) nMiss = r;
        else if (strName == QStringLiteral("高度")) nOk = r;
    }
    expect(nNg >= 0 && nMiss >= 0 && nOk >= 0, "all three rows are found by name");
    if (nNg < 0 || nMiss < 0 || nOk < 0) return g_nFails;
    QFont fontPill = pTable->font();   // 20261028 ZJH 胶囊字体 = 表格字体加粗（同委托）
    fontPill.setBold(true);
    // 20261028 ZJH 判定格胶囊左端一点（离左沿 3 px、竖直居中：在圆头里、不压字）与首格左沿一点（色条）此刻画出来的颜色
    auto fnPillPx = [pTable, &fontPill](const QImage& img, int nRow) {
        QTableWidgetItem* pV = pTable->item(nRow, 4);   // 20261028 ZJH 判定格
        const QRect rcPill = checkPillRect(pTable->visualItemRect(pV), QFontMetrics(fontPill), pV->text());   // 20261028 ZJH 同委托的算法
        const qreal dDpr = img.devicePixelRatio();
        return img.pixelColor(QPoint(qRound((rcPill.left() + 3) * dDpr), qRound(rcPill.center().y() * dDpr)));
    };
    auto fnStripePx = [pTable](const QImage& img, int nRow) {
        const QRect rc0 = pTable->visualItemRect(pTable->item(nRow, 0));   // 20261028 ZJH 首格
        const qreal dDpr = img.devicePixelRatio();
        return img.pixelColor(QPoint(qRound((rc0.left() + 1) * dDpr), qRound(rc0.center().y() * dDpr)));
    };
    const QImage imgDark = pTable->viewport()->grab().toImage();   // 20261028 ZJH 深色下画出来的表
    expect(pTable->item(nNg, 4)->text() == QStringLiteral("NG"), "the NG row says NG", pTable->item(nNg, 4)->text());
    expect(nearColor(fnPillPx(imgDark, nNg), tDark.colorNg, 12), "the NG verdict is a red pill", fnPillPx(imgDark, nNg).name());
    expect(nearColor(fnStripePx(imgDark, nNg), tDark.colorNgText, 12), "the NG row has a red stripe on the left", fnStripePx(imgDark, nNg).name());
    expect(pTable->item(nMiss, 4)->text() == QStringLiteral("缺值"), "the missing row's pill says 缺值", pTable->item(nMiss, 4)->text());
    expect(nearColor(fnPillPx(imgDark, nMiss), tDark.colorWarnFill, 12), "the missing verdict is an amber pill", fnPillPx(imgDark, nMiss).name());
    expect(nearColor(fnStripePx(imgDark, nMiss), tDark.colorWarnText, 12), "the missing row has an amber stripe", fnStripePx(imgDark, nMiss).name());
    expect(nearColor(fnPillPx(imgDark, nOk), tDark.colorOk, 12), "the OK verdict is a green pill", fnPillPx(imgDark, nOk).name());
    expect(!nearColor(fnStripePx(imgDark, nOk), tDark.colorNgText, 40) && !nearColor(fnStripePx(imgDark, nOk), tDark.colorWarnText, 40),
           "the OK row has no stripe", fnStripePx(imgDark, nOk).name());
    bool bNoTint = true;   // 20261028 ZJH 所有格子都不涂行底
    for (int r = 0; r < pTable->rowCount(); ++r) {
        for (int c = 0; c < pTable->columnCount(); ++c) bNoTint = bNoTint && pTable->item(r, c)->background().style() == Qt::NoBrush;
    }
    expect(bNoTint, "no cell paints a row tint any more");
    // 20261028 ZJH 纯函数：提示行描边胶囊、不画条；节点「说明」行不画胶囊
    CheckItemRow rowWarn;
    rowWarn.state = CheckRowState::Warn;
    rowWarn.strVerdict = QStringLiteral("提示");
    const CheckPillLook lookWarn = checkPillLook(checkPillOf(rowWarn), tDark);
    expect(!lookWarn.colorFill.isValid() && lookWarn.colorBorder == tDark.colorWarnText && !checkStripeColor(CheckRowState::Warn, tDark).isValid(),
           "a note row gets an amber outline pill and no stripe");
    CheckItemRow rowNote;
    rowNote.state = CheckRowState::Ok;
    rowNote.strVerdict = QStringLiteral("说明");
    expect(checkPillOf(rowNote) == CheckPill::None, "a node remark row draws no pill");
    // 20261028 ZJH P3-e 评审：「未判」行（行状态 NG）画红描边胶囊、不填实心；色条照 NG 画
    CheckItemRow rowNotJudged;   // 20261028 ZJH 判定停用的节点行
    rowNotJudged.state = CheckRowState::Ng;
    rowNotJudged.strVerdict = QStringLiteral("未判");
    rowNotJudged.bNotJudged = true;   // 20261028 ZJH P3 终审：胶囊样式改按这个标志认（行表 checkTableRows 由 NodeError::bNotJudged 给）
    const CheckPillLook lookNotJudged = checkPillLook(checkPillOf(rowNotJudged), tDark);   // 20261028 ZJH 它的胶囊颜色
    expect(checkPillOf(rowNotJudged) == CheckPill::NotJudged && !lookNotJudged.colorFill.isValid() && lookNotJudged.colorBorder == tDark.colorNgText,
           "a not-judged row draws an outlined red pill, not a solid one");
    CheckItemRow rowNgReal;   // 20261028 ZJH 量出来的 NG
    rowNgReal.state = CheckRowState::Ng;
    rowNgReal.strVerdict = QStringLiteral("NG");
    expect(checkPillOf(rowNgReal) == CheckPill::Ng, "a measured NG row still draws the solid red pill");
    // ---- ② 危险语气、主从横幅 ----
    auto* pComm = new CommPage(CommHooks{});   // 20261028 ZJH 故意不释放；空钩子：只看按钮
    QPushButton* pDel = nullptr;   // 20261028 ZJH 「删除」
    for (QPushButton* pB : pComm->findChildren<QPushButton*>()) {
        if (pB->text() == QStringLiteral("删除")) pDel = pB;
    }
    expect(pDel && pDel->property("tone").toString() == QStringLiteral("danger"), "the comm page delete button carries the danger tone",
           pDel ? pDel->property("tone").toString() : QStringLiteral("(none)"));
    // 20261028 ZJH 工具条上的「删除」是 QToolButton：样式表另有一条 QToolButton[tone="danger"]，这里看它真被染成 NG 字色
    auto* pExpose = new ExposePage();   // 20261028 ZJH 故意不释放
    QToolButton* pToolDel = nullptr;   // 20261028 ZJH 「删除」
    for (QToolButton* pB : pExpose->findChildren<QToolButton*>()) {
        if (pB->text() == QStringLiteral("删除")) pToolDel = pB;   // 20261028 ZJH 按字认
    }
    expect(pToolDel && pToolDel->property("tone").toString() == QStringLiteral("danger"), "the expose page delete tool button carries the danger tone",
           pToolDel ? pToolDel->property("tone").toString() : QStringLiteral("(none)"));
    // 20261111 ZJH S5：原来这里钉「模板五步的状态圆点（ModelPage）切主题后按新强调色重画」——五步页是节点设置窗口的建模页，窗口撤了，随窗口消失
    // 20261111 ZJH S5 评审 S2：烘焙圆点切主题后要按新令牌重画——原来钉在 ModelPage 的五步圆点上，页随节点设置窗口删除后改钉还在的通讯页：
    // 内置条目「启用 · 连着」的左栏状态圆点是 dotIcon 按令牌色现画的位图（不是样式表），Theme::changed 里 refreshListStates 当场重画；
    // 这里取圆点位图正中那一点的颜色，深色下 = 深色 OK 字色，切浅色后要 = 浅色 OK 字色（页不重画的话它还是深色那一点）
    CommHooks hooksDot;   // 20261111 ZJH 只给一个内置条目的钩子
    hooksDot.fnBuiltins = [] {
        CommUiBuiltin b;                 // 20261111 ZJH 一个启用且连着的内置条目
        b.strTitle = QStringLiteral("产线控制块");
        b.bEnabled = true;
        b.bLinkOk = true;
        return QVector<CommUiBuiltin>{b};   // 20261111 ZJH 交回一条
    };
    auto* pCommDot = new CommPage(hooksDot);   // 20261111 ZJH 故意不释放
    QTreeWidget* pCommList = pCommDot->findChild<QTreeWidget*>();   // 20261111 ZJH 左栏列表（页里第一棵树）
    const auto fnCommDotPx = [pCommList]() -> QColor {   // 20261111 ZJH 第一行圆点位图正中那一点的颜色
        if (!pCommList || pCommList->topLevelItemCount() < 1) return QColor();   // 20261111 ZJH 没有行
        const QImage img = pCommList->topLevelItem(0)->icon(0).pixmap(QSize(16, 16)).toImage();   // 20261111 ZJH 圆点位图
        if (img.isNull()) return QColor();   // 20261111 ZJH 没有位图
        return img.pixelColor(img.width() / 2, img.height() / 2);   // 20261111 ZJH 实心点正中
    };
    expect(pCommList && pCommList->topLevelItemCount() >= 1, "the comm page list has the builtin row");
    expect(nearColor(fnCommDotPx(), tDark.colorOkText, 12), "a connected builtin row dot is the dark OK text colour", fnCommDotPx().name());
    auto* pStrip = new LinkStatusStrip();   // 20261028 ZJH 故意不释放
    pStrip->setActive(true);
    pStrip->setPartAligned(QStringLiteral("工位1"), false, QStringLiteral("件号跳了 2"));
    auto* pLinkBanner = pStrip->findChild<InlineBanner*>();
    expect(pLinkBanner && pLinkBanner->isVisibleTo(pStrip) && pLinkBanner->level() == InlineBanner::Level::Error && !pLinkBanner->text().isEmpty(),
           "a misaligned part shows an error banner on the link strip", pLinkBanner ? pLinkBanner->text() : QString());
    pStrip->setPartAligned(QStringLiteral("工位1"), true, QString());
    expect(pLinkBanner && !pLinkBanner->isVisibleTo(pStrip), "realigned: the banner hides");
    // ---- ③ 行内样式跟主题 ----
    auto* pLbl = new QLabel(QStringLiteral("出错"));   // 20261028 ZJH 故意不释放
    bindThemedColor(pLbl, &ThemeTokens::colorNgText);
    expect(pLbl->styleSheet().contains(tDark.colorNgText.name()), "bound: the style is set at once", pLbl->styleSheet());
    bindThemedStyle(pLbl, [](const ThemeTokens& t) { return QStringLiteral("color: %1; font-weight: bold;").arg(t.colorWarnText.name()); });
    expect(pLbl->styleSheet().contains(tDark.colorWarnText.name()) && !pLbl->styleSheet().contains(tDark.colorNgText.name()), "bound again: the new function replaces the old one",
           pLbl->styleSheet());
    expect(pLbl->findChildren<QObject*>(themedStyleBinderName(), Qt::FindDirectChildrenOnly).size() == 1, "binding twice keeps one binder");
    auto* pLbl2 = new QLabel(QStringLiteral("正常"));   // 20261028 ZJH 故意不释放
    bindThemedColor(pLbl2, &ThemeTokens::colorOkText);
    clearThemedStyle(pLbl2);
    expect(pLbl2->styleSheet().isEmpty(), "cleared: no style", pLbl2->styleSheet());
    p3UseTempThemeSettings();   // 20261028 ZJH 切主题前把设置换到临时 ini（不碰用户注册表）
    Theme::instance().apply(ThemeKind::Light);
    pump(60);
    const ThemeTokens& tl = Theme::instance().tokens();   // 20261028 ZJH 浅色令牌
    expect(tl.colorWarnText != tDark.colorWarnText && tl.colorNg != tDark.colorNg, "the two themes differ in the colours under test");
    expect(pLbl->styleSheet().contains(tl.colorWarnText.name()) && !pLbl->styleSheet().contains(tDark.colorWarnText.name()),
           "after switching to light the bound style follows the light tokens", pLbl->styleSheet());
    expect(pLbl2->styleSheet().isEmpty(), "a cleared style stays empty after the switch", pLbl2->styleSheet());
    const QImage imgLight = pTable->viewport()->grab().toImage();   // 20261028 ZJH 浅色下重画的表
    expect(nearColor(fnPillPx(imgLight, nNg), tl.colorNg, 12), "light theme: the NG pill uses the light NG fill", fnPillPx(imgLight, nNg).name());
    if (pToolDel) {
        // 20261028 ZJH 看真画出来的字（子进程起来时没套全局样式表，切过一次主题才有——所以放在切浅色之后看），抓图找 NG 字色的笔画
        pToolDel->resize(pToolDel->sizeHint());   // 20261028 ZJH 按内容定大小
        const QImage imgDel = pToolDel->grab().toImage();   // 20261028 ZJH 离屏画一张
        int nNgPx = 0;   // 20261028 ZJH 接近 NG 字色的像素数
        for (int y = 0; y < imgDel.height(); ++y) {
            for (int x = 0; x < imgDel.width(); ++x) {
                if (nearColor(imgDel.pixelColor(x, y), tl.colorNgText, 30)) ++nNgPx;   // 20261028 ZJH 笔画芯（抗锯齿边缘不算）
            }
        }
        expect(nNgPx >= 5, "the delete tool button text is drawn in the NG text colour", QString::number(nNgPx));
    }
    expect(tl.colorOkText != tDark.colorOkText && nearColor(fnCommDotPx(), tl.colorOkText, 12),
           "light theme: the connected builtin row dot is redrawn in the light OK text colour", fnCommDotPx().name());   // 20261111 ZJH S5 评审 S2：烘焙圆点切主题重画（原钉 ModelPage 五步圆点）
    Theme::instance().apply(ThemeKind::Dark);   // 20261028 ZJH 还原
    return g_nFails;
}

// 20261024 ZJH P2-a2：每 30 ms 看一眼此刻的模态框交给 fn，fn 交回真算处理完、停表；最多等 6 s，没等到记一条失败（评审：原来只打一行 info）
void onModalLater(const std::function<bool(QWidget*)>& fn, const char* szWhat) {
    auto* pTimer = new QTimer();                   // 20261024 ZJH 轮询表（处理完自删）
    auto pnLeft = std::make_shared<int>(200);      // 20261024 ZJH 剩几次
    QObject::connect(pTimer, &QTimer::timeout, [pTimer, pnLeft, fn, szWhat] {
        QWidget* pModal = QApplication::activeModalWidget();   // 20261024 ZJH 此刻的模态框
        const bool bDone = pModal && fn(pModal);               // 20261024 ZJH 是要等的那个：交给 fn
        if (!bDone && --*pnLeft > 0) return;                   // 20261024 ZJH 还没来：下一拍再看
        if (!bDone) expect(false, szWhat);                     // 20261024 ZJH 等到头也没来
        pTimer->stop();
        pTimer->deleteLater();
    });
    pTimer->start(30);
}

// 20261024 ZJH P2-a2：按 Tab 下一个停的控件——焦点链里夹着不能取焦点的标签，按 Tab 会跳过（可见、可用、收 Tab 焦点的才停）
QWidget* nextTabStop(QWidget* pFrom) {
    QWidget* pW = pFrom->nextInFocusChain();   // 20261024 ZJH 往后找
    while (pW && pW != pFrom) {                // 20261024 ZJH 转一圈回来就停
        if ((pW->focusPolicy() & Qt::TabFocus) && pW->isVisible() && pW->isEnabled()) return pW;   // 20261024 ZJH 停得住
        pW = pW->nextInFocusChain();
    }
    return nullptr;   // 20261024 ZJH 没有
}

// 20261024 ZJH P2-a2 场景 newsol（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a2）：
// ① 框本身：缺省名避开已有方案 / 配方、缺省相机取空着的、对位行切格子换缺省名并按点分相机、拒了写红字不关框、建成两份文件才关；
// ② 加减行：至少留一行、删中间那行剩下的不乱；③ 运行窗口：方案库空时顶栏露「新建方案…」、操作员被权限闸挡、取消什么都不写、
// 建成即切过去（不再是临时空方案、下拉露出、「新建方案…」让开）
int scenarioNewSolution(const QString& strRoot) {
    // ---- ① 框本身 ----
    const QString strDirA = strRoot + QStringLiteral("/recipesA");   // 20261024 ZJH 已有「方案1」流程与「配方1」配方
    QDir().mkpath(qv::flowDirOf(strDirA));
    {
        QFile fFlow(qv::flowDirOf(strDirA) + QStringLiteral("/方案1.flow.json"));
        expect(fFlow.open(QIODevice::WriteOnly), "seed flow written");
        fFlow.write("{}");
        QFile fRecipe(strDirA + QStringLiteral("/配方1.recipe.json"));
        expect(fRecipe.open(QIODevice::WriteOnly), "seed recipe written");
        fRecipe.write("{}");
    }
    QJsonObject oCatalog;   // 20261024 ZJH 相机目录：C1、C2
    oCatalog.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    oCatalog.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    auto* pDlg = new NewSolutionDialog(oCatalog, strDirA);   // 20261024 ZJH 不释放（_Exit 收尾）
    pDlg->show();
    pump(100);
    expect(pDlg->solutionEdit()->text() == QStringLiteral("方案2"), "default solution name skips the existing flow", pDlg->solutionEdit()->text());
    expect(pDlg->recipeEdit()->text() == QStringLiteral("配方2"), "default recipe name skips the existing recipe", pDlg->recipeEdit()->text());
    expect(pDlg->rowCount() == 1, "one row to start with");
    expect(pDlg->rowKind(0)->currentIndex() == 0 && pDlg->rowName(0)->text() == QStringLiteral("工位1"), "row 1: inspection 工位1", pDlg->rowName(0)->text());
    // 20261104 ZJH 调机界面重排 P4：相机格换成小签 +「＋ 加相机 ▾」（rowCamera / rowCameraCount 撤了）
    expect(pDlg->rowChipCameras(0) == QStringList{QStringLiteral("C1")}, "row 1 takes the first catalog camera", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    // 20261107 ZJH S1：对位行的拍照位置数换成对位方式 + Mark 数 + 相机台数——检测行三样都藏
    expect(pDlg->rowAddCamera(0)->isVisible() && !pDlg->rowAlignMode(0)->isVisible() && !pDlg->rowMarks(0)->isVisible() && !pDlg->rowAlignCameraCount(0)->isVisible(),
           "inspection row: camera shown, align mode / Mark count / camera count hidden");
    expect(!pDlg->rowRemove(0)->isEnabled(), "a single row cannot be removed");
    // 20261102 ZJH P4-2（用户 11-01 现场走查第 2 条）：「图像来源」三选一——没枚举到真相机时缺省图片文件夹；选文件夹 / 单张图片当场弹选择框（口子注入），路径写在框里；
    // 用户亲手选过之后开框的人再报「找到真相机」不改它
    auto pPicks = std::make_shared<QStringList>();   // 20261102 ZJH 选择框被弹过几次、各是哪种（dir / file）
    pDlg->setPathPicker([pPicks](bool bFolder, const QString&) {   // 20261102 ZJH 注入选路径的口子（不弹系统框）
        *pPicks << (bFolder ? QStringLiteral("dir") : QStringLiteral("file"));                          // 20261102 ZJH 记下弹的是哪种
        return bFolder ? QStringLiteral("D:/样图/外壳") : QStringLiteral("D:/样图/1.png");               // 20261102 ZJH 交回选好的
    });
    const bool bHasSource = pDlg->sourceCombo() && pDlg->sourcePathLabel() && pDlg->sourcePickButton();   // 20261102 ZJH 三样都在
    expect(bHasSource, "P4-2: the dialog offers an image source choice with a path and a pick button");
    if (bHasSource) {   // 20261102 ZJH 三样都在才往下点
        expect(pDlg->sourceCombo()->count() == 3 && pDlg->sourceCombo()->currentIndex() == 1, "P4-2: no real camera found: the default is an image folder",
               QString::number(pDlg->sourceCombo()->currentIndex()));
        expect(pPicks->isEmpty(), "P4-2: the default alone pops no picker");
        pDlg->sourceCombo()->setCurrentIndex(2);   // 20261102 ZJH 单张图片：当场弹选文件
        pump(30);
        expect(*pPicks == QStringList{QStringLiteral("file")} && pDlg->sourcePathLabel()->text().contains(QStringLiteral("1.png")),
               "P4-2: choosing a single image pops the file picker and shows the path", pPicks->join(QLatin1Char(',')) + QStringLiteral(" / ") + pDlg->sourcePathLabel()->text());
        pDlg->sourceCombo()->setCurrentIndex(1);   // 20261102 ZJH 图片文件夹：当场弹选目录
        pump(30);
        expect(pPicks->value(1) == QStringLiteral("dir") && pDlg->sourcePathLabel()->text().contains(QStringLiteral("外壳")),
               "P4-2: choosing an image folder pops the folder picker and shows the folder", pPicks->join(QLatin1Char(',')) + QStringLiteral(" / ") + pDlg->sourcePathLabel()->text());
        pDlg->setCameraFound(true);   // 20261102 ZJH 用户已经亲手选过：不动
        expect(pDlg->sourceCombo()->currentIndex() == 1, "P4-2: a choice the user made is kept");
    }
    expect(nextTabStop(pDlg->recipeEdit()) == pDlg->rowKind(0), "Tab from the recipe name goes into the station table");
    pDlg->addRowButton()->click();
    pump(50);
    expect(nextTabStop(pDlg->rowRemove(1)) == pDlg->addRowButton(), "Tab from the last row goes to 再加一个工位 (rows sit between the names and the buttons)");
    expect(pDlg->rowCount() == 2 && pDlg->rowName(1)->text() == QStringLiteral("工位2"), "added row 2: 工位2", pDlg->rowName(1)->text());
    expect(pDlg->rowChipCameras(1) == QStringList{QStringLiteral("C2")}, "row 2 takes the camera still free", pDlg->rowChipCameras(1).join(QLatin1Char(',')));
    expect(pDlg->rowRemove(0)->isEnabled(), "two rows: either can be removed");
    pDlg->rowKind(1)->setCurrentIndex(1);   // 20261024 ZJH 第 2 行改成对位
    pump(50);
    expect(pDlg->rowName(1)->text() == QStringLiteral("对位1"), "an untouched default name follows the kind", pDlg->rowName(1)->text());
    expect(!pDlg->rowAddCamera(1)->isVisible() && pDlg->rowAlignMode(1)->isVisible() && pDlg->rowMarks(1)->isVisible() && pDlg->rowAlignCameraCount(1)->isVisible()
               && pDlg->rowAlignCameras(1)->isVisible(), "alignment row: align mode, Mark count, camera count and assigned cameras shown");
    // 20261107 ZJH S1 缺省（主控定）：对治具上的固定 Mark、2 个 Mark；相机台数跟着 Mark 数（一个点一台，同原来 4 个位置两台）
    expect(pDlg->rowAlignMode(1)->currentData().toString() == QStringLiteral("fixture") && pDlg->rowMarks(1)->value() == 2 && pDlg->rowAlignCameraCount(1)->value() == 2,
           "defaults: fixture mark, 2 Marks, 2 cameras", pDlg->rowAlignMode(1)->currentData().toString());
    // 20261024 ZJH 两台：C1 被检测行占了 → C2、再起新名字「相机1」
    expect(pDlg->rowAlignCameras(1)->text().contains(QStringLiteral("C2、相机1")), "alignment cameras: free catalog camera first, then a new name", pDlg->rowAlignCameras(1)->text());
    pDlg->rowMarks(1)->setValue(3);   // 20261107 ZJH 3 个 Mark：没改过的相机台数跟到 3
    pump(50);
    expect(pDlg->rowAlignCameras(1)->text().contains(QStringLiteral("C2、相机1、相机2")), "three Marks: three cameras", pDlg->rowAlignCameras(1)->text());
    {   // 20261024 ZJH 检测行改用 C2：对位行重分（20261104 ZJH P4：小签上加 C2、去掉 C1）
        QComboBox* pAdd0 = pDlg->rowAddCamera(0);                  // 20261104 ZJH 第 1 行的下拉
        const int nC2 = pAdd0->findData(QStringLiteral("C2"));     // 20261104 ZJH 列表里的 C2
        pAdd0->setCurrentIndex(nC2);
        emit pAdd0->activated(nC2);                                // 20261104 ZJH 同用户点了它
        pump(30);
        pDlg->rowChipRemove(0, 0)->click();                        // 20261104 ZJH 去掉 C1
    }
    pump(50);
    expect(pDlg->rowChipCameras(0) == QStringList{QStringLiteral("C2")}, "the inspection row is now on C2", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    expect(pDlg->rowAlignCameras(1)->text().contains(QStringLiteral("C1、相机1、相机2")), "the alignment row re-assigns when the inspection camera changes", pDlg->rowAlignCameras(1)->text());
    pDlg->rowName(1)->setText(QStringLiteral("贴合"));   // 20261024 ZJH 用户改过的名字：换类型不动它
    pDlg->rowKind(1)->setCurrentIndex(0);
    pDlg->rowKind(1)->setCurrentIndex(1);
    pump(50);
    expect(pDlg->rowName(1)->text() == QStringLiteral("贴合"), "a name the user typed survives kind changes", pDlg->rowName(1)->text());
    // 20261024 ZJH 拒：重名、奇数位置——红字、框不关、什么都没写
    pDlg->rowName(1)->setText(QStringLiteral("工位1"));
    pDlg->createButton()->click();
    pump(50);
    expect(pDlg->isVisible() && pDlg->errorLabel()->isVisible() && pDlg->errorLabel()->text().contains(QStringLiteral("第 2 行")),
           "duplicate name: red text naming row 2, the dialog stays", pDlg->errorLabel()->text());
    pDlg->rowName(1)->setText(QStringLiteral("贴合"));
    // 20261107 ZJH S1（原 P2-g4 的「1 = 上料定位、奇数补齐成偶数」）：对基准 + 1 个 Mark = 原来的上料定位；Mark 数钳在这种方式的上限；
    // 相机台数改过就不再跟 Mark 数、上限 = Mark 数
    pDlg->rowAlignMode(1)->setCurrentIndex(pDlg->rowAlignMode(1)->findData(QStringLiteral("ref")));
    pDlg->rowMarks(1)->setValue(1);
    pump(20);
    expect(pDlg->rowMarks(1)->value() == 1 && pDlg->rowAlignCameraCount(1)->value() == 1 && pDlg->rowAlignCameraCount(1)->maximum() == 1,
           "reference + 1 Mark (the old feed locating) is allowed; the camera count follows to 1", QString::number(pDlg->rowMarks(1)->value()));
    pDlg->rowMarks(1)->setValue(99);
    pump(20);
    expect(pDlg->rowMarks(1)->value() == quartz::assembly::asmAlignMaxMarks(quartz::assembly::AsmAlignMode::Reference), "the Mark count is clamped at the mode's maximum",
           QString::number(pDlg->rowMarks(1)->value()));
    pDlg->rowAlignCameraCount(1)->setValue(1);   // 20261107 ZJH 用户亲手改成 1 台
    pDlg->rowMarks(1)->setValue(3);
    pump(20);
    expect(pDlg->rowAlignCameraCount(1)->value() == 1 && pDlg->rowAlignCameras(1)->text().contains(QStringLiteral("相机：C1（")),
           "a camera count the user set stays when the Mark count changes", pDlg->rowAlignCameras(1)->text());
    expect(!QFileInfo::exists(qv::flowDirOf(strDirA) + QStringLiteral("/方案2.flow.json")), "refusals write nothing");
    // 20261024 ZJH 先改回能建成的样子——下面回车要是真等于「新建」就会建成、关框（变异 U23 才抓得到）；20261107 ZJH S1 对治具 2 个 Mark、2 台相机（同原来 4 个位置）
    pDlg->rowAlignMode(1)->setCurrentIndex(pDlg->rowAlignMode(1)->findData(QStringLiteral("fixture")));
    pDlg->rowMarks(1)->setValue(2);
    pDlg->rowAlignCameraCount(1)->setValue(2);
    {   // 20261024 ZJH 评审次要：回车不等于「新建」（名字格里敲回车不写盘、不关框）；相机下拉键入新名字回车不塞进列表
        QKeyEvent evEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(pDlg->solutionEdit(), &evEnter);
        pump(300);   // 20261024 ZJH 默认按钮被回车「点」是 animateClick（约 100 ms 后才松开发 clicked）：等够
        expect(pDlg->isVisible() && !QFileInfo::exists(qv::flowDirOf(strDirA) + QStringLiteral("/方案2.flow.json")), "Enter in the name field neither creates nor closes");
        // 20261104 ZJH P4：相机打新名字改在「＋ 加相机 ▾」里——回车收成一个小签，不塞进列表
        QComboBox* pAdd0 = pDlg->rowAddCamera(0);   // 20261104 ZJH 第 1 行的下拉
        const int nItems = pAdd0->count();          // 20261024 ZJH 列表里原有几项（相机目录 + 空着）
        pAdd0->lineEdit()->setText(QStringLiteral("新相机"));
        QKeyEvent evEnter2(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(pAdd0->lineEdit(), &evEnter2);
        pump(50);
        expect(pAdd0->count() == nItems, "a typed camera name is not inserted into the list", QString::number(pAdd0->count()));
        expect(pDlg->rowChipCameras(0) == (QStringList{QStringLiteral("C2"), QStringLiteral("新相机")}), "the typed name becomes a chip", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
        pDlg->rowChipRemove(0, 1)->click();   // 20261104 ZJH 去掉它
        pump(30);
        // 20261024 ZJH 改回（20261026 ZJH P2-c4：两台：C2 与目录里没有的「新3」——建成两台相机的检测工位、每台一个图像源）
        pAdd0->lineEdit()->setText(QStringLiteral("新3"));
        QKeyEvent evEnter3(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(pAdd0->lineEdit(), &evEnter3);
        pump(50);
        // 20261104 ZJH P4：台数 = 小签个数（台数框撤了，检测多台也不再另列一句「共 N 台」）；对位行不摆下拉
        expect(pDlg->rowChipCount(0) == 2 && pDlg->rowChipCameras(0) == (QStringList{QStringLiteral("C2"), QStringLiteral("新3")}), "two chips: C2 and the typed 新3",
               pDlg->rowChipCameras(0).join(QLatin1Char(',')));
        expect(!pDlg->rowAlignCameras(0)->isVisible(), "an inspection row lists no extra camera sentence (the chips are the cameras)");
        expect(!pDlg->rowAddCamera(1)->isVisible(), "alignment row: no camera chips");
    }
    expect(!pDlg->runningLabel()->isVisible(), "line not running: no running note");
    pDlg->setLineRunning(true);
    expect(pDlg->runningLabel()->isVisible(), "line running: the note says the line will stop");
    pDlg->createButton()->click();
    pump(50);
    expect(!pDlg->isVisible() && pDlg->result() == QDialog::Accepted, "created: the dialog closes accepted");
    expect(QFileInfo::exists(qv::flowDirOf(strDirA) + QStringLiteral("/方案2.flow.json")), "the flow file is written");
    expect(QFileInfo(pDlg->recipePath()).fileName() == QStringLiteral("配方2.recipe.json") && QFileInfo::exists(pDlg->recipePath()), "recipePath is the written recipe", pDlg->recipePath());
    {   // 20261024 ZJH 评审：建成的内容要对——检测站用 C2、对位站两个点按 C1 / 相机1 分（框里显示的就是写进去的）
        qv::Solution flowBack;   // 20261024 ZJH 读回流程文件
        QString strErr;
        expect(flowBack.load(qv::flowDirOf(strDirA) + QStringLiteral("/方案2.flow.json"), &strErr), "the flow file loads", strErr);
        const qv::StationDef* pInsp = flowBack.station(QStringLiteral("工位1"));
        expect(pInsp && pInsp->lstCameras == (QStringList{QStringLiteral("C2"), QStringLiteral("新3")}), "inspection station uses both typed cameras");   // 20261026 ZJH P2-c4
        expect(pInsp && pInsp->flow.nodes.size() == 2, "an image source per camera");   // 20261026 ZJH P2-c4
        // 20261102 ZJH P4-2：框里选的图片文件夹写进了检测工位的图像源
        expect(pInsp && !pInsp->flow.nodes.isEmpty() && pInsp->flow.nodes[0].params.value(QStringLiteral("source")).toString() == QStringLiteral("folder")
                   && pInsp->flow.nodes[0].params.value(QStringLiteral("imageFile")).toString() == QStringLiteral("D:/样图/外壳"),
               "P4-2: the image source carries the chosen folder", pInsp && !pInsp->flow.nodes.isEmpty() ? pInsp->flow.nodes[0].params.value(QStringLiteral("source")).toString() : QString());
        expect(flowBack.cameras.value(QStringLiteral("新3")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"), "the second camera is simulated");   // 20261026 ZJH P2-c4
        const qv::StationDef* pAsm = flowBack.station(QStringLiteral("贴合"));
        quartz::assembly::AssemblyDef def;
        const bool bAsm = pAsm && qv::isAssemblyStation(*pAsm) && quartz::assembly::assemblyDefOf(*pAsm, &def, &strErr);
        // 20261026 ZJH P2-f2a：4 个生产位置在前，每台相机补的标定点接在后面
        const auto nCalib = std::count_if(def.vecPositions.cbegin(), def.vecPositions.cend(), [](const quartz::assembly::AsmPosition& p) { return p.eRole == quartz::assembly::AsmRole::Calib; });
        expect(bAsm && def.vecPositions.size() - nCalib == 4 && nCalib == 2, "the alignment row became an assembly station with 4 positions plus a calib point per camera", QString::number(def.vecPositions.size()));
        if (bAsm && def.vecPositions.size() >= 4) {
            expect(def.vecPositions[0].strCamera == QStringLiteral("C1") && def.vecPositions[2].strCamera == QStringLiteral("相机1"),
                   "point 1 on C1, point 2 on 相机1 (as shown)", def.vecPositions[2].strCamera);
        }
        expect(flowBack.cameras.value(QStringLiteral("相机1")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"),
               "the new camera name is a simulated camera");
    }

    // ---- ② 加减行 ----
    auto* pDlg2 = new NewSolutionDialog(QJsonObject(), strRoot + QStringLiteral("/recipesEmpty"));   // 20261024 ZJH 空目录、空相机目录（开机没方案）
    pDlg2->show();
    pump(50);
    expect(pDlg2->solutionEdit()->text() == QStringLiteral("方案1") && pDlg2->rowChipCameras(0) == QStringList{QStringLiteral("相机1")},
           "empty catalog: 方案1 and a new camera name", pDlg2->rowChipCameras(0).join(QLatin1Char(',')));
    expect(pDlg2->rowChipText(0, 0).contains(QStringLiteral("空着")), "empty catalog: the default chip is an empty slot", pDlg2->rowChipText(0, 0));   // 20261104 ZJH P4
    pDlg2->addRowButton()->click();
    pDlg2->addRowButton()->click();
    pump(50);
    expect(pDlg2->rowCount() == 3 && pDlg2->rowChipCameras(2) == QStringList{QStringLiteral("相机3")}, "three rows, cameras 相机1–3", pDlg2->rowChipCameras(2).join(QLatin1Char(',')));
    pDlg2->rowRemove(1)->click();   // 20261024 ZJH 删中间那行（在它自己的点击信号里）
    pump(50);
    expect(pDlg2->rowCount() == 2 && pDlg2->rowName(0)->text() == QStringLiteral("工位1") && pDlg2->rowName(1)->text() == QStringLiteral("工位3"),
           "removing the middle row keeps the others in order", pDlg2->rowName(1)->text());
    // 20261024 ZJH 评审：两个对位行——后面的避开前面的（没有检测行时从「相机1」起）
    pDlg2->rowKind(0)->setCurrentIndex(1);
    pDlg2->rowKind(1)->setCurrentIndex(1);
    pump(50);
    expect(pDlg2->rowAlignCameras(0)->text().contains(QStringLiteral("相机1、相机2")), "first alignment row: 相机1、相机2", pDlg2->rowAlignCameras(0)->text());
    expect(pDlg2->rowAlignCameras(1)->text().contains(QStringLiteral("相机3、相机4")), "second alignment row skips the first row's cameras", pDlg2->rowAlignCameras(1)->text());
    pDlg2->rowRemove(1)->click();
    pump(50);
    expect(pDlg2->rowCount() == 1 && !pDlg2->rowRemove(0)->isEnabled(), "back to one row: it cannot be removed");
    pDlg2->rowRemove(0)->click();   // 20261024 ZJH 灰着点也不删
    pump(50);
    expect(pDlg2->rowCount() == 1, "the last row stays");
    // 20261024 ZJH 评审次要：行多了滚到新加的那一行
    pDlg2->resize(760, 320);
    for (int i = 0; i < 8; ++i) pDlg2->addRowButton()->click();
    pump(200);
    auto* pScrollArea = pDlg2->findChild<QScrollArea*>();
    expect(pScrollArea && pScrollArea->verticalScrollBar()->value() > 0, "many rows: the table scrolls to the new row",
           pScrollArea ? QString::number(pScrollArea->verticalScrollBar()->value()) : QString());
    pDlg2->reject();

    // 20261102 ZJH P4-2：目录里的模拟相机写成「模拟相机（Sim1）」（原来只写 Sim1，没说是什么）；建出来的相机名照旧是 Sim1。找到真相机时缺省相机来源、不写来源键
    {
        QJsonObject oSim;   // 20261102 ZJH 相机目录：一台真的 C1、一台模拟 Sim1
        oSim.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
        oSim.insert(QStringLiteral("Sim1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
        const QString strDirS = strRoot + QStringLiteral("/recipesSim");   // 20261102 ZJH 落盘目录
        QDir().mkpath(strDirS);   // 20261102 ZJH 配方目录要先在
        auto* pDlgS = new NewSolutionDialog(oSim, strDirS);   // 20261102 ZJH 不释放（_Exit 收尾）
        pDlgS->setCameraFound(true);                          // 20261102 ZJH 本机枚举到真相机
        pDlgS->show();
        pump(50);
        expect(pDlgS->sourceCombo() && pDlgS->sourceCombo()->currentIndex() == 0, "P4-2: a real camera found: the default is the camera",
               pDlgS->sourceCombo() ? QString::number(pDlgS->sourceCombo()->currentIndex()) : QString());
        expect(pDlgS->sourcePathLabel() && !pDlgS->sourcePathLabel()->isVisible(), "P4-2: camera source: no path shown");
        pDlgS->addRowButton()->click();   // 20261102 ZJH 第 2 行分到空着的 Sim1
        pump(50);
        expect(pDlgS->rowChipText(1, 0) == QStringLiteral("模拟相机（Sim1）"), "P4-2: a simulated catalog camera reads 模拟相机（Sim1）", pDlgS->rowChipText(1, 0));   // 20261104 ZJH P4：小签上的字
        expect(pDlgS->rowAddCamera(0)->findText(QStringLiteral("模拟相机（Sim1）")) >= 0 && pDlgS->rowAddCamera(0)->findText(QStringLiteral("Sim1")) < 0,
               "P4-2: the camera list shows it by that label");
        pDlgS->createButton()->click();
        pump(50);
        qv::Solution flowS;   // 20261102 ZJH 读回流程文件
        QString strErrS;      // 20261102 ZJH 读不回的原因
        expect(flowS.load(qv::flowDirOf(strDirS) + QStringLiteral("/方案1.flow.json"), &strErrS), "P4-2: the flow file loads", strErrS);
        const qv::StationDef* pSimSt = flowS.station(QStringLiteral("工位2"));   // 20261102 ZJH 用 Sim1 的那个工位
        expect(pSimSt && pSimSt->lstCameras == QStringList{QStringLiteral("Sim1")}, "P4-2: the station's camera is still named Sim1",
               pSimSt ? pSimSt->lstCameras.join(QLatin1Char(',')) : QString());
        const qv::StationDef* pCamSt = flowS.station(QStringLiteral("工位1"));   // 20261102 ZJH 相机来源的工位
        expect(pCamSt && !pCamSt->flow.nodes.isEmpty() && !pCamSt->flow.nodes[0].params.contains(QStringLiteral("source")), "P4-2: camera source writes no source key");
    }

    // ---- ③ 运行窗口：没有方案开机 → 「新建方案…」→ 建成切过去 ----
    const QString strDirB = strRoot + QStringLiteral("/recipesB");   // 20261024 ZJH 评审 A-1：故意不预建（干净机器上还没有 recipes/）
    auto* pReg = new qv::ToolRegistry();   // 20261024 ZJH 真插件 + 内置流程工具（合成时按规格补缺省；不释放）
    {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
        QString strErr;
        qv::registerBuiltinFlowTools(*pReg, &strErr);
    }
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("（没有打开方案）")));   // 20261024 ZJH 同组合根开机没方案
    qv::markBootFallback(*pSol);
    auto* pMgr = new qv::RecipeManager(*pSol, QString());
    auto pbFailLoad = std::make_shared<bool>(false);   // 20261024 ZJH 置真 = 装载器失败（造「建好了但没切过去」）
    pMgr->setLoader([pReg, strDirB, pbFailLoad](const QString& strPath, qv::Solution* pOut, QString* pErr) {   // 20261024 ZJH 同组合根：认配方
        if (*pbFailLoad) {   // 20261024 ZJH 造失败
            if (pErr) *pErr = QStringLiteral("装载器坏了");
            return false;
        }
        return qv::loadSolutionFile(strPath, qv::flowDirOf(strDirB), *pReg, pOut, pErr);
    });
    pMgr->setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });   // 20261024 ZJH 不真装配
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());
    pWin->resize(1600, 900);
    pWin->show();
    pump(150);
    auto* pBar = pWin->findChild<TopBar*>();
    expect(pBar && pBar->newSolutionButton() && !pBar->newSolutionButton()->isVisible(), "no recipe manager wired: no 新建方案… entry");
    if (!pBar || !pBar->newSolutionButton()) return g_nFails;
    pWin->setRecipeManager(pMgr, strDirB);
    pump(50);
    expect(pBar->newSolutionButton()->isVisible(), "no solution open and an empty library: the top bar offers 新建方案…");
    auto* pFooter = pWin->findChild<StatusFooter*>();   // 20261024 ZJH 底栏（看提示）
    PermGuard::instance().logout();   // 20261024 ZJH 操作员：没有「增删配方」、没注入提权 → 不开框
    expect(!pWin->showNewSolutionDialog() && QApplication::activeModalWidget() == nullptr, "an operator is stopped by the permission gate");
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("增删配方")), "refused: the footer says which permission and where to go",
           pFooter ? pFooter->hintText() : QString());
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    // 20261024 ZJH 取消；框开着时再调一次不叠第二层（评审次要：重入）
    auto pnReentry = std::make_shared<int>(-1);   // 20261024 ZJH 框开着时再调的结果（-1 = 没调到）
    onModalLater([pWin, pnReentry](QWidget* pModal) {
        auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
        if (!pDlgM) return false;   // 20261024 ZJH 还不是它
        *pnReentry = pWin->showNewSolutionDialog() ? 1 : 0;   // 20261024 ZJH 开着时再开
        pDlgM->cancelButton()->click();
        return true;
    }, "cancel: the dialog showed up");
    expect(!pWin->showNewSolutionDialog(), "cancel: nothing created");
    expect(*pnReentry == 0 && QApplication::activeModalWidget() == nullptr, "a second open while one is showing is refused", QString::number(*pnReentry));
    expect(QDir(strDirB).exists(), "the recipe directory is created before the dialog opens (clean machine)");
    expect(QDir(strDirB).entryList({QStringLiteral("*.recipe.json")}, QDir::Files).isEmpty(), "cancel writes no recipe");
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("随时可以再开")), "cancel with no solution open: the footer points at 新建方案…",
           pFooter ? pFooter->hintText() : QString());
    // 20261024 ZJH 评审 A-5：框开着时登出了——「新建」写红字不写盘（不弹登录：那是第 3 级）
    auto pstrLostPerm = std::make_shared<QString>();   // 20261024 ZJH 那时的红字
    onModalLater([pstrLostPerm](QWidget* pModal) {
        auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
        if (!pDlgM) return false;
        PermGuard::instance().logout();          // 20261024 ZJH 框开着时闲置登出
        pDlgM->createButton()->click();
        *pstrLostPerm = pDlgM->isVisible() ? pDlgM->errorLabel()->text() : QStringLiteral("<closed>");
        pDlgM->cancelButton()->click();
        return true;
    }, "lost permission: the dialog showed up");
    expect(!pWin->showNewSolutionDialog(), "lost permission: nothing created");
    expect(pstrLostPerm->contains(QStringLiteral("权限")), "lost permission while open: red text, dialog stays", *pstrLostPerm);
    expect(QDir(strDirB).entryList({QStringLiteral("*.recipe.json")}, QDir::Files).isEmpty(), "lost permission writes no recipe");
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    // 20261024 ZJH 产线闸：受 PLC 控制且没接管——开框前拦；框开着时才变成受控，「新建」写红字不写盘
    auto* pLineFake = new SystemLineFake;   // 20261024 ZJH 假产线（不释放）
    auto* pLineRt = new qv::LineRuntime;    // 20261024 ZJH 产线运行时（不释放）
    pLineRt->setSteps(pLineFake->steps());
    expect(pLineRt->boot(false, nullptr), "line runtime boots to ready");
    pWin->setLineRuntime(pLineRt);
    pump(100);
    pLineRt->setRemoteControlled(true);   // 20261024 ZJH 受 PLC 控制、没接管
    expect(!pWin->showNewSolutionDialog() && QApplication::activeModalWidget() == nullptr, "PLC in control: the dialog does not open");
    pLineRt->setRemoteControlled(false);
    auto pstrLineErr = std::make_shared<QString>();   // 20261024 ZJH 框开着时变受控后的红字
    onModalLater([pLineRt, pstrLineErr](QWidget* pModal) {
        auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
        if (!pDlgM) return false;
        pLineRt->setRemoteControlled(true);   // 20261024 ZJH 框开着时 PLC 拿走了控制
        pDlgM->createButton()->click();
        *pstrLineErr = pDlgM->isVisible() ? pDlgM->errorLabel()->text() : QStringLiteral("<closed>");
        pDlgM->cancelButton()->click();
        return true;
    }, "PLC takes control while open: the dialog showed up");
    expect(!pWin->showNewSolutionDialog(), "PLC took control while open: nothing created");
    expect(!pstrLineErr->isEmpty() && *pstrLineErr != QStringLiteral("<closed>"), "PLC took control while open: red text, dialog stays", *pstrLineErr);
    expect(QDir(strDirB).entryList({QStringLiteral("*.recipe.json")}, QDir::Files).isEmpty(), "PLC took control while open: no recipe written");
    pLineRt->setRemoteControlled(false);
    pWin->setLineRuntime(nullptr);   // 20261024 ZJH 摘掉（下面不再要产线）
    pump(50);
    // 20261024 ZJH 评审：先进方案库再切——切过去那一刻（recipeChanged）配方号就查得到（产线控制块报的号）
    auto pnSwitchNo = std::make_shared<int>(-1);   // 20261024 ZJH 切过去那一刻报的号
    QObject::connect(pMgr, &qv::RecipeManager::recipeChanged, pWin, [pnSwitchNo](const qv::RecipeInfo& info) { *pnSwitchNo = info.nRecipeNo; });
    // 20261024 ZJH 建成：走顶栏入口（直连：点下去框就在 click() 里 exec，所以先挂好等框的表）
    onModalLater([](QWidget* pModal) {
        auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
        if (!pDlgM) return false;
        pDlgM->createButton()->click();   // 20261024 ZJH 缺省一行检测、直接「新建」
        return true;
    }, "create: the dialog showed up");
    pBar->newSolutionButton()->click();
    pump(200);
    expect(!qv::isBootFallback(*pSol), "switched: no longer the temporary empty solution");
    expect(pSol->station(QStringLiteral("工位1")) != nullptr, "the new inspection station is loaded", QString::number(pSol->stations.size()));
    expect(qv::flowNameOf(*pSol) == QStringLiteral("方案1"), "the loaded recipe hangs on the new flow", qv::flowNameOf(*pSol));
    expect(!pBar->newSolutionButton()->isVisible(), "a solution is open: 新建方案… steps aside");
    // 20261102 ZJH P4-1（用户 11-01 现场走查第 1 条）：开着方案时调机态顶栏照样露「新建方案…」；生产态不露
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(150);
    expect(pBar->newSolutionButton()->isVisible() && pBar->newSolutionButton()->accessibleName().contains(QStringLiteral("新建方案")),
           "P4-1: setup mode with a solution open: the top bar offers 新建方案…");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(150);
    expect(!pBar->newSolutionButton()->isVisible(), "P4-1: production mode with a solution open: hidden");
    // 20261024 ZJH 评审：先进方案库再切——切过去时配方号查得到、文件里写死了同一个号
    const int nNo = pMgr->currentRecipeNo();   // 20261024 ZJH 当前配方号
    QFile fRecipe(strDirB + QStringLiteral("/配方1.recipe.json"));
    const int nFileNo = fRecipe.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(fRecipe.readAll()).object().value(QStringLiteral("recipeNo")).toInt() : -1;
    expect(nNo > 0 && nFileNo == nNo, "the new recipe has its number pinned before the switch", QStringLiteral("%1 / %2").arg(nNo).arg(nFileNo));
    expect(*pnSwitchNo == nNo, "the switch itself already reports the pinned number", QString::number(*pnSwitchNo));
    // 20261024 ZJH 评审 A-6：建好了但没切过去——提示框说清楚（不只是底栏），还在原来那份上
    *pbFailLoad = true;
    auto pstrBox = std::make_shared<QString>();   // 20261024 ZJH 提示框的字
    onModalLater([](QWidget* pModal) {
        auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
        if (!pDlgM) return false;
        pDlgM->createButton()->click();   // 20261024 ZJH 缺省 方案2 / 配方2
        return true;
    }, "switch failure: the dialog showed up");
    onModalLater([pstrBox](QWidget* pModal) {
        auto* pBox = qobject_cast<QMessageBox*>(pModal);
        if (!pBox) return false;          // 20261024 ZJH 还在框那一步
        *pstrBox = pBox->text();
        pBox->done(QMessageBox::Ok);      // 20261024 ZJH 关掉
        return true;
    }, "switch failure: the message box showed up");
    expect(!pWin->showNewSolutionDialog(), "switch failure: reported as not switched");
    expect(pstrBox->contains(QStringLiteral("没切过去")) && pstrBox->contains(QStringLiteral("配方2")), "the box says it was created but not switched", *pstrBox);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("配方1.recipe.json"), "still on the first recipe", pMgr->currentPath());
    expect(QFileInfo::exists(strDirB + QStringLiteral("/配方2.recipe.json")), "the second solution's recipe is on disk (pick it from the list)");
    *pbFailLoad = false;

    // ---- ④ 顶栏入口的两个条件各自起作用（评审 A-3）----
    auto* pBarT = new TopBar();   // 20261024 ZJH 单独一条顶栏（不释放）
    expect(pBarT->newSolutionButton()->isHidden(), "top bar alone: no entry until it is made available");
    pBarT->setNewSolutionAvailable(true);
    expect(!pBarT->newSolutionButton()->isHidden(), "available + empty library: shown");
    pBarT->setSolutions({QStringLiteral("线A")}, 0);   // 20261024 ZJH P2-a4：方案库不空由方案表定
    expect(pBarT->newSolutionButton()->isHidden(), "a non-empty library hides it");
    pBarT->setSolutions({}, -1);
    pBarT->setNewSolutionAvailable(false);
    expect(pBarT->newSolutionButton()->isHidden(), "not available (a solution is open): hidden even with an empty library");
    // 20261102 ZJH P4-1：接上方案库后调机态一直露（开着方案、库不空也露）；生产态照旧只看「没打开方案且库空」
    pBarT->setNewSolutionEntry(true);
    pBarT->setSolutions({QStringLiteral("线A")}, 0);
    pBarT->setEditEntriesVisible(true);    // 20261102 ZJH 调机态
    expect(!pBarT->newSolutionButton()->isHidden(), "P4-1: setup mode with a library: shown with a solution open");
    pBarT->setEditEntriesVisible(false);   // 20261102 ZJH 生产态
    expect(pBarT->newSolutionButton()->isHidden(), "P4-1: production mode with a solution open: hidden");
    pBarT->setNewSolutionEntry(false);
    pBarT->setEditEntriesVisible(true);    // 20261102 ZJH 没接方案库：调机态也不露（没地方落文件）
    expect(pBarT->newSolutionButton()->isHidden(), "P4-1: no library wired: hidden even in setup mode");
    pBarT->setEditEntriesVisible(false);
    pBarT->setSolutions({}, -1);
    pBarT->setRecipeSwitchEnabled(false);   // 20261024 ZJH P2-a4 变异 B11：换型进行中两个下拉一起禁
    expect(!pBarT->solutionCombo()->isEnabled() && !pBarT->recipeCombo()->isEnabled(), "switching: both menus are disabled");
    pBarT->setRecipeSwitchEnabled(true);
    // 20261024 ZJH 运行窗口：开着库外的方案（--solution 指库外文件）、方案库空——不露（那时生产态不该有建方案入口）
    auto* pSol3 = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("库外方案")));   // 20261024 ZJH 不是临时空方案
    auto* pMgr3 = new qv::RecipeManager(*pSol3, QString());
    auto* pWin3 = new RunWindow(*pSol3, *pReg, QVector<qv::PluginRecord>());
    pWin3->show();
    pump(100);
    pWin3->setRecipeManager(pMgr3, strRoot + QStringLiteral("/recipesEmpty3"));
    pump(50);
    auto* pBar3 = pWin3->findChild<TopBar*>();
    expect(pBar3 && pBar3->newSolutionButton()->isHidden(), "a solution open from outside the library: no 新建方案… even with an empty library");
    pWin3->hide();
    // 20261024 ZJH 临时空方案 + 方案库不空（开机没有缺省配方）：不露「新建方案…」，下拉里选一份——确认框里「从」那一格写临时空方案的名字（原来是空的）
    auto* pSol4 = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("（没有打开方案）")));
    qv::markBootFallback(*pSol4);
    auto* pMgr4 = new qv::RecipeManager(*pSol4, QString());
    auto* pWin4 = new RunWindow(*pSol4, *pReg, QVector<qv::PluginRecord>());
    pWin4->show();
    pump(100);
    pWin4->setRecipeManager(pMgr4, strDirB);   // 20261024 ZJH 库里有 配方1、配方2
    pump(50);
    auto* pBar4 = pWin4->findChild<TopBar*>();
    expect(pBar4 && pBar4->newSolutionButton()->isHidden(), "no solution open but a non-empty library: pick from the list, no 新建方案…");
    auto pstrConfirm = std::make_shared<QString>();   // 20261024 ZJH 确认框的字
    onModalLater([pstrConfirm](QWidget* pModal) {
        auto* pBox = qobject_cast<QMessageBox*>(pModal);
        if (!pBox) return false;
        *pstrConfirm = pBox->text();
        for (QAbstractButton* pBtn : pBox->buttons()) {   // 20261024 ZJH 点「取消」（不换）
            if (pBtn->text() == QStringLiteral("取消")) { pBtn->click(); break; }
        }
        return true;
    }, "switch confirm box showed up");
    if (pBar4) emit pBar4->recipeIndexSelected(0);   // 20261024 ZJH 用户在下拉里选了第一份
    pump(100);
    expect(pstrConfirm->contains(QStringLiteral("（没有打开方案）")), "the confirm box names the temporary empty solution as the one being left", *pstrConfirm);
    pWin4->hide();
    return g_nFails;
}

// ============================================================================
// 20261028 ZJH P3-g / P3-i 场景 p3gi（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §7 §9，审核 V10 V12）：
// ① 生产画面：检查项面板里面有「检查项」区块标题条（面板仍是中央区的直接孩子，不另包一层）；工位节点栏两条标题条「工位」「节点」；
// ② 判定块停着写「待机」+「启动后显示本件判定」，画成面板底 + 1 px 边框、次要字色（不再是正文色的 72 pt 黑字）；来了判定换回彩底；
// ③ 报警面板一条报警都没有时摆空状态、表格藏起；来了报警换回表格；
// ④ 工具面板选了工具、没试跑时摆「还没试跑」空状态，主按钮发试跑信号；跑过 / 装配工步不摆；标题条跟着写工具名；
// ⑤ 调机态：区块之间 8 px（工位列表 ↔ 工具流程竖缝、工具流程 ↔ 工具面板横缝）；工位列表 / 工具库 / 工具面板顶上各一条 28 px 标题条，
//    「加工位」挂在工位标题条上；没选工具时工具面板摆「还没选工具」空状态
// ============================================================================
int scenarioEmptyRegionP3gi(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261028 ZJH 故意不释放（进程收尾一把杀）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    QWidget* pHost = pWin->panelHost();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261028 ZJH 工程师：能进调机态
    pump(150);
    const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH 当前（深色）令牌
    // ---- ① 生产画面的区块标题条 ----
    CheckItemTable* pChecks = nullptr;   // 20261028 ZJH 运行画面自己的那张（回看面板里还有一张，按「中央区的直接孩子」认）
    for (CheckItemTable* p : pHost->findChildren<CheckItemTable*>(Qt::FindDirectChildrenOnly)) pChecks = p;
    expect(pChecks != nullptr, "the check item panel is a direct child of the panel host");
    if (pChecks) {
        RegionHeader* pHead = pChecks->regionHeader();
        expect(pHead && pHead->parentWidget() == pChecks && pHead->isVisibleTo(pChecks) && pHead->title() == QStringLiteral("检查项"),
               "the check item panel carries a 检查项 region header inside itself", pHead ? pHead->title() : QString());
        expect(pHead && pHead->height() == t.nRegionHeaderPx, "the header is 28 px high", pHead ? QString::number(pHead->height()) : QString());
    }
    auto* pRail = pWin->findChild<RailBar*>();
    expect(pRail && pRail->stationHeader() && pRail->stationHeader()->title() == QStringLiteral("工位") && pRail->nodeHeader()
               && pRail->nodeHeader()->title() == QStringLiteral("节点"),
           "the station rail has 工位 and 节点 region headers");
    // 20261028 ZJH P3-gi 变异补强（g17 / g18 存活）：两条标题条真摆在栏里（没被藏），不只是有这个对象
    expect(pRail && pRail->stationHeader() && pRail->nodeHeader() && pRail->stationHeader()->isVisibleTo(pRail) && pRail->nodeHeader()->isVisibleTo(pRail),
           "both rail headers are shown");
    // 20261028 ZJH P3-gi 变异补强（g16 存活）：历史回看里那张检查项表把标题条藏掉（回看右半边自己有版面，下面紧跟图）
    auto* pHistory = pWin->findChild<HistoryPanel*>();                                                // 20261028 ZJH 运行画面构造时就建好的回看面板
    CheckItemTable* pHistChecks = pHistory ? pHistory->findChild<CheckItemTable*>() : nullptr;      // 20261028 ZJH 它里面那张检查项表
    expect(pHistChecks && pHistChecks->regionHeader() && !pHistChecks->regionHeader()->isVisibleTo(pHistChecks),
           "the history replay check table hides its region header");
    // 20261028 ZJH P3-z 实机截图补：开机停着（台架没给运行时 = 不在跑）时运行画面自己的判定块就是待机——原来切到还没出过记录的工位摆 None（「--」+「耗时 0 ms」）
    auto* pWinVerdict = pWin->findChild<VerdictBlock*>(QStringLiteral("verdictBlock"));   // 20261028 ZJH 运行画面右上的判定块
    expect(pWinVerdict && pWinVerdict->isIdle() && pWinVerdict->bigText() == QStringLiteral("待机"), "after start-up with the line stopped the verdict block reads standby",
           pWinVerdict ? pWinVerdict->bigText() + QStringLiteral(" | ") + pWinVerdict->smallText() : QStringLiteral("no verdict block"));
    // ---- ② 判定块停着：待机、安静样式 ----
    auto* pVerdict = new VerdictBlock();   // 20261028 ZJH 单独一块（故意不释放）：定尺寸好取像素
    pVerdict->resize(240, 160);
    pVerdict->setIdle();
    expect(pVerdict->bigText() == QStringLiteral("待机") && pVerdict->smallText() == QStringLiteral("启动后显示本件判定"), "idle: 待机 with the caption",
           pVerdict->bigText() + QStringLiteral(" | ") + pVerdict->smallText());
    const QImage imgIdle = pVerdict->grab().toImage();   // 20261028 ZJH 离屏画一张
    const qreal dDpr = imgIdle.devicePixelRatio();       // 20261028 ZJH 逻辑坐标 → 设备像素
    const auto fnPx = [dDpr](const QImage& img, int nX, int nY) { return img.pixelColor(static_cast<int>(nX * dDpr), static_cast<int>(nY * dDpr)); };
    expect(nearColor(fnPx(imgIdle, 120, 8), t.colorPanel, 6), "idle: panel background", fnPx(imgIdle, 120, 8).name());
    expect(nearColor(fnPx(imgIdle, 0, 80), t.colorBorder, 24), "idle: 1 px border on the left edge", fnPx(imgIdle, 0, 80).name());
    int nTextPx = 0;   // 20261028 ZJH 接近正文色的像素（原来 72 pt「--」是正文色）
    int nDimPx = 0;    // 20261028 ZJH 接近次要字色的像素（「待机」与说明）
    for (int y = 0; y < imgIdle.height(); ++y) {
        for (int x = 0; x < imgIdle.width(); ++x) {
            const QColor c = imgIdle.pixelColor(x, y);
            if (nearColor(c, t.colorText, 10)) ++nTextPx;
            if (nearColor(c, t.colorTextDim, 10)) ++nDimPx;
        }
    }
    // 20261028 ZJH 抗锯齿边上会有零星几个像素落进正文色的容差里（实测 6 个）；原来 72 pt 正文色的「--」是成千上万个，比次要字色还多
    expect(nTextPx * 10 < nDimPx && nDimPx > 30, "idle: the words are drawn in the dim text colour, (almost) nothing in body text colour",
           QStringLiteral("text=%1 dim=%2").arg(nTextPx).arg(nDimPx));
    pVerdict->setVerdict(VerdictBlock::Verdict::Ok, 5, 1000);
    expect(nearColor(fnPx(pVerdict->grab().toImage(), 120, 8), t.colorOk, 6), "a verdict brings the coloured block back");
    // 20261028 ZJH P3-gi 评审 4：答不出合格与否（None，没有判定节点）同待机的安静样式——「--」、面板底，不是彩底
    pVerdict->setVerdict(VerdictBlock::Verdict::None, 6, 1000);
    // 20261028 ZJH 变异复核（r5 存活）：None 的彩底底色恰好也是面板色，只看底色分不出两种画法——再看左边 1 px 边框（彩底那条路不描边）
    const QImage imgNone = pVerdict->grab().toImage();   // 20261028 ZJH 答不出时的一张
    expect(pVerdict->bigText() == QStringLiteral("--") && nearColor(fnPx(imgNone, 120, 8), t.colorPanel, 6) && nearColor(fnPx(imgNone, 0, 80), t.colorBorder, 24),
           "no verdict node: -- on the quiet panel background with the 1 px border",
           pVerdict->bigText() + QStringLiteral(" bg=") + fnPx(imgNone, 120, 8).name() + QStringLiteral(" edge=") + fnPx(imgNone, 0, 80).name());
    // ---- ③ 报警面板空状态 ----
    {
        AlarmCenter center;   // 20261028 ZJH 报警台账
        auto* pPanel = new AlarmPanel();   // 20261028 ZJH 故意不释放
        pPanel->setCenter(&center);
        pPanel->resize(600, 300);
        pPanel->show();
        pump(350);
        auto* pEmpty = pPanel->findChild<EmptyState*>(QStringLiteral("alarmEmpty"));
        auto* pTable = pPanel->findChild<QTableWidget*>();
        expect(pEmpty && pEmpty->isVisible() && pEmpty->title() == QStringLiteral("没有报警") && pTable && !pTable->isVisible(),
               "no alarms: the empty state shows instead of the table");
        center.raise(AlarmLevel::Warn, QStringLiteral("S1"), QStringLiteral("a"));
        pump(350);
        expect(pEmpty && !pEmpty->isVisible() && pTable && pTable->isVisible() && pTable->rowCount() == 1, "an alarm brings the table back");
        pPanel->setCenter(nullptr);   // 20261028 ZJH 台账出作用域前摘掉（面板不再订阅）
        pPanel->hide();
    }
    // ---- ④ 工具面板「还没试跑」----
    {
        auto* pWs = new ToolWorkspace();   // 20261028 ZJH 单独一块（故意不释放）
        pWs->resize(900, 600);
        pWs->show();
        pump(50);
        expect(pWs->emptyState()->isVisible() && !pWs->runEmptyState()->isVisible(), "no tool: 还没选工具 shows, 还没试跑 does not");
        WsModel m;
        m.bValid = true;
        m.strNode = QStringLiteral("t1");
        m.strType = QStringLiteral("Threshold");
        pWs->setModel(m, qv::Flow{}, nullptr);
        pump(50);
        expect(!pWs->emptyState()->isVisible(), "a tool selected: 还没选工具 hides");
        expect(pWs->runEmptyState()->isVisible() && pWs->runEmptyState()->title() == QStringLiteral("还没试跑"), "a tool not run yet: 还没试跑 shows");
        expect(pWs->regionHeader()->title().startsWith(QStringLiteral("工具面板")) && pWs->regionHeader()->title().contains(QStringLiteral("t1")),
               "the tool panel header names the tool", pWs->regionHeader()->title());
        QSignalSpy spyRun(pWs, &ToolWorkspace::trialRunRequested);
        QPushButton* pRunBtn = pWs->runEmptyState()->actionButton();
        expect(pRunBtn && pRunBtn->isVisibleTo(pWs) && pRunBtn->text() == QStringLiteral("试跑一帧"), "the empty state offers 试跑一帧");
        if (pRunBtn) pRunBtn->click();
        expect(spyRun.count() == 1, "试跑一帧 asks the host for a trial run", QString::number(spyRun.count()));
        qv::NodeBrief brief;
        brief.strNode = QStringLiteral("t1");
        pWs->setLastRun(&brief);
        pump(20);
        expect(!pWs->runEmptyState()->isVisible(), "after a run the empty state hides");
        pWs->setLastRun(nullptr);
        pWs->setAssemblyMode(true);
        pump(20);
        expect(!pWs->runEmptyState()->isVisible(), "an assembly step never shows 还没试跑 (it runs in the production cycle)");
        // 20261028 ZJH P3-gi 评审 2：人停在宿主挂的别的页签上时取消选中工具——说明栏切回快速信息页（「还没选工具」住在那里）
        pWs->setAssemblyMode(false);
        auto* pSideTabs = pWs->findChild<QTabWidget*>(QStringLiteral("wsSideTabs"));   // 20261028 ZJH 说明栏
        pWs->addSidePage(new QLabel(QStringLiteral("other")), QStringLiteral("other"));   // 20261028 ZJH 宿主挂的一页（换父给说明栏）
        if (pSideTabs) pSideTabs->setCurrentIndex(1);                                     // 20261028 ZJH 人翻到那一页
        pWs->setModel(WsModel{}, qv::Flow{}, nullptr);                                    // 20261028 ZJH 取消选中
        pump(20);
        expect(pSideTabs && pSideTabs->currentIndex() == 0 && pWs->emptyState()->isVisible(), "deselecting the tool brings the side bar back to 快速信息 with 还没选工具",
               pSideTabs ? QString::number(pSideTabs->currentIndex()) : QString());
        pWs->hide();
    }
    // ---- 20261028 ZJH P3-gi 评审 4：上下限总表、流程清单的空状态双向换 ----
    {
        auto* pSheet = new LimitSheetPanel();   // 20261028 ZJH 故意不释放
        pSheet->resize(600, 300);
        pSheet->show();
        pump(20);
        auto* pSheetEmpty = pSheet->findChild<EmptyState*>();   // 20261028 ZJH 面板里唯一一块空状态
        auto* pSheetTable = pSheet->findChild<QTableWidget*>();
        expect(pSheetEmpty && pSheetEmpty->isVisible() && pSheetTable && !pSheetTable->isVisible(), "limit sheet: empty state before any rows (no bare empty table)");
        LimitSheetRow row;   // 20261028 ZJH 一行判定项（值用缺省）
        row.strNode = QStringLiteral("n1");
        row.strItem = QStringLiteral("d");
        pSheet->setRows(QStringLiteral("S1"), {row}, QString());
        pump(20);
        expect(pSheetEmpty && !pSheetEmpty->isVisible() && pSheetTable && pSheetTable->isVisible(), "limit sheet: rows bring the table back");
        pSheet->setRows(QStringLiteral("S1"), {}, QString());
        pump(20);
        expect(pSheetEmpty && pSheetEmpty->isVisible() && pSheetTable && !pSheetTable->isVisible(), "limit sheet: no rows again shows the empty state");
        pSheet->hide();
        auto* pFlowList = new FlowListView();   // 20261028 ZJH 故意不释放
        pFlowList->resize(400, 300);
        pFlowList->show();
        pump(20);
        auto* pListEmpty = pFlowList->findChild<EmptyState*>();
        auto* pListTable = pFlowList->findChild<QTableWidget*>();
        expect(pListEmpty && pListEmpty->isVisible() && pListTable && !pListTable->isVisible(), "flow list: empty flow shows the empty state");
        FlowListRow flRow;   // 20261028 ZJH 一个节点
        flRow.nIndex = 1;
        flRow.strName = QStringLiteral("t1");
        pFlowList->setRows({flRow});
        pump(20);
        expect(pListEmpty && !pListEmpty->isVisible() && pListTable && pListTable->isVisible(), "flow list: a node brings the table back");
        pFlowList->hide();
    }
    // ---- ⑤ 调机态 ----
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    SetupStationList* pList = pWin->setupStationList();
    QWidget* pFlow = pRig->pEditor->toolFlowWidget();
    QWidget* pWsW = pRig->pEditor->workspaceWidget();
    expect(pList && pFlow && pWsW && pList->isVisible() && pFlow->isVisible() && pWsW->isVisible(), "setup mode: station list, tool flow and tool panel on screen");
    if (!pList || !pFlow || !pWsW) return g_nFails;
    const int nGapV = pFlow->geometry().top() - (pList->geometry().bottom() + 1);    // 20261028 ZJH 工位列表与工具流程之间的竖缝
    const int nGapH = pWsW->geometry().left() - (pFlow->geometry().right() + 1);     // 20261028 ZJH 工具流程与工具面板之间的横缝
    expect(nGapV == t.nRegionGapPx && nGapH == t.nRegionGapPx, "setup regions are 8 px apart",
           QStringLiteral("v=%1 h=%2 list=%3 flow=%4 ws=%5").arg(nGapV).arg(nGapH).arg(rectText(pList->geometry()), rectText(pFlow->geometry()), rectText(pWsW->geometry())));
    RegionHeader* pListHead = pList->regionHeader();
    expect(pListHead && pListHead->isVisible() && pListHead->title().startsWith(QStringLiteral("工位")) && pListHead->height() == t.nRegionHeaderPx,
           "the station list has a 28 px 工位 header", pListHead ? pListHead->title() : QString());
    expect(pList->addButton()->parentWidget() == pListHead, "加工位 sits in the station list header");
    auto* pBox = qobject_cast<ToolBox*>(pRig->pEditor->toolBoxWidget());
    expect(pBox && pBox->isVisible() && pBox->regionHeader() && pBox->regionHeader()->isVisible() && pBox->regionHeader()->title() == QStringLiteral("工具库"),
           "the tool library has a 工具库 header");
    ToolWorkspace* pWsSetup = pRig->pEditor->toolWorkspace();
    expect(pWsSetup && pWsSetup->regionHeader()->isVisible() && pWsSetup->regionHeader()->title() == QStringLiteral("工具面板"),
           "the tool panel has a 工具面板 header", pWsSetup ? pWsSetup->regionHeader()->title() : QString());
    // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏」，原型 rightTab 缺省 last）：说明栏整个搬进整页右栏，进调机态先停在「最近一次」
    //（空流程只有工位判定那一行「还没跑」）
    // 20261104 ZJH P2a（P1 评审第 1 条）：「还没选工具」搬进整页右栏上块——不用翻页就看得见（原来要先翻到快速信息页才露，是放松）；快速信息页不再重复它
    SetupSideColumn* pSideCol = pWin->setupSideColumn();   // 20261103 ZJH 整页右栏
    QTabWidget* pSideTabs = pWsSetup ? pWsSetup->sideTabs() : nullptr;   // 20261103 ZJH 说明栏
    expect(pSideCol && pSideTabs && pSideCol->isVisible() && pSideCol->lowerBlock()->isAncestorOf(pSideTabs) && pSideTabs->currentWidget() == pSideCol->recentList()
               && pSideCol->recentList()->rowCount() == 1 && pSideCol->recentList()->row(0).strResult == QStringLiteral("还没跑"),
           "setup mode with an empty flow: the side column opens on recent runs (only the station row, not run yet)");
    SideParamPanel* pSidePanel = pSideCol ? pSideCol->paramPanel() : nullptr;   // 20261104 ZJH 右栏上块的参数面板
    expect(pSidePanel && pSideCol->paramBlock()->isVisible() && pSidePanel->emptyState()->isVisible() && pSidePanel->emptyState()->title() == QStringLiteral("还没选工具")
               && pSideTabs && pSideTabs->currentWidget() == pSideCol->recentList(),
           "setup mode with an empty flow: the side column's upper block shows 还没选工具 without turning pages");
    expect(pWsSetup && !pWsSetup->emptyState()->isVisibleTo(pSideTabs), "the 快速信息 page does not repeat 还没选工具");
    // 20261028 ZJH P3-gi 变异补强（g11 存活）：工具面板「试跑一帧」的请求真接到编辑器的试跑（同工具条按钮那个槽）——
    // 流程是空的，编辑器的试跑闸门在工具条提示区写「画布上没有节点，无可试跑」；没接上提示区不会是这句
    EditorToolBar* pEdBar = pRig->pEditor->findChild<EditorToolBar*>();     // 20261028 ZJH 编辑器自己的工具条
    if (!pEdBar) pEdBar = pWin->findChild<EditorToolBar*>();                 // 20261028 ZJH 调机态可能被挪进运行画面：那边再找
    if (pWsSetup) emit pWsSetup->trialRunRequested();            // 20261028 ZJH 等同点了空状态上的主按钮（按钮发的就是这个信号，上面 ④ 已核）
    pump(20);
    expect(pEdBar && pEdBar->hintText() == QStringLiteral("画布上没有节点，无可试跑"), "the workspace trial-run request reaches the editor's trial run",
           pEdBar ? QStringLiteral("hint=[%1]").arg(pEdBar->hintText()) : QStringLiteral("no EditorToolBar found"));
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    return g_nFails;
}

// 20261024 ZJH P2-a3 场景 stlist（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a3）：调机态左栏工位列表——
// 列顶层工位、点行切工位、没接钩子不露加 / 删；「＋ 加工位」（检测 / 对位）进方案、重铺、选到新工位；产线闸拒写红字不改；
// 删工位要确认（取消不删）、被拒弹框说清；操作员被权限闸挡；生产态不摆
int scenarioStationList(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261024 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261024 ZJH 调机态
    pump(300);
    SetupStationList* pList = pWin->setupStationList();
    expect(pList && pList->isVisible(), "setup mode: the station list is on screen");
    if (!pList) return g_nFails;
    QListWidget* pRows = pList->listWidget();
    expect(pRows->count() == 2 && pList->titleLabel()->text().contains(QStringLiteral("2 个")), "two stations listed", pList->titleLabel()->text());
    expect(pList->addButton()->isHidden() && pList->removeButton()->isHidden(), "no hooks: no add / remove buttons");
    expect(!pList->addStationAction()->isVisible(), "no hooks: the add menu has no add-inspection item");   // 20261103 ZJH S1b：「加工位 ▾」菜单里那一项也不露
    // 20261024 ZJH 点行切工位（模拟用户点击：选中 + itemClicked）
    auto clickRow = [pRows](const QString& strName) {
        for (int i = 0; i < pRows->count(); ++i) {
            QListWidgetItem* pItem = pRows->item(i);
            if (pItem->data(Qt::UserRole).toString() != strName) continue;
            pRows->setCurrentItem(pItem);
            emit pRows->itemClicked(pItem);
            return true;
        }
        return false;
    };
    expect(clickRow(QStringLiteral("S2")), "row S2 found");
    pump(100);
    expect(pWin->currentStation() == QStringLiteral("S2"), "clicking a row switches to that station", pWin->currentStation());
    // 20261024 ZJH 接上钩子（真组合根那一跳：StationEdit；重装不真跑，重铺走窗口自己的 reloadStations）
    auto pbGateOk = std::make_shared<bool>(true);   // 20261024 ZJH 产线闸放不放行
    auto fnHooks = [pWin, pbGateOk](const QString& strHint, const QString& strKeep) {
        quartz::app::StationEditHooks h;
        h.fnLineGate = [pbGateOk](QString* pWhy) {
            if (!*pbGateOk && pWhy) *pWhy = QStringLiteral("产线由 PLC 控制");
            return *pbGateOk;
        };
        h.fnReassemble = [](QString*) { return true; };
        h.fnAfter = [pWin, strHint, strKeep] { pWin->reloadStations(strHint, strKeep); };
        return h;
    };
    RunWindow::StationEditUiHooks stHooks;
    qv::Solution* pSol = &pRig->sol;
    stHooks.fnAdd = [pSol, fnHooks](const NewStationRow& row, QString* pErr) {
        return quartz::app::addStationRow(pSol, row, nullptr, fnHooks(QStringLiteral("加了"), row.strName.trimmed()), pErr);
    };
    stHooks.fnRemove = [pSol, fnHooks](const QString& strStation, QString* pErr) {
        return quartz::app::removeStationFromLine(pSol, strStation, nullptr, quartz::app::SiblingRecipes{}, fnHooks(QStringLiteral("删了"), QString()), pErr);
    };
    pWin->setStationEditHooks(RunWindow::StationEditUiHooks{});   // 20261024 ZJH 变异 A24：给了空钩子也不露
    pump(50);
    expect(pList->addButton()->isHidden() && pList->removeButton()->isHidden(), "empty hooks: still no add / remove buttons");
    pWin->setStationEditHooks(stHooks);
    pump(50);
    expect(pList->addButton()->isVisible() && pList->removeButton()->isVisible(), "hooks wired: add / remove shown");
    // 20261103 ZJH S1b：「加工位 ▾」菜单里「加检测工位…」露着（这个台架没接向导页：「新建装配工位」不露）
    expect(pList->addStationAction()->isVisible() && !pList->newAssemblyAction()->isVisible(), "hooks wired: the add menu offers add inspection only");
    // 20261024 ZJH ① 加检测工位：缺省名避开已有的，改名「S3」，加成 → 进方案、列表 3 行、选到 S3
    auto pstrDefault = std::make_shared<QString>();   // 20261024 ZJH 框里的缺省名
    auto pstrCountNote = std::make_shared<QString>();   // 20261103 ZJH 台数 3 时列出全部相机那一行（藏着记「<hidden>」）
    auto pbNoteHiddenAt1 = std::make_shared<bool>(false);   // 20261103 ZJH 一台时那一行藏着
    onModalLater([pstrDefault, pstrCountNote, pbNoteHiddenAt1](QWidget* pModal) {
        auto* pDlg = qobject_cast<AddStationDialog*>(pModal);
        if (!pDlg) return false;
        *pstrDefault = pDlg->nameEdit()->text();
        *pbNoteHiddenAt1 = pDlg->cameraCountSpin()->value() == 1 && pDlg->inspectionCamerasLabel()->isHidden();   // 20261103 ZJH 缺省一台：不列
        pDlg->nameEdit()->setText(QStringLiteral("S3"));
        pDlg->cameraCombo()->setCurrentText(QStringLiteral("CamS3a、CamS3b"));   // 20261026 ZJH P2-c4：一格两台
        pDlg->cameraCountSpin()->setValue(3);   // 20261103 ZJH 用户 11-03 单工位多相机：台数 3（补一台）
        *pstrCountNote = pDlg->inspectionCamerasLabel()->isVisible() ? pDlg->inspectionCamerasLabel()->text() : QStringLiteral("<hidden>");
        pDlg->createButton()->click();
        return true;
    }, "add inspection: the dialog showed up");
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(300);
    expect(*pstrDefault == QStringLiteral("工位1"), "the default name dodges existing stations", *pstrDefault);
    expect(pSol->station(QStringLiteral("S3")) != nullptr, "S3 is in the solution");
    // 20261026 ZJH P2-c4：格里写的两台在前；20261103 ZJH 台数 3：再补一台（目录里空着的或新名字）
    const QStringList lstS3Cams = pSol->station(QStringLiteral("S3")) ? pSol->station(QStringLiteral("S3"))->lstCameras : QStringList();
    expect(lstS3Cams.size() == 3 && lstS3Cams.mid(0, 2) == (QStringList{QStringLiteral("CamS3a"), QStringLiteral("CamS3b")}), "S3 has both typed cameras plus one by count",
           lstS3Cams.join(QLatin1Char(',')));
    expect(*pbNoteHiddenAt1, "one camera: the all-cameras line is hidden");
    expect(pstrCountNote->contains(QStringLiteral("共 3 台")) && pstrCountNote->contains(QStringLiteral("CamS3b")), "count 3: the line lists all three", *pstrCountNote);
    expect(pList->listWidget()->count() == 3 && pList->currentStation() == QStringLiteral("S3"), "three rows, S3 selected", pList->currentStation());
    expect(pWin->currentStation() == QStringLiteral("S3"), "the editor follows to S3", pWin->currentStation());
    // 20261024 ZJH ② 加对位工位：2 个拍照位置 → 装配工位进方案、行说明写「对位 · 2 个位置」、位置工位不进列表
    // 20261103 ZJH P5（原型 stationDialog）：对位才露「工艺模板」「运控平台」两格；选贴装 + UVW → 建出来的定义就是它们
    auto pbTplRows = std::make_shared<bool>(false);   // 20261103 ZJH 两格只在对位时露
    onModalLater([pbTplRows](QWidget* pModal) {
        auto* pDlg = qobject_cast<AddStationDialog*>(pModal);
        if (!pDlg) return false;
        const bool bHiddenForInspection = pDlg->templateCombo()->isHidden() && pDlg->platformCombo()->isHidden();   // 20261103 ZJH 检测时藏着
        pDlg->kindCombo()->setCurrentIndex(1);
        *pbTplRows = bHiddenForInspection && pDlg->templateCombo()->isVisible() && pDlg->platformCombo()->isVisible();   // 20261103 ZJH 对位时露
        pDlg->marksSpin()->setValue(1);   // 20261107 ZJH S1：对治具 1 个 Mark（= 原来 2 个拍照位置：目标1 + 对象1）
        pDlg->templateCombo()->setCurrentIndex(pDlg->templateCombo()->findData(QStringLiteral("place")));   // 20261103 ZJH 贴装
        pDlg->platformCombo()->setCurrentIndex(pDlg->platformCombo()->findData(QStringLiteral("uvw")));     // 20261103 ZJH UVW 模组
        pDlg->createButton()->click();
        return true;
    }, "add alignment: the dialog showed up");
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(400);
    const qv::StationDef* pAsm = pSol->station(QStringLiteral("对位1"));
    expect(pAsm && qv::isAssemblyStation(*pAsm), "the alignment station is in the solution");
    expect(*pbTplRows, "template and platform rows only for an alignment station");
    {
        quartz::assembly::AssemblyDef dTpl;   // 20261103 ZJH 建出来的定义
        QString strTplErr;
        expect(pAsm && quartz::assembly::assemblyDefOf(*pAsm, &dTpl, &strTplErr) && dTpl.strTemplate == quartz::assembly::kAsmTemplatePlace
                   && dTpl.stage.eKind == quartz::align::StageKind::Uvw,
               "the dialog's template (place) and platform (UVW) made it into the station", dTpl.strTemplate + QStringLiteral(" / ") + strTplErr);
    }
    QString strAsmRow;   // 20261024 ZJH 对位那一行的字
    for (int i = 0; i < pRows->count(); ++i) {
        if (pRows->item(i)->data(Qt::UserRole).toString() == QStringLiteral("对位1")) strAsmRow = pRows->item(i)->text();
    }
    expect(pRows->count() == 4 && strAsmRow.contains(QStringLiteral("对位 · 2 个位置")), "four top-level rows; the alignment row says 2 positions", strAsmRow);
    // 20261024 ZJH ③ 产线闸拒：框里红字、框不关、方案不变
    *pbGateOk = false;
    const int nBefore = static_cast<int>(pSol->stations.size());   // 20261024 ZJH 改前工位数
    auto pstrGateErr = std::make_shared<QString>();
    onModalLater([pstrGateErr](QWidget* pModal) {
        auto* pDlg = qobject_cast<AddStationDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("S4"));
        pDlg->createButton()->click();
        *pstrGateErr = pDlg->isVisible() ? pDlg->errorLabel()->text() : QStringLiteral("<closed>");
        pDlg->cancelButton()->click();
        return true;
    }, "gate refusal: the dialog showed up");
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(200);
    expect(pstrGateErr->contains(QStringLiteral("PLC")), "PLC in control: red text in the dialog", *pstrGateErr);
    expect(static_cast<int>(pSol->stations.size()) == nBefore && pSol->station(QStringLiteral("S4")) == nullptr, "PLC in control: nothing added");
    // 20261024 ZJH ④ 删工位被产线闸拒：先确认、再弹框说清，S1 还在
    auto pstrRefused = std::make_shared<QString>();   // 20261024 ZJH 拒绝框的字
    expect(clickRow(QStringLiteral("S1")), "row S1 found");
    pump(100);
    answerModalLater(QStringLiteral("删除"));   // 20261024 ZJH 确认框点「删除」
    onModalLater([pstrRefused](QWidget* pModal) {   // 20261024 ZJH 之后的拒绝框
        auto* pBox = qobject_cast<QMessageBox*>(pModal);
        if (!pBox || pBox->windowTitle() != QStringLiteral("删除工位") || pBox->buttons().size() != 1) return false;   // 20261024 ZJH 确认框有两颗按钮：不是它
        *pstrRefused = pBox->text();
        pBox->done(QMessageBox::Ok);
        return true;
    }, "remove refusal: the warning showed up");
    pList->removeButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S1")) != nullptr && pstrRefused->contains(QStringLiteral("PLC")), "PLC in control: S1 kept and the refusal is shown", *pstrRefused);
    *pbGateOk = true;
    // 20261024 ZJH ⑤ 删工位点「取消」：不删
    expect(clickRow(QStringLiteral("S3")), "row S3 found");
    pump(100);
    answerModalLater(QStringLiteral("取消"));
    pList->removeButton()->click();
    pump(300);
    expect(pSol->station(QStringLiteral("S3")) != nullptr, "cancel the confirm: S3 kept");
    // 20261024 ZJH ⑥ 删工位确认：没了、列表少一行
    answerModalLater(QStringLiteral("删除"));
    pList->removeButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S3")) == nullptr && pRows->count() == 3, "confirmed: S3 removed, three rows left", QString::number(pRows->count()));
    // 20261024 ZJH ⑦ 删对位工位：连位置工位一起没了
    expect(clickRow(QStringLiteral("对位1")), "row 对位1 found");
    pump(200);
    answerModalLater(QStringLiteral("删除"));
    pList->removeButton()->click();
    pump(400);
    bool bOwnedLeft = false;   // 20261024 ZJH 还有归它的位置工位吗
    for (const qv::StationDef& st : pSol->stations) {
        if (qv::assemblyOwnerOf(st) == QStringLiteral("对位1")) bOwnedLeft = true;
    }
    expect(pSol->station(QStringLiteral("对位1")) == nullptr && !bOwnedLeft && pRows->count() == 2, "the alignment station goes with its position stations");
    // 20261024 ZJH ⑧ 操作员：没有「改流程」、没注入提权 → 不开框
    PermGuard::instance().logout();
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(150);
    expect(QApplication::activeModalWidget() == nullptr && pRows->count() == 2, "an operator is stopped by the permission gate");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261024 ZJH 登出时运行窗口把调机态切回了生产态（操作员不能留在调机态）：重新进
    pump(300);
    // 20261024 ZJH ⑧b 评审 A-3：框开着时登出——「加工位」写红字、不加
    auto pstrLost = std::make_shared<QString>();   // 20261024 ZJH 那时的红字
    onModalLater([pstrLost](QWidget* pModal) {
        auto* pDlg = qobject_cast<AddStationDialog*>(pModal);
        if (!pDlg) return false;
        PermGuard::instance().logout();   // 20261024 ZJH 框开着时闲置登出
        pDlg->nameEdit()->setText(QStringLiteral("S9"));
        pDlg->createButton()->click();
        *pstrLost = pDlg->isVisible() ? pDlg->errorLabel()->text() : QStringLiteral("<closed>");
        pDlg->cancelButton()->click();
        return true;
    }, "logout while open: the dialog showed up");
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(200);
    expect(pstrLost->contains(QStringLiteral("权限")) && pSol->station(QStringLiteral("S9")) == nullptr, "logged out while open: red text, nothing added", *pstrLost);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261024 ZJH 同上：重新进调机态
    pump(300);
    // 20261024 ZJH ⑧b' 变异 A23：确认框开着时登出——点「删除」也不删，弹框说清
    expect(clickRow(QStringLiteral("S1")), "row S1 found again");
    pump(100);
    auto pstrNoPerm = std::make_shared<QString>();   // 20261024 ZJH 之后那个提示框的字
    onModalLater([](QWidget* pModal) {               // 20261024 ZJH 确认框：先登出再点「删除」
        auto* pBox = qobject_cast<QMessageBox*>(pModal);
        if (!pBox || pBox->buttons().size() != 2) return false;   // 20261024 ZJH 确认框两颗按钮
        PermGuard::instance().logout();
        for (QAbstractButton* pBtn : pBox->buttons()) {
            if (pBtn->text() == QStringLiteral("删除")) { pBtn->click(); break; }
        }
        return true;
    }, "logout during confirm: the confirm box showed up");
    onModalLater([pstrNoPerm](QWidget* pModal) {      // 20261024 ZJH 之后的提示框
        auto* pBox = qobject_cast<QMessageBox*>(pModal);
        if (!pBox || pBox->buttons().size() != 1) return false;
        *pstrNoPerm = pBox->text();
        pBox->done(QMessageBox::Ok);
        return true;
    }, "logout during confirm: the warning showed up");
    pList->removeButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S1")) != nullptr && pstrNoPerm->contains(QStringLiteral("权限")), "logged out during confirm: S1 kept, the warning says why", *pstrNoPerm);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261024 ZJH 登出把调机态切回了生产态：重新进
    pump(300);
    // 20261024 ZJH ⑧c 评审次要：删到一个都不剩——列表空、标题 0 个、删除灰（重铺时没人发切工位信号也要跟上）
    for (const QString& strLeft : {QStringLiteral("S1"), QStringLiteral("S2")}) {
        expect(clickRow(strLeft), "row found for the last removals");
        pump(100);
        answerModalLater(QStringLiteral("删除"));
        pList->removeButton()->click();
        pump(400);
    }
    expect(pRows->count() == 0 && pList->titleLabel()->text().contains(QStringLiteral("0 个")) && !pList->removeButton()->isEnabled(),
           "removed to empty: the list, count and delete button follow", pList->titleLabel()->text());
    // 20261024 ZJH ⑨ 生产态：不摆
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    expect(!pList->isVisible(), "run mode: the station list is off screen");
    return g_nFails;
}

// 20261024 ZJH P2-a5 场景 strename（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-13）：调机态左栏「改名…」/ 双击——
// 没接钩子不露；改成了进方案、列表与编辑器跟到新名；撞名红字、框不关；产线闸拒红字；名字没变「改名」灰着
int scenarioStationRename(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261024 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    SetupStationList* pList = pWin->setupStationList();
    expect(pList && pList->isVisible(), "setup mode: the station list is on screen");
    if (!pList) return g_nFails;
    QListWidget* pRows = pList->listWidget();
    expect(pList->renameButton()->isHidden(), "no hooks: no rename button");
    auto pbGateOk = std::make_shared<bool>(true);   // 20261024 ZJH 产线闸放不放行
    qv::Solution* pSol = &pRig->sol;
    RunWindow::StationEditUiHooks stHooks;
    stHooks.fnRename = [pWin, pSol, pbGateOk, strRoot](const QString& strStation, const QString& strNew, QString* pErr) {
        quartz::app::StationEditHooks h;
        h.fnLineGate = [pbGateOk](QString* pWhy) {
            if (!*pbGateOk && pWhy) *pWhy = QStringLiteral("产线由 PLC 控制");
            return *pbGateOk;
        };
        h.fnReassemble = [](QString*) { return true; };
        const QString strTo = strNew.trimmed();
        h.fnAfter = [pWin, strTo] { pWin->reloadStations(QStringLiteral("改了名"), strTo); };
        quartz::app::StationRenameDisk disk;   // 20261024 ZJH 盘上只有临时根（没有配方、布局、资产）
        disk.strRecipeDir = strRoot;
        disk.strFlowDir = strRoot + QStringLiteral("/flows");
        return quartz::app::renameStationOnLine(pSol, strStation, strNew, nullptr, disk, h, pErr);
    };
    pWin->setStationEditHooks(RunWindow::StationEditUiHooks{});   // 20261024 ZJH 给了空钩子也不露
    pump(50);
    expect(pList->renameButton()->isHidden(), "empty hooks: still no rename button");
    pWin->setStationEditHooks(stHooks);
    pump(50);
    expect(pList->renameButton()->isVisible(), "hooks wired: rename shown");
    auto clickRow = [pRows](const QString& strName) {   // 20261024 ZJH 模拟用户点一行（选中 + itemClicked）
        for (int i = 0; i < pRows->count(); ++i) {
            QListWidgetItem* pItem = pRows->item(i);
            if (pItem->data(Qt::UserRole).toString() != strName) continue;
            pRows->setCurrentItem(pItem);
            emit pRows->itemClicked(pItem);
            return pItem;
        }
        return static_cast<QListWidgetItem*>(nullptr);
    };
    // 20261024 ZJH ① 「改名…」：框里填好当前名、名字没变「改名」灰着；改成 S2B → 进方案、列表与编辑器跟到 S2B
    expect(clickRow(QStringLiteral("S2")) != nullptr, "row S2 found");
    pump(100);
    auto pbGreyWhenSame = std::make_shared<bool>(false);   // 20261024 ZJH 名字没变时灰着
    auto pstrPrefilled = std::make_shared<QString>();      // 20261024 ZJH 框里填好的名字
    onModalLater([pbGreyWhenSame, pstrPrefilled](QWidget* pModal) {
        auto* pDlg = qobject_cast<RenameStationDialog*>(pModal);
        if (!pDlg) return false;
        *pstrPrefilled = pDlg->nameEdit()->text();
        *pbGreyWhenSame = !pDlg->renameButton()->isEnabled();
        pDlg->nameEdit()->setText(QStringLiteral(" S2B "));
        pDlg->renameButton()->click();
        return true;
    }, "rename: the dialog showed up");
    pList->renameButton()->click();
    pump(400);
    expect(*pstrPrefilled == QStringLiteral("S2") && *pbGreyWhenSame, "prefilled with the current name; rename is grey while unchanged", *pstrPrefilled);
    expect(pSol->station(QStringLiteral("S2B")) != nullptr && pSol->station(QStringLiteral("S2")) == nullptr, "S2 is now S2B in the solution");
    expect(pList->currentStation() == QStringLiteral("S2B"), "the list selects S2B", pList->currentStation());
    expect(pWin->currentStation() == QStringLiteral("S2B"), "the editor follows to S2B", pWin->currentStation());
    // 20261024 ZJH ② 双击 S1：改成 s2b（不分大小写撞名）→ 红字、框不关；取消 → S1 还在
    auto itemOf = [pRows](const QString& strName) -> QListWidgetItem* {   // 20261024 ZJH 按名字现找（点行切工位会重灌列表，先前的行指针失效）
        for (int i = 0; i < pRows->count(); ++i) {
            if (pRows->item(i)->data(Qt::UserRole).toString() == strName) return pRows->item(i);
        }
        return nullptr;
    };
    expect(clickRow(QStringLiteral("S1")) != nullptr, "row S1 found");
    pump(100);
    QListWidgetItem* pS1 = itemOf(QStringLiteral("S1"));
    auto pstrClash = std::make_shared<QString>();
    onModalLater([pstrClash](QWidget* pModal) {
        auto* pDlg = qobject_cast<RenameStationDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("s2b"));
        pDlg->renameButton()->click();
        *pstrClash = pDlg->isVisible() ? pDlg->errorLabel()->text() : QStringLiteral("<closed>");
        pDlg->cancelButton()->click();
        return true;
    }, "double-click: the dialog showed up");
    if (pS1) emit pRows->itemDoubleClicked(pS1);
    pump(300);
    expect(pstrClash->contains(QStringLiteral("S2B")), "a clash ignoring case: red text naming the other station, dialog stays", *pstrClash);
    expect(pSol->station(QStringLiteral("S1")) != nullptr, "cancelled: S1 kept");
    // 20261024 ZJH ③ 产线闸拒：红字、方案不变
    *pbGateOk = false;
    auto pstrGate = std::make_shared<QString>();
    onModalLater([pstrGate](QWidget* pModal) {
        auto* pDlg = qobject_cast<RenameStationDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("首检"));
        pDlg->renameButton()->click();
        *pstrGate = pDlg->isVisible() ? pDlg->errorLabel()->text() : QStringLiteral("<closed>");
        pDlg->cancelButton()->click();
        return true;
    }, "gate refusal: the dialog showed up");
    pList->renameButton()->click();
    pump(300);
    expect(pstrGate->contains(QStringLiteral("PLC")) && pSol->station(QStringLiteral("首检")) == nullptr, "PLC in control: red text, not renamed", *pstrGate);
    *pbGateOk = true;
    // 20261024 ZJH ③b 框开着时登出：「改名」写红字、不改
    auto pstrLost = std::make_shared<QString>();
    onModalLater([pstrLost](QWidget* pModal) {
        auto* pDlg = qobject_cast<RenameStationDialog*>(pModal);
        if (!pDlg) return false;
        PermGuard::instance().logout();   // 20261024 ZJH 框开着时闲置登出
        pDlg->nameEdit()->setText(QStringLiteral("首检"));
        pDlg->renameButton()->click();
        *pstrLost = pDlg->isVisible() ? pDlg->errorLabel()->text() : QStringLiteral("<closed>");
        pDlg->cancelButton()->click();
        return true;
    }, "logout while open: the dialog showed up");
    pList->renameButton()->click();
    pump(300);
    expect(pstrLost->contains(QStringLiteral("权限")) && pSol->station(QStringLiteral("首检")) == nullptr, "logged out while open: red text, not renamed", *pstrLost);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261024 ZJH 登出把调机态切回了生产态：重新进
    pump(300);
    // 20261024 ZJH ④ 生产态：不开框
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    if (QListWidgetItem* pAny = itemOf(QStringLiteral("S1"))) emit pRows->itemDoubleClicked(pAny);
    pump(150);
    expect(QApplication::activeModalWidget() == nullptr, "run mode: no rename dialog");
    return g_nFails;
}

// 20261025 ZJH P2-b1 场景 undo（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md P2b-2 / P2b-4 / P2b-5 / P2b-7）
int scenarioUndo(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261025 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    FlowEditController* pEd = pRig->pEditor.get();
    TopBar* pTop = pWin->findChild<TopBar*>();
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pTop && pFooter, "top bar and footer found");
    if (!pTop || !pFooter) return g_nFails;
    expect(pTop->undoButton()->isHidden() && pTop->redoButton()->isHidden(), "no session: no undo / redo buttons");
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放（同组合根：活得比编辑器久）
    pEd->setUndoSession(pSession);
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin, pEd](QString* pWhy) { return pWin->undoGate(pWhy) && pEd->undoAllowed(pWhy); });   // 20261025 ZJH 同组合根（产线闸没有产线：不接）
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    expect(pTop->undoButton()->isVisible() && pTop->redoButton()->isVisible(), "setup mode with a session: both buttons shown");
    expect(!pTop->undoButton()->isEnabled() && pTop->undoButton()->toolTip().contains(QStringLiteral("没有可撤销")), "nothing to undo: grey with the reason", pTop->undoButton()->toolTip());
    auto snap = [pSession] { return pSession->currentSnapshot(); };
    auto nodesOf = [pRig](const QString& strSt) {   // 20261025 ZJH 方案里这个工位几个节点
        const qv::StationDef* pDef = pRig->sol.station(strSt);
        return pDef ? static_cast<int>(pDef->flow.nodes.size()) : -1;
    };
    auto pressKey = [pWin](int nKey, Qt::KeyboardModifiers mods) {   // 20261025 ZJH 在此刻有焦点的部件上按（快捷键走窗口的快捷键表）
        QWidget* pFocus = QApplication::focusWidget();
        QTest::keyClick(pFocus ? pFocus : pWin, static_cast<Qt::Key>(nKey), mods);
        pump(300);
    };
    // 20261025 ZJH ① 工位 S1 加一个工具，换到 S2 再加一个——换工位不清栈
    pEd->openStation(QStringLiteral("S1"));
    pump(200);
    const QByteArray ba0 = snap();
    QString strWhy;
    expect(!pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy).isEmpty(), "S1: tool inserted", strWhy);
    pump(300);
    expect(nodesOf(QStringLiteral("S1")) == 1, "S1: the tool reached the solution", QString::number(nodesOf(QStringLiteral("S1"))));
    const QByteArray ba1 = snap();
    const int nAfterS1 = pSession->stack()->index();
    pEd->openStation(QStringLiteral("S2"));
    pump(300);
    expect(pEd->currentStation() == QStringLiteral("S2"), "editor on S2", pEd->currentStation());
    expect(pSession->stack()->index() == nAfterS1 && nAfterS1 > 0, "switching station keeps the stack", QString::number(pSession->stack()->index()));
    expect(!pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy).isEmpty(), "S2: tool inserted", strWhy);
    pump(300);
    expect(nodesOf(QStringLiteral("S2")) == 1, "S2: the tool reached the solution");
    const QByteArray ba2 = snap();
    expect(pTop->undoButton()->isEnabled() && !pTop->undoButton()->toolTip().contains(QStringLiteral("没有可撤销")), "something to undo: enabled, hover names the step", pTop->undoButton()->toolTip());
    // 20261025 ZJH ② 焦点在画布上按 Ctrl+Z：撤掉 S2 那一步（编辑器自己的快捷键已停，不撞键）
    if (QWidget* pFlow = pEd->toolFlowWidget()) pFlow->setFocus();   // 20261025 ZJH 焦点在工具流程里：编辑器自己的撤销快捷键挂在这儿，接了会话必须停掉，不然撞键
    pump(50);
    while (pSession->stack()->index() > nAfterS1) {   // 20261025 ZJH S2 那一步可能是几条命令（宏 + 别的）：撤到 S1 做完时
        const int nBefore = pSession->stack()->index();
        pressKey(Qt::Key_Z, Qt::ControlModifier);
        if (pSession->stack()->index() == nBefore) break;   // 20261025 ZJH 没撤动：别死循环
    }
    expect(pSession->stack()->index() == nAfterS1, "Ctrl+Z undid the S2 step", QString::number(pSession->stack()->index()));
    expect(snap() == ba1 && nodesOf(QStringLiteral("S2")) == 0, "solution back to after the S1 step", QString::number(nodesOf(QStringLiteral("S2"))));
    // 20261025 ZJH ③ 顶栏「↶」：下一步是 S1 上做的——编辑器先切回 S1 再撤
    while (pSession->stack()->index() > 0) {
        const int nBefore = pSession->stack()->index();
        pTop->undoButton()->click();
        pump(300);
        if (pSession->stack()->index() == nBefore) break;
    }
    expect(pEd->currentStation() == QStringLiteral("S1"), "undoing an S1 step switched the editor to S1", pEd->currentStation());
    expect(pWin->currentStation() == QStringLiteral("S1"), "the window's station list followed to S1", pWin->currentStation());
    expect(snap() == ba0 && nodesOf(QStringLiteral("S1")) == 0, "solution back to the start");
    expect(!pTop->undoButton()->isEnabled() && pTop->redoButton()->isEnabled(), "at the bottom: undo grey, redo enabled");
    expect(pFooter->hintText().contains(QStringLiteral("已撤销")), "the footer says what was undone", pFooter->hintText());
    // 20261025 ZJH ④ Ctrl+Y 重做 S1 那一步、Ctrl+Shift+Z 重做 S2 那一步（重做到 S2 的那一步时编辑器切到 S2）
    while (pSession->stack()->index() < nAfterS1) {
        const int nBefore = pSession->stack()->index();
        pressKey(Qt::Key_Y, Qt::ControlModifier);
        if (pSession->stack()->index() == nBefore) break;
    }
    expect(snap() == ba1, "Ctrl+Y redid the S1 step");
    while (pSession->canRedo()) {
        const int nBefore = pSession->stack()->index();
        pressKey(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        if (pSession->stack()->index() == nBefore) break;
    }
    expect(snap() == ba2, "Ctrl+Shift+Z redid the S2 step");
    expect(pEd->currentStation() == QStringLiteral("S2"), "redoing an S2 step switched the editor to S2", pEd->currentStation());
    expect(pWin->currentStation() == QStringLiteral("S2"), "the window's station list followed to S2", pWin->currentStation());
    // 20261025 ZJH ⑤ 已写进方案的改参事后登记：能撤、悬停写它；重铺不清栈
    // 20261025 ZJH 每次现找（撤掉「加了个新键」= 删键，按结构还原整份换方案：先前拿的工位指针会失效）
    auto s2Node = [pRig]() -> qv::FlowNode* {
        for (qv::StationDef& st : pRig->sol.stations) {
            if (st.strName == QStringLiteral("S2") && !st.flow.nodes.isEmpty()) return &st.flow.nodes[0];
        }
        return nullptr;
    };
    expect(s2Node() != nullptr, "S2 has its tool");
    if (!s2Node()) return g_nFails;
    s2Node()->params.set(QStringLiteral("undoProbe"), 7);   // 20261025 ZJH 判定总表 / 上下限框写了（不经编辑器）
    pWin->recordUndoStep(QStringLiteral("改探针"));
    pump(50);
    expect(pTop->undoButton()->toolTip().contains(QStringLiteral("改探针")), "hover names the recorded step", pTop->undoButton()->toolTip());
    const int nWithProbe = pSession->stack()->index();
    pWin->reloadStations(QStringLiteral("重铺"), QStringLiteral("S2"));
    pump(300);
    expect(pSession->stack()->index() == nWithProbe, "reloading the stations keeps the stack", QString::number(pSession->stack()->index()));
    pTop->undoButton()->click();
    pump(300);
    expect(snap() == ba2, "the recorded change undone byte for byte");
    expect(s2Node() && !s2Node()->params.contains(QStringLiteral("undoProbe")), "the key added by the step is gone again");
    // 20261025 ZJH ⑤b 编辑器右栏属性面板、上下限总表直写方案后发的信号：各登记成一步（属性面板同一个键连着改合成一步）
    PropertyPanel* pPanel = nullptr;   // 20261025 ZJH 编辑器那一份（在它交出来的右栏页签容器里）
    if (QWidget* pProps = pEd->propsWidget()) {
        const QList<PropertyPanel*> lstPanels = pProps->findChildren<PropertyPanel*>();
        if (!lstPanels.isEmpty()) pPanel = lstPanels.first();
    }
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();
    expect(pPanel && pSheet, "editor property panel and limit sheet found");
    if (pPanel && pSheet && s2Node()) {
        const int nStart = pSession->stack()->index();
        s2Node()->params.set(QStringLiteral("undoProbe"), 21);   // 20261025 ZJH 面板写了
        emit pPanel->paramCommitted(QStringLiteral("undoProbe"));
        pump(50);
        s2Node()->params.set(QStringLiteral("undoProbe"), 22);   // 20261025 ZJH 紧接着又改同一个键
        emit pPanel->paramCommitted(QStringLiteral("undoProbe"));
        pump(50);
        expect(pSession->stack()->index() == nStart + 1, "two quick property panel commits of one key are one step", QString::number(pSession->stack()->index() - nStart));
        const QString strNode = s2Node()->strName;
        s2Node()->params.set(QStringLiteral("undoProbe2"), 5);   // 20261025 ZJH 上下限总表写了
        emit pSheet->limitWritten(QStringLiteral("S2"), strNode, QStringLiteral("undoProbe2"), QString());
        pump(50);
        expect(pSession->stack()->index() == nStart + 2, "a limit sheet write is one more step", QString::number(pSession->stack()->index() - nStart));
        expect(pTop->undoButton()->toolTip().contains(QStringLiteral("undoProbe2")), "hover names the limit sheet step", pTop->undoButton()->toolTip());
        pTop->undoButton()->click();
        pump(300);
        pTop->undoButton()->click();
        pump(300);
        expect(snap() == ba2, "both recorded steps undone byte for byte");
    }
    // 20261025 ZJH ⑥ 栈外写入：下一次撤销拒、清栈、底栏说
    pTop->redoButton()->click();   // 20261025 ZJH 先重做回来（栈上有东西可撤）
    pump(300);
    if (s2Node()) s2Node()->params.set(QStringLiteral("undoProbe"), 8);   // 20261025 ZJH PLC 写的
    pTop->undoButton()->click();
    pump(300);
    expect(pSession->stack()->count() == 0, "an outside write cleared the stack", QString::number(pSession->stack()->count()));
    expect(pFooter->hintText().contains(QStringLiteral("撤销记录之外")), "the footer says why", pFooter->hintText());
    expect(nodesOf(QStringLiteral("S2")) == 1, "nothing was reverted");
    // 20261025 ZJH ⑦ 生产态：按钮不露、Ctrl+Z 不响应；回调机态前生产时被改过 → 清栈
    if (s2Node()) s2Node()->params.set(QStringLiteral("undoProbe"), 9);
    pWin->recordUndoStep(QStringLiteral("改探针 2"));
    pump(50);
    expect(pSession->stack()->count() == 1, "recorded again");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(300);
    expect(pTop->undoButton()->isHidden() && pTop->redoButton()->isHidden(), "run mode: no undo / redo buttons");
    pressKey(Qt::Key_Z, Qt::ControlModifier);
    expect(pSession->stack()->index() == 1, "run mode: Ctrl+Z does nothing", QString::number(pSession->stack()->index()));
    expect(!pFooter->hintText().contains(QStringLiteral("只在调机态")), "run mode: Ctrl+Z is not even caught (the shortcuts are off)", pFooter->hintText());
    pWin->undoRedo(true);   // 20261025 ZJH 程序化走到也被闸挡
    pump(100);
    expect(pSession->stack()->index() == 1, "run mode: the gate refuses too");
    if (s2Node()) s2Node()->params.set(QStringLiteral("undoProbe"), 10);   // 20261025 ZJH 生产时改的（开放参数控件 / 上下限框）
    pWin->recordUndoStep(QStringLiteral("生产态改探针"));
    pump(50);
    expect(pSession->stack()->count() == 1, "run mode: an edit is not recorded (it would swallow what the PLC wrote meanwhile)", QString::number(pSession->stack()->count()));
    pFooter->showHint(QStringLiteral("—"), 5000);   // 20261025 ZJH 先换掉底栏（上一句清栈的话可能还挂着）
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    expect(pSession->stack()->count() == 0, "entering setup after an outside write cleared the stack", QString::number(pSession->stack()->count()));
    expect(pFooter->hintText().contains(QStringLiteral("撤销记录之外")), "and the footer says why", pFooter->hintText());
    // 20261025 ZJH ⑧ 摘掉会话：编辑器回到自己的栈、快捷键回到编辑器（窗口那份关掉，不撞键）
    pWin->setUndoSession(nullptr);
    pEd->setUndoSession(nullptr);
    pump(100);
    expect(pTop->undoButton()->isHidden(), "session detached: buttons gone");
    pSession->stack()->push(new QUndoCommand(QStringLiteral("旧会话的一步")));   // 20261025 ZJH 摘下来的会话自己清栈：窗口不再替它说话
    pFooter->showHint(QStringLiteral("—"), 5000);
    pSession->clear(QStringLiteral("旧会话清栈"));
    pump(50);
    expect(!pFooter->hintText().contains(QStringLiteral("旧会话清栈")), "detached: the old session's signals no longer reach the window", pFooter->hintText());
    // 20261025 ZJH 编辑器自己的快捷键：摘下当场（没切态）就要能用——窗口那份必须当场关，两份同键会撞成谁都不响应；切一个来回之后同样
    auto fnOwnUndo = [&](const char* szWhat) {
        QString strW;
        expect(!pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strW).isEmpty(), "detached: tool inserted", strW);
        pump(300);
        const int nS2Nodes = nodesOf(QStringLiteral("S2"));
        if (QWidget* pFlow = pEd->toolFlowWidget()) pFlow->setFocus();   // 20261025 ZJH 检测工位上画布藏着：编辑器自己的快捷键挂在工具流程上
        pump(50);
        for (int i = 0; i < 6 && nodesOf(QStringLiteral("S2")) == nS2Nodes; ++i) pressKey(Qt::Key_Z, Qt::ControlModifier);   // 20261025 ZJH 宏可能分几条
        expect(nodesOf(QStringLiteral("S2")) == nS2Nodes - 1, szWhat, QString::number(nodesOf(QStringLiteral("S2"))));
    };
    fnOwnUndo("detached: Ctrl+Z in the tool flow undoes through the editor's own stack");
    AppMode::instance().setMode(AppMode::Mode::Run);     // 20261025 ZJH 切一个来回：窗口那份快捷键不能因为进调机态又被打开
    pump(200);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    fnOwnUndo("detached, after a run / setup round trip: Ctrl+Z still goes to the editor's own stack");
    expect(pSession->stack()->count() == 0, "detached: nothing went onto the session stack");
    // 20261025 ZJH ⑨ 已在调机态时重新接上：窗口的快捷键当场开、草稿命令回到会话栈
    pEd->setUndoSession(pSession);
    pWin->setUndoSession(pSession);
    pump(100);
    expect(pTop->undoButton()->isVisible(), "re-attached in setup mode: buttons back");
    expect(!pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy).isEmpty(), "re-attached: tool inserted", strWhy);
    pump(300);
    const int nReIdx = pSession->stack()->index();
    expect(nReIdx > 0, "re-attached: the step went onto the session stack", QString::number(nReIdx));
    if (QWidget* pFlow = pEd->toolFlowWidget()) pFlow->setFocus();
    pump(50);
    pressKey(Qt::Key_Z, Qt::ControlModifier);
    expect(pSession->stack()->index() < nReIdx, "re-attached: Ctrl+Z goes to the session at once", QString::number(pSession->stack()->index()));
    return g_nFails;
}

// 20261025 ZJH P2-b2a 场景 undostations（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b2 细则」）
int scenarioUndoStations(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261025 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    FlowEditController* pEd = pRig->pEditor.get();
    TopBar* pTop = pWin->findChild<TopBar*>();
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pTop && pFooter, "top bar and footer found");
    if (!pTop || !pFooter) return g_nFails;
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin, pEd](QString* pWhy) { return pWin->undoGate(pWhy) && pEd->undoAllowed(pWhy); });
    // 20261025 ZJH 同组合根：结构变了重铺（重装这里不真跑）、只差参数刷新
    pSession->setAfterRestoreFn([pWin, pEd](bool bStructural, QString*) {
        if (bStructural) pWin->reloadStations(QStringLiteral("撤销 / 重做换回了方案结构"), pEd->currentStation());
        else pWin->refreshParams();
        return true;
    });
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    SetupStationList* pList = pWin->setupStationList();
    expect(pList != nullptr, "station list");
    if (!pList) return g_nFails;
    QListWidget* pRows = pList->listWidget();
    auto clickRow = [pRows](const QString& strName) {   // 20261025 ZJH 模拟用户点一行
        for (int i = 0; i < pRows->count(); ++i) {
            QListWidgetItem* pItem = pRows->item(i);
            if (pItem->data(Qt::UserRole).toString() != strName) continue;
            pRows->setCurrentItem(pItem);
            emit pRows->itemClicked(pItem);
            return true;
        }
        return false;
    };
    // 20261025 ZJH 真组合根那一跳（StationEdit；重装不真跑，重铺走窗口自己的 reloadStations）
    auto pbGateOk = std::make_shared<bool>(true);
    auto fnHooks = [pWin, pbGateOk](const QString& strHint, const QString& strKeep) {
        quartz::app::StationEditHooks h;
        h.fnLineGate = [pbGateOk](QString* pWhy) {
            if (!*pbGateOk && pWhy) *pWhy = QStringLiteral("产线由 PLC 控制");
            return *pbGateOk;
        };
        h.fnReassemble = [](QString*) { return true; };
        h.fnAfter = [pWin, strHint, strKeep] { pWin->reloadStations(strHint, strKeep); };
        return h;
    };
    qv::Solution* pSol = &pRig->sol;
    RunWindow::StationEditUiHooks stHooks;
    stHooks.fnAdd = [pSol, fnHooks](const NewStationRow& row, QString* pErr) {
        return quartz::app::addStationRow(pSol, row, nullptr, fnHooks(QStringLiteral("加了"), row.strName.trimmed()), pErr);
    };
    stHooks.fnRemove = [pSol, fnHooks](const QString& strStation, QString* pErr) {
        return quartz::app::removeStationFromLine(pSol, strStation, nullptr, quartz::app::SiblingRecipes{}, fnHooks(QStringLiteral("删了"), QString()), pErr);
    };
    stHooks.fnRename = [pSol, fnHooks, strRoot](const QString& strStation, const QString& strNew, QString* pErr) {
        quartz::app::StationRenameDisk disk;   // 20261025 ZJH 盘上只有临时根
        disk.strRecipeDir = strRoot;
        disk.strFlowDir = strRoot + QStringLiteral("/flows");
        return quartz::app::renameStationOnLine(pSol, strStation, strNew, nullptr, disk, fnHooks(QStringLiteral("改了名"), strNew.trimmed()), pErr);
    };
    pWin->setStationEditHooks(stHooks);
    pump(50);
    auto snap = [pSession] { return pSession->currentSnapshot(); };
    auto names = [pSol] {
        QStringList lst;
        for (const qv::StationDef& st : pSol->stations) lst << st.strName;
        return lst;
    };
    // 20261025 ZJH ① 加 S3 → 底栏「撤销这一步」→ 点它：S3 没了、方案逐字节回到加之前；顶栏「↷」重做回来
    const QByteArray baAdd0 = snap();
    onModalLater([](QWidget* pModal) {
        auto* pDlg = qobject_cast<AddStationDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("S3"));
        pDlg->createButton()->click();
        return true;
    }, "add: the dialog showed up");
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(400);
    const QByteArray baAdd1 = snap();
    expect(pSol->station(QStringLiteral("S3")) != nullptr, "S3 added");
    expect(pFooter->hintText().contains(QStringLiteral("已加工位「S3」")) && pFooter->hintActionButton()->isVisible()
               && pFooter->hintActionButton()->text() == QStringLiteral("撤销这一步"),
           "the footer offers to undo this step", pFooter->hintText());
    expect(pTop->undoButton()->toolTip().contains(QStringLiteral("加工位「S3」")), "hover names the step", pTop->undoButton()->toolTip());
    pFooter->hintActionButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S3")) == nullptr && snap() == baAdd0, "footer undo: S3 gone, solution byte for byte as before");
    expect(pRows->count() == 2 && !pFooter->hintActionButton()->isVisible(), "two rows again; the footer button is gone", QString::number(pRows->count()));
    pTop->redoButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S3")) != nullptr && snap() == baAdd1, "redo: S3 back byte for byte");
    // 20261025 ZJH ② 删排第一的 S1 → Ctrl+Z：按原位放回（S1、S2、S3）
    expect(clickRow(QStringLiteral("S1")), "row S1 found");
    pump(150);
    const QByteArray baRm0 = snap();
    answerModalLater(QStringLiteral("删除"));
    pList->removeButton()->click();
    pump(400);
    const QByteArray baRm1 = snap();
    expect(pSol->station(QStringLiteral("S1")) == nullptr, "S1 removed");
    expect(pFooter->hintText().contains(QStringLiteral("已删除工位「S1」")) && pFooter->hintActionButton()->isVisible(), "the footer offers to undo the removal", pFooter->hintText());
    pWin->activateWindow();   // 20261025 ZJH 刚关了确认框：窗口级快捷键要主窗口是活动窗口
    pump(100);
    QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : static_cast<QWidget*>(pWin), Qt::Key_Z, Qt::ControlModifier);
    pump(400);
    expect(names() == (QStringList{QStringLiteral("S1"), QStringLiteral("S2"), QStringLiteral("S3")}) && snap() == baRm0,
           "Ctrl+Z: S1 back in its place, byte for byte", names().join(QLatin1Char(',')));
    pWin->undoRedo(false);
    pump(400);
    expect(pSol->station(QStringLiteral("S1")) == nullptr && snap() == baRm1, "redo: S1 removed again");
    // 20261025 ZJH ③ 改名 S2 → S2B → 撤 = 反改名
    expect(clickRow(QStringLiteral("S2")), "row S2 found");
    pump(150);
    const QByteArray baRn0 = snap();
    onModalLater([](QWidget* pModal) {
        auto* pDlg = qobject_cast<RenameStationDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("S2B"));
        pDlg->renameButton()->click();
        return true;
    }, "rename: the dialog showed up");
    pList->renameButton()->click();
    pump(400);
    const QByteArray baRn1 = snap();
    expect(pSol->station(QStringLiteral("S2B")) != nullptr && pSol->station(QStringLiteral("S2")) == nullptr, "S2 renamed to S2B");
    expect(pFooter->hintText().contains(QStringLiteral("S2B")) && pFooter->hintActionButton()->isVisible(), "the footer offers to undo the rename", pFooter->hintText());
    pTop->undoButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S2")) != nullptr && pSol->station(QStringLiteral("S2B")) == nullptr && snap() == baRn0, "undo: renamed back to S2, byte for byte");
    pTop->redoButton()->click();
    pump(400);
    expect(pSol->station(QStringLiteral("S2B")) != nullptr && snap() == baRn1, "redo: S2B again, byte for byte");
    expect(!pFooter->hintActionButton()->isVisible(), "a plain hint (\"redone\") replaced the footer button", pFooter->hintText());
    // 20261025 ZJH ④ 撤改名被产线闸拒：栈不动、名字不变、说原因
    const int nIdx = pSession->stack()->index();
    *pbGateOk = false;
    pTop->undoButton()->click();
    pump(400);
    expect(pSession->stack()->index() == nIdx && pSol->station(QStringLiteral("S2B")) != nullptr, "a refused undo leaves the stack and the name as they were", QString::number(pSession->stack()->index()));
    expect(pFooter->hintText().contains(QStringLiteral("PLC")), "and says why", pFooter->hintText());
    // 20261025 ZJH 评审 1：撤不回去的那一步压着下面所有步——底栏给「放弃撤销记录」的出口
    expect(pFooter->hintActionButton()->isVisible() && pFooter->hintActionButton()->text() == QStringLiteral("放弃撤销记录"),
           "a failed step offers to drop the undo history", pFooter->hintActionButton()->text());
    *pbGateOk = true;
    pFooter->hintActionButton()->click();
    pump(100);
    expect(pSession->stack()->count() == 0 && pSol->station(QStringLiteral("S2B")) != nullptr, "dropping the history clears the stack, nothing reverted");
    // 20261025 ZJH ⑤ 底栏按钮过时：加 S4 之后又改了个参数（栈顶不是它了）→ 点它不跳着撤
    onModalLater([](QWidget* pModal) {
        auto* pDlg = qobject_cast<AddStationDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("S4"));
        pDlg->createButton()->click();
        return true;
    }, "add S4: the dialog showed up");
    pList->addStationAction()->trigger();   // 20261103 ZJH S1b：「加工位 ▾」菜单里点「加检测工位…」（原来点「加工位」直接开框，同一条路：发 addClicked）
    pump(400);
    expect(pFooter->hintActionButton()->isVisible(), "footer button after adding S4");
    for (qv::StationDef& st : pSol->stations) {
        if (st.strName == QStringLiteral("S4") && !st.flow.nodes.isEmpty()) st.flow.nodes[0].params.set(QStringLiteral("undoProbe"), 1);
    }
    pSession->recordApplied(QStringLiteral("改探针"));   // 20261025 ZJH 之后又做了别的（底栏那句不变）
    const int nIdxStale = pSession->stack()->index();
    pFooter->hintActionButton()->click();
    pump(300);
    expect(pSession->stack()->index() == nIdxStale && pSol->station(QStringLiteral("S4")) != nullptr, "a stale footer button undoes nothing");
    expect(pFooter->hintText().contains(QStringLiteral("一步步撤")), "and says to use the top bar", pFooter->hintText());
    return g_nFails;
}

// 20261025 ZJH P2-b2b 场景 undorecipes（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b2 细则」b2b）
int scenarioUndoRecipes(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/recipesU");   // 20261025 ZJH 方案库
    QDir().mkpath(strDir);
    QString strA1;   // 20261025 ZJH 线A 的第一份
    for (const QString& strLine : {QStringLiteral("线A"), QStringLiteral("线B")}) {   // 20261025 ZJH 两条线，各一个检测工位
        NewSolutionSpec spec;
        spec.strSolution = strLine;
        spec.strRecipe = strLine.right(1) + QStringLiteral("1");
        NewStationRow row;
        row.strName = QStringLiteral("工位1");
        row.lstCameras = {QStringLiteral("C1")};
        spec.vecRows << row;
        NewStationRow row2;
        row2.strName = QStringLiteral("工位2");
        row2.lstCameras = {QStringLiteral("C2")};
        spec.vecRows << row2;
        qv::Solution built;
        QString strErr, strPath;
        expect(buildNewSolution(spec, QJsonObject(), &built, &strErr) && writeNewSolution(built, strDir, spec.strRecipe, &strPath, &strErr), "seed solution written", strErr);
        if (strLine == QStringLiteral("线A")) strA1 = strPath;
    }
    auto* pReg = new qv::ToolRegistry();   // 20261025 ZJH 真插件 + 内置流程工具（不释放）
    {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
        QString strErr;
        qv::registerBuiltinFlowTools(*pReg, &strErr);
    }
    auto* pSol = new qv::Solution();
    QString strErr;
    expect(qv::loadSolutionFile(strA1, qv::flowDirOf(strDir), *pReg, pSol, &strErr), "A1 loads", strErr);
    auto* pMgr = new qv::RecipeManager(*pSol, strA1);
    pMgr->setLoader([pReg, strDir](const QString& strPath, qv::Solution* pOut, QString* pErr) {
        return qv::loadSolutionFile(strPath, qv::flowDirOf(strDir), *pReg, pOut, pErr);
    });
    pMgr->setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });   // 20261025 ZJH 不真装配
    pMgr->setSaver([pSol, pMgr, strDir](QString* pErr) {   // 20261025 ZJH 真存（同组合根「脏则存」的口径）
        return qv::saveSolutionFile(*pSol, pMgr->currentPath(), qv::flowDirOf(strDir), pErr);
    });
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());
    pWin->resize(1600, 900);
    pWin->show();
    pump(150);
    pWin->setRecipeManager(pMgr, strDir);
    auto* pSession = new UndoSession(*pSol);   // 20261025 ZJH 故意不释放
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin](QString* pWhy) { return pWin->undoGate(pWhy); });
    pSession->setAfterRestoreFn([pWin](bool bStructural, QString*) {   // 20261025 ZJH 同组合根（重装不真跑）
        if (bStructural) pWin->reloadStations(QStringLiteral("撤销 / 重做换回了方案结构"), QString());
        else pWin->refreshParams();
        return true;
    });
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto* pBar = pWin->findChild<TopBar*>();
    auto* pFooter = pWin->findChild<StatusFooter*>();
    if (!pBar || !pFooter) { expect(false, "top bar and footer"); return g_nFails; }
    QComboBox* pRcpCombo = pBar->recipeCombo();
    QComboBox* pSolCombo = pBar->solutionCombo();
    auto snap = [pSession] { return pSession->currentSnapshot(); };
    auto fileOf = [pMgr] { return QFileInfo(pMgr->currentPath()).fileName(); };
    auto probeOf = [pSol] {   // 20261025 ZJH 工位1 第一个节点上的探针参数（没有 = -1）
        const qv::StationDef* pDef = pSol->station(QStringLiteral("工位1"));
        return pDef && !pDef->flow.nodes.isEmpty() ? pDef->flow.nodes[0].params.value(QStringLiteral("undoProbe"), -1).toInt() : -2;
    };
    // 20261025 ZJH ① 改了个参数（没存）→ 照抄新建配方 A2：改动随 A2 走、A1 盘上没有它。撤回 = 切回 A1，那个改动也回来
    for (qv::StationDef& st : pSol->stations) {
        if (st.strName == QStringLiteral("工位1") && !st.flow.nodes.isEmpty()) st.flow.nodes[0].params.set(QStringLiteral("undoProbe"), 5);
    }
    pSol->markDirty();
    pSession->acknowledge();
    const QByteArray ba0 = snap();
    onModalLater([](QWidget* pModal) {
        auto* pDlg = qobject_cast<NewRecipeDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("A2"));
        pDlg->copyRadio()->setChecked(true);
        pDlg->createButton()->click();
        return true;
    }, "new recipe A2: the dialog showed up");
    emit pRcpCombo->activated(pRcpCombo->count() - 1);   // 20261025 ZJH 「＋ 新建配方…」
    pump(500);
    const QByteArray ba1 = snap();
    expect(fileOf() == QStringLiteral("A2.recipe.json") && probeOf() == 5, "copied: A2 open with the unsaved change", fileOf());
    expect(pFooter->hintActionButton()->isVisible() && pBar->undoButton()->toolTip().contains(QStringLiteral("新建配方「A2」")),
           "the step is on the stack, the footer offers undo", pBar->undoButton()->toolTip());
    pBar->undoButton()->click();
    pump(600);
    expect(fileOf() == QStringLiteral("A1.recipe.json"), "undo: back on A1", fileOf());
    expect(probeOf() == 5 && snap() == ba0, "undo: the unsaved change is back, byte for byte as before", QString::number(probeOf()));
    expect(pSol->isDirty(), "and it counts as unsaved again");
    pBar->redoButton()->click();
    pump(600);
    expect(fileOf() == QStringLiteral("A2.recipe.json") && snap() == ba1, "redo: A2 again, byte for byte", fileOf());
    {   // 20261025 ZJH 评审严重 1：重做不把撤销时带回来的改动存进 A1（照抄要防的就是这个）
        QFile f(strA1);
        expect(f.open(QIODevice::ReadOnly) && !f.readAll().contains("undoProbe"), "redo keeps A1's file without the forked change");
    }
    // 20261025 ZJH ② 下拉 A2 → A1：进栈；底栏「撤销这一步」撤回 A2、「↷」重做回 A1
    answerModalLater(QStringLiteral("切换"));
    emit pRcpCombo->activated(0);   // 20261025 ZJH 线A 的第一份：A1
    pump(600);
    const QByteArray baOnA1 = snap();
    expect(fileOf() == QStringLiteral("A1.recipe.json") && pFooter->hintActionButton()->isVisible(), "switched to A1, footer offers undo", fileOf());
    pFooter->hintActionButton()->click();
    pump(600);
    expect(fileOf() == QStringLiteral("A2.recipe.json"), "footer undo: back on A2", fileOf());
    expect(!pSol->isDirty(), "a plain switch back trusts the file: not dirty (评审 2 / 3)");
    pBar->redoButton()->click();
    pump(600);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && snap() == baOnA1, "redo: A1 again", fileOf());
    expect(pSession->stack()->count() == 2, "both recipe steps are on the stack (own switches do not clear it)", QString::number(pSession->stack()->count()));
    // 20261025 ZJH ③ 删工位2：同流程的 A2 文件里它的参数键被清掉；撤回时 A2 文件逐字节写回
    const QString strA2 = strDir + QStringLiteral("/A2.recipe.json");
    const QByteArray baA2Before = [&strA2] { QFile f(strA2); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
    RunWindow::StationEditUiHooks stHooks;
    stHooks.fnRemove = [pSol, pMgr, pWin](const QString& strStation, QString* pErr) {
        quartz::app::SiblingRecipes sib;   // 20261025 ZJH 同组合根：方案库里同一流程的配方
        sib.strFlow = qv::flowNameOf(*pSol);
        sib.strCurrentRecipePath = pMgr->currentPath();
        for (const qv::RecipeInfo& info : pMgr->recipes()) {
            if (info.strFlow == sib.strFlow) sib.lstRecipePaths << info.strPath;
        }
        quartz::app::StationEditHooks h;
        h.fnReassemble = [](QString*) { return true; };
        h.fnAfter = [pWin] { pWin->reloadStations(QStringLiteral("删了"), QString()); };
        return quartz::app::removeStationFromLine(pSol, strStation, nullptr, sib, h, pErr);
    };
    pWin->setStationEditHooks(stHooks);
    pump(50);
    SetupStationList* pList = pWin->setupStationList();
    QListWidget* pRows = pList ? pList->listWidget() : nullptr;
    for (int i = 0; pRows && i < pRows->count(); ++i) {
        if (pRows->item(i)->data(Qt::UserRole).toString() != QStringLiteral("工位2")) continue;
        pRows->setCurrentItem(pRows->item(i));
        emit pRows->itemClicked(pRows->item(i));
    }
    pump(150);
    answerModalLater(QStringLiteral("删除"));
    if (pList) pList->removeButton()->click();
    pump(500);
    const QByteArray baA2After = [&strA2] { QFile f(strA2); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
    expect(pSol->station(QStringLiteral("工位2")) == nullptr && baA2After != baA2Before, "station 2 removed, the sibling A2 rewritten");
    pBar->undoButton()->click();
    pump(500);
    const QByteArray baA2Undone = [&strA2] { QFile f(strA2); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
    expect(pSol->station(QStringLiteral("工位2")) != nullptr && baA2Undone == baA2Before, "undo: station 2 back, the sibling A2 byte for byte");
    auto fnComboIndexOf = [pRcpCombo](const QString& strName) {   // 20261025 ZJH 配方下拉里这一份的下标
        for (int i = 0; i < pRcpCombo->count(); ++i) {
            if (pRcpCombo->itemText(i).contains(strName)) return i;
        }
        return -1;
    };
    // 20261025 ZJH ②b 评审 4：生产态换配方——不登记、不挂撤不了的按钮，之前的步静默作废
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(300);
    answerModalLater(QStringLiteral("切换"));
    emit pRcpCombo->activated(fnComboIndexOf(QStringLiteral("A2")));
    pump(600);
    expect(fileOf() == QStringLiteral("A2.recipe.json"), "run mode: switched to A2", fileOf());
    expect(pSession->stack()->count() == 0 && !pFooter->hintActionButton()->isVisible(), "run mode: not recorded, no undo button, the old steps dropped",
           QString::number(pSession->stack()->count()));
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    // 20261025 ZJH ③b 评审 7：撤销切配方时目标配方已经不在方案库（配方管理里删了）——拒、栈不动、给「放弃撤销记录」
    answerModalLater(QStringLiteral("切换"));
    emit pRcpCombo->activated(fnComboIndexOf(QStringLiteral("A1")));
    pump(600);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && pSession->stack()->count() == 1, "setup: A2 → A1 recorded", QString::number(pSession->stack()->count()));
    QFile::remove(strA2);
    pMgr->rescan(strDir);
    pump(50);
    pBar->undoButton()->click();
    pump(400);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && pSession->stack()->index() == 1, "undo to a deleted recipe is refused, the stack stays", fileOf());
    expect(pFooter->hintText().contains(QStringLiteral("不在方案库")) && pFooter->hintActionButton()->text() == QStringLiteral("放弃撤销记录"),
           "says why and offers to drop the history", pFooter->hintText());
    // 20261025 ZJH ③c 那个路径上现在是别的方案的配方（线B 的配方被拷 / 改名到这里）：照样拒，不切到别的方案上去
    expect(QFile::copy(strDir + QStringLiteral("/B1.recipe.json"), strA2), "line B's recipe copied onto A2's path");
    pMgr->rescan(strDir);
    pump(50);
    pBar->undoButton()->click();
    pump(400);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && pSession->stack()->index() == 1, "a path now holding another solution's recipe is refused too", fileOf());
    expect(pFooter->hintText().contains(QStringLiteral("不是这个方案")), "and says it belongs to another solution", pFooter->hintText());
    QFile::remove(strA2);   // 20261025 ZJH 收拾：下面还要按号换型
    pMgr->rescan(strDir);
    pump(50);
    // 20261025 ZJH ④ 换到线B（方案下拉）：清栈、底栏说
    answerModalLater(QStringLiteral("切换"));
    emit pSolCombo->activated(1);
    pump(600);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("B1.recipe.json"), "switched to line B", fileOf());
    expect(pSession->stack()->count() == 0, "another solution: the stack is cleared", QString::number(pSession->stack()->count()));
    expect(pFooter->hintText().contains(QStringLiteral("已切到")) && pFooter->hintText().contains(QStringLiteral("撤销记录已作废")),
           "the switch hint stays and the drop is said after it (评审 5)", pFooter->hintText());
    // 20261025 ZJH ⑤ 有步时 PLC 直接换型（不经窗口）：清栈、底栏说是远程换的
    for (qv::StationDef& st : pSol->stations) {
        if (!st.flow.nodes.isEmpty()) st.flow.nodes[0].params.set(QStringLiteral("undoProbe"), 9);
    }
    pWin->recordUndoStep(QStringLiteral("改探针"));
    expect(pSession->stack()->count() == 1, "a step on line B");
    int nA1 = 0;   // 20261025 ZJH A1 的号
    for (const qv::RecipeInfo& info : pMgr->recipes()) {
        if (QFileInfo(info.strPath).fileName() == QStringLiteral("A1.recipe.json")) nA1 = info.nRecipeNo;
    }
    QString strSwErr;
    expect(pMgr->switchTo(nA1, &strSwErr), "PLC switches to A1", strSwErr);
    pump(400);
    expect(pSession->stack()->count() == 0 && pFooter->hintText().contains(QStringLiteral("撤销记录已作废")), "a remote switch clears the stack and says so", pFooter->hintText());
    // 20261025 ZJH ⑥ 新建方案（换了方案）：清栈
    // 20261104 ZJH U3（用户 11-02 裁定，推翻 P2b-1 在新建方案这一处）：旧方案的步照旧作废，但「新建方案」这一步进栈——
    // 撤销 = 重新打开建之前那份（盘上版本：切过去时「脏则存」已把没存的改动存回去）、重做 = 再打开新方案；撤 / 重做跨方案切，栈留着
    auto namesOf = [pSol] {   // 20261104 ZJH 此刻方案的工位名（按方案里的顺序）
        QStringList lst;
        for (const qv::StationDef& st : pSol->stations) lst << st.strName;
        return lst;
    };
    auto fnSolIndexOf = [pSolCombo](const QString& strName) {   // 20261104 ZJH 方案下拉里这个方案的下标（-1 = 没列）
        for (int i = 0; i < pSolCombo->count(); ++i) {
            if (pSolCombo->itemText(i) == strName) return i;
        }
        return -1;
    };
    auto fnCreateDefault = [](const char* szWhat) {   // 20261104 ZJH 等「新建方案」框：缺省一行检测、直接「新建」
        onModalLater([](QWidget* pModal) {
            auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
            if (!pDlgM) return false;
            pDlgM->createButton()->click();
            return true;
        }, szWhat);
    };
    for (qv::StationDef& st : pSol->stations) {
        if (!st.flow.nodes.isEmpty()) st.flow.nodes[0].params.set(QStringLiteral("undoProbe"), 11);
    }
    pSol->markDirty();   // 20261104 ZJH U3：A1 上没存的改动（切到新方案时「脏则存」要把它存回 A1）
    pWin->recordUndoStep(QStringLiteral("改探针 2"));
    expect(pSession->stack()->count() == 1, "a step before the new solution");
    const QStringList lstStationsA = namesOf();          // 20261104 ZJH 建之前 A1 的工位
    const QString strFlowA = qv::flowNameOf(*pSol);      // 20261104 ZJH 建之前的流程
    expect(fileOf() == QStringLiteral("A1.recipe.json") && strFlowA == QStringLiteral("线A") && lstStationsA.size() == 2, "on A1 (line A, two stations) before the new solution",
           fileOf() + QLatin1Char(' ') + strFlowA + QLatin1Char(' ') + lstStationsA.join(QLatin1Char(',')));
    fnCreateDefault("new solution: the dialog showed up");
    expect(pWin->showNewSolutionDialog(), "a new solution created and opened");
    pump(400);
    const QString strNewFile = fileOf();                 // 20261104 ZJH 新方案的第一份配方
    const QString strNewFlow = qv::flowNameOf(*pSol);    // 20261104 ZJH 新方案（流程）
    const QString strNewStep = QStringLiteral("新建方案「%1」").arg(strNewFlow);   // 20261104 ZJH 撤销步的名字
    expect(!strNewFlow.isEmpty() && strNewFlow != strFlowA && strNewFile != QStringLiteral("A1.recipe.json"), "now on the new solution", strNewFlow + QLatin1Char(' ') + strNewFile);
    expect(pSession->stack()->count() == 1 && pSession->undoText() == strNewStep && !pSession->canRedo(),
           "U3: the old step is dropped and the only step is the new solution", QString::number(pSession->stack()->count()) + QLatin1Char(' ') + pSession->undoText());
    expect(pFooter->hintText().contains(QStringLiteral("已新建方案")) && pFooter->hintText().contains(QStringLiteral("撤销记录已作废")), "and says so after the success hint", pFooter->hintText());
    expect(pFooter->hintActionButton()->isVisible() && pFooter->hintActionButton()->text() == QStringLiteral("撤销这一步"), "U3: the footer offers to undo it",
           pFooter->hintActionButton()->text());
    expect(pBar->undoButton()->toolTip().contains(strNewStep), "U3: the undo button's hover names the step", pBar->undoButton()->toolTip());
    // 20261104 ZJH ⑥a Ctrl+Z：回到 A1——流程、工位与建之前一致，没存的那个改动按「脏则存」存下的版本回来；栈留着、能重做
    pWin->activateWindow();   // 20261104 ZJH 刚关了框：窗口级快捷键要主窗口是活动窗口
    pWin->setFocus();         // 20261104 ZJH 焦点别落在文字框里（文字框里的 Ctrl+Z 归它自己）
    pump(100);
    QTest::keyClick(pWin, Qt::Key_Z, Qt::ControlModifier);
    pump(600);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && qv::flowNameOf(*pSol) == strFlowA && namesOf() == lstStationsA,
           "U3 Ctrl+Z: back on A1, same flow and stations", fileOf() + QLatin1Char(' ') + qv::flowNameOf(*pSol) + QLatin1Char(' ') + namesOf().join(QLatin1Char(',')));
    expect(probeOf() == 11 && !pSol->isDirty(), "U3: A1 comes back with the change that save-if-dirty stored", QString::number(probeOf()));
    expect(pSession->stack()->count() == 1 && pSession->canRedo() && pSession->redoText() == strNewStep && !pSession->canUndo(),
           "U3: the stack survives the solution switch: redo is there", QString::number(pSession->stack()->count()) + QLatin1Char(' ') + pSession->redoText());
    expect(QFile::exists(strDir + QLatin1Char('/') + strNewFile) && fnSolIndexOf(strNewFlow) >= 0, "U3: the new solution's file stays in the library and the solution list");
    // 20261104 ZJH ⑥b 重做：再打开新方案；再撤一次又回 A1；再重做停在新方案上（下面从这里往下测）
    pBar->redoButton()->click();
    pump(600);
    expect(fileOf() == strNewFile && qv::flowNameOf(*pSol) == strNewFlow && pSession->stack()->count() == 1 && pSession->undoText() == strNewStep,
           "U3 redo: on the new solution again", fileOf());
    pBar->undoButton()->click();
    pump(600);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && probeOf() == 11 && pSession->canRedo(), "U3 undo again: A1 again", fileOf());
    pBar->redoButton()->click();
    pump(600);
    expect(fileOf() == strNewFile && pSession->canUndo(), "U3 redo again: the new solution", fileOf());
    // 20261104 ZJH ⑥c 产线在跑时撤销：拒、说原因（指方案下拉）、还在新方案上、栈不动
    auto* pLineFake = new SystemLineFake;   // 20261104 ZJH 假产线（不释放）
    auto* pLineRt = new qv::LineRuntime;    // 20261104 ZJH 产线运行时（不释放）
    pLineRt->setSteps(pLineFake->steps());
    expect(pLineRt->boot(true, nullptr) && pLineRt->running(), "the line boots running", qv::lineStateName(pLineRt->state()));
    pWin->setLineRuntime(pLineRt);
    pump(100);
    pBar->undoButton()->click();
    pump(400);
    expect(fileOf() == strNewFile && pSession->stack()->index() == 1 && pSession->stack()->count() == 1, "U3 running: the undo is refused, still on the new solution, the stack stays", fileOf());
    expect(pFooter->hintText().contains(QStringLiteral("产线在跑")) && pFooter->hintText().contains(QStringLiteral("方案下拉")), "U3 running: and says why", pFooter->hintText());
    pWin->setLineRuntime(nullptr);   // 20261104 ZJH 摘掉（下面不再要产线）
    pump(50);
    // 20261104 ZJH ⑥d 建之前那份被删了（配方管理里删 / 改名）：拒、说原因、栈不动；放回来之后照常撤得回去
    const QByteArray baA1File = [&strA1] { QFile f(strA1); return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray(); }();
    expect(!baA1File.isEmpty() && QFile::remove(strA1), "A1's file deleted");
    pMgr->rescan(strDir);
    pump(50);
    pBar->undoButton()->click();
    pump(400);
    expect(fileOf() == strNewFile && pSession->stack()->index() == 1, "U3: undo to a deleted A1 is refused, still on the new solution", fileOf());
    expect(pFooter->hintText().contains(QStringLiteral("不在方案库")) && pFooter->hintActionButton()->text() == QStringLiteral("放弃撤销记录"),
           "U3: says why and offers to drop the history", pFooter->hintText());
    {
        QFile f(strA1);   // 20261104 ZJH 放回去（逐字节，号也一样）
        expect(f.open(QIODevice::WriteOnly) && f.write(baA1File) == baA1File.size(), "A1's file put back");
    }
    pMgr->rescan(strDir);
    pump(50);
    pBar->undoButton()->click();
    pump(600);
    expect(fileOf() == QStringLiteral("A1.recipe.json") && pSession->canRedo(), "U3: A1 back in the library, the undo goes through", fileOf());
    // 20261104 ZJH ⑥e 外来换型照旧清栈：栈里有「新建方案」那一步（此刻可重做）时 PLC 按号换到 B1
    int nB1 = 0;   // 20261104 ZJH B1 的号
    for (const qv::RecipeInfo& info : pMgr->recipes()) {
        if (QFileInfo(info.strPath).fileName() == QStringLiteral("B1.recipe.json")) nB1 = info.nRecipeNo;
    }
    expect(pMgr->switchTo(nB1, &strSwErr), "PLC switches to B1", strSwErr);
    pump(400);
    expect(fileOf() == QStringLiteral("B1.recipe.json") && pSession->stack()->count() == 0 && pFooter->hintText().contains(QStringLiteral("撤销记录已作废")),
           "U3: a remote switch still clears the stack (the new solution step too)", pFooter->hintText());
    // 20261104 ZJH ⑥f 方案下拉换到别的方案照旧清栈：在 B1 上再建一个方案（进栈），再从方案下拉换到线A
    fnCreateDefault("second new solution: the dialog showed up");
    expect(pWin->showNewSolutionDialog(), "a second new solution created and opened");
    pump(400);
    const QString strNewFlow2 = qv::flowNameOf(*pSol);   // 20261104 ZJH 第二个新方案
    expect(pSession->stack()->count() == 1 && pSession->undoText() == QStringLiteral("新建方案「%1」").arg(strNewFlow2), "U3: built from B1, recorded as well", pSession->undoText());
    answerModalLater(QStringLiteral("切换"));
    emit pSolCombo->activated(fnSolIndexOf(QStringLiteral("线A")));
    pump(600);
    expect(qv::flowNameOf(*pSol) == QStringLiteral("线A") && pSession->stack()->count() == 0, "U3: the solution dropdown still clears the stack",
           qv::flowNameOf(*pSol) + QLatin1Char(' ') + QString::number(pSession->stack()->count()));
    expect(pFooter->hintText().contains(QStringLiteral("撤销记录已作废")), "and says so", pFooter->hintText());
    // 20261104 ZJH ⑥g 生产态建的不进栈（顶栏入口生产态藏着，这里直调守住口径）：调机态先记一步，回生产态再建——旧步作废、不登记、底栏不挂按钮
    for (qv::StationDef& st : pSol->stations) {
        if (!st.flow.nodes.isEmpty()) st.flow.nodes[0].params.set(QStringLiteral("undoProbe"), 13);
    }
    pWin->recordUndoStep(QStringLiteral("改探针 3"));
    expect(pSession->stack()->count() == 1, "a step before going to run mode");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(300);
    fnCreateDefault("run mode new solution: the dialog showed up");
    expect(pWin->showNewSolutionDialog(), "run mode: a new solution created and opened");
    pump(400);
    expect(qv::flowNameOf(*pSol) != QStringLiteral("线A") && pSession->stack()->count() == 0 && !pFooter->hintActionButton()->isVisible(),
           "U3 run mode: not recorded, the old step dropped, no undo button", QString::number(pSession->stack()->count()));
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    return g_nFails;
}

// 20261104 ZJH U3 场景 undonewsolboot：开机没有方案（临时空方案、没有配方路径）建第一个方案——没有可回的，不进栈（照旧）；
// 从它再建第二个照常进栈，撤销回到第一个（口子开在「建之前有没有可回的」，不是一律不记）
int scenarioUndoNewSolutionBoot(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/recipesN");   // 20261104 ZJH 方案库（空）
    QDir().mkpath(strDir);
    auto* pReg = new qv::ToolRegistry();   // 20261104 ZJH 真插件 + 内置流程工具（不释放）
    {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
        QString strErr;
        qv::registerBuiltinFlowTools(*pReg, &strErr);
    }
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("（没有打开方案）")));   // 20261104 ZJH 同组合根开机没方案
    qv::markBootFallback(*pSol);
    auto* pMgr = new qv::RecipeManager(*pSol, QString());
    pMgr->setLoader([pReg, strDir](const QString& strPath, qv::Solution* pOut, QString* pErr) {
        return qv::loadSolutionFile(strPath, qv::flowDirOf(strDir), *pReg, pOut, pErr);
    });
    pMgr->setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });   // 20261104 ZJH 不真装配
    pMgr->setSaver([pSol, pMgr, strDir](QString* pErr) {   // 20261104 ZJH 同组合根「脏则存」：临时空方案不存
        if (qv::isBootFallback(*pSol)) return true;
        return qv::saveSolutionFile(*pSol, pMgr->currentPath(), qv::flowDirOf(strDir), pErr);
    });
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());
    pWin->resize(1600, 900);
    pWin->show();
    pump(150);
    pWin->setRecipeManager(pMgr, strDir);
    auto* pSession = new UndoSession(*pSol);   // 20261104 ZJH 故意不释放
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin](QString* pWhy) { return pWin->undoGate(pWhy); });
    pSession->setAfterRestoreFn([pWin](bool bStructural, QString*) {   // 20261104 ZJH 同组合根（重装不真跑）
        if (bStructural) pWin->reloadStations(QStringLiteral("撤销 / 重做换回了方案结构"), QString());
        else pWin->refreshParams();
        return true;
    });
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261104 ZJH 调机态（会登记的那一态）
    pump(300);
    auto* pBar = pWin->findChild<TopBar*>();
    auto* pFooter = pWin->findChild<StatusFooter*>();
    if (!pBar || !pFooter) { expect(false, "top bar and footer"); return g_nFails; }
    auto fnCreateDefault = [](const char* szWhat) {   // 20261104 ZJH 等「新建方案」框：缺省一行检测、直接「新建」
        onModalLater([](QWidget* pModal) {
            auto* pDlgM = qobject_cast<NewSolutionDialog*>(pModal);
            if (!pDlgM) return false;
            pDlgM->createButton()->click();
            return true;
        }, szWhat);
    };
    fnCreateDefault("boot: the dialog showed up");
    expect(pWin->showNewSolutionDialog(), "boot: the first solution created and opened");
    pump(400);
    expect(!qv::isBootFallback(*pSol) && qv::isRecipeLayered(*pSol), "no longer the placeholder");
    expect(pSession->stack()->count() == 0 && !pSession->canUndo(), "U3 boot: nothing to go back to, not on the stack", QString::number(pSession->stack()->count()));
    expect(pFooter->hintText().contains(QStringLiteral("已新建方案")) && !pFooter->hintText().contains(QStringLiteral("撤销记录已作废")) && !pFooter->hintActionButton()->isVisible(),
           "U3 boot: the success hint, no drop sentence, no undo button", pFooter->hintText());
    const QString strFirst = QFileInfo(pMgr->currentPath()).fileName();   // 20261104 ZJH 第一个方案的配方
    const QString strFirstFlow = qv::flowNameOf(*pSol);                   // 20261104 ZJH 第一个方案
    fnCreateDefault("second: the dialog showed up");
    expect(pWin->showNewSolutionDialog(), "the second solution created and opened");
    pump(400);
    const QString strSecondFlow = qv::flowNameOf(*pSol);   // 20261104 ZJH 第二个方案
    expect(strSecondFlow != strFirstFlow && pSession->stack()->count() == 1 && pSession->undoText() == QStringLiteral("新建方案「%1」").arg(strSecondFlow),
           "U3: built from a real solution, recorded", pSession->undoText());
    expect(pFooter->hintActionButton()->isVisible() && !pFooter->hintText().contains(QStringLiteral("撤销记录已作废")), "U3: the footer offers undo, nothing dropped", pFooter->hintText());
    pFooter->hintActionButton()->click();   // 20261104 ZJH 底栏「撤销这一步」
    pump(600);
    expect(QFileInfo(pMgr->currentPath()).fileName() == strFirst && qv::flowNameOf(*pSol) == strFirstFlow && pSession->canRedo(),
           "U3: the footer undo goes back to the first solution", pMgr->currentPath());
    return g_nFails;
}

// 20261025 ZJH P2-b1 场景 undocmds（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md 切片表 b1 的验收）
int scenarioUndoCmds(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261025 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    FlowEditController* pEd = pRig->pEditor.get();
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放
    pEd->setUndoSession(pSession);
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin, pEd](QString* pWhy) { return pWin->undoGate(pWhy) && pEd->undoAllowed(pWhy); });
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto snap = [pSession] { return pSession->currentSnapshot(); };
    // 20261025 ZJH 底子：S1 上一个图像源 + 两个斑点
    pEd->openStation(QStringLiteral("S1"));
    pump(200);
    QString strWhy;
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    pump(200);
    const QString strB1 = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy);
    pump(200);
    const QString strB2 = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strB1, &strWhy);
    pump(300);
    expect(!strSrc.isEmpty() && !strB1.isEmpty() && !strB2.isEmpty(), "base flow on S1", strWhy);
    if (strSrc.isEmpty() || strB1.isEmpty() || strB2.isEmpty()) return g_nFails;
    // 20261025 ZJH 斑点的一个有范围的数值参数（改参数值、开放用）
    QString strNumKey;
    QVariant varNum;
    for (const quartz::abi::ParamSpec& sp : pRig->registry.paramSpecs(QStringLiteral("Blob"))) {
        if ((sp.type != quartz::abi::ParamType::Int && sp.type != quartz::abi::ParamType::Double) || !sp.varMax.isValid() || !strNumKey.isEmpty()) continue;
        strNumKey = sp.strKey;
        varNum = sp.varMax;   // 20261025 ZJH 取上限（与缺省值不同）
    }
    expect(!strNumKey.isEmpty(), "a ranged number on Blob", strNumKey);
    pSession->clear(QString());   // 20261025 ZJH 从这里开始记
    struct Op { const char* szName; std::function<bool(QString*)> fn; };
    QString strGroup;   // 20261025 ZJH 组出来的群组名
    QString strB3;      // 20261025 ZJH 第一步加的工具（与斑点 1 没有数据关系：加 / 删先后边用）
    auto fnGroupName = [pRig] {   // 20261025 ZJH 方案里此刻最后一个群组（组合要等同步进方案才看得到，下一步时现读）
        const qv::StationDef* pDef = pRig->sol.station(QStringLiteral("S1"));
        const QVector<qv::FlowGroup> vec = pDef ? qv::flowGroups(pDef->flow) : QVector<qv::FlowGroup>();
        return vec.isEmpty() ? QString() : vec.last().strName;
    };
    const QVector<Op> vecOps = {
        {"insert a tool", [&](QString* p) {
             strB3 = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strB2, p);
             return !strB3.isEmpty();
         }},
        {"set a parameter value", [&](QString* p) { return pEd->setParamValue(strB1, strNumKey, varNum, p); }},
        {"add a trigger edge", [&](QString* p) { return pEd->addTrigger(strB1, strB3, p); }},
        {"remove the trigger edge", [&](QString* p) { return pEd->removeTrigger(strB1, strB3, p); }},
        {"group two tools", [&](QString* p) { return pEd->groupNodes({strB1, strB2}, p); }},
        {"rename the group", [&](QString* p) {
             strGroup = fnGroupName();
             return pEd->renameGroup(strGroup, QStringLiteral("组A"), p);
         }},
        {"ungroup", [&](QString* p) { return pEd->ungroupGroup(fnGroupName(), p); }},
        {"expose a parameter", [&](QString* p) { return pEd->exposeTool(strB1, strNumKey, true, p); }},
        {"rename the exposed item", [&](QString* p) { return pEd->renameExpose(strB1, true, strNumKey, QStringLiteral("面积上限"), p); }},
        {"unexpose it", [&](QString* p) { return pEd->unexposeTool(strB1, strNumKey, true, p); }},
        {"delete a tool", [&](QString* p) { return pEd->deleteNodes({strB2}, p); }},
    };
    for (const Op& op : vecOps) {
        pEd->openStation(QStringLiteral("S1"));
        pump(200);
        const QByteArray baBefore = snap();
        const int nIdxBefore = pSession->stack()->index();
        QString strOpWhy;
        const bool bDone = op.fn(&strOpWhy);
        pump(300);
        expect(bDone, op.szName, strOpWhy);
        if (!bDone) continue;
        const QByteArray baAfter = snap();
        const int nIdxAfter = pSession->stack()->index();
        expect(baAfter != baBefore && nIdxAfter > nIdxBefore, (QByteArray(op.szName) + ": changed the solution and went onto the stack").constData());
        pEd->openStation(QStringLiteral("S2"));   // 20261025 ZJH 到别的工位去
        pump(200);
        for (int i = 0; i < 10 && pSession->stack()->index() > nIdxBefore; ++i) {
            pWin->undoRedo(true);
            pump(200);
        }
        expect(pSession->stack()->index() == nIdxBefore && snap() == baBefore,
               (QByteArray(op.szName) + ": undone byte for byte from another station").constData(), QString::number(pSession->stack()->index() - nIdxBefore));
        expect(pEd->currentStation() == QStringLiteral("S1"), (QByteArray(op.szName) + ": the editor went back to S1").constData(), pEd->currentStation());
        pEd->openStation(QStringLiteral("S2"));
        pump(200);
        for (int i = 0; i < 10 && pSession->stack()->index() < nIdxAfter; ++i) {
            pWin->undoRedo(false);
            pump(200);
        }
        expect(pSession->stack()->index() == nIdxAfter && snap() == baAfter,
               (QByteArray(op.szName) + ": redone byte for byte").constData(), QString::number(pSession->stack()->index() - nIdxAfter));
    }
    return g_nFails;
}

// 20261024 ZJH P2-a4 场景 a4（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a4）：两条线的方案库——
// 方案下拉列两条线 + 「＋ 新建方案…」、配方下拉只列开着的线的配方；调机态才有「＋ 新建配方…」；全部用缺省新建 → 换过去、各工具标未设定、底栏说号；
// 方案下拉选另一条线 → 确认后换到它的第一份；方案下拉的「＋ 新建方案…」开新建方案框
int scenarioRecipeMenus(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/recipesM");   // 20261024 ZJH 方案库
    QDir().mkpath(strDir);
    QString strA1;   // 20261024 ZJH 线A 的第一份配方
    for (const QString& strLine : {QStringLiteral("线A"), QStringLiteral("线B")}) {   // 20261024 ZJH 两条线，各一个检测工位
        NewSolutionSpec spec;
        spec.strSolution = strLine;
        spec.strRecipe = strLine.right(1) + QStringLiteral("1");   // 20261024 ZJH 「A1」「B1」
        NewStationRow row;
        row.strName = QStringLiteral("工位1");
        row.lstCameras = {QStringLiteral("C1")};
        spec.vecRows << row;
        qv::Solution built;
        QString strErr, strPath;
        expect(buildNewSolution(spec, QJsonObject(), &built, &strErr) && writeNewSolution(built, strDir, spec.strRecipe, &strPath, &strErr), "seed solution written", strErr);
        if (strLine == QStringLiteral("线A")) strA1 = strPath;
    }
    auto* pReg = new qv::ToolRegistry();   // 20261024 ZJH 真插件 + 内置流程工具（不释放）
    {
        qv::PluginHost host;
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
        QString strErr;
        qv::registerBuiltinFlowTools(*pReg, &strErr);
    }
    auto* pSol = new qv::Solution();   // 20261024 ZJH 开着 A1
    QString strErr;
    expect(qv::loadSolutionFile(strA1, qv::flowDirOf(strDir), *pReg, pSol, &strErr), "A1 loads", strErr);
    auto* pMgr = new qv::RecipeManager(*pSol, strA1);
    pMgr->setLoader([pReg, strDir](const QString& strPath, qv::Solution* pOut, QString* pErr) {
        return qv::loadSolutionFile(strPath, qv::flowDirOf(strDir), *pReg, pOut, pErr);
    });
    pMgr->setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });   // 20261024 ZJH 不真装配
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());
    pWin->resize(1600, 900);
    pWin->show();
    pump(150);
    pWin->setPlcRecipeHowFn([] { return QStringLiteral("PLC 往 D101 写号"); });   // 20261024 ZJH 组合根给的那句
    pWin->setRecipeManager(pMgr, strDir);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pump(100);
    auto* pBar = pWin->findChild<TopBar*>();
    if (!pBar) { expect(false, "top bar exists"); return g_nFails; }
    QComboBox* pSolCombo = pBar->solutionCombo();
    QComboBox* pRcpCombo = pBar->recipeCombo();
    expect(pSolCombo->isVisible() && pSolCombo->count() == 3 && pSolCombo->currentText() == QStringLiteral("线A") && pSolCombo->itemText(2).contains(QStringLiteral("新建方案")),
           "solution menu: two lines + new solution, the open one selected", QString::number(pSolCombo->count()));
    expect(pRcpCombo->count() == 1 && pRcpCombo->currentText().contains(QStringLiteral("A1")), "recipe menu: only line A's recipe (run mode: no new-recipe entry)", pRcpCombo->currentText());
    expect(pBar->newSolutionButton()->isHidden(), "library not empty: the a2 button steps aside");
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261024 ZJH 调机态
    pump(300);
    expect(pRcpCombo->count() == 2 && pRcpCombo->itemText(1).contains(QStringLiteral("新建配方")), "setup mode: new-recipe entry at the end", QString::number(pRcpCombo->count()));
    // 20261024 ZJH 评审：装一个数次数的存盘器，核两种起点的「没存的改动」去哪
    auto pnSaves = std::make_shared<int>(0);   // 20261024 ZJH 换型前存回当前那份的次数
    pMgr->setSaver([pnSaves](QString*) { ++*pnSaves; return true; });
    // 20261024 ZJH ① 新建配方（全部用缺省）：框里有 PLC 那句；建好换过去、各工具标未设定、底栏说号；有没存的改动 → 先存回 A1
    pSol->markDirty();
    auto pstrPlc = std::make_shared<QString>();
    onModalLater([pstrPlc](QWidget* pModal) {
        auto* pDlg = qobject_cast<NewRecipeDialog*>(pModal);
        if (!pDlg) return false;
        *pstrPlc = pDlg->plcLabel() ? pDlg->plcLabel()->text() : QString();
        pDlg->nameEdit()->setText(QStringLiteral("Z2"));   // 20261024 ZJH 名字排在 B1 后面：过滤后下标与整库下标才不一样（变异 B12）
        pDlg->defaultsRadio()->setChecked(true);
        pDlg->createButton()->click();
        return true;
    }, "new recipe: the dialog showed up");
    emit pRcpCombo->activated(1);   // 20261024 ZJH 用户选了「＋ 新建配方…」
    pump(400);
    expect(pstrPlc->contains(QStringLiteral("D101")), "the dialog says how the PLC switches to it", *pstrPlc);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("Z2.recipe.json"), "switched to the new recipe", pMgr->currentPath());
    expect(qv::recipeUnsetNodes(*pSol).size() == 1, "all defaults: the tool is marked recipe-unset", qv::recipeUnsetNodes(*pSol).join(QStringLiteral(",")));
    auto* pFooter = pWin->findChild<StatusFooter*>();
    expect(pFooter && pFooter->hintText().contains(QStringLiteral("号")) && pFooter->hintText().contains(QStringLiteral("D101")), "the footer says the number and how the PLC switches",
           pFooter ? pFooter->hintText() : QString());
    expect(pRcpCombo->count() == 3 && pRcpCombo->currentText().contains(QStringLiteral("Z2")), "recipe menu: A1, Z2 (+ new), Z2 selected", QString::number(pRcpCombo->count()));
    expect(*pnSaves == 1, "all defaults: unsaved edits are saved back to the old recipe first", QString::number(*pnSaves));
    // 20261024 ZJH ①b 评审：下标对的是过滤后的列表——线A 的 [A1, Z2]：先换回 A1，再选第 1 项必须是 Z2（全库 [A1, B1, Z2] 第 1 项是 B1）
    answerModalLater(QStringLiteral("切换"));
    emit pRcpCombo->activated(0);
    pump(400);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("A1.recipe.json"), "row 0 of line A is A1", pMgr->currentPath());
    answerModalLater(QStringLiteral("切换"));
    emit pRcpCombo->activated(1);
    pump(400);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("Z2.recipe.json"), "row 1 of line A is Z2 (not the library's B1)", pMgr->currentPath());
    // 20261024 ZJH ①c 照抄当前：没存的改动随新配方写走，不再存回旧配方
    pSol->markDirty();
    const int nSavesBefore = *pnSaves;   // 20261024 ZJH 改前次数
    onModalLater([](QWidget* pModal) {
        auto* pDlg = qobject_cast<NewRecipeDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("A3"));
        pDlg->copyRadio()->setChecked(true);
        pDlg->createButton()->click();
        return true;
    }, "copy recipe: the dialog showed up");
    emit pRcpCombo->activated(pRcpCombo->count() - 1);   // 20261024 ZJH 「＋ 新建配方…」
    pump(400);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("A3.recipe.json") && *pnSaves == nSavesBefore, "copy current: switched to A3 without saving back to Z2",
           QStringLiteral("%1 / %2").arg(pMgr->currentPath()).arg(*pnSaves));
    // 20261024 ZJH 照抄的是「设过的」：Z2 里从没设过的节点不写回（A3c），抄出来的 A3 照样标「本配方尚未设定」
    expect(qv::recipeUnsetNodes(*pSol).size() == 1, "copying an all-defaults recipe keeps its never-set tools marked", qv::recipeUnsetNodes(*pSol).join(QStringLiteral(",")));
    // 20261024 ZJH ② 方案下拉选线B：确认后换到它的第一份；配方下拉只剩 B1
    answerModalLater(QStringLiteral("切换"));
    emit pSolCombo->activated(1);
    pump(500);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("B1.recipe.json"), "picking line B switches to its first recipe", pMgr->currentPath());
    expect(pSolCombo->currentText() == QStringLiteral("线B") && pRcpCombo->count() == 2 && pRcpCombo->itemText(0).contains(QStringLiteral("B1")),
           "menus follow: line B, recipe B1 (+ new)", pRcpCombo->itemText(0));
    // 20261024 ZJH ③ 评审：开着线B 的第二份（B2）时再选线B：不弹确认、不换回 B1
    onModalLater([](QWidget* pModal) {
        auto* pDlg = qobject_cast<NewRecipeDialog*>(pModal);
        if (!pDlg) return false;
        pDlg->nameEdit()->setText(QStringLiteral("B2"));
        pDlg->createButton()->click();   // 20261024 ZJH 缺省照抄
        return true;
    }, "B2: the dialog showed up");
    emit pRcpCombo->activated(pRcpCombo->count() - 1);
    pump(400);
    expect(QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("B2.recipe.json"), "B2 created and open", pMgr->currentPath());
    auto pbSawBox = std::make_shared<bool>(false);   // 20261024 ZJH 弹没弹确认窗（弹了就点取消，免得挂住）
    QTimer::singleShot(150, [pbSawBox] {
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            *pbSawBox = true;
            for (QAbstractButton* pBtn : pBox->buttons()) {
                if (pBtn->text() == QStringLiteral("取消")) { pBtn->click(); break; }
            }
        }
    });
    emit pSolCombo->activated(1);
    pump(300);
    expect(!*pbSawBox && QFileInfo(pMgr->currentPath()).fileName() == QStringLiteral("B2.recipe.json"), "picking the open line does nothing (no confirm, stays on B2)");
    // 20261024 ZJH ④ 方案下拉末尾「＋ 新建方案…」：开新建方案框（取消）
    auto pbSawNewSol = std::make_shared<bool>(false);
    onModalLater([pbSawNewSol](QWidget* pModal) {
        auto* pDlg = qobject_cast<NewSolutionDialog*>(pModal);
        if (!pDlg) return false;
        *pbSawNewSol = true;
        pDlg->cancelButton()->click();
        return true;
    }, "new solution from the menu: the dialog showed up");
    emit pSolCombo->activated(2);
    pump(300);
    expect(*pbSawNewSol, "the solution menu's new-solution entry opens the new-solution dialog");
    // 20261024 ZJH ⑤ 生产态：「＋ 新建配方…」收起
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    expect(pRcpCombo->count() == 2, "run mode: B1, B2 and no new-recipe entry", QString::number(pRcpCombo->count()));
    return g_nFails;
}

// ============================================================================
// 20261028 ZJH P3-z 场景 p3z（终审规范轴补缺，设计 2026-10-28-quartz-p3-visual-system-design.md §2 §3 §4 §6）：
// ① 工具库类别行挂彩底方块图标（非空、互不相同、色块是类别色），工具行不再挂圆点；
// ② 顶栏运行态 chip：状态挂左边图标（在跑 circle-dot / 出错 circle-x / 停着 circle），字里没有 ● ○ ✕ ▾ …，接产线视图时右边挂 chevron-down 并真画出来；
// ③（20261111 ZJH S5：原「节点设置条每颗按钮都有图标与提示」随节点设置窗口删除）；④ SPC 限线标签画在右半边；⑤ 数值框套上主题后上 / 下钮的箭头还在（代理样式画），到下限那颗是禁用色，
//    悬停起凸起底、按下起主色底；⑥ 高分屏：控件库小图标、标定向导示意图按缩放比建位图
// ============================================================================
namespace {
// 20261028 ZJH 测选项用的数值框：initStyleOption 是受保护的，借子类拿一份与画时同口径的选项
class P3zSpinBox : public QSpinBox {
public:
    using QSpinBox::QSpinBox;   // 20261028 ZJH 沿用基类构造
    QStyleOptionSpinBox option() const {   // 20261028 ZJH 交回此刻的选项
        QStyleOptionSpinBox opt;   // 20261028 ZJH 空选项
        initStyleOption(&opt);     // 20261028 ZJH 按控件此刻的状态填
        return opt;                // 20261028 ZJH 交回
    }
};
}   // namespace

int scenarioSpecGapsP3z() {
    p3UseTempThemeSettings();                     // 20261028 ZJH 要切主题：设置先换到临时目录
    Theme::instance().apply(ThemeKind::Dark);     // 20261028 ZJH 装代理样式 + 全局样式表（子进程起来时还没有）
    pump(50);
    const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH 深色令牌
    // 20261028 ZJH 一块区域里接近给定颜色的像素有几个（抗锯齿差几级：容差 40、只认大半不透明的）
    const auto fnCount = [](const QImage& img, const QRect& rc, const QColor& c) {
        const QImage a = img.convertToFormat(QImage::Format_ARGB32);   // 20261028 ZJH 非预乘，好比颜色
        int n = 0;   // 20261028 ZJH 个数
        for (int y = qMax(0, rc.top()); y <= qMin(a.height() - 1, rc.bottom()); ++y)
            for (int x = qMax(0, rc.left()); x <= qMin(a.width() - 1, rc.right()); ++x) {
                const QColor p = a.pixelColor(x, y);
                if (p.alpha() >= 128 && qAbs(p.red() - c.red()) + qAbs(p.green() - c.green()) + qAbs(p.blue() - c.blue()) <= 40) ++n;
            }
        return n;   // 20261028 ZJH 交回个数
    };
    // 20261028 ZJH 逻辑矩形 → 抓图上的物理像素矩形
    const auto fnPhys = [](const QRect& rc, qreal dDpr) {
        return QRect(qRound(rc.left() * dDpr), qRound(rc.top() * dDpr), qRound(rc.width() * dDpr), qRound(rc.height() * dDpr));
    };
    // ---- ① 工具库类别图标 ----
    auto* pBox = new ToolBox();   // 20261028 ZJH 故意不释放（进程收尾一把杀）
    auto* pTree = pBox->findChild<QTreeWidget*>();   // 20261028 ZJH 里面那棵树
    expect(pTree && pTree->topLevelItemCount() >= 6, "the tool library lists its categories", pTree ? QString::number(pTree->topLevelItemCount()) : QStringLiteral("no tree"));
    if (pTree) {
        QSet<QString> setIconNames;   // 20261028 ZJH 见过的类别图标名
        bool bAllIcons = true;        // 20261028 ZJH 每个类别行都有图标
        bool bAllCatColour = true;    // 20261028 ZJH 每个图标里都有类别色
        bool bToolDots = false;       // 20261028 ZJH 有没有工具行还挂着圆点
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {   // 20261028 ZJH 逐个类别行
            QTreeWidgetItem* pCat = pTree->topLevelItem(i);
            const QIcon icon = pCat->icon(0);   // 20261028 ZJH 类别图标
            if (icon.isNull()) bAllIcons = false;
            setIconNames.insert(icon.name());
            // 20261028 ZJH 按第一个工具认是哪一类，取它的类别色
            const ToolCategory cat = pCat->childCount() > 0 ? ToolCatalog::info(pCat->child(0)->data(0, Qt::UserRole).toString()).category : ToolCategory::Other;
            const QColor colorCat = ToolCatalog::categoryColor(cat, t);   // 20261028 ZJH 类别色
            if (fnCount(icon.pixmap(QSize(16, 16)).toImage(), QRect(0, 0, 64, 64), colorCat) < 10) bAllCatColour = false;
            for (int k = 0; k < pCat->childCount(); ++k)   // 20261028 ZJH 工具行
                if (!pCat->child(k)->icon(0).isNull()) bToolDots = true;
        }
        expect(bAllIcons, "every tool library category row carries an icon");
        expect(setIconNames.size() == pTree->topLevelItemCount(), "the category icons are all different", QStringList(setIconNames.values()).join(QLatin1Char(',')));
        expect(bAllCatColour, "each category icon is filled with its category colour");
        expect(!bToolDots, "tool rows no longer carry a colour dot");
    }
    // ---- ② 顶栏运行态 chip ----
    auto* pBar = new TopBar();   // 20261028 ZJH 故意不释放
    pBar->resize(1600, 44);
    pBar->setRunControlAvailable(true);
    pBar->show();
    pump(50);
    auto* pChip = dynamic_cast<ElidedChip*>(pBar->runChipWidget());   // 20261028 ZJH 运行态 chip
    expect(pChip != nullptr, "the run chip exists");
    if (!pChip) return g_nFails;
    // 20261028 ZJH 字里有没有拿来当图标的字形
    const auto fnGlyphFree = [](const QString& s) {
        for (const QChar c : QStringLiteral("●○✕▾…◉"))
            if (s.contains(c)) return false;   // 20261028 ZJH 有：不干净
        return true;                            // 20261028 ZJH 没有
    };
    pBar->setRunning(true);   // 20261028 ZJH 没接产线视图：在跑
    pump(20);
    expect(pChip->chipIconName() == QString::fromLatin1(icons::kCircleDot) && fnGlyphFree(pBar->runChipText()) && pChip->chipTrailingIconName().isEmpty(),
           "running without a line view: circle-dot icon, no glyph in the text, no menu arrow", pBar->runChipText());
    pBar->setRunning(false);   // 20261028 ZJH 停着
    pump(20);
    expect(pChip->chipIconName() == QString::fromLatin1(icons::kCircle) && fnGlyphFree(pBar->runChipText()), "stopped: circle icon, no glyph", pBar->runChipText());
    LineViewInput in;   // 20261028 ZJH 接上产线视图
    in.eState = qv::LineState::Error;
    pBar->setLineView(lineViewOf(in));
    pump(20);
    expect(pChip->chipIconName() == QString::fromLatin1(icons::kError) && fnGlyphFree(pBar->runChipText()) && pBar->runChipText().contains(QStringLiteral("出错")),
           "line error: circle-x icon and the plain state text", pBar->runChipText());
    in.eState = qv::LineState::Running;
    pBar->setLineView(lineViewOf(in));
    pump(50);
    expect(pChip->chipIconName() == QString::fromLatin1(icons::kCircleDot) && pChip->chipTrailingIconName() == QString::fromLatin1(icons::kChevronDown)
               && fnGlyphFree(pBar->runChipText()), "line running: circle-dot icon, chevron-down trailing icon, glyph-free text", pBar->runChipText());
    {
        const QImage imgChip = pChip->grab().toImage();   // 20261028 ZJH 抓 chip
        const qreal dDpr = imgChip.devicePixelRatio();      // 20261028 ZJH 缩放比
        const int nW = imgChip.width();                     // 20261028 ZJH 物理宽
        // 20261028 ZJH 右边 20 逻辑 px 里画着次要色的下拉箭头；左边 22 逻辑 px 里画着 OK 绿的状态图标
        expect(fnCount(imgChip, QRect(nW - qRound(20 * dDpr), 0, qRound(20 * dDpr), imgChip.height()), t.colorTextDim) >= 3,
               "the chevron is actually drawn at the right end of the chip");
        expect(fnCount(imgChip, QRect(0, 0, qRound(22 * dDpr), imgChip.height()), t.colorOkText) >= 3, "the state icon is drawn in OK green at the left");
        expect(pChip->sizeHint().width() >= pChip->fontMetrics().horizontalAdvance(pChip->chipText()) + 2 * 14, "the chip's ideal width makes room for both icons",
               QString::number(pChip->sizeHint().width()));
    }
    // 20261028 ZJH P3-z1 评审次要 1 / 变异 y2：右边图标真的算进理想宽度（与摘掉右边图标时做差；原来那条「≥ 字宽 + 28」框和缩进就够，摘了也绿）
    {
        auto* pProbe = new ElidedChip();   // 20261028 ZJH 单独一颗（故意不释放）
        pProbe->setObjectName(QStringLiteral("chip"));                         // 20261028 ZJH 套顶栏 chip 的样式表（边框 + 内边距）
        pProbe->setChipIcon(QString::fromLatin1(icons::kCircleDot), IconTone::Ok);
        pProbe->setChipText(QStringLiteral("运行中 · 3 个工位在跑"));
        pProbe->show();
        pump(20);
        const int nNoTrail = pProbe->sizeHint().width();   // 20261028 ZJH 没有右边图标时的理想宽
        pProbe->setChipTrailingIcon(QString::fromLatin1(icons::kChevronDown), IconTone::Dim);
        const int nWithTrail = pProbe->sizeHint().width();   // 20261028 ZJH 有右边图标时的理想宽
        expect(nWithTrail - nNoTrail >= 16, "the trailing icon adds its own width to the chip's ideal width", QStringLiteral("%1 -> %2").arg(nNoTrail).arg(nWithTrail));
        // 20261028 ZJH P3-z1 评审重要 1：压到比理想宽窄 40 px——省略后的字 + 右边图标仍放得进内容区（原来按控件宽量、没扣边框内边距，右边图标压在字尾上）
        pProbe->resize(nWithTrail - 40, pProbe->sizeHint().height());
        pump(20);
        const int nTextRight = pProbe->contentsRect().left() + pProbe->margin() + pProbe->indent() + pProbe->fontMetrics().horizontalAdvance(pProbe->text());   // 20261028 ZJH 显示的字右缘
        expect(pProbe->text() != pProbe->chipText() && nTextRight + 16 <= pProbe->contentsRect().right() + 1,
               "a narrowed chip elides early enough that the trailing icon does not cover the text",
               QStringLiteral("text=%1 right=%2 contents=%3").arg(pProbe->text()).arg(nTextRight).arg(pProbe->contentsRect().right()));
        expect(pProbe->minimumSizeHint().width() >= pProbe->rect().width() - pProbe->contentsRect().width() + pProbe->indent()
                                                       + pProbe->fontMetrics().horizontalAdvance(QStringLiteral("…")) + 16,
               "the minimum width keeps the frame, the left icon, an ellipsis and the trailing icon", QString::number(pProbe->minimumSizeHint().width()));
        pProbe->hide();
    }
    // ---- ③ 每颗按钮有图标 + 提示 + 对象名（20261111 ZJH S5 评审 S2：原来钉节点设置条 NodeSetupBar 的七颗按钮，窗口撤了，规范轴移植到还在的调机图条）----
    {
        auto* pSetupStrip = new PreviewStrip();   // 20261111 ZJH 故意不释放
        pSetupStrip->setSetupBarEnabled(true);    // 20261111 ZJH 调机图条露面
        PreviewStrip::SetupBarState st;    // 20261111 ZJH 四颗按钮都能按（灰着时提示是原因，这里要看常态提示）
        st.strChip = QStringLiteral("调机图：a.png");
        st.bCanStep = true;
        st.bCanOpen = true;
        st.bCanLatest = true;
        pSetupStrip->setSetupBarState(st);
        pSetupStrip->setInstanceChoices({QStringLiteral("看 #1"), QStringLiteral("看 #2")}, 0);   // 20261111 ZJH 「看第几个」下拉露出
        int nBtns = 0;   // 20261111 ZJH 找到几颗按钮
        for (QToolButton* pB : pSetupStrip->findChildren<QToolButton*>()) {
            if (!pB->objectName().startsWith(QStringLiteral("setup"))) continue;   // 20261111 ZJH 只看调机图条上的四颗
            ++nBtns;
            expect(!pB->icon().isNull() && !pB->text().isEmpty(), "setup bar button: icon and text", pB->objectName());
            expect(!pB->toolTip().isEmpty(), "setup bar button: tooltip", pB->objectName());
        }
        expect(nBtns == 4, "the setup bar has its four buttons (prev / next / open / latest)", QString::number(nBtns));
        QComboBox* pPick = pSetupStrip->instancePick();   // 20261111 ZJH 「看第几个」
        expect(pPick != nullptr && pPick->objectName() == QStringLiteral("setupInstPick") && !pPick->toolTip().isEmpty() && pPick->count() == 2,
               "the which-one drop-down has an object name, a tooltip and its choices");
    }
    // ---- ④ SPC 限线标签在右半边 ----
    auto* pSpc = new SpcChart();   // 20261028 ZJH 故意不释放
    QVector<SpcPoint> vecPts;      // 20261028 ZJH 20 个点
    for (int i = 0; i < 20; ++i) {
        SpcPoint pt;
        pt.dValue = 10.0 + 0.1 * (i % 5);   // 20261028 ZJH 小幅波动
        vecPts.push_back(pt);
    }
    SpcLimits lim;   // 20261028 ZJH 控制限
    lim.bValid = true;
    lim.dCenter = 10.2;
    lim.dUclI = 10.6;
    lim.dLclI = 9.8;
    lim.dMrBar = 0.1;
    lim.dUclMr = 0.33;
    pSpc->setData(vecPts, lim, false);
    pSpc->setSpec(9.5, 11.0);   // 20261028 ZJH 规格限也画
    pSpc->resize(320, 140);
    pSpc->grab();               // 20261028 ZJH 画一遍（记下标签矩形）
    const QVector<QRectF>& vecLabels = pSpc->labelRects();   // 20261028 ZJH 五个标签
    expect(vecLabels.size() == 5, "the I chart draws five limit labels", QString::number(vecLabels.size()));
    bool bRight = !vecLabels.isEmpty();   // 20261028 ZJH 全在右半边
    for (const QRectF& rc : vecLabels)
        if (rc.left() < pSpc->width() / 2.0 || rc.right() > pSpc->width() + 1.0) bRight = false;
    expect(bRight, "every SPC limit label sits in the right half of the chart", vecLabels.isEmpty() ? QString() : QString::number(vecLabels.first().left()));
    // ---- ⑤ 数值框上 / 下钮 ----
    auto* pSpinHost = new QWidget();   // 20261028 ZJH 故意不释放
    auto* pSpinLay = new QVBoxLayout(pSpinHost);
    auto* pSpin = new P3zSpinBox(pSpinHost);
    pSpin->setRange(0, 10);
    pSpin->setValue(0);   // 20261028 ZJH 在下限：下钮禁用
    pSpinLay->addWidget(pSpin);
    pSpinHost->resize(160, 60);
    pSpinHost->show();
    pump(80);
    const QStyleOptionSpinBox optSpin = pSpin->option();   // 20261028 ZJH 此刻的选项
    const QRect rcUp = pSpin->style()->subControlRect(QStyle::CC_SpinBox, &optSpin, QStyle::SC_SpinBoxUp, pSpin);     // 20261028 ZJH 上钮
    const QRect rcDown = pSpin->style()->subControlRect(QStyle::CC_SpinBox, &optSpin, QStyle::SC_SpinBoxDown, pSpin);  // 20261028 ZJH 下钮
    expect(rcUp.isValid() && rcDown.isValid(), "the spin box has up and down buttons");
    // 20261028 ZJH 一块区域里比底色亮出一截的像素有几个（1 倍屏上 10 px 箭头线宽不到 1 px，像素全是与底的混色，按「比底亮」数）
    const auto fnBrighter = [](const QImage& img, const QRect& rc, const QColor& colorBg, int nMinDiff) {
        const QImage a = img.convertToFormat(QImage::Format_ARGB32);   // 20261028 ZJH 非预乘
        int n = 0;   // 20261028 ZJH 个数
        for (int y = qMax(0, rc.top()); y <= qMin(a.height() - 1, rc.bottom()); ++y)
            for (int x = qMax(0, rc.left()); x <= qMin(a.width() - 1, rc.right()); ++x) {
                const QColor p = a.pixelColor(x, y);
                if ((p.red() + p.green() + p.blue()) - (colorBg.red() + colorBg.green() + colorBg.blue()) >= nMinDiff) ++n;   // 20261028 ZJH 亮出一截
            }
        return n;   // 20261028 ZJH 交回个数
    };
    {
        const QImage imgSpin = pSpin->grab().toImage();   // 20261028 ZJH 抓整个数值框（控件自己画的那一路）
        const qreal dDpr = imgSpin.devicePixelRatio();
        const int nUpArrow = fnBrighter(imgSpin, fnPhys(rcUp, dDpr), t.colorSunken, 90);   // 20261028 ZJH 上钮里的箭头像素
        expect(nUpArrow >= 4, "after the theme is applied the real widget still draws its up arrow", QString::number(nUpArrow));
        // 20261028 ZJH 立体钮被盖掉：上钮里大半是数值框的凹陷底
        const QRect rcUpPhys = fnPhys(rcUp, dDpr);
        expect(fnCount(imgSpin, rcUpPhys, t.colorSunken) * 2 >= rcUpPhys.width() * rcUpPhys.height(), "the old bevel is painted over with the box background");
    }
    // 20261028 ZJH 悬停 / 按下：按同口径的选项直接让样式画（offscreen 里合成悬停事件不可靠）
    const auto fnRender = [pSpin](QStyleOptionSpinBox opt) {
        QImage img(pSpin->size() * 2, QImage::Format_ARGB32_Premultiplied);   // 20261028 ZJH 2 倍缩放比画
        img.setDevicePixelRatio(2.0);
        img.fill(Qt::transparent);
        QPainter p(&img);
        pSpin->style()->drawComplexControl(QStyle::CC_SpinBox, &opt, &p, pSpin);   // 20261028 ZJH 整个数值框
        p.end();
        return img;   // 20261028 ZJH 交回画好的图
    };
    // 20261028 ZJH 2 倍缩放比画一遍平时的样子：箭头线宽够了，颜色认得出——上钮次要色（代理样式画的）、到下限的下钮禁用色
    const QImage imgNormal2 = fnRender(optSpin);
    const int nUpDim = fnCount(imgNormal2, fnPhys(rcUp, 2.0), t.colorTextDim);          // 20261028 ZJH 上钮里次要色像素
    const int nDownFaint = fnCount(imgNormal2, fnPhys(rcDown, 2.0), t.colorTextFaint);  // 20261028 ZJH 下钮里禁用色像素
    const int nDownDim = fnCount(imgNormal2, fnPhys(rcDown, 2.0), t.colorTextDim);      // 20261028 ZJH 下钮里次要色像素（应没有）
    expect(nUpDim >= 4, "the up arrow is drawn by the proxy style in the dim text colour", QString::number(nUpDim));
    expect(nDownFaint >= 4 && nDownDim == 0, "the down button at the minimum draws a disabled arrow", QStringLiteral("%1 / %2").arg(nDownFaint).arg(nDownDim));
    QStyleOptionSpinBox optHover = optSpin;               // 20261028 ZJH 悬停在上钮
    optHover.activeSubControls = QStyle::SC_SpinBoxUp;
    optHover.state |= QStyle::State_MouseOver;
    const int nHover = fnCount(fnRender(optHover), fnPhys(rcUp, 2.0), t.colorRaised);   // 20261028 ZJH 上钮里凸起底像素
    expect(nHover * 3 >= fnPhys(rcUp, 2.0).width() * fnPhys(rcUp, 2.0).height(), "hovering the up button raises its background", QString::number(nHover));
    QStyleOptionSpinBox optPress = optHover;              // 20261028 ZJH 按着上钮
    optPress.state |= QStyle::State_Sunken;
    const int nPress = fnCount(fnRender(optPress), fnPhys(rcUp, 2.0), t.colorPrimary);   // 20261028 ZJH 上钮里主色底像素
    expect(nPress * 3 >= fnPhys(rcUp, 2.0).width() * fnPhys(rcUp, 2.0).height(), "pressing the up button fills it with the primary colour", QString::number(nPress));
    // ---- ⑥ 高分屏：按缩放比建位图 ----
    const QPixmap pmSketch = calibModeSketch(CalibWizardMode::Scale, t, 1.5);   // 20261028 ZJH 标定向导示意图
    expect(pmSketch.width() == 240 && qFuzzyCompare(pmSketch.devicePixelRatio(), 1.5), "the calibration mode sketch is built at the device pixel ratio",
           QString::number(pmSketch.width()));
    const QIcon iconKind = uiKindLibraryIcon(uiKinds().first(), 1.5);   // 20261028 ZJH 控件库小图标
    const QPixmap pmKind = iconKind.pixmap(QSize(18, 18), 1.5);
    expect(pmKind.width() >= 27, "the designer library icon is built at the device pixel ratio", QString::number(pmKind.width()));
    Theme::instance().apply(ThemeKind::Dark);   // 20261028 ZJH 收尾：主题留在深色
    return g_nFails;
}

// ============================================================================
// 20261029 ZJH 审核 A7-5 场景 checkcols：检查项表的列宽不再是 ResizeToContents——那种模式下每改一格表头就重量整列，
// 一件上百个检查项时主线程每 100 ms 整表重量一次（同 HistoryPanel 实测 200 行 15.6 s 的那条）。
// 改成：序号 / 实测 / 合格范围 / 判定四列 Interactive、「检查项」列吃剩余；填完量一次（只在行数 / 内容宽度变了时量）；
// 列宽照样按内容量出来，内容变宽时列跟着变宽
// ============================================================================
int scenarioCheckTableColumns() {
    auto* pChecks = new CheckItemTable();   // 20261029 ZJH 故意不释放（进程收尾一把杀）
    pChecks->resize(560, 400);
    pChecks->show();
    pump(50);
    auto* pTable = pChecks->findChild<QTableWidget*>();   // 20261029 ZJH 表格本体
    expect(pTable != nullptr, "the check table is found");
    if (!pTable) return g_nFails;   // 20261029 ZJH 找不到表做不下去
    QHeaderView* pHeader = pTable->horizontalHeader();   // 20261029 ZJH 横表头
    for (int c : {0, 2, 3, 4}) {   // 20261029 ZJH 四列内容定长的列
        expect(pHeader->sectionResizeMode(c) != QHeaderView::ResizeToContents, "a short column is not ResizeToContents (that re-measures the whole column on every cell write)",
               QString::number(c));
    }
    expect(pHeader->sectionResizeMode(1) == QHeaderView::Stretch, "the check item column takes the remaining width");
    // 20261029 ZJH 一件 200 个检查项（逐个检测 / 固定穴位那种），每轮实测值都变一点（每条记录逐格改字）
    const auto fnItems = [](int nRound, double dBase) {
        QVector<quartz::abi::CheckItem> vec;   // 20261029 ZJH 这一轮的检查项
        for (int i = 0; i < 200; ++i) {        // 20261029 ZJH 200 项
            quartz::abi::CheckItem ci;
            ci.strName = QStringLiteral("宽度%1").arg(i);
            ci.strSource = QStringLiteral("卡尺.width");
            ci.dValue = dBase + 0.001 * (i + nRound);   // 20261029 ZJH 每轮都不一样
            ci.dMin = 4.0;
            ci.dMax = dBase * 2.0;
            ci.bOk = true;
            vec.push_back(ci);
        }
        return vec;
    };
    QElapsedTimer tCost;   // 20261029 ZJH 10 轮重摆（相当于 10 Hz 刷一秒）的耗时
    tCost.start();
    for (int nRound = 0; nRound < 10; ++nRound) {   // 20261029 ZJH 10 轮
        pChecks->setContent(fnItems(nRound, 5.0), {});
        QCoreApplication::processEvents();   // 20261029 ZJH 让推迟的表头重摆跑掉（自动列宽在这里量）
    }
    const qint64 nCostMs = tCost.elapsed();
    std::printf("info 10 rebuilds of 200 check rows took %lld ms\n", static_cast<long long>(nCostMs));
    std::fflush(stdout);
    expect(nCostMs < 4000, "ten rebuilds of 200 rows stay well under the limit", QString::number(nCostMs));   // 20261029 ZJH 阈值放宽（Debug、离屏、机器忙也不偶发红）
    expect(pTable->rowCount() == 200, "200 rows shown", QString::number(pTable->rowCount()));
    // 20261029 ZJH 列宽照样按内容量出来：实测列不窄于最长的实测字
    const auto fnMaxText = [pTable](int nCol) {
        const QFontMetrics fm(pTable->font());   // 20261029 ZJH 表格字体
        int nMax = 0;                            // 20261029 ZJH 最宽的字
        for (int r = 0; r < pTable->rowCount(); ++r) {
            if (pTable->item(r, nCol)) nMax = std::max(nMax, fm.horizontalAdvance(pTable->item(r, nCol)->text()));
        }
        return nMax;
    };
    const int nW0 = pHeader->sectionSize(2);   // 20261029 ZJH 实测列此刻的宽
    expect(nW0 >= fnMaxText(2), "the value column is measured to its contents", QString::number(nW0) + QStringLiteral(" vs ") + QString::number(fnMaxText(2)));
    // 20261029 ZJH 实测值变宽（123456.xxx）：列跟着变宽（内容宽度变了就重量）
    pChecks->setContent(fnItems(0, 123456.0), {});
    QCoreApplication::processEvents();
    const int nW1 = pHeader->sectionSize(2);
    expect(nW1 > nW0 && nW1 >= fnMaxText(2), "a wider value widens the column", QString::number(nW0) + QStringLiteral(" -> ") + QString::number(nW1));
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261102 ZJH P3-3 / P3-4 场景 limitsheet（用户 11-01 现场走查第 10、11 条「判定入口难找」「上下限页不认试跑、不刷新」）：
//   S1 = 图像源（单张图片）→ 卡尺；调机态、选中卡尺——
//   ① 还没试跑也没产线记录：结果页签右键菜单里有「设上下限…」，点了不切页、顶栏说原因（先试跑一帧）；
//   ② 切到「上下限」页：空状态说「先点「试跑一帧」，或启动产线跑一轮」；
//   ③ 页开着点「试跑一帧」：不用切走再切回，表里就出了卡尺这一项（编辑器本地试跑的检查项代替产线记录）；
//   ④ 回工具流程页再点「设上下限…」：切到上下限页、选中卡尺这一行、直接进下限格编辑；表头下有「怎么改」的小字；
//   ⑤ 正在编辑时来了一条产线记录：不重建（不冲掉正在敲的格子）；编辑收了（Esc）再刷新，刷出方案里刚换的上限；
//   ⑥ 节流：半秒里来 5 条记录，最多刷一次；再过 1.2 秒最多两次
// ============================================================================
int scenarioLimitSheet(const QString& strRoot) {
    const QString strImg = strRoot + QStringLiteral("/bar.png");   // 20261102 ZJH 图像源读的图
    {
        HalconCpp::HImage img;                              // 20261102 ZJH 底图 640 × 512（卡尺缺省量测框在图内）
        img.GenImageConst("byte", 640, 512);                 // 20261102 ZJH 全 0
        img = img.ScaleImage(0.0, 30.0);                     // 20261102 ZJH 暗底 30
        HalconCpp::HRegion bar;                              // 20261102 ZJH 一条竖亮条（卡尺量它的宽度）
        bar.GenRectangle1(0.0, 300.0, 511.0, 339.0);         // 20261102 ZJH 列 300–339
        img = img.PaintRegion(bar, 220.0, "fill");           // 20261102 ZJH 涂亮
        img.WriteImage("png", 0, strImg.toStdString().c_str());   // 20261102 ZJH 写进临时根
    }
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺");   // 20261102 ZJH 节点名
    auto* pRig = new DesignUiRig();   // 20261102 ZJH 故意不释放（进程收尾一把杀）
    // 20261102 ZJH 台架：S1 的流程在建窗口与编辑器之前写进方案
    expect(pRig->setUp(true, strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261102 ZJH S1
        qv::FlowNode src;                       // 20261102 ZJH 图像源：单张图片（试跑不要相机）
        src.strName = kSrc;                                                  // 20261102 ZJH 节点名
        src.strType = QStringLiteral("ImageSource");                         // 20261102 ZJH 类型
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));    // 20261102 ZJH 来源：单张图片
        src.params.set(QStringLiteral("imageFile"), strImg);                 // 20261102 ZJH 读这张图
        qv::FlowNode cal;                       // 20261102 ZJH 卡尺：结果是 px、有上下限
        cal.strName = kCal;                                                  // 20261102 ZJH 节点名
        cal.strType = QStringLiteral("Caliper");                             // 20261102 ZJH 类型
        st.flow.nodes << src << cal;                                         // 20261102 ZJH 两个节点
        st.flow.edges << qv::FlowEdge{kSrc, kCal};   // 20261102 ZJH 图像源 → 卡尺
    }), "rig set up");
    RunWindow* pWin = pRig->pWin.get();             // 20261102 ZJH 运行画面
    FlowEditController* pEd = pRig->pEditor.get();  // 20261102 ZJH 编辑器
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261102 ZJH 工程师：能进调机态、能改参数
    AppSettings::setAutoRunOnChange(false);                                   // 20261102 ZJH 改参不自动重跑：试跑只由场景发起
    AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261102 ZJH 调机态
    pump(400);                                                                // 20261102 ZJH 摆好
    // 20261102 ZJH 等条件成立（最多 nMs 毫秒）
    const auto fnUntil = [](const std::function<bool()>& fn, int nMs) {
        QElapsedTimer t;                                   // 20261102 ZJH 计时
        t.start();                                         // 20261102 ZJH 开始计
        while (!fn() && t.elapsed() < nMs) pump(50);       // 20261102 ZJH 推事件循环
        return fn();                                       // 20261102 ZJH 最后再问一次
    };
    auto* pView = qobject_cast<ToolFlowView*>(pEd->toolFlowWidget());   // 20261102 ZJH 工具流程区（页签：工具流程 / 配方参数和结果 / 上下限；20261103 ZJH S1a：「图像源 · 图集」页签去掉了）
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();                  // 20261102 ZJH 上下限总表
    auto* pTable = pSheet ? pSheet->findChild<QTableWidget*>() : nullptr;   // 20261102 ZJH 总表里的表格
    ToolWorkspace* pWs = pEd->toolWorkspace();                           // 20261102 ZJH 工具面板
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());     // 20261102 ZJH 编辑器顶栏（提示、试跑一帧）
    // 20261102 ZJH 工具流程区的页签条（20261103 ZJH S1b：「上下限」页签撤了——上下限总表在步骤条「判定」那一页，中间那一格换成它；回工作区 = 在工具流程上点一个工具）
    StepBar* pSteps = pWin->stepBar();                                   // 20261103 ZJH S1b：步骤条
    expect(pView && pSheet && pTable && pWs && pBar && pSteps, "tool flow, limit sheet, workspace, editor bar and step bar found");   // 20261102 ZJH 部件都在
    if (!pView || !pSheet || !pTable || !pWs || !pBar || !pSteps) return g_nFails;   // 20261102 ZJH 缺一样做不下去
    // 20261102 ZJH 编辑器与左栏都在 S1
    expect(pEd->currentStation() == QStringLiteral("S1") && pWin->currentStation() == QStringLiteral("S1"), "editor and window on S1",
           pEd->currentStation() + QStringLiteral(" / ") + pWin->currentStation());
    pEd->focusNode(QStringLiteral("S1"), kCal);   // 20261102 ZJH 选中卡尺
    pump(150);                                    // 20261102 ZJH 工作区跟上
    // 20261102 ZJH ① 还没有任何结果：右键菜单有「设上下限…」；点了不切页、顶栏说原因
    const QStringList lstMenu = pWs->targetMenuTexts(QStringLiteral("value"));   // 20261102 ZJH 「量测值」页签的右键菜单
    expect(lstMenu.contains(QStringLiteral("设上下限…")), "the result tab menu offers set limits", lstMenu.join(QLatin1Char('|')));   // 20261102 ZJH 菜单里有这一项
    expect(pWs->requestLimits(QStringLiteral("value")), "set limits clicked");   // 20261102 ZJH 点它
    pump(200);   // 20261102 ZJH 走到运行画面
    expect(!pSheet->isVisible() && pWin->shownStepPage() == nullptr && pWs->isVisible(), "no row yet: the workspace stays");   // 20261102 ZJH 没有这一项：不切页（20261103 ZJH S1b：中间仍是工作区）
    // 20261102 ZJH 顶栏说原因与下一步
    expect(pBar->hintText().contains(QStringLiteral("试跑一帧")), "the top bar says why there is nothing to set and what to do", pBar->hintText());
    // 20261102 ZJH ② 切到上下限页：空状态说先试跑一帧或开线
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step");   // 20261102 ZJH 切过去（20261103 ZJH S1b：点步骤条「判定」）
    pump(100);                                                               // 20261103 ZJH 摆好
    expect(pSheet->isVisible() && pWin->shownStepPage() == pWin->judgeStepPage() && !pWs->isVisible(), "limit page shown in the middle cell");   // 20261103 ZJH 中间那一格换成判定页
    pump(100);                                                                    // 20261102 ZJH 摆好
    auto* pEmpty = pSheet->findChild<EmptyState*>();   // 20261102 ZJH 总表的空状态
    // 20261102 ZJH 空状态的下一步说「试跑一帧 / 开线」
    // 20261112 ZJH 评审建议 7：没有调机图（相机来源）时试跑一帧不跑——空状态的说法补上走得通的做法（仍以「试跑一帧 / 开线」为主）
    expect(pEmpty && pEmpty->isVisible() && pEmpty->description().startsWith(QStringLiteral("先点「试跑一帧」")) && pEmpty->description().contains(QStringLiteral("用最新一帧")) && pEmpty->description().endsWith(QStringLiteral("或启动产线跑一轮")),
           "the empty state says run one trial frame or run the line", pEmpty ? pEmpty->description() : QString());
    // 20261102 ZJH ③ 页开着点「试跑一帧」：表自己出来（认试跑、开着跟着刷新）
    emit pBar->trialRunClicked();   // 20261102 ZJH 顶栏「试跑一帧」
    // 20261102 ZJH 不切页就等到表里有行（试跑回来 + 1 秒节流之内）
    expect(fnUntil([&] { return pTable->isVisible() && pTable->rowCount() > 0; }, 20000), "after a trial run the open sheet fills with its check items, no page switch needed",
           pBar->hintText());
    int nRow = -1;   // 20261102 ZJH 卡尺「宽度」那一行
    for (int i = 0; i < pTable->rowCount(); ++i) {   // 20261102 ZJH 逐行找
        if (pSheet->rowText(i).contains(kCal) && pSheet->rowText(i).contains(QStringLiteral("宽度"))) nRow = i;   // 20261102 ZJH 找到
    }
    expect(nRow >= 0, "the caliper width row comes from the trial run", pSheet->rowText(0));   // 20261102 ZJH 那一项是试跑给的
    // 20261102 ZJH ④ 回工具流程页，点「设上下限…」：切过来、选中这一行、进下限格编辑
    expect(pView->clickNode(kCal), "click the caliper on the tool flow");   // 20261102 ZJH 回「工具流程」页（20261103 ZJH S1b：在工具流程上点卡尺 = 中间换回工作区）
    pump(150);                   // 20261102 ZJH 切好
    expect(!pSheet->isVisible() && pWin->shownStepPage() == nullptr && pWs->isVisible(), "back on the workspace");   // 20261102 ZJH 总表藏了
    expect(pWs->requestLimits(QStringLiteral("value")), "set limits clicked again");   // 20261102 ZJH 再点「设上下限…」
    pump(250);   // 20261102 ZJH 切页、重建、选中、开输入框
    // 20261102 ZJH 切到总表、选中卡尺这一行、下限格开着输入框
    expect(pSheet->isVisible() && pWin->shownStepPage() == pWin->judgeStepPage() && pSheet->currentRow() == nRow && pSheet->currentColumn() == 1 && pSheet->editing(),
           "the limit page opens on the caliper row with the lower limit cell being edited",
           QStringLiteral("visible=%1 row=%2/%3 col=%4 editing=%5").arg(pSheet->isVisible()).arg(pSheet->currentRow()).arg(nRow).arg(pSheet->currentColumn()).arg(pSheet->editing()));
    // 20261102 ZJH 表头下那行小字
    expect(pSheet->editHintText() == QStringLiteral("双击下限 / 上限格子输入，回车生效"), "a small line under the header says how to edit", pSheet->editHintText());
    // 20261102 ZJH ⑤ 正在编辑时来了一条产线记录：不重建；Esc 收了编辑再刷新（刷出方案里悄悄换掉的上限）
    int nRuns = 0;   // 20261102 ZJH 喂过几条记录
    // 20261102 ZJH 喂一条 S1 的产线记录（卡尺「宽度」一项）
    const auto fnRecord = [pWin, &nRuns, kCal](double dValue) {
        auto pPack = std::make_shared<qv::DisplayPack>();   // 20261102 ZJH 显示包
        quartz::abi::CheckItem ci;                           // 20261102 ZJH 卡尺「宽度」
        ci.strNode = kCal;                                   // 20261102 ZJH 节点
        ci.strName = QStringLiteral("宽度");                 // 20261102 ZJH 项名（同卡尺算子）
        ci.strSource = kCal + QStringLiteral(".value");      // 20261102 ZJH 来源「节点.字段」
        ci.dValue = dValue;                                  // 20261102 ZJH 实测
        ci.strUnit = QStringLiteral("px");                   // 20261102 ZJH 单位
        ci.bOk = true;                                       // 20261102 ZJH 合格
        pPack->items << ci;                                  // 20261102 ZJH 收进显示包
        pPack->bOk = true;                                   // 20261102 ZJH 工位合格
        RecordView rv;                       // 20261102 ZJH 一条记录（不带帧：只更新判定与缓存）
        rv.strStation = QStringLiteral("S1");                // 20261102 ZJH 工位
        rv.nRunSeq = static_cast<quint64>(++nRuns);          // 20261102 ZJH 运行序号
        rv.bOk = true;                                       // 20261102 ZJH 判定合格
        rv.bEngineOk = true;                                 // 20261102 ZJH 引擎全过
        rv.bHasFrame = true;                                 // 20261102 ZJH 这一轮有帧（只是没带像素）
        rv.pDisplay = pPack;                                 // 20261102 ZJH 显示包
        StationCounters c;                   // 20261102 ZJH 计数
        c.nRuns = static_cast<quint64>(nRuns);               // 20261102 ZJH 轮数
        c.nPass = static_cast<quint64>(nRuns);               // 20261102 ZJH 合格数
        pWin->onFlushed(QStringLiteral("S1"), rv, c);   // 20261102 ZJH 与节流器推来同一条路
    };
    const int nFills0 = pSheet->fillCount();   // 20261102 ZJH 此刻刷过几回
    if (qv::StationDef* pSt = pRig->sol.station(QStringLiteral("S1"))) {   // 20261102 ZJH 方案里悄悄换上限（不发信号：只能靠刷新看见）
        if (qv::FlowNode* pN = pSt->flow.node(kCal)) pN->params.set(QStringLiteral("max"), 42.0);   // 20261102 ZJH 卡尺上限 42
    }
    fnRecord(40.0);   // 20261102 ZJH 来一条记录
    pump(1500);       // 20261102 ZJH 过了节流的 1 秒
    // 20261102 ZJH 输入框还开着、表没重建
    expect(pSheet->editing() && pSheet->fillCount() == nFills0, "a record while editing does not rebuild the sheet under the editor",
           QStringLiteral("editing=%1 fills=%2/%3").arg(pSheet->editing()).arg(pSheet->fillCount()).arg(nFills0));
    QLineEdit* pEditor = pTable->viewport()->findChild<QLineEdit*>();   // 20261102 ZJH 格子的输入框
    if (pEditor) {   // 20261102 ZJH 按 Esc 收掉编辑（不提交）
        QKeyEvent ev(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);   // 20261102 ZJH Esc
        QCoreApplication::sendEvent(pEditor, &ev);                         // 20261102 ZJH 交给输入框（委托的事件过滤器收掉编辑）
    }
    // 20261102 ZJH 收了编辑之后刷新补上
    expect(fnUntil([&] { return !pSheet->editing() && pSheet->fillCount() > nFills0; }, 3000), "once editing ends the record brings a refresh",
           QStringLiteral("editing=%1 fills=%2/%3").arg(pSheet->editing()).arg(pSheet->fillCount()).arg(nFills0));
    // 20261102 ZJH 刷出了方案里换掉的上限
    expect(nRow < pTable->rowCount() && pSheet->cellText(nRow, 3).startsWith(QStringLiteral("42")), "the refreshed sheet shows the new upper limit",
           pSheet->cellText(nRow, 3));
    // 20261102 ZJH ⑥ 节流：最多 1 秒刷一次
    pump(1100);                                  // 20261102 ZJH 离上次刷新超过 1 秒
    const int nFills1 = pSheet->fillCount();     // 20261102 ZJH 此刻刷过几回
    for (int i = 0; i < 5; ++i) {                // 20261102 ZJH 半秒里来 5 条
        fnRecord(40.0 + i);                      // 20261102 ZJH 一条
        pump(100);                               // 20261102 ZJH 隔 0.1 秒
    }
    expect(pSheet->fillCount() - nFills1 <= 1, "five records within half a second refresh at most once", QString::number(pSheet->fillCount() - nFills1));   // 20261102 ZJH 最多一次
    pump(1200);   // 20261102 ZJH 再等过一个节流周期
    // 20261102 ZJH 尾巴那一次补上，总共不超过两次
    expect(pSheet->fillCount() - nFills1 >= 1 && pSheet->fillCount() - nFills1 <= 2, "and at most twice after another second", QString::number(pSheet->fillCount() - nFills1));
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261102 ZJH 回生产态收尾
    pump(100);                                         // 20261102 ZJH 摆好
    return g_nFails;   // 20261102 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261104 ZJH P1 评审第 2 条场景 judgesource（步骤条「判定」与别的步同源）：调机态里人试跑过，判定那一步与上下限总表就认试跑的检查项（它更新）；
// 没试跑过才认产线最近一条。S1 = 图像源（单张图片）→ 卡尺——
//   ① 进调机前（生产态）来一条产线记录：卡尺「宽度」没过；
//   ② 进调机态：判定那一步标黄「1 项没过」（还没试跑：认产线那一条）；
//   ③ 改限（卡尺上下限放宽到 1–1000，走工作区改值那一路）、再试跑一帧：卡尺量出约 40 px、全过——测量那一步做完、判定那一步也做完「N 项」（不再按旧产线记录报没过）；
//   ④ 点「判定」：总表里有卡尺「宽度」那一行，项数与判定那一步写的一样（总表与步骤条同一个取数函数）
// ============================================================================
int scenarioJudgeSource(const QString& strRoot) {
    const QString strImg = strRoot + QStringLiteral("/bar.png");   // 20261104 ZJH 图像源读的图（同 limitsheet：暗底一条竖亮条）
    {
        HalconCpp::HImage img;                              // 20261104 ZJH 底图 640 × 512（卡尺缺省量测框在图内）
        img.GenImageConst("byte", 640, 512);                 // 20261104 ZJH 全 0
        img = img.ScaleImage(0.0, 30.0);                     // 20261104 ZJH 暗底 30
        HalconCpp::HRegion bar;                              // 20261104 ZJH 一条竖亮条（卡尺量它的宽度）
        bar.GenRectangle1(0.0, 300.0, 511.0, 339.0);         // 20261104 ZJH 列 300–339
        img = img.PaintRegion(bar, 220.0, "fill");           // 20261104 ZJH 涂亮
        img.WriteImage("png", 0, strImg.toStdString().c_str());   // 20261104 ZJH 写进临时根
    }
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺");   // 20261104 ZJH 节点名
    auto* pRig = new DesignUiRig();   // 20261104 ZJH 故意不释放（进程收尾一把杀）
    // 20261104 ZJH 台架：S1 的流程在建窗口与编辑器之前写进方案
    expect(pRig->setUp(true, strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261104 ZJH S1
        qv::FlowNode src;                       // 20261104 ZJH 图像源：单张图片（试跑不要相机）
        src.strName = kSrc;                                                  // 20261104 ZJH 节点名
        src.strType = QStringLiteral("ImageSource");                         // 20261104 ZJH 类型
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));    // 20261104 ZJH 来源：单张图片
        src.params.set(QStringLiteral("imageFile"), strImg);                 // 20261104 ZJH 读这张图
        qv::FlowNode cal;                       // 20261104 ZJH 卡尺：结果是 px、有上下限
        cal.strName = kCal;                                                  // 20261104 ZJH 节点名
        cal.strType = QStringLiteral("Caliper");                             // 20261104 ZJH 类型
        st.flow.nodes << src << cal;                                         // 20261104 ZJH 两个节点
        st.flow.edges << qv::FlowEdge{kSrc, kCal};   // 20261104 ZJH 图像源 → 卡尺
    }), "rig set up");
    RunWindow* pWin = pRig->pWin.get();             // 20261104 ZJH 运行画面
    FlowEditController* pEd = pRig->pEditor.get();  // 20261104 ZJH 编辑器
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261104 ZJH 工程师：能进调机态、能改参数
    AppSettings::setAutoRunOnChange(false);                                   // 20261104 ZJH 改参不自动重跑：试跑只由场景发起
    // 20261104 ZJH 等条件成立（最多 nMs 毫秒）
    const auto fnUntil = [](const std::function<bool()>& fn, int nMs) {
        QElapsedTimer t;                                   // 20261104 ZJH 计时
        t.start();                                         // 20261104 ZJH 开始计
        while (!fn() && t.elapsed() < nMs) pump(50);       // 20261104 ZJH 推事件循环
        return fn();                                       // 20261104 ZJH 最后再问一次
    };
    // 20261104 ZJH ① 生产态：S1 来一条产线记录——卡尺「宽度」10 px、没过（与节流器推来同一条路）
    {
        auto pPack = std::make_shared<qv::DisplayPack>();   // 20261104 ZJH 显示包
        quartz::abi::CheckItem ci;                           // 20261104 ZJH 卡尺「宽度」
        ci.strNode = kCal;                                   // 20261104 ZJH 节点
        ci.strName = QStringLiteral("宽度");                 // 20261104 ZJH 项名（同卡尺算子）
        ci.strSource = kCal + QStringLiteral(".value");      // 20261104 ZJH 来源「节点.字段」
        ci.dValue = 10.0;                                    // 20261104 ZJH 实测
        ci.strUnit = QStringLiteral("px");                   // 20261104 ZJH 单位
        ci.bOk = false;                                      // 20261104 ZJH 没过
        pPack->items << ci;                                  // 20261104 ZJH 收进显示包
        // 20261104 ZJH P3 评审第 4 条：再一项没量出来（NaN，检查项照例判不合格）——总表判定列写「缺值」，步骤条不能把它算成「没过」
        quartz::abi::CheckItem ciMiss = ci;                  // 20261104 ZJH 同节点同来源、另一个名字（总表另起一行）
        ciMiss.strName = QStringLiteral("宽度2");            // 20261104 ZJH 项名
        ciMiss.dValue = std::numeric_limits<double>::quiet_NaN();   // 20261104 ZJH 没量出来
        ciMiss.bOk = false;                                  // 20261104 ZJH NaN 一律判不合格
        pPack->items << ciMiss;                              // 20261104 ZJH 收进显示包
        pPack->bOk = false;                                  // 20261104 ZJH 工位不合格
        RecordView rv;                       // 20261104 ZJH 一条记录（不带帧：只更新判定与缓存）
        rv.strStation = QStringLiteral("S1");                // 20261104 ZJH 工位
        rv.nRunSeq = 1;                                      // 20261104 ZJH 运行序号
        rv.bOk = false;                                      // 20261104 ZJH 判定不合格
        rv.bEngineOk = true;                                 // 20261104 ZJH 引擎跑通
        rv.bHasFrame = true;                                 // 20261104 ZJH 这一轮有帧（只是没带像素）
        rv.pDisplay = pPack;                                 // 20261104 ZJH 显示包
        StationCounters c;                   // 20261104 ZJH 计数
        c.nRuns = 1;                                         // 20261104 ZJH 一轮
        c.nNotOk = 1;                                        // 20261104 ZJH 一件不合格
        pWin->onFlushed(QStringLiteral("S1"), rv, c);        // 20261104 ZJH 与节流器推来同一条路
    }
    pump(100);
    // 20261104 ZJH ② 进调机态：判定那一步认产线那一条（还没试跑）——标黄「1 项没过」
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261104 ZJH 调机态
    pump(400);                                            // 20261104 ZJH 摆好
    StepBar* pSteps = pWin->stepBar();                                   // 20261104 ZJH 步骤条
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());     // 20261104 ZJH 编辑器顶栏（试跑一帧）
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();                  // 20261104 ZJH 上下限总表
    expect(pSteps && pBar && pSheet, "step bar, editor bar and limit sheet found");
    if (!pSteps || !pBar || !pSheet) return g_nFails;   // 20261104 ZJH 缺一样做不下去
    const auto fnStep = [pSteps](InspectStep e) { return pSteps->steps().value(static_cast<int>(e)); };   // 20261104 ZJH 取一步（拷贝）
    // 20261104 ZJH P3 评审第 4 条：与总表判定列同一口径——NG 的那一项算没过，NaN 那一项是缺值（另说一句，不算没过）
    expect(fnStep(InspectStep::Judge).state == InspectStepState::Warn && fnStep(InspectStep::Judge).strWhy == QStringLiteral("1 项没过，1 项缺值"),
           "before any trial the judge step follows the production record (1 item failed, 1 missing)", fnStep(InspectStep::Judge).strWhy);
    // 20261104 ZJH ③ 改限：卡尺上下限放宽到 1–1000（工作区改值那一路：校验、写方案、可撤销）
    QString strWhy;   // 20261104 ZJH 写不进的原因
    expect(pEd->setParamValue(kCal, QStringLiteral("min"), 1.0, &strWhy) && pEd->setParamValue(kCal, QStringLiteral("max"), 1000.0, &strWhy),
           "the caliper limits are widened to 1-1000", strWhy);
    pump(200);
    expect(fnStep(InspectStep::Judge).state == InspectStepState::Warn, "a limit change alone does not make the old record pass (it was judged then)",
           fnStep(InspectStep::Judge).strWhy);
    // 20261104 ZJH 再试跑一帧（顶栏「试跑一帧」）：等相机那一步做完 = 试跑回来了（图像源取到图）
    emit pBar->trialRunClicked();
    expect(fnUntil([&] { return fnStep(InspectStep::Camera).state == InspectStepState::Done && pBar->trialRunEnabled(); }, 20000),
           "the trial run comes back (camera step done)", pBar->hintText());
    pump(300);   // 20261104 ZJH 试跑完的刷新（总表 1 秒节流之内不用等：步骤条当场重算）
    for (const quartz::abi::CheckItem& ci : pEd->trialCheckItems(QStringLiteral("S1"))) {   // 20261104 ZJH 记一笔试跑出的检查项（不过时好查）
        std::printf("info trial item %s %s = %g ok=%d\n", qPrintable(ci.strNode), qPrintable(ci.strName), ci.dValue, ci.bOk ? 1 : 0);
    }
    expect(fnStep(InspectStep::Measure).state == InspectStepState::Done && fnStep(InspectStep::Measure).strWhy == kCal,
           "the measure step is done with the caliper (from the trial)", fnStep(InspectStep::Measure).strWhy);
    const InspectStepInfo sJudge = fnStep(InspectStep::Judge);   // 20261104 ZJH 判定那一步（拷贝）
    expect(sJudge.state == InspectStepState::Done && sJudge.strWhy.endsWith(QStringLiteral(" 项")),
           "after the trial passes the judge step is done too (the trial is newer than the production record)", sJudge.strWhy);
    // 20261104 ZJH ④ 点「判定」：总表里有卡尺「宽度」那一行，项数与判定那一步写的一样
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step");
    pump(200);
    auto* pTable = pSheet->findChild<QTableWidget*>();   // 20261104 ZJH 总表里的表格
    expect(pSheet->isVisible() && pWin->shownStepPage() == pWin->judgeStepPage() && pTable && pSheet->hasRowsFor(kCal), "the judge page shows the caliper rows");
    int nWidthRow = -1;   // 20261104 ZJH 卡尺「宽度」那一行
    for (int i = 0; pTable && i < pTable->rowCount(); ++i) {   // 20261104 ZJH 逐行找
        if (pSheet->rowText(i).contains(kCal) && pSheet->rowText(i).contains(QStringLiteral("宽度"))) nWidthRow = i;   // 20261104 ZJH 找到
    }
    expect(nWidthRow >= 0, "the caliper width row is in the sheet", pTable && pTable->rowCount() > 0 ? pSheet->rowText(0) : QString());
    expect(pTable && sJudge.strWhy == QStringLiteral("%1 项").arg(pTable->rowCount()), "the sheet has as many rows as the judge step says (same source)",
           sJudge.strWhy + QStringLiteral(" / rows ") + (pTable ? QString::number(pTable->rowCount()) : QString()));
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261104 ZJH 回生产态收尾
    pump(100);                                         // 20261104 ZJH 摆好
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// 20261104 ZJH P3d：两个判定页场景共用——在临时根写一张暗底竖亮条的图（卡尺量它的宽度约 40 px），交回路径
QString p3dWriteBarImage(const QString& strRoot) {
    const QString strImg = strRoot + QStringLiteral("/bar.png");   // 20261104 ZJH 图像源读的图（同 limitsheet）
    HalconCpp::HImage img;                                          // 20261104 ZJH 底图 640 × 512（卡尺缺省量测框在图内）
    img.GenImageConst("byte", 640, 512);                            // 20261104 ZJH 全 0
    img = img.ScaleImage(0.0, 30.0);                                // 20261104 ZJH 暗底 30
    HalconCpp::HRegion bar;                                         // 20261104 ZJH 一条竖亮条
    bar.GenRectangle1(0.0, 300.0, 511.0, 339.0);                    // 20261104 ZJH 列 300–339
    img = img.PaintRegion(bar, 220.0, "fill");                      // 20261104 ZJH 涂亮
    img.WriteImage("png", 0, strImg.toStdString().c_str());         // 20261104 ZJH 写进临时根
    return strImg;                                                  // 20261104 ZJH 交回路径
}

// 20261104 ZJH P3d：等条件成立（最多 nMs 毫秒，推着事件循环）
bool p3dUntil(const std::function<bool()>& fn, int nMs) {
    QElapsedTimer t;                                   // 20261104 ZJH 计时
    t.start();                                         // 20261104 ZJH 开始计
    while (!fn() && t.elapsed() < nMs) pump(50);       // 20261104 ZJH 推事件循环
    return fn();                                       // 20261104 ZJH 最后再问一次
}

// 20261104 ZJH P3d：控件在祖先 pAnc 里的矩形（量上下关系）
QRect p3dRectIn(QWidget* w, QWidget* pAnc) {
    if (!w || !pAnc) return QRect();                               // 20261104 ZJH 缺一个：空矩形
    return QRect(w->mapTo(pAnc, QPoint(0, 0)), w->size());         // 20261104 ZJH 左上角映射到祖先 + 自己的尺寸
}

// 20261104 ZJH P3d：总表里检查项格同时含 strA、strB 的那一行（没有 = -1）
int p3dRowOf(LimitSheetPanel* pSheet, const QString& strA, const QString& strB) {
    auto* pTable = pSheet ? pSheet->findChild<QTableWidget*>() : nullptr;   // 20261104 ZJH 总表里的表格
    for (int i = 0; pTable && i < pTable->rowCount(); ++i) {                // 20261104 ZJH 逐行找
        if (pSheet->rowText(i).contains(strA) && pSheet->rowText(i).contains(strB)) return i;   // 20261104 ZJH 找到
    }
    return -1;   // 20261104 ZJH 没有
}

// ============================================================================
// 20261104 ZJH P3d 场景 judgepage（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P3「判定」，原型 judgePage）：
//   S1 = 图像源（单张图片）→ 卡尺（上限 10：量出约 40 px 判 NG）→ 判定（判定类工具）——
//   ① 点步骤条「判定」：中间那一格 (1,3,7,7) 摆判定页、工作区摘下；页里图在上（本页自己的图，不是工具页那张预览图）、上下限总表在下；
//      窗口最小 ≤ 1600 × 900；从步骤条进的：标题条不露「工具页」、右栏上块写「判定这一页没有工具参数」
//   ② 还没试跑、图集统计里有卡尺「宽度」：表里这一行判定格「缺值」（琥珀）
//   ③ 试跑一帧：判定格变「NG」（红）；图上是这一轮的叠加（显示包就是试跑那一份）、底图是调机图（640 × 512）
//   ④ 上限放宽到 1000（只改限不重跑：还是上一轮判的 NG），再试跑：判定格变「OK」（绿）
//   ⑤ 在工具流程上点「判定」工具：还是判定页（中间那一格不换、网格不叠），标题条露「工具页」、右栏上块回到工具参数、步骤条亮判定
//   ⑥ 点「工具页」：中间换成这个判定工具的工作区（功能一个不少），左上「‹ 判定」回判定页
//   ⑦ 点卡尺：换回工作区；在「最近一次」点判定那一行：又开判定页；再点步骤条「判定」：改成步骤条进的样子（不露「工具页」）
// ============================================================================
int scenarioJudgePage(const QString& strRoot) {
    const QString strImg = p3dWriteBarImage(strRoot);   // 20261104 ZJH 调机图
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺"), kJudge = QStringLiteral("判定");   // 20261104 ZJH 节点名
    const QString kCalc = QStringLiteral("计算");       // 20261104 ZJH P3 评审第 8 条：计算节点
    auto* pRig = new DesignUiRig();   // 20261104 ZJH 故意不释放（进程收尾一把杀）
    // 20261104 ZJH 台架：S1 的流程在建窗口与编辑器之前写进方案
    expect(pRig->setUp(true, strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261104 ZJH S1
        qv::FlowNode src;                       // 20261104 ZJH 图像源：单张图片（试跑不要相机）
        src.strName = kSrc;                                                  // 20261104 ZJH 节点名
        src.strType = QStringLiteral("ImageSource");                         // 20261104 ZJH 类型
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));    // 20261104 ZJH 来源：单张图片
        src.params.set(QStringLiteral("imageFile"), strImg);                 // 20261104 ZJH 读这张图
        qv::FlowNode cal;                       // 20261104 ZJH 卡尺：上限 10（量出约 40 px：NG）
        cal.strName = kCal;                                                  // 20261104 ZJH 节点名
        cal.strType = QStringLiteral("Caliper");                             // 20261104 ZJH 类型
        cal.params.set(QStringLiteral("max"), 10.0);                         // 20261104 ZJH 上限 10
        qv::FlowNode judge;                     // 20261104 ZJH 判定：判定类工具（选中它也开判定页）
        judge.strName = kJudge;                                              // 20261104 ZJH 节点名
        judge.strType = QStringLiteral("Judge");                             // 20261104 ZJH 类型
        // 20261104 ZJH P3 评审第 11 条：一条规则（卡尺宽度 0–1000）——它的项进总表（限值键 rule1Min / rule1Max）
        judge.params.set(QStringLiteral("rule1Left"), kCal + QStringLiteral(".value"));   // 20261104 ZJH 左字段：卡尺的值
        judge.params.set(QStringLiteral("rule1Min"), 0.0);                                // 20261104 ZJH 下限
        judge.params.set(QStringLiteral("rule1Max"), 1000.0);                             // 20261104 ZJH 上限
        judge.params.set(QStringLiteral("rule1Name"), QStringLiteral("宽度复核"));       // 20261104 ZJH 显示名
        // 20261104 ZJH P3 评审第 8 条：计算节点（判定类，但选中它进它的工作区，不开判定页）——一条规则，它的项也进总表（限值在 rules 原文）
        qv::FlowNode calc;
        calc.strName = kCalc;                                                // 20261104 ZJH 节点名
        calc.strType = QStringLiteral("Calc");                               // 20261104 ZJH 类型
        calc.params.set(QStringLiteral("rules"), QStringLiteral(R"js([{"name": "间距", "expr": "{%1.value}", "min": 0, "max": 1000}])js").arg(kCal));   // 20261104 ZJH 一条规则
        st.flow.nodes << src << cal << judge << calc;                        // 20261104 ZJH 四个节点
        st.flow.edges << qv::FlowEdge{kSrc, kCal} << qv::FlowEdge{kCal, kJudge} << qv::FlowEdge{kCal, kCalc};   // 20261104 ZJH 图像源 → 卡尺 → 判定 / 计算
    }), "rig set up");
    RunWindow* pWin = pRig->pWin.get();             // 20261104 ZJH 运行画面
    FlowEditController* pEd = pRig->pEditor.get();  // 20261104 ZJH 编辑器
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261104 ZJH 工程师：能进调机态、能改参数
    AppSettings::setAutoRunOnChange(false);                                   // 20261104 ZJH 改参不自动重跑：试跑只由场景发起
    AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261104 ZJH 调机态
    pump(400);                                                                // 20261104 ZJH 摆好
    auto* pView = qobject_cast<ToolFlowView*>(pEd->toolFlowWidget());   // 20261104 ZJH 工具流程区
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();                  // 20261104 ZJH 上下限总表
    ToolWorkspace* pTw = pEd->toolWorkspace();                           // 20261104 ZJH 工具工作区
    QWidget* pWs = pEd->workspaceWidget();                               // 20261104 ZJH 工作区（网格里那一项）
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());     // 20261104 ZJH 编辑器顶栏（试跑一帧）
    StepBar* pSteps = pWin->stepBar();                                   // 20261104 ZJH 步骤条
    JudgeStepPage* pJudge = pWin->judgeStepPage();                       // 20261104 ZJH 判定步骤页
    SetupSideColumn* pCol = pWin->setupSideColumn();                     // 20261104 ZJH 整页右栏
    auto* pGrid = qobject_cast<QGridLayout*>(pWin->panelHost() ? pWin->panelHost()->layout() : nullptr);   // 20261104 ZJH 中央区网格
    expect(pView && pSheet && pTw && pWs && pBar && pSteps && pJudge && pCol && pGrid, "tool flow, limit sheet, workspace, editor bar, step bar, judge page, side column and grid found");
    if (!pView || !pSheet || !pTw || !pWs || !pBar || !pSteps || !pJudge || !pCol || !pGrid) return g_nFails;   // 20261104 ZJH 缺一样做不下去
    // 20261104 ZJH 网格里的位置「行,列,行数,列数」（不在 = -1,-1,-1,-1）
    const auto fnPos = [pGrid](QWidget* w) {
        const int nIdx = w ? pGrid->indexOf(w) : -1;                 // 20261104 ZJH 下标
        int r = -1, c = -1, rs = -1, cs = -1;                        // 20261104 ZJH 位置
        if (nIdx >= 0) pGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);   // 20261104 ZJH 取位置
        return QStringLiteral("%1,%2,%3,%4").arg(r).arg(c).arg(rs).arg(cs);
    };
    const QString strCell = QStringLiteral("1,3,7,7");   // 20261104 ZJH 中间那一格
    const QString strNone = QStringLiteral("-1,-1,-1,-1");   // 20261104 ZJH 不在网格里
    pEd->focusNode(QStringLiteral("S1"), kCal);   // 20261104 ZJH 先选卡尺（中间是工作区）
    pump(200);
    const int nItems = pGrid->count();            // 20261104 ZJH 此刻网格项数（来回摆不许叠）
    // 20261104 ZJH ① 点步骤条「判定」：判定页占中间那一格、图在上表在下
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step");
    pump(250);
    expect(pWin->shownStepPage() == pJudge && fnPos(pJudge) == strCell && pJudge->isVisible() && fnPos(pWs) == strNone && !pWs->isVisible(),
           "the judge page takes the middle cell, the workspace is off", fnPos(pJudge) + QStringLiteral(" / ") + fnPos(pWs));
    HalconView* pImg = pJudge->imageView();   // 20261104 ZJH 判定页自己的图
    expect(pImg && pImg->isVisible() && pJudge->isAncestorOf(pImg) && !pWs->isAncestorOf(pImg) && pWs->isAncestorOf(pEd->previewWidget()),
           "the judge page has its own image (the tool page's preview never leaves the workspace)");
    const QRect rcImg = p3dRectIn(pJudge->imageBlock(), pJudge);   // 20261104 ZJH 图块在页里的矩形
    const QRect rcSheet = p3dRectIn(pSheet, pJudge);               // 20261104 ZJH 总表在页里的矩形
    expect(pJudge->body() == pSheet && pSheet->isVisible() && rcImg.height() >= 120 && rcSheet.height() >= 120 && rcImg.bottom() < rcSheet.top()
               && rcImg.left() == rcSheet.left() && rcImg.width() == rcSheet.width(),
           "image on top, limit sheet below, same width", rectText(rcImg) + QStringLiteral(" / ") + rectText(rcSheet));
    expect(pGrid->count() == nItems, "the judge page swaps with the workspace, no extra grid items", QString::number(pGrid->count()) + QStringLiteral(" vs ") + QString::number(nItems));
    {
        const QSize szMin = pWin->centralWidget() ? pWin->centralWidget()->minimumSizeHint() : QSize();   // 20261104 ZJH 中央区最小尺寸
        std::printf("info judgepage minSize=%dx%d\n", szMin.width(), szMin.height());   // 20261104 ZJH 记一笔
        expect(szMin.width() <= 1600 && szMin.height() <= 900, "the judge page keeps the window minimum within 1600x900",
               QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
    }
    expect(pJudge->tool().isEmpty() && pJudge->toolPageButton() && !pJudge->toolPageButton()->isVisible() && !pCol->stepNote().isEmpty(),
           "from the step bar: no tool page button, the side column says the page has no tool parameters", pCol->stepNote());
    // 20261104 ZJH ② 还没试跑：图集统计里有卡尺「宽度」→ 表里这一行判定格「缺值」（琥珀）
    ItemStats stat;                                   // 20261104 ZJH 卡尺「宽度」的一份图集统计
    stat.strStation = QStringLiteral("S1");           // 20261104 ZJH 工位
    stat.strNode = kCal;                              // 20261104 ZJH 节点
    stat.strName = QStringLiteral("宽度");            // 20261104 ZJH 项名（同卡尺算子）
    stat.strSource = kCal + QStringLiteral(".value"); // 20261104 ZJH 来源「节点.字段」
    stat.strUnit = QStringLiteral("px");              // 20261104 ZJH 单位
    stat.n = 3;                                       // 20261104 ZJH 三个样本
    stat.nImages = 3;                                 // 20261104 ZJH 三张图
    stat.dMin = 39.0;                                 // 20261104 ZJH 最小
    stat.dMax = 41.0;                                 // 20261104 ZJH 最大
    stat.dMean = 40.0;                                // 20261104 ZJH 均值
    pWin->setImageSetStats(QStringLiteral("S1"), {stat});   // 20261104 ZJH 总表开着：当场重建
    pump(150);
    int nRow = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));   // 20261104 ZJH 卡尺「宽度」那一行
    const ThemeTokens& tk = Theme::instance().tokens();          // 20261104 ZJH 主题色
    expect(nRow >= 0 && pSheet->verdictText(nRow) == QStringLiteral("缺值") && pSheet->verdictColor(nRow) == tk.colorWarnText,
           "before any run the image-set row says missing in amber", nRow >= 0 ? pSheet->verdictText(nRow) : QStringLiteral("no row"));
    // 20261104 ZJH ③ 试跑一帧：判定格变 NG（红）；图上是这一轮的叠加、底图是调机图
    emit pBar->trialRunClicked();   // 20261104 ZJH 顶栏「试跑一帧」
    expect(p3dUntil([&] {
               const int n = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));
               return n >= 0 && pSheet->verdictText(n) == QStringLiteral("NG");
           }, 20000),
           "after a trial run over the limit the verdict column says NG", pBar->hintText());
    nRow = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));   // 20261104 ZJH 刷过之后重取行号
    expect(nRow >= 0 && pSheet->verdictColor(nRow) == tk.colorNgText, "NG is red like the recent runs page");
    expect(pImg->displayPack() && pImg->displayPack() == pEd->trialDisplay(QStringLiteral("S1")), "the judge image shows the trial's overlays");
    expect(pImg->currentFrame() && pImg->currentFrame()->hoImage.IsInitialized() && pImg->currentFrame()->hoImage.Width().L() == 640,
           "the judge image is the pinned setup image (640x512)");
    expect(!pJudge->captionText().isEmpty() && pJudge->captionText().contains(QStringLiteral("bar.png")), "the caption names the setup image", pJudge->captionText());
    // 20261104 ZJH ④ 上限放宽（只改限：还是上一轮判的 NG），再试跑：OK（绿）
    QString strWhy;   // 20261104 ZJH 写不进的原因
    expect(pEd->setParamValue(kCal, QStringLiteral("max"), 1000.0, &strWhy), "the caliper upper limit is widened to 1000", strWhy);
    pump(300);
    nRow = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));
    expect(nRow >= 0 && pSheet->verdictText(nRow) == QStringLiteral("NG"), "a limit change alone keeps the last run's NG (it was judged then)",
           nRow >= 0 ? pSheet->verdictText(nRow) : QString());
    emit pBar->trialRunClicked();   // 20261104 ZJH 再试跑
    expect(p3dUntil([&] {
               const int n = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));
               return n >= 0 && pSheet->verdictText(n) == QStringLiteral("OK");
           }, 20000),
           "the verdict column follows the trial result: OK", pBar->hintText());
    nRow = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));
    expect(nRow >= 0 && pSheet->verdictColor(nRow) == tk.colorOkText, "OK is green like the recent runs page");
    // 20261104 ZJH P3 评审第 11 条：判定工具的规则、计算工具的规则也进总表（原来取键对不上：这两类工具的项一行都没有）
    expect(p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核")) >= 0 && p3dRowOf(pSheet, kCalc, QStringLiteral("间距")) >= 0,
           "the judge tool's rule and the calc tool's rule are rows of the sheet", pSheet->rowText(0));
    // 20261104 ZJH P3 评审第 6 条：判定页开着、同一条记录（这一轮试跑）再刷两次（图集统计又来了：总表当场重建、图跟着刷）——大图不重画
    {
        const int nDraws0 = pJudge->drawCount();   // 20261104 ZJH 此刻画过几回
        pWin->setImageSetStats(QStringLiteral("S1"), {stat});
        pump(150);
        pWin->setImageSetStats(QStringLiteral("S1"), {stat});
        pump(150);
        expect(pJudge->drawCount() == nDraws0, "the same record refreshed twice does not redraw the big image",
               QStringLiteral("%1 -> %2").arg(nDraws0).arg(pJudge->drawCount()));
        // 20261104 ZJH P4 评审修复第 7 条：去重认「同一条记录」——同一份帧与显示包、别的字段变了不重画；记录号（运行序号 / 件号）不同就重画
        RecordView rvA;                                                  // 20261104 ZJH 一条记录（不带帧：留原图只换叠加）
        rvA.strStation = QStringLiteral("S1");                           // 20261104 ZJH 工位
        rvA.nRunSeq = 70;                                                // 20261104 ZJH 运行序号
        rvA.nPartNo = 700;                                               // 20261104 ZJH 件号
        rvA.pDisplay = std::make_shared<qv::DisplayPack>();              // 20261104 ZJH 显示包
        pJudge->showRecord(rvA, QStringLiteral("A"));
        const int nDrawsA = pJudge->drawCount();                         // 20261104 ZJH 画了这一条之后
        RecordView rvSame = rvA;                                         // 20261104 ZJH 同一条：只是结果字段变了
        rvSame.bOk = !rvA.bOk;
        pJudge->showRecord(rvSame, QStringLiteral("A2"));
        RecordView rvSeq = rvA;                                          // 20261104 ZJH 同一份帧与显示包、运行序号不同
        rvSeq.nRunSeq = 71;
        pJudge->showRecord(rvSeq, QStringLiteral("B"));
        RecordView rvPart = rvSeq;                                       // 20261104 ZJH 再换件号（运行序号同上一条）
        rvPart.nPartNo = 701;
        pJudge->showRecord(rvPart, QStringLiteral("C"));
        expect(nDrawsA == nDraws0 + 1 && pJudge->drawCount() == nDrawsA + 2,
               "same frame and pack: another field changed does not redraw, a different run number or part number does",
               QStringLiteral("%1 -> %2 -> %3").arg(nDraws0).arg(nDrawsA).arg(pJudge->drawCount()));
    }
    // 20261104 ZJH ⑤ 在工具流程上点「判定」工具：还是判定页（工具模式）
    expect(pView->clickNode(kJudge), "click the judge tool on the tool flow");
    pump(250);
    expect(pWin->shownStepPage() == pJudge && fnPos(pJudge) == strCell && pJudge->isVisible() && !pWs->isVisible() && pEd->currentNode() == kJudge,
           "selecting a judge tool opens the judge page too", fnPos(pJudge) + QStringLiteral(" ") + pEd->currentNode());
    expect(pJudge->tool() == kJudge && pWin->judgeTool() == kJudge && pJudge->toolPageButton()->isVisible(), "the header offers the tool page", pJudge->tool());
    expect(pCol->stepNote().isEmpty(), "the side column shows the judge tool's parameters (no step note)", pCol->stepNote());
    expect(pSteps->currentStep() == InspectStep::Judge, "the step bar lights judge");
    // 20261104 ZJH P3 评审第 11 条：选中判定工具开的判定页——它自己的项（规则「宽度复核」）排在最前、加粗
    expect(pSheet->focusNode() == kJudge && pSheet->rowText(0).startsWith(kJudge) && pSheet->rowEmphasized(0),
           "the judge tool's own rows come first and bold", pSheet->rowText(0));
    expect(pGrid->count() == nItems, "no extra grid items after the tool entry", QString::number(pGrid->count()));
    // 20261104 ZJH ⑥ 「工具页」：中间换成这个判定工具的工作区；「‹ 判定」回来
    pJudge->toolPageButton()->click();   // 20261104 ZJH 与人点同一条路
    pump(250);
    expect(pWin->shownStepPage() == nullptr && fnPos(pWs) == strCell && pWs->isVisible() && !pJudge->isVisible() && pEd->currentNode() == kJudge,
           "the tool page shows the judge tool's workspace", fnPos(pWs));
    expect(pTw->clickBack(), "the workspace offers back to the judge page");
    pump(250);
    expect(pWin->shownStepPage() == pJudge && pJudge->isVisible() && !pWs->isVisible() && pJudge->tool() == kJudge, "back on the judge page in tool mode");
    // 20261104 ZJH ⑦ 点卡尺：换回工作区；「最近一次」点判定那一行：又开判定页；点步骤条「判定」：步骤条进的样子
    expect(pView->clickNode(kCal), "click the caliper");
    pump(250);
    expect(pWin->shownStepPage() == nullptr && pWs->isVisible() && !pJudge->isVisible() && pWin->judgeTool().isEmpty(), "a measuring tool swaps the workspace back");
    expect(!pTw->clickBack(), "no back button on the caliper's workspace");
    RecentRunList* pRecent = pCol->recentList();   // 20261104 ZJH 「最近一次」
    int nJudgeRow = -1;                            // 20261104 ZJH 判定那一行
    for (int i = 0; pRecent && i < pRecent->rowCount(); ++i) {
        if (pRecent->row(i).strNode == kJudge) nJudgeRow = i;   // 20261104 ZJH 找到
    }
    expect(pRecent && nJudgeRow >= 0 && pRecent->clickRow(nJudgeRow), "click the judge row in recent runs");
    pump(250);
    expect(pWin->shownStepPage() == pJudge && pJudge->isVisible() && pJudge->tool() == kJudge && pEd->currentNode() == kJudge, "a recent-runs row of a judge tool opens the judge page");
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step while the judge tool is selected");
    pump(250);
    expect(pWin->shownStepPage() == pJudge && pJudge->tool().isEmpty() && !pJudge->toolPageButton()->isVisible() && !pCol->stepNote().isEmpty(),
           "the step entry is the plain judge page", pJudge->tool());
    // 20261104 ZJH ⑧ P3 评审第 8 条（裁定）：只有「判定」类型开判定页——点计算工具进它的工作区（卡片在那里）；
    // 再点步骤条「判定」：判定页里它的项排前、加粗（步骤条进的样子：不露「工具页」）
    expect(pView->clickNode(kCalc), "click the calc tool on the tool flow");
    pump(250);
    expect(pWin->shownStepPage() == nullptr && fnPos(pWs) == strCell && pWs->isVisible() && !pJudge->isVisible() && pEd->currentNode() == kCalc,
           "a calc tool opens its workspace, not the judge page", fnPos(pWs) + QStringLiteral(" ") + pEd->currentNode());
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step while the calc tool is selected");
    pump(250);
    expect(pWin->shownStepPage() == pJudge && pJudge->tool().isEmpty() && !pJudge->toolPageButton()->isVisible(), "the step entry is still the plain judge page");
    expect(pSheet->focusNode() == kCalc && pSheet->rowText(0).startsWith(kCalc) && pSheet->rowEmphasized(0),
           "the judge page puts the selected calc tool's rows first and bold", pSheet->rowText(0));
    expect(pGrid->count() == nItems, "no extra grid items after the calc entry", QString::number(pGrid->count()));
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261104 ZJH 回生产态收尾
    pump(100);
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261104 ZJH P3d 场景 judgerecent（设计 §4 P3「判定」：「按最近 20 件」——数据取产线近期实测（SPC 序列），不够 20 件按有的算并说明；
// 改了就生效、一步撤销；0 件灰掉并悬停说原因）。S1 = 图像源（单张图片）→ 卡尺；接方案会话的撤销栈——
//   ① 判定页、试跑一帧出卡尺那一行；SPC 里一件都没有：「按最近 20 件」灰着、悬停说原因（开线跑几件）、旁边不说话
//   ② SPC 来 5 件（40..44）：重进判定页——按钮可点、旁边「只有 5 件，按这 5 件算」
//   ③ 点它：方案里卡尺上下限 = 「全部按图集」那套算法（极值 ± 10% 极差）、表上跟着、撤销栈只多一步
//   ④ 撤销一次：上下限两边都退回原值
//   ⑤ 再来 20 件（100..119）：重进——旁边不说话（够 20 件）；点：只按最近 20 件算（前 5 件不算）
//   ⑥ 突出一个工具：它的行排前、加粗（总表单独核）
// ============================================================================
int scenarioJudgeRecent(const QString& strRoot) {
    const QString strImg = p3dWriteBarImage(strRoot);   // 20261104 ZJH 调机图
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺");   // 20261104 ZJH 节点名
    const QString kJudge = QStringLiteral("判定"), kCalc = QStringLiteral("计算");  // 20261104 ZJH P3 评审第 11 条：判定、计算两个工具
    auto* pRig = new DesignUiRig();   // 20261104 ZJH 故意不释放（进程收尾一把杀）
    // 20261104 ZJH 台架：S1 的流程在建窗口与编辑器之前写进方案
    expect(pRig->setUp(true, strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261104 ZJH S1
        qv::FlowNode src;                       // 20261104 ZJH 图像源：单张图片
        src.strName = kSrc;                                                  // 20261104 ZJH 节点名
        src.strType = QStringLiteral("ImageSource");                         // 20261104 ZJH 类型
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));    // 20261104 ZJH 来源：单张图片
        src.params.set(QStringLiteral("imageFile"), strImg);                 // 20261104 ZJH 读这张图
        qv::FlowNode cal;                       // 20261104 ZJH 卡尺（限值缺省）
        cal.strName = kCal;                                                  // 20261104 ZJH 节点名
        cal.strType = QStringLiteral("Caliper");                             // 20261104 ZJH 类型
        // 20261104 ZJH P3 评审第 11 条：判定工具一条规则（限值键 rule1Min / rule1Max）、计算工具一条规则（限值在 rules 原文）——总表里改它们
        qv::FlowNode judge;
        judge.strName = kJudge;                                              // 20261104 ZJH 节点名
        judge.strType = QStringLiteral("Judge");                             // 20261104 ZJH 类型
        judge.params.set(QStringLiteral("rule1Left"), kCal + QStringLiteral(".value"));   // 20261104 ZJH 左字段：卡尺的值
        judge.params.set(QStringLiteral("rule1Min"), 0.0);                                // 20261104 ZJH 下限
        judge.params.set(QStringLiteral("rule1Max"), 1000.0);                             // 20261104 ZJH 上限
        judge.params.set(QStringLiteral("rule1Name"), QStringLiteral("宽度复核"));       // 20261104 ZJH 显示名
        qv::FlowNode calc;
        calc.strName = kCalc;                                                // 20261104 ZJH 节点名
        calc.strType = QStringLiteral("Calc");                               // 20261104 ZJH 类型
        // 20261104 ZJH 两条规则（20261104 ZJH P4 评审修复第 4 条：第二条「偏移」——1 s 内改同一节点的两条规则要是两步撤销）
        calc.params.set(QStringLiteral("rules"), QStringLiteral(R"js([{"name": "间距", "expr": "{%1.value}", "min": 0, "max": 1000}, {"name": "偏移", "expr": "{%1.value}", "min": 0, "max": 500}])js").arg(kCal));
        st.flow.nodes << src << cal << judge << calc;                        // 20261104 ZJH 四个节点
        st.flow.edges << qv::FlowEdge{kSrc, kCal} << qv::FlowEdge{kCal, kJudge} << qv::FlowEdge{kCal, kCalc};   // 20261104 ZJH 图像源 → 卡尺 → 判定 / 计算
    }), "rig set up");
    RunWindow* pWin = pRig->pWin.get();             // 20261104 ZJH 运行画面
    FlowEditController* pEd = pRig->pEditor.get();  // 20261104 ZJH 编辑器
    auto* pSession = new UndoSession(pRig->sol);    // 20261104 ZJH 方案会话的撤销栈（故意不释放：同组合根，活得比编辑器久）
    pEd->setUndoSession(pSession);
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin, pEd](QString* pWhy) { return pWin->undoGate(pWhy) && pEd->undoAllowed(pWhy); });   // 20261104 ZJH 同组合根
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261104 ZJH 工程师
    AppSettings::setAutoRunOnChange(false);                                   // 20261104 ZJH 改参不自动重跑
    AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261104 ZJH 调机态
    pump(400);
    auto* pView = qobject_cast<ToolFlowView*>(pEd->toolFlowWidget());   // 20261104 ZJH 工具流程区
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();                  // 20261104 ZJH 上下限总表
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());     // 20261104 ZJH 编辑器顶栏
    StepBar* pSteps = pWin->stepBar();                                   // 20261104 ZJH 步骤条
    expect(pView && pSheet && pBar && pSteps && pSheet->recentButton(), "tool flow, limit sheet, editor bar, step bar and the recent button found");
    if (!pView || !pSheet || !pBar || !pSteps || !pSheet->recentButton()) return g_nFails;   // 20261104 ZJH 缺一样做不下去
    QPushButton* pRecentBtn = pSheet->recentButton();   // 20261104 ZJH 「按最近 20 件定上下限」
    // 20261104 ZJH 方案里卡尺的一个参数（每次现找：撤销会整份换方案）
    const auto fnLive = [pRig, kCal](const char* szKey) {
        const qv::StationDef* pSt = pRig->sol.station(QStringLiteral("S1"));      // 20261104 ZJH 工位
        const qv::FlowNode* pN = pSt ? pSt->flow.node(kCal) : nullptr;          // 20261104 ZJH 卡尺
        return pN ? pN->params.value(QString::fromLatin1(szKey)) : QVariant();  // 20261104 ZJH 值（没写 = 空）
    };
    // 20261104 ZJH 重进判定页（先点卡尺换回工作区，再点「判定」：进页那一刻现取 SPC）
    const auto fnReenter = [&] {
        pView->clickNode(kCal);                      // 20261104 ZJH 离开
        pump(150);
        pSteps->clickStep(InspectStep::Judge);       // 20261104 ZJH 再进
        pump(250);
    };
    // 20261104 ZJH ① 判定页 + 试跑一帧：出卡尺那一行
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step");
    pump(250);
    emit pBar->trialRunClicked();   // 20261104 ZJH 试跑一帧
    expect(p3dUntil([&] { return pSheet->hasRowsFor(kCal); }, 20000), "after a trial run the caliper row is in the sheet", pBar->hintText());
    quartz::abi::CheckItem calItem;   // 20261104 ZJH 试跑出的卡尺那一项（名字与来源照它喂 SPC）
    for (const quartz::abi::CheckItem& ci : pEd->trialCheckItems(QStringLiteral("S1"))) {
        if (ci.strNode == kCal && calItem.strName.isEmpty()) calItem = ci;   // 20261104 ZJH 第一项
    }
    expect(!calItem.strName.isEmpty(), "the trial produced a caliper check item");
    expect(!pRecentBtn->isEnabled() && pRecentBtn->toolTip().contains(QStringLiteral("开线")) && pSheet->recentNoteText().isEmpty(),
           "no line data: the recent button is grey and its hover says why", pRecentBtn->toolTip());
    // 20261104 ZJH 喂一件产线记录进 SPC（与组合根把桥的 recordReady 接到 SpcStore::onRecord 同一个口）；限值哨兵不变——不让 SPC 当成换了尺清零
    int nRuns = 0;   // 20261104 ZJH 喂过几件
    const auto fnSpc = [pWin, &nRuns, &calItem](double dValue) {
        auto pPack = std::make_shared<qv::DisplayPack>();   // 20261104 ZJH 显示包
        quartz::abi::CheckItem ci = calItem;                 // 20261104 ZJH 同名同源
        ci.dValue = dValue;                                  // 20261104 ZJH 实测
        ci.dMin = -1e9;                                      // 20261104 ZJH 规格下限（不变）
        ci.dMax = 1e9;                                       // 20261104 ZJH 规格上限（不变）
        ci.bOk = true;                                       // 20261104 ZJH 合格
        pPack->items << ci;                                  // 20261104 ZJH 收进显示包
        RecordView rv;                                       // 20261104 ZJH 一条记录（不带帧）
        rv.strStation = QStringLiteral("S1");                // 20261104 ZJH 工位
        rv.nRunSeq = static_cast<quint64>(++nRuns);          // 20261104 ZJH 运行序号（件号）
        rv.bOk = true;                                       // 20261104 ZJH 合格
        rv.bEngineOk = true;                                 // 20261104 ZJH 引擎全过
        rv.pDisplay = pPack;                                 // 20261104 ZJH 显示包
        pWin->spcStore()->onRecord(rv);                      // 20261104 ZJH 进 SPC
    };
    // 20261104 ZJH ② SPC 来 5 件：重进判定页——按钮可点、旁边说只有 5 件
    for (int i = 0; i < 5; ++i) fnSpc(40.0 + i);   // 20261104 ZJH 40..44
    fnReenter();
    expect(pRecentBtn->isEnabled() && pSheet->recentNoteText() == QStringLiteral("只有 5 件，按这 5 件算"), "five pieces: the button is live and says only 5",
           pSheet->recentNoteText());
    // 20261104 ZJH P3 评审第 9 条：悬停写明「件」的口径——同一记录号算一件；穴位模式一件含几个穴的值
    expect(pRecentBtn->toolTip().contains(QStringLiteral("同一记录号算一件")) && pRecentBtn->toolTip().contains(QStringLiteral("穴")),
           "the hover says what a piece is (one record number; a piece holds every cavity's value)", pRecentBtn->toolTip());
    // 20261104 ZJH ③ 点它：方案里的上下限 = 「全部按图集」那套算法；撤销栈只多一步
    int nDecimals = 2;   // 20261104 ZJH 卡尺上下限的小数位（跟规格）
    for (const quartz::abi::ParamSpec& s : pRig->registry.paramSpecs(QStringLiteral("Caliper"))) {
        if (s.strKey == QStringLiteral("min")) nDecimals = s.nDecimals;   // 20261104 ZJH 下限键的小数位
    }
    ItemStats st5;          // 20261104 ZJH 5 件的统计（只用极值与均值）
    st5.n = 5;
    st5.dMin = 40.0;
    st5.dMax = 44.0;
    st5.dMean = 42.0;
    const LimitProposal want5 = proposeLimits(st5, 10.0, nDecimals);   // 20261104 ZJH 期望值（边距缺省 10%）
    const QVariant varMin0 = fnLive("min"), varMax0 = fnLive("max");    // 20261104 ZJH 点之前的方案值（可能没写 = 缺省）
    const int nIdx0 = pSession->stack()->index();                       // 20261104 ZJH 撤销栈此刻
    pRecentBtn->click();                                                // 20261104 ZJH 与人点同一条路
    pump(300);
    expect(std::abs(fnLive("min").toDouble() - want5.dMin) < 1e-9 && std::abs(fnLive("max").toDouble() - want5.dMax) < 1e-9,
           "the limits in the solution are the image-set algorithm over the 5 pieces",
           QStringLiteral("%1 / %2 vs %3 / %4").arg(fnLive("min").toDouble()).arg(fnLive("max").toDouble()).arg(want5.dMin).arg(want5.dMax));
    const int nRow = p3dRowOf(pSheet, kCal, calItem.strName);   // 20261104 ZJH 卡尺那一行
    expect(nRow >= 0 && pSheet->cellText(nRow, 1) == limitCellText(want5.dMin, true, nDecimals) && pSheet->cellText(nRow, 3) == limitCellText(want5.dMax, true, nDecimals),
           "the sheet shows the new limits", nRow >= 0 ? pSheet->cellText(nRow, 1) + QStringLiteral(" / ") + pSheet->cellText(nRow, 3) : QString());
    expect(pSession->stack()->index() == nIdx0 + 1, "both limits are one undo step", QString::number(pSession->stack()->index() - nIdx0));
    // 20261104 ZJH ④ 撤销一次：两边都退回
    pWin->undoRedo(true);   // 20261104 ZJH 与顶栏撤销同一条路
    pump(300);
    expect(fnLive("min") == varMin0 && fnLive("max") == varMax0, "one undo puts both limits back",
           fnLive("min").toString() + QStringLiteral(" / ") + fnLive("max").toString());
    // 20261104 ZJH ⑤ 再来 20 件（100..119）：够 20 件、旁边不说话；只按最近 20 件算
    for (int i = 0; i < 20; ++i) fnSpc(100.0 + i);   // 20261104 ZJH 100..119
    fnReenter();
    expect(pRecentBtn->isEnabled() && pSheet->recentNoteText().isEmpty(), "twenty-five pieces: no note", pSheet->recentNoteText());
    ItemStats st20;         // 20261104 ZJH 最近 20 件的统计
    st20.n = 20;
    st20.dMin = 100.0;
    st20.dMax = 119.0;
    st20.dMean = 109.5;
    const LimitProposal want20 = proposeLimits(st20, 10.0, nDecimals);   // 20261104 ZJH 期望值（前 5 件 40..44 不算）
    pRecentBtn->click();
    pump(300);
    expect(std::abs(fnLive("min").toDouble() - want20.dMin) < 1e-9 && std::abs(fnLive("max").toDouble() - want20.dMax) < 1e-9,
           "only the last 20 pieces count",
           QStringLiteral("%1 / %2 vs %3 / %4").arg(fnLive("min").toDouble()).arg(fnLive("max").toDouble()).arg(want20.dMin).arg(want20.dMax));
    // 20261104 ZJH ⑤b P3 评审第 11 条：判定工具的规则、计算工具的规则在总表里改得动——写回方案（判定：rule1Max；计算：rules 原文那一条）、一步撤销
    {
        const auto fnParam = [pRig](const QString& strNode, const QString& strKey) {   // 20261104 ZJH 方案里某个节点的参数（每次现找：撤销会整份换方案）
            const qv::StationDef* pSt = pRig->sol.station(QStringLiteral("S1"));
            const qv::FlowNode* pN = pSt ? pSt->flow.node(strNode) : nullptr;
            return pN ? pN->params.value(strKey) : QVariant();
        };
        const auto fnRuleMax = [&fnParam, kCalc] {   // 20261104 ZJH 计算节点规则原文里第一条的上限
            const QJsonArray arr = QJsonDocument::fromJson(fnParam(kCalc, QStringLiteral("rules")).toString().toUtf8()).array();
            return arr.isEmpty() ? -1.0 : arr.at(0).toObject().value(QStringLiteral("max")).toDouble(-1.0);
        };
        auto* pTable = pSheet->findChild<QTableWidget*>();   // 20261104 ZJH 总表里的表格
        int nJ = p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核"));   // 20261104 ZJH 判定规则那一行
        expect(pTable && nJ >= 0 && pSheet->cellText(nJ, 3) == QStringLiteral("1000"), "the judge rule is a row with its upper limit", nJ >= 0 ? pSheet->cellText(nJ, 3) : QString());
        if (pTable && nJ >= 0) {
            const int nIdx1 = pSession->stack()->index();   // 20261104 ZJH 撤销栈此刻
            pTable->item(nJ, 3)->setText(QStringLiteral("900"));   // 20261104 ZJH 上限格敲 900（同双击输入回车）
            pump(300);
            expect(std::abs(fnParam(kJudge, QStringLiteral("rule1Max")).toDouble() - 900.0) < 1e-9 && pSession->stack()->index() == nIdx1 + 1,
                   "the judge rule's upper limit is written (rule1Max) in one undo step", fnParam(kJudge, QStringLiteral("rule1Max")).toString());
            pWin->undoRedo(true);   // 20261104 ZJH 撤销
            pump(300);
            expect(std::abs(fnParam(kJudge, QStringLiteral("rule1Max")).toDouble() - 1000.0) < 1e-9, "undo puts the judge rule's limit back",
                   fnParam(kJudge, QStringLiteral("rule1Max")).toString());
        }
        const int nC = p3dRowOf(pSheet, kCalc, QStringLiteral("间距"));   // 20261104 ZJH 计算规则那一行（撤销后表重建过：重找）
        expect(pTable && nC >= 0 && pSheet->cellText(nC, 3) == QStringLiteral("1000"), "the calc rule is a row with its upper limit", nC >= 0 ? pSheet->cellText(nC, 3) : QString());
        if (pTable && nC >= 0) {
            const int nIdx2 = pSession->stack()->index();   // 20261104 ZJH 撤销栈此刻
            pTable->item(nC, 3)->setText(QStringLiteral("800"));   // 20261104 ZJH 上限格敲 800
            pump(300);
            expect(std::abs(fnRuleMax() - 800.0) < 1e-9 && pSession->stack()->index() == nIdx2 + 1, "the calc rule's upper limit is written into the rules text in one undo step",
                   fnParam(kCalc, QStringLiteral("rules")).toString());
            pWin->undoRedo(true);   // 20261104 ZJH 撤销
            pump(300);
            expect(std::abs(fnRuleMax() - 1000.0) < 1e-9, "undo puts the calc rule's limit back", fnParam(kCalc, QStringLiteral("rules")).toString());
        }
        // 20261104 ZJH ⑤c P4 评审修复第 4 条：1 s 内改同一个计算节点的两条规则——合并键带规则名，是两步（原来只到 rules，合成一步、一次撤销两条全退）
        const auto fnRuleMaxOf = [&fnParam, kCalc](const QString& strRule) {   // 20261104 ZJH 规则原文里某一条的上限
            for (const QJsonValue& v : QJsonDocument::fromJson(fnParam(kCalc, QStringLiteral("rules")).toString().toUtf8()).array()) {
                if (v.toObject().value(QStringLiteral("name")).toString() == strRule) return v.toObject().value(QStringLiteral("max")).toDouble(-1.0);
            }
            return -1.0;   // 20261104 ZJH 没有这一条
        };
        pump(1100);   // 20261104 ZJH 与上面那几步隔开 1 s 以上（只看下面两次之间合不合）
        const int nIdx3 = pSession->stack()->index();   // 20261104 ZJH 撤销栈此刻
        const int nA = p3dRowOf(pSheet, kCalc, QStringLiteral("间距"));   // 20261104 ZJH 第一条那一行
        if (pTable && nA >= 0) pTable->item(nA, 3)->setText(QStringLiteral("700"));   // 20261104 ZJH 间距上限 700
        pump(150);
        const int nB = p3dRowOf(pSheet, kCalc, QStringLiteral("偏移"));   // 20261104 ZJH 第二条那一行（表重建过：重找）
        if (pTable && nB >= 0) pTable->item(nB, 3)->setText(QStringLiteral("400"));   // 20261104 ZJH 偏移上限 400（距上一次不到 1 s）
        pump(300);
        expect(nA >= 0 && nB >= 0 && std::abs(fnRuleMaxOf(QStringLiteral("间距")) - 700.0) < 1e-9 && std::abs(fnRuleMaxOf(QStringLiteral("偏移")) - 400.0) < 1e-9,
               "both rules of the calc node are written", fnParam(kCalc, QStringLiteral("rules")).toString());
        expect(pSession->stack()->index() == nIdx3 + 2, "two rules of one node edited within a second are two undo steps", QString::number(pSession->stack()->index() - nIdx3));
        pWin->undoRedo(true);   // 20261104 ZJH 撤销一次：只退第二条
        pump(300);
        expect(std::abs(fnRuleMaxOf(QStringLiteral("偏移")) - 500.0) < 1e-9 && std::abs(fnRuleMaxOf(QStringLiteral("间距")) - 700.0) < 1e-9,
               "one undo takes back only the second rule", fnParam(kCalc, QStringLiteral("rules")).toString());
        pWin->undoRedo(true);   // 20261104 ZJH 再撤一次：第一条也退回
        pump(300);
        expect(std::abs(fnRuleMaxOf(QStringLiteral("间距")) - 1000.0) < 1e-9, "the next undo takes back the first rule", fnParam(kCalc, QStringLiteral("rules")).toString());
    }
    // 20261104 ZJH ⑥ 总表单独核：突出一个工具——它的行排前、加粗；取消突出回原顺序
    auto* pLone = new LimitSheetPanel();   // 20261104 ZJH 故意不释放
    pLone->resize(800, 300);
    QVector<LimitSheetRow> vecRows;        // 20261104 ZJH A、B、A 三行
    for (const char* sz : {"A", "B", "A"}) {
        LimitSheetRow r;                                   // 20261104 ZJH 一行
        r.strNode = QString::fromLatin1(sz);               // 20261104 ZJH 节点
        r.strItem = QStringLiteral("项%1").arg(vecRows.size());   // 20261104 ZJH 项名各不相同
        r.strSource = r.strNode + QStringLiteral(".v%1").arg(vecRows.size());   // 20261104 ZJH 来源
        r.keys.strMinKey = QStringLiteral("min");          // 20261104 ZJH 有键
        r.keys.strMaxKey = QStringLiteral("max");
        vecRows << r;
    }
    pLone->setRows(QStringLiteral("S9"), vecRows, QString());
    pLone->setFocusNode(QStringLiteral("B"));
    expect(pLone->focusNode() == QStringLiteral("B") && pLone->rowText(0).startsWith(QStringLiteral("B")) && pLone->rowEmphasized(0) && !pLone->rowEmphasized(1)
               && pLone->rowText(1).contains(QStringLiteral("项0")) && pLone->rowText(2).contains(QStringLiteral("项2")),
           "the focused tool's rows come first and bold, the rest keep their order", pLone->rowText(0) + QStringLiteral(" | ") + pLone->rowText(1));
    pLone->setRows(QStringLiteral("S9"), vecRows, QString());   // 20261104 ZJH 换一批行（同样的）：照样按突出排
    expect(pLone->rowText(0).startsWith(QStringLiteral("B")) && pLone->rowEmphasized(0), "a new batch of rows keeps the focus order");
    expect(pLone->verdictText(0) == QStringLiteral("缺值"), "rows without a latest run say missing", pLone->verdictText(0));
    pLone->setFocusNode(QString());   // 20261104 ZJH 取消突出：回原顺序 A、B、A，都不加粗
    expect(pLone->rowText(0).contains(QStringLiteral("项0")) && pLone->rowText(1).startsWith(QStringLiteral("B")) && pLone->rowText(2).contains(QStringLiteral("项2"))
               && !pLone->rowEmphasized(0) && !pLone->rowEmphasized(1),
           "no focus: the original order, nothing bold", pLone->rowText(0) + QStringLiteral(" | ") + pLone->rowText(1));
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261104 ZJH 回生产态收尾
    pump(100);
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

namespace {
// 20261111 ZJH 守着一个公差对话框：轮询等它出现（最多 5 s，没出现就放弃，不让 exec 永久挂住），出现后先给 fnInspect 看一眼再点「写入」（bAccept）或取消
void armToleranceDialog(const std::function<void(QDialog*)>& fnInspect, bool bAccept) {
    auto* pTimer = new QTimer(qApp);   // 20261111 ZJH 轮询计时器（挂在 qApp 上，用完自删）
    auto* pElapsed = new QElapsedTimer();   // 20261111 ZJH 已等多久
    pElapsed->start();
    pTimer->setInterval(40);
    QObject::connect(pTimer, &QTimer::timeout, qApp, [pTimer, pElapsed, fnInspect, bAccept] {
        QDialog* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());   // 20261111 ZJH 此刻的模态框
        if (!pDlg || pDlg->objectName() != QStringLiteral("limitToleranceDialog")) {   // 20261111 ZJH 还没出现
            if (pElapsed->elapsed() > 5000) { pTimer->stop(); pTimer->deleteLater(); delete pElapsed; }   // 20261111 ZJH 等够了：放弃
            return;
        }
        pTimer->stop();                    // 20261111 ZJH 出现了：只处理这一次
        if (fnInspect) fnInspect(pDlg);    // 20261111 ZJH 给用例看一眼
        if (bAccept) { if (auto* pBox = pDlg->findChild<QDialogButtonBox*>()) pBox->button(QDialogButtonBox::Ok)->click(); else pDlg->accept(); }   // 20261111 ZJH 点「写入」
        else pDlg->reject();               // 20261111 ZJH 取消
        pTimer->deleteLater();
        delete pElapsed;
    });
    pTimer->start();
}
}   // namespace

// ============================================================================
// 20261111 ZJH S4a（节点设置窗口退役第四段：判定页每行「±」搬进④判定总表）场景 judgetol。S1 = 图像源 → 卡尺 → 判定 / 计算（接方案会话的撤销栈）——
//   ① 判定页试跑一帧：没选中行时「± 公差…」灰着、悬停说先选一行；选中卡尺「宽度」行：亮
//   ② 点「± 公差…」：弹小对话框，缺省 ±2、百分比；写入——方案里卡尺 min / max = toleranceRange(最近一次实测, 2, 百分比, 该项小数位)、撤销栈只多一步、撤销两边都退回、重做回来
//   ③ 绝对模式（对话框里选「绝对值」+ 1.5）、负公差取绝对值
//   ④ 计算规则项（限值在 rules 原文里）、判定规则项（rule1Min / rule1Max）也能定
//   ⑤ 没有「修改参数」权限（操作员）：灰着说原因、applyTolerance 被拒、方案与撤销栈不变
//   ⑥ 单行按图集：右键菜单「本行按图集定限」——只写这一行、值 = proposeLimits(统计, 边距缺省 10%, 小数位)、一步撤销；没有图集统计的行灰着说原因
//   ⑦ 总表单独核：没有基准值 / 只读 / 说明行的拒绝口径；一次写两个键、先下后上、整批发一个 limitsBatchWritten
// ============================================================================
int scenarioJudgeTol(const QString& strRoot) {
    const QString strImg = p3dWriteBarImage(strRoot);   // 20261111 ZJH 调机图
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺");   // 20261111 ZJH 节点名
    const QString kJudge = QStringLiteral("判定"), kCalc = QStringLiteral("计算");  // 20261111 ZJH 判定、计算两个工具
    auto* pRig = new DesignUiRig();   // 20261111 ZJH 故意不释放（进程收尾一把杀）
    expect(pRig->setUp(true, strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261111 ZJH S1
        qv::FlowNode src;                       // 20261111 ZJH 图像源：单张图片
        src.strName = kSrc;
        src.strType = QStringLiteral("ImageSource");
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));
        src.params.set(QStringLiteral("imageFile"), strImg);
        qv::FlowNode cal;                       // 20261111 ZJH 卡尺（限值缺省）
        cal.strName = kCal;
        cal.strType = QStringLiteral("Caliper");
        qv::FlowNode judge;                     // 20261111 ZJH 判定工具一条规则（限值键 rule1Min / rule1Max）
        judge.strName = kJudge;
        judge.strType = QStringLiteral("Judge");
        judge.params.set(QStringLiteral("rule1Left"), kCal + QStringLiteral(".value"));
        judge.params.set(QStringLiteral("rule1Min"), 0.0);
        judge.params.set(QStringLiteral("rule1Max"), 1000.0);
        judge.params.set(QStringLiteral("rule1Name"), QStringLiteral("宽度复核"));
        qv::FlowNode calc;                      // 20261111 ZJH 计算工具一条规则（限值在 rules 原文）
        calc.strName = kCalc;
        calc.strType = QStringLiteral("Calc");
        calc.params.set(QStringLiteral("rules"), QStringLiteral(R"js([{"name": "间距", "expr": "{%1.value}", "min": 0, "max": 1000}])js").arg(kCal));
        st.flow.nodes << src << cal << judge << calc;
        st.flow.edges << qv::FlowEdge{kSrc, kCal} << qv::FlowEdge{kCal, kJudge} << qv::FlowEdge{kCal, kCalc};
    }), "rig set up");
    RunWindow* pWin = pRig->pWin.get();             // 20261111 ZJH 运行画面
    FlowEditController* pEd = pRig->pEditor.get();  // 20261111 ZJH 编辑器
    auto* pSession = new UndoSession(pRig->sol);    // 20261111 ZJH 方案会话的撤销栈（故意不释放）
    pEd->setUndoSession(pSession);
    pWin->setUndoSession(pSession);
    pSession->setGateFn([pWin, pEd](QString* pWhy) { return pWin->undoGate(pWhy) && pEd->undoAllowed(pWhy); });
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师
    AppSettings::setAutoRunOnChange(false);                                   // 20261111 ZJH 改参不自动重跑
    AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261111 ZJH 调机态
    pump(400);
    auto* pView = qobject_cast<ToolFlowView*>(pEd->toolFlowWidget());   // 20261111 ZJH 工具流程区
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();                  // 20261111 ZJH 上下限总表
    StepBar* pSteps = pWin->stepBar();                                   // 20261111 ZJH 步骤条
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());     // 20261111 ZJH 编辑器顶栏
    expect(pView && pSheet && pBar && pSteps && pSheet->toleranceButton(), "tool flow, limit sheet, editor bar, step bar and the tolerance button found");
    if (!pView || !pSheet || !pBar || !pSteps || !pSheet->toleranceButton()) return g_nFails;
    QPushButton* pTolBtn = pSheet->toleranceButton();   // 20261111 ZJH 「± 公差…」
    auto* pTable = pSheet->findChild<QTableWidget*>();   // 20261111 ZJH 总表里的表格
    // 20261111 ZJH 方案里某个节点的一个参数（每次现找：撤销会整份换方案）
    const auto fnParam = [pRig](const QString& strNode, const QString& strKey) {
        const qv::StationDef* pSt = pRig->sol.station(QStringLiteral("S1"));
        const qv::FlowNode* pN = pSt ? pSt->flow.node(strNode) : nullptr;
        return pN ? pN->params.value(strKey) : QVariant();
    };
    // 20261111 ZJH 规则原文里某一条的 min / max（没有这一条 = NaN）
    const auto fnRule = [&fnParam, kCalc](const QString& strRule, const char* szKey) {
        for (const QJsonValue& v : QJsonDocument::fromJson(fnParam(kCalc, QStringLiteral("rules")).toString().toUtf8()).array()) {
            if (v.toObject().value(QStringLiteral("name")).toString() == strRule) return v.toObject().value(QString::fromLatin1(szKey)).toDouble(std::numeric_limits<double>::quiet_NaN());
        }
        return std::numeric_limits<double>::quiet_NaN();
    };
    // 20261111 ZJH 小数位：卡尺 min（跟规格）、判定 rule1Min（跟规格）；计算规则 4 位
    int nCalDec = 2, nJudgeDec = 2;
    for (const quartz::abi::ParamSpec& s : pRig->registry.paramSpecs(QStringLiteral("Caliper"))) if (s.strKey == QStringLiteral("min")) nCalDec = s.nDecimals;
    for (const quartz::abi::ParamSpec& s : pRig->registry.paramSpecs(QStringLiteral("Judge"))) if (s.strKey == QStringLiteral("rule1Min")) nJudgeDec = s.nDecimals;
    // 20261111 ZJH 重进判定页（先点卡尺换回工作区，再点「判定」：进页那一刻重建总表）
    const auto fnReenter = [&] {
        pView->clickNode(kCal);
        pump(150);
        pSteps->clickStep(InspectStep::Judge);
        pump(250);
    };
    // 20261111 ZJH 选中总表里含 strA、strB 的那一行（返回行号，没有 = -1）
    const auto fnSelect = [&](const QString& strA, const QString& strB) {
        const int nRow = p3dRowOf(pSheet, strA, strB);
        if (nRow >= 0 && pTable) pTable->setCurrentCell(nRow, 0);
        return nRow;
    };
    // 20261111 ZJH ① 判定页 + 试跑一帧
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step");
    pump(250);
    emit pBar->trialRunClicked();
    expect(p3dUntil([&] { return pSheet->hasRowsFor(kCal) && pSheet->hasRowsFor(kCalc) && pSheet->hasRowsFor(kJudge); }, 20000), "after a trial run the caliper, judge and calc rows are in the sheet", pBar->hintText());
    double dCalBase = std::numeric_limits<double>::quiet_NaN(), dCalcBase = dCalBase, dJudgeBase = dCalBase;   // 20261111 ZJH 三项最近一次的实测（基准）
    QString strCalName;   // 20261111 ZJH 卡尺那一项的名字
    for (const quartz::abi::CheckItem& ci : pEd->trialCheckItems(QStringLiteral("S1"))) {
        if (ci.strNode == kCal && strCalName.isEmpty()) { strCalName = ci.strName; dCalBase = ci.dValue; }
        if (ci.strNode == kCalc && ci.strName == QStringLiteral("间距")) dCalcBase = ci.dValue;
        if (ci.strNode == kJudge && ci.strName == QStringLiteral("宽度复核")) dJudgeBase = ci.dValue;
    }
    expect(std::isfinite(dCalBase) && std::isfinite(dCalcBase) && std::isfinite(dJudgeBase), "the trial measured all three items",
           QStringLiteral("%1 %2 %3").arg(dCalBase).arg(dCalcBase).arg(dJudgeBase));
    expect(!pTolBtn->isEnabled() && pTolBtn->toolTip().contains(QStringLiteral("先选中一行")), "no row selected: the tolerance button is grey and says to select a row", pTolBtn->toolTip());
    const int nCalRow = fnSelect(kCal, strCalName);
    expect(nCalRow >= 0 && pTolBtn->isEnabled(), "selecting the caliper row lights the tolerance button", QString::number(nCalRow));
    {   // 20261111 ZJH 截图：④ 判定总表带「± 公差…」（选中卡尺行、按钮亮；离屏无中文字体会显示方块，看版式）。要截图时给环境变量 QUARTZ_S4_SHOT_DIR
        const QString strShot = qEnvironmentVariable("QUARTZ_S4_SHOT_DIR");
        if (!strShot.isEmpty()) pSheet->grab().save(strShot + QStringLiteral("/s4a_limit.png"));
    }
    // 20261111 ZJH ② 点它：对话框缺省 ±2、百分比；确定
    const QVariant varMin0 = fnParam(kCal, QStringLiteral("min")), varMax0 = fnParam(kCal, QStringLiteral("max"));   // 20261111 ZJH 点之前的方案值
    // 20261111 ZJH 对话框里按「用户」动作：读缺省、可选地改值与模式、点「写入」（嵌套事件循环里由定时器驱动）
    struct DlgProbe { bool bSeen = false; bool bDefaultsOk = false; };
    const auto fnDriveDialog = [](DlgProbe* pProbe, double dValue, bool bAbsolute) {
        // 20261111 ZJH S4 评审修复：轮询等对话框出现（armToleranceDialog：最多 5 s，没出现就放弃，不让 exec 永久挂住）
        armToleranceDialog([pProbe, dValue, bAbsolute](QDialog* pDlg) {
            auto* pSpin = pDlg->findChild<QDoubleSpinBox*>(QStringLiteral("tolSpin"));
            auto* pAbs = pDlg->findChild<QRadioButton*>(QStringLiteral("tolAbs"));
            auto* pPct = pDlg->findChild<QRadioButton*>(QStringLiteral("tolPct"));
            pProbe->bSeen = pSpin && pAbs && pPct;
            pProbe->bDefaultsOk = pProbe->bSeen && std::abs(pSpin->value() - 2.0) < 1e-9 && pPct->isChecked() && !pAbs->isChecked() && pSpin->prefix().contains(QStringLiteral("±"));
            if (pProbe->bSeen) {   // 20261111 ZJH 按要求改值与模式
                pSpin->setValue(dValue);
                if (bAbsolute) pAbs->setChecked(true);
            }
        }, true);
    };
    DlgProbe probe;   // 20261111 ZJH 对话框探针
    const int nIdx0 = pSession->stack()->index();
    fnDriveDialog(&probe, 2.0, false);
    pTolBtn->click();   // 20261111 ZJH 与人点同一条路
    pump(300);
    expect(probe.bSeen && probe.bDefaultsOk, "the tolerance dialog opens with +-2 and percent as defaults");
    const ToleranceRange want = toleranceRange(dCalBase, 2.0, true, nCalDec);   // 20261111 ZJH 期望：缺省 ±2%
    expect(std::abs(fnParam(kCal, QStringLiteral("min")).toDouble() - want.dMin) < 1e-9 && std::abs(fnParam(kCal, QStringLiteral("max")).toDouble() - want.dMax) < 1e-9,
           "the caliper limits are toleranceRange(latest value, 2, percent, the item's decimals)",
           QStringLiteral("%1 / %2 vs %3 / %4").arg(fnParam(kCal, QStringLiteral("min")).toDouble()).arg(fnParam(kCal, QStringLiteral("max")).toDouble()).arg(want.dMin).arg(want.dMax));
    const int nRowNow = p3dRowOf(pSheet, kCal, strCalName);
    expect(nRowNow >= 0 && pSheet->cellText(nRowNow, 1) == limitCellText(want.dMin, true, nCalDec) && pSheet->cellText(nRowNow, 3) == limitCellText(want.dMax, true, nCalDec),
           "the sheet shows the new limits", nRowNow >= 0 ? pSheet->cellText(nRowNow, 1) + QStringLiteral(" / ") + pSheet->cellText(nRowNow, 3) : QString());
    expect(pSession->stack()->index() == nIdx0 + 1, "both limits are one undo step", QString::number(pSession->stack()->index() - nIdx0));
    pWin->undoRedo(true);   // 20261111 ZJH 撤销一次
    pump(300);
    expect(fnParam(kCal, QStringLiteral("min")) == varMin0 && fnParam(kCal, QStringLiteral("max")) == varMax0, "one undo puts both limits back",
           fnParam(kCal, QStringLiteral("min")).toString() + QStringLiteral(" / ") + fnParam(kCal, QStringLiteral("max")).toString());
    pWin->undoRedo(false);   // 20261111 ZJH 重做
    pump(300);
    expect(std::abs(fnParam(kCal, QStringLiteral("min")).toDouble() - want.dMin) < 1e-9 && std::abs(fnParam(kCal, QStringLiteral("max")).toDouble() - want.dMax) < 1e-9, "redo writes both limits again");
    pWin->undoRedo(true);   // 20261111 ZJH 再撤回去（后面从原值起）
    pump(300);
    // 20261111 ZJH ③ 绝对模式：对话框里选「绝对值」+ 1.5
    fnSelect(kCal, strCalName);
    DlgProbe probeAbs;
    fnDriveDialog(&probeAbs, 1.5, true);
    pTolBtn->click();
    pump(300);
    const ToleranceRange wantAbs = toleranceRange(dCalBase, 1.5, false, nCalDec);
    expect(probeAbs.bDefaultsOk && std::abs(fnParam(kCal, QStringLiteral("min")).toDouble() - wantAbs.dMin) < 1e-9 && std::abs(fnParam(kCal, QStringLiteral("max")).toDouble() - wantAbs.dMax) < 1e-9,
           "absolute mode writes base -+ 1.5", QStringLiteral("%1 / %2 vs %3 / %4").arg(fnParam(kCal, QStringLiteral("min")).toDouble()).arg(fnParam(kCal, QStringLiteral("max")).toDouble()).arg(wantAbs.dMin).arg(wantAbs.dMax));
    pWin->undoRedo(true);
    pump(300);
    // 20261111 ZJH ③b 负公差取绝对值（对话框框不给负数，走总表入口）
    {
        const int nNeg = p3dRowOf(pSheet, kCal, strCalName);
        QString strWhy;
        const int nIdxNeg = pSession->stack()->index();
        expect(nNeg >= 0 && pSheet->applyTolerance(nNeg, -2.0, false, &strWhy), "a negative tolerance is accepted", strWhy);
        pump(300);
        const ToleranceRange wantNeg = toleranceRange(dCalBase, 2.0, false, nCalDec);
        expect(std::abs(fnParam(kCal, QStringLiteral("min")).toDouble() - wantNeg.dMin) < 1e-9 && std::abs(fnParam(kCal, QStringLiteral("max")).toDouble() - wantNeg.dMax) < 1e-9 && pSession->stack()->index() == nIdxNeg + 1,
               "a negative tolerance counts as its absolute value, one undo step");
        pWin->undoRedo(true);
        pump(300);
    }
    // 20261111 ZJH ④ 计算规则项：rules 原文那一条的 min / max，4 位小数，一步撤销
    {
        const int nRowC = fnSelect(kCalc, QStringLiteral("间距"));
        expect(nRowC >= 0 && pTolBtn->isEnabled(), "the calc rule row is selectable and the button is live");
        const int nIdxC = pSession->stack()->index();
        DlgProbe probeC;
        fnDriveDialog(&probeC, 2.0, false);
        pTolBtn->click();
        pump(300);
        const ToleranceRange wantC = toleranceRange(dCalcBase, 2.0, true, 4);
        expect(std::abs(fnRule(QStringLiteral("间距"), "min") - wantC.dMin) < 1e-9 && std::abs(fnRule(QStringLiteral("间距"), "max") - wantC.dMax) < 1e-9,
               "the calc rule's min / max in the rules text are toleranceRange(value, 2%, 4 digits)", fnParam(kCalc, QStringLiteral("rules")).toString());
        expect(pSession->stack()->index() == nIdxC + 1, "the calc rule's two limits are one undo step", QString::number(pSession->stack()->index() - nIdxC));
        pWin->undoRedo(true);
        pump(300);
        expect(std::abs(fnRule(QStringLiteral("间距"), "min") - 0.0) < 1e-9 && std::abs(fnRule(QStringLiteral("间距"), "max") - 1000.0) < 1e-9, "one undo puts the calc rule's limits back", fnParam(kCalc, QStringLiteral("rules")).toString());
        // 20261111 ZJH 判定规则项：rule1Min / rule1Max
        const int nRowJ = p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核"));
        QString strWhy;
        const int nIdxJ = pSession->stack()->index();
        expect(nRowJ >= 0 && pSheet->applyTolerance(nRowJ, 2.0, true, &strWhy), "the judge rule row takes a tolerance", strWhy);
        pump(300);
        const ToleranceRange wantJ = toleranceRange(dJudgeBase, 2.0, true, nJudgeDec);
        expect(std::abs(fnParam(kJudge, QStringLiteral("rule1Min")).toDouble() - wantJ.dMin) < 1e-9 && std::abs(fnParam(kJudge, QStringLiteral("rule1Max")).toDouble() - wantJ.dMax) < 1e-9 && pSession->stack()->index() == nIdxJ + 1,
               "the judge rule's rule1Min / rule1Max are written in one undo step",
               fnParam(kJudge, QStringLiteral("rule1Min")).toString() + QStringLiteral(" / ") + fnParam(kJudge, QStringLiteral("rule1Max")).toString());
        pWin->undoRedo(true);
        pump(300);
    }
    // 20261111 ZJH ⑥ 单行按图集：右键菜单「本行按图集定限」
    {
        quartz::ui::ItemStats stat;   // 20261111 ZJH 卡尺「宽度」的一份图集统计
        stat.strStation = QStringLiteral("S1");
        stat.strNode = kCal;
        stat.strName = strCalName;
        stat.strSource = kCal + QStringLiteral(".value");
        stat.n = 3;
        stat.nImages = 3;
        stat.dMin = 39.0;
        stat.dMax = 41.0;
        stat.dMean = 40.0;
        pWin->setImageSetStats(QStringLiteral("S1"), {stat});
        pump(100);
        fnReenter();
        const int nRowS = p3dRowOf(pSheet, kCal, strCalName);
        QMenu* pMenu = pSheet->makeRowMenu(nRowS);
        QAction* pSet = pMenu ? pMenu->findChild<QAction*>(QStringLiteral("limitRowImageSet")) : nullptr;
        expect(pSet && pSet->isEnabled(), "a row with image-set stats has a live 'this row from the image set' menu entry");
        const int nRowJ = p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核"));
        QMenu* pMenuJ = pSheet->makeRowMenu(nRowJ);
        QAction* pSetJ = pMenuJ ? pMenuJ->findChild<QAction*>(QStringLiteral("limitRowImageSet")) : nullptr;
        expect(pSetJ && !pSetJ->isEnabled() && pSetJ->toolTip().contains(QStringLiteral("图集统计")), "a row without stats has the entry grey and says why", pSetJ ? pSetJ->toolTip() : QString());
        QAction* pTolJ = pMenuJ ? pMenuJ->findChild<QAction*>(QStringLiteral("limitRowTolerance")) : nullptr;
        expect(pTolJ && pTolJ->isEnabled(), "the row menu also carries the tolerance entry");
        const QVariant varJMax0 = fnParam(kJudge, QStringLiteral("rule1Max"));   // 20261111 ZJH 别的行：判定规则上限
        const int nIdxS = pSession->stack()->index();
        quartz::ui::ItemStats st3 = stat;
        const LimitProposal wantS = proposeLimits(st3, 10.0, nCalDec);   // 20261111 ZJH 期望：边距缺省 10%
        if (pSet) pSet->trigger();   // 20261111 ZJH 与人点菜单项同一条路
        pump(300);
        expect(std::abs(fnParam(kCal, QStringLiteral("min")).toDouble() - wantS.dMin) < 1e-9 && std::abs(fnParam(kCal, QStringLiteral("max")).toDouble() - wantS.dMax) < 1e-9,
               "the single row's limits are the image-set algorithm (extremes +- 10% of the range)",
               QStringLiteral("%1 / %2 vs %3 / %4").arg(fnParam(kCal, QStringLiteral("min")).toDouble()).arg(fnParam(kCal, QStringLiteral("max")).toDouble()).arg(wantS.dMin).arg(wantS.dMax));
        expect(fnParam(kJudge, QStringLiteral("rule1Max")) == varJMax0, "no other row is touched by the single-row image set");
        expect(pSession->stack()->index() == nIdxS + 1, "the single-row image set is one undo step", QString::number(pSession->stack()->index() - nIdxS));
        pWin->undoRedo(true);
        pump(300);
        expect(fnParam(kCal, QStringLiteral("min")) == varMin0 && fnParam(kCal, QStringLiteral("max")) == varMax0, "one undo puts the single row back");
        delete pMenu;
        delete pMenuJ;
    }
    // 20261111 ZJH ⑤ 操作员（没有「修改参数」权限）：灰着说原因、被拒、方案与撤销栈不变
    {
        PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
        AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261111 ZJH 登录降权会把界面踢回生产态——强行摆回调机态，看总表对只读的口径（真机上操作员进不来调机态，这是宿主接线的核对）
        pump(300);
        fnReenter();
        const int nRowO = fnSelect(kCal, strCalName);
        const int nIdxO = pSession->stack()->index();
        const QVariant varMinO = fnParam(kCal, QStringLiteral("min")), varMaxO = fnParam(kCal, QStringLiteral("max"));
        expect(nRowO >= 0 && !pTolBtn->isEnabled() && pTolBtn->toolTip().contains(QStringLiteral("权限")), "an operator: the tolerance button is grey and says the permission is missing", pTolBtn->toolTip());
        QString strWhy;
        expect(nRowO >= 0 && !pSheet->applyTolerance(nRowO, 2.0, true, &strWhy) && strWhy.contains(QStringLiteral("权限")), "an operator's applyTolerance is refused with the reason", strWhy);
        QMenu* pMenuO = pSheet->makeRowMenu(nRowO);
        QAction* pTolO = pMenuO ? pMenuO->findChild<QAction*>(QStringLiteral("limitRowTolerance")) : nullptr;
        QAction* pSetO = pMenuO ? pMenuO->findChild<QAction*>(QStringLiteral("limitRowImageSet")) : nullptr;
        expect(pTolO && !pTolO->isEnabled() && pSetO && !pSetO->isEnabled(), "an operator's row menu entries are grey");
        expect(!pSheet->applyImageSetToRow(nRowO, &strWhy) && strWhy.contains(QStringLiteral("权限")), "an operator's single-row image set is refused", strWhy);
        pump(200);
        expect(fnParam(kCal, QStringLiteral("min")) == varMinO && fnParam(kCal, QStringLiteral("max")) == varMaxO && pSession->stack()->index() == nIdxO, "refused: the solution and the undo stack are unchanged");
        delete pMenuO;
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    }
    // 20261111 ZJH ⑦ 总表单独核：没有基准 / 只读 / 说明行的拒绝口径；一次写两个键、先下后上、整批发一个 limitsBatchWritten
    {
        auto* pLone = new LimitSheetPanel();   // 20261111 ZJH 故意不释放
        pLone->resize(800, 300);
        QStringList lstWrites;   // 20261111 ZJH 写入记录「键=值」（按顺序）
        int nBatches = 0;        // 20261111 ZJH 发了几次 limitsBatchWritten
        pLone->setWriteFn([&lstWrites](const QString&, const QString&, const QString& strKey, double dValue, double* pWritten, QString*) {
            lstWrites << QStringLiteral("%1=%2").arg(strKey).arg(dValue);
            if (pWritten) *pWritten = dValue;
            return true;
        });
        QObject::connect(pLone, &LimitSheetPanel::limitsBatchWritten, [&nBatches](const QString&, const QString&) { ++nBatches; });
        LimitSheetRow rowA;   // 20261111 ZJH 有基准的一行
        rowA.strNode = QStringLiteral("A");
        rowA.strItem = QStringLiteral("项A");
        rowA.strSource = QStringLiteral("A.v");
        rowA.keys.strMinKey = QStringLiteral("min");
        rowA.keys.strMaxKey = QStringLiteral("max");
        rowA.nDecimals = 1;
        rowA.dTolBase = 80.3;
        LimitSheetRow rowB = rowA;   // 20261111 ZJH 没有实测值的一行
        rowB.strNode = QStringLiteral("B");
        rowB.strItem = QStringLiteral("项B");
        rowB.strSource = QStringLiteral("B.v");
        rowB.dTolBase = std::numeric_limits<double>::quiet_NaN();
        LimitSheetRow rowC;   // 20261111 ZJH 说明行
        rowC.strNode = QStringLiteral("C");
        rowC.strItem = QStringLiteral("说明");
        rowC.bSelfJudged = true;
        pLone->setRows(QStringLiteral("S9"), {rowA, rowB, rowC}, QString());
        pLone->show();
        pump(50);
        auto* pLoneTable = pLone->findChild<QTableWidget*>();
        QPushButton* pLoneBtn = pLone->toleranceButton();
        pLoneTable->setCurrentCell(1, 0);   // 20261111 ZJH 没有实测值的一行
        expect(!pLoneBtn->isEnabled() && pLoneBtn->toolTip().contains(QStringLiteral("没有实测值")), "no latest value: the button is grey and says so", pLoneBtn->toolTip());
        QString strWhyB;
        expect(!pLone->applyTolerance(1, 2.0, true, &strWhyB) && strWhyB.contains(QStringLiteral("没有实测值")) && lstWrites.isEmpty() && nBatches == 0, "no latest value: refused, nothing written", strWhyB);
        pLoneTable->setCurrentCell(2, 0);   // 20261111 ZJH 说明行
        expect(!pLoneBtn->isEnabled() && pLoneBtn->toolTip().contains(QStringLiteral("没有可改的判定限参数")), "a remark row: grey and says there is nothing to change", pLoneBtn->toolTip());
        pLoneTable->setCurrentCell(0, 0);   // 20261111 ZJH 有基准的一行
        expect(pLoneBtn->isEnabled(), "a row with a base lights the button");
        expect(pLone->applyTolerance(0, 2.0, true), "a row with a base takes a tolerance");
        expect(lstWrites == QStringList({QStringLiteral("min=78.7"), QStringLiteral("max=81.9")}) && nBatches == 1, "min first then max, one batch signal", lstWrites.join(QStringLiteral(",")));
        pLone->setRows(QStringLiteral("S9"), {rowA, rowB, rowC}, QStringLiteral("没有「修改参数」权限"));   // 20261111 ZJH 只读
        pLoneTable->setCurrentCell(0, 0);
        lstWrites.clear();
        nBatches = 0;
        QString strWhyRo;
        expect(!pLoneBtn->isEnabled() && pLoneBtn->toolTip().contains(QStringLiteral("权限")), "read-only: the button is grey and says why", pLoneBtn->toolTip());
        expect(!pLone->applyTolerance(0, 2.0, true, &strWhyRo) && strWhyRo.contains(QStringLiteral("权限")) && lstWrites.isEmpty() && nBatches == 0, "read-only: refused, nothing written", strWhyRo);
        pLone->hide();
    }
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261111 ZJH 回生产态收尾
    pump(100);
    return g_nFails;   // 20261111 ZJH 失败数（0 = 全过）
}

// ============================================================================
// ============================================================================
// 20261112 ZJH 走查修复二评审修复 场景 judgestale（评审 B1 / I4 / 建议 5）：S1 = 图像源 → 卡尺 → 判定 / 计算（判定、计算读卡尺的值）。
//   ① 整组试跑：三个工具的行都是真值，实测列写「· 试跑」（没有图集 / 产线）
//   ② 改卡尺上限后只跑卡尺：卡尺行新值；判定、计算两行（沿用的旧值，上游改过）变缺值——判定列「缺值」、实测列「需重跑」、
//      「± 公差」置灰并说原因、步骤条把它们数作缺值而不是没过
// ============================================================================
int scenarioJudgeStale(const QString& strRoot) {
    const QString strImg = p3dWriteBarImage(strRoot);   // 20261112 ZJH 调机图
    const QString kSrc = QStringLiteral("图像源"), kCal = QStringLiteral("卡尺");   // 20261112 ZJH 节点名
    const QString kJudge = QStringLiteral("判定"), kCalc = QStringLiteral("计算");  // 20261112 ZJH 判定、计算两个工具
    auto* pRig = new DesignUiRig();   // 20261112 ZJH 故意不释放（进程收尾一把杀）
    expect(pRig->setUp(true, strRoot, [&](qv::Solution& sol) {
        qv::StationDef& st = sol.stations[0];   // 20261112 ZJH S1
        qv::FlowNode src;                       // 20261112 ZJH 图像源：单张图片
        src.strName = kSrc;
        src.strType = QStringLiteral("ImageSource");
        src.params.set(QStringLiteral("source"), QStringLiteral("file"));
        src.params.set(QStringLiteral("imageFile"), strImg);
        qv::FlowNode cal;                       // 20261112 ZJH 卡尺
        cal.strName = kCal;
        cal.strType = QStringLiteral("Caliper");
        qv::FlowNode judge;                     // 20261112 ZJH 判定工具一条规则（读卡尺的值）
        judge.strName = kJudge;
        judge.strType = QStringLiteral("Judge");
        judge.params.set(QStringLiteral("rule1Left"), kCal + QStringLiteral(".value"));
        judge.params.set(QStringLiteral("rule1Min"), 0.0);
        judge.params.set(QStringLiteral("rule1Max"), 1000.0);
        judge.params.set(QStringLiteral("rule1Name"), QStringLiteral("宽度复核"));
        qv::FlowNode calc;                      // 20261112 ZJH 计算工具一条规则（读卡尺的值）
        calc.strName = kCalc;
        calc.strType = QStringLiteral("Calc");
        calc.params.set(QStringLiteral("rules"), QStringLiteral(R"js([{"name": "间距", "expr": "{%1.value}", "min": 0, "max": 1000}])js").arg(kCal));
        st.flow.nodes << src << cal << judge << calc;
        st.flow.edges << qv::FlowEdge{kSrc, kCal} << qv::FlowEdge{kCal, kJudge} << qv::FlowEdge{kCal, kCalc};
    }), "rig set up");
    RunWindow* pWin = pRig->pWin.get();             // 20261112 ZJH 运行画面
    FlowEditController* pEd = pRig->pEditor.get();  // 20261112 ZJH 编辑器
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261112 ZJH 工程师
    AppSettings::setAutoRunOnChange(false);                                   // 20261112 ZJH 改参不自动重跑
    AppMode::instance().setMode(AppMode::Mode::Setup);                        // 20261112 ZJH 调机态
    pump(400);
    auto* pSheet = pWin->findChild<LimitSheetPanel*>();                  // 20261112 ZJH 上下限总表
    StepBar* pSteps = pWin->stepBar();                                   // 20261112 ZJH 步骤条
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());     // 20261112 ZJH 编辑器顶栏
    auto* pView = qobject_cast<ToolFlowView*>(pEd->toolFlowWidget());    // 20261112 ZJH 工具流程区
    expect(pSheet && pBar && pSteps && pView && pSheet->toleranceButton(), "limit sheet, editor bar, step bar, tool flow and the tolerance button found");
    if (!pSheet || !pBar || !pSteps || !pView || !pSheet->toleranceButton()) return g_nFails;
    QPushButton* pTolBtn = pSheet->toleranceButton();   // 20261112 ZJH 「± 公差…」
    auto* pTable = pSheet->findChild<QTableWidget*>();   // 20261112 ZJH 总表里的表格
    // 20261112 ZJH 重进判定页（先点卡尺换回工作区，再点「判定」：进页那一刻重建总表）
    const auto fnReenter = [&] {
        pView->clickNode(kCal);
        pump(150);
        pSteps->clickStep(InspectStep::Judge);
        pump(300);
    };
    // ---- 20261112 评审 I4：还没试跑时来一条产线记录（卡尺「宽度」10）——实测列的来源是「产线最近一件」，不能写「试跑」----
    {
        auto pPack = std::make_shared<qv::DisplayPack>();   // 20261112 ZJH 显示包
        quartz::abi::CheckItem ci;                           // 20261112 ZJH 卡尺「宽度」
        ci.strNode = kCal;
        ci.strName = QStringLiteral("宽度");
        ci.strSource = kCal + QStringLiteral(".value");
        ci.dValue = 10.0;
        ci.strUnit = QStringLiteral("px");
        ci.bOk = true;
        pPack->items << ci;
        pPack->bOk = true;
        RecordView rv;   // 20261112 ZJH 一条记录（不带帧）
        rv.strStation = QStringLiteral("S1");
        rv.nRunSeq = 1;
        rv.bOk = true;
        rv.bEngineOk = true;
        rv.bHasFrame = true;
        rv.pDisplay = pPack;
        StationCounters c;
        c.nRuns = 1;
        pWin->onFlushed(QStringLiteral("S1"), rv, c);
    }
    pump(200);
    expect(pSteps->clickStep(InspectStep::Judge), "click the judge step");
    pump(300);
    const int nRowLine = p3dRowOf(pSheet, kCal, QStringLiteral("宽度"));
    expect(nRowLine >= 0 && pSheet->cellText(nRowLine, 2).contains(QStringLiteral("产线最近一件")) && !pSheet->cellText(nRowLine, 2).contains(QStringLiteral("试跑")),
           "I4: a value that comes from the line's latest piece is labelled so, not as a trial value", nRowLine >= 0 ? pSheet->cellText(nRowLine, 2) : QStringLiteral("<no row>"));
    emit pBar->trialRunClicked();
    expect(p3dUntil([&] { return pSheet->hasRowsFor(kCal) && pSheet->hasRowsFor(kCalc) && pSheet->hasRowsFor(kJudge); }, 20000), "after a whole trial all three tools have rows", pBar->hintText());
    pump(300);
    const int nRowCal = p3dRowOf(pSheet, kCal, QStringLiteral("宽度")), nRowJudge = p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核")), nRowCalc = p3dRowOf(pSheet, kCalc, QStringLiteral("间距"));
    expect(nRowCal >= 0 && nRowJudge >= 0 && nRowCalc >= 0, "the three rows are found", QStringLiteral("%1 %2 %3").arg(nRowCal).arg(nRowJudge).arg(nRowCalc));
    if (nRowCal < 0 || nRowJudge < 0 || nRowCalc < 0) return g_nFails;
    // ---- ① 实测列写「试跑」（没有图集 / 产线）----
    expect(pSheet->cellText(nRowJudge, 2).contains(QStringLiteral("试跑")) && !pSheet->cellText(nRowJudge, 2).contains(QStringLiteral("未运行")), "1: the measured column shows the trial value (not 'not run')", pSheet->cellText(nRowJudge, 2));
    // ---- ② 改卡尺上限、只跑卡尺：判定、计算两行变缺值 ----
    QString strWhy;
    expect(pEd->setParamValue(kCal, QStringLiteral("max"), 777.0, &strWhy), "the caliper max is written", strWhy);
    QSignalSpy spyRun(pEd->findChild<LocalFlowRunner*>(), &LocalFlowRunner::finished);   // 20261112 ZJH 等这一轮回来
    QMetaObject::invokeMethod(pEd, "onRunOnlyNode", Qt::DirectConnection, Q_ARG(QString, kCal));   // 20261112 ZJH 只运行卡尺
    expect(p3dUntil([&] { return spyRun.count() >= 1; }, 20000), "the caliper-only run came back");
    pump(400);
    fnReenter();   // 20261112 ZJH 进页重建总表
    const int nRowCal2 = p3dRowOf(pSheet, kCal, QStringLiteral("宽度")), nRowJudge2 = p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核")), nRowCalc2 = p3dRowOf(pSheet, kCalc, QStringLiteral("间距"));
    expect(nRowCal2 >= 0 && nRowJudge2 >= 0 && nRowCalc2 >= 0 && pTable && pTable->rowCount() == 3, "2: the sheet did not shrink after a single-node run (3 rows)", pTable ? QString::number(pTable->rowCount()) : QString());
    if (nRowCal2 < 0 || nRowJudge2 < 0 || nRowCalc2 < 0) return g_nFails;
    expect(pSheet->verdictText(nRowCal2) != QStringLiteral("缺值"), "2: the re-run caliper row has a real verdict", pSheet->verdictText(nRowCal2));
    expect(pSheet->verdictText(nRowJudge2) == QStringLiteral("缺值") && pSheet->verdictText(nRowCalc2) == QStringLiteral("缺值"), "2: the judge and calc rows (they read the caliper) turn into missing values, not the old numbers",
           pSheet->verdictText(nRowJudge2) + QStringLiteral("/") + pSheet->verdictText(nRowCalc2));
    expect(pSheet->cellText(nRowJudge2, 2).contains(QStringLiteral("需重跑")), "2: their measured column says a rerun is needed", pSheet->cellText(nRowJudge2, 2));
    if (pTable) pTable->setCurrentCell(nRowJudge2, 0);
    pump(100);
    expect(!pTolBtn->isEnabled() && pTolBtn->toolTip().contains(QStringLiteral("上游改过")), "2: the tolerance button is grey for a voided value and says why", pTolBtn->toolTip());
    const InspectStepInfo sJudge = pSteps->steps().value(static_cast<int>(InspectStep::Judge));   // 20261112 ZJH 判定那一步
    expect(sJudge.strWhy.contains(QStringLiteral("缺值")) && !sJudge.strWhy.contains(QStringLiteral("没过")), "2: the judge step counts them as missing, not failed", sJudge.strWhy);
    expect(pSheet->cellText(nRowCal2, 2).contains(QStringLiteral("试跑")), "2: the trial-sourced value of the re-run caliper is labelled as a trial value", pSheet->cellText(nRowCal2, 2));
    // ---- ④ 复审 N3：「改参自动重跑」开着时，写卡尺上限后下游（判定 / 计算）自动补齐——补跑只发生一次、不循环 ----
    pView->clickNode(kCal);   // 20261112 ZJH 回到工具页：自动重跑只在调机画面（预览条 / 工作区）露着时跑，判定页上预览条藏着
    pump(300);
    AppSettings::setAutoRunOnChange(true);
    pump(150);
    QSignalSpy spyAuto(pEd->findChild<LocalFlowRunner*>(), &LocalFlowRunner::finished);   // 20261112 ZJH 数这之后落地了几轮
    expect(pEd->setParamValue(kCal, QStringLiteral("max"), 888.0, &strWhy), "N3: the caliper max is written with auto-run on", strWhy);
    QElapsedTimer tmN3; tmN3.start(); qint64 nFirstMs = -1;   // 20261112 ZJH 调试：第一轮多久落地
    expect(p3dUntil([&] { if (nFirstMs < 0 && spyAuto.count() >= 1) nFirstMs = tmN3.elapsed(); return spyAuto.count() >= 2; }, 30000), "N3: the caliper's own run and the follow-up fill both came back", QStringLiteral("count=%1 firstAt=%2ms").arg(spyAuto.count()).arg(nFirstMs));
    pump(2000);   // 20261112 ZJH 再等一阵：不该有第三轮（不循环）
    expect(spyAuto.count() == 2, "N3: the fill happens exactly once (caliper run + one fill), no loop", QString::number(spyAuto.count()));
    fnReenter();
    const int nRowJudge3 = p3dRowOf(pSheet, kJudge, QStringLiteral("宽度复核")), nRowCalc3 = p3dRowOf(pSheet, kCalc, QStringLiteral("间距"));
    expect(nRowJudge3 >= 0 && nRowCalc3 >= 0 && pSheet->verdictText(nRowJudge3) != QStringLiteral("缺值") && pSheet->verdictText(nRowCalc3) != QStringLiteral("缺值"),
           "N3: with auto-run on the downstream rows are filled again (not missing values)", nRowJudge3 >= 0 ? pSheet->verdictText(nRowJudge3) + QStringLiteral("/") + pSheet->verdictText(nRowCalc3) : QString());
    AppSettings::setAutoRunOnChange(false);
    return g_nFails;   // 20261112 ZJH 失败数（0 = 全过）
}

// 20261111 ZJH S4 评审修复 场景 judgetol2（总表单独核：不碰方案 / 编辑器，写回函数用记录的假函数）——
//   S2 逐个检测项的对话框写「N 个的中位数」；S3 对话框开着期间表刷新（基准变了 / 换了工位）：拒绝并说原因、什么都不写；S4 右键菜单按身份键找回行（行序变了也对）；
//   S5 写入后当前行恢复、按钮仍亮；S7 提示里写的是宿主钳位后的实际值；S8 计算规则行两个限值一次交、只写一次；S13 写入前现问权限；
//   菜单项文字带当前边距；右键走 customContextMenuRequested、菜单里「按 ± 公差…」真触发
// ============================================================================

int scenarioJudgeTol2() {
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261111 ZJH 工程师
    // 20261111 ZJH 一行（两边都有键）
    const auto fnRow = [](const QString& strNode, const QString& strItem, double dBase, int nDec) {
        LimitSheetRow row;
        row.strNode = strNode;
        row.strItem = strItem;
        row.strSource = strNode + QStringLiteral(".v");
        row.keys.strMinKey = QStringLiteral("min");
        row.keys.strMaxKey = QStringLiteral("max");
        row.nDecimals = nDec;
        row.dTolBase = dBase;
        return row;
    };
    auto* pLone = new LimitSheetPanel();   // 20261111 ZJH 故意不释放
    pLone->resize(900, 360);
    pLone->show();
    struct Rec { QStringList lstWrites; QStringList lstHints; int nRuleCalls = 0; double dRuleMin = 0, dRuleMax = 0; double dClamp = 1e18; };
    auto* pRec = new Rec();   // 20261111 ZJH 写回与提示记录
    pLone->setWriteFn([pRec](const QString& strSt, const QString& strNode, const QString& strKey, double dValue, double* pWritten, QString*) {
        if (pWritten) *pWritten = std::min(dValue, pRec->dClamp);   // 20261111 ZJH 宿主钳位
        pRec->lstWrites << QStringLiteral("%1/%2/%3=%4").arg(strSt, strNode, strKey).arg(std::min(dValue, pRec->dClamp));
        return true;
    });
    pLone->setWriteRuleFn([pRec](const QString&, const QString&, const QString&, double dMin, double dMax, QString*) {
        ++pRec->nRuleCalls;
        pRec->dRuleMin = dMin;
        pRec->dRuleMax = dMax;
        return true;
    });
    QObject::connect(pLone, &LimitSheetPanel::hintRequested, [pRec](const QString& strText, int) { pRec->lstHints << strText; });
    auto* pTab = pLone->findChild<QTableWidget*>();   // 20261111 ZJH 总表里的表格
    QPushButton* pBtn = pLone->toleranceButton();     // 20261111 ZJH 「± 公差…」

    // ---- S2：逐个检测的项：对话框写「3 个的中位数」 ----
    {
        LimitSheetRow row = fnRow(QStringLiteral("A"), QStringLiteral("宽度"), 12.0, 2);
        row.bPerInstance = true;
        row.nTolCount = 3;
        pLone->setRows(QStringLiteral("S1"), {row}, QString());
        pTab->setCurrentCell(0, 0);
        QString strLabel;
        armToleranceDialog([&strLabel](QDialog* pDlg) { for (QLabel* p : pDlg->findChildren<QLabel*>()) strLabel += p->text() + QLatin1Char('|'); }, false);
        pBtn->click();
        expect(strLabel.contains(QStringLiteral("3 个")) && strLabel.contains(QStringLiteral("中位数")), "S2: the dialog says the base is the median of 3 values", strLabel);
    }
    // ---- S3a：对话框开着期间表刷新、基准变了：拒绝并说原因、什么都不写 ----
    {
        pRec->lstWrites.clear();
        pRec->lstHints.clear();
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("宽度"), 50.0, 2)}, QString());
        pTab->setCurrentCell(0, 0);
        armToleranceDialog([pLone, &fnRow](QDialog*) { pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("宽度"), 99.0, 2)}, QString()); }, true);
        pBtn->click();
        expect(pRec->lstWrites.isEmpty() && !pRec->lstHints.isEmpty() && pRec->lstHints.last().contains(QStringLiteral("基准")), "S3a: the base changed while the dialog was open: refused, nothing written",
               pRec->lstHints.isEmpty() ? QString() : pRec->lstHints.last());
    }
    // ---- S3b：对话框开着期间换了工位（同名节点）：不写到另一个工位的同名节点、提示这一行已不在表里 ----
    {
        pRec->lstWrites.clear();
        pRec->lstHints.clear();
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("宽度"), 50.0, 2)}, QString());
        pTab->setCurrentCell(0, 0);
        armToleranceDialog([pLone, &fnRow](QDialog*) { pLone->setRows(QStringLiteral("S2"), {fnRow(QStringLiteral("A"), QStringLiteral("宽度"), 50.0, 2)}, QString()); }, true);
        pBtn->click();
        expect(pRec->lstWrites.isEmpty() && !pRec->lstHints.isEmpty() && pRec->lstHints.last().contains(QStringLiteral("已不在表里")), "S3b: the station changed while the dialog was open: nothing written to the other station",
               pRec->lstHints.isEmpty() ? QString() : pRec->lstHints.last());
    }
    // ---- S4：右键菜单是嵌套事件循环——行序变了，菜单项按身份键找回原来那一行 ----
    {
        pRec->lstWrites.clear();
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("甲"), 10.0, 2), fnRow(QStringLiteral("B"), QStringLiteral("乙"), 20.0, 2)}, QString());
        QMenu* pMenu = pLone->makeRowMenu(1);   // 20261111 ZJH 乙那一行的菜单
        QAction* pTol = pMenu ? pMenu->findChild<QAction*>(QStringLiteral("limitRowTolerance")) : nullptr;
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("B"), QStringLiteral("乙"), 20.0, 2), fnRow(QStringLiteral("A"), QStringLiteral("甲"), 10.0, 2)}, QString());   // 20261111 ZJH 菜单开着期间行序换了
        QString strTitle;
        armToleranceDialog([&strTitle](QDialog* pDlg) { strTitle = pDlg->windowTitle(); }, true);
        if (pTol) pTol->trigger();
        expect(strTitle.contains(QStringLiteral("乙")) && !pRec->lstWrites.isEmpty() && pRec->lstWrites.first().contains(QStringLiteral("/B/")), "S4: the menu entry finds its row by identity after the rows were reordered",
               strTitle + QStringLiteral(" ") + pRec->lstWrites.join(QStringLiteral(",")));
        delete pMenu;
    }
    // ---- S5：写入后当前行恢复、「± 公差…」仍亮 ----
    {
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("甲"), 10.0, 2), fnRow(QStringLiteral("B"), QStringLiteral("乙"), 20.0, 2)}, QString());
        pTab->setCurrentCell(1, 0);
        armToleranceDialog({}, true);
        pBtn->click();
        expect(pLone->currentRow() == 1 && pBtn->isEnabled(), "S5: after a write the current row is restored and the button stays live", QString::number(pLone->currentRow()));
    }
    // ---- S7：提示里写的是宿主钳位之后的实际值 ----
    {
        pRec->lstHints.clear();
        pRec->dClamp = 100.0;
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("甲"), 99.0, 2)}, QString());
        QString strWhy;
        expect(pLone->applyTolerance(0, 5.0, true, &strWhy), "S7: the write is accepted", strWhy);   // 20261111 ZJH 99 + 5% = 103.95，宿主钳到 100
        expect(!pRec->lstHints.isEmpty() && pRec->lstHints.last().contains(QStringLiteral("100")) && !pRec->lstHints.last().contains(QStringLiteral("103.95")), "S7: the hint shows the clamped value, not the computed one",
               pRec->lstHints.isEmpty() ? QString() : pRec->lstHints.last());
        pRec->dClamp = 1e18;
    }
    // ---- S8：计算规则行：两个限值一次交（一次写、不先写下限再写上限）----
    {
        LimitSheetRow row = fnRow(QStringLiteral("C"), QStringLiteral("间距"), 3.0, 4);
        row.keys.strMinKey = QStringLiteral("rules");
        row.keys.strMaxKey = QStringLiteral("rules");
        row.keys.strRuleItem = QStringLiteral("间距");
        row.dMin = 0.0;
        row.dMax = 1000.0;
        pLone->setRows(QStringLiteral("S1"), {row}, QString());
        pRec->nRuleCalls = 0;
        QString strWhy;
        expect(pLone->applyTolerance(0, 2.0, true, &strWhy), "S8: the rule row takes a tolerance", strWhy);
        expect(pRec->nRuleCalls == 1 && std::abs(pRec->dRuleMin - 2.94) < 1e-9 && std::abs(pRec->dRuleMax - 3.06) < 1e-9, "S8: both limits of a calc rule are handed over in one call",
               QStringLiteral("%1 calls %2 / %3").arg(pRec->nRuleCalls).arg(pRec->dRuleMin).arg(pRec->dRuleMax));
    }
    // ---- S13：写入前现问权限（setRows 之后才降权）----
    {
        pRec->lstWrites.clear();
        pLone->setRows(QStringLiteral("S1"), {fnRow(QStringLiteral("A"), QStringLiteral("甲"), 10.0, 2)}, QString());
        PermGuard::instance().login(QStringLiteral("op"), Role::Operator);   // 20261111 ZJH 表建好之后降权
        QString strWhy;
        expect(!pLone->applyTolerance(0, 2.0, true, &strWhy) && strWhy.contains(QStringLiteral("权限")) && pRec->lstWrites.isEmpty(), "S13: permission is asked at write time: refused after a logout, nothing written", strWhy);
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    }
    // ---- 菜单项文字带当前边距；右键走 customContextMenuRequested、菜单里「按 ± 公差…」真触发 ----
    {
        pRec->lstWrites.clear();
        LimitSheetRow row = fnRow(QStringLiteral("A"), QStringLiteral("甲"), 10.0, 2);
        row.bHasImageSet = true;
        row.imageSet.n = 3;
        row.imageSet.dMin = 9.0;
        row.imageSet.dMax = 11.0;
        row.imageSet.dMean = 10.0;
        pLone->setRows(QStringLiteral("S1"), {row}, QString());
        QMenu* pMenu = pLone->makeRowMenu(0);
        QAction* pSet = pMenu ? pMenu->findChild<QAction*>(QStringLiteral("limitRowImageSet")) : nullptr;
        expect(pSet && pSet->text().contains(QStringLiteral("边距")) && pSet->text().contains(QStringLiteral("10")), "the image-set entry's text carries the current margin", pSet ? pSet->text() : QString());
        delete pMenu;
        // 20261111 ZJH 右键：发 customContextMenuRequested（菜单 exec 是嵌套循环，用定时器在里面点「按 ± 公差…」）
        bool bMenuSeen = false;   // 20261111 ZJH 弹出过菜单、「按 ± 公差…」亮着
        QTimer::singleShot(150, qApp, [&bMenuSeen] {
            auto* pPop = qobject_cast<QMenu*>(QApplication::activePopupWidget());   // 20261111 ZJH 此刻弹着的菜单
            if (!pPop) return;
            QAction* pTolAct = pPop->findChild<QAction*>(QStringLiteral("limitRowTolerance"));
            bMenuSeen = pTolAct && pTolAct->isEnabled();
            if (pTolAct) pTolAct->trigger();   // 20261111 ZJH 点「按 ± 公差…」
            pPop->close();                     // 20261111 ZJH 菜单收起（exec 返回）
        });
        armToleranceDialog({}, true);
        emit pTab->customContextMenuRequested(pTab->visualRect(pTab->model()->index(0, 0)).center());
        pump(200);
        expect(bMenuSeen && !pRec->lstWrites.isEmpty(), "right-click opens the row menu and its tolerance entry really writes", QStringLiteral("%1 %2").arg(bMenuSeen).arg(pRec->lstWrites.size()));
    }
    pLone->hide();
    return g_nFails;   // 20261111 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 13）场景 p4prod：
// ① 没存过布局（出厂）：生产画面没有左栏工位节点栏，工位画面从左缘铺到右栏、两个工位左右并排，右栏照旧（判定块在上）；窗口最小尺寸不超过 1600 × 900；
// ② 存过的老布局（11-04 之前的检测出厂，带左栏）照原样读：从方案旁的文件读回来，左栏照旧在、画面照旧 2–8 列；
// ③ 「界面」页能把左栏加回来：控件库里工位节点栏可插（出厂视图里没有它），插进去点「完成」，生产画面上它就在插的地方
// ============================================================================
int scenarioP4Production(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261104 ZJH 两个本机工位 S1 / S2、带编辑器（调机态要开设计页）；故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();       // 20261104 ZJH 运行画面
    QWidget* pHost = pWin->panelHost();       // 20261104 ZJH 中央区
    PermGuard::instance().logout();           // 20261104 ZJH 操作员：看 view1（出厂两个视图一样）
    pump(150);
    auto* pRail = pWin->findChild<RailBar*>();          // 20261104 ZJH 左栏工位节点栏
    auto* pGrid = pWin->findChild<StationGrid*>();      // 20261104 ZJH 工位画面网格
    auto* pVerdict = pWin->findChild<VerdictBlock*>();  // 20261104 ZJH 判定块
    expect(pRail && pGrid && pVerdict && pHost, "built-in panels exist");
    if (!pRail || !pGrid || !pVerdict || !pHost) return g_nFails;
    // ---- ① 出厂 ----
    expect(pWin->uiDoc() == UiDoc(), "no saved layout: the run window holds the factory document");
    expect(!pRail->isVisible(), "factory: no station rail on the production screen");
    expect(pGrid->isVisible() && pGrid->geometry() == pRig->mapped(QRect(0, 0, 898, 800)), "factory: the station grid spans from the left edge to the right column",
           rectText(pGrid->geometry()) + QStringLiteral(" host ") + rectText(pHost->rect()));
    expect(pVerdict->isVisible() && pVerdict->geometry() == pRig->mapped(QRect(902, 0, 298, 198)), "factory: the right column is unchanged (verdict on top)", rectText(pVerdict->geometry()));
    QList<StationTile*> lstTiles;   // 20261104 ZJH 网格里上屏的格
    for (StationTile* p : pGrid->findChildren<StationTile*>()) {
        if (p->isVisible()) lstTiles << p;   // 20261104 ZJH 只认上屏的
    }
    std::sort(lstTiles.begin(), lstTiles.end(), [](StationTile* a, StationTile* b) { return a->x() < b->x(); });   // 20261104 ZJH 从左到右
    expect(lstTiles.size() == 2, "two stations: two tiles on screen", QString::number(lstTiles.size()));
    if (lstTiles.size() == 2) {   // 20261104 ZJH 两格才比位置
        const QRect rcA = lstTiles.at(0)->geometry(), rcB = lstTiles.at(1)->geometry();   // 20261104 ZJH 左格、右格（网格内坐标）
        expect(lstTiles.at(0)->station() == QStringLiteral("S1") && lstTiles.at(1)->station() == QStringLiteral("S2"), "S1 on the left, S2 on the right",
               lstTiles.at(0)->station() + QLatin1Char(',') + lstTiles.at(1)->station());
        expect(rcA.top() == rcB.top() && rcA.height() == rcB.height() && rcA.right() < rcB.left(), "the two stations sit side by side (same row, no overlap)",
               rectText(rcA) + QLatin1Char(' ') + rectText(rcB));
        expect(rcA.width() * 5 >= pGrid->width() * 2 && rcB.width() * 5 >= pGrid->width() * 2, "each tile takes about half the grid width", rectText(rcA) + QStringLiteral(" of ") + QString::number(pGrid->width()));
        // 20261104 ZJH P4 评审修复第 5 条：没有左栏，点格子照样切工位（格子 → 隐藏的左栏程序化选中 → 同左栏点行那一份切工位逻辑）。真鼠标按在格子上
        const auto fnClickTile = [](StationTile* pTile) {
            const QPointF pt(4, 4);   // 20261104 ZJH 格子左上角（顶部条）
            QMouseEvent press(QEvent::MouseButtonPress, pt, pTile->mapToGlobal(pt), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(pTile, &press);
            QMouseEvent release(QEvent::MouseButtonRelease, pt, pTile->mapToGlobal(pt), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(pTile, &release);
            pump(100);
        };
        fnClickTile(lstTiles.at(1));   // 20261104 ZJH 点右边 S2 那一格
        expect(!pRail->isVisible() && pWin->currentStation() == QStringLiteral("S2") && pRail->currentStation() == QStringLiteral("S2") && pGrid->selected() == QStringLiteral("S2"),
               "no rail on screen: clicking S2's tile switches to S2 (the hidden rail follows, the frame moves to the tile)",
               pWin->currentStation() + QLatin1Char(' ') + pRail->currentStation() + QLatin1Char(' ') + pGrid->selected());
        fnClickTile(lstTiles.at(0));   // 20261104 ZJH 点回 S1
        expect(pWin->currentStation() == QStringLiteral("S1") && pGrid->selected() == QStringLiteral("S1"), "clicking S1's tile switches back", pWin->currentStation() + QLatin1Char(' ') + pGrid->selected());
    }
    {   // 20261104 ZJH 窗口最小尺寸：去掉左栏后照样不超过台架窗口
        const QSize szMin = pWin->centralWidget() ? pWin->centralWidget()->minimumSizeHint() : QSize();   // 20261104 ZJH 中央区最小尺寸
        expect(szMin.isValid() && szMin.width() <= 1600 && szMin.height() <= 900, "factory production keeps the window minimum within 1600x900",
               QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
        expect(pWin->width() == 1600 && pWin->height() <= 900, "the window keeps 1600 x 900", QStringLiteral("%1 x %2").arg(pWin->width()).arg(pWin->height()));
    }
    devShot(pWin, "p4_production_factory");   // 20261104 ZJH 开发看样子：出厂生产画面

    // ---- ② 存过的老布局：11-04 之前的检测出厂（带左栏），像那时「界面」存下来的那样写在方案旁边，再按方案读回来 ----
    UiDoc docOld;   // 20261104 ZJH 两个视图的编号、名字、运行视图同出厂
    const QVector<UiWidget> vecOld{UiWidget{QStringLiteral("rail"), QStringLiteral("rail"), QRect(0, 0, 198, 800), {}},          // 20261104 ZJH 左栏 0–1 列通高
                                   UiWidget{QStringLiteral("image"), QStringLiteral("image"), QRect(202, 0, 696, 800), {}},       // 20261104 ZJH 画面 2–8 列
                                   UiWidget{QStringLiteral("verdict"), QStringLiteral("verdict"), QRect(902, 0, 298, 198), {}},   // 20261104 ZJH 判定块
                                   UiWidget{QStringLiteral("checks"), QStringLiteral("checks"), QRect(902, 202, 298, 396), {}},   // 20261104 ZJH 检查项
                                   UiWidget{QStringLiteral("sideTabs"), QStringLiteral("sideTabs"), QRect(902, 602, 298, 198), {}}};   // 20261104 ZJH 右栏页签
    for (UiView& v : docOld.vecViews) v.vecWidgets = vecOld;   // 20261104 ZJH 两个视图都是它
    docOld.nFactoryGen = kUiFactoryGenRail;   // 20261104 ZJH P4 评审修复第 1 条：那时存下的文件是带左栏那一代
    const QString strLayout = strRoot + QStringLiteral("/old.layout.json");   // 20261104 ZJH 方案旁那份
    QString strErr;   // 20261104 ZJH 存 / 读的说明
    expect(docOld.save(strLayout, &strErr), "the old layout file is written", strErr);
    pWin->setUiDoc(uiLoadDocFor(strLayout, QString(), &strErr));   // 20261104 ZJH 同组合根：方案旁那份在就只认它
    pump(250);
    const UiView* pV1 = pWin->uiDoc().view(QStringLiteral("view1"));   // 20261104 ZJH 读回来、随方案适配过的操作员视图
    expect(pV1 && pV1->find(QStringLiteral("rail")) && pV1->find(QStringLiteral("rail"))->rc == QRect(0, 0, 198, 800), "a saved layout with the rail keeps it (not swapped for the new factory)");
    expect(pRail->isVisible() && pRail->geometry() == pRig->mapped(QRect(0, 0, 198, 800)), "the saved layout shows the rail where it was", rectText(pRail->geometry()));
    expect(pGrid->isVisible() && pGrid->geometry() == pRig->mapped(QRect(202, 0, 696, 800)), "and the grid in columns 2-8 as before", rectText(pGrid->geometry()));

    // ---- ③ 「界面」页把左栏加回来 ----
    pWin->setUiDoc(UiDoc());   // 20261104 ZJH 回到没存过布局（出厂）
    pump(150);
    expect(!pRail->isVisible(), "back to the factory: no rail again");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261104 ZJH 工程师才能改界面
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261104 ZJH 设计页只在调机态开
    pump(300);
    auto* pLog = new SaveLog();   // 20261104 ZJH 存盘记录（不释放）
    pWin->openUiDesigner(designContext(pWin, pLog));
    showMainView(pWin);   // 20261110 ZJH R1：这个场景改的是主视图（打开落在工程师的运行视图 view2，先切回第 0 个）
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();   // 20261104 ZJH 设计页
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return g_nFails;
    QTreeWidgetItem* pItRail = libraryItem(pPage->library(), QStringLiteral("rail"));   // 20261104 ZJH 控件库里的工位节点栏
    expect(pItRail && (pItRail->flags() & Qt::ItemIsEnabled), "the factory view has no station rail: the library offers it");
    pPage->insertFromLibrary(QStringLiteral("rail"));   // 20261104 ZJH 同双击：插到左上角
    pump(100);
    const QRect rcRail = designRect(pPage, "rail");   // 20261104 ZJH 插进来的设计矩形
    expect(rcRail.isValid() && rcRail.width() > 0, "inserting puts the rail back into the view", rectText(rcRail));
    QPushButton* pFinish = nullptr;   // 20261104 ZJH 「完成」
    for (QPushButton* p : pPage->findChildren<QPushButton*>()) if (p->text() == QStringLiteral("完成")) pFinish = p;
    expect(pFinish != nullptr, "finish button exists");
    if (pFinish) pFinish->click();
    pump(200);
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261104 ZJH 生产态：操作员看 view1（设计页改的就是主视图）
    PermGuard::instance().logout();
    pump(250);
    expect(pRail->isVisible() && pRail->geometry() == pRig->mapped(rcRail), "production shows the rail where it was put in 界面", rectText(pRail->geometry()));
    expect(pLog->vecDocs.size() >= 1 && pLog->vecDocs.last().vecViews.at(0).find(QStringLiteral("rail")), "and the layout with the rail was saved");

    // ---- ④ 没存过布局、方案里来了装配工位又删光：先换装配出厂（左栏照旧），删光后回到没有左栏的新出厂（不落进存过布局那一代的带左栏检测出厂）----
    pWin->setUiDoc(UiDoc());   // 20261104 ZJH 回到没存过布局
    pump(100);
    qv::StationDef stAsm;   // 20261104 ZJH 一个装配工位（装配段是对象就算，isAssemblyStation 的口径）
    stAsm.strName = QStringLiteral("A1");
    stAsm.strExecutor = QStringLiteral("local");
    stAsm.trigger = qv::TriggerMode::Software;
    stAsm.extra.insert(QStringLiteral("assembly"), QJsonObject());
    pRig->sol.stations.push_back(stAsm);
    pWin->reloadStations();   // 20261104 ZJH 同组合根：工位整批换过之后重铺
    pump(200);
    expect(pWin->uiDoc().vecViews.at(0).vecWidgets == UiDoc::factoryDoc(true).vecViews.at(0).vecWidgets, "an assembly station arrives: the assembly factory (the rail stays for assembly)");
    pRig->sol.stations.removeLast();   // 20261104 ZJH 装配工位删光
    pWin->reloadStations();
    pump(200);
    expect(pWin->uiDoc() == UiDoc(), "the assembly station goes: back to the new factory without the rail");
    expect(!pRail->isVisible(), "and the production screen has no rail again");

    // ---- ⑤ 20261104 ZJH P4 评审修复第 1 条：没存过布局、装配方案里「界面」只改 view1、点「完成」——存下的 view2 是装配出厂；
    // 装配工位删光后 view2（工程师看的那屏）回到没有左栏的新出厂，按方案重读那份文件（重启）也一样（原来落进带左栏那一代，冒出左栏）----
    pWin->setUiDoc(UiDoc());   // 20261104 ZJH 没存过布局
    pRig->sol.stations.push_back(stAsm);   // 20261104 ZJH 装配工位来了
    pWin->reloadStations();
    pump(200);
    const QVector<UiWidget> vecAsmFactory = UiDoc::factoryDoc(true).vecViews.at(0).vecWidgets;   // 20261104 ZJH 装配出厂
    const QVector<UiWidget> vecNewFactory = UiDoc::factoryDoc(false).vecViews.at(0).vecWidgets;  // 20261104 ZJH 新检测出厂（没有左栏）
    expect(pWin->uiDoc().view(QStringLiteral("view2")) && pWin->uiDoc().view(QStringLiteral("view2"))->vecWidgets == vecAsmFactory, "with an assembly station view2 is the assembly factory");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261104 ZJH 工程师改界面
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    auto* pLog2 = new SaveLog();   // 20261104 ZJH 这一回的存盘记录（不释放）
    pWin->openUiDesigner(designContext(pWin, pLog2));
    showMainView(pWin);   // 20261110 ZJH R1：这个场景改的是主视图（打开落在工程师的运行视图 view2，先切回第 0 个）
    pump(200);
    UiDesignerPage* pPage2 = pWin->uiDesigner();   // 20261104 ZJH 设计页（重开过：重取）
    expect(pPage2 && pPage2->isOpen() && pPage2->session() && pPage2->session()->currentView().strId == QStringLiteral("view1"), "designer opened on view1");
    if (!pPage2 || !pPage2->isOpen()) return g_nFails;
    pPage2->insertFromLibrary(QStringLiteral("label"));   // 20261104 ZJH 只改 view1：插一个标签
    pump(100);
    QPushButton* pFinish2 = nullptr;   // 20261104 ZJH 「完成」
    for (QPushButton* p : pPage2->findChildren<QPushButton*>()) if (p->text() == QStringLiteral("完成")) pFinish2 = p;
    if (pFinish2) pFinish2->click();
    pump(200);
    const bool bSaved = !pLog2->vecDocs.isEmpty();   // 20261104 ZJH 存过
    expect(bSaved && pLog2->vecDocs.last().view(QStringLiteral("view1"))->find(QStringLiteral("label#1")) && pLog2->vecDocs.last().view(QStringLiteral("view2"))->vecWidgets == vecAsmFactory,
           "the saved document: view1 edited, view2 still the assembly factory");
    pRig->sol.stations.removeLast();   // 20261104 ZJH 装配工位删光
    pWin->reloadStations();
    pump(200);
    const UiView* pV2 = pWin->uiDoc().view(QStringLiteral("view2"));   // 20261104 ZJH 工程师看的那屏
    expect(pV2 && pV2->vecWidgets == vecNewFactory, "the assembly station goes: view2 back to the new factory without the rail", pV2 ? QString::number(pV2->vecWidgets.size()) : QString());
    expect(pWin->uiDoc().view(QStringLiteral("view1")) && pWin->uiDoc().view(QStringLiteral("view1"))->find(QStringLiteral("label#1")), "view1 keeps the edit");
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261104 ZJH 生产态：工程师看 view2
    pump(250);
    expect(pWin->runViewId() == QStringLiteral("view2") && !pRail->isVisible(), "the engineer's production screen (view2) has no rail", pWin->runViewId());
    if (bSaved) {   // 20261104 ZJH 重启：按方案重读存下的那份
        const QString strSaved = strRoot + QStringLiteral("/asm-once.layout.json");   // 20261104 ZJH 方案旁那份
        expect(pLog2->vecDocs.last().save(strSaved, &strErr), "the saved document is written", strErr);
        pWin->setUiDoc(uiLoadDocFor(strSaved, QString(), &strErr));
        pump(250);
        pV2 = pWin->uiDoc().view(QStringLiteral("view2"));
        expect(pV2 && pV2->vecWidgets == vecNewFactory && !pRail->isVisible(), "reading it back after a restart: view2 still without the rail");
    }
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261104 ZJH 调机界面重排 P4（设计 docs/superpowers/specs/2026-11-03-quartz-field-layout-design.md §4 P4，原型对照块 14）场景 newsolchips：
// 新建方案框检测行的相机 / 拍照位置列改成「小签 + ＋ 加相机 ▾」（台数 = 小签个数，替代原来的台数框）：
//   缺省一个小签（目录里空着的第一台）；下拉列目录里的相机与「空着（之后再接）」，本行已有的灰掉；选一台 = 多一个小签、× 可点；
//   「空着」起一个新名字（建成模拟相机，之后在图像源里接）；打新名字回车也收、不塞进列表；× 去掉一台、台数减一；只剩一台时 × 灰着并说为什么；
//   满 8 台下拉灰着并说上限；对位行不摆小签、拍照位置数照旧；建出来的工位相机 = 小签、每台一个图像源、绑的就是选的那几台
// ============================================================================
int scenarioNewSolutionChips(const QString& strRoot) {
    const QString strDir = strRoot + QStringLiteral("/recipesChips");   // 20261104 ZJH 配方目录（空）
    QDir().mkpath(strDir);   // 20261104 ZJH 要先在
    QJsonObject oCatalog;    // 20261104 ZJH 相机目录：两台真的 C1 / C2、一台模拟 Sim1
    oCatalog.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    oCatalog.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    oCatalog.insert(QStringLiteral("Sim1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    auto* pDlg = new NewSolutionDialog(oCatalog, strDir);   // 20261104 ZJH 不释放（_Exit 收尾）
    pDlg->show();
    pump(100);
    QComboBox* pAdd = pDlg->rowAddCamera(0);   // 20261104 ZJH 第 1 行的「＋ 加相机 ▾」
    expect(pAdd != nullptr && pAdd->isVisible(), "an inspection row has a + add camera drop-down");
    if (!pAdd) return g_nFails;
    expect(pDlg->rowChipCameras(0) == QStringList{QStringLiteral("C1")} && pDlg->rowChipText(0, 0) == QStringLiteral("C1"),
           "one chip to start with: the first free catalog camera", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    QToolButton* pX = pDlg->rowChipRemove(0, 0);   // 20261104 ZJH 唯一那个小签的 ×
    expect(pX && !pX->isEnabled() && pX->toolTip().contains(QStringLiteral("至少")), "a single chip cannot be removed: its x is greyed and says why",
           pX ? pX->toolTip() : QString());
    const int nC1 = pAdd->findData(QStringLiteral("C1"));                      // 20261104 ZJH 列表里的 C1
    const int nC2 = pAdd->findData(QStringLiteral("C2"));                      // 20261104 ZJH C2
    const int nSim = pAdd->findData(QStringLiteral("Sim1"));                   // 20261104 ZJH Sim1
    const int nEmpty = pAdd->findText(QStringLiteral("空着（之后再接）"));     // 20261104 ZJH 「空着」
    expect(nC1 >= 0 && nC2 >= 0 && nSim >= 0 && nEmpty >= 0 && pAdd->count() == 4, "the list has the three catalog cameras and 空着（之后再接）", QString::number(pAdd->count()));
    if (nC1 < 0 || nC2 < 0 || nSim < 0 || nEmpty < 0) return g_nFails;
    expect(pAdd->itemText(nSim) == QStringLiteral("模拟相机（Sim1）"), "a simulated catalog camera reads 模拟相机（Sim1）", pAdd->itemText(nSim));
    auto* pModel = qobject_cast<QStandardItemModel*>(pAdd->model());   // 20261104 ZJH 列表的模型（看哪项灰着）
    expect(pModel && !(pModel->item(nC1)->flags() & Qt::ItemIsEnabled) && (pModel->item(nC2)->flags() & Qt::ItemIsEnabled),
           "the camera already on the row is greyed in the list, the others are not");
    const int nItems = pAdd->count();   // 20261104 ZJH 列表原有几项
    const auto pick = [pAdd](int nIndex) {   // 20261104 ZJH 同用户在下拉里点一项
        pAdd->setCurrentIndex(nIndex);
        emit pAdd->activated(nIndex);
        pump(30);
    };
    pick(nC2);   // 20261104 ZJH 加 C2
    expect(pDlg->rowChipCameras(0) == (QStringList{QStringLiteral("C1"), QStringLiteral("C2")}), "picking C2 adds a second chip", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    expect(pAdd->currentText().isEmpty(), "the drop-down goes back to its prompt", pAdd->currentText());
    expect(pDlg->rowChipRemove(0, 0)->isEnabled() && pDlg->rowChipRemove(0, 1)->isEnabled(), "two chips: either can be removed");
    pick(nEmpty);   // 20261104 ZJH 加一个空着的
    expect(pDlg->rowChipCameras(0) == (QStringList{QStringLiteral("C1"), QStringLiteral("C2"), QStringLiteral("相机1")}), "空着 adds a slot under a new name that clashes with nothing",
           pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    expect(pDlg->rowChipText(0, 2).contains(QStringLiteral("空着")) && pDlg->rowChipText(0, 2).contains(QStringLiteral("相机1")), "the empty chip says it is empty and its name",
           pDlg->rowChipText(0, 2));
    {   // 20261104 ZJH 打一个新名字回车：收成小签，不塞进列表（原来相机格可以直接打目录里没有的名字，这条路留着）
        pAdd->lineEdit()->setText(QStringLiteral("顶相机"));
        QKeyEvent evEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(pAdd->lineEdit(), &evEnter);
        pump(50);
        expect(pDlg->rowChipCameras(0).value(3) == QStringLiteral("顶相机") && pAdd->count() == nItems && pAdd->currentText().isEmpty(),
               "a typed name becomes a chip and is not inserted into the list", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
        expect(pDlg->isVisible() && !QFileInfo::exists(qv::flowDirOf(strDir) + QStringLiteral("/方案1.flow.json")), "Enter in the add box neither creates nor closes");
    }
    pDlg->rowChipRemove(0, 1)->click();   // 20261104 ZJH × 去掉 C2（在它自己的点击信号里）
    pump(50);
    expect(pDlg->rowChipCameras(0) == (QStringList{QStringLiteral("C1"), QStringLiteral("相机1"), QStringLiteral("顶相机")}), "x removes that camera: one fewer",
           pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    for (int i = 0; i < 10 && pDlg->rowChipCount(0) < 8; ++i) pick(nEmpty);   // 20261104 ZJH 加到 8 台
    expect(pDlg->rowChipCount(0) == 8 && !pAdd->isEnabled() && pAdd->toolTip().contains(QStringLiteral("8")), "eight cameras: the drop-down is greyed and says the limit",
           QString::number(pDlg->rowChipCount(0)) + QLatin1Char(' ') + pAdd->toolTip());
    pick(nEmpty);   // 20261104 ZJH 灰着也程序化点一次：不加第 9 台
    expect(pDlg->rowChipCount(0) == 8, "no ninth camera even when forced", QString::number(pDlg->rowChipCount(0)));
    while (pDlg->rowChipCount(0) > 1 && pDlg->rowChipRemove(0, pDlg->rowChipCount(0) - 1)) {   // 20261104 ZJH 从后往前去掉，只留 C1
        pDlg->rowChipRemove(0, pDlg->rowChipCount(0) - 1)->click();
        pump(20);
    }
    expect(pDlg->rowChipCameras(0) == QStringList{QStringLiteral("C1")} && pAdd->isEnabled(), "back to one chip, the drop-down works again", pDlg->rowChipCameras(0).join(QLatin1Char(',')));
    pDlg->rowChipRemove(0, 0)->click();   // 20261104 ZJH 灰着点也不去掉最后一台
    pump(30);
    expect(pDlg->rowChipCount(0) == 1, "the last camera stays");
    pick(nC2);   // 20261104 ZJH 第 1 行定成 C1 + C2（选的两台）
    // 20261104 ZJH 第 2 行：缺省分到目录里还空着的 Sim1；换成「空着」
    pDlg->addRowButton()->click();
    pump(50);
    expect(pDlg->rowChipCameras(1) == QStringList{QStringLiteral("Sim1")}, "row 2 takes the catalog camera still free", pDlg->rowChipCameras(1).join(QLatin1Char(',')));
    QComboBox* pAdd2 = pDlg->rowAddCamera(1);   // 20261104 ZJH 第 2 行的下拉
    expect(pAdd2 != nullptr, "row 2 has its own drop-down");
    if (!pAdd2) return g_nFails;
    pAdd2->setCurrentIndex(pAdd2->findText(QStringLiteral("空着（之后再接）")));
    emit pAdd2->activated(pAdd2->findText(QStringLiteral("空着（之后再接）")));
    pump(30);
    pDlg->rowChipRemove(1, 0)->click();   // 20261104 ZJH 去掉 Sim1，只留空着的
    pump(50);
    expect(pDlg->rowChipCameras(1) == QStringList{QStringLiteral("相机1")}, "row 2: only the empty slot, named 相机1", pDlg->rowChipCameras(1).join(QLatin1Char(',')));
    // 20261104 ZJH 第 3 行：对位——不摆小签与下拉，拍照位置数照旧（缺省 4、步进 2），相机按点分（避开检测行的 C1 / C2 / 相机1）
    pDlg->addRowButton()->click();
    pump(50);
    pDlg->rowKind(2)->setCurrentIndex(1);
    pump(50);
    expect(pDlg->rowAddCamera(2) && !pDlg->rowAddCamera(2)->isVisible() && pDlg->rowChipRemove(2, 0) && !pDlg->rowChipRemove(2, 0)->isVisible(),
           "alignment row: no chips and no drop-down");
    // 20261107 ZJH S1：拍照位置数换成对位方式 + Mark 数 + 相机台数（缺省对治具、2 个 Mark、2 台 = 原来 4 个位置）
    expect(pDlg->rowAlignMode(2)->isVisible() && pDlg->rowAlignMode(2)->currentData().toString() == QStringLiteral("fixture") && pDlg->rowMarks(2)->value() == 2
               && pDlg->rowAlignCameraCount(2)->value() == 2,
           "alignment row: fixture mark, 2 Marks, 2 cameras (the old 4 positions)");
    expect(pDlg->rowAlignCameras(2)->isVisible() && pDlg->rowAlignCameras(2)->text().contains(QStringLiteral("Sim1、相机2")), "alignment cameras skip the inspection rows' cameras",
           pDlg->rowAlignCameras(2)->text());
    pDlg->createButton()->click();   // 20261104 ZJH 新建
    pump(50);
    expect(!pDlg->isVisible() && pDlg->result() == QDialog::Accepted, "created: the dialog closes accepted", pDlg->errorLabel()->text());
    qv::Solution flowBack;   // 20261104 ZJH 读回流程文件
    QString strErr;          // 20261104 ZJH 读不回的原因
    expect(flowBack.load(qv::flowDirOf(strDir) + QStringLiteral("/方案1.flow.json"), &strErr), "the flow file loads", strErr);
    const qv::StationDef* pSt1 = flowBack.station(QStringLiteral("工位1"));   // 20261104 ZJH 两台选的相机
    expect(pSt1 && pSt1->lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("C2")}), "row 1 built with the two picked cameras",
           pSt1 ? pSt1->lstCameras.join(QLatin1Char(',')) : QString());
    expect(pSt1 && pSt1->flow.nodes.size() == 2 && pSt1->flow.nodes[1].params.value(QStringLiteral("camera")).toString() == QStringLiteral("C2"),
           "an image source per camera, the second one bound to C2");
    expect(flowBack.cameras.value(QStringLiteral("C2")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Hik"), "a picked catalog camera is copied from the catalog");
    const qv::StationDef* pSt2 = flowBack.station(QStringLiteral("工位2"));   // 20261104 ZJH 空着的那个
    expect(pSt2 && pSt2->lstCameras == QStringList{QStringLiteral("相机1")} && pSt2->flow.nodes.size() == 1, "row 2 built with its empty slot as one camera and one image source",
           pSt2 ? pSt2->lstCameras.join(QLatin1Char(',')) : QString());
    expect(flowBack.cameras.value(QStringLiteral("相机1")).toObject().value(QStringLiteral("brand")).toString() == QStringLiteral("Sim"),
           "the empty slot is a simulated camera for now (connect the real one later in the image source)");
    const qv::StationDef* pAsm = flowBack.station(QStringLiteral("对位1"));   // 20261104 ZJH 对位行
    quartz::assembly::AssemblyDef def;   // 20261104 ZJH 读回装配定义
    const bool bAsm = pAsm && qv::isAssemblyStation(*pAsm) && quartz::assembly::assemblyDefOf(*pAsm, &def, &strErr);
    const auto nCalib = std::count_if(def.vecPositions.cbegin(), def.vecPositions.cend(), [](const quartz::assembly::AsmPosition& p) { return p.eRole == quartz::assembly::AsmRole::Calib; });
    expect(bAsm && def.vecPositions.size() - nCalib == 4 && def.vecPositions.value(0).strCamera == QStringLiteral("Sim1") && def.vecPositions.value(2).strCamera == QStringLiteral("相机2"),
           "the alignment row: four positions on Sim1 / 相机2 as shown", QString::number(def.vecPositions.size()));

    // ---- 20261104 ZJH P4 评审修复第 6、2 条：另开一个框——打的名字与本行重名、满 8 台截掉的，框里红字说一句（原来静默不加）；
    // 打了新名字没回车就点「新建」：先按回车那一套收成小签再建（原来名字丢掉、建出缺省那一台） ----
    const QString strDir2 = strRoot + QStringLiteral("/recipesChips2");   // 20261104 ZJH 另一个配方目录（空）
    QDir().mkpath(strDir2);
    auto* pDlg2 = new NewSolutionDialog(oCatalog, strDir2);   // 20261104 ZJH 不释放（_Exit 收尾）
    pDlg2->show();
    pump(100);
    QComboBox* pAddB = pDlg2->rowAddCamera(0);   // 20261104 ZJH 第 1 行的「＋ 加相机 ▾」
    expect(pAddB != nullptr && pDlg2->rowChipCameras(0) == QStringList{QStringLiteral("C1")}, "second dialog: one chip C1 to start with");
    if (!pAddB) return g_nFails;
    const auto fnEnter = [pAddB](const QString& strText) {   // 20261104 ZJH 在加相机框里打字回车
        pAddB->lineEdit()->setText(strText);
        QKeyEvent evEnter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(pAddB->lineEdit(), &evEnter);
        pump(50);
    };
    QLabel* pErr2 = pDlg2->errorLabel();   // 20261104 ZJH 框里的红字行
    // 20261104 ZJH ⑥a 打本行已有的 C1 回车：不加，红字说已经有了
    fnEnter(QStringLiteral("C1"));
    expect(pDlg2->rowChipCameras(0) == QStringList{QStringLiteral("C1")} && pErr2->isVisible() && pErr2->text().contains(QStringLiteral("C1")) && pErr2->text().contains(QStringLiteral("已经有")),
           "typing a camera the row already has: not added, the box says so", pErr2->text());
    // 20261104 ZJH ⑥b 打一个新名字回车：收下，那句话收起
    fnEnter(QStringLiteral("顶相机"));
    expect(pDlg2->rowChipCameras(0) == (QStringList{QStringLiteral("C1"), QStringLiteral("顶相机")}) && !pErr2->isVisible(), "a new name is added and the note goes away",
           pDlg2->rowChipCameras(0).join(QLatin1Char(',')) + QLatin1Char(' ') + pErr2->text());
    // 20261104 ZJH ⑥c 加到 7 台，再一次打两台（甲、乙）：甲是第 8 台收下，乙截掉——红字点名乙、说上限
    const int nEmpty2 = pAddB->findText(QStringLiteral("空着（之后再接）"));   // 20261104 ZJH 「空着」
    for (int i = 0; i < 10 && pDlg2->rowChipCount(0) < 7; ++i) {
        pAddB->setCurrentIndex(nEmpty2);
        emit pAddB->activated(nEmpty2);
        pump(20);
    }
    fnEnter(QStringLiteral("甲、乙"));
    const QStringList lstFull = pDlg2->rowChipCameras(0);   // 20261104 ZJH 此刻的 8 台
    expect(pDlg2->rowChipCount(0) == 8 && lstFull.value(7) == QStringLiteral("甲") && !lstFull.contains(QStringLiteral("乙")) && pErr2->isVisible()
               && pErr2->text().contains(QStringLiteral("乙")) && pErr2->text().contains(QStringLiteral("8")),
           "typing two names at seven cameras: the eighth is added, the ninth is cut and the box says so", lstFull.join(QLatin1Char(',')) + QLatin1Char(' ') + pErr2->text());
    while (pDlg2->rowChipCount(0) > 2 && pDlg2->rowChipRemove(0, pDlg2->rowChipCount(0) - 1)) {   // 20261104 ZJH 从后往前去掉，留 C1、顶相机
        pDlg2->rowChipRemove(0, pDlg2->rowChipCount(0) - 1)->click();
        pump(20);
    }
    expect(pDlg2->rowChipCameras(0) == (QStringList{QStringLiteral("C1"), QStringLiteral("顶相机")}) && !pErr2->isVisible(), "back to C1 and 顶相机; removing a camera puts the note away",
           pDlg2->rowChipCameras(0).join(QLatin1Char(',')) + QLatin1Char(' ') + pErr2->text());
    const QString strFlow2 = qv::flowDirOf(strDir2) + QStringLiteral("/方案1.flow.json");   // 20261104 ZJH 新建出来的流程文件
    // 20261104 ZJH ②a 框里打了本行已有的名字、没回车就点「新建」：收的时候撞了重名——说一句、不建（改了再点）
    pAddB->lineEdit()->setText(QStringLiteral("顶相机"));
    pDlg2->createButton()->click();
    pump(50);
    expect(pDlg2->isVisible() && !QFileInfo::exists(strFlow2) && pErr2->isVisible() && pErr2->text().contains(QStringLiteral("顶相机")) && pAddB->currentText().isEmpty(),
           "a duplicate left in the add box at 新建: the box says so and nothing is created", pErr2->text());
    // 20261104 ZJH ②b 打了新名字没回车就点「新建」：先收成小签再建——建出的工位绑的就是打的那台
    pAddB->lineEdit()->setText(QStringLiteral("侧相机"));
    pump(30);
    expect(pDlg2->rowChipCount(0) == 2, "typed but not entered: not a chip yet");
    pDlg2->createButton()->click();
    pump(50);
    expect(!pDlg2->isVisible() && pDlg2->result() == QDialog::Accepted, "新建 with a typed name: created", pErr2->text());
    qv::Solution flowBack2;   // 20261104 ZJH 读回流程文件
    expect(flowBack2.load(strFlow2, &strErr), "the second flow file loads", strErr);
    const qv::StationDef* pStT = flowBack2.station(QStringLiteral("工位1"));   // 20261104 ZJH 那一行建出的工位
    expect(pStT && pStT->lstCameras == (QStringList{QStringLiteral("C1"), QStringLiteral("顶相机"), QStringLiteral("侧相机")}), "the station is built with the typed camera too",
           pStT ? pStT->lstCameras.join(QLatin1Char(',')) : QString());
    expect(pStT && pStT->flow.nodes.size() == 3 && pStT->flow.nodes[2].params.value(QStringLiteral("camera")).toString() == QStringLiteral("侧相机"),
           "and its third image source is bound to the typed camera");
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// ============================================================================
// 20261107 ZJH S1 场景 newsolmarks（用户 11-07「单相机双位置时为什么是一个对象一个目标，我的产品上有两个 mark 这样都做不了」）：
// 新建方案框 / 加工位框的对位行「拍照位置数」换成「对位方式 + Mark 数 + 相机台数」——
//   缺省对治具上的固定 Mark、2 个 Mark、2 台相机（同原来 4 个位置）；相机台数没改过跟着 Mark 数、改过不跟；Mark 数上限按方式；
//   新建方案框：对基准 + 2 → 两行目标+对象点 1、2；对治具 + 2 → 目标1/2（拍一次）+ 对象1/2；对另一件 + 2 → 目标每次拍；单相机全挂它；
//   加工位框：对基准 + 3 + 1 台相机 → 交出去的那一行就是它，生成的表三行目标+对象挂同一台
// ============================================================================
int scenarioNewSolutionMarks(const QString& strRoot) {
    QJsonObject oCatalog;    // 20261107 ZJH 相机目录：C1、C2
    oCatalog.insert(QStringLiteral("C1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    oCatalog.insert(QStringLiteral("C2"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Hik")}});
    const QString strT = QString::number(static_cast<int>(quartz::assembly::AsmRole::Target));      // 20261107 ZJH 用途的整数写法
    const QString strO = QString::number(static_cast<int>(quartz::assembly::AsmRole::Object));
    const QString strR = QString::number(static_cast<int>(quartz::assembly::AsmRole::TargetRef));
    // 20261107 ZJH 三种方式各建一份方案：对位行、单相机、2 个 Mark——读回流程文件核位置表（标定点不列）
    struct Case {
        const char* szMode;    // 20261107 ZJH 下拉的键
        int nMarks;            // 20261107 ZJH Mark 数
        QString strWant;       // 20261107 ZJH 应有的生产行「名@相机/用途/点/每次拍」
    };
    const QVector<Case> vecCases = {
        {"ref", 2, QStringLiteral("上料1@C1/%1/1/0,上料2@C1/%1/2/0").arg(strR)},
        {"fixture", 2, QStringLiteral("目标1@C1/%1/1/0,对象1@C1/%2/1/0,目标2@C1/%1/2/0,对象2@C1/%2/2/0").arg(strT, strO)},
        {"other", 2, QStringLiteral("目标1@C1/%1/1/1,对象1@C1/%2/1/0,目标2@C1/%1/2/1,对象2@C1/%2/2/0").arg(strT, strO)},
        {"fixture", 1, QStringLiteral("目标1@C1/%1/1/0,对象1@C1/%2/1/0").arg(strT, strO)},   // 20261107 ZJH 1 个 Mark = 原来 2 个位置（Mark 数照框里的交出去）
    };
    bool bDefaultsChecked = false;   // 20261107 ZJH 缺省与联动只在第一份框里核
    for (const Case& c : vecCases) {
        const QString strDir = strRoot + QStringLiteral("/recipesMarks_") + QLatin1String(c.szMode) + QString::number(c.nMarks);   // 20261107 ZJH 每份一个配方目录
        QDir().mkpath(strDir);
        auto* pDlg = new NewSolutionDialog(oCatalog, strDir);   // 20261107 ZJH 不释放（_Exit 收尾）
        pDlg->show();
        pump(80);
        pDlg->rowKind(0)->setCurrentIndex(1);   // 20261107 ZJH 第 1 行改成对位
        pump(50);
        QComboBox* pMode = pDlg->rowAlignMode(0);
        QSpinBox* pMarks = pDlg->rowMarks(0);
        QSpinBox* pCams = pDlg->rowAlignCameraCount(0);
        expect(pMode && pMarks && pCams && pMode->isVisible() && pMarks->isVisible() && pCams->isVisible(), "alignment row: mode, Mark count and camera count shown");
        if (!pMode || !pMarks || !pCams) return g_nFails;
        if (!bDefaultsChecked) {   // 20261107 ZJH 缺省与联动
            bDefaultsChecked = true;
            expect(pMode->currentData().toString() == QStringLiteral("fixture") && pMarks->value() == 2 && pCams->value() == 2,
                   "defaults: fixture mark, 2 Marks, 2 cameras (the old 4 positions)", pMode->currentData().toString());
            expect(pDlg->rowAlignCameras(0)->text().contains(QStringLiteral("C1、C2")), "two cameras assigned: C1、C2", pDlg->rowAlignCameras(0)->text());
            expect(pMode->count() == 3 && pMode->toolTip().contains(QStringLiteral("搜索区")), "three modes; the tip says each Mark frames its own search area", pMode->toolTip());
            expect(pMarks->maximum() == quartz::assembly::asmAlignMaxMarks(quartz::assembly::AsmAlignMode::Fixture), "the Mark count stops at the mode's maximum",
                   QString::number(pMarks->maximum()));
            pMarks->setValue(3);   // 20261107 ZJH 相机台数没改过：跟着
            pump(30);
            expect(pCams->value() == 3 && pCams->maximum() == 3, "an untouched camera count follows the Mark count", QString::number(pCams->value()));
            pCams->setValue(1);    // 20261107 ZJH 用户改过：之后不跟
            pump(30);
            pMarks->setValue(4);
            pump(30);
            expect(pCams->value() == 1 && pCams->maximum() == 4, "a camera count the user set stays when the Mark count changes", QString::number(pCams->value()));
            expect(pDlg->rowAlignCameras(0)->text().contains(QStringLiteral("相机：C1（")), "one camera assigned", pDlg->rowAlignCameras(0)->text());
            pMarks->setValue(pMarks->maximum() + 1);   // 20261107 ZJH 超上限：框自己钳住
            pump(30);
            expect(pMarks->value() == pMarks->maximum(), "the Mark count is clamped at the maximum", QString::number(pMarks->value()));
        }
        pMode->setCurrentIndex(pMode->findData(QLatin1String(c.szMode)));   // 20261107 ZJH 选这种方式
        pMarks->setValue(c.nMarks);   // 20261107 ZJH 这一份的 Mark 数
        pCams->setValue(1);    // 20261107 ZJH 单相机
        pump(30);
        expect(pDlg->rowAlignCameras(0)->text().contains(QStringLiteral("相机：C1（")), "single camera: C1", pDlg->rowAlignCameras(0)->text());
        pDlg->createButton()->click();   // 20261107 ZJH 新建
        pump(80);
        expect(!pDlg->isVisible() && pDlg->result() == QDialog::Accepted, "created: the dialog closes accepted", pDlg->errorLabel()->text());
        qv::Solution flowBack;   // 20261107 ZJH 读回流程文件
        QString strErr;
        expect(flowBack.load(qv::flowDirOf(strDir) + QStringLiteral("/方案1.flow.json"), &strErr), "the flow file loads", strErr);
        const qv::StationDef* pAsm = flowBack.station(QStringLiteral("对位1"));
        quartz::assembly::AssemblyDef def;
        const bool bAsm = pAsm && qv::isAssemblyStation(*pAsm) && quartz::assembly::assemblyDefOf(*pAsm, &def, &strErr);
        QStringList lstRows;   // 20261107 ZJH 生产行（标定点不列）
        int nCalib = 0;        // 20261107 ZJH 标定点
        for (const quartz::assembly::AsmPosition& p : def.vecPositions) {
            if (p.eRole == quartz::assembly::AsmRole::Calib) {
                ++nCalib;
                continue;
            }
            lstRows << QStringLiteral("%1@%2/%3/%4/%5").arg(p.strName, p.strCamera).arg(static_cast<int>(p.eRole)).arg(p.nPoint).arg(p.bTargetEvery ? 1 : 0);
        }
        std::printf("info %s rows=%s calib=%d\n", c.szMode, qPrintable(lstRows.join(QLatin1Char(','))), nCalib);
        expect(bAsm && lstRows.join(QLatin1Char(',')) == c.strWant, "the built position table matches the mode", QLatin1String(c.szMode) + QStringLiteral(": ") + lstRows.join(QLatin1Char(',')));
        expect(nCalib == 1, "one calib point for the single camera", QString::number(nCalib));
        if (QLatin1String(c.szMode) == QLatin1String("ref")) {
            expect(!def.sections.bLoop && !def.sections.bRecheck, "reference: loop and recheck off (the feed preset)");
        }
    }
    // ---- 加工位框：对基准 + 3 + 1 台相机 → 交出去的那一行（Mark 数不用缺省的 2：核得出框里的数交出去了） ----
    auto pRow = std::make_shared<NewStationRow>();   // 20261107 ZJH 框交出去的那一行
    auto* pAdd = new AddStationDialog(oCatalog, {}, {QStringLiteral("C1")}, [pRow](const NewStationRow& row, QString*) {
        *pRow = row;    // 20261107 ZJH 记下
        return true;    // 20261107 ZJH 装作加成了
    });
    pAdd->show();
    pump(80);
    pAdd->kindCombo()->setCurrentIndex(1);   // 20261107 ZJH 对位
    pump(30);
    expect(pAdd->alignModeCombo()->isVisible() && pAdd->marksSpin()->isVisible() && pAdd->alignCameraCountSpin()->isVisible(), "add station: mode, Mark count and camera count shown");
    expect(pAdd->alignModeCombo()->currentData().toString() == QStringLiteral("fixture") && pAdd->marksSpin()->value() == 2 && pAdd->alignCameraCountSpin()->value() == 2,
           "add station defaults: fixture mark, 2 Marks, 2 cameras");
    pAdd->alignModeCombo()->setCurrentIndex(pAdd->alignModeCombo()->findData(QStringLiteral("ref")));
    pAdd->marksSpin()->setValue(3);
    pump(30);
    expect(pAdd->alignCameraCountSpin()->value() == 3, "add station: an untouched camera count follows the Mark count", QString::number(pAdd->alignCameraCountSpin()->value()));
    pAdd->alignCameraCountSpin()->setValue(1);
    pump(30);
    expect(pAdd->alignCamerasLabel()->text().contains(QStringLiteral("相机：C2（")), "the taken C1 is skipped: C2", pAdd->alignCamerasLabel()->text());
    pAdd->createButton()->click();
    pump(50);
    expect(pRow->bAlign && pRow->eAlignMode == quartz::assembly::AsmAlignMode::Reference && pRow->nMarks == 3 && pRow->lstCameras == QStringList{QStringLiteral("C2")},
           "the row handed over: reference, 3 Marks, camera C2", pRow->lstCameras.join(QLatin1Char(',')));
    const quartz::assembly::AssemblyDef defAdd = newAlignDef(pRow->eAlignMode, pRow->nMarks, pRow->lstCameras, pRow->strTemplate, pRow->strPlatform);
    QStringList lstAdd;   // 20261107 ZJH 生产行
    for (const quartz::assembly::AsmPosition& p : defAdd.vecPositions) {
        if (p.eRole != quartz::assembly::AsmRole::Calib) lstAdd << QStringLiteral("%1@%2/%3/%4").arg(p.strName, p.strCamera).arg(static_cast<int>(p.eRole)).arg(p.nPoint);
    }
    expect(lstAdd.join(QLatin1Char(',')) == QStringLiteral("上料1@C2/%1/1,上料2@C2/%1/2,上料3@C2/%1/3").arg(strR), "add station builds three target+object rows on the one camera",
           lstAdd.join(QLatin1Char(',')));
    return g_nFails;
}

// 20261109 ZJH G1：设计页当前视图里第一个工位画面（内建网格）控件的编号（没有 = 空）
QString imageWidgetId(UiDesignerPage* pPage) {
    if (!pPage || !pPage->session()) return QString();   // 20261109 ZJH 没开着
    for (const UiWidget& w : pPage->session()->currentView().vecWidgets) {   // 20261109 ZJH 逐个控件
        if (w.strKind == QLatin1String(PanelId::kImage)) return w.strId;   // 20261109 ZJH 是工位画面
    }
    return QString();   // 20261109 ZJH 这一视图里没有
}

// 20261109 ZJH G1：生产网格此刻每一格标题条上那句（直接问 StationGrid，不经 RunWindow::gridTileTitles——用例自己的对照）
QStringList productionTileTitles(RunWindow* pWin) {
    QStringList lst;   // 20261109 ZJH 网格顺序
    StationGrid* pGrid = pWin->findChild<StationGrid*>();   // 20261109 ZJH 每次现找（重铺之后不赌旧指针）
    if (!pGrid) return lst;   // 20261109 ZJH 没有网格
    for (const QString& strKey : pGrid->stations()) lst << pGrid->tileTitle(strKey);   // 20261109 ZJH 逐格读标题条
    return lst;   // 20261109 ZJH 交回
}

// 20261109 ZJH G1：骨架格子的标题表
QStringList cellTitles(const QVector<UiGridCell>& vecCells) {
    QStringList lst;   // 20261109 ZJH 按格子先后
    for (const UiGridCell& c : vecCells) lst << c.strTitle;
    return lst;   // 20261109 ZJH 交回
}

// 20261109 ZJH G1：骨架格子的行数 / 列数（不同的 y / 不同的 x 各几个）
GridShape cellShape(const QVector<UiGridCell>& vecCells) {
    QSet<int> setX, setY;   // 20261109 ZJH 取整到像素后的左边 / 上边
    for (const UiGridCell& c : vecCells) {
        setX.insert(qRound(c.rc.x()));
        setY.insert(qRound(c.rc.y()));
    }
    return GridShape{static_cast<int>(setY.size()), static_cast<int>(setX.size())};   // 20261109 ZJH 行 = 不同的上边，列 = 不同的左边
}

// 20261109 ZJH G1（用户 11-09 14:06「界面这个和生产主界面显示不一致」）场景 designergrid：用户现场那份装配方案——对位1（装配工位）+ 五个位置工位
// 目标1 / 对象1 / 目标2 / 对象2 / 标定点1 全在 Cam1。生产网格：装配工位不占格、同一台相机的位置工位合成一格 → 1 格；「界面」设计页的工位画面骨架
// 原来按本机工位一个一格（6 格）。核：① 骨架格子的标题与生产 StationGrid 的格子标题逐格相等、格数相等（1 格，不是 6）；② 再加一个普通检测工位
// 重铺：2 格、横排 1×2（gridShape）；③ 组合根没给网格标题（老调用方）：退回本机工位名一个一格，行列也照 gridShape
int scenarioDesignerGrid(const QString& strRoot) {
    const QString kAlign = QStringLiteral("对位1");   // 20261109 ZJH 装配工位名（同用户现场）
    const QString kCam = QStringLiteral("Cam1");      // 20261109 ZJH 五个位置共用的相机
    // 20261109 ZJH 方案换成用户现场那份（台架缺省的 S1 / S2 不要）
    const auto fnAsm = [&kAlign, &kCam](qv::Solution& sol) {
        sol.stations.clear();      // 20261109 ZJH 去掉台架的两个检测工位
        sol.stations.reserve(16);  // 20261109 ZJH 后面再加一个工位时不搬家（窗口 / 编辑器手里的工位引用不失效）
        sol.cameras.insert(kCam, QJsonObject());   // 20261109 ZJH 方案的相机段（拍照位置表引用它）
        quartz::assembly::AssemblyDef def;         // 20261109 ZJH 拍照位置表：五个位置全在 Cam1
        struct Pos { const char* szName; quartz::assembly::AsmRole eRole; int nPoint; };
        const Pos arrPos[] = {{"目标1", quartz::assembly::AsmRole::Target, 1}, {"对象1", quartz::assembly::AsmRole::Object, 1},
                              {"目标2", quartz::assembly::AsmRole::Target, 2}, {"对象2", quartz::assembly::AsmRole::Object, 2},
                              {"标定点1", quartz::assembly::AsmRole::Calib, 0}};
        for (const Pos& p : arrPos) {   // 20261109 ZJH 逐行
            quartz::assembly::AsmPosition pos;
            pos.strName = QString::fromUtf8(p.szName);
            pos.strCamera = kCam;
            pos.eRole = p.eRole;
            pos.nPoint = p.nPoint;
            pos.strStation = kAlign + QStringLiteral("·") + pos.strName;   // 20261109 ZJH 位置工位名「对位1·目标1」
            def.vecPositions.push_back(pos);
        }
        qv::StationDef stAsm;   // 20261109 ZJH 装配工位（节拍帧，生产网格不给它格子）
        stAsm.strName = kAlign;
        stAsm.strExecutor = QStringLiteral("local");
        stAsm.trigger = qv::TriggerMode::Software;
        quartz::assembly::storeAssemblyDef(&stAsm, def);
        sol.stations.push_back(stAsm);
        for (const quartz::assembly::AsmPosition& pos : def.vecPositions) {   // 20261109 ZJH 五个位置工位（方案顺序 = 表顺序）
            qv::StationDef st;
            st.strName = pos.strStation;
            st.strExecutor = QStringLiteral("local");
            st.trigger = qv::TriggerMode::Software;
            st.lstCameras = {kCam};
            st.extra.insert(QLatin1String(quartz::assembly::kPositionOwnerKey), kAlign);   // 20261109 ZJH 归对位1
            sol.stations.push_back(st);
        }
    };
    auto* pRig = new DesignUiRig();   // 20261109 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot, fnAsm), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261109 ZJH 工程师：能改界面
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261109 ZJH 调机态（「界面」入口只在调机态）
    pump(300);
    // 20261109 ZJH 组合根同口径的上下文：本机工位全列（工位下拉照旧），网格标题取运行画面的
    const auto fnContext = [pWin, pRig](SaveLog* pLog) {
        UiDesignContext ctx = designContext(pWin, pLog);
        ctx.lstStations.clear();
        for (const qv::StationDef& st : pRig->sol.stations) ctx.lstStations << st.strName;   // 20261109 ZJH 全是本机工位
        return ctx;
    };
    auto* pLog = new SaveLog();   // 20261109 ZJH 存盘记录（故意不释放）

    // 20261109 ZJH ① 只有对位1：生产 1 格，骨架也 1 格、标题一字不差
    const QStringList lstProd1 = productionTileTitles(pWin);   // 20261109 ZJH 生产网格的格子标题
    expect(lstProd1 == QStringList{QStringLiteral("对位1 · Cam1 · 目标1、对象1、目标2、对象2 · 软触发")}, "production: the five positions on Cam1 share one tile",
           lstProd1.join(QLatin1Char('|')));
    expect(pWin->gridTileTitles() == lstProd1, "the run window hands over exactly the grid's tile titles", pWin->gridTileTitles().join(QLatin1Char('|')));
    const UiDesignContext ctx1 = fnContext(pLog);
    expect(ctx1.lstStations.size() == 6, "six local stations (assembly + five positions)", QString::number(ctx1.lstStations.size()));
    pWin->openUiDesigner(ctx1);
    pump(300);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened");
    if (!pPage || !pPage->isOpen()) return g_nFails;
    const QString strImg = imageWidgetId(pPage);   // 20261109 ZJH 工位画面控件
    expect(!strImg.isEmpty(), "the run view has the station image grid");
    const QVector<UiGridCell> vec1 = pPage->canvas()->skeletonCells(strImg);
    expect(cellTitles(vec1) == lstProd1, "the designer skeleton draws the production tiles cell by cell, not one per station",
           QStringLiteral("%1 cells: ").arg(vec1.size()) + cellTitles(vec1).join(QLatin1Char('|')));
    expect(vec1.size() == 1 && pPage->canvas()->previewOf(strImg) && vec1.first().rc.width() > pPage->canvas()->previewOf(strImg)->width() - 2,
           "one cell fills the skeleton");
    pWin->closeUiDesigner();   // 20261109 ZJH 收页（存完再关）
    pump(200);

    // 20261109 ZJH ② 再加一个普通检测工位并重铺：生产 2 格（合格格 + 检测1），骨架同样 2 格、横排 1×2
    qv::StationDef stPlain;
    stPlain.strName = QStringLiteral("检测1");
    stPlain.strExecutor = QStringLiteral("local");
    stPlain.trigger = qv::TriggerMode::Software;
    pRig->sol.stations.push_back(stPlain);
    pWin->reloadStations();   // 20261109 ZJH 与「加工位」同一条重铺路
    pump(400);
    const QStringList lstProd2 = productionTileTitles(pWin);
    expect(lstProd2 == (QStringList{lstProd1.value(0), QStringLiteral("检测1 · 软触发")}), "production: the merged tile plus the inspection tile",
           lstProd2.join(QLatin1Char('|')));
    const UiDesignContext ctx2 = fnContext(pLog);
    pWin->openUiDesigner(ctx2);
    pump(300);
    pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened again");
    if (!pPage || !pPage->isOpen()) return g_nFails;
    const QString strImg2 = imageWidgetId(pPage);
    const QVector<UiGridCell> vec2 = pPage->canvas()->skeletonCells(strImg2);
    expect(cellTitles(vec2) == lstProd2, "two cells with the production titles, not seven stations",
           QStringLiteral("%1 cells: ").arg(vec2.size()) + cellTitles(vec2).join(QLatin1Char('|')));
    const GridShape shape2 = cellShape(vec2);
    expect(shape2.nRows == gridShape(2).nRows && shape2.nCols == gridShape(2).nCols, "two cells side by side like the production grid (1 x 2)",
           QStringLiteral("%1 x %2").arg(shape2.nRows).arg(shape2.nCols));
    pWin->closeUiDesigner();
    pump(200);

    // 20261109 ZJH ③ 老调用方没给网格标题：退回本机工位名一个一格（7 个），行列照 gridShape(7) = 3 × 3
    UiDesignContext ctx3 = fnContext(pLog);
    ctx3.lstGridTitles.clear();
    pWin->openUiDesigner(ctx3);
    pump(300);
    pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen(), "designer opened without grid titles");
    if (!pPage || !pPage->isOpen()) return g_nFails;
    const QVector<UiGridCell> vec3 = pPage->canvas()->skeletonCells(imageWidgetId(pPage));
    expect(cellTitles(vec3) == ctx3.lstStations, "without grid titles the skeleton falls back to the station names",
           QStringLiteral("%1 cells: ").arg(vec3.size()) + cellTitles(vec3).join(QLatin1Char('|')));
    const GridShape shape3 = cellShape(vec3);
    expect(shape3.nRows == gridShape(7).nRows && shape3.nCols == gridShape(7).nCols, "and lays them out by gridShape (3 x 3)",
           QStringLiteral("%1 x %2").arg(shape3.nRows).arg(shape3.nCols));
    pWin->closeUiDesigner();
    pump(200);
    return g_nFails;   // 20261109 ZJH 失败条数（expect 只计数）
}

// ============================================================================
// 20261110 ZJH R1 场景 roleview（用户 11-10「界面页改了布局，生产画面没照着变」）：根因是设计页固定从第 0 个视图打开，而生产画面按登录角色挑运行视图——
// 管理员改的是「操作员画面」，自己在生产态看的却是「工程师画面」。三处：① 打开时落在当前角色的运行视图（找不到退第 0 个）；
// ② 页签直接写给谁看（「工程师画面 · 工程师 / 管理员」，没有角色用的不加）；③ 正在改的不是当前角色的运行视图时状态行明说一句
// ============================================================================
namespace {
// 20261110 ZJH 状态行那一句的固定开头（整句带角色名与视图名，另核）
const QString kRoleViewHint = QStringLiteral("在生产画面看到的是");

int scenarioRoleView(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261110 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    pWin->setUiDoc(twoViewDoc());   // 20261110 ZJH 两个视图：操作员 → view1，工程师 / 管理员 → view2（同用户那份文件的指法）
    pump(150);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Admin);   // 20261110 ZJH 管理员（同用户现场）
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261110 ZJH 调机态（「界面」入口只在调机态）
    pump(300);
    auto* pLog = new SaveLog();   // 20261110 ZJH 存盘记录（故意不释放）
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen() && pPage->session(), "designer opened");
    if (!pPage || !pPage->isOpen() || !pPage->session()) return g_nFails + 1;
    QTabBar* pTabs = pPage->viewTabs();   // 20261110 ZJH 视图页签
    const QString strOp = roleDisplayName(Role::Operator), strEng = roleDisplayName(Role::Engineer), strAdmin = roleDisplayName(Role::Admin);   // 20261110 ZJH 三种角色上屏的名字

    // ---- A 打开落在当前角色（管理员）的运行视图 ----
    expect(pPage->session()->currentView().strId == QStringLiteral("view2"), "A: the designer opens on the logged-in role's run view (admin -> view2)",
           pPage->session()->currentView().strId);
    expect(pTabs->currentIndex() == 1, "A: and its tab is the current one", QString::number(pTabs->currentIndex()));

    // ---- C 页签写给谁看；状态行只在「不是我的运行视图」时说 ----
    expect(pTabs->count() == 2, "C: two tabs", QString::number(pTabs->count()));
    expect(pTabs->tabText(0) == QStringLiteral("操作员画面 · ") + strOp, "C: the operator view's tab names the operator", pTabs->tabText(0));
    expect(pTabs->tabText(1) == QStringLiteral("工程师画面 · ") + strEng + QStringLiteral(" / ") + strAdmin, "C: the engineer view's tab names engineer and admin", pTabs->tabText(1));
    expect(!pPage->statusText().contains(kRoleViewHint), "C: editing my own run view: no hint", pPage->statusText());
    pTabs->setCurrentIndex(0);   // 20261110 ZJH 切到「操作员画面」（管理员在生产态看不到的那个）
    pump(50);
    expect(pPage->session()->currentView().strId == QStringLiteral("view1"), "C: switched to view1", pPage->session()->currentView().strId);
    const QString strHint = QStringLiteral("当前角色（%1）在生产画面看到的是「工程师画面」，不是这一个").arg(strAdmin);   // 20261110 ZJH 整句
    expect(pPage->statusText().contains(strHint), "C: editing a view that is not my run view: the status line says which one I see", pPage->statusText());
    // 20261110 ZJH 属性面板（没选中控件）把管理员的运行视图改成当前这个 → 那一句没了、页签跟上
    pPage->properties()->rebuildNow();
    pump(30);
    auto* pRun = qobject_cast<QComboBox*>(pPage->properties()->editorFor(QStringLiteral("run:admin")));   // 20261110 ZJH 管理员的运行视图下拉
    expect(pRun != nullptr, "C: the admin run view combo exists");
    if (pRun) pRun->setCurrentIndex(pRun->findData(QStringLiteral("view1")));
    pump(50);
    expect(pPage->doc().runViewId(Role::Admin) == QStringLiteral("view1"), "C: admin's run view is view1 now", pPage->doc().runViewId(Role::Admin));
    expect(!pPage->statusText().contains(kRoleViewHint), "C: it is my run view now: the hint goes", pPage->statusText());
    expect(pTabs->tabText(0) == QStringLiteral("操作员画面 · ") + strOp + QStringLiteral(" / ") + strAdmin && pTabs->tabText(1) == QStringLiteral("工程师画面 · ") + strEng,
           "C: the tabs follow the run view change", pTabs->tabText(0) + QStringLiteral(" | ") + pTabs->tabText(1));
    pPage->undo();   // 20261110 ZJH 撤销：管理员又看 view2
    pump(50);
    expect(pPage->doc().runViewId(Role::Admin) == QStringLiteral("view2") && pPage->session()->currentView().strId == QStringLiteral("view1"), "C: undo restores admin -> view2",
           pPage->doc().runViewId(Role::Admin) + QStringLiteral(" / ") + pPage->session()->currentView().strId);
    expect(pPage->statusText().contains(strHint), "C: after undo the hint is back", pPage->statusText());
    expect(pTabs->tabText(0) == QStringLiteral("操作员画面 · ") + strOp && pTabs->tabText(1) == QStringLiteral("工程师画面 · ") + strEng + QStringLiteral(" / ") + strAdmin,
           "C: and the tabs too", pTabs->tabText(0) + QStringLiteral(" | ") + pTabs->tabText(1));
    pPage->redo();   // 20261110 ZJH 重做：管理员看 view1
    pump(50);
    expect(!pPage->statusText().contains(kRoleViewHint) && pTabs->tabText(1) == QStringLiteral("工程师画面 · ") + strEng, "C: redo: no hint, tabs follow",
           pPage->statusText() + QStringLiteral(" | ") + pTabs->tabText(1));
    pPage->undo();   // 20261110 ZJH 再撤回（后面按管理员 → view2 接着做）
    pump(50);
    // 20261110 ZJH 改名：页签的名字换、后缀还在；没有角色用的新视图不加后缀
    QString strWhy;
    expect(pPage->session()->renameView(1, QStringLiteral("调试屏"), &strWhy), "C: view2 renamed", strWhy);
    pPage->undo();   // 20261110 ZJH 经页面撤一步（页签回原名）……
    pPage->redo();   // 20261110 ZJH ……再重做（页面这才跟上会话：页签换新名）
    pump(50);
    expect(pTabs->tabText(1) == QStringLiteral("调试屏 · ") + strEng + QStringLiteral(" / ") + strAdmin, "C: a renamed view keeps its role suffix", pTabs->tabText(1));
    pPage->undo();   // 20261110 ZJH 名字改回「工程师画面」
    pump(50);
    expect(pTabs->tabText(1) == QStringLiteral("工程师画面 · ") + strEng + QStringLiteral(" / ") + strAdmin, "C: undo restores the tab name", pTabs->tabText(1));
    pPage->addView();   // 20261110 ZJH 「+」新视图：没有角色用它
    pump(50);
    expect(pTabs->count() == 3 && pPage->doc().vecViews.size() == 3 && pTabs->tabText(2) == pPage->doc().vecViews.value(2).strName, "C: a view nobody runs has no suffix",
           pTabs->count() == 3 ? pTabs->tabText(2) : QString());
    expect(pPage->statusText().contains(strHint), "C: the new view is not my run view either", pPage->statusText());
    pPage->undo();   // 20261110 ZJH 新视图撤掉
    pump(50);
    expect(pTabs->count() == 2, "C: the extra view is undone", QString::number(pTabs->count()));

    // ---- B 在打开时那个视图里加 CPK 面板 → 回生产：上屏的就是它、面板在设计矩形映射出来的位置 ----
    pTabs->setCurrentIndex(1);   // 20261110 ZJH 回到打开时的视图（管理员的运行视图）
    pump(50);
    expect(pPage->session()->currentView().strId == QStringLiteral("view2") && !pPage->statusText().contains(kRoleViewHint), "B: back on my run view, no hint", pPage->statusText());
    pPage->insertFromLibrary(QStringLiteral("cpk"));   // 20261110 ZJH 同双击控件库：CPK 面板插到左上角
    pump(100);
    const QRect rcCpk = designRect(pPage, "cpk");   // 20261110 ZJH 插进来的设计矩形
    expect(rcCpk.isValid() && rcCpk.width() > 0, "B: the cpk panel is in the opened view", rectText(rcCpk));
    const QSize szView = pPage->session()->currentView().sz;   // 20261110 ZJH 这个视图的设计尺寸
    AppMode::instance().setMode(AppMode::Mode::Run);   // 20261110 ZJH 回生产态（设计页的文档交给运行画面）
    pump(300);
    expect(pWin->runViewId() == QStringLiteral("view2"), "B: production shows the view the designer opened on", pWin->runViewId());
    QWidget* pCpk = pWin->panelWidgetOf(QStringLiteral("cpk"));   // 20261110 ZJH 内建 CPK 面板
    expect(pCpk && pCpk->isVisible() && pCpk->parentWidget() == pWin->panelHost() && rcCpk.isValid() && pCpk->geometry() == pRig->mapped(rcCpk, szView),
           "B: the cpk panel sits where the designer put it (uiMapRect of the design rect)", pCpk ? rectText(pCpk->geometry()) + QStringLiteral(" visible=%1").arg(pCpk->isVisible()) : QStringLiteral("null"));

    // ---- 角色的运行视图编号在文档里找不到：退第 0 个，状态行不说（它就是我看的那个）----
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    pWin->closeUiDesigner();   // 20261110 ZJH 收页（存完再关）
    pump(200);
    UiDoc docBroken = twoViewDoc();   // 20261110 ZJH 管理员指着一个不存在的视图
    docBroken.arrRunViews[2] = QStringLiteral("gone");
    pWin->setUiDoc(docBroken);
    pump(150);
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(200);
    pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen() && pPage->session(), "designer reopened");
    if (!pPage || !pPage->isOpen() || !pPage->session()) return g_nFails + 1;
    expect(pPage->session()->currentView().strId == QStringLiteral("view1"), "a run view id that is gone falls back to the first view", pPage->session()->currentView().strId);
    expect(!pPage->statusText().contains(kRoleViewHint), "and there is no hint (the first view is what that role sees)", pPage->statusText());
    pWin->closeUiDesigner();
    pump(200);

    // ---- 操作员的运行视图是第 0 个：工程师登录落在 view2（不是固定第 0 个，也不是固定第 1 个）；直接开页、没给角色：照旧第 0 个、不说那一句、页签照样写角色 ----
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    UiDoc docSwap = twoViewDoc();   // 20261110 ZJH 工程师 → view1、管理员 → view2
    docSwap.arrRunViews[1] = QStringLiteral("view1");
    pWin->setUiDoc(docSwap);
    pump(150);
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(200);
    pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen() && pPage->session() && pPage->session()->currentView().strId == QStringLiteral("view1"), "an engineer whose run view is view1 opens on view1",
           pPage && pPage->session() ? pPage->session()->currentView().strId : QString());
    if (pPage && pPage->isOpen()) {
        pPage->viewTabs()->setCurrentIndex(1);   // 20261110 ZJH 切到管理员才看的那个
        pump(50);
        expect(pPage->statusText().contains(QStringLiteral("当前角色（%1）在生产画面看到的是「操作员画面」，不是这一个").arg(strEng)), "the hint names the logged-in role and its run view",
               pPage->statusText());
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Admin);   // 20261110 ZJH 开着时换成管理员（也能改界面，页不关）：view2 正是管理员的运行视图
        pump(200);
        expect(pPage->isOpen() && pPage->session() && pPage->session()->currentView().strId == QStringLiteral("view2") && !pPage->statusText().contains(kRoleViewHint),
               "switching to a role that runs this view drops the hint without moving the view", pPage->statusText());
        PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261110 ZJH 换回工程师：那一句回来
        pump(200);
        expect(pPage->isOpen() && pPage->statusText().contains(kRoleViewHint), "and switching back brings it back", pPage->statusText());
    }
    pWin->closeUiDesigner();
    pump(200);
    auto* pBare = new UiDesignerPage();   // 20261110 ZJH 不经运行画面直接开（老调用方：没给角色；故意不释放）
    UiDesignContext ctxBare;
    ctxBare.doc = twoViewDoc();
    pBare->open(ctxBare);
    pump(50);
    expect(pBare->session() && pBare->session()->currentView().strId == QStringLiteral("view1"), "without a role the page opens on the first view as before");
    pBare->viewTabs()->setCurrentIndex(1);
    pump(50);
    expect(!pBare->statusText().contains(kRoleViewHint), "without a role there is no hint", pBare->statusText());
    expect(pBare->viewTabs()->count() == 2 && pBare->viewTabs()->tabText(1) == QStringLiteral("工程师画面 · ") + strEng + QStringLiteral(" / ") + strAdmin, "the tabs still say who runs each view",
           pBare->viewTabs()->count() == 2 ? pBare->viewTabs()->tabText(1) : QString());
    return g_nFails;   // 20261110 ZJH 失败条数（expect 只计数）
}
}   // namespace

// ============================================================================
// 20261110 ZJH S1–S3 场景 snapui（用户 11-10「界面没有对齐，纯拖动不方便」；设计 docs/superpowers/specs/2026-11-10-quartz-ui-designer-snap-design.md）：
// 用用户那份布局里「工程师画面」的矩形开设计页 → S3「整理」一键拉齐（一步撤销、再点说已经齐了）→ S1 拖体 / 拖手柄 / 从控件库拖进来都贴边、
// 贴边优先于网格、拖着时有参考线松手没有、按住 Alt 不贴 → S2 对齐菜单的等宽 / 等高 / 等距（个数不够置灰、一步撤销、不小于最小尺寸）
// ============================================================================
namespace {
// 20261110 ZJH 用户 11-10 那份 配方2.recipe.layout.json 里 view2 的矩形当主视图（三种角色都看它）
UiDoc snapDoc() {
    UiDoc doc;
    UiView v;
    v.strId = QStringLiteral("view1");
    v.strName = QStringLiteral("对位画面");
    QVariantMap mapNum = uiDefaultProps(QStringLiteral("numeric"));
    mapNum.insert(QStringLiteral("label"), QStringLiteral("CPK"));
    v.vecWidgets << UiWidget{QStringLiteral("rail"), QStringLiteral("rail"), QRect(0, 0, 198, 400), {}}
                 << UiWidget{QStringLiteral("image"), QStringLiteral("image"), QRect(202, 0, 696, 800), {}}
                 << UiWidget{QStringLiteral("sideTabs"), QStringLiteral("sideTabs"), QRect(902, 602, 298, 198), {}}
                 << UiWidget{QStringLiteral("asmBoard"), QStringLiteral("asmBoard"), QRect(902, 0, 298, 598), {}}
                 << UiWidget{QStringLiteral("numeric#1"), QStringLiteral("numeric"), QRect(0, 400, 200, 400), mapNum};
    doc.vecViews = {v};
    doc.arrRunViews = {QStringLiteral("view1"), QStringLiteral("view1"), QStringLiteral("view1")};
    return doc;
}

// 20261110 ZJH 当前视图里不在 lstSkip 里的控件的矩形（自己算期望值时的参照物）
QVector<QRect> rectsExcept(UiDesignerPage* pPage, const QStringList& lstSkip) {
    QVector<QRect> vec;
    for (const UiWidget& w : pPage->session()->currentView().vecWidgets) if (!lstSkip.contains(w.strId)) vec << w.rc;
    return vec;
}

// 20261110 ZJH 「对齐」菜单里按字找一项（没有 = 空）
QAction* alignAction(UiDesignerPage* pPage, const QString& strText) {
    QMenu* pMenu = pPage->alignButton() ? pPage->alignButton()->menu() : nullptr;
    if (!pMenu) return nullptr;
    for (QAction* pAct : pMenu->actions()) if (pAct->text() == strText) return pAct;
    return nullptr;
}

// 20261110 ZJH 只按下并拖到（不松手）：看拖着时的参考线
void mousePressMove(QWidget* w, const QPoint& ptFrom, const QPoint& ptTo, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    QMouseEvent press(QEvent::MouseButtonPress, QPointF(ptFrom), w->mapToGlobal(QPointF(ptFrom)), Qt::LeftButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &press);
    const QPoint ptMid = (ptFrom + ptTo) / 2;   // 20261110 ZJH 中途一下（超过拖动距离）
    QMouseEvent move1(QEvent::MouseMove, QPointF(ptMid), w->mapToGlobal(QPointF(ptMid)), Qt::NoButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &move1);
    QMouseEvent move2(QEvent::MouseMove, QPointF(ptTo), w->mapToGlobal(QPointF(ptTo)), Qt::NoButton, Qt::LeftButton, eMods);
    QApplication::sendEvent(w, &move2);
}
void mouseReleaseAt(QWidget* w, const QPoint& pt, Qt::KeyboardModifiers eMods = Qt::NoModifier) {
    QMouseEvent release(QEvent::MouseButtonRelease, QPointF(pt), w->mapToGlobal(QPointF(pt)), Qt::LeftButton, Qt::NoButton, eMods);
    QApplication::sendEvent(w, &release);
}

int scenarioSnapUi(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261110 ZJH 故意不释放（_Exit 收尾）
    expect(pRig->setUp(true, strRoot), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    pWin->setUiDoc(snapDoc());
    pump(150);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261110 ZJH 调机态
    pump(300);
    auto* pLog = new SaveLog();   // 20261110 ZJH 存盘记录（故意不释放）
    pWin->openUiDesigner(designContext(pWin, pLog));
    pump(200);
    UiDesignerPage* pPage = pWin->uiDesigner();
    expect(pPage && pPage->isOpen() && pPage->session(), "designer opened");
    if (!pPage || !pPage->isOpen() || !pPage->session()) return g_nFails + 1;
    UiEditSession* pS = pPage->session();
    UiDesignCanvas* pCanvas = pPage->canvas();
    pPage->setActualSize(true);   // 20261110 ZJH 100%：屏幕位移 = 设计位移（阈值 8）
    pump(100);
    expect(qFuzzyCompare(pCanvas->scale(), 1.0), "canvas at 100%", QString::number(pCanvas->scale()));
    const QSize szView = pS->currentView().sz;
    expect(pS->doc().grid.bSnap && pS->doc().grid.nSize == 10, "grid snapping on at 10 px (edge snapping has to beat it)", QString::number(pS->doc().grid.nSize));

    // ================= S3 一键整理 =================
    expect(pPage->tidyButton() && pPage->tidyButton()->isEnabled(), "S3: the tidy button is there and enabled without any selection");
    const int nChangesBefore = pS->changeCount();
    if (pPage->tidyButton()) pPage->tidyButton()->click();
    pump(50);
    expect(designRect(pPage, "numeric#1") == QRect(0, 404, 198, 396), "S3: tidy pulls the numeric widget onto the rail's right edge and leaves the standard gap below the rail",
           rectText(designRect(pPage, "numeric#1")));
    expect(designRect(pPage, "rail") == QRect(0, 0, 198, 400) && designRect(pPage, "image") == QRect(202, 0, 696, 800) && designRect(pPage, "asmBoard") == QRect(902, 0, 298, 598)
               && designRect(pPage, "sideTabs") == QRect(902, 602, 298, 198), "S3: widgets that were already aligned stay put");
    expect(pPage->statusText().contains(QStringLiteral("已整理 1 个")), "S3: the status line says how many widgets moved", pPage->statusText());
    expect(pS->changeCount() == nChangesBefore + 1, "S3: tidy is one edit", QString::number(pS->changeCount() - nChangesBefore));
    pPage->undo();
    pump(50);
    expect(designRect(pPage, "numeric#1") == QRect(0, 400, 200, 400), "S3: one undo restores the layout", rectText(designRect(pPage, "numeric#1")));
    pPage->redo();
    pump(50);
    expect(designRect(pPage, "numeric#1") == QRect(0, 404, 198, 396), "S3: redo tidies again", rectText(designRect(pPage, "numeric#1")));
    const int nChangesTidy = pS->changeCount();
    if (pPage->tidyButton()) pPage->tidyButton()->click();   // 20261110 ZJH 再点一次：已经齐了
    pump(50);
    expect(pS->changeCount() == nChangesTidy && pPage->statusText().contains(QStringLiteral("已经是齐的")), "S3: tidying a tidy layout changes nothing and says so", pPage->statusText());

    // ================= S1 拖体移动：贴边优先于网格 + 参考线 + Alt =================
    pPage->insertFromLibrary(QStringLiteral("label"));   // 20261110 ZJH 插一个标签（落在左上角、已选中）
    pump(50);
    expect(pS->setWidgetRect(QStringLiteral("label#1"), QRect(300, 300, 160, 40)), "label placed at a known spot");
    pCanvas->syncFromSession();
    pump(30);
    const QRect rcLabel0 = designRect(pPage, "label#1");
    expect(rcLabel0 == QRect(300, 300, 160, 40), "label start rect", rectText(rcLabel0));
    const QPoint ptGrab = pCanvas->toScreen(rcLabel0).center();   // 20261110 ZJH 抓标签中间
    // 20261110 ZJH 往左上拖 (−95, −63)：左边到 205——离左栏右边的标准缝（198 + 4 = 202，也是工位画面的左边）差 3 → 贴上；纵向没有可贴的 → 吸网格 240
    mousePressMove(pCanvas, ptGrab, ptGrab + QPoint(-95, -63));
    pump(30);
    bool bGuideAt202 = false;   // 20261110 ZJH 拖着时有没有 x = 202 的竖线
    for (const UiSnapGuide& g : pCanvas->snapGuides()) bGuideAt202 = bGuideAt202 || (g.bVertical && g.nPos == 202 && g.nFrom <= 240 && g.nTo >= 280);
    expect(bGuideAt202, "S1: while dragging, a vertical guide shows at the line it snapped to (x = 202)", QString::number(pCanvas->snapGuides().size()));
    expect(pCanvas->previewOf(QStringLiteral("label#1")) && pCanvas->previewOf(QStringLiteral("label#1"))->geometry().topLeft() == pCanvas->toScreen(QRect(202, 240, 160, 40)).topLeft(),
           "S1: the live preview already sits on the snapped position");
    mouseReleaseAt(pCanvas, ptGrab + QPoint(-95, -63));
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(202, 240, 160, 40), "S1: a move snaps X to the neighbour's edge (202, not the grid's 210) and Y to the grid", rectText(designRect(pPage, "label#1")));
    expect(pCanvas->snapGuides().isEmpty(), "S1: the guides go away on release", QString::number(pCanvas->snapGuides().size()));
    pPage->undo();   // 20261110 ZJH 回到 (300, 300)
    pump(50);
    expect(designRect(pPage, "label#1") == rcLabel0, "the move is one undo step", rectText(designRect(pPage, "label#1")));
    mousePressMove(pCanvas, ptGrab, ptGrab + QPoint(-95, -63), Qt::AltModifier);   // 20261110 ZJH 按住 Alt 同样拖：不贴边，只吸网格
    pump(30);
    expect(pCanvas->snapGuides().isEmpty(), "S1: with Alt held there are no guides", QString::number(pCanvas->snapGuides().size()));
    mouseReleaseAt(pCanvas, ptGrab + QPoint(-95, -63), Qt::AltModifier);
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(210, 240, 160, 40), "S1: Alt turns edge snapping off (grid only: 210)", rectText(designRect(pPage, "label#1")));
    pPage->undo();
    pump(50);
    // 20261110 ZJH 正在挪的那个自己不当参照物：只拖 (6, 6)——要是拿它原来的位置当参照，会被吸回 (300, 300) 一动不动；应当照吸网格到 (310, 310)
    mouseDrag(pCanvas, ptGrab, ptGrab + QPoint(6, 6));
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(310, 310, 160, 40), "S1: a widget never snaps to its own old position (a short drag still moves it)", rectText(designRect(pPage, "label#1")));
    pPage->undo();
    pump(50);
    mouseDrag(pCanvas, ptGrab, ptGrab + QPoint(-95, -63));   // 20261110 ZJH 再贴边拖一次，留在 (202, 240) 给下面改大小用
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(202, 240, 160, 40), "label back on the snapped spot", rectText(designRect(pPage, "label#1")));

    // ================= S1 拖手柄改大小：只动的那条边贴 =================
    const QPoint ptHandle = uiHandleRect(pCanvas->toScreen(designRect(pPage, "label#1")), UiHandle::Right, 8).center();   // 20261110 ZJH 右边中点的手柄
    // 20261110 ZJH 右边 362 往右拖 530 → 892：离工位画面右边（898，也是装配看板左边 902 − 4）差 6 → 贴上；网格本来会吸到 890
    mousePressMove(pCanvas, ptHandle, ptHandle + QPoint(530, 0));
    pump(30);
    bool bGuideAt898 = false;
    for (const UiSnapGuide& g : pCanvas->snapGuides()) bGuideAt898 = bGuideAt898 || (g.bVertical && g.nPos == 898);
    expect(bGuideAt898, "S1: resizing shows the guide at the snapped edge (x = 898)", QString::number(pCanvas->snapGuides().size()));
    mouseReleaseAt(pCanvas, ptHandle + QPoint(530, 0));
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(202, 240, 696, 40), "S1: a resize snaps the dragged edge to the neighbour (898, not the grid's 890); the other edges stay",
           rectText(designRect(pPage, "label#1")));
    expect(pCanvas->snapGuides().isEmpty(), "S1: no guides after the resize");
    pPage->undo();
    pump(50);
    const QPoint ptHandle2 = uiHandleRect(pCanvas->toScreen(designRect(pPage, "label#1")), UiHandle::Right, 8).center();
    mouseDrag(pCanvas, ptHandle2, ptHandle2 + QPoint(530, 0), Qt::AltModifier);   // 20261110 ZJH Alt：只吸网格
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(202, 240, 688, 40), "S1: Alt resize snaps to the grid only (890)", rectText(designRect(pPage, "label#1")));
    pPage->undo();
    pump(50);

    // ================= S1 从控件库拖进来：落点贴边 =================
    {
        const UiKindSpec* pRectSpec = uiKindSpec(QStringLiteral("rect"));
        expect(pRectSpec != nullptr, "the rect kind exists");
        const QRect rcRaw = uiClampInto(QRect(QPoint(205, 603), pRectSpec ? pRectSpec->szDefault : QSize(100, 100)), szView);
        const QVector<QRect> vecWant = uiMoveGroupSnapped({rcRaw}, 0, QPoint(0, 0), szView, 10, rectsExcept(pPage, {}), 8, kUiPanelGap);   // 20261110 ZJH 同一个纯函数算期望
        auto* pMime = new QMimeData;
        pMime->setData(QLatin1String(kUiKindMime), QByteArray("rect"));
        const QPoint ptDrop = pCanvas->toScreen(QRect(205, 603, 1, 1)).topLeft();
        QDragEnterEvent enter(ptDrop, Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &enter);
        QDragMoveEvent move(ptDrop, Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &move);
        expect(!pCanvas->snapGuides().isEmpty(), "S1: dragging a library item over the canvas shows guides where it will snap");
        QDropEvent drop(QPointF(ptDrop), Qt::CopyAction, pMime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(pCanvas, &drop);
        delete pMime;
        pump(50);
        const QRect rcDropped = designRect(pPage, "rect#1");
        expect(rcDropped.x() == 202 && rcDropped.y() == 602, "S1: a dropped library item snaps to the neighbours' edges (202, 602), not the grid's (210, 600)", rectText(rcDropped));
        expect(vecWant.size() == 1 && rcDropped == vecWant.value(0), "S1: and lands exactly where uiMoveGroupSnapped says", rectText(rcDropped));
        expect(pCanvas->snapGuides().isEmpty(), "S1: no guides after the drop");
        pPage->undo();   // 20261110 ZJH 收拾：去掉这个矩形
        pump(50);
    }

    // ================= S2 等宽 / 等高 / 等距 =================
    pPage->insertFromLibrary(QStringLiteral("label"));
    pPage->insertFromLibrary(QStringLiteral("label"));
    pump(50);
    expect(pS->setWidgetRect(QStringLiteral("label#1"), QRect(300, 100, 100, 30)) && pS->setWidgetRect(QStringLiteral("label#2"), QRect(430, 110, 150, 40))
               && pS->setWidgetRect(QStringLiteral("label#3"), QRect(700, 120, 100, 50)), "three labels placed");
    pCanvas->syncFromSession();
    QAction* pSameW = alignAction(pPage, QStringLiteral("等宽"));
    QAction* pSameH = alignAction(pPage, QStringLiteral("等高"));
    QAction* pHSpace = alignAction(pPage, QStringLiteral("横向等距"));
    QAction* pVSpace = alignAction(pPage, QStringLiteral("纵向等距"));
    expect(pSameW && pSameH && pHSpace && pVSpace, "S2: the align menu has the four new entries");
    if (!pSameW || !pSameH || !pHSpace || !pVSpace) return g_nFails;
    pS->selectOnly({QStringLiteral("label#1"), QStringLiteral("label#2")});   // 20261110 ZJH 两个：等宽等高可点、等距置灰
    pCanvas->syncFromSession();
    emit pCanvas->selectionChanged();
    pump(30);
    expect(pSameW->isEnabled() && pSameH->isEnabled() && !pHSpace->isEnabled() && !pVSpace->isEnabled(), "S2: with two selected, same size is enabled and even spacing is greyed");
    pS->selectOnly({QStringLiteral("label#1"), QStringLiteral("label#2"), QStringLiteral("label#3")});   // 20261110 ZJH 三个：主控件 = 最后那个（label#3）
    emit pCanvas->selectionChanged();
    pump(30);
    expect(pHSpace->isEnabled() && pVSpace->isEnabled(), "S2: with three selected, even spacing is enabled");
    pSameW->trigger();
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(300, 100, 100, 30) && designRect(pPage, "label#2") == QRect(430, 110, 100, 40) && designRect(pPage, "label#3") == QRect(700, 120, 100, 50),
           "S2: same width follows the last selected (100) and keeps every top-left", rectText(designRect(pPage, "label#2")));
    pPage->undo();
    pump(50);
    expect(designRect(pPage, "label#2") == QRect(430, 110, 150, 40), "S2: same width is one undo step", rectText(designRect(pPage, "label#2")));
    pSameH->trigger();
    pump(50);
    expect(designRect(pPage, "label#1").height() == 50 && designRect(pPage, "label#2").height() == 50 && designRect(pPage, "label#1").width() == 100 && designRect(pPage, "label#2").width() == 150,
           "S2: same height follows the last selected (50) and keeps the widths", rectText(designRect(pPage, "label#1")));
    pPage->undo();
    pump(50);
    pHSpace->trigger();   // 20261110 ZJH 首块右边 400、末块左边 700、中间宽 150 → 两个间隔各 75：中间挪到 475
    pump(50);
    expect(designRect(pPage, "label#1") == QRect(300, 100, 100, 30) && designRect(pPage, "label#2") == QRect(475, 110, 150, 40) && designRect(pPage, "label#3") == QRect(700, 120, 100, 50),
           "S2: even horizontal spacing moves only the middle one (to 475)", rectText(designRect(pPage, "label#2")));
    pPage->undo();
    pump(50);
    expect(designRect(pPage, "label#2") == QRect(430, 110, 150, 40), "S2: even spacing is one undo step", rectText(designRect(pPage, "label#2")));
    expect(pS->setWidgetRect(QStringLiteral("label#2"), QRect(430, 300, 150, 40)) && pS->setWidgetRect(QStringLiteral("label#3"), QRect(700, 600, 100, 50)), "labels stacked for vertical spacing");
    pCanvas->syncFromSession();
    pVSpace->trigger();   // 20261110 ZJH 首块下边 130、末块上边 600、中间高 40 → 间隔 215：中间挪到 345
    pump(50);
    expect(designRect(pPage, "label#2") == QRect(430, 345, 150, 40), "S2: even vertical spacing moves only the middle one (to 345)", rectText(designRect(pPage, "label#2")));
    // 20261110 ZJH 不小于最小尺寸：工位画面（最小高度见种类表）跟一个 30 高的标签「等高」——停在它自己的下限
    const UiKindSpec* pImgSpec = uiKindSpec(QStringLiteral("image"));
    pS->selectOnly({QStringLiteral("image"), QStringLiteral("label#1")});   // 20261110 ZJH 主控件 = 标签（高 30）
    emit pCanvas->selectionChanged();
    pump(30);
    pSameH->trigger();
    pump(50);
    expect(pImgSpec && pImgSpec->szMin.height() > 30 && designRect(pPage, "image").height() == pImgSpec->szMin.height() && designRect(pPage, "image").width() == 696,
           "S2: same height never shrinks a widget below its kind's minimum", rectText(designRect(pPage, "image")));
    pPage->undo();
    pump(50);
    expect(designRect(pPage, "image") == QRect(202, 0, 696, 800), "the image is back", rectText(designRect(pPage, "image")));
    pWin->closeUiDesigner();
    pump(200);
    return g_nFails;   // 20261110 ZJH 失败条数（expect 只计数）
}
}   // namespace

// ============================================================================
// 20261109 ZJH CPK 统计 P1 场景 cpkp1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5）：
// 方案 S1 带一条检查项统计项（找圆 · 直径）+ 本配方规格 [9.5, 10.5] → 生产出厂右栏页签最后一页是「CPK」→ 喂 40 件 →
// 那一行 n / 均值 / Cpk / Ppk 与纯函数 computeCpk 逐项一致、Cpk 低于门槛是主题的 NG 色；调机态在设置页改 USL → 页签当场重算、不红了；
// 撤销一步 → 规格回原值、页签跟着回、又红；重做再来；从候选里加一条（样本少灰色）、删掉再撤回；「最近 N 件」改 20 → 只剩 20 件；
// 生产态点「设置…」→ 进调机态（20261109 ZJH P3：改成开统计页、选这一行的工位、展开页上的 CPK 统计项，不进调机态）
// ============================================================================
namespace {
// 20261109 ZJH 一件：找圆 · 直径 = dDiameter、卡尺 · 宽度 = dWidth
RecordView cpkView(double dDiameter, double dWidth) {
    RecordView v;                         // 20261109 ZJH 一件
    v.strStation = QStringLiteral("S1");  // 20261109 ZJH 工位
    v.bHasFrame = true;                   // 20261109 ZJH 有帧（没帧的不算一件）
    auto pPack = std::make_shared<qv::DisplayPack>();   // 20261109 ZJH 显示包
    quartz::abi::CheckItem a;             // 20261109 ZJH 找圆 · 直径
    a.strNode = QStringLiteral("找圆");
    a.strName = QStringLiteral("直径");
    a.strUnit = QStringLiteral("mm");
    a.dValue = dDiameter;
    quartz::abi::CheckItem b;             // 20261109 ZJH 卡尺 · 宽度
    b.strNode = QStringLiteral("卡尺");
    b.strName = QStringLiteral("宽度");
    b.strUnit = QStringLiteral("mm");
    b.dValue = dWidth;
    pPack->items = {a, b};
    v.pDisplay = pPack;
    return v;
}
}   // namespace

int scenarioCpkP1() {
    auto* pRig = new DesignUiRig();   // 20261109 ZJH 故意不释放（进程收尾一把杀）
    // 20261109 ZJH 方案：S1 一条统计项 + 规格 [9.5, 10.5]（门槛缺省 1.33）
    const auto fnCpk = [](qv::Solution& sol) {
        qv::CpkItem it;
        it.strId = QStringLiteral("cA");
        it.strStation = QStringLiteral("S1");
        it.eKind = qv::CpkKind::CheckItem;
        it.strNode = QStringLiteral("找圆");
        it.strKey = QStringLiteral("直径");
        it.strUnit = QStringLiteral("mm");
        QString strErr;
        qv::setCpkItems(sol, QStringLiteral("S1"), {it}, &strErr);
        qv::CpkSpecMap m;
        qv::CpkSpec s;
        s.dLsl = 9.5;
        s.dUsl = 10.5;
        m.insert(QStringLiteral("cA"), s);
        qv::setCpkSpecs(sol, m);
    };
    expect(pRig->setUp(false, QString(), fnCpk), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261109 ZJH 工程师：改规格要「改参数」、进调机要「进入调机」
    pWin->setUiDoc(UiDoc());   // 20261109 ZJH 检测出厂（右栏页签）
    pump(200);
    SideTabsPanel* pSide = pWin->sideTabsPanel();
    CpkPanel* pPanel = pWin->cpkPanel();
    CpkSettingsPanel* pSet = pWin->cpkSettingsPanel();
    QTabWidget* pTabs = pSide ? pSide->findChild<QTabWidget*>() : nullptr;
    expect(pSide && pPanel && pSet && pTabs && pWin->cpkStore(), "side tabs, cpk panel, settings and store exist");
    if (!pSide || !pPanel || !pSet || !pTabs || !pWin->cpkStore()) return g_nFails;
    // ---- ① 出厂：CPK 是右栏页签的最后一页，面板住在页签里 ----
    expect(pSide->hasPage(QStringLiteral("cpk")) && pTabs->tabText(pTabs->count() - 1) == QStringLiteral("CPK"), "factory: CPK is the last side tab",
           pTabs->tabText(pTabs->count() - 1));
    expect(pSide->isAncestorOf(pPanel), "factory: the cpk panel lives in the side tabs");
    expect(pPanel->rowCount() == 1 && pPanel->cellText(0, CpkPanel::Column::Item).contains(QStringLiteral("找圆 · 直径")), "one row for the configured item",
           pPanel->cellText(0, CpkPanel::Column::Item));
    expect(!pPanel->stationColumnShown(), "one station: no station column");
    expect(pPanel->cellText(0, CpkPanel::Column::Status) == QStringLiteral("没有数据"), "no part yet: no data", pPanel->cellText(0, CpkPanel::Column::Status));
    // ---- ② 喂 40 件：偏上限（均值 10.2），Cpk 低于 1.33 ----
    QVector<double> vecVals;   // 20261109 ZJH 喂进去的直径
    for (int i = 0; i < 40; ++i) {
        const double d = 10.2 + ((i % 4) - 1.5) * 0.12;   // 20261109 ZJH 10.02 / 10.14 / 10.26 / 10.38 循环
        vecVals << d;
        pWin->cpkStore()->onRecord(cpkView(d, 2.0));
    }
    pump(400);   // 20261109 ZJH 合并定时器 200 ms
    const qv::CpkSpec spec0 = qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA"));   // 20261109 ZJH 此刻的规格
    const CpkResult r0 = computeCpk(vecVals, spec0);   // 20261109 ZJH 纯函数
    expect(pPanel->cellText(0, CpkPanel::Column::N) == QStringLiteral("40"), "n = 40", pPanel->cellText(0, CpkPanel::Column::N));
    expect(pPanel->cellText(0, CpkPanel::Column::Mean) == QString::number(r0.dMean, 'g', 6), "mean equals the pure function", pPanel->cellText(0, CpkPanel::Column::Mean));
    expect(pPanel->cellText(0, CpkPanel::Column::Sigma) == QString::number(r0.dSigmaWithin, 'g', 6), "sigma equals the pure function (within)",
           pPanel->cellText(0, CpkPanel::Column::Sigma));
    expect(r0.bHasCpk && pPanel->cellText(0, CpkPanel::Column::Cpk) == QString::number(r0.dCpk, 'f', 2), "Cpk equals the pure function",
           pPanel->cellText(0, CpkPanel::Column::Cpk) + QStringLiteral(" vs ") + QString::number(r0.dCpk, 'f', 4));
    expect(r0.bHasPpk && pPanel->cellText(0, CpkPanel::Column::Ppk) == QString::number(r0.dPpk, 'f', 2), "Ppk equals the pure function",
           pPanel->cellText(0, CpkPanel::Column::Ppk));
    expect(r0.eStatus == CpkStatus::BelowTarget && pPanel->cellText(0, CpkPanel::Column::Status) == QStringLiteral("低于门槛"), "below the 1.33 target",
           pPanel->cellText(0, CpkPanel::Column::Status));
    expect(pPanel->rowColor(0) == Theme::instance().tokens().colorNgText, "the row below target uses the theme NG text colour", pPanel->rowColor(0).name());
    // ---- ③ 调机态改 USL：页签当场重算、不再标红 ----
    auto* pSession = new UndoSession(pRig->sol);   // 20261109 ZJH 方案会话（不释放）
    pWin->setUndoSession(pSession);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(150);
    pSet->setStation(QStringLiteral("S1"));   // 20261109 ZJH 台架没接编辑器：没有判定页去设它，直接给工位
    pSet->setExpanded(true);
    expect(pSet->rowCount() == 1 && pSet->cellText(0, CpkSettingsPanel::Column::Usl) == QStringLiteral("10.5")
               && pSet->cellText(0, CpkSettingsPanel::Column::Lsl) == QStringLiteral("9.5") && pSet->cellText(0, CpkSettingsPanel::Column::Target) == QStringLiteral("1.33"),
           "settings show the item with its spec", pSet->cellText(0, CpkSettingsPanel::Column::Usl));
    expect(pSet->titleText().contains(QStringLiteral("1")), "the title counts the items", pSet->titleText());
    pRig->sol.clearDirty();   // 20261109 ZJH 台架建方案时写过统计项：先清掉，下面看改规格置没置脏
    expect(pSet->editCell(0, CpkSettingsPanel::Column::Usl, QStringLiteral("11.5")), "USL cell takes the input");
    const qv::CpkSpec spec1 = qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA"));   // 20261109 ZJH 改后
    expect(spec1.dUsl == 11.5 && spec1.dLsl == 9.5, "the new USL is in the solution", QString::number(spec1.dUsl));
    expect(pRig->sol.isDirty(), "the solution is dirty after the edit");
    const CpkResult r1 = computeCpk(vecVals, spec1);
    expect(pPanel->cellText(0, CpkPanel::Column::Cpk) == QString::number(r1.dCpk, 'f', 2) && r1.dCpk != r0.dCpk, "the tab recomputes on the spot",
           pPanel->cellText(0, CpkPanel::Column::Cpk));
    expect(r1.eStatus == CpkStatus::Ok && !pPanel->rowColor(0).isValid(), "now above target: not red", pPanel->rowColor(0).name());
    expect(pSession->canUndo() && pSession->undoText().contains(QStringLiteral("USL")), "the edit is one undo step", pSession->undoText());
    // ---- ④ 撤销一步：规格回原值、页签跟着回 ----
    bool bOk = false;
    const QString strUndo = pWin->undoRedo(true, &bOk);
    expect(bOk, "undo succeeds", strUndo);
    expect(qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")) == spec0, "undo puts the spec back", QString::number(qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")).dUsl));
    expect(pPanel->cellText(0, CpkPanel::Column::Cpk) == QString::number(r0.dCpk, 'f', 2), "the tab follows the undo", pPanel->cellText(0, CpkPanel::Column::Cpk));
    expect(pPanel->rowColor(0) == Theme::instance().tokens().colorNgText, "red again after the undo");
    expect(pSet->cellText(0, CpkSettingsPanel::Column::Usl) == QStringLiteral("10.5"), "the settings table follows the undo", pSet->cellText(0, CpkSettingsPanel::Column::Usl));
    pWin->undoRedo(false, &bOk);
    expect(bOk && qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")) == spec1, "redo brings the edit back");
    // ---- ⑤ 从候选里加一条（卡尺 · 宽度）：样本少灰色；删掉、撤回 ----
    expect(pSet->candidateTexts() == QStringList{QStringLiteral("卡尺 · 宽度 (mm)")}, "the station's seen check items not yet added are the candidates",
           pSet->candidateTexts().join(QLatin1Char('|')));
    expect(pSet->addCandidate(0), "add the candidate");
    expect(qv::cpkItemsOf(pRig->sol).size() == 2 && pPanel->rowCount() == 2, "two items now", QString::number(pPanel->rowCount()));
    for (int i = 0; i < 5; ++i) pWin->cpkStore()->onRecord(cpkView(10.2, 2.0 + 0.01 * i));
    pump(400);
    expect(pPanel->cellText(1, CpkPanel::Column::N) == QStringLiteral("5") && pPanel->cellText(1, CpkPanel::Column::Status) == QStringLiteral("未填规格"),
           "the new item counts parts from now on and has no spec yet", pPanel->cellText(1, CpkPanel::Column::Status));
    expect(pSet->editCell(1, CpkSettingsPanel::Column::Lsl, QStringLiteral("1.5")), "give the new item a lower limit");
    expect(pPanel->cellText(1, CpkPanel::Column::Status) == QStringLiteral("样本少") && pPanel->rowColor(1) == Theme::instance().tokens().colorTextDim,
           "few samples: grey, not red", pPanel->rowColor(1).name());
    expect(pSet->editCell(1, CpkSettingsPanel::Column::Usl, QStringLiteral("abc")) && pSet->hintText().contains(QStringLiteral("abc")), "a non-number is refused with a hint",
           pSet->hintText());
    expect(pSet->removeRow(1), "remove the new item");
    expect(qv::cpkItemsOf(pRig->sol).size() == 1 && pPanel->rowCount() == 1 && qv::cpkSpecsOf(pRig->sol).size() == 1, "item and its spec are gone",
           QString::number(qv::cpkSpecsOf(pRig->sol).size()));
    pWin->undoRedo(true, &bOk);
    expect(bOk && qv::cpkItemsOf(pRig->sol).size() == 2 && pPanel->rowCount() == 2 && qv::cpkSpecsOf(pRig->sol).size() == 2, "one undo brings item and spec back");
    // ---- ⑥ 最近 N 件改成 20：窗口只剩 20 件 ----
    pPanel->lastNSpin()->setValue(20);
    pump(50);
    expect(pPanel->cellText(0, CpkPanel::Column::N) == QStringLiteral("20"), "last 20 parts", pPanel->cellText(0, CpkPanel::Column::N));
    // ---- ⑦ 生产态点「设置…」：20261109 ZJH P3 起开统计页（不进调机态）、选这一行的工位、展开页上的 CPK 统计项 ----
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(150);
    expect(pSide->isVisible() && pSide->isAncestorOf(pPanel), "back in production the tab holds the cpk panel again");
    pPanel->settingsButton()->click();
    pump(300);
    CpkStatsPage* pStats = pWin->cpkStatsPage();
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "settings... stays in production (P3: the stats page, no setup gate)");
    expect(pStats && pWin->cpkStatsPageOpen() && pStats->isVisible() && !pWin->panelHost()->isVisible(), "settings... opens the stats page over the panel area");
    expect(pStats && pStats->station() == QStringLiteral("S1") && pStats->settingsPanel()->station() == QStringLiteral("S1"), "the stats page is on the row's station",
           pStats ? pStats->station() : QString());
    expect(pStats && pStats->settingsPanel()->expanded() && pStats->settingsPanel()->isVisible() && pStats->settingsPanel()->rowCount() == 2,
           "the CPK items on the stats page are expanded with the station's two items");
    return g_nFails;
}

// ============================================================================
// 20261109 ZJH CPK 统计 P3 场景 cpkp3（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「P3 定」）：
// 假钟 11-10 03:30（11-09 开的夜班里），假库 60 件（11-09 04:00 起每 30 分钟一件，前 40 件配方甲、后 20 件配方乙）。
// ① 顶栏「统计」开页：生产态、盖住面板区、工位 S1、今天 → 读库请求的时刻段 / 工位 / 配方对，表里 n 与按同样条件从「库」里挑的件数一致、Cpk 与纯函数一致，未填规格有提示；
// ② 近 7 天 + 白班 + 配方甲 → 请求与班次筛对，n 只数白班；③ 直方图与纯函数（Sturges、均值、σ）一致、规格线对；单值图限线按这段数据算；
// ④ 生产态在统计页改 USL → 当场重算（不重查），页上撤销一步回原值、判定页底那份同步，重做再来；生产态撤不了别的步；
// ⑤ 截断 / 没有件 / 从几点起才有数据的提示；⑥ 系统页改三班 → 设置里存上、统计页班次下拉与页签「本班」按新表；⑦ 页签「本班」；⑧「返回」露回面板区
// ============================================================================
namespace {
// 20261109 ZJH 本地时刻 → 墙钟毫秒
qint64 p3At(int nM, int nD, int nH, int nMin) { return QDateTime(QDate(2026, nM, nD), QTime(nH, nMin)).toMSecsSinceEpoch(); }
// 20261109 ZJH 假库：60 件，按请求的时刻段（两端都含）与配方挑，值与请求的统计项平行（找圆 · 直径 → 直径、卡尺 · 宽度 → 宽度、别的没有）
struct P3FakeDb {
    QMutex m;                            // 20261109 ZJH 读库在后台线程，界面线程读请求
    QVector<CpkFetchRequest> vecReqs;    // 20261109 ZJH 收到的请求
    std::atomic_bool bTruncate{false};   // 20261109 ZJH 下一次回「截断了」
    static qint64 tsOf(int n) { return p3At(11, 9, 4, 0) + 1800000LL * n; }   // 20261109 ZJH 第 n 件的时刻
    static double diaOf(int n) { return 10.0 + ((n * 7) % 11 - 5) * 0.03; }   // 20261109 ZJH 第 n 件的直径
    static QString recipeOf(int n) { return n < 40 ? QStringLiteral("配方甲") : QStringLiteral("配方乙"); }   // 20261109 ZJH 第 n 件的配方
    CpkFetchResult fetch(const CpkFetchRequest& req) {
        {
            QMutexLocker l(&m);
            vecReqs << req;
        }
        CpkFetchResult res;
        res.bOk = true;
        res.bTruncated = bTruncate.exchange(false);
        for (int n = 0; n < 60; ++n) {   // 20261109 ZJH 时间升序
            if ((req.nFromMs > 0 && tsOf(n) < req.nFromMs) || (req.nToMs > 0 && tsOf(n) > req.nToMs)) continue;
            if (!req.strRecipe.isEmpty() && recipeOf(n) != req.strRecipe) continue;
            CpkPart p;
            p.nTsMs = tsOf(n);
            p.nRunSeq = static_cast<quint64>(n + 1);
            p.nPartNo = static_cast<quint64>(n + 1);
            p.bOk = true;
            p.strRecipe = recipeOf(n);
            for (const qv::CpkItem& it : req.vecItems) {
                if (it.strKey == QStringLiteral("直径")) p.vecValues << QVector<double>{diaOf(n)};
                else if (it.strKey == QStringLiteral("宽度")) p.vecValues << QVector<double>{2.0 + 0.01 * (n % 5)};
                else p.vecValues << QVector<double>();
            }
            res.vecParts << p;
        }
        return res;
    }
    CpkFetchRequest last() {
        QMutexLocker l(&m);
        return vecReqs.isEmpty() ? CpkFetchRequest() : vecReqs.last();
    }
};
// 20261109 ZJH 按同样条件从「库」里挑直径（时刻段两端都含、配方、班次）
QVector<double> p3Expected(qint64 nFrom, qint64 nTo, const QString& strRecipe, const CpkShiftTable& shifts, int nShift) {
    QVector<double> vec;
    for (int n = 0; n < 60; ++n) {
        const qint64 nTs = P3FakeDb::tsOf(n);
        if (nTs < nFrom || nTs > nTo) continue;
        if (!strRecipe.isEmpty() && P3FakeDb::recipeOf(n) != strRecipe) continue;
        if (nShift >= 0 && cpkShiftAt(shifts, nTs) != nShift) continue;
        vec << P3FakeDb::diaOf(n);
    }
    return vec;
}
// 20261109 ZJH 等统计页的查询了结
bool p3WaitPage(CpkStatsPage* pPage) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 5000) {
        pump(20);
        if (pPage->idle()) return true;
    }
    return pPage->idle();
}
}   // namespace

int scenarioCpkP3() {
    auto* pRig = new DesignUiRig();   // 20261109 ZJH 故意不释放（进程收尾一把杀）
    const qint64 nNow = p3At(11, 10, 3, 30);   // 20261109 ZJH 假钟：11-09 开的夜班里
    // 20261109 ZJH 方案：S1 三条统计项——找圆 · 直径（规格 [9.5, 10.5]）、卡尺 · 宽度（未填规格）、工具字段 测宽.width（11-09 12:00 起才存）；S2 没有
    const auto fnCpk = [](qv::Solution& sol) {
        qv::CpkItem a;
        a.strId = QStringLiteral("cA");
        a.eKind = qv::CpkKind::CheckItem;
        a.strNode = QStringLiteral("找圆");
        a.strKey = QStringLiteral("直径");
        a.strUnit = QStringLiteral("mm");
        qv::CpkItem b = a;
        b.strId = QStringLiteral("cB");
        b.strNode = QStringLiteral("卡尺");
        b.strKey = QStringLiteral("宽度");
        qv::CpkItem f = a;
        f.strId = QStringLiteral("cF");
        f.eKind = qv::CpkKind::ToolField;
        f.strNode = QStringLiteral("测宽");
        f.strKey = QStringLiteral("width");
        f.nSinceMs = p3At(11, 9, 12, 0);
        QString strErr;
        qv::setCpkItems(sol, QStringLiteral("S1"), {a, b, f}, &strErr);
        qv::CpkSpecMap m;
        qv::CpkSpec s;
        s.dLsl = 9.5;
        s.dUsl = 10.5;
        m.insert(QStringLiteral("cA"), s);
        qv::setCpkSpecs(sol, m);
    };
    expect(pRig->setUp(false, QString(), fnCpk), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261109 ZJH 工程师：改规格要「改参数」、改班次要「系统设置」
    pWin->setUiDoc(UiDoc());   // 20261109 ZJH 检测出厂（右栏页签）
    pump(200);
    auto* pDb = new P3FakeDb();   // 20261109 ZJH 不释放（后台线程可能还拿着它）
    pWin->cpkStore()->setClockFn([nNow] { return nNow; });
    pWin->cpkStore()->setFetchFn([pDb](const CpkFetchRequest& req, const std::atomic_bool&) { return pDb->fetch(req); });
    {   // 20261109 ZJH 页签的回填先了结（不然它的请求可能排在统计页的后面，「最后一次请求」就不是统计页的）
        QElapsedTimer tStore;
        tStore.start();
        while (!pWin->cpkStore()->idle() && tStore.elapsed() < 5000) pump(20);
    }
    CpkStatsPage* pPage = pWin->cpkStatsPage();
    auto* pBar = pWin->findChild<TopBar*>();
    expect(pPage && pBar && pBar->statsButton() && pBar->statsButton()->isVisible(), "stats page and the top bar entry exist");
    if (!pPage || !pBar || !pBar->statsButton()) return g_nFails;
    pPage->setClockFn([nNow] { return nNow; });
    const qv::CpkSpec spec0 = qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA"));   // 20261109 ZJH 原规格
    // ---- ① 顶栏「统计」：生产态开页，今天，S1 ----
    pBar->statsButton()->click();
    pump(100);
    expect(p3WaitPage(pPage), "the first query finishes");
    expect(AppMode::instance().mode() == AppMode::Mode::Run && pWin->cpkStatsPageOpen() && pPage->isVisible() && !pWin->panelHost()->isVisible(),
           "the stats page opens over the panel area in production");
    expect(pPage->station() == QStringLiteral("S1"), "the first station with items is picked", pPage->station());
    CpkFetchRequest req = pDb->last();
    expect(req.strStation == QStringLiteral("S1") && req.nFromMs == p3At(11, 10, 0, 0) && req.nToMs == nNow && req.strRecipe.isEmpty() && req.vecItems.size() == 3
               && req.nMaxRows == kCpkMaxRows,
           "today: the fetch asks S1 from midnight to now, all recipes, the three items",
           QStringLiteral("%1 %2 %3 %4 %5").arg(req.strStation).arg(req.nFromMs).arg(req.nToMs).arg(req.strRecipe).arg(req.vecItems.size()));
    QVector<double> vecVals = p3Expected(p3At(11, 10, 0, 0), nNow, QString(), cpkDefaultShifts(), -1);
    CpkResult r = computeCpk(vecVals, spec0);
    expect(pPage->rowCount() == 3 && pPage->cellText(0, CpkStatsPage::Column::N) == QString::number(vecVals.size()) && vecVals.size() == 8,
           "today: n equals the parts picked from the database by the same filter", pPage->cellText(0, CpkStatsPage::Column::N));
    expect(pPage->cellText(0, CpkStatsPage::Column::Cpk) == QString::number(r.dCpk, 'f', 2) && pPage->cellText(0, CpkStatsPage::Column::Ppk) == QString::number(r.dPpk, 'f', 2)
               && pPage->cellText(0, CpkStatsPage::Column::SigmaOverall) == QString::number(r.dSigmaOverall, 'g', 6),
           "today: Cpk / Ppk / overall sigma equal the pure function", pPage->cellText(0, CpkStatsPage::Column::Cpk));
    expect(pPage->cellText(1, CpkStatsPage::Column::Status) == QStringLiteral("未填规格") && pPage->noteText().contains(QStringLiteral("未填规格")),
           "an item without a spec says so in the row and the note", pPage->noteText());
    expect(!pPage->noteText().contains(QStringLiteral("起才有数据")), "today starts after the tool field was added: no since note", pPage->noteText());
    // ---- ② 近 7 天 + 白班 + 配方甲 ----
    pPage->periodCombo()->setCurrentIndex(pPage->periodCombo()->findData(static_cast<int>(CpkPeriod::Last7Days)));
    expect(p3WaitPage(pPage), "last 7 days query finishes");
    expect(pPage->noteText().contains(QStringLiteral("从 11-09 12:00 起才有数据")), "the tool field says from when it has data", pPage->noteText());
    pPage->shiftCombo()->setCurrentIndex(pPage->shiftCombo()->findData(0));
    expect(p3WaitPage(pPage), "day shift query finishes");
    const int nRecipeIdx = pPage->recipeCombo()->findData(QStringLiteral("配方甲"));
    expect(nRecipeIdx > 0 && pPage->recipeCombo()->findData(QStringLiteral("配方乙")) > 0, "recipes read from the database are offered",
           QString::number(pPage->recipeCombo()->count()));
    pPage->recipeCombo()->setCurrentIndex(nRecipeIdx);
    expect(p3WaitPage(pPage), "recipe query finishes");
    req = pDb->last();
    expect(req.nFromMs == p3At(11, 4, 0, 0) && req.nToMs == nNow && req.strRecipe == QStringLiteral("配方甲") && pPage->lastShiftFilter() == 0,
           "last 7 days + day shift + recipe: the request and the shift filter", QStringLiteral("%1 %2 %3").arg(req.nFromMs).arg(req.strRecipe).arg(pPage->lastShiftFilter()));
    vecVals = p3Expected(p3At(11, 4, 0, 0), nNow, QStringLiteral("配方甲"), cpkDefaultShifts(), 0);
    r = computeCpk(vecVals, spec0);
    expect(pPage->cellText(0, CpkStatsPage::Column::N) == QString::number(vecVals.size()) && vecVals.size() == 24,
           "only the day shift's parts of that recipe count", pPage->cellText(0, CpkStatsPage::Column::N) + QStringLiteral(" vs ") + QString::number(vecVals.size()));
    expect(pPage->valuesOf(QStringLiteral("cA")) == vecVals, "the values are the parts' own values in order");
    expect(pPage->cellText(0, CpkStatsPage::Column::Cpk) == QString::number(r.dCpk, 'f', 2), "Cpk equals the pure function for the filtered parts", pPage->cellText(0, CpkStatsPage::Column::Cpk));
    expect(pPage->queryText().contains(QStringLiteral("配方甲")) && pPage->queryText().contains(QStringLiteral("白班")) && pPage->queryText().contains(QStringLiteral("24")),
           "the query line says station, recipe, shift and the count", pPage->queryText());
    // ---- ③ 直方图、单值图 ----
    pPage->selectRow(0);
    pump(50);
    const CpkHistogram hExp = cpkHistogramOf(vecVals);
    const CpkHistogram& h = pPage->histogramView()->histogram();
    expect(h.n == hExp.n && h.nBins == hExp.nBins && h.nBins == cpkSturgesBins(24) && h.vecCounts == hExp.vecCounts && h.dLo == hExp.dLo && h.dWidth == hExp.dWidth,
           "the histogram bins are the pure function's (Sturges)", QStringLiteral("%1 bins").arg(h.nBins));
    expect(h.bCurve && h.dMean == hExp.dMean && h.dSigma == hExp.dSigma && std::fabs(h.dSigma - r.dSigmaOverall) < 1e-12,
           "the normal curve uses this segment's mean and overall sigma", QString::number(h.dSigma));
    expect(pPage->histogramView()->spec() == spec0, "the histogram draws the recipe's spec lines");
    // ---- ④ 生产态在统计页改 USL：当场重算、页上撤销一步回原值、判定页底那份同步 ----
    auto* pSession = new UndoSession(pRig->sol);   // 20261109 ZJH 方案会话（不释放）；闸同组合根：窗口这一侧
    pSession->setGateFn([pWin](QString* pWhy) {
        bool bCpkOnly = false;
        return pWin->undoGate(pWhy, &bCpkOnly);
    });
    pWin->setUndoSession(pSession);
    pump(50);
    expect(pPage->undoButton()->isVisible() && !pPage->undoButton()->isEnabled(), "production: the page shows its own undo (nothing to undo yet)");
    CpkSettingsPanel* pSet = pPage->settingsPanel();
    pSet->setExpanded(true);
    const int nFetch0 = pPage->fetchCount();
    expect(pSet->station() == QStringLiteral("S1") && pSet->cellText(0, CpkSettingsPanel::Column::Usl) == QStringLiteral("10.5") && !pSet->readOnly(),
           "the page's CPK settings follow S1 and are editable for an engineer", pSet->cellText(0, CpkSettingsPanel::Column::Usl));
    expect(pSet->editCell(0, CpkSettingsPanel::Column::Usl, QStringLiteral("10.2")), "USL cell takes the input (tighter: the upper side now limits Cpk)");
    pump(50);
    const qv::CpkSpec spec1 = qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA"));
    const CpkResult r1 = computeCpk(vecVals, spec1);
    expect(spec1.dUsl == 10.2 && pPage->cellText(0, CpkStatsPage::Column::Cpk) == QString::number(r1.dCpk, 'f', 2) && r1.dCpk != r.dCpk,
           "the summary recomputes on the spot", pPage->cellText(0, CpkStatsPage::Column::Cpk));
    expect(pPage->fetchCount() == nFetch0, "a spec change does not re-read the database", QString::number(pPage->fetchCount() - nFetch0));
    expect(pPage->histogramView()->spec() == spec1, "the histogram's USL line moves");
    expect(pSession->canUndo() && pPage->undoButton()->isEnabled(), "the production edit is one undo step");
    pWin->cpkSettingsPanel()->setStation(QStringLiteral("S1"));   // 20261109 ZJH 判定页底那一块（台架没接编辑器：直接给工位）
    expect(pWin->cpkSettingsPanel()->cellText(0, CpkSettingsPanel::Column::Usl) == QStringLiteral("10.2"), "the judge page block shows the same USL",
           pWin->cpkSettingsPanel()->cellText(0, CpkSettingsPanel::Column::Usl));
    pPage->undoButton()->click();
    pump(100);
    expect(qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")) == spec0, "one undo in production puts the USL back",
           QString::number(qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")).dUsl));
    expect(pPage->cellText(0, CpkStatsPage::Column::Cpk) == QString::number(r.dCpk, 'f', 2), "the summary follows the undo", pPage->cellText(0, CpkStatsPage::Column::Cpk));
    expect(pSet->cellText(0, CpkSettingsPanel::Column::Usl) == QStringLiteral("10.5") && pWin->cpkSettingsPanel()->cellText(0, CpkSettingsPanel::Column::Usl) == QStringLiteral("10.5"),
           "both settings blocks follow the undo", pWin->cpkSettingsPanel()->cellText(0, CpkSettingsPanel::Column::Usl));
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "still in production after the undo");
    pPage->redoButton()->click();
    pump(100);
    expect(qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")) == spec1, "redo brings the USL edit back");
    // 20261109 ZJH 改规格要「改参数」，撤它也要：换成操作员，页上的设置只读、撤销被拒、规格不动；再换回工程师
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(100);
    {
        bool bOpOk = true;
        const QString strOpWhy = pWin->undoRedo(true, &bOpOk);
        expect(!bOpOk && strOpWhy.contains(QStringLiteral("改参数")) && qv::cpkSpecsOf(pRig->sol).value(QStringLiteral("cA")) == spec1,
               "an operator cannot undo the CPK step in production", strOpWhy);
        expect(pSet->readOnly(), "the page's CPK settings are read-only for an operator");
    }
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pump(100);
    // 20261109 ZJH 生产态撤不了别的步：调机态记一步改触发，回生产态再开统计页按撤销 → 拒、方案不动
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    pRig->sol.stations[1].trigger = qv::TriggerMode::Hardware;
    expect(pSession->recordApplied(QStringLiteral("改触发"), QString(), false), "a non-CPK step is recorded in setup");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    expect(!pWin->cpkStatsPageOpen(), "switching mode closes the stats page");
    pWin->openCpkStatsPage(QStringLiteral("S1"));
    expect(p3WaitPage(pPage), "reopened page query finishes");
    bool bOk = true;
    const QString strWhy = pWin->undoRedo(true, &bOk);
    expect(!bOk && strWhy.contains(QStringLiteral("生产态只能")) && pRig->sol.stations[1].trigger == qv::TriggerMode::Hardware,
           "production refuses to undo a non-CPK step from the stats page", strWhy);
    // ---- ⑤ 截断、没有件（先回全部班次、全部配方）----
    pPage->shiftCombo()->setCurrentIndex(0);
    expect(p3WaitPage(pPage), "all shifts query finishes");
    pPage->recipeCombo()->setCurrentIndex(0);
    expect(p3WaitPage(pPage), "all recipes query finishes");
    pDb->bTruncate = true;
    pPage->periodCombo()->setCurrentIndex(pPage->periodCombo()->findData(static_cast<int>(CpkPeriod::Today)));
    expect(p3WaitPage(pPage), "truncated query finishes");
    expect(pPage->noteText().contains(QStringLiteral("超过 200000 件")), "a truncated read says so", pPage->noteText());
    pPage->periodCombo()->setCurrentIndex(pPage->periodCombo()->findData(static_cast<int>(CpkPeriod::Yesterday)));
    expect(p3WaitPage(pPage), "yesterday query finishes");
    pPage->recipeCombo()->setCurrentIndex(pPage->recipeCombo()->findData(QStringLiteral("配方乙")));
    expect(p3WaitPage(pPage), "yesterday recipe B query finishes");
    req = pDb->last();
    expect(req.nFromMs == p3At(11, 9, 0, 0) && req.nToMs == p3At(11, 10, 0, 0) - 1, "yesterday asks the whole day", QString::number(req.nToMs));
    // 20261109 ZJH 配方乙从 11-10 00:00 起（第 40 件），昨天没有
    expect(pPage->cellText(0, CpkStatsPage::Column::N) == QStringLiteral("0") && pPage->noteText().contains(QStringLiteral("没有符合条件的件")),
           "no parts: n is 0 and the note says so", pPage->noteText());
    // ---- ⑥ 系统页改三班：存进设置、统计页班次下拉与页签按新表 ----
    pWin->openSystemSettings(0);
    pump(100);
    expect(pWin->settingsPageOpen() && !pWin->cpkStatsPageOpen(), "system settings replace the stats page in the same place");
    GeneralSettingsPanel* pGen = pWin->settingsPage()->general();
    pGen->spinShiftCount()->setValue(3);
    pump(20);
    expect(pGen->note().contains(QStringLiteral("班次没存")), "a third shift that is not filled in yet is not saved", pGen->note());
    pGen->shiftNameEdit(0)->setText(QStringLiteral("早"));
    pGen->shiftStartEdit(0)->setTime(QTime(6, 0));
    pGen->shiftEndEdit(0)->setTime(QTime(14, 0));
    pGen->shiftNameEdit(1)->setText(QStringLiteral("中"));
    pGen->shiftStartEdit(1)->setTime(QTime(14, 0));
    pGen->shiftEndEdit(1)->setTime(QTime(22, 0));
    pGen->shiftNameEdit(2)->setText(QStringLiteral("夜"));
    pGen->shiftStartEdit(2)->setTime(QTime(22, 0));
    pGen->shiftEndEdit(2)->setTime(QTime(6, 0));   // 20261109 ZJH 最后一格填好：整张表合法才存
    pump(50);
    const CpkShiftTable three{CpkShift{QStringLiteral("早"), 6 * 60, 14 * 60}, CpkShift{QStringLiteral("中"), 14 * 60, 22 * 60}, CpkShift{QStringLiteral("夜"), 22 * 60, 6 * 60}};
    expect(cpkShiftsFromJson(AppSettings::shiftsJson()) == three && pGen->note() == QStringLiteral("已生效"), "three shifts are saved to the machine settings",
           AppSettings::shiftsJson());
    expect(pWin->cpkStore()->shifts() == three && pWin->cpkStore()->currentShift() == 2, "the tab's data layer takes the new shifts at once");
    pWin->openCpkStatsPage();
    expect(p3WaitPage(pPage), "stats page after the shift change finishes");
    expect(pPage->shiftCombo()->count() == 4 && pPage->shiftCombo()->itemText(3).contains(QStringLiteral("夜 22:00–06:00")), "the shift filter lists the new shifts",
           pPage->shiftCombo()->itemText(3));
    // ---- ⑦ 页签「本班」：此刻的夜班 22:00 起 ----
    pWin->closeCpkStatsPage();
    pump(50);
    CpkPanel* pPanel = pWin->cpkPanel();
    pPanel->rangeCombo()->setCurrentIndex(pPanel->rangeCombo()->findData(static_cast<int>(CpkRange::Kind::Shift)));
    QElapsedTimer t;
    t.start();
    while (!pWin->cpkStore()->idle() && t.elapsed() < 5000) pump(20);
    req = pDb->last();
    const QVector<double> vecNight = p3Expected(p3At(11, 9, 22, 0), nNow, QString(), three, 2);
    expect(req.nFromMs == p3At(11, 9, 22, 0) && req.nLastN == 0, "this shift: the tab asks from the night shift's start", QString::number(req.nFromMs));
    expect(pPanel->cellText(0, CpkPanel::Column::N) == QString::number(vecNight.size()) && vecNight.size() == 12, "this shift: the tab counts the night shift's parts",
           pPanel->cellText(0, CpkPanel::Column::N));
    expect(pPanel->noteText().contains(QStringLiteral("本班：夜 22:00–06:00")), "the tab says which shift", pPanel->noteText());
    // ---- ⑧ 「返回」：面板区露回 ----
    pWin->openCpkStatsPage();
    pump(50);
    pPage->backButton()->click();
    pump(50);
    expect(!pWin->cpkStatsPageOpen() && !pPage->isVisible() && pWin->panelHost()->isVisible(), "back shows the panel area again");
    return g_nFails;
}

// ============================================================================
// 20261109 ZJH CPK 统计 P4 场景 cpkp4（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「P4 定」）：同 cpkp3 的假钟（11-10 03:30）与假库（60 件）。
// ① 开统计页：有件时「导出 CSV…」可点；查询在途时置灰（悬停说正在读）；近 7 天 + 白班 + 配方甲 的缺省文件名；
// ② 导出到临时目录：点下那一刻置灰、在导（再点被拒）；紧接着换班次——导的是点按钮那一刻的快照（24 件），页上照常重查（40 件）；
// ③ 读回两份：BOM；汇总每项一行，Cpk / n / 状态与表上那格对得上（Cpk 按页上两位小数原样复现）、配方 / 班次 / 起止、工具字段的备注；
//    明细行数 = 表上 n、件号 / 配方 / 工位判定 / 值；提示行说「已导出 2 份（24 件）」与两份全路径；
// ④ 没有件：置灰、悬停说原因、exportTo 拒；⑤ 写不进的目录：提示行说导出没成、不留文件
// ============================================================================
namespace {
// 20261109 ZJH 读一份导出的 CSV：去 BOM、按 CRLF 分行、按逗号切格（本场景的名字里没有逗号 / 引号 / 换行）；*pBom 收「开头是不是 BOM」
QVector<QStringList> p4ReadCsv(const QString& strPath, bool* pBom) {
    QFile f(strPath);
    *pBom = false;
    if (!f.open(QIODevice::ReadOnly)) return {};
    QByteArray ba = f.readAll();
    *pBom = ba.startsWith("\xEF\xBB\xBF");
    if (*pBom) ba.remove(0, 3);
    QVector<QStringList> vec;
    for (const QString& strLine : QString::fromUtf8(ba).split(QStringLiteral("\r\n"), Qt::SkipEmptyParts)) vec << strLine.split(QLatin1Char(','));
    return vec;
}
// 20261109 ZJH 等导出了结（最多 10 s）
bool p4WaitExport(CpkStatsPage* pPage) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 10000) {
        pump(20);
        if (!pPage->exporting()) return true;
    }
    return !pPage->exporting();
}
}   // namespace

int scenarioCpkP4(const QString& strRoot) {
    auto* pRig = new DesignUiRig();   // 20261109 ZJH 故意不释放（进程收尾一把杀）
    const qint64 nNow = p3At(11, 10, 3, 30);   // 20261109 ZJH 假钟（同 cpkp3）
    // 20261109 ZJH 方案：S1 三条统计项（同 cpkp3）——找圆 · 直径（规格 [9.5, 10.5]）、卡尺 · 宽度（未填规格）、工具字段 测宽.width（11-09 12:00 起才存）
    const auto fnCpk = [](qv::Solution& sol) {
        qv::CpkItem a;
        a.strId = QStringLiteral("cA");
        a.eKind = qv::CpkKind::CheckItem;
        a.strNode = QStringLiteral("找圆");
        a.strKey = QStringLiteral("直径");
        a.strUnit = QStringLiteral("mm");
        qv::CpkItem b = a;
        b.strId = QStringLiteral("cB");
        b.strNode = QStringLiteral("卡尺");
        b.strKey = QStringLiteral("宽度");
        qv::CpkItem f = a;
        f.strId = QStringLiteral("cF");
        f.eKind = qv::CpkKind::ToolField;
        f.strNode = QStringLiteral("测宽");
        f.strKey = QStringLiteral("width");
        f.nSinceMs = p3At(11, 9, 12, 0);
        QString strErr;
        qv::setCpkItems(sol, QStringLiteral("S1"), {a, b, f}, &strErr);
        qv::CpkSpecMap m;
        qv::CpkSpec s;
        s.dLsl = 9.5;
        s.dUsl = 10.5;
        m.insert(QStringLiteral("cA"), s);
        qv::setCpkSpecs(sol, m);
    };
    expect(pRig->setUp(false, QString(), fnCpk), "rig set up");
    RunWindow* pWin = pRig->pWin.get();
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);   // 20261109 ZJH 操作员：导出照现有记录导出，不另要权限
    pWin->setUiDoc(UiDoc());
    pump(200);
    auto* pDb = new P3FakeDb();   // 20261109 ZJH 不释放（后台线程可能还拿着它）
    pWin->cpkStore()->setClockFn([nNow] { return nNow; });
    pWin->cpkStore()->setFetchFn([pDb](const CpkFetchRequest& req, const std::atomic_bool&) { return pDb->fetch(req); });
    {   // 20261109 ZJH 页签的回填先了结
        QElapsedTimer tStore;
        tStore.start();
        while (!pWin->cpkStore()->idle() && tStore.elapsed() < 5000) pump(20);
    }
    CpkStatsPage* pPage = pWin->cpkStatsPage();
    expect(pPage && pPage->exportButton(), "the stats page has an export button");
    if (!pPage || !pPage->exportButton()) return g_nFails;
    QPushButton* pBtn = pPage->exportButton();
    pPage->setClockFn([nNow] { return nNow; });
    // ---- ① 开页：今天有件 → 可点 ----
    pWin->openCpkStatsPage(QStringLiteral("S1"));
    expect(p3WaitPage(pPage), "the first query finishes");
    expect(pBtn->isVisible() && pBtn->isEnabled() && pBtn->text().contains(QStringLiteral("导出 CSV")), "with parts the export button is enabled", pBtn->toolTip());
    // 20261109 ZJH 近 7 天 + 白班 + 配方甲；查询在途时置灰（换筛选那一刻同步发出查询，收尾排在事件循环里：此刻还没回来）
    pPage->periodCombo()->setCurrentIndex(pPage->periodCombo()->findData(static_cast<int>(CpkPeriod::Last7Days)));
    expect(pPage->loading() && !pBtn->isEnabled() && pBtn->toolTip().contains(QStringLiteral("正在读")), "while a query is in flight the button is greyed and says why", pBtn->toolTip());
    expect(p3WaitPage(pPage), "last 7 days query finishes");
    pPage->shiftCombo()->setCurrentIndex(pPage->shiftCombo()->findData(0));
    expect(p3WaitPage(pPage), "day shift query finishes");
    pPage->recipeCombo()->setCurrentIndex(pPage->recipeCombo()->findData(QStringLiteral("配方甲")));
    expect(p3WaitPage(pPage), "recipe query finishes");
    expect(pBtn->isEnabled(), "parts again: enabled", pBtn->toolTip());
    expect(pPage->exportDefaultName() == QStringLiteral("S1_配方甲_20261104-0000-20261110-0330_白班_cpk汇总.csv"), "the default file name has station, recipe, range and shift",
           pPage->exportDefaultName());
    // 20261109 ZJH 记下点按钮那一刻表上的字（之后换时间段，表会变）
    const int nRows = pPage->rowCount();
    QStringList lstName, lstN, lstCpk, lstStatus;
    for (int r = 0; r < nRows; ++r) {
        lstName << pPage->cellText(r, CpkStatsPage::Column::Item);
        lstN << pPage->cellText(r, CpkStatsPage::Column::N);
        lstCpk << pPage->cellText(r, CpkStatsPage::Column::Cpk);
        lstStatus << pPage->cellText(r, CpkStatsPage::Column::Status);
    }
    const int nParts = static_cast<int>(pPage->parts().size());
    expect(nRows == 3 && nParts == 24 && lstN.value(0) == QStringLiteral("24"), "three rows, 24 parts of the day shift and recipe A", lstN.join(QLatin1Char(' ')));
    // ---- ② 导出：点下那一刻置灰、在导；紧接着换班次（快照按值）----
    const QString strDir = strRoot + QStringLiteral("/cpk_export");
    QDir().mkpath(strDir);
    const QString strSum = strDir + QLatin1Char('/') + pPage->exportDefaultName();
    const QString strDet = cpkExportDetailPath(strSum);
    expect(strDet.endsWith(QStringLiteral("_白班_cpk明细.csv")), "the detail file sits next to the summary", strDet);
    expect(pPage->exportTo(strSum), "export starts");
    expect(pPage->exporting() && !pBtn->isEnabled() && pBtn->toolTip().contains(QStringLiteral("正在导出")), "while exporting the button is greyed and says why", pBtn->toolTip());
    expect(!pPage->exportTo(strSum), "a second export while one runs is refused");
    pPage->shiftCombo()->setCurrentIndex(0);   // 20261109 ZJH 换筛选（全部班次）：页上重查，此后页上是 40 件，文件里仍是点按钮那一刻的 24 件
    expect(pPage->noteText().contains(QStringLiteral("正在导出")), "a filter change while exporting keeps the exporting line", pPage->noteText());
    expect(p4WaitExport(pPage) && p3WaitPage(pPage), "the export and the new query both finish");
    expect(pPage->parts().size() == 40 && pBtn->isEnabled(), "after the export the page shows the new filter's 40 parts and the button is enabled again", pBtn->toolTip());
    const QString strNote = pPage->noteText();
    expect(strNote.contains(QStringLiteral("已导出 2 份（24 件）")) && strNote.contains(QDir::toNativeSeparators(strSum)) && strNote.contains(QDir::toNativeSeparators(strDet)),
           "the note says two files with the snapshot's 24 parts and both full paths", strNote);
    // ---- ③ 读回两份 ----
    bool bBom = false;
    const QVector<QStringList> vecSum = p4ReadCsv(strSum, &bBom);
    const QStringList lstHead = cpkSummaryHeader();
    const auto col = [&lstHead](const char* sz) { return static_cast<int>(lstHead.indexOf(QString::fromUtf8(sz))); };
    expect(bBom && vecSum.size() == nRows + 1 && vecSum.value(0) == lstHead, "summary: BOM, the header and one line per table row", QString::number(vecSum.size()));
    if (vecSum.size() != nRows + 1) return g_nFails;
    for (int r = 0; r < nRows; ++r) {
        const QStringList& lst = vecSum.at(r + 1);
        if (lst.size() != lstHead.size()) {
            expect(false, "summary line has every column", lst.join(QLatin1Char('|')));
            continue;
        }
        const QString strUnit = lst.value(col("单位"));
        const QString strShown = lst.value(col("统计项")) + (strUnit.isEmpty() ? QString() : QStringLiteral(" (") + strUnit + QLatin1Char(')'));   // 20261109 ZJH 表上名字带单位
        expect(strShown == lstName.at(r), "summary item equals the table row", strShown + QStringLiteral(" vs ") + lstName.at(r));
        expect(lst.value(col("n")) == lstN.at(r), "summary n equals the table cell", lst.value(col("n")) + QStringLiteral(" vs ") + lstN.at(r));
        const QString strCpkCsv = lst.value(col("Cpk"));
        const QString strCpkShown = strCpkCsv.isEmpty() ? QStringLiteral("—") : QString::number(strCpkCsv.toDouble(), 'f', 2);   // 20261109 ZJH 按页上两位小数复现
        expect(strCpkShown == lstCpk.at(r), "summary Cpk reproduces the table cell digit for digit", strCpkCsv + QStringLiteral(" vs ") + lstCpk.at(r));
        expect(lst.value(col("配方")) == QStringLiteral("配方甲") && lst.value(col("班次")) == QStringLiteral("白班 08:00–20:00") && lst.value(col("工位")) == QStringLiteral("S1")
                   && lst.value(col("起")) == QStringLiteral("2026-11-04 00:00:00") && lst.value(col("止")) == QStringLiteral("2026-11-10 03:30:00"),
               "summary says station, recipe, shift and the inclusive range", lst.mid(2, 5).join(QLatin1Char('|')));
    }
    expect(vecSum.value(1).value(col("状态")) == lstStatus.value(0) && lstStatus.value(0) == QStringLiteral("样本少"), "row A status is the table's", vecSum.value(1).value(col("状态")));
    expect(vecSum.value(1).value(col("LSL")) == QStringLiteral("9.5") && vecSum.value(1).value(col("USL")) == QStringLiteral("10.5"), "row A carries the recipe's spec");
    expect(vecSum.value(2).value(col("状态")) == QStringLiteral("未填规格") && vecSum.value(2).value(col("LSL")).isEmpty() && vecSum.value(2).value(col("Cpk")).isEmpty(),
           "row B: no spec, empty limits and Cpk", vecSum.value(2).join(QLatin1Char('|')));
    expect(vecSum.value(3).value(col("状态")) == QStringLiteral("没有数据") && vecSum.value(3).value(col("备注")).contains(QStringLiteral("从 2026-11-09 12:00:00 起才有数据")),
           "the tool field row says from when it has data", vecSum.value(3).value(col("备注")));
    const QVector<QStringList> vecDet = p4ReadCsv(strDet, &bBom);
    expect(bBom && vecDet.size() == nParts + 1 && nParts == lstN.value(0).toInt(), "detail: BOM and one line per part (= the table's n)", QString::number(vecDet.size()));
    if (vecDet.size() != nParts + 1) return g_nFails;
    expect(vecDet.at(0).mid(0, 9) == QStringList{QStringLiteral("时间"), QStringLiteral("件号"), QStringLiteral("序号"), QStringLiteral("工位"), QStringLiteral("配方"),
                                                 QStringLiteral("工位判定"), QStringLiteral("找圆 · 直径 (mm)"), QStringLiteral("卡尺 · 宽度 (mm)"), QStringLiteral("测宽 · width (mm)")},
           "detail header: fixed columns then one column per item with its unit", vecDet.at(0).join(QLatin1Char('|')));
    // 20261109 ZJH 第一件：白班第一件 = 第 8 件（11-09 08:00，件号 9）
    const QStringList lstFirst = vecDet.value(1);   // 20261110 ZJH 取值不取下标：件数不对时变红而不是 Debug 断言弹框挂住
    expect(lstFirst.value(0) == QStringLiteral("2026-11-09 08:00:00.000") && lstFirst.value(1) == QStringLiteral("9") && lstFirst.value(3) == QStringLiteral("S1")
               && lstFirst.value(4) == QStringLiteral("配方甲") && lstFirst.value(5) == QStringLiteral("OK")
               && lstFirst.value(6) == QString::number(P3FakeDb::diaOf(8), 'g', 10) && lstFirst.value(8).isEmpty(),
           "the first detail line: time, part no, station, recipe, verdict, value; the tool field is empty", lstFirst.join(QLatin1Char('|')));
    // ---- ④ 没有件：昨天 + 配方乙 ----
    pPage->periodCombo()->setCurrentIndex(pPage->periodCombo()->findData(static_cast<int>(CpkPeriod::Yesterday)));
    expect(p3WaitPage(pPage), "yesterday query finishes");
    pPage->recipeCombo()->setCurrentIndex(pPage->recipeCombo()->findData(QStringLiteral("配方乙")));
    expect(p3WaitPage(pPage), "recipe B query finishes");
    expect(pPage->parts().isEmpty() && !pBtn->isEnabled() && pBtn->toolTip().contains(QStringLiteral("没有件")), "no parts: greyed, says why", pBtn->toolTip());
    expect(!pPage->exportTo(strDir + QStringLiteral("/none_cpk汇总.csv")) && !QFile::exists(strDir + QStringLiteral("/none_cpk汇总.csv")), "no parts: exportTo refuses");
    expect(!pPage->noteText().contains(QStringLiteral("已导出")), "a new query clears the finished export's line", pPage->noteText());
    // ---- ⑤ 截断：汇总每一行的备注都说；写不进的目录：说导出没成、不留文件 ----
    pPage->recipeCombo()->setCurrentIndex(0);
    expect(p3WaitPage(pPage), "all recipes query finishes");
    pDb->bTruncate = true;   // 20261109 ZJH 下一次读库回「截断了」
    pPage->periodCombo()->setCurrentIndex(pPage->periodCombo()->findData(static_cast<int>(CpkPeriod::Last7Days)));
    expect(p3WaitPage(pPage), "last 7 days query finishes again (truncated)");
    expect(pPage->noteText().contains(QStringLiteral("超过 200000 件")), "the page says the read was truncated", pPage->noteText());
    const QString strTrunc = strDir + QStringLiteral("/trunc_cpk汇总.csv");
    expect(pPage->exportTo(strTrunc) && p4WaitExport(pPage), "the truncated export finishes");
    {
        const QVector<QStringList> vecTrunc = p4ReadCsv(strTrunc, &bBom);
        bool bAll = vecTrunc.size() == nRows + 1;   // 20261109 ZJH 表头 + 每项一行
        for (int r = 1; r < vecTrunc.size(); ++r) bAll = bAll && vecTrunc.at(r).value(col("备注")).startsWith(QStringLiteral("超过 200000 件：只统计了最近的 200000 件（从 2026-11-09 04:00:00 起）"));
        expect(bAll && QFile::exists(strDir + QStringLiteral("/trunc_cpk明细.csv")), "every summary row of a truncated export says so with the earliest kept part",
               vecTrunc.value(1).value(col("备注")));
    }
    const QString strBad = strRoot + QStringLiteral("/no/such/dir/x_cpk汇总.csv");
    expect(pPage->exportTo(strBad), "export to a missing folder starts");
    expect(p4WaitExport(pPage), "the failing export finishes");
    expect(pPage->noteText().contains(QStringLiteral("导出没成")) && !QFile::exists(strBad) && !QFile::exists(cpkExportDetailPath(strBad)) && pBtn->isEnabled(),
           "a failed export says so, leaves no file and enables the button again", pPage->noteText());
    return g_nFails;
}

// 20261019 ZJH 子进程入口（TestMain 见到 --uidesign-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录
int runUiDesignUiChild(int argc, char** argv) {
#ifdef _WIN32
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
#endif
    if (argc < 4) return 90;
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzUiDesignChildTest"));   // 20261019 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzUiDesignChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);
    const QString strRoot = QString::fromLocal8Bit(argv[3]);
    // 20261019 ZJH 设置一律写临时目录：运行窗口构造时读启动态、场景里切态会落盘（AppMode::setMode → app/mode），不隔离就读写用户真实的注册表
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    AppSettings::setSettingsScope(QStringLiteral("QuartzUiDesignChildTest"), QStringLiteral("QuartzUiDesignChildTest"));
    Theme::setSettingsScope(QStringLiteral("QuartzUiDesignChildTest"), QStringLiteral("QuartzUiDesignChildTest"));
    quartz::foundation::Paths::setRoot(strRoot);   // 20261019 ZJH 日志 / 审计落临时根
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    int nRc = 91;
    if (strScenario == QStringLiteral("runplace")) nRc = scenarioRunPlace();   // 20261019 ZJH Q14a-T3
    else if (strScenario == QStringLiteral("designer")) nRc = scenarioDesigner(strRoot);     // 20261019 ZJH Q14a-T4
    else if (strScenario == QStringLiteral("designer2")) nRc = scenarioDesigner2(strRoot);   // 20261019 ZJH Q14a-T4
    else if (strScenario == QStringLiteral("runplace2")) nRc = scenarioRunPlace2();          // 20261019 ZJH Q14a 评审修正
    else if (strScenario == QStringLiteral("designer3")) nRc = scenarioDesigner3(strRoot);   // 20261019 ZJH Q14a 评审修正
    else if (strScenario == QStringLiteral("system")) nRc = scenarioSystem();                // 20261019 ZJH Q14b
    else if (strScenario == QStringLiteral("syswidgets")) nRc = scenarioSysWidgets();        // 20261019 ZJH Q14b 评审补
    else if (strScenario == QStringLiteral("expose")) nRc = scenarioExpose(strRoot);         // 20261019 ZJH Q14c
    else if (strScenario == QStringLiteral("views")) nRc = scenarioViews();                  // 20261019 ZJH Q14d
    else if (strScenario == QStringLiteral("dataviz")) nRc = scenarioDataViz(strRoot);       // 20261019 ZJH Q14e
    else if (strScenario == QStringLiteral("i18n")) nRc = scenarioI18n(strRoot);             // 20261019 ZJH Q14g
    else if (strScenario == QStringLiteral("interact")) nRc = scenarioInteract();            // 20261019 ZJH Q14f
    else if (strScenario == QStringLiteral("uip1")) nRc = scenarioUiP1();                    // 20261022 ZJH 界面 P1
    else if (strScenario == QStringLiteral("p3c")) nRc = scenarioTopBarP3c();                // 20261028 ZJH P3-c 顶栏三组
    else if (strScenario == QStringLiteral("p3d")) nRc = scenarioNativeP3d();                // 20261028 ZJH P3-d 原生控件补主题
    else if (strScenario == QStringLiteral("p3kit")) nRc = scenarioThemedKitP3();            // 20261028 ZJH P3 部件
    else if (strScenario == QStringLiteral("p3h")) nRc = scenarioInfoTipsP3h();              // 20261028 ZJH P3-h 常驻说明收进 ⓘ
    else if (strScenario == QStringLiteral("p3z")) nRc = scenarioSpecGapsP3z();              // 20261028 ZJH P3-z 终审规范轴补缺
    else if (strScenario == QStringLiteral("p3e")) nRc = scenarioStatusColorsP3e();          // 20261028 ZJH P3-e 状态色、胶囊、危险语气、跟主题的行内样式
    else if (strScenario == QStringLiteral("checkcols")) nRc = scenarioCheckTableColumns();  // 20261029 ZJH 审核 A7-5 检查项表列宽不再逐格重量
    else if (strScenario == QStringLiteral("p3gi")) nRc = scenarioEmptyRegionP3gi(strRoot);  // 20261028 ZJH P3-g / i 空状态、判定块待机、区块标题条与缝
    else if (strScenario == QStringLiteral("newsol")) nRc = scenarioNewSolution(strRoot);    // 20261024 ZJH P2-a2 新建方案
    else if (strScenario == QStringLiteral("stlist")) nRc = scenarioStationList(strRoot);    // 20261024 ZJH P2-a3 左栏工位列表
    else if (strScenario == QStringLiteral("strename")) nRc = scenarioStationRename(strRoot);   // 20261024 ZJH P2-a5 左栏改工位名
    else if (strScenario == QStringLiteral("a4")) nRc = scenarioRecipeMenus(strRoot);        // 20261024 ZJH P2-a4 顶栏方案 / 配方下拉
    else if (strScenario == QStringLiteral("undo")) nRc = scenarioUndo(strRoot);             // 20261025 ZJH P2-b1 方案会话的撤销栈
    else if (strScenario == QStringLiteral("undocmds")) nRc = scenarioUndoCmds(strRoot);     // 20261025 ZJH P2-b1 编辑器各种命令跨工位撤 / 重做
    else if (strScenario == QStringLiteral("undostations")) nRc = scenarioUndoStations(strRoot);   // 20261025 ZJH P2-b2a 加 / 删 / 改名工位进栈
    else if (strScenario == QStringLiteral("undorecipes")) nRc = scenarioUndoRecipes(strRoot);     // 20261025 ZJH P2-b2b 配方进栈
    else if (strScenario == QStringLiteral("undonewsolboot")) nRc = scenarioUndoNewSolutionBoot(strRoot);   // 20261104 ZJH U3：开机没有方案建第一个不进栈
    else if (strScenario == QStringLiteral("limitsheet")) nRc = scenarioLimitSheet(strRoot);       // 20261102 ZJH P3-3 / P3-4 上下限入口、认试跑、开着就刷新
    else if (strScenario == QStringLiteral("judgesource")) nRc = scenarioJudgeSource(strRoot);     // 20261104 ZJH P1 评审第 2 条：判定那一步与别的步同源（试跑更新就认试跑）
    else if (strScenario == QStringLiteral("judgepage")) nRc = scenarioJudgePage(strRoot);         // 20261104 ZJH P3d：判定页两个入口、图在上表在下、判定列
    else if (strScenario == QStringLiteral("judgerecent")) nRc = scenarioJudgeRecent(strRoot);     // 20261104 ZJH P3d：按最近 20 件定上下限、一步撤销、突出工具
    else if (strScenario == QStringLiteral("judgetol")) nRc = scenarioJudgeTol(strRoot);
    else if (strScenario == QStringLiteral("judgestale")) nRc = scenarioJudgeStale(strRoot);   // 20261112 ZJH 走查修复二评审：旧值作废成缺值 / 实测列来源字样
    else if (strScenario == QStringLiteral("judgetol2")) nRc = scenarioJudgeTol2();   // 20261111 ZJH S4 评审修复：总表单独核（S2/S3/S4/S5/S7/S8/S13、菜单边距、右键入口）           // 20261111 ZJH S4a：判定总表按 ±公差 / 本行按图集定限
    else if (strScenario == QStringLiteral("p4prod")) nRc = scenarioP4Production(strRoot);         // 20261104 ZJH P4：生产出厂去掉左栏、多工位并排；老布局不动；「界面」能加回
    else if (strScenario == QStringLiteral("newsolchips")) nRc = scenarioNewSolutionChips(strRoot);   // 20261104 ZJH P4：新建方案框相机小签
    else if (strScenario == QStringLiteral("newsolmarks")) nRc = scenarioNewSolutionMarks(strRoot);   // 20261107 ZJH S1：对位行按对位方式 + Mark 数
    else if (strScenario == QStringLiteral("designergrid")) nRc = scenarioDesignerGrid(strRoot);       // 20261109 ZJH G1：工位画面骨架照生产网格
    else if (strScenario == QStringLiteral("snapui")) nRc = scenarioSnapUi(strRoot);                 // 20261110 ZJH S1–S3：贴边 + 参考线、等宽等高等距、一键整理
    else if (strScenario == QStringLiteral("roleview")) nRc = scenarioRoleView(strRoot);             // 20261110 ZJH R1：设计页落在当前角色的运行视图、页签写角色、状态行提示
    else if (strScenario == QStringLiteral("cpkp1")) nRc = scenarioCpkP1();                           // 20261109 ZJH CPK 统计 P1：右栏页签与设置
    else if (strScenario == QStringLiteral("cpkp3")) nRc = scenarioCpkP3();                           // 20261109 ZJH CPK 统计 P3：统计页、班次、生产态撤销
    else if (strScenario == QStringLiteral("cpkp4")) nRc = scenarioCpkP4(strRoot);                    // 20261109 ZJH CPK 统计 P4：统计页导出两份 CSV
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261026 ZJH 打结论行、直接终止本进程（见 UiChildSupport.h）
}

TEST_CASE("Q14a-T3 runplace: production picks the role's run view, places panels by mapped design rects with the widget order as z order, re-places on resize, reuses instances across views, rebuilds them for a new document, skips unknown kinds, keeps the window width") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("runplace"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a-T4 designer: opens in place as setup page 4, library greys built-ins already in the view, inserts real previews, edits apply at once, saves after a pause, clamps, undoes, nudges, drags, resizes, band-selects, adds and renames views, warns about cover, finish hands the document to the run window") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("designer"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a-T4 designer2: production preview keeps the page and its history, reopening keeps the session, closing and logging out save before closing") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("designer2"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a review runplace2: same-numbered instances in two views are two widgets, hidden image displays are not fed and catch up when shown, kind minimums cover widget minimums") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("runplace2"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14a review designer3: renaming, pending input, refused values, shortcut override, canvas gestures, property editors, align buttons, save failures, open menus and window close") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("designer3"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14b system: run control, line state and take-over follow the line runtime; bound buttons follow it too; previews are the real widgets") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("system"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14d views: tab pages follow role access, dialog buttons open one dialog per view, nest, close and close with role changes, read-only views grey controls, the designer edits access and view targets") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("views"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14f interact: sliders write on release or after keys stop and ignore the wheel without focus, radio groups write on click and hide rows that do not fit, text boxes write on return and refuse text that is not a number, all grey in read-only views, previews are the real widgets") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("interact"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14e dataviz: tables show parameters and results with spilled multi-values, plots draw the newest N parts from every record and the values of the latest part, pictures keep their aspect, views paint background colour and image, the designer edits cells, picks images and decimals") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("dataviz"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14c expose: param widgets show and write solution values (audit, notify, footer), skip same values, keep typing, revert refusals, results drive labels and lights, remote control greys them, operators must log in, the designer filters exposes by kind") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("expose"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14b syswidgets: layout, press and release rules, double click, hover, pixels, state block branches, switch handle and rules, unknown actions, alarm panel acks") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("syswidgets"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q14g i18n: the language select switches user texts, tab names and dialog titles live, writes and audits the setting, ignores the same language; the designer edits, exports and imports translations; 100% zoom") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("i18n"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261022 ZJH 界面 P1（docs/界面审核-2026-10-22.md）：出厂操作员画面能确认报警、看历史；顶栏一键单次运行
TEST_CASE("UIP1 ui: factory side tabs hold template, history and alarm; the alarm badge counts, opens the alarm page and hides when acked; panels placed alone sit on the panel host; the top bar has a single-run button") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("uip1"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261028 ZJH P3 部件（设计 §5 §7 §8 §9）
TEST_CASE("P3-kit ui: inline banner levels, empty state, info tip and region header behave") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3kit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261028 ZJH P3-h 常驻折行说明收进 ⓘ（设计 §8）
TEST_CASE("P3-h ui: resident explanations moved into info tips right after what they explain, no plain label keeps the long text") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3h"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261028 ZJH P3-z 终审规范轴补缺（设计 §2 §3 §4 §6）
TEST_CASE("P3-z ui: category icons in the tool library, glyph-free run chip with icons, node setup bar icons, SPC labels on the right, spin arrows kept under the theme, hi-dpi pixmaps") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3z"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261028 ZJH P3-g / i 空状态、判定块待机、区块标题条与区块缝（设计 §7 §9）
TEST_CASE("P3-gi ui: setup regions sit 8 px apart with region headers, production panels carry headers inside, the idle verdict reads standby, empty alarms, limits, flow list and an unrun tool show empty states") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3gi"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261028 ZJH P3-e 状态色、胶囊、危险语气、跟主题的行内样式（设计 §5）
TEST_CASE("P3-e ui: check table pills and stripes, danger tone on delete, link banner, themed inline styles follow a theme switch") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3e"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261029 ZJH 审核 A7-5：检查项表四列不再 ResizeToContents（逐格写字时整列重量），填完量一次；200 行十轮重摆在阈值内；列宽照样跟内容
TEST_CASE("audit A7-5 check table columns: the short columns are not ResizeToContents, ten rebuilds of 200 rows stay under the limit, and the columns still fit and follow their contents") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("checkcols"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
}

// 20261028 ZJH P3-d 原生控件补主题（设计 §4）
TEST_CASE("P3-d ui: with the proxy style a checked check box and radio button draw the accent colour and the tree draws a dim chevron") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3d"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261028 ZJH P3-c 顶栏三组（设计 docs/superpowers/specs/2026-10-28-quartz-p3-visual-system-design.md §3）
TEST_CASE("P3-c ui: the top bar has three groups, icon-only buttons carry tooltips, start is green and stop red, the camera cell lives in the footer, setup page entries form one segment group") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("p3c"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261024 ZJH P2-a2「新建方案」框与入口（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a2）
TEST_CASE("P2-a2 newsol ui: the dialog's defaults dodge existing names and free cameras, alignment rows assign cameras per point, refusals stay in the dialog in red, rows add and remove; an empty library shows 新建方案…, the permission gate and cancel write nothing, creating switches to the new solution") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("newsol"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261024 ZJH P2-a3 调机态左栏工位列表（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a3）
TEST_CASE("P2-a3 stlist ui: setup mode lists top-level stations, a click switches, 加工位 adds inspection and alignment stations through the composition-root hop, the line gate refuses in the dialog, removal confirms, cancels and reports refusals, operators are stopped, run mode hides it") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("stlist"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("P2-a5 strename ui: the rename button only with a hook; renaming follows the list and the editor to the new name; double-click opens it; a clash or the line gate shows red text and keeps the dialog; run mode opens nothing") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("strename"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261025 ZJH P2-b1 方案会话的撤销栈（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md）
TEST_CASE("P2-b1 undo ui: steps on two stations stay on one stack; Ctrl+Z / the top-bar button switch the editor back to the step's station and restore the solution byte for byte; Ctrl+Y / Ctrl+Shift+Z redo; recorded edits undo; outside writes clear it; run mode neither shows nor answers") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("undo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261104 ZJH U3：同一场景末段改成新建方案进栈（原来断言清栈）
TEST_CASE("P2-b2b undorecipes ui: undoing a copied new recipe goes back to the old one with the unsaved change, a recipe switch undoes / redoes, a removed station's sibling recipe file comes back byte for byte, another solution or a PLC switch clears the stack; U3 a new solution goes onto the stack (undo reopens the old one as saved, redo the new one, refused while running or when the old one is gone, run mode not recorded)") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("undorecipes"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261104 ZJH U3：开机没有方案建的第一个不进栈（没有可回的）；从它再建第二个照常进栈
TEST_CASE("U3 undonewsolboot ui: the first solution built with none open is not recorded; the next one built from it is, and the footer undo goes back to the first") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("undonewsolboot"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("P2-b2a undostations ui: adding, removing and renaming stations go onto the stack — the footer offers undo, a removed first station goes back in place, undoing a rename renames back, a refused undo leaves the stack, a stale footer button undoes nothing") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("undostations"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("P2-b1 undocmds ui: every editor command (tool, parameter value, trigger edge, group / rename / ungroup, expose / rename / unexpose, delete) undoes from another station byte for byte and redoes byte for byte") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("undocmds"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261024 ZJH P2-a4 顶栏「方案 ▾ / 配方 ▾」（设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §1 a4）
TEST_CASE("P2-a4 menus ui: the solution menu lists lines and new solution, the recipe menu only the open line's recipes, setup mode adds new recipe (all defaults marks tools unset, the footer tells the number and the PLC way), picking another line switches to its first recipe") {
    QString strOut;
    const int nRc = runDesignUiChildProcess(QStringLiteral("a4"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261102 ZJH P3-3 / P3-4（用户 11-01 现场走查第 10、11 条）：结果页签右键「设上下限…」直达总表那一项；总表认编辑器的试跑、开着就跟着记录刷新（1 秒节流、不冲掉正在敲的格子）
TEST_CASE("P3-3/P3-4 limit sheet: the result tab menu has set limits that opens the sheet on that row editing the lower limit, the open sheet takes the trial run's items and follows new records at most once a second without disturbing an open editor") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("limitsheet"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
}

// 20261104 ZJH P1 评审第 2 条：进调机前有一条没过的产线记录，调机态改限后试跑一帧全过——步骤条「判定」做完、总表按试跑建（与测量那一步同源）
TEST_CASE("S1b judge source: with a failing production record from before setup, widening the limits and passing one trial frame makes the judge step done like the measure step, and the limit sheet is built from the trial") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("judgesource"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS judgesource")));   // 20261104 ZJH 结论行
}

// 20261104 ZJH P3d（设计 §4 P3「判定」）：步骤条「判定」与选中判定工具都开判定页——图在上（自己的图：调机图 + 试跑叠加）、上下限总表在下；
// 判定列随试跑结果变（缺值 → NG → OK，颜色同「最近一次」）；判定工具的「工具页」与「‹ 判定」来回；窗口最小不超 1600 × 900
TEST_CASE("P3d judge page: the judge step and a selected judge tool both open the judge page with the image on top and the limit sheet below; the verdict column follows the trial runs; the tool page and back") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("judgepage"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS judgepage")));   // 20261104 ZJH 结论行
}

// 20261104 ZJH P3d：「按最近 20 件定上下限」——0 件灰掉并说原因、不够 20 件说只有 N 件、算法同按图集、方案里改了且一步撤销、只算最近 20 件；突出工具排前加粗
TEST_CASE("P3d judge recent: set limits from the last 20 line pieces - grey with a reason at zero, says only N when short, same algorithm as the image set, one undo step, only the last 20 count; the focused tool comes first") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("judgerecent"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS judgerecent")));   // 20261104 ZJH 结论行
}

// 20261111 ZJH S4a（节点设置窗口退役第四段）：④ 判定总表按 ±公差 定上下限（缺省 ±2%、绝对 / 百分比、负公差取绝对值、小数位跟该项、计算 / 判定规则项）、一步撤销、没有实测值 / 没权限时灰着说原因、单行按图集
TEST_CASE("S4a judgetol: the judge sheet sets both limits from a +- tolerance on the latest value (default 2 percent, absolute, negative, item decimals, calc and judge rules), one undo step, grey with a reason without a value or permission; a single row can take the image-set limits") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("judgetol"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261111 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261111 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS judgetol")));   // 20261111 ZJH 结论行
}

// 20261111 ZJH S4 评审修复：总表单独核——对话框写个数、期间表刷新（基准变 / 换工位）拒绝、右键菜单按身份键、写入后恢复当前行、提示写钳位后的值、计算规则一次交、写入前现问权限、菜单带边距、右键真触发
TEST_CASE("S4fix judgetol2: the limit sheet tolerance dialog says how many values the median came from, refuses when the sheet refreshed under it (base changed / station changed), the row menu finds its row by identity, the current row is restored, hints show clamped values, calc rules are written once, permission is asked at write time, and right-click really opens the tolerance entry") {
    QString strOut;   // 20261111 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("judgetol2"), &strOut);   // 20261111 ZJH 跑场景
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS judgetol2")));
}

// 20261104 ZJH 调机界面重排 P4（原型对照块 13）：生产出厂去掉左栏、工位画面从左缘铺到右栏、两个工位左右并排、右栏不变、窗口最小不超 1600 × 900；
// 存过的老布局（带左栏）从文件读回来照旧有左栏；「界面」页能把左栏加回来
TEST_CASE("P4 p4prod: the production factory drops the station rail and puts the stations side by side up to the unchanged right column; a saved layout with the rail keeps it; 界面 can put the rail back") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("p4prod"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS p4prod")));   // 20261104 ZJH 结论行
}

// 20261104 ZJH 调机界面重排 P4（原型对照块 14）：新建方案框检测行的相机改成小签 +「＋ 加相机 ▾」，台数 = 小签个数；对位行照旧
TEST_CASE("P4 newsolchips: inspection rows pick cameras as chips from a + add camera drop-down (catalog cameras and an empty slot, typed names too), x removes one down to one, eight at most; alignment rows keep their positions; the built stations bind the picked cameras") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("newsolchips"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS newsolchips")));   // 20261104 ZJH 结论行
}

// 20261107 ZJH S1（用户 11-07「我的产品上有两个 mark 这样都做不了」）：新建方案框 / 加工位框的对位行按「对位方式 + Mark 数 + 相机台数」生成位置表
TEST_CASE("S1 newsolmarks: alignment rows pick an align mode, a Mark count and a camera count; reference / fixture / other with 2 Marks on one camera build the matching table; the add-station dialog hands over the same") {
    QString strOut;   // 20261107 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("newsolmarks"), &strOut);   // 20261107 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261107 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261107 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS newsolmarks")));   // 20261107 ZJH 结论行
}

// 20261109 ZJH G1（用户 11-09 14:06「界面这个和生产主界面显示不一致」）：「界面」设计页的工位画面骨架照生产网格分格——装配工位不占格、同一台相机的位置工位一格，
// 格子标题与生产 StationGrid 逐格相等；行列照 gridShape；组合根没给网格标题时退回工位名
TEST_CASE("G1 designergrid: the designer's station grid skeleton draws the production tiles - one cell for five positions on one camera, the same titles cell by cell, 1 x 2 after adding an inspection station, station names laid out by gridShape without grid titles") {
    QString strOut;   // 20261109 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("designergrid"), &strOut);   // 20261109 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261109 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261109 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS designergrid")));   // 20261109 ZJH 结论行
}

// 20261109 ZJH CPK 统计 P1：右栏页签最后一页「CPK」、那一行与纯函数一致、低于门槛 NG 色；改 USL 当场重算、撤销一步规格回原值；加 / 删统计项进栈；最近 N 件；
// 「设置…」进调机态（20261109 ZJH P3：改成开统计页、不进调机态）
TEST_CASE("CPK1 cpkp1: the CPK side tab shows the configured item with n / Cpk equal to the pure function and NG colour below target, a USL edit recomputes on the spot and one undo restores it") {
    QString strOut;   // 20261109 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("cpkp1"), &strOut);   // 20261109 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261109 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261109 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cpkp1")));   // 20261109 ZJH 结论行
}

// 20261109 ZJH CPK 统计 P3：统计页（筛选 → 读库请求、表与纯函数一致、直方图）、生产态在页上改 USL 当场重算 + 一步撤销 + 判定页底同步、系统页三班、页签「本班」
TEST_CASE("CPK3 cpkp3: the stats page asks the database with the filter's range, recipe and shift, its table and histogram equal the pure functions, a production USL edit recomputes and undoes in one step, shifts and this-shift work") {
    QString strOut;   // 20261109 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("cpkp3"), &strOut);   // 20261109 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261109 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261109 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cpkp3")));   // 20261109 ZJH 结论行
}

// 20261109 ZJH CPK 统计 P4：统计页「导出 CSV…」——缺省文件名、在查 / 在导 / 没有件时置灰、导的是点按钮那一刻的快照、读回两份与表上逐字对得上、截断备注、写不进说原因
TEST_CASE("CPK4 cpkp4: the stats page exports a summary and a detail CSV from its own snapshot; the button is greyed while loading, exporting or without parts; the files match the table") {
    QString strOut;   // 20261109 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("cpkp4"), &strOut);   // 20261109 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261109 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261109 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS cpkp4")));   // 20261109 ZJH 结论行
}

// 20261110 ZJH R1（用户 11-10「界面页改了布局，生产画面没照着变」）：设计页打开落在当前登录角色的运行视图（找不到退第 0 个）、在那里加的面板回生产就在设计矩形映射的位置；
// 页签写给谁看（改运行视图 / 改名 / 撤销重做都跟上）；正在改的不是当前角色的运行视图时状态行明说
TEST_CASE("R1 roleview: the designer opens on the logged-in role's run view, a panel added there shows in production at its mapped rect, tabs name the roles that run each view, the status line says when the edited view is not mine") {
    QString strOut;   // 20261110 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("roleview"), &strOut);   // 20261110 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261110 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261110 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS roleview")));   // 20261110 ZJH 结论行
}

// 20261110 ZJH S1–S3（用户 11-10「界面没有对齐，纯拖动不方便」）：拖体 / 拖手柄 / 从控件库拖进来贴别的控件的边（优先于网格、拖着有参考线、Alt 不贴）；
// 对齐菜单的等宽 / 等高 / 等距；「整理」一键拉齐用户那份真实布局、一步撤销、已经齐了说一声
TEST_CASE("S1-S3 snapui: dragging, resizing and dropping snap to neighbouring edges before the grid with guides and Alt to bypass; the align menu equalises sizes and spacing; tidy aligns the user's layout in one undoable step") {
    QString strOut;   // 20261110 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("snapui"), &strOut);   // 20261110 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261110 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261110 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS snapui")));   // 20261110 ZJH 结论行
}

TEST_CASE("walkfix2 review judgestale: after a single-node run the tools that read the re-run node turn into missing values (judge column 'missing', measured column 'rerun needed', tolerance button grey with the reason, step bar counts missing not failed); the sheet keeps all rows") {
    QString strOut;   // 20261112 ZJH 子进程输出
    const int nRc = runDesignUiChildProcess(QStringLiteral("judgestale"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS judgestale")));
}
