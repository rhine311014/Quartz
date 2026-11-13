#include "RunWindow.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "ThemedStyle.h"  // 20261028 ZJH P3-e 评审（审核 V18）：整线判定条的 OK / NG 字色跟主题
#include "ToolFlowView.h"    // 20261021 ZJH Q17-P3：上下限进工具流程区页签
#include "ToolWorkspace.h"   // 20261011 ZJH Q2b：预览条放进工作区的图像位
#include "I18n.h"   // 20260930 ZJH P6g：trTool（插件给的检查项名 / 单位按界面语言上屏）
#include "Paths.h"
#include "RecipeDoc.h"   // 20260922 ZJH 存盘要认配方，见 saveSolutionFile
#include "Audit.h"       // 20260925 ZJH A2：进出调机态、启停工位补审计
#include "AppSettings.h"  // 20260925 ZJH B6：闲置降权的开关与分钟数（每次检查现读，改了立即生效）
#include "IdleLogout.h"  // 20260925 ZJH B6：闲置时长与该做什么
#include "RecipeDiffPanel.h"    // 20260925 ZJH B7：配方对比（只读）；20261027 ZJH P2-h1：配方管理页右栏里的一块
#include "RecipePushPanel.h"    // 20260926 ZJH B7 后半：把勾选的参数写进其它配方文件；20261027 ZJH P2-h1：页右栏里的一块
#include "RecipeManagerPage.h"  // 20261027 ZJH P2-h1：配方管理页
#include "StorageSettingsPanel.h"   // 20261027 ZJH P2-h2：存储一节生效后底栏说一句
#include "SystemSettingsPage.h"     // 20261027 ZJH P2-h2：系统设置页
#include "ViewLayer.h"              // 20261027 ZJH P2-h6：生产画面里打开的视图层
#include <QStackedWidget>           // 20261027 ZJH P2-h6：视图栈
#include "LimitSheetPanel.h"    // 20260925 ZJH B8：「④ 判定」上下限总表
#include <QApplication>  // 20260925 ZJH B6：activeModalWidget——到点时有模态框开着先关它
#include "EditorKeys.h"  // 20260925 ZJH A4：下一帧的两个键登记在同一张表里（查撞键）
#include "DisabledNodes.h"   // 20260925 ZJH A5b：回生产态时只提醒本次新停用的节点
#include <QDir>        // 20261025 ZJH P2-b2：比配方路径（cleanPath）
#include <QFileInfo>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QListWidget>
#include <QDialog>
#include <QComboBox>   // 20261103 ZJH P5「新建装配工位」：加工位框的类型下拉先选好对位
// 20260913 ZJH H1 P3：本文件经 StationGrid::view() 拿到的不再是 HalconView 而是窄接口 ImageViewPort
// （背后可能是 HalconView 也可能是 GlImageView，由 AppSettings 的 view/engine 决定）。
// 用到的只有 setNodeFilter 与 currentFrame 两件，都在接口上，于是这里连 HalconView.h 都不必再包含
#include "AboutDialog.h"    // 20260915 ZJH M8-T4：关于框
#include "AboutInfo.h"      // 20260915 ZJH M8-T4：版本 chip 文案
#include "AppMode.h"        // 20260914 ZJH M1-T1（D1）：Run/Setup 两态
#include "FlowEditController.h"     // 20260922 ZJH 窗口收敛第②步：调机态的编辑区部件由它交过来
#include "UndoSession.h"            // 20261025 ZJH P2-b：方案会话的撤销栈
#include "FlowCanvasModel.h"  // 20260922 ZJH shouldReloadFlow（装载判据，纯函数）
#include "ImageViewPort.h"
#include "BoundLookup.h"     // 20260915 ZJH M8-T3 第三刀：按钮动作键
#include "DesignWidgets.h"   // 20261019 ZJH Q14a：标签 / 矩形两种样式控件
#include "SystemWidgets.h"   // 20261019 ZJH Q14b：执行控制 / 执行状态 / 接管开关
#include "ExposeWidgets.h"   // 20261019 ZJH Q14c：数字调整框 / 复选框 / 组合框
#include "ViewWidgets.h"     // 20261019 ZJH Q14d：对话框按钮 / 选项卡视图 / 对话框窗口
#include "DataVizWidgets.h"  // 20261019 ZJH Q14e：表格 / 函数图 / 图片框 / 视图背景层
#include "UiI18n.h"          // 20261019 ZJH Q14g：用户界面文字的译文（套译文、视图名）
#include "InteractWidgets.h"  // 20261019 ZJH Q14f：滑动条 / 单选按钮组 / 文本框
#include "Paths.h"           // 20261019 ZJH Q14e：recipes 根（图片相对它）
#include <cmath>             // 20261019 ZJH Q14e：std::nan（曲线断线）
#include <QScreen>           // 20261019 ZJH Q14d：对话框按屏幕可用区域缩
#include "ExposePageRows.h"  // 20261019 ZJH Q14c：exposedValueNote（结果值的标志说明，同配方参数和结果页）
#include <QScopedValueRollback>   // 20261019 ZJH Q14c 评审 A-1：写开放参数防重入
#include <QScopeGuard>            // 20261025 ZJH P2-b4b2：撤 / 重做收尾时让模板页按工具重开会话
#include "FreePlacer.h"      // 20261019 ZJH Q14a：生产态自由摆放
#include "UiCatalog.h"       // 20261019 ZJH Q14a：种类规格（单例 = 内建面板）
#include "UiDesignerPage.h"  // 20261019 ZJH Q14a：调机态第 4 号子页「界面设计」
#include "JudgeMath.h"        // 20260915 ZJH M8-T2：limitKeysFor / fieldOfSource——上下限存在哪两个键
#include "LimitEditDialog.h"  // 20260915 ZJH M8-T2：运行画面直改上下限的小窗
#include "LinkStatusText.h"   // 20260914 ZJH 件号错位那句话（底栏提示与横幅共用同一份文案）
#include "Logger.h"
#include "NodeErrors.h"   // 20260915 ZJH M3-T4：nodeErrorsOf 的唯一出处
#include "PermGuard.h"    // 20260915 ZJH M8-T1：受控入口只问能力
#include "NewSolutionDialog.h"   // 20261024 ZJH P2-a2：「新建方案」框
#include "NewSolution.h"         // 20261024 ZJH P2-a2：writeNewSolution（落盘在本窗口这一侧，评审 A-5）
#include "AddStationDialog.h"
#include "RenameStationDialog.h"   // 20261024 ZJH P2-a5「改工位名」小框    // 20261024 ZJH P2-a3：「加工位」小框
#include "SetupStationList.h"    // 20261024 ZJH P2-a3：调机态左栏工位列表
#include "SetupSideColumn.h"     // 20261103 ZJH S1a：调机态整页右栏
#include "SideParamPanel.h"      // 20261104 ZJH P3b：模板区交到右栏时让参数面板跳过模板区已有的键
#include "StepBar.h"             // 20261103 ZJH S1b：检测工位调机态的步骤条
#include "StepPages.h"           // 20261103 ZJH S1b：判定 / 输出 / 运行三个步骤页
#include "PreviewStrip.h"        // 20261104 ZJH P3d：判定页图上方那一行借工具页钉图条的字（setupChipText）
#include "ExposePage.h"          // 20261103 ZJH S1b：配方参数和结果页（换父进「输出」步骤页）
#include "ToolBox.h"             // 20261103 ZJH S1b：工具库（标题条「添加工具…」、步骤条点「定位 / 测量」时展开那一类）
#include "SolutionInterface.h"   // 20261103 ZJH S1b：flowResultExposes（「输出」那一步数开放的配方结果）
#include "UiMetrics.h"           // 20261028 ZJH P3-i（审核 V10）：边距取刻度令牌
#include "RecipeMenus.h"         // 20261024 ZJH P2-a4：顶栏方案 / 配方下拉该列什么
#include "NewRecipeDialog.h"     // 20261024 ZJH P2-a4：「新建配方」小框
#include "ScopedAuditActor.h"   // 20260925 ZJH P1 复查 R3：强制退出调机态记在「系统」头上
#include "StationTile.h"   // 20260915 ZJH M8-T3 第二刀：弹窗里的格子
#include "SpcPanel.h"   // 20260913 ZJH H2 P2：右栏第四个页签「SPC」
#include "SpcStore.h"
#include "CpkStore.h"           // 20261109 ZJH CPK 统计 P1：数据层
#include "CpkPanel.h"           // 20261109 ZJH CPK 统计 P1：右栏页签「CPK」
#include "CpkSettingsPanel.h"   // 20261109 ZJH CPK 统计 P1：调机态判定页下面的 CPK 设置
#include "CpkQuickAdd.h"        // 20261110 ZJH P3：一键加入 CPK 统计
#include "CpkStatsPage.h"       // 20261109 ZJH CPK 统计 P3：独立统计页
#include "Clock.h"   // 20260925 ZJH A7：SPC 点的时间戳是 steady_clock，换算成墙钟要用同一个 nowUs
#include "StationFrameSource.h"   // 20260909 ZJH U1-e A：相机 chip 要按"这一站的图从哪来"换文案，判据与装配器同一份
#include "Theme.h"
#include "IconNames.h"         // 20261028 ZJH P3-b：配方列表、报警小菜单的图标名
#include "Icons.h"             // 20261028 ZJH P3-b：themedIcon
#include "LineVerdictText.h"   // 20261026 ZJH P2-e1：整线条那一句
#include "ElidedChip.h"        // 20261026 ZJH P2-e1：整线条用会让路的标签
#include "StationFrameSource.h"   // 20261026 ZJH P2-e2：frameSourceOf（这一站的图从哪来）；20261111 ZJH 多相机 / 多图像源工位拆记录用的相机表与路表走 GridTiles 的 tileRoutesOf（内部用 stationTriggerCameras / imageSourceRoutesOf，与运行时同一个口径）
#include "TriggerModeText.h"   // 20260907 ZJH U1-b Task 4：原文件内 triggerModeCn() 抽成两窗口共用头，本文件改调 triggerModeText()
#include "Watchdog.h"   // 20260905 ZJH S2-b Task 4：onWatchdogAlarm 要把信号带来的 int 转回 Watchdog::State 比较，不裸写数字
#include <QCloseEvent>
#include <QDateTime>   // 20260907 ZJH U1-c Task 3：StepGate::arm/timedOut 要的毫秒时间戳（currentMSecsSinceEpoch）
#include <QMessageBox>
#include <QPushButton>   // 20260916 ZJH 退出确认框的中文按钮
#include <QShortcut>   // 20260907 ZJH U1-c Task 3：「下一帧」的 N / → 两个快捷键
#include <QLabel>          // 20260914 ZJH M1-T1：Setup 面板容器里的占位提示
#include <QGridLayout>   // 20260914 ZJH 用户 09-14「界面编辑」：中央区改成 12×8 网格
#include <QTabWidget>
#include <QScreen>   // 20260922 ZJH 窗口最小尺寸兜底：要拿屏幕可用区比
#include <QTimer>   // 20260907 ZJH T5 终审 I3：运行态心跳定时器（见构造函数末尾），原文件未用过 QTimer
#include <QTime>    // 20260925 ZJH A8：底栏时钟
#include "ProcMemory.h"   // 20260925 ZJH A8：底栏「内存」取进程私有提交
#include "FooterText.h"   // 20260925 ZJH A8：顶栏相机 chip 按全部相机汇总（cameraChipOf）
#include <QVBoxLayout>
#include "AsmStageBoard.h"   // 20261010 ZJH Q1-13：装配工位的阶段板
#include "AsmTracePanel.h"   // 20261010 ZJH Q1-13：工步追踪面板
#include "AsmInspector.h"    // 20261011 ZJH Q2a-T8：检查器
#include "AsmTrunk.h"        // 20261021 ZJH Q17-P4：assembly::kTypeCapture（拍照工步的图位）
#include "AsmBoardRows.h"    // 20261102 ZJH 第 2 刀 P3 asmRefOverlays：位置工位那一格的基准十字
#include "AsmStepCore.h"     // 20261102 ZJH 第 2 刀 P3 assembly::asmRefOf：按位置工位名取基准、核相机
#include "TemplatePage.h"    // 20261011 ZJH Q2c-T9：调机态第二页「模板制作」
#include "AsmWizardPage.h"   // 20261011 ZJH Q2e-T6：调机态第三页「新建装配工位」（20261103 ZJH P5 对位工位六步页）
#include "AsmTrunkRail.h"    // 20261103 ZJH P5 左栏对位主干
#include "AsmStepStrip.h"    // 20261104 ZJH P5-3 六步步骤条（挂进编辑器顶栏行首）
#include "PrecisionCheckPage.h"   // 20261012 ZJH Q6-T7：调机态第四页「精度体检」
#include "AsmDashboard.h"          // 20261011 ZJH Q3-T5：装配看板（内建面板 asmBoard）
#include "TemplateStatusPanel.h"   // 20261011 ZJH Q3-T5：模板状态（内建面板 tplStatus）
#include "SideTabsPanel.h"         // 20261022 ZJH 界面 P1-b：右栏页签（内建面板 sideTabs）
#include "TemplateStatusService.h"  // 20261015 ZJH Q12c-T3：模板状态服务（后台读版本库）
#include "AsmDashboardRows.h"        // 20261011 ZJH Q3-T5：看板跟随的工位、生产网格摆不摆（纯函数）
#include "AsmSlots.h"                // 20261011 ZJH Q3-T5：assembly::kRecordForKey（记录工位跟的位置工位）
#include "TemplateEntries.h"         // 20261011 ZJH Q3-T5：连续失败计数关注的节点 = 模板条目
#include "TemplateAccess.h"          // 20261102 ZJH P4-6：untrainedTemplateNodes（开线前查没训练的模板工具）
#include "TemplatePageController.h"  // 20261011 ZJH Q3-T5：模板改了（训练 / 撤回 / 参数写了）→ 两块面板重算
#include "EditorToolBar.h"   // 20261011 ZJH Q2e-T6：编辑器顶栏的「＋ 新建装配工位」
#include "ProtectionDialogs.h"   // 20261011 ZJH Q2c-T11：方案保护的界面闸与「保护」三件事
#include "RecipeDoc.h"           // 20261011 ZJH Q2c-T11：立刻存盘（saveSolutionFile / flowDirOf）
#include <QMenu>                 // 20261011 ZJH Q2c-T11：配方管理「保护…」的菜单
#include <QCursor>               // 20261015 ZJH Q13a-T5：产线菜单找不到 chip 时在鼠标处弹
#include <QTabWidget>        // 20261011 ZJH Q2a-T8：编辑器右栏的页签容器
#include <algorithm>

namespace quartz::ui {

namespace {
constexpr int kInPlaceTemplateCols = 9;   // 20261011 ZJH Q3-T6 现场改模板：模板制作页盖住第 0–8 列（右栏 9–11 列的面板照常）
}

namespace {

// 20261010 ZJH Q1-13：调机态中央列的行数分配（原是 applyPanels 里的两个局部常量；中央两格换阶段板也要按同一份摆，提到文件作用域）
constexpr int kSetupBarRows = 1;     // 编辑器顶栏（添加工具/试跑/应用/保存 + 提示区）
constexpr int kSetupImageRows = 4;   // 中央：图像（预览条），顶栏下面；装配工位时摆阶段板
constexpr int kStationListRows = 2;  // 20261024 ZJH P2-a3：调机态左栏顶上的工位列表（检测工位时工具流程、装配工位时工具库各让出这几行）
// 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §3）：检测工位调机态 左 3 / 中 7 / 右 2
constexpr int kBenchCols = 7;        // 中间：工具工作区 / 步骤页 / 图集带（第 3–9 列）
constexpr int kSideCols = 2;         // 右边：整页右栏（第 10–11 列）
// 20261104 ZJH P3b（设计 §3「选中模板类工具（形状匹配、产品 Mark、标定模板）时右栏放宽到 3 列、中间 6 列」）：模板页就地摆着时
// 中间 6 列（第 3–8 列）、整页右栏 3 列（第 9–11 列，模板页的右栏交到它上块）；换回别的工具恢复 7 / 2
constexpr int kBenchColsTpl = 6;     // 中间：模板就地那一格
constexpr int kSideColsTpl = 3;      // 右边：整页右栏（装模板区 + 参数面板）
constexpr int kImageSetRows = 2;     // 选中图像源时图集带占工作区下面这几行
// 20261104 ZJH P5-5（用户 11-04「图像被压缩了」）：对位就地开着模板时六步页与右栏占顶栏下面几行（下面整宽让给模板页）。
// 原来是 3：六步页与右栏的最小高度再把这三行撑高，模板页只剩一半、扣掉工具行和说明行大图只有约 160 px 高
constexpr int kAlignTplTopRows = 2;
static_assert(3 + kBenchCols + kSideCols == 12, "inspection setup columns must add up to 12");   // 左 3 + 中 + 右 = 网格 12 列
static_assert(3 + kBenchColsTpl + kSideColsTpl == 12, "template-in-place columns must add up to 12");   // 20261104 ZJH P3b：模板就地时也是 12 列
// 20261104 ZJH P3b：中间那一格 / 整页右栏此刻各占几列——按「此刻那一格是不是模板就地」取
constexpr int benchColsFor(bool bTplInCell) { return bTplInCell ? kBenchColsTpl : kBenchCols; }   // 20261104 ZJH 中间
constexpr int sideColsFor(bool bTplInCell) { return bTplInCell ? kSideColsTpl : kSideCols; }      // 20261104 ZJH 右栏

// 20260907 ZJH U1-c Task 3：一条记录 → 格子顶部那块迷你判定块该显示什么（简报口径）。与右栏大判定块
// （onFlushed/replayStationFromCache 里那两处 setVerdict）**故意不同**：大判定块对 bHasFrame==false 的超时
// 记录一律给 Ng（控制端裁定：宁可保守报不合格），而格子只有 40×22 一小块、旁边没有任何小字能解释"这个红
// 是超时不是尺寸超差"，一个孤零零的红块会被当成真判定读；这里退一步给 None（灰底「--」＝"这一格现在答不出
// 合格与否"），真正的原因由操作员点进这个工位后在右栏大判定块与检查项表里看。pDisplay 也要求非空：没有
// 显示包就没有检查项，那条记录连"判过"都谈不上
VerdictBlock::Verdict tileVerdict(const RecordView& v) {
    if (!v.bHasFrame || !v.pDisplay) return VerdictBlock::Verdict::None;  // 20261031 ZJH 超时记录或没有显示包：格子答不出合格与否
    return v.bOk ? VerdictBlock::Verdict::Ok : VerdictBlock::Verdict::Ng;  // 20261031 ZJH 有判定就按合格与否显示
}

// 20260915 ZJH M3-T4：nodeErrorsOf（M0-T2 加的「失败节点 + 原因」表）搬到 NodeErrors.h 成为唯一出处——历史面板回看也要它。
// 本文件下面的调用点不变

}   // namespace

// 20261031 ZJH 运行画面主窗口：建五区布局与全部面板、接好信号，按方案铺工位并恢复上次的态
RunWindow::RunWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
                      const QVector<vision::PluginRecord>& records, const QString& strSolutionPath, QWidget* pParent)
    : QMainWindow(pParent), m_solution(solution), m_registry(registry), m_strSolutionPath(strSolutionPath) {
    // 20260907 ZJH U1-a 决议：窗口标题与初始尺寸按控制端裁定改为「Quartz 运行画面」/ 1600×900，不强制全屏——
    // main.cpp 现有的 window.show() 调用本就不是 showMaximized()，这里不新加
    setWindowTitle(tr("Quartz 运行画面"));
    resize(1600, 900);               // 20261031 ZJH 按上面裁定的初始尺寸开窗，不强制全屏
    m_strUiLang = i18n::current();   // 20261019 ZJH Q14g（R7）：用户界面文字先跟程序装上的语言（语言选择控件再改）

    // ============================================================================
    // 五区固定布局（设计 §6.1，简报 Task 4）：TopBar（固定高 44）/ 水平分割器（RailBar | StationGrid 图像区 | 右栏）/
    // StatusFooter（固定高 32）。中央部件是一个装 QVBoxLayout 的裸 QWidget，不再用 QMainWindow 的 dock 机制——
    // dock 允许用户拖拽出悬浮/重排，与"五区固定布局"这条硬指标本身相悖（简报原文"固定布局"）
    // ============================================================================

    m_pTopBar = new TopBar(this);
    m_pTopBar->setFixedHeight(44);   // 20260907 ZJH TopBar 自己不设定高度（外层布局决定"摆哪儿多大"），固定高由本类按布局表钉死

    m_pRail = new RailBar(this);   // 20260907 ZJH 不再挂进 QDockWidget，直接作为分割器的第一个子部件
    // 20261024 ZJH P2-a3：调机态左栏工位列表（只在调机态摆，applyPanels / placeSetupLayout 管显隐）。加 / 删两颗按钮等组合根给了钩子才露
    m_pStationList = new SetupStationList(this);
    m_pStationList->hide();                   // 20261031 ZJH 先藏起，调机态才摆
    m_pStationList->setAddStationAvailable(false);   // 20261031 ZJH 「加工位」等有钩子才露（20261103 ZJH S1b：「加工位 ▾」菜单里的「加检测工位…」；菜单一项都没露按钮就藏）
    m_pStationList->removeButton()->hide();   // 20261031 ZJH 「删除工位」等有钩子才露
    m_pStationList->renameButton()->hide();   // 20261024 ZJH P2-a5：「改名…」同样等组合根给了钩子才露
    connect(m_pStationList, &SetupStationList::stationClicked, this, [this](const QString& strStation) {   // 20261024 ZJH 点了一行：切到这个工位
        if (!m_solution.station(strStation) || m_pRail->currentStation() == strStation) return;   // 20261024 ZJH 不在 / 已经是它：不做
        m_pRail->selectStation(strStation);                                                       // 20261024 ZJH 左栏（工位的唯一来源）程序化选中
        if (m_pRail->currentStation() != strStation) return;                                      // 20261024 ZJH 没选中（锁定期间）：保持原样
        onStationSelected(strStation);   // 20261024 ZJH 同点左栏那一份切工位逻辑（编辑区、摆法跟着换）
        // 20261024 ZJH 评审次要：与编辑器下拉换工位（onEditorStationSwitched）补齐——五步的状态按工位算、右栏提示跟着重排、真换了工位适配一次画布
        refreshSetupFacts();
        refreshSetupPanel();             // 20261031 ZJH 右栏提示跟着重排
        if (m_pFlowEditor && m_strFittedStation != strStation) {                 // 20261031 ZJH 真换了工位才适配画布
            m_strFittedStation = strStation;  // 20261031 ZJH 记下已适配过这个工位
            QPointer<FlowEditController> pEd = m_pFlowEditor;                    // 20261031 ZJH 弱指针防编辑器先没
            QTimer::singleShot(0, this, [pEd] { if (pEd) pEd->fitCanvas(); });   // 20261024 ZJH 延一轮（画布还没按新流程排完）
        }
    });
    connect(m_pStationList, &SetupStationList::addClicked, this, &RunWindow::onAddStationClicked);         // 20261024 ZJH 「＋ 加工位」（20261103 ZJH S1b：菜单「加检测工位…」）
    connect(m_pStationList, &SetupStationList::newAssemblyClicked, this, &RunWindow::onNewAssemblyRequested);   // 20261103 ZJH S1b：菜单「新建装配工位 / 装配向导」——原编辑器顶栏那颗同一条路
    connect(m_pStationList, &SetupStationList::removeClicked, this, &RunWindow::onRemoveStationClicked);   // 20261024 ZJH 「删除工位」
    connect(m_pStationList, &SetupStationList::renameClicked, this, &RunWindow::onRenameStationClicked);   // 20261024 ZJH P2-a5「改名… / 双击」
    // 20260907 ZJH U1-c Task 3：图像区从单个 HalconView 换成多工位网格。QSplitter 里的位置（第二个子部件）
    // 与下面 setSizes/setStretchFactor/setCollapsible 三行的参数全部不变——对分割器而言这一栏只是换了个
    // 部件类型，"中间那一栏是图像区、吃掉全部伸缩空间、不许被拖到 0 宽"这三条布局约定原样成立。
    // 工位表要等下面从 m_solution 摘出来才 setStations()，此刻先建一个空网格（0 工位 → GridShape 1×1 空布局）
    m_pGrid = new StationGrid(this);

    // 20260907 ZJH 右栏原来是：判定块（固定高 160）在上、四个页签在下。
    // 20260914 ZJH 用户 09-14 要求的「界面编辑」把它拆了——**页签变成四块可以各自摆位置的面板**。
    // 页签的本质是"这几块东西共用一块地方，一次只看得见一个"，而现场要的恰恰相反：他们想同时看到
    // 判定与统计，或者把 SPC 拉到整屏。既然要能自由摆，就不能再有一个把它们焊在一起的页签容器。
    // 代价：不再有"页签"这个省地方的机制，四块面板缺省只显示两块（检查项 + 统计），SPC 与参数
    // 缺省不上屏，现场要就自己在界面编辑器里勾出来（ScreenLayout::defaultLayout 的既定安排）（20261019 ZJH Q14a：改成从设计页控件库放进运行视图）
    m_pVerdict = new VerdictBlock(this);
    m_pVerdict->setObjectName(QStringLiteral("verdictBlock"));   // 20261021 ZJH Q17-P3：与顶栏小块区分（用例按名字找）
    // 20260914 ZJH 判定块不再钉死 160 高：它现在按格子分到多少就是多少（12×8 的格子里缺省占 3 列 2 行）。
    // 原来那句 setFixedHeight(160) 是"右栏竖直堆叠"那个布局下的硬指标，在网格里会让它无视自己那几行的高度
    m_pChecks = new CheckItemTable(this);
    // 20260915 ZJH M8-T2（U-17）：运行画面里双击检查项可改上下限。表只喊"想改这一项"，权限与写回在 onLimitEditRequested
    m_pChecks->setLimitEditable(true);
    connect(m_pChecks, &CheckItemTable::limitEditRequested, this, &RunWindow::onLimitEditRequested);  // 20261031 ZJH 双击检查项请求改上下限
    // 20260915 ZJH M8-T3：登录/注销换屏。连在这里而不是组合根：换哪一套是本窗口自己的数据（m_layoutSet），
    // 组合根只负责把整套喂进来
    // 20260925 ZJH A2：换人之后先换画面、再按新身份核一次能待在哪一态。顺序无所谓对错，
    // 但 enforceModeForRole 触发的 modeChanged 会再 applyPanels 一次，放后面让最后一次摆放以它为准
    connect(&PermGuard::instance(), &PermGuard::userChanged, this, [this](const QString&, Role) {
        // 20261110 ZJH R1：设计页开着时换了人——「正在改的不是你的运行视图」那一句按新角色重算（没权限的下面会把页关掉，先说一声无妨）
        if (m_pUiDesigner && m_pUiDesigner->isOpen()) m_pUiDesigner->setRole(PermGuard::instance().role());
        if (m_pSolutionGate) m_pSolutionGate->clear();   // 20261011 ZJH Q2c-T11：换人 → 方案口令要重输（下面 enforceModeForRole 据此退回生产态）
        closeInPlaceTemplate();   // 20261011 ZJH Q3-T6：换人（可能降权）→ 现场改模板收起
        // 20261015 ZJH Q13a-T5：降回没有「接管产线」能力的身份（登出 / 闲置自动登出）→ 自动交还 PLC——接管「仅供临时使用」，
        // 人走了控制权必须回到 PLC，否则产线停着没人能启。
        // Q13a 评审 B-M12 / A-M8：排在 enforceModeForRole 之前——它会把人踢回生产态，先按「回生产态」交还了，审计原因就成了错的
        if (m_pLine && m_pLine->takenOver() && !PermGuard::instance().can(Capability::TakeOverLine)) {
            m_pLine->release(vision::ReleaseReason::Logout);  // 20261031 ZJH 交还，原因记为登出
            m_pFooter->showHint(tr("已交还 %1：换成了没有「接管产线」权限的身份").arg(m_pLine->remoteSourcesText()), 5000);   // 20261018 ZJH Q13e-T1：控制方按来源
        }
        // 20261019 ZJH Q14a：换成了没有「改界面」能力的人 → 设计页存完关掉（不留一个别人改了一半的会话）
        if (m_pUiDesigner && m_pUiDesigner->isOpen() && !PermGuard::instance().can(Capability::EditLayout)) closeUiDesigner();
        applyRoleView();   // 20261019 ZJH Q14a：换人换运行视图（原 applyRoleLayout）
        enforceModeForRole();   // 20261031 ZJH 按新身份核能待在哪一态
        refreshWizardEntry();   // 20261011 ZJH Q2e-T6：顶栏第三段按新身份露 / 藏
        refreshPrecisionEntry();   // 20261012 ZJH Q6-T7：体检入口按新身份露 / 藏
        // 20261027 ZJH P2-h2：换成了没有「系统设置」能力的人（闲置退回操作员、注销）——收起系统设置页；还有的话用户一节按新身份置灰 / 放开
        if (m_bSettingsOpen && !PermGuard::instance().can(Capability::SystemSettings)) closeSettingsPage();
        else if (m_pSettingsPage) m_pSettingsPage->refreshAccess();  // 20261031 ZJH 设置页没开着或新身份仍有权限：用户一节按新身份置灰或放开
        // 20261109 ZJH CPK 统计 P3：统计页上的 CPK 设置按新身份只读 / 放开（看数谁都能看：页不收），撤销钮跟着
        if (m_pCpkStatsPage) syncCpkSettingsStation(m_pCpkStatsPage->settingsPanel(), m_pCpkStatsPage->station());
        refreshStatsUndo();
        // 20261027 ZJH P2-h1：换成了没有「增删改配方」能力的人——别停在配方管理页（原来闲置降权只 reject 活动模态）
        if (m_nSetupPage == 5 && !PermGuard::instance().can(Capability::ManageRecipe)) setSetupPage(0);
        // 20261027 ZJH P2-h3：换成了没有设备设置权限的人——离开那一页（原来是组合根关窗）
        if (m_nSetupPage == 6 && !PermGuard::instance().can(Capability::EditDevice)) setSetupPage(0);
        else if (m_nSetupPage == 5) resetRecipePageRight();   // 20261027 ZJH 评审 3：换了人（还有权限）：上一个人看的对比不留
    });
    m_pStats = new StatsPanel(this);  // 20261031 ZJH 统计面板
    m_pProps = new PropertyPanel(m_solution, m_registry, this);  // 20261031 ZJH 参数页签，读方案与注册表
    m_pProps->setReadOnly(true);   // 20260907 ZJH 运行画面只看不改：ROI 编辑与训练链已随本任务删除，改配方迁 U1-b 编辑器
    // 20260913 ZJH H2 P2：SPC 面板。store 由本窗口持有（与窗口同生命周期），接线在 main.cpp
    m_pSpcStore = new SpcStore(50, 2000, this);
    m_pSpcPanel = new SpcPanel(m_pSpcStore, this);  // 20261031 ZJH SPC 面板，读同一份存储
    // 20260915 ZJH M3-T5：报警与日志两块布局面板。缺省不上屏（ScreenLayout::defaultLayout 里 bVisible=false），
    // 现场在「界面」编辑器里勾出来才摆进网格；这里只建对象，摆放在 applyPanels（20261019 ZJH Q14a：改成从设计页控件库放进运行视图、自由摆）
    m_pAlarmPanel = new AlarmPanel(this);
    m_pLogPanel = new LogPanel(this);           // 20261031 ZJH 日志面板
    m_pHistoryPanel = new HistoryPanel(this);   // 20260915 ZJH M3-T4：同样缺省不上屏
    // 20261010 ZJH Q1-13：装配工位的阶段板与工步追踪面板。只在调机态 + 当前工位是装配工位时摆（applyPanels），
    // 平时与其余面板一样摘下藏起；阶段板取到的追踪同一份喂给追踪面板
    m_pAsmBoard = new AsmStageBoard(this);
    m_pAsmTrace = new AsmTracePanel(this);  // 20261031 ZJH 工步追踪面板
    m_pAsmBoard->setTracePanel(m_pAsmTrace);    // 20261031 ZJH 阶段板取到的追踪喂给它
    m_pAsmBoard->hide();                        // 20261031 ZJH 先藏起
    m_pAsmTrace->hide();                        // 20261031 ZJH 先藏起
    m_pAsmInspector = new AsmInspector(this);   // 20261011 ZJH Q2a-T8：检查器（装配工位时才进右栏页签）
    m_pAsmInspector->hide();                     // 20261031 ZJH 先藏起
    m_pAsmInspector->setRegistry(&m_registry);   // 20261021 ZJH Q17-P4：键名换中文
    // 20261011 ZJH Q2a-T11 卡槽卡片的结论：挂载处工位（位置工位 / 记录工位）最近一条记录里这个节点的简报。
    // m_mapLatest 对每个工位都留最近一条（不管选没选中），过了拓扑闸才进来，节点名一定是现行流程里的
    m_pAsmBoard->setBriefFn([this](const QString& strStation, const QString& strNode, quartz::vision::NodeBrief* pOut) {
        return asmBriefOf(strStation, strNode, pOut);   // 20261011 ZJH Q2e-T6：与向导里那块阶段板共用
    });
    m_pAsmBoard->setAvailableTools(m_registry.typeNames());   // 20261011 ZJH Q2a-T11 挂卡槽只列注册表里有的工具（插件没装上的挂上去方案装不起来）
    // 20261010 ZJH 点卡片 → 编辑器选中这个节点（右栏属性面板随之显示它，改了就生效）。编辑器没接管（无头 / 测试宿主）就只高亮
    connect(m_pAsmBoard, &AsmStageBoard::nodeActivated, this, [this](const QString& strStation, const QString& strNode) {
        if (m_pFlowEditor) m_pFlowEditor->focusNode(strStation, strNode);  // 20261031 ZJH 编辑器选中这个节点
        // 20261021 ZJH Q17-P4（设计 R4，方案 A）：接管了编辑器的调机态——中间换成这个节点的工作区（「‹ 阶段板」回来）
        if (m_pFlowEditor && m_pFlowWorkspace && AppMode::instance().mode() == AppMode::Mode::Setup && !setupCoverPage()) setAsmNodeView(true);
    });
    // 20261031 ZJH SPC 面板请求弹大图：另开一个独立顶层窗口看同一份数据
    connect(m_pSpcPanel, &SpcPanel::popoutRequested, this, [this] {
        // 20260913 ZJH 弹出窗口复用同一个 store，只是另开一个面板实例看大图。
        // 20260913 ZJH 复审修复轮 1：父对象取 this 而不是 nullptr，同时加 Qt::Window 标志：
        // 前者让它进 RunWindow 的 QObject 父子树（进了父子树就不会比 RunWindow 活得更久——
        // 没有父子关系时全靠 quitOnLastWindowClosed 这个隐性默认行为兜底，别人加一行 qApp->quit()
        // 就会变成悬垂指针访问），后者保证它在视觉上仍是一个独立的顶层窗口而不是嵌进主窗口。
        // 20260913 ZJH 复审修复轮 2 订正：这里**不能**指望"窗口销毁时它必定先于 m_pSpcStore 被销毁"
        // ——m_pSpcStore 与本实例都是 this 的子对象，`QObjectPrivate::deleteChildren()` 实际按
        // **创建顺序正序**删，m_pSpcStore 在本类构造函数里建得更早，反而会先于这个弹出面板被销毁，
        // 于是本实例在 RunWindow 析构期会带着一个指向已释放 SpcStore 的指针多活一瞬。
        // 真正的兜底不在这里、也不该赌销毁顺序，而是 SpcPanel::m_pStore 本身已经是 QPointer——
        // 被指对象销毁时自动置空，`refresh()`/按钮回调里的 `if (!m_pStore) return;` 才真正管用
        SpcPanel* pBig = new SpcPanel(m_pSpcStore, this);
        pBig->setWindowFlag(Qt::Window);  // 20261031 ZJH 独立顶层窗口
        pBig->setAttribute(Qt::WA_DeleteOnClose);  // 20261031 ZJH 关了自己删
        pBig->setWindowTitle(tr("SPC 控制图"));       // 20261031 ZJH 窗口标题
        pBig->resize(900, 600);                    // 20261031 ZJH 初始尺寸
        pBig->show();  // 20261031 ZJH 非模态弹出，与主窗口同时可看
    });
    // 20260913 ZJH H2 P3：判异提示接进顶栏。不弹框、不打断、不影响判定、不停线（用户 09-13 明确）——
    // 顶栏一条文字停留 8 秒自消失，详见 TopBar::showSpcHint。文案里工位/检查项/规则名拼一句人话，
    // 件号用 %4 兜底方便操作员对照，不单独起一套格式化
    connect(m_pSpcStore, &SpcStore::violation, this,
            [this](const SpcKey& key, int nRule, quint64 nPartNo) {
                // 20260928 ZJH ⑤b P7（R13）：分穴的序列写「卡尺 · 宽度 · 3 号穴」（spcKeyText），与面板同一个叫法
                if (m_pFooter) m_pFooter->showSpcHint(tr("SPC：%1 %2（件号 %3）")   // 20261028 ZJH P3-c：判异提示挪到底栏提示格
                                           .arg(spcKeyText(key), spcRuleName(static_cast<SpcRule>(nRule)))
                                           .arg(nPartNo));
            });
    // 20260914 ZJH M1-T1（D1）：右栏下半部分按态换页——Run 给页签（判定/统计/参数/SPC），Setup 给五步
    // 各自的面板。**判定块留在栈外**：两态都要看得见它。调机时判定块照样有用（改一个参数，立刻看它翻没翻），
    // 把它塞进某一页就等于告诉用户"调机的时候不用管合格与否"，那正好是反的
    m_pSetupPanels = new QWidget(this);
    // 20260914 ZJH 五步各自的面板内容是 M1-T3…T6 的事，本切片只落容器与导航。摆一句占位文字而不是
    // 留一片空白：空白会让人以为界面坏了，一句"这一步的面板在后续切片里接上"至少是诚实的
    auto* pSetupLayout = new QVBoxLayout(m_pSetupPanels);
    m_pSetupHint = new QLabel(m_pSetupPanels);  // 20261031 ZJH 调机步骤面板里的占位说明
    m_pSetupHint->setWordWrap(true);            // 20261031 ZJH 长文字自动折行
    m_pSetupHint->setTextFormat(Qt::PlainText);  // 20261031 ZJH 按纯文本显示
    m_pSetupHint->setAlignment(Qt::AlignTop | Qt::AlignLeft);  // 20261031 ZJH 靠左上对齐
    pSetupLayout->addWidget(m_pSetupHint, 0);                  // 20261031 ZJH 放进步骤面板，不伸缩
    // 20260915 ZJH M3-T3：第 ② 步「取图」的面板——图集 / 模拟运行 / 工具调整导航。其余步仍是占位文字（M2 之后再接）
    m_pImageSet = new ImageSetPanel(m_pSetupPanels);
    m_pImageSet->hide();  // 20261031 ZJH 先藏起，第 ② 步才露
    pSetupLayout->addWidget(m_pImageSet, 1);  // 20261031 ZJH 放进步骤面板，吃伸缩空间
    connect(m_pImageSet, &ImageSetPanel::openRequested, this, &RunWindow::openImageSetItem);   // 20261027 ZJH P2-h4：拿这张图试跑（原来交组合根开节点设置窗口）
    // 20260925 ZJH B8：第 ④ 步「判定」的上下限总表（Ruling B8：写回走 setParam——热更新、置脏、逐键审计，不单独落盘）
    m_pLimitSheet = new LimitSheetPanel(m_pSetupPanels);
    m_pLimitSheet->hide();  // 20261031 ZJH 先藏起，第 ④ 步才露
    pSetupLayout->addWidget(m_pLimitSheet, 1);  // 20261031 ZJH 放进步骤面板，吃伸缩空间
    // 20261031 ZJH 总表写一个上下限：走方案的参数写入并读回真正写进去的值
    m_pLimitSheet->setWriteFn([this](const QString& strStation, const QString& strNode, const QString& strKey, double dValue,
                                     double* pWritten, QString* pErr) {
        QStringList lstFixes;                   // 20261031 ZJH 写入时被修正的项
        // 审计不在这里记——Solution::setParam 自己记「从 A 到 B」（与运行画面直改上下限同一条路）
        if (!m_solution.setParam(strStation, strNode, strKey, dValue, m_registry, pErr, &lstFixes)) return false;
        // 20260925 ZJH P3 复查 R8：读回真正写进去的值——validate 可能按规格钳过（lstFixes 非空）
        if (pWritten) {
            const vision::StationDef* pDef = m_solution.station(strStation);  // 20261031 ZJH 方案里的这个工位
            const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 这个节点
            *pWritten = pNode ? pNode->params.value(strKey, dValue).toDouble() : dValue;  // 20261031 ZJH 读回写进去的值，找不到就按传入值
        }
        return true;  // 20261031 ZJH 写成了
    });
    // 20261104 ZJH P3 评审第 11 条：总表写计算节点一条规则的上下限——取方案里此刻的 rules 原文、按检查项名改那一条（limitWrites，同改限小窗）、写回 rules
    m_pLimitSheet->setWriteRuleFn([this](const QString& strStation, const QString& strNode, const QString& strRuleItem, double dMin, double dMax, QString* pErr) {
        const vision::StationDef* pDef = m_solution.station(strStation);           // 20261104 ZJH 方案里的这个工位
        const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261104 ZJH 这个计算节点
        if (!pNode) {   // 20261104 ZJH 节点没了
            if (pErr) *pErr = tr("找不到节点「%1」，这一项改不了").arg(strNode);   // 20261104 ZJH 说原因（同改限小窗那一句）
            return false;
        }
        LimitKeys keys;                                   // 20261104 ZJH 计算节点的键：两边都是 rules、按规则名找那一条
        keys.strMinKey = QStringLiteral("rules");
        keys.strMaxKey = QStringLiteral("rules");
        keys.strRuleItem = strRuleItem;
        QVector<QPair<QString, QVariant>> vecWrites;      // 20261104 ZJH 要写的（只有一条：新的 rules 原文）
        QString strErr;                                   // 20261104 ZJH 原文坏了 / 没有这一条的原因
        if (!limitWrites(keys, pNode->params.value(QStringLiteral("rules")).toString(), dMin, dMax, true, true, &vecWrites, &strErr)) {
            if (pErr) *pErr = strErr;                     // 20261104 ZJH 交回原因
            return false;
        }
        QStringList lstFixes;                             // 20261104 ZJH 写入时被修正的项
        // 20261104 ZJH 审计不在这里记——Solution::setParam 自己记「从 A 到 B」（同上面按键写的那一条）
        for (const QPair<QString, QVariant>& w : vecWrites) {
            if (!m_solution.setParam(strStation, strNode, w.first, w.second, m_registry, pErr, &lstFixes)) return false;   // 20261104 ZJH 写不进：原因已在 pErr
        }
        return true;   // 20261104 ZJH 写成了
    });
    // 20261031 ZJH 总表写成一个限值：登记撤销、刷参数页签、通知别的窗口
    connect(m_pLimitSheet, &LimitSheetPanel::limitWritten, this, [this](const QString& strStation, const QString& strNode, const QString& strKey, const QString& strRuleItem) {
        // 20261025 ZJH P2-b：总表直写方案——事后登记成一步（同一个键连着改合成一步）
        // 20261104 ZJH P3d：一批写（全部按图集 / 按最近 20 件）时逐键不登记——整批写完收 limitsBatchWritten 登记一步（一次 Ctrl+Z 全退）
        // 20261104 ZJH P4 评审修复第 4 条：计算工具的规则项键都是 rules——合并键带上规则名（同一条连着改合一步；1 s 内改两条是两步），说法也写规则名
        QString strMergeKey = strStation + QLatin1Char('/') + strNode + QLatin1Char('/') + strKey;   // 20261104 ZJH 工位 / 节点 / 键
        if (!strRuleItem.isEmpty()) strMergeKey += QLatin1Char('|') + strRuleItem;                    // 20261104 ZJH 规则项再带规则名
        if (!m_pLimitSheet->batching()) recordUndoStep(tr("改上下限：%1 · %2").arg(strNode, strRuleItem.isEmpty() ? strKey : strRuleItem), strMergeKey);   // 20261104 ZJH 不在一批里：登记一步
        refreshParams();                                   // 本窗口的只读参数页签
        emit paramCommitted(strStation, strNode, strKey);  // 别的窗口（节点设置、编辑器属性表）跟着刷新
        refreshStepBar();                                  // 20261103 ZJH S1b：步骤条「判定」那一步跟着（改了限值，没过的项数可能变了）
    });
    // 20261104 ZJH P3d：一批限值写完——整批登记成一步（改前 = 会话上一次认得的方案：批里每个键都在这一步里；不合并：两次批量是两步）
    connect(m_pLimitSheet, &LimitSheetPanel::limitsBatchWritten, this, [this](const QString&, const QString& strText) { recordUndoStep(strText); });
    connect(m_pLimitSheet, &LimitSheetPanel::hintRequested, this, [this](const QString& strText, int nMs) { m_pFooter->showHint(strText, nMs); });  // 20261031 ZJH 总表要提示时转到底栏
    // 20261102 ZJH P3-4：总表开着时跟着新记录 / 试跑刷新的那一次（单发，scheduleLimitSheetRefresh 排）
    m_pLimitRefreshTimer = new QTimer(this);
    m_pLimitRefreshTimer->setSingleShot(true);   // 20261102 ZJH 每次只排一次
    // 20261102 ZJH 到点：总表藏了不刷（切回来 pageShown 自己重建）；有格子开着输入框就再等一会（不冲掉正在敲的）；否则沿用开表时的产线实测快照重建
    connect(m_pLimitRefreshTimer, &QTimer::timeout, this, [this] {
        if (!m_pLimitSheet->isVisible()) return;                                // 20261102 ZJH 期间切走了：不刷
        if (m_pLimitSheet->editing()) { m_pLimitRefreshTimer->start(300); return; }   // 20261102 ZJH 正在敲：300 ms 后再看（收了就刷）
        refreshLimitSheet(true);                                                // 20261102 ZJH 刷（同别处改了参数的重建口径）
    });

    // 20260914 ZJH M1-T1（D1）：左栏两态——Run 给工位节点链（只读），Setup 给五步导航
    m_pNav = new SetupNavigator(this);

    // 20260914 ZJH 用户 09-14 要求的「界面编辑」落地：中央区从 QSplitter 换成 **12 × 8 的 QGridLayout**。
    // 换掉分割器是这个功能的前提——分割器只能左右/上下切几刀，摆不出"判定块放左上、画面占右边一大块"
    // 这种现场真的会要的排法。代价是没了拖分割条那个手感，换来的是一整套可存可换的布局（而且改大小
    // 现在在界面编辑器里做，比拖分割条更精确、还能存下来跟着方案走）。
    //
    // **两态共用同一个 QGridLayout**，只是往里摆的东西不同（见 applyPanels）。这是为了守住设计 §3.4 那条：
    // 中央 StationGrid 一个实例原地不动。若两态各建一套容器再用 QStackedWidget 换页，切态时 m_pGrid 要在
    // 两个父部件之间来回 reparent——它里面是带 GL 上下文的视图，重新挂父极可能触发上下文重建，
    // 那正是"切回来是一片黑"最直接的成因。摆进同一个布局里只是换格子位置，不动父子关系
    m_pPanelHost = new QWidget(this);
    m_pPanelGrid = new QGridLayout(m_pPanelHost);  // 20261031 ZJH 中央区的格子布局
    m_pPanelGrid->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 四周不留边
    // 20261028 ZJH P3-i（设计 §9，审核 V10）：调机态区块之间 4 → 8 px（令牌 nRegionGapPx），页面底从缝里露出来当分界。
    // 生产态不走这张网格（按设计矩形自由摆放），不受影响
    m_pPanelGrid->setSpacing(Theme::instance().tokens().nRegionGapPx);   // 20261028 ZJH 区块缝 8 px
    // 20260914 ZJH 每一列每一行都给相同的伸缩权重，格子才是等分的——不设的话 Qt 会按各部件的 sizeHint
    // 分配，12 格里放着画面与工位栏，宽度会被内容拽歪，用户在编辑器里量出来的比例到了真屏幕上就不算数
    for (int c = 0; c < kLayoutCols; ++c) m_pPanelGrid->setColumnStretch(c, 1);
    for (int r = 0; r < kLayoutRows; ++r) m_pPanelGrid->setRowStretch(r, 1);  // 20261031 ZJH 每一行等分
    // 20261019 ZJH Q14a（设计 R13）：生产态不再往网格里摆——按运行视图的设计矩形逐个 setGeometry，中央区改尺寸时它重算。
    // 调机态照旧用上面这张网格（固定排法）；两态共用同一个宿主，部件不换父
    m_pFreePlacer = new FreePlacer(m_pPanelHost);
    // 20261019 ZJH Q14e（R3）：趋势图合并重画——全速记录每件都来（线速可到几十件 / 秒），画只按 100 ms 一次（单发，来件时没排着才排）
    m_pTrendTimer = new QTimer(this);
    m_pTrendTimer->setSingleShot(true);   // 20261019 ZJH 单发
    m_pTrendTimer->setInterval(100);   // 20261019 ZJH 100 ms
    connect(m_pTrendTimer, &QTimer::timeout, this, &RunWindow::refreshTrendPlots);   // 20261019 ZJH 到点重画
    // 20261011 ZJH Q3-T5：装配看板与模板状态两块内建面板（摆不摆、摆哪按布局）。认 m_pPanelHost 作父、先藏起——漏了会浮在窗口左上角
    m_pAsmDashboard = new AsmDashboard(m_pPanelHost);
    m_pAsmDashboard->hide();  // 20261031 ZJH 先藏起
    m_pTplStatus = new TemplateStatusPanel(m_pPanelHost);  // 20261031 ZJH 模板状态面板
    m_pTplStatus->hide();     // 20261031 ZJH 先藏起
    // 20261022 ZJH 界面 P1-b：右栏页签（模板 / 历史 / 报警里这个视图没单独摆的几块收成页签），同样认 m_pPanelHost 作父、先藏起
    m_pSideTabs = new SideTabsPanel(m_pPanelHost);
    m_pSideTabs->hide();      // 20261031 ZJH 先藏起
    // 20261109 ZJH CPK 统计 P1：数据层（本窗口作父；读库函数与桥的 recordReady 由组合根接）、右栏页签「CPK」（认中央区作父、先藏起，进页签或单独摆由布局定）、
    // CPK 设置（认中央区作父、先藏起；接了编辑器后换父进「判定」步骤页的底部）
    m_pCpkStore = new CpkStore(m_solution, this);
    m_pCpkPanel = new CpkPanel(m_pCpkStore, m_pPanelHost);
    m_pCpkPanel->setObjectName(QStringLiteral("cpkPanel"));   // 20261109 ZJH 用例按名字找
    m_pCpkPanel->hide();                                      // 20261109 ZJH 先藏起
    // 20261109 ZJH 「设置…」排队接：进调机态会弹闸门框、重摆整个画面，不在按钮自己的 clicked 里做
    connect(m_pCpkPanel, &CpkPanel::settingsRequested, this, &RunWindow::openCpkSettings, Qt::QueuedConnection);
    m_pCpkSettings = new CpkSettingsPanel(m_solution, m_pPanelHost);
    m_pCpkSettings->hide();                                   // 20261109 ZJH 先藏起（没接编辑器时一直藏着）
    wireCpkSettings(m_pCpkSettings);                          // 20261109 ZJH 改一步经本窗口提交（权限、撤销登记、通知页签）、候选（P2 起三类）
    // 20261109 ZJH CPK 统计 P2：对位工位那一块（同一个类的另一个实例）——接了六步页后换父进「④ 闭环试对」页底；之前藏在中央区
    m_pCpkSettingsAsm = new CpkSettingsPanel(m_solution, m_pPanelHost);
    m_pCpkSettingsAsm->setObjectName(QStringLiteral("cpkSettingsPanelAsm"));   // 20261109 ZJH 用例按名字找（与检测那一块分开）
    m_pCpkSettingsAsm->hide();                                // 20261109 ZJH 先藏起
    wireCpkSettings(m_pCpkSettingsAsm);                       // 20261109 ZJH 同一套提交与候选
    // 20261022 ZJH 界面 P1-b：报警 / 日志 / 历史三块原来以窗口为父、从没换到中央区——Q14a 改成自由摆放之后（只 setGeometry、不换父），
    // 把它们摆上屏会按窗口坐标落位、整体偏上偏左（被顶栏的高度错开）；出厂都不上屏所以一直没人看见。与其余面板同一条纪律：换父到中央区、先藏起
    for (QWidget* w : {static_cast<QWidget*>(m_pAlarmPanel), static_cast<QWidget*>(m_pLogPanel),
                       static_cast<QWidget*>(m_pHistoryPanel)}) {
        w->setParent(m_pPanelHost);   // 20261022 ZJH 换父到中央区（自由摆放按中央区坐标）
        w->hide();                    // 20261022 ZJH 先藏起（摆不摆由布局决定）
    }
    // 20261011 ZJH 连续定位失败数从本窗口的计数器现取；看板双击最近触发 → 切调机态看那一轮
    const auto fnStreak = [this](const QString& strStation, const QString& strNode) { return m_tplFails.streak(strStation, strNode); };
    m_pAsmDashboard->setStreakFn(fnStreak);  // 20261031 ZJH 看板取连续失败数
    m_pTplStatus->setStreakFn(fnStreak);     // 20261031 ZJH 模板状态面板取连续失败数
    // 20261011 ZJH Q3 评审修正 X-1 / S-1：入口一律排队连接——参数在发信号那一刻拷进事件，打开动作在双击回调返回之后才做（不在发信号的控件自己的信号里重摆它）
    connect(m_pAsmDashboard, &AsmDashboard::traceJumpRequested, this, &RunWindow::openAsmTraceRun, Qt::QueuedConnection);
    // 20261012 ZJH Q6-T7：看板的金标巡检（就地出结论）与精度体检（跳第四页），同样排队连接
    connect(m_pAsmDashboard, &AsmDashboard::goldenPatrolRequested, this, &RunWindow::onGoldenPatrolRequested, Qt::QueuedConnection);
    connect(m_pAsmDashboard, &AsmDashboard::goldenPatrolAbortRequested, this, &RunWindow::onGoldenPatrolAbortRequested, Qt::QueuedConnection);   // 20261012 ZJH 评审 B-I3
    connect(m_pAsmDashboard, &AsmDashboard::precisionRequested, this, &RunWindow::openPrecisionPage, Qt::QueuedConnection);                      // 20261031 ZJH 看板跳精度体检页
    // 20261011 ZJH Q3-T6 现场改模板的三个入口：格子「改模板」、模板状态双击一行、看板模板行双击
    // 20261026 ZJH P2-e2b 合格格改这一帧的位置工位（评审 M1：它没有模板条目就改格子里第一个有的）
    connect(m_pGrid, &StationGrid::tileTemplateEditRequested, this, [this](const QString& strKey) { openInPlaceTemplate(m_pGrid->templateStationOf(strKey, stationShownOn(strKey)), QString()); }, Qt::QueuedConnection);
    connect(m_pTplStatus, &TemplateStatusPanel::editRequested, this, &RunWindow::openInPlaceTemplate, Qt::QueuedConnection);  // 20261031 ZJH 模板状态双击一行：现场改模板
    connect(m_pAsmDashboard, &AsmDashboard::templateEditRequested, this, &RunWindow::openInPlaceTemplate, Qt::QueuedConnection);  // 20261031 ZJH 看板模板行双击：现场改模板
    // 20260914 ZJH 这些部件从此由 m_pPanelGrid 摆放。先统统认作它的孩子，applyPanels 只改格子位置与显隐
    for (QWidget* w : {static_cast<QWidget*>(m_pRail), static_cast<QWidget*>(m_pNav),
                       static_cast<QWidget*>(m_pGrid), static_cast<QWidget*>(m_pVerdict),
                       static_cast<QWidget*>(m_pChecks), static_cast<QWidget*>(m_pStats),
                       static_cast<QWidget*>(m_pProps), static_cast<QWidget*>(m_pSpcPanel),
                       static_cast<QWidget*>(m_pSetupPanels)}) {
        w->setParent(m_pPanelHost);  // 20261031 ZJH 认中央区作父
    }

    m_pFooter = new StatusFooter(this);  // 20261031 ZJH 底栏
    m_pFooter->setFixedHeight(32);   // 20260907 ZJH 同 TopBar：固定高由本类钉死，StatusFooter 自己不管
    // 20260927 ZJH ① 点底栏「存图」格：开存储设置。20261027 ZJH P2-h2：开系统设置页的「存储与存图」一节（openSystemSettings 过权限门）
    connect(m_pFooter, &StatusFooter::persistChipClicked, this, [this] { openSystemSettings(static_cast<int>(SystemSettingsPage::Section::Storage)); });

    auto* pCentral = new QWidget(this);  // 20261031 ZJH 主窗口的中央部件
    auto* pMainLayout = new QVBoxLayout(pCentral);  // 20261031 ZJH 自上而下的主布局
    pMainLayout->setContentsMargins(0, 0, 0, 0);    // 20261031 ZJH 主布局四周不留边
    pMainLayout->setSpacing(0);                     // 20261031 ZJH 各区之间不留缝
    pMainLayout->addWidget(m_pTopBar, 0);      // 20261031 ZJH 顶栏，不伸缩
    pMainLayout->addWidget(m_pPanelHost, 1);   // 20260907 ZJH 唯一吃伸缩空间的区域：TopBar/StatusFooter 固定高之后，剩下的全归它
    // 20261027 ZJH P2-h2（设计 2026-10-27-quartz-p2h-window-flatten-design.md 裁定 h-6）：系统设置页与面板区并排、缺省藏着；开着时面板区藏起、它吃那份伸缩空间。
    // 不进面板区的网格：两态都能开（生产态盖住运行视图、产线照跑），而网格里的摆放两态各一套；面板区只藏不换父（里面嵌着原生 HALCON 窗口）
    m_pSettingsPage = new SystemSettingsPage(pCentral);
    m_pSettingsPage->hide();  // 20261031 ZJH 先藏起
    pMainLayout->addWidget(m_pSettingsPage, 1);  // 20261031 ZJH 与面板区并排，开着时吃伸缩空间
    connect(m_pSettingsPage, &SystemSettingsPage::backRequested, this, &RunWindow::closeSettingsPage);  // 20261031 ZJH 设置页「返回」：收起
    connect(m_pSettingsPage->storage(), &StorageSettingsPanel::committed, this, [this](const QString& strMsg) { m_pFooter->showHint(strMsg, 8000); });   // 20260927 ZJH 同原来确定后的底栏一句
    // 20261109 ZJH CPK 统计 P3（设计「P3 定」）：统计页——同系统设置页与面板区并排、缺省藏着（两态都能开、盖住面板区；面板区只藏不换父）
    m_pCpkStatsPage = new CpkStatsPage(m_solution, pCentral);
    m_pCpkStatsPage->hide();                                   // 20261109 ZJH 先藏起
    pMainLayout->addWidget(m_pCpkStatsPage, 1);                // 20261109 ZJH 与面板区并排，开着时吃伸缩空间
    connect(m_pCpkStatsPage, &CpkStatsPage::backRequested, this, &RunWindow::closeCpkStatsPage);   // 20261109 ZJH 「返回」：收起
    connect(m_pCpkStatsPage, &CpkStatsPage::undoRequested, this, [this](bool bUndo) { undoRedo(bUndo); });   // 20261109 ZJH 页上的撤销 / 重做走顶栏同一条路
    // 20261109 ZJH 页上换了工位：设置块按「改参数」权限设只读（同判定页、④ 页那两块）
    connect(m_pCpkStatsPage, &CpkStatsPage::stationChanged, this, [this](const QString& strStation) { syncCpkSettingsStation(m_pCpkStatsPage->settingsPanel(), strStation); });
    wireCpkSettings(m_pCpkStatsPage->settingsPanel(), true);  // 20261109 ZJH 第三块：同一套提交与候选；生产态也登记撤销
    // 20261109 ZJH 系统页「常规」里改了班次：页签「本班」与统计页按新表算（改了就生效）
    connect(m_pSettingsPage->general(), &GeneralSettingsPanel::shiftsChanged, this, &RunWindow::applyCpkShifts);
    applyCpkShifts();                                          // 20261109 ZJH 开机按设置给一次
    // 20261027 ZJH P2-h6：生产画面「对话框按钮」打开的视图——同系统设置页并排、缺省藏着；有层时面板区藏起、栈顶那层露出（面板区只藏不换父）
    m_pViewStack = new QStackedWidget(pCentral);
    m_pViewStack->setObjectName(QStringLiteral("viewStack"));  // 20261031 ZJH 对象名，用例按名字找
    m_pViewStack->hide();  // 20261031 ZJH 没有层时藏着
    pMainLayout->addWidget(m_pViewStack, 1);                   // 20261031 ZJH 与面板区并排，吃伸缩空间
    // 20260914 ZJH 主从状态横栏，摆在面板区与底栏之间。**不进 12×8 网格**：它是整线的状态（链路通没通、
    // 件号有没有错位），不属于任何一块可拖的面板，也不该被用户在界面编辑里关掉——关掉它等于把
    // "件号错位"这条最安静的错数据告警也一起关掉。缺省隐藏，主从没配的机器上不占地方
    // 20261026 ZJH P2-e1：单机整线条（一件流过所有参与工位都 OK 才 OK）。同主从横栏：不进 12×8 网格（整线的状态，不该被界面编辑关掉）、
    // 不叠在图上（HalconView 原生子窗口叠不上 Qt 控件）；缺省藏着，参与工位两个及以上才露
    // 20261026 ZJH 评审 M1：边距放在宿主的布局上（会让路的标签按自己的宽省略，给它自己设边距会硬截、不出「…」）
    // 20261026 ZJH 左右留白、上下留白（20261028 ZJH P3-i：原常量 10 / 3，改取刻度令牌 12 / 4）
    m_pLineVerdictHost = new QWidget(this);
    auto* pLineBarLay = new QHBoxLayout(m_pLineVerdictHost);   // 20261026 ZJH 宿主里只有那一条
    pLineBarLay->setContentsMargins(hvMargins(uiTokens().nSpace3, uiTokens().nSpace1));   // 20261028 ZJH P3-i：左右 12、上下 4（刻度令牌）
    m_pLineVerdictBar = new ElidedChip(m_pLineVerdictHost);               // 20261031 ZJH 整线判定条
    m_pLineVerdictBar->setObjectName(QStringLiteral("lineVerdictBar"));   // 20261026 ZJH 用例按名字找
    pLineBarLay->addWidget(m_pLineVerdictBar, 1);  // 20261031 ZJH 吃满宿主宽度
    m_pLineVerdictHost->hide();   // 20261026 ZJH 缺省藏着
    pMainLayout->addWidget(m_pLineVerdictHost, 0);                        // 20261031 ZJH 整线判定条放在面板区下面
    m_pLinkStrip = new LinkStatusStrip(this);      // 20261031 ZJH 主从状态横栏
    pMainLayout->addWidget(m_pLinkStrip, 0);       // 20261031 ZJH 放在整线条下面
    pMainLayout->addWidget(m_pFooter, 0);          // 20261031 ZJH 底栏在最下
    setCentralWidget(pCentral);                    // 20261031 ZJH 设成主窗口的中央部件
    // 20261029 ZJH P3 终审修 F1：主布局不再自己定窗口最小尺寸（缺省 SetDefaultConstraint 会把布局的最小宽原样写进窗口、绕过下面的屏幕钳）——
    // 改由 event() 在每次布局重算之后写钳过的那份（见 applyWindowMinimum）
    layout()->setSizeConstraint(QLayout::SetNoConstraint);   // 20261029 ZJH 布局不自己写窗口最小尺寸
    // 20260907 ZJH 本类不调 statusBar()：QMainWindow::statusBar() 首次调用即懒建一条原生状态栏，五区布局已经有
    // StatusFooter 专职做这件事，绝不能让两条"状态栏"同时存在——干脆一次都不调，这条原生状态栏全程不会被创建

    // 20260904 ZJH 连接必须排在下面 setStations() 之前：setStations() 对非空方案会同步 emit stationSelected(第一个
    // 工位)，这一条信号要能被 onStationSelected 接住（播种窄栏灰色节点链、清空属性表/判定块），窗口才算从"刚起来"就
    // 处在正确的初始态，不用等用户手动点一次工位才补上
    connect(m_pRail, &RailBar::stationSelected, this, &RunWindow::onStationSelected);
    connect(m_pRail, &RailBar::nodeSelected, this, &RunWindow::onNodeSelected);  // 20261031 ZJH 左栏选节点
    // 20260930 ZJH P2：生产画面左栏双击节点（或选中后按回车）= 直接开这个节点的模板设置，与顶栏「模板设置」同一份实现
    connect(m_pRail, &RailBar::nodeActivated, this, &RunWindow::requestNodeSetup);
    // 20260907 ZJH U1-a Task 4：RailBar::selectionRefused（ROI 编辑期间锁定选中态时发出）不再连接——
    // ROI 编辑链整体删除后，本类再也不会调 RailBar::setSelectionLocked(true)，这个信号在本类里已是死信号，
    // 接一个永远不会触发的槽只会误导读代码的人以为还有什么地方在锁定选中态
    connect(m_pTopBar, &TopBar::runToggleClicked, this, &RunWindow::onToggleRun);
    connect(m_pTopBar, &TopBar::runChipClicked, this, &RunWindow::onRunChipClicked);   // 20261015 ZJH Q13a-T5：产线菜单
    // 20261022 ZJH 界面 P1-d：顶栏「单次」——与运行态菜单「运行一次」、执行控制「单次」同一条路
    connect(m_pTopBar, &TopBar::singleRunClicked, this, &RunWindow::requestSingleRun);
    // 20261022 ZJH 界面 P1-b：顶栏报警徽标——切到右栏报警页（排队：不在徽标自己的事件里重摆）
    connect(m_pTopBar, &TopBar::alarmChipClicked, this, &RunWindow::onAlarmChipClicked, Qt::QueuedConnection);
    // 20260907 ZJH U1-c Task 3：「实时/单帧」两段开关与「下一帧」。U1-a 期间这里是 TopBar::freezeToggled →
    // 本类 onFreezeToggled（更早的 S1-b/S2-b 期间还是 TopBar → HalconView 单向直连），信号与槽都已随本任务
    // 删除；现在只有 viewModeCycleClicked 这一条线（09-14 两段开关并成一个三态轮换按钮，viewModeToggled 随之删除），它驱动的是 StepGate 的模式而不再是某一个视图的冻结标志位——
    // "窗口驱动按钮、按钮驱动视图"这条 S1-b Ruling 14 的大方向不变，只是中间多了一层状态机
    connect(m_pTopBar, &TopBar::viewModeCycleClicked, this, &RunWindow::onViewModeCycle);
    // 20260914 ZJH 用户 09-14 要求的「界面」入口。与「编辑流程」同一道闸：按钮在生产态已经藏起来了，
    // 但按钮不是唯一的入口，真要开编辑器的那一刻再判一次
    connect(m_pTopBar, &TopBar::uiEditClicked, this, [this] {
        if (!guardSetupOnly(tr("改界面"))) return;  // 20261031 ZJH 只在调机态
        if (!PermGuard::instance().require(Capability::EditLayout)) return;   // 20260915 ZJH M8-T1
        emit uiEditRequested();                  // 20261031 ZJH 请组合根开界面编辑
    });
    connect(m_pTopBar, &TopBar::nextFrameClicked, this, &RunWindow::onNextFrame);  // 20261031 ZJH 顶栏「下一帧」
    // 20260907 ZJH U1-c Task 3：网格三条信号。点格 = 换选中工位——StationGrid 自己不会因为被点了就改选中态
    // （StationGrid.h 类头注释："窗口驱动格子、格子驱动视图"），必须由本类先把左栏程序化同步过去
    // （RailBar::selectStation 不回发 stationSelected，否则 onStationSelected 会被同一次点击跑两遍），
    // 再走与左栏点行完全同一个 onStationSelected，两条入口共用一份切工位逻辑
    // 20261026 ZJH P2-e2：格子发的是格子键——多相机工位的副格选它的工位（右栏、左栏跟工位），外框落在点的那一格（双击放大的就是它）
    connect(m_pGrid, &StationGrid::tileClicked, this, [this](const QString& strKey) {
        const QString strStation = stationShownOn(strKey);   // 20261026 ZJH 这格此刻是哪个工位的画面（P2-e2b 合格格 = 这一帧的位置工位）
        if (strStation != m_pRail->currentStation()) {   // 点的就是当前工位：不做任何事，避免白跑一遍切工位（会清掉节点选中与右栏过滤）
            m_pRail->selectStation(strStation);          // 20261031 ZJH 左栏程序化选中，不回发信号
            onStationSelected(strStation);               // 20261031 ZJH 同左栏点行的切工位逻辑
        }
        m_pGrid->setSelected(strKey);   // 20261026 ZJH 外框落在点的那一格（副格；同一工位点回第一格也挪回来；没变是空操作）
    });
    // 20260907 ZJH 双击 = 放大/还原当前选中格。不在这里 setSelected：StationTile 的 press 先于 dblclick 发生，
    // 上面 tileClicked 那条已经把选中切过去了，这里只管放大态这一个布尔
    connect(m_pGrid, &StationGrid::tileDoubleClicked, this, [this](const QString&) {
        m_pGrid->setZoomed(!m_pGrid->zoomed());  // 20261031 ZJH 放大与还原来回切
    });
    // 20260915 ZJH M8-T3 第二刀（U-15）：超过 9 个工位改成分页（原来只铺前 9 个、底栏提示"还有 N 个没显示"）。
    // 翻页后新一页的格子是新建的空格子，把缓存里各工位最近一条回放上去；右键某格可弹成独立窗口
    connect(m_pGrid, &StationGrid::pageChanged, this, &RunWindow::onGridPageChanged);
    connect(m_pGrid, &StationGrid::tilePopOutRequested, this, &RunWindow::popOutStation);   // 20261026 ZJH P2-e2 评审 I3：按格子键弹（副格弹它那台相机）
    // 20260907 ZJH U1-c Task 3：「下一帧」的两个快捷键。N 是"next"的首字母，→ 照顾习惯用方向键逐帧翻看的
    // 操作员；两个都落到同一个 onNextFrame。缺省 disable，只在单帧态由 applyViewMode 打开——理由见
    // 头文件 m_pScNextFrameN 旁边那段注释（实时态不能把方向键从列表/表格手里抢走）
    m_pScNextFrameN = new QShortcut(keys::nextFrame(), this);   // 20260925 ZJH A4：按键从 EditorKeys.h 取
    m_pScNextFrameN->setEnabled(false);  // 20261031 ZJH 缺省关着，单帧态才开
    connect(m_pScNextFrameN, &QShortcut::activated, this, &RunWindow::onNextFrame);  // 20261031 ZJH 按下即下一帧
    m_pScNextFrameRight = new QShortcut(keys::nextFrameAlt(), this);                 // 20261031 ZJH 右方向键也是下一帧
    m_pScNextFrameRight->setEnabled(false);  // 20261031 ZJH 缺省关着
    connect(m_pScNextFrameRight, &QShortcut::activated, this, &RunWindow::onNextFrame);  // 20261031 ZJH 按下即下一帧
    // 20260907 ZJH U1-c Task 3：单帧超时轮询。20260907 ZJH 终审 M-6：周期由 250 改 100 ms——决定"按下按钮到
    // 看见底栏提示"这段等待的是 StepGate 阈值(1 s) + 一个轮询周期，250 ms 时上界 1.25 s（实测 1256 ms）偏长，
    // 100 ms 把上界收到 1.1 s。只在 onNextFrame 里 start、在 onStepTimeout / onFlushed 放行分支里 stop，
    // 实时模式下这个定时器全程不跑，不构成常驻开销
    connect(&m_stepTimer, &QTimer::timeout, this, &RunWindow::onStepTimeout);
    // 20260907 ZJH 主题：TopBar 只喊"有人点了"，本类才是真正认识 Theme 单例的那一层（TopBar 分层要求见其类头注释）
    // 20260914 ZJH M1-T1（D1）：顶栏两段 → AppMode 单例；界面怎么摆由下面订阅 AppMode::modeChanged 的那一处
    // 统一处理，**不在这里直接改布局**。两条路（用户点顶栏 / 别处程序化 setMode）汇到同一个槽，界面才不会
    // 出现"从某一条路进来时少刷了一半"的分岔
    connect(m_pTopBar, &TopBar::appModeToggled, this, [this](bool bSetup) {
        // 20261027 ZJH P2-h5：接了闸门框——进调机走同一个框（身份 / 改口令 / 方案口令 / 接管一次问完）；没接照旧下面一道一道问
        if (bSetup && m_bGateHooks && AppMode::instance().mode() != AppMode::Mode::Setup) {
            if (!enterSetupFor(tr("进调机态"), QStringLiteral("调机态（手动）"))) m_pTopBar->setAppMode(false);   // i18n: skip（审计键）
            return;  // 20261031 ZJH 闸门框已处理
        }
        // 20260915 ZJH M8-T1：进调机要「进入调机」能力（工程师/管理员）。操作员点了会弹登录框提权；取消就把顶栏的段退回「生产」
        if (bSetup && !PermGuard::instance().require(Capability::EnterSetup)) {
            m_pTopBar->setAppMode(false);  // 20261031 ZJH 顶栏退回「生产」
            m_pFooter->showHint(tr("进调机需要工程师或管理员登录"), 3000);  // 20261031 ZJH 底栏说要谁登录
            return;                        // 20261031 ZJH 不进调机
        }
        // 20261011 ZJH Q2c-T11：方案受口令保护、本会话没解过 → 先输方案口令；错了 / 取消就退回「生产」
        if (bSetup && !requireSolutionUnlock(tr("进调机态"))) {
            m_pTopBar->setAppMode(false);  // 20261031 ZJH 顶栏退回「生产」
            return;                        // 20261031 ZJH 不进调机
        }
        // 20261015 ZJH Q13a-T5：产线受 PLC 控制时进调机要先接管（写入权限）；不接管就退回「生产」
        if (bSetup && AppMode::instance().mode() != AppMode::Mode::Setup && !takeOverLineForSetup(tr("进调机态"))) {
            m_pTopBar->setAppMode(false);  // 20261031 ZJH 顶栏退回「生产」
            return;                        // 20261031 ZJH 不进调机
        }
        // 20260925 ZJH A2 补审计：进出调机态此前只写普通日志。事后查「是谁在什么时候进了调机态改的参数」
        // 要能从审计里一条条对上，普通日志会轮转、也不带当前用户
        const AppMode::Mode modeBefore = AppMode::instance().mode();
        const AppMode::Mode modeAfter = bSetup ? AppMode::Mode::Setup : AppMode::Mode::Run;  // 20261031 ZJH 按钮要切到的态
        if (modeBefore != modeAfter) {  // 20261031 ZJH 真换了态才记审计
            // 20261031 ZJH 审计记从哪一态到哪一态
            foundation::Audit::record(QStringLiteral("调机态（手动）"), QString::fromLatin1(AppMode::modeName(modeBefore)),
                                      QString::fromLatin1(AppMode::modeName(modeAfter)));
        }
        AppMode::instance().setMode(modeAfter);  // 20261031 ZJH 切态，界面由模式变化信号统一摆
    });
    connect(&AppMode::instance(), &AppMode::modeChanged, this, &RunWindow::applyAppMode);  // 20261031 ZJH 模式变了就整套重摆
    // 20261025 ZJH P2-b：顶栏「↶ / ↷」（没接会话时按钮不露面；undoRedo 自己再判一次）
    connect(m_pTopBar, &TopBar::undoClicked, this, [this] { undoRedo(true); });
    connect(m_pTopBar, &TopBar::redoClicked, this, [this] { undoRedo(false); });           // 20261031 ZJH 顶栏重做
    // 20260914 ZJH 导航点某一步 → 换右栏那一页的内容。本切片右栏只有一句占位文字，先把线接通
    connect(m_pNav, &SetupNavigator::stepChanged, this, [this](SetupStep) {
        refreshSetupPanel();       // 20261031 ZJH 重摆当前步的面板
        placeSetupRightColumn();   // 20260925 ZJH B8：②④ 步右栏换成这一步的面板，其余步换回属性面板
    });

    connect(m_pTopBar, &TopBar::themeToggleClicked, &Theme::instance(), &Theme::toggle);  // 20261031 ZJH 顶栏主题切换
    // 20260916 ZJH 用户要求：无标题栏 + 全屏之后，退出只剩这颗按钮（Alt+F4 仍可用）。先问一句——产线画面误触一下就退出
    // 太贵；确认后走 close()，closeEvent 里的关窗自动存 / 关联窗口一起关照旧
    connect(m_pTopBar, &TopBar::exitClicked, this, [this] {
        // 20260916 ZJH 按钮显式给中文：进程没装 Qt 翻译，标准按钮是英文 Yes/No
        QMessageBox box(QMessageBox::Question, tr("退出 Quartz"), tr("确定退出？运行中的工位会停下来。"), QMessageBox::NoButton, this);
        QPushButton* pQuit = box.addButton(tr("退出"), QMessageBox::AcceptRole);  // 20261031 ZJH 「退出」按钮
        setButtonTone(pQuit, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：退出会停下运行中的工位——红描边红字
        QPushButton* pStay = box.addButton(tr("取消"), QMessageBox::RejectRole);  // 20261031 ZJH 「取消」按钮
        box.setDefaultButton(pStay);                // 20261031 ZJH 回车默认取消
        box.exec();  // 20261031 ZJH 模态问一句
        if (box.clickedButton() == pQuit) close();  // 20261031 ZJH 点了退出才关窗
    });
    // 20260907 ZJH 编辑流程：信号转信号直连，U1-b 接入编辑器之前 main.cpp 暂接一个提示（见 RunWindow.h 类头注释）
    // 20260914 ZJH M1-T1：原来是信号转信号（纯转发）。现在要过一道 Run 态闸，只能改成 lambda——
    // 这正是"第一道闸不够"的实例：顶栏那个按钮在 Run 态已经被藏起来了，但它仍然可以被程序化 click()，
    // 而且将来若有人给「编辑流程」加一个快捷键，那条路根本不经过按钮
    connect(m_pTopBar, &TopBar::editFlowClicked, this, [this] {
        if (!guardSetupOnly(tr("编辑流程"))) return;  // 20261031 ZJH 只在调机态
        if (!PermGuard::instance().require(Capability::EditFlow)) return;   // 20260915 ZJH M8-T1
        emit editFlowRequested();                 // 20261031 ZJH 请组合根开流程编辑
    });
    // 20260915 ZJH M8-T1：系统设置要「系统设置」能力；登录/注销纯转发给组合根
    // 20261027 ZJH P2-h2：不再发给组合根开对话框——切到系统设置页（openSystemSettings 过权限门）
    connect(m_pTopBar, &TopBar::settingsClicked, this, [this] { openSystemSettings(static_cast<int>(SystemSettingsPage::Section::General)); });
    // 20261109 ZJH CPK 统计 P3：顶栏「统计」→ 统计页（工位留着页上原来选的；头一回选第一个有统计项的）
    connect(m_pTopBar, &TopBar::statsClicked, this, [this] { openCpkStatsPage(); });
    // 20260915 ZJH M8-T4（U-08）：版本 chip 与关于框。信息只读、不碰方案，不过权限门；本窗口自己开，不用绕组合根
    m_pTopBar->setVersionText(versionChipText(collectAboutInfo()));
    // 20261031 ZJH 顶栏「关于」：本窗口自己开关于框
    connect(m_pTopBar, &TopBar::aboutClicked, this, [this] {
        AboutDialog dlg(collectAboutInfo(), this);  // 20261031 ZJH 关于框，信息现取
        dlg.exec();  // 20261031 ZJH 模态显示
    });
    connect(m_pTopBar, &TopBar::loginClicked, this, &RunWindow::loginRequested);  // 20261031 ZJH 顶栏登录直接转给组合根
    // 20260909 ZJH U1-d Task 6：「模板设置」不能像上一条那样信号转信号——要把 RailBar 此刻选中的工位/节点
    // 补进去（顶栏不认识 RailBar）。空节点名时就地返回：按钮此刻本该是禁用的（onStationSelected/onNodeSelected
    // 两处按 currentNode() 现算），这一支是给"别的代码路径改动了选中态、按钮却还亮着"留的兜底——真放空节点名
    // 出去，设置窗口会拿它去查方案、查不到再弹一句"该节点尚未应用到运行"，那句话对着一个根本没选节点的用户
    // 是答非所问
    // 20260915 ZJH M5-T2：「标定」。与「模板设置」同一道闸；没选工位就提示（向导是按工位做的）
    connect(m_pTopBar, &TopBar::calibClicked, this, [this] {
        // 20260923 ZJH 改问 effectiveStation：调机态左栏已经没有工位栏了，见头文件那段
        requestCalibration(effectiveStation());   // 20261026 ZJH P2-c3：两道闸抽进 requestCalibration（图像源页「去标定…」也走它）
    });
    // 20260929 ZJH M9 C4b：「设备」入口——两道闸同标定（调机态 + 设备设置权限），过了让组合根开设备窗口
    connect(m_pTopBar, &TopBar::deviceClicked, this, [this] {
        if (!guardSetupOnly(tr("改设备设置"))) return;  // 20261031 ZJH 只在调机态
        if (!PermGuard::instance().require(Capability::EditDevice)) return;  // 20261031 ZJH 要设备设置权限
        if (m_devicePage.p) setSetupPage(6);   // 20261027 ZJH P2-h3：挂成了页——切过去（不再开顶层窗口）
        else emit deviceRequested();           // 20261031 ZJH 没挂成页的宿主：请组合根开设备窗口
    });
    // 20260930 ZJH P2：两态共用一份实现（requestNodeSetup），原先这里第一句是 guardSetupOnly——生产态已放开，见那里
    // 20261111 ZJH S5：requestNodeSetup 早就不开窗口了（进调机态、把节点摆到模板页 / 工作台），节点设置窗口整窗退役后这个名字只是历史遗留
    connect(m_pTopBar, &TopBar::nodeSetupClicked, this, [this] { requestNodeSetup(effectiveStation(), effectiveNode()); });

    // 20260907 ZJH T5 终审 I3：顶栏运行态 chip 的常规刷新点只有两处——setRunControl 注入时刷一次、onFlushed
    // 每条记录到达时顺手刷一次（onFlushed 末尾那句）。装配器自行停机（比如某工位反复异常触发看门狗后自我停机，不经过
    // onToggleRun 这条用户点按钮的路径）时记录流同时断掉，onFlushed 从此不再执行，它末尾那句也就再也不会跑，
    // chip 会一直停留在「运行中」的假象上。独立 1 秒心跳兜底：不管有没有新记录到达，每秒现问一次 m_fnIsRunning()
    // 并同步顶栏——onFlushed 末尾那句不删（有记录时它更及时，心跳只管"完全没有记录了"这种极端场景）。
    // 定时器父对象是 this，随窗口一起构造/销毁，不需要在析构函数里手动 stop()/delete
    auto* pRunStateTimer = new QTimer(this);
    m_uptime.start();   // 20260925 ZJH A8：底栏「已运行」从主窗口建好这一刻算起（开机后几百毫秒，够用）
    // 20261031 ZJH 每秒心跳：刷产线运行态与底栏健康读数
    connect(pRunStateTimer, &QTimer::timeout, this, [this] {
        refreshLineState();      // 20261015 ZJH Q13a-T3：现问产线运行时（原来现问 m_fnIsRunning）
        refreshFooterHealth();   // 20260925 ZJH A8：同一个 1 秒心跳顺带刷底栏的健康读数与「停用 N」
    });
    pRunStateTimer->start(1000);  // 20261031 ZJH 每 1000 毫秒一跳
    refreshFooterHealth();   // 开机头一秒也别空着
    // 20260925 ZJH B6：闲置检查单独一个 10 秒定时器——量的是全系统键鼠闲置（GetLastInputInfo），分钟级的事，
    // 不必挤进 1 秒心跳；也不装全局事件过滤器（每个事件都过一遍，白花开销）
    auto* pIdleTimer = new QTimer(this);
    connect(pIdleTimer, &QTimer::timeout, this, &RunWindow::checkIdle);  // 20261031 ZJH 到点做一次闲置检查
    pIdleTimer->start(10000);  // 20261031 ZJH 每 10 秒一次

    // 20260907 ZJH U1-a 决议：records（插件加载明细）不再单独开一块面板/对话框显示——旧版状态栏基串与悬浮
    // 插件表在五区布局里都没有容身之处，聚合成一句「已加载 N 跳过 M」挂在方案 chip 的 tooltip 上
    // 20260914 ZJH M1-T2：这句话存成成员。换型之后要重新挂一次（setSolutionName 会把 tooltip 一起换掉），
    // 而 records 是构造参数、那时已经不在手边；插件是进程级的、换方案不会变，存一次够用
    int nLoaded = 0;
    for (const vision::PluginRecord& rec : records) {  // 20261031 ZJH 逐个插件记录
        if (rec.bLoaded) ++nLoaded;                    // 20261031 ZJH 数加载成功的
    }
    m_strPluginSummary = tr("插件 已加载 %1 跳过 %2").arg(nLoaded).arg(records.size() - nLoaded);  // 20261031 ZJH 方案名悬停里那句插件汇总

    rebuildForNewSolution();  // 20261031 ZJH 按当前方案铺工位、网格、左栏

    // 20260914 ZJH M1-T1（D1）：按持久化的启动态把界面摆好。**排在构造函数最末**——applyAppMode 会碰
    // 左右两个栈、顶栏、导航，它们必须全部建好接好；也排在铺工位之后，那样 Setup 态第一次算 facts
    // 时读到的就是真实的工位/节点数，而不是一份还没铺的空表。
    // 20260914 ZJH 这一段**留在构造函数里、不进 rebuildForNewSolution**：换型不该把用户从调机态踢回生产态
    // ——他多半正是为了试另一份方案才切过去的（D1a 那条裁定的同一条理由：换型与"在哪个态"正交）
    AppMode::instance().setMode(AppMode::loadStartupMode());
    applyAppMode(AppMode::instance().mode());   // setMode 若与当前值相同不会发信号，这里显式摆一次
    // 20260925 ZJH A2：按上次的态恢复之后，立刻按**此刻的身份**核一次。开机身份是操作员
    //（main.cpp 随后还会 logout 一次，那一下经 userChanged 再核一遍），上次停在调机态也不能就这么起来
    enforceModeForRole();
}

// 20261031 ZJH 按此刻的方案整块重铺界面：清旧方案的缓存与计数，重建网格、左栏、绑定控件与各面板
void RunWindow::rebuildForNewSolution(const QString& strDropHint) {
    closeInPlaceTemplate();   // 20261011 ZJH Q3-T6：换型 / 重铺 → 现场改模板收起
    m_strLastPatrol.clear();   // 20261019 ZJH Q14b 评审 A-M1：上一次巡检的结论是旧方案的工位，不留在按钮悬停里
    m_mapPatrolBlock.clear();  // 20261019 ZJH Q14b 评审 A-S1：工位表变了，巡不巡得了重算
    // 20260925 ZJH A8：离线名单里**不在新方案里**的相机删掉——它们不会再发恢复事件，留着顶栏就永远红；
    // 仍在新方案里的保留：换型不等于相机恢复了，它的新监视者还会接着报
    for (auto it = m_mapCamOffline.begin(); it != m_mapCamOffline.end();) {
        if (!m_solution.cameras.contains(it.key())) it = m_mapCamOffline.erase(it);  // 20261031 ZJH 新方案里没有这台相机：从离线名单删掉
        else ++it;  // 20261031 ZJH 还在新方案里：保留
    }
    // 20260922 ZJH 窗口收敛：换方案之后编辑区必须重读。**强制**——新旧方案的工位名很可能一模一样
    // （同一条产线换个配方），只比工位名会判成"没变"而留着旧流程，那是最难发现的一种错
    // 20261007 ZJH P2-5a 评审 m2：强制重读挪到**左栏按新方案重铺之后**——原来排在这里，拿的是左栏里的旧工位（新方案里可能没了）载出一份空流程；
    // 前面还先调了编辑器的工位下拉刷新，当前工位没了时它就地换工位、发 stationSwitched（宿主路径不该发），草稿被静默换掉、
    // 「草稿已作废」那句再也说不出来。现在这里只记下「欠一次强制重读」与要说的话，左栏重铺时发的 stationSelected 那一路兑现
    //（调机态：按左栏的新当前工位强制重读，下拉在重读里按新方案重填；生产态：记账，进调机态时兑现）
    m_bFlowReloadPending = true;                                                                    // 20261007 ZJH 欠一次强制重读
    m_strFlowDropHint = strDropHint;                                                                // 20261102 ZJH 评审 m9：丢了草稿时说的话由调用方给（换型 / 工位整批重铺各说各的）
    // 20260914 ZJH M1-T2：构造函数里"按方案铺工位"那一段抽成方法，换型成功后要原样再走一遍。
    // 抄两遍必然分叉——而分叉的那一半是换型路径，它跑得远比启动路径少，出了错很久才会被发现。
    // 20260914 ZJH 换型时旧方案的缓存与计数**必须清**：旧方案的工位名在新方案里多半根本不存在，
    // 留着就是一堆点了没反应的行；更糟的是同名不同义的工位会拿旧记录去画新流程的画面
    m_mapLatest.clear();
    m_mapCounter.clear();       // 20261031 ZJH 各工位累计计数清空
    m_mapTileCurrent.clear();   // 20261026 ZJH P2-e2b 评审 I1：合格格此刻是谁也作废（缓存清了，同名位置工位还在，留着会点格子选到没帧的那个）
    m_trends.clear();   // 20261019 ZJH Q14e：趋势缓存也属于旧方案（登记留着：摆面板时按新方案重登）
    // 20260925 ZJH P3 复查 R8：图集统计、产线实测快照、总表的撤回记录都属于旧配方——同名工位同名节点照样对得上，
    // 不清的话总表拿别的产品的实测给新配方定限、「撤回本页改动」把旧配方的原值写进新配方
    m_mapImageSetStats.clear();
    m_mapLineSnapshot.clear();  // 20261031 ZJH 产线实测快照清空
    if (m_pLimitSheet) m_pLimitSheet->resetUndo();  // 20261031 ZJH 上下限总表的撤回记录清空
    // 20261109 ZJH CPK 统计 P1：换了方案 / 配方（统计项、规格都可能换了）——页签按新方案从记录库异步回填，设置页按新方案重读
    if (m_pCpkStore) m_pCpkStore->reload();
    if (m_pCpkSettings) m_pCpkSettings->refresh();
    if (m_pCpkSettingsAsm) m_pCpkSettingsAsm->refresh();   // 20261109 ZJH P2：对位那一块同样按新方案重读
    if (m_pCpkStatsPage) m_pCpkStatsPage->reloadSolution();   // 20261109 ZJH P3：统计页（工位表、当前配方、设置块；开着就重查）

    // 20260904 ZJH 窄栏只装本地执行的工位（strExecutor=="local"）；从机工位（strExecutor=="slave:xxx"）不在本机
    // 界面上跑，S3/S4 才有从机自己的画面。空方案时 lstStations 为空，setStations 内部处理为窄栏留空、不发信号
    QStringList lstStations;
    // 20261026 ZJH P2-e2：网格的格子另由 planGridTiles 按方案算（触发方式的文字、装配 / 记录工位不占格、多相机工位每台一格都在那里；
    // 原来这里与左栏同一个循环收「有图的工位 + 触发文字」两张表），这里只收左栏的工位
    for (const vision::StationDef& station : m_solution.stations) {
        if (station.strExecutor != QStringLiteral("local")) continue;  // 20261031 ZJH 从机工位不进本机左栏
        lstStations << station.strName;  // 20261031 ZJH 本机工位收进来
    }
    // 20260907 ZJH 顺序要紧：网格必须在左栏之前铺好。m_pRail->setStations() 对非空方案会**同步** emit
    // stationSelected(第一个工位)（RailBar::setStations 末尾的显式补发），那一条立刻走进本类的
    // onStationSelected，而该槽会调 m_pGrid->setSelected()/replayStationFromCache()——网格此刻若还是空的，
    // 第一个工位的外框与初始画面就都落空了，要等用户手动点一次才补上
    applyGridTiles(currentGridPlan());   // 20261011 ZJH Q3-T5 网格只摆有图的格（20261026 ZJH P2-e2：多相机工位每台一格）
    m_pRail->setStations(lstStations);                   // 20261031 ZJH 左栏按新方案重铺，并同步选中第一个工位
    // 20261007 ZJH P2-5a 评审 m2：左栏重铺之后统一兑现一次（左栏非空时 setStations 已经同步发过 stationSelected → syncFlowEditorStation，
    // 那一次按新当前工位强制重读并清了账，这里就什么都不做；空方案左栏不发信号，这里兜底把编辑区重读成空、下拉清空）
    syncFlowEditorStation(false);                                                                   // 20261007 ZJH 欠着就兑现（不欠是空操作）
    if (m_pFlowEditor) m_pFlowEditor->refreshStationList();                                         // 20261007 ZJH B7：下拉按新方案重填（只重填，不重载不发信号）

    m_pTopBar->setSolutionName(m_solution.strName, m_strPluginSummary);  // 20261031 ZJH 顶栏方案名与插件汇总
    refreshProtectionMarks();   // 20261011 ZJH Q2c-T11：「已保护」与编辑器顶栏方案名
    // 20261011 ZJH Q3-T5：没被人改过的出厂布局随方案里有没有装配工位换成对应那套（不落盘；人改过的不动）
    // 20261019 ZJH Q14a：同一条规则搬到画面文档上（某个视图与某套出厂一模一样才换）
    // 20261104 ZJH 调机界面重排 P4：从收到的原样重新适配（不从适配过的 m_uiDoc：没存过布局的那份在装配方案里是装配出厂，装配工位删光后要回到新出厂、不是带左栏的老出厂）
    m_uiDoc = adaptUiDocToSolution(m_uiDocSource, solutionHasAssembly());   // 20261019 ZJH 换成适配后的文档（没被人改过的出厂随方案换；人改过的原样）
    // 20261019 ZJH 评审 A-M11：方案重铺了，实例一律拆掉重建——图像显示的抬头（触发方式）与绑的工位要按新方案；原来文档没变就不重建，抬头停在旧方案
    dropBoundWidgets();
    // 20261019 ZJH 生产态：实例刚拆掉，当场按当前角色重摆（重建实例）。调机态：实例本来就藏着，进生产态时 applyPanels 再建——
    // 这里重摆会把调机态整套重排、抢走正在打字的编辑框的焦点（装配向导「打着字时回读」两组用例跑出来的）
    if (AppMode::instance().mode() == AppMode::Mode::Run) applyRoleView();
    m_tplFails.clear();         // 20261011 ZJH Q3-T5 换型 / 重铺：连续定位失败从头数
    refreshTemplateWatch();     // 20261011 ZJH Q3-T5 关注的节点按新方案的模板条目
    if (m_pTplService) m_pTplService->invalidate();   // 20261015 ZJH Q12c-T3 换型 / 重铺：在读的那次是旧方案的快照，到了也丢，按新方案补读
    followDashboardStation();   // 20261011 ZJH Q3-T5 看板跟上（方案里的装配工位可能变了）
    notifyTemplatesChanged();   // 20261011 ZJH Q3-T5 两块面板按新方案重算
    if (m_pAsmWizard) {         // 20261031 ZJH 有六步页
        m_pAsmWizard->solutionChanged();   // 20261011 ZJH Q2e-T6：对着的工位读回方案里那份（工位没了就不再对着它）
    }
    // 20260914 ZJH 调机态下工位/节点数变了，五步导航的状态跟着变。构造期这一句也会跑到，那时 m_pNav
    // 已经建好（它在分割器那一段就 new 出来了），不会空指针
    if (AppMode::instance().mode() == AppMode::Mode::Setup) {
        refreshSetupFacts();         // 20261031 ZJH 五步导航事实重摘
        refreshSetupPanel();         // 20261031 ZJH 当前步面板重摆
        refreshSetupStationList();   // 20261024 ZJH P2-a3 评审：删到一个工位都不剩时左栏没人发切工位信号——这里补一次（列表、个数、删除按钮跟上）
    }
}

// 20261024 ZJH P2-a4：配方下拉与方案下拉共用的那一份换型（原来是配方下拉 recipeIndexSelected 里的 lambda，原样搬出来）：
// 权限闸 → 点的就是当前那份不做 → 产线闸 → 编辑器草稿了断 → 确认窗（缺省「取消」）→ 再核一次产线闸 → switchTo；失败说原因、下拉拨回
// 20261031 ZJH 换到某份配方：验权、产线闸、草稿了断、确认后切过去，同方案内的切换登记成一步撤销
void RunWindow::requestRecipeSwitch(const vision::RecipeInfo& targetIn) {
    // 20260925 ZJH 拷一份目标：下面的对话框期间可能有别处 rescan，vec 的引用会失效
    // 20261024 ZJH P2-a4 评审：挪到第一行——targetIn 指着 recipes() / m_vecShownRecipes 里面，require 弹登录框的那段事件循环里 rescan 就悬空
    const vision::RecipeInfo target = targetIn;
    if (!m_pRecipes) return;  // 20261031 ZJH 没接换型管理器
    if (!PermGuard::instance().require(Capability::SwitchRecipe)) { refreshRecipeCombo(); return; }   // 20260915 ZJH M8-T1：操作员本来就有；留这道闸是为了将来收紧
    const auto& vec = m_pRecipes->recipes();  // 20261031 ZJH 方案库的配方表
    // 20260914 ZJH 选中的就是当前那份：什么都不做。换型会停产线，"点了一下自己"不该付这个代价
    if (target.nRecipeNo == m_pRecipes->currentRecipeNo()) return;
    // 20261031 ZJH 下拉里配方的显示格式：编号与名字
    auto labelOf = [](const vision::RecipeInfo& info) {
        return QStringLiteral("%1 · %2").arg(info.nRecipeNo).arg(info.strName);   // 与下拉同一格式
    };
    QString strFromLabel = QFileInfo(m_pRecipes->currentPath()).completeBaseName();  // 20261031 ZJH 缺省用当前配方的文件名
    // 20261024 ZJH P2-a2 评审次要：临时空方案没有路径（确认框原来写成「从「」切换到…」）——用它的名字（「（没有打开方案）」这类）
    if (strFromLabel.isEmpty()) strFromLabel = m_solution.strName;
    for (const vision::RecipeInfo& info : vec) {  // 20261031 ZJH 在表里找当前那份
        if (info.nRecipeNo == m_pRecipes->currentRecipeNo()) { strFromLabel = labelOf(info); break; }  // 20261031 ZJH 找到就用它的显示格式
    }

    // 20261015 ZJH Q13a-T3：受 PLC 控制时界面换型要先接管（写入权限，设计 §5）；产线运行时在忙（优雅停止在等）、停机了也不换
    {
        QString strWhy;   // 20261015 ZJH 不能换的原因
        if (!lineAllowsRecipeSwitch(&strWhy)) {  // 20261031 ZJH 产线不允许换型
            m_pFooter->showHint(strWhy, 6000);   // 20261031 ZJH 底栏说原因
            refreshRecipeCombo();   // 20261015 ZJH 下拉拨回正在跑的那一份
            return;                 // 20261031 ZJH 不换
        }
    }
    // 20260925 ZJH A1 ④：调机态下编辑器的草稿先有个了断（应用 / 丢弃 / 取消），**放在确认窗之前**：
    // 应用会让方案变脏，确认窗里那句「会先保存」要按应用之后的状态写才是真话。
    // 不处理的话：换型后同名工位不重载，A 配方的草稿会原样留在 B 配方的画布上
    if (m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup
        && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) {
        refreshRecipeCombo();   // 取消：下拉拨回正在跑的那一份
        return;                 // 20261031 ZJH 不换
    }

    // 20260925 ZJH A1 ②：**确认窗**。原先一选就停线换型，而 Qt 的下拉未展开时滚轮、方向键都会发
    // activated——鼠标从顶栏划过去就可能换错配方测件。下拉本身已挡掉滚轮与键盘（TopBar），这是第二道闸。
    // 默认按钮给「取消」、Esc 也是取消：误触的安全出口必须是那个不停线的选项。
    // 确认窗只放在这个手动入口，不放进 RecipeManager::switchTo——以后 PLC 按编号远程换型不能被它挡住
    // 20261102 ZJH 第 1 刀 A10（docs/界面与原型操作对照-2026-11-02.md）：先按路径读一眼目标配方（不切过去），查里面没训练的模板工具——
    // 在跑时切完会自动重启、绕过顶栏「启动」那道 P4-6 确认，一开线就一直判 NG；读不进就不点名（真换型时会照常报读不进）
    // 20261112 ZJH P1c S1：目标配方里有「启用着却没训练」的多模板份——换过去装参数会失败、开不了线：不给「仍然切换」，说清原因后拦住（下拉拨回正在跑的那一份）
    const QStringList lstBrokenTo = enabledUntrainedTemplatesInRecipe(target.strPath, m_registry, m_strRecipeDir);
    // 20261112 ZJH 遗留修 2：原来只能拦住，界面上就再也进不去那份配方（训练要先换过去、换过去又被拦）——给一条出路：
    // 「停用这几份后切换」。停用放在下面的换型确认与产线复核都过了之后才做（取消换型就不动目标配方）
    bool bDisableBrokenFirst = false;   // 20261112 ZJH 换之前要不要先在目标配方里停用这几份
    if (!lstBrokenTo.isEmpty()) {
        if (!showEnabledUntrainedBlock(lstBrokenTo, true)) {
            refreshRecipeCombo();   // 20261112 ZJH 下拉拨回正在跑的那一份
            return;                 // 20261112 ZJH 不换
        }
        bDisableBrokenFirst = true;   // 20261112 ZJH 用户选了停用后切换
    }
    const QStringList lstUntrainedTo = untrainedTemplateNodesInRecipe(target.strPath, m_registry, m_strRecipeDir);
    QMessageBox box(this);
    box.setWindowTitle(tr("切换配方"));  // 20261031 ZJH 确认框标题
    box.setIcon(QMessageBox::Question);  // 20261031 ZJH 问号图标
    // 20261015 ZJH Q13b 评审 A-C2：开机退回的临时空方案换型前不存（组合根的存盘器跳过它）——不能说「会先保存」
    box.setText(vision::recipeSwitchPrompt(strFromLabel, labelOf(target), target.strFlow,
                                           m_solution.isDirty() && !vision::isBootFallback(m_solution), lineRunning(), lstUntrainedTo));   // 20261015 ZJH （续上一行：有改动且不是临时空方案才说会先存）；20261102 ZJH 点名没训练的
    // 20261102 ZJH 第 1 刀 A10：有没训练的工具时按钮写「仍然切换」（同开线前「仍然启动」），缺省照旧是取消
    QPushButton* pGo = box.addButton(lstUntrainedTo.isEmpty() ? tr("切换") : tr("仍然切换"), QMessageBox::AcceptRole);  // 20261031 ZJH 「切换」按钮
    QPushButton* pCancel = box.addButton(tr("取消"), QMessageBox::RejectRole);  // 20261031 ZJH 「取消」按钮
    box.setDefaultButton(pCancel);  // 20261031 ZJH 回车默认取消
    box.setEscapeButton(pCancel);   // 20261031 ZJH Esc 也是取消
    box.exec();                     // 20261031 ZJH 模态问一句
    if (box.clickedButton() != pGo) {  // 20261031 ZJH 没点「切换」
        // 20260925 ZJH 取消/关窗：下拉**立刻拨回**当前在跑的那一份。任何时候都不能出现
        // "下拉显示乙、实际跑甲"（下面失败分支注释里那条原则），那比误换型还难发现
        refreshRecipeCombo();
        return;  // 20261031 ZJH 不换
    }
    // 20261015 ZJH Q13a 评审 A-I5：确认框开着的时候事件循环照转——PLC 的命令（停机、复位）、闲置自动登出（交还）都可能已经发生，复核一次
    {
        QString strWhy;   // 20261015 ZJH 不能换的原因
        if (!lineAllowsRecipeSwitch(&strWhy)) {  // 20261031 ZJH 确认期间情形变了，产线不允许换型
            m_pFooter->showHint(strWhy, 6000);   // 20261031 ZJH 底栏说原因
            refreshRecipeCombo();                // 20261031 ZJH 下拉拨回正在跑的那一份
            return;  // 20261031 ZJH 不换
        }
    }
    if (bDisableBrokenFirst) {   // 20261112 ZJH 遗留修 2：在目标配方里把启用着却没训练的那几份停用、存回去（换过去之后训练好再启用）
        QString strDisableErr;   // 20261112 ZJH 停不了的原因
        const int nDisabled = disableEnabledUntrainedTemplatesInRecipe(target.strPath, m_registry, m_strRecipeDir, &strDisableErr);
        if (nDisabled < 0) {     // 20261112 ZJH 读不进 / 存不下：不换
            m_pFooter->showHint(tr("目标配方里的模板停用不了：%1").arg(strDisableErr), 8000);   // 20261112 ZJH 底栏说原因
            refreshRecipeCombo();   // 20261112 ZJH 下拉拨回正在跑的那一份
            return;                 // 20261112 ZJH 不换
        }
        m_pFooter->showHint(tr("已在目标配方里停用 %1 份没训练的模板：换过去后训练好再启用").arg(nDisabled), 8000);   // 20261112 ZJH 说做了什么
    }
    // 20261025 ZJH P2-b2b：换之前记下从哪来、这一步之前的方案；临时空方案 / 老的单文件方案不算一个可撤的方案（流程记空 → 换成了清栈）
    const QString strFromPath = m_pRecipes->currentPath();
    const QString strFromFlow = undoFlowIdentity();  // 20261031 ZJH 换之前的流程身份
    const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();  // 20261031 ZJH 换之前的方案快照
    QString strErr;           // 20261031 ZJH 换型失败原因
    bool bSwitched = false;   // 20261025 ZJH 换成了没有
    {
        const QScopedValueRollback<bool> guardOwn(m_bOwnRecipeSwitch, true);   // 20261025 ZJH 自己换的（换型信号那头不清栈）
        bSwitched = m_pRecipes->switchTo(target.nRecipeNo, &strErr);           // 20261031 ZJH 按编号切过去
    }
    if (!bSwitched) {  // 20261031 ZJH 换型失败
        // 20260914 ZJH 换型失败：把原因原样摆出来（RecipeManager 已经把"是否连回滚也失败"写进去了），
        // 并把下拉的选中项**拨回当前方案**——不拨回来的话，下拉显示的是乙方案而实际在跑甲方案，
        // 那比失败本身更危险：操作员会以为已经换过去了
        m_pFooter->showHint(strErr, 8000);
        refreshRecipeCombo();  // 20261031 ZJH 下拉拨回正在跑的那一份
        return;                // 20261031 ZJH 不登记
    }
    // 20261025 ZJH P2-b2b：同一方案里换的进栈；换型成功那句底栏提示带「撤销这一步」（换到别的方案：清栈那句接在后面，不盖掉换型那句）
    const RecipeStepOutcome eOut = recordRecipeStep(tr("切配方「%1」→「%2」").arg(strFromLabel, labelOf(target)), strFromPath, strFromFlow, baBefore, false);
    if (eOut == RecipeStepOutcome::Recorded) hintUndoable(m_pFooter->hintText(), 12000, true);  // 20261031 ZJH 登记成了：底栏带「撤销这一步」
    else if (eOut == RecipeStepOutcome::ClearedOld) m_pFooter->showHint(m_pFooter->hintText() + tr("；换了方案，之前的撤销记录已作废"), 12000);  // 20261031 ZJH 换了方案、旧栈作废：补一句
}

// 20261031 ZJH 撤销用的流程身份：分层配方的流程名，临时空方案与老单文件方案为空
QString RunWindow::undoFlowIdentity() const {
    // 20261025 ZJH 评审 8：老的单文件方案 flowNameOf 会退回方案名（两份同名的单文件方案会被当成同一个）——按「是不是分层配方」判
    if (vision::isBootFallback(m_solution) || !vision::isRecipeLayered(m_solution)) return QString();
    return vision::flowNameOf(m_solution);  // 20261031 ZJH 分层配方的流程名
}

// 20261031 ZJH 一次切配方做完后决定撤销栈怎么办：同方案内登记成可撤的一步，换了方案或在生产态就清栈
RunWindow::RecipeStepOutcome RunWindow::recordRecipeStep(const QString& strText, const QString& strFromPath, const QString& strFromFlow,
                                                         const QByteArray& baBefore, bool bForked) {
    if (!m_pUndoSession || !m_pRecipes) return RecipeStepOutcome::None;   // 20261025 ZJH 没有会话 / 方案库
    const bool bHad = m_pUndoSession->stack()->count() > 0;               // 20261025 ZJH 栈里原来有没有东西（清了要不要说）
    // 20261025 ZJH 评审 4：生产态换的配方不登记（生产态不进栈、底栏不挂撤不了的按钮）；之前的步属于换之前那份——静默作废，回调机态没东西可撤
    if (AppMode::instance().mode() != AppMode::Mode::Setup) {
        m_pUndoSession->clear(QString());           // 20261031 ZJH 静默清栈
        return bHad ? RecipeStepOutcome::ClearedOld : RecipeStepOutcome::None;  // 20261031 ZJH 原来有步就告诉调用方旧栈作废了
    }
    const QString strToFlow = undoFlowIdentity();   // 20261025 ZJH 换过去的方案（流程）
    // 20261025 ZJH 换到了别的方案（流程不同、老的单文件方案、从临时空方案出来）：栈里的步属于上一个方案——清栈（P2b-1；静默，调用方接在底栏提示后面）
    if (strFromPath.isEmpty() || strFromFlow.isEmpty() || strFromFlow != strToFlow) {
        m_pUndoSession->clear(QString());           // 20261031 ZJH 静默清栈
        return bHad ? RecipeStepOutcome::ClearedOld : RecipeStepOutcome::None;  // 20261031 ZJH 原来有步就告诉调用方旧栈作废了
    }
    const QString strToPath = m_pRecipes->currentPath();             // 20261025 ZJH 换到的那份
    const QByteArray baAfter = m_pUndoSession->stepSnapshot();       // 20261025 ZJH 这一步之后的方案（分出来的那种重做后对齐到它）
    using Policy = vision::RecipeManager::UnsavedPolicy;             // 20261031 ZJH 未存改动的处理策略
    // 20261025 ZJH 撤销：脏则先存当前这份（新配方 / 切到的那份，存它是对的）；分出来的才对齐（照抄时没存的改动在旧配方盘上没有）。
    // 重做：分出来的不存旧配方（评审严重 1：撤销后旧配方带着对齐回来的改动是脏的，缺省「脏则存」会把它存进旧配方——正是照抄要防的事）；
    // 普通切换信盘上（评审 3：对齐会盖掉配方管理之后推进来的合法改动）
    m_pUndoSession->recordAction(strText,
                                 [this, strFromPath, strFromFlow, baBefore, bForked](QString* pWhy) {
                                     return switchRecipeForUndo(strFromPath, strFromFlow, baBefore, bForked, Policy::SaveFirst, false, pWhy);  // 20261031 ZJH 撤销：切回原来那份（20261104 ZJH U3：同方案内，不是切方案）
                                 },
                                 [this, strToPath, strToFlow, baAfter, bForked](QString* pWhy) {
                                     return switchRecipeForUndo(strToPath, strToFlow, baAfter, bForked, bForked ? Policy::AlreadyForked : Policy::SaveFirst, false, pWhy);  // 20261031 ZJH 重做：再切到这份
                                 });
    return RecipeStepOutcome::Recorded;  // 20261031 ZJH 登记成了
}

// 20261104 ZJH U3：新建方案切过去之后决定撤销栈怎么办（见头文件）
RunWindow::RecipeStepOutcome RunWindow::recordNewSolutionStep(const QString& strText, const QString& strFromPath, const QString& strFromFlow) {
    if (!m_pUndoSession || !m_pRecipes) return RecipeStepOutcome::None;   // 20261104 ZJH 没有会话 / 方案库：无从登记
    const bool bHad = m_pUndoSession->stack()->count() > 0;               // 20261104 ZJH 栈里原来有没有东西（清了调用方要说一句）
    // 20261104 ZJH 栈里的步属于建之前那个方案：照旧作废（跨方案保留旧步不做：撤到它们之前要先换回那个方案、换回去又是一步，太绕）。
    // 静默清：调用方把「之前的撤销记录已作废」接在「已新建方案」那句后面（不然那句会被清栈的提示盖掉）
    m_pUndoSession->clear(QString());
    const RecipeStepOutcome eDropped = bHad ? RecipeStepOutcome::ClearedOld : RecipeStepOutcome::None;   // 20261104 ZJH 不登记时交回的结论
    // 20261104 ZJH 生产态建的不登记（同 recordRecipeStep：生产态不进栈、底栏不挂撤不了的按钮）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return eDropped;
    const QString strToFlow = undoFlowIdentity();   // 20261104 ZJH 新方案的流程身份（新建的一定是分层配方；空 = 不该发生，不登记）
    // 20261104 ZJH 建之前没有可回的：开机没有方案（临时空方案没有配方路径）、老的单文件方案（不算一个可撤的方案）——照旧不登记
    if (strFromPath.isEmpty() || strFromFlow.isEmpty() || strToFlow.isEmpty()) return eDropped;
    const QString strToPath = m_pRecipes->currentPath();   // 20261104 ZJH 新方案的第一份配方（重做切回它）
    using Policy = vision::RecipeManager::UnsavedPolicy;   // 20261104 ZJH 未存改动的处理策略
    // 20261104 ZJH 两头都按「脏则存」切、都不对齐快照：撤销时新方案上没存的改动先存进新方案（它是对的去处），旧方案按盘上读回
    //（切到新方案那一下已经把旧方案没存的改动存回它）；重做时旧方案上没存的改动存回旧方案，新方案按盘上读回。
    // 两头都不经 recordRecipeStep（它见流程不同就清栈）、都在 m_bOwnRecipeSwitch 下切（换型信号那头不当外来换型清栈）——撤完栈还在，才重做得回去
    m_pUndoSession->recordAction(strText,
                                 [this, strFromPath, strFromFlow](QString* pWhy) {
                                     return switchRecipeForUndo(strFromPath, strFromFlow, QByteArray(), false, Policy::SaveFirst, true, pWhy);   // 20261104 ZJH 撤销：重新打开建之前那份
                                 },
                                 [this, strToPath, strToFlow](QString* pWhy) {
                                     return switchRecipeForUndo(strToPath, strToFlow, QByteArray(), false, Policy::SaveFirst, true, pWhy);       // 20261104 ZJH 重做：再打开新方案那份
                                 });
    return RecipeStepOutcome::Recorded;   // 20261104 ZJH 登记成了（旧栈有没有被作废由调用方在清之前自己看）
}

// 20261031 ZJH 撤销或重做时切到指定配方：核产线与方案库，切过去后按需对齐到记下的方案
bool RunWindow::switchRecipeForUndo(const QString& strPath, const QString& strFlow, const QByteArray& baAlign, bool bAlign,
                                    vision::RecipeManager::UnsavedPolicy policy, bool bSolution, QString* pWhy) {
    if (pWhy) pWhy->clear();                // 20261031 ZJH 先清空原因
    if (!m_pRecipes || !m_pUndoSession) {   // 20261025 ZJH 方案库 / 会话没了（不该发生）
        if (pWhy) *pWhy = tr("没接方案库");      // 20261031 ZJH 说明原因
        return false;                       // 20261031 ZJH 切不了
    }
    if (!lineAllowsRecipeSwitch(pWhy)) return false;   // 20261025 ZJH 同下拉换型的产线闸（受控没接管、忙、停机）
    if (lineRunning()) {   // 20261025 ZJH 评审 4：下拉换型有确认框（缺省取消），撤销没有——误按一下 Ctrl+Z 不该停线换型
        // 20261104 ZJH U3：切方案（新建方案那一步）指方案下拉——配方下拉只列开着的方案的配方，那里换不到别的方案
        if (pWhy) *pWhy = bSolution ? tr("产线在跑：撤销 / 重做切方案会停线换型——先停线再撤，或在顶栏方案下拉里换")
                                    : tr("产线在跑：撤销 / 重做切配方会停线换型——先停线再撤，或在顶栏配方下拉里换");  // 20261031 ZJH 说明在跑时不切
        return false;      // 20261031 ZJH 切不了
    }
    // 20261025 ZJH 评审 7：按路径认的配方要还是这个方案的（配方管理里删了、改了名、路径被别的配方占了：不切，说清）
    const QString strClean = QDir::cleanPath(strPath);
    const vision::RecipeInfo* pInfo = nullptr;  // 20261031 ZJH 在方案库里找到的那份
    for (const vision::RecipeInfo& info : m_pRecipes->recipes()) {  // 20261031 ZJH 按路径在方案库里找
        if (QDir::cleanPath(info.strPath).compare(strClean, Qt::CaseInsensitive) == 0) { pInfo = &info; break; }  // 20261031 ZJH 路径相同就是它
    }
    if (!pInfo) {  // 20261031 ZJH 方案库里没了
        if (pWhy) *pWhy = tr("配方「%1」已经不在方案库里了（删了，或改了名？）").arg(QFileInfo(strPath).completeBaseName());             // 20261031 ZJH 说明配方没了
        return false;  // 20261031 ZJH 切不了
    }
    // 20261104 ZJH U3：比的是这份配方记下时挂的流程（不是此刻开着的）——新建方案撤 / 重做跨方案切，照样用它认「路径上还是不是那份」
    if (pInfo->strFlow != strFlow) {  // 20261031 ZJH 流程对不上
        if (pWhy) *pWhy = tr("「%1」已经不是这个方案的配方了").arg(QFileInfo(strPath).completeBaseName());  // 20261031 ZJH 说明已不属于这个方案
        return false;                 // 20261031 ZJH 切不了
    }
    // 20261025 ZJH 编辑区草稿先了断（会话撤之前已经同步过；同步不进方案的才会问）
    if (m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) {
        if (pWhy) *pWhy = tr("编辑区里没应用的改动还没了断：先处理掉再撤销 / 重做");  // 20261031 ZJH 说明草稿没了断
        return false;   // 20261031 ZJH 切不了
    }
    bool bOk = false;   // 20261025 ZJH 切成了没有
    {
        const QScopedValueRollback<bool> guardOwn(m_bOwnRecipeSwitch, true);   // 20261025 ZJH 自己换的
        bOk = m_pRecipes->openPath(strPath, pWhy, policy);                     // 20261031 ZJH 打开那份配方
    }
    refreshRecipeCombo();       // 20261031 ZJH 下拉按真实状态刷
    if (!bOk) return false;     // 20261031 ZJH 没切成
    if (!bAlign) return true;   // 20261025 ZJH 普通切换：信盘上读回来的
    // 20261025 ZJH 分出来的：对齐到记下的那份（照抄时没存的改动随新配方走了、旧配方盘上没有——补回来）；变了结构宿主重装
    QString strAlign;
    m_pUndoSession->alignTo(baAlign, &strAlign);  // 20261031 ZJH 对齐到记下的方案
    if (pWhy) *pWhy = strAlign;   // 20261025 ZJH 切成了；对不齐 / 重装没成写告警（空 = 没有）
    return true;                  // 20261031 ZJH 切成了
}

// 20261031 ZJH 接上换型管理器与配方目录：顶栏方案与配方下拉、新建、换型忙态、换型完成都接到本窗口
void RunWindow::setRecipeManager(vision::RecipeManager* pManager, const QString& strRecipeDir) {
    m_pRecipes = pManager;     // 20261031 ZJH 借用组合根的换型管理器
    m_strRecipeDir = strRecipeDir;  // 20261031 ZJH 配方目录
    if (!m_pRecipes) return;   // 20260914 ZJH 没注入：下拉保持隐藏，换型入口整个不存在（headless/测试）
    // 20261024 ZJH P2-a2：有方案库才有「新建方案…」（露不露在 refreshRecipeCombo 里按「没打开方案」定，本函数末尾会调它；
    // 开机没有方案时组合根直接调 showNewSolutionDialog）
    connect(m_pTopBar, &TopBar::newSolutionClicked, this, [this] { showNewSolutionDialog(); });   // 20261024 ZJH 点了：开框
    m_pTopBar->setNewSolutionEntry(true);   // 20261102 ZJH P4-1：接上了方案库：调机态顶栏一直露「新建方案…」（开着方案时也露）

    // 20260914 ZJH 用户在下拉里选了第 nIndex 项 → 换那一份。下标 → 编号的对应在这里查表：
    // 顶栏只知道"用户点了第几个"，编号与路径是方案库的事（TopBar::setRecipes 的分层注释）
    connect(m_pTopBar, &TopBar::recipeIndexSelected, this, [this](int nIndex) {
        // 20261024 ZJH P2-a4：下标对的是配方下拉此刻列的那几份（开着方案时只有这个方案的），不是整个方案库
        if (nIndex < 0 || nIndex >= m_vecShownRecipes.size()) return;
        requestRecipeSwitch(m_vecShownRecipes.at(nIndex));  // 20261031 ZJH 换那一份
    });
    // 20261024 ZJH P2-a4「方案 ▾」选了别的方案：换到它号最小的那份配方（同一份换型：确认窗、产线闸都一样）
    connect(m_pTopBar, &TopBar::solutionIndexSelected, this, [this](int nIndex) {
        if (!m_pRecipes || nIndex < 0 || nIndex >= m_lstSolutionKeys.size()) return;   // 20261031 ZJH 没接管理器或下标越界
        const auto& vecAll = m_pRecipes->recipes();  // 20261031 ZJH 方案库全部配方
        const int nFirst = firstRecipeOfGroup(vecAll, m_lstSolutionKeys.at(nIndex));   // 20261024 ZJH 那个方案的第一份
        if (nFirst < 0) return;                                                         // 20261024 ZJH 没有（不该发生）
        requestRecipeSwitch(vecAll.at(nFirst));      // 20261031 ZJH 换到那个方案的第一份配方
    });
    connect(m_pTopBar, &TopBar::newRecipeClicked, this, [this] { showNewRecipeDialog(); });   // 20261024 ZJH P2-a4「＋ 新建配方…」

    // 20260914 ZJH 换型忙态 → AppMode::busy（界面灰化的唯一出处）+ 禁掉下拉防连点。
    // 这里也是 D1a 那条裁定的兑现处：换型全程 mode() 一个字都不变，换完还在原来那个态
    connect(m_pRecipes, &vision::RecipeManager::switching, this, [this](bool bBusy, const QString& strWhat) {
        m_bRecipeSwitching = bBusy;   // 20261026 ZJH P2-e2 评审 I1：换型中重装出口不刷网格（还是旧配方的缓存，换完整个重铺）
        AppMode::instance().setBusy(bBusy, bBusy ? tr("换型中：%1").arg(strWhat) : QString());  // 20261031 ZJH 换型期间界面整体置灰并说明在换什么
        m_pTopBar->setRecipeSwitchEnabled(!bBusy);  // 20261031 ZJH 换型期间禁掉下拉防连点
        if (bBusy) m_pFooter->showHint(tr("换型中：%1").arg(strWhat), 0);                       // 20261031 ZJH 换型开始：底栏常驻一句
        // 20260925 ZJH P3 复查 R9：showHint(…, 0) 现在是真常驻（原先 0 ms 定时器下一轮就清，「常驻」的几处都一闪而过）。
        // 换型结束收掉「换型中」——只在它还挂着时收，换型成功那句「已换到…」不能被这里擦掉
        else m_pFooter->clearHintIf(tr("换型中："));
    });

    // 20260914 ZJH 换成了：整块界面按新方案重铺。工位表、网格、左栏、缓存全要重来——
    // 旧方案的工位名在新方案里多半根本不存在，留着就是一堆点了没反应的行
    connect(m_pRecipes, &vision::RecipeManager::recipeChanged, this, [this](const vision::RecipeInfo& info) {
        // 20261025 ZJH P2-b2b：不是本窗口自己换的（PLC 按号换型、远程换型）——栈里的步属于换之前那份：清栈（原来组合根那条「换型就清」挪到这里按来源判）
        // 20261104 ZJH U3：撤 / 重做「新建方案」那一步跨方案切（switchRecipeForUndo 里置了 m_bOwnRecipeSwitch）——不走这里清；本窗口自己换的
        //（下拉、新建配方 / 方案、另存为）清不清由各自的登记函数定（recordRecipeStep 见流程不同就清）
        const bool bDropUndo = m_pUndoSession && !m_bOwnRecipeSwitch && m_pUndoSession->stack()->count() > 0;   // 20261025 ZJH 有东西要作废（底栏要说）
        if (m_pUndoSession && !m_bOwnRecipeSwitch) m_pUndoSession->clear(tr("换了配方（PLC / 远程换型），之前的撤销记录已作废"));    // 20261031 ZJH 外部换的型：清栈并说原因
        rebuildForNewSolution();  // 20261031 ZJH 按新方案整块重铺
        fillRecipeCombo();   // 20261015 ZJH Q13b：PLC 准备配方换的型下拉也跟上（原来 setSolutionName 按方案名找、下拉标签是「号 · 名」，永远找不到）
        QString strHint = tr("已切到 %1 号配方「%2」").arg(info.nRecipeNo).arg(info.strName);  // 20261031 ZJH 换型完成那句（20261102 ZJH 第 1 刀 P1d：原写「方案」）
        // 20260925 ZJH A3c（阿丘对照时挖出）：**这份配方里有节点在用规格缺省参数跑**——流程后来加的节点，
        // 旧配方里没有它，换型时按缺省补齐。原先只写一行日志，现场没人看得见：换回老型号，
        // 新加的那个检查项其实是按出厂缺省在判。说出来，并告诉用户怎么消掉（改一个参数即确认）
        const QStringList lstUnset = vision::recipeUnsetNodes(m_solution);
        if (!lstUnset.isEmpty()) {  // 20261031 ZJH 有节点在用缺省参数
            // 20260925 ZJH P1 复查 R5：名单只念前两个再报总数；全名单画布上一眼看得到（琥珀三角）
            strHint += tr("；有节点在用缺省参数（本配方从没设定过）：%1——改它的任一参数即确认")
                           .arg(briefNames(lstUnset));
        }
        // 20260925 ZJH P1 复查 R5：**调机态里换了型，「进调机态那一刻停用了哪些」的快照要按新配方重取**。
        // 不重取的话，回生产态时拿新配方的停用表去比旧配方的快照：新配方里本来就停着的节点被报成
        // 「本次调机新停用」（假警报，喊多了就没人看了），而新配方里真正刚被勾掉的反倒可能被旧快照盖住
        if (m_bSetupApplied) m_lstDisabledAtSetupEntry = disabledNodesOf(m_solution);
        if (bDropUndo) strHint += tr("；不是从这里换的（PLC / 远程换型），之前的撤销记录已作废");   // 20261025 ZJH P2-b2b：清栈那句会被这句盖掉——接在后面说
        m_pFooter->showHint(strHint, lstUnset.isEmpty() && !bDropUndo ? 5000 : 12000);  // 20261031 ZJH 有补充说明时多摆一会
        reapplySolutionLock();   // 20261011 ZJH Q2c-T11 / 评审 F24：换型后只留新方案那把锁；锁着时待在调机态的退回生产态
    });

    // 20260922 ZJH **配方管理**（用户 09-22：「主界面加载的流程没办法删除」，
    // 以及「保留旧配方增加新配方才是正确的」）。在此之前这两件事都只能到文件夹里手工干。
    connect(m_pTopBar, &TopBar::recipeManageClicked, this, [this] {
        if (!m_pRecipes) return;  // 20261031 ZJH 没接换型管理器
        // 两道闸，与「编辑流程」「改节点设置」同一套：先判调机态，再判权限。
        // 按钮本身在生产态是藏着的，但按钮从来不是唯一入口（快捷键、将来某人新加的第三条路）
        if (!guardSetupOnly(tr("管理配方"))) return;
        if (!PermGuard::instance().require(Capability::ManageRecipe)) return;  // 20261031 ZJH 要增删配方能力
        showRecipeManager();  // 20261031 ZJH 打开配方管理页
    });

    refreshRecipeCombo();     // 20261031 ZJH 按方案库灌一次顶栏下拉
}

// 20261031 ZJH 「新建方案」：验权与产线闸后开框，建好两份文件就切过去，成功返回真
bool RunWindow::showNewSolutionDialog() {
    if (!m_pRecipes) return false;              // 20261024 ZJH 没接方案库：没有地方落文件
    if (m_bNewSolutionOpen) return false;       // 20261024 ZJH 评审次要：已经开着一个（开机那一拍与顶栏点击撞上）——不叠第二层
    const QScopedValueRollback<bool> guard(m_bNewSolutionOpen, true);   // 20261024 ZJH 这一次进行中（返回时复位）
    // 20261024 ZJH 闸：建方案是配方管理的事（不判调机态——没有方案时生产态也无事可做，这时只有它能往下走）
    if (!PermGuard::instance().require(Capability::ManageRecipe)) {
        // 20261024 ZJH 评审 A-4：开机自动开框时操作员会先被要登录；取消了要说一句、指出路在哪（原来静默返回）
        m_pFooter->showHint(tr("建方案要「增删配方」权限（工程师）：登录后点顶栏「新建方案…」"), 8000);
        return false;     // 20261031 ZJH 没权限：不开框
    }
    {
        QString strWhy;   // 20261024 ZJH 不能切的原因（受 PLC 控制没接管、产线在忙）
        if (!lineAllowsRecipeSwitch(&strWhy)) {   // 20261024 ZJH 建成就要切过去：同换型的闸，开框前先拦（不白填一张表）
            m_pFooter->showHint(strWhy, 6000);    // 20261031 ZJH 底栏说为什么不能建
            return false;  // 20261031 ZJH 不开框
        }
    }
    // 20261024 ZJH 调机态编辑器的草稿先有个了断（同换型：不了断的话 A 方案的草稿会留在新方案的画布上）
    if (m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) return false;
    // 20261024 ZJH 评审 A-1（严重）：配方目录要在——干净机器 / 新根目录上还没有 recipes/，不建的话框能开、「新建」只剩红字
    {
        QString strDirErr;   // 20261024 ZJH 建不了的原因
        if (!foundation::Paths::ensureDir(m_strRecipeDir, &strDirErr)) {  // 20261031 ZJH 配方目录建不出来
            QMessageBox::warning(this, tr("新建方案"), tr("建不了配方目录 %1：%2").arg(m_strRecipeDir, strDirErr));   // 20261024 ZJH 框还没开：这是第 2 级
            return false;    // 20261031 ZJH 不开框
        }
    }
    // 20261024 ZJH 评审 A-5：落盘交到这里——框开着时事件循环照转（闲置登出、PLC 接管 / 停机），写之前再核一次权限与产线闸（不弹登录：那是第 3 级）。
    // 撤销（P2-b）也在这一侧记
    // 20261104 ZJH U3：撤销要回的那份（建之前开着的配方、它的流程）与新方案的名字——同新建配方评审 6：在真写盘那一刻取（框开着时可能被 PLC 换过型）
    QString strFromPath;    // 20261104 ZJH 建之前开着的那份配方（临时空方案为空）
    QString strFromFlow;    // 20261104 ZJH 建之前的流程身份（临时空方案、老单文件方案为空）
    QString strNewName;     // 20261104 ZJH 新方案的名字（撤销步的名字里用）
    const NewSolutionDialog::CreateFn fnCreate = [this, &strFromPath, &strFromFlow, &strNewName](const vision::Solution& sol, const QString& strRecipe, QString* pPath, QString* pErr) {
        if (!PermGuard::instance().can(Capability::ManageRecipe)) {   // 20261024 ZJH 框开着时登出了
            if (pErr) *pErr = tr("没有「增删配方」权限了（框开着时登出了？）：关掉这个框、登录后再建");  // 20261031 ZJH 说明权限没了
            return false;  // 20261031 ZJH 不写
        }
        if (!lineAllowsRecipeSwitch(pErr)) return false;   // 20261024 ZJH 框开着时 PLC 接管 / 产线在忙：不写（建成就要切）
        strFromPath = m_pRecipes->currentPath();   // 20261104 ZJH U3：从哪一份来（撤销重新打开它）
        strFromFlow = undoFlowIdentity();          // 20261104 ZJH U3：它的流程身份（空 = 没有可回的方案，不进栈）
        strNewName = sol.strName;                  // 20261104 ZJH U3：新方案叫什么
        return writeNewSolution(sol, m_strRecipeDir, strRecipe, pPath, pErr);   // 20261024 ZJH 两份文件（不覆盖、不留半套、记审计）
    };
    NewSolutionDialog dlg(m_solution.cameras, m_strRecipeDir, fnCreate, this);   // 20261024 ZJH 相机目录 = 当前方案的相机
    dlg.setLineRunning(lineRunning());                                             // 20261024 ZJH 在跑：框里提醒会停线
    // 20261102 ZJH P4-2：缺省图像来源——本机真相机插件枚举到设备 = 相机，否则 = 图片文件夹（先用图调；组合根没给探测 = 当没有）
    dlg.setCameraFound(m_fnRealCameraProbe && m_fnRealCameraProbe());
    if (dlg.exec() != QDialog::Accepted) {   // 20261024 ZJH 取消：什么都没写
        if (vision::isBootFallback(m_solution)) m_pFooter->showHint(tr("没有新建方案：顶栏「新建方案…」随时可以再开"), 8000);   // 20261024 ZJH 评审 A-4：没方案时指出路
        return false;                        // 20261031 ZJH 没建
    }
    const QString strPath = dlg.recipePath();   // 20261024 ZJH 两份文件已落盘
    m_pRecipes->rescan(m_strRecipeDir);         // 20261024 ZJH 先进方案库、号写死（ADR 0028）：切过去时配方号才查得到（产线控制块报的 B+18）
    QString strErr;                             // 20261024 ZJH 没切过去的原因
    bool bOpened = false;                       // 20261025 ZJH P2-b2b：切过去了没有
    {
        const QScopedValueRollback<bool> guardOwn(m_bOwnRecipeSwitch, true);   // 20261025 ZJH 自己换的（下面按「新建了方案」清栈；20261104 ZJH U3：清旧步、登记这一步）
        // 20261031 ZJH 打开新方案并切过去；20261104 ZJH U3：缺省「脏则存」——建之前那份没存的改动先存回它，撤销重新打开它时就带着这些改动
        bOpened = m_pRecipes->openPath(strPath, &strErr);
    }
    if (!bOpened) {   // 20261024 ZJH 切过去（停线 → 读 → 装配 → 开线；失败 RecipeManager 已回滚）
        refreshRecipeCombo();   // 20261024 ZJH 下拉跟着方案库变（新的那份已在库里）
        // 20261024 ZJH 评审 A-6：原来只有 10 s 底栏——方案已建好却没切过去，要明确告诉人去哪切（框已关：这是第 2 级）
        QMessageBox::warning(this, tr("新建方案"), tr("方案已经建好（%1），但没切过去：%2\n在顶栏的配方下拉里选它就能切过去。").arg(QFileInfo(strPath).fileName(), strErr));
        return false;       // 20261031 ZJH 建了但没切过去
    }
    refreshRecipeCombo();   // 20261024 ZJH 下拉选中新的那份、「新建方案…」让开
    // 20261025 ZJH P2-b2b：换了方案（P2b-1）——清栈；评审 5：静默清、接在这句后面说（不然「已新建方案」会盖掉清栈那句）
    // 20261104 ZJH U3（推翻 P2b-1 在这一处）：旧方案的步照旧作废，但这一步本身进栈（撤销 = 重新打开建之前那份）——见 recordNewSolutionStep
    const bool bDropUndo = m_pUndoSession && m_pUndoSession->stack()->count() > 0;   // 20261104 ZJH 旧栈有步：底栏要补一句
    const RecipeStepOutcome eOut = recordNewSolutionStep(tr("新建方案「%1」").arg(strNewName), strFromPath, strFromFlow);   // 20261104 ZJH 清旧栈、按需登记
    const bool bRecorded = eOut == RecipeStepOutcome::Recorded;   // 20261104 ZJH 登记上了：底栏带「撤销这一步」
    // 20261031 ZJH 底栏说已新建并切过去，清过栈时补一句；20261104 ZJH U3：登记上了带「撤销这一步」、多摆一会（同新建配方 12 s）
    hintUndoable(tr("已新建方案并切过去：%1").arg(QFileInfo(strPath).fileName()) + (bDropUndo ? tr("；之前的撤销记录已作废") : QString()),
                 bRecorded ? 12000 : (bDropUndo ? 8000 : 5000), bRecorded);
    return true;   // 20261024 ZJH 建成并切过去
}

// 20261031 ZJH 接上组合根加、删、改名工位的钩子，有哪个钩子才露哪颗按钮
void RunWindow::setStationEditHooks(StationEditUiHooks hooks) {
    m_stationHooks = std::move(hooks);   // 20261024 ZJH 记下
    m_pStationList->setAddStationAvailable(static_cast<bool>(m_stationHooks.fnAdd));          // 20261024 ZJH 有加的钩子才露「＋ 加工位」（20261103 ZJH S1b：菜单「加检测工位…」）
    m_pStationList->removeButton()->setVisible(static_cast<bool>(m_stationHooks.fnRemove));   // 20261024 ZJH 有删的钩子才露「删除工位」
    m_pStationList->renameButton()->setVisible(static_cast<bool>(m_stationHooks.fnRename));   // 20261024 ZJH P2-a5：有改名的钩子才露「改名…」（双击没钩子时 onRenameStationClicked 不做）
}

// 20261031 ZJH 顶栏「新建配方」：开框新建一份挂在当前流程上的配方，建好就换过去并登记一步撤销
void RunWindow::showNewRecipeDialog() {
    if (!m_pRecipes || vision::isBootFallback(m_solution)) return;       // 20261024 ZJH 没接方案库 / 没打开方案：没有流程可挂
    if (!guardSetupOnly(tr("新建配方"))) return;                         // 20261024 ZJH 调机态才有
    if (!PermGuard::instance().require(Capability::ManageRecipe)) return;  // 20261024 ZJH 增删配方
    {
        QString strWhy;   // 20261024 ZJH 建好就换过去：同换型的产线闸，开框前先拦（不白填）
        if (!lineAllowsRecipeSwitch(&strWhy)) {  // 20261031 ZJH 产线不允许换型
            m_pFooter->showHint(strWhy, 6000);   // 20261031 ZJH 底栏说原因
            return;       // 20261031 ZJH 不开框
        }
    }
    if (m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) return;   // 20261024 ZJH 草稿先了断（同换型）
    QStringList lstNames;   // 20261024 ZJH 方案库里已有的配方名与文件名（缺省名避开）
    QString strCurName = m_solution.strName;   // 20261024 ZJH 开着的那份的名字（照抄谁）
    for (const vision::RecipeInfo& info : m_pRecipes->recipes()) {     // 20261031 ZJH 逐份配方
        lstNames << info.strName;              // 20261031 ZJH 配方名
        const QString strFile = QFileInfo(info.strPath).fileName();    // 20261031 ZJH 文件名
        lstNames << strFile.left(strFile.indexOf(QLatin1Char('.')));   // 20261024 ZJH 文件名去后缀（不分大小写由 nextFreeName 管）
        if (info.nRecipeNo == m_pRecipes->currentRecipeNo()) strCurName = info.strName;  // 20261031 ZJH 正在跑的那份用它的配方名
    }
    int nStations = 0;   // 20261024 ZJH 顶层工位数（「不用动：N 个工位」）
    for (const vision::StationDef& st : m_solution.stations) {  // 20261031 ZJH 逐个工位
        if (vision::assemblyOwnerOf(st).isEmpty()) ++nStations;  // 20261031 ZJH 不是装配工位生成的才算顶层
    }
    // 20261024 ZJH 写配方交到这里：框开着时事件循环照转（闲置登出、PLC 接管），写之前再核一次（不弹登录：那是第 3 级）
    // 20261025 ZJH P2-b2b：从哪一份来、方案（流程）、这一步之前的方案——评审 6：三样都在真建那一刻取（框开着时事件循环照转，可能被换过型）
    QString strFromPath;
    QString strFromFlow;  // 20261031 ZJH 建之前的流程身份
    QByteArray baBefore;  // 20261031 ZJH 建之前的方案快照
    // 20261031 ZJH 新建框按「新建」时调：再核态与权限，取下撤销用的改前三样后写配方
    const NewRecipeDialog::CreateFn fnCreate = [this, &strFromPath, &strFromFlow, &baBefore](const QString& strName, NewRecipeDialog::RecipeStart eStart, QString* pPath, QString* pErr) {
        if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::ManageRecipe)) {  // 20261031 ZJH 已不在调机态或没了权限
            if (pErr) *pErr = tr("已经不在调机态，或没有「增删配方」权限了（框开着时登出了？）：关掉这个框、重新进调机态再建");  // 20261031 ZJH 说明为什么不建
            return false;  // 20261031 ZJH 不写
        }
        if (!lineAllowsRecipeSwitch(pErr)) return false;   // 20261024 ZJH 建好就要换：产线闸
        strFromPath = m_pRecipes->currentPath();           // 20261031 ZJH 从哪一份来
        strFromFlow = undoFlowIdentity();                  // 20261031 ZJH 流程身份
        if (m_pUndoSession) baBefore = m_pUndoSession->stepSnapshot();   // 20261031 ZJH 改前快照
        return m_pRecipes->saveAsRecipe(strName, pErr, eStart, pPath);   // 20261024 ZJH 照抄 = 另存为；全缺省 = 不写参数
    };
    const QString strPlcHow = m_fnPlcRecipeHow ? m_fnPlcRecipeHow() : QString();   // 20261024 ZJH PLC 怎么按号换型
    NewRecipeDialog dlg(strCurName, lstNames, nStations, strPlcHow, fnCreate, this);  // 20261031 ZJH 新建配方框，本窗口作父
    if (dlg.exec() != QDialog::Accepted) return;   // 20261024 ZJH 取消：什么都没写
    const QString strPath = dlg.recipePath();       // 20261024 ZJH 新配方文件（saveAsRecipe 已重扫、号写死）
    // 20261024 ZJH 照抄：改动已随新配方写走，旧配方不再存一遍（同另存为后切过去）；全缺省：改动属于开着的那份，先存回它
    const auto ePolicy = dlg.start() == NewRecipeDialog::RecipeStart::CopyCurrent ? vision::RecipeManager::UnsavedPolicy::AlreadyForked
                                                                                  : vision::RecipeManager::UnsavedPolicy::SaveFirst;
    QString strErr;   // 20261024 ZJH 没换过去的原因
    bool bOpened = false;   // 20261025 ZJH P2-b2b：换过去了没有
    {
        const QScopedValueRollback<bool> guardOwn(m_bOwnRecipeSwitch, true);   // 20261025 ZJH 自己换的
        bOpened = m_pRecipes->openPath(strPath, &strErr, ePolicy);             // 20261031 ZJH 打开新配方，按策略处理没存的改动
    }
    if (!bOpened) {  // 20261031 ZJH 建了但没换过去
        refreshRecipeCombo();  // 20261031 ZJH 下拉按方案库刷
        QMessageBox::warning(this, tr("新建配方"), tr("配方已经建好（%1），但没换过去：%2\n在顶栏的配方下拉里选它就能换过去。").arg(QFileInfo(strPath).fileName(), strErr));  // 20261031 ZJH 告诉人配方已建好、去下拉里选
        return;             // 20261031 ZJH 不登记
    }
    refreshRecipeCombo();   // 20261024 ZJH 下拉选中新的那份
    QString strHint = tr("已新建配方「%1」并换过去：%2 号").arg(dlg.nameEdit()->text().trimmed()).arg(m_pRecipes->currentRecipeNo());   // 20261024 ZJH 号（PLC 按它换）
    // 20261024 ZJH 评审：全缺省时说一句（这条会盖掉换型时「有节点在用缺省参数」那句底栏提示）
    if (dlg.start() == NewRecipeDialog::RecipeStart::AllDefaults) strHint += tr("。各工具用规格缺省，标「本配方尚未设定」，到各工具里设");
    if (!strPlcHow.isEmpty()) strHint += tr("。%1").arg(strPlcHow);           // 20261031 ZJH 补一句 PLC 怎么按号换到它
    if (!dlg.warning().isEmpty()) strHint += tr("。%1").arg(dlg.warning());   // 20261024 ZJH 资产没拷全这类
    // 20261025 ZJH P2-b2b：进栈（撤销 = 切回原来那份；照抄的还对齐到建之前；新建的配方文件留在方案库）；底栏带「撤销这一步」
    const RecipeStepOutcome eOut = recordRecipeStep(tr("新建配方「%1」").arg(dlg.nameEdit()->text().trimmed()), strFromPath, strFromFlow, baBefore,
                                                    dlg.start() == NewRecipeDialog::RecipeStart::CopyCurrent);
    if (eOut == RecipeStepOutcome::ClearedOld) strHint += tr("；之前的撤销记录已作废");  // 20261031 ZJH 旧栈被作废：补一句
    hintUndoable(strHint, 12000, eOut == RecipeStepOutcome::Recorded);        // 20261031 ZJH 登记成了才带「撤销这一步」
}

// 20261031 ZJH 此刻产线允不允许增删改工位，不允许时原因写进 pWhy
bool RunWindow::stationEditAllowed(QString* pWhy) const {
    if (!m_pLine) return true;                         // 20261024 ZJH 没给运行时（用例 / 无头）：不拦
    if (!m_pLine->uiMayControl(pWhy)) return false;    // 20261024 ZJH 受 PLC 控制且没接管（改了重装会被记成欠装）
    if (m_pLine->busy()) {                             // 20261024 ZJH 忙（优雅停止在等、换型、重装）：重装直接失败、不记欠装
        if (pWhy) *pWhy = tr("忙：%1").arg(m_pLine->busyWhat());  // 20261031 ZJH 说明在忙什么
        return false;  // 20261031 ZJH 不允许
    }
    return true;   // 20261024 ZJH 单次运行、停机放行（重装记欠装 / 复位时装）
}

// 20261031 ZJH 按方案重灌调机态左栏的工位列表：只列本机顶层工位，选中当前工位或它的装配工位
void RunWindow::refreshSetupStationList() {
    if (!m_pStationList) return;   // 20261024 ZJH 还没建（构造早期）
    const QString strCur = m_pRail ? m_pRail->currentStation() : QString();   // 20261024 ZJH 当前工位（与编辑区同一个来源）
    const vision::StationDef* pCur = m_solution.station(strCur);               // 20261024 ZJH 它的定义
    // 20261024 ZJH 当前是位置 / 记录工位（编辑器下拉选得到）：列表选它的装配工位（列表只列顶层）
    const QString strOwner = pCur ? vision::assemblyOwnerOf(*pCur) : QString();
    const QString strSelect = strOwner.isEmpty() ? strCur : strOwner;          // 20261031 ZJH 要选中的那一行
    QVector<SetupStationEntry> vec;   // 20261024 ZJH 列表的行
    for (const vision::StationDef& st : m_solution.stations) {   // 20261024 ZJH 方案里的顺序
        if (st.strExecutor != QStringLiteral("local") || !vision::assemblyOwnerOf(st).isEmpty()) continue;   // 20261024 ZJH 从机工位、装配工位生成的：不列
        SetupStationEntry e;   // 20261024 ZJH 这一行
        e.strName = st.strName;      // 20261031 ZJH 工位名
        assembly::AssemblyDef def;   // 20261024 ZJH 装配工位的定义（读坏了按检测说）
        if (vision::isAssemblyStation(st) && assembly::assemblyDefOf(st, &def, nullptr)) {   // 20261024 ZJH 对位：位置数 + 用到的相机
            QStringList lstCams;   // 20261024 ZJH 拍照位置用到的相机（去重、保持先后）
            for (const assembly::AsmPosition& p : def.vecPositions) {                        // 20261031 ZJH 逐个拍照位置
                if (!p.strCamera.isEmpty() && !lstCams.contains(p.strCamera)) lstCams << p.strCamera;  // 20261031 ZJH 相机非空且没收过才加
            }
            // 20261026 ZJH P2-f2a：位置数只数生产位置（自动补的标定点不算：与新建方案 / 加工位填的个数对得上）
            const auto nProd = std::count_if(def.vecPositions.cbegin(), def.vecPositions.cend(), [](const assembly::AsmPosition& p) { return p.eRole != assembly::AsmRole::Calib; });
            e.strSubtitle = tr("对位 · %1 个位置 · %2").arg(nProd).arg(lstCams.join(QStringLiteral("+")));   // i18n: skip（+ 是分隔符）
        } else {   // 20261024 ZJH 检测：相机
            e.strSubtitle = st.lstCameras.isEmpty() ? tr("检测 · 未接相机") : tr("检测 · %1").arg(st.lstCameras.join(QStringLiteral("+")));   // i18n: skip（+ 是分隔符）
        }
        vec << e;  // 20261031 ZJH 收进列表
    }
    m_pStationList->setStations(vec, strSelect);   // 20261024 ZJH 重灌（不回发）
}

// 20261031 ZJH 工位列表「加工位」：验权与产线闸后开框，加成就登记一步撤销
void RunWindow::onAddStationClicked() { openAddStation(false); }   // 20261103 ZJH P5 类型缺省检测

// 20261103 ZJH P5：开「加工位」框（bAlign = 类型先选好对位；对位工位的主干、位置工位、标定点在这一步一起生成）
void RunWindow::openAddStation(bool bAlign) {
    if (!m_stationHooks.fnAdd) return;                                // 20261024 ZJH 没接组合根：不做
    if (!guardSetupOnly(tr("加工位"))) return;                         // 20261024 ZJH 调机态才有（按钮不是唯一入口）
    if (!PermGuard::instance().require(Capability::EditFlow)) return;  // 20261024 ZJH 改工位表 = 改流程
    {
        QString strWhy;   // 20261024 ZJH 评审 A-4：开框前先拦（受控没接管、产线忙）——不白填一张表；组合根写之前还会再核
        if (!stationEditAllowed(&strWhy)) {  // 20261031 ZJH 产线不允许改工位
            m_pFooter->showHint(strWhy, 6000);  // 20261031 ZJH 底栏说原因
            return;       // 20261031 ZJH 不开框
        }
    }
    // 20261024 ZJH 编辑器的草稿先有个了断（加了要整份重装、重铺，编辑区会按方案重载）
    if (m_pFlowEditor && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) return;
    QStringList lstNames;   // 20261024 ZJH 已有的工位名（缺省名避开）
    QStringList lstCams;    // 20261024 ZJH 已有工位用着的相机（缺省相机、对位分相机避开）
    for (const vision::StationDef& st : m_solution.stations) {  // 20261031 ZJH 逐个工位
        lstNames << st.strName;  // 20261031 ZJH 工位名
        for (const QString& strCam : st.lstCameras) {           // 20261031 ZJH 它用着的相机
            if (!lstCams.contains(strCam)) lstCams << strCam;   // 20261031 ZJH 没收过才加
        }
    }
    // 20261024 ZJH 落进方案交给组合根；评审 A-3：框开着时事件循环照转（闲置登出、被切回生产态），交之前再核权限与态（不弹登录：那是第 3 级）
    QString strAdded;         // 20261025 ZJH P2-b2：加成的工位名（底栏说）
    bool bRecorded = false;   // 20261025 ZJH 评审 7：登记上了没有（没登记上底栏不挂「撤销这一步」）
    // 20261031 ZJH 加工位框按「添加」时调：再核态与权限，取改前快照后交组合根加
    const AddStationDialog::CreateFn fnCreate = [this, &strAdded, &bRecorded](const NewStationRow& row, QString* pErr) {
        if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditFlow)) {  // 20261031 ZJH 已不在调机态或没了权限
            if (pErr) *pErr = tr("已经不在调机态，或没有「改流程」权限了（框开着时登出了？）：关掉这个框、重新进调机态再加");  // 20261031 ZJH 说明为什么不加
            return false;  // 20261031 ZJH 不加
        }
        // 20261025 ZJH P2-b2：动手前的方案（改前；紧挨着动手取——框开着时别处写进来的不算这一步）
        const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();
        if (!m_stationHooks.fnAdd(row, pErr)) return false;  // 20261031 ZJH 组合根加失败
        strAdded = row.strName.trimmed();                    // 20261031 ZJH 记下加成的工位名
        if (m_pUndoSession) bRecorded = m_pUndoSession->recordStep(tr("加工位「%1」").arg(strAdded), baBefore);   // 20261025 ZJH 结构快照步（撤销 = 拿掉它、重装、重铺）
        return true;  // 20261031 ZJH 加成了
    };
    AddStationDialog dlg(m_solution.cameras, lstNames, lstCams, fnCreate, this);  // 20261031 ZJH 加工位框，本窗口作父
    if (bAlign && dlg.kindCombo()) dlg.kindCombo()->setCurrentIndex(1);   // 20261103 ZJH P5「新建装配工位」：类型先选好对位（照样能改回检测）
    if (dlg.exec() != QDialog::Accepted) return;   // 20261024 ZJH 取消：什么都没改
    // 20261024 ZJH 加成了但重装没成：底栏说（工位已在方案里）；20261025 ZJH P2-b2：带「撤销这一步」
    hintUndoable(dlg.warning().isEmpty() ? tr("已加工位「%1」").arg(strAdded) : dlg.warning(), 10000, bRecorded);
}

// 20261031 ZJH 工位列表「删除工位」：确认后交组合根删，连同其它配方里的参数快照一起登记一步撤销
void RunWindow::onRemoveStationClicked(const QString& strStation) {
    if (!m_stationHooks.fnRemove) return;                              // 20261024 ZJH 没接组合根：不做
    if (!guardSetupOnly(tr("删除工位"))) return;                       // 20261024 ZJH 调机态才有
    if (!PermGuard::instance().require(Capability::EditFlow)) return;  // 20261024 ZJH 改工位表 = 改流程
    const vision::StationDef* pDef = m_solution.station(strStation);   // 20261024 ZJH 要删的
    if (!pDef) return;                                                 // 20261024 ZJH 已经不在了
    const bool bAsm = vision::isAssemblyStation(*pDef);                // 20261024 ZJH 装配工位：连位置工位一起删
    const QString strName = strStation;                                // 20261024 ZJH 拷名字（删完 pDef 失效）
    {
        QString strWhy;   // 20261024 ZJH 评审 A-4：确认之前先拦（受控没接管、产线忙）；组合根写之前还会再核
        if (!stationEditAllowed(&strWhy)) {  // 20261031 ZJH 产线不允许改工位
            m_pFooter->showHint(strWhy, 6000);  // 20261031 ZJH 底栏说原因
            return;       // 20261031 ZJH 不删
        }
    }
    // 20261024 ZJH 确认（第 2 级）：缺省按钮给「取消」、Esc 也是取消（20261025 ZJH P2-b2：删了可以在顶栏撤回，确认框照旧留着——删的代价是停线重装）
    QMessageBox box(this);
    box.setWindowTitle(tr("删除工位"));  // 20261031 ZJH 确认框标题
    box.setIcon(QMessageBox::Warning);  // 20261031 ZJH 警告图标
    box.setText(bAsm ? tr("删除对位工位「%1」和它的拍照位置工位？").arg(strName) : tr("删除工位「%1」？").arg(strName));         // 20261031 ZJH 装配工位连位置工位一起删
    box.setInformativeText(tr("它的工具流程一起删掉；同一流程的其它配方里它的参数也会清掉。模板与标定目录留在盘上。删错了可以在顶栏的撤销按钮（Ctrl+Z）撤回。"));   // 20261028 ZJH P3-b：顶栏撤销按钮已不带 ↶ 字，说法跟着改
    QPushButton* pGo = box.addButton(tr("删除"), QMessageBox::DestructiveRole);  // 20261031 ZJH 「删除」按钮
    setButtonTone(pGo, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删工位不可轻点——红描边红字（悬停红底白字）
    QPushButton* pCancel = box.addButton(tr("取消"), QMessageBox::RejectRole);   // 20261031 ZJH 「取消」按钮
    box.setDefaultButton(pCancel);            // 20261031 ZJH 回车默认取消
    box.setEscapeButton(pCancel);             // 20261031 ZJH Esc 也是取消
    box.exec();  // 20261031 ZJH 模态问一句
    if (box.clickedButton() != pGo) return;   // 20261024 ZJH 没点「删除」：不删
    // 20261024 ZJH 评审 A-3：确认框开着时可能闲置登出 / 被切回生产态——再核一次（不弹登录）
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditFlow)) {
        QMessageBox::warning(this, tr("删除工位"), tr("已经不在调机态，或没有「改流程」权限了（确认框开着时登出了？）：没删"));  // 20261031 ZJH 说明没删
        return;  // 20261031 ZJH 不删
    }
    if (m_pFlowEditor && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) return;   // 20261024 ZJH 草稿先了断（同加工位）
    // 20261025 ZJH P2-b2：动手前的方案与同流程其它配方文件（组合根会清掉里面这个工位的参数键：撤销要逐字节写回）
    const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();
    QVector<FileSnap> vecFiles = m_pUndoSession ? UndoSession::captureFiles(siblingRecipePaths()) : QVector<FileSnap>();  // 20261031 ZJH 同流程其它配方文件的快照
    QString strErr;   // 20261024 ZJH 拒绝原因 / 告警
    if (!m_stationHooks.fnRemove(strName, &strErr)) {   // 20261024 ZJH 拒了（受 PLC 控制、被触发工位指着……）：说清（确认框已关，这是第 2 级）
        QMessageBox::warning(this, tr("删除工位"), strErr);  // 20261031 ZJH 说明拒绝原因
        return;               // 20261031 ZJH 没删
    }
    bool bRecorded = false;   // 20261025 ZJH 评审 7：登记上了没有
    QStringList lstUnreadable;   // 20261025 ZJH 评审 4：读不开的配方文件（撤销时不会写回）
    if (m_pUndoSession) {   // 20261025 ZJH 结构快照步 + 文件快照（撤销 = 按原位放回、配方文件写回、重装、重铺）
        UndoSession::finishFiles(&vecFiles, &lstUnreadable);  // 20261031 ZJH 读完文件快照，记下读不开的
        bRecorded = m_pUndoSession->recordStep(tr("删除工位「%1」").arg(strName), baBefore, vecFiles);  // 20261031 ZJH 登记成一步
    }
    // 20261024 ZJH 删成了但有告警（重装没成、有几份配方没清成）；20261025 ZJH P2-b2：带「撤销这一步」
    QString strHint = strErr.isEmpty() ? tr("已删除工位「%1」").arg(strName) : strErr;
    if (!lstUnreadable.isEmpty()) {   // 20261025 ZJH 评审 4：说清哪几份撤销时回不来
        QStringList lstNames;         // 20261031 ZJH 读不开的文件名
        for (const QString& strPath : lstUnreadable) lstNames << QFileInfo(strPath).fileName();  // 20261031 ZJH 只取文件名
        strHint += tr("（这几份配方读不开，撤销时不会写回：%1）").arg(lstNames.join(tr("、")));                      // 20261031 ZJH 补一句哪几份撤销时回不来
    }
    hintUndoable(strHint, 10000, bRecorded);  // 20261031 ZJH 登记成了才带「撤销这一步」
}

// 20261031 ZJH 底栏提示，刚登记成的那一步可撤时挂一颗「撤销这一步」按钮
void RunWindow::hintUndoable(const QString& strText, int nMs, bool bRecorded) {
    if (!m_pUndoSession || !bRecorded || !m_pUndoSession->canUndo()) {   // 20261025 ZJH 没有会话 / 没记上（评审 7：不看栈顶是谁，免得挂到更早那一步上）：只说提示
        m_pFooter->showHint(strText, nMs);                    // 20261031 ZJH 只说提示
        return;  // 20261031 ZJH 不挂按钮
    }
    const int nIndex = m_pUndoSession->stack()->index();      // 20261025 ZJH 刚记的那一步在栈里的位置与名字（按下去时核对还是不是它）
    const QString strStep = m_pUndoSession->undoText();       // 20261031 ZJH 刚记的那一步的名字
    // 20261031 ZJH 按下时核对栈顶还是这一步才撤
    m_pFooter->showHintAction(strText, nMs, tr("撤销这一步"), [this, nIndex, strStep] {
        if (m_pUndoSession) m_pUndoSession->flushPending();   // 20261025 ZJH P2-b3：设备窗口防抖中的改动先落盘——落下来了栈顶就不是它，下面照常说「又做了别的」
        if (!m_pUndoSession || m_pUndoSession->stack()->index() != nIndex || m_pUndoSession->undoText() != strStep) {  // 20261031 ZJH 栈顶已不是它
            m_pFooter->showHint(tr("这一步之后又做了别的：用顶栏的撤销按钮（Ctrl+Z）一步步撤"), 6000);   // 20261025 ZJH 栈顶不是它了：不替人跳着撤；20261028 ZJH P3-b：按钮已不带 ↶ 字
            return;  // 20261031 ZJH 不跳着撤
        }
        undoRedo(true);  // 20261031 ZJH 撤销这一步
    });
}

// 20261031 ZJH 同一流程的其它配方文件路径，不含正在跑的那份
QStringList RunWindow::siblingRecipePaths() const {
    QStringList lst;   // 20261025 ZJH 同一流程的其它配方
    if (!m_pRecipes) return lst;  // 20261031 ZJH 没接换型管理器
    if (!vision::isRecipeLayered(m_solution)) return lst;      // 20261025 ZJH 评审 8：老的单文件方案没有兄弟配方（flowNameOf 会退回方案名，不能拿它判）
    const QString strFlow = vision::flowNameOf(m_solution);   // 20261025 ZJH 当前流程
    const QString strCur = QDir::cleanPath(m_pRecipes->currentPath());  // 20261031 ZJH 正在跑的那份路径
    for (const vision::RecipeInfo& info : m_pRecipes->recipes()) {   // 20261025 ZJH 方案库（上一次扫描；同组合根删工位那一跳的口径）
        if (info.strFlow != strFlow) continue;                       // 20261031 ZJH 不是同一流程的跳过
        if (QDir::cleanPath(info.strPath).compare(strCur, Qt::CaseInsensitive) == 0) continue;   // 20261025 ZJH 当前那份：存盘时按新工位表写，不在这里记
        lst << info.strPath;  // 20261031 ZJH 收进来
    }
    return lst;               // 20261031 ZJH 交回列表
}

// 20261031 ZJH 撤销或重做工位改名时调：交组合根把工位从一个名字改成另一个
bool RunWindow::renameForUndo(const QString& strFrom, const QString& strTo, QString* pWhy) {
    if (!m_stationHooks.fnRename) {   // 20261025 ZJH 改名的钩子没了（不该发生）
        if (pWhy) *pWhy = tr("改不了工位名：没接组合根");  // 20261031 ZJH 说明原因
        return false;    // 20261031 ZJH 改不了
    }
    closeUiDesigner();   // 20261025 ZJH 同改名：界面设计页开着先存完关掉（改名改写盘上的布局文件）
    return m_stationHooks.fnRename(strFrom, strTo, pWhy);   // 20261025 ZJH 产线闸、盘上搬、重装、重铺都在组合根那一跳里
}

// 20261031 ZJH 工位列表「改名」：验权与产线闸后开框，改成就登记一步可撤的改名
void RunWindow::onRenameStationClicked(const QString& strStation) {
    if (!m_stationHooks.fnRename) return;                              // 20261024 ZJH 没接组合根（从机、用例）：不做
    if (!guardSetupOnly(tr("改工位名"))) return;                       // 20261024 ZJH 调机态才有
    if (!PermGuard::instance().require(Capability::EditFlow)) return;  // 20261024 ZJH 改工位表 = 改流程
    if (!m_solution.station(strStation)) return;                       // 20261024 ZJH 已经不在了
    const QString strName = strStation;                                // 20261024 ZJH 拷名字（改完原来的那份可能没了）
    {
        QString strWhy;   // 20261024 ZJH 开框前先拦（受控没接管、产线忙）——不白填；组合根写之前还会再核
        if (!stationEditAllowed(&strWhy)) {  // 20261031 ZJH 产线不允许改工位
            m_pFooter->showHint(strWhy, 6000);  // 20261031 ZJH 底栏说原因
            return;       // 20261031 ZJH 不开框
        }
    }
    if (m_pFlowEditor && !m_pFlowEditor->settleDraftBeforeRecipeSwitch()) return;   // 20261024 ZJH 编辑器的草稿先有个了断（改名要整份重装、重铺）
    // 20261024 ZJH 落盘交给组合根；框开着时事件循环照转（闲置登出、被切回生产态），交之前再核权限与态（不弹登录：那是第 3 级）
    QString strRenamed;       // 20261025 ZJH P2-b2：改成的新名（底栏说）
    bool bRecorded = false;   // 20261025 ZJH 评审 7：登记上了没有
    // 20261031 ZJH 改名框按「确定」时调：再核态与权限，关设计页后交组合根改名并登记反向命令
    const RenameStationDialog::RenameFn fnRename = [this, strName, &strRenamed, &bRecorded](const QString& strNew, QString* pErr) {
        if (AppMode::instance().mode() != AppMode::Mode::Setup || !PermGuard::instance().can(Capability::EditFlow)) {  // 20261031 ZJH 已不在调机态或没了权限
            if (pErr) *pErr = tr("已经不在调机态，或没有「改流程」权限了（框开着时登出了？）：关掉这个框、重新进调机态再改");  // 20261031 ZJH 说明为什么不改
            return false;  // 20261031 ZJH 不改
        }
        // 20261024 ZJH 界面设计页开着：先存完关掉——改名会改写盘上的布局文件，开着的话之后关页会拿内存里那份（还是旧名）盖回去。
        // 评审 13：放到真改名这一刻（取消不留副作用）
        closeUiDesigner();
        if (!m_stationHooks.fnRename(strName, strNew, pErr)) return false;  // 20261031 ZJH 组合根改名失败
        strRenamed = strNew.trimmed();  // 20261031 ZJH 记下新名
        // 20261025 ZJH P2-b2：反向命令——撤销 = 新名改回旧名（盘上整套搬回），重做 = 再改一次
        if (m_pUndoSession) {
            const QString strTo = strRenamed;  // 20261031 ZJH 新名拷一份给撤销命令
            // 20261031 ZJH 登记一步：撤销改回旧名，重做再改成新名
            bRecorded = m_pUndoSession->recordAction(tr("工位改名「%1」→「%2」").arg(strName, strTo),
                                                     [this, strName, strTo](QString* pWhy) { return renameForUndo(strTo, strName, pWhy); },
                                                     [this, strName, strTo](QString* pWhy) { return renameForUndo(strName, strTo, pWhy); });
        }
        return true;  // 20261031 ZJH 改成了
    };
    RenameStationDialog dlg(strName, fnRename, this);  // 20261031 ZJH 改名框，本窗口作父
    if (dlg.exec() != QDialog::Accepted) return;   // 20261024 ZJH 取消：什么都没改
    // 20261024 ZJH 改成了但有告警（重装没成、存图覆盖没搬成）；20261025 ZJH P2-b2：带「撤销这一步」
    hintUndoable(dlg.warning().isEmpty() ? tr("已把工位「%1」改名为「%2」").arg(strName, strRenamed) : dlg.warning(), 10000, bRecorded);
}

// 20261031 ZJH 打开配方管理页：重扫方案库、重铺列表、右栏回提示后切过去
void RunWindow::showRecipeManager() {
    if (!m_pRecipes) return;  // 20261031 ZJH 没接换型管理器
    // 20261027 ZJH P2-h1（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：配方管理由模态对话框改成调机态面板区里的一页（两栏），
    // 对比、推送都摆在右栏；确认 / 改名 / 口令从页上弹（2 级，D-a）
    ensureRecipePage();
    m_pRecipes->rescan(m_strRecipeDir);   // 20260922 ZJH 打开时重扫：现场手工往目录里拷过文件是常事
    reloadRecipePage();                   // 20261031 ZJH 重铺列表
    m_pRecipePage->showRight(RecipeManagerPage::Right::Hint);  // 20261031 ZJH 右栏回提示
    m_pRecipePage->setMessage(QString());                      // 20261031 ZJH 清页上消息
    setSetupPage(5);                      // 20261031 ZJH 切到配方管理页
}

// 20261031 ZJH 配方管理页，用例核对用
RecipeManagerPage* RunWindow::recipePage() const { return m_pRecipePage.data(); }

// 20261031 ZJH 系统设置页，组合根开机时借它注入各节的回调，用例也用它核对
SystemSettingsPage* RunWindow::settingsPage() const { return m_pSettingsPage.data(); }

// 20261031 ZJH 此刻打开着的视图层，自底向上
QVector<ViewLayer*> RunWindow::viewLayers() const {
    QVector<ViewLayer*> vec;   // 20261027 ZJH 自底向上（删掉的跳过）
    for (const QPointer<ViewLayer>& p : m_vecLayers) if (p) vec << p.data();  // 20261031 ZJH 跳过已删的
    return vec;                // 20261031 ZJH 交回
}

// 20261031 ZJH 按栈顶视图层与系统设置页摆中央区：有层露层，没层露生产画面
void RunWindow::showCentral() {
    if (m_bSettingsOpen) return;   // 20261027 ZJH 系统设置页盖着：收起时再按这里摆
    if (m_bStatsOpen) return;      // 20261109 ZJH CPK 统计 P3：统计页盖着：同上
    ViewLayer* pTop = nullptr;     // 20261027 ZJH 栈顶那层
    for (int i = static_cast<int>(m_vecLayers.size()) - 1; i >= 0 && !pTop; --i) pTop = m_vecLayers[i].data();  // 20261031 ZJH 从栈顶往下找第一个还在的层
    if (pTop) {                    // 20261031 ZJH 有层
        m_pPanelHost->hide();      // 20261027 ZJH 只藏不换父
        m_pViewStack->setCurrentWidget(pTop);  // 20261031 ZJH 叠放部件切到栈顶那层
        m_pViewStack->show();                  // 20261031 ZJH 露出层
        // 20261028 ZJH 评审 3：层藏着（被上面一层压住、被系统设置页盖住）时里面的单工位画面不喂——露出来这一刻补喂最近一件
        feedLatestUnder(pTop->keyPrefix() + QLatin1Char('|'));
        pTop->backButton()->setFocus();   // 20261028 ZJH 评审 5：焦点别落在藏起来的生产画面后面那串上（之后空格 / 回车按到顶栏）
    } else {  // 20261031 ZJH 没有层
        m_pViewStack->hide();             // 20261031 ZJH 藏起叠放部件
        m_pPanelHost->show();             // 20261031 ZJH 露回生产画面
    }
    refreshTrendPlots();   // 20261028 ZJH 评审 3：趋势图只画露着的——露出来的那块按缓存重画一次
    syncPageShortcuts();   // 20261028 ZJH 评审 5：开着层时单帧的 N / → 停掉（不抢层里表格 / 页签的方向键）
}

// 20261102 ZJH 接上设备页，作为调机态第 6 号子页：记下页与进离页回调，认中央区作父并藏起
void RunWindow::setDevicePage(QWidget* pPage, std::function<void()> fnEnter, std::function<void()> fnLeave) {
    m_devicePage.p = pPage;  // 20261031 ZJH 记下页
    m_devicePage.fnEnter = std::move(fnEnter);  // 20261031 ZJH 进页时调的回调
    m_devicePage.fnLeave = std::move(fnLeave);  // 20261031 ZJH 离页时调的回调
    if (!pPage) return;                 // 20261031 ZJH 没给页就到此为止
    // 20261027 ZJH 换父只在这一次（启动期、它还没露过面：里面的原生 HALCON 预览还没建窗口）；setParent 把它从顶层窗口变成普通子部件。之后切页只上下
    pPage->setParent(m_pPanelHost);
    pPage->hide();                      // 20261031 ZJH 先藏起，切到它时再摆
}

// 20261031 ZJH 打开系统设置页并停在指定那一节：验权后盖住中央区，已开着就只换节
void RunWindow::openSystemSettings(int nSection) {
    if (!m_pSettingsPage) return;  // 20261031 ZJH 没建系统设置页
    if (!PermGuard::instance().require(Capability::SystemSettings)) return;   // 20260915 ZJH M8-T1：要「系统设置」能力（没有就弹登录框提权，取消什么都不做）
    // 20261027 ZJH 各节重读一遍（存储按此刻生效的配置、用户按用户表），停在要的那一节；已经开着就只换节
    const int nSec = std::clamp(nSection, 0, static_cast<int>(SystemSettingsPage::Section::Logs));
    m_pSettingsPage->activate(static_cast<SystemSettingsPage::Section>(nSec));  // 20261031 ZJH 各节重读并停在这一节
    if (m_bSettingsOpen) return;  // 20261031 ZJH 已经开着：只换节
    // 20261109 ZJH CPK 统计 P3：统计页开着——同一块地方换成系统设置页（不先露回面板区；设备页在开统计页时已离开过）
    const bool bWasStats = m_bStatsOpen;   // 20261109 ZJH 是不是从统计页换过来
    if (bWasStats) {                       // 20261109 ZJH 是：藏起统计页
        m_bStatsOpen = false;              // 20261109 ZJH 标记收起
        m_pCpkStatsPage->hide();           // 20261109 ZJH 藏起
    }
    // 20261027 ZJH P2-h3 评审 4：设备页被系统设置页盖住期间看不见——当离开（防抖中的写掉、退预览、停回读），收起时再进来按方案重读
    if (!bWasStats && m_nSetupPage == 6 && m_devicePage.p && m_devicePage.fnLeave) m_devicePage.fnLeave();
    m_bSettingsOpen = true;    // 20261031 ZJH 标记系统设置页开着
    m_pPanelHost->hide();      // 20261027 ZJH 只藏不换父（原生 HALCON 视图跟着藏、回来跟着露）
    m_pViewStack->hide();      // 20261027 ZJH P2-h6：生产画面里打开的视图层也藏（收起时 showCentral 按原样露回）
    m_pSettingsPage->show();              // 20261031 ZJH 显示系统设置页
    m_pSettingsPage->nav()->setFocus();   // 20261027 ZJH 焦点别留在藏起来的面板里（键盘直接上下选节）
    syncPageShortcuts();       // 20261027 ZJH 评审 4：全窗口快捷键（撤销、单帧的 N / →）开着页时停掉
}

// 20261102 ZJH 收起系统设置页：作废没交的改动，露回原来的画面，设备页重读
void RunWindow::closeSettingsPage() {
    if (!m_bSettingsOpen) return;  // 20261031 ZJH 没开着
    // 20261027 ZJH 评审 1：先把页上没交的改动作废、界面退回已生效的——下面 hide 那一下焦点挪走，失焦不再替人提交（闲置降权、切态都走这里）
    if (m_pSettingsPage) m_pSettingsPage->discardPending();
    m_bSettingsOpen = false;   // 20261031 ZJH 标记已收起
    if (m_pSettingsPage) m_pSettingsPage->hide();  // 20261031 ZJH 藏起系统设置页
    showCentral();             // 20261027 ZJH 原来的画面露回来（子页、生产视图、打开着的视图层都没动过）
    // 20261027 ZJH P2-h3 评审 4：盖着期间设备页没跟换型、撤销刷新（它按「露没露」判）——回来时按方案重读、起回读
    if (m_nSetupPage == 6 && m_devicePage.p && m_devicePage.fnEnter) m_devicePage.fnEnter();
    syncPageShortcuts();  // 20261031 ZJH 快捷键按此刻的情形重开
}

// 20261109 ZJH CPK 统计 P3：开统计页（见头文件）——同系统设置页的盖法：面板区与视图层只藏不换父，「返回」露回原样
void RunWindow::openCpkStatsPage(const QString& strStation, bool bExpandSettings) {
    if (!m_pCpkStatsPage) return;   // 20261109 ZJH 没建（不会发生）
    // 20261109 ZJH 系统设置页开着：同一块地方换成统计页（排着的改动作废，同收起系统设置页；设备页在开系统设置页时已离开过）
    const bool bWasSettings = m_bSettingsOpen;   // 20261109 ZJH 是不是从系统设置页换过来
    if (bWasSettings) {                          // 20261109 ZJH 是：收掉它（不先露回面板区）
        if (m_pSettingsPage) m_pSettingsPage->discardPending();   // 20261109 ZJH 没交的改动作废
        m_bSettingsOpen = false;                 // 20261109 ZJH 标记收起
        if (m_pSettingsPage) m_pSettingsPage->hide();   // 20261109 ZJH 藏起
    }
    m_pCpkStatsPage->setFetchFn(m_pCpkStore ? m_pCpkStore->fetchFn() : CpkFetchFn());   // 20261109 ZJH 读库函数同页签那一个（库路径注入时已按值抓好）
    applyCpkShifts();                            // 20261109 ZJH 班次按此刻的设置（系统页刚改过也对）
    m_pCpkStatsPage->activate(strStation);       // 20261109 ZJH 工位表、配方表重列，选这个工位，查一遍
    syncCpkSettingsStation(m_pCpkStatsPage->settingsPanel(), m_pCpkStatsPage->station());   // 20261109 ZJH 设置块跟工位、按权限只读
    if (bExpandSettings) m_pCpkStatsPage->settingsPanel()->setExpanded(true);   // 20261109 ZJH 页签「设置…」进来：展开 CPK 统计项
    if (!m_bStatsOpen) {                         // 20261109 ZJH 还没开着：盖上
        // 20261109 ZJH 设备页被盖住期间看不见：当离开（同系统设置页）；从系统设置页换过来的已经离开过
        if (!bWasSettings && m_nSetupPage == 6 && m_devicePage.p && m_devicePage.fnLeave) m_devicePage.fnLeave();
        m_bStatsOpen = true;                     // 20261109 ZJH 标记开着
        m_pPanelHost->hide();                    // 20261109 ZJH 只藏不换父（原生 HALCON 视图跟着藏、回来跟着露）
        m_pViewStack->hide();                    // 20261109 ZJH 生产画面里打开的视图层也藏（收起时 showCentral 按原样露回）
        m_pCpkStatsPage->show();                 // 20261109 ZJH 露出统计页
        m_pCpkStatsPage->backButton()->setFocus();   // 20261109 ZJH 焦点别留在藏起来的面板里
    }
    syncPageShortcuts();   // 20261109 ZJH 撤销快捷键按此刻的情形开（生产态统计页开着也开）、单帧的 N / → 停掉
    refreshStatsUndo();    // 20261109 ZJH 页上的撤销 / 重做按会话与态摆
}

// 20261109 ZJH CPK 统计 P3：收起统计页，露回原来的画面
void RunWindow::closeCpkStatsPage() {
    if (!m_bStatsOpen) return;   // 20261109 ZJH 没开着
    m_bStatsOpen = false;        // 20261109 ZJH 标记收起
    if (m_pCpkStatsPage) m_pCpkStatsPage->hide();   // 20261109 ZJH 藏起
    showCentral();               // 20261109 ZJH 原来的画面露回来（子页、生产视图、视图层都没动过）
    // 20261109 ZJH 盖着期间设备页没跟换型、撤销刷新：回来时按方案重读、起回读（同系统设置页）
    if (m_nSetupPage == 6 && m_devicePage.p && m_devicePage.fnEnter) m_devicePage.fnEnter();
    syncPageShortcuts();         // 20261109 ZJH 快捷键按此刻的情形重开
}

// 20261109 ZJH CPK 统计 P3：按系统页的班次设置给页签数据层与统计页（没设过 / 读坏了 = 缺省两班）
void RunWindow::applyCpkShifts() {
    const CpkShiftTable shifts = cpkShiftsFromJson(AppSettings::shiftsJson());   // 20261109 ZJH 现读（改了就生效）
    if (m_pCpkStore) m_pCpkStore->setShifts(shifts);           // 20261109 ZJH 页签「本班」
    if (m_pCpkStatsPage) m_pCpkStatsPage->setShifts(shifts);   // 20261109 ZJH 统计页「本班」与按班筛
}

// 20261109 ZJH CPK 统计 P3：统计页的撤销 / 重做两颗钮——有会话且生产态才露（调机态用顶栏那一对）
void RunWindow::refreshStatsUndo() {
    if (!m_pCpkStatsPage) return;   // 20261109 ZJH 没建
    const bool bVisible = m_pUndoSession && AppMode::instance().mode() != AppMode::Mode::Setup;   // 20261109 ZJH 露不露
    m_pCpkStatsPage->setUndoState(bVisible, m_pUndoSession && m_pUndoSession->canUndo(), m_pUndoSession ? m_pUndoSession->undoText() : QString(),
                                  m_pUndoSession && m_pUndoSession->canRedo(), m_pUndoSession ? m_pUndoSession->redoText() : QString());   // 20261109 ZJH 能不能按、悬停写哪一步
}

// 20261031 ZJH 按此刻的情形统一开关撤销快捷键与单帧的 N、右方向键
void RunWindow::syncPageShortcuts() {
    // 20261027 ZJH 评审 4：撤销键调机态有会话才开（同 applyAppMode）、单帧的 N / → 单帧态才开（同 applyViewMode）；系统设置页开着一律停——
    // 页上焦点在勾选框 / 列表上时 Ctrl+Z 会撤掉页后面看不见的配方改动，方向键被抢去翻帧
    // 20261109 ZJH CPK 统计 P3：统计页开着时生产态也开（页上改的 CPK 一步步撤；别的步撤销闸会拦并说原因）
    const bool bUndo = !m_bSettingsOpen && m_pUndoSession && (AppMode::instance().mode() == AppMode::Mode::Setup || m_bStatsOpen);
    for (QShortcut* pSc : m_vecUndoShortcuts) pSc->setEnabled(bUndo);  // 20261031 ZJH 撤销与重做快捷键一起开关
    // 20261028 ZJH P2-h6 评审 5：开着视图层也停；20261109 ZJH P3：统计页盖着也停（方向键留给页上的表与下拉）
    const bool bStep = !m_bSettingsOpen && !m_bStatsOpen && m_vecLayers.isEmpty() && m_stepGate.mode() == StepGate::Mode::Step;
    if (m_pScNextFrameN) m_pScNextFrameN->setEnabled(bStep);           // 20261031 ZJH N 键
    if (m_pScNextFrameRight) m_pScNextFrameRight->setEnabled(bStep);   // 20261031 ZJH 右方向键
}

// 20261031 ZJH 按方案库重铺配方管理页的列表：每行带状态图标与说明，选回原来那份
void RunWindow::reloadRecipePage() {
    if (!m_pRecipePage || !m_pRecipes) return;  // 20261031 ZJH 没建页或没接换型管理器
    QListWidget* pList = m_pRecipePage->list();  // 20261031 ZJH 页上的配方列表
    const QString strKeep = pList->currentItem() ? pList->currentItem()->data(Qt::UserRole).toString() : QString();   // 20261027 ZJH 重铺后选回原来那份
    const QSignalBlocker block(pList);           // 20261031 ZJH 重铺期间不发选中变化信号
    pList->clear();  // 20261031 ZJH 清空列表
    const QString strDefaultFile = m_pRecipes->defaultRecipeFile();   // 20261015 ZJH Q13b-T4：缺省配方的文件名
    const QString strCurPath = m_pRecipes->currentPath();             // 20261031 ZJH 正在跑的配方文件
    const QString strCurCanon = strCurPath.isEmpty() ? QString() : QFileInfo(strCurPath).canonicalFilePath();  // 20261031 ZJH 规范路径，用于比是不是同一份
    int nKeepRow = -1;   // 20261027 ZJH 原来选中的那份在第几行
    for (const vision::RecipeInfo& info : m_pRecipes->recipes()) {    // 20261031 ZJH 逐份配方
        const bool bCurrent = !strCurCanon.isEmpty() && QFileInfo(info.strPath).canonicalFilePath() == strCurCanon;  // 20261031 ZJH 是不是正在跑的那份
        QString strText = QStringLiteral("%1 · %2").arg(info.nRecipeNo).arg(info.strName);  // 20261031 ZJH 行文字：编号与名字
        if (!info.strFlow.isEmpty()) strText += tr("    〔流程 %1〕").arg(info.strFlow);        // 20261031 ZJH 有流程名就注明
        if (bCurrent) strText += tr("    正在跑");   // 20261028 ZJH P3-b：去掉 ←（正在跑的那份行首挂播放图标）
        const bool bDefault = !strDefaultFile.isEmpty() && QFileInfo(info.strPath).fileName() == strDefaultFile;   // 20261015 ZJH 是不是缺省配方
        if (bDefault) strText += tr("    缺省");      // 20261028 ZJH P3-b：★ 挪到行首图标
        // 20261015 ZJH Q13b 评审 A-C1：撞号的那一份——临时号、PLC 换不到
        if (info.bNoConflict) strText += tr("    编号冲突：文件里写的是 %1 号，暂用临时号（PLC 换不到）").arg(info.nClaimedNo);   // 20261028 ZJH P3-b：⚠ 挪到行首图标
        auto* pItem = new QListWidgetItem(strText, pList);  // 20261031 ZJH 新建一行挂进列表
        // 20261028 ZJH P3-b 视觉体系：行首一枚图标说这份配方的状态（原字里的 ★ ⚠）——撞号（警示琥珀）> 正在跑（OK 绿）> 缺省（强调色星）> 其余（次要色配方图标），
        // 每行都有图标、字才对得齐
        const char* szRecipeIcon = recipeRowIconName(info.bNoConflict, bCurrent, bDefault);   // 20261028 ZJH 状态 → 图标
        const IconTone toneRecipe = info.bNoConflict ? IconTone::Warn : (bCurrent ? IconTone::Ok : (bDefault ? IconTone::Accent : IconTone::Dim));   // 20261028 ZJH 状态 → 语气
        pItem->setIcon(themedIcon(QString::fromLatin1(szRecipeIcon), toneRecipe));            // 20261028 ZJH 状态图标与语气挂到这一行上
        pItem->setData(Qt::UserRole, info.strPath);  // 20261031 ZJH 配方文件路径
        pItem->setData(Qt::UserRole + 1, bCurrent);  // 20261031 ZJH 是不是正在跑
        pItem->setData(Qt::UserRole + 2, bDefault);  // 20261031 ZJH 是不是缺省配方
        pItem->setData(Qt::UserRole + 3, info.bNoConflict);                    // 20261031 ZJH 是不是撞号
        pItem->setData(Qt::UserRole + 4, QString::fromLatin1(szRecipeIcon));   // 20261028 ZJH P3-b2 评审：行首图标名（用例按它认是哪一枚）
        // 20260922 ZJH 正在跑的那份**置灰而不是藏起来**：灰掉的是编辑权，不是信息
        // 20261028 ZJH P3-a 评审：原取调色板的禁用字色——P3-a 起那一档改成比次要字再暗（对面板 ~3:1），而这一行恰是现场最要读的；
        // 改显式取次要字令牌（对面板 6.5 / 5.9，与原来的观感一致）
        if (bCurrent) pItem->setForeground(QBrush(Theme::instance().tokens().colorTextDim));
        if (info.strPath == strKeep) nKeepRow = pList->count() - 1;  // 20261031 ZJH 原来选中的那份记下行号
    }
    // 20261031 ZJH 列表上方说明当前在跑的是哪份、正在跑的不能删
    m_pRecipePage->currentLabel()->setText(tr("当前在跑：%1。正在跑的配方不能删——先切到别的配方再回来删它。")
                                               .arg(m_pRecipes->recipes().isEmpty() ? tr("（无）") : QFileInfo(strCurPath).fileName()));
    if (pList->count() > 0) pList->setCurrentRow(nKeepRow >= 0 ? nKeepRow : 0);  // 20261031 ZJH 有行就选回原来那份，没有就选第一行
    syncRecipePageButtons();  // 20261031 ZJH 按选中项刷按钮
}

// 20261031 ZJH 按配方列表选中项刷新各按钮的可用性与文字
void RunWindow::syncRecipePageButtons() {
    if (!m_pRecipePage) return;  // 20261031 ZJH 没建页
    // 20260922 ZJH 按钮可用性跟着选中项走：当前那份选中时「删除」直接灰掉（灰掉 + 上面那句说明 + 真按下去的拒绝文本，三层都要）
    QListWidgetItem* pSel = m_pRecipePage->list()->currentItem();
    const bool bAny = pSel != nullptr;  // 20261031 ZJH 有没有选中
    const bool bCur = pSel && pSel->data(Qt::UserRole + 1).toBool();  // 20261031 ZJH 选中的是不是正在跑的那份
    m_pRecipePage->btnRename()->setEnabled(bAny);                     // 20261031 ZJH 有选中才能改名
    m_pRecipePage->btnDelete()->setEnabled(bAny && !bCur);            // 20261031 ZJH 正在跑的不能删
    // 20260925 ZJH B7：选中正在跑的那份时，「对比」比的是内存与盘上——按钮文字跟着说实话
    m_pRecipePage->btnDiff()->setEnabled(bAny);
    m_pRecipePage->btnDiff()->setText(bCur ? tr("看没存盘的改动") : tr("与正在跑的对比"));  // 20261031 ZJH 正在跑的那份比的是内存与盘上
    const bool bSelDefault = pSel && pSel->data(Qt::UserRole + 2).toBool();   // 20261015 ZJH 选中的是不是缺省
    m_pRecipePage->btnDefault()->setEnabled(bAny);  // 20261031 ZJH 有选中才能设缺省
    m_pRecipePage->btnDefault()->setText(bSelDefault ? tr("取消缺省") : tr("设为缺省"));               // 20261031 ZJH 已是缺省就显示「取消缺省」
    m_pRecipePage->btnRenumber()->setEnabled(pSel && pSel->data(Qt::UserRole + 3).toBool());   // 20261015 ZJH Q13b 评审 A-C1：只给撞号的
}

// 20261031 ZJH 第一次进配方管理页时建页并接好各按钮的处理
void RunWindow::ensureRecipePage() {
    if (m_pRecipePage) return;  // 20261031 ZJH 已建过
    m_pRecipePage = new RecipeManagerPage(m_registry, m_pPanelHost);   // 20261027 ZJH 同模板页：认面板区作父、藏起来，切页只上下
    RecipeManagerPage* pPage = m_pRecipePage.data();                   // 20261031 ZJH 页面
    pPage->hide();              // 20261031 ZJH 先藏起
    // 20261031 ZJH 取列表选中那份的文件路径，没选为空
    const auto selectedPath = [pPage]() -> QString {
        QListWidgetItem* pItem = pPage->list()->currentItem();         // 20261031 ZJH 当前选中行
        return pItem ? pItem->data(Qt::UserRole).toString() : QString();  // 20261031 ZJH 有就取它存的路径
    };
    // 20261031 ZJH 列表选中的是不是正在跑的那份
    const auto selectedIsCurrent = [pPage]() -> bool {
        QListWidgetItem* pItem = pPage->list()->currentItem();            // 20261031 ZJH 当前选中行
        return pItem && pItem->data(Qt::UserRole + 1).toBool();           // 20261031 ZJH 存的「正在跑」标记
    };
    // 20261031 ZJH 页上「返回」：刷顶栏下拉后回工作台
    connect(pPage, &RecipeManagerPage::backRequested, this, [this] {
        refreshRecipeCombo();   // 20260922 ZJH 离页统一刷一次：中途可能改过名 / 删过
        setSetupPage(0);        // 20261031 ZJH 回工作台
    });
    connect(pPage->list(), &QListWidget::currentRowChanged, this, [this](int) { syncRecipePageButtons(); });  // 20261031 ZJH 选中变了刷按钮

    // 20261031 ZJH 「保护」按钮：弹菜单选加密码、改密码或移除保护，做完刷保护标记
    connect(pPage->btnProtect(), &QPushButton::clicked, this, [this, pPage] {
        QMenu menu(pPage);  // 20261031 ZJH 弹出菜单，页面作父
        const bool bProt = isProtected(m_solution);  // 20261031 ZJH 此刻方案有没有保护
        QAction* pSet = menu.addAction(tr("加密码保护…"));  // 20261031 ZJH 菜单项「加密码保护」
        QAction* pChange = menu.addAction(tr("改密码…"));  // 20261031 ZJH 菜单项「改密码」
        QAction* pClear = menu.addAction(tr("移除保护…"));  // 20261031 ZJH 菜单项「移除保护」
        pSet->setEnabled(!bProt);                       // 20261031 ZJH 没保护才能加
        pChange->setEnabled(bProt);                     // 20261031 ZJH 有保护才能改
        pClear->setEnabled(bProt);                      // 20261031 ZJH 有保护才能移除
        QAction* pChosen = menu.exec(pPage->btnProtect()->mapToGlobal(QPoint(0, pPage->btnProtect()->height())));  // 20261031 ZJH 菜单弹在按钮正下方
        if (!pChosen) return;  // 20261031 ZJH 没选：不做
        const ProtectionAction eAction = pChosen == pSet ? ProtectionAction::Set : (pChosen == pChange ? ProtectionAction::Change : ProtectionAction::Clear);  // 20261031 ZJH 选中的菜单项转成动作
        QString strMsg;        // 20261031 ZJH 做完要说的话
        // 20261031 ZJH 执行保护动作：问密码、改方案、存盘、更新方案闸
        applyProtectionAction(eAction, &m_solution, m_pSolutionGate ? m_pSolutionGate->passwordFn() : ProtectionPasswordFn(), pPage,
                              [this](QString* pErr) { return saveSolutionNow(pErr); }, m_pSolutionGate, &strMsg);
        if (!strMsg.isEmpty()) {  // 20261031 ZJH 有话要说
            m_pFooter->showHint(strMsg, 5000);  // 20261031 ZJH 底栏说
            pPage->setMessage(strMsg);          // 20261031 ZJH 页上也写
        }
        refreshProtectionMarks();               // 20261031 ZJH 刷顶栏与编辑区的保护标记
    });

    connect(pPage->btnDefault(), &QPushButton::clicked, this, [this, pPage, selectedPath] {   // 20261015 ZJH 设 / 取消缺省
        QListWidgetItem* pSel = pPage->list()->currentItem();  // 20261031 ZJH 当前选中行
        if (!pSel) return;  // 20261031 ZJH 没选：不做
        const bool bSelDefault = pSel->data(Qt::UserRole + 2).toBool();                       // 20261031 ZJH 选中的是不是已是缺省
        QString strErr;                        // 20261031 ZJH 失败原因
        if (!m_pRecipes->setDefaultRecipe(bSelDefault ? QString() : selectedPath(), &strErr)) {   // 20261015 ZJH 记审计「设缺省配方」
            pPage->setMessage(strErr, true);   // 20261027 ZJH P2-h1：原来弹告警框，改写在页上
            return;  // 20261031 ZJH 不往下做
        }
        pPage->setMessage(bSelDefault ? tr("已取消缺省配方") : tr("已设为缺省配方：开机先装它"));  // 20261031 ZJH 页上说结果
        reloadRecipePage();  // 20261031 ZJH 重铺列表，星标跟着变
    });

    // 20261015 ZJH Q13b 评审 A-C1：重新分号——去掉这一份文件里写的号、重扫分一个新号写死（记审计「配方重新分号」）
    connect(pPage->btnRenumber(), &QPushButton::clicked, this, [this, pPage, selectedPath] {
        const QString strPath = selectedPath();  // 20261031 ZJH 选中那份的路径
        if (strPath.isEmpty()) return;           // 20261031 ZJH 没选：不做
        QString strErr;  // 20261031 ZJH 失败原因
        if (!m_pRecipes->renumberRecipe(strPath, &strErr)) {  // 20261031 ZJH 重新分号失败
            pPage->setMessage(strErr, true);                  // 20261031 ZJH 页上写原因
            return;             // 20261031 ZJH 不往下做
        }
        reloadRecipePage();     // 20261031 ZJH 重铺列表
        refreshRecipeCombo();   // 20261015 ZJH 顶栏下拉跟着变
        const QString strMsg = tr("已给 %1 重新分号").arg(QFileInfo(strPath).fileName());  // 20261031 ZJH 结果文字
        m_pFooter->showHint(strMsg, 5000);  // 20261031 ZJH 底栏说
        pPage->setMessage(strMsg);          // 20261031 ZJH 页上也写
    });

    // 20261031 ZJH 「另存为」：问新名字，存成新配方后问要不要切过去
    connect(pPage->btnSaveAs(), &QPushButton::clicked, this, [this, pPage] {
        bool bOk = false;  // 20261031 ZJH 输入框点了确定没有
        const QString strName = QInputDialog::getText(pPage, tr("另存为新配方"), tr("新配方的名字："), QLineEdit::Normal, QString(), &bOk).trimmed();  // 20261031 ZJH 问新配方的名字，去掉首尾空白
        if (!bOk || strName.isEmpty()) return;  // 20261031 ZJH 取消或空名：不做
        QString strErr;    // 20261031 ZJH 失败原因
        if (!m_pRecipes->saveAsRecipe(strName, &strErr)) {  // 20261031 ZJH 另存为失败
            pPage->setMessage(tr("另存为失败：%1").arg(strErr), true);  // 20261031 ZJH 页上写原因
            return;        // 20261031 ZJH 不往下做
        }
        reloadRecipePage();  // 20261031 ZJH 重铺列表
        refreshRecipeCombo();  // 20261031 ZJH 顶栏下拉跟上
        // 20260922 ZJH **另存为之后要问一句要不要切过去**：另存为只是写了一份副本，跑着的仍是原来那份——不问的话接着调参数全落在旧配方上
        const QString strAsk = tr(
            "已另存为新配方「%1」。\n\n"
            "当前跑的仍然是「%2」——**现在调参数会落在它身上，不是新配方上**。\n"
            "要现在就切到「%1」吗？（「%2」的文件保持原样）")
            .arg(strName, m_pRecipes->recipes().isEmpty() ? tr("原配方") : QFileInfo(m_pRecipes->currentPath()).fileName());
        if (QMessageBox::question(pPage, tr("另存为完成"), strAsk, QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) != QMessageBox::Yes) {  // 20261031 ZJH 不切过去
            m_pFooter->showHint(tr("已另存为新配方「%1」").arg(strName), 5000);  // 20261031 ZJH 底栏说已另存
            pPage->setMessage(tr("已另存为新配方「%1」").arg(strName));          // 20261031 ZJH 页上也写
            return;          // 20261031 ZJH 不切
        }
        int nSwitchNo = 0;   // 20260922 ZJH 按名字在刚重扫出来的表里找型号；找不到就不切（文件确实已经存好了）
        for (const vision::RecipeInfo& info : m_pRecipes->recipes()) {  // 20261031 ZJH 在表里按名字找
            if (info.strName == strName) { nSwitchNo = info.nRecipeNo; break; }  // 20261031 ZJH 找到就取它的编号
        }
        // 20261027 ZJH 换型会发 recipeChanged → 整块重铺（工位表、网格、左栏）：排一拍，不在这个按钮的点击里当场重建
        if (nSwitchNo > 0) QTimer::singleShot(0, this, [this, nSwitchNo] { switchToForkedRecipe(nSwitchNo); });
    });

    // 20261031 ZJH 「重命名」：问新名字后改选中那份的名字
    connect(pPage->btnRename(), &QPushButton::clicked, this, [this, pPage, selectedPath] {
        const QString strPath = selectedPath();  // 20261031 ZJH 选中那份的路径
        if (strPath.isEmpty()) return;           // 20261031 ZJH 没选：不做
        bool bOk = false;                        // 20261031 ZJH 输入框点了确定没有
        const QString strName = QInputDialog::getText(pPage, tr("重命名配方"), tr("新名字："), QLineEdit::Normal, QString(), &bOk).trimmed();  // 20261031 ZJH 问新名字，去掉首尾空白
        if (!bOk || strName.isEmpty()) return;   // 20261031 ZJH 取消或空名：不做
        QString strErr;  // 20261031 ZJH 失败原因
        if (!m_pRecipes->renameRecipe(strPath, strName, &strErr)) {  // 20261031 ZJH 改名失败
            pPage->setMessage(tr("改名失败：%1").arg(strErr), true);      // 20261031 ZJH 页上写原因
            return;      // 20261031 ZJH 不往下做
        }
        reloadRecipePage();  // 20261031 ZJH 重铺列表
        refreshRecipeCombo();  // 20261031 ZJH 顶栏下拉跟上
        pPage->setMessage(tr("已改名为「%1」").arg(strName));  // 20261031 ZJH 页上说结果
    });

    // 20261031 ZJH 「删除」：二次确认后删掉选中那份配方文件
    connect(pPage->btnDelete(), &QPushButton::clicked, this, [this, pPage, selectedPath] {
        const QString strPath = selectedPath();  // 20261031 ZJH 选中那份的路径
        if (strPath.isEmpty()) return;           // 20261031 ZJH 没选：不做
        // 20260922 ZJH 二次确认里**必须写明编号会被固化**（用户 09-22 裁定）；20261015 ZJH Q13b 评审 B-M5：别人的号不动、删掉的号不再分给新配方
        const QString strAsk = tr(
            "确定删除配方「%1」？\n\n"
            "· 这个动作不可逆，删掉之后那个型号要重新调机才能再生产\n"
            "· 其余配方的编号早已写在各自文件里，删这一份不会让它们的号移动；删掉的号也不再分给新配方（PLC 型号表里那一行会回「号不在方案库里」）\n"
            "· 模板、参考图、掩模等资产**不会**被删除——多份配方可能共用同一批文件")
            .arg(QFileInfo(strPath).fileName());
        if (QMessageBox::question(pPage, tr("删除配方"), strAsk, QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;  // 20261031 ZJH 缺省按「否」，不点是就不删
        QString strErr;  // 20261031 ZJH 失败原因
        if (!m_pRecipes->removeRecipe(strPath, &strErr)) {  // 20261031 ZJH 删除失败
            pPage->setMessage(tr("删除失败：%1").arg(strErr), true);  // 20261031 ZJH 页上写原因
            return;             // 20261031 ZJH 不往下做
        }
        reloadRecipePage();     // 20261031 ZJH 重铺列表
        refreshRecipeCombo();   // 顶栏那个下拉也要跟着变
        const QString strMsg = tr("已删除配方 %1").arg(QFileInfo(strPath).fileName());  // 20261031 ZJH 结果文字
        m_pFooter->showHint(strMsg, 5000);                  // 20261031 ZJH 底栏说
        pPage->setMessage(strMsg);  // 20261031 ZJH 页上也写
        pPage->showRight(RecipeManagerPage::Right::Hint);   // 20261027 ZJH 右栏可能还摆着它的对比
    });

    // 20260925 ZJH B7：对比。B 按两种格式都认的装载入口从盘上读；A 是内存里正在跑的这份（没存盘的改动都在里面，表头照实写）。
    // 20261027 ZJH P2-h1：对比表摆在右栏（原来又开一个对话框）
    connect(pPage->btnDiff(), &QPushButton::clicked, this, [this, pPage, selectedPath, selectedIsCurrent] {
        const QString strPath = selectedPath();  // 20261031 ZJH 选中那份的路径
        if (strPath.isEmpty()) return;           // 20261031 ZJH 没选：不做
        vision::Solution solDisk;                // 20261031 ZJH 从盘上读出来的那份
        QString strErr;  // 20261031 ZJH 读失败原因
        if (!vision::loadSolutionFile(strPath, vision::flowDirOf(m_strRecipeDir), m_registry, &solDisk, &strErr)) {  // 20261031 ZJH 读不出来
            pPage->setMessage(tr("读不了这份配方：%1").arg(strErr), true);  // 20261031 ZJH 页上写原因
            return;      // 20261031 ZJH 不对比
        }
        // 20261011 ZJH Q2c-T11 / 评审 F20：按被比那份自己的锁核（另一流程可能是另一把锁）
        if (m_pSolutionGate && !m_pSolutionGate->requireOther(pPage, solDisk, tr("配方对比"))) {
            if (!m_pSolutionGate->lastError().isEmpty()) {  // 20261031 ZJH 有原因才说，取消不说
                m_pFooter->showHint(m_pSolutionGate->lastError(), 4000);  // 20261031 ZJH 底栏说
                pPage->setMessage(m_pSolutionGate->lastError(), true);    // 20261031 ZJH 页上也写
            }
            return;  // 20261031 ZJH 不对比
        }
        QHash<QString, QString> mapIdCache;   // 一次对比里同一个资产文件可能出现好几次，算一次哈希就够
        // 20261031 ZJH 资产文件的身份：同一个文件只算一次哈希
        const AssetIdFn fnId = [&mapIdCache](const QString& strAsset) {
            const auto it = mapIdCache.constFind(strAsset);  // 20261031 ZJH 查缓存
            if (it != mapIdCache.constEnd()) return it.value();  // 20261031 ZJH 算过就用
            const QString strId = assetFileId(strAsset);         // 20261031 ZJH 第一次：算文件身份
            mapIdCache.insert(strAsset, strId);                  // 20261031 ZJH 记进缓存
            return strId;  // 20261031 ZJH 交回身份
        };
        QApplication::setOverrideCursor(Qt::WaitCursor);   // 模板图大时读文件算哈希要一会儿
        const RecipeDiffResult diff = diffSolutions(m_solution, solDisk, m_registry, fnId);  // 20261031 ZJH 逐项比两份方案
        QApplication::restoreOverrideCursor();             // 20261031 ZJH 恢复光标
        const QString strCurName = QFileInfo(m_pRecipes->currentPath()).fileName();          // 20261031 ZJH 正在跑的那份的文件名
        const bool bSelf = selectedIsCurrent();            // 20261031 ZJH 比的是不是同一份
        const QString strTitleA = tr("正在跑的 %1（内存里的值，含没存盘的改动）").arg(strCurName);       // 20261031 ZJH 左栏标题
        const QString strTitleB = bSelf ? tr("盘上的同一份 %1").arg(QFileInfo(strPath).fileName()) : QFileInfo(strPath).fileName();  // 20261031 ZJH 右栏标题
        pPage->diffPanel()->setDiff(diff, strTitleA, strTitleB);  // 20261031 ZJH 右栏摆对比表
        m_strRecipeDiffRunning = QFileInfo(m_pRecipes->currentPath()).canonicalFilePath();   // 20261027 ZJH 评审 2：对着哪份正在跑的算的
        pPage->setMessage(QString());  // 20261031 ZJH 清掉页上旧消息
        pPage->showRight(RecipeManagerPage::Right::Diff);         // 20261031 ZJH 右栏切到对比表
    });
    // 20260926 ZJH B7 后半：A 是正在跑的这份，勾选的行可以按 A 的值写进**同一流程的其它配方文件**（目标：配方格式、流程同名、不是正在跑的这份）
    pPage->diffPanel()->setPushFn([this, pPage](const QVector<PushItem>& vecItems) {
        if (!requireSolutionUnlock(tr("写入其它配方"))) return;   // 20261011 ZJH Q2c-T11：方案口令（同一流程的配方同一把锁）
        const QString strFlow = vision::flowNameOf(m_solution);  // 20261031 ZJH 正在跑的那份的流程名
        const QString strCurCanon = QFileInfo(m_pRecipes->currentPath()).canonicalFilePath();  // 20261031 ZJH 正在跑的那份的规范路径
        QVector<PushTarget> vecTargets;                     // 20261031 ZJH 可写入的目标配方
        if (!strFlow.isEmpty()) {  // 20261031 ZJH 有流程名才找目标
            for (const vision::RecipeInfo& info : m_pRecipes->recipes()) {                     // 20261031 ZJH 逐份配方
                if (info.strFlow.isEmpty() || info.strFlow != strFlow) continue;               // 20261031 ZJH 不是同一流程的跳过
                if (!strCurCanon.isEmpty() && QFileInfo(info.strPath).canonicalFilePath() == strCurCanon) continue;  // 20261031 ZJH 正在跑的那份跳过
                vecTargets.push_back({info.strName, info.strPath});  // 20261031 ZJH 收为目标
            }
        }
        if (vecTargets.isEmpty()) {   // 20261027 ZJH P2-h1：原来弹信息框（第 4 级），改写在对比表下
            // 20261031 ZJH 没有目标：在对比表下说明为什么
            pPage->diffPanel()->setNote(strFlow.isEmpty()
                                            ? tr("正在跑的是老格式的整份方案（没有流程名），不存在「同一流程的其它配方」。先「另存为新配方」把它变成配方格式，再推")
                                            : tr("方案库里没有别的配方引用流程「%1」，没有可写的目标").arg(strFlow));
            return;  // 20261031 ZJH 不进写入面板
        }
        pPage->pushPanel()->setPush(vecItems, vecTargets);  // 20261031 ZJH 写入面板摆上要写的项与目标
        pPage->showRight(RecipeManagerPage::Right::Push);   // 20261031 ZJH 右栏切到写入面板
    });
    connect(pPage->pushPanel(), &RecipePushPanel::backRequested, this, [pPage] { pPage->showRight(RecipeManagerPage::Right::Diff); });  // 20261031 ZJH 写入面板点「返回」：回对比表
    pPage->pushPanel()->setRunningPathFn([this] { return m_pRecipes ? m_pRecipes->currentPath() : QString(); });   // 20261027 ZJH 评审 2：写之前再核
    // 20261031 ZJH 写入完成：底栏报写了几份文件、几处参数
    connect(pPage->pushPanel(), &RecipePushPanel::written, this, [this](int nFiles, int nChanges) {
        // 20260926 ZJH P3 复查 R14：报真写了几处（各份 vecChanges 之和 = 审计条数），不是勾了几行
        if (nFiles > 0) m_pFooter->showHint(tr("已写入 %1 份配方文件、共 %2 处参数（下次换到它们时生效）").arg(nFiles).arg(nChanges), 8000);
    });
}

// 20261031 ZJH 配方管理页右栏回提示状态，清掉对比与消息
void RunWindow::resetRecipePageRight() {
    if (!m_pRecipePage) return;  // 20261031 ZJH 没建页
    m_pRecipePage->showRight(RecipeManagerPage::Right::Hint);  // 20261031 ZJH 右栏回提示
    m_pRecipePage->setMessage(QString());                      // 20261031 ZJH 清页上消息
    m_strRecipeDiffRunning.clear();  // 20261031 ZJH 忘掉对比是对着哪份算的
}

// 20261031 ZJH 正在跑的配方换了：右栏的对比与写入作废
void RunWindow::dropStaleRecipeDiff() {
    if (!m_pRecipePage || !m_pRecipes || m_pRecipePage->right() == RecipeManagerPage::Right::Hint) return;  // 20261031 ZJH 没建页或右栏本来就是提示
    if (QFileInfo(m_pRecipes->currentPath()).canonicalFilePath() == m_strRecipeDiffRunning) return;   // 20261027 ZJH 还是那一份
    resetRecipePageRight();  // 20261031 ZJH 右栏回提示
    m_pRecipePage->setMessage(tr("正在跑的配方换了：右边的对比作废（要看就再点一次「与正在跑的对比」）"));  // 20261031 ZJH 页上说明为什么作废
}

// 20261031 ZJH 另存为之后切到新配方：情形还允许才切，切成就登记成一步撤销
void RunWindow::switchToForkedRecipe(int nRecipeNo) {
    // 20260922 ZJH 另存为之后「切到刚另存的那份」（原来等对话框关了做；现在页上排一拍做）
    if (nRecipeNo <= 0 || !m_pRecipes) return;
    QString strErr;  // 20261031 ZJH 拒绝或失败的原因
    // 20261027 ZJH P2-h1 评审 4：排的这一拍里情形可能变了——不在调机态、没了增删改配方能力、上面弹着别的框（整块重铺不在模态底下做）：不切
    QString strWhyNot;
    if (AppMode::instance().mode() != AppMode::Mode::Setup) strWhyNot = tr("已经不在调机态");  // 20261031 ZJH 已离开调机态
    else if (!PermGuard::instance().can(Capability::ManageRecipe)) strWhyNot = tr("当前身份不能增删改配方");  // 20261031 ZJH 没了增删改配方能力
    else if (QApplication::activeModalWidget()) strWhyNot = tr("上面还弹着别的框");                        // 20261031 ZJH 上面还弹着别的模态框
    if (!strWhyNot.isEmpty()) {  // 20261031 ZJH 不切
        const QString strMsg = tr("另存为已完成，没有切过去：%1（之后在顶栏下拉里选它）").arg(strWhyNot);                   // 20261031 ZJH 说明另存成了但没切
        m_pFooter->showHint(strMsg, 8000);  // 20261031 ZJH 底栏说
        if (m_pRecipePage) m_pRecipePage->setMessage(strMsg, true);  // 20261031 ZJH 页上也写
        return;  // 20261031 ZJH 不切
    }
    // 20261015 ZJH Q13a 评审 B-C1 / A-I5：同下拉换型那道门（受控没接管、忙、停机都不换）——另存为已经成了，只是不切过去
    if (!lineAllowsRecipeSwitch(&strErr)) {
        const QString strMsg = tr("另存为已完成，没有切过去：%1（之后在顶栏下拉里选它）").arg(strErr);  // 20261031 ZJH 说明另存成了但没切
        m_pFooter->showHint(strMsg, 8000);  // 20261031 ZJH 底栏说
        if (m_pRecipePage) m_pRecipePage->setMessage(strMsg, true);            // 20261031 ZJH 页上也写
        refreshRecipeCombo();               // 20261031 ZJH 顶栏下拉按真实状态刷
        return;  // 20261031 ZJH 不切
    }
    // 20260925 ZJH AlreadyForked：改动已随另存为写进了新配方，缺省的「脏则存」会把同一份改动写回旧配方的文件
    // 20261025 ZJH P2-b2b：进栈，撤销 = 切回原来那份、对齐到切之前
    const QString strFromPath = m_pRecipes->currentPath();
    const QString strFromFlow = undoFlowIdentity();  // 20261031 ZJH 切之前的流程身份，撤销时核对
    const QByteArray baBefore = m_pUndoSession ? m_pUndoSession->stepSnapshot() : QByteArray();  // 20261031 ZJH 切之前的方案快照
    bool bSwitched = false;  // 20261031 ZJH 切成没有
    {
        const QScopedValueRollback<bool> guardOwn(m_bOwnRecipeSwitch, true);   // 20261025 ZJH 自己换的
        bSwitched = m_pRecipes->switchTo(nRecipeNo, &strErr, vision::RecipeManager::UnsavedPolicy::AlreadyForked);  // 20261031 ZJH 切过去，改动已在新配方里不再回写旧的
    }
    if (!bSwitched) {  // 20261031 ZJH 切换失败
        const QString strMsg = tr("切换失败：%1").arg(strErr);   // 20261027 ZJH P2-h1：原来弹告警框，改写在页上与底栏
        m_pFooter->showHint(strMsg, 8000);                  // 20261031 ZJH 底栏说
        if (m_pRecipePage) m_pRecipePage->setMessage(strMsg, true);  // 20261031 ZJH 页上也写
    } else {  // 20261031 ZJH 切成了
        // 20261031 ZJH 登记成一步撤销，撤销即切回原来那份
        const RecipeStepOutcome eOut = recordRecipeStep(tr("另存为新配方并切过去：%1").arg(QFileInfo(m_pRecipes->currentPath()).completeBaseName()),
                                                        strFromPath, strFromFlow, baBefore, true);   // 20261025 ZJH 分出来的（AlreadyForked）
        if (eOut == RecipeStepOutcome::Recorded) hintUndoable(m_pFooter->hintText(), 12000, true);   // 20261031 ZJH 登记成了：底栏带「撤销这一步」
        else if (eOut == RecipeStepOutcome::ClearedOld) m_pFooter->showHint(m_pFooter->hintText() + tr("；之前的撤销记录已作废"), 12000);  // 20261031 ZJH 旧栈被作废：补一句
        if (m_pRecipePage) m_pRecipePage->setMessage(tr("已切到「%1」").arg(QFileInfo(m_pRecipes->currentPath()).completeBaseName()));  // 20261031 ZJH 页上说切到了哪份
    }
    refreshRecipeCombo();  // 20261031 ZJH 顶栏下拉跟上
    reloadRecipePage();    // 20261031 ZJH 列表跟上
}

// 20261031 ZJH 面板编号对应的内建面板部件，认不出返回空
QWidget* RunWindow::panelWidget(const QString& strId) const {
    // 20260914 ZJH 面板 id → 部件。这张表是 ScreenLayout 那层的 PanelId 与本窗口成员之间**唯一**的对应处；
    // 认不出的 id 返回空（布局文件可能来自更新版本，里面有本版还没有的面板），调用方跳过它
    if (strId == QLatin1String(PanelId::kImage))   return m_pGrid;
    if (strId == QLatin1String(PanelId::kVerdict)) return m_pVerdict;  // 20261031 ZJH 判定块
    if (strId == QLatin1String(PanelId::kChecks))  return m_pChecks;   // 20261031 ZJH 检查项表
    if (strId == QLatin1String(PanelId::kStats))   return m_pStats;    // 20261031 ZJH 统计面板
    if (strId == QLatin1String(PanelId::kSpc))     return m_pSpcPanel;     // 20261031 ZJH SPC 面板
    if (strId == QLatin1String(PanelId::kProps))   return m_pProps;        // 20261031 ZJH 参数页签
    if (strId == QLatin1String(PanelId::kRail))    return m_pRail;         // 20261031 ZJH 工位节点栏
    if (strId == QLatin1String(PanelId::kAlarm))   return m_pAlarmPanel;   // 20260915 ZJH M3-T5
    if (strId == QLatin1String(PanelId::kLog))     return m_pLogPanel;     // 20260915 ZJH M3-T5
    if (strId == QLatin1String(PanelId::kHistory)) return m_pHistoryPanel;  // 20260915 ZJH M3-T4
    if (strId == QLatin1String(PanelId::kAsmBoard))  return m_pAsmDashboard;   // 20261011 ZJH Q3-T5
    if (strId == QLatin1String(PanelId::kTplStatus)) return m_pTplStatus;      // 20261011 ZJH Q3-T5
    if (strId == QLatin1String(PanelId::kSideTabs))  return m_pSideTabs;       // 20261022 ZJH 界面 P1-b
    if (strId == QLatin1String(PanelId::kCpk))       return m_pCpkPanel;       // 20261109 ZJH CPK 统计 P1
    return nullptr;  // 20261031 ZJH 认不出的面板编号
}

// 20261031 ZJH 接上装配钩子：写方案与改引擎变量的几个钩子包一层撤销登记，再分给阶段板、看板、检查器、向导
void RunWindow::setAssemblyHooks(AssemblyHooks hooks) {
    // 20261025 ZJH P2-b5a：写方案的几个钩子包成撤销栈里的一步（阶段板、看板、检查器、向导第 2 步那块阶段板共用这一份）
    if (hooks.fnApplyTable) {
        // 20261031 ZJH 包一层：改拍照位置表前取快照、改完登记一步
        hooks.fnApplyTable = [this, fn = hooks.fnApplyTable](const QString& strSt, const QVector<assembly::AsmPosition>& vecRows, QString* pErr) {
            const QByteArray baBefore = undoStepBegin();   // 20261025 ZJH 改前
            const bool bOk = fn(strSt, vecRows, pErr);     // 20261025 ZJH 改表（全量重装、重铺）
            undoStepEnd(tr("改「%1」的拍照位置表").arg(strSt), baBefore);   // 20261025 ZJH 没成也登记：表进了方案、重装没成照样算
            return bOk;                                    // 20261025 ZJH 交回改表的结论
        };
    }
    if (hooks.fnApplySlots) {  // 20261031 ZJH 有改卡槽的钩子才包
        // 20261031 ZJH 包一层：改卡槽前取快照、改完登记一步
        hooks.fnApplySlots = [this, fn = hooks.fnApplySlots](const QString& strSt, const QVector<assembly::AsmSlot>& vecSlots, QString* pErr) {
            const QByteArray baBefore = undoStepBegin();   // 20261025 ZJH 改前
            const bool bOk = fn(strSt, vecSlots, pErr);    // 20261025 ZJH 改卡槽（全量重装、重铺）
            undoStepEnd(tr("改「%1」的卡槽").arg(strSt), baBefore);   // 20261025 ZJH 一步
            return bOk;                                    // 20261025 ZJH 交回改卡槽的结论
        };
    }
    if (hooks.fnSetMachine) {  // 20261031 ZJH 有改机台设置的钩子才包
        // 20261025 ZJH 评审 2：机台面板按住微调箭头会连发——同一个工位 1 s 内合成一步（事后登记：动手前核过，认得的就是改前）
        hooks.fnSetMachine = [this, fn = hooks.fnSetMachine](const QString& strSt, const assembly::AsmMachineDef& machine, QString* pErr) {
            const bool bRecord = !undoStepBegin().isEmpty();   // 20261025 ZJH 调机态、接了会话、不在撤 / 重做途中
            const bool bOk = fn(strSt, machine, pErr);         // 20261025 ZJH 写方案（不重装）；撤回去按结构步重装
            // 20261031 ZJH 同工位机台设置按合并键连着改合成一步，登记成了才提示可撤
            if (bRecord && m_pUndoSession->recordApplied(tr("改「%1」的机台设置").arg(strSt), QStringLiteral("asm/") + strSt + QStringLiteral("/machine"), false)) {
                hintUndoable(tr("改「%1」的机台设置：已生效").arg(strSt), 6000, true);   // 20261025 ZJH 底栏带「撤销这一步」
            }
            return bOk;                                        // 20261025 ZJH 交回写方案的结论
        };
    }
    // 20261025 ZJH P2-b5c：改引擎变量的四个钩子各一步（只换回这一段；运行时按工位现取）
    if (hooks.fnSetOffset) {
        // 20261029 ZJH 审核 A3-2：多带一个界面上看到的品种，原样转给组合根（运行时核）
        hooks.fnSetOffset = [this, fn = hooks.fnSetOffset](const QString& strSt, const QString& strOwner, int nRow, int nAxis, double dValue, QString* pErr) {
            // 20261031 ZJH 补偿量这一段改前改后登记成一步
            return runAsmVarsStep(varsUndoSession(), tr("改「%1」的补偿量").arg(strSt), strSt, m_asmHooks.fnRuntime, AsmVarsPart::Offsets,
                                  [&] { return fn(strSt, strOwner, nRow, nAxis, dValue, pErr); });   // 20261025 ZJH 补偿表
        };
    }
    if (hooks.fnClearBias) {  // 20261031 ZJH 有清偏置的钩子才包
        // 20261031 ZJH 包一层：清 EWMA 偏置登记成一步
        hooks.fnClearBias = [this, fn = hooks.fnClearBias](const QString& strSt, const QString& strOwner, QString* pErr) {
            // 20261031 ZJH 只换回 EWMA 这一段
            return runAsmVarsStep(varsUndoSession(), tr("清「%1」的 EWMA 偏置").arg(strSt), strSt, m_asmHooks.fnRuntime, AsmVarsPart::Ewma,
                                  [&] { return fn(strSt, strOwner, pErr); });   // 20261025 ZJH EWMA 段
        };
    }
    if (hooks.fnRecordGrip) {  // 20261031 ZJH 有记抓取位的钩子才包
        // 20261031 ZJH 包一层：记抓取位登记成一步
        hooks.fnRecordGrip = [this, fn = hooks.fnRecordGrip](const QString& strSt, align::Axis3* pOut, QString* pErr) {
            // 20261031 ZJH 只换回拾取这一段
            return runAsmVarsStep(varsUndoSession(), tr("记「%1」的抓取位").arg(strSt), strSt, m_asmHooks.fnRuntime, AsmVarsPart::Pick,
                                  [&] { return fn(strSt, pOut, pErr); });   // 20261025 ZJH 拾取段
        };
    }
    if (hooks.fnClearPickSlot) {  // 20261031 ZJH 有清示教槽的钩子才包
        // 20261031 ZJH 包一层：清示教槽登记成一步
        hooks.fnClearPickSlot = [this, fn = hooks.fnClearPickSlot](const QString& strSt, const QString& strOwner, int nSlot, QString* pErr) {
            // 20261031 ZJH 只换回拾取这一段
            return runAsmVarsStep(varsUndoSession(), tr("清「%1」的示教槽 %2").arg(strSt).arg(nSlot), strSt, m_asmHooks.fnRuntime, AsmVarsPart::Pick,
                                  [&] { return fn(strSt, strOwner, nSlot, pErr); });   // 20261025 ZJH 拾取段
        };
    }
    if (hooks.fnSetReference) {  // 20261031 ZJH 有设基准的钩子才包
        // 20261031 ZJH 包一层：设基准位置登记成一步
        hooks.fnSetReference = [this, fn = hooks.fnSetReference](const QString& strSt, const QString& strOwner, const QString& strPos, const align::Pose& pose, QString* pErr) {
            // 20261031 ZJH 只换回基准这一段
            return runAsmVarsStep(varsUndoSession(), tr("设「%1」的基准「%2」").arg(strSt, strPos), strSt, m_asmHooks.fnRuntime, AsmVarsPart::Refs,
                                  [&] { return fn(strSt, strOwner, strPos, pose, pErr); });   // 20261026 ZJH P2-g3 基准段
        };
    }
    // 20261025 ZJH P2-b5c：阶段板发「标定」——发之前取一份，等这一次完成再登记
    if (hooks.fnFire) {
        // 20261031 ZJH 包一层：标定动作发出后等它完成再登记，其余动作照发
        hooks.fnFire = [this, fn = hooks.fnFire](const QString& strSt, assembly::AsmAction eAction, QString* pErr) {
            if (eAction == assembly::AsmAction::Calibrate) {   // 20261026 ZJH 评审 3a：发出去了才开始等（没发出去不动已在等的那一份）
                return watchCalibForUndo(strSt, [&] { return fn(strSt, eAction, pErr); });  // 20261031 ZJH 发标定并开始等它完成
            }
            return fn(strSt, eAction, pErr);   // 20261025 ZJH 别的动作：照发
        };
    }
    if (hooks.fnImportDxf) {                   // 20261031 ZJH 有导入机台图的钩子才包
        // 20261031 ZJH 包一层：导入 DXF 前取快照、导完登记一步
        hooks.fnImportDxf = [this, fn = hooks.fnImportDxf](const QString& strSt, const QString& strSrc, QString* pErr) {
            const QByteArray baBefore = undoStepBegin();   // 20261025 ZJH 改前（DXF 按内容拷进配方目录、不覆盖：不用快照文件）
            const bool bOk = fn(strSt, strSrc, pErr);      // 20261025 ZJH 拷文件、写方案
            undoStepEnd(tr("给「%1」导入机台图").arg(strSt), baBefore);   // 20261025 ZJH 一步
            return bOk;                                    // 20261025 ZJH 交回导入的结论
        };
    }
    m_asmHooks = std::move(hooks);   // 20261010 ZJH 记下
    m_pAsmBoard->setHooks(m_asmHooks);  // 20261031 ZJH 工作台阶段板用这一份
    if (m_pAsmDashboard) m_pAsmDashboard->setHooks(m_asmHooks);   // 20261011 ZJH Q3-T5：A 面看板同一份
    if (m_pAsmInspector) m_pAsmInspector->setHooks(m_asmHooks);   // 20261011 ZJH Q2a-T8：检查器同一份钩子
}

// 20261031 ZJH 顶栏显示当前用户、角色与是否已登录
void RunWindow::setUserText(const QString& strName, const QString& strRole, bool bLoggedIn) {
    m_pTopBar->setUser(strName, strRole, bLoggedIn);  // 20261031 ZJH 转给顶栏
}

// 20261031 ZJH 接上报警中心：报警面板、底栏提示与顶栏徽标都跟着它
void RunWindow::setAlarmCenter(AlarmCenter* pCenter) {
    m_pAlarmPanel->setCenter(pCenter);  // 20261031 ZJH 报警面板读这个中心
    m_pAlarmCenter = pCenter;   // 20260915 ZJH M8-T3 第三刀：按钮控件「确认全部报警」
    if (!pCenter) return;       // 20261031 ZJH 没给就不接信号
    // 20261031 ZJH 新报警到达：底栏说一句来源与内容
    connect(pCenter, &AlarmCenter::raised, this, [this](const AlarmRecord& rec) {
        m_pFooter->showHint(tr("报警：%1 — %2").arg(rec.strSource, rec.strText), 5000);  // 20261031 ZJH 摆 5 秒
    });
    // 20261022 ZJH 界面 P1-b：任何新增 / 确认 / 清空之后，顶栏徽标与右栏报警页签的条数跟上
    connect(pCenter, &AlarmCenter::changed, this, &RunWindow::refreshAlarmBadge);
    refreshAlarmBadge();   // 20261022 ZJH 接上那一刻摆一次（开机恢复的未确认报警这时已在台账里）
}

// 20261022 ZJH 界面 P1-b：顶栏报警徽标与右栏报警页签的条数（见头文件）
void RunWindow::refreshAlarmBadge() {
    int nUnacked = 0;       // 20261022 ZJH 未确认条数
    bool bError = false;    // 20261022 ZJH 未确认里有没有错误级
    if (m_pAlarmCenter) {   // 20261031 ZJH 有报警中心才数
        for (const AlarmRecord& r : m_pAlarmCenter->records()) {   // 20261022 ZJH 台账（最新在前）
            if (r.bAcked) continue;                                // 20261022 ZJH 确认过的不算
            ++nUnacked;     // 20261031 ZJH 未确认计数
            bError = bError || r.level == AlarmLevel::Error;       // 20261022 ZJH 有一条错误级就算红
        }
    }
    m_pTopBar->setAlarmState(nUnacked, bError);   // 20261022 ZJH 顶栏徽标（0 = 藏起）
    if (m_pSideTabs) m_pSideTabs->setPageSuffix(QLatin1String(PanelId::kAlarm), nUnacked > 0 ? QString::number(nUnacked) : QString());   // 20261022 ZJH 页签「报警 3」
}

// 20261022 ZJH 界面 P1-b：点了报警徽标（见头文件）
void RunWindow::onAlarmChipClicked() {
    // 20261022 ZJH ① 生产态、右栏页签上屏且收着报警页：切过去（一步到位，确认就在那一页）
    if (AppMode::instance().mode() == AppMode::Mode::Run && m_pSideTabs && m_pSideTabs->isVisible()
        && m_pSideTabs->showPage(QLatin1String(PanelId::kAlarm))) return;
    // 20261022 ZJH ② 报警面板单独摆在画面上：它就在眼前，什么都不用做
    if (m_pAlarmPanel && m_pAlarmPanel->isVisible()) return;
    // 20261022 ZJH ③ 画面上没有报警页（调机态、现场布局没摆）：在徽标下面弹小菜单——最近几条 + 全部确认（只这一层，不另开窗口）
    if (!m_pAlarmCenter) return;
    QMenu menu(this);  // 20261031 ZJH 弹出菜单，本窗口作父
    int nShown = 0;   // 20261022 ZJH 列了几条
    for (const AlarmRecord& r : m_pAlarmCenter->records()) {   // 20261022 ZJH 最新在前
        if (r.bAcked) continue;                                // 20261022 ZJH 只列没确认的
        if (nShown >= 8) break;                                // 20261022 ZJH 最多 8 条（再多去报警页看）
        // 20261028 ZJH P3-b：级别用菜单项图标表示（出错 circle-x / 其余 triangle-alert；原字前的 ● ○）——项是灰的（只看），灰着也靠形状分得开
        const char* szLevelIcon = r.level == AlarmLevel::Error ? icons::kError : icons::kAlarm;   // 20261028 ZJH 级别 → 图标
        // 20261031 ZJH 菜单项：级别图标加来源与内容
        QAction* pItem = menu.addAction(themedIcon(QString::fromLatin1(szLevelIcon), r.level == AlarmLevel::Error ? IconTone::Ng : IconTone::Warn),
                                        QStringLiteral("%1 — %2").arg(r.strSource, r.strText));   // 20261028 ZJH 来源 — 内容；i18n: skip（数据拼接）
        pItem->setEnabled(false);                              // 20261022 ZJH 只看
        ++nShown;              // 20261031 ZJH 列了几条
    }
    if (nShown == 0) return;   // 20261022 ZJH 点下去的那一刻刚好都确认了：不弹
    menu.addSeparator();       // 20261031 ZJH 与「全部确认」隔开
    QAction* pAckAll = menu.addAction(tr("全部确认（%1 条）").arg(m_pAlarmCenter->activeCount()));  // 20261031 ZJH 菜单项「全部确认」
    QWidget* pChip = m_pTopBar->alarmChipWidget();       // 20261031 ZJH 徽标本身，用来定菜单位置
    QAction* pChosen = menu.exec(pChip ? pChip->mapToGlobal(QPoint(0, pChip->height())) : QCursor::pos());  // 20261031 ZJH 菜单弹在徽标正下方，取不到就弹在光标处
    if (pChosen != pAckAll || !m_pAlarmCenter) return;   // 20261022 ZJH 没选「全部确认」（或菜单期间报警中心没了）
    // 20261022 ZJH 与报警面板「全部确认」同一道能力闸（三种角色现在都有；角色表以后可配时不用再改这里）
    if (!PermGuard::instance().require(Capability::AckAlarm)) return;
    if (m_pAlarmCenter) m_pAlarmCenter->ackAll();   // 20261022 ZJH 登录框是嵌套事件循环：回来再判一次
}

// 20261031 ZJH 接上日志快照的取数函数，交给日志面板
void RunWindow::setLogSnapshotFn(LogPanel::SnapshotFn fn) {
    m_pLogPanel->setSnapshotFn(std::move(fn));  // 20261031 ZJH 转给日志面板
}

// 20261031 ZJH 接上历史记录库，交给历史面板
void RunWindow::setHistoryStore(HistoryStore* pStore) {
    m_pHistoryPanel->setStore(pStore);  // 20261031 ZJH 转给历史面板
    if (pStore) {   // 20261111 ZJH 多路存图：给台账装多路拆分函数，多相机 / 多图像源工位入账时各路留缩略图（点开一件时分格看各路）
        // 20261111 ZJH QPointer 护着：台账比窗口活得久时，窗口析构后再来的记录不会碰悬空的 this
        pStore->setRouteSplitter([pSelf = QPointer<RunWindow>(this)](const RecordView& v) {
            return pSelf ? pSelf->historyRoutesOf(v) : QVector<HistoryRouteSource>();   // 20261111 ZJH 窗口没了就当单路
        });
    }
}

// 20261111 ZJH 多路存图（历史）：一条记录拆成各路，拆法就是运行画面网格那一套（recordViewForTile），格子顺序与路名也一样
QVector<HistoryRouteSource> RunWindow::historyRoutesOf(const RecordView& v) const {
    QVector<HistoryRouteSource> out;   // 20261111 ZJH 各路，单路工位交空
    const vision::StationDef* pDef = m_solution.station(v.strStation);   // 20261111 ZJH 按此刻的方案拆
    if (!pDef) return out;   // 20261111 ZJH 方案里没了（防御）
    const QStringList lstCams = tileRoutesOf(*pDef);   // 20261111 ZJH 相机表；多图像源工位是各路的帧标签
    if (lstCams.size() < 2) return out;                // 20261111 ZJH 不足两路：单路
    // 20261111 ZJH 评审：副格直接按路表构造（不看网格此刻摆了什么——从机 / 网格不摆的多路工位，历史也要按路分）；
    // 历史只要各路的像素：丢掉显示包，recordViewForTile 在没有显示包时早退、不用节点表，所以传空表（不白算 overlayRouteOf）
    RecordView vImg = v;   // 20261111 ZJH 拷一份
    vImg.pDisplay.reset();
    const QHash<QString, QString> mapNoNodes;   // 20261111 ZJH 空节点表：没有显示包，用不上
    // 20261111 ZJH 主格那一份：路名取第一路的相机名 / 图像源节点名
    // 20261111 ZJH 路名：相机工位（含混合工位）里的路标签 = 读盘路，名字与网格里读盘格的标题同一个写法（diskRouteLabel）；纯读盘多源工位仍是图像源节点名
    const bool bCamStation = !vision::stationTriggerCameras(*pDef).isEmpty();   // 20261111 ZJH 是相机工位（有相机表）
    const auto fnRouteName = [pDef, bCamStation](const QString& strCam) {   // 20261111 ZJH 一路的路名
        if (bCamStation && vision::isRouteFrameTag(strCam)) return diskRouteLabel(*pDef, vision::routeNodeOfFrameTag(strCam));   // 20261111 ZJH 混合工位的读盘路
        return vision::routeNodeOfFrameTag(strCam);   // 20261111 ZJH 相机名 / 纯读盘工位的图像源节点名
    };
    out.push_back(HistoryRouteSource{fnRouteName(lstCams.first()),
                                     recordViewForTile(vImg, GridTile{v.strStation, v.strStation, QString(), QString()}, lstCams, mapNoNodes)});
    for (const QString& strCam : lstCams.mid(1)) {   // 20261111 ZJH 各副格（第二路起），顺序与网格的格子一致
        GridTile tile;                   // 20261111 ZJH 这一路的格子（只用到 strCamera）
        tile.strKey = v.strStation;      // 20261111 ZJH 键：工位名（recordViewForTile 不看它）
        tile.strStation = v.strStation;  // 20261111 ZJH 归这个工位
        tile.strCamera = strCam;         // 20261111 ZJH 画这一路的帧（相机名 / 路标签）
        out.push_back(HistoryRouteSource{fnRouteName(strCam), recordViewForTile(vImg, tile, lstCams, mapNoNodes)});   // 20261111 ZJH 路名 + 这一路那一份
    }
    return out;   // 20261111 ZJH 交回
}

// 20260922 ZJH **窗口收敛第②步：接管流程编辑器的部件**（D1：三窗口收敛为一主窗口）。
// 见头文件那段理由：逻辑留在 FlowEditController（它原地退化成不露面的控制器），本窗口只负责摆。
//
// **reparent 就发生在这里，仅此一次、在启动期。** addWidget 会把部件挂到 m_pPanelHost 名下；
// 之后 applyPanels 换态只做 removeWidget + hide，父子关系再不动——设计 §3.4 守的就是这条
// （预览条里嵌的是原生 HALCON 窗口，反复 reparent 会出事）。
void RunWindow::setUndoSession(UndoSession* pSession) {
    if (m_pUndoSession) disconnect(m_pUndoSession, nullptr, this, nullptr);   // 20261025 ZJH 评审 10：换 / 摘会话先断开旧的（按钮、底栏不再跟着它）
    m_pUndoSession = pSession;  // 20261031 ZJH 存下会话
    m_pTopBar->setUndoAvailable(pSession != nullptr);   // 20261025 ZJH 有会话才有「↶ / ↷」（露面还要调机态）
    // 20261025 ZJH 全窗口快捷键（P2b-7）：编辑器那几处已停掉（两份同键会撞成谁都不响应）；文字框里打字时的 Ctrl+Z 照旧归文字框（它先接快捷键覆盖事件）。只建一次
    if (m_vecUndoShortcuts.isEmpty()) {
        const auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {  // 20261031 ZJH 建一个全窗口快捷键的小工具
            auto* pSc = new QShortcut(seq, this);  // 20261031 ZJH 本窗口作父
            pSc->setContext(Qt::WindowShortcut);   // 20261031 ZJH 窗口范围内生效
            connect(pSc, &QShortcut::activated, this, [this, bUndo] { undoRedo(bUndo); });  // 20261031 ZJH 按下就撤销或重做
            m_vecUndoShortcuts << pSc;             // 20261031 ZJH 记下以便统一开关
        };
        fnShortcut(keys::undo(), true);            // 20261031 ZJH 撤销键
        fnShortcut(keys::redo(), false);           // 20261031 ZJH 重做键
        fnShortcut(keys::redoAlt(), false);        // 20261031 ZJH 重做的另一组键
    }
    // 20261025 ZJH 有会话且调机态才开（P2b-5；applyAppMode 跟着开关）。评审 10：摘了会话要关——编辑器那边同键的快捷键恢复了，两份都开会撞键
    const bool bOn = pSession && AppMode::instance().mode() == AppMode::Mode::Setup;
    for (QShortcut* pSc : m_vecUndoShortcuts) pSc->setEnabled(bOn);                       // 20261031 ZJH 按会话与模式统一开关
    if (pSession) {  // 20261031 ZJH 有会话才接信号
        connect(pSession, &UndoSession::changed, this, &RunWindow::refreshUndoButtons);   // 20261025 ZJH 栈变了：按钮跟上
        connect(pSession, &UndoSession::cleared, this, [this](const QString& strReason) { m_pFooter->showHint(strReason, 8000); });   // 20261025 ZJH 清过栈：底栏说原因
        // 20261025 ZJH P2-b2 评审 10：撤 / 重做写回过配方文件（删工位撤回）——方案库重扫，下拉跟上（删掉的不留幽灵项）
        pSession->setFilesWrittenFn([this] {
            if (!m_pRecipes) return;  // 20261031 ZJH 没接换型管理器
            m_pRecipes->rescan(m_strRecipeDir);  // 20261031 ZJH 重扫配方目录
            refreshRecipeCombo();                // 20261031 ZJH 刷新顶栏两个下拉
        });
        // 20261025 ZJH P2-b5a：装配拍照位置表、向导草稿在停手 0.8 s 里——撤之前先生效、登记上（撤的就是它）。同一个会话只挂一次
        if (m_pFlushHookedFor != pSession) {
            m_pFlushHookedFor = pSession;            // 20261025 ZJH 记下挂在哪个会话
            const QPointer<RunWindow> pSelf(this);   // 20261025 ZJH 窗口先没了：不做
            // 20261031 ZJH 撤之前先把停手还没落的改动落掉并登记
            pSession->addFlushFn([pSelf, pSession] {
                if (!pSelf || pSelf->m_pUndoSession != pSession) return;   // 20261025 ZJH 窗口没了 / 摘了会话：不替旧会话落
                if (pSelf->m_pAsmBoard) pSelf->m_pAsmBoard->flushPendingTable();   // 20261025 ZJH 工作台那块阶段板
                if (pSelf->m_pAsmWizard) pSelf->m_pAsmWizard->flushPendingForUndo();   // 20261025 ZJH 向导（第 2 步阶段板 + 草稿）
                pSelf->pollCalibUndo();   // 20261026 ZJH 评审 3c：刚完成、还没轮到 200 ms 那一拍的标定先登记上（不然撤的是上一步、之后它入栈截掉重做）
            });
        }
        // 20261109 ZJH CPK 统计 P1：快照还原之后（撤 / 重做了统计项或规格）——数据层与设置页按方案重读。同一个会话只挂一次
        if (m_pCpkHookedFor != pSession) {
            m_pCpkHookedFor = pSession;                // 20261109 ZJH 记下挂在哪个会话
            const QPointer<RunWindow> pSelf(this);     // 20261109 ZJH 窗口先没了：不做
            pSession->addRestoreListener([pSelf, pSession] {
                if (!pSelf || pSelf->m_pUndoSession != pSession) return;   // 20261109 ZJH 窗口没了 / 摘了会话：不做
                pSelf->syncCpk();                      // 20261109 ZJH 按方案重读
            });
        }
    }
    refreshUndoButtons();  // 20261031 ZJH 按会话此刻状态刷顶栏按钮
}

// 20261031 ZJH 顶栏「标定」与图像源页「去标定」共用：调机态且有标定权限，就请组合根为这个工位开标定向导
void RunWindow::requestCalibration(const QString& strStation, const QString& strCameraReq) {
    if (!guardSetupOnly(tr("做标定"))) return;                              // 20260915 ZJH 调机态才做
    if (!PermGuard::instance().require(Capability::Calibrate)) return;   // 20260915 ZJH M8-T1：标定权限（不够时弹登录）
    if (strStation.isEmpty()) {  // 20261031 ZJH 没选工位
        // 20260923 ZJH 提示语也要按态说对——指着一个当前看不见的面板让用户去点，比不提示更糟
        m_pFooter->showHint(m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup
                                ? tr("先在编辑区顶栏选一个工位，再点「标定」")
                                : tr("先在左栏点一个工位，再点「标定」"), 3000);
        return;                        // 20261031 ZJH 不开
    }
    // 20261111 ZJH P4：多相机工位——没指定相机时先选一台（列出每台相机的标定状态）；单相机工位不问
    QString strCamera = strCameraReq;   // 20261111 ZJH 要标的相机
    if (const vision::StationDef* pDef = m_solution.station(strStation); pDef && pDef->lstCameras.size() >= 2 && !vision::isAssemblyStation(*pDef)) {   // 20261111 评审 m6：对位整站不按相机分标定（装配器不读 cameraCalibrations），不弹选相机窗
        if (strCamera.isEmpty()) {
            QStringList lstItems;   // 20261111 ZJH 每台相机一项（带标定状态）
            for (const QString& strCam : pDef->lstCameras) {
                lstItems << (pDef->calibrationOf(strCam).isEmpty() ? tr("%1（未标定）").arg(strCam) : tr("%1（已标定）").arg(strCam));
            }
            bool bOk = false;   // 20261111 ZJH 选了没有
            const QString strPick = QInputDialog::getItem(this, tr("标定哪台相机"), tr("这个工位有多台相机，每台相机各自一份标定。标定哪一台？"), lstItems, 0, false, &bOk);
            if (!bOk) return;   // 20261111 ZJH 取消
            const int nIdx = static_cast<int>(lstItems.indexOf(strPick));   // 20261111 ZJH 选的是第几项
            strCamera = pDef->lstCameras.value(nIdx);   // 20261111 ZJH 对应的相机
        }
    } else {
        strCamera.clear();   // 20261111 ZJH 单相机工位没有「哪一台」
    }
    emit calibRequested(strStation, strCamera);   // 20260915 ZJH 组合根开标定向导（20261111 ZJH P4：带上相机）
}

// 20261109 ZJH CPK 统计 P1：方案里的统计项 / 规格变了——数据层（统计项变了的工位重查、规格变了当场重算）与设置页按方案重读
void RunWindow::syncCpk() {
    if (m_pCpkStore) m_pCpkStore->syncFromSolution();   // 20261109 ZJH 页签跟上
    if (m_pCpkSettings) m_pCpkSettings->syncFromSolution();   // 20261109 ZJH 设置页跟上（真变了才重填：改参数也走这里，别冲掉添加下拉里正选着的）
    if (m_pCpkSettingsAsm) m_pCpkSettingsAsm->syncFromSolution();   // 20261109 ZJH P2：对位那一块同样跟上
    if (m_pCpkStatsPage) m_pCpkStatsPage->syncFromSolution();       // 20261109 ZJH P3：统计页（设置块 + 取值变了重查、只差规格当场重算）
}

// 20261109 ZJH CPK 统计 P2：一块 CPK 设置接上本窗口的提交与候选（见头文件）
void RunWindow::wireCpkSettings(CpkSettingsPanel* pPanel, bool bStatsPage) {
    if (!pPanel) return;   // 20261109 ZJH 没有：不接
    // 20261109 ZJH 改一步经本窗口提交（权限、撤销登记、通知页签）；P3：统计页那一块带上标记（生产态也登记）
    pPanel->setCommitFn([this, bStatsPage](const QString& strText, const QString& strMergeKey, const CpkSettingsPanel::WriteFn& fnWrite, QString* pWhy) {
        return commitCpkStep(strText, strMergeKey, fnWrite, pWhy, bStatsPage);   // 20261109 ZJH 交回写成没有
    });
    pPanel->setCandidatesFn([this](const QString& strStation) { return cpkCandidates(strStation); });   // 20261109 ZJH 添加的候选（三类）
}

// 20261109 ZJH CPK 统计 P2：一块 CPK 设置跟着这个工位、按权限设只读（同上下限总表的口径）
void RunWindow::syncCpkSettingsStation(CpkSettingsPanel* pPanel, const QString& strStation) {
    if (!pPanel) return;   // 20261109 ZJH 没有：不做
    pPanel->setStation(strStation);                                          // 20261109 ZJH 换工位（同一个不重填）
    const bool bCanEdit = PermGuard::instance().can(Capability::EditParams);  // 20261109 ZJH 有没有改参数权限
    pPanel->setReadOnly(!bCanEdit, bCanEdit ? QString() : tr("没有「改参数」权限：CPK 统计项与规格只能看"));   // 20261109 ZJH 只读与原因
}

// 20261109 ZJH CPK 统计 P2：这个工位可加的取值（见头文件）
QVector<CpkSeenItem> RunWindow::cpkCandidates(const QString& strStation) const {
    // 20261109 ZJH ① 检查项：数据层见过的（记录库里 + 来过的件）并上最近一次的（试跑 / 产线）
    QVector<CpkSeenItem> vec = m_pCpkStore ? m_pCpkStore->seenItems(strStation) : QVector<CpkSeenItem>();   // 20261109 ZJH 数据层见过的
    QVector<CpkSeenItem> vecLatest;                        // 20261109 ZJH 最近一次的
    for (const abi::CheckItem& c : latestCheckItems(strStation)) vecLatest.push_back(CpkSeenItem{c.strNode, c.strName, c.strUnit});   // 20261109 ZJH 逐项
    cpkMergeSeen(&vec, vecLatest);                         // 20261109 ZJH 并起来（去重）
    const vision::StationDef* pDef = m_solution.station(strStation);   // 20261109 ZJH 方案里的这个工位
    if (!pDef) return vec;                                 // 20261109 ZJH 工位不在：只有检查项
    // 20261109 ZJH ② 对位结果键：对位工位每件都存（产品偏差 / 复检偏差 / 贴合残差）
    if (vision::isAssemblyStation(*pDef)) {
        for (const QString& strKey : vision::cpkAsmKeys()) {   // 20261109 ZJH 九个固定键
            vec.push_back(CpkSeenItem{QString(), strKey, vision::cpkAsmKeyUnit(strKey), vision::CpkKind::Assembly, vision::cpkAsmKeyName(strKey)});   // 20261109 ZJH 显示键的显示名
        }
    }
    // 20261109 ZJH ③ 工具字段：流程里各节点的数值输出（注册表的输出规格；结果表的键 = 节点.字段）——单值的整数 / 浮点，不含 ok / err（判定与错误码不是测量值）
    for (const vision::FlowNode& node : pDef->flow.nodes) {   // 20261109 ZJH 按节点先后
        for (const abi::FieldDesc& f : m_registry.outputFields(node.strType)) {   // 20261109 ZJH 这个节点的输出
            if (!cpkFieldEligible(f)) continue;   // 20261110 ZJH P3：单值的数、不含 ok / err（判据与一键加入共用 cpkFieldEligible）
            const QString strDisp = node.strName + QStringLiteral(" · ") + trToolField(f.strDisplay.isEmpty() ? f.strName : f.strDisplay);   // 20261109 ZJH 「节点 · 字段显示名」（按界面语言）
            vec.push_back(CpkSeenItem{node.strName, f.strName, f.strUnit, vision::CpkKind::ToolField, strDisp});   // 20261109 ZJH 收一个
        }
    }
    return vec;   // 20261109 ZJH 交回
}

// 20261109 ZJH CPK 统计 P1：设置页的一步（见头文件）
bool RunWindow::commitCpkStep(const QString& strText, const QString& strMergeKey, const std::function<bool(QString*)>& fnWrite, QString* pWhy, bool bStatsPage) {
    if (!PermGuard::instance().can(Capability::EditParams)) {   // 20261109 ZJH 统计项与规格同判定上下限：要「改参数」能力
        if (pWhy) *pWhy = tr("没有「改参数」权限：CPK 统计项与规格只能看");   // 20261109 ZJH 说原因
        return false;                                            // 20261109 ZJH 不写
    }
    // 20261109 ZJH 调机态、接了会话、不在撤 / 重做途中才登记（生产态 / 撤销途中写的是栈外写入，同 recordUndoStep 的口径）。
    // 20261109 ZJH P3（设计「P3 定」撤销）：统计页那一块生产态也登记——下面先核栈外写入（PLC / 远程写过就清栈，同进调机态那一次，只是提前），
    // 于是改前 = 写之前那一刻认得的方案、这一步只含这一格的 CPK 改动，不吞生产时别人写进来的；生产态撤它走统计页上的撤销（只放行只差 CPK 的步）
    const bool bSetup = AppMode::instance().mode() == AppMode::Mode::Setup;   // 20261109 ZJH 此刻在调机态
    const bool bRecord = m_pUndoSession && (bSetup || bStatsPage) && !m_pUndoSession->stepping();
    if (bRecord) m_pUndoSession->checkUntouched();   // 20261109 ZJH 之前的栈外写入：清栈（不并进这一步）
    QString strErr;                                  // 20261109 ZJH 写不成的原因
    if (!fnWrite || !fnWrite(&strErr)) {             // 20261109 ZJH 写方案（统计项进工位 extra、规格进当前配方）
        if (pWhy) *pWhy = strErr;                    // 20261109 ZJH 交出原因
        return false;                                // 20261109 ZJH 没写成
    }
    // 20261109 ZJH 事后登记成一步（改前 = 上一次认得的方案）；同一格连着改 1 s 内合成一步（合并键）。
    // 20261109 ZJH P3：统计页那一块不认编辑器的工位（撤它不切编辑区的工位：生产态编辑区根本没露）
    if (bRecord && m_pUndoSession->recordApplied(strText, strMergeKey, !bStatsPage)) hintUndoable(tr("%1：已生效").arg(strText), 6000, true);   // 20261109 ZJH 底栏带「撤销这一步」
    syncCpk();    // 20261109 ZJH 页签当场重算、设置页重读
    return true;  // 20261109 ZJH 写成
}

// 20261110 ZJH P3 一键进 CPK：工作区右键「加入 CPK 统计」（见头文件）。写方案这一步走 commitCpkStep：权限、撤销登记、通知页签与「CPK 设置页添加」同一条路
void RunWindow::addCpkToolField(const QString& strStation, const QString& strNode, const QString& strField) {
    const CpkQuickState eState = cpkQuickState(m_solution, m_registry, strStation, strNode, strField);   // 20261110 ZJH P3：此刻的状态
    // 20261110 ZJH P3：已加过：不写、不进撤销栈，只说一句
    if (eState == CpkQuickState::Added) {
        m_pFooter->showHint(tr("「%1.%2」已经在 CPK 统计里").arg(strNode, strField), 4000);   // 20261110 ZJH P3：说已加入
        return;   // 20261110 ZJH P3：不重复加
    }
    // 20261110 ZJH P3：加不了（节点不在、不是单值数值输出）：说一句
    if (eState == CpkQuickState::Unavailable) {
        m_pFooter->showHint(tr("「%1.%2」不是能统计的数值输出").arg(strNode, strField), 4000);   // 20261110 ZJH P3：说加不了
        return;   // 20261110 ZJH P3：不写
    }
    QString strDisp = strNode + QStringLiteral(" · ") + strField;   // 20261110 ZJH P3：显示名「节点 · 字段显示名」（同 CPK 设置页候选的拼法）
    for (const abi::FieldDesc& fd : m_registry.outputFields(m_solution.station(strStation)->flow.node(strNode)->strType)) {   // 20261110 ZJH P3：状态已核过工位与节点在
        if (fd.strName == strField) { strDisp = strNode + QStringLiteral(" · ") + trToolField(fd.strDisplay.isEmpty() ? fd.strName : fd.strDisplay); break; }   // 20261110 ZJH P3：取字段显示名（按界面语言）
    }
    QString strWhy;   // 20261110 ZJH P3：没写成的原因
    const bool bOk = commitCpkStep(tr("添加 CPK 统计项「%1」").arg(strDisp), QString(), [this, strStation, strNode, strField, strDisp](QString* pWhy) {
        bool bAdded = false;   // 20261110 ZJH P3：这一次真加了没有
        return addToolFieldToCpk(m_solution, m_registry, strStation, strNode, strField, strDisp, &bAdded, pWhy);   // 20261110 ZJH P3：写统计项（+ 规格）
    }, &strWhy, false);   // 20261110 ZJH P3：同设置页「添加」的口径（调机态登记撤销）
    if (!bOk) m_pFooter->showHint(strWhy.isEmpty() ? tr("没加进 CPK 统计") : strWhy, 5000);   // 20261110 ZJH P3：没成说原因（成了由 commitCpkStep 说「已生效」并带撤销钮）
}

// 20261109 ZJH CPK 统计 P1：页签「设置…」（见头文件）
// 20261109 ZJH P3（设计「P3 定」）：原来进调机态（闸门框、接管）→ 判定页 / ④ 页底；现在开统计页、选这个工位、展开页上的 CPK 统计项——
// 生产态看着数就能填规格、不切态不接管；候选三类、提交与撤销同那两块（同一套 wireCpkSettings），判定页底、④ 页底照旧留着给调机流程里顺手改
void RunWindow::openCpkSettings(const QString& strStation) {
    openCpkStatsPage(strStation, true);   // 20261109 ZJH 统计页 + 展开设置
}

// 20261031 ZJH 设定整线判定参与的工位与这一段的代号，两个及以上才露整线判定条
void RunWindow::setLineVerdictStations(const QStringList& lstStations, quint64 nGeneration) {
    m_lstLineVerdictStations = lstStations;   // 20261026 ZJH 记下
    m_nLineVerdictGen = nGeneration;          // 20261026 ZJH 这一段（之后只认这一段的结论）
    m_nLineVerdictTotal = 0;                  // 20261026 ZJH 累计从头
    const bool bShow = lstStations.size() >= 2 && !(m_pLinkStrip && m_pLinkStrip->isVisibleTo(this));   // 20261026 ZJH 两个及以上、主从横栏没露
    m_pLineVerdictBar->setChipText(bShow ? tr("整线：等第一件（%1）").arg(lstStations.join(tr("、"))) : QString());   // 20261026 ZJH 开线清零后的样子
    if (m_nLineVerdictStyle != -1) {   // 20261026 ZJH 还没有结论：跟主题（之前着过色才重设）
        clearThemedStyle(m_pLineVerdictBar);   // 20261028 ZJH P3-e 评审：清掉（以后切主题也不再设）
        m_nLineVerdictStyle = -1;              // 20261031 ZJH 标记成跟主题的缺省样式
    }
    m_pLineVerdictHost->setVisible(bShow);   // 20261026 ZJH 露 / 藏
}

// 20261031 ZJH 收到一件整线判定：只认这一段的、累计不倒退的，按 OK 或 NG 着色写到整线判定条
void RunWindow::setLineVerdict(const vision::LineVerdict& v, quint64 nPass, quint64 nTotal) {
    // 20261026 ZJH 评审 I1：主从横栏后露出来了（它等第一条链路状态才露）——单机条藏起来、不写
    if (m_pLinkStrip && m_pLinkStrip->isVisibleTo(this)) {
        m_pLineVerdictHost->hide();                    // 20261031 ZJH 单机整线条藏起来
        return;  // 20261031 ZJH 不写
    }
    if (m_lstLineVerdictStations.size() < 2) return;   // 20261026 ZJH 不露的时候不写
    if (v.nGeneration != m_nLineVerdictGen) return;    // 20261026 ZJH 评审 I2：上一段排在路上的结论
    if (nTotal < m_nLineVerdictTotal) return;          // 20261026 ZJH 评审 I3：同一段先判的那件后到（累计不倒退）
    m_nLineVerdictTotal = nTotal;                      // 20261026 ZJH 记下
    m_pLineVerdictBar->setChipText(quartz::ui::lineVerdictBarText(v, nPass, nTotal));   // 20261026 ZJH 这一件
    const int nStyle = v.bOk ? 1 : 0;   // 20261026 ZJH 这一件的配色
    if (nStyle != m_nLineVerdictStyle) {   // 20261026 ZJH 评审 M2：翻转了才重设（setStyleSheet 每次都会重新 polish）
        const bool bOk = v.bOk;   // 20261028 ZJH 这一件 OK 否（按值捕获进生成函数）
        // 20261026 ZJH OK 绿、NG 红。20261028 ZJH P3-e 评审（审核 V18）：登记成跟主题——原来只在结论翻转时重设，切主题后连续同结论会一直停在旧主题的字色
        bindThemedStyle(m_pLineVerdictBar, [bOk](const ThemeTokens& t) {
            return QStringLiteral("#lineVerdictBar { color: %1; font-weight: bold; }").arg((bOk ? t.colorOkText : t.colorNgText).name());   // 20261028 ZJH i18n: skip（样式表）
        });
        m_nLineVerdictStyle = nStyle;  // 20261031 ZJH 记下此刻的配色
    }
    m_pLineVerdictHost->show();   // 20261026 ZJH 露
}

QString RunWindow::lineVerdictCaption() const { return m_pLineVerdictBar->chipText(); }   // 20261026 ZJH 用例看（全文）

bool RunWindow::lineVerdictBarShown() const { return m_pLineVerdictHost->isVisibleTo(this); }   // 20261026 ZJH 用例看

// 20261031 ZJH 按撤销会话此刻的状态刷新顶栏撤销与重做按钮
void RunWindow::refreshUndoButtons() {
    refreshStatsUndo();      // 20261109 ZJH CPK 统计 P3：统计页上那一对跟着（生产态才露）
    if (!m_pUndoSession) {   // 20261025 ZJH 没有会话：灰着（也不露面）
        m_pTopBar->setUndoState(false, QString(), false, QString());  // 20261031 ZJH 两颗都灰
        return;              // 20261031 ZJH 没会话到此为止
    }
    m_pTopBar->setUndoState(m_pUndoSession->canUndo(), m_pUndoSession->undoText(), m_pUndoSession->canRedo(), m_pUndoSession->redoText());  // 20261031 ZJH 能不能撤、撤的是什么，能不能重做、重做的是什么
}

// 20261031 ZJH 撤销与重做的门：只在调机态放行，不放行时原因写进 pWhy
bool RunWindow::undoGate(QString* pWhy, bool* pCpkOnly) const {
    if (pCpkOnly) *pCpkOnly = false;   // 20261109 ZJH 先按「不是只差 CPK 的那一种放行」
    if (AppMode::instance().mode() == AppMode::Mode::Setup) return true;   // 20261031 ZJH 调机态：放行
    // 20261109 ZJH CPK 统计 P3（设计「P3 定」撤销）：生产态统计页开着、正在撤 / 重做——只放行只差 CPK 两键的那一步（统计页上改的规格 / 统计项）：
    // 它的撤销走热换（applyCpkStep），不重装、不碰产线；别的步照旧要进调机态（P2b-5：生产态不撤结构与参数）
    if (m_bStatsOpen && m_nUndoDir != 0 && m_pUndoSession) {
        if (!PermGuard::instance().can(Capability::EditParams)) {   // 20261109 ZJH 改规格要「改参数」，撤它也要
            if (pWhy) *pWhy = tr("没有「改参数」权限：CPK 统计项与规格只能看");   // 20261109 ZJH 说原因
            return false;   // 20261109 ZJH 不放行
        }
        if (cpkOnlyNextStep(m_nUndoDir > 0)) {   // 20261109 ZJH 要撤的那一步只差 CPK
            if (pCpkOnly) *pCpkOnly = true;      // 20261109 ZJH 告诉组合根：产线闸不用核
            return true;                         // 20261109 ZJH 放行
        }
        if (pWhy) *pWhy = tr("生产态只能撤销 / 重做统计页上改的 CPK 统计项与规格；别的改动进调机态再撤");   // 20261109 ZJH 说原因
        return false;   // 20261109 ZJH 不放行
    }
    if (pWhy) *pWhy = tr("撤销 / 重做只在调机态");   // 20261031 ZJH 说明只在调机态（P2b-5：生产态不撤，栈留着）
    return false;   // 20261031 ZJH 不放行
}

// 20261109 ZJH CPK 统计 P3：要撤（真）/ 重做（假）的那一步是不是只差 CPK 两键的快照步（反向命令、编辑器的命令都不是）
bool RunWindow::cpkOnlyNextStep(bool bUndo) const {
    if (!m_pUndoSession) return false;                                     // 20261109 ZJH 没有会话
    const QUndoStack* pStack = m_pUndoSession->stack();                    // 20261109 ZJH 栈
    const int nIdx = bUndo ? pStack->index() - 1 : pStack->index();        // 20261109 ZJH 要撤的是下标前一条、要重做的是下标那一条
    if (nIdx < 0 || nIdx >= pStack->count()) return false;                 // 20261109 ZJH 没有那一步
    const auto* pSnap = dynamic_cast<const SnapshotCommand*>(pStack->command(nIdx));   // 20261109 ZJH 只认快照步（事后登记的那一种）
    return pSnap && vision::cpkOnlyStep(pSnap->before(), pSnap->after());  // 20261109 ZJH 改前改后只差 CPK 两键
}

// 20261031 ZJH 改引擎变量时用来登记撤销的会话，生产态或撤重做途中为空
UndoSession* RunWindow::varsUndoSession() const {
    if (!m_pUndoSession || AppMode::instance().mode() != AppMode::Mode::Setup || m_pUndoSession->stepping()) return nullptr;   // 20261025 ZJH 生产态 / 撤 / 重做途中：不登记
    return m_pUndoSession;   // 20261025 ZJH 调机态
}

// 20261031 ZJH 发标定动作，需要时先取标定前快照并开始轮询等它完成，返回发没发出去
bool RunWindow::watchCalibForUndo(const QString& strStation, const std::function<bool()>& fnFire) {
    // 20261026 ZJH 评审 3a：要不要等这一次——调机态、接了会话、装配上了、这个工位没有在等的（在等的那一份「改前」更早，留着它）
    const bool bWatch = varsUndoSession() && m_asmHooks.fnRuntime && !m_mapCalibUndo.contains(strStation);
    PendingCalibUndo p;   // 20261025 ZJH 这一次
    if (bWatch) {         // 20261031 ZJH 要等：先取发之前的那一份
        p.tok = beginAsmCalibUndo(strStation, m_asmHooks.fnRuntime);   // 20261025 ZJH 发之前的标定文件与引擎变量（读不开 = 取不到）
        p.nLastReq = m_asmHooks.fnStatus ? m_asmHooks.fnStatus(strStation).last.nReqId : 0;   // 20261025 ZJH 发之前最近一次完成
        p.nStartMs = QDateTime::currentMSecsSinceEpoch();   // 20261025 ZJH 开始等
    }
    const bool bFired = fnFire ? fnFire() : false;   // 20261026 ZJH 发
    if (!bFired || !bWatch || !p.tok.bValid) return bFired;   // 20261026 ZJH 没发出去 / 不等：已在等的那一份不动
    m_mapCalibUndo.insert(strStation, p);   // 20261026 ZJH 发出去了：开始等
    if (!m_pCalibUndoTimer) {                   // 20261031 ZJH 第一次：建轮询定时器
        m_pCalibUndoTimer = new QTimer(this);   // 20261025 ZJH 200 ms 看一次
        m_pCalibUndoTimer->setInterval(200);    // 20261026 ZJH 标定几秒到几十秒，200 ms 足够及时
        connect(m_pCalibUndoTimer, &QTimer::timeout, this, &RunWindow::pollCalibUndo);   // 20261026 ZJH 到点看一眼
    }
    m_pCalibUndoTimer->start();   // 20261026 ZJH 开始看
    return bFired;                // 20261026 ZJH 交回发出去了
}

// 20261031 ZJH 标定等待轮询：完成了且标定文件变了就登记一步，离开调机态或超时就放弃并说明
void RunWindow::pollCalibUndo() {
    if (m_mapCalibUndo.isEmpty()) return;   // 20261026 ZJH 没有在等的（撤之前的落盘回调每次都来）
    // 20261026 ZJH 评审 3d：撤 / 重做途中（反向命令开了嵌套事件循环）——这一拍不看，条目留着（原来此刻会话取不到、条目被当成不登记丢掉）
    if (m_pUndoSession && m_pUndoSession->stepping()) return;
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261025 ZJH 此刻
    for (auto it = m_mapCalibUndo.begin(); it != m_mapCalibUndo.end();) {  // 20261031 ZJH 逐个在等的工位
        if (!varsUndoSession()) {   // 20261026 ZJH 评审 3d：离开了调机态 / 摘了会话——这一次不进撤销，说一句（不静默）
            m_pFooter->showHint(tr("「%1」的标定不进撤销：已离开调机态").arg(it.key()), 6000);  // 20261031 ZJH 底栏说明不进撤销
            it = m_mapCalibUndo.erase(it);  // 20261031 ZJH 不再等它
            continue;
        }
        const AsmStatusView v = m_asmHooks.fnStatus ? m_asmHooks.fnStatus(it.key()) : AsmStatusView();   // 20261025 ZJH 这个工位此刻
        // 20261026 ZJH 评审 3b：发之后有一次完成、工位闲了 = 这一次标定做完了（成没成看标定文件变没变）。原来还要求「最近一次是标定」：
        // 200 ms 里别的动作（PLC 计算、点拍目标）接着完成就把它顶掉，永远判不到、十分钟后静默放弃
        const bool bDone = v.last.nReqId != it->nLastReq && !v.bBusy;
        if (bDone) {          // 20261031 ZJH 做完了
            // 20261025 ZJH 标定文件变了才登记；撤销只撤结果，平台不走回去（步名里写明）
            QString strWhy;   // 20261026 ZJH 不登记的原因（换了品种、文件读不开）
            // 20261031 ZJH 标定文件变了才登记，步名写明平台不走回去
            const bool bRecorded = endAsmCalibUndo(varsUndoSession(), it->tok, m_asmHooks.fnRuntime,
                                                   tr("标定「%1」（撤销只撤标定结果，平台不走回去）").arg(it.key()), &strWhy);
            if (bRecorded) hintUndoable(tr("「%1」标定完成").arg(it.key()), 6000, true);   // 20261025 ZJH 底栏带「撤销这一步」
            else if (!strWhy.isEmpty()) m_pFooter->showHint(strWhy, 8000);              // 20261026 ZJH 评审 3d：不进撤销说一句
            it = m_mapCalibUndo.erase(it);              // 20261031 ZJH 这一份处理完
            continue;
        }
        if (nNowMs - it->nStartMs > 10 * 60 * 1000) {   // 20261025 ZJH 等了十分钟还没完成（断线 / 停线）：放弃，这一次不进栈
            m_pFooter->showHint(tr("「%1」的标定十分钟没做完：这一次不进撤销").arg(it.key()), 8000);   // 20261026 ZJH 评审 3d：说一句
            it = m_mapCalibUndo.erase(it);              // 20261031 ZJH 不再等它
            continue;
        }
        ++it;  // 20261031 ZJH 还没完：下一个
    }
    if (m_mapCalibUndo.isEmpty() && m_pCalibUndoTimer) m_pCalibUndoTimer->stop();   // 20261025 ZJH 都等完了：停表
}

// 20261031 ZJH 一次直写方案的操作开始前：核对栈外写入并取改前快照，不登记时返回空
QByteArray RunWindow::undoStepBegin() {
    if (!m_pUndoSession || AppMode::instance().mode() != AppMode::Mode::Setup) return QByteArray();   // 20261025 ZJH 没接会话 / 生产态（P2b-5）：不登记
    // 20261025 ZJH 评审 1：正在撤 / 重做（还原里的重装转了事件循环，一键调优这类异步的回来了）——不登记：会在撤销途中推命令；那一笔留给下一次核对当栈外写入
    if (m_pUndoSession->stepping()) return QByteArray();
    m_pUndoSession->checkUntouched();         // 20261025 ZJH 之前的栈外写入：清栈（不并进这一步）
    return m_pUndoSession->stepSnapshot();    // 20261025 ZJH 改前（带页签：结构步）
}

// 20261031 ZJH 一次操作做完后：拿改前快照登记成一步撤销，需要时底栏带「撤销这一步」
void RunWindow::undoStepEnd(const QString& strText, const QByteArray& baBefore, bool bHint) {
    if (!m_pUndoSession || baBefore.isEmpty()) return;                      // 20261025 ZJH 不登记
    const bool bRecorded = m_pUndoSession->recordStep(strText, baBefore);   // 20261025 ZJH 方案没变：不压；不认编辑器的工位
    if (bRecorded && bHint) hintUndoable(tr("%1：已生效").arg(strText), 6000, true);  // 20261025 ZJH 底栏带「撤销这一步」
}

// 20261107 ZJH 对位 ⑤「新建 PLC 通道…」：开框核过 → 取改前 → 写 comm 段 → 六步页用上 → 合成一个快照步（见头文件）
bool RunWindow::createPlcChannelThen(const std::function<bool(const QString& strName, QString* pWhy)>& fnUse, QString* pName, QString* pSummary, QString* pWhy) {
    if (pWhy) pWhy->clear();   // 20261107 ZJH 取消时 *pWhy 是空的
    if (!m_pFlowEditor) {      // 20261107 ZJH 框与校验在编辑器里：没接上就做不了
        if (pWhy) *pWhy = tr("没接上：编辑器（「新建 PLC 通道」的框在它里面）");   // 20261107 ZJH 说原因
        return false;          // 20261107 ZJH 不成
    }
    PlcChannelForm form;       // 20261107 ZJH 框里填好、核过的表单
    // 20261107 ZJH 同检测输出页一个框、同一套校验（权限、通信校验、撞名）；取消 / 不过都不写方案（*pWhy 空 = 取消）
    if (!m_pFlowEditor->askPlcChannel(&form, pWhy)) return false;
    const QString strName = form.strName.trimmed();   // 20261107 ZJH 新通道名
    // 20261107 ZJH 改前在框关了之后取（框开着期间别处的改动不并进这一步）；生产态 / 撤销途中为空 = 不登记
    const QByteArray baBefore = undoStepBegin();
    const QJsonObject commBefore = m_solution.comm;   // 20261107 ZJH 加之前的 comm 段（用不上时放回）
    // 20261107 ZJH 通道加进 comm 段（置脏、审计、编辑器候选跟上）；不欠重装：下面六步页整份重装，带上新的 comm 段
    m_pFlowEditor->writeCommSection(commWithChannel(commBefore, plcChannelJson(form)), false);
    QString strWhy;   // 20261107 ZJH 用不上的原因
    // 20261107 ZJH 六步页把点的那个下拉切到 PLC、通道选新的、写进方案（它不登记撤销：这里合成一步）
    if (!fnUse || !fnUse(strName, &strWhy)) {
        if (m_pFlowEditor) m_pFlowEditor->writeCommSection(commBefore, false);   // 20261107 ZJH 用不上：comm 段放回（通道不留）
        if (pWhy) *pWhy = tr("没有新建通道：%1").arg(strWhy.isEmpty() ? tr("切不过去") : strWhy);   // 20261107 ZJH 说原因
        return false;  // 20261107 ZJH 不成、不登记
    }
    // 20261107 ZJH 一个快照步：comm 段 + 工位定义一起（撤销 = 两件一起换回去、重装；重做 = 一起回来）。底栏不挂提示：六步页自己说
    undoStepEnd(tr("新建 PLC 通道「%1」").arg(strName), baBefore, false);
    if (pName) *pName = strName;                           // 20261107 ZJH 交回新通道名
    if (pSummary) *pSummary = plcChannelSummary(form);     // 20261107 ZJH 一句话说这条通道
    return true;   // 20261107 ZJH 建成并用上了
}

// 20261031 ZJH 撤销或重做一步：模板页图上编辑先归页面，其余走撤销栈，返回给人看的结果
QString RunWindow::undoRedo(bool bUndo, bool* pOk) {
    if (pOk) *pOk = false;                   // 20261031 ZJH 先按没做成
    if (!m_pUndoSession) return QString();   // 20261025 ZJH 没有会话（按钮本不露面）
    if (m_bSettingsOpen) {                   // 20261031 ZJH 系统设置页盖着：不撤
        // 20261027 ZJH P2-h2 评审 4：系统设置页盖着——撤的是页后面看不见的方案 / 配方改动，不撤（快捷键已停，这里挡顶栏 ↶ ↷ 与别的路）
        const QString strWhy = tr("系统设置页开着：先「返回」再撤销 / 重做");   // 20261028 ZJH P3-b：返回按钮已不带 ‹ 字，说法跟着改
        m_pFooter->showHint(strWhy, 4000);                    // 20261031 ZJH 底栏说明
        return strWhy;  // 20261031 ZJH 交回原因
    }
    QString strMsg;   // 20261025 ZJH 给人看的结果
    bool bOk = false;   // 20261031 ZJH 做没做成
    // 20261025 ZJH P2-b4b2：模板页上进行中的编辑先归页面——掩模 / 负区域会话里画过笔：Ctrl+Z 撤会话里的一笔（会话自己的撤销），
    // 不动撤销栈，重做说先收掉会话；会话开着但一笔没画：收掉会话、照常撤 / 重做栈（撤完按工具重开会话，载入撤之后的掩模）；
    // 点了「重新框」还没拖出来：撤销只退出画框态（什么都没改，不顺手撤掉上一步）
    bool bReopenTool = false;   // 20261025 ZJH 撤完要让模板页按工具重进图上编辑
    if (m_pTemplatePage && m_pTemplatePage->isVisible()) {  // 20261031 ZJH 模板制作页上屏着
        bool bPage = false;   // 20261025 ZJH 这一下归页面了
        if (m_pTemplatePage->regionSessionEmpty()) {   // 20261025 ZJH 评审 2：一笔没画——放行到栈
            m_pTemplatePage->closeRegionSessionForUndo();   // 20261031 ZJH 收掉空会话，照常撤栈
            bReopenTool = true;                        // 20261031 ZJH 撤完要按工具重开会话
        } else if (m_pTemplatePage->regionSessionActive()) {  // 20261031 ZJH 会话里画过笔：撤会话里的一笔
            bPage = true;  // 20261031 ZJH 这一下归页面
            bOk = bUndo && m_pTemplatePage->undoStroke();   // 20261025 ZJH 重做不撤笔
            // 20261031 ZJH 撤成撤不成各说一句，重做时说先收掉会话
            // 20261104 ZJH P5-6 涂掩模：每一笔已进草稿、在撤销栈里；归页面的只有逐点画了一半的多边形与等落点的粘贴
            strMsg = bUndo ? (bOk ? tr("撤掉了多边形的上一个顶点 / 退出了粘贴（涂好的每一笔照常 Ctrl+Z 撤）") : tr("没有可撤的顶点"))
                           : tr("掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再重做");   // 20261025 ZJH 结果说给人听
        } else if (bUndo && m_pTemplatePage->cancelRoiDrawForUndo()) {  // 20261031 ZJH 点了重新框还没拖出来：只退出画框态
            bPage = true;   // 20261025 ZJH 只退出了画框态
            bOk = true;     // 20261025 ZJH 退出画框态算做成
            strMsg = tr("退出了重新框（没有改动；再按一次撤销上一步）");            // 20261031 ZJH 说明只是退出了画框
        }
        if (bPage) {        // 20261031 ZJH 归页面处理了：栈不动
            if (pOk) *pOk = bOk;                              // 20261025 ZJH 交回做没做成
            m_pFooter->showHint(strMsg, bOk ? 3000 : 6000);   // 20261025 ZJH 底栏说
            return strMsg;                                    // 20261025 ZJH 栈没动
        }
    }
    // 20261025 ZJH 收过一笔没画的掩模会话：撤 / 重做（成没成）之后模板页按工具重开会话、重画叠加
    // 20261031 ZJH 作用域结束时按工具重开模板页的图上编辑
    const auto reopen = qScopeGuard([this, bReopenTool] {
        if (bReopenTool && m_pTemplatePage) m_pTemplatePage->reapplyToolAfterUndo();  // 20261031 ZJH 收过空会话才重开
    });
    // 20261109 ZJH CPK 统计 P3：撤销闸要知道这一下是撤还是重做（生产态统计页开着时只放行只差 CPK 的那一步）；出了这一段清掉
    m_nUndoDir = bUndo ? 1 : -1;                                       // 20261109 ZJH 撤 = +1、重做 = −1
    const auto resetDir = qScopeGuard([this] { m_nUndoDir = 0; });    // 20261109 ZJH 无论成没成都清
    if (m_pFlowEditor && m_pFlowEditor->undoSession() == m_pUndoSession) {            // 20261031 ZJH 编辑区与本窗口共用一个撤销会话
        bOk = m_pFlowEditor->undoRedoStep(bUndo, &strMsg);   // 20261025 ZJH 有编辑区：经它（作废「仍然写入」那一条）
    } else {  // 20261031 ZJH 没有编辑区：直接用撤销会话
        QString strWhy;  // 20261031 ZJH 做不成的原因
        const bool bDone = bUndo ? m_pUndoSession->undo(&strWhy) : m_pUndoSession->redo(&strWhy);  // 20261031 ZJH 撤或重做一步
        bOk = bDone && strWhy.isEmpty();  // 20261031 ZJH 做了且没有原因才算成
        const QString strText = m_pUndoSession->lastStepText();   // 20261025 ZJH P2-b3 评审 2：真正撤 / 重做的那一步（可能是刚落盘的那笔）
        strMsg = bOk ? (bUndo ? tr("已撤销：%1").arg(strText) : tr("已重做：%1").arg(strText)) : strWhy;   // 20261031 ZJH 成了说撤或重做了哪一步，没成说原因
    }
    if (pOk) *pOk = bOk;  // 20261031 ZJH 交回做没做成
    // 20261025 ZJH P2-b2 评审 1：执行时没做成（反向命令被拒）——它撤不回去，压在下面的也就都撤不了：给一个「放弃撤销记录」的出口
    if (!bOk && m_pUndoSession->lastStepFailed()) {
        m_pFooter->showHintAction(strMsg, 15000, tr("放弃撤销记录"), [this] {  // 20261031 ZJH 底栏带一颗「放弃撤销记录」按钮
            if (m_pUndoSession) m_pUndoSession->clear(tr("已放弃之前的撤销记录"));  // 20261031 ZJH 会话还在就清栈并说一句
        });
        return strMsg;  // 20261031 ZJH 交回结果
    }
    if (!strMsg.isEmpty()) m_pFooter->showHint(strMsg, bOk ? 3000 : 8000);   // 20261025 ZJH 底栏说（顶栏哪个子页都看得见）
    return strMsg;      // 20261031 ZJH 交回结果
}

// 20261031 ZJH 直接写了方案的改动事后登记成一步撤销，同合并键的连着改合成一步
void RunWindow::recordUndoStep(const QString& strText, const QString& strMergeKey) {
    if (!m_pUndoSession) return;   // 20261025 ZJH 没有会话
    // 20261025 ZJH 评审 6：生产态改的不登记——登记会把生产时 PLC / 远程写进来的一起吞进「改前 → 改后」，还刷新认得的方案，
    // 回调机态那次核对就核不出来了；不登记它就是栈外写入，进调机态时清栈（P2b-4 / P2b-5：生产态不进栈）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return;
    m_pUndoSession->recordApplied(strText, strMergeKey);   // 20261025 ZJH 改前 = 会话上一次认得的方案
}

// 20261031 ZJH 接上流程编辑器：把它的各块部件收为本窗口中央区的孩子统一摆放，并接好各路信号
void RunWindow::setFlowEditor(FlowEditController* pEditor) {
    m_pFlowEditor = pEditor;  // 20261031 ZJH 存下编辑器
    if (!pEditor) return;   // 无头 / 测试宿主：调机态退回没有编辑区的老排法，不是错误
    // 20261111 ZJH S5：原来这里接工作区「更多设置…」（过调机态 + 改参数两道闸，再请组合根开节点设置窗口）。窗口整窗退役，入口与这条连接一并删除
    // 20261102 ZJH P3-3 / P3-4：工作区「设上下限…」直达总表那一项；编辑器试跑完，开着的总表跟着刷新（再接一次不叠：先断开）
    disconnect(pEditor, &FlowEditController::limitSheetRequested, this, nullptr);   // 20261102 ZJH 断开旧的「设上下限…」
    disconnect(pEditor, &FlowEditController::trialFinished, this, nullptr);         // 20261102 ZJH 断开旧的「试跑完」
    connect(pEditor, &FlowEditController::limitSheetRequested, this, &RunWindow::openLimitSheetFor);   // 20261102 ZJH 切页、选中、进下限格
    disconnect(pEditor, &FlowEditController::cpkAddRequested, this, nullptr);   // 20261110 ZJH P3：断开旧的「加入 CPK 统计」
    connect(pEditor, &FlowEditController::cpkAddRequested, this, &RunWindow::addCpkToolField);   // 20261110 ZJH P3：一步写统计项
    // 20261102 ZJH 试跑的是左栏这个工位：排一次刷新（总表没开着就什么都不做）
    connect(pEditor, &FlowEditController::trialFinished, this, [this](const QString& strStation) {
        if (strStation == currentStation()) scheduleLimitSheetRefresh();   // 20261102 ZJH 1 秒节流
    });
    // 20261104 ZJH P5-4：对位工位名下的位置工位换了调机图（六步页「拍」、模板页从文件打开、撤销 / 重做）——
    // 就地模板开着的正是它：按「当前帧」重取一次（模板在新图上做）；六步页三排卡换图、步骤条跟上
    disconnect(pEditor, &FlowEditController::setupImageChangedFor, this, nullptr);   // 20261104 ZJH 再接一次不叠：先断开
    connect(pEditor, &FlowEditController::setupImageChangedFor, this, [this](const QString& strStation) {
        if (!m_strAlignTplOwner.isEmpty() && m_strAlignTplStation == strStation && m_pTemplatePage) {   // 20261104 ZJH 就地模板开着这一条
            if (TemplatePageController* pCtl = m_pTemplatePage->controller()) {   // 20261104 ZJH 它的控制器（已被销毁时为空）
                // 20261104 ZJH 正在框选 / 画掩模时不换底图（同编辑器换图的规矩）；本来看的就是调机图才重取（看着训练图 / NG 图时不打断）
                if (!alignTplHasStrokes() && pCtl->imageSource() == TplImageSource::Current) pCtl->setImageSource(TplImageSource::Current);
            }
        }
        if (m_pAsmWizard) m_pAsmWizard->refreshCardImages();   // 20261104 ZJH 三排卡换图
    });
    // 20261111 ZJH 用户 11-11：整页右栏下面的参数面板（逐个检测）、编辑器属性表改了某节点的参数——模板页选中的正是它时跟上
    // （提示行显隐、右栏编辑器刷值；查找个数 / 最低分数 / 角度窗 / 搜索框等查找期键变了还重评，评审 S3）。组合根另接了一条 paramCommitted → refreshParams，所以不能整体 disconnect：只断自己存的这一条
    QObject::disconnect(m_connTplParamSync);   // 20261111 ZJH 再接一次不叠：先断自己上一条（没接过 = 空连接，什么都不做）
    m_connTplParamSync = connect(pEditor, &FlowEditController::paramCommitted, this, [this](const QString& strStation, const QString& strNode, const QString& strKey) {
        if (!m_pTemplatePage) return;   // 20261111 ZJH 还没挂模板页
        if (TemplatePageController* pCtl = m_pTemplatePage->controller()) pCtl->onNodeParamsElsewhere(strStation, strNode, strKey);   // 20261111 ZJH 选中的是它才动
    });
    // 20261109 ZJH 对位 Mark 工具链：名下位置工位的链改了（加 / 删工具、取数、交点，含撤销 / 重做）——模板页重列清单（链上的工具与取数是条目）、
    // 六步页两条链条与卡上的一句话跟上
    disconnect(pEditor, &FlowEditController::markChainChangedFor, this, nullptr);   // 20261109 ZJH 再接一次不叠：先断开
    connect(pEditor, &FlowEditController::markChainChangedFor, this, [this](const QString&) {
        if (m_pTemplatePage) {
            if (TemplatePageController* pCtl = m_pTemplatePage->controller()) pCtl->refresh();   // 20261109 ZJH 重列（选中按键保留）
        }
        if (m_pAsmWizard) m_pAsmWizard->refreshMarkChain();
    });

    m_pFlowToolBox = pEditor->toolBoxWidget();         // 20261031 ZJH 工具目录
    m_pFlowCanvas  = pEditor->canvasWidget();          // 20261031 ZJH 节点画布
    // 20260930 ZJH 流程清单不再单独接管：下面 setPanelsDetached(true) 时编辑器自己把它装进 m_pFlowProps 页签
    // 20261104 ZJH S2：改装进工具流程区（m_pFlowToolFlow）当「列表」那一页，跟着工具流程区摆
    m_pFlowPreview = pEditor->previewWidget();
    m_pFlowBar     = pEditor->toolBarWidget();         // 20261031 ZJH 编辑器顶栏
    wireWizardEntry();      // 20261011 ZJH Q2e-T6：向导页先到的话，这里接上入口
    refreshWizardEntry();   // 20261031 ZJH 按权限与进度刷新建装配工位入口
    wirePrecisionEntry();   // 20261012 ZJH Q6-T7：体检页先到的话，这里接上入口
    refreshPrecisionEntry();  // 20261031 ZJH 按权限刷精度体检入口
    m_pFlowProps   = pEditor->propsWidget();         // 20261031 ZJH 属性页签
    // 20260922 ZJH 先统统认作 m_pPanelHost 的孩子并藏起来，与其余面板同一条纪律
    // （构造函数里对 m_pGrid/m_pRail 那批也是这么做的）。摆放一律交给 applyPanels
    m_pFlowToolFlow  = pEditor->toolFlowWidget();    // 20261011 ZJH Q2b：工具流程
    m_pFlowWorkspace = pEditor->workspaceWidget();   // 20261011 ZJH Q2b：工具工作区
    for (QWidget* w : {m_pFlowToolBox, m_pFlowCanvas, m_pFlowBar, m_pFlowProps, m_pFlowToolFlow, m_pFlowWorkspace}) {  // 20261031 ZJH 逐块部件
        if (!w) continue;  // 20261031 ZJH 没给的跳过
        w->setParent(m_pPanelHost);                  // 20261031 ZJH 认中央区作父
        w->hide();         // 20261031 ZJH 先藏起，由 applyPanels 摆
    }
    // 20261011 ZJH Q2b：预览条（原生 HALCON 窗口）放进工作区的图像位——启动时换父这一次，之后跟着工作区一起摆、一起藏，自己再不换父。
    // 没有工作区（不该发生）时退回老做法：认 m_pPanelHost 作父
    if (ToolWorkspace* pWs = pEditor->toolWorkspace(); pWs && m_pFlowPreview) {
        pWs->setImageWidget(m_pFlowPreview);  // 20261031 ZJH 预览条放进工作区的图像位
    } else if (m_pFlowPreview) {              // 20261031 ZJH 没有工作区：退回老做法
        m_pFlowPreview->setParent(m_pPanelHost);  // 20261031 ZJH 认中央区作父
        m_pFlowPreview->hide();                   // 20261031 ZJH 先藏起
    }
    // 20260922 ZJH 告诉它别再摆自己那个窗口了——部件都已经不在它里面，show() 只会弹出一个空壳
    pEditor->setPanelsDetached(true);
    // 20261021 ZJH Q17-P3（设计 R3）：调机态右栏不上屏了——判定在编辑器顶栏右侧挂一个小块（本窗口判定块的镜像：同源）；
    // 五步里有专属内容的两步挪进工具流程区的页签：②图集并进「图像源 · 图集」，④上下限总表单开「上下限」
    // 20261103 ZJH S1a：②图集不再进页签——选中图像源时摆在中间工作区下方（「图像源 · 图集」页签去掉，相机区进整页右栏）；④照旧
    if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar); pBar && !m_pVerdictChip) {
        m_pVerdictChip = new VerdictBlock(pBar);  // 20261031 ZJH 编辑器顶栏右侧的小判定块
        m_pVerdictChip->setObjectName(QStringLiteral("verdictChip"));  // 20261031 ZJH 对象名，样式表与用例认它
        m_pVerdictChip->setCompact(true);        // 20261031 ZJH 紧凑样式
        pBar->addTrailingWidget(m_pVerdictChip);                       // 20261031 ZJH 挂在顶栏最右
        m_pVerdict->setMirror(m_pVerdictChip);   // 20261021 ZJH 先抄一遍此刻的样子，之后每次跟着变
    }
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §3 第二行、§4 P1「步骤条行」）：编辑器顶栏那一行改成「步骤条 + 右端按钮」——
    // 步骤条挂行首（检测排法露、装配排法藏：那一行照旧）；点一步 = 选中这一类第一个工具 / 展开工具库 / 中间那一格换成步骤页
    if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar); pBar && !m_pStepBar) {
        m_pStepBar = new StepBar(pBar);          // 20261103 ZJH 认顶栏作父
        m_pStepBar->hide();                      // 20261103 ZJH 先藏起（placeSetupLayout 按排法露）
        pBar->addLeadingWidget(m_pStepBar);      // 20261103 ZJH 挂行首
        connect(m_pStepBar, &StepBar::stepClicked, this, &RunWindow::onStepClicked);   // 20261103 ZJH 点了一步
    }
    wireAsmStripIntoBar();   // 20261104 ZJH P5-3 六步页先到的话：它的步骤条挂进同一行行首（装配排法露、检测排法藏）
    if (ToolFlowView* pFlowView = pEditor->toolFlowView(); pFlowView && !m_bAsmFlowClickWired) {
        m_bAsmFlowClickWired = true;   // 20261104 ZJH 评审：只接一次（setFlowEditor 再来不叠连接）
        // 20261104 ZJH P5-3 对位工位左栏切到「画布」时点了一个节点：中间换成它的工作区（同阶段板点工步卡）；排到下一拍——编辑器先选中它
        connect(pFlowView, &ToolFlowView::nodeClicked, this, [this](const QString& strNode) {
            if (strNode.isEmpty() || !m_bAsmCanvas || m_bInspectionLayout) return;   // 20261104 ZJH 点了空白 / 不在对位画布
            if (m_bAsmNodeView) return;   // 20261104 ZJH 评审 4：已在节点工作区——选中变了它自己换（selectedNodeChanged 刷快速信息），不重摆中间（原生 HALCON 窗口会闪）
            QTimer::singleShot(0, this, [this] {
                if (m_pFlowEditor && m_pFlowWorkspace && AppMode::instance().mode() == AppMode::Mode::Setup && !setupCoverPage() && !m_bInspectionLayout) setAsmNodeView(true);
            });
        });
    }
    if (auto* pView = qobject_cast<ToolFlowView*>(m_pFlowToolFlow); pView && !m_bStepPagesInTabs) {  // 20261031 ZJH 有工具流程区且还没挪过
        if (QLayout* pL = m_pSetupPanels->layout()) {   // 20261021 ZJH 先从步骤面板的竖排里摘下（再挂进页签，不留布局项）
            pL->removeWidget(m_pImageSet);              // 20261031 ZJH 摘下图集面板
            pL->removeWidget(m_pLimitSheet);            // 20261031 ZJH 摘下上下限总表
        }
        // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1）：图集不再并进「图像源」页签——认中央区作父、藏起，
        // 选中图像源时由 placeTemplateCell 摆在中间工作区下方（普通部件，换父这一次）；选目录、模拟运行、对比表照旧在它身上
        m_pImageSet->setParent(m_pPanelHost);   // 20261103 ZJH 认中央区作父（与网格里别的部件同一个父）
        m_pImageSet->hide();                    // 20261103 ZJH 先藏起，选中图像源才摆
        // 20261104 ZJH P3a（设计 §4 P3「图集收成图下一条可展开的带」）：图像源工具页图下一条图集带（张数 · 目录 · 展开钮）交给工作区摆（普通部件）；
        // 收起时工作区占满中间那一格，展开时整块图集面板摆在工作区下面（同 S1a 的分法）。展开 / 收起不进撤销栈、不写注册表
        if (ToolWorkspace* pWs = pEditor->toolWorkspace(); pWs && !m_pImageSetStrip) {
            m_pImageSetStrip = new ImageSetStrip(m_pImageSet);   // 20261104 ZJH 跟着图集面板换字
            pWs->setImageStrip(m_pImageSetStrip);                 // 20261104 ZJH 交给工作区（换父进图位、读数下面；先藏着）
            connect(m_pImageSetStrip, &ImageSetStrip::toggleRequested, this, [this] {
                m_bImageSetOpen = !m_bImageSetOpen;   // 20261104 ZJH 展开 ⇄ 收起（界面状态）
                placeTemplateCell();                  // 20261104 ZJH 那一格按新分法重摆（工作区让 / 不让两行）
            });
        }
        // 20261031 ZJH（原）上下限总表单开一页「上下限」。20261103 ZJH S1b（设计 §4 P1「左栏页签去掉」）：工具流程区剩下两个页签「配方参数和结果」「上下限」撤掉，
        // 内容进步骤页——上下限总表换父进「判定」步骤页、配方参数和结果页换父进「输出」步骤页（都是普通部件，换父这一次）；中间那一格由 placeTemplateCell 摆。
        // 20261021 ZJH Q17 评审 A-2 / A-3 原意不变、搬到步骤页上：露不露全归步骤页（页藏着它就看不见、不在后台跟着重建）；
        // 进「判定」步骤页 = 原先切到「上下限」页 = 原先进第 ④ 步——按当前工位重建，由 showStepPage 在进页那一刻调，不认显示事件（最小化还原、换人登录也发，会冲掉改限后保留的实测快照）
        // 20261104 ZJH P3d（设计 §4 P3「判定」）：判定页换成图在上、表在下的那一种（图是它自己的 HalconView，建在页里、页只在网格里挪）
        m_pJudgePage = new JudgeStepPage(m_pPanelHost);   // 20261103 ZJH 判定步骤页（认中央区作父）
        m_pJudgePage->setObjectName(QStringLiteral("judgeStepPage"));   // 20261103 ZJH 用例按名字找
        m_pJudgePage->hide();                                           // 20261103 ZJH 先藏起，点「判定」才摆
        m_pJudgePage->setBody(m_pLimitSheet);                           // 20261103 ZJH 上下限总表换父进来
        m_pJudgePage->setFootBlock(m_pCpkSettings);                     // 20261109 ZJH CPK 统计 P1：CPK 设置换父进页底（缺省收起，只占一行）
        // 20261104 ZJH P3d：判定页标题条「工具页」（选中判定工具开的才露）——中间那一格换成这个判定工具的工作区（输入、卡片、读数…一个不少；20261111 ZJH S5：原来这里还点了「更多设置」，该入口随节点设置窗口撤了），
        // 左上「‹ 判定」回来（backRequested 那一路）
        connect(m_pJudgePage, &JudgeStepPage::toolPageRequested, this, [this] {
            if (m_strJudgeTool.isEmpty() || !m_pFlowEditor) return;   // 20261104 ZJH 不是按判定工具开的：没有这颗
            const CellBatch batch(this);                              // 20261104 ZJH 选中 + 换回工作区合成一次摆放
            m_bJudgeToolWs = true;                                    // 20261104 ZJH 这个判定工具看工作区
            // 20261104 ZJH 编辑区选中的不是它（换工位后旧状态残留，正常不会）：先选中它
            if (m_pFlowEditor->currentNode() != m_strJudgeTool) m_pFlowEditor->focusNode(m_pFlowEditor->currentStation(), m_strJudgeTool);
            leaveStepPage();                                          // 20261104 ZJH 那一格换回工作区（返回钮由 placeTemplateCellNow 摆）
        });
        m_pOutputPage = new StepPageFrame(QString::fromLatin1(icons::kCatComm), tr("输出 · 配方参数和结果"), m_pPanelHost);   // 20261103 ZJH 输出步骤页
        m_pOutputPage->setObjectName(QStringLiteral("outputStepPage"));   // 20261103 ZJH 用例按名字找
        m_pOutputPage->hide();                                            // 20261103 ZJH 先藏起，点「输出」才摆
        m_pOutputPage->setBody(pEditor->exposePage());                    // 20261103 ZJH 配方参数和结果页换父进来（编辑器接的信号照旧；露出来时它自己按方案重出）
        m_pRunPage = new RunReadyPage(m_pPanelHost);                      // 20261103 ZJH 运行步骤页
        m_pRunPage->hide();                                               // 20261103 ZJH 先藏起，点「运行」才摆
        connect(m_pRunPage, &RunReadyPage::stepRequested, this, &RunWindow::onStepClicked);   // 20261103 ZJH 检查单「去这一步」= 点步骤条那一步
        if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar)) {      // 20261103 ZJH 两颗按钮走原顶栏那两颗的路
            // 20261103 ZJH 「精度体检」= 顶栏那颗的信号（wirePrecisionEntry 接到 onPrecisionRequested：调机态 + 「做标定」两道闸）
            connect(m_pRunPage, &RunReadyPage::precisionRequested, pBar, &EditorToolBar::precisionCheckRequested);
            connect(m_pRunPage, &RunReadyPage::trialRequested, pBar, &EditorToolBar::requestTrialRun);   // 20261103 ZJH 「试跑一帧」= 点顶栏那颗
            connect(pBar, &EditorToolBar::trialStateChanged, m_pRunPage, &RunReadyPage::setTrialState);  // 20261103 ZJH 试跑中灰、真发改字跟着
            m_pRunPage->setTrialState(pBar->trialRunEnabled(), pBar->trialRunText());                    // 20261103 ZJH 先抄一遍此刻的样子
        }
        m_bStepPagesInTabs = true;  // 20261031 ZJH 记下已挪出步骤面板（20261103 ZJH S1b：图集进工作台网格、上下限进判定步骤页）
    }
    // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §3、§4 P1「右栏」）：检测工位调机态的整页右栏（网格右 2 列）。
    // 建在工作区换父之后：同一个父的孩子按先后销毁（先建先死），工作区先没、右栏后没——说明栏交到右栏时，工作区析构不碰它
    if (ToolWorkspace* pWs = pEditor->toolWorkspace(); pWs && !m_pSideColumn) {
        m_pSideColumn = new SetupSideColumn(m_pPanelHost);   // 20261103 ZJH 认中央区作父
        m_pSideColumn->hide();                               // 20261103 ZJH 先藏起，由 placeSetupLayout 摆
        // 20261103 ZJH 图像源页（一行说明 + ⓘ、相机区）进上块（换父这一次）。20261104 ZJH P2a：上块装编辑器的参数面板（工具说明、未标定、
        // 图像源页、判定 / 专家 / 显示三组参数；图像源页已在面板里），一直露、标题跟着面板摆着的工具
        m_pSideColumn->setParamPanel(pEditor->sideParamPanel());
        pWs->insertLeadSidePage(m_pSideColumn->recentList(), tr("最近一次"));   // 20261103 ZJH 「最近一次」挂在说明栏最前
        pWs->setSidePageShown(m_pSideColumn->recentList(), false);          // 20261103 ZJH 说明栏交到右栏时才露（装配排法看上去不变）
        // 20261103 ZJH 点「最近一次」的一行：编辑区选中那个工具（同工位只选中、不重载）
        connect(m_pSideColumn->recentList(), &RecentRunList::nodeActivated, this, [this](const QString& strNode) {
            const CellBatch batch(this);   // 20261104 ZJH P1 评审第 8 条：换回工作区 + 选中那个工具合成一次摆放（原来先按旧选中摆一回、选中变了再摆一回）
            followToolSelection(strNode);  // 20261103 ZJH S1b：点了一个工具——中间那一格换回工作区（选中没变时没有选中信号，这里自己换）（20261104 ZJH P3d：判定类工具开判定页）
            if (m_pFlowEditor) m_pFlowEditor->focusNode(m_pFlowEditor->currentStation(), strNode);   // 20261103 ZJH 选中变了会回来刷右栏
            // 20261104 ZJH P5-3 对位三栏：点了一行 = 看那个主干节点（同画布、阶段板点工步卡）——中间换成它的工作区
            if (!m_bInspectionLayout && m_pAsmWizard && m_pAsmRail && !m_bAsmNodeView && m_pFlowEditor && m_pFlowEditor->currentNode() == strNode
                && AppMode::instance().mode() == AppMode::Mode::Setup && !setupCoverPage()) {
                setAsmNodeView(true);
            }
        });
        // 20261103 ZJH 工具流程的流程 / 上次结果换了：「最近一次」重排，右栏上块标题与图集带跟上（改名、删了选中的）
        if (ToolFlowView* pView = pEditor->toolFlowView()) {
            connect(pView, &ToolFlowView::runStateChanged, this, [this] {
                refreshRecentRuns();    // 20261103 ZJH 行跟着换（同一份流程与简报）（20261104 ZJH P1 评审第 3 条：生产态 / 右栏没露时它自己跳过，露出时补算）
                syncBenchSelection();   // 20261103 ZJH 上块标题、图集带
                refreshStepBar();       // 20261103 ZJH S1b：步骤条六步跟着（加 / 删工具、开放项、上次结果都经这里）
            });
            // 20261103 ZJH S1b：在工具流程上点了一个工具——中间那一格换回工作区（点的就是已选中的那个时没有选中信号，这里自己换）
            connect(pView, &ToolFlowView::nodeClicked, this, [this](const QString& strNode) {
                if (!strNode.isEmpty()) followToolSelection(strNode);   // 20261103 ZJH 点空白不换（20261104 ZJH P3d：判定类工具开判定页，别的换回工作区）
            });
        }
        refreshRecentRuns();   // 20261103 ZJH 先按此刻的流程排一次
    }
    // 20260922 ZJH 顶栏那颗「编辑流程」收掉：编辑区已经常驻调机态，按下「调机」的同一刻
    // 用户就看着它了，再留一颗按钮只会让人问"那这颗是干嘛的"
    if (m_pTopBar) m_pTopBar->setEditFlowEntryVisible(false);
    // 20260923 ZJH 画布选中变了 → 「模板设置」按钮的可用性跟上。
    // 不接这一条的话，用户在画布上点了个节点，按钮还灰着——而提示语让他"去画布上点一个节点"，
    // 他明明点了。按钮与提示互相打脸是最招人烦的一类界面缺陷
    // 20261031 ZJH 画布选中节点变了：顶栏按钮、阶段板、检查器、节点工作区跟上
    connect(pEditor, &FlowEditController::selectedNodeChanged, this, [this](const QString& strNode) {
        if (m_pTopBar) m_pTopBar->setNodeSetupEnabled(!strNode.isEmpty());  // 20261031 ZJH 有选中节点才可点「模板设置」
        if (m_pAsmBoard) m_pAsmBoard->setSelectedNode(strNode);   // 20261010 ZJH Q1-13：流程清单里选了节点，阶段板的卡片高亮跟上
        if (m_pAsmInspector) m_pAsmInspector->setNode(strNode);   // 20261011 ZJH Q2a-T8：检查器跟上（卡片点击也走这条：编辑器选中后发这个信号）
        if (m_bAsmNodeView) refreshAsmNodeExtras();               // 20261021 ZJH Q17-P4：节点工作区的图位与摘要跟上
        const CellBatch batch(this);                              // 20261104 ZJH P1 评审第 8 条：下面换回工作区、模板就地、图集带几样跟随合成一次摆放（一次选中只动一回那一格）
        // 20261103 ZJH S1b：选中了一个工具（点画布、插工具、程序化选中）——中间那一格换回工作区
        // 20261104 ZJH P3d：判定类工具开判定页；选中清空时判定页若按某个判定工具开着，改成步骤条进的样子
        followToolSelection(strNode);
        syncTemplateEmbed();                                      // 20261103 ZJH U4：选中的有模板 → 工作区那一格换成模板页（就地做）
        syncBenchSelection();                                     // 20261103 ZJH S1a：右栏上块（图像源才露）、「最近一次」选中行、图集带
        syncStepBarCurrent();                                     // 20261103 ZJH S1b：步骤条亮选中工具所属的那一步
    });
    // 20261021 ZJH Q17-P4：节点工作区的「‹ 阶段板」与图位选择
    if (ToolWorkspace* pWs = pEditor->toolWorkspace()) {
        connect(pWs, &ToolWorkspace::backRequested, this, [this] {
            if (m_bTplEmbedded && m_bTplShowWorkspace) {   // 20261103 ZJH U4：「‹ 模板」——那一格换回模板页
                m_bTplShowWorkspace = false;   // 20261103 ZJH 看模板
                placeTemplateCell();           // 20261103 ZJH 当场摆
                return;                        // 20261103 ZJH 不是装配的返回
            }
            // 20261104 ZJH P3d：「‹ 判定」——判定工具的工作区回判定页（还是按这个判定工具开）
            if (m_bJudgeToolWs && !m_strJudgeTool.isEmpty() && m_pFlowEditor && m_pFlowEditor->currentNode() == m_strJudgeTool) {
                m_bJudgeToolWs = false;          // 20261104 ZJH 不再看工作区
                showJudgePage(m_strJudgeTool);   // 20261104 ZJH 那一格换回判定页
                return;                          // 20261104 ZJH 不是装配的返回
            }
            setAsmNodeView(false);   // 20261031 ZJH 返回阶段板
        });
        // 20261031 ZJH 选了另一个拍照位置：记下并钉上那个位置的图
        connect(pWs, &ToolWorkspace::imageChoiceChosen, this, [this](int nIndex) {
            m_nAsmShotChoice = nIndex;   // 20261021 ZJH 记下选的位置
            refreshAsmNodeExtras();      // 20261021 ZJH 钉上那个位置的图
        });
    }
    // 20260930 ZJH P1b：编辑区顶栏换了工位 → 左栏（判定块 / 五步 / 步骤面板认的那个工位）跟过来，见头文件
    connect(pEditor, &FlowEditController::stationSwitched, this, &RunWindow::onEditorStationSwitched);
    wireTemplateRouting();   // 20261011 ZJH Q2c-T10：模板制作页先到的话，这里接上训练统一入口
    refreshPrecisionEntry();   // 20261103 ZJH S1b：「运行」步骤页上面才建好——它的「精度体检」按同一规则露 / 藏
    refreshStepBar();          // 20261103 ZJH S1b：步骤条先按此刻的流程算一遍
}

// 20261011 ZJH Q2c-T9：模板制作页。与编辑器部件同一条纪律——启动时认 m_pPanelHost 作父、藏起来，只换这一次父
// （页里的预览条嵌着原生 HALCON 窗口），之后切页只做 removeWidget + hide / addWidget + show
// 20261031 ZJH 接上模板制作页：认中央区作父藏起，顶栏露子页入口，模板改动后刷新两块面板
void RunWindow::setTemplatePage(TemplatePage* pPage) {
    m_pTemplatePage = pPage;  // 20261031 ZJH 存下页面
    if (!pPage) return;       // 20261031 ZJH 没给就到此为止
    pPage->setParent(m_pPanelHost);  // 20261031 ZJH 认中央区作父，只换这一次
    pPage->hide();                   // 20261031 ZJH 先藏起
    if (m_pTopBar) {                 // 20261031 ZJH 有顶栏才接子页入口
        m_pTopBar->setSetupPagesAvailable(true);  // 20261031 ZJH 顶栏露出子页按钮
        m_pTopBar->setSetupPage(m_nSetupPage);    // 20261031 ZJH 按此刻的子页选中
        connect(m_pTopBar, &TopBar::setupPageSelected, this, &RunWindow::setSetupPage, Qt::UniqueConnection);   // 20261011 ZJH Q2e-T6：向导页也接它，只接一次
    }
    // 20261011 ZJH Q2c 评审 F18：页面的提示也进底栏——页面藏着时（回测在后台跑完）人也看得见「已生效 / 没生效」
    connect(pPage, &TemplatePage::pageMessage, this, [this](const QString& strText, int) { m_pFooter->showHint(strText, 6000); });
    connect(pPage, &TemplatePage::collapseRequested, this, &RunWindow::closeInPlaceTemplate);   // 20261011 ZJH Q3-T6 精简态「收起」
    // 20261106 ZJH 现场简化 P3：位置条点了别的位置 / 训好了跳下一个——现场改模板（生产态）在页内换；调机态走打开模板页那条路（就地做时编辑区跟着换）
    connect(pPage, &TemplatePage::positionPicked, this, [this](const QString& strStation, const QString& strNode) {
        if (!m_pTemplatePage) return;
        if (!m_strTplInPlace.isEmpty()) {   // 20261106 ZJH 生产态现场改模板：清单已按装配工位列全，页内选中
            m_pTemplatePage->focusEntry(strStation, strNode, TplTool::Box);
            return;
        }
        showTemplatePage(strStation, strNode, static_cast<int>(TplTool::Box));
    });
    // 20261106 ZJH 现场简化 P1a：就地做时「训练」前问一句工作台上此刻选的是哪个工位（编辑区自己的），对不上就拒训；不就地 = 不限
    // 20261111 ZJH S3c（评审建议 6）：这个回调存在模板页控制器里，控制器的寿命可能比 RunWindow 长——捕获 QPointer，窗口先没了就当「不限」
    const QPointer<RunWindow> pSelfWin(this);
    pPage->setContextStationFn([pSelfWin] { return (pSelfWin && pSelfWin->m_bTplEmbedded && pSelfWin->m_pFlowEditor) ? pSelfWin->m_pFlowEditor->currentStation() : QString(); });
    // 20261103 ZJH U4：就地做时点「工具面板」——那一格换回这个工具的工作区（输入图、连线、结果），左上「‹ 模板」回来
    connect(pPage, &TemplatePage::workspaceRequested, this, [this] {
        if (!m_bTplEmbedded) return;   // 20261103 ZJH 不在就地做：不理
        m_bTplShowWorkspace = true;    // 20261103 ZJH 那一格换成工具面板
        placeTemplateCell();           // 20261103 ZJH 当场摆
    });
    // 20261104 ZJH P3b：模板页右栏重建过（换了条目 / 结构变了）——交在整页右栏时，参数面板跳过的键跟着换（换个工具，模板区列的键不一样）
    connect(pPage, &TemplatePage::sideRebuilt, this, [this] {
        if (!m_pTemplatePage || !m_pTemplatePage->sideHandedOut() || !m_pSideColumn || !m_pSideColumn->paramPanel()) return;   // 20261104 ZJH 没交出去：参数面板列全，不管
        m_pSideColumn->paramPanel()->setSkipKeys(m_pTemplatePage->sideKeys());   // 20261104 ZJH 键集没变时它自己不动
    });
    // 20261103 ZJH 整页做（向导 / 位置工位 Mark）时的返回：回到来的那一页
    connect(pPage, &TemplatePage::backRequested, this, [this] {
        if (m_pTemplatePage) m_pTemplatePage->setBackButton(QString());   // 20261103 ZJH 返回按钮收起
        setSetupPage(m_nTplReturnPage);   // 20261103 ZJH 回到来的那一页（向导 / 工作台）
    });
    refreshTemplateButtons();   // 20261011 ZJH Q3-T6：有了模板制作页，有模板条目的格子才露「改模板」
    wireTemplateRouting();   // 20261011 ZJH Q2c-T10：编辑器先到的话，这里接上训练统一入口
    if (TemplatePageController* pCtl = pPage->controller()) {   // 20261011 ZJH Q3-T5：模板改了（训练 / 撤回结束、参数写了）→ 两块面板重算
        connect(pCtl, &TemplatePageController::trainFinished, this, [this] { notifyTemplatesChanged(); });    // 20261031 ZJH 训练结束
        connect(pCtl, &TemplatePageController::revertFinished, this, [this] { notifyTemplatesChanged(); });   // 20261031 ZJH 撤回结束
        connect(pCtl, &TemplatePageController::paramsWritten, this, [this] { notifyTemplatesChanged(); });    // 20261031 ZJH 模板参数写了
        connect(pCtl, &TemplatePageController::restoredByUndo, this, [this] { notifyTemplatesChanged(); });   // 20261025 ZJH P2-b4b 评审 1：撤 / 重做换回了模板
    }
}

// 20261011 ZJH Q2e-T6：调机态第三页「新建装配工位」。同模板制作页：启动时认 m_pPanelHost 作父、藏起来，之后切页只做 removeWidget + hide / addWidget + show
// 20261103 ZJH P5：改成对位工位的六步页——不盖满整页，调机态选中对位工位时摆在三栏中间（placeSetupCenter）；
// 左栏的对位主干由本窗口建、交给六步页驱动（点卡片去那一步）
void RunWindow::setAsmWizardPage(AsmWizardPage* pPage) {
    m_pAsmWizard = pPage;  // 20261031 ZJH 存下页面
    if (!pPage) return;    // 20261031 ZJH 没给就到此为止
    // 20261025 ZJH P2-b5a：改设置一步（同装配钩子那一套）
    // 20261025 ZJH 评审：向导自己的提示会盖掉底栏「撤销这一步」——这一路不挂（顶栏撤销照样能用）
    pPage->setUndoStepFns([this] { return undoStepBegin(); }, [this](const QString& strText, const QByteArray& baBefore) { undoStepEnd(strText, baBefore, false); });
    pPage->setParent(m_pPanelHost);  // 20261031 ZJH 认中央区作父
    pPage->hide();                   // 20261031 ZJH 先藏起
    // 20261107 ZJH P1 子代理报：编辑器写了 comm 段（检测工位 PLC 工具新建通道、撤销 / 重做）——六步页的通道候选与 ⑤ 说明行当场跟上
    //（原来要等方案变了 / 重开工位）。编辑器先挂（组合根与用例夹具都是 setFlowEditor 在前）
    if (m_pFlowEditor) connect(m_pFlowEditor, &FlowEditController::commChanged, pPage, &AsmWizardPage::contextChanged, Qt::UniqueConnection);
    // 20261104 ZJH P5-4 评审 M4：就地模板正画着掩模 / 负区域的那一条不拍（拍了配方里的调机图换了、模板还停在旧图上，Mark 会在旧图上训）
    pPage->setGrabGate([this](const QString& strSt) {
        if (!alignTplHasStrokes() || m_strAlignTplStation != strSt) return QString();   // 20261104 ZJH 不是它：放行
        return tr("「%1」的模板上掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再拍").arg(strSt);   // 20261104 ZJH 说原因（20261104 ZJH P5-6：涂好的每一笔已进草稿，手上只剩半截多边形 / 粘贴落点）
    });
    if (!m_pAsmRail) {               // 20261103 ZJH P5 左栏对位主干（只建一次）
        m_pAsmRail = new AsmTrunkRail(m_pPanelHost);   // 20261103 ZJH 认中央区作父
        m_pAsmRail->hide();                            // 20261103 ZJH 先藏起（调机态装配排法才摆）
    }
    pPage->setTrunkRail(m_pAsmRail);   // 20261103 ZJH 交给六步页驱动
    // 20261109 ZJH CPK 统计 P2：对位工位的 CPK 设置换父进「④ 闭环试对」页底（缺省收起，只占一行；同检测工位挂在「判定」页底）
    if (m_pCpkSettingsAsm) pPage->setLoopFootBlock(m_pCpkSettingsAsm);
    connect(m_pAsmRail, &AsmTrunkRail::viewModeRequested, this, &RunWindow::setAsmCanvas, Qt::UniqueConnection);   // 20261104 ZJH P5-3「主干 | 画布」
    // 20261104 ZJH P5-3 点了主干卡：正看着某个节点的工作区就退回来——同一步时六步页不发「换了一步」（从 ④ 关键参数卡 / 画布进的节点，点 ④ 的卡要能回来）。
    // 排队：六步页先按卡去那一步（换了步时它那一声先到、已退回来，这里就不再动）
    connect(m_pAsmRail, &AsmTrunkRail::cardClicked, this, [this] {
        if (m_bAsmNodeView) setAsmNodeView(false);   // 20261104 ZJH 退回六步页
    }, Qt::QueuedConnection);
    // 20261104 ZJH P5-3 ④ 关键参数卡「打开」：同阶段板点工步卡——编辑器选中这个节点、中间换成它的工作区（「返回对位」回来）
    connect(pPage, &AsmWizardPage::nodeRequested, this, [this](const QString& strNodeIn) {
        const QString strNode = strNodeIn;                                         // 20261104 ZJH 拷一份（下面会重摆）
        const QString strSt = m_pAsmWizard ? m_pAsmWizard->station() : QString();   // 20261104 ZJH 此刻的对位工位
        if (strSt.isEmpty() || !m_pFlowEditor) return;                             // 20261104 ZJH 没对着工位 / 没接编辑器
        m_pFlowEditor->focusNode(strSt, strNode);                                  // 20261104 ZJH 编辑器选中这个节点
        if (m_pFlowEditor->currentNode() != strNode) {                             // 20261104 ZJH 评审 5：没选中（找不到 / 选中被锁）——不开错节点，说一句
            m_pFooter->showHint(tr("选不中「%1」：流程里没有它，或编辑区此刻不让换选中").arg(strNode), 4000);
            return;
        }
        if (m_pFlowWorkspace && AppMode::instance().mode() == AppMode::Mode::Setup && !setupCoverPage()) setAsmNodeView(true);   // 20261104 ZJH 中间换成它的工作区
    });
    // 20261103 ZJH P5 换了一步：中间按这一步重摆（⑥ 运行要摆阶段板与追踪）。排到下一拍——此刻可能正在 placeSetupCenter 里（openStation 发的）
    connect(pPage, &AsmWizardPage::stepChanged, this, [this](AsmStep eStep) {
        // 20261104 ZJH P5-2 评审 5：模板上正在画掩模 / 负区域——不换步（笔画会丢）：下一拍退回开模板时那一步，底栏说一句
        if (alignTplHasStrokes()) {
            if (static_cast<int>(eStep) != m_nAlignTplStep) {   // 20261104 ZJH 真换了（退回来那一声不再管）
                const AsmStep eBack = static_cast<AsmStep>(m_nAlignTplStep);   // 20261104 ZJH 退回这一步
                QTimer::singleShot(0, this, [this, eBack] { if (m_pAsmWizard) m_pAsmWizard->goToStep(eBack); });
                m_pFooter->showHint(tr("模板上掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再换一步"), 4000);   // 20261104 ZJH P5-6 说法跟着改
            }
            return;
        }
        closeAlignTemplate();                        // 20261104 ZJH P5-2 就地的模板属于上一步的那排卡：收起
        if (m_bAsmNodeView) setAsmNodeView(false);   // 20261103 ZJH 正看着某个工步的工作区：退回来（里面会重摆中间）
        else placeSetupCenter(false);                // 20261103 ZJH 否则按新的一步重摆中间
    }, Qt::QueuedConnection);
    // 20261103 ZJH P5 ⑥ 点了「精度体检」：同顶栏那一颗（对准此刻的对位工位）
    connect(pPage, &AsmWizardPage::precisionRequested, this, [this] {
        if (m_pAsmWizard) openPrecisionPage(m_pAsmWizard->station());
    });
    // 20261011 ZJH 去训练 Mark：模板页对准这个位置工位的这个节点（20261104 ZJH P5-2：就地，摆在六步页下面）
    connect(pPage, &AsmWizardPage::templateRequested, this, &RunWindow::openAlignTemplate);
    connect(pPage, &AsmWizardPage::templateClosed, this, [this] {   // 20261104 ZJH P5-2 卡片点了「收起」
        if (alignTplHasStrokes()) {   // 20261104 ZJH 评审 5：画着笔不收（笔画会丢）
            m_pFooter->showHint(tr("模板上掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再收起"), 4000);   // 20261104 ZJH P5-6 说法跟着改
            if (m_pAsmWizard) m_pAsmWizard->setTemplateOpen(m_strAlignTplStation, m_strAlignTplNode);   // 20261104 ZJH 卡还框着它
            return;
        }
        closeAlignTemplate();     // 20261104 ZJH 清状态
        placeSetupCenter(false);  // 20261104 ZJH 六步页回占满中间
    });
    connect(pPage, &AsmWizardPage::pageMessage, this, [this](const QString& strText, int) { m_pFooter->showHint(strText, 6000); });   // 20261011 ZJH 提示也进底栏
    if (m_pTopBar) connect(m_pTopBar, &TopBar::setupPageSelected, this, &RunWindow::setSetupPage, Qt::UniqueConnection);              // 20261031 ZJH 顶栏子页切换接一次
    wireWizardEntry();  // 20261031 ZJH 编辑器先到的话接上入口
    wireAsmStripIntoBar();   // 20261104 ZJH P5-3 编辑器先到的话把六步步骤条挂进顶栏行首
    refreshWizardEntry();  // 20261031 ZJH 刷新入口
}

AsmTrunkRail* RunWindow::asmTrunkRail() const { return m_pAsmRail.data(); }   // 20261103 ZJH P5 左栏对位主干（用例核对）

// 20261103 ZJH P5 六步页点了「训练 Mark」。20261104 ZJH P5-2（用户 11-02 / 11-03：模板就地做、不跳页）：在工作台三栏里就地做——
// 六步页缩到上三行（步骤条 + 那排卡），模板页摆在下面四行（参数在模板图右边，改了就生效）；
// 不在那种排法里（无头宿主、没接主干栏、不在调机态工作台）照旧整页做、页顶「返回对位」
void RunWindow::openAlignTemplate(const QString& strStationIn, const QString& strNodeIn) {
    // 20261104 ZJH 评审 1：入参先拷——下面重摆会让六步页读回方案，发信号的那份定义被换掉，引用会悬空
    const QString strStation = strStationIn;   // 20261104 ZJH 位置工位
    const QString strNode = strNodeIn;         // 20261104 ZJH Mark 节点
    const QString strOwner = m_pRail ? m_pRail->currentStation() : QString();   // 20261104 ZJH 此刻选中的对位工位
    const bool bInPlace = AppMode::instance().mode() == AppMode::Mode::Setup && m_nSetupPage == 0 && !setupCoverPage() && !m_bInspectionLayout
                          && m_pTemplatePage && m_pAsmWizard && m_pAsmRail && !strOwner.isEmpty() && m_pAsmWizard->station() == strOwner;
    // 20261106 ZJH 现场简化 P3：六步页从卡片打开——卡片就是位置导航，模板页不另摆位置条、训好也不自己跳（跳了卡还框着原来那张）
    if (m_pTemplatePage) m_pTemplatePage->setPositionNavEnabled(false);
    if (!bInPlace) {                            // 20261104 ZJH 整页做（原来那一路）
        m_bTplOpenFromAlign = true;             // 20261103 ZJH 这一次是六步页叫的
        showTemplatePage(strStation, strNode, 0);   // 20261103 ZJH 模型框工具
        m_bTplOpenFromAlign = false;            // 20261103 ZJH 只管这一次
        return;
    }
    // 20261104 ZJH 评审 5：已经开着另一条、上面正在画掩模 / 负区域——不换（focusEntry 会不提交就结束画笔）：卡还框着原来那张，底栏说一句
    if (alignTplHasStrokes() && (strStation != m_strAlignTplStation || strNode != m_strAlignTplNode)) {
        m_pAsmWizard->setTemplateOpen(m_strAlignTplStation, m_strAlignTplNode);
        m_pFooter->showHint(tr("模板上掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再换"), 4000);   // 20261104 ZJH P5-6 说法跟着改
        return;
    }
    m_pTemplatePage->setBackButton(QString());  // 20261104 ZJH 就地做不要返回
    m_pTemplatePage->setEmbedded(true);         // 20261104 ZJH 就地的样子（藏左栏清单；先看调机图）
    if (QPushButton* pWsBtn = m_pTemplatePage->workspaceButton()) pWsBtn->hide();   // 20261104 ZJH 对位就地没有「工具面板」（位置工位的流程在画布里看）
    if (!m_pTemplatePage->focusEntry(strStation, strNode, TplTool::Box)) {   // 20261104 ZJH 接不住：说一句，不开
        if (m_strAlignTplOwner.isEmpty()) m_pTemplatePage->setEmbedded(false);   // 20261104 ZJH 本来没开着：模板页回整页的样子
        if (m_pAsmWizard) m_pAsmWizard->setTemplateOpen(QString(), QString());  // 20261104 ZJH 卡片不框
        closeAlignTemplate();                   // 20261104 ZJH 原来开着别的一条也收（选中已经对不上了）
        placeSetupCenter(false);                // 20261104 ZJH 中间按此刻摆
        m_pFooter->showHint(tr("模板页接不住「%1」的「%2」：位置工位里没有这个 Mark 节点").arg(strStation, strNode), 6000);
        return;
    }
    m_strAlignTplOwner = strOwner;              // 20261104 ZJH 开着（换了工位 / 换了一步就收）
    m_strAlignTplStation = strStation;          // 20261104 ZJH 开着的是哪一条
    m_strAlignTplNode = strNode;
    m_nAlignTplStep = static_cast<int>(m_pAsmWizard->currentStep());   // 20261104 ZJH 开它时在哪一步
    m_pAsmWizard->setTemplateOpen(strStation, strNode);   // 20261104 ZJH 那张卡框出来、按钮写「收起」
    placeSetupCenter(false);                    // 20261104 ZJH 中间重摆：六步页上、模板页下（已经开着另一条时不动部件，只换了选中）
}

// 20261104 ZJH P5-2 评审 5 见头文件
bool RunWindow::alignTplHasStrokes() const {
    return !m_strAlignTplOwner.isEmpty() && m_pTemplatePage && m_pTemplatePage->regionSessionActive() && !m_pTemplatePage->regionSessionEmpty();
}

// 20261104 ZJH P5-2 见头文件
void RunWindow::closeAlignTemplate() {
    if (m_strAlignTplOwner.isEmpty()) return;   // 20261104 ZJH 本来就没开
    m_strAlignTplOwner.clear();                 // 20261104 ZJH 不开了
    m_strAlignTplStation.clear();               // 20261104 ZJH 哪一条也忘掉
    m_strAlignTplNode.clear();
    if (m_pTemplatePage && !m_bTplEmbedded) m_pTemplatePage->setEmbedded(false);   // 20261104 ZJH 模板页回整页的样子（检测工位那一路就地着时不动它）
    if (m_pAsmWizard) m_pAsmWizard->setTemplateOpen(QString(), QString());       // 20261104 ZJH 卡片不框了
    if (m_pTemplatePage) m_pTemplatePage->setPositionNavEnabled(true);            // 20261106 ZJH 现场简化 P3：卡片不管了，按位置切换回来
}

// 20261031 ZJH 把编辑器顶栏的「新建装配工位」接到本窗口
void RunWindow::wireWizardEntry() {
    auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar);   // 20261011 ZJH 编辑器顶栏（没接管编辑器 = 没有）
    if (!pBar) return;  // 20261031 ZJH 没接管编辑器
    connect(pBar, &EditorToolBar::newAssemblyRequested, this, &RunWindow::onNewAssemblyRequested, Qt::UniqueConnection);  // 20261031 ZJH 只接一次
}

// 20261031 ZJH 编辑器顶栏点「新建装配工位」：20261103 ZJH P5 开「加工位」框、类型选好对位（主干、位置工位、标定点一起生成；建好选中它就进六步）
void RunWindow::onNewAssemblyRequested() {
    if (!m_pAsmWizard || AppMode::instance().mode() != AppMode::Mode::Setup) return;   // 20261011 ZJH 只在调机态（入口也只在调机态露）
    if (!PermGuard::instance().can(Capability::EditFlow)) return;                       // 20261011 ZJH 第二道闸（入口按权限藏，这里再核一次）
    openAddStation(true);   // 20261103 ZJH 同左栏「加工位」那一条路
}

// 20261031 ZJH 按权限刷新建装配工位入口（20261103 ZJH P5：没有「装配向导：继续」了——建好的对位工位在左栏选中就进六步）
void RunWindow::refreshWizardEntry() {
    const bool bAvail = m_pAsmWizard && PermGuard::instance().can(Capability::EditFlow);   // 20261011 ZJH 接了六步页且有「编辑流程」能力
    if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar)) pBar->setNewAssemblyEntry(bAvail, QString());   // 20261011 ZJH 编辑器顶栏只在调机态露面
    // 20261103 ZJH S1b：检测工位调机态的入口挪进左栏工位列表「加工位 ▾」菜单（编辑器顶栏那颗在检测模式下藏着，装配排法照旧露）——同一套露 / 藏与字
    // 20261104 ZJH P5 合并：没有「装配向导：继续」了（字恒为「新建装配工位」，点了开「加工位」框、类型选好对位）；向导整页退了，不用回第 0 页
    if (m_pStationList) m_pStationList->setNewAssemblyEntry(bAvail, QString());
}

// 20261031 ZJH 卡槽卡片要的简报：某工位最近一条记录里某节点的那一条，有就写进 pOut
bool RunWindow::asmBriefOf(const QString& strStation, const QString& strNode, quartz::vision::NodeBrief* pOut) const {
    // 20261011 ZJH Q2a-T11 卡槽卡片的结论：挂载处工位（位置工位 / 记录工位）最近一条记录里这个节点的简报。
    // m_mapLatest 对每个工位都留最近一条（不管选没选中），过了拓扑闸才进来，节点名一定是现行流程里的
    const auto it = m_mapLatest.constFind(strStation);   // 20261011 ZJH 这个工位最近一条
    if (it == m_mapLatest.constEnd() || !it->pDisplay) return false;   // 20261011 ZJH 还没有 / 只带计数
    for (const quartz::vision::NodeBrief& b : it->pDisplay->nodes) {   // 20261031 ZJH 逐个节点简报
        if (b.strNode != strNode) continue;              // 20261031 ZJH 不是它就跳过
        if (pOut) *pOut = b;   // 20261011 ZJH 交回
        return true;           // 20261031 ZJH 找到了
    }
    return false;   // 20261011 ZJH 记录里没有它（卡槽刚挂上、还没跑过）
}

// 20261031 ZJH 调机态此刻盖满整块的子页，在工作台时为空
QWidget* RunWindow::setupCoverPage() const {
    if (m_nSetupPage == 1 && m_pTemplatePage) return m_pTemplatePage.data();   // 20261011 ZJH 模板制作
    // 20261103 ZJH P5：第 2 页（新建装配工位向导）退了——六步页摆在工作台的三栏中间，不盖满整块
    if (m_nSetupPage == 3 && m_pPrecisionPage) return m_pPrecisionPage.data();  // 20261012 ZJH Q6-T7：精度体检
    if (m_nSetupPage == 4 && m_pUiDesigner) return m_pUiDesigner.data();        // 20261019 ZJH Q14a：界面设计
    if (m_nSetupPage == 5 && m_pRecipePage) return m_pRecipePage.data();        // 20261027 ZJH P2-h1：配方管理
    if (m_nSetupPage == 6 && m_devicePage.p) return m_devicePage.p.data();      // 20261027 ZJH P2-h3：设备
    return nullptr;                                                            // 20261011 ZJH 工作台
}
UiDesignerPage* RunWindow::uiDesigner() const { return m_pUiDesigner.data(); }   // 20261019 ZJH Q14a：设计页（用例核对）

// 20261019 ZJH 打开调机态第 4 号子页「界面设计」（见头文件）
void RunWindow::openUiDesigner(const UiDesignContext& ctx) {
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return;   // 20261019 ZJH 只在调机态（入口也只在调机态露）
    if (!PermGuard::instance().can(Capability::EditLayout)) return;   // 20261019 ZJH 第二道闸（入口处 require 过，这里再核一次）
    if (!m_pUiDesigner) {   // 20261019 ZJH 第一次：建页、认中央区作父、藏起来（之后切页只做 removeWidget + hide / addWidget + show）
        m_pUiDesigner = new UiDesignerPage(m_pPanelHost);   // 20261019 ZJH 认中央区作父（同别的盖页，之后不换父）
        m_pUiDesigner->hide();   // 20261019 ZJH 先藏起来（切页时由 placeSetupLayout 摆上）
        connect(m_pUiDesigner, &UiDesignerPage::finishRequested, this, [this] { setSetupPage(0); }, Qt::QueuedConnection);   // 20261019 ZJH 「完成」= 回工作台（离开第 4 页时交文档、关会话）；排队：不在按钮自己的信号里重摆它
        connect(m_pUiDesigner, &UiDesignerPage::pageMessage, this, [this](const QString& strText) { m_pFooter->showHint(strText, 6000); });   // 20261019 ZJH 页面提示也进底栏
    }
    if (!m_pUiDesigner->isOpen()) {   // 20261019 ZJH 已开着：只切过去（撤销历史还在）
        // 20261110 ZJH R1（用户 11-10「界面页改了布局，生产画面没照着变」）：带上此刻登录的角色——设计页打开落在它的运行视图
        // （applyPanels 里 runViewFor(PermGuard 角色) 同一个来源），不是它的运行视图时状态行明说
        UiDesignContext ctxRole = ctx;                      // 20261110 ZJH 拷一份再填（形参是只读的）
        ctxRole.bRoleKnown = true;                          // 20261110 ZJH 给了角色
        ctxRole.eRole = PermGuard::instance().role();       // 20261110 ZJH 此刻登录的角色（换人时设计页先关，这一次打开期间不变）
        m_pUiDesigner->open(ctxRole);                       // 20261110 ZJH 开新会话
    }
    setSetupPage(4);   // 20261019 ZJH 切到第 4 页（调机态里 applyPanels 按盖页摆）
}

// 20261019 ZJH 存完关掉设计页（见头文件）
void RunWindow::closeUiDesigner() {
    if (!m_pUiDesigner || !m_pUiDesigner->isOpen()) return;   // 20261019 ZJH 没开着
    // 20261019 ZJH 设计页开着就一定停在第 4 页（离开第 4 页必先交文档、关会话；回生产态也还停在第 4 页），离开它即收尾（交文档、存完、关会话）。
    // 评审 B-12：原来的「不在第 4 页就直接交文档」分支走不到，删
    setSetupPage(0);
}

// 20261019 ZJH 换型时重读画面（见头文件）
void RunWindow::reloadUiDoc(const std::function<UiDoc()>& fnLoad) {
    closeUiDesigner();                       // 20261019 ZJH 先存到打开时的方案旁边再关（R7）
    setUiDoc(fnLoad ? fnLoad() : UiDoc());   // 20261019 ZJH 再读新方案的画面（没给读法：出厂）
}

// 20261019 ZJH 设计页的文档交给运行画面（见头文件）
void RunWindow::applyDesignerDoc(bool bClose) {
    if (!m_pUiDesigner || !m_pUiDesigner->isOpen()) return;   // 20261019 ZJH 没开着：无事可做
    m_pUiDesigner->commitEdits();                  // 20261019 ZJH 打了没交的字、开着的改名框先交（回生产态时页面藏起来编辑器才失焦交值，那时文档已经拷走了）
    m_pUiDesigner->flushSave(bClose);              // 20261019 ZJH 没存的先存（存到打开时的方案旁边）
    const UiDoc doc = m_pUiDesigner->doc();        // 20261019 ZJH 先拷出来再关会话
    if (bClose) m_pUiDesigner->close();   // 20261019 ZJH 顺带关会话（「完成」/ 换型 / 换人）
    // 20261019 ZJH 运行画面换成这份（没被人改过的出厂照旧随方案换）。
    // 20261104 ZJH P4：设计页拿的是适配过的文档，一处没改就交回原来收到的那份（原样不换成适配过的，免得没存过布局的出厂被当成带左栏那一代）
    const UiDoc docHand = (doc == m_uiDoc) ? m_uiDocSource : doc;   // 20261104 ZJH 拷一份再交（setUiDoc 要改 m_uiDocSource，不拿它自己的引用去赋给它）
    setUiDoc(docHand);
}
AsmWizardPage* RunWindow::asmWizardPage() const { return m_pAsmWizard.data(); }   // 20261011 ZJH Q2e-T6：向导页（用例与截图核对）
PrecisionCheckPage* RunWindow::precisionPage() const { return m_pPrecisionPage.data(); }   // 20261012 ZJH Q6-T7：体检页（用例核对）

// 20261012 ZJH Q6-T7：调机态第四页「精度体检」。同模板制作页：启动时认 m_pPanelHost 作父、藏起来，之后切页只做 removeWidget + hide / addWidget + show
// 20261031 ZJH 接上精度体检页：认中央区作父藏起，体检忙闲变化时刷绑定按钮
void RunWindow::setPrecisionPage(PrecisionCheckPage* pPage) {
    m_pPrecisionPage = pPage;  // 20261031 ZJH 存下页面
    if (!pPage) return;        // 20261031 ZJH 没给就到此为止
    pPage->setParent(m_pPanelHost);  // 20261031 ZJH 认中央区作父
    pPage->hide();                   // 20261031 ZJH 先藏起
    connect(pPage, &PrecisionCheckPage::pageMessage, this, [this](const QString& strText, int) { m_pFooter->showHint(strText, 6000); });   // 提示也进底栏
    // 20261019 ZJH Q14b（设计 R6）：体检忙闲变了（巡检开跑 / 跑完）→ 绑定按钮「金标巡检」换字、可点
    if (PrecisionPageController* pCtl = pPage->controller()) connect(pCtl, &PrecisionPageController::busyChanged, this, &RunWindow::refreshLineWidgets, Qt::UniqueConnection);
    m_mapPatrolBlock.clear();   // 20261019 ZJH Q14b 评审 A-S1：换了体检页，巡不巡得了重算
    refreshLineWidgets();       // 20261019 ZJH Q14b 评审 A-M6：接上体检页当场刷（不等下一次刷新才不说「没接上精度体检」）
    if (m_pTopBar) connect(m_pTopBar, &TopBar::setupPageSelected, this, &RunWindow::setSetupPage, Qt::UniqueConnection);  // 20261031 ZJH 顶栏子页切换接一次
    wirePrecisionEntry();       // 20261031 ZJH 编辑器先到的话接上入口
    refreshPrecisionEntry();    // 20261031 ZJH 刷新入口
}

// 20261031 ZJH 把编辑器顶栏的「精度体检」接到本窗口
void RunWindow::wirePrecisionEntry() {
    auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar);   // 编辑器顶栏（没接管编辑器 = 没有）
    if (!pBar) return;  // 20261031 ZJH 没接管编辑器
    connect(pBar, &EditorToolBar::precisionCheckRequested, this, &RunWindow::onPrecisionRequested, Qt::UniqueConnection);  // 20261031 ZJH 只接一次
}

// 20261031 ZJH 编辑器顶栏点「精度体检」：调机态且有标定能力才切到体检页
void RunWindow::onPrecisionRequested() {
    if (!m_pPrecisionPage || AppMode::instance().mode() != AppMode::Mode::Setup) return;   // 只在调机态（入口也只在调机态露）
    if (!PermGuard::instance().can(Capability::Calibrate)) return;                       // 第二道闸（入口按权限藏，这里再核一次）
    setSetupPage(3);  // 20261031 ZJH 切到体检页
}

// 20261031 ZJH 按权限刷新精度体检入口，没权限时离开体检页并停掉页面发起的体检
void RunWindow::refreshPrecisionEntry() {
    const bool bAvail = m_pPrecisionPage && PermGuard::instance().can(Capability::Calibrate);   // 接了体检页且有「做标定」能力（体检会走平台）
    if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar)) pBar->setPrecisionEntry(bAvail);  // 20261031 ZJH 编辑器顶栏的入口可用与否
    if (m_pRunPage) m_pRunPage->setPrecisionAvailable(bAvail);   // 20261103 ZJH S1b：检测工位调机态的入口在「运行」步骤页（同一规则）
    if (!bAvail && m_nSetupPage == 3) setSetupPage(0);   // 换了没有权限的人：别停在体检页
    // 20261012 ZJH 评审 B-I3：没了「做标定」能力：页面发起的体检停下（巡检在生产态本来就合法，不停）
    if (!bAvail) abortPagePrecision(tr("当前身份没有「做标定」权限：精度体检已中止（走位步回起始轴位、还装配工位）"));
}

// 20261031 ZJH 停掉体检页发起的体检（巡检不停），并在底栏说原因
void RunWindow::abortPagePrecision(const QString& strWhy) {
    PrecisionPageController* pCtl = m_pPrecisionPage ? m_pPrecisionPage->controller() : nullptr;  // 20261031 ZJH 体检控制器
    if (!pCtl || !pCtl->runningFromPage()) return;   // 没在跑 / 是 A 面巡检：不动
    pCtl->abortPageRuns(strWhy);         // 20261031 ZJH 中止并带上原因
    m_pFooter->showHint(strWhy, 8000);   // 底栏说一句（生产态看不到体检页）
}

// 20261031 ZJH 从看板跳到精度体检页并对准某工位：生产态先过进调机的几道闸
void RunWindow::openPrecisionPage(QString strStation) {
    if (!m_pPrecisionPage) {   // 20261012 ZJH 评审 B-M10：没接体检页也要说（同巡检的「没接上」），不能点了没反应
        m_pFooter->showHint(tr("没接上精度体检页"), 3000);  // 20261031 ZJH 底栏说明
        return;                // 20261031 ZJH 不跳
    }
    // 20261012 ZJH 同顶栏进调机：要「进入调机」能力（操作员弹登录框提权）与方案口令；体检会走平台，另要「做标定」能力
    bool bInSetup = AppMode::instance().mode() == AppMode::Mode::Setup;
    if (!bInSetup && m_bGateHooks) {   // 20261027 ZJH P2-h5：一个框问完、切态、记「调机态（精度体检）」
        if (!enterSetupFor(tr("做精度体检"), QStringLiteral("调机态（精度体检）"))) return;   // i18n: skip（审计键）
        bInSetup = true;               // 20261031 ZJH 已经切到调机态
    }
    if (!bInSetup && !PermGuard::instance().require(Capability::EnterSetup)) {  // 20261031 ZJH 没走门禁钩子时自己验进入调机能力
        m_pFooter->showHint(tr("精度体检要进调机态：需要工程师或管理员登录"), 3000);                 // 20261031 ZJH 说明要谁登录
        return;  // 20261031 ZJH 不跳
    }
    if (!PermGuard::instance().require(Capability::Calibrate)) {                // 20261031 ZJH 体检会走平台：要做标定能力
        m_pFooter->showHint(tr("精度体检要「做标定」权限"), 3000);  // 20261031 ZJH 说明要什么权限
        return;  // 20261031 ZJH 不跳
    }
    if (!bInSetup && !requireSolutionUnlock(tr("做精度体检"))) return;  // 20261031 ZJH 方案口令没过
    if (!bInSetup && !takeOverLineForSetup(tr("做精度体检"))) return;   // 20261015 ZJH Q13a-T5：受 PLC 控制时先接管
    if (!bInSetup) {  // 20261031 ZJH 原本在生产态：记审计并切态
        // 20261012 ZJH 进出调机态一律留痕（写明从看板跳过来的）
        foundation::Audit::record(QStringLiteral("调机态（精度体检）"), QString::fromLatin1(AppMode::modeName(AppMode::instance().mode())),   // i18n: skip
                                  QString::fromLatin1(AppMode::modeName(AppMode::Mode::Setup)));
        AppMode::instance().setMode(AppMode::Mode::Setup);   // modeChanged → applyAppMode 摆成调机态
    }
    setSetupPage(3);  // 20261031 ZJH 切到体检页
    m_pPrecisionPage->focusStation(strStation);              // 20261031 ZJH 体检页对准这个工位
}

// 20261031 ZJH 看板点「金标巡检」：交给体检控制器跑，结论回看板
void RunWindow::onGoldenPatrolRequested(QString strStation) {
    QPointer<AsmDashboard> pDash = m_pAsmDashboard;  // 20261031 ZJH 弱指针，结论晚到时看板可能已没
    PrecisionPageController* pCtl = m_pPrecisionPage ? m_pPrecisionPage->controller() : nullptr;  // 20261031 ZJH 体检控制器
    if (!pCtl) {  // 20261031 ZJH 没接体检
        if (pDash) pDash->showGoldenResult(strStation, tr("没接上精度体检"), false);                     // 20261031 ZJH 看板显示没接上
        return;   // 20261031 ZJH 不巡
    }
    // 20261019 ZJH Q14b 评审 A-M5：体检在跑别的（画面里的绑定巡检按钮发起的、页面上的单步）——看板不知道，按钮还亮着；
    // 不交给控制器（被拒的那句会按 NG 色记成这个装配工位的上一次结论），底栏说一句就好
    if (pCtl->busy()) {
        if (pDash) pDash->cancelGoldenRequest(strStation);   // 20261019 ZJH 看板撤回「巡检中」、结论回到点之前（它点的时候已经置成巡检中了）
        m_pFooter->showHint(tr("精度体检在跑别的：等它做完再巡检"), 5000);   // 20261019 ZJH 底栏说为什么
        return;   // 20261019 ZJH 不巡、不记结论
    }
    QString strErr;  // 20261031 ZJH 开不了跑的原因
    // 20261012 ZJH 结论回看板（不跳页）、按工位交回（评审 B-M9）；控制器在跑别的体检时直接说
    if (!pCtl->runGoldenPatrol(strStation, [pDash, strStation](const QString& strText, bool bPass) {
            if (pDash) pDash->showGoldenResult(strStation, strText, bPass);  // 20261031 ZJH 看板还在就显示结论
        }, &strErr)) {  // 20261031 ZJH 开不了跑
        if (pDash) pDash->showGoldenResult(strStation, strErr, false);       // 20261031 ZJH 看板按不通过显示原因
    }
}

// 20261031 ZJH 看板点「中止巡检」：让体检控制器中止巡检
void RunWindow::onGoldenPatrolAbortRequested(QString strStation) {
    Q_UNUSED(strStation);   // 控制器同一时刻只跑一件：巡检在跑就是它
    if (PrecisionPageController* pCtl = m_pPrecisionPage ? m_pPrecisionPage->controller() : nullptr) pCtl->abortPatrol();  // 20261031 ZJH 有控制器就中止
}

// 20261031 ZJH 接上方案口令闸：锁状态变化时刷保护标记，锁着时退出调机态
void RunWindow::setSolutionGate(SolutionGate* pGate) {
    m_pSolutionGate = pGate;  // 20261031 ZJH 借用组合根的闸
    if (pGate) connect(pGate, &SolutionGate::lockChanged, this, &RunWindow::refreshProtectionMarks, Qt::UniqueConnection);  // 20261031 ZJH 锁变了刷标记，只接一次
    refreshProtectionMarks();  // 20261031 ZJH 当场刷一次
    enforceModeForRole();   // 20261011 ZJH 已经停在调机态（启动恢复）而方案锁着：退回生产态
}

// 20261031 ZJH 换型后重核方案锁：同一把锁留着，换了锁就作废
void RunWindow::reapplySolutionLock() {
    if (m_pSolutionGate) m_pSolutionGate->retainCurrent();   // 20261011 ZJH 同一流程的配方同一把锁：留着；另一把锁：作废
    enforceModeForRole();                                     // 20261011 ZJH 锁着时待在调机态的退回生产态
    refreshProtectionMarks();  // 20261031 ZJH 刷保护标记
}

// 20261031 ZJH 要做受口令保护的事时请方案闸放行，没放行返回假
bool RunWindow::requireSolutionUnlock(const QString& strWhat) {
    if (!m_pSolutionGate) return true;                          // 20261011 ZJH 没接闸：不问
    if (m_pSolutionGate->require(this, strWhat)) return true;   // 20261011 ZJH 没锁 / 解过 / 输对了
    if (!m_pSolutionGate->lastError().isEmpty()) m_pFooter->showHint(m_pSolutionGate->lastError(), 4000);   // 20261011 ZJH 取消不说
    return false;  // 20261031 ZJH 没放行
}

// 20261031 ZJH 刷新顶栏与编辑区上的方案保护标记
void RunWindow::refreshProtectionMarks() {
    const bool bProt = isProtected(m_solution);  // 20261031 ZJH 方案是否受口令保护
    const bool bUnlocked = bProt && m_pSolutionGate && !m_pSolutionGate->locked();  // 20261031 ZJH 受保护且本会话已解锁
    if (m_pTopBar) m_pTopBar->setProtectedMark(bProt, bUnlocked);                   // 20261031 ZJH 顶栏锁标记
    if (m_pFlowEditor) m_pFlowEditor->setSolutionLabel(bProt ? tr("%1（已保护）").arg(m_solution.strName) : m_solution.strName);  // 20261031 ZJH 编辑区方案名后面注明已保护
}

// 20261031 ZJH 当场把方案存回当前配方文件，与关窗存盘同一个入口
bool RunWindow::saveSolutionNow(QString* pErr) {
    // 20261011 ZJH 与关窗存盘同一个落盘入口（认配方格式：节点参数进配方、其余进流程文件）
    const QString strCur = m_pRecipes ? m_pRecipes->currentPath() : QString();
    const QString strTarget = vision::solutionSavePath(strCur, m_strSolutionPath);  // 20261031 ZJH 存盘目标现问配方管理器
    const QString strSavePath = strTarget.isEmpty() ? vision::Solution::defaultPath() : strTarget;  // 20261031 ZJH 算不出目标落到缺省路径
    return vision::saveSolutionFile(m_solution, strSavePath, vision::flowDirOf(quartz::foundation::Paths::recipes()), pErr);  // 20261031 ZJH 按配方格式写盘，成败与原因交回
}

// 20261031 ZJH 把编辑器的模板相关按钮转到模板制作页：只转模板页接得住的节点
void RunWindow::wireTemplateRouting() {
    if (!m_pFlowEditor || !m_pTemplatePage) return;   // 20261011 ZJH 两边都在才接
    m_pFlowEditor->setTemplatePageRouting(true);       // 20261011 ZJH 编辑器的三颗按钮与卡片双击改为转过来
    // 20261011 ZJH Q2c 评审 F21：只转模板页接得住的节点（按方案现算），接不住的照旧在工作台就地做
    QPointer<TemplatePage> pPage = m_pTemplatePage;
    // 20261031 ZJH 路由判据：模板页还在且它的控制器接得住这个工位与节点
    m_pFlowEditor->setTemplatePageRouter([pPage](const QString& strStation, const QString& strNode) {
        return pPage && pPage->controller() && pPage->controller()->canFocus(strStation, strNode);  // 20261031 ZJH 接得住返回真
    });
    connect(m_pFlowEditor, &FlowEditController::templatePageRequested, this, &RunWindow::showTemplatePage, Qt::UniqueConnection);  // 20261031 ZJH 编辑器请求开模板页时转给本窗口
}

// 20261031 ZJH 切到调机态的第 nPage 号子页（没有那一页就回工作台），离页与进页各做冲刷与刷新
void RunWindow::setSetupPage(int nPage) {
    closeSettingsPage();   // 20261027 ZJH P2-h2：去调机态的哪一页都先收起系统设置页（顶栏点「工作台」也算：页号没变，人要回工作台）
    int nNew = 0;                                          // 20261011 ZJH 没有那一页就只有工作台
    if (nPage == 1 && m_pTemplatePage) nNew = 1;           // 20261011 ZJH 模板制作
    // 20261103 ZJH P5：第 2 页（新建装配工位向导）退了，叫它的回工作台（对位工位在工作台上就是六步）
    else if (nPage == 3 && m_pPrecisionPage) nNew = 3;     // 20261012 ZJH Q6-T7：精度体检
    else if (nPage == 4 && m_pUiDesigner && m_pUiDesigner->isOpen()) nNew = 4;   // 20261019 ZJH Q14a：界面设计（开着才去得了）
    else if (nPage == 5 && m_pRecipePage) nNew = 5;        // 20261027 ZJH P2-h1：配方管理
    else if (nPage == 6 && m_devicePage.p) nNew = 6;       // 20261027 ZJH P2-h3：设备
    if (m_pTopBar) m_pTopBar->setSetupPage(nNew);          // 20261031 ZJH 顶栏子页按钮跟着选中
    if (nNew == m_nSetupPage) return;                // 20261031 ZJH 没换页：不重摆
    if (m_nSetupPage == 5) resetRecipePageRight();   // 20261027 ZJH P2-h1 评审 3：离开配方管理页：右栏回提示（带口令的对比不留给下一个人）
    // 20261027 ZJH P2-h3：离开设备页——原来关窗做的冲刷（防抖中的改动写掉、退预览、停回读），在摘下之前做
    // 20261027 ZJH 评审（次要）：页本身先于本窗口析构（组合根的栈上对象）——页没了就不调它的钩子
    if (m_nSetupPage == 6 && m_devicePage.p && m_devicePage.fnLeave) m_devicePage.fnLeave();
    const bool bLeaveDesigner = (m_nSetupPage == 4);   // 20261019 ZJH Q14a：从设计页离开
    m_nSetupPage = nNew;  // 20261031 ZJH 记下新的子页号
    if (bLeaveDesigner) applyDesignerDoc(true);   // 20261019 ZJH Q14a：离开设计页 = 完成：交文档、存完、关会话（R7）
    if (nNew == 3) m_pPrecisionPage->activate();   // 20261012 ZJH Q6-T7：重列工位（方案可能换过）
    if (nNew == 6 && m_devicePage.p && m_devicePage.fnEnter) m_devicePage.fnEnter();   // 20261027 ZJH P2-h3：按方案现况刷（摆上屏之前，同原来 open 先刷后显示）
    if (AppMode::instance().mode() == AppMode::Mode::Setup) applyPanels();   // 20261011 ZJH 调机态：按新的子页整套重摆
}

// 20261031 ZJH 打开模板制作页并对准某工位某节点与工具，接不住就回工作台说一句
void RunWindow::showTemplatePage(const QString& strStation, const QString& strNode, int nTool) {
    if (!m_pTemplatePage) return;  // 20261031 ZJH 没有模板制作页
    // 20261106 ZJH 现场简化 P3：不是六步页卡片叫的（工作台、整页、位置条换过来的）——按位置切换开着
    if (!m_bTplOpenFromAlign && m_strAlignTplOwner.isEmpty()) m_pTemplatePage->setPositionNavEnabled(true);
    // 20261011 ZJH 工具编号越界按模型框（0 模型框 / 1 掩模 / 2 原点 / 3 负区域）
    const TplTool eTool = (nTool >= 0 && nTool <= static_cast<int>(TplTool::Clutter)) ? static_cast<TplTool>(nTool) : TplTool::Box;
    // 20261103 ZJH U4：调机态、不是从向导来的——先试工作台上就地做：回工作台、编辑区选中它（选中会把工作区那一格换成模板页）
    const bool bFromWizard = m_bTplOpenFromAlign;   // 20261103 ZJH P5 对位六步页里点「训练 Mark」：整页做、做完回那一步
    if (!bFromWizard && m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup) {
        if (m_nSetupPage != 0) setSetupPage(0);       // 20261103 ZJH 回工作台
        m_pFlowEditor->focusNode(strStation, strNode);   // 20261103 ZJH 编辑区选中它（换工位也在里面）
        syncTemplateEmbed();                          // 20261103 ZJH 选中没变时没有信号：自己对齐一次
        if (m_bTplEmbedded && m_pFlowEditor->currentNode() == strNode) {   // 20261103 ZJH 就地摆上了
            leaveStepPage();                          // 20261103 ZJH S1b：中间那一格正摆着步骤页（选中没变、没有选中信号）——先换回来
            m_bTplShowWorkspace = false;              // 20261103 ZJH 看模板（不是工具面板）
            placeTemplateCell();
            m_pTemplatePage->focusEntry(strStation, strNode, eTool);   // 20261103 ZJH 按下要的工具（掩模 / 负区域 / 原点）
            return;                                   // 20261103 ZJH 就地做
        }
    }
    // 20261103 ZJH 就地不了（向导、位置工位 Mark、编辑区选不中）：整页做，页顶带返回
    m_nTplReturnPage = 0;                             // 20261103 ZJH P5 恒回工作台（对位工位在工作台上就是六步页，回来还是那一步）
    m_bTplBackToAlign = bFromWizard;                  // 20261103 ZJH P5 返回按钮的字
    setSetupPage(1);               // 20261031 ZJH 切到模板制作页
    m_pTemplatePage->setBackButton(bFromWizard ? tr("返回对位") : tr("返回工作台"));   // 20261103 ZJH 页顶返回
    if (!m_pTemplatePage->focusEntry(strStation, strNode, eTool)) {   // 20261011 ZJH Q2c 评审 F21：兜底——接不住就回工作台说一句
        m_pTemplatePage->setBackButton(QString());    // 20261103 ZJH 收起返回
        setSetupPage(0);  // 20261031 ZJH 回工作台
        m_pFooter->showHint(tr("模板制作页里没有「%1」这一条：在工作台上做").arg(strNode), 4000);  // 20261031 ZJH 说明去工作台做
    }
}

// 20261103 ZJH U4：就地的条件——调机态、在工作台、检测工位两栏、选中的工具模板页接得住、不在生产态现场改模板
void RunWindow::syncTemplateEmbed() {
    if (!m_pTemplatePage || !m_pFlowEditor || !m_pFooter) return;   // 20261103 ZJH 没接模板页 / 编辑器
    TemplatePageController* pCtl = m_pTemplatePage->controller();   // 20261103 ZJH 模板页的控制器
    // 20261103 ZJH 评审 1：工位取编辑区自己的（换工位时左栏与编辑区先后不定；同名工具静默选回时只有编辑区的是准的）
    const QString strStation = m_pFlowEditor->currentStation();
    const QString strNode = m_pFlowEditor->currentNode();   // 20261103 ZJH 编辑区选中的工具
    const bool bSetupBench = AppMode::instance().mode() == AppMode::Mode::Setup && m_nSetupPage == 0;   // 20261103 ZJH 在调机态工作台上
    // 20261103 ZJH 评审 3：模板页上正在画掩模 / 负区域（画过笔）时换工具——笔画会被丢掉：不换，编辑区选中退回去、底栏说一句
    if (bSetupBench && m_bTplEmbedded && m_pTemplatePage->regionSessionActive() && !m_pTemplatePage->regionSessionEmpty()) {
        const TemplateEntry* pOn = pCtl ? pCtl->current() : nullptr;   // 20261103 ZJH 正在画的那一条
        if (pOn && (pOn->strStation != strStation || pOn->strNode != strNode)) {   // 20261103 ZJH 换了工具
            const QString strBackSt = pOn->strStation;    // 20261103 ZJH 退回这个工位
            const QString strBackNode = pOn->strNode;     // 20261103 ZJH 与这个工具
            // 20261103 ZJH 下一拍退回（此刻正在编辑区选中变了的信号里）
            QTimer::singleShot(0, this, [this, strBackSt, strBackNode] {
                if (m_pFlowEditor) m_pFlowEditor->focusNode(strBackSt, strBackNode);
            });
            m_pFooter->showHint(tr("模板上掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再换工具"), 4000);   // 20261103 ZJH 说为什么没换（20261104 ZJH P5-6 说法跟着改）
            return;   // 20261103 ZJH 模板页不动
        }
    }
    const bool bWant = bSetupBench && m_bInspectionLayout
                       && m_strTplInPlace.isEmpty() && pCtl && !strNode.isEmpty()
                       && m_pFlowEditor->templateRouted(strStation, strNode) && pCtl->canFocus(strStation, strNode);   // 20261103 ZJH 同编辑器自己的判定：转模板页的才就地
    if (bWant) {
        const TemplateEntry* pCur = pCtl->current();   // 20261103 ZJH 模板页此刻选着的那一条
        const bool bSameNode = m_bTplEmbedded && pCur && pCur->strStation == strStation && pCur->strNode == strNode;   // 20261103 ZJH 还是这个工具
        if (bSameNode) return;            // 20261103 ZJH 没变（同一工具的另一份模板在页顶下拉里换，不在这里）
        const bool bWas = m_bTplEmbedded;         // 20261103 ZJH 之前就地着没有
        const bool bWasWs = m_bTplShowWorkspace;  // 20261103 ZJH 之前那一格是不是换成了工具面板
        m_bTplEmbedded = true;
        m_bTplShowWorkspace = false;      // 20261103 ZJH 换了工具：先看模板
        m_pTemplatePage->setBackButton(QString());   // 20261103 ZJH 就地做不要返回
        m_pTemplatePage->setEmbedded(true);          // 20261103 ZJH 就地的样子（先看调机图的开关在这里开，下一句选中时生效）
        if (QPushButton* pWsBtn = m_pTemplatePage->workspaceButton()) pWsBtn->show();   // 20261104 ZJH P5-2 评审 2：对位就地藏过它，这里显式露
        m_pTemplatePage->focusEntry(strStation, strNode, TplTool::Box);   // 20261103 ZJH 选中这个工具的模板（多份选平键那份）
        if (!bWas || bWasWs) placeTemplateCell();   // 20261103 ZJH 第一次就地 / 原来摆着工具面板：那一格换成模板页（换工具时那一格本来就是模板页）
        return;
    }
    if (!m_bTplEmbedded) return;   // 20261103 ZJH 本来就没就地
    m_bTplEmbedded = false;        // 20261103 ZJH 不再就地
    m_bTplShowWorkspace = false;   // 20261103 ZJH 工具面板态也清掉
    setTemplateSideOnColumn(false);        // 20261104 ZJH P3b：右栏收回模板页、参数面板列全（去生产态 / 整页时 placeTemplateCell 不摆，这里先收）
    m_pTemplatePage->setEmbedded(false);   // 20261103 ZJH 模板页回整页的样子
    placeTemplateCell();                   // 20261103 ZJH 那一格换回工作区
}

// 20261104 ZJH P3a：图下那一条图集带露 / 藏，按钮字跟着此刻展开没有（没建 = 什么都不做）
void RunWindow::setImageStripShown(bool bShown) {
    if (!m_pImageSetStrip) return;               // 20261104 ZJH 没接编辑器 / 工作区先没了
    m_pImageSetStrip->setExpanded(m_bImageSetOpen);   // 20261104 ZJH 「收起」/「展开对比表」
    if (m_pImageSetStrip->isHidden() == !bShown) return;   // 20261104 ZJH 没变：不动（工作区里嵌着原生 HALCON 窗口，少一次重排）
    m_pImageSetStrip->setVisible(bShown);        // 20261104 ZJH 露 / 藏
}

// 20261103 ZJH S1a：编辑区此刻单选的是不是图像源（右栏上块装图像源页、中间下面摆图集带都按它）
bool RunWindow::benchSourceSelected() const {
    if (!m_pFlowEditor) return false;   // 20261103 ZJH 没接编辑器
    return m_pFlowEditor->nodeTypeOf(m_pFlowEditor->currentNode()) == QLatin1String("ImageSource");   // 20261103 ZJH 草稿里它的类型
}

// 20261103 ZJH S1a：选中变了（或流程变了：改名、删了选中的）——右栏上块露 / 藏与标题、「最近一次」选中行；
// 图集带只在调机态工作台的检测排法里、该摆的样子与此刻摆着的不一样时才重摆那一格（工作区里嵌着原生 HALCON 窗口：同样子不重摆、不闪）
void RunWindow::syncBenchSelection() {
    if (!m_pFlowEditor || !m_pSideColumn) return;   // 20261103 ZJH 没接编辑器 / 没有右栏
    const QString strNode = m_pFlowEditor->currentNode();   // 20261103 ZJH 编辑区选中的工具（没选 / 多选 = 空）
    const bool bSrc = benchSourceSelected();                 // 20261103 ZJH 是不是图像源
    // 20261104 ZJH P2a：上块不再按图像源露 / 藏——一直露，内容与标题跟着编辑器的参数面板（编辑器 refreshWorkspace 时给它模型）
    m_pSideColumn->recentList()->setCurrentNode(strNode);    // 20261103 ZJH 「最近一次」亮那一行
    // 20261103 ZJH 图集带：调机态工作台、检测排法才管（placeTemplateCell 自己也守这几条）
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !m_bInspectionLayout || setupCoverPage()) return;
    const bool bWant = !m_pStepPageOn && bSrc && !(m_bTplEmbedded && !m_bTplShowWorkspace) && m_bStepPagesInTabs && m_pImageSet;   // 20261103 ZJH 同 placeTemplateCell 的判据（20261103 ZJH S1b：步骤页开着不摆）
    if (bWant != m_bImageSetPlaced) placeTemplateCell();     // 20261103 ZJH 变了才重摆那一格
}

// 20261103 ZJH S1a：「最近一次」按工具流程那一份流程与简报重排（与流程框上的状态 / 耗时同一份），选中行跟着编辑区
void RunWindow::refreshRecentRuns() {
    ToolFlowView* pView = m_pFlowEditor ? m_pFlowEditor->toolFlowView() : nullptr;   // 20261103 ZJH 工具流程视图
    if (!pView || !m_pSideColumn) return;                                            // 20261103 ZJH 没接编辑器 / 没有右栏
    // 20261104 ZJH P1 评审第 3 条：不在调机态、或右栏没露（装配排法、子页盖着）不算——产线记录流约 100 ms 一条都经 runStateChanged 来到这里，
    // 重排行（flowListRows 逐行查目录、算分支样子）改写一张没人看的表；右栏露出那一刻（placeSetupLayout 检测排法）补算一次
    if (AppMode::instance().mode() != AppMode::Mode::Setup || m_pSideColumn->isHidden()) return;
    RecentRunList* pList = m_pSideColumn->recentList();                              // 20261103 ZJH 「最近一次」
    pList->setRun(pView->flow(), pView->briefs(), pView->haveRun());                 // 20261103 ZJH 换数据（行不变时只改字）
    pList->setCurrentNode(m_pFlowEditor->currentNode());                             // 20261103 ZJH 选中行
}

// 20261103 ZJH S1a：说明栏交给整页右栏（检测排法）/ 收回工作区（装配排法：「最近一次」藏、收 / 展开钮回来，看上去与原来一样）
void RunWindow::setSideTabsOnColumn(bool bOut) {
    ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr;   // 20261103 ZJH 说明栏的主人
    if (!pWs || !m_pSideColumn) return;                                              // 20261103 ZJH 没接编辑器 / 没有右栏
    RecentRunList* pRecent = m_pSideColumn->recentList();                            // 20261103 ZJH 「最近一次」页
    if (!bOut) {                                       // 20261103 ZJH 收回
        pWs->setSidePageShown(pRecent, false);         // 20261103 ZJH 「最近一次」藏（是当前页就回快速信息）
        pWs->setSideHandedOut(false);                  // 20261103 ZJH 插回图像右边（右栏下块那一项随换父自动摘掉）
        pWs->setFieldLayout(false);                    // 20261104 ZJH P2b：装配排法照旧——工具页回旧样子（页签行、「+」、连接器页签、前后卡片）
        return;                                        // 20261103 ZJH 收完
    }
    pWs->setSideHandedOut(true);                       // 20261103 ZJH 交出去（工作区里藏收 / 展开钮）
    // 20261104 ZJH P2b（设计 §4 P2）：检测排法的工具页——现场档全上卡、「+」退役、输入连接收成标题一句、结果做成图下大读数、连接部件只在画布时露
    pWs->setFieldLayout(true);
    m_pSideColumn->setLowerWidget(pWs->sideTabs());    // 20261103 ZJH 换父进右栏下块、露出
    pWs->setSidePageShown(pRecent, true);              // 20261103 ZJH 「最近一次」露
    if (!m_bSideTabsShownOnce) {                       // 20261103 ZJH 第一次交过来：停在「最近一次」（之后人翻到哪页停哪页）
        m_bSideTabsShownOnce = true;   // 20261103 ZJH 记下交过一次（之后不再替人切页）
        pWs->showSidePage(pRecent);    // 20261103 ZJH 停在「最近一次」（同原型缺省）
    }
}

// 20261104 ZJH P1 评审第 8 条：进合批——闸住（期间的摆放只记一笔）
RunWindow::CellBatch::CellBatch(RunWindow* pWin) : m_pWin(pWin) {
    ++m_pWin->m_nCellHold;   // 20261104 ZJH 闸住一层
}

// 20261104 ZJH 出合批：最外层那一个放闸；期间有人要摆就按此刻的最新状态补摆一次
RunWindow::CellBatch::~CellBatch() {
    --m_pWin->m_nCellHold;                                                                  // 20261104 ZJH 放一层
    if (m_pWin->m_nCellHold == 0 && m_pWin->m_bCellPending) m_pWin->placeTemplateCell();   // 20261104 ZJH 最外层、有人要摆：补摆一次
}

// 20261103 ZJH U4：工作区那一格摆模板页还是工具面板（只做 removeWidget / addWidget，不换父：两边的预览条都嵌着原生 HALCON 窗口）
// 20261104 ZJH P1 评审第 8 条：这里只是闸——正在摆 / 在合批里时再来的只记一笔；摆完若期间有人要摆（摆的过程中藏工作区让输入框交值、交值又经信号回来），
// 按最新状态再摆一次（封顶 3 轮：状态不再变时下一轮必然样子没变、什么都不动）
void RunWindow::placeTemplateCell() {
    if (m_nCellHold > 0) {      // 20261104 ZJH 正在摆 / 在合批里
        m_bCellPending = true;  // 20261104 ZJH 记一笔，放闸时补摆
        return;                 // 20261104 ZJH 不重入
    }
    ++m_nCellHold;              // 20261104 ZJH 闸住（摆的过程中再来的只记一笔）
    int nRounds = 0;            // 20261104 ZJH 摆了几轮
    do {
        m_bCellPending = false;   // 20261104 ZJH 这一轮按此刻的状态摆
        placeTemplateCellNow();   // 20261104 ZJH 真摆（样子没变跳过）
    } while (m_bCellPending && ++nRounds < 3);   // 20261104 ZJH 摆的过程中有人要摆：再来一轮（封顶 3 轮，不会因来回改状态死循环）
    m_bCellPending = false;     // 20261104 ZJH 封顶后剩下的一笔不再补（最后一轮已按最新状态摆过）
    --m_nCellHold;              // 20261104 ZJH 放闸
}

// 20261103 ZJH U4：真摆工作区那一格（原 placeTemplateCell 的身子）。20261104 ZJH P1 评审第 8 条：先比一比要摆的样子与网格里此刻的样子——
// 部件、格子、显隐都对就不动网格（不摘不挂、不藏不露：工作区与模板页里嵌着原生 HALCON 窗口，一次选中连摆几次会闪）
void RunWindow::placeTemplateCellNow() {
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !m_bInspectionLayout || setupCoverPage() || !m_pFlowWorkspace || !m_pPanelGrid) return;   // 20261103 ZJH 只管工作台的检测两栏
    // 20261104 ZJH w 此刻摆在中间那一格（行 nRow 起、占 nRows 行、中间 nCols 列）且露着（20261104 ZJH P3b：列数随模板就地 6 / 别的 7）
    auto fnAt = [this](QWidget* w, int nRow, int nRows, int nCols) {
        const int nIdx = w ? m_pPanelGrid->indexOf(w) : -1;          // 20261104 ZJH 在网格里的下标
        if (nIdx < 0 || w->isHidden()) return false;                  // 20261104 ZJH 不在网格 / 藏着
        int r = -1, c = -1, rs = -1, cs = -1;                         // 20261104 ZJH 格子位置
        m_pPanelGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);        // 20261104 ZJH 取位置
        return r == nRow && c == 3 && rs == nRows && cs == nCols;     // 20261104 ZJH 格子对上
    };
    // 20261104 ZJH w 此刻不在网格里且藏着（没建 = 算对）
    auto fnOff = [this](QWidget* w) { return !w || (m_pPanelGrid->indexOf(w) < 0 && w->isHidden()); };
    // 20261104 ZJH P3b：整页右栏按此刻的列宽摆在中间那一格右边（模板就地 3 列、别的 2 列）——格子对就不动；右栏是普通部件，只 removeWidget / addWidget。
    // 右栏此刻不在网格里（还没摆 / 装配排法摘掉了）不归这里摆
    auto fnPlaceSide = [this](bool bTplCell) {
        const int nIdx = m_pSideColumn ? m_pPanelGrid->indexOf(m_pSideColumn) : -1;   // 20261104 ZJH 右栏在网格里的下标
        if (nIdx < 0) return;                                                         // 20261104 ZJH 不在网格：不归这里
        const int nCol = 3 + benchColsFor(bTplCell);                                  // 20261104 ZJH 从第几列起
        const int nCols = sideColsFor(bTplCell);                                      // 20261104 ZJH 占几列
        int r = -1, c = -1, rs = -1, cs = -1;                                         // 20261104 ZJH 此刻的格子
        m_pPanelGrid->getItemPosition(nIdx, &r, &c, &rs, &cs);                        // 20261104 ZJH 取位置
        if (r == kSetupBarRows && c == nCol && rs == kLayoutRows - kSetupBarRows && cs == nCols) return;   // 20261104 ZJH 已经对：不动
        m_pPanelGrid->removeWidget(m_pSideColumn);                                    // 20261104 ZJH 摘下（父子关系不动，仍露着）
        m_pPanelGrid->addWidget(m_pSideColumn, kSetupBarRows, nCol, kLayoutRows - kSetupBarRows, nCols);   // 20261104 ZJH 按新列宽摆回
    };
    QWidget* const arrSteps[] = {m_pJudgePage, m_pOutputPage, m_pRunPage};   // 20261104 ZJH 三个步骤页（没建 = 空）
    if (m_pStepPageOn) {   // 20261103 ZJH S1b：摆步骤页——工作区、模板页、图集带摘下藏起（只 removeWidget，不换父：工作区与模板页里都嵌着原生 HALCON 窗口）
        // 20261104 ZJH 样子没变：步骤页在那一格露着，别的步骤页、工作区、模板页、图集带都摘着藏着
        bool bSame = fnAt(m_pStepPageOn, kSetupBarRows, kLayoutRows - kSetupBarRows, kBenchCols) && fnOff(m_pFlowWorkspace) && fnOff(m_pTemplatePage.data())
                     && (!m_bStepPagesInTabs || fnOff(m_pImageSet));
        for (QWidget* w : arrSteps) {   // 20261104 ZJH 别的步骤页
            if (w && w != m_pStepPageOn && !fnOff(w)) bSame = false;   // 20261104 ZJH 还在网格里 / 露着
        }
        if (!bSame) {   // 20261104 ZJH 样子变了才动网格
            // 20261103 ZJH S1b：步骤页与工作区共用这一格——没在摆的步骤页先摘下藏起
            for (QWidget* w : arrSteps) {
                if (!w || w == m_pStepPageOn) continue;   // 20261103 ZJH 没建 / 就是要摆的那个：跳过
                m_pPanelGrid->removeWidget(w);            // 20261103 ZJH 摘下（不在布局里时无事）
                w->hide();                                // 20261103 ZJH 藏起
            }
            for (QWidget* w : {m_pFlowWorkspace, static_cast<QWidget*>(m_pTemplatePage.data()), m_bStepPagesInTabs ? static_cast<QWidget*>(m_pImageSet) : nullptr}) {
                if (!w) continue;                     // 20261103 ZJH 没建的跳过
                m_pPanelGrid->removeWidget(w);        // 20261103 ZJH 摘下
                w->hide();                            // 20261103 ZJH 藏起
            }
            m_pPanelGrid->removeWidget(m_pStepPageOn);   // 20261103 ZJH 先摘再摆，免得同一部件在布局里两项
            m_pPanelGrid->addWidget(m_pStepPageOn, kSetupBarRows, 3, kLayoutRows - kSetupBarRows, kBenchCols);   // 20261103 ZJH 同工作区那一格 (1,3,7,7)
            m_pStepPageOn->show();                    // 20261103 ZJH 露出
            ++m_nCellPlacements;                      // 20261104 ZJH 记一回（用例看一次选中摆了几次）
        }
        m_bImageSetPlaced = false;                // 20261103 ZJH 图集带摘了
        setImageStripShown(false);                // 20261104 ZJH P3a：图下那一条也藏（工作区摘下了）
        fnPlaceSide(false);                       // 20261104 ZJH P3b：步骤页那一格 7 列，右栏回 2 列
        setTemplateSideOnColumn(false);           // 20261104 ZJH P3b：模板页摘下了——它的右栏收回模板页
        // 20261103 ZJH 顶栏排到网格最后（理由见下面同一段；20261104 ZJH 已经在最后就不动）
        if (m_pFlowBar && m_pPanelGrid->indexOf(m_pFlowBar) >= 0 && m_pPanelGrid->indexOf(m_pFlowBar) != m_pPanelGrid->count() - 1) {
            m_pPanelGrid->removeWidget(m_pFlowBar);                      // 20261103 ZJH 摘下（父子关系不动，仍露着）
            m_pPanelGrid->addWidget(m_pFlowBar, 0, 3, kSetupBarRows, 9); // 20261103 ZJH 原位摆回，排到最后
        }
        return;   // 20261103 ZJH 步骤页摆完
    }
    const bool bTpl = m_bTplEmbedded && !m_bTplShowWorkspace && m_pTemplatePage;   // 20261103 ZJH 这一格摆模板页
    QWidget* pOn = bTpl ? static_cast<QWidget*>(m_pTemplatePage.data()) : m_pFlowWorkspace;    // 20261103 ZJH 要露的
    QWidget* pOff = bTpl ? m_pFlowWorkspace : static_cast<QWidget*>(m_pTemplatePage.data());   // 20261103 ZJH 要藏的
    // 20261103 ZJH S1a：选中的是图像源（那一格摆的是工具面板）——工作区让出下面 kImageSetRows 行给图集带（选目录、模拟运行、对比表）
    // 20261104 ZJH P3a（设计 §4 P3「图集收成图下一条可展开的带」）：选中图像源时图下露一条（张数 · 目录 · 展开钮）；展开着才让出两行摆整块图集面板，收起时工作区占满
    const bool bStrip = !bTpl && m_bStepPagesInTabs && m_pImageSet && benchSourceSelected();   // 20261104 ZJH 图下那一条该露
    const bool bImageSet = bStrip && m_bImageSetOpen;   // 20261104 ZJH 整块图集面板该摆（展开着）
    const int nCellRows = kLayoutRows - kSetupBarRows - (bImageSet ? kImageSetRows : 0);   // 20261103 ZJH 这一格占几行
    const int nCellCols = benchColsFor(bTpl);   // 20261104 ZJH P3b：这一格占几列（模板就地 6、工作区 7）
    // 20261104 ZJH 样子没变：要露的在那一格露着、要藏的摘着藏着、三个步骤页都摘着藏着、图集带该摆在下面就摆着（不该就摘着藏着）
    bool bSame = fnAt(pOn, kSetupBarRows, nCellRows, nCellCols) && fnOff(pOff);
    for (QWidget* w : arrSteps) {   // 20261104 ZJH 三个步骤页
        if (!fnOff(w)) bSame = false;   // 20261104 ZJH 还有步骤页在网格里 / 露着
    }
    if (m_pImageSet && m_bStepPagesInTabs) {   // 20261104 ZJH 图集带归这里管时才比它
        const int nIdxSet = m_pPanelGrid->indexOf(m_pImageSet);   // 20261104 ZJH 图集带在网格里的下标
        int r = -1, c = -1, rs = -1, cs = -1;                     // 20261104 ZJH 它的格子
        if (nIdxSet >= 0) m_pPanelGrid->getItemPosition(nIdxSet, &r, &c, &rs, &cs);   // 20261104 ZJH 在网格里才取
        // 20261104 ZJH 该摆就摆对了、不该摆就摘着藏着
        const bool bSetOk = bImageSet ? (nIdxSet >= 0 && !m_pImageSet->isHidden() && r == kSetupBarRows + nCellRows && c == 3 && rs == kImageSetRows && cs == nCellCols)
                                      : fnOff(m_pImageSet);
        if (!bSetOk) bSame = false;   // 20261104 ZJH 图集带不对
    }
    if (!bSame) {   // 20261104 ZJH 样子变了才动网格
        // 20261103 ZJH S1b：步骤页与工作区共用这一格——步骤页先摘下藏起
        for (QWidget* w : arrSteps) {
            if (!w) continue;                         // 20261103 ZJH 没建：跳过
            m_pPanelGrid->removeWidget(w);            // 20261103 ZJH 摘下（不在布局里时无事）
            w->hide();                                // 20261103 ZJH 藏起
        }
        if (pOff) {
            m_pPanelGrid->removeWidget(pOff);   // 20261103 ZJH 摘下（不在布局里时无事）
            pOff->hide();                       // 20261103 ZJH 藏起
        }
        m_pPanelGrid->removeWidget(pOn);        // 20261103 ZJH 先摘再摆，免得同一部件在布局里两项
        // 20261103 ZJH 同工作区那一格（中间 7 列、顶栏下面；20261103 ZJH S1a：原右 9 列，右 2 列让给整页右栏）（20261104 ZJH P3b：模板就地 6 列，右栏放宽到 3 列）
        m_pPanelGrid->addWidget(pOn, kSetupBarRows, 3, nCellRows, nCellCols);
        pOn->show();                            // 20261103 ZJH 露出
        if (m_pImageSet && m_bStepPagesInTabs) {   // 20261103 ZJH S1a：图集带（接了编辑器、挪进了网格才归这里管）
            m_pPanelGrid->removeWidget(m_pImageSet);   // 20261103 ZJH 先摘（不在布局里时无事）
            if (bImageSet) {                           // 20261103 ZJH 选中图像源：摆在工作区下面
                m_pPanelGrid->addWidget(m_pImageSet, kSetupBarRows + nCellRows, 3, kImageSetRows, nCellCols);
                m_pImageSet->show();                   // 20261103 ZJH 露出
            } else {
                m_pImageSet->hide();                   // 20261103 ZJH 别的工具 / 模板就地：藏起
            }
        }
        ++m_nCellPlacements;                    // 20261104 ZJH 记一回（用例看一次选中摆了几次）
    }
    m_bImageSetPlaced = bStrip;             // 20261103 ZJH 记下（选中变了比它决定要不要重摆；20261104 ZJH P3a：记的是图下那一条）
    setImageStripShown(bStrip);             // 20261104 ZJH P3a：图下那一条露 / 藏（不动网格：它住在工作区里）
    // 20261104 ZJH P3b（设计 §3、§4 P3「模板：右栏放宽到 3 列」）：模板就地时右栏 3 列、模板页的右栏交到它上块（参数面板在下面、不重复列模板区的键）；
    // 摆工作区时右栏回 2 列、模板区收回模板页。都只动普通部件（右栏、模板区），模板页本身只在网格里挪
    fnPlaceSide(bTpl);
    setTemplateSideOnColumn(bTpl);
    // 20261103 ZJH S1a：编辑器顶栏重新排到网格最后——QGridLayout 按加入先后把跨列部件的最小宽摊到列上：顶栏（9 列、最小约 1040）先摊，
    // 右栏 2 列各分到 1/9，中间 7 列随后又按工作区的最小宽撑开，两份叠起来把窗口最小宽撑过台架的 1600（实测 1603）；
    // 顶栏最后摊时中间 + 右栏已经够它，它不再往上加（实测 1534）。只是换个先后，格子位置不变；顶栏是普通部件，不换父、不藏
    //（20261104 ZJH 已经排在最后就不动；整套重摆后右栏是后加的，顶栏不在最后，这里照样挪）
    if (m_pFlowBar && m_pPanelGrid->indexOf(m_pFlowBar) >= 0 && m_pPanelGrid->indexOf(m_pFlowBar) != m_pPanelGrid->count() - 1) {
        m_pPanelGrid->removeWidget(m_pFlowBar);                          // 20261103 ZJH 摘下（父子关系不动，仍露着）
        m_pPanelGrid->addWidget(m_pFlowBar, 0, 3, kSetupBarRows, 9);     // 20261103 ZJH 原位摆回，排到最后
    }
    // 20261103 ZJH 就地做时换到了工具面板：左上露「‹ 模板」（装配节点工作区那个返回按钮同一颗）；别的时候不露
    if (ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr; pWs && !m_bAsmNodeView) {
        // 20261104 ZJH P3d：判定工具点了「工具页」——左上露「‹ 判定」（回判定页）；与「‹ 模板」不会同时成立（判定工具没有模板）
        const bool bJudgeBack = m_bJudgeToolWs && !m_strJudgeTool.isEmpty() && m_pFlowEditor->currentNode() == m_strJudgeTool;
        pWs->setBackButton(m_bTplEmbedded && m_bTplShowWorkspace ? tr("模板") : (bJudgeBack ? tr("判定") : QString()));
    }
    if (bTpl && !bSame) {   // 20261103 ZJH 露面之后再刷（布局落定、预览条有了尺寸），同整页那一路（20261104 ZJH 样子没变 = 早就露着刷过：不再刷）
        QPointer<TemplatePage> pPage = m_pTemplatePage;
        QTimer::singleShot(0, this, [this, pPage] {
            if (pPage && m_bTplEmbedded && !m_bTplShowWorkspace && pPage->isVisible()) pPage->activate();   // 20261103 ZJH 还就地着才刷
        });
    }
}

// 20261104 ZJH P3b（设计 §4 P3「模板」，原型 paramsHtml 的 shape 分支在整页右栏）：模板页的右栏（普通部件：状态、键值、查找 / 建模参数、回测、版本）
// 交到整页右栏上块最前 / 收回模板页。交出去时参数面板不再列模板区已有的键（同一个键两个编辑器、两条写路）；收回时参数面板列全。
// 模板页本身（嵌着原生 HALCON 窗口）不换父，换父的只有它的右栏那一块
void RunWindow::setTemplateSideOnColumn(bool bOut) {
    if (!m_pTemplatePage || !m_pSideColumn) return;          // 20261104 ZJH 没接模板页 / 没有整页右栏
    SideParamPanel* pPanel = m_pSideColumn->paramPanel();    // 20261104 ZJH 参数面板（编辑器先没了时为空）
    if (bOut) {                                              // 20261104 ZJH 交出去
        m_pTemplatePage->setSideHandedOut(true);             // 20261104 ZJH 模板页取出它（已交出去时不动）
        if (QWidget* pSide = m_pTemplatePage->sidePanel(); pSide && m_pSideColumn->templatePanel() != pSide) m_pSideColumn->setTemplatePanel(pSide);   // 20261104 ZJH 换父进上块最前
        if (pPanel) pPanel->setSkipKeys(m_pTemplatePage->sideKeys());   // 20261104 ZJH 参数面板别再列模板区已有的键
        return;                                              // 20261104 ZJH 交完
    }
    if (pPanel) pPanel->setSkipKeys(QStringList());          // 20261104 ZJH 参数面板列全
    m_pSideColumn->setTemplatePanel(nullptr);                // 20261104 ZJH 右栏忘掉它
    m_pTemplatePage->setSideHandedOut(false);                // 20261104 ZJH 模板页收回（换父回滚动区；没交出去时不动）
}

// 20261103 ZJH S1b：这个工位最近一次的检查项——产线上最近一条记录优先；没有就用编辑器最近一次本地试跑的（节点名已换成方案名；编辑器不在这个工位 / 没试跑过给空）。
// 上下限总表与步骤条「判定」那一步共用这一份（原来写在 refreshLimitSheet 里，20261102 ZJH P3-4 的那条规则）
// 20261104 ZJH P1 评审第 2 条（判定那一步与别的步同源）：调机态里人试跑过、工具流程此刻的简报就是那一次试跑的——认试跑（它更新）；
// 原来产线缓存一律优先：进调机前产线跑过一条没过的，改限 / 改参后试跑全过、定位测量都绿了，判定还按旧记录报没过。
// 产线记录真把工具流程的简报换掉之后（编辑器不在本地结果态、没钉调机图）认回产线那一条，与流程框上的状态仍是同一份
QVector<abi::CheckItem> RunWindow::latestCheckItems(const QString& strStation) const {
    if (m_pFlowEditor && m_pFlowEditor->briefsFromTrial(strStation)) return m_pFlowEditor->trialCheckItems(strStation);   // 20261104 ZJH 工具流程摆着的是试跑：认试跑
    const auto it = m_mapLatest.constFind(strStation);                               // 20261103 ZJH 这个工位缓存的最近一条
    if (it != m_mapLatest.constEnd() && it->pDisplay) return it->pDisplay->items;    // 20261103 ZJH 有显示包就取它的检查项
    if (m_pFlowEditor) return m_pFlowEditor->trialCheckItems(strStation);            // 20261103 ZJH 没有产线记录：编辑器的试跑
    return {};                                                                       // 20261103 ZJH 都没有：空
}

// 20261112 ZJH 走查修复二评审 I4 / B1：与 latestCheckItems 同一个分支判断，交回这份检查项的来源与缺值节点
LatestMeta RunWindow::latestMeta(const QString& strStation) const {
    LatestMeta meta;   // 20261112 ZJH 要交回的说明
    if (m_pFlowEditor && m_pFlowEditor->briefsFromTrial(strStation)) {   // 20261112 ZJH 工具流程摆着的是试跑：来源 = 试跑
        meta.eSource = LimitSheetRow::LatestSrc::Trial;
        meta.setNoValueNodes = m_pFlowEditor->trialNoValueNodes(strStation);
        return meta;
    }
    const auto it = m_mapLatest.constFind(strStation);   // 20261112 ZJH 产线缓存的最近一条
    if (it != m_mapLatest.constEnd() && it->pDisplay) { meta.eSource = LimitSheetRow::LatestSrc::Line; return meta; }   // 20261112 ZJH 有产线最近一件：来源 = 产线最近一件（不能标成「试跑」）
    if (m_pFlowEditor) {   // 20261112 ZJH 没有产线记录：编辑器的试跑
        meta.eSource = LimitSheetRow::LatestSrc::Trial;
        meta.setNoValueNodes = m_pFlowEditor->trialNoValueNodes(strStation);
    }
    return meta;   // 20261112 ZJH 都没有：来源不明（检查项也是空的）
}

// 20261103 ZJH S1b：上下限总表有几项（AI 自带判定的说明行不算）、最近一次几项没过——与判定步骤页里那张表同一个建法（不配产线实测：只数项）
// 20261104 ZJH P3 评审第 4 条：没过 / 缺值按表上判定列同一个判据数（limitSheetCounts：NG 才算没过，缺值另计）——原来把「没量出来」（NaN 判不合格）也算没过，
// 表上写「缺值」、步骤条却说「没过」
void RunWindow::stepLimitCounts(const QString& strStation, int* pnRows, int* pnFails, int* pnMissing) const {
    int nRows = 0;      // 20261103 ZJH 项数
    int nFails = 0;     // 20261103 ZJH 没过的项数
    int nMissing = 0;   // 20261104 ZJH 缺值的项数
    if (const vision::StationDef* pDef = m_solution.station(strStation)) {   // 20261103 ZJH 方案里有这个工位
        const QVector<abi::CheckItem> vecLatest = latestCheckItems(strStation);   // 20261103 ZJH 最近一次的检查项
        // 20261103 ZJH 同 refreshLimitSheet 的建法（流程、最近检查项、图集统计）；产线实测不取（这里只数项，不碰 SPC 快照）
        const QVector<LimitSheetRow> vecRows = buildLimitSheet(pDef->flow, m_registry, vecLatest, m_mapImageSetStats.value(strStation), LineValuesFn(), latestMeta(strStation));   // 20261112 ZJH 评审 B1 / I4：带上来源与缺值节点（缺值走既有的「缺值另计」，不算没过）
        limitSheetCounts(vecRows, &nRows, &nFails, &nMissing);   // 20261104 ZJH 与判定列同一个判据（建表时每行已按 vecLatest 定了 OK / NG / 缺值）
    }
    if (pnRows) *pnRows = nRows;            // 20261103 ZJH 交回项数
    if (pnFails) *pnFails = nFails;         // 20261103 ZJH 交回没过的项数
    if (pnMissing) *pnMissing = nMissing;   // 20261104 ZJH 交回缺值的项数
}

// 20261103 ZJH S1b：按此刻的流程、简报（与流程框上的状态同一份）、上下限总表、开放的配方结果重算六步，喂步骤条与运行步骤页
void RunWindow::refreshStepBar() {
    ToolFlowView* pView = m_pFlowEditor ? m_pFlowEditor->toolFlowView() : nullptr;   // 20261103 ZJH 工具流程视图（流程、简报的来源）
    if (!m_pStepBar || !pView) return;                                               // 20261103 ZJH 没接编辑器：没有步骤条
    // 20261104 ZJH 生产态不算：产线记录流约 100 ms 一条都会经 runStateChanged 来到这里，步骤条只在调机态露（进调机态经 refreshSetupFacts 重算一次）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return;
    const QString strStation = m_pFlowEditor->currentStation();                      // 20261103 ZJH 编辑区此刻的工位（与那份流程同一个）
    InspectStepFacts facts;                                                          // 20261103 ZJH 判定、输出两步要的数
    stepLimitCounts(strStation, &facts.nLimitRows, &facts.nLimitFails, &facts.nLimitMissing);   // 20261103 ZJH 上下限总表（20261104 ZJH P3 评审第 4 条：缺值另计）
    facts.nRecipeResults = static_cast<int>(vision::flowResultExposes(strStation, pView->flow()).size());   // 20261103 ZJH 开放的配方结果（按草稿流程数）
    m_vecSteps = inspectSteps(pView->flow(), pView->briefs(), pView->haveRun(), facts);   // 20261103 ZJH 六步
    m_pStepBar->setSteps(m_vecSteps);                                                // 20261103 ZJH 步骤条
    if (m_pRunPage) m_pRunPage->setSteps(m_vecSteps);                                // 20261103 ZJH 运行步骤页的检查单
    syncStepBarCurrent();                                                            // 20261103 ZJH 当前步（选中的工具可能改了类型 / 被删了）
}

// 20261103 ZJH S1b：步骤条当前步——步骤页开着亮那一步，否则亮选中工具所属的那一步（不属于任何一步 / 没选 = 不亮）
void RunWindow::syncStepBarCurrent() {
    if (!m_pStepBar) return;                                     // 20261103 ZJH 没有步骤条
    InspectStep eCur = InspectStep::Count;                       // 20261103 ZJH 缺省不亮
    if (m_pStepPageOn && m_pStepPageOn == m_pJudgePage) eCur = InspectStep::Judge;          // 20261103 ZJH 判定步骤页
    else if (m_pStepPageOn && m_pStepPageOn == m_pOutputPage) eCur = InspectStep::Output;   // 20261103 ZJH 输出步骤页
    else if (m_pStepPageOn && m_pStepPageOn == m_pRunPage) eCur = InspectStep::Run;         // 20261103 ZJH 运行步骤页
    else if (m_pFlowEditor) eCur = inspectStepOfType(m_pFlowEditor->nodeTypeOf(m_pFlowEditor->currentNode()));   // 20261103 ZJH 选中工具的类型归哪一步
    m_pStepBar->setCurrentStep(eCur);                            // 20261103 ZJH 摆上
}

// 20261103 ZJH S1b：中间那一格换成这个步骤页（调机态工作台的检测排法才行）；进判定页 = 按当前工位重建上下限总表（原「切到上下限页签」那一条）
bool RunWindow::showStepPage(QWidget* pPage) {
    if (!pPage || AppMode::instance().mode() != AppMode::Mode::Setup || !m_bInspectionLayout || setupCoverPage()) return false;   // 20261103 ZJH 摆不出来
    // 20261104 ZJH P1 评审第 8 条：要换页——先让工作区里正在输入的框交值（写进方案、进撤销栈），再摆；交值引起的重算、摆放都在换页之前做完
    if (m_pStepPageOn != pPage) commitBenchInput();
    // 20261104 ZJH 交值可能把排法换掉（极少：方案被换）——再核一次还摆不摆得出来
    if (AppMode::instance().mode() != AppMode::Mode::Setup || !m_bInspectionLayout || setupCoverPage()) return false;
    const bool bEnter = (m_pStepPageOn != pPage);   // 20261103 ZJH 是不是刚进这一页（已经在这一页 = 不重摆、不重建，同原来页签再点一下）
    m_pStepPageOn = pPage;                          // 20261103 ZJH 记下
    syncSideStepNote();                             // 20261104 ZJH P2b：右栏上块写「这一步没有工具参数」
    if (bEnter) placeTemplateCell();                // 20261103 ZJH 那一格换成它（工作区 / 模板页 / 图集带摘下藏起）
    if (bEnter && pPage == m_pJudgePage) refreshLimitSheet();   // 20261103 ZJH 进判定步骤页：按当前工位重建（Q17 评审 A-3：不认显示事件）
    syncStepBarCurrent();                           // 20261103 ZJH 步骤条亮这一步
    return true;                                    // 20261103 ZJH 摆上了
}

// 20261104 ZJH P1 评审第 8 条：换步骤页之前先让工作区（含就地模板页）里正在输入的框交值（见头文件）
void RunWindow::commitBenchInput() {
    // 20261104 ZJH ① 工作区的行内数值框：按回车那一路交（与失焦同一个处理；框不在焦点上时失焦交不了，这一路照样交）
    if (ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr) pWs->commitNumberEdit();
    // 20261104 ZJH ② 别的输入框（路径框之类）：焦点还在工作区 / 模板页里就让它失焦交（交值可能删掉它：QPointer 看着）
    QPointer<QWidget> pFocus = QApplication::focusWidget();   // 20261104 ZJH 此刻拿着焦点的部件
    if (!pFocus) return;                                       // 20261104 ZJH 没有：不用交
    const bool bInBench = (m_pFlowWorkspace && m_pFlowWorkspace->isAncestorOf(pFocus))
                          || (m_pTemplatePage && m_pTemplatePage->isAncestorOf(pFocus));   // 20261104 ZJH 在工作区 / 模板页里
    if (bInBench) pFocus->clearFocus();                        // 20261104 ZJH 失焦：输入框按自己的规则交值（QLineEdit 发 editingFinished）
}

// 20261103 ZJH S1b：中间那一格换回工作区 / 模板页（本来就没摆步骤页 = 不动）
void RunWindow::leaveStepPage() {
    if (!m_pStepPageOn) return;   // 20261103 ZJH 没摆步骤页
    m_pStepPageOn = nullptr;      // 20261103 ZJH 不在步骤页上
    syncSideStepNote();           // 20261104 ZJH P2b：右栏上块回当前工具的参数
    placeTemplateCell();          // 20261103 ZJH 那一格换回工作区（就地做模板时是模板页；选中图像源时下面摆图集带）
    syncStepBarCurrent();         // 20261103 ZJH 步骤条亮选中工具所属的那一步
}

// 20261104 ZJH P2b（P2a 留的小项，原型 paramsHtml 里 S.page 那两句）：步骤页开着时右栏上块不讲当前工具——判定页说上下限在哪改，输出 / 运行页说没有工具参数；关了回参数面板
void RunWindow::syncSideStepNote() {
    if (!m_pSideColumn) return;   // 20261104 ZJH 没接编辑器 / 没有右栏
    QString strNote;              // 20261104 ZJH 那一句（空 = 没开步骤页）
    // 20261104 ZJH 合并 ui-field-layout：对位三栏（装配排法接了六步页）——右栏上块不讲工具参数（对位的参数在六步页 / 节点工作区；原 showSourceParams(false)，
    // P1 会话 P2a 起右栏上块一直是参数面板，改用步骤页那一句的口子；同 P1 会话合并里的写法）
    if (!m_bInspectionLayout && m_pAsmWizard && m_pAsmRail) strNote = tr("对位工位的参数在中间的六步页里改。");
    // 20261104 ZJH P3d：判定页按某个判定工具开的——右栏上块照旧是这个工具的参数（判定 / 专家 / 显示三组），不写那一句
    else if (m_pStepPageOn && m_pStepPageOn == m_pJudgePage && !m_strJudgeTool.isEmpty()) strNote.clear();
    else if (m_pStepPageOn && m_pStepPageOn == m_pJudgePage) strNote = tr("判定这一页没有工具参数。上下限在中间的表里改；每个工具自己的判定限在它的参数里「判定」那一组。");
    else if (m_pStepPageOn) strNote = tr("这一步没有工具参数。");   // 20261104 ZJH 输出 / 运行
    m_pSideColumn->setStepNote(strNote);   // 20261104 ZJH 交右栏（没变不动）
}

// 20261104 ZJH P3d：摆判定页（strTool = 按哪个判定工具开的，空 = 步骤条 / 「设上下限…」进的；口径见头文件）
bool RunWindow::showJudgePage(const QString& strTool) {
    if (!m_pJudgePage) return false;          // 20261104 ZJH 没接编辑器：没有判定页
    m_strJudgeTool = strTool;                 // 20261104 ZJH 记下按谁开的
    if (strTool.isEmpty()) m_bJudgeToolWs = false;   // 20261104 ZJH 步骤条进的：工作区那一态作废
    m_pJudgePage->setTool(strTool);           // 20261104 ZJH 标题条露 / 藏「工具页」
    // 20261104 ZJH 这个工具的项排前、加粗（空 = 原顺序）。P3 评审第 8 条（裁定）：步骤条 / 「设上下限…」进的、此刻选中的是判定类工具
    //（计算 / 数据历史：选中它们进的是它们的工作区，不开这一页）——判定页里照样把它的项排前、加粗
    QString strFocus = strTool;   // 20261104 ZJH 突出谁
    if (strFocus.isEmpty() && m_pFlowEditor) {   // 20261104 ZJH 不是按某个判定工具开的
        const QString strSel = m_pFlowEditor->currentNode();   // 20261104 ZJH 此刻选中的工具
        if (!strSel.isEmpty() && inspectStepOfType(m_pFlowEditor->nodeTypeOf(strSel)) == InspectStep::Judge) strFocus = strSel;   // 20261104 ZJH 判定类：突出它
    }
    if (m_pLimitSheet) m_pLimitSheet->setFocusNode(strFocus);   // 20261104 ZJH 交总表
    const bool bOk = showStepPage(m_pJudgePage);   // 20261104 ZJH 那一格换成判定页（刚进页按当前工位重建总表、画图）
    syncSideStepNote();                       // 20261104 ZJH 已经在判定页上时 showStepPage 不重写右栏：按新的开法再写一次
    return bOk;                               // 20261104 ZJH 摆上了没有
}

// 20261104 ZJH P3d：编辑区选中 / 点了一个工具（口径见头文件）
void RunWindow::followToolSelection(const QString& strNode) {
    if (strNode.isEmpty()) {   // 20261104 ZJH 选中清空（点画布空白、换工位）
        // 20261104 ZJH 判定页正按某个判定工具开着：没有「这个工具」了——改成步骤条进的样子（页不换）
        if (m_pStepPageOn && m_pStepPageOn == m_pJudgePage && !m_strJudgeTool.isEmpty()) showJudgePage(QString());
        return;                // 20261103 ZJH 别的不动（点空白不换那一格）
    }
    // 20261104 ZJH P3 评审第 8 条（裁定）：只有「判定」类型（Judge）开判定页——计算 / 数据历史虽同归「判定」那一步，选中它们进它们的工作区（卡片在那里），
    // 判定页里照样能看到它们的项（步骤条进判定页时它们排前，见 showJudgePage）
    const bool bJudgeTool = m_pJudgePage && m_pFlowEditor && m_pFlowEditor->nodeTypeOf(strNode) == QLatin1String("Judge");
    if (!bJudgeTool) {         // 20261104 ZJH 别的工具：换回工作区（原 S1b 那一条）
        const bool bHadBack = m_bJudgeToolWs;   // 20261104 ZJH 判定工具的工作区开着（左上「‹ 判定」要收）
        m_strJudgeTool.clear();                 // 20261104 ZJH 不再按判定工具开
        m_bJudgeToolWs = false;                 // 20261104 ZJH 工作区那一态作废
        leaveStepPage();                        // 20261103 ZJH 中间那一格换回工作区（本来就是工作区 = 不动）
        if (bHadBack) placeTemplateCell();      // 20261104 ZJH 本来就是工作区时 leaveStepPage 不摆：补一次，左上「‹ 判定」收起
        return;
    }
    if (strNode != m_strJudgeTool) m_bJudgeToolWs = false;   // 20261104 ZJH 换了判定工具：先看判定页
    m_strJudgeTool = strNode;                                // 20261104 ZJH 记下（摆不出来时也记：回检测排法后点它照样认）
    if (m_bJudgeToolWs) {      // 20261104 ZJH 人点过这个判定工具的「工具页」：留在工作区
        leaveStepPage();       // 20261104 ZJH 那一格是工作区（本来就是 = 不动）
        return;
    }
    if (!showJudgePage(strNode)) leaveStepPage();   // 20261104 ZJH 开判定页；摆不出来（装配排法、生产态、子页盖着）照旧换回工作区
}

// 20261104 ZJH P3d：判定页的图（口径见头文件）
void RunWindow::refreshJudgeView() {
    if (!m_pJudgePage) return;                              // 20261104 ZJH 没有判定页
    const QString strStation = currentStation();            // 20261104 ZJH 总表按左栏这个工位建，图也按它
    RecordView rv;                                          // 20261104 ZJH 要画的那一条
    QString strFrom;                                        // 20261104 ZJH 叠加来自哪一次
    // 20261104 ZJH 同 latestCheckItems 的取法：工具流程摆着试跑 → 试跑；否则产线最近一条；再否则试跑
    const std::shared_ptr<const vision::DisplayPack> pTrial = m_pFlowEditor ? m_pFlowEditor->trialDisplay(strStation) : nullptr;   // 20261104 ZJH 试跑那一份
    const auto itLine = m_mapLatest.constFind(strStation);  // 20261104 ZJH 产线最近一条
    const bool bLine = itLine != m_mapLatest.constEnd() && itLine->pDisplay;   // 20261104 ZJH 有产线那一条
    if (pTrial && (m_pFlowEditor->briefsFromTrial(strStation) || !bLine)) {   // 20261104 ZJH 认试跑
        rv.strStation = strStation;                         // 20261104 ZJH 工位
        rv.pDisplay = pTrial;                               // 20261104 ZJH 试跑的叠加
        strFrom = tr("叠加：最近一次试跑");                  // 20261104 ZJH 说清
    } else if (bLine) {                                     // 20261104 ZJH 认产线那一条
        rv = itLine.value();                                // 20261104 ZJH 整条（带帧就用它的帧：叠加与图同源）
        strFrom = rv.pFrame ? tr("产线最近一件的图与叠加") : tr("叠加：产线最近一件");   // 20261104 ZJH 说清
    } else {                                                // 20261104 ZJH 都没有
        strFrom = tr("还没跑过：先点「试跑一帧」（相机来源还没有调机图时，先点调机图条上的「用最新一帧」或「从文件打开…」）");   // 20261104 ZJH 说下一步（20261112 ZJH 评审建议 7：没有调机图时试跑一帧不跑，补上走得通的做法）
    }
    const bool bOwnFrame = rv.pFrame != nullptr;            // 20261104 ZJH 产线那一条自己带了帧（图不是调机图）
    // 20261104 ZJH 没带帧：用工具页预览条此刻那张（调机图；编辑器在这个工位时）
    if (!rv.pFrame && m_pFlowEditor && m_pFlowEditor->currentStation() == strStation) {
        rv.pFrame = m_pFlowEditor->previewFrame();          // 20261104 ZJH 预览条此刻的帧
        rv.bHasFrame = rv.pFrame != nullptr;                // 20261104 ZJH 有没有帧
    }
    QString strCaption = strFrom;                           // 20261104 ZJH 图上方那一行
    // 20261104 ZJH 图是调机图时前面写是哪张（与工具页钉图条同一句：「调机图：xxx.png」）
    auto* pStrip = qobject_cast<PreviewStrip*>(m_pFlowPreview);   // 20261104 ZJH 工具页预览条（钉图条的字在它那里）
    if (!bOwnFrame && pStrip && !pStrip->setupChipText().isEmpty()) strCaption = tr("%1 · %2").arg(pStrip->setupChipText(), strFrom);
    m_pJudgePage->showRecord(rv, strCaption);               // 20261104 ZJH 画（页藏着时视图只记下）
}

// 20261103 ZJH S1b：点了一步（步骤条 / 运行步骤页的「去这一步」）——判定 / 输出 / 运行摆步骤页；相机 / 定位 / 测量选中这一类第一个工具
//（标黄时是没过的那个）；还没有这类工具 = 工具库展开这一类、搜索框拿焦点
void RunWindow::onStepClicked(InspectStep step) {
    if (!m_pFlowEditor || AppMode::instance().mode() != AppMode::Mode::Setup || !m_bInspectionLayout || setupCoverPage()) return;   // 20261103 ZJH 只在调机态工作台的检测排法
    refreshStepBar();   // 20261103 ZJH 先按此刻的事实重算（去哪要按点的那一刻）
    if (step == InspectStep::Judge) { showJudgePage(QString()); return; }       // 20261103 ZJH 判定步骤页（20261104 ZJH P3d：步骤条进的样子——不按某个判定工具开）
    if (step == InspectStep::Output) { showStepPage(m_pOutputPage); return; }   // 20261103 ZJH 输出步骤页
    if (step == InspectStep::Run) { showStepPage(m_pRunPage); return; }         // 20261103 ZJH 运行步骤页
    const int nIndex = static_cast<int>(step);                                  // 20261103 ZJH 下标
    if (nIndex < 0 || nIndex >= m_vecSteps.size()) return;                      // 20261103 ZJH 哨兵 / 越界：不做
    const InspectStepInfo info = m_vecSteps.at(nIndex);                         // 20261103 ZJH 这一步此刻的样子（拷贝：下面选中会重算）
    const CellBatch batch(this);   // 20261104 ZJH P1 评审第 8 条：换回工作区 + 选中这一类工具合成一次摆放
    leaveStepPage();   // 20261103 ZJH 换回工作区（选中的就是要去的那个时没有选中信号，这里先换）
    if (info.eGo == InspectStepGo::Tool && !info.strTool.isEmpty()) {           // 20261103 ZJH 有这类工具
        m_pFlowEditor->focusNode(m_pFlowEditor->currentStation(), info.strTool);   // 20261103 ZJH 编辑区选中它（选中变了会回来刷右栏、模板就地、图集带）
        syncStepBarCurrent();                                                   // 20261103 ZJH 选中没变时也亮这一步
        return;                                                                 // 20261103 ZJH 去了
    }
    // 20261103 ZJH 还没有这类工具：工具库只展开这一类、搜索框拿焦点；顶栏说一句怎么加
    if (auto* pBox = qobject_cast<ToolBox*>(m_pFlowToolBox)) pBox->focusCategories(inspectStepCategories(step));   // 20261103 ZJH 展开那一类
    if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar)) {                // 20261103 ZJH 顶栏提示区
        pBar->setHint(step == InspectStep::Camera ? tr("还没有图像源：在左下工具库「采集」里双击「图像源」加进来")
                                                  : tr("还没有%1工具：在左下工具库里双击一个加进来（接在选中的工具后面）").arg(inspectStepName(step)), false);   // 20261103 ZJH 说怎么加
    }
    if (m_pStepBar) m_pStepBar->setCurrentStep(step);   // 20261103 ZJH 步骤条先亮这一步（加了工具、选中它之后跟着选中走）
}

// 20260930 ZJH 调机界面改版 P1b：见头文件。编辑区此刻已经装好了 strStation，这里只让本窗口其余部分跟上
void RunWindow::onEditorStationSwitched(const QString& strStation) {
    // 编辑区只在调机态露面；生产态不会有人在它的下拉里换工位——真来了也不跟（生产态左栏是操作员自己点的）
    if (AppMode::instance().mode() != AppMode::Mode::Setup) return;
    // 空串或本来就是这个工位：没什么可跟的（也挡住任何形式的回声）
    if (strStation.isEmpty() || strStation == m_pRail->currentStation()) return;
    // 先记账：编辑区已经在新工位上了。onStationSelected 开头的 syncFlowEditorStation 拿它与左栏比，
    // 相同就一声不吭；不先记的话它会判成「换了工位」再 openStation 一次（草稿干净时还会清掉撤销栈）
    m_strFlowStation = strStation;
    m_pRail->selectStation(strStation);   // 程序化选中，不回发 stationSelected（RailBar 的约定，同点网格格子那条路）
    // 左栏没跟过去（锁定期间 selectStation 什么都不做，或方案里没有这一行）：别拿一个没选中的工位去刷右边，保持原样
    if (m_pRail->currentStation() != strStation) return;
    onStationSelected(strStation);   // 与左栏点行同一份切工位逻辑：网格选中、缓存回放（判定块）、检查项、总表…
    // 五步的状态按工位算（节点数、检查项有没有设上下限），onStationSelected 不管这件事——它原先只在生产态左栏点行时跑
    refreshSetupFacts();
    refreshSetupPanel();   // 右栏提示语里带五步的状态，一起重排；第 ④ 步的总表也按新工位重建
    // 真换了工位就替用户适配一次画布，与 applyPanels 里「只在真换过工位时适配」同一条规矩：
    // 编辑器的 loadStation 自己不适配（它把适配绑在 F 键与工具栏「适配」上），而常驻的编辑区里没人会想到按 F。
    // 同样延一轮事件循环——此刻画布可能还没按新流程重排完
    if (m_pFlowEditor && m_strFittedStation != strStation) {
        m_strFittedStation = strStation;  // 20261031 ZJH 记下已适配过这个工位
        QPointer<FlowEditController> pEd = m_pFlowEditor;  // 20261031 ZJH 弱指针防编辑器先没
        QTimer::singleShot(0, this, [pEd] { if (pEd) pEd->fitCanvas(); });  // 20261031 ZJH 下一拍适配画布
    }
}

// 20260922 ZJH 让调机态那块编辑区跟上当前工位。见头文件：**装载由 FlowEditController::openStation 做**
// （草稿仲裁全在那边），本窗口只决定要不要喊这一嗓子。
// 20260923 ZJH 见头文件。**只在调机态且真接管了编辑器时**才问编辑器——
// 无头/测试宿主没有接管，那时左栏仍然是唯一的选中来源
QString RunWindow::effectiveStation() const {
    // 20261031 ZJH 调机态且接管了编辑器：以编辑区当前工位为准
    if (m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup) {
        const QString str = m_pFlowEditor->currentStation();  // 20261031 ZJH 编辑区此刻的工位
        if (!str.isEmpty()) return str;                       // 20261031 ZJH 编辑区有工位就用它
    }
    return m_pRail ? m_pRail->currentStation() : QString();   // 20261031 ZJH 否则用左栏选中的工位
}

// 20261031 ZJH 此刻真正在操作的节点：调机态问画布，生产态问左栏
QString RunWindow::effectiveNode() const {
    if (m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup) {  // 20261031 ZJH 调机态且接管了编辑器
        return m_pFlowEditor->currentNode();   // 画布没选中就是空串，与左栏那一侧同口径
    }
    return m_pRail ? m_pRail->currentNode() : QString();                        // 20261031 ZJH 生产态问左栏
}

// 20261031 ZJH 让调机态编辑区跟上左栏的工位，或在方案换过后强制重读
void RunWindow::syncFlowEditorStation(bool bForce, const QString& strDropHint) {
    if (!m_pFlowEditor) return;  // 20261031 ZJH 没接编辑器
    // 20261006 ZJH 评审 m9：强制要求带的那句话记下来（生产态欠着时也要记住；新的强制要求覆盖旧的，空 = 换型那句）
    if (bForce) m_strFlowDropHint = strDropHint;
    // 20260922 ZJH 生产态早退：编辑区此刻不在屏上，喊了也白喊，还会平白弹出草稿三选一
    // 20260925 ZJH P1 复查 R1：早退可以，但**强制要求不能丢**——记下来，进调机态时兑现（理由见 m_bFlowReloadPending）
    // 20260922 ZJH 判据是纯函数（有单元用例）。同一个工位、没强制就一声不吭——
    // applyPanels 会被 applyRoleView（原 applyRoleLayout）调（挂 PermGuard::userChanged，每次登录/注销都触发），
    // 而 openStation 在草稿干净时会重载一次、顺手清掉整个撤销栈
    // 20260925 ZJH P1 复查 R1：外面再包一层「生产态 + 欠账」，判据同样是纯函数 decideFlowSync（有用例）
    const bool bSetup = (AppMode::instance().mode() == AppMode::Mode::Setup);
    const QString strStation = (bSetup && m_pRail) ? m_pRail->currentStation() : QString();  // 20261031 ZJH 只有调机态才看左栏工位
    const FlowSyncDecision d = decideFlowSync(bSetup, bForce, m_bFlowReloadPending, m_strFlowStation, strStation);  // 20261031 ZJH 按纯函数判这一次该做什么
    m_bFlowReloadPending = d.bPendingAfter;  // 20261031 ZJH 欠账标志按判定更新
    if (d.action == FlowSyncAction::None) return;  // 20261031 ZJH 不用动
    m_strFlowStation = strStation;                 // 20261031 ZJH 记下编辑区此刻的工位
    if (d.action == FlowSyncAction::ForceReload) {  // 20261031 ZJH 强制重读
        // 20260925 ZJH 方案换过之后**必须**重读，哪怕同一工位、哪怕草稿还脏——那份草稿属于旧方案。
        // openStation 在「同工位 + 草稿脏」时不重载，所以这里走专门的强制重载，并把"丢了一份草稿"说出来
        // 20261102 ZJH 评审 m9：说的话按这次强制重读的来由（工位整批重铺不是换型），用完清掉
        const QString strHint = m_strFlowDropHint.isEmpty() ? tr("编辑区里那份未应用的草稿属于换型前的配方，已作废，画布已按当前配方重读")
                                                            : m_strFlowDropHint;
        m_strFlowDropHint.clear();  // 20261031 ZJH 用完清掉
        if (m_pFlowEditor->reloadStationForNewSolution(strStation)) {  // 20261031 ZJH 真丢了草稿才说
            m_pFooter->showHint(strHint, 8000);                        // 20261031 ZJH 底栏说明草稿作废
        }
        syncTemplateEmbed();   // 20261106 ZJH 现场简化 P1a：编辑区换了工位，就地的模板页跟上（同下面）
        return;  // 20261031 ZJH 强制重读完
    }
    // 20260922 ZJH 不传节点名：本窗口的左栏也有节点选择，但"打开编辑器时顺便选中某个节点"
    // 是「编辑流程」那个入口的语义，换工位时不该顺手改用户在画布上的选中
    m_pFlowEditor->openStation(strStation);
    // 20261106 ZJH 现场简化 P1a（AlignSim 实测 11-05）：编辑区换工位时会静默选回同名工具（几个位置工位的定位节点都叫「Mark」），
    // 选中名没变就不发 selectedNodeChanged——就地的模板页还对着上一个工位的 Mark，点「训练」改错模板。换完工位这里对齐一次
    syncTemplateEmbed();
}

// 20260922 ZJH 见头文件。钳掉超过屏幕的那部分——代价是内容被挤或要滚动，
// 收益是"界面还能用、退出还点得到"，任何时候这个交换都划算
QSize RunWindow::minimumSizeHint() const {
    const QSize szWant = QMainWindow::minimumSizeHint();  // 20261031 ZJH 布局算出的最小尺寸
    // 20260922 ZJH 用**本窗口所在那块屏**的可用区（多屏时各屏分辨率可能不同），
    // 且要 availableGeometry 而不是 geometry——后者不扣任务栏，钳出来的窗口下沿会被任务栏盖住
    const QScreen* pScr = screen();
    return clampWindowMinimum(szWant, pScr ? pScr->availableGeometry().size() : QSize());  // 20261031 ZJH 钳到所在屏的可用区之内
}

// 20261029 ZJH P3 终审修 F1：见头文件。LayoutRequest 到这里时主布局已经重算过（QApplication 先交给布局再交给 event），
// 此刻读 minimumSizeHint 拿到的是新的布局最小值再钳过；Show 那一刻补一次（第一次露面的布局走 setVisible 里的 activate，不经事件）
bool RunWindow::event(QEvent* pEvent) {
    const bool bHandled = QMainWindow::event(pEvent);   // 20261029 ZJH 先照常处理
    // 20261029 ZJH 布局重算或露面之后：写回钳过的最小尺寸
    if (pEvent->type() == QEvent::LayoutRequest || pEvent->type() == QEvent::Show) applyWindowMinimum();
    return bHandled;   // 20261029 ZJH 交回基类的处理结果
}

// 20261031 ZJH 把钳过的最小尺寸写回窗口
void RunWindow::applyWindowMinimum() {
    const QSize szMin = minimumSizeHint();            // 20261029 ZJH 布局最小值，已按所在屏可用区钳过
    if (minimumSize() != szMin) setMinimumSize(szMin);   // 20261029 ZJH 变了才写（setMinimumSize 会再排一次布局）
}

// 20261031 ZJH 按当前模式与布局把所有面板摘下再摆回：调机态固定排法，生产态按角色的运行视图自由摆
void RunWindow::applyPanels() {
    // 20260914 ZJH 把部件按当前态 + 当前布局摆进那个 12 × 8 的网格。
    // 先把所有参与摆放的部件从布局里摘出来并藏起来，再按需要摆回去——**不 reparent**
    // （QGridLayout::removeWidget 只解除布局关系，父子关系不动），于是 m_pGrid 里那个带 GL 上下文的
    // 视图全程不会被重新挂父，设计 §3.4 那条"中央画面一个实例原地不动"在两态之间都成立
    // 20260930 ZJH 流程清单不在这张名单里：它住在 m_pFlowProps 页签里，对它 hide() 会让那一页变成空白（见头文件 m_pFlowPreview 上方那段）
    // 20261104 ZJH S2：如今住在工具流程区「列表」那一页里（叠放管它露藏），同理不进名单
    const QVector<QWidget*> vecAll = {m_pRail, m_pStationList, m_pNav, m_pGrid, m_pVerdict, m_pChecks,   // 20261024 ZJH P2-a3：工位列表只在调机态摆
                                      m_pStats, m_pProps, m_pSpcPanel, m_pSetupPanels,
                                      m_pAlarmPanel, m_pLogPanel, m_pHistoryPanel,   // 20260915 ZJH M3-T5 / M3-T4
                                      m_pFlowToolBox, m_pFlowCanvas,
                                      m_pFlowBar, m_pFlowProps,                    // 20260922 ZJH 窗口收敛：只在调机态摆
                                      m_pFlowToolFlow, m_pFlowWorkspace,           // 20261011 ZJH Q2b：检测工位调机态的两栏（预览条在工作区里，不单独摘）
                                      m_pAsmBoard, m_pAsmTrace,                     // 20261010 ZJH Q1-13：只在调机态 + 装配工位摆
                                      m_pTemplatePage,                              // 20261011 ZJH Q2c-T9：调机态第二页「模板制作」
                                      m_pAsmWizard, m_pAsmRail,                     // 20261011 ZJH Q2e-T6：调机态第三页「新建装配工位」；20261103 ZJH P5 六步页与左栏对位主干
                                      m_pPrecisionPage,                             // 20261012 ZJH Q6-T7：调机态第四页「精度体检」
                                      m_pUiDesigner,                                // 20261019 ZJH Q14a：调机态第 4 号子页「界面设计」
                                      m_pRecipePage,                                // 20261027 ZJH P2-h1：调机态第 5 号子页「配方管理」（漏了它，降成操作员后页还浮在生产画面上）
                                      m_devicePage.p,                               // 20261027 ZJH P2-h3：设备页（生产态摆放时也摘下）
                                      m_pAsmDashboard, m_pTplStatus,                // 20261011 ZJH Q3-T5：装配看板、模板状态（生产态按布局摆）
                                      m_pSideTabs,                                  // 20261022 ZJH 界面 P1-b：右栏页签（生产态按布局摆）
                                      m_pCpkPanel,                                  // 20261109 ZJH CPK 统计 P1：右栏页签「CPK」（进页签或单独摆）
                                      m_pSideColumn,                               // 20261103 ZJH S1a：调机态整页右栏（只在检测工位调机态摆）
                                      m_bStepPagesInTabs ? static_cast<QWidget*>(m_pImageSet) : nullptr,   // 20261103 ZJH S1a：图集带（挪进网格之后才归这里摘）
                                      m_pJudgePage, m_pOutputPage, m_pRunPage};      // 20261103 ZJH S1b：三个步骤页（调机态回来时按 m_pStepPageOn 再摆）
    // 20261022 ZJH 界面 P1-b：先把右栏页签里收着的面板交还中央区——下面的视图可能要单独摆它们（同一块面板同一时刻只在一处）；
    // 收哪几页在生产态摆到右栏页签时重新算
    if (m_pSideTabs) m_pSideTabs->releaseAll(m_pPanelHost);
    m_pFreePlacer->clear();   // 20261019 ZJH Q14a：自由摆放先放手（调机态网格接手；生产态下面重摆）
    for (QWidget* w : vecAll) {  // 20261031 ZJH 逐个部件
        if (!w) continue;        // 20261031 ZJH 没建的跳过
        m_pPanelGrid->removeWidget(w);  // 20261031 ZJH 从网格布局摘下，不换父
        w->hide();                      // 20261031 ZJH 藏起
    }
    m_bImageSetPlaced = false;   // 20261103 ZJH S1a：图集带摘了（调机态下面按选中再摆）
    setImageStripShown(false);   // 20261104 ZJH P3a：图下那一条也藏
    if (AppMode::instance().mode() != AppMode::Mode::Setup) {
        syncTemplateEmbed();    // 20261103 ZJH U4：去生产态——不再就地（现场改模板是自己那一套样子）
        closeAlignTemplate();   // 20261104 ZJH P5-2 对位就地的模板也收
        m_bAsmTplPlaced = false;
    }
    for (auto itB = m_mapBound.constBegin(); itB != m_mapBound.constEnd(); ++itB) {   // 20260915 ZJH M8-T3 第三刀：控件实例也先藏起（20261019 ZJH Q14a：实例不进网格，只藏）
        if (!dialogViewOfKey(itB.key()).isEmpty()) continue;   // 20261019 ZJH Q14d：对话框里的不藏（开着的对话框照常显示；调机态 / 换角色另由 closeViewDialogs 关）
        itB.value()->hide();   // 20261019 ZJH 藏起（主窗口与选项卡页的，下面重摆）
    }

    if (AppMode::instance().mode() == AppMode::Mode::Setup) {  // 20261031 ZJH 调机态：固定排法
        closeViewDialogs(false);   // 20261019 ZJH Q14d：进调机态——生产态开着的对话框全关（显示的是生产画面）
        applyViewBackdrop(m_pPanelHost, nullptr);   // 20261019 ZJH Q14e（R7）：调机态不画视图背景（同一个宿主摆网格）
        // 20260914 ZJH 调机态用**固定**排法，不吃用户那份布局（设计裁定）：
        // 「界面编辑」要定制的是**操作员那一屏**——工程师在调机态走的是五步固定流程，
        // 把导航条也做成可拖的只会让"第 ① 步在哪"这件事因机而异，那正好砸掉 D1「永远知道在哪」的前提
        // 20260914 ZJH M1-T6 实测修正：调机态左栏原来只摆导航条，工位/节点栏（m_pRail）被整个藏掉——
        // 而顶栏「模板设置」要的正是 m_pRail 此刻选中的节点，没选就提示"先在左栏点一个节点"，可左栏根本没有
        // 节点可点，那句话对着调机态的用户是自相矛盾。改成左栏上半导航、下半工位/节点栏：五步导航是固定流程
        // （不吃用户布局的裁定不变），节点栏是它第 ③ 步的入口之一，两者本就该同屏
        // 20260930 ZJH **调机界面改版（用户 09-30 在效果图上定的，取代下面 09-22 的 B 案）**：
        //   左栏 2 列：判定块（0–1 行）/ 五步导航（2–4 行）/ 工具目录（5–7 行）
        //   中央 7 列：编辑器顶栏（0 行）/ **图像**（1–4 行，就是预览条）/ 节点画布（5–7 行）
        //   右栏 3 列：属性页签「参数｜结果｜流程」通高（0–7 行）；②④ 步换成这一步的面板，同样通高
        // 第 0 行只放了编辑器顶栏（setFixedHeight(44)），QGridLayout 的行上限取「只占这一行的部件」的上限，
        // 于是这一行被锁在 44 px、其余 7 行平分剩下的高度——判定块跨 0–1 行 = 44 + 一行，与原先右上角那块一样大。
        // 旧元素的去留：底带拆掉；流程清单进右栏页签（四列表，左栏 2 列放不下「结果」「耗时」）；
        // 预览条从底带右 4 列挪成中央上半的大图——同一个实例只换格子，里面的原生 HALCON 窗口不换父。
        // 下面 09-22 那几段是 B 案的来由，留作查因；其中「底带」「m_pGrid 本尊」两处描述已不是现状
        //
        // 20260922 ZJH 窗口收敛第①步（用户 09-22 选定的 B 案）：中央 7 列上下分两段——
        // 上半流程画布，下半一条底带 = 流程清单（3 列）+ **实时画面**（4 列）。
        //
        // 底带右边那一格是 m_pGrid 本尊，不是新做的预览。这正是 removeWidget 不动父子关系换来的：
        // 同一个实例从"占满 7 列通高"改成"底带 4 列"，GL 上下文全程不重建，调机时照样看得见实时图。
        // 设计 §3.4 要守的"一个实例原地不动"在这个排法下仍然成立。
        //
        // 为什么清单横着放而不塞进左栏（用户 09-22 定的）：它是**四列表**（序号/节点/结果/耗时），
        // 左栏只有 2 列宽（整宽的六分之一），塞进去「结果」与「耗时」必然被挤掉，
        // 而调参时要盯的恰恰是耗时那一列。
        //
        // 行高：画布 5 行、底带 3 行（共 kLayoutRows=8）。画布是**横向**铺开的（节点一字排开），
        // 矮一点不伤；清单要露出五六行才够用
        constexpr int kBarRows    = kSetupBarRows;   // 编辑器顶栏（添加工具/试跑/应用/保存 + 提示区）；20261010 ZJH 数值提到文件作用域（placeSetupCenter 同用）
        // 20260930 ZJH 改版后的行数分配。三个数加起来必须是 kLayoutRows（下面 static_assert 把关）；
        // 想调比例（比如左栏 2/4/2、图像 5 行画布 2 行）只改这里
        constexpr int kVerdictRows = 2;   // 左栏：判定块（含第 0 行那 44 px）
        constexpr int kNavRows     = 3;   // 左栏：五步导航
        constexpr int kToolRows    = kLayoutRows - kVerdictRows - kNavRows;   // 左栏：工具目录（余下的行）
        constexpr int kImageRows   = kSetupImageRows;   // 中央：图像（预览条），顶栏下面；20261010 ZJH 同上
        constexpr int kCanvasRows  = kLayoutRows - kBarRows - kImageRows;     // 中央：节点画布（余下的行）
        static_assert(kToolRows > 0 && kCanvasRows > 0, "setup layout rows exceed kLayoutRows");   // 分配超出总行数：编译期就拦下

        if (m_pFlowCanvas) {  // 20261031 ZJH 接管了编辑器部件
            // ---- 接管了编辑器部件：09-30 改版布局（用户在效果图上定的）----
            // 左栏：判定块 / 五步导航 / **工具目录**。工位/节点栏（m_pRail）仍然让位（09-22 的理由不变：
            // 流程清单已经把"这个工位有哪些节点、跑得怎么样"说得更全，而左栏只有 2 列宽）。
            // 判定块从右上挪到左上：它与五步挨着，左栏从上到下读就是"现在合不合格 → 调到第几步 → 拿什么工具"
            // 20261011 ZJH Q2b：整套交给 placeSetupLayout——检测工位 MERLIC 两栏（工具流程 + 工具库 | 工作区 | 五步紧凑条 + 判定块 + 页签），
            // 装配工位照旧（判定块 / 五步 / 工具目录 | 顶栏 + 阶段板 + 工步追踪 | 页签）
            placeSetupLayout();
            // 20260922 ZJH 摆好再喊工位——openStation 里会 loadStation + rebuildScene，
            // 那一步要按最终尺寸算布局才不会把画布切掉（第①步的实机截图就是这么发现问题的）
            syncFlowEditorStation();
            // 20260922 ZJH 自动适配一次，**延一轮事件循环**——此刻 addWidget 刚做完，布局还没落定、
            // viewport 还是旧尺寸，而 fitAll 内部的 fitInView 完全按 viewport 算。
            // 第①步的实机截图就是这么发现问题的（画布右边两个节点被切在视野外），
            // 第②步换成编辑器自己那块画布后同样要补——它的 loadStation 不会自己适配
            // （编辑器把 fitAll 绑在 F 键与工具栏「适配」上，让用户自己按；
            //   而在这块常驻的编辑区里，用户不会想到去按 F）。
            // 只在**真换过工位**时适配：否则每次登录/换态都把用户自己缩放平移过的视角重置掉
            if (m_pFlowEditor && m_strFlowStation != m_strFittedStation) {
                m_strFittedStation = m_strFlowStation;  // 20261031 ZJH 记下已适配过这个工位
                QPointer<FlowEditController> pEd = m_pFlowEditor;  // 20261031 ZJH 弱指针防编辑器先没
                QTimer::singleShot(0, this, [pEd] { if (pEd) pEd->fitCanvas(); });  // 20261031 ZJH 下一拍适配画布
            }
            return;  // 20261031 ZJH 调机态摆完
        }

        // ---- 没接管（无头 / 测试宿主）：退回老排法，实时画面占满中央 ----
        m_pPanelGrid->addWidget(m_pNav,        0, 0, kLayoutRows / 2, 2);
        m_pPanelGrid->addWidget(m_pRail,       kLayoutRows / 2, 0, kLayoutRows - kLayoutRows / 2, 2);  // 20261031 ZJH 左栏下半：工位节点栏
        m_pPanelGrid->addWidget(m_pGrid,       0, 2, kLayoutRows, 7);  // 20261031 ZJH 中央：工位画面网格
        m_pPanelGrid->addWidget(m_pVerdict,    0, 9, 2, 3);            // 20261031 ZJH 右上：判定块
        m_pPanelGrid->addWidget(m_pSetupPanels, 2, 9, kLayoutRows - 2, 3);  // 20261031 ZJH 右下：调机步骤面板
        // 20261031 ZJH 显示这几块
        for (QWidget* w : {static_cast<QWidget*>(m_pNav), static_cast<QWidget*>(m_pRail), static_cast<QWidget*>(m_pGrid),
                           static_cast<QWidget*>(m_pVerdict), m_pSetupPanels}) {
            w->show();  // 20261031 ZJH 开头摘下时藏过，这里重新露出
        }
        return;         // 20261031 ZJH 老排法摆完
    }

    // ---- 生产态：按用户那份布局摆 ----
    // 20261011 ZJH Q3-T6 现场改模板：模板制作页（精简态）盖住第 0–8 列（网格与左栏所在），第 9 列起的面板照常摆、照常刷新
    const bool bInPlace = !m_strTplInPlace.isEmpty() && m_pTemplatePage;   // 20261011 ZJH 现场改模板开着（模板页在下面与别的控件一起自由摆）
    // 20261019 ZJH Q14a（设计 R13）：按当前角色的运行视图自由摆放——逐个 setGeometry（不进网格：子部件的最小尺寸不再往上顶窗口），
    // 先后 = Z 顺序（后面的在上），中央区改尺寸时 FreePlacer 按比例重算
    const UiView& view = m_uiDoc.runViewFor(PermGuard::instance().role());
    m_strRunView = view.strId;   // 20261019 ZJH 记下此刻上屏的视图
    const int nCoverW = view.sz.width() * kInPlaceTemplateCols / kLayoutCols;   // 20261019 ZJH 模板制作页盖住的设计宽度（左 9 / 12）
    QVector<FreePlacer::Item> vecItems;   // 20261019 ZJH 要摆的部件（按先后）
    // 20261019 ZJH 评审 A-M8：模板制作页也按设计矩形自由摆（左 9 / 12 通高、垫在最下面）——原来放进网格，而网格别的列都空着，
    // QGridLayout 对空列不加间距，模板页右边缘比右栏控件的左边缘多出约 5 px、被它们盖住
    if (bInPlace) vecItems << FreePlacer::Item{m_pTemplatePage.data(), QRect(0, 0, nCoverW, view.sz.height())};
    for (const UiWidget& w : view.vecWidgets) {   // 20261019 ZJH 运行视图的每个控件（先后 = Z 顺序）
        if (bInPlace && w.rc.x() < nCoverW) continue;   // 20261011 ZJH Q3-T6 被模板制作页盖住的不摆（左边缘落在盖住的范围里，同旧口径）
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261019 ZJH 种类规格
        if (!pSpec) continue;   // 本版不认识的种类：跳过，不因为一条陌生记录就把整屏摆坏
        QWidget* pW = pSpec->bSingleton ? panelWidget(w.strKind) : boundWidget(view.strId, w);   // 20261019 ZJH 内建面板是那一个实例；实例按需建
        if (!pW) continue;   // 20261019 ZJH 建不出来（种类认得但缺部件）：跳过
        if (pW == m_pSideTabs) {   // 20261022 ZJH 界面 P1-b：右栏页签——收下这个视图没单独摆的模板 / 历史 / 报警
            QVector<SideTabsPanel::Page> vecPages;   // 20261022 ZJH 要收的页（先后固定：模板、历史、报警）
            for (const QString& strPage : uiSideTabsPages(view)) vecPages << SideTabsPanel::Page{strPage, panelWidget(strPage), panelTitle(strPage)};  // 20261031 ZJH 收这个视图没单独摆的面板做页
            m_pSideTabs->adopt(vecPages);   // 20261022 ZJH 换父进页签（之前 releaseAll 已交还过一次）
        }
        vecItems << FreePlacer::Item{pW, w.rc};   // 20261019 ZJH 要摆的部件与它的设计矩形
    }
    m_pFreePlacer->place(vecItems, view.sz);   // 20261019 ZJH 摆上、显示、按先后 raise
    applyViewBackdrop(m_pPanelHost, &view);   // 20261019 ZJH Q14e（R7）：运行视图的背景色与背景图（最底下一层）
    refreshTabPages();   // 20261019 ZJH Q14d（R6 / R9）：选项卡视图按此刻的角色交页、页里摆控件
    closeViewDialogs(true);   // 20261019 ZJH Q14d（R9）：换了角色——新角色不能访问的对话框关掉
    m_mapPatrolBlock.clear();   // 20261019 ZJH Q14b 评审 A-S1：回生产态（调机里可能改了触发方式 / 相机）——巡不巡得了重算
    // 20261019 ZJH Q14c：开放项重新找——回生产态（调机里可能改了开放项、锁定、节点）、换型、换文档都经过这里（评审 B-G5：只留这一处清，另两处冗余删了）
    m_mapExposeBinding.clear();
    registerTrends();   // 20261019 ZJH Q14e（R5）：按此刻的函数图重登趋势缓存（开放项刚重新找过）
    // 20261019 ZJH 上屏的实例补喂各工位最近一件（藏着时不喂，见 feedBound——评审 A-M12；新建的实例也靠这一下拿到最近一件）
    for (auto it = m_mapLatest.constBegin(); it != m_mapLatest.constEnd(); ++it) feedBound(it.key(), mainTileView(it.key(), it.value()));   // 20261026 ZJH P2-e2 评审 I3：多相机工位同第一格那一份
    refreshLineWidgets();   // 20261019 ZJH Q14b（设计 R8）：新建 / 换上屏的系统控件与动态按钮先按此刻的产线状态配一次
    refreshTrendPlots();   // 20261019 ZJH Q14e：趋势图按缓存画一次（换上屏的不等下一件）
}

// 20261031 ZJH 接上主从链路桥：链路、从机产线、件号对齐、全线判定都接到横栏，复位对齐按钮接回调
void RunWindow::setLinkBridge(LinkBridge* pBridge, std::function<void()> fnRealign, std::function<quint64()> fnMissed) {
    m_fnMissed = std::move(fnMissed);  // 20261031 ZJH 存下取漏件累计的函数
    if (!pBridge) return;   // 没有桥（测试/headless 宿主）：横栏保持隐藏
    // 20260914 ZJH 不在这里 setActive(true)：横栏由第一条链路状态到达时自动显示（LinkStatusStrip::setLinkState）。
    // 主从有没有配在这一刻未必知道——autoStart 关着时装配还没发生，而用户之后手点「启动」才装配出主从
    // 20260914 ZJH 三条信号都已在主线程（桥内部 QueuedConnection 投递过），这里直连即可
    connect(pBridge, &LinkBridge::linkStateChanged, m_pLinkStrip, &LinkStatusStrip::setLinkState);
    // 20261018 ZJH Q13f-T5（设计 R9）：那头从机的产线状态接在链路状态后面（桥已在主线程发出，直连即可）
    connect(pBridge, &LinkBridge::slaveLineChanged, m_pLinkStrip, &LinkStatusStrip::setSlaveLine);
    // 20261031 ZJH 件号对齐变化：横栏更新，并同步底栏提示
    connect(pBridge, &LinkBridge::partAlignChanged, this, [this](const QString& strStation, bool bAligned, const QString& strWhy) {
        m_pLinkStrip->setPartAligned(strStation, bAligned, strWhy);  // 20261031 ZJH 横栏标出这个工位对齐与否
        // 20260914 ZJH 件号错位同时打到底栏提示：横栏在屏幕最下方，操作员的视线通常在判定块与画面上。
        // 底栏 0 ms = 不自动消失，与横幅同一生命周期——错位不修，这句话就一直在
        if (!bAligned) m_pFooter->showHint(partMisalignedText(strStation, strWhy), 0);
        else if (!m_pLinkStrip->anyMisaligned()) m_pFooter->showHint(tr("件号已复位对齐"), 5000);  // 20261031 ZJH 全部恢复对齐才说已复位
    });
    // 20260914 ZJH 全线判定（架构线文档 §3 Q2）：桥已在主线程发出，直连即可
    connect(pBridge, &LinkBridge::verdictReady, m_pLinkStrip, &LinkStatusStrip::setLineVerdict);
    // 20261031 ZJH 横栏「复位对齐」被点：发复位并告知在等从机确认
    connect(m_pLinkStrip, &LinkStatusStrip::realignClicked, this, [this, fnRealign] {
        if (fnRealign) fnRealign();  // 20261031 ZJH 组合根给了就发复位
        // 20260914 ZJH 按下去只是把"复位"这条消息塞进链路的待发队列（架构线文档：不阻塞）。真正的
        // "恢复"由 partAlignChanged(bAligned=true) 回来时才熄横幅——不在这里主动熄：那等于把"我打算做"
        // 当成"已经发生"，从机若没收到，屏幕上就会显示一个没发生的恢复
        m_pFooter->showHint(tr("已发出复位对齐，等待从机确认…"), 5000);
    });
}

// 20261019 ZJH 收整份画面文档（见头文件，R3 / R13）
void RunWindow::setUiDoc(const UiDoc& doc) {
    m_uiDocSource = doc;   // 20261104 ZJH P4：记下原样（方案重铺时从它重新适配）
    m_uiDoc = adaptUiDocToSolution(doc, solutionHasAssembly());   // 20261011 ZJH Q3-T5：没被人改过的出厂随方案换（不落盘；20261019 ZJH Q14a 搬到画面文档上）
    dropBoundWidgets();   // 20260915 ZJH M8-T3 第三刀：文档换了，控件实例的绑定可能变了，整批重建
    applyRoleView();   // 20261019 ZJH 按当前角色挑运行视图上屏
}

// 20261019 ZJH 按 PermGuard 当前角色挑运行视图上屏（见头文件）
void RunWindow::applyRoleView() {
    // 20260915 ZJH M8-T3：登录/注销那一刻换屏——工程师登入是为了看更多（统计 / SPC / 参数 / 日志），注销后回到操作员那张干净屏。
    // 20261019 ZJH Q14a：每种角色指定一个运行视图（R3），applyPanels 按此刻的角色挑。**不再整批重建控件实例**：
    // 实例按「视图/控件」编号缓存，两个视图的实例互不相撞，换回来还是原来那个（单工位画面里的 HALCON 窗口不用重开）
    applyPanels();
}

// 20261019 ZJH 控件实例按需建、按「视图/控件」缓存（见头文件）
QWidget* RunWindow::boundWidget(const QString& strViewId, const UiWidget& wd) {
    return boundWidgetIn(QString(), strViewId, wd, m_pPanelHost);   // 20261019 ZJH Q14d：主窗口——键照旧「视图/控件」、以中央区为父
}

// 20261019 ZJH Q14d（设计 R8）：实例按「宿主前缀 | 视图/控件」缓存（主窗口前缀空；选项卡页「tab:<选项卡键>」；对话框「dlg:<视图>#<序号>」），以宿主为父新建
QWidget* RunWindow::boundWidgetIn(const QString& strPrefix, const QString& strViewId, const UiWidget& wd, QWidget* pHost) {
    const QString strKey = (strPrefix.isEmpty() ? QString() : strPrefix + QLatin1Char('|')) + strViewId + QLatin1Char('/') + wd.strId;   // 20261019 ZJH Q14a：「视图/控件」——两个视图里同号的实例是两个部件
    if (QWidget* w = m_mapBound.value(strKey, nullptr)) return w;   // 20261019 ZJH 已建过：直接用
    const QString& strKind = wd.strKind;   // 20261019 ZJH 种类
    // 20261019 ZJH Q14g（R3）：控件拿的是按此刻用户文字语言套过译文的属性（没有译文的照源文字；i18n 键不给控件）
    const QVariantMap mapP = uiTranslatedProps(strKind, wd.mapProps, m_strUiLang);
    // 20261019 ZJH Q14a：一律以中央区为父新建——生产态不进网格，没有 addWidget 替它换父（原来以窗口为父、靠 addWidget 换父；
    // 单工位画面里是原生 HALCON 窗口，第一次显示之前父已定好，之后不再换）
    QWidget* w = nullptr;
    if (strKind == QLatin1String(PanelId::kNumeric)) {  // 20261031 ZJH 数值面板
        auto* pPanel = new NumericPanel(pHost);   // 20261019 ZJH 数值面板
        pPanel->configure(mapP);   // 20261019 ZJH 属性键与旧 config 同名（station / source / label）
        w = pPanel;                // 20261031 ZJH 交出去
    } else if (strKind == QLatin1String(PanelId::kIndicator)) {  // 20261031 ZJH 指示灯
        auto* pPanel = new IndicatorPanel(pHost);   // 20261019 ZJH 正常 / 异常灯
        pPanel->configure(mapP);   // 20261019 ZJH 属性键与旧 config 同名（station / source / label）
        w = pPanel;                // 20261031 ZJH 交出去
    } else if (strKind == QLatin1String(PanelId::kButton)) {  // 20261031 ZJH 按钮
        auto* pPanel = new ButtonPanel(pHost);   // 20261019 ZJH 按钮
        pPanel->configure(mapP);   // 20261019 ZJH 属性键 action / label / station（Q14b：金标巡检的工位）
        // 20261019 ZJH Q14b：排队连接——动作里可能开登录框 / 弹框（嵌套事件循环），其间换人、换型会删掉这颗按钮；
        // 排到事件循环里再做，按钮自己的 clicked 已经返回，删了也不会回到已删的部件里
        connect(pPanel, &ButtonPanel::actionRequested, this, &RunWindow::onBoundAction, Qt::QueuedConnection);
        w = pPanel;  // 20261031 ZJH 交出去
    } else if (strKind == QLatin1String(PanelId::kView)) {  // 20261031 ZJH 单工位画面
        // 20260915 ZJH 单工位画面 = 一个 StationTile（与网格里那一格同款），绑死一个工位；喂法同独立弹窗
        const QString strStation = mapP.value(QStringLiteral("station")).toString();   // 20261019 ZJH 绑的工位
        auto* pTile = new StationTile(strStation, pHost);   // 20261019 ZJH 单工位画面（里面是原生 HALCON 窗口）
        QString strTrigger;  // 20261031 ZJH 格子顶部条的触发说明
        if (const vision::StationDef* pDef = m_solution.station(strStation)) strTrigger = triggerModeText(pDef->trigger);  // 20261031 ZJH 方案里有这个工位就取触发方式文字
        pTile->setHeader(strTrigger);                   // 20261031 ZJH 顶部条显示触发方式
        m_mapBoundStation.insert(strKey, strStation);   // 20261019 ZJH 记下它绑的工位（feedBound 按工位喂）
        w = pTile;                 // 20261031 ZJH 交出去
    } else if (strKind == QLatin1String("label")) {   // 20261019 ZJH Q14a：标签
        auto* pLabel = new LabelWidget(pHost);   // 20261019 ZJH 标签
        pLabel->configure(mapP);   // 20261019 ZJH 按属性配
        w = pLabel;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("rect")) {    // 20261019 ZJH Q14a：矩形
        auto* pRect = new RectWidget(pHost);   // 20261019 ZJH 矩形
        pRect->configure(mapP);   // 20261019 ZJH 按属性配
        w = pRect;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("runControl")) {   // 20261019 ZJH Q14b：执行控制
        auto* pRun = new RunControlWidget(pHost);   // 20261019 ZJH 两颗圆按钮
        pRun->configure(mapP);   // 20261019 ZJH 排列 / 显示运行一次 / 背景色
        // 20261019 ZJH 排队连接（同按钮：命令没做成会弹框，弹框期间这颗控件可能被删）
        // 20261019 ZJH 启动 / 停止 / 复位（同顶栏）；评审 A-I1：先核点的那一刻看到的命令与此刻一致
        connect(pRun, &RunControlWidget::runClicked, this, &RunWindow::onRunControlClicked, Qt::QueuedConnection);
        connect(pRun, &RunControlWidget::singleClicked, this, &RunWindow::requestSingleRun, Qt::QueuedConnection);   // 20261019 ZJH 运行一次（同运行态菜单）
        w = pRun;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("lineState")) {   // 20261019 ZJH Q14b：执行状态
        auto* pState = new LineStateWidget(pHost);   // 20261019 ZJH 圆角字块
        pState->configure(mapP);   // 20261019 ZJH 两套字与底色、字体、对齐
        w = pState;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("takeOver")) {   // 20261019 ZJH Q14b：接管开关
        auto* pTake = new TakeOverWidget(pHost);   // 20261019 ZJH 拨动开关
        pTake->configure(mapP);   // 20261019 ZJH 开 / 关底色、句柄色
        connect(pTake, &TakeOverWidget::toggleRequested, this, &RunWindow::onTakeOverToggled, Qt::QueuedConnection);   // 20261019 ZJH 接管要过能力闸（可能开登录框）
        w = pTake;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("paramSpin")) {   // 20261019 ZJH Q14c：数字调整框
        auto* pSpin = new ParamSpinWidget(pHost);   // 20261019 ZJH 调整框
        pSpin->configure(mapP);   // 20261019 ZJH 开放项、小数位、字号、颜色
        // 20261019 ZJH 排队连接（同按钮：写之前要过能力闸，可能开登录框，其间这个控件可能被删）
        connect(pSpin, &ParamSpinWidget::valueEdited, this, &RunWindow::onExposeEdited, Qt::QueuedConnection);
        w = pSpin;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("paramCheck")) {   // 20261019 ZJH Q14c：复选框
        auto* pCheck = new ParamCheckWidget(pHost);   // 20261019 ZJH 复选框
        pCheck->configure(mapP);   // 20261019 ZJH 开放项、文字、字号、颜色
        connect(pCheck, &ParamCheckWidget::valueEdited, this, &RunWindow::onExposeEdited, Qt::QueuedConnection);   // 20261019 ZJH 排队连接（同上）
        w = pCheck;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("paramSlider")) {   // 20261019 ZJH Q14f：滑动条
        auto* pSlider = new ParamSliderWidget(pHost);   // 20261019 ZJH 滑动条
        pSlider->configure(mapP);   // 20261019 ZJH 开放项、颜色
        connect(pSlider, &ParamSliderWidget::valueEdited, this, &RunWindow::onExposeEdited, Qt::QueuedConnection);   // 20261019 ZJH 排队连接（同 Q14c）
        w = pSlider;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("paramRadio")) {   // 20261019 ZJH Q14f：单选按钮组
        auto* pRadio = new ParamRadioWidget(pHost);   // 20261019 ZJH 单选组
        pRadio->configure(mapP);   // 20261019 ZJH 开放项、值清单、字号、颜色、行高
        connect(pRadio, &ParamRadioWidget::valueEdited, this, &RunWindow::onExposeEdited, Qt::QueuedConnection);   // 20261019 ZJH 排队连接
        w = pRadio;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("paramText")) {   // 20261019 ZJH Q14f：文本框
        auto* pText = new ParamTextWidget(pHost);   // 20261019 ZJH 文本框
        pText->configure(mapP);   // 20261019 ZJH 开放项、小数位、字号、颜色
        connect(pText, &ParamTextWidget::valueEdited, this, &RunWindow::onExposeEdited, Qt::QueuedConnection);   // 20261019 ZJH 排队连接（交的是打的字：onExposeEdited 按参数类型换，换不了拒并说）
        w = pText;   // 20261019 ZJH 交出去
    } else if (strKind == QLatin1String("paramCombo")) {   // 20261019 ZJH Q14c：组合框
        auto* pCombo = new ParamComboWidget(pHost);   // 20261019 ZJH 组合框
        pCombo->configure(mapP);   // 20261019 ZJH 开放项、值清单、只读、字号
        connect(pCombo, &ParamComboWidget::valueEdited, this, &RunWindow::onExposeEdited, Qt::QueuedConnection);   // 20261019 ZJH 排队连接（同上）
        w = pCombo;   // 20261019 ZJH 交出去
    }
    if (!w && strKind == QLatin1String("dialogButton")) {   // 20261019 ZJH Q14d（R5）：对话框按钮
        auto* pDlgBtn = new DialogButtonWidget(pHost);   // 20261019 ZJH 按钮
        pDlgBtn->configure(mapP);   // 20261019 ZJH 文字、目标视图、模态、颜色
        // 20261019 ZJH 排队连接：点了之后它所在的对话框可能被关、按钮跟着拆；按键找回按钮（找不到就算了）
        connect(pDlgBtn, &DialogButtonWidget::clicked, this, [this, strKey] { onDialogButton(strKey); }, Qt::QueuedConnection);
        w = pDlgBtn;   // 20261019 ZJH 交出去
    }
    if (!w && strKind == QLatin1String("tabView")) {   // 20261019 ZJH Q14d（R6）：选项卡视图
        auto* pTab = new TabViewWidget(pHost);   // 20261019 ZJH 页签条 + 页面堆
        pTab->configure(mapP);   // 20261019 ZJH 选定的视图、字号、活动色
        if (!strPrefix.startsWith(QLatin1String("tab:"))) {   // 20261019 ZJH 不在选项卡页里：登记，页由 refreshTabPages 按角色交
            m_mapTabs.insert(strKey, TabHost{pTab, strViewId, {}});   // 20261019 ZJH 记下它所在的视图（页里不放自己）
            // 20261019 ZJH 评审 A-I1：切页——那一页藏着时单工位画面没喂（feedBound 跳过藏着的），切到时补喂最近一件
            connect(pTab, &TabViewWidget::currentPageChanged, this, [this, strKey](const QString& strPage) {
                feedLatestUnder(QStringLiteral("tab:") + strKey + QLatin1Char('|') + strPage + QLatin1Char('/'));   // 20261019 ZJH 那一页的实例键开头
                refreshTrendPlots();   // 20261019 ZJH Q14e 评审 A-I3：那一页的「最近 N 件」藏着时没画，切到时按缓存画（停线时也看得到历史）
            });
        } else {   // 20261019 ZJH 页里的选项卡视图不展开（只一层，R6）
            pTab->setToolTip(tr("选项卡页里的选项卡视图不展开（只一层）"));   // 20261019 ZJH 悬停说为什么是空的
        }
        w = pTab;   // 20261019 ZJH 交出去
    }
    if (!w && strKind == QLatin1String("table")) {   // 20261019 ZJH Q14e（R2）：表格
        auto* pTable = new TableWidget(pHost);   // 20261019 ZJH 表格
        pTable->configure(mapP);   // 20261019 ZJH 行列、单元格、样式（值在喂 / 刷时现算）
        w = pTable;   // 20261019 ZJH 交出去
    }
    if (!w && strKind == QLatin1String("functionPlot")) {   // 20261019 ZJH Q14e（R3）：函数图
        auto* pPlot = new FunctionPlotWidget(pHost);   // 20261019 ZJH 函数图
        pPlot->configure(mapP);   // 20261019 ZJH 曲线、来源、量程、边界、标签
        w = pPlot;   // 20261019 ZJH 交出去
    }
    if (!w && strKind == QLatin1String("languageSelect")) {   // 20261019 ZJH Q14g（R6）：语言选择
        auto* pLang = new LanguageSelectWidget(pHost);   // 20261019 ZJH 下拉
        pLang->configure(mapP);   // 20261019 ZJH 字号、颜色
        pLang->setCurrentLanguage(m_strUiLang);   // 20261019 ZJH 当前项 = 此刻的用户文字语言
        // 20261019 ZJH 排队连接：换语言会整批重建实例（这个下拉自己也删），在它自己的信号里同步删会回到已删的部件里
        connect(pLang, &LanguageSelectWidget::languageChosen, this, &RunWindow::setUiLanguage, Qt::QueuedConnection);
        w = pLang;   // 20261019 ZJH 交出去
    }
    if (!w && strKind == QLatin1String("pictureBox")) {   // 20261019 ZJH Q14e（R6）：图片框
        auto* pPic = new PictureBoxWidget(pHost);   // 20261019 ZJH 图片框
        pPic->configure(mapP, foundation::Paths::recipes());   // 20261019 ZJH 图（相对 recipes 根）、缩放方式
        w = pPic;   // 20261019 ZJH 交出去
    }
    if (!w) return nullptr;   // 本版不认识的种类：跳过
    w->hide();                      // 20261031 ZJH 建好先藏，摆放时才显示
    m_mapBound.insert(strKey, w);   // 20261019 ZJH 按「视图/控件」缓存
    // 20260915 ZJH 建出来先把缓存里最近一条喂上，不等下一件——20261019 ZJH 评审 A-M12：改由 applyPanels 摆完之后统一补喂
    // （原来每建一个就把全部实例喂一遍：N 个实例 N² 次渲染；此刻它还藏着，按新规矩也喂不进去）
    return w;
}

// 20261031 ZJH 把某工位的一条记录喂给生产画面上的绑定控件实例，可只喂指定宿主里的
void RunWindow::feedBound(const QString& strStation, const RecordView& v, const QString& strHead) {
    const QString strTabHead = QStringLiteral("tab:") + strHead;   // 20261019 ZJH Q14d：那个宿主里选项卡页的实例键开头
    for (auto it = m_mapBound.constBegin(); it != m_mapBound.constEnd(); ++it) {  // 20261031 ZJH 逐个实例
        if (!strHead.isEmpty() && !it.key().startsWith(strHead) && !it.key().startsWith(strTabHead)) continue;   // 20261019 ZJH Q14d 评审 A-I1：只喂指定宿主里的（不白渲主窗口的 HALCON 画面）
        if (auto* pTable = qobject_cast<TableWidget*>(it.value())) { refreshTable(pTable); continue; }   // 20261019 ZJH Q14e：表格按各格连的项现算（没变不重画）
        if (auto* pPlot = qobject_cast<FunctionPlotWidget*>(it.value())) {   // 20261019 ZJH Q14e：函数图
            if (pPlot->source() == FunctionPlotWidget::Source::Values) refreshPlotValues(pPlot);   // 20261019 ZJH 「本件的多个值」随最近一件（「最近 N 件」走全速记录与合并重画）
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pNum = qobject_cast<NumericPanel*>(it.value())) { pNum->feed(v); continue; }     // 20261031 ZJH 数值面板按记录取值
        if (auto* pInd = qobject_cast<IndicatorPanel*>(it.value())) {   // 20261019 ZJH 正常 / 异常灯
            if (pInd->exposeName().isEmpty()) { pInd->feed(v); continue; }   // 20261019 ZJH 没连开放项：按工位 / 结果键（原样）
            const ExposeBinding b = exposeBindingFor(pInd->exposeName());   // 20261019 ZJH Q14c：连了开放项
            // 20261019 ZJH 连的是这个工位的开放结果：按这一件显示（参数在 refreshExposeWidgets 里刷）。评审 B-D4：灯不连文字、从机的结果不喂（与刷新同一个判据）
            if (b.bFound && b.item.eKind == vision::ExposeKind::Result && b.item.strStation == strStation && b.strBlock.isEmpty()
                && exposeFitsKind(QStringLiteral("indicator"), exposeEntryOf(b))) showExposeResult(pInd, b, &v);   // 20261019 ZJH 续行：灯能连才喂
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pLabel = qobject_cast<LabelWidget*>(it.value())) {   // 20261019 ZJH Q14c：标签
            if (pLabel->exposeName().isEmpty()) continue;   // 20261019 ZJH 静态文字：不喂
            const ExposeBinding b = exposeBindingFor(pLabel->exposeName());   // 20261019 ZJH 连到的项
            if (b.bFound && b.item.eKind == vision::ExposeKind::Result && b.item.strStation == strStation && b.strBlock.isEmpty()) showExposeResult(pLabel, b, &v);   // 20261019 ZJH 同上
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pTile = qobject_cast<StationTile*>(it.value())) {  // 20261031 ZJH 单工位画面
            if (m_mapBoundStation.value(it.key()) != strStation) continue;  // 20261031 ZJH 绑的不是这个工位：跳过
            if (!pTile->isVisibleTo(m_pPanelHost)) continue;   // 20261019 ZJH 评审 A-M12：别的视图里藏着的不白喂（HALCON 渲染不便宜）；换回来上屏时 applyPanels 补喂最近一件
            pTile->view()->showRecord(v);                      // 20261031 ZJH 画图与图元
            pTile->setVerdict(tileVerdict(v));                 // 20261031 ZJH 迷你判定块
            pTile->setPartNo(v.pFrame ? v.pFrame->nPartNo : v.nPartNo);   // 20261021 ZJH HC13-P3（评审 B-I3）：无帧记录（漏检 / 超时）用记录自带的件号
        }
    }
}

// 20261019 ZJH Q14e：一格连的开放项此刻的字与悬停（见头文件）
UiTableCellValue RunWindow::tableCellValue(const QString& strExpose, int nDecimals) {
    UiTableCellValue out;   // 20261019 ZJH 结果（字空 = 没有有效值）
    const ExposeBinding b = exposeBindingFor(strExpose);   // 20261019 ZJH 连到的项（缓存）
    const bool bParam = b.bFound && b.item.eKind == vision::ExposeKind::Param;   // 20261019 ZJH 是参数
    // 20261019 ZJH 评审 A-I1 / B-D2：参数的 strBlock 只说「改不了」（锁定 / 从机 / 没规格）——看照样看（同 Q14c 标签）；结果的 strBlock 才是到不了（从机工位）
    if (!b.bFound || (!bParam && !b.strBlock.isEmpty())) {   // 20261019 ZJH 找不到 / 结果到不了
        out.strTip = b.strBlock.isEmpty() ? tr("找不到开放项「%1」").arg(strExpose) : b.strBlock;   // 20261019 ZJH 说原因
        return out;   // 20261019 ZJH 没有值
    }
    if (bParam) {   // 20261019 ZJH 参数：方案里的值
        const QVariant v = exposeParamValue(m_solution, b);   // 20261019 ZJH 方案值（没写取缺省）
        if (v.isValid()) out.lstTexts << exposeParamText(b, v, nDecimals);   // 20261019 ZJH 评审 A-I1 / B-D3：选项型显示选项文字、带单位（同标签）
        out.strTip = tr("开放参数「%1」（%2 · %3）").arg(b.item.strName, b.item.strStation, b.item.strNode);   // 20261019 ZJH 来源
        return out;   // 20261019 ZJH 交回
    }
    const auto it = m_mapLatest.constFind(b.item.strStation);   // 20261019 ZJH 这个工位最近一件
    const RecordView* pRec = it != m_mapLatest.constEnd() ? &it.value() : nullptr;   // 20261019 ZJH 没跑过：空
    const vision::ExposedValue* pV = pRec ? exposedValueOf(pRec->vecExposed, b) : nullptr;   // 20261019 ZJH 这一件里的那一项（按节点 + 键认）
    const bool bMulti = pV && exposedValuesUsable(*pV);   // 20261019 ZJH 评审 A-I6：多值整串能用（首值转不了也算：转不了的那个显示「—」）
    if (pV && (bMulti || exposedValueUsable(*pV))) {   // 20261019 ZJH 有有效值
        if (!bMulti) out.lstTexts << exposeDisplayText(pV->value, b.item.eType, nDecimals, QString());   // 20261019 ZJH 一个值
        else for (const QVariant& x : pV->lstValues) out.lstTexts << (x.isValid() ? exposeDisplayText(x, b.item.eType, nDecimals, QString()) : QStringLiteral("—"));   // 20261019 ZJH 多值：每个（转不了的「—」，符号）
        out.strTip = tr("开放结果「%1」（%2 · %3）").arg(b.item.strName, b.item.strStation, b.item.strNode);   // 20261019 ZJH 来源
    } else if (pV) {  // 20261031 ZJH 这一件有这一项但值无效
        out.strTip = tr("「%1」这一件没有有效值：%2").arg(b.item.strName, exposedValueNote(pV->nFlags));   // 20261019 ZJH 有这一项但无效
    } else if (pRec) {  // 20261031 ZJH 这一件里没有这一项
        out.strTip = tr("「%1」这一件没有算（节点没跑到）").arg(b.item.strName);   // 20261019 ZJH 这一件里没有这一项
    } else {      // 20261031 ZJH 这个工位还没有记录
        out.strTip = tr("「%1」还没有结果：工位「%2」还没跑过").arg(b.item.strName, b.item.strStation);   // 20261019 ZJH 这个工位还没有记录
    }
    return out;   // 20261019 ZJH 交回
}

// 20261019 ZJH Q14e：表格每格现算（见头文件）
void RunWindow::refreshTable(TableWidget* pTable) {
    QHash<QPair<int, int>, UiTableCellValue> hashValues;   // 20261019 ZJH 连了开放项的格子 → 值
    for (const UiTableCell& c : pTable->cells()) {   // 20261019 ZJH 每个格子
        if (!c.strExpose.isEmpty()) hashValues.insert(qMakePair(c.nRow, c.nCol), tableCellValue(c.strExpose, pTable->decimals()));   // 20261019 ZJH 连了：现算
    }
    pTable->setShown(uiTableFill(pTable->rows(), pTable->cols(), pTable->vertical(), pTable->cells(), hashValues));   // 20261019 ZJH 纯函数排好交给控件（没变不重画）
}

// 20261019 ZJH Q14e：函数图「本件的多个值」（见头文件）
void RunWindow::refreshPlotValues(FunctionPlotWidget* pPlot) {
    QVector<QVector<double>> vecCurves(FunctionPlotWidget::kMaxCurves);   // 20261019 ZJH 4 条曲线
    QStringList lstNotes;   // 20261019 ZJH 评审 B-D7：画不了的曲线说原因（悬停）
    for (int i = 0; i < FunctionPlotWidget::kMaxCurves; ++i) {   // 20261019 ZJH 每条
        const QString strName = pPlot->curveExposes().at(i);   // 20261019 ZJH 连的开放项
        if (strName.isEmpty()) continue;   // 20261019 ZJH 没连
        const ExposeBinding b = exposeBindingFor(strName);   // 20261019 ZJH 连到的项
        const QString strWhy = plotCurveBlock(b, strName);   // 20261019 ZJH 连不了的原因（找不到 / 到不了 / 不是数值结果）
        if (!strWhy.isEmpty()) { lstNotes << tr("曲线 %1：%2").arg(i + 1).arg(strWhy); continue; }   // 20261019 ZJH 画不了：说
        const auto it = m_mapLatest.constFind(b.item.strStation);   // 20261019 ZJH 这个工位最近一件
        if (it == m_mapLatest.constEnd()) continue;   // 20261019 ZJH 没跑过
        const vision::ExposedValue* pV = exposedValueOf(it.value().vecExposed, b);   // 20261019 ZJH 这一件里的那一项
        if (pV && exposedValuesUsable(*pV)) {   // 20261019 ZJH 评审 A-I6：多值整串（首值转不了也算）
            for (const QVariant& x : pV->lstValues) vecCurves[i] << (x.isValid() ? x.toDouble() : std::nan(""));   // 20261019 ZJH 每个（转不了的断线）
        } else if (pV && exposedValueUsable(*pV)) {   // 20261019 ZJH 一个值：一个点
            vecCurves[i] << pV->value.toDouble();   // 20261019 ZJH 一个点
        }
    }
    pPlot->setSeries(vecCurves);   // 20261019 ZJH 交（没变不重画）
    pPlot->setNote(lstNotes.join(QLatin1Char('\n')));   // 20261019 ZJH 悬停（没有原因清空）
}

// 20261019 ZJH Q14e 评审 B-D7：函数图一条曲线连不了的原因（与设计页下拉同一个判据；空 = 能画）
QString RunWindow::plotCurveBlock(const ExposeBinding& b, const QString& strName) {
    if (!b.bFound) return b.strBlock.isEmpty() ? tr("找不到开放项「%1」").arg(strName) : b.strBlock;   // 20261019 ZJH 找不到
    if (!b.strBlock.isEmpty()) return b.strBlock;   // 20261019 ZJH 到不了（从机工位的结果）
    if (!exposeFitsKind(QStringLiteral("functionPlot"), exposeEntryOf(b))) return tr("「%1」不是数值结果：函数图画不了").arg(b.item.strName);   // 20261019 ZJH 参数 / 文字结果
    return QString();   // 20261019 ZJH 能画
}

// 20261019 ZJH Q14g：换用户文字语言（见头文件）
void RunWindow::setUiLanguage(const QString& strCode) {
    const QString strNew = i18n::normalized(strCode);   // 20261019 ZJH 认不出的回落缺省
    const QString strSaved = i18n::normalized(AppSettings::language());   // 20261019 ZJH 设置里存的（系统设置改过、还没重启时与此刻的不同）
    // 20261019 ZJH 评审 A-I2 / B-D5：此刻的与设置里的都已是这一种：不动（不记空审计、不重建）——只比此刻的会把「设置已改成 en、操作员选回中文」丢掉
    if (strNew == m_strUiLang && strNew == strSaved) return;
    const QString strOld = strNew != m_strUiLang ? m_strUiLang : strSaved;   // 20261019 ZJH 从什么换过来（界面文字没变时是设置里的）
    if (strNew != strSaved) AppSettings::setLanguage(strNew);   // 20261019 ZJH 写同一个设置（系统设置里的「界面语言」跟着变；程序文字下次启动按它装）
    foundation::Audit::record(QStringLiteral("界面/语言选择"), i18n::languageName(strOld), i18n::languageName(strNew));   // 20261019 ZJH 记审计（同系统设置改语言）
    if (strNew != m_strUiLang) {   // 20261019 ZJH 界面文字要换
        // 20261019 ZJH 评审 A-M3：拿焦点的编辑框先交（打了没交的值按名字排队交，不随重建静默丢掉；换语言不换文档，按名字认得上）
        QWidget* pFocus = QApplication::focusWidget();   // 20261019 ZJH 此刻的焦点
        if (pFocus && pFocus->window() == this) pFocus->clearFocus();   // 20261028 ZJH P2-h6：视图层在本窗口里（不再有视图对话框）   // 20261019 ZJH 主窗口 / 视图对话框里的：清焦点 = 交
        m_strUiLang = strNew;   // 20261019 ZJH 换
        dropBoundWidgets();   // 20261019 ZJH 实例整批重建（同换文档：建的时候套新语言的译文；开着的对话框关掉）
        applyRoleView();   // 20261019 ZJH 按当前角色重摆（页签名、对话框标题跟着新语言）
    }
    // 20261019 ZJH 底栏说一声：程序自己的文字（菜单、顶栏、对话框）要重启才换（P6-b）
    if (strNew != i18n::current()) footerHint(tr("界面文字已换成 %1；程序自己的文字下次启动换").arg(i18n::languageName(strNew)), 6000);
    else footerHint(tr("界面文字已换成 %1").arg(i18n::languageName(strNew)), 4000);  // 20261031 ZJH 文字都已换好
}

// 20261019 ZJH Q14e：趋势图按缓存重画（见头文件）
void RunWindow::refreshTrendPlots() {
    for (QWidget* w : std::as_const(m_mapBound)) {   // 20261019 ZJH 每个实例
        auto* pPlot = qobject_cast<FunctionPlotWidget*>(w);   // 20261019 ZJH 函数图
        if (!pPlot || pPlot->source() != FunctionPlotWidget::Source::History || !pPlot->isVisible()) continue;   // 20261019 ZJH 只画看得见的「最近 N 件」
        QVector<QVector<double>> vecCurves(FunctionPlotWidget::kMaxCurves);   // 20261019 ZJH 4 条曲线
        QStringList lstNotes;   // 20261019 ZJH 画不了的曲线说原因
        for (int i = 0; i < FunctionPlotWidget::kMaxCurves; ++i) {   // 20261019 ZJH 每条
            const QString strName = pPlot->curveExposes().at(i);   // 20261019 ZJH 连的开放项
            if (strName.isEmpty()) continue;   // 20261019 ZJH 没连
            const ExposeBinding b = exposeBindingFor(strName);   // 20261019 ZJH 连到的项
            const QString strWhy = plotCurveBlock(b, strName);   // 20261019 ZJH 评审 B-D7：连不了的原因（与「本件的多个值」同一个判据）
            if (!strWhy.isEmpty()) { lstNotes << tr("曲线 %1：%2").arg(i + 1).arg(strWhy); continue; }   // 20261019 ZJH 画不了：说
            const QVector<TrendPoint> vecPts = m_trends.series(b.item.strStation, b.item.strNode, b.item.strRef);   // 20261019 ZJH 缓存里的序列
            const int nFrom = std::max(0, static_cast<int>(vecPts.size()) - pPlot->count());   // 20261019 ZJH 只取这张图的 N 件（同一项别的图可能要得多）
            for (int k = nFrom; k < vecPts.size(); ++k) vecCurves[i] << (vecPts.at(k).bValid ? vecPts.at(k).dValue : std::nan(""));   // 20261019 ZJH 无效 = 断线
        }
        pPlot->setSeries(vecCurves);   // 20261019 ZJH 交（没变不重画）
        pPlot->setNote(lstNotes.join(QLatin1Char('\n')));   // 20261019 ZJH 悬停
    }
}

// 20261019 ZJH Q14e：登记要记的项（见头文件）
void RunWindow::registerTrends() {
    QVector<TrendReg> vecRegs;   // 20261019 ZJH 登记
    for (QWidget* w : std::as_const(m_mapBound)) {   // 20261019 ZJH 每个实例（藏着的也登：换上屏时已经有数据）
        auto* pPlot = qobject_cast<FunctionPlotWidget*>(w);   // 20261019 ZJH 函数图
        if (!pPlot || pPlot->source() != FunctionPlotWidget::Source::History) continue;   // 20261019 ZJH 只有「最近 N 件」要记
        for (const QString& strName : pPlot->curveExposes()) {   // 20261019 ZJH 每条曲线
            if (strName.isEmpty()) continue;   // 20261019 ZJH 没连
            const ExposeBinding b = exposeBindingFor(strName);   // 20261019 ZJH 连到的项
            if (!plotCurveBlock(b, strName).isEmpty()) continue;   // 20261019 ZJH 找不到 / 到不了 / 不是数值结果：不记（评审 B-D7：与画同一个判据）
            vecRegs << TrendReg{b.item.strStation, b.item.strNode, b.item.strRef, pPlot->count()};   // 20261019 ZJH 记它（同一项取最大 N）
        }
    }
    m_trends.setRegistrations(vecRegs);   // 20261019 ZJH 换登记（不再登记的丢）
}

// 20261019 ZJH Q14e：每件记录记进趋势缓存（见头文件）
void RunWindow::noteTrendRecord(const quartz::ui::RecordView& v) {
    if (v.strStation.isEmpty() || v.vecExposed.isEmpty()) return;   // 20261019 ZJH 没有开放值：不记
    // 20261019 ZJH 评审 A：件号取运行序号（显示出口缺省清掉帧、在途超限也不带帧，帧里的件号几乎总是 0）；只记值不囤记录
    const quint64 nPartNo = v.pFrame ? v.pFrame->nPartNo : v.nRunSeq;
    const bool bRecorded = m_trends.record(v.strStation, nPartNo, v.vecExposed);   // 20261019 ZJH 只记登记了的项（这个工位一项都没登记：没记）
    if (bRecorded && !m_pTrendTimer->isActive()) m_pTrendTimer->start();   // 20261019 ZJH 记了才排一次合并重画（排着就不重排：连续来件也按 100 ms 画）
}

// 20261019 ZJH Q14e：宿主底下的视图背景层（见头文件）
void RunWindow::applyViewBackdrop(QWidget* pHost, const UiView* pView) {
    auto* pBack = pHost->findChild<ViewBackdrop*>(QString(), Qt::FindDirectChildrenOnly);   // 20261019 ZJH 这个宿主的背景层（没有就建）
    if (!pView) {   // 20261019 ZJH 藏起（调机态）
        if (pBack) pBack->hide();   // 20261019 ZJH 有才藏
        return;   // 20261019 ZJH 完
    }
    if (!pBack) pBack = new ViewBackdrop(pHost);   // 20261019 ZJH 第一次：建（铺满、最底下）
    pBack->setBackground(pView->strBg, uiImagePath(pView->strBgImage, foundation::Paths::recipes()), pView->ptBgOffset, pView->sz);   // 20261019 ZJH 颜色、图、偏移、视图尺寸（都没有时自己藏起）
}

// 20261019 ZJH Q14d 评审 A-I1：各工位最近一件补喂一个宿主里的实例（见头文件）
void RunWindow::feedLatestUnder(const QString& strHead) {
    for (auto it = m_mapLatest.constBegin(); it != m_mapLatest.constEnd(); ++it) feedBound(it.key(), mainTileView(it.key(), it.value()), strHead);   // 20261019 ZJH 每个工位最近一件（20261026 ZJH P2-e2 评审 I3：多相机工位同第一格那一份）
}

// 20261031 ZJH 换文档或换语言前整批拆掉生产画面上的绑定控件实例，并关掉开着的视图层
void RunWindow::dropBoundWidgets() {
    closeViewDialogs(false);   // 20261019 ZJH Q14d：换文档——开着的对话框全关（窗口排到下一轮删，里面的实例跟着删）
    for (QWidget* w : m_mapBound) {  // 20261031 ZJH 逐个实例
        // 20261019 ZJH Q14c 评审 A-12：拆之前挡住信号——有焦点的调整框藏起来时失焦交值，排到换型 / 换文档之后会写进新配方的同名项
        w->blockSignals(true);
        w->hide();          // 20261019 ZJH Q14a：实例不进网格，不必摘（FreePlacer 拿的是 QPointer，删了自动跳过）
        w->deleteLater();   // 单工位画面里有 HALCON 窗口：藏起来后排到事件循环下一轮再销毁，不在布局回调里当场拆
    }
    m_mapBound.clear();  // 20261031 ZJH 实例表清空
    m_mapBoundStation.clear();  // 20261031 ZJH 单工位画面的工位表清空
    m_mapTabs.clear();   // 20261019 ZJH Q14d：选项卡视图的页（实例都拆了）
}

// 20261019 ZJH Q14d：把一个视图的控件摆进一个宿主（见头文件）
void RunWindow::placeViewInto(const QString& strPrefix, const UiView& view, FreePlacer* pPlacer, QWidget* pHost) {
    QVector<FreePlacer::Item> vecItems;   // 20261019 ZJH 要摆的部件（按先后 = Z 顺序）
    for (const UiWidget& w : view.vecWidgets) {   // 20261019 ZJH 视图里的每个控件
        const UiKindSpec* pSpec = uiKindSpec(w.strKind);   // 20261019 ZJH 种类规格
        if (!pSpec || pSpec->bSingleton) continue;   // 20261019 ZJH 认不出的、内建面板（只在主窗口，R7）：跳过
        QWidget* pW = boundWidgetIn(strPrefix, view.strId, w, pHost);   // 20261019 ZJH 这个宿主里的那一个实例（按需建）
        if (pW) vecItems << FreePlacer::Item{pW, w.rc};   // 20261019 ZJH 建得出来才摆
    }
    pPlacer->place(vecItems, view.sz);   // 20261019 ZJH 按宿主尺寸映射、显示、按先后 raise
    applyViewBackdrop(pHost, &view);   // 20261019 ZJH Q14e（R7）：这个视图的背景色与背景图（选项卡页、对话框各一层）
}

// 20261019 ZJH Q14d：各选项卡视图交页、摆页里的控件（见头文件）
void RunWindow::refreshTabPages() {
    const Role role = PermGuard::instance().role();   // 20261019 ZJH 此刻的角色
    const QStringList lstKeys = m_mapTabs.keys();   // 20261019 ZJH 先拷键（摆的时候不改这张表，防御）
    for (const QString& strKey : lstKeys) {   // 20261019 ZJH 每个登记的选项卡视图
        TabHost& th = m_mapTabs[strKey];   // 20261019 ZJH 它的页
        if (!th.pTab) continue;   // 20261019 ZJH 实例没了（拆的途中）
        QVector<QPair<QString, QString>> vecPages;   // 20261019 ZJH 页（编号、页签名 = 视图名）
        for (const QString& strId : uiTabViews(m_uiDoc, th.pTab->selectedViews(), role, th.strHostViewId)) vecPages << qMakePair(strId, uiViewName(*m_uiDoc.view(strId), m_strUiLang));   // 20261019 ZJH 按角色过滤（R6）；Q14g：页签名按用户文字语言
        const QString strPrefix = QStringLiteral("tab:") + strKey;   // 20261019 ZJH 页里实例的键前缀
        const QPointer<TabViewWidget> pTab = th.pTab;   // 20261019 ZJH 拷出来（下面摘实例会改这张表：Qt 6 QHash 删元素会挪别的元素，引用可能失效）
        if (pTab->setPages(vecPages)) {   // 20261019 ZJH 页变了：页宿主重建（旧宿主排到下一轮删，里面的实例跟着删）
            dropInstances(strPrefix);   // 20261019 ZJH 先摘表（不留指向要删部件的键）
            m_mapTabs[strKey].mapPlacers.clear();   // 20261019 ZJH 摆放器以旧宿主为父，跟着删（重新取引用）
        }
        for (const auto& pr : vecPages) {   // 20261019 ZJH 每页摆一遍（摆面板时实例都先藏了；新页第一次建实例）
            QWidget* pPage = pTab->pageHost(pr.first);   // 20261019 ZJH 页宿主
            const UiView* pView = m_uiDoc.view(pr.first);   // 20261019 ZJH 页的视图
            if (!pPage || !pView) continue;   // 20261019 ZJH 防御
            FreePlacer*& pPlacer = m_mapTabs[strKey].mapPlacers[pr.first];   // 20261019 ZJH 这一页的摆放器（每次重新取：页里摆控件不改这张表，防御）
            if (!pPlacer) pPlacer = new FreePlacer(pPage);   // 20261019 ZJH 第一次：以页宿主为父
            placeViewInto(strPrefix, *pView, pPlacer, pPage);   // 20261019 ZJH 摆进去
        }
    }
}

// 20261019 ZJH Q14d：按键前缀摘实例（见头文件）
void RunWindow::dropInstances(const QString& strPrefix) {
    const QString strHead = strPrefix + QLatin1Char('|');   // 20261019 ZJH 这个宿主里的实例键开头
    const QString strTabHead = QStringLiteral("tab:") + strHead;   // 20261019 ZJH 它们里面选项卡页的实例键开头
    for (auto it = m_mapBound.begin(); it != m_mapBound.end();) {   // 20261019 ZJH 逐个看
        if (it.key().startsWith(strHead) || it.key().startsWith(strTabHead)) {   // 20261019 ZJH 是这个宿主的（或它里面选项卡页的）
            m_mapBoundStation.remove(it.key());   // 20261019 ZJH 单工位画面的工位
            m_mapTabs.remove(it.key());   // 20261019 ZJH 选项卡视图的页
            it = m_mapBound.erase(it);   // 20261019 ZJH 摘下
        } else {    // 20261031 ZJH 不是这个宿主的
            ++it;   // 20261019 ZJH 下一个
        }
    }
}

// 20261019 ZJH Q14d：实例所在的对话框视图（见头文件）
QString RunWindow::dialogViewOfKey(const QString& strKey) {
    return dialogPrefixOfKey(strKey).mid(4).section(QLatin1Char('#'), 0, 0);   // 20261019 ZJH 「dlg:<视图>#<序号>」→ 视图（不在对话框里：空）
}

// 20261019 ZJH Q14d 评审 A-M2：实例所在对话框的键前缀（见头文件）
QString RunWindow::dialogPrefixOfKey(const QString& strKey) {
    QString str = strKey;   // 20261019 ZJH 去掉选项卡页的前缀（对话框里的选项卡页：tab:dlg:…）
    while (str.startsWith(QLatin1String("tab:"))) str = str.mid(4);   // 20261019 ZJH 剥掉
    if (!str.startsWith(QLatin1String("dlg:"))) return QString();   // 20261019 ZJH 不在对话框里
    return str.section(QLatin1Char('|'), 0, 0);   // 20261019 ZJH 「dlg:<视图>#<序号>|…」→「dlg:<视图>#<序号>」
}

// 20261019 ZJH Q14d：实例所在的视图对当前角色只读（见头文件）
bool RunWindow::readOnlyKey(const QString& strKey) const {
    const QString strViewId = strKey.section(QLatin1Char('|'), -1).section(QLatin1Char('/'), 0, 0);   // 20261019 ZJH 最后一段「视图/控件」的视图
    return uiViewAccess(m_uiDoc, strViewId, PermGuard::instance().role()) == UiAccess::Read;   // 20261019 ZJH 只读
}

// 20261019 ZJH Q14d：对话框按钮点了（见头文件）
void RunWindow::onDialogButton(const QString& strKey) {
    if (AppMode::instance().mode() == AppMode::Mode::Setup) return;   // 20261019 ZJH 评审 A-M2：排队期间切进了调机态——生产画面的对话框不开
    auto* pBtn = qobject_cast<DialogButtonWidget*>(m_mapBound.value(strKey, nullptr));   // 20261019 ZJH 按键找回按钮
    if (!pBtn) return;   // 20261019 ZJH 排队期间拆了（换了文档、关了它所在的对话框）
    const QString strHereDialog = dialogViewOfKey(strKey);   // 20261019 ZJH 按钮所在的对话框（空 = 主窗口 / 主窗口的选项卡）
    // 20261028 ZJH P2-h6 评审 6：按钮在一层里、那一层已经退掉了（排着删、实例还在表里）——它排队的点击一律不做
    if (const QString strHerePrefix = dialogPrefixOfKey(strKey); !strHerePrefix.isEmpty()) {
        bool bLive = false;  // 20261031 ZJH 那一层还在不在栈里
        for (const QPointer<ViewLayer>& p : m_vecLayers) bLive = bLive || (p && p->keyPrefix() == strHerePrefix);  // 20261031 ZJH 按键前缀在栈里找
        if (!bLive) return;  // 20261031 ZJH 那一层已退掉：排队的点击丢掉
    }
    const UiDialogTarget t = uiDialogTargetOf(m_uiDoc, pBtn->target(), PermGuard::instance().role(), !strHereDialog.isEmpty(), m_strUiLang);   // 20261019 ZJH 此刻能做什么（纯函数）
    if (!t.bEnabled) {   // 20261019 ZJH 不能点（排队期间换了角色）
        m_pFooter->showHint(t.strTip, 4000);   // 20261019 ZJH 底栏说为什么
        return;   // 20261019 ZJH 不做
    }
    if (t.bClose) {   // 20261019 ZJH 关它所在的对话框
        // 20261019 ZJH 评审 A-M2：是按钮所在的那一个才关——旧窗口关了排着删时，里面排队的点击不能关掉同一视图新开的那个
        // 20261027 ZJH P2-h6：按键前缀认层；退掉它（连同压在它上面的）
        const QString strPrefix = dialogPrefixOfKey(strKey);
        for (int i = 0; i < m_vecLayers.size(); ++i) {  // 20261031 ZJH 在栈里找按钮所在的那一层
            if (m_vecLayers[i] && m_vecLayers[i]->keyPrefix() == strPrefix) {  // 20261031 ZJH 键前缀对得上
                popViewLayersFrom(i, true);   // 20261028 ZJH 评审 2：人点的
                break;
            }
        }
        return;   // 20261019 ZJH 完
    }
    openViewDialog(t.strViewId);   // 20261019 ZJH 开（或退到它那一层）
}

// 20261019 ZJH Q14d：开一个视图的对话框（见头文件）
void RunWindow::openViewDialog(const QString& strViewId) {
    // 20261027 ZJH P2-h6：已在栈里——退到它那一层（压在它上面的退掉；同一视图只开一个，R5）
    for (int i = 0; i < m_vecLayers.size(); ++i) {
        if (m_vecLayers[i] && m_vecLayers[i]->viewId() == strViewId) {  // 20261031 ZJH 这个视图已开着
            popViewLayersFrom(i + 1);  // 20261031 ZJH 退掉压在它上面的层
            return;                    // 20261031 ZJH 不重开
        }
    }
    const UiView* pView = m_uiDoc.view(strViewId);   // 20261019 ZJH 要开的视图
    if (!pView) return;   // 20261019 ZJH 防御（纯函数已判过）
    // 20261027 ZJH P2-h6：主窗口里的一层（标题 = 视图名，Q14g：按用户文字语言；宿主按设计尺寸居中，放不下等比缩）
    auto* pLayer = new ViewLayer(strViewId, uiViewName(*pView, m_strUiLang), pView->sz, m_pViewStack);
    const QString strPrefix = QStringLiteral("dlg:%1#%2").arg(strViewId).arg(++m_nDialogSeq);   // 20261019 ZJH 这一层的实例键前缀（序号：关了又开不撞）
    pLayer->setKeyPrefix(strPrefix);   // 20261019 ZJH 评审 A-M2：记下（关闭按钮核对是不是自己所在的那一个）
    const QPointer<ViewLayer> pSelf(pLayer);  // 20261031 ZJH 弱指针，层删了自动为空
    connect(pLayer, &ViewLayer::backRequested, this, [this, pSelf] {   // 20261027 ZJH 「‹ 返回」：退掉这一层（连同压在它上面的）
        for (int i = 0; i < m_vecLayers.size(); ++i) {                 // 20261031 ZJH 在栈里找自己
            if (m_vecLayers[i] == pSelf) {    // 20261031 ZJH 找到这一层
                popViewLayersFrom(i, true);   // 20261028 ZJH 评审 2：人点的
                return;                       // 20261031 ZJH 退完
            }
        }
    });
    connect(pLayer, &QObject::destroyed, this, [this, strPrefix] { dropInstances(strPrefix); registerTrends(); });   // 20261019 ZJH 删了：摘掉它里面的实例（部件已跟着层删）
    m_pViewStack->addWidget(pLayer);                  // 20261031 ZJH 层放进中央的叠放部件
    m_vecLayers << pSelf;  // 20261031 ZJH 记进层栈
    auto* pPlacer = new FreePlacer(pLayer->host());   // 20261019 ZJH 以宿主为父的摆放器（改尺寸时按比例重算）
    placeViewInto(strPrefix, *pView, pPlacer, pLayer->host());   // 20261019 ZJH 摆控件（内建面板跳过，R7；第一次露面之前定父）
    refreshTabPages();   // 20261019 ZJH 层里的选项卡视图交页
    registerTrends();   // 20261019 ZJH Q14e：层里的函数图也登记趋势
    refreshLineWidgets();   // 20261019 ZJH 系统控件、按钮、开放项控件、对话框按钮的状态
    // 20261019 ZJH 评审 A-I1：露出之后才喂——藏着的单工位画面 feedBound 跳过；只喂这一层里的、趋势图按缓存画一次。
    // 20261028 ZJH 评审 3：都在 showCentral 里做（关系统设置页、退层露出下面那层也要补）
    showCentral();   // 20261027 ZJH 露出这一层（面板区藏起）
}

// 20261031 ZJH 从第 nIndex 层起把视图层全部退掉，人点的返回再挡一个双击间隔的鼠标
void RunWindow::popViewLayersFrom(int nIndex, bool bUserClick) {
    if (nIndex < 0) nIndex = 0;  // 20261031 ZJH 下标钳到不小于 0
    bool bPopped = false;   // 20261027 ZJH 真退掉了几层
    while (m_vecLayers.size() > nIndex) {  // 20261031 ZJH 从栈顶往下退到 nIndex
        const QPointer<ViewLayer> p = m_vecLayers.takeLast();  // 20261031 ZJH 取出栈顶
        if (!p) continue;                  // 20261031 ZJH 已经没了就跳过
        m_pViewStack->removeWidget(p);     // 20261031 ZJH 从叠放部件里摘下
        p->hide();          // 20261031 ZJH 藏起
        p->deleteLater();   // 20261027 ZJH 排到下一轮删（destroyed → 摘它里面的实例；它里面排队的点击按前缀核对，不会动到新开的）
        bPopped = true;     // 20261031 ZJH 记下真退了
    }
    if (!bPopped) return;   // 20261031 ZJH 一层都没退：不动画面
    showCentral();   // 20261027 ZJH 回到下面那层（补喂、重画趋势在里面）或生产画面
    if (bUserClick && !m_bSettingsOpen) {  // 20261031 ZJH 人点的且系统设置页没盖着
        // 20261028 ZJH 评审 2：人点的——新露出的那块挡一个双击间隔的鼠标：双击「‹ 返回」第二下不落到下面那层同位置的返回键、或生产画面同位置的启停钮上
        QWidget* pShown = m_pViewStack->isVisible() ? m_pViewStack->currentWidget() : m_pPanelHost;
        if (pShown) {                      // 20261031 ZJH 有露出的那块
            pShown->setAttribute(Qt::WA_TransparentForMouseEvents, true);  // 20261031 ZJH 暂时不收鼠标
            const QPointer<QWidget> pGuard(pShown);                        // 20261031 ZJH 弱指针防部件先删
            // 20261031 ZJH 一个双击间隔后恢复收鼠标
            QTimer::singleShot(QApplication::doubleClickInterval(), this, [pGuard] {
                if (pGuard) pGuard->setAttribute(Qt::WA_TransparentForMouseEvents, false);  // 20261031 ZJH 部件还在才恢复
            });
        }
    }
}

// 20261019 ZJH Q14d：关对话框（见头文件）
void RunWindow::closeViewDialogs(bool bOnlyInaccessible) {
    const Role role = PermGuard::instance().role();   // 20261019 ZJH 此刻的角色
    // 20261027 ZJH P2-h6：自底向上找第一层要关的（全关 = 第 0 层；只关不能访问的 = 第一个不能访问的），连同它上面的一起退掉
    for (int i = 0; i < m_vecLayers.size(); ++i) {
        if (!m_vecLayers[i]) continue;   // 20261019 ZJH 已经没了
        if (bOnlyInaccessible && uiViewAccess(m_uiDoc, m_vecLayers[i]->viewId(), role) != UiAccess::None) continue;   // 20261019 ZJH 这一层还能访问
        popViewLayersFrom(i);            // 20261031 ZJH 从这一层起退掉
        return;  // 20261031 ZJH 只退一次
    }
}

// 20261019 ZJH 绑定按钮的动作落地（Q14b：带上巡检工位；按钮经排队连接进来）
void RunWindow::onBoundAction(const QString& strActionKey, const QString& strStation) {
    BoundAction action;  // 20261031 ZJH 按键名解出的动作
    if (!actionFromKey(strActionKey, &action)) return;  // 20261031 ZJH 认不出的键：不做
    switch (action) {    // 20261031 ZJH 按动作分派
    case BoundAction::ToggleRun: onToggleRun(); break;  // 20261031 ZJH 启停产线，同顶栏按钮
    case BoundAction::NextFrame: onNextFrame(); break;  // 20261031 ZJH 单帧下一帧，同顶栏按钮
    case BoundAction::AckAlarms:                        // 20261031 ZJH 确认全部报警
        // 20261019 ZJH Q14b（设计 R7）：确认报警先过能力闸——三种角色现在都有、等于不拦；角色表以后可配时不用再改这里
        if (!PermGuard::instance().require(Capability::AckAlarm)) {
            m_pFooter->showHint(tr("当前用户不能确认报警：换一个有「确认报警」权限的用户登录"), 4000);   // 20261019 ZJH 登录框里取消了 / 登的人也没有
            break;   // 20261019 ZJH 不确认
        }
        if (m_pAlarmCenter) m_pFooter->showHint(tr("已确认 %1 条报警").arg(m_pAlarmCenter->ackAll()), 3000);  // 20261031 ZJH 确认全部并报确认了几条
        break;   // 20261019 ZJH 确认完了
    case BoundAction::GoldenPatrol: onBoundGoldenPatrol(strStation); break;   // 20261019 ZJH Q14b（设计 R6）：金标巡检
    }
}

// 20261019 ZJH Q14b：系统控件此刻要的状态（见头文件）
LineWidgetState RunWindow::lineWidgetState() const {
    if (!m_pLine) return lineWidgetStateWithoutLine();   // 20261019 ZJH 没给运行时（无头 / 测试宿主）：全灰、说清楚
    return lineWidgetStateOf(lineViewInput());   // 20261019 ZJH 与顶栏同一份事实、同一份规则
}

// 20261019 ZJH Q14b 评审 A-S1：这颗巡检按钮的工位在生产中巡不巡得了（见头文件）
QString RunWindow::patrolBlockOf(const QString& strStation) {
    const auto it = m_mapPatrolBlock.constFind(strStation);   // 20261019 ZJH 先看缓存
    if (it != m_mapPatrolBlock.constEnd()) return it.value();  // 20261019 ZJH 算过：直接用
    QString strWhy;   // 20261019 ZJH 巡不了的原因（空 = 能巡）
    if (PrecisionPageController* pCtl = m_pPrecisionPage ? m_pPrecisionPage->controller() : nullptr) pCtl->productionPatrolEntry(strStation, &strWhy);   // 20261019 ZJH 现取工位表判
    m_mapPatrolBlock.insert(strStation, strWhy);   // 20261019 ZJH 记下（方案重铺 / 摆面板 / 接体检页时清）
    return strWhy;   // 20261019 ZJH 交回
}

// 20261019 ZJH Q14b：一颗金标巡检按钮此刻的样子（见头文件）
ActionButtonState RunWindow::patrolButtonStateFor(const QString& strStation) {
    const PrecisionPageController* pCtl = m_pPrecisionPage ? m_pPrecisionPage->controller() : nullptr;   // 20261019 ZJH 体检控制器（组合根建的体检页里）
    const QString strBlock = pCtl ? patrolBlockOf(strStation) : QString();   // 20261019 ZJH 这颗按钮的工位巡不巡得了（没接体检页时不问）
    // 20261019 ZJH 纯判据（用例直接核）
    return patrolButtonOf(pCtl != nullptr, pCtl && pCtl->patrolRunning(), pCtl && pCtl->busy(), strBlock, lineRunning(), m_strLastPatrol);
}

// 20261019 ZJH Q14b：把产线此刻的状态交给系统控件与动态按钮（见头文件）
void RunWindow::refreshLineWidgets() {
    if (m_mapBound.isEmpty()) return;   // 20261019 ZJH 没有实例（1 秒心跳也会来）：不算
    refreshLineWidgetsFrom(lineWidgetState());   // 20261019 ZJH 此刻的状态
}

// 20261019 ZJH Q14b 评审 A-M3：拿算好的状态刷（见头文件）
void RunWindow::refreshLineWidgetsFrom(const LineWidgetState& stLine) {
    const Role role = PermGuard::instance().role();   // 20261019 ZJH Q14d：此刻的角色
    const QString strRoTip = tr("这个视图对「%1」只读").arg(roleDisplayName(role));   // 20261019 ZJH Q14d（R3）：只读视图里压灰的悬停
    LineWidgetState stRo = stLine;   // 20261019 ZJH Q14d：只读视图里的执行控制两颗、接管开关都灰（字与样子照旧）
    stRo.bRunEnabled = false;   // 20261019 ZJH 连续那颗灰
    stRo.strRunTip = strRoTip;   // 20261019 ZJH 说只读
    stRo.bSingleEnabled = false;   // 20261019 ZJH 单次那颗灰
    stRo.strSingleTip = strRoTip;   // 20261019 ZJH 说只读
    stRo.bTakeOverEnabled = false;   // 20261019 ZJH 接管开关灰
    stRo.strTakeOverTip = strRoTip;   // 20261019 ZJH 说只读
    for (auto itW = m_mapBound.constBegin(); itW != m_mapBound.constEnd(); ++itW) {   // 20261019 ZJH 每个实例（别的视图里藏着的也配：换上屏时就是对的；一样的控件自己不重画）
        QWidget* w = itW.value();   // 20261019 ZJH 实例
        const bool bRo = readOnlyKey(itW.key());   // 20261019 ZJH Q14d：它所在的视图对当前角色只读
        const LineWidgetState& stHere = bRo ? stRo : stLine;   // 20261019 ZJH 只读的用压灰那份
        if (auto* pRun = qobject_cast<RunControlWidget*>(w)) { pRun->setLineState(stHere); continue; }        // 20261019 ZJH 执行控制
        if (auto* pState = qobject_cast<LineStateWidget*>(w)) { pState->setLineState(stLine); continue; }     // 20261019 ZJH 执行状态（只看，不压）
        if (auto* pTake = qobject_cast<TakeOverWidget*>(w)) { pTake->setLineState(stHere); continue; }        // 20261019 ZJH 接管开关
        if (auto* pDlgBtn = qobject_cast<DialogButtonWidget*>(w)) {   // 20261019 ZJH Q14d：对话框按钮——按角色与它在不在对话框里（只读也能开：看）
            pDlgBtn->setTargetState(uiDialogTargetOf(m_uiDoc, pDlgBtn->target(), role, !dialogViewOfKey(itW.key()).isEmpty(), m_strUiLang));   // 20261019 ZJH 纯函数
            continue;   // 20261019 ZJH 下一个
        }
        auto* pBtn = qobject_cast<ButtonPanel*>(w);   // 20261019 ZJH 按钮：只有启停与金标巡检是动态的
        BoundAction a = BoundAction::NextFrame;   // 20261019 ZJH 按钮的动作（先给一个不动态的值：认出来才用它）
        if (!pBtn || !actionFromKey(pBtn->actionKey(), &a)) continue;   // 20261019 ZJH 不是按钮 / 动作认不出（保持灰）
        if (bRo && a != BoundAction::AckAlarms) {   // 20261019 ZJH Q14d（R3）：只读视图里启停 / 下一帧 / 金标巡检灰（确认报警不改设置，照常）
            pBtn->setActionState(ActionButtonState{false, a == BoundAction::ToggleRun ? stLine.strRunText : QString(), strRoTip, false});   // 20261019 ZJH 启停照样换字
            continue;   // 20261019 ZJH 下一个
        }
        // 20261019 ZJH 启停（R5）：字与可点同顶栏按钮（启动 / 停止 / 复位）
        if (a == BoundAction::ToggleRun) pBtn->setActionState(ActionButtonState{stLine.bRunEnabled, stLine.strRunText, stLine.strRunTip, false});
        else if (a == BoundAction::GoldenPatrol) pBtn->setActionState(patrolButtonStateFor(pBtn->station()));   // 20261019 ZJH 金标巡检（R6；逐颗按它的工位，评审 A-S1）
        else pBtn->setActionState(ActionButtonState{true, QString(), QString(), false});   // 20261019 ZJH Q14d：下一帧 / 确认报警照常可点（从只读回到读写时恢复）
    }
    refreshExposeWidgets();   // 20261019 ZJH Q14c：参数控件的可改跟着产线受控与否（同一轮刷）
}

// 20261019 ZJH Q14c：一个开放项名连到的项（见头文件）
ExposeBinding RunWindow::exposeBindingFor(const QString& strName) {
    const QString strKey = strName.trimmed().toCaseFolded();   // 20261019 ZJH 缓存键：名字不分大小写
    const auto it = m_mapExposeBinding.constFind(strKey);   // 20261019 ZJH 先看缓存
    if (it != m_mapExposeBinding.constEnd()) return it.value();   // 20261019 ZJH 找过：直接用
    const ExposeBinding b = exposeBindingOf(m_solution, m_registry, strName);   // 20261019 ZJH 解析全方案的开放项找
    m_mapExposeBinding.insert(strKey, b);   // 20261019 ZJH 记下（找不到也记：每件都来问）
    return b;   // 20261019 ZJH 交回
}

// 20261019 ZJH Q14c：连了开放结果的标签 / 灯按一件的记录显示（见头文件）
void RunWindow::showExposeResult(QWidget* pWidget, const ExposeBinding& b, const RecordView* pRec) {
    const vision::ExposedValue* pV = pRec ? exposedValueOf(pRec->vecExposed, b) : nullptr;   // 20261019 ZJH 这一件里的那一项（按节点 + 键认）
    const bool bUsable = pV && exposedValueUsable(*pV);   // 20261019 ZJH 有有效值
    QString strTip;   // 20261019 ZJH 悬停
    if (bUsable) strTip = tr("开放结果「%1」（%2 · %3）").arg(b.item.strName, b.item.strStation, b.item.strNode);   // 20261019 ZJH 有值：说来源
    else if (pV) strTip = tr("「%1」这一件没有有效值：%2").arg(b.item.strName, exposedValueNote(pV->nFlags));   // 20261019 ZJH 有这一项但无效：说标志（同配方参数和结果页）
    else if (pRec) strTip = tr("「%1」这一件没有算（节点没跑到）").arg(b.item.strName);   // 20261019 ZJH 这一件里没有这一项
    else strTip = tr("「%1」还没有结果：工位「%2」还没跑过").arg(b.item.strName, b.item.strStation);   // 20261019 ZJH 这个工位还没有记录
    if (auto* pLabel = qobject_cast<LabelWidget*>(pWidget)) {   // 20261019 ZJH 标签：值文字
        pLabel->setExposeText(bUsable ? exposeDisplayText(pV->value, pV->eType, pLabel->decimals(), QString()) : QStringLiteral("—"), strTip);   // 20261019 ZJH 没有有效值写「—」
    } else if (auto* pInd = qobject_cast<IndicatorPanel*>(pWidget)) {   // 20261019 ZJH 灯：真 / 非 0 绿、假 / 0 红、没有灰
        const ExposeLight eLight = bUsable ? exposeLightOf(pV->value) : ExposeLight::None;   // 20261019 ZJH 纯函数
        pInd->setExposeLight(eLight == ExposeLight::Ok ? IndicatorPanel::State::Ok : eLight == ExposeLight::Ng ? IndicatorPanel::State::Ng : IndicatorPanel::State::None, strTip);   // 20261019 ZJH 换成灯的状态
    }
}

// 20261019 ZJH Q14c：把开放参数与结果交给控件（见头文件）
void RunWindow::refreshExposeWidgets() {
    if (m_mapBound.isEmpty()) return;   // 20261019 ZJH 没有实例：不算
    QString strCtlWhy;   // 20261019 ZJH 受控没接管的原因
    const bool bMay = !m_pLine || m_pLine->uiMayControl(&strCtlWhy);   // 20261019 ZJH 此刻界面能不能改（没给运行时 = 能：同属性面板）
    const QString strRoTip = tr("这个视图对「%1」只读").arg(roleDisplayName(PermGuard::instance().role()));   // 20261019 ZJH Q14d（R3）：只读视图里的参数控件
    for (auto itW = m_mapBound.constBegin(); itW != m_mapBound.constEnd(); ++itW) {   // 20261019 ZJH 每个实例（藏着的也刷：换上屏时就是对的；一样的不重画）
        QWidget* w = itW.value();   // 20261019 ZJH 实例
        const bool bRo = readOnlyKey(itW.key());   // 20261019 ZJH Q14d：它所在的视图对当前角色只读
        const bool bMayHere = bMay && !bRo;   // 20261019 ZJH 只读视图里不能改
        const QString strWhyHere = bRo ? strRoTip : strCtlWhy;   // 20261019 ZJH 说只读（压过受控的原因：先说改了也没用的）
        if (auto* pTable = qobject_cast<TableWidget*>(w)) { refreshTable(pTable); continue; }   // 20261019 ZJH Q14e：表格里的参数值跟着方案值（结果照旧是最近一件）
        // 20261019 ZJH 三种参数控件：按种类算状态（纯函数 exposeParamStateOf，用例直接核）
        if (auto* pSpin = qobject_cast<ParamSpinWidget*>(w)) {   // 20261019 ZJH 数字调整框
            const ExposeBinding b = exposeBindingFor(pSpin->exposeName());   // 20261019 ZJH 连到的项
            pSpin->setExposeState(exposeParamStateOf(QStringLiteral("paramSpin"), pSpin->props(), b, exposeParamValue(m_solution, b), bMayHere, strWhyHere));   // 20261019 ZJH 交状态
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pCheck = qobject_cast<ParamCheckWidget*>(w)) {   // 20261019 ZJH 复选框
            const ExposeBinding b = exposeBindingFor(pCheck->exposeName());   // 20261019 ZJH 连到的项
            pCheck->setExposeState(exposeParamStateOf(QStringLiteral("paramCheck"), pCheck->props(), b, exposeParamValue(m_solution, b), bMayHere, strWhyHere));   // 20261019 ZJH 交状态
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pCombo = qobject_cast<ParamComboWidget*>(w)) {   // 20261019 ZJH 组合框
            const ExposeBinding b = exposeBindingFor(pCombo->exposeName());   // 20261019 ZJH 连到的项
            pCombo->setExposeState(exposeParamStateOf(QStringLiteral("paramCombo"), pCombo->props(), b, exposeParamValue(m_solution, b), bMayHere, strWhyHere));   // 20261019 ZJH 交状态
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pSlider = qobject_cast<ParamSliderWidget*>(w)) {   // 20261019 ZJH Q14f 滑动条
            const ExposeBinding b = exposeBindingFor(pSlider->exposeName());   // 20261019 ZJH 连到的项
            pSlider->setExposeState(exposeParamStateOf(QStringLiteral("paramSlider"), pSlider->props(), b, exposeParamValue(m_solution, b), bMayHere, strWhyHere));   // 20261019 ZJH 交状态
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pRadio = qobject_cast<ParamRadioWidget*>(w)) {   // 20261019 ZJH Q14f 单选按钮组
            const ExposeBinding b = exposeBindingFor(pRadio->exposeName());   // 20261019 ZJH 连到的项
            pRadio->setExposeState(exposeParamStateOf(QStringLiteral("paramRadio"), pRadio->props(), b, exposeParamValue(m_solution, b), bMayHere, strWhyHere));   // 20261019 ZJH 交状态
            continue;   // 20261019 ZJH 下一个
        }
        if (auto* pText = qobject_cast<ParamTextWidget*>(w)) {   // 20261019 ZJH Q14f 文本框
            const ExposeBinding b = exposeBindingFor(pText->exposeName());   // 20261019 ZJH 连到的项
            pText->setExposeState(exposeParamStateOf(QStringLiteral("paramText"), pText->props(), b, exposeParamValue(m_solution, b), bMayHere, strWhyHere));   // 20261019 ZJH 交状态
            continue;   // 20261019 ZJH 下一个
        }
        // 20261019 ZJH 标签 / 灯：连了开放项的才管
        auto* pLabel = qobject_cast<LabelWidget*>(w);   // 20261019 ZJH 标签
        auto* pInd = qobject_cast<IndicatorPanel*>(w);   // 20261019 ZJH 灯
        const QString strName = pLabel ? pLabel->exposeName() : pInd ? pInd->exposeName() : QString();   // 20261019 ZJH 连的名字
        if (strName.isEmpty()) continue;   // 20261019 ZJH 不是 / 没连
        const ExposeBinding b = exposeBindingFor(strName);   // 20261019 ZJH 连到的项
        const bool bFits = b.bFound && exposeFitsKind(pLabel ? QStringLiteral("label") : QStringLiteral("indicator"), exposeEntryOf(b));   // 20261019 ZJH 这个控件能连（灯不连文字）
        if (bFits && b.item.eKind == vision::ExposeKind::Result && b.strBlock.isEmpty()) {   // 20261019 ZJH 开放结果：按这个工位最近一件（从机的到不了本机，走下面写「—」）
            const auto itRec = m_mapLatest.constFind(b.item.strStation);   // 20261019 ZJH 最近一件
            showExposeResult(w, b, itRec != m_mapLatest.constEnd() ? &itRec.value() : nullptr);   // 20261019 ZJH 没有记录 = 还没跑过
            continue;   // 20261019 ZJH 下一个
        }
        QString strTip = b.strBlock;   // 20261019 ZJH 找不到 / 从机结果到不了的原因（参数的从机 / 锁定只影响改，见下）
        if (b.bFound && !bFits) strTip = tr("「%1」是文字，正常 / 异常判不了").arg(b.item.strName);   // 20261019 ZJH 灯连了 STRING
        const bool bParam = bFits && b.item.eKind == vision::ExposeKind::Param;   // 20261019 ZJH 开放参数：显示方案里的值
        const QVariant v = bParam ? exposeParamValue(m_solution, b) : QVariant();   // 20261019 ZJH 方案里此刻的值
        if (bParam) strTip = tr("开放参数「%1」（%2 · %3）").arg(b.item.strName, b.item.strStation, b.item.strNode);   // 20261019 ZJH 说来源（从机 / 锁定只影响改，不影响看）
        if (pLabel) pLabel->setExposeText(bParam ? exposeParamText(b, v, pLabel->decimals()) : QStringLiteral("—"), strTip);   // 20261019 ZJH 标签：值文字（选项显示选项名）
        else {   // 20261019 ZJH 灯：真 / 非 0 绿
            const ExposeLight eLight = bParam ? exposeLightOf(v) : ExposeLight::None;   // 20261019 ZJH 纯函数
            pInd->setExposeLight(eLight == ExposeLight::Ok ? IndicatorPanel::State::Ok : eLight == ExposeLight::Ng ? IndicatorPanel::State::Ng : IndicatorPanel::State::None, strTip);   // 20261019 ZJH 换成灯的状态
        }
    }
}

// 20261019 ZJH Q14c：参数控件交上来的值（见头文件）
void RunWindow::onExposeEdited(const QString& strName, const QVariant& value) {
    // 20261019 ZJH 评审 A-1：上一次还在弹登录框（嵌套事件循环里调整框失焦又交上来一个）——丢掉；上一次收尾时控件按方案值回显
    if (m_bExposeEditing) return;
    const QScopedValueRollback<bool> guard(m_bExposeEditing, true);   // 20261019 ZJH 这一次进行中
    const QString strNameCopy = strName;   // 20261019 ZJH 先拷（require 可能开登录框：嵌套事件循环里控件可能被删，引用不能跨过去）
    const QVariant varEdited = value;      // 20261019 ZJH 同上
    if (!PermGuard::instance().require(Capability::EditParams)) {   // 20261019 ZJH R3：沿用「修改参数」（操作员弹登录框提权）
        m_pFooter->showHint(tr("当前用户不能改参数：换一个有「修改参数」权限的用户登录"), 4000);   // 20261019 ZJH 登录框里取消了 / 登的人也没有
        refreshExposeWidgets();   // 20261019 ZJH 控件回显方案里的值
        return;   // 20261019 ZJH 不写
    }
    const ExposeBinding b = exposeBindingOf(m_solution, m_registry, strNameCopy);   // 20261019 ZJH 再核一次：现找（不用缓存——登录框期间可能换了型）
    QString strWhy = b.strBlock;   // 20261019 ZJH 改不了的原因：找不到 / 从机 / 锁定 / 没规格
    if (strWhy.isEmpty() && b.item.eKind != vision::ExposeKind::Param) strWhy = tr("是开放结果，只能看");   // 20261019 ZJH 结果（防御：控件只连参数）
    if (strWhy.isEmpty() && m_pLine) m_pLine->uiMayControl(&strWhy);   // 20261019 ZJH 受控没接管（登录框期间 PLC 可能接回去了）
    QVariant varNew;   // 20261019 ZJH 要写进去的值
    if (strWhy.isEmpty() && varEdited.typeId() == QMetaType::QString && b.bHasSpec   // 20261019 ZJH Q14f（设计 R6，评审 A-I1 / B-D1）：文本框交的是打的字——数字严格换算、说清原因
        && (b.spec.type == abi::ParamType::Int || b.spec.type == abi::ParamType::Double || b.spec.type == abi::ParamType::Text)) {
        varNew = exposeValueFromText(b, varEdited.toString(), &strWhy);   // 20261019 ZJH 「x」不是数 / 不是整数 / 超出范围
    } else if (strWhy.isEmpty()) {                 // 20261031 ZJH 不是文本框交来的：按参数类型换值
        varNew = exposeWriteValue(b, varEdited);   // 20261019 ZJH 按参数类型换值
    }
    if (strWhy.isEmpty() && !varNew.isValid()) strWhy = tr("值「%1」不是这个参数要的类型").arg(varEdited.toString());   // 20261019 ZJH 换不了
    if (!strWhy.isEmpty()) {   // 20261019 ZJH 不能写
        // 20261019 ZJH 评审 B-D8：找到了就用方案里的写法（与写成功 / setParam 拒绝时同一个名字），找不到用填的（去掉首尾空白）
        m_pFooter->showHint(tr("「%1」没改：%2").arg(b.bFound ? b.item.strName : strNameCopy.trimmed(), strWhy), 5000);
        refreshExposeWidgets();   // 20261019 ZJH 控件回显方案里的值
        return;   // 20261019 ZJH 不写
    }
    if (exposeSameValue(exposeParamValue(m_solution, b), varNew)) {   // 20261019 ZJH 与方案值一样（四舍五入后没变）：不写、不记空审计
        refreshExposeWidgets();   // 20261019 ZJH 回显（调整框里可能是 41.6 → 42）
        return;   // 20261019 ZJH 完
    }
    QString strErr;          // 20261019 ZJH 被拒原因
    QStringList lstFixes;    // 20261019 ZJH 改正（钳位 / 奇数）
    if (!m_solution.setParam(b.item.strStation, b.item.strNode, b.item.strRef, varNew, m_registry, &strErr, &lstFixes)) {   // 20261019 ZJH R2：锁定拒、校验、审计、热更新
        m_pFooter->showHint(tr("「%1」没改：%2").arg(b.item.strName, strErr), 5000);   // 20261019 ZJH 底栏说原因
        refreshExposeWidgets();   // 20261019 ZJH 控件回显方案里的值
        return;   // 20261019 ZJH 完
    }
    // 20261025 ZJH P2-b：开放参数控件直写方案——事后登记成一步（同一项连着改合成一步；生产态改的不进栈，见 recordUndoStep）
    recordUndoStep(tr("改「%1」").arg(b.item.strName), b.item.strStation + QLatin1Char('/') + b.item.strNode + QLatin1Char('/') + b.item.strRef);
    const QString strShown = exposeParamText(b, exposeParamValue(m_solution, b), -1);   // 20261019 ZJH 读回写进去的值（可能被钳）
    if (lstFixes.isEmpty()) m_pFooter->showHint(tr("「%1」已改为 %2，下一件起生效").arg(b.item.strName, strShown), 4000);   // 20261019 ZJH 照写
    else m_pFooter->showHint(tr("「%1」已改为 %2（%3），下一件起生效").arg(b.item.strName, strShown, lstFixes.join(tr("；"))), 6000);   // 20261019 ZJH 有改正：说改成了什么
    refreshParams();   // 20261019 ZJH 本窗口的只读参数页签；连同一项的控件都跟上（R11：refreshParams 里刷开放项控件）
    emit paramCommitted(b.item.strStation, b.item.strNode, b.item.strRef);   // 20261019 ZJH 编辑器同步（同改判定限；S5 前还有节点设置窗）
}

// 20261019 ZJH Q14b：绑定按钮「金标巡检」（见头文件）
void RunWindow::onBoundGoldenPatrol(const QString& strStation) {
    PrecisionPageController* pCtl = m_pPrecisionPage ? m_pPrecisionPage->controller() : nullptr;   // 20261019 ZJH 体检控制器
    if (!pCtl) {   // 20261019 ZJH 没接上精度体检（无头、测试宿主；按钮本来就灰）
        m_pFooter->showHint(tr("没接上精度体检"), 4000);   // 20261019 ZJH 底栏说一句
        return;   // 20261019 ZJH 什么都不做
    }
    if (pCtl->patrolRunning()) {   // 20261019 ZJH 巡检中再点 = 中止（同装配看板「中止巡检」）
        pCtl->abortPatrol();   // 20261019 ZJH 中止（作业线程收尾后照常交回结论：「已中止」；按钮在体检控制器 busyChanged 时换回）
        // 20261019 ZJH 评审 A-M1：中止只是请求——作业可能还在走位回起点，结论回来才算停了；这里说「正在中止」
        m_pFooter->showHint(tr("正在中止金标巡检…"), 4000);
        return;   // 20261019 ZJH 中止完了
    }
    if (!lineRunning()) {   // 20261019 ZJH 线没在跑：巡检要拍照（同装配看板；按钮本来就灰，点下去之后状态变了再拦一次）
        m_pFooter->showHint(tr("产线在跑时才能金标巡检"), 4000);   // 20261019 ZJH 底栏说为什么
        return;   // 20261019 ZJH 不巡
    }
    // 20261019 ZJH 巡哪个、巡不巡得了：现取工位表（评审 B-D1：不读体检页刷过的表）；空 = 第一个能巡的；
    // 评审 A-S1：带停线提醒的检测工位（IO / 软触发 / 硬触发同步、共用相机）在跑时巡会吞掉或串掉生产帧——不巡，底栏写那句提醒
    QString strWhy;   // 20261019 ZJH 巡不了的原因
    const QString strTarget = pCtl->productionPatrolEntry(strStation, &strWhy).strName;   // 20261019 ZJH 实际巡的工位（空 = 巡不了）
    if (strTarget.isEmpty()) {   // 20261019 ZJH 巡不了（按钮本来就灰；点下去之后方案变了再拦一次）
        m_pFooter->showHint(strWhy, 6000);   // 20261019 ZJH 底栏说为什么
        return;   // 20261019 ZJH 不巡
    }
    const QPointer<RunWindow> pSelf(this);   // 20261019 ZJH 结论晚到（作业线程跑完回界面线程）：窗口可能已经关了
    QString strErr;   // 20261019 ZJH 开不了跑的原因（体检在跑别的、工位没有金样……）
    // 20261019 ZJH 开跑：结论在作业线程跑完后回界面线程交给下面的回调（第二个参数是通过与否，结论字里已写）
    const bool bStarted = pCtl->runGoldenPatrol(strTarget, [pSelf](const QString& strText, bool) {
        if (!pSelf) return;   // 20261019 ZJH 窗口没了
        // 20261019 ZJH 记下（按钮悬停「上一次」）。评审 A-M1：控制器的结论原文已带工位名与「金标巡检」，直接存，不再套一层
        pSelf->m_strLastPatrol = strText;
        // 20261019 ZJH 结论进底栏 6 s（R6）——推迟一拍：体检控制器交回结论之后紧接着发「体检测完」（体检页把它也打到底栏），不推迟就被它盖掉
        QTimer::singleShot(0, pSelf.data(), [pSelf] { if (pSelf) pSelf->m_pFooter->showHint(pSelf->m_strLastPatrol, 6000); });
        // 20261019 ZJH 悬停带上这次的结论。体检控制器先发 busyChanged(false)（按钮那时已换回「金标巡检」）再交结论：「上一次」只有这一下刷得上（Q14b 变异 R20）
        pSelf->refreshLineWidgets();
    }, &strErr);  // 20261031 ZJH 开不了跑的原因写进 strErr
    if (!bStarted) m_pFooter->showHint(strErr, 5000);   // 20261019 ZJH 开不了跑：说原因
    // 20261019 ZJH 开跑了不用另刷（评审 B-T3）：体检控制器开跑时同步发 busyChanged(true) → refreshLineWidgets，按钮已是「中止巡检」
}

// 20261031 ZJH 某工位最近一条记录里出现过的检查项来源（节点.字段），去重
QStringList RunWindow::knownSources(const QString& strStation) const {
    QStringList lst;  // 20261031 ZJH 收集结果
    const auto it = m_mapLatest.constFind(strStation);  // 20261031 ZJH 这个工位缓存的最近一条
    if (it == m_mapLatest.constEnd() || !it->pDisplay) return lst;  // 20261031 ZJH 没有记录或没有显示包：空表
    for (const abi::CheckItem& ci : it->pDisplay->items) if (!ci.strSource.isEmpty() && !lst.contains(ci.strSource)) lst << ci.strSource;  // 20261031 ZJH 非空且没收过的来源才加
    return lst;  // 20261031 ZJH 交回来源列表
}

// 20261031 ZJH 接上相机预览能力与预览帧桥：桥里有新帧时在界面线程取走画上
void RunWindow::setPreviewControl(PreviewFn fn, PreviewBridge* pBridge) {
    m_fnPreview = std::move(fn);  // 20261031 ZJH 存下切预览的回调
    m_pPreviewBridge = pBridge;   // 20261031 ZJH 借用组合根的预览帧桥
    if (!m_pPreviewBridge) return;  // 20261031 ZJH 没给桥：不接信号
    // 20260914 ZJH 队列连接：postFrame 在相机线程调，本槽必须在界面线程跑（它要碰部件）。
    // 显式写出 Qt::QueuedConnection 而不是靠 AutoConnection 猜——桥的父对象与线程归属将来若被人调整，
    // AutoConnection 会静默变成直连，那是在相机线程上画部件，必崩
    connect(m_pPreviewBridge, &PreviewBridge::framePosted, this, &RunWindow::onPreviewFrame, Qt::QueuedConnection);
}

// 20261031 ZJH 重扫配方目录，刷新顶栏「新建方案」入口与方案、配方两个下拉
void RunWindow::refreshRecipeCombo() {
    if (!m_pRecipes) return;  // 20261031 ZJH 没接换型管理器
    m_pRecipes->rescan(m_strRecipeDir);  // 20261031 ZJH 按配方目录重扫
    // 20261024 ZJH P2-a2 评审 A-3：「新建方案…」只在没打开方案（临时空方案）时有——库外的方案文件 + 空方案库时不露（那时生产态不该有建方案入口）。
    // 换型后都会走到这里，跟着更新；露不露还要与「方案库空」取与（TopBar）
    m_pTopBar->setNewSolutionAvailable(vision::isBootFallback(m_solution));
    fillRecipeCombo();   // 20261015 ZJH 按扫出的表重灌下拉（配方管理页在 fillRecipeCombo 里跟上）
}

void RunWindow::fillRecipeCombo() {   // 20261015 ZJH 见头文件
    if (!m_pRecipes) return;   // 20261015 ZJH 没接换型管理器：不做
    // 20261027 ZJH P2-h1：配方管理页开着时一起跟上——远程换型（PLC 准备配方）只走这里不重扫，换型、改名之后「正在跑」那一行变了
    if (m_pRecipePage && m_nSetupPage == 5) QTimer::singleShot(0, this, [this] {
        reloadRecipePage();      // 20261031 ZJH 配方管理页重载当前表
        dropStaleRecipeDiff();   // 20261027 ZJH 评审 2：换了型，对比 / 推送作废
    });
    // 20261027 ZJH P2-h2 评审 3：系统设置页开着时换了型——存储一节的覆盖表按新方案的工位重列（排一拍：别在换型的信号里重填）
    if (m_bSettingsOpen && m_pSettingsPage) QTimer::singleShot(0, this, [this] {
        if (m_bSettingsOpen && m_pSettingsPage) m_pSettingsPage->storage()->reload();  // 20261031 ZJH 页还开着才让存储一节重列
    });
    // 20261024 ZJH P2-a4：两个下拉——「方案 ▾」列方案库里的方案（流程；老格式单文件方案归一项），「配方 ▾」只列开着的方案的配方（没打开方案时列全部）
    const RecipeMenus menus = buildRecipeMenus(m_pRecipes->recipes(), m_pRecipes->currentRecipeNo());
    m_lstSolutionKeys = menus.lstSolutionKeys;     // 20261024 ZJH 方案下拉的下标对它
    m_vecShownRecipes = menus.vecShownRecipes;     // 20261024 ZJH 配方下拉的下标对它
    // 20261024 ZJH 方案下拉的字（20261102 ZJH P4-1：老格式单文件方案那一组写文件名加「（单文件方案）」，原来写「（老格式方案）」看不懂）
    const QStringList lstSolutions = solutionMenuLabels(menus, m_pRecipes->recipes());
    m_pTopBar->setSolutions(lstSolutions, menus.nCurrentSolution);  // 20261031 ZJH 顶栏方案下拉并选中当前方案
    QStringList lstLabels;      // 20261031 ZJH 配方下拉的字
    for (const vision::RecipeInfo& info : m_vecShownRecipes) {      // 20261031 ZJH 逐个可显示的配方
        // 20260914 ZJH 标签带编号：操作员与 PLC 那头的型号表对的就是这个数，不显示出来他没法核对
        QString strLabel = QStringLiteral("%1 · %2").arg(info.nRecipeNo).arg(info.strName);
        // 20260914 ZJH 撞过号的那份要在界面上看得见（RecipeCatalog 的 bNoConflict）：它的编号是系统补的，
        // 与方案文件里写的**不一样**，而 PLC 那头照着文件写。不说出来用户永远不知道为什么换型号换错了
        // 20261015 ZJH Q13b 评审 A-C1：它用的是临时号（不写进文件、PLC 换不到）
        if (info.bNoConflict) strLabel += tr("（编号冲突，临时号）");
        lstLabels << strLabel;  // 20261031 ZJH 收进下拉
    }
    // 20261015 ZJH Q13b 评审 A-M3 / B-M10：当前方案不在方案库里（开机退回的空方案、写不进号被剔出去的那份）时下标 = -1——
    // 顶栏不选任何一项（原来自动选中第 0 项：「下拉显示乙、实际跑甲」）
    m_pTopBar->setRecipes(lstLabels, menus.nCurrentRecipe);
    // 20261024 ZJH P2-a4：开着方案（在库里、不是临时空方案）才能「＋ 新建配方…」（新配方挂在开着的流程上）；
    // 评审：开着老格式单文件方案（空键组）不给——那时新建等于把它拆成流程 + 配方，原来那份留在「老格式」一组，框里「所有配方共用」也不成立
    const bool bFlowOpen = menus.nCurrentSolution >= 0 && !menus.lstSolutionKeys.at(menus.nCurrentSolution).isEmpty();
    m_pTopBar->setNewRecipeAvailable(bFlowOpen && !vision::isBootFallback(m_solution));  // 20261031 ZJH 开着库里的流程方案才能新建配方
    // 20260914 ZJH 扫描出的错误（坏 JSON 等）摆进底栏：一份坏方案不该让列表打不开，但也不能静默消失，
    // 否则用户会以为文件丢了去翻备份，而其实只是少了一个逗号
    // 20261015 ZJH Q13b 评审 B-M15：里面还有编号没写进、撞号的说明——不全是「读不了」
    if (!m_pRecipes->scanErrors().isEmpty()) {
        m_pFooter->showHint(tr("方案库有 %1 条问题：%2")   // 20261015 ZJH 底栏摆第一条
                                .arg(m_pRecipes->scanErrors().size())
                                .arg(m_pRecipes->scanErrors().first()), 8000);
    }
}

// 20261031 ZJH 应用模式切换：收子页、交还接管、比停用增量、换左右两栏与顶栏入口
void RunWindow::applyAppMode(AppMode::Mode mode) {
    const bool bSetup = (mode == AppMode::Mode::Setup);  // 20261031 ZJH 新模式是不是调机态
    closeSettingsPage();   // 20261027 ZJH P2-h2：切了态——系统设置页收起，露出新态的画面
    closeCpkStatsPage();   // 20261109 ZJH CPK 统计 P3：统计页同样收起
    refreshStatsUndo();    // 20261109 ZJH 页上的撤销 / 重做按新态露 / 藏（生产态才露）
    // 20261019 ZJH Q14a：设计页开着回生产态 → 先把改动交给运行画面（存一次；页面与撤销历史留着，切回调机接着改——回生产态看效果就是 MERLIC「启动 Frontend」）
    if (!bSetup && m_nSetupPage == 4) applyDesignerDoc(false);
    // 20261027 ZJH P2-h1 评审 3：回生产态时配方管理页收起（回调机态从工作台开始，不留旧对比）
    if (!bSetup && m_nSetupPage == 5) setSetupPage(0);
    // 20261027 ZJH P2-h3：回生产态时设备页收起（离页冲刷；原来是组合根在切态时关窗）
    if (!bSetup && m_nSetupPage == 6) setSetupPage(0);
    // 20261015 ZJH Q13a-T5：回生产态 → 进调机时带出的接管自动交还（菜单里手动接管的不动，照 MERLIC 要显式交还）
    if (!bSetup && m_pLine && m_pLine->takenOver() && m_pLine->takeOverOrigin() == vision::TakeOverOrigin::Setup) {
        m_pLine->release(vision::ReleaseReason::LeaveSetup);  // 20261031 ZJH 交还给原来的远程控制方，原因记为离开调机
        m_pFooter->showHint(tr("回到生产态：已交还 %1 控制").arg(m_pLine->remoteSourcesText()), 5000);   // 20261018 ZJH Q13e-T1：控制方按来源
    }
    if (bSetup) closeInPlaceTemplate();   // 20261011 ZJH Q3-T6：切调机态 → 现场改模板收起（模板制作页回到调机那一页的样子）
    if (!bSetup) notifyTemplatesChanged();   // 20261011 ZJH Q3 评审修正 R-1 保险：回生产态时按方案现算关注集与「改模板」按钮（调机态里改的不一定都经 onFlowChanged）
    // 20260925 ZJH A5b：进调机态拍快照，回生产态比增量，**只提醒这次新停用的节点**。
    // 长期停着的那几个不提：用户方案常年停 7 个，每次开线都念一遍，第三次起就没人看了。
    // 不弹框、不拦开线——只在底栏说一句；停用本身是合法操作，要防的只是"忘了勾回来"
    m_strDisableWarn.clear();
    if (bSetup && !m_bSetupApplied) {  // 20261031 ZJH 刚进调机态：拍停用节点快照
        m_lstDisabledAtSetupEntry = disabledNodesOf(m_solution);  // 20261031 ZJH 记下进调机那一刻停用的节点
    } else if (!bSetup && m_bSetupApplied) {                      // 20261031 ZJH 刚回生产态：比出这次新停用的
        const QStringList lstNew = newlyDisabled(m_lstDisabledAtSetupEntry, disabledNodesOf(m_solution));  // 20261031 ZJH 只留进调机之后新停用的
        if (!lstNew.isEmpty()) {  // 20261031 ZJH 有新停用的才提醒
            // 20260925 ZJH P1 复查 R5：名单只念前两个再报总数（briefNames），一次停一大片时底栏不会被撑爆
            m_strDisableWarn = tr("本次调机新停用：%1（生产中不检查）").arg(briefNames(lstNew));
            m_pFooter->showHint(m_strDisableWarn, 10000);  // 20261031 ZJH 底栏摆 10 秒
        }
    }
    m_bSetupApplied = bSetup;  // 20261031 ZJH 记下此刻摆成的态
    // 20261025 ZJH P2-b（P2b-5）：全窗口撤销快捷键只在调机态响应；进调机态先核一次——生产时 PLC / 远程写过参数，栈里的撤销会把它悄悄撤掉：清栈、底栏说
    for (QShortcut* pSc : m_vecUndoShortcuts) pSc->setEnabled(bSetup && m_pUndoSession);
    if (bSetup && m_pUndoSession) m_pUndoSession->checkUntouched();  // 20261031 ZJH 生产时被外部改过参数就清掉撤销栈
    // 20261012 ZJH Q6 评审 B-I3：离开调机态（自己切、闲置降权、换人、方案上锁强退）：B 面发起的体检停下——
    // 回了生产态还借着中枢走几分钟平台，PLC 动作一律回忙，操作员在 A 面够不着中止
    if (!bSetup) abortPagePrecision(tr("离开调机态：精度体检已中止（走位步回起始轴位、还装配工位）"));
    // 20260914 ZJH 左右两栏换页。中央 StationGrid **一个字都不动**（设计 §3.4）
    applyPanels();
    m_pTopBar->setAppMode(bSetup);  // 20261031 ZJH 顶栏模式段拨到新态
    // 20260914 ZJH Run 态"一个改参入口都没有"那条硬约束的第一道闸（设计 §3.3）。第二道在
    // editFlowRequested 入口自己那里，见 guardSetupOnly()
    // （20260930 ZJH P2 订正：「模板设置」不过这道闸，两态都能点，见 requestNodeSetup；20261111 ZJH S5：nodeSetupRequested 信号已随窗口撤掉）
    m_pTopBar->setEditEntriesVisible(bSetup);
    // 20260930 ZJH P2：「模板设置」两态都露面了，换态时它的可用性要按新态的"当前节点"重算——
    // 调机态问画布、生产态问左栏（effectiveNode），两边的选中各记各的；不重算就会带着上一态的亮灭过来
    m_pTopBar->setNodeSetupEnabled(!effectiveNode().isEmpty());
    if (bSetup) {  // 20261031 ZJH 调机态：五步导航与面板跟上
        refreshSetupFacts();  // 20261031 ZJH 重摘五步事实
        refreshSetupPanel();  // 20261031 ZJH 重摆当前步的面板
    }
}

// 20260930 ZJH 调机界面改版 P2：「模板设置」的唯一实现。两条入口：顶栏按钮（节点取 effectiveNode，调机态问画布、
// 生产态问左栏）与生产态左栏双击节点行。**不过 guardSetupOnly**——用户 09-30「后期在运行生产界面要能直接改模板」，
// 09-08 的原始要求也是「模板在独立窗口做且生产可改」，09-14 M1-T1 把它一并收进了调机闸，这里放回来。
// 放开是安全的：模板的改动本来就经 Solution::setParam 热更新（调机态做模板时产线同样在跑）——生产态点它走的是
// 进调机的闸门框，进去以后与调机态点它走的是同一条路。
// 20261111 ZJH S5：节点设置窗口整窗退役，本函数就是这两条手势现在通向的地方（进调机态 → 模板页对准该节点 / 工作台选中该节点），不再有「开窗」一说
void RunWindow::requestNodeSetup(QString strStation, QString strNode) {
    const bool bSetup = (AppMode::instance().mode() == AppMode::Mode::Setup);   // 提示语与审计按态分
    if (strNode.isEmpty()) {  // 20261031 ZJH 没有选中节点
        // 按钮此刻本该是灰的（没选中节点）；这一支是兜底。提示要指着一个**此刻看得见**的地方：
        // 调机态是画布；生产态是左栏工位栏——而生产布局是用户自己摆的，工位栏可能根本没上屏
        QString strHint;
        if (m_pFlowEditor && bSetup) strHint = tr("先在画布上点一个节点，再点「模板设置」");       // 20261031 ZJH 调机态指向画布
        else if (m_pRail->isVisible()) strHint = tr("先在左栏点一个节点，再点「模板设置」");      // 20261031 ZJH 生产态且工位栏上屏：指向左栏
        else strHint = tr("生产画面上没有摆工位栏：到调机态的「界面」里从控件库把「工位节点栏」放进运行视图，再点一个节点");   // 20261019 ZJH 评审 A-8：没有「勾」了
        m_pFooter->showHint(strHint, 3000);  // 20261031 ZJH 底栏提示去哪选节点
        return;  // 20261031 ZJH 不打开
    }
    // 20261010 ZJH 评审 C1：装配工位的主干工步没有模板设置——主干工步会真拍照 / 真下发 / 改引擎变量，不能在编辑区就地试跑（20261111 ZJH S5 评审 S3：原写「没有模板设置窗口」，窗口已撤）。
    // 参数在右栏属性面板改（改了就生效）；拍照模板走拍照位置表
    if (const vision::StationDef* pDef = m_solution.station(strStation); pDef && vision::isAssemblyStation(*pDef)) {
        m_pFooter->showHint(tr("装配主干工步没有模板设置：点阶段板上的卡片进它的面板改参数，跑用阶段板上的动作按钮"), 4000);  // 20261031 ZJH 说明装配主干工步去阶段板改
        return;   // 20261010 ZJH 不进模板页 / 不选中（原写「不发开窗请求」，S5 窗口已撤）
    }
    // 20261027 ZJH P2-h4（设计 2026-10-27-quartz-p2h-window-flatten-design.md 裁定 h-10；D-b 节点设置窗口退役、就地做）：
    // 原来生产态在这里开节点设置窗口（记「生产态打开模板设置」）；现在一律在主窗口里调——生产态先过进调机的闸（同顶栏「调机」），
    // 再按节点去：模板页接得住的（有模板 / 计数 / 模型可训的）打开模板页并对准它，其余回工作台在编辑区选中它
    if (!bSetup && !enterSetupFor(tr("打开模板设置"), QStringLiteral("调机态（模板设置）"))) return;   // i18n: skip（审计键）
    // 权限门照旧：要「改参数」能力（工程师 / 管理员）。20261027 ZJH 评审：放在闸门之后（生产态操作员先过闸门框登录，不另弹老登录框）
    if (!PermGuard::instance().require(Capability::EditParams)) return;
    // 20261027 ZJH 评审（次要）：原来「生产态打开模板设置」记了哪个节点，切态审计只有态——补一条
    if (!bSetup) foundation::Audit::record(QStringLiteral("生产态打开模板设置"), QString(), strStation + QLatin1Char('/') + strNode);
    if (m_pTemplatePage && m_pTemplatePage->controller() && m_pTemplatePage->controller()->canFocus(strStation, strNode)) {  // 20261031 ZJH 模板页接得住这个节点
        showTemplatePage(strStation, strNode, 0);  // 20261031 ZJH 打开模板页并对准它，工具选模型框
        return;  // 20261031 ZJH 到此为止
    }
    if (m_nSetupPage != 0) setSetupPage(0);              // 20261031 ZJH 回工作台
    if (m_pFlowEditor) {  // 20261031 ZJH 有编辑区就选中它
        m_pFlowEditor->focusNode(strStation, strNode);   // 20261031 ZJH 编辑区选中这个节点
        if (m_pFlowEditor->currentNode() != strNode) {   // 20261027 ZJH 选不中（图上正在框选 / 编辑掩模时编辑区不换选中）：照实说，不说「在工作台上调」
            m_pFooter->showHint(tr("没切到「%1」：编辑区上正在框选 / 编辑掩模，先点「完成」或「取消」").arg(strNode), 5000);  // 20261031 ZJH 说明为什么没切过去
            return;  // 20261031 ZJH 不说「在工作台上调」
        }
    }
    m_pFooter->showHint(tr("「%1」在工作台上调：参数在工作区，框选、训练、试跑都在这里").arg(strNode), 4000);  // 20261031 ZJH 告诉人这个工具在工作台上怎么调
}

// 20261031 ZJH 组合根注入进调机闸门框要用的回调（登录核验、方案口令核验等）
void RunWindow::setSetupGateHooks(SetupGateHooks hooks) {
    m_gateHooks = std::move(hooks);  // 20261031 ZJH 存下回调
    m_bGateHooks = true;             // 20261031 ZJH 标记已接闸门框，进调机走一框问完
}

// 20261031 ZJH 为某件事从生产态进调机态：过登录、方案口令、接管产线几道闸，记审计后切态，进成返回真
bool RunWindow::enterSetupFor(const QString& strWhat, const QString& strAuditKey) {
    if (AppMode::instance().mode() == AppMode::Mode::Setup) return true;   // 20261027 ZJH 已在调机态
    if (m_bGateHooks) {  // 20261031 ZJH 接了闸门框：一个框问完
        // 20261027 ZJH P2-h5：一个框问完——按此刻的情形现算要问哪几段（一段都不用问就不弹）
        SetupGatePlan plan;
        plan.strWhat = strWhat;  // 20261031 ZJH 框标题里说是为了做什么
        plan.bLogin = !PermGuard::instance().can(Capability::EnterSetup);  // 20261031 ZJH 没有进调机能力就要登录
        // 20261027 ZJH 换人会清掉解过的锁：要登录、方案又受保护时，方案口令这一段照样要问
        plan.bSolution = m_pSolutionGate && (m_pSolutionGate->locked() || (plan.bLogin && isProtected(m_solution)));
        plan.strSolution = m_solution.strName;  // 20261031 ZJH 方案名，框里显示
        plan.bTakeOver = m_pLine && m_pLine->remoteControlled() && !m_pLine->takenOver();  // 20261031 ZJH 受控且没接管才问接管
        plan.strTakeOverFrom = m_pLine ? m_pLine->remoteSourcesText() : QString();         // 20261031 ZJH 受谁控制，框里显示
        bool bTakeOverAgreed = false;   // 20261027 ZJH 框里勾了接管
        if (plan.needed()) {            // 20261031 ZJH 至少有一段要问才弹框
            SetupGateDialog dlg(plan, m_gateHooks, m_pSolutionGate, this);                 // 20261031 ZJH 闸门框，本窗口作父
            if (dlg.exec() != QDialog::Accepted) return false;   // 20261027 ZJH 取消：什么都没发生（框里只核不换人）
            // 20261027 ZJH 评审：框关了之后依次做——换人（发 userChanged：顶栏、审计「登录」、方案闸清锁）→ 按框里核过的方案口令解锁
            if (!dlg.loginUser().isEmpty()) PermGuard::instance().login(dlg.loginUser(), dlg.loginRole());
            if (!PermGuard::instance().can(Capability::EnterSetup)) return false;   // 20261027 ZJH 兜底（理论上框里已核过角色）
            // 20261031 ZJH 框里填了方案口令就拿它解锁，解不开说原因
            if (m_pSolutionGate && !dlg.solutionPassword().isEmpty() && !m_pSolutionGate->unlockWith(dlg.solutionPassword(), strWhat)) {
                m_pFooter->showHint(m_pSolutionGate->lastError(), 4000);            // 20261031 ZJH 底栏说解锁失败原因
                return false;  // 20261031 ZJH 不进调机
            }
            bTakeOverAgreed = dlg.takeOverAgreed();  // 20261031 ZJH 框里勾没勾接管
        }
        // 20261027 ZJH 框关了之后再兜一次（框里没露的情形此刻冒出来：别处换了型、PLC 刚接上）——照旧一道一道问
        if (!requireSolutionUnlock(strWhat)) return false;
        // 20261027 ZJH 评审 2：接管放在最后（之后只剩切态）：前面任何一道没过都不留下「生产态、线被调机接管」的状态
        if (bTakeOverAgreed && m_pLine && m_pLine->remoteControlled() && !m_pLine->takenOver()) {
            if (!PermGuard::instance().can(Capability::TakeOverLine)) {   // 20261027 ZJH 评审（次要）：同原来接管前再核能力
                m_pFooter->showHint(tr("接管产线需要工程师或管理员登录"), 4000);         // 20261031 ZJH 说明要谁登录
                return false;  // 20261031 ZJH 不进调机
            }
            QString strErr;   // 20261015 ZJH 接不了的原因（忙）
            if (!m_pLine->takeOver(foundation::Audit::user(), vision::TakeOverOrigin::Setup, &strErr)) {  // 20261031 ZJH 接管失败
                m_pFooter->showHint(strErr, 5000);  // 20261031 ZJH 底栏说原因
                return false;                       // 20261031 ZJH 不进调机
            }
        }
        if (!takeOverLineForSetup(strWhat)) return false;  // 20261031 ZJH 框里没勾但仍受控：再问一次接管
    } else {  // 20261031 ZJH 没接闸门框：老办法逐道问
        // 20261027 ZJH 同顶栏「调机」那几道：进入调机能力（操作员弹登录框提权）→ 方案口令 → 受 PLC 控制时接管 → 审计 → 切态
        if (!PermGuard::instance().require(Capability::EnterSetup)) {
            m_pFooter->showHint(tr("%1要进调机态：需要工程师或管理员登录").arg(strWhat), 3000);  // 20261031 ZJH 说明要谁登录
            return false;  // 20261031 ZJH 不进调机
        }
        if (!requireSolutionUnlock(strWhat)) return false;                      // 20261031 ZJH 方案口令没过
        if (!takeOverLineForSetup(strWhat)) return false;                       // 20261031 ZJH 受控时没接管
    }
    // 20261031 ZJH 审计记下从哪一态切到调机态
    foundation::Audit::record(strAuditKey, QString::fromLatin1(AppMode::modeName(AppMode::instance().mode())),
                              QString::fromLatin1(AppMode::modeName(AppMode::Mode::Setup)));
    AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261027 ZJH modeChanged → applyAppMode 摆成调机态
    return AppMode::instance().mode() == AppMode::Mode::Setup;  // 20261031 ZJH 真切成了才返回真
}

// 20261031 ZJH 图集里双击一张图：在编辑区选中一个工具，拿这张图试跑
void RunWindow::openImageSetItem(const QString& strStation, const QString& strImagePath) {
    // 20261027 ZJH P2-h4：图集双击——原来交组合根拿这张图开节点设置窗口（没过调机态、改参数两道闸）；现在在编辑区选中工具、按这张图试跑
    if (!guardSetupOnly(tr("拿图集里的图试跑"))) return;
    if (!PermGuard::instance().require(Capability::EditParams)) return;  // 20261031 ZJH 要改参数能力，操作员弹登录框
    if (!m_pFlowEditor) {  // 20261031 ZJH 没接编辑区
        m_pFooter->showHint(tr("没接上编辑区"), 3000);  // 20261031 ZJH 底栏说明
        return;            // 20261031 ZJH 不试跑
    }
    if (m_nSetupPage != 0) setSetupPage(0);   // 20261027 ZJH 图集在工作台的「图像源」页里
    // 20261027 ZJH 调哪个工具：编辑区此刻选中的；没选就取流程里第一个不是图像源的（要调的是工具，不是图像源）
    QString strNode = (m_pFlowEditor->currentStation() == strStation) ? m_pFlowEditor->currentNode() : QString();
    if (strNode.isEmpty()) {                  // 20261031 ZJH 编辑区没选中这个工位的节点
        if (const vision::StationDef* pDef = m_solution.station(strStation)) {  // 20261031 ZJH 在方案里找这个工位
            for (const vision::FlowNode& n : pDef->flow.nodes) {                // 20261031 ZJH 按流程顺序找
                if (n.strType != QLatin1String("ImageSource")) { strNode = n.strName; break; }  // 20261031 ZJH 第一个不是图像源的就用它
            }
            if (strNode.isEmpty() && !pDef->flow.nodes.isEmpty()) strNode = pDef->flow.nodes.first().strName;  // 20261031 ZJH 全是图像源就用第一个
        }
    }
    QString strWhy;  // 20261031 ZJH 试跑失败的原因
    if (!m_pFlowEditor->trialOnImage(strStation, strNode, strImagePath, &strWhy)) m_pFooter->showHint(strWhy, 5000);  // 20261031 ZJH 拿这张图试跑，失败时底栏说原因
}

// 20261031 ZJH 只允许在调机态做的操作的第二道闸：生产态说一句并返回假
bool RunWindow::guardSetupOnly(const QString& strWhat) {
    // 20260914 ZJH Run 态改参入口的**第二道**闸。为什么第一道（藏按钮）不够：按钮不是唯一的入口——
    // 还有快捷键、右键菜单、以及将来某人新加的第三条路。藏起来的按钮也仍然可以被程序化 click()。
    // 这一道摆在"真的要开编辑器了"那一刻，无论用户是从哪条路走过来的都得先过它
    if (AppMode::instance().mode() == AppMode::Mode::Setup) return true;
    m_pFooter->showHint(tr("生产态不能%1；先切到「调机」").arg(strWhat), 3000);  // 20261031 ZJH 告诉人先切到调机态（20261102 ZJH 第 1 刀 P1d：顶栏早就叫「生产 / 调机」）
    return false;  // 20261031 ZJH 拒绝
}

// 20261031 ZJH 身份或方案锁不再允许待在调机态时，强制退回生产态并记审计、说明原因
void RunWindow::enforceModeForRole() {
    const AppMode::Mode modeNow = AppMode::instance().mode();  // 20261031 ZJH 此刻的模式
    // 20261011 ZJH Q2c-T11：能待在调机态 = 身份够 且 方案没锁着（受保护、本会话没解过 → 回生产态：启动恢复、换人、换型的兜底）
    const bool bRoleOk = PermGuard::instance().can(Capability::EnterSetup);
    const bool bSolutionLocked = m_pSolutionGate && m_pSolutionGate->locked();  // 20261031 ZJH 方案是否锁着
    const bool bMay = bRoleOk && !bSolutionLocked;  // 20261031 ZJH 身份够且方案没锁才能待在调机态
    const AppMode::Mode modeOk = AppMode::allowedMode(modeNow, bMay);           // 20261031 ZJH 按此算出允许的模式
    if (modeOk == modeNow) return;   // 身份够，或本来就在生产态：什么都不做
    // 20260925 ZJH forceMode 不落盘：工程师存的「上次停在调机态」是他的偏好，不能被一次注销擦掉
    //（他下次登录后点一下「调机」就回来了）。modeChanged 会驱动 applyAppMode 把整套界面摆回生产态、
    // 顶栏的段也一起拨回去（20261111 ZJH S5：原来这里还说节点设置窗口由组合根按「取消」语义回滚并关掉，窗口已撤，主界面没有「待确认」可回滚）
    AppMode::instance().forceMode(modeOk);
    {
        // 20260925 ZJH P1 复查 R3：这件事是**系统**做的，记在「系统」头上，并写明是按谁的身份核的。
        // 原先直接 record：本槽在构造时就连上了 userChanged，排在组合根的 Audit::setUser 前面跑，
        // 于是注销时这条记在**刚注销的那位工程师**头上——他没做这件事，这件事正是因为他走了才发生的
        const ScopedAuditActor actor(QStringLiteral("系统"));   // 20260930 ZJH P6b：审计的执行人照旧中文（裁定 P6-g）（i18n: skip）
        foundation::Audit::record(bRoleOk ? QStringLiteral("调机态（方案受口令保护，强制退出）")   // 20261011 ZJH Q2c-T11
                                          : QStringLiteral("调机态（%1 无调机权限，强制退出）").arg(PermGuard::instance().user()),
                                  QString::fromLatin1(AppMode::modeName(modeNow)),
                                  QString::fromLatin1(AppMode::modeName(modeOk)));
    }
    // 20260925 ZJH 说清楚发生了什么、怎么回来。开机时（上次停在调机态、开机身份是操作员）也走这里，
    // 这句话对两种情形都成立
    // 20260925 ZJH A5b：forceMode 触发的 applyAppMode 可能刚比出「本次新停用」的提醒——合并进这一句，
    // 不能让它被盖掉：工程师勾掉一个节点然后注销、操作员接着开线，正是那条提醒最该被看见的时候
    QString strHint = bRoleOk ? tr("已退回生产态：方案受口令保护。要继续调机，点「调机」输方案口令")   // 20261011 ZJH Q2c-T11
                              : tr("已退回生产态：当前身份没有调机权限。要继续调机，点「调机」登录");
    // 20260925 ZJH B6：闲置到点降下来的，先说原因（见 m_strDowngradeReason 的注释）
    if (!m_strDowngradeReason.isEmpty()) strHint = m_strDowngradeReason + tr("；") + strHint;
    if (!m_strDisableWarn.isEmpty()) strHint = m_strDisableWarn + tr("；") + strHint;  // 20261031 ZJH 本次新停用节点的提醒也并进来
    m_pFooter->showHint(strHint, 10000);  // 20261031 ZJH 底栏常摆 10 秒
}

// 20261031 ZJH 从方案与最近记录摘出五步导航要的事实，交给导航条判状态
void RunWindow::refreshSetupFacts() {
    // 20260914 ZJH 从方案里摘出五步导航要的那几个数。摘的过程本身没有分支，不值得单独测；
    // 真正的判据（哪一步该是什么状态）在 SetupSteps 那个纯函数层，有自己的用例
    SetupFacts facts;
    facts.bHasRecipe = !m_solution.strName.isEmpty();  // 20261031 ZJH 有方案名就算有配方
    const QString strStation = m_pRail->currentStation();  // 20261031 ZJH 按当前选中的工位摘
    for (const vision::StationDef& station : m_solution.stations) {  // 20261031 ZJH 在方案里找这个工位
        if (station.strName != strStation) continue;                 // 20261031 ZJH 不是它就跳过
        for (const auto& node : station.flow.nodes) {                // 20261031 ZJH 数它的节点
            // 20260914 ZJH 图像源是第 ② 步的事，不该替第 ③ 步充数（SetupFacts::nNodes 的注释原话）
            if (node.strType == QStringLiteral("ImageSource")) { facts.bHasImageSource = true; continue; }
            ++facts.nNodes;  // 20261031 ZJH 非图像源节点计数
        }
        break;
    }
    // 20260914 ZJH 检查项数与已设公差数取自**最近一条记录**而不是方案：方案里写的是参数，
    // 而"这一轮到底产出了几条检查项"只有真跑过才知道（SetupSteps 那层 nCheckItems 与 nNodes 分开的理由）
    const auto it = m_mapLatest.constFind(strStation);
    if (it != m_mapLatest.constEnd() && it->pDisplay) {  // 20261031 ZJH 有最近一条且带显示包
        // 20260914 ZJH "设了上下限" = 至少有一边不是 ±1e9 那个"不限"哨兵（abi::CheckItem::unlimited）
        // 20260928 ZJH ⑤b P3d：改走 countCheckItems——逐个检测的同一项 N 条按一条数（原先一件 6 个就把条数乘了 6）
        countCheckItems(it->pDisplay->items, &facts.nCheckItems, &facts.nJudgedItems);
    }
    // 20260914 ZJH 输出字段勾选是 M1-T4 输出页的事，本切片还没有那份数据，留 0——
    // 于是第 ⑤ 步恒为 Todo，提示语说"可以不勾"，不会误导用户以为界面坏了
    m_pNav->setFacts(facts);
    refreshStepBar();   // 20261103 ZJH S1b：检测工位调机态的步骤条同一时机重算（换工位、换方案、换态都经这里）
}

// 20261010 ZJH Q1-13：调机态中央两格（图像 / 画布）按当前工位摆。装配工位（方案里的定义说了算）摆阶段板与工步追踪面板，
// 其余摆编辑器的预览条与画布。bForce = applyPanels 刚把所有部件摘下藏起，必须重摆；否则只在「装不装配 / 哪个装配工位」变了时才动——
// 预览条里是原生 HALCON 窗口，每次换工位都藏一下再显示会闪
void RunWindow::placeSetupCenter(bool bForce) {
    if (!m_pFlowCanvas || AppMode::instance().mode() != AppMode::Mode::Setup) return;   // 20261010 ZJH 只管接管了编辑器的调机态
    if (m_bHoldSetupPlace) {        // 20261103 ZJH P5 重铺中途（左栏临时选回第一个工位）：不摆，reloadStations 放开后摆一次
        m_bHeldForce = m_bHeldForce || bForce;   // 20261104 ZJH 评审 4：记下挡掉的这次强不强制
        return;
    }
    if (setupCoverPage()) return;   // 20261011 ZJH Q2c-T9 / Q2e-T6：模板制作页 / 向导页占着整块：工作台的格子不摆
    const QString strStation = m_pRail ? m_pRail->currentStation() : QString();         // 20261010 ZJH 当前工位（与编辑区同一个来源）
    const vision::StationDef* pDef = m_solution.station(strStation);                     // 20261010 ZJH 它的定义
    assembly::AssemblyDef def;                                                           // 20261010 ZJH 装配定义（读坏了按普通工位摆）
    const bool bAsm = pDef && vision::isAssemblyStation(*pDef) && assembly::assemblyDefOf(*pDef, &def, nullptr);  // 20261031 ZJH 这个工位是不是读得出定义的装配工位
    if (bAsm) m_pAsmBoard->setCameraNames(m_solution.cameras.keys());   // 20261010 ZJH Q1-14：拍照位置表的相机候选 = 方案里的相机
    syncAsmInspectorTab(bAsm, strStation, def);   // 20261011 ZJH Q2a-T8：右栏「检查器」页按工位加 / 摘
    // 20261011 ZJH Q2b：检测工位走 MERLIC 两栏（整套另摆）；从装配工位换过来才要重摆。没有工具流程 / 工作区（不该发生）就不动
    if (!bAsm) {
        // 20261104 ZJH P5-2 评审 2：对位就地开着的模板收起（不然回到对位工位时按检测那边的条目摆回下四行）
        closeAlignTemplate();
        m_bAsmTplPlaced = false;
        if (!m_bInspectionLayout && m_pFlowToolFlow && m_pFlowWorkspace) placeSetupLayout();  // 20261031 ZJH 原来是装配排法才重摆成检测两栏
        // 20261103 ZJH U4 评审 1：检测 → 检测换工位不重摆，编辑区重建画布时同名工具静默选回（不发选中变了）——这里补对齐一次，模板页跟到新工位那一条
        syncTemplateEmbed();
        syncBenchSelection();    // 20261103 ZJH S1a：同理——右栏上块、「最近一次」、图集带跟到新工位的选中
        return;                  // 20261031 ZJH 检测工位到此为止
    }
    if (m_bInspectionLayout) {   // 20261011 ZJH Q2b：从检测工位换到装配工位：整套重摆（左右两栏也要换回去）
        placeSetupLayout();      // 20261031 ZJH 整套重摆
        return;                  // 20261031 ZJH 重摆里已摆好中央
    }
    // 20261103 ZJH P5：六步页对着这个工位（同一个工位只读回、不换步；换了工位停在第一个没做完的一步）
    if (m_pAsmWizard) {
        QScopedValueRollback<bool> openGuard(m_bOpeningAsm, true);   // 20261104 ZJH 评审 1：换工位会先生效上一个工位的改动，那一跳的重铺不在这里面摆
        m_pAsmWizard->openStation(strStation);
    }
    // 20261109 ZJH CPK 统计 P2：④ 页底的 CPK 设置跟着这个对位工位（同一个不重填）、按「改参数」权限设只读
    syncCpkSettingsStation(m_pCpkSettingsAsm, strStation);
    if (m_bCenterRedo) {            // 20261104 ZJH 上面那一跳重铺过：部件可能被摘下、左栏可能换过——按此刻强制重摆一次（这一次同工位不再生效什么）
        m_bCenterRedo = false;
        m_bHeldForce = true;
        replayHeldPlace();
        return;
    }
    const bool bSteps = m_pAsmWizard && m_pAsmRail;   // 20261103 ZJH 接了六步页：三栏排法（没接——无头宿主 / 老用例：照旧阶段板 + 追踪占中间）
    const bool bRun = bSteps && m_pAsmWizard->currentStep() == AsmStep::Run;   // 20261103 ZJH 在「⑥ 运行」：中间是六步页一行 + 阶段板 + 追踪
    // 20261104 ZJH P5-2 就地的模板只属于开它的那个对位工位、只在 ②③ 那一页下面：换了工位 / 进了节点工作区 / 到了 ⑥ 就收
    if (!m_strAlignTplOwner.isEmpty() && (strStation != m_strAlignTplOwner || m_bAsmNodeView || bRun || !bSteps)) closeAlignTemplate();
    const bool bTpl = bSteps && !m_strAlignTplOwner.isEmpty() && m_pTemplatePage;   // 20261104 ZJH 六步页下面摆模板页
    // 20261010 ZJH 不强制、而且是同一个装配工位、摆法也没变：不动
    if (!bForce && m_bAsmPlaced && strStation == m_strAsmPlaced && bRun == m_bAsmRunPlaced && bTpl == m_bAsmTplPlaced) {
        m_pAsmBoard->setStation(strStation, def);   // 20261010 ZJH 定义可能改过（拍照位置表）：阶段板跟上
        return;  // 20261031 ZJH 中央不重摆
    }
    if (m_bAsmNodeView && strStation != m_strAsmPlaced) resetAsmNodeView();   // 20261021 ZJH Q17-P4：换了装配工位——回阶段板
    // 20261010 ZJH 先摘下藏起，再摆（removeWidget 不动父子关系）
    // 20261021 ZJH Q17-P4：工作区也在这一格里轮换（节点工作区 ⇄ 阶段板 + 追踪）；20261103 ZJH P5 六步页也在这一格
    // 20261104 ZJH P5-2 模板页上回摆在这里、或这回要摆，也一起摘（不在这里时不碰它：它可能正做别的页）
    QWidget* pTplCell = (bTpl || m_bAsmTplPlaced) ? static_cast<QWidget*>(m_pTemplatePage.data()) : nullptr;
    for (QWidget* w : {m_pFlowCanvas, static_cast<QWidget*>(m_pAsmBoard), static_cast<QWidget*>(m_pAsmTrace), m_pFlowWorkspace,
                       static_cast<QWidget*>(m_pAsmWizard.data()), pTplCell}) {
        if (!w) continue;  // 20261031 ZJH 没建的跳过
        m_pPanelGrid->removeWidget(w);          // 20261031 ZJH 从格子布局里摘下
        w->hide();         // 20261031 ZJH 先藏起
    }
    m_pAsmBoard->setStation(strStation, def);   // 20261010 ZJH 阶段板换到这个装配工位
    // 20261021 ZJH Q17-P4（设计 R4，方案 A）：右栏拿掉，中间通到右边；20261103 ZJH P5 三栏排法左栏 3 列，中间从第 3 列起
    const int nCol = bSteps ? 3 : 2;            // 20261103 ZJH 中间从第几列起
    const int nCols = bSteps ? kBenchCols : 12 - nCol;   // 20261103 ZJH 中间几列（20261104 ZJH P5-3 六步排法同检测：中间 7 列、右 2 列整页右栏）
    if (m_bAsmNodeView && m_pFlowWorkspace) {
        m_pPanelGrid->addWidget(m_pFlowWorkspace, kSetupBarRows, nCol, kLayoutRows - kSetupBarRows, nCols);   // 20261021 ZJH 节点工作区占满中间
        m_pFlowWorkspace->show();  // 20261031 ZJH 显示节点工作区
    } else if (bSteps && !bRun) {  // 20261103 ZJH P5 ①–⑤：六步页占满中间
        // 20261104 ZJH P5-2 就地开着模板：六步页上三行（步骤条 + 那排卡），模板页下面四行
        const int nWizRows = bTpl ? kAlignTplTopRows : kLayoutRows - kSetupBarRows;   // 20261104 ZJH 六步页这回占几行（开着模板时见 kAlignTplTopRows）
        // 20261104 ZJH P5-5：开着模板时右栏整列让出来（藏起，见本函数末尾）——它的最小高度（最近一次的表约 450 px）把上面几行撑高、模板页被压到
        // 自己的最小高度，大图只剩约 160 px；六步页与模板页都通到右边
        const int nTplCols = (bTpl && m_pSideColumn) ? nCols + kSideCols : nCols;   // 20261104 ZJH 有右栏才有得让
        m_pPanelGrid->addWidget(m_pAsmWizard, kSetupBarRows, nCol, nWizRows, nTplCols);
        m_pAsmWizard->show();      // 20261103 ZJH 显示六步页
        if (bTpl) {                // 20261104 ZJH 模板页接在下面（只做 removeWidget / addWidget，不换父：预览条嵌着原生 HALCON 窗口）
            // 20261104 ZJH P5 走查：模板页通到右边——中间 7 列时模板图右边的参数栏被挤成一字一行；同设计 §3「选中模板类工具时右栏放宽」
            m_pPanelGrid->addWidget(m_pTemplatePage, kSetupBarRows + nWizRows, nCol, kLayoutRows - kSetupBarRows - nWizRows, nTplCols);
            m_pTemplatePage->show();   // 20261104 ZJH 露出
            QPointer<TemplatePage> pPage = m_pTemplatePage;   // 20261104 ZJH 露面之后再刷（布局落定、预览条有了尺寸），同检测工位就地那一路
            QTimer::singleShot(0, this, [this, pPage] {
                if (pPage && !m_strAlignTplOwner.isEmpty() && pPage->isVisible()) pPage->activate();   // 20261104 ZJH 还开着才刷
            });
        }
    } else {                       // 20261031 ZJH 摆阶段板与追踪（⑥ 运行时上面先摆六步页一行）
        int nRow = kSetupBarRows;  // 20261103 ZJH 从顶栏下面一行起
        if (bRun) {                // 20261103 ZJH P5 ⑥：六步页只占一行（步骤条、还差什么、精度体检）
            m_pPanelGrid->addWidget(m_pAsmWizard, nRow, nCol, 1, nCols);
            m_pAsmWizard->show();  // 20261103 ZJH 显示六步页
            ++nRow;                // 20261103 ZJH 下面接阶段板
        }
        m_pPanelGrid->addWidget(m_pAsmBoard, nRow, nCol, kSetupImageRows, nCols);                         // 20261031 ZJH 阶段板占上半
        m_pPanelGrid->addWidget(m_pAsmTrace, nRow + kSetupImageRows, nCol, kLayoutRows - nRow - kSetupImageRows, nCols);  // 20261031 ZJH 工步追踪占下半
        m_pAsmBoard->show();                     // 20261031 ZJH 显示阶段板
        m_pAsmTrace->show();                     // 20261031 ZJH 显示追踪面板
    }
    m_bAsmPlaced = true;                         // 20261010 ZJH 记下此刻的摆法
    m_strAsmPlaced = strStation;                 // 20261031 ZJH 记下摆的是哪个装配工位
    m_bAsmRunPlaced = bRun;                      // 20261103 ZJH P5 记下按不按 ⑥ 摆的
    m_bAsmTplPlaced = bTpl;                      // 20261104 ZJH P5-2 记下摆没摆模板页
    // 20261104 ZJH P5 走查：整页右栏跟着——就地开着模板时让出来，收了回满高（同检测排法那一格 (1,10,7,2)）。
    // 20261104 ZJH P5-5：原来开着模板时缩到上三行，它约 450 px 的最小高度撑高了上面几行（见上面六步页那一段）——改成整列藏起，收了再露。
    // 判据不再看「露没露着」：藏起的是这里自己，收模板时还要靠这一句摆回来（对位三栏排法里右栏一直在用，见 placeSetupLayout）
    if (bSteps && m_pSideColumn) {
        m_pPanelGrid->removeWidget(m_pSideColumn);   // 20261104 ZJH 先摘再摆（不留两项）
        if (bTpl) {                                  // 20261104 ZJH 开着模板（bTpl 已排除 ⑥ 与节点工作区）：整列让给六步页与模板页
            m_pSideColumn->hide();
        } else {                                     // 20261104 ZJH 没开模板：满高摆回、露出
            const bool bWasHidden = m_pSideColumn->isHidden();   // 20261104 ZJH 评审 L5：开着模板时藏过（藏着时「最近一次」不刷）
            m_pPanelGrid->addWidget(m_pSideColumn, kSetupBarRows, 3 + kBenchCols, kLayoutRows - kSetupBarRows, kSideCols);
            m_pSideColumn->show();
            if (bWasHidden) refreshRecentRuns();     // 20261104 ZJH 露出这一刻按此刻的流程与简报补算（同 placeSetupLayout 露出右栏那一处）
        }
    }
}

// 20261031 ZJH 调机态整块布局：子页占满时只摆子页，否则按检测工位两栏或装配工位排法摆
void RunWindow::placeSetupLayout() {
    if (!m_pFlowCanvas || AppMode::instance().mode() != AppMode::Mode::Setup) return;   // 20261011 ZJH 只管接管了编辑器的调机态
    if (m_bHoldSetupPlace) {        // 20261103 ZJH P5 重铺中途：不翻排法（见 reloadStations）
        m_bHeldLayout = true;       // 20261104 ZJH 评审 4：记下挡掉过整套布局
        return;
    }
    // 20261011 ZJH Q2c-T9：子页「模板制作」——工作台的部件统统摘下藏起，模板制作页占满整块（12 × kLayoutRows）；
    // 切回工作台时下面照旧按工位类型摆。都只做 removeWidget / addWidget，不换父（两边的预览条都嵌着原生 HALCON 窗口）
    for (QWidget* w : {static_cast<QWidget*>(m_pTemplatePage.data()), static_cast<QWidget*>(m_pAsmWizard.data()),
                       static_cast<QWidget*>(m_pPrecisionPage.data()), static_cast<QWidget*>(m_pUiDesigner.data()),
                       static_cast<QWidget*>(m_pRecipePage.data()), m_devicePage.p.data()}) {   // 20261027 ZJH P2-h3 加设备页；20261011 ZJH Q2e-T6：子页先摘下藏起；20261012 ZJH Q6-T7 加体检页；20261019 ZJH Q14a 加界面设计页；20261027 ZJH P2-h1 加配方管理页
        if (!w) continue;  // 20261031 ZJH 没建的跳过
        m_pPanelGrid->removeWidget(w);          // 20261031 ZJH 从格子布局里摘下
        w->hide();         // 20261031 ZJH 藏起
    }
    if (QWidget* pCover = setupCoverPage()) {   // 20261011 ZJH Q2e-T6：模板制作页 / 向导页占满整块
        closeAlignTemplate();   // 20261104 ZJH P5-2 盖着整页时对位就地的模板收起（模板页可能就是这张盖页）
        m_bAsmTplPlaced = false;   // 20261104 ZJH 回工作台时中间重摆
        // 20261031 ZJH 工作台的部件统统摘下藏起，给子页让出整块
        for (QWidget* w : {static_cast<QWidget*>(m_pVerdict), static_cast<QWidget*>(m_pNav), m_pFlowToolBox, m_pFlowBar, m_pFlowCanvas, m_pFlowToolFlow,
                           m_pFlowWorkspace, static_cast<QWidget*>(m_pAsmBoard), static_cast<QWidget*>(m_pAsmTrace), m_pFlowProps,
                           static_cast<QWidget*>(m_pSetupPanels), static_cast<QWidget*>(m_pStationList),   // 20261024 ZJH P2-a3：工位列表也让位
                           static_cast<QWidget*>(m_pAsmRail.data()),   // 20261103 ZJH P5 对位主干也让位
                           static_cast<QWidget*>(m_pSideColumn), m_bStepPagesInTabs ? static_cast<QWidget*>(m_pImageSet) : nullptr,   // 20261103 ZJH S1a：整页右栏、图集带也让位
                           static_cast<QWidget*>(m_pJudgePage), static_cast<QWidget*>(m_pOutputPage), static_cast<QWidget*>(m_pRunPage)}) {   // 20261103 ZJH S1b：三个步骤页也让位（回工作台时按 m_pStepPageOn 再摆）
            if (!w) continue;  // 20261031 ZJH 没建的跳过
            m_pPanelGrid->removeWidget(w);  // 20261031 ZJH 摘下
            w->hide();                      // 20261031 ZJH 藏起
        }
        m_bImageSetPlaced = false;     // 20261103 ZJH S1a：图集带摘了
        setImageStripShown(false);     // 20261104 ZJH P3a：图下那一条也藏（工作区回原样子）
        setTemplateSideOnColumn(false);   // 20261104 ZJH P3b：整页右栏摘了——模板页的右栏收回（整页做要它自己的右栏）
        m_pPanelGrid->addWidget(pCover, 0, 0, kLayoutRows, 12);  // 20261031 ZJH 子页占满 12 列全部行
        pCover->show();                // 20261031 ZJH 显示子页
        m_bInspectionLayout = false;   // 20261011 ZJH 切回工作台时整套重摆
        m_bAsmPlaced = false;          // 20261031 ZJH 装配中央格也要重摆
        m_strAsmPlaced.clear();        // 20261031 ZJH 忘掉摆过哪个装配工位
        syncTemplateEmbed();   // 20261103 ZJH U4：盖着整页时不就地（模板页做盖页时回整页的样子）
        // 20261103 ZJH 评审 6：整页做时页顶总有返回（生产态现场改模板清过它、跨态回来也补上；没「模板制作」页签了，不给返回就只能点「工作台」）
        if (pCover == m_pTemplatePage.data() && m_strTplInPlace.isEmpty()) m_pTemplatePage->setBackButton(m_bTplBackToAlign ? tr("返回对位") : tr("返回工作台"));   // 20261103 ZJH P5
        if (pCover == m_pTemplatePage.data()) {               // 20261031 ZJH 子页是模板制作页
            QPointer<TemplatePage> pPage = m_pTemplatePage;   // 20261011 ZJH 露面之后再刷（布局落定、预览条有了尺寸）
            // 20261031 ZJH 下一拍页面还在就激活它
            QTimer::singleShot(0, this, [pPage] {
                if (pPage) pPage->activate();                 // 20261031 ZJH 页面还在才激活
            });
        }
        return;  // 20261031 ZJH 子页摆完
    }
    const QString strStation = m_pRail ? m_pRail->currentStation() : QString();  // 20261031 ZJH 当前工位
    const vision::StationDef* pDef = m_solution.station(strStation);             // 20261031 ZJH 它的定义
    assembly::AssemblyDef def;  // 20261031 ZJH 装配定义
    const bool bAsm = pDef && vision::isAssemblyStation(*pDef) && assembly::assemblyDefOf(*pDef, &def, nullptr);  // 20261031 ZJH 是不是读得出定义的装配工位
    const bool bInspection = !bAsm && m_pFlowToolFlow && m_pFlowWorkspace;   // 20261011 ZJH 检测工位（或空工位）：MERLIC 两栏
    // 20261011 ZJH 本函数管的部件先统统摘下藏起，再按类型摆（removeWidget 不动父子关系；预览条在工作区里，跟着工作区走）
    for (QWidget* w : {static_cast<QWidget*>(m_pVerdict), static_cast<QWidget*>(m_pNav), m_pFlowToolBox, m_pFlowBar, m_pFlowCanvas, m_pFlowToolFlow,
                       m_pFlowWorkspace, static_cast<QWidget*>(m_pAsmBoard), static_cast<QWidget*>(m_pAsmTrace), static_cast<QWidget*>(m_pStationList),
                       static_cast<QWidget*>(m_pAsmRail.data()),   // 20261103 ZJH P5 对位主干
                       static_cast<QWidget*>(m_pSideColumn), m_bStepPagesInTabs ? static_cast<QWidget*>(m_pImageSet) : nullptr,   // 20261103 ZJH S1a：整页右栏、图集带
                       static_cast<QWidget*>(m_pJudgePage), static_cast<QWidget*>(m_pOutputPage), static_cast<QWidget*>(m_pRunPage)}) {   // 20261103 ZJH S1b：三个步骤页
        if (!w) continue;  // 20261031 ZJH 没建的跳过
        m_pPanelGrid->removeWidget(w);  // 20261031 ZJH 摘下
        w->hide();                      // 20261031 ZJH 藏起
    }
    m_bImageSetPlaced = false;   // 20261103 ZJH S1a：图集带摘了（检测排法下面 placeTemplateCell 按选中再摆）
    if (m_pAsmStrip) m_pAsmStrip->hide();   // 20261104 ZJH P5-3 六步步骤条先藏（对位三栏再露）
    setImageStripShown(false);   // 20261104 ZJH P3a：图下那一条也藏（装配排法的节点工作区不要它）
    refreshSetupStationList();   // 20261024 ZJH P2-a3：左栏工位列表按方案重灌、选中当前工位
    m_bInspectionLayout = bInspection;                       // 20261031 ZJH 记下此刻是不是检测两栏
    if (bInspection && m_bAsmNodeView) resetAsmNodeView();   // 20261021 ZJH Q17-P4：从装配节点工作区换到检测工位——工作区回普通样子
    m_pNav->setCompact(false);   // 20261011 ZJH 检测工位：五步改成右栏顶上一行的紧凑条（20261021 ZJH Q17-P3：检测工位不再摆五步，紧凑条不用了）
    if (bInspection) {           // 20261031 ZJH 检测工位：两栏排法
        // 20261021 ZJH Q17-P3（设计 R3，用户 10-21 定方案 A）：右栏拿掉——参数在工作区页签上改、结果在工作区说明栏、
        // 判定在编辑器顶栏右侧小块、图集 / 上下限进工具流程区页签；属性面板与页签容器留着不上屏（取舍 D-c：图上框选、训练按钮仍以它为承载）
        //   左 3 列：工具流程（0–4 行；页签 工具流程 / 图像源 · 图集 / 配方参数和结果 / 上下限）/ 工具库（5–7 行）
        //   右 9 列：编辑器顶栏（0 行，右侧判定小块）/ 工具工作区（1–7 行）
        // 下面 10-10 那段是 Q17 之前三栏的排法，留作查因
        // 20261011 ZJH 用户 10-10 定的 MERLIC 两栏（原型第 7 版）：
        //   左 3 列：工具流程（0–4 行）/ 工具库（5–7 行）
        //   中 6 列：编辑器顶栏（0 行）/ 工具工作区（1–7 行，图像在工作区中间）
        //   右 3 列：五步紧凑条（0 行，44 px）/ 判定块（1–2 行）/ 页签或第 ② ④ 步面板（3–7 行，placeSetupRightColumn 摆）
        // 20261024 ZJH P2-a3（原型 v13 leftCol）：左栏顶上 2 行放工位列表（工位数现场加减），工具流程让出 2 行（0–4 → 2–4）
        m_pPanelGrid->addWidget(m_pStationList, 0, 0, kStationListRows, 3);
        m_pPanelGrid->addWidget(m_pFlowToolFlow, kStationListRows, 0, 5 - kStationListRows, 3);          // 20261031 ZJH 工具流程在工位列表下面
        if (auto* pView = qobject_cast<ToolFlowView*>(m_pFlowToolFlow); pView && m_nFlowModeBefore >= 0) {   // 20261104 ZJH P5-3 对位画布替它切过看法：还回去
            pView->setFlowMode(static_cast<ToolFlowMode>(m_nFlowModeBefore));
            m_nFlowModeBefore = -1;
            for (ToolFlowMode eM : {ToolFlowMode::List, ToolFlowMode::Canvas}) {   // 20261104 ZJH 它自己的两段露回来（对位画布里藏过）
                if (QPushButton* pSeg = pView->flowModeButton(eM)) pSeg->show();
            }
        }
        m_pPanelGrid->addWidget(m_pFlowToolBox, 5, 0, kLayoutRows - 5, 3);  // 20261031 ZJH 工具库在左下
        // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §3）：左 3 / 中 7 / 右 2——编辑器顶栏那一行照旧通到右边（9 列），
        // 工具工作区收成中间 7 列，右 2 列是整页右栏（上块参数、下块最近一次 + 工作区说明栏）
        m_pPanelGrid->addWidget(m_pFlowBar, 0, 3, kSetupBarRows, 9);                                     // 20261021 ZJH Q17-P3：6 → 9 列（右栏让出来）
        m_pPanelGrid->addWidget(m_pFlowWorkspace, kSetupBarRows, 3, kLayoutRows - kSetupBarRows, kBenchCols);   // 20261031 ZJH 工具工作区占中间主体（20261103 ZJH S1a：9 → 7 列；选中图像源时 placeTemplateCell 再让出下面 2 行）
        for (QWidget* w : {static_cast<QWidget*>(m_pStationList), m_pFlowToolFlow, m_pFlowToolBox, m_pFlowBar, m_pFlowWorkspace}) w->show();   // 20261021 ZJH 五步与大判定块不摆
        // 20261103 ZJH S1b（设计 §3 第二行、§4 P1「步骤条行」）：编辑器顶栏那一行改成「步骤条 + 右端按钮」——检测模式藏方案标签、工位下拉、新建装配、精度体检、添加工具；
        // 「添加工具…」挪到工具库标题条
        if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar)) pBar->setInspectionMode(true);   // 20261103 ZJH 顶栏检测模式
        m_pStationList->setMenuMode(true);   // 20261104 ZJH P1 评审第 4 条：检测排法才是「加工位 ▾」菜单（顶栏藏着的「新建装配工位」并进这里）
        if (auto* pBox = qobject_cast<ToolBox*>(m_pFlowToolBox)) {
            pBox->setAddToolShown(true);      // 20261103 ZJH 工具库标题条露「添加工具…」
            pBox->setQuickToolsShown(true);   // 20261104 ZJH S2（设计 §4 P1「左栏」）：标题条下露一排常用签（点一下插在选中工具后面）
        }
        if (m_pStepBar) m_pStepBar->show();                                                        // 20261103 ZJH 步骤条露
        if (m_pSideColumn) {   // 20261103 ZJH S1a：整页右栏（接了编辑器才有）
            setSideTabsOnColumn(true);   // 20261103 ZJH 说明栏交到右栏下块、「最近一次」露
            m_pPanelGrid->addWidget(m_pSideColumn, kSetupBarRows, 3 + kBenchCols, kLayoutRows - kSetupBarRows, kSideCols);   // 20261103 ZJH (1,10,7,2)
            m_pSideColumn->show();       // 20261103 ZJH 露出
            refreshRecentRuns();         // 20261104 ZJH P1 评审第 3 条：右栏没露时「最近一次」不跟着算——露出这一刻按此刻的流程与简报补算一次
        }
        syncAsmInspectorTab(false, strStation, def);   // 20261011 ZJH 检查器页只属于装配工位
        m_bAsmPlaced = false;  // 20261031 ZJH 不是装配排法
        m_strAsmPlaced.clear();                        // 20261031 ZJH 忘掉摆过哪个装配工位
        syncTemplateEmbed();   // 20261103 ZJH U4：选中的有模板就地做（换工位、回工作台都走这里）
        placeTemplateCell();   // 20261103 ZJH 上面摆回了工作区：就地着的话换成模板页（20261103 ZJH S1a：选中图像源时下面摆图集带）
        syncBenchSelection();  // 20261103 ZJH S1a：右栏上块露 / 藏、「最近一次」选中行
    } else {                   // 20261031 ZJH 装配工位排法
        // 20260930 ZJH 调机界面改版（装配工位沿用）：左 2 列判定块 / 五步 / 工具目录；中 7 列顶栏 + 阶段板 + 工步追踪；右 3 列页签
        // 20261021 ZJH Q17-P4（设计 R4，用户 10-21 定方案 A）：右栏、大判定块、五步都拿掉——判定在编辑器顶栏右侧小块、检查器在节点工作区说明栏；
        //   左 2 列：工具库（0–7 行，挂卡槽从这里拖）
        //   右 10 列：编辑器顶栏（0 行）/ 阶段板 + 工步追踪（1–7 行；点卡片换成那个节点的工作区，见 placeSetupCenter）
        // 20261024 ZJH P2-a3：左栏顶上 2 行放工位列表，工具库让出 2 行
        // 20261104 ZJH P5-3 评审 1：接了六步页的对位工位同检测骨架（下面对位分支交出说明栏、检测模式、「加工位 ▾」）；这三样只给老排法复位——
        // 不先收再交：「最近一次」是当前页时收回会被切到「快速信息」，交出去也切不回来
        const bool bAlignSteps = m_pAsmWizard && m_pAsmRail;   // 20261104 ZJH 对位三栏
        if (!bAlignSteps) setSideTabsOnColumn(false);   // 20261103 ZJH S1a：装配排法不动——说明栏收回工作区（图像右边）、「最近一次」藏，整页右栏上面已摘下藏起
        setTemplateSideOnColumn(false);   // 20261104 ZJH P3b：装配排法不就地——模板页的右栏收回（下面 syncTemplateEmbed 也会收，这里先收：右栏已摘下）
        // 20261104 ZJH 合并 ui-field-layout：对位三栏就地开模板时也不交出——整页右栏整列让开（P5-5），模板页带着自己的右栏
        // 20261103 ZJH S1b：装配排法照旧——顶栏回旧样子（方案标签、工位下拉、新建装配、精度体检、添加工具按各自的规则回来）、步骤条藏、工具库标题条不露「添加工具…」；
        // 步骤页上面已摘下藏起，切回检测工位时先看工作区
        if (auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar)) pBar->setInspectionMode(bAlignSteps);   // 20261103 ZJH 顶栏旧样子（20261104 ZJH 对位三栏：检测模式）
        m_pStationList->setMenuMode(bAlignSteps);   // 20261104 ZJH P1 评审第 4 条：老排法——「加工位」点一下直接开加工位框（新建装配工位只在顶栏那一份）；对位三栏：「加工位 ▾」菜单
        if (auto* pBox = qobject_cast<ToolBox*>(m_pFlowToolBox)) {
            pBox->setAddToolShown(false);      // 20261103 ZJH 「添加工具…」回顶栏
            pBox->setQuickToolsShown(false);   // 20261104 ZJH S2：装配排法不露常用签（工具库照旧，挂卡槽从树里拖）
        }
        if (m_pStepBar) m_pStepBar->hide();                                                        // 20261103 ZJH 步骤条藏
        m_pStepPageOn = nullptr;                                                                   // 20261103 ZJH 不在步骤页上
        syncSideStepNote();                                                                        // 20261104 ZJH P2b：右栏上块的步骤页那一句收掉
        if (bAlignSteps) {   // 20261103 ZJH P5（设计 §5）：左栏工位列表 + 对位主干，中间六步页
            // 20261104 ZJH P5-3（设计 §3 / §5「放进同一个三栏骨架」）：顶栏那一行同检测——六步步骤条 + 右端按钮（上面已进检测模式：藏方案标签、工位下拉、
            // 新建装配、精度体检、添加工具——新建装配工位并进「加工位 ▾」菜单、精度体检在 ⑥）；右 2 列整页右栏（最近一次、检查器）
            if (m_pAsmStrip) m_pAsmStrip->show();   // 20261104 ZJH 六步步骤条露
            placeAlignLeft();
            if (m_pSideColumn) {   // 20261104 ZJH 整页右栏（接了编辑器才有）：同检测排法那一格 (1,10,7,2)
                setSideTabsOnColumn(true);                          // 20261104 ZJH 说明栏交到右栏下块、「最近一次」露
                m_pPanelGrid->addWidget(m_pSideColumn, kSetupBarRows, 3 + kBenchCols, kLayoutRows - kSetupBarRows, kSideCols);
                m_pSideColumn->show();                              // 20261104 ZJH 露出
                refreshRecentRuns();                                // 20261104 ZJH 露出这一刻按此刻的流程与简报补算
            }
        } else {                            // 20261103 ZJH 没接六步页（无头宿主 / 老用例）：照旧
            m_pPanelGrid->addWidget(m_pStationList, 0, 0, kStationListRows, 2);
            m_pPanelGrid->addWidget(m_pFlowToolBox, kStationListRows, 0, kLayoutRows - kStationListRows, 2);  // 20261031 ZJH 工具库在工位列表下面
            m_pPanelGrid->addWidget(m_pFlowBar, 0, 2, kSetupBarRows, 10);  // 20261031 ZJH 编辑器顶栏占右边第一行
            for (QWidget* w : {static_cast<QWidget*>(m_pStationList), m_pFlowToolBox, m_pFlowBar}) {          // 20261031 ZJH 显示左栏与顶栏
                if (w) w->show();          // 20261031 ZJH 建了才显示
            }
        }
        m_bAsmPlaced = false;          // 20261011 ZJH 中央两格强制重摆
        placeSetupCenter(true);        // 20261031 ZJH 中央按装配工位摆
        syncTemplateEmbed();           // 20261103 ZJH U4：装配排法不就地（换回整页的样子）
    }
    placeSetupRightColumn();           // 20261031 ZJH 右栏按此刻排法摆
}

// 20261103 ZJH P5（设计 §5）：对位工位调机的左栏与顶栏那一行——工位列表（上 2 行）+ 对位主干（余下），都 3 列宽；
// 编辑器顶栏从第 3 列起（20261104 ZJH P5-3：六步步骤条挂在它行首，同检测工位的步骤条那一行）。工具库在装配排法里不摆（挂卡槽在阶段板的「＋」里挑）。
// 20261104 ZJH P5-3「主干 | 画布」：画布时主干栏只剩标题行、下面是这个对位工位的流程画布
void RunWindow::placeAlignLeft() {
    // 20261104 ZJH P5-3 切主干 / 画布时也单独调：先摘再摆（同一部件在网格里不留两项）
    for (QWidget* w : {static_cast<QWidget*>(m_pStationList), static_cast<QWidget*>(m_pAsmRail.data()), m_pFlowBar, m_pFlowToolFlow}) {
        if (w) m_pPanelGrid->removeWidget(w);   // 20261104 ZJH 不在网格里时无事
    }
    m_pPanelGrid->addWidget(m_pStationList, 0, 0, kStationListRows, 3);                              // 20261103 ZJH 工位列表
    auto* pView = qobject_cast<ToolFlowView*>(m_pFlowToolFlow);   // 20261104 ZJH P5-3 工具流程（画布时摆）
    if (m_bAsmCanvas && pView) {   // 20261104 ZJH P5-3 画布：主干栏只剩标题行（「主干 | 画布」在这一行），下面是这个对位工位的流程画布
        m_pPanelGrid->addWidget(m_pAsmRail, kStationListRows, 0, 1, 3);
        m_pPanelGrid->addWidget(m_pFlowToolFlow, kStationListRows + 1, 0, kLayoutRows - kStationListRows - 1, 3);
        if (m_nFlowModeBefore < 0) m_nFlowModeBefore = static_cast<int>(pView->flowMode());   // 20261104 ZJH 记下原来的看法（离开时还回去）
        pView->setFlowMode(ToolFlowMode::Canvas);   // 20261104 ZJH 看整张图
        for (ToolFlowMode eM : {ToolFlowMode::List, ToolFlowMode::Canvas}) {   // 20261104 ZJH 评审：工具流程自己的两段藏（主干栏的「主干 | 画布」管，两套同时露会对不上）
            if (QPushButton* pSeg = pView->flowModeButton(eM)) pSeg->hide();
        }
        m_pFlowToolFlow->show();                    // 20261104 ZJH 露出
    } else {                       // 20261104 ZJH 主干：卡片占满
        if (m_pFlowToolFlow) m_pFlowToolFlow->hide();   // 20261104 ZJH 画布藏
        if (pView && m_nFlowModeBefore >= 0) {          // 20261104 ZJH 替它切过看法：还回去
            pView->setFlowMode(static_cast<ToolFlowMode>(m_nFlowModeBefore));
            m_nFlowModeBefore = -1;
            for (ToolFlowMode eM : {ToolFlowMode::List, ToolFlowMode::Canvas}) {   // 20261104 ZJH 两段露回来（同下面检测排法那一处）
                if (QPushButton* pSeg = pView->flowModeButton(eM)) pSeg->show();
            }
        }
        m_pPanelGrid->addWidget(m_pAsmRail, kStationListRows, 0, kLayoutRows - kStationListRows, 3);      // 20261103 ZJH 对位主干
    }
    m_pPanelGrid->addWidget(m_pFlowBar, 0, 3, kSetupBarRows, 9);                                     // 20261103 ZJH 编辑器顶栏（六步步骤条、试跑、保存、判定在这一行）
    for (QWidget* w : {static_cast<QWidget*>(m_pStationList), static_cast<QWidget*>(m_pAsmRail.data()), m_pFlowBar}) {   // 20261103 ZJH 显示
        if (w) w->show();          // 20261103 ZJH 建了才显示
    }
}

// 20261104 ZJH P5-3 见头文件
void RunWindow::setAsmCanvas(bool bCanvas) {
    m_bAsmCanvas = bCanvas;                                   // 20261104 ZJH 记下
    if (m_pAsmRail) m_pAsmRail->setCanvasMode(bCanvas);       // 20261104 ZJH 主干栏的两段与卡片区跟上
    // 20261104 ZJH 此刻在对位三栏里：左栏当场重摆（不在：下回摆对位三栏时按它摆）
    if (AppMode::instance().mode() == AppMode::Mode::Setup && !m_bInspectionLayout && !setupCoverPage() && m_pAsmWizard && m_pAsmRail) placeAlignLeft();
}

// 20261104 ZJH P5-3 见头文件
void RunWindow::wireAsmStripIntoBar() {
    auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar);   // 20261104 ZJH 编辑器顶栏
    if (m_bAsmStripInBar || !pBar || !m_pAsmWizard || !m_pAsmWizard->stepStrip()) return;   // 20261104 ZJH 挂过 / 两边没到齐
    AsmStepStrip* pStrip = m_pAsmWizard->stepStrip();        // 20261104 ZJH 六步页建的那一条
    pStrip->hide();                                           // 20261104 ZJH 先藏（对位三栏才露）
    pBar->addLeadingWidget(pStrip);                           // 20261104 ZJH 换父到顶栏行首（普通部件，换这一次；六步页自己的布局里随之摘掉）
    m_pAsmStrip = pStrip;                                     // 20261104 ZJH 评审：自己也记一份（顶栏比六步页先没时不悬空）
    // 20261104 ZJH 评审 3：点了一步——正看着节点工作区就退回来（同一步时六步页不发「换了一步」：从节点工作区点当前那一步要能回来）；排队同主干卡
    connect(pStrip, &AsmStepStrip::stepClicked, this, [this] {
        if (m_bAsmNodeView) setAsmNodeView(false);   // 20261104 ZJH 退回六步页
    }, Qt::QueuedConnection);
    m_bAsmStripInBar = true;                                  // 20261104 ZJH 只挂一次
}

AsmInspector* RunWindow::asmInspector() const { return m_pAsmInspector.data(); }   // 20261011 ZJH 检查器（编辑器先销毁时为空）

// 20261031 ZJH 按是不是装配工位，在工作区说明栏露出或藏起「检查器」页并换到这个工位
void RunWindow::syncAsmInspectorTab(bool bAsm, const QString& strStation, const assembly::AssemblyDef& def) {
    // 20261021 ZJH Q17-P4（设计 R4）：右栏不上屏了——检查器挂进工作区说明栏的「检查器」页（挂一次，之后只露 / 藏）；
    // 原来是编辑器交出来的右栏页签容器里加一页 / 摘掉。编辑器没接管（老排法）：什么都不做
    ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr;
    if (!pWs || !m_pAsmInspector) return;               // 20261031 ZJH 编辑器没接管或检查器已没了
    if (!m_bInspectorInSide) {  // 20261031 ZJH 还没挂进说明栏
        pWs->addSidePage(m_pAsmInspector, tr("检查器"));   // 20261021 ZJH 换父到说明栏（只这一次）
        m_bInspectorInSide = true;                      // 20261031 ZJH 只挂一次
    }
    pWs->setSidePageShown(m_pAsmInspector, bAsm);   // 20261021 ZJH 装配工位才露
    if (bAsm) {  // 20261031 ZJH 装配工位：检查器换到它
        m_pAsmInspector->setStation(strStation, def);  // 20261031 ZJH 检查器换到这个装配工位
        if (m_pFlowEditor) m_pAsmInspector->setNode(m_pFlowEditor->currentNode());   // 20261011 ZJH 跟上编辑器此刻选中的节点
    }
}

// 20261031 ZJH 装配工位的节点工作区开或关：开时中间换成工作区，关时摆回阶段板
void RunWindow::setAsmNodeView(bool bOn) {
    // 20261104 ZJH P5-3 评审 2：对位就地的模板上正在画掩模 / 负区域——不进节点工作区（进了会收起模板、笔画丢掉），底栏说一句
    if (bOn && alignTplHasStrokes()) {
        m_pFooter->showHint(tr("模板上掩模多边形还没画完（或在等粘贴落点）：双击闭合或按 Esc 放弃再看节点"), 4000);   // 20261104 ZJH P5-6 说法跟着改
        return;
    }
    ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr;  // 20261031 ZJH 编辑器的工具工作区
    if (!pWs) return;   // 20261021 ZJH 编辑器没接管：没有节点工作区可切
    if (!bOn) {                  // 20261031 ZJH 关
        resetAsmNodeView();      // 20261021 ZJH 清状态与装配样子
        placeSetupCenter(true);  // 20261021 ZJH 摆回阶段板 + 追踪
        return;                  // 20261031 ZJH 关完
    }
    // 20261021 ZJH Q17 评审 A-8：只在装配工位、编辑器真选中了节点时进（检测排法下进了会把工作区留在装配样子）
    const QString strStationNow = m_pRail ? m_pRail->currentStation() : QString();
    const vision::StationDef* pDefNow = m_solution.station(strStationNow);  // 20261031 ZJH 此刻工位的定义
    if (!pDefNow || !vision::isAssemblyStation(*pDefNow) || m_pFlowEditor->currentNode().isEmpty()) return;  // 20261031 ZJH 不是装配工位或没选节点：不进
    m_bAsmNodeView = true;           // 20261031 ZJH 标记在看节点工作区
    pWs->setAssemblyMode(true);                                   // 20261021 ZJH 主干结构锁定的样子
    m_pFlowEditor->setAssemblyNodeView(true);                     // 20261021 ZJH Q17 交测后用户 21:31：藏掉用不着的 ROI / 取样 / 调优与试跑按钮
    pWs->setBackButton((m_pAsmWizard && m_pAsmRail) ? tr("返回对位") : tr("阶段板"));   // 20261028 ZJH P3-b：‹ 由工作区返回按钮的图标表示（20261104 ZJH P5-3 六步排法回六步页）
    if (m_pAsmInspector && pWs->sidePageShown(m_pAsmInspector)) pWs->showSidePage(m_pAsmInspector);   // 20261021 ZJH 说明栏翻到检查器
    placeSetupCenter(true);   // 20261021 ZJH 中间换成工作区
    refreshAsmNodeExtras();   // 20261031 ZJH 填摘要与拍照位置图
}

// 20261031 ZJH 撤掉节点工作区的装配样子与状态，预览条收回
void RunWindow::resetAsmNodeView() {
    m_bAsmNodeView = false;              // 20261031 ZJH 不在看节点工作区
    m_vecAsmShotPositions.clear();       // 20261031 ZJH 清空拍照位置候选
    if (ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr) {  // 20261031 ZJH 有工作区就恢复它的样子
        pWs->setAssemblyMode(false);     // 20261021 ZJH 回普通工作区的样子
        pWs->setBackButton(QString());   // 20261031 ZJH 去掉返回按钮
        pWs->setImageChoices({}, -1);    // 20261031 ZJH 去掉图位选择
        pWs->setExtraInfo({});           // 20261031 ZJH 去掉快速信息
    }
    if (m_pFlowEditor) m_pFlowEditor->unpinPreview();   // 20261021 ZJH 预览条收回
    if (m_pFlowEditor) m_pFlowEditor->setAssemblyNodeView(false);   // 20261021 ZJH Q17 交测后：ROI / 取样 / 调优与试跑按钮回来
}

// 20261031 ZJH 刷新节点工作区的快速信息与拍照位置图：拍照工步列出可选位置并钉上那一轮的图
void RunWindow::refreshAsmNodeExtras() {
    ToolWorkspace* pWs = m_pFlowEditor ? m_pFlowEditor->toolWorkspace() : nullptr;  // 20261031 ZJH 编辑器的工具工作区
    if (!pWs || !m_bAsmNodeView) return;   // 20261021 ZJH 不在节点工作区
    const QString strStation = m_pRail ? m_pRail->currentStation() : QString();   // 20261021 ZJH 当前装配工位
    const vision::StationDef* pDef = m_solution.station(strStation);              // 20261031 ZJH 当前工位的定义
    assembly::AssemblyDef def;             // 20261031 ZJH 装配定义
    const bool bAsm = pDef && vision::isAssemblyStation(*pDef) && assembly::assemblyDefOf(*pDef, &def, nullptr);  // 20261031 ZJH 是不是读得出定义的装配工位
    const QString strNode = m_pFlowEditor->currentNode();   // 20261021 ZJH 工作区此刻的节点
    // 20261021 ZJH 快速信息：卡片同款的本轮摘要（阶段板藏着时不轮询，先取一次）
    if (m_pAsmBoard && bAsm) m_pAsmBoard->refreshNow();
    pWs->setExtraInfo(m_pAsmBoard && bAsm ? m_pAsmBoard->cardLines(strNode) : QStringList());  // 20261031 ZJH 填卡片同款的本轮摘要
    // 20261021 ZJH 图位：拍照工步列它拍的各拍照位置（用途对得上的），钉上所选位置工位这一轮的记录；别的工步不钉
    m_vecAsmShotPositions.clear();
    QStringList lstChoices;   // 20261021 ZJH 位置名
    const vision::FlowNode* pNode = bAsm ? pDef->flow.node(strNode) : nullptr;   // 20261031 ZJH 工作区此刻那个节点的定义
    if (pNode && pNode->strType == QLatin1String(assembly::kTypeCapture)) {      // 20261031 ZJH 是拍照工步
        const int nRole = pNode->params.value(QStringLiteral("role")).toInt();   // 20261021 ZJH 0 目标 / 1 对象 / 3 料（同 AsmCaptureTool::run）
        const assembly::AsmRole eRole = nRole == 1 ? assembly::AsmRole::Object : (nRole == 3 ? assembly::AsmRole::Part : assembly::AsmRole::Target);  // 20261031 ZJH 用途数字转成角色
        for (const assembly::AsmPosition& pos : def.vecPositions) {              // 20261031 ZJH 逐个拍照位置
            // 20261027 ZJH P2-g 评审次要 4：拍对象那一拍也拍目标+对象
            if (pos.eRole != eRole && !(eRole == assembly::AsmRole::Object && pos.eRole == assembly::AsmRole::TargetRef)) continue;
            m_vecAsmShotPositions.push_back(pos);  // 20261031 ZJH 记下这个位置
            lstChoices << pos.strName;             // 20261031 ZJH 候选名
        }
    }
    if (lstChoices.isEmpty()) {   // 20261021 ZJH 不是拍照工步：不列、不钉
        pWs->setImageChoices({}, -1);  // 20261031 ZJH 去掉图位选择
        m_pFlowEditor->unpinPreview();  // 20261031 ZJH 预览条不钉图
        return;                        // 20261031 ZJH 不是拍照工步到此为止
    }
    m_nAsmShotChoice = std::clamp(m_nAsmShotChoice, 0, static_cast<int>(lstChoices.size()) - 1);   // 20261021 ZJH 换了工步：钳进范围
    pWs->setImageChoices(lstChoices, m_nAsmShotChoice);  // 20261031 ZJH 列出候选并选中当前那个
    const assembly::AsmPosition& pos = m_vecAsmShotPositions.at(m_nAsmShotChoice);   // 20261031 ZJH 选中的拍照位置
    m_pFlowEditor->pinPreview(m_mapLatest.value(pos.strStation), pos.strMarkNode);   // 20261021 ZJH 没跑过 = 空记录（画面清空）
}

// 20261031 ZJH 调机态右栏：把属性页签与步骤面板都摘下藏起，右栏不再上屏
void RunWindow::placeSetupRightColumn() {
    // 只管「接管了编辑器的调机态」那一种排法；老排法（无头 / 测试宿主）右栏本来就是 m_pSetupPanels
    if (!m_pFlowCanvas || AppMode::instance().mode() != AppMode::Mode::Setup) return;
    if (setupCoverPage()) return;   // 20261011 ZJH Q2c-T9 / Q2e-T6：模板制作页 / 向导页占着整块：右栏不摆
    // 两个都先从布局里摘下来再摆一个回去：同一个部件往同一个布局里 addWidget 两次会多出一个布局项
    for (QWidget* w : {m_pFlowProps, static_cast<QWidget*>(m_pSetupPanels)}) {
        if (!w) continue;           // 20261031 ZJH 没建的跳过
        m_pPanelGrid->removeWidget(w);  // 20261031 ZJH 从格子布局里摘下
        w->hide();                      // 20261031 ZJH 藏起
    }
    // 20261021 ZJH Q17-P3 / P4（设计 R3 / R4）：检测工位与装配工位都没有右栏了——两块都藏着（属性面板仍是框选 / 训练的承载，取舍 D-c）；
    // 原来按步摆（②④ 步摆步骤面板、其余摆属性页签，检测工位只占 3–7 行）。图集 / 上下限挪进了工具流程区页签
}

// 20261031 ZJH 按五步导航当前步刷新调机步骤面板：图集、上下限总表露不露与占位说明
void RunWindow::refreshSetupPanel() {
    // 20260914 ZJH 五步各自的面板内容是 M1-T3…T6 的事。本切片把线接通、摆一句诚实的占位文字：
    // 留一片空白会让人以为界面坏了
    const SetupStep step = m_pNav->currentStep();
    // 20260915 ZJH M3-T3：第 ② 步露出图集面板，占位那句话只留给还没接面板的步
    const bool bImageStep = (step == SetupStep::Image);
    if (!m_bStepPagesInTabs) m_pImageSet->setVisible(bImageStep);   // 20261021 ZJH Q17-P3：挪进工具流程页签之后露不露归页签管
    // 20260925 ZJH B8：第 ④ 步露出上下限总表；进这一步时按当前工位重建（快照：SPC 一改限就清零，开着的表不跟着变）
    const bool bJudgeStep = (step == SetupStep::Judge);
    if (!m_bStepPagesInTabs) {   // 20261021 ZJH Q17-P3：挪进页签之后由「上下限」页露出来那一刻重建（eventFilter）
        m_pLimitSheet->setVisible(bJudgeStep);  // 20261031 ZJH 只在第 ④ 步露
        if (bJudgeStep) refreshLimitSheet();  // 20261031 ZJH 进这一步时按当前工位重建总表
    }
    // 20261031 ZJH 占位说明：已接面板的两步只写标题与提示，其余补一句后续接入
    m_pSetupHint->setText(bImageStep || bJudgeStep
                              ? QStringLiteral("%1\n\n%2").arg(stepTitleOf(step), stepHintOf(step, m_pNav->facts()))
                              : tr("%1\n\n%2\n\n（这一步的面板在后续切片中接入）").arg(stepTitleOf(step), stepHintOf(step, m_pNav->facts())));
}

// 20260925 ZJH B8：图集统计按工位留一份；此刻正停在第 ④ 步就当场重建总表（刚跑完图集，最想看的就是它）
void RunWindow::setImageSetStats(const QString& strStation, const QVector<ItemStats>& vecStats) {
    m_mapImageSetStats.insert(strStation, vecStats);  // 20261031 ZJH 按工位存下这一轮图集统计
    if (m_pLimitSheet->isVisible()) refreshLimitSheet();  // 20261031 ZJH 总表开着就当场重建
    refreshStepBar();   // 20261103 ZJH S1b：上下限总表的项可能多了（图集里出现过的项）——步骤条「判定」那一步跟着
}

// 20260925 ZJH B8：按当前工位重建「④ 判定」总表。行 = 最近一条记录的检查项 ∪ 图集统计里的项（逻辑在 LimitSheet.h）
void RunWindow::refreshLimitSheet(bool bKeepMeasured) {
    m_tLimitRefresh.start();                                    // 20261102 ZJH P3-4：记下这一回刷新的时刻（节流从这里算）
    if (m_pLimitRefreshTimer) m_pLimitRefreshTimer->stop();     // 20261102 ZJH 排着的那一次不用了：这一回已按此刻的数据建
    const QString strStation = currentStation();  // 20261031 ZJH 按当前选中的工位建表
    // 20261109 ZJH CPK 统计 P1：判定页底的 CPK 设置跟着这个工位（同一个不重填）；没有改参数权限只读（同上下限总表的口径）
    syncCpkSettingsStation(m_pCpkSettings, strStation);   // 20261109 ZJH P2：抽成一处（对位那一块同一套）
    const vision::StationDef* pDef = m_solution.station(strStation);  // 20261031 ZJH 方案里的这个工位
    if (!pDef) {  // 20261031 ZJH 工位不在方案里
        m_pLimitSheet->setRows(strStation, {}, tr("方案里没有这个工位"));      // 20261031 ZJH 空表并说明原因
        refreshJudgeView();   // 20261104 ZJH P3d：判定页的图跟着（说还没跑过）
        return;   // 20261031 ZJH 不再往下建
    }
    // 20261031 ZJH 最近一条记录的检查项（工位没跑过就是空的）；20261102 ZJH P3-4 没有产线记录用编辑器的试跑代替——20261103 ZJH S1b：抽成 latestCheckItems（步骤条同一份）
    const QVector<abi::CheckItem> vecLatest = latestCheckItems(strStation);
    // 产线近期实测：SPC 序列**当场拷完**——series() 的指针在 SpcStore 插入新序列时会因扩容悬空
    // 20260925 ZJH P3 复查 R8：bKeepMeasured 时沿用开表那一刻的快照（见头文件）；否则现取并记进快照
    const LineValuesFn fnLine = [this, strStation, bKeepMeasured](const QString& strNode, const QString& strItem) {
        const QString strSnapKey = strStation + QLatin1Char('|') + strNode + QLatin1Char('|') + strItem;  // 20261031 ZJH 快照键由工位、节点、项名拼成
        if (bKeepMeasured) {  // 20261031 ZJH 沿用开表那一刻的快照
            const auto itSnap = m_mapLineSnapshot.constFind(strSnapKey);  // 20261031 ZJH 找快照
            if (itSnap != m_mapLineSnapshot.constEnd()) return itSnap.value();  // 20261031 ZJH 有就直接用
        }
        // 20260928 ZJH ⑤b P7c（R13）：固定穴位每穴一条序列——总表按全部穴位合并（限值是全部穴共用的），带记录号数件
        LineValues lv;
        if (m_pSpcStore) {  // 20261031 ZJH 有 SPC 存储才取实测
            const SpcMerged merged = m_pSpcStore->mergedOf(strStation, strNode, strItem);  // 20261031 ZJH 全部穴位合并的序列
            lv.vecValues = merged.vecValues;  // 20261031 ZJH 实测值
            lv.vecRecords = merged.vecRecords;  // 20261031 ZJH 对应的记录号
            lv.nCavities = merged.nCavities;    // 20261031 ZJH 合并了几个穴位
        }
        lv.nRecentPieces = recentPieceCount(lv.vecValues, lv.vecRecords, kRecentPieces);   // 20261104 ZJH P3 评审第 6 条：最近几件取快照时数一次（每秒按快照重建不再重数）
        m_mapLineSnapshot.insert(strSnapKey, lv);  // 20261031 ZJH 记进快照
        return lv;  // 20261031 ZJH 交回这一项的产线实测
    };
    // 只读的两种情形：从机工位（这里改的不会下发，A7 同一条理由）；没有改参数的权限
    QString strNote;
    if (pDef->strExecutor.startsWith(QStringLiteral("slave:"))) {  // 20261031 ZJH 从机工位：只读
        strNote = tr("这个工位在从机上跑，这里改的限值不会下发到从机——请到从机上改");           // 20261031 ZJH 说明去从机上改
    } else if (!PermGuard::instance().can(Capability::EditParams)) {  // 20261031 ZJH 没有改参数权限：只读
        strNote = tr("当前身份没有「修改参数」权限");   // 20261019 ZJH Q14c 评审 B：能力名与能力表一致（同开放参数的被拒提示）
    }
    m_pLimitSheet->setRows(strStation, buildLimitSheet(pDef->flow, m_registry, vecLatest, m_mapImageSetStats.value(strStation), fnLine, latestMeta(strStation)), strNote);   // 20261112 ZJH 评审 B1 / I4：带上来源与缺值节点  // 20261031 ZJH 按流程、最近检查项、图集统计与产线实测建行，附只读说明
    refreshJudgeView();   // 20261104 ZJH P3d：判定页的图与表同一刻换（同一份「最近一次」：进页、试跑完、新记录、改参数都经这里）
}

// 20261102 ZJH P3-4：总表开着时排一次刷新（见头文件：最多 1 秒一次，期间来的合进去）
void RunWindow::scheduleLimitSheetRefresh() {
    if (!m_pLimitSheet || !m_pLimitSheet->isVisible()) return;   // 20261102 ZJH 总表没开着：不排（切过去时 pageShown 自己重建）
    if (m_pLimitRefreshTimer->isActive()) return;                // 20261102 ZJH 已排上：合进那一次
    // 20261102 ZJH 离上次刷新多久（没刷过按已过了一整个间隔）
    const qint64 nSince = m_tLimitRefresh.isValid() ? m_tLimitRefresh.elapsed() : static_cast<qint64>(kLimitRefreshMs);
    // 20261102 ZJH 还差多久满 1 秒（已满就下一轮事件循环刷：不在记录 / 试跑的信号里当场重建）
    m_pLimitRefreshTimer->start(static_cast<int>(std::clamp<qint64>(kLimitRefreshMs - nSince, 0, kLimitRefreshMs)));
}

// 20261102 ZJH P3-3：结果页签右键「设上下限…」——切到上下限页、选中这一项、进下限格编辑；没有这一项就在编辑器顶栏说原因
void RunWindow::openLimitSheetFor(const QString& strStation, const QString& strNode, const QString& strField) {
    // 20261102 ZJH 上下限页挂在工具流程区的页签里（20261103 ZJH S1b：页签撤了，总表在「判定」步骤页里）
    auto* pBar = qobject_cast<EditorToolBar*>(m_pFlowBar);        // 20261102 ZJH 编辑器顶栏（说原因）
    if (!m_pJudgePage || !pBar) return;                           // 20261102 ZJH 没接管编辑器（无头 / 老排法）：没有这条入口
    if (strStation != currentStation()) {                         // 20261102 ZJH 编辑器与左栏不在同一个工位（不该发生：调机态两边同步）
        pBar->setHint(tr("上下限总表按左栏选中的工位「%1」建：先在左栏选「%2」").arg(currentStation(), strStation), true);   // 20261102 ZJH 照实说
        return;   // 20261102 ZJH 不切页
    }
    refreshLimitSheet();   // 20261102 ZJH 按此刻的产线记录 / 试跑现建（页藏着也建：先看有没有这一项，再决定切不切页）
    if (!m_pLimitSheet->hasRowsFor(strNode)) {   // 20261102 ZJH 表里没有这个工具（还没跑过 / 它没有判定限）
        pBar->setHint(tr("「%1」还没有可改的判定项：先点「试跑一帧」（相机来源还没有调机图时，先「用最新一帧」或「从文件打开…」），或启动产线跑一轮").arg(strNode), true);   // 20261112 ZJH 评审建议 7：补上没有调机图时走得通的做法   // 20261102 ZJH 说原因与下一步
        return;   // 20261102 ZJH 不切页（留在工具流程）
    }
    // 20261102 ZJH 切到上下限页（20261103 ZJH S1b：中间那一格换成「判定」步骤页；进页那一刻按当前工位再建一遍，同原来切页签）
    if (!showJudgePage(QString())) {   // 20261103 ZJH 不在检测排法（装配节点工作区里点的）：步骤页摆不出来（20261104 ZJH P3d：步骤条进的样子）
        pBar->setHint(tr("上下限总表在检测工位步骤条的「判定」那一步"), false);   // 20261103 ZJH 说去哪
        return;   // 20261103 ZJH 不选格子
    }
    // 20261102 ZJH 选中这一项（来源「节点.字段」，同 ResultTable::keyOf 的拼法）、进下限格编辑
    m_pLimitSheet->focusLimit(strNode, strNode + QLatin1Char('.') + strField);
}

// 20261031 ZJH 给图集面板接上批量运行器，以及取当前工位流程与工位名的两个回调
void RunWindow::setImageSetSupport(BatchRunner* pRunner) {
    // 20261031 ZJH 第二个回调现取当前工位的流程，第三个回调现取当前工位名
    m_pImageSet->setSupport(pRunner,
                            [this] {
                                const vision::StationDef* pDef = m_solution.station(currentStation());  // 20261031 ZJH 当前工位的定义
                                return pDef ? pDef->flow : vision::Flow();  // 20261031 ZJH 有就交回它的流程，没有交空流程
                            },
                            [this] { return currentStation(); });
}

// 20261031 ZJH 接上产线运行时：断开旧的、连状态变化信号，并按此刻状态刷一次显示
void RunWindow::setLineRuntime(vision::LineRuntime* pRuntime) {
    if (m_pLine) disconnect(m_pLine, nullptr, this, nullptr);   // 20261015 ZJH 换一个运行时：断开旧的
    m_pLine = pRuntime;                                          // 20261015 ZJH 借用
    m_pTopBar->setRunControlAvailable(m_pLine != nullptr);       // 20261015 ZJH 没给就藏启停按钮与运行态 chip
    if (!m_pLine) {   // 20261019 ZJH 摘掉了运行时（或从来没给）
        refreshLineWidgets();   // 20261019 ZJH Q14b：摘掉了运行时——系统控件与动态按钮换成「没有产线运行时」（不留着上一个运行时的样子）
        return;   // 20261019 ZJH 不接信号
    }
    // 20261015 ZJH 状态、忙、控制方任一变了都刷（开机、启停、换型、重装、PLC 命令、接管都发这一个信号）
    connect(m_pLine, &vision::LineRuntime::stateChanged, this, &RunWindow::refreshLineState);
    // 20261019 ZJH Q14b 评审 A-M6：运行时被析构（没走 setLineRuntime(nullptr)，只在退出途中）——推迟一拍再刷，系统控件换成「没有产线运行时」
    //（析构信号发出时运行时已拆了一半，不能当场问它；推迟一拍时 QPointer 已清空，lineWidgetState 走「没有运行时」）
    connect(m_pLine, &QObject::destroyed, this, [this] { QTimer::singleShot(0, this, [this] { refreshLineWidgets(); }); });
    m_bLineWasRunning = m_pLine->running();   // 20261015 ZJH Q13a 评审 B-I2：此刻的运行态不算转变
    refreshLineState();   // 20261015 ZJH 字样按此刻的真实状态定
}

// 20261031 ZJH 按产线运行时此刻的事实刷新顶栏、运行态转变收拾面板、忙态置灰界面与系统控件
void RunWindow::refreshLineState() {
    if (!m_pLine) return;   // 20261015 ZJH 没给运行时
    // 20261015 ZJH Q13a-T5：运行态 chip 与启停按钮按事实算（纯函数 lineViewOf，用例直接核）
    // 20261019 ZJH Q14b：事实的收集抽成 lineViewInput()——系统控件用同一份（评审 A-M3：只收集一遍，控制服务的情况不问两次）
    const LineViewInput in = lineViewInput();   // 20261019 ZJH 此刻的事实
    m_pTopBar->setLineView(lineViewOf(in));     // 20261019 ZJH 顶栏
    {
        // 20261022 ZJH 界面 P1-d：顶栏「单次」能不能按——与执行控制「单次」同一份规则（就绪、不忙、能控制）
        const LineWidgetState ws = lineWidgetStateOf(in);
        m_pTopBar->setSingleRunState(ws.bSingleEnabled, ws.strSingleTip);  // 20261031 ZJH 顶栏单次按钮可不可点及悬停说明
    }
    // 20261015 ZJH Q13a 评审 B-I2：运行态转变时收拾面板——原来只在顶栏按钮的回调里做，PLC / 菜单 / 换型 / 重装发起的停与起都漏了
    //（判定块一直显示最后一件、相机「!」永久残留；PLC 启动后离线相机不挂告警）
    const bool bRunningNow = m_pLine->running();
    const bool bSingleNow = m_pLine->state() == vision::LineState::SingleExecution;   // 20261015 ZJH Q13d-T7：此刻是不是单次运行
    if (bRunningNow != m_bLineWasRunning) {  // 20261031 ZJH 运行态有转变
        m_bLineWasRunning = bRunningNow;     // 20261031 ZJH 记下新的运行态
        // 20261015 ZJH Q13d-T7：单次运行做完回就绪——判定块留着这一单的结果（记录经节流器晚到也不被「已停止」盖掉）
        // 20261015 ZJH Q13d 评审 A-M8：只在这一单自己收尾（做完 / 超时失败）回就绪时留；被中止、停机、复位打断的照常换成「已停止」
        const vision::LineResultState eOutcome = m_pLine->lastSingleOutcome();   // 20261015 ZJH 最近一单怎么收的尾
        const bool bSelfEnded = eOutcome == vision::LineResultState::Completed || eOutcome == vision::LineResultState::Failed;   // 20261015 ZJH 自己收的尾：做完或超时失败（不含中止）
        // 20261015 ZJH 第二个参数 = 留不留判定块：由跑转停、刚才是单次运行、自己收尾、已回就绪，四条都满足才留
        onLineRunningChanged(bRunningNow, !bRunningNow && m_bLineWasSingle && bSelfEnded && m_pLine->state() == vision::LineState::Ready);
    }
    m_bLineWasSingle = bSingleNow;   // 20261015 ZJH 记下
    // 20261015 ZJH 优雅停止在等（异步、最多 10 s）：界面灰。只管自己置的那一份——换型的忙由换型那条连接置与收，不去碰它
    AppMode& mode = AppMode::instance();
    if (m_pLine->busy() && !mode.busy()) {  // 20261031 ZJH 产线忙且界面还没灰：置灰
        mode.setBusy(true, m_pLine->busyWhat());  // 20261031 ZJH 忙的内容写进全局忙态
        m_bAppBusyByLine = true;                  // 20261031 ZJH 记下是产线置的忙
    } else if (!m_pLine->busy() && m_bAppBusyByLine) {  // 20261031 ZJH 产线不忙了且忙是它置的
        mode.setBusy(false);                      // 20261031 ZJH 撤掉忙态
        m_bAppBusyByLine = false;                 // 20261031 ZJH 复位标记
    }
    // 20261019 ZJH Q14b（设计 R8）：生产态的系统控件与动态按钮跟着刷（状态变、1 秒心跳、每次刷新都到这里）；没有实例不算（评审 A-M3）
    if (!m_mapBound.isEmpty()) refreshLineWidgetsFrom(lineWidgetStateOf(in));
}

// 20261019 ZJH Q14b：refreshLineState 收集的那一份事实（见头文件）
LineViewInput RunWindow::lineViewInput() const {
    LineViewInput in;   // 20261019 ZJH 此刻的事实（缺省 = 启动中、不忙、不受控）
    if (!m_pLine) return in;   // 20261019 ZJH 没给运行时：缺省（调用方先判，这里只兜底）
    in.eState = m_pLine->state();   // 20261015 ZJH 产线状态
    in.bBusy = m_pLine->busy();   // 20261015 ZJH 生命周期动作进行中
    in.strBusyLabel = m_pLine->busyLabel();   // 20261015 ZJH 忙的短说法（停止中 / 换型中…）
    in.strBusyWhat = m_pLine->busyWhat();   // 20261015 ZJH 忙的全文（悬停）
    in.bRemote = m_pLine->remoteControlled();   // 20261015 ZJH 受不受控
    in.strRemoteBy = m_pLine->remoteSourcesText();   // 20261018 ZJH Q13e-T1：受谁控制（PLC / IO / PLC + IO）
    in.bTakenOver = m_pLine->takenOver();   // 20261015 ZJH 界面接管着没有
    in.strTakenBy = m_pLine->takenOverBy();   // 20261015 ZJH 接管人
    in.strLastError = m_pLine->lastError();   // 20261015 ZJH 最近一次进出错态的原因
    in.bUnprepared = m_pLine->unprepared();   // 20261015 ZJH Q13b：配方被卸载了
    if (m_fnLineCtlInfo) {   // 20261015 ZJH 组合根给了控制服务的情况
        const LineControlInfo ci = m_fnLineCtlInfo();   // 20261015 ZJH 控制服务的通道与通断（1 秒心跳也会刷到）
        in.strCtlSummary = ci.strSummary;   // 20261015 ZJH 控制块一句话
        in.bCtlLinkOk = ci.bLinkOk;   // 20261015 ZJH 控制块最近一拍读写成没成
        in.strCtlLinkError = ci.strLinkError;   // 20261015 ZJH 最近一次读写失败原文
        in.strCtlProblem = ci.strProblem;   // 20261015 ZJH 配置坏了 / 起不来的原因
        in.strIoSummary = ci.strIoSummary;       // 20261018 ZJH Q13e-T1：IO 控制线的设备与通断
        in.bIoLinkOk = ci.bIoLinkOk;             // 20261018 ZJH IO 控制线最近一拍读写成没成
        in.strIoLinkError = ci.strIoLinkError;   // 20261018 ZJH 最近一次读写失败的原文（tooltip 用）
        in.strIoProblem = ci.strIoProblem;       // 20261018 ZJH 没启用成的原因（配置坏了 / 起不来）
    }
    return in;   // 20261019 ZJH 交回此刻的事实
}

// 20261031 ZJH 产线此刻是否在跑
bool RunWindow::lineRunning() const {
    return m_pLine && m_pLine->running();   // 20261015 ZJH 没给运行时 = 不在跑
}

// 20261031 ZJH 产线此刻允不允许换型，不允许时原因写进 pWhy
bool RunWindow::lineAllowsRecipeSwitch(QString* pWhy) const {
    if (!m_pLine) return true;                         // 20261015 ZJH 没给运行时（用例 / 无头）：不拦
    if (!m_pLine->uiMayControl(pWhy)) return false;    // 20261015 ZJH 受 PLC 控制且没接管
    if (m_pLine->busy()) {  // 20261031 ZJH 产线正忙
        if (pWhy) *pWhy = tr("忙：%1").arg(m_pLine->busyWhat());   // 20261015 ZJH 优雅停止在等、换型、重装
        return false;                 // 20261031 ZJH 不可换型
    }
    if (m_pLine->singleRunning()) {   // 20261015 ZJH 单次运行中：不让换型
        // 20261015 ZJH Q13d-T7（设计 R5）：单次运行中换型会把这一单打断——等它做完
        if (pWhy) *pWhy = tr("单次运行中：等这一单做完再换型");   // 20261015 ZJH 写拒因
        return false;   // 20261015 ZJH 不可换型
    }
    if (m_pLine->state() == vision::LineState::Halted) {  // 20261031 ZJH 停机态
        // 20261015 ZJH Q13a 评审 A-M4：停机之后只有复位能回来（照 MERLIC：Halted 时配方页不可用）
        if (pWhy) *pWhy = tr("产线停机了：先复位再换型");
        return false;  // 20261031 ZJH 不可换型
    }
    return true;       // 20261031 ZJH 可以换型
}

// 20261031 ZJH 点顶栏运行态格：弹菜单列出接管、交还、运行一次、复位、停机，按此刻状态决定可不可点
void RunWindow::onRunChipClicked() {
    if (!m_pLine) return;   // 20261015 ZJH 没给运行时
    QMenu menu(this);       // 20261031 ZJH 弹出菜单，本窗口作父
    // 20261015 ZJH 第一行：此刻的情况（不可点，只看）
    QAction* pInfo = menu.addAction(tr("产线：%1").arg(m_pLine->busy() ? m_pLine->busyWhat() : vision::lineStateText(m_pLine->state())));
    pInfo->setEnabled(false);      // 20261031 ZJH 只看不可点
    QAction* pTake = nullptr;      // 20261015 ZJH 接管产线
    QAction* pRelease = nullptr;   // 20261015 ZJH 交还 PLC
    if (m_pLine->remoteControlled()) {  // 20261031 ZJH 受 PLC 或 IO 控制：给接管或交还
        if (!m_pLine->takenOver()) {    // 20261031 ZJH 还没接管：给「接管」
            pTake = menu.addAction(tr("接管产线（期间 %1 的启停、复位命令不执行）").arg(m_pLine->remoteSourcesText()));   // 20261018 ZJH Q13e-T1：控制方按来源
            pTake->setEnabled(!m_pLine->busy());  // 20261031 ZJH 忙时不能接管
        } else {                        // 20261031 ZJH 已接管：给「交还」
            pRelease = menu.addAction(tr("交还 %1（%2 接管中）").arg(m_pLine->remoteSourcesText(), m_pLine->takenOverBy()));   // 20261018 ZJH Q13e-T1：控制方按来源
            // 20261015 ZJH Q13a 评审 B-C1：调机态里不给交还——交还之后人还在调机态，编辑器自动重装、标定、设备窗口还能停起 PLC 正控制的线
            if (AppMode::instance().mode() == AppMode::Mode::Setup) {
                pRelease->setEnabled(false);  // 20261031 ZJH 调机态里灰掉
                pRelease->setToolTip(tr("调机态里不能交还：先回生产态（进调机带出的接管会自动交还）"));  // 20261031 ZJH 悬停说明为什么灰
            }
        }
        menu.addSeparator();  // 20261031 ZJH 与下面的生命周期动作隔开
    }
    QString strWhy;   // 20261015 ZJH 界面此刻能不能管生命周期
    const bool bMay = m_pLine->uiMayControl(&strWhy) && !m_pLine->busy();  // 20261031 ZJH 能控制且不忙
    const vision::LineState eState = m_pLine->state();                     // 20261031 ZJH 此刻的产线状态
    // 20261015 ZJH Q13d-T7（设计 R11）：运行一次——就绪、能控制时可点（受控时要先接管，同启停）
    QAction* pRunOnce = menu.addAction(tr("运行一次（参与工位各出一条结果，做完回到就绪）"));   // 20261015 ZJH 菜单项「运行一次」
    pRunOnce->setEnabled(bMay && eState == vision::LineState::Ready);   // 20261015 ZJH 只在就绪且界面能控制时可点
    if (!bMay && !strWhy.isEmpty()) pRunOnce->setToolTip(strWhy);   // 20261015 ZJH 灰掉时悬停说明原因
    QAction* pReset = menu.addAction(tr("复位（按当前方案重新装配，回到就绪）"));     // 20261031 ZJH 菜单项「复位」
    pReset->setEnabled(bMay && eState != vision::LineState::Preoperational && !m_pLine->running());   // 20261015 ZJH 在跑先停
    QAction* pHalt = menu.addAction(tr("停机（停线并关掉相机、IO 与通道）"));      // 20261031 ZJH 菜单项「停机」
    // 20261015 ZJH Q13d 评审 A-I2：单次运行里停止在等这一单时停机照样能点（运行时让它抢先、先中止这一单）
    const bool bMayHalt = m_pLine->uiMayControl(nullptr) && !m_pLine->busyBlocks(vision::LineCommand::Halt);   // 20261015 ZJH 能控制，且忙不挡停机
    pHalt->setEnabled(bMayHalt && eState != vision::LineState::Preoperational && eState != vision::LineState::Halted);   // 20261015 ZJH 启动中、已停机时不可点
    if (!bMay && !strWhy.isEmpty()) {  // 20261031 ZJH 灰掉且有原因
        pReset->setToolTip(strWhy);    // 20261031 ZJH 复位悬停说明原因
        pHalt->setToolTip(strWhy);     // 20261031 ZJH 停机悬停说明原因
    }
    QWidget* pChip = m_pTopBar->runChipWidget();  // 20261031 ZJH 运行态格本身，用来定菜单位置
    QAction* pChosen = menu.exec(pChip ? pChip->mapToGlobal(QPoint(0, pChip->height())) : QCursor::pos());  // 20261031 ZJH 菜单弹在格子正下方，取不到格子就弹在光标处
    if (!pChosen || !m_pLine) return;             // 20261031 ZJH 没选或运行时已没了：不做
    if (pChosen == pTake) {   // 20261031 ZJH 选了「接管」
        requestTakeOver();    // 20261019 ZJH Q14b：与接管开关同一条路（能力闸、接管、底栏说明）
    } else if (pChosen == pRelease) {             // 20261031 ZJH 选了「交还」
        requestRelease();     // 20261019 ZJH Q14b：与接管开关同一条路（调机态里不交还）
    } else if (pChosen == pRunOnce) {   // 20261015 ZJH 选了「运行一次」
        requestSingleRun();   // 20261019 ZJH Q14b：与执行控制「单次」那颗同一条路
    } else if (pChosen == pReset) {  // 20261031 ZJH 选了「复位」
        // 20261015 ZJH 复位不设能力闸（取舍：出错后操作员要能自己恢复；受控时照样先接管）
        submitLineCommand(vision::LineCommand::Reset);
    } else if (pChosen == pHalt) {  // 20261031 ZJH 选了「停机」
        // 20261015 ZJH Q13a 评审 A-M11 / Q3：停机会关掉相机、IO 与通道——要「接管产线」能力（工程师 / 管理员；操作员弹登录框提权）
        if (!PermGuard::instance().require(Capability::TakeOverLine)) {
            m_pFooter->showHint(tr("停机需要工程师或管理员登录"), 4000);  // 20261031 ZJH 底栏说要谁登录
            return;  // 20261031 ZJH 不停机
        }
        // 20261015 ZJH 停机会关掉相机与通道，之后只有复位能回来：问一句（缺省「取消」）
        QMessageBox box(QMessageBox::Question, tr("停机"), tr("停机会停线并关掉相机、IO 与通道，之后要「复位」才能再启动。\n\n停机吗？"),
                        QMessageBox::NoButton, this);
        QPushButton* pGo = box.addButton(tr("停机"), QMessageBox::AcceptRole);  // 20261031 ZJH 「停机」按钮
        QPushButton* pNo = box.addButton(tr("取消"), QMessageBox::RejectRole);  // 20261031 ZJH 「取消」按钮
        box.setDefaultButton(pNo);  // 20261031 ZJH 回车默认取消
        box.setEscapeButton(pNo);   // 20261031 ZJH Esc 也算取消
        box.exec();                 // 20261031 ZJH 模态问一句
        if (box.clickedButton() == pGo) submitLineCommand(vision::LineCommand::Halt);  // 20261031 ZJH 点了停机才发命令
    }
    refreshLineState();             // 20261031 ZJH 按真实状态刷一次显示
}

// 20261031 ZJH 以界面身份提交一条产线命令，做完失败弹框并刷新显示
void RunWindow::submitLineCommand(vision::LineCommand eCmd) {
    if (!m_pLine) return;                    // 20261031 ZJH 没给运行时
    const QPointer<RunWindow> pSelf(this);   // 20261015 ZJH 回调可能晚到
    // 20261031 ZJH 回调里窗口可能已关，用弱指针判
    m_pLine->submit(eCmd, vision::LineCaller{vision::LineSource::Ui, QString()}, vision::LineArgs{}, [pSelf](const vision::LineResult& res) {
        if (!pSelf) return;                  // 20261031 ZJH 窗口已关：什么都不做
        if (!res.bOk) QMessageBox::warning(pSelf, QStringLiteral("Quartz"), tr("产线命令没做成：%1").arg(res.strWhy));  // 20261031 ZJH 失败弹框说原因
        pSelf->refreshLineState();           // 20261031 ZJH 按真实状态刷显示
    });
}

// 20261019 ZJH Q14b 评审 A-I1：执行控制「连续」那颗（见头文件）
void RunWindow::onRunControlClicked(int nSeenCmd) {
    if (!m_pLine) return;   // 20261019 ZJH 没给运行时（那颗本来就灰）
    LineViewInput in;   // 20261019 ZJH 与 onToggleRun 选命令同一份规则（只看此刻的状态）
    in.eState = m_pLine->state();   // 20261019 ZJH 此刻的产线状态
    const vision::LineCommand eNow = lineViewOf(in).eButtonCmd;   // 20261019 ZJH 此刻按下去会发的命令
    if (static_cast<int>(eNow) != nSeenCmd) {   // 20261019 ZJH 点下去之后状态变了（松开与执行之间、排队那一拍）：不发与人看到的相反的命令
        m_pFooter->showHint(tr("产线状态刚变了（此刻：%1），这一下没有执行").arg(vision::lineStateText(m_pLine->state())), 5000);   // 20261019 ZJH 底栏说一句
        return;   // 20261019 ZJH 不做
    }
    onToggleRun();   // 20261019 ZJH 一致：同顶栏启停（按此刻的状态选命令、被拒弹框）
}

// 20261019 ZJH Q14b：运行一次（见头文件）
void RunWindow::requestSingleRun() {
    // 20261015 ZJH Q13d-T7：单次运行（结果到了自动回就绪；PLC 结果区、配方参数和结果页的值照常跟上）
    submitLineCommand(vision::LineCommand::StartSingleJob);   // 20261015 ZJH 以界面身份提交单次运行命令（不能做时运行时拒、弹框说原因）
}

// 20261019 ZJH Q14b：接管（见头文件；原在运行态菜单里，抽出来与接管开关共用）
void RunWindow::requestTakeOver() {
    if (!m_pLine) return;   // 20261019 ZJH 没给运行时
    // 20261019 ZJH Q14b 评审 B-D9：已经接管着（开关连拨两下排成两次「想接管」、菜单开着时状态变了）：什么都不做、不再说一遍（同交还的 T3-d）
    if (m_pLine->takenOver()) return;
    // 20261015 ZJH 接管要「接管产线」能力（工程师 / 管理员；操作员弹登录框提权）
    if (!PermGuard::instance().require(Capability::TakeOverLine)) {   // 20261015 ZJH 没这个能力（登录框里取消了 / 登的人也没有）
        m_pFooter->showHint(tr("接管产线需要工程师或管理员登录"), 4000);   // 20261015 ZJH 底栏说要谁
        return;   // 20261015 ZJH 不接管
    }
    if (!m_pLine) return;   // 20261019 ZJH 登录框是嵌套事件循环：回来时运行时可能已经没了
    QString strErr;   // 20261015 ZJH 接不了的原因
    // 20261015 ZJH 接管（记在此刻的审计执行者头上、来源「手动」）；接不了（不受控、忙）底栏说原因
    if (!m_pLine->takeOver(foundation::Audit::user(), vision::TakeOverOrigin::Manual, &strErr)) m_pFooter->showHint(strErr, 5000);
    // 20261018 ZJH 接管成了：提示里写明暂停的是哪一方（PLC / IO / PLC + IO）的命令、用完交还给谁
    else m_pFooter->showHint(tr("已接管产线：期间 %1 的启停、复位命令不执行，用完记得「交还 %1」").arg(m_pLine->remoteSourcesText()), 6000);   // 20261018 ZJH Q13e-T1
}

// 20261019 ZJH Q14b：交还（见头文件；原在运行态菜单里，抽出来与接管开关共用）
void RunWindow::requestRelease() {
    if (!m_pLine) return;   // 20261019 ZJH 没给运行时
    // 20261015 ZJH 菜单开着时可能已进了调机态（键盘快捷）：再核一次
    if (AppMode::instance().mode() == AppMode::Mode::Setup) {   // 20261015 ZJH 调机态：不交还（Q13a 评审 B-C1）
        m_pFooter->showHint(tr("调机态里不能交还：先回生产态（进调机带出的接管会自动交还）"), 5000);   // 20261015 ZJH 底栏说为什么、怎么办
        return;   // 20261015 ZJH 不交还
    }
    if (!m_pLine->takenOver()) return;   // 20261019 ZJH Q14b：已经交还了（拨开关 / 开菜单之后状态变了）：不说「已交还」
    m_pLine->release(vision::ReleaseReason::Manual);   // 20261015 ZJH 交还（原因「手动」，记审计）
    m_pFooter->showHint(tr("已交还 %1 控制").arg(m_pLine->remoteSourcesText()), 4000);   // 20261018 ZJH Q13e-T1：控制方按来源
}

// 20261019 ZJH Q14b：接管开关拨了（见头文件）
void RunWindow::onTakeOverToggled(bool bWantOn) {
    if (!m_pLine) return;   // 20261019 ZJH 没给运行时（开关本来就灰）
    if (bWantOn) requestTakeOver();   // 20261019 ZJH 关 → 开：接管（能力闸，可能开登录框）
    else requestRelease();            // 20261019 ZJH 开 → 关：交还
    // 20261019 ZJH 不用另刷（评审 B-T3）：成了运行时发 stateChanged → refreshLineState 已刷；被拒什么都没变（开关不自己动，T2-b）
}

// 20261031 ZJH 进调机前若产线受 PLC 或 IO 远程控制：问一句并验权后接管，放行返回真
bool RunWindow::takeOverLineForSetup(const QString& strWhat) {
    // 20261015 ZJH 不受控、或已接管：放行
    if (!m_pLine || !m_pLine->remoteControlled() || m_pLine->takenOver()) return true;
    // 20261015 ZJH 问一句（缺省「取消」）：接管会让 PLC 的启停、复位命令暂停执行，进调机的人要知道
    QMessageBox box(QMessageBox::Question, tr("接管产线"),
                    // 20261018 ZJH Q13e-T1：控制方按来源（多参数 arg 一次替换，工位名里的 % 不会被二次替换）
                    tr("产线现在由 %1 控制。%2要先接管产线：接管期间 %1 的启停、复位命令不执行，回到生产态时自动交还。\n\n接管吗？").arg(m_pLine->remoteSourcesText(), strWhat),
                    QMessageBox::NoButton, this);
    QPushButton* pYes = box.addButton(tr("接管"), QMessageBox::AcceptRole);  // 20261031 ZJH 「接管」按钮
    QPushButton* pNo = box.addButton(tr("取消"), QMessageBox::RejectRole);   // 20261031 ZJH 「取消」按钮
    box.setDefaultButton(pNo);  // 20261031 ZJH 回车默认取消
    box.setEscapeButton(pNo);   // 20261031 ZJH Esc 也算取消
    box.exec();                 // 20261031 ZJH 模态问一句
    if (box.clickedButton() != pYes) return false;  // 20261031 ZJH 没点接管：不进调机
    if (!PermGuard::instance().require(Capability::TakeOverLine)) {  // 20261031 ZJH 验接管产线的能力，操作员会弹登录框
        m_pFooter->showHint(tr("接管产线需要工程师或管理员登录"), 4000);            // 20261031 ZJH 说明要谁登录
        return false;  // 20261031 ZJH 不进调机
    }
    QString strErr;   // 20261015 ZJH 接不了的原因（忙）
    if (!m_pLine->takeOver(foundation::Audit::user(), vision::TakeOverOrigin::Setup, &strErr)) {  // 20261031 ZJH 接管失败
        m_pFooter->showHint(strErr, 5000);  // 20261031 ZJH 底栏说原因
        return false;                       // 20261031 ZJH 不进调机
    }
    return true;  // 20261031 ZJH 接管成了
}

// 20261031 ZJH 接上运行统计的取数函数：统计面板与本窗口各留一份
void RunWindow::setStatsProvider(std::function<vision::RuntimeStats()> fn) {
    m_pStats->setProvider(fn);   // 20260905 ZJH 面板自己的 1 秒轮询用它（仅「统计」页签当前可见时才真正轮询）
    m_fnStats = std::move(fn);   // 窗口自留一份，onCameraLinkChanged 现问 cameraStations 时用；先拷给面板、
                                  // 最后一份用 move 存自己，两处各自持有独立的 std::function 对象，互不干扰
}

// 20260925 ZJH B6：闲置自动退回操作员。规则全在 decideIdle（纯函数，TestIdleLogout.cpp），这里只接线
void RunWindow::checkIdle() {
    PermGuard& guard = PermGuard::instance();  // 20261031 ZJH 权限守卫单例
    const int nMinutes = AppSettings::idleLogoutMinutes();  // 20261031 ZJH 设置里的闲置分钟数
    // 20261031 ZJH 按系统闲置时长、开关、分钟数与是否已提权算出该做什么
    const IdleDecision decision = decideIdle(systemIdleMs(), AppSettings::idleLogoutEnabled(), nMinutes,
                                             guard.role() != Role::Operator);
    // 20260925 ZJH 没事：预警那句提示 11 秒自己过期，这里不必去擦（擦会把别人刚写的提示一并擦掉）
    if (decision.action == IdleAction::None) return;
    if (decision.action == IdleAction::Warn) {  // 20261031 ZJH 快到点：预警
        // 11 秒 > 10 秒检查周期：倒数期间提示连续不断，一旦有人动了，下一次检查不再续，它自然消失
        m_pFooter->showHint(tr("无人操作，约 %1 秒后退回操作员——动一下键盘或鼠标即取消").arg(decision.nSecondsLeft), 11000);
        return;  // 20261031 ZJH 这一次只预警
    }
    // 20260925 ZJH 到点。有模态框开着（系统设置、用户管理、布局编辑……）：**先按「取消」把它关掉，这一次不降权**，
    // 下一次检查（10 秒后，人还没回来闲置只会更长）再降。不在嵌套事件循环里降权：降权会重排面板、删掉绑定控件，
    // 而 exec() 下面的调用方可能还拿着它们（登录框 exec 期间引用悬空、真机闪退过，见 applyRoleView（原 applyRoleLayout）那段注释）。
    // 不关框只等它：人走开时开着的设置框会一直开着，操作员照样能在里面改——那等于没降
    // 20261019 ZJH 评审 A-I1：弹出菜单（设计页右键菜单等）同理——它不是模态框，原来照样降权，菜单里的动作拿着已删的会话
    if (QWidget* pPopup = QApplication::activePopupWidget()) {
        QZ_LOGI("RunWindow", QStringLiteral("闲置到点：先关掉开着的弹出菜单，下次检查再退回操作员"));   // 20261019 ZJH 记一笔（只进日志）
        pPopup->close();   // 20261019 ZJH 关掉（不触发菜单项）
        return;   // 20261019 ZJH 这一次不降权
    }
    if (QWidget* pModal = QApplication::activeModalWidget()) {             // 20261031 ZJH 有模态框开着：先按取消关掉，这次不降权
        QZ_LOGI("RunWindow", QStringLiteral("闲置到点：先关掉开着的对话框「%1」，下次检查再退回操作员").arg(pModal->windowTitle()));  // 20261031 ZJH 日志记下关的是哪个对话框
        if (auto* pDlg = qobject_cast<QDialog*>(pModal)) pDlg->reject();   // reject = 「取消」语义：框里没确定的改动不生效
        else pModal->close();  // 20261031 ZJH 不是对话框就直接关
        return;                // 20261031 ZJH 这一次不降权
    }
    const QString strWho = QStringLiteral("%1（%2）").arg(guard.user(), roleName(guard.role()));   // 20260930 ZJH P6b：只进审计，照旧中文（i18n: skip）
    foundation::Audit::record(QStringLiteral("闲置降权"), strWho, QStringLiteral("操作员（闲置 %1 分钟）").arg(nMinutes));  // 20261031 ZJH 审计记一条闲置降权
    const bool bWasSetup = AppMode::instance().mode() == AppMode::Mode::Setup;                   // 20261031 ZJH 降权前是不是在调机态
    m_strDowngradeReason = tr("闲置 %1 分钟，已退回操作员").arg(nMinutes);  // 20261031 ZJH 退回原因，切态时要用
    // 20260925 ZJH logout 同步发 userChanged：在调机态时 enforceModeForRole 退回生产态并写一句提示（原因已并在里面）；
    // （20261111 ZJH S5：原来这里还有组合根一条槽把节点设置窗口按「取消」退回并关掉（A2），窗口已撤）
    guard.logout();
    if (!bWasSetup) m_pFooter->showHint(m_strDowngradeReason, 0);   // 本来就在生产态：没人写提示，这里写；常驻，回来的人一眼看到
    m_strDowngradeReason.clear();  // 20261031 ZJH 用完清掉
}

// 20261031 ZJH 每秒心跳刷新底栏的健康格、停用节点数、通信格与存图格
void RunWindow::refreshFooterHealth() {
    // 20260925 ZJH A8：进程内存现取（一次系统调用，微秒级），不走 RuntimeStats——那个要等统计页签开着才轮询。
    // 判泄漏看私有提交（HC1 设计 §3.2 的口径），工作集会被系统换出、忽高忽低
    const foundation::ProcMemoryInfo mem = foundation::procMemory();
    auto gb = [](quint64 n) { return QString::number(static_cast<double>(n) / (1024.0 * 1024.0 * 1024.0), 'f', 2); };  // 20261031 ZJH 字节换成两位小数的 GB 文字
    // 20261031 ZJH 悬停说明内存各项，取不到就说取不到
    const QString strTip = mem.bValid
        ? tr("私有提交 %1 GB（判泄漏看它）· 工作集 %2 GB · 峰值工作集 %3 GB · 本机可用 %4 GB")
              .arg(gb(mem.nPrivateBytes), gb(mem.nWorkingSetBytes), gb(mem.nPeakWorkingSetBytes),
                   gb(foundation::systemAvailablePhysicalBytes()))
        : tr("取不到进程内存");
    // 20261031 ZJH 底栏写运行时长、私有提交、说明与当前时刻
    m_pFooter->setHealth(m_uptime.elapsed() / 1000, mem.bValid ? mem.nPrivateBytes : 0, strTip,
                         QTime::currentTime().toString(QStringLiteral("HH:mm:ss")));
    // 20260925 ZJH 「停用 N」：每秒数一遍（十来个节点，微秒级）。不挂在各个改流程的信号上——
    // 改停用的路有编辑器应用、换型、远程推流程好几条，挂漏一条这格就是错的；轮询不会漏
    m_pFooter->setDisabledNodes(disabledNodesOf(m_solution));
    refreshCommLinks();   // 20260925 ZJH B3
    refreshPersist();     // 20260927 ZJH ① 结果落库
}

// 20261031 ZJH 每秒心跳里刷新底栏「存图」格，并把结果落库的异常报进报警中心
void RunWindow::refreshPersist() {
    if (!m_fnPersistStatus) return;   // 20260927 ZJH 组合根没注入：不显示「存图」那一格
    const vision::PersistStatus st = m_fnPersistStatus();  // 20261031 ZJH 现取一份落库状态
    m_pFooter->setPersistChip(persistChipOf(st));          // 20261031 ZJH 底栏格子文字与颜色
    // 20260927 ZJH 报警按段（纯函数 trackPersistAlarms，有用例）：状态类「好 → 坏」那一下报一次，计数类同一类 10 分钟一次；
    // 计时用单调时钟（同通信格的理由：墙钟会被改）。文案固定不带计数，报警台账才去重得了
    if (!m_pAlarmCenter) return;
    for (const PersistAlarm& a : trackPersistAlarms(st, m_uptime.elapsed(), &m_persistAlarm)) {  // 20261031 ZJH 按段算出这一次该报的几条
        m_pAlarmCenter->raise(a.bError ? AlarmLevel::Error : AlarmLevel::Warn, a.strSource, a.strText);  // 20261031 ZJH 出错报错误级，其余报警告级
    }
}

// 20261031 ZJH 每秒心跳里刷新底栏通信格，链路断开超过 10 秒的报进报警中心
void RunWindow::refreshCommLinks() {
    if (!m_fnCommLinks) return;   // 组合根没注入：不显示通信那一格
    const QVector<CommLinkInfo> vecLinks = m_fnCommLinks();  // 20261031 ZJH 现取各通信链路状态
    // 20260925 ZJH P3 复查 R9：工位没在跑，通道本来就没开——不记账、不报警，这一格写「已停」。
    // 断开记录一并清掉：否则下次启动时「断开」从停线那一刻算起，一启动就满 10 秒报警
    if (!lineRunning()) {   // 20261015 ZJH Q13a-T3：现问产线运行时
        m_mapCommDownSince.clear();  // 20261031 ZJH 停线时清掉断开起始记录
        m_setCommAlarmed.clear();    // 20261031 ZJH 已报过警的名单也清掉
        m_pFooter->setCommChip(commChipIdle(vecLinks));  // 20261031 ZJH 通信格写「已停」
        return;                      // 20261031 ZJH 停线不记账不报警
    }
    // 20260925 ZJH P3 复查 R9：计时用单调时钟（开机以来）。墙上时钟会被改时间 / 对时跳变：往回拨，断开一直不报警；
    // 往前拨，几秒的闪断当场报「超过 10 秒」
    const qint64 nNow = m_uptime.elapsed();
    // 20260925 ZJH 断开记账与「该不该报警」在纯函数 trackCommLinks 里（有用例）。
    // 10 秒是给「PLC 重启一下」「网线插拔」留的余地——那种几秒就回来的不该吵人
    constexpr qint64 kAlarmAfterMs = 10000;
    const QStringList lstAlarm = trackCommLinks(vecLinks, nNow, kAlarmAfterMs, &m_mapCommDownSince, &m_setCommAlarmed);  // 20261031 ZJH 记账并算出这一次刚满 10 秒、该报警的链路
    m_pFooter->setCommChip(commChipOf(vecLinks, m_mapCommDownSince, nNow));  // 20261031 ZJH 底栏通信格按断开时长摆
    // 20260925 ZJH 文案固定（不带秒数、不带重连次数）：同源同文才会被报警台账去重，否则每秒一条
    if (m_pAlarmCenter) {
        for (const QString& strName : lstAlarm) {  // 20261031 ZJH 逐条报警
            // 20261031 ZJH 来源写链路名，文案固定便于报警台账去重
            m_pAlarmCenter->raise(AlarmLevel::Error, tr("通信 %1").arg(strName),
                                  tr("链路断开超过 10 秒：对方收不到结果，屏上的 OK 不等于已经送到"));
        }
    }
}

// 20261031 ZJH 给外部模块用的底栏临时提示入口
void RunWindow::footerHint(const QString& strText, int nMs) {
    m_pFooter->showHint(strText, nMs);  // 20261031 ZJH 转给底栏显示 nMs 毫秒
}

// 20261031 ZJH 相机监视器报告某台相机断开或恢复：更新它所供工位的告警与底栏相机格
void RunWindow::onCameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail) {
    Q_UNUSED(strDetail);   // 20260905 ZJH strDetail 是原始故障详情（供日志/未来扩展），本槽的提示文案按简报口径固定，不直接透出它
    // 20260905 ZJH 用最近一次 collectStats() 的 cameraStations 查这台相机喂给哪些工位。面板此刻可能没打开
    // （StatsPanel 不在前台页签时自己不轮询），这里现问一次 provider，保证映射不是陈旧的（决议原文）
    if (m_fnStats) {
        const vision::RuntimeStats stats = m_fnStats();  // 20261031 ZJH 现取运行统计
        m_mapCameraStations = stats.cameraStations;      // 20261031 ZJH 刷新相机与工位对照表
    }
    const QStringList lstStations = m_mapCameraStations.value(strCam);  // 20261031 ZJH 这台相机供的工位
    if (bConnected) {  // 20261031 ZJH 恢复了
        // 20260905 ZJH 恢复：清掉这台相机名下每个工位的告警，底栏留一句临时提示——红底感叹号一撤，操作员
        // 也该被明确告知"刚才断的那台相机回来了"，不能只是窄栏悄悄变回正常颜色没有任何提示
        for (const QString& strStation : lstStations) m_pRail->setStationAlarm(strStation, QString());
        m_pFooter->showHint(tr("相机 %1 已恢复（第 %2 次重连）").arg(strCam).arg(nReconnects), 5000);  // 20261031 ZJH 底栏说一句已恢复及重连次数
        // 20260907 ZJH U1-a Task 4：TopBar 相机 chip 同步刷新——它只反映"最近一次变化的那台相机"，多相机场景下
        // 逐台的完整状态仍要去「统计」页签的相机分组看（StatsPanel 已经按相机分子树展示），顶栏这颗 chip 只做
        // 一眼级别的"有没有相机在闹脾气"提示，不是取代统计面板的多相机汇总
        // 20260925 ZJH A8：按全部相机汇总——别的相机还离线时，一台恢复不能把 chip 刷绿
        m_mapCamOffline.remove(strCam);
        const CameraChip chip = cameraChipOf(m_mapCamOffline, tr("相机 %1 已恢复").arg(strCam));  // 20261031 ZJH 汇总全部相机得出相机格文字
        if (m_pFooter) m_pFooter->setCameraLink(chip.strText, chip.bOk);   // 20261028 ZJH P3-c：相机格从顶栏挪到底栏
    } else {  // 20261031 ZJH 断开了
        // 20260905 ZJH 断开：给这台相机名下每个工位挂告警文本，RailBar::setStationAlarm 内部处理红底白字与
        // tooltip；不弹底栏临时提示——红底感叹号是常驻指示，不需要额外的一次性提示跟它抢地方
        // 20260905 ZJH S2-b 终审修复波（M3）：nAttempt 可能是 0（比如 attachSupervisor() 里 m_pSupervisor->start()
        // 失败时直接把状态置 Offline，从未真正进过一次重试）——原样显示会印出"第 0 次"这种不通顺的文案，
        // 用 std::max(1, nAttempt) 兜底成"至少第一次"，不影响正常重试路径（nAttempt 本就从 1 起数）
        const QString strAlarm = tr("相机 %1 离线（重连中，第 %2 次）").arg(strCam).arg(std::max(1, nAttempt));
        for (const QString& strStation : lstStations) m_pRail->setStationAlarm(strStation, strAlarm);  // 20261031 ZJH 每个工位挂上告警
        m_mapCamOffline.insert(strCam, strAlarm);   // 20260925 ZJH A8：记进离线名单，chip 按汇总摆
        const CameraChip chip = cameraChipOf(m_mapCamOffline, QString());  // 20261031 ZJH 按离线名单汇总相机格
        if (m_pFooter) m_pFooter->setCameraLink(chip.strText, chip.bOk);   // 20261028 ZJH P3-c：相机格在底栏
    }
}

// 20261031 ZJH 看门狗报告某个工作线程静默：只在告警级别时底栏说一句
void RunWindow::onWatchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs) {
    // 20260905 ZJH 只在 Alarm 态才打扰操作员——Warn 是"还在观察"的中间态，真正说明"这个 worker 卡住了"的
    // 只有 Alarm（Watchdog 类头注释：沉默超过 10 倍周期才升 Alarm）。nState 是 Watchdog::State 的整数值
    // （信号注释原文），这里转回枚举比较，不裸写数字
    if (nState != static_cast<int>(foundation::Watchdog::State::Alarm)) return;
    m_pFooter->showHint(tr("看门狗告警：%1 已静默 %2 ms").arg(strWorker).arg(nSilentMs), 5000);  // 20261031 ZJH 说哪个线程静默了多久
}

// 20261031 ZJH 某工位流程被整段替换后：丢掉旧缓存、重播种左栏、清格子，当前工位连右栏一起清
void RunWindow::onFlowChanged(const QString& strStation) {
    // 20260907 ZJH U1-b Task 6：Solution::replaceFlow 成功那一刻同步回调（main.cpp 的 solution.setFlowChanged
    // 接线）。旧缓存是按旧拓扑产生的，节点集合、检查项、参数键都可能已经对不上新流程，先丢掉——下一条 onFlushed
    // 到达前，这个工位没有"最近一条"可回放，切过去看会退到全灰初始态（同 onStationSelected 缓存未命中分支）
    m_mapLatest.remove(strStation);
    // 20261019 ZJH Q14c 评审 A-6：流程整段替换（20261111 ZJH S5 前生产态里节点设置窗「一键应用草稿」也走这里，窗口已撤）——节点可能改了名，开放项重新找、当场刷
    m_mapExposeBinding.clear();   // 20261019 ZJH 清缓存
    refreshExposeWidgets();       // 20261019 ZJH 当场刷
    registerTrends();             // 20261019 ZJH Q14e 评审 A-I2：节点改名 / 开放项挪了节点——趋势按新的节点 + 引用重登（不然静默停更）
    refreshTrendPlots();          // 20261019 ZJH 当场画
    // 20260907 ZJH 按新 flow 重播种左栏节点表：用 Flow::topoOrder 而不是像构造函数/onStationSelected 那样直接
    // 按 flow.nodes 的存储顺序取——那两处读的是"从 JSON 载入、从未被改过"的方案，存储顺序本就是拓扑序；这里的
    // flow 刚被编辑器的草稿整段替换过，画布上拖节点/连线不保证 nodes 数组的物理顺序等于执行顺序，topoOrder 是
    // 唯一的真相来源（成环的草稿会被 Solution::replaceFlow 内部的 Flow::validate 拒在替换之前，走不到这里，
    // 但 topoOrder 万一算出空表也不崩——RailBar 只是暂时没有节点可显示）
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        QString strTopoErr;  // 20261031 ZJH 拓扑排序失败的原因（这里不用）
        m_pRail->setNodeNames(strStation, vision::Flow::topoOrder(pStation->flow, &strTopoErr));  // 20261031 ZJH 按执行顺序重播种左栏节点链
    }
    // 20260907 ZJH U1-c Task 3：这个工位那一格清空（图像 + 迷你判定块 None + 件号「—」，StationGrid::clearStation）。
    // 位置**必须在下面"非当前工位就返回"之前**——U1-a 期间这句是 m_pView->clear()，图像区只有一个视图、只画
    // 当前选中工位，所以放在 return 之后是对的；改成网格之后每个工位都有自己常驻的一格，非选中工位的格子同样
    // 一直摆在屏幕上给人看。旧拓扑那张图与它的叠加图元此刻已经作废（上面刚 m_mapLatest.remove 掉），装配器
    // 重启完成、这个工位重新出记录之前不会有任何东西来盖掉它，留着就是让操作员对着一张按旧流程算出来的
    // 轮廓/卡尺框看半天——与 onStationSelected 缓存未命中时必须显式清空（终审 C2）是同一条理由
    for (const QString& strKey : m_pGrid->tilesOfStation(strStation)) {   // 20261026 ZJH P2-e2：多相机工位的几格一起清
        m_pGrid->clearStation(strKey);   // 20261026 ZJH 图、判定、件号
        if (m_mapMergedTiles.contains(strKey)) resetMergedTile(strKey);   // 20261026 ZJH P2-e2b 评审 I1：合格格的标题与「此刻是谁」一起复位
    }
    for (const QString& strPopKey : m_pGrid->tilesOfStation(strStation)) {   // 20261026 ZJH P2-e2：几格的弹窗一起清
        if (StationPopOut* pPop = m_mapPopOuts.value(strPopKey, nullptr)) {   // 20260915 ZJH 弹窗同样清成中性态
            pPop->tile()->view()->clear();  // 20261031 ZJH 弹窗画面清空
            pPop->tile()->setVerdict(VerdictBlock::Verdict::None);            // 20261031 ZJH 弹窗判定回到中性
            pPop->tile()->setPartNo(0);     // 20261031 ZJH 件号回到未知
        }
    }
    // 20260907 ZJH 终审 I-4：流程被整段替换时，这个工位若正处在单帧态，必须一并把它拽回实时。不这么做的
    // 后果是一个死局：上面 clearStation 刚把格子清成黑屏，而 StepGate 还停在 Step 且未 armed，格子本身也还
    // 冻着——新拓扑的第一条记录到达时被 admit() 拦下（右栏不动），第 ② 步的 feedTile 又撞在冻结上（格子
    // 不动），操作员看到的是一格永久黑屏配一栏不动的右栏，且顶栏还写着「单帧」，唯一的出路是他自己想到
    // 去点一下「实时」。轮询也要停：用户可能正卡在"按了下一帧还没等到帧"的窗口里，那次 arm 等的是旧拓扑
    // 的帧，让它照常走到超时只会在流程都换完之后弹一句"工位无新帧"来添乱。
    // 位置在 clearStation 之后、"非当前工位就返回"之前：returnToLive 内部要动顶栏/快捷键这些全窗口唯一的
    // 状态，只有当前选中工位才谈得上"顶栏正显示着它的模式"，非当前工位的流程被换掉不该去掰顶栏（那会把
    // 用户正在看的**另一个**工位从单帧态里踢出来），所以这一句带 currentStation 判断。
    // 20260907 ZJH 终审修复波复审 M1：停表不再单独无条件执行——returnToLive 第一句就是 m_stepTimer.stop()，
    // 当前工位那一半已被覆盖；而"非当前工位的流程被替换"这条路径原先也无条件停表，会把用户正在 A 工位等的
    // 那次「下一帧」的超时兜底掐掉（StepGate 仍 armed、轮询却停了，A 此后再无记录到达时"工位无新帧"永不出现）。
    // 旧拓扑那次 arm 会不会在流程换完后弹一句过时的"工位无新帧"？不会：那种情况只发生在被替换的正是当前工位，
    // 而当前工位走的正是 returnToLive（停表 + 回实时），不留 armed 的定时器
    if (strStation == m_pRail->currentStation()) returnToLive(strStation);
    if (strStation != m_pRail->currentStation()) return;   // 20260907 ZJH 非当前选中工位：窄栏与它自己那一格已经刷新，右栏四处此刻没人看，不用跟着动
    // 20260907 ZJH 评审自查：这里比简报多两行 setNodeFilter(QString())——HalconView/CheckItemTable 的按节点
    // 过滤是"记一个节点名、此后每次刷新都按它过滤"的持久状态（HalconView.cpp 的 m_strNodeFilter、
    // CheckItemTable.cpp 的 m_strNodeFilter），不会被下面的 clear()/setContent(空,空) 顺带重置。若用户编辑前正好
    // 选中了这个工位刚被删掉的那个节点，两个过滤器会一直卡在一个不存在的节点名上——重新开始出数据后过滤结果
    // 永远是空，界面看起来像"卡住了"，用户还得先点别的节点再点回来才能碰巧复位。onStationSelected 切工位时
    // 就是这么做的（同一文件、同一份两行代码），这里同理需要，不清掉的话是本任务会引入的一个新缺陷
    // 20260907 ZJH 终审 F2：连窄栏自己记着的"当前选中节点"也要一并清掉。上面 setNodeNames 已经把节点列表
    // 按新拓扑整批重建，但 RailBar::m_strNode 不在它的职责内（该方法注释原文："m_strNode 是否清空由调用方
    // 负责"）——不清的话它会一直指着一个可能已经被删掉的节点名，用户下次点回那一行时 currentRowChanged 的
    // 去重逻辑会认为"没变"而不发信号，右栏再也刷不出来。必须排在下面两条 setNodeFilter 之前概念上属同一件事：
    // 三处记着的都是"我们此刻在看哪个节点"，要清就一起清
    m_pRail->clearCurrentNode();
    // 20260909 ZJH U1-d Task 6 修复轮 1（I1）：清完选中节点必须**当场**把「模板设置」按钮禁掉。
    // 修复前推演：clearCurrentNode() 内部用 QSignalBlocker 清列表选中（它的注释原文"不发 nodeSelected 信号：
    // 调用方自己紧接着就在清右栏四处"），于是 onNodeSelected 这条正常的按钮同步路径**根本不会被走到**；
    // 按钮停在编辑器改拓扑之前那次选中留下的"可点"状态，而 m_strNode 已经是空串——用户点下去落进
    // TopBar::nodeSetupClicked 那条 lambda 的空节点兜底，只得到一句「先在左栏点一个节点」，界面自相矛盾
    // （按钮亮着却按不动）。判据与 onStationSelected / onNodeSelected 两处逐字一致（都问 currentNode()），
    // 三处同一种说法；写成现问而不是直接 false，是为了将来 clearCurrentNode 若改成"保留同名节点"能一起跟上
    m_pTopBar->setNodeSetupEnabled(!effectiveNode().isEmpty());   // 20260923 ZJH 改问 effectiveNode，理由见头文件
    setTileNodeFilter(strStation, QString());   // 20260907 ZJH U1-c Task 3：原 m_pView->setNodeFilter()——节点过滤器现在挂在这个工位那一格的视图上
    m_pChecks->setNodeFilter(QString());        // 20261031 ZJH 检查项表的节点过滤也清掉
    // 20260907 ZJH 判定块摆 Idle（"根本没在跑"）而不是 None（"跑着但答不出合格与否"，VerdictBlock.h 类头
    // 注释）：此刻装配器技术上还没真正停机（FlowEditController::applyTopology 先 replaceFlow 后调 fnApplyTopology，
    // 后者才会 stopAll()），但停机重启就在同一次调用链的下一步，几百毫秒内就会发生（设计 §7）。摆 Idle 更贴近
    // 操作员马上就会看到的事实，也不会让人误以为旧拓扑还在正常出结果——本类原来只有 onToggleRun 停止成功那
    // 一处调用 setIdle()，这是第二处，语义仍然是"这个工位当前没有可信的运行画面"
    // 20261028 ZJH P3-z 订正：onStationSelected 缓存未命中且产线没在跑时也摆待机，现在一共三处
    m_pVerdict->setIdle();
    m_pChecks->setContent(QVector<abi::CheckItem>(), QVector<NodeError>());  // 20261031 ZJH 检查项表清空
    m_pProps->showNode(strStation, QString());   // 空节点名 = 清空（PropertyPanel::showNode 注释原文）
    m_pFooter->showHint(tr("工位 %1 流程已更新").arg(strStation), 4000);            // 20261031 ZJH 底栏说明流程已更新
    notifyTemplatesChanged();   // 20261011 ZJH Q3 评审修正 R-1：模板节点可能加了 / 删了——连续失败的关注集、格子「改模板」、两块面板跟上
}

// 20261031 ZJH 方案被整批换掉工位后重铺界面，必要时选回调用方要留的那个工位
void RunWindow::reloadStations(const QString& strHint, const QString& strKeepStation) {
    // 20261103 ZJH P5：要留在某个工位上时，重铺期间左栏会先选回第一个工位再选回来——中间那一下调机态的中间与左栏不重摆
    // （不然六步页 / 阶段板藏一下再露：正在敲的字丢了焦点、停手生效读回把它冲掉，原生 HALCON 预览条也闪），选回来之后摆一次
    const bool bKeep = !strKeepStation.isEmpty() && m_solution.station(strKeepStation);   // 20261103 ZJH 要留在这个工位上（工位在新方案里）
    const bool bHold = bKeep && AppMode::instance().mode() == AppMode::Mode::Setup;          // 20261103 ZJH 调机态才有中间与左栏要摆
    {
        QScopedValueRollback<bool> holdGuard(m_bHoldSetupPlace, bHold || m_bHoldSetupPlace);   // 20261103 ZJH 出了这一段自动放开（嵌套的重铺不提前放）
        // 20261102 ZJH 与换型成功后同一条路（工位表、网格、左栏、缓存、编辑区强制重读）。
        // 评审 m9：组合根在改方案之前已让编辑器给草稿一个了断，这里一般丢不了东西；万一丢了，说的是工位整批重铺不是换型（调用方没给话时用通用那句）
        rebuildForNewSolution(strHint.isEmpty() ? tr("方案的工位整批换过了：编辑区里那份没生效的草稿已作废，画布已按新方案重读") : strHint);
        // 20261010 ZJH 评审 I3：重铺会把左栏选回第一个工位（setStations 的约定）。调用方要留在某个工位（改拍照位置表 = 留在
        // 装配工位上，阶段板接着显示）就选回去；工位已不在方案里就算了
        if (bKeep && m_pRail->currentStation() != strKeepStation) {                                 // 20261010 ZJH 不在它上面才选回去
            m_pRail->selectStation(strKeepStation);                                                 // 20261010 ZJH 程序化选中（不回发信号）
            if (m_pRail->currentStation() == strKeepStation) onStationSelected(strKeepStation);     // 20261010 ZJH 选中了：补一次切工位逻辑
        }
    }
    // 20261103 ZJH 放开之后按此刻的工位摆一次（同一个工位、摆法没变时 placeSetupCenter 不动部件：焦点留着）
    // 20261104 ZJH 评审 1：在 placeSetupCenter 让六步页对着工位那一跳里（换工位时生效上一个工位的改动）——不嵌套摆，外层摆完补
    if (bHold && !m_bHoldSetupPlace) {
        if (m_bOpeningAsm) m_bCenterRedo = true;
        else replayHeldPlace();
    }
}

// 20261104 ZJH P5 评审 1：见头文件
void RunWindow::reloadStationsStayPut(const QString& strHint, const QString& strFallback) {
    const QString strOn = m_pRail ? m_pRail->currentStation() : QString();   // 20261104 ZJH 左栏此刻选中的（重铺之前：用户点的那个）
    reloadStations(strHint, strOn.isEmpty() ? strFallback : strOn);          // 20261104 ZJH 不在新方案里时 reloadStations 自己不留
}

// 20261104 ZJH P5 评审 4：见头文件
void RunWindow::replayHeldPlace() {
    const bool bLayout = m_bHeldLayout;   // 20261104 ZJH 挡掉过整套布局
    const bool bForce = m_bHeldForce;     // 20261104 ZJH 挡掉过强制摆中间
    m_bHeldLayout = false;                // 20261104 ZJH 记账清掉（下面摆的时候不再被挡）
    m_bHeldForce = false;
    if (bLayout) placeSetupLayout();      // 20261104 ZJH 整套重摆（里面按工位类型摆中间）
    else placeSetupCenter(bForce);        // 20261104 ZJH 只摆中间（不强制时同工位、摆法没变不动部件：焦点留着）
}

// 20261031 ZJH 某工位缓存里最近一条记录的帧，没有返回空
abi::FramePtr RunWindow::latestFrame(const QString& strStation) const {
    const auto it = m_mapLatest.constFind(strStation);   // 20261012 ZJH 这个工位最近一条
    return it == m_mapLatest.constEnd() ? abi::FramePtr() : it->pFrame;   // 20261012 ZJH 帧可能为空（桥在途超限那一条只带计数）
}

// 20261031 ZJH 参数被别处改了：刷新只读参数页签、开放参数控件与上下限总表
void RunWindow::refreshParams() {
    // 20260907 ZJH U1-b Task 6：接 FlowEditController::paramCommitted（main.cpp 接线）。「参数」页签是只读镜像，
    // 不需要知道编辑器改的是哪个 station/node——PropertyPanel::refresh() 自己认它当前 showNode() 定住的是哪一个，
    // 重读一份其实没变的值代价可以忽略，比对"是不是同一个节点"反而多一处可能漏判的分支
    m_pProps->refresh();
    // 20261019 ZJH Q14c 评审 A-6：参数被别处改了（编辑器、改判定限、开放参数控件自己；S5 前还有节点设置窗）——连了开放参数的控件当场跟上（不等 1 秒心跳）
    refreshExposeWidgets();
    // 20261109 ZJH CPK 统计 P1：撤销 / 重做只差参数（含 CPK 统计项与规格）时组合根走到这里——数据层与设置页按方案重读
    syncCpk();
    // 20260925 ZJH P3 复查 R8：参数被别处改了（编辑器属性表、运行画面直改上下限、本表自己；S5 前还有节点设置窗口判定页），
    // 停在第 ④ 步时总表按方案现值重建——否则表上显示旧值，「没改」的判断会吞掉用户的输入，上下限校验对着旧值做。
    // **延后一拍**：本函数可能正处在总表自己 writeLimit 发出的信号里，当场重建会抽走它手里那一行
    if (m_pLimitSheet && m_pLimitSheet->isVisible()) {
        // 20261031 ZJH 下一拍总表还开着才按方案现值重建
        QTimer::singleShot(0, this, [this] { if (m_pLimitSheet->isVisible()) refreshLimitSheet(true); });
    }
}

// 20261031 ZJH 检查项表双击某项：验权后弹改限小窗，把新的上下限写进方案
void RunWindow::onLimitEditRequested(const abi::CheckItem& itemRef) {
    // 20260915 ZJH 先拷贝再做任何事：itemRef 指向 CheckItemTable::m_vecItems 里的一项，而下面的登录框与改限小窗都是
    // exec() 的嵌套事件循环——工位在跑，onFlushed 每 100 ms 就会 setContent 重赋那个向量，引用当场悬空。
    // 真机复现过：登录成功那一刻进程直接没了（读已释放的 QString）。拷贝一份，后面全用副本
    const abi::CheckItem item = itemRef;
    // 20260928 ZJH ⑤b P3c：同一时刻（登录框的嵌套事件循环之前）算好这一项在本件里有几个共用限值、实测范围——之后表会被下一帧换掉
    const ItemSpread spread = itemSpread(m_pChecks->items(), item);
    // 20261029 ZJH 审核 S9：工位也在**同一时刻**（登录框之前）钉住。原来在 require 之后才取 currentStation()——登录框是嵌套事件循环，
    // 工程师输口令那十几秒里换型都会换掉当前工位，上下限就写进另一个有同名节点的工位
    const QString strStation = currentStation();   // 20261029 ZJH 双击那一刻检查项表显示的工位（检查项不带工位名）
    // 20260915 ZJH M8-T2：第一道是权限——操作员双击会弹登录框，登上工程师/管理员当场放行，取消就什么都不发生
    if (!PermGuard::instance().require(Capability::EditParams)) return;
    // 20260915 ZJH 节点名优先用打包时填的 strNode；没填（老算子/回放）就从「节点.字段」里取点号前那段
    QString strNode = item.strNode;
    if (strNode.isEmpty()) strNode = item.strSource.section(QLatin1Char('.'), 0, -2);  // 20261031 ZJH 从「节点.字段」取最后一个点号前的部分
    // 20261029 ZJH 审核 S9：登录框关了之后再核一次——钉住的工位此刻还在方案里（登录期间可能被换型换掉了），不在就说清、不写
    const vision::StationDef* pDef = m_solution.station(strStation);
    if (!pDef) {   // 20261029 ZJH 工位没了
        m_pFooter->showHint(tr("工位「%1」已不在当前方案里，这一项改不了").arg(strStation), 5000);   // 20261029 ZJH 点名是哪个工位
        return;   // 20261029 ZJH 不写
    }
    // 20260925 ZJH A7：**从机工位不在这里改**。这里改的只是主机这份方案，不会下发到从机——
    // 从机照旧按老限值判，底栏却会说「下一件起生效」；下次重新装配时两边指纹对不上还会停线。
    // 与其开一个改了也没用的窗，不如一开始就说清楚去哪改
    if (pDef && pDef->strExecutor.startsWith(QStringLiteral("slave:"))) {
        m_pFooter->showHint(tr("「%1」在从机上跑，这里改的上下限不会下发到从机——请到从机上改").arg(strStation), 6000);  // 20261031 ZJH 底栏说去从机上改
        return;  // 20261031 ZJH 不开小窗
    }
    const auto* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 在工位流程里找这个节点
    if (!pNode) {  // 20261031 ZJH 节点不存在
        m_pFooter->showHint(tr("找不到节点「%1」，这一项改不了").arg(strNode), 4000);  // 20261031 ZJH 说明改不了
        return;    // 20261031 ZJH 不开小窗
    }
    // 20260915 ZJH 上下限存在哪两个键：按算子的 ParamSpec 只认 Judge 档（与判定页同一条解析，见 JudgeMath.h）
    const QVector<abi::ParamSpec> vecSpecs = m_registry.paramSpecs(pNode->strType);
    const LimitKeys keys = limitKeysOf(pNode->strType, vecSpecs, item.strSource, item.strName);   // 20260929 ZJH P5e-4：计算节点的项在规则原文里
    if (!keys.found()) {  // 20261031 ZJH 算子没有对应的判定参数
        m_pFooter->showHint(tr("「%1」的上下限不是这个算子的判定参数，只能在流程里改").arg(trTool(item.strName)), 5000);   // 20261031 ZJH 说明只能在流程里改
        return;           // 20261031 ZJH 不开小窗
    }
    LimitEditDialog::Setup setup;           // 20261031 ZJH 小窗的初始数据
    setup.strStation = strStation;          // 20261029 ZJH 审核 S9：标题点明改的是哪个工位（同构工位节点同名，光看项名分不出来）
    setup.strItem = trTool(item.strName);   // 20260930 ZJH P6g：对话框里只上屏（取键用上面的 item 原文）
    setup.strUnit = trTool(item.strUnit);   // 20261031 ZJH 单位译成界面语言
    setup.keys = keys;                      // 20261031 ZJH 上下限存在哪两个键
    setup.dMin = item.dMin;                 // 20261031 ZJH 当前下限
    setup.dMax = item.dMax;                 // 20261031 ZJH 当前上限
    setup.dValue = item.dValue;            // 20261031 ZJH 本件实测值
    setup.nShared = spread.n;              // 20260928 ZJH ⑤b P3c：逐个检测时几个共用这对限值
    setup.strInstTag = instanceTag(item);  // 被点的是第几个
    setup.nSetValid = spread.nValid;       // 20261031 ZJH 共用限值的几个里有效的个数
    setup.dSetLo = spread.dLo;             // 20261031 ZJH 实测最小值
    setup.dSetHi = spread.dHi;                      // 20261031 ZJH 实测最大值
    for (const abi::ParamSpec& spec : vecSpecs) {   // 小数位跟参数规格，写回的数才与参数表显示的一致
        if (spec.strKey == keys.strMinKey || spec.strKey == keys.strMaxKey) { setup.nDecimals = spec.nDecimals; break; }  // 20261031 ZJH 找到上下限键的规格就取它的小数位
    }
    if (keys.isRule()) setup.nDecimals = 4;   // 20260929 ZJH P5e-4：规则的上下限没有规格小数位，取 4 位
    // 20260925 ZJH A7：把这一项最近的实测拷给小窗做试算。series() 的指针**当场拷完就放手**：
    // 下面 exec 是嵌套事件循环，工位还在跑，SpcStore 插入新序列时 QHash 扩容会让它悬空。
    // 键用打包时填的 item.strNode 原值（SPC 就是按它记的），不用上面从 strSource 推出来的那个
    if (m_pSpcStore) {
        // 20260928 ZJH ⑤b P7c（R13）：固定穴位每穴一条序列——改限按全部穴位合并试算（限值是全部穴共用的），带记录号数件
        const SpcMerged merged = m_pSpcStore->mergedOf(strStation, item.strNode, item.strName);
        setup.vecRecent = merged.vecValues;  // 20261031 ZJH 最近的实测值
        setup.vecRecentRecords = merged.vecRecords;  // 20261031 ZJH 对应的记录号
        setup.nInvalid = merged.nInvalid;            // 20261031 ZJH 无效值的个数
        setup.nCavities = merged.nCavities;          // 20261031 ZJH 合并了几个穴位
        if (!merged.vecValues.isEmpty()) {           // 20261031 ZJH 有实测才算起始时刻
            // 20260925 ZJH 时间戳是 steady_clock（foundation::nowUs，开机以来的微秒），不是墙钟——
            // 直接格式化会是乱数。换算：现在的墙钟 − (现在 − 首件)
            const qint64 nAgoMs = (foundation::nowUs() - merged.nFirstTsUs) / 1000;
            setup.strSince = QDateTime::currentDateTime().addMSecs(-nAgoMs).toString(QStringLiteral("HH:mm"));  // 20261031 ZJH 换成墙钟的时分，告诉人从几点起的数据
        }
    }
    LimitEditDialog dlg(setup, this);              // 20261031 ZJH 模态改限小窗
    if (dlg.exec() != QDialog::Accepted) return;   // 合法性已在对话框的 accept 里查过
    // 20260915 ZJH 写回：先下限后上限，第一个失败就停（只写一半会造出 min>max 这种比不改更糟的状态，与判定页同款）。
    // 审计不在这里记——Solution::setParam 自己记「从 A 到 B」，两处都记会出双条
    // 20260915 ZJH 真机第一轮：没改数就点「写入」，审计记了两条 "385 -> 385" / "420 -> 420"——没有信息量还占行。
    // 只写真改了的那一边；两边都没改就只提示不写（也不发 paramCommitted，别的窗口没东西要刷）
    const bool bMinChanged = !keys.strMinKey.isEmpty() && dlg.minValue() != item.dMin;
    const bool bMaxChanged = !keys.strMaxKey.isEmpty() && dlg.maxValue() != item.dMax;  // 20261031 ZJH 上限是否真改了
    if (!bMinChanged && !bMaxChanged) {  // 20261031 ZJH 两边都没改
        m_pFooter->showHint(tr("「%1」的上下限没有改动").arg(trTool(item.strName)), 3000);        // 20261031 ZJH 只提示不写
        return;  // 20261031 ZJH 不发信号
    }
    QString strErr;  // 20261031 ZJH 写参数失败的原因
    QStringList lstFixes;  // 20261031 ZJH 写参数时被修正的项
    // 20260929 ZJH P5e-4：落成要写的参数（计算节点的项只写一次 rules）。规则原文**在小窗关了之后重取**：小窗开着时别处可能改过规则
    QString strRulesNow;
    if (keys.isRule()) {   // 20261031 ZJH 计算节点：规则原文要现取
        const vision::StationDef* pDefNow = m_solution.station(strStation);  // 20261031 ZJH 方案里此刻的工位
        const vision::FlowNode* pNodeNow = pDefNow ? pDefNow->flow.node(strNode) : nullptr;  // 20261031 ZJH 此刻的节点
        strRulesNow = pNodeNow ? pNodeNow->params.value(QStringLiteral("rules")).toString() : QString();  // 20261031 ZJH 节点此刻的规则原文
    }
    QVector<QPair<QString, QVariant>> vecWrites;  // 20261031 ZJH 要写的参数键与值
    if (!limitWrites(keys, strRulesNow, dlg.minValue(), dlg.maxValue(), bMinChanged, bMaxChanged, &vecWrites, &strErr)) {  // 20261031 ZJH 落成写入列表失败
        m_pFooter->showHint(tr("上下限没写进去：%1").arg(strErr), 5000);  // 20261031 ZJH 说明原因
        return;  // 20261031 ZJH 一个都不写
    }
    for (const QPair<QString, QVariant>& w : vecWrites) {   // 先下后上，第一个失败就停
        if (!m_solution.setParam(strStation, strNode, w.first, w.second, m_registry, &strErr, &lstFixes)) {  // 20261031 ZJH 写这一个参数失败
            const QString strWhat = keys.isRule() ? tr("上下限") : (w.first == keys.strMinKey ? tr("下限") : tr("上限"));  // 20261031 ZJH 失败的是哪一边
            m_pFooter->showHint(tr("%1没写进去：%2").arg(strWhat, strErr), 5000);  // 20261031 ZJH 底栏说明哪一边没写进去
            recordUndoStep(tr("改「%1」的上下限").arg(trTool(item.strName)));   // 20261025 ZJH P2-b：前面写成的那个也是一步（没写成任何一个不压）
            return;  // 20261031 ZJH 后面的不写
        }
    }
    recordUndoStep(tr("改「%1」的上下限").arg(trTool(item.strName)));   // 20261025 ZJH P2-b：改限小窗直写方案——事后登记成一步
    // 20261031 ZJH 底栏报新的上下限，缺的一边按无穷显示
    m_pFooter->showHint(tr("「%1」上下限已改为 %2，下一件起生效").arg(trTool(item.strName),
                        formatRange(keys.strMinKey.isEmpty() ? -1e9 : dlg.minValue(), keys.strMaxKey.isEmpty() ? 1e9 : dlg.maxValue(), item.strUnit)), 4000);
    refreshParams();   // 本窗口的只读参数页签
    emit paramCommitted(strStation, strNode, bMaxChanged ? keys.strMaxKey : keys.strMinKey);  // 20261031 ZJH 通知别的窗口这个节点的参数变了
}

// 20261031 ZJH 左栏当前选中的工位
QString RunWindow::currentStation() const {
    return m_pRail->currentStation();  // 20261031 ZJH 转问左栏
}

// 20261031 ZJH 左栏当前选中的节点
QString RunWindow::currentNode() const {
    return m_pRail->currentNode();  // 20261031 ZJH 转问左栏
}

// 20261031 ZJH 这个工位此刻在格子里显示的帧（所见即所得），可能为空
abi::FramePtr RunWindow::currentFrame(const QString& strStation) const {
    // 20260909 ZJH U1-d Task 6：这个工位那一格此刻显示的帧（可空）。转调格子里那个视图的 currentFrame()，
    // 不用 m_mapLatest 里缓存的那条记录——两者在"格冻结着"或"nodesKnown 拦下了这条记录"时并不相同，而用户
    // 眼睛看到的是**格子里**那一张，设置窗口该拿的就是它（所见即所得，同 FlowEditController::previewFrame 的口径）。
    // 工位不在网格里（超过 9 个被截掉、名字对不上）时 view() 返回空指针，这里给一个空 FramePtr——设置窗口
    // 收到空帧会显示「无工作图：换图…或抓当前帧」，比崩掉或凭空造一帧诚实
    // 20261026 ZJH P2-e2b 评审 C1：装配合格格画的可能是同一台相机另一个位置的帧——格子此刻不是这个工位的，就拿这个工位自己最近那条（模板页「当前帧」训练、
    // 节点设置工作图、标定向导都按工位要图：拿成别的位置的会静默训错）
    const auto fnOwn = [this](const QString& strSt, ImageViewPort* pV) -> abi::FramePtr {
        const QString strKey = m_pGrid->tileOfStation(strSt);   // 20261026 ZJH 它落在哪一格
        if (m_mapMergedTiles.contains(strKey) && stationShownOn(strKey) != strSt) {   // 20261026 ZJH 合格格此刻是别的位置
            const auto it = m_mapLatest.constFind(strSt);   // 20261026 ZJH 它自己最近一条
            return it != m_mapLatest.constEnd() ? it.value().pFrame : abi::FramePtr();  // 20261031 ZJH 有就取它的帧，没有为空
        }
        return pV ? pV->currentFrame() : abi::FramePtr();   // 20261026 ZJH 格子里那一张（所见即所得）
    };
    ImageViewPort* pView = m_pGrid->view(strStation);       // 20261031 ZJH 这个工位的格子
    if (!pView) {   // 20261011 ZJH Q3-T5：记录工位不占格子——退到它跟的位置工位那一格（同一台相机、同一张图）
        const vision::StationDef* pDef = m_solution.station(strStation);      // 20261031 ZJH 记录工位的定义
        const QString strFor = pDef ? pDef->extra.value(QLatin1String(assembly::kRecordForKey)).toString() : QString();  // 20261031 ZJH 它跟的位置工位名
        if (!strFor.isEmpty()) return fnOwn(strFor, m_pGrid->view(strFor));   // 20261026 ZJH 同样按它跟的那个位置工位要
    }
    return fnOwn(strStation, pView);  // 20261031 ZJH 按工位自己的格子取
}

// 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：判断"这条记录里的节点名，方案当前流程还认不认"，
// onFlushed 写缓存与 replayStationFromCache() 里 setNodes 之前都要过这一闸，避免各自核一遍时漏改一处。
// pDisplay 为空（只带计数不带显示包的记录）没有节点名可核，视为放行；查不到工位（方案里已删掉它）按
// "不认得"处理，与原来内联在 onFlushed 里的判断等价（只是从"只挡 setNodes"扩到"缓存写入也要挡"）
bool RunWindow::nodesKnown(const QString& strStation, const vision::DisplayPack* pDisplay) const {
    if (!pDisplay) return true;    // 20261031 ZJH 没有显示包：没有节点名可核，放行
    const vision::StationDef* pStation = m_solution.station(strStation);  // 20261031 ZJH 方案里此刻的工位
    if (!pStation) return false;   // 查不到工位同样按"不认得"处理，不喂节点/不进缓存
    for (const vision::NodeBrief& brief : pDisplay->nodes) {     // 20261031 ZJH 逐个核记录里的节点名
        if (!pStation->flow.node(brief.strNode)) return false;   // 一个陌生名字就够判定整条记录过期
    }
    return true;  // 20261031 ZJH 全部认得
}

// 20261031 ZJH 节流器每工位最多每秒 10 次推来最近一条：更新计数、缓存、格子与选中工位的右栏
void RunWindow::onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters) {
    // 20260904 ZJH DisplayThrottle::flushed：每工位最多 10 次/秒，主线程直连调用。累计态对所有工位都要更新——
    // 不管这个工位现在是不是被选中，切回去看的时候数字不能是断的
    const auto it = m_mapCounter.constFind(strStation);
    // 20260905 ZJH S2-b Task 4：软触发超时报警——趁 it 还指向"上一条快照"（下面 m_mapCounter[strStation]=counters
    // 一旦执行就把它盖掉了），先取出待比较的 nTimeouts。只在这一条比上一条真的涨了才弹一次提示，不是每条
    // onFlushed（≤10 次/秒）都重复报同一次超时
    const quint64 nTimeoutsBefore = it == m_mapCounter.constEnd() ? 0 : it->nTimeouts;
    m_mapCounter[strStation] = counters;  // 20261031 ZJH 累计计数更新成这一条的
    // 20260907 ZJH 评审修复轮 1 M3：原先这里还有一行 nBefore/m_nTotal += counters.nRuns - nBefore，累计一个
    // "全部工位总产量"——五区布局定稿后底栏/顶栏/判定块没有任何一处展示这个总数（`grep -rn m_nTotal src` 只有
    // 声明和这一处自增，找不到第三处读取者），是从旧版状态栏基串搬过来时没跟着一起删掉的死状态。字段与
    // 计算一并删除，不再徒增一次 QMap::constFind 结果的解引用
    // 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：原先这里无条件写缓存，节点名过不过闸只影响下面
    // 的 setNodes——被闸挡下的旧拓扑记录本体照样进了 m_mapLatest，而 replayStationFromCache()（切工位/解冻
    // 都会调）直接拿缓存 setNodes 不再过闸，鬼影行就从这条路复活。改为先算好 nodesKnown 结果，写缓存与下面
    // 的 setNodes 共用同一次判断——过不了闸的记录只在上面更新了 m_mapCounter，缓存与节点回填都跳过，等下一条
    // 新拓扑记录到达再补上
    const bool bNodesKnown = nodesKnown(strStation, latest.pDisplay.get());
    if (bNodesKnown) {  // 20261031 ZJH 节点都认得：写缓存
        m_mapLatest[strStation] = latest;       // 20260904 ZJH 留一份"这个工位最近一条"，切工位回来时 onStationSelected 要用
        // 20261102 ZJH P3-4（用户 11-01 现场走查第 11 条「开线后停在上下限页不刷新」）：当前工位来了新记录、总表开着——排一次刷新（1 秒节流）
        if (strStation == currentStation()) scheduleLimitSheetRefresh();
        // 20261021 ZJH Q17-P4：装配节点工作区正看着这个位置工位的图 / 这个装配工位的工步——换上这一条、刷摘要
        // 20261021 ZJH Q17 评审 A-9：只在调机态（生产态节点工作区不上屏）；F21：位置工位的记录只换钉的图，装配工位自己的记录才整板取状态刷摘要
        if (m_bAsmNodeView && m_pFlowEditor && AppMode::instance().mode() == AppMode::Mode::Setup) {
            // 20261031 ZJH 这条记录是不是节点工作区此刻钉着看的那个位置工位
            const bool bShotStation = m_nAsmShotChoice >= 0 && m_nAsmShotChoice < m_vecAsmShotPositions.size()
                                      && m_vecAsmShotPositions.at(m_nAsmShotChoice).strStation == strStation;
            if (strStation == (m_pRail ? m_pRail->currentStation() : QString())) refreshAsmNodeExtras();   // 20261021 ZJH 装配工位跑完一轮：摘要与图都跟上
            else if (bShotStation) m_pFlowEditor->pinPreview(latest, m_vecAsmShotPositions.at(m_nAsmShotChoice).strMarkNode);   // 20261021 ZJH 只换图
        }
    }

    if (counters.nTimeouts > nTimeoutsBefore) {  // 20261031 ZJH 超时计数比上一条涨了：报一次
        m_pFooter->showHint(tr("工位 %1 软触发超时（累计 %2）").arg(strStation).arg(counters.nTimeouts), 4000);  // 20261031 ZJH 底栏提示哪个工位超时、累计几次
    }

    m_pRail->setStationState(strStation, counters, latest.bOk);  // 20261031 ZJH 左栏工位行的计数与好坏圆点
    // 20260904 ZJH 节点级明细只喂给"当前选中工位"：RailBar 只有一份 m_pNodes，推非当前工位的数据进去也白推
    // （下次真选中它时 onStationSelected 会重新播种），latest.pDisplay 判空防那种"只带计数不带显示包"的记录
    if (strStation == m_pRail->currentStation() && latest.pDisplay) {
        // 20260907 ZJH 终审 F1 纵深防御（第二道闸）：节流器那一侧已经在 replaceFlow 那一刻 dropStation 过
        // （main.cpp 的 setFlowChanged 接线），这里再核一次"这一条记录里的节点名，方案的新流程还认不认"。
        // 认不到就只更新计数、不喂 setNodes——RailBar 的合并模型见到陌生名字会新建一行灰"未跑"，那就是鬼影行。
        // 会走到这里的是「dropStation 之后、装配器重启之前，旧拓扑的工位线程又发布了一条记录」这条窄缝：
        // FlowEditController::applyTopology 是先 replaceFlow（触发 dropStation）后 fnApplyTopology（才 stopAll），
        // 中间这几百毫秒里旧线程仍在跑，第一道闸挡不住它之后新产生的记录。判断结果已在上面算好（bNodesKnown），
        // 这里直接复用，不重复遍历一次 latest.pDisplay->nodes
        if (bNodesKnown) m_pRail->setNodes(strStation, latest.pDisplay->nodes);
    }

    // 20260907 ZJH 终审 I-2（取代原计划的"只给 feedTile 加一道守卫"）：节点名过不了 nodesKnown 这道闸的记录，
    // 从这里整条早退，一件显示都不驱动。为什么不是"只挡格"：格与右栏（判定块/检查项表/底栏本帧三件）讲的是
    // 同一条记录，只挡住格会让格停在旧图、右栏却继续跟着这条旧拓扑记录跳，正是 HalconView 终审 I3 反复修过的
    // "屏幕上这张图与它旁边的判定不同源"缺陷，只是从一格之内扩到了整屏。为什么早退不会推翻 onFlowChanged 的
    // 清空：那边刚 clearStation() 把格清成黑屏 + None + 「—」，这里一条都不画，格就老老实实停在清空态等新拓扑
    // 的第一条记录，而不是被这条窄缝里漏出来的旧记录重新画上一张按旧流程算出来的轮廓。为什么早退在 admit()
    // **之前**：旧记录不该消耗用户刚按下的那一次 arm——单帧态下按「下一帧」等的是"下一条**能看**的帧"，被
    // 一条注定不显示的旧记录吃掉，按钮就白按了一次（StepGate 的 armed 是一次性的，见 StepGate::admit）。
    // 上面 m_mapCounter/setStationState/超时提示三处照旧执行：计数是跨拓扑连续的流水账，不该因为换了流程就断。
    // 底栏跨帧累计只对当前选中工位补一次——非选中工位的底栏此刻没人看，同下面第 ③ 步的既有分工
    if (!bNodesKnown) {
        if (strStation == m_pRail->currentStation()) {  // 20261031 ZJH 只给当前选中工位补底栏累计
            m_pFooter->setCumulative(counters.nPass, counters.nNotOk, counters.nDropped);  // 20261031 ZJH 跨帧累计照走
        }
        return;  // 20261031 ZJH 过期拓扑的记录不驱动任何显示
    }

    // 20260907 ZJH U1-c Task 3 数据流第 ② 步：**每个**工位都把这一条摊到自己那一格上（图像 + 迷你判定块 +
    // 件号）。这是从"图像区只画当前选中工位"到"九宫格同时看全部工位"的核心改动——非选中工位的格子不再是
    // 摆着好看的占位，它必须实时反映各自工位的实况，否则多工位网格这个功能本身就不成立。冻结的格由 feedTile
    // 内部整条跳过（bThroughFreeze=false），只有下面第 ③ 步的单帧放行才有资格穿透冻结
    feedTile(strStation, latest, false);   // 20261102 ZJH 每个工位都喂自己那一格，冻结着的格不穿透

    // 20260907 ZJH U1-a Task 4：判定块/检查项表/图像/底栏计数四个"这个工位当前长什么样"的展示，只对当前选中
    // 工位更新——非当前工位此刻没人看，往这四处推数据也白推（下次真选中它时 onStationSelected 会从 m_mapLatest/
    // m_mapCounter 重播）。这与旧版 updateStatusBar() 每条 onFlushed 都无条件重刷不同：旧版重刷是因为它每次都要
    // 重新问一遍"当前选中工位是谁"再查缓存，効果与本写法在稳态下完全等价（缓存内容不变，重算结果也不变），
    // 只是本写法省掉了非选中工位触发时的多余计算/重绘，报告里写了这处优化
    if (strStation != m_pRail->currentStation()) return;

    // 20260907 ZJH U1-c Task 3 数据流第 ③ 步：这一条要不要上右栏，由 StepGate 裁决（U1-c Task 1 状态机）。
    // 实时模式 admit() 恒真，行为与 U1-a 完全一致；单帧模式只有用户刚按过「下一帧」（armed）才放行**恰好
    // 这一条**，随后自动回到拦截。这一句取代了 U1-a 的 `if (m_pView->frozen())` 判断——冻结从"视图上的一个
    // 布尔"升级成"窗口的一种模式"，判据的唯一真相来源随之搬到状态机里；格子的冻结标志位仍然存在，但它现在
    // 是本类下发的**结果**（applyViewMode 里 setFrozen），不再是被回读的判据，两处不会各说各话。
    // 20260907 ZJH T5 终审 I4／Ruling 10 的语义原样保留（这也是本任务在简报之外多写的一行 setCumulative）：
    // 拦下这一条时右栏的本帧数据三件（判定块、检查项表、底栏件号与节拍）一起停住——它们必须和屏幕上这张图
    // 同源（同 HalconView 终审 I3）；但底栏的**跨帧累计**（OK/NG/丢帧）继续走，操作员盯着单帧画面研究细节时
    // 仍然需要知道流水线这会儿又产了多少件、丢了几帧。简报只写了 `if (!admit()) return;`，直接照抄会把这半条
    // 已经上线的语义悄悄退回去
    if (!m_stepGate.admit()) {
        m_pFooter->setCumulative(counters.nPass, counters.nNotOk, counters.nDropped);  // 20261031 ZJH 被拦下也照走跨帧累计
        return;  // 20261031 ZJH 右栏本帧三件停住
    }

    // 20260907 ZJH 件号：pFrame 为空（桥在途上限，或 bHasFrame=false 的超时记录）时按 Frame.h 的既有约定
    // "nPartNo==0 表示未知"处理，VerdictBlock 会把 0 渲染成「件号 —」，不是显示一个会被误读成"第 0 件"的数字
    const quint64 nPartNo = latest.pFrame ? latest.pFrame->nPartNo : latest.nPartNo;   // 20261021 ZJH HC13-P3（评审 B-I3）：无帧记录用记录自带的件号（原来写「—」）
    // 20260907 ZJH 判定块：bHasFrame 为假（超时，没有帧也没有判定）一律 Ng，不看 latest.bOk 里可能残留的值——
    // 控制端裁定：宁可保守报"不合格"，也不信任一条本就没跑完的记录里的判定字段
    // 20260907 ZJH T5 终审 m3（D10）：耗时改用端到端时延 nLatencyUs（=完成时刻-取帧时刻，SignalBridge.cpp 填），
    // 不再是 nTotalUs（节流器合帧/引擎内部耗时，与底栏"节拍"是同一个数——判定块与底栏该显示两件不同的事）
    m_pVerdict->setVerdict(latest.bHasFrame ? (latest.bOk ? VerdictBlock::Verdict::Ok : VerdictBlock::Verdict::Ng)
                                             : VerdictBlock::Verdict::Ng,
                            nPartNo, latest.nLatencyUs);
    // 20261031 ZJH 检查项表换成这一条的检查项与节点错误
    m_pChecks->setContent(latest.pDisplay ? latest.pDisplay->items : QVector<abi::CheckItem>(),
                          nodeErrorsOf(latest.pDisplay.get()));
    // 20260907 ZJH U1-c Task 3：单帧模式下被放行的这一条，格子上还没有它——上面第 ② 步的 feedTile 撞在冻结
    // 上被跳过了（格子正是在进入单帧那一刻被 applyViewMode 冻住的）。这里补一次穿透冻结的
    // feedTile（解冻 → showRecord → 再冻回去，因为 HalconView::setFrozen 只翻标志位不重画），格子就停在
    // 用户"点一次下一帧"要看的那一帧上，与右栏四件同源。实时模式什么都不用做：第 ② 步已经画过一遍，
    // 再画一遍只是白白多一次 HALCON 底图 + 叠加 + FlushBuffer
    if (m_stepGate.mode() == StepGate::Mode::Step) {
        m_stepTimer.stop();   // 20260907 ZJH 等到帧了：超时轮询就地收工，不留一个还在空转、下一次 arm 时要靠 start() 重置的定时器
        feedTile(strStation, latest, true);  // 20261031 ZJH 穿透冻结画上放行的这一条
    }
    m_pFooter->setCounters(nPartNo, counters.nPass, counters.nNotOk, latest.nTotalUs, counters.nDropped);  // 20261031 ZJH 底栏件号、累计、节拍与丢帧
    // 20260914 ZJH 漏件累计没有推送出口（它是个计数，不是事件），随每条记录到达顺手读一次。
    // partStats() 架构线已核过可在界面线程调（带锁）。放在这里而不是定时器：没有记录就没有新漏件
    if (m_fnMissed) m_pLinkStrip->setMissed(m_fnMissed());
    // 20260907 ZJH 评审修复轮 1 M7：顶栏运行态 chip 只在用户点「启动/停止」按钮时由 onToggleRun 主动刷新
    // （见该函数），装配器自己因故停止（比如某工位反复异常触发看门狗后自我停机）不会经过 onToggleRun 这条路径，
    // chip 会一直停留在「运行中」——这里趁每条记录到达时顺手用 m_fnIsRunning() 现问一次真实运行态，与显示
    // 同步。放在函数末尾（同 strStation 是否为当前选中工位一个判断域）而不是函数最开头：不需要每工位每条
    // 记录都问一次同一个全局状态，等真正要刷新界面这一刻问一次即可，语义上也更贴近"界面这一帧该显示什么"
    refreshLineState();   // 20261015 ZJH Q13a-T3：现问产线运行时（原来现问 m_fnIsRunning）
}

// 20261031 ZJH 左栏选中了某个工位：编辑区、网格外框、右栏与顶栏一起切到这个工位
void RunWindow::onStationSelected(const QString& strStation) {
    // 20260925 ZJH B8：停在第 ④ 步时换了工位，总表跟着换（撤回记录属于上一个工位，setRows 里作废）
    if (m_pLimitSheet && m_pLimitSheet->isVisible()) refreshLimitSheet();
    // 20260922 ZJH 窗口收敛：左栏换工位 → 调机态那块编辑区跟着换。
    // 第①步漏了这一条（只接了 applyPanels），表现是换了工位画布仍显示上一个工位的流程。
    // 排在函数开头：下面那些动作（清过滤器、换相机链路）与编辑区无关，谁先谁后都行，
    // 而放开头能保证任何一条提前 return 的支路也不会漏掉
    syncFlowEditorStation();
    placeSetupCenter(false);   // 20261010 ZJH Q1-13：换到 / 换走装配工位时，中央两格在阶段板与画布之间切换
    // 20261024 ZJH P2-a3：左栏工位列表选中跟上（检测换检测时 placeSetupLayout 不重跑）；评审：只在调机态（生产态看不见它，每次点格子白算一遍）
    if (AppMode::instance().mode() == AppMode::Mode::Setup) refreshSetupStationList();
    followDashboardStation();  // 20261011 ZJH Q3-T5：A 面看板跟左栏（装配 / 位置 / 记录工位 → 它的装配工位）
    // 20260907 ZJH U1-c Task 3（承接 U1-a 评审修复轮 1 I3 的同一条结论，语义从"解冻"升级成"回实时"）：
    // 切工位一律退出单帧模式。单帧是"把**这个**工位的这一帧看仔细"，换了工位就不再是那一帧、也不再是那个
    // 工位，继续留在单帧态只会让新工位的格子凭空冻着不动，而右栏下面几行已经刷成新工位的数据——正是 I3 那次
    // "A 工位的图配 B 工位的判定"的同一类不同源缺陷。三件事一起做，缺一不可：① 旧工位那一格解冻（不解的话
    // 它会永远停在切走前那一帧，而它仍然摆在网格里给人看）；② 状态机回 Live（否则下一条记录会被 admit()
    // 拦下，右栏再也不动）；③ 顶栏视图模式按钮的外观掰回「实时」并关掉两个快捷键（TopBar::setViewMode 只摆外观、
    // 不发信号，不会绕一圈回来）。界面不能在模式上说谎——同 S1-b Ruling 14
    // 20260907 ZJH 终审 F3 + F4：这一整段换成 returnToLive()（三处共用的回实时实现，见头文件声明处注释）。
    // 原地展开的那一版有两个缺陷：① 解冻那句带了 `strPrev != strStation` 的半条件——用户在单帧态下又点了一次
    // **当前**这个工位（左栏点同一行、或点了它自己那一格），旧路径判"没换工位"于是跳过解冻，而模式已经掰回
    // 实时、快捷键也关了，格子就永远冻在那一帧、再也没有任何入口能解开它；② 漏了 setNextFrameEnabled(false)，
    // 顶栏「下一帧」按钮留在可点状态，点下去 onNextFrame 第一句判模式直接 return，按钮看着能用其实是死的。
    // 解冻目标取 m_pGrid->selected()（切换**之前**的那一格）——必须在下面 setSelected 改掉它之前取，取到空串
    // （网格刚建好还没选过任何一格）时 returnToLive 内部跳过解冻
    // 20261029 ZJH 审核 S8：预览态下切工位，returnToLive 先还预览那台相机。还不回去时它留在预览、底栏说原因，这里**照常切过去**：
    // 左栏在发这个信号之前已经换了当前工位，拒绝要把左栏掰回去；而 leavePreview 失败时已清掉预览记号，拒了也留不住什么
    returnToLive(m_pGrid->stationOfTile(m_pGrid->selected()));   // 20261026 ZJH P2-e2：选中的可能是副格——解冻它的工位
    // 20260907 ZJH U1-c Task 3：网格的选中外框跟着切。放大态下 StationGrid::setSelected 内部还会顺带换掉
    // 当前可见的那一格（applyZoomVisibility），所以"放大着切工位"看到的是新工位被放大，不是一片空白
    // 20261026 ZJH P2-e2 评审 m3：外框已经在这个工位的副格上就不挪（点副格时这里先挪到第一格、再挪回副格，翻页 / 重摆两遍）
    if (m_pGrid->selected() == strStation || m_pGrid->stationOfTile(m_pGrid->selected()) != strStation) m_pGrid->setSelected(strStation);
    // 20260904 ZJH RailBar::stationSelected：用户点了别的工位行，或 setStations() 选中第一项时触发（主线程直连）。
    // 切工位先回到"看这个工位全貌"的初始态：叠加、检查项表、参数页签都清掉节点级过滤
    // 20260907 ZJH U1-c Task 3：叠加过滤器改下发到**新工位那一格**的视图。旧工位那一格的过滤器不用管——
    // 它此后显示的是自己工位的全部图元还是某个节点的图元，取决于用户上次在它上面选过什么节点；下次切回去
    // 时这几行会再跑一遍把它清掉，而在那之前它并不是"当前正在被节点树驱动"的那一格
    setTileNodeFilter(strStation, QString());
    m_pChecks->setNodeFilter(QString());         // 20261031 ZJH 检查项表不再按节点过滤
    m_pProps->showNode(strStation, QString());   // 空节点名 = 清空（PropertyPanel::showNode 注释原文）
    // 20260909 ZJH U1-d Task 6：切工位把节点选中清掉了（RailBar 切工位时内部 m_strNode.clear()），「模板设置」
    // 随之失效——它要设置的是"某一个节点"，没有节点就没有对象。用 currentNode() 现问而不是直接写 false：
    // 判据与 onNodeSelected 那一处逐字相同，将来若 RailBar 改成"切工位保留同名节点选中"，两处会一起跟上
    m_pTopBar->setNodeSetupEnabled(!m_pRail->currentNode().isEmpty());

    // 20260904 ZJH Ruling 10 播种（Ruling 11 改用显式入口）：选中工位后、第一条记录到达前，先把这个工位在
    // 方案里的完整节点链铺一遍灰色，操作员不用等流水线跑完一轮就能看到链条有几步、叫什么名字
    if (const vision::StationDef* pStation = m_solution.station(strStation)) {
        QStringList lstNodeNames;  // 20261031 ZJH 方案里这个工位的节点名
        lstNodeNames.reserve(pStation->flow.nodes.size());  // 20261031 ZJH 预留容量
        for (const vision::FlowNode& node : pStation->flow.nodes) lstNodeNames << node.strName;  // 20261031 ZJH 按流程顺序收集节点名
        m_pRail->setNodeNames(strStation, lstNodeNames);    // 20261031 ZJH 左栏先铺一遍全灰的节点链
        // 20260907 ZJH U1-a Task 4：TopBar「工位」chip——与上面播种节点链同一处取 StationDef，顺手把触发模式
        // 亮出来。20260907 ZJH T5 终审 m1：原样透出 Station.h 的英文名对操作员不友好，改用 triggerModeText()
        // 转成中文再显示；Station.h/.cpp 本身的英文名不动（那是方案 JSON 的持久化字面量）。20260907 ZJH U1-b
        // Task 4：triggerModeText() 抽成 TriggerModeText.h 共用头后直接收 TriggerMode 本身，不用再先调
        // triggerModeName() 转一道
        m_pTopBar->setStation(strStation, triggerModeText(pStation->trigger));
        // 20260909 ZJH U1-e A（设计 §3.5）：文件/文件夹来源的工位压根没有相机（装配器不建，见 SolutionAssembler::
        // build 里 frameSourceOf 那一段）。顶栏相机 chip 若还留着上一个工位的"相机 X 已恢复"或初始文案，操作员会
        // 以为这一站也有一台相机在跑，进而把"图不刷新"往相机方向查——界面不能在这件事上说谎（同 S1-b Ruling 14）。
        // bOk 传真：这不是故障态，是这一站本来就该有的样子，不该染成告警红。相机来源保持现状（chip 由
        // onCameraLinkChanged 按真实链路状态驱动，本处一个字都不改）
        // 20260909 ZJH 修复轮 1（I2）：else 分支不能省。切到文件来源工位写了这句之后，再切回一个相机来源的
        // 工位时，chip 会原样留着「文件回放（不开相机）」——那句话此刻是彻头彻尾的谎（这一站有相机、也在取流），
        // 而 onCameraLinkChanged 只在**链路状态发生变化**时才写这颗 chip（相机一直正常就永远不触发），
        // 靠它自愈是等不到的。回写空串：TopBar::refreshCameraChip 对空串的既有语义正是「相机 —」占位
        // （见该函数里的注释），意思是"这一站有相机，只是还没收到过任何链路事件"，与切工位那一刻的事实相符
        // 20260925 ZJH A8：闲话按工位定（文件回放 / 「相机 —」占位），但**有相机离线时离线优先**——
        // 原先切到相机来源的工位会把 chip 写成「相机 —」，一台正离线的相机就这样从顶栏上消失了
        // 20261010 ZJH Q1-13：装配工位（节拍帧源 Tick）也不开相机，但它不是文件回放——单说一句，免得人往文件夹方向查
        const vision::FrameSourceKind eSrc = vision::frameSourceOf(*pStation).kind;   // 20261010 ZJH 这一站的图从哪来
        // 20261031 ZJH 不开相机的工位说明图从哪来，相机来源为空串
        const QString strIdle = eSrc == vision::FrameSourceKind::Tick ? tr("装配节拍（不开相机）")
                                : eSrc != vision::FrameSourceKind::Camera ? tr("文件回放（不开相机）")
                                                                          : QString();
        const CameraChip chip = cameraChipOf(m_mapCamOffline, strIdle);    // 20261031 ZJH 有离线相机优先显示离线，否则用上面那句
        if (m_pFooter) m_pFooter->setCameraLink(chip.strText, chip.bOk);   // 20261028 ZJH P3-c：相机格在底栏
    }

    // 20260904 ZJH 切过去不该是黑屏（简报原文）：这个工位如果之前已经产出过记录（哪怕当时没被选中，工位仍在
    // 后台跑），立刻用缓存的最近一条刷一次判定块/图像/检查项表/底栏计数，不等下一次节流器 tick。没缓存（这个
    // 工位自进程启动起从没发布过记录）时四处都退到各自的空/灰初始态，等第一条 onFlushed 自然补上
    if (m_mapLatest.contains(strStation)) {
        // 20260907 ZJH T5 终审 D4：原地展开的四步（图像/检查项表/节点回填/判定块+底栏）抽成 replayStationFromCache()，
        // 与「回实时」「单帧超时回退」两处的追上逻辑共用同一份实现，见该方法声明处注释（RunWindow.h）与实现处注释
        replayStationFromCache(strStation);
    } else {  // 20261031 ZJH 这个工位从没出过记录
        // 20260904 ZJH 终审 C2：缓存未命中（这个工位自进程启动从没发布过记录——相机没起来、软触发还没来、
        // bLoop=false 的回放还没开始）时必须**显式清空**，不能让控件保持原样，否则操作员会把旧工位的画面
        // 当成新工位的实况读。
        // 20260907 ZJH U1-c Task 3：原来这里第一句是 m_pView->clear()——图像区只有一个视图，切过去时它显示
        // 的还是**上一个工位**的画面，必须涂黑。改成网格之后这一句删掉：每个工位有自己常驻的一格，新工位那
        // 一格里本来就只可能有它自己的内容（没出过记录就是黑的），根本不存在"串到别的工位画面"的问题；反过来
        // 若在这里 clearStation()，就会把这个工位好不容易攒下的画面在每次切过来时抹掉一次（缓存与格子内容
        // 并非永远同生共死：nodesKnown 拦下的记录只喂格不进缓存）。简报原话"onStationSelected 不再整块
        // clear() 图像区，只切右栏与选中格"。
        // 20261028 ZJH P3-z 订正：下面这段「回到 None、不是 Idle、本类无从得知」已不成立——产线在不在跑本类知道（lineRunning），
        // 停着摆待机、在跑才摆 None，见下面判定块那两行
        // 下面三处仍要显式清：检查项表给一份空表，判定块回到 None（灰底「--」，不是 Idle——这个工位是否在跑，
        // 本类无从单独得知，"已停止"那句话只应由真正停机时的 onToggleRun 说出口，见该函数），底栏计数清零。
        // 窄栏节点链已由上面的 setNodeNames 播种成全灰，不用再动
        m_pChecks->setContent(QVector<abi::CheckItem>(), QVector<NodeError>());
        // 20261028 ZJH P3-z 实机截图：开机停着时这里摆 None，画成「--」+「件号 — · 耗时 0 ms」，像跑过一件却没出结果。
        // 产线在不在跑本类其实知道（lineRunning）：没在跑摆待机（「待机」+「启动后显示本件判定」，设计 §7「停着写待机」）；
        // 在跑才摆 None（跑着、这个工位还没出过记录）
        if (lineRunning()) m_pVerdict->setVerdict(VerdictBlock::Verdict::None, 0, 0);   // 20261028 ZJH 在跑：答不出（还没记录）
        else m_pVerdict->setIdle();                                                      // 20261028 ZJH 停着：待机
        m_pFooter->setCounters(0, 0, 0, 0, 0);  // 20261031 ZJH 底栏计数全部清零
    }
}

// 20261031 ZJH 回到实时：先退预览，再停轮询、解冻那一格、闸放行、收快捷键与按钮，退不出预览返回假
bool RunWindow::returnToLive(const QString& strStationToUnfreeze) {
    // 20260907 ZJH 终审 I-4：「回到实时」这一整套六件事的唯一实现，三处调用（切工位 / 用户点回「实时」/
    // 当前工位流程被整段替换）共用。六件事必须**齐全**才算真的回到实时——少任何一件，界面记着的模式与它
    // 实际的行为就会对不上，操作员看到的是"点了实时但画面还是冻着""按钮能点但没反应"这类说不清的怪象。
    // 顺序有讲究：先停轮询（别让上一次 arm 留下的超时提示在回到实时之后才弹出来说"工位无新帧"），再解冻
    // （否则调用方紧接着的 replayStationFromCache 里 feedTile 的穿透会把格子又冻回去），最后才动模式与顶栏
    // 20261029 ZJH 审核 S8：预览态先把预览那台相机还回去。原来这里只把闸掰回 Live——切工位 / 流程替换 / 格子重排都走这里，
    // 相机留在自由出图、那个工位静默停检，顶栏却写「实时」，之后再也进不了、退不出预览。还不回去就**留在预览**（与 applyViewMode
    // 「退不出预览就绝不显示实时」同一口径），底栏说原因，交回假；调用方照常做它自己那部分（左栏已经换过去了，见 onStationSelected）
    if (m_stepGate.mode() == StepGate::Mode::Preview) {   // 20261029 ZJH 此刻在预览：先退预览
        QString strLeave;   // 20261029 ZJH 还相机失败的原因
        if (!leavePreview(&strLeave)) {   // 20261029 ZJH 还不回去：模式、顶栏一个字都不改
            m_pFooter->showHint(tr("退出预览失败：%1").arg(strLeave), 6000);   // 20261029 ZJH 如实说（与轮换钮同一句）
            return false;   // 20261029 ZJH 没回到实时
        }
    }
    m_stepTimer.stop();     // 20261031 ZJH 停掉单帧超时轮询
    // 20260907 ZJH 空串 = 调用方明确知道没有格需要解冻（网格还没选过任何一格）。非空一律解冻，不再判
    // "是不是换了工位"——回实时就意味着这一格不该再冻着，见 onStationSelected 里那段 F3 的推导
    if (!strStationToUnfreeze.isEmpty()) m_pGrid->setFrozen(strStationToUnfreeze, false);
    m_stepGate.setMode(StepGate::Mode::Live);   // 20260907 ZJH 闸回到全放行，否则下一条记录仍被 admit() 拦下，右栏再也不动
    // 20260907 ZJH 两个快捷键在实时态必须 disable：QShortcut 一旦建立就在 WindowShortcut 上下文里抢下按键，
    // 即使槽里判模式后什么都不做，右方向键也已经传不到左栏列表/检查项表里做行内导航了（见头文件成员注释）
    m_pScNextFrameN->setEnabled(false);
    m_pScNextFrameRight->setEnabled(false);         // 20261031 ZJH 右方向键快捷键同样关掉
    m_pTopBar->setViewMode(StepGate::Mode::Live);   // 20260914 ZJH 轮换按钮的字掰回「实时」；本方法只摆外观、不发信号
    m_pTopBar->setNextFrameEnabled(false);      // 20260907 ZJH 终审 F4：「下一帧」按钮一起收起来——实时态下它无事可做，留着就是一个按下去没反应的按钮
    return true;   // 20261029 ZJH 审核 S8：回到了实时
}

// 20261031 ZJH 用缓存里这个工位最近一条重画格子、检查项表、节点圆点、判定块与底栏，没有缓存返回假
bool RunWindow::replayStationFromCache(const QString& strStation) {
    // 20260907 ZJH T5 终审 D4：从 onStationSelected 原来的"缓存命中"分支原样抽出来，改为多处共用；四步顺序
    // 不变：图像 → 检查项表 → 节点回填 → 判定块 + 底栏。20260907 ZJH U1-c Task 3：调用方从两处（切工位/解冻）
    // 扩到三处（切工位 / applyViewMode 回实时 / onStepTimeout 单帧超时回退）。
    // 20260904 ZJH Ruling 12（onStationSelected 调用场景下的顺序依据，原样保留）：切工位时上面已经先用
    // setNodeNames 播种过一次全灰的完整节点链——播种给出完整链条，这里的 setNodes 回填给出已知状态，两次
    // 调用缺一不可，顺序也有意义（必须先播种铺满整条链，再回填，回填只会覆盖 pDisplay->nodes 里真的报过的
    // 那些节点）。另外两条调用路径（回实时、单帧超时回退）没有前置的播种步骤——RailBar 的工位/节点圆点从不受
    // 单帧模式影响（onFlushed 里 StepGate 那道闸插在 RailBar 更新之后才做，见该函数实现），这里的 setNodes
    // 只是把已经是最新值的东西再镜像一遍，幂等、无害
    const auto it = m_mapLatest.constFind(strStation);
    // 20260907 ZJH 终审 F2：没有缓存时返回假而不是单纯 return——onStepTimeout 要靠这个返回值区分"回退到了
    // 最近一帧"与"根本没有帧可回退"，两种情况该给操作员看的是两句不同的话（见该函数）。切工位与回实时那
    // 两处调用方忽略返回值，它们各自另有分支处理缓存未命中
    if (it == m_mapLatest.constEnd()) return false;
    // 20260907 ZJH U1-c Task 3：原 m_pView->showRecord() 换成喂这个工位那一格，且**穿透冻结**
    // （bThroughFreeze=true）。三条调用路径都要求它真的画上去：切工位（新工位那格一般本就没冻，穿透无副作用）、
    // 退出单帧（applyViewMode 已经先解冻，同样无副作用）、单帧超时回退（格子此刻确实冻着，不穿透就什么
    // 都不会发生，用户会以为"下一帧"这个按钮坏了）。顺带把格子的迷你判定块与件号一起摊到同一条记录上——
    // 它们与格里那张图必须同源，这正是 feedTile 把三件绑在一起的原因
    feedTile(strStation, it.value(), true);
    // 20261031 ZJH 检查项表换成缓存那条的内容
    m_pChecks->setContent(it->pDisplay ? it->pDisplay->items : QVector<abi::CheckItem>(),
                          nodeErrorsOf(it->pDisplay.get()));
    // 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：onFlushed 写缓存前已经过了 nodesKnown 这道闸，
    // 这里按道理应该总是 true。仍然原样再核一次——闸摆在"用缓存的这一刻"而不是只信任"写缓存那一刻检查过"，
    // 往后 m_mapLatest 的写入路径若有变化（或者被别的方法摆了一条进去），这里依旧兜得住，不依赖调用方记得
    // 同步维护这条不变量
    if (it->pDisplay && nodesKnown(strStation, it->pDisplay.get())) {
        m_pRail->setNodes(strStation, it->pDisplay->nodes);                   // 20261031 ZJH 节点圆点回填已知状态
    }
    const quint64 nPartNo = it->pFrame ? it->pFrame->nPartNo : it->nPartNo;   // 20261021 ZJH HC13-P3：同上
    // 20260907 ZJH T5 终审 m3（D10）：判定块耗时同 onFlushed，改用端到端时延 nLatencyUs
    m_pVerdict->setVerdict(it->bHasFrame ? (it->bOk ? VerdictBlock::Verdict::Ok : VerdictBlock::Verdict::Ng)
                                          : VerdictBlock::Verdict::Ng,
                            nPartNo, it->nLatencyUs);
    const StationCounters c = m_mapCounter.value(strStation);  // 20261031 ZJH 这个工位的累计计数
    m_pFooter->setCounters(nPartNo, c.nPass, c.nNotOk, it->nTotalUs, c.nDropped);  // 20261031 ZJH 底栏摆缓存那一条的件号与节拍
    return true;   // 20260907 ZJH 终审 F2：四处显示确实都摊开了，调用方可以据此说"显示最近一帧"
}

// 20261031 ZJH 左栏选中了某个节点：格子图元、检查项表、参数页签都按这个节点过滤
void RunWindow::onNodeSelected(const QString& strStation, const QString& strNode) {
    // 20260904 ZJH RailBar::nodeSelected：用户点了节点行；也可能在合并更新时因为原选中节点这一轮缺席而被
    // RailBar 自己清空选中态时触发，此时 strNode 是空串（RailBar.cpp 的防御性核对分支）。PropertyPanel::showNode
    // 对空节点名会正确显示"未选中节点"占位而不崩（同旧版属性抽屉的既有行为）。
    // 20260907 ZJH U1-a Task 4：不再像旧版那样强制 show()/raise() 把参数面板拉到最前——参数页签现在是
    // QTabWidget 的一个固定页，不会"弹出来"；是否切去看它由操作员自己点页签决定，这里只负责把内容准备好
    // 20260907 ZJH U1-c Task 3：原 m_pView->setNodeFilter()——节点过滤只对这个节点所属工位那一格有意义
    setTileNodeFilter(strStation, strNode);
    m_pChecks->setNodeFilter(strNode);  // 20261031 ZJH 检查项表只列这个节点的项
    m_pProps->showNode(strStation, strNode);  // 20261031 ZJH 参数页签显示这个节点
    // 20260909 ZJH U1-d Task 6：有选中节点才谈得上「模板设置」。strNode 为空的那一路（RailBar 在合并更新时
    // 发现原选中节点这一轮缺席，自己清了选中）同样要走到这里把按钮禁掉，否则按钮会亮着指向一个已经不存在的节点
    m_pTopBar->setNodeSetupEnabled(!strNode.isEmpty());
}

// 20261031 ZJH 顶栏启停按钮被点：按产线此刻的状态选启动、停止或复位，交给产线运行时异步执行
void RunWindow::onToggleRun() {
    // 20260904 ZJH 缺陷 2：「启动/停止」按钮点击。没给运行时时 TopBar 的启停按钮本该是隐藏的，走到这里只可能是编程错误；直接返回
    if (!m_pLine) return;
    // 20260904 ZJH 按「按下这一刻的真实运行态」决定做哪件事：现问而不是看按钮上写着什么字——按钮字样只是上一次刷新的结果
    // 20261015 ZJH Q13a-T3：命令交给产线运行时——在跑 → 停止（优雅：等在跑的装配动作做完，界面不卡）；否则 → 启动。
    // 受 PLC 控制没接管、忙、出错 / 停机这些情况由运行时拒并说原因（审计也由它记，这里不再记「工位启停」）
    // 20261015 ZJH Q13a-T5：按显示同一份规则选命令（在跑 → 停止；就绪 → 启动；出错 / 停机 / 未装配 → 复位），按钮上写的就是它
    LineViewInput in;
    in.eState = m_pLine->state();            // 20261031 ZJH 现问产线运行时此刻的状态
    const vision::LineCommand eCmd = lineViewOf(in).eButtonCmd;  // 20261031 ZJH 与按钮文字同一份规则选命令
    // 20261102 ZJH P4-6（用户 11-01 现场走查第 7 条「没训练也能开线」：轮廓匹配没训练就启动，一开就连续 NG 加报警）：
    // 界面点「启动」时方案里有没训练的模板类工具，先问一句（缺省取消）；PLC / 远程的启动不经这里，照常开、开线时记 WARN（onLineRunningChanged）
    if (eCmd == vision::LineCommand::StartContinuous) {   // 20261102 ZJH 这一下是启动
        // 20261112 ZJH P1c S1：多模板里启用着却没有参考图的份，产线装参数时整个节点失败、线开不起来——先拦住，没有「仍然启动」；点名哪个工位 / 节点 / 模板
        const QStringList lstBroken = enabledUntrainedTemplates(m_solution, m_registry);
        if (!lstBroken.isEmpty()) {   // 20261112 ZJH 有：弹拦截框，不发命令
            showEnabledUntrainedBlock(lstBroken, false);
            m_pFooter->showHint(tr("没有启动：先训练或取消启用这些模板（%1）").arg(lstBroken.join(tr("、"))), 8000);   // 20261112 ZJH 底栏再说一遍
            return;   // 20261112 ZJH 不发命令
        }
        const QStringList lstUntrained = untrainedTemplateNodes(m_solution, m_registry, m_strRecipeDir);   // 20261102 ZJH 没训练的「工位/节点」
        if (!lstUntrained.isEmpty() && !confirmStartUntrained(lstUntrained)) {   // 20261102 ZJH 有、且人点了取消（或 Esc / ×）
            m_pFooter->showHint(tr("没有启动：先在工作台上选中这些工具、在图上训练（%1）").arg(lstUntrained.join(tr("、"))), 8000);   // 20261102 ZJH 底栏说去哪儿训练（20261103 ZJH U4：模板就地做）
            return;   // 20261102 ZJH 不发命令
        }
    }
    const QPointer<RunWindow> pSelf(this);   // 20261015 ZJH 优雅停止的回调晚到：窗口可能已经关了
    // 20261031 ZJH 以界面身份提交命令，做完回调回到本窗口
    m_pLine->submit(eCmd, vision::LineCaller{vision::LineSource::Ui, QString()}, vision::LineArgs{},
                    [pSelf, eCmd](const vision::LineResult& res) {
                        if (pSelf) pSelf->onLineCommandDone(eCmd, res);  // 20261031 ZJH 窗口还在才处理结果
                    });
}

// 20261112 ZJH P1c S1：启用着却没训练的多模板份——拦截框（见头文件）。只有一颗按钮，缺省与 Esc / × 都是它（单按钮框没有「点 × 等于另一个选项」的逃逸键陷阱）
bool RunWindow::showEnabledUntrainedBlock(const QStringList& lstBroken, bool bSwitch) {
    constexpr int kShowMax = 6;   // 20261112 ZJH 框里最多点名几个（多了框被撑高）
    QString strList = QStringList(lstBroken.mid(0, kShowMax)).join(tr("、"));   // 20261112 ZJH 点名的几个
    if (lstBroken.size() > kShowMax) strList = tr("%1 等 %2 个").arg(strList).arg(lstBroken.size());   // 20261112 ZJH 多了说一共几个
    // 20261112 ZJH 启动前：这份模板启用着没训练，启动会失败；换型前：目标配方里有，换过去装不起来
    const QString strText = bSwitch ? tr("目标配方里有模板启用着但没训练，换过去会装不起来：先训练或取消启用。\n%1\n\n也可以先把这几份停用再换过去，训练好之后再启用。").arg(strList)
                                    : tr("这份模板启用着但没训练，启动会失败：先训练或取消启用。\n%1").arg(strList);
    QMessageBox box(QMessageBox::Warning, bSwitch ? tr("切换配方") : tr("启动"), strText, bSwitch ? QMessageBox::NoButton : QMessageBox::Ok, this);   // 20261112 ZJH 启动前只有一颗「确定」
    QPushButton* pDisableGo = nullptr;   // 20261112 ZJH 遗留修 2：换型前的「停用这几份后切换」
    if (bSwitch) {
        pDisableGo = box.addButton(tr("停用这几份后切换"), QMessageBox::AcceptRole);   // 20261112 ZJH 出路
        QPushButton* pNo = box.addButton(tr("取消"), QMessageBox::RejectRole);         // 20261112 ZJH 取消
        box.setDefaultButton(pNo);   // 20261112 ZJH 回车 = 取消
        box.setEscapeButton(pNo);    // 20261112 ZJH Esc / × = 取消（显式设：见记忆「QMessageBox 逃逸键陷阱」）
    }
    if (m_fnStartConfirmHook) m_fnStartConfirmHook(box);   // 20261112 ZJH 用例口子：拿到这只框看文字与按钮（没有「仍然…」可点）
    else box.exec();                                       // 20261112 ZJH 真弹
    return pDisableGo && box.clickedButton() == pDisableGo;   // 20261112 ZJH 只有点了「停用这几份后切换」才交回真
}

// 20261102 ZJH P4-6：开线前确认框——点名没训练的工具（多了写前 6 个加「等 N 个」）、说会一直判 NG；「仍然启动 / 取消」，
// 缺省与 Esc / 标题栏 × 都是取消（显式 setEscapeButton：记忆「QMessageBox 逃逸键陷阱」）。用例给了口子就不 exec、交给口子点
bool RunWindow::confirmStartUntrained(const QStringList& lstUntrained) {
    constexpr int kShowMax = 6;   // 20261102 ZJH 框里最多点名几个（多了框被撑高）
    QString strList = QStringList(lstUntrained.mid(0, kShowMax)).join(tr("、"));   // 20261102 ZJH 点名的几个
    if (lstUntrained.size() > kShowMax) strList = tr("%1 等 %2 个").arg(strList).arg(lstUntrained.size());   // 20261102 ZJH 多了说一共几个
    QMessageBox box(QMessageBox::Warning, tr("启动"), tr("这些工具还没训练：%1。\n现在启动会一直判 NG。仍然启动？").arg(strList), QMessageBox::NoButton, this);   // 20261102 ZJH 点名、说后果
    QPushButton* pGo = box.addButton(tr("仍然启动"), QMessageBox::AcceptRole);   // 20261102 ZJH 「仍然启动」
    QPushButton* pNo = box.addButton(tr("取消"), QMessageBox::RejectRole);       // 20261102 ZJH 「取消」
    box.setDefaultButton(pNo);   // 20261102 ZJH 回车 = 取消（误按的代价是空跑一串 NG）
    box.setEscapeButton(pNo);    // 20261102 ZJH Esc / × = 取消
    if (m_fnStartConfirmHook) m_fnStartConfirmHook(box);   // 20261102 ZJH 用例口子：它点哪颗算哪颗
    else box.exec();                                       // 20261102 ZJH 真弹
    return box.clickedButton() == pGo;   // 20261102 ZJH 只有点了「仍然启动」才开
}

// 20261031 ZJH 产线命令做完：失败弹框说明原因，成功带警告时底栏说一句，最后刷新运行态显示
void RunWindow::onLineCommandDone(vision::LineCommand eCmd, const vision::LineResult& res) {
    // 20261015 ZJH Q13a 评审 B-M6 / A-M9：按发出去的那条命令说（出错 / 停机 / 未装配时按钮发的是复位，原来照样说「工位启动失败」）
    const bool bStop = eCmd == vision::LineCommand::Stop || eCmd == vision::LineCommand::Abort;   // 20261015 ZJH 停止 / 中止
    const bool bReset = eCmd == vision::LineCommand::Reset;                                         // 20261015 ZJH 复位
    if (!res.bOk) {  // 20261031 ZJH 命令失败
        // 20260904 ZJH 失败必须弹框（同装配失败的既有处理）：产线软件里「按了没反应」是最坏的反馈，
        // 操作员会反复按。原因是运行时给的那一句；万一没写原因，兜一句通用文案
        const QString strWhy = res.strWhy.isEmpty() ? tr("未知原因") : res.strWhy;
        if (bStop) QMessageBox::warning(this, QStringLiteral("Quartz"), tr("产线停止失败：%1").arg(strWhy));  // 20261031 ZJH 停止失败
        else if (bReset) QMessageBox::warning(this, QStringLiteral("Quartz"), tr("产线复位失败：%1").arg(strWhy));  // 20261031 ZJH 复位失败
        else QMessageBox::warning(this, QStringLiteral("Quartz"), tr("产线启动失败：%1").arg(strWhy));              // 20261031 ZJH 其余按启动失败说
        // 20260930 ZJH P6b：日志不随界面语言变（裁定 P6-g）——命令名用中文原词
        QZ_LOGW("RunWindow", QStringLiteral("用户发「%1」失败：%2").arg(vision::lineCommandName(eCmd), res.strWhy));
        refreshLineState();  // 20261031 ZJH 运行态显示按真实状态刷
        return;              // 20261031 ZJH 失败处理完
    }
    QZ_LOGI("RunWindow", QStringLiteral("用户发「%1」：完成").arg(vision::lineCommandName(eCmd)));  // 20261031 ZJH 日志记下命令完成
    // 20261015 ZJH 成功但带警告（优雅停止等动作超时、已中止）：底栏说一句
    if (!res.strWhy.isEmpty()) m_pFooter->showHint(res.strWhy, 8000);
    // 20261015 ZJH 收拾面板（清告警与判定块 / 标离线相机）挪到 onLineRunningChanged：不论谁停的线都要做（Q13a 评审 B-I2）
    refreshLineState();
}

// 20261015 ZJH 运行态转变时收拾面板；Q13d-T7：bKeepVerdict 为真时（单次运行自己做完）判定块不清
void RunWindow::onLineRunningChanged(bool bRunning, bool bKeepVerdict) {
    const bool bWasRunning = !bRunning;   // 20261015 ZJH 下面沿用原来的分支写法：由跑转停 = 原来在跑
    // 20260905 ZJH S2-b 终审修复波（I2）：停止成功时清全部工位告警——CameraSupervisor 随 SolutionAssembler::
    // stopAll() 一起销毁（见该函数实现），停止之后不会再有任何一次 onCameraLinkChanged("已恢复") 回调，
    // RailBar 红底「!」和 tooltip 只能在这里主动撤，不然会在方案已经停止、相机根本没在跑的情况下永久残留，
    // 误导操作员以为还有工位在告警
    // 20261102 ZJH P4-6：开线了（不论谁开的：界面点过「仍然启动」、PLC / 远程 / 开机自动）还有没训练的模板工具——记一条 WARN 点名
    //（PLC 那一路没有人可问，照常开；日志留底，事后查「为什么一直 NG」看得到）
    if (bRunning) {   // 20261102 ZJH 刚开线
        const QStringList lstUntrained = untrainedTemplateNodes(m_solution, m_registry, m_strRecipeDir);   // 20261102 ZJH 没训练的「工位/节点」
        if (!lstUntrained.isEmpty()) QZ_LOGW("RunWindow", QStringLiteral("开线时这些模板工具还没训练（会一直判 NG）：%1").arg(lstUntrained.join(QStringLiteral("、"))));   // 20261102 ZJH 日志照旧中文（裁定 P6-g）
    }
    if (bWasRunning) {
        if (m_fnStats) {  // 20261031 ZJH 停止后的相机与工位对照表要现取
            const vision::RuntimeStats stats = m_fnStats();  // 20261031 ZJH 取运行统计
            m_mapCameraStations = stats.cameraStations;      // 20261031 ZJH 记下每台相机供哪些工位
        }
        for (auto it = m_mapCameraStations.constBegin(); it != m_mapCameraStations.constEnd(); ++it) {  // 20261031 ZJH 逐台相机
            for (const QString& strStation : it.value()) m_pRail->setStationAlarm(strStation, QString());  // 20261031 ZJH 撤掉它所供工位的告警
        }
        // 20261028 ZJH P3-z 订正：待机现在画「待机」+「启动后显示本件判定」；setIdle 的调用也不止这一处，见 onStationSelected 与拓扑更新
        // 20260907 ZJH 停止成功：判定块回到灰底「--」+ 小字「已停止」——这是本类唯一会调用 VerdictBlock::setIdle()
        // 的地方，其余场景（切工位没缓存、超时记录）用的都是 setVerdict(None/Ng, ...)，语义不同不能混用
        // （VerdictBlock.h 类头注释：None 是"跑着但答不出合格与否"，Idle 是"根本没在跑"）
        if (!bKeepVerdict) m_pVerdict->setIdle();   // 20261015 ZJH Q13d-T7：单次运行做完的不清（留着这一单的结果）
    } else if (m_fnStats) {  // 20261031 ZJH 刚启动且能取运行统计
        // 20260906 ZJH 修复轮 2（M6）：刚成功启动时，若某台相机的监视器线程没能起来（attachSupervisor()
        // 的 start() 失败分支，见 SolutionAssembler.cpp），rt.strState 会被直接置 "Offline"——但这条路径
        // 不经过 CameraSupervisor 的状态回调（CameraLink 枚举只有 Connected/Reconnecting 两个值，
        // "Offline" 根本不在它的类型系统里，onCameraLinkChanged() 永远收不到这个通知），RailBar 对此
        // 毫无所知，会一直显示正常，操作员完全看不出监视器没在跑。现问一次 provider，把 strState==
        // "Offline" 的相机对应的每个工位显式挂上告警——这是 RailBar 唯一能得知"监视器没跑"这件事的入口
        const vision::RuntimeStats stats = m_fnStats();
        for (const vision::CameraStats& cam : stats.cameras) {  // 20261031 ZJH 逐台相机看状态
            if (cam.strState != QStringLiteral("Offline")) continue;  // 20261031 ZJH 只处理离线的
            const QString strAlarm = tr("相机 %1 离线（监视器未运行）").arg(cam.strName);  // 20261031 ZJH 告警文字
            // 20261031 ZJH 给这台相机供的每个工位挂上告警
            for (const QString& strStation : stats.cameraStations.value(cam.strName))
                m_pRail->setStationAlarm(strStation, strAlarm);
        }
    }
    // 20260904 ZJH 停止之后记录不再到达，各格的 HalconView 会一直显示各自最后一帧——这是有意的（设计上「停了
    // 还能回看最后一张」比涂黑有用得多），所以这里**不**调 m_pGrid->clearStation()。TopBar 的运行态 chip 负责
    // 说清画面为什么不动了
}

// 20261031 ZJH 顶栏视图模式按钮被点：按实时、单帧、预览轮换到下一态，切不成就掰回原态
void RunWindow::onViewModeCycle() {
    // 20260914 ZJH 用户 09-14 反馈重做：顶栏由「实时/单帧」两段改成**一个按钮轮换三态**。顶栏只喊一声
    // "用户要下一态了"，切成哪一态、能不能切由这里裁决——预览要把相机从检测链上抢走，那是**会失败**的
    // （相机不支持关触发、或者此刻根本没在跑），失败时按钮必须留在原来那一态，不能显示一个没发生的事
    const StepGate::Mode target = StepGate::nextMode(m_stepGate.mode());
    QString strErr;  // 20261031 ZJH 切换失败的原因
    if (!applyViewMode(target, &strErr)) {           // 20261031 ZJH 切不成：说明原因并让按钮回到真实那一态
        m_pFooter->showHint(strErr, 6000);           // 20261031 ZJH 底栏把失败原因摆 6 秒
        m_pTopBar->setViewMode(m_stepGate.mode());   // 掰回真实的那一态
        return;  // 20261031 ZJH 模式不变
    }
    m_pTopBar->setViewMode(m_stepGate.mode());       // 20261031 ZJH 切成了：按钮显示新的那一态
}

// 20261031 ZJH 把视图模式从当前态切到目标态：先退旧态再进新态，失败时原因写进 pErr
bool RunWindow::applyViewMode(StepGate::Mode target, QString* pErr) {
    const StepGate::Mode from = m_stepGate.mode();  // 20261031 ZJH 切换前的模式
    if (from == target) return true;                // 20261031 ZJH 已经是目标态：什么都不做，算成功
    const QString strCur = m_pRail->currentStation();  // 20261031 ZJH 当前选中的工位（冻结、预览都针对它）

    // 20260914 ZJH 先退出旧态，再进新态。两件事分开写而不是揉成一个 switch：退出预览要把相机还回去、
    // 把产线拉起来，这一步无论下一态是什么都得做，揉在一起会漏掉某条组合（三态两两之间有六条路）
    if (from == StepGate::Mode::Preview) {
        QString strLeave;  // 20261031 ZJH 退出预览失败的原因
        if (!leavePreview(&strLeave)) {  // 20261031 ZJH 还相机、拉产线失败
            // 20260914 ZJH 退不出预览（相机还不回去 / 产线拉不起来）：**留在预览态**并如实说。
            // 这时候机器是"相机在自由跑、检测是停的"，绝不能让按钮显示成「实时」——那会让操作员
            // 以为产线已经恢复，而实际上一个件都没在检
            if (pErr) *pErr = tr("退出预览失败：%1").arg(strLeave);
            return false;  // 20261031 ZJH 留在预览态
        }
    }

    if (target == StepGate::Mode::Preview) {  // 20261031 ZJH 目标是预览：把选中工位的相机抢过来自由出图
        QString strEnter;                     // 20261031 ZJH 进预览失败的原因
        if (!enterPreview(strCur, &strEnter)) {  // 20261031 ZJH 进不去预览
            if (pErr) *pErr = tr("进不了预览：%1").arg(strEnter);  // 20261031 ZJH 把原因带回调用方
            return false;   // 20260914 ZJH 没进成：模式一个字都不改，留在原来那一态
        }
        m_stepGate.setMode(StepGate::Mode::Preview);         // 20261031 ZJH 进成了才改模式
        // 20260914 ZJH 预览期间格子**不冻**：它要连续显示相机来的新帧。真正挡住检测记录的是
        // StepGate::admit 在 Preview 下恒假（切进来那一刻管道里还压着的旧记录会被它拦掉）
        m_pGrid->setFrozen(strCur, false);
        m_pTopBar->setNextFrameEnabled(false);  // 20261031 ZJH 预览下没有「下一帧」
        m_pScNextFrameN->setEnabled(false);     // 20261031 ZJH N 键快捷键关掉
        m_pScNextFrameRight->setEnabled(false);  // 20261031 ZJH 右方向键快捷键关掉
        m_stepTimer.stop();                      // 20261031 ZJH 不再等单帧超时
        return true;  // 20261031 ZJH 已进预览
    }

    if (target == StepGate::Mode::Step) {  // 20261031 ZJH 目标是单帧：停在按下那一刻的画面
        m_stepGate.setMode(StepGate::Mode::Step);  // 20261031 ZJH 闸门改为单帧放行
        // 20260907 ZJH 进单帧：先把选中格冻住——StepGate 只管右栏放不放行，格子那一半得靠视图自己的
        // 冻结标志位挡住 onFlushed 第 ② 步喂进来的新帧，两处一起才是完整的"停在这一帧"。此刻**不**回放
        // 缓存：单帧的语义是"停在你按下按钮时看到的那一帧"，重放一次最近缓存反而会在按下的瞬间把画面
        // 换成更新的一条
        m_pGrid->setFrozen(strCur, true);
        m_pTopBar->setNextFrameEnabled(true);  // 20261031 ZJH 露出「下一帧」按钮
        syncPageShortcuts();   // 20261028 ZJH P2-h6 评审 5：N / → 按此刻的态开（系统设置页、视图层开着时不开）
        return true;           // 20261031 ZJH 已进单帧
    }

    // ---- target == Live ----
    // 20260907 ZJH 回实时：解冻之后必须立刻用缓存把画面与右栏一起追上。m_mapLatest 全程不受单帧影响
    // （onFlushed 顶部无条件更新，早于 StepGate 那道闸），用户盯着单帧画面研究的这段时间里工位可能已经
    // 又跑了好几条——只翻标志位不追赶的话，画面要等下一条 onFlushed 到达（最长一个节流周期）才换，
    // 工位若已经停了则永远不换。
    // 20260907 ZJH 终审 I-4：停表 / 关两个快捷键 / 解冻当前格 / setMode(Live) 整体收进 returnToLive()。
    // 回放留在这里而不是并进去：另外两处调用方（切工位、流程替换）对"回实时之后要不要回放"各有各的判断
    returnToLive(strCur);
    replayStationFromCache(strCur);   // 忽略返回值：没有缓存就什么都不做，格子已解冻，等下一条 onFlushed 自然补上
    return true;                      // 20261031 ZJH 已回实时
}

// 20261031 ZJH 让组合根把该工位的相机切成预览自由出图，记下是哪一台以便退出时还回去
bool RunWindow::enterPreview(const QString& strStation, QString* pErr) {
    if (!m_fnPreview) {  // 20261031 ZJH 组合根没注入预览能力
        // 20260914 ZJH 组合根没注入预览能力（headless / 测试 / 将来某个不带相机的宿主）：如实说，不假装。
        // 这条不该在正常的桌面程序里出现——main.cpp 是注入了的
        if (pErr) *pErr = tr("本程序未接入相机预览能力");
        return false;  // 20261031 ZJH 进不了
    }
    if (strStation.isEmpty()) {  // 20261031 ZJH 没选工位
        if (pErr) *pErr = tr("先选一个工位");  // 20261031 ZJH 提示先选工位
        return false;                    // 20261031 ZJH 进不了
    }
    if (!m_fnPreview(strStation, true, pErr)) return false;  // 20261031 ZJH 组合根切相机失败：原因已写进 pErr
    // 20260914 ZJH 记下**进预览时**这个工位：退出时要还的是它的相机。用户在预览期间完全可能点了别的工位
    // （左栏没被禁），退出时拿 currentStation() 去还就会还错一台——被还的那台没在预览，而真在预览的那台
    // 永远留在自由出图状态，等于那个工位从此不检测了
    m_strPreviewStation = strStation;
    return true;  // 20261031 ZJH 进成了
}

// 20261031 ZJH 退出预览：清掉桥里压着的帧，把进预览时那台相机还给检测链
bool RunWindow::leavePreview(QString* pErr) {
    if (!m_fnPreview) return true;   // 20260914 ZJH 没注入过就不可能进得去，退出自然是成功的
    // 20260914 ZJH 先把桥里压着的那一帧丢掉再还相机：不清的话它会一直钉着一块帧池块，
    // 而那块正是产线重新启动时要用的
    if (m_pPreviewBridge) m_pPreviewBridge->clear();
    if (m_strPreviewStation.isEmpty()) return true;   // 没进过预览
    const QString strStation = m_strPreviewStation;   // 20261031 ZJH 拷下要还的工位名
    // 20260914 ZJH 先清记号再调：调用失败时也不留着它——留着的话下一次退出会再还一遍同一台相机，
    // 而那时它可能已经被产线正常启动了，再"还"一次反而把正在跑的相机停掉
    m_strPreviewStation.clear();
    return m_fnPreview(strStation, false, pErr);  // 20261031 ZJH 让组合根还相机，成败原样返回
}

// 20261031 ZJH 预览帧到达：从桥取走最新一帧，拼成只有图的记录画到那一格
void RunWindow::onPreviewFrame() {
    // 20260914 ZJH 预览帧到达（队列连接，已在界面线程）。桥只留最新一帧，这里取走就画。
    // 取到空指针是正常的——信号可能比取走的动作多发几次（见 PreviewBridge::postFrame 的注释）
    if (!m_pPreviewBridge) return;
    // 20261029 ZJH 审核 S8：**先取走再判态**。原来非预览态在取走之前就 return：退出预览时桥只 clear 过一次，
    // 相机线程在那之后（还相机之前）投进来的一帧就一直压在桥里、钉着一块帧池块。取走后出作用域即还块
    const abi::FramePtr pFrame = m_pPreviewBridge->takeLatest();
    if (m_stepGate.mode() != StepGate::Mode::Preview) return;   // 已经退出预览了，路上这一帧丢掉（20261029 ZJH 已取走，pFrame 析构即还块）
    if (!pFrame) return;  // 20261031 ZJH 桥里已被取空：信号多发几次是正常的
    // 20260914 ZJH 拼一条**只有图、没有显示包**的记录喂给格子：没有 pDisplay 就没有叠加图元，
    // 画出来是干干净净的相机原图——预览要看的正是"相机此刻看到什么"，把上一次检测的框画上去会误导人
    RecordView view;
    view.pFrame = pFrame;                        // 20261031 ZJH 只放原图帧
    view.bHasFrame = true;                       // 20261031 ZJH 标明这条有帧
    feedTile(m_strPreviewStation, view, true);   // 穿透冻结：预览期间格子本就不该被冻着
}

// 20261031 ZJH 「下一帧」按钮或 N、右方向键：单帧态下放行下一条记录并开始等超时
void RunWindow::onNextFrame() {
    if (m_bSettingsOpen) return;   // 20261027 ZJH P2-h2 评审 4：系统设置页盖着时不翻帧（快捷键已停，这里挡顶栏按钮）
    if (m_bStatsOpen) return;      // 20261109 ZJH CPK 统计 P3：统计页盖着同样不翻帧
    // 20260907 ZJH U1-c Task 3：顶栏「下一帧」按钮与 N / → 两个快捷键共用这一个入口。实时模式下直接返回——
    // 按钮此刻是隐藏的（TopBar::setViewMode）、快捷键此刻是 disable 的，正常操作路径走不到这里；但"信号连线
    // 还在、状态却已经变了"这类窄缝值得挡一道（同 StepGate::arm 内部对 Live 的忽略，两层各挡各的）
    if (m_stepGate.mode() != StepGate::Mode::Step) return;
    // 20260907 ZJH arm 记下此刻时间戳：下一条到达的记录会被 admit() 放行恰好一条；1 s 内没有任何记录到达
    // （工位停了、相机断了、软触发没人发）则由 m_stepTimer 判超时，回退显示最近一帧并说明原因——不让用户
    // 对着一个按下去毫无反应的按钮反复按
    m_stepGate.arm(QDateTime::currentMSecsSinceEpoch());
    // 20260907 ZJH 终审 M-6：轮询周期 250 → 100 ms。StepGate 的阈值是 1 s，但真正决定"用户等多久才看到提示"的
    // 是阈值 + 一个轮询周期（超时那一刻不一定正好撞上 tick）——250 ms 时实测约 1256 ms，操作员按下按钮到看见
    // 底栏说话之间那 1/4 秒的额外空白足以让人再按一次。改 100 ms 后上界收到 1.1 s。代价可以忽略：这个定时器
    // 只在 arm 之后跑、判出超时或帧到达就 stop（见 onStepTimeout / onFlushed），实时模式下全程不跑
    m_stepTimer.start(100);
}

// 20261031 ZJH 单帧等待的轮询：帧到了就停表，超过 1 秒没来就回退最近一帧并说明
void RunWindow::onStepTimeout() {
    // 20260907 ZJH U1-c Task 3：100 ms 轮询（终审 M-6，原 250 ms）。三种结局各走一条路——
    // ① armed 已经被 onFlushed 消费掉（帧来了）：收工停表。onFlushed 的放行分支自己也会 stop 一次，这里是
    //    第二道保险，覆盖"放行发生在别的代码路径上"（比如将来切模式时清 armed）这类情况，stop 幂等无副作用
    if (!m_stepGate.armed()) {
        m_stepTimer.stop();  // 20261031 ZJH 帧已到：停表
        return;              // 20261031 ZJH 收工
    }
    // ② 还没到 1 s：继续等，什么都不做（StepGate::timedOut 内部按 nNow-arm 判，阈值是它的缺省 1000 ms）
    if (!m_stepGate.timedOut(QDateTime::currentMSecsSinceEpoch())) return;
    // ③ 超时：timedOut 命中时已经把 armed 清掉（StepGate.h 注释：只返回一次真），停表并回退到最近一帧。
    // 回退走 replayStationFromCache——它内部的 feedTile 是穿透冻结的，格子此刻确实还冻着，不穿透就什么都
    // 不会发生。底栏说明原因：画面没换不是界面卡了，是这个工位真的没有下一帧
    m_stepTimer.stop();
    const QString strCur = m_pRail->currentStation();  // 20261031 ZJH 选中的工位
    // 20260907 ZJH 终审 F2：提示按**事实**二选一，不再无论如何都说"显示最近一帧"。这个工位从没发布过记录
    // （相机没起来、软触发还没来、bLoop=false 的回放还没开始）时 replayStationFromCache 一件事都没做、画面
    // 一动没动，此时说"显示最近一帧"是在向操作员陈述一件没发生的事，他会对着一片黑屏找那"最近一帧"在哪；
    // 说"工位无可显示的帧"才是实情，也顺带把"该去查相机/触发"这条线索给出来
    if (replayStationFromCache(strCur)) {
        m_pFooter->showHint(tr("工位无新帧，显示最近一帧"), 3000);  // 20261031 ZJH 有缓存：说明画面是最近一帧
    } else {  // 20261031 ZJH 一条缓存都没有
        m_pFooter->showHint(tr("工位无可显示的帧"), 3000);      // 20261031 ZJH 如实说没有可显示的帧
    }
}

// 20261031 ZJH 按格子规划建网格，并重算副格、合格格表与「此刻画的是谁」
void RunWindow::applyGridTiles(const QVector<GridTile>& vecTiles) {
    m_vecGridTiles = vecTiles;   // 20261026 ZJH 记下（refreshGridTiles 比对）
    m_mapExtraTiles.clear();     // 20261026 ZJH 副格重算
    m_mapMergedTiles.clear();    // 20261026 ZJH P2-e2b 合格格重算
    for (const GridTile& tile : vecTiles) {  // 20261031 ZJH 按格子类型分到副格表与合格格表
        if (!tile.strCamera.isEmpty()) m_mapExtraTiles[tile.strStation].push_back(tile);   // 20261026 ZJH 第二台起那几格
        if (!tile.mapFrameTitle.isEmpty()) m_mapMergedTiles.insert(tile.strKey, tile);       // 20261026 ZJH P2-e2b 合格格
    }
    // 20261026 ZJH P2-e2b 「此刻画的是谁」只留还对得上的（格子没了、那个位置工位不归这一格了的去掉）
    for (auto it = m_mapTileCurrent.begin(); it != m_mapTileCurrent.end();) {
        const auto itM = m_mapMergedTiles.constFind(it.key());  // 20261031 ZJH 找这一格在新的合格格表里
        if (itM == m_mapMergedTiles.constEnd() || !itM.value().mapFrameTitle.contains(it.value())) it = m_mapTileCurrent.erase(it);  // 20261031 ZJH 格子没了或那个位置工位不归它了：去掉
        else ++it;                 // 20261031 ZJH 还对得上：留下
    }
    m_pGrid->setTiles(vecTiles);   // 20261026 ZJH 建格子
}

// 20261031 ZJH 按此刻的方案算出网格的格子规划
QVector<GridTile> RunWindow::currentGridPlan() const {
    return planGridTiles(m_solution, [](const vision::StationDef& st) { return triggerModeText(st.trigger); });   // 20261026 ZJH 触发文字同格子标题
}

// 20261031 ZJH 合格格重置：忘掉此刻画的是谁、标题恢复原样
void RunWindow::resetMergedTile(const QString& strKey) {
    m_mapTileCurrent.remove(strKey);   // 20261026 ZJH 忘掉此刻是谁
    const auto it = m_mapMergedTiles.constFind(strKey);  // 20261031 ZJH 找这一格的规划
    if (it != m_mapMergedTiles.constEnd()) m_pGrid->setTileTitle(strKey, it.value().strTitle);   // 20261026 ZJH 标题回到列几个位置那句
}

// 20261031 ZJH 合格格上某位置工位那一帧该用的标题，不是合格格返回空串
QString RunWindow::mergedFrameTitle(const QString& strKey, const QString& strStation) const {
    const auto it = m_mapMergedTiles.constFind(strKey);   // 20261026 ZJH 是不是合格格
    if (it == m_mapMergedTiles.constEnd()) return QString();   // 20261026 ZJH 不是：没有
    return it.value().mapFrameTitle.value(strStation, it.value().strTitle);   // 20261026 ZJH 这个位置工位那一帧的标题（不认得就回到列几个位置那句）
}

// 20261031 ZJH 某一格此刻画的是哪个工位的画面
QString RunWindow::stationShownOn(const QString& strKey) const {
    return m_mapTileCurrent.value(strKey, m_pGrid->stationOfTile(strKey));   // 20261026 ZJH 合格格记过就是它；其余按格子归属
}

// 20261031 ZJH 方案改了工位或相机后按新规划重铺网格，没变就不动
void RunWindow::refreshGridTiles() {
    // 20261026 ZJH 评审 I1：换型进行中——此刻的缓存还是旧配方的（同名不同义的工位会拿旧记录去画），换完 recipeChanged → rebuildForNewSolution 整个重铺
    if (m_bRecipeSwitching) return;
    const QVector<GridTile> vecPlan = currentGridPlan();   // 20261026 ZJH 按此刻的方案
    if (vecPlan == m_vecGridTiles) return;   // 20261026 ZJH 没变：网格不动
    closeInPlaceTemplate();   // 20261026 ZJH 现场改模板盖在网格上：收起（同 rebuildForNewSolution）
    const QString strCur = m_pRail->currentStation();   // 20261026 ZJH 选中的工位
    // 20261026 ZJH 评审 I2：新格子没冻着——单帧态在这里退回实时（同切工位），不然格子活着、右栏还停在冻住那一件
    if (!strCur.isEmpty()) returnToLive(strCur);
    applyGridTiles(vecPlan);   // 20261026 ZJH 重建
    if (!strCur.isEmpty()) m_pGrid->setSelected(strCur);   // 20261026 ZJH 外框接回去（重建清了选中）
    // 20261026 ZJH 最近一条不用在这里重画：setTiles 摆完这一页发 pageChanged，onGridPageChanged 照缓存把这一页的格子画上（上面已退回实时、没有冻着的格）
}

// 20261031 ZJH 多相机工位取主格那一份记录，单相机工位原样返回
RecordView RunWindow::mainTileView(const QString& strStation, const RecordView& v) const {
    if (!m_mapExtraTiles.contains(strStation)) return v;   // 20261026 ZJH 单相机工位：原样
    const vision::StationDef* pDef = m_solution.station(strStation);   // 20261026 ZJH 工位
    if (!pDef) return v;   // 20261026 ZJH 方案里没了（防御）
    return recordViewForTile(v, GridTile{strStation, strStation, QString(), QString()}, tileRoutesOf(*pDef), overlayRouteOf(*pDef, m_registry));   // 20261026 ZJH 主格那一份；20261111 ZJH 相机 / 路（多图像源）两种分格共用
}

// 20261031 ZJH 把一条记录喂给独立弹窗：图、判定、件号
void RunWindow::feedPopOut(StationPopOut* pPop, const RecordView& v) {
    if (!v.pFrame && !v.pReduced) pPop->tile()->view()->clear();   // 20261026 ZJH 评审 m1：这一轮没有这台的图——清掉（不留上一轮的图配这一轮的图元）
    else pPop->tile()->view()->showRecord(v);                     // 20261026 ZJH 画
    pPop->tile()->setVerdict(tileVerdict(v));                      // 20261026 ZJH 判定
    pPop->tile()->setPartNo(v.pFrame ? v.pFrame->nPartNo : v.nPartNo);   // 20261021 ZJH HC13-P3：件号（无帧记录用记录上的）
}

// 20261102 ZJH 第 2 刀 P3：位置工位 → 基准，至多每 kRefMarksMs 按装配状态重取一次（每帧都来，不能每帧去取快照）
void RunWindow::refreshRefMarks() {
    constexpr qint64 kRefMarksMs = 500;   // 20261102 ZJH 评审：重取间隔（毫秒）——基准是调机时偶尔改的，半秒跟上够了
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261102 ZJH 此刻
    if (m_nRefMarksMs != 0 && nNowMs - m_nRefMarksMs < kRefMarksMs) return;   // 20261102 ZJH 刚取过
    m_nRefMarksMs = nNowMs;     // 20261102 ZJH 记下这次
    m_hashRefMarks.clear();     // 20261102 ZJH 重取
    if (!m_asmHooks.fnStatus) return;   // 20261102 ZJH 没接上装配：没有基准可画
    for (const vision::StationDef& st : m_solution.stations) {   // 20261102 ZJH 逐个工位
        if (!vision::isAssemblyStation(st)) continue;            // 20261102 ZJH 只看装配工位
        assembly::AssemblyDef def;                                // 20261102 ZJH 它的定义
        if (!assembly::assemblyDefOf(st, &def, nullptr)) continue;   // 20261102 ZJH 读不出：跳过
        bool bHasRef = false;   // 20261102 ZJH 有没有目标+对象位置（没有就不取状态）
        for (const assembly::AsmPosition& p : def.vecPositions) bHasRef = bHasRef || p.eRole == assembly::AsmRole::TargetRef;   // 20261102 ZJH 逐个看
        if (!bHasRef) continue;   // 20261102 ZJH 没有：跳过
        const AsmStatusView sv = m_asmHooks.fnStatus(st.strName);   // 20261102 ZJH 此刻的引擎变量
        if (!sv.bHasRuntime) continue;                               // 20261102 ZJH 没装配上：不画（不知道基准）
        for (const assembly::AsmPosition& p : def.vecPositions) {    // 20261102 ZJH 逐个目标+对象位置
            if (p.eRole != assembly::AsmRole::TargetRef) continue;   // 20261102 ZJH 只要目标+对象
            assembly::AsmRefPose ref;                                 // 20261102 ZJH 它的基准
            if (!assembly::asmRefOf(p, sv.vars, &ref)) continue;     // 20261102 ZJH 没设 / 相机换了：不画
            m_hashRefMarks.insert(assembly::positionStationOf(st.strName, p), RefMark{ref, p.strName});   // 20261102 ZJH 记下（键 = 位置工位名）
        }
    }
}

// 20261102 ZJH 第 2 刀 P3：这一条是目标+对象位置的位置工位、设了基准——拷一份显示包加上基准十字（原记录不动）
RecordView RunWindow::withRefOverlay(const RecordView& v) {
    if (!v.pDisplay) return v;   // 20261102 ZJH 没有显示包（超时、在途超限）：没处可叠
    refreshRefMarks();           // 20261102 ZJH 基准跟上（至多每 500 ms）
    const auto it = m_hashRefMarks.constFind(v.strStation);   // 20261102 ZJH 这一格有没有基准
    if (it == m_hashRefMarks.cend()) return v;                // 20261102 ZJH 没有：原样
    int nW = 0;   // 20261102 ZJH 原图宽（臂长按它）
    int nH = 0;   // 20261102 ZJH 原图高
    if (v.pReduced) {            // 20261102 ZJH 显示出口缩过：源图幅记在缩图上（pFrame 可能已清）
        nW = v.pReduced->nSrcWidth;    // 20261102 ZJH 源图宽
        nH = v.pReduced->nSrcHeight;   // 20261102 ZJH 源图高
    } else if (v.pFrame && v.pFrame->hoImage.IsInitialized()) {   // 20261102 ZJH 原帧在：直接量
        Hlong nFw = 0;   // 20261102 ZJH 宽
        Hlong nFh = 0;   // 20261102 ZJH 高
        v.pFrame->hoImage.GetImageSize(&nFw, &nFh);   // 20261102 ZJH 量原图幅
        nW = static_cast<int>(nFw);    // 20261102 ZJH 宽转 int
        nH = static_cast<int>(nFh);    // 20261102 ZJH 高转 int
    }
    auto pPack = std::make_shared<vision::DisplayPack>(*v.pDisplay);   // 20261102 ZJH 拷一份（原包是共享的、只读）
    pPack->overlays += asmRefOverlays(it.value().ref, it.value().strPosition, nW, nH);   // 20261102 ZJH 加上十字与字
    RecordView out = v;          // 20261102 ZJH 拷记录视图（帧照共享）
    out.pDisplay = pPack;        // 20261102 ZJH 换上加了十字的包
    return out;                  // 20261102 ZJH 交回
}

// 20261031 ZJH 把一条记录摊到这个工位的格子上：多相机拆给几格，冻结时按需穿透
void RunWindow::feedTile(const QString& strStation, const RecordView& vRaw, bool bThroughFreeze) {
    const RecordView vIn = withRefOverlay(vRaw);   // 20261102 ZJH 第 2 刀 P3：目标+对象位置的位置工位叠上基准十字（别的工位原样）
    // 20261026 ZJH P2-e2（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）：多相机检测工位一条记录拆给几格——
    // 第一格（键 = 工位名）画主帧 + 主格的图元，副格各画同组那台的帧 + 读那台的节点的图元（原来全叠在主帧上，第二台的图元错位）。
    // 节点 → 相机按此刻的方案算（与工具副标题同一个判法）。单相机工位原样
    const auto itExtra = m_mapExtraTiles.constFind(strStation);   // 20261026 ZJH 这个工位的副格
    const bool bMulti = itExtra != m_mapExtraTiles.constEnd() && !itExtra.value().isEmpty();   // 20261026 ZJH 多相机工位
    QStringList lstCams;                 // 20261026 ZJH 一次触发的相机表（第一台 = 主帧那台）
    QHash<QString, QString> mapNodeCam;  // 20261026 ZJH 节点 → 图元画在哪台
    RecordView vSplit;                   // 20261026 ZJH 多相机工位主格那一份（评审 m4：单相机工位不拷）
    QVector<RecordView> vecExtra;        // 20261026 ZJH 副格那几份（格子与弹窗共用，与 itExtra 同序）
    if (bMulti) {                        // 20261031 ZJH 多相机工位：按相机拆成主格与各副格几份
        if (const vision::StationDef* pDef = m_solution.station(strStation)) {   // 20261026 ZJH 按此刻的方案拆
            lstCams = tileRoutesOf(*pDef);                        // 20261026 ZJH 相机表；20261111 ZJH 多图像源工位是各路的帧标签
            mapNodeCam = overlayRouteOf(*pDef, m_registry);      // 20261026 ZJH 节点 → 相机；20261111 ZJH 多图像源工位是节点 → 路标签
        }
        vSplit = recordViewForTile(vIn, GridTile{strStation, strStation, QString(), QString()}, lstCams, mapNodeCam);   // 20261026 ZJH 主格
        for (const GridTile& tile : itExtra.value()) vecExtra << recordViewForTile(vIn, tile, lstCams, mapNodeCam);   // 20261026 ZJH 各副格
    }
    const RecordView& v = bMulti ? vSplit : vIn;   // 20261026 ZJH 第一格、主弹窗、绑定控件画的那一份
    feedBound(strStation, v);   // 20260915 ZJH M8-T3 第三刀：数值 / 指示灯 / 单工位画面控件（不看冻结，同弹窗）
    // 20260915 ZJH M8-T3 第二刀：独立弹窗先喂一份，且不看冻结——弹窗是给另一块屏盯实况用的，单帧态冻的是主画面那一格
    if (StationPopOut* pPop = m_mapPopOuts.value(m_pGrid->tileOfStation(strStation), nullptr)) {   // 20261026 ZJH P2-e2b：弹窗按格子键（合格格的弹窗收它几个位置工位的帧）
        feedPopOut(pPop, v);   // 20261026 ZJH 图、判定、件号
        const QString strPopTitle = mergedFrameTitle(m_pGrid->tileOfStation(strStation), strStation);   // 20261026 ZJH 评审 I3：合格格的弹窗标题也写这一帧是哪个位置
        if (!strPopTitle.isEmpty() && pPop->tile()->title() != strPopTitle) pPop->tile()->setTitle(strPopTitle);  // 20261031 ZJH 标题变了才写
    }
    // 20261026 ZJH P2-e2 评审 I3：副格弹出来的弹窗（按格子键开）喂那一格的那一份，同样不看冻结
    for (qsizetype i = 0; i < vecExtra.size(); ++i) {
        if (StationPopOut* pPop = m_mapPopOuts.value(itExtra.value().at(i).strKey, nullptr)) feedPopOut(pPop, vecExtra.at(i));  // 20261031 ZJH 副格开着弹窗就喂它那一份
    }
    // 20260907 ZJH U1-c Task 3：图像 + 迷你判定块 + 件号三件一起摊到这个工位那一格上。为什么绑在一起：
    // 格子顶部条的判定块与件号讲的就是"格里这张图判成什么、是第几件"，图冻住了它们还在跳，就是 HalconView
    // 终审 I3 与 onFlushed 的 D4 反复修过的同一类不同源缺陷，只是缩到一格之内。
    // 未知工位（不在网格里的、超过 9 个被截掉的那些）由 StationGrid 的三个 setter 各自静默忽略，这里不必先判
    const bool bFrozen = m_pGrid->frozen(strStation);
    // 20260907 ZJH 冻结且不许穿透（onFlushed 第 ② 步逐工位喂格）：整条跳过，三件一起停在冻结那一帧
    if (bFrozen && !bThroughFreeze) return;
    // 20261026 ZJH P2-e2b（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-6）：装配合格格——标题换成这一帧是哪个位置、看哪个 Mark，记下此刻画的是谁
    const QString strTileKey = m_pGrid->tileOfStation(strStation);   // 20261026 ZJH 这条记录落在哪一格
    if (m_mapMergedTiles.contains(strTileKey)) {   // 20261026 ZJH 合格格
        const QString strNewTitle = mergedFrameTitle(strTileKey, strStation);   // 20261026 ZJH 这一帧的标题
        if (m_pGrid->tileTitle(strTileKey) != strNewTitle) m_pGrid->setTileTitle(strTileKey, strNewTitle);   // 20261026 ZJH 评审 M5：没变不写（每帧都来）
        m_mapTileCurrent.insert(strTileKey, strStation);   // 20261026 ZJH 此刻画的是它
        // 20261026 ZJH 评审 I2：这一条没帧（超时、在途超限）——格子清掉（视图拿到空帧会留上一个位置的图，配这个位置的标题就是说谎）
        if (!v.pFrame && !v.pReduced) m_pGrid->clearStation(strTileKey);
    }
    // 20260907 ZJH 穿透：HalconView::setFrozen 只翻标志位、不重画（该函数注释原文），所以顺序必须是
    // 解冻 → showRecord（真正画）→ 再冻回去；少了首尾两句，showRecord 会被视图内部的 `if (m_bFrozen) return`
    // 直接吞掉，画面一动不动。冻结态在本函数前后不变（进来什么样出去还什么样），调用方不需要自己配平
    if (bFrozen) m_pGrid->setFrozen(strStation, false);
    // 20261111 ZJH 多图像源（文件 / 文件夹）工位：主帧被别的路顶替（第一路这一轮没图）时，主格这一份没有图、但整条记录本身带着像素——先清掉主格，
    // 不然视图拿到空帧会留着上一轮的图配这一轮的图元（同下面副格与合格格的处理）；记录本身没带像素（桥在途上限）时不清，格子照旧只更新判定
    if (bMulti && !v.pFrame && !v.pReduced && (vIn.pFrame || vIn.pReduced)) m_pGrid->clearStation(strStation);
    m_pGrid->showRecord(strStation, v);  // 20261031 ZJH 画图与图元
    if (bFrozen) m_pGrid->setFrozen(strStation, true);  // 20261031 ZJH 冻回去，前后冻结态不变
    m_pGrid->setVerdict(strStation, tileVerdict(v));    // 20261031 ZJH 格子顶部迷你判定块
    // 20260907 ZJH 件号：pFrame 为空（桥在途上限，或 bHasFrame=false 的超时记录）时按 Frame.h 既有约定
    // "nPartNo==0 表示未知"，StationTile::setPartNo 会渲染成「—」，同右栏大判定块那处的处理
    m_pGrid->setPartNo(strStation, v.pFrame ? v.pFrame->nPartNo : v.nPartNo);   // 20261021 ZJH HC13-P3：同上
    if (!bMulti) return;   // 20261026 ZJH 单相机工位到此为止
    // 20261026 ZJH P2-e2：副格（冻结跟第一格走：上面冻着且不穿透时已整条返回，副格也停在那一帧）
    const quint64 nPartNo = vIn.pFrame ? vIn.pFrame->nPartNo : vIn.nPartNo;   // 20261026 ZJH 件号（同一件）
    for (qsizetype i = 0; i < vecExtra.size(); ++i) {           // 20261031 ZJH 逐个副格喂它那台的一份
        const QString& strKey = itExtra.value().at(i).strKey;   // 20261026 ZJH 这一副格
        const RecordView& vt = vecExtra.at(i);                  // 20261026 ZJH 它那一份
        // 20261026 ZJH 评审 m1：这一轮没有这台的图（缺帧判 NG 那条、在途超限）——清掉再写判定（视图拿到空帧会留上一轮的图配这一轮的图元）
        if (!vt.pFrame && !vt.pReduced) m_pGrid->clearStation(strKey);
        else m_pGrid->showRecord(strKey, vt);                     // 20261026 ZJH 那台的帧与图元
        m_pGrid->setVerdict(strKey, tileVerdict(vIn));            // 20261026 ZJH 判定是工位的（同一轮）
        m_pGrid->setPartNo(strKey, nPartNo);                      // 20261026 ZJH 件号（同一件）
    }
}

// 20261031 ZJH 让这个工位的格子与弹窗只画选中节点的图元
void RunWindow::setTileNodeFilter(const QString& strStation, const QString& strNode) {
    // 20260907 ZJH U1-c Task 3：工位不在网格里（超过 9 个被截掉的那些）时 view() 返回 nullptr，静默跳过——
    // 这个工位仍然在左栏里、右栏照常能看它的检查项表与参数，只是没有格子可画，不该因此崩掉或报错
    // 20261026 ZJH P2-e2：多相机工位的几格一起滤（选中的节点画在哪台那格就只那格有图元）
    for (const QString& strKey : m_pGrid->tilesOfStation(strStation)) {
        if (ImageViewPort* pView = m_pGrid->view(strKey)) pView->setNodeFilter(strNode);  // 20261031 ZJH 格子在网格上才设
    }
    for (const QString& strKey : m_pGrid->tilesOfStation(strStation)) {   // 20261026 ZJH P2-e2：几格的弹窗一起
        if (StationPopOut* pPop = m_mapPopOuts.value(strKey, nullptr)) pPop->tile()->view()->setNodeFilter(strNode);   // 20260915 ZJH 弹窗同步
    }
}

// 20261031 ZJH 网格翻页后：下一拍把这一页的格子按缓存重画，并在底栏报页码
void RunWindow::onGridPageChanged(int nPage, int nPageCount) {
    // 20260915 ZJH 翻到这一页的格子是常驻的（不销毁，见 StationGrid.h），隐藏期间收到的帧只存不画——把缓存里最近一条
    // 再喂一遍让它立刻画出来。**不穿透冻结**：单帧态冻住的那一格翻回来时必须还停在冻住的那一帧。
    // 不在这里重设选中——用户按「下一页」时选中的工位可能留在上一页，硬把它拉回来会让翻页按钮失效
    // 20260915 ZJH 真机第二轮：翻页那一刻同步回放会把主线程卡死——格子刚 show、布局还没排、HALCON 窗口还是旧尺寸，
    // 这时往里画会吊住。排到事件循环下一轮（布局与 resizeEvent 都跑完）再画，与 StationGrid::applyZoomVisibility 末尾
    // 那个 singleShot(0) 是同一条理由
    QTimer::singleShot(0, this, [this] {
        QSet<QString> setFed;   // 20261026 ZJH P2-e2：一个工位的几格可能都在这一页——按工位喂一次（feedTile 自己拆给几格）
        for (const QString& strKey : m_pGrid->currentPageStations()) {  // 20261031 ZJH 这一页上的每一格
            const QString strStation = stationShownOn(strKey);   // 20261026 ZJH 这格此刻是哪个工位的画面（P2-e2b 合格格重画这一帧的位置工位）
            if (setFed.contains(strStation)) continue;   // 20261026 ZJH 这个工位喂过了
            setFed.insert(strStation);                   // 20261026 ZJH 记下
            const auto it = m_mapLatest.constFind(strStation);   // 20261031 ZJH 这个工位缓存的最近一条
            if (it != m_mapLatest.constEnd()) feedTile(strStation, it.value(), false);  // 20261031 ZJH 有就喂，不穿透冻结
        }
    });
    if (nPageCount > 1) m_pFooter->showHint(tr("工位画面第 %1 / %2 页").arg(nPage + 1).arg(nPageCount), 2000);  // 20261031 ZJH 多页时说一下第几页
}

// 20261031 ZJH 把某一格弹成独立窗口（已开就提到前面），并先摆上最近一条
void RunWindow::popOutStation(const QString& strKey) {
    // 20261026 ZJH P2-e2 评审 I3：按格子键开（单相机工位与多相机工位第一格的键就是工位名；副格「工位 · 相机」弹它那台）
    if (StationPopOut* pExisting = m_mapPopOuts.value(strKey, nullptr)) {
        pExisting->raise();  // 20261031 ZJH 已开：提到最前
        pExisting->activateWindow();  // 20261031 ZJH 并给它焦点
        return;                       // 20261031 ZJH 不重开
    }
    const QString strStation = m_pGrid->stationOfTile(strKey);   // 20261026 ZJH 这格归哪个工位
    // 20260915 ZJH 顶部条文案与网格那一格一致（工位 · 触发模式；20261026 ZJH 多相机工位照格子标题：相机 · 触发）
    QString strTrigger;  // 20261031 ZJH 弹窗顶部条的触发说明
    const auto itTile = std::find_if(m_vecGridTiles.cbegin(), m_vecGridTiles.cend(), [&strKey](const GridTile& t) { return t.strKey == strKey; });  // 20261031 ZJH 在网格规划里找这一格
    if (itTile != m_vecGridTiles.cend()) strTrigger = itTile->strHeader;   // 20261026 ZJH 格子标题那一段
    else if (const vision::StationDef* pDef = m_solution.station(strStation)) strTrigger = triggerModeText(pDef->trigger);   // 20261026 ZJH 不在网格里的工位
    auto* pPop = new StationPopOut(strKey, strTrigger, this);              // 20261031 ZJH 新建弹窗，本窗口作父
    m_mapPopOuts.insert(strKey, pPop);  // 20261031 ZJH 登记，按格子键找得到
    // 20260915 ZJH 关了就从表里摘掉；对象随 WA_DeleteOnClose 自毁，之后不会再碰它
    connect(pPop, &StationPopOut::closed, this, [this](const QString& strName) { m_mapPopOuts.remove(strName); });
    pPop->show();                       // 20261031 ZJH 先显示出来
    const QString strShown = stationShownOn(strKey);   // 20261026 ZJH P2-e2b 评审 I3：合格格此刻是哪个位置工位（照它喂，不把主格重画回键那个位置）
    const auto it = m_mapLatest.constFind(strShown);   // 20261031 ZJH 这个工位缓存的最近一条
    if (it == m_mapLatest.constEnd()) return;   // 20261029 ZJH 这个工位还没出过记录：弹窗空着等下一件
    // 20261029 ZJH 审核 A7-6：先把最近一条摆上去（不等下一件），但**只喂这个弹窗**。原来走 feedTile(…, true)：穿透冻结把主网格那一格
    // 也换成最新一条——单帧态下主格停在第 N 件、右栏也是第 N 件，弹出一下主格就变成第 N+k 件的图与迷你判定，与右栏不同源。
    // 喂哪一份与 feedTile 同口径：副格弹窗喂那台相机拆出来的那份，第一格 / 单相机工位喂主格那份（mainTileView）
    RecordView vPop = mainTileView(strShown, it.value());   // 20261029 ZJH 缺省：主格那一份（单相机工位原样）
    const auto itExtra = m_mapExtraTiles.constFind(strShown);   // 20261029 ZJH 这个工位的副格（多相机检测工位）
    if (itExtra != m_mapExtraTiles.constEnd()) {   // 20261029 ZJH 有副格：看弹的是不是其中一格
        for (const GridTile& tile : itExtra.value()) {   // 20261029 ZJH 逐个副格对键
            if (tile.strKey != strKey) continue;   // 20261029 ZJH 不是这一格
            if (const vision::StationDef* pDef = m_solution.station(strShown)) {   // 20261029 ZJH 按此刻的方案拆（同 feedTile）
                vPop = recordViewForTile(it.value(), tile, tileRoutesOf(*pDef), overlayRouteOf(*pDef, m_registry));   // 20261029 ZJH 那台相机那一份；20261111 ZJH 多图像源工位是那一路那一份
            }
            break;   // 20261029 ZJH 找到了
        }
    }
    feedPopOut(pPop, vPop);   // 20261029 ZJH 图、判定、件号（只碰弹窗）
    const QString strPopTitle = mergedFrameTitle(strKey, strShown);   // 20261029 ZJH 合格格的弹窗标题写这一帧是哪个位置（同 feedTile）
    if (!strPopTitle.isEmpty() && pPop->tile()->title() != strPopTitle) pPop->tile()->setTitle(strPopTitle);   // 20261029 ZJH 没变不写
}

// 20261019 ZJH Q14d 评审 A-S1：成员（实例表、选项卡表）先于 ~QWidget 删子窗口就析构了；还开着的、已关排着删的对话框
// 要到 ~QWidget 里才删，它们的 destroyed 回调（摘实例）会去改已析构的表。成员还活着时先断开它们连到本窗口的信号
RunWindow::~RunWindow() {
    for (ViewLayer* pLayer : findChildren<ViewLayer*>()) pLayer->disconnect(this);   // 20261027 ZJH P2-h6：视图层同理（排着删的也在）
}

// 20261102 ZJH 关窗：按脏则存把方案写回当前配方文件，再通知组合根
void RunWindow::closeEvent(QCloseEvent* pEvent) {
    if (m_pUiDesigner) m_pUiDesigner->flushSave(true);   // 20261019 ZJH Q14a：设计页停手还没到 0.5 s 的改动先存（关窗之后没人再存它）
    // 20260904 ZJH 关窗自动存（设计 §6.5）：只有脏了才存，没改过参数的方案不需要重写文件。S1-b 不引入「另存为」，
    // 存回**这份方案实际读进来的那个文件**（终审 C1）——原实现无条件写 Solution::defaultPath()，于是
    // `quartz.exe --solution recipes/产线A.json` 改完关窗，改动一个字都没进产线A.json（丢改动），
    // default.json 反而被整个换成产线A 的内容（覆盖另一份配方），一次操作两处静默损坏。
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // m_strSolutionPath 由 main.cpp 把它自己算出来的加载路径原样传进来；空串 = 内建缺省方案，此时目标是
    // defaultPath()，文件还不存在就顺手建出来（与原行为一致：内建缺省方案本来就该落到缺省路径上）。
    // 20260907 ZJH U1-a Task 4 附记：本任务把参数页签固定只读、ROI/训练链整体删除后，运行画面自身已经没有
    // 任何路径会再把 solution 改脏——这段检查在当前切片形同防御性剩余逻辑，为将来（U1-b 编辑器接回写入
    // 路径、或方案支持热加载）预留，不删；StationRunner 只读自己那份热更新后的快照，不会跟主线程一起碰同一个
    // Solution 对象，在 stopAll() 之前存仍然是安全的
    // 20260922 ZJH **存盘目标要跟着换型走**（用户 09-22 做配方层时挖出来的真缺陷）。
    // 上面那段 09-04 的注释记的是同一类故障，当时修的是 --solution 那条路；09-15 加的换型功能
    // 把同一个口子重新打开了：m_strSolutionPath 只在构造时赋值一次，换型后从不更新，
    // 于是「换到 B、改点参数、关窗」会把 B 的内容写进 A 的文件——一次操作两处静默损坏。
    // 修法不是加个 setter 再接 recipeChanged 信号：**抄一份就一定会有忘记同步的那一天**
    // （这次就是这么来的）。改成存盘时**现问** RecipeManager——它是唯一知道"现在跑的是哪一份"的人。
    // 判据本身抽成了 vision::solutionSavePath，在 TestRecipeManager.cpp 里按 RED→GREEN 钉死
    const QString strCur = m_pRecipes ? m_pRecipes->currentPath() : QString();   // QPointer，管理器先死也只是空
    const QString strTarget = vision::solutionSavePath(strCur, m_strSolutionPath);  // 20261031 ZJH 存盘目标现问配方管理器，不用构造时抄的那份
    const QString strSavePath = strTarget.isEmpty() ? vision::Solution::defaultPath() : strTarget;  // 20261031 ZJH 算不出目标就落到缺省方案路径
    if (m_solution.isDirty()) {  // 20261031 ZJH 方案改过才存，没改不重写文件
        QString strErr;          // 20261031 ZJH 存盘失败原因
    // 20260922 ZJH **存盘也要认配方**（复审查出来的真缺陷）。原先无条件走 Solution::save，
    // 而合成产物的 extra 里带着 "flow"，toJson 第一句就把它摊成顶层键——写出去的文件
    // 有 flow 却没有 params。下次装载时探针当它是配方，params 取不到 ⇒ 每个节点按规格缺省重填，
    // **这份配方调了几天的参数全部归零**，而且不拦不提示。与 P0 是同一类故障的另一扇门。
    // 收口到 vision::saveSolutionFile，与装载那一侧的 loadSolutionFile 配成一对
        if (!vision::saveSolutionFile(m_solution, strSavePath,
                                      vision::flowDirOf(quartz::foundation::Paths::recipes()), &strErr)) {
            // 20260904 ZJH 存失败不阻止退出（设计 §6.5 明文）：产线软件不能因为一次存盘失败（磁盘满/网络盘断开/
            // 权限问题）就卡在关不掉的窗口上——弹框把原因摆出来，用户自己决定是不是要先处理好磁盘问题再重开
            QMessageBox::warning(this, QStringLiteral("Quartz"), tr("方案保存失败：%1").arg(strErr));
        } else {  // 20261031 ZJH 存盘成功
            QZ_LOGI("RunWindow", QStringLiteral("关窗前已保存方案到 %1").arg(strSavePath));  // 20261031 ZJH 日志记下存到了哪个文件
        }
    }
    pEvent->accept();   // 20260904 ZJH 无论存没存、存没存成功，窗口都真正关闭——这里不是"是否允许关闭"的门禁
    emit closing();     // 20260915 ZJH 让组合根把没有父子关系的编辑器 / 设备窗口一起关掉，否则进程留在后台（S5：原写「编辑器/设置窗口」）
}

// ---------------------------------------------------------------- 20261011 ZJH Q3-T5 生产 A 面

QStringList RunWindow::gridStations() const {
    return m_pGrid->stations();   // 20261011 ZJH 网格摆的工位（全部页）
}

// 20261109 ZJH G1：生产网格此刻每一格的标题（见头文件）
QStringList RunWindow::gridTileTitles() const {
    QStringList lstTitles;   // 20261109 ZJH 交出去的标题（网格顺序）
    // 20261109 ZJH 逐个格子键（全部页、网格顺序）：读那一格标题条上此刻的全文
    for (const QString& strKey : m_pGrid->stations()) lstTitles << m_pGrid->tileTitle(strKey);
    return lstTitles;   // 20261109 ZJH 与 gridStations 一一对应
}

// 20261031 ZJH 接上模板状态的读取来源：第一次建后台服务，之后只换来源
void RunWindow::setTemplateStatusSnapshotFn(std::function<TemplateStatusSnapshot()> fn) {
    if (m_pTplService) {   // 20261015 ZJH 已有服务：换来源（等于换了方案，在读的那次作废、马上补读）
        m_pTplService->setSnapshotFn(std::move(fn));  // 20261031 ZJH 换来源，在读的那次作废并补读
        return;            // 20261031 ZJH 服务已接给面板，不必再接
    }
    // 20261015 ZJH 第一次：建服务（本窗口作父，随窗口析构限时停读盘线程），接给两块面板（同一份结果）
    m_pTplService = new TemplateStatusService(std::move(fn), this);
    m_pTplStatus->setService(m_pTplService);             // 20261015 ZJH 模板状态面板
    m_pAsmDashboard->setTemplateService(m_pTplService);  // 20261015 ZJH 看板「当前品种的模板」
    m_pTplService->request();                            // 20261015 ZJH 先读一份（没上屏的面板上屏时直接有行）
}

// 20261031 ZJH 每来一条记录更新模板定位的连续失败计数，变了才叫面板重涂
void RunWindow::noteTemplateRecord(const quartz::ui::RecordView& v) {
    if (!v.pDisplay || v.strStation.isEmpty()) return;   // 20261011 ZJH 只带计数不带显示包的记录：没有节点可数
    if (!m_tplFails.onNodes(v.strStation, v.pDisplay->nodes)) return;   // 20261011 ZJH 关注节点的计数没变：不叫醒面板（产线一直好时一件都不叫）
    m_pTplStatus->noteStreaksChanged();     // 20261011 ZJH 合并重涂（不读盘）
    m_pAsmDashboard->noteStreaksChanged();  // 20261031 ZJH 看板上的模板行也重涂
}

// 20261031 ZJH 返回某工位某节点当前连续定位失败的件数
int RunWindow::templateFailStreak(const QString& strStation, const QString& strNode) const {
    return m_tplFails.streak(strStation, strNode);   // 20261011 ZJH 连续定位失败件数
}

// 20261031 ZJH 让看板跟着左栏选中的工位换成对应的装配工位
void RunWindow::followDashboardStation() {
    if (!m_pAsmDashboard) return;  // 20261031 ZJH 没有看板（无头宿主）不做
    // 20261011 ZJH 左栏选中的是装配工位看它；位置 / 记录工位看它的装配工位；其余看方案里第一个装配工位；没有 = 空
    const QString strAsm = asmDashboardStation(m_solution, m_pRail ? m_pRail->currentStation() : QString());
    assembly::AssemblyDef def;   // 20261011 ZJH 它的定义（读不出按缺省，看板照样摆）
    if (const vision::StationDef* pDef = strAsm.isEmpty() ? nullptr : m_solution.station(strAsm)) assembly::assemblyDefOf(*pDef, &def, nullptr);  // 20261031 ZJH 有装配工位就读出它的定义
    m_pAsmDashboard->setStation(strAsm, def);  // 20261031 ZJH 看板换到这个装配工位
}

// 20261031 ZJH 按方案里的模板条目重设失败计数器关注的节点集合
void RunWindow::refreshTemplateWatch() {
    QSet<QString> setKeys;   // 20261011 ZJH 关注的节点（工位/节点）：方案里的模板条目（不读盘）
    for (const TemplateEntry& e : templateEntries(m_solution, m_registry).vecEntries) setKeys.insert(TemplateFailTracker::keyOf(e.strStation, e.strNode));  // 20261031 ZJH 每个模板条目登记一个工位与节点的键（20261102 ZJH 删 BV：不再带品种参数 -1）
    m_tplFails.setWatched(setKeys);  // 20261031 ZJH 只数关注的节点
}

// 20261031 ZJH 模板增删后刷新关注集合、格子按钮，并让后台服务重读状态
void RunWindow::notifyTemplatesChanged() {
    refreshTemplateWatch();   // 20261011 ZJH 模板条目可能变了（新增 / 删掉一份模板）
    refreshTemplateButtons();  // 20261011 ZJH Q3-T6 格子上的「改模板」跟着
    if (m_pAsmWizard && m_pAsmWizard->isVisible()) m_pAsmWizard->refreshFacts();   // 20261104 ZJH P5-2 Mark 卡的训没训、③ 的勾跟上
    // 20261015 ZJH Q12c-T3：向服务要一份（后台读；没上屏也读——读在后台、带缓存，上屏时直接是新的），两块面板收到 rowsReady 再重涂。
    // 原来是上着屏的面板当场在界面线程读版本库
    if (m_pTplService) m_pTplService->request();
}

// 20261031 ZJH 方案里是否至少有一个装配工位
bool RunWindow::solutionHasAssembly() const {
    return std::any_of(m_solution.stations.cbegin(), m_solution.stations.cend(),                      // 20261031 ZJH 遍历全部工位
                       [](const vision::StationDef& st) { return vision::isAssemblyStation(st); });   // 20261011 ZJH 有一个就算
}

// 20261031 ZJH 从看板跳到某装配工位的工步追踪，定位到指定的那一件
void RunWindow::openAsmTraceRun(QString strStation, quint64 nRunSeq) {
    // 20261011 ZJH 同顶栏进调机：要「进入调机」能力（操作员弹登录框提权）与方案口令；有一道没过就留在生产态
    bool bInSetup = AppMode::instance().mode() == AppMode::Mode::Setup;
    if (!bInSetup && m_bGateHooks) {   // 20261027 ZJH P2-h5：一个框问完、切态、记「调机态（看工步追踪）」
        if (!enterSetupFor(tr("看工步追踪"), QStringLiteral("调机态（看工步追踪）"))) return;   // i18n: skip（审计键）
        bInSetup = true;               // 20261031 ZJH 已经切到调机态
    }
    if (!bInSetup && !PermGuard::instance().require(Capability::EnterSetup)) {   // 20261031 ZJH 没走门禁钩子时自己验进入调机的能力
        m_pFooter->showHint(tr("看工步追踪要进调机态：需要工程师或管理员登录"), 3000);                 // 20261031 ZJH 权限不够说一句
        return;  // 20261031 ZJH 留在生产态
    }
    if (!bInSetup && !requireSolutionUnlock(tr("看工步追踪"))) return;  // 20261031 ZJH 方案口令没过就不进
    if (!bInSetup && !takeOverLineForSetup(tr("看工步追踪"))) return;   // 20261015 ZJH Q13a-T5：受 PLC 控制时先接管
    if (m_nSetupPage != 0) setSetupPage(0);   // 20261011 ZJH 工步追踪在工作台上
    if (!bInSetup) {  // 20261031 ZJH 原本在生产态：记审计并切态
        // 20261011 ZJH 进出调机态一律留痕（写明从看板跳过来的）
        foundation::Audit::record(QStringLiteral("调机态（看工步追踪）"), QString::fromLatin1(AppMode::modeName(AppMode::instance().mode())),   // i18n: skip
                                  QString::fromLatin1(AppMode::modeName(AppMode::Mode::Setup)));
        AppMode::instance().setMode(AppMode::Mode::Setup);   // 20261011 ZJH modeChanged → applyAppMode 摆成调机态
    }
    if (m_pRail->currentStation() != strStation) {   // 20261011 ZJH 左栏切到这个装配工位（程序化选中不回发信号，自己补一次切工位逻辑）
        m_pRail->selectStation(strStation);          // 20261031 ZJH 程序化选中装配工位
        if (m_pRail->currentStation() == strStation) onStationSelected(strStation);  // 20261031 ZJH 补一次切工位逻辑
    }
    if (m_bAsmNodeView) setAsmNodeView(false);   // 20261021 ZJH Q17-P4：节点工作区开着——先回阶段板（追踪面板在那边）
    if (m_pAsmBoard) m_pAsmBoard->refreshNow();   // 20261011 ZJH 阶段板取一次：追踪面板拿到最新的追踪
    if (m_pAsmTrace && m_pAsmTrace->selectRunSeq(nRunSeq)) return;   // 20261011 ZJH 选上了
    // 20261011 ZJH 还没摆好 / 还没取到：下一拍再试一次（摆放与取状态都在这一拍里排着）
    QPointer<AsmTracePanel> pTrace = m_pAsmTrace;                    // 20261031 ZJH 弱指针，窗口先关也不悬空
    QPointer<AsmStageBoard> pBoard = m_pAsmBoard;                    // 20261031 ZJH 阶段板弱指针
    // 20261031 ZJH 下一拍阶段板再取一次状态，追踪面板再选那一件
    QTimer::singleShot(0, this, [pTrace, pBoard, nRunSeq] {
        if (pBoard) pBoard->refreshNow();  // 20261031 ZJH 阶段板还在就重取
        if (pTrace) pTrace->selectRunSeq(nRunSeq);                   // 20261031 ZJH 追踪面板还在就选中那一件
    });
}

// ---------------------------------------------------------------- 20261011 ZJH Q3-T6 现场改模板

// 20261031 ZJH 按方案里的模板条目决定哪些格子露出「改模板」按钮
void RunWindow::refreshTemplateButtons() {
    QSet<QString> setStations;   // 20261011 ZJH 有模板条目的工位（不读盘）；没有模板制作页时一个都不露（点了也没处去）
    if (m_pTemplatePage) {       // 20261031 ZJH 有模板制作页才露按钮
        for (const TemplateEntry& e : templateEntries(m_solution, m_registry).vecEntries) setStations.insert(e.strStation);  // 20261031 ZJH 收集有模板的工位（20261102 ZJH 删 BV：不再带品种参数 -1）
    }
    m_pGrid->setTemplateStations(setStations);  // 20261031 ZJH 交给网格显示按钮
}

// 20261031 ZJH 格子、模板状态行、看板模板行三处的「改模板」入口：调机态跳模板页，生产态验权后在主界面就地精简打开
void RunWindow::openInPlaceTemplate(QString strStation, QString strNode) {
    if (!m_pTemplatePage || strStation.isEmpty()) {   // 20261011 ZJH 没接模板制作页（无头 / 测试宿主）
        m_pFooter->showHint(tr("这里没有模板制作页，改不了模板"), 3000);  // 20261031 ZJH 底栏说明改不了
        return;  // 20261031 ZJH 什么都不做
    }
    // 20261015 ZJH Q12c 评审 A-M4：模板状态在后台读，换型 / 改流程之后新结果到之前面板上还是旧行——双击的那一行的工位或节点在方案里已经没了：
    // 不提权、不记审计、不盖画面，说一句稍后再点
    const vision::StationDef* pStNow = m_solution.station(strStation);   // 20261015 ZJH 方案里此刻的这个工位
    if (!pStNow || (!strNode.isEmpty() && !pStNow->flow.node(strNode))) {  // 20261031 ZJH 工位已不存在，或指定的节点已不在流程里
        m_pFooter->showHint(tr("方案刚改过，模板状态还在更新：稍后再点"), 3000);              // 20261031 ZJH 让人稍后再点
        return;  // 20261031 ZJH 不提权不留痕
    }
    if (AppMode::instance().mode() != AppMode::Mode::Run) {   // 20261011 ZJH 调机态：走调机那一页（同工作台的训练统一入口）
        showTemplatePage(strStation, strNode, static_cast<int>(TplTool::Box));  // 20261031 ZJH 打开调机态的模板页，工具选模型框
        return;                       // 20261031 ZJH 调机态到此为止
    }
    // 20261011 ZJH 改参数权限（操作员点了弹登录框提权）→ 方案口令；有一道没过就什么都不动
    if (!PermGuard::instance().require(Capability::EditParams)) {
        m_pFooter->showHint(tr("改模板要能改参数：需要工程师或管理员登录"), 3000);  // 20261031 ZJH 权限不够说一句
        return;  // 20261031 ZJH 不打开
    }
    if (!requireSolutionUnlock(tr("生产态改模板"))) return;       // 20261031 ZJH 方案口令没过就不打开
    foundation::Audit::record(QStringLiteral("生产态改模板/%1").arg(strStation), QString(), strNode);   // 20261011 ZJH 留痕（i18n: skip）
    m_strTplInPlace = strStation;  // 20261031 ZJH 记下现场改模板盖的是哪个工位
    m_pTemplatePage->setPositionNavEnabled(true);          // 20261106 ZJH 现场简化 P3：现场改模板也能按位置换（清单列同一装配工位的全部位置）
    m_pTemplatePage->setProductionMode(true, strStation);   // 20261011 ZJH 精简态：清单只此工位、只留模型框、固定当前帧
    if (!strNode.isEmpty()) m_pTemplatePage->focusEntry(strStation, strNode, TplTool::Box);   // 20261011 ZJH 双击某一行进来的：选中这一条
    applyPanels();   // 20261011 ZJH 盖住第 0–8 列
    QPointer<TemplatePage> pPage = m_pTemplatePage;   // 20261011 ZJH 露面之后再刷（布局落定、预览条有了尺寸）
    // 20261031 ZJH 下一拍模板页仍是精简态就激活它
    QTimer::singleShot(0, this, [pPage] {
        if (pPage && pPage->productionMode()) pPage->activate();  // 20261031 ZJH 页面还在且仍是现场改模板才激活
    });
}

// 20261031 ZJH 收起现场改模板：模板页回调机样子，生产画面摆回来
void RunWindow::closeInPlaceTemplate() {
    if (m_strTplInPlace.isEmpty()) return;   // 20261011 ZJH 没开
    m_strTplInPlace.clear();                 // 20261031 ZJH 标记为没开
    if (m_pTemplatePage) m_pTemplatePage->setProductionMode(false, QString());   // 20261011 ZJH 回到调机那一页的样子（过滤清掉）
    if (AppMode::instance().mode() == AppMode::Mode::Run) applyPanels();         // 20261011 ZJH 生产画面摆回来（调机态由切态那一路摆）
}

}
