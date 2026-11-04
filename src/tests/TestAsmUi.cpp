// 20261010 ZJH Q1-13 装配界面冒烟用例（正式 doctest；做法照 TestAlignUi：自己这个 exe 带 `--asm-ui-child <场景> <根目录>` 起子进程，
// 子进程里 QApplication + offscreen + 真部件（运行窗口 + 真编辑器 + 阶段板 + 追踪面板），结论打到标准输出、uiChildExit 直接终止本进程
// （20261026 ZJH 原来 std::_Exit：会在 DLL 卸载里偶发永久卡住，见 UiChildSupport.h）；
// 设置写到独立组织名、根目录一律临时目录，不碰用户现场）。
//
// 后端是真的：装配运行时 + 触发中枢 + 工位运行器（节拍帧）跑真主干（真条件插件 + 五个内置工步），位置端口用像素级虚拟平台（AsmScenePort），
// 运动用仿真平台——所以「按全流程」走的是与产线同一条路：中枢 → 运行器 → 主干 → 回复，追踪由运行器的两个钩子记下。
//
// 场景：
//   board    调机态选中装配工位：编辑器的图像格与画布格换成阶段板与追踪面板；四列 / 五个门标题 / 六张卡片；
//            点「对位求解」卡片 → 编辑器选中它、属性面板显示它；按「全流程」→ 忙时动作按钮灰、追踪面板出一条、时间轴条数与追踪一致、
//            卡片状态与逐行细节、最近结果 OK
//   switch   调机态在装配工位与普通工位之间来回切：阶段板 / 画布按工位换，切回来照样在
//   lock     装配工位的主干锁定：流程清单删 / 改名 / 移动 / 停用都不改方案，编辑器顶栏说明原因
//   table    拍照位置表（Q1-14）：四行、随动能选（20261014 ZJH Q10b 翻锚点，原「不可选并提示 Q10」）；换相机 → 停手应用（经 fnApplyTable：方案里的表、主干、审计跟上）；
//   tablemount / wizardmount  20261014 ZJH Q10b-T6：装配页位置表与向导第 1 步的「安装」列（按相机联动、加一行跟相机、滚轮守卫、联动提示、窗口不撑宽）；
//            改成不合法（点 1 两个对象）→ 不应用、说原因；改回与方案一致 → 不重复应用；加到 16 行「加一行」灰、删到 1 行「删这一行」灰
//   inspector（20261011 ZJH Q2a-T8）右栏多一页「检查器」；拍目标 → 拍对象 → 计算之后点「补偿」卡片：检查器跟上、上次输入 / 输出有行；
//            重放差异为空；改补偿组（组 1 有补偿量）后重放差异点名补偿量、参数表标出改过的键；装配告警显示在动作条下（Q1 M2）；
//            真鼠标点卡片：节点激活排到鼠标事件处理完之后（Q1 M8，卡片可能在激活里被重建）
//   slot     （20261011 ZJH Q2a-T11）阶段板卡槽区：阶段 1 / 4 有「＋」、别的列没有；挂二维码（缺省位置对象1、缺省影响回复）→ 方案里位置工位多了节点、
//            卡片写位置与挂法、提示写明输入图与跟随、审计一条；挂斑点（缺省只记录）→ 记录工位；改挂法 → 进位置工位、记录工位删掉；
//            位置工位来一条记录（二维码判 NG）→ 卡片写 NG 与原因；中枢忙时摘不掉、说原因；摘要再点一次确认（3 秒不点作废）
//   tablem10 （20261011 ZJH Q2a-T11，Q1 M10）拍照位置表：中枢忙被拒后改动留着、动作结束后自己生效（停手计时重启）；删行要再点一次确认（按钮变色 3 秒）
//   tplpage  （20261011 ZJH Q2c-T9）调机态第二页「模板制作」：顶栏两段取代「模板设置」；整块占满、工作台部件藏起；清单按工位分组；
//            选条目有图有评估；换「当前帧」图的来历跟着变；拖框进草稿「已改未训练」；训练（假评估器必过）→ v1 原有 + v2 线上、一颗撤回键；
//            回「工作台」两栏回原位、预览条没离开工作区；生产 ⇄ 调机子页保持；窗口最小尺寸不超过 1600×900
//   tplentry （20261011 ZJH Q2c-T10）训练统一入口：属性面板「训练 / 编辑掩模 / 编辑负区域」→ 模板制作页那一条、按下模型框 / 掩模 / 负区域；
//            多模板节点选平键那份；工作台框选条不再列「模型区域」、「搜索区域」照旧；没训练的卡片双击（工具流程）→ 模板页；训练过的不转；
//            差分比对没训练双击也转过来
//   protect  （20261011 ZJH Q2c-T11）方案保护：顶栏「（已保护）」；受保护方案点「调机」问口令——错了留在生产态、对了进调机态，本会话不再问；
//            换人退回生产态、要重输；已停在调机态（启动恢复）而方案锁着 → 接上闸时退回生产态；生产态开模板设置要口令；审计里没有口令原文
#include <doctest/doctest.h>
#include "IconNames.h"   // 20261028 ZJH P3-b2 评审：配方行图标名

#include "AsmBoardRows.h"        // asmTimelineBars：时间轴条数的对照
#include "AsmDashboard.h"        // 20261011 ZJH Q3-T5 被测：装配看板
#include "AsmInspector.h"        // 20261011 ZJH Q2a-T8 被测：检查器
#include "AsmRefPanel.h"         // 20261102 ZJH 第 2 刀 P1：基准面板（场景 inspref）
#include "AsmReplay.h"           // 20261011 ZJH Q2a-T8 台架的重放钩子
#include "AsmSlots.h"            // 20261011 ZJH Q2a-T11 台架的改卡槽钩子
#include "DisplayPack.h"         // 20261011 ZJH Q2a-T11 灌给运行画面的假记录（卡槽卡片的结论）
#include "RecordView.h"          // 20261011 ZJH Q2a-T11 同上
#include "AsmPositionTable.h"    // 被测：拍照位置表（Q1-14）
#include "Logger.h"              // 子进程里收审计行
#include "AsmRuntime.h"          // 运行时
#include "AsmSimStage.h"         // 仿真平台
#include "AsmStageBoard.h"       // 被测：阶段板
#include "AsmMachinePanel.h"     // 20261012 ZJH Q8-T5 被测：阶段板的机台页
#include "AsmMachineView.h"      // 20261012 ZJH Q8-T5 被测：机台示意视图
#include "AsmMachineWiring.h"    // 20261012 ZJH Q8-T5 台架的机台钩子（与组合根同一组函数）
#include <QMouseEvent>           // 20261012 ZJH Q8-T5 拖动平移、双击回适配
#include <QWheelEvent>           // 20261012 ZJH Q8-T5 滚轮缩放
#include "AsmTestSupport.h"      // AsmVirtualScene / AsmScenePort：像素级虚拟平台
#include "AsmToolRegistry.h"     // 注册五个内置工具
#include "AsmTracePanel.h"       // 被测：工步追踪面板
#include "AsmTriggerHub.h"       // 触发中枢
#include "AsmTrunk.h"            // 主干
#include "AsmCreate.h"           // 20261011 ZJH Q2e-T6 台架的向导钩子（新建 / 删除 / 改设置，与组合根同一套方案层函数）
#include "AsmWizardPage.h"       // 20261011 ZJH Q2e-T6 被测：调机态第三页「新建装配工位」
#include "DeviceWindow.h"        // 20261014 ZJH Q10c-T4 被测：设备窗口「采集序列」页
#include "ThemedWidgets.h"       // 20261028 ZJH P3-h 被测：页签上的 ⓘ（InfoTip）
#include <QTabBar>               // 20261028 ZJH P3-h：读页签右侧按钮位
#include "SetupGateDialog.h"     // 20261027 ZJH P2-h5 被测：进调机的闸门框
#include "DeviceMotionHooks.h"   // 20261014 ZJH Q11b-T5 设备窗口运动页的真钩子
#include "CommPage.h"            // 20261020 ZJH Q15b-P3 被测：设备窗口「通讯」页
#include "CommPluginHost.h"      // 20261020 ZJH Q15b-P3 真宿主（假通讯插件）
#include "DeviceCommHooks.h"     // 20261020 ZJH Q15b-P3 通讯页的真钩子
#include "MotionDevice.h"        // 20261014 ZJH Q11b-T5 外部走一笔（回读跟上）
#include "MotionPluginHost.h"    // 20261014 ZJH Q11b-T5 假运动插件
#include "SimCamera.h"           // 20261014 ZJH Q11b-T5 SimCameraConfig（装配器 build）
#include "SolutionAssembler.h"   // 20261014 ZJH Q11b-T5 真装配器开运动设备
#include <QFile>                  // 20261014 ZJH Q10c-T4 写 .seq 文件
#include <QTabWidget>             // 20261014 ZJH Q10c-T4 设备窗口的分页
#include <QTableWidget>           // 20261014 ZJH Q10c-T4 采集序列列表
#include "AssemblyAssembler.h"   // 20261011 ZJH Q2e-T7 台架的向导钩子走组合根那一跳（createAssembly / removeAssembly / applyAssemblyDef）
#include "AppMode.h"             // 调机态
#include "AppSettings.h"         // 设置作用域（子进程写临时目录）
#include "EditorToolBar.h"       // 编辑器顶栏（锁定的说明）
#include "FlowCanvas.h"          // 20261011 ZJH Q2a 评审：往锁定节点连线被拒
#include "FlowEditController.h"  // 真编辑器
#include "FlowListView.h"        // 流程清单（锁定场景发它的请求信号）
#include "FrameClock.h"          // 节拍器
#include "Paths.h"               // 子进程根目录
#include "PermGuard.h"           // 工程师登录
#include "PluginHost.h"          // 条件插件
#include "PropertyPanel.h"       // 属性面板（点卡片后显示的节点）
#include "RailBar.h"             // 左栏（切工位）
#include "RunWindow.h"           // 被测：运行画面
#include "SetupStationList.h"   // 20261024 ZJH P2-a3：调机态左栏工位列表（布局用例核它的格子）
#include "SideTabsPanel.h"      // 20261102 ZJH 第 1 刀 A9：装配出厂的右栏页签（场景 aface）
#include "StationGrid.h"         // 20261011 ZJH Q3-T6：格子上的「改模板」
#include "ImageViewPort.h"       // 20261026 ZJH P2-e2：格子此刻画的帧（场景 gridcams）
#include "StationPopOut.h"       // 20261026 ZJH P2-e2 评审 I3：副格弹窗（场景 gridcams）
#include "StationTile.h"         // 20261026 ZJH 同上：弹窗里那一格的视图
#include "SetupNavigator.h"      // 20261011 ZJH Q2b-T6：五步紧凑条
#include "ToolFlowView.h"        // 20261011 ZJH Q2b-T6：截图前选中一个工具
#include "VerdictBlock.h"        // 20261011 ZJH Q2b-T6：判定块的位置
#include "ImageSetPanel.h"       // 20261021 ZJH Q17-P3：图集挪进工具流程页签
#include "LimitSheetPanel.h"     // 20261021 ZJH Q17-P3：上下限挪进工具流程页签
#include "ToolWorkspace.h"       // 20261021 ZJH Q17-P3：说明栏的页
#include "SetupSideColumn.h"     // 20261103 ZJH S1a 被测：调机态整页右栏（上块参数、下块最近一次 + 说明栏）
#include "SideParamPanel.h"      // 20261104 ZJH P2a 被测：右栏上块的参数面板（说明、未标定、图像源页、判定 / 专家 / 显示三组）
#include "ToolCatalog.h"         // 20261104 ZJH P2a：工具说明（目录里那句人话）
#include "SourceCameraPanel.h"   // 20261103 ZJH S1a：右栏上块里的相机区（20261104 ZJH P3a：图像源工具页图上方的卡片）
#include "StationEdit.h"          // 20261104 ZJH P3a：场景 srccards 的触发 / 等帧超时钩子直接用组合根那一跳
#include <QSlider>                // 20261104 ZJH P3a：卡片上的曝光滑条
#include "ExposePage.h"          // 20261103 ZJH S1b：配方参数和结果页（进「输出」步骤页）
#include "StepBar.h"             // 20261103 ZJH S1b 被测：检测工位调机态的步骤条
#include "StepPages.h"           // 20261103 ZJH S1b 被测：判定 / 输出 / 运行三个步骤页
#include "ToolBox.h"             // 20261103 ZJH S1b：工具库标题条「添加工具…」、展开那一类
#include "NewSolution.h"         // 20261103 ZJH S1b：NewStationRow（加工位钩子的参数）
#include <QAction>               // 20261103 ZJH S1b：工位列表「加工位 ▾」菜单里的项
#include "HalconView.h"           // 20261011 ZJH Q2c-T9：模板制作页图上拖框（发它的 roiDrawn，与鼠标拖出新框同一条路）
#include "PrecisionCheckPage.h"   // 20261012 ZJH Q6-T7 被测：调机态第四页「精度体检」
#include "Audit.h"                // 20261012 ZJH Q6-T7：假审计钩子写真审计（auditCount 读）
#include <HalconCpp.h>            // 20261012 ZJH Q6-T7：假取帧钩子的合成图
#include "PreviewStrip.h"         // 20261011 ZJH Q2c-T9：模板制作页自己的预览条
#include "CaliperWaveChart.h"     // 20261104 ZJH P3c：卡尺波形图（场景 wavesplit）
#include "TemplateEval.h"         // 20261011 ZJH Q2c-T9：评估器接口（台架换假的）
#include "TemplatePage.h"         // 20261011 ZJH Q2c-T9 被测：调机态第二页「模板制作」
#include "TemplateEffectBar.h"    // 20261026 ZJH P2-t2：图下沿效果条
#include "TemplatePageController.h"   // 20261011 ZJH Q2c-T9：模板制作页控制器
#include "TemplateStatus.h"         // 20261011 ZJH Q3-T5：模板状态行（台架的来源）
#include "TemplateStatusPanel.h"    // 20261011 ZJH Q3-T5 被测：模板状态面板
#include "TemplateStatusService.h"  // 20261015 ZJH Q12c-T3 被测：模板状态服务（看板模板段场景造慢盘、等它读完）
#include "TemplateEntries.h"        // 20261015 ZJH Q12c-T3 看板模板段场景：装配工位那一组有几条
#include "TemplateVersions.h"       // 20261015 ZJH Q12c-T3 看板模板段场景：写一条最近回测
#include "RecipeDoc.h"              // 20261015 ZJH Q12c-T3 vision::assetPrefixOf（版本库目录）
#include "LayoutSet.h"              // 20261011 ZJH Q3-T5：两套画面（出厂布局按方案换）
#include "UiDoc.h"                  // 20261019 ZJH Q14a：画面文档（出厂随方案换改看它）
#include "UiCatalog.h"              // 20261019 ZJH Q14b：缺省属性（场景 precision 里的绑定巡检按钮）
#include "TopBar.h"               // 20261011 ZJH Q2c-T9：顶栏两段「工作台 | 模板制作」
#include "LineRuntime.h"          // 20261015 ZJH Q13a-T5：产线运行时（场景 linectl）
#include "LineResults.h"          // 20261015 ZJH Q13d-T7：结果汇集器（场景 linectl 的单次运行）
#include "RecipeManager.h"        // 20261015 ZJH Q13b：场景 recipes（远程换型后下拉跟着变）
#include <QAbstractButton>        // 20261015 ZJH Q13a-T5：点模态框上的按钮
#include <QMenu>                  // 20261015 ZJH Q13a 评审：看产线菜单里各项可不可点
#include "TemplateList.h"         // 20261011 ZJH Q2c-T10：多模板节点的清单
#include "ProtectionDialogs.h"    // 20261011 ZJH Q2c-T11：方案保护的界面闸
#include "StatusFooter.h"         // 20261011 ZJH Q2c 评审 F18：底栏提示
#include <QDoubleSpinBox>          // 20261011 ZJH Q2c 评审 F2：右栏数值框
#include <QInputDialog>            // 20261025 ZJH P2-b3a：加相机时「绑到哪个工位」
#include <QSpinBox>                // 20261025 ZJH P2-b3a：相机参数表的整数编辑器
#include <QTest>                   // 20261025 ZJH P2-b3a 评审 13：设备窗口里按 Ctrl+Z / Ctrl+Y
#include "UndoSession.h"           // 20261025 ZJH P2-b3a：设备窗口改的进撤销栈
#include "NodeSetupWindow.h"       // 20261025 ZJH P2-b4c 场景 nsundo：老节点设置窗口开窗到关窗一步
#include <QLineEdit>               // 20261012 ZJH Q6 评审 B-M7：第 9 步备注框
#include <QThread>                 // 20261012 ZJH Q6 评审 B-I3：慢钩子
#include <QKeyEvent>
#include "Solution.h"            // 内存方案
#include "LineVerdict.h"         // 20261026 ZJH P2-e1：整线判定的结论（场景 lineverdict）
#include "LineVerdictText.h"     // 20261026 ZJH P2-e1：整线条那一句
#include "LinkStatusStrip.h"     // 20261026 ZJH P2-e1：主从横栏露着时整线条不露
#include "PreviewBridge.h"       // 20261029 ZJH 审核 S8：预览帧桥（场景 previewswitch）
#include "LimitEditDialog.h"     // 20261029 ZJH 审核 S9：改限小窗（场景 limitstation）
#include "CheckItem.h"           // 20261029 ZJH 审核 S9：检查项（改限的入参）
#include "SpcPanel.h"            // 20261029 ZJH 审核 P3b2 被测：SPC 面板的各穴对比表（场景 spccompare）
#include "SpcStore.h"            // 20261029 ZJH 审核 P3b2：SPC 序列存储（灌点）
#include "StationRunner.h"       // 工位运行器
#include "Theme.h"               // 主题设置作用域
#include "ToolRegistry.h"        // 注册表

#include <HalconCpp.h>   // 20261011 ZJH Q2c-T9：参考图与当前帧
#include <QApplication>
#include <QComboBox>     // 20261011 ZJH Q2c-T9：图像来源下拉
#include <QListWidget>   // 20261015 ZJH Q13b：配方管理的配方列表
#include <QInputDialog>  // 20261027 ZJH P2-h1：另存为 / 改名的名字框
#include <QMessageBox>   // 20261027 ZJH P2-h1：删除的确认框
#include "RecipeManagerPage.h"   // 20261027 ZJH P2-h1：配方管理页
#include "RecipeDiffPanel.h"     // 20261027 ZJH P2-h1：页右栏的对比表
#include "WindowDepthProbe.h"    // 20261027 ZJH P2-h1：窗口层级量尺
#include "SystemSettingsPage.h"   // 20261027 ZJH P2-h2 被测：系统设置页
#include "StorageSettingsPanel.h"  // 20261027 ZJH P2-h2：存储一节
#include "UserManagerPanel.h"     // 20261027 ZJH P2-h2：用户一节
#include "UserStore.h"            // 20261027 ZJH P2-h2：用户一节的用户表
#include "LoginDialog.h"          // 20261029 ZJH 审核 A8-7 被测：登录框失败记审计、连错递增延时
#include <QDialogButtonBox>       // 20261029 ZJH 审核 A8-4 / A8-7：点小框里的「确定」（与人点同一条路）
#include <QCheckBox>              // 20261027 ZJH P2-h2：常规一节的勾选
#include <QDialog>                // 20261027 ZJH P2-h2：加用户的小框
#include <QSpinBox>               // 20261027 ZJH P2-h2：保留天数
#include <QShortcut>              // 20261027 ZJH P2-h2 评审 4：撤销快捷键开没开
#include <QWheelEvent>            // 20261027 ZJH P2-h2 评审 2：滚轮扫过下拉
#include <QDir>          // 20261011 ZJH Q2c-T9：建资产目录
#include <QFileInfo>
#include <QTreeWidget>   // 20261011 ZJH Q2c-T9：模板清单
#include <QGridLayout>   // 20261011 ZJH Q2b-T6：查部件在网格里的位置
#include <QJsonObject>
#include <QJsonArray>      // 20261104 ZJH P3 评审第 3 条：场景 srclock 锁定参数（lockedParams）
#include <QMutex>
#include <QPushButton>
#include <QCheckBox>      // 20261012 ZJH Q8 评审 B-I4：机台页的勾选（点真控件）
#include <QToolButton>    // 20261012 ZJH Q8 评审 B-I4：阶段板「工步 | 机台」切页按钮
#include <QSettings>
#include <QScreen>        // 20261029 ZJH P3 终审修 F1：所在屏的可用区（窗口兜底）
#include <QShortcut>   // 20261021 ZJH Q16b-P3：模板页取样的 Esc
#include <QSignalSpy>
#include <QStandardItemModel>   // 20261026 ZJH P2-f2c：标定方式下拉的灰项
#include <QPointer>   // 20261011 ZJH Q2e 评审修正：核表格部件没被重摆删掉
#include <QTimer>   // 20261011 ZJH Q2e 评审修正：假产线 50 ms 后回完成
#include <QVariantAnimation>   // 20261026 ZJH 收尾自测场景 exitrace：让主线程带着 QAnimationTimer 进收尾
#include <QMouseEvent>   // 20261011 ZJH Q2a-T8 真鼠标点卡片
#include <QContextMenuEvent>   // 20261104 ZJH S2：流程清单上右键
#include <QDragEnterEvent>     // 20261104 ZJH S2：从工具库拖到流程清单上
#include <QDropEvent>          // 20261104 ZJH S2：同上，松手
#include <QMimeData>           // 20261104 ZJH S2：拖拽负载
#include <QScrollArea>   // 20261104 ZJH S2：工具流程区的画布（滚动区）露没露
#include <QSlider>       // 20261104 ZJH S2：缩放滑块只在画布看法下露
#include <QTabWidget>    // 20261011 ZJH Q2a-T8 右栏页签
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QProcess>
#include <QProcessEnvironment>
#include <QTemporaryDir>
#include <cmath>       // 20261012 ZJH Q8 评审 B：std::fabs / std::hypot / std::round
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

#ifdef _WIN32
#include <crtdbg.h>    // 20261010 ZJH Debug CRT 的报告方式（断言不弹框）
#include <windows.h>   // 20261010 ZJH SetErrorMode：崩溃不弹 WER 对话框
#endif
#include "UiChildSupport.h"   // 20261026 ZJH 子进程收尾（直接终止本进程）与父进程两段等待

using namespace quartz::ui;
namespace qv = quartz::vision;
namespace qa = quartz::assembly;

namespace {

int g_nFails = 0;   // 20261010 ZJH 子进程里失败的检查数

// 20261010 ZJH 子进程里的检查：打一行、记失败
void expect(bool bOk, const char* szWhat) {
    std::printf("%s %s\n", bOk ? "ok  " : "FAIL", szWhat);
    std::fflush(stdout);
    if (!bOk) ++g_nFails;
}

// 20261011 ZJH Q2b-T6：带一句实测值的断言（不过时把值一起打出来）
void expect(bool bOk, const char* szWhat, const QString& strDetail) {
    std::printf("%s %s %s\n", bOk ? "ok  " : "FAIL", szWhat, bOk ? "" : qPrintable(strDetail));
    std::fflush(stdout);
    if (!bOk) ++g_nFails;
}

// 20261010 ZJH 推事件循环（含 deleteLater）
void pump(int nMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

// 20261010 ZJH 推事件循环直到条件成立或超时；返回条件最后的值
bool pumpUntil(const std::function<bool()>& fn, int nTimeoutMs) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < nTimeoutMs) {
        if (fn()) return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return fn();
}

const QString kAsm = QStringLiteral("装配1");      // 20261010 ZJH 装配工位名
const QString kPlain = QStringLiteral("检测1");    // 20261010 ZJH 普通工位名（切换场景）

// 20261010 ZJH Q1-14：子进程里收审计行（日志单例接一个内存收集器；子进程 _Exit 退出，不复位）——同 TestBvTemplateUi 的 ChildAuditSink
struct AsmChildAuditSink : quartz::foundation::ILogSink {
    void write(const quartz::foundation::LogEntry&, const QString& strLine) override { QMutexLocker l(&mutex); lines.append(strLine); }
    QStringList snapshot() const { QMutexLocker l(&mutex); return lines; }   // 20261010 ZJH 拷一份
    mutable QMutex mutex;   // 20261010 ZJH 护 lines
    QStringList lines;      // 20261010 ZJH 收到的行
};
std::shared_ptr<AsmChildAuditSink> g_pAudit;   // 20261010 ZJH 收集器（子进程入口接上）

// 20261010 ZJH 审计行里含 strKey 的条数
int auditCount(const QString& strKey) {
    quartz::foundation::Logger::instance().flush();   // 20261010 ZJH 等写线程排空
    int n = 0;
    if (!g_pAudit) return 0;
    for (const QString& s : g_pAudit->snapshot()) {
        if (s.contains(QStringLiteral("audit")) && s.contains(strKey)) ++n;
    }
    return n;
}

// 20261010 ZJH 台架：真后端 + 真界面
struct AsmUiRig {
    QTemporaryDir tmp;                                                   // 20261010 ZJH 引擎变量与标定的临时根
    AssemblyHooks asmHooks;                                              // 20261012 ZJH Q7 评审 B-T6：接给运行画面的那份钩子（用例换掉一个再交回检查器）
    quartz::test::AsmVirtualScene scene;                                 // 20261010 ZJH 世界
    std::shared_ptr<qa::AsmSimStage> pStage;                             // 20261010 ZJH 仿真平台
    std::unique_ptr<quartz::test::AsmScenePort> pPort;                   // 20261010 ZJH 场景位置端口
    std::shared_ptr<qa::AsmRuntimeDirectory> pDir = std::make_shared<qa::AsmRuntimeDirectory>();
    qv::ToolRegistry registry;                                           // 20261010 ZJH 注册表
    qv::PluginHost host;                                                 // 20261010 ZJH 条件插件（常驻）
    qa::AssemblyDef def;                                                 // 20261010 ZJH 装配定义（两点、四个位置）
    std::shared_ptr<qa::AsmRuntime> pRt;                                 // 20261010 ZJH 运行时
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("asm-ui"));   // 20261010 ZJH 内存方案
    std::unique_ptr<qv::StationRunner> pRunner;                          // 20261010 ZJH 装配工位的运行器
    std::unique_ptr<qv::FrameClock> pClock;                              // 20261010 ZJH 节拍器
    std::unique_ptr<qa::AsmRunnerPort> pRunPort;                         // 20261010 ZJH 中枢 → 运行器
    std::unique_ptr<qa::AsmTriggerHub> pHub;                             // 20261010 ZJH 触发中枢
    std::unique_ptr<FlowEditController> pEditor;                         // 20261010 ZJH 真编辑器
    std::unique_ptr<RunWindow> pWin;                                     // 20261010 ZJH 运行画面
    int nApplied = 0;                                                    // 20261010 ZJH Q1-14：改表钩子真改成的次数
    QStringList lstWarnShown;                                            // 20261011 ZJH Q2a-T8：fnStatus 交给阶段板的装配告警
    int nAppliedSlots = 0;                                               // 20261011 ZJH Q2a-T11：改卡槽钩子真改成的次数
    bool bForceBusy = false;                                             // 20261011 ZJH Q2a-T11：装作中枢忙（改表 / 改卡槽被拒、状态报忙）
    int nMachineCalls = 0;                                               // 20261012 ZJH Q8 评审 B-I4：fnMachine 被调的次数（核机台页轮询节流）
    // 20261102 ZJH 第 2 刀 P2（U1）：装作界面停在换配方之前那份——状态报这个 owner（运行时自己那份不变），改动带回去被运行时拒
    bool bOwnerOverride = false;
    QString strOwnerShown;
    bool bOk = false;                                                    // 20261010 ZJH 台架搭成了

    // 20261011 ZJH Q2a-T11 bPositionStations：方案里按位置表建好四个位置工位（挂卡槽要它们）
    // 20261013 ZJH Q9c-T6 bPick：开拾取段，加一个料位置「料1」（相机3 当料盘相机，场景点 3 = 世界里固定的料 Mark）
    explicit AsmUiRig(bool bPositionStations = false, bool bPick = false) {
        // 20261010 ZJH 两点场景、仿真平台、场景端口
        scene.setupPoints(2, 0.3, -0.2, 0.8);
        def.lstProducts = {QStringLiteral("品种1"), QStringLiteral("品种2")};   // 20261010 ZJH 评审 I2：两个品种（改表不把品种写回去）
        pStage = std::make_shared<qa::AsmSimStage>(qa::AsmSimDef());
        pPort = std::make_unique<quartz::test::AsmScenePort>(&scene, pStage);
        for (int p = 1; p <= 2; ++p) {
            for (bool bTarget : {true, false}) {
                qa::AsmPosition pos;
                pos.strName = (bTarget ? QStringLiteral("目标%1") : QStringLiteral("对象%1")).arg(p);
                pos.strCamera = QStringLiteral("相机%1").arg(p);
                pos.eRole = bTarget ? qa::AsmRole::Target : qa::AsmRole::Object;
                pos.nPoint = p;
                pos.strStation = kAsm + QStringLiteral("·") + pos.strName;
                def.vecPositions.push_back(pos);
                pPort->bind(pos.strStation, p, p, bTarget);
            }
        }
        if (bPick) {
            scene.vecTarget.push_back(quartz::align::Vec2{0.6, 40.4});   // 20261013 ZJH 料 Mark：世界里固定、转 2°
            scene.vecTargetDeg.push_back(2.0);
            scene.vecObject0.push_back(quartz::align::Vec2{});            // 20261013 ZJH 场景各表等长（点 3 没有对象）
            scene.vecObjectDeg0.push_back(0.0);
            quartz::test::AsmSimCamera cam;                               // 20261013 ZJH 相机3 对着料
            cam.vCenterWorld = quartz::align::Vec2{0.0, 40.0};
            cam.dScale = 0.01;
            cam.dRotDeg = 0.9;
            scene.vecCam.push_back(cam);
            qa::AsmPosition pos;
            pos.strName = QStringLiteral("料1");
            pos.strCamera = QStringLiteral("相机3");
            pos.eRole = qa::AsmRole::Part;
            pos.nPoint = 1;                                               // 20261013 ZJH Mark 序号
            pos.strStation = kAsm + QStringLiteral("·") + pos.strName;
            def.vecPositions.push_back(pos);
            def.sections.bPick = true;
            pPort->bind(pos.strStation, 3, 3, true);                      // 20261013 ZJH 相机 3 拍点 3 的「目标」（世界里固定）
        }
        // 20261010 ZJH 运行时：真标定、位置端口、仿真运动
        // 20261012 ZJH Q8-T5 数据目录与组合根同口径（<配方根>/assembly/<工位>）：机台钩子读盘、导入 DXF 都按它
        // 20261102 ZJH 第 2 刀 P2：引擎变量照组合根放在资产前缀 assets 下、owner = assets（老整份方案的口径；owner 不再为空）
        pRt = std::make_shared<qa::AsmRuntime>(kAsm, def, quartz::app::assemblyDataDir(tmp.path(), kAsm),
                                               qa::asmRecipeVarsFile(tmp.path(), QStringLiteral("assets"), kAsm), QStringLiteral("assets"));
        QStringList lstWarn;
        pRt->open(&lstWarn);
        for (const qa::AsmPosition& pos : def.vecPositions) {
            if (pos.eRole == qa::AsmRole::Part) continue;   // 20261013 ZJH Q9c-T6 料：下面按相机 3 标（点号是 Mark 序号，不是相机号）
            pRt->calib().setCalibFor(pos.strCamera, pos.eRole, scene.trueCalib(pos.nPoint, quartz::align::Axis3{}));
        }
        // 20261013 ZJH Q9c-T6 只拍料的相机读目标那份（asmCalibRoleOf）
        if (bPick) pRt->calib().setCalibFor(QStringLiteral("相机3"), qa::AsmRole::Target, scene.trueCalib(3, quartz::align::Axis3{}));
        pRt->setPositionPort(pPort.get());
        pRt->setMotion(pStage);
        pDir->add(pRt);
        // 20261010 ZJH 注册表：条件插件 + 五个内置工具
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        QString strErr;
        if (!qa::registerAssemblyTools(registry, pDir, &strErr)) { std::printf("FAIL register: %s\n", qPrintable(strErr)); return; }
        // 20261010 ZJH 方案：三台相机（拍照位置表的相机候选；改表要求相机在方案里）、一个普通工位 + 装配工位。
        // 评审 I3：普通工位排在前面（现场多半是检测工位在前）——改表重铺之后要停在装配工位上，不能跳回第一个
        for (int k = 1; k <= 3; ++k) sol.cameras.insert(QStringLiteral("相机%1").arg(k), QJsonObject());
        qv::StationDef plain;
        plain.strName = kPlain;
        plain.strExecutor = QStringLiteral("local");
        plain.trigger = qv::TriggerMode::Software;
        sol.stations.push_back(plain);
        qv::StationDef st;
        st.strName = kAsm;
        st.strExecutor = QStringLiteral("local");
        st.trigger = qv::TriggerMode::Software;
        st.flow = qa::generateTrunk(def, nullptr);
        qa::storeAssemblyDef(&st, def);
        sol.stations.push_back(st);
        // 20261010 ZJH 装配工位的运行器 + 节拍器 + 中枢（与组合根同一种接法）
        pRunner = std::make_unique<qv::StationRunner>(st, registry);
        pClock = std::make_unique<qv::FrameClock>(kAsm, 10.0, quartz::abi::TriggerSource::Software);
        pClock->setAssemblyTick(true);
        qv::StationRunner* pR = pRunner.get();
        if (!pClock->start([pR](const quartz::abi::FramePtr& p) { pR->queue().push(p); }, false, &strErr)) { std::printf("FAIL clock: %s\n", qPrintable(strErr)); return; }
        qv::FrameClock* pC = pClock.get();
        pRunner->setTriggerFn([pC] { return pC->tick(); });
        auto pRtCopy = pRt;
        pRunner->setNodeStartFn([pRtCopy](quint64 s, const QString& n) { pRtCopy->noteNodeStart(s, n); });
        pRunner->setRunDoneFn([pRtCopy](const qv::RunRecord& r) { pRtCopy->finishRun(r); });
        if (!pRunner->start(&strErr)) { std::printf("FAIL runner: %s\n", qPrintable(strErr)); return; }
        pRunPort = std::make_unique<qa::AsmRunnerPort>(pRunner.get());
        pHub = std::make_unique<qa::AsmTriggerHub>(pRt, pRunPort.get());
        // 20261011 ZJH Q2a-T11 按位置表建位置工位（与组合根改表同一个函数；台架不跑它们）
        if (bPositionStations) {
            qa::AsmTableChange chgPos;
            if (!qa::applyPositionTable(&sol, kAsm, def, &chgPos, &strErr)) { std::printf("FAIL positions: %s\n", qPrintable(strErr)); return; }
        }
        // 20261010 ZJH 界面：运行画面接管编辑器、接装配钩子
        pWin = std::make_unique<RunWindow>(sol, registry, QVector<qv::PluginRecord>());
        pEditor = std::make_unique<FlowEditController>(sol, registry, QString());
        pWin->setFlowEditor(pEditor.get());
        AssemblyHooks hooks;
        qa::AsmTriggerHub* pH = pHub.get();
        hooks.fnFire = [pH](const QString& strSt, qa::AsmAction eA, QString* pErr) {
            if (strSt != kAsm) { if (pErr) *pErr = QStringLiteral("no hub"); return false; }
            quint64 nReq = 0;
            qa::AsmErr eErr = qa::AsmErr::None;
            return pH->fire(qa::AsmRequest{eA, qa::AsmSource::Manual, -1, 0}, &nReq, &eErr, pErr);
        };
        hooks.fnStatus = [this, pH, pRtCopy](const QString& strSt) {
            AsmStatusView v;
            if (strSt != kAsm) return v;
            v.lstWarnings = lstWarnShown;           // 20261011 ZJH Q2a-T8：装配告警（Q1 M2）
            v.lstLive = pRtCopy->liveNodes();       // 20261011 ZJH Q2a-T8：本轮已开跑的节点（Q1 M5）
            v.bHasRuntime = true;
            v.bLineRunning = true;   // 20261010 ZJH 台架的运行器起着
            v.bBusy = pH->busy() || bForceBusy;   // 20261011 ZJH Q2a-T11 可装作忙
            v.strBorrower = pH->borrower();      // 20261012 ZJH Q6 评审 B-I3：借走中枢的是谁（同组合根）
            v.strVarsOwner = bOwnerOverride ? strOwnerShown : pRtCopy->vars().owner();   // 20261102 ZJH 第 2 刀：这份引擎变量是谁的（可装作旧那份）
            v.last = pH->last();
            v.nTraceRev = pRtCopy->trace().revision();
            v.vars = pRtCopy->vars().snapshot();
            v.vecResiduals = pH->residualHistory();   // 20261011 ZJH Q3-T1 残差环（与组合根同一种取法）
            return v;
        };
        hooks.fnTrace = [pRtCopy](const QString& strSt) {
            return strSt == kAsm ? pRtCopy->trace().snapshot() : QVector<qa::AsmTraceEntry>();
        };
        // 20261011 ZJH Q2a-T8 检查器的四个钩子（与组合根同一种取法：胶囊、重放、参数镜像、审计行）
        hooks.fnCapsule = [pRtCopy](const QString& strSt, const QString& strNode, qa::AsmCapsule* pOut) {
            return strSt == kAsm && pRtCopy->capsule(strNode, pOut);
        };
        hooks.fnReplay = [pRtCopy](const QString& strSt, const QString& strNode) {
            if (strSt != kAsm) {
                qa::AsmReplayResult r;
                r.strWhy = QStringLiteral("no runtime");
                return r;
            }
            return qa::asmReplay(*pRtCopy, strNode);
        };
        hooks.fnNodeParams = [pRtCopy](const QString& strSt, const QString& strNode) {
            return strSt == kAsm ? pRtCopy->nodeParams(strNode) : quartz::abi::ParamSet();
        };
        // 20261011 ZJH Q2a 评审 I3：改补偿量（与组合根同一个运行时函数：改引擎变量、落盘、记审计）
        // 20261029 ZJH 审核 A3-2：多带界面上看到的品种（运行时核）
        hooks.fnSetOffset = [pRtCopy](const QString& strSt, const QString& strProduct, int nRow, int nAxis, double dValue, QString* pErr) {
            if (strSt != kAsm) { if (pErr) *pErr = QStringLiteral("no runtime"); return false; }
            return pRtCopy->setOffset(strProduct, nRow, nAxis, dValue, pErr);
        };
        // 20261012 ZJH Q7-T5：清零 EWMA 偏置（与组合根同一个运行时函数：归零、落盘、记审计）
        hooks.fnClearBias = [pRtCopy](const QString& strSt, const QString& strProduct, QString* pErr) {
            if (strSt != kAsm) { if (pErr) *pErr = QStringLiteral("no runtime"); return false; }
            return pRtCopy->clearBias(strProduct, pErr);
        };
        // 20261013 ZJH Q9c-T6 记抓取位（与组合根同一个中枢函数：借 → 读 → 写、落盘、审计 → 还）、清示教槽（同一个运行时函数：认品种、清、落盘、审计）
        hooks.fnRecordGrip = [pH](const QString& strSt, quartz::align::Axis3* pOut, QString* pErr) {
            if (strSt != kAsm) { if (pErr) *pErr = QStringLiteral("no hub"); return false; }
            return pH->recordGrip(QStringLiteral("记抓取位"), pOut, pErr);
        };
        hooks.fnClearPickSlot = [pRtCopy](const QString& strSt, const QString& strProduct, int nSlot, QString* pErr) {
            if (strSt != kAsm) { if (pErr) *pErr = QStringLiteral("no runtime"); return false; }
            return pRtCopy->clearPickSlot(strProduct, nSlot, pErr);
        };
        // 20261025 ZJH P2-b5c：撤销引擎变量 / 标定按工位取运行时（同组合根）
        hooks.fnRuntime = [pRtCopy](const QString& strSt) { return strSt == kAsm ? pRtCopy : std::shared_ptr<qa::AsmRuntime>(); };
        // 20261012 ZJH Q8-T5 机台示意：与组合根同一组函数（配方根 = 台架临时根；装配工位交运行时）
        const QString strRecipes = tmp.path();
        hooks.fnMachine = [this, pRtCopy, strRecipes](const QString& strSt) {
            ++nMachineCalls;   // 20261012 ZJH Q8 评审 B-I4：记一次
            return quartz::app::assemblyMachineScene(sol, strSt, strRecipes, strSt == kAsm ? pRtCopy : nullptr);
        };
        hooks.fnSetMachine = [this](const QString& strSt, const qa::AsmMachineDef& machine, QString* pErr) {
            return quartz::app::setAssemblyMachineSettings(&sol, strSt, machine, pErr);
        };
        hooks.fnImportDxf = [this, strRecipes](const QString& strSt, const QString& strSrc, QString* pErr) {
            return quartz::app::importAssemblyDxf(&sol, strSt, strRecipes, strSrc, pErr);
        };
        hooks.fnAudit = [](const QString&, const QString&) {
            quartz::foundation::Logger::instance().flush();   // 20261011 ZJH 等写线程排空
            return g_pAudit ? g_pAudit->snapshot() : QStringList();
        };
        // 20261010 ZJH Q1-14：改表——与组合根同一个改表函数（重生成主干、增删位置工位、记审计），之后运行画面重铺；不重装运行（台架没有装配器）
        // 20261010 ZJH 评审 I2 / I3：钩子只收位置行（品种等取方案现行那份）；重铺时留在装配工位上
        hooks.fnApplyTable = [this](const QString& strSt, const QVector<qa::AsmPosition>& vecRows, QString* pErr) {
            if (bForceBusy) {   // 20261011 ZJH Q2a-T11 与组合根同一句：忙时拒、方案不动
                if (pErr) *pErr = QStringLiteral("动作进行中，跑完再改拍照位置表");
                return false;
            }
            qa::AsmTableChange chg;
            if (!qa::applyPositionRows(&sol, strSt, vecRows, &chg, pErr)) return false;
            ++nApplied;
            pWin->reloadStations(QStringLiteral("拍照位置表改了"), strSt);
            return true;
        };
        // 20261011 ZJH Q2a-T11 改卡槽：与组合根同一个函数（改卡槽表、挂进位置工位 / 记录工位、记审计），之后运行画面重铺；忙时拒
        hooks.fnApplySlots = [this](const QString& strSt, const QVector<qa::AsmSlot>& vecSlots, QString* pErr) {
            if (bForceBusy) {
                if (pErr) *pErr = QStringLiteral("动作进行中，跑完再改卡槽");
                return false;
            }
            qa::AsmSlotChange chg;
            if (!qa::applySlotTable(&sol, strSt, vecSlots, &chg, pErr)) return false;
            ++nAppliedSlots;
            pWin->reloadStations(QStringLiteral("卡槽改了"), strSt);
            return true;
        };
        pWin->setAssemblyHooks(hooks);
        asmHooks = hooks;   // 20261012 ZJH 留一份
        pWin->resize(1600, 900);
        pWin->show();
        pump(150);
        bOk = true;
    }
    ~AsmUiRig() {
        if (pRunner) pRunner->stop();   // 20261010 ZJH 子进程 _Exit 前也先停线程（本台架堆上建、不析构，这里只是保险）
        if (pClock) pClock->stop();
    }
    // 20261010 ZJH 左栏选一个工位（与点网格格子同一条路：程序化选中 + 发选中信号）
    void selectStation(const QString& strSt) {
        RailBar* pRail = pWin->findChild<RailBar*>();
        if (!pRail) return;
        pRail->selectStation(strSt);
        emit pRail->stationSelected(strSt);
        pump(150);
    }
    // 20261010 ZJH 进调机态
    void enterSetup() {
        AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261010 ZJH 设置已指到临时目录（runAsmUiChild），落盘不碰用户的
        pump(300);
    }
};

// 20261011 ZJH 场景 sections（Q2e-T2）：方案里的装配工位关掉闭环段（定义与主干一起换，同向导第 2 步）→ 重铺：
// 阶段板「全流程」灰、悬停说原因（指路「计算」）、没有闭环卡片；计算照样能按；再关复检段：「复检」灰
int scenarioSections() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    expect(pBoard != nullptr, "board exists");
    if (!pBoard) return 1;
    expect(pBoard->actionEnabled(qa::AsmAction::Full), "full enabled with both sections");
    auto fnApply = [pRig](const qa::AsmSections& sec) {
        qa::AssemblyDef d = pRig->def;
        d.sections = sec;
        qv::StationDef* pSt = pRig->sol.station(kAsm);
        qa::storeAssemblyDef(pSt, d);
        pSt->flow = qa::generateTrunk(d, &pSt->flow);
        pRig->pWin->reloadStations(QStringLiteral("可选工段改了"), kAsm);
        pump(400);
    };
    qa::AsmSections sec;
    sec.bLoop = false;
    fnApply(sec);
    expect(!pBoard->actionEnabled(qa::AsmAction::Full), "full greyed without the loop section");
    expect(pBoard->actionTip(qa::AsmAction::Full).contains(QStringLiteral("计算")), "the tip says why", pBoard->actionTip(qa::AsmAction::Full));
    expect(pBoard->actionEnabled(qa::AsmAction::Compute), "compute still enabled");
    expect(!pBoard->cardNodes().contains(qa::trunk::kLoop), "no loop card", pBoard->cardNodes().join(QLatin1Char(',')));
    sec.bRecheck = false;
    fnApply(sec);
    expect(!pBoard->actionEnabled(qa::AsmAction::Recheck), "recheck greyed without the recheck section");
    expect(!pBoard->cardNodes().contains(qa::trunk::kRecheck), "no recheck card");
    return g_nFails == 0 ? 0 : 1;
}

int scenarioBoard() {
    auto* pRig = new AsmUiRig();   // 20261010 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmTracePanel* pTrace = pRig->pWin->asmTracePanel();
    std::printf("info mode=%d winVisible=%d canvasHidden=%d previewHidden=%d rail=%s editorStation=%s\n",
                static_cast<int>(AppMode::instance().mode()), pRig->pWin->isVisible() ? 1 : 0,
                pRig->pEditor->canvasWidget()->isHidden() ? 1 : 0, pRig->pEditor->previewWidget()->isHidden() ? 1 : 0,
                qPrintable(pRig->pWin->currentStation()), qPrintable(pRig->pEditor->currentStation()));
    expect(pBoard != nullptr && pTrace != nullptr, "board and trace panel exist");
    if (!pBoard || !pTrace) return 1;
    expect(pBoard->isVisible(), "board visible for assembly station in setup mode");
    expect(pTrace->isVisible(), "trace panel visible for assembly station in setup mode");
    expect(!pRig->pEditor->canvasWidget()->isVisible(), "editor canvas hidden (replaced by trace panel)");
    expect(!pRig->pEditor->previewWidget()->isVisible(), "editor preview hidden (replaced by board)");
    expect(pBoard->station() == kAsm, "board shows the assembly station");
    // 20261010 ZJH 卡片：头节点 + 五个工步；门是段标题（五个）
    const QStringList lstCards = pBoard->cardNodes();
    expect(lstCards.size() == 13, "thirteen cards (head + twelve steps)");   // 20261011 ZJH Q2a-T3 计算段五个工步、Q2a-T5 标定三个
    expect(lstCards.contains(qa::trunk::kAction) && lstCards.contains(qa::trunk::kAlignSolve) && lstCards.contains(qa::trunk::kLoop), "cards include head, solve and loop");
    expect(!lstCards.contains(qa::trunk::kGateTarget), "gates are not cards");
    expect(pBoard->gateTitles().size() == 6, "six gate section titles");   // 20261011 ZJH Q2a-T5 加标定门
    // 20261010 ZJH 点「对位求解」卡片 → 编辑器选中它、属性面板显示它
    expect(pBoard->clickCard(qa::trunk::kAlignSolve), "click solve card");
    pump(150);
    expect(pRig->pEditor->currentNode() == qa::trunk::kAlignSolve, "editor selected the clicked node");
    // 20261010 ZJH 编辑器那份属性面板住在它交出去的页签容器里（运行窗口自己那份只读的是另一个）
    PropertyPanel* pProps = pRig->pEditor->propsWidget()->findChild<PropertyPanel*>();
    expect(pProps && pProps->node() == qa::trunk::kAlignSolve && pProps->station() == kAsm, "property panel shows the clicked node");
    expect(pBoard->selectedNode() == qa::trunk::kAlignSolve, "board highlights the clicked card");
    // 20261021 ZJH Q17-P4（设计 R4，方案 A）：点卡片中间换成节点工作区；动作按钮在阶段板上——按「‹ 阶段板」回去再按（取舍 D-j）
    expect(pRig->pWin->asmNodeView() && !pBoard->isVisible(), "card opens the node workspace");
    expect(pRig->pEditor->toolWorkspace() && pRig->pEditor->toolWorkspace()->clickBack(), "back to the stage board");
    pump(150);
    expect(!pRig->pWin->asmNodeView() && pBoard->isVisible() && pTrace->isVisible(), "board and trace shown again");
    // 20261010 ZJH 按「全流程」：发出去之后动作按钮灰（忙），跑完追踪出一条
    pump(300);   // 20261010 ZJH 让阶段板先取一次状态
    expect(pBoard->actionEnabled(qa::AsmAction::Full), "full action enabled when idle");
    expect(pBoard->clickAction(qa::AsmAction::Full), "click full action");
    expect(!pBoard->actionEnabled(qa::AsmAction::Compute), "action buttons disabled right after firing (busy)");
    const bool bDone = pumpUntil([pRig, pTrace] { return !pRig->pHub->busy() && pTrace->entryCount() >= 1; }, 20000);
    expect(bDone, "full cycle finished and trace panel got an entry");
    pump(400);   // 20261010 ZJH 再取一次状态（按钮恢复、最近结果）
    expect(pTrace->entryCount() == 1, "exactly one trace entry");
    const QVector<qa::AsmTraceEntry> vecTrace = pRig->pRt->trace().snapshot();
    expect(vecTrace.size() == 1 && pTrace->selectedRunSeq() == vecTrace.last().nRunSeq, "newest entry selected");
    const int nExpectBars = vecTrace.isEmpty() ? -1 : static_cast<int>(asmTimelineBars(vecTrace.last(), nullptr).size());
    std::printf("info bars=%d expect=%d summary=%s\n", pTrace->timelineBarCount(), nExpectBars, qPrintable(pTrace->summaryText()));
    expect(pTrace->timelineBarCount() == nExpectBars && nExpectBars >= 4, "timeline bar count matches the trace (steps + loop sub-steps)");
    expect(pTrace->summaryText().contains(QStringLiteral("全流程")), "summary names the action");
    expect(pBoard->actionEnabled(qa::AsmAction::Compute), "action buttons enabled again after the cycle");
    std::printf("info last=%s\n", qPrintable(pBoard->lastText()));
    expect(pBoard->lastText().contains(QStringLiteral("全流程")) && pBoard->lastText().contains(QStringLiteral("OK")), "last result says full cycle OK");
    expect(pBoard->cardStatus(qa::trunk::kRecheck) == QStringLiteral("OK"), "recheck card OK");
    expect(pBoard->cardStatus(qa::trunk::kCapObject) != QStringLiteral("OK"), "object capture card not OK in a full cycle (not applicable)");
    expect(pBoard->cardLines(qa::trunk::kCapTarget).size() == 2, "target capture card lists both positions");
    expect(pBoard->cardLines(qa::trunk::kRecheck).size() == 1, "recheck card shows the residual");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q2a-T8：按一个动作并等它跑完（追踪多一条）
bool fireAndWait(AsmUiRig* pRig, AsmStageBoard* pBoard, qa::AsmAction eAction) {
    if (!pumpUntil([pBoard, eAction] { return pBoard->actionEnabled(eAction); }, 5000)) return false;   // 20261011 ZJH 等按钮可按
    const int nBefore = static_cast<int>(pRig->pRt->trace().snapshot().size());                         // 20261011 ZJH 按之前几条
    if (!pBoard->clickAction(eAction)) return false;
    return pumpUntil([pRig, nBefore] { return !pRig->pHub->busy() && pRig->pRt->trace().snapshot().size() > nBefore; }, 20000);
}

// 20261012 ZJH Q8 评审 B-I4：像用户那样往数值框里敲字——全选数字部分（不含单位）、逐字敲、（可选）回车提交
void typeIntoSpin(QAbstractSpinBox* pSpin, const QString& strText, bool bReturn) {
    pSpin->selectAll();   // 20261012 ZJH 全选数字部分（敲的字替换掉它）
    // 20261012 ZJH 逐字敲（只用到数字、小数点、负号）
    for (const QChar ch : strText) {
        const int nKey = ch == QLatin1Char('.') ? Qt::Key_Period : (ch == QLatin1Char('-') ? Qt::Key_Minus : Qt::Key_0 + ch.digitValue());   // 20261012 ZJH 键码
        QKeyEvent evPress(QEvent::KeyPress, nKey, Qt::NoModifier, QString(ch));
        QCoreApplication::sendEvent(pSpin, &evPress);
        QKeyEvent evRelease(QEvent::KeyRelease, nKey, Qt::NoModifier, QString(ch));
        QCoreApplication::sendEvent(pSpin, &evRelease);
    }
    // 20261012 ZJH 回车：提交（valueChanged 在按键处理里同步发出，焦点还在框里）
    if (bReturn) {
        QKeyEvent evPress(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(pSpin, &evPress);
        QKeyEvent evRelease(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(pSpin, &evRelease);
    }
}

// 20261012 ZJH Q9a 评审 B-I1：像用户那样往文字框末尾逐字敲（不回车）——敲过的框 isModified 为真（程序 setText 不算）
void typeIntoLine(QLineEdit* pEdit, const QString& strText) {
    pEdit->end(false);   // 20261012 ZJH 光标到末尾
    for (const QChar ch : strText) {
        QKeyEvent evPress(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier, QString(ch));     // 20261012 ZJH 按下：带这个字
        QCoreApplication::sendEvent(pEdit, &evPress);
        QKeyEvent evRelease(QEvent::KeyRelease, Qt::Key_unknown, Qt::NoModifier, QString(ch));  // 20261012 ZJH 抬起
        QCoreApplication::sendEvent(pEdit, &evRelease);
    }
}

// 20261012 ZJH 给控件真焦点（offscreen 下先激活窗口，不然 hasFocus 恒假）；返回拿到没有
bool giveFocus(QWidget* pWin, QWidget* pTarget) {
    pWin->activateWindow();
    pump(50);
    pTarget->setFocus(Qt::MouseFocusReason);
    pump(50);
    return pTarget->hasFocus();   // 20261012 ZJH 拿到没有
}

// 20261012 ZJH 对控件发一格滚轮（合成事件：QApplication 不替它给焦点、也不往父控件传——只看控件自己吃不吃）
void wheelOnce(QWidget* pTarget, int nDeltaY) {
    const QPointF ptAt(pTarget->width() / 2.0, pTarget->height() / 2.0);   // 20261012 ZJH 控件中心
    QWheelEvent ev(ptAt, pTarget->mapToGlobal(ptAt), QPoint(), QPoint(0, nDeltaY), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(pTarget, &ev);
}

// 20261012 ZJH 写一张工件外形 DXF：100 × 60 mm 的框加一个 φ16 的孔（DXF 原坐标，原点在框心）
void writeFrameDxf(const QString& strPath) {
    QDir().mkpath(QFileInfo(strPath).absolutePath());
    HalconCpp::HTuple htRow, htCol;   // 20261012 ZJH 框的五个顶点（闭合）
    const double arrY[5] = {-30.0, -30.0, 30.0, 30.0, -30.0};
    const double arrX[5] = {-50.0, 50.0, 50.0, -50.0, -50.0};
    for (int i = 0; i < 5; ++i) {
        htRow[i] = arrY[i];
        htCol[i] = arrX[i];
    }
    HalconCpp::HXLDCont hoRect;   // 20261012 ZJH 框
    hoRect.GenContourPolygonXld(htRow, htCol);
    HalconCpp::HXLDCont hoHole;   // 20261012 ZJH 孔
    hoHole.GenCircleContourXld(0.0, 0.0, 8.0, 0.0, 6.283185307179586, "positive", 1.0);
    hoRect.ConcatObj(hoHole).WriteContourXldDxf(QDir::toNativeSeparators(strPath).toUtf8().constData());
}

// 20261012 ZJH 机台场景的共同起手：标定带图幅 → 选中装配工位 → 调机态 → 拍目标与对象；返回阶段板（失败返回空）
AsmStageBoard* machineRigReady(AsmUiRig* pRig) {
    // 20261012 ZJH 标定带图幅（台架按轴位 0 写的真标定没有附带信息）
    for (const qa::AsmPosition& pos : pRig->def.vecPositions) {
        qa::AsmCalibExtra ex;
        ex.nImageW = pRig->scene.vecCam.at(static_cast<std::size_t>(pos.nPoint - 1)).nWidth;
        ex.nImageH = pRig->scene.vecCam.at(static_cast<std::size_t>(pos.nPoint - 1)).nHeight;
        pRig->pRt->calib().setCalibFor(pos.strCamera, pos.eRole, pRig->scene.trueCalib(pos.nPoint, quartz::align::Axis3{}), ex);
    }
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    expect(pBoard != nullptr && pBoard->isVisible(), "board visible");
    if (!pBoard) return nullptr;
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Target), "shot targets");
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Object), "shot objects");
    pump(300);
    return pBoard;   // 20261012 ZJH 交回
}

// 20261012 ZJH 对视图发一个鼠标事件（屏幕点 pt）
void viewMouse(QWidget* pView, QEvent::Type eType, const QPointF& pt, Qt::MouseButton eButton, Qt::MouseButtons eButtons) {
    QMouseEvent ev(eType, pt, pView->mapToGlobal(pt), eButton, eButtons, Qt::NoModifier);
    QCoreApplication::sendEvent(pView, &ev);
}

// 20261012 ZJH Q8-T5 场景 machine：调机态阶段板切到「机台」页——标定带图幅、拍过目标与对象：视野 2、Mark 4、基线 2、摘要对；
// 滚轮以光标为中心缩放（锚点下的机台点不动）、拖动平移按像素、双击回适配；导入 DXF 后有外形、设置栏回填、文件进数据目录、记审计；
// 开机械手范围有圆环、记审计，内径大于外径被拒且设置栏回到方案里的值、不记审计；藏掉机台页的阶段板切不过去；窗口实宽不变；截图
// 20261012 ZJH Q8 评审 B-I4：切页点真按钮；机械手一栏走真控件（点勾选、给焦点敲字回车）；窗口高度也量（次要 7）；
// 双击 / 单击手抖不算拖（次要 1）；滚轮缩放夹在适配的 1/20–200 倍（次要 4）
int scenarioMachine() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmStageBoard* pBoard = machineRigReady(pRig);
    if (!pBoard) return 1;
    const int nWidth0 = pRig->pWin->width();     // 20261012 ZJH 切页前的窗口实宽
    const int nHeight0 = pRig->pWin->height();   // 20261012 ZJH 切页前的窗口实高
    expect(!pBoard->machinePageShown(), "cards page by default");
    expect(pBoard->machineTabButton()->isVisible() && pBoard->cardsTabButton()->isChecked(), "tab buttons shown, cards pressed");
    pBoard->machineTabButton()->click();   // 20261012 ZJH 点真按钮
    expect(pBoard->machinePageShown() && pBoard->machineTabButton()->isChecked() && !pBoard->cardsTabButton()->isChecked(), "machine tab button switches to the machine page");
    AsmMachinePanel* pPanel = pBoard->machinePanel();
    AsmMachineView* pView = pPanel ? pPanel->view() : nullptr;
    expect(pView && pView->scene().vecFov.size() == 2, "scene fetched right on switching (no wait for the poll)");
    pump(300);
    expect(pPanel && pPanel->isVisible() && pView && pView->isVisible(), "machine panel and view visible");
    if (!pPanel || !pView) return 1;
    expect(pRig->pWin->height() == nHeight0 && pRig->pWin->height() <= 900, "window height unchanged on the machine page", QString::number(pRig->pWin->height()));
    const qa::AsmMachineScene s0 = pView->scene();
    expect(s0.vecFov.size() == 2 && s0.vecFov[0].bHasSize && s0.vecFov[1].bHasSize, "two fields of view with image size", QString::number(s0.vecFov.size()));
    expect(s0.vecMarks.size() == 4, "four marks", QString::number(s0.vecMarks.size()));
    expect(s0.vecBaselines.size() == 2, "two baselines", QString::number(s0.vecBaselines.size()));
    expect(pPanel->summaryText() == QStringLiteral("视野 2 · Mark 4 · 基线 2"), "summary", pPanel->summaryText());
    expect(!pView->userMoved(), "view auto-fitted");
    // 20261012 ZJH 滚轮：以光标为中心放大 1.25 倍，光标下的机台点不动
    const AsmMachineViewport vp0 = pView->viewport();
    const QPointF ptWheel(pView->width() * 0.3, pView->height() * 0.6);
    const quartz::align::Vec2 vUnder = asmMachineFromScreen(vp0, ptWheel);
    QWheelEvent evWheel(ptWheel, pView->mapToGlobal(ptWheel), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    QCoreApplication::sendEvent(pView, &evWheel);
    const AsmMachineViewport vp1 = pView->viewport();
    expect(pView->userMoved() && std::fabs(vp1.dScale / vp0.dScale - 1.25) < 1e-9, "wheel zooms by 1.25");
    const QPointF ptBack = asmMachineToScreen(vp1, vUnder);
    expect(std::hypot(ptBack.x() - ptWheel.x(), ptBack.y() - ptWheel.y()) < 1e-6, "point under the cursor stays put");
    // 20261012 ZJH 左键拖动：平移 (30, −10) 像素（拖过起拖距离后从按下那点算起，整段不丢）
    const QPointF ptA(100.0, 100.0);
    const QPointF ptB(130.0, 90.0);
    viewMouse(pView, QEvent::MouseButtonPress, ptA, Qt::LeftButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseMove, ptB, Qt::NoButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptB, Qt::LeftButton, Qt::NoButton);
    const AsmMachineViewport vp2 = pView->viewport();
    expect(std::fabs(vp2.dOffX - vp1.dOffX - 30.0) < 1e-9 && std::fabs(vp2.dOffY - vp1.dOffY + 10.0) < 1e-9 && vp2.dScale == vp1.dScale, "drag pans by the mouse delta");
    expect(!pView->hoverText().isEmpty() && pPanel->hoverText() == pView->hoverText(), "hover shows machine coordinates next to the summary", pPanel->hoverText());
    // 20261012 ZJH 双击回适配；第二下按着动 1 像素再松开不算拖（Q8 评审 B 次要 1）
    viewMouse(pView, QEvent::MouseButtonDblClick, ptB, Qt::LeftButton, Qt::LeftButton);
    expect(!pView->userMoved() && std::fabs(pView->viewport().dScale - pView->fitScale()) < 1e-12, "double click fits again");
    viewMouse(pView, QEvent::MouseMove, ptB + QPointF(1.0, 0.0), Qt::NoButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptB + QPointF(1.0, 0.0), Qt::LeftButton, Qt::NoButton);
    expect(!pView->userMoved(), "a 1 px jitter after the double click does not pan");
    // 20261012 ZJH 单击时手抖 2 像素：不算拖
    viewMouse(pView, QEvent::MouseButtonPress, ptA, Qt::LeftButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseMove, ptA + QPointF(1.0, 1.0), Qt::NoButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptA + QPointF(1.0, 1.0), Qt::LeftButton, Qt::NoButton);
    expect(!pView->userMoved(), "a click with 2 px of jitter does not pan");
    // 20261012 ZJH 滚轮缩放夹在适配的 1/20–200 倍：连滚 40 格放大、60 格缩小（Q8 评审 B 次要 4）
    const QPointF ptMid(pView->width() / 2.0, pView->height() / 2.0);
    for (int i = 0; i < 40; ++i) {
        QWheelEvent evIn(ptMid, pView->mapToGlobal(ptMid), QPoint(), QPoint(0, 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(pView, &evIn);
    }
    expect(std::fabs(pView->viewport().dScale / pView->fitScale() - kAsmMachineZoomInMax) < 1e-9, "zoom in stops at 200x the fit", QString::number(pView->viewport().dScale / pView->fitScale()));
    for (int i = 0; i < 60; ++i) {
        QWheelEvent evOut(ptMid, pView->mapToGlobal(ptMid), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(pView, &evOut);
    }
    expect(std::fabs(pView->viewport().dScale * kAsmMachineZoomOutMax / pView->fitScale() - 1.0) < 1e-9, "zoom out stops at 1/20 of the fit", QString::number(pView->fitScale() / pView->viewport().dScale));
    pView->fitAll();
    // 20261012 ZJH 导入 DXF：100 × 60 mm 的框加一个 φ16 的孔，缺省跟随目标质心
    const QString strDxf = pRig->tmp.path() + QStringLiteral("/图纸/外形.dxf");
    writeFrameDxf(strDxf);
    expect(pPanel->importDxfFrom(strDxf), "dxf imported", pPanel->statusText());
    expect(QApplication::overrideCursor() == nullptr, "busy cursor restored after the import");
    expect(pView->scene().vecOutline.size() == 2, "outline drawn right after import (frame + hole)", QString::number(pView->scene().vecOutline.size()));
    expect(pPanel->settings().strDxfSource == QStringLiteral("外形.dxf") && pPanel->settings().bDxfFollow, "settings refilled from the solution", pPanel->settings().strDxfSource);
    expect(pPanel->settings().strDxfFile.startsWith(QStringLiteral("workpiece-"))   // 20261012 ZJH Q8 评审 A-I2：按内容命名
               && QFileInfo::exists(quartz::app::assemblyDataDir(pRig->tmp.path(), kAsm) + QLatin1Char('/') + pPanel->settings().strDxfFile),
           "dxf copied into the station data dir (content-named)", pPanel->settings().strDxfFile);
    expect(auditCount(QStringLiteral("外形.dxf")) == 1, "import audited once");
    expect(pRig->pWin->width() == nWidth0 && pRig->pWin->width() <= 1600, "window width unchanged", QString::number(pRig->pWin->width()));
    // 20261012 ZJH 设了 QUARTZ_SHOT_DIR 就存一张机台页截图（文档 / 人工看效果用，用例本身不依赖）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/2026-10-12-q8-machine.png"));
    // 20261012 ZJH 机械手范围（真控件）：勾「显示」→ 圆环、记审计；内半径敲 50 回车、外半径敲 200 回车 → 各记一条；
    // 内半径敲 300 回车 → 被拒、有焦点的框回到 50、提示行标红、不记审计
    const QString strKey = QStringLiteral("机台设置/装配1");   // 20261012 ZJH 机台设置的审计键
    const int nAudit0 = auditCount(strKey);
    expect(nAudit0 == 1, "import audited under the machine key", QString::number(nAudit0));
    pPanel->robotCheck()->click();
    pump(100);
    expect(!pPanel->statusIsError() && pView->scene().bRobot && pView->scene().dRobotRMax == 500.0, "robot range on with the defaults", pPanel->statusText());
    expect(giveFocus(pRig->pWin.get(), pPanel->robotRMinSpin()), "inner radius box has the focus");
    typeIntoSpin(pPanel->robotRMinSpin(), QStringLiteral("50"), true);
    pump(100);
    expect(giveFocus(pRig->pWin.get(), pPanel->robotRMaxSpin()), "outer radius box has the focus");
    typeIntoSpin(pPanel->robotRMaxSpin(), QStringLiteral("200"), true);
    pump(100);
    expect(!pPanel->statusIsError() && pView->scene().dRobotRMin == 50.0 && pView->scene().dRobotRMax == 200.0, "radii typed and committed with Return", pPanel->statusText());
    expect(auditCount(strKey) == nAudit0 + 3, "each committed field audited once (on, inner, outer)", QString::number(auditCount(strKey) - nAudit0));
    expect(giveFocus(pRig->pWin.get(), pPanel->robotRMinSpin()), "inner radius box has the focus again");
    typeIntoSpin(pPanel->robotRMinSpin(), QStringLiteral("300"), true);
    pump(100);
    expect(pPanel->statusIsError() && pPanel->settings().dRobotRMin == 50.0, "bad robot range refused, settings keep the solution value", pPanel->statusText());
    expect(pPanel->robotRMinSpin()->hasFocus() && pPanel->robotRMinSpin()->value() == 50.0, "the focused inner radius box shows the solution value again",
           QString::number(pPanel->robotRMinSpin()->value()));
    expect(pBoard->hintText().contains(QStringLiteral("没改成")), "the refusal also shows in the board hint row", pBoard->hintText());
    // 20261012 ZJH 轮询：运行时手里的标定变了（相机1 没了图幅），机台页在屏上时一秒内跟上
    {
        quartz::align::CalibInfo info1;
        pRig->pRt->calib().calibFor(QStringLiteral("相机1"), qa::AsmRole::Object, &info1);
        pRig->pRt->calib().setCalibFor(QStringLiteral("相机1"), qa::AsmRole::Object, info1);
        pRig->pRt->calib().setCalibFor(QStringLiteral("相机1"), qa::AsmRole::Target, info1);
        const bool bFollowed = pumpUntil([pView] { return !pView->scene().vecFov.isEmpty() && !pView->scene().vecFov[0].bHasSize; }, 2500);
        expect(bFollowed, "poll refreshes the machine page within a second");
    }
    expect(auditCount(strKey) == nAudit0 + 3, "refused change not audited");
    qa::AssemblyDef defNow;
    QString strErr;
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &defNow, &strErr) && defNow.machine.bRobot && defNow.machine.dRobotRMin == 50.0 && defNow.machine.dRobotRMax == 200.0,
           "solution holds the accepted settings");
    // 20261012 ZJH 点「工步」切回工步页
    pBoard->cardsTabButton()->click();
    expect(!pBoard->machinePageShown() && pBoard->cardsTabButton()->isChecked() && !pBoard->machineTabButton()->isChecked(), "cards tab button switches back");
    // 20261012 ZJH 藏掉机台页的阶段板（向导里那块）：切换藏起、切不过去
    auto* pOther = new AsmStageBoard();
    pOther->setMachinePageAvailable(false);
    expect(!pOther->machinePageAvailable() && !pOther->showMachinePage(true) && !pOther->machinePageShown(), "board without machine page cannot switch");
    expect(pOther->machineTabButton()->isHidden() && pOther->cardsTabButton()->isHidden(), "its tab buttons are hidden");
    expect(pRig->pWin->width() == nWidth0 && pRig->pWin->height() == nHeight0, "window size unchanged at the end",
           QString::number(pRig->pWin->width()) + QLatin1Char('x') + QString::number(pRig->pWin->height()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q8 评审 B 场景 machineedit：机台页设置栏「改了就生效」的细节（全走真控件）——
// 轮询节流（切过来 0.7 秒内不重取、1.6 秒内取到）；没导入时摆放各项灰、七个数值框都是强焦点；导入后忙光标还原、提示行说导入了；
// 取消跟随时 X / Y 填目标质心、外形不跳；只写改动过的那一项（别处写的 6 位小数转角不被框的 3 位小数改写）；
// 提交过的框有焦点也跟着方案变、正在敲的字不被轮询冲掉；被拒时有焦点的框回到方案值、提示行标红；没焦点的数值框不吃滚轮；
// 换工位清掉上一个工位的字、露出来立刻取
int scenarioMachineEdit() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmStageBoard* pBoard = machineRigReady(pRig);
    if (!pBoard) return 1;
    QWidget* pWin = pRig->pWin.get();                          // 20261012 ZJH 运行画面（给焦点要先激活它）
    const QString strKey = QStringLiteral("机台设置/装配1");   // 20261012 ZJH 机台设置的审计键
    pBoard->machineTabButton()->click();
    AsmMachinePanel* pPanel = pBoard->machinePanel();
    AsmMachineView* pView = pPanel->view();
    // 20261012 ZJH ① 轮询节流：切过来那一下取过；0.7 秒内不再取、1.6 秒内取到
    {
        const int nCalls0 = pRig->nMachineCalls;   // 20261012 ZJH 切过来之后的次数
        pump(700);
        expect(pRig->nMachineCalls == nCalls0, "no refetch within 0.7 s of the switch", QString::number(pRig->nMachineCalls - nCalls0));
        expect(pumpUntil([pRig, nCalls0] { return pRig->nMachineCalls > nCalls0; }, 900), "refetched within 1.6 s");
    }
    // 20261012 ZJH ② 没导入工件外形：摆放各项灰；机械手关着：四个数灰；七个数值框都只认点 / Tab 给焦点（滚轮不给）
    expect(!pPanel->followCheck()->isEnabled() && !pPanel->dxfDegSpin()->isEnabled() && !pPanel->dxfXSpin()->isEnabled() && !pPanel->dxfYSpin()->isEnabled()
               && !pPanel->clearButton()->isEnabled(),
           "placement greyed before a DXF is imported");
    expect(!pPanel->robotXSpin()->isEnabled() && !pPanel->robotYSpin()->isEnabled() && !pPanel->robotRMinSpin()->isEnabled() && !pPanel->robotRMaxSpin()->isEnabled(),
           "robot numbers greyed while the range is off");
    bool bStrong = true;   // 20261012 ZJH 七个框的焦点策略
    for (QDoubleSpinBox* pSpin : {pPanel->dxfXSpin(), pPanel->dxfYSpin(), pPanel->dxfDegSpin(), pPanel->robotXSpin(), pPanel->robotYSpin(), pPanel->robotRMinSpin(), pPanel->robotRMaxSpin()}) {
        bStrong = bStrong && pSpin->focusPolicy() == Qt::StrongFocus;
    }
    expect(bStrong, "number boxes take the focus by click or tab only");
    // 20261012 ZJH ③ 导入：忙光标还原；提示行说导入了；摆放可用（跟随时 X / Y 仍灰）
    const QString strDxf = pRig->tmp.path() + QStringLiteral("/图纸/外形.dxf");
    writeFrameDxf(strDxf);
    expect(pPanel->importDxfFrom(strDxf), "dxf imported", pPanel->statusText());
    expect(QApplication::overrideCursor() == nullptr, "busy cursor restored after the import");
    expect(pBoard->hintText().contains(QStringLiteral("已导入")), "board hint row says imported", pBoard->hintText());
    expect(pPanel->followCheck()->isEnabled() && pPanel->followCheck()->isChecked() && pPanel->dxfDegSpin()->isEnabled() && pPanel->clearButton()->isEnabled(),
           "placement usable after the import");
    expect(!pPanel->dxfXSpin()->isEnabled() && !pPanel->dxfYSpin()->isEnabled(), "X / Y greyed while following");
    // 20261012 ZJH ④ 取消跟随：X / Y 先填目标质心（3 位小数），外形不跳
    quartz::align::Vec2 vCentroid;   // 20261012 ZJH 此刻的目标质心
    expect(qa::asmMachineTargetCentroid(pView->scene(), &vCentroid), "scene has target marks");
    if (pView->scene().vecOutline.isEmpty() || pView->scene().vecOutline[0].isEmpty()) {
        expect(false, "outline drawn");
        return 1;
    }
    const quartz::align::Vec2 vFirst0 = pView->scene().vecOutline[0][0];   // 20261012 ZJH 外形第一点（取消跟随前）
    const int nAudit0 = auditCount(strKey);
    pPanel->followCheck()->click();
    pump(100);
    const qa::AsmMachineDef machineAfter = pPanel->settings();   // 20261012 ZJH 取消跟随后的设置
    expect(!machineAfter.bDxfFollow && std::fabs(machineAfter.dDxfX - vCentroid.dX) <= 0.0005 + 1e-9 && std::fabs(machineAfter.dDxfY - vCentroid.dY) <= 0.0005 + 1e-9,
           "unfollow prefills X / Y with the target centroid", QString::number(machineAfter.dDxfX, 'f', 6) + QLatin1Char(',') + QString::number(vCentroid.dX, 'f', 6));
    expect(std::fabs(machineAfter.dDxfX * 1000.0 - std::round(machineAfter.dDxfX * 1000.0)) < 1e-6, "the prefill is rounded to the shown 3 decimals");
    const quartz::align::Vec2 vFirst1 = pView->scene().vecOutline[0][0];   // 20261012 ZJH 外形第一点（取消跟随后）
    expect(std::hypot(vFirst1.dX - vFirst0.dX, vFirst1.dY - vFirst0.dY) < 1e-3, "the outline does not jump");
    expect(pPanel->dxfXSpin()->isEnabled() && pPanel->dxfYSpin()->isEnabled(), "X / Y usable after unfollow");
    expect(auditCount(strKey) == nAudit0 + 1, "unfollow audited once", QString::number(auditCount(strKey) - nAudit0));
    // 20261012 ZJH ⑤ 别处写了 6 位小数的转角：设置栏跟上（框里 3 位）；之后在 X 框敲数回车——方案里转角仍是 6 位那个数
    QString strErr;   // 20261012 ZJH 别处改设置被拒的原因
    {
        qa::AsmMachineDef machineExt = pPanel->settings();   // 20261012 ZJH 别处改的那份
        machineExt.dDxfDeg = 1.23456;
        expect(quartz::app::setAssemblyMachineSettings(&pRig->sol, kAsm, machineExt, &strErr), "external change of the angle", strErr);
        expect(pumpUntil([pPanel] { return pPanel->settings().dDxfDeg == 1.23456; }, 2500), "the poll picks up the external angle");
        expect(std::fabs(pPanel->dxfDegSpin()->value() - 1.235) < 1e-9, "the angle box shows 3 decimals", QString::number(pPanel->dxfDegSpin()->value(), 'f', 6));
    }
    expect(giveFocus(pWin, pPanel->dxfXSpin()), "X box has the focus");
    typeIntoSpin(pPanel->dxfXSpin(), QStringLiteral("12.5"), true);
    pump(100);
    qa::AssemblyDef defNow;   // 20261012 ZJH 方案里的定义
    QString strWhy;           // 20261012 ZJH 读不出的原因
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &defNow, &strWhy) && defNow.machine.dDxfX == 12.5 && defNow.machine.dDxfDeg == 1.23456,
           "only the edited field is written (the 6-decimal angle survives)", QString::number(defNow.machine.dDxfDeg, 'f', 6));
    // 20261012 ZJH ⑥ 提交过的框有焦点也跟着方案变（别处改 X = 7）
    {
        qa::AsmMachineDef machineExt = pPanel->settings();
        machineExt.dDxfX = 7.0;
        expect(quartz::app::setAssemblyMachineSettings(&pRig->sol, kAsm, machineExt, &strErr), "external change of X", strErr);
        expect(pPanel->dxfXSpin()->hasFocus(), "X box still has the focus");
        expect(pumpUntil([pPanel] { return pPanel->dxfXSpin()->value() == 7.0; }, 2500), "a focused box with committed text follows the solution",
               QString::number(pPanel->dxfXSpin()->value()));
    }
    // 20261012 ZJH ⑦ 正在敲的字不被轮询冲掉：X 框敲 33 不回车；别处改 Y = 8 → Y 框跟上、X 框还是 33；回车后方案 X = 33、Y = 8
    typeIntoSpin(pPanel->dxfXSpin(), QStringLiteral("33"), false);
    {
        qa::AsmMachineDef machineExt = pPanel->settings();
        machineExt.dDxfY = 8.0;
        expect(quartz::app::setAssemblyMachineSettings(&pRig->sol, kAsm, machineExt, &strErr), "external change of Y", strErr);
        expect(pumpUntil([pPanel] { return pPanel->dxfYSpin()->value() == 8.0; }, 2500), "the poll refills the other box");
        expect(pPanel->dxfXSpin()->cleanText() == QStringLiteral("33"), "the text being typed survives the poll", pPanel->dxfXSpin()->cleanText());
    }
    typeIntoSpin(pPanel->dxfXSpin(), QString(), true);   // 20261012 ZJH 只按回车（selectAll 后不敲字：字还是 33）
    pump(100);
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &defNow, &strWhy) && defNow.machine.dDxfX == 33.0 && defNow.machine.dDxfY == 8.0,
           "committed after Return", QString::number(defNow.machine.dDxfX) + QLatin1Char(',') + QString::number(defNow.machine.dDxfY));
    // 20261012 ZJH ⑧ 被拒：外半径框有焦点敲 0 回车 → 状态与提示行标红、框回到 500、方案不变、不记审计
    pPanel->robotCheck()->click();
    pump(100);
    const int nAudit1 = auditCount(strKey);
    expect(giveFocus(pWin, pPanel->robotRMaxSpin()), "outer radius box has the focus");
    typeIntoSpin(pPanel->robotRMaxSpin(), QStringLiteral("0"), true);
    pump(100);
    expect(pPanel->statusIsError() && pPanel->statusText().contains(QStringLiteral("没改成")), "refused: status in red", pPanel->statusText());
    expect(pBoard->hintText().contains(QStringLiteral("没改成")), "refused: the board hint row says so", pBoard->hintText());
    expect(pPanel->robotRMaxSpin()->hasFocus() && pPanel->robotRMaxSpin()->value() == 500.0
               && pPanel->robotRMaxSpin()->cleanText() == pPanel->robotRMaxSpin()->textFromValue(500.0),
           "the focused box shows the solution value again", pPanel->robotRMaxSpin()->cleanText());
    expect(auditCount(strKey) == nAudit1, "refused change not audited");
    // 20261012 ZJH ⑨ 没焦点的数值框不吃滚轮：滚基座 Y 一格 → 值不变、不记审计；有焦点时滚一格照常改
    pPanel->followCheck()->setFocus();
    pump(50);
    const double dRobotY0 = pPanel->robotYSpin()->value();   // 20261012 ZJH 滚之前
    wheelOnce(pPanel->robotYSpin(), 120);
    pump(100);
    expect(pPanel->robotYSpin()->value() == dRobotY0 && auditCount(strKey) == nAudit1, "the wheel over an unfocused box changes nothing",
           QString::number(pPanel->robotYSpin()->value()));
    expect(giveFocus(pWin, pPanel->robotYSpin()), "base Y box has the focus");
    wheelOnce(pPanel->robotYSpin(), 120);
    pump(100);
    expect(pPanel->robotYSpin()->value() == dRobotY0 + 1.0 && auditCount(strKey) == nAudit1 + 1, "with the focus the wheel steps as usual",
           QString::number(pPanel->robotYSpin()->value()));
    // 20261012 ZJH ⑩ 换工位：先在屏上取一次、悬停一下；藏起阶段板换到别的工位 → 摘要 / 说明 / 悬停 / 状态清空；露出来立刻取（不等 1 秒）
    pBoard->machineTabButton()->click();   // 20261012 ZJH 切页那一下立刻取
    viewMouse(pView, QEvent::MouseMove, QPointF(50.0, 50.0), Qt::NoButton, Qt::NoButton);
    expect(!pPanel->summaryText().isEmpty() && !pPanel->notesText().isEmpty() && !pPanel->hoverText().isEmpty() && !pPanel->statusText().isEmpty(),
           "texts present before the switch");
    pBoard->hide();
    pBoard->setStation(QStringLiteral("装配9"), qa::AssemblyDef());
    expect(pPanel->summaryText().isEmpty() && pPanel->notesText().isEmpty() && pPanel->hoverText().isEmpty() && pPanel->statusText().isEmpty(),
           "switching station clears the old texts", pPanel->summaryText() + QLatin1Char('|') + pPanel->notesText());
    pBoard->show();
    pump(60);
    expect(!pPanel->notesText().isEmpty(), "shown again: fetched at once for the new station", pPanel->notesText());
    pBoard->hide();
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &defNow, &strWhy), "def of 装配1", strWhy);
    pBoard->setStation(kAsm, defNow);
    pBoard->show();
    pump(200);
    expect(pView->scene().vecFov.size() == 2 && pPanel->settings().dDxfX == 33.0, "back on 装配1", QString::number(pView->scene().vecFov.size()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q8 评审 B 场景 machineview：示意视图单独测（不要台架）——
// 换示意 / 改尺寸后适配倍数跟着变（缓存不过期）；缩放夹在适配的 1/20–200 倍、已在范围外时不逼着跳；
// 外形按半像素去重（每条最后一点总留）；单击 / 双击手抖不算拖、拖过起拖距离从按下点算起
int scenarioMachineView() {
    auto* pView = new AsmMachineView();   // 20261012 ZJH 故意不释放（_Exit 退出）
    pView->resize(400, 300);
    pView->show();
    pump(100);
    qa::AsmMachineScene sceneSmall;   // 20261012 ZJH 一个对象 Mark 在 (100, 50)（包围盒连原点 100 × 50）
    qa::AsmMachineMark mk;
    mk.eRole = qa::AsmRole::Object;
    mk.vPos = quartz::align::Vec2{100.0, 50.0};
    sceneSmall.vecMarks.push_back(mk);
    pView->setScene(sceneSmall);
    const double dFit0 = pView->fitScale();   // 20261012 ZJH 小示意的适配倍数
    expect(dFit0 > 0.0 && std::isfinite(dFit0), "fit scale is finite", QString::number(dFit0));
    // 20261012 ZJH ① 换大十倍的示意：适配倍数跟着小十倍（缓存随示意作废）
    qa::AsmMachineScene sceneBig = sceneSmall;
    sceneBig.vecMarks[0].vPos = quartz::align::Vec2{1000.0, 500.0};
    pView->setScene(sceneBig);
    const double dFit1 = pView->fitScale();   // 20261012 ZJH 大示意的适配倍数
    expect(std::fabs(dFit0 / dFit1 - 10.0) < 1e-9, "a ten times bigger scene fits ten times smaller", QString::number(dFit0 / dFit1));
    // 20261012 ZJH ② 改尺寸：适配倍数跟着变（缓存按尺寸判，不靠 resize 事件）
    pView->resize(800, 600);
    const double dFit2 = pView->fitScale();   // 20261012 ZJH 大视图的适配倍数
    expect(dFit2 > dFit1 * 1.5, "a bigger view fits bigger", QString::number(dFit2 / dFit1));
    pView->resize(400, 300);
    // 20261012 ZJH ③ 缩放夹住：放大夹到 200 倍、缩小夹到 1/20（锚点在中心）
    pView->setScene(sceneSmall);
    const double dFitS = pView->fitScale();   // 20261012 ZJH 小示意的适配倍数
    const QPointF ptC(200.0, 150.0);          // 20261012 ZJH 视图中心
    pView->zoomAt(ptC, 1e6);
    expect(std::fabs(pView->viewport().dScale / dFitS - kAsmMachineZoomInMax) < 1e-9, "zoom in clamps at 200x the fit");
    pView->zoomAt(ptC, 1e-12);
    expect(std::fabs(pView->viewport().dScale * kAsmMachineZoomOutMax / dFitS - 1.0) < 1e-9, "zoom out clamps at 1/20 of the fit");
    // 20261012 ZJH ④ 已在范围外不跳：放大到顶 → 换成大十倍的示意（视口留着）→ 再放大一格不动、缩小一格只缩到 0.8
    pView->zoomAt(ptC, 1e6);
    const double dTop = pView->viewport().dScale;   // 20261012 ZJH 小示意的上限
    pView->setScene(sceneBig);
    expect(pView->userMoved() && pView->viewport().dScale == dTop, "the viewport stays when the scene changes after a zoom");
    pView->zoomAt(ptC, 1.25);
    expect(pView->viewport().dScale == dTop, "zooming in past the new limit does not jump", QString::number(pView->viewport().dScale / dTop));
    pView->zoomAt(ptC, 0.8);
    expect(std::fabs(pView->viewport().dScale / dTop - 0.8) < 1e-12, "zooming out from there goes one step", QString::number(pView->viewport().dScale / dTop));
    pView->fitAll();
    // 20261012 ZJH ⑤ 外形去重：2000 点铺在 10 mm 上 → 画的点不超过「屏上长度 / 半像素」；100 点挤在 0.001 mm 里 → 只画首尾两点
    qa::AsmMachineScene sceneLine;
    QVector<quartz::align::Vec2> vecDense;   // 20261012 ZJH 每 0.005 mm 一点
    for (int i = 0; i < 2000; ++i) vecDense.push_back(quartz::align::Vec2{i * 0.005, 0.0});
    sceneLine.vecOutline.push_back(vecDense);
    pView->setScene(sceneLine);
    pView->grab();   // 20261012 ZJH 画一帧（建屏幕点缓存）
    const double dPx = 9.995 * pView->fitScale();          // 20261012 ZJH 屏上长度（像素）
    const int nDrawn = pView->outlinePointsDrawn();        // 20261012 ZJH 真画的点数
    expect(nDrawn >= 2 && nDrawn <= static_cast<int>(dPx / 0.5) + 3 && nDrawn < 2000, "a dense outline is deduplicated to about one point per half pixel",
           QString::number(nDrawn) + QStringLiteral(" / ") + QString::number(dPx, 'f', 1));
    qa::AsmMachineScene sceneTiny;
    QVector<quartz::align::Vec2> vecTiny;   // 20261012 ZJH 100 点挤在 0.001 mm 里
    for (int i = 0; i < 100; ++i) vecTiny.push_back(quartz::align::Vec2{i * 1e-5, 0.0});
    sceneTiny.vecOutline.push_back(vecTiny);
    pView->setScene(sceneTiny);
    pView->grab();
    expect(pView->outlinePointsDrawn() == 2, "a polyline squeezed into one pixel keeps its first and last points", QString::number(pView->outlinePointsDrawn()));
    // 20261012 ZJH ⑥ 单击手抖不算拖；双击回适配、第二下按着动 1 像素不算拖；拖过起拖距离从按下点算起整段平移
    pView->setScene(sceneSmall);
    pView->fitAll();
    const QPointF ptA(100.0, 100.0);
    viewMouse(pView, QEvent::MouseButtonPress, ptA, Qt::LeftButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseMove, ptA + QPointF(1.0, 1.0), Qt::NoButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptA + QPointF(1.0, 1.0), Qt::LeftButton, Qt::NoButton);
    expect(!pView->userMoved(), "a click with 2 px of jitter does not pan");
    pView->panBy(QPointF(5.0, 5.0));   // 20261012 ZJH 先动一下（双击要回适配）
    viewMouse(pView, QEvent::MouseButtonPress, ptA, Qt::LeftButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptA, Qt::LeftButton, Qt::NoButton);
    viewMouse(pView, QEvent::MouseButtonDblClick, ptA, Qt::LeftButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseMove, ptA + QPointF(1.0, 0.0), Qt::NoButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptA + QPointF(1.0, 0.0), Qt::LeftButton, Qt::NoButton);
    expect(!pView->userMoved(), "double click fits and a 1 px jitter on the second press does not pan");
    const AsmMachineViewport vpBefore = pView->viewport();   // 20261012 ZJH 拖之前
    const QPointF ptB = ptA + QPointF(30.0, -10.0);
    viewMouse(pView, QEvent::MouseButtonPress, ptA, Qt::LeftButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseMove, ptB, Qt::NoButton, Qt::LeftButton);
    viewMouse(pView, QEvent::MouseButtonRelease, ptB, Qt::LeftButton, Qt::NoButton);
    const AsmMachineViewport vpAfter = pView->viewport();    // 20261012 ZJH 拖之后
    expect(pView->userMoved() && std::fabs(vpAfter.dOffX - vpBefore.dOffX - 30.0) < 1e-9 && std::fabs(vpAfter.dOffY - vpBefore.dOffY + 10.0) < 1e-9,
           "a drag past the threshold pans by the whole delta from the press");
    return g_nFails == 0 ? 0 : 1;
}

int scenarioInspector() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->lstWarnShown = QStringList{QStringLiteral("标定文件读不进来（演示告警）")};   // 20261011 ZJH Q1 M2：装配告警
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmInspector* pInsp = pRig->pWin->asmInspector();
    expect(pBoard != nullptr && pInsp != nullptr, "board and inspector exist");
    if (!pBoard || !pInsp) return 1;
    // 20261011 ZJH 右栏页签多一页「检查器」
    // 20261021 ZJH Q17-P4（设计 R4）：右栏不上屏了——检查器在工作区说明栏的「检查器」页（装配工位才露）
    ToolWorkspace* pWsA = pRig->pEditor->toolWorkspace();
    expect(pWsA && pWsA->isAncestorOf(pInsp) && pWsA->sidePageTitles().contains(QStringLiteral("检查器")), "inspector page in the workspace side panel on the assembly station",
           pWsA ? pWsA->sidePageTitles().join(QLatin1Char(',')) : QStringLiteral("<none>"));
    if (!pWsA) return 1;
    // 20261011 ZJH Q1 M2：装配告警显示在动作条下
    pump(400);
    expect(pBoard->warningText().contains(QStringLiteral("演示告警")), "assembly warnings shown under the action bar");
    // 20261013 ZJH Q10a-T6 拍目标的两个位置给出帧时延（12 / 15.5 ms，同一刻被戳）：阶段板拍目标卡片逐位置一行「出帧」、尾行「偏差 · 整拍」
    pRig->pPort->setLatencyUs(QStringLiteral("装配1·目标1"), 12000);
    pRig->pPort->setLatencyUs(QStringLiteral("装配1·目标2"), 15500);
    // 20261011 ZJH 拍目标 → 拍对象 → 计算
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Target), "target captured");
    {
        // 20261013 ZJH Q10a-T6 阶段板按轮询刷追踪：等卡片换上这一拍
        expect(pumpUntil([pBoard] { return pBoard->cardLines(qa::trunk::kCapTarget).join(QLatin1Char('|')).contains(QStringLiteral("出帧")); }, 3000),
               "capture-target card refreshed", pBoard->cardLines(qa::trunk::kCapTarget).join(QLatin1Char('|')));
        const QString strCap = pBoard->cardLines(qa::trunk::kCapTarget).join(QLatin1Char('|'));
        expect(strCap.contains(QStringLiteral("出帧 目标1 12.0 ms · 目标2 15.5 ms")) && strCap.contains(QStringLiteral("偏差 3.5 ms")),
               "capture-target card shows per-position frame latency and the skew", strCap);
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261013 ZJH 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pRig->pWin->grab().save(strShotDir + QStringLiteral("/q10a-board-capture-timing.png"));   // 20261013 ZJH 阶段板：拍目标卡片的出帧与偏差
        }
    }
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Object), "object captured");
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Compute), "computed");
    // 20261021 ZJH Q17-P4（设计 R4，方案 A）：点「拍照定位·目标」卡片——中间换成它的工作区（装配模式：不画前后卡片、不出放置区），
    // 图位上方列它拍的两个目标位置、预览条钉上所选位置工位这一轮的图；快速信息带卡片同款的摘要；说明栏翻到检查器；「‹ 阶段板」回来
    expect(pBoard->clickCard(qa::trunk::kCapTarget), "click capture-target card");
    pump(300);
    std::printf("info nodeview ws=%d board=%d choices=%s name=%s side=%s\n", pWsA->isVisible() ? 1 : 0, pBoard->isVisible() ? 1 : 0,
                qPrintable(pWsA->imageChoices().join(QLatin1Char(','))), qPrintable(pWsA->nameText()), qPrintable(pWsA->sidePageTitles().join(QLatin1Char(','))));
    expect(pRig->pWin->asmNodeView() && pWsA->isVisible() && !pBoard->isVisible() && pWsA->assemblyMode(), "card opens the node workspace in assembly mode");
    QWidget* pDropA = pWsA->findChild<QWidget*>(QStringLiteral("wsDrop"));
    expect(pDropA && !pDropA->isVisible(), "no drop zone in assembly mode");
    expect(!pWsA->chooseSource(QStringLiteral("timeoutMs"), QStringLiteral("x"), QStringLiteral("y")) && !pWsA->chooseDisconnect(QStringLiteral("timeoutMs"), QStringLiteral("x")),
           "no connection calls in assembly mode");
    expect(!pWsA->nameText().contains(QStringLiteral("AsmCapture")), "name chip uses the tool display name", pWsA->nameText());
    // 20261021 ZJH Q17 交测后用户 21:31 三处优化：名字签不重复工具名；返回钮在面板里；ROI / 取样 / 调优与试跑按钮藏着
    expect(pWsA->nameText() == qa::trunk::kCapTarget, "name chip shows the node name once", pWsA->nameText());
    QWidget* pBackA = pWsA->findChild<QWidget*>(QStringLiteral("wsBack"));
    QWidget* pPanelA = pWsA->findChild<QWidget*>(QStringLiteral("wsPanel"));
    expect(pBackA && pPanelA && pPanelA->isAncestorOf(pBackA) && pBackA->isVisible(), "back button sits inside the panel's top row");
    auto* pStripA = qobject_cast<PreviewStrip*>(pRig->pEditor->previewWidget());
    auto* pBarA = qobject_cast<EditorToolBar*>(pRig->pEditor->toolBarWidget());
    expect(pStripA && !pStripA->editToolsShown() && pBarA && !pBarA->trialButtonsShown(), "ROI / touch / tune and trial buttons hidden in the node workspace");
    expect(pWsA->imageChoices().size() == 2 && pWsA->imageChoice() == 0 && pRig->pEditor->previewPinned(), "capture step lists its two positions and pins the image",
           pWsA->imageChoices().join(QLatin1Char(',')));
    expect(pWsA->chooseImage(1) && pWsA->imageChoice() == 1 && pRig->pEditor->previewPinned(), "choose the second position");
    expect(!pWsA->chooseImage(2) && pWsA->imageChoice() == 1, "a choice past the end is refused");   // 20261021 ZJH 变异 W7
    expect(pWsA->imageChoices() == QStringList({QStringLiteral("目标1"), QStringLiteral("目标2")}), "capture-target lists the target positions only",   // 20261021 ZJH 变异 G4：按用途筛
           pWsA->imageChoices().join(QLatin1Char(',')));
    if (const QString strShotQ17 = qEnvironmentVariable("QUARTZ_SHOT_DIR"); !strShotQ17.isEmpty()) {   // 20261021 ZJH 设了就存截图（用例本身不依赖）
        QDir().mkpath(strShotQ17);
        pRig->pWin->grab().save(strShotQ17 + QStringLiteral("/q17-asm-node.png"));   // 20261021 ZJH 装配节点工作区：拍照工步、位置选择、检查器
    }
    expect(pWsA->infoPlainText().contains(QStringLiteral("目标1")) && !pWsA->infoPlainText().contains(QStringLiteral("试跑")),
           "quick info carries the card summary, not the trial-run hint", pWsA->infoPlainText());
    expect(pInsp->isVisible() && pInsp->node() == qa::trunk::kCapTarget, "side panel opens on the inspector");
    expect(pWsA->clickBack(), "press back to the stage board");
    pump(200);
    expect(!pRig->pWin->asmNodeView() && pBoard->isVisible() && !pWsA->isVisible() && !pWsA->assemblyMode() && !pRig->pEditor->previewPinned(),
           "back on the stage board, workspace reset and preview released");
    {
        auto* pStripB = qobject_cast<PreviewStrip*>(pRig->pEditor->previewWidget());
        auto* pBarB = qobject_cast<EditorToolBar*>(pRig->pEditor->toolBarWidget());
        expect(pStripB && pStripB->editToolsShown() && pBarB && pBarB->trialButtonsShown(), "edit tools and trial buttons come back after leaving the node workspace");   // 20261021 ZJH Q17 交测后
    }
    if (const QString strShotQ17 = qEnvironmentVariable("QUARTZ_SHOT_DIR"); !strShotQ17.isEmpty()) {
        pRig->pWin->grab().save(strShotQ17 + QStringLiteral("/q17-asm-board.png"));   // 20261021 ZJH 装配阶段板：整宽、无右栏
    }
    // 20261011 ZJH 点「补偿」卡片 → 检查器跟上（20261021 ZJH Q17-P4：同时进它的节点工作区，说明栏露检查器）
    expect(pBoard->clickCard(qa::trunk::kCompensate), "click compensate card");
    pump(300);
    expect(pRig->pWin->asmNodeView() && pInsp->isVisible() && pWsA->imageChoices().isEmpty() && !pRig->pEditor->previewPinned(), "compensate step: node workspace, no position images");
    // 20261021 ZJH Q17 变异 W12（评审 A-5）：整数枚举（补偿 · 坐标系）按规格原值写——方案里存整数，不是字符串；撤销还原
    if (!pWsA->paramTabKeys().contains(QStringLiteral("coord"))) pWsA->addParamTab(QStringLiteral("coord"));
    pump(150);
    expect(pWsA->pickEnumOption(QStringLiteral("coord"), QStringLiteral("1")), "pick the next coordinate system in the drop-down", pWsA->paramTabKeys().join(QLatin1Char(',')));   // 20261102 ZJH P4-3：几项的下拉没有 ‹ ›，改在弹出的选项里点
    pump(200);
    {
        const qv::StationDef* pStA = pRig->sol.station(kAsm);
        const qv::FlowNode* pComp = pStA ? pStA->flow.node(qa::trunk::kCompensate) : nullptr;
        const QVariant varCoord = pComp ? pComp->params.value(QStringLiteral("coord")) : QVariant();
        expect(varCoord.isValid() && varCoord.typeId() != QMetaType::QString, "integer enum written as a number", QString::fromLatin1(varCoord.typeName()));
    }
    pRig->pEditor->undoRedo(true);
    pump(200);
    // 20261021 ZJH 变异 W12：点值选项那条路（setParam）同样写整数
    expect(pWsA->setParam(QStringLiteral("coord"), QStringLiteral("2")), "choose the third coordinate system");
    pump(200);
    {
        const qv::StationDef* pStA = pRig->sol.station(kAsm);
        const qv::FlowNode* pComp = pStA ? pStA->flow.node(qa::trunk::kCompensate) : nullptr;
        const QVariant varCoord = pComp ? pComp->params.value(QStringLiteral("coord")) : QVariant();
        expect(varCoord.isValid() && varCoord.typeId() != QMetaType::QString && varCoord.toInt() == 2, "chosen integer enum written as a number", QString::fromLatin1(varCoord.typeName()));
    }
    pRig->pEditor->undoRedo(true);
    pump(200);
    pump(200);
    std::printf("info inspNode=%s in=%d out=%d head=%s\n", qPrintable(pInsp->node()), pInsp->inputRowCount(), pInsp->outputRowCount(), qPrintable(pInsp->headText()));
    expect(pInsp->node() == qa::trunk::kCompensate, "inspector follows the clicked card");
    expect(pInsp->inputRowCount() > 0 && pInsp->outputRowCount() > 0, "inspector shows last inputs and outputs");
    // 20261021 ZJH Q17-P4（取舍 D-e）：键名换中文——参数与输出按注册表的显示名（带单位），输入按对照表；悬停仍是原键
    std::printf("info keys params=%s | in=%s | out=%s\n", qPrintable(pInsp->shownKeys(0).join(QLatin1Char(','))), qPrintable(pInsp->shownKeys(1).join(QLatin1Char(','))),
                qPrintable(pInsp->shownKeys(2).join(QLatin1Char(','))));
    expect(pInsp->shownKeys(0).contains(QStringLiteral("补偿组")) && !pInsp->shownKeys(0).contains(QStringLiteral("group")), "param keys in Chinese",
           pInsp->shownKeys(0).join(QLatin1Char(',')));
    expect(pInsp->shownKeys(1).contains(QStringLiteral("点号")) && pInsp->shownKeys(1).contains(QStringLiteral("对象 X")), "input keys in Chinese",
           pInsp->shownKeys(1).join(QLatin1Char(',')));
    expect(pInsp->shownKeys(2).contains(QStringLiteral("补偿量 X（mm）")), "output keys in Chinese with units", pInsp->shownKeys(2).join(QLatin1Char(',')));
    // 20261011 ZJH 参数不变重放：差异为空
    expect(pInsp->clickReplay(), "replay clicked");
    expect(pInsp->replayOk() && pInsp->changedKeys().isEmpty(), "replay with unchanged params: no diff");
    // 20261011 ZJH 改补偿组（组 1 有补偿量）→ 重放差异点名补偿量；参数表标出改过的键
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.vecOffsetGroups[1] = quartz::align::OffsetEntry{0.01, -0.02, 0.05}; });
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("group"), 1);
    expect(pInsp->clickReplay(), "replay clicked again");
    std::printf("info changed=%s params=%s\n", qPrintable(pInsp->changedKeys().join(QLatin1Char(','))), qPrintable(pInsp->changedParamKeys().join(QLatin1Char(','))));
    expect(pInsp->replayOk() && pInsp->changedKeys().contains(QStringLiteral("offX")), "replay after param change shows the diff");
    expect(pInsp->changedParamKeys().contains(QStringLiteral("group")), "param table marks the changed key");
    // 20261012 ZJH Q7 评审 B-M8：开着 EWMA、在线之后 B 又变了——重放差异里有 biasX，结论说明重放用的是此刻的 B
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.poseBias = quartz::align::Pose{0.004, 0.0, 0.0}; d.ewma.nUpdates = 1; });
    expect(pWsA->clickBack(), "back to the board to run");   // 20261021 ZJH Q17-P4：动作按钮在阶段板上——先回去
    pump(100);
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Compute), "computed with EWMA on");
    expect(pBoard->clickCard(qa::trunk::kCompensate), "reopen the compensate step");   // 20261021 ZJH 再进补偿的节点工作区（检查器露着才每秒刷）
    pump(200);
    pump(1200);   // 20261012 ZJH 检查器每秒看一次胶囊
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.poseBias = quartz::align::Pose{0.006, 0.0, 0.0}; });
    expect(pInsp->clickReplay(), "replay with a changed B");
    expect(pInsp->changedKeys().contains(QStringLiteral("biasX")), "replay diff names biasX", pInsp->changedKeys().join(QLatin1Char(',')));
    expect(pInsp->replayNoteText().contains(QStringLiteral("EWMA")), "replay note explains the EWMA bias", pInsp->replayNoteText());
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("ewmaOn"), false);
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma = qa::AsmEwmaState(); });
    pump(1200);   // 20261012 ZJH 检查器每秒刷一次：等它跟上「关着、没学过」（不然后面那一下会按在还亮着的旧按钮上）
    // 20261011 ZJH Q2a 评审 I3（设计 §3.2）：补偿节点页有补偿量表（基础 / 目标 / 25 组），改一格就写进引擎变量、落盘、记审计
    std::printf("info offsetRows=%d\n", pInsp->offsetRowCount());
    expect(pInsp->offsetRowCount() == 2 + qa::kAsmOffsetGroups, "compensation page lists base, target and 25 groups");
    expect(pInsp->setOffsetCell(2 + 4, 0, 0.125), "edit group 4 X");   // 20261011 ZJH 行：0 基础、1 目标、2 起组 0
    expect(pumpUntil([pRig] { return pRig->pRt->vars().snapshot().offsetGroup(4).dX == 0.125; }, 2000), "group 4 X written to engine variables");
    expect(auditCount(QStringLiteral("补偿量")) >= 1, "offset edit audited");
    expect(!pInsp->setOffsetCell(1, 2, 1.0), "target offset has no angle cell");
    // 20261029 ZJH 审核 A3-2：PLC 刚换了品种、补偿量表还没刷——改格子带的是表上那个品种，运行时拒，品种 2 的补偿表不动
    // 20261102 ZJH 第 2 刀 P2（U1）：换成「表上是换配方之前那份」——带回去的 owner 对不上，运行时拒，这份补偿表不动
    {
        pRig->strOwnerShown = QStringLiteral("assets/旧配方");
        pRig->bOwnerOverride = true;
        pump(1300);   // 20261102 ZJH 检查器每秒刷一次：表记下的是旧那份
        expect(!pInsp->setOffsetCell(2 + 4, 1, 0.5), "an offset edit from a table of the previous recipe is refused");
        expect(pRig->pRt->vars().snapshot().offsetGroup(4).dY == 0.0, "this recipe's table is not written");
        pRig->bOwnerOverride = false;
        pump(1300);
        expect(pRig->pRt->vars().snapshot().offsetGroup(4).dX == 0.125, "the earlier edit stays");
    }
    // 20261012 ZJH Q7-T5（设计 §6、§8）：补偿节点页有「EWMA 偏置」一行与清零——缺省没开；开着学过显示 B 与件数；清零后归零、记审计、按钮灰掉
    expect(pumpUntil([pInsp] { return pInsp->biasText().contains(QStringLiteral("没开")); }, 3000), "EWMA off by default", pInsp->biasText());
    expect(!pInsp->clickClearBias(), "nothing to clear yet: button greyed");
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    pRig->pRt->vars().update([](qa::AsmVarsData& d) {
        d.ewma.poseBias = quartz::align::Pose{0.0125, -0.0075, 0.0};
        d.ewma.nUpdates = 9;
    });
    expect(pumpUntil([pInsp] { return pInsp->biasText().contains(QStringLiteral("12.5")); }, 3000), "inspector shows B in µm", pInsp->biasText());
    expect(pInsp->biasText().contains(QStringLiteral("9 件")), "inspector shows the count", pInsp->biasText());
    expect(!pInsp->biasText().contains(QStringLiteral("没开")), "EWMA on: the line no longer says off", pInsp->biasText());
    // 20261012 ZJH Q7 评审 B-T1：正在补偿量格子里敲数时，EWMA 那一行照样跟着引擎变量刷（补偿量表不刷）
    pRig->pWin->activateWindow();
    expect(pInsp->openOffsetEditor(2 + 3, 1), "open an editor on group 3 Y");
    pump(100);
    expect(QApplication::focusWidget() != nullptr && pInsp->isAncestorOf(QApplication::focusWidget()), "the cell editor has the focus");
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.nUpdates = 10; });
    expect(pumpUntil([pInsp] { return pInsp->biasText().contains(QStringLiteral("10 件")); }, 3000), "EWMA line refreshes while a cell is being edited",
           pInsp->biasText());
    if (QWidget* pFocus = QApplication::focusWidget()) pFocus->clearFocus();   // 20261012 ZJH 收起编辑器
    pump(100);
    // 20261012 ZJH Q7 评审 B-I4：两步清零——第一下只上膛（不清、提示再点一次），第二下才清
    // 20261028 ZJH P3-e 评审：「清零」平时危险语气（红描边），上膛红实心，清完回红描边
    const auto fnClearBiasTone = [pInsp]() -> QString {   // 20261028 ZJH 「清零」那颗按钮此刻的语气属性
        for (QPushButton* pB : pInsp->findChildren<QPushButton*>()) {
            if (pB->text().contains(QStringLiteral("清零"))) return pB->property("tone").toString();   // 20261028 ZJH 平时「清零」、上膛「再点一次清零」
        }
        return QStringLiteral("(none)");   // 20261028 ZJH 没找到
    };
    expect(fnClearBiasTone() == QStringLiteral("danger"), "the clear button carries the danger tone", fnClearBiasTone());
    expect(!pInsp->clickClearBias(), "first click only arms the clear");
    expect(fnClearBiasTone() == QStringLiteral("stop"), "armed: the clear button turns solid red", fnClearBiasTone());
    expect(pInsp->biasNoteText().contains(QStringLiteral("再点一次")), "armed: the note asks for a second click", pInsp->biasNoteText());
    expect(qa::asmEwmaLearned(pRig->pRt->vars().snapshot().ewma), "armed: B not cleared yet");
    expect(pInsp->clickClearBias(), "second click clears");
    expect(fnClearBiasTone() == QStringLiteral("danger"), "cleared: the button is back to the danger outline", fnClearBiasTone());
    expect(!qa::asmEwmaLearned(pRig->pRt->vars().snapshot().ewma), "B cleared in the engine variables");
    expect(auditCount(QStringLiteral("EWMA 偏置")) >= 1, "clear audited");
    expect(pInsp->biasNoteText().contains(QStringLiteral("已清零")), "the note says cleared", pInsp->biasNoteText());
    expect(!pInsp->clickClearBias(), "nothing left to clear: button greyed again");
    expect(pInsp->clearBiasTip().contains(QStringLiteral("没什么可清")), "greyed: the tip says why", pInsp->clearBiasTip());
    // 20261012 ZJH Q7 评审 B-T7：只记了最近一次 E（没学过）——不让清，那一行说最近一次 E
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.bHasLast = true; d.ewma.poseLastE = quartz::align::Pose{0.4, 0.0, 0.0}; });
    expect(pumpUntil([pInsp] { return pInsp->biasText().contains(QStringLiteral("400.0")); }, 3000), "only a last E: the line says it", pInsp->biasText());
    expect(!pInsp->clickClearBias(), "only a last E: nothing to clear");
    // 20261012 ZJH Q7 评审 B-T6：没装配上——那一行与按钮都说清；清零失败——红字说没清成
    {
        AssemblyHooks hNoRt = pRig->asmHooks;
        hNoRt.fnStatus = [](const QString&) { return AsmStatusView(); };   // 20261012 ZJH 没有运行时
        pInsp->setHooks(hNoRt);
        pump(100);
        expect(pInsp->biasText().contains(QStringLiteral("没装配上")), "no runtime: the line says so", pInsp->biasText());
        expect(pInsp->biasNoteText().isEmpty(), "the product no longer matches: the old note is dropped", pInsp->biasNoteText());   // 20261012 ZJH Q7 评审 B-M5
        expect(pInsp->clearBiasTip().contains(QStringLiteral("没装配上")), "no runtime: the tip says why", pInsp->clearBiasTip());
        pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.poseBias = quartz::align::Pose{0.01, 0.0, 0.0}; d.ewma.nUpdates = 2; });
        AssemblyHooks hFail = pRig->asmHooks;
        hFail.fnClearBias = [](const QString&, const QString&, QString* pErr) { if (pErr) *pErr = QStringLiteral("模拟失败"); return false; };
        pInsp->setHooks(hFail);
        pump(100);
        expect(!pInsp->clickClearBias(), "failing clear: first click arms");
        expect(!pInsp->clickClearBias(), "failing clear: second click reports a failure");
        expect(pInsp->biasNoteText().contains(QStringLiteral("没清成")) && pInsp->biasNoteText().contains(QStringLiteral("模拟失败")),
               "failing clear: the note says not cleared and why", pInsp->biasNoteText());
        // 20261012 ZJH Q7 评审 B-M5：内存里清了、只是没存上盘——琥珀色写原因，不说「没清成」
        AssemblyHooks hSaveFail = pRig->asmHooks;
        qa::AsmRuntime* pRtRaw = pRig->pRt.get();
        hSaveFail.fnClearBias = [pRtRaw](const QString&, const QString&, QString* pErr) {
            pRtRaw->vars().update([](qa::AsmVarsData& d) { d.ewma = qa::AsmEwmaState(); });   // 20261012 ZJH 内存里清了
            if (pErr) *pErr = QStringLiteral("落盘失败（模拟）");
            return false;
        };
        pInsp->setHooks(hSaveFail);
        pump(100);
        expect(!pInsp->clickClearBias(), "save-failing clear: first click arms");
        expect(!pInsp->clickClearBias(), "save-failing clear: second click returns false");
        expect(pInsp->biasNoteText().contains(QStringLiteral("落盘失败（模拟）")) && !pInsp->biasNoteText().contains(QStringLiteral("没清成")),
               "cleared but not saved: says why without claiming not cleared", pInsp->biasNoteText());
        // 20261012 ZJH Q7 评审 B-I4：工位忙（动作进行中）——灰着并说原因
        pInsp->setHooks(pRig->asmHooks);
        pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.poseBias = quartz::align::Pose{0.01, 0.0, 0.0}; d.ewma.nUpdates = 2; });
        pRig->bForceBusy = true;
        expect(pumpUntil([pInsp] { return pInsp->clearBiasTip().contains(QStringLiteral("动作进行中")); }, 3000), "busy: greyed and says why",
               pInsp->clearBiasTip());
        expect(!pInsp->clickClearBias(), "busy: cannot clear");
        pRig->bForceBusy = false;
        pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma = qa::AsmEwmaState(); });
    }
    // 20261013 ZJH Q9c 评审 B-M2：上膛之后 PLC 换了品种（检查器还没刷）——第二下带上膛时的品种，运行时拒；
    // 原来带第二下那一刻的品种：新品种没学过，回「已清零」，上膛时那个品种的偏置原样留着
    //（忙那一段刚过、那一行还停在「2 件」：换个件数，等它与按钮都跟上再点）
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma.poseBias = quartz::align::Pose{0.01, 0.0, 0.0}; d.ewma.nUpdates = 5; });
    expect(pumpUntil([pInsp] { return pInsp->biasText().contains(QStringLiteral("5 件")) && !pInsp->clearBiasTip().contains(QStringLiteral("现在点不了")); }, 3000),
           "bias learned again and the clear button is up", pInsp->clearBiasTip());
    // 20261102 ZJH 第 2 刀 P2（U1）：上膛时界面看的是换配方之前那份——第二下带的 owner 对不上，运行时拒
    pRig->strOwnerShown = QStringLiteral("assets/旧配方");
    pRig->bOwnerOverride = true;
    expect(!pInsp->clickClearBias(), "arm the bias clear", pInsp->clearBiasTip());
    expect(pInsp->biasNoteText().contains(QStringLiteral("再点一次")), "armed", pInsp->biasNoteText());
    expect(!pInsp->clickClearBias(), "the second click with the previous recipe's vars is refused", pInsp->biasNoteText());
    expect(pInsp->biasNoteText().contains(QStringLiteral("换过配方")), "the note says the recipe changed", pInsp->biasNoteText());
    pRig->bOwnerOverride = false;
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma = qa::AsmEwmaState(); });
    // 20261012 ZJH Q7 评审 B-T2：换工步，结论清掉
    expect(pBoard->clickCard(qa::trunk::kJudge), "click judge card");
    pump(200);
    expect(pBoard->clickCard(qa::trunk::kCompensate), "back to the compensate card");
    pump(200);
    expect(pInsp->biasNoteText().isEmpty(), "switching nodes clears the note", pInsp->biasNoteText());
    expect(pRig->pWin->width() <= 1600, "window not widened by the EWMA section", QString::number(pRig->pWin->width()));   // 20261012 ZJH Q7 评审 B-T9
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("ewmaOn"), false);   // 20261012 ZJH 后面的步骤照缺省（关）跑
    // 20261011 ZJH Q1 M8：真鼠标点卡片——节点激活排到鼠标事件处理完之后（激活里可能重建卡片，处理函数里不能再碰卡片）
    expect(pWsA->clickBack(), "back to the board for the mouse click");   // 20261021 ZJH Q17-P4：卡片在阶段板上
    pump(100);
    QSignalSpy spy(pBoard, &AsmStageBoard::nodeActivated);
    expect(pBoard->pressCard(qa::trunk::kJudge), "mouse press delivered to the judge card");
    expect(spy.count() == 0, "card activation is queued, not emitted inside the mouse handler");
    pump(200);
    expect(spy.count() == 1, "queued card activation delivered after the handler returned");
    expect(pInsp->node() == qa::trunk::kJudge, "inspector follows the mouse-clicked card");
    return g_nFails == 0 ? 0 : 1;
}

int scenarioSwitch() {
    auto* pRig = new AsmUiRig();   // 20261010 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    expect(pBoard && pBoard->isVisible(), "board visible on assembly station");
    pRig->selectStation(kPlain);
    expect(pBoard && !pBoard->isVisible(), "board hidden on plain station");
    // 20261011 ZJH Q2b：普通（检测）工位调机态 = MERLIC 两栏——工具流程与工作区露面，自由画布藏着，预览条住在工作区里
    expect(pRig->pEditor->toolFlowWidget()->isVisible(), "tool flow shown on plain station");
    expect(pRig->pEditor->workspaceWidget()->isVisible(), "workspace shown on plain station");
    expect(!pRig->pEditor->canvasWidget()->isVisible(), "free canvas hidden on plain station");
    expect(pRig->pEditor->previewWidget()->isVisible() && pRig->pEditor->workspaceWidget()->isAncestorOf(pRig->pEditor->previewWidget()),
           "preview shown inside the workspace on plain station");
    pRig->selectStation(kAsm);
    expect(pBoard && pBoard->isVisible(), "board visible again after switching back");
    expect(!pRig->pEditor->canvasWidget()->isVisible(), "canvas hidden again after switching back");
    expect(!pRig->pEditor->toolFlowWidget()->isVisible() && !pRig->pEditor->workspaceWidget()->isVisible(), "two columns hidden on assembly station");
    // 20261010 ZJH 回生产态：阶段板下屏
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(300);
    expect(pBoard && !pBoard->isVisible(), "board hidden in run mode");
    return g_nFails == 0 ? 0 : 1;
}

int scenarioLock() {
    auto* pRig = new AsmUiRig();   // 20261010 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    // 20261010 ZJH 评审 C1：头节点存的动作是「全流程」（给 IO 触发配的）——不拦的话编辑区试跑会整段跑、真动平台
    QString strSetErr;
    expect(pRig->sol.setParam(kAsm, qa::trunk::kAction, QStringLiteral("action"), static_cast<int>(qa::AsmAction::Full), pRig->registry, &strSetErr),
           "stored action set to full");
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    // 20261010 ZJH 流程清单在编辑区交出去的页签容器第三页（setPanelsDetached），不再是编辑器的子部件
    // 20261104 ZJH S2（设计 §4 P1「左栏」）：宿主接管时清单改住工具流程区（「列表」那一页），不在不上屏的属性页签里了
    FlowListView* pList = pRig->pEditor->toolFlowWidget()->findChild<FlowListView*>();
    expect(pList != nullptr && !pRig->pEditor->propsWidget()->isAncestorOf(pList), "flow list exists in the tool flow area");
    if (!pList) return 1;
    const qsizetype nBefore = pRig->sol.station(kAsm)->flow.nodes.size();
    // 20261010 ZJH 删 / 改名 / 移动 / 停用：都应被拦下，方案不变
    emit pList->deleteRequested(qa::trunk::kRecheck);
    emit pList->moveUpRequested(qa::trunk::kRecheck);
    emit pList->enableToggleRequested(qa::trunk::kAlignSolve, false);
    pump(2200);   // 20261010 ZJH 画布改动停手 1.5 s 才写进方案：多等一会儿
    const qv::StationDef* pSt = pRig->sol.station(kAsm);
    expect(pSt && pSt->flow.nodes.size() == nBefore, "flow node count unchanged after delete request");
    expect(pSt && pSt->flow.node(qa::trunk::kRecheck) != nullptr, "recheck node still in the solution");
    expect(pSt && pSt->flow.node(qa::trunk::kAlignSolve) && pSt->flow.node(qa::trunk::kAlignSolve)->bEnabled, "solve node still enabled");
    QString strTrunkWhy;
    expect(pSt && qa::trunkMatches(pSt->flow, pRig->def, &strTrunkWhy), "trunk still matches the generator");
    // 20261010 ZJH 编辑器顶栏同样交给了运行窗口：按编辑器交出的那个部件取
    auto* pBar = qobject_cast<EditorToolBar*>(pRig->pEditor->toolBarWidget());
    std::printf("info hint=%s\n", qPrintable(pBar ? pBar->hintText() : QString()));
    expect(pBar && pBar->hintText().contains(QStringLiteral("锁定")), "toolbar explains the trunk is locked");
    // 20261010 ZJH 评审 C1：编辑区试跑 / 单跑装配工位一律拦下（说用阶段板的动作按钮），平台不动
    const int nMovesBefore = pRig->pStage->moveCount();   // 20261010 ZJH 平台动过几次
    emit pList->runOnlyNodeRequested(qa::trunk::kLoop);   // 20261010 ZJH 流程清单双击「闭环对位」= 单跑（20261104 ZJH S2：双击改成同画布双击，单跑留在右键「只运行本节点」，发的是同一个信号）
    if (pBar) emit pBar->trialRunClicked();               // 20261010 ZJH 顶栏「试跑一帧」
    pump(1500);
    std::printf("info trialHint=%s moves=%d\n", qPrintable(pBar ? pBar->hintText() : QString()), pRig->pStage->moveCount());
    expect(pRig->pStage->moveCount() == nMovesBefore, "trial run / run-only did not move the stage");
    expect(pBar && pBar->hintText().contains(QStringLiteral("阶段板")), "toolbar points to the stage board for runs");
    // 20261010 ZJH 评审 C1：主干工步没有模板设置（节点设置窗口里也能试跑）——顶栏「模板设置」拦下，不发开窗请求
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    if (pBoard) pBoard->clickCard(qa::trunk::kAlignSolve);    // 20261010 ZJH 选中一个主干工步（按钮亮起来）
    pump(150);
    QSignalSpy spy(pRig->pWin.get(), &RunWindow::nodeSetupRequested);
    QPushButton* pSetupBtn = nullptr;                      // 20261010 ZJH 顶栏「模板设置」
    for (QPushButton* p : pRig->pWin->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("模板设置")) { pSetupBtn = p; break; }
    }
    expect(pSetupBtn != nullptr, "node setup button exists");
    if (pSetupBtn) {
        pSetupBtn->setEnabled(true);   // 20261010 ZJH 与按钮亮着时用户点一下同一条路
        pSetupBtn->click();
    }
    pump(150);
    expect(spy.count() == 0, "node setup is not opened for an assembly trunk step");
    // 20261027 ZJH P2-h4 评审 5：节点设置信号如今本来就不发——改看那一句与页号没动（装配主干拦下了，没切到模板页）
    {
        StatusFooter* pFooter = pRig->pWin->findChild<StatusFooter*>();
        expect(pFooter && pFooter->hintText().contains(QStringLiteral("装配主干工步没有模板设置")) && pRig->pWin->setupPage() == 0,
               "an assembly trunk step is refused with its hint", pFooter ? pFooter->hintText() : QString());
    }
    return g_nFails == 0 ? 0 : 1;
}

int scenarioTable() {
    auto* pRig = new AsmUiRig();   // 20261010 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    expect(pTable->rowCount() == 4, "four rows from the definition");
    expect(pTable->canAddRow() && pTable->canRemoveRow(), "add and remove enabled in the middle of 1-16");
    // 20261014 ZJH Q10b-T6 翻锚点：随动能选了，悬停说明装在哪（联动与应用见 tablemount 场景）
    expect(pTable->followSelectable(0), "follow mount is selectable");
    expect(pTable->followTip(0).contains(QStringLiteral("XY")), "follow mount tip explains the XY carriage");
    // 20261010 ZJH 评审 I2：方案里的当前品种在表摆上之后被换成了品种 2——改表不能把它写回品种 1（20261102 ZJH 第 2 刀：不再切品种，只核改表不动品种表）
    // 20261010 ZJH 换相机 → 停手应用：方案里的表、主干、审计跟上
    expect(pTable->setCamera(1, QStringLiteral("相机3")), "set camera of row 2");
    expect(pTable->pending(), "edit is pending");
    expect(pTable->applyNow(), "valid table applied");
    std::printf("info status=%s\n", qPrintable(pTable->statusText()));
    expect(pRig->nApplied == 1, "apply hook called once");
    qa::AssemblyDef dSol;
    const qv::StationDef* pSt = pRig->sol.station(kAsm);
    expect(pSt && qa::assemblyDefOf(*pSt, &dSol, nullptr) && dSol.vecPositions.size() == 4 && dSol.vecPositions[1].strCamera == QStringLiteral("相机3"),
           "solution table has the new camera");
    expect(dSol.nProduct == 0 && dSol.lstProducts.size() == 2, "table edit leaves the product table alone");
    // 20261010 ZJH 评审 I3：改表重铺之后还停在装配工位上（装配工位不是第一个），阶段板照样在
    pump(200);
    std::printf("info afterApply rail=%s board=%s visible=%d\n", qPrintable(pRig->pWin->currentStation()), qPrintable(pBoard->station()), pBoard->isVisible() ? 1 : 0);
    expect(pRig->pWin->currentStation() == kAsm, "still on the assembly station after the table edit");
    expect(pBoard->isVisible() && pBoard->station() == kAsm, "stage board still shown after the table edit");
    QString strWhy;
    expect(pSt && qa::trunkMatches(pSt->flow, dSol, &strWhy), "trunk regenerated and matches");
    expect(auditCount(QStringLiteral("拍照位置表")) == 1, "one audit line for the position table");
    expect(!pTable->pending(), "nothing pending after apply");
    // 20261010 ZJH 改成不合法（点 1 两个对象）：不应用、说原因、方案不动
    expect(pTable->setRole(0, qa::AsmRole::Object), "set role of row 1 to object");
    expect(!pTable->applyNow(), "invalid table not applied");
    std::printf("info invalid=%s\n", qPrintable(pTable->statusText()));
    expect(!pTable->statusText().isEmpty() && pTable->pending(), "reason shown, edit still pending");
    expect(pRig->nApplied == 1, "hook not called for an invalid table");
    // 20261010 ZJH 改回与方案一致：不重复应用
    expect(pTable->setRole(0, qa::AsmRole::Target), "set role back to target");
    expect(pTable->applyNow(), "table equal to the solution counts as applied");
    expect(pRig->nApplied == 1 && !pTable->pending(), "no second apply for an unchanged table");
    // 20261010 ZJH 边界：加到 16 行「加一行」灰；新行的位置工位按「装配工位·位置名」起名
    expect(pTable->addRow(), "add a row");
    std::printf("info newStation=%s\n", qPrintable(pTable->stationOf(4)));
    expect(pTable->stationOf(4).startsWith(kAsm + QStringLiteral("·")), "new row gets a position station name");
    while (pTable->rowCount() < 16 && pTable->addRow()) {}
    expect(pTable->rowCount() == 16, "sixteen rows");
    expect(!pTable->canAddRow() && !pTable->addRow(), "add disabled at 16 rows");
    // 20261010 ZJH 删到 1 行「删这一行」灰；1 行不是合法的表，不应用
    while (pTable->rowCount() > 1 && pTable->removeRow(pTable->rowCount() - 1)) {}
    expect(pTable->rowCount() == 1, "one row left");
    expect(!pTable->canRemoveRow() && !pTable->removeRow(0), "remove disabled at 1 row");
    expect(!pTable->applyNow(), "a single row is not a valid table");
    expect(pRig->nApplied == 1, "solution untouched by the boundary edits");
    return g_nFails == 0 ? 0 : 1;
}

// 20261014 ZJH Q10b-T6 装配页位置表的安装方式：三项都能选；改一行同一台相机的别的行跟着换；应用进方案；换相机跟那台相机的安装方式
int scenarioTableMount() {
    auto* pRig = new AsmUiRig();   // 20261014 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    expect(pTable->rowCount() == 4, "four rows: target1 object1 (camera 1), target2 object2 (camera 2)");
    expect(pTable->setMount(0, qa::AsmMount::FollowRot), "row 1 set to eye-in-hand");
    expect(pTable->mountOf(1) == qa::AsmMount::FollowRot, "row 2 (same camera) follows");
    expect(pTable->mountOf(2) == qa::AsmMount::Fixed && pTable->mountOf(3) == qa::AsmMount::Fixed, "camera 2 rows untouched");
    expect(pTable->applyNow(), "eye-in-hand table applied", pTable->statusText());
    qa::AssemblyDef dSol;
    const qv::StationDef* pSt = pRig->sol.station(kAsm);
    expect(pSt && qa::assemblyDefOf(*pSt, &dSol, nullptr) && dSol.vecPositions.size() == 4, "solution table read back");
    expect(dSol.vecPositions.size() == 4 && dSol.vecPositions[0].eMount == qa::AsmMount::FollowRot && dSol.vecPositions[1].eMount == qa::AsmMount::FollowRot
               && dSol.vecPositions[2].eMount == qa::AsmMount::Fixed,
           "solution has camera 1 eye-in-hand only");
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH 设了就存截图（位置表展开）
    if (!strShotDir.isEmpty()) {
        pTable->setExpanded(true);
        pump(200);
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q10b-table-mount.png"));   // 20261014 ZJH 装配页位置表：相机1 两行眼在手上
    }
    // 20261014 ZJH 第 3 行换到相机1：跟眼在手上（不然一台相机两种安装，校验会拒）
    expect(pTable->setCamera(2, QStringLiteral("相机1")), "row 3 moved to camera 1");
    expect(pTable->mountOf(2) == qa::AsmMount::FollowRot, "row 3 takes camera 1's mount");
    // 20261014 ZJH Q10b 评审 B-I3：安装下拉不吃没焦点的滚轮（滚一格就把整台相机换掉、停手生效）
    QWidget* pMountCell = pTable->cellWidgetForTest(1, AsmPositionTable::ColMount);
    expect(pMountCell != nullptr, "row 2 mount combo");
    if (pMountCell) wheelOnce(pMountCell, 120);   // 20261014 ZJH 向上滚一格（眼在手上是最后一项，向下滚本来就动不了）
    pump(50);
    expect(pTable->mountOf(1) == qa::AsmMount::FollowRot, "wheel does not change the mount");
    // 20261014 ZJH Q10b 评审 B-I2：相机2（只剩对象2）改随动，再加一行（跟上一行在相机2）——新行也是随动
    expect(pTable->setMount(3, qa::AsmMount::Follow), "row 4 (camera 2) set to follow");
    expect(pTable->addRow(), "add a row");
    expect(pTable->rowCount() == 5 && pTable->mountOf(4) == qa::AsmMount::Follow, "new row takes camera 2's mount");
    return g_nFails == 0 ? 0 : 1;
}

// 20261014 ZJH Q10b-T6 向导第 1 步：拍照位置表有「安装」列（工位级的安装按钮去掉了）；改一行同一台相机的别的行跟着换；换相机跟那台相机；窗口不撑宽
int scenarioWizardMount() {
    auto* pRig = new AsmUiRig();   // 20261014 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261014 ZJH 只用第 1 步（同 scenarioWizardRobotChan 的口径）
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    const int nWidth0 = pRig->pWin->width();   // 20261014 ZJH 进向导前的窗口实宽
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    bool bStationButtons = false;   // 20261014 ZJH 工位级的「随动 / 眼在手上」按钮还在不在
    for (const QPushButton* b : pWiz->findChildren<QPushButton*>()) {
        if (b->text() == qa::mountText(qa::AsmMount::Follow) || b->text() == qa::mountText(qa::AsmMount::FollowRot)) bStationButtons = true;
    }
    expect(!bStationButtons, "no station-level mount buttons");
    expect(pWiz->setPositionCountUi(4), "four positions");
    pump(100);
    expect(pWiz->model().def().vecPositions.size() == 4 && pWiz->model().def().vecPositions.at(1).strCamera == pWiz->model().def().vecPositions.at(0).strCamera,
           "rows 1 and 2 share a camera");
    expect(pWiz->setMountUi(0, qa::AsmMount::FollowRot), "row 1 set to eye-in-hand");
    pump(50);
    expect(pWiz->mountUi(1) == qa::AsmMount::FollowRot, "row 2 combo follows");
    // 20261014 ZJH Q10b 评审 B-M11：远处的行跟着换了要说一声
    expect(pWiz->messageText().contains(QStringLiteral("另 1 个位置")), "message says the other row changed too", pWiz->messageText());
    expect(pWiz->model().def().vecPositions.at(1).eMount == qa::AsmMount::FollowRot, "row 2 draft follows");
    expect(pWiz->mountUi(2) == qa::AsmMount::Fixed, "camera 2 row untouched");
    auto* pCam2 = qobject_cast<QComboBox*>(pWiz->positionCellWidget(2, 1));
    expect(pCam2 != nullptr, "row 3 camera combo");
    if (pCam2) pCam2->setCurrentText(pWiz->model().def().vecPositions.at(0).strCamera);   // 20261014 ZJH 第 3 行挪到相机1
    pump(50);
    expect(pWiz->mountUi(2) == qa::AsmMount::FollowRot, "row 3 takes camera 1's mount");
    expect(pWiz->model().def().vecPositions.at(2).eMount == qa::AsmMount::FollowRot, "row 3 draft takes camera 1's mount");
    pump(200);
    expect(pRig->pWin->width() == nWidth0, "window width unchanged", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q10b-wizard-mount.png"));   // 20261014 ZJH 第 1 步：「安装」列
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q2a-T11 卡槽区：挂 / 改挂法 / 结论 / 忙时拒 / 摘要确认
int scenarioSlot() {
    auto* pRig = new AsmUiRig(true);   // 20261011 ZJH 故意不释放；方案里有位置工位
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    expect(pBoard != nullptr, "stage board exists");
    if (!pBoard) return 1;
    expect(pBoard->slotCards(1).isEmpty() && pBoard->slotCards(4).isEmpty(), "no slots at first");
    expect(pBoard->canAddSlot(1) && pBoard->canAddSlot(4), "plus in stage 1 and 4");
    expect(!pBoard->canAddSlot(2) && !pBoard->canAddSlot(3), "no plus in stage 2 and 3");
    // 20261011 ZJH 工具下拉只列注册表里有的：只给斑点时挂不了二维码；之后还原成注册表全集
    pBoard->setAvailableTools({QStringLiteral("Blob")});
    expect(!pBoard->addSlot(1, QStringLiteral("DataCode")), "a tool missing from the registry is not offered");
    pBoard->setAvailableTools(pRig->registry.typeNames());
    // 20261011 ZJH 评审 I5：贴后质检的位置下拉只列对象位置（复检只拍对象，挂到目标上永远不跑）
    expect(!pBoard->addSlot(4, QStringLiteral("Blob"), QStringLiteral("目标1")), "stage 4 does not offer target positions");
    pBoard->setAvailableTools(pRig->registry.typeNames() + QStringList{QStringLiteral("_")});   // 20261011 ZJH 换一份候选：卡槽区重建，收起刚才展开的编辑行
    // 20261011 ZJH ① 阶段 1 挂二维码：缺省位置对象1、缺省影响回复
    expect(pBoard->addSlot(1, QStringLiteral("DataCode")), "add a code reader to stage 1");
    expect(pumpUntil([&] { return pRig->nAppliedSlots == 1; }, 3000), "slot applied through the hook");
    pump(300);
    qa::AssemblyDef d;
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &d, nullptr) && d.vecSlots.size() == 1, "one slot in the definition");
    if (d.vecSlots.size() != 1) return 1;
    const QString strCode = d.vecSlots.at(0).strName;   // 20261011 ZJH 缺省名 = 工具显示名
    std::printf("info code slot=%s\n", qPrintable(strCode));
    expect(d.vecSlots.at(0).strPosition == QStringLiteral("对象1") && d.vecSlots.at(0).eMode == qa::AsmSlotMode::Affect, "default position and mode");
    const qv::StationDef* pObj1 = pRig->sol.station(kAsm + QStringLiteral("·对象1"));
    expect(pObj1 && pObj1->flow.node(strCode), "node mounted in the position station");
    expect(pBoard->slotCards(1) == QStringList{strCode}, "slot card in stage 1");
    std::printf("info card=%s\n", qPrintable(pBoard->slotCardText(strCode)));
    expect(pBoard->slotCardText(strCode).contains(QStringLiteral("对象1")) && pBoard->slotCardText(strCode).contains(QStringLiteral("影响回复")), "card shows position and mode");
    std::printf("info hint=%s\n", qPrintable(pBoard->hintText()));
    expect(pBoard->hintText().contains(QStringLiteral("图像源.image")) && pBoard->hintText().contains(QStringLiteral("Mark")), "hint names the image and the follow");
    expect(auditCount(QStringLiteral("卡槽表")) == 1, "one audit line for the slot table");
    // 20261011 ZJH ② 阶段 4 挂斑点：缺省只记录 → 记录工位
    expect(pBoard->addSlot(4, QStringLiteral("Blob")), "add a blob to stage 4");
    expect(pumpUntil([&] { return pRig->nAppliedSlots == 2; }, 3000), "second slot applied");
    pump(300);
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &d, nullptr) && d.vecSlots.size() == 2, "two slots");
    if (d.vecSlots.size() != 2) return 1;
    const QString strBlob = d.vecSlots.at(1).strName;
    const QString strRec = qa::recordStationName(kAsm, QStringLiteral("对象1"));
    expect(d.vecSlots.at(1).eMode == qa::AsmSlotMode::Record && pRig->sol.station(strRec) && pRig->sol.station(strRec)->flow.node(strBlob), "record station holds the blob");
    expect(pBoard->slotCards(4) == QStringList{strBlob} && pBoard->slotCardText(strBlob).contains(QStringLiteral("只记录")), "blob card says record only");
    // 20261011 ZJH ③ 改挂法：斑点进位置工位，记录工位删掉
    expect(pBoard->toggleSlotMode(strBlob), "toggle the blob mode");
    expect(pumpUntil([&] { return pRig->nAppliedSlots == 3; }, 3000), "mode change applied");
    pump(300);
    expect(pRig->sol.station(strRec) == nullptr, "record station removed");
    pObj1 = pRig->sol.station(kAsm + QStringLiteral("·对象1"));
    expect(pObj1 && pObj1->flow.node(strBlob), "blob now in the position station");
    expect(pBoard->slotCardText(strBlob).contains(QStringLiteral("影响回复")), "blob card says affect");
    // 20261011 ZJH ④ 位置工位来一条记录（二维码判 NG）→ 卡片写 NG 与原因
    RecordView rv;
    rv.strStation = kAsm + QStringLiteral("·对象1");
    rv.nRunSeq = 1;
    auto pPack = std::make_shared<qv::DisplayPack>();
    qv::NodeBrief b;
    b.strNode = strCode;
    b.status = quartz::abi::ToolStatus::Ok;
    b.bOk = false;
    b.strError = QStringLiteral("读不到码");
    pPack->nodes = {b};
    rv.pDisplay = pPack;
    pRig->pWin->onFlushed(rv.strStation, rv, StationCounters());
    expect(pumpUntil([&] { return pBoard->slotCardStatus(strCode) == QStringLiteral("NG"); }, 2000), "card shows NG");
    expect(pBoard->slotCardText(strCode).contains(QStringLiteral("读不到码")), "card shows the reason");
    // 20261011 ZJH ⑤ 摘：一下只是待确认（3 秒不点作废）；忙时两下也摘不掉、说原因；闲时两下摘掉
    expect(pBoard->pressSlotRemove(strCode) && pBoard->slotRemoveArmed(strCode), "first press arms");
    pump(3300);
    expect(!pBoard->slotRemoveArmed(strCode) && pRig->nAppliedSlots == 3, "disarmed after 3 s, nothing removed");
    pRig->bForceBusy = true;
    expect(pBoard->removeSlot(strCode), "two presses while busy");
    pump(300);
    expect(pBoard->slotCards(1).contains(strCode) && pBoard->hintText().contains(QStringLiteral("动作进行中")), "busy refuses and says why");
    pRig->bForceBusy = false;
    expect(pBoard->removeSlot(strCode), "two presses when idle");
    expect(pumpUntil([&] { return pRig->nAppliedSlots == 4; }, 3000), "removal applied");
    pump(300);
    pObj1 = pRig->sol.station(kAsm + QStringLiteral("·对象1"));
    expect(pBoard->slotCards(1).isEmpty() && pObj1 && !pObj1->flow.node(strCode), "slot removed from board and station");
    // 20261011 ZJH ⑥ 位置工位里的图像源、定位节点与卡槽区节点加结构锁（设计 §6）：清单删 / 停用都拦下、顶栏说原因，方案不动
    pRig->selectStation(kAsm + QStringLiteral("·对象1"));
    FlowListView* pList = pRig->pEditor->toolFlowWidget()->findChild<FlowListView*>();   // 20261104 ZJH S2：清单改住工具流程区
    expect(pList != nullptr && !pRig->pEditor->propsWidget()->isAncestorOf(pList), "flow list exists on the position station");
    if (!pList) return 1;
    const qsizetype nNodes = pObj1 ? pObj1->flow.nodes.size() : 0;   // 20261011 ZJH 删之前的节点数（斑点还挂着：图像源、Mark、拍照阶段、门、斑点）
    emit pList->deleteRequested(QStringLiteral("图像源"));
    emit pList->deleteRequested(strBlob);
    emit pList->enableToggleRequested(QStringLiteral("Mark"), false);
    pump(2200);   // 20261011 ZJH 画布改动停手 1.5 s 才写进方案：多等一会儿
    pObj1 = pRig->sol.station(kAsm + QStringLiteral("·对象1"));
    expect(pObj1 && pObj1->flow.nodes.size() == nNodes && pObj1->flow.node(QStringLiteral("图像源")) && pObj1->flow.node(strBlob), "fixed and slot nodes not deleted");
    expect(pObj1 && pObj1->flow.node(QStringLiteral("Mark")) && pObj1->flow.node(QStringLiteral("Mark"))->bEnabled, "mark still enabled");
    auto* pBar = qobject_cast<EditorToolBar*>(pRig->pEditor->toolBarWidget());
    std::printf("info lockHint=%s\n", qPrintable(pBar ? pBar->hintText() : QString()));
    expect(pBar && pBar->hintText().contains(QStringLiteral("阶段板")), "toolbar says slots are managed on the stage board");
    // 20261011 ZJH 评审（次要 10 升重要）：往锁定的卡槽拉一根线也要拒——多一个前驱会让阶段门失效（「或」汇合）
    auto* pCanvas = qobject_cast<FlowCanvas*>(pRig->pEditor->canvasWidget());
    expect(pCanvas != nullptr, "canvas exists");
    if (!pCanvas) return 1;
    expect(!pCanvas->connectWithBind(QStringLiteral("Mark"), strBlob), "a new wire into a locked slot is refused");
    pump(2200);
    pObj1 = pRig->sol.station(kAsm + QStringLiteral("·对象1"));
    expect(pObj1 && pObj1->flow.predecessors(strBlob).size() == 1, "slot keeps the gate as its only predecessor");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q2a-T11（Q1 M10）拍照位置表两处：忙被拒后改动留着、动作结束后自己生效；删行要再点一次确认
int scenarioTableM10() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    // 20261011 ZJH ① 忙：被拒、改动留着、说「动作进行中」；忙完不用再改，自己生效
    pRig->bForceBusy = true;
    expect(pTable->setCamera(1, QStringLiteral("相机3")), "set camera of row 2");
    expect(!pTable->applyNow(), "apply refused while busy");
    std::printf("info busy=%s\n", qPrintable(pTable->statusText()));
    expect(pTable->pending() && pTable->statusText().contains(QStringLiteral("动作进行中")), "edit kept, status says busy");
    const int nRebuilds = pTable->rebuildCount();   // 20261011 ZJH 评审（次要 9 升重要）：等忙期间不许整表重摆（会关掉正在输入的格子）
    pump(1200);
    expect(pRig->nApplied == 0 && pTable->pending(), "still waiting while busy");
    expect(pTable->rebuildCount() == nRebuilds, "no table rebuild while waiting for the busy action");
    pRig->bForceBusy = false;
    expect(pumpUntil([&] { return pRig->nApplied == 1; }, 4000), "applied by itself once idle");
    pump(300);
    expect(!pTable->pending(), "nothing pending after the retry");
    // 20261011 ZJH ② 删行：按一下只是待确认（按钮变字），3 秒不点作废；连按两下才删
    const int n0 = pTable->rowCount();
    expect(pTable->pressRemove(3), "first press");
    std::printf("info armed=%s\n", qPrintable(pTable->removeButtonText()));
    expect(pTable->rowCount() == n0 && pTable->removeArmed() && pTable->removeButtonText().contains(QStringLiteral("再点一次")), "first press only arms");
    pump(3300);
    expect(!pTable->removeArmed() && !pTable->removeButtonText().contains(QStringLiteral("再点一次")), "disarmed after 3 s");
    expect(pTable->pressRemove(3) && pTable->pressRemove(3), "two presses");
    expect(pTable->rowCount() == n0 - 1, "second press removes the row");
    // 20261011 ZJH 按了一行再按另一行：重新待确认，不删
    expect(pTable->pressRemove(0) && pTable->pressRemove(1), "arm row 1 then press row 2");
    expect(pTable->rowCount() == n0 - 1 && pTable->removeArmed(), "switching rows re-arms instead of removing");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q2b-T6：检测工位调机态的 MERLIC 两栏——格子位置、紧凑五步、反复摆不叠、切装配工位回原样再切回来
int scenarioLayout2b() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QWidget* pFlow = pRig->pEditor->toolFlowWidget();
    QWidget* pWs = pRig->pEditor->workspaceWidget();
    auto* pGrid = qobject_cast<QGridLayout*>(pFlow->parentWidget() ? pFlow->parentWidget()->layout() : nullptr);
    expect(pGrid != nullptr, "panel grid found");
    if (!pGrid) return 1;
    // 20261011 ZJH 某部件在网格里的（行, 列, 跨行, 跨列）；不在 = 全 -1
    auto fnPos = [pGrid](QWidget* w) {
        const int nIdx = w ? pGrid->indexOf(w) : -1;
        int r = -1, c = -1, rs = -1, cs = -1;
        if (nIdx >= 0) pGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);
        return QString::number(r) + QLatin1Char(',') + QString::number(c) + QLatin1Char(',') + QString::number(rs) + QLatin1Char(',') + QString::number(cs);
    };
    auto* pNav = pRig->pWin->findChild<SetupNavigator*>();
    auto* pVerdict = pRig->pWin->findChild<VerdictBlock*>(QStringLiteral("verdictBlock"));
    auto* pChip = pRig->pWin->findChild<VerdictBlock*>(QStringLiteral("verdictChip"));   // 20261021 ZJH Q17-P3：顶栏判定小块
    const QString strNone = QStringLiteral("-1,-1,-1,-1");                                // 20261021 ZJH 不在网格里
    auto fnCheckInspection = [&](const char* szWhen) {
        std::printf("info %s flow=%s lib=%s ws=%s bar=%s nav=%s verdict=%s props=%s\n", szWhen, qPrintable(fnPos(pFlow)), qPrintable(fnPos(pRig->pEditor->toolBoxWidget())),
                    qPrintable(fnPos(pWs)), qPrintable(fnPos(pRig->pEditor->toolBarWidget())), qPrintable(fnPos(pNav)), qPrintable(fnPos(pVerdict)),
                    qPrintable(fnPos(pRig->pEditor->propsWidget())));
        // 20261024 ZJH P2-a3：左栏顶上 2 行是工位列表，工具流程让出 2 行（0–4 → 2–4）
        expect(fnPos(pRig->pWin->setupStationList()) == QStringLiteral("0,0,2,3"), "station list at left top (3 cols, rows 0-1)", fnPos(pRig->pWin->setupStationList()));
        expect(fnPos(pFlow) == QStringLiteral("2,0,3,3"), "tool flow under the station list (3 cols, rows 2-4)", fnPos(pFlow));
        expect(fnPos(pRig->pEditor->toolBoxWidget()) == QStringLiteral("5,0,3,3"), "tool library at left bottom");
        // 20261021 ZJH Q17-P3（设计 R3）：右栏拿掉——顶栏与工作区通到右边；五步、大判定块、属性页签都不在网格里、不露
        // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §3）：左 3 / 中 7 / 右 2——顶栏一行仍通到右边，工作区 7 列，右 2 列是整页右栏
        expect(fnPos(pRig->pEditor->toolBarWidget()) == QStringLiteral("0,3,1,9"), "editor bar spans to the right edge", fnPos(pRig->pEditor->toolBarWidget()));
        expect(fnPos(pWs) == QStringLiteral("1,3,7,7"), "workspace in the middle (7 cols, rows 1-7)", fnPos(pWs));
        SetupSideColumn* pCol = pRig->pWin->setupSideColumn();   // 20261103 ZJH 整页右栏
        expect(pCol && fnPos(pCol) == QStringLiteral("1,10,7,2") && pCol->isVisible(), "side column at the right (2 cols, rows 1-7)", fnPos(pCol));
        ToolWorkspace* pTw = pRig->pEditor->toolWorkspace();     // 20261103 ZJH 工作区（说明栏的主人）
        expect(pCol && pTw && pCol->lowerBlock()->isAncestorOf(pTw->sideTabs()) && !pTw->isAncestorOf(pTw->sideTabs()) && pTw->sideTabs()->isVisible(),
               "the workspace side panel lives in the side column");
        expect(pTw && !pTw->sidePageTitles().isEmpty() && pTw->sidePageTitles().first() == QStringLiteral("最近一次"), "recent runs is the first side page",
               pTw ? pTw->sidePageTitles().join(QLatin1Char(',')) : QString());
        auto* pToggle = pTw ? pTw->findChild<QToolButton*>(QStringLiteral("wsSideToggle")) : nullptr;   // 20261103 ZJH 工作区里的收 / 展开钮
        expect(pToggle && !pToggle->isVisible(), "no collapse button while the side panel is in the side column");
        expect(fnPos(pNav) == strNone && pNav && !pNav->isVisible(), "no step navigator", fnPos(pNav));
        expect(fnPos(pVerdict) == strNone && pVerdict && !pVerdict->isVisible(), "no big verdict block", fnPos(pVerdict));
        expect(fnPos(pRig->pEditor->propsWidget()) == strNone && !pRig->pEditor->propsWidget()->isVisible(), "no right column", fnPos(pRig->pEditor->propsWidget()));
        expect(pChip && pChip->compact() && pChip->isVisible() && pRig->pEditor->toolBarWidget()->isAncestorOf(pChip) && pChip->height() <= 44,
               "verdict chip in the editor bar");
        expect(pFlow->isVisible() && pWs->isVisible() && !pRig->pEditor->canvasWidget()->isVisible(), "two columns shown, free canvas hidden");
        expect(!pRig->pEditor->toolWorkspace()->sidePageTitles().contains(QStringLiteral("检查器")), "no inspector page on an inspection station");   // 20261021 ZJH 变异 G5
    };
    fnCheckInspection("first");
    // 20261021 ZJH Q17-P3：顶栏小块是大判定块的镜像（喂一处、两处一样）
    if (pVerdict && pChip) {
        pVerdict->setVerdict(VerdictBlock::Verdict::Ng, 7, 12345);
        expect(pChip->bigText() == QStringLiteral("NG") && pChip->smallText().contains(QStringLiteral("7")) && pChip->smallText().contains(QStringLiteral("12 ms")),
               "chip mirrors the verdict", pChip->bigText() + QStringLiteral(" | ") + pChip->smallText());
        pVerdict->setIdle();
        // 20261028 ZJH P3-g（设计 §7）：停着的大字从「--」改成「待机」，小字是「启动后显示本件判定」
        expect(pChip->isIdle() && pChip->bigText() == QStringLiteral("待机") && pChip->smallText() == QStringLiteral("启动后显示本件判定"), "chip mirrors stopped",
               pChip->bigText() + QStringLiteral(" | ") + pChip->smallText());
    }
    // 20261021 ZJH Q17-P3：②图集并进「图像源 · 图集」、④上下限总表单开「上下限」——都在工具流程区页签里；翻到上下限就露
    // 20261103 ZJH S1a：「图像源 · 图集」页签去掉——相机区进整页右栏、图集进中间工作区下方（选中图像源时）；上下限仍是页签
    // 20261103 ZJH S1b（设计 §4 P1「左栏页签去掉」）：「配方参数和结果」「上下限」两个页签也去掉——上下限总表进「判定」步骤页、配方参数和结果进「输出」步骤页
    //（步骤条点过去，中间那一格换成它；步骤页的摆法与功能由场景 steppages 钉）。工具流程区只剩「工具流程」一页
    if (auto* pView = qobject_cast<ToolFlowView*>(pFlow)) {
        // 20261104 ZJH S2（设计 §4 P1「左栏」）：只剩一页时页签条藏起，换成「工具流程」标题条 + 「列表 / 画布」两段（宿主接管缺省列表，流程清单就在本区里）
        expect(pView->pageTitles() == QStringList({QStringLiteral("工具流程")}) && !pView->tabsShown() && pView->regionHeader()
                   && pView->regionHeader()->isVisible() && pView->regionHeader()->title() == QStringLiteral("工具流程"),
               "tool flow pages: only the tool flow, no tab bar, a 工具流程 header", pView->pageTitles().join(QLatin1Char(',')));
        expect(pView->flowMode() == ToolFlowMode::List && pView->listView() && pView->listView()->isVisible() && pView->isAncestorOf(pView->listView())
                   && pView->flowModeButton(ToolFlowMode::List) && pView->flowModeButton(ToolFlowMode::List)->isVisible(),
               "tool flow defaults to the flow list, with the list / canvas switch");
        auto* pImageSet = pRig->pWin->findChild<ImageSetPanel*>();
        auto* pLimits = pRig->pWin->findChild<LimitSheetPanel*>();
        QWidget* pExpose = pRig->pEditor->exposePage();   // 20261103 ZJH S1b：配方参数和结果页
        expect(pImageSet && pLimits && pExpose && !pFlow->isAncestorOf(pImageSet) && !pFlow->isAncestorOf(pLimits) && !pFlow->isAncestorOf(pExpose),
               "image set, limit sheet and recipe params / results no longer in the tool flow area");
        expect(pImageSet && pImageSet->isHidden() && fnPos(pImageSet) == strNone, "image set hidden while no image source is selected", pImageSet ? fnPos(pImageSet) : QString());
        expect(!pFlow->isAncestorOf(pRig->pEditor->sourceCameraPanel()), "source cameras no longer in the tool flow pages");
        expect(pLimits && !pLimits->isVisible() && pExpose && !pExpose->isVisible(), "limit sheet and recipe page hidden until their step page is shown");
        expect(!pView->showPage(pLimits), "the limit sheet is not a tool flow page");
        expect(!pView->showPage(pExpose), "the recipe params / results page is not a tool flow page");
        expect(!pView->showPage(pImageSet ? pImageSet->parentWidget() : nullptr), "the image set is not a tool flow page");
        expect(!pView->showPage(nullptr), "unknown page refused");
    }
    const int nItems = pGrid->count();   // 20261011 ZJH 网格项数（反复摆不许叠出多余项）
    // 20261011 ZJH 生产 ⇄ 调机来回两趟：位置不变、项数不变
    for (int i = 0; i < 2; ++i) {
        AppMode::instance().setMode(AppMode::Mode::Run);
        pump(200);
        expect(!pFlow->isVisible() && !pWs->isVisible(), "two columns hidden in run mode");
        pRig->enterSetup();
    }
    fnCheckInspection("after-toggle");
    expect(pGrid->count() == nItems, "no duplicated grid items after re-layout", QString::number(pGrid->count()) + QStringLiteral(" vs ") + QString::number(nItems));
    // 20261011 ZJH 切到装配工位：回原样（五步竖排在左、阶段板在中）；再切回来又是两栏
    // 20261021 ZJH Q17-P4（设计 R4，方案 A）：装配工位也没有右栏——工具库通高在左，顶栏与阶段板 + 追踪通到右边；没有五步、大判定块
    pRig->selectStation(kAsm);
    // 20261024 ZJH P2-a3：装配工位时左栏顶上 2 行也是工位列表，工具库让出 2 行
    expect(fnPos(pRig->pWin->setupStationList()) == QStringLiteral("0,0,2,2"), "station list at left top on assembly station", fnPos(pRig->pWin->setupStationList()));
    expect(fnPos(pRig->pEditor->toolBoxWidget()) == QStringLiteral("2,0,6,2"), "tool library under the station list on assembly station", fnPos(pRig->pEditor->toolBoxWidget()));
    expect(fnPos(pRig->pEditor->toolBarWidget()) == QStringLiteral("0,2,1,10"), "editor bar spans to the right edge on assembly station", fnPos(pRig->pEditor->toolBarWidget()));
    expect(fnPos(pRig->pWin->asmBoard()) == QStringLiteral("1,2,4,10") && fnPos(pRig->pWin->asmTracePanel()) == QStringLiteral("5,2,3,10"),
           "stage board and trace span to the right edge", fnPos(pRig->pWin->asmBoard()) + QStringLiteral(" / ") + fnPos(pRig->pWin->asmTracePanel()));
    expect(fnPos(pNav) == strNone && fnPos(pVerdict) == strNone && fnPos(pRig->pEditor->propsWidget()) == strNone, "no steps, big verdict or right column on assembly station");
    // 20261103 ZJH S1a：装配排法不动——整页右栏不在网格里、不露；说明栏收回工作区（图像右边），「最近一次」藏着、收 / 展开钮回来
    {
        SetupSideColumn* pCol = pRig->pWin->setupSideColumn();
        ToolWorkspace* pTw = pRig->pEditor->toolWorkspace();
        expect(pCol && fnPos(pCol) == strNone && !pCol->isVisible(), "no side column on assembly station", pCol ? fnPos(pCol) : QString());
        expect(pTw && pTw->isAncestorOf(pTw->sideTabs()) && !pTw->sidePageTitles().contains(QStringLiteral("最近一次")),
               "side panel back in the workspace on assembly station, without recent runs", pTw ? pTw->sidePageTitles().join(QLatin1Char(',')) : QString());
        auto* pToggle = pTw ? pTw->findChild<QToolButton*>(QStringLiteral("wsSideToggle")) : nullptr;
        expect(pToggle && !pToggle->isHidden(), "collapse button back on assembly station");
    }
    expect(pChip && pChip->isVisible(), "verdict chip still in the editor bar on assembly station");
    expect(pRig->pWin->asmBoard() && pRig->pWin->asmBoard()->isVisible(), "stage board on assembly station");
    // 20261021 ZJH Q17 评审 A-8 / T13：点卡片进节点工作区；切回检测工位时复位（工作区不留在装配样子）
    expect(pRig->pWin->asmBoard() && pRig->pWin->asmBoard()->clickCard(qa::trunk::kAlignSolve), "click a card on the board");
    pump(200);
    expect(pRig->pWin->asmNodeView() && pRig->pEditor->toolWorkspace()->assemblyMode(), "node workspace opened");
    pRig->selectStation(kPlain);
    fnCheckInspection("back");
    expect(!pRig->pWin->asmNodeView() && !pRig->pEditor->toolWorkspace()->assemblyMode(), "switching to an inspection station resets the node workspace");
    // 20261011 ZJH 预览条一直住在工作区里（只在启动时换父那一次）
    expect(pWs->isAncestorOf(pRig->pEditor->previewWidget()), "preview never leaves the workspace");
    // 20261011 ZJH Q2b 评审 C3 / I8：一个图像源下面挂 12 个吃图工具，选中图像源（后续卡片 12 张），窗口最小尺寸仍不超过台架窗口（1600×900）
    {
        QString strWhy;
        const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
        for (int i = 0; i < 12; ++i) pRig->pEditor->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy, true);   // 20261029 ZJH 并列（扇出）：插入缺省接进链里
        pump(300);
        pRig->pEditor->focusNode(kPlain, strSrc);
        pump(300);
        const QSize szMin = pRig->pWin->centralWidget() ? pRig->pWin->centralWidget()->minimumSizeHint() : QSize();
        std::printf("info fanout minSize=%dx%d\n", szMin.width(), szMin.height());
        // 20261103 ZJH S1a：选中图像源时图集带在工作区下面、右栏上块露着——各块的最小尺寸记一笔（窗口最小尺寸贴着台架窗口时好查是谁撑的）
        auto* pSetMin = pRig->pWin->findChild<ImageSetPanel*>();
        SetupSideColumn* pColMin = pRig->pWin->setupSideColumn();
        const QSize szWs = pWs->minimumSizeHint(), szSet = pSetMin ? pSetMin->minimumSizeHint() : QSize(), szCol = pColMin ? pColMin->minimumSizeHint() : QSize();
        std::printf("info fanout ws=%dx%d imageset=%dx%d sidecol=%dx%d\n", szWs.width(), szWs.height(), szSet.width(), szSet.height(), szCol.width(), szCol.height());
        const QSize szBar = pRig->pEditor->toolBarWidget()->minimumSizeHint(), szFlow = pFlow->minimumSizeHint();          // 20261103 ZJH 顶栏、工具流程
        const QSize szLib = pRig->pEditor->toolBoxWidget()->minimumSizeHint(), szList = pRig->pWin->setupStationList()->minimumSizeHint();   // 20261103 ZJH 工具库、工位列表
        std::printf("info fanout bar=%dx%d flow=%dx%d lib=%dx%d stations=%dx%d\n", szBar.width(), szBar.height(), szFlow.width(), szFlow.height(), szLib.width(), szLib.height(),
                    szList.width(), szList.height());
        expect(szMin.width() <= 1600 && szMin.height() <= 900, "fan-out selection keeps the window minimum within 1600x900",
               QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
    }
    // 20261011 ZJH 设了 QUARTZ_SHOT_DIR 就存一张调机态截图（选中第一个工具；文档 / 人工看效果用，用例本身不依赖）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        // 20261011 ZJH 空工位：用插入入口搭一条「图像源 → 形状匹配 → {卡尺, 斑点} → 判定」再截（与工具库双击同一条路）
        auto* pView = pRig->pEditor->toolFlowView();
        if (pView && pView->shownNodes().size() <= 1) {
            QString strWhy;
            const QString strSrc = pView->shownNodes().isEmpty() ? pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy)
                                                                 : pView->shownNodes().first();
            const QString strShape = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
            const QString strCal = pRig->pEditor->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strShape, &strWhy);
            const QString strBlob = pRig->pEditor->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strShape, &strWhy, true);   // 20261029 ZJH 与卡尺并列
            const QString strJudge = pRig->pEditor->insertTool(QStringLiteral("Judge"), QStringLiteral("判定"), strCal, &strWhy);
            pump(200);
            pRig->pEditor->connectParam(strJudge, QStringLiteral("useNodes"), strCal, QStringLiteral("ok"), &strWhy);
            pRig->pEditor->connectParam(strJudge, QStringLiteral("rule1Left"), strCal, QStringLiteral("value"), &strWhy);
            pRig->pEditor->connectParam(strJudge, QStringLiteral("useNodes"), strBlob, QStringLiteral("ok"), &strWhy);
            pump(200);
            pView->clickNode(strCal);
        } else if (pView && !pView->shownNodes().isEmpty()) {
            pView->clickNode(pView->shownNodes().size() > 1 ? pView->shownNodes().at(1) : pView->shownNodes().first());
        }
        pump(300);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q2b-inspection-setup.png"));
        std::printf("info shot saved\n");
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261103 ZJH S1a 场景 sidecol（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏」）：检测工位调机态的整页右栏——
// 上块随选中的工具露 / 藏（图像源 = 相机区与一行说明 + ⓘ 在这里；别的工具藏起、下块占满）；下块是工作区说明栏整个搬过来、「最近一次」在最前：
// 行数 = 工具数 + 1、简报一换行跟着换、点一行（用例口与表格点击两条路）选中那个工具、点工位判定那一行不选；加工具多一行；
// 切装配工位说明栏回工作区（「最近一次」藏、检查器露），切回来又过来；生产 ⇄ 调机来回格子不变
int scenarioSideColumn() {
    auto* pRig = new AsmUiRig();   // 20261103 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();   // 20261103 ZJH 真编辑器
    QString strWhy;                                  // 20261103 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261103 ZJH 图像源
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy);               // 20261103 ZJH 接在它下面的斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strBlob.isEmpty(), "two tools inserted", strWhy);
    SetupSideColumn* pCol = pRig->pWin->setupSideColumn();   // 20261103 ZJH 整页右栏
    ToolWorkspace* pTw = pEd->toolWorkspace();               // 20261103 ZJH 说明栏的主人
    expect(pCol != nullptr && pTw != nullptr, "side column and workspace exist");
    if (!pCol || !pTw) return g_nFails;
    RecentRunList* pList = pCol->recentList();               // 20261103 ZJH 「最近一次」
    // 20261103 ZJH ① 选中图像源：上块露、标题带工具名、相机区在右栏里看得见；说明收成一行、全文在 ⓘ 的悬停
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    expect(pCol->paramBlock()->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strSrc, "image source selected: params block shows with the tool name",
           pCol->paramHeader()->title());
    SourceCameraPanel* pCams = pEd->sourceCameraPanel();   // 20261103 ZJH 相机区
    // 20261104 ZJH P3a（设计 §4 P3「图像源」）：相机区挪进中间工具面板图上方的卡片——右栏里不再有它，工作区里露着
    expect(pCams && !pCol->isAncestorOf(pCams) && pTw->isAncestorOf(pCams) && pCams->isVisible() && pTw->typeCardsShown(),
           "P3a: the source cameras are cards in the workspace, not in the side column");
    auto* pNote = pCol->findChild<QLabel*>(QStringLiteral("srcNote"));      // 20261103 ZJH 一行说明
    auto* pNoteTip = pCol->findChild<InfoTip*>(QStringLiteral("srcNoteTip"));   // 20261103 ZJH 全文的 ⓘ
    expect(pNote && pNote->isVisible() && !pNote->wordWrap() && pNote->text().contains(kPlain), "a one-line source note", pNote ? pNote->text() : QString());
    expect(pNoteTip && pNoteTip->tip().contains(QStringLiteral("触发")) && pNoteTip->tip().contains(QStringLiteral("设备")), "the full source note is in the hover",
           pNoteTip ? pNoteTip->tip() : QString());
    // 20261103 ZJH ② 选中斑点：上块藏起、下块占满整栏
    // 20261104 ZJH P2a（设计 §4 P2「判定档、专家档进右栏」）：上块不再只在图像源露——选中斑点照样露、标题换成斑点、相机区藏起；
    // 下块排在上块下面、至少露得出页签条 + 几行（上块按内容、最多约占 60%）
    pEd->focusNode(kPlain, strBlob);
    pump(200);
    expect(pCol->paramBlock()->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strBlob && pCams && !pCams->isVisible(),
           "another tool selected: the params block shows that tool and the cameras hide", pCol->paramHeader()->title());
    expect(pCol->lowerBlock()->isVisible() && pCol->lowerBlock()->geometry().top() > pCol->paramBlock()->geometry().bottom()
               && pCol->lowerBlock()->height() >= pCol->lowerBlock()->minimumHeight() && pCol->lowerBlock()->minimumHeight() > 0
               && pCol->paramBlock()->height() <= pCol->height() * 62 / 100,
           "the lower block sits under the params block, keeps its minimum, the params block stays within about 60%",
           QStringLiteral("upper %1 lower %2 / %3 (min %4)").arg(pCol->paramBlock()->height()).arg(pCol->lowerBlock()->height()).arg(pCol->height()).arg(pCol->lowerBlock()->minimumHeight()));
    // 20261103 ZJH ③ 最近一次：说明栏最前、当前就是它；工具数 + 1 行，还没跑；选中的工具那一行亮着
    const int nTools = static_cast<int>(pEd->toolFlowView()->flow().nodes.size());   // 20261103 ZJH 工具数（与流程框同一份流程）
    expect(nTools == 2 && pList->rowCount() == nTools + 1, "recent runs: one row per tool plus the station row", QString::number(pList->rowCount()));
    expect(pList->row(nTools).bStation && pList->row(nTools).strResult == QStringLiteral("还没跑"), "the station row before any run", pList->row(nTools).strResult);
    expect(!pTw->sidePageTitles().isEmpty() && pTw->sidePageTitles().first() == QStringLiteral("最近一次") && pTw->sideTabs()->currentWidget() == pList,
           "recent runs is the first and current side page", pTw->sidePageTitles().join(QLatin1Char(',')));
    expect(pList->isVisible() && pList->table()->isVisible(), "recent runs visible");
    expect(pList->selectedNode() == strBlob, "the selected tool's row is highlighted", pList->selectedNode());
    // 20261103 ZJH ④ 上次的结果换了（与流程框上的状态 / 耗时同一份：编辑器经工具流程的 setBriefs 给）——行跟着换
    qv::NodeBrief bSrc;   // 20261103 ZJH 图像源合格 1.5 ms
    bSrc.strNode = strSrc;
    bSrc.bOk = true;
    bSrc.nUs = 1500;
    qv::NodeBrief bBlob;  // 20261103 ZJH 斑点不合格 2.5 ms
    bBlob.strNode = strBlob;
    bBlob.bOk = false;
    bBlob.nUs = 2500;
    pEd->toolFlowView()->setBriefs({bSrc, bBlob}, true);
    pump(50);
    int nSrcRow = -1;    // 20261103 ZJH 图像源那一行
    int nBlobRow = -1;   // 20261103 ZJH 斑点那一行
    for (int i = 0; i < pList->rowCount(); ++i) {
        if (pList->row(i).strNode == strSrc) nSrcRow = i;
        if (pList->row(i).strNode == strBlob) nBlobRow = i;
    }
    expect(nSrcRow >= 0 && nBlobRow >= 0 && pList->row(nBlobRow).strResult == QStringLiteral("NG") && pList->row(nBlobRow).strTime == QStringLiteral("2.5 ms"),
           "rows follow the briefs", nBlobRow >= 0 ? pList->row(nBlobRow).strResult : QString());
    expect(pList->row(nTools).strResult == QStringLiteral("NG · 1 个工具没过"), "the station row says how many failed", pList->row(nTools).strResult);
    QTableWidgetItem* pCell = nBlobRow >= 0 ? pList->table()->item(nBlobRow, 1) : nullptr;   // 20261103 ZJH 表里那一格
    expect(pCell && pCell->text() == QStringLiteral("NG"), "the table shows the result", pCell ? pCell->text() : QString());
    // 20261103 ZJH ⑤ 点一行 = 选中那个工具（上块跟着露）；点工位判定那一行不选；表格的真点击同一条路
    expect(pList->clickRow(nSrcRow), "click the image source row");
    pump(200);
    expect(pEd->currentNode() == strSrc && pCol->paramBlock()->isVisible() && pList->selectedNode() == strSrc, "clicking a row selects that tool", pEd->currentNode());
    expect(!pList->clickRow(nTools) && pEd->currentNode() == strSrc, "the station row selects nothing");
    emit pList->table()->cellClicked(nBlobRow, 0);   // 20261103 ZJH 鼠标点表格那一格
    pump(200);
    // 20261104 ZJH P2a：上块跟着换成斑点（原来是藏起）
    expect(pEd->currentNode() == strBlob && pCol->paramBlock()->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strBlob,
           "a mouse click on a row selects that tool", pEd->currentNode());
    // 20261103 ZJH ⑥ 加一个工具：多一行
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strBlob, &strWhy);
    pump(300);
    expect(!strCal.isEmpty() && pList->rowCount() == 4, "a new tool adds a row", QString::number(pList->rowCount()));
    // 20261103 ZJH ⑦ 说明栏整个搬过来：快速信息、全部结果在这里（样本只 AI 工具露、检查器只装配工位露）
    expect(pTw->sidePageTitles() == QStringList({QStringLiteral("最近一次"), QStringLiteral("快速信息"), QStringLiteral("全部结果")}), "side pages in the column",
           pTw->sidePageTitles().join(QLatin1Char(',')));
    // 20261103 ZJH ⑧ 切装配工位：说明栏回工作区、「最近一次」藏、检查器露、右栏不露；切回来又过来
    pRig->selectStation(kAsm);
    pump(200);
    expect(pTw->isAncestorOf(pTw->sideTabs()) && !pCol->isVisible() && !pTw->sidePageTitles().contains(QStringLiteral("最近一次"))
               && pTw->sidePageTitles().contains(QStringLiteral("检查器")),
           "assembly station: side panel back in the workspace", pTw->sidePageTitles().join(QLatin1Char(',')));
    pRig->selectStation(kPlain);
    pump(200);
    expect(pCol->isVisible() && pCol->lowerBlock()->isAncestorOf(pTw->sideTabs()) && !pTw->sidePageTitles().isEmpty()
               && pTw->sidePageTitles().first() == QStringLiteral("最近一次") && !pTw->sidePageTitles().contains(QStringLiteral("检查器")),
           "back on the inspection station: side panel in the column again", pTw->sidePageTitles().join(QLatin1Char(',')));
    expect(pList->rowCount() == static_cast<int>(pEd->toolFlowView()->flow().nodes.size()) + 1, "rows still one per tool plus the station row",
           QString::number(pList->rowCount()));
    // 20261103 ZJH ⑨ 生产 ⇄ 调机：右栏藏 / 回到原格子
    auto* pGrid = qobject_cast<QGridLayout*>(pCol->parentWidget() ? pCol->parentWidget()->layout() : nullptr);   // 20261103 ZJH 中央区网格
    auto fnPos = [pGrid](QWidget* w) {   // 20261103 ZJH 某部件在网格里的（行, 列, 跨行, 跨列）；不在 = 全 -1
        const int nIdx = (pGrid && w) ? pGrid->indexOf(w) : -1;
        int r = -1, c = -1, rs = -1, cs = -1;
        if (nIdx >= 0) pGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);
        return QString::number(r) + QLatin1Char(',') + QString::number(c) + QLatin1Char(',') + QString::number(rs) + QLatin1Char(',') + QString::number(cs);
    };
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    expect(!pCol->isVisible(), "side column hidden in run mode");
    pRig->enterSetup();
    expect(pCol->isVisible() && fnPos(pCol) == QStringLiteral("1,10,7,2"), "side column back after a run/setup round trip", fnPos(pCol));
    if (g_nFails == 0) std::printf("PASS sidecol\n");
    return g_nFails;
}

// 20261104 ZJH P2a 场景 sideparams（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏（新）」、§4 P2「判定档、专家档进右栏」，原型 paramsHtml）：
// 整页右栏上块对所有工具露——没选工具露「还没选工具」（不用翻页）；选中卡尺：标题带工具名、工具说明一行（全文悬停）、「未标定」提示选中就看得见
//（下块照旧停在「最近一次」），快速信息页不再重复这两样；判定 / 专家两组、量测值上下限在判定组、现场档不进右栏；名字定宽悬停全名、尾巴写单位；
// 选中图像源：相机区仍在上块、排在说明下面参数组上面；选群组写「群组没有参数」；上块最多约占 60%、长了自己滚；窗口最小尺寸不超过 1600×900
int scenarioSideParams() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();            // 20261104 ZJH 真编辑器
    SetupSideColumn* pCol = pRig->pWin->setupSideColumn();    // 20261104 ZJH 整页右栏
    ToolWorkspace* pTw = pEd->toolWorkspace();                // 20261104 ZJH 工作区（快速信息页的主人）
    SideParamPanel* pPanel = pEd->sideParamPanel();           // 20261104 ZJH 被测：上块的参数面板
    expect(pCol && pTw && pPanel && pCol->paramPanel() == pPanel && pCol->paramBlock()->isAncestorOf(pPanel), "the param panel lives in the side column's upper block");
    if (!pCol || !pTw || !pPanel) return g_nFails;
    pump(100);
    // 20261104 ZJH ① 空工位、没选工具：上块露「还没选工具」、一组参数都没有、标题只写「参数」；下块停在「最近一次」；快速信息页不再重复这一块
    expect(pCol->paramBlock()->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数") && pPanel->emptyShown() && pPanel->emptyState()->isVisible()
               && pPanel->emptyState()->title() == QStringLiteral("还没选工具") && pPanel->groupTitles().isEmpty(),
           "no tool selected: the upper block shows 还没选工具 and no groups", pCol->paramHeader()->title());
    expect(pTw->sideTabs()->currentWidget() == pCol->recentList() && !pTw->emptyState()->isVisibleTo(pTw->sideTabs()),
           "the lower block stays on recent runs; the quick info page does not repeat 还没选工具");
    // 20261104 ZJH ② 插图像源 → 卡尺 → 斑点，选卡尺
    QString strWhy;   // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);           // 20261104 ZJH 卡尺
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strCal, &strWhy);             // 20261104 ZJH 斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strCal.isEmpty() && !strBlob.isEmpty(), "three tools inserted", strWhy);
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(pCol->paramBlock()->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strCal && !pPanel->emptyShown(),
           "caliper selected: the upper block names it", pCol->paramHeader()->title());
    const QStringList lstGroups = pPanel->groupTitles();   // 20261104 ZJH 组标题
    expect(lstGroups.size() >= 2 && lstGroups.value(0) == QStringLiteral("判定") && lstGroups.value(1) == QStringLiteral("专家"), "judge and expert groups in that order",
           lstGroups.join(QLatin1Char(',')));
    const QStringList lstKeys = pPanel->rowKeys();   // 20261104 ZJH 行
    expect(lstKeys.size() >= 4 && lstKeys.value(0) == QStringLiteral("min") && lstKeys.value(1) == QStringLiteral("max") && lstKeys.contains(QStringLiteral("interpolation")),
           "the limits lead the judge group, the expert rows follow", lstKeys.join(QLatin1Char(',')));
    for (const char* sz : {"measureRoi", "sigma", "transition", "mode", "edgeSelect", "method", "imageFrom"}) {   // 20261104 ZJH 现场档（工作区卡片）与连接器不进右栏
        expect(!lstKeys.contains(QString::fromLatin1(sz)), "field tier and connectors stay out of the side column", QString::fromLatin1(sz));
    }
    expect(!lstKeys.contains(QStringLiteral("lockRow")), "rows whose dependency is not met are left out (edge select is not position)");
    expect(pPanel->rowNameText(QStringLiteral("min")) == QStringLiteral("量测值下限") && pPanel->rowTail(QStringLiteral("min")).contains(QStringLiteral("px")),
           "a row names the parameter and shows its unit", pPanel->rowNameText(QStringLiteral("min")) + QStringLiteral(" | ") + pPanel->rowTail(QStringLiteral("min")));
    expect(qobject_cast<QDoubleSpinBox*>(pPanel->rowEditor(QStringLiteral("max"))) && qobject_cast<QComboBox*>(pPanel->rowEditor(QStringLiteral("interpolation")))
               && qobject_cast<QCheckBox*>(pPanel->rowEditor(QStringLiteral("outputProfile"))),
           "numbers, choices and switches get fitting editors");
    // 20261104 ZJH ③ 工具说明：目录里那一句、悬停全文；快速信息页不再写它（同一句不出现两处）
    const QString strHint = ToolCatalog::info(QStringLiteral("Caliper")).strHint;   // 20261104 ZJH 目录里的说明
    auto* pHintLabel = pPanel->findChild<QLabel*>(QStringLiteral("sideToolHint"));   // 20261104 ZJH 说明那一行
    expect(!strHint.isEmpty() && pPanel->hintText() == strHint && pHintLabel && pHintLabel->isVisible() && pHintLabel->toolTip() == strHint,
           "the tool hint is on top, full text in the hover", pPanel->hintText());
    expect(!pTw->infoPlainText().contains(strHint), "the quick info page does not repeat the tool hint", pTw->infoPlainText());
    // 20261104 ZJH ④ 未标定（检测1 没标定，卡尺的量测值是 px）：选中就看得见——下块照旧停在「最近一次」、不用翻页；快速信息页不再露这一条
    auto* pCalibBanner = pPanel->findChild<InlineBanner*>(QStringLiteral("sideCalibHint"));   // 20261104 ZJH 右栏里的那一条
    expect(pPanel->calibHintShown() && pPanel->calibHintText().contains(QStringLiteral("未标定")) && pCalibBanner && pCalibBanner->isVisible()
               && pTw->sideTabs()->currentWidget() == pCol->recentList(),
           "selecting an uncalibrated caliper shows the hint right away, without turning to the quick info page", pPanel->calibHintText());
    expect(pTw->calibHintDue() && !pTw->calibHintShown(), "the quick info page does not repeat the hint (same rule, shown once)");
    QSignalSpy spyCalib(pPanel, &SideParamPanel::calibRequested);   // 20261104 ZJH 「去标定」
    expect(pPanel->clickCalib() && spyCalib.count() == 1, "去标定 asks the host", QString::number(spyCalib.count()));
    // 20261104 ZJH ⑤ 选斑点（没有像素结果的工具）：提示不露；选图像源：一行说明 + ⓘ 在上块、排在说明下面参数组上面
    // 20261104 ZJH P3a：相机区挪进工具面板图上方的卡片（上块里不再重复）；上块下面是「采集」「工位」两组参数行
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    SourceCameraPanel* pCamCards = pEd->sourceCameraPanel();   // 20261104 ZJH P3a：卡片
    expect(pCamCards && !pPanel->isAncestorOf(pCamCards) && pTw->isAncestorOf(pCamCards) && pCamCards->isVisible(), "P3a: the camera cards are in the workspace, not in the upper block");
    QWidget* pCams = pEd->sourcePageWidget();   // 20261104 ZJH P3a：上块里图像源那一块（一行说明 + ⓘ）——下面按它核位置
    expect(pCams && pPanel->isAncestorOf(pCams) && pCams->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strSrc,
           "image source selected: the source note is in the upper block", pCol->paramHeader()->title());
    expect(pPanel->groupTitles() == QStringList({QStringLiteral("采集"), QStringLiteral("工位 · 改了与设备页同一处")})
               && pPanel->rowKeys() == QStringList({QStringLiteral("frameIndex"), QString::fromLatin1(kWsStationTimeoutKey), QStringLiteral("camera")}),
           "P3a: frame index, frame timeout and which camera the source reads are side rows", pPanel->groupTitles().join(QLatin1Char(',')) + QStringLiteral(" | ") + pPanel->rowKeys().join(QLatin1Char(',')));
    QWidget* pRows = nullptr;   // 20261104 ZJH 露着的参数行容器（旧的排着删、已藏）
    for (QWidget* w : pPanel->findChildren<QWidget*>(QStringLiteral("sideRows"))) {
        if (!w->isHidden()) pRows = w;   // 20261104 ZJH 露着的那一个
    }
    const int nCamsY = pCams ? pCams->mapTo(pPanel, QPoint(0, 0)).y() : -1;            // 20261104 ZJH 相机区在面板里的上沿
    const int nHintY = pHintLabel && pHintLabel->isVisible() ? pHintLabel->geometry().top() : -1;   // 20261104 ZJH 说明的上沿（没有说明 = -1）
    std::printf("info source order hint=%d cams=%d rows=%d keys=%s\n", nHintY, nCamsY, pRows ? pRows->geometry().top() : -1, qPrintable(pPanel->rowKeys().join(QLatin1Char(','))));
    // 20261104 ZJH P2 评审第 7 条：原来没说明时 nHintY = -1、这一条恒真——图像源有说明就要求说明露着（就是目录那一句）、相机区在它下面；
    // 没有说明就要求说明行藏着、相机区在露着的各块最上面。两种都要参数行在相机区下面
    const QString strSrcHint = ToolCatalog::info(QStringLiteral("ImageSource")).strHint;   // 20261104 ZJH 目录里图像源的说明
    QWidget* pSrcPage = pCams;   // 20261104 ZJH 相机区所在的那一块（面板竖排里的直接子部件）
    while (pSrcPage && pSrcPage->parentWidget() != pPanel) pSrcPage = pSrcPage->parentWidget();
    int nTopOther = 1 << 30;     // 20261104 ZJH 别的露着的块里最靠上的上沿
    for (QObject* pObj : pPanel->children()) {
        auto* w = qobject_cast<QWidget*>(pObj);   // 20261104 ZJH 面板的直接子部件
        if (w && w != pSrcPage && !w->isHidden() && !w->isWindow()) nTopOther = std::min(nTopOther, w->geometry().top());
    }
    const bool bRowsBelow = !pRows || pRows->geometry().top() > nCamsY;   // 20261104 ZJH 参数行在相机区下面
    if (!strSrcHint.isEmpty()) {   // 20261104 ZJH 图像源有说明：说明露着、相机区在它下面
        expect(nHintY >= 0 && pPanel->hintText() == strSrcHint && nCamsY > nHintY && bRowsBelow, "the cameras sit under the hint and above the parameter groups",
               QStringLiteral("hint=%1 cams=%2").arg(nHintY).arg(nCamsY));
    } else {                       // 20261104 ZJH 没有说明：说明行藏着、相机区在最上
        expect(nHintY < 0 && pPanel->hintText().isEmpty() && pSrcPage && pSrcPage->geometry().top() <= nTopOther && bRowsBelow,
               "no hint: the hint row is hidden and the cameras are on top", QStringLiteral("cams=%1 other=%2").arg(nCamsY).arg(nTopOther));
    }
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(pCams && !pCams->isVisible() && pCamCards && !pCamCards->isVisible() && !pTw->typeCardsShown(), "back on the caliper: the source note and the camera cards hide");
    // 20261104 ZJH ⑥ 上块按内容、最多约占 60%（卡尺的行不多：按内容，比 60% 矮也行）；长了自己滚：滚动区只竖着滚
    expect(pCol->paramBlock()->height() <= pCol->height() * 62 / 100 && pCol->lowerBlock()->height() >= pCol->lowerBlock()->minimumHeight()
               && pCol->paramScroll()->horizontalScrollBarPolicy() == Qt::ScrollBarAlwaysOff,
           "the upper block takes at most about 60% and scrolls vertically", QStringLiteral("%1 / %2").arg(pCol->paramBlock()->height()).arg(pCol->height()));
    // 20261104 ZJH ⑦ 群组：写「群组没有参数」、一组都没有、标题写群组名
    ToolFlowView* pView = pEd->toolFlowView();   // 20261104 ZJH 工具流程
    expect(pEd->groupNodes({strCal, strBlob}, &strWhy), "group the caliper and the blob", strWhy);
    pump(200);
    QString strGroup;   // 20261104 ZJH 新群组的名字
    for (const QString& n : pView->shownNodes()) {
        if (pView->isGroup(n)) strGroup = n;   // 20261104 ZJH 画着的不是工具的那一个
    }
    if (!strGroup.isEmpty()) pView->clickNode(strGroup);   // 20261104 ZJH 点群组
    pump(200);
    expect(!strGroup.isEmpty() && pPanel->model().bGroup && pPanel->groupTitles().isEmpty() && pPanel->noteText().contains(QStringLiteral("群组没有"))
               && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strGroup,
           "a group: 群组没有参数, no groups", strGroup + QStringLiteral(" | ") + pPanel->noteText());
    // 20261104 ZJH P2 评审第 1 条：群组同一个判据（wsCalibHintDue）——群组露着的结果里没有像素单位的：不露
    expect(pTw->model().bGroup && !wsHasPixelResult(pTw->model()) && !pTw->calibHintDue() && !pPanel->calibHintShown(),
           "a group without pixel results: no uncalibrated hint");
    pEd->undoRedo(true);   // 20261104 ZJH 撤销组合
    pump(200);
    // 20261104 ZJH ⑦b P2 评审第 1 条：群组露着像素结果（卡尺的量测值开放成配方结果，群组照露）、工位没标定——右栏露「未标定」、「去标定」点得着（原来群组一律排除）
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(pTw->exposeTab(QStringLiteral("value"), false), "expose the caliper's measured value as a recipe result", pTw->exposeRefusal(QStringLiteral("value"), false));
    pump(200);
    expect(pEd->groupNodes({strCal, strBlob}, &strWhy), "group the caliper and the blob again", strWhy);
    pump(200);
    strGroup.clear();   // 20261104 ZJH 新群组的名字
    for (const QString& n : pView->shownNodes()) {
        if (pView->isGroup(n)) strGroup = n;   // 20261104 ZJH 画着的不是工具的那一个
    }
    if (!strGroup.isEmpty()) pView->clickNode(strGroup);   // 20261104 ZJH 点群组
    pump(200);
    expect(!strGroup.isEmpty() && pPanel->model().bGroup && wsHasPixelResult(pTw->model()) && pTw->calibHintDue() && pPanel->calibHintShown()
               && pPanel->calibHintText().contains(QStringLiteral("未标定")),
           "a group showing a pixel result on an uncalibrated station: the side column shows the hint", pPanel->calibHintText());
    QSignalSpy spyCalibGroup(pPanel, &SideParamPanel::calibRequested);   // 20261104 ZJH 群组上的「去标定」
    expect(pPanel->clickCalib() && spyCalibGroup.count() == 1, "去标定 works on a group too", QString::number(spyCalibGroup.count()));
    pEd->undoRedo(true);   // 20261104 ZJH 撤销组合
    pump(200);
    pEd->undoRedo(true);   // 20261104 ZJH 撤销开放
    pump(200);
    // 20261104 ZJH ⑧ 窗口最小尺寸：选卡尺、选图像源都不超过 1600×900
    for (const QString& strNode : {strCal, strSrc}) {
        pEd->focusNode(kPlain, strNode);
        pump(200);
        const QSize szMin = pRig->pWin->centralWidget() ? pRig->pWin->centralWidget()->minimumSizeHint() : QSize();   // 20261104 ZJH 中央区最小尺寸
        std::printf("info sideparams min=%dx%d col=%dx%d\n", szMin.width(), szMin.height(), pCol->minimumSizeHint().width(), pCol->minimumSizeHint().height());
        expect(szMin.width() <= 1600 && szMin.height() <= 900, "the window minimum stays within 1600x900", QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
    }
    if (g_nFails == 0) std::printf("PASS sideparams\n");
    return g_nFails;
}

// 20261104 ZJH P2a 场景 sideedit：右栏参数行改了就生效——当场写进方案、一步撤销、撤回去右栏跟着（原地改、不重建）；被钳了顶栏说改成多少；
// 改上游（工作区卡片「取边」切到指定位置）依赖它的锁定行露、撤回去藏；右键开放 / 取消开放（尾巴带开放名，与工作区页签同一份）；
// 正在打字的框不被刷新打断（别处撤了一步、框里的字还在），回车才交；换工具右栏跟着换
int scenarioSideEdit() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放：同组合根，活得比编辑器久）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    QString strWhy;                                  // 20261104 ZJH 原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);           // 20261104 ZJH 卡尺
    pump(300);
    expect(!strSrc.isEmpty() && !strCal.isEmpty(), "two tools inserted", strWhy);
    SideParamPanel* pPanel = pEd->sideParamPanel();                          // 20261104 ZJH 被测
    ToolWorkspace* pTw = pEd->toolWorkspace();                               // 20261104 ZJH 工作区（上游卡片）
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());         // 20261104 ZJH 顶栏（钳位提示）
    expect(pPanel && pTw && pBar, "panel, workspace and bar exist");
    if (!pPanel || !pTw || !pBar) return g_nFails;
    pEd->focusNode(kPlain, strCal);
    pump(200);
    // 20261104 ZJH 方案里卡尺某一项此刻的值（没写 = 空）
    auto fnLive = [pRig, strCal](const QString& strKey) {
        const qv::StationDef* pSt = pRig->sol.station(kPlain);
        const qv::FlowNode* pN = pSt ? pSt->flow.node(strCal) : nullptr;
        return pN ? pN->params.value(strKey) : QVariant();
    };
    auto fnSpin = [pPanel](const QString& strKey) { return qobject_cast<QDoubleSpinBox*>(pPanel->rowEditor(strKey)); };   // 20261104 ZJH 某一行的数值框
    // 20261104 ZJH ① 改「量测值上限」= 50：方案里变了、一步撤销、右栏框里是 50、原地改（不重建）
    const QVariant varMax0 = fnLive(QStringLiteral("max"));   // 20261104 ZJH 改之前
    const int nUndo0 = pSession->stack()->index();            // 20261104 ZJH 撤销栈此刻的位置
    const int nRebuild0 = pPanel->rebuildCount();             // 20261104 ZJH 面板重建次数
    expect(pPanel->editRow(QStringLiteral("max"), 50.0), "edit the upper limit in the side column");
    pump(200);
    expect(std::abs(fnLive(QStringLiteral("max")).toDouble() - 50.0) < 1e-9, "the solution has the new upper limit", fnLive(QStringLiteral("max")).toString());
    expect(pSession->stack()->index() == nUndo0 + 1 && pSession->canUndo(), "as one undo step", QString::number(pSession->stack()->index() - nUndo0));
    expect(fnSpin(QStringLiteral("max")) && std::abs(fnSpin(QStringLiteral("max"))->value() - 50.0) < 1e-9 && pPanel->rebuildCount() == nRebuild0,
           "the side row shows it, edited in place", QString::number(pPanel->rebuildCount() - nRebuild0));
    // 20261104 ZJH ② 撤一步：值回去、右栏跟着
    expect(pSession->undo(&strWhy), "undo the upper limit", strWhy);
    pump(200);
    expect(fnLive(QStringLiteral("max")) == varMax0, "undo puts the old value back", fnLive(QStringLiteral("max")).toString());
    expect(fnSpin(QStringLiteral("max")) && std::abs(fnSpin(QStringLiteral("max"))->value() - 1e9) < 1e-3, "the side row follows the undo",
           fnSpin(QStringLiteral("max")) ? QString::number(fnSpin(QStringLiteral("max"))->value()) : QString());
    // 20261104 ZJH ③ 被钳：填 5e9（上限 1e9）→ 方案里是 1e9、顶栏说超出范围改成了多少（与工作区页签同一条路）
    expect(pPanel->editRow(QStringLiteral("max"), 5e9), "type a value beyond the range");
    pump(200);
    expect(std::abs(fnLive(QStringLiteral("max")).toDouble() - 1e9) < 1.0, "the solution clamps it", fnLive(QStringLiteral("max")).toString());
    expect(pBar->hintText().contains(QStringLiteral("超出范围")) && pBar->hintText().contains(QStringLiteral("已改成")), "the bar says what it was changed to", pBar->hintText());
    expect(fnSpin(QStringLiteral("max")) && std::abs(fnSpin(QStringLiteral("max"))->value() - 1e9) < 1e-3, "the side row shows the clamped value");
    expect(pSession->undo(&strWhy), "undo the clamp", strWhy);
    pump(200);
    // 20261104 ZJH ④ 下拉、开关同一条路：插值换成双三次、输出幅值曲线打开，各一步撤销
    const int nUndo1 = pSession->stack()->index();   // 20261104 ZJH 此刻的位置
    expect(pPanel->editRow(QStringLiteral("interpolation"), QStringLiteral("bicubic")) && pPanel->editRow(QStringLiteral("outputProfile"), true), "pick bicubic, switch the profile on");
    pump(200);
    expect(fnLive(QStringLiteral("interpolation")).toString() == QStringLiteral("bicubic") && fnLive(QStringLiteral("outputProfile")).toBool()
               && pSession->stack()->index() == nUndo1 + 2,
           "choice and switch written, one undo step each", QString::number(pSession->stack()->index() - nUndo1));
    expect(pPanel->rowValueText(QStringLiteral("interpolation")) == QStringLiteral("双三次"), "the choice shows the picked item", pPanel->rowValueText(QStringLiteral("interpolation")));
    expect(pSession->undo(&strWhy) && pSession->undo(&strWhy), "undo both", strWhy);
    pump(200);
    // 20261104 ZJH ⑤ 改上游：工作区卡片「取边」切到指定位置 → 右栏露出锁定那几行（专家组、规格顺序）；撤回去又藏
    expect(!pPanel->rowKeys().contains(QStringLiteral("lockRow")), "lock rows hidden before");
    expect(pTw->setParam(QStringLiteral("edgeSelect"), QStringLiteral("position")), "pick position on the workspace card");
    pump(200);
    const QStringList lstKeysLock = pPanel->rowKeys();   // 20261104 ZJH 此刻的行
    const qsizetype nLockAt = lstKeysLock.indexOf(QStringLiteral("lockRow"));   // 20261104 ZJH 锁定点行的位置
    expect(nLockAt > lstKeysLock.indexOf(QStringLiteral("interpolation")) && lstKeysLock.value(nLockAt + 1) == QStringLiteral("lockCol") && lstKeysLock.contains(QStringLiteral("lockTol")),
           "the upstream change shows the dependent lock rows in spec order", lstKeysLock.join(QLatin1Char(',')));
    expect(pSession->undo(&strWhy), "undo the edge select", strWhy);
    pump(200);
    expect(!pPanel->rowKeys().contains(QStringLiteral("lockRow")), "undo hides them again", pPanel->rowKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ⑥ 右键开放 / 取消开放（与工作区页签同一份菜单与判定）
    expect(pPanel->rowMenuTexts(QStringLiteral("max")).contains(QStringLiteral("设为配方参数")), "the row menu offers to expose it", pPanel->rowMenuTexts(QStringLiteral("max")).join(QLatin1Char('|')));
    expect(pPanel->exposeRow(QStringLiteral("max")), "expose the upper limit");
    pump(200);
    const QString strExposed = pTw->tabExposedName(QStringLiteral("max"), true);   // 20261104 ZJH 工作区页签上的开放名（开放了的一律露成页签）
    expect(!strExposed.isEmpty() && pPanel->rowTail(QStringLiteral("max")).contains(strExposed) && pPanel->rowMenuTexts(QStringLiteral("max")).value(0).startsWith(QStringLiteral("取消开放")),
           "the row carries the exposed name, the menu offers to unexpose", pPanel->rowTail(QStringLiteral("max")) + QStringLiteral(" | ") + strExposed);
    expect(pPanel->unexposeRow(QStringLiteral("max")), "unexpose it");
    pump(200);
    expect(pTw->tabExposedName(QStringLiteral("max"), true).isEmpty() && !pPanel->rowTail(QStringLiteral("max")).contains(strExposed), "the exposed name is gone",
           pPanel->rowTail(QStringLiteral("max")));
    // 20261104 ZJH ⑦ 正在打字不被刷新打断：先改上限 70（交了），再在「量测值下限」里敲 12 不回车；别处撤一步（上限回去，右栏刷新）——下限框里的 12 还在；回车才交
    expect(pPanel->editRow(QStringLiteral("max"), 70.0), "upper limit 70");
    pump(200);
    QDoubleSpinBox* pMin = fnSpin(QStringLiteral("min"));   // 20261104 ZJH 下限框
    expect(pMin && giveFocus(pRig->pWin.get(), pMin), "the lower limit box has the focus");
    if (!pMin) return g_nFails;
    typeIntoSpin(pMin, QStringLiteral("12"), false);   // 20261104 ZJH 敲 12，不回车
    pump(50);
    expect(pMin->cleanText() == QStringLiteral("12") && pMin->hasFocus(), "12 typed, not committed", pMin->cleanText());
    expect(pSession->undo(&strWhy), "undo the upper limit while typing", strWhy);
    pump(200);
    expect(fnSpin(QStringLiteral("max")) && std::abs(fnSpin(QStringLiteral("max"))->value() - 1e9) < 1e-3, "the side column refreshed (upper limit back)");
    expect(fnSpin(QStringLiteral("min")) == pMin && pMin->cleanText() == QStringLiteral("12") && pMin->hasFocus(), "the box being typed in is left alone", pMin->cleanText());
    QKeyEvent evRet(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);   // 20261104 ZJH 回车
    QCoreApplication::sendEvent(pMin, &evRet);
    pump(200);
    expect(std::abs(fnLive(QStringLiteral("min")).toDouble() - 12.0) < 1e-9, "Return commits the lower limit", fnLive(QStringLiteral("min")).toString());
    // 20261104 ZJH ⑧ 换工具：右栏跟着换（图像源没有卡尺的行）
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    expect(!pPanel->rowKeys().contains(QStringLiteral("min")) && pPanel->model().strNode == strSrc, "another tool: the side column follows", pPanel->rowKeys().join(QLatin1Char(',')));
    if (g_nFails == 0) std::printf("PASS sideedit\n");
    return g_nFails;
}

void s1bExpectMinSize(AsmUiRig* pRig, const char* szWhat);   // 20261104 ZJH P2b：窗口最小尺寸的核对（定义在下面 S1b 那一段）

// 20261104 ZJH P2b：卡尺此刻该上卡的键——现场档、依赖链此刻满足、不是连接器（输入图）；可编辑的按规格顺序在前，区域 / 按钮在后（同 buildWorkspace）
QStringList p2bWantCards(AsmUiRig* pRig, const QString& strNode) {
    const qv::StationDef* pSt = pRig->sol.station(kPlain);                     // 20261104 ZJH 方案里的工位
    const qv::FlowNode* pN = pSt ? pSt->flow.node(strNode) : nullptr;          // 20261104 ZJH 方案里的这个工具
    if (!pN) return {};                                                        // 20261104 ZJH 不在
    const QVector<quartz::abi::ParamSpec> vecSpecs = pRig->registry.paramSpecs(pN->strType);   // 20261104 ZJH 规格
    quartz::abi::ParamSet filled = pN->params;                                         // 20261104 ZJH 有效值（没写的取缺省）
    for (const quartz::abi::ParamSpec& s : vecSpecs) {
        if (!filled.contains(s.strKey)) filled.set(s.strKey, s.varDefault);
    }
    QStringList lstEdit, lstTrain;   // 20261104 ZJH 可编辑的、区域 / 按钮
    for (const quartz::abi::ParamSpec& s : vecSpecs) {
        if (s.tier != quartz::abi::ParamTier::Field || s.strKey == QStringLiteral("imageFrom") || !wsParamVisible(s, vecSpecs, filled)) continue;   // 20261104 ZJH 不是现场档 / 连接器 / 此刻藏着
        (s.type == quartz::abi::ParamType::Roi || s.type == quartz::abi::ParamType::Button ? lstTrain : lstEdit) << s.strKey;
    }
    return lstEdit + lstTrain;   // 20261104 ZJH 交回
}

// 20261104 ZJH P2b 场景 fieldcards（设计 2026-11-03-quartz-field-layout-design §4 P2，原型工具页）：检测工位调机态的工具页——
//   卡尺选中：「+」不露；卡片 = 输入图卡 + 现场档此刻露着的全部参数（不封顶三个），判定 / 专家档不上卡；标题条一句「← 接在「图像源」后面」；
//   改上游（找边方法）当场多 / 少卡；读数 = 结果那几项、带单位；卡片右键「加到卡片上」（判定档上限加成卡、能收起）、读数右键「加一项读数」；
//   列表 ⇄ 画布：后续卡片行、放置区、触发页签、输出端口条只在画布时露，两种看法窗口最小尺寸都不超过 1600×900；
//   判定 / 输出步骤页开着右栏上块写「这一步没有工具参数」、点回工具恢复；图像源「工位的第一个工具」、图像读数是能点的小签；
//   装配工位节点工作区照旧（「+」露、不按检测排法），回检测工位又按检测排法
int scenarioFieldCards() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();            // 20261104 ZJH 真编辑器
    ToolWorkspace* pTw = pEd->toolWorkspace();                // 20261104 ZJH 被测：工具页
    ToolFlowView* pView = pEd->toolFlowView();                // 20261104 ZJH 左栏工具流程（列表 / 画布）
    SetupSideColumn* pCol = pRig->pWin->setupSideColumn();    // 20261104 ZJH 整页右栏
    StepBar* pSteps = pRig->pWin->stepBar();                  // 20261104 ZJH 步骤条
    expect(pTw && pView && pCol && pSteps, "workspace, tool flow, side column and step bar exist");
    if (!pTw || !pView || !pCol || !pSteps) return g_nFails;
    QString strWhy;   // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);           // 20261104 ZJH 卡尺
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strCal, &strWhy);             // 20261104 ZJH 斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strCal.isEmpty() && !strBlob.isEmpty(), "three tools inserted", strWhy);
    pEd->focusNode(kPlain, strCal);
    pump(200);
    // 20261104 ZJH ① 检测排法开着，「+」不露
    expect(pTw->fieldLayout() && !pTw->addButtonsShown(), "inspection layout: the + buttons are gone");
    // 20261104 ZJH ② 卡片 = 输入图卡 + 现场档此刻露着的全部（规格顺序，区域在后），多于三个；判定 / 专家不上卡
    QStringList lstWant = p2bWantCards(pRig, strCal);   // 20261104 ZJH 期望
    QStringList lstCards = pTw->cardKeys();             // 20261104 ZJH 此刻的卡
    std::printf("info fieldcards cards=%s want=%s\n", qPrintable(lstCards.join(QLatin1Char(','))), qPrintable(lstWant.join(QLatin1Char(','))));
    expect(lstCards.value(0) == QStringLiteral("imageFrom") && lstCards.mid(1) == lstWant && lstWant.size() > kWsBasicParams,
           "the caliper's cards = the input image card + every shown field-tier param", lstCards.join(QLatin1Char(',')));
    for (const char* sz : {"min", "max", "interpolation", "outputProfile"}) {
        expect(!lstCards.contains(QString::fromLatin1(sz)), "judge / expert params are not cards (they are in the side column)", QString::fromLatin1(sz));
    }
    // 20261104 ZJH ③ 标题条那一句；输入图卡写读哪张、下拉列得出能读的图
    expect(pTw->inputLineText() == QStringLiteral("← 接在「") + strSrc + QStringLiteral("」后面") && !pTw->inputLineWarn(), "the title says where the input comes from",
           pTw->inputLineText());
    expect(pTw->imageCardText(QStringLiteral("imageFrom")).startsWith(strSrc) && !pTw->imageCardChoices(QStringLiteral("imageFrom")).isEmpty(),
           "the input image card names its source and lists readable images", pTw->imageCardText(QStringLiteral("imageFrom")));
    expect(pTw->inputMenuTexts().contains(QStringLiteral("连接自…")), "clicking the title line offers connect from", pTw->inputMenuTexts().join(QLatin1Char('|')));
    // 20261104 ZJH ③b 卡片角标「方案 / 配方」照 wsScopeOf（与模型同一份：输入图随方案、参数随配方；不分层的方案都不标）
    for (const QString& strKey : {QStringLiteral("imageFrom"), QStringLiteral("mode")}) {
        const WsParamTab* pTab = nullptr;   // 20261104 ZJH 模型里这一张
        for (const WsParamTab& t : pTw->model().vecParams) {
            if (t.strKey == strKey) pTab = &t;
        }
        QWidget* pCardW = nullptr;          // 20261104 ZJH 露着的那张卡
        for (QWidget* w : pTw->findChildren<QWidget*>(QStringLiteral("param:") + strKey)) {
            if (!w->isHidden()) pCardW = w;
        }
        QLabel* pTag = pCardW ? pCardW->findChild<QLabel*>(QStringLiteral("wsScopeTag")) : nullptr;   // 20261104 ZJH 角标
        const QString strWantTag = !pTab ? QStringLiteral("?") : pTab->eScope == WsScope::Solution ? QStringLiteral("方案") : pTab->eScope == WsScope::Recipe ? QStringLiteral("配方") : QString();
        expect(pTab && pCardW && (strWantTag.isEmpty() ? pTag == nullptr : (pTag && pTag->text() == strWantTag)), "a card's scope tag follows wsScopeOf", strKey + QStringLiteral(": ") + strWantTag);
    }
    // 20261104 ZJH ④ 改上游：找边方法换一档——卡片当场跟着多 / 少；换回来复原
    const qv::FlowNode* pNCal = pRig->sol.station(kPlain)->flow.node(strCal);   // 20261104 ZJH 方案里的卡尺
    QString strMethod = pNCal ? pNCal->params.value(QStringLiteral("method")).toString() : QString();   // 20261104 ZJH 此刻的找边方法
    if (strMethod.isEmpty()) strMethod = QStringLiteral("threshold");                                       // 20261104 ZJH 没写 = 规格缺省（阈值）
    const QString strOther = strMethod == QStringLiteral("auto") ? QStringLiteral("threshold") : QStringLiteral("auto");   // 20261104 ZJH 另一档
    expect(pTw->setParam(QStringLiteral("method"), strOther), "switch the edge method on its card", strOther);
    pump(200);
    lstWant = p2bWantCards(pRig, strCal);
    lstCards = pTw->cardKeys();
    const bool bThr = strOther == QStringLiteral("threshold");   // 20261104 ZJH 换到了阈值档
    expect(lstCards.mid(1) == lstWant && lstCards.contains(QStringLiteral("sigma")) == bThr && lstCards.contains(QStringLiteral("minSnr")) == !bThr,
           "cards follow the dependency at once", lstCards.join(QLatin1Char(',')));
    expect(pTw->setParam(QStringLiteral("method"), strMethod), "switch it back");
    pump(200);
    expect(pTw->cardKeys().mid(1) == p2bWantCards(pRig, strCal) && pTw->cardKeys().contains(QStringLiteral("sigma")) == !bThr, "and back", pTw->cardKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ⑤ 图下读数：结果页签那几项（前四项），数值读数带单位、值同模型（没试跑 = 「—」）
    const QStringList lstRead = pTw->readoutFields();   // 20261104 ZJH 读数
    expect(!lstRead.isEmpty() && lstRead == pTw->resultTabFields() && lstRead.size() <= kWsBasicResults, "readouts = the first result tabs", lstRead.join(QLatin1Char(',')));
    const WsResultTab* pValueTab = nullptr;   // 20261104 ZJH 量测值那一项的模型
    for (const WsResultTab& r : pTw->model().vecResults) {
        if (r.strField == QStringLiteral("value")) pValueTab = &r;
    }
    expect(pValueTab && pTw->readoutText(QStringLiteral("value")).startsWith(wsReadoutText(*pValueTab) + QStringLiteral(" | "))
               && pTw->readoutText(QStringLiteral("value")).endsWith(QStringLiteral(" px")) && !pTw->readoutNg(QStringLiteral("value")),
           "the measured value readout shows its value and unit", pTw->readoutText(QStringLiteral("value")));
    // 20261104 ZJH ⑥ 「+」退役后的新入口：卡片右键「加到卡片上」列判定 / 专家档（名 + 此刻的值），加上限成卡（同原「+」那条路）、右键能收起
    expect(pTw->cardMenuTexts(QStringLiteral("mode")).contains(QStringLiteral("加到卡片上")), "a card's menu offers 加到卡片上",
           pTw->cardMenuTexts(QStringLiteral("mode")).join(QLatin1Char('|')));
    expect(pTw->addCardMenuTexts().join(QLatin1Char('|')).contains(QStringLiteral("量测值上限")), "the add-card list has the judge-tier upper limit",
           pTw->addCardMenuTexts().join(QLatin1Char('|')));
    expect(pTw->addParamTab(QStringLiteral("max")), "add the upper limit as a card");
    pump(200);
    expect(pTw->cardKeys().contains(QStringLiteral("max")) && pTw->cardMenuTexts(QStringLiteral("max")).contains(QStringLiteral("收起这个页签")), "it is a card and can be collapsed",
           pTw->cardKeys().join(QLatin1Char(',')));
    expect(pTw->collapseTab(QStringLiteral("max"), true), "collapse it");
    pump(200);
    expect(!pTw->cardKeys().contains(QStringLiteral("max")), "collapsed", pTw->cardKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ⑦ 读数右键：结果页签那一份（连接至、设上下限）+ 「加一项读数」
    const QStringList lstReadMenu = pTw->readoutMenuTexts(QStringLiteral("value"));   // 20261104 ZJH 量测值读数的右键
    expect(lstReadMenu.contains(QStringLiteral("连接至…")) && lstReadMenu.contains(QStringLiteral("设上下限…")) && lstReadMenu.contains(QStringLiteral("加一项读数"))
               && !pTw->addReadoutMenuTexts().isEmpty(),
           "a readout's menu keeps connect / limits and offers 加一项读数", lstReadMenu.join(QLatin1Char('|')));
    // 20261104 ZJH ⑧ 列表 ⇄ 画布：缺省列表——后续卡片行、放置区、触发页签、输出端口条藏；画布露；窗口最小尺寸两种都不超过 1600×900
    QWidget* pDrop = pTw->findChild<QWidget*>(QStringLiteral("wsDrop"));        // 20261104 ZJH 放置区
    QWidget* pSuccRow = pTw->findChild<QWidget*>(QStringLiteral("wsSuccRow"));  // 20261104 ZJH 后续卡片行
    QWidget* pTrigIn = pTw->findChild<QWidget*>(QStringLiteral("wsTrigIn"));    // 20261104 ZJH 输入触发页签
    expect(pDrop && pSuccRow && pTrigIn, "wiring parts exist");
    if (!pDrop || !pSuccRow || !pTrigIn) return g_nFails;
    // 20261104 ZJH P2 评审第 2 条：设计只让列表模式藏输出端口条、下游卡片、放置区——输入 / 输出触发页签照露（触发连接在列表模式下也能改）
    expect(pView->flowMode() == ToolFlowMode::List && !pTw->canvasMode() && !pTw->wiringShown() && !pDrop->isVisible() && !pSuccRow->isVisible()
               && pTrigIn->isVisible() && pTw->triggerTabsShown(),
           "list view: no succ cards, port strip or drop zone; the trigger tabs stay");
    s1bExpectMinSize(pRig, "list view keeps the window minimum within 1600x900");
    pView->flowModeButton(ToolFlowMode::Canvas)->click();   // 20261104 ZJH 点「画布」（与人点同一颗）
    pump(200);
    expect(pTw->canvasMode() && pTw->wiringShown() && pDrop->isVisible() && pSuccRow->isVisible() && pTrigIn->isVisible() && !pTw->addButtonsShown(),
           "canvas view: the wiring is back, the + buttons stay gone");
    s1bExpectMinSize(pRig, "canvas view keeps the window minimum within 1600x900");
    pView->flowModeButton(ToolFlowMode::List)->click();     // 20261104 ZJH 点回「列表」
    pump(200);
    expect(!pTw->wiringShown() && !pDrop->isVisible(), "back to the list: hidden again");
    // 20261104 ZJH ⑧b P2 评审第 2 条：有输入图又有触发的工具（另插一个斑点并在图像源下面，再在列表模式下用「触发器」页签加一条：等卡尺跑完）——
    // 列表模式下标题那一句只说输入图，触发连接要看得见（触发卡片 + 「触发器」页签）、改得了（页签菜单：加 / 断开）；读数据的前序卡片照设计藏（标题那一句已说接在谁后面）
    const QString strBlob2 = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy, true);   // 20261104 ZJH 并列分支：图像源下面
    pump(300);
    expect(!strBlob2.isEmpty(), "insert a second blob under the image source", strWhy);
    pEd->focusNode(kPlain, strBlob2);
    pump(200);
    expect(pTw->triggerTabsShown() && pTw->triggerInMenuTexts().contains(QStringLiteral("加触发：等它跑完")), "list view: the trigger tab offers to add a trigger",
           pTw->triggerInMenuTexts().join(QLatin1Char('|')));
    expect(pTw->addTriggerFrom(strCal), "add a trigger from the caliper (the trigger tab's add menu)");
    pump(300);
    bool bTrigIn = false;   // 20261104 ZJH 模型里第二个斑点由卡尺触发
    for (const WsCard& c : pTw->model().vecTrigIn) bTrigIn = bTrigIn || c.strNode == strCal;
    QWidget* pTrigCard = nullptr;    // 20261104 ZJH 露着的「卡尺」触发卡片
    bool bDataPredShown = false;     // 20261104 ZJH 有没有露着的数据前序卡片
    for (QWidget* w : pTw->findChildren<QWidget*>()) {
        if (!w->objectName().startsWith(QStringLiteral("pred:")) || w->isHidden() || !w->isVisible()) continue;   // 20261104 ZJH 只看露着的前序 / 输入触发卡片
        if (w->property("wsTrigger").toBool() && w->objectName().startsWith(QStringLiteral("pred:") + strCal + QLatin1Char(':'))) pTrigCard = w;
        if (!w->property("wsTrigger").toBool()) bDataPredShown = true;
    }
    expect(bTrigIn && pTw->inputLineText() == QStringLiteral("← 接在「") + strSrc + QStringLiteral("」后面"), "the blob reads the source image and runs after the caliper",
           pTw->inputLineText());
    expect(pTrigCard && !bDataPredShown && pTrigIn->isVisible(), "list view: the trigger card and the trigger tab show, data cards stay hidden");
    const QStringList lstTrigMenu = pTw->triggerInMenuTexts();   // 20261104 ZJH 「触发器」页签的右键菜单
    expect(lstTrigMenu.contains(QStringLiteral("断开触发「") + strCal + QStringLiteral("」")) && lstTrigMenu.contains(QStringLiteral("加触发：等它跑完")),
           "list view: the trigger tab menu can disconnect and add", lstTrigMenu.join(QLatin1Char('|')));
    pView->flowModeButton(ToolFlowMode::Canvas)->click();   // 20261104 ZJH 画布：数据前序卡片也露
    pump(200);
    bDataPredShown = false;
    for (QWidget* w : pTw->findChildren<QWidget*>()) {
        if (w->objectName().startsWith(QStringLiteral("pred:")) && w->isVisible() && !w->property("wsTrigger").toBool()) bDataPredShown = true;
    }
    expect(bDataPredShown, "canvas view: the data card shows too");
    pView->flowModeButton(ToolFlowMode::List)->click();     // 20261104 ZJH 回「列表」
    pump(200);
    pEd->undoRedo(true);   // 20261104 ZJH 撤销加触发
    pump(300);
    pEd->undoRedo(true);   // 20261104 ZJH 撤销插第二个斑点
    pump(300);
    expect(pEd->toolFlowView()->flow().node(strBlob2) == nullptr, "the second blob is undone", strBlob2);
    pEd->focusNode(kPlain, strCal);                         // 20261104 ZJH 回卡尺（后面几步照旧按卡尺）
    pump(200);
    // 20261104 ZJH ⑨ 判定 / 输出步骤页开着：右栏上块写一句、参数面板藏、标题只写「参数」；点回工具恢复
    SideParamPanel* pPanel = pEd->sideParamPanel();   // 20261104 ZJH 右栏参数面板
    expect(pSteps->clickStep(InspectStep::Judge), "click judge");
    pump(200);
    expect(pCol->stepNote().contains(QStringLiteral("没有工具参数")) && pPanel && !pPanel->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数"),
           "judge page: the side column says it has no tool parameters", pCol->stepNote());
    expect(pSteps->clickStep(InspectStep::Output), "click output");
    pump(200);
    expect(pCol->stepNote() == QStringLiteral("这一步没有工具参数。") && !pPanel->isVisible(), "output page: the same", pCol->stepNote());
    expect(pView->clickNode(strCal), "click the caliper in the tool flow");
    pump(200);
    expect(pCol->stepNote().isEmpty() && pPanel->isVisible() && pCol->paramHeader()->title() == QStringLiteral("参数 · ") + strCal, "back on the workspace: the caliper's parameters again",
           pCol->paramHeader()->title());
    // 20261104 ZJH ⑩ 图像源：没有连接器 = 「工位的第一个工具」；图像读数是能点的小签（点了让预览条显示那张）
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    expect(pTw->inputLineText() == QStringLiteral("工位的第一个工具"), "the image source is the first tool", pTw->inputLineText());
    QSignalSpy spyImg(pTw, &ToolWorkspace::resultImageRequested);   // 20261104 ZJH 点图像小签发的信号
    expect(pTw->readoutFields().contains(QStringLiteral("image")) && pTw->clickReadoutImage(QStringLiteral("image")) && spyImg.count() == 1
               && spyImg.at(0).at(0).toString() == strSrc && spyImg.at(0).at(1).toString() == QStringLiteral("image"),
           "the image readout is a chip that asks the preview to show it", pTw->readoutFields().join(QLatin1Char(',')));
    // 20261104 ZJH ⑩b P2 评审第 6 条：没有卡片的工具（判定：规则都在右栏、连接收在标题那一句）——卡片行露一行次要色提示，右键那里就是「加到卡片上」；
    // 有卡片的工具不露
    const QString strJudge = pEd->insertTool(QStringLiteral("Judge"), QStringLiteral("判定"), strBlob, &strWhy);   // 20261104 ZJH 判定
    pump(300);
    expect(!strJudge.isEmpty(), "insert a judge", strWhy);
    pEd->focusNode(kPlain, strJudge);
    pump(200);
    // 20261104 ZJH P3d（设计 §4 P3「判定」：选中判定工具开判定页）：选中判定先摆判定页，它的工具页（卡片行、读数、连接那一句……）从标题条「工具页」进——功能一个不少
    JudgeStepPage* pJudgePage = pRig->pWin->judgeStepPage();   // 20261104 ZJH 判定步骤页
    expect(pJudgePage && pRig->pWin->shownStepPage() == pJudgePage && pJudgePage->toolPageButton() && pJudgePage->toolPageButton()->isVisible(),
           "selecting a judge opens the judge page with a tool page button");
    if (pJudgePage && pJudgePage->toolPageButton()) pJudgePage->toolPageButton()->click();   // 20261104 ZJH 与人点同一条路
    pump(200);
    expect(pRig->pWin->shownStepPage() == nullptr && pTw->isVisible() && pEd->currentNode() == strJudge, "the tool page button shows the judge's workspace");
    QLabel* pCardsHint = nullptr;   // 20261104 ZJH 露着的那一行提示
    for (QLabel* l : pTw->findChildren<QLabel*>(QStringLiteral("wsCardsHint"))) {
        if (!l->isHidden()) pCardsHint = l;
    }
    QWidget* pCardsRow = pTw->findChild<QWidget*>(QStringLiteral("wsCards"));   // 20261104 ZJH 卡片行
    expect(pTw->cardKeys().isEmpty() && pTw->cardsHintText().contains(QStringLiteral("右栏")) && pTw->cardsHintText().contains(QStringLiteral("右键")),
           "a tool without cards says its parameters are in the side column and how to add one", pTw->cardsHintText());
    expect(pCardsHint && pCardsHint->isVisible() && pCardsRow && pCardsRow->isAncestorOf(pCardsHint) && pCardsHint->contextMenuPolicy() == Qt::NoContextMenu
               && pTw->blankCardsMenuTexts().contains(QStringLiteral("加到卡片上")) && !pTw->addCardMenuTexts().isEmpty(),
           "right-clicking the hint is right-clicking the card row: 加到卡片上 with the judge's rules", pTw->blankCardsMenuTexts().join(QLatin1Char('|')));
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(pTw->cardsHintText().isEmpty() && !pTw->cardKeys().isEmpty(), "a tool with cards has no hint", pTw->cardsHintText());
    pEd->undoRedo(true);   // 20261104 ZJH 撤销插判定
    pump(300);
    // 20261104 ZJH ⑪ 装配工位：节点工作区照旧（「+」露、不按检测排法、没有卡片行与读数）；回检测工位又按检测排法
    pRig->selectStation(kAsm);
    pump(300);
    expect(!pTw->fieldLayout(), "assembly station: not the inspection layout");
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();   // 20261104 ZJH 阶段板
    expect(pBoard && pBoard->clickCard(qa::trunk::kCapTarget), "open a node workspace from the board");
    pump(300);
    expect(pTw->assemblyMode() && !pTw->fieldLayout() && pTw->addButtonsShown() && pTw->cardKeys().isEmpty() && pTw->readoutFields().isEmpty() && pTw->inputLineText().isEmpty(),
           "the assembly node workspace keeps the old look (+ shown)", pTw->paramTabKeys().join(QLatin1Char(',')));
    expect(pTw->clickBack(), "back to the board");
    pump(200);
    pRig->selectStation(kPlain);
    pump(300);
    expect(pTw->fieldLayout() && !pTw->addButtonsShown(), "back on the inspection station: inspection layout again");
    if (g_nFails == 0) std::printf("PASS fieldcards\n");
    return g_nFails;
}

// 20261103 ZJH S1a 场景 imageset：图集不在左栏页签里了——选中图像源时摆在中间工作区下方。
// 20261104 ZJH P3a（设计 §4 P3「图集收成图下一条可展开的带」）：选中图像源时图下露一条（张数 · 目录 · 展开钮），缺省收起、工作区占满 (1,3,7,7)；
// 点展开：整块图集面板（选目录、模拟运行、对比表）摆在工作区下方 (6,3,2,7)、工作区让成 (1,3,5,7)；再点收起还回去；收起 / 展开不进撤销栈。
// 选中别的工具那一条藏起；生产 ⇄ 调机来回、反复选不叠格子；展开着照样不超台架窗口；装配工位不露
int scenarioImageSetBand() {
    auto* pRig = new AsmUiRig();   // 20261103 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH P3a：方案会话的撤销栈（看收起 / 展开不进栈；故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();   // 20261103 ZJH 真编辑器
    QString strWhy;                                  // 20261103 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261103 ZJH 图像源
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy);               // 20261103 ZJH 斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strBlob.isEmpty(), "two tools inserted", strWhy);
    QWidget* pWs = pEd->workspaceWidget();                    // 20261103 ZJH 工作区
    auto* pSet = pRig->pWin->findChild<ImageSetPanel*>();     // 20261103 ZJH 图集
    ImageSetStrip* pStrip = pRig->pWin->imageSetStrip();      // 20261104 ZJH P3a：图下那一条
    auto* pGrid = qobject_cast<QGridLayout*>(pWs && pWs->parentWidget() ? pWs->parentWidget()->layout() : nullptr);   // 20261103 ZJH 中央区网格
    expect(pSet != nullptr && pGrid != nullptr && pStrip != nullptr, "image set, strip and panel grid found");
    if (!pSet || !pGrid || !pStrip) return g_nFails;
    auto fnPos = [pGrid](QWidget* w) {   // 20261103 ZJH 某部件在网格里的（行, 列, 跨行, 跨列）；不在 = 全 -1
        const int nIdx = w ? pGrid->indexOf(w) : -1;
        int r = -1, c = -1, rs = -1, cs = -1;
        if (nIdx >= 0) pGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);
        return QString::number(r) + QLatin1Char(',') + QString::number(c) + QLatin1Char(',') + QString::number(rs) + QLatin1Char(',') + QString::number(cs);
    };
    const QString strNone = QStringLiteral("-1,-1,-1,-1");   // 20261103 ZJH 不在网格里
    auto fnButton = [pSet](const QString& strText) -> QPushButton* {   // 20261103 ZJH 图集上按字找按钮
        for (QPushButton* p : pSet->findChildren<QPushButton*>()) {
            if (p->text() == strText) return p;
        }
        return nullptr;
    };
    auto fnMinOk = [pRig](const char* szWhat) {   // 20261104 ZJH 窗口最小尺寸不超台架窗口
        const QSize szMin = pRig->pWin->centralWidget() ? pRig->pWin->centralWidget()->minimumSizeHint() : QSize();
        std::printf("info imageset %s minSize=%dx%d\n", szWhat, szMin.width(), szMin.height());
        return szMin.width() <= 1600 && szMin.height() <= 900;
    };
    // 20261103 ZJH ① 选斑点：图下那一条与图集都不露、不在网格；工作区 7 行
    pEd->focusNode(kPlain, strBlob);
    pump(200);
    expect(!pStrip->isVisible() && !pSet->isVisible() && fnPos(pSet) == strNone && fnPos(pWs) == QStringLiteral("1,3,7,7"), "another tool selected: no strip, no band",
           fnPos(pSet) + QStringLiteral(" / ") + fnPos(pWs));
    const int nItems = pGrid->count();   // 20261103 ZJH 此刻网格项数（反复摆不许叠）
    const int nUndo0 = pSession->stack()->index();   // 20261104 ZJH 撤销栈此刻的位置
    // 20261104 ZJH ② 选图像源：图下一条露在工作区里（收起）——张数 · 目录 · 展开钮；工作区占满 7 行、图集面板摘着
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    expect(pStrip->isVisible() && pWs->isAncestorOf(pStrip) && !pStrip->expanded() && !pSet->isVisible() && fnPos(pSet) == strNone && fnPos(pWs) == QStringLiteral("1,3,7,7"),
           "image source selected: a collapsed strip under the image, the workspace takes the cell", fnPos(pSet) + QStringLiteral(" / ") + fnPos(pWs));
    auto* pToggle = pStrip->findChild<QToolButton*>(QStringLiteral("imageSetStripToggle"));   // 20261104 ZJH 展开 / 收起钮
    expect(pToggle && pToggle->isVisible() && pToggle->text() == QStringLiteral("展开对比表") && !pStrip->infoText().isEmpty(), "the strip says what it holds and offers to expand",
           pStrip->infoText());
    // 20261104 ZJH 张数 · 目录跟着图集：载入一个有两张图的目录（临时目录）
    {
        const QString strDir = pRig->tmp.path() + QStringLiteral("/imageset");   // 20261104 ZJH 临时图集目录
        QDir().mkpath(strDir);
        for (const QString& strName : {QStringLiteral("OK_a.png"), QStringLiteral("b.png")}) {   // 20261104 ZJH 一张带原判定、一张不带
            QImage img(8, 8, QImage::Format_Grayscale8);
            img.fill(128);
            img.save(strDir + QLatin1Char('/') + strName);
        }
        expect(pSet->loadDirectory(strDir), "load a two-image folder");
        expect(pStrip->infoText().contains(QStringLiteral("2 张图")) && pStrip->infoText().contains(QStringLiteral("1 张带原判定")) && pStrip->infoText().contains(QStringLiteral("imageset")),
               "the strip follows the loaded folder", pStrip->infoText());
    }
    expect(fnMinOk("collapsed"), "collapsed strip keeps the window minimum within 1600x900");
    expect(pWs->isAncestorOf(pEd->previewWidget()), "preview never leaves the workspace");
    // 20261104 ZJH ③ 点展开：图集面板在工作区下面 2 行、工作区让成 5 行；选目录 / 模拟运行 / 对比表都在；钮换「收起」；不进撤销栈
    pStrip->clickToggle();
    pump(200);
    expect(pRig->pWin->imageSetOpen() && pStrip->expanded() && pStrip->isVisible() && pSet->isVisible() && fnPos(pSet) == QStringLiteral("6,3,2,7")
               && fnPos(pWs) == QStringLiteral("1,3,5,7") && pWs->isVisible(),
           "expanded: the band sits under the workspace", fnPos(pSet) + QStringLiteral(" / ") + fnPos(pWs));
    expect(pToggle && pToggle->text() == QStringLiteral("收起"), "the toggle now says collapse", pToggle ? pToggle->text() : QString());
    QPushButton* pPick = fnButton(QStringLiteral("选目录…"));   // 20261103 ZJH 选目录
    QPushButton* pRun = fnButton(QStringLiteral("模拟运行"));    // 20261103 ZJH 模拟运行
    expect(pPick && pPick->isVisible() && pRun && pRun->isVisible(), "pick folder and simulate run are on the band");
    expect(pSet->findChild<QTableWidget*>() != nullptr && pSet->findChild<QTableWidget*>()->rowCount() == 2, "the compare table lists the folder");
    expect(pSession->stack()->index() == nUndo0, "expand / collapse is not an undo step", QString::number(pSession->stack()->index() - nUndo0));
    expect(fnMinOk("expanded"), "expanded band keeps the window minimum within 1600x900");
    // 20261103 ZJH ④ 生产 ⇄ 调机来回：展开着回来还是展开着、原格子
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    expect(!pSet->isVisible() && fnPos(pSet) == strNone, "image set hidden in run mode", fnPos(pSet));
    pRig->enterSetup();
    expect(pSet->isVisible() && fnPos(pSet) == QStringLiteral("6,3,2,7") && fnPos(pWs) == QStringLiteral("1,3,5,7") && pStrip->isVisible(),
           "image set band back after a run/setup round trip", fnPos(pSet) + QStringLiteral(" / ") + fnPos(pWs));
    // 20261104 ZJH ⑤ 再点收起：图集面板摘下藏起、工作区回 7 行；仍不进撤销栈
    pStrip->clickToggle();
    pump(200);
    expect(!pRig->pWin->imageSetOpen() && !pStrip->expanded() && pStrip->isVisible() && !pSet->isVisible() && fnPos(pSet) == strNone && fnPos(pWs) == QStringLiteral("1,3,7,7"),
           "collapsed again: the workspace takes the cell back", fnPos(pSet) + QStringLiteral(" / ") + fnPos(pWs));
    expect(pSession->stack()->index() == nUndo0, "collapsing is not an undo step either");
    // 20261103 ZJH ⑥ 再选斑点：那一条藏起；来回选不叠格子
    pEd->focusNode(kPlain, strBlob);
    pump(200);
    expect(!pStrip->isVisible() && !pSet->isVisible() && fnPos(pSet) == strNone && fnPos(pWs) == QStringLiteral("1,3,7,7"), "back to another tool: strip gone, workspace takes the rows",
           fnPos(pSet) + QStringLiteral(" / ") + fnPos(pWs));
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    pStrip->clickToggle();   // 20261104 ZJH 展开着换走再换回来
    pump(200);
    pEd->focusNode(kPlain, strBlob);
    pump(200);
    expect(!pStrip->isVisible() && !pSet->isVisible() && fnPos(pSet) == strNone && fnPos(pWs) == QStringLiteral("1,3,7,7"), "expanded then another tool: band and strip gone");
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    expect(pStrip->isVisible() && pSet->isVisible() && fnPos(pSet) == QStringLiteral("6,3,2,7"), "back on the image source: still expanded (UI state kept)", fnPos(pSet));
    pEd->focusNode(kPlain, strBlob);
    pump(200);
    expect(pGrid->count() == nItems, "no duplicated grid items after switching back and forth", QString::number(pGrid->count()) + QStringLiteral(" vs ") + QString::number(nItems));
    // 20261103 ZJH ⑦ 切装配工位：图集带与那一条都不露（装配排法不动）
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    pRig->selectStation(kAsm);
    pump(200);
    expect(!pSet->isVisible() && fnPos(pSet) == strNone && !pStrip->isVisible(), "no image set band or strip on the assembly station", fnPos(pSet));
    if (g_nFails == 0) std::printf("PASS imageset\n");
    return g_nFails;
}

// 20261104 ZJH P3a 场景 srccards（设计 2026-11-03-quartz-field-layout-design §4 P3「图像源」，原型 sourcePage / paramsHtml）：选中图像源——
// 中间工具面板图上方是图像源专用卡片（来源三段 / 相机 / 曝光 / 增益 / 触发 / 转灰度 / 像素当量），通用卡片行让位，右栏不再有相机区；
// 右栏「采集」「工位 · 改了与设备页同一处」两组：帧序号、等帧超时（单位 ms、没有开放菜单）、图像源读；
// 点「硬触发」：方案触发改、一步撤销；右栏等帧超时填 1500：方案超时改、一步撤销；来源切「图片文件夹」：方案改、一步撤销，
// 相机 / 曝光 / 增益三张卡灰、悬停说「来源是图片文件夹」，触发不灰，路径卡露（选目录）、右栏换成帧率；路径框回车、转灰度点关都写方案；
// 撤销回相机来源、卡片不灰；来源卡右键有开放菜单；选斑点专用卡片藏起、通用卡片回来；窗口最小尺寸不超 1600×900
int scenarioSourceCards() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->sol.station(kPlain)->lstCameras = {QStringLiteral("相机1"), QStringLiteral("相机2")};   // 20261104 ZJH 检测工位接两台相机（方案相机段里有）
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    SourceCameraHooks hooks;   // 20261104 ZJH 改触发 / 等帧超时走组合根那一跳（无头：不重装）
    hooks.fnSetStationTrigger = [pRig](const QString& strSt, qv::TriggerMode mode, QString* pWhy) {
        return quartz::app::setStationTriggerOnLine(&pRig->sol, strSt, mode, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    hooks.fnSetStationTimeout = [pRig](const QString& strSt, int nMs, QString* pWhy) {
        return quartz::app::setStationTimeoutOnLine(&pRig->sol, strSt, nMs, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    pEd->setSourceCameraHooks(hooks);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;   // 20261104 ZJH 插工具 / 撤销的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy);               // 20261104 ZJH 斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strBlob.isEmpty(), "two tools inserted", strWhy);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    ToolWorkspace* pTw = pEd->toolWorkspace();              // 20261104 ZJH 工作区
    SourceCameraPanel* pCards = pEd->sourceCameraPanel();   // 20261104 ZJH 图像源卡片
    SideParamPanel* pSide = pEd->sideParamPanel();          // 20261104 ZJH 右栏参数面板
    SetupSideColumn* pCol = pRig->pWin->setupSideColumn();  // 20261104 ZJH 整页右栏
    expect(pTw && pCards && pSide && pCol, "workspace, cards, side panel and column exist");
    if (!pTw || !pCards || !pSide || !pCol) return g_nFails;
    const auto fnLive = [pRig, strSrc](const QString& strKey) {   // 20261104 ZJH 方案里图像源的参数
        const qv::FlowNode* pN = pRig->sol.station(kPlain)->flow.node(strSrc);
        return pN ? pN->params.value(strKey) : QVariant();
    };
    // 20261104 ZJH ① 卡片齐、在工作区图上方露着；通用卡片行让位；右栏里没有相机区
    const QStringList lstCamKeys{QStringLiteral("source"), QStringLiteral("camera"), QStringLiteral("exposure"), QStringLiteral("gain"),
                                 QStringLiteral("trigger"), QStringLiteral("toGray"), QStringLiteral("pixel")};
    expect(pTw->isAncestorOf(pCards) && pCards->isVisible() && pTw->typeCardsShown() && pTw->cardKeys().isEmpty() && pCards->cardKeys() == lstCamKeys,
           "image source selected: the source cards in order, the generic card row gives way", pCards->cardKeys().join(QLatin1Char(',')));
    expect(!pCol->isAncestorOf(pCards) && pCol->findChild<QDoubleSpinBox*>(QStringLiteral("srcExposure:相机1")) == nullptr && pCol->findChild<QComboBox*>(QStringLiteral("srcCamera")) == nullptr,
           "no camera area repeated in the side column");
    QWidget* pPreview = pEd->previewWidget();   // 20261104 ZJH 图（预览条）
    expect(pPreview && pCards->mapTo(pTw, QPoint(0, 0)).y() < pPreview->mapTo(pTw, QPoint(0, 0)).y(), "the cards sit above the image");
    expect(!pCards->cardOff(QStringLiteral("camera")) && !pCards->cardOff(QStringLiteral("exposure")) && !pCards->cardOff(QStringLiteral("gain")), "camera source: no card greyed");
    auto* pCamCombo = pCards->findChild<QComboBox*>(QStringLiteral("srcCamera"));   // 20261104 ZJH 「相机」卡
    expect(pCamCombo && pCamCombo->count() == 2 && pCards->chosenCamera() == QStringLiteral("相机1") && pCards->findChild<QPushButton*>(QStringLiteral("srcCalib")),
           "the camera card lists the station cameras, the pixel card has 去标定", pCards->chosenCamera());
    expect(pCards->cardMenuTexts(QStringLiteral("source")).contains(QStringLiteral("设为配方参数")), "the source card has the expose menu",
           pCards->cardMenuTexts(QStringLiteral("source")).join(QLatin1Char('|')));
    {
        const QSize szMin = pRig->pWin->centralWidget() ? pRig->pWin->centralWidget()->minimumSizeHint() : QSize();   // 20261104 ZJH 窗口最小尺寸
        std::printf("info srccards minSize=%dx%d cards=%dx%d\n", szMin.width(), szMin.height(), pCards->minimumSizeHint().width(), pCards->minimumSizeHint().height());
        expect(szMin.width() <= 1600 && szMin.height() <= 900, "source cards keep the window minimum within 1600x900",
               QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
    }
    // 20261104 ZJH ② 右栏：采集（帧序号：相机来源）、工位（等帧超时、图像源读）；等帧超时带 ms、没有开放菜单
    expect(pSide->groupTitles() == QStringList({QStringLiteral("采集"), QStringLiteral("工位 · 改了与设备页同一处")})
               && pSide->rowKeys() == QStringList({QStringLiteral("frameIndex"), QString::fromLatin1(kWsStationTimeoutKey), QStringLiteral("camera")}),
           "side rows: frame index, frame timeout, which camera", pSide->groupTitles().join(QLatin1Char(',')) + QStringLiteral(" | ") + pSide->rowKeys().join(QLatin1Char(',')));
    expect(pSide->rowTail(QString::fromLatin1(kWsStationTimeoutKey)).contains(QStringLiteral("ms")) && pSide->rowValueText(QString::fromLatin1(kWsStationTimeoutKey)) == QStringLiteral("500")
               && pSide->rowMenuTexts(QString::fromLatin1(kWsStationTimeoutKey)).isEmpty() && !pSide->exposeRow(QString::fromLatin1(kWsStationTimeoutKey)),
           "the timeout row shows 500 ms and has no expose menu", pSide->rowTail(QString::fromLatin1(kWsStationTimeoutKey)) + QStringLiteral(" | ") + pSide->rowValueText(QString::fromLatin1(kWsStationTimeoutKey)));
    // 20261104 ZJH ③ 触发：点「硬触发」——方案改、一步撤销；撤销回软触发、卡片跟上
    int nIdx = pSession->stack()->index();   // 20261104 ZJH 改之前撤销栈在哪
    expect(pCards->chooseTrigger(qv::TriggerMode::Hardware), "click hardware trigger");
    pump(200);
    expect(pRig->sol.station(kPlain)->trigger == qv::TriggerMode::Hardware && pSession->stack()->index() == nIdx + 1 && pSession->undoText().contains(QStringLiteral("触发")),
           "the trigger is written in one undo step", pSession->undoText());
    expect(pSession->undo(&strWhy), "undo the trigger", strWhy);
    pEd->refreshParams();
    pump(200);
    auto* pSoft = pCards->card(QStringLiteral("trigger")) ? pCards->card(QStringLiteral("trigger"))->findChild<QToolButton*>(QStringLiteral("srcTrigger:") + QString::number(static_cast<int>(qv::TriggerMode::Software))) : nullptr;
    expect(pRig->sol.station(kPlain)->trigger == qv::TriggerMode::Software && pSoft && pSoft->isChecked(), "undo: software trigger back on the card");
    // 20261104 ZJH ④ 等帧超时：右栏填 1500——方案改、一步撤销；撤销回 500
    nIdx = pSession->stack()->index();
    expect(pSide->editRow(QString::fromLatin1(kWsStationTimeoutKey), 1500), "type 1500 into the timeout row");
    pump(200);
    expect(pRig->sol.station(kPlain)->nTriggerTimeoutMs == 1500 && pSession->stack()->index() == nIdx + 1 && pSession->undoText().contains(QStringLiteral("等帧超时")),
           "the timeout is written in one undo step", QString::number(pRig->sol.station(kPlain)->nTriggerTimeoutMs) + QStringLiteral(" | ") + pSession->undoText());
    expect(pSide->rowValueText(QString::fromLatin1(kWsStationTimeoutKey)) == QStringLiteral("1500"), "the timeout row shows the new value", pSide->rowValueText(QString::fromLatin1(kWsStationTimeoutKey)));
    expect(pSession->undo(&strWhy), "undo the timeout", strWhy);
    pEd->refreshParams();
    pump(200);
    expect(pRig->sol.station(kPlain)->nTriggerTimeoutMs == 500 && pSide->rowValueText(QString::fromLatin1(kWsStationTimeoutKey)) == QStringLiteral("500"), "undo: 500 ms back");
    // 20261104 ZJH ⑤ 来源切「图片文件夹」：方案改、一步撤销；相机 / 曝光 / 增益三张卡灰、悬停说为什么；触发不灰；路径卡露（选目录）；右栏帧率露、帧序号 / 图像源读收
    nIdx = pSession->stack()->index();
    expect(pCards->chooseSource(QStringLiteral("folder")), "click 图片文件夹");
    pump(300);
    expect(fnLive(QStringLiteral("source")).toString() == QStringLiteral("folder") && pSession->stack()->index() == nIdx + 1, "the source is written in one undo step",
           fnLive(QStringLiteral("source")).toString());
    bool bOff = true;   // 20261104 ZJH 三张相机卡都灰、悬停都说文件夹
    for (const QString& strKey : {QStringLiteral("camera"), QStringLiteral("exposure"), QStringLiteral("gain")}) {
        bOff = bOff && pCards->cardOff(strKey) && pCards->cardTip(strKey).contains(QStringLiteral("来源是图片文件夹"));
    }
    expect(bOff, "folder source: the camera, exposure and gain cards are greyed and say why", pCards->cardTip(QStringLiteral("exposure")));
    auto* pAddCam = pCards->findChild<QPushButton*>(QStringLiteral("srcCamAdd"));   // 20261104 ZJH 相机卡里的按钮跟着灰
    expect(!pCards->cardOff(QStringLiteral("trigger")) && pCards->cardTip(QStringLiteral("trigger")).contains(QStringLiteral("来源是图片")) && (!pAddCam || !pAddCam->isEnabled()),
           "the trigger card stays usable and says what it means for pictures", pCards->cardTip(QStringLiteral("trigger")));
    auto* pPick = pCards->card(QStringLiteral("imageFile")) ? pCards->card(QStringLiteral("imageFile"))->findChild<QToolButton*>(QStringLiteral("srcPathPick")) : nullptr;   // 20261104 ZJH 选目录
    expect(pCards->cardKeys().contains(QStringLiteral("imageFile")) && pPick && pPick->toolTip() == QStringLiteral("选目录"), "folder source: the path card shows with a pick-folder button",
           pCards->cardKeys().join(QLatin1Char(',')));
    expect(pSide->rowKeys() == QStringList({QStringLiteral("fps"), QString::fromLatin1(kWsStationTimeoutKey)}), "folder source: frame rate in the side rows, frame index and camera gone",
           pSide->rowKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ⑥ 路径框回车、转灰度点关：都写方案（同工作区卡片那一条写路）
    const QString strFolder = pRig->tmp.path() + QStringLiteral("/srcfolder");   // 20261104 ZJH 一个目录
    expect(pCards->typePath(strFolder), "type a folder into the path card");
    pump(300);
    expect(fnLive(QStringLiteral("imageFile")).toString() == strFolder, "the folder is written", fnLive(QStringLiteral("imageFile")).toString());
    expect(pCards->chooseGray(false), "click 关 on 转灰度");
    pump(300);
    expect(fnLive(QStringLiteral("toGray")).isValid() && !fnLive(QStringLiteral("toGray")).toBool(), "to-gray off is written");
    // 20261104 ZJH ⑦ 撤三步：回到相机来源、卡片不灰、路径卡收
    for (int i = 0; i < 3; ++i) {
        expect(pSession->undo(&strWhy), "undo", strWhy);
        pump(200);
    }
    pEd->refreshParams();
    pump(200);
    expect(fnLive(QStringLiteral("source")).toString() != QStringLiteral("folder") && !pCards->cardOff(QStringLiteral("exposure")) && !pCards->cardKeys().contains(QStringLiteral("imageFile")),
           "undo: camera source back, cards usable again, no path card", pCards->cardKeys().join(QLatin1Char(',')));
    // 20261104 ZJH ⑧ 选斑点：专用卡片藏起、通用卡片行回来
    pEd->focusNode(kPlain, strBlob);
    pump(200);
    expect(!pCards->isVisible() && !pTw->typeCardsShown() && !pTw->cardKeys().isEmpty(), "another tool: the source cards hide, the generic cards come back", pTw->cardKeys().join(QLatin1Char(',')));
    if (g_nFails == 0) std::printf("PASS srccards\n");
    return g_nFails;
}

// 20261104 ZJH P3a 场景 srcexposure：两台假相机的检测工位——卡片上的曝光：拖滑条停手 0.3 s 交（相机收到、方案写进、一步撤销），撤销下发相机原值；
// 「相机」下拉换到相机2：曝光 / 增益换成相机2 此刻的值（多相机一个下拉切换，照原型）；右栏「图像源读」选相机2：节点参数写进、一步撤销、撤销回第一台
int scenarioSourceExposure() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->sol.station(kPlain)->lstCameras = {QStringLiteral("相机1"), QStringLiteral("相机2")};   // 20261104 ZJH 两台相机
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    // 20261104 ZJH 假相机：值表、下发记录（故意不释放）
    auto* pVals = new QHash<QString, QString>{{QStringLiteral("相机1/ExposureTime"), QStringLiteral("8000")}, {QStringLiteral("相机1/Gain"), QStringLiteral("2")},
                                             {QStringLiteral("相机2/ExposureTime"), QStringLiteral("3000")}, {QStringLiteral("相机2/Gain"), QStringLiteral("4")}};
    auto* pLog = new QStringList();
    SourceCameraHooks hooks;   // 20261104 ZJH 同组合根那一份的形状
    hooks.fnFeatureInfo = [pVals](const QString& strCam, const QString& strKey, qv::FeatureInfo* pOut, QString*) {
        const QString k = strCam + QLatin1Char('/') + strKey;   // 20261104 ZJH 值表的键
        if (!pVals->contains(k)) return false;                  // 20261104 ZJH 不认
        pOut->strType = QStringLiteral("float");
        pOut->strValue = pVals->value(k);
        pOut->bHasRange = true;                                  // 20261104 ZJH 曝光 10..1e6 µs、增益 0..48 dB
        pOut->dMin = strKey == QStringLiteral("Gain") ? 0.0 : 10.0;
        pOut->dMax = strKey == QStringLiteral("Gain") ? 48.0 : 1000000.0;
        pOut->strAccess = QStringLiteral("rw");
        return true;
    };
    hooks.fnApplyLive = [pVals, pLog](const QString& strCam, const QString& strKey, const QString& strValue, QString*) {
        pVals->insert(strCam + QLatin1Char('/') + strKey, strValue);   // 20261104 ZJH 相机收下
        *pLog << strCam + QLatin1Char('/') + strKey + QLatin1Char('=') + strValue;
        return true;
    };
    pEd->setSourceCameraHooks(hooks);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;   // 20261104 ZJH 插工具 / 撤销的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源（读第一台）
    pump(300);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    SourceCameraPanel* pCards = pEd->sourceCameraPanel();   // 20261104 ZJH 卡片
    SideParamPanel* pSide = pEd->sideParamPanel();          // 20261104 ZJH 右栏
    expect(pCards && pSide && pCards->isVisible() && pCards->chosenCamera() == QStringLiteral("相机1"), "cards on the first camera", pCards ? pCards->chosenCamera() : QString());
    if (!pCards || !pSide) return g_nFails;
    const auto fnPlan = [pRig](const QString& strCam) {   // 20261104 ZJH 方案里这台的曝光
        return pRig->sol.cameras.value(strCam).toObject().value(QStringLiteral("features")).toObject().value(QStringLiteral("ExposureTime")).toVariant().toString();
    };
    // 20261104 ZJH ① 曝光：数值框是相机此刻的值；拖滑条 → 数值框跟着、停手中；0.3 s 后相机收到、方案写进、一步
    auto* pSpin = pCards->findChild<QDoubleSpinBox*>(QStringLiteral("srcExposure:相机1"));
    auto* pSlider = pCards->findChild<QSlider*>(QStringLiteral("srcExposureSlider:相机1"));
    expect(pSpin && pSlider && std::abs(pSpin->value() - 8000.0) < 1e-6 && pSpin->isEnabled() && pSlider->isEnabled(), "exposure card shows the camera value and is editable",
           pSpin ? QString::number(pSpin->value()) : QString());
    if (!pSpin || !pSlider) return g_nFails;
    const int nIdx0 = pSession->stack()->index();   // 20261104 ZJH 改之前
    pSlider->setValue(pSlider->value() - 100);      // 20261104 ZJH 往短里拖
    const double dDragged = pSpin->value();         // 20261104 ZJH 数值框跟到的值
    pump(100);
    expect(dDragged < 8000.0 && pLog->isEmpty() && pCards->hasPending(), "dragging moves the spin and waits for the pause", QString::number(dDragged));
    pump(400);
    const QString strSent = QString::number(dDragged, 'f', 0);   // 20261104 ZJH 交出去的文本（整数 µs）
    expect(pVals->value(QStringLiteral("相机1/ExposureTime")) == strSent && fnPlan(QStringLiteral("相机1")) == strSent, "camera and solution got the dragged exposure",
           pLog->join(QLatin1Char(' ')) + QStringLiteral(" | plan ") + fnPlan(QStringLiteral("相机1")));
    expect(pSession->stack()->index() == nIdx0 + 1 && pSession->undoText().contains(QStringLiteral("曝光")), "one undo step", pSession->undoText());
    // 20261104 ZJH ② 撤销：相机回 8000
    expect(pSession->undo(&strWhy), "undo the exposure", strWhy);
    pump(200);
    expect(pVals->value(QStringLiteral("相机1/ExposureTime")) == QStringLiteral("8000"), "undo sent the old value to the camera", pLog->join(QLatin1Char(' ')));
    // 20261104 ZJH ③ 「相机」下拉换到相机2：卡片名字带相机名、值是相机2 此刻的
    auto* pCamCombo = pCards->findChild<QComboBox*>(QStringLiteral("srcCamera"));   // 20261104 ZJH 「相机」卡
    expect(pCamCombo && pCamCombo->isEnabled() && pCamCombo->itemText(0).contains(QStringLiteral("主")), "two cameras: the combo is enabled and marks the primary");
    if (pCamCombo) emit pCamCombo->activated(pCamCombo->findData(QStringLiteral("相机2")));   // 20261104 ZJH 同人选
    pump(100);
    auto* pSpin2 = pCards->findChild<QDoubleSpinBox*>(QStringLiteral("srcExposure:相机2"));
    auto* pName2 = pCards->card(QStringLiteral("exposure")) ? pCards->card(QStringLiteral("exposure"))->findChild<QLabel*>(QStringLiteral("srcCardName")) : nullptr;
    expect(pCards->chosenCamera() == QStringLiteral("相机2") && pSpin2 && std::abs(pSpin2->value() - 3000.0) < 1e-6 && pName2 && pName2->text().contains(QStringLiteral("相机2")),
           "switching to 相机2 shows its exposure", pName2 ? pName2->text() : QString());
    auto* pRemove = pCards->findChild<QPushButton*>(QStringLiteral("srcCamRemove:相机2"));   // 20261104 ZJH 第二台有「移除」（这里没接改相机表：灰着说原因）
    expect(pRemove && !pRemove->isEnabled() && !pRemove->toolTip().isEmpty(), "the second camera offers remove (greyed here, with a reason)", pRemove ? pRemove->toolTip() : QString());
    // 20261104 ZJH ④ 右栏「图像源读」：选相机2——节点参数写进、一步；撤销回第一台
    const int nIdx1 = pSession->stack()->index();
    expect(pSide->rowKeys().contains(QStringLiteral("camera")) && pSide->editRow(QStringLiteral("camera"), QStringLiteral("相机2")), "pick 相机2 in the side row",
           pSide->rowKeys().join(QLatin1Char(',')));
    pump(300);
    const auto fnCam = [pRig, strSrc] {   // 20261104 ZJH 方案里图像源读哪台
        const qv::FlowNode* pN = pRig->sol.station(kPlain)->flow.node(strSrc);
        return pN ? pN->params.value(QStringLiteral("camera")).toString() : QStringLiteral("?");
    };
    expect(fnCam() == QStringLiteral("相机2") && pSession->stack()->index() == nIdx1 + 1, "the source now reads 相机2 in one undo step", fnCam());
    expect(pSession->undo(&strWhy), "undo the camera choice", strWhy);
    pump(300);
    expect(fnCam().isEmpty(), "undo: back to the first camera", fnCam());
    if (g_nFails == 0) std::printf("PASS srcexposure\n");
    return g_nFails;
}

// 20261104 ZJH P3a 场景 srchostfirst（P2a 报的相邻问题）：图像源页的说明一行住在参数面板、卡片住在工作区，两者都被宿主（运行画面）摆走——
// 宿主先于编辑器销毁时它们跟着没了，编辑器里的守卫指针自动清空；之后编辑器再刷新图像源页（换钩子会刷）不崩
int scenarioSourceHostFirst() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    QString strWhy;   // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    pump(300);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    const QPointer<SourceCameraPanel> pCards = pEd->sourceCameraPanel();   // 20261104 ZJH 卡片（在工作区里）
    const QPointer<QWidget> pNote = pEd->sourcePageWidget();               // 20261104 ZJH 说明一行（在参数面板里）
    expect(pCards && pNote && pCards->isVisible() && pNote->isVisible(), "cards and source note shown", strWhy);
    pRig->pWin.reset();   // 20261104 ZJH 宿主先没（工作区、参数面板、工具流程都跟着它没了）
    pump(50);
    expect(pCards.isNull() && pNote.isNull() && pEd->sourceCameraPanel() == nullptr && pEd->sourcePageWidget() == nullptr && pEd->toolFlowView() == nullptr,
           "the parts went with the host and the editor's guards are empty");
    pEd->setSourceCameraHooks(SourceCameraHooks());   // 20261104 ZJH 刷新图像源页（原来裸指针悬空：碰说明 / 卡片 / 工具流程就崩）
    pump(50);
    std::printf("info srchostfirst refreshed after the host went\n");
    // 20261104 ZJH P3 评审第 5 条：宿主没了之后再刷新工作区（开关「更多设置」会刷）——工作区随宿主没了，编辑器里的指针要跟着空，不碰悬空的那块
    pEd->setAdvancedSetupAvailable(true);
    pump(50);
    expect(pEd->toolWorkspace() == nullptr && pEd->sideParamPanel() == nullptr, "the workspace and side panel guards are empty after the host went");
    std::printf("info srchostfirst workspace refreshed after the host went\n");
    if (g_nFails == 0) std::printf("PASS srchostfirst\n");
    return g_nFails;
}

// 20261104 ZJH P3 评审第 1 条 场景 srcpathfirst：图片路径框里打了字、没回车（焦点还在框里）就点不抢焦点的按钮——来源三段 / 触发三段 / 转灰度 / 相机下拉。
// 原来：写参同步重摆卡片，旧路径框藏起时失焦又交一次 → 嵌套重摆，卡片建两遍；撤销的次序也乱（触发那一步的快照把路径写裹进去）。
// 现在：动作之前先交路径（一步）、再做动作（另一步）——卡片不翻倍、路径进方案、撤销两步依次退回（先退动作，再退路径）
int scenarioSourcePathFirst() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->sol.station(kPlain)->lstCameras = {QStringLiteral("相机1"), QStringLiteral("相机2")};   // 20261104 ZJH 两台相机（相机下拉有得切）
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    SourceCameraHooks hooks;   // 20261104 ZJH 改触发走组合根那一跳（无头：不重装）
    hooks.fnSetStationTrigger = [pRig](const QString& strSt, qv::TriggerMode mode, QString* pWhy) {
        return quartz::app::setStationTriggerOnLine(&pRig->sol, strSt, mode, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    pEd->setSourceCameraHooks(hooks);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;   // 20261104 ZJH 插工具 / 撤销的原因
    // 20261104 ZJH 先插一个读相机的图像源（流程里第一个图像源定工位的帧从哪来：它读相机，工位就有相机表，「相机」下拉才有得切）
    const QString strCamSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 再一个：下面切成读文件夹（路径卡）
    pump(300);
    expect(!strCamSrc.isEmpty() && !strSrc.isEmpty(), "two image sources inserted", strWhy);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    SourceCameraPanel* pCards = pEd->sourceCameraPanel();   // 20261104 ZJH 图像源卡片
    expect(pCards != nullptr, "the source cards exist");
    if (!pCards) return g_nFails;
    const auto fnLive = [pRig, strSrc](const QString& strKey) {   // 20261104 ZJH 方案里图像源的一个参数（文字）
        const qv::FlowNode* pN = pRig->sol.station(kPlain)->flow.node(strSrc);
        return pN ? pN->params.value(strKey).toString() : QStringLiteral("?");
    };
    // 20261104 ZJH 卡片部件数（名字 srcCard:键）——与露着的卡一样多才对（嵌套重摆会在同一个容器里建两遍）
    const auto fnCardWidgets = [pCards] {
        int n = 0;   // 20261104 ZJH 数
        for (QWidget* w : pCards->findChildren<QWidget*>()) {
            if (w->objectName().startsWith(QStringLiteral("srcCard:"))) ++n;   // 20261104 ZJH 一张卡
        }
        return n;
    };
    // 20261104 ZJH 路径框里打字（同人敲键：框拿着焦点、逐字按下、不回车）
    const auto fnType = [pRig, pCards](const QString& strText) {
        QWidget* pCard = pCards->card(QStringLiteral("imageFile"));                                  // 20261104 ZJH 路径卡
        auto* pEdit = pCard ? pCard->findChild<QLineEdit*>(QStringLiteral("srcPath")) : nullptr;     // 20261104 ZJH 路径框
        if (!pEdit) return false;                                                                    // 20261104 ZJH 没有路径卡
        pRig->pWin->activateWindow();
        pump(30);
        pEdit->setFocus();
        pump(30);
        pEdit->selectAll();   // 20261104 ZJH 全选（打字换掉原来的）
        for (const QChar ch : strText) {
            QKeyEvent evKey(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));   // 20261104 ZJH 一个字符
            QApplication::sendEvent(pEdit, &evKey);
        }
        pump(30);
        return pEdit->hasFocus() && pEdit->isModified() && pEdit->text() == strText;   // 20261104 ZJH 打进去了、还没交
    };
    // 20261104 ZJH 准备：来源切「图片文件夹」（路径卡露出来）
    expect(pCards->chooseSource(QStringLiteral("folder")), "switch the source to a folder");
    pump(300);
    const QString strP0 = fnLive(QStringLiteral("imageFile"));   // 20261104 ZJH 打字之前的路径
    expect(fnLive(QStringLiteral("source")) == QStringLiteral("folder") && pCards->card(QStringLiteral("imageFile")) != nullptr, "folder source: the path card is there");
    // 20261104 ZJH 一种动作：打字（没回车）→ 动作 → 核卡片、路径、撤销两步
    //   fnAct 交回动作做成了没有；fnActed 核动作写进了（方案里）；nSteps = 预期这一下多几步（相机下拉不写方案：1 步）
    const auto fnCase = [&](const char* szWhat, const QString& strPath, const std::function<bool()>& fnAct, const std::function<bool()>& fnActed, int nSteps) {
        const int nIdx = pSession->stack()->index();   // 20261104 ZJH 动手之前撤销栈在哪
        expect(fnType(strPath), (std::string(szWhat) + ": the path is typed, not committed").c_str());
        expect(fnAct(), (std::string(szWhat) + ": the action is done").c_str());
        pump(400);
        QStringList lstKeys = pCards->cardKeys();   // 20261104 ZJH 露着的卡（拷一份：下面去重要改它）
        const int nKeys = static_cast<int>(lstKeys.size());   // 20261104 ZJH 去重之前几张
        expect(fnCardWidgets() == nKeys && lstKeys.removeDuplicates() == 0 && nKeys > 0, (std::string(szWhat) + ": the cards are built once").c_str(),
               QStringLiteral("%1 widgets / %2 keys").arg(fnCardWidgets()).arg(pCards->cardKeys().size()));
        expect(fnLive(QStringLiteral("imageFile")) == strPath && fnActed(), (std::string(szWhat) + ": the typed path and the action are both written").c_str(),
               fnLive(QStringLiteral("imageFile")) + QStringLiteral(" | ") + pCards->statusText());
        expect(pSession->stack()->index() == nIdx + nSteps, (std::string(szWhat) + ": each write is its own undo step").c_str(),
               QString::number(pSession->stack()->index() - nIdx));
        if (nSteps == 2) {   // 20261104 ZJH 先退动作（路径还在），再退路径
            expect(pSession->undo(&strWhy), (std::string(szWhat) + ": undo the action").c_str(), strWhy);
            pEd->refreshParams();
            pump(300);
            expect(!fnActed() && fnLive(QStringLiteral("imageFile")) == strPath, (std::string(szWhat) + ": the first undo takes the action back, the path stays").c_str(),
                   fnLive(QStringLiteral("imageFile")));
        }
        expect(pSession->undo(&strWhy), (std::string(szWhat) + ": undo the path").c_str(), strWhy);
        pEd->refreshParams();
        pump(300);
        expect(fnLive(QStringLiteral("imageFile")) == strP0 && fnLive(QStringLiteral("source")) == QStringLiteral("folder"),
               (std::string(szWhat) + ": the next undo takes the path back").c_str(), fnLive(QStringLiteral("imageFile")));
    };
    const QString strBase = pRig->tmp.path() + QStringLiteral("/typed");   // 20261104 ZJH 打的路径（各不相同）
    // 20261104 ZJH ① 来源三段：点「单张图片」
    fnCase("source", strBase + QStringLiteral("A"), [pCards] { return pCards->chooseSource(QStringLiteral("file")); },
           [&fnLive] { return fnLive(QStringLiteral("source")) == QStringLiteral("file"); }, 2);
    // 20261104 ZJH ② 触发三段：点「连续」（来源是图片文件夹：组合根不收硬触发——读图片的工位没有相机等外部信号）
    fnCase("trigger", strBase + QStringLiteral("B"), [pCards] { return pCards->chooseTrigger(qv::TriggerMode::Continuous); },
           [pRig] { return pRig->sol.station(kPlain)->trigger == qv::TriggerMode::Continuous; }, 2);
    // 20261104 ZJH ③ 转灰度：点另一段
    const bool bGrayNow = pRig->sol.station(kPlain)->flow.node(strSrc)->params.value(QStringLiteral("toGray"), true).toBool();   // 20261104 ZJH 此刻开着没有（没写 = 缺省开）
    fnCase("gray", strBase + QStringLiteral("C"), [pCards, bGrayNow] { return pCards->chooseGray(!bGrayNow); },
           [pRig, strSrc, bGrayNow] { return pRig->sol.station(kPlain)->flow.node(strSrc)->params.value(QStringLiteral("toGray"), true).toBool() != bGrayNow; }, 2);
    // 20261104 ZJH ④ 相机下拉：换到另一台（只换曝光 / 增益改哪台，不写方案：只有路径那一步）
    const QString strOtherCam = pCards->chosenCamera() == QStringLiteral("相机2") ? QStringLiteral("相机1") : QStringLiteral("相机2");   // 20261104 ZJH 此刻没指着的那台
    std::printf("info srcpathfirst camera %s -> %s\n", qPrintable(pCards->chosenCamera()), qPrintable(strOtherCam));
    fnCase("camera", strBase + QStringLiteral("D"), [pCards, strOtherCam] { return pCards->chooseCamera(strOtherCam); },
           [pCards, strOtherCam] { return pCards->chosenCamera() == strOtherCam; }, 1);
    if (g_nFails == 0) std::printf("PASS srcpathfirst\n");
    return g_nFails;
}

// 20261104 ZJH 调机界面重排 P4 评审修复第 3 条 场景 srcpathstation：图片路径框打了字、没回车（焦点还在框里），工位被不抢焦点的入口换走
// （远程换型、PLC 切显示、程序化点格子）——两个检测工位流程同构，图像源同名。
//   ① 换走之前先交：打的字写进原来那个工位，新工位同名图像源的路径不动；撤销一步退回。
//   ② 卡片刚重摆（换钩子会刷）、延后补交排着的那一拍里就换了工位：到点时已不在那个工位——丢掉，不写进新工位（原来写进新工位的同名图像源）
int scenarioSourcePathStation() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;   // 20261104 ZJH 插工具 / 撤销的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    pump(300);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    expect(!strSrc.isEmpty() && pEd->sourceCameraPanel() && pEd->sourceCameraPanel()->chooseSource(QStringLiteral("folder")), "an image source switched to a folder", strWhy);
    pump(300);
    // 20261104 ZJH 第二个检测工位：同一份流程（同名图像源、也读文件夹），整批重铺进来、留在检测1
    const QString kPlain2 = QStringLiteral("检测2");   // 20261104 ZJH 第二个检测工位
    if (const qv::StationDef* pDef = pRig->sol.station(kPlain)) {
        qv::StationDef st2 = *pDef;   // 20261104 ZJH 拷一份（流程同构）
        st2.strName = kPlain2;
        pRig->sol.stations.push_back(st2);
    }
    pRig->pWin->reloadStations(QStringLiteral("加工位"), kPlain);
    pump(300);
    const auto fnPath = [pRig, strSrc](const QString& strSt) {   // 20261104 ZJH 方案里某个工位那个图像源的路径
        const qv::StationDef* pSt = pRig->sol.station(strSt);
        const qv::FlowNode* pN = pSt ? pSt->flow.node(strSrc) : nullptr;
        return pN ? pN->params.value(QStringLiteral("imageFile")).toString() : QStringLiteral("?");
    };
    // 20261104 ZJH 路径框里打字（同人敲键：框拿着焦点、逐字按下、不回车）
    const auto fnType = [pRig, pEd](const QString& strText) {
        SourceCameraPanel* pCards = pEd->sourceCameraPanel();                                         // 20261104 ZJH 此刻的卡片
        QWidget* pCard = pCards ? pCards->card(QStringLiteral("imageFile")) : nullptr;                // 20261104 ZJH 路径卡
        auto* pEdit = pCard ? pCard->findChild<QLineEdit*>(QStringLiteral("srcPath")) : nullptr;      // 20261104 ZJH 路径框
        if (!pEdit) return false;                                                                     // 20261104 ZJH 没有路径卡
        pRig->pWin->activateWindow();
        pump(30);
        pEdit->setFocus();
        pump(30);
        pEdit->selectAll();   // 20261104 ZJH 全选（打字换掉原来的）
        for (const QChar ch : strText) {
            QKeyEvent evKey(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));   // 20261104 ZJH 一个字符
            QApplication::sendEvent(pEdit, &evKey);
        }
        pump(30);
        return pEdit->hasFocus() && pEdit->isModified() && pEdit->text() == strText;   // 20261104 ZJH 打进去了、还没交
    };
    // ---- ① 打字不回车 → 程序化换到检测2（同点网格格子 / PLC 切显示那条路：不碰焦点） ----
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    const QString strP1 = fnPath(kPlain), strP2 = fnPath(kPlain2);   // 20261104 ZJH 两个工位此刻的路径
    expect(pRig->sol.station(kPlain2) && strP2 != QStringLiteral("?") && pEd->currentStation() == kPlain, "two inspection stations with the same-named image source, editor on 检测1",
           pEd->currentStation());
    const QString strTyped = pRig->tmp.path() + QStringLiteral("/typedStationA");   // 20261104 ZJH 打的路径
    const int nIdx = pSession->stack()->index();   // 20261104 ZJH 动手之前
    expect(fnType(strTyped), "the path is typed, not committed");
    pRig->selectStation(kPlain2);   // 20261104 ZJH 换工位（同步：左栏程序化选中 + 选中信号，编辑器当场载入检测2）
    pump(400);
    expect(pEd->currentStation() == kPlain2, "the editor is on 检测2 now", pEd->currentStation());
    expect(fnPath(kPlain2) == strP2, "检测2's same-named image source keeps its path (the typed path is not written there)", fnPath(kPlain2));
    expect(fnPath(kPlain) == strTyped, "the typed path went to 检测1, committed before the switch", fnPath(kPlain));
    expect(pSession->stack()->index() == nIdx + 1, "one undo step for the path", QString::number(pSession->stack()->index() - nIdx));
    expect(pSession->undo(&strWhy), "undo the path", strWhy);
    pump(300);
    expect(fnPath(kPlain) == strP1 && fnPath(kPlain2) == strP2, "undo takes 检测1's path back; 检测2 untouched", fnPath(kPlain) + QStringLiteral(" | ") + fnPath(kPlain2));
    // ---- ② 卡片当场重摆（换钩子会刷图像源页：旧路径框打的字推到下一拍补交），同一拍里换走工位——到点时已不在那个工位：丢掉 ----
    pRig->selectStation(kPlain);
    pump(200);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    const int nIdx2 = pSession->stack()->index();   // 20261104 ZJH 动手之前
    expect(fnType(strTyped + QStringLiteral("B")), "typed again on 检测1, not committed");
    pEd->setSourceCameraHooks(SourceCameraHooks());   // 20261104 ZJH 卡片当场重摆（补交排到下一拍）
    pRig->selectStation(kPlain2);                     // 20261104 ZJH 同一拍里换工位（补交还没到点）
    pump(400);
    expect(pEd->currentStation() == kPlain2, "the editor is on 检测2 again", pEd->currentStation());
    expect(fnPath(kPlain2) == strP2, "the deferred commit does not land in 检测2's same-named image source", fnPath(kPlain2));
    expect(fnPath(kPlain) == strP1 && pSession->stack()->index() == nIdx2, "it is dropped: 检测1 unchanged, no undo step",
           fnPath(kPlain) + QStringLiteral(" | ") + QString::number(pSession->stack()->index() - nIdx2));
    if (g_nFails == 0) std::printf("PASS srcpathstation\n");
    return g_nFails;
}

// 20261104 ZJH P3 评审第 2 条 场景 srctimeout：右栏「等帧超时」是工位级的行（改了整份重装）——箭头连点 5 下：停手 0.3 s 才交、只重装一次、撤销栈只多一步；
// 回车当场交（又一步）；撤销两次依次退回
int scenarioSourceTimeout() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    auto* pnCalls = new int(0);   // 20261104 ZJH 组合根那一跳被调几次（= 整份重装几次；故意不释放）
    SourceCameraHooks hooks;      // 20261104 ZJH 改等帧超时走组合根那一跳（无头：不重装），顺带数次数
    hooks.fnSetStationTimeout = [pRig, pnCalls](const QString& strSt, int nMs, QString* pWhy) {
        ++*pnCalls;
        return quartz::app::setStationTimeoutOnLine(&pRig->sol, strSt, nMs, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    pEd->setSourceCameraHooks(hooks);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;   // 20261104 ZJH 插工具 / 撤销的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    pump(300);
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    SideParamPanel* pSide = pEd->sideParamPanel();   // 20261104 ZJH 右栏参数面板
    const QString kKey = QString::fromLatin1(kWsStationTimeoutKey);   // 20261104 ZJH 等帧超时那一行的键
    auto* pSpin = pSide ? qobject_cast<QDoubleSpinBox*>(pSide->rowEditor(kKey)) : nullptr;   // 20261104 ZJH 它的数值框
    const auto fnTimeout = [pRig] { return pRig->sol.station(kPlain)->nTriggerTimeoutMs; };     // 20261104 ZJH 方案里的超时
    expect(pSpin && pSpin->isEnabled() && fnTimeout() == 500, "the timeout row is there and shows 500", pSpin ? pSpin->cleanText() : QString());
    if (!pSpin) return g_nFails;
    const int nIdx = pSession->stack()->index();   // 20261104 ZJH 改之前
    // 20261104 ZJH ① 箭头连点 5 下（步长 100）：停手前一次都不交
    for (int i = 0; i < 5; ++i) pSpin->stepUp();
    pump(100);
    expect(*pnCalls == 0 && fnTimeout() == 500 && pSession->stack()->index() == nIdx, "five arrow clicks: nothing is written before the pause",
           QStringLiteral("calls %1, timeout %2").arg(*pnCalls).arg(fnTimeout()));
    pump(400);
    expect(*pnCalls == 1 && fnTimeout() == 1000 && pSession->stack()->index() == nIdx + 1, "after the pause: one reload, 1000 ms, one undo step",
           QStringLiteral("calls %1, timeout %2, steps %3").arg(*pnCalls).arg(fnTimeout()).arg(pSession->stack()->index() - nIdx));
    // 20261104 ZJH ② 回车：当场交（不等停手）
    expect(pSide->editRow(kKey, 1500), "type 1500 and press Enter");
    pump(50);
    expect(*pnCalls == 2 && fnTimeout() == 1500 && pSession->stack()->index() == nIdx + 2, "Enter commits at once in its own step",
           QStringLiteral("calls %1, timeout %2").arg(*pnCalls).arg(fnTimeout()));
    pump(400);
    expect(*pnCalls == 2, "nothing more after the pause", QString::number(*pnCalls));
    // 20261104 ZJH ③ 撤销两次：1000、500
    expect(pSession->undo(&strWhy), "undo the Enter", strWhy);
    pump(200);
    expect(fnTimeout() == 1000, "undo: 1000 ms", QString::number(fnTimeout()));
    expect(pSession->undo(&strWhy), "undo the arrows", strWhy);
    pump(200);
    expect(fnTimeout() == 500, "undo: 500 ms", QString::number(fnTimeout()));
    if (g_nFails == 0) std::printf("PASS srctimeout\n");
    return g_nFails;
}

// 20261104 ZJH P3 评审第 3 条 场景 srclock：图像源的「来源」「转灰度」「相机」锁住——来源 / 转灰度卡灰掉、悬停说锁定（原相机区 setLockedSources 的语义）；
// 右栏「图像源读」里「新增一台相机…」灰掉；从右栏硬选它，编辑器也拒（editStationCameras 入口查锁）、工位相机表不动、页脚说锁定；
// 卡片单独核：点了一段但编辑器没写成（模型没重给）——那一段按模型摆回；没有改参数权限——来源 / 转灰度卡灰、悬停说原因
int scenarioSourceLock() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->sol.station(kPlain)->lstCameras = {QStringLiteral("相机1"), QStringLiteral("相机2")};   // 20261104 ZJH 两台相机
    FlowEditController* pEd = pRig->pEditor.get();   // 20261104 ZJH 真编辑器
    SourceCameraHooks hooks;   // 20261104 ZJH 改相机表走组合根那一跳（无头：不重装）——右栏「图像源读」才列「新增一台相机…」
    hooks.fnSetStationCameras = [pRig](const QString& strSt, const QStringList& lstCams, const QString& strNode, const QString& strCam, QString* pWhy) {
        quartz::app::StationCameraEdit edit;   // 20261104 ZJH 同组合根那一份
        edit.strStation = strSt;
        edit.lstCameras = lstCams;
        edit.strSourceNode = strNode;
        edit.strSourceCamera = strCam;
        return quartz::app::setStationCamerasOnLine(&pRig->sol, edit, nullptr, quartz::app::StationEditHooks(), pWhy);
    };
    pEd->setSourceCameraHooks(hooks);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;   // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    pump(300);
    qv::FlowNode* pNode = pRig->sol.station(kPlain)->flow.node(strSrc);   // 20261104 ZJH 方案里的它
    expect(pNode != nullptr, "the image source is in the solution", strWhy);
    if (!pNode) return g_nFails;
    // 20261104 ZJH 锁住来源、转灰度、相机（方案里写锁，编辑器换走再换回按方案重载草稿）
    pNode->extra.insert(QLatin1String(qv::kLockedParamsKey), QJsonArray{QStringLiteral("source"), QStringLiteral("toGray"), QStringLiteral("camera")});
    pRig->selectStation(kAsm);
    pRig->selectStation(kPlain);
    pEd->focusNode(kPlain, strSrc);
    pump(300);
    SourceCameraPanel* pCards = pEd->sourceCameraPanel();   // 20261104 ZJH 卡片
    SideParamPanel* pSide = pEd->sideParamPanel();          // 20261104 ZJH 右栏
    expect(pCards && pSide && pCards->isVisible(), "cards and side panel shown", pEd->currentNode());
    if (!pCards || !pSide) return g_nFails;
    // 20261104 ZJH ① 来源 / 转灰度卡：灰掉、悬停说锁定、点不动
    expect(pCards->cardOff(QStringLiteral("source")) && pCards->cardTip(QStringLiteral("source")).contains(QStringLiteral("锁定")),
           "a locked source: the source card is greyed and says it is locked", pCards->cardTip(QStringLiteral("source")));
    expect(pCards->cardOff(QStringLiteral("toGray")) && pCards->cardTip(QStringLiteral("toGray")).contains(QStringLiteral("锁定")),
           "a locked to-gray: the card is greyed and says it is locked", pCards->cardTip(QStringLiteral("toGray")));
    expect(!pCards->chooseSource(QStringLiteral("folder")) && !pCards->chooseGray(false), "locked cards cannot be clicked");
    // 20261104 ZJH ② 右栏「图像源读」：「新增一台相机…」列着但灰着
    auto* pCombo = qobject_cast<QComboBox*>(pSide->rowEditor(QStringLiteral("camera")));   // 20261104 ZJH 那一行的下拉
    const int nNew = pCombo ? pCombo->findText(QStringLiteral("新增一台相机…")) : -1;      // 20261104 ZJH 那一项
    expect(pCombo && nNew >= 0 && !(pCombo->model()->flags(pCombo->model()->index(nNew, 0)) & Qt::ItemIsEnabled),
           "a locked camera: 「新增一台相机…」 is greyed in the side row", pCombo ? QString::number(nNew) : QStringLiteral("no combo"));
    // 20261104 ZJH ③ 硬选它（与人选同一个信号）：编辑器拒、工位相机表不动、页脚说锁定
    const int nCams = static_cast<int>(pRig->sol.station(kPlain)->lstCameras.size());   // 20261104 ZJH 此刻几台
    expect(pSide->editRow(QStringLiteral("camera"), SourceCameraPanel::newCameraTag()), "force-pick 「新增一台相机…」");
    pump(300);
    expect(pRig->sol.station(kPlain)->lstCameras.size() == nCams && pEd->sourceCameraPanel() && pEd->sourceCameraPanel()->statusText().contains(QStringLiteral("锁定")),
           "the editor refuses: no camera added, the footer says it is locked",
           QString::number(pRig->sol.station(kPlain)->lstCameras.size()) + QStringLiteral(" | ") + (pEd->sourceCameraPanel() ? pEd->sourceCameraPanel()->statusText() : QString()));
    // 20261104 ZJH ④ 卡片单独核：点了「图片文件夹」，编辑器没写成（不重给模型）——来源那一段按模型摆回「相机采集」；转灰度同理
    auto* pLone = new SourceCameraPanel();   // 20261104 ZJH 故意不释放
    SourceCameraPanel::Model m;              // 20261104 ZJH 一个相机来源的图像源
    m.strStation = QStringLiteral("S9");
    m.lstCameras = {QStringLiteral("c1")};
    m.strNode = QStringLiteral("src");
    m.strSource = QStringLiteral("camera");
    m.strReadCamera = QStringLiteral("c1");
    m.bEditParams = true;
    WsParamTab tSrc;   // 20261104 ZJH 来源那一格
    tSrc.strKey = QStringLiteral("source");
    tSrc.strLabel = QStringLiteral("图像来源");
    tSrc.eKind = WsTabKind::Enum;
    tSrc.lstEnumValues = {QStringLiteral("camera"), QStringLiteral("file"), QStringLiteral("folder")};
    tSrc.lstEnumTexts = {QStringLiteral("相机采集"), QStringLiteral("单张图片"), QStringLiteral("图片文件夹")};
    tSrc.lstEnumRaw = {QStringLiteral("camera"), QStringLiteral("file"), QStringLiteral("folder")};
    tSrc.varValue = QStringLiteral("camera");
    WsParamTab tGray;   // 20261104 ZJH 转灰度那一格
    tGray.strKey = QStringLiteral("toGray");
    tGray.strLabel = QStringLiteral("转灰度");
    tGray.eKind = WsTabKind::Bool;
    tGray.varValue = true;
    m.vecTabs = {tSrc, tGray};
    const qv::Solution solLone = qv::Solution::makeEmpty(QStringLiteral("lone"));   // 20261104 ZJH 空方案（相机参数读不回：灰着）
    pLone->setModel(m, solLone, SourceCameraHooks());
    auto* pnEdits = new int(0);   // 20261104 ZJH 交出去几次（故意不释放：面板活得比本函数久）
    QObject::connect(pLone, &SourceCameraPanel::paramEdited, pLone, [pnEdits](const QString&, const QString&, const QVariant&) { ++*pnEdits; });   // 20261104 ZJH 编辑器拒了：不重给模型
    const auto fnChecked = [pLone](const char* szCard, const char* szButton) {   // 20261104 ZJH 某张卡里某一段按下着没有
        QWidget* pCard = pLone->card(QString::fromLatin1(szCard));
        auto* pBtn = pCard ? pCard->findChild<QToolButton*>(QString::fromLatin1(szButton)) : nullptr;
        return pBtn && pBtn->isChecked();
    };
    expect(pLone->chooseSource(QStringLiteral("folder")) && *pnEdits == 1, "click folder on a lone panel");
    expect(fnChecked("source", "srcSource:camera") && !fnChecked("source", "srcSource:folder"), "refused: the source card goes back to the model (camera)");
    expect(pLone->chooseGray(false) && *pnEdits == 2, "click off on to-gray");
    expect(fnChecked("toGray", "srcGray:1") && !fnChecked("toGray", "srcGray:0"), "refused: the to-gray card goes back to the model (on)");
    // 20261104 ZJH ⑤ 没有改参数权限：来源 / 转灰度卡灰、悬停说原因
    m.bEditParams = false;
    m.strNoParamsWhy = QStringLiteral("当前身份不能改参数");
    pLone->setModel(m, solLone, SourceCameraHooks());
    expect(pLone->cardOff(QStringLiteral("source")) && pLone->cardTip(QStringLiteral("source")) == m.strNoParamsWhy && pLone->cardOff(QStringLiteral("toGray")),
           "no permission: the source and to-gray cards are greyed with the reason", pLone->cardTip(QStringLiteral("source")));
    if (g_nFails == 0) std::printf("PASS srclock\n");
    return g_nFails;
}

// 20261103 ZJH S1b：中央区网格里某部件的（行, 列, 跨行, 跨列）；不在 = 全 -1（几个 S1b 场景共用）
QString s1bGridPos(QGridLayout* pGrid, QWidget* w) {
    const int nIdx = (pGrid && w) ? pGrid->indexOf(w) : -1;   // 20261103 ZJH 在布局里的下标
    int r = -1, c = -1, rs = -1, cs = -1;                     // 20261103 ZJH 位置
    if (nIdx >= 0) pGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);   // 20261103 ZJH 取位置
    return QString::number(r) + QLatin1Char(',') + QString::number(c) + QLatin1Char(',') + QString::number(rs) + QLatin1Char(',') + QString::number(cs);
}

// 20261103 ZJH S1b：窗口中央区的最小尺寸不超过台架窗口 1600 × 900（每摆一种样子都核一次）
void s1bExpectMinSize(AsmUiRig* pRig, const char* szWhat) {
    const QSize sz = pRig->pWin->centralWidget() ? pRig->pWin->centralWidget()->minimumSizeHint() : QSize();   // 20261103 ZJH 中央区最小尺寸
    std::printf("info %s minSize=%dx%d\n", szWhat, sz.width(), sz.height());   // 20261103 ZJH 记一笔（贴着上限时好查）
    expect(sz.width() <= 1600 && sz.height() <= 900, szWhat, QString::number(sz.width()) + QLatin1Char('x') + QString::number(sz.height()));
}

// 20261103 ZJH S1b：下一个模态框一露面就记下它的类名并取消（每 30 ms 看一眼，最多等 6 s）
void s1bRejectNextModal(std::shared_ptr<QString> pstrClass) {
    auto* pTimer = new QTimer();                  // 20261103 ZJH 轮询表（处理完自删）
    auto pnLeft = std::make_shared<int>(200);     // 20261103 ZJH 剩几次
    QObject::connect(pTimer, &QTimer::timeout, [pTimer, pnLeft, pstrClass] {
        auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());   // 20261103 ZJH 此刻的模态框
        if (!pDlg && --*pnLeft > 0) return;       // 20261103 ZJH 还没来：下一拍再看
        if (pDlg) {                               // 20261103 ZJH 来了
            *pstrClass = QString::fromLatin1(pDlg->metaObject()->className());   // 20261103 ZJH 记类名
            pDlg->reject();                       // 20261103 ZJH 取消
        }
        pTimer->stop();                           // 20261103 ZJH 停表
        pTimer->deleteLater();                    // 20261103 ZJH 自删
    });
    pTimer->start(30);   // 20261103 ZJH 开始看
}

// 20261103 ZJH S1b 场景 stepbar（设计 2026-11-03-quartz-field-layout-design §4 P1「步骤条行」）：检测工位调机态编辑器顶栏行首的步骤条——
// 六步按顺序；状态随流程与简报变（加图像源 / 定位 / 测量工具、取到图、卡尺没找到边标黄写原因），三种状态色取主题令牌；当前步跟着选中的工具；
// 点相机 / 定位 / 测量选中那一类的工具（标黄时去没过的那个）；顶栏检测模式藏方案标签、工位下拉、新建装配、精度体检、添加工具，提示区留着且不撑宽；
// 切装配工位全都回来、步骤条藏；工具流程区只剩「工具流程」一页；窗口最小尺寸不超台架窗口
int scenarioStepBar() {
    auto* pRig = new AsmUiRig();   // 20261103 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261103 ZJH 真编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());      // 20261103 ZJH 编辑器顶栏
    StepBar* pSteps = pRig->pWin->stepBar();                               // 20261103 ZJH 步骤条
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());             // 20261103 ZJH 工具库
    expect(pBar && pSteps && pBox, "editor bar, step bar and tool library exist");
    if (!pBar || !pSteps || !pBox) return g_nFails;
    const ThemeTokens& t = Theme::instance().tokens();                     // 20261103 ZJH 当前令牌（状态色）
    // 20261103 ZJH ① 步骤条挂在顶栏行首、露着；六步按顺序
    auto* pBarL = qobject_cast<QHBoxLayout*>(pBar->layout());              // 20261103 ZJH 顶栏横排
    expect(pSteps->isVisible() && pBar->isAncestorOf(pSteps) && pBarL && pBarL->itemAt(0) && pBarL->itemAt(0)->widget() == pSteps,
           "the step bar leads the editor bar");
    QStringList lstNames;   // 20261103 ZJH 六步的名字
    for (const InspectStepInfo& s : pSteps->steps()) lstNames << inspectStepName(s.step);
    expect(lstNames == QStringList({QStringLiteral("相机"), QStringLiteral("定位"), QStringLiteral("测量"), QStringLiteral("判定"), QStringLiteral("输出"), QStringLiteral("运行")}),
           "six steps in order", lstNames.join(QLatin1Char(',')));
    auto fnStep = [pSteps](InspectStep e) { return pSteps->steps().value(static_cast<int>(e)); };   // 20261103 ZJH 取一步
    expect(fnStep(InspectStep::Camera).state == InspectStepState::Todo && fnStep(InspectStep::Camera).strWhy == QStringLiteral("还没有图像源"),
           "empty station: camera says there is no image source", fnStep(InspectStep::Camera).strWhy);
    expect(pSteps->stateColor(InspectStep::Camera) == t.colorTextDim, "todo steps use the dim text colour");
    // 20261103 ZJH ② 状态随流程变：图像源（还没取到图）、拟合直线（定位做完）、卡尺（测量做完）
    QString strWhy;   // 20261103 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261103 ZJH 图像源
    const QString strLine = pEd->insertTool(QStringLiteral("FitLine"), QStringLiteral("拟合直线"), strSrc, &strWhy);        // 20261103 ZJH 定位类
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strLine, &strWhy);             // 20261103 ZJH 测量类
    pump(300);
    expect(!strSrc.isEmpty() && !strLine.isEmpty() && !strCal.isEmpty(), "three tools inserted", strWhy);
    expect(fnStep(InspectStep::Camera).state == InspectStepState::Todo && fnStep(InspectStep::Camera).strWhy == QStringLiteral("还没取到图"),
           "camera waits for a frame", fnStep(InspectStep::Camera).strWhy);
    expect(fnStep(InspectStep::Locate).state == InspectStepState::Done && fnStep(InspectStep::Locate).strWhy == strLine, "locate done with the fit line",
           fnStep(InspectStep::Locate).strWhy);
    expect(fnStep(InspectStep::Measure).state == InspectStepState::Done && fnStep(InspectStep::Measure).strWhy == strCal, "measure done with the caliper",
           fnStep(InspectStep::Measure).strWhy);
    expect(pSteps->stateColor(InspectStep::Locate) == t.colorOkText, "done steps use the ok text colour");
    // 20261103 ZJH ③ 上次结果（与流程框同一份）：图像源取到图、卡尺没找到边——相机做完、测量标黄（写卡尺名与原因、琥珀色、点它去卡尺）；运行还差几步
    qv::NodeBrief bSrc;   // 20261103 ZJH 图像源合格
    bSrc.strNode = strSrc;
    bSrc.bOk = true;
    qv::NodeBrief bLine;  // 20261103 ZJH 拟合直线合格
    bLine.strNode = strLine;
    bLine.bOk = true;
    qv::NodeBrief bCal;   // 20261103 ZJH 卡尺没找到边
    bCal.strNode = strCal;
    bCal.status = quartz::abi::ToolStatus::NotFound;
    bCal.strError = QStringLiteral("没找到边");
    pEd->toolFlowView()->setBriefs({bSrc, bLine, bCal}, true);
    pump(50);
    expect(fnStep(InspectStep::Camera).state == InspectStepState::Done, "camera done once a frame came in", fnStep(InspectStep::Camera).strWhy);
    const InspectStepInfo sMea = fnStep(InspectStep::Measure);   // 20261103 ZJH 测量那一步
    expect(sMea.state == InspectStepState::Warn && sMea.strWhy.contains(strCal) && sMea.strWhy.contains(QStringLiteral("没找到边")) && sMea.strTool == strCal,
           "measure turns yellow naming the caliper and why", sMea.strWhy);
    expect(pSteps->stateColor(InspectStep::Measure) == t.colorWarnText, "yellow steps use the warn text colour");
    expect(pSteps->stepToolTip(InspectStep::Measure).contains(QStringLiteral("没找到边")), "the hover carries the full reason", pSteps->stepToolTip(InspectStep::Measure));
    expect(fnStep(InspectStep::Run).state == InspectStepState::Todo && fnStep(InspectStep::Run).strWhy.startsWith(QStringLiteral("还差")), "run says what is left",
           fnStep(InspectStep::Run).strWhy);
    // 20261103 ZJH ④ 当前步跟着选中的工具
    pEd->focusNode(kPlain, strCal);
    pump(150);
    expect(pSteps->currentStep() == InspectStep::Measure, "selecting the caliper lights measure");
    pEd->focusNode(kPlain, strSrc);
    pump(150);
    expect(pSteps->currentStep() == InspectStep::Camera, "selecting the image source lights camera");
    // 20261103 ZJH ⑤ 点一步选中那一类的工具：测量标黄 → 去没过的卡尺；定位 → 拟合直线；相机 → 图像源；鼠标点那一签同一条路
    expect(pSteps->clickStep(InspectStep::Measure), "click measure");
    pump(200);
    expect(pEd->currentNode() == strCal && pSteps->currentStep() == InspectStep::Measure, "measure selects the failing caliper", pEd->currentNode());
    QMouseEvent evPress(QEvent::MouseButtonPress, QPointF(pSteps->stepRect(InspectStep::Locate).center()), pSteps->mapToGlobal(QPointF(pSteps->stepRect(InspectStep::Locate).center())),
                        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);   // 20261103 ZJH 鼠标点「定位」那一签
    QApplication::sendEvent(pSteps, &evPress);
    pump(200);
    expect(pEd->currentNode() == strLine && pSteps->currentStep() == InspectStep::Locate, "a mouse click on locate selects the fit line", pEd->currentNode());
    expect(pSteps->clickStep(InspectStep::Camera), "click camera");
    pump(200);
    expect(pEd->currentNode() == strSrc, "camera selects the image source", pEd->currentNode());
    // 20261103 ZJH ⑥ 顶栏检测模式：方案标签、工位下拉、新建装配、精度体检、添加工具都藏；宿主要露新建装配 / 精度体检也藏着（入口在工位列表菜单 / 运行步骤页）
    auto* pChip = pBar->findChild<QLabel*>(QStringLiteral("chip"));                      // 20261103 ZJH 方案标签（ElidedChip 没有 Q_OBJECT，按基类找）
    auto* pCombo = pBar->findChild<QComboBox*>();                                         // 20261103 ZJH 工位下拉
    auto* pNewAsm = pBar->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));      // 20261103 ZJH 新建装配工位
    auto* pPrec = pBar->findChild<QPushButton*>(QStringLiteral("precisionEntry"));        // 20261103 ZJH 精度体检
    QPushButton* pAddTool = nullptr;                                                      // 20261103 ZJH 添加工具…
    for (QPushButton* p : pBar->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("添加工具…")) pAddTool = p;
    }
    expect(pChip && pCombo && pNewAsm && pPrec && pAddTool, "the five bar items exist");
    if (!pChip || !pCombo || !pNewAsm || !pPrec || !pAddTool) return g_nFails;
    pBar->setNewAssemblyEntry(true, QString());   // 20261103 ZJH 宿主说要露（有向导、有权限时的样子）
    pBar->setPrecisionEntry(true);                // 20261103 ZJH 同上
    expect(pBar->inspectionMode() && !pChip->isVisible() && !pCombo->isVisible() && !pNewAsm->isVisible() && !pPrec->isVisible() && !pAddTool->isVisible(),
           "inspection mode hides solution chip, station combo, new assembly, precision and add tool");
    expect(pBox->addToolButton() && pBox->addToolButton()->isVisible(), "add tool sits on the tool library header instead");
    // 20261103 ZJH 提示区留着：长句省略、悬停全文，不撑顶栏最小宽
    const int nBarMin = pBar->minimumSizeHint().width();   // 20261103 ZJH 长句之前的最小宽
    const QString strLong = QString(120, QChar(0x957F));    // 20261103 ZJH 120 个「长」
    pBar->setHint(strLong, true);
    pump(50);
    expect(pBar->hintLabel() && pBar->hintLabel()->isVisible() && pBar->hintText() == strLong && pBar->hintLabel()->toolTip() == strLong,
           "the hint area stays, eliding long text with the full text in the hover");
    expect(pBar->minimumSizeHint().width() == nBarMin, "a long hint does not widen the bar", QString::number(pBar->minimumSizeHint().width()) + QStringLiteral(" vs ") + QString::number(nBarMin));
    s1bExpectMinSize(pRig, "inspection setup keeps the window minimum within 1600x900");
    // 20261103 ZJH ⑦ 切装配工位：顶栏回旧样子（五样都回来）、步骤条藏、工具库标题条的「添加工具…」藏；切回来又是检测模式
    pRig->selectStation(kAsm);
    pump(200);
    expect(!pBar->inspectionMode() && pChip->isVisible() && pCombo->isVisible() && pNewAsm->isVisible() && pPrec->isVisible() && pAddTool->isVisible(),
           "assembly station: the bar is back to its old look");
    expect(!pSteps->isVisible() && !pBox->addToolButton()->isVisible(), "assembly station: no step bar, add tool back on the bar");
    pRig->selectStation(kPlain);
    pump(200);
    expect(pBar->inspectionMode() && pSteps->isVisible() && !pChip->isVisible() && !pAddTool->isVisible() && pBox->addToolButton()->isVisible(),
           "back on the inspection station: inspection mode again");
    // 20261103 ZJH ⑧ 工具流程区只剩「工具流程」一页
    // 20261104 ZJH S2：一页时页签条藏起，标题条写「工具流程」、挂「列表 / 画布」两段
    expect(pEd->toolFlowView()->pageTitles() == QStringList({QStringLiteral("工具流程")}) && !pEd->toolFlowView()->tabsShown()
               && pEd->toolFlowView()->regionHeader() && pEd->toolFlowView()->regionHeader()->title() == QStringLiteral("工具流程")
               && pEd->toolFlowView()->flowModeButton(ToolFlowMode::Canvas) && pEd->toolFlowView()->flowModeButton(ToolFlowMode::Canvas)->isVisible(),
           "the tool flow area has a single page under a header with the list / canvas switch",
           pEd->toolFlowView()->pageTitles().join(QLatin1Char(',')));
    if (g_nFails == 0) std::printf("PASS stepbar\n");
    return g_nFails;
}

// 20261103 ZJH S1b 场景 steppages（设计 §4 P1「左栏页签去掉」，原型 judgePage / outputPage / runReadyPage）：点判定 / 输出 / 运行——中间那一格 (1,3,7,7) 换成步骤页、
// 工作区与图集带摘下藏起，步骤条亮那一步；上下限总表在判定页、配方参数和结果在输出页；运行页五行检查单（点一行去那一步）、「试跑一帧」「精度体检」走原顶栏那两颗的路；
// 子页、生产 ⇄ 调机来回步骤页还在、网格不叠；在流程上点工具 / 点「最近一次」的行换回工作区；没有定位工具时点定位 = 工具库只展开那两类；切装配工位步骤页不露
int scenarioStepPages() {
    auto* pRig = new AsmUiRig();   // 20261103 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pPrecCtl = new PrecisionPageController();   // 20261103 ZJH 精度体检页（空钩子：只看入口去没去第四页；故意不释放）
    auto* pPrec = new PrecisionCheckPage(pPrecCtl);
    pRig->pWin->setPrecisionPage(pPrec);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261103 ZJH 真编辑器
    QString strWhy;                                                        // 20261103 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261103 ZJH 图像源
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy);               // 20261103 ZJH 斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strBlob.isEmpty(), "two tools inserted", strWhy);
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());      // 20261103 ZJH 编辑器顶栏
    StepBar* pSteps = pRig->pWin->stepBar();                               // 20261103 ZJH 步骤条
    StepPageFrame* pJudge = pRig->pWin->judgeStepPage();                   // 20261103 ZJH 判定步骤页
    StepPageFrame* pOut = pRig->pWin->outputStepPage();                    // 20261103 ZJH 输出步骤页
    RunReadyPage* pRun = pRig->pWin->runStepPage();                        // 20261103 ZJH 运行步骤页
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());             // 20261103 ZJH 工具库
    QWidget* pWs = pEd->workspaceWidget();                                 // 20261103 ZJH 工作区
    auto* pLimits = pRig->pWin->findChild<LimitSheetPanel*>();             // 20261103 ZJH 上下限总表
    QWidget* pExpose = pEd->exposePage();                                  // 20261103 ZJH 配方参数和结果页
    auto* pSet = pRig->pWin->findChild<ImageSetPanel*>();                  // 20261103 ZJH 图集
    auto* pGrid = qobject_cast<QGridLayout*>(pWs && pWs->parentWidget() ? pWs->parentWidget()->layout() : nullptr);   // 20261103 ZJH 中央区网格
    expect(pBar && pSteps && pJudge && pOut && pRun && pBox && pWs && pLimits && pExpose && pSet && pGrid, "step pages and their parts exist");
    if (!pBar || !pSteps || !pJudge || !pOut || !pRun || !pBox || !pWs || !pLimits || !pExpose || !pSet || !pGrid) return g_nFails;
    auto fnPos = [pGrid](QWidget* w) { return s1bGridPos(pGrid, w); };     // 20261103 ZJH 格子位置
    const QString strNone = QStringLiteral("-1,-1,-1,-1");                 // 20261103 ZJH 不在网格里
    const QString strCell = QStringLiteral("1,3,7,7");                     // 20261103 ZJH 中间那一格
    pEd->focusNode(kPlain, strBlob);   // 20261103 ZJH 先选斑点（工作区那一格是工作区）
    pump(200);
    expect(fnPos(pWs) == strCell && pWs->isVisible() && !pJudge->isVisible() && fnPos(pJudge) == strNone, "workspace first", fnPos(pWs));
    const int nItems = pGrid->count();   // 20261103 ZJH 此刻网格项数（来回摆不许叠）
    // 20261103 ZJH ① 判定：中间那一格换成判定页、工作区摘下藏起；上下限总表在里面看得见；步骤条亮判定
    expect(pSteps->clickStep(InspectStep::Judge), "click judge");
    pump(200);
    expect(fnPos(pJudge) == strCell && pJudge->isVisible() && fnPos(pWs) == strNone && !pWs->isVisible(), "judge page takes the middle cell, workspace hidden",
           fnPos(pJudge) + QStringLiteral(" / ") + fnPos(pWs));
    expect(pJudge->body() == pLimits && pJudge->isAncestorOf(pLimits) && pLimits->isVisible(), "the limit sheet lives in the judge page");
    expect(pJudge->header() && pJudge->header()->title() == QStringLiteral("判定 · 上下限"), "judge page title", pJudge->header() ? pJudge->header()->title() : QString());
    expect(pRig->pWin->shownStepPage() == pJudge && pSteps->currentStep() == InspectStep::Judge, "the step bar lights judge");
    expect(pWs->isAncestorOf(pEd->previewWidget()), "preview never leaves the workspace");
    expect(pGrid->count() == nItems, "the judge page swaps with the workspace, no extra grid items", QString::number(pGrid->count()) + QStringLiteral(" vs ") + QString::number(nItems));
    s1bExpectMinSize(pRig, "judge page keeps the window minimum within 1600x900");
    // 20261103 ZJH ② 输出：配方参数和结果在里面；判定页摘下藏起
    expect(pSteps->clickStep(InspectStep::Output), "click output");
    pump(200);
    expect(fnPos(pOut) == strCell && pOut->isVisible() && fnPos(pJudge) == strNone && !pJudge->isVisible() && fnPos(pWs) == strNone,
           "output page takes the middle cell", fnPos(pOut) + QStringLiteral(" / ") + fnPos(pJudge));
    expect(pOut->body() == pExpose && pOut->isAncestorOf(pExpose) && pExpose->isVisible(), "recipe params and results live in the output page");
    expect(pSteps->currentStep() == InspectStep::Output, "the step bar lights output");
    s1bExpectMinSize(pRig, "output page keeps the window minimum within 1600x900");
    // 20261103 ZJH ③ 运行：五行检查单（前五步）、精度体检露着（接了体检页、工程师有「做标定」）
    expect(pSteps->clickStep(InspectStep::Run), "click run");
    pump(200);
    expect(fnPos(pRun) == strCell && pRun->isVisible() && fnPos(pOut) == strNone && !pOut->isVisible(), "run page takes the middle cell", fnPos(pRun));
    expect(pRun->rowCount() == 5 && pRun->row(0).step == InspectStep::Camera && pRun->row(4).step == InspectStep::Output, "five checklist rows, camera to output",
           QString::number(pRun->rowCount()));
    expect(pRun->rowText(0).contains(QStringLiteral("相机")) && pRun->rowText(0).contains(QStringLiteral("还没取到图")), "the camera row says what is left", pRun->rowText(0));
    expect(pRun->precisionButton()->isVisible() && pRun->trialButton()->isVisible(), "precision check and trial run on the run page");
    expect(pSteps->currentStep() == InspectStep::Run, "the step bar lights run");
    s1bExpectMinSize(pRig, "run page keeps the window minimum within 1600x900");
    // 20261103 ZJH ④ 检查单点「判定」那一行 = 去判定页；再回运行页
    expect(pRun->clickRow(InspectStep::Judge), "click the judge row");
    pump(200);
    expect(pRig->pWin->shownStepPage() == pJudge && pJudge->isVisible() && !pRun->isVisible(), "the checklist row goes to the judge page");
    expect(!pRun->clickRow(InspectStep::Run), "the run step itself is not a checklist row");
    expect(pSteps->clickStep(InspectStep::Run), "back to run");
    pump(200);
    // 20261103 ZJH ⑤ 「试跑一帧」= 顶栏那颗（发同一个信号）；顶栏那颗灰着时它也灰、点了不发
    expect(pumpUntil([pBar] { return pBar->trialRunEnabled(); }, 10000), "trial available");
    auto pnTrial = std::make_shared<int>(0);   // 20261103 ZJH 顶栏「试跑一帧」信号次数
    QObject::connect(pBar, &EditorToolBar::trialRunClicked, pBar, [pnTrial] { ++*pnTrial; });
    pBar->setTrialRunEnabled(false);           // 20261103 ZJH 装作试跑中
    expect(!pRun->trialButton()->isEnabled(), "the run page trial button greys with the bar's");
    pBar->requestTrialRun();                   // 20261103 ZJH 灰着点：不发
    expect(*pnTrial == 0, "a greyed trial does not fire", QString::number(*pnTrial));
    pBar->setTrialRunEnabled(true);            // 20261103 ZJH 回可点
    expect(pRun->trialButton()->isEnabled() && pRun->trialButton()->text() == pBar->trialRunText(), "the run page trial button follows the bar's", pRun->trialButton()->text());
    pRun->trialButton()->click();
    pump(50);
    expect(*pnTrial == 1, "the run page trial goes the editor bar's way", QString::number(*pnTrial));
    expect(pumpUntil([pBar] { return pBar->trialRunEnabled(); }, 20000), "the trial run finishes");
    pump(200);
    // 20261103 ZJH ⑥ 「精度体检」= 顶栏那颗的信号 → 第四页
    auto pnPrec = std::make_shared<int>(0);    // 20261103 ZJH 顶栏「精度体检」信号次数
    QObject::connect(pBar, &EditorToolBar::precisionCheckRequested, pBar, [pnPrec] { ++*pnPrec; });
    expect(pRig->pWin->shownStepPage() == pRun, "still on the run page after the trial");
    pRun->precisionButton()->click();
    pump(300);
    expect(*pnPrec == 1 && pRig->pWin->setupPage() == 3 && pPrec->isVisible(), "the run page precision check goes the editor bar's way to setup page 4",
           QStringLiteral("signals=%1 page=%2").arg(*pnPrec).arg(pRig->pWin->setupPage()));
    // 20261103 ZJH ⑦ 回工作台：还在运行页；生产 ⇄ 调机来回也是；网格不叠
    pRig->pWin->setSetupPage(0);
    pump(300);
    expect(pRig->pWin->shownStepPage() == pRun && fnPos(pRun) == strCell && pRun->isVisible() && fnPos(pWs) == strNone, "back on the workbench: the run page is still there",
           fnPos(pRun));
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    expect(!pRun->isVisible() && fnPos(pRun) == strNone && !pSteps->isVisible(), "run mode: no step page, no step bar", fnPos(pRun));
    pRig->enterSetup();
    expect(pRun->isVisible() && fnPos(pRun) == strCell && pSteps->isVisible(), "setup again: the run page is back", fnPos(pRun));
    expect(pGrid->count() == nItems, "no duplicated grid items after page / mode round trips", QString::number(pGrid->count()) + QStringLiteral(" vs ") + QString::number(nItems));
    // 20261103 ZJH ⑧ 在工具流程上点已选中的斑点：换回工作区（选中没变也换）
    expect(pEd->currentNode() == strBlob, "the blob is still selected", pEd->currentNode());
    expect(pEd->toolFlowView()->clickNode(strBlob), "click the blob on the tool flow");
    pump(200);
    expect(pRig->pWin->shownStepPage() == nullptr && fnPos(pWs) == strCell && pWs->isVisible() && !pRun->isVisible() && fnPos(pRun) == strNone,
           "clicking a tool swaps the workspace back", fnPos(pWs));
    expect(pSteps->currentStep() == InspectStep::Measure, "the step bar lights the blob's step");
    // 20261103 ZJH ⑨ 点「最近一次」里图像源那一行：换回工作区、选中图像源（图集带在工作区下面）
    expect(pSteps->clickStep(InspectStep::Judge), "judge again");
    pump(200);
    RecentRunList* pRecent = pRig->pWin->setupSideColumn() ? pRig->pWin->setupSideColumn()->recentList() : nullptr;   // 20261103 ZJH 「最近一次」
    int nSrcRow = -1;   // 20261103 ZJH 图像源那一行
    for (int i = 0; pRecent && i < pRecent->rowCount(); ++i) {
        if (pRecent->row(i).strNode == strSrc) nSrcRow = i;
    }
    expect(pRecent && nSrcRow >= 0 && pRecent->clickRow(nSrcRow), "click the image source row in recent runs");
    pump(200);
    // 20261104 ZJH P3a：图集收成图下一条（缺省收起）——工作区占满那一格、图集面板摘着，图下那一条露着
    expect(pRig->pWin->shownStepPage() == nullptr && pEd->currentNode() == strSrc && fnPos(pWs) == strCell && fnPos(pSet) == strNone
               && pRig->pWin->imageSetStrip() && pRig->pWin->imageSetStrip()->isVisible() && !pJudge->isVisible(),
           "a recent-runs row swaps the workspace back with the image set strip", fnPos(pWs) + QStringLiteral(" / ") + fnPos(pSet));
    // 20261103 ZJH ⑩ 还没有定位工具：点定位 = 工具库只展开「匹配」「定位」、顶栏说怎么加；中间仍是工作区
    expect(pSteps->steps().value(static_cast<int>(InspectStep::Locate)).eGo == InspectStepGo::Library, "no locate tool yet");
    expect(pSteps->clickStep(InspectStep::Output), "output first");
    pump(150);
    expect(pSteps->clickStep(InspectStep::Locate), "click locate");
    pump(200);
    expect(pBox->expandedCategories() == QStringList({QStringLiteral("匹配"), QStringLiteral("定位")}), "the tool library opens only match and locate",
           pBox->expandedCategories().join(QLatin1Char(',')));
    expect(pBar->hintText().contains(QStringLiteral("定位")), "the editor bar says how to add one", pBar->hintText());
    expect(pRig->pWin->shownStepPage() == nullptr && pWs->isVisible() && !pOut->isVisible(), "the middle cell is the workspace again");
    expect(pSteps->currentStep() == InspectStep::Locate, "the step bar lights locate");
    // 20261104 ZJH P1 变异 M11（选中变了的槽里不换回工作区没被发现：点击路径各自另有一处换回）：摆着判定页时**不经点击**改选中——
    // 程序化选中斑点、点工具库常用签插一把卡尺（编辑器选中新工具）——中间那一格都换回工作区
    expect(pSteps->clickStep(InspectStep::Judge), "judge before a programmatic selection");
    pump(200);
    expect(pRig->pWin->shownStepPage() == pJudge, "the judge page is up");
    pEd->focusNode(kPlain, strBlob);   // 20261104 ZJH 程序化选中（不是点画布 / 清单 / 「最近一次」）
    pump(200);
    expect(pRig->pWin->shownStepPage() == nullptr && fnPos(pWs) == strCell && pWs->isVisible() && !pJudge->isVisible() && fnPos(pJudge) == strNone,
           "a programmatic selection swaps the workspace back", fnPos(pWs));
    expect(pSteps->clickStep(InspectStep::Judge), "judge before a quick tool insert");
    pump(200);
    QPushButton* pCalChip = pBox->quickToolButton(QStringLiteral("Caliper"));   // 20261104 ZJH 常用签「卡尺」
    expect(pCalChip != nullptr && pRig->pWin->shownStepPage() == pJudge, "the caliper chip exists and the judge page is up");
    if (pCalChip) pCalChip->click();                                           // 20261104 ZJH 与人点同一条路：插在选中工具后面、选中新工具
    pump(300);
    const QString strNewCal = pEd->currentNode();   // 20261104 ZJH 新插的卡尺（插完选中它）
    expect(pEd->nodeTypeOf(strNewCal) == QStringLiteral("Caliper") && pRig->pWin->shownStepPage() == nullptr && fnPos(pWs) == strCell && pWs->isVisible()
               && !pJudge->isVisible(),
           "inserting a tool from a quick chip selects it and swaps the workspace back", strNewCal);
    // 20261104 ZJH P1 变异 M12（进判定页不重建总表没被发现）：判定页没露时总表该有的行变了——图集统计在总表不可见时进来（它只在可见时当场重建）；
    // 再点「判定」：总表是新的行（进页那一刻按当前工位重建）
    expect(!pLimits->isVisible() && !pLimits->hasRowsFor(strNewCal), "the limit sheet is hidden and has no row for the new caliper yet");
    ItemStats stat;                                    // 20261104 ZJH 新卡尺「宽度」的一份图集统计
    stat.strStation = kPlain;                          // 20261104 ZJH 工位
    stat.strNode = strNewCal;                          // 20261104 ZJH 节点
    stat.strName = QStringLiteral("宽度");             // 20261104 ZJH 项名（同卡尺算子）
    stat.strSource = strNewCal + QStringLiteral(".value");   // 20261104 ZJH 来源「节点.字段」（卡尺的限值键是裸 min / max）
    stat.strUnit = QStringLiteral("px");               // 20261104 ZJH 单位
    stat.n = 3;                                        // 20261104 ZJH 三个样本
    stat.nImages = 3;                                  // 20261104 ZJH 三张图
    stat.dMin = 39.0;                                  // 20261104 ZJH 最小
    stat.dMax = 41.0;                                  // 20261104 ZJH 最大
    stat.dMean = 40.0;                                 // 20261104 ZJH 均值
    pRig->pWin->setImageSetStats(kPlain, {stat});      // 20261104 ZJH 总表不可见：不当场重建
    pump(100);
    expect(!pLimits->hasRowsFor(strNewCal), "stats arriving while the sheet is hidden do not rebuild it (precondition)");
    expect(pSteps->clickStep(InspectStep::Judge), "judge after the stats came in");
    pump(200);
    expect(pRig->pWin->shownStepPage() == pJudge && pLimits->isVisible() && pLimits->hasRowsFor(strNewCal), "entering the judge page rebuilds the sheet with the new rows");
    expect(pSteps->steps().value(static_cast<int>(InspectStep::Judge)).state == InspectStepState::Done, "the judge step counts the new row",
           pSteps->steps().value(static_cast<int>(InspectStep::Judge)).strWhy);
    // 20261103 ZJH ⑪ 切装配工位：步骤页不露；切回来先看工作区
    expect(pSteps->clickStep(InspectStep::Output), "output again");
    pump(150);
    pRig->selectStation(kAsm);
    pump(200);
    expect(!pOut->isVisible() && fnPos(pOut) == strNone && !pJudge->isVisible() && !pRun->isVisible(), "assembly station: no step page", fnPos(pOut));
    pRig->selectStation(kPlain);
    pump(200);
    expect(pRig->pWin->shownStepPage() == nullptr && pWs->isVisible() && !pOut->isVisible(), "back on the inspection station: the workspace");
    if (g_nFails == 0) std::printf("PASS steppages\n");
    return g_nFails;
}

// 20261103 ZJH S1b 场景 stepentries（设计 §4 P1「原第二行其余按钮的去处」）：左栏工位列表「加工位 ▾」菜单——「加检测工位…」走原加工位框、
// 「新建装配工位」走原顶栏那颗（进第三页；字与显隐同规则）；点按钮弹菜单不阻塞；编辑器顶栏那颗检测工位藏、装配工位露；
// 工具库标题条「添加工具…」走原顶栏那颗的信号（开选工具框）；装配工位那颗回顶栏
int scenarioStepEntries() {
    auto* pRig = new AsmUiRig();   // 20261103 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;   // 20261103 ZJH 向导钩子里用
    AsmWizardHooks wh;    // 20261103 ZJH 只看入口去没去第三页（同 scenarioWizardRobotChan 的口径）
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261103 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    auto pnAdd = std::make_shared<int>(0);   // 20261103 ZJH 加工位钩子被调的次数（取消了不该调）
    RunWindow::StationEditUiHooks sh;        // 20261103 ZJH 加工位钩子（有它「加检测工位…」才露）
    sh.fnAdd = [pnAdd](const NewStationRow&, QString*) { ++*pnAdd; return false; };
    pRig->pWin->setStationEditHooks(sh);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    SetupStationList* pList = pRig->pWin->setupStationList();   // 20261103 ZJH 左栏工位列表
    FlowEditController* pEd = pRig->pEditor.get();              // 20261103 ZJH 真编辑器
    auto* pBar = qobject_cast<EditorToolBar*>(pEd->toolBarWidget());   // 20261103 ZJH 编辑器顶栏
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());         // 20261103 ZJH 工具库
    expect(pList && pBar && pBox, "station list, editor bar and tool library exist");
    if (!pList || !pBar || !pBox) return g_nFails;
    // 20261103 ZJH ① 「加工位 ▾」露着；菜单两项都露（有加工位钩子、接了向导页）
    expect(pList->addButton()->isVisible() && pList->addButton()->menu() == pList->addMenu(), "the add button carries the menu (its own drop-down arrow)", pList->addButton()->text());
    expect(pList->addStationAction()->isVisible() && pList->addStationAction()->text() == QStringLiteral("加检测工位…"), "the menu offers adding an inspection station",
           pList->addStationAction()->text());
    expect(pList->newAssemblyAction()->isVisible() && pList->newAssemblyAction()->text() == QStringLiteral("新建装配工位"), "the menu offers a new assembly station",
           pList->newAssemblyAction()->text());
    expect(pList->addMenu()->actions().contains(pList->addStationAction()) && pList->addMenu()->actions().contains(pList->newAssemblyAction()), "both items are in the menu");
    // 20261103 ZJH ② 按下按钮弹菜单（QPushButton::setMenu：菜单在自己的事件循环里开着——150 ms 后看一眼再关掉；3 s 兜底关，不让场景挂住）
    auto pbPopped = std::make_shared<bool>(false);   // 20261103 ZJH 菜单弹出来过没有
    QTimer::singleShot(150, pList, [pList, pbPopped] {
        *pbPopped = pList->addMenu()->isVisible();   // 20261103 ZJH 此刻开着
        pList->addMenu()->close();                   // 20261103 ZJH 关掉（click 返回）
    });
    QTimer::singleShot(3000, pList, [pList] { pList->addMenu()->close(); });   // 20261103 ZJH 兜底
    pList->addButton()->showMenu();   // 20261103 ZJH 与按下按钮同一条路（QAbstractButton::click 不发 pressed，不弹菜单）
    pumpUntil([pbPopped] { return *pbPopped; }, 1000);   // 20261103 ZJH 等那一眼（菜单在自己的事件循环里开着时 showMenu 返回前已看过）
    expect(*pbPopped && !pList->addMenu()->isVisible(), "pressing the add button pops the menu");
    // 20261103 ZJH ③ 编辑器顶栏那颗在检测工位藏着；字与菜单那一项同一套规则
    auto* pEntry = pBar->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));   // 20261103 ZJH 原顶栏「新建装配工位」
    expect(pEntry && !pEntry->isVisible(), "the editor bar entry is hidden on an inspection station");
    // 20261103 ZJH ④ 菜单「新建装配工位」= 原顶栏那颗：进第三页
    pList->newAssemblyAction()->trigger();
    pump(400);
    expect(pRig->pWin->setupPage() == 2 && pWiz->isVisible(), "the menu item opens the assembly wizard page", QString::number(pRig->pWin->setupPage()));
    pRig->pWin->setSetupPage(0);
    pump(300);
    // 20261103 ZJH ⑤ 菜单「加检测工位…」= 原「加工位」那条路：开加工位框（取消：钩子不调、工位数不变）
    const int nStations = static_cast<int>(pRig->sol.stations.size());   // 20261103 ZJH 此刻工位数
    auto pstrModal = std::make_shared<QString>();   // 20261103 ZJH 弹出来的框的类名
    s1bRejectNextModal(pstrModal);
    pList->addStationAction()->trigger();
    pump(200);
    expect(pstrModal->contains(QStringLiteral("AddStationDialog")), "the menu item opens the add station dialog", *pstrModal);
    expect(*pnAdd == 0 && static_cast<int>(pRig->sol.stations.size()) == nStations, "cancelled: nothing added");
    // 20261103 ZJH ⑥ 装配工位：顶栏那颗露、字与菜单项一样、点了同样进第三页；菜单那一项照样在
    pRig->selectStation(kAsm);
    pump(200);
    expect(pEntry && pEntry->isVisible() && pEntry->text() == pList->newAssemblyAction()->text(), "assembly station: the editor bar entry is back with the same text",
           pEntry ? pEntry->text() : QString());
    if (pEntry) pEntry->click();
    pump(400);
    expect(pRig->pWin->setupPage() == 2, "the editor bar entry still opens the wizard page", QString::number(pRig->pWin->setupPage()));
    pRig->pWin->setSetupPage(0);
    pump(300);
    // 20261104 ZJH P1 评审第 4 条：装配排法不动——「加工位」是原来那颗普通按钮（不挂菜单：新建装配工位只在顶栏那一份），点一下直接开加工位框
    expect(pList->addButton()->isVisible() && pList->addButton()->menu() == nullptr && pList->addButton()->text() == QStringLiteral("加工位"),
           "assembly station: add station is the old plain button (no menu)", pList->addButton()->menu() ? QStringLiteral("has a menu") : pList->addButton()->text());
    {
        auto pstrAsmModal = std::make_shared<QString>();   // 20261104 ZJH 弹出来的框的类名
        s1bRejectNextModal(pstrAsmModal);
        pList->addButton()->click();                       // 20261104 ZJH 与人点同一条路（没有菜单：clicked 直接报）
        pump(200);
        expect(pstrAsmModal->contains(QStringLiteral("AddStationDialog")) && *pnAdd == 0, "assembly station: one click opens the add station dialog directly",
               *pstrAsmModal);
    }
    pRig->selectStation(kPlain);
    pump(200);
    // 20261104 ZJH 回检测工位：又是「加工位 ▾」菜单
    expect(pList->addButton()->isVisible() && pList->addButton()->menu() == pList->addMenu(), "back on the inspection station: the add button carries the menu again");
    // 20261103 ZJH ⑦ 工具库标题条「添加工具…」（检测工位露、在标题条上）= 原顶栏那颗的信号、开选工具框（取消不加）
    QPushButton* pLibAdd = pBox->addToolButton();   // 20261103 ZJH 标题条上那颗
    expect(pLibAdd && pLibAdd->isVisible() && pBox->regionHeader()->isAncestorOf(pLibAdd) && pLibAdd->text() == QStringLiteral("添加工具…"),
           "add tool sits on the tool library header");
    auto pnAddTool = std::make_shared<int>(0);   // 20261103 ZJH 顶栏「添加工具」信号次数
    QObject::connect(pBar, &EditorToolBar::addToolClicked, pBar, [pnAddTool] { ++*pnAddTool; });
    const int nNodes = static_cast<int>(pEd->toolFlowView()->flow().nodes.size());   // 20261103 ZJH 此刻工具数
    auto pstrPicker = std::make_shared<QString>();   // 20261103 ZJH 弹出来的选工具框类名
    s1bRejectNextModal(pstrPicker);
    if (pLibAdd) pLibAdd->click();
    pump(200);
    expect(*pnAddTool == 1 && pstrPicker->contains(QStringLiteral("ToolPicker")), "the library button goes the editor bar's way to the tool picker",
           QStringLiteral("signals=%1 dialog=%2").arg(*pnAddTool).arg(*pstrPicker));
    expect(static_cast<int>(pEd->toolFlowView()->flow().nodes.size()) == nNodes, "cancelled: no tool added");
    // 20261103 ZJH ⑧ 装配工位：工具库那颗藏、顶栏那颗回来
    pRig->selectStation(kAsm);
    pump(200);
    QPushButton* pBarAdd = nullptr;   // 20261103 ZJH 顶栏「添加工具…」
    for (QPushButton* p : pBar->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("添加工具…")) pBarAdd = p;
    }
    expect(pLibAdd && !pLibAdd->isVisible() && pBarAdd && pBarAdd->isVisible(), "assembly station: add tool back on the editor bar");
    if (g_nFails == 0) std::printf("PASS stepentries\n");
    return g_nFails;
}

// 20261104 ZJH P1 评审第 8 条场景 stepcommit：工作区里一个数值框正在输入（有焦点、改了字没回车）时点步骤条「判定」——
// 先交值（写进方案、一步可撤销）再摆判定页；不崩；中间那一格 (1,3) 只有判定页一项（工作区没被交值引起的重入摆回来）；网格项数不变；预览条不离开工作区
int scenarioStepCommit() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 方案会话的撤销栈（故意不释放：同组合根，活得比编辑器久）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261104 ZJH 真编辑器
    QString strWhy;                                                        // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);           // 20261104 ZJH 卡尺（有数值页签）
    pump(300);
    expect(!strSrc.isEmpty() && !strCal.isEmpty(), "two tools inserted", strWhy);
    StepBar* pSteps = pRig->pWin->stepBar();                               // 20261104 ZJH 步骤条
    StepPageFrame* pJudge = pRig->pWin->judgeStepPage();                   // 20261104 ZJH 判定步骤页
    ToolWorkspace* pTw = pEd->toolWorkspace();                             // 20261104 ZJH 工作区（数值页签的主人）
    QWidget* pWs = pEd->workspaceWidget();                                 // 20261104 ZJH 工作区那一格的部件
    auto* pGrid = qobject_cast<QGridLayout*>(pWs && pWs->parentWidget() ? pWs->parentWidget()->layout() : nullptr);   // 20261104 ZJH 中央区网格
    expect(pSteps && pJudge && pTw && pWs && pGrid, "step bar, judge page, workspace and grid exist");
    if (!pSteps || !pJudge || !pTw || !pWs || !pGrid) return g_nFails;
    pEd->focusNode(kPlain, strCal);   // 20261104 ZJH 选中卡尺：工作区摆它的页签
    pump(200);
    // 20261104 ZJH 卡尺缺省露的页签里没有数值框（边极性 / 量测模式 / 取边是下拉）：加一个「量测值上限」卡（20261104 ZJH P2b：检测排法没有「+」，
    // 走卡片右键「加到卡片上」那一项——与原来在「+」里选一项同一个 addParamTab）
    expect(pTw->addParamTab(QStringLiteral("max")), "add the upper limit tab from +");
    pump(200);
    // 20261104 ZJH 「量测值上限」那个数值页签（缺省不限 = 1e9）：敲一个 50
    QString strTab;                          // 20261104 ZJH 页签标识
    const QString strKey = QStringLiteral("max");   // 20261104 ZJH 参数键
    const double dNew = 50.0;                // 20261104 ZJH 要敲进去的值（与缺省的不限不同）
    for (const WsParamTab& t : pTw->model().vecParams) {
        if (t.eKind == WsTabKind::Number && t.strKey == strKey) strTab = t.tabId();   // 20261104 ZJH 找到这个数值页签
    }
    expect(!strTab.isEmpty(), "the caliper has the upper limit number tab", pTw->model().strNode);
    if (strTab.isEmpty()) return g_nFails;
    // 20261104 ZJH 方案里这一项此刻的值（没写 = 空）
    auto fnLive = [pRig, strCal, strKey] {
        const qv::StationDef* pSt = pRig->sol.station(kPlain);
        const qv::FlowNode* pN = pSt ? pSt->flow.node(strCal) : nullptr;
        return pN ? pN->params.value(strKey) : QVariant();
    };
    const QVariant varBefore = fnLive();                   // 20261104 ZJH 改之前
    const int nUndo0 = pSession->stack()->index();          // 20261104 ZJH 撤销栈此刻的位置
    const int nItems = pGrid->count();                      // 20261104 ZJH 网格项数（摆来摆去不许叠）
    // 20261104 ZJH 敲了数、没回车：框开着、拿着焦点
    pRig->pWin->activateWindow();
    pump(50);
    expect(pTw->beginNumberEdit(strTab, QString()) && pTw->numberEditing(), "open the numeric box");
    pump(50);
    if (QWidget* pInline = pTw->inlineEditor()) {   // 20261104 ZJH 与人敲键同一条路：逐个字符按下（框里的字算「改过」）
        for (const QChar ch : QString::number(dNew, 'g', 12)) {
            QKeyEvent evKey(QEvent::KeyPress, 0, Qt::NoModifier, QString(ch));   // 20261104 ZJH 一个字符
            QApplication::sendEvent(pInline, &evKey);
        }
    }
    pump(50);
    auto* pInlineEdit = qobject_cast<QLineEdit*>(pTw->inlineEditor());   // 20261104 ZJH 行内输入框
    expect(pInlineEdit && pInlineEdit->text() == QString::number(dNew, 'g', 12) && pTw->numberEditing(), "a new value typed, not committed yet",
           pInlineEdit ? pInlineEdit->text() : QString());
    std::printf("info focus inline=%d\n", (pTw->inlineEditor() && QApplication::focusWidget() == pTw->inlineEditor()) ? 1 : 0);   // 20261104 ZJH 记一笔焦点在不在框里
    // 20261104 ZJH 点「判定」（步骤条不拿焦点：与人点同一条路）
    expect(pSteps->clickStep(InspectStep::Judge), "click judge while typing");
    pump(300);
    const QVariant varAfter = fnLive();   // 20261104 ZJH 点完之后
    expect(std::abs(varAfter.toDouble() - dNew) < 1e-9, "the typed value is written into the solution",
           varBefore.toString() + QStringLiteral(" -> ") + varAfter.toString() + QStringLiteral(" (typed ") + QString::number(dNew, 'g', 12) + QLatin1Char(')'));
    expect(pSession->stack()->index() == nUndo0 + 1 && pSession->canUndo(), "as one undo step", QString::number(pSession->stack()->index() - nUndo0));
    expect(!pTw->numberEditing(), "the numeric box is closed");
    expect(pRig->pWin->shownStepPage() == pJudge && pJudge->isVisible() && !pWs->isVisible() && s1bGridPos(pGrid, pJudge) == QStringLiteral("1,3,7,7"),
           "the judge page is shown in the middle cell", s1bGridPos(pGrid, pJudge) + QStringLiteral(" / ws ") + s1bGridPos(pGrid, pWs));
    int nAtCell = 0;   // 20261104 ZJH 从 (1,3) 起的格子里有几项
    for (int i = 0; i < pGrid->count(); ++i) {
        int r = -1, c = -1, rs = -1, cs = -1;      // 20261104 ZJH 这一项的位置
        pGrid->getItemPosition(i, &r, &c, &rs, &cs);
        if (r == 1 && c == 3) ++nAtCell;           // 20261104 ZJH 落在中间那一格
    }
    expect(nAtCell == 1 && pGrid->count() == nItems, "the middle cell holds exactly one item, no duplicates",
           QStringLiteral("at cell %1, items %2 vs %3").arg(nAtCell).arg(pGrid->count()).arg(nItems));
    expect(pWs->isAncestorOf(pEd->previewWidget()), "preview never leaves the workspace");
    // 20261104 ZJH 撤一步：值回去；判定页照样摆着、不崩
    expect(pSession->undo(&strWhy), "undo the typed value", strWhy);
    pump(200);
    expect(fnLive() == varBefore, "undo puts the old value back", fnLive().toString());
    // 20261104 ZJH 一次选中只动一回那一格（评审第 8 条「一次选中里那一格连摆多次，合成一次」）：摆着判定页时点「最近一次」里图像源那一行——
    // 换回工作区 + 选中图像源（工作区让出 2 行、图集带摆在下面）合成一回；原来先按旧选中摆回工作区（7 行）、选中变了再摆一回（5 行 + 图集带）
    expect(pSteps->clickStep(InspectStep::Judge), "judge again");
    pump(200);
    RecentRunList* pRecent = pRig->pWin->setupSideColumn() ? pRig->pWin->setupSideColumn()->recentList() : nullptr;   // 20261104 ZJH 「最近一次」
    int nSrcRow = -1;   // 20261104 ZJH 图像源那一行
    for (int i = 0; pRecent && i < pRecent->rowCount(); ++i) {
        if (pRecent->row(i).strNode == strSrc) nSrcRow = i;   // 20261104 ZJH 找到
    }
    const int nPlace0 = pRig->pWin->benchCellPlacements();   // 20261104 ZJH 点之前那一格动过几回
    expect(pRig->pWin->shownStepPage() == pJudge && pRecent && nSrcRow >= 0 && pRecent->clickRow(nSrcRow), "click the image source row while the judge page is up");
    pump(200);
    // 20261104 ZJH P3a：图集带缺省收起——工作区占满那一格、图下那一条露着
    expect(pRig->pWin->shownStepPage() == nullptr && pEd->currentNode() == strSrc && s1bGridPos(pGrid, pWs) == QStringLiteral("1,3,7,7")
               && pRig->pWin->imageSetStrip() && pRig->pWin->imageSetStrip()->isVisible(),
           "the workspace is back with the image set strip", s1bGridPos(pGrid, pWs));
    expect(pRig->pWin->benchCellPlacements() - nPlace0 == 1, "leaving the step page and selecting the image source place the middle cell once",
           QString::number(pRig->pWin->benchCellPlacements() - nPlace0));
    // 20261104 ZJH 样子没变不动：流程框上的结果换了（同一份流程、选中没变）——那一格一回都不动
    const int nPlace1 = pRig->pWin->benchCellPlacements();   // 20261104 ZJH 此刻那一格动过几回
    qv::NodeBrief bSrc;   // 20261104 ZJH 图像源合格
    bSrc.strNode = strSrc;
    bSrc.bOk = true;
    pEd->toolFlowView()->setBriefs({bSrc}, true);   // 20261104 ZJH 经 runStateChanged 走一遍右栏、图集带、步骤条
    pump(100);
    expect(pRig->pWin->benchCellPlacements() == nPlace1, "a run state change with the same selection does not touch the cell",
           QString::number(pRig->pWin->benchCellPlacements() - nPlace1));
    // 20261104 ZJH 选回卡尺：图集带摘掉、工作区回 7 行——一回。20261104 ZJH P3a：图集带缺省收起，图像源与卡尺那一格都是 7 行——
    // 网格一回都不动，只藏图下那一条（工作区里嵌着原生 HALCON 窗口：样子没变不重摆）
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(s1bGridPos(pGrid, pWs) == QStringLiteral("1,3,7,7") && pRig->pWin->benchCellPlacements() == nPlace1 && pRig->pWin->imageSetStrip()
               && !pRig->pWin->imageSetStrip()->isVisible(),
           "selecting the caliper hides the strip without touching the cell",
           s1bGridPos(pGrid, pWs) + QStringLiteral(" / ") + QString::number(pRig->pWin->benchCellPlacements() - nPlace1));
    // 20261104 ZJH P3a：选回图像源、展开图集：那一格让出两行——一回；选回卡尺：还回去——一回
    pEd->focusNode(kPlain, strSrc);
    pump(200);
    const int nPlace2 = pRig->pWin->benchCellPlacements();   // 20261104 ZJH 展开之前
    if (pRig->pWin->imageSetStrip()) pRig->pWin->imageSetStrip()->clickToggle();
    pump(200);
    expect(s1bGridPos(pGrid, pWs) == QStringLiteral("1,3,5,7") && pRig->pWin->benchCellPlacements() - nPlace2 == 1, "expanding the image set places the cell once",
           s1bGridPos(pGrid, pWs) + QStringLiteral(" / ") + QString::number(pRig->pWin->benchCellPlacements() - nPlace2));
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(s1bGridPos(pGrid, pWs) == QStringLiteral("1,3,7,7") && pRig->pWin->benchCellPlacements() - nPlace2 == 2, "selecting the caliper with the set expanded places the cell once",
           s1bGridPos(pGrid, pWs) + QStringLiteral(" / ") + QString::number(pRig->pWin->benchCellPlacements() - nPlace2));
    if (g_nFails == 0) std::printf("PASS stepcommit\n");
    return g_nFails;
}

// 20261011 ZJH Q2c-T9：模板制作页的假评估器——不跑流程，线上与候选一律 0.92（回测必过；真评估器的口径由 TestTemplateEval 钉）
class TplPageFakeEvaluator : public ITemplateEvaluator {
public:
    EvalOutcome evaluate(const EvalTarget& t, const HalconCpp::HImage&) override {
        EvalOutcome o;
        o.bRan = true;                         // 20261011 ZJH 跑成了
        o.dScore = 0.92;                       // 20261011 ZJH 固定分
        o.bFound = o.dScore >= t.dThreshold;   // 20261011 ZJH 与门限比
        return o;                              // 20261011 ZJH 线上、候选、训练图都一样
    }
};

// 20261011 ZJH 一张灰度 nGray 的 640×480 图（参考图 50、当前帧 80）
HalconCpp::HImage tplGrayImage(int nGray) {
    HalconCpp::HImage img;
    img.GenImageConst("byte", 640, 480);
    return img.ScaleImage(0.0, static_cast<double>(nGray));   // 20261011 ZJH 0 × 原值 + nGray
}

// 20261011 ZJH 顶栏里按字找按钮（两段切换与老「模板设置」键都是顶栏的私有成员）；没有返回空
QPushButton* topButton(RunWindow* pWin, const QString& strText) {
    TopBar* pTop = pWin->findChild<TopBar*>();
    if (!pTop) return nullptr;   // 20261011 ZJH 没有顶栏
    for (QPushButton* p : pTop->findChildren<QPushButton*>()) {
        if (p->text() == strText) return p;   // 20261011 ZJH 字对上
    }
    return nullptr;
}

// 20261011 ZJH Q2c-T9：调机态第二页「模板制作」（设计 §7）——两段切换、整块占满、清单分组、选条目、换来源、拖框进草稿、训练出版本、回工作台
int scenarioTplPage() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    // 20261011 ZJH 窗口宽度探针：窗口实宽、中央最小宽、顶栏最小宽（窗口一旦被最小尺寸撑开就不会自己缩回，所以各步都看）
    int nMaxCentralMin = 0;   // 20261011 ZJH 各步里中央最小宽的最大值
    auto fnWidths = [pRig, &nMaxCentralMin](const char* szWhen) {
        QWidget* pC = pRig->pWin->centralWidget();
        TopBar* pTop = pRig->pWin->findChild<TopBar*>();
        const int nMin = pC ? pC->minimumSizeHint().width() : -1;
        nMaxCentralMin = std::max(nMaxCentralMin, nMin);
        std::printf("info width %s win=%d central-min=%d top-min=%d\n", szWhen, pRig->pWin->width(), nMin, pTop ? pTop->minimumSizeHint().width() : -1);
    };
    fnWidths("setup");
    // 20261011 ZJH 检测工位搭「图像源 → 形状匹配」，形状匹配带参考图与模型框（训过、没有版本记录的样子）
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strShape = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
    pump(200);
    expect(!strShape.isEmpty(), "shape match inserted", strWhy);
    if (strShape.isEmpty()) return 1;
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strShape);   // 20261011 ZJH 参考图（相对 recipes）
    const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QDir().mkpath(QFileInfo(strAbs).absolutePath());
    tplGrayImage(50).WriteImage("png", 0, strAbs.toStdString().c_str());
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("refImage"), strRel, pRig->registry, &strWhy), "refImage set", strWhy);
    const QVariantMap roi{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 100.0}, {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 400.0}};
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("modelRoi"), roi, pRig->registry, &strWhy), "modelRoi set", strWhy);
    const QString strKey = kPlain + QLatin1Char('/') + strShape;   // 20261011 ZJH 条目键
    // 20261011 ZJH 控制器 + 页面（钩子同组合根，评估器换假的；没有生产图 → 回测只核训练图）
    TemplatePageHooks h;
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261011 ZJH 没有生产图
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->hoImage = tplGrayImage(80);
        return p;
    };
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("uichild"); };
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    h.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261011 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);                                    // 20261011 ZJH 窗口收下当子部件
    pRig->pWin->setTemplatePage(pPage);
    pump(150);
    fnWidths("page-attached");
    // 20261011 ZJH 顶栏：调机态两段「工作台 | 模板制作」露面，老「模板设置」键藏起
    QPushButton* pBtnWork = topButton(pRig->pWin.get(), QStringLiteral("工作台"));
    QPushButton* pBtnTpl = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));
    QPushButton* pBtnOld = topButton(pRig->pWin.get(), QStringLiteral("模板设置"));
    // 20261103 ZJH U4（11-02 裁定「模板就地」）：「模板制作」页签不再露面——模板在工作台上就地做；整页留给向导等（本场景用藏着的那颗按钮进）
    expect(pBtnWork && pBtnTpl && pBtnWork->isVisible() && !pBtnTpl->isVisible(), "workbench segment shown, no template page segment in setup mode");
    expect(!pBtnOld || !pBtnOld->isVisible(), "old node-setup key hidden in setup mode");
    if (!pBtnWork || !pBtnTpl) return 1;
    expect(pBtnWork->isChecked() && !pBtnTpl->isChecked(), "workbench segment pressed first");
    // 20261011 ZJH 点「模板制作」：整块占满（0,0 起 8 行 × 12 列）、工作台部件统统摘下藏起
    pBtnTpl->click();
    pump(300);
    auto* pGrid = qobject_cast<QGridLayout*>(pPage->parentWidget() ? pPage->parentWidget()->layout() : nullptr);
    expect(pGrid != nullptr, "panel grid found");
    if (!pGrid) return 1;
    // 20261011 ZJH 某部件在网格里的（行, 列, 跨行, 跨列）；不在 = 全 -1
    auto fnPos = [pGrid](QWidget* w) {
        const int nIdx = w ? pGrid->indexOf(w) : -1;
        int r = -1, c = -1, rs = -1, cs = -1;
        if (nIdx >= 0) pGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);
        return QString::number(r) + QLatin1Char(',') + QString::number(c) + QLatin1Char(',') + QString::number(rs) + QLatin1Char(',') + QString::number(cs);
    };
    QWidget* pFlow = pRig->pEditor->toolFlowWidget();
    QWidget* pWs = pRig->pEditor->workspaceWidget();
    fnWidths("page-shown");
    expect(fnPos(pPage) == QStringLiteral("0,0,8,12") && pPage->isVisible(), "template page fills the panel grid", fnPos(pPage));
    expect(!pFlow->isVisible() && !pWs->isVisible() && !pRig->pEditor->propsWidget()->isVisible() && !pRig->pEditor->toolBoxWidget()->isVisible(),
           "workbench widgets hidden on the template page");
    expect(fnPos(pFlow) == QStringLiteral("-1,-1,-1,-1") && fnPos(pWs) == QStringLiteral("-1,-1,-1,-1"), "workbench taken out of the grid");
    expect(pBtnTpl->isChecked() && !pBtnWork->isChecked(), "template segment pressed");
    expect(pPage->listWidget()->isVisible() && pPage->strip()->isVisible(), "list and image columns shown");
    // 20261011 ZJH 清单按工位分组：组标题是工位名、下面一条形状匹配（清单按签名重建，条目指针每次重新找）
    auto fnEntry = [pPage, strKey]() -> QTreeWidgetItem* {
        QTreeWidget* pTree = pPage->listWidget();
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* pG = pTree->topLevelItem(i);
            for (int j = 0; j < pG->childCount(); ++j) {
                if (pG->child(j)->data(0, Qt::UserRole).toString() == strKey) return pG->child(j);   // 20261011 ZJH 键对上
            }
        }
        return nullptr;
    };
    pumpUntil([&] { return fnEntry() != nullptr; }, 3000);
    QTreeWidgetItem* pEntry = fnEntry();
    expect(pEntry != nullptr && pEntry->parent() && pEntry->parent()->text(0).contains(kPlain), "entry listed under its station group");
    if (!pEntry) return 1;
    // 20261011 ZJH 选中（与鼠标点同一条路：currentItemChanged）→ 中图有图、评估回来；图的来历是训练图
    pPage->listWidget()->setCurrentItem(pEntry);
    expect(pumpUntil([&] { return pCtl->image().IsInitialized() && pCtl->lastEval().bRan; }, 10000), "entry selected: image loaded and evaluated");
    pump(100);
    std::printf("info selected caption=%s status=%s title=%s\n", qPrintable(pPage->imageShown()), qPrintable(pPage->statusShown()), qPrintable(pPage->sideTitle()));
    expect(pPage->imageShown().contains(QStringLiteral("训练图")), "caption says training image", pPage->imageShown());
    expect(!pPage->sideTitle().isEmpty() && pPage->sideTitle() == fnEntry()->text(0), "side title is the selected entry", pPage->sideTitle());
    expect(fnEntry()->text(1) == QStringLiteral("未登记") && pPage->versionRowCount() == 0, "trained without versions: unregistered, no version rows");
    expect(pPage->statusShown().contains(QStringLiteral("线上用")), "status says what is online", pPage->statusShown());
    // 20261026 ZJH P2-t2：图下沿效果条有结论（找到 / 没找到）与信息（没登记版本说未登记）
    expect(pPage->effectBar() != nullptr && pPage->effectBar()->isVisible() && !pPage->effectBar()->verdictText().isEmpty()
               && pPage->effectBar()->verdictText().startsWith(QStringLiteral("找到")) == pCtl->lastEval().bFound,
           "the effect bar under the image has a verdict that matches the evaluation", pPage->effectBar() ? pPage->effectBar()->verdictText() : QString());
    expect(!pCtl->lastEval().bFound || !pPage->referenceContoursShown(), "found: no red reference contours");
    expect(pPage->effectBar() && pPage->effectBar()->infoText().contains(QStringLiteral("未登记")), "the effect bar says the model is unregistered",
           pPage->effectBar() ? pPage->effectBar()->infoText() : QString());
    // 20261011 ZJH Q2c 评审 F2：右栏数值框改值按回车——编辑器不能在自己的信号里被删掉（Qt 发完 editingFinished 还要发 returnPressed）
    {
        auto* pSpin = qobject_cast<QDoubleSpinBox*>(pPage->liveEditor(QStringLiteral("minScore")));
        expect(pSpin != nullptr, "side panel has the minScore editor");
        if (!pSpin) return 1;
        pSpin->setFocus();
        pSpin->setValue(0.61);
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(pSpin, &press);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(pSpin, &release);
        pump(300);
        const double dNow = pRig->sol.station(kPlain)->flow.node(strShape)->params.value(QStringLiteral("minScore")).toDouble();
        expect(std::abs(dNow - 0.61) < 1e-6, "Enter in the side panel writes the live param (no crash)", QString::number(dNow));
        auto* pSpin2 = qobject_cast<QDoubleSpinBox*>(pPage->liveEditor(QStringLiteral("minScore")));
        expect(pSpin2 && std::abs(pSpin2->value() - 0.61) < 1e-6, "editor shows the written value");
    }
    // 20261026 ZJH P2-t1：右栏建模参数一行一个编辑器 + 自动勾——层数缺省 0 = 自动（勾着、写着自动）；取消勾进草稿（写保底层数）、勾回去草稿空了
    // 20261026 ZJH P2-t4：调机态页面开着「改了马上重训」——这一段只核草稿，先关掉（重训另有控制器用例），收尾开回来
    expect(pCtl->liveRetrain() && !pCtl->gateWorse(), "the commissioning page retrains on change and lets worse go live");
    pCtl->setLiveRetrain(false);
    {
        auto* pAuto = pPage->findChild<QCheckBox*>(QStringLiteral("tplAuto_numLevels"));
        expect(pAuto != nullptr && pAuto->isChecked() && pAuto->isEnabled(), "side panel has the auto tick for the pyramid levels, ticked");
        auto* pValue = pPage->findChild<QLabel*>(QStringLiteral("tplModel_numLevels"));
        expect(pValue != nullptr && pValue->text().contains(QStringLiteral("自动")), "an auto row says it is automatic", pValue ? pValue->text() : QString());
        if (!pAuto) return 1;
        pAuto->setChecked(false);
        pump(200);
        expect(pCtl->draft().modelParams.contains(QStringLiteral("numLevels")) && pCtl->draft().modelParams.value(QStringLiteral("numLevels")).toInt() > 0,
               "unticking auto puts a fixed level count into the draft");
        auto* pSpin = pPage->findChild<QSpinBox*>(QStringLiteral("tplModel_numLevels"));
        expect(pSpin != nullptr && pSpin->value() > 0, "the row now has an editor with that value");
        auto* pAuto2 = pPage->findChild<QCheckBox*>(QStringLiteral("tplAuto_numLevels"));
        expect(pAuto2 != nullptr && !pAuto2->isChecked(), "the tick is off after the rebuild");
        if (!pAuto2) return 1;
        pAuto2->setChecked(true);
        pump(200);
        expect(!pCtl->draft().dirty(), "ticking auto again leaves nothing in the draft");
        auto* pAdv = pPage->findChild<QPushButton*>(QStringLiteral("tplModelAdvancedToggle"));
        // 20261104 ZJH P3b：高级几行与别的参数同一张网格（「自动」一列对齐）——没有单独的「高级」容器了，看那几行自己露没露
        auto* pAdvAuto = pPage->findChild<QCheckBox*>(QStringLiteral("tplAuto_contrast"));   // 20261104 ZJH 高级里「对比度」的自动勾
        auto* pAdvValue = pPage->findChild<QWidget*>(QStringLiteral("tplModel_contrast"));   // 20261104 ZJH 它的值
        expect(pAdv != nullptr && pAdvAuto != nullptr && pAdvValue != nullptr && !pAdvAuto->isVisible() && !pAdvValue->isVisible(), "expert model keys sit folded under Advanced");
        if (pAdv) pAdv->click();
        pump(50);
        expect(pAdvAuto && pAdvAuto->isVisible() && pAdvValue && pAdvValue->isVisible(), "Advanced unfolds and has the contrast auto tick");
        if (pAdv) pAdv->click();   // 20261026 ZJH 收回去（后面的宽度探针照旧）
        pump(50);
    }
    pCtl->setLiveRetrain(true);   // 20261026 ZJH P2-t4：开回来
    // 20261026 ZJH P2-t3 评审 I1：勾「自动」的最低分数编辑器灰着，签名没变的刷新之后也灰着；取消勾放开
    {
        auto* pAutoScore = pPage->findChild<QCheckBox*>(QStringLiteral("tplLiveAuto_minScore"));
        expect(pAutoScore != nullptr && !pAutoScore->isChecked(), "the live minScore row has an auto tick, off");
        if (!pAutoScore) return 1;
        pAutoScore->setChecked(true);
        pump(200);
        expect(pPage->liveEditor(QStringLiteral("minScore")) && !pPage->liveEditor(QStringLiteral("minScore"))->isEnabled(), "auto greys the minScore editor");
        emit pCtl->changed();   // 20261026 ZJH 签名不变的刷新（评估回来、进度）
        pump(200);
        expect(pPage->liveEditor(QStringLiteral("minScore")) && !pPage->liveEditor(QStringLiteral("minScore"))->isEnabled(), "still grey after a refresh");
        auto* pAutoScore2 = pPage->findChild<QCheckBox*>(QStringLiteral("tplLiveAuto_minScore"));
        if (pAutoScore2) pAutoScore2->setChecked(false);
        pump(200);
        expect(pPage->liveEditor(QStringLiteral("minScore")) && pPage->liveEditor(QStringLiteral("minScore"))->isEnabled(), "unticking frees the editor");
    }
    // 20261011 ZJH 换「当前帧」：图的来历跟着变；换回训练图
    pPage->sourceCombo()->setCurrentIndex(static_cast<int>(TplImageSource::Current));
    pump(200);
    expect(pCtl->imageSource() == TplImageSource::Current && pPage->imageShown().contains(QStringLiteral("当前帧")), "caption follows the current frame", pPage->imageShown());
    pPage->sourceCombo()->setCurrentIndex(static_cast<int>(TplImageSource::Train));
    pump(200);
    expect(pPage->imageShown().contains(QStringLiteral("训练图")), "back to the training image", pPage->imageShown());
    // 20261011 ZJH 在图上拖出新框（预览条视图发 roiDrawn，与「重新框」鼠标拖出同一条路）→ 草稿「已改未训练」、放弃改动可点
    emit pPage->strip()->view()->roiDrawn(QVariantMap{{QStringLiteral("r1"), 120.0}, {QStringLiteral("c1"), 120.0}, {QStringLiteral("r2"), 320.0}, {QStringLiteral("c2"), 420.0}});
    pump(200);
    expect(pCtl->draft().dirty() && fnEntry() && fnEntry()->text(1) == QStringLiteral("已改未训练"), "drawn box goes into the draft", fnEntry() ? fnEntry()->text(1) : QString());
    expect(pPage->discardButton()->isEnabled() && pPage->statusShown().contains(QStringLiteral("还没训练")), "discard enabled, status says not trained", pPage->statusShown());
    // 20261011 ZJH 训练（假评估器必过）→ v1 原有 + v2 线上、一颗撤回键、草稿清空
    QSignalSpy spyDone(pCtl, &TemplatePageController::trainFinished);
    expect(pPage->trainButton()->isEnabled(), "train enabled");
    pPage->trainButton()->click();
    fnWidths("training");
    expect(pumpUntil([&] { return spyDone.count() > 0; }, 30000), "training finished");
    fnWidths("trained");
    expect(spyDone.count() == 1 && spyDone.at(0).at(0).toBool(), "training passed the backtest");
    pump(300);
    int nRevert = 0;           // 20261011 ZJH 右栏看得见的撤回键数
    bool bOnlineTag = false;   // 20261011 ZJH 右栏有「线上」字
    for (QPushButton* p : pPage->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("撤回到这一版") && p->isVisible()) ++nRevert;
    }
    for (QLabel* p : pPage->findChildren<QLabel*>()) {
        if (p->text() == QStringLiteral("线上") && p->isVisible()) bOnlineTag = true;
    }
    std::printf("info after train rows=%d revert=%d online=%d pill=%s\n", pPage->versionRowCount(), nRevert, bOnlineTag ? 1 : 0,
                qPrintable(fnEntry() ? fnEntry()->text(1) : QString()));
    expect(pCtl->onlineVersion() == 2 && pPage->versionRowCount() == 2, "versions: v1 (legacy) + v2 online", QString::number(pPage->versionRowCount()));
    expect(nRevert == 1 && bOnlineTag, "side shows the online tag and one revert button");
    expect(fnEntry() && fnEntry()->text(1) == QStringLiteral("v2") && !pCtl->draft().dirty(), "list pill v2, draft cleared");
    // 20261011 ZJH Q2c 评审 F23：右栏键值有「保存在」（参考图所在目录）
    expect(pPage->sideText().contains(QStringLiteral("保存在")) && pPage->sideText().contains(QStringLiteral("assets/") + kPlain),
           "side panel says where the template is saved", pPage->sideText());
    // 20261011 ZJH Q2c 评审 F18：页面的提示也进底栏（页面藏着时人也看得见）
    {
        auto* pFooter = pRig->pWin->findChild<StatusFooter*>();
        expect(pFooter && pFooter->hintText().contains(QStringLiteral("已生效")), "page message reaches the footer", pFooter ? pFooter->hintText() : QString());
    }
    // 20261011 ZJH 窗口最小尺寸不超过台架窗口（三栏 + 右栏版本区）
    {
        const QSize szMin = pRig->pWin->centralWidget() ? pRig->pWin->centralWidget()->minimumSizeHint() : QSize();
        expect(szMin.width() <= 1600 && szMin.height() <= 900, "template page keeps the window minimum within 1600x900",
               QString::number(szMin.width()) + QLatin1Char('x') + QString::number(szMin.height()));
    }
    // 20261011 ZJH 窗口一旦被撑开就不缩回：各步里中央最小宽都不许超过台架窗口，窗口实宽也还是 1600
    expect(nMaxCentralMin <= 1600 && pRig->pWin->width() <= 1600, "window never pushed wider than the rig (1600)",
           QStringLiteral("max central min %1, window %2").arg(nMaxCentralMin).arg(pRig->pWin->width()));
    // 20261011 ZJH 设了 QUARTZ_SHOT_DIR 就存一张模板制作页截图（文档 / 人工看效果用，用例本身不依赖）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        pump(300);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q2c-template-page.png"));
        std::printf("info shot saved\n");
    }
    // 20261011 ZJH 回「工作台」：模板页摘下藏起、两栏回原位、预览条没离开工作区
    pBtnWork->click();
    pump(300);
    // 20261103 ZJH U4：编辑区还选着形状匹配——回工作台时它的模板就地摆在工作区那一格；换选图像源才是原来的两栏（评审 4：直接断言，不拿 if 包着）
    pRig->pEditor->focusNode(kPlain, strShape);
    pump(300);
    // 20261103 ZJH S1a：中间 7 列（右 2 列是整页右栏），模板就地那一格同工作区那一格
    // 20261104 ZJH P3b（设计 §3「选中模板类工具时右栏放宽到 3 列、中间 6 列」）：模板就地时中间 6 列 (1,3,7,6)、整页右栏 3 列 (1,9,7,3)，模板区交到右栏上块
    expect(pRig->pWin->templateEmbedded() && pPage->isVisible() && fnPos(pPage) == QStringLiteral("1,3,7,6") && !pWs->isVisible()
               && fnPos(pRig->pWin->setupSideColumn()) == QStringLiteral("1,9,7,3") && pPage->sideHandedOut()
               && pRig->pWin->setupSideColumn()->templatePanel() == pPage->sidePanel(),
           "back on the workbench the selected shape match keeps its template in place", fnPos(pPage) + QStringLiteral(" / ") + fnPos(pRig->pWin->setupSideColumn()));
    pRig->pEditor->focusNode(kPlain, strSrc);
    pump(300);
    expect(!pPage->isVisible() && fnPos(pPage) == QStringLiteral("-1,-1,-1,-1"), "template page hidden and out of the grid", fnPos(pPage));
    // 20261103 ZJH S1a：选中的是图像源——工作区让出下面 2 行给图集带
    auto* pSetTpl = pRig->pWin->findChild<ImageSetPanel*>();
    // 20261104 ZJH P3a：图集带缺省收起——工作区占满那一格、图集面板摘着，图下那一条露着
    // 20261104 ZJH P3b：换到不是模板的工具——右栏回 2 列 (1,10,7,2)，模板区收回模板页
    expect(fnPos(pFlow) == QStringLiteral("2,0,3,3") && fnPos(pWs) == QStringLiteral("1,3,7,7") && pSetTpl && fnPos(pSetTpl) == QStringLiteral("-1,-1,-1,-1")
               && pRig->pWin->imageSetStrip() && pRig->pWin->imageSetStrip()->isVisible()
               && fnPos(pRig->pWin->setupSideColumn()) == QStringLiteral("1,10,7,2") && !pPage->sideHandedOut() && pPage->isAncestorOf(pPage->sidePanel()),
           "workbench columns back in place", fnPos(pFlow) + QStringLiteral(" / ") + fnPos(pWs) + QStringLiteral(" / ") + (pSetTpl ? fnPos(pSetTpl) : QString()));   // 20261024 ZJH P2-a3：工具流程在工位列表下面
    expect(pFlow->isVisible() && pWs->isVisible(), "workbench shown again");
    expect(pWs->isAncestorOf(pRig->pEditor->previewWidget()), "editor preview never left the workspace");
    // 20261011 ZJH 再进模板制作 → 生产态：页与两段都藏、「模板设置」回来；回调机态：子页还是模板制作
    pBtnTpl->click();
    pump(300);
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    expect(!pPage->isVisible() && !pBtnTpl->isVisible() && !pBtnWork->isVisible(), "page and segments hidden in run mode");
    expect(!pBtnOld || pBtnOld->isVisible(), "old node-setup key back in run mode");
    pRig->enterSetup();
    expect(pPage->isVisible() && pBtnTpl->isChecked() && fnPos(pPage) == QStringLiteral("0,0,8,12"), "sub-page kept across a run/setup round trip", fnPos(pPage));
    // 20261103 ZJH U4 评审 6：整页做时页顶总有返回（没「模板制作」页签了）
    expect(pPage->backButton()->isVisible() && pPage->backButton()->text() == QStringLiteral("返回工作台"), "the full page always offers back to the workbench", pPage->backButton()->text());
    return g_nFails == 0 ? 0 : 1;
}

// 20261021 ZJH Q16b-P3：模板制作页的匹配取样（设计 §3、取舍 B-b）——悬停出模型框建议、单击当草稿框（「已改未训练」、手柄挂上、取样退出）；
// Ctrl 单击同单击；工具换成掩模时取样灰、开着的取样随之收掉。参考图：暗底上一个亮十字（中心 (240, 320)、臂长 2 × 60、臂宽 2 × 12）
HalconCpp::HImage tplCrossImage() {
    std::vector<unsigned char> vecBuf(static_cast<std::size_t>(640) * 480, 40);   // 20261021 ZJH 暗底
    for (int r = 0; r < 480; ++r) {
        for (int c = 0; c < 640; ++c) {
            const bool bH = std::abs(r - 240) <= 12 && std::abs(c - 320) <= 60;   // 20261021 ZJH 横臂
            const bool bV = std::abs(c - 320) <= 12 && std::abs(r - 240) <= 60;   // 20261021 ZJH 竖臂
            if (bH || bV) vecBuf[static_cast<std::size_t>(r) * 640 + static_cast<std::size_t>(c)] = 200;
        }
    }
    return HalconCpp::HImage("byte", 640, 480, vecBuf.data());
}

int scenarioTplTouch() {
    auto* pRig = new AsmUiRig();   // 20261021 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    // 20261021 ZJH 检测工位搭「图像源 → 形状匹配」，参考图是亮十字、模型框随便一个（训过的样子）
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strShape = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
    pump(200);
    expect(!strShape.isEmpty(), "shape match inserted", strWhy);
    if (strShape.isEmpty()) return 1;
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strShape);
    const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QDir().mkpath(QFileInfo(strAbs).absolutePath());
    tplCrossImage().WriteImage("png", 0, strAbs.toStdString().c_str());
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("refImage"), strRel, pRig->registry, &strWhy), "refImage set", strWhy);
    const QVariantMap roi0{{QStringLiteral("r1"), 10.0}, {QStringLiteral("c1"), 10.0}, {QStringLiteral("r2"), 60.0}, {QStringLiteral("c2"), 60.0}};
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("modelRoi"), roi0, pRig->registry, &strWhy), "modelRoi set", strWhy);
    const QString strKey = kPlain + QLatin1Char('/') + strShape;
    TemplatePageHooks h;
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->hoImage = tplCrossImage();
        return p;
    };
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("uichild"); };
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    h.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261021 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);
    pRig->pWin->setTemplatePage(pPage);
    pump(150);
    QPushButton* pBtnTpl = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));
    expect(pBtnTpl != nullptr, "template segment found");
    if (!pBtnTpl) return 1;
    pBtnTpl->click();
    pump(300);
    // 20261021 ZJH 选中形状匹配那一条（清单按签名重建，条目每次重新找）
    auto fnEntry = [pPage, strKey]() -> QTreeWidgetItem* {
        QTreeWidget* pTree = pPage->listWidget();
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* pG = pTree->topLevelItem(i);
            for (int j = 0; j < pG->childCount(); ++j) {
                if (pG->child(j)->data(0, Qt::UserRole).toString() == strKey) return pG->child(j);
            }
        }
        return nullptr;
    };
    pumpUntil([&] { return fnEntry() != nullptr; }, 3000);
    if (!fnEntry()) return 1;
    pPage->listWidget()->setCurrentItem(fnEntry());
    expect(pumpUntil([&] { return pCtl->image().IsInitialized() && pCtl->lastEval().bRan; }, 10000), "entry selected: image loaded");
    pump(100);
    HalconView* pView = pPage->strip()->view();
    // 20261021 ZJH ① 模型框工具下「取样」可点；点下：视图进取样、手柄收起、按钮按下
    QPushButton* pBtnTouch = pPage->touchButton();
    expect(pBtnTouch != nullptr && pBtnTouch->isEnabled(), "touch available on a shape-match entry with the box tool");
    if (!pBtnTouch) return 1;
    pBtnTouch->click();
    pump(50);
    expect(pPage->touchActive() && pView->touchActive() && !pView->roiEditing() && pBtnTouch->isChecked(), "touch on: view touching, handles down, button pressed");
    // 20261021 ZJH ② 悬停十字：件轮廓 + 模型框预览
    emit pView->touchHover(240.0, 320.0);
    pump(50);
    expect(pView->touchPreviewCount() == 2 && pView->touchShade() == HalconView::TouchShade::Hover, "hover previews the part and the model box",
           QString::number(pView->touchPreviewCount()));
    // 20261021 ZJH ③ 单击：建议进草稿（已改未训练）、取样退出；线上参数不动（训练才写）
    emit pView->touchClicked(240.0, 320.0, false);
    pump(200);
    const QVariantMap roiDraft = pCtl->displayRoi();
    std::printf("info draft roi r1=%s c1=%s r2=%s c2=%s\n", qPrintable(roiDraft.value(QStringLiteral("r1")).toString()), qPrintable(roiDraft.value(QStringLiteral("c1")).toString()),
                qPrintable(roiDraft.value(QStringLiteral("r2")).toString()), qPrintable(roiDraft.value(QStringLiteral("c2")).toString()));
    expect(pCtl->draft().dirty() && roiDraft.value(QStringLiteral("r1")).toDouble() < 180.0 && roiDraft.value(QStringLiteral("r1")).toDouble() > 160.0
               && roiDraft.value(QStringLiteral("c2")).toDouble() > 380.0 && roiDraft.value(QStringLiteral("c2")).toDouble() < 400.0,
           "the box goes into the draft around the cross");
    expect(fnEntry() && fnEntry()->text(1) == QStringLiteral("已改未训练"), "entry says changed, not trained", fnEntry() ? fnEntry()->text(1) : QString());
    // 20261021 ZJH 离屏没有 HALCON 原生窗口，视图挂不了手柄（beginRoiEdit 当场取消）：这里只核取样退出、按钮弹起（挂手柄走的是 applyTool 那条老路）
    expect(!pPage->touchActive() && !pView->touchActive() && !pBtnTouch->isChecked(), "touch ends after the click",
           QStringLiteral("page %1 view %2 checked %3").arg(pPage->touchActive()).arg(pView->touchActive()).arg(pBtnTouch->isChecked()));
    expect(pRig->sol.station(kPlain)->flow.node(strShape)->params.value(QStringLiteral("modelRoi")).toMap() == roi0, "online modelRoi untouched until training");
    // 20261021 ZJH ④ Ctrl 单击同单击（本页一次框一个模型）。Q16b 评审 B-7c：先放弃草稿（框回到线上的那个），Ctrl 单击要把建议重新写进草稿
    pPage->discardButton()->click();
    pump(200);
    expect(!pCtl->draft().dirty() && pCtl->displayRoi() == roi0, "draft discarded before the ctrl-click");
    pBtnTouch->click();
    pump(50);
    emit pView->touchHover(240.0, 320.0);
    pump(50);
    emit pView->touchClicked(240.0, 320.0, true);
    pump(200);
    expect(!pPage->touchActive() && pCtl->draft().dirty() && pCtl->displayRoi() == roiDraft, "ctrl-click works like a click");
    // 20261021 ZJH ④b Esc 收取样（Q16b 评审 B-7f）
    pBtnTouch->click();
    pump(50);
    QShortcut* pEsc = nullptr;   // 20261021 ZJH 本页的 Esc（只在取样时启用）
    for (QShortcut* pS : pPage->findChildren<QShortcut*>()) {
        if (pS->key() == QKeySequence(Qt::Key_Escape)) pEsc = pS;
    }
    expect(pEsc != nullptr && pEsc->isEnabled() && pPage->touchActive(), "esc armed while touching");
    if (pEsc) emit pEsc->activated();
    pump(50);
    expect(!pPage->touchActive() && !pView->touchActive() && pEsc != nullptr && !pEsc->isEnabled(), "esc ends touch");
    // 20261021 ZJH ④c 离页收取样（Q16b 评审 A-9 / B-6）：开着取样点「工作台」，回来不在取样
    pBtnTouch->click();
    pump(50);
    QPushButton* pBtnWork = topButton(pRig->pWin.get(), QStringLiteral("工作台"));
    expect(pBtnWork != nullptr && pPage->touchActive(), "touch on before leaving the page");
    if (pBtnWork) pBtnWork->click();
    pump(200);
    expect(!pPage->touchActive() && !pView->touchActive(), "leaving the page ends touch");
    pBtnTpl->click();
    pump(300);
    // 20261021 ZJH ⑤ 取样开着时换成掩模工具：取样收掉、按钮灰
    pBtnTouch->click();
    pump(50);
    expect(pPage->touchActive(), "touch on again");
    // 20261021 ZJH 与用户点「掩模」同一条路（工具按钮组 → setTool → applyTool）
    QPushButton* pBtnMask = nullptr;
    for (QPushButton* pB : pPage->findChildren<QPushButton*>()) {
        if (pB->text() == QStringLiteral("掩模")) pBtnMask = pB;
    }
    expect(pBtnMask != nullptr && pBtnMask->isEnabled(), "mask tool button found");
    if (pBtnMask) pBtnMask->click();
    pump(100);
    expect(!pPage->touchActive() && !pView->touchActive() && !pBtnTouch->isEnabled(), "switching to the mask tool ends touch and greys the button");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q2c-T10：训练统一入口（设计 §8）——工作台三颗按钮与没训练卡片双击都转到模板制作页那一条、按下对应工具
int scenarioTplEntry() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    // 20261011 ZJH 检测工位：图像源 → 形状匹配 A（训过）/ B（没训）/ C（两份模板，平键是第 2 份）、差分比对 D（没训）
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strA = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
    // 20261029 ZJH P3 终审修 F2 起插入缺省接进链里：B / C / D 要与 A 并排挂在图像源下面，走并列分支
    const QString strB = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy, true);
    const QString strC = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy, true);
    const QString strD = pRig->pEditor->insertTool(QStringLiteral("VariationCompare"), QStringLiteral("差分比对"), strSrc, &strWhy, true);
    pump(300);
    expect(!strA.isEmpty() && !strB.isEmpty() && !strC.isEmpty() && !strD.isEmpty(), "four nodes inserted", strWhy);
    if (strA.isEmpty() || strB.isEmpty() || strC.isEmpty() || strD.isEmpty()) return 1;
    std::printf("info nodes A=%s B=%s C=%s D=%s\n", qPrintable(strA), qPrintable(strB), qPrintable(strC), qPrintable(strD));
    // 20261011 ZJH 参考图：A 一张、C 两张
    auto fnRef = [](const QString& strRel) {
        const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;
        QDir().mkpath(QFileInfo(strAbs).absolutePath());
        tplGrayImage(50).WriteImage("png", 0, strAbs.toStdString().c_str());
    };
    const QVariantMap roi{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 100.0}, {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 400.0}};
    const QString strRefA = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strA);
    fnRef(strRefA);
    expect(pRig->sol.setParam(kPlain, strA, QStringLiteral("refImage"), strRefA, pRig->registry, &strWhy), "A refImage", strWhy);
    expect(pRig->sol.setParam(kPlain, strA, QStringLiteral("modelRoi"), roi, pRig->registry, &strWhy), "A modelRoi", strWhy);
    QVector<TemplateItem> vecItems(2);
    for (int i = 0; i < 2; ++i) {
        vecItems[i].strName = QStringLiteral("模板%1").arg(i + 1);
        vecItems[i].bOn = true;
        vecItems[i].strRefImage = QStringLiteral("assets/%1/%2.t%3.ref.png").arg(kPlain, strC).arg(i + 1);
        vecItems[i].roiModel = roi;
        fnRef(vecItems[i].strRefImage);
    }
    expect(pRig->sol.setParam(kPlain, strC, keyTemplates(), serializeTemplates(vecItems), pRig->registry, &strWhy), "C templates", strWhy);
    expect(pRig->sol.setParam(kPlain, strC, QStringLiteral("refImage"), vecItems[1].strRefImage, pRig->registry, &strWhy), "C flat = item 2", strWhy);
    expect(pRig->sol.setParam(kPlain, strC, QStringLiteral("modelRoi"), roi, pRig->registry, &strWhy), "C modelRoi", strWhy);
    // 20261011 ZJH 模板制作页（同 tplpage 的钩子，评估器换假的）
    TemplatePageHooks h;
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261011 ZJH 没有生产图
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->hoImage = tplGrayImage(80);
        return p;
    };
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("uichild"); };
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    h.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261011 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);
    pRig->pWin->setTemplatePage(pPage);
    pump(150);
    QPushButton* pBtnWork = topButton(pRig->pWin.get(), QStringLiteral("工作台"));
    auto* pProps = pRig->pEditor->propsWidget()->findChild<PropertyPanel*>();
    auto* pPreview = qobject_cast<PreviewStrip*>(pRig->pEditor->previewWidget());
    ToolFlowView* pFlow = pRig->pEditor->toolFlowView();
    expect(pBtnWork && pProps && pPreview && pFlow, "workbench parts found");
    if (!pBtnWork || !pProps || !pPreview || !pFlow) return 1;
    // 20261011 ZJH 回工作台并选中一个节点（与鼠标点工具流程同一条路）
    auto fnSelect = [&](const QString& strNode) {
        if (pPage->isVisible()) pBtnWork->click();
        pump(200);
        pFlow->clickNode(strNode);
        pump(250);
        return pProps->node() == strNode;
    };
    // 20261011 ZJH 此刻模板页是否露面、选中的条目、按下的工具
    auto fnOnPage = [&](const QString& strNode, TplTool eTool, const char* szWhat) {
        pump(300);
        const TemplateEntry* pE = pCtl->current();
        const QString strDetail = QStringLiteral("visible=%1 node=%2 tool=%3").arg(pPage->isVisible()).arg(pE ? pE->strNode : QString()).arg(static_cast<int>(pCtl->tool()));
        expect(pPage->isVisible() && pE && pE->strNode == strNode && pCtl->tool() == eTool, szWhat, strDetail);
    };
    // 20261011 ZJH ① 框选条：形状匹配不再列「模型区域」，「搜索区域」照旧
    expect(fnSelect(strA), "A selected on the workbench");
    std::printf("info roi tools A=%s\n", qPrintable(pPreview->roiToolKeys().join(QLatin1Char(','))));
    expect(!pPreview->roiToolKeys().contains(QStringLiteral("modelRoi")) && pPreview->roiToolKeys().contains(QStringLiteral("searchRoi")),
           "roi strip drops modelRoi, keeps searchRoi", pPreview->roiToolKeys().join(QLatin1Char(',')));
    // 20261011 ZJH ② 三颗按钮
    emit pProps->buttonPressed(QStringLiteral("train"));
    fnOnPage(strA, TplTool::Box, "train opens the template page on A with the box tool");
    expect(fnSelect(strA), "back on the workbench with A");
    emit pProps->buttonPressed(QStringLiteral("editMask"));
    fnOnPage(strA, TplTool::Mask, "editMask opens the mask tool");
    expect(pPage->regionSessionKind() == RegionEditSession::Kind::Mask, "mask session running on the template page");
    // 20261103 ZJH U4 评审 3：画了一笔掩模时在工具流程里点别的工具——不换（笔画不丢）：编辑区退回 A、模板还是 A、底栏说为什么
    {
        emit pPage->strip()->regionNewShape();
        pump(100);
        emit pPage->strip()->view()->roiEdited(QVariantMap{{QStringLiteral("r1"), 150.0}, {QStringLiteral("c1"), 150.0}, {QStringLiteral("r2"), 200.0}, {QStringLiteral("c2"), 220.0}});   // 20261103 ZJH 一笔（同 tplundo）
        pump(150);
        expect(pPage->regionSessionActive() && !pPage->regionSessionEmpty(), "a mask stroke is drawn");
        pFlow->clickNode(strB);   // 20261103 ZJH 点 B（同用户点工具流程）
        pump(400);
        auto* pFooterU4 = pRig->pWin->findChild<StatusFooter*>();
        expect(pRig->pEditor->currentNode() == strA && pCtl->current() && pCtl->current()->strNode == strA && !pPage->regionSessionEmpty(),
               "picking another tool mid-stroke keeps the stroke and goes back to A", pRig->pEditor->currentNode());
        expect(pFooterU4 && pFooterU4->hintText().contains(QStringLiteral("掩模")), "the footer says why", pFooterU4 ? pFooterU4->hintText() : QString());
        pPage->undoStroke();   // 20261103 ZJH 收掉那一笔（后面照旧）
        pump(100);
    }
    expect(fnSelect(strA), "back on the workbench with A (2)");
    emit pProps->buttonPressed(QStringLiteral("editClutter"));
    fnOnPage(strA, TplTool::Clutter, "editClutter opens the clutter tool");
    expect(pPage->regionSessionKind() == RegionEditSession::Kind::Clutter, "clutter session running on the template page");
    // 20261011 ZJH ③ 多模板节点：选平键那一份（第 2 份）
    expect(fnSelect(strC), "C selected on the workbench");
    emit pProps->buttonPressed(QStringLiteral("train"));
    fnOnPage(strC, TplTool::Box, "train on a multi-template node");
    expect(pCtl->current() && pCtl->current()->nTemplate == 1, "the flat-key template (item 2) is selected",
           pCtl->current() ? QString::number(pCtl->current()->nTemplate) : QString());
    // 20261011 ZJH ④ 卡片双击：没训练的 B → 模板页模型框；训练过的 A 不转
    expect(fnSelect(strB), "B selected on the workbench");
    pFlow->doubleClickNode(strB);
    fnOnPage(strB, TplTool::Box, "double-click on untrained B opens the template page");
    expect(fnSelect(strA), "A selected again");
    pFlow->doubleClickNode(strA);
    pump(300);
    // 20261103 ZJH U4：模板就地——训过的 A 双击也还在工作台上（没有跳页），模板页就摆在工作区那一格
    expect(pRig->pWin->setupPage() == 0 && pRig->pWin->templateEmbedded() && pPage->isVisible(), "double-click on trained A stays on the workbench, its template in place",
           QStringLiteral("page=%1 embedded=%2").arg(pRig->pWin->setupPage()).arg(pRig->pWin->templateEmbedded()));
    // 20261011 ZJH ⑤ 差分比对没训练：双击也转过来（训练集条目）
    expect(fnSelect(strD), "D selected on the workbench");
    pFlow->doubleClickNode(strD);
    pump(300);
    expect(pPage->isVisible() && pCtl->current() && pCtl->current()->strNode == strD && pCtl->current()->eKind == TrainKind::Counter,
           "double-click on untrained variation compare opens its training-set entry");
    // 20261104 ZJH P3 评审第 10 条：模板页右栏跳过的键（sideKeys）与它自己列的键一致——训练集条目右栏不列查找期 / 建模参数，跳过的键也不收它们
    //（不然整页右栏的参数面板跳过、模板页右栏又不列：两边都不显示）。训练集条目只剩它的计数器按钮
    {
        const QStringList lstSkip = pPage->sideKeys();   // 20261104 ZJH 此刻跳过的键
        bool bNoLive = true;                             // 20261104 ZJH 一个查找期 / 建模键都没收
        for (const QString& k : pCtl->liveParams().keys()) bNoLive = bNoLive && !lstSkip.contains(k);
        for (const TplParamRow& r : pCtl->modelRows()) bNoLive = bNoLive && !lstSkip.contains(r.strKey);
        expect(bNoLive, "a training-set entry: the side keys hold no search / model keys (the template side does not list them either)", lstSkip.join(QLatin1Char(',')));
    }
    // 20261103 ZJH ⑤b U4（11-02 裁定「模板就地」；用户 11-03「做粗定位模板要跳转模板制作界面，卡尺不用，应该统一」）：
    // 选中有模板的工具 = 工作区那一格换成模板页（不跳页、没有「模板制作」页签）；「工具面板」换回工作区、「‹ 模板」回来；选了别的工具换回工作区
    {
        QPushButton* pBtnTplSeg = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));   // 20261103 ZJH 原来的子页页签
        expect(!pBtnTplSeg || !pBtnTplSeg->isVisible(), "no template page segment on the top bar");
        QWidget* pWsW = pRig->pEditor->workspaceWidget();   // 20261103 ZJH 工具工作区
        expect(fnSelect(strA), "A selected for the in-place check");
        pump(200);
        expect(pRig->pWin->setupPage() == 0 && pRig->pWin->templateEmbedded() && pPage->isVisible() && !pWsW->isVisible(),
               "selecting a template tool puts its template page in the workspace cell", QStringLiteral("page=%1 ws=%2").arg(pRig->pWin->setupPage()).arg(pWsW->isVisible()));
        expect(pPage->embedded() && !pPage->listShown() && pPage->workspaceButton()->isVisible() && pCtl->preferSetupImage(),
               "in place: no template list, a tool-panel button, the setup image preferred");
        if (const QString strShot = qEnvironmentVariable("QUARTZ_SHOT_DIR"); !strShot.isEmpty()) {   // 20261103 ZJH 设了就存一张就地样子的截图（人工看效果用，用例不依赖）
            pump(300);
            pRig->pWin->grab().save(strShot + QStringLiteral("/u4-template-in-place.png"));
        }
        expect(pCtl->current() && pCtl->current()->strNode == strA, "the template page is on A");
        // 20261103 ZJH 「工具面板」→ 工作区回来、左上「‹ 模板」；点它回模板
        pPage->workspaceButton()->click();
        pump(200);
        QToolButton* pBack = nullptr;   // 20261103 ZJH 工作区左上的返回
        for (QToolButton* p : pWsW->findChildren<QToolButton*>()) {
            if (p->isVisible() && p->text() == QStringLiteral("模板")) pBack = p;
        }
        expect(pWsW->isVisible() && !pPage->isVisible() && pRig->pWin->templateShowsWorkspace() && pBack != nullptr,
               "the tool panel button brings the workspace back with a back-to-template button");
        if (pBack) pBack->click();
        pump(200);
        expect(pPage->isVisible() && !pWsW->isVisible() && !pRig->pWin->templateShowsWorkspace(), "back to the template");
        // 20261103 ZJH 选了没有模板的工具（图像源）：换回工作区、模板页回整页样子、不再偏好调机图
        expect(fnSelect(strSrc), "the image source selected");
        pump(200);
        expect(!pRig->pWin->templateEmbedded() && !pPage->isVisible() && pWsW->isVisible() && !pPage->embedded() && !pCtl->preferSetupImage(),
               "a tool without a template shows the workspace again");
        // 20261103 ZJH 两份模板的 C：页顶下拉列两份、选第 1 份就做它
        expect(fnSelect(strC), "C selected for the in-place check");
        pump(200);
        expect(pRig->pWin->templateEmbedded() && pPage->entryCombo()->isVisible() && pPage->entryCombo()->count() == 2,
               "a two-template tool shows a picker with both", QString::number(pPage->entryCombo()->count()));
        pPage->entryCombo()->setCurrentIndex(0);
        pump(200);
        expect(pCtl->current() && pCtl->current()->strNode == strC && pCtl->current()->nTemplate == 0, "picking the first one works on it",
               pCtl->current() ? QString::number(pCtl->current()->nTemplate) : QString());
        // 20261103 ZJH 从一个模板工具直接换到另一个：还在就地，换成它的模板
        expect(fnSelect(strA), "A again");
        pump(200);
        expect(pRig->pWin->templateEmbedded() && pPage->isVisible() && pCtl->current() && pCtl->current()->strNode == strA && !pPage->entryCombo()->isVisible(),
               "switching between template tools stays in place and follows the selection");
        // 20261103 ZJH 评审 4：工具面板态 → 生产态 → 回调机：回来又是模板（不停在工具面板）
        pPage->workspaceButton()->click();
        pump(200);
        expect(pRig->pWin->templateShowsWorkspace() && pWsW->isVisible(), "tool panel shown before going to production");
        AppMode::instance().setMode(AppMode::Mode::Run);
        pump(200);
        expect(!pRig->pWin->templateEmbedded() && !pPage->isVisible(), "production: the template is not in place");
        pRig->enterSetup();
        pump(300);
        expect(pRig->pWin->templateEmbedded() && !pRig->pWin->templateShowsWorkspace() && pPage->isVisible() && !pWsW->isVisible(),
               "back in setup: the template is in place again (not the tool panel)");
        // 20261103 ZJH 评审 1：另一个检测工位有同名的形状匹配——换工位时编辑区重建画布静默选回同名工具（不发选中变了），模板页要跟到新工位那一条
        {
            qv::StationDef st2 = qv::Solution::makeInspectionStation(QStringLiteral("检测2"), pRig->sol.station(kPlain)->lstCameras);   // 20261103 ZJH 同相机（触发一致）
            qv::FlowNode shape2;   // 20261103 ZJH 与 A 同名的形状匹配
            shape2.strName = strA;
            shape2.strType = QStringLiteral("ShapeMatch");
            st2.flow.nodes << shape2;
            if (!st2.flow.nodes.isEmpty()) st2.flow.edges << qv::FlowEdge{st2.flow.nodes.first().strName, strA};   // 20261103 ZJH 接在图像源后面
            QString strAddWhy;
            expect(pRig->sol.addStation(st2, -1, &strAddWhy), "a second inspection station with a same-named shape match", strAddWhy);
            pRig->pWin->reloadStations(QString(), kPlain);   // 20261103 ZJH 左栏重铺，留在检测1
            pump(300);
            expect(fnSelect(strA), "A on 检测1 again");
            pump(200);
            expect(pRig->pWin->templateEmbedded() && pCtl->current() && pCtl->current()->strStation == kPlain, "in place on 检测1");
            pRig->selectStation(QStringLiteral("检测2"));   // 20261103 ZJH 左栏点检测2（同用户点工位）
            pump(400);
            expect(pRig->pEditor->currentStation() == QStringLiteral("检测2") && pRig->pEditor->currentNode() == strA, "the editor reselects the same-named tool on 检测2",
                   pRig->pEditor->currentStation() + QStringLiteral(" / ") + pRig->pEditor->currentNode());
            expect(pRig->pWin->templateEmbedded() && pCtl->current() && pCtl->current()->strStation == QStringLiteral("检测2") && pCtl->current()->strNode == strA,
                   "the template follows to 检测2's tool, not the old station's", pCtl->current() ? pCtl->current()->strStation : QString());
            pRig->selectStation(kPlain);   // 20261103 ZJH 回检测1（后面的步骤在它上面）
            pump(400);
        }
    }
    // 20261011 ZJH ⑥ Q2c 评审 F22：多模板「删除模板」要点两下（第一下只提示，3 秒内再点才删）
    {
        expect(fnSelect(strC), "C selected again");
        emit pProps->buttonPressed(QStringLiteral("train"));
        fnOnPage(strC, TplTool::Box, "C on the template page");
        auto fnCount = [&]() {
            return parseTemplates(pRig->sol.station(kPlain)->flow.node(strC)->params.value(keyTemplates()).toString()).size();
        };
        const int nBefore = static_cast<int>(fnCount());
        pPage->removeButton()->click();
        pump(150);
        expect(fnCount() == nBefore, "first click only arms the delete", QString::number(fnCount()));
        pPage->removeButton()->click();
        pump(300);
        expect(fnCount() == nBefore - 1, "second click deletes the template", QString::number(fnCount()));
    }
    // 20261102 ZJH 决定 U2 删 BV：原 ⑦（从对位入口「改模板」先切回工作台）随 BV 模板条删除
    // 20261011 ZJH ⑧ Q2c 评审 F21：模板页列不出的节点不转过去（这里拿一个说「列不出 B」的判定顶替），照旧在工作台就地做
    {
        pRig->pEditor->setTemplatePageRouter([strB](const QString&, const QString& strNode) { return strNode != strB; });
        expect(fnSelect(strB), "B selected for the unroutable check");
        pFlow->doubleClickNode(strB);
        pump(300);
        expect(!pPage->isVisible(), "an unlisted node stays on the workbench");
        expect(pPreview->roiToolKeys().contains(QStringLiteral("modelRoi")), "and its model box stays on the workbench roi strip",
               pPreview->roiToolKeys().join(QLatin1Char(',')));
    }
    // 20261027 ZJH P2-h4（设计 2026-10-27-quartz-p2h-window-flatten-design.md 裁定 h-10）：节点设置窗口退出常用入口
    pRig->pEditor->setTemplatePageRouter([pCtl](const QString& strStation, const QString& strNode) { return pCtl->canFocus(strStation, strNode); });   // 20261027 ZJH 路由回真的（上面⑧换过）
    QSignalSpy spyOldWindow(pRig->pWin.get(), &RunWindow::nodeSetupRequested);   // 20261027 ZJH 发了 = 又去开节点设置窗口了
    // 20261027 ZJH ⑧ 双击没训的 B 时进了图上框选：先点预览条上的「取消」收掉（不然后面编辑区不换选中）
    for (QPushButton* pBtn : pPreview->findChildren<QPushButton*>()) {
        if (pBtn->isVisible() && pBtn->text() == QStringLiteral("取消")) {
            pBtn->click();
            break;
        }
    }
    pump(150);
    RailBar* pRail = pRig->pWin->findChild<RailBar*>();
    expect(pRail != nullptr, "rail found");
    if (!pRail) return 1;
    // ⑨ 生产态左栏双击有模板的 A：过闸进调机、模板页对准 A（不开窗）
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    emit pRail->nodeActivated(kPlain, strA);
    pump(500);
    // 20261103 ZJH U4：进调机后就地做（工作台，模板页摆在工作区那一格），不再跳模板制作页
    expect(AppMode::instance().mode() == AppMode::Mode::Setup && pRig->pWin->setupPage() == 0 && pRig->pWin->templateEmbedded() && pCtl->current() && pCtl->current()->strNode == strA && spyOldWindow.count() == 0,
           "run-mode template setup on a trained node enters setup and shows its template in place",
           QStringLiteral("page=%1 embedded=%2 spy=%3").arg(pRig->pWin->setupPage()).arg(pRig->pWin->templateEmbedded()).arg(spyOldWindow.count()));
    // ⑩ 生产态左栏双击图像源（模板页列不出）：进调机、回工作台在编辑区选中它
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    emit pRail->nodeActivated(kPlain, strSrc);
    pump(500);
    expect(AppMode::instance().mode() == AppMode::Mode::Setup && pRig->pWin->setupPage() == 0 && pRig->pEditor->currentNode() == strSrc && spyOldWindow.count() == 0,
           "run-mode template setup on an untrainable node enters setup and selects it on the workbench",
           QStringLiteral("page=%1 node=%2").arg(pRig->pWin->setupPage()).arg(pRig->pEditor->currentNode()));
    // ⑪ 图集双击：选中的 A 按这张图试跑（预览里换成这张）
    {
        const QString strImg = quartz::foundation::Paths::root() + QStringLiteral("/tplentry_set/a.png");
        QDir().mkpath(QFileInfo(strImg).absolutePath());
        HalconCpp::HImage hoSet;
        hoSet.GenImageConst("byte", 321, 257);   // 20261027 ZJH 尺寸与别的图都不同：认得出是它
        hoSet.WriteImage("png", 0, strImg.toStdString().c_str());
        // 20261027 ZJH A、C 的参考图是纯灰（训不出模型，整条试跑会在它们上失败）——这一步把它们用的参考图文件原地换成有轮廓的，让试跑跑得成
        {
            HalconCpp::HObject hoRefA, hoBox, hoPainted;
            HalconCpp::GenImageConst(&hoRefA, "byte", 640, 480);
            HalconCpp::GenRectangle1(&hoBox, 150, 150, 250, 350);
            HalconCpp::PaintRegion(hoBox, hoRefA, &hoPainted, 255, "fill");
            for (const QString& strRel : {strRefA, vecItems[0].strRefImage, vecItems[1].strRefImage}) {
                const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;
                HalconCpp::WriteImage(hoPainted, "png", 0, strAbs.toStdString().c_str());
            }
            pump(100);
        }
        // 20261027 ZJH 选图像源（跑到它就够：要核的是「这张图进了这一轮」）
        expect(fnSelect(strSrc), "the image source selected for the image set trial");
        ImageSetPanel* pSet = pRig->pWin->findChild<ImageSetPanel*>();
        expect(pSet != nullptr, "image set panel found");
        if (!pSet) return 1;
        emit pSet->openRequested(kPlain, strImg);
        pump(2000);
        const quartz::abi::FramePtr pShown = pPreview->view()->currentFrame();
        Hlong nW = 0, nH = 0;
        if (pShown && pShown->hoImage.IsInitialized()) pShown->hoImage.GetImageSize(&nW, &nH);
        expect(nW == 321 && nH == 257 && pRig->pEditor->currentNode() == strSrc && spyOldWindow.count() == 0, "an image set double-click tries that image on the selected tool",
               QStringLiteral("size=%1x%2 node=%3").arg(nW).arg(nH).arg(pRig->pEditor->currentNode()));
        // 20261027 ZJH 评审 5：真跑了（不是只把图塞进预览）——顶栏那句带图集这张的名字
        EditorToolBar* pEdBar = pRig->pEditor->toolBarWidget() ? qobject_cast<EditorToolBar*>(pRig->pEditor->toolBarWidget()) : nullptr;
        expect(pEdBar && pEdBar->hintText().contains(QStringLiteral("图集「a.png」")), "the trial on the image set image ran", pEdBar ? pEdBar->hintText() : QString());
        // 20261027 ZJH 这一轮用的就是这张图（没交进请求的话相机来源没帧、顶栏说失败）
        expect(pEdBar && pEdBar->hintText().contains(QStringLiteral("已跑到")) && !pEdBar->hintText().contains(QStringLiteral("失败")), "the trial used the image set image as its frame",
               pEdBar ? pEdBar->hintText() : QString());
        // 20261027 ZJH 评审 5：拒绝分支——图像源读文件的工位换不进这张图（底栏说一句，不跑）
        expect(pRig->sol.setParam(kPlain, strSrc, QStringLiteral("source"), QStringLiteral("file"), pRig->registry, &strWhy), "image source set to file", strWhy);
        pump(200);
        emit pSet->openRequested(kPlain, strImg);
        pump(300);
        StatusFooter* pFooterSet = pRig->pWin->findChild<StatusFooter*>();
        expect(pFooterSet && pFooterSet->hintText().contains(QStringLiteral("读的是文件")), "a file image source refuses the image set image", pFooterSet ? pFooterSet->hintText() : QString());
        expect(pRig->sol.setParam(kPlain, strSrc, QStringLiteral("source"), QStringLiteral("camera"), pRig->registry, &strWhy), "image source back to camera", strWhy);
        pump(200);
        // 20261027 ZJH 生产态双击：不跑（原来绕过了调机态这道闸）
        AppMode::instance().setMode(AppMode::Mode::Run);
        pump(200);
        const QString strImg2 = quartz::foundation::Paths::root() + QStringLiteral("/tplentry_set/b.png");
        HalconCpp::HImage hoSet2;
        hoSet2.GenImageConst("byte", 123, 99);
        hoSet2.WriteImage("png", 0, strImg2.toStdString().c_str());
        emit pSet->openRequested(kPlain, strImg2);
        pump(500);
        const quartz::abi::FramePtr pShown2 = pPreview->view()->currentFrame();
        Hlong nW2 = 0, nH2 = 0;
        if (pShown2 && pShown2->hoImage.IsInitialized()) pShown2->hoImage.GetImageSize(&nW2, &nH2);
        expect(nW2 != 123, "an image set double-click does nothing in production mode", QString::number(nW2));
        AppMode::instance().setMode(AppMode::Mode::Setup);
        pump(200);
    }
    // ⑫ 工作区「更多设置…」：只在窗口里有的那几页——选中工具才露，点了交组合根开窗；图像源不露
    {
        pRig->pEditor->setAdvancedSetupAvailable(true);
        expect(fnSelect(strA), "A selected for more settings");
        ToolWorkspace* pWs = pRig->pEditor->workspaceForTest();
        expect(pWs && pWs->clickMore(), "the more-settings button shows for a tool");
        pump(100);
        expect(spyOldWindow.count() == 1 && spyOldWindow.at(0).at(1).toString() == strA, "more settings asks the host to open the node setup window for that tool",
               QString::number(spyOldWindow.count()));
        expect(fnSelect(strSrc), "image source selected");
        expect(pWs && !pWs->clickMore(), "no more-settings button on the image source");
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261104 ZJH P3b 场景 tplcols（设计 2026-11-03-quartz-field-layout-design §3「选中模板类工具时右栏放宽到 3 列、中间 6 列」、§4 P3「模板」；
// 原型 shapePage / paramsHtml 的 shape 分支）：选中形状匹配——模板就地 (1,3,7,6)、整页右栏 (1,9,7,3)，模板页的右栏（键值、查找 / 建模参数、回测、版本）
// 交到整页右栏上块最前、参数面板在它下面且不重复列模板区已有的键；参数名一列不折行、定宽（长的省略、悬停全名），「自动」勾一列对齐，
// 与参数面板的名字一列也对齐；改了就生效、一步撤销；「画模板」卡里七颗按钮都在、点了走原来那条路，训练 / 放弃改动 / 增删模板照旧；
// 「工具面板」、步骤页、整页、生产态来回：中 7 / 右 2 时右栏收回模板页，回来又交出去；选卡尺 7 / 2；两种列宽窗口最小尺寸都 ≤ 1600×900
int scenarioTplCols() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");   // 20261104 ZJH 台架搭成
    if (!pRig->bOk) return 1;         // 20261104 ZJH 台架没搭成：做不下去
    pRig->selectStation(kPlain);      // 20261104 ZJH 检测工位
    pRig->enterSetup();               // 20261104 ZJH 调机态
    QString strWhy;                   // 20261104 ZJH 插入 / 写参数失败的原因
    // 20261104 ZJH 图像源 → 形状匹配（训过的样子）→ 卡尺
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strShape = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
    const QString strCal = pRig->pEditor->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strShape, &strWhy);
    pump(300);   // 20261104 ZJH 进方案
    expect(!strSrc.isEmpty() && !strShape.isEmpty() && !strCal.isEmpty(), "three tools inserted", strWhy);   // 20261104 ZJH 三个都插进来了
    if (strSrc.isEmpty() || strShape.isEmpty() || strCal.isEmpty()) return g_nFails;   // 20261104 ZJH 没插进来：做不下去
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strShape);   // 20261104 ZJH 参考图（相对 recipes）
    const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;   // 20261104 ZJH 绝对路径
    QDir().mkpath(QFileInfo(strAbs).absolutePath());   // 20261104 ZJH 建资产目录
    tplGrayImage(50).WriteImage("png", 0, strAbs.toStdString().c_str());   // 20261104 ZJH 写参考图（有参考图 = 训练过）
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("refImage"), strRel, pRig->registry, &strWhy), "refImage set", strWhy);
    const QVariantMap roi{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 100.0}, {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 400.0}};   // 20261104 ZJH 模型框
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("modelRoi"), roi, pRig->registry, &strWhy), "modelRoi set", strWhy);
    // 20261104 ZJH 模板提取「从轮廓」：建模「高级」里多出轮廓提取那几行（「只保留最长的几条」名字长，核省略 + 悬停全名）
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("modelSource"), QStringLiteral("contour"), pRig->registry, &strWhy), "model source from contours", strWhy);
    TemplatePageHooks h;   // 20261104 ZJH 钩子同 tplpage（评估器换假的、没有生产图）
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261104 ZJH 没有生产图
    // 20261104 ZJH 当前帧：灰度 80 的一张
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();   // 20261104 ZJH 一帧
        p->hoImage = tplGrayImage(80);                      // 20261104 ZJH 灰度 80
        return p;                                           // 20261104 ZJH 交回
    };
    h.fnPermitEdit = [] { return true; };                  // 20261104 ZJH 有权限
    h.fnUser = [] { return QStringLiteral("uichild"); };   // 20261104 ZJH 操作人
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };   // 20261104 ZJH 假评估器
    h.strRecipesDir = quartz::foundation::Paths::recipes();   // 20261104 ZJH recipes 目录（临时根下）
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261104 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);                                    // 20261104 ZJH 窗口收下当子部件
    pRig->pWin->setTemplatePage(pPage);                                      // 20261104 ZJH 挂进运行画面
    auto* pSession = new UndoSession(pRig->sol);   // 20261104 ZJH 故意不释放（同组合根：活得比编辑器久）
    pRig->pEditor->setUndoSession(pSession);       // 20261104 ZJH 编辑器
    pRig->pWin->setUndoSession(pSession);          // 20261104 ZJH 运行画面（Ctrl+Z 走它）
    pCtl->setUndoSession(pSession, [] { return true; });   // 20261104 ZJH 模板页的写入也进这一个栈
    pump(150);   // 20261104 ZJH 摆好
    QWidget* pWs = pRig->pEditor->workspaceWidget();         // 20261104 ZJH 工具工作区
    SetupSideColumn* pCol = pRig->pWin->setupSideColumn();   // 20261104 ZJH 整页右栏
    auto* pGrid = qobject_cast<QGridLayout*>(pWs && pWs->parentWidget() ? pWs->parentWidget()->layout() : nullptr);   // 20261104 ZJH 中央区网格
    ToolFlowView* pFlow = pRig->pEditor->toolFlowView();     // 20261104 ZJH 工具流程（点它选工具，同用户）
    expect(pCol && pGrid && pFlow && pPage->sidePanel(), "side column, grid, tool flow and the template side exist");
    if (!pCol || !pGrid || !pFlow || !pPage->sidePanel()) return g_nFails;   // 20261104 ZJH 缺一样做不下去
    const QString strNone = QStringLiteral("-1,-1,-1,-1");   // 20261104 ZJH 不在网格里
    // 20261104 ZJH 中 7 / 右 2 的样子：工作区 (1,3,7,7)、右栏 (1,10,7,2)、模板页不在网格里、模板区收在模板页自己的滚动区里、参数面板不跳过任何键
    auto fnNarrowSide = [&](const char* szWhat) {
        pump(200);   // 20261104 ZJH 摆好
        const bool bGrid = s1bGridPos(pGrid, pWs) == QStringLiteral("1,3,7,7") && s1bGridPos(pGrid, pCol) == QStringLiteral("1,10,7,2") && s1bGridPos(pGrid, pPage) == strNone;
        const bool bHome = !pPage->sideHandedOut() && pPage->isAncestorOf(pPage->sidePanel()) && !pCol->isAncestorOf(pPage->sidePanel()) && pCol->templatePanel() == nullptr;
        expect(bGrid && bHome, szWhat,
               s1bGridPos(pGrid, pWs) + QStringLiteral(" / ") + s1bGridPos(pGrid, pCol) + QStringLiteral(" / ") + s1bGridPos(pGrid, pPage)
                   + QStringLiteral(" out=%1").arg(pPage->sideHandedOut()));
    };
    // 20261104 ZJH 中 6 / 右 3 的样子：模板页 (1,3,7,6)、右栏 (1,9,7,3)、工作区不在网格里；模板区在右栏上块最前、露着，参数面板在它下面
    auto fnWideSide = [&](const char* szWhat) {
        pump(300);   // 20261104 ZJH 摆好（模板页的右栏下一拍重建）
        const bool bGrid = s1bGridPos(pGrid, pPage) == QStringLiteral("1,3,7,6") && s1bGridPos(pGrid, pCol) == QStringLiteral("1,9,7,3") && s1bGridPos(pGrid, pWs) == strNone
                           && pPage->isVisible() && !pWs->isVisible();
        QWidget* pSide = pPage->sidePanel();   // 20261104 ZJH 模板区
        const bool bOut = pPage->sideHandedOut() && pCol->templatePanel() == pSide && pCol->paramBlock()->isAncestorOf(pSide) && !pPage->isAncestorOf(pSide) && pSide->isVisible();
        SideParamPanel* pPanel = pCol->paramPanel();   // 20261104 ZJH 参数面板
        const bool bUnder = pPanel && pPanel->isVisible() && pSide->parentWidget() == pPanel->parentWidget() && pSide->geometry().bottom() < pPanel->geometry().top();
        expect(bGrid && bOut && bUnder, szWhat,
               s1bGridPos(pGrid, pPage) + QStringLiteral(" / ") + s1bGridPos(pGrid, pCol) + QStringLiteral(" / ") + s1bGridPos(pGrid, pWs)
                   + QStringLiteral(" out=%1 colHas=%2 under=%3").arg(pPage->sideHandedOut()).arg(pCol->templatePanel() == pSide).arg(bUnder));
    };
    // 20261104 ZJH ① 选卡尺：中 7 / 右 2（模板页不就地）
    pFlow->clickNode(strCal);
    fnNarrowSide("caliper: middle 7 cols, side 2 cols, the template side stays home");
    expect(!pRig->pWin->templateEmbedded(), "caliper: no template in place");
    s1bExpectMinSize(pRig, "caliper keeps the window minimum within 1600x900");
    // 20261104 ZJH ② 选形状匹配：模板就地，中 6 / 右 3，模板区交到右栏上块
    pFlow->clickNode(strShape);
    expect(pumpUntil([&] { return pCtl->image().IsInitialized() && pCtl->lastEval().bRan && pPage->liveEditor(QStringLiteral("minScore")) != nullptr; }, 10000),
           "shape match selected: template image loaded, evaluated, side built");
    expect(pRig->pWin->templateEmbedded() && pPage->embedded(), "shape match: its template is in place");
    fnWideSide("shape match: middle 6 cols, side 3 cols, the template side in the side column's upper block over the param panel");
    s1bExpectMinSize(pRig, "template in place keeps the window minimum within 1600x900");
    QWidget* pSide = pPage->sidePanel();   // 20261104 ZJH 模板区（交出去的那一个，之后一直是它）
    // 20261104 ZJH 参数面板不重复列模板区已有的键（最低分数、相似度在模板区「参数」、对比度在建模「高级」）；模板区没有的照旧（个数下限、结果顺序）
    {
        const QStringList lstKeys = pCol->paramPanel()->rowKeys();   // 20261104 ZJH 参数面板露着的行
        std::printf("info panel keys while the template side is out: %s\n", qPrintable(lstKeys.join(QLatin1Char(','))));
        expect(!lstKeys.contains(QStringLiteral("scoreMin")) && !lstKeys.contains(QStringLiteral("contrast")) && lstKeys.contains(QStringLiteral("countMin"))
                   && lstKeys.contains(QStringLiteral("sortBy")),
               "the param panel skips what the template side shows and keeps the rest", lstKeys.join(QLatin1Char(',')));
    }
    // 20261104 ZJH ③ 参数名一列：不折行、一行高、同一个定宽、放得下就不省略；与参数面板的名字一列 x 一样、编辑器一列 x 一样
    {
        QList<QLabel*> lstNames;   // 20261104 ZJH 露着的参数名
        for (QLabel* p : pSide->findChildren<QLabel*>()) {
            if (p->objectName().startsWith(QStringLiteral("tplName:")) && p->isVisible()) lstNames << p;   // 20261104 ZJH 按名字认
        }
        bool bOneLine = !lstNames.isEmpty();   // 20261104 ZJH 都是一行
        bool bSameWidth = true;                // 20261104 ZJH 都同宽
        bool bFull = true;                     // 20261104 ZJH 悬停是全名、放得下的不省略
        for (QLabel* p : lstNames) {
            const QString strFull = p->property("fullName").toString();   // 20261104 ZJH 全名
            if (p->wordWrap() || p->sizeHint().height() >= 2 * p->fontMetrics().height() || p->text().contains(QLatin1Char('\n'))) bOneLine = false;   // 20261104 ZJH 折行了
            if (p->width() != lstNames.first()->width()) bSameWidth = false;   // 20261104 ZJH 宽不一样
            if (!p->toolTip().startsWith(strFull) || (p->fontMetrics().horizontalAdvance(strFull) <= p->width() && p->text() != strFull)) bFull = false;   // 20261104 ZJH 悬停不是全名 / 放得下却省略了
        }
        std::printf("info template side names=%d width=%d\n", static_cast<int>(lstNames.size()), lstNames.isEmpty() ? -1 : lstNames.first()->width());
        expect(lstNames.size() >= 8 && bOneLine && bSameWidth && bFull, "template side names: one line each, one fixed width, the full name on hover",
               QStringLiteral("n=%1 oneLine=%2 sameWidth=%3 full=%4").arg(lstNames.size()).arg(bOneLine).arg(bSameWidth).arg(bFull));
        auto* pLiveAuto = pSide->findChild<QCheckBox*>(QStringLiteral("tplLiveAuto_minScore"));   // 20261104 ZJH 查找期「最低分数」的自动勾
        auto* pModelAuto = pSide->findChild<QCheckBox*>(QStringLiteral("tplAuto_numLevels"));     // 20261104 ZJH 建模「金字塔层数」的自动勾
        QWidget* pLiveEd = pPage->liveEditor(QStringLiteral("minScore"));                          // 20261104 ZJH 最低分数的编辑器
        QWidget* pModelVal = pSide->findChild<QWidget*>(QStringLiteral("tplModel_numLevels"));    // 20261104 ZJH 金字塔层数的值
        const int nAutoX1 = pLiveAuto ? pLiveAuto->mapTo(pCol, QPoint(0, 0)).x() : -1;    // 20261104 ZJH 两颗勾的 x
        const int nAutoX2 = pModelAuto ? pModelAuto->mapTo(pCol, QPoint(0, 0)).x() : -2;
        const int nValX1 = pLiveEd ? pLiveEd->mapTo(pCol, QPoint(0, 0)).x() : -1;        // 20261104 ZJH 两个值的 x
        const int nValX2 = pModelVal ? pModelVal->mapTo(pCol, QPoint(0, 0)).x() : -2;
        expect(pLiveAuto && pModelAuto && pLiveAuto->isVisible() && pModelAuto->isVisible() && nAutoX1 == nAutoX2 && nValX1 == nValX2,
               "the auto ticks line up in their own column, the values in theirs", QStringLiteral("auto %1/%2 value %3/%4").arg(nAutoX1).arg(nAutoX2).arg(nValX1).arg(nValX2));
        QWidget* pTplName = pSide->findChild<QLabel*>(QStringLiteral("tplName:minScore"));                // 20261104 ZJH 模板区的一个名字
        QWidget* pPanelName = pCol->paramPanel()->findChild<QLabel*>(QStringLiteral("sideName:countMin"));   // 20261104 ZJH 参数面板的一个名字
        QWidget* pPanelEd = pCol->paramPanel()->rowEditor(QStringLiteral("countMin"));                     // 20261104 ZJH 参数面板那一行的编辑器
        const int nNameX1 = pTplName ? pTplName->mapTo(pCol, QPoint(0, 0)).x() : -1;
        const int nNameX2 = pPanelName ? pPanelName->mapTo(pCol, QPoint(0, 0)).x() : -2;
        const int nEdX2 = pPanelEd ? pPanelEd->mapTo(pCol, QPoint(0, 0)).x() : -2;
        expect(nNameX1 == nNameX2 && nValX1 == nEdX2 && pTplName && pTplName->width() == (pPanelName ? pPanelName->width() : -1),
               "template names and the param panel's names share one column, and so do their editors",
               QStringLiteral("name %1/%2 editor %3/%4").arg(nNameX1).arg(nNameX2).arg(nValX1).arg(nEdX2));
        // 20261104 ZJH 长名字（专家档「只保留最长的几条」在「高级」里）：打开高级，省略号 + 悬停全名
        auto* pAdv = pSide->findChild<QPushButton*>(QStringLiteral("tplModelAdvancedToggle"));   // 20261104 ZJH 「高级」
        auto* pLongName = pSide->findChild<QLabel*>(QStringLiteral("tplName:keepLongest"));       // 20261104 ZJH 长名字那一行
        expect(pAdv && pLongName && !pLongName->isVisible(), "the long-named expert row sits folded under Advanced");
        if (pAdv) pAdv->click();   // 20261104 ZJH 打开
        pump(50);
        const QString strLongFull = pLongName ? pLongName->property("fullName").toString() : QString();   // 20261104 ZJH 全名
        expect(pLongName && pLongName->isVisible() && pLongName->text() != strLongFull && pLongName->text().endsWith(QChar(0x2026)) && pLongName->toolTip().startsWith(strLongFull)
                   && !pLongName->wordWrap(),
               "a name too long for the column is elided with the full name on hover", pLongName ? pLongName->text() + QStringLiteral(" / ") + strLongFull : QString());
        auto* pAdvAuto = pSide->findChild<QCheckBox*>(QStringLiteral("tplAuto_contrast"));   // 20261104 ZJH 高级里「对比度」的自动勾
        expect(pAdvAuto && pAdvAuto->isVisible() && pAdvAuto->mapTo(pCol, QPoint(0, 0)).x() == nAutoX1, "advanced rows use the same auto column",
               pAdvAuto ? QString::number(pAdvAuto->mapTo(pCol, QPoint(0, 0)).x()) : QString());
        if (pAdv) pAdv->click();   // 20261104 ZJH 收回去
        pump(50);
        expect(pLongName && !pLongName->isVisible() && pAdvAuto && !pAdvAuto->isVisible(), "folding Advanced hides its rows again");
    }
    // 20261104 ZJH ④ 改了就生效、一步撤销：右栏里的最低分数回车就写进方案，窗口撤销撤回原值
    {
        auto* pSpin = qobject_cast<QDoubleSpinBox*>(pPage->liveEditor(QStringLiteral("minScore")));   // 20261104 ZJH 右栏里的编辑器
        const double dOld = pRig->sol.station(kPlain)->flow.node(strShape)->params.value(QStringLiteral("minScore")).toDouble();   // 20261104 ZJH 改之前
        expect(pSpin && pCol->isAncestorOf(pSpin), "the minScore editor sits in the side column");
        if (!pSpin) return g_nFails;   // 20261104 ZJH 没有编辑器：做不下去
        pSpin->setFocus();             // 20261104 ZJH 同人点进去
        pSpin->setValue(0.63);         // 20261104 ZJH 填一个新值
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);       // 20261104 ZJH 回车
        QCoreApplication::sendEvent(pSpin, &press);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier);
        QCoreApplication::sendEvent(pSpin, &release);
        pump(300);   // 20261104 ZJH 写进方案、右栏原地刷
        const double dNow = pRig->sol.station(kPlain)->flow.node(strShape)->params.value(QStringLiteral("minScore")).toDouble();   // 20261104 ZJH 改之后
        expect(std::abs(dNow - 0.63) < 1e-6, "Enter in the side column writes the live param at once", QString::number(dNow));
        bool bOk = false;   // 20261104 ZJH 撤销成没成
        const QString strMsg = pRig->pWin->undoRedo(true, &bOk);   // 20261104 ZJH 窗口撤销（同 Ctrl+Z）
        pump(300);
        const double dBack = pRig->sol.station(kPlain)->flow.node(strShape)->params.value(QStringLiteral("minScore")).toDouble();   // 20261104 ZJH 撤之后
        expect(bOk && std::abs(dBack - dOld) < 1e-6, "one undo puts the old value back", strMsg + QStringLiteral(" ") + QString::number(dBack));
        fnWideSide("after the edit and the undo the layout is unchanged");
    }
    // 20261104 ZJH ⑤ 「画模板」卡：标题露着，模型框 / 掩模 / 负区域 / 原点 / 擦边 + 重新框 / 取样都在卡里；训练 / 放弃改动在卡外照旧、增删模板在页顶
    {
        QWidget* pCard = pPage->drawCard();   // 20261104 ZJH 卡
        auto* pTitle = pCard ? pCard->findChild<QLabel*>(QStringLiteral("tplDrawCardTitle")) : nullptr;   // 20261104 ZJH 卡标题
        expect(pCard && pCard->isVisible() && pTitle && pTitle->isVisible() && pTitle->text() == QStringLiteral("画模板"), "the draw card shows with its title",
               pTitle ? pTitle->text() : QString());
        bool bAll = pCard != nullptr;   // 20261104 ZJH 七颗都在卡里、露着
        QStringList lstSeen;            // 20261104 ZJH 看到的字（汇报用）
        for (TplTool e : {TplTool::Box, TplTool::Mask, TplTool::Clutter, TplTool::Origin, TplTool::Erase}) {
            QPushButton* p = pPage->toolButton(e);   // 20261104 ZJH 这颗工具
            if (!p || !pCard || !pCard->isAncestorOf(p) || !p->isVisible() || !p->isEnabled()) bAll = false;   // 20261104 ZJH 不在 / 藏着 / 灰着
            if (p) lstSeen << p->text();
        }
        for (QPushButton* p : {pPage->redrawButton(), pPage->touchButton()}) {   // 20261104 ZJH 重新框、取样
            if (!p || !pCard || !pCard->isAncestorOf(p) || !p->isVisible()) bAll = false;
            if (p) lstSeen << p->text();
        }
        expect(bAll && lstSeen == QStringList{QStringLiteral("模型框"), QStringLiteral("掩模"), QStringLiteral("负区域"), QStringLiteral("原点"), QStringLiteral("擦边"),
                                              QStringLiteral("重新框"), QStringLiteral("取样")},
               "all seven drawing buttons are in the card", lstSeen.join(QLatin1Char(',')));
        bool bAdd = false, bRemove = false;   // 20261104 ZJH 增删模板露着
        for (QPushButton* p : pPage->findChildren<QPushButton*>()) {
            if (p->text() == QStringLiteral("新增模板") && p->isVisible()) bAdd = true;
            if (p->text() == QStringLiteral("删除模板") && p->isVisible()) bRemove = true;
        }
        expect(pPage->trainButton()->isVisible() && pPage->discardButton()->isVisible() && pCard && !pCard->isAncestorOf(pPage->trainButton()) && bAdd && bRemove
                   && pPage->sideText().contains(QStringLiteral("版本")),
               "train / discard, add / remove template and the versions stay");
        // 20261104 ZJH 点了走原来那条路：工具按钮 = 控制器换工具（掩模 / 负区域开区域会话），重新框 = 视图进拖框态，取样 = 进取样
        HalconView* pView = pPage->strip()->view();   // 20261104 ZJH 本页的大图视图
        pPage->toolButton(TplTool::Mask)->click();
        pump(100);
        expect(pCtl->tool() == TplTool::Mask && pPage->regionSessionKind() == RegionEditSession::Kind::Mask, "mask: the mask session opens");
        pPage->toolButton(TplTool::Clutter)->click();
        pump(100);
        expect(pCtl->tool() == TplTool::Clutter && pPage->regionSessionKind() == RegionEditSession::Kind::Clutter, "clutter: the clutter session opens");
        pPage->toolButton(TplTool::Origin)->click();
        pump(100);
        expect(pCtl->tool() == TplTool::Origin && !pPage->regionSessionActive(), "origin: the origin tool, no region session");
        pPage->toolButton(TplTool::Erase)->click();
        pump(100);
        expect(pCtl->tool() == TplTool::Erase && !pPage->regionSessionActive(), "erase: the erase tool");
        pPage->toolButton(TplTool::Box)->click();
        pump(100);
        expect(pCtl->tool() == TplTool::Box && !pView->roiDrawing(), "box: the box tool with handles (trained entry)");
        pPage->redrawButton()->click();
        pump(100);
        expect(pView->roiDrawing(), "redraw: dragging a new box");
        pPage->touchButton()->click();
        pump(100);
        expect(pPage->touchActive() && pView->touchActive() && !pView->roiDrawing(), "touch: sampling on (the redraw ends)");
        pPage->touchButton()->click();
        pump(100);
        expect(!pPage->touchActive(), "touch again: sampling off");
    }
    // 20261104 ZJH ⑥ 「工具面板」：工作区回来、中 7 / 右 2、模板区收回、参数面板列全；「‹ 模板」又是 6 / 3
    pPage->workspaceButton()->click();
    fnNarrowSide("tool panel: middle 7, side 2, the template side back home");
    {
        const QStringList lstKeys = pCol->paramPanel()->rowKeys();   // 20261104 ZJH 不再跳过
        expect(lstKeys.contains(QStringLiteral("scoreMin")) && lstKeys.contains(QStringLiteral("contrast")), "tool panel: the param panel lists everything again", lstKeys.join(QLatin1Char(',')));
    }
    s1bExpectMinSize(pRig, "tool panel keeps the window minimum within 1600x900");
    {
        QToolButton* pBack = nullptr;   // 20261104 ZJH 工作区左上「‹ 模板」
        for (QToolButton* p : pWs->findChildren<QToolButton*>()) {
            if (p->isVisible() && p->text() == QStringLiteral("模板")) pBack = p;
        }
        expect(pBack != nullptr, "the back-to-template button shows");
        if (pBack) pBack->click();
    }
    fnWideSide("back to the template: middle 6, side 3 again");
    // 20261104 ZJH ⑦ 判定步骤页：中 7 / 右 2、模板区收回；点回形状匹配又是 6 / 3
    StepBar* pSteps = pRig->pWin->stepBar();   // 20261104 ZJH 步骤条
    expect(pSteps && pSteps->clickStep(InspectStep::Judge), "click the judge step");
    pump(300);
    {
        QWidget* pJudge = pRig->pWin->shownStepPage();   // 20261104 ZJH 判定步骤页
        expect(pJudge && s1bGridPos(pGrid, pJudge) == QStringLiteral("1,3,7,7") && s1bGridPos(pGrid, pCol) == QStringLiteral("1,10,7,2") && !pPage->sideHandedOut()
                   && pPage->isAncestorOf(pSide) && pCol->templatePanel() == nullptr,
               "the judge step page: middle 7, side 2, the template side back home", s1bGridPos(pGrid, pJudge) + QStringLiteral(" / ") + s1bGridPos(pGrid, pCol));
    }
    pFlow->clickNode(strShape);   // 20261104 ZJH 点回形状匹配（选中没变：工具流程自己换回）
    fnWideSide("leaving the step page for the shape match: middle 6, side 3 again");
    // 20261104 ZJH ⑧ 整页做（藏着的「模板制作」那一段，同向导 / 位置工位 Mark）：模板区回本页、整页 (0,0,8,12)；回工作台又就地 6 / 3
    QPushButton* pBtnTpl = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));    // 20261104 ZJH 子页那一段（藏着，程序化点）
    QPushButton* pBtnWork = topButton(pRig->pWin.get(), QStringLiteral("工作台"));     // 20261104 ZJH 工作台那一段
    expect(pBtnTpl && pBtnWork, "top bar segments found");
    if (!pBtnTpl || !pBtnWork) return g_nFails;   // 20261104 ZJH 没有就做不下去
    pBtnTpl->click();
    pump(300);
    expect(s1bGridPos(pGrid, pPage) == QStringLiteral("0,0,8,12") && !pPage->sideHandedOut() && pPage->isAncestorOf(pSide) && pSide->isVisible() && !pCol->isVisible()
               && pPage->drawCard() && pPage->drawCard()->findChild<QLabel*>(QStringLiteral("tplDrawCardTitle")) && !pPage->drawCard()->findChild<QLabel*>(QStringLiteral("tplDrawCardTitle"))->isVisible(),
           "the full page keeps its own side and the old tool row", s1bGridPos(pGrid, pPage));
    pBtnWork->click();
    fnWideSide("back on the workbench: the shape match is in place again, middle 6, side 3");
    // 20261104 ZJH ⑨ 生产态：模板区回本页；回调机又交出去
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(300);
    expect(!pPage->sideHandedOut() && pPage->isAncestorOf(pSide) && pCol->templatePanel() == nullptr, "production: the template side is back home");
    pRig->enterSetup();
    fnWideSide("back in setup: middle 6, side 3 again");
    // 20261104 ZJH ⑩ 换回卡尺：7 / 2、模板区收回
    pFlow->clickNode(strCal);
    fnNarrowSide("caliper again: middle 7, side 2, the template side back home");
    s1bExpectMinSize(pRig, "caliper again keeps the window minimum within 1600x900");
    if (g_nFails == 0) std::printf("PASS tplcols\n");   // 20261104 ZJH 全过
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// 20261104 ZJH P3c：一份阈值档的卡尺波形（键同 CaliperTool 的 waveThreshold：框长 80、两端各外延 10 个样本，第 40 px 处一条暗→亮的边）
QVariantMap p3cSyntheticWave() {
    QVariantList lstProj, lstFilt, lstEnv;   // 20261104 ZJH 投影 / 滤波 / 门槛（等长）
    for (int k = 0; k <= 100; ++k) {         // 20261104 ZJH 101 个样本 = 80 + 2 × 10 + 1
        lstProj << (k < 50 ? 30.0 : 220.0);   // 20261104 ZJH 左暗右亮
        lstFilt << (k == 50 ? 190.0 : 0.0);   // 20261104 ZJH 边上一个峰
        lstEnv << 20.0;                        // 20261104 ZJH 阈值 20 一条直线
    }
    const QVariantList lstPeaks{QVariantMap{{QStringLiteral("t"), 40.0}, {QStringLiteral("r"), 190.0}, {QStringLiteral("snr"), 190.0}, {QStringLiteral("sel"), true}}};   // 20261104 ZJH 一个过阈值的峰
    return QVariantMap{{QStringLiteral("method"), QStringLiteral("threshold")}, {QStringLiteral("proj"), lstProj}, {QStringLiteral("filt"), lstFilt},
                       {QStringLiteral("env"), lstEnv}, {QStringLiteral("peaks"), lstPeaks}, {QStringLiteral("pad"), 10}, {QStringLiteral("length"), 80.0},
                       {QStringLiteral("sigma"), 1.0}, {QStringLiteral("gate"), 20.0}, {QStringLiteral("edges"), QVariantList{40.0}},
                       {QStringLiteral("reliable"), true}, {QStringLiteral("clickable"), true}};
}

// 20261104 ZJH P3c 场景 wavesplit（设计 2026-11-03-quartz-field-layout-design §4 P3「卡尺：CaliperWaveChart 占图区下方约三分之一高」）：
// 真运行画面、检测工位调机态选中卡尺，大图下面露出波形（台架没有调机图、跑不出真波形：直接喂一份，同编辑器 refreshProfileChart 那一跳）——
//   ① 检测排法开着 1:2 分高：窗口拉高（1600×1300）时波形 / (大图 + 波形) = 1/3 ± 0.04；
//   ② 台架窗口 1600×900：波形不低于 200、大图不低于 160；窗口最小尺寸 ≤ 1600×900；
//   ③ 装配工位不按检测排法：不分（旧样子）；回检测工位又分
int scenarioWaveSplit() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");   // 20261104 ZJH 台架搭成
    if (!pRig->bOk) return 1;         // 20261104 ZJH 没搭成：做不下去
    pRig->selectStation(kPlain);      // 20261104 ZJH 检测工位
    pRig->enterSetup();               // 20261104 ZJH 调机态
    QString strWhy;                   // 20261104 ZJH 插入失败的原因
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strCal = pRig->pEditor->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);           // 20261104 ZJH 卡尺
    pump(300);   // 20261104 ZJH 进方案
    expect(!strSrc.isEmpty() && !strCal.isEmpty(), "image source and caliper inserted", strWhy);
    if (strSrc.isEmpty() || strCal.isEmpty()) return g_nFails;   // 20261104 ZJH 没插进来：做不下去
    auto* pStrip = qobject_cast<PreviewStrip*>(pRig->pEditor->previewWidget());   // 20261104 ZJH 工作区里的预览条
    CaliperWaveChart* pWave = pStrip ? pStrip->waveChart() : nullptr;               // 20261104 ZJH 波形图
    HalconView* pView = pStrip ? pStrip->view() : nullptr;                          // 20261104 ZJH 大图
    expect(pStrip && pWave && pView, "preview strip, waveform chart and image view exist");
    if (!pStrip || !pWave || !pView) return g_nFails;   // 20261104 ZJH 缺一样做不下去
    pRig->pEditor->focusNode(kPlain, strCal);   // 20261104 ZJH 选中卡尺
    pump(200);
    expect(pStrip->waveShare(), "the inspection layout splits the image area 2:1");
    // 20261104 ZJH 喂一份波形、摆好
    auto fnShow = [&] {
        pStrip->showWave(p3cSyntheticWave(), strCal);   // 20261104 ZJH 同编辑器那一跳
        pump(150);                                      // 20261104 ZJH 摆好
    };
    auto fnShare = [pWave, pView] { return static_cast<double>(pWave->height()) / std::max(1, pWave->height() + pView->height()); };   // 20261104 ZJH 波形占图区几成
    // 20261104 ZJH ① 窗口拉高：约三分之一
    pRig->pWin->resize(1600, 1300);
    fnShow();
    std::printf("info wavesplit tall: win=%dx%d view=%d wave=%d share=%.3f\n", pRig->pWin->width(), pRig->pWin->height(), pView->height(), pWave->height(), fnShare());
    expect(pWave->isVisible() && std::abs(fnShare() - 1.0 / 3.0) <= 0.04, "a tall window: the waveform takes about a third of the image area (1/3 +- 0.04)",
           QStringLiteral("%1 / %2").arg(pWave->height()).arg(pView->height()));
    // 20261104 ZJH ② 台架窗口：最小高都在、窗口最小尺寸不超
    pRig->pWin->resize(1600, 900);
    fnShow();
    std::printf("info wavesplit rig: win=%dx%d view=%d wave=%d share=%.3f\n", pRig->pWin->width(), pRig->pWin->height(), pView->height(), pWave->height(), fnShare());
    // 20261104 ZJH P3 评审第 7 条：台架窗口高度不够 1:2——波形被最小高 200 顶住（就是 200，±2），大图拿剩下的且不低于 160（原来只打印、不断言占比）
    expect(pWave->isVisible() && std::abs(pWave->height() - 200) <= 2 && pView->height() >= 160, "the 1600x900 rig: the waveform sits at its 200 px minimum (+-2) and the image keeps 160 px",
           QStringLiteral("%1 / %2").arg(pWave->height()).arg(pView->height()));
    s1bExpectMinSize(pRig, "the caliper waveform keeps the window minimum within 1600x900");
    // 20261104 ZJH ③ 装配工位：旧样子；回检测工位又分
    pRig->selectStation(kAsm);
    pump(300);
    expect(!pStrip->waveShare(), "assembly station: no 2:1 split (the old look)");
    pRig->selectStation(kPlain);
    pump(300);
    expect(pStrip->waveShare(), "back on the inspection station: split again");
    if (g_nFails == 0) std::printf("PASS wavesplit\n");   // 20261104 ZJH 全过
    return g_nFails;   // 20261104 ZJH 失败数（0 = 全过）
}

// 20261011 ZJH Q2c-T11：方案保护（ADR 0009）——口令从注入的函数来（不弹模态框）
int scenarioProtect() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    QString strErr;
    expect(setProtection(&pRig->sol, QStringLiteral("s3cret"), &strErr), "solution protected", strErr);
    auto* pGate = new SolutionGate(pRig->sol);   // 20261011 ZJH 故意不释放
    int nAsked = 0;                                          // 20261011 ZJH 问了几次口令
    std::optional<QString> optNext = QStringLiteral("wrong");   // 20261011 ZJH 下一次答什么
    pGate->setPasswordFn([&](QWidget*, const QString&, const QString&) {
        ++nAsked;
        return optNext;
    });
    pRig->pWin->setSolutionGate(pGate);
    pump(150);
    TopBar* pTop = pRig->pWin->findChild<TopBar*>();
    QPushButton* pBtnSetup = topButton(pRig->pWin.get(), QStringLiteral("调机"));
    expect(pTop && pBtnSetup, "top bar and setup button found");
    if (!pTop || !pBtnSetup) return 1;
    expect(pTop->protectedMarkText().contains(QStringLiteral("已保护")), "top bar shows the protected mark", pTop->protectedMarkText());
    auto fnMode = [] { return AppMode::instance().mode() == AppMode::Mode::Setup ? QStringLiteral("setup") : QStringLiteral("run"); };
    // 20261011 ZJH ① 错口令：留在生产态
    pBtnSetup->click();
    pump(300);
    expect(nAsked == 1 && fnMode() == QStringLiteral("run"), "wrong password keeps run mode", QStringLiteral("asked=%1 mode=%2").arg(nAsked).arg(fnMode()));
    // 20261011 ZJH ② 对口令：进调机态
    optNext = QStringLiteral("s3cret");
    pBtnSetup->click();
    pump(300);
    expect(nAsked == 2 && fnMode() == QStringLiteral("setup"), "right password enters setup", QStringLiteral("asked=%1 mode=%2").arg(nAsked).arg(fnMode()));
    // 20261011 ZJH Q2c 评审 F19：方案名很长又受保护——编辑器顶栏的方案名会让路，窗口不被撑宽
    {
        const QString strOldName = pRig->sol.strName;
        pRig->sol.strName = QString(40, QChar(0x5F88)) + QStringLiteral("长的方案名");   // 20261011 ZJH 「很很很……长的方案名」
        pRig->pWin->setSolutionGate(pGate);   // 20261011 ZJH 重给方案名与「已保护」
        pump(300);
        const QSize szMin = pRig->pWin->centralWidget()->minimumSizeHint();
        expect(szMin.width() <= 1600 && pRig->pWin->width() <= 1600, "a long protected solution name does not widen the window",
               QStringLiteral("min %1, window %2").arg(szMin.width()).arg(pRig->pWin->width()));
        pRig->sol.strName = strOldName;
        pRig->pWin->setSolutionGate(pGate);
        pump(100);
    }
    // 20261011 ZJH 调机态里给检测工位插一个节点（⑥ 生产态开它的模板设置用）
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    pump(200);
    expect(!strSrc.isEmpty(), "node inserted", strWhy);
    // 20261011 ZJH ③ 回生产再进：本会话不再问
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    pBtnSetup->click();
    pump(300);
    expect(nAsked == 2 && fnMode() == QStringLiteral("setup"), "unlocked once per session", QStringLiteral("asked=%1 mode=%2").arg(nAsked).arg(fnMode()));
    // 20261011 ZJH ④ 换人：退回生产态；再进要重输
    PermGuard::instance().login(QStringLiteral("uichild2"), Role::Engineer);
    pump(300);
    expect(fnMode() == QStringLiteral("run"), "user change forces run mode on a protected solution", fnMode());
    pBtnSetup->click();
    pump(300);
    expect(nAsked == 3 && fnMode() == QStringLiteral("setup"), "asks again after the user change", QStringLiteral("asked=%1 mode=%2").arg(nAsked).arg(fnMode()));
    // 20261011 ZJH ⑤ 已停在调机态（启动恢复调机态）而方案锁着：接上闸那一刻退回生产态
    pGate->clear();
    pRig->pWin->setSolutionGate(pGate);
    pump(300);
    expect(fnMode() == QStringLiteral("run"), "attaching the gate while locked in setup falls back to run", fnMode());
    // 20261011 ZJH ⑥ 生产态开模板设置（左栏双击节点那条路）：要口令——取消不开窗、输对才开
    RailBar* pRail = pRig->pWin->findChild<RailBar*>();
    expect(pRail != nullptr, "rail found");
    if (!pRail) return 1;
    QSignalSpy spyNodeSetup(pRig->pWin.get(), &RunWindow::nodeSetupRequested);
    optNext = std::nullopt;
    const int nBefore = nAsked;
    emit pRail->nodeActivated(kPlain, strSrc);
    pump(200);
    std::printf("info nodesetup asked=%d->%d spy=%d\n", nBefore, nAsked, static_cast<int>(spyNodeSetup.count()));
    expect(nAsked == nBefore + 1 && spyNodeSetup.count() == 0, "run-mode node setup asks the password; cancel opens nothing");
    optNext = QStringLiteral("s3cret");
    emit pRail->nodeActivated(kPlain, strSrc);
    pump(300);
    // 20261027 ZJH P2-h4：不再开节点设置窗口——输对口令后进调机态、在主窗口里调这个节点
    expect(spyNodeSetup.count() == 0 && fnMode() == QStringLiteral("setup"), "run-mode node setup enters setup after the right password instead of opening a window",
           QStringLiteral("spy=%1 mode=%2").arg(spyNodeSetup.count()).arg(fnMode()));
    // 20261011 ZJH ⑦' Q2c 评审 F24：换型后重新核锁——同一把锁（同一流程）留在调机态；换到另一把锁退回生产态
    {
        AppMode::instance().setMode(AppMode::Mode::Run);   // 20261027 ZJH P2-h4 评审 5：⑥ 之后已在调机态——先回生产态，下面这一下才是真进调机
        pump(200);
        optNext = QStringLiteral("s3cret");
        pBtnSetup->click();
        pump(300);
        expect(fnMode() == QStringLiteral("setup"), "back in setup before the recipe switch", fnMode());
        pRig->pWin->reapplySolutionLock();   // 20261011 ZJH 换到同一流程的配方（锁没变）
        pump(200);
        expect(fnMode() == QStringLiteral("setup"), "same lock after the switch keeps setup", fnMode());
        QString strErr2;
        expect(setProtection(&pRig->sol, QStringLiteral("other-lock"), &strErr2), "another lock", strErr2);   // 20261011 ZJH 换到另一流程（另一把锁）
        pRig->pWin->reapplySolutionLock();
        pump(300);
        expect(fnMode() == QStringLiteral("run"), "a different lock after the switch forces run mode", fnMode());
        expect(setProtection(&pRig->sol, QStringLiteral("s3cret"), &strErr2), "lock back", strErr2);
    }
    // 20261011 ZJH ⑦ 审计：方案保护有记录，口令原文一个都没有
    std::printf("info audit protect=%d secret=%d wrong=%d\n", auditCount(QStringLiteral("方案保护")), auditCount(QStringLiteral("s3cret")),
                auditCount(QStringLiteral("wrong")));
    expect(auditCount(QStringLiteral("方案保护")) >= 3, "protection events audited");
    expect(auditCount(QStringLiteral("s3cret")) == 0 && auditCount(QStringLiteral("wrong")) == 0, "no password text in the audit");
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH 场景 wizard（Q2e-T6）：调机态第三页「新建装配工位」4 步向导。20261011 ZJH Q2e-T7：台架的向导钩子走组合根那一跳
// （createAssembly / removeAssembly / applyAssemblyDef，与 main 同一个函数）；台架没有装配器：不查忙、不重装，收尾照样重铺。
// 20261011 ZJH Q2e 评审修正：新工位的产线用一个可编程的假产线顶上（发一个动作 → 50 ms 后回完成），把标定与试跑的等待回路、
// 忙时被拒留着跑完自己生效（第 2 步阶段板始终按方案那份摆）、没变不重装、表格不重摆、长工位名都走一遍
namespace {

// 20261011 ZJH 新工位的假产线：发一个动作记下请求号与动作，50 ms 后回完成（计算带产品偏差与目标轴位）
struct WizardLine {
    bool bRunning = false;               // 产线在跑（装配上了、启动了）
    bool bBusy = false;                  // 有动作在等完成
    bool bApplyBusy = false;             // 改设置时装作「任一装配工位动作进行中」
    quint64 nNextReq = 0;                // 请求号
    qa::AsmCompletion last;              // 最近一次完成
    QVector<qa::AsmAction> vecFired;     // 发过的动作（按顺序）
    int nApplyDef = 0;                   // 改设置钩子真改成的次数
};

}   // namespace

int scenarioWizard() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    auto* pLine = new WizardLine();   // 20261011 ZJH 故意不释放
    // 20261011 ZJH 向导钩子
    AsmWizardHooks wh;
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnRemove = [r](const QString& strName, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r] { r->pWin->reloadStations(QStringLiteral("删除装配工位"), QString()); };
        return quartz::app::removeAssembly(&r->sol, strName, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r, pLine](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        if (pLine->bApplyBusy) {   // 20261011 ZJH 与组合根同一句：忙时拒、方案不动
            if (pErr) *pErr = QStringLiteral("装配工位「装配1」动作进行中：跑完再改设置");
            return false;
        }
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        const bool bOk = quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
        if (bOk) ++pLine->nApplyDef;
        return bOk;
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [pLine] { return pLine->bApplyBusy; };
    wh.fnStatus = [pLine](const QString&) {
        AsmStatusView v;
        v.bHasRuntime = pLine->bRunning;
        v.bLineRunning = pLine->bRunning;
        v.bBusy = pLine->bBusy;
        v.last = pLine->last;
        return v;
    };
    wh.fnFire = [pLine](const QString&, qa::AsmAction eA, quint64* pReq, QString* pErr) {
        if (!pLine->bRunning) {
            if (pErr) *pErr = QStringLiteral("没装配上");
            return false;
        }
        if (pLine->bBusy) {
            if (pErr) *pErr = QStringLiteral("忙");
            return false;
        }
        const quint64 nReq = ++pLine->nNextReq;   // 20261011 ZJH 新请求号
        if (pReq) *pReq = nReq;
        pLine->vecFired << eA;
        pLine->bBusy = true;
        QTimer::singleShot(50, [pLine, nReq, eA] {   // 20261011 ZJH 50 ms 后回完成
            qa::AsmCompletion c;
            c.nReqId = nReq;
            c.req.eAction = eA;
            c.bOk = true;
            if (eA == qa::AsmAction::Compute) {
                c.bHasAxis = true;
                c.bHasDev = true;
                c.poseDev = quartz::align::Pose{0.001 * static_cast<double>(nReq), -0.002, 0.01};
            }
            pLine->last = c;
            pLine->bBusy = false;
        });
        return true;
    };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    // 20261023 ZJH P2-f1 位置的 Mark 训没训（假的：一个开关，第 3 步先没训、在模板页「训好」后打开）
    auto* pMarksTrained = new bool(false);       // 20261023 ZJH 故意不释放（_Exit 收尾）
    auto* pMarkAsked = new QStringList();        // 20261023 ZJH 评审 A-3：记下问的是哪个「位置工位/节点」（拼错了也能被抓到；20261102 ZJH 删 BV：不再带品种）
    wh.fnMarkTrained = [pMarksTrained, pMarkAsked](const QString& strSt, const QString& strNode) {
        pMarkAsked->append(QStringLiteral("%1/%2").arg(strSt, strNode));   // 20261023 ZJH 记实参
        return *pMarksTrained;                    // 20261023 ZJH 开关
    };
    // 20261012 ZJH Q5-T7：一键调优的两个钩子（假的：每个装配工位一把卡尺；调一次记一次数、交回一行）。
    // 20261012 ZJH Q5 评审：一键调优是异步的（组合根在专用执行器的工作线程上试跑）——假钩子 300 ms 后交回
    auto* pTuneCalls = new int(0);   // 20261012 ZJH 故意不释放（_Exit 收尾）
    wh.fnTunable = [](const QString& strSt) { return QStringList{strSt + QStringLiteral("·目标1 · 卡尺1")}; };
    wh.fnAutoTune = [pTuneCalls](const QString& strSt, std::function<void(const qa::AsmAutoTuneReport&)> fnDone, QString*) {
        ++*pTuneCalls;
        qa::AsmAutoTuneReport r;
        r.nTuned = 1;
        r.lstLines << strSt + QStringLiteral("·目标1 · 卡尺1：阈值 250 → 40");
        QTimer::singleShot(300, [fnDone, r] { if (fnDone) fnDone(r); });   // 20261012 ZJH 之后的事件循环里交回
        return true;
    };
    auto* pWiz = new AsmWizardPage();   // 20261011 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    // 20261011 ZJH 模板制作页（第 4 步「去训练 Mark」跳过去；评估器换假的）
    TemplatePageHooks th;
    th.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };
    th.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->hoImage = tplGrayImage(80);
        return p;
    };
    th.fnPermitEdit = [] { return true; };
    th.fnUser = [] { return QStringLiteral("uichild"); };
    th.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    th.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, th);   // 20261011 ZJH 故意不释放
    auto* pTpl = new TemplatePage(pCtl);
    pRig->pWin->setTemplatePage(pTpl);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));   // 20261011 ZJH 编辑器顶栏工位下拉旁
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    // 20261011 ZJH ① 入口只在调机态露
    expect(!pEntry->isVisible(), "entry hidden in production mode");
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    expect(pEntry->isVisible(), "entry shown in setup mode");
    expect(pEntry->text().contains(QStringLiteral("新建装配工位")), "entry says new", pEntry->text());
    pEntry->click();
    pump(400);
    expect(pRig->pWin->setupPage() == 2 && pWiz->isVisible(), "wizard page shown",
           QStringLiteral("page=%1 visible=%2").arg(pRig->pWin->setupPage()).arg(pWiz->isVisible()));
    QPushButton* pBtnWork = topButton(pRig->pWin.get(), QStringLiteral("工作台"));
    QPushButton* pBtnTpl = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));
    expect(pBtnWork && pBtnTpl && !pBtnWork->isChecked() && !pBtnTpl->isChecked(), "top bar segments both unpressed on the wizard page");
    if (!pBtnWork) return 1;
    expect(pWiz->step() == 1, "starts at step 1");
    expect(pWiz->nameText() == QStringLiteral("装配2"), "default name skips the existing one", pWiz->nameText());
    // 20261011 ZJH ② 第 1 步：两点四个位置（相机按点轮换）→ 生成主干
    expect(pWiz->setPositionCountUi(4), "position count 4");
    pump(200);
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261011 ZJH 设了就存截图（文档 / 人工看效果用，用例本身不依赖）
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q2e-wizard-step1.png"));
    }
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    // 20261026 ZJH P2-f2a：两点四个位置 + 每台相机补一个标定点（标定看它自己的 Mark，不借产品 Mark）；标定点的位置工位方案级
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy) && dNew.vecPositions.size() == 6 && dNew.vecPositions.at(4).eRole == qa::AsmRole::Calib
               && dNew.vecPositions.at(5).eRole == qa::AsmRole::Calib && dNew.vecPositions.at(4).strCamera != dNew.vecPositions.at(5).strCamera,
           "def has four positions and a calib point per camera", strWhy);
    const qv::StationDef* pCalSt = dNew.vecPositions.size() == 6 ? pRig->sol.station(dNew.vecPositions.at(4).strStation) : nullptr;
    expect(pCalSt && pCalSt->extra.value(QStringLiteral("solutionScoped")).toBool(), "the calib point's position station is solution scoped");
    expect(qa::trunkMatches(pNew->flow, dNew, &strWhy), "trunk generated", strWhy);
    expect(pRig->sol.station(qa::positionStationName(QStringLiteral("装配2"), QStringLiteral("对象2"))) != nullptr, "position stations created");
    expect(pWiz->step() == 2, "moved to step 2");
    expect(pWiz->inProgress() && pWiz->progressName() == QStringLiteral("装配2"), "wizard in progress");
    expect(pEntry->text().contains(QStringLiteral("装配2")), "entry now resumes 装配2", pEntry->text());
    AsmStageBoard* pBoard = pWiz->board();
    expect(pBoard && pBoard->cardNodes().contains(qa::trunk::kLoop), "board shows the loop card",
           pBoard ? pBoard->cardNodes().join(QLatin1Char(',')) : QString());
    if (!pBoard) return 1;
    // 20261012 ZJH Q8 评审 B-I4：向导这块阶段板没有机台页——「工步 | 机台」切换藏起、切不过去
    expect(!pBoard->machinePageAvailable() && pBoard->machineTabButton()->isHidden() && pBoard->cardsTabButton()->isHidden() && !pBoard->showMachinePage(true),
           "wizard board hides the machine page switch");
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/q2e-wizard-step2.png"));
    // 20261011 ZJH ③ 没变不重装：闭环勾掉又勾回（停手 0.8 s 之内）→ 草稿与方案一样，不调改设置钩子（产线不停）
    const int nApply0 = pLine->nApplyDef;
    expect(pWiz->setLoopUi(false) && pWiz->setLoopUi(true), "loop toggled off and back on");
    pump(1500);
    expect(pLine->nApplyDef == nApply0, "an unchanged draft is not applied", QString::number(pLine->nApplyDef - nApply0));
    // 20261011 ZJH ④ 忙时被拒：改动留着，阶段板仍按方案那份摆（闭环卡片还在）；不忙了自己生效
    pLine->bApplyBusy = true;
    expect(pWiz->setLoopUi(false), "loop off while another station is busy");
    pump(1500);
    pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew && qa::assemblyDefOf(*pNew, &dNew, &strWhy) && dNew.sections.bLoop, "busy: the solution still has the loop");
    expect(pWiz->messageText().contains(QStringLiteral("动作进行中")), "busy: the message says it waits", pWiz->messageText());
    expect(pWiz->pressStep(1) && pWiz->pressStep(2), "step around while the change waits");   // 20261011 ZJH 换页会整页重刷
    pump(300);
    expect(pBoard->cardNodes().contains(qa::trunk::kLoop), "busy: the board follows the solution, not the draft", pBoard->cardNodes().join(QLatin1Char(',')));
    pLine->bApplyBusy = false;
    pump(1500);
    pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew && qa::assemblyDefOf(*pNew, &dNew, &strWhy) && !dNew.sections.bLoop, "not busy: applied by itself");
    expect(pNew && !pNew->flow.node(qa::trunk::kLoop), "no loop node in the trunk");
    expect(!pBoard->cardNodes().contains(qa::trunk::kLoop), "no loop card", pBoard->cardNodes().join(QLatin1Char(',')));
    expect(!pBoard->actionEnabled(qa::AsmAction::Full), "full greyed");
    expect(pBoard->actionTip(qa::AsmAction::Full).contains(QStringLiteral("闭环")), "full tip says the loop section", pBoard->actionTip(qa::AsmAction::Full));
    // 20261011 ZJH ⑤ 回第 1 步改一行的相机：停手生效之后表格不整张重摆（另一行的下拉还是原来那个部件）
    expect(pWiz->pressStep(1), "back to step 1");
    pump(300);
    QPointer<QWidget> pCell0 = pWiz->positionCellWidget(0, 1);
    auto* pCam1 = qobject_cast<QComboBox*>(pWiz->positionCellWidget(1, 1));
    expect(!pCell0.isNull() && pCam1 != nullptr, "table cell widgets found");
    if (pCell0.isNull() || !pCam1) return 1;
    pCam1->setCurrentText(QStringLiteral("相机3"));   // 20261011 ZJH 对象1 换到相机3（与用户选下拉同一条路）
    pump(1500);
    pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew && qa::assemblyDefOf(*pNew, &dNew, &strWhy) && dNew.vecPositions.size() == 6 && dNew.vecPositions.at(1).strCamera == QStringLiteral("相机3"),
           "the camera change is applied");
    expect(!pCell0.isNull(), "the table was not rebuilt after applying");
    // 20261011 ZJH ⑥ 第 3 步：产线没起时「全部开始」灰并说原因；起了能发、等到完成
    expect(pWiz->pressStep(3), "to step 3");
    pump(300);
    expect(pWiz->step() == 3, "at step 3");
    expect(!pWiz->calibStartEnabled(), "calibrate greyed without a running line");
    // 20261026 ZJH P2-f2c 标定方式：只有模板可选，二维码 / 棋盘格灰（P6）
    {
        auto* pMethod = pWiz->findChild<QComboBox*>(QStringLiteral("wizCalibMethod"));
        auto* pItems = pMethod ? qobject_cast<QStandardItemModel*>(pMethod->model()) : nullptr;
        expect(pMethod && pMethod->isVisible() && pMethod->count() == 4 && pMethod->currentData().toString() == QStringLiteral("template"), "calib method combo on step 3, template chosen");
        expect(pItems && pItems->item(0)->isEnabled() && !pItems->item(1)->isEnabled() && !pItems->item(2)->isEnabled() && !pItems->item(3)->isEnabled(),
               "only the template method is selectable");
    }
    expect(pWiz->calibStartTip().contains(QStringLiteral("启动")), "calibrate tip says start the line", pWiz->calibStartTip());
    const QStringList lstCal = pWiz->calibRowTexts();
    expect(lstCal.join(QLatin1Char('\n')).contains(QStringLiteral("相机3 · 对象")), "calibration rows follow the solution", lstCal.join(QLatin1Char('\n')));
    pLine->bRunning = true;
    pump(500);
    // 20261023 ZJH P2-f1 标定来源的 Mark 没训：「全部开始」灰并点名、第 3 步就地列「训练」按钮，点了跳模板制作页选中那一条；训好回来门放开
    expect(!pWiz->calibStartEnabled() && pWiz->calibStartTip().contains(QStringLiteral("还没训练")) && pWiz->calibStartTip().contains(QStringLiteral("对象1")),
           "P2-f1: untrained source Mark keeps calibrate greyed and names the position", pWiz->calibStartTip());
    expect(pWiz->calibMarkPositions().contains(QStringLiteral("对象1")) && !pWiz->calibMarkPositions().contains(QStringLiteral("目标1")),
           "P2-f1: step 3 lists only the calibration sources (objects), not the targets", pWiz->calibMarkPositions().join(QLatin1Char(',')));
    const QString strAsked = QStringLiteral("%1/Mark").arg(qa::positionStationName(QStringLiteral("装配2"), QStringLiteral("对象1")));   // 20261023 ZJH 该问的那一条（20261102 ZJH 删 BV：不带品种）
    expect(pMarkAsked->contains(strAsked), "P2-f1: the hook is asked for the position station's Mark", pMarkAsked->join(QLatin1Char(',')));
    expect(pWiz->pressCalibMark(QStringLiteral("对象1")), "P2-f1: press train on step 3");
    pump(500);                                   // 20261023 ZJH 等跳页、模板页选中条目
    const TemplateEntry* pE3 = pCtl->current();  // 20261023 ZJH 模板页此刻选中的那一条
    expect(pRig->pWin->setupPage() == 1 && pE3 && pE3->strStation == qa::positionStationName(QStringLiteral("装配2"), QStringLiteral("对象1")) && pE3->strNode == QStringLiteral("Mark"),
           "P2-f1: template page focuses the calibration source's Mark",
           QStringLiteral("page=%1 station=%2 node=%3").arg(pRig->pWin->setupPage()).arg(pE3 ? pE3->strStation : QString(), pE3 ? pE3->strNode : QString()));
    *pMarksTrained = true;   // 20261023 ZJH 当它在模板页训好了
    // 20261103 ZJH U4：向导里去做模板是整页（工作台上就地不了位置工位的 Mark），页顶有「返回向导」；点它回到第 3 步（不用回工作台再点入口）
    expect(pTpl->backButton() && pTpl->backButton()->isVisible() && pTpl->backButton()->text() == QStringLiteral("返回向导") && !pTpl->embedded(),
           "the full template page from the wizard offers back to the wizard", pTpl->backButton() ? pTpl->backButton()->text() : QString());
    if (pTpl->backButton()) pTpl->backButton()->click();
    pump(500);               // 20261023 ZJH 轮询刷一次门
    expect(pRig->pWin->setupPage() == 2 && !pTpl->backButton()->isVisible(), "back to the wizard, the back button gone", QString::number(pRig->pWin->setupPage()));
    expect(pWiz->step() == 3 && pWiz->calibMarkPositions().isEmpty(), "P2-f1: back on step 3 the train row is gone once trained", QString::number(pWiz->step()));
    expect(pWiz->calibStartEnabled(), "calibrate enabled once the line runs", pWiz->calibStartTip());
    expect(pWiz->pressCalibStart(), "press calibrate");
    expect(pumpUntil([&] { return pWiz->messageText().contains(QStringLiteral("标定完成")); }, 3000), "calibration completion seen", pWiz->messageText());
    expect(pLine->vecFired.size() == 1 && pLine->vecFired.first() == qa::AsmAction::Calibrate, "calibrate sent once", QString::number(pLine->vecFired.size()));
    // 20261011 ZJH ⑦ 第 4 步：一键调优（20261012 ZJH Q5-T7 翻锚点：可用，按了调钩子、汇总写在按钮下面）；试跑前「完成」灰；
    // 「去训练 Mark」跳模板制作页并选中这一条；回工作台再点入口接着第 4 步
    expect(pWiz->pressNext(), "to step 4");
    pump(300);
    expect(pWiz->step() == 4, "at step 4");
    auto* pTeachNo = pWiz->findChild<QPushButton*>(QStringLiteral("wizPickTeach"));   // 20261013 ZJH Q9c 评审 B-M11：没有拾取段时示教一行藏着
    expect(pTeachNo && !pTeachNo->isVisible(), "no pick section: the teach row is hidden");
    expect(pWiz->autoTuneEnabled() && pWiz->autoTuneTip().contains(QStringLiteral("卡尺1")), "auto tune available and names the tools", pWiz->autoTuneTip());
    expect(pWiz->pressAutoTune(), "press auto tune");
    // 20261012 ZJH Q5 评审 B-8：跑的期间一键调优、试跑都灰着（按钮旁写原因），汇总还没出来
    expect(!pWiz->autoTuneEnabled() && pWiz->autoTuneTip().contains(QStringLiteral("一键调优在跑")) && !pWiz->trialEnabled(),
           "auto tune and trial greyed while tuning", pWiz->autoTuneTip() + QStringLiteral(" / ") + pWiz->trialTip());
    expect(pWiz->autoTuneResultText().isEmpty(), "no summary before the job comes back", pWiz->autoTuneResultText());
    pump(600);
    expect(pWiz->autoTuneEnabled(), "auto tune available again once it comes back", pWiz->autoTuneTip());
    expect(*pTuneCalls == 1 && pWiz->autoTuneResultText().contains(QStringLiteral("调了 1 个"))
               && pWiz->autoTuneResultText().contains(QStringLiteral("阈值 250 → 40")),
           "auto tune hook called once and the summary shown", pWiz->autoTuneResultText());
    expect(!pWiz->finishEnabled(), "finish greyed before a trial");
    expect(!pWiz->pressTrainMark(dNew.vecPositions.value(4).strName), "P2-f2c: step 4 lists only product Marks (calib points train on step 3)");
    expect(pWiz->pressTrainMark(QStringLiteral("目标1")), "press train mark");
    pump(500);
    const TemplateEntry* pE = pCtl->current();
    expect(pRig->pWin->setupPage() == 1 && pTpl->isVisible() && pE && pE->strStation == qa::positionStationName(QStringLiteral("装配2"), QStringLiteral("目标1"))
               && pE->strNode == QStringLiteral("Mark"),
           "template page focuses the position's Mark",
           QStringLiteral("page=%1 station=%2 node=%3").arg(pRig->pWin->setupPage()).arg(pE ? pE->strStation : QString(), pE ? pE->strNode : QString()));
    pBtnWork->click();
    pump(400);
    expect(pEntry->isVisible() && pEntry->text().contains(QStringLiteral("装配2")), "entry on the workbench resumes 装配2", pEntry->text());
    pEntry->click();
    pump(400);
    expect(pRig->pWin->setupPage() == 2 && pWiz->step() == 4, "entry resumes at step 4", QStringLiteral("page=%1 step=%2").arg(pRig->pWin->setupPage()).arg(pWiz->step()));
    // 20261026 ZJH P2-f2c 第 5 步：试跑
    expect(pWiz->pressNext(), "to step 5");
    pump(300);
    expect(pWiz->step() == 5, "at step 5", QString::number(pWiz->step()));
    // 20261011 ZJH ⑧ 试跑 3 次：每次依次发「拍目标」「拍对象」「计算」并等各自完成；汇总 3 次通过；「完成」亮
    pLine->vecFired.clear();
    expect(pWiz->setTrialCountUi(3) && pWiz->pressTrial(), "start a 3-run trial");
    // 20261012 ZJH Q5 评审 B-8：试跑期间一键调优灰着（写参当场热更新，试跑汇总会混着两套参数）
    expect(!pWiz->autoTuneEnabled() && pWiz->autoTuneTip().contains(QStringLiteral("试跑")), "auto tune greyed while the trial runs", pWiz->autoTuneTip());
    expect(pumpUntil([&] { return pWiz->trialSummaryText().contains(QStringLiteral("通过 3 次")); }, 6000), "trial summary 3 of 3", pWiz->trialSummaryText());
    const QVector<qa::AsmAction> vecWant = {qa::AsmAction::Target, qa::AsmAction::Object, qa::AsmAction::Compute,
                                            qa::AsmAction::Target, qa::AsmAction::Object, qa::AsmAction::Compute,
                                            qa::AsmAction::Target, qa::AsmAction::Object, qa::AsmAction::Compute};
    expect(pLine->vecFired == vecWant, "each run fires target, object, compute in order", QString::number(pLine->vecFired.size()));
    expect(pWiz->finishEnabled(), "finish enabled after the trial");
    // 20261011 ZJH ⑨ 删除：第一下待确认，第二下删——工位与它的位置工位都没了，向导回空白第 1 步、入口回「新建」
    expect(pWiz->pressDelete() && pWiz->deleteArmed(), "delete armed");
    expect(pRig->sol.station(QStringLiteral("装配2")) != nullptr, "not deleted on the first press");
    expect(pWiz->pressDelete(), "delete confirmed");
    pump(400);
    expect(pRig->sol.station(QStringLiteral("装配2")) == nullptr, "station deleted");
    bool bLeft = false;   // 20261011 ZJH 还留着它名下的工位
    for (const qv::StationDef& st : pRig->sol.stations) bLeft = bLeft || st.strName.startsWith(QStringLiteral("装配2·"));
    expect(!bLeft, "position stations deleted");
    expect(pWiz->step() == 1 && !pWiz->inProgress() && pWiz->nameText() == QStringLiteral("装配2"), "wizard back to a blank step 1");
    // 20261012 ZJH Q5 评审 B-9：删掉的工位的一键调优汇总不留
    expect(pWiz->autoTuneResultText().isEmpty(), "the auto tune summary goes with the deleted station", pWiz->autoTuneResultText());
    expect(pEntry->text().contains(QStringLiteral("新建装配工位")), "entry says new again", pEntry->text());
    // 20261011 ZJH ⑩ 长工位名（40 字）：入口字省略、悬停看全名；回工作台后窗口实宽没被撑出屏幕（无边框全屏的老坑）
    const QString strLong = QString(40, QChar(0x88C5));   // 20261011 ZJH 40 个「装」
    expect(pWiz->setNameUi(strLong), "type a 40-char name");
    expect(pWiz->pressNext(), "generate with the long name", pWiz->problemText());
    pump(500);
    expect(pRig->sol.station(strLong) != nullptr, "long-named station created");
    expect(pEntry->text().contains(QChar(0x2026)) && pEntry->toolTip().contains(strLong), "entry elides the long name", pEntry->text());
    // 20261011 ZJH ⑪ 回工作台；窗口实宽
    expect(pWiz->pressLeave(), "leave");
    pump(400);
    expect(pRig->pWin->setupPage() == 0 && !pWiz->isVisible(), "back on the workbench");
    expect(pEntry->isVisible(), "entry visible on the workbench");
    expect(pRig->pWin->width() <= 1600, "window not widened", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q3-T5 场景 aface（一）（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §4）：方案有装配工位 → 两套画面自动换装配出厂、
// 看板上屏（模板状态不上屏）；生产网格只有普通工位与位置工位的格（左栏照旧有装配工位）；看板跟随（普通工位 → 第一个装配工位、位置工位 → 它的装配工位）；
// 金标巡检 / 精度体检灰（Q6）；单次触发 = 全流程，跑完判定 / 引导量 / 运动输出 / 残差 / 最近触发跟上；双击最近触发 → 调机态、左栏装配工位、
// 工步追踪选中那一轮、记审计；窗口实宽不超过 1600
int scenarioAFace() {
    auto* pRig = new AsmUiRig(true);   // 20261011 ZJH 带位置工位；故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pump(300);
    AsmDashboard* pDash = pRig->pWin->asmDashboard();
    TemplateStatusPanel* pTpl = pRig->pWin->templateStatusPanel();
    expect(pDash != nullptr && pTpl != nullptr, "dashboard and template status panel exist");
    if (!pDash || !pTpl) return 1;
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "starts in production");
    // 20261011 ZJH 出厂布局按方案换：两套画面都是没改过的检测出厂 → 换成装配出厂（不落盘）
    const UiDoc docAsm = UiDoc::factoryDoc(true);   // 20261019 ZJH Q14a：改看画面文档（两个视图都换成装配出厂）
    expect(pRig->pWin->uiDoc().vecViews.at(0).vecWidgets == docAsm.vecViews.at(0).vecWidgets, "operator view swapped to the assembly factory layout");
    expect(pRig->pWin->uiDoc().vecViews.at(1).vecWidgets == docAsm.vecViews.at(1).vecWidgets, "engineer view swapped to the assembly factory layout");
    expect(pDash->isVisible(), "dashboard on screen");
    // 20261102 ZJH 第 1 刀 A9（docs/界面与原型操作对照-2026-11-02.md）：装配出厂也有右栏页签了——模板状态是页签第一页（原来不上屏），
    // 历史 / 报警 / 检查项也在页签里（检查项没单独摆）
    SideTabsPanel* pSide = pRig->pWin->findChild<SideTabsPanel*>();   // 20261102 ZJH 右栏页签
    expect(pSide != nullptr && pSide->isVisible(), "side tabs on the assembly factory screen");
    expect(pTpl->isVisible(), "template status shown as the first side tab");
    expect(pSide && pSide->hasPage(QStringLiteral("history")) && pSide->hasPage(QStringLiteral("alarm")) && pSide->hasPage(QStringLiteral("checks")),
           "history, alarm and check items are side-tab pages");
    // 20261011 ZJH 生产网格只摆有图的格
    const QStringList lstGrid = pRig->pWin->gridStations();
    std::printf("info grid=%s\n", qPrintable(lstGrid.join(QLatin1Char(','))));
    expect(!lstGrid.contains(kAsm), "no grid tile for the assembly station", lstGrid.join(QLatin1Char(',')));
    // 20261026 ZJH P2-e2b：位置工位按相机合格——四个位置两台相机 = 两格（键 = 每台相机的第一个位置工位）
    expect(lstGrid == (QStringList{kPlain, kAsm + QStringLiteral("·目标1"), kAsm + QStringLiteral("·目标2")}), "grid = plain station + one tile per camera", lstGrid.join(QLatin1Char(',')));
    pRig->selectStation(kAsm);
    expect(pRig->pWin->currentStation() == kAsm, "rail still lists the assembly station");
    // 20261011 ZJH 看板跟随
    pRig->selectStation(kPlain);
    expect(pDash->station() == kAsm, "plain station selected: dashboard shows the first assembly station", pDash->station());
    pRig->selectStation(kAsm + QStringLiteral("·目标1"));
    expect(pRig->pWin->currentStation() == kAsm + QStringLiteral("·目标1"), "position station selected");
    expect(pDash->station() == kAsm, "position station selected: dashboard shows its assembly station", pDash->station());
    // 20261011 ZJH 运行段：单次触发 = 全流程。20261012 ZJH Q6-T7：金标巡检 / 精度体检接上了（不再灰着写「Q6 提供」）；
    // 这个台架没接体检页：点巡检，看板就地写「没接上」（走的是运行画面那一跳）
    expect(pumpUntil([pDash] { return pDash->goldenEnabled(); }, 3000) && !pDash->goldenTip().contains(QStringLiteral("Q6")), "golden check enabled", pDash->goldenTip());
    expect(pDash->diagEnabled() && !pDash->diagTip().contains(QStringLiteral("Q6")), "precision check enabled", pDash->diagTip());
    expect(pDash->clickGolden(), "golden check clicked");
    expect(pumpUntil([pDash] { return pDash->goldenResultText().contains(QStringLiteral("没接上")); }, 3000), "no precision page: the board says so in place",
           pDash->goldenResultText());
    expect(pumpUntil([pDash] { return pDash->singleTriggerEnabled(); }, 3000), "single trigger enabled when idle");
    expect(pDash->singleTriggerTip().contains(QStringLiteral("全流程")), "single trigger = full cycle", pDash->singleTriggerTip());
    expect(pDash->verdictHead().contains(QStringLiteral("还没有触发")), "no trigger yet", pDash->verdictHead());
    expect(pDash->clickSingleTrigger(), "single trigger clicked");
    const bool bDone = pumpUntil([pRig] { return !pRig->pHub->busy() && pRig->pRt->trace().snapshot().size() >= 1; }, 20000);
    expect(bDone, "full cycle finished");
    pump(500);
    pDash->refreshNow();
    pump(100);
    std::printf("info verdict=%s | %s | %s\n", qPrintable(pDash->verdictHead()), qPrintable(pDash->verdictDetail()), qPrintable(pDash->verdictReason()));
    expect(pDash->verdictHead() == QStringLiteral("OK"), "verdict OK", pDash->verdictHead());
    expect(pDash->verdictDetail().contains(QStringLiteral("全流程")), "verdict names the action", pDash->verdictDetail());
    const QStringList lstGuide = pDash->guidanceTexts();
    expect(lstGuide.size() == 3 && !lstGuide.join(QLatin1Char('|')).contains(QStringLiteral("—")), "guidance rows filled", lstGuide.join(QLatin1Char('|')));
    const QStringList lstMotion = pDash->motionTexts();
    expect(lstMotion.size() == 3 && lstMotion.at(0).contains(QStringLiteral("mm")), "motion rows filled", lstMotion.join(QLatin1Char('|')));
    expect(pDash->residualPointCount() == 1, "one residual point", QString::number(pDash->residualPointCount()));
    expect(pDash->residualText().contains(QStringLiteral("最近 1 件")), "residual summary", pDash->residualText());
    const QVector<qa::AsmTraceEntry> vecTrace = pRig->pRt->trace().snapshot();
    expect(pDash->recentTexts().size() == 1 && !vecTrace.isEmpty() && pDash->recentRunSeq(0) == vecTrace.last().nRunSeq, "recent trigger row carries its run number",
           pDash->recentTexts().join(QLatin1Char('|')));
    // 20261011 ZJH 再发一次：最近触发两行、最新在前；残差两点
    expect(pumpUntil([pDash] { return pDash->singleTriggerEnabled(); }, 3000), "single trigger enabled again");
    expect(pDash->clickSingleTrigger(), "single trigger clicked again");
    const bool bDone2 = pumpUntil([pRig] { return !pRig->pHub->busy() && pRig->pRt->trace().snapshot().size() >= 2; }, 20000);
    expect(bDone2, "second full cycle finished");
    pump(500);
    pDash->refreshNow();
    pump(100);
    const QVector<qa::AsmTraceEntry> vecTrace2 = pRig->pRt->trace().snapshot();
    expect(vecTrace2.size() == 2 && pDash->recentTexts().size() == 2 && pDash->recentRunSeq(0) == vecTrace2.last().nRunSeq
               && pDash->recentRunSeq(1) == vecTrace2.first().nRunSeq, "two recent rows, newest first", pDash->recentTexts().join(QLatin1Char('|')));
    expect(pDash->residualPointCount() == 2, "two residual points", QString::number(pDash->residualPointCount()));
    // 20261012 ZJH Q7-T5（设计 §8）：EWMA 偏置一行替掉「Q7 提供」占位——缺省没开、散点没有十字；开着学过：一行写 B 与件数、散点画十字
    expect(pDash->ewmaText().contains(QStringLiteral("没开")) && !pDash->biasMarkerShown(), "EWMA off: says so, no marker", pDash->ewmaText());
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("ewmaOn"), true);
    pRig->pRt->vars().update([](qa::AsmVarsData& d) {
        d.ewma.poseBias = quartz::align::Pose{0.0125, -0.0075, 0.0};
        d.ewma.nUpdates = 9;
    });
    pDash->refreshNow();
    pump(100);
    expect(pDash->biasMarkerShown(), "EWMA on and learned: B marker on the scatter");
    expect(!pDash->ewmaText().contains(QStringLiteral("没开")), "EWMA on: the line no longer says off", pDash->ewmaText());
    expect(pDash->ewmaText().contains(QStringLiteral("12.5")) && pDash->ewmaText().contains(QStringLiteral("9 件")), "EWMA line shows B (µm) and the count",
           pDash->ewmaText());
    expect(pDash->ewmaText().contains(QStringLiteral("不扣 B")), "EWMA line explains the cross", pDash->ewmaText());   // 20261012 ZJH Q7 评审 B-T9
    {
        // 20261012 ZJH Q7 评审 B-T3：十字位置 = B 换成残差口径（按工位轴向；不是 B 本身）
        const quartz::align::Pose want = qa::asmEwmaBiasAsResidual(quartz::align::Pose{0.0125, -0.0075, 0.0}, pRig->pRt->def().platform);
        const quartz::align::Pose got = pDash->biasMarkerPose();
        expect(got.dX == want.dX && got.dY == want.dY, "marker pose = bias in residual scale",
               QStringLiteral("(%1, %2) vs (%3, %4)").arg(got.dX).arg(got.dY).arg(want.dX).arg(want.dY));
        expect(!pDash->biasMarkerPinned(), "a 12.5 µm marker stays inside the ±30 µm range");
    }
    const QString strShotDirB = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261012 ZJH 设了就存截图（带 B 十字）
    if (!strShotDirB.isEmpty()) pRig->pWin->grab().save(strShotDirB + QStringLiteral("/2026-10-12-q7-aface-ewma.png"));
    // 20261012 ZJH 还原（后面的步骤照缺省跑）；Q7 评审 B-T4：刷新后十字消失、那一行回到没开（Q3 的截图也就不带十字）
    pRig->pRt->setNodeParam(qa::trunk::kCompensate, QStringLiteral("ewmaOn"), false);
    pRig->pRt->vars().update([](qa::AsmVarsData& d) { d.ewma = qa::AsmEwmaState(); });
    pDash->refreshNow();
    pump(100);
    expect(!pDash->biasMarkerShown() && pDash->ewmaText().contains(QStringLiteral("没开")), "restored: no marker, says off", pDash->ewmaText());
    expect(pRig->pWin->width() <= 1600, "window not widened in production", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261011 ZJH 设了就存截图（文档 / 人工看效果用）
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/2026-10-11-q3-aface-board.png"));
    // 20261011 ZJH 双击较早那一行 → 跳 B 面那一轮（追踪面板默认跟最新那一轮，选中的必须是较早那一轮才算跳对）
    const quint64 nSeq = pDash->recentRunSeq(1);
    expect(nSeq != 0 && nSeq != pDash->recentRunSeq(0), "the older run differs from the newest");
    expect(pDash->activateRecent(1), "double-click the older recent trigger");
    pump(500);
    expect(AppMode::instance().mode() == AppMode::Mode::Setup, "jumped into setup mode");
    expect(pRig->pWin->currentStation() == kAsm, "rail on the assembly station", pRig->pWin->currentStation());
    AsmTracePanel* pTrace = pRig->pWin->asmTracePanel();
    expect(pTrace && pTrace->isVisible() && pTrace->selectedRunSeq() == nSeq, "trace panel selects that run",
           pTrace ? QString::number(pTrace->selectedRunSeq()) : QStringLiteral("no panel"));
    expect(auditCount(QStringLiteral("调机态（看工步追踪）")) == 1, "the jump is audited");
    expect(pRig->pWin->width() <= 1600, "window not widened in setup", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q6-T7 场景 precision：精度体检页接进运行画面（假作业钩子驱动真控制器与真页面，核的是界面这一层）——
// A 面：巡检 / 体检两颗按钮亮；还没设金样时巡检逐个点名「没测成」、设了之后「通过」，结论留在看板上（不跳页）、记审计；
// 体检 → 调机态第四页、选中这个装配工位；编辑器顶栏「精度体检」入口露面；九步清单九行、装配位置上第 5 步灰着写原因；
// 一键测纯视觉项跑完各行出结果；导出报告两份文件（CSV 带 BOM）、记审计；窗口实宽不超过 1600。
// 20261019 ZJH Q14b：画面里的绑定按钮「金标巡检」——没有在跑的产线灰；工位空巡体检第一个工位、巡检中「中止巡检」压过标题、再点中止；
// 指名检测工位也能巡；结论进按钮悬停与底栏（推迟一拍，不被「体检测完」盖掉）；摘掉运行时又灰
int scenarioPrecision() {
    using namespace quartz::vision::precision;   // 20261012 ZJH 体检的类型与状态
    auto* pRig = new AsmUiRig(true);   // 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pump(300);
    AsmDashboard* pDash = pRig->pWin->asmDashboard();
    expect(pDash != nullptr, "dashboard exists");
    if (!pDash) return 1;
    // ---- 假作业钩子：合成图、按位置给像素与平台坐标、残差 0.02 px、标定残差 6 µm ----
    const QString strAssets = quartz::foundation::Paths::root() + QStringLiteral("/recipes/assets");
    HalconCpp::HImage hoScene;
    hoScene.GenImageConst("byte", 200, 200);
    hoScene = hoScene.ScaleImage(0.0, 40.0);
    HalconCpp::HRegion rect;
    rect.GenRectangle1(60.0, 60.0, 140.0, 140.0);
    hoScene = hoScene.PaintRegion(rect, 200.0, "fill");
    const qa::AssemblyDef def = pRig->def;
    PrecisionPageHooks h;
    h.fnStations = [def] {
        QVector<PrecisionStationEntry> vec;
        PrecisionStationEntry e;
        e.strName = kAsm;
        e.eKind = PrecisionStationKind::Assembly;
        for (int i = 0; i < def.vecPositions.size(); ++i) {
            PrecisionTarget t;
            t.strStation = kAsm;
            t.nPosition = i;
            t.strPosStation = def.vecPositions.at(i).strStation;
            t.strLabel = def.vecPositions.at(i).strName;
            e.vecTargets << t;
        }
        vec << e;
        PrecisionStationEntry p;
        p.strName = kPlain;
        PrecisionTarget t;
        t.strStation = kPlain;
        t.strLabel = kPlain;
        p.vecTargets << t;
        vec << p;
        return vec;
    };
    h.fnAssetsDir = [strAssets](const QString& s) { return strAssets + QLatin1Char('/') + s; };
    h.fnReportsDir = [] { return quartz::foundation::Paths::root() + QStringLiteral("/reports/precision"); };
    h.fnOperator = [] { return QStringLiteral("uichild"); };
    h.fnAudit = [](const QString& strWhat, const QString& strBefore, const QString& strAfter) { quartz::foundation::Audit::record(strWhat, strBefore, strAfter); };
    auto pSlow = std::make_shared<std::atomic_bool>(false);   // 20261012 ZJH Q6 评审 B-I3：取帧 / 拍 Mark 变慢（造「体检在跑」）
    h.fnContext = [](const PrecisionTarget& t) {
        PrecisionContext c;
        c.eKind = t.isAssembly() ? PrecisionStationKind::Assembly : PrecisionStationKind::Inspection;
        c.bHasMotion = t.isAssembly();
        c.bHasCalib = t.isAssembly();
        c.bMarkMoves = !t.strLabel.startsWith(QStringLiteral("目标"));   // 20261013 ZJH Q9b 评审 B-M5：目标 Mark 不随平台（同组合根的判据）
        return c;
    };
    h.job.fnGrab = [hoScene, pSlow](const QString&, HalconCpp::HImage* p, QString*) {
        if (pSlow->load()) QThread::msleep(300);
        *p = hoScene;
        return true;
    };
    h.fnResidualKeys = [](const QString&) { return QStringList{QStringLiteral("Mark.rms")}; };
    h.job.fnDiagRun = [](const QString&, const QStringList&, QVariantMap* p, QString*) { p->insert(QStringLiteral("Mark.rms"), 0.02); return true; };
    h.job.fnSnapDiagRun = [](const PrecisionTarget&, const QStringList&, QVariantMap* p, QString*) { p->insert(QStringLiteral("Mark.rms"), 0.02); return true; };
    h.fnGoldenDir = [strAssets](const QString& s) { return strAssets + QLatin1Char('/') + s; };
    auto pShot = std::make_shared<int>(0);
    h.job.fnSnapMark = [pShot, pSlow](const PrecisionTarget&, PrecisionMarkShot* p, QString*) {
        if (pSlow->load()) QThread::msleep(30);
        const int k = (*pShot)++;
        p->dPxX = 320.0 + 0.002 * std::sin(k * 1.7);
        p->dPxY = 240.0 + 0.002 * std::cos(k * 2.3);
        p->bPlat = true;
        p->dPlatX = 1.0;
        p->dPlatY = 2.0;
        return true;
    };
    h.job.fnCalibResidual = [](const PrecisionTarget&, PrecisionCalibResidual* p, QString*) { p->dMaxUm = 6.0; p->strSource = QStringLiteral("fake"); return true; };
    h.job.fnSleep = [](int, const std::atomic_bool&) {};
    // 20261012 ZJH 装配对象上拍照的步也借中枢——借台架的真中枢（看板据此写「精度体检占用」、PLC / 手动动作回忙）
    qa::AsmTriggerHub* pHubReal = pRig->pHub.get();
    h.job.fnBorrow = [pHubReal](const QString&, QString* pErr) { return pHubReal->borrow(QStringLiteral("精度体检"), pErr); };
    h.job.fnGiveBack = [pHubReal](const QString&) { pHubReal->giveBack(QStringLiteral("精度体检")); };
    auto* pCtl = new PrecisionPageController();   // 故意不释放
    pCtl->setHooks(h);
    auto* pPage = new PrecisionCheckPage(pCtl);
    pRig->pWin->setPrecisionPage(pPage);
    expect(pRig->pWin->precisionPage() == pPage, "precision page handed to the run window");
    // ---- A 面：巡检（还没金样 → 逐个没测成）----
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "starts in production");
    expect(pumpUntil([pDash] { return pDash->goldenEnabled(); }, 3000), "golden check enabled when idle");
    expect(pDash->clickGolden(), "golden check clicked");
    expect(pumpUntil([pDash] { return pDash->goldenResultText().contains(QStringLiteral("金标巡检")) && !pDash->goldenResultText().contains(QStringLiteral("中…")); }, 10000),
           "patrol concluded on the board", pDash->goldenResultText());
    expect(pDash->goldenResultText().contains(QStringLiteral("没测成")) && pDash->goldenResultText().contains(QStringLiteral("目标1")),
           "no golden yet: each position named", pDash->goldenResultText());
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "patrol stays on the A face");
    // ---- 设金样（四个位置）再巡检 → 通过 ----
    pCtl->refreshStations();
    expect(pCtl->selectStation(kAsm), "controller selects the assembly station");
    for (int i = 0; i < def.vecPositions.size(); ++i) {
        expect(pCtl->selectTarget(i), "select position");
        QString strErr;
        expect(pCtl->setGolden(quartz::vision::precision::GoldenRoi(), &strErr), "set golden started", strErr);
        expect(pumpUntil([pCtl] { return !pCtl->busy(); }, 10000), "set golden finished");
        expect(pCtl->hasGolden(), "golden saved for the position");
    }
    expect(pumpUntil([pDash] { return pDash->goldenEnabled(); }, 3000), "golden check enabled again");
    expect(pDash->clickGolden(), "golden check clicked again");
    expect(pumpUntil([pDash] { return pDash->goldenResultText().contains(QStringLiteral("通过")); }, 10000), "patrol passes with goldens set", pDash->goldenResultText());
    expect(auditCount(QStringLiteral("精度体检/金标巡检")) == 2, "both patrols audited");
    expect(auditCount(QStringLiteral("精度体检/设为金样")) == def.vecPositions.size(), "each golden audited");
    expect(pRig->pWin->width() <= 1600, "window not widened in production", QString::number(pRig->pWin->width()));
    // ---- 精度体检 → 调机态第四页、选中装配工位 ----
    expect(pDash->clickDiag(), "precision check clicked");
    expect(pumpUntil([pRig] { return pRig->pWin->setupPage() == 3; }, 3000), "jumped to setup page 4", QString::number(pRig->pWin->setupPage()));
    expect(AppMode::instance().mode() == AppMode::Mode::Setup, "in setup mode");
    pump(300);
    expect(pPage->isVisible(), "precision page on screen");
    expect(pPage->stationCombo()->currentData().toString() == kAsm, "assembly station selected on the page", pPage->stationCombo()->currentText());
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("precisionEntry"));
    auto* pEntryBar = pRig->pWin->findChild<EditorToolBar*>();   // 20261103 ZJH S1b：编辑器顶栏（看此刻是不是检测模式）
    RunReadyPage* pRunPage = pRig->pWin->runStepPage();          // 20261103 ZJH S1b：「运行」步骤页（检测工位调机态的入口在这里）
    // 20261012 ZJH 第四页上编辑器顶栏整条藏着（子页占满整块），核的是入口自己的显隐状态；点击路径在最后回工作台再走
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1「精度体检：挪进运行步骤页」）：两处入口按同一规则露——「运行」步骤页那颗露着；
    // 顶栏那颗检测模式下藏、装配排法露
    expect(pEntry != nullptr && pEntryBar && pRunPage && !pRunPage->precisionButton()->isHidden()
               && pEntry->isHidden() == pEntryBar->inspectionMode(),
           "the precision entry is available on the run step page (and on the editor bar outside inspection mode)");
    // ---- 九步清单：九行；装配位置上第 5 步灰着、提示写原因 ----
    QTreeWidget* pTree = pPage->stepTree();
    expect(pTree->topLevelItemCount() == 9, "nine steps listed", QString::number(pTree->topLevelItemCount()));
    QTreeWidgetItem* pStep5 = pTree->topLevelItemCount() == 9 ? pTree->topLevelItem(4) : nullptr;
    expect(pStep5 && !pStep5->data(0, Qt::UserRole + 1).toBool() && pStep5->toolTip(0).contains(QStringLiteral("九点标定")),
           "step 5 greyed on an assembly position with the reason", pStep5 ? pStep5->toolTip(0) : QString());
    // ---- 一键测纯视觉项 ----
    expect(pPage->pureVisionButton()->isEnabled(), "pure-vision button enabled");
    auto pBusyStarts = std::make_shared<int>(0);   // 20261012 ZJH Q6 评审 B-T5：开跑的次数（busyChanged(true) 在点按钮那一下同步发出）
    QObject::connect(pCtl, &PrecisionPageController::busyChanged, pCtl, [pBusyStarts](bool b) { if (b) ++*pBusyStarts; });
    pPage->pureVisionButton()->click();
    expect(*pBusyStarts == 1, "pure-vision started", QString::number(*pBusyStarts));
    expect(pumpUntil([pCtl] { return !pCtl->busy(); }, 20000), "pure-vision finished");
    pump(300);
    const PrecisionResult* pR1 = pCtl->resultOf(PrecisionStep::Ods);
    const PrecisionResult* pR2 = pCtl->resultOf(PrecisionStep::StaticRepeat);
    const PrecisionResult* pR3 = pCtl->resultOf(PrecisionStep::FeatureFit);
    expect(pR1 && pR1->eStatus == PrecisionStatus::Pass, "step 1 passes against the golden", pR1 ? pR1->strDetail : QString());
    expect(pR2 && pR2->eStatus == PrecisionStatus::Pass, "step 2 passes", pR2 ? pR2->strDetail : QString());
    expect(pR3 && pR3->eStatus == PrecisionStatus::Pass, "step 3 passes", pR3 ? pR3->strDetail : QString());
    expect(pTree->topLevelItem(1)->text(2) == precisionStatusText(PrecisionStatus::Pass), "tree row 2 shows pass", pTree->topLevelItem(1)->text(2));
    expect(pCtl->resultOf(PrecisionStep::Intrinsics) == nullptr, "step 5 not run on an assembly position (not applicable)");
    expect(!pPage->sideText().isEmpty(), "side panel filled");
    // ---- 导出报告 ----
    const QString strReports = quartz::foundation::Paths::root() + QStringLiteral("/reports/precision");
    expect(pPage->exportTo(strReports), "report exported", pPage->statusShown());
    const QStringList lstFiles = pPage->lastExportFiles();
    expect(lstFiles.size() == 2, "two report files", lstFiles.join(QLatin1Char('|')));
    if (lstFiles.size() == 2) {
        QFile fMd(lstFiles.at(0));
        expect(fMd.open(QIODevice::ReadOnly), "markdown readable");
        const QString strMd = QString::fromUtf8(fMd.readAll());
        expect(strMd.contains(QStringLiteral("精度体检报告")) && strMd.contains(kAsm), "markdown names the station", strMd.left(200));
        QFile fCsv(lstFiles.at(1));
        expect(fCsv.open(QIODevice::ReadOnly), "csv readable");
        expect(fCsv.read(3) == QByteArray("\xEF\xBB\xBF", 3), "csv starts with a BOM");
    }
    expect(auditCount(QStringLiteral("精度体检/导出报告")) == 1, "export audited");
    expect(pRig->pWin->width() <= 1600, "window not widened on the precision page", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 设了就存截图（文档 / 人工看效果用）
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/2026-10-12-q6-precision-page.png"));
    // ---- 回工作台，点编辑器顶栏的「精度体检」→ 第四页 ----
    pRig->pWin->setSetupPage(0);
    pump(200);
    expect(pRig->pWin->setupPage() == 0, "back to the workbench");
    // 20261103 ZJH S1b：左栏此刻是检测工位——入口在「运行」步骤页：点步骤条「运行」、再点页上的「精度体检」；顶栏那颗藏着
    expect(pRig->pWin->stepBar() && pRig->pWin->stepBar()->isVisible() && pRig->pWin->stepBar()->clickStep(InspectStep::Run), "open the run step page on the workbench");
    pump(200);
    expect(pRunPage && pRunPage->isVisible() && pRunPage->precisionButton()->isVisible(), "the run step page entry is on screen on the workbench");
    expect(pEntry != nullptr && !pEntry->isVisible(), "the editor bar entry is hidden on an inspection station");
    if (pRunPage) pRunPage->precisionButton()->click();
    expect(pumpUntil([pRig] { return pRig->pWin->setupPage() == 3; }, 3000), "the run step page entry opens setup page 4", QString::number(pRig->pWin->setupPage()));
    // 20261103 ZJH S1b：装配工位的排法照旧——顶栏那颗露着、照样去第四页
    pRig->pWin->setSetupPage(0);
    pump(200);
    pRig->selectStation(kAsm);
    expect(pEntry != nullptr && pEntry->isVisible(), "the editor bar entry is on screen on an assembly station");
    if (pEntry) pEntry->click();
    expect(pumpUntil([pRig] { return pRig->pWin->setupPage() == 3; }, 3000), "the editor entry opens setup page 4", QString::number(pRig->pWin->setupPage()));
    expect(pRig->pWin->width() <= 1600, "window not widened after the entry", QString::number(pRig->pWin->width()));
    // ==== 20261012 ZJH Q6 评审修正第 2 批 b 段 ====
    // ---- B-M7：第 9 步没填跳变「录入」灰着；填了亮；右栏因换步重建，敲了一半的不丢；录入带测量人 ----
    pCtl->selectTarget(0);
    pPage->selectStep(PrecisionStep::Placement);
    pump(300);
    {
        auto* pEnter = pPage->findChild<QPushButton*>(QStringLiteral("manualEnter"));
        auto* pJump = pPage->findChild<QDoubleSpinBox*>(QStringLiteral("manualJump"));
        auto* pNoteEd = pPage->findChild<QLineEdit*>(QStringLiteral("manualNote"));
        expect(pEnter && pJump && pNoteEd, "manual entry widgets present");
        if (pEnter && pJump && pNoteEd) {
            expect(!pEnter->isEnabled(), "enter disabled before the jump is typed");
            pJump->setValue(3.5);
            pNoteEd->setText(QStringLiteral("dial gauge"));
            expect(pEnter->isEnabled(), "enter enabled after the jump is typed");
            pPage->selectStep(PrecisionStep::Ods);   // 换步：右栏重建
            pump(300);
            pPage->selectStep(PrecisionStep::Placement);
            pump(300);
            pEnter = pPage->findChild<QPushButton*>(QStringLiteral("manualEnter"));
            pJump = pPage->findChild<QDoubleSpinBox*>(QStringLiteral("manualJump"));
            pNoteEd = pPage->findChild<QLineEdit*>(QStringLiteral("manualNote"));
            const bool bKept = pEnter && pJump && pNoteEd && std::fabs(pJump->value() - 3.5) < 1e-9 && pNoteEd->text() == QStringLiteral("dial gauge")
                               && pEnter->isEnabled();
            expect(bKept, "the half-typed entry survives a rebuild");
            if (pEnter) pEnter->click();
            pump(300);
            const PrecisionResult* pR9 = pCtl->resultOf(PrecisionStep::Placement);
            expect(pR9 && pR9->eStatus == PrecisionStatus::Pass && pR9->strOperator == QStringLiteral("uichild"), "manual entry recorded with the operator",
                   pR9 ? pR9->strDetail : QString());
        }
    }
    // ---- B-M8 / B-I5：改阈值不重建右栏（焦点不被换掉）、存了、记一条审计；值没变再触发一次不再记 ----
    pPage->selectStep(PrecisionStep::StaticRepeat);
    pump(300);
    {
        auto* pThr = pPage->findChild<QDoubleSpinBox*>(QStringLiteral("thresholdBox"));
        expect(pThr != nullptr, "threshold box present");
        if (pThr) {
            const int nAudit0 = auditCount(QStringLiteral("精度体检/改阈值"));
            pThr->setValue(0.08);
            emit pThr->editingFinished();
            pump(300);
            expect(std::fabs(pCtl->thresholds().dRepeat3SigmaPx - 0.08) < 1e-9, "threshold saved", QString::number(pCtl->thresholds().dRepeat3SigmaPx));
            expect(pPage->findChild<QDoubleSpinBox*>(QStringLiteral("thresholdBox")) == pThr, "side panel not rebuilt by a threshold edit");
            expect(auditCount(QStringLiteral("精度体检/改阈值")) == nAudit0 + 1, "threshold change audited once");
            emit pThr->editingFinished();   // 没变
            pump(300);
            expect(auditCount(QStringLiteral("精度体检/改阈值")) == nAudit0 + 1, "an unchanged edit is not audited");
        }
    }
    // ---- B-M6：两位小数的阈值框下限不是 0（先定小数位再定范围）----
    pPage->selectStep(PrecisionStep::MotionSettle);
    pump(300);
    {
        auto* pThr2 = pPage->findChild<QDoubleSpinBox*>(QStringLiteral("thresholdBox"));
        expect(pThr2 && pThr2->decimals() == 2 && pThr2->minimum() > 0.0, "a two-decimal threshold box cannot reach 0",
               pThr2 ? QString::number(pThr2->minimum()) : QString());
    }
    // ---- 20261012 ZJH Q9b-T5：装配位置上第 6 步有两个参数（走位步长 0 = 自动、每点张数），改了就存 ----
    // 20261013 ZJH Q9b 评审 B-M5：只有真走位的对象位置给；0 显示成「自动」
    pCtl->selectTarget(1);   // 20261013 ZJH 对象1
    pPage->selectStep(PrecisionStep::HandEye);
    pump(300);
    {
        auto* pStepAuto = pPage->findChild<QDoubleSpinBox*>(QStringLiteral("handEyeStep"));
        expect(pStepAuto && pStepAuto->specialValueText() == QStringLiteral("自动"), "walk step 0 shows as auto");
        bool bMaxLabel = false;   // 20261013 ZJH 阈值标签写「最大偏差」
        for (const QLabel* pL : pPage->findChildren<QLabel*>()) bMaxLabel = bMaxLabel || pL->text() == QStringLiteral("阈值：最大偏差（µm）");
        expect(bMaxLabel, "walking: the threshold reads as the largest deviation");
    }
    {
        auto* pStepBox = pPage->findChild<QDoubleSpinBox*>(QStringLiteral("handEyeStep"));
        auto* pShotsBox = pPage->findChild<QSpinBox*>(QStringLiteral("handEyeShots"));
        expect(pStepBox != nullptr && pShotsBox != nullptr, "step 6 has the walk step and shots boxes on an assembly position");
        if (pStepBox && pShotsBox) {
            expect(pStepBox->value() == 0.0, "walk step defaults to auto (0)", QString::number(pStepBox->value()));
            pStepBox->setValue(1.5);
            emit pStepBox->editingFinished();
            pShotsBox->setValue(5);
            emit pShotsBox->editingFinished();
            pump(300);
            expect(std::fabs(pCtl->params().dHandEyeStepMm - 1.5) < 1e-9 && pCtl->params().nHandEyeShots == 5, "step 6 params saved",
                   QStringLiteral("%1 / %2").arg(pCtl->params().dHandEyeStepMm).arg(pCtl->params().nHandEyeShots));
        }
    }
    // 20261013 ZJH Q9b 评审 B-M5：目标位置（Mark 不随平台）、检测工位读残差——不给这两个参数，阈值照旧叫「残差」
    pCtl->selectTarget(0);   // 20261013 ZJH 目标1
    pPage->selectStep(PrecisionStep::HandEye);
    pump(300);
    {
        expect(pPage->findChild<QDoubleSpinBox*>(QStringLiteral("handEyeStep")) == nullptr, "target position: no walk step box");
        bool bResLabel = false;
        for (const QLabel* pL : pPage->findChildren<QLabel*>()) bResLabel = bResLabel || pL->text() == QStringLiteral("阈值：残差（µm）");
        expect(bResLabel, "reading the residual: the threshold reads as residual");
    }
    expect(pCtl->selectStation(kPlain), "inspection station selected");
    pPage->selectStep(PrecisionStep::HandEye);
    pump(300);
    expect(pPage->findChild<QDoubleSpinBox*>(QStringLiteral("handEyeStep")) == nullptr, "inspection station: no walk step box");
    expect(pCtl->selectStation(kAsm), "back to the assembly station");
    pCtl->selectTarget(0);
    pump(300);
    // ---- B-I3：页面发起的体检在跑时离开调机态——停下、底栏说原因 ----
    pSlow->store(true);
    {
        PrecisionParams pp = pCtl->params();
        pp.nRepeat = 300;
        QString strErr;
        pCtl->setParams(pp, &strErr);
        expect(pCtl->runStep(PrecisionStep::StaticRepeat, &strErr), "long page run started", strErr);
        expect(pumpUntil([pCtl] { return pCtl->runningFromPage(); }, 1000), "running from the page");
        AppMode::instance().setMode(AppMode::Mode::Run);   // 离开调机态（同点顶栏「生产」）
        expect(pumpUntil([pCtl] { return !pCtl->busy(); }, 5000), "page run stopped on leaving setup");
        const PrecisionResult* pRab = pCtl->resultOf(PrecisionStep::StaticRepeat);
        expect(pRab && pRab->eStatus == PrecisionStatus::Error && pRab->strDetail.contains(QStringLiteral("中止")), "the run is recorded as aborted",
               pRab ? pRab->strDetail : QString());
        expect(!pRig->pHub->busy(), "hub returned after the abort");
    }
    // ---- B-I3：A 面巡检时看板写「精度体检占用」、按钮变「中止巡检」，点它中止 ----
    expect(pumpUntil([pDash] { return pDash->goldenEnabled(); }, 3000), "golden check enabled in production");
    expect(pDash->clickGolden(), "slow patrol started");
    expect(pumpUntil([pDash] { return pDash->goldenButtonText() == QStringLiteral("中止巡检"); }, 2000), "button turns into abort", pDash->goldenButtonText());
    expect(pumpUntil([pDash] { pDash->refreshNow(); return pDash->stateText().contains(QStringLiteral("精度体检占用")); }, 3000), "board names the borrower",
           pDash->stateText());
    expect(pDash->clickGolden(), "abort clicked");
    expect(pumpUntil([pDash] { return pDash->goldenResultText().contains(QStringLiteral("已中止")); }, 5000), "patrol aborted from the board", pDash->goldenResultText());
    expect(pDash->goldenButtonText() == QStringLiteral("金标巡检"), "button back to golden check", pDash->goldenButtonText());
    expect(pumpUntil([pRig] { return !pRig->pHub->busy(); }, 3000), "hub returned after the patrol abort");
    pSlow->store(false);
    // ---- B-M9：巡检结论跟着工位走——别的工位交回的不盖这个；换过去看那个的、换回来这个还在 ----
    {
        const QString strNow = pDash->goldenResultText();
        pDash->showGoldenResult(QStringLiteral("装配X"), QStringLiteral("装配X 的结论"), true);
        expect(pDash->goldenResultText() == strNow, "another station's verdict does not overwrite this one", pDash->goldenResultText());
        pDash->setStation(QStringLiteral("装配X"), def);
        expect(pDash->goldenResultText() == QStringLiteral("装配X 的结论"), "switching shows that station's verdict", pDash->goldenResultText());
        pDash->setStation(kAsm, def);
        expect(pDash->goldenResultText() == strNow, "back on the station, its verdict is back", pDash->goldenResultText());
    }
    // ---- Q14b（设计 R6）：绑定按钮「金标巡检」——工位空巡体检工位表里的第一个；巡检中变「中止巡检」（压过用户标题）、再点中止；
    //      指名纯检测工位也能巡；结论进底栏与按钮悬停（「上一次」）。两颗按钮共用一个体检控制器：一颗在巡，两颗都是「中止巡检」 ----
    {
        const UiDoc docOld = pRig->pWin->uiDoc();   // 20261019 ZJH 做完换回来（后面几段还用装配看板）
        const int nAuditBefore = auditCount(QStringLiteral("精度体检/金标巡检"));   // 20261019 ZJH 之前看板巡过几次
        UiDoc doc;
        UiView v;
        v.strId = QStringLiteral("patrol");
        v.strName = QStringLiteral("巡检");
        QVariantMap mapA = uiDefaultProps(QStringLiteral("button"));   // 20261019 ZJH 工位空、有标题
        mapA.insert(QStringLiteral("action"), QStringLiteral("goldenPatrol"));
        mapA.insert(QStringLiteral("label"), QStringLiteral("巡检"));
        QVariantMap mapB = uiDefaultProps(QStringLiteral("button"));   // 20261019 ZJH 指名纯检测工位、没标题
        mapB.insert(QStringLiteral("action"), QStringLiteral("goldenPatrol"));
        mapB.insert(QStringLiteral("station"), kPlain);
        QVariantMap mapC = uiDefaultProps(QStringLiteral("button"));   // 20261019 ZJH 指名一个不存在的工位（评审 A-S1 的接线 / 变异表 M9）
        mapC.insert(QStringLiteral("action"), QStringLiteral("goldenPatrol"));
        mapC.insert(QStringLiteral("station"), QStringLiteral("不存在"));
        v.vecWidgets << UiWidget{QStringLiteral("button#1"), QStringLiteral("button"), QRect(0, 0, 300, 100), mapA}
                      << UiWidget{QStringLiteral("button#2"), QStringLiteral("button"), QRect(400, 0, 300, 100), mapB}
                      << UiWidget{QStringLiteral("button#3"), QStringLiteral("button"), QRect(800, 0, 300, 100), mapC};
        doc.vecViews = {v};
        doc.arrRunViews = {QStringLiteral("patrol"), QStringLiteral("patrol"), QStringLiteral("patrol")};
        pRig->pWin->setUiDoc(doc);
        pump(300);
        // 20261019 ZJH 台架没有产线运行时：绑定按钮按「线在跑」判（同顶栏），先灰；挂一个在跑的假产线（起停只改「在跑」），做完摘掉
        ButtonPanel* pFirst = nullptr;   // 20261019 ZJH 工位空的那颗巡检按钮（看没运行时时灰不灰；指名不存在的那颗先说找不到）
        for (ButtonPanel* p : pRig->pWin->findChildren<ButtonPanel*>()) if (p->actionKey() == QLatin1String("goldenPatrol") && p->station().isEmpty()) pFirst = p;
        expect(pFirst && !pFirst->buttonEnabled() && pFirst->tip().contains(QStringLiteral("产线在跑时")), "without a running line the bound patrol is grey",
               pFirst ? pFirst->tip() : QString());
        auto pStarted = std::make_shared<bool>(false);   // 20261019 ZJH 假产线：装配器在不在跑
        qv::LineSteps steps;
        steps.fnAssemble = [pStarted](QString*) { *pStarted = false; return true; };
        steps.fnStart = [pStarted](QString*) { *pStarted = true; return true; };
        steps.fnStop = [pStarted] { *pStarted = false; };
        steps.fnRelease = [pStarted] { *pStarted = false; };
        steps.fnStarted = [pStarted] { return *pStarted; };
        steps.fnHasStations = [] { return true; };
        steps.fnBusyAction = [] { return QString(); };
        steps.fnQuiesce = [] {};
        auto* pRt = new qv::LineRuntime;   // 20261019 ZJH 产线运行时（不释放）
        pRt->setSteps(steps);
        expect(pRt->boot(true, nullptr) && pRt->running(), "a running line for the bound patrol");
        pRig->pWin->setLineRuntime(pRt);
        pump(150);
        ButtonPanel* pA = nullptr;   // 20261019 ZJH 工位空的那颗
        ButtonPanel* pB = nullptr;   // 20261019 ZJH 指名检测工位的那颗
        ButtonPanel* pC = nullptr;   // 20261019 ZJH 指名不存在的工位的那颗
        for (ButtonPanel* p : pRig->pWin->findChildren<ButtonPanel*>()) {
            if (p->actionKey() != QLatin1String("goldenPatrol")) continue;
            if (p->station().isEmpty()) pA = p;
            else if (p->station() == kPlain) pB = p;
            else pC = p;
        }
        expect(pA && pB && pC, "three bound patrol buttons built");
        // 20261019 ZJH 评审 A-S1 的接线：指名的工位在生产中巡不了（这里是找不到）→ 灰、悬停写体检控制器给的原因
        expect(pC && !pC->buttonEnabled() && pC->tip().contains(QStringLiteral("没有工位")), "a patrol button naming a missing station is grey and says why",
               pC ? pC->tip() : QString());
        auto* pFooter = pRig->pWin->findChild<StatusFooter*>();
        if (pA && pB && pFooter) {
            expect(pumpUntil([pA] { return pA->buttonEnabled(); }, 3000), "the patrol button is enabled while the line runs", pA->tip());
            expect(pA->text() == QStringLiteral("巡检") && pB->text() == QStringLiteral("金标巡检"), "idle: the user label / the action title",
                   pA->text() + QLatin1Char('|') + pB->text());
            pSlow->store(true);   // 20261019 ZJH 取帧变慢：巡检要跑一阵
            pA->findChild<QPushButton*>()->click();
            expect(pumpUntil([pA] { return pA->text() == QStringLiteral("中止巡检"); }, 2000), "patrolling: the button says abort over the user label", pA->text());
            expect(pCtl->patrolRunning(), "the empty station patrols the first precision station");
            expect(pB->text() == QStringLiteral("中止巡检") && pB->buttonEnabled(), "the other patrol button offers abort too (one patrol at a time)", pB->text());
            pA->findChild<QPushButton*>()->click();   // 20261019 ZJH 再点 = 中止
            // 20261019 ZJH Q14b 变异 R16：当场核走的是中止那条路（底栏「正在中止」）——巡检几秒内也会自己做完，只等它停照不出
            expect(pumpUntil([pFooter] { return pFooter->hintText().contains(QStringLiteral("正在中止")); }, 300), "clicking again asks to abort", pFooter->hintText());
            expect(pumpUntil([pCtl] { return !pCtl->patrolRunning(); }, 5000), "clicking again aborts the patrol");
            expect(pumpUntil([pA] { return pA->text() == QStringLiteral("巡检"); }, 3000), "aborted: the button is back to its label", pA->text());
            // 20261019 ZJH Q14b 变异 R20：按钮换回字的那一刻悬停里就有「上一次」——体检控制器先发「闲了」（按钮换字）再交结论，
            // 只有结论回调里那次刷新救得了（不等 1 秒心跳）
            expect(pA->tip().contains(QStringLiteral("上一次")) && pA->tip().contains(kAsm), "the aborted patrol's verdict is in the tooltip at once with the station", pA->tip());
            pSlow->store(false);
            expect(pumpUntil([pRig] { return !pRig->pHub->busy(); }, 3000), "hub returned after the bound abort");
            expect(pumpUntil([pB] { return pB->buttonEnabled() && pB->text() == QStringLiteral("金标巡检"); }, 3000), "the named button is ready again", pB->text());
            pB->findChild<QPushButton*>()->click();
            expect(pumpUntil([pB] { return pB->tip().contains(QStringLiteral("上一次")) && pB->tip().contains(kPlain); }, 10000),
                   "the inspection station patrols too; its verdict goes into the tooltip", pB->tip());
            // 20261021 ZJH Q15g 闸门撞到的偶发（孤立连跑 10 遍 2 遍红）：底栏那句是推迟一拍写的（先让「体检测完」过去再盖上），悬停一出「上一次」就读底栏可能早了这一拍——等它换过来
            expect(pumpUntil([&] { return pFooter->hintText().contains(QStringLiteral("金标巡检")) && pFooter->hintText().contains(kPlain); }, 2000),
                   "the footer reports the patrol", pFooter->hintText());
            expect(auditCount(QStringLiteral("精度体检/金标巡检")) > nAuditBefore, "bound patrols are audited like the board's", QString::number(auditCount(QStringLiteral("精度体检/金标巡检"))));
            // ---- 评审 B-T3：体检忙闲一变按钮当场刷——页面那边开跑（生产态里直接调），50 ms 内巡检按钮就灰、写「在跑别的」
            //      （只有体检控制器 busyChanged 那条连接救得了：产线运行时的 1 秒心跳赶不上）----
            pSlow->store(true);   // 20261019 ZJH 取帧变慢：页面那一跑要跑一阵
            QString strErrPv;     // 20261019 ZJH 开不了跑的原因
            expect(pCtl->runPureVision(&strErrPv), "a page run starts in production", strErrPv);
            pump(50);
            expect(!pA->buttonEnabled() && pA->tip().contains(QStringLiteral("跑别的")), "a page run greys the bound patrol at once", pA->tip());
            pCtl->abortPageRuns(QStringLiteral("test"));   // 20261019 ZJH 停掉页面那一跑
            expect(pumpUntil([pCtl] { return !pCtl->busy(); }, 5000), "the page run stopped");
            expect(pumpUntil([pRig] { return !pRig->pHub->busy(); }, 3000), "hub returned after the page run");
            expect(pumpUntil([pA] { return pA->buttonEnabled(); }, 3000), "the bound patrol is enabled again", pA->tip());
            // ---- 评审 A-M5：体检在检测工位上跑（不借中枢）时看板那颗还亮——点了不交给控制器、看板撤回「巡检中」、结论不按 NG 记 ----
            expect(pCtl->selectStation(kPlain), "the page selects the inspection station");
            QString strErrStep;   // 20261019 ZJH 开不了跑的原因
            // 20261019 ZJH 在检测工位上设金样：取帧慢 300 ms（pSlow）、不借中枢——这段时间体检忙着、看板那颗还亮
            expect(pCtl->setGolden(quartz::vision::precision::GoldenRoi(), &strErrStep), "a slow golden capture on the inspection station", strErrStep);
            expect(pCtl->busy(), "the precision check is busy (no hub borrowed)");
            pDash->refreshNow();
            const QString strDashBefore = pDash->goldenResultText();   // 20261019 ZJH 看板上原来的结论
            expect(pDash->clickGolden(), "the board button is still clickable while the inspection step runs");
            pump(200);
            expect(pFooter->hintText().contains(QStringLiteral("跑别的")), "the board's refused patrol is told in the footer", pFooter->hintText());
            expect(pDash->goldenResultText() == strDashBefore, "the board keeps its verdict (no NG for a refused patrol)", pDash->goldenResultText());
            expect(pDash->goldenButtonText() == QStringLiteral("金标巡检"), "the board button is back to golden check (not stuck at abort)", pDash->goldenButtonText());
            expect(pumpUntil([pCtl] { return !pCtl->busy(); }, 5000), "the golden capture finished");   // 20261019 ZJH 等它做完
            expect(pCtl->selectStation(kAsm), "the page back on the assembly station");
            pSlow->store(false);
        }
        pRig->pWin->setLineRuntime(nullptr);   // 20261019 ZJH 摘掉假产线（后面几段照旧没有产线运行时）
        // 20261019 ZJH Q14b 变异 R22：线停了之后才执行的巡检请求（按钮灰之前点的，排在事件循环里）——不巡、底栏说为什么
        if (pA && pFooter) {
            emit pA->actionRequested(QStringLiteral("goldenPatrol"), QString());
            pump(150);
            expect(!pCtl->patrolRunning() && pFooter->hintText() == QStringLiteral("产线在跑时才能金标巡检"), "a queued patrol request after the line stopped is refused",
                   pFooter->hintText());
        }
        pump(100);
        expect(!pA || (!pA->buttonEnabled() && pA->tip().contains(QStringLiteral("产线在跑时"))), "removing the runtime greys the bound patrol again",
               pA ? pA->tip() : QString());
        pRig->pWin->setUiDoc(docOld);   // 20261019 ZJH 换回装配看板那份
        pump(300);
    }
    // ---- 权限：操作员——入口藏；点看板「精度体检」提权被拒就不进调机 ----
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(300);
    expect(pEntry != nullptr && pEntry->isHidden(), "entry hidden for the operator");
    PermGuard::instance().setElevateFn([](Capability) { return false; });   // 登录框里取消
    expect(pDash->clickDiag(), "operator clicks precision check");
    pump(500);
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "operator stays in production");
    PermGuard::instance().setElevateFn({});
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pump(300);
    // ---- Q1：编辑器顶栏最坏宽度——进行中向导的长名字 + 体检入口，窗口不超过 1600 ----
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    pRig->pWin->setSetupPage(0);
    pump(200);
    if (auto* pBar = pRig->pWin->findChild<EditorToolBar*>()) {
        pBar->setNewAssemblyEntry(true, QString(40, QChar(0x88C5)));   // 40 个字的向导名
        pBar->setPrecisionEntry(true);
        pump(300);
        expect(pRig->pWin->width() <= 1600, "toolbar worst case does not widen the window", QString::number(pRig->pWin->width()));
    } else {
        expect(false, "editor toolbar present");
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261026 ZJH P2-e1（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-5）场景 lineverdict：单机整线条——参与工位少于两个藏着（交来的结论也不写）；
// 两个及以上露「等第一件」；交一件写那一句（NG 红、OK 绿）；同一段累计倒退的丢；长句不撑宽窗口；换一段回到「等第一件」、上一段的结论丢；
// 主从横栏露着时不露（在整线条之后才露的也藏：主机有自己的整线判定）
int scenarioLineVerdict() {
    auto* pReg = new qv::ToolRegistry();   // 20261026 ZJH 故意不释放（_Exit 退出）
    auto* pHost = new qv::PluginHost();
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("line-verdict")));
    pSol->stations.push_back(qv::Solution::makeInspectionStation(QStringLiteral("A"), {QStringLiteral("CamA")}));
    pSol->stations.push_back(qv::Solution::makeInspectionStation(QStringLiteral("B"), {QStringLiteral("CamB")}));
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());
    pWin->resize(1400, 900);
    pWin->show();
    pump(400);
    const int nW0 = pWin->width();   // 20261026 ZJH 起初的宽
    expect(!pWin->lineVerdictBarShown(), "the line bar is hidden before any participants");
    // 20261026 ZJH ① 一个参与工位：藏着，交来的结论也不写
    pWin->setLineVerdictStations({QStringLiteral("A")});
    qv::LineVerdict v;   // 20261026 ZJH 一件
    v.bOk = true;
    v.nPartNo = 3;
    pWin->setLineVerdict(v, 1, 1);
    pump(50);
    expect(!pWin->lineVerdictBarShown(), "one participant: hidden even after a verdict");
    // 20261026 ZJH ② 两个：露「等第一件」
    pWin->setLineVerdictStations({QStringLiteral("A"), QStringLiteral("B")});
    pump(50);
    expect(pWin->lineVerdictBarShown() && pWin->lineVerdictCaption().contains(QStringLiteral("等第一件")) && pWin->lineVerdictCaption().contains(QStringLiteral("A、B")),
           "two participants: the bar waits for the first part", pWin->lineVerdictCaption());
    // 20261026 ZJH ③ 交一件 NG：写那一句、红字
    v.bOk = false;
    v.lstNotOk = {QStringLiteral("A")};
    v.lstMissing = {QStringLiteral("B")};
    pWin->setLineVerdict(v, 0, 1);
    pump(50);
    expect(pWin->lineVerdictCaption() == quartz::ui::lineVerdictBarText(v, 0, 1), "a verdict writes the bar sentence", pWin->lineVerdictCaption());
    auto* pChip = pWin->findChild<QWidget*>(QStringLiteral("lineVerdictBar"));   // 20261026 ZJH 那一条（配色看它的样式表）
    const ThemeTokens& t = Theme::instance().tokens();
    expect(pChip && pChip->styleSheet().contains(t.colorNgText.name()), "an NG part is drawn in the NG colour", pChip ? pChip->styleSheet() : QString());
    // 20261026 ZJH ④ 同一段累计倒退的（两条线程排队先后反了）丢掉；OK 的换绿字
    qv::LineVerdict vOk;   // 20261026 ZJH 一件 OK
    vOk.bOk = true;
    vOk.nPartNo = 4;
    pWin->setLineVerdict(vOk, 1, 3);
    pWin->setLineVerdict(v, 0, 2);   // 20261026 ZJH 先判的那件后到
    pump(50);
    expect(pWin->lineVerdictCaption() == quartz::ui::lineVerdictBarText(vOk, 1, 3), "an older verdict arriving late does not move the totals back", pWin->lineVerdictCaption());
    expect(pChip && pChip->styleSheet().contains(t.colorOkText.name()), "an OK part is drawn in the OK colour", pChip ? pChip->styleSheet() : QString());
    // 20261028 ZJH P3-e 评审（审核 V18）：切主题后判定条的字色跟着换——原来只在结论翻转时重设，连续同为 OK 会停在旧主题的绿
    {
        static QTemporaryDir* s_pThemeDir = new QTemporaryDir();   // 20261028 ZJH Theme::apply 会写「ui/theme」设置：先换到临时 ini，绝不写用户注册表（子进程收尾一把杀）
        QSettings::setDefaultFormat(QSettings::IniFormat);                                         // 20261028 ZJH 设置走 ini
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, s_pThemeDir->path());       // 20261028 ZJH ini 放临时目录
        Theme::setSettingsScope(QStringLiteral("QuartzTest"), QStringLiteral("P3ThemeAsm"));       // 20261028 ZJH 临时作用域
        const QColor colorOkDark = t.colorOkText;   // 20261028 ZJH 切之前的 OK 字色（引用 t 切主题后会变，先拷）
        Theme::instance().apply(ThemeKind::Light);   // 20261028 ZJH 切浅色
        pump(50);
        const QColor colorOkLight = Theme::instance().tokens().colorOkText;   // 20261028 ZJH 浅色的 OK 字色
        expect(colorOkLight != colorOkDark && pChip && pChip->styleSheet().contains(colorOkLight.name()),
               "after a theme switch the OK verdict colour follows the new theme", pChip ? pChip->styleSheet() : QString());
        Theme::instance().apply(ThemeKind::Dark);   // 20261028 ZJH 还原
        pump(50);
    }
    // 20261026 ZJH ⑤ 长句不撑宽窗口
    qv::LineVerdict vLong;   // 20261026 ZJH 缺四十个长名字的工位
    for (int i = 0; i < 40; ++i) vLong.lstMissing << QStringLiteral("很长很长的工位名%1").arg(i);
    pWin->setLineVerdict(vLong, 1, 4);
    pump(150);
    expect(pWin->width() <= nW0, "a long line sentence does not widen the window", QString::number(pWin->width()) + QStringLiteral(" vs ") + QString::number(nW0));
    // 20261026 ZJH ⑥ 换一段（段号 5）：回到「等第一件」；上一段（段号 0）排在路上的结论到了丢掉，这一段的照写
    pWin->setLineVerdictStations({QStringLiteral("A"), QStringLiteral("B")}, 5);
    expect(pWin->lineVerdictCaption().contains(QStringLiteral("等第一件")), "a new segment clears the last verdict", pWin->lineVerdictCaption());
    pWin->setLineVerdict(v, 0, 1);   // 20261026 ZJH 段号 0：上一段的
    pump(50);
    expect(pWin->lineVerdictCaption().contains(QStringLiteral("等第一件")), "a verdict of the previous segment is dropped", pWin->lineVerdictCaption());
    qv::LineVerdict v5 = v;   // 20261026 ZJH 这一段的
    v5.nGeneration = 5;
    pWin->setLineVerdict(v5, 0, 1);
    pump(50);
    expect(pWin->lineVerdictCaption() == quartz::ui::lineVerdictBarText(v5, 0, 1), "a verdict of this segment is written", pWin->lineVerdictCaption());
    // 20261026 ZJH ⑦ 主从横栏在整线条之后才露（它等第一条链路状态）：下一件来时单机条藏起来、不写
    LinkStatusStrip* pStrip = pWin->findChild<LinkStatusStrip*>();
    expect(pStrip != nullptr, "link strip found");
    if (!pStrip) return 1;
    expect(pWin->lineVerdictBarShown(), "the bar is on screen before the strip shows");
    pStrip->show();
    pump(50);
    pWin->setLineVerdict(v5, 0, 2);
    pump(50);
    expect(!pWin->lineVerdictBarShown(), "the strip showing after the bar hides the single-machine bar at the next verdict");
    // 20261026 ZJH ⑧ 横栏露着时重摆：照样藏着
    pWin->setLineVerdictStations({QStringLiteral("A"), QStringLiteral("B")}, 6);
    pump(50);
    expect(!pWin->lineVerdictBarShown(), "the master's link strip on screen: the single-machine bar stays hidden");
    return g_nFails == 0 ? 0 : 1;   // 20261026 ZJH 子进程按它退出（expect 只计数）
}

// 20261026 ZJH P2-e2（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）场景 gridcams：两台相机的检测工位「双」（图像源 → CamA、图像源B → CamB）
// 与单相机工位「单」——网格三格（「双」「双 · CamB」「单」）；一条带同组帧的记录两格各画各的帧；点副格选中它的工位、外框落在副格；
// 工位加一台相机后重装 → 格子跟上、最近一条重新画上；规划没变不重建（20261102 ZJH 决定 U2 删 BV：「PLC 切显示按工位滤」随 FCPI 切显示删除）
int scenarioGridCams() {
    auto* pReg = new qv::ToolRegistry();   // 20261026 ZJH 故意不释放（_Exit 退出）
    auto* pHost = new qv::PluginHost();
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("grid-cams")));
    qv::StationDef stTwo;   // 20261026 ZJH 两台相机
    stTwo.strName = QStringLiteral("双");
    stTwo.trigger = qv::TriggerMode::Software;
    stTwo.lstCameras = {QStringLiteral("CamA"), QStringLiteral("CamB")};
    qv::FlowNode nSrc;
    nSrc.strName = QStringLiteral("图像源");
    nSrc.strType = QStringLiteral("ImageSource");
    qv::FlowNode nSrcB;
    nSrcB.strName = QStringLiteral("图像源B");
    nSrcB.strType = QStringLiteral("ImageSource");
    nSrcB.params.set(QStringLiteral("camera"), QStringLiteral("CamB"));
    stTwo.flow.nodes << nSrc << nSrcB;
    pSol->stations.push_back(stTwo);
    qv::StationDef stOne;   // 20261026 ZJH 一台相机
    stOne.strName = QStringLiteral("单");
    stOne.trigger = qv::TriggerMode::Software;
    stOne.lstCameras = {QStringLiteral("CamC")};
    stOne.flow.nodes << nSrc;
    pSol->stations.push_back(stOne);
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());
    pWin->resize(1400, 900);
    pWin->show();
    pump(400);
    StationGrid* pGrid = pWin->findChild<StationGrid*>();
    expect(pGrid != nullptr, "grid found");
    if (!pGrid) return 1;
    // 20261026 ZJH ① 三格：多相机工位每台一格、挨着
    const QString kSub = QStringLiteral("双 · CamB");
    expect(pGrid->stations() == (QStringList{QStringLiteral("双"), kSub, QStringLiteral("单")}), "one tile per camera of the two-camera station", pGrid->stations().join(QLatin1Char('|')));
    expect(pGrid->stationOfTile(kSub) == QStringLiteral("双") && pGrid->stationOfTile(QStringLiteral("单")) == QStringLiteral("单"), "the camera tile belongs to its station");
    expect(pGrid->tilesOfStation(QStringLiteral("双")) == (QStringList{QStringLiteral("双"), kSub}) && pGrid->tilesOfStation(QStringLiteral("单")) == QStringList{QStringLiteral("单")},
           "a station's tiles in grid order (node filter and clearing go to all of them)", pGrid->tilesOfStation(QStringLiteral("双")).join(QLatin1Char('|')));
    // 20261026 ZJH ② 一条带同组帧的记录：两格各画各的
    auto pMain = std::make_shared<quartz::abi::Frame>();   // 20261026 ZJH CamA 的主帧挂 CamB 的
    pMain->strCamera = QStringLiteral("CamA");
    pMain->hoImage = tplGrayImage(60);
    pMain->nPartNo = 7;
    auto pPeer = std::make_shared<quartz::abi::Frame>();
    pPeer->strCamera = QStringLiteral("CamB");
    pPeer->hoImage = tplGrayImage(160);
    pMain->vecPeers.push_back(pPeer);
    RecordView rv;
    rv.strStation = QStringLiteral("双");
    rv.bOk = true;
    rv.bHasFrame = true;
    rv.pFrame = pMain;
    rv.nPartNo = 7;
    rv.pDisplay = std::make_shared<qv::DisplayPack>();
    pWin->onFlushed(rv.strStation, rv, StationCounters());
    pump(300);
    const auto fnCam = [pGrid](const QString& strKey) {   // 20261026 ZJH 某格此刻画的是哪台的帧
        ImageViewPort* pView = pGrid->view(strKey);
        const quartz::abi::FramePtr pF = pView ? pView->currentFrame() : nullptr;
        return pF ? pF->strCamera : QStringLiteral("<none>");
    };
    expect(fnCam(QStringLiteral("双")) == QStringLiteral("CamA"), "the first tile draws the main frame", fnCam(QStringLiteral("双")));
    expect(fnCam(kSub) == QStringLiteral("CamB"), "the camera tile draws its camera's frame", fnCam(kSub));
    // 20261026 ZJH 评审 I3：副格右键弹出——弹窗是那台相机的（标题、画面）；第一格弹出的是主相机
    emit pGrid->tilePopOutRequested(kSub);
    pump(200);
    StationPopOut* pPopSub = nullptr;    // 20261026 ZJH 副格的弹窗
    StationPopOut* pPopMain = nullptr;   // 20261026 ZJH 第一格的弹窗
    emit pGrid->tilePopOutRequested(QStringLiteral("双"));
    pump(200);
    for (StationPopOut* p : pWin->findChildren<StationPopOut*>()) {
        if (p->windowTitle().contains(QStringLiteral("CamB"))) pPopSub = p;
        else if (p->windowTitle().contains(QStringLiteral("双"))) pPopMain = p;
    }
    const auto fnPopCam = [](StationPopOut* p) {   // 20261026 ZJH 弹窗此刻画的是哪台的帧
        const quartz::abi::FramePtr pF = p ? p->tile()->view()->currentFrame() : nullptr;
        return pF ? pF->strCamera : QStringLiteral("<none>");
    };
    expect(pPopSub != nullptr && fnPopCam(pPopSub) == QStringLiteral("CamB"), "the camera tile pops out its own camera", fnPopCam(pPopSub));
    expect(pPopMain != nullptr && fnPopCam(pPopMain) == QStringLiteral("CamA"), "the first tile pops out the main camera", fnPopCam(pPopMain));
    // 20261026 ZJH 评审 m1：下一轮没有 CamB 的帧（缺帧判 NG 那条）：副格清掉（不留上一轮的图）、弹窗也清；第一格照画
    auto pMain2 = std::make_shared<quartz::abi::Frame>();   // 20261026 ZJH 只有主帧
    pMain2->strCamera = QStringLiteral("CamA");
    pMain2->hoImage = tplGrayImage(90);
    RecordView rv2 = rv;
    rv2.pFrame = pMain2;
    rv2.bOk = false;
    pWin->onFlushed(rv2.strStation, rv2, StationCounters());
    pump(300);
    expect(fnCam(kSub) == QStringLiteral("<none>"), "a round without that camera's frame clears the camera tile", fnCam(kSub));
    expect(fnPopCam(pPopSub) == QStringLiteral("<none>"), "and its pop-out", fnPopCam(pPopSub));
    expect(fnCam(QStringLiteral("双")) == QStringLiteral("CamA"), "the first tile still draws its frame", fnCam(QStringLiteral("双")));
    if (pPopSub) pPopSub->close();
    if (pPopMain) pPopMain->close();
    pump(100);
    pWin->onFlushed(rv.strStation, rv, StationCounters());   // 20261026 ZJH 回到带同组帧的那一轮（后面的步骤照它核）
    pump(300);
    // 20261026 ZJH ③ 点副格：选中它的工位（左栏跟上），外框落在副格；再点「单」选「单」
    emit pGrid->tileClicked(QStringLiteral("单"));
    pump(100);
    expect(pWin->currentStation() == QStringLiteral("单"), "click a plain tile selects it", pWin->currentStation());
    emit pGrid->tileClicked(kSub);
    pump(100);
    expect(pWin->currentStation() == QStringLiteral("双"), "click the camera tile selects its station", pWin->currentStation());
    expect(pGrid->selected() == kSub, "the frame sits on the clicked camera tile", pGrid->selected());
    emit pGrid->tileClicked(QStringLiteral("双"));   // 20261026 ZJH 同一工位的第一格：外框挪回（不重跑切工位）
    pump(100);
    expect(pGrid->selected() == QStringLiteral("双") && pWin->currentStation() == QStringLiteral("双"), "click the first tile of the same station moves the frame back", pGrid->selected());
    // 20261102 ZJH 决定 U2 删 BV：原 ④（PLC 切显示按工位滤）随 FCPI 切显示删除
    // 20261026 ZJH ⑤ 规划没变：重装后不重建（格子还是原来那个对象）
    ImageViewPort* pViewOne = pGrid->view(QStringLiteral("单"));
    pWin->refreshGridTiles();
    pump(100);
    expect(pGrid->view(QStringLiteral("单")) == pViewOne, "an unchanged plan keeps the tiles");
    // 20261026 ZJH ⑥ 单帧态下工位加一台相机后重装：格子跟上、最近一条重新画上（CamD 这一轮没有帧）；退回实时（新格子没冻着，不退的话格子活着、右栏停在冻住那件）
    TopBar* pTop = pWin->findChild<TopBar*>();   // 20261026 ZJH 顶栏（单帧态的开关）
    expect(pTop != nullptr, "top bar found");
    if (!pTop) return 1;
    emit pTop->viewModeCycleClicked();   // 20261026 ZJH 实时 → 单帧
    pump(100);
    expect(pGrid->frozen(QStringLiteral("双")), "single-frame mode freezes the selected station's tile");
    pSol->stations[0].lstCameras << QStringLiteral("CamD");
    pWin->refreshGridTiles();
    pump(300);
    auto pMain3 = std::make_shared<quartz::abi::Frame>();   // 20261026 ZJH 重建之后来的下一件：实时态照常上格
    pMain3->strCamera = QStringLiteral("CamA");
    pMain3->hoImage = tplGrayImage(120);
    RecordView rv3 = rv;
    rv3.pFrame = pMain3;
    pWin->onFlushed(rv3.strStation, rv3, StationCounters());
    pump(300);
    expect(!pGrid->frozen(QStringLiteral("双")) && pGrid->view(QStringLiteral("双")) && pGrid->view(QStringLiteral("双"))->currentFrame() == quartz::abi::FramePtr(pMain3),
           "rebuilding the grid in single-frame mode returns to live and the next part reaches the tile");
    bool bLiveLabel = false;   // 20261026 ZJH 顶栏的模式按钮写回「实时」（不是格子活着、顶栏还写单帧）
    for (QPushButton* pBtn : pTop->findChildren<QPushButton*>()) bLiveLabel = bLiveLabel || pBtn->text() == TopBar::viewModeLabel(StepGate::Mode::Live);
    expect(bLiveLabel, "the top bar says live again after the rebuild");
    pWin->onFlushed(rv.strStation, rv, StationCounters());   // 20261026 ZJH 回到带同组帧的那一轮（下面照它核）
    pump(300);
    expect(pGrid->stations() == (QStringList{QStringLiteral("双"), kSub, QStringLiteral("双 · CamD"), QStringLiteral("单")}), "a camera added on reassembly gets its tile", pGrid->stations().join(QLatin1Char('|')));
    expect(fnCam(kSub) == QStringLiteral("CamB") && fnCam(QStringLiteral("双")) == QStringLiteral("CamA"), "the latest record is drawn again on the rebuilt tiles", fnCam(kSub));
    expect(fnCam(QStringLiteral("双 · CamD")) == QStringLiteral("<none>"), "a camera without a frame this round draws nothing", fnCam(QStringLiteral("双 · CamD")));
    expect(pGrid->selected() == QStringLiteral("双"), "the selection comes back after the rebuild", pGrid->selected());
    // 20261026 ZJH ⑦ 评审 I1：换型进行中重装出口不刷网格（缓存还是旧配方的；换完 recipeChanged → rebuildForNewSolution 整个重铺）
    auto* pTmpRec = new QTemporaryDir();                                     // 20261026 ZJH 空的方案库目录（故意不释放）
    auto* pRec = new qv::RecipeManager(*pSol, QString());                    // 20261026 ZJH 换型管理（只为发 switching）
    pWin->setRecipeManager(pRec, pTmpRec->path());
    pump(100);
    emit pRec->switching(true, QStringLiteral("测试换型"));
    pSol->stations[0].lstCameras.removeLast();   // 20261026 ZJH 去掉 CamD
    pWin->refreshGridTiles();
    pump(100);
    expect(pGrid->stations().contains(QStringLiteral("双 · CamD")), "a reassembly in the middle of a recipe switch leaves the grid alone", pGrid->stations().join(QLatin1Char('|')));
    emit pRec->switching(false, QString());
    pWin->refreshGridTiles();
    pump(200);
    expect(!pGrid->stations().contains(QStringLiteral("双 · CamD")), "after the switch the grid follows the plan", pGrid->stations().join(QLatin1Char('|')));
    return g_nFails == 0 ? 0 : 1;   // 20261026 ZJH 子进程按它退出（expect 只计数）
}

// 20261026 ZJH P2-e2b（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）场景 gridasm：装配工位四个位置、两台相机（相机1 目标1 + 对象1、相机2 目标2 + 对象2）——
// 网格 = 普通工位 + 每台相机一格（键 = 那台的第一个位置工位）；还没来帧时标题列这台的几个位置；对象1 的一帧画进相机1 那格、标题换成「对象1（对象 1 · Mark）」；
// 点这一格选的是这一帧的位置工位（对象1）、右栏跟它；左栏选目标2 外框落在相机2 那格；另一个位置工位的记录来了标题跟着换
int scenarioGridAsm() {
    auto* pRig = new AsmUiRig(true);   // 20261026 ZJH 带位置工位；故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pump(300);
    StationGrid* pGrid = pRig->pWin->findChild<StationGrid*>();
    expect(pGrid != nullptr, "grid found");
    if (!pGrid) return 1;
    const QString kT1 = kAsm + QStringLiteral("·目标1");   // 20261026 ZJH 相机1 那格的键
    const QString kO1 = kAsm + QStringLiteral("·对象1");
    const QString kT2 = kAsm + QStringLiteral("·目标2");   // 20261026 ZJH 相机2 那格的键
    const QString kO2 = kAsm + QStringLiteral("·对象2");
    // 20261026 ZJH ① 格子：普通工位 + 两台相机各一格
    expect(pGrid->stations() == (QStringList{kPlain, kT1, kT2}), "one tile per camera of the assembly", pGrid->stations().join(QLatin1Char('|')));
    expect(pGrid->tileOfStation(kO1) == kT1 && pGrid->tileOfStation(kO2) == kT2, "the other positions of a camera go to its tile");
    expect(pGrid->view(kO1) != nullptr && pGrid->view(kO1) == pGrid->view(kT1), "a position station's view is its camera's tile");
    const QString strTitle0 = pGrid->tileTitle(kT1);   // 20261026 ZJH 还没来帧时
    expect(strTitle0.startsWith(kAsm + QStringLiteral(" · 相机1 · 目标1、对象1")), "before any frame the title lists the camera's positions", strTitle0);
    // 20261026 ZJH ② 对象1 来一帧：画进相机1 那格、标题换成这一帧是哪个位置 · 看哪个 Mark
    auto pF = std::make_shared<quartz::abi::Frame>();
    pF->strCamera = QStringLiteral("相机1");
    pF->hoImage = tplGrayImage(70);
    RecordView rv;
    rv.strStation = kO1;
    rv.bOk = true;
    rv.bHasFrame = true;
    rv.pFrame = pF;
    rv.pDisplay = std::make_shared<qv::DisplayPack>();
    pRig->pWin->onFlushed(rv.strStation, rv, StationCounters());
    pump(300);
    ImageViewPort* pView1 = pGrid->view(kT1);
    expect(pView1 && pView1->currentFrame() == quartz::abi::FramePtr(pF), "the object's frame is drawn on the camera's tile");
    const QString strTitle1 = pGrid->tileTitle(kT1);
    expect(strTitle1.contains(QStringLiteral("对象1（对象 1 · Mark）")), "the title names the position and the mark of this frame", strTitle1);
    // 20261026 ZJH ③ 点这一格：选的是这一帧的位置工位
    emit pGrid->tileClicked(kT1);
    pump(150);
    expect(pRig->pWin->currentStation() == kO1, "clicking the merged tile selects the position station of its frame", pRig->pWin->currentStation());
    expect(pGrid->selected() == kT1, "the frame sits on the merged tile", pGrid->selected());
    // 20261026 ZJH ④ 左栏选目标2：外框落在相机2 那格
    pRig->selectStation(kT2);
    pump(150);
    expect(pGrid->selected() == kT2, "selecting a position station puts the frame on its camera's tile", pGrid->selected());
    pRig->selectStation(kO2);
    pump(150);
    expect(pGrid->selected() == kT2, "the other position of that camera too", pGrid->selected());
    // 20261026 ZJH ⑤ 目标1 来一帧：标题跟着换
    auto pF2 = std::make_shared<quartz::abi::Frame>();
    pF2->strCamera = QStringLiteral("相机1");
    pF2->hoImage = tplGrayImage(110);
    RecordView rv2 = rv;
    rv2.strStation = kT1;
    rv2.pFrame = pF2;
    pRig->pWin->onFlushed(rv2.strStation, rv2, StationCounters());
    pump(300);
    expect(pGrid->tileTitle(kT1).contains(QStringLiteral("目标1（目标 1 · Mark）")), "a frame of the other position switches the title", pGrid->tileTitle(kT1));
    emit pGrid->tileClicked(kT1);
    pump(150);
    expect(pRig->pWin->currentStation() == kT1, "and clicking selects that position now", pRig->pWin->currentStation());
    // 20261026 ZJH ⑥ 评审 C1：格子此刻画的是目标1——对象1 的「当前帧」是它自己最近那张（模板页训练、节点设置工作图按工位要图）
    expect(pRig->pWin->currentFrame(kO1) == quartz::abi::FramePtr(pF), "a position's current frame is its own even when the merged tile shows another", "");
    expect(pRig->pWin->currentFrame(kT1) == quartz::abi::FramePtr(pF2), "the shown position's current frame is the tile's", "");
    // 20261026 ZJH ⑦ 评审 I2：对象1 来一条没帧的（超时）：格子清掉、标题写对象1（不把目标1 的图配对象1 的标题）
    RecordView rvNone = rv;
    rvNone.pFrame.reset();
    rvNone.bHasFrame = false;
    rvNone.bOk = false;
    pRig->pWin->onFlushed(rvNone.strStation, rvNone, StationCounters());
    pump(300);
    expect(pGrid->view(kT1) && !pGrid->view(kT1)->currentFrame(), "a frameless record clears the merged tile");
    expect(pGrid->tileTitle(kT1).contains(QStringLiteral("对象1（")), "and the title names that position", pGrid->tileTitle(kT1));
    // 20261102 ZJH 决定 U2 删 BV：原 ⑧（PLC 切显示只显示对象2）随 FCPI 切显示删除
    // 20261026 ZJH ⑨ 评审 I1：重铺（换型 / BV 导入同一条路）之后合格格回到「还没来帧」：点它选键那个位置工位、标题列几个位置
    pRig->pWin->reloadStations();
    pump(400);
    pGrid = pRig->pWin->findChild<StationGrid*>();
    emit pGrid->tileClicked(kT1);
    pump(150);
    expect(pRig->pWin->currentStation() == kT1, "after a rebuild the merged tile selects its key station", pRig->pWin->currentStation());
    expect(pGrid->tileTitle(kT1).startsWith(kAsm + QStringLiteral(" · 相机1 · 目标1、对象1")), "and lists its positions again", pGrid->tileTitle(kT1));
    // 20261026 ZJH ⑩ 别名的几格就是它的合格格（节点过滤、清格子按它）；只有别名有模板条目时合格格照样露「改模板」、改的是有条目的那个
    expect(pGrid->tilesOfStation(kO1) == QStringList{kT1}, "an alias's tiles are its merged tile", pGrid->tilesOfStation(kO1).join(QLatin1Char('|')));
    pGrid->setTemplateStations({kO1});
    expect(pGrid->templateButtonShown(kT1), "a merged tile shows the template button when only an alias has template entries");
    expect(pGrid->templateStationOf(kT1, kT1) == kO1, "and edits the alias that has them", pGrid->templateStationOf(kT1, kT1));
    expect(pGrid->templateStationOf(kT1, kO1) == kO1 && !pGrid->templateButtonShown(kT2), "the shown position wins when it has entries; a tile without any shows no button");
    return g_nFails == 0 ? 0 : 1;   // 20261026 ZJH 子进程按它退出（expect 只计数）
}

// 20261011 ZJH Q3-T5 场景 tplstatus 的台架：纯检测方案（一个检测工位：图像源 → 形状匹配「定位」，训过），运行画面 + 模板状态的来源（临时 recipes）
struct TplStatusRig {
    qv::ToolRegistry registry;                                                 // 20261011 ZJH 注册表
    qv::PluginHost host;                                                       // 20261011 ZJH 插件（常驻）
    qv::Solution sol = qv::Solution::makeEmpty(QStringLiteral("tpl-status"));  // 20261011 ZJH 内存方案
    std::unique_ptr<RunWindow> pWin;                                           // 20261011 ZJH 运行画面
    bool bOk = false;                                                          // 20261011 ZJH 台架搭成了
    QString strHintAtShow;                                                     // 20261015 ZJH Q12c 评审 B-M2：上屏那一刻（服务还没交）面板的说明
    TplStatusRig() {
        host.loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), registry);
        qv::StationDef st;
        st.strName = kPlain;
        st.strExecutor = QStringLiteral("local");
        st.trigger = qv::TriggerMode::Software;
        qv::FlowNode src;
        src.strName = QStringLiteral("图像源");
        src.strType = QStringLiteral("ImageSource");
        qv::FlowNode shape;
        shape.strName = QStringLiteral("定位");
        shape.strType = QStringLiteral("ShapeMatch");
        shape.params.set(QStringLiteral("refImage"), QStringLiteral("assets/检测1/定位.ref.png"));
        st.flow.nodes << src << shape;
        st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("定位")};
        sol.stations.push_back(st);
        pWin = std::make_unique<RunWindow>(sol, registry, QVector<qv::PluginRecord>());
        const QString strRecipes = quartz::foundation::Paths::recipes();
        qv::Solution* pSol = &sol;
        qv::ToolRegistry* pReg = &registry;
        // 20261015 ZJH Q12c-T3：同组合根改走快照来源（服务后台读版本库，面板收到结果再重建）
        pWin->setTemplateStatusSnapshotFn([pSol, pReg, strRecipes] { return templateStatusSnapshot(*pSol, *pReg, strRecipes); });
        pWin->resize(1600, 900);
        pWin->show();
        strHintAtShow = pWin->templateStatusPanel()->hintText();   // 20261015 ZJH 没转事件循环：服务的读还没发，面板写「读取中」
        pump(200);
        bOk = true;
    }
};

// 20261011 ZJH 一件记录：「定位」节点找到 / 没找到
RecordView tplRecord(bool bFound, const QString& strNode = QStringLiteral("定位")) {
    RecordView v;
    v.strStation = kPlain;
    auto pPack = std::make_shared<qv::DisplayPack>();
    qv::NodeBrief b;
    b.strNode = strNode;
    b.bOk = bFound;
    b.status = bFound ? quartz::abi::ToolStatus::Ok : quartz::abi::ToolStatus::NotFound;
    pPack->nodes << b;
    pPack->bOk = bFound;
    v.pDisplay = pPack;
    v.bOk = bFound;
    return v;
}

// 20261011 ZJH Q3-T5 场景 tplstatus（设计 §4）：纯检测方案出厂布局右下是模板状态（看板不上屏）；一行「定位」写未登记；
// 灌三件「定位」没找到的记录 → 那一行标红、写「连续 3 件没找到」；一件找到 → 红清掉；双击一行发「改模板」意图
int scenarioTplStatus() {
    auto* pRig = new TplStatusRig();   // 20261011 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    TemplateStatusPanel* pTpl = pRig->pWin->templateStatusPanel();
    AsmDashboard* pDash = pRig->pWin->asmDashboard();
    expect(pTpl != nullptr && pDash != nullptr, "panels exist");
    if (!pTpl || !pDash) return 1;
    expect(pRig->pWin->uiDoc().vecViews.at(0).vecWidgets == UiDoc::factoryDoc(false).vecViews.at(0).vecWidgets, "pure inspection keeps the inspection factory layout");   // 20261019 ZJH Q14a：改看画面文档
    expect(pTpl->isVisible() && !pDash->isVisible(), "template status on screen, dashboard not");
    expect(pDash->station().isEmpty(), "no assembly station: dashboard follows nothing", pDash->station());
    expect(pRig->strHintAtShow.contains(QStringLiteral("读取中")), "panel says reading until the first background result", pRig->strHintAtShow);   // 20261015 ZJH Q12c 评审 B-M2
    pTpl->refreshNow();
    // 20261015 ZJH Q12c-T3：行由服务后台读完才到（不再是 refreshNow 当场算好），等到为止
    expect(pumpUntil([pTpl] { return pTpl->rowCount() == 1; }, 3000), "one template row", QString::number(pTpl->rowCount()));
    if (pTpl->rowCount() != 1) return 1;
    std::printf("info row=%s\n", qPrintable(pTpl->rowText(0)));
    expect(pTpl->rowText(0).contains(QStringLiteral("定位")) && pTpl->rowText(0).contains(QStringLiteral("未登记")), "row names the node and its version", pTpl->rowText(0));
    expect(!pTpl->rowAlarm(0), "not red before failures");
    for (int i = 0; i < 2; ++i) pRig->pWin->noteTemplateRecord(tplRecord(false));
    pump(500);
    expect(!pTpl->rowAlarm(0), "two misses: not yet red");
    pRig->pWin->noteTemplateRecord(tplRecord(false));
    pump(500);
    expect(pTpl->rowAlarm(0) && pTpl->rowText(0).contains(QStringLiteral("连续 3 件没找到")), "three misses: row red and says so", pTpl->rowText(0));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/2026-10-11-q3-tplstatus.png"));
    pRig->pWin->noteTemplateRecord(tplRecord(true));
    pump(500);
    expect(!pTpl->rowAlarm(0) && !pTpl->rowText(0).contains(QStringLiteral("没找到")), "one hit clears it", pTpl->rowText(0));
    QSignalSpy spy(pTpl, &TemplateStatusPanel::editRequested);
    expect(pTpl->activateRow(0), "double-click the row");
    expect(spy.count() == 1 && spy.at(0).at(0).toString() == kPlain && spy.at(0).at(1).toString() == QStringLiteral("定位"), "edit intent names the station and node");
    pump(300);
    // 20261011 ZJH Q3 评审修正 R-1：工作台给工位加一个模板节点（改了就生效 → onFlowChanged）→ 它的连续失败也数
    qv::StationDef* pSt = pRig->sol.station(kPlain);
    expect(pSt != nullptr, "station found");
    if (!pSt) return 1;
    qv::FlowNode n2;
    n2.strName = QStringLiteral("定位2");
    n2.strType = QStringLiteral("ShapeMatch");
    pSt->flow.nodes << n2;
    pSt->flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("定位2")};
    // 20261015 ZJH Q12c-T3：模板节点加了（宿主说「模板改了」→ 当场向服务要一份，不等面板 5 s 的轮询）→ 面板跟上成两行
    TemplateStatusService* pSvc = pRig->pWin->templateStatusService();
    expect(pSvc != nullptr && pumpUntil([pSvc] { return pSvc->idle(); }, 3000), "service idle before the flow edit");
    if (!pSvc) return 1;
    pRig->pWin->onFlowChanged(kPlain);
    expect(!pSvc->idle(), "the flow edit asks the service for a read at once (sent on the next turn)");   // 20261015 ZJH 没转事件循环：只可能是这一下要的
    expect(pumpUntil([pTpl] { return pTpl->rowCount() == 2; }, 3000), "a template node added by a flow edit shows up in the panel",
           QString::number(pTpl->rowCount()));
    for (int i = 0; i < 3; ++i) pRig->pWin->noteTemplateRecord(tplRecord(false, QStringLiteral("定位2")));
    expect(pRig->pWin->templateFailStreak(kPlain, QStringLiteral("定位2")) == 3, "a template node added by a flow edit is counted",
           QString::number(pRig->pWin->templateFailStreak(kPlain, QStringLiteral("定位2"))));
    // 20261011 ZJH Q3 评审修正 X-1：接上模板制作页；操作员双击红行 → 要改参数权限 → 提权（登录框里登录工程师 → 换人 → 按新身份重摆面板、
    // 面板行缓存换新）→ 之后照样以这个工位开精简态、审计记对工位（入口的工位名不许是指向面板行缓存的引用）
    TemplatePageHooks h;
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };
    h.fnCurrentFrame = [](const QString&) {
        auto pF = std::make_shared<quartz::abi::Frame>();
        pF->hoImage = tplGrayImage(80);
        return pF;
    };
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("uichild"); };
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    h.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261011 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);
    pRig->pWin->setTemplatePage(pPage);
    pump(300);
    StationGrid* pGrid = pRig->pWin->findChild<StationGrid*>();
    expect(pGrid && pGrid->templateButtonShown(kPlain), "station with template nodes shows the button");
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(300);
    PermGuard::instance().setElevateFn([](Capability) {
        PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261011 ZJH 登录框里登录成功：发 userChanged
        return true;
    });
    pTpl->refreshNow();
    expect(pumpUntil([pTpl] { return pTpl->rowCount() >= 1; }, 3000), "rows present before the double-click", QString::number(pTpl->rowCount()));   // 20261015 ZJH Q12c-T3 等服务交
    expect(pTpl->activateRow(0), "operator double-clicks the first row");
    pump(600);
    expect(pRig->pWin->inPlaceTemplateStation() == kPlain, "in-place template opened for the right station after logging in", pRig->pWin->inPlaceTemplateStation());
    expect(auditCount(QStringLiteral("生产态改模板/") + kPlain) == 1, "the opening is audited with the right station");
    PermGuard::instance().setElevateFn({});
    pRig->pWin->closeInPlaceTemplate();
    pump(300);
    // 20261011 ZJH Q3 评审修正 R-1：删光这个工位的模板节点（onFlowChanged）→ 格子不再露「改模板」
    pSt = pRig->sol.station(kPlain);
    if (!pSt) return 1;
    QVector<qv::FlowNode> vecKeep;
    for (const qv::FlowNode& n : pSt->flow.nodes) {
        if (n.strType != QStringLiteral("ShapeMatch")) vecKeep << n;
    }
    pSt->flow.nodes = vecKeep;
    pSt->flow.edges.clear();
    pSvc->setReadDelayForTest(1500);   // 20261015 ZJH Q12c 评审 A-M4：慢盘——删光之后新结果到之前，面板上还是旧行
    pRig->pWin->onFlowChanged(kPlain);
    pump(200);
    expect(pGrid && !pGrid->templateButtonShown(kPlain), "removing the station's template nodes hides its button");
    expect(pTpl->rowCount() >= 1, "old rows stay on screen while the slow read runs", QString::number(pTpl->rowCount()));
    const int nAuditStale = auditCount(QStringLiteral("生产态改模板/") + kPlain);   // 20261015 ZJH 双击旧行之前的审计条数
    expect(pTpl->activateRow(0), "double-click a stale row");
    pump(300);
    expect(pRig->pWin->inPlaceTemplateStation().isEmpty(), "a stale row does not open the in-place template page", pRig->pWin->inPlaceTemplateStation());
    expect(auditCount(QStringLiteral("生产态改模板/") + kPlain) == nAuditStale, "nor is it audited");
    expect(pumpUntil([pTpl] { return pTpl->rowCount() == 0; }, 5000), "the slow read lands and the stale rows go", QString::number(pTpl->rowCount()));
    // 20261015 ZJH Q12c 评审 A-M9：模板节点加回一个；一次读超过门限还没回来——面板行照摆、表上方写明，回来了收起
    pSt = pRig->sol.station(kPlain);
    if (!pSt) return 1;
    qv::FlowNode n3;
    n3.strName = QStringLiteral("定位3");
    n3.strType = QStringLiteral("ShapeMatch");
    n3.params.set(QStringLiteral("refImage"), QStringLiteral("assets/检测1/定位3.ref.png"));
    pSt->flow.nodes << n3;
    pSt->flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("定位3")};
    pSvc->setReadDelayForTest(0);
    pRig->pWin->onFlowChanged(kPlain);
    expect(pumpUntil([pTpl] { return pTpl->rowCount() == 1; }, 3000), "the re-added template node shows", QString::number(pTpl->rowCount()));
    pSvc->setReadDelayForTest(1500);
    pSvc->setSlowReadMsForTest(400);
    pTpl->refreshNow();
    expect(pumpUntil([pTpl] { return pTpl->hintText().contains(QStringLiteral("还没回来")); }, 3000), "a slow read is called out above the panel rows", pTpl->hintText());
    expect(pTpl->rowCount() == 1, "rows stay while the slow read is called out", QString::number(pTpl->rowCount()));
    expect(pumpUntil([pTpl] { return pTpl->hintText().isEmpty(); }, 5000), "the note goes once the read lands", pTpl->hintText());
    pSvc->setSlowReadMsForTest(TemplateStatusService::kSlowReadMs);
    pSvc->setReadDelayForTest(0);
    expect(pRig->pWin->width() <= 1600, "window not widened", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261015 ZJH Q12c-T3 场景 dashtpl（看板「当前品种的模板」段，原来没有用例；设计 docs/superpowers/specs/2026-10-15-quartz-q12c-ui-thread-io-design.md §2）：
// 接上快照来源前写「没接上」；接上后服务后台读完、看板按本装配工位过滤出那一组（条数 = 清单里这一组的条数）；
// 版本库里记一条没过的回测 → 要一份 → 那一行写「回测未过」；慢盘（服务读前睡 1.5 s）时要一份不卡界面线程、读的期间照旧摆着旧行；
// 一个 Mark 连续 3 件没找到 → 那一行写明（只重涂，不读盘）；窗口实宽不超过 1600
int scenarioDashTemplates() {
    auto* pRig = new AsmUiRig(true);   // 20261015 ZJH 带位置工位（Mark 在位置工位里）；故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pump(300);
    AsmDashboard* pDash = pRig->pWin->asmDashboard();
    expect(pDash != nullptr && pDash->isVisible(), "dashboard on screen");
    if (!pDash) return 1;
    expect(pDash->station() == kAsm, "dashboard follows the assembly station", pDash->station());
    expect(pDash->templateHintText().contains(QStringLiteral("没接上")), "no source yet: says not connected", pDash->templateHintText());
    // 20261015 ZJH 接上快照来源（同组合根）：服务后台读，看板按本工位过滤
    const QString strRecipes = pRig->tmp.path();
    qv::Solution* pSol = &pRig->sol;
    qv::ToolRegistry* pReg = &pRig->registry;
    pRig->pWin->setTemplateStatusSnapshotFn([pSol, pReg, strRecipes] { return templateStatusSnapshot(*pSol, *pReg, strRecipes); });
    TemplateStatusService* pSvc = pRig->pWin->templateStatusService();
    expect(pSvc != nullptr, "service created");
    if (!pSvc) return 1;
    // 20261015 ZJH Q12c 评审 B-M2：没转事件循环，结果到不了——看板写「读取中」
    expect(pDash->templateHintText().contains(QStringLiteral("读取中")), "dashboard says reading until the first background result", pDash->templateHintText());
    QVector<TemplateEntry> vecGroup;   // 20261015 ZJH 清单里装配工位那一组（看板该摆的条目）
    for (const TemplateEntry& e : templateEntries(pRig->sol, pRig->registry).vecEntries) {
        if (e.strGroupKey == kAsm) vecGroup << e;
    }
    std::printf("info group=%d\n", static_cast<int>(vecGroup.size()));
    expect(!vecGroup.isEmpty(), "the assembly group has template entries");
    if (vecGroup.isEmpty()) return 1;
    expect(pumpUntil([pDash, &vecGroup] { return pDash->templateHintText().isEmpty() && pDash->templateTexts().size() == vecGroup.size(); }, 3000),
           "rows arrive from the background read, filtered to the station", pDash->templateHintText() + QStringLiteral(" / ") + pDash->templateTexts().join(QLatin1Char(';')));
    for (const QString& s : pDash->templateTexts()) std::printf("info row=%s\n", qPrintable(s));
    // 20261015 ZJH 版本库里给第一条记一次没过的回测（产线训练回测没过的样子）→ 要一份 → 那一行写明
    const TemplateEntry e0 = vecGroup.first();
    qv::TemplateVersionStore store(strRecipes, qv::assetPrefixOf(pRig->sol));
    QString strErr;
    const bool bWrote = store.setLastBacktest(e0.strStation, e0.fileKey(), e0.key(),
                                              QJsonObject{{QStringLiteral("pass"), false}, {QStringLiteral("summary"), QStringLiteral("两张退步")}}, &strErr);
    expect(bWrote, "backtest record written", strErr);
    pDash->refreshTemplates();
    expect(pumpUntil([pDash] { return pDash->templateTexts().join(QLatin1Char('\n')).contains(QStringLiteral("回测未过")); }, 3000),
           "the failed backtest shows after a refresh", pDash->templateTexts().join(QLatin1Char(';')));
    // 20261015 ZJH 慢盘：要一份不卡界面线程；读的期间照旧摆着旧行（不闪「读取中」）
    const QStringList lstBefore = pDash->templateTexts();
    pSvc->setReadDelayForTest(1500);
    QElapsedTimer t;
    t.start();
    pDash->refreshTemplates();
    const qint64 nCallMs = t.elapsed();
    expect(nCallMs < 100, "refresh returns at once on a slow disk", QString::number(nCallMs));
    pump(300);
    expect(pSvc->reading(), "the read is still going");
    expect(pDash->templateHintText().isEmpty() && pDash->templateTexts() == lstBefore, "old rows stay on screen while reading",
           pDash->templateHintText() + QStringLiteral(" / ") + pDash->templateTexts().join(QLatin1Char(';')));
    expect(pumpUntil([pSvc] { return pSvc->idle(); }, 5000), "the slow read finishes");
    // 20261015 ZJH Q12c 评审 A-M9：一次读超过门限还没回来——行照摆，上方写明读了多久；回来了收起
    pSvc->setSlowReadMsForTest(400);
    pDash->refreshTemplates();
    expect(pumpUntil([pDash] { return pDash->templateHintText().contains(QStringLiteral("还没回来")); }, 3000), "a slow read is called out above the rows",
           pDash->templateHintText());
    expect(pDash->templateTexts() == lstBefore, "rows stay while the slow read is called out", pDash->templateTexts().join(QLatin1Char(';')));
    expect(pumpUntil([pDash] { return pDash->templateHintText().isEmpty(); }, 5000), "the note goes once the read lands", pDash->templateHintText());
    pSvc->setReadDelayForTest(0);
    pSvc->setSlowReadMsForTest(TemplateStatusService::kSlowReadMs);
    // 20261015 ZJH 一个 Mark 连续 3 件没找到：那一行写明（计数变了只重涂，不读盘）
    for (int i = 0; i < 3; ++i) {
        RecordView v;
        v.strStation = e0.strStation;
        auto pPack = std::make_shared<qv::DisplayPack>();
        qv::NodeBrief b;
        b.strNode = e0.strNode;
        b.bOk = false;
        b.status = quartz::abi::ToolStatus::NotFound;
        pPack->nodes << b;
        v.pDisplay = pPack;
        pRig->pWin->noteTemplateRecord(v);
    }
    pump(200);
    expect(pDash->templateTexts().join(QLatin1Char('\n')).contains(QStringLiteral("连续 3 件没找到")), "three misses on a Mark show on its row",
           pDash->templateTexts().join(QLatin1Char(';')));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/2026-10-15-q12c-dashtpl.png"));
    expect(pRig->pWin->width() <= 1600, "window not widened", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261011 ZJH Q3-T6 场景 aface2（设计 §2.3、§4）：现场改模板——位置工位格有「改模板」、普通工位（没有模板节点）没有；点了 → 模板制作页精简态
// 盖住左边（第 0–8 列）、右栏看板还在、仍是生产态；清单只有这个工位的条目；图像来源固定当前帧（下拉灰）；工具只留模型框；训练按钮叫「用当前帧重训」；
// 记审计；「收起」回生产画面；再开、切调机态自动收起（过滤清掉）；窗口实宽不超过 1600
int scenarioAFace2() {
    auto* pRig = new AsmUiRig(true);   // 20261011 ZJH 带位置工位；故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    // 20261011 ZJH 模板制作页（钩子同组合根，评估器换假的；当前帧给一张灰图）
    TemplatePageHooks h;
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->hoImage = tplGrayImage(80);
        return p;
    };
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("uichild"); };
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    h.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261011 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);                                    // 20261011 ZJH 窗口收下当子部件
    pRig->pWin->setTemplatePage(pPage);
    pump(300);
    const QString strPos = kAsm + QStringLiteral("·目标1");   // 20261011 ZJH 位置工位
    StationGrid* pGrid = pRig->pWin->findChild<StationGrid*>();
    expect(pGrid != nullptr, "grid found");
    if (!pGrid) return 1;
    expect(pGrid->templateButtonShown(strPos), "position station tile has the template button");
    expect(!pGrid->templateButtonShown(kPlain), "plain station without template nodes has no button");
    // 20261011 ZJH 点「改模板」
    expect(pGrid->clickTemplateButton(strPos), "click the template button");
    pump(400);
    expect(pRig->pWin->inPlaceTemplateStation() == strPos, "in-place template opened for the position station", pRig->pWin->inPlaceTemplateStation());
    expect(pPage->isVisible() && pPage->productionMode(), "template page visible in production mode");
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "still production");
    AsmDashboard* pDash = pRig->pWin->asmDashboard();
    expect(pDash && pDash->isVisible(), "dashboard still on the right");
    expect(!pGrid->isVisible(), "grid covered by the template page");
    // 20261019 ZJH Q14a 评审 A-M8：模板页改成与别的控件一起自由摆（左 9 / 12 通高），右栏的控件不盖它
    QWidget* pHostW = pPage->parentWidget();   // 20261019 ZJH 中央区
    const QRect rcPage = pPage->geometry();
    const int nCoverW = pHostW ? qRound(pHostW->width() * 9.0 / kLayoutCols) : -1;
    expect(pHostW && rcPage.topLeft() == QPoint(0, 0) && rcPage.height() == pHostW->height() && std::abs(rcPage.width() - nCoverW) <= 1, "page covers columns 0-8",
           QStringLiteral("%1,%2 %3x%4 / %5").arg(rcPage.x()).arg(rcPage.y()).arg(rcPage.width()).arg(rcPage.height()).arg(nCoverW));
    expect(pDash && pDash->geometry().x() >= rcPage.x() + rcPage.width(), "the right column does not cover the page",
           pDash ? QStringLiteral("%1 vs %2").arg(pDash->geometry().x()).arg(rcPage.x() + rcPage.width()) : QString());
    // 20261011 ZJH 清单只有这个工位的条目
    QStringList lstKeys;
    QTreeWidget* pTree = pPage->listWidget();
    for (int i = 0; pTree && i < pTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* pTop = pTree->topLevelItem(i);
        for (int k = 0; k < pTop->childCount(); ++k) lstKeys << pTop->child(k)->data(0, Qt::UserRole).toString();
    }
    bool bOnlyPos = !lstKeys.isEmpty();
    for (const QString& k : lstKeys) bOnlyPos = bOnlyPos && k.startsWith(strPos + QLatin1Char('/'));
    expect(bOnlyPos, "list shows only this station's entries", lstKeys.join(QLatin1Char(',')));
    // 20261011 ZJH 图像来源固定当前帧；工具只留模型框；训练按钮改字
    expect(pPage->sourceCombo() && !pPage->sourceCombo()->isEnabled() && pPage->sourceCombo()->currentIndex() == static_cast<int>(TplImageSource::Current),
           "image source locked to the current frame");
    expect(pPage->imageShown().contains(QStringLiteral("当前帧")), "image is the current frame", pPage->imageShown());
    expect(pPage->toolButtonShown(TplTool::Box) && !pPage->toolButtonShown(TplTool::Mask) && !pPage->toolButtonShown(TplTool::Clutter)
               && !pPage->toolButtonShown(TplTool::Origin), "only the model box tool");
    expect(pPage->trainButton() && pPage->trainButton()->text().contains(QStringLiteral("用当前帧重训")), "train button says retrain with the current frame",
           pPage->trainButton() ? pPage->trainButton()->text() : QString());
    expect(auditCount(QStringLiteral("生产态改模板")) == 1, "opening is audited");
    expect(pRig->pWin->width() <= 1600, "window not widened (in-place)", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/2026-10-11-q3-aface-inplace.png"));
    // 20261011 ZJH 「收起」→ 回生产画面
    expect(pPage->collapseButton() && pPage->collapseButton()->isVisible(), "collapse button shown");
    if (pPage->collapseButton()) pPage->collapseButton()->click();
    pump(400);
    expect(pRig->pWin->inPlaceTemplateStation().isEmpty() && !pPage->isVisible() && !pPage->productionMode() && pGrid->isVisible(), "collapsed back to production");
    expect(pCtl->stationFilter().isEmpty(), "filter cleared after collapse");
    // 20261011 ZJH 再开 → 切调机态自动收起
    expect(pGrid->clickTemplateButton(strPos), "open again");
    pump(300);
    expect(pRig->pWin->inPlaceTemplateStation() == strPos, "opened again");
    // 20261102 ZJH 决定 U2 删 BV：原「Q3 评审修正 B-1」（精简态开着时来了手动选点请求 → 自动收起、提示条露出来）随 BV 手动选点删除
    pRig->enterSetup();
    expect(pRig->pWin->inPlaceTemplateStation().isEmpty() && !pPage->productionMode(), "switching to setup collapses it");
    expect(pCtl->stationFilter().isEmpty(), "filter cleared after switching to setup");
    expect(pRig->pWin->width() <= 1600, "window not widened (setup)", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q9a-T1 场景 wizardrobot：向导第 1 步点「机械手」——机械手参数区露、UVW 区藏、轴向按钮第三根叫 Rz；填基座与工作范围、
// 改一根控制器方向 → 生成：方案里是 ROBOT（物理方向、基座、范围逐个带回，逻辑轴向 +1）；新工位的机台页画机械手工作范围、
// 「机械手工作范围」那一栏灰掉（按平台参数画，裁定 Q9a-R7）
int scenarioWizardRobot() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261012 ZJH 只接第 1 步建工位要用的钩子（同 scenarioWizardUvw 的口径）
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261012 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    expect(!pWiz->robotBoxVisible(), "robot box hidden for XYθ");
    // 20261012 ZJH ① 点「机械手」：参数区露、UVW 区藏、轴向按钮 X / Y / Rz（缺省 + / − / −）
    expect(pWiz->pressPlatformUi(QStringLiteral("robot")), "press robot");
    pump(200);
    expect(pWiz->robotBoxVisible() && !pWiz->uvwBoxVisible(), "robot box shown, UVW box hidden");
    expect(pWiz->signButtonText(2) == QStringLiteral("Rz −"), "third sign button is Rz", pWiz->signButtonText(2));
    // 20261012 ZJH ② 填基座、工作范围；把控制器 Y 方向点成 +
    expect(pWiz->setRobotBaseUi(-300.0, 12.5), "base typed");
    expect(pWiz->setRobotRangeUi(150.0, 500.0), "range typed");
    pump(100);
    expect(pWiz->model().def().stage.robot.vBase.dX == -300.0 && pWiz->model().def().stage.robot.dRMax == 500.0, "draft has base and range");
    // 20261012 ZJH Q9a 评审 B-T2：真点 Y 方向按钮——字变「Y +」、草稿里控制器 Y 方向 +1（机械手平台的逻辑轴向恒为 +1，按旧写法会一直写回 −1、点不动）
    expect(pWiz->pressSignUi(1), "press Y sign");
    expect(pWiz->signButtonText(1) == QStringLiteral("Y +"), "Y button flipped", pWiz->signButtonText(1));
    expect(pWiz->model().def().stage.robot.sign.nY == 1, "draft robot sign Y +1");
    // 20261012 ZJH Q9a 评审 B-S1：没焦点的位置数滑块不吃滚轮（翻第 1 步时指针扫过不增删拍照位置）
    {
        if (QWidget* pFocus = QApplication::focusWidget()) pFocus->clearFocus();   // 20261012 ZJH 谁都没焦点
        const int nCount0 = pWiz->model().positionCount();                         // 20261012 ZJH 滚之前
        wheelOnce(pWiz->positionCountSlider(), 120);
        wheelOnce(pWiz->positionCountSlider(), 120);
        pump(100);
        expect(pWiz->model().positionCount() == nCount0, "the wheel over the unfocused position slider changes nothing", QString::number(pWiz->model().positionCount()));
        QWidget* pPointCell = pWiz->positionCellWidget(0, 3);   // 20261012 ZJH 表里第 1 行的点号框
        const int nPoint0 = pWiz->model().def().vecPositions.value(0).nPoint;
        if (pPointCell) wheelOnce(pPointCell, 120);
        pump(100);
        expect(pPointCell != nullptr && pWiz->model().def().vecPositions.value(0).nPoint == nPoint0, "the wheel over an unfocused table cell changes nothing");
    }
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261012 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9a-wizard-robot.png"));
    }
    // 20261012 ZJH ③ 生成：方案里是 ROBOT，基座、范围带回，逻辑轴向 +1
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.stage.eKind == quartz::align::StageKind::Robot, "solution has a robot stage");
    expect(dNew.stage.robot.vBase.dX == -300.0 && dNew.stage.robot.vBase.dY == 12.5 && dNew.stage.robot.dRMin == 150.0 && dNew.stage.robot.dRMax == 500.0,
           "base and range saved");
    expect(dNew.platform.sign.nX == 1 && dNew.platform.sign.nY == 1 && dNew.platform.sign.nD == 1, "logical signs +1");
    expect(dNew.stage.robot.sign.nX == 1 && dNew.stage.robot.sign.nY == 1 && dNew.stage.robot.sign.nD == -1, "controller signs saved (Y flipped to +)");
    expect(dNew.motion.eKind == qa::AsmMotionKind::Sim, "motion output sim");
    // 20261012 ZJH ④ 新工位的机台页（同一组钩子）：画机械手 X / Y / Rz 与工作范围圆环（基座换到机台系 = sign ⊙ 基座 = (−300, +12.5)：Y 点成了 +）；
    // 「机械手工作范围」那一栏灰掉
    // 20261012 ZJH Q9a 评审 B-M4：老方案里机台设置的机械手圆环开着——机械手平台不画它，勾选框也不显示成勾着（写进方案：机台页轮询读的是方案）
    dNew.machine.bRobot = true;
    qa::storeAssemblyDef(pRig->sol.station(QStringLiteral("装配2")), dNew);
    auto* pBoard = new AsmStageBoard();   // 20261012 ZJH 故意不释放
    pBoard->setHooks(pRig->asmHooks);
    pBoard->setStation(QStringLiteral("装配2"), dNew);
    pBoard->resize(1200, 700);
    pBoard->show();
    pump(200);
    pBoard->machineTabButton()->click();
    pump(200);
    AsmMachinePanel* pPanel = pBoard->machinePanel();
    const qa::AsmMachineScene sc = pPanel->view()->scene();
    expect(sc.eStage == quartz::align::StageKind::Robot && sc.vecAxes.size() == 3, "schematic shows the robot axes", QString::number(sc.vecAxes.size()));
    expect(sc.bRobot && sc.dRobotRMin == 150.0 && sc.dRobotRMax == 500.0 && sc.vRobot.dX == -300.0 && sc.vRobot.dY == 12.5,
           "schematic draws the robot range from the stage", QString::number(sc.vRobot.dY));
    // 20261012 ZJH Q9a 评审 B-T3 / B-M10：判据收紧到机械手平台那句特有的字（非机械手那句也含「平台参数」）；勾选框显示不勾
    expect(!pPanel->robotCheck()->isEnabled() && pPanel->robotCheck()->toolTip().contains(QStringLiteral("装配向导第 1 步")) && !pPanel->robotCheck()->isChecked(),
           "machine page robot section greyed and unchecked with the robot-stage note", pPanel->robotCheck()->toolTip());
    return g_nFails == 0 ? 0 : 1;
}


// 20261012 ZJH Q9a-T3 场景 wizardrobotmotion：向导第 1 步的「机械手（文本协议）」运动输出——XYθ 时灰着；点「机械手」平台后能选，
// 通道下拉只列文本通道、协议区露出；改 MOVE 模板与到位方式进草稿；切到 PLC（通道换成字读写通道、协议区藏）再切回来协议还在；
// 窗口不撑宽；生成：方案里运动输出是 robot（通道、模板、到位方式带回）；换回 XYθ 平台运动输出回仿真、协议区藏
// 20261014 ZJH Q11a-T5 场景 wizardcyclic：运动输出选「周期交换」——通道只列字读写通道、映射区露出（缺省 200 / 220、32 位浮点、低字在前）；
// 改四格进草稿、说明里的地址范围跟上；两块重叠第 1 步走不下去并说「重叠」；切 PLC 映射区藏、切回来映射还在；窗口不撑宽；
// 生成：方案里是周期交换与改过的映射；建好之后改一格停手生效、方案跟上
int scenarioWizardCyclic() {
    auto* pRig = new AsmUiRig();   // 20261014 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261014 ZJH 同 scenarioWizardRobotMotion 的口径
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList{QStringLiteral("PLC1")}; };
    wh.fnTextChannels = [] { return QStringList{QStringLiteral("arm1")}; };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261014 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    const int nW0 = pRig->pWin->width();   // 20261014 ZJH 窗口实宽（映射区露出前）
    expect(!pWiz->cyclicBoxVisible(), "cyclic box hidden at first");
    // 20261014 ZJH ① 选周期交换：通道列字读写通道、映射区露出、缺省映射
    expect(pWiz->pickMotionUi(QStringLiteral("cyclic")), "cyclic picked", pWiz->messageText());
    pump(150);
    expect(pWiz->motionChannelItems() == QStringList{QStringLiteral("PLC1")}, "channel list is the word channels", pWiz->motionChannelItems().join(QLatin1Char(',')));
    expect(pWiz->cyclicBoxVisible(), "cyclic box shown");
    expect(pWiz->model().def().motion.cyclic == qa::AsmCyclicDef{}, "default map");
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("200")) && pWiz->cyclicNoteText().contains(QStringLiteral("207")), "note names the output block range", pWiz->cyclicNoteText());
    // 20261014 ZJH ② 改四格：进草稿、说明跟上
    expect(pWiz->setCyclicUi(300, 320, qa::AsmWordFormat::I32k, qa::AsmWordOrder::HighFirst), "map typed");
    pump(100);
    const qa::AsmCyclicDef& c = pWiz->model().def().motion.cyclic;
    expect(c.nOutBase == 300 && c.nInBase == 320 && c.eFormat == qa::AsmWordFormat::I32k && c.eOrder == qa::AsmWordOrder::HighFirst, "draft has the map");
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("328")), "note follows (input block to 328)", pWiz->cyclicNoteText());
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("X / Y / D")), "note lists the XYtheta axis order", pWiz->cyclicNoteText());
    // 20261014 ZJH Q11a 评审 B-m3：换 UVW、再换四轴构型——说明里的地址范围与实轴顺序跟上（原来停在三轴）；换回 XYθ
    expect(pWiz->pressPlatformUi(QStringLiteral("uvw")), "uvw platform pressed");
    pump(100);
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("X1 / X2 / Y")), "note lists the X1X2Y axis order", pWiz->cyclicNoteText());
    expect(pWiz->setUvwLayoutUi(quartz::align::UvwLayout::X1X2Y1Y2), "four-axis layout picked");
    pump(100);
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("309")) && pWiz->cyclicNoteText().contains(QStringLiteral("330")),
           "note follows the four-axis blocks (300-309, 320-330)", pWiz->cyclicNoteText());
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("X1 / X2 / Y1 / Y2")), "note lists the four-axis order", pWiz->cyclicNoteText());
    expect(pWiz->pressPlatformUi(QStringLiteral("xyd")), "xyd platform pressed again");
    pump(100);
    expect(pWiz->cyclicNoteText().contains(QStringLiteral("307")), "note back to three axes", pWiz->cyclicNoteText());
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    // 20261014 ZJH ③ 两块重叠：第 1 步走不下去、原因说重叠；改回来又能走
    expect(pWiz->setCyclicUi(300, 305, qa::AsmWordFormat::I32k, qa::AsmWordOrder::HighFirst), "overlapping map typed");
    pump(100);
    expect(!pWiz->nextEnabled() && pWiz->problemText().contains(QStringLiteral("重叠")), "overlap blocks step 1", pWiz->problemText());
    expect(pWiz->setCyclicUi(300, 320, qa::AsmWordFormat::I32k, qa::AsmWordOrder::HighFirst), "map fixed");
    pump(100);
    expect(pWiz->nextEnabled(), "next enabled again", pWiz->problemText());
    expect(pRig->pWin->width() <= nW0, "window not widened", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q11a-wizard-cyclic.png"));
    }
    // 20261014 ZJH ④ 切 PLC：映射区藏；切回周期交换：映射还在
    expect(pWiz->pickMotionUi(QStringLiteral("plc")), "plc picked");
    pump(100);
    expect(!pWiz->cyclicBoxVisible(), "cyclic box hidden on plc");
    expect(pWiz->pickMotionUi(QStringLiteral("cyclic")), "cyclic picked again");
    pump(100);
    expect(pWiz->model().def().motion.cyclic.nOutBase == 300 && pWiz->model().def().motion.cyclic.eOrder == qa::AsmWordOrder::HighFirst, "map remembered");
    // 20261014 ZJH ⑤ 生成：方案里是周期交换与改过的映射
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.motion.eKind == qa::AsmMotionKind::Cyclic && dNew.motion.strChannel == QStringLiteral("PLC1"), "solution motion is cyclic on PLC1");
    expect(dNew.motion.cyclic.nOutBase == 300 && dNew.motion.cyclic.eFormat == qa::AsmWordFormat::I32k, "solution has the map");
    // 20261014 ZJH ⑥ 建好之后改一格（字序）：停手 0.8 s 生效、方案跟上（合并与「设置相同」都带映射）
    expect(pWiz->setCyclicUi(300, 320, qa::AsmWordFormat::I32k, qa::AsmWordOrder::LowFirst), "word order changed after generation");
    pump(1300);
    {
        qa::AssemblyDef dApplied;   // 20261014 ZJH 方案里生效的那份
        expect(qa::assemblyDefOf(*pRig->sol.station(QStringLiteral("装配2")), &dApplied, &strWhy) && dApplied.motion.cyclic.eOrder == qa::AsmWordOrder::LowFirst,
               "word order applied", strWhy);
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261014 ZJH Q11b-T4 场景 wizardplugin：运动输出选「运动插件」——通道框只列运动设备、说明行露出（设备与轴映射、motion.axisMap）；
// 换设备进草稿、说明跟上；切 PLC 说明藏、切回来设备还在；窗口不撑宽；生成：方案里是运动插件与选的设备
int scenarioWizardPlugin() {
    auto* pRig = new AsmUiRig();   // 20261014 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261014 ZJH 同 scenarioWizardCyclic 的口径，另给两台运动设备
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList{QStringLiteral("PLC1")}; };
    wh.fnTextChannels = [] { return QStringList{QStringLiteral("arm1")}; };
    wh.fnMotionDevices = [] { return QStringList{QStringLiteral("M1"), QStringLiteral("M2")}; };   // 20261014 ZJH 两台运动设备
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261014 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    const int nW0 = pRig->pWin->width();   // 20261014 ZJH 窗口实宽（说明行露出前）
    expect(!pWiz->pluginNoteVisible(), "plugin note hidden at first");
    // 20261014 ZJH ① 选运动插件：通道框列运动设备、说明行露出（设备、轴映射、在哪改）
    expect(pWiz->pickMotionUi(QStringLiteral("plugin")), "plugin picked", pWiz->messageText());
    pump(150);
    expect(pWiz->motionChannelItems() == QStringList{QStringLiteral("M1"), QStringLiteral("M2")}, "channel list is the motion devices",
           pWiz->motionChannelItems().join(QLatin1Char(',')));
    expect(pWiz->model().def().motion.eKind == qa::AsmMotionKind::Plugin && pWiz->model().def().motion.strDevice == QStringLiteral("M1"), "draft is plugin on M1");
    expect(pWiz->pluginNoteVisible(), "plugin note shown");
    expect(pWiz->pluginNoteText().contains(QStringLiteral("M1")) && pWiz->pluginNoteText().contains(QStringLiteral("motion.axisMap")), "note names the device and where to edit",
           pWiz->pluginNoteText());
    expect(pWiz->pluginNoteText().contains(QStringLiteral("X ← 轴 0")) && pWiz->pluginNoteText().contains(QStringLiteral("D ← 轴 2")), "note lists the axis map", pWiz->pluginNoteText());
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    // 20261014 ZJH ② 换设备：进草稿、说明跟上
    expect(pWiz->pickMotionChannelUi(QStringLiteral("M2")), "M2 picked");
    pump(100);
    expect(pWiz->model().def().motion.strDevice == QStringLiteral("M2"), "draft on M2");
    expect(pWiz->pluginNoteText().contains(QStringLiteral("M2")), "note follows the device", pWiz->pluginNoteText());
    expect(pRig->pWin->width() <= nW0, "window not widened", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q11b-wizard-plugin.png"));
    }
    // 20261014 ZJH ③ 切 PLC：说明藏；切回运动插件：设备还在
    expect(pWiz->pickMotionUi(QStringLiteral("plc")), "plc picked");
    pump(100);
    expect(!pWiz->pluginNoteVisible(), "plugin note hidden on plc");
    expect(pWiz->pickMotionUi(QStringLiteral("plugin")), "plugin picked again");
    pump(100);
    expect(pWiz->model().def().motion.strDevice == QStringLiteral("M2"), "device remembered");
    // 20261014 ZJH ④ 生成：方案里是运动插件与选的设备
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.motion.eKind == qa::AsmMotionKind::Plugin && dNew.motion.strDevice == QStringLiteral("M2"), "solution motion is the plugin on M2");
    return g_nFails == 0 ? 0 : 1;
}

int scenarioWizardRobotMotion() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261012 ZJH 同 scenarioWizardRobot 的口径，另给一条字读写通道、一条文本通道
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList{QStringLiteral("PLC1")}; };
    wh.fnTextChannels = [] { return QStringList{QStringLiteral("arm1")}; };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261012 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    const int nW0 = pRig->pWin->width();   // 20261012 ZJH 窗口实宽（协议区露出前）
    // 20261012 ZJH ① XYθ：机械手输出灰着、协议区藏
    expect(!pWiz->pickMotionUi(QStringLiteral("robot")), "robot output greyed on XYθ");
    expect(!pWiz->robotProtoVisible(), "protocol box hidden");
    // 20261012 ZJH ② 点「机械手」平台：能选；通道只列文本通道；协议区露出、缺省模板
    expect(pWiz->pressPlatformUi(QStringLiteral("robot")), "press robot platform");
    pump(150);
    expect(pWiz->pickMotionUi(QStringLiteral("robot")), "robot output picked", pWiz->messageText());
    pump(150);
    expect(pWiz->motionChannelItems() == QStringList{QStringLiteral("arm1")}, "channel list is the text channels", pWiz->motionChannelItems().join(QLatin1Char(',')));
    expect(pWiz->robotProtoVisible(), "protocol box shown");
    expect(pWiz->model().def().motion.strChannel == QStringLiteral("arm1"), "draft channel arm1");
    // 20261012 ZJH ③ 改模板与到位方式
    expect(pWiz->setRobotMoveUi(QStringLiteral("MOVEL {x};{y};{rz}")), "move template typed");
    expect(pWiz->setRobotWaitUi(false), "polling picked");
    pump(100);
    expect(pWiz->model().def().motion.robot.strMove == QStringLiteral("MOVEL {x};{y};{rz}") && !pWiz->model().def().motion.robot.bWaitDone, "draft has the protocol");
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    // 20261012 ZJH Q9a 评审 B-S1：没焦点的 Z 框、运动输出下拉不吃滚轮（原来滚过 Z 框就把发给真机械手的高度改掉，滚过下拉就换了运动输出）
    {
        if (QWidget* pFocus = QApplication::focusWidget()) pFocus->clearFocus();   // 20261012 ZJH 谁都没焦点
        const double dZ0 = pWiz->model().def().motion.robot.dZ;                    // 20261012 ZJH 滚之前
        wheelOnce(pWiz->robotZSpin(), -120);
        wheelOnce(pWiz->motionCombo(), 120);
        pump(100);
        expect(pWiz->model().def().motion.robot.dZ == dZ0 && pWiz->robotZSpin()->value() == dZ0, "the wheel over the unfocused Z box changes nothing",
               QString::number(pWiz->robotZSpin()->value()));
        expect(pWiz->model().motionId() == QStringLiteral("robot"), "the wheel over the unfocused motion combo changes nothing", pWiz->model().motionId());
    }
    expect(pRig->pWin->width() <= nW0, "window not widened", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261012 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9a-wizard-robot-motion.png"));
    }
    // 20261012 ZJH ④ 切到 PLC：通道换成字读写通道、协议区藏；切回机械手：通道回 arm1、协议还在
    expect(pWiz->pickMotionUi(QStringLiteral("plc")), "plc picked");
    pump(100);
    expect(pWiz->motionChannelItems() == QStringList{QStringLiteral("PLC1")}, "channel list is the word channels", pWiz->motionChannelItems().join(QLatin1Char(',')));
    expect(!pWiz->robotProtoVisible(), "protocol box hidden on plc");
    expect(pWiz->pickMotionUi(QStringLiteral("robot")), "robot picked again");
    pump(100);
    expect(pWiz->model().def().motion.strChannel == QStringLiteral("arm1") && pWiz->model().def().motion.robot.strMove == QStringLiteral("MOVEL {x};{y};{rz}"),
           "channel and protocol back", pWiz->model().def().motion.robot.strMove);
    // 20261012 ZJH ⑤ 生成：方案里是 robot 运动输出（通道、模板、到位方式带回）
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.motion.eKind == qa::AsmMotionKind::Robot && dNew.motion.strChannel == QStringLiteral("arm1"), "solution motion is robot on arm1");
    expect(dNew.motion.robot.strMove == QStringLiteral("MOVEL {x};{y};{rz}") && !dNew.motion.robot.bWaitDone, "solution has the protocol");
    // 20261012 ZJH Q9a 评审 B-I1：建过之后改一项（到位方式）→ 停手 0.8 s 生效、读回；这期间 MOVE 框里正敲着字（没回车）：读回不冲掉，模型也不变
    expect(pWiz->setRobotWaitUi(true), "arrival mode changed after generation");
    QLineEdit* pMove = pWiz->robotMoveEdit();   // 20261012 ZJH MOVE 模板框
    expect(giveFocus(pRig->pWin.get(), pMove), "move box has the focus");
    typeIntoLine(pMove, QStringLiteral(";HALF"));
    const QString strTyped = pMove->text();     // 20261012 ZJH 敲到一半的字
    pump(1300);                                 // 20261012 ZJH 停手生效 + 读回
    {
        qa::AssemblyDef dApplied;   // 20261012 ZJH 方案里生效的那份
        expect(qa::assemblyDefOf(*pRig->sol.station(QStringLiteral("装配2")), &dApplied, &strWhy) && dApplied.motion.robot.bWaitDone, "arrival mode applied", strWhy);
    }
    expect(pMove->text() == strTyped, "the template being typed survives the readback", pMove->text());
    expect(pWiz->model().def().motion.robot.strMove == QStringLiteral("MOVEL {x};{y};{rz}"), "model unchanged until Return", pWiz->model().def().motion.robot.strMove);
    // 20261012 ZJH 数值框同理：Z 框敲 12 没回车，另一项生效读回之后框里还是 12
    expect(pWiz->setRobotWaitUi(false), "arrival mode changed again");
    expect(giveFocus(pRig->pWin.get(), pWiz->robotZSpin()), "Z box has the focus");
    typeIntoSpin(pWiz->robotZSpin(), QStringLiteral("12"), false);
    pump(1300);
    expect(pWiz->robotZSpin()->cleanText() == QStringLiteral("12"), "the number being typed survives the readback", pWiz->robotZSpin()->cleanText());
    typeIntoSpin(pWiz->robotZSpin(), QString(), true);   // 20261012 ZJH 回车提交（字还是 12）
    pump(100);
    expect(pWiz->model().def().motion.robot.dZ == 12.0, "Z committed after Return", QString::number(pWiz->model().def().motion.robot.dZ));
    // 20261012 ZJH ⑥ 换回 XYθ：运动输出回仿真、协议区藏
    expect(pWiz->pressPlatformUi(QStringLiteral("xyd")), "press xyd");
    pump(150);
    expect(pWiz->model().motionId() == QStringLiteral("sim"), "motion back to sim", pWiz->model().motionId());
    expect(!pWiz->robotProtoVisible(), "protocol box hidden again");
    return g_nFails == 0 ? 0 : 1;
}


// 20261012 ZJH Q9a-T4 场景 wizardrobotreq：触发「机器人请求」——通道下拉只列文本通道、口径说明露出；再选机械手运动输出时自动避开请求那条；
// 硬选同一条第 1 步走不下去并说「同一条」；切 PLC 通道换成字读写、说明藏；窗口不撑宽；生成：方案里两条各管各的
int scenarioWizardRobotReq() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261012 ZJH 同 scenarioWizardRobotMotion 的口径：一条字读写通道、两条文本通道
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList{QStringLiteral("PLC1")}; };
    wh.fnTextChannels = [] { return QStringList{QStringLiteral("arm1"), QStringLiteral("arm2")}; };
    wh.fnIoDevices = [] { return QStringList{QStringLiteral("IO1")}; };   // 20261013 ZJH Q10a-T6 硬触发同步的候选
    wh.fnIoOutputCounts = [] { return QHash<QString, int>{{QStringLiteral("IO1"), 4}}; };   // 20261014 ZJH Q10a 评审 B-S1：IO1 有 4 路输出
    // 20261014 ZJH Q10c-T4 方案里两条采集序列：「双曝光」可用、「坏」有问题
    wh.fnAcqSequences = [] { return QMap<QString, QStringList>{{QStringLiteral("双曝光"), {}}, {QStringLiteral("坏"), {QStringLiteral("相机「CamX」不在方案里")}}}; };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    const int nW0 = pRig->pWin->width();   // 20261012 ZJH 窗口实宽（说明露出前）
    // 20261012 ZJH ① 触发选机器人请求：通道只列文本通道、取第一条、说明露出
    expect(pWiz->pickTriggerUi(QStringLiteral("robot")), "robot request picked", pWiz->messageText());
    pump(100);
    expect(pWiz->triggerChannelItems() == QStringList{QStringLiteral("arm1"), QStringLiteral("arm2")}, "trigger channels are the text channels",
           pWiz->triggerChannelItems().join(QLatin1Char(',')));
    expect(pWiz->model().def().robotReq.bEnabled && pWiz->model().def().robotReq.strChannel == QStringLiteral("arm1"), "draft robot request on arm1");
    expect(pWiz->robotReqNoteVisible(), "request note shown");
    // 20261013 ZJH Q10a-T6 相机同步一行：方案里有 IO 设备时能选硬触发同步，露出设备 / 线号 / 脉宽，草稿跟上；切回软触发三格藏起；窗口不撑宽
    // 20261014 ZJH Q10c-T4 采集序列一行：「坏」灰着；拍目标选「双曝光」草稿跟上、汇总点名；用着序列时切硬触发同步被拒；改回基本
    expect(pWiz->acqRowEnabled(), "acq row enabled under soft trigger");
    expect(!pWiz->pickAcqUi(qa::AsmShot::Target, QStringLiteral("坏")), "broken sequence greyed");
    expect(pWiz->pickAcqUi(qa::AsmShot::Target, QStringLiteral("双曝光")), "sequence picked for target", pWiz->messageText());
    pump(100);
    expect(pWiz->model().def().acqSequenceOf(qa::AsmShot::Target) == QStringLiteral("双曝光"), "draft target uses the sequence");
    expect(pWiz->acqNoteText().contains(QStringLiteral("双曝光")), "acq note names the sequence", pWiz->acqNoteText());
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH Q10c-T5 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pRig->pWin->grab().save(strShotDir + QStringLiteral("/q10c-wizard-acq.png"));   // 20261014 ZJH 向导第 1 步：拍目标用「双曝光」
        }
    }
    expect(!pWiz->pickSyncUi(QStringLiteral("io")), "hardware sync refused while a sequence is used");
    expect(pWiz->pickAcqUi(qa::AsmShot::Target, QString()), "target back to basic", pWiz->messageText());
    pump(100);
    expect(pWiz->model().def().mapAcqSequences.isEmpty(), "draft has no sequence");
    expect(pRig->pWin->width() == nW0, "window not widened by the acq row", QString::number(pRig->pWin->width()));
    expect(!pWiz->syncFieldsVisible(), "sync fields hidden for soft trigger");
    expect(pWiz->pickSyncUi(QStringLiteral("io")), "hardware sync picked", pWiz->messageText());
    pump(100);
    expect(pWiz->syncFieldsVisible(), "sync fields shown");
    expect(!pWiz->acqRowEnabled(), "acq row greyed under hardware sync");   // 20261014 ZJH Q10c-T4（裁定 Q10c-R7）
    // 20261014 ZJH Q10a 评审 B-S1：线号框收到「路数 − 1」——敲 9 落成 3（不让越界的线号进草稿）
    expect(pWiz->setSyncFieldsUi(QStringLiteral("IO1"), 9, 7), "sync fields set beyond the outputs");
    pump(100);
    expect(pWiz->model().def().sync.nLine == 3, "line clamped to the last output", QString::number(pWiz->model().def().sync.nLine));
    expect(pWiz->setSyncFieldsUi(QStringLiteral("IO1"), 3, 7), "sync fields set");
    pump(100);
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261013 ZJH Q10a-T7 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pRig->pWin->grab().save(strShotDir + QStringLiteral("/q10a-wizard-camera-sync.png"));   // 20261013 ZJH 向导第 1 步：相机同步 = IO 硬触发同步
        }
    }
    expect(pWiz->model().def().sync.bIo && pWiz->model().def().sync.strDevice == QStringLiteral("IO1") && pWiz->model().def().sync.nLine == 3
               && pWiz->model().def().sync.nPulseMs == 7,
           "draft sync follows the fields");
    expect(pRig->pWin->width() == nW0, "window not widened by the sync fields", QString::number(pRig->pWin->width()));
    expect(pWiz->pickSyncUi(QStringLiteral("soft")), "back to soft");
    pump(100);
    expect(!pWiz->syncFieldsVisible() && !pWiz->model().def().sync.bIo, "soft: fields hidden, sync off");
    // 20261013 ZJH Q9c 评审 B-M1：说明列到 1–8（PICKTEACH / PICK）与 9 / GRIP，写明拾取的 x / y / rz 是抓取位姿
    expect(pWiz->robotReqNoteText().contains(QStringLiteral("PICK")) && pWiz->robotReqNoteText().contains(QStringLiteral("GRIP"))
               && pWiz->robotReqNoteText().contains(QStringLiteral("抓取位姿")),
           "request note covers pick and record grip", pWiz->robotReqNoteText());
    // 20261012 ZJH ② 机械手平台 + 机械手运动输出：通道自动避开请求那条（arm2）
    expect(pWiz->pressPlatformUi(QStringLiteral("robot")), "press robot platform");
    pump(100);
    expect(pWiz->pickMotionUi(QStringLiteral("robot")), "robot motion picked", pWiz->messageText());
    pump(100);
    expect(pWiz->model().def().motion.strChannel == QStringLiteral("arm2"), "motion avoided the request channel", pWiz->model().def().motion.strChannel);
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    // 20261012 ZJH ③ 硬选同一条：第 1 步走不下去、原因说同一条；换回来就好
    expect(pWiz->pickMotionChannelUi(QStringLiteral("arm1")), "motion channel arm1 picked");
    pump(150);
    expect(!pWiz->nextEnabled() && pWiz->problemText().contains(QStringLiteral("同一条")), "same channel blocks step 1", pWiz->problemText());
    expect(pWiz->pickMotionChannelUi(QStringLiteral("arm2")), "motion channel arm2 picked");
    pump(150);
    expect(pWiz->nextEnabled(), "next enabled again", pWiz->problemText());
    expect(pRig->pWin->width() <= nW0, "window not widened", QString::number(pRig->pWin->width()));
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261012 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9a-wizard-robot-request.png"));
    }
    // 20261012 ZJH ④ 切 PLC：通道换成字读写、说明藏；趁请求关着把运动换到 arm1；再切回机器人请求：自动避开运动那条，落在 arm2
    expect(pWiz->pickTriggerUi(QStringLiteral("plc")), "plc picked");
    pump(100);
    expect(pWiz->triggerChannelItems() == QStringList{QStringLiteral("PLC1")}, "trigger channels are the word channels", pWiz->triggerChannelItems().join(QLatin1Char(',')));
    expect(!pWiz->robotReqNoteVisible(), "request note hidden on plc");
    expect(pWiz->pickMotionChannelUi(QStringLiteral("arm1")), "motion moved to arm1 while the request is off");
    pump(100);
    expect(pWiz->pickTriggerUi(QStringLiteral("robot")), "robot request picked again");
    pump(100);
    expect(pWiz->model().def().robotReq.strChannel == QStringLiteral("arm2"), "request avoided the motion channel", pWiz->model().def().robotReq.strChannel);
    // 20261012 ZJH ⑤ 生成：方案里请求 arm2、运动 arm1
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.robotReq.bEnabled && dNew.robotReq.strChannel == QStringLiteral("arm2") && dNew.motion.strChannel == QStringLiteral("arm1"),
           "solution has the request on arm2 and the motion on arm1");
    return g_nFails == 0 ? 0 : 1;
}

// 20261018 ZJH Q13e-T5 场景 wizardio：触发「数字 I/O」——通道下拉只列 IO 设备、线号一行露出（缺省输入 0 → 全流程、忙 1 完成 2 OK 3 NG 4）；
// 改线号整行进草稿、撞号被拒且草稿不动；切回手动行与下拉都藏；窗口实宽不变；再切回来线号还在；生成之后方案里有 io 段
int scenarioWizardIo() {
    auto* pRig = new AsmUiRig();   // 20261018 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261018 ZJH 同 scenarioWizardRobotReq 的口径：一条字读写通道、一台 IO 设备（8 路输出）
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList{QStringLiteral("PLC1")}; };
    wh.fnTextChannels = [] { return QStringList(); };
    wh.fnIoDevices = [] { return QStringList{QStringLiteral("IO1")}; };
    wh.fnIoOutputCounts = [] { return QHash<QString, int>{{QStringLiteral("IO1"), 8}}; };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    const int nW0 = pRig->pWin->width();   // 20261018 ZJH 窗口实宽（一行露出前）
    expect(!pWiz->ioLinesVisible(), "io row hidden before picking io");
    // 20261018 ZJH ① 选数字 I/O：下拉只列 IO 设备、行露出、草稿缺省
    expect(pWiz->pickTriggerUi(QStringLiteral("io")), "io picked", pWiz->messageText());
    pump(100);
    expect(pWiz->triggerChannelItems() == QStringList{QStringLiteral("IO1")}, "trigger channels are the io devices", pWiz->triggerChannelItems().join(QLatin1Char(',')));
    expect(pWiz->ioLinesVisible(), "io row shown");
    {
        const qa::AsmIoDef& io = pWiz->model().def().io;
        expect(io.bEnabled && io.strDevice == QStringLiteral("IO1") && io.vecActions.size() == 1 && io.vecActions[0].nLine == 0
                   && io.vecActions[0].nAction == static_cast<int>(qa::AsmAction::Full) && io.nBusy == 1 && io.nDone == 2 && io.nOk == 3 && io.nNg == 4,
               "draft io defaults");
    }
    expect(pRig->pWin->width() == nW0, "window not widened by the io row", QString::number(pRig->pWin->width()));
    // 20261018 ZJH ② 改一整行：计算在输入 6，忙 5 完成 6、OK 不接、NG 7
    expect(pWiz->setIoLinesUi(6, static_cast<int>(qa::AsmAction::Compute), 5, 6, -1, 7), "io row set", pWiz->messageText());
    pump(100);
    // 20261018 ZJH ③ 撞号（忙与完成同一根）：被拒、草稿不动、显示回到草稿
    expect(!pWiz->setIoLinesUi(6, static_cast<int>(qa::AsmAction::Compute), 5, 5, -1, 7), "duplicate output refused");
    pump(100);
    expect(pWiz->model().def().io.nDone == 6, "draft unchanged after the refusal", QString::number(pWiz->model().def().io.nDone));
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261018 ZJH 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pRig->pWin->grab().save(strShotDir + QStringLiteral("/q13e-wizard-io.png"));   // 20261018 ZJH 向导第 1 步：触发来源 = 数字 I/O
        }
    }
    expect(pWiz->nextEnabled(), "next enabled with io", pWiz->problemText());
    // 20261018 ZJH ④ 切回手动：行与下拉都藏；窗口宽不变；再切回来线号还在
    expect(pWiz->pickTriggerUi(QStringLiteral("manual")), "manual picked");
    pump(100);
    expect(!pWiz->ioLinesVisible() && pWiz->triggerChannelItems().isEmpty(), "io row and channel combo hidden on manual");
    expect(!pWiz->model().def().io.bEnabled, "draft io off");
    expect(pRig->pWin->width() == nW0, "window not widened after switching", QString::number(pRig->pWin->width()));
    expect(pWiz->pickTriggerUi(QStringLiteral("io")), "io picked again");
    pump(100);
    expect(pWiz->model().def().io.vecActions.value(0).nLine == 6 && pWiz->model().def().io.nDone == 6, "lines kept in memory");
    // 20261018 ZJH ⑤ 生成：方案里有 io 段
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.io.bEnabled && dNew.io.strDevice == QStringLiteral("IO1") && dNew.io.vecActions.value(0).nLine == 6 && dNew.io.nNg == 7 && !dNew.plc.bEnabled,
           "solution has the io trigger");
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q9a-T4 场景 boardrobot：阶段板「机器人」按钮——没有机械手链路时灰、悬停说原因；有链路时亮、悬停是链路一句话、点一下写进提示行
int scenarioBoardRobot() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    qa::AssemblyDef def;
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &def, nullptr), "def readable");
    auto* pBoard = new AsmStageBoard();   // 20261012 ZJH 故意不释放
    pBoard->setHooks(pRig->asmHooks);
    pBoard->setStation(kAsm, def);
    pBoard->resize(1200, 700);
    pBoard->show();
    pump(500);
    expect(!pBoard->robotButton()->isEnabled(), "robot button greyed without a robot link");
    expect(pBoard->robotButton()->toolTip().contains(QStringLiteral("没有机械手链路")), "tooltip says why", pBoard->robotButton()->toolTip());
    AssemblyHooks h = pRig->asmHooks;   // 20261012 ZJH 状态里带上机械手链路
    const auto fnOrig = h.fnStatus;
    const QString strLink = QStringLiteral("机械手运动：文本通道 arm1 已连\n机器人请求：文本通道 arm2 已连；最近一次 10:00:00 REQ 5 → OK 5");
    h.fnStatus = [fnOrig, strLink](const QString& strSt) {
        AsmStatusView v = fnOrig ? fnOrig(strSt) : AsmStatusView();
        v.bRobotLink = true;
        v.strRobotLink = strLink;
        return v;
    };
    pBoard->setHooks(h);
    pump(500);
    expect(pBoard->robotButton()->isEnabled(), "robot button lit with a robot link");
    expect(pBoard->robotButton()->toolTip() == strLink, "tooltip is the link text", pBoard->robotButton()->toolTip());
    pBoard->robotButton()->click();
    pump(50);
    expect(pBoard->hintText().contains(QStringLiteral("arm1")) && pBoard->hintText().contains(QStringLiteral("arm2")) && !pBoard->hintText().contains(QLatin1Char('\n')),
           "click writes the link into the hint line", pBoard->hintText());
    // 20261012 ZJH Q9a 评审 B-I2：方案里配了机械手链路、可还没装配上（状态里没有链路）——灰着，悬停说「还没装配上」并点名通道，不说「没开」
    qa::AssemblyDef defRobot = def;   // 20261012 ZJH 运动输出走机械手的定义
    defRobot.stage.eKind = quartz::align::StageKind::Robot;
    defRobot.platform.sign = quartz::align::AxisSign{1, 1, 1};
    defRobot.motion.eKind = qa::AsmMotionKind::Robot;
    defRobot.motion.strChannel = QStringLiteral("arm1");
    pBoard->setHooks(pRig->asmHooks);   // 20261012 ZJH 状态里没有链路
    pBoard->setStation(kAsm, defRobot);
    pump(500);
    expect(!pBoard->robotButton()->isEnabled(), "robot button greyed while not assembled");
    expect(pBoard->robotButton()->toolTip().contains(QStringLiteral("还没装配上")) && pBoard->robotButton()->toolTip().contains(QStringLiteral("arm1"))
               && !pBoard->robotButton()->toolTip().contains(QStringLiteral("没有机械手链路")),
           "tooltip says the link is configured but not assembled", pBoard->robotButton()->toolTip());
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q9a 评审 B-M1 / B-M12 场景 wizardrobotchan：三条文本通道——请求 arm1、机械手运动选 arm3，绕 PLC 一圈回来还是 arm3
//（原来 PLC 与机械手共用通道字段，回来时落到第一条能用的 arm2）；换请求通道的用例口子按当前来源核
int scenarioWizardRobotChan() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261012 ZJH 同 scenarioWizardRobotReq 的口径：一条字读写通道、三条文本通道（只用第 1 步，不建工位）
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList{QStringLiteral("PLC1")}; };
    wh.fnTextChannels = [] { return QStringList{QStringLiteral("arm1"), QStringLiteral("arm2"), QStringLiteral("arm3")}; };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    expect(pWiz->pickTriggerUi(QStringLiteral("robot")), "robot request picked", pWiz->messageText());
    expect(pWiz->pressPlatformUi(QStringLiteral("robot")), "press robot platform");
    expect(pWiz->pickMotionUi(QStringLiteral("robot")), "robot motion picked", pWiz->messageText());
    pump(100);
    expect(pWiz->model().def().motion.strChannel == QStringLiteral("arm2"), "motion avoided the request channel", pWiz->model().def().motion.strChannel);
    expect(pWiz->pickMotionChannelUi(QStringLiteral("arm3")), "motion channel arm3 picked");
    expect(pWiz->pickMotionUi(QStringLiteral("plc")), "plc picked");
    pump(100);
    expect(pWiz->model().def().motion.strChannel == QStringLiteral("PLC1"), "plc channel", pWiz->model().def().motion.strChannel);
    expect(pWiz->pickMotionUi(QStringLiteral("robot")), "robot picked again");
    pump(100);
    expect(pWiz->model().def().motion.strChannel == QStringLiteral("arm3"), "the robot motion channel came back", pWiz->model().def().motion.strChannel);
    // 20261012 ZJH 换请求通道：用例口子按当前来源（机器人请求）核那一个字段
    expect(pWiz->pickTriggerChannelUi(QStringLiteral("arm2")), "request channel arm2 picked");
    expect(pWiz->model().def().robotReq.strChannel == QStringLiteral("arm2"), "draft request on arm2", pWiz->model().def().robotReq.strChannel);
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    return g_nFails == 0 ? 0 : 1;
}


// 20261011 ZJH Q4-T6 向导第 1 步选运控平台：UVW 参数区露出、轴向按钮藏起；换构型连接点回缺省；改一根轴的连接点；建出来方案里是 UVW；
// θXY 的轴向按钮第三根叫 θ；窗口不撑宽
int scenarioWizardUvw() {
    auto* pRig = new AsmUiRig();   // 20261011 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261011 ZJH 只接第 1 步建工位要用的钩子（同 scenarioWizard 的口径）
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261011 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    // 20261011 ZJH ① 缺省 XYθ：轴向按钮 X / Y / D，UVW 参数区藏着
    expect(!pWiz->uvwBoxVisible(), "UVW box hidden for XYθ");
    expect(pWiz->signButtonText(2).startsWith(QStringLiteral("D")), "third sign button is D", pWiz->signButtonText(2));
    // 20261011 ZJH ② 点「UVW 模组」：参数区露、轴向按钮藏；构型换 XY1Y2（连接点回缺省）；改 Y1 的连接点
    expect(pWiz->pressPlatformUi(QStringLiteral("uvw")), "press UVW");
    pump(200);
    expect(pWiz->uvwBoxVisible(), "UVW box shown");
    expect(!pWiz->uvwSpinsTrackKeys(), "UVW spin boxes take effect on Enter / focus-out, not on every key");   // 20261012 ZJH Q4 评审 B-7
    expect(pWiz->signButtonText(0).isEmpty(), "sign buttons hidden for UVW");
    expect(pWiz->setUvwLayoutUi(quartz::align::UvwLayout::XY1Y2), "layout XY1Y2");
    pump(100);
    expect(pWiz->model().def().stage.uvw.arrAxis[0].vLink.dX == 70.0, "links reset to the XY1Y2 defaults");
    expect(pWiz->setUvwAxisUi(1, -80.0, 79.0), "edit Y1 link");
    pump(200);
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261011 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q4-wizard-uvw.png"));
    }
    // 20261011 ZJH ③ 生成：方案里的定义是 UVW XY1Y2、Y1 连接点是改过的、逻辑轴向 +1
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew != nullptr, "station created");
    if (!pNew) return 1;
    qa::AssemblyDef dNew;
    QString strWhy;
    expect(qa::assemblyDefOf(*pNew, &dNew, &strWhy), "def readable", strWhy);
    expect(dNew.stage.eKind == quartz::align::StageKind::Uvw && dNew.stage.uvw.eLayout == quartz::align::UvwLayout::XY1Y2, "solution has UVW XY1Y2");
    expect(dNew.stage.uvw.arrAxis[1].vLink.dX == -80.0, "edited link saved", QString::number(dNew.stage.uvw.arrAxis[1].vLink.dX));
    expect(dNew.platform.sign.nY == 1 && dNew.platform.sign.nD == 1, "logical signs +1");
    // 20261011 ZJH ④ 回第 1 步换 θXY：轴向按钮第三根叫 θ，参数区藏；停手生效后方案里是 θXY
    expect(pWiz->pressStep(1), "back to step 1");
    pump(200);
    expect(pWiz->pressPlatformUi(QStringLiteral("dxy")), "press θXY");
    pump(200);
    expect(!pWiz->uvwBoxVisible(), "UVW box hidden for θXY");
    expect(pWiz->signButtonText(2).startsWith(QStringLiteral("θ")), "third sign button is θ", pWiz->signButtonText(2));
    pump(1500);   // 20261011 ZJH 停手 0.8 s 生效
    pNew = pRig->sol.station(QStringLiteral("装配2"));
    expect(pNew && qa::assemblyDefOf(*pNew, &dNew, &strWhy) && dNew.stage.eKind == quartz::align::StageKind::Dxy, "solution switched to θXY");
    expect(pWiz->messageText().contains(QStringLiteral("重标")), "platform changed after creation: hint to redo calibration", pWiz->messageText());   // 20261012 ZJH Q4 评审 B-12
    expect(pWiz->pressPlatformUi(QStringLiteral("robot")) && pWiz->robotBoxVisible(), "robot selectable since Q9a, its box shown");   // 20261012 ZJH Q9a-T1：原来灰着（Q9）
    pump(200);
    expect(pRig->pWin->width() <= 1600, "window not widened", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q4 评审 B-1 场景 dash4：看板控件按实轴根数摆运动输出——四轴 UVW 第 4 行（Y2）也列；XYθ 照旧三行
int scenarioDash4() {
    qa::AssemblyDef def;   // 20261012 ZJH 四轴 UVW、仿真
    def.stage.eKind = quartz::align::StageKind::Uvw;
    def.stage.uvw = quartz::align::uvwDefaultParam(quartz::align::UvwLayout::X1X2Y1Y2);
    def.platform.sign = quartz::align::AxisSign{1, 1, 1};
    def.motion.eKind = qa::AsmMotionKind::Sim;
    AsmStatusView v;   // 20261012 ZJH 算过、拍过照（有 Mark = 当前轴位有效）
    v.vars.bHasOutput = true;
    v.vars.axisOutput = quartz::align::Axis3{1.2, -0.7, 0.3};
    v.vars.axisCurrent = quartz::align::Axis3{1.1, -0.75, 0.1};
    v.vars.mapTargets.insert(1, qa::AsmMark());
    AssemblyHooks hooks;   // 20261012 ZJH 只接状态
    v.nTraceRev = 1;       // 20261013 ZJH Q10a-T6 追踪有一条（看板据此取追踪）
    hooks.fnStatus = [v](const QString&) { return v; };
    hooks.fnTrace = [](const QString&) {   // 20261013 ZJH Q10a-T6 一条拍目标：两台相机，出帧 12 / 15 ms
        qa::AsmTraceEntry e;
        qa::AsmTraceNode n;
        n.strNode = qa::trunk::kCapTarget;
        n.nStartUs = 0;   // 20261014 ZJH Q10a 评审 B-I5：跑过的拍照节点才算
        n.vecSub.push_back(qa::AsmTraceSub{0, QStringLiteral("目标1"), 100, 12000, true, QString()});
        n.vecSub.push_back(qa::AsmTraceSub{0, QStringLiteral("目标2"), 100, 15000, true, QString()});
        e.vecNodes.push_back(n);
        return QVector<qa::AsmTraceEntry>{e};
    };
    auto* pDash = new AsmDashboard();   // 20261012 ZJH 故意不释放（_Exit 退出）
    pDash->setHooks(hooks);
    pDash->setStation(QStringLiteral("装配1"), def);
    pDash->resize(420, 1000);
    pDash->show();
    pump(200);
    pDash->refreshNow();
    pump(100);
    const QStringList lst = pDash->motionTexts();
    expect(lst.size() == 4, "four motion rows for X1X2Y1Y2", lst.join(QLatin1Char('|')));
    expect(pDash->shotText().contains(QStringLiteral("拍照 2 个位置")) && pDash->shotText().contains(QStringLiteral("最慢出帧 15.0 ms")),
           "dashboard shot line", pDash->shotText());   // 20261013 ZJH Q10a-T6
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261013 ZJH Q10a-T7 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pDash->grab().save(strShotDir + QStringLiteral("/q10a-dashboard-shot.png"));   // 20261013 ZJH 看板：拍照一行
        }
    }
    expect(lst.size() == 4 && lst.at(3).startsWith(QStringLiteral("Y2")), "fourth row is Y2", lst.join(QLatin1Char('|')));
    qa::AssemblyDef dx = def;   // 20261012 ZJH XYθ：三行
    dx.stage = quartz::align::StageParam{};
    dx.platform.sign = quartz::align::AxisSign{};
    pDash->setStation(QStringLiteral("装配1"), dx);
    pDash->refreshNow();
    pump(100);
    const QStringList lst3 = pDash->motionTexts();
    expect(lst3.size() == 3, "three motion rows for XYθ", lst3.join(QLatin1Char('|')));
    // 20261013 ZJH Q9c 评审 B-M4：引导量那一段的标题按模板（只拾取时下面是料偏差）
    expect(pDash->guidanceTitle().contains(QStringLiteral("产品偏差 P")), "guidance title for guide", pDash->guidanceTitle());
    qa::AssemblyDef dPick = dx;
    dPick.strTemplate = qa::kAsmTemplatePick;
    pDash->setStation(QStringLiteral("装配1"), dPick);
    expect(pDash->guidanceTitle().contains(QStringLiteral("料偏差")), "guidance title for pick only", pDash->guidanceTitle());
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q5 评审 B-11（待核）场景 previewwidth：检测工位调机态（MERLIC 两栏：工作区占 12 列网格的 6 列，预览条住在工作区里），
// 预览条摆出两种最宽的标题行，量运行画面中央的最小宽度——超过台架 1600，无边框全屏的主窗口就会被撑宽、不缩回（memory）：
// ① 本地结果态的切换器（底图 / 输入 / 输出 + 输出下拉）+ 像素读数 + 缩放 + ROI + 取样 / 调优；
// ② 同时在框 rect2（五个数值框 + 完成 / 取消；本地结果态下框选只把切换器置灰）
int scenarioPreviewWidth() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strCal = pRig->pEditor->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);
    pump(200);
    expect(!strCal.isEmpty(), "caliper inserted", strWhy);
    auto* pStrip = qobject_cast<PreviewStrip*>(pRig->pEditor->previewWidget());
    expect(pStrip != nullptr && pStrip->isVisible(), "the editor's preview strip is on screen");
    if (!pStrip) return 1;
    // 20261012 ZJH 中央最小宽度（等布局请求处理完再量）
    auto fnCentral = [pRig] {
        pump(150);
        QWidget* pC = pRig->pWin->centralWidget();
        return pC ? pC->minimumSizeHint().width() : -1;
    };
    const int nBase = fnCentral();   // 20261012 ZJH 摆之前
    // 20261012 ZJH ① 本地结果态：切换器（输入 + 两张输出）、取样 / 调优可用
    pStrip->setImageViews(QStringLiteral("预处理.image"), {QStringLiteral("输出图"), QStringLiteral("区域图")});
    pStrip->setTouchState(true, false, QString());
    const int nSwitcher = fnCentral();
    // 20261012 ZJH ② 同时在框 rect2：完成 / 取消、五个数值框，切换器置灰
    pStrip->setImageViewsEnabled(false);
    pStrip->setRoiButtonsVisible(true);
    pStrip->setRoiToolEditing(QStringLiteral("measureRoi"));
    pStrip->setRoiFields(QStringLiteral("rect2"), QVariantMap{{QStringLiteral("row"), 1234.5}, {QStringLiteral("col"), 2345.5}, {QStringLiteral("phi"), 0.5},
                                                              {QStringLiteral("len1"), 345.5}, {QStringLiteral("len2"), 45.5}});
    const int nEditing = fnCentral();
    // 20261012 ZJH 框选收尾：回到 ①
    pStrip->setRoiButtonsVisible(false);
    pStrip->clearRoiFields();
    pStrip->setImageViewsEnabled(true);
    const int nAfter = fnCentral();
    std::printf("info central base=%d switcher=%d editing=%d after=%d win=%d\n", nBase, nSwitcher, nEditing, nAfter, pRig->pWin->width());
    expect(nSwitcher <= 1600, "the switcher title row keeps the central minimum within 1600", QString::number(nSwitcher));
    expect(nEditing <= 1600, "box editing keeps the central minimum within 1600", QString::number(nEditing));
    expect(nAfter <= 1600, "after box editing the central minimum is back within 1600", QString::number(nAfter));
    expect(pRig->pWin->width() <= 1600, "window not widened", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q9b-T3 场景 wizardcalibpoint：第 1 步把第 5 行改成相机2 的标定点（点号框灰掉、点号 0；换回对象又能改、点号回 1）、对象2 挪到相机1（相机2 只拍目标）；
// 生成之后第 3 步：相机2 有标定点能标、基准位列写「当前位姿」；编辑区选相机2、勾单独基准位、填数 → 草稿里标定点带上基准位；
// 「读当前」：钩子读到 → 写进三个数；钩子读不到 → 说原因、不改；取消勾选回共用当前位姿；停手生效后方案里有；窗口不撑宽
int scenarioWizardCalibPoint() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    static bool s_bPoseOk = true;   // 20261012 ZJH 「读当前」成不成（钩子按它答）
    static quint64 s_nFired = 0;     // 20261013 ZJH Q9b 评审 B-S1：发出去的动作 6 的请求号（0 = 还没发）
    static bool s_bApplyFails = false;   // 20261013 ZJH 改设置被拒（模拟动作进行中以外的拒绝）
    static bool s_bLineUp = true;        // 20261013 ZJH 产线在跑
    static bool s_bCursorBusy = false;   // 20261013 ZJH 读当前位姿时是不是忙光标
    static qa::AssemblyDef s_defAtFire;   // 20261013 ZJH 发动作 6 那一刻方案里的定义
    AsmWizardHooks wh;   // 20261012 ZJH 同 scenarioWizardUvw 的口径，另给读当前位姿
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        if (s_bApplyFails) {   // 20261013 ZJH Q9b 评审 B-S1：生效不了
            if (pErr) *pErr = QStringLiteral("fake: rejected");
            return false;
        }
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    // 20261013 ZJH Q9b 评审 B-S1 / B-M1：产线在跑（「读当前」与「全部开始」才亮）；发出去的动作 6 下一拍就算完成
    wh.fnStatus = [](const QString&) {
        AsmStatusView v;
        v.bHasRuntime = true;
        v.bLineRunning = s_bLineUp;
        v.last.nReqId = s_nFired;
        v.last.bOk = true;
        return v;
    };
    wh.fnFire = [r](const QString& strName, qa::AsmAction eAction, quint64* pReq, QString*) {
        if (eAction == qa::AsmAction::Calibrate) {   // 20261013 ZJH 记下这一刻方案里的定义
            const qv::StationDef* pSt = r->sol.station(strName);
            if (pSt) qa::assemblyDefOf(*pSt, &s_defAtFire, nullptr);
        }
        s_nFired += 1;
        if (pReq) *pReq = s_nFired;
        return true;
    };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    wh.fnCurrentPose = [](const QString&, quartz::align::Axis3* pOut, QString* pErr) {
        // 20261013 ZJH Q9b 评审 B-M1：一问一答卡界面——这期间要是忙光标
        s_bCursorBusy = QApplication::overrideCursor() != nullptr && QApplication::overrideCursor()->shape() == Qt::WaitCursor;
        if (!s_bPoseOk) {
            if (pErr) *pErr = QStringLiteral("机械手没应答");
            return false;
        }
        *pOut = quartz::align::Axis3{3.0, 4.0, 0.25};
        return true;
    };
    auto* pWiz = new AsmWizardPage();   // 20261012 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    // 20261012 ZJH ① 五行：目标1 对象1（相机1）、目标2 对象2（相机2）、第 5 行改成相机2 的标定点；对象2 挪到相机1
    expect(pWiz->setPositionCountUi(5), "five positions");
    pump(100);
    auto* pCam3 = qobject_cast<QComboBox*>(pWiz->positionCellWidget(3, 1));
    auto* pCam4 = qobject_cast<QComboBox*>(pWiz->positionCellWidget(4, 1));
    expect(pCam3 && pCam4, "camera combos");
    if (!pCam3 || !pCam4) return 1;
    pCam3->setCurrentText(QStringLiteral("相机1"));
    pCam4->setCurrentText(QStringLiteral("相机2"));
    expect(pWiz->setRoleUi(4, qa::AsmRole::Calib), "row 5 becomes a calib point");
    pump(50);
    expect(!pWiz->pointSpinEnabled(4), "calib point: point box greyed");
    expect(pWiz->model().def().vecPositions.at(4).nPoint == 0, "calib point number 0", QString::number(pWiz->model().def().vecPositions.at(4).nPoint));
    // 20261013 ZJH Q9b 评审 B-I4：还没建工位、名字是缺省的——跟着用途换（不叫「目标3」）
    expect(pWiz->model().def().vecPositions.at(4).strName == QStringLiteral("标定点1"), "default name follows the role",
           pWiz->model().def().vecPositions.at(4).strName);
    expect(pWiz->setRoleUi(4, qa::AsmRole::Object), "row 5 back to object");
    expect(pWiz->pointSpinEnabled(4), "object: point box editable");
    // 20261013 ZJH Q9b 评审 B-M4：没有缺伴的目标时给新的一点（原来一律给 1，撞「点 1 有两个对象」）
    expect(pWiz->model().def().vecPositions.at(4).nPoint == 3, "point goes to the next free point 3", QString::number(pWiz->model().def().vecPositions.at(4).nPoint));
    expect(pWiz->model().def().vecPositions.at(4).strName == QStringLiteral("对象3"), "name back to the object default",
           pWiz->model().def().vecPositions.at(4).strName);
    expect(pWiz->setRoleUi(4, qa::AsmRole::Calib), "row 5 calib point again");
    pump(200);
    expect(pWiz->nextEnabled(), "next enabled", pWiz->problemText());
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261012 ZJH 设了就存截图
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9b-wizard-calib-point.png"));   // 20261012 ZJH 第 1 步：第 5 行是标定点
    }
    const QString strCalibPos = pWiz->model().def().vecPositions.at(4).strName;   // 20261012 ZJH 标定点的位置名
    // 20261012 ZJH ② 生成，去第 3 步：相机2 用标定点能标，基准位列写「当前位姿」
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    expect(pRig->sol.station(QStringLiteral("装配2")) != nullptr, "station created");
    expect(pWiz->pressStep(3), "go to step 3");
    pump(200);
    const QStringList lstRows = pWiz->calibRowTexts();
    expect(lstRows.filter(QStringLiteral("相机2")).join(QStringLiteral("\n")).contains(QStringLiteral("标定点")), "camera 2 row says calib point",
           lstRows.join(QStringLiteral("\n")));
    expect(pWiz->calibBaseTexts().contains(QStringLiteral("相机2 · 目标 | 当前位姿")), "base column shows the shared current pose",
           pWiz->calibBaseTexts().join(QStringLiteral("\n")));
    // 20261012 ZJH ③ 编辑区：选相机2、勾单独基准位、填数 → 草稿里标定点带上基准位
    expect(pWiz->selectBaseCameraUi(QStringLiteral("相机2")), "pick camera 2");
    expect(pWiz->setOwnBaseUi(true), "own base on");
    expect(pWiz->setBaseUi(1.5, -2.0, 0.5), "type the base");
    const qa::AsmPosition* pCalib = pWiz->model().def().positionNamed(strCalibPos);
    expect(pCalib && pCalib->bCalibBase && pCalib->axisCalibBase.dX == 1.5 && pCalib->axisCalibBase.dY == -2.0 && pCalib->axisCalibBase.dD == 0.5,
           "draft has the typed base");
    // 20261012 ZJH ④ 读当前：读到 → 写进；读不到 → 说原因、不改
    s_bCursorBusy = false;
    expect(pWiz->pressReadPoseUi(), "read pose");
    expect(s_bCursorBusy, "busy cursor while reading the pose");
    expect(QApplication::overrideCursor() == nullptr, "cursor restored after reading");
    pCalib = pWiz->model().def().positionNamed(strCalibPos);
    expect(pCalib && pCalib->axisCalibBase.dX == 3.0 && pCalib->axisCalibBase.dY == 4.0 && pCalib->axisCalibBase.dD == 0.25, "draft has the read pose");
    expect(pWiz->baseWhyText().contains(QStringLiteral("已读当前位姿")), "says it read", pWiz->baseWhyText());
    s_bPoseOk = false;
    expect(pWiz->pressReadPoseUi(), "read pose again");
    expect(pWiz->baseWhyText().contains(QStringLiteral("机械手没应答")), "says why it could not read", pWiz->baseWhyText());
    pCalib = pWiz->model().def().positionNamed(strCalibPos);
    expect(pCalib && pCalib->axisCalibBase.dX == 3.0, "draft unchanged after a failed read");
    // 20261012 ZJH ⑤ 停手生效：方案里的标定点带着基准位
    pump(1200);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    qa::AssemblyDef dNew;
    expect(pNew && qa::assemblyDefOf(*pNew, &dNew, nullptr), "def readable");
    const qa::AsmPosition* pSol = dNew.positionNamed(strCalibPos);
    expect(pSol && pSol->eRole == qa::AsmRole::Calib && pSol->bCalibBase && pSol->axisCalibBase.dX == 3.0, "solution has the calib point with its base");
    if (!strShotDir.isEmpty()) {
        pump(100);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9b-wizard-calib-base.png"));   // 20261012 ZJH 第 3 步：相机2 的单独基准位
    }
    // 20261013 ZJH Q9b 评审 B-I1：Y 框敲了一半（没回车）时 X 改了、停手生效、方案重铺——Y 框里的字不被冲掉
    {
        auto* pBaseX = pWiz->findChild<QDoubleSpinBox*>(QStringLiteral("calibBase0"));
        auto* pBaseY = pWiz->findChild<QDoubleSpinBox*>(QStringLiteral("calibBase1"));
        auto* pYEdit = pBaseY ? pBaseY->findChild<QLineEdit*>() : nullptr;
        expect(pBaseX && pBaseY && pYEdit, "base spins found");
        if (pBaseX && pBaseY && pYEdit) {
            pRig->pWin->activateWindow();
            pBaseY->setFocus();
            pump(50);
            expect(pBaseY->hasFocus(), "Y spin has the focus");
            pYEdit->setText(QStringLiteral("12.3"));   // 20261013 ZJH 敲了一半
            pBaseX->setValue(5.0);                      // 20261013 ZJH X 改了：0.8 秒后整份生效、重铺
            pump(1200);
            expect(pYEdit->text().startsWith(QStringLiteral("12.3")), "typing in Y survives the apply", pYEdit->text());   // 20261013 ZJH 数框会补上单位后缀
            pBaseY->clearFocus();
            pump(50);
        }
    }
    // 20261012 ZJH ⑥ 取消勾选：回到共用当前位姿
    expect(pWiz->setOwnBaseUi(false), "own base off");
    pCalib = pWiz->model().def().positionNamed(strCalibPos);
    expect(pCalib && !pCalib->bCalibBase, "draft back to the shared current pose");
    // 20261013 ZJH Q9b 评审 B-I2：再勾上、读不到当前——框里留着取消前填过的数，照它写
    expect(pWiz->setOwnBaseUi(true), "own base on again (read fails)");
    pCalib = pWiz->model().def().positionNamed(strCalibPos);
    expect(pCalib && pCalib->bCalibBase && pCalib->axisCalibBase.dX == 5.0, "re-checking keeps the numbers typed before",
           pCalib ? QString::number(pCalib->axisCalibBase.dX) : QString());
    // 20261013 ZJH 换一台相机再回来（框里的数作废）、读不到当前也没填过：只勾界面，不写 (0, 0, 0°)
    expect(pWiz->setOwnBaseUi(false), "own base off again");
    expect(pWiz->selectBaseCameraUi(QStringLiteral("相机1")), "pick camera 1");
    expect(pWiz->selectBaseCameraUi(QStringLiteral("相机2")), "back to camera 2");
    expect(pWiz->setOwnBaseUi(true), "own base on with nothing typed");
    pCalib = pWiz->model().def().positionNamed(strCalibPos);
    expect(pCalib && !pCalib->bCalibBase, "no (0, 0, 0) base written");
    expect(pWiz->baseWhyText().contains(QStringLiteral("手填三个数")), "says to type or read the base", pWiz->baseWhyText());
    pump(1200);
    {
        qa::AssemblyDef dNow;
        expect(qa::assemblyDefOf(*pRig->sol.station(QStringLiteral("装配2")), &dNow, nullptr), "def readable");
        const qa::AsmPosition* pSolNow = dNow.positionNamed(strCalibPos);
        expect(pSolNow && !pSolNow->bCalibBase, "solution has no (0, 0, 0) base either");
    }
    // 20261013 ZJH Q9b 评审 B-S1：填了数紧接着点「全部开始」（不等停手生效）——动作 6 发出时方案里已经是新基准位
    expect(pWiz->setBaseUi(7.0, 8.0, 0.0), "type a new base");
    expect(pWiz->pressCalibStart(), "start calibration right away");
    expect(s_nFired > 0, "action 6 fired");
    const qa::AsmPosition* pAtFire = s_defAtFire.positionNamed(strCalibPos);
    expect(pAtFire && pAtFire->bCalibBase && pAtFire->axisCalibBase.dX == 7.0 && pAtFire->axisCalibBase.dY == 8.0,
           "the walk sees the new base (draft applied before firing)");
    pump(400);
    // 20261013 ZJH Q9b 评审 B-S1：草稿生效不了（被拒）时不发——不按旧基准位走
    s_bApplyFails = true;
    expect(pWiz->setBaseUi(9.0, 8.0, 0.0), "type another base");
    const quint64 nFiredBefore = s_nFired;   // 20261013 ZJH 之前发过几次
    pWiz->pressCalibStart();
    expect(s_nFired == nFiredBefore, "not fired while the draft cannot be applied");
    s_bApplyFails = false;
    pump(1200);
    // 20261013 ZJH Q9b 评审 B-M1：产线没在跑时「读当前」灰着（不去卡界面）
    s_bLineUp = false;
    expect(pWiz->selectBaseCameraUi(QStringLiteral("相机1")), "pick camera 1 (line down)");
    expect(!pWiz->pressReadPoseUi(), "read is greyed while the line is not running");
    s_bLineUp = true;
    expect(pWiz->selectBaseCameraUi(QStringLiteral("相机2")), "back to camera 2 (line up)");
    expect(pRig->pWin->width() <= 1600, "window not widened by the base editor", QString::number(pRig->pWin->width()));
    return g_nFails == 0 ? 0 : 1;
}

// 20261012 ZJH Q9b-T3 场景 tablecalib：阶段板下方位置表加一行改成标定点——点号框灰掉、固定 0；摘要「N 点」不算它；应用后方案里是 calib、点号 0；
// 改回对象点号回 1、框能改；改回标定点后再加一行，补的是新点号的目标（不把标定点当成点 0 的对象）
int scenarioTableCalib() {
    auto* pRig = new AsmUiRig();   // 20261012 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    const int nRows0 = pTable->rowCount();   // 20261012 ZJH 原来几行（两点四个位置）
    // 20261013 ZJH Q9c-T6 没有拾取段：阶段板不露拾取行、主干说明写引导对位
    expect(!pBoard->pickRowShown(), "no pick row without a pick section");
    expect(!pBoard->recordGripEnabled() && pBoard->recordGripTip().contains(QStringLiteral("拾取段")), "record grip greyed without a pick section",
           pBoard->recordGripTip());
    expect(pBoard->headNoteText().contains(QStringLiteral("「引导对位")) && !pBoard->headNoteText().contains(QStringLiteral("拾取")), "head note names the guide template",
           pBoard->headNoteText());
    expect(pTable->addRow(), "add a row");
    const int nRow = pTable->rowCount() - 1;   // 20261012 ZJH 新行
    expect(!pTable->setRole(nRow, qa::AsmRole::Part), "no part role without a pick section");   // 20261013 ZJH Q9c-T6
    expect(pTable->setRole(nRow, qa::AsmRole::Calib), "new row becomes a calib point");
    expect(!pTable->pointEditable(nRow), "calib point: point box greyed");
    expect(pTable->pointOf(nRow) == 0, "calib point number 0", QString::number(pTable->pointOf(nRow)));
    expect(pTable->applyNow(), "table with a calib point applied", pTable->statusText());
    qa::AssemblyDef dSol;
    const qv::StationDef* pSt = pRig->sol.station(kAsm);
    expect(pSt && qa::assemblyDefOf(*pSt, &dSol, nullptr) && dSol.vecPositions.size() == nRows0 + 1, "solution has the extra row");
    expect(dSol.vecPositions.size() == nRows0 + 1 && dSol.vecPositions.last().eRole == qa::AsmRole::Calib && dSol.vecPositions.last().nPoint == 0,
           "solution row is a calib point with number 0");
    expect(pTable->summaryText().contains(QStringLiteral("2 点")), "summary does not count the calib point as a point", pTable->summaryText());
    // 20261012 ZJH 阶段 1 挂卡槽的位置下拉不给标定点（挂上去永远跑不了）
    pump(300);
    pBoard->setAvailableTools(pRig->registry.typeNames());
    const QString strCalibName = dSol.vecPositions.isEmpty() ? QString() : dSol.vecPositions.last().strName;   // 20261012 ZJH 标定点的位置名
    expect(!pBoard->addSlot(1, QStringLiteral("Blob"), strCalibName), "stage 1 does not offer the calib point", strCalibName);
    // 20261012 ZJH 改回对象：点号框能改（20261013 ZJH Q9b 评审 B-M4：没有缺伴的目标——给新的一点 3，不一律给 1）
    expect(pTable->setRole(nRow, qa::AsmRole::Object), "back to object");
    expect(pTable->pointEditable(nRow) && pTable->pointOf(nRow) == 3, "object: point box editable at the next free point", QString::number(pTable->pointOf(nRow)));
    // 20261012 ZJH 改回标定点，再加一行：补的是新点号（3）的目标
    expect(pTable->setRole(nRow, qa::AsmRole::Calib), "calib point again");
    expect(pTable->addRow(), "add another row");
    const qa::AsmRole eNew = pTable->roleOf(pTable->rowCount() - 1);
    expect(eNew == qa::AsmRole::Target && pTable->pointOf(pTable->rowCount() - 1) == 3, "new row is the target of point 3",
           QString::number(static_cast<int>(eNew)) + QStringLiteral(" / ") + QString::number(pTable->pointOf(pTable->rowCount() - 1)));
    // 20261013 ZJH Q9b 评审 B-M4：标定点改回对象——点 3 有目标没对象，补的就是 3
    expect(pTable->setRole(nRow, qa::AsmRole::Object), "calib point back to object again");
    expect(pTable->pointOf(nRow) == 3, "pairs with the target of point 3", QString::number(pTable->pointOf(nRow)));
    expect(pTable->applyNow(), "table with points 1–3 applied", pTable->statusText());
    // 20261013 ZJH Q9b 评审（用例缺口 6）：标定点上设了基准位——在位置表里改它的相机并生效，基准位还在
    expect(pTable->addRow(), "add a row for a calib point");
    const int nCalRow = pTable->rowCount() - 1;
    expect(pTable->setRole(nCalRow, qa::AsmRole::Calib), "it is a calib point");
    expect(pTable->applyNow(), "calib point applied", pTable->statusText());
    {
        qa::AssemblyDef dBase;
        const qv::StationDef* pStB = pRig->sol.station(kAsm);
        expect(pStB && qa::assemblyDefOf(*pStB, &dBase, nullptr), "def readable");
        QString strCalName;   // 20261013 ZJH 标定点的名字
        for (qa::AsmPosition& p : dBase.vecPositions) {
            if (p.eRole != qa::AsmRole::Calib) continue;
            p.bCalibBase = true;
            p.axisCalibBase = quartz::align::Axis3{6.0, 7.0, 0.5};
            strCalName = p.strName;
        }
        qa::AsmTableChange chgB;
        QString strErrB;
        expect(qa::applyPositionTable(&pRig->sol, kAsm, dBase, &chgB, &strErrB), "base set on the calib point", strErrB);
        expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &dBase, nullptr), "def read back");
        pBoard->setStation(kAsm, dBase);
        pump(200);
        const QString strOtherCam = dBase.positionNamed(strCalName) && dBase.positionNamed(strCalName)->strCamera == QStringLiteral("相机1")
                                        ? QStringLiteral("相机2") : QStringLiteral("相机1");
        expect(pTable->setCamera(nCalRow, strOtherCam), "move the calib point to the other camera");
        expect(pTable->applyNow(), "camera change applied", pTable->statusText());
        qa::AssemblyDef dAfter;
        expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &dAfter, nullptr), "def readable after");
        const qa::AsmPosition* pCalAfter = dAfter.positionNamed(strCalName);
        expect(pCalAfter && pCalAfter->strCamera == strOtherCam && pCalAfter->bCalibBase && pCalAfter->axisCalibBase.dX == 6.0,
               "the base stays with the calib point");
    }
    // 20261013 ZJH Q9b 评审 B-M3：表格灰着（祖先控件灰掉、点号框 isEnabled 恒为假）时程序化改一格——目标 / 对象行的点号不被改成 1
    pTable->setEnabled(false);
    expect(pTable->pointOf(3) == 2, "row 4 is the object of point 2", QString::number(pTable->pointOf(3)));
    pTable->setCamera(3, QStringLiteral("相机1"));
    pTable->setCamera(3, QStringLiteral("相机2"));   // 20261013 ZJH 两次里至少一次真换了
    expect(pTable->pointOf(3) == 2, "point kept while the table is greyed", QString::number(pTable->pointOf(3)));
    // 20261013 ZJH 灰着时把对象行改成标定点：点号照样清成 0（旧写法拿框的 isEnabled 判，灰着时恒为假、不清）
    expect(pTable->setRole(nRow, qa::AsmRole::Calib), "object row to calib point while greyed");
    expect(pTable->pointOf(nRow) == 0, "calib point gets 0 even while greyed", QString::number(pTable->pointOf(nRow)));
    pTable->setEnabled(true);
    return g_nFails == 0 ? 0 : 1;
}

// 20261013 ZJH Q9c-T6 场景 wizardpick：第 1 步模板芯片——引导 / 贴装互斥、最后一个核心弹不起、拾取叠加并加料行（用途下拉有「料」、点号框 1–2）、
// 两个核心都弹起 = 只拾取（目标 / 对象行收起、复检灰、拾取关不掉）、换回引导还原；建工位后第 4 步：记抓取位、拾取示教（发 7、等完成）、
// 改成只拾取后试跑发「拾取」
int scenarioWizardPick() {
    auto* pRig = new AsmUiRig();   // 20261013 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    static quint64 s_nFired = 0;                          // 20261013 ZJH 发出去的请求号
    static qa::AsmAction s_eLast = qa::AsmAction::None;   // 20261013 ZJH 最近发的动作
    static int s_nGrip = 0;                               // 20261013 ZJH 记抓取位被调了几次
    static bool s_bNg = false;                            // 20261013 ZJH Q9c 评审 B-M11：下一发判 NG
    static bool s_bBusy = false;                          // 20261013 ZJH 装作产线忙
    static int s_nGripSource = 1;                         // 20261013 ZJH Q9c 评审 B-S2：拾取求解的抓取位来源（0 = 当前位姿）
    AsmWizardHooks wh;
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) {   // 20261013 ZJH 产线在跑；发出去的下一拍就算完成、成了
        AsmStatusView v;
        v.bHasRuntime = true;
        v.bLineRunning = true;
        v.bBusy = s_bBusy;
        v.last.nReqId = s_nFired;
        v.last.bOk = !s_bNg;
        if (s_bNg) v.last.strErr = QStringLiteral("先记抓取位");
        if (!s_bNg && s_eLast == qa::AsmAction::Pick) {   // 20261013 ZJH Q9c 评审 B-I2：拾取回抓取位姿与料偏差
            v.last.bHasAxis = true;
            v.last.axisOut = quartz::align::Axis3{1.25, -2.5, 3.75};
            v.last.bHasDev = true;
            v.last.poseDev = quartz::align::Pose{0.1, 0.2, 0.3};
        }
        return v;
    };
    wh.fnNodeParams = [](const QString&, const QString& strNode) {
        quartz::abi::ParamSet ps;   // 20261013 ZJH 只答拾取求解的抓取位来源
        if (strNode == qa::trunk::kPickSolve) ps.set(QStringLiteral("gripSource"), s_nGripSource);
        return ps;
    };
    wh.fnFire = [](const QString&, qa::AsmAction eAction, quint64* pReq, QString*) {
        s_eLast = eAction;
        s_nFired += 1;
        if (pReq) *pReq = s_nFired;
        return true;
    };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    wh.fnRecordGrip = [](const QString&, quartz::align::Axis3* pOut, QString*) {
        ++s_nGrip;
        *pOut = quartz::align::Axis3{7.0, 8.0, 9.0};
        return true;
    };
    auto* pWiz = new AsmWizardPage();
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard at step 1");
    const int nW0 = pRig->pWin->width();   // 20261013 ZJH Q9c 评审 B-M11：窗口实宽（芯片旁那一句、示教一行都不许撑宽）
    auto chip = [pWiz](const char* sz) { return pWiz->findChild<QPushButton*>(QStringLiteral("tplChip_") + QLatin1String(sz)); };
    QPushButton* pGuide = chip("guide");
    QPushButton* pPlace = chip("place");
    QPushButton* pPick = chip("pick");
    QPushButton* pRecheck = chip("recheck");
    expect(pGuide && pPlace && pPick && pRecheck, "four template chips");
    if (!pGuide || !pPlace || !pPick || !pRecheck) return 1;
    expect(pGuide->isChecked() && !pPlace->isChecked() && !pPick->isChecked() && pRecheck->isChecked(), "default: guide + recheck");
    expect(pPlace->isEnabled() && pPick->isEnabled(), "place and pick selectable");
    // 20261013 ZJH ① 贴装：引导弹起；再点贴装（没按拾取）弹不起
    pPlace->click();
    pump(50);
    expect(pWiz->model().templateId() == QStringLiteral("place") && pPlace->isChecked() && !pGuide->isChecked(), "place replaces guide");
    pPlace->click();
    pump(50);
    expect(pWiz->model().templateId() == QStringLiteral("place") && pPlace->isChecked(), "the last core cannot be released without pick");
    // 20261013 ZJH Q9c 评审 B-M3：按着的核心悬停说清楚——没按拾取时弹不起
    expect(pPlace->toolTip().contains(QStringLiteral("先按下「拾取」")), "the pressed core says it needs pick to be released", pPlace->toolTip());
    // 20261013 ZJH ② 拾取：加一行料；它的用途下拉有「料」、点号框 1–2
    const int nRowsBefore = pWiz->model().positionCount();
    pPick->click();
    pump(100);
    expect(pPick->isChecked() && pWiz->model().def().hasPick(), "pick on");
    expect(pWiz->model().positionCount() == nRowsBefore + 1, "a part row was added", QString::number(pWiz->model().positionCount()));
    expect(pPlace->toolTip().contains(QStringLiteral("只拾取")), "with pick pressed, releasing the core means pick only", pPlace->toolTip());   // 20261013 ZJH B-M3
    const int nPartRow = pWiz->model().positionCount() - 1;
    expect(pWiz->model().def().vecPositions.at(nPartRow).eRole == qa::AsmRole::Part && pWiz->model().def().vecPositions.at(nPartRow).strName == QStringLiteral("料1"),
           "the new row is 料1");
    auto* pRoleP = qobject_cast<QComboBox*>(pWiz->positionCellWidget(nPartRow, 2));
    auto* pSpinP = qobject_cast<QSpinBox*>(pWiz->positionCellWidget(nPartRow, 3));
    expect(pRoleP && pRoleP->findData(static_cast<int>(qa::AsmRole::Part)) >= 0 && pRoleP->currentData().toInt() == static_cast<int>(qa::AsmRole::Part),
           "part row: role combo shows 料");
    expect(pSpinP && pSpinP->isEnabled() && pSpinP->maximum() == qa::kAsmMaxPartMarks, "part row: point box 1–2");
    expect(pWiz->nextEnabled(), "place + pick is valid", pWiz->problemText());
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261013 ZJH Q9c-T7 设了就存截图（文档 / 人工看效果用，用例本身不依赖）
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9c-wizard-place-pick.png"));   // 20261013 ZJH 第 1 步：贴装 + 拾取，表尾一行料
    }
    // 20261013 ZJH ③ 两个核心都弹起 = 只拾取：目标 / 对象行收起、复检灰、拾取关不掉
    pPlace->click();
    pump(100);
    expect(pWiz->model().templateId() == QStringLiteral("pick") && !pPlace->isChecked() && !pGuide->isChecked() && pPick->isChecked(), "pick only");
    expect(!pRecheck->isEnabled(), "recheck greyed for pick only", pRecheck->toolTip());
    expect(!pRecheck->isChecked(), "recheck chip not pressed for pick only");   // 20261013 ZJH Q9c 评审 B-M11：按下态跟着「有没有复检段」
    bool bCoreLeft = false;
    for (const qa::AsmPosition& p : pWiz->model().def().vecPositions) bCoreLeft = bCoreLeft || p.eRole == qa::AsmRole::Target || p.eRole == qa::AsmRole::Object;
    expect(!bCoreLeft, "target / object rows parked");
    pPick->click();
    pump(50);
    expect(pPick->isChecked() && pWiz->model().templateId() == QStringLiteral("pick"), "pick cannot be released in pick only");
    // 20261013 ZJH ④ 换回引导：目标 / 对象行回来，复检能点
    pGuide->click();
    pump(100);
    expect(pWiz->model().templateId() == QStringLiteral("guide") && pGuide->isChecked() && pPick->isChecked(), "back to guide + pick");
    expect(pWiz->model().def().positionNamed(QStringLiteral("目标1")) != nullptr, "target row back");
    expect(pRecheck->isEnabled(), "recheck selectable again");
    expect(pWiz->nextEnabled(), "guide + pick is valid", pWiz->problemText());
    // 20261013 ZJH ⑤ 建工位，去第 4 步：拾取示教一行露出来；记抓取位、示教
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    expect(pRig->sol.station(QStringLiteral("装配2")) != nullptr, "station created");
    expect(pWiz->pressNext(), "to step 3");   // 20261013 ZJH 第 4 步没到过：一步步往下走
    pump(200);
    expect(pWiz->pressNext(), "to step 4");
    pump(300);
    expect(pWiz->pressNext(), "to step 5");   // 20261026 ZJH P2-f2c 拾取示教与试跑在第 5 步
    pump(300);
    expect(pWiz->step() == 5, "at step 5", QString::number(pWiz->step()));
    auto* pGrip = pWiz->findChild<QPushButton*>(QStringLiteral("wizRecordGrip"));
    auto* pTeach = pWiz->findChild<QPushButton*>(QStringLiteral("wizPickTeach"));
    auto* pPickTry = pWiz->findChild<QPushButton*>(QStringLiteral("wizPickTry"));   // 20261013 ZJH Q9c 评审 B-I2
    expect(pGrip && pTeach && pPickTry && pGrip->isVisible() && pTeach->isVisible() && pPickTry->isVisible(), "teach row visible with a pick button");
    if (!pGrip || !pTeach || !pPickTry) return 1;
    expect(pGrip->isEnabled() && pTeach->isEnabled(), "teach buttons enabled", pGrip->toolTip());
    pGrip->click();
    pump(50);
    expect(s_nGrip == 1, "record-grip hook called");
    expect(pWiz->teachWhyText().contains(QStringLiteral("已记抓取位")), "says the grip was recorded", pWiz->teachWhyText());
    pTeach->click();
    pump(50);
    expect(s_eLast == qa::AsmAction::PickTeach, "teach fires action 7");
    pump(500);   // 20261013 ZJH 轮询 200 ms 一拍：等到完成
    expect(pWiz->teachWhyText().contains(QStringLiteral("示教好了")) && pWiz->teachWhyText().contains(QStringLiteral("点「拾取」")), "says teach is done and to press pick",
           pWiz->teachWhyText());
    // 20261013 ZJH Q9c 评审 B-I2：引导 + 拾取时第 4 步也能拾一次（发 8、等完成，抓取位姿与料偏差写在这一行）
    expect(pPickTry->isEnabled(), "pick button enabled", pPickTry->toolTip());
    pPickTry->click();
    pump(50);
    expect(s_eLast == qa::AsmAction::Pick, "the pick button fires action 8");
    expect(pumpUntil([pWiz] { return pWiz->teachWhyText().contains(QStringLiteral("拾取好了")); }, 3000), "says the pick is done", pWiz->teachWhyText());
    expect(pWiz->teachWhyText().contains(QStringLiteral("(1.250, -2.500, 3.750°)")) && pWiz->teachWhyText().contains(QStringLiteral("料偏差")),
           "the pick pose and the part deviation", pWiz->teachWhyText());
    if (!strShotDir.isEmpty()) pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9c-wizard-pick-teach.png"));   // 20261013 ZJH Q9c-T7 第 4 步：记抓取位 → 拾取示教 → 拾取
    // 20261013 ZJH Q9c 评审 B-S2：抓取位来源是当前位姿时「记抓取位」灰、说停在抓取位直接示教
    s_nGripSource = 0;
    expect(pumpUntil([pGrip] { return !pGrip->isEnabled(); }, 3000), "record grip greyed for the current-pose source", pGrip->toolTip());
    expect(pGrip->toolTip().contains(QStringLiteral("当前位姿")) && pTeach->isEnabled(), "tip says the current pose; teach stays", pGrip->toolTip());
    s_nGripSource = 1;
    expect(pumpUntil([pGrip] { return pGrip->isEnabled(); }, 3000), "record grip back for the recorded source", pGrip->toolTip());
    // 20261013 ZJH Q9c 评审 B-M11：产线忙时三颗都灰；示教判 NG 时写原因
    s_bBusy = true;
    expect(pumpUntil([pGrip, pTeach, pPickTry] { return !pGrip->isEnabled() && !pTeach->isEnabled() && !pPickTry->isEnabled(); }, 3000), "teach row greyed while busy",
           pTeach->toolTip());
    s_bBusy = false;
    expect(pumpUntil([pTeach] { return pTeach->isEnabled(); }, 3000), "teach row back after busy");
    s_bNg = true;
    pTeach->click();
    expect(pumpUntil([pWiz] { return pWiz->teachWhyText().contains(QStringLiteral("示教没成")); }, 3000), "teach NG names the reason", pWiz->teachWhyText());
    s_bNg = false;
    expect(pWiz->trialText().contains(QStringLiteral("拍目标")), "guide trial shoots target / object / compute", pWiz->trialText());
    expect(pRig->pWin->width() == nW0, "window not widened by the teach row", QString::number(pRig->pWin->width()));
    // 20261013 ZJH ⑥ 改成只拾取（建好之后改模板也生效）：试跑发「拾取」
    expect(pWiz->pressStep(1), "back to step 1");
    pump(100);
    int nPosSt0 = 0;   // 20261013 ZJH 「装配2·…」位置工位数
    for (const qv::StationDef& st : pRig->sol.stations) nPosSt0 += st.strName.startsWith(QStringLiteral("装配2·")) ? 1 : 0;
    // 20261013 ZJH Q9c 评审 B-I1：建好之后弹起引导（= 只拾取）会删目标 / 对象的位置工位——第一下只上膛、点名删哪些，3 秒不点作废
    pGuide->click();
    pump(50);
    expect(pWiz->model().templateId() == QStringLiteral("guide") && pGuide->isChecked(), "first click only arms: still guide");
    expect(pWiz->templateNoteText().contains(QStringLiteral("再点一次")) && pWiz->templateNoteText().contains(QStringLiteral("目标1"))
               && pWiz->templateNoteText().contains(QStringLiteral("对象1")),
           "the note names the position stations to delete", pWiz->templateNoteText());
    expect(pRig->pWin->width() == nW0, "window not widened by the template note", QString::number(pRig->pWin->width()));
    pump(3400);
    expect(pWiz->templateNoteText().isEmpty() && pWiz->model().templateId() == QStringLiteral("guide"), "the arm expires after 3 s", pWiz->templateNoteText());
    pGuide->click();   // 20261013 ZJH 重新上膛
    pump(50);
    expect(pWiz->model().templateId() == QStringLiteral("guide"), "after the timeout the click arms again");
    pGuide->click();   // 20261013 ZJH 第二下：改成只拾取
    pump(1300);        // 20261013 ZJH 停手生效
    qa::AssemblyDef dNow;
    expect(qa::assemblyDefOf(*pRig->sol.station(QStringLiteral("装配2")), &dNow, nullptr) && dNow.strTemplate == qa::kAsmTemplatePick, "solution switched to pick only",
           dNow.strTemplate);
    int nPosSt1 = 0;   // 20261013 ZJH 改完之后的位置工位数
    for (const qv::StationDef& st : pRig->sol.stations) nPosSt1 += st.strName.startsWith(QStringLiteral("装配2·")) ? 1 : 0;
    expect(nPosSt1 < nPosSt0 && pRig->sol.station(QStringLiteral("装配2·目标1")) == nullptr, "the target / object position stations are gone",
           QStringLiteral("%1 → %2").arg(nPosSt0).arg(nPosSt1));
    expect(pWiz->pressStep(5), "step 5 again");   // 20261026 ZJH P2-f2c 试跑在第 5 步
    pump(300);
    expect(pWiz->trialText().contains(QStringLiteral("拾取")), "pick-only trial picks", pWiz->trialText());
    expect(pWiz->setTrialCountUi(1), "one trial");
    expect(pWiz->pressTrial(), "press trial");
    pump(50);
    expect(s_eLast == qa::AsmAction::Pick, "trial fires action 8");
    pump(500);
    // 20261013 ZJH Q9c 评审 B-M11：只拾取时料盘相机靠标定点标。20261026 ZJH P2-f2a：建工位时已给料盘相机补了标定点（收起目标 / 对象时它留着：
    // 这台相机还有料）——切到只拾取当场就能标；加到 3 行（料1、标定点、料2）照样能标
    expect(pWiz->pressStep(3), "to step 3");
    pump(300);
    expect(pWiz->calibStartEnabled(), "pick only keeps the tray camera's auto calib point and can calibrate", pWiz->calibStartTip());
    expect(pWiz->pressStep(1), "back to step 1 for a calib point");
    pump(100);
    expect(pWiz->setPositionCountUi(3), "three rows: part 2 and a calib point");
    pump(1300);   // 20261013 ZJH 停手生效
    qa::AssemblyDef dCal;
    expect(qa::assemblyDefOf(*pRig->sol.station(QStringLiteral("装配2")), &dCal, nullptr) && dCal.vecPositions.size() == 3, "solution has three rows",
           QString::number(dCal.vecPositions.size()));
    // 20261026 ZJH P2-f2a：两个料在同一台相机、外加那台相机的标定点（行序不论）
    {
        QStringList lstPartCams;   // 20261026 ZJH 料行的相机
        int nCalib = 0;            // 20261026 ZJH 标定点行数
        for (const qa::AsmPosition& p : dCal.vecPositions) {
            if (p.eRole == qa::AsmRole::Part) lstPartCams << p.strCamera;
            if (p.eRole == qa::AsmRole::Calib) ++nCalib;
        }
        expect(lstPartCams.size() == 2 && lstPartCams.at(0) == lstPartCams.at(1) && nCalib == 1, "part 2 on part 1's camera, plus a calib point",
               lstPartCams.join(QLatin1Char(',')));
    }
    expect(pWiz->pressStep(3), "step 3 again");
    pump(300);
    expect(pWiz->calibStartEnabled(), "pick only with a calib point can calibrate", pWiz->calibStartTip());
    // 20261013 ZJH Q9c 评审 B-M9：「另建一个」：示教提示与模板待确认都不留
    QPushButton* pNew = pWiz->findChild<QPushButton*>(QStringLiteral("asmWizNewAnother"));   // 20261028 ZJH P3-b：按对象名找（字里的 ＋ 换成了图标）
    expect(pNew == nullptr || (pNew->text() == QStringLiteral("另建一个") && !pNew->icon().isNull()), "another-station button: plain text plus an add icon");   // 20261028 ZJH P3-b：字不带符号、有图标
    expect(pNew != nullptr && pNew->isVisible(), "another-station button shown");
    if (pNew) pNew->click();
    pump(300);
    expect(pWiz->step() == 1 && pWiz->teachWhyText().isEmpty() && pWiz->templateNoteText().isEmpty(), "a new station starts without the old teach note",
           pWiz->teachWhyText());
    return g_nFails == 0 ? 0 : 1;
}

// 20261026 ZJH P2-g3 / g4 向导「上料定位」：芯片 → 一行目标+对象、闭环 / 复检关 →「看哪个 Mark」进草稿 → 生成（补了标定点）→ 第 4 步基准行没设、
// 产线没起时灰 → 第 5 步试跑门点名没设基准 → 用图像中心 / 填数（钩子收到、行上写出来）→ 当前这件没拍过说先拍 → 试跑门放开
int scenarioWizardRef() {
    auto* pRig = new AsmUiRig();   // 20261026 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    auto* pLine = new WizardLine();              // 20261026 ZJH 故意不释放
    auto* pVars = new qa::AsmVarsData();         // 20261026 ZJH 假引擎变量（基准写在这里）
    auto* pSetCalls = new int(0);                // 20261026 ZJH 设基准钩子被调了几次
    AsmWizardHooks wh;
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [pLine](const QString&) {
        AsmStatusView v;
        v.bHasRuntime = pLine->bRunning;
        v.bLineRunning = pLine->bRunning;
        return v;
    };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    wh.fnMarkTrained = [](const QString&, const QString&) { return true; };
    wh.fnVarsOf = [pLine, pVars](const QString&, qa::AsmVarsData* pOut, QString* pProduct) {
        if (!pLine->bRunning) return false;   // 20261026 ZJH 没装配上
        if (pOut) *pOut = *pVars;
        if (pProduct) *pProduct = QStringLiteral("品种1");
        return true;
    };
    wh.fnSetReference = [r, pVars, pSetCalls](const QString& strSt, const QString& strProduct, const QString& strPos, const quartz::align::Pose& pose, QString* pErr) {
        ++*pSetCalls;
        if (strProduct != QStringLiteral("品种1")) {
            if (pErr) *pErr = QStringLiteral("品种对不上");
            return false;
        }
        qa::AssemblyDef d;   // 20261027 ZJH 照运行时：按位置工位名存、记相机
        const qv::StationDef* pSt = r->sol.station(strSt);
        const qa::AsmPosition* pPos = pSt && qa::assemblyDefOf(*pSt, &d, nullptr) ? d.positionNamed(strPos) : nullptr;
        if (!pPos) return false;
        pVars->mapRefs.insert(pPos->strStation, qa::AsmRefPose{pose.dX, pose.dY, pose.dDeg, pPos->strCamera});
        return true;
    };
    wh.fnImageSize = [](const QString&) { return QSize(640, 480); };
    wh.fnFire = [pLine](const QString&, qa::AsmAction eA, quint64* pReq, QString*) {   // 20261026 ZJH 发动作：记下就算发了（不回完成：场景只看门）
        pLine->vecFired << eA;
        if (pReq) *pReq = ++pLine->nNextReq;
        return true;
    };
    auto* pWiz = new AsmWizardPage();   // 20261026 ZJH 运行画面认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "editor bar has the wizard entry");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    auto* pFeed = pWiz->findChild<QPushButton*>(QStringLiteral("tplChip_feed"));
    auto* pGuide = pWiz->findChild<QPushButton*>(QStringLiteral("tplChip_guide"));
    expect(pFeed && pGuide && pFeed->isVisible(), "feed chip shown");
    if (!pFeed || !pGuide) return 1;
    pFeed->click();
    pump(200);
    expect(pWiz->model().isFeed() && pFeed->isChecked() && !pGuide->isChecked(), "feed preset pressed, guide released");
    expect(pWiz->model().positionCount() == 1 && pWiz->model().def().vecPositions.at(0).eRole == qa::AsmRole::TargetRef
               && !pWiz->model().def().sections.bLoop && !pWiz->model().def().sections.bRecheck,
           "one target+object row, loop and recheck off");
    expect(pWiz->setLookAtUi(0, QStringLiteral("左上角")), "type a look-at");
    pump(50);
    expect(pWiz->model().def().vecPositions.value(0).strLookAt == QStringLiteral("左上角"), "look-at in the draft");
    expect(!pWiz->setTargetEveryUi(0, true), "target-from greyed on a target+object row");
    expect(pWiz->nextEnabled(), "feed is valid", pWiz->problemText());
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    const qv::StationDef* pNew = pRig->sol.station(QStringLiteral("装配2"));
    qa::AssemblyDef dNew;
    expect(pNew && qa::assemblyDefOf(*pNew, &dNew, nullptr) && dNew.vecPositions.size() == 2 && dNew.vecPositions.at(0).strLookAt == QStringLiteral("左上角")
               && dNew.vecPositions.at(1).eRole == qa::AsmRole::Calib && dNew.bObjectOnce,
           "station created with the target+object row, its look-at and a calib point");
    expect(pWiz->pressNext(), "to step 3");
    pump(200);
    expect(pWiz->pressNext(), "to step 4");
    pump(300);
    expect(pWiz->step() == 4, "at step 4", QString::number(pWiz->step()));
    expect(pWiz->refRowText(QStringLiteral("上料1")).contains(QStringLiteral("还没设基准")), "reference row says not set", pWiz->refRowText(QStringLiteral("上料1")));
    expect(!pWiz->pressRefUi(QStringLiteral("上料1"), 1), "reference buttons greyed without a running line");
    pLine->bRunning = true;
    pump(500);   // 20261026 ZJH 轮询刷一次
    expect(pWiz->pressNext(), "to step 5");
    pump(400);
    expect(!pWiz->trialEnabled() && pWiz->trialTip().contains(QStringLiteral("上料1")) && pWiz->trialTip().contains(QStringLiteral("还没设基准")),
           "trial gate names the missing reference", pWiz->trialTip());
    expect(pWiz->pressStep(4), "back to step 4");
    pump(400);
    expect(pWiz->pressRefUi(QStringLiteral("上料1"), 1), "use the image centre");
    pump(50);
    const qa::AsmRefPose c = pVars->mapRefs.value(QStringLiteral("装配2·上料1"));
    expect(*pSetCalls == 1 && c.dX == 319.5 && c.dY == 239.5 && c.dDeg == 0.0, "hook got the image centre", QStringLiteral("%1,%2").arg(c.dX).arg(c.dY));
    expect(pWiz->refRowText(QStringLiteral("上料1")).contains(QStringLiteral("(319.500, 239.500, 0.000°)")), "row shows the reference", pWiz->refRowText(QStringLiteral("上料1")));
    expect(pWiz->typeRefSpinsUi(QStringLiteral("上料1"), 100.0, 200.0, 1.5), "type and leave: set without a fill-in button");   // 20261102 ZJH 第 2 刀 P1：去掉「填入」
    pump(50);
    const qa::AsmRefPose t = pVars->mapRefs.value(QStringLiteral("装配2·上料1"));
    expect(*pSetCalls == 2 && t.dX == 100.0 && t.dY == 200.0 && t.dDeg == 1.5, "hook got the typed reference");
    expect(pWiz->pressRefUi(QStringLiteral("上料1"), 0), "press current piece");
    pump(50);
    expect(*pSetCalls == 2 && pWiz->messageText().contains(QStringLiteral("先把件放好")), "current piece without a shot says shoot first", pWiz->messageText());
    expect(pWiz->pressNext(), "to step 5 again");
    pump(400);
    expect(pWiz->trialEnabled(), "trial open once the reference is set", pWiz->trialTip());
    // 20261027 ZJH A2-a2b 第 1 步把这一行改成找顶点：草稿记下、位置工位的定位节点换成 FindCorner、第 4 步不列它的「去训练 Mark」；改回来按钮回来
    auto fnTrainButtons = [pWiz](const QString& strPos) {
        int n = 0;   // 20261027 ZJH 第 4 步这个位置露着的「去训练」按钮数
        for (QPushButton* b : pWiz->findChildren<QPushButton*>()) {
            if (!b->isHidden() && b->property("position").toString() == strPos && b->text().startsWith(QStringLiteral("去训练「"))) ++n;
        }
        return n;
    };
    auto fnNodeType = [pRig] {
        const qv::StationDef* pSt = pRig->sol.station(QStringLiteral("装配2·上料1"));
        const qv::FlowNode* pNode = pSt ? pSt->flow.node(QStringLiteral("Mark")) : nullptr;
        return pNode ? pNode->strType : QString();
    };
    expect(fnTrainButtons(QStringLiteral("上料1")) == 1 && fnNodeType() == QStringLiteral("ShapeMatch"), "A2: a Mark position lists its train button",
           fnNodeType() + QStringLiteral(" / ") + QString::number(fnTrainButtons(QStringLiteral("上料1"))));
    expect(pWiz->pressStep(1), "A2: back to step 1");
    pump(200);
    expect(pWiz->setLocatorUi(0, QLatin1String(qa::kAsmLocatorCorner)), "A2: pick find corner");
    pump(1500);   // 20261027 ZJH 建过：停手 0.8 s 写进方案
    expect(pWiz->model().def().vecPositions.value(0).strLocator == QLatin1String(qa::kAsmLocatorCorner), "A2: the draft has the locator");
    expect(fnNodeType() == QStringLiteral("FindCorner"), "A2: the position station's locating node is FindCorner", fnNodeType());
    expect(pWiz->pressStep(4), "A2: to step 4");
    pump(400);
    expect(fnTrainButtons(QStringLiteral("上料1")) == 0, "A2: no train button for a find-corner position", QString::number(fnTrainButtons(QStringLiteral("上料1"))));
    expect(pWiz->pressStep(1), "A2: back to step 1 again");
    pump(200);
    expect(pWiz->setLocatorUi(0, QString()), "A2: back to the Mark template");
    pump(1500);
    expect(fnNodeType() == QStringLiteral("ShapeMatch"), "A2: the locating node is back to ShapeMatch", fnNodeType());   // 20261102 ZJH 第 3 刀：Mark 模板是形状匹配
    expect(pWiz->pressStep(4), "A2: to step 4 again");
    pump(400);
    expect(fnTrainButtons(QStringLiteral("上料1")) == 1, "A2: the train button is back", QString::number(fnTrainButtons(QStringLiteral("上料1"))));
    // 20261027 ZJH A2：别处（阶段板位置表）把定位方式改成找顶点——向导读回方案后第 1 步表整张重摆、下拉显示找顶点
    expect(pWiz->pressStep(1), "A2: back to step 1 for an outside change");
    pump(200);
    {
        qa::AssemblyDef dOut;
        const qv::StationDef* pAsm2 = pRig->sol.station(QStringLiteral("装配2"));
        expect(pAsm2 && qa::assemblyDefOf(*pAsm2, &dOut, nullptr) && !dOut.vecPositions.isEmpty(), "A2: read the station");
        if (dOut.vecPositions.isEmpty()) return 1;
        dOut.vecPositions[0].strLocator = QLatin1String(qa::kAsmLocatorCorner);
        QString strApplyErr;
        expect(quartz::app::applyAssemblyDef(&pRig->sol, QStringLiteral("装配2"), dOut, nullptr, quartz::app::AsmTableApplyHooks{}, &strApplyErr),
               "A2: apply from outside", strApplyErr);
        pWiz->solutionChanged();
        pump(600);
        const auto* pWizLoc = qobject_cast<QComboBox*>(pWiz->positionCellWidget(0, 7));
        expect(pWizLoc && pWizLoc->currentData().toString() == QLatin1String(qa::kAsmLocatorCorner), "A2: the wizard table shows the outside change",
               pWizLoc ? pWizLoc->currentData().toString() : QStringLiteral("-"));
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261026 ZJH P2-g3 场景 tableref：阶段板位置表加一行改成目标+对象（点号给空着的、「目标从哪来」灰）；目标行选「每次拍」；填看哪个 Mark；
// 应用后方案里都在、摘要多一个点；换相机时看哪个 Mark 空着就跟那台相机在看的；两台相机看同一处状态行提示
int scenarioTableRef() {
    auto* pRig = new AsmUiRig();   // 20261026 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    const int nRows0 = pTable->rowCount();   // 20261026 ZJH 原来几行（两点四个位置）
    expect(pTable->addRow(), "add a row");
    const int nRow = pTable->rowCount() - 1;   // 20261026 ZJH 新行
    expect(pTable->setRole(nRow, qa::AsmRole::TargetRef), "new row becomes a target+object");
    expect(pTable->pointOf(nRow) == 3, "target+object takes the first free point", QString::number(pTable->pointOf(nRow)));
    expect(!pTable->fromEditable(nRow), "target-from greyed on a target+object row");
    int nTargetRow = -1;   // 20261026 ZJH 第一行目标
    for (int i = 0; i < pTable->rowCount(); ++i) {
        if (pTable->roleOf(i) == qa::AsmRole::Target) {
            nTargetRow = i;
            break;
        }
    }
    expect(nTargetRow >= 0 && pTable->fromEditable(nTargetRow) && pTable->setTargetEvery(nTargetRow, true), "a target row picks shoot every time");
    expect(pTable->setLookAt(nRow, QStringLiteral("左上角")), "type a look-at");
    expect(pTable->applyNow(), "table applied", pTable->statusText());
    qa::AssemblyDef dSol;
    const qv::StationDef* pSt = pRig->sol.station(kAsm);
    expect(pSt && qa::assemblyDefOf(*pSt, &dSol, nullptr) && dSol.vecPositions.size() == nRows0 + 1, "solution has the extra row");
    if (dSol.vecPositions.size() != nRows0 + 1 || nTargetRow < 0) return 1;
    expect(dSol.vecPositions.last().eRole == qa::AsmRole::TargetRef && dSol.vecPositions.last().nPoint == 3 && dSol.vecPositions.last().strLookAt == QStringLiteral("左上角"),
           "solution row is a target+object on point 3 looking at the top-left");
    expect(dSol.vecPositions.at(nTargetRow).bTargetEvery, "the target row shoots every time");
    expect(pTable->summaryText().contains(QStringLiteral("3 点")), "summary counts the target+object point", pTable->summaryText());
    // 20261026 ZJH 换相机：看哪个 Mark 空着的行跟到那台相机在看的那一处
    const QString strCamRef = dSol.vecPositions.last().strCamera;   // 20261026 ZJH 目标+对象那台
    int nOther = -1;   // 20261026 ZJH 别的相机上、看哪个 Mark 空着的一行
    for (int i = 0; i < nRows0; ++i) {
        if (dSol.vecPositions.at(i).strCamera != strCamRef && dSol.vecPositions.at(i).strLookAt.isEmpty()) {
            nOther = i;
            break;
        }
    }
    expect(nOther >= 0, "a row on another camera");
    if (nOther < 0) return 1;
    auto* pCam = qobject_cast<QComboBox*>(pTable->cellWidgetForTest(nOther, AsmPositionTable::ColCamera));
    expect(pCam != nullptr, "camera combo found");
    if (!pCam) return 1;
    pCam->setCurrentIndex(pCam->findData(strCamRef));
    pump(50);
    expect(pTable->lookAtOf(nOther) == QStringLiteral("左上角"), "an empty look-at follows the camera it moved to", pTable->lookAtOf(nOther));
    pCam->setCurrentIndex(0 == pCam->findData(strCamRef) ? 1 : 0);   // 20261026 ZJH 再换走（看哪个 Mark 已填：不再动）
    pump(50);
    expect(pTable->lookAtOf(nOther) == QStringLiteral("左上角"), "a filled look-at stays when the camera changes again");
    expect(pTable->statusText().contains(QStringLiteral("都在看")), "two cameras looking at the same mark are pointed out", pTable->statusText());
    // 20261027 ZJH 已配对的行（点 1 或 2 上的对象）改成目标+对象：重给空着的点号（3 已被上料行占了 → 4）
    int nObj = -1;   // 20261027 ZJH 一行对象
    for (int i = 0; i < pTable->rowCount(); ++i) {
        if (pTable->roleOf(i) == qa::AsmRole::Object) {
            nObj = i;
            break;
        }
    }
    expect(nObj >= 0 && pTable->setRole(nObj, qa::AsmRole::TargetRef), "a paired object row becomes a target+object");
    expect(nObj >= 0 && pTable->pointOf(nObj) == 4, "it moves to the next free point", QString::number(nObj >= 0 ? pTable->pointOf(nObj) : -1));
    return g_nFails == 0 ? 0 : 1;
}

// 20261102 ZJH 第 2 刀 P1（对照 A8）场景 inspref：检查器「拍照定位·对象」页的基准段——不进向导也能设基准（新建方案建出的上料工位原来是死路）。
// 只在这个工步、有目标+对象位置时露；没装配上灰着；用图像中心 / 敲三个数离开就写（没有「填入」）、交回的是状态里那份的标识；
// 和现在一样不写（不进栈、不记审计）；只改一个框不离开，停手 0.8 s 自己写；动作在跑时灰着；卡片顶上「未设基准」那句设了就没了
int scenarioInspRef() {
    struct Fake {
        bool bRuntime = false;      // 20261102 ZJH 装配上了没有
        bool bBusy = false;         // 20261102 ZJH 动作在跑
        QString strOwner = QStringLiteral("assets/φ12");   // 20261102 ZJH 此刻运行时那份引擎变量是谁的（换配方 = 换它）
        qa::AsmVarsData vars;       // 20261102 ZJH 假引擎变量（基准写在这里）
        int nSet = 0;               // 20261102 ZJH 设基准钩子被调了几次
        QString strOwnerSeen;       // 20261102 ZJH 钩子收到的标识
    };
    auto* pF = new Fake();   // 20261102 ZJH 故意不释放（_Exit 退出，不走析构）
    const QString strPosSt = kAsm + QStringLiteral("·上料1");   // 20261102 ZJH 位置工位名
    qa::AssemblyDef def;
    qa::AsmPosition pos;
    pos.strName = QStringLiteral("上料1");
    pos.strCamera = QStringLiteral("相机1");
    pos.eRole = qa::AsmRole::TargetRef;
    pos.nPoint = 1;
    pos.strStation = strPosSt;
    def.vecPositions.push_back(pos);
    AssemblyHooks h;
    h.fnStatus = [pF](const QString&) {
        AsmStatusView v;
        v.bHasRuntime = pF->bRuntime;
        v.bLineRunning = pF->bRuntime;
        v.bBusy = pF->bBusy;
        v.vars = pF->vars;
        v.strVarsOwner = pF->strOwner;
        return v;
    };
    h.fnSetReference = [pF, strPosSt](const QString&, const QString& strOwner, const QString&, const quartz::align::Pose& pose, QString* pErr) {
        ++pF->nSet;
        pF->strOwnerSeen = strOwner;
        if (strOwner != pF->strOwner) {   // 20261102 ZJH 照运行时：不是这份就拒
            if (pErr) *pErr = QStringLiteral("换过配方了");
            return false;
        }
        pF->vars.mapRefs.insert(strPosSt, qa::AsmRefPose{pose.dX, pose.dY, pose.dDeg, QStringLiteral("相机1")});
        return true;
    };
    h.fnImageSize = [](const QString&) { return QSize(1000, 800); };
    auto* pInsp = new AsmInspector();
    pInsp->setHooks(h);
    pInsp->setStation(kAsm, def);
    pInsp->resize(360, 900);
    pInsp->show();
    pump(100);
    expect(!pInsp->refShown(), "no node selected: no reference section");
    pInsp->setNode(qa::trunk::kCapTarget);
    pump(50);
    expect(!pInsp->refShown(), "target capture page: no reference section");
    pInsp->setNode(qa::trunk::kCapObject);
    pump(50);
    expect(pInsp->refShown(), "object capture page: the reference section is shown");
    AsmRefPanel* pPanel = pInsp->refPanel();
    const QString strPos = QStringLiteral("上料1");
    expect(pPanel->rowText(strPos).contains(QStringLiteral("还没设基准")), "row says not set", pPanel->rowText(strPos));
    expect(!pPanel->pressUi(strPos, 1) && !pPanel->spinsEnabled(strPos), "greyed until the station is assembled");
    pF->bRuntime = true;
    pump(1300);   // 20261102 ZJH 检查器每秒轮询一次
    expect(pPanel->spinsEnabled(strPos), "enabled once assembled");
    expect(pPanel->leaveSpinUi(strPos) && pF->nSet == 0 && !pPanel->hasPendingEdit(), "leaving an untouched box writes nothing (no (0, 0, 0) reference)");
    expect(pPanel->pressUi(strPos, 1), "use the image centre");
    pump(50);
    qa::AsmRefPose r = pF->vars.mapRefs.value(strPosSt);
    expect(pF->nSet == 1 && pF->strOwnerSeen == QStringLiteral("assets/φ12") && r.dX == 499.5 && r.dY == 399.5 && r.dDeg == 0.0,
           "hook got the image centre and the owner from the status", QStringLiteral("%1 %2 %3,%4").arg(pF->nSet).arg(pF->strOwnerSeen).arg(r.dX).arg(r.dY));
    expect(pInsp->refNoteText().contains(QStringLiteral("499.500")), "the note says what was set", pInsp->refNoteText());
    expect(pPanel->rowText(strPos).contains(QStringLiteral("(499.500, 399.500, 0.000°)")), "row shows the reference", pPanel->rowText(strPos));
    expect(pPanel->typeSpinsUi(strPos, 499.5, 399.5, 0.0), "type the same numbers and leave");
    pump(50);
    expect(pF->nSet == 1, "same numbers: nothing written (no undo step, no audit)", QString::number(pF->nSet));
    // 20261102 ZJH 变异 M7：改了又改回去再离开——改过（dirty）但和现在的基准一样：照样不写
    expect(pPanel->nudgeSpinUi(strPos, 0, 500.0) && pPanel->nudgeSpinUi(strPos, 0, 499.5) && pPanel->leaveSpinUi(strPos), "change a box and change it back, then leave");
    pump(50);
    expect(pF->nSet == 1 && !pPanel->hasPendingEdit(), "changed back to the same reference: nothing written", QString::number(pF->nSet));
    expect(pPanel->typeSpinsUi(strPos, 120.0, 80.0, 1.5), "type new numbers and leave");
    pump(50);
    r = pF->vars.mapRefs.value(strPosSt);
    expect(pF->nSet == 2 && r.dX == 120.0 && r.dY == 80.0 && r.dDeg == 1.5, "written on leaving the box, no fill-in button", QString::number(pF->nSet));
    expect(pPanel->nudgeSpinUi(strPos, 0, 121.0), "change one box without leaving");
    pump(300);
    expect(pF->nSet == 2 && pPanel->hasPendingEdit(), "not written while still editing", QString::number(pF->nSet));
    pump(900);
    r = pF->vars.mapRefs.value(strPosSt);
    expect(pF->nSet == 3 && r.dX == 121.0 && r.dY == 80.0 && !pPanel->hasPendingEdit(), "written after 0.8 s idle", QString::number(pF->nSet));
    pF->bBusy = true;
    pump(1300);
    expect(!pPanel->spinsEnabled(strPos) && !pPanel->pressUi(strPos, 1), "greyed while an action runs");
    pF->bBusy = false;
    pump(1300);
    expect(pPanel->spinsEnabled(strPos), "enabled again after the action");
    // 20261102 ZJH 评审 Spec a1：换了配方、界面还没刷到——敲数离开交的是显示的那份，运行时拒、不写进新配方
    pF->strOwner = QStringLiteral("assets/φ16");
    const int nSetBefore = pF->nSet;
    expect(pPanel->typeSpinsUi(strPos, 50.0, 60.0, 0.0), "type after a recipe switch the panel has not seen yet");
    pump(50);
    expect(pF->nSet == nSetBefore + 1 && pF->strOwnerSeen == QStringLiteral("assets/φ12"), "the shown owner is sent", pF->strOwnerSeen);
    expect(pF->vars.mapRefs.value(strPosSt).dX == 121.0, "the new recipe's reference is not overwritten");
    expect(pInsp->refNoteText().contains(QStringLiteral("没设上")), "the note says it was not set", pInsp->refNoteText());
    // 20261102 ZJH 刷到新配方后：改了没写的数作废，之后照常写进新配方
    expect(pPanel->nudgeSpinUi(strPos, 0, 70.0), "start typing");
    pF->strOwner = QStringLiteral("assets/φ20");
    pump(300);
    pPanel->refresh();   // 20261102 ZJH 刷到又换了一次（owner 变了）
    expect(!pPanel->hasPendingEdit(), "an edit pending across a recipe switch is dropped");
    pump(1000);
    expect(pF->nSet == nSetBefore + 1, "the dropped edit is never written", QString::number(pF->nSet));
    // 20261102 ZJH 卡片顶上的「未设基准」：装配上且没设才说；设了 / 没装配上（不能断言没设）/ 别的卡片不说
    AsmStatusView v;
    v.bHasRuntime = true;
    expect(asmRefMissingLine(qa::trunk::kCapObject, def, v).contains(QStringLiteral("上料1")), "object card names the missing reference",
           asmRefMissingLine(qa::trunk::kCapObject, def, v));
    expect(asmRefMissingLine(qa::trunk::kCapTarget, def, v).isEmpty(), "other cards say nothing");
    v.bHasRuntime = false;
    expect(asmRefMissingLine(qa::trunk::kCapObject, def, v).isEmpty(), "not assembled: say nothing");
    v.bHasRuntime = true;
    v.vars = pF->vars;
    expect(asmRefMissingLine(qa::trunk::kCapObject, def, v).isEmpty(), "set: the line is gone");
    return g_nFails == 0 ? 0 : 1;
}

// 20261027 ZJH A2-a2b 场景 tablecorner：阶段板位置表某一行的定位方式改成找顶点 → 应用 → 方案里那个位置工位的定位节点是 FindCorner；改回 → ShapeMatch（20261102 ZJH 第 3 刀前是 BvRoughLocate）
int scenarioTableCorner() {
    auto* pRig = new AsmUiRig();   // 20261027 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    for (const QString& strLoc : {QStringLiteral("corner"), QString()}) {
        expect(pTable->setLocator(0, strLoc), "pick the locator", strLoc);
        expect(pTable->applyNow(), "table applied", pTable->statusText());
        qa::AssemblyDef d;
        const qv::StationDef* pSt = pRig->sol.station(kAsm);
        expect(pSt && qa::assemblyDefOf(*pSt, &d, nullptr) && !d.vecPositions.isEmpty() && d.vecPositions.at(0).strLocator == strLoc, "locator in the solution", strLoc);
        if (d.vecPositions.isEmpty()) return 1;
        const qv::StationDef* pPos = pRig->sol.station(d.vecPositions.at(0).strStation);
        const QString strWant = strLoc.isEmpty() ? QStringLiteral("ShapeMatch") : QStringLiteral("FindCorner");
        expect(pPos && pPos->flow.node(QStringLiteral("Mark")) && pPos->flow.node(QStringLiteral("Mark"))->strType == strWant, "locating node type follows", strWant);
        pump(300);   // 20261027 ZJH 方案重铺回表格
        const auto* pLoc = qobject_cast<QComboBox*>(pTable->cellWidgetForTest(0, AsmPositionTable::ColLocator));
        expect(pLoc && pLoc->currentData().toString() == strLoc, "the table shows the applied locator", pLoc ? pLoc->currentData().toString() : QStringLiteral("-"));
    }
    // 20261027 ZJH 改了就生效：选了不按应用，停手之后照样进方案
    expect(pTable->setLocator(0, QStringLiteral("corner")), "pick find corner again");
    pump(1800);
    {
        qa::AssemblyDef d;
        const qv::StationDef* pSt = pRig->sol.station(kAsm);
        expect(pSt && qa::assemblyDefOf(*pSt, &d, nullptr) && !d.vecPositions.isEmpty() && d.vecPositions.at(0).strLocator == QStringLiteral("corner"),
               "the locator reaches the solution after the pause");
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261010 ZJH 父进程一侧：起子进程跑一个场景
// 20261026 ZJH 改走共用的两段等待（见 UiChildSupport.h）
int runAsmUiChildProcess(const QString& strScenario, QString* pOut) {
    return quartz::test::runUiChildProcess(QStringLiteral("--asm-ui-child"), strScenario, pOut);   // 20261026 ZJH 子进程退出码或 kUiChild* 负码
}

// 20261026 ZJH 两段等待的自测场景 exitstall：打出结论行之后不退（模拟 10-26 抓到的「PASS 之后卡在 DLL 卸载里」），不返回
int scenarioExitStall() {
    quartz::test::uiChildPrintVerdict(0, "exitstall");   // 20261026 ZJH 与入口末尾同一个函数打的结论行
    // 20261026 ZJH 不退：等父进程第二段超时杀掉；最多睡 120 s（父进程中途被杀时不留孤儿进程）
    for (int i = 0; i < 120; ++i) QThread::msleep(1000);
    quartz::test::uiChildExit(99);     // 20261026 ZJH 没人来杀：自己走（99 = 不该走到这里）
}

// 20261026 ZJH 两段等待的自测场景 verdictthenmore：一条 expect 的文案恰好等于场景名（打出「FAIL verdictthenmore」），之后场景还跑 3 s、
// 每 0.5 s 打一行——总时长超过自测给的宽限（1.5 s），但每段间隔都在宽限内：父进程每来一行就作废重来，不能从撞名那行起算第二段（否则误报 -104）。
// 撞名之后静默超过宽限的，父进程分不出「打完结论卡在退出」还是「还在跑」，照报 -104（撞名的多半是 expect 失败行，场景本来就红）
int scenarioVerdictThenMore() {
    std::printf("FAIL verdictthenmore\n");   // 20261026 ZJH 与结论行一模一样的一行（expect 文案撞名）
    std::fflush(stdout);                     // 20261026 ZJH 让父进程马上看到
    // 20261026 ZJH 场景还在跑：6 次、每次 0.5 s 后打一行进度
    for (int i = 0; i < 6; ++i) {
        QThread::msleep(500);                         // 20261026 ZJH 间隔小于宽限
        std::printf("ok   more work %d\n", i);       // 20261026 ZJH 之后又有输出
        std::fflush(stdout);
    }
    return 0;                                // 20261026 ZJH 场景本身算过（入口打 PASS）
}

// 20261026 ZJH 两段等待的自测场景 runstall：场景里卡住、一直不打结论行，不返回
int scenarioRunStall() {
    std::printf("ok   started\n");     // 20261026 ZJH 打一行进度（父进程收得到）
    std::fflush(stdout);
    // 20261026 ZJH 不打结论：等父进程第一段超时杀掉；最多睡 120 s（父进程中途被杀时不留孤儿进程）
    for (int i = 0; i < 120; ++i) QThread::msleep(1000);
    quartz::test::uiChildExit(99);     // 20261026 ZJH 没人来杀：自己走（不打结论行；99 = 不该走到这里）
}

// 20261026 ZJH 收尾自测场景 exitcode：返回 3（入口打 FAIL 行、终止本进程交 3）——核终止本进程之后结论行与退出码都交得到父进程
int scenarioExitCode() {
    std::printf("ok   about to fail with 3\n");   // 20261026 ZJH 结论行之前的一行输出
    return 3;                                     // 20261026 ZJH 非零退出码（父进程要原样拿到）
}

// 20261026 ZJH 收尾自测场景 exitrace：把 10-26 那次卡死的两个条件放大——
// ① 15 个 1 ms 的精确定时器：Qt 在 Windows 上用 timeSetEvent，WINMM 线程每毫秒往主线程投递 15 次（每次拿主线程投递队列的锁）；
// ② 收尾前刚登记的动画：startAnimations 的排队调用还没执行，主线程的 thread_local QAnimationTimer 带着待投递事件进收尾。
// 走 std::_Exit 时，WINMM 线程在锁里被杀、QAnimationTimer / QUnifiedTimer 析构去拿那把锁 → 永久卡住；走 uiChildExit 不跑这些析构。
// 套件里只跑一次冒烟（用例「ui-child-exit: the race-amplifying scenario …」）；要打红对照：临时把 uiChildExit 里的 TerminateProcess 去掉
//（退回 std::_Exit），并发连跑本场景几百次、量「结论行 → 进程退出」的延迟——10-26 实测 120 次卡 2 次，恢复后 600 次 0 次
int scenarioExitRace() {
    auto* pHost = new QObject;                    // 20261026 ZJH 定时器与动画的父对象（故意不释放：收尾不走析构）
    for (int i = 0; i < 15; ++i) {                // 20261026 ZJH 15 个：每进程 16 个多媒体定时器名额，留一个给动画驱动
        auto* pTimer = new QTimer(pHost);         // 20261026 ZJH 空转的精确定时器（不接槽：只要 WINMM 线程不停地投递）
        pTimer->setTimerType(Qt::PreciseTimer);   // 20261026 ZJH 精确定时器才走 timeSetEvent（WINMM 线程）
        pTimer->setInterval(1);                   // 20261026 ZJH 1 ms：每毫秒投递一次
        pTimer->start();                          // 20261026 ZJH 开转
    }
    // 20261026 ZJH 登记一个循环动画并开起来（动画驱动是 16 ms 的精确定时器；登记时排一个 startAnimations 到 QAnimationTimer 上）
    auto fnStartAnim = [pHost] {
        auto* pAnim = new QVariantAnimation(pHost);   // 20261026 ZJH 随 pHost 留着
        pAnim->setStartValue(0.0);                    // 20261026 ZJH 值域随便取（不接槽）
        pAnim->setEndValue(1.0);
        pAnim->setDuration(1000);                     // 20261026 ZJH 1 s 一圈
        pAnim->setLoopCount(-1);                      // 20261026 ZJH 一直转
        pAnim->start();                               // 20261026 ZJH 登记到本线程的 QAnimationTimer
    };
    fnStartAnim();                                // 20261026 ZJH 第一个：让动画驱动转起来
    pump(300);                                    // 20261026 ZJH 让定时器与动画跑起来
    fnStartAnim();                                // 20261026 ZJH 收尾前再登记一个：排队的 startAnimations 还没执行
    return 0;                                     // 20261026 ZJH 入口照常打 PASS、收尾
}


// 20261013 ZJH Q9c-T6 场景 boardpick：有拾取段的装配工位——阶段板露拾取行、主干说明写模板名、门与拾取卡片在；没记抓取位先示教回 NG 说先记；
// 记抓取位（审计、抓取位一句话）→ 移开后拾取示教（用掉抓取位、示教一槽）→ 拾取（料没动：抓取位姿 = 记下的位姿；「最近结果」说料偏差）；
// 拍料 / 拾取求解卡片逐行；位置表：料行点号框 1–2、摘要不数料、对象改料给空着的 Mark 序号、加一行不把料当成对象
int scenarioBoardPick() {
    auto* pRig = new AsmUiRig(false, true);   // 20261013 ZJH 故意不释放（_Exit 退出，不走析构）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    expect(pBoard != nullptr, "board exists");
    if (!pBoard) return 1;
    pump(400);
    const int nW0 = pRig->pWin->width();   // 20261013 ZJH Q9c 评审 B-M11：窗口实宽
    expect(pBoard->pickRowShown(), "pick row shown with a pick section");
    expect(pBoard->headNoteText().contains(QStringLiteral("「引导对位 + 拾取")), "head note names the template", pBoard->headNoteText());
    expect(pBoard->gateTitles().join(QLatin1Char('|')).contains(qa::trunk::kGatePick), "pick gate on the board", pBoard->gateTitles().join(QLatin1Char('|')));
    expect(pBoard->cardNodes().contains(qa::trunk::kCapPart) && pBoard->cardNodes().contains(qa::trunk::kPickSolve), "pick cards on the board",
           pBoard->cardNodes().join(QLatin1Char('|')));
    // 20261013 ZJH 没记抓取位就示教：拾取示教回 NG、说先记抓取位
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::PickTeach), "teach fired without a grip");
    expect(pumpUntil([pBoard] { return pBoard->lastText().contains(QStringLiteral("先记抓取位")); }, 3000), "teach without a grip asks for one", pBoard->lastText());
    // 20261013 ZJH 中枢忙时记不了（借不到）：灰着说原因
    pRig->bForceBusy = true;
    expect(pumpUntil([pBoard] { return !pBoard->recordGripEnabled(); }, 3000), "record grip greyed while busy", pBoard->recordGripTip());
    expect(pBoard->recordGripTip().contains(QStringLiteral("忙")), "tip says busy", pBoard->recordGripTip());
    pRig->bForceBusy = false;
    // 20261013 ZJH Q9c 评审 B-S2：抓取位来源是当前位姿时「记抓取位」灰、说停在抓取位直接示教（照「记 → 移开 → 示教」做，槽里存的是移开后的位姿）
    //（上面刚解除忙：按钮还灰着，要等到说明换成「当前位姿」才算这一条）
    pRig->pRt->setNodeParam(qa::trunk::kPickSolve, QStringLiteral("gripSource"), 0);
    expect(pumpUntil([pBoard] { return !pBoard->recordGripEnabled() && pBoard->recordGripTip().contains(QStringLiteral("当前位姿")); }, 3000),
           "record grip greyed and the tip says the source is the current pose", pBoard->recordGripTip());
    pRig->pRt->setNodeParam(qa::trunk::kPickSolve, QStringLiteral("gripSource"), 1);
    // 20261013 ZJH 机械手停在抓料的位置：记抓取位
    pRig->pStage->setAxis(quartz::align::Axis3{1.5, -2.0, 0.5});
    expect(pumpUntil([pBoard] { return pBoard->recordGripEnabled(); }, 3000), "record grip enabled", pBoard->recordGripTip());
    expect(pBoard->clickRecordGrip(), "grip recorded", pBoard->hintText());
    expect(pumpUntil([pBoard] { return pBoard->gripText().contains(QStringLiteral("抓取位已记 (1.5000, -2.0000, 0.5000°)")); }, 3000),
           "grip line shows the recorded pose", pBoard->gripText());
    expect(auditCount(QStringLiteral("记抓取位/装配1")) == 1, "grip audited once");
    // 20261013 ZJH 移开再示教：用掉记下的抓取位、示教一槽
    pRig->pStage->setAxis(quartz::align::Axis3{});
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::PickTeach), "teach fired");
    expect(pumpUntil([pBoard] { return pBoard->gripText() == QStringLiteral("抓取位没记 · 已示教 1 槽"); }, 3000), "teach used up the grip and filled one slot",
           pBoard->gripText());
    // 20261013 ZJH 拾取：料没动，抓取位姿就是示教时记下的
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::Pick), "pick fired");
    expect(pumpUntil([pBoard] { return pBoard->lastText().contains(QStringLiteral("料偏差")); }, 3000), "last result names the part deviation", pBoard->lastText());
    const qa::AsmVarsData d = pRig->pRt->vars().snapshot();
    expect(d.pick.bHasLast && std::abs(d.pick.axisLast.dX - 1.5) < 1e-6 && std::abs(d.pick.axisLast.dY + 2.0) < 1e-6 && std::abs(d.pick.axisLast.dD - 0.5) < 1e-6,
           "part did not move: the pick pose is the taught grip",
           QStringLiteral("(%1, %2, %3)").arg(d.pick.axisLast.dX).arg(d.pick.axisLast.dY).arg(d.pick.axisLast.dD));
    const QString strSolve = pBoard->cardLines(qa::trunk::kPickSolve).join(QLatin1Char('|'));
    expect(strSolve.contains(QStringLiteral("抓取位姿 (1.5000, -2.0000, 0.5000°) · 槽 0")) && strSolve.contains(QStringLiteral("料偏差")),
           "pick-solve card shows the pick pose and the part deviation", strSolve);
    const QString strCap = pBoard->cardLines(qa::trunk::kCapPart).join(QLatin1Char('|'));
    expect(strCap.startsWith(QStringLiteral("Mark 1 · 料1")), "capture-part card lists the part mark by its index", strCap);
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261013 ZJH Q9c-T7 设了就存截图（用例本身不依赖）
    if (!strShotDir.isEmpty()) {
        QDir().mkpath(strShotDir);
        pRig->pWin->grab().save(strShotDir + QStringLiteral("/q9c-board-pick.png"));   // 20261013 ZJH 阶段板：拾取行、拍料与拾取求解卡片
    }
    // 20261013 ZJH 位置表（行：目标1、对象1、目标2、对象2、料1）
    AsmPositionTable* pTable = pBoard->positionTable();
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    expect(pTable->roleOf(4) == qa::AsmRole::Part && pTable->pointEditable(4), "part row: role part, point box editable");
    pTable->setPoint(4, 5);
    expect(pTable->pointOf(4) == 2, "part point box stops at 2", QString::number(pTable->pointOf(4)));
    expect(pTable->summaryText().contains(QStringLiteral("5 个位置 · 2 点")), "summary does not count the part as a point", pTable->summaryText());
    expect(pTable->setRole(3, qa::AsmRole::Part), "object 2 becomes a part");
    expect(pTable->pointOf(3) == 1, "the new part gets the free mark index 1", QString::number(pTable->pointOf(3)));
    expect(pTable->setRole(3, qa::AsmRole::Object), "back to object");
    expect(pTable->pointOf(3) == 2, "the object pairs with target 2 again", QString::number(pTable->pointOf(3)));
    // 20261013 ZJH 删掉对象2（点 2 只剩目标，料是 Mark 2）再加一行：补的是点 2 的对象——料不当成点 2 的对象
    expect(pTable->removeRow(3), "remove object 2");
    expect(pTable->addRow(), "add a row");
    const int nNew = pTable->rowCount() - 1;
    expect(pTable->roleOf(nNew) == qa::AsmRole::Object && pTable->pointOf(nNew) == 2, "new row fills the object of point 2",
           QString::number(static_cast<int>(pTable->roleOf(nNew))) + QStringLiteral(" / ") + QString::number(pTable->pointOf(nNew)));
    // 20261013 ZJH 去掉点 2（料还是 Mark 2）：摘要只剩 1 点——料的序号不算点号
    expect(pTable->removeRow(nNew) && pTable->removeRow(2), "remove point 2");
    expect(pTable->summaryText().contains(QStringLiteral("3 个位置 · 1 点")), "summary counts only paired points", pTable->summaryText());
    // 20261013 ZJH Q9c 评审 B-M11：换到没有拾取段的工位，拾取行藏回去；换回来又露；窗口没被撑宽
    pBoard->setStation(QStringLiteral("装配X"), qa::AssemblyDef());
    pump(100);
    expect(!pBoard->pickRowShown(), "pick row hidden on a station without a pick section");
    // 20261013 ZJH Q9c 评审 B-M6：贴装、关了复检——阶段 4 没有「＋」（贴后质检只在复检时跑，挂上去校验也会拒）；阶段 1 照样有
    qa::AssemblyDef dPlaceNoRecheck;
    dPlaceNoRecheck.strTemplate = qa::kAsmTemplatePlace;
    dPlaceNoRecheck.sections.bRecheck = false;
    pBoard->setStation(QStringLiteral("装配X"), dPlaceNoRecheck);
    pump(100);
    expect(pBoard->canAddSlot(1) && !pBoard->canAddSlot(4), "place without recheck: a slot only in stage 1");
    pBoard->setStation(kAsm, pRig->pRt->def());
    pump(200);
    expect(pBoard->pickRowShown(), "pick row back on the pick station");
    expect(pRig->pWin->width() == nW0, "window not widened by the pick row", QString::number(pRig->pWin->width()));
    // 20261013 ZJH 只拾取的工位（单独一张表）：加一行先加料（下一个 Mark 序号），两个都有了加标定点
    auto* pPickTab = new AsmPositionTable();   // 20261013 ZJH 故意不释放
    qa::AssemblyDef dPick;
    dPick.strTemplate = qa::kAsmTemplatePick;
    qa::AsmPosition part;
    part.strName = QStringLiteral("料1");
    part.strCamera = QStringLiteral("相机3");
    part.eRole = qa::AsmRole::Part;
    part.nPoint = 1;
    part.strStation = QStringLiteral("拾取1·料1");
    dPick.vecPositions = {part};
    pPickTab->setCameras({QStringLiteral("相机1"), QStringLiteral("相机3")});
    pPickTab->setDef(QStringLiteral("拾取1"), dPick);
    expect(pPickTab->addRow() && pPickTab->roleOf(1) == qa::AsmRole::Part && pPickTab->pointOf(1) == 2, "pick-only: first added row is part Mark 2",
           QString::number(static_cast<int>(pPickTab->roleOf(1))) + QStringLiteral(" / ") + QString::number(pPickTab->pointOf(1)));
    expect(pPickTab->addRow() && pPickTab->roleOf(2) == qa::AsmRole::Calib && pPickTab->pointOf(2) == 0, "pick-only: then a calib point",
           QString::number(static_cast<int>(pPickTab->roleOf(2))) + QStringLiteral(" / ") + QString::number(pPickTab->pointOf(2)));
    return g_nFails == 0 ? 0 : 1;
}

// 20261013 ZJH Q9c-T6 场景 inspectorpick：示教一槽后点「拾取求解」卡片——检查器有示教槽表（不分槽一行：时刻、抓取位姿）；开分槽变四行、说朝向；
// 选没示教的槽「清这一槽」灰着说原因；选示教过的：第一下只上膛（还在）、换一槽再换回来上膛作废、第二下才清（审计、那一行变「—」）
// 20261014 ZJH Q10c-T4 场景 acqimport：设备窗口「采集序列」页——列出方案里的序列（可用 / 有问题）；导入 .seq（名字取文件名）多一行；
// 同名没让覆盖不动、让覆盖换掉；坏 JSON 点名、方案不动
// 20261025 ZJH P2-b3a 场景 deviceundo（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b3 细则」）：设备窗口改的进撤销栈——
// 即时相机参数撤销直接下发旧值（不重装）、连拖合成一步；结构参数整步快照；撤之前先把防抖中的写掉；工位表、加相机、导入采集序列能撤；生产态不登记
int scenarioDeviceUndo() {
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("dev")));   // 20261025 ZJH 故意不释放（窗口引用它）
    pSol->stations << qv::Solution::makeInspectionStation(QStringLiteral("S1"), {QStringLiteral("Cam1")});
    pSol->cameras.insert(QStringLiteral("Cam1"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")},
                                                             {QStringLiteral("features"), QJsonObject{{QStringLiteral("ExposureTime"), 8000}}}});
    pSol->clearDirty();
    struct FakeCam { QMap<QString, QString> mapVals; int nApply = 0; int nRebuild = 0; bool bReject = false; int nStructRestore = 0; qint64 nMs = 0; };   // 20261025 ZJH 假相机：参数现值、下发次数、重装次数、此刻拒收；结构还原次数、假钟
    auto* pCam = new FakeCam();   // 20261025 ZJH 故意不释放（钩子引用它）
    pCam->mapVals = {{QStringLiteral("ExposureTime"), QStringLiteral("8000")}, {QStringLiteral("Gain"), QStringLiteral("1")}, {QStringLiteral("Width"), QStringLiteral("1280")}};
    DeviceHooks dh;
    dh.fnFeatureInfo = [pCam](const QString&, const QString& strKey, qv::FeatureInfo* pOut, QString*) {
        if (!pCam->mapVals.contains(strKey)) return false;
        pOut->strValue = pCam->mapVals.value(strKey);
        pOut->strAccess = QStringLiteral("rw");
        pOut->bHasRange = true;
        pOut->strType = strKey == QStringLiteral("Width") ? QStringLiteral("int") : QStringLiteral("float");
        pOut->dMin = strKey == QStringLiteral("Width") ? 64 : 0;
        pOut->dMax = strKey == QStringLiteral("Width") ? 4096 : 1000000;
        pOut->dInc = strKey == QStringLiteral("Width") ? 1 : 0;
        return true;
    };
    dh.fnApplyLive = [pCam](const QString&, const QString& strKey, const QString& strValue, QString* pErr) {   // 20261025 ZJH 在线直写
        if (pCam->bReject) {   // 20261025 ZJH 模拟掉线
            if (pErr) *pErr = QStringLiteral("offline");
            return false;
        }
        ++pCam->nApply;
        pCam->mapVals[strKey] = strValue;
        return true;
    };
    dh.fnRebuild = [pCam](bool, QString*) { ++pCam->nRebuild; return true; };
    dh.fnRunning = [] { return false; };
    dh.fnEnumerate = [] { return QVector<qv::CameraInfo>{qv::CameraInfo{QStringLiteral("SN2"), QStringLiteral("M"), QStringLiteral("Fake")}}; };
    auto* pWin = new DeviceWindow(*pSol, dh, nullptr);   // 20261025 ZJH 故意不释放
    auto* pSession = new UndoSession(*pSol);             // 20261025 ZJH 故意不释放
    pWin->setUndoSession(pSession);
    pSession->setAfterRestoreFn([pWin, pCam](bool bStructural, QString*) {   // 20261025 ZJH 同组合根：（结构变了先重装——这里只记次数）再轻量重读设备窗口
        if (bStructural) ++pCam->nStructRestore;
        pWin->refreshAfterUndo(bStructural);
        return true;
    });
    int* pnUndoRedo = new int(0);   // 20261025 ZJH 窗口里按快捷键走到宿主的次数（故意不释放）
    pWin->setUndoRedoFn([pSession, pnUndoRedo](bool bUndo, bool* pOk) {   // 20261025 ZJH 组合根走主窗口那条路；这里直接调会话
        ++*pnUndoRedo;
        QString strW;
        const bool bDone = bUndo ? pSession->undo(&strW) : pSession->redo(&strW);
        if (pOk) *pOk = bDone && strW.isEmpty();
        return bDone ? pSession->lastStepText() : strW;
    });
    pSession->setClockFn([pCam] { return pCam->nMs; });   // 20261025 ZJH 假钟：合并看给定的时刻，不赌真实时长
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pWin->open();
    pump(250);
    auto snap = [pSession] { return pSession->currentSnapshot(); };
    QListWidget* pCams = pWin->cameraListForTest();
    for (int i = 0; pCams && i < pCams->count(); ++i) {
        if (pCams->item(i)->data(Qt::UserRole).toString() == QStringLiteral("Cam1")) pCams->setCurrentRow(i);
    }
    pump(150);
    QTableWidget* pFeat = pWin->featureTableForTest();
    const auto fnEditor = [pFeat](const QString& strKey) -> QWidget* {   // 20261025 ZJH 按相机节点名找那一行的编辑器（新值列）
        for (int r = 0; pFeat && r < pFeat->rowCount(); ++r) {
            if (pFeat->item(r, 0) && pFeat->item(r, 0)->toolTip() == strKey) return pFeat->cellWidget(r, 3);
        }
        return nullptr;
    };
    auto* pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    auto* pWidth = qobject_cast<QSpinBox*>(fnEditor(QStringLiteral("Width")));
    expect(pExp && pWidth, "exposure and width editors found");
    if (!pExp || !pWidth) return 1;
    QString strWhy;
    // 20261025 ZJH ① 即时参数：改曝光 → 相机 9000、方案 9000；撤销直接下发 8000、方案逐字节回去（8000 还是数）、不重装；重做回 9000
    const QByteArray ba0 = snap();
    pExp->setValue(9000);
    pump(500);
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("9000") && pSession->stack()->count() == 1, "exposure 9000 is live and recorded",
           pCam->mapVals.value(QStringLiteral("ExposureTime")));
    const QByteArray ba1 = snap();
    const int nRebuild0 = pCam->nRebuild;
    expect(pSession->undo(&strWhy), "undo the exposure", strWhy);
    pump(150);
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("8000") && snap() == ba0, "undo sends 8000 back to the camera, solution byte for byte",
           pCam->mapVals.value(QStringLiteral("ExposureTime")));
    expect(pCam->nRebuild == nRebuild0 && pCam->nStructRestore == 0, "a live parameter undo does not reassemble");
    {
        auto* pExpNow = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));   // 20261025 ZJH 表跟上：编辑器摆回 8000
        expect(pExpNow && qRound(pExpNow->value()) == 8000, "the table follows the undo", pExpNow ? QString::number(pExpNow->value()) : QStringLiteral("no editor"));
    }
    expect(pSession->redo(&strWhy) && pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("9000") && snap() == ba1, "redo sends 9000 again", strWhy);
    // 20261025 ZJH ①b 相机此刻不收（掉线）：撤销照样把方案放回、交回告警（不挡住更早的撤销）；相机还是 9000；再重做方案回 9000
    pCam->bReject = true;
    expect(pSession->undo(&strWhy) && snap() == ba0 && strWhy.contains(QStringLiteral("offline")), "camera offline: the solution goes back with a warning", strWhy);
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("9000") && pSession->stack()->canRedo(), "the camera kept its value, the step is undone");
    pCam->bReject = false;
    expect(pSession->redo(&strWhy) && snap() == ba1, "redo after the offline undo", strWhy);
    // 20261025 ZJH ② 连着拖：9100、9200 两次落盘相隔 400 ms（假钟）——合成一步；紧接着改增益（别的键）单成一步；
    // 撤一下增益回去、曝光不动，再撤一下回到拖之前的 9000
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));   // 20261025 ZJH 撤 / 重做重读过表：编辑器换了
    auto* pGain = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("Gain")));
    if (!pExp || !pGain) { expect(false, "exposure / gain editors again"); return 1; }
    const int nCount = pSession->stack()->count();
    pCam->nMs = 10000;
    pExp->setValue(9100);
    pump(400);
    pCam->nMs = 10400;
    pExp->setValue(9200);
    pump(400);
    const QByteArray baG0 = snap();   // 20261025 ZJH 增益原来方案里没设：撤销要把键删掉（方案逐字节回去）
    pCam->nMs = 10500;
    pGain->setValue(2);
    pump(400);
    expect(pSession->stack()->count() == nCount + 2, "two quick edits of one parameter are one step, another parameter its own", QString::number(pSession->stack()->count() - nCount));
    expect(pSession->undo(&strWhy) && pCam->mapVals.value(QStringLiteral("Gain")) == QStringLiteral("1") && pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("9200")
               && snap() == baG0,
           "undo the gain only (the key that was not set is removed again)", pCam->mapVals.value(QStringLiteral("Gain")) + QStringLiteral(" / ") + pCam->mapVals.value(QStringLiteral("ExposureTime")));
    expect(pSession->undo(&strWhy) && pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("9000"), "undo goes back before the drag",
           pCam->mapVals.value(QStringLiteral("ExposureTime")));
    // 20261025 ZJH ③ 撤之前先把防抖中的写掉：改到 9500 不等落盘就撤——撤的正是它，回到 9000
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    if (!pExp) { expect(false, "exposure editor again 2"); return 1; }
    const QByteArray baBeforePending = snap();
    pExp->setValue(9500);
    expect(pSession->undo(&strWhy), "undo with an edit still pending", strWhy);
    pump(150);
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("9000") && snap() == baBeforePending, "the pending edit was recorded and undone",
           pCam->mapVals.value(QStringLiteral("ExposureTime")));
    // 20261025 ZJH ④ 结构参数：宽改 1024 → 整步快照；撤销方案逐字节回去
    pWidth = qobject_cast<QSpinBox*>(fnEditor(QStringLiteral("Width")));
    if (!pWidth) { expect(false, "width editor again"); return 1; }
    const QByteArray baW0 = snap();
    pWidth->setValue(1024);
    pump(500);
    expect(pSol->cameras.value(QStringLiteral("Cam1")).toObject().value(QStringLiteral("features")).toObject().value(QStringLiteral("Width")).toString() == QStringLiteral("1024"),
           "width 1024 written to the solution");
    const int nStruct0 = pCam->nStructRestore;
    expect(pSession->undo(&strWhy) && snap() == baW0, "undo a structural parameter: solution byte for byte", strWhy);
    expect(pCam->nStructRestore == nStruct0 + 1, "a structural parameter undo goes the structural way (reassemble)");
    {
        const int nRebuildW = pCam->nRebuild;   // 20261025 ZJH 评审 9：撤销那次已经重装了——改宽时排着的 1.5 s 结构重装作废，不再重装一次
        pump(1800);
        expect(pCam->nRebuild == nRebuildW, "the pending structural reassemble is dropped after the undo", QString::number(pCam->nRebuild - nRebuildW));
    }
    // 20261025 ZJH ④b 即时与结构参数一次落盘（曝光 + 宽一起改）：一整步快照、走结构还原；撤销方案逐字节回去
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    pWidth = qobject_cast<QSpinBox*>(fnEditor(QStringLiteral("Width")));
    if (!pExp || !pWidth) { expect(false, "exposure / width editors for the mixed flush"); return 1; }
    const QByteArray baMix0 = snap();
    const int nCountMix = pSession->stack()->index();   // 20261025 ZJH 按下标比（上一步撤过、挂在重做位：新登记截掉它，count 不变）
    const int nStructMix = pCam->nStructRestore;
    pCam->nMs = 30000;
    pExp->setValue(9300);
    pWidth->setValue(1100);
    pump(500);
    expect(pSession->stack()->index() == nCountMix + 1 && !pSession->stack()->canRedo(), "a live and a structural parameter in one flush are one step",
           QString::number(pSession->stack()->index() - nCountMix));
    expect(pSession->undo(&strWhy) && snap() == baMix0 && pCam->nStructRestore == nStructMix + 1, "the mixed step undoes the structural way, solution byte for byte", strWhy);
    // 20261025 ZJH ⑤ 工位表：改触发方式不等防抖就撤——先应用、登记，再撤回
    QTableWidget* pSt = pWin->stationTableForTest();
    auto* pMode = pSt ? qobject_cast<QComboBox*>(pSt->cellWidget(0, 2)) : nullptr;
    expect(pMode && pMode->count() > 1, "station trigger mode editor");
    if (pMode) {
        const QByteArray baSt0 = snap();
        const int nModeBefore = pMode->currentIndex();   // 20261025 ZJH 改之前的触发方式（撤销后表要摆回它）
        pMode->setCurrentIndex((nModeBefore + 1) % pMode->count());
        expect(pSession->undo(&strWhy), "undo a pending station edit", strWhy);
        pump(200);
        expect(snap() == baSt0, "the station edit was applied, recorded and undone: solution byte for byte");
        auto* pModeNow = qobject_cast<QComboBox*>(pSt->cellWidget(0, 2));   // 20261025 ZJH 变异 M41：还原后工位表按方案重读
        expect(pModeNow && pModeNow->currentIndex() == nModeBefore, "the station table follows the undo", pModeNow ? QString::number(pModeNow->currentIndex()) : QStringLiteral("none"));
    }
    // 20261025 ZJH ⑤b 工位表改了、没等 1.5 s 落盘就切生产态：照样登记；回调机态撤得回来
    pMode = pSt ? qobject_cast<QComboBox*>(pSt->cellWidget(0, 2)) : nullptr;   // 20261025 ZJH 撤销后表重建过
    expect(pMode && pMode->count() > 1, "station trigger mode editor again");
    if (pMode) {
        const QByteArray baSt1 = snap();
        const int nIdxSt = pSession->stack()->index();
        pMode->setCurrentIndex((pMode->currentIndex() + 1) % pMode->count());
        AppMode::instance().setMode(AppMode::Mode::Run);
        pump(1900);
        expect(pSession->stack()->index() == nIdxSt + 1 && !pSession->stack()->canRedo(), "a station edit made in setup is recorded although it is applied in run mode",
               QString::number(pSession->stack()->index() - nIdxSt));
        AppMode::instance().setMode(AppMode::Mode::Setup);
        pump(100);
        expect(pSession->undo(&strWhy) && snap() == baSt1, "and the station edit undoes after going back to setup", strWhy);
    }
    // 20261025 ZJH ⑥ 加相机（先不绑）→ 撤销：相机没了
    pWin->refresh();
    pump(200);
    QListWidget* pFound = pWin->foundListForTest();
    for (int i = 0; pFound && i < pFound->count(); ++i) {
        if (pFound->item(i)->data(Qt::UserRole).toString().contains(QStringLiteral("SN2"))) pFound->setCurrentRow(i);
    }
    const QByteArray baCam0 = snap();
    // 20261025 ZJH 评审 10：工位表改了一格、还在防抖就点「加入方案」——那一笔先写掉、自成一步（不然被末尾的重读丢掉）
    auto* pModeCam = pSt ? qobject_cast<QComboBox*>(pSt->cellWidget(0, 2)) : nullptr;
    if (pModeCam) pModeCam->setCurrentIndex((pModeCam->currentIndex() + 1) % pModeCam->count());
    const int nIdxCam = pSession->stack()->index();
    QTimer::singleShot(200, [] {   // 20261025 ZJH 「绑到哪个工位」：取消 = 先不绑
        if (auto* pDlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) pDlg->reject();
    });
    pWin->addFoundCameraForTest();
    pump(200);
    expect(pSol->cameras.size() == 2, "a camera added", QString::number(pSol->cameras.size()));
    expect(pSession->stack()->index() == nIdxCam + 2, "the pending station edit before it is its own step", QString::number(pSession->stack()->index() - nIdxCam));
    expect(pSession->undo(&strWhy) && pSol->cameras.size() == 1, "undo the added camera", strWhy);
    expect(pSession->undo(&strWhy) && snap() == baCam0, "undo the station edit made before it", strWhy);
    // 20261025 ZJH ⑦ 导入采集序列 → 撤销
    const QString strSeqDir = quartz::foundation::Paths::root() + QStringLiteral("/sequndo");
    QDir().mkpath(strSeqDir);
    {
        QFile f(strSeqDir + QStringLiteral("/新序列.seq"));
        if (f.open(QIODevice::WriteOnly)) f.write(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1", "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})");
    }
    const QByteArray baAcq0 = snap();
    expect(pWin->importAcqFileForTest(strSeqDir + QStringLiteral("/新序列.seq"), false), "a sequence imported");
    pump(100);
    expect(pSession->undo(&strWhy) && snap() == baAcq0, "undo the import: solution byte for byte", strWhy);
    // 20261025 ZJH ⑦b 设备窗口里按 Ctrl+Y / Ctrl+Z（顶层窗口，主窗口的快捷键管不到）：走宿主给的撤 / 重做
    QListWidget* pFocus = pWin->cameraListForTest();
    pWin->activateWindow();
    if (pFocus) pFocus->setFocus();
    pump(100);
    const int nKeys0 = *pnUndoRedo;
    QTest::keyClick(pFocus ? static_cast<QWidget*>(pFocus) : static_cast<QWidget*>(pWin), Qt::Key_Y, Qt::ControlModifier);
    pump(100);
    expect(*pnUndoRedo == nKeys0 + 1 && snap() != baAcq0, "Ctrl+Y in the device window redoes the import", QString::number(*pnUndoRedo - nKeys0));
    QTest::keyClick(pFocus ? static_cast<QWidget*>(pFocus) : static_cast<QWidget*>(pWin), Qt::Key_Z, Qt::ControlModifier);
    pump(100);
    expect(*pnUndoRedo == nKeys0 + 2 && snap() == baAcq0, "Ctrl+Z in the device window undoes it again");
    // 20261025 ZJH ⑨ 调机态改了、没等落盘就切生产态（组合根先切模式再关窗，关窗那次落盘已是生产态）：那一笔照样登记；回调机态撤得回来
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    if (!pExp) { expect(false, "exposure editor before the run toggle"); return 1; }
    const QByteArray baTog0 = snap();
    pCam->mapVals[QStringLiteral("ExposureTime")] = QStringLiteral("9400");   // 20261025 ZJH 评审 7：相机在窗口背后被改过（对位基线复位这类）、表上还是旧值——撤销下发的要是相机此刻的
    const QString strCamTog0 = pCam->mapVals.value(QStringLiteral("ExposureTime"));
    const int nCountTog = pSession->stack()->index();   // 20261025 ZJH 按下标比（导入那步撤过、挂在重做位）
    pCam->nMs = 40000;
    pExp->setValue(9600);
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(500);
    expect(pSession->stack()->index() == nCountTog + 1 && !pSession->stack()->canRedo(), "an edit made in setup is recorded although it is flushed in run mode",
           QString::number(pSession->stack()->index() - nCountTog));
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    expect(pSession->undo(&strWhy) && snap() == baTog0 && pCam->mapVals.value(QStringLiteral("ExposureTime")) == strCamTog0, "and undoes after going back to setup", strWhy);
    // 20261025 ZJH ⑧ 生产态改的：照样生效（相机、方案都是 7000），不登记
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    if (!pExp) { expect(false, "exposure editor in run mode"); return 1; }
    const int nCountRun = pSession->stack()->index();   // 20261025 ZJH 变异 M23：按下标比、且⑨撤掉的那步还在重做位（登记了会把它截掉，count 照样不变）
    const bool bRedoRun = pSession->stack()->canRedo();
    pCam->nMs = 50000;
    pExp->setValue(7000);
    pump(500);
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("7000")
               && pSol->cameras.value(QStringLiteral("Cam1")).toObject().value(QStringLiteral("features")).toObject().value(QStringLiteral("ExposureTime")).toString() == QStringLiteral("7000"),
           "run mode: the edit reaches the camera and the solution", pCam->mapVals.value(QStringLiteral("ExposureTime")));
    expect(bRedoRun && pSession->stack()->index() == nCountRun && pSession->stack()->canRedo(), "run mode: not recorded (the redo tail is untouched)",
           QString::number(pSession->stack()->index() - nCountRun));
    // 20261025 ZJH ⑩ 评审 8：方案里原是数 8000、相机是 8500，改成 8000——方案照旧是数（按文本比没写）；撤、重做之后方案逐字节回到改完的样子
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    QString strErrNum;
    pSol->restoreCameraFeature(QStringLiteral("Cam1"), QStringLiteral("ExposureTime"), QJsonValue(8000), &strErrNum);
    pCam->mapVals[QStringLiteral("ExposureTime")] = QStringLiteral("8500");
    pSession->clear(QString());   // 20261025 ZJH 方案在栈外改过（⑧ 生产态、上面直接写）：从这里重新开始
    pWin->refreshAfterUndo(false);
    pump(100);
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    if (!pExp) { expect(false, "exposure editor for the number case"); return 1; }
    pCam->nMs = 60000;
    pExp->setValue(8000);
    pump(500);
    const QByteArray baNum1 = snap();
    const auto fnPlanExp = [pSol] { return pSol->cameras.value(QStringLiteral("Cam1")).toObject().value(QStringLiteral("features")).toObject().value(QStringLiteral("ExposureTime")); };
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("8000") && fnPlanExp().isDouble() && pSession->canUndo(),
           "8000 reaches the camera, the plan keeps the number", pCam->mapVals.value(QStringLiteral("ExposureTime")));
    expect(pSession->undo(&strWhy) && pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("8500"), "undo sends 8500 back", strWhy);
    expect(pSession->redo(&strWhy) && snap() == baNum1 && fnPlanExp().isDouble(), "redo: the plan is still the number, byte for byte", strWhy);
    // 20261025 ZJH ⑪ 评审 9：改宽排着的结构重装到点时曝光还在 0.3 s 防抖里——先写掉曝光再重装（重装后重读参数表会清掉排着的行）
    pWidth = qobject_cast<QSpinBox*>(fnEditor(QStringLiteral("Width")));
    pExp = qobject_cast<QDoubleSpinBox*>(fnEditor(QStringLiteral("ExposureTime")));
    if (!pWidth || !pExp) { expect(false, "width / exposure editors for the reassemble race"); return 1; }
    pCam->nMs = 70000;
    pWidth->setValue(1200);   // 20261025 ZJH 0.3 s 后写进方案、再 1.5 s 后重装（约 1.8 s）
    pump(1650);
    pExp->setValue(8200);     // 20261025 ZJH 约 1.95 s 才落盘：结构重装在它前面到点
    pump(900);
    expect(pCam->mapVals.value(QStringLiteral("ExposureTime")) == QStringLiteral("8200"), "an exposure edit pending when the structural reassemble fires is written first",
           pCam->mapVals.value(QStringLiteral("ExposureTime")));
    return g_nFails;
}

// 20261025 ZJH P2-b4b2 场景 tplundo（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b4b 细则」）：模板页上的撤销——
// 拖出新框进草稿是一步、窗口撤销撤回去手柄跟着回；点了「重新框」还没拖出来时撤销只退出画框态（栈与草稿不动）；
// 掩模会话里撤销撤一笔（栈不动）、没笔可撤照实说、重做说先收会话，「完成」是一步、撤销把掩模草稿撤回去
int scenarioTplUndo() {
    auto* pRig = new AsmUiRig();   // 20261025 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strShape = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
    // 20261025 ZJH 第二个形状匹配：一个框都没有（框工具在它上面本来就是画框态）（20261029 ZJH 并列挂在图像源下面）
    const QString strShape2 = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy, true);
    pump(200);
    expect(!strShape.isEmpty() && !strShape2.isEmpty(), "two shape matches inserted", strWhy);
    if (strShape.isEmpty() || strShape2.isEmpty()) return 1;
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strShape);   // 20261025 ZJH 参考图（相对 recipes）
    const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QDir().mkpath(QFileInfo(strAbs).absolutePath());
    tplGrayImage(50).WriteImage("png", 0, strAbs.toStdString().c_str());
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("refImage"), strRel, pRig->registry, &strWhy), "refImage set", strWhy);
    const QVariantMap roi{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 100.0}, {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 400.0}};
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("modelRoi"), roi, pRig->registry, &strWhy), "modelRoi set", strWhy);
    expect(pRig->sol.setParam(kPlain, strShape2, QStringLiteral("modelRoi"), QVariantMap(), pRig->registry, &strWhy), "second shape match has no box", strWhy);   // 20261025 ZJH 缺省是 0,0,100,100
    TemplatePageHooks h;   // 20261025 ZJH 钩子同 tplpage（评估器换假的、没有生产图）
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();
        p->hoImage = tplGrayImage(80);
        return p;
    };
    h.fnPermitEdit = [] { return true; };
    h.fnUser = [] { return QStringLiteral("uichild"); };
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };
    h.strRecipesDir = quartz::foundation::Paths::recipes();
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261025 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);                                    // 20261025 ZJH 窗口收下当子部件
    pRig->pWin->setTemplatePage(pPage);
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放（同组合根：活得比编辑器久）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pCtl->setUndoSession(pSession, [] { return true; });
    pump(150);
    QPushButton* pBtnTpl = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));
    auto* pFooter = pRig->pWin->findChild<StatusFooter*>();
    expect(pBtnTpl && pFooter, "template segment and footer found");
    if (!pBtnTpl || !pFooter) return 1;
    pBtnTpl->click();
    pump(300);
    expect(pPage->focusEntry(kPlain, strShape, TplTool::Box), "entry focused with the box tool");
    expect(pumpUntil([&] { return pCtl->image().IsInitialized() && pCtl->lastEval().bRan; }, 10000), "image loaded and evaluated");
    pump(200);
    HalconView* pView = pPage->strip()->view();
    expect(!pView->roiDrawing(), "not drawing at the start (offscreen: handles do not attach, only the drawing mode and the shown box are checked)");
    bool bOk = false;
    QString strMsg;
    // 20261025 ZJH ① 拖出一个新框（视图发 roiDrawn，与松手同一条路）：进草稿是一步；窗口撤销撤回去、手柄回到线上的框；重做回来
    const int nIdx0 = pSession->stack()->index();
    emit pView->roiDrawn(QVariantMap{{QStringLiteral("r1"), 120.0}, {QStringLiteral("c1"), 120.0}, {QStringLiteral("r2"), 320.0}, {QStringLiteral("c2"), 420.0}});
    pump(200);
    expect(pCtl->draft().dirty() && pSession->stack()->index() == nIdx0 + 1, "a drawn box is one step", QString::number(pSession->stack()->index()));
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(200);
    expect(bOk && !pCtl->draft().dirty(), "undo takes the box out of the draft", strMsg);
    expect(pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 400.0, "the shown box is the online one again");
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    pump(200);
    expect(bOk && pCtl->draft().dirty() && pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 420.0, "redo puts the box back", strMsg);
    // 20261025 ZJH ② 点「重新框」还没拖：撤销只退出画框态——栈不动、草稿还在、手柄回到草稿的框；底栏说了
    QPushButton* pRedraw = nullptr;
    for (QPushButton* p : pPage->findChildren<QPushButton*>()) {
        if (p->text() == QStringLiteral("重新框")) pRedraw = p;
    }
    expect(pRedraw && pRedraw->isEnabled(), "redraw button found");
    if (!pRedraw) return 1;
    pRedraw->click();
    pump(150);
    expect(pView->roiDrawing(), "redraw starts drawing");
    const int nIdx1 = pSession->stack()->index();
    strMsg = pRig->pWin->undoRedo(false, &bOk);   // 20261025 ZJH 画框态下重做照常走栈（这里没有可重做的），不退画框
    pump(100);
    expect(!bOk && pView->roiDrawing() && pSession->stack()->index() == nIdx1, "redo while drawing goes to the stack and keeps drawing", strMsg);
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(200);
    expect(bOk && !pView->roiDrawing(), "undo while drawing only leaves the drawing mode", strMsg);
    expect(pSession->stack()->index() == nIdx1 && pCtl->draft().dirty() && pCtl->displayRoi().value(QStringLiteral("c2")).toDouble() == 420.0,
           "stack and draft untouched by leaving the drawing mode");
    expect(pFooter->hintText().contains(QStringLiteral("重新框")), "footer says the drawing mode was left", pFooter->hintText());
    // 20261025 ZJH ③ 掩模会话：一笔没画——撤 / 重做放行到栈（一条探针步撤了再重做），会话按工具重开；
    // 画过一笔：重做说先收会话、撤销撤这一笔（栈不动、会话还开着）
    expect(pPage->focusEntry(kPlain, strShape, TplTool::Mask), "mask tool focused");
    expect(pumpUntil([&] { return pPage->regionSessionKind() == RegionEditSession::Kind::Mask; }, 5000), "mask session running");
    const int nIdx2 = pSession->stack()->index();
    // 20261025 ZJH 一条与模板无关的步（反向命令探针：撤 / 重做都不喊模板页）——会话重开只能靠运行窗口撤完那一下
    pSession->recordAction(QStringLiteral("探针"), [](QString*) { return true; }, [](QString*) { return true; });
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(200);
    expect(bOk && pSession->stack()->index() == nIdx2 && pCtl->draft().dirty(), "undo with an empty mask session goes to the stack", strMsg);
    expect(pPage->regionSessionKind() == RegionEditSession::Kind::Mask, "mask session reopened after the undo");
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    pump(200);
    expect(bOk && pSession->stack()->index() == nIdx2 + 1, "redo with an empty mask session goes to the stack", strMsg);
    expect(pPage->regionSessionKind() == RegionEditSession::Kind::Mask, "mask session reopened after the redo");
    strMsg = pRig->pWin->undoRedo(true, &bOk);   // 20261025 ZJH 探针撤掉（下面画完掩模那一步截掉它）
    pump(200);
    expect(bOk && pSession->stack()->index() == nIdx2 && pPage->regionSessionKind() == RegionEditSession::Kind::Mask, "probe undone again, session open", strMsg);
    emit pPage->strip()->regionNewShape();
    pump(100);
    emit pView->roiEdited(QVariantMap{{QStringLiteral("r1"), 150.0}, {QStringLiteral("c1"), 150.0}, {QStringLiteral("r2"), 200.0}, {QStringLiteral("c2"), 220.0}});   // 20261025 ZJH 一笔（离屏挂不上手柄：直接发视图收笔的信号）
    pump(150);
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    expect(!bOk && strMsg.contains(QStringLiteral("完成")), "redo in the mask session with a stroke asks to finish first", strMsg);
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(150);
    expect(bOk && strMsg.contains(QStringLiteral("上一笔")) && pPage->regionSessionKind() == RegionEditSession::Kind::Mask, "undo in the mask session takes back the stroke", strMsg);
    expect(pPage->regionSessionEmpty(), "the stroke is really gone from the session");
    expect(pSession->stack()->index() == nIdx2 && pCtl->draft().dirty() && !pCtl->draft().bMask, "stroke undo and refused redo never touch the stack");
    // 20261025 ZJH ④ 再画一笔、完成：一步；撤销把掩模草稿撤回去（框的草稿还在）
    emit pPage->strip()->regionNewShape();
    pump(100);
    emit pView->roiEdited(QVariantMap{{QStringLiteral("r1"), 150.0}, {QStringLiteral("c1"), 150.0}, {QStringLiteral("r2"), 200.0}, {QStringLiteral("c2"), 220.0}});   // 20261025 ZJH 一笔（离屏挂不上手柄：直接发视图收笔的信号）
    pump(150);
    emit pPage->strip()->regionFinish();
    pump(250);
    expect(pCtl->draft().bMask && pSession->stack()->index() == nIdx2 + 1, "finishing the mask is one step", QString::number(pSession->stack()->index()));
    expect(pView->editRegionShown(), "the finished mask is drawn on the image");
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(200);
    expect(bOk && !pCtl->draft().bMask && pCtl->draft().bRoi, "undo takes the mask out of the draft, the box stays", strMsg);
    expect(!pView->editRegionShown(), "the mask overlay goes away with the undo (same entry: no new image to redraw it)");
    // 20261025 ZJH ⑤ 一个框都没有的条目：框工具本来就是画框态——撤销照常撤上一步（框那一步，选回第一条），不被「退出重新框」吞掉
    expect(pPage->focusEntry(kPlain, strShape2, TplTool::Box), "boxless entry focused with the box tool");
    expect(pumpUntil([&] { return pCtl->image().IsInitialized(); }, 10000), "boxless entry has an image");
    pump(200);
    expect(pView->roiDrawing() && pCtl->displayRoi().isEmpty(), "no box: the box tool is drawing");
    const int nIdx3 = pSession->stack()->index();
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(200);
    expect(bOk && pSession->stack()->index() == nIdx3 - 1 && pCtl->current() && pCtl->current()->strNode == strShape && !pCtl->draft().dirty(),
           "undo on a boxless entry undoes the previous step (the box) and selects its entry", strMsg);
    return g_nFails;
}

// 20261102 ZJH P3-1 场景 tplnewbox（用户 11-01 现场走查第 6 条「新模板拖框没反应」）：模板页选中没训练过的形状匹配（模型框还是插进来时的规格缺省值，
// 现场看到的就是左上角那个小红点）、工具是模型框——视图当场就在拖框态（不用先点「重新框」，也不在缺省框上挂手柄）；
// 这时撤销不被「退出画框态」吞掉（没有框可回）；拖出一个框后进草稿、挂手柄；训练过的条目照旧挂手柄、不进拖框态；「重新框」照旧在
int scenarioTplNewBox() {
    auto* pRig = new AsmUiRig();   // 20261102 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");   // 20261102 ZJH 台架搭成
    if (!pRig->bOk) return 1;         // 20261102 ZJH 台架没搭成：做不下去
    pRig->selectStation(kPlain);      // 20261102 ZJH 检测工位
    pRig->enterSetup();               // 20261102 ZJH 调机态
    QString strWhy;                   // 20261102 ZJH 插入 / 写参数失败的原因
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261102 ZJH 图像源
    const QString strNew = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);     // 20261102 ZJH 新插的：没训练、模型框是缺省值
    const QString strOld = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy, true);   // 20261102 ZJH 并列一个：下面做成训练过的样子
    pump(200);   // 20261102 ZJH 同步进方案
    expect(!strNew.isEmpty() && !strOld.isEmpty(), "two shape matches inserted", strWhy);   // 20261102 ZJH 两个都插进来了
    if (strNew.isEmpty() || strOld.isEmpty()) return 1;   // 20261102 ZJH 没插进来：做不下去
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strOld);   // 20261102 ZJH 训练过那一条的参考图（相对 recipes）
    const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;   // 20261102 ZJH 绝对路径
    QDir().mkpath(QFileInfo(strAbs).absolutePath());   // 20261102 ZJH 建资产目录
    tplGrayImage(50).WriteImage("png", 0, strAbs.toStdString().c_str());   // 20261102 ZJH 写参考图（有参考图 = 训练过）
    expect(pRig->sol.setParam(kPlain, strOld, QStringLiteral("refImage"), strRel, pRig->registry, &strWhy), "refImage set on the trained one", strWhy);   // 20261102 ZJH 参考图进方案
    const QVariantMap roiOld{{QStringLiteral("r1"), 100.0}, {QStringLiteral("c1"), 100.0}, {QStringLiteral("r2"), 300.0}, {QStringLiteral("c2"), 400.0}};   // 20261102 ZJH 训练过那一条的模型框
    expect(pRig->sol.setParam(kPlain, strOld, QStringLiteral("modelRoi"), roiOld, pRig->registry, &strWhy), "modelRoi set on the trained one", strWhy);   // 20261102 ZJH 模型框进方案
    TemplatePageHooks h;   // 20261102 ZJH 钩子同 tplundo（评估器换假的、没有生产图）
    h.fnRecentImages = [](const QString&, int, bool) { return RecentSamples(); };   // 20261102 ZJH 没有生产图
    // 20261102 ZJH 当前帧：灰度 80 的一张
    h.fnCurrentFrame = [](const QString&) {
        auto p = std::make_shared<quartz::abi::Frame>();   // 20261102 ZJH 一帧
        p->hoImage = tplGrayImage(80);                      // 20261102 ZJH 灰度 80
        return p;                                           // 20261102 ZJH 交回
    };
    h.fnPermitEdit = [] { return true; };                      // 20261102 ZJH 有权限
    h.fnUser = [] { return QStringLiteral("uichild"); };       // 20261102 ZJH 操作人
    h.fnMakeEvaluator = [] { return std::unique_ptr<ITemplateEvaluator>(std::make_unique<TplPageFakeEvaluator>()); };   // 20261102 ZJH 假评估器
    h.strRecipesDir = quartz::foundation::Paths::recipes();   // 20261102 ZJH recipes 目录（临时根下）
    auto* pCtl = new TemplatePageController(pRig->sol, pRig->registry, h);   // 20261102 ZJH 故意不释放
    auto* pPage = new TemplatePage(pCtl);                                    // 20261102 ZJH 窗口收下当子部件
    pRig->pWin->setTemplatePage(pPage);   // 20261102 ZJH 挂进运行画面
    pump(150);                            // 20261102 ZJH 摆好
    QPushButton* pBtnTpl = topButton(pRig->pWin.get(), QStringLiteral("模板制作"));   // 20261102 ZJH 顶栏「模板制作」
    expect(pBtnTpl != nullptr, "template segment found");   // 20261102 ZJH 找到了
    if (!pBtnTpl) return 1;                                  // 20261102 ZJH 没有就做不下去
    pBtnTpl->click();   // 20261102 ZJH 切到模板制作页
    pump(300);          // 20261102 ZJH 页面露面
    HalconView* pView = pPage->strip()->view();   // 20261102 ZJH 本页的大图视图
    // 20261102 ZJH ① 选中没训练的那一条、工具是模型框：当场就是拖框态
    expect(pPage->focusEntry(kPlain, strNew, TplTool::Box), "untrained entry focused with the box tool");
    expect(pumpUntil([&] { return pCtl->image().IsInitialized(); }, 10000), "untrained entry has an image");   // 20261102 ZJH 有图才进图上编辑
    pump(200);   // 20261102 ZJH 图上编辑跟上
    expect(!pCtl->displayRoi().isEmpty(), "the untrained entry still carries the default box (the small red dot in the corner)");   // 20261102 ZJH 前提：缺省框在
    expect(pView->roiDrawing(), "untrained entry: dragging on the image draws the box straight away (no need to press redraw first)");   // 20261102 ZJH 本条的要害
    expect(pPage->statusShown().contains(QStringLiteral("拖出模型框")), "the status line says drag a box, matching what the view does", pPage->statusShown());   // 20261102 ZJH 提示与行为一致
    // 20261102 ZJH 撤销先问页面：没有框可回，「退出画框态」不吞这一下（退了也会马上重进，撤销永远落不到栈上）
    expect(!pPage->cancelRoiDrawForUndo() && pView->roiDrawing(), "undo is not swallowed by leaving the drawing mode when there is no box to fall back to");
    // 20261102 ZJH 「重新框」照旧在、可点
    bool bRedraw = false;   // 20261102 ZJH 找没找到可点的「重新框」
    for (QPushButton* p : pPage->findChildren<QPushButton*>()) bRedraw = bRedraw || (p->text() == QStringLiteral("重新框") && p->isEnabled());   // 20261102 ZJH 按字找
    expect(bRedraw, "the redraw button is still there and enabled");   // 20261102 ZJH 「重新框」按钮保留
    // 20261102 ZJH ② 拖出一个框（视图发 roiDrawn，与松手同一条路）：进草稿、退出拖框态挂手柄
    emit pView->roiDrawn(QVariantMap{{QStringLiteral("r1"), 20.0}, {QStringLiteral("c1"), 20.0}, {QStringLiteral("r2"), 50.0}, {QStringLiteral("c2"), 60.0}});
    pump(200);   // 20261102 ZJH 进草稿、重挂手柄
    expect(pCtl->draft().bRoi && !pView->roiDrawing(), "after dragging a box it is in the draft and gets handles instead of the drawing mode");   // 20261102 ZJH 拖完就有框
    // 20261102 ZJH ③ 训练过的条目：照旧挂手柄，不进拖框态
    expect(pPage->focusEntry(kPlain, strOld, TplTool::Box), "trained entry focused with the box tool");
    // 20261102 ZJH 等它的图（选中换成这一条）
    expect(pumpUntil([&] { return pCtl->image().IsInitialized() && pCtl->current() && pCtl->current()->strNode == strOld; }, 10000), "trained entry has an image");
    pump(200);   // 20261102 ZJH 图上编辑跟上
    expect(!pView->roiDrawing(), "a trained entry keeps its box with handles, no drawing mode");   // 20261102 ZJH 有框的照旧
    // 20261102 ZJH ④ 回到没训练的那一条：草稿里已有框 → 挂手柄（不是又进拖框态）
    expect(pPage->focusEntry(kPlain, strNew, TplTool::Box), "back on the untrained entry");
    pump(300);   // 20261102 ZJH 图上编辑跟上
    expect(pCtl->draft().bRoi && !pView->roiDrawing(), "an untrained entry whose draft already has a box gets handles");   // 20261102 ZJH 草稿里的框算数
    return g_nFails;   // 20261102 ZJH 失败数（0 = 全过）
}

// 20261025 ZJH P2-b4c 场景 nsundo（设计「b4c 细则」）：老节点设置窗口调机态开窗到关窗是一步——开着时撤销被拒（窗口里还能「取消」）、
// 窗口自己的写入当场认下（别处核对不清栈）；关窗登记一步（连同被原地覆盖的参考图），撤销参数与文件逐字节回去、重做回来；
// 开窗什么都不改：不压；期间别处登记了一步：这一次开窗不登记
int scenarioNsUndo() {
    auto* pRig = new AsmUiRig();   // 20261025 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    QString strWhy;
    const QString strSrc = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
    const QString strShape = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy);
    const QString strShape2 = pRig->pEditor->insertTool(QStringLiteral("ShapeMatch"), QStringLiteral("形状匹配"), strSrc, &strWhy, true);   // 20261025 ZJH 开着换到它（20261029 ZJH 并列挂在图像源下面）
    pump(200);
    expect(!strShape.isEmpty() && !strShape2.isEmpty(), "two shape matches inserted", strWhy);
    if (strShape.isEmpty() || strShape2.isEmpty()) return 1;
    const QString strRel = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strShape);   // 20261025 ZJH 参考图（固定名：训练原地覆盖它）
    const QString strAbs = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel;
    QDir().mkpath(QFileInfo(strAbs).absolutePath());
    tplGrayImage(50).WriteImage("png", 0, strAbs.toStdString().c_str());
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("refImage"), strRel, pRig->registry, &strWhy), "refImage set", strWhy);
    const auto fnRead = [](const QString& strPath) {   // 20261025 ZJH 文件字节
        QFile f(strPath);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const QByteArray baRef0 = fnRead(strAbs);
    const QString strRel2 = QStringLiteral("assets/%1/%2.ref.png").arg(kPlain, strShape2);   // 20261025 ZJH 第二个节点的参考图
    const QString strAbs2 = quartz::foundation::Paths::recipes() + QLatin1Char('/') + strRel2;
    tplGrayImage(60).WriteImage("png", 0, strAbs2.toStdString().c_str());
    expect(pRig->sol.setParam(kPlain, strShape2, QStringLiteral("refImage"), strRel2, pRig->registry, &strWhy), "refImage 2 set", strWhy);
    const QByteArray baRef20 = fnRead(strAbs2);
    const QString strCache = strAbs.left(strAbs.size() - 8) + QStringLiteral(".ref.model.json");   // 20261025 ZJH 按参考图建的模型摘要（去掉 .ref.png）
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放（同组合根：活得比窗口久）
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    auto* pNs = new NodeSetupWindow(pRig->sol, pRig->registry);   // 20261025 ZJH 故意不释放
    auto* pbRecording = new bool(true);   // 20261025 ZJH 调机态（故意不释放）
    pNs->setUndoSession(pSession, [pbRecording] { return *pbRecording; });
    pSession->recordAction(QStringLiteral("探针"), [](QString*) { return true; }, [](QString*) { return true; });   // 20261025 ZJH 栈上先有一步（空栈时撤销答的是「没有可撤销的」）
    const QByteArray ba0 = pSession->currentSnapshot();
    bool bOk = false;
    QString strMsg;
    // 20261025 ZJH ① 开窗：算一步；窗口里改一个参数（同面板那条路：写进方案再发提交）、训练原地覆盖了参考图
    pNs->open(kPlain, strShape, QString(), QString(), nullptr);
    pump(300);
    expect(pNs->isVisible() && pNs->undoStepOpen(), "window open and counting as one step");
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("minScore"), 0.66, pRig->registry, &strWhy), "minScore written in the window", strWhy);
    emit pNs->paramCommitted(kPlain, strShape, QStringLiteral("minScore"));
    tplGrayImage(90).WriteImage("png", 0, strAbs.toStdString().c_str());
    const QByteArray baRef1 = fnRead(strAbs);
    {
        QFile fCache(strCache);   // 20261025 ZJH 训练按新图建了模型摘要
        expect(fCache.open(QIODevice::WriteOnly) && fCache.write("{}") == 2, "model cache written");
    }
    expect(baRef1 != baRef0 && pSession->checkUntouched(), "the window's own write is acknowledged (not an outside write)");
    // 20261025 ZJH 开着换到第二个节点：同一步；它的参考图也被原地覆盖
    pNs->open(kPlain, strShape2, QString(), QString(), nullptr);
    pump(300);
    expect(pNs->isVisible() && pNs->undoStepOpen(), "switched to the second node, still one step");
    tplGrayImage(120).WriteImage("png", 0, strAbs2.toStdString().c_str());
    const QByteArray baRef21 = fnRead(strAbs2);
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    expect(!bOk && strMsg.contains(QStringLiteral("节点设置窗口")), "undo refused while the window is open", strMsg);
    // 20261025 ZJH ② 关窗：一步；撤销参数与参考图逐字节回去，重做回来
    pNs->close();
    pump(200);
    expect(!pNs->isVisible() && pSession->stack()->index() == 2 && pSession->undoText().contains(QStringLiteral("节点设置")) && pSession->undoText().contains(strShape2),
           "closing records one step naming both nodes", pSession->undoText());
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(300);
    expect(bOk && pSession->currentSnapshot() == ba0 && fnRead(strAbs) == baRef0, "undo: the parameter and the overwritten reference image back byte for byte", strMsg);
    expect(fnRead(strAbs2) == baRef20, "undo: the second node's reference image back too");
    expect(!QFile::exists(strCache), "undo: the model cache built from the new image is dropped");
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    pump(300);
    expect(bOk && fnRead(strAbs) == baRef1 && fnRead(strAbs2) == baRef21 && std::abs(pRig->sol.station(kPlain)->flow.node(strShape)->params.value(QStringLiteral("minScore")).toDouble() - 0.66) < 1e-9,
           "redo: the edit and the new reference image come back", strMsg);
    // 20261025 ZJH ③ 开窗什么都不改就关：不压
    pNs->open(kPlain, strShape, QString(), QString(), nullptr);
    pump(200);
    pNs->close();
    pump(200);
    expect(pSession->stack()->index() == 2 && pSession->stack()->count() == 2, "an untouched open / close records nothing");
    // 20261025 ZJH ④ 开着时别处登记了一步：这一次开窗不登记（改前对不上了）
    pNs->open(kPlain, strShape, QString(), QString(), nullptr);
    pump(200);
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("minScore"), 0.7, pRig->registry, &strWhy), "minScore written again", strWhy);
    emit pNs->paramCommitted(kPlain, strShape, QStringLiteral("minScore"));
    pSession->recordAction(QStringLiteral("别处"), [](QString*) { return true; }, [](QString*) { return true; });
    pNs->close();
    pump(200);
    expect(pSession->stack()->index() == 3 && pSession->undoText() == QStringLiteral("别处"), "a step recorded elsewhere while open: the window's session is not recorded", pSession->undoText());
    // 20261025 ZJH ⑤ 生产态开窗：不登记、不算一步
    *pbRecording = false;
    pNs->open(kPlain, strShape, QString(), QString(), nullptr);
    pump(200);
    expect(!pNs->undoStepOpen(), "production mode: the window does not count as a step");
    expect(pRig->sol.setParam(kPlain, strShape, QStringLiteral("minScore"), 0.72, pRig->registry, &strWhy), "minScore written in production", strWhy);
    emit pNs->paramCommitted(kPlain, strShape, QStringLiteral("minScore"));
    pNs->close();
    pump(200);
    expect(pSession->stack()->count() == 3, "production mode: nothing recorded");
    return g_nFails;
}

// 20261025 ZJH P2-b5a 场景 asmundo（设计「b5 细则」）：阶段板改拍照位置表是一步——停手里按撤销先生效登记、撤的就是它，重做回来；
// 机台设置一步；生产态改表不登记
int scenarioAsmUndo() {
    auto* pRig = new AsmUiRig();   // 20261025 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pSession->setAfterRestoreFn([pRig](bool bStructural, QString*) {   // 20261025 ZJH 同组合根：结构变了重铺（台架没有装配器，不重装）
        if (bStructural) pRig->pWin->reloadStations(QStringLiteral("撤销"), kAsm);
        return true;
    });
    pSession->recordAction(QStringLiteral("探针"), [](QString*) { return true; }, [](QString*) { return true; });   // 20261025 ZJH 栈上先有一步
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmPositionTable* pTable = pBoard ? pBoard->positionTable() : nullptr;
    expect(pTable != nullptr, "position table exists");
    if (!pTable) return 1;
    const auto fnCamera = [pRig](int nRow) {   // 20261025 ZJH 方案里第 nRow 行的相机
        qa::AssemblyDef d;
        const qv::StationDef* pSt = pRig->sol.station(kAsm);
        return pSt && qa::assemblyDefOf(*pSt, &d, nullptr) && nRow < d.vecPositions.size() ? d.vecPositions[nRow].strCamera : QString();
    };
    const QString strCam0 = fnCamera(1);
    const QByteArray ba0 = pSession->currentSnapshot();
    bool bOk = false;
    QString strMsg;
    // 20261025 ZJH ① 改第 2 行相机、停手里按撤销：先生效登记，撤的就是它
    expect(pTable->setCamera(1, QStringLiteral("相机3")) && pTable->pending(), "camera edit pending");
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(300);
    expect(bOk && strMsg.contains(QStringLiteral("拍照位置表")), "undo while the edit is pending applies it first and undoes it", strMsg);
    expect(pSession->currentSnapshot() == ba0 && fnCamera(1) == strCam0 && !pTable->pending(), "solution back before the edit, nothing pending", fnCamera(1));
    pump(1200);   // 20261025 ZJH 评审：等过停手 0.8 s——撤回去之后表没有自己又生效一次（重做尾巴还在）
    expect(pSession->stack()->canRedo() && pSession->currentSnapshot() == ba0, "after the debounce the undone edit is not re-applied (redo still there)");
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    pump(300);
    expect(bOk && fnCamera(1) == QStringLiteral("相机3"), "redo: the new camera is back", strMsg);
    // 20261025 ZJH ② 机台设置：一步，撤销回去
    qa::AssemblyDef dNow;
    expect(qa::assemblyDefOf(*pRig->sol.station(kAsm), &dNow, nullptr), "def read");
    const QByteArray ba2 = pSession->currentSnapshot();
    qa::AsmMachineDef m = dNow.machine;
    m.bRobot = !m.bRobot;
    m.dRobotRMax = 777.0;
    QString strErr;
    const int nIdxM = pSession->stack()->index();
    expect(pRig->pWin->assemblyHooks().fnSetMachine && pRig->pWin->assemblyHooks().fnSetMachine(kAsm, m, &strErr), "machine settings written", strErr);
    m.dRobotRMax = 778.0;   // 20261025 ZJH 评审 2：紧接着再改一下（按住微调箭头）
    expect(pRig->pWin->assemblyHooks().fnSetMachine(kAsm, m, &strErr), "machine settings written again", strErr);
    expect(pSession->undoText().contains(QStringLiteral("机台")) && pSession->stack()->index() == nIdxM + 1, "quick machine edits merge into one step", pSession->undoText());
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(300);
    expect(bOk && pSession->currentSnapshot() == ba2, "undo machine settings: byte for byte", strMsg);
    // 20261025 ZJH ③ 生产态改表：不登记
    const int nCount = pSession->stack()->count();
    const int nIndex = pSession->stack()->index();   // 20261025 ZJH 判登记没登记看下标与重做尾巴（count 含重做位，见记忆 qundostack-count-vs-index-and-merge）
    expect(pSession->stack()->canRedo(), "the machine step is in the redo slot");   // 20261025 ZJH 机台那一步撤掉了、在重做位（子进程里没有 doctest：不能用 REQUIRE）
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    QVector<qa::AsmPosition> vecRows = dNow.vecPositions;
    if (vecRows.size() > 1) vecRows[1].strCamera = strCam0;
    expect(pRig->pWin->assemblyHooks().fnApplyTable(kAsm, vecRows, &strErr), "table applied in run mode", strErr);
    expect(pSession->stack()->count() == nCount && pSession->stack()->index() == nIndex && pSession->stack()->canRedo(), "run mode: nothing recorded (redo tail untouched)");
    // 20261025 ZJH ④ 回调机态（生产态那一下没登记：进调机态时当栈外写入清栈）；先登记一步，再栈外写入（方案里多了一台相机）之后改表：
    // 先清栈（不并进这一步），这一步只含改表
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    if (vecRows.size() > 1) vecRows[1].strCamera = QStringLiteral("相机3");
    expect(pRig->pWin->assemblyHooks().fnApplyTable(kAsm, vecRows, &strErr) && pSession->stack()->count() == 1, "a recorded table edit first", strErr);
    if (vecRows.size() > 1) vecRows[1].strCamera = strCam0;
    pRig->sol.cameras.insert(QStringLiteral("栈外相机"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Fake")}});
    expect(pRig->pWin->assemblyHooks().fnApplyTable(kAsm, vecRows, &strErr), "table applied after an outside write", strErr);
    expect(pSession->stack()->count() == 1 && pSession->undoText().contains(QStringLiteral("拍照位置表")), "the outside write cleared the stack first", pSession->undoText());
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(300);
    expect(bOk && pRig->sol.cameras.contains(QStringLiteral("栈外相机")) && fnCamera(1) == QStringLiteral("相机3"), "undo only the table edit (the outside write stays)", strMsg);
    return g_nFails;
}

// 20261025 ZJH P2-b5a 场景 wizundo：向导新建是一步、改设置（停手生效那一下）是一步、停手里按撤销先生效再撤、撤新建工位就没了、重做回来
int scenarioWizUndo() {
    auto* pRig = new AsmUiRig();   // 20261025 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    AsmUiRig* r = pRig;
    AsmWizardHooks wh;   // 20261025 ZJH 向导钩子（同 wizard 场景：方案里改、重铺；不重装）
    wh.fnCreate = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("新建装配工位"), strName.trimmed()); };
        return quartz::app::createAssembly(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnRemove = [r](const QString& strName, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r] { r->pWin->reloadStations(QStringLiteral("删除装配工位"), QString()); };
        return quartz::app::removeAssembly(&r->sol, strName, nullptr, h, pErr);
    };
    wh.fnApplyDef = [r](const QString& strName, const qa::AssemblyDef& def, QString* pErr) {
        quartz::app::AsmTableApplyHooks h;
        h.fnAfter = [r, strName] { r->pWin->reloadStations(QStringLiteral("装配工位设置改了"), strName); };
        return quartz::app::applyAssemblyDef(&r->sol, strName, def, nullptr, h, pErr);
    };
    wh.fnDefOf = [r](const QString& strName, qa::AssemblyDef* pOut) {
        const qv::StationDef* pSt = r->sol.station(strName);
        return pSt && qa::assemblyDefOf(*pSt, pOut, nullptr);
    };
    wh.fnStations = [r] {
        QStringList lst;
        for (const qv::StationDef& st : r->sol.stations) lst << st.strName;
        return lst;
    };
    wh.fnCameras = [r] { return r->sol.cameras.keys(); };
    wh.fnChannels = [] { return QStringList(); };
    wh.fnBusy = [] { return false; };
    wh.fnStatus = [](const QString&) { return AsmStatusView(); };
    wh.fnCalibKeys = [](const QString&) { return QVector<AsmWizardCalibKey>(); };
    wh.fnPermit = [] { return true; };
    auto* pWiz = new AsmWizardPage();   // 20261025 ZJH 运行窗口认它作父
    pWiz->setHooks(wh);
    pRig->pWin->setAsmWizardPage(pWiz);
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    pSession->setAfterRestoreFn([pRig](bool bStructural, QString*) {   // 20261025 ZJH 同组合根：结构变了重铺
        if (bStructural) pRig->pWin->reloadStations(QStringLiteral("撤销"), QString());
        return true;
    });
    pump(150);
    auto* pEntry = pRig->pWin->findChild<QPushButton*>(QStringLiteral("asmWizardEntry"));
    expect(pEntry != nullptr, "wizard entry found");
    if (!pEntry) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    pEntry->click();
    pump(400);
    expect(pWiz->isVisible() && pWiz->step() == 1, "wizard shown at step 1");
    const QByteArray ba0 = pSession->currentSnapshot();
    bool bOk = false;
    QString strMsg;
    QString strWhy;
    // 20261025 ZJH ① 新建：一步
    expect(pWiz->setPositionCountUi(4), "position count 4");
    pump(200);
    expect(pWiz->pressNext(), "press generate");
    pump(500);
    expect(pRig->sol.station(QStringLiteral("装配2")) != nullptr && pSession->undoText().contains(QStringLiteral("新建装配工位")), "create is one step", pSession->undoText());
    const int nIdxCreate = pSession->stack()->index();
    const QByteArray ba1 = pSession->currentSnapshot();
    // 20261025 ZJH ② 改设置（闭环勾掉，停手生效）：一步
    expect(pWiz->setLoopUi(false), "loop off");
    pump(1500);
    qa::AssemblyDef d;
    expect(qa::assemblyDefOf(*pRig->sol.station(QStringLiteral("装配2")), &d, &strWhy) && !d.sections.bLoop, "loop off applied", strWhy);
    expect(pSession->stack()->index() == nIdxCreate + 1 && pSession->undoText().contains(QStringLiteral("设置")), "settings change is one step", pSession->undoText());
    const QByteArray ba2 = pSession->currentSnapshot();
    // 20261025 ZJH ③ 勾回闭环、停手里按撤销：先生效登记，撤的就是它（闭环又是关的）
    expect(pWiz->setLoopUi(true), "loop on");
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(400);
    expect(bOk && pSession->currentSnapshot() == ba2 && pSession->stack()->canRedo(), "undo while the draft is pending applies it first and undoes it", strMsg);
    pump(1200);   // 20261025 ZJH 评审：等过停手 0.8 s——向导没有把撤掉的草稿又生效一次
    expect(pSession->stack()->canRedo() && pSession->currentSnapshot() == ba2, "after the debounce the undone draft is not re-applied (redo still there)");
    // 20261025 ZJH ④ 再撤：改设置那一步回去；再撤：新建撤掉、工位没了（向导回到空白）
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(400);
    expect(bOk && pSession->currentSnapshot() == ba1, "undo settings change", strMsg);
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(400);
    expect(bOk && pSession->currentSnapshot() == ba0 && pRig->sol.station(QStringLiteral("装配2")) == nullptr, "undo create: the station is gone", strMsg);
    expect(!pWiz->inProgress(), "wizard back to a blank new one");
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    pump(400);
    expect(bOk && pSession->currentSnapshot() == ba1 && pRig->sol.station(QStringLiteral("装配2")) != nullptr, "redo create: the station is back", strMsg);
    // 20261025 ZJH ⑤ 重做之后向导是空白新建（续不上撤掉又回来的工位）：再建一个「装配3」，按两下删掉——一步；撤销工位回来
    pump(300);
    expect(!pWiz->inProgress(), "blank wizard after the redo");
    expect(pWiz->setNameUi(QStringLiteral("装配3")), "name 装配3 typed");   // 20261025 ZJH 空白新建的缺省名是撤之前起的（装配2 又回来了），打一个新名
    expect(pWiz->setPositionCountUi(4), "position count 4 (2)");
    pump(200);
    expect(pWiz->pressNext(), "press generate (2)");
    pump(500);
    expect(pRig->sol.station(QStringLiteral("装配3")) != nullptr, "装配3 created");
    expect(pWiz->pressDelete() && pWiz->pressDelete(), "delete pressed twice");
    pump(400);
    expect(pRig->sol.station(QStringLiteral("装配3")) == nullptr && pSession->undoText().contains(QStringLiteral("删除装配工位")), "delete is one step", pSession->undoText());
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(400);
    expect(bOk && pRig->sol.station(QStringLiteral("装配3")) != nullptr, "undo delete: the station is back", strMsg);
    return g_nFails;
}

// 20261025 ZJH P2-b5c 场景 varsundo（设计「b5 细则」）：运行窗口包的引擎变量钩子——改补偿量是一步（撤销只换回补偿表）、生产态不登记；
// 发标定之后等这一次完成：标定文件变了才登记一步（撤销把标定文件换回去）
int scenarioVarsUndo() {
    auto* pRig = new AsmUiRig();   // 20261025 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    auto* pSession = new UndoSession(pRig->sol);   // 20261025 ZJH 故意不释放
    pRig->pEditor->setUndoSession(pSession);
    pRig->pWin->setUndoSession(pSession);
    const AssemblyHooks& h = pRig->pWin->assemblyHooks();   // 20261025 ZJH 包过撤销的那一份
    expect(h.fnSetOffset && h.fnRuntime && h.fnFire, "wrapped hooks present");
    if (!h.fnSetOffset || !h.fnRuntime || !h.fnFire) return 1;
    const std::shared_ptr<qa::AsmRuntime> pRt = h.fnRuntime(kAsm);
    expect(pRt != nullptr, "runtime found");
    if (!pRt) return 1;
    QString strErr;
    bool bOk = false;
    QString strMsg;
    // 20261025 ZJH ① 改补偿量：一步；撤销补偿回到零、重做回来
    expect(h.fnSetOffset(kAsm, pRt->vars().owner(), 0, 0, 0.25, &strErr), "offset set", strErr);   // 20261029 ZJH 审核 A3-2：带当前品种
    expect(pSession->stack()->count() == 1 && pSession->undoText().contains(QStringLiteral("补偿")), "offset edit is one step", pSession->undoText());
    strMsg = pRig->pWin->undoRedo(true, &bOk);
    pump(200);
    expect(bOk && pRt->vars().snapshot().vecOffsetGroups.at(0).dX == 0.0, "undo: the offset is back to zero", strMsg);
    strMsg = pRig->pWin->undoRedo(false, &bOk);
    pump(200);
    expect(bOk && std::abs(pRt->vars().snapshot().vecOffsetGroups.at(0).dX - 0.25) < 1e-12, "redo: the offset is back", strMsg);
    // 20261025 ZJH ② 生产态改补偿量：不登记
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    const int nIndex = pSession->stack()->index();
    expect(h.fnSetOffset(kAsm, pRt->vars().owner(), 0, 1, 0.5, &strErr), "offset set in run mode", strErr);   // 20261029 ZJH 审核 A3-2：带当前品种
    expect(pSession->stack()->index() == nIndex, "run mode: nothing recorded");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    // 20261025 ZJH ③ 发标定：等这一次完成；完成之前标定文件被换了（同标定工具落盘）——登记一步，撤销把标定文件换回去
    QFile fCalib0(pRt->calib().filePath());
    const bool bHad0 = fCalib0.exists();
    const QByteArray baCalib0 = (bHad0 && fCalib0.open(QIODevice::ReadOnly)) ? fCalib0.readAll() : QByteArray();
    fCalib0.close();
    const quint64 nReq0 = h.fnStatus ? h.fnStatus(kAsm).last.nReqId : 0;
    const bool bFired = h.fnFire(kAsm, qa::AsmAction::Calibrate, &strErr);
    expect(bFired, "calibrate fired", strErr);   // 20261026 ZJH 评审 4：发不出去整段白测，算红
    // 20261026 ZJH 评审 3a：紧接着再点一次（多半因忙被拒）——不能把在等的那一次抹掉
    QString strErr2;
    const bool bFired2 = h.fnFire(kAsm, qa::AsmAction::Calibrate, &strErr2);
    std::printf("info second calibrate fired=%d err=%s\n", bFired2 ? 1 : 0, qPrintable(strErr2));
    if (bFired) {
        quartz::align::CalibInfo info;   // 20261025 ZJH 「标定」换上的一份（台架里标定动作未必做得成：直接换文件，等的是这一次完成）
        info.bValid = true;
        info.vBenchPlatform = quartz::align::Vec2{3.0, 4.0};
        pRt->calib().setCalibFor(QStringLiteral("相机3"), qa::AsmRole::Target, info);
        expect(pRt->calib().save(&strErr), "calib saved", strErr);
        expect(pumpUntil([&] { return h.fnStatus(kAsm).last.nReqId != nReq0 && !h.fnStatus(kAsm).bBusy; }, 10000), "calibration completed");
        pump(600);   // 20261025 ZJH 运行窗口 200 ms 看一次
        expect(pSession->undoText().contains(QStringLiteral("标定")), "the calibration is one step", pSession->undoText());
        strMsg = pRig->pWin->undoRedo(true, &bOk);
        pump(200);
        QFile fCalib1(pRt->calib().filePath());
        const bool bHas1 = fCalib1.exists();
        const QByteArray baCalib1 = (bHas1 && fCalib1.open(QIODevice::ReadOnly)) ? fCalib1.readAll() : QByteArray();
        expect(bOk && bHas1 == bHad0 && baCalib1 == baCalib0, "undo: the calibration file is back", strMsg);
    }
    return g_nFails;
}

int scenarioAcqImport() {
    auto* pSol = new qv::Solution();   // 20261014 ZJH 故意不释放（窗口引用它）
    QString strErr;
    expect(pSol->fromJson(QJsonDocument::fromJson(R"({"version": 1, "name": "acq", "stations": [],
        "cameras": {"Cam1": {"paramSets": {"暗场": {"ExposureTime": 8000, "Gain": 2}}}},
        "acquisition": {"sequences": {"双曝光": {"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1",
            "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]}}}})").object(), &strErr), "solution loaded", strErr);
    // 20261014 ZJH Q10c 评审 B-I3：方案里加一个引用「双曝光」（拍目标）的装配工位；重装钩子计数、可以让它失败一次，忙钩子可以说动作进行中
    {
        qv::StationDef st;                                   // 20261014 ZJH 只要装配段：设备窗口按它找谁引用了序列
        st.strName = QStringLiteral("装配1");
        qa::AssemblyDef d;
        d.mapAcqSequences.insert(static_cast<int>(qa::AsmShot::Target), QStringLiteral("双曝光"));
        qa::storeAssemblyDef(&st, d);
        pSol->stations.push_back(st);
    }
    struct HookState { int nRebuild = 0; int nFailNext = 0; QString strBusy; };   // 20261014 ZJH 钩子的状态
    auto* pHook = new HookState();                           // 20261014 ZJH 故意不释放（钩子引用它）
    DeviceHooks dh;
    dh.fnRebuild = [pHook](bool, QString* pErr) {            // 20261014 ZJH 数重装次数；要失败时失败一次
        ++pHook->nRebuild;
        if (pHook->nFailNext > 0) { --pHook->nFailNext; if (pErr) *pErr = QStringLiteral("用例让它失败"); return false; }
        return true;
    };
    dh.fnRunning = [] { return false; };
    dh.fnAsmBusy = [pHook] { return pHook->strBusy; };
    auto* pWin = new DeviceWindow(*pSol, dh, nullptr);       // 20261014 ZJH 接了重装 / 忙钩子
    pWin->open();
    pump(200);
    QTabWidget* pTabs = pWin->findChild<QTabWidget*>();
    bool bHasTab = false;   // 20261014 ZJH 有「采集序列」页
    for (int i = 0; pTabs && i < pTabs->count(); ++i) bHasTab = bHasTab || pTabs->tabText(i) == QStringLiteral("采集序列");
    expect(bHasTab, "device window has the acquisition page");
    // 20261028 ZJH P3-h 评审 4：「工位」「采集序列」两页原来页顶的常驻说明挂在页签上的 ⓘ（提示里是原句）
    QString strStationTip;   // 20261028 ZJH 「工位」页签 ⓘ 的说明
    QString strAcqTip;       // 20261028 ZJH 「采集序列」页签 ⓘ 的说明
    for (int i = 0; pTabs && i < pTabs->count(); ++i) {
        const auto* pTabTip = qobject_cast<InfoTip*>(pTabs->tabBar()->tabButton(i, QTabBar::RightSide));   // 20261028 ZJH 页签右侧按钮位
        if (pTabs->tabText(i) == QStringLiteral("工位") && pTabTip) strStationTip = pTabTip->tip();
        if (pTabs->tabText(i) == QStringLiteral("采集序列") && pTabTip) strAcqTip = pTabTip->tip();
    }
    expect(strStationTip.size() > 20 && strAcqTip.size() > 20, "the station and acquisition pages carry their explanation as a tab info tip",
           strStationTip.left(30) + QStringLiteral(" | ") + strAcqTip.left(30));
    QTableWidget* pTable = pWin->acqTable();
    expect(pTable && pTable->rowCount() == 1, "one sequence listed");
    if (!pTable) return 1;
    expect(pTable->item(0, 3) && pTable->item(0, 3)->text() == QStringLiteral("可用"), "usable sequence says usable");
    // 20261014 ZJH 按名字找某一行的状态格（表按名字升序：「两相机」排在「双曝光」前，不写死行号）
    const auto fnState = [pTable](const QString& strName) -> QString {
        for (int r = 0; r < pTable->rowCount(); ++r) {
            if (pTable->item(r, 0) && pTable->item(r, 0)->text() == strName) return pTable->item(r, 3) ? pTable->item(r, 3)->text() : QString();
        }
        return QStringLiteral("<no row>");
    };
    const QString strDir = quartz::foundation::Paths::root() + QStringLiteral("/seqfiles");   // 20261014 ZJH 子进程临时根下
    QDir().mkpath(strDir);
    const auto fnWrite = [&strDir](const QString& strFile, const QByteArray& ba) {   // 20261014 ZJH 写一份 .seq
        QFile f(strDir + QLatin1Char('/') + strFile);
        if (f.open(QIODevice::WriteOnly)) f.write(ba);
        return strDir + QLatin1Char('/') + strFile;
    };
    // 20261014 ZJH 导入一份引用不在方案的相机的：照样导入，第二行标问题
    const QString strTwo = fnWrite(QStringLiteral("两相机.seq"), QByteArray(R"({"Version": "2.0", "Lanes": [{"DeviceType": "ImageSource", "DeviceId": "TopCamera",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "Image1"}}]}]})"));
    pSol->clearDirty();
    expect(pWin->importAcqFileForTest(strTwo, false), "imported a sequence file");
    pump(100);
    expect(pTable->rowCount() == 2 && pSol->isDirty(), "two rows and the solution is dirty");
    expect(fnState(QStringLiteral("两相机")).contains(QStringLiteral("问题")), "the imported sequence is listed with its problem", fnState(QStringLiteral("两相机")));
    expect(fnState(QStringLiteral("双曝光")) == QStringLiteral("可用"), "the old one still usable", fnState(QStringLiteral("双曝光")));
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH Q10c-T5 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty() && pTabs) {
            for (int i = 0; i < pTabs->count(); ++i) {
                if (pTabs->tabText(i) == QStringLiteral("采集序列")) pTabs->setCurrentIndex(i);   // 20261014 ZJH 切到采集序列页
            }
            pump(200);
            QDir().mkpath(strShotDir);
            pWin->grab().save(strShotDir + QStringLiteral("/q10c-device-acq.png"));   // 20261014 ZJH 设备窗口：一条可用、一条有问题
        }
    }
    // 20261014 ZJH 同名：没让覆盖不动；让覆盖换成可用的那份
    const QString strTwoOk = fnWrite(QStringLiteral("两相机.seq"), QByteArray(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "Z"}}]}]})"));
    expect(!pWin->importAcqFileForTest(strTwoOk, false), "same name not overwritten without consent");
    expect(fnState(QStringLiteral("两相机")).contains(QStringLiteral("问题")), "still the old content", fnState(QStringLiteral("两相机")));
    expect(pWin->importAcqFileForTest(strTwoOk, true), "overwritten with consent");
    pump(100);
    expect(fnState(QStringLiteral("两相机")) == QStringLiteral("可用"), "new content usable", fnState(QStringLiteral("两相机")));
    // 20261014 ZJH 坏 JSON：点名、方案不动
    pSol->clearDirty();
    const QString strBad = fnWrite(QStringLiteral("坏.seq"), QByteArray(R"({"Lanes": [{"ParameterName": "Light" "ParameterValue": "On"}]})"));
    expect(!pWin->importAcqFileForTest(strBad, false), "broken JSON refused");
    expect(pWin->acqStatusText().contains(QStringLiteral("JSON")), "status names the JSON problem", pWin->acqStatusText());
    expect(!pSol->isDirty() && pTable->rowCount() == 2, "solution untouched by the broken file");
    // 20261014 ZJH Q10c 评审 B-I5：相机参数集只读列出（相机 / 集 / 「名=值」）
    const QStringList lstSetRows = pWin->acqParamSetRowsForTest();
    expect(lstSetRows.size() == 1 && lstSetRows.first().startsWith(QStringLiteral("Cam1|暗场|"))
               && lstSetRows.first().contains(QStringLiteral("ExposureTime=8000")) && lstSetRows.first().contains(QStringLiteral("Gain=2")),
           "param sets listed read-only", lstSetRows.join(QStringLiteral(" / ")));
    // 20261014 ZJH Q10c 评审 B-I3：「双曝光」被装配1 引用着
    const auto fnSeqJson = [pSol]() {                         // 20261014 ZJH 方案里「双曝光」此刻的内容
        return pSol->acquisition.value(QStringLiteral("sequences")).toObject().value(QStringLiteral("双曝光")).toObject();
    };
    const QJsonObject jOrig = fnSeqJson();
    const QString strAudKey = QStringLiteral("采集序列 双曝光");   // 20261014 ZJH 修正轮自查：导入的审计键（试导入曾在副本上记审计）
    const int nAud0 = auditCount(strAudKey);                  // 20261014 ZJH 这几步之前的审计条数
    // ① 新内容有问题（相机不在方案）：不导、方案不动、不重装
    const QString strBadUse = fnWrite(QStringLiteral("双曝光.seq"), QByteArray(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "CamX",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "A"}}]}]})"));
    expect(!pWin->importAcqFileForTest(strBadUse, true), "a broken file for a used sequence is refused");
    expect(pWin->acqStatusText().contains(QStringLiteral("装配1")) && pWin->acqStatusText().contains(QStringLiteral("CamX")), "status names the user and the problem", pWin->acqStatusText());
    expect(fnSeqJson() == jOrig && pHook->nRebuild == 0, "solution untouched, no rebuild");
    expect(auditCount(strAudKey) == nAud0, "refused import not audited", QString::number(auditCount(strAudKey) - nAud0));
    // ② 内容一模一样：不置脏、不重装
    const QString strSame = fnWrite(QStringLiteral("双曝光.seq"), QJsonDocument(jOrig).toJson());
    pSol->clearDirty();
    expect(pWin->importAcqFileForTest(strSame, true), "identical file accepted");
    expect(!pSol->isDirty() && pHook->nRebuild == 0, "identical file: not dirty, no rebuild");
    expect(pWin->acqStatusText().contains(QStringLiteral("没有改动")), "status says nothing changed", pWin->acqStatusText());
    expect(auditCount(strAudKey) == nAud0, "identical file not audited", QString::number(auditCount(strAudKey) - nAud0));
    // ③ 装配动作进行中：不导
    const QString strNew = fnWrite(QStringLiteral("双曝光.seq"), QByteArray(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "B"}}]}]})"));
    pHook->strBusy = QStringLiteral("装配1");
    expect(!pWin->importAcqFileForTest(strNew, true), "refused while an assembly action runs");
    expect(pWin->acqStatusText().contains(QStringLiteral("动作进行中")) && fnSeqJson() == jOrig, "busy: status says so, solution untouched", pWin->acqStatusText());
    pHook->strBusy.clear();
    expect(auditCount(strAudKey) == nAud0, "busy refusal not audited", QString::number(auditCount(strAudKey) - nAud0));
    // ③b 不让覆盖：方案不动、不重装、不记审计（试导入曾在这里留下一条假审计）
    expect(!pWin->importAcqFileForTest(strNew, false), "declined overwrite");
    expect(fnSeqJson() == jOrig && pHook->nRebuild == 0 && auditCount(strAudKey) == nAud0, "declined: untouched, no rebuild, not audited",
           QString::number(auditCount(strAudKey) - nAud0));
    // ④ 覆盖：重装一次、状态说已重装
    expect(pWin->importAcqFileForTest(strNew, true), "used sequence overwritten");
    expect(pHook->nRebuild == 1 && fnSeqJson() != jOrig, "rebuilt once with the new content", QString::number(pHook->nRebuild));
    expect(auditCount(strAudKey) == nAud0 + 1, "overwrite audited once", QString::number(auditCount(strAudKey) - nAud0));
    expect(pWin->acqStatusText().contains(QStringLiteral("已重装")), "status says rebuilt", pWin->acqStatusText());
    // ⑤ 重装失败：退回原内容、再重装一次
    const QJsonObject jBeforeFail = fnSeqJson();
    const QString strNew2 = fnWrite(QStringLiteral("双曝光.seq"), QByteArray(R"({"Lanes": [{"DeviceType": "ImageSource", "DeviceId": "Cam1",
        "Actions": [{"Type": "AcquireImage", "Attributes": {"ImageName": "C"}}]}]})"));
    pHook->nFailNext = 1;
    expect(!pWin->importAcqFileForTest(strNew2, true), "rebuild failure reported");
    expect(fnSeqJson() == jBeforeFail && pHook->nRebuild == 3, "content restored and rebuilt again", QString::number(pHook->nRebuild));
    expect(pWin->acqStatusText().contains(QStringLiteral("已退回原内容")), "status says restored", pWin->acqStatusText());
    expect(auditCount(strAudKey) == nAud0 + 3, "failed rebuild: the import and the restore audited", QString::number(auditCount(strAudKey) - nAud0));
    return g_nFails == 0 ? 0 : 1;
}

// 20261014 ZJH Q11b-T5 设备窗口「运动」页：真装配器 + 假运动插件 + 真钩子（没有装配工位：点动不借中枢）——列表、各轴名 / 位置 / 状态、状态行；
// 评审后：点动异步（A-S1：起了就返回、在走时点动钮灰、停止照按并收掉它）；停止锁住（A-S2：点动灰，「解除停止」才放开、记审计）；外部走了回读跟上；
// 读必失败的设备说「读不出」不说「没就绪」（B-I5）；没有复位的插件复位钮灰；操作员只读（页面上停止不另查权限）；停止的槽里设备没了右栏推迟一拍收起；
// 设备回来照样锁着（锁按名字记、跨重装）；重建后没有这台了右栏收起
int scenarioDeviceMotion() {
    auto* pSol = new qv::Solution();   // 20261014 ZJH 故意不释放（窗口引用它）
    QString strErr;
    expect(pSol->fromJson(QJsonDocument::fromJson(R"({"version": 1, "name": "motion", "stations": [],
        "motion": {"devices": {"M1": {"brand": "Fake", "device": "sim"}, "MB": {"brand": "Fake", "device": "broken"},
                               "MN": {"brand": "FakeNoReset", "device": "sim"}}}})").object(), &strErr), "solution loaded", strErr);
    auto* pHost = new qv::MotionPluginHost();   // 20261014 ZJH 故意不释放（设备的函数表在它手里）
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/motion"));
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/motion"));   // 20261102 ZJH P4-7：FakeNoReset 只给用例用，落用例目录
    auto* pReg = new qv::ToolRegistry();        // 20261014 ZJH 故意不释放（装配器引用它）
    auto* pSa = new quartz::app::SolutionAssembler(*pReg);   // 20261014 ZJH 故意不释放（钩子引用它；子进程 _Exit 退出）
    pSa->setMotionHost(pHost);
    expect(pSa->build(*pSol, qv::SimCameraConfig(), &strErr), "motion devices assembled", strErr);
    qv::MotionDevice* pDev = pSa->motionDevice(QStringLiteral("M1"));   // 20261014 ZJH 装配好的那台
    expect(pDev != nullptr, "device M1 open");
    if (!pDev) return 1;
    DeviceHooks dh;
    // 20261014 ZJH 被测钩子（20261029 ZJH 审核 A6-5：下面要点一笔 100 的长点动、没有装配工位定限位——放宽单步上限，生产缺省 10）
    quartz::app::installMotionHooks(&dh, pSa, nullptr, quartz::app::kMotionJogWaitMs, 1000.0);
    // 20261014 ZJH Q11b-T6 自查：停止钩子包一层——用例要它在停完之后把设备拆掉（模拟重建），看右栏不在按钮自己的槽里被删
    auto* pbDropOnHalt = new bool(false);   // 20261014 ZJH 故意不释放（钩子引用它）
    dh.fnMotionHalt = [fnReal = dh.fnMotionHalt, pbDropOnHalt, pSa, pSol](const QString& strDev, QString* pErr) {
        const bool bOk = fnReal(strDev, pErr);   // 20261014 ZJH 真停
        if (*pbDropOnHalt) {                      // 20261014 ZJH 停完把设备拆掉
            *pbDropOnHalt = false;
            qv::Solution solNo = *pSol;
            solNo.motion = QJsonObject();
            QString strBuildErr;
            pSa->build(solNo, qv::SimCameraConfig(), &strBuildErr);
        }
        return bOk;
    };
    auto* pWin = new DeviceWindow(*pSol, dh, nullptr);
    pWin->open();
    pump(200);
    expect(pWin->showMotionPageForTest(), "device window has the motion page");
    pump(200);
    expect(pWin->motionDeviceItemsForTest() == QStringList{QStringLiteral("M1"), QStringLiteral("MB"), QStringLiteral("MN")}, "the motion devices listed",
           pWin->motionDeviceItemsForTest().join(QStringLiteral(" / ")));
    const QStringList lstRows = pWin->motionAxisRowsForTest();   // 20261014 ZJH 「轴号|轴名|位置」
    expect(lstRows == QStringList{QStringLiteral("0|X|0.0000"), QStringLiteral("1|Y|0.0000"), QStringLiteral("2|Z|0.0000"), QStringLiteral("3|R|0.0000")},
           "four axes with names and positions", lstRows.join(QStringLiteral(" / ")));
    const QStringList lstStates = pWin->motionAxisStatesForTest();   // 20261014 ZJH 评审 A-M3 各轴状态格
    expect(lstStates.size() == 4 && lstStates.at(0).contains(QStringLiteral("到位")) && lstStates.at(3).contains(QStringLiteral("到位")),
           "each axis shows its own state", lstStates.join(QStringLiteral(" / ")));
    const QString strState = pWin->motionStateText();
    // 20261014 ZJH 评审 B-I3：「就绪」不能被「没就绪」凑数
    expect(strState.contains(QStringLiteral("M1")) && strState.contains(QStringLiteral("Fake")) && strState.contains(QStringLiteral("已连接"))
               && strState.contains(QStringLiteral("就绪、到位")) && !strState.contains(QStringLiteral("没就绪")),
           "state line: brand, connected, ready, in position", strState);
    // 20261014 ZJH 点动 Y：+0.25、再 −0.1（异步：起了就返回，回读报结论）
    const QString strJogKey = QStringLiteral("运动设备点动 M1 轴 1");
    const int nJog0 = auditCount(strJogKey);
    expect(pWin->jogMotionForTest(1, 1, 0.25), "jog + clicked");
    expect(pWin->motionStatusText().contains(QStringLiteral("点动中")), "footer says jogging", pWin->motionStatusText());
    expect(pumpUntil([pWin] { return pWin->motionAxisRowsForTest().value(1) == QStringLiteral("1|Y|0.2500") && !pWin->motionJogActiveForTest(); }, 3000),
           "Y moved by the step", pWin->motionAxisRowsForTest().value(1));
    expect(pumpUntil([pWin] { return pWin->motionStatusText().contains(QStringLiteral("点动了")); }, 3000), "footer says jogged", pWin->motionStatusText());
    expect(pWin->jogMotionForTest(1, -1, 0.1), "jog - clicked");
    expect(pumpUntil([pWin] { return pWin->motionAxisRowsForTest().value(1) == QStringLiteral("1|Y|0.1500") && !pWin->motionJogActiveForTest(); }, 3000),
           "Y moved back by the step", pWin->motionAxisRowsForTest().value(1));
    expect(auditCount(strJogKey) == nJog0 + 2, "both jogs audited", QString::number(auditCount(strJogKey) - nJog0));
    // 20261014 ZJH 外部走了：回读跟上
    QString strMoveErr;
    expect(pDev->moveAbs({2}, {0.75}, &strMoveErr), "moved Z outside the window", strMoveErr);
    expect(pumpUntil([pWin] { return pWin->motionAxisRowsForTest().value(2) == QStringLiteral("2|Z|0.7500"); }, 3000), "the poll picks up the outside move",
           pWin->motionAxisRowsForTest().value(2));
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261014 ZJH 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pWin->grab().save(strShotDir + QStringLiteral("/q11b-device-motion.png"));   // 20261014 ZJH 运动页：各轴位置与状态、状态行、点动反馈
        }
    }
    // 20261014 ZJH 评审 A-S1：点动在走时点动钮灰、停止照按并收掉它；评审 A-S2：停止锁住
    const QString strHaltKey = QStringLiteral("运动设备手动停止 M1");
    const int nHalt0 = auditCount(strHaltKey);
    expect(pWin->jogMotionForTest(2, 1, 100.0), "a long jog started");   // 20261014 ZJH 要走 0.5 s
    expect(pWin->motionJogActiveForTest(), "the jog is in flight");
    expect(!pWin->jogMotionForTest(0, 1, 0.1), "other jog buttons greyed while a jog runs");
    expect(pWin->haltMotionForTest(), "halt clicked during the jog");
    expect(!pWin->motionJogActiveForTest(), "halt closed the in-flight jog");
    expect(pWin->motionStatusText().contains(QStringLiteral("锁住")), "footer says halted and held", pWin->motionStatusText());
    expect(auditCount(strHaltKey) == nHalt0 + 1, "halt audited", QString::number(auditCount(strHaltKey) - nHalt0));
    pump(150);
    expect(pWin->motionStateText().contains(QStringLiteral("锁住")), "state line says held", pWin->motionStateText());
    expect(!pWin->jogMotionForTest(0, 1, 0.1), "jog greyed while held");
    const double dZ = pWin->motionAxisRowsForTest().value(2).section(QLatin1Char('|'), 2).toDouble();   // 20261014 ZJH Z 停在哪
    expect(dZ > 0.75 && dZ < 100.75, "Z stopped part way", pWin->motionAxisRowsForTest().value(2));
    const QString strRelKey = QStringLiteral("运动设备解除停止 M1");
    const int nRel0 = auditCount(strRelKey);
    expect(pWin->releaseMotionForTest(), "release clicked");
    expect(pWin->motionStatusText().contains(QStringLiteral("已解除停止")), "footer says released", pWin->motionStatusText());
    expect(auditCount(strRelKey) == nRel0 + 1, "release audited", QString::number(auditCount(strRelKey) - nRel0));
    expect(pWin->jogMotionForTest(0, 1, 0.1), "jog works after release");
    expect(pumpUntil([pWin] { return !pWin->motionJogActiveForTest(); }, 3000), "the jog after release finished");
    // 20261014 ZJH 复位
    const QString strResetKey = QStringLiteral("运动设备复位故障 M1");
    const int nReset0 = auditCount(strResetKey);
    expect(pWin->resetMotionForTest(), "reset clicked");
    expect(pWin->motionStatusText().contains(QStringLiteral("已复位")), "footer says reset", pWin->motionStatusText());
    expect(auditCount(strResetKey) == nReset0 + 1, "reset audited", QString::number(auditCount(strResetKey) - nReset0));
    // 20261014 ZJH 评审 B-I5：读必失败的设备——状态行说读不出、不说没就绪；各轴说读不出
    expect(pWin->selectMotionDeviceForTest(QStringLiteral("MB")), "select the broken device");
    pump(150);
    expect(pWin->motionStateText().contains(QStringLiteral("读不出")) && !pWin->motionStateText().contains(QStringLiteral("没就绪")),
           "a broken device says it cannot be read", pWin->motionStateText());
    expect(pWin->motionAxisStatesForTest() == QStringList{QStringLiteral("读不出"), QStringLiteral("读不出")}, "its axes say they cannot be read",
           pWin->motionAxisStatesForTest().join(QStringLiteral(" / ")));
    // 20261014 ZJH 没有复位故障的插件：复位钮灰
    expect(pWin->selectMotionDeviceForTest(QStringLiteral("MN")), "select the device without reset");
    pump(150);
    expect(!pWin->resetMotionForTest(), "reset greyed for a plugin without reset");
    expect(pWin->selectMotionDeviceForTest(QStringLiteral("M1")), "back to M1");
    pump(150);
    // 20261014 ZJH 操作员：点动、复位灰着（真程序里设备窗口只给有「设备设置」权限的人开；这里核页面本身不给停止另加闸）
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pWin->open();   // 20261014 ZJH 重摆右栏（按钮按此刻的权限）
    pump(200);
    expect(!pWin->jogMotionForTest(0, 1, 0.1), "operator: jog greyed");
    expect(!pWin->resetMotionForTest(), "operator: reset greyed");
    expect(pWin->motionStatusText().contains(QStringLiteral("只读")), "footer says read-only", pWin->motionStatusText());
    expect(pWin->haltMotionForTest(), "operator: halt still clickable");
    expect(auditCount(strHaltKey) == nHalt0 + 2, "operator's halt audited", QString::number(auditCount(strHaltKey) - nHalt0));
    expect(!pWin->releaseMotionForTest(), "operator: release greyed");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pWin->open();   // 20261014 ZJH 工程师：右栏按此刻的权限重摆
    pump(200);
    expect(pWin->releaseMotionForTest(), "engineer releases the operator's halt");
    pump(100);
    // 20261014 ZJH Q11b-T6 自查：停止的槽里设备没了——右栏不当场删（正在发 clicked 的按钮在里面），推迟一拍再收起
    *pbDropOnHalt = true;
    expect(pWin->haltMotionForTest(), "halt clicked while the device goes away");
    expect(pWin->motionAxisRowsForTest().size() == 4, "the panel is not rebuilt inside the click", pWin->motionAxisRowsForTest().join(QStringLiteral(" / ")));
    expect(pumpUntil([pWin] { return pWin->motionAxisRowsForTest().isEmpty(); }, 3000), "the panel collapses a moment later",
           pWin->motionAxisRowsForTest().join(QStringLiteral(" / ")));
    expect(pWin->motionStatusText().contains(QStringLiteral("读不到")), "footer says it cannot be read after the halt", pWin->motionStatusText());
    // 20261014 ZJH 设备回来了（重建时方案里又有它）：定时回读重建右栏；锁按名字记、跨重装，回来照样锁着
    expect(pSa->build(*pSol, qv::SimCameraConfig(), &strErr), "rebuilt with the motion device again", strErr);
    expect(pumpUntil([pWin] { return pWin->motionAxisRowsForTest().size() == 4; }, 3000), "the poll rebuilds the panel when the device is back",
           pWin->motionAxisRowsForTest().join(QStringLiteral(" / ")));
    expect(pumpUntil([pWin] { return pWin->motionStateText().contains(QStringLiteral("锁住")); }, 3000), "the device is back still held", pWin->motionStateText());
    expect(pWin->releaseMotionForTest(), "release after the rebuild");
    // 20261014 ZJH 重建后方案里没有这台了（装配器不再有它）：回读发现、右栏收起并说明
    qv::Solution solNo = *pSol;
    solNo.motion = QJsonObject();
    expect(pSa->build(solNo, qv::SimCameraConfig(), &strErr), "rebuilt without the motion device", strErr);
    expect(pumpUntil([pWin] { return pWin->motionAxisRowsForTest().isEmpty(); }, 3000), "the panel collapses when the device is gone",
           pWin->motionAxisRowsForTest().join(QStringLiteral(" / ")));
    expect(pWin->motionStatusText().contains(QStringLiteral("读不到")), "footer says it cannot be read", pWin->motionStatusText());
    return g_nFails == 0 ? 0 : 1;
}

int scenarioInspectorPick() {
    auto* pRig = new AsmUiRig(false, true);   // 20261013 ZJH 故意不释放
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kAsm);
    pRig->enterSetup();
    AsmStageBoard* pBoard = pRig->pWin->asmBoard();
    AsmInspector* pInsp = pRig->pWin->asmInspector();
    expect(pBoard != nullptr && pInsp != nullptr, "board and inspector exist");
    if (!pBoard || !pInsp) return 1;
    pump(400);
    pRig->pStage->setAxis(quartz::align::Axis3{1.5, -2.0, 0.5});
    expect(pumpUntil([pBoard] { return pBoard->recordGripEnabled(); }, 3000), "record grip enabled", pBoard->recordGripTip());
    expect(pBoard->clickRecordGrip(), "grip recorded", pBoard->hintText());
    pRig->pStage->setAxis(quartz::align::Axis3{});
    expect(fireAndWait(pRig, pBoard, qa::AsmAction::PickTeach), "taught");
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "slot 0 taught");
    // 20261013 ZJH 先点「拍照定位·料」：检查器跟上、没有示教槽表
    QTabWidget* pTabs = qobject_cast<QTabWidget*>(pRig->pEditor->propsWidget());
    expect(pBoard->clickCard(qa::trunk::kCapPart), "click capture-part card");
    pump(300);
    for (int i = 0; pTabs && i < pTabs->count(); ++i) {
        if (pTabs->widget(i) == pInsp) pTabs->setCurrentIndex(i);
    }
    pump(200);
    expect(pInsp->node() == qa::trunk::kCapPart && pInsp->pickSlotRowCount() == 0, "no slot table on the capture node", pInsp->node());
    // 20261013 ZJH 再点「拾取求解」卡片
    expect(pBoard->clickCard(qa::trunk::kPickSolve), "click pick-solve card");
    pump(300);
    expect(pInsp->node() == qa::trunk::kPickSolve, "inspector follows the pick-solve card", pInsp->node());
    expect(pInsp->pickSlotRowCount() == 1, "no slots: one row", QString::number(pInsp->pickSlotRowCount()));
    expect(pInsp->pickSlotCell(0, 0) == QStringLiteral("槽 0"), "row names slot 0", pInsp->pickSlotCell(0, 0));
    expect(pInsp->pickSlotCell(0, 2) == QStringLiteral("(1.5000, -2.0000, 0.5000°)"), "row shows the taught grip", pInsp->pickSlotCell(0, 2));
    expect(pInsp->pickSlotCell(0, 1) != QStringLiteral("—"), "row shows the teach time", pInsp->pickSlotCell(0, 1));
    // 20261013 ZJH 开分槽：四行、说朝向
    pRig->pRt->setNodeParam(qa::trunk::kPickSolve, QStringLiteral("slots"), true);
    expect(pumpUntil([pInsp] { return pInsp->pickSlotRowCount() == qa::kAsmPickSlots; }, 3000), "slots on: four rows", QString::number(pInsp->pickSlotRowCount()));
    expect(pInsp->pickSlotCell(1, 0).contains(QStringLiteral("90°")), "row 1 names its orientation", pInsp->pickSlotCell(1, 0));
    // 20261013 ZJH 没示教的槽清不了
    expect(pInsp->selectPickSlot(1), "select slot 1");
    expect(!pInsp->clearPickSlotEnabled(), "untaught slot cannot be cleared");
    expect(pInsp->clearPickSlotTip().contains(QStringLiteral("没示教过")), "tip says why", pInsp->clearPickSlotTip());
    // 20261013 ZJH 槽 1 也示教过（直接写引擎变量）：换到它时「清这一槽」照样亮——上膛只能靠换槽作废复原，不靠按钮变灰顺手复原
    pRig->pRt->vars().update([](qa::AsmVarsData& dv) { dv.pick.vecSlots[1] = dv.pick.vecSlots[0]; });
    expect(pumpUntil([pInsp] { return pInsp->pickSlotCell(1, 2) != QStringLiteral("—"); }, 3000), "slot 1 shows taught", pInsp->pickSlotCell(1, 2));
    // 20261013 ZJH 示教过的：第一下只上膛
    expect(pInsp->selectPickSlot(0), "select slot 0");
    expect(pInsp->clearPickSlotEnabled(), "taught slot can be cleared", pInsp->clearPickSlotTip());
    expect(!pInsp->clickClearPickSlot(), "first click only arms");
    expect(pInsp->pickSlotNoteText().contains(QStringLiteral("再点一次")), "note asks for a second click", pInsp->pickSlotNoteText());
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "still taught after the first click");
    // 20261013 ZJH 换一槽（示教过的，按钮照样亮）再换回来：上膛作废，又得两下
    expect(pInsp->selectPickSlot(1) && pInsp->clearPickSlotEnabled() && pInsp->selectPickSlot(0), "switch to the other taught slot and back", pInsp->clearPickSlotTip());
    expect(!pInsp->clickClearPickSlot(), "switching slots disarms: this click arms again");
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "still taught");
    // 20261013 ZJH Q9c 评审 B-M11：别的作废路径——① 3 秒没等到第二下：提示收起，再点又只上膛
    pump(3400);
    expect(pInsp->pickSlotNoteText().isEmpty(), "the arm note expires after 3 s", pInsp->pickSlotNoteText());
    expect(!pInsp->clickClearPickSlot(), "after the timeout the click arms again");
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "still taught after the timeout");
    // 20261013 ZJH ② 忙了（按钮变灰）：上膛作废
    pRig->bForceBusy = true;
    expect(pumpUntil([pInsp] { return !pInsp->clearPickSlotEnabled(); }, 3000), "clear greyed while busy", pInsp->clearPickSlotTip());
    pRig->bForceBusy = false;
    expect(pumpUntil([pInsp] { return pInsp->clearPickSlotEnabled(); }, 3000), "clear enabled again", pInsp->clearPickSlotTip());
    expect(!pInsp->clickClearPickSlot(), "after busy the click arms again");
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "still taught after busy");
    // 20261013 ZJH ③ 换了工步再回来：上膛作废
    expect(pBoard->clickCard(qa::trunk::kCapPart), "to the capture-part card");
    pump(300);
    expect(pBoard->clickCard(qa::trunk::kPickSolve), "back to the pick-solve card");
    pump(300);
    expect(pInsp->selectPickSlot(0), "select slot 0 again");
    expect(!pInsp->clickClearPickSlot(), "after switching nodes the click arms again");
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "still taught after switching nodes");
    // 20261013 ZJH Q9c 评审 B-M2：上膛之后 PLC 换了品种（检查器还没刷）——第二下带上膛时的品种，运行时拒。
    // 原来带第二下那一刻的品种：清的是新品种的槽 0（空的，回「清掉了」）
    // 20261102 ZJH 第 2 刀 P2（U1）：上膛时界面看的是换配方之前那份——第二下带的 owner 对不上，运行时拒
    // （上面已上膛：重新上膛，让上膛时记下的就是旧那份）
    pRig->strOwnerShown = QStringLiteral("assets/旧配方");
    pRig->bOwnerOverride = true;
    pump(1300);   // 20261102 ZJH 检查器跟上旧那份（上膛作废）
    expect(pInsp->selectPickSlot(0), "select slot 0 with the previous recipe shown");
    pInsp->clickClearPickSlot();   // 20261102 ZJH 上膛（旧那份）
    expect(!pInsp->clickClearPickSlot(), "the second click with the previous recipe's vars is refused", pInsp->pickSlotNoteText());
    expect(pInsp->pickSlotNoteText().contains(QStringLiteral("换过配方")), "note says the recipe changed", pInsp->pickSlotNoteText());
    pRig->bOwnerOverride = false;
    expect(pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "slot 0 still taught");
    expect(pumpUntil([pInsp] { return pInsp->pickSlotCell(0, 2) != QStringLiteral("—"); }, 3000), "table back on this recipe", pInsp->pickSlotCell(0, 2));
    // 20261013 ZJH 槽 1 的示教挪到槽 2：不分槽时第 2 行是槽 2（行号 ≠ 槽号）
    pRig->pRt->vars().update([](qa::AsmVarsData& dv) {
        dv.pick.vecSlots[2] = dv.pick.vecSlots[1];
        dv.pick.vecSlots[1] = qa::AsmPickTeach{};
    });
    expect(pumpUntil([pInsp] { return pInsp->pickSlotCell(2, 2) != QStringLiteral("—") && pInsp->pickSlotCell(1, 2) == QStringLiteral("—"); }, 3000),
           "slot 2 taught, slot 1 not", pInsp->pickSlotCell(2, 2));
    // 20261013 ZJH Q9c 评审 B-S1：选中的是要被删的那一行时关分槽——表从 4 行缩到 2 行（槽 0 + 示教过的槽 2），不崩
    //（原来选中变化的槽在删行半路上再 setRowCount，Debug 断言挂住）
    expect(pInsp->selectPickSlot(3), "select slot 3");
    pRig->pRt->setNodeParam(qa::trunk::kPickSolve, QStringLiteral("slots"), false);
    expect(pumpUntil([pInsp] { return pInsp->pickSlotRowCount() == 2; }, 3000), "slots off: slot 0 and the taught slot 2", QString::number(pInsp->pickSlotRowCount()));
    // 20261013 ZJH Q9c 评审 B-M10：不分槽时示教过的槽 2 照样列出来、写明用不到、能清（清的是槽 2，不是行号 1 那一槽）
    expect(pInsp->pickSlotCell(1, 0).contains(QStringLiteral("用不到")) && pInsp->pickSlotCell(1, 0).contains(QStringLiteral("槽 2")), "row 1 is the unused slot 2",
           pInsp->pickSlotCell(1, 0));
    expect(pInsp->pickSlotCell(1, 2) != QStringLiteral("—"), "row 1 is taught", pInsp->pickSlotCell(1, 2));
    expect(pInsp->selectPickSlot(1) && pInsp->clearPickSlotEnabled(), "the unused taught slot can be cleared", pInsp->clearPickSlotTip());
    expect(!pInsp->clickClearPickSlot(), "arm slot 2");
    expect(pInsp->clickClearPickSlot(), "second click clears slot 2", pInsp->pickSlotNoteText());
    expect(!pRig->pRt->vars().snapshot().pick.vecSlots.at(2).bValid && pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "slot 2 cleared, slot 0 kept");
    expect(pumpUntil([pInsp] { return pInsp->pickSlotRowCount() == 1; }, 3000), "back to one row", QString::number(pInsp->pickSlotRowCount()));
    // 20261013 ZJH 槽 0：两下清掉
    expect(pInsp->selectPickSlot(0), "select slot 0 for the final clear");
    expect(!pInsp->clickClearPickSlot(), "arm slot 0");
    expect(pInsp->clickClearPickSlot(), "second click clears", pInsp->pickSlotNoteText());
    expect(!pRig->pRt->vars().snapshot().pick.vecSlots.at(0).bValid, "slot 0 cleared");
    expect(auditCount(QStringLiteral("清掉")) == 2, "both clears audited");
    expect(pumpUntil([pInsp] { return pInsp->pickSlotCell(0, 2) == QStringLiteral("—"); }, 2000), "row shows untaught", pInsp->pickSlotCell(0, 2));
    expect(!pInsp->clearPickSlotEnabled(), "nothing left to clear in slot 0");
    return g_nFails == 0 ? 0 : 1;
}

}  // namespace

// 20261010 ZJH 子进程入口（TestMain 见到 --asm-ui-child 就调它，不进 doctest）。argv[2] = 场景，argv[3] = 根目录

// 20261015 ZJH Q13a-T5 场景 linectl：产线运行时接上运行画面（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §5、§6）——
// ① 不受控：启停按钮「启动」可按、chip「就绪」不带后缀；点启动 → 「运行中」、按钮「停止」；点停止 → 「就绪」
// ② 受 PLC 控制：按钮灰、chip 带「PLC」、tooltip 写控制方与控制块通道
// ③ 进调机：问「接管」→ 取消留在生产态、仍受控；接管 → 进调机、chip「接管」、按钮可按；回生产态 → 自动交还（按钮又灰）
// ④ 菜单那条路的手动接管（直接调运行时）→ 进调机（已接管不再问）→ 调机态里菜单「交还 PLC」灰 → 回生产态仍接管 → 换另一个工程师仍接管 →
//    降回操作员（注销）→ 自动交还、审计原因「降回操作员」（Q13a 评审 B-I10 / B-C1 / B-M12）
// ④b PLC 停线（不经顶栏按钮）→ 判定块回到「已停止」（Q13a 评审 B-I2）
// ⑤ 出错：启动失败 → chip「出错」、按钮「复位」；点复位 → 就绪
// ⑥ 受控 + 接管时顶栏没把窗口撑宽（量窗口实宽与最小宽）
namespace {

// 20261015 ZJH 过 nMs 毫秒点掉当前模态对话框上写着 strButton 的按钮（应付 QMessageBox::exec）
void answerModalLater(const QString& strButton, int nMs = 150) {
    QTimer::singleShot(nMs, [strButton] {
        QWidget* pModal = QApplication::activeModalWidget();   // 20261015 ZJH 此刻的模态框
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

// 20261015 ZJH 过 nMs 毫秒拿到此刻弹着的菜单交给 fn 看（看完关掉，不点任何一项）
void inspectPopupLater(std::function<void(QMenu*)> fn, int nMs = 150) {
    QTimer::singleShot(nMs, [fn] {
        auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());   // 20261015 ZJH 此刻的弹出菜单
        if (!pMenu) {
            std::printf("info no popup menu to inspect\n");
            fn(nullptr);
            return;
        }
        fn(pMenu);
        pMenu->close();   // 20261015 ZJH 什么都不选
    });
}

// 20261015 ZJH Q13d-T7：过 nMs 毫秒在此刻弹着的菜单里选文字含 strText 的那一项（设为当前项、按回车：QMenu::exec 交回它）
void choosePopupLater(const QString& strText, int nMs = 150) {
    // 20261015 ZJH 延时到菜单弹出来之后再动（菜单 exec 期间本函数早已返回，靠定时器插进它的事件循环）
    QTimer::singleShot(nMs, [strText] {
        auto* pMenu = qobject_cast<QMenu*>(QApplication::activePopupWidget());   // 20261015 ZJH 此刻的弹出菜单
        // 20261015 ZJH 没有弹出菜单：打一行提示就走（用例后面的 expect 会照出来）
        if (!pMenu) {
            std::printf("info no popup menu to choose from (%s)\n", qPrintable(strText));
            return;   // 20261015 ZJH 无从可选
        }
        // 20261015 ZJH 逐项找文字含 strText 的那一项
        for (QAction* pAct : pMenu->actions()) {
            if (!pAct->text().contains(strText)) continue;   // 20261015 ZJH 不是它：看下一项
            pMenu->setActiveAction(pAct);   // 20261015 ZJH 当前项
            QKeyEvent ev(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);   // 20261015 ZJH 合成一个回车按键
            QApplication::sendEvent(pMenu, &ev);   // 20261015 ZJH 回车 = 选它
            return;   // 20261015 ZJH 选中了，收工
        }
        std::printf("info popup menu has no %s\n", qPrintable(strText));   // 20261015 ZJH 菜单里没有这一项：打提示
        pMenu->close();   // 20261015 ZJH 关掉菜单，别让 exec 一直挂着
    });
}

// 20261015 ZJH 假产线步骤：起停只改一个布尔；启动可设失败
struct LineCtlFake {
    bool bStarted = false;   // 20261015 ZJH 在跑
    bool bStartOk = true;    // 20261015 ZJH 起不起得来
    QString strBusy;         // 20261015 ZJH 非空 = 有装配动作在跑（优雅停止要等它）
    qv::LineSteps steps() {
        qv::LineSteps s;
        s.fnAssemble = [this](QString*) { bStarted = false; return true; };
        s.fnStart = [this](QString* pErr) {
            if (!bStartOk) {
                if (pErr) *pErr = QStringLiteral("camera X failed");
                return false;
            }
            bStarted = true;
            return true;
        };
        s.fnStop = [this] { bStarted = false; };
        s.fnRelease = [this] { bStarted = false; };
        s.fnStarted = [this] { return bStarted; };
        s.fnHasStations = [] { return true; };
        s.fnBusyAction = [this] { return strBusy; };
        s.fnQuiesce = [] {};
        // 20261015 ZJH Q13d-T7：单次运行（一个参与工位「甲」；起停同上）
        s.fnJobStations = [] { return QStringList{QStringLiteral("甲")}; };   // 20261015 ZJH 参与单次运行的工位只有「甲」
        s.fnSingleStart = [this](const QStringList&, QString*) { bStarted = true; return true; };   // 20261015 ZJH 单次运行起：置在跑、总成功
        s.fnSingleStop = [this] { bStarted = false; };   // 20261015 ZJH 单次运行停：清在跑
        return s;
    }
};

}   // namespace

int scenarioLineCtl() {
    auto* pRig = new AsmUiRig();   // 20261015 ZJH 故意不释放（子进程 _Exit）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261015 ZJH 工程师：能进调机、能接管
    pump(150);
    auto* pFake = new LineCtlFake;          // 20261015 ZJH 假产线（不释放）
    auto* pRt = new qv::LineRuntime;        // 20261015 ZJH 产线运行时（不释放）
    pRt->setSteps(pFake->steps());
    auto* pHub = new qv::LineResultHub;     // 20261015 ZJH Q13d-T7：结果汇集器（不释放）
    pRt->setResultHub(pHub);   // 20261015 ZJH 挂上汇集器：参与工位出齐记录 → 运行时收尾回就绪
    auto* pAudit = new QStringList;         // 20261015 ZJH 记下的审计（「做了什么 → 到」，不释放）
    pRt->setAuditFn([pAudit](const QString&, const QString& w, const QString&, const QString& t) { pAudit->append(w + QStringLiteral(" -> ") + t); });
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pRig->pWin->setLineRuntime(pRt);
    pRig->pWin->setLineControlInfoFn([] {
        LineControlInfo ci;
        ci.strSummary = QStringLiteral("PLC 字块：plc（主站 127.0.0.1:502 · modbusTcp）· 基址 1000");
        ci.bLinkOk = true;
        return ci;
    });
    TopBar* pBar = pRig->pWin->findChild<TopBar*>();
    expect(pBar != nullptr, "top bar exists");
    if (!pBar) return 1;
    QPushButton* pRun = pBar->runButton();
    const int nWidth0 = pRig->pWin->width();                       // 20261015 ZJH 窗口实宽（台架 1600）
    const int nMin0 = pRig->pWin->minimumSizeHint().width();       // 20261015 ZJH 最小宽
    std::printf("info width0=%d min0=%d chip=%s\n", nWidth0, nMin0, qPrintable(pBar->runChipText()));
    // ---- ① 不受控 ----
    expect(pRun->isVisible() && pRun->isEnabled() && pRun->text() == QStringLiteral("启动"), "uncontrolled ready: button says start and is enabled");
    expect(pBar->runChipText().contains(QStringLiteral("就绪")) && !pBar->runChipText().contains(QStringLiteral("PLC")), "uncontrolled ready: chip says ready without a suffix");
    pRun->click();
    pump(100);
    expect(pRt->state() == qv::LineState::Running, "start from the top bar runs the line");
    expect(pRun->text() == QStringLiteral("停止") && pBar->runChipText().contains(QStringLiteral("运行中")), "running: button says stop, chip says running");
    pRun->click();
    pump(100);
    expect(pRt->state() == qv::LineState::Ready, "stop from the top bar stops the line");
    // ---- ② 受 PLC 控制 ----
    pRt->setRemoteControlled(true);
    pump(100);
    expect(!pRun->isEnabled(), "remote: the start button is greyed");
    expect(pBar->runChipText().contains(QStringLiteral("PLC")), "remote: chip shows the PLC suffix", pBar->runChipText());
    QWidget* pChip = pBar->runChipWidget();
    expect(pChip && pChip->toolTip().contains(QStringLiteral("基址 1000")) && pChip->toolTip().contains(QStringLiteral("已连接")),
           "remote: tooltip names the control block channel and its link", pChip ? pChip->toolTip() : QString());
    // ---- ③ 进调机：取消 → 留在生产态；接管 → 进调机 ----
    answerModalLater(QStringLiteral("取消"));
    emit pBar->appModeToggled(true);
    pump(400);
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "declining the takeover keeps production mode");
    expect(!pRt->takenOver(), "declining the takeover keeps PLC control");
    answerModalLater(QStringLiteral("接管"));
    emit pBar->appModeToggled(true);
    pump(400);
    expect(AppMode::instance().mode() == AppMode::Mode::Setup, "accepting the takeover enters setup");
    expect(pRt->takenOver() && pRt->takeOverOrigin() == qv::TakeOverOrigin::Setup, "the takeover came from entering setup");
    expect(pBar->runChipText().contains(QStringLiteral("接管")), "taken over: chip shows the takeover suffix", pBar->runChipText());
    expect(pRun->isEnabled(), "taken over: the start button is enabled");
    const int nWidthTaken = pRig->pWin->width();
    const int nMinTaken = pRig->pWin->minimumSizeHint().width();
    std::printf("info widthTaken=%d minTaken=%d\n", nWidthTaken, nMinTaken);
    expect(nWidthTaken == nWidth0, "the takeover suffix did not widen the window");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(300);
    expect(!pRt->takenOver(), "back to production releases the setup takeover");
    expect(!pRun->isEnabled(), "after release the start button is greyed again");
    // ---- ④ 手动接管 → 进调机 → 回生产态仍接管 → 换工程师仍接管 → 注销（降回操作员）自动交还 ----
    QString strWhy;
    expect(pRt->takeOver(QStringLiteral("eng"), qv::TakeOverOrigin::Manual, &strWhy), "manual takeover");
    emit pBar->appModeToggled(true);   // 20261015 ZJH 已接管：不再问
    pump(300);
    expect(AppMode::instance().mode() == AppMode::Mode::Setup, "a manual takeover enters setup without asking again");
    // 20261015 ZJH 调机态里菜单的「交还 PLC」灰（交还之后人还在调机态，重装会停起 PLC 正控制的线）
    bool bReleaseSeen = false;     // 20261015 ZJH 菜单里有没有这一项
    bool bReleaseEnabled = true;   // 20261015 ZJH 它可不可点
    inspectPopupLater([&bReleaseSeen, &bReleaseEnabled](QMenu* pMenu) {
        if (!pMenu) return;
        for (QAction* pAct : pMenu->actions()) {
            if (!pAct->text().contains(QStringLiteral("交还 PLC"))) continue;
            bReleaseSeen = true;
            bReleaseEnabled = pAct->isEnabled();
        }
    });
    emit pBar->runChipClicked();
    pump(300);
    expect(bReleaseSeen && !bReleaseEnabled, "in setup the menu offers 'return to PLC' greyed out");
    emit pBar->appModeToggled(false);   // 20261015 ZJH 回生产态（原来这里直接 setMode(Run)，已是生产态时原值返回、什么都没跑）
    pump(300);
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "back to production");
    expect(pRt->takenOver(), "a manual takeover survives going back to production");
    PermGuard::instance().login(QStringLiteral("eng2"), Role::Engineer);   // 20261015 ZJH 换另一个工程师
    pump(200);
    expect(pRt->takenOver(), "another engineer logging in keeps the takeover");
    PermGuard::instance().logout();
    pump(200);
    expect(!pRt->takenOver(), "logging out to operator releases the takeover");
    expect(!pAudit->isEmpty() && pAudit->last().contains(QStringLiteral("降回操作员")), "the release is audited as a logout", pAudit->isEmpty() ? QString() : pAudit->last());
    // ---- ④b PLC 停线（不经顶栏按钮）：判定块回到「已停止」 ----
    pRt->setRemoteControlled(false);
    pRt->submit(qv::LineCommand::StartContinuous, qv::LineCaller{qv::LineSource::Plc, QString()}, qv::LineArgs{}, nullptr);
    pump(150);
    auto* pVerdict = pRig->pWin->findChild<VerdictBlock*>();
    expect(pVerdict != nullptr, "verdict block exists");
    if (pVerdict) pVerdict->setVerdict(VerdictBlock::Verdict::Ok, 1, 1000);   // 20261015 ZJH 先显示一件
    pRt->submit(qv::LineCommand::Abort, qv::LineCaller{qv::LineSource::Plc, QString()}, qv::LineArgs{}, nullptr);
    pump(150);
    expect(pRt->state() == qv::LineState::Ready, "an external stop stopped the line");
    expect(pVerdict && pVerdict->isIdle(), "an external stop puts the verdict block back to stopped");
    // ---- ④c 优雅停止等动作期间：界面置忙、chip「停止中」、按钮灰；动作做完 → 就绪、不忙（Q13a 评审 B-V31）----
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(150);
    pRun->click();
    pump(150);
    expect(pRt->state() == qv::LineState::Running, "started again for the graceful stop");
    pFake->strBusy = QStringLiteral("装配1");
    pRun->click();
    pump(200);
    expect(AppMode::instance().busy() && pBar->runChipText().contains(QStringLiteral("停止中")) && !pRun->isEnabled(),
           "waiting for the running action: app busy, chip says stopping, button greyed", pBar->runChipText());
    pFake->strBusy.clear();
    pump(400);
    expect(pRt->state() == qv::LineState::Ready && !AppMode::instance().busy(), "the action finished: ready and no longer busy");
    // ---- ④d Q13d-T7：chip 菜单「运行一次」→ 单次运行；结果到了回就绪，判定块留着这一单（不换成「已停止」）----
    {
        bool bSeen = false;      // 20261015 ZJH 菜单里有没有「运行一次」
        bool bEnabled = false;   // 20261015 ZJH 可不可点
        // 20261015 ZJH 就绪时：菜单弹出后看「运行一次」在不在、可不可点（只看不选，看完由 inspectPopupLater 关菜单）
        inspectPopupLater([&bSeen, &bEnabled](QMenu* pMenu) {
            if (!pMenu) return;   // 20261015 ZJH 没弹出菜单：两个标志保持 false
            // 20261015 ZJH 逐项找「运行一次」
            for (QAction* pAct : pMenu->actions()) {
                if (!pAct->text().contains(QStringLiteral("运行一次"))) continue;   // 20261015 ZJH 不是它：看下一项
                bSeen = true;   // 20261015 ZJH 找到了
                bEnabled = pAct->isEnabled();   // 20261015 ZJH 记下可不可点
            }
        });
        emit pBar->runChipClicked();   // 20261015 ZJH 点运行 chip 弹出菜单
        pump(300);   // 20261015 ZJH 转事件循环，让定时器看菜单
        expect(bSeen && bEnabled, "ready: the chip menu offers 'run once'");   // 20261015 ZJH 就绪时能点「运行一次」
        choosePopupLater(QStringLiteral("运行一次"));   // 20261015 ZJH 这回菜单弹出后选「运行一次」
        emit pBar->runChipClicked();   // 20261015 ZJH 再点 chip 弹菜单
        pump(300);   // 20261015 ZJH 等选中、运行时进单次运行
        expect(pRt->state() == qv::LineState::SingleExecution, "run once enters single execution", qv::lineStateName(pRt->state()));   // 20261015 ZJH 进了单次运行
        if (pVerdict) pVerdict->setVerdict(VerdictBlock::Verdict::Ng, 3, 1000);   // 20261015 ZJH 这一单的结果上屏
        bool bSeenRunning = false;      // 20261015 ZJH 单次运行中菜单里的「运行一次」
        bool bEnabledRunning = true;    // 20261015 ZJH 单次运行中它可不可点（初值 true：要真读到灰掉才算过）
        // 20261015 ZJH 单次运行中：再看一遍菜单里的「运行一次」
        inspectPopupLater([&bSeenRunning, &bEnabledRunning](QMenu* pMenu) {
            if (!pMenu) return;   // 20261015 ZJH 没弹出菜单：标志保持初值
            // 20261015 ZJH 逐项找「运行一次」
            for (QAction* pAct : pMenu->actions()) {
                if (!pAct->text().contains(QStringLiteral("运行一次"))) continue;   // 20261015 ZJH 不是它：看下一项
                bSeenRunning = true;   // 20261015 ZJH 找到了
                bEnabledRunning = pAct->isEnabled();   // 20261015 ZJH 记下可不可点
            }
        });
        emit pBar->runChipClicked();   // 20261015 ZJH 点 chip 弹菜单
        pump(300);   // 20261015 ZJH 让定时器看菜单
        expect(bSeenRunning && !bEnabledRunning, "during the job 'run once' is greyed");   // 20261015 ZJH 作业在跑时「运行一次」灰掉
        qv::RunRecord rec;   // 20261015 ZJH 参与工位出记录 → 汇集器说齐了
        rec.strStation = QStringLiteral("甲");   // 20261015 ZJH 来自参与工位「甲」
        rec.bHasFrame = true;   // 20261015 ZJH 有图（算作出了记录）
        rec.bOk = false;   // 20261015 ZJH 判定 NG（同上屏的结果）
        pHub->onRecord(rec);   // 20261015 ZJH 交给汇集器：参与工位齐了 → 运行时收尾
        pump(300);   // 20261015 ZJH 等收尾回就绪、界面刷新
        // 20261015 ZJH 回就绪；判定块留着这一单（不变空闲）；窗口没被撑宽
        expect(pRt->state() == qv::LineState::Ready, "the job finished: back to ready", qv::lineStateName(pRt->state()));
        expect(pVerdict && !pVerdict->isIdle(), "the verdict block keeps the job's result");
        expect(pRig->pWin->width() == nWidth0, "run once did not widen the window");
    }
    // ---- ⑤ 出错 → 复位 ----
    pRt->setRemoteControlled(false);
    pFake->bStartOk = false;
    answerModalLater(QStringLiteral("OK"), 300);   // 20261015 ZJH 启动失败弹的警告框（标准按钮 OK）
    pRun->click();
    pump(600);
    expect(pRt->state() == qv::LineState::Error, "a failing start enters error");
    expect(pRun->text() == QStringLiteral("复位") && pBar->runChipText().contains(QStringLiteral("出错")), "error: button says reset, chip says error", pBar->runChipText());
    expect(pChip && pChip->toolTip().contains(QStringLiteral("camera X failed")), "error: tooltip carries the reason", pChip ? pChip->toolTip() : QString());
    pFake->bStartOk = true;
    pRun->click();
    pump(200);
    expect(pRt->state() == qv::LineState::Ready && pRun->text() == QStringLiteral("启动"), "reset brings the line back to ready");
    // ---- ⑥ 窗口实宽 ----
    expect(pRig->pWin->width() == nWidth0, "window width unchanged at the end");
    return g_nFails == 0 ? 0 : 1;
}

// 20261102 ZJH P4-6 场景 untrainedstart（用户 11-01 现场走查第 7 条「没训练也能开线」：轮廓匹配没训练就点「启动」，一开就连续 NG 加报警，空跑了 331 件）：
// ① 顶栏「启动」时方案里有没训练的模板类工具：先弹框点名「工位/节点」、说会一直判 NG，按钮「仍然启动 / 取消」，缺省 = 取消、Esc 也是取消；点取消不开线；
// ② 点「仍然启动」照开；停线不问；③ PLC 发来的启动不弹框照常开、记一条 WARN 点名工具；④ 训好之后不问
int scenarioUntrainedStart() {
    auto* pRig = new AsmUiRig();   // 20261102 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;   // 20261102 ZJH 台架没搭成：做不下去
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261102 ZJH 工程师
    qv::StationDef* pPlain = pRig->sol.station(kPlain);                    // 20261102 ZJH 普通检测工位
    expect(pPlain != nullptr, "plain station exists");
    if (!pPlain) return 1;   // 20261102 ZJH 没有普通工位：做不下去
    qv::FlowNode nMatch;                             // 20261102 ZJH 没训练的轮廓匹配
    nMatch.strName = QStringLiteral("轮廓匹配");   // 20261102 ZJH 节点名
    nMatch.strType = QStringLiteral("ShapeMatch");   // 20261102 ZJH 形状匹配：模板类，要训练
    pPlain->flow.nodes << nMatch;   // 20261102 ZJH 挂进普通工位（没有参考图 = 没训练）
    auto* pFake = new LineCtlFake;          // 20261102 ZJH 假产线（不释放）
    auto* pRt = new qv::LineRuntime;        // 20261102 ZJH 产线运行时（不释放）
    pRt->setSteps(pFake->steps());   // 20261102 ZJH 生命周期各步交给假产线
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pRig->pWin->setLineRuntime(pRt);   // 20261102 ZJH 运行画面接上产线
    TopBar* pBar = pRig->pWin->findChild<TopBar*>();   // 20261102 ZJH 顶栏
    expect(pBar != nullptr, "top bar exists");
    if (!pBar) return 1;   // 20261102 ZJH 没有顶栏：做不下去
    QPushButton* pRun = pBar->runButton();   // 20261102 ZJH 启停按钮
    // 20261102 ZJH 确认框口子：记下框里的字、缺省按钮、逃逸按钮、各按钮的字，再点 *pstrAnswer 那一颗
    auto* pnAsked = new int(0);                              // 20261102 ZJH 弹过几次
    auto* pstrText = new QString;                            // 20261102 ZJH 框里的字
    auto* pstrDefault = new QString;                         // 20261102 ZJH 缺省按钮的字
    auto* pstrEscape = new QString;                          // 20261102 ZJH 逃逸按钮的字
    auto* pLstButtons = new QStringList;                     // 20261102 ZJH 各按钮的字
    auto* pstrAnswer = new QString(QStringLiteral("取消"));  // 20261102 ZJH 要点哪一颗
    pRig->pWin->setStartConfirmHook([=](QMessageBox& box) {   // 20261102 ZJH 注入口子：不弹框
        ++*pnAsked;                                                                    // 20261102 ZJH 弹了一次
        *pstrText = box.text();                                                        // 20261102 ZJH 框里的字
        *pstrDefault = box.defaultButton() ? box.defaultButton()->text() : QString();  // 20261102 ZJH 回车点哪颗
        *pstrEscape = box.escapeButton() ? box.escapeButton()->text() : QString();     // 20261102 ZJH Esc / × 算哪颗
        pLstButtons->clear();   // 20261102 ZJH 这一次的
        for (QAbstractButton* pB : box.buttons()) *pLstButtons << pB->text();         // 20261102 ZJH 各按钮
        for (QAbstractButton* pB : box.buttons()) {                                    // 20261102 ZJH 点要点的那颗
            if (pB->text() == *pstrAnswer) { pB->click(); break; }   // 20261102 ZJH 点它（不 exec 也记得点了哪颗）
        }
    });
    // 20261102 ZJH 日志里点名轮廓匹配、说没训练的 WARN 有几条
    auto fnWarns = [] {   // 20261102 ZJH 数 WARN
        quartz::foundation::Logger::instance().flush();   // 20261102 ZJH 等写线程排空
        int n = 0;                                        // 20261102 ZJH 条数
        for (const QString& strLine : g_pAudit->snapshot()) {   // 20261102 ZJH 逐行日志
            if (strLine.contains(QStringLiteral("还没训练")) && strLine.contains(QStringLiteral("轮廓匹配"))) ++n;   // 20261102 ZJH 是这一条
        }
        return n;   // 20261102 ZJH 交回
    };
    // ---- ① 取消 ----
    pRun->click();   // 20261102 ZJH 点「启动」
    pump(200);
    expect(*pnAsked == 1, "starting with an untrained template tool asks first", QString::number(*pnAsked));
    expect(pstrText->contains(kPlain + QStringLiteral("/轮廓匹配")) && pstrText->contains(QStringLiteral("一直判 NG")), "the box names station/tool and says it will keep failing", *pstrText);
    expect(pLstButtons->contains(QStringLiteral("仍然启动")) && pLstButtons->contains(QStringLiteral("取消")), "buttons: start anyway / cancel", pLstButtons->join(QLatin1Char(',')));
    expect(*pstrDefault == QStringLiteral("取消"), "the default button is cancel", *pstrDefault);
    expect(*pstrEscape == QStringLiteral("取消"), "Esc and the title bar close also cancel", *pstrEscape);
    expect(pRt->state() == qv::LineState::Ready, "cancel: the line stays ready");
    // ---- ② 仍然启动；停线不问 ----
    *pstrAnswer = QStringLiteral("仍然启动");   // 20261102 ZJH 这回点仍然启动
    pRun->click();   // 20261102 ZJH 点「启动」
    pump(200);
    expect(*pnAsked == 2 && pRt->state() == qv::LineState::Running, "start anyway: the line runs", QString::number(*pnAsked));
    pRun->click();   // 20261102 ZJH 点「停止」
    pump(200);
    expect(*pnAsked == 2 && pRt->state() == qv::LineState::Ready, "stopping does not ask", QString::number(*pnAsked));
    // ---- ③ PLC 发来的启动：不弹框、照常开、记一条 WARN ----
    const int nWarn0 = fnWarns();   // 20261102 ZJH 之前有几条
    pRt->submit(qv::LineCommand::StartContinuous, qv::LineCaller{qv::LineSource::Plc, QString()}, qv::LineArgs{}, nullptr);   // 20261102 ZJH PLC 发启动
    pump(200);
    expect(pRt->state() == qv::LineState::Running && *pnAsked == 2, "a PLC start runs without asking", QString::number(*pnAsked));
    expect(fnWarns() == nWarn0 + 1, "a PLC start logs one warning naming the untrained tool", QString::number(fnWarns() - nWarn0));
    pRt->submit(qv::LineCommand::Abort, qv::LineCaller{qv::LineSource::Plc, QString()}, qv::LineArgs{}, nullptr);   // 20261102 ZJH PLC 停线
    pump(200);
    // ---- ④ 训好之后：不问 ----
    for (qv::FlowNode& n : pRig->sol.station(kPlain)->flow.nodes) {   // 20261102 ZJH 给轮廓匹配一张参考图（= 训过）
        if (n.strName == QStringLiteral("轮廓匹配")) n.params.set(QStringLiteral("refImage"), QStringLiteral("assets/检测1/轮廓匹配.ref.png"));   // 20261102 ZJH 有参考图 = 训过
    }
    pRun->click();   // 20261102 ZJH 点「启动」
    pump(200);
    expect(*pnAsked == 2 && pRt->state() == qv::LineState::Running, "all trained: starts without asking", QString::number(*pnAsked));
    pRun->click();   // 20261102 ZJH 点「停止」收尾
    pump(200);
    return g_nFails == 0 ? 0 : 1;   // 20261102 ZJH 失败数归成退出码
}

// 20261015 ZJH Q13b 场景 recipes：运行画面接上换型管理器——下拉按「号 · 名」列出；换型管理器自己换了型（PLC 准备配方走的就是这条）
// 之后下拉选中项跟上（原来 setSolutionName 按方案名找、下拉标签是「号 · 名」，永远找不到）
int scenarioRecipes() {
    auto* pRig = new AsmUiRig();   // 20261015 ZJH 故意不释放（子进程 _Exit）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    auto* pDir = new QTemporaryDir;   // 20261015 ZJH 方案目录（不释放：子进程 _Exit）
    expect(pDir->isValid(), "temp recipe dir");
    for (const QString& strName : {QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}) {
        QFile f(pDir->path() + QLatin1Char('/') + strName + QStringLiteral(".json"));
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write(QStringLiteral("{\"name\":\"%1\",\"stations\":[]}").arg(strName).toUtf8());
    }
    auto* pMgr = new qv::RecipeManager(pRig->sol, pDir->path() + QStringLiteral("/a.json"));   // 20261015 ZJH 不释放
    pMgr->setLoader([](const QString& strPath, qv::Solution* pOut, QString*) {
        *pOut = qv::Solution::makeEmpty(QFileInfo(strPath).completeBaseName());
        return true;
    });
    pMgr->setAssembler([](QString*) { return true; }, [](QString*) { return true; }, [](QString*) { return true; });
    pRig->pWin->setRecipeManager(pMgr, pDir->path());
    pump(150);
    TopBar* pBar = pRig->pWin->findChild<TopBar*>();
    expect(pBar != nullptr, "top bar exists");
    if (!pBar) return 1;
    QComboBox* pCombo = pBar->recipeCombo();
    expect(pCombo->count() == 3, "three recipes listed", QString::number(pCombo->count()));
    expect(pCombo->currentText().startsWith(QStringLiteral("1 ")), "the running recipe is selected", pCombo->currentText());
    QString strErr;
    expect(pMgr->switchTo(2, &strErr), "the manager switches to recipe 2 (as a PLC prepare does)", strErr);
    pump(200);
    expect(pCombo->currentText().startsWith(QStringLiteral("2 ")), "the combo follows a switch it did not start", pCombo->currentText());
    expect(pCombo->count() == 3, "still three recipes listed");
    // 20261015 ZJH Q13b 评审 B-M17：配方管理里选中 b 点「设为缺省」→ 那一项带「★ 缺省」、按钮变「取消缺省」，配置里记下 b.json
    pMgr->setStartupStore(pDir->path() + QStringLiteral("/config/recipes.json"));
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261015 ZJH 配方管理只在调机态（设置已指到临时目录）
    pump(100);
    // 20261024 ZJH P2-a4：开着老格式单文件方案时调机态也不给「＋ 新建配方…」（那等于把它拆成流程 + 配方）——下拉照旧三项
    expect(pCombo->count() == 3, "old-format solution open: no new-recipe entry in setup mode", QString::number(pCombo->count()));
    // 20261027 ZJH P2-h1（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：配方管理是调机态主窗口里的一页（不弹模态框）；全程量窗口层级 ≤ 2
    quartz::test::WindowDepthProbe probe;
    emit pBar->recipeManageClicked();   // 20261015 ZJH 打开配方管理
    pump(100);
    RecipeManagerPage* pPage = pRig->pWin->recipePage();
    expect(pPage && pPage->isVisible() && pRig->pWin->setupPage() == 5, "the recipe manager opens as a page in the main window", QString::number(pRig->pWin->setupPage()));
    expect(QApplication::activeModalWidget() == nullptr, "no modal dialog for the recipe manager");
    if (!pPage) return 1;
    QListWidget* pList = pPage->list();
    expect(pList->count() == 3, "three recipes on the page", QString::number(pList->count()));
    // 20261015 ZJH Q13b 评审 B-M17：选中 b 点「设为缺省」→ 那一项带「★ 缺省」、按钮变「取消缺省」，配置里记下 b.json
    pList->setCurrentRow(1);
    pPage->btnDefault()->click();
    pump(50);
    // 20261028 ZJH P3-b：★ 字换成行首状态图标——字里写「缺省」、行首有图标（正在跑的那份优先挂播放图标，所以这里不认是哪一枚）
    expect(pList->item(1) && pList->item(1)->text().contains(QStringLiteral("缺省")) && !pList->item(1)->icon().isNull(), "the recipe manager marks the default recipe");
    // 20261028 ZJH P3-b2 评审：认清是哪一枚——b 既在跑又是缺省，行首是播放；别的行是普通配方图标（原断言「有图标」每行都成立）
    expect(pList->item(1)->data(Qt::UserRole + 4).toString() == QString::fromLatin1(icons::kPlay), "running and default: the play icon wins", pList->item(1)->data(Qt::UserRole + 4).toString());
    expect(pList->item(0)->data(Qt::UserRole + 4).toString() == QString::fromLatin1(icons::kRecipe), "a plain recipe has the recipe icon", pList->item(0)->data(Qt::UserRole + 4).toString());
    expect(pList->currentRow() == 1 && pPage->btnDefault()->text() == QStringLiteral("取消缺省"), "the default button turns into clear-default for the default recipe");
    expect(pMgr->defaultRecipeFile() == QStringLiteral("b.json"), "the default recipe is stored", pMgr->defaultRecipeFile());
    // 20261027 ZJH 正在跑的那份（2 号 b）删不了：选中它「删除」灰着
    for (int r = 0; r < pList->count(); ++r) {
        if (pList->item(r)->data(Qt::UserRole + 1).toBool()) pList->setCurrentRow(r);
    }
    expect(pList->currentItem() && pList->currentItem()->text().contains(QStringLiteral("正在跑")) && !pPage->btnDelete()->isEnabled(), "the running recipe cannot be deleted");
    // 20261027 ZJH 外面换了型（PLC 准备配方那种）：页上「正在跑」那一行跟上
    expect(pMgr->switchTo(1, &strErr), "an outside switch while the page is open", strErr);
    pump(200);
    expect(pList->item(0) && pList->item(0)->text().contains(QStringLiteral("正在跑")) && !pList->item(1)->text().contains(QStringLiteral("正在跑")), "the page follows an outside recipe switch",
           pList->item(0) ? pList->item(0)->text() : QString());
    // 20261027 ZJH 对比摆在右栏（原来又开一个对话框）；没勾就推——表下说一句（原来再弹一个信息框）
    pList->setCurrentRow(2);
    pPage->btnDiff()->click();
    pump(100);
    expect(pPage->right() == RecipeManagerPage::Right::Diff && QApplication::activeModalWidget() == nullptr, "the diff shows in the right column");
    pPage->diffPanel()->pushButton()->click();
    pump(50);
    {
        auto* pNote = pPage->diffPanel()->findChild<QLabel*>(QStringLiteral("recipeDiffNote"));
        expect(pNote && pNote->text().contains(QStringLiteral("一行都没勾")) && QApplication::activeModalWidget() == nullptr, "pushing with nothing checked says so under the table",
               pNote ? pNote->text() : QString());
    }
    // 20261027 ZJH P2-h1 评审 2：页开着时外面换了型——右边的对比作废（A 那一边已不是正在跑的那份）
    expect(pMgr->switchTo(2, &strErr), "an outside switch with the diff open", strErr);
    pump(200);
    expect(pPage->right() == RecipeManagerPage::Right::Hint && pPage->message().contains(QStringLiteral("作废")), "a recipe switch drops the open diff", pPage->message());
    expect(pMgr->switchTo(1, &strErr), "switch back", strErr);
    pump(200);
    // 20261027 ZJH 评审 3：开着对比切生产态再回来——从工作台开始、右栏回提示
    pPage->btnDiff()->click();
    pump(100);
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    expect(!pPage->isVisible(), "the recipe page hides in production mode");
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    expect(pRig->pWin->setupPage() == 0 && pPage->right() == RecipeManagerPage::Right::Hint, "back in setup mode the workbench shows and the old diff is gone", QString::number(pRig->pWin->setupPage()));
    emit pBar->recipeManageClicked();
    pump(100);
    // 20261027 ZJH 删除：确认框从页上弹（2 级），点「是」→ 列表少一项、右栏回提示（删之前右栏摆着它的对比）
    pPage->btnDiff()->click();
    pump(100);
    expect(pPage->right() == RecipeManagerPage::Right::Diff, "the diff of the recipe about to be deleted is open");
    bool bSawConfirm = false;   // 20261027 ZJH 确认框真弹了
    QTimer::singleShot(150, [&bSawConfirm] {
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            bSawConfirm = true;
            if (QAbstractButton* pYes = pBox->button(QMessageBox::Yes)) pYes->click();
        }
    });
    pPage->btnDelete()->click();
    pump(100);
    expect(bSawConfirm && pList->count() == 2 && pPage->message().contains(QStringLiteral("已删除")), "delete confirms from the page and removes the recipe", pPage->message());
    expect(pPage->right() == RecipeManagerPage::Right::Hint, "the right column is back to the hint after a delete");
    // 20261027 ZJH 改名：名字框从页上弹。改名会刷顶栏下拉，但正在跑的没换——右栏开着的对比留着（只在换了型时作废）
    pList->setCurrentRow(0);
    pPage->btnDiff()->click();
    pump(100);
    expect(pPage->right() == RecipeManagerPage::Right::Diff, "a diff is open before the rename");
    pList->setCurrentRow(1);
    QTimer::singleShot(150, [] {
        if (auto* pDlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
            pDlg->setTextValue(QStringLiteral("bb"));
            pDlg->accept();
        }
    });
    pPage->btnRename()->click();
    pump(100);
    expect(pPage->message().contains(QStringLiteral("bb")), "rename asks from the page", pPage->message());
    pump(100);
    expect(pPage->right() == RecipeManagerPage::Right::Diff, "a combo refresh without a recipe switch keeps the open diff");
    expect(probe.maxDepth() <= 2, "the recipe manager never goes deeper than two window levels", probe.windowsAtMax().join(QStringLiteral(", ")));
    // 20261027 ZJH 换成没有「增删改配方」的人：离开配方管理页（原来闲置降权只 reject 活动模态）
    PermGuard::instance().login(QStringLiteral("uiop"), Role::Operator);
    pump(100);
    expect(pRig->pWin->setupPage() != 5 && !pPage->isVisible(), "an operator is taken off the recipe page", QString::number(pRig->pWin->setupPage()));
    PermGuard::instance().login(QStringLiteral("asmui"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    emit pBar->recipeManageClicked();
    pump(100);
    expect(pRig->pWin->setupPage() == 5 && pPage->isVisible(), "the recipe page opens again for an engineer");
    // 20261027 ZJH ‹ 返回：回工作台、页藏起来
    pPage->btnBack()->click();
    pump(50);
    expect(pRig->pWin->setupPage() == 0 && !pPage->isVisible(), "back returns to the workbench");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    // 20261015 ZJH Q13b 评审 A-M3 / B-M10：当前方案不在方案库里（方案目录外的一份）→ 下拉不选任何一项（原来自动选中第 0 项：显示乙、实际跑甲）
    QDir().mkpath(pDir->path() + QStringLiteral("/outside"));
    {
        QFile f(pDir->path() + QStringLiteral("/outside/x.json"));
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write("{\"name\":\"x\",\"stations\":[]}");
    }
    expect(pMgr->openPath(pDir->path() + QStringLiteral("/outside/x.json"), &strErr), "a solution outside the catalog opens", strErr);
    pump(200);
    expect(pCombo->currentIndex() == -1, "the combo selects nothing while the running solution is not in the catalog", QString::number(pCombo->currentIndex()));
    expect(pCombo->count() == 2, "the catalog is still listed (one recipe was deleted on the page)", QString::number(pCombo->count()));
    return g_nFails == 0 ? 0 : 1;
}

// =====================================================================================
// 20261020 ZJH Q15b-P3 设备窗口「通讯」页（设计 docs/superpowers/specs/2026-10-20-quartz-q15b-comm-page-design.md R3–R11，取舍 B-a…B-i）：
// 真宿主 + 假通讯插件（testroot/plugins/comm 的 fakeui 变体）+ 真钩子；配置落在子进程的临时根下
// =====================================================================================
namespace {

// 20261020 ZJH 读回临时根下的通讯插件配置（整份；读不成 = 假）
bool savedCommCfg(quartz::app::CommPluginsConfig* pCfg) {
    QString strErr;
    return quartz::app::loadCommPluginsConfig(quartz::app::commPluginsConfigPath(), pCfg, &strErr);
}

// 20261020 ZJH 读回临时根下编号为 nId 的那个实例
quartz::app::CommInstanceConfig savedComm(int nId, bool* pFound) {
    quartz::app::CommPluginsConfig cfg;
    *pFound = false;
    if (!savedCommCfg(&cfg)) return quartz::app::CommInstanceConfig{};
    for (const quartz::app::CommInstanceConfig& c : cfg.vecInstances) {
        if (c.nId == nId) {
            *pFound = true;
            return c;
        }
    }
    return quartz::app::CommInstanceConfig{};
}

// 20261020 ZJH 通讯页日志框里含 strKey 的行数（宿主推送刷进来的）
int commLogCount(const CommPage* pPage, const QString& strKey) {
    int n = 0;
    for (const QString& s : pPage->logLinesForTest()) {
        if (s.contains(strKey)) ++n;
    }
    return n;
}

}   // namespace

// 20261027 ZJH P2-h2（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：系统设置是主窗口里的一页（两态都能开、盖住面板区），
// 改一项就生效；存储一节的确认框、加用户的小框都从页上弹——全程 ≤ 2 级
int scenarioSettings() {
    auto* pRig = new AsmUiRig();   // 20261027 ZJH 故意不释放（子进程 _Exit）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    RunWindow* pWin = pRig->pWin.get();
    SystemSettingsPage* pPage = pWin->settingsPage();
    expect(pPage != nullptr, "the settings page exists");
    if (!pPage) return 1;
    // ---- 组合根那份接线换成假的：存储配置在内存里、提交记次数 ----
    auto* pCfg = new qv::StorageConfig();   // 20261027 ZJH 此刻「生效」的那一份（不释放）
    pCfg->disk.nOkDays = 30;
    pCfg->disk.nNgDays = 90;
    pCfg->disk.dMaxGB = 12.34;   // 20261027 ZJH 评审 5：控件一位小数——人没动它就不能被写成 12.3
    int nCommits = 0;   // 20261027 ZJH 提交了几次
    StorageSettingsPanel* pSt = pPage->storage();
    pSt->setSourceFn([pCfg] { return *pCfg; }, [] { return QStringList{QStringLiteral("工位1")}; });
    pSt->setPreviewFn([](const qv::StorageConfig&) { return QStringLiteral("删 3 张 OK 图"); });
    pSt->setCommitFn([pCfg, &nCommits](const qv::StorageConfig& cfgNew, const qv::StorageConfig&, QString* pMsg) {
        *pCfg = cfgNew;
        ++nCommits;
        if (pMsg) *pMsg = QStringLiteral("存储设置已生效");
        return true;
    });
    pPage->setStorageAvailable(true);
    auto* pTmp = new QTemporaryDir;   // 20261027 ZJH 用户表 / 诊断包（不释放）
    auto* pUsers = new UserStore();
    pUsers->ensureDefaults();
    const QString strUsersPath = pTmp->path() + QStringLiteral("/users.json");
    pPage->users()->setStore(pUsers, strUsersPath);
    pPage->setLogSnapshotFn([] { return QStringList{QStringLiteral("2026-10-27 10:00:00 [I] 日志第一行")}; });
    pPage->setDiagExportFn([pTmp](QString*) { return pTmp->path() + QStringLiteral("/diag.zip"); });
    TopBar* pBar = pWin->findChild<TopBar*>();
    StatusFooter* pFooter = pWin->findChild<StatusFooter*>();
    expect(pBar && pFooter, "top bar and footer exist");
    if (!pBar || !pFooter) return 1;
    quartz::test::WindowDepthProbe probe;
    // ---- 生产态打开：盖住面板区、产线照跑（不切态）----
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    StationGrid* pGrid = pWin->findChild<StationGrid*>();   // 20261027 ZJH 面板区里的格子：页开着时跟着面板区藏起
    const bool bGridShown = pGrid && pGrid->isVisible();
    expect(bGridShown, "the station grid shows in production mode before settings open");
    emit pBar->settingsClicked();
    pump(100);
    expect(pWin->settingsPageOpen() && pPage->isVisible() && QApplication::activeModalWidget() == nullptr, "settings open as a page in production mode");
    expect(pGrid && !pGrid->isVisible(), "the panel area hides behind the settings page");
    expect(AppMode::instance().mode() == AppMode::Mode::Run, "opening settings does not leave production mode");
    expect(pPage->section() == SystemSettingsPage::Section::General, "the top bar opens the general section");
    // ---- 常规：勾一下就写、记审计 ----
    const bool bAutoRun0 = AppSettings::autoRunOnChange();
    const int nAudit0 = auditCount(QStringLiteral("设置/改参自动运行到此"));
    pPage->general()->chkAutoRun()->click();
    pump(50);
    expect(AppSettings::autoRunOnChange() == !bAutoRun0 && auditCount(QStringLiteral("设置/改参自动运行到此")) == nAudit0 + 1, "a general toggle writes and audits at once");
    pPage->general()->chkAutoRun()->click();   // 20261027 ZJH 拨回去
    pump(50);
    // 20261027 ZJH 评审 2：闲置分钟连着改两次（箭头连按）——停手写一次、一条审计
    {
        GeneralSettingsPanel* pGen = pPage->general();
        if (!pGen->chkIdle()->isChecked()) pGen->chkIdle()->click();
        pump(50);
        const int nIdleAudit0 = auditCount(QStringLiteral("设置/闲置分钟"));
        const int nIdle0 = pGen->spinIdle()->value();
        pGen->spinIdle()->setValue(nIdle0 + 1);
        pGen->spinIdle()->setValue(nIdle0 + 2);
        pump(100);
        expect(AppSettings::idleLogoutMinutes() == nIdle0, "stepped idle minutes are not written before the pause", QString::number(AppSettings::idleLogoutMinutes()));
        pump(600);
        expect(AppSettings::idleLogoutMinutes() == nIdle0 + 2 && auditCount(QStringLiteral("设置/闲置分钟")) == nIdleAudit0 + 1, "stepped idle minutes are written once after the pause",
               QString::number(auditCount(QStringLiteral("设置/闲置分钟")) - nIdleAudit0));
        pGen->chkIdle()->click();   // 20261027 ZJH 关回去（别在子进程里闲置降权）
        pump(50);
    }
    // ---- 底栏「存图」格：开到存储一节 ----
    emit pFooter->persistChipClicked();
    pump(100);
    expect(pPage->section() == SystemSettingsPage::Section::Storage && pSt->isVisible(), "the footer chip opens the storage section");
    expect(pSt->spinOkDays()->value() == 30, "the storage section shows the applied config", QString::number(pSt->spinOkDays()->value()));
    // ---- 不激进的改动：当场提交 ----
    pSt->cmbMode()->setCurrentIndex(pSt->cmbMode()->findData(QStringLiteral("all")));
    pump(50);
    expect(nCommits == 1 && pCfg->images.mode == qv::ImageSaveMode::All && pSt->note().contains(QStringLiteral("已生效")), "a storage change takes effect at once", pSt->note());
    expect(qAbs(pCfg->disk.dMaxGB - 12.34) < 1e-9, "an untouched field keeps its exact value through an unrelated change", QString::number(pCfg->disk.dMaxGB, 'g', 10));
    // ---- 评审 2：没拿焦点的下拉被滚轮扫过不改值 ----
    {
        const int nIdx0 = pSt->cmbMode()->currentIndex();
        pSt->cmbMode()->clearFocus();
        QWheelEvent ev(QPointF(5, 5), pSt->cmbMode()->mapToGlobal(QPointF(5, 5)), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(pSt->cmbMode(), &ev);
        pump(50);
        expect(pSt->cmbMode()->currentIndex() == nIdx0 && nCommits == 1, "a wheel over an unfocused combo changes nothing", QString::number(pSt->cmbMode()->currentIndex()));
    }
    // ---- 评审 2：数字框连着改两次（箭头连按那种）——停手才交、只交一次 ----
    pSt->spinNgDays()->setValue(100);
    pSt->spinNgDays()->setValue(110);
    pump(100);
    expect(nCommits == 1, "stepped spin values wait for the pause", QString::number(nCommits));
    pump(600);
    expect(nCommits == 2 && pCfg->disk.nNgDays == 110, "the pause commits the last stepped value once", QString::number(nCommits));
    // ---- 更激进的改动：确认框从页上弹，选「否」退回 ----
    bool bSawAsk = false;   // 20261027 ZJH 确认框真弹了
    QTimer::singleShot(150, [&bSawAsk] {
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            bSawAsk = pBox->text().contains(QStringLiteral("删 3 张 OK 图"));
            if (QAbstractButton* pNo = pBox->button(QMessageBox::No)) pNo->click();
        }
    });
    pSt->spinOkDays()->setValue(7);
    emit pSt->spinOkDays()->editingFinished();   // 20261027 ZJH 回车：当场交（不等停手）
    pump(100);
    expect(bSawAsk && nCommits == 2 && pSt->spinOkDays()->value() == 30 && pCfg->disk.nOkDays == 30, "declining the cleanup confirm reverts the field",
           QStringLiteral("ask=%1 commits=%2 value=%3").arg(bSawAsk).arg(nCommits).arg(pSt->spinOkDays()->value()));
    // ---- 再来一次选「是」：提交 ----
    QTimer::singleShot(150, [] {
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            if (QAbstractButton* pYes = pBox->button(QMessageBox::Yes)) pYes->click();
        }
    });
    pSt->spinOkDays()->setValue(7);
    emit pSt->spinOkDays()->editingFinished();
    pump(100);
    expect(nCommits == 3 && pCfg->disk.nOkDays == 7 && pSt->applied().disk.nOkDays == 7, "accepting the cleanup confirm commits", QString::number(nCommits));
    // ---- 数据根不合法（回车交的）：说一句、退回、不提交 ----
    pSt->editRoot()->setText(QStringLiteral("C:/"));
    emit pSt->editRoot()->returnPressed();
    pump(50);
    expect(nCommits == 3 && pSt->note().contains(QStringLiteral("数据根目录没改")) && pSt->editRoot()->text().isEmpty(), "an invalid data root is refused and reverted", pSt->note());
    // ---- 评审 1：数据根打了字没回车就走开（失焦）——不算、退回 ----
    pSt->editRoot()->setText(QStringLiteral("D:/half"));
    emit pSt->editRoot()->editingFinished();
    pump(50);
    expect(nCommits == 3 && pCfg->strDataRoot.isEmpty() && pSt->editRoot()->text().isEmpty() && pSt->note().contains(QStringLiteral("回车")), "a data root left without Enter is not taken", pSt->note());
    // 20261027 ZJH 评审 1：数据根打着字时别的控件交了（焦点没离开那一格）——那一次不带上半截的数据根
    pSt->editRoot()->setText(QStringLiteral("D:/pending"));
    pSt->chkEnabled()->click();
    pump(50);
    expect(nCommits == 4 && pCfg->strDataRoot.isEmpty(), "another control's commit does not take a data root still being typed", pCfg->strDataRoot);
    pSt->editRoot()->setText(QString());
    pSt->chkEnabled()->click();   // 20261027 ZJH 拨回去
    pump(50);
    // ---- 用户：工程师只能看；以管理员登录后能加用户（小框从页上弹）----
    pPage->showSection(SystemSettingsPage::Section::Users);
    pump(50);
    UserManagerPanel* pUm = pPage->users();
    expect(pUm->isVisible() && !pUm->btnAdd()->isEnabled() && pUm->btnElevate()->isVisible() && !pUm->table()->isVisible(), "an engineer sees only the elevate row in the users section");
    // 20261027 ZJH 从别处换人（顶栏登录那种，不经本节的提权按钮）：页开着、用户一节跟着放开 / 置灰
    PermGuard::instance().login(QStringLiteral("adm"), Role::Admin);
    pump(50);
    expect(pWin->settingsPageOpen() && pUm->btnAdd()->isEnabled() && pUm->table()->isVisible(), "a login elsewhere opens up the users section");
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    pump(50);
    expect(pWin->settingsPageOpen() && !pUm->btnAdd()->isEnabled() && !pUm->table()->isVisible(), "dropping back to engineer greys the users section again");
    PermGuard::instance().setElevateFn([](Capability) {
        PermGuard::instance().login(QStringLiteral("adm"), Role::Admin);   // 20261027 ZJH 假提权：直接登上管理员
        return true;
    });
    pUm->btnElevate()->click();
    pump(100);
    expect(pWin->settingsPageOpen() && pUm->btnAdd()->isEnabled() && !pUm->btnElevate()->isVisible() && pUm->table()->isVisible(), "after elevating to admin the users section is editable");
    bool bSawAdd = false;   // 20261027 ZJH 加用户的小框真弹了
    QTimer::singleShot(150, [&bSawAdd] {
        auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        auto* pName = pDlg->findChild<QLineEdit*>(QStringLiteral("newUserName"));
        auto* pPwd = pDlg->findChild<QLineEdit*>(QStringLiteral("newUserPassword"));
        if (!pName || !pPwd) return;
        bSawAdd = true;
        pName->setText(QStringLiteral("zhang"));
        pPwd->setText(QStringLiteral("zhang-pass-1"));
        // 20261029 ZJH 审核 A8-4：添加框要输两次口令（第二格对不上就不加）
        if (auto* pConfirm = pDlg->findChild<QLineEdit*>(QStringLiteral("newUserConfirm"))) pConfirm->setText(QStringLiteral("zhang-pass-1"));
        pDlg->accept();
    });
    pUm->btnAdd()->click();
    pump(100);
    expect(bSawAdd && pUsers->contains(QStringLiteral("zhang")) && QFile::exists(strUsersPath) && pUm->hint().contains(QStringLiteral("zhang")), "a user is added from the page", pUm->hint());
    // 20261027 ZJH 变异 U2：加用户的小框开着时降成了工程师（闲置降权那种）——关框后再核一次，不加
    QTimer::singleShot(150, [] {
        auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        auto* pName = pDlg->findChild<QLineEdit*>(QStringLiteral("newUserName"));
        auto* pPwd = pDlg->findChild<QLineEdit*>(QStringLiteral("newUserPassword"));
        if (pName) pName->setText(QStringLiteral("li"));
        if (pPwd) pPwd->setText(QStringLiteral("li-pass-1"));
        PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
        pDlg->accept();
    });
    pUm->btnAdd()->click();
    pump(100);
    expect(!pUsers->contains(QStringLiteral("li")) && pUm->hint().contains(QStringLiteral("管理员")), "losing admin while the add box is open adds nobody", pUm->hint());
    // ---- 日志与诊断 ----
    pPage->showSection(SystemSettingsPage::Section::Logs);
    pump(50);
    expect(pPage->logs()->isVisible(), "the log section shows the log panel");
    pPage->btnDiag()->click();
    pump(50);
    expect(pPage->diagResult().contains(QStringLiteral("diag.zip")), "the diag bundle path shows on the page", pPage->diagResult());
    expect(probe.maxDepth() <= 2, "system settings never go deeper than two window levels", probe.windowsAtMax().join(QStringLiteral(", ")));
    // ---- ‹ 返回：回原来的画面 ----
    pPage->btnBack()->click();
    pump(50);
    expect(!pWin->settingsPageOpen() && !pPage->isVisible(), "back closes the settings page");
    expect(!bGridShown || (pGrid && pGrid->isVisible()), "the panel area shows again after back");
    // ---- 开着时切态：收起，露出新态的画面 ----
    emit pBar->settingsClicked();
    pump(50);
    expect(pWin->settingsPageOpen(), "settings open again");
    // 20261027 ZJH 评审 1：排着一个保留天数（停手还没到）时被切了态——收页丢掉它（人还有权限，靠的是收页前作废）
    pPage->showSection(SystemSettingsPage::Section::Storage);
    pump(50);
    const int nCommitsMode = nCommits;
    pSt->spinNgDays()->setValue(120);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    expect(!pWin->settingsPageOpen() && !pPage->isVisible(), "a mode switch closes the settings page");
    pump(600);
    expect(nCommits == nCommitsMode && pCfg->disk.nNgDays == 110 && pSt->spinNgDays()->value() == 110, "a pending spin value is dropped when a mode switch closes the page",
           QString::number(pSt->spinNgDays()->value()));
    // ---- 评审 4：调机态开着页——撤销快捷键停掉、顶栏撤销说一句不撤；收页后恢复 ----
    auto* pSession = new UndoSession(pRig->sol);   // 20261027 ZJH 故意不释放（活得比窗口久）
    pWin->setUndoSession(pSession);
    const auto fnUndoKeyOn = [pWin] {
        for (QShortcut* pSc : pWin->findChildren<QShortcut*>(QString(), Qt::FindDirectChildrenOnly)) {   // 20261027 ZJH 只看主窗口自己建的（编辑器那份没接会话、照旧开着）
            if (pSc->key() == QKeySequence(QKeySequence::Undo) || pSc->key() == QKeySequence(Qt::CTRL | Qt::Key_Z)) return pSc->isEnabled();
        }
        return false;
    };
    expect(fnUndoKeyOn(), "the undo shortcut is on in setup mode");
    emit pBar->settingsClicked();
    pump(50);
    expect(pWin->settingsPageOpen() && !fnUndoKeyOn(), "the undo shortcut is off while the settings page is open");
    expect(pWin->undoRedo(true).contains(QStringLiteral("系统设置")), "undo from the top bar is refused while the settings page is open");
    pPage->btnBack()->click();
    pump(50);
    expect(!pWin->settingsPageOpen() && fnUndoKeyOn(), "the undo shortcut comes back after the settings page closes");
    // ---- 调机态里开着、去了调机子页（顶栏「工作台」段接的就是 setSetupPage）：收起 ----
    emit pBar->settingsClicked();
    pump(50);
    pWin->setSetupPage(0);
    pump(100);
    expect(!pWin->settingsPageOpen(), "going to a setup sub-page closes the settings page");
    // ---- 换成操作员：收起（生产态开着：不靠切态收，靠换人那一路）----
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    emit pBar->settingsClicked();
    pump(50);
    expect(pWin->settingsPageOpen(), "settings open for the admin");
    // 20261027 ZJH 评审 1：页上打了半截的数据根、排着一个保留天数（停手还没到）——降成操作员收页：都不交；之后再来的失焦也不交
    pPage->showSection(SystemSettingsPage::Section::Storage);
    pump(50);
    const int nCommitsBefore = nCommits;
    pSt->editRoot()->setText(QStringLiteral("D:/half"));
    pSt->spinNgDays()->setValue(120);
    PermGuard::instance().setElevateFn(nullptr);
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(100);
    expect(!pWin->settingsPageOpen() && !pPage->isVisible(), "an operator is taken off the settings page");
    pump(600);
    pSt->editRoot()->setText(QStringLiteral("D:/half2"));   // 20261027 ZJH 收页之后再有人交（操作员身份）：权限闸挡住
    emit pSt->editRoot()->returnPressed();
    emit pSt->spinNgDays()->editingFinished();
    pump(50);
    expect(nCommits == nCommitsBefore && pCfg->strDataRoot.isEmpty() && pCfg->disk.nNgDays == 110, "pending edits are dropped when the page is taken away",
           QStringLiteral("commits=%1 ng=%2").arg(nCommits - nCommitsBefore).arg(pCfg->disk.nNgDays));
    {
        // 20261027 ZJH 变异 S1：操作员身份下改出更激进的值（收页之后还有信号进来）——提交开头就退回，确认框都不弹
        bool bBoxForOperator = false;
        QTimer::singleShot(150, [&bBoxForOperator] {
            if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                bBoxForOperator = true;
                if (QAbstractButton* pNo = pBox->button(QMessageBox::No)) pNo->click();
            }
        });
        pSt->spinOkDays()->setValue(2);
        emit pSt->spinOkDays()->editingFinished();
        pump(300);
        expect(!bBoxForOperator && nCommits == nCommitsBefore && pSt->spinOkDays()->value() == pCfg->disk.nOkDays, "no cleanup confirm is asked of an operator",
               QString::number(pSt->spinOkDays()->value()));
    }
    {
        const bool bAutoRunOp = AppSettings::autoRunOnChange();   // 20261027 ZJH 评审 1：常规一节也一样——操作员身份下点到了也不写
        pPage->general()->chkAutoRun()->click();
        pump(50);
        expect(AppSettings::autoRunOnChange() == bAutoRunOp && pPage->general()->chkAutoRun()->isChecked() == bAutoRunOp, "a general toggle does not write without the settings right");
    }
    // ---- 操作员点系统设置：提权不成就不开 ----
    emit pBar->settingsClicked();
    pump(50);
    expect(!pWin->settingsPageOpen(), "an operator cannot open the settings page");
    return g_nFails == 0 ? 0 : 1;   // 20261027 ZJH 失败数交回去（只 expect 计数、末尾 return 0 会让断言全失效）
}

// 20261027 ZJH P2-h3（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：设备窗口挂成调机态主窗口的第 6 号子页——
// 顶栏入口切页不开窗、离页冲刷（原来关窗做的）、页里不另建撤销快捷键（同键两个都不响）、回生产态 / 换人离页、全程 ≤ 2 级
// 20261102 ZJH 决定 U2 删 BV：原来一起挂成第 7 号子页的对位窗口随 BV 删除，「离页」改由设备页来验
int scenarioHostedPages() {
    auto* pRig = new AsmUiRig();   // 20261027 ZJH 故意不释放（子进程 _Exit）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    RunWindow* pWin = pRig->pWin.get();
    TopBar* pBar = pWin->findChild<TopBar*>();
    expect(pBar != nullptr, "top bar exists");
    if (!pBar) return 1;
    auto* pDev = new DeviceWindow(pRig->sol, DeviceHooks{}, nullptr);   // 20261027 ZJH 故意不释放（同组合根：栈上单例）
    int nDevEnter = 0, nDevLeave = 0;   // 20261027 ZJH 进 / 离各几次
    pWin->setDevicePage(pDev, [pDev, &nDevEnter] { ++nDevEnter; pDev->enterPage(); }, [pDev, &nDevLeave] { ++nDevLeave; pDev->leavePage(); });
    expect(!pDev->isWindow() && !pDev->isVisible(), "the adopted page is a hidden child widget");
    // 20261027 ZJH 挂成页之后才接撤销（同组合根的先后）：页里不建自己的 Ctrl+Z
    pDev->setUndoRedoFn([pWin](bool bUndo, bool* pOk) { return pWin->undoRedo(bUndo, pOk); });
    expect(pDev->findChildren<QShortcut*>().isEmpty(), "the hosted page creates no undo shortcuts of its own");
    quartz::test::WindowDepthProbe probe;
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    // ---- 设备：顶栏切过去 ----
    emit pBar->deviceClicked();
    pump(100);
    expect(pWin->setupPage() == 6 && pDev->isVisible() && nDevEnter == 1 && QApplication::activeModalWidget() == nullptr, "the device entry switches to the device page",
           QStringLiteral("page=%1 enter=%2").arg(pWin->setupPage()).arg(nDevEnter));
    // ---- 回生产态：设备页离页冲刷（20261102 ZJH 原来先切到对位页验离页，对位页随 BV 删除，改在这里验）----
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    expect(pWin->setupPage() == 0 && !pDev->isVisible() && nDevLeave == 1, "production mode leaves the device page", QString::number(nDevLeave));
    // ---- 生产态点设备：不切（照旧要调机态）----
    emit pBar->deviceClicked();
    pump(50);
    expect(pWin->setupPage() == 0 && !pDev->isVisible() && nDevEnter == 1, "the device entry does nothing in production mode");
    // ---- 调机态再开设备、换成操作员：离页 ----
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    emit pBar->deviceClicked();
    pump(100);
    expect(pWin->setupPage() == 6 && nDevEnter == 2, "the device page opens again");
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    pump(100);
    expect(pWin->setupPage() == 0 && !pDev->isVisible() && nDevLeave == 2, "an operator is taken off the device page", QString::number(nDevLeave));
    PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    // ---- 评审 4：设备页开着时打开系统设置——当离开；收起系统设置——当进来（盖着期间没跟的刷新补上）----
    emit pBar->deviceClicked();
    pump(100);
    const int nLeaveBefore = nDevLeave, nEnterBefore = nDevEnter;
    pWin->openSystemSettings(0);
    pump(100);
    expect(pWin->settingsPageOpen() && nDevLeave == nLeaveBefore + 1, "opening settings over the device page leaves it", QString::number(nDevLeave - nLeaveBefore));
    pWin->settingsPage()->btnBack()->click();
    pump(100);
    expect(!pWin->settingsPageOpen() && pWin->setupPage() == 6 && pDev->isVisible() && nDevEnter == nEnterBefore + 1, "closing settings enters the device page again",
           QString::number(nDevEnter - nEnterBefore));
    // ---- 页上弹的框是第 2 级 ----
    bool bBoxSeen = false;
    QTimer::singleShot(150, [&bBoxSeen] {
        if (auto* pBox = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            bBoxSeen = true;
            pBox->accept();
        }
    });
    QMessageBox::information(pDev, QStringLiteral("t"), QStringLiteral("from the hosted page"));
    pump(50);
    expect(bBoxSeen && probe.maxDepth() == 2, "a dialog from the hosted page is level two", QString::number(probe.maxDepth()));
    // ---- 回工作台（顶栏「工作台」段接的就是 setSetupPage）：离开设备页（20261102 ZJH 原来验的是离开对位页）----
    emit pBar->deviceClicked();
    pump(100);
    expect(pWin->setupPage() == 6 && pDev->isVisible(), "the device page is open before the workbench segment");
    const int nLeaveTail = nDevLeave;   // 20261102 ZJH 回工作台之前离了几次
    pWin->setSetupPage(0);
    pump(100);
    expect(pWin->setupPage() == 0 && !pDev->isVisible() && nDevLeave == nLeaveTail + 1, "the workbench segment leaves the device page", QString::number(nDevLeave - nLeaveTail));
    expect(probe.maxDepth() <= 2, "the hosted device page never goes deeper than two window levels", probe.windowsAtMax().join(QStringLiteral(", ")));
    return g_nFails == 0 ? 0 : 1;   // 20261027 ZJH 失败数交回去
}

// 20261027 ZJH P2-h5（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：从生产态进调机只弹一个框——身份、口令太弱改口令、方案口令、接管产线
// 按需露、点一次「进入调机」从上往下核；老路的登录框 / 方案口令框一次都不该被调
int scenarioSetupGate() {
    auto* pRig = new AsmUiRig();   // 20261027 ZJH 故意不释放（子进程 _Exit）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    RunWindow* pWin = pRig->pWin.get();
    // ---- 用户表（缺省三个账户：口令 = 用户名）与闸门框的钩子 ----
    auto* pTmp = new QTemporaryDir;   // 20261027 ZJH 不释放
    auto* pUsers = new UserStore();
    pUsers->ensureDefaults();
    const QString strUsersPath = pTmp->path() + QStringLiteral("/users.json");
    auto* pLater = new QStringList;   // 20261027 ZJH 「稍后」名单
    int nChanged = 0;                 // 20261027 ZJH 改了几次口令
    SetupGateHooks gh;
    gh.pStore = pUsers;
    gh.fnWeakLater = [pLater](const QString& strUser) { return pLater->contains(strUser); };
    gh.fnMarkWeakLater = [pLater](const QString& strUser) { pLater->append(strUser); };
    gh.fnChangePassword = [pUsers, strUsersPath, &nChanged](const QString& strUser, const QString& strNew, QString* pErr) {
        if (!pUsers->setPassword(strUser, strNew, pErr) || !pUsers->save(strUsersPath, pErr)) return false;
        ++nChanged;
        return true;
    };
    int nRemind = 0;   // 20261027 ZJH 底栏提醒了几句
    gh.fnRemind = [&nRemind](const QString&) { ++nRemind; };
    pWin->setSetupGateHooks(gh);
    // 20261027 ZJH 评审：脚本里的某一步没打中时框会一直开着、子进程挂死——每次点「调机」之前挂一个 4 s 的兜底（收掉还开着的模态框）
    int nGen = 0;   // 20261027 ZJH 第几下「调机」（兜底只收它挂上时那一下的框，别误收后面那一下的）
    const auto fnRescue = [&nGen] {
        const int nMine = nGen;
        QTimer::singleShot(4000, [&nGen, nMine] {
            if (nGen != nMine) return;   // 20261027 ZJH 那一下早就收尾了
            if (auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget())) pDlg->reject();
        });
    };
    // ---- 方案受保护；老路的口令框记次数（不该被调）----
    QString strErr;
    expect(setProtection(&pRig->sol, QStringLiteral("s3cret"), &strErr), "solution protected", strErr);
    auto* pGate = new SolutionGate(pRig->sol);   // 20261027 ZJH 不释放
    int nOldAsk = 0;
    pGate->setPasswordFn([&nOldAsk](QWidget*, const QString&, const QString&) {
        ++nOldAsk;
        return std::optional<QString>();
    });
    pWin->setSolutionGate(pGate);
    // ---- 产线受 PLC 控制 ----
    auto* pFake = new LineCtlFake;          // 20261027 ZJH 不释放
    auto* pRt = new qv::LineRuntime;
    pRt->setSteps(pFake->steps());
    expect(pRt->boot(false, nullptr), "runtime boots to ready");
    pWin->setLineRuntime(pRt);
    pRt->setRemoteControlled(true);
    int nOldLogin = 0;   // 20261027 ZJH 老路的登录框（提权函数）被调了几次（不该被调）
    PermGuard::instance().setElevateFn([&nOldLogin](Capability) {
        ++nOldLogin;
        return false;
    });
    PermGuard::instance().logout();   // 20261027 ZJH 操作员
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    QPushButton* pBtnSetup = topButton(pWin, QStringLiteral("调机"));
    expect(pBtnSetup != nullptr, "setup button found");
    if (!pBtnSetup) return 1;
    quartz::test::WindowDepthProbe probe;
    QSet<QWidget*> setDialogs;   // 20261027 ZJH 这一路上露过几个不同的框
    QString strNote1, strNote2;  // 20261027 ZJH 第一下、第二下之后框里那一句
    bool bWeakSeen = false;      // 20261027 ZJH 改口令段露了
    const int nAuditUnlock0 = auditCount(QStringLiteral("方案保护：解锁"));
    const int nAuditEnter0 = auditCount(QStringLiteral("调机态（手动）"));
    // 第一下：工程师账号（弱口令）+ 方案口令 → 登上、露改口令段、停下
    QTimer::singleShot(200, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        setDialogs.insert(pDlg);
        pDlg->userBox()->setCurrentIndex(pDlg->userBox()->findData(QStringLiteral("engineer")));
        pDlg->passwordEdit()->setText(QStringLiteral("engineer"));
        pDlg->solutionEdit()->setText(QStringLiteral("s3cret"));
        pDlg->enterButton()->click();
        strNote1 = pDlg->note();
        bWeakSeen = pDlg->weakShown();
    });
    // 第二下：改一个新口令 → 改口令、解锁过了，接管没勾 → 停下
    QTimer::singleShot(500, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        setDialogs.insert(pDlg);
        pDlg->newPasswordEdit()->setText(QStringLiteral("Gate-2026"));
        pDlg->confirmEdit()->setText(QStringLiteral("Gate-2026"));
        pDlg->enterButton()->click();
        strNote2 = pDlg->note();
    });
    // 第三下：勾上接管 → 关框
    QTimer::singleShot(800, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        setDialogs.insert(pDlg);
        pDlg->takeOverBox()->setChecked(true);
        pDlg->enterButton()->click();
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(300);
    expect(bWeakSeen && strNote1.contains(QStringLiteral("口令与用户名一样")), "a weak password shows the change-password part in the same box", strNote1);
    expect(!probe.windowsAtMax().join(QLatin1Char(',')).contains(QStringLiteral("QMessageBox")), "no extra message box on the way", probe.windowsAtMax().join(QLatin1Char(',')));
    expect(nRemind == 1, "the password change is reported once in the footer", QString::number(nRemind));
    expect(strNote2.contains(QStringLiteral("接管")), "an unticked take-over keeps the box open", strNote2);
    expect(setDialogs.size() == 1, "one box for the whole gate", QString::number(setDialogs.size()));
    expect(AppMode::instance().mode() == AppMode::Mode::Setup && PermGuard::instance().user() == QStringLiteral("engineer"), "the gate logs in and enters setup",
           PermGuard::instance().user());
    expect(nChanged == 1 && pUsers->verify(QStringLiteral("engineer"), QStringLiteral("Gate-2026"), nullptr), "the new password is stored", QString::number(nChanged));
    expect(pRt->takenOver(), "the line is taken over");
    expect(auditCount(QStringLiteral("方案保护：解锁")) == nAuditUnlock0 + 1 && auditCount(QStringLiteral("调机态（手动）")) == nAuditEnter0 + 1, "unlock and setup entry are audited");
    expect(nOldAsk == 0 && nOldLogin == 0, "no old login or password box was used", QStringLiteral("ask=%1 login=%2").arg(nOldAsk).arg(nOldLogin));
    expect(probe.maxDepth() <= 2, "the setup gate never goes deeper than two window levels", probe.windowsAtMax().join(QStringLiteral(", ")));
    // ---- 回生产态（自动交还）、降成操作员；取消 → 留在生产态 ----
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    PermGuard::instance().logout();
    pump(150);
    QString strNoteWrong;   // 20261027 ZJH 口令错了那一句
    QTimer::singleShot(200, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        pDlg->userBox()->setCurrentIndex(pDlg->userBox()->findData(QStringLiteral("engineer")));
        pDlg->passwordEdit()->setText(QStringLiteral("engineer"));   // 20261027 ZJH 旧口令：已经改掉了
        pDlg->enterButton()->click();
        strNoteWrong = pDlg->note();
        pDlg->reject();
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(300);
    expect(strNoteWrong.contains(QStringLiteral("用户名或口令不对")), "a wrong password says so in the box", strNoteWrong);
    // 20261027 ZJH 评审：口令对了、方案口令也对了，最后一步取消——什么都没发生（框里只核不换人、不解锁）
    pGate->clear();
    QString strNoteSolution;   // 20261027 ZJH 方案口令错了那一句
    QTimer::singleShot(200, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        pDlg->userBox()->setCurrentIndex(pDlg->userBox()->findData(QStringLiteral("engineer")));
        pDlg->passwordEdit()->setText(QStringLiteral("Gate-2026"));
        pDlg->solutionEdit()->setText(QStringLiteral("nope"));
        pDlg->enterButton()->click();   // 20261027 ZJH 方案口令错：框里说一句、停在这一段
        strNoteSolution = pDlg->note();
        pDlg->solutionEdit()->setText(QStringLiteral("s3cret"));
        pDlg->enterButton()->click();   // 20261027 ZJH 停在接管段（没勾）
        pDlg->reject();
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(300);
    expect(AppMode::instance().mode() == AppMode::Mode::Run && PermGuard::instance().role() == Role::Operator && pGate->locked() && !pRt->takenOver(),
           "cancelling after the checks passed changes nothing", PermGuard::instance().user());
    expect(strNoteSolution.contains(QStringLiteral("方案口令不对")), "a wrong solution password says so in the box", strNoteSolution);
    expect(AppMode::instance().mode() == AppMode::Mode::Run && PermGuard::instance().role() == Role::Operator, "cancelling the gate stays in production mode as operator");
    // ---- 操作员账号：说清楚、不换人 ----
    QString strNoteOp;
    QTimer::singleShot(200, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        pDlg->userBox()->setCurrentIndex(pDlg->userBox()->findData(QStringLiteral("operator")));
        pDlg->passwordEdit()->setText(QStringLiteral("operator"));
        pDlg->enterButton()->click();
        strNoteOp = pDlg->note();
        pDlg->reject();
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(300);
    expect(strNoteOp.contains(QStringLiteral("操作员账号")) && PermGuard::instance().user() != QStringLiteral("operator"), "an operator account is refused without switching user", strNoteOp);
    // ---- 弱口令选「这次先不改」：记进「稍后」名单、底栏提醒、照样进调机 ----
    const int nRemindLater0 = nRemind;
    QTimer::singleShot(200, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        pDlg->userBox()->setCurrentIndex(pDlg->userBox()->findData(QStringLiteral("admin")));
        pDlg->passwordEdit()->setText(QStringLiteral("admin"));
        pDlg->solutionEdit()->setText(QStringLiteral("s3cret"));
        pDlg->enterButton()->click();   // 20261027 ZJH 露改口令段
        pDlg->laterBox()->setChecked(true);
        pDlg->takeOverBox()->setChecked(true);
        pDlg->enterButton()->click();
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(300);
    expect(pLater->contains(QStringLiteral("admin")) && nRemind == nRemindLater0 + 1 && AppMode::instance().mode() == AppMode::Mode::Setup && PermGuard::instance().user() == QStringLiteral("admin"),
           "choosing later records it, reminds once and still enters setup", QStringLiteral("remind=%1 user=%2").arg(nRemind - nRemindLater0).arg(PermGuard::instance().user()));
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    // ---- 变异 Z5：方案此刻是解开的（操作员这一会话解过），但要换人——换人会清锁，框里照样问方案口令（不然框关了之后还得再弹老口令框）----
    PermGuard::instance().logout();
    pump(150);
    expect(pGate->unlockWith(QStringLiteral("s3cret"), QStringLiteral("用例")) && !pGate->locked(), "the operator session has unlocked the solution");
    const int nOldAskZ5 = nOldAsk;
    bool bSolutionAsked = false;   // 20261027 ZJH 框里露了方案口令这一段
    QTimer::singleShot(200, [&] {
        auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget());
        if (!pDlg) return;
        bSolutionAsked = pDlg->solutionEdit()->isVisible();
        pDlg->userBox()->setCurrentIndex(pDlg->userBox()->findData(QStringLiteral("engineer")));
        pDlg->passwordEdit()->setText(QStringLiteral("Gate-2026"));
        pDlg->solutionEdit()->setText(QStringLiteral("s3cret"));
        if (pDlg->takeOverBox()->isVisible()) pDlg->takeOverBox()->setChecked(true);
        pDlg->enterButton()->click();
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(300);
    expect(bSolutionAsked && AppMode::instance().mode() == AppMode::Mode::Setup && nOldAsk == nOldAskZ5, "a user switch asks the solution password in the box even if it was unlocked",
           QStringLiteral("asked=%1 oldAsk=%2").arg(bSolutionAsked).arg(nOldAsk - nOldAskZ5));
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    // ---- 已是工程师、方案已解、产线不受控：一个框都不弹，直接进 ----
    pRt->setRemoteControlled(false);
    PermGuard::instance().login(QStringLiteral("eng2"), Role::Engineer);
    pump(150);
    expect(pGate->unlockWith(QStringLiteral("s3cret"), QStringLiteral("用例")), "unlock for the no-box case");
    bool bBoxShown = false;
    QTimer::singleShot(200, [&bBoxShown] {
        if (auto* pDlg = qobject_cast<SetupGateDialog*>(QApplication::activeModalWidget())) {
            bBoxShown = true;
            pDlg->reject();
        }
    });
    fnRescue();
    pBtnSetup->click();
    ++nGen;
    pump(400);
    expect(!bBoxShown && AppMode::instance().mode() == AppMode::Mode::Setup, "nothing to ask: no box, straight into setup");
    return g_nFails == 0 ? 0 : 1;   // 20261027 ZJH 失败数交回去
}

int scenarioDeviceComm() {
    auto* pSol = new qv::Solution();   // 20261020 ZJH 故意不释放（窗口引用它）
    QString strErr;
    expect(pSol->fromJson(QJsonDocument::fromJson(R"({"version": 1, "name": "comm", "stations": []})").object(), &strErr), "solution loaded", strErr);
    const QString strCommDir = QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/comm");
    const QString strCfgPath = quartz::app::commPluginsConfigPath();   // 20261020 ZJH 子进程临时根下
    // 20261020 ZJH Q15b 评审 B-I4：先放一份读坏的配置——页上要说「下一次存盘前备份成 .bad」，第一次存盘后提示消失
    QDir().mkpath(QFileInfo(strCfgPath).absolutePath());
    {
        QFile f(strCfgPath);
        if (!f.open(QIODevice::WriteOnly)) return 1;
        f.write("{ broken");
    }
    auto* pHost = new quartz::app::CommPluginHost(nullptr, nullptr);   // 20261020 ZJH 故意不释放（钩子引用它；子进程 _Exit 退出）
    pHost->loadAll(strCommDir);
    expect(!pHost->loadConfig(strCfgPath, &strErr), "a broken comm config is reported", strErr);
    auto* pLineInfo = new LineControlInfo();   // 20261020 ZJH 内置条目的来源（故意不释放）
    pLineInfo->strSummary = QStringLiteral("Modbus 10.0.0.2:502");
    pLineInfo->bLinkOk = true;
    DeviceHooks dh;
    quartz::app::installCommHooks(&dh.comm, pHost, [pLineInfo] { return *pLineInfo; }, strCommDir);   // 20261020 ZJH 被测钩子
    auto* pWin = new DeviceWindow(*pSol, dh, nullptr);
    QObject::connect(pHost, &quartz::app::CommPluginHost::instancesChanged, pWin, [pWin] { pWin->commInstancesChanged(); });
    QObject::connect(pHost, &quartz::app::CommPluginHost::instanceLogChanged, pWin, [pWin](int nId) { pWin->commLogChanged(nId); });
    pWin->open();
    pump(200);
    expect(pWin->showCommPageForTest(), "device window has the comm page");
    CommPage* pPage = pWin->commPageForTest();
    pump(100);
    expect(pPage->configNoteForTest().contains(QStringLiteral(".bad")), "broken config note shown", pPage->configNoteForTest());
    // 20261020 ZJH 内置条目（R11）
    QStringList rows = pPage->rowsForTest();
    expect(rows.size() == 2, "two built-in rows", rows.join(QStringLiteral("; ")));
    expect(rows.value(0) == QStringLiteral("启用 · 连着||产线控制块"), "line control block row", rows.value(0));
    expect(rows.value(1) == QStringLiteral("没启用||IO 控制线"), "io control line row", rows.value(1));
    expect(pPage->selectBuiltinForTest(0), "select the line control block");
    expect(pPage->builtinTextForTest().contains(QStringLiteral("line_control.json")) && pPage->builtinTextForTest().contains(QStringLiteral("Modbus")),
           "built-in panel shows the summary and the config file", pPage->builtinTextForTest());
    expect(!pPage->buttonEnabledForTest(QStringLiteral("start")) && !pPage->buttonEnabledForTest(QStringLiteral("remove")), "built-in: no instance buttons");
    // 20261020 ZJH 添加菜单：加载了的能点，没加载的灰着
    const QString strMenu = pPage->addMenuForTest().join(QLatin1Char('\n'));
    expect(strMenu.contains(QStringLiteral("fakeui  (0.9.1)|1")), "add menu lists fakeui", strMenu);
    expect(strMenu.contains(QStringLiteral("quartz_comm_fake_major2.dll|0")), "add menu greys an unloaded plugin", strMenu);
    // 20261020 ZJH 添加（R5）：选中、参数按类别分组（照声明次序，没类别的归「常规」）、缺省监视、不认证时用户名 / 密码压灰
    const int nId = pPage->addInstanceForTest(QStringLiteral("fakeui"));
    expect(nId == 1, "added a fakeui instance", QString::number(nId));
    pump(50);
    expect(QFile::exists(strCfgPath + QStringLiteral(".bad")), "the broken config was backed up on the first save");
    expect(pPage->configNoteForTest().isEmpty(), "config note gone after the first save", pPage->configNoteForTest());
    expect(pPage->groupTitlesForTest() == QStringList{QStringLiteral("Connection"), QStringLiteral("Authentication"), QStringLiteral("QoS"), QStringLiteral("常规")},
           "groups in declared order", pPage->groupTitlesForTest().join(QLatin1Char(',')));
    expect(pPage->paramRowsForTest().contains(QStringLiteral("Connection|Hostname|host")), "rows carry title and key", pPage->paramRowsForTest().join(QLatin1Char(';')));
    // 20261020 ZJH 编辑器按类型（评审 B-M12）：实数框小数位跟步长、后缀前补空格；密码框不回显；整数框用声明的范围；枚举显示标题
    expect(pPage->editorTraitsForTest(QStringLiteral("rate")) == QStringLiteral("real| Hz|1|0.5"), "rate editor: one decimal, spaced suffix", pPage->editorTraitsForTest(QStringLiteral("rate")));
    expect(pPage->editorTraitsForTest(QStringLiteral("password")) == QStringLiteral("password"), "password editor hides its text", pPage->editorTraitsForTest(QStringLiteral("password")));
    expect(pPage->editorTraitsForTest(QStringLiteral("port")) == QStringLiteral("int||1..65535"), "port editor uses the declared range", pPage->editorTraitsForTest(QStringLiteral("port")));
    expect(pPage->editorTraitsForTest(QStringLiteral("qos")) == QStringLiteral("enum|at most once,at least once,exactly once"), "qos editor shows titles",
           pPage->editorTraitsForTest(QStringLiteral("qos")));
    // 20261020 ZJH Q15f 评审 B-I3：声明了 widget directory 的文字参数带「选目录」按钮，没声明的不带
    expect(pPage->editorTraitsForTest(QStringLiteral("logDir")) == QStringLiteral("text|directory|1"), "logDir editor has a folder button",
           pPage->editorTraitsForTest(QStringLiteral("logDir")));
    expect(pPage->editorTraitsForTest(QStringLiteral("host")) == QStringLiteral("text"), "host editor has no button", pPage->editorTraitsForTest(QStringLiteral("host")));
    expect(QApplication::focusWidget() && QApplication::focusWidget()->objectName() == QStringLiteral("commName"), "the name box has focus after adding (R5)");
    expect(pPage->accessChoicesForTest() == QStringList{QStringLiteral("监视"), QStringLiteral("控制"), QStringLiteral("监视和控制")}, "access choices",
           pPage->accessChoicesForTest().join(QLatin1Char(',')));
    expect(pPage->accessWarningForTest().isEmpty(), "monitor shows no warning");
    expect(!pPage->fieldEnabledForTest(QStringLiteral("user")) && !pPage->fieldEnabledForTest(QStringLiteral("password")), "user and password greyed while auth is off");
    expect(pPage->rowsForTest().value(2) == QStringLiteral("停着|1|fakeui 1"), "instance row", pPage->rowsForTest().value(2));
    expect(pPage->buttonEnabledForTest(QStringLiteral("start")) && !pPage->buttonEnabledForTest(QStringLiteral("stop")), "stopped: start on, stop off");
    expect(pPage->buttonEnabledForTest(QStringLiteral("rescan")), "engineer can rescan");
    // 20261020 ZJH 停着改一项：停手 0.3 s 存盘、审计（取舍 B-a；评审 A-M6）
    bool bFound = false;
    expect(pPage->setParamForTest(QStringLiteral("port"), 2000), "set the port");
    expect(pPage->pendingForTest(), "a stopped instance waits a moment");
    pump(100);   // 20261020 ZJH 变异 U01：停手 0.3 s——0.1 s 时还在等
    expect(pPage->pendingForTest(), "still waiting after 0.1 s");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "a stopped instance applies after a short pause");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == 2000 && bFound, "port saved");
    expect(auditCount(QStringLiteral("通讯实例改参数")) == 1, "param change audited", QString::number(auditCount(QStringLiteral("通讯实例改参数"))));
    // 20261020 ZJH 数值框连点：一次存盘、一条审计
    expect(pPage->setParamForTest(QStringLiteral("port"), 2001), "a quick port edit");
    pump(100);   // 20261020 ZJH 变异 U01：两次点击隔 0.1 s，防抖重新计时
    expect(pPage->setParamForTest(QStringLiteral("port"), 2002), "another quick port edit");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "quick edits applied");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == 2002, "last value saved");
    expect(auditCount(QStringLiteral("通讯实例改参数")) == 2, "quick edits audited once", QString::number(auditCount(QStringLiteral("通讯实例改参数"))));
    // 20261020 ZJH 警告（端口 < 1024）：那一项琥珀、消息条警告，照样生效
    expect(pPage->setParamForTest(QStringLiteral("port"), 80), "set a privileged port");
    expect(pPage->fieldLevelForTest(QStringLiteral("port")) == QStringLiteral("warning"), "port coloured as warning", pPage->fieldLevelForTest(QStringLiteral("port")));
    expect(pPage->bannerLevelForTest() == QStringLiteral("warning") && pPage->bannerTextForTest().contains(QStringLiteral("privileged port")), "warning banner", pPage->bannerTextForTest());
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "warning edit applied");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == 80, "a warning still applies");
    // 20261020 ZJH 错误（认证但没用户名）：那一项红、消息条错误、不生效（取舍 B-c）；之前通过校验还在等的改动当场生效（评审 A-I2）
    expect(pPage->setParamForTest(QStringLiteral("port"), 81), "set port 81");
    expect(pPage->pendingForTest(), "port 81 waits");
    expect(pPage->setParamForTest(QStringLiteral("auth"), true), "turn auth on");
    expect(pPage->fieldLevelForTest(QStringLiteral("user")) == QStringLiteral("error"), "user coloured as error", pPage->fieldLevelForTest(QStringLiteral("user")));
    expect(pPage->bannerLevelForTest() == QStringLiteral("error") && pPage->bannerTextForTest().contains(QStringLiteral("username required")), "error banner", pPage->bannerTextForTest());
    expect(pPage->statusTextForTest().contains(QStringLiteral("之前的改动已生效")), "footer says the earlier edit applied", pPage->statusTextForTest());
    expect(!pPage->pendingForTest(), "nothing left waiting");
    {
        const quartz::app::CommInstanceConfig c = savedComm(nId, &bFound);
        expect(c.objParams.value(QStringLiteral("port")).toInt() == 81 && !c.objParams.value(QStringLiteral("auth")).toBool(), "the earlier edit saved, the error not");
    }
    expect(pPage->fieldEnabledForTest(QStringLiteral("user")), "user enabled once auth is on");
    expect(!pPage->buttonEnabledForTest(QStringLiteral("start")), "start disabled while an edit has an error");
    expect(pPage->runningHintForTest().contains(QStringLiteral("改好之后才能启动")), "hint says fix it first", pPage->runningHintForTest());
    // 20261020 ZJH 改好：填用户名 → 两项一起生效
    expect(pPage->setParamForTest(QStringLiteral("user"), QStringLiteral("op")), "fill the user");
    expect(pPage->bannerLevelForTest() != QStringLiteral("error"), "error gone", pPage->bannerTextForTest());
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "fixed config applied");
    {
        const quartz::app::CommInstanceConfig c = savedComm(nId, &bFound);
        expect(c.objParams.value(QStringLiteral("auth")).toBool() && c.objParams.value(QStringLiteral("user")).toString() == QStringLiteral("op"), "fixed config applied together");
    }
    expect(pPage->buttonEnabledForTest(QStringLiteral("start")), "start enabled again");
    // 20261020 ZJH 访问等级选含控制的：常驻提示（取舍 B-f）
    expect(pPage->setAccessForTest(quartz::ui::kCommUiMonitor | quartz::ui::kCommUiControl), "choose monitor and control");
    expect(pPage->accessWarningForTest().contains(QStringLiteral("开机也不自动运行")), "control warning shown", pPage->accessWarningForTest());
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "access applied");
    expect(savedComm(nId, &bFound).nAccess == (quartz::ui::kCommUiMonitor | quartz::ui::kCommUiControl), "access saved");
    expect(pPage->setNameForTest(QStringLiteral("产线 MQTT")), "rename");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "rename applied");
    expect(savedComm(nId, &bFound).strName == QStringLiteral("产线 MQTT"), "name saved");
    // 20261020 ZJH 第二个实例：重名被拒（消息条第一行、页脚）；起不来照样记开机启动，「停止」能按、清掉开机启动（评审 A-I4 / B-I1）
    const int nId2 = pPage->addInstanceForTest(QStringLiteral("fake"));
    expect(nId2 > nId, "added a second instance", QString::number(nId2));
    expect(pPage->setNameForTest(QStringLiteral("产线 mqtt")), "rename to a taken name");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "duplicate rename tried");
    expect(pPage->bannerTextForTest().section(QLatin1Char('\n'), 0, 0).contains(QStringLiteral("已有")) && pPage->bannerLevelForTest() == QStringLiteral("error"),
           "duplicate refusal on the banner's first line", pPage->bannerTextForTest());
    expect(pPage->statusTextForTest().startsWith(QStringLiteral("没生效")), "footer says not applied", pPage->statusTextForTest());
    expect(savedComm(nId2, &bFound).strName == QStringLiteral("fake %1").arg(nId2), "refused name not saved", savedComm(nId2, &bFound).strName);
    // 20261020 ZJH 变异 U11（评审 A-M3）：拒因不带到别的实例上
    expect(pPage->selectInstanceForTest(nId), "look at the first instance");
    expect(!pPage->bannerTextForTest().contains(QStringLiteral("已有")), "the refusal stays with its instance", pPage->bannerTextForTest());
    expect(pPage->selectInstanceForTest(nId2), "back to the second instance");
    // 20261020 ZJH 变异 U19（评审 A-M4）：名字清空——宿主补「插件 编号」，生效后名字框跟上宿主（编辑中的那一份不留空名）
    expect(pPage->setNameForTest(QString()), "clear the name");
    pPage->flushPending();   // 20261020 ZJH 当场交、不转事件循环：宿主的推送（会重建右栏）还没来
    expect(pPage->nameTextForTest() == QStringLiteral("fake %1").arg(nId2), "the name box follows the host's default name at once", pPage->nameTextForTest());
    expect(pPage->setNameForTest(QStringLiteral("备用")), "rename to a free name");
    expect(pPage->setParamForTest(QStringLiteral("failStart"), true), "make it fail to start");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "second instance edits applied");
    expect(savedComm(nId2, &bFound).strName == QStringLiteral("备用"), "free name saved");
    // 20261020 ZJH 拒绝的原因不留着（fake 的校验另有一条 info「looks fine」，消息条照常显示它）
    expect(!pPage->bannerTextForTest().contains(QStringLiteral("已有")) && pPage->bannerLevelForTest() != QStringLiteral("error"), "refusal cleared after a good apply",
           pPage->bannerTextForTest());
    expect(pPage->startForTest(), "press start on the failing instance");
    pump(50);
    expect(pPage->statusTextForTest().startsWith(QStringLiteral("起不来")), "footer says it cannot start", pPage->statusTextForTest());
    expect(pPage->stateTextForTest().startsWith(QStringLiteral("出错")), "state shows the error", pPage->stateTextForTest());
    expect(savedComm(nId2, &bFound).bEnabled, "a failed start still records boot");
    expect(pPage->buttonEnabledForTest(QStringLiteral("stop")), "stop enabled on a failed instance that boots");
    expect(pPage->stopForTest(), "press stop on the failed instance");
    expect(!pPage->buttonEnabledForTest(QStringLiteral("stop")), "stop greys at once, before the host push");   // 20261020 ZJH 变异 U28
    pump(50);
    expect(!savedComm(nId2, &bFound).bEnabled, "stop clears boot on a failed instance");
    expect(!pPage->buttonEnabledForTest(QStringLiteral("stop")), "stop disabled once boot is cleared");
    expect(pPage->removeForTest(), "remove the second instance");
    pump(100);
    expect(pPage->rowsForTest().size() == 3, "second instance gone", pPage->rowsForTest().join(QStringLiteral("; ")));
    // 20261020 ZJH 启动：运行中（直接带上在排 / 丢弃：评审 B-I3）、开机也起；运行中改的提示
    expect(pPage->selectInstanceForTest(nId), "select the first instance again");
    expect(pPage->startForTest(), "press start");
    pump(100);
    expect(pPage->stateTextForTest().startsWith(QStringLiteral("运行中")) && pPage->stateTextForTest().contains(QStringLiteral("事件在排")), "running with counts",
           pPage->stateTextForTest());
    expect(pPage->rowsForTest().value(2).startsWith(QStringLiteral("运行中|1|产线 MQTT")), "row shows running", pPage->rowsForTest().value(2));
    expect(savedComm(nId, &bFound).bEnabled, "start records boot");
    expect(pPage->runningHintForTest().contains(QStringLiteral("停手 1.5 秒")), "running hint", pPage->runningHintForTest());
    expect(auditCount(QStringLiteral("通讯实例启动")) == 2, "start audited", QString::number(auditCount(QStringLiteral("通讯实例启动"))));
    expect(pumpUntil([pPage] { return commLogCount(pPage, QStringLiteral("已启动")) >= 1; }, 3000), "log shows the start",
           pPage->logLinesForTest().join(QLatin1Char('\n')));
    const int nStarts = commLogCount(pPage, QStringLiteral("已启动"));   // 20261020 ZJH 此刻起过几次
    // 20261020 ZJH 运行中连着改两项：停手 1.5 s 再生效，只重起一次（取舍 B-b）
    expect(pPage->setParamForTest(QStringLiteral("rate"), 2.5), "change the rate while running");
    expect(pPage->pendingForTest(), "running: waits before applying");
    pump(600);   // 20261020 ZJH 变异 U12：运行中停手 1.5 s，不是停着的 0.3 s
    expect(pPage->pendingForTest(), "running: still waiting after 0.6 s");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("rate")).toDouble() == 0.5, "not applied yet");
    expect(pPage->setParamForTest(QStringLiteral("host"), QStringLiteral("broker2")), "change the host too");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 4000), "applied after the pause");
    {
        const quartz::app::CommInstanceConfig c = savedComm(nId, &bFound);
        expect(c.objParams.value(QStringLiteral("rate")).toDouble() == 2.5 && c.objParams.value(QStringLiteral("host")).toString() == QStringLiteral("broker2"),
               "both edits saved after the pause");
    }
    expect(pPage->statusTextForTest().contains(QStringLiteral("重起")), "footer says restarted", pPage->statusTextForTest());
    expect(pPage->stateTextForTest().startsWith(QStringLiteral("运行中")), "still running after the restart", pPage->stateTextForTest());
    expect(pumpUntil([pPage, nStarts] { return commLogCount(pPage, QStringLiteral("已启动")) == nStarts + 1; }, 3000), "the log shows a restart");
    pump(300);
    expect(commLogCount(pPage, QStringLiteral("已启动")) == nStarts + 1, "two edits restarted once", QString::number(commLogCount(pPage, QStringLiteral("已启动")) - nStarts));
    // 20261020 ZJH 运行中改出错：不生效、不重起；改回原样：也不重起
    expect(pPage->setParamForTest(QStringLiteral("user"), QString()), "clear the user while running");
    expect(pPage->bannerLevelForTest() == QStringLiteral("error") && !pPage->pendingForTest(), "running error: banner, nothing waits");
    pump(300);
    expect(commLogCount(pPage, QStringLiteral("已启动")) == nStarts + 1 && pPage->stateTextForTest().startsWith(QStringLiteral("运行中")), "running error: no restart");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("user")).toString() == QStringLiteral("op"), "running error not saved");
    expect(pPage->setParamForTest(QStringLiteral("user"), QStringLiteral("op")), "put the user back");
    expect(!pPage->pendingForTest() && pPage->statusTextForTest().contains(QStringLiteral("改回了原样")), "reverting needs no apply", pPage->statusTextForTest());
    pump(300);
    expect(commLogCount(pPage, QStringLiteral("已启动")) == nStarts + 1, "reverting does not restart");
    // 20261020 ZJH 宿主自己停（不是页上的按钮）：状态与日志跟着推送刷（评审 B-I7）
    pHost->stopInstance(nId);
    expect(pumpUntil([pPage] { return pPage->stateTextForTest() == QStringLiteral("停着"); }, 3000), "state follows a host-side stop", pPage->stateTextForTest());
    expect(pumpUntil([pPage] { return commLogCount(pPage, QStringLiteral("已停止")) >= 1; }, 3000), "log follows a host-side stop",
           pPage->logLinesForTest().join(QLatin1Char('\n')));
    expect(pPage->startForTest(), "start again");
    pump(100);
    // 20261020 ZJH 等着生效时宿主推送：不冲掉正在等的改动（评审 A-M1）
    expect(pPage->setParamForTest(QStringLiteral("rate"), 3.0), "change the rate again");
    pWin->commInstancesChanged();   // 20261020 ZJH 同宿主推送那一条路
    pump(50);
    expect(pPage->pendingForTest() && pPage->fieldValueForTest(QStringLiteral("rate")).toDouble() == 3.0, "a host push keeps the waiting edit",
           pPage->fieldValueForTest(QStringLiteral("rate")).toString());
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 4000), "waiting edit applied");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("rate")).toDouble() == 3.0, "waiting edit saved");
    // 20261020 ZJH 打了字没交：切页、关窗都当场交（不靠防抖）
    auto* pTabs = qobject_cast<QTabWidget*>(pPage->parentWidget() ? pPage->parentWidget()->parentWidget() : nullptr);   // 20261020 ZJH 页 → 叠放部件 → 选项卡
    expect(pTabs != nullptr, "comm page sits in the device tabs");
    expect(pPage->typeParamForTest(QStringLiteral("host"), QStringLiteral("broker3")), "type a host without committing");
    if (pTabs) pTabs->setCurrentIndex(0);
    pump(50);
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("host")).toString() == QStringLiteral("broker3"), "switching tabs commits the typed host",
           savedComm(nId, &bFound).objParams.value(QStringLiteral("host")).toString());
    expect(pWin->showCommPageForTest(), "back to the comm page");
    pump(100);
    expect(pPage->typeParamForTest(QStringLiteral("host"), QStringLiteral("broker4")), "type another host");
    pWin->close();
    pump(50);
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("host")).toString() == QStringLiteral("broker4"), "closing commits the typed host",
           savedComm(nId, &bFound).objParams.value(QStringLiteral("host")).toString());
    pWin->open();
    pump(200);
    {
        const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");   // 20261020 ZJH 设了就存截图（用例本身不依赖）
        if (!strShotDir.isEmpty()) {
            QDir().mkpath(strShotDir);
            pWin->resize(1400, 900);
            pump(1200);   // 20261020 ZJH 等一拍计数刷新
            pWin->grab().save(strShotDir + QStringLiteral("/q15b-device-comm.png"));   // 20261020 ZJH 通讯页：内置条目、运行中的实例、分组参数、底部固定区、日志
        }
    }
    // 20261020 ZJH 交值那一刻再查权限（评审 B-M12）：页开着时换成操作员，改一项 → 不存、页脚说没权限、编辑器换回宿主的值
    PermGuard::instance().login(QStringLiteral("op"), Role::Operator);
    expect(pPage->setParamForTest(QStringLiteral("rate"), 4.0), "an editor still open after the role changed");
    expect(pPage->statusTextForTest().contains(QStringLiteral("没改")), "a demoted edit is refused", pPage->statusTextForTest());
    expect(!pPage->pendingForTest(), "a demoted edit does not wait");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("rate")).toDouble() == 3.0, "a demoted edit is not saved");
    expect(pumpUntil([pPage] { return pPage->fieldValueForTest(QStringLiteral("rate")).toDouble() == 3.0 && !pPage->fieldEnabledForTest(QStringLiteral("rate")); }, 2000),
           "the editor goes back to the saved value, read-only", pPage->fieldValueForTest(QStringLiteral("rate")).toString());
    // 20261020 ZJH 操作员：整页只读（取舍 B-e）；页脚说原因
    pWin->open();
    pump(100);
    expect(pPage->selectInstanceForTest(nId), "operator selects the instance");
    expect(!pPage->fieldEnabledForTest(QStringLiteral("host")), "operator cannot edit params");
    expect(!pPage->buttonEnabledForTest(QStringLiteral("stop")) && !pPage->buttonEnabledForTest(QStringLiteral("remove")), "operator cannot stop or remove");
    expect(!pPage->buttonEnabledForTest(QStringLiteral("add")) && !pPage->buttonEnabledForTest(QStringLiteral("rescan")), "operator cannot add or rescan");
    expect(pPage->runningHintForTest().contains(QStringLiteral("通讯设置")), "read-only reason", pPage->runningHintForTest());
    expect(pPage->statusTextForTest().contains(QStringLiteral("只读")), "footer says read-only", pPage->statusTextForTest());
    expect(!pPage->setParamForTest(QStringLiteral("host"), QStringLiteral("x")), "operator edit refused");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    pWin->open();
    pump(100);
    // 20261020 ZJH 变异 U23（评审 A-M11）：有等着生效的改动时点内置条目——交改动时宿主那边多了一个实例（推送还排着），列表重建；选中的仍是刚点的内置条目
    {
        expect(pPage->selectInstanceForTest(nId) && pPage->setParamForTest(QStringLiteral("rate"), 4.0) && pPage->pendingForTest(), "an edit waits on the first instance");
        quartz::app::CommInstanceConfig cExtra;   // 20261020 ZJH 宿主直接加的（页面还没收到推送）
        cExtra.strPlugin = QStringLiteral("fake");
        cExtra.strName = QStringLiteral("旁路");
        cExtra.nAccess = quartz::ui::kCommUiMonitor;
        const int nExtra = pHost->addInstance(cExtra, &strErr);
        expect(nExtra > 0, "host adds an instance behind the page", strErr);
        expect(pPage->selectBuiltinForTest(0), "click the line control block");
        expect(pPage->builtinTextForTest().contains(QStringLiteral("Modbus")) && pPage->stateTextForTest().isEmpty(), "the clicked built-in stays selected",
               pPage->stateTextForTest());
        expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("rate")).toDouble() == 4.0, "the waiting edit was committed by the click");
        // 20261020 ZJH 左栏的选中也在内置条目上：再点那个实例，右栏换得过去（选中停在旧行上的话这一下没反应）——推送重建列表之前看
        expect(pPage->selectInstanceForTest(nId) && !pPage->stateTextForTest().isEmpty(), "clicking the instance again shows it", pPage->builtinTextForTest());
        expect(pHost->removeInstance(nExtra, &strErr), "host removes it again", strErr);
        pump(100);
    }
    // 20261020 ZJH 别处删了选中的实例：右栏不留着它（评审 A-M1 / B-I5）
    const int nId3 = pPage->addInstanceForTest(QStringLiteral("fake"));
    expect(nId3 > nId, "added a third instance", QString::number(nId3));
    expect(pHost->removeInstance(nId3, &strErr), "host removes it behind the page", strErr);
    expect(pumpUntil([pPage] { return pPage->stateTextForTest().isEmpty() && !pPage->buttonEnabledForTest(QStringLiteral("remove")); }, 3000),
           "right column leaves a removed instance", pPage->stateTextForTest());
    expect(pPage->rowsForTest().size() == 3, "list follows the removal", pPage->rowsForTest().join(QStringLiteral("; ")));
    // 20261020 ZJH 停止：开机不起；删除：列表只剩内置条目、配置清空、审计
    expect(pPage->selectInstanceForTest(nId), "engineer selects the instance");
    // 20261020 ZJH 变异 U05（评审 A-M7）：运行中改了还在等 1.5 s 时按停止——先停、再交，交的时候不重起
    const int nStartsBeforeStop = commLogCount(pPage, QStringLiteral("已启动"));
    expect(pPage->setParamForTest(QStringLiteral("rate"), 3.5) && pPage->pendingForTest(), "an edit waits while running");
    expect(pPage->stopForTest(), "press stop");
    pump(50);
    expect(!pPage->pendingForTest(), "stop commits the waiting edit");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("rate")).toDouble() == 3.5, "the waiting edit is saved on stop");
    pump(300);
    expect(commLogCount(pPage, QStringLiteral("已启动")) == nStartsBeforeStop, "stopping with a waiting edit does not restart",
           QString::number(commLogCount(pPage, QStringLiteral("已启动")) - nStartsBeforeStop));
    expect(pPage->stateTextForTest() == QStringLiteral("停着"), "stopped", pPage->stateTextForTest());
    expect(!savedComm(nId, &bFound).bEnabled, "stop records no boot");
    expect(pPage->removeForTest(), "press remove");
    pump(100);
    expect(pPage->rowsForTest().size() == 2, "only built-ins left", pPage->rowsForTest().join(QStringLiteral("; ")));
    {
        quartz::app::CommPluginsConfig cfg;
        expect(savedCommCfg(&cfg) && cfg.vecInstances.isEmpty(), "config has no instance");
    }
    expect(auditCount(QStringLiteral("通讯实例删除")) == 2, "remove audited", QString::number(auditCount(QStringLiteral("通讯实例删除"))));
    pHost->stopAll();
    return g_nFails == 0 ? 0 : 1;
}

// 20261025 ZJH P2-b3b 场景 commundo（设计「b3 细则」）：通讯页改的进撤销栈——加 / 改 / 删各自撤回重做（真宿主 + 假插件 fakeui，盘上的配置一起核），
// 撤之前先交防抖中的改动、删掉的在跑实例撤回来再起、生产态改的不登记
int scenarioCommUndo() {
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("comm")));   // 20261025 ZJH 故意不释放（窗口引用它）
    const QString strCommDir = QCoreApplication::applicationDirPath() + QStringLiteral("/testroot/plugins/comm");
    const QString strCfgPath = quartz::app::commPluginsConfigPath();   // 20261025 ZJH 子进程临时根下
    QDir().mkpath(QFileInfo(strCfgPath).absolutePath());
    auto* pHost = new quartz::app::CommPluginHost(nullptr, nullptr);   // 20261025 ZJH 故意不释放（钩子引用它）
    pHost->loadAll(strCommDir);
    QString strErr;
    pHost->loadConfig(strCfgPath, &strErr);   // 20261025 ZJH 没文件 = 没有实例
    auto* pLineInfo = new LineControlInfo();  // 20261025 ZJH 内置条目的来源（故意不释放）
    DeviceHooks dh;
    quartz::app::installCommHooks(&dh.comm, pHost, [pLineInfo] { return *pLineInfo; }, strCommDir);
    auto* pWin = new DeviceWindow(*pSol, dh, nullptr);   // 20261025 ZJH 故意不释放
    QObject::connect(pHost, &quartz::app::CommPluginHost::instancesChanged, pWin, [pWin] { pWin->commInstancesChanged(); });
    auto* pSession = new UndoSession(*pSol);             // 20261025 ZJH 故意不释放
    pWin->setUndoSession(pSession);
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pWin->open();
    pump(200);
    expect(pWin->showCommPageForTest(), "device window has the comm page");
    CommPage* pPage = pWin->commPageForTest();
    pump(100);
    bool bFound = false;
    QString strWhy;
    // 20261025 ZJH ① 加实例 → 撤销：没了（盘上也没了）；重做：原编号回来
    const int nId = pPage->addInstanceForTest(QStringLiteral("fakeui"));
    expect(nId == 1 && pSession->stack()->index() == 1, "adding an instance is a step", QString::number(pSession->stack()->index()));
    expect(pSession->undo(&strWhy), "undo the add", strWhy);
    pump(150);
    savedComm(nId, &bFound);
    expect(!bFound && pPage->rowsForTest().size() == 2, "the instance is gone, on disk too", pPage->rowsForTest().join(QStringLiteral("; ")));
    expect(pSession->redo(&strWhy), "redo the add", strWhy);
    pump(150);
    savedComm(nId, &bFound);
    expect(bFound && pPage->rowsForTest().value(2).contains(QStringLiteral("|1|")), "back with the same number", pPage->rowsForTest().join(QStringLiteral("; ")));
    // 20261025 ZJH ② 改名 → 撤销：盘上与名字框都回到原名；重做又是新名
    expect(pPage->selectInstanceForTest(nId), "select it");
    pump(100);
    const QString strName0 = savedComm(nId, &bFound).strName;
    expect(pPage->setNameForTest(QStringLiteral("产线 MQTT")), "rename");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "rename applied");
    expect(savedComm(nId, &bFound).strName == QStringLiteral("产线 MQTT") && pSession->stack()->index() == 2, "rename saved and recorded",
           QString::number(pSession->stack()->index()));
    expect(pSession->undo(&strWhy), "undo the rename", strWhy);
    pump(200);
    expect(savedComm(nId, &bFound).strName == strName0 && pPage->nameTextForTest() == strName0, "the old name is back, the name box follows", pPage->nameTextForTest());
    expect(pSession->redo(&strWhy), "redo the rename", strWhy);
    pump(200);
    expect(savedComm(nId, &bFound).strName == QStringLiteral("产线 MQTT"), "the new name again");
    // 20261025 ZJH ③ 改端口不等落盘就撤：先交、登记，撤的正是它（改名那步还在）
    const int nPort0 = savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt();
    expect(pPage->setParamForTest(QStringLiteral("port"), 2500) && pPage->pendingForTest(), "a port edit is pending");
    expect(pSession->undo(&strWhy), "undo with the port edit pending", strWhy);
    pump(200);
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == nPort0 && savedComm(nId, &bFound).strName == QStringLiteral("产线 MQTT"),
           "the pending port edit was applied, recorded and undone; the rename stays");
    // 20261025 ZJH ④ 起来再删 → 撤销：原编号、原配置、开机启动回来，并且又在跑；重做：又删了
    expect(pPage->selectInstanceForTest(nId), "select it again");
    expect(pPage->startForTest(), "start");
    pump(200);
    expect(pPage->removeForTest(), "remove the running instance");
    pump(200);
    savedComm(nId, &bFound);
    expect(!bFound, "removed");
    expect(pSession->undo(&strWhy), "undo the remove", strWhy);
    pump(300);
    const quartz::app::CommInstanceConfig cBack = savedComm(nId, &bFound);
    expect(bFound && cBack.strName == QStringLiteral("产线 MQTT") && cBack.bEnabled, "back with its config and boot flag", cBack.strName);
    expect(pPage->rowsForTest().value(2).startsWith(QStringLiteral("运行中|1|产线 MQTT")), "and running again", pPage->rowsForTest().join(QStringLiteral("; ")));
    expect(pSession->redo(&strWhy), "redo the remove", strWhy);
    pump(200);
    savedComm(nId, &bFound);
    expect(!bFound, "removed again");
    // 20261025 ZJH ⑤ 生产态改的：照样生效、不登记（挂在重做位的那步不被截掉）
    expect(pSession->undo(&strWhy), "bring it back once more", strWhy);
    pump(300);
    expect(pPage->selectInstanceForTest(nId) && pPage->stopForTest(), "select and stop it");
    pump(200);
    // 20261025 ZJH ⑤a 调机态改了端口、没等落盘就切生产态（组合根先切模式再关窗）：那一笔照样登记；回调机态撤得回来
    const int nPortTog = savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt();
    const int nIdxTog = pSession->stack()->index();
    expect(pPage->setParamForTest(QStringLiteral("port"), 2550) && pPage->pendingForTest(), "a port edit pending before switching to run");
    AppMode::instance().setMode(AppMode::Mode::Run);
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "the pending edit applies in run mode");
    expect(pSession->stack()->index() == nIdxTog + 1 && !pSession->stack()->canRedo(), "an edit made in setup is recorded although it applies in run mode",
           QString::number(pSession->stack()->index() - nIdxTog));
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    expect(pSession->undo(&strWhy), "undo it in setup", strWhy);
    pump(200);
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == nPortTog, "the port is back");
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(100);
    const int nIdxRun = pSession->stack()->index();
    const bool bRedoRun = pSession->stack()->canRedo();
    expect(pPage->setParamForTest(QStringLiteral("port"), 2600), "a port edit in run mode");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "run-mode edit applied");
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == 2600, "run mode: the edit is saved");
    expect(bRedoRun && pSession->stack()->index() == nIdxRun && pSession->stack()->canRedo(), "run mode: not recorded", QString::number(pSession->stack()->index() - nIdxRun));
    // 20261025 ZJH ⑥ 宿主拒了的改（重名）不登记；先来一笔栈外写方案（PLC 写参数这类）——加实例这一步推之前先清栈，不把它认下来（评审 3）
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(100);
    pSol->cameras.insert(QStringLiteral("外部"), QJsonObject{{QStringLiteral("brand"), QStringLiteral("Sim")}});
    const int nId2 = pPage->addInstanceForTest(QStringLiteral("fakeui"));
    pump(150);
    expect(pSession->stack()->count() == 1 && pSession->undoText().contains(QStringLiteral("添加")), "an outside write is not swallowed by a comm step: the stack was cleared first",
           QString::number(pSession->stack()->count()));
    const QString strName2 = savedComm(nId2, &bFound).strName;
    expect(nId2 > nId && bFound, "a second instance", QString::number(nId2));
    expect(pPage->selectInstanceForTest(nId), "select the first one");
    pump(100);
    const int nIdxRefused = pSession->stack()->index();
    expect(pPage->setNameForTest(strName2), "rename to the taken name");
    pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000);
    expect(savedComm(nId, &bFound).strName != strName2 && pSession->stack()->index() == nIdxRefused, "a refused rename is not recorded",
           QString::number(pSession->stack()->index() - nIdxRefused));
    // 20261025 ZJH ⑦ 评审 4 / 变异 D5：有错的改动（开了认证没填用户名）没交、就撤上一步——右栏按宿主重建、有错的那项作废（不然之后改好那一项会把撤掉的端口一起交回去）
    expect(pPage->selectInstanceForTest(nId), "select the first one for the error case");
    pump(150);
    const int nPortErr0 = savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt();
    expect(pPage->setParamForTest(QStringLiteral("port"), 2700), "a port edit");
    expect(pumpUntil([pPage] { return !pPage->pendingForTest(); }, 2000), "port edit applied");
    expect(pPage->setParamForTest(QStringLiteral("auth"), true) && pPage->bannerLevelForTest() == QStringLiteral("error"), "auth on without a user: an error, not applied",
           pPage->bannerTextForTest());
    expect(pSession->undo(&strWhy), "undo the port edit with the error still on the page", strWhy);
    pump(250);
    expect(savedComm(nId, &bFound).objParams.value(QStringLiteral("port")).toInt() == nPortErr0, "the port is back");
    expect(!pPage->fieldValueForTest(QStringLiteral("auth")).toBool() && pPage->bannerLevelForTest() != QStringLiteral("error"),
           "the right pane follows the host: the unapplied error is dropped", pPage->bannerTextForTest());
    pHost->stopAll();
    return g_nFails == 0 ? 0 : 1;
}

// 20261029 ZJH P3 终审修 F1（用户 10-29「尺寸格式不对，退出键出屏幕了」）：套上全局样式表（真程序开机就套）、进调机、六个页面入口与撤销都露面——
// ① 顶栏最小宽不超过 1280（窗口只有 1280 宽也排得下：带字按钮让成只留图标）；② 1280 / 1706（用户屏 2560×1600@150%）宽时窗口就是给的宽、退出键整颗在窗口里；
// ③ 2400 宽时页面入口带字（宽度够就保持用户选的「图标加字」），窄了只留图标、名字还在悬停与无障碍名里；
// ④ 窗口兜底：某一行要 5000 宽时窗口最小宽不超过所在屏的可用宽、窗口不被撑宽（09-22 那道兜底写在 Qt 不调用的 minimumSizeHint 里，从没生效）
int scenarioFitScreen() {
    auto* pRig = new AsmUiRig();   // 20261029 ZJH 故意不释放（子进程收尾一把杀）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    Theme::instance().apply(ThemeKind::Dark);   // 20261029 ZJH 套上全局样式表（设置已指到临时目录，见 runAsmUiChild）
    pRig->selectStation(kPlain);                // 20261029 ZJH 选检测工位
    pRig->enterSetup();                         // 20261029 ZJH 进调机态（页面入口露面）
    RunWindow* pWin = pRig->pWin.get();          // 20261029 ZJH 运行画面
    TopBar* pTop = pWin->findChild<TopBar*>();   // 20261029 ZJH 顶栏
    expect(pTop != nullptr, "top bar exists");
    if (!pTop) return 1;
    pTop->setSetupPagesAvailable(true);   // 20261029 ZJH 组合根接了模板制作页时的样子：工作台、模板制作也露面（六个入口全在）
    pTop->setUndoAvailable(true);         // 20261029 ZJH 有方案会话：撤销 / 重做露面
    pTop->setNewSolutionEntry(true);      // 20261102 ZJH P4-1：接上方案库时调机态一直露「新建方案…」（顶栏多一颗带字按钮）
    pump(250);
    auto* pExit = pTop->findChild<QPushButton*>(QStringLiteral("tbExit"));   // 20261029 ZJH 退出键
    expect(pExit != nullptr, "exit button exists");
    if (!pExit) return 1;
    // 20261029 ZJH 按名字找页面入口：带字时看字，只留图标时看无障碍名（字没了名字还在）
    auto fnPageBtn = [pTop](const QString& strName) -> QPushButton* {
        for (QPushButton* p : pTop->findChildren<QPushButton*>()) {
            if (p->accessibleName() == strName || p->text() == strName) return p;   // 20261029 ZJH 名字对上
        }
        return nullptr;   // 20261029 ZJH 没有这颗
    };
    QPushButton* pDevice = fnPageBtn(QStringLiteral("设备"));   // 20261029 ZJH 拿「设备」入口当代表
    expect(pDevice != nullptr && pDevice->isVisible(), "device entry shown in setup");
    if (!pDevice) return 1;
    // 20261029 ZJH 退出键整颗在窗口里（窗口坐标）
    auto fnExitInside = [pWin, pExit](const char* szWhat) {
        const QRect rc(pExit->mapTo(pWin, QPoint(0, 0)), pExit->size());   // 20261029 ZJH 退出键在窗口里的矩形
        expect(pExit->isVisible() && pWin->rect().contains(rc), szWhat,
               QStringLiteral("exit %1,%2 %3x%4 in window %5").arg(rc.x()).arg(rc.y()).arg(rc.width()).arg(rc.height()).arg(pWin->width()));
    };
    // 20261029 ZJH ① 顶栏最小宽（诊断行顺带打中央区最小宽）
    const int nTopMin = pTop->minimumSizeHint().width();
    std::printf("info fit top-min=%d top-hint=%d central-min=%d screen=%d\n", nTopMin, pTop->sizeHint().width(),
                pWin->centralWidget()->minimumSizeHint().width(), pWin->screen()->availableGeometry().width());
    expect(nTopMin <= 1280, "top bar fits 1280 in setup with every entry shown", QString::number(nTopMin));
    // 20261029 ZJH 用户截图那一刻的调机态：搭「图像源 → 形状匹配 → 卡尺 → 判定 → 卡尺 2」、选中卡尺 2（工作区摆着卡尺的参数）——中央区最小宽不超过用户屏可用宽 1706
    {
        QString strWhy;   // 20261029 ZJH 插不进的原因
        QString strPrev = pRig->pEditor->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);
        for (const char* szType : {"ShapeMatch", "Caliper", "Judge", "Caliper"}) {
            const QString strType = QString::fromLatin1(szType);   // 20261029 ZJH 工具类型
            strPrev = pRig->pEditor->insertTool(strType, strType, strPrev, &strWhy);   // 20261029 ZJH 接在上一个后面
        }
        expect(!strPrev.isEmpty(), "five tools inserted", strWhy);
        pRig->pEditor->focusNode(kPlain, strPrev);   // 20261029 ZJH 选中最后那个卡尺
        pump(400);
        const int nCentralMin = pWin->centralWidget()->minimumSizeHint().width();   // 20261029 ZJH 中央区最小宽
        std::printf("info fit caliper-selected central-min=%d\n", nCentralMin);
        expect(nCentralMin <= 1706, "setup with a caliper selected fits the user's 1706 wide screen", QString::number(nCentralMin));
    }
    // 20261029 ZJH ② 两种宽：窗口就是给的宽、退出键整颗可见；1280 时页面入口只留图标、悬停仍有名字
    for (int nW : {1280, 1706}) {
        pWin->resize(nW, 800);   // 20261029 ZJH 摆成这么宽
        pump(250);
        expect(pWin->width() == nW, "the window takes the width it is given", QStringLiteral("%1 -> %2").arg(nW).arg(pWin->width()));
        fnExitInside(nW == 1280 ? "exit fully visible at 1280" : "exit fully visible at 1706");
    }
    pWin->resize(1280, 800);
    pump(250);
    // 20261102 ZJH P4-5（用户 11-01 现场走查第 14 条「顶栏页入口只剩图标，不认识图标就点错」）：窄了页面入口照样带字（太长的用省略号缩短），不收成只有图标；
    // 要让位先收别的带字按钮（生产 / 调机 / 新建方案只留图标）。全名一直在无障碍名与悬停里
    auto fnKeepsText = [](QPushButton* p, const QString& strName) {   // 20261102 ZJH 带着字：全名，或全名的开头加省略号
        if (!p || p->text().isEmpty()) return false;                   // 20261102 ZJH 只剩图标
        return p->text() == strName || (p->text().endsWith(QChar(0x2026)) && strName.startsWith(p->text().chopped(1)));   // 20261102 ZJH 全名或缩短
    };
    {   // 20261103 ZJH U4：「模板制作」页签不再露面（模板在工作台上就地做）
        QPushButton* pTplSeg = fnPageBtn(QStringLiteral("模板制作"));
        expect(!pTplSeg || !pTplSeg->isVisible(), "no template page segment on the setup top bar");
    }
    for (const char* szName : {"工作台", "设备", "标定", "界面"}) {   // 20261102 ZJH 页面入口（决定 U2 删 BV：「对位」入口随之删除；20261103 ZJH U4：「模板制作」页签取消）
        const QString strName = QString::fromUtf8(szName);   // 20261102 ZJH 入口名
        QPushButton* p = fnPageBtn(strName);                 // 20261102 ZJH 这颗
        expect(p && p->isVisible() && fnKeepsText(p, strName) && p->accessibleName() == strName && !p->toolTip().isEmpty(),
               "narrow: a page entry keeps its text (shortened with an ellipsis at most), not just the icon", strName + QStringLiteral(" -> ") + (p ? p->text() : QString()));
    }
    QPushButton* pModeRun = fnPageBtn(QStringLiteral("生产"));   // 20261102 ZJH 「生产」
    expect(pModeRun && pModeRun->text().isEmpty() && pTop->newSolutionButton()->text().isEmpty(), "narrow: the mode and new-solution buttons gave way first (icon only)",
           (pModeRun ? pModeRun->text() : QString()) + QStringLiteral(" / ") + pTop->newSolutionButton()->text());
    // 20261029 ZJH ③ 宽度够：页面入口带字
    pWin->resize(2400, 900);
    pump(250);
    expect(pDevice->text() == QStringLiteral("设备"), "wide: page entries show icon and text", pDevice->text());
    fnExitInside("exit fully visible at 2400");
    // 20261029 ZJH 生产态 1280 宽也一样
    AppMode::instance().setMode(AppMode::Mode::Run);
    pWin->resize(1280, 800);
    pump(300);
    fnExitInside("exit fully visible at 1280 in production");
    // 20261029 ZJH 宽度不变、页面入口露面（生产 → 调机，不改窗口大小）：顶栏照样收字（走布局重算那条路，不靠改宽）
    AppMode::instance().setMode(AppMode::Mode::Setup);
    pump(300);
    expect(pDevice->isVisible() && pTop->compactLevel() >= 1 && fnKeepsText(pDevice, QStringLiteral("设备")), "entries appearing without a resize still make room (keeping the page text)",
           QStringLiteral("%1 / level %2").arg(pDevice->text()).arg(pTop->compactLevel()));   // 20261102 ZJH P4-5：让位不再收页面入口的字
    fnExitInside("exit fully visible after switching to setup at 1280");
    // 20261029 ZJH ④ 窗口兜底：底栏要 5000 宽（模拟任何一处撑宽的部件），窗口最小宽钳在屏幕可用宽以内、窗口不被撑宽
    StatusFooter* pFoot = pWin->findChild<StatusFooter*>();   // 20261029 ZJH 底栏
    expect(pFoot != nullptr, "footer exists");
    if (!pFoot) return 1;
    const int nAvail = pWin->screen()->availableGeometry().width();   // 20261029 ZJH 所在屏的可用宽
    // 20261029 ZJH 兜底不是把最小尺寸整个拿掉：平时窗口有真的最小宽（布局最小值，不超过屏）
    expect(pWin->minimumWidth() > 0 && pWin->minimumWidth() == std::min(pWin->minimumSizeHint().width(), nAvail), "the window keeps a real minimum",
           QString::number(pWin->minimumWidth()));
    pFoot->setMinimumWidth(5000);   // 20261029 ZJH 撑宽
    pump(300);
    expect(pWin->minimumWidth() == nAvail, "the window minimum is clamped to the screen", QStringLiteral("%1 vs %2").arg(pWin->minimumWidth()).arg(nAvail));
    expect(pWin->width() == 1280, "a row that wants 5000 does not push the window wider", QString::number(pWin->width()));
    pFoot->setMinimumWidth(0);   // 20261029 ZJH 还原
    pump(200);
    // 20261102 ZJH P4-5：开着方案（方案 / 配方两个下拉都露、「新建方案…」也在）——用户屏 1706 宽排得下、退出键整颗可见、页面入口带字
    pTop->setSolutions({QStringLiteral("方案甲")}, 0);        // 20261102 ZJH 方案下拉
    pTop->setRecipes({QStringLiteral("1 · 配方甲")}, 0);      // 20261102 ZJH 配方下拉
    pWin->resize(1706, 800);   // 20261102 ZJH 用户屏宽
    pump(250);
    const int nTopMinOpen = pTop->minimumSizeHint().width();   // 20261102 ZJH 开着方案时顶栏最窄
    std::printf("info fit open-solution top-min=%d level=%d\n", nTopMinOpen, pTop->compactLevel());
    expect(nTopMinOpen <= 1706, "with a solution open the setup top bar fits the user's 1706 wide screen", QString::number(nTopMinOpen));
    expect(pWin->width() == 1706, "the window keeps 1706 with a solution open", QString::number(pWin->width()));
    fnExitInside("exit fully visible at 1706 with a solution open");
    expect(fnKeepsText(pDevice, QStringLiteral("设备")), "with a solution open the page entries keep their text at 1706", pDevice->text());
    expect(pTop->newSolutionButton()->isVisible(), "wide enough: 新建方案… keeps its own button");   // 20261102 ZJH 宽度够时照旧
    // 20261102 ZJH P4-5 补（主控 11-02：工控现场 1280×1024、1366×768 常见）：开着方案、调机态，1366 / 1280 宽——顶栏最窄不超过窗口宽、窗口不被撑宽、
    // 退出键整颗可见、页面入口照样带字；「新建方案」仍然够得着（自己那颗按钮，或「方案 ▾」下拉末尾那一项）
    for (int nW : {1366, 1280}) {   // 20261102 ZJH 两种常见屏宽
        pWin->resize(nW, 800);      // 20261102 ZJH 摆成这么宽
        pump(250);
        const int nMinOpen = pTop->minimumSizeHint().width();   // 20261102 ZJH 顶栏最窄
        std::printf("info fit open-solution width=%d top-min=%d level=%d\n", nW, nMinOpen, pTop->compactLevel());
        expect(nMinOpen <= nW, nW == 1280 ? "with a solution open the setup top bar fits 1280" : "with a solution open the setup top bar fits 1366", QString::number(nMinOpen));
        expect(pWin->width() == nW, "the window keeps the given width with a solution open", QStringLiteral("%1 -> %2").arg(nW).arg(pWin->width()));
        fnExitInside(nW == 1280 ? "exit fully visible at 1280 with a solution open" : "exit fully visible at 1366 with a solution open");
        for (const char* szName : {"工作台", "设备", "标定", "界面"}) {   // 20261102 ZJH 页面入口（决定 U2 删 BV：「对位」入口随之删除；20261103 ZJH U4：「模板制作」页签取消）
            const QString strName = QString::fromUtf8(szName);   // 20261102 ZJH 入口名
            QPushButton* p = fnPageBtn(strName);                 // 20261102 ZJH 这颗
            expect(p && fnKeepsText(p, strName), "with a solution open a page entry keeps its text", QStringLiteral("%1 at %2 -> %3").arg(strName).arg(nW).arg(p ? p->text() : QString()));
        }
        QComboBox* pSolCombo = pTop->solutionCombo();   // 20261102 ZJH 方案下拉
        const bool bNewReachable = pTop->newSolutionButton()->isVisible()
                                   || (pSolCombo && pSolCombo->isVisible() && pSolCombo->itemText(pSolCombo->count() - 1).contains(QStringLiteral("新建方案")));   // 20261102 ZJH 按钮或下拉末项
        expect(bNewReachable, "新建方案 stays reachable (its button or the last item of the solution menu)");
    }
    return g_nFails == 0 ? 0 : 1;
}

// 20261029 ZJH 审核 S8 场景 previewswitch：预览态下切工位——先把预览那台相机还回去（注入的预览能力收到「还 A」）、顶栏如实回「实时」；
// 还不回去就留在预览（顶栏仍写预览、底栏说原因）；退出预览之后路上才到的预览帧也取走丢掉（不在桥里钉着帧池块）
int scenarioPreviewSwitch() {
    auto* pReg = new qv::ToolRegistry();   // 20261029 ZJH 注册表（故意不释放：子进程收尾一把杀）
    auto* pHost = new qv::PluginHost();    // 20261029 ZJH 插件宿主（同上）
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);   // 20261029 ZJH 真插件（检测工位的缺省流程要认得）
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("preview-switch")));            // 20261029 ZJH 内存方案
    pSol->stations.push_back(qv::Solution::makeInspectionStation(QStringLiteral("A"), {QStringLiteral("CamA")}));   // 20261029 ZJH 工位 A（相机 CamA）
    pSol->stations.push_back(qv::Solution::makeInspectionStation(QStringLiteral("B"), {QStringLiteral("CamB")}));   // 20261029 ZJH 工位 B（相机 CamB）
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());   // 20261029 ZJH 被测：运行画面
    pWin->resize(1400, 900);   // 20261029 ZJH 宽一点：顶栏按钮带字（按字认模式）
    pWin->show();              // 20261029 ZJH 露面
    pump(400);                 // 20261029 ZJH 等布局排完
    auto* pBridge = new PreviewBridge();   // 20261029 ZJH 预览帧桥（故意不释放）
    auto* pCalls = new QStringList();      // 20261029 ZJH 预览能力收到的调用：「A+」= 进 A 的预览，「A-」= 还 A 的相机
    auto* pbLeaveOk = new bool(true);      // 20261029 ZJH 还相机成不成（第 ④ 段改成失败）
    pWin->setPreviewControl([pCalls, pbLeaveOk](const QString& strStation, bool bEnter, QString* pErr) {   // 20261029 ZJH 假的预览能力（组合根注入的那一个）
        *pCalls << strStation + (bEnter ? QStringLiteral("+") : QStringLiteral("-"));   // 20261029 ZJH 记下这一次调用
        if (!bEnter && !*pbLeaveOk) {   // 20261029 ZJH 还相机失败的情形
            if (pErr) *pErr = QStringLiteral("fake camera cannot go back");   // 20261029 ZJH 失败原因
            return false;   // 20261029 ZJH 失败
        }
        return true;   // 20261029 ZJH 进 / 出都成
    }, pBridge);
    StationGrid* pGrid = pWin->findChild<StationGrid*>();     // 20261029 ZJH 网格（点格子 = 切工位）
    TopBar* pTop = pWin->findChild<TopBar*>();                // 20261029 ZJH 顶栏（视图模式轮换钮）
    StatusFooter* pFoot = pWin->findChild<StatusFooter*>();   // 20261029 ZJH 底栏（提示）
    expect(pGrid && pTop && pFoot, "grid, top bar and footer found");   // 20261029 ZJH 三样都在
    if (!pGrid || !pTop || !pFoot) return g_nFails;   // 20261029 ZJH 缺一样就做不下去
    const auto fnModeShown = [pTop](StepGate::Mode mode) {   // 20261029 ZJH 顶栏模式钮此刻写的是不是这一态
        for (QPushButton* pBtn : pTop->findChildren<QPushButton*>()) {   // 20261029 ZJH 逐个按钮看字
            if (pBtn->text() == TopBar::viewModeLabel(mode)) return true;   // 20261029 ZJH 对上
        }
        return false;   // 20261029 ZJH 没有写着这一态的按钮
    };
    // 20261029 ZJH ① 选 A、轮换两次（实时 → 单帧 → 预览）：预览能力收到「进 A」
    emit pGrid->tileClicked(QStringLiteral("A"));   // 20261029 ZJH 选 A
    pump(100);
    emit pTop->viewModeCycleClicked();   // 20261029 ZJH 实时 → 单帧
    emit pTop->viewModeCycleClicked();   // 20261029 ZJH 单帧 → 预览
    pump(100);
    expect(*pCalls == QStringList{QStringLiteral("A+")} && fnModeShown(StepGate::Mode::Preview), "entering preview takes A's camera", pCalls->join(QLatin1Char(',')));
    // 20261029 ZJH ② 预览态下点 B 那一格：先还 A 的相机、顶栏回实时、切过去
    emit pGrid->tileClicked(QStringLiteral("B"));   // 20261029 ZJH 切工位
    pump(100);
    expect(*pCalls == (QStringList{QStringLiteral("A+"), QStringLiteral("A-")}), "switching station in preview gives A's camera back", pCalls->join(QLatin1Char(',')));
    expect(fnModeShown(StepGate::Mode::Live) && pWin->currentStation() == QStringLiteral("B"), "after the switch the top bar says live and B is selected", pWin->currentStation());
    // 20261029 ZJH ③ 退出预览之后才到的一帧（相机线程在还相机之前投的）：取走丢掉，不留在桥里钉着帧池块
    auto pLate = std::make_shared<quartz::abi::Frame>();   // 20261029 ZJH 迟到的预览帧
    pLate->strCamera = QStringLiteral("CamA");              // 20261029 ZJH A 的相机
    pBridge->postFrame(pLate);                              // 20261029 ZJH 投进桥（发 framePosted，排队到界面线程）
    pump(100);
    expect(!pBridge->takeLatest(), "a preview frame arriving after leaving preview is taken and dropped");   // 20261029 ZJH 桥里应已空
    // 20261029 ZJH ④ 在 B 上再进预览，这次还不回去：切到 A 时留在预览、底栏说原因（与轮换钮「退不出预览就绝不显示实时」同口径）
    emit pTop->viewModeCycleClicked();   // 20261029 ZJH 实时 → 单帧
    emit pTop->viewModeCycleClicked();   // 20261029 ZJH 单帧 → 预览
    pump(100);
    expect(!pCalls->isEmpty() && pCalls->last() == QStringLiteral("B+") && fnModeShown(StepGate::Mode::Preview), "preview on B", pCalls->join(QLatin1Char(',')));
    *pbLeaveOk = false;                              // 20261029 ZJH 还相机会失败
    emit pGrid->tileClicked(QStringLiteral("A"));   // 20261029 ZJH 切回 A
    pump(100);
    expect(!pCalls->isEmpty() && pCalls->last() == QStringLiteral("B-"), "the switch tries to give B's camera back", pCalls->join(QLatin1Char(',')));
    expect(fnModeShown(StepGate::Mode::Preview) && !fnModeShown(StepGate::Mode::Live), "a failed give-back stays in preview, never shows live");
    expect(pFoot->hintText().contains(QStringLiteral("退出预览失败")), "the footer says leaving preview failed", pFoot->hintText());
    // 20261029 ZJH ⑤ 再按一次轮换钮：照常回实时（记号已清，不重复还同一台）
    *pbLeaveOk = true;                   // 20261029 ZJH 之后都成
    const qsizetype nCalls = pCalls->size();   // 20261029 ZJH 此刻的调用数
    emit pTop->viewModeCycleClicked();   // 20261029 ZJH 预览 → 实时
    pump(100);
    expect(fnModeShown(StepGate::Mode::Live) && pCalls->size() == nCalls, "the next cycle goes live without giving the same camera back twice", pCalls->join(QLatin1Char(',')));
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 S9 场景 limitstation：操作员双击「工位甲」的检查项改上下限——登录框开着时（嵌套事件循环）PLC 切显示到「工位乙」
// （两个工位都有同名节点「卡尺」）。改限小窗必须仍是工位甲的（标题带工位名），写进工位甲、工位乙不动
int scenarioLimitStation() {
    auto* pReg = new qv::ToolRegistry();   // 20261029 ZJH 注册表（故意不释放）
    auto* pHost = new qv::PluginHost();    // 20261029 ZJH 插件宿主（同上）
    pHost->loadAll(QCoreApplication::applicationDirPath() + QStringLiteral("/plugins/tools"), *pReg);   // 20261029 ZJH 真插件（卡尺的判定档参数规格）
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("limit-station")));            // 20261029 ZJH 内存方案
    const QString strA = QStringLiteral("工位甲");   // 20261029 ZJH 双击时的工位
    const QString strB = QStringLiteral("工位乙");   // 20261029 ZJH 登录期间被切过去的工位
    for (const QString& strName : {strA, strB}) {   // 20261029 ZJH 两个同构工位：图像源 → 卡尺（节点同名）
        qv::StationDef st;                                   // 20261029 ZJH 工位
        st.strName = strName;                                // 20261029 ZJH 工位名
        st.trigger = qv::TriggerMode::Software;              // 20261029 ZJH 软触发
        st.lstCameras = {strName == strA ? QStringLiteral("CamA") : QStringLiteral("CamB")};   // 20261029 ZJH 各一台相机
        qv::FlowNode nSrc;                                   // 20261029 ZJH 图像源
        nSrc.strName = QStringLiteral("图像源");
        nSrc.strType = QStringLiteral("ImageSource");
        qv::FlowNode nCal;                                   // 20261029 ZJH 卡尺（判定档 min / max）
        nCal.strName = QStringLiteral("卡尺");
        nCal.strType = QStringLiteral("Caliper");
        nCal.params.set(QStringLiteral("min"), 10.0);        // 20261029 ZJH 现在的下限
        nCal.params.set(QStringLiteral("max"), 20.0);        // 20261029 ZJH 现在的上限
        st.flow.nodes << nSrc << nCal;                       // 20261029 ZJH 两个节点
        st.flow.edges << qv::FlowEdge{QStringLiteral("图像源"), QStringLiteral("卡尺")};   // 20261029 ZJH 连上
        pSol->stations.push_back(st);                        // 20261029 ZJH 进方案
    }
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());   // 20261029 ZJH 被测：运行画面
    pWin->resize(1400, 900);
    pWin->show();
    pump(400);
    StationGrid* pGrid = pWin->findChild<StationGrid*>();   // 20261029 ZJH 网格（PLC 切显示 / 点格子都走选格这条路）
    expect(pGrid != nullptr, "grid found");
    if (!pGrid) return g_nFails;   // 20261029 ZJH 没有网格做不下去
    emit pGrid->tileClicked(strA);   // 20261029 ZJH 选工位甲
    pump(100);
    expect(pWin->currentStation() == strA, "station A selected", pWin->currentStation());
    // 20261029 ZJH 操作员：改限要提权。提权函数里模拟「登录框开着时 PLC 切显示到工位乙」，再登上工程师
    PermGuard::instance().logout();   // 20261029 ZJH 操作员
    PermGuard::instance().setElevateFn([pGrid, strB](Capability) {   // 20261029 ZJH 假登录框
        emit pGrid->tileClicked(strB);   // 20261029 ZJH 登录期间当前工位被换掉
        PermGuard::instance().login(QStringLiteral("eng"), Role::Engineer);   // 20261029 ZJH 登上工程师
        return true;   // 20261029 ZJH 登录成功
    });
    // 20261029 ZJH 改限小窗弹出来时：记下标题、把上限改成 25、写入
    auto* pTitle = new QString();      // 20261029 ZJH 小窗标题
    auto* pbSeen = new bool(false);    // 20261029 ZJH 小窗弹出来过
    auto* pPoll = new QTimer();        // 20261029 ZJH 轮询模态框（exec 期间照样跑）
    pPoll->setInterval(20);            // 20261029 ZJH 每 20 ms 看一次
    QObject::connect(pPoll, &QTimer::timeout, [pPoll, pTitle, pbSeen] {
        auto* pDlg = qobject_cast<LimitEditDialog*>(QApplication::activeModalWidget());   // 20261029 ZJH 此刻的模态框是不是改限小窗
        if (!pDlg) return;   // 20261029 ZJH 还没弹出来
        pPoll->stop();       // 20261029 ZJH 只处理一次
        *pbSeen = true;      // 20261029 ZJH 弹出来了
        *pTitle = pDlg->windowTitle();   // 20261029 ZJH 记标题
        const QList<QDoubleSpinBox*> lstSpin = pDlg->findChildren<QDoubleSpinBox*>();   // 20261029 ZJH 下限、上限两个数字框（建的先后）
        if (lstSpin.size() >= 2) lstSpin.at(1)->setValue(25.0);   // 20261029 ZJH 上限改成 25
        QMetaObject::invokeMethod(pDlg, "accept");   // 20261029 ZJH 写入
    });
    pPoll->start();
    quartz::abi::CheckItem item;                          // 20261029 ZJH 工位甲那一项（卡尺的量测值）
    item.strNode = QStringLiteral("卡尺");                // 20261029 ZJH 打包时填的节点名
    item.strName = QStringLiteral("distance");            // 20261029 ZJH 显示名
    item.strSource = QStringLiteral("卡尺.distance");     // 20261029 ZJH 节点.字段
    item.dValue = 15.0;                                   // 20261029 ZJH 实测
    item.dMin = 10.0;                                     // 20261029 ZJH 现在的下限
    item.dMax = 20.0;                                     // 20261029 ZJH 现在的上限
    const bool bInvoked = QMetaObject::invokeMethod(pWin, "onLimitEditRequested", Qt::DirectConnection, Q_ARG(quartz::abi::CheckItem, item));   // 20261029 ZJH 等于检查项表双击了这一行
    pPoll->stop();   // 20261029 ZJH 收工
    pump(100);
    expect(bInvoked, "the limit edit slot was invoked");
    expect(*pbSeen, "the limit dialog opened");
    expect(pTitle->contains(strA), "the dialog title names the station being edited", *pTitle);
    const auto fnMax = [pSol](const QString& strSt) {   // 20261029 ZJH 方案里某工位卡尺的上限
        const qv::StationDef* pDef = pSol->station(strSt);   // 20261029 ZJH 工位
        const qv::FlowNode* pNode = pDef ? pDef->flow.node(QStringLiteral("卡尺")) : nullptr;   // 20261029 ZJH 卡尺
        return pNode ? pNode->params.value(QStringLiteral("max")).toDouble() : -1.0;   // 20261029 ZJH 没有 = -1
    };
    expect(fnMax(strA) == 25.0, "the new limit is written into the station that was double-clicked", QString::number(fnMax(strA)));
    expect(fnMax(strB) == 20.0, "the station switched to during login is untouched", QString::number(fnMax(strB)));
    PermGuard::instance().setElevateFn({});   // 20261029 ZJH 拆掉假登录框
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 A7-6 场景 popoutfreeze：单帧态停在第 1 件（格子冻着、右栏是第 1 件），期间第 2 件到了只进缓存；
// 这时把这一格弹出来——弹窗首帧是最新的第 2 件，主网格那一格仍停在第 1 件（不被穿透冻结换掉，与右栏同源）
int scenarioPopOutFreeze() {
    auto* pReg = new qv::ToolRegistry();   // 20261029 ZJH 注册表（故意不释放）
    auto* pSol = new qv::Solution(qv::Solution::makeEmpty(QStringLiteral("popout-freeze")));   // 20261029 ZJH 内存方案
    qv::StationDef st;                                   // 20261029 ZJH 单相机工位 A
    st.strName = QStringLiteral("A");
    st.trigger = qv::TriggerMode::Software;
    st.lstCameras = {QStringLiteral("CamA")};
    qv::FlowNode nSrc;                                   // 20261029 ZJH 只有图像源
    nSrc.strName = QStringLiteral("图像源");
    nSrc.strType = QStringLiteral("ImageSource");
    st.flow.nodes << nSrc;
    pSol->stations.push_back(st);
    auto* pWin = new RunWindow(*pSol, *pReg, QVector<qv::PluginRecord>());   // 20261029 ZJH 被测：运行画面
    pWin->resize(1400, 900);
    pWin->show();
    pump(400);
    StationGrid* pGrid = pWin->findChild<StationGrid*>();   // 20261029 ZJH 网格
    TopBar* pTop = pWin->findChild<TopBar*>();              // 20261029 ZJH 顶栏（单帧开关）
    expect(pGrid && pTop, "grid and top bar found");
    if (!pGrid || !pTop) return g_nFails;   // 20261029 ZJH 缺一样做不下去
    emit pGrid->tileClicked(QStringLiteral("A"));   // 20261029 ZJH 选 A
    pump(100);
    const auto fnRecord = [](int nPartNo, int nGray) {   // 20261029 ZJH 造一条带帧的记录（件号、灰度）
        auto pFrame = std::make_shared<quartz::abi::Frame>();   // 20261029 ZJH 帧
        pFrame->strCamera = QStringLiteral("CamA");             // 20261029 ZJH 相机
        pFrame->hoImage = tplGrayImage(nGray);                  // 20261029 ZJH 图
        pFrame->nPartNo = static_cast<quint64>(nPartNo);        // 20261029 ZJH 件号
        RecordView rv;                                          // 20261029 ZJH 记录
        rv.strStation = QStringLiteral("A");
        rv.bOk = true;
        rv.bHasFrame = true;
        rv.pFrame = pFrame;
        rv.nPartNo = static_cast<quint64>(nPartNo);
        rv.pDisplay = std::make_shared<qv::DisplayPack>();      // 20261029 ZJH 空显示包（节点名闸放行）
        return rv;   // 20261029 ZJH 交回
    };
    const RecordView rv1 = fnRecord(1, 60);    // 20261029 ZJH 第 1 件
    const RecordView rv2 = fnRecord(2, 160);   // 20261029 ZJH 第 2 件
    pWin->onFlushed(QStringLiteral("A"), rv1, StationCounters());   // 20261029 ZJH 第 1 件上格
    pump(200);
    emit pTop->viewModeCycleClicked();   // 20261029 ZJH 实时 → 单帧（冻住 A 那一格）
    pump(100);
    expect(pGrid->frozen(QStringLiteral("A")), "single-frame mode freezes the tile");
    pWin->onFlushed(QStringLiteral("A"), rv2, StationCounters());   // 20261029 ZJH 第 2 件到了：只进缓存，格子冻着不动
    pump(200);
    const auto fnTileFrame = [pGrid] {   // 20261029 ZJH 主网格 A 那一格此刻画的帧
        ImageViewPort* pView = pGrid->view(QStringLiteral("A"));   // 20261029 ZJH 那一格的视图
        return pView ? pView->currentFrame() : quartz::abi::FramePtr();   // 20261029 ZJH 没有视图 = 空
    };
    expect(fnTileFrame() == quartz::abi::FramePtr(rv1.pFrame), "the frozen tile still shows part 1 before the pop-out");
    emit pGrid->tilePopOutRequested(QStringLiteral("A"));   // 20261029 ZJH 右键「弹出」这一格
    pump(200);
    StationPopOut* pPop = pWin->findChild<StationPopOut*>();   // 20261029 ZJH 弹窗
    const quartz::abi::FramePtr pPopFrame = pPop ? pPop->tile()->view()->currentFrame() : quartz::abi::FramePtr();   // 20261029 ZJH 弹窗画的帧
    expect(pPopFrame == quartz::abi::FramePtr(rv2.pFrame), "the pop-out starts with the latest part");
    expect(fnTileFrame() == quartz::abi::FramePtr(rv1.pFrame), "popping out does not replace the frozen main tile (it stays with the right panel)");
    expect(pGrid->frozen(QStringLiteral("A")), "the main tile stays frozen");
    if (pPop) pPop->close();   // 20261029 ZJH 收起弹窗
    pump(100);
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 A7-4 场景 deviceio：IO 页点一路输出时设备恰好没了（写失败 → 回读也失败 → 要收起右栏）——
// 右栏不在被点按钮自己的 clicked 里当场删（推迟一拍），之后照样收起并说明；设备好着时点输出照常写、照常回读
int scenarioDeviceIo() {
    auto* pSol = new qv::Solution();   // 20261029 ZJH 故意不释放（窗口引用它）
    QString strErr;                    // 20261029 ZJH 读方案的错误
    expect(pSol->fromJson(QJsonDocument::fromJson(R"({"version": 1, "name": "io", "stations": [],
        "io": {"devices": {"IO1": {"brand": "Fake", "device": "sim"}}}})").object(), &strErr), "solution loaded", strErr);
    auto* pbAlive = new bool(true);          // 20261029 ZJH 设备还在不在（故意不释放：钩子引用它）
    auto* pbDropOnWrite = new bool(false);   // 20261029 ZJH 下一次写输出时把设备拆掉（模拟停机 Halt / 重装中拆了 IO）
    auto* pvecOut = new QVector<bool>(4, false);   // 20261029 ZJH 4 路输出的状态
    DeviceHooks dh;   // 20261029 ZJH 假的 IO 钩子
    dh.fnIoSnapshot = [pbAlive, pvecOut](const QString& strDev, IoSnapshot* pOut, QString* pErr) {
        if (!*pbAlive || strDev != QStringLiteral("IO1")) {   // 20261029 ZJH 设备没了：读不到
            if (pErr) *pErr = QStringLiteral("设备不在");
            return false;
        }
        pOut->strBrand = QStringLiteral("Fake");      // 20261029 ZJH 品牌
        pOut->bConnected = true;                      // 20261029 ZJH 连着
        pOut->vecInputs = QVector<bool>(4, false);    // 20261029 ZJH 4 路输入
        pOut->vecOutputs = *pvecOut;                  // 20261029 ZJH 4 路输出
        return true;
    };
    dh.fnIoWrite = [pbAlive, pbDropOnWrite, pvecOut](const QString&, int nLine, bool bOn, QString* pErr) {
        if (*pbDropOnWrite) {   // 20261029 ZJH 这一下写的时候设备被拆了
            *pbDropOnWrite = false;
            *pbAlive = false;
            if (pErr) *pErr = QStringLiteral("设备不在");
            return false;
        }
        if (!*pbAlive) return false;                                // 20261029 ZJH 已经没了
        if (nLine >= 0 && nLine < pvecOut->size()) (*pvecOut)[nLine] = bOn;   // 20261029 ZJH 写进去
        return true;
    };
    auto* pWin = new DeviceWindow(*pSol, dh, nullptr);   // 20261029 ZJH 故意不释放
    pWin->open();
    pump(200);
    expect(pWin->showIoPageForTest(), "device window has the IO page");
    pump(200);
    expect(pWin->ioOutputCountForTest() == 4, "four output buttons", QString::number(pWin->ioOutputCountForTest()));
    // 20261029 ZJH 设备好着：点第 2 路照常写进去
    expect(pWin->clickIoOutputForTest(2), "click output 2");
    pump(100);
    expect(pvecOut->value(2) && pWin->ioStatusText().contains(QStringLiteral("2")), "output 2 written", pWin->ioStatusText());
    // 20261029 ZJH 点第 1 路的时候设备没了：写失败 → 回读失败 → 要收起右栏——不能在这颗按钮自己的 clicked 里当场删
    *pbDropOnWrite = true;
    expect(pWin->clickIoOutputForTest(1), "click output 1 while the device goes away");
    expect(pWin->ioOutputCountForTest() == 4, "the panel is not rebuilt inside the button's own click", QString::number(pWin->ioOutputCountForTest()));
    expect(pumpUntil([pWin] { return pWin->ioOutputCountForTest() == 0; }, 3000), "the panel collapses a moment later",
           QString::number(pWin->ioOutputCountForTest()));
    expect(pWin->ioStatusText().contains(QStringLiteral("读不到")), "footer says it cannot be read", pWin->ioStatusText());
    // 20261029 ZJH 设备回来了：定时回读重建右栏
    *pbAlive = true;
    expect(pumpUntil([pWin] { return pWin->ioOutputCountForTest() == 4; }, 3000), "the poll rebuilds the panel when the device is back",
           QString::number(pWin->ioOutputCountForTest()));
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 A8-4 / A8-5 / A8-6 场景 usermgr：用户管理——
// ④ 添加 / 重置口令照口令规矩核（至少 4 位、不与用户名相同、输两次一致），不合格不写；
// ⑤ 存盘失败时内存里的用户表整份还原、表格重列、提示说清没改成；
// ⑥ 管理员把自己降级 / 删掉：当前会话当场按新角色走（降级重新登录成新角色、删除退回操作员），用户一节跟着置灰
int scenarioUserMgr() {
    auto* pTmp = new QTemporaryDir();   // 20261029 ZJH 用户表文件放这里（故意不释放）
    auto* pStore = new UserStore();     // 20261029 ZJH 用户表（故意不释放：面板引用它）
    pStore->ensureDefaults();           // 20261029 ZJH admin / engineer / operator
    QString strErr;                     // 20261029 ZJH 用户表的错误
    expect(pStore->addUser(QStringLiteral("boss2"), Role::Admin, QStringLiteral("boss2-pass"), &strErr), "a second admin", strErr);
    expect(pStore->addUser(QStringLiteral("boss3"), Role::Admin, QStringLiteral("boss3-pass"), &strErr), "a third admin", strErr);
    const QString strPath = pTmp->path() + QStringLiteral("/users.json");   // 20261029 ZJH 好的路径
    auto* pPanel = new UserManagerPanel();   // 20261029 ZJH 被测（故意不释放）
    pPanel->setStore(pStore, strPath);
    PermGuard::instance().login(QStringLiteral("admin"), Role::Admin);   // 20261029 ZJH 管理员 admin 在用
    pPanel->reload();
    pPanel->resize(640, 420);
    pPanel->show();
    pump(50);
    // 20261029 ZJH 在表里选中某个用户（与人点同一条路）
    const auto fnSelect = [pPanel](const QString& strName) {
        for (int r = 0; r < pPanel->table()->rowCount(); ++r) {   // 20261029 ZJH 按名字找行
            if (pPanel->table()->item(r, 0) && pPanel->table()->item(r, 0)->text() == strName) {
                pPanel->table()->setCurrentCell(r, 0);
                return true;
            }
        }
        return false;   // 20261029 ZJH 表里没有
    };
    const auto fnListed = [pPanel](const QString& strName) {   // 20261029 ZJH 表里列着没有
        for (int r = 0; r < pPanel->table()->rowCount(); ++r) {
            if (pPanel->table()->item(r, 0) && pPanel->table()->item(r, 0)->text() == strName) return true;
        }
        return false;
    };
    // 20261029 ZJH 弹出来的口令小框：名字框（有就填）+ 所有口令框按顺序填 lstPw（少给的照最后一个填）、点「确定」；还开着（被拒）就取消。返回是否被拒（框还开着）
    const auto fnAnswerPasswordBox = [](const QString& strName, const QStringList& lstPw, bool* pStayed) {
        QTimer::singleShot(150, [strName, lstPw, pStayed] {
            auto* pDlg = qobject_cast<QDialog*>(QApplication::activeModalWidget());   // 20261029 ZJH 此刻的模态框
            if (!pDlg) return;
            if (auto* pName = pDlg->findChild<QLineEdit*>(QStringLiteral("newUserName"))) pName->setText(strName);   // 20261029 ZJH 添加框才有名字
            int k = 0;   // 20261029 ZJH 第几个口令框
            for (QLineEdit* pEdit : pDlg->findChildren<QLineEdit*>()) {   // 20261029 ZJH 按构造顺序
                if (pEdit->echoMode() != QLineEdit::Password) continue;   // 20261029 ZJH 只填口令框
                pEdit->setText(lstPw.value(k, lstPw.last()));
                ++k;
            }
            if (auto* pBox = pDlg->findChild<QDialogButtonBox*>()) {   // 20261029 ZJH 点「确定」（与人点同一条路：框自己核）
                if (QPushButton* pOk = pBox->button(QDialogButtonBox::Ok)) pOk->click();
            }
            if (pStayed) *pStayed = pDlg->isVisible();   // 20261029 ZJH 被拒 = 框还开着
            if (pDlg->isVisible()) pDlg->reject();       // 20261029 ZJH 收掉
        });
    };
    // 20261029 ZJH 改角色的下拉小框：选 strRoleText、点确定
    const auto fnAnswerRoleBox = [](const QString& strRoleText) {
        QTimer::singleShot(150, [strRoleText] {
            if (auto* pDlg = qobject_cast<QInputDialog*>(QApplication::activeModalWidget())) {
                pDlg->setTextValue(strRoleText);   // 20261029 ZJH 选这一项
                pDlg->accept();
            }
        });
    };
    // ---- ④ 添加：口令只有 1 位 → 框不收、不加 ----
    bool bStayed = false;   // 20261029 ZJH 框被拒、还开着
    fnAnswerPasswordBox(QStringLiteral("wang"), {QStringLiteral("1")}, &bStayed);
    pPanel->btnAdd()->click();
    pump(100);
    expect(!pStore->contains(QStringLiteral("wang")), "adding a user with a one-character password is refused");
    // ---- ④ 添加：两次不一致 → 不加 ----
    fnAnswerPasswordBox(QStringLiteral("wang"), {QStringLiteral("wang-pass-1"), QStringLiteral("wang-pass-2")}, &bStayed);
    pPanel->btnAdd()->click();
    pump(100);
    expect(!pStore->contains(QStringLiteral("wang")), "adding a user whose password is typed differently twice is refused");
    // ---- ④ 添加：合格 → 加上 ----
    fnAnswerPasswordBox(QStringLiteral("wang"), {QStringLiteral("wang-pass-1")}, &bStayed);
    pPanel->btnAdd()->click();
    pump(100);
    expect(pStore->contains(QStringLiteral("wang")) && fnListed(QStringLiteral("wang")), "a user with a good password typed twice is added", pPanel->hint());
    // ---- ④ 重置口令：与用户名相同 → 不改 ----
    expect(fnSelect(QStringLiteral("engineer")), "select engineer");
    fnAnswerPasswordBox(QString(), {QStringLiteral("engineer")}, &bStayed);
    pPanel->btnPassword()->click();
    pump(100);
    Role roleV = Role::Operator;   // 20261029 ZJH verify 的出参
    expect(pStore->verify(QStringLiteral("engineer"), QStringLiteral("engineer"), &roleV), "resetting a password to the user name is refused (old one still works)");
    fnAnswerPasswordBox(QString(), {QStringLiteral("1")}, &bStayed);
    pPanel->btnPassword()->click();
    pump(100);
    expect(!pStore->verify(QStringLiteral("engineer"), QStringLiteral("1"), &roleV), "resetting a password to '1' is refused");
    // ---- ④ 重置口令：合格、输两次 → 改上 ----
    fnAnswerPasswordBox(QString(), {QStringLiteral("eng-new-pass")}, &bStayed);
    pPanel->btnPassword()->click();
    pump(100);
    expect(pStore->verify(QStringLiteral("engineer"), QStringLiteral("eng-new-pass"), &roleV), "a good password typed twice resets it", pPanel->hint());
    // ---- ⑤ 存盘失败：内存整份还原 ----
    QFile fileBlock(pTmp->path() + QStringLiteral("/blocker"));   // 20261029 ZJH 占住一个同名文件：在它下面建目录必然失败 → save 失败
    expect(fileBlock.open(QIODevice::WriteOnly) && fileBlock.write("x") == 1, "a blocking file");
    fileBlock.close();
    pPanel->setStore(pStore, pTmp->path() + QStringLiteral("/blocker/users.json"));   // 20261029 ZJH 换成写不进去的路径
    pump(20);
    expect(fnSelect(QStringLiteral("operator")), "select operator");
    pPanel->btnRemove()->click();   // 20261029 ZJH 删 operator：存盘失败
    pump(50);
    expect(pStore->contains(QStringLiteral("operator")), "a failed save puts the removed user back in memory", pPanel->hint());
    expect(fnListed(QStringLiteral("operator")), "the table still lists the user");
    expect(pPanel->hint().contains(QStringLiteral("没改成")), "the hint says nothing was changed", pPanel->hint());
    expect(fnSelect(QStringLiteral("operator")), "select operator again");
    fnAnswerRoleBox(roleDisplayName(Role::Engineer));
    pPanel->btnRole()->click();   // 20261029 ZJH 改角色：存盘失败
    pump(300);
    Role roleOp = Role::Admin;   // 20261029 ZJH operator 此刻的角色
    for (const UserRecord& r : pStore->users()) if (r.strName == QStringLiteral("operator")) roleOp = r.role;
    expect(roleOp == Role::Operator, "a failed save puts the old role back in memory");
    expect(fnSelect(QStringLiteral("operator")), "select operator for a password reset");
    fnAnswerPasswordBox(QString(), {QStringLiteral("op-new-pass")}, &bStayed);
    pPanel->btnPassword()->click();   // 20261029 ZJH 重置口令：存盘失败
    pump(100);
    expect(pStore->verify(QStringLiteral("operator"), QStringLiteral("operator"), &roleV) && !pStore->verify(QStringLiteral("operator"), QStringLiteral("op-new-pass"), &roleV),
           "a failed save puts the old password back in memory");
    fnAnswerPasswordBox(QStringLiteral("zhao"), {QStringLiteral("zhao-pass-1")}, &bStayed);
    pPanel->btnAdd()->click();   // 20261029 ZJH 添加：存盘失败
    pump(100);
    expect(!pStore->contains(QStringLiteral("zhao")) && !fnListed(QStringLiteral("zhao")), "a failed save drops the added user from memory and the table");
    pPanel->setStore(pStore, strPath);   // 20261029 ZJH 换回好的路径
    pump(20);
    // ---- ⑥ 管理员把自己降级：会话当场变成新角色、用户一节置灰 ----
    expect(fnSelect(QStringLiteral("admin")), "select admin (self)");
    fnAnswerRoleBox(roleDisplayName(Role::Operator));
    pPanel->btnRole()->click();
    pump(300);
    expect(PermGuard::instance().user() == QStringLiteral("admin") && PermGuard::instance().role() == Role::Operator,
           "demoting yourself logs you in again with the new role", PermGuard::instance().user());
    expect(!pPanel->btnAdd()->isEnabled() && !pPanel->table()->isVisible(), "the users section greys out right after demoting yourself");
    // ---- ⑥ 管理员把自己删了：退回操作员 ----
    PermGuard::instance().login(QStringLiteral("boss2"), Role::Admin);   // 20261029 ZJH 换另一个管理员
    pPanel->refreshAccess();
    pump(20);
    expect(fnSelect(QStringLiteral("boss2")), "select boss2 (self)");
    pPanel->btnRemove()->click();
    pump(100);
    expect(!pStore->contains(QStringLiteral("boss2")), "boss2 removed");
    expect(PermGuard::instance().user() != QStringLiteral("boss2") && PermGuard::instance().role() == Role::Operator,
           "deleting yourself logs you out to the operator", PermGuard::instance().user());
    expect(!pPanel->btnAdd()->isEnabled(), "the users section greys out right after deleting yourself");
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);   // 20261029 ZJH 还原
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 A8-7 场景 loginfail：账户登录失败记审计（用户名、不记口令）；同一账户连错 5 次起每次递增延时（1 s、2 s…），
// 延时期间「登录」键置灰倒计时、回车也不核（对的口令也不放）；别的账户不受牵连；成功一次清零；进调机框同一套
int scenarioLoginFail() {
    auto* pStore = new UserStore();   // 20261029 ZJH 内存用户表（故意不释放：框引用它）
    pStore->ensureDefaults();         // 20261029 ZJH admin / engineer / operator，口令 = 用户名
    auto* pDlg = new LoginDialog(*pStore, QString(), nullptr);   // 20261029 ZJH 被测（故意不释放）
    pDlg->show();
    pump(50);
    auto* pUser = pDlg->findChild<QComboBox*>();   // 20261029 ZJH 用户下拉
    QLineEdit* pPwd = nullptr;                     // 20261029 ZJH 口令框（下拉可编辑，自己也带一个输入框——按口令回显认）
    for (QLineEdit* p : pDlg->findChildren<QLineEdit*>()) if (p->echoMode() == QLineEdit::Password) pPwd = p;
    QPushButton* pOk = pDlg->findChild<QDialogButtonBox*>() ? pDlg->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok) : nullptr;   // 20261029 ZJH 「登录」键
    expect(pUser && pPwd && pOk, "login dialog parts found");
    if (!pUser || !pPwd || !pOk) return g_nFails;   // 20261029 ZJH 找不到部件做不下去
    const QString strOkText = pOk->text();          // 20261029 ZJH 平时的键上字
    pUser->setCurrentIndex(pUser->findData(QStringLiteral("engineer")));   // 20261029 ZJH 选 engineer
    pump(20);
    const int nAudit0 = auditCount(QStringLiteral("登录失败"));   // 20261029 ZJH 起始审计条数
    for (int i = 0; i < 5; ++i) {   // 20261029 ZJH 连错 5 次
        pPwd->setText(QStringLiteral("wrong-pw-%1").arg(i));
        pOk->click();
        pump(20);
        if (i < 4) expect(pOk->isEnabled(), "no delay before the fifth failure");   // 20261029 ZJH 前 4 次不延时
    }
    expect(auditCount(QStringLiteral("登录失败")) == nAudit0 + 5, "every failed login is audited",
           QString::number(auditCount(QStringLiteral("登录失败")) - nAudit0));
    expect(auditCount(QStringLiteral("wrong-pw-")) == 0, "the audit never carries the typed password");
    expect(auditCount(QStringLiteral("engineer")) >= 5, "the audit names the account");
    expect(!pOk->isEnabled() && pOk->text() != strOkText, "the fifth failure greys the login button with a countdown", pOk->text());
    pPwd->setText(QStringLiteral("engineer"));   // 20261029 ZJH 延时期间敲对的口令按回车：照样不核
    emit pPwd->returnPressed();
    pump(20);
    expect(pDlg->isVisible() && pDlg->result() != QDialog::Accepted, "Enter during the delay does not log in even with the right password");
    // 20261029 ZJH 别的账户不受牵连
    pUser->setCurrentIndex(pUser->findData(QStringLiteral("admin")));
    pump(400);
    expect(pOk->isEnabled(), "another account is not held up");
    pUser->setCurrentIndex(pUser->findData(QStringLiteral("engineer")));
    pump(50);
    QElapsedTimer tWait;   // 20261029 ZJH 等第一次延时（1 s）过去
    tWait.start();
    expect(pumpUntil([pOk] { return pOk->isEnabled(); }, 3000), "the login button comes back after the delay");
    expect(pOk->text() == strOkText, "the countdown text is gone", pOk->text());
    // 20261029 ZJH 第 6 次：延时翻倍（2 s）
    pPwd->setText(QStringLiteral("wrong-pw-6"));
    pOk->click();
    pump(20);
    expect(!pOk->isEnabled(), "the sixth failure greys the button again");
    tWait.restart();
    expect(pumpUntil([pOk] { return pOk->isEnabled(); }, 5000), "the button comes back after the second delay");
    expect(tWait.elapsed() >= 1500, "the second delay is longer (about 2 s)", QString::number(tWait.elapsed()));
    // 20261029 ZJH 对的口令：登上
    pPwd->setText(QStringLiteral("engineer"));
    pOk->click();
    pump(20);
    expect(pDlg->result() == QDialog::Accepted, "the right password logs in after the delay");
    // 20261029 ZJH 成功一次清零：新框里再错一次不延时
    auto* pDlg2 = new LoginDialog(*pStore, QString(), nullptr);   // 20261029 ZJH 故意不释放
    pDlg2->show();
    pump(50);
    auto* pUser2 = pDlg2->findChild<QComboBox*>();
    QLineEdit* pPwd2 = nullptr;
    for (QLineEdit* p : pDlg2->findChildren<QLineEdit*>()) if (p->echoMode() == QLineEdit::Password) pPwd2 = p;
    QPushButton* pOk2 = pDlg2->findChild<QDialogButtonBox*>() ? pDlg2->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok) : nullptr;
    if (pUser2 && pPwd2 && pOk2) {
        pUser2->setCurrentIndex(pUser2->findData(QStringLiteral("engineer")));
        pPwd2->setText(QStringLiteral("wrong-again"));
        pOk2->click();
        pump(50);
        expect(pOk2->isEnabled(), "a success clears the count: one more failure is not delayed");
    }
    pDlg2->reject();
    // ---- 进调机框：同一套 ----
    SetupGatePlan plan;                     // 20261029 ZJH 只问身份
    plan.strWhat = QStringLiteral("进调机态");
    plan.bLogin = true;
    SetupGateHooks hooks;                   // 20261029 ZJH 只给用户表
    hooks.pStore = pStore;
    auto* pGate = new SetupGateDialog(plan, hooks, nullptr, nullptr);   // 20261029 ZJH 故意不释放
    pGate->show();
    pump(50);
    pGate->userBox()->setCurrentIndex(pGate->userBox()->findData(QStringLiteral("admin")));
    const int nAuditG = auditCount(QStringLiteral("登录失败"));
    for (int i = 0; i < 5; ++i) {   // 20261029 ZJH 连错 5 次
        pGate->passwordEdit()->setText(QStringLiteral("bad-%1").arg(i));
        pGate->enterButton()->click();
        pump(20);
    }
    expect(auditCount(QStringLiteral("登录失败")) == nAuditG + 5, "the setup gate audits failed logins too",
           QString::number(auditCount(QStringLiteral("登录失败")) - nAuditG));
    expect(!pGate->enterButton()->isEnabled(), "the setup gate greys its button after five failures");
    pGate->reject();
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261029 ZJH 审核 P3b2 场景 spccompare：SPC 各穴对比表——某一穴的基线全同值（σ̂ = 0，不冻结、接着攒）时，
// 那一行的「判异」格写明「基线没有波动，暂不判异」（同单项面板 A7-3 的说法）；修前写「—」，与「判过了、没有规则成立」分不出来。
// 另一穴有波动、已冻结：判异格照旧写规则（没有成立的写「—」）
int scenarioSpcCompare() {
    auto* pStore = new SpcStore(50, 2000);   // 20261029 ZJH 基线 50 点（故意不释放：面板引用它）
    // 20261029 ZJH 一件 = 卡尺 · 宽度两穴：1 号穴恒为 10.0（全同值）、2 号穴在 10.0 上下交替 ±0.1（有波动）
    auto fnRecord = [](double dCav0, double dCav1) {
        auto pPack = std::make_shared<qv::DisplayPack>();   // 20261029 ZJH 显示包
        const double arrVals[2] = {dCav0, dCav1};          // 20261029 ZJH 两穴的值
        for (int k = 0; k < 2; ++k) {                       // 20261029 ZJH 每穴一项
            quartz::abi::CheckItem item;                    // 20261029 ZJH 检查项
            item.strNode = QStringLiteral("卡尺");
            item.strName = QStringLiteral("宽度");
            item.dValue = arrVals[k];
            item.dMin = 9.0;                                // 20261029 ZJH 规格下限
            item.dMax = 11.0;                               // 20261029 ZJH 规格上限
            item.bOk = quartz::abi::CheckItem::inRange(item.dValue, 9.0, 11.0);
            item.nInstance = k;                             // 20261029 ZJH 穴位号（0 起）
            item.bCavity = true;                            // 20261029 ZJH 固定穴位模式
            pPack->items.push_back(item);
        }
        RecordView v;                                       // 20261029 ZJH 一条记录
        v.strStation = QStringLiteral("工位1");
        v.pDisplay = pPack;
        return v;                                           // 20261029 ZJH 交回
    };
    for (int i = 0; i < 60; ++i) pStore->onRecord(fnRecord(10.0, 10.0 + ((i % 2 == 0) ? 0.1 : -0.1)));   // 20261029 ZJH 攒够基线还多 10 点
    auto* pPanel = new SpcPanel(pStore, nullptr);   // 20261029 ZJH 被测：SPC 面板（故意不释放）
    pPanel->resize(900, 700);
    pPanel->show();   // 20261029 ZJH 面板只在可见时刷新
    auto* pTable = pPanel->findChild<QTableWidget*>();   // 20261029 ZJH 各穴对比表（面板里唯一的表）
    expect(pTable != nullptr, "the compare table exists");
    if (!pTable) return g_nFails;   // 20261029 ZJH 没有表做不下去
    // 20261029 ZJH 等 100 ms 定时刷新把两穴的行填好
    expect(pumpUntil([pTable] { return pTable->isVisible() && pTable->rowCount() == 2 && pTable->item(1, 5) != nullptr; }, 3000),
           "the compare table shows both cavities", QString::number(pTable->rowCount()));
    const QTableWidgetItem* pFlat = pTable->item(0, 5);     // 20261029 ZJH 1 号穴（全同值）的判异格
    const QTableWidgetItem* pVaried = pTable->item(1, 5);   // 20261029 ZJH 2 号穴（有波动、已冻结）的判异格
    const QString strFlat = pFlat ? pFlat->text() : QString();       // 20261029 ZJH 全同值那一穴写的
    const QString strVaried = pVaried ? pVaried->text() : QString();  // 20261029 ZJH 有波动那一穴写的
    expect(strFlat.contains(QStringLiteral("基线没有波动")) && strFlat.contains(QStringLiteral("暂不判异")),
           "a cavity whose baseline has no variation says so in the rule column", strFlat);
    expect(strVaried == QStringLiteral("—"), "a frozen cavity with no rule firing still shows a dash", strVaried);
    return g_nFails;   // 20261029 ZJH 失败数（0 = 全过）
}

// 20261104 ZJH S2：流程清单里某个工具在第几行（没有 = -1）
int s2RowOf(FlowListView* pList, const QString& strNode) {
    for (int i = 0; pList && i < pList->rowCount(); ++i) {   // 20261104 ZJH 逐行找
        if (pList->row(i).strName == strNode) return i;      // 20261104 ZJH 找到
    }
    return -1;   // 20261104 ZJH 没有
}

// 20261104 ZJH S2 场景 flowlist（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」，原型 leftCol / flowList）：检测工位调机态的工具流程区——
// 标题条「工具流程」带两段「列表 / 画布」（页签条只剩一页时藏），缺省列表、一行一个工具（并列分支缩进、上方一行说接在谁后面）；切画布再切回（不进撤销栈、不落盘）；
// 列表里点一行（用例口与真鼠标）= 编辑器选中：画布框、右栏「最近一次」、步骤条当前步都跟着；画布上选中 / 程序化选中 → 列表当前行跟着；
// 停在步骤页上再点已选中的那一行 = 回工作区（同在画布上点）；双击一行 = 画布上双击（不是只运行本节点）；右键菜单那几项都在、选「停用本节点」真停用；
// 生产 ⇄ 调机来回看法不变；从工具库拖一个工具落在某一行上 = 插在它后面（同画布上的拖放）；窗口最小尺寸不超台架窗口
int scenarioFlowList() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();                     // 20261104 ZJH 真编辑器
    ToolFlowView* pView = pEd->toolFlowView();                         // 20261104 ZJH 工具流程区
    StepBar* pSteps = pRig->pWin->stepBar();                           // 20261104 ZJH 步骤条
    SetupSideColumn* pCol = pRig->pWin->setupSideColumn();             // 20261104 ZJH 整页右栏
    auto* pList = pView ? pView->findChild<FlowListView*>() : nullptr;   // 20261104 ZJH 流程清单（宿主接管后住在工具流程区里）
    expect(pView && pSteps && pCol && pList, "tool flow, step bar, side column and the flow list inside the tool flow area exist");
    if (!pView || !pSteps || !pCol || !pList) return g_nFails;
    expect(!pEd->propsWidget()->isAncestorOf(pList), "the flow list no longer sits in the off-screen props tabs");
    // 20261104 ZJH ① 三个工具：图像源 → 卡尺，斑点是图像源的并列分支
    QString strWhy;   // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strCal = pEd->insertTool(QStringLiteral("Caliper"), QStringLiteral("卡尺"), strSrc, &strWhy);           // 20261104 ZJH 卡尺接在它后面
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy, true);       // 20261104 ZJH 斑点从图像源再拉一支
    pump(300);
    expect(!strSrc.isEmpty() && !strCal.isEmpty() && !strBlob.isEmpty(), "three tools inserted", strWhy);
    // 20261104 ZJH ② 标题条：「工具流程」+ 两段；页签条只剩一页藏起；缺省列表
    RegionHeader* pHead = pView->regionHeader();                                 // 20261104 ZJH 标题条
    QPushButton* pBtnList = pView->flowModeButton(ToolFlowMode::List);           // 20261104 ZJH 「列表」那一段
    QPushButton* pBtnCanvas = pView->flowModeButton(ToolFlowMode::Canvas);       // 20261104 ZJH 「画布」那一段
    auto* pScroll = pView->findChild<QScrollArea*>();                            // 20261104 ZJH 画布所在的滚动区
    expect(pHead && pHead->isVisible() && pHead->title() == QStringLiteral("工具流程"), "the tool flow area has a 工具流程 header", pHead ? pHead->title() : QString());
    expect(pBtnList && pBtnCanvas && pBtnList->isVisible() && pBtnCanvas->isVisible() && pBtnList->text() == QStringLiteral("列表") && pBtnCanvas->text() == QStringLiteral("画布")
               && pHead && pHead->isAncestorOf(pBtnList),
           "a two-segment 列表 / 画布 switch on the header");
    expect(!pView->tabsShown() && pView->pageTitles() == QStringList({QStringLiteral("工具流程")}), "the single-page tab bar is hidden", pView->pageTitles().join(QLatin1Char(',')));
    expect(pView->flowMode() == ToolFlowMode::List && pBtnList && pBtnList->isChecked() && pList->isVisible() && pScroll && !pScroll->isVisible(),
           "the host defaults the tool flow to the list");
    // 20261104 ZJH ③ 一行一个工具（与草稿同一份）；并列那一行缩进、上方一行说接在谁后面；类别取目录
    const int nTools = static_cast<int>(pEd->draftModel().flow().nodes.size());   // 20261104 ZJH 工具数
    expect(nTools == 3 && pList->rowCount() == nTools, "one list row per tool", QString::number(pList->rowCount()));
    const int nBlobRow = s2RowOf(pList, strBlob);   // 20261104 ZJH 斑点那一行
    const FlowListRow rowBlob = pList->row(nBlobRow);
    expect(nBlobRow == 2 && rowBlob.bBranch && rowBlob.nIndent == 1 && rowBlob.strLink == QStringLiteral("和「%1」并列，都接在「%2」后面").arg(strCal, strSrc),
           "the branch row is indented and says what it runs alongside", rowBlob.strLink);
    expect(pList->row(0).strCategory == QStringLiteral("采集") && pList->row(s2RowOf(pList, strCal)).strCategory == QStringLiteral("测量"), "categories from the tool catalog");
    expect(pList->table()->rowHeight(nBlobRow) > pList->table()->rowHeight(0), "the branch row is taller (it carries the link line)",
           QStringLiteral("%1 vs %2").arg(pList->table()->rowHeight(nBlobRow)).arg(pList->table()->rowHeight(0)));
    // 20261104 ZJH ④ 切画布：方框图露、清单藏、缩放露；再切回列表。不进撤销栈、不写设置
    QSettings settings;                                                               // 20261104 ZJH 子进程的设置（临时目录）
    const QStringList lstKeysBefore = settings.allKeys();                            // 20261104 ZJH 切之前有哪些键
    const int nUndoBefore = pEd->draftModel().undoStack() ? pEd->draftModel().undoStack()->count() : -1;   // 20261104 ZJH 撤销栈步数
    auto* pSlider = pView->findChild<QSlider*>();                                     // 20261104 ZJH 缩放滑块
    expect(pSlider && !pSlider->isVisible(), "no zoom slider in list mode");
    if (pBtnCanvas) pBtnCanvas->click();   // 20261104 ZJH 与人点同一条路
    pump(100);
    expect(pView->flowMode() == ToolFlowMode::Canvas && pScroll && pScroll->isVisible() && !pList->isVisible() && pSlider && pSlider->isVisible(),
           "canvas mode shows the box diagram and the zoom bar");
    if (pBtnList) pBtnList->click();       // 20261104 ZJH 切回列表
    pump(100);
    expect(pView->flowMode() == ToolFlowMode::List && pList->isVisible() && pScroll && !pScroll->isVisible(), "back to the list");
    settings.sync();                                                                  // 20261104 ZJH 读盘上的
    expect(settings.allKeys() == lstKeysBefore, "switching the view writes no setting", settings.allKeys().join(QLatin1Char(',')));
    expect(pEd->draftModel().undoStack() && pEd->draftModel().undoStack()->count() == nUndoBefore, "switching the view is not an undo step");
    // 20261104 ZJH ⑤ 列表里点一行（用例口）：编辑器选中、画布框、列表当前行、右栏「最近一次」、步骤条当前步都跟上
    const int nCalRow = s2RowOf(pList, strCal);   // 20261104 ZJH 卡尺那一行
    expect(pList->clickRow(nCalRow), "click the caliper row");
    pump(200);
    expect(pEd->currentNode() == strCal && pView->selectedNode() == strCal && pList->currentNode() == strCal, "a list click selects the tool in the editor", pEd->currentNode());
    expect(pCol->recentList()->selectedNode() == strCal, "the recent runs row follows", pCol->recentList()->selectedNode());
    expect(pSteps->currentStep() == InspectStep::Measure, "the step bar lights measure");
    // 20261104 ZJH 真鼠标点第一行（图像源）
    QTableWidget* pTable = pList->table();                                           // 20261104 ZJH 表本体
    expect(pTable && pTable->rowCount() == nTools && pTable->item(0, 0) != nullptr, "the list table has one item per row");
    if (!pTable || pTable->rowCount() != nTools || !pTable->item(0, 0)) return g_nFails;
    const QRect rcSrc = pTable->visualItemRect(pTable->item(0, 0));                 // 20261104 ZJH 第一行的格子（视口坐标）
    QMouseEvent evPress(QEvent::MouseButtonPress, QPointF(rcSrc.center()), pTable->viewport()->mapToGlobal(QPointF(rcSrc.center())), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(pTable->viewport(), &evPress);
    QMouseEvent evRelease(QEvent::MouseButtonRelease, QPointF(rcSrc.center()), pTable->viewport()->mapToGlobal(QPointF(rcSrc.center())), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(pTable->viewport(), &evRelease);
    pump(200);
    expect(pEd->currentNode() == strSrc && pSteps->currentStep() == InspectStep::Camera && pCol->recentList()->selectedNode() == strSrc,
           "a mouse click on the first row selects the image source", pEd->currentNode());
    // 20261104 ZJH ⑥ 画布上选中 / 程序化选中 → 列表当前行跟着（列表不回发）
    expect(pView->clickNode(strBlob), "click the blob box");
    pump(200);
    expect(pEd->currentNode() == strBlob && pList->currentNode() == strBlob, "selecting on the canvas moves the list row", pList->currentNode());
    pEd->focusNode(kPlain, strCal);
    pump(200);
    expect(pList->currentNode() == strCal, "a programmatic selection moves the list row too", pList->currentNode());
    // 20261104 ZJH ⑦ 停在「判定」步骤页上，再点已选中的那一行：回工作区（选中没变，没有选中信号——同在画布上点）
    expect(pSteps->clickStep(InspectStep::Judge), "click judge");
    pump(200);
    expect(pRig->pWin->shownStepPage() != nullptr, "the judge step page is shown");
    expect(pList->clickRow(s2RowOf(pList, strCal)), "click the already selected row");
    pump(200);
    expect(pRig->pWin->shownStepPage() == nullptr && pEd->workspaceWidget()->isVisible(), "clicking the selected row swaps the workspace back");
    // 20261104 ZJH ⑧ 双击一行 = 画布上双击（选中它；不是只运行本节点）
    QSignalSpy spyRunOnly(pList, &FlowListView::runOnlyNodeRequested);   // 20261104 ZJH 只运行本节点的请求
    QSignalSpy spyActivated(pList, &FlowListView::nodeActivated);        // 20261104 ZJH 双击的请求
    expect(pList->doubleClickRow(s2RowOf(pList, strSrc)), "double-click the image source row");
    pump(200);
    expect(spyActivated.count() == 1 && spyRunOnly.count() == 0 && pEd->currentNode() == strSrc, "a double-click goes the canvas double-click way",
           QStringLiteral("activated=%1 runOnly=%2 current=%3").arg(spyActivated.count()).arg(spyRunOnly.count()).arg(pEd->currentNode()));
    // 20261104 ZJH ⑨ 右键：原有那几项都在；选「停用本节点」真停用（走画布那条带锁的路）
    auto fnContext = [pList, pTable](int nRow) {   // 20261104 ZJH 在某一行上右键（与人右键同一条路）
        const QRect rc = pTable->visualItemRect(pTable->item(nRow, 0));                    // 20261104 ZJH 那一行（视口坐标）
        const QPoint pt = pTable->viewport()->mapTo(pList, rc.center());                  // 20261104 ZJH 换成清单坐标（视口是清单的子孙：用 mapTo）
        QContextMenuEvent ev(QContextMenuEvent::Mouse, pt, pList->mapToGlobal(pt));       // 20261104 ZJH 右键事件
        QApplication::sendEvent(pList, &ev);                                              // 20261104 ZJH 菜单 exec 到关掉为止
    };
    QStringList lstMenu;   // 20261104 ZJH 菜单里的字
    inspectPopupLater([&lstMenu](QMenu* pMenu) {
        if (!pMenu) return;
        for (QAction* pAct : pMenu->actions()) {
            if (!pAct->isSeparator()) lstMenu << pAct->text();
        }
    });
    fnContext(nBlobRow);
    pump(100);
    const QString strMenu = lstMenu.join(QLatin1Char('|'));   // 20261104 ZJH 菜单字连成一串
    expect(strMenu.contains(QStringLiteral("只运行本节点")) && strMenu.contains(QStringLiteral("运行到此")) && strMenu.contains(QStringLiteral("停用本节点"))
               && strMenu.contains(QStringLiteral("上移")) && strMenu.contains(QStringLiteral("下移")) && strMenu.contains(QStringLiteral("重命名")) && strMenu.contains(QStringLiteral("删除")),
           "the right-click menu keeps run only / run to / disable / move up / move down / rename / delete", strMenu);
    choosePopupLater(QStringLiteral("停用本节点"));
    fnContext(s2RowOf(pList, strBlob));
    pump(300);
    const qv::FlowNode* pBlobNode = pEd->draftModel().flow().node(strBlob);   // 20261104 ZJH 草稿里的斑点
    expect(pBlobNode && !pBlobNode->bEnabled && !pList->row(s2RowOf(pList, strBlob)).bEnabled, "disable from the list menu disables the tool");
    // 20261104 ZJH ⑩ 切画布后生产 ⇄ 调机来回：看法不变（只是看法，用户选的留着）；再切回列表
    if (pBtnCanvas) pBtnCanvas->click();
    pump(100);
    AppMode::instance().setMode(AppMode::Mode::Run);
    pump(200);
    pRig->enterSetup();
    expect(pView->flowMode() == ToolFlowMode::Canvas && pScroll && pScroll->isVisible(), "the chosen view survives a run/setup round trip");
    if (pBtnList) pBtnList->click();
    pump(100);
    expect(pView->flowMode() == ToolFlowMode::List && pList->isVisible() && pList->rowCount() == nTools, "list again after the round trip");
    // 20261104 ZJH ⑪ 从工具库拖一个找圆落在卡尺那一行上（同画布上的拖放）：经过时卡尺下面画插入线，松手插在卡尺后面
    {
        const int nCalNow = s2RowOf(pList, strCal);                                      // 20261104 ZJH 卡尺此刻那一行
        QTableWidgetItem* pCalItem = pTable->item(nCalNow, 0);                           // 20261104 ZJH 那一格
        expect(pCalItem != nullptr, "the caliper row has an item");
        if (!pCalItem) return g_nFails;
        const QPoint ptDrop = pTable->visualItemRect(pCalItem).center();                 // 20261104 ZJH 落点（视口坐标）
        QMimeData mime;                                                                  // 20261104 ZJH 工具库的拖拽负载（同 ToolBox 拖出时那份）
        mime.setData(QLatin1String(FlowCanvas::kMimeToolType), QByteArrayLiteral("FindCircle"));
        QDragEnterEvent evEnter(ptDrop, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);   // 20261104 ZJH 拖进来
        QApplication::sendEvent(pTable->viewport(), &evEnter);
        expect(evEnter.isAccepted() && pList->dropIndicatorRow() == nCalNow, "a tool dragged over the caliper row is accepted with the insert line under it",
               QString::number(pList->dropIndicatorRow()));
        const QStringList lstNamesBefore = [pEd] {   // 20261104 ZJH 放之前的工具名
            QStringList lst;
            for (const qv::FlowNode& n : pEd->draftModel().flow().nodes) lst << n.strName;
            return lst;
        }();
        QDropEvent evDrop(QPointF(ptDrop), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);   // 20261104 ZJH 松手
        QApplication::sendEvent(pTable->viewport(), &evDrop);
        pump(300);
        QString strCircle;   // 20261104 ZJH 新插的找圆
        for (const qv::FlowNode& n : pEd->draftModel().flow().nodes) {
            if (!lstNamesBefore.contains(n.strName)) strCircle = n.strName;
        }
        const qv::Flow flowAfter = pEd->draftModel().flow();   // 20261104 ZJH 放之后的草稿
        expect(evDrop.isAccepted() && !strCircle.isEmpty() && flowAfter.node(strCircle) && flowAfter.node(strCircle)->strType == QStringLiteral("FindCircle")
                   && flowAfter.predecessors(strCircle) == QStringList({strCal}) && pList->dropIndicatorRow() == -1 && pList->rowCount() == nTools + 1,
               "dropping on the list inserts after that row's tool", flowAfter.predecessors(strCircle).join(QLatin1Char(',')));
    }
    s1bExpectMinSize(pRig, "the list in the tool flow keeps the window minimum within 1600x900");
    // 20261104 ZJH 设了 QUARTZ_SHOT_DIR 就把左栏（工位列表、工具流程清单、工具库常用签）抓一张（人看效果用，用例本身不依赖）
    const QString strShotDir = qEnvironmentVariable("QUARTZ_SHOT_DIR");
    if (!strShotDir.isEmpty()) {
        Theme::instance().apply(ThemeKind::Dark);   // 20261104 ZJH 套上全局样式表（子进程缺省没套，抓图要看真样子；设置已指到临时目录）
        pump(200);
        pEd->focusNode(kPlain, strCal);   // 20261104 ZJH 选中卡尺（看选中样子）
        pump(200);
        pView->grab().save(strShotDir + QStringLiteral("/s2-flowlist.png"));                  // 20261104 ZJH 工具流程区
        pEd->toolBoxWidget()->grab().save(strShotDir + QStringLiteral("/s2-toolbox.png"));     // 20261104 ZJH 工具库
    }
    if (g_nFails == 0) std::printf("PASS flowlist\n");
    return g_nFails;
}

// 20261104 ZJH S2 场景 quicktools（设计 §4 P1「工具库保留搜索与树，顶上加一排常用」，原型 leftCol 的 chips）：检测排法下工具库露一排常用签——
// 图像源 / 轮廓匹配 / 卡尺 / 找圆 / 斑点 / 判定 / 发送结果（按目录的类型名，顺序照设计）；点一下 = 双击树里那一项（发 toolActivated），编辑器插在选中工具后面、接进链里；
// 窄了换行（每个签都在条里、不撑最小宽）；装配排法不露；窗口最小尺寸不超台架窗口
int scenarioQuickTools() {
    auto* pRig = new AsmUiRig();   // 20261104 ZJH 故意不释放（_Exit 退出）
    expect(pRig->bOk, "rig built");
    if (!pRig->bOk) return 1;
    pRig->selectStation(kPlain);
    pRig->enterSetup();
    FlowEditController* pEd = pRig->pEditor.get();                         // 20261104 ZJH 真编辑器
    auto* pBox = qobject_cast<ToolBox*>(pEd->toolBoxWidget());             // 20261104 ZJH 工具库
    QWidget* pStrip = pBox ? pBox->quickToolStrip() : nullptr;             // 20261104 ZJH 常用签那一排
    expect(pBox && pStrip, "tool library and its quick tool strip exist");
    if (!pBox || !pStrip) return g_nFails;
    // 20261104 ZJH ① 检测排法：一排常用签露着，七个、顺序照设计
    const QStringList lstWant({QStringLiteral("ImageSource"), QStringLiteral("ShapeMatch"), QStringLiteral("Caliper"), QStringLiteral("FindCircle"),
                               QStringLiteral("Blob"), QStringLiteral("Judge"), QStringLiteral("SendResult")});   // 20261104 ZJH 设计里那七个（目录里的类型名）
    expect(pStrip->isVisible() && pBox->quickTools() == lstWant, "inspection layout shows the seven quick tools in order", pBox->quickTools().join(QLatin1Char(',')));
    for (const QString& strType : lstWant) {   // 20261104 ZJH 每个签写目录里的中文名、露着、在条里不被切掉
        QPushButton* pChip = pBox->quickToolButton(strType);
        expect(pChip && pChip->isVisible() && pChip->text().contains(ToolCatalog::info(strType).strDisplay) && pStrip->rect().contains(pChip->geometry()),
               "a quick tool chip shows the catalog name inside the strip", strType + QStringLiteral(" ") + (pChip ? pChip->text() : QString()));
    }
    // 20261104 ZJH ② 窄了换行：条按宽度报高（窄的更高）；不撑工具库的最小宽
    expect(pStrip->hasHeightForWidth() && pStrip->heightForWidth(140) > pStrip->heightForWidth(1200), "the strip wraps when narrow",
           QStringLiteral("%1 vs %2").arg(pStrip->heightForWidth(140)).arg(pStrip->heightForWidth(1200)));
    pBox->setQuickToolsShown(false);
    pump(50);
    const int nMinOff = pBox->minimumSizeHint().width();   // 20261104 ZJH 不露常用签时的最小宽
    pBox->setQuickToolsShown(true);
    pump(50);
    expect(pBox->minimumSizeHint().width() <= nMinOff, "the chips do not widen the tool library minimum",
           QStringLiteral("%1 vs %2").arg(pBox->minimumSizeHint().width()).arg(nMinOff));
    // 20261104 ZJH ③ 图像源 → 斑点；选中图像源，点「卡尺」：发 toolActivated（同双击树），插在图像源后面、接进链里（图像源 → 卡尺 → 斑点）
    QString strWhy;   // 20261104 ZJH 插工具的原因
    const QString strSrc = pEd->insertTool(QStringLiteral("ImageSource"), QStringLiteral("图像源"), QString(), &strWhy);   // 20261104 ZJH 图像源
    const QString strBlob = pEd->insertTool(QStringLiteral("Blob"), QStringLiteral("斑点"), strSrc, &strWhy);             // 20261104 ZJH 斑点
    pump(300);
    expect(!strSrc.isEmpty() && !strBlob.isEmpty(), "two tools inserted", strWhy);
    pEd->focusNode(kPlain, strSrc);
    pump(150);
    const QStringList lstBefore = [pEd] {   // 20261104 ZJH 点之前的工具名
        QStringList lst;
        for (const qv::FlowNode& n : pEd->draftModel().flow().nodes) lst << n.strName;
        return lst;
    }();
    QSignalSpy spyAct(pBox, &ToolBox::toolActivated);   // 20261104 ZJH 双击树那个信号
    QPushButton* pCalChip = pBox->quickToolButton(QStringLiteral("Caliper"));   // 20261104 ZJH 「卡尺」签
    if (pCalChip) pCalChip->click();                                           // 20261104 ZJH 与人点同一条路
    pump(300);
    expect(spyAct.count() == 1 && spyAct.value(0).value(0).toString() == QStringLiteral("Caliper"), "the chip emits toolActivated like a tree double-click",
           QString::number(spyAct.count()));
    QString strNew;   // 20261104 ZJH 新插的那个工具
    for (const qv::FlowNode& n : pEd->draftModel().flow().nodes) {
        if (!lstBefore.contains(n.strName)) strNew = n.strName;
    }
    const qv::Flow flowNow = pEd->draftModel().flow();   // 20261104 ZJH 此刻的草稿
    const qv::FlowNode* pNew = flowNow.node(strNew);
    expect(pNew && pNew->strType == QStringLiteral("Caliper") && flowNow.nodes.size() == lstBefore.size() + 1, "one caliper more in the flow", strNew);
    expect(flowNow.predecessors(strNew) == QStringList({strSrc}) && flowNow.predecessors(strBlob) == QStringList({strNew}),
           "inserted after the selected tool and spliced into the chain", flowNow.predecessors(strBlob).join(QLatin1Char(',')));
    s1bExpectMinSize(pRig, "the quick tool strip keeps the window minimum within 1600x900");
    // 20261104 ZJH ④ 装配排法不露常用签；切回检测工位又露
    pRig->selectStation(kAsm);
    pump(200);
    expect(!pStrip->isVisible() && !pBox->quickToolsShown(), "no quick tools on an assembly station");
    pRig->selectStation(kPlain);
    pump(200);
    expect(pStrip->isVisible() && pBox->quickToolsShown(), "quick tools back on the inspection station");
    if (g_nFails == 0) std::printf("PASS quicktools\n");
    return g_nFails;
}

int runAsmUiChild(int argc, char** argv) {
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
    QCoreApplication::setOrganizationName(QStringLiteral("QuartzAsmUiChildTest"));   // 20261010 ZJH 设置写到别处
    QCoreApplication::setApplicationName(QStringLiteral("QuartzAsmUiChildTest"));
    const QString strScenario = QString::fromLocal8Bit(argv[2]);
    const QString strRoot = QString::fromLocal8Bit(argv[3]);
    // 20261010 ZJH 设置一律写临时目录：运行窗口构造时按「启动态」切态、场景里切调机态会落盘（AppMode::setMode → app/mode），
    // 不隔离就读写用户真实的注册表（10-10 实测：用户存的是调机态，构造完就在调机态、编辑区还没接管）
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, strRoot + QStringLiteral("/settings"));
    AppSettings::setSettingsScope(QStringLiteral("QuartzAsmUiChildTest"), QStringLiteral("QuartzAsmUiChildTest"));
    Theme::setSettingsScope(QStringLiteral("QuartzAsmUiChildTest"), QStringLiteral("QuartzAsmUiChildTest"));
    quartz::foundation::Paths::setRoot(strRoot);
    // 20261010 ZJH Q1-14：日志接内存收集器、写临时目录（改表要记审计）
    g_pAudit = std::make_shared<AsmChildAuditSink>();
    quartz::foundation::Logger::instance().addSink(g_pAudit);
    quartz::foundation::LoggerConfig logCfg;
    logCfg.strDir = strRoot + QStringLiteral("/logs");
    quartz::foundation::Logger::instance().start(logCfg);
    PermGuard::instance().login(QStringLiteral("uichild"), Role::Engineer);
    int nRc = 91;
    if (strScenario == QStringLiteral("board")) nRc = scenarioBoard();
    else if (strScenario == QStringLiteral("switch")) nRc = scenarioSwitch();
    else if (strScenario == QStringLiteral("lock")) nRc = scenarioLock();
    else if (strScenario == QStringLiteral("table")) nRc = scenarioTable();
    else if (strScenario == QStringLiteral("tablemount")) nRc = scenarioTableMount();     // 20261014 ZJH Q10b-T6
    else if (strScenario == QStringLiteral("wizardmount")) nRc = scenarioWizardMount();   // 20261014 ZJH Q10b-T6
    else if (strScenario == QStringLiteral("inspector")) nRc = scenarioInspector();   // 20261011 ZJH Q2a-T8
    else if (strScenario == QStringLiteral("slot")) nRc = scenarioSlot();             // 20261011 ZJH Q2a-T11
    else if (strScenario == QStringLiteral("tablem10")) nRc = scenarioTableM10();     // 20261011 ZJH Q2a-T11（Q1 M10）
    else if (strScenario == QStringLiteral("layout2b")) nRc = scenarioLayout2b();     // 20261011 ZJH Q2b-T6
    else if (strScenario == QStringLiteral("sidecol")) nRc = scenarioSideColumn();    // 20261103 ZJH S1a 整页右栏
    else if (strScenario == QStringLiteral("sideparams")) nRc = scenarioSideParams(); // 20261104 ZJH P2a 右栏上块对所有工具露（说明、未标定、分组、图像源、群组）
    else if (strScenario == QStringLiteral("sideedit")) nRc = scenarioSideEdit();     // 20261104 ZJH P2a 右栏参数行改了就生效（撤销、钳位、依赖、开放、打字不打断）
    else if (strScenario == QStringLiteral("fieldcards")) nRc = scenarioFieldCards(); // 20261104 ZJH P2b 检测工位的工具页（全上卡、「+」退役、标题一句、读数、列表 / 画布）
    else if (strScenario == QStringLiteral("imageset")) nRc = scenarioImageSetBand(); // 20261103 ZJH S1a 图集带（20261104 ZJH P3a：收成图下一条可展开的带）
    else if (strScenario == QStringLiteral("srccards")) nRc = scenarioSourceCards();     // 20261104 ZJH P3a 图像源工具页卡片、灰掉的原因、右栏两组、触发 / 超时 / 来源一步撤销
    else if (strScenario == QStringLiteral("srcexposure")) nRc = scenarioSourceExposure();   // 20261104 ZJH P3a 卡片改曝光（滑条）、多相机下拉切换、右栏图像源读
    else if (strScenario == QStringLiteral("srchostfirst")) nRc = scenarioSourceHostFirst(); // 20261104 ZJH P3a 宿主先于编辑器销毁：再刷新图像源页不崩
    else if (strScenario == QStringLiteral("srcpathfirst")) nRc = scenarioSourcePathFirst(); // 20261104 ZJH P3 评审第 1 条：路径框打字没回车就点卡片——先交路径、卡片不翻倍、撤销次序对
    else if (strScenario == QStringLiteral("srcpathstation")) nRc = scenarioSourcePathStation();   // 20261104 ZJH P4 评审修复第 3 条：路径框打字没回车就被换走工位——交给原工位、补交不写错工位
    else if (strScenario == QStringLiteral("srctimeout")) nRc = scenarioSourceTimeout();     // 20261104 ZJH P3 评审第 2 条：等帧超时停手 0.3 s / 回车才交，连点只重装一次
    else if (strScenario == QStringLiteral("srclock")) nRc = scenarioSourceLock();           // 20261104 ZJH P3 评审第 3 条：来源 / 转灰度 / 相机锁住与没权限
    else if (strScenario == QStringLiteral("stepbar")) nRc = scenarioStepBar();         // 20261103 ZJH S1b 步骤条六步与顶栏检测模式
    else if (strScenario == QStringLiteral("steppages")) nRc = scenarioStepPages();     // 20261103 ZJH S1b 判定 / 输出 / 运行步骤页
    else if (strScenario == QStringLiteral("stepentries")) nRc = scenarioStepEntries(); // 20261103 ZJH S1b 工位列表菜单、工具库「添加工具…」
    else if (strScenario == QStringLiteral("stepcommit")) nRc = scenarioStepCommit();   // 20261104 ZJH P1 评审第 8 条：输入中点「判定」先交值再摆页
    else if (strScenario == QStringLiteral("flowlist")) nRc = scenarioFlowList();       // 20261104 ZJH S2 工具流程「列表 / 画布」
    else if (strScenario == QStringLiteral("quicktools")) nRc = scenarioQuickTools();   // 20261104 ZJH S2 工具库常用一排
    else if (strScenario == QStringLiteral("tplpage")) nRc = scenarioTplPage();       // 20261011 ZJH Q2c-T9
    else if (strScenario == QStringLiteral("tplentry")) nRc = scenarioTplEntry();     // 20261011 ZJH Q2c-T10
    else if (strScenario == QStringLiteral("tplcols")) nRc = scenarioTplCols();       // 20261104 ZJH P3b 模板就地中 6 / 右 3、模板区进整页右栏、画模板卡
    else if (strScenario == QStringLiteral("wavesplit")) nRc = scenarioWaveSplit();   // 20261104 ZJH P3c 卡尺波形与大图 1:2 分高
    else if (strScenario == QStringLiteral("tpltouch")) nRc = scenarioTplTouch();     // 20261021 ZJH Q16b-P3 模板页匹配取样
    else if (strScenario == QStringLiteral("protect")) nRc = scenarioProtect();       // 20261011 ZJH Q2c-T11
    else if (strScenario == QStringLiteral("sections")) nRc = scenarioSections();     // 20261011 ZJH Q2e-T2
    else if (strScenario == QStringLiteral("wizard")) nRc = scenarioWizard();         // 20261011 ZJH Q2e-T6
    else if (strScenario == QStringLiteral("aface")) nRc = scenarioAFace();           // 20261011 ZJH Q3-T5
    else if (strScenario == QStringLiteral("tplstatus")) nRc = scenarioTplStatus();   // 20261011 ZJH Q3-T5
    else if (strScenario == QStringLiteral("gridcams")) nRc = scenarioGridCams();     // 20261026 ZJH P2-e2 多相机工位每台一格
    else if (strScenario == QStringLiteral("gridasm")) nRc = scenarioGridAsm();       // 20261026 ZJH P2-e2b 装配按相机合格
    else if (strScenario == QStringLiteral("lineverdict")) nRc = scenarioLineVerdict();   // 20261026 ZJH P2-e1 单机整线条
    else if (strScenario == QStringLiteral("dashtpl")) nRc = scenarioDashTemplates();   // 20261015 ZJH Q12c-T3
    else if (strScenario == QStringLiteral("aface2")) nRc = scenarioAFace2();         // 20261011 ZJH Q3-T6
    else if (strScenario == QStringLiteral("wizarduvw")) nRc = scenarioWizardUvw();   // 20261011 ZJH Q4-T6
    else if (strScenario == QStringLiteral("wizardrobot")) nRc = scenarioWizardRobot();   // 20261012 ZJH Q9a-T1
    else if (strScenario == QStringLiteral("wizardrobotmotion")) nRc = scenarioWizardRobotMotion();   // 20261012 ZJH Q9a-T3
    else if (strScenario == QStringLiteral("wizardrobotreq")) nRc = scenarioWizardRobotReq();   // 20261012 ZJH Q9a-T4
    else if (strScenario == QStringLiteral("wizardio")) nRc = scenarioWizardIo();               // 20261018 ZJH Q13e-T5
    else if (strScenario == QStringLiteral("boardrobot")) nRc = scenarioBoardRobot();   // 20261012 ZJH Q9a-T4
    else if (strScenario == QStringLiteral("wizardrobotchan")) nRc = scenarioWizardRobotChan();   // 20261012 ZJH Q9a 评审 B-M1
    else if (strScenario == QStringLiteral("wizardcalibpoint")) nRc = scenarioWizardCalibPoint();   // 20261012 ZJH Q9b-T3
    else if (strScenario == QStringLiteral("tablecalib")) nRc = scenarioTableCalib();               // 20261012 ZJH Q9b-T3
    else if (strScenario == QStringLiteral("wizardpick")) nRc = scenarioWizardPick();               // 20261013 ZJH Q9c-T6
    else if (strScenario == QStringLiteral("wizardref")) nRc = scenarioWizardRef();                 // 20261026 ZJH P2-g3 / g4
    else if (strScenario == QStringLiteral("tableref")) nRc = scenarioTableRef();                   // 20261026 ZJH P2-g3
    else if (strScenario == QStringLiteral("inspref")) nRc = scenarioInspRef();                     // 20261102 ZJH 第 2 刀 P1（A8）
    else if (strScenario == QStringLiteral("tablecorner")) nRc = scenarioTableCorner();             // 20261027 ZJH A2-a2b
    else if (strScenario == QStringLiteral("boardpick")) nRc = scenarioBoardPick();                 // 20261013 ZJH Q9c-T6
    else if (strScenario == QStringLiteral("inspectorpick")) nRc = scenarioInspectorPick();         // 20261013 ZJH Q9c-T6
    else if (strScenario == QStringLiteral("dash4")) nRc = scenarioDash4();           // 20261012 ZJH Q4 评审 B-1
    else if (strScenario == QStringLiteral("previewwidth")) nRc = scenarioPreviewWidth();   // 20261012 ZJH Q5 评审 B-11
    else if (strScenario == QStringLiteral("precision")) nRc = scenarioPrecision();         // 20261012 ZJH Q6-T7
    else if (strScenario == QStringLiteral("machine")) nRc = scenarioMachine();             // 20261012 ZJH Q8-T5
    else if (strScenario == QStringLiteral("machineedit")) nRc = scenarioMachineEdit();     // 20261012 ZJH Q8 评审 B
    else if (strScenario == QStringLiteral("machineview")) nRc = scenarioMachineView();     // 20261012 ZJH Q8 评审 B
    else if (strScenario == QStringLiteral("acqimport")) nRc = scenarioAcqImport();         // 20261014 ZJH Q10c-T4
    else if (strScenario == QStringLiteral("deviceundo")) nRc = scenarioDeviceUndo();       // 20261025 ZJH P2-b3a
    else if (strScenario == QStringLiteral("tplundo")) nRc = scenarioTplUndo();             // 20261025 ZJH P2-b4b2
    else if (strScenario == QStringLiteral("tplnewbox")) nRc = scenarioTplNewBox();         // 20261102 ZJH P3-1 没训练的模板直接拖就能画
    else if (strScenario == QStringLiteral("nsundo")) nRc = scenarioNsUndo();               // 20261025 ZJH P2-b4c
    else if (strScenario == QStringLiteral("asmundo")) nRc = scenarioAsmUndo();             // 20261025 ZJH P2-b5a
    else if (strScenario == QStringLiteral("wizundo")) nRc = scenarioWizUndo();             // 20261025 ZJH P2-b5a
    else if (strScenario == QStringLiteral("varsundo")) nRc = scenarioVarsUndo();           // 20261025 ZJH P2-b5c
    else if (strScenario == QStringLiteral("wizardcyclic")) nRc = scenarioWizardCyclic();   // 20261014 ZJH Q11a-T5
    else if (strScenario == QStringLiteral("wizardplugin")) nRc = scenarioWizardPlugin();   // 20261014 ZJH Q11b-T4
    else if (strScenario == QStringLiteral("devicemotion")) nRc = scenarioDeviceMotion();   // 20261014 ZJH Q11b-T5
    else if (strScenario == QStringLiteral("devicecomm")) nRc = scenarioDeviceComm();       // 20261020 ZJH Q15b-P3
    else if (strScenario == QStringLiteral("commundo")) nRc = scenarioCommUndo();           // 20261025 ZJH P2-b3b
    else if (strScenario == QStringLiteral("linectl")) nRc = scenarioLineCtl();             // 20261015 ZJH Q13a-T5
    else if (strScenario == QStringLiteral("untrainedstart")) nRc = scenarioUntrainedStart();   // 20261102 ZJH P4-6 开线前检查没训练的模板工具
    else if (strScenario == QStringLiteral("recipes")) nRc = scenarioRecipes();             // 20261015 ZJH Q13b
    else if (strScenario == QStringLiteral("settings")) nRc = scenarioSettings();           // 20261027 ZJH P2-h2
    else if (strScenario == QStringLiteral("hostedpages")) nRc = scenarioHostedPages();     // 20261027 ZJH P2-h3
    else if (strScenario == QStringLiteral("setupgate")) nRc = scenarioSetupGate();         // 20261027 ZJH P2-h5
    else if (strScenario == QStringLiteral("exitstall")) nRc = scenarioExitStall();         // 20261026 ZJH 两段等待自测：打完结论不退
    else if (strScenario == QStringLiteral("runstall")) nRc = scenarioRunStall();           // 20261026 ZJH 两段等待自测：场景里卡住
    else if (strScenario == QStringLiteral("verdictthenmore")) nRc = scenarioVerdictThenMore();   // 20261026 ZJH 两段等待自测：撞名的行之后还有输出
    else if (strScenario == QStringLiteral("exitcode")) nRc = scenarioExitCode();           // 20261026 ZJH 收尾自测：非零退出码
    else if (strScenario == QStringLiteral("exitrace")) nRc = scenarioExitRace();           // 20261026 ZJH 收尾自测：放大 10-26 的卡死条件
    else if (strScenario == QStringLiteral("fitscreen")) nRc = scenarioFitScreen();         // 20261029 ZJH P3 终审修 F1：顶栏与窗口不出屏
    else if (strScenario == QStringLiteral("previewswitch")) nRc = scenarioPreviewSwitch();  // 20261029 ZJH 审核 S8：预览态切工位先还相机
    else if (strScenario == QStringLiteral("limitstation")) nRc = scenarioLimitStation();   // 20261029 ZJH 审核 S9：改限的工位在登录框之前钉住
    else if (strScenario == QStringLiteral("popoutfreeze")) nRc = scenarioPopOutFreeze();   // 20261029 ZJH 审核 A7-6：单帧态弹出不动主网格
    else if (strScenario == QStringLiteral("deviceio")) nRc = scenarioDeviceIo();           // 20261029 ZJH 审核 A7-4：IO 输出按钮的槽里不当场删右栏
    else if (strScenario == QStringLiteral("usermgr")) nRc = scenarioUserMgr();             // 20261029 ZJH 审核 A8-4/5/6：用户管理口令规矩、存盘失败还原、改自己
    else if (strScenario == QStringLiteral("loginfail")) nRc = scenarioLoginFail();         // 20261029 ZJH 审核 A8-7：登录失败记审计、连错递增延时
    else if (strScenario == QStringLiteral("spccompare")) nRc = scenarioSpcCompare();       // 20261029 ZJH 审核 P3b2：各穴对比表写明基线没有波动
    else std::printf("FAIL unknown scenario\n");
    quartz::test::uiChildFinish(nRc, argv[2]);   // 20261026 ZJH 打结论行、直接终止本进程（不走 std::_Exit，见 UiChildSupport.h）
}

// 20261026 ZJH 界面子进程的两段等待与收尾（UiChildSupport.h）：输出以结论行收尾才算打完
TEST_CASE("ui-child-exit verdict: the output counts as finished only when its last whole line is PASS or FAIL naming this scenario") {
    using quartz::test::uiChildEndsWithVerdict;
    CHECK(uiChildEndsWithVerdict("ok   a\r\nPASS inspector\r\n", "inspector"));          // 20261026 ZJH 管道里是 \r\n（CRT 文本模式）
    CHECK(uiChildEndsWithVerdict("PASS inspector\n", "inspector"));                      // 20261026 ZJH 只有一行、\n 结尾
    CHECK(uiChildEndsWithVerdict("ok   a\nFAIL inspector\n", "inspector"));              // 20261026 ZJH FAIL 也是结论
    CHECK(uiChildEndsWithVerdict("PASS inspectorpick\r\nPASS inspector\r\n", "inspector"));   // 20261026 ZJH 只看最后一行
    CHECK_FALSE(uiChildEndsWithVerdict("PASS inspectorpick\r\n", "inspector"));         // 20261026 ZJH 别的场景（名字带前缀）不算
    CHECK_FALSE(uiChildEndsWithVerdict("ok   x PASS inspector\r\n", "inspector"));      // 20261026 ZJH 不是整行不算
    CHECK_FALSE(uiChildEndsWithVerdict("FAIL inspector detail\r\n", "inspector"));      // 20261026 ZJH 带说明文字的失败行（expect）不算
    CHECK_FALSE(uiChildEndsWithVerdict("PASS inspector", "inspector"));                 // 20261026 ZJH 还没写到换行不算
    CHECK_FALSE(uiChildEndsWithVerdict("FAIL inspector\r\nok   next step\r\n", "inspector"));   // 20261026 ZJH 之后又有输出（expect 文案撞了场景名）不算
    CHECK_FALSE(uiChildEndsWithVerdict("", "inspector"));                               // 20261026 ZJH 空输出
    CHECK_FALSE(uiChildEndsWithVerdict("\r\n", "inspector"));                           // 20261026 ZJH 只有一个空行
}

// 20261026 ZJH 打出结论行之后退不出去：第二段（这里 1.5 s）到点报 -104、标 <exit-timeout>，不等第一段的上限；
// 耗时下限 = 宽限、上限 < 缺省宽限 10 s：证明传进去的宽限真的生效
TEST_CASE("ui-child-exit runner: a child that printed its verdict but cannot exit is reported as -104 after the grace, not as a scenario timeout") {
    QString strOut;          // 20261026 ZJH 子进程输出
    QElapsedTimer tWait;     // 20261026 ZJH 父进程等了多久
    tWait.start();
    const int nRc = quartz::test::runUiChildProcess(QStringLiteral("--asm-ui-child"), QStringLiteral("exitstall"), &strOut, 60000, 1500);
    const qint64 nWaitMs = tWait.elapsed();   // 20261026 ZJH 实际等了多久
    INFO(strOut.toStdString());
    INFO("waited ms = " << nWaitMs);
    CHECK(nRc == quartz::test::kUiChildExitTimeout);
    CHECK(strOut.contains(QStringLiteral("PASS exitstall")));
    CHECK(strOut.endsWith(QStringLiteral("<exit-timeout>")));
    CHECK(nWaitMs >= 1500);                                      // 20261026 ZJH 宽限等满了才杀
    CHECK(nWaitMs < quartz::test::kUiChildExitGraceMs - 500);    // 20261026 ZJH 没按缺省 10 s 等（启动 + 1.5 s 宽限远小于它）
}

// 20261026 ZJH 一行与结论行一模一样的输出之后场景还在跑、总时长超过宽限（每段间隔在宽限内）：不算打完，等真正的结论行、正常收尾
TEST_CASE("ui-child-exit runner: a verdict-looking line followed by more output does not start the exit grace") {
    QString strOut;          // 20261026 ZJH 子进程输出
    const int nRc = quartz::test::runUiChildProcess(QStringLiteral("--asm-ui-child"), QStringLiteral("verdictthenmore"), &strOut, 60000, 1500);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);                                                        // 20261026 ZJH 不是 -104
    CHECK(strOut.contains(QStringLiteral("ok   more work 5")));            // 20261026 ZJH 撞名那行之后的输出都收到了
    CHECK(strOut.contains(QStringLiteral("PASS verdictthenmore")));        // 20261026 ZJH 真正的结论行
}

// 20261026 ZJH 场景里卡住、一直没打结论行：第一段（这里 6 s，含子进程启动）到点报 -102、标 <timeout>
TEST_CASE("ui-child-exit runner: a child stuck inside its scenario is reported as -102 at the run limit") {
    QString strOut;          // 20261026 ZJH 子进程输出
    const int nRc = quartz::test::runUiChildProcess(QStringLiteral("--asm-ui-child"), QStringLiteral("runstall"), &strOut, 6000, 1500);
    INFO(strOut.toStdString());
    CHECK(nRc == quartz::test::kUiChildRunTimeout);
    CHECK(strOut.contains(QStringLiteral("ok   started")));   // 20261026 ZJH 卡住之前的输出收到了
    CHECK(strOut.endsWith(QStringLiteral("<timeout>")));
    CHECK_FALSE(strOut.contains(QStringLiteral("<exit-timeout>")));
}

// 20261026 ZJH 终止本进程之后：结论行在管道里照样读得到，退出码原样交到父进程（正常退出，不算崩）
TEST_CASE("ui-child-exit: after terminating itself the child still delivers its verdict line and exit code") {
    QString strOut;          // 20261026 ZJH 子进程输出
    const int nRc = quartz::test::runUiChildProcess(QStringLiteral("--asm-ui-child"), QStringLiteral("exitcode"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 3);
    CHECK(strOut.contains(QStringLiteral("ok   about to fail with 3")));
    CHECK(strOut.contains(QStringLiteral("FAIL exitcode")));
}

// 20261026 ZJH 放大竞态的场景跑一次冒烟：15 个 1 ms 精确定时器 + 刚登记的动画照样按时退干净（打红对照的办法见 scenarioExitRace 的注释）
TEST_CASE("ui-child-exit: the race-amplifying scenario exits cleanly within the grace") {
    QString strOut;          // 20261026 ZJH 子进程输出
    const int nRc = quartz::test::runUiChildProcess(QStringLiteral("--asm-ui-child"), QStringLiteral("exitrace"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS exitrace")));
}

TEST_CASE("Q1-13 调机态选中装配工位：图像格与画布格换成阶段板与工步追踪；点卡片选中节点、属性面板显示它；按全流程忙时按钮灰、追踪出一条且时间轴条数对、卡片与最近结果跟上") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("board"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS board")));
}

TEST_CASE("Q1-13 调机态在装配工位与普通工位之间切换：阶段板与画布按工位换，回生产态阶段板下屏") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("switch"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS switch")));
}

TEST_CASE("Q1-14 拍照位置表：随动能选（Q10b 起）；换相机停手即生效（方案的表、主干、审计跟上）；不合法不应用并说原因；改回一致不重复应用；1–16 行边界按钮灰") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("table"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS table")));
}

TEST_CASE("Q1-13 装配工位主干锁定：流程清单删除 / 移动 / 停用都不改方案，编辑器顶栏说明原因") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("lock"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS lock")));
}

TEST_CASE("Q17-P4 (was Q2a-T8) inspector: lives in the workspace side panel; a card opens the node workspace (assembly mode, position images pinned, card summary, back to the board); keys in Chinese; replay diffs; assembly warnings (M2); queued mouse activation (M8)") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("inspector"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS inspector")));
}

TEST_CASE("Q2a-T11 阶段板卡槽区：阶段 1 / 4 有「＋」；挂二维码（缺省对象1、影响回复）→ 位置工位多节点、提示写明输入图与跟随、审计；挂斑点（只记录）→ 记录工位；改挂法；位置工位记录里判 NG → 卡片写 NG；忙时摘不掉；摘要再点一次") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("slot"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS slot")));
}

TEST_CASE("Q2a-T11 拍照位置表（Q1 M10）：中枢忙被拒后改动留着、动作结束后自己生效；删行要再点一次确认（3 秒不点作废、换行重新待确认）") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tablem10"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tablem10")));
}

TEST_CASE("Q17-P3 (was Q2b-T6) inspection setup layout: tool flow and library on the left, editor bar and workspace span the rest with no steps, big verdict or right column; the verdict chip mirrors; image set and limits sit in tool flow pages; run/setup round trips do not stack; Q17-P4 assembly layout round trip") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("layout2b"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

// 20261103 ZJH S1a：整页右栏（上块随选中露 / 藏、下块最近一次 + 说明栏、装配排法收回）
TEST_CASE("S1a side column: params block follows the selection (image source cameras live there), recent runs list one row per tool plus the station verdict and select on click, the workspace side panel moves over and back on assembly stations") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("sidecol"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS sidecol")));   // 20261104 ZJH P1 评审第 9 条：结论行（同其余场景的写法）
}

// 20261104 ZJH P2a：右栏上块对所有工具露——没选工具「还没选工具」、工具说明与未标定提示选中就看得见（快速信息页不重复）、判定 / 专家分组、现场档不进、
// 图像源相机区仍在上块、群组「群组没有参数」、上块最多约 60%、窗口最小尺寸不超过 1600×900
TEST_CASE("P2a side params: the upper block shows for every tool (no tool = 还没选工具), the tool hint and the uncalibrated hint show on selection without turning pages and are not repeated in quick info, judge / expert groups without field-tier rows, image source cameras stay in the upper block, a group has no parameters, window minimum within 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("sideparams"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS sideparams")));
}

// 20261104 ZJH P2a：右栏参数行改了就生效——写进方案一步撤销、撤回去跟着、被钳顶栏说、下拉 / 开关同一条路、改上游依赖行露藏、右键开放 / 取消开放、打字不被刷新打断、换工具跟着
TEST_CASE("P2a side edit: a side row edit is written at once as one undo step and undo follows in place, a clamp is reported in the bar, choices and switches go the same way, an upstream card change shows / hides dependent rows, expose / unexpose from the row menu, a box being typed in is not refreshed until Return, switching tools follows") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("sideedit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS sideedit")));
}

// 20261104 ZJH P2b：检测工位的工具页——卡片 = 输入图卡 + 现场档全部、判定 / 专家不上卡、依赖当场重算、「+」不露（新入口：卡片 / 读数右键）、标题一句、读数带单位、
// 列表 / 画布管连接部件、步骤页开着右栏写一句、装配节点工作区照旧、窗口最小尺寸不超过 1600×900
TEST_CASE("P2b field cards: on the inspection station every shown field-tier param is a card behind the input image card (judge / expert are not), dependencies apply at once, the + buttons are gone and their actions live in the card / readout menus, the title says where the input comes from, readouts show units, wiring shows only in canvas view, step pages blank the side params, the assembly node workspace keeps the old look, window minimum within 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("fieldcards"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS fieldcards")));
}

// 20261103 ZJH S1b：步骤条六步、状态随流程与简报变、当前步跟选中、点一步选中那一类工具；顶栏检测模式五样藏、装配工位回来
TEST_CASE("S1b step bar: six steps lead the editor bar, states follow the flow and the last run (yellow names the failing tool), the current step follows the selection, clicking a tool step selects that kind of tool; inspection mode hides the five bar items and the assembly station brings them back; a single tool flow page; window minimum within 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("stepbar"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS stepbar")));
}

// 20261103 ZJH S1b：判定 / 输出 / 运行步骤页摆进中间那一格、工作区藏；运行页两颗按钮走原路；选工具换回工作区
TEST_CASE("S1b step pages: judge / output / run take the middle cell (1,3,7,7) with the workspace hidden, holding the limit sheet, recipe params and results, and a five-row checklist whose trial and precision buttons go the editor bar's way; pages survive sub pages and run/setup round trips without stacking; clicking a tool or a recent-runs row swaps the workspace back; locate without tools opens the library; assembly stations show no step page") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("steppages"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS steppages")));
}

// 20261103 ZJH S1b：工位列表「加工位 ▾」菜单与工具库标题条「添加工具…」走原来那几条路
TEST_CASE("S1b entries: the station list add menu offers add inspection station (the add station dialog) and new assembly station (the wizard page, same rules as the old bar entry, which stays on assembly stations); the tool library header add tool goes the editor bar's way to the tool picker") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("stepentries"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS stepentries")));
}

// 20261104 ZJH P1 评审第 8 条：工作区数值框正在输入时点「判定」——先交值（进方案、可撤销）再摆判定页，不崩，中间那一格只有一项
TEST_CASE("S1b step commit: clicking judge while a workspace number box is being typed in commits the value as one undo step before the judge page takes the middle cell, which then holds exactly one item") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("stepcommit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS stepcommit")));
}

// 20261104 ZJH S2：工具流程区缺省列表、两段切画布、选中双向同步、双击 / 右键照旧
TEST_CASE("S2 flow list: the tool flow area defaults to the list (one row per tool, branch rows indented with a link line) under a list / canvas header switch that is no undo step and writes no setting; a list click selects the tool everywhere (canvas box, recent runs row, step bar) and swaps a step page back; canvas selection moves the list row; double-click goes the canvas way; the right-click menu is intact; a tool dropped from the library on a row inserts after it; window minimum within 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("flowlist"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS flowlist")));
}

// 20261104 ZJH S2：工具库常用一排（检测排法露、装配排法藏；点一下 = 双击树那一项）
TEST_CASE("S2 quick tools: the inspection layout shows seven quick tool chips above the library (catalog names, wrapping when narrow without widening the minimum); a chip inserts after the selected tool and splices into the chain like a tree double-click; hidden on assembly stations; window minimum within 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("quicktools"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS quicktools")));
}

// 20261103 ZJH S1a：图集带随选中图像源露 / 藏、工作区格子跟着变（20261104 ZJH P3a：收成图下一条、展开才让两行）
TEST_CASE("P3a image set strip: selecting the image source shows one strip under the image (count, folder, expand) with the workspace at 1,3,7,7; expanding puts the band at 6,3,2,7 and the workspace at 1,3,5,7, collapsing gives the rows back; no undo step; other tools and the assembly station hide it; round trips do not stack") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("imageset"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS imageset")));   // 20261104 ZJH P1 评审第 9 条：结论行（同其余场景的写法）
}

// 20261104 ZJH P3a：图像源工具页（设计 2026-11-03-quartz-field-layout-design §4 P3「图像源」）
TEST_CASE("P3a source cards: selecting the image source puts its cards above the image (source / camera / exposure / gain / trigger / gray / pixel) instead of the generic row and not in the side column; side rows frame index, frame timeout and camera; trigger, timeout and source each one undo step; a folder source greys the camera cards with a reason and shows the path card and frame rate; window minimum within 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srccards"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srccards")));
}

TEST_CASE("P3a source exposure: dragging the exposure slider waits for the pause, then the camera and the solution take it as one undo step (undo sends the old value back); the camera card switches the exposure / gain to the second camera; the side row picks which camera the source reads with undo") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srcexposure"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srcexposure")));
}

TEST_CASE("P3a source page guards: when the run window goes before the editor, the source note, cards and tool flow go with it, the editor's guarded pointers are empty and refreshing the source page does not crash") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srchostfirst"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srchostfirst")));
}

// 20261104 ZJH P3 评审第 1 条
TEST_CASE("P3fix source path first: a typed but uncommitted path is committed before a source / trigger / gray / camera click — the cards are built once, both writes land, and undo takes the action back before the path") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srcpathfirst"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srcpathfirst")));
}

// 20261104 ZJH 调机界面重排 P4 评审修复第 3 条
TEST_CASE("P4fix source path station: a typed but uncommitted path goes to its own station when the station is switched without a focus change, never into the same-named image source of the new station; a deferred commit that comes due on another station is dropped") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srcpathstation"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srcpathstation")));
}

// 20261104 ZJH P3 评审第 2 条
TEST_CASE("P3fix source timeout: five arrow clicks on the frame timeout row commit once after the pause (one reload, one undo step); Enter commits at once") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srctimeout"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srctimeout")));
}

// 20261104 ZJH P3 评审第 3 条
TEST_CASE("P3fix source lock: locked source / gray params grey their cards with the reason; a locked camera greys the new-camera choice and the editor refuses it; a refused click goes back to the model; no permission greys the cards") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("srclock"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS srclock")));
}

TEST_CASE("Q2c-T9 调机态第二页「模板制作」：顶栏两段取代「模板设置」；整块占满、工作台藏起；清单分组；选条目有图；换当前帧图跟着变；拖框进草稿；训练出 v2 线上与撤回键；回工作台原样；子页跨生产态保持") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tplpage"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tplpage")));
}

TEST_CASE("Q2c-T10 训练统一入口：工作台的训练 / 编辑掩模 / 编辑负区域与没训练卡片双击都转到模板制作页那一条、按下对应工具；多模板选平键那份；框选条不再列模型区域；差分比对也转") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tplentry"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tplentry")));
}

TEST_CASE("P3b template in place: the middle cell narrows to 6 columns and the side column widens to 3, the template side moves into the side column over the param panel (no duplicated keys), names are one line in one fixed width with the auto ticks in their own column, the draw card holds all seven drawing buttons; tool panel, step page, full page and production hand the side back; caliper is 7 / 2; both widths fit 1600x900") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tplcols"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tplcols")));
}

// 20261104 ZJH P3c（设计 §4 P3「卡尺」）：真运行画面里的波形分高
TEST_CASE("P3c caliper waveform split in the real window: a third of the image area when the window is tall, at least 200 px with the image at least 160 px at 1600x900, the window minimum within 1600x900, the assembly layout keeps the old look") {
    QString strOut;   // 20261104 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("wavesplit"), &strOut);   // 20261104 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261104 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261104 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS wavesplit")));   // 20261104 ZJH 结论行
}

TEST_CASE("Q16b-P3 template page touch: hovering a part previews the model box, a click puts it into the draft and ends touch, ctrl-click is the same, the mask tool ends touch") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tpltouch"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tpltouch")));
}

TEST_CASE("Q2c-T11 方案保护：受保护方案点「调机」问口令——错了留在生产态、对了进调机态且本会话不再问；换人退回生产态要重输；锁着停在调机态时接上闸退回；生产态开模板设置要口令；审计不记口令") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("protect"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS protect")));
}

TEST_CASE("Q2e-T2 阶段板：关掉闭环段后「全流程」灰并说原因（指路「计算」）、没有闭环卡片、计算照样能按；关掉复检段后「复检」灰") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("sections"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS sections")));
}

TEST_CASE("Q2e-T6 调机态第三页「新建装配工位」（含评审修正：没变不重装、忙时留着自己生效且阶段板按方案摆、表格不重摆、标定与试跑走完等待回路、长名省略）：入口（编辑器顶栏工位下拉旁）只在调机态露、点了进向导页（顶栏两段都不按下）；第 1 步两点四个位置 → 生成（方案里有装配工位、主干与位置工位，入口改成接着做）；第 2 步关闭环停手生效（方案与阶段板跟上、「全流程」灰并说原因）；第 3 步没启动时「全部开始」灰；第 4 步一键调优可用、按了调钩子出汇总（Q5）、试跑与完成灰、「去训练 Mark」跳模板制作页选中这一条；入口接着第 4 步；页内两下删除；回工作台、窗口不被撑宽") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizard"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizard")));
}

TEST_CASE("Q3-T5 生产 A 面（一）：方案有装配工位自动换装配出厂、看板上屏；网格只摆有图的格；看板跟随；金标巡检 / 精度体检接上（Q6）；单次触发后判定 / 引导量 / 运动输出 / 残差 / 最近触发跟上；双击最近触发跳 B 面那一轮并记审计；窗口不撑宽") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("aface"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q6-T7 precision page in the run window: A-face patrol in place, diag jumps to setup page 4, nine steps, N/A greyed, pure vision, report, width") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("precision"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS precision")));
}

TEST_CASE("Q3-T5 模板状态面板：纯检测出厂右下是模板状态；连续 3 件没找到整行标红并写明、一件找到清掉；双击发改模板意图") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tplstatus"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q12c-T3 dashboard template rows: not connected until the snapshot source is set; background rows filtered to the station; a failed backtest shows after a refresh; a slow read keeps the old rows and the UI thread free; three misses repaint; width") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("dashtpl"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q3-T6 现场改模板：位置工位格有「改模板」、没有模板的格没有；点了精简态盖住左边、右栏看板还在、清单只此工位、来源固定当前帧、只留模型框、训练按钮改字、记审计；收起回去；切调机自动收起；窗口不撑宽") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("aface2"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("Q4-T6 向导第 1 步选运控平台：点 UVW 参数区露、轴向按钮藏；换构型连接点回缺省、改连接点；生成后方案里是 UVW、逻辑轴向 +1；回第 1 步换 θXY 第三根轴向叫 θ、停手生效；机械手灰；窗口不撑宽") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizarduvw"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizarduvw")));
}

TEST_CASE("Q4R-B1 看板控件按实轴根数摆运动输出：四轴 UVW 四行（第 4 行 Y2）、XYθ 三行") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("dash4"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS dash4")));
}

TEST_CASE("Q5R-B11 检测工位调机态预览条最宽的两种标题行（本地结果态切换器 + 取样 / 调优；同时框 rect2 的数值框与完成 / 取消）不把运行画面中央撑过 1600") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("previewwidth"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS previewwidth")));
}

// 20261012 ZJH Q9a-T1 向导选机械手建工位；机台页按平台参数画工作范围、那一栏灰掉
TEST_CASE("Q9a-T1 wizard robot: robot platform box and Rz sign button; base and range typed go into the created station (ROBOT, logical signs +1); its machine page draws the stage range and greys the robot section") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardrobot"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardrobot")));
}

// 20261012 ZJH Q9a-T3 向导的机械手运动输出
TEST_CASE("Q9a-T3 wizard robot motion: greyed on XYθ; on the robot platform the channel list is the text channels and the protocol box shows; template and polling go into the draft and survive a switch to PLC; the created station carries them; back to XYθ turns the output to sim") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardrobotmotion"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardrobotmotion")));
}

// 20261012 ZJH Q9a-T4 向导的触发「机器人请求」；阶段板「机器人」按钮
TEST_CASE("Q9a-T4 wizard robot request: trigger channels are the text channels with a note; the robot motion avoids the request channel and sharing it blocks step 1; switching to PLC hides the note; the created station keeps both channels") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardrobotreq"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardrobotreq")));
}

// 20261018 ZJH Q13e-T5 向导的触发「数字 I/O」
TEST_CASE("Q13e-T5 wizard digital I/O: the channel combo lists the IO devices, the line row shows with defaults, a whole-row edit goes into the draft and a clash is refused; manual hides it; the window does not widen; the created station has the io section") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardio"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardio")));
}

TEST_CASE("Q9a-T4 board robot button: greyed with a reason without a robot link; lit with the link text as tooltip, and a click writes it into the hint line") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("boardrobot"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS boardrobot")));
}

// 20261012 ZJH Q9a 评审 B-M1：运动通道按种类记
TEST_CASE("Q9a review wizard robot channels: the robot motion channel survives a detour through PLC; the request channel hook checks the current source") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardrobotchan"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardrobotchan")));
}

TEST_CASE("Q8-T5 machine page: board switches to the machine schematic (2 fields of view, 4 marks, 2 baselines); wheel zoom keeps the point under the cursor, drag pans, double click fits; DXF import draws the outline and is audited; robot range on / bad range refused; window width unchanged") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("machine"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS machine")));
}

// 20261012 ZJH Q8 评审 B：机台页设置栏走真控件的细节（节流、灰显、忙光标、取消跟随预填、只写改动项、焦点与轮询、被拒回读、滚轮守卫、换工位）
TEST_CASE("Q8R-B machine settings: poll throttled to once a second; placement greyed until a DXF is imported; busy cursor restored; unfollow prefills the target centroid so the outline stays; only the edited field is written; a focused committed box follows the solution while typed text survives the poll; a refused edit reverts the focused box and shows in the hint row; the wheel does not change unfocused boxes; switching station clears old texts and refetches at once") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("machineedit"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS machineedit")));
}

// 20261012 ZJH Q8 评审 B：示意视图单独测（适配缓存、缩放夹住不跳、外形去重、手抖不算拖）
TEST_CASE("Q8R-B machine view: fit cache follows scene and size; zoom clamps without jumping when already outside the limits; outline points deduplicated per half pixel keeping each last point; click or double-click jitter does not pan; a drag pans by the whole delta") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("machineview"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS machineview")));
}

// 20261012 ZJH Q9b-T3 向导：第 1 步选标定点（点号框灰、0）；第 3 步只拍目标的相机用标定点能标、基准位编辑区与读当前写进草稿与方案
TEST_CASE("Q9b-T3 wizard calib point: role combo has the calib point (point box greyed at 0, back to 1 for object); step 3 marks a target-only camera with a calib point as calibratable; the base editor and read-pose write the base into the draft and the solution") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardcalibpoint"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardcalibpoint")));
}

// 20261012 ZJH Q9b-T3 阶段板下方位置表：标定点一行点号固定 0、摘要不算点、补行不把它当对象
TEST_CASE("Q9b-T3 position table calib point: point box greyed at 0, applied as calib, summary point count ignores it, adding a row after it gives the next point's target") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tablecalib"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tablecalib")));
}

// 20261013 ZJH Q9c-T6 向导：模板芯片的组合规则、拾取叠加的料行、第 4 步记抓取位与拾取示教、只拾取试跑发「拾取」
TEST_CASE("Q9c-T6 wizard pick: template chips (guide / place exclusive, last core sticks, pick stacks with a part row, pick-only parks target / object and greys recheck), step 4 record-grip and teach, pick-only trial fires pick") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardpick"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardpick")));
}

// 20261013 ZJH Q9c-T6 阶段板的拾取行与位置表的料
TEST_CASE("Q9c-T6 board pick: pick row and template note, record grip then teach then pick (pick pose = taught grip), card lines, part row in the position table") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("boardpick"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS boardpick")));
}

// 20261013 ZJH Q9c-T6 检查器的示教槽表与清这一槽
TEST_CASE("Q9c-T6 inspector pick: slot table (one row, four with slots), untaught slot greyed, clear needs two clicks on the same slot and is audited") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("inspectorpick"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS inspectorpick")));
}

// 20261014 ZJH Q10b-T6 装配页位置表的安装方式按相机联动、应用进方案
TEST_CASE("Q10b-T6 position table mount: all three selectable; one row changes every row of its camera; applied into the solution; a row moved to another camera takes that camera's mount") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tablemount"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tablemount")));
}

// 20261014 ZJH Q10b-T6 向导第 1 步的「安装」列
TEST_CASE("Q10b-T6 wizard mount column: no station-level mount buttons; a row's mount carries to the camera's other rows; a moved row takes its new camera's mount; window width unchanged") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardmount"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardmount")));
}

// 20261014 ZJH Q10c-T4 设备窗口「采集序列」页
TEST_CASE("Q10c-T4 device window acquisition page: lists sequences with their state; imports a .seq by file name; same name needs consent; broken JSON named and the solution untouched") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("acqimport"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS acqimport")));
}

// 20261025 ZJH P2-b3b 通讯页改的进撤销栈
TEST_CASE("P2-b3b comm page undo: add / rename / remove each undo and redo (same number back, disk follows), a pending edit is flushed first, a removed running instance comes back running, run mode is not recorded") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("commundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS commundo")));
}

// 20261025 ZJH P2-b3a 设备窗口改的进撤销栈
TEST_CASE("P2-b3a device window undo: a live camera parameter undo sends the old value (no reassemble), quick edits merge, structural parameters snapshot, pending edits are flushed first, station table / added camera / imported sequence undo, run mode is not recorded") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("deviceundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS deviceundo")));
}

// 20261025 ZJH P2-b5c 引擎变量与标定进撤销栈
TEST_CASE("P2-b5c engine vars and calibration undo through the run window: an offset edit is one step, run mode records nothing, a calibration is one step once it completes and undo puts the calibration file back") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("varsundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS varsundo")));
}

// 20261025 ZJH P2-b5a 装配进撤销栈
TEST_CASE("P2-b5a assembly undo: a position table edit is one step (undo while it is pending applies it first), machine settings are one step, run mode records nothing") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("asmundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS asmundo")));
}

TEST_CASE("P2-b5a wizard undo: create is one step, a settings change is one step, undo while the draft is pending applies it first, undo of create removes the station and redo brings it back") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizundo")));
}

// 20261025 ZJH P2-b4c 老节点设置窗口开窗到关窗一步
TEST_CASE("P2-b4c node setup window undo: open to close is one step with the overwritten reference image, undo is refused while it is open, its own writes are acknowledged, an untouched open records nothing, a step recorded elsewhere meanwhile drops the window's step") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("nsundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS nsundo")));
}

// 20261025 ZJH P2-b4b2 模板页上的撤销
TEST_CASE("P2-b4b2 template page undo: a drawn box is one step and undo moves the handles back; undo while redrawing only leaves the drawing mode; in the mask session undo takes back a stroke and never touches the stack, finishing the mask is one step") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tplundo"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tplundo")));
}

// 20261102 ZJH P3-1（用户 11-01 现场走查第 6 条）：没训练的模板选中后直接拖就能画
TEST_CASE("P3-1 template page: an untrained entry with the default model box starts in the drag-a-box mode, undo is not swallowed, a trained entry keeps its handles") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("tplnewbox"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS tplnewbox")));   // 20261102 ZJH 结论行
}

TEST_CASE("Q11a-T5 wizard cyclic motion: word channels only, the map box shows defaults, edits go into the draft, overlap blocks step 1, the map survives switching, generation and a later edit reach the solution") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardcyclic"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardcyclic")));
}

TEST_CASE("Q11b-T4 wizard plugin motion: the channel box lists the motion devices, the note names the device and the axis map, a device change reaches the draft, the device survives switching and generation reaches the solution") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardplugin"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardplugin")));
}

// 20261014 ZJH Q11b-T5 设备窗口「运动」页
TEST_CASE("Q11b-T5 device window motion page: lists the devices with axis names, positions and per-axis state; jog runs without blocking and greys the other jogs; halt during a jog stops it and holds the device until released; unreadable and reset-less devices are shown honestly; an operator can halt but not jog, reset or release; a vanished device collapses the panel") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("devicemotion"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS devicemotion")));
}

// 20261015 ZJH Q13a-T5 产线运行时接上运行画面：不受控直接启停；受 PLC 控制时按钮灰、chip 带「PLC」；进调机问接管（取消留在生产态）、
// 回生产态自动交还；手动接管注销后自动交还；启动失败进出错、按钮「复位」；接管后缀不撑宽窗口
TEST_CASE("Q13a-T5 run window and line runtime: top bar start/stop, remote control greys it, entering setup asks to take over, leaving setup and logging out release, error offers reset, the suffix does not widen the window") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("linectl"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS linectl")));
}

// 20261102 ZJH P4-6（用户 11-01 现场走查第 7 条）：没训练的模板工具开线前先问（缺省取消）；PLC 的启动不问只记 WARN；训好不问
TEST_CASE("P4-6 start with untrained template tools: the top bar start asks first (start anyway / cancel, cancel by default and on Esc), a PLC start runs and logs one warning, all trained starts without asking") {
    QString strOut;   // 20261102 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("untrainedstart"), &strOut);   // 20261102 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261102 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261102 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS untrainedstart")));   // 20261102 ZJH 结论行
}

// 20261015 ZJH Q13b 场景 recipes：远程换型后配方下拉跟着变
TEST_CASE("Q13b run window recipes: the recipe combo lists number and name, follows a switch the window did not start and selects nothing for a solution outside the catalog; the recipe manager marks the default") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("recipes"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS recipes")));
}

TEST_CASE("P2-h2 system settings page: opens in both modes over the panel area, applies each change at once, confirms from the page, users and logs inside, at most two window levels") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("settings"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS settings")));
}

TEST_CASE("P2-h3 device window hosted as a setup page: the top bar entry switches pages, leaving flushes, no own undo shortcuts, production mode and a role change leave, at most two window levels") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("hostedpages"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS hostedpages")));
}

TEST_CASE("P2-h5 setup gate: one box asks login, weak password change, solution password and take-over as needed, at most two window levels") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("setupgate"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS setupgate")));
}

// 20261020 ZJH Q15b-P3 设备窗口「通讯」页
TEST_CASE("Q15b-P3 device window comm page: built-ins, adding an instance with grouped params, live edits that save at once when stopped and after a pause when running, warnings apply and errors do not, control warning, start and stop record boot, read-only for operators, remove") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("devicecomm"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS devicecomm")));
}

TEST_CASE("P2-e1 line verdict bar: hidden with fewer than two participants (a verdict does not show it), waits for the first part with two, writes the verdict sentence in NG / OK colours, an older verdict arriving late does not move the totals back, a long sentence does not widen the window, a new segment clears it and drops the previous segment's verdicts, hidden when the master's link strip shows (also after the bar)") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("lineverdict"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("P2-e2 production grid cameras: a two-camera station gets a tile per camera drawing its own frame; clicking a camera tile selects its station with the frame on that tile; an unchanged plan keeps the tiles; a camera added on reassembly gets a tile and the latest record is redrawn") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("gridcams"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("P2-e2b production grid assembly: four positions on two cameras give one tile per camera keyed by its first position; the title lists the positions until a frame arrives, then names this frame's position and mark; clicking the tile selects that position station; selecting a position puts the frame on its camera's tile") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("gridasm"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
}

TEST_CASE("P2-g3 wizard feed preset and reference: feed chip gives one target+object row with loop / recheck off; look-at reaches the solution; step 4 sets the reference from the image centre or typed values through the hook; step 5 trial gate names a missing reference") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("wizardref"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS wizardref")));
}

TEST_CASE("k2-P1 (A8) inspector object-capture page sets the target+object reference without the wizard: shown only there, greyed until assembled or while busy, image centre / typed numbers written on leave with no fill-in button, same numbers not rewritten, idle 0.8 s commits, card line names the missing reference") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("inspref"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS inspref")));
}

TEST_CASE("P2-g3 position table target+object: the role takes the first free point and greys target-from; a target row shoots every time; the look-at reaches the solution, follows a camera move when empty, and two cameras on one mark are pointed out") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tableref"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tableref")));
}

TEST_CASE("A2-a2b position table locator: the locator column switches a row to find corner, the solution's position station gets a FindCorner locating node, and back") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("tablecorner"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS tablecorner")));
}

// 20261029 ZJH P3 终审修 F1：顶栏 1280 宽排得下（带字按钮让成图标）、退出键始终整颗可见、宽度够时保持图标加字；任何一行撑宽都不把窗口撑出屏幕
TEST_CASE("P3-fix fit screen: with the global style sheet the setup top bar fits 1280, the exit button stays fully visible at 1280 / 1706 / 2400 and in production, page entries keep their text when narrow (P4-5: other buttons give way first), a solution open fits 1706, and a row wanting 5000 px neither raises the window minimum past the screen nor widens the window") {
    QString strOut;
    const int nRc = runAsmUiChildProcess(QStringLiteral("fitscreen"), &strOut);
    INFO(strOut.toStdString());
    CHECK(nRc == 0);
    CHECK(strOut.contains(QStringLiteral("PASS fitscreen")));
}

// 20261029 ZJH 审核 S8：预览态下切工位（左栏 / 点格子 / PLC 切显示 / 流程替换 / 格子重排都走回实时那条路）——先还预览那台相机再回实时；还不回去留在预览、底栏说原因；
// 退出预览后迟到的预览帧也取走丢掉
TEST_CASE("audit S8 preview then switch station: the preview camera is given back before going live, a failed give-back stays in preview, and a late preview frame is dropped") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("previewswitch"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS previewswitch")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 S9：双击检查项改上下限——工位在登录框之前钉住，登录期间换了当前工位也写回原工位；小窗标题带工位名
TEST_CASE("audit S9 limit edit: the station is pinned before the login prompt, so a station switch during login neither redirects the write nor hides which station is edited") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("limitstation"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS limitstation")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 A7-6：单帧态下弹出工位独立窗口，首帧只喂弹窗，主网格冻住的那一格不动
TEST_CASE("audit A7-6 pop-out in single-frame mode: the pop-out starts with the latest part while the frozen main tile keeps the part the right panel shows") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("popoutfreeze"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS popoutfreeze")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 A7-4：IO 页点输出时设备没了——右栏不在被点按钮自己的 clicked 里当场删，推迟一拍再收起；设备回来照样重建
TEST_CASE("audit A7-4 device IO page: when the device goes away during an output click the panel is not deleted inside the button's own click, it collapses a moment later and comes back with the device") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("deviceio"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS deviceio")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 A8-4 / A8-5 / A8-6：用户管理——添加 / 重置口令照口令规矩、输两次；存盘失败整份还原；管理员降级 / 删除自己当场按新角色走
TEST_CASE("audit A8-4/5/6 user manager: add and reset follow the password rules and ask twice, a failed save restores the whole table in memory, and demoting or deleting yourself takes effect on the session at once") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("usermgr"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS usermgr")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 A8-7：登录失败记审计（不记口令）；同一账户连错 5 次起递增延时，延时期间按钮置灰倒计时、回车也不核；别的账户不受牵连；成功清零；进调机框同一套
TEST_CASE("audit A8-7 login failures: each failure is audited without the password, five in a row start a growing delay with a greyed counting-down button that Enter cannot bypass, other accounts are unaffected, a success clears it, and the setup gate does the same") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("loginfail"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS loginfail")));   // 20261029 ZJH 结论行
}

// 20261029 ZJH 审核 P3b2：SPC 各穴对比表——基线全同值（不冻结）的那一穴在「判异」格写明「基线没有波动，暂不判异」，有波动已冻结的照旧
TEST_CASE("audit P3b2 SPC compare table: a cavity whose baseline has no variation says 'no variation, not judged' in the rule column, a frozen cavity still shows its rules") {
    QString strOut;   // 20261029 ZJH 子进程输出
    const int nRc = runAsmUiChildProcess(QStringLiteral("spccompare"), &strOut);   // 20261029 ZJH 跑场景
    INFO(strOut.toStdString());   // 20261029 ZJH 失败时带上输出
    CHECK(nRc == 0);              // 20261029 ZJH 场景全过
    CHECK(strOut.contains(QStringLiteral("PASS spccompare")));   // 20261029 ZJH 结论行
}
