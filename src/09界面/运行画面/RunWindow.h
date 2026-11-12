#pragma once
#include "FooterText.h"   // 20260925 ZJH B3：CommLinkInfo
#include "AppMode.h"        // 20260914 ZJH M1-T1（D1）：applyAppMode 的参数类型
#include "CheckItemTable.h"
#include "StationPopOut.h"   // 20260915 ZJH M8-T3 第二刀（U-15）：工位独立弹窗
#include "BoundWidgets.h"   // 20260915 ZJH M8-T3 第三刀（U-01）：数值 / 指示灯 / 按钮控件
#include "ExposeBinding.h"   // 20261019 ZJH Q14c：开放项连接（成员缓存的值类型）
#include "ViewWidgets.h"     // 20261019 ZJH Q14d：对话框按钮 / 选项卡视图 / 对话框窗口（成员里的 QPointer 要完整类型）
#include "DataVizModel.h"    // 20261019 ZJH Q14e：趋势缓存（成员按值持一份）、表格每格的值
#include "LinkBridge.h"        // 20260914 ZJH 跨线协调：主从三个推送出口的桥（setLinkBridge 的参数类型）
#include "LinkStatusStrip.h"   // 20260914 ZJH 主从状态横栏（成员指针）
#include "PreviewBridge.h"
#include "LayoutSet.h"      // 20260915 ZJH M8-T3：两套画面（按登录角色选一套上屏）
#include "SetupGateDialog.h"  // 20261027 ZJH P2-h5：闸门框的钩子（成员按值持一份）
#include "ScreenLayout.h"   // 20260914 ZJH 用户 09-14「界面编辑」：成员按值持一份当前布局   // 20260914 ZJH 预览帧桥：成员指针 + setPreviewControl 的参数类型
#include "UiDoc.h"          // 20261019 ZJH Q14a：画面文档（视图 / 运行视图，取代两套 12 × 8 画面），成员按值持一份
// 20260922 ZJH 窗口收敛第②步：调机态的编辑区部件由 FlowEditController 交过来（见 setFlowEditor），
// 本窗口只按 QWidget* 摆它们，不需要认识 FlowCanvas / FlowListView 的具体类型。
// 仍然要 FlowCanvasModel.h：里面的自由函数 shouldReloadFlow 是"要不要重装"的判据（纯函数，有单元用例）
#include "FlowCanvasModel.h"
#include "RecipeManager.h"   // 20260914 ZJH M1-T2（D4）：换型。setRecipeManager 的参数类型与 RecipeInfo
#include "LineRuntime.h"     // 20261015 ZJH Q13a-T3：产线运行时（setLineRuntime 的参数类型、QPointer 成员）
#include "LineStateView.h"   // 20261015 ZJH Q13a-T5：产线控制服务的情况（setLineControlInfoFn 的参数类型）
#include "SetupNavigator.h"   // 20260914 ZJH M1-T1：Setup 态左栏的五步导航（成员指针 + SetupFacts/SetupStep 要完整类型）
#include "PluginHost.h"
#include "PropertyPanel.h"
#include "RailBar.h"
#include "RecordView.h"
#include "RuntimeStats.h"   // 20260905 ZJH S2-b Task 4：setStatsProvider 的参数类型；纯数据结构（Task 1 就是为了给界面用而设计的 DTO），窗口认识它不算破分层——真正不能认识的是 SolutionAssembler 本身
#include "Solution.h"
// 20260907 ZJH U1-c Task 3：图像区由单个 HalconView 换成 StationGrid 多工位网格，原 #include "HalconView.h"
// 随之删除——本头文件里再没有 HalconView 类型的成员（网格自己前置声明它），顺带把 HalconCpp.h 这一大坨
// 传递包含从所有 #include "RunWindow.h" 的翻译单元里摘掉；RunWindow.cpp 自己要调 HalconView::setNodeFilter，
// 由它单独 include
#include "StationGrid.h"
#include "StepGate.h"       // 20260907 ZJH U1-c Task 1：逐帧步进状态机，按值持有一份（见 m_stepGate）
#include "StatsPanel.h"
#include "AlarmPanel.h"   // 20260915 ZJH M3-T5：报警面板（带来 AlarmCenter 的完整类型）
#include "LogPanel.h"     // 20260915 ZJH M3-T5：日志面板
#include "HistoryPanel.h"  // 20260915 ZJH M3-T4：历史与 NG 墙
#include "AssemblyHooks.h"      // 20261010 ZJH Q1-13：装配界面的钩子（按值持有，setAssemblyHooks 的参数类型）
#include "LineVerdict.h"        // 20261026 ZJH P2-e1：整线判定的结论（setLineVerdict 的参数类型）
#include "TemplateStatus.h"     // 20261011 ZJH Q3-T5：模板状态行与连续定位失败计数（按值持有一份计数器）
#include "ImageSetPanel.h"  // 20260915 ZJH M3-T3：图集 / 模拟运行（调机态第 ② 步的面板）
#include "ImageSetStats.h"  // 20260925 ZJH B8：图集统计按工位留一份，「④ 判定」总表的实测列用
#include "LimitSheet.h"    // 20260928 ZJH ⑤b P7c：LineValues（判定总表快照的值类型）
#include "InspectSteps.h"  // 20261103 ZJH S1b：检测工位调机态步骤条的六步（成员按值持一份）
#include "StatusFooter.h"
#include "ToolRegistry.h"
#include "GridTiles.h"     // 20261026 ZJH P2-e2：生产网格的格子规划（成员 m_vecGridTiles）
#include "TopBar.h"
#include "VerdictBlock.h"
#include <QSet>   // 20260925 ZJH B3：通信断开时刻与已报警集合
#include <QElapsedTimer>   // 20260925 ZJH A8：底栏「已运行」
#include <QMainWindow>
#include <QMap>
#include <QPointer>   // 20260914 ZJH M1-T2：m_pRecipes 不靠销毁顺序保命
#include "AsmVarsUndo.h"   // 20261025 ZJH P2-b5c：在等的装配标定（AsmCalibUndoToken 值成员）
#include <QTimer>   // 20260907 ZJH U1-c Task 3：单帧超时轮询定时器按值持有（见 m_stepTimer），不是前置声明得了的指针
#include <QVector>
#include <QHash>   // 20260915 ZJH M8-T3 第二刀：m_mapPopOuts
#include <functional>   // 20260904 ZJH 缺陷 2：启停控制以 std::function 回调注入，窗口不认识装配器
class QMessageBox;      // 20261102 ZJH P4-6：开线前确认框（用例口子的参数类型，只用引用）

class QShortcut;       // 20261031 ZJH 前向声明：快捷键（撤销 / 重做、下一帧）
class QStackedWidget;  // 20261027 ZJH P2-h6：生产画面里打开的视图层的栈（只在 .cpp 里 new）
class QLabel;          // 20260914 ZJH M1-T1：Setup 面板容器里的占位提示，只在 .cpp 里 new
class QGridLayout;     // 20260914 ZJH 用户 09-14「界面编辑」：中央区的 12×8 网格   // 20260907 ZJH U1-c Task 3：N / → 两个「下一帧」快捷键，只在 .cpp 里 new，头文件用前置声明即可

namespace quartz::ui {

// 20260922 ZJH 窗口收敛第②步：调机态的编辑区部件由它交过来（setFlowEditor）。
// 只用到指针，前向声明即可——本窗口不碰它的任何具体方法，除了 openStation / setPanelsDetached
class FlowEditController;
class ElidedChip;   // 20261026 ZJH P2-e1：整线条（会让路的标签，只在 .cpp 里 new）
class UndoSession;      // 20261025 ZJH P2-b：方案会话的撤销栈（组合根建、交进来）
class FreePlacer;       // 20261019 ZJH Q14a：生产态自由摆放（只在 .cpp 里 new）
class ViewLayer;        // 20261027 ZJH P2-h6：生产画面里打开的视图层
class TableWidget;          // 20261019 ZJH Q14e：表格（只在 .cpp 里 new）
class FunctionPlotWidget;   // 20261019 ZJH Q14e：函数图（只在 .cpp 里 new）
class UiDesignerPage;   // 20261019 ZJH Q14a：调机态第 4 号子页「界面设计」（本窗口建、只摆）
struct UiDesignContext;  // 20261019 ZJH Q14a：打开设计页时组合根给的东西
class AsmStageBoard;    // 20261010 ZJH Q1-13：阶段板（装配工位在调机态时换掉编辑器的图像格）
class AsmTracePanel;    // 20261010 ZJH Q1-13：工步追踪面板（换掉编辑器的画布格）
class AsmInspector;     // 20261011 ZJH Q2a-T8：检查器（装配工位时右栏页签多一页）
class TemplatePage;     // 20261011 ZJH Q2c-T9：调机态第二页「模板制作」
class AsmWizardPage;    // 20261011 ZJH Q2e-T6：调机态第三页「新建装配工位」（20261103 ZJH P5 对位工位六步页）
class AsmStepStrip;   // 20261104 ZJH P5-3 六步步骤条（挂进编辑器顶栏）
class AsmTrunkRail;     // 20261103 ZJH P5 左栏对位主干
class PrecisionCheckPage;   // 20261012 ZJH Q6-T7：调机态第四页「精度体检」
class RecipeManagerPage;   // 20261027 ZJH P2-h1：配方管理页
class SystemSettingsPage;  // 20261027 ZJH P2-h2：系统设置页
class SolutionGate;     // 20261011 ZJH Q2c-T11：方案保护的界面闸
class AsmDashboard;          // 20261011 ZJH Q3-T5：装配看板（内建面板 asmBoard）
class TemplateStatusPanel;   // 20261011 ZJH Q3-T5：模板状态（内建面板 tplStatus）
class SideTabsPanel;         // 20261022 ZJH 界面 P1-b：右栏页签（内建面板 sideTabs）
class SetupStationList;      // 20261024 ZJH P2-a3：调机态左栏工位列表（只在 .cpp 里 new）
class SetupSideColumn;       // 20261103 ZJH S1a：调机态整页右栏（只在 .cpp 里 new）
class StepBar;               // 20261103 ZJH S1b：检测工位调机态的步骤条（挂在编辑器顶栏行首，只在 .cpp 里 new）
class StepPageFrame;         // 20261103 ZJH S1b：判定 / 输出步骤页的框（只在 .cpp 里 new）
class JudgeStepPage;         // 20261104 ZJH P3d：判定步骤页（图在上、上下限总表在下；只在 .cpp 里 new）
class RunReadyPage;          // 20261103 ZJH S1b：运行步骤页（只在 .cpp 里 new）
struct NewStationRow;        // 20261024 ZJH P2-a3：「加工位」框交来的一行（NewSolution.h）
class TemplateStatusService;  // 20261015 ZJH Q12c-T3：模板状态服务（后台读版本库，两块面板共用一份）

class SpcStore;   // 20260913 ZJH H2 P2：SPC 存储与页签，见下方 m_pSpcStore/m_pSpcPanel 成员注释
class SpcPanel;          // 20261031 ZJH 前向声明：SPC 页签面板
class CpkStore;          // 20261109 ZJH CPK 统计 P1：数据层
class CpkPanel;          // 20261109 ZJH CPK 统计 P1：右栏页签「CPK」
class CpkSettingsPanel;  // 20261109 ZJH CPK 统计 P1：调机态判定页下面的 CPK 设置
class CpkStatsPage;      // 20261109 ZJH CPK 统计 P3：独立统计页
struct CpkSeenItem;      // 20261109 ZJH CPK 统计 P2：设置页「添加」下拉的候选（CpkStats.h）
class LimitSheetPanel;   // 20260925 ZJH B8：「④ 判定」上下限总表，只在 .cpp 里 new

// 20260907 ZJH U1-c Task 3：图像区由单个 HalconView 换成 StationGrid 多工位网格（每工位一格，格内各有一个
// HalconView），顶栏「冻结」单按钮换成「实时/单帧 + 下一帧」，逐帧步进由 StepGate 这个纯状态机裁决。三条
// 新数据流的分工写在 onFlushed 实现处：① 计数/左栏/缓存对**所有**工位照旧；② 每个工位各喂各的格（冻结的
// 格自己忽略）；③ 只有选中工位的记录过 StepGate 才走右栏四件 + 底栏。选中态是双向的：左栏点行 → 网格换
// 外框，点格 → 左栏程序化同步（RailBar::selectStation，不回发信号）再走同一个 onStationSelected
// 20260907 ZJH U1-a Task 4：运行画面五区固定布局重组（设计 §6.1），本类由 S1-b/S2-b 那版浮层式窗口类改名而来。
// 顶栏 TopBar（产品/方案/工位/运行态/相机链路 + 启停/实时·单帧/下一帧/编辑流程/主题几个按钮，固定高 44）→
// 水平分割器（RailBar 工位节点栏 | StationGrid 多工位网格拉伸 | 右栏：VerdictBlock 判定块固定高 160 + 页签
// {判定 CheckItemTable / 统计 StatsPanel / 参数 PropertyPanel(只读)}）→ 底栏 StatusFooter（计数 chip + 提示，固定高 32）。
// 界面只持 Solution& 与 ToolRegistry&（两者都比窗口活得久，见 main.cpp 的声明顺序），改参数一律走 U1-b 的流程编辑器→
// Solution::setParam → 装配器 → 工位（设计 §6.2），窗口不认识 StationRunner。
// 20260907 ZJH 重要：ROI 在图编辑与训练链（原 onRoiEditRequested/onRoiEdited/onRoiEditCancelled/unfreezeAfterRoi/
// trainCurrentNode 五个函数、两个确定/取消按钮、m_bRoiAutoFroze 标志位）本任务整体删除，不是遗漏——运行画面
// 从"边看边改配方"退回"只看不改"，参数页签 PropertyPanel 固定只读；改配方与在图圈 ROI 的能力迁到 U1-b 的
// 流程编辑器（独立窗口/页面），设计 §5、§6.4 已经把这块地方留给它。HalconView 的 beginRoiEdit/endRoiEdit/
// roiEdited/roiEditCancelled 四个接口原样保留不动——它们不认识"训练"是什么，U1-b 直接复用
class RunWindow : public QMainWindow {
    Q_OBJECT
public:
    // 20260925 ZJH B3：通信链路的只读查询（组合根按 CommPool 现拼）。不注入 = 底栏不显示通信那一格
    void setCommLinksProvider(std::function<QVector<CommLinkInfo>()> fn) { m_fnCommLinks = std::move(fn); }
    // 20260927 ZJH ① 结果落库与按条件存图（修订 v2 R25）：落盘出口的状态快照（组合根注入）。不注入 = 底栏不显示「存图」格
    void setPersistStatusProvider(std::function<vision::PersistStatus()> fn) { m_fnPersistStatus = std::move(fn); }
    // 20261027 ZJH P2-h2：系统设置页（组合根开机时注入保存存储设置、用户表、日志快照、诊断包；原来每次打开时现建对话框）
    SystemSettingsPage* settingsPage() const;
    QVector<ViewLayer*> viewLayers() const;   // 20261027 ZJH P2-h6：此刻打开的视图层（自底向上；用例看）
    // 20261027 ZJH P2-h3（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：设备窗口挂成调机态的第 6 号子页（原来是一个顶层窗口，
    // 里面的确认框 / 选文件框是第 3 级）。组合根开机时交过来：本类换父一次（还没露过面）、之后按页号上下（同模板页）；
    // fnEnter = 切进来时刷（原来 open 里做的）、fnLeave = 离开时冲刷（原来关窗做的：防抖中的改动写掉、退预览、停回读）。不交 = 顶栏入口照旧发 deviceRequested
    // 20261102 ZJH 决定 U2 删 BV：原来的第 7 号子页（BV 对位页）随之删除，其余子页号不变
    void setDevicePage(QWidget* pPage, std::function<void()> fnEnter, std::function<void()> fnLeave);
    // 20261027 ZJH P2-h5（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：进调机的闸门框——组合根注入用户表与改口令 / 「稍后」名单；
    // 注入后从生产态进调机（顶栏「调机」、模板设置、看板跳转）只弹这一个框（身份 / 改口令 / 方案口令 / 接管按需露）；不注入 = 照旧一道一道问
    void setSetupGateHooks(SetupGateHooks hooks);
    // 20260904 ZJH 终审 C1：strSolutionPath 是「这份方案是从哪个文件读进来的」，关窗自动存要原样写回它。
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 空串 = 内建缺省方案（main.cpp 既没收到 --solution、recipes/default.json 也不存在），此时存回
    // Solution::defaultPath() 并顺带把这个文件建出来。窗口自己无从得知来源（Solution 不记录加载路径），
    // 只能由构造方给——否则 --solution 打开的方案，改动会写进 default.json，两个文件同时被毁
    RunWindow(vision::Solution& solution, const vision::ToolRegistry& registry,
              const QVector<vision::PluginRecord>& records, const QString& strSolutionPath = QString(),
              QWidget* pParent = nullptr);
    // 20261019 ZJH Q14d 评审 A-S1：析构——先断开对话框连到本窗口的信号（见定义处）
    ~RunWindow() override;

    // 20260914 ZJH M1-T2（D4）：由组合根注入换型能力。**不在构造函数里收**，同 setRunControl 的既有做法——
    // RecipeManager 要先拿到装配器的三个回调才可用，而装配器在 main.cpp 里建得比窗口晚。
    // 传指针不传引用：没有方案库时（headless/测试）允许不注入，此时下拉不显示、换型入口整个不存在
    void setRecipeManager(vision::RecipeManager* pManager, const QString& strRecipeDir);
    // 20261024 ZJH P2-a3：调机态左栏「＋ 加工位 / 删除工位」交给组合根的两样（产线闸 → 改方案 → 清孤儿配方键 → 重装 → 重铺，见 StationEdit.h）。
    // 交回真 = 已改进方案（*pErr 非空时是附带的告警）；假 = 没改、*pErr 写原因。没注入 = 左栏照样列工位，加 / 删两颗按钮藏起
    struct StationEditUiHooks {
        std::function<bool(const NewStationRow& row, QString* pErr)>  fnAdd;      // 20261024 ZJH 加一个工位（「加工位」框交来的一行）
        std::function<bool(const QString& strStation, QString* pErr)> fnRemove;   // 20261024 ZJH 删一个工位（装配工位连它的位置工位）
        std::function<bool(const QString& strStation, const QString& strNewName, QString* pErr)> fnRename;   // 20261024 ZJH P2-a5 改工位名（盘上一起搬）
    };
    void setStationEditHooks(StationEditUiHooks hooks);                     // 20261031 ZJH 注入加 / 删 / 改名工位的钩子（组合根实现）
    // 20261024 ZJH P2-a4：「新建配方」框里那句「PLC 怎么按号换到它」（组合根按机器配置现算：控制块启没启用、基址）；没给 = 不说
    void setPlcRecipeHowFn(std::function<QString()> fn) { m_fnPlcRecipeHow = std::move(fn); }
    SetupStationList* setupStationList() const { return m_pStationList; }   // 20261024 ZJH 用例：调机态左栏工位列表
    SetupSideColumn* setupSideColumn() const { return m_pSideColumn; }      // 20261103 ZJH S1a 用例：调机态整页右栏（没接编辑器 = 空）
    bool asmCanvasMode() const { return m_bAsmCanvas; }                     // 20261104 ZJH P5-3 用例：对位工位左栏是不是「画布」
    // ---- 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1「步骤条行」「左栏页签去掉」）：检测工位调机态的步骤条与三个步骤页 ----
    StepBar* stepBar() const { return m_pStepBar; }                  // 20261103 ZJH 用例：编辑器顶栏行首的步骤条（没接编辑器 = 空）
    JudgeStepPage* judgeStepPage() const { return m_pJudgePage; }    // 20261103 ZJH 用例：判定步骤页（上下限总表在里面；20261104 ZJH P3d：图在上）
    QString judgeTool() const { return m_strJudgeTool; }             // 20261104 ZJH P3d 用例：判定页此刻按哪个判定工具开的（空 = 步骤条进的 / 没开）
    StepPageFrame* outputStepPage() const { return m_pOutputPage; }  // 20261103 ZJH 用例：输出步骤页（配方参数和结果在里面）
    RunReadyPage* runStepPage() const { return m_pRunPage; }         // 20261103 ZJH 用例：运行步骤页
    QWidget* shownStepPage() const { return m_pStepPageOn; }         // 20261103 ZJH 用例：中间那一格此刻摆的步骤页（空 = 工作区 / 模板页）
    const QVector<InspectStepInfo>& inspectStepInfos() const { return m_vecSteps; }   // 20261103 ZJH 用例：步骤条此刻的六步
    int benchCellPlacements() const { return m_nCellPlacements; }    // 20261104 ZJH P1 评审第 8 条 用例：中间那一格真动过几回（样子没变跳过的不算；看一次选中摆了几次）
    // 20261104 ZJH P3a（设计 §4 P3「图集收成图下一条可展开的带」）：图像源工具页图下的图集带（没接编辑器 = 空）与它展开着没有（界面状态：不进撤销栈、不写注册表）
    ImageSetStrip* imageSetStrip() const { return m_pImageSetStrip.data(); }
    bool imageSetOpen() const { return m_bImageSetOpen; }
    // 20261024 ZJH P2-a2：开「新建方案」框（第 2 级）——过权限闸（管理配方）与产线闸（同换型），建成后重扫方案库、切到新方案的第一个配方。
    // 顶栏「新建方案…」与组合根「开机没有方案」两处调；没接方案库时什么都不做。交回是否建成并切过去
    bool showNewSolutionDialog();
    // 20260922 ZJH **窗口收敛第②步：把流程编辑器的部件接管过来**（D1：三窗口收敛为一主窗口）。
    // main.cpp 在两者都建好之后调一次。本窗口从此在调机态摆这些部件，
    // FlowEditController 不再显示自己（setPanelsDetached(true)），但仍是它们的逻辑主人。
    // 传 nullptr = 不接管（无头 / 测试宿主），调机态退回没有编辑区的老排法
    void setFlowEditor(FlowEditController* pEditor);
    // 20261025 ZJH P2-b（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md P2b-5 / P2b-7）：方案会话的撤销栈——顶栏「↶ / ↷」、
    // 全窗口 Ctrl+Z / Ctrl+Y / Ctrl+Shift+Z 走它（编辑器自己那几处快捷键由编辑器停掉，见 FlowEditController::setUndoSession，所以要在它之后调）；
    // 只在调机态露面、响应；进调机态先核一次方案有没有在栈外被改过（生产时 PLC / 远程写参数）。nullptr = 没有（无头 / 测试宿主）
    // 20261025 ZJH P2-b2：本窗口还给会话挂「写回过盘上文件之后」（重扫方案库），其余钩子在组合根与编辑器
    void setUndoSession(UndoSession* pSession);
    UndoSession* undoSession() const { return m_pUndoSession; }  // 20261031 ZJH 当前挂着的撤销会话（没有 = 空）
    // 20261025 ZJH 窗口这一侧此刻能不能撤：只在调机态（P2b-5）。
    // 20261109 ZJH CPK 统计 P3：生产态统计页开着、要撤 / 重做的那一步只差 CPK 两键、有「改参数」权限时也放行，*pCpkOnly = 真——
    // 那一步撤销走热换（applyCpkStep），不重装、不碰产线，组合根的闸见它为真就不再核产线闸（受控没接管、产线忙）
    bool undoGate(QString* pWhy, bool* pCpkOnly = nullptr) const;
    // 20261025 ZJH 顶栏按钮与快捷键同一条路，结果写底栏；P2-b3：交回同一句（设备窗口里按 Ctrl+Z 在它自己的页脚也说），*pOk = 撤成了、没有告警
    QString undoRedo(bool bUndo, bool* pOk = nullptr);
    // 20261025 ZJH 已写进方案的改动事后登记成一步（判定总表、上下限框、开放参数控件；没有会话、生产态不做事）；strMergeKey 见 UndoSession::recordApplied
    void recordUndoStep(const QString& strText, const QString& strMergeKey = QString());
    // 20261025 ZJH P2-b5a：一次结构性动作（装配改表 / 卡槽 / 向导 / 一键调优……）包成撤销栈里的一步——动手前 undoStepBegin（调机态、接了会话：
    // 先核栈外写入、交回改前；不登记时交回空），做完 undoStepEnd（改前空 = 不登记；方案没变不压；记上了底栏带「撤销这一步」）
    QByteArray undoStepBegin();
    void undoStepEnd(const QString& strText, const QByteArray& baBefore, bool bHint = true);   // 20261025 ZJH 评审：bHint 假 = 不挂底栏提示（调用方自己有提示）
    // 20261107 ZJH 对位 ⑤「新建 PLC 通道…」（用户 11-07「这里改不了」；组合根接给六步页的钩子 fnCreatePlcChannel）：开编辑器里检测输出页同一个框、
    // 同一套校验 → 取改前 → 通道加进方案 comm 段 → fnUse(新通道名) 把它用上（六步页切触发 / 运动、整份重装）→ 两件登记成一步撤销（一个快照步：
    // 撤销连 comm 段带工位定义一起换回去、重装）。fnUse 交回假：comm 段放回、不登记，*pWhy 说原因。取消交回假、*pWhy 空、什么都不动；
    // 成了 *pName = 新通道名、*pSummary = 一句话（「Modbus TCP 192.168.0.10:502」）
    bool createPlcChannelThen(const std::function<bool(const QString& strName, QString* pWhy)>& fnUse, QString* pName, QString* pSummary, QString* pWhy);
    // 20261025 ZJH P2-b5a：包过撤销的那一份（用例经它调）——别再回灌给 setAssemblyHooks（会再包一层、一下登记两步）
    const AssemblyHooks& assemblyHooks() const { return m_asmHooks; }
    // 20261025 ZJH P2-b5c：这一次装配标定发出去之前叫——取一份标定文件与引擎变量，轮询到这个工位下一次标定完成再登记一步（调机态才登记；
    // 撤销只撤标定结果，平台不走回去）。阶段板「标定」包装里自己叫，向导发标定由组合根叫
    // 20261026 ZJH 评审 3a：发标定（fnFire）并等这一次完成再登记——发之前取一份，发出去了才开始等（没发出去不动已在等的那一份；
    // 同一工位已在等一次：留着那一份，它的「改前」更早）。交回 fnFire 的结论
    bool watchCalibForUndo(const QString& strStation, const std::function<bool()>& fnFire);
    // 20261026 ZJH P2-c3 评审 I5：要做这个工位的标定——两道闸（调机态、标定权限）过了才发 calibRequested。顶栏「标定」与图像源页「去标定…」共用
    // 20261111 ZJH P4（每台相机各自一份标定）：strCamera = 要标的相机；空且工位有多台相机时弹窗先选（顶栏「标定」走这条）；单相机工位忽略
    void requestCalibration(const QString& strStation, const QString& strCamera = QString());
    // 20261011 ZJH Q2c-T9：调机态第二页「模板制作」（组合根建好页面与控制器后交进来；nullptr = 没有这一页，顶栏不出两段切换）
    void setTemplatePage(TemplatePage* pPage);
    // 20261011 ZJH Q2c-T9：调机态子页（0 = 工作台、1 = 模板制作；2 新建装配工位、3 精度体检、20261019 ZJH Q14a：4 界面设计——开着才去得了，离开第 4 页 = 完成）。切页只换摆法，不换父
    void setSetupPage(int nPage);
    // 20261011 ZJH Q2e-T6：调机态第三页「新建装配工位」4 步向导（组合根建、本窗口只摆；顶栏第三段进出）
    // 20261103 ZJH P5：改成对位工位调机的六步页——不再盖满整页：调机态选中对位工位时摆在三栏中间，左栏是本窗口建的对位主干
    void setAsmWizardPage(AsmWizardPage* pPage);
    AsmWizardPage* asmWizardPage() const;  // 20261031 ZJH 对位工位六步页，没挂 = 空
    AsmTrunkRail* asmTrunkRail() const;    // 20261103 ZJH P5 左栏对位主干（用例与截图核对；没挂六步页 = 空）
    // 20261012 ZJH Q6-T7：调机态第四页「精度体检」（组合根建、本窗口只摆；入口在编辑器顶栏与 A 面装配看板）
    void setPrecisionPage(PrecisionCheckPage* pPage);
    PrecisionCheckPage* precisionPage() const;    // 20261031 ZJH 调机态第四页（精度体检），没挂 = 空
    void openPrecisionPage(QString strStation);   // A 面「精度体检」：切调机态第四页并选中这个工位（权限同进调机）
    int setupPage() const { return m_nSetupPage; }  // 20261031 ZJH 当前调机子页号
    bool templateEmbedded() const { return m_bTplEmbedded; }            // 20261103 ZJH U4：模板页此刻就地摆在工作台的工作区那一格（用例读）
    bool templateShowsWorkspace() const { return m_bTplShowWorkspace; } // 20261103 ZJH U4：就地做时那一格换回了工具面板（用例读）
    RecipeManagerPage* recipePage() const;   // 20261027 ZJH P2-h1：配方管理页（用例核对；没打开过 = 空）
    // 20261027 ZJH P2-h2：开系统设置页，停在 nSection 那一节（值同 SystemSettingsPage::Section：0 常规 / 1 存储与存图 / 2 用户 / 3 日志与诊断）。
    // 顶栏「系统设置」开常规、底栏「存图」格开存储；要「系统设置」能力（操作员点了弹登录框提权）。两态都能开：盖住面板区，「‹ 返回」回原来的画面
    void openSystemSettings(int nSection = 0);
    bool settingsPageOpen() const { return m_bSettingsOpen; }  // 20261031 ZJH 系统设置页此刻是否开着
    // 20261019 ZJH Q14a（设计 R6 / R7）：调机态第 4 号子页「界面设计」——就地盖满中央区（同模板制作页的盖页做法，不弹窗）。
    // 组合根在「界面」被点之后交上下文（文档、工位目录、方案类型、存盘函数——路径在打开时已绑定）；已开着就只切过去（不重开，撤销历史还在）。
    // 「完成」/ 切到别的子页 → 把文档交给运行画面（setUiDoc）、存完、关会话；回生产态 → 先把文档交过去（页面留着，切回调机接着改，等于 MERLIC「启动 Frontend」）；
    // 换型 / 换成没有改界面权限的人 → closeUiDesigner（存到打开时的方案旁边再关）。关窗前存完
    void openUiDesigner(const UiDesignContext& ctx);
    void closeUiDesigner();   // 20261019 ZJH 存完关掉（换型 / 换人时组合根调；正停在设计页时先离开它）
    // 20261019 ZJH 换型时组合根调（评审 B-3）：设计页开着先存到打开时的方案旁边再关（R7），再按 fnLoad 读新方案的画面上屏。
    // 先关后读：重读同一份方案时也读到刚存的那份
    void reloadUiDoc(const std::function<UiDoc()>& fnLoad);
    UiDesignerPage* uiDesigner() const;   // 20261019 ZJH 设计页（用例核对；没打开过为空）
    // 20261011 ZJH Q2c-T11 方案保护（ADR 0009）：组合根交进来的界面闸。进调机态、生产态开模板设置、配方对比 / 推送前问口令；
    // 换人清掉解锁、换型只留新方案那把锁，锁着时待在调机态的强制回生产态。nullptr = 不问（无头 / 测试宿主）
    void setSolutionGate(SolutionGate* pGate);
    // 20261011 ZJH Q2c 评审 F24：换型之后重新核锁（只留新方案那把锁；锁着时待在调机态的退回生产态）——换型那条信号里调，用例也直接调
    void reapplySolutionLock();
    // 20261011 ZJH Q2c-T10：训练统一入口——切到模板制作页、选中这个节点的条目、按下工具（0 模型框 / 1 掩模 / 2 原点 / 3 负区域）
    // 20261103 ZJH U4：工作台上能就地做的（检测工位、在工具流程里）——回工作台选中它，工作区那一格换成模板页；就地不了的（向导、位置工位 Mark）整页做、页顶带返回
    void showTemplatePage(const QString& strStation, const QString& strNode, int nTool);

    // 20260914 ZJH 用户 09-14 要求的「预览」态（相机脱离触发自由出图、期间不做检测）。
    // 本类不认识相机也不认识装配器——由组合根注入一个"进/出预览"的回调，以及帧从哪来的桥。
    // **回调返回 bool**：预览是**会失败**的（相机不支持关触发、此刻没在跑、抢不到），失败时按钮必须
    // 留在原来那一态，不能显示一个没发生的事
    using PreviewFn = std::function<bool(const QString& strStation, bool bEnter, QString* pErr)>;
    void setPreviewControl(PreviewFn fn, PreviewBridge* pBridge);  // 20261031 ZJH 注入预览的进退回调与预览帧桥

    // 20260914 ZJH 用户 09-14 要求的「界面编辑」：换一份布局并立刻生效。
    // **只作用于生产态那一屏**——调机态用固定排法（理由见 applyPanels）。本类不存盘，存哪儿是调用方的事
    // 20261019 ZJH Q14a（设计 docs/superpowers/specs/2026-10-19-quartz-q14a-designer-design.md R3 / R13）：收整份画面文档（取代 M8-T3 的两套 12 × 8 画面
    // setScreenLayout / setLayoutSet），先让没被人改过的出厂随方案类型换（adaptUiDocToSolution，不落盘），再按 PermGuard 当前角色挑它的运行视图上屏；
    // 之后角色变了（登录 / 注销）自动换运行视图
    void setUiDoc(const UiDoc& doc);
    const UiDoc& uiDoc() const { return m_uiDoc; }   // 20261019 ZJH 此刻的画面文档（用例核对）
    QString runViewId() const { return m_strRunView; }   // 20261019 ZJH Q14a：此刻上屏的运行视图编号（用例核）
    QWidget* panelHost() const { return m_pPanelHost; }  // 20261019 ZJH Q14a：中央区（用例核自由摆放的几何）
    QWidget* panelWidgetOf(const QString& strKind) const { return panelWidget(strKind); }   // 20261019 ZJH 内建面板的部件（用例核种类表最小尺寸不小于部件下限，评审 A-5）

    // 20260914 ZJH 跨线协调（架构线 → 界面线）：主从状态上屏。组合根把桥递进来，本窗口只接信号、摆状态条。
    // fnRealign 是「复位对齐」按下去要做的事（LinkAssembler::realignParts），fnMissed 是漏件累计的取数口
    // （partStats().nMissed，可在界面线程调；它没有推送出口，随每次刷新顺手读一次）。
    // 传指针不传引用：主从没配时（单机/测试）允许不注入，此时状态条整条不出现
    void setLinkBridge(LinkBridge* pBridge, std::function<void()> fnRealign, std::function<quint64()> fnMissed);
    // 20261026 ZJH P2-e1（设计 2026-10-26-quartz-p2e-production-design 裁定 P2e-5）：单机整线条——换了一段（装配 / 开线 / 单次运行，整线判定的换段回调排队交来）
    // 先摆一次（少于两个参与工位藏起来；记下段号），每判完一件交一次（主线程上调）：段号不是这一段的丢掉（上一段排在路上的），同一段累计倒退的丢掉
    //（两条线程各自锁外交、排队先后可能反）。主从横栏露着时不露（主机有自己的整线判定；方案带主从时参与工位本来就是空的）
    void setLineVerdictStations(const QStringList& lstStations, quint64 nGeneration = 0);
    void setLineVerdict(const vision::LineVerdict& v, quint64 nPass, quint64 nTotal);  // 20261031 ZJH 交一件整线判定：判定结果、本段合格数与总数
    QString lineVerdictCaption() const;      // 20261026 ZJH 整线条此刻的全文（用例看）
    bool lineVerdictBarShown() const;        // 20261026 ZJH 整线条露没露（用例看）
    // 20260915 ZJH M3-T5：报警中心与日志快照由组合根注入——窗口不认识 Logger 单例、也不认识报警从哪来。
    // 报警面板订阅中心；每新增一条在底栏提示 5 秒（面板缺省不上屏，提示是现场第一时间看到它的地方）
    void setAlarmCenter(AlarmCenter* pCenter);
    void setLogSnapshotFn(LogPanel::SnapshotFn fn);  // 20261031 ZJH 注入日志快照的取法（日志面板用）
    void setHistoryStore(HistoryStore* pStore);   // 20260915 ZJH M3-T4：历史台账由组合根注入（它接的是桥的全量记录流）
    void setUserText(const QString& strName, const QString& strRole, bool bLoggedIn);   // 20260915 ZJH M8-T1：顶栏用户 chip
    // 20260915 ZJH M3-T3：图集批跑执行器由组合根注入（它持一个 LocalFlowRunner，要 ToolRegistry）。当前工位的方案流程
    // 由本窗口从 m_solution 取；双击一行原来交组合根开节点设置窗口，20261027 ZJH P2-h4 起由本窗口就地在编辑区选中工具、按这张图试跑
    void setImageSetSupport(BatchRunner* pRunner);
    // 20260925 ZJH B8：一批图集跑完的统计（组合根在 BatchRunner::finished 里算好交来；20261111 ZJH S5：原来节点设置窗口判定页也吃同一份，窗口已撤）。
    // 按工位存；「④ 判定」总表的实测列优先用它（新型号上线时只有它）
    void setImageSetStats(const QString& strStation, const QVector<ItemStats>& vecStats);

    // 20261015 ZJH Q13a-T3：启停交给产线运行时（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3、§6）。
    // 原来是组合根注入的三个回调（启动 / 停止 / 在不在跑，20260904 缺陷 2 那一版）；现在窗口只认运行时：按钮下命令、状态随它的
    // stateChanged 刷新，写入权限（受 PLC 控制时要先接管）、忙、出错都由它裁决。窗口仍**不持**装配器（分层同前）。
    // 空 = 没给：启停按钮与运行态 chip 隐藏（TopBar::setRunControlAvailable(false)），绝不摆一个按下去没反应的按钮
    void setLineRuntime(vision::LineRuntime* pRuntime);
    // 20261102 ZJH P4-6（用户 11-01 现场走查第 7 条「没训练也能开线」）：顶栏点「启动」时方案里有没训练的模板类工具，先弹「仍然启动 / 取消」（缺省取消）。
    // 用例注入：给了口子就不 exec、把摆好的框交给它（它点哪颗就算哪颗）；空 = 真弹
    void setStartConfirmHook(std::function<void(QMessageBox&)> fn) { m_fnStartConfirmHook = std::move(fn); }
    // 20261102 ZJH P4-2：「新建方案」框的缺省图像来源——本机真相机插件枚举到设备才缺省相机（组合根给；空 = 没有，缺省图片文件夹）
    void setRealCameraProbe(std::function<bool()> fn) { m_fnRealCameraProbe = std::move(fn); }
    // 20261015 ZJH Q13a-T5：产线控制服务的情况怎么问（运行态 chip 的 tooltip 写通道与通断；组合根给，界面层不认识控制服务）
    void setLineControlInfoFn(std::function<LineControlInfo()> fn) { m_fnLineCtlInfo = std::move(fn); refreshLineState(); }

    // 20260905 ZJH S2-b Task 4：统计源注入，分层要求同 setRunControl 那三个 lambda——窗口不认识 SolutionAssembler，
    // 只收一个会返回 RuntimeStats 快照的函数。转给 StatsPanel（它自己 1 秒轮询一次，仅「统计」页签可见时才轮询），
    // 窗口自己也留一份：onCameraLinkChanged 断线时要用 cameraStations 查这台相机喂给哪些工位（决议：面板未显示时
    // 也可以直接现调一次 provider 拿最新映射，不依赖面板的轮询节奏）。main.cpp 在 window 构造之后、show() 之前调
    void setStatsProvider(std::function<vision::RuntimeStats()> fn);

    // 20260907 ZJH U1-a Task 4：TopBar::editFlowClicked 的落点在 main.cpp（组合根），本任务只把信号转发出去
    // （见下方 editFlowRequested）；U1-b 编辑器接上之前，main.cpp 暂时接一个 lambda 调这个公开方法在底栏留一句
    // 「编辑器将在下一切片提供」的提示，不让按钮显得毫无反应
    void footerHint(const QString& strText, int nMs);
    // 20260907 ZJH U1-b Task 6：main.cpp「编辑流程」接上编辑器时要带上运行画面当前选中的工位/节点
    // （editor.openStation(window.currentStation(), window.currentNode())）——本类不认识 FlowEditController，
    // 只转发 RailBar 已有的这两个只读访问器，同 setRunControl 三个 lambda 一样的分层要求（窗口互相不认识对方）
    QString currentStation() const;
    QString currentNode() const;  // 20261031 ZJH 左栏此刻选中的节点名（没有 = 空）
    // 20260909 ZJH U1-d Task 6（设计 §5.3）：某个工位那一格此刻显示的那一帧（可空）。原来给节点设置窗口当
    // "初始工作图"用（20261111 ZJH S5：窗口已撤，现在编辑器的调机图 / 标定向导取底图等处用它）。经 StationGrid::view(strStation)->currentFrame()
    // 转调，工位不在网格里（超过 9 个被截掉的那些、或名字对不上）时返回空。
    // 只读访问器，不改任何状态；帧是 shared_ptr，取出来的这一份会多钉住一块池块一会儿（原为设置窗口深拷贝后即释放；S5 窗口已撤，取的人各自拷贝或用完即放）
    abi::FramePtr currentFrame(const QString& strStation) const;
    SpcStore* spcStore() { return m_pSpcStore; }   // 20260913 ZJH main.cpp 用它把桥的 recordReady 接过来
    // ---- 20261109 ZJH CPK 统计 P1（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md）----
    CpkStore* cpkStore() { return m_pCpkStore; }                        // 20261109 ZJH main.cpp 接桥的 recordReady、注入读库函数；用例喂件
    CpkPanel* cpkPanel() const { return m_pCpkPanel; }                  // 20261109 ZJH 右栏页签「CPK」（用例读行）
    CpkSettingsPanel* cpkSettingsPanel() const { return m_pCpkSettings; }   // 20261109 ZJH 调机态判定页下面的 CPK 设置（用例改规格）
    // 20261109 ZJH CPK 统计 P2：对位工位的 CPK 设置（同一个类的另一个实例，挂在对位六步页「④ 闭环试对」页底；没接六步页时藏在中央区）
    CpkSettingsPanel* cpkSettingsPanelAsm() const { return m_pCpkSettingsAsm; }
    // 20261109 ZJH CPK 统计 P2：这个工位可加的取值（设置页「添加」下拉）——见过的检查项（数据层的 + 最近一次的）、对位工位的对位结果键、
    // 流程里各节点的数值输出（按注册表的输出规格：单值的数，不含 ok / err）
    QVector<CpkSeenItem> cpkCandidates(const QString& strStation) const;
    // 20261109 ZJH 页签「设置…」：进调机态（闸门框）→ 工作台 → 这个工位 →「判定」页、展开 CPK 统计项；
    // P2：对位工位 → 六步页「④ 闭环试对」、展开页底的 CPK 统计项；没接编辑器 / 六步页时底栏说去哪
    // 20261109 ZJH P3（设计「P3 定」）：改成开统计页、选这个工位、展开页上的 CPK 统计项——不过进调机的闸、不切态（生产态看着数就能填规格）；
    // 判定页底、④ 页底那两块照旧留着（调机流程里顺手），三处改的是同一份数据
    void openCpkSettings(const QString& strStation);
    // ---- 20261109 ZJH CPK 统计 P3：独立统计页（设计「P3 定」）----
    // 开统计页：两态都能开（同系统设置页：盖住面板区、只藏不换父，「返回」回原来的画面），不过权限闸（看数谁都能看；改规格要「改参数」，设置块按权限只读）。
    // strStation 空 = 留着页上原来选的工位；bExpandSettings 真 = 展开页上的 CPK 统计项（页签「设置…」）
    void openCpkStatsPage(const QString& strStation = QString(), bool bExpandSettings = false);
    void closeCpkStatsPage();                                       // 20261109 ZJH 收起统计页，露回原来的画面
    bool cpkStatsPageOpen() const { return m_bStatsOpen; }          // 20261109 ZJH 用例：统计页此刻开着没有
    CpkStatsPage* cpkStatsPage() const { return m_pCpkStatsPage; }  // 20261109 ZJH 用例：统计页（读表、改筛选、改规格）

signals:
    // 20260907 ZJH TopBar::editFlowClicked 原样转发：窗口自己不认识"流程编辑器"是什么（那是 U1-b 的活），
    // 只负责把"有人点了编辑流程"这件事喊给组合根听，同 setRunControl 三个回调一样的分层要求
    void editFlowRequested();
    // 20260914 ZJH 用户 09-14 要求的「界面」入口被点了（已过生产态那道闸），组合根据此打开布局编辑
    void uiEditRequested();
    // 20261111 ZJH S5：原来这里有 nodeSetupRequested（请组合根开节点设置窗口）——「模板设置」与图集双击早在 P2-h4 就不发它了，
    // 最后一个发它的入口（工作区「更多设置…」）随窗口整窗退役一并撤掉，信号删除
    // 20260915 ZJH M5-T2：顶栏「标定」——为这个工位开标定向导。由组合根去开（它才认识 Solution 与装配器）
    void calibRequested(const QString& strStation, const QString& strCamera);   // 20261111 ZJH P4：带上要标的相机（空 = 单相机 / 主相机）
    void deviceRequested();   // 20260929 ZJH M9 C4b：过了「调机态 + 设备设置权限」两道闸，请组合根开设备窗口
    // 20260915 ZJH 主窗口真的关了（closeEvent 已 accept、方案已按脏则存处理）。编辑器 / 设备窗口与本窗口没有父子关系（20261111 ZJH S5：原来还有节点设置窗口）
    // （各自独立开关，见 FlowEditController.h 的理由），它们若还开着 quitOnLastWindowClosed 就不会触发，进程留在后台——
    // 组合根据此把它们一起 close()（各自的 closeEvent 照常做自己的收尾与"脏则问"）
    void closing();
    void loginRequested();   // 20260915 ZJH M8-T1：顶栏「登录 / 注销」，组合根开登录框（它认识用户表）
    // 20260915 ZJH M8-T2（U-17）：运行画面双击检查项改了上下限（已经走 Solution::setParam 写进方案、审计已记）。
    // 组合根据此叫设置窗口与编辑器重读——它们若正开着同一个节点，判定页/属性面板显示的还是旧值
    void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);

public slots:
    // 20260904 ZJH 接 DisplayThrottle::flushed（主线程，每工位 ≤ 10 次/秒）：更新窄栏、判定块、检查项表、图像、底栏计数
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
    // 20260905 ZJH S2-b Task 4：AlarmBridge::cameraLinkChanged 的下游槽——该信号内部经 QMetaObject::invokeMethod
    // (..., Qt::QueuedConnection) 投递，emit 时已在主线程，本槽只会被主线程调用，不需要另加锁。
    // 断开：给这台相机名下的每个工位挂 RailBar 告警（红底感叹号）+ TopBar 相机 chip 标红；恢复：清除告警 + 两处提示
    void onCameraLinkChanged(const QString& strCam, bool bConnected, int nAttempt, int nReconnects, const QString& strDetail);
    // 20260905 ZJH S2-b Task 4：AlarmBridge::watchdogAlarm 的下游槽（同上，主线程调用）。nState 是
    // foundation::Watchdog::State 的整数值（信号注释原文）；只在 Alarm 态才弹底栏临时提示，Warn/Ok 不打扰操作员
    void onWatchdogAlarm(const QString& strWorker, int nState, qint64 nSilentMs);
    // 20260907 ZJH U1-b Task 6：接 Solution::setFlowChanged（main.cpp 接线）——编辑器「应用到运行」把某工位的
    // flow 整段替换成功那一刻同步触发（调用线程即界面主线程）。此刻方案里的 flow 已经是新的，但装配器真正把
    // 运行接上（main.cpp 的 assembleAndStart）还要再等一步：重播种左栏节点表（按新 flow 的拓扑序）、清掉这个
    // 工位的显示缓存，是当前选中工位则连带把图像/判定块/检查项表/参数页签一起收回中性态——旧缓存是按旧拓扑
    // 产生的，节点集合、检查项、参数键都可能已经对不上新流程，继续显示只会误导操作员
    void onFlowChanged(const QString& strStation);
    // 20260907 ZJH U1-b Task 6：接 FlowEditController::paramCommitted（main.cpp 接线）——编辑器提交了一个参数（走
    // Solution::setParam 既有热更新链）之后调用。「参数」页签是只读镜像，重新从方案读一遍当前正显示的节点即可
    void refreshParams();
    // 20261012 ZJH Q5-T7 一键调优要各工位最近一帧：记录缓存里那条带的帧（没有 / 只带计数 = 空）
    abi::FramePtr latestFrame(const QString& strStation) const;
    // 20261102 ZJH 方案的工位整批换过（新建 / 删除装配工位、改拍照位置表、卡槽、撤销换回方案结构，组合根在改方案并重装之后调）——
    // 按方案重铺工位网格、左栏与编辑区，旧缓存与计数作废（与换型成功后同一套 rebuildForNewSolution，不另写一份）
    // 20261102 ZJH 评审 I3：strHint = 编辑区丢了草稿时说的话（空 = 通用那句）；strKeepStation 非空且还在方案里 = 重铺之后选回它
    //（改拍照位置表时留在装配工位上——左栏重铺缺省选第一个工位，装配工位不在第一个时阶段板会消失）
    void reloadStations(const QString& strHint = QString(), const QString& strKeepStation = QString());
    // 20261104 ZJH P5 评审 1：改装配工位设置之后的重铺——留在左栏此刻选中的工位（空才留 strFallback）。改的工位不一定是此刻看着的：
    // 换工位那一下冲刷上一个工位的停手改动、或六步页藏起之后停手到点，用户已经点了别的工位，留在改的那个会把他拉回去
    void reloadStationsStayPut(const QString& strHint, const QString& strFallback);
    // 20261102 ZJH P2-e2：重装之后（组合根在装配成功的出口调）格子规划变了——工位加 / 减了相机、改了触发——才重建网格，选中与最近的画面接回去；
    // 没变什么都不做（网格重建会销毁正在画实况的视图，不白做）
    void refreshGridTiles();

public:   // 20261007 ZJH P2-5b 下面几个带 std::function / 结构参数，不当槽（moc 处理不了），单列 public 段
    // ---- 20261010 ZJH Q1-13 装配工位（设计 §6）----
    // 组合根注入钩子（手动发动作、状态、追踪、换品种、改拍照位置表）。调机态当前工位是装配工位（方案里的定义说了算）时，
    // 编辑器的图像格换成阶段板、画布格换成工步追踪面板；不注入 = 阶段板照样摆出来、动作条说「没接上」
    void setAssemblyHooks(AssemblyHooks hooks);
    AsmStageBoard* asmBoard() const { return m_pAsmBoard; }          // 20261010 ZJH 阶段板（用例与截图核对）
    AsmTracePanel* asmTracePanel() const { return m_pAsmTrace; }     // 20261010 ZJH 工步追踪面板（同上）
    AsmInspector* asmInspector() const;   // 20261011 ZJH Q2a-T8 检查器（同上；QPointer 取裸指针要完整类型，定义在 cpp）
    bool asmNodeView() const { return m_bAsmNodeView; }   // 20261021 ZJH Q17-P4 用例：装配工位中间此刻是不是节点工作区
    // ---- 20261011 ZJH Q3-T5 生产 A 面（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §2）----
    AsmDashboard* asmDashboard() const { return m_pAsmDashboard; }               // 20261011 ZJH 装配看板（用例与截图核对）
    TemplateStatusPanel* templateStatusPanel() const { return m_pTplStatus; }   // 20261011 ZJH 模板状态面板（同上）
    SideTabsPanel* sideTabsPanel() const { return m_pSideTabs; }   // 20261022 ZJH 界面 P1-b：右栏页签（用例看页、当前页）
    QStringList gridStations() const;   // 20261011 ZJH 生产网格摆了哪些工位（装配工位、记录工位不摆）；20261026 ZJH P2-e2：交的是格子键（多相机工位的副格「工位 · 相机」也在）
    // 20261109 ZJH G1（用户 11-09「界面这个和生产主界面显示不一致」）：生产网格此刻每一格标题条上那句（网格顺序、跨页全部，与 gridStations 一一对应）——
    // 直接从格子上读（单相机工位「工位 · 触发」、多相机副格「工位 · 相机 · 触发」、装配合格格「装配 · 相机 · 几个位置 · 触发」或来帧后那一句），
    // 不另算一套。组合根打开「界面」设计页时交给工位画面骨架画抬头（格数、标题照生产）
    QStringList gridTileTitles() const;
    // 20261015 ZJH Q12c-T3 模板状态的快照来源（组合根给：templateStatusSnapshot(方案, 注册表, recipes)；只读方案、不碰盘；20261102 ZJH 删 BV：末尾的品种参数 -1 去掉了）。
    // 第一次调时建模板状态服务（本窗口作父）接给两块面板（看板「当前品种的模板」与模板状态面板共用一份），读盘挪到服务的后台线程；
    // 再调 = 换来源（作废在读的那次）。取代原来的 setTemplateStatusFn（在界面线程读版本库）
    void setTemplateStatusSnapshotFn(std::function<TemplateStatusSnapshot()> fn);
    TemplateStatusService* templateStatusService() const { return m_pTplService; }   // 20261015 ZJH 用例等它读完（没接快照来源 = 空）
    // 20261011 ZJH 每件记录（桥的 recordReady，不经节流——节流每工位只留最新一条会漏件）：数模板节点的连续定位失败
    void noteTemplateRecord(const quartz::ui::RecordView& v);
    // 20261019 ZJH Q14e（设计 R3 / R5）：每件记录（桥的 recordReady，不经节流）记进函数图「最近 N 件」的趋势缓存；可见的函数图 100 ms 合并重画
    void noteTrendRecord(const quartz::ui::RecordView& v);
    const ExposeTrendStore& trendStore() const { return m_trends; }   // 20261019 ZJH Q14e：用例核登记与记录
    // 20261019 ZJH Q14g（R7）：用户界面文字此刻用哪种语言（启动时 = 程序装上的那一种；语言选择控件改它；换文档 / 换角色不变）
    const QString& uiLanguage() const { return m_strUiLang; }
    // 20261019 ZJH Q14g（R6）：换用户文字语言——写设置 ui/language（同系统设置那一项，程序文字下次启动换）、记审计、整批重建实例（开着的对话框关掉）；
    // 同一种不动。语言选择控件排队连到这里，用例直接调
    void setUiLanguage(const QString& strCode);
    int templateFailStreak(const QString& strStation, const QString& strNode) const;   // 20261011 ZJH 连续定位失败件数
    // ---- 20261011 ZJH Q3-T6 现场改模板（设计 §2.3）：生产态才接；过改参数权限与方案口令、记审计，模板制作页精简态盖住第 0–8 列 ----
    // 20261011 ZJH Q3 评审修正 X-1：按值传——入口信号带的是面板行缓存 / 格子成员里的字符串，过权限时（提权登录 → 换人 → 面板重摆、行缓存换新）引用会悬空
    void openInPlaceTemplate(QString strStation, QString strNode);   // 20261011 ZJH strNode 空 = 选这个工位第一条
    void closeInPlaceTemplate();                                                    // 20261011 ZJH 收起（切调机态、换人、换型时自动）
    QString inPlaceTemplateStation() const { return m_strTplInPlace; }              // 20261011 ZJH 正在现场改的工位（空 = 没开）

public slots:   // 20261007 ZJH 回到原来的槽段

    // 20260922 ZJH **窗口最小尺寸的最后一道防线**（用户 09-22：「退出按钮不见了」）。
    // 判据在纯函数 clampWindowMinimum（有单元用例）：最小尺寸永远不许超过屏幕可用区。
    // 为什么要在**窗口这一层**再兜一次，而不是只修属性面板那一处：顶大最小值的部件
    // 每次都不一样（09-20 是不省略的 QLabel，09-22 是 varMax=1e9 的数值框），
    // 逐个去追追不完；而后果每次都一样且极严重——窗口比屏幕宽、没有标题栏可拖、
    // 「退出」被推出屏幕外，用户只能去任务管理器杀进程。
    QSize minimumSizeHint() const override;

protected:
    void closeEvent(QCloseEvent* pEvent) override;   // 20260904 ZJH 关窗自动存（设计 §6.5）
    // 20261029 ZJH P3 终审修 F1（用户 10-29「退出键出屏幕了」）：上面那道兜底 09-22 起**从没生效**——顶层窗口的最小尺寸由 Qt 的
    // QLayout::activate 按布局自己的 totalMinimumSize() 写进去，不调本类重写的 minimumSizeHint()。改成：主布局不再自己定最小尺寸
    // （SetNoConstraint），本类在布局重算（LayoutRequest）与露面（Show）之后把钳过的最小尺寸写回去；超出屏幕的行在自己那一行里挤 / 截
    bool event(QEvent* pEvent) override;

private:
    void applyWindowMinimum();   // 20261029 ZJH P3 终审修 F1：把钳过（不超过所在屏可用区）的最小尺寸写回窗口；没变不写

private slots:
    void onStationSelected(const QString& strStation);  // 20261031 ZJH 左栏选了某个工位时调
    void onNodeSelected(const QString& strStation, const QString& strNode);  // 20261031 ZJH 左栏选了某个工位下的节点时调
    // 20260904 ZJH 缺陷 2：「启动/停止」按钮点击。按当前运行态调对应回调，失败弹框说明原因，最后刷新 TopBar 运行态展示
    void onToggleRun();
    bool confirmStartUntrained(const QStringList& lstUntrained);   // 20261102 ZJH P4-6：有没训练的模板工具时问「仍然启动 / 取消」（缺省取消）；交回真 = 仍然启动
    // 20261112 ZJH P1c S1：多模板里「启用着却没训练」的份——产线装参数会失败、线开不起来（不是「会一直判 NG」），所以只弹一颗按钮的拦截框、没有「仍然…」可点。
    // bSwitch 真 = 换型前（换过去装不起来），假 = 启动前。用例口子（setStartConfirmHook）两处共用
    // 20261112 ZJH 遗留修 2：换型前多一颗「停用这几份后切换」（缺省与 Esc / × 仍是取消）——点了交回真，调用方在目标配方里把这几份停用后照常换；启动前照旧一颗按钮、交回假
    bool showEnabledUntrainedBlock(const QStringList& lstBroken, bool bSwitch);
    // 20261015 ZJH Q13a-T3：按运行时此刻的状态刷新顶栏（运行态 chip 与启停按钮）、AppMode 忙
    void refreshLineState();
    // 20261015 ZJH Q13a-T3：产线此刻在不在跑（没给运行时 = 不在跑）
    bool lineRunning() const;
    // 20261015 ZJH Q13a-T3：顶栏启停命令完成（优雅停止的回调晚到）：失败弹框、停止后清告警与判定块、启动后标离线相机
    // 20261015 ZJH Q13a 评审 B-M6 / A-M9：按发出去的那条命令说失败（启动 / 停止 / 复位），不再按「原来在不在跑」猜
    void onLineCommandDone(vision::LineCommand eCmd, const vision::LineResult& res);
    // 20261015 ZJH Q13a 评审 B-I2：产线由停转跑 / 由跑转停（不论谁发起：顶栏、菜单、PLC、换型、重装）——停了清告警与判定块、起了标离线相机
    // 20261015 ZJH Q13d-T7：bKeepVerdict = 单次运行做完回就绪——判定块留着这一单的结果（不换成「已停止」）
    void onLineRunningChanged(bool bRunning, bool bKeepVerdict = false);
    // 20261015 ZJH Q13a 评审 B-C1 / A-I5：界面此刻能不能换型（受控没接管、忙、停机都不能）；不能时 *pWhy 写原因
    bool lineAllowsRecipeSwitch(QString* pWhy) const;
    // 20261015 ZJH Q13a-T5：点了运行态 chip——弹产线菜单（接管 / 交还 PLC / 复位 / 停机）
    void onRunChipClicked();
    // 20261015 ZJH Q13a-T5：下一条复位 / 停机命令（菜单用），失败弹框
    void submitLineCommand(vision::LineCommand eCmd);
    // 20261015 ZJH Q13a-T5：进调机之前——受 PLC 控制且没接管时问一句、接管（来源「进调机」，回生产态自动交还）；拒了 / 接不了返回假
    bool takeOverLineForSetup(const QString& strWhat);
    // 20260914 ZJH 用户 09-14 反馈重做：顶栏由「实时/单帧」两段改成一个按钮轮换三态，本槽接
    // TopBar::viewModeCycleClicked。顶栏只喊"用户要下一态了"，切成哪一态、能不能切在这里裁决——
    // 预览要把相机从检测链上抢走，那是会失败的，失败时按钮必须掰回真实的那一态
    void onViewModeCycle();
    // 20260914 ZJH 预览帧到达（PreviewBridge::framePosted，队列连接，已在界面线程）
    void onPreviewFrame();
    // 20260907 ZJH U1-c Task 3：「下一帧」——顶栏按钮与 N / → 两个快捷键共用这一个入口。arm 一次 StepGate
    // （放行下一条到达的记录）并启动超时轮询定时器；非单帧态直接返回（快捷键在实时态可能仍被按到）
    void onNextFrame();
    // 20260907 ZJH U1-c Task 3：m_stepTimer 的 100 ms 轮询（终审 M-6，原 250 ms）。armed 已被 onFlushed 消费掉
    // 就停表收工；满 1 s 仍没等到新帧（工位停了/相机断了）则回退显示最近一帧并在底栏说明原因（有缓存/无缓存
    // 两句不同的话，见实现），不让用户对着不动的画面干等
    void onStepTimeout();
    // 20260915 ZJH M8-T2（U-17）：检查项表双击了一行——过权限门、解析这一项的上下限键、弹小窗、写回、通知。
    // 生产态也允许：这正是 U-17 的意义（工程师不必进调机改一个限值）；操作员会被 PermGuard 弹登录框
    void onLimitEditRequested(const quartz::abi::CheckItem& item);

private:
    void applyRoleView();   // 20260915 ZJH M8-T3：按 PermGuard 当前角色挑画面上屏（20261019 ZJH Q14a：原 applyRoleLayout 从两套里挑一套，改成挑运行视图）
    void applyDesignerDoc(bool bClose);   // 20261019 ZJH Q14a：设计页的文档交给运行画面（先存）；bClose = 顺带关掉会话
    // 20260914 ZJH M1-T1（D1）：把界面摆成这一态该有的样子。两条路（用户点顶栏两段 / 别处程序化 setMode）
    // 都汇到这一个槽，界面才不会出现"从某一条路进来时少刷了一半"的分岔
    void applyAppMode(AppMode::Mode mode);
    // 20260914 ZJH 把部件按当前态 + 当前布局摆进网格。生产态吃用户那份布局，调机态用固定排法
    void applyPanels();
    // 20260922 ZJH 让调机态那块编辑区跟上当前工位。
    // **装载本身不由本窗口做**——FlowEditController::openStation 里有完整的草稿仲裁（脏了问三选一、
    // 同工位不重载、空工位与从机工位各自的处理）。本窗口只负责告诉它"用户现在要看哪个工位"，
    // 自己再判一遍必然与那边分叉。
    //
    // 但**要不要喊这一嗓子**得本窗口判：applyPanels 会被 applyRoleView（原 applyRoleLayout）调（挂在
    // PermGuard::userChanged 上，每次登录/注销都触发），而 openStation 在草稿干净时会重载一次、
    // 顺手清掉撤销栈。所以走 shouldReloadFlow 的判据：同一个工位、没强制，就一声都不吭。
    //
    // 三个时机：切进调机态（applyPanels）、左栏换工位（onStationSelected）、换方案（rebuildForNewSolution）
    // 20261006 ZJH 评审 m9：strDropHint 只在 bForce 时有意义——强制重读丢了草稿时底栏说的话（空 = 换型那句）；生产态欠着时一并记下
    void syncFlowEditorStation(bool bForce = false, const QString& strDropHint = QString());
    // 20260930 ZJH 调机界面改版（P1b）：**反方向**——用户在编辑区顶栏的工位下拉里换了工位，左栏跟过来。
    // 缺陷原貌：调机态里左栏的工位栏是藏着的，换工位只剩编辑区那个下拉一条路，而它从不回写左栏；
    // 判定块、五步导航、图集 / 上下限总表认的却都是左栏的工位——画布上是工位 2，判定块还在报工位 1 的 OK。
    // 改版把判定块摆到画布左上方之后，这个错位一眼就会误导人。
    // 做法与「点网格里的格子」那条路同款：左栏程序化选中（不回发信号）+ 走同一个 onStationSelected，
    // 之前先把 m_strFlowStation 记成新工位——编辑区已经装好了它，onStationSelected 开头的同步就不会回头再装一遍
    void onEditorStationSwitched(const QString& strStation);

    // 20260923 ZJH **"当前工位/当前节点"该问谁**——订正窗口收敛第②步留下的一个回归。
    //
    // 顶栏「模板设置」「标定」两个入口一直读 m_pRail 的选中。而第②步把 m_pRail 从调机态藏掉了
    // （左栏让位给工具目录），于是调机态里它们读到的是**进调机态之前**留下的陈旧选中，
    // 提示语还写着「先在左栏点一个节点」，而左栏根本没有那个列表——**按钮与提示都在说假话**。
    //
    // 真相按态分：生产态看左栏（那里确实有工位/节点栏），调机态看**画布**
    // （流程清单与画布双向同步，两者是同一个选中）。两个访问器把这条分支收在一处，
    // 免得每个入口各写一遍 if
    QString effectiveStation() const;
    QString effectiveNode() const;                      // 20261031 ZJH 当前节点：调机态问编辑区画布，生产态问左栏
    QWidget* panelWidget(const QString& strId) const;   // 面板 id → 部件，唯一的对应处
    // 20260914 ZJH Run 态"一个改参入口都没有"那条硬约束的**第二道**闸。第一道是把按钮藏起来
    // （TopBar::setEditEntriesVisible），但按钮不是唯一的入口——还有快捷键、右键菜单、以及将来某人新加的
    // 第三条路；藏起来的按钮也仍然可以被程序化 click()。返回 false 表示"这一次不许做"，调用方就地返回
    bool guardSetupOnly(const QString& strWhat);
    // 20260930 ZJH 调机界面改版 P2：「模板设置」的唯一实现（顶栏按钮 + 生产态左栏双击节点）。**不过 guardSetupOnly**——
    // 用户 09-30 要求生产界面能直接改模板；只过权限门（「改参数」），生产态进调机记一条审计。节点空串时只提示、不动
    // 20261111 ZJH S5：节点设置窗口已撤——它进调机态后把节点摆到模板页（模板页接得住）或回工作台选中它
    void requestNodeSetup(QString strStation, QString strNode);   // 20261027 ZJH P2-h4 评审 3：按值（左栏发的是它成员的引用，跨过闸门框与切态之后会变）
    // 20260925 ZJH A2：**身份不够就退出调机态**。挂两处：换人（PermGuard::userChanged）与构造末尾。
    // 缺陷原貌：注销只换一套画面、不离开调机态；启动又按上次的态恢复——于是会出现「操作员 + 调机态」，
    // 编辑器与属性面板都在，改动经 setParam 立刻热更新到产线。退出走 AppMode::forceMode（不落盘，
    // 不擦工程师存的偏好），并记审计、在底栏说清楚要怎么回来
    void enforceModeForRole();
    // 20260925 ZJH A5b：进调机态那一刻的「停用节点」快照，回生产态时与当前比，只提醒本次新停用的。
    // m_bSetupApplied 记上一次 applyAppMode 摆的是不是调机态（只在真的切换时比，重复摆同一态不比）。
    // m_strDisableWarn：最近一次比出来的那句提醒——注销导致的强制退出会在 enforceModeForRole 里再说一句，
    // 两句要合并，否则后一句把前一句盖掉，而那正是最该看见的场景（勾掉一个节点、注销、操作员开线）
    QStringList m_lstDisabledAtSetupEntry;
    bool        m_bSetupApplied = false;  // 20261031 ZJH 上一次摆成的是不是调机态
    QString     m_strDisableWarn;         // 20261031 ZJH 最近一次比出来的新停用节点提醒
    // 20260914 ZJH M1-T2：按 m_solution 当前内容重铺工位表/网格/左栏，并清掉旧方案的缓存与计数。
    // 构造期与换型成功后共用同一份实现——抄两遍必然分叉，而分叉的那一半是换型路径，它跑得远比启动路径少
    // 20260914 ZJH 真正把模式切过去。三态两两之间有六条路，所以写成"先退出旧态、再进新态"两段，
    // 而不是一个大 switch——揉在一起必然漏掉某条组合（退出预览要还相机、拉产线，这一步无论下一态是什么都得做）
    bool applyViewMode(StepGate::Mode target, QString* pErr);
    bool enterPreview(const QString& strStation, QString* pErr);  // 20261031 ZJH 进预览：让这个工位的相机脱离触发自由出图，失败写原因
    bool leavePreview(QString* pErr);  // 20261031 ZJH 退预览：清掉桥里压着的帧，把进预览时那台相机还回去，失败写原因

    // 20261006 ZJH 评审 m9：strDropHint = 编辑区强制重读时若丢了一份没生效的草稿，底栏说的那句话（空 = 换型那句「属于换型前的配方」）
    void rebuildForNewSolution(const QString& strDropHint = QString());
    void refreshRecipeCombo();   // 20260914 ZJH 重扫方案库并把下拉灌满，选中项对上当前方案
    void fillRecipeCombo();      // 20261015 ZJH Q13b：不重扫，按上一次扫出的表把下拉灌满（远程换型之后选中项跟上）
    // 20260922 ZJH 配方管理（用户 09-22：「主界面加载的流程没办法删除」）。
    // 20261027 ZJH P2-h1（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：由模态对话框（里面再开对比框、推送框、结果框，最深 5 级）
    // 改成调机态面板区的第 5 号子页（两栏：左配方表与动作、右对比 / 写入其它配方），确认 / 改名 / 口令从页上弹（2 级，D-a）
    void showRecipeManager();   // 切到配方管理页（打开时重扫方案库）
    void closeSettingsPage();   // 20261027 ZJH P2-h2：收起系统设置页、面板区露回来（返回 / 切态 / 切子页 / 换成没有设置权限的人）
    // 20261027 ZJH P2-h4：从生产态进调机的那道闸（同顶栏「调机」：进入调机能力、方案口令、受 PLC 控制时接管、审计、切态），
    // strWhat 进提示与口令框、strAuditKey 进审计（「调机态（…）」）。已在调机态直接放行。h5 合成一个闸门框时就改这一处
    bool enterSetupFor(const QString& strWhat, const QString& strAuditKey);
    void openImageSetItem(const QString& strStation, const QString& strImagePath);   // 20261027 ZJH P2-h4：图集双击（拿这张图试跑）
    void syncPageShortcuts();   // 20261027 ZJH P2-h2 评审 4：全窗口快捷键按此刻的态开关（系统设置页开着一律停）
    void ensureRecipePage();    // 20261027 ZJH 第一次打开时建页、接好按钮
    void reloadRecipePage();    // 20261027 ZJH 按扫出的表重铺配方表（选回原来那份）
    void syncRecipePageButtons();   // 20261027 ZJH 按钮可用性跟着选中项走
    void switchToForkedRecipe(int nRecipeNo);   // 20261027 ZJH 另存为之后「切过去」（页上排一拍做，不在按钮点击里当场整块重铺）
    void resetRecipePageRight();                // 20261027 ZJH 评审 3：右栏回提示、清结果一行（离页、离开调机态、换人）
    void dropStaleRecipeDiff();                 // 20261027 ZJH 评审 2：正在跑的配方换了 → 右栏的对比 / 推送作废
    // 20261024 ZJH P2-a4：配方下拉与方案下拉共用的那一份换型（权限闸 → 产线闸 → 草稿了断 → 确认窗 → switchTo）
    void requestRecipeSwitch(const vision::RecipeInfo& targetIn);
    // 20261024 ZJH P2-a4「＋ 新建配方…」：闸 → 「新建配方」框（照抄当前 / 全部用缺省）→ 建好换过去、底栏说号与 PLC 怎么换
    void showNewRecipeDialog();
    // 20261024 ZJH P2-a3 调机态左栏工位列表：按方案重灌（顶层本机工位 + 一句说明，选中当前工位；位置工位选它的装配工位）
    void refreshSetupStationList();
    bool stationEditAllowed(QString* pWhy) const;          // 20261024 ZJH 评审 A-4：现在能不能增删工位（受控没接管、产线忙拒；单次 / 停机放行）
    void onAddStationClicked();                            // 20261024 ZJH 「＋ 加工位」：闸 → 「加工位」框 → 组合根
    void openAddStation(bool bAlign);                      // 20261103 ZJH P5 开「加工位」框（bAlign = 类型先选好对位：「新建装配工位」入口走这里）
    void onRemoveStationClicked(const QString& strStation);   // 20261024 ZJH 「删除工位」：闸 → 确认 → 组合根
    void onRenameStationClicked(const QString& strStation);   // 20261024 ZJH P2-a5「改名… / 双击」：闸 → 「改工位名」小框 → 组合根
    // 20261025 ZJH P2-b2：底栏提示带「撤销这一步」（之后又做了别的——栈顶不是刚记的那一步——就说用顶栏一步步撤）；没有会话 / 没有可撤的只说提示
    void hintUndoable(const QString& strText, int nMs, bool bRecorded);
    QPointer<UndoSession> m_pFlushHookedFor;                  // 20261031 ZJH 已挂过「撤之前先落」钩子的会话，同一会话只挂一次
    // 20261025 ZJH P2-b5c：在等的装配标定（工位 → 发之前的那一份、发之前最近一次完成的请求号、开始等的时刻）
    struct PendingCalibUndo {
        AsmCalibUndoToken tok;         // 20261025 ZJH 发之前的标定文件与引擎变量
        quint64 nLastReq = 0;          // 20261025 ZJH 发之前最近一次完成的请求号（变了 + 是标定 = 这一次完成）
        qint64 nStartMs = 0;           // 20261025 ZJH 开始等的时刻（等太久放弃）
    };
    QHash<QString, PendingCalibUndo> m_mapCalibUndo;   // 20261025 ZJH 工位 → 在等的那一次
    QTimer* m_pCalibUndoTimer = nullptr;                // 20261025 ZJH 200 ms 看一次
    void pollCalibUndo();                               // 20261025 ZJH 看各工位的标定完成了没有
    UndoSession* varsUndoSession() const;               // 20261025 ZJH 此刻登记引擎变量 / 标定用的会话（调机态、不在撤 / 重做途中；否则空）
    QStringList siblingRecipePaths() const;   // 20261025 ZJH P2-b2：同一流程的其它配方文件（删工位会改写它们：撤销要逐字节写回）
    bool renameForUndo(const QString& strFrom, const QString& strTo, QString* pWhy);   // 20261025 ZJH P2-b2：撤 / 重做改名 = 经同一条组合根再改一次
    // 20261025 ZJH P2-b2b：自己换成了配方之后——调机态、同一方案（分层配方的同一流程）里换的登记成反向命令（撤销 = 切回原来那份），
    // 换到别的方案清栈（静默：调用方把「之前的撤销记录已作废」接在底栏提示后面）、生产态不登记（静默清栈）。
    // bForked = 照抄新建 / 另存为切过去（没存的改动随新配方走、旧配方盘上没有）：撤 / 重做切过去之后对齐到记下的快照，重做不把改动存回旧配方（评审严重 1）
    enum class RecipeStepOutcome { None, Recorded, ClearedOld };
    // 20261031 ZJH 登记一步配方切换，返回记上了、清了旧栈还是没登记
    RecipeStepOutcome recordRecipeStep(const QString& strText, const QString& strFromPath, const QString& strFromFlow, const QByteArray& baBefore, bool bForked);
    // 20261025 ZJH P2-b2b：撤 / 重做切配方：产线闸 → 线在跑拒 → 方案库里认得这份（同一方案）→ 编辑区草稿了断 → 按 policy 切过去（自己换的）→ bAlign 时对齐到快照。
    // 交回假 = 没切成（原因写 *pWhy）
    // 20261104 ZJH U3：strFlow 是「那份配方记下时挂的流程」（不是此刻开着的流程）——跨方案的那一步（新建方案）照样用它核「路径上还是不是那份」；
    // bSolution 真 = 这一步切的是方案（新建方案撤 / 重做）：在跑拒的那句指方案下拉
    bool switchRecipeForUndo(const QString& strPath, const QString& strFlow, const QByteArray& baAlign, bool bAlign,
                             vision::RecipeManager::UnsavedPolicy policy, bool bSolution, QString* pWhy);
    // 20261104 ZJH U3（用户 11-02 裁定，推翻 P2b-1 在新建方案这一处）：新建方案切过去之后——旧方案的步静默作废（跨方案不留旧步）；
    // 调机态、建之前开着一份分层配方（strFromPath / strFromFlow 都在）时登记一步反向命令：撤销 = 重新打开建之前那份（盘上版本：
    // 切过来时缺省「脏则存」已把没存的改动存回它）、重做 = 再打开新方案那份；新方案文件撤销后留在方案库。
    // 开机没有方案（临时空方案）、老的单文件方案、生产态：不登记。交回 Recorded / ClearedOld（旧栈有步、没登记）/ None
    RecipeStepOutcome recordNewSolutionStep(const QString& strText, const QString& strFromPath, const QString& strFromFlow);
    QString undoFlowIdentity() const;   // 20261025 ZJH P2-b2b：撤销认的「方案」= 分层配方的流程名；临时空方案、老的单文件方案交回空（换进换出都清栈）
    void refreshSetupFacts();   // 从方案与最近一条记录摘出五步导航要的那几个数
    void refreshSetupPanel();   // 按当前选中的那一步刷右栏（本切片是一句占位文字）

    // 20260907 ZJH 终审 I-4：「回到实时模式」这一整套动作抽成一个方法。原先它散在 onStationSelected（切工位）
    // 与 onViewModeToggled 的 else 分支（用户手动点回「实时」；该槽 09-14 已删，现在是 applyViewMode 回实时那一支）两处，各写各的六件事，已经出过两次不一致：
    // 前者漏了 setNextFrameEnabled(false)（顶栏「下一帧」按钮留在可点状态，点了却没反应），且解冻那句多带了
    // 一个 strPrev != strStation 的半条件（切回自己那一格时不解冻，格子永远冻着）。抽出来之后三处共用同一份
    // 实现，第三处是 onFlowChanged——当前工位的流程被整段替换时也必须回实时，否则格子已被 clearStation 清成
    // 黑屏、StepGate 还拦着，用户按「下一帧」也等不到东西（新拓扑的记录被旧模式的闸拦下）。
    // strStationToUnfreeze：要解冻哪一格。空串 = 不解冻任何格（调用方自己知道没有格需要解冻时传空），
    // 非空则一律解冻——不再判"是不是切到了别的工位"，回实时就意味着这一格不该再冻着
    // 20261029 ZJH 审核 S8：在预览态时先退预览（还相机）；还不回去就留在预览、底栏说原因、交回假（模式与顶栏不动）。交回真 = 已回到实时
    bool returnToLive(const QString& strStationToUnfreeze);
    // 20260907 ZJH T5 终审 D4：把"用这个工位最近一条缓存记录，把图像/判定块/检查项表/底栏摊开成它现在该有的
    // 样子"这段逻辑抽出来——onStationSelected 的缓存命中分支与解冻时的追上逻辑，此前是完全相同的一段代码，
    // 只是各自嵌在不同函数里；抽出来共用，以后要改这四处的顺序/字段不会漏改一处。20260907 ZJH U1-c Task 3：
    // 调用方增加到三处（切工位 / applyViewMode 回实时 / onStepTimeout 单帧超时回退）。
    // 20260907 ZJH 终审 F2：返回值改成 bool——真 = 这个工位有缓存、四处显示确实被摊开了；假 = 没有缓存，
    // 本方法一件事都没做。onStepTimeout 靠它把"工位无新帧，显示最近一帧"与"工位无可显示的帧"两句提示分开：
    // 原来无论有没有缓存都统一说"显示最近一帧"，而没有缓存时画面根本没变，这句话是在向操作员陈述一件没发生
    // 的事。另外两处调用方（切工位、回实时）忽略返回值——它们各自另有分支处理缓存未命中的情形
    bool replayStationFromCache(const QString& strStation);
    // 20260907 ZJH 复审 Minor①（F1 纵深防御第二道闸补全）：onFlushed 写 m_mapLatest 缓存之前、
    // replayStationFromCache() 里 setNodes 之前，都要用它核一遍"这条记录里的节点名，方案当前流程还认不认"——
    // 单独抽出来是因为两处原先各自核一遍容易漏改一处，且 replayStationFromCache 直接用缓存 setNodes 时
    // 原来完全没过这道闸。pDisplay 为空（只带计数不带显示包的记录）没有节点名可核，直接放行；查不到工位
    // （方案里已删掉它）按"不认得"处理，与原 onFlushed 那道闸行为一致
    bool nodesKnown(const QString& strStation, const vision::DisplayPack* pDisplay) const;
    // 20260907 ZJH U1-c Task 3：把一条记录摊到某个工位的**格**上——图像 + 迷你判定块 + 件号三件一起，
    // 因为它们必须同源（同 HalconView 终审 I3 / onFlushed 的 D4：屏幕上这张图与它旁边的判定不能来自不同帧）。
    // bThroughFreeze=false（onFlushed 逐工位喂格那一步）：格冻结着就整条跳过，三件一起停在冻结那一帧；
    // bThroughFreeze=true（单帧放行、超时回退、切工位/退出单帧后的缓存重放）：解冻 → showRecord → 再冻回去，
    // 因为 HalconView::setFrozen 只翻标志位不重画（该函数注释原文），不先解冻这一条根本画不上去
    void feedTile(const QString& strStation, const RecordView& vIn, bool bThroughFreeze);
    // 20261102 ZJH 第 2 刀 P3（对照 A8，原型的基准十字）：目标+对象位置的位置工位那一格叠上基准十字（拷一份显示包加三项图元；没有基准原样交回）
    RecordView withRefOverlay(const RecordView& v);
    void refreshRefMarks();   // 20261102 ZJH 位置工位 → 基准（与位置名）：至多每 500 ms 按装配状态重取一次
    // 20261026 ZJH P2-e2：按格子规划建网格并记下多相机工位的副格（rebuildForNewSolution 与 refreshGridTiles 共用）
    void applyGridTiles(const QVector<GridTile>& vecTiles);
    // 20261026 ZJH P2-e2b 这一格此刻是哪个工位的画面：合格格 = 这一帧的位置工位（还没来帧 = 键那个）；多相机副格 = 它的工位；其余 = 键
    QString stationShownOn(const QString& strKey) const;
    // 20261026 ZJH P2-e2b 评审 I1：合格格回到「还没来帧」（标题复位、忘掉此刻是谁）——换型重铺、流程改了清格子时
    void resetMergedTile(const QString& strKey);
    QString mergedFrameTitle(const QString& strKey, const QString& strStation) const;   // 20261026 ZJH 合格格来了这个位置工位一帧时的标题（不是合格格 = 空）
    QVector<GridTile> currentGridPlan() const;   // 20261026 ZJH 评审 m8：按此刻的方案算格子规划（触发文字照格子标题的口径）
    // 20261026 ZJH 评审 I3：多相机工位第一格那一份（主帧 + 主格的图元）——网格第一格、主弹窗、绑定的单工位画面控件共用；单相机工位原样
    RecordView mainTileView(const QString& strStation, const RecordView& v) const;
    // 20261111 ZJH 多路存图（历史）：把一条记录按网格同一个拆法（recordViewForTile）拆成各路（路名 + 那一路的记录视图），顺序 = 格子顺序；单路工位交空表。历史台账入账时调
    QVector<HistoryRouteSource> historyRoutesOf(const RecordView& v) const;
    void feedPopOut(StationPopOut* pPop, const RecordView& v);   // 20261026 ZJH 弹窗那一格（图 + 判定 + 件号；没帧清掉）
    // 20260907 ZJH U1-c Task 3：节点过滤器下发到某个工位那一格的 HalconView。原来图像区只有一个 m_pView，
    // 直接 m_pView->setNodeFilter() 即可；现在每格各有一个视图，"只显示选中节点的图元"这条过滤只对**当前
    // 选中工位**那一格有意义（其余格显示各自工位的全部图元）。工位不在网格里（超过 9 个被截掉的那些）时静默跳过
    void setTileNodeFilter(const QString& strStation, const QString& strNode);
    // 20260915 ZJH M8-T3 第二刀（U-15）：翻页后新一页的格子是新建的空格子——把缓存里各工位最近一条回放上去
    void onGridPageChanged(int nPage, int nPageCount);
    // 20260915 ZJH M8-T3 第二刀（U-15）：把一个工位弹成独立窗口（多显示器：拖到另一块屏上盯它）。已弹出的只是拉到前面
    void popOutStation(const QString& strStation);
    // 20260915 ZJH M8-T3 第三刀（U-01 控件库）：布局里的控件实例按需建（种类 + 绑定）、随记录喂、换布局时整批丢；
    // 按钮的动作在这里落地（启停 / 下一帧 / 确认报警）。knownSources 给编辑器的「添加控件」下拉：这个工位见过的结果键
    // 20261019 ZJH Q14a：按「视图/控件」编号缓存（两个视图里同号的实例是两个部件；换运行视图不重建，单工位画面里的 HALCON 窗口不用重开）
    QWidget* boundWidget(const QString& strViewId, const UiWidget& w);
    // 20261019 ZJH Q14d（设计 R8）：同上，指定宿主与键前缀（选项卡页、对话框里各一套实例）
    QWidget* boundWidgetIn(const QString& strPrefix, const QString& strViewId, const UiWidget& w, QWidget* pHost);
    // 20261019 ZJH Q14d：把一个视图的控件摆进一个宿主（选项卡页、对话框；内建面板只在主窗口，这里跳过——R7）
    void     placeViewInto(const QString& strPrefix, const UiView& view, FreePlacer* pPlacer, QWidget* pHost);
    // 20261019 ZJH Q14d（R6 / R9）：各选项卡视图按当前角色交页、页里摆控件（页变了先摘旧页的实例）
    void     refreshTabPages();
    // 20261019 ZJH Q14d：按键前缀摘掉实例（只摘表，不删部件：宿主删的时候它们跟着删）；连同它们里面选项卡页的实例
    void     dropInstances(const QString& strPrefix);
    // 20261019 ZJH Q14d：实例所在的对话框视图（不在对话框里返回空）
    static QString dialogViewOfKey(const QString& strKey);
    // 20261019 ZJH Q14d 评审 A-M2：实例所在对话框的键前缀「dlg:<视图>#<序号>」（不在对话框里返回空）
    static QString dialogPrefixOfKey(const QString& strKey);
    // 20261019 ZJH Q14d（R3）：实例所在的视图对当前角色只读
    bool     readOnlyKey(const QString& strKey) const;
    // 20261019 ZJH Q14d（R5）：对话框按钮点了（按键找回按钮：排队期间可能拆了）——开 / 提前 / 关对话框
    void     onDialogButton(const QString& strKey);
    // 20261019 ZJH Q14d（R5）：开一个视图的对话框（已开着就提到前面；在对话框里开的叠在那个对话框上）
    // 20261027 ZJH P2-h6（设计 2026-10-27-quartz-p2h-window-flatten-design.md 裁定 h-12）：不再开顶层窗口——在主窗口的视图栈上压一层
    // （盖住生产画面，顶上「‹ 返回 · 视图名」）；已在栈里的视图就退到它那一层（同一视图只开一个）；模态 / 非模态不再有区别
    void     openViewDialog(const QString& strViewId);
    // 20261019 ZJH Q14d（R9）：关对话框——bOnlyInaccessible = 只关当前角色不能访问的（换角色时），否则全关（调机态、换文档）
    // 20261027 ZJH P2-h6：关一层 = 连同压在它上面的一起退掉
    void     closeViewDialogs(bool bOnlyInaccessible);
    // 20261027 ZJH P2-h6：退掉第 nIndex 层及以上（删层、摘实例、露出下面那层或生产画面）。
    // 20261028 ZJH 评审 2：bUserClick = 人点的（返回 / 关闭）——新露出的那块挡一个双击间隔的鼠标（双击第二下不点穿到下面那层 / 生产画面）
    void     popViewLayersFrom(int nIndex, bool bUserClick = false);
    void     showCentral();                   // 20261027 ZJH P2-h6：中央区露哪一块（系统设置页开着不动；有层露栈顶那层；没有露面板区）
    // 20261019 ZJH Q14d 评审 A-I1：strHead 非空 = 只喂键以它开头的实例（连同它们里面选项卡页的：「tab:」+ strHead）
    void     feedBound(const QString& strStation, const RecordView& v, const QString& strHead = QString());
    // 20261019 ZJH Q14e（R2）：表格每格现算（参数取方案值、结果取那个工位最近一件；多值铺开）并交给控件
    void     refreshTable(TableWidget* pTable);
    UiTableCellValue tableCellValue(const QString& strExpose, int nDecimals);   // 20261019 ZJH Q14e：一格连的开放项此刻的字与悬停
    // 20261019 ZJH Q14e（R3）：函数图「本件的多个值」——每条曲线取那个工位最近一件这一项的那一串值
    void     refreshPlotValues(FunctionPlotWidget* pPlot);
    QString  plotCurveBlock(const ExposeBinding& b, const QString& strName);   // 20261019 ZJH Q14e 评审 B-D7：一条曲线连不了的原因（空 = 能画）
    // 20261019 ZJH Q14e（R3 / R5）：函数图「最近 N 件」——按趋势缓存重画（只画看得见的）；登记要记的项（摆面板、开对话框之后）
    void     refreshTrendPlots();
    void     registerTrends();  // 20261031 ZJH 按此刻的函数图重登趋势缓存要记的项
    // 20261019 ZJH Q14e（R7）：宿主底下的视图背景层（颜色与背景图）；pView 空 = 藏起（调机态）
    void     applyViewBackdrop(QWidget* pHost, const UiView* pView);
    // 20261019 ZJH Q14d 评审 A-I1：各工位最近一件补喂键以 strHead 开头的实例（新开的对话框显示之后、选项卡切到的那一页）
    void     feedLatestUnder(const QString& strHead);
    void     dropBoundWidgets();  // 20261031 ZJH 拆掉全部绑定控件实例并关掉开着的视图层（换文档 / 换语言前）
    // 20261019 ZJH Q14b：再带巡检工位（金标巡检巡哪个；别的动作不看它）。按钮经排队连接接进来（动作里可能开登录框 / 弹框）
    void     onBoundAction(const QString& strActionKey, const QString& strStation);
    // 20261019 ZJH Q14b（设计 R8）：把产线此刻的状态交给生产态的系统控件（执行控制 / 执行状态 / 接管开关）与动态按钮（启停、金标巡检）。
    // refreshLineState 末尾、applyPanels 摆完、精度体检忙闲变了时跑；没有实例时什么都不做
    void     refreshLineWidgets();
    // 20261019 ZJH Q14b：refreshLineState 收集的那一份事实（顶栏与系统控件同一份；没给运行时返回缺省）
    LineViewInput lineViewInput() const;
    // 20261019 ZJH Q14b 评审 A-M3：拿已经算好的状态刷（refreshLineState 用同一份事实，不再收集第二遍）
    void     refreshLineWidgetsFrom(const LineWidgetState& stLine);
    // 20261019 ZJH Q14b：系统控件此刻要的状态（没给运行时 = 全灰、说清楚）
    LineWidgetState lineWidgetState() const;
    // 20261019 ZJH Q14b（R6）：一颗金标巡检按钮此刻的样子（体检控制器的忙闲 + 这颗按钮的工位巡不巡得了 + 线在不在跑 + 上一次的结论）
    ActionButtonState patrolButtonStateFor(const QString& strStation);
    // 20261019 ZJH Q14b 评审 A-S1：这颗巡检按钮的工位在生产中巡不巡得了（空 = 能巡；缓存：工位表要解析方案，而运行画面刷得很勤）
    QString  patrolBlockOf(const QString& strStation);
    // 20261019 ZJH Q14b 评审 A-I1：执行控制「连续」那颗点了——nSeenCmd = 点的那一刻画的命令；与此刻的规则不同就不做、底栏说一句
    void     onRunControlClicked(int nSeenCmd);
    // 20261019 ZJH Q14c（设计 R7）：把方案此刻的开放参数（值、范围、可改、悬停）交给参数控件，连了开放参数的标签 / 灯跟着刷，
    // 连了开放结果的按各工位最近一件刷。接在 refreshLineWidgetsFrom 末尾（产线状态变、每件、心跳、摆完都到）；没有实例时什么都不做
    void     refreshExposeWidgets();
    // 20261019 ZJH Q14c：一个开放项名连到的项（缓存：要解析全方案的开放项；摆面板 / 换型 / 换文档时清）
    ExposeBinding exposeBindingFor(const QString& strName);
    // 20261019 ZJH Q14c：连了开放结果的标签 / 灯按一件的记录显示（pRec 空 = 这个工位还没有结果）
    void     showExposeResult(QWidget* pWidget, const ExposeBinding& b, const RecordView* pRec);
    // 20261019 ZJH Q14c（R2 / R3 / R5）：参数控件交上来的值——过「修改参数」能力（操作员弹登录框）、再核一次（找得到、没锁、不是从机、可控），
    // 与方案值一样不写，写进方案（审计、热更新「下一件起生效」）、读回改正后的值、底栏说一句、通知编辑器。参数控件经排队连接接进来
    void     onExposeEdited(const QString& strName, const QVariant& value);
    // 20261019 ZJH Q14b（R6）：绑定按钮「金标巡检」——巡检中再点 = 中止；工位空 = 精度体检工位表里的第一个；结论进底栏与按钮悬停
    void     onBoundGoldenPatrol(const QString& strStation);
    // 20261019 ZJH Q14b（R2）：执行控制「单次」那颗与运行态菜单「运行一次」共用
    void     requestSingleRun();
    // 20261019 ZJH Q14b（R4）：接管开关与运行态菜单共用的接管（要「接管产线」能力，操作员弹登录框）与交还（调机态里不交还）
    void     requestTakeOver();
    void     requestRelease();   // 20261019 ZJH 交还（与上一行接管成对）
    // 20261019 ZJH Q14b：接管开关拨了（真 = 想接管、假 = 想交还）；做完按运行时此刻的状态让开关回位（被拒就弹回）
    void     onTakeOverToggled(bool bWantOn);
public:
    QStringList knownSources(const QString& strStation) const;  // 20261031 ZJH 某工位最近一条记录里出现过的检查项来源（去重）
private:
    // 20260907 ZJH U1-a Task 4：旧版 updateRunButton()/runStateText()/updateStatusBar()/showStickyHint()/
    // layoutOverlayWidgets() 五个私有方法整体删除——按钮字样、运行态展示、计数/提示分别下放给 TopBar::setRunning()
    // 与 StatusFooter::setCounters()/showHint() 自己维护，窗口不再拼一整条状态栏字符串，也没有浮层需要摆位

    vision::Solution&              m_solution;
    const vision::ToolRegistry&    m_registry;  // 20261031 ZJH 工具注册表（只读）：建参数面板、读盘比方案、改参数时查工具规格
    TopBar*                        m_pTopBar = nullptr;  // 20261031 ZJH 顶栏
    RailBar*                       m_pRail = nullptr;    // 20261031 ZJH 左栏工位节点栏
    // 20260914 ZJH M1-T1（D1：三窗口收敛为一主窗口）。左右两栏按态换页，**中央 StationGrid 原地不动**——
    // 格子里存着每个工位当前那张图与冻结态，换态时重建一次全没了、切回来是一片黑，而用户切到设置的动机
    // 往往正是"我看到画面上有问题，去设置里看看"（设计 §3.4）
    // 20260914 ZJH 用户 09-14「界面编辑」：中央区从 QSplitter 换成 12 × 8 的 QGridLayout。
    // **两态共用同一个布局对象**，只是往里摆的东西不同（applyPanels）——这样切态时 m_pGrid 只是换格子位置，
    // 父子关系不动，它里面那个带 GL 上下文的视图不会被重新挂父（reparent 极可能触发上下文重建，
    // 那正是"切回来是一片黑"最直接的成因，设计 §3.4 要守的就是这条）
    QWidget*                       m_pPanelHost = nullptr;
    QGridLayout*                   m_pPanelGrid = nullptr;    // 20261031 ZJH 面板区的网格布局
    UiDoc                          m_uiDoc;                   // 20261019 ZJH Q14a：画面文档（缺省 = 检测出厂；取代 m_screenLayout / m_layoutSet 两套画面）
    // 20261104 ZJH 调机界面重排 P4：setUiDoc 收到的原样（读到的文件 / 没读到时的出厂 / 设计页交回的）。方案重铺时从它重新适配，不从已适配过的 m_uiDoc——
    // 出厂分了两代（没存过布局的新出厂 / 带左栏的老出厂），装配出厂两代共用：从适配过的装配出厂再换回检测会分不清是哪一代
    UiDoc                          m_uiDocSource;
    QString                        m_strRunView;              // 20261019 ZJH Q14a：此刻上屏的运行视图编号（applyPanels 按登录角色挑）
    FreePlacer*                    m_pFreePlacer = nullptr;   // 20261019 ZJH Q14a：生产态自由摆放（中央区改尺寸时重算，R13）
    SetupNavigator*                m_pNav = nullptr;          // 20261031 ZJH 调机态五步导航
    // 20260922 ZJH 窗口收敛第①步：调机态的流程画布与流程清单。
    // **本步只读不改**——把流程显示出来，编辑动作（加/删/连/重命名/应用到运行）仍然只在
    // FlowEditController 那条路上走，两条路并存。第①步任何时候出问题都能退回去，用户手上那条路全程是好的。
    //
    // 为什么中央区塞得下：applyPanels 切态时只 removeWidget + hide，**父子关系不动**，
    // m_pGrid 那个带 GL 上下文的视图不会被 reparent——设计 §3.4 守的就是这条。
    // 所以调机态不是"把实时画面换掉"，而是让它从"占满中央 7 列"改成"底带右半"，
    // 正是下面 m_pPanelHost 那条注释预料的「只是换格子位置」。
    //
    // （第①步时本窗口按值持有一份只读镜像模型 m_flowModel，与 FlowEditController 的 m_model 同款；第②步起该成员已删，
    // 模型就是 FlowEditController 的 m_model，部件由它交过来，见下一段。）当时的析构分析：成员在 ~QObject **之前**析构，
    // 也就是模型会比这两个部件先没——当时安全，是因为 ~FlowCanvas 只断连 + 屏蔽信号清场景，
    // 全程不碰 m_pModel（~FlowCanvas 里的注释逐行写明了它在防什么）。
    // 若将来有人给 ~FlowCanvas 加上读模型的代码，这条就不成立了，那时要么改持有方式、
    // 要么在模型析构之前先 setModel(nullptr)
    // 20260922 ZJH **窗口收敛第②步：调机态的流程编辑区，部件由 FlowEditController 交过来**。
    //
    // 第①步这里是本窗口自建的 FlowCanvas + FlowListView + FlowCanvasModel（只读镜像）。
    // 第②步改成**接管 FlowEditController 的那一套**，理由是：要让这块能真正编辑，就得有草稿仲裁
    // （脏了换工位问三选一）、应用到运行的半成功重试、本地试跑的世代号防陈旧——
    // 那 600 行逻辑已经在 FlowEditController 里打磨过一整轮，再实现第二份必然分叉。
    // 让它原地退化成"不露面的控制器"：逻辑与 31 条接线一行不动，本窗口只负责**摆**。
    //
    // 这几个指针**不拥有**部件。reparent **只发生一次**（setFlowEditor 那一刻，启动期），
    // 之后换态只动布局关系不动父子——设计 §3.4 守的正是这条（预览条里是原生 HALCON 窗口，
    // 反复 reparent 会出事）
    QPointer<FlowEditController>         m_pFlowEditor;              // 逻辑主人（两者都是 main() 的栈对象，用 QPointer）
    QPointer<SolutionGate>               m_pSolutionGate;            // 20261011 ZJH Q2c-T11 方案保护的界面闸（组合根持有）
    QPointer<TemplatePage>               m_pTemplatePage;            // 20261011 ZJH Q2c-T9：模板制作页（组合根建、本窗口只摆）
    QMetaObject::Connection              m_connTplParamSync;         // 20261111 ZJH 编辑器提交参数 → 模板页跟上（setFlowEditor 里接；再接一次先断这一条，不碰组合根接的别的 paramCommitted）
    QPointer<AsmWizardPage>              m_pAsmWizard;               // 20261011 ZJH Q2e-T6：新建装配工位向导（组合根建、本窗口只摆）；20261103 ZJH P5 六步页
    QPointer<AsmTrunkRail>               m_pAsmRail;                 // 20261103 ZJH P5 左栏对位主干（接六步页时本窗口建、认中央区作父，交给六步页驱动）
    QPointer<PrecisionCheckPage>         m_pPrecisionPage;           // 20261012 ZJH Q6-T7：精度体检页（组合根建、本窗口只摆）；第 3 号子页
    QPointer<UiDesignerPage>             m_pUiDesigner;              // 20261019 ZJH Q14a：界面设计页（本窗口第一次打开时建、认 m_pPanelHost 作父）；第 4 号子页
    QPointer<RecipeManagerPage>          m_pRecipePage;              // 20261027 ZJH P2-h1：配方管理页（第一次打开时建、认 m_pPanelHost 作父）；第 5 号子页
    QString                              m_strRecipeDiffRunning;     // 20261027 ZJH 评审 2：右栏那份对比是对着哪份正在跑的配方算的（规范路径）
    int                                  m_nSetupPage = 0;           // 20261011 ZJH Q2c-T9：调机态子页（0 工作台、1 模板制作）；20261011 ZJH Q2e-T6：2 新建装配工位；20261012 ZJH Q6-T7：3 精度体检；20261019 ZJH Q14a：4 界面设计；20261027 ZJH P2-h1：5 配方管理
    QWidget*                       m_pFlowToolBox = nullptr;   // 工具目录
    QWidget*                       m_pFlowCanvas  = nullptr;   // 流程画布（20260930 ZJH 改版后在中央下半）
    // 20260930 ZJH 调机界面改版：原先这里还有 m_pFlowList（流程清单，底带左 3 列），已删——
    // 清单改住 m_pFlowProps 那个页签容器的第三页「流程」，由编辑器自己装（FlowEditController::setPanelsDetached），
    // 本窗口不再单独摆它。**千万别再把它加回 applyPanels 的摆放名单**：那里会对每个部件 hide()，
    // 一个住在页签里的页被 hide() 之后，页签切到它也是一片空白
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」）：清单改住工具流程区（m_pFlowToolFlow）「列表」那一页（编辑器装），
    // 跟着工具流程区一起摆；同理别加进摆放名单
    QWidget*                       m_pFlowPreview = nullptr;   // 预览条 = 实时画面 + 试跑结果（20260930 ZJH 改版后是中央上半的大图）
    QWidget*                       m_pFlowBar     = nullptr;   // 编辑器顶栏（添加工具/试跑/应用/保存 + 提示区）
    QWidget*                       m_pFlowProps   = nullptr;   // 编辑器那份**可编辑**的属性面板（本窗口自己那份是只读的）；页签「参数｜结果｜流程」
    QWidget*                       m_pFlowToolFlow  = nullptr;   // 20261011 ZJH Q2b：工具流程（检测工位调机态左栏上半）
    QWidget*                       m_pFlowWorkspace = nullptr;   // 20261011 ZJH Q2b：工具工作区（检测工位调机态中间；预览条住在它里面）
    bool                           m_bInspectionLayout = false;  // 20261011 ZJH Q2b：此刻调机态摆的是检测工位的 MERLIC 两栏
    void placeSetupLayout();       // 20261011 ZJH Q2b：调机态（接管了编辑器）整套按工位类型摆——检测工位 MERLIC 两栏，装配工位原样
    QWidget* setupCoverPage() const;   // 20261011 ZJH Q2e-T6：此刻占满整块的子页（模板制作 / 向导；工作台 = 空）
    // 20261103 ZJH U4（11-02 裁定「模板就地」；用户 11-03「做粗定位模板要跳转模板制作界面，卡尺不用，应该统一」）：
    // 工作台选中的工具有模板（模板页接得住）→ 工作区那一格换成就地的模板页；选了别的 / 离开工作台 / 不在调机态 → 换回来
    void syncTemplateEmbed();
    void placeTemplateCell();          // 20261103 ZJH U4：按此刻的就地状态摆工作区那一格（模板页或工具面板；幂等）（20261103 ZJH S1a：选中图像源时下面 2 行摆图集带）
    // 20261104 ZJH P1 评审第 8 条：placeTemplateCell 的闸——正在摆（摆的过程中藏工作区会让正在敲的输入框交值、交值又经信号回来要摆）或在一次合批里时，
    // 再来的只记一笔，摆完 / 合批结束按最新状态再摆一次；真摆在 placeTemplateCellNow，样子没变（部件、格子、显隐都对）就不动网格
    void placeTemplateCellNow();       // 20261104 ZJH 真摆那一格（样子没变跳过）
    // 20261104 ZJH P3b：模板页的右栏交到整页右栏上块最前（参数面板跳过模板区已有的键）/ 收回模板页（参数面板列全）；幂等
    void setTemplateSideOnColumn(bool bOut);
    int  m_nCellHold = 0;              // 20261104 ZJH >0 = 正在摆或在合批里：再来的摆放只记一笔
    bool m_bCellPending = false;       // 20261104 ZJH 闸住期间有人要摆：放闸时按最新状态补摆一次
    int  m_nCellPlacements = 0;        // 20261104 ZJH 中间那一格真动过几回（用例看一次选中摆了几次）
    // 20261104 ZJH 一次操作里要连着改几样状态（换回工作区 + 选中别的工具、选中变了的几个跟随）：期间的摆放合成结束时一次（RAII）
    class CellBatch {
    public:
        explicit CellBatch(RunWindow* pWin);   // 20261104 ZJH 进合批：闸住
        ~CellBatch();                          // 20261104 ZJH 出合批：最外层那一个放闸，期间有人要摆就补摆一次
        CellBatch(const CellBatch&) = delete;             // 20261104 ZJH 不拷贝（闸只开关一次）
        CellBatch& operator=(const CellBatch&) = delete;  // 20261104 ZJH 不赋值
    private:
        RunWindow* m_pWin;                     // 20261104 ZJH 闸住的窗口
    };
    // 20261104 ZJH P1 评审第 8 条：换步骤页之前先让工作区（含就地模板页）里正在输入的框交值——行内数值框按回车那一路交、别的输入框失焦交；
    // 不先交的话，摆步骤页藏工作区那一刻失焦同步交值，交值又经信号回来摆那一格（重入）
    void commitBenchInput();
    // ---- 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §3、§4 P1）：检测工位调机态 左 3 / 中 7 / 右 2 ----
    // 右 2 列是整页右栏（SetupSideColumn）：上块选中图像源时装图像源页；下块是工作区说明栏整个交过来（「最近一次」在最前）。
    // 20261104 ZJH P2a：上块改装编辑器的参数面板（SideParamPanel：说明、未标定、图像源页、判定 / 专家 / 显示三组），一直露、标题跟着面板
    // 图集不在左栏页签里了：选中图像源时摆在中间工作区下方 (6,3,2,7)，工作区让成 (1,3,5,7)
    // 20261104 ZJH P3b：模板页就地摆着时中 6 / 右 3——模板页 (1,3,7,6)、整页右栏 (1,9,7,3)，模板页的右栏交到整页右栏上块（setTemplateSideOnColumn）
    bool benchSourceSelected() const;  // 20261103 ZJH 编辑区此刻单选的是不是图像源
    void syncBenchSelection();         // 20261103 ZJH 选中变了（或流程变了）：「最近一次」选中行、图集带该不该摆（变了才重摆那一格）；20261104 ZJH P2a：上块不再由这里露 / 藏
    void refreshRecentRuns();          // 20261103 ZJH 「最近一次」按工具流程那一份流程与简报重排
    void setSideTabsOnColumn(bool bOut);   // 20261103 ZJH 说明栏交给右栏（检测排法）/ 收回工作区（装配排法，「最近一次」藏：装配排法看上去不变）
    bool m_bImageSetPlaced = false;    // 20261103 ZJH 图集带此刻摆在工作区下方（placeTemplateCell 记；选中变了比它决定要不要重摆）（20261104 ZJH P3a：意思改成「图下那一条露着」）
    QPointer<ImageSetStrip> m_pImageSetStrip;    // 20261104 ZJH P3a：图下那一条图集带（交给工具工作区摆，跟着工作区走——编辑器先没了它跟着没：守卫指针；露不露归 placeTemplateCell）
    bool m_bImageSetOpen = false;      // 20261104 ZJH P3a：图集带展开着（整块图集面板摆在工作区下面；缺省收起，同原型 imgsetOpen: false）
    void setImageStripShown(bool bShown);   // 20261104 ZJH P3a：图下那一条露 / 藏（按此刻展开没有换按钮字）
    bool m_bSideTabsShownOnce = false; // 20261103 ZJH 说明栏第一次交到右栏时切到「最近一次」（之后人翻到哪页就停哪页）
    bool m_bTplEmbedded = false;       // 20261103 ZJH U4：模板页就地摆着
    bool m_bTplShowWorkspace = false;  // 20261103 ZJH U4：就地做时人点了「工具面板」：那一格摆回工作区（左上「‹ 模板」回来）
    int  m_nTplReturnPage = 0;         // 20261103 ZJH 整页做模板时返回到哪一页（20261103 ZJH P5：向导整页退了，恒回工作台 0）
    bool m_bTplBackToAlign = false;    // 20261103 ZJH P5 整页做模板是从对位六步页来的（页顶「返回对位」，回去还是那一步）
    bool m_bTplOpenFromAlign = false;  // 20261103 ZJH P5 showTemplatePage 这一次是对位六步页叫的（只在那一次调用期间为真）
    void refreshWizardEntry();         // 20261011 ZJH Q2e-T6：编辑器顶栏「＋ 新建装配工位」的显隐与字（20261103 ZJH P5：接了六步页 + 「编辑流程」能力才露；没有「继续」了）
    void wireWizardEntry();            // 20261011 ZJH Q2e-T6：编辑器顶栏入口 → 加工位框（编辑器与六步页谁先到都行，只接一次）
    void onNewAssemblyRequested();     // 20261011 ZJH Q2e-T6：点了入口：20261103 ZJH P5 开「加工位」框、类型选好对位
    void openAlignTemplate(const QString& strStation, const QString& strNode);   // 20261103 ZJH P5 六步页点了「训练 Mark」：整页模板页对准那一条、页顶「返回对位」
    // 20261103 ZJH P5 对位工位调机的三栏（设计 §5）：左栏工位列表 + 对位主干；中间六步页（⑥ 运行时下面摆阶段板与工步追踪）
    void placeAlignLeft();             // 20261103 ZJH P5 左栏与顶栏那一行（装配排法、接了六步页时）
    bool m_bAsmRunPlaced = false;      // 20261103 ZJH P5 中间此刻按「⑥ 运行」摆（六步页一行 + 阶段板 + 工步追踪）
    bool m_bHoldSetupPlace = false;    // 20261103 ZJH P5 重铺留在某工位的那一段里：调机态中间与左栏先不摆（左栏中途选回第一个工位那一下不翻排法，见 reloadStations）
    bool m_bHeldLayout = false;        // 20261104 ZJH P5 评审 4：上面那一段里挡掉过整套布局（applyPanels 摘光了部件，放开后要整套重摆）
    bool m_bHeldForce = false;         // 20261104 ZJH P5 评审 4：挡掉过强制摆中间
    bool m_bOpeningAsm = false;        // 20261104 ZJH P5 评审 1：placeSetupCenter 正在让六步页对着工位（换工位会先生效上一个工位的改动、那一跳重铺）
    bool m_bCenterRedo = false;        // 20261104 ZJH P5 评审 1：上面那一跳里重铺过——外层摆完 openStation 之后按此刻重摆
    QString m_strAlignTplOwner;        // 20261104 ZJH P5-2 对位工位就地开着模板时，开它的那个对位工位（空 = 没开；换工位 / 换一步就收）
    bool m_bAsmTplPlaced = false;      // 20261104 ZJH P5-2 上回按「就地开着模板」摆的中间（变了才重摆）
    QString m_strAlignTplStation;      // 20261104 ZJH P5-2 就地开着的那一条：位置工位（拒绝换卡时把卡的框选还原）
    QString m_strAlignTplNode;         // 20261104 ZJH P5-2 同上：Mark 节点
    int m_nAlignTplStep = 0;           // 20261104 ZJH P5-2 开它时在哪一步（AsmStep 的下标；画着笔时换步要退回这一步）
    bool m_bAsmCanvas = false;         // 20261104 ZJH P5-3 对位工位左栏切到了「画布」
    int m_nFlowModeBefore = -1;        // 20261104 ZJH P5-3 切到画布前工具流程是哪种看法（ToolFlowMode 的值；-1 = 没替它切过）——离开时还回去，检测工位不受影响
    bool m_bAsmStripInBar = false;     // 20261104 ZJH P5-3 六步步骤条已挂进编辑器顶栏
    QPointer<AsmStepStrip> m_pAsmStrip;   // 20261104 ZJH P5-3 评审：挂进顶栏的那条（归顶栏所有；六步页先没了也藏得了它）
    bool m_bAsmFlowClickWired = false; // 20261104 ZJH P5-3 评审：画布里点节点那条连接接过了
    void refreshPrecisionEntry();      // 20261012 ZJH Q6-T7：编辑器顶栏「精度体检」的显隐（接了体检页 + 「做标定」能力）
    // ---- 20261103 ZJH S1b：步骤条与步骤页（检测工位调机态）----
    // 步骤页与工作区共用中间那一格 (1,3,7,7)：placeTemplateCell 摆——步骤页开着时工作区 / 模板页 / 图集带摘下藏起（只 removeWidget，不换父）；
    // 编辑区选中一个工具（点流程框、点「最近一次」的行、插工具）就换回工作区
    void refreshStepBar();                  // 20261103 ZJH 按此刻的流程、简报、上下限总表、开放项重算六步，喂步骤条与运行步骤页
    void syncStepBarCurrent();              // 20261103 ZJH 步骤条当前步：步骤页开着亮那一步，否则亮选中工具所属的那一步
    void onStepClicked(quartz::ui::InspectStep step);   // 20261103 ZJH 点了一步（步骤条 / 运行步骤页的「去这一步」）：选中工具、展开工具库或摆步骤页
    bool showStepPage(QWidget* pPage);      // 20261103 ZJH 中间那一格换成这个步骤页（不在检测排法 = 假）；进判定页 = 按当前工位重建上下限总表
    void leaveStepPage();                   // 20261103 ZJH 中间那一格换回工作区 / 模板页（本来就没摆步骤页 = 不动）
    void syncSideStepNote();                // 20261104 ZJH P2b：整页右栏上块跟着步骤页——开着写「这一步没有工具参数」、关了回当前工具的参数
    // 20261104 ZJH P3d（设计 §4 P3「判定」：「判定」步骤和选中判定工具都开这一页）：摆判定页。strTool = 选中的判定工具（表里它的项排前、加粗，
    // 标题条露「工具页」，右栏上块照旧是它的参数）；空 = 步骤条 / 「设上下限…」进的（右栏写「判定这一页没有工具参数」）。摆不出来（不在检测排法）= 假
    bool showJudgePage(const QString& strTool);
    // 20261104 ZJH P3d：编辑区选中 / 点了一个工具（选中变了、在工具流程上点、点「最近一次」的行）——判定类工具开判定页（人点过「工具页」就看工作区），
    // 别的工具换回工作区；空 = 选中清空（判定页正按某个判定工具开着 = 改成步骤条进的样子，别的不动）。
    // 20261104 ZJH P3 评审第 8 条（裁定）：「判定类」只认判定（Judge）类型；计算 / 数据历史进它们的工作区（步骤条进判定页时它们的项排前、加粗）
    void followToolSelection(const QString& strNode);
    // 20261104 ZJH P3d：判定页的图——画最近一次（与 latestCheckItems 同一个取法：试跑认试跑、否则产线最近一条、再否则试跑），帧是那一次的图，
    // 没有就用工具页预览条此刻那张（调机图）；图上方写调机图是哪张、叠加是哪一次。refreshLimitSheet 每次重建都调（进页、试跑完、新记录、改参数）
    void refreshJudgeView();
    // 20261112 ZJH 走查修复二评审 I4 / B1：上面那份检查项的说明——来源（latestCheckItems 实际走的分支：试跑 / 产线最近一件）与缺值节点（旧值已作废的）。总表 / 步骤条建表时带上
    LatestMeta latestMeta(const QString& strStation) const;
    QVector<abi::CheckItem> latestCheckItems(const QString& strStation) const;   // 20261103 ZJH 这个工位最近一次的检查项（产线记录优先，没有用编辑器的试跑；上下限总表与步骤条共用）（20261104 ZJH P1 评审第 2 条：工具流程摆着的是试跑时认试跑）
    // 20261103 ZJH 上下限总表有几项、最近一次几项没过（判定那一步）；20261104 ZJH P3 评审第 4 条：与判定列同一口径（NG 才算没过）、缺值几项另交
    void stepLimitCounts(const QString& strStation, int* pnRows, int* pnFails, int* pnMissing) const;
    void wirePrecisionEntry();         // 20261012 ZJH Q6-T7：编辑器顶栏入口 → 第四页（只接一次）
    void onPrecisionRequested();       // 20261012 ZJH Q6-T7：点了入口：去第四页（唯一连接要求槽是成员函数，不能是 lambda）
    void onGoldenPatrolRequested(QString strStation);   // 20261012 ZJH Q6-T7：看板「金标巡检」：交体检页控制器跑第 1 步，结论回看板
    void onGoldenPatrolAbortRequested(QString strStation);   // 20261012 ZJH 评审 B-I3：看板「中止巡检」
    void abortPagePrecision(const QString& strWhy);     // 20261012 ZJH 评审 B-I3：页面发起的体检在跑就中止（离开调机态、没了权限）
    bool asmBriefOf(const QString& strStation, const QString& strNode, quartz::vision::NodeBrief* pOut) const;   // 20261011 ZJH Q2e-T6：卡槽卡片的简报（两块阶段板共用）
    void wireTemplateRouting();    // 20261011 ZJH Q2c-T10：编辑器与模板制作页都在时接上训练统一入口（谁后到谁调；重复调不重复接）
    bool requireSolutionUnlock(const QString& strWhat);   // 20261011 ZJH Q2c-T11：方案锁着就问口令；没过在底栏说原因（取消不说）
    void refreshProtectionMarks();                         // 20261011 ZJH Q2c-T11：顶栏「已保护」、编辑器顶栏方案名跟上
    bool saveSolutionNow(QString* pErr);                   // 20261011 ZJH Q2c-T11：当前方案立刻存盘（与关窗存盘同一个落盘入口）
    // 20260922 ZJH 上一次**自动适配画布**时用的工位。与 m_strFlowStation 分开记，
    // 是为了"只在真换过工位时适配"——否则每次登录 / 换态都会把用户自己缩放平移过的视角重置掉
    QString                        m_strFittedStation;
    // 20260922 ZJH 画布**此刻显示的**工位。空串 = 还没装过。
    // 有了它 reloadFlowView 才能判断"要不要真重装"，见 shouldReloadFlow 的两条理由
    QString                        m_strFlowStation;
    // 20260925 ZJH P1 复查 R1：**欠一次强制重载**。方案换过（换型、打开）时 rebuildForNewSolution 要求强制重载编辑区，
    // 但生产态编辑区不在屏上，syncFlowEditorStation 原先直接早退——这次要求就**丢了**：回到调机态只做非强制同步，
    // 同名工位判"不用重载"，画布与草稿仍是旧方案的拓扑，工程师一点「应用」就写进新方案。
    // 现在生产态收到强制要求时记下来，进调机态那一刻兑现
    bool                           m_bFlowReloadPending = false;
    // 20261006 ZJH 评审 m9：最近一次强制重读要求带的「丢了草稿时说的话」（空 = 换型那句）。生产态欠着时也要记住，进调机态兑现时用它
    QString                        m_strFlowDropHint;
    // 20260914 ZJH M1-T2：换型。QPointer 而不是裸指针——本窗口与 RecipeManager 都是 main() 里的栈对象，
    // 谁先析构由声明顺序决定，而那个顺序将来可能被人调整（本项目已经两次踩过"靠销毁顺序保命"的坑）。
    // QPointer 在对方没了之后自己变空，两种顺序下都对
    QPointer<vision::RecipeManager> m_pRecipes;
    QString                        m_strRecipeDir;  // 20261031 ZJH 配方目录：新建方案落盘、方案库重扫、读盘比对都按它
    // 20260914 ZJH 插件加载明细那句话（挂在方案 chip 的 tooltip 上）。存成成员是因为换型后要重新挂一次，
    // 而它的来源 records 是构造参数、那时已不在手边；插件是进程级的、换方案不会变，存一次够用
    QString                        m_strPluginSummary;
    // 20260914 ZJH 预览态。m_strPreviewStation 记的是**进预览时**那个工位——退出时要还的是它的相机，
    // 而用户在预览期间完全可能点了别的工位（左栏没被禁），拿 currentStation() 去还就会还错一台
    PreviewFn                      m_fnPreview;
    QPointer<PreviewBridge>        m_pPreviewBridge;  // 20261031 ZJH 预览帧桥（组合根持有，这里借用）
    QString                        m_strPreviewStation;           // 20261031 ZJH 进预览时的工位，退出时还它的相机
    // 20260914 ZJH 主从状态横栏 + 漏件取数口。横栏在生产/调机两态都在（它是整线状态，不属于任何一块面板）
    LinkStatusStrip*               m_pLinkStrip = nullptr;
    QWidget*                       m_pLineVerdictHost = nullptr;  // 20261026 ZJH P2-e1：整线条的宿主（带边距；显隐挂在它上面）
    ElidedChip*                    m_pLineVerdictBar = nullptr;   // 20261026 ZJH P2-e1：单机整线条（主从横栏上面；会让路的标签：长句不撑宽窗口）
    QStringList                    m_lstLineVerdictStations;      // 20261026 ZJH P2-e1：整线判定的参与工位
    quint64                        m_nLineVerdictGen = 0;         // 20261026 ZJH 评审 I2：此刻这一段的段号
    quint64                        m_nLineVerdictTotal = 0;       // 20261026 ZJH 评审 I3：这一段写过的最大累计（倒退的丢）
    int                            m_nLineVerdictStyle = -1;      // 20261026 ZJH 评审 M2：此刻的配色（-1 跟主题、0 NG、1 OK）
    std::function<quint64()>       m_fnMissed;                    // 20261031 ZJH 主从漏件数的取数口
    QWidget*                       m_pSetupPanels = nullptr;  // 20261031 ZJH 调机态右栏面板容器
    QLabel*                        m_pSetupHint = nullptr;    // 本切片只落容器，面板内容是 T3–T6
    QHash<QString, StationPopOut*> m_mapPopOuts;   // 20260915 ZJH M8-T3 第二刀：已弹出的工位窗口（关了自己从表里摘掉）
    QHash<QString, QWidget*>       m_mapBound;          // 20260915 ZJH M8-T3 第三刀：控件实例（id → 部件；20261019 ZJH Q14a：键是「视图/控件」）
    QHash<QString, QString>        m_mapBoundStation;   // 20260915 ZJH 单工位画面控件绑的工位（StationTile 自己不带）
    // 20261019 ZJH Q14d：一个选项卡视图实例的页
    struct TabHost {
        QPointer<TabViewWidget> pTab;               // 20261019 ZJH 选项卡视图实例
        QString                 strHostViewId;      // 20261019 ZJH 它所在的视图（页里不放自己）
        QHash<QString, FreePlacer*> mapPlacers;     // 20261019 ZJH 页视图编号 → 页宿主上的自由摆放器（以宿主为父，宿主删了跟着删）
    };
    QHash<QString, TabHost>        m_mapTabs;           // 20261019 ZJH Q14d：选项卡视图实例键 → 页（页里的选项卡视图不登记：只一层）
    // 20261027 ZJH P2-h6：生产画面里打开的视图层（自底向上）；栈部件与面板区、系统设置页并排在中央布局里，缺省藏着
    QStackedWidget*                m_pViewStack = nullptr;
    QVector<QPointer<ViewLayer>>   m_vecLayers;         // 20261031 ZJH 已打开的视图层（自底向上）
    int                            m_nDialogSeq = 0;    // 20261019 ZJH Q14d：对话框序号（同一视图关了又开，新旧窗口的实例键不撞）
    QString                        m_strUiLang;         // 20261019 ZJH Q14g（R7）：用户界面文字的语言（构造时取 i18n::current()）
    ExposeTrendStore               m_trends;            // 20261019 ZJH Q14e：函数图「最近 N 件」的趋势缓存（全速记、只记登记了的项）
    QTimer*                        m_pTrendTimer = nullptr;   // 20261019 ZJH Q14e：趋势图合并重画（100 ms 一次，单发）
    AlarmCenter*                   m_pAlarmCenter = nullptr;   // 20260915 ZJH 按钮「确认全部报警」用
    QString                        m_strLastPatrol;            // 20261019 ZJH Q14b：绑定按钮发起的上一次金标巡检的结论（控制器给的原文，写进按钮悬停；换型清掉）
    QHash<QString, QString>        m_mapPatrolBlock;           // 20261019 ZJH Q14b 评审 A-S1：巡检工位属性（空 = 第一个能巡的）→ 生产中巡不了的原因（空 = 能巡）；方案重铺 / 摆面板 / 接体检页时清
    QHash<QString, ExposeBinding>  m_mapExposeBinding;         // 20261019 ZJH Q14c：开放项名（折叠大小写）→ 连到的项；摆面板时清（回生产态、换型、换文档都经过它；开放项只在调机态改）、流程整段替换时清
    bool                           m_bExposeEditing = false;   // 20261019 ZJH Q14c 评审 A-1：正在写开放参数（登录框的嵌套事件循环里再来的丢掉）
    SetupStationList*              m_pStationList = nullptr;     // 20261024 ZJH P2-a3：调机态左栏工位列表（只在调机态摆）
    SetupSideColumn*               m_pSideColumn = nullptr;      // 20261103 ZJH S1a：调机态整页右栏（接了编辑器才建；只在检测工位调机态摆）
    StepBar*                       m_pStepBar = nullptr;         // 20261103 ZJH S1b：步骤条（接了编辑器才建，挂编辑器顶栏行首；只在检测排法露）
    JudgeStepPage*                 m_pJudgePage = nullptr;       // 20261103 ZJH S1b：判定步骤页（上下限总表换父进来；认中央区作父）（20261104 ZJH P3d：图在上的那一种）
    QString                        m_strJudgeTool;               // 20261104 ZJH P3d：判定页按哪个判定工具开的（编辑区选中判定类工具时；空 = 步骤条进的）
    bool                           m_bJudgeToolWs = false;       // 20261104 ZJH P3d：人点了判定页的「工具页」——这个判定工具看工作区（左上「‹ 判定」回判定页）
    StepPageFrame*                 m_pOutputPage = nullptr;      // 20261103 ZJH S1b：输出步骤页（编辑器的配方参数和结果页换父进来）
    RunReadyPage*                  m_pRunPage = nullptr;         // 20261103 ZJH S1b：运行步骤页
    QWidget*                       m_pStepPageOn = nullptr;      // 20261103 ZJH S1b：中间那一格此刻摆的步骤页（空 = 工作区 / 模板页）
    QVector<InspectStepInfo>       m_vecSteps;                   // 20261103 ZJH S1b：步骤条此刻的六步（点一步时按它去哪）
    StationEditUiHooks             m_stationHooks;               // 20261024 ZJH P2-a3：加 / 删工位交给组合根
    QVector<vision::RecipeInfo>    m_vecShownRecipes;            // 20261024 ZJH P2-a4：配方下拉此刻列的那几份（下标对它）
    QStringList                    m_lstSolutionKeys;            // 20261024 ZJH P2-a4：方案下拉此刻列的方案组（流程名；老格式 = 空串）
    std::function<QString()>       m_fnPlcRecipeHow;             // 20261024 ZJH P2-a4：PLC 怎么按号换型（组合根给）
    bool                           m_bNewSolutionOpen = false;   // 20261024 ZJH P2-a2 评审次要：「新建方案」框开着（开机那一拍与顶栏点击撞上时不叠第二层）
    StationGrid*                   m_pGrid = nullptr;   // 20260907 ZJH U1-c Task 3：图像区，每工位一格（替代原来的单个 HalconView* m_pView）
    VerdictBlock*                  m_pVerdict = nullptr;       // 20261031 ZJH 判定块
    VerdictBlock*                  m_pVerdictChip = nullptr;   // 20261021 ZJH Q17-P3：编辑器顶栏右侧的判定小块（m_pVerdict 的镜像；没接编辑器 = 空）
    bool                           m_bStepPagesInTabs = false;  // 20261021 ZJH Q17-P3：图集 / 上下限已挪进工具流程区页签（露不露归页签管）（20261103 ZJH S1a：图集改进工作台网格，露不露归 placeTemplateCell；上下限仍是页签）（20261103 ZJH S1b：上下限也不是页签了——进「判定」步骤页；真 = 两样都挪出了步骤面板）
    CheckItemTable*                m_pChecks = nullptr;   // 20261031 ZJH 检查项表
    StatsPanel*                    m_pStats = nullptr;    // 20260905 ZJH S2-b Task 4：统计面板；U1-a Task 4 起改嵌「统计」页签，不再悬浮
    PropertyPanel*                 m_pProps = nullptr;    // 20260907 ZJH U1-a Task 4：「参数」页签，构造后立刻 setReadOnly(true)——运行画面只看不改
    StatusFooter*                  m_pFooter = nullptr;   // 20261031 ZJH 底栏
    QElapsedTimer                  m_uptime;              // 20260925 ZJH A8：底栏「已运行」的起点
    void                           refreshFooterHealth();  // 20260925 ZJH A8：已运行 / 内存 / 时钟 / 停用 N，1 秒心跳里调
    void                           refreshCommLinks();    // 20260925 ZJH B3：通信那一格 + 断开超过 10 秒报警
    void                           refreshPersist();      // 20260927 ZJH ① 「存图」那一格 + 按段报警
    // 20260925 ZJH B6：闲置自动退回操作员（缺省关，见 08权限/IdleLogout.h）。10 秒一查：到预警线底栏倒数，到点降权
    void                           checkIdle();
    // 20260925 ZJH B6：这一次降权的原因（闲置到点时填，降权完清空）。enforceModeForRole 把它并进「已退回生产态」那句——
    // 那句提示在 logout 的调用栈里先写，闲置这边再写一遍会把它（以及并在里面的「新停用节点」提醒）盖掉
    QString                        m_strDowngradeReason;
    QMap<QString, StationCounters> m_mapCounter;  // 20261031 ZJH 各工位最近一次的累计计数快照：判超时报警、底栏回放计数用
    QMap<QString, RecordView>      m_mapLatest;   // 20261031 ZJH 各工位最近一条记录（翻页、换上屏时回放用）
    // 20261026 ZJH P2-e2：此刻网格的格子规划，与多相机检测工位的副格（工位 → 第二台起那几格；feedTile 把一条记录拆给它们）
    QVector<GridTile>                  m_vecGridTiles;
    QHash<QString, QVector<GridTile>>  m_mapExtraTiles;  // 20261031 ZJH 多相机检测工位的副格（工位 → 第二台起的那几格）
    // 20261026 ZJH P2-e2b 装配按相机合格：合格格（键 → 那一格：别名、每一帧的标题）与它此刻画的是哪个位置工位的帧（点格子选它、改模板改它、翻页重画它）
    QHash<QString, GridTile>           m_mapMergedTiles;
    QHash<QString, QString>            m_mapTileCurrent;             // 20261031 ZJH 合格格此刻画的是哪个位置工位的帧（格子键 → 工位）
    bool                               m_bRecipeSwitching = false;   // 20261026 ZJH 评审 I1：换型进行中（重装出口不刷网格：换完 rebuildForNewSolution 整个重铺）
    // 20260907 ZJH 评审修复轮 1 M3：原有 quint64 m_nTotal（跨工位累计总产量）连同 onFlushed 里只为算它才存在
    // 的局部变量 nBefore 一并删除——五区布局定稿后没有任何控件展示这个总数，是从旧版状态栏基串搬过来时的
    // 遗留死状态，见 onFlushed 里的详细注释
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    // 20260904 ZJH 关窗自动存的目标文件（终审 C1）：空串表示内建缺省方案，存回 Solution::defaultPath()
    QString                        m_strSolutionPath;
    // 20261015 ZJH Q13a-T3：产线运行时（setLineRuntime 注入；借用，组合根里它声明在窗口之后、先死——QPointer 兜底）。
    // 空 = 没人给窗口启停能力，此时 TopBar 隐藏启停按钮、也不显示运行态
    QPointer<vision::LineRuntime>  m_pLine;
    std::function<LineControlInfo()> m_fnLineCtlInfo;   // 20261015 ZJH Q13a-T5 产线控制服务的情况（可空）
    std::function<void(QMessageBox&)> m_fnStartConfirmHook;   // 20261102 ZJH P4-6：开线前确认框的用例口子（空 = 真弹）
    std::function<bool()> m_fnRealCameraProbe;                // 20261102 ZJH P4-2：本机有没有真相机（空 = 没有）
    bool                           m_bAppBusyByLine = false;   // 20261015 ZJH Q13a-T3 AppMode 的忙是不是产线运行时（优雅停止在等）置的
    bool                           m_bLineWasRunning = false;  // 20261015 ZJH Q13a 评审 B-I2 上一次刷新时产线在不在跑（判转变）
    bool                           m_bLineWasSingle = false;   // 20261015 ZJH Q13d-T7 上一次刷新时是不是单次运行（单次做完回就绪不清判定块）
    // 20260905 ZJH S2-b Task 4：统计源（setStatsProvider 注入）。空 = 没人给窗口统计能力，onCameraLinkChanged
    // 此时查不到 cameraStations 映射，直接跳过告警标红（同 m_fnStart 一套"三个/一个都为空则功能不可用"的纪律）
    std::function<vision::RuntimeStats()> m_fnStats;
    // 20260905 ZJH 相机 → 工位映射缓存：来自最近一次 m_fnStats() 的 cameraStations。onCameraLinkChanged 断线时
    // 用它找出该给哪些工位挂告警——决议：面板未显示时也可以直接现调一次 provider 拿最新映射，不依赖面板轮询
    QMap<QString, QStringList>     m_mapCameraStations;
    // 20260925 ZJH A8：此刻离线的相机 → 它最近一次的离线描述。顶栏相机 chip 按它汇总（见 FooterText::cameraChipOf）；
    // 换配方时清空（相机整套重建，旧名单作废）
    QMap<QString, QString>         m_mapCamOffline;
    // 20260925 ZJH B3（Ruling B3）：通信链路。组合根注入只读的查询（CommPool 的 state / 重连次数），
    // 本窗口每秒问一次；断开时刻由**界面第一次看到**的那一秒记（不动 04通信，精度约 1 s）
    std::function<QVector<CommLinkInfo>()> m_fnCommLinks;
    QHash<QString, qint64>         m_mapCommDownSince;   // 通道名 → 第一次看到它不在「已连接」的时刻
    QSet<QString>                  m_setCommAlarmed;     // 这一次断开已经报过警的（恢复后清掉，下次断开再报）
    // 20260927 ZJH ① 结果落库：状态快照的取法、点格子开设置的回调、报警记账（上一秒的计数与状态、各类上次报的时刻）
    std::function<vision::PersistStatus()> m_fnPersistStatus;
    QPointer<SystemSettingsPage>   m_pSettingsPage;      // 20261027 ZJH P2-h2：系统设置页（构造时建、与面板区并排在中央布局里，缺省藏着）
    bool                           m_bSettingsOpen = false;   // 20261027 ZJH 系统设置页开着（面板区藏着）
    // 20261027 ZJH P2-h3：挂进来的整页（设备 = 第 6 号子页）与进 / 离两个钩子
    struct HostedPage {
        QPointer<QWidget>     p;         // 页（组合根的栈上对象，比本窗口先析构：析构时自己从父对象摘掉）
        std::function<void()> fnEnter;   // 切进来
        std::function<void()> fnLeave;   // 离开
    };
    HostedPage                     m_devicePage;         // 20261031 ZJH 挂进来的设备页（第 6 号子页）
    SetupGateHooks                 m_gateHooks;          // 20261027 ZJH P2-h5：闸门框的钩子
    bool                           m_bGateHooks = false;  // 20261027 ZJH P2-h5：注入过（用闸门框）
    PersistAlarmState              m_persistAlarm;       // 20261031 ZJH 结果落库的报警记账
    // 20260907 ZJH U1-c Task 3：逐帧步进状态机（U1-c Task 1）。按值持有——它只有一个枚举 + 一个布尔 + 一个
    // 时间戳，没有 QObject 身份也不需要跨对象共享，指针只会平白多一次 new/delete 与一处空指针可能性。
    // 全窗口只有一份：单帧模式针对的是"当前正在看的这个工位"，切工位一律回实时（见 onStationSelected），
    // 不存在"A 工位单帧、B 工位实时"同时成立的状态，因此不必按工位各存一份
    StepGate                       m_stepGate;
    // 20260907 ZJH U1-c Task 3：单帧超时轮询（100 ms，终审 M-6 由 250 收紧，见 onNextFrame 处的推导）。
    // StepGate::timedOut 是"调用方拿当前时刻来问"的纯函数，
    // 自己不带定时器（StepGate.h 类头注释：不引入事件循环），必须由本类驱动。只在 arm 之后跑，判出超时或
    // 发现 armed 已被 onFlushed 消费掉就 stop——不做常驻 1 Hz 心跳那种无条件轮询，实时模式下它完全不跑
    QTimer                         m_stepTimer;
    // 20260907 ZJH U1-c Task 3：「下一帧」的两个快捷键（N 与 →）。存成员是为了能随模式 setEnabled——
    // QShortcut 一旦建立就会在 WindowShortcut 上下文里抢下按键，即使槽函数里判模式后什么都不做，实时模式下
    // 右方向键也已经被吃掉、传不到左栏列表/检查项表里做行内导航了。只在单帧态启用，实时态两个键行为照旧
    QShortcut*                     m_pScNextFrameN = nullptr;
    UndoSession*                   m_pUndoSession = nullptr;   // 20261025 ZJH P2-b：方案会话的撤销栈（组合根那一份）
    bool                           m_bOwnRecipeSwitch = false;   // 20261025 ZJH P2-b2b：这次换型是本窗口自己发起的（换型信号那头不当成远程换型清栈）
    QVector<QShortcut*>            m_vecUndoShortcuts;         // 20261025 ZJH P2-b：全窗口撤销 / 重做快捷键（只在调机态开着）
    void                           refreshUndoButtons();       // 20261025 ZJH P2-b：顶栏「↶ / ↷」按会话摆
    QShortcut*                     m_pScNextFrameRight = nullptr;  // 20261031 ZJH 「下一帧」的右方向键快捷键（只在单帧态开）
    // 20260913 ZJH H2 P2：SPC 存储与页签。store 接的是桥的 recordReady（每件都到），
    // **不是** onFlushed（那条每工位只留最新一条、100 ms 一次，会丢件）
    SpcStore* m_pSpcStore = nullptr;
    SpcPanel* m_pSpcPanel = nullptr;       // 20261031 ZJH SPC 页签面板
    // 20261109 ZJH CPK 统计 P1：数据层（接桥的 recordReady，同 SPC）、右栏页签「CPK」（布局面板 cpk，认 m_pPanelHost 作父）、
    // 调机态判定页下面的 CPK 设置（接了编辑器后进判定步骤页；没接时藏在中央区）
    CpkStore* m_pCpkStore = nullptr;
    CpkPanel* m_pCpkPanel = nullptr;               // 20261109 ZJH 右栏页签「CPK」
    CpkSettingsPanel* m_pCpkSettings = nullptr;    // 20261109 ZJH CPK 设置
    CpkSettingsPanel* m_pCpkSettingsAsm = nullptr; // 20261109 ZJH CPK 统计 P2：对位工位的 CPK 设置（六步页 ④ 页底）
    UndoSession* m_pCpkHookedFor = nullptr;        // 20261109 ZJH CPK 的撤销还原监听挂在哪个会话上（同一个只挂一次）
    // 20261109 ZJH CPK 统计 P3：独立统计页（与系统设置页并排在中央布局里、缺省藏着；开着时面板区藏起、它吃那份伸缩空间）
    CpkStatsPage* m_pCpkStatsPage = nullptr;
    bool m_bStatsOpen = false;                     // 20261109 ZJH 统计页此刻开着
    int m_nUndoDir = 0;                            // 20261109 ZJH 正在撤（+1）/ 重做（-1）/ 不在（0）：撤销闸据此看要撤的是哪一步（生产态只放行 CPK 步）
    // 20261109 ZJH CPK 统计 P2：一块 CPK 设置接上本窗口的提交与候选（三块共用一套：权限、撤销登记、通知页签同一条路）。
    // P3：bStatsPage = 统计页那一块——生产态也登记撤销（见 commitCpkStep）
    void wireCpkSettings(CpkSettingsPanel* pPanel, bool bStatsPage = false);
    // 20261109 ZJH CPK 统计 P2：一块 CPK 设置跟着这个工位（同一个不重填）、按「改参数」权限设只读
    void syncCpkSettingsStation(CpkSettingsPanel* pPanel, const QString& strStation);
    // 20261109 ZJH 方案里的统计项 / 规格变了（设置页改了、撤销、换配方、别处改参数之后）：数据层与设置页按方案重读
    void syncCpk();
    // 20261109 ZJH 设置页的一步：权限 → 核对栈外写入 → 写 → 登记撤销（调机态）→ 重读；交回写成没有。
    // P3：bStatsPage 真（统计页那一块）时生产态也登记——先核栈外写入（PLC / 远程写过就清栈，同进调机态那一次核对，只是提前），
    // 改前 = 写之前那一刻认得的方案，这一步只含这一格的 CPK 改动；不认编辑器的工位（撤它不切工位）
    bool commitCpkStep(const QString& strText, const QString& strMergeKey, const std::function<bool(QString*)>& fnWrite, QString* pWhy, bool bStatsPage = false);
    bool cpkOnlyNextStep(bool bUndo) const;        // 20261109 ZJH P3：要撤（真）/ 重做（假）的那一步是不是只差 CPK 两键的快照步
    void applyCpkShifts();                         // 20261109 ZJH P3：按系统页的班次设置（AppSettings）给页签数据层与统计页
    void refreshStatsUndo();                       // 20261109 ZJH P3：统计页的撤销 / 重做两颗钮按会话与态摆（生产态才露）
    AlarmPanel* m_pAlarmPanel = nullptr;   // 20260915 ZJH M3-T5：布局面板 "alarm"（缺省隐藏）
    LogPanel*   m_pLogPanel = nullptr;     // 20260915 ZJH M3-T5：布局面板 "log"（缺省隐藏）
    HistoryPanel* m_pHistoryPanel = nullptr;   // 20260915 ZJH M3-T4：布局面板 "history"（缺省隐藏）
    // ---- 20261010 ZJH Q1-13 装配工位 ----
    AsmStageBoard* m_pAsmBoard = nullptr;      // 20261010 ZJH 阶段板（只在调机态 + 装配工位时摆，占编辑器图像那一格）
    AsmTracePanel* m_pAsmTrace = nullptr;      // 20261010 ZJH 工步追踪面板（同上，占画布那一格）
    AssemblyHooks m_asmHooks;                  // 20261010 ZJH 组合根注入的钩子
    // 20261102 ZJH 第 2 刀 P3：一个位置工位那一格要画的基准（评审：原来是 QPair，取值靠 first / second）
    struct RefMark {
        assembly::AsmRefPose ref;   // 20261102 ZJH 基准（图像位姿）
        QString strPosition;        // 20261102 ZJH 位置名（十字旁的字）
    };
    QHash<QString, RefMark> m_hashRefMarks;    // 20261102 ZJH 第 2 刀 P3：位置工位 → 它的基准
    qint64 m_nRefMarksMs = 0;                  // 20261102 ZJH 上次重取基准的时刻（毫秒；0 = 还没取过）
    // 20261011 ZJH Q2a-T8 检查器：装配工位在调机态时加进编辑器右栏的页签容器（addTab 会把它挂到那个容器下面——
    // 编辑器先于本窗口销毁时它会跟着被删），所以用 QPointer，不赌销毁顺序
    QPointer<AsmInspector> m_pAsmInspector;
    // ---- 20261011 ZJH Q3-T5 生产 A 面 ----
    AsmDashboard* m_pAsmDashboard = nullptr;           // 20261011 ZJH 装配看板（布局面板 asmBoard；认 m_pPanelHost 作父）
    TemplateStatusPanel* m_pTplStatus = nullptr;       // 20261011 ZJH 模板状态（布局面板 tplStatus；同上）
    SideTabsPanel* m_pSideTabs = nullptr;              // 20261022 ZJH 界面 P1-b：右栏页签（布局面板 sideTabs；认 m_pPanelHost 作父）
    void refreshAlarmBadge();                          // 20261022 ZJH 界面 P1-b：顶栏报警徽标与右栏报警页签的条数（报警中心 changed 时）
    void onAlarmChipClicked();                         // 20261022 ZJH 界面 P1-b：点了报警徽标——切到右栏报警页；画面上没有报警页就弹小菜单
    TemplateStatusService* m_pTplService = nullptr;    // 20261015 ZJH Q12c-T3 模板状态服务（本窗口作父；没接快照来源 = 空，两块面板写「没接上」）
    TemplateFailTracker m_tplFails;                    // 20261011 ZJH 连续定位失败计数（只数模板条目里的节点）
    void followDashboardStation();                     // 20261011 ZJH 看板跟左栏选中的工位（装配 / 位置 / 记录 → 它的装配工位）
    void refreshTemplateWatch();                       // 20261011 ZJH 计数器关注的节点 = 方案的模板条目（不读盘）
    void notifyTemplatesChanged();                     // 20261011 ZJH 模板改了（训练 / 撤回 / 参数写了 / 换型）：两块面板重算
    bool solutionHasAssembly() const;                  // 20261011 ZJH 方案里有没有装配工位（出厂布局按它换）
    void openAsmTraceRun(QString strStation, quint64 nRunSeq);   // 20261011 ZJH 看板双击最近触发：切调机态看那一轮的工步（Q3 评审修正 X-1：按值传）
    QString m_strTplInPlace;                           // 20261011 ZJH Q3-T6 正在现场改模板的工位（空 = 没开）
    void refreshTemplateButtons();                     // 20261011 ZJH Q3-T6 有模板条目的工位格子露「改模板」
    ImageSetPanel* m_pImageSet = nullptr;      // 20260915 ZJH M3-T3：调机态第 ② 步「取图」的面板，只在那一步显示（20261103 ZJH S1a：接了编辑器后认中央区作父，选中图像源时摆在工作区下方）
    LimitSheetPanel* m_pLimitSheet = nullptr;   // 20260925 ZJH B8：调机态第 ④ 步「判定」的上下限总表，只在那一步显示
    QHash<QString, QVector<ItemStats>> m_mapImageSetStats;   // 20260925 ZJH B8：工位 → 最近一批图集统计
    // 20260925 ZJH B8：按当前工位重建总表（进这一步、换工位、图集跑完时）。
    // 20260925 ZJH P3 复查 R8：bKeepMeasured = 别处改了参数引起的重建——限值取方案现值，产线实测沿用开表时的快照
    // （SPC 一改限就清零，重新取就只剩一两件，开着的表不该跟着缩）
    void refreshLimitSheet(bool bKeepMeasured = false);
    // 20261102 ZJH P3-4（用户 11-01 现场走查第 11 条「开线后停在这一页不刷新」）：总表开着时当前工位来了新记录 / 编辑器试跑完——排一次刷新。
    // 最多 1 秒刷一次（离上次刷新不到 1 秒就排到满 1 秒那一刻，期间再来的合进去）；到点时有格子正开着输入框就再等（不冲掉正在敲的格子）；
    // 刷新沿用 bKeepMeasured（产线实测取开表那一刻的快照，同别处改了参数的重建）
    void scheduleLimitSheetRefresh();
    // 20261102 ZJH P3-3（第 10 条「判定入口难找」）：工作区结果页签右键「设上下限…」——按此刻的记录 / 试跑现建总表，有这个工具的项就切到
    // 「上下限」页、选中那一项、进下限格编辑；一项都没有不切页，编辑器顶栏说原因（先试跑一帧或开线）
    void openLimitSheetFor(const QString& strStation, const QString& strNode, const QString& strField);
    void addCpkToolField(const QString& strStation, const QString& strNode, const QString& strField);   // 20261110 ZJH P3 一键进 CPK：工作区右键「加入 CPK 统计」——一步写统计项（+ 节点判定限当规格），进撤销栈
    static constexpr int kLimitRefreshMs = 1000;   // 20261102 ZJH P3-4：总表跟着刷新的节流间隔（毫秒）
    QTimer* m_pLimitRefreshTimer = nullptr;        // 20261102 ZJH P3-4：排着的那一次刷新（单发；构造时建）
    QElapsedTimer m_tLimitRefresh;                 // 20261102 ZJH P3-4：上次刷新总表到现在（没刷过 = 无效）
    QHash<QString, LineValues> m_mapLineSnapshot;   // 20260928 ZJH ⑤b P7c：值 + 记录号 + 穴位数   // 20260925 ZJH P3 复查 R8：「工位|节点|检查项」→ 开表时的产线逐件值
    // 20260925 ZJH B8：接管了编辑器的调机态里，右栏下半摆谁——第 ②「取图」、第 ④「判定」步摆这一步自己的面板
    // （图集 / 上下限总表），其余步摆编辑器那份属性面板。原先一律摆属性面板，于是这两步的面板在真实布局里根本看不到
    // 20260930 ZJH 调机界面改版：判定块挪去左上，右栏不再分上下，两种面板都摆通高（0–7 行）
    void placeSetupRightColumn();
    // 20261010 ZJH Q1-13：调机态中央两格按当前工位摆（装配工位 = 阶段板 + 工步追踪；其余 = 预览条 + 画布）。bForce 见实现
    void placeSetupCenter(bool bForce);
    // 20261104 ZJH P5 评审 4：放开「重铺留在某工位」之后按挡掉的补摆（挡过整套布局就整套重摆，否则摆中间、带上挡掉的那次强不强制）
    void replayHeldPlace();
    // 20261104 ZJH P5-2 收起对位就地的模板页（只清状态、不重摆：调用方接着摆）
    void closeAlignTemplate();
    // 20261104 ZJH P5-3 左栏「主干 | 画布」：画布 = 主干栏只剩标题行、下面摆这个对位工位的流程画布（点节点进它的工作区）
    void setAsmCanvas(bool bCanvas);
    // 20261104 ZJH P5-3 六步步骤条挂到编辑器顶栏行首（同检测工位的步骤条那一行；编辑器与六步页谁先到都行，只挂一次）
    void wireAsmStripIntoBar();
    // 20261104 ZJH P5-2 评审 5：对位就地的模板上正在画掩模 / 负区域（画过笔）——换卡、收起、换一步都会丢掉笔画，拒
    bool alignTplHasStrokes() const;
    // 20261011 ZJH Q2a-T8 右栏页签里的「检查器」：装配工位加上（并换到这个工位），普通工位摘掉
    void syncAsmInspectorTab(bool bAsm, const QString& strStation, const assembly::AssemblyDef& def);
    bool m_bAsmPlaced = false;   // 20261010 ZJH 中央两格此刻摆的是不是阶段板
    // ---- 20261021 ZJH Q17-P4（设计 R4，方案 A）：点卡片 → 中间换成这个节点的工作区，「‹ 阶段板」回来 ----
    bool m_bAsmNodeView = false;                             // 20261021 ZJH 中间此刻是节点工作区（否则阶段板 + 追踪）
    QVector<assembly::AsmPosition> m_vecAsmShotPositions;    // 20261021 ZJH 图位此刻列的拍照位置（拍照工步才有）
    int m_nAsmShotChoice = 0;                                // 20261021 ZJH 选中的那个位置
    bool m_bInspectorInSide = false;                         // 20261021 ZJH 检查器已挂进工作区说明栏
    void setAsmNodeView(bool bOn);                           // 20261021 ZJH 切节点工作区 / 回阶段板（重摆中间）
    void resetAsmNodeView();                                 // 20261021 ZJH 只清状态与工作区的装配样子（不重摆；换工位 / 换布局时用）
    void refreshAsmNodeExtras();                             // 20261021 ZJH 节点工作区的图位选择、钉图与快速信息摘要
    QString m_strAsmPlaced;      // 20261010 ZJH 阶段板此刻显示的装配工位（没摆为空）
};

}
