#pragma once
// 20260923 ZJH **本类原名 `EditorWindow`，是一扇独立窗口；现在它不是了。**
// 窗口收敛（设计 D1：三窗口收敛为一主窗口）之后，它持有的那六个部件
// （工具目录 / 画布 / 流程清单 / 预览条 / 属性面板 / 工具栏）被 `RunWindow::setFlowEditor()`
// 接管去摆在运行画面的「调机」态里，本体一个像素都不显示。
// 它仍然是那些部件的**逻辑主人**：31 条接线、草稿仲裁、应用到运行、本地试跑全在这里。
// 改名就是为了让"它不是窗口"这件事在名字上看得见——叫 Window 会一直误导读代码的人。
//
// 20260907 ZJH U1-b Task 5（设计 §7 / E1 版面）：流程编辑——把 Task 2~4 的部件组装起来，
// 并把 U1-a 从运行画面移除的两条链（ROI 在图编辑、形状匹配训练）原样恢复到这里。三列版面：
//
// 20260909 ZJH U1-d Task 6（设计 §5.3，本类职责的一次收窄）：上面那句"两条链原样恢复到这里"到此为止——
// 本窗口现在**只管流程的拓扑**（拖工具、连线、应用到运行、本地试跑），一次图上交互都不发起。
//   训练 / 编辑掩模 / 编辑负区域 / 检视 / ROI 在图编辑 → `emit nodeSetupRequested(...)` 交给独立的
//   NodeSetupWindow（那边有一张静态工作图，可以反复试、产线跑不跑都不影响）。
// 三个窗口的分工从此是：运行画面 = 看产线现在跑成什么样；本窗口 = 改**拓扑**；设置窗口 = 改**一个节点**。
// 20260930 ZJH **上面这段分工已被用户推翻两次**：ROI 框选、训练、掩模 / 负区域都回到了调机态主界面的大图上就地做
// （用户 09-30「后面都用这种模式」），见下面前置声明处与类尾「大图上直接框选 / 就地训练」两段。设置窗口只剩多模板清单、
// 判定规则、换图这些主界面还没有的东西，由运行画面顶栏「模板设置」打开。
// 20261111 ZJH S5 评审 S3：节点设置窗口已整窗退役，上面几段里的「设置窗口」都指一个已不存在的东西；它的功能都搬进了主界面（规则表进工作区、穴位 / 模板包 / 标准形状进模板页、
// 判定总表 ±公差、调机图条「看第几个」），顶栏「模板设置」现在是进调机态并把节点摆到模板页 / 工作台。这几段只剩历史说明。
// 由此本类的预览条是纯"看一眼"的：ROI 确定/取消按钮不显示、区域编辑条保持隐藏、不接 HalconView 的
// roiEdited/roiEditCancelled——预览条上唯一还活着的交互是「冻结」（看本地试跑结果 ⇄ 回实时）。
// 左 ToolBox（拖工具）| 中竖向分割器 { FlowCanvas 画布 | PreviewStrip 预览条 } | 右 PropertyPanel（可编辑），
// 顶部 EditorToolBar（工位下拉 + 试跑/应用/保存/主题）。
//
// 20260907 ZJH 本窗口的核心状态是「草稿 vs 已应用」这一对：FlowCanvasModel 是用户正在改的**本地草稿**，
// Solution 里的 flow 才是**运行中真正生效**的那一份。两者只在「应用到运行」这一个动作里合流
// （replaceFlow 成功、且需要重建时 fnApplyTopology 也成功之后；仅版面变化不重建也会发）。所有"要不要提示先应用""能不能改这个节点的参数""关窗要不要问"
// 的判断都来自这一对的差异（m_model.dirty()），不为它另设标志位——多一个同义标志位就多一处会和事实分叉的地方。
// 20260907 ZJH 评审修复轮 1（I5 / Ruling 15）：`m_bRebuildPending` **不是** m_model.dirty() 的第二种说法，
// 它记的是另一个事实——「方案已改，但运行还没按它重建」。replaceFlow 成功而 fnApplyTopology 失败时，草稿与
// 方案确实一致了（dirty() 该为假），可运行没跟上，按钮还得亮着。硬把 dirty() 留成真来充当这个提示，会让
// askDraft 的「丢弃」承诺一个做不到的回退——丢弃后草稿内容与方案完全相同，什么都退不掉，方案还是会照常
// 落盘。两个事实各用一个标志，两处提示各说各的话。
//
// 20260907 ZJH 分层：本类只经 std::function 与信号槽拿外部能力（重建拓扑），不 include 10应用 的任何
// 东西；与 RunWindow 的既有约定一致（RunWindow::setRunControl 同款注入方式），窗口不认识 SolutionAssembler。
// 20260909 ZJH U1-d Task 3（注释订正）：原文这里还列着"软触发"这第二种注入能力，那是「试跑一帧 = 给产线发
// 一次软触发」时代的事。试跑改成本地执行之后 SoftTriggerFn 整条删除，本类现在只剩「重建拓扑」一个注入点，
// 试跑能力由自己持有的 LocalFlowRunner（07适配层，同样不认识 10应用）提供。
//
// 20260907 ZJH 生命周期：main.cpp 持它为单例，关闭 = 隐藏（WA_DeleteOnClose 显式关掉），openStation() 再次
// 显示时按传入的工位/节点重载。窗口隐藏期间 onFlushed 仍会被调用（记录流一直连着），届时只更新画布配色与
// 预览，代价可忽略，好处是重新显示时画面已经是最新的、不用等下一条记录。
#include "DisplayPack.h"     // 20260914 ZJH M1-T7c：m_vecLastBriefs（向导视图的结果列）
#include "FlowCanvasModel.h"
#include "FlowListView.h"    // 20260914 ZJH M1-T7c：向导视图
#include "LocalFlowRunner.h"   // 20260909 ZJH U1-d Task 3：本地执行器（成员指针 + onLocalRunFinished 的 LocalRunResult 参数要完整类型）
#include "NodeImageViews.h"    // 20260926 ZJH B5：预览「底图 | 输入 | 输出」的可切选项（currentImageViews 的返回类型）
#include "NodeRefCheck.h"      // 20260927 ZJH ② 复查 R1：newApplyRefErrors 的返回类型
#include "ExposeTypes.h"     // 20261015 ZJH Q13c-T3：开放项与开放结果的值（m_mapLastExposed）
#include "RecordView.h"
#include "RoiBase.h"       // 20261026 ZJH P2-d 评审 3：storedRoiShown 的返回类型
#include "Solution.h"
#include "ToolRegistry.h"
#include "UndoSession.h"   // 20261025 ZJH P2-b4a：就地会话一步的改前文件快照（FileSnap）
#include "PlcEdit.h"       // 20261101 ZJH P2：PLC 通道的表单、comm 段校验函数的类型
#include "SourceCameraEdit.h"   // 20261026 ZJH P2-c3：图像源页就地改相机的钩子（成员按值）
#include "ToolWorkspaceRows.h"   // 20261104 ZJH P3a：WsParamTab / WsModel / WsSideModel（图像源卡片的三格、右栏多出的两组）
#include "SetupImage.h"         // 20261102 ZJH 钉图 P1：setupImageFor 的返回类型（工位的调机图，模板页「当前帧」用）
#include "TouchSample.h"   // 20261012 ZJH Q5 easyTouch：取样会话记着最近一次建议（TouchProposal）
// 20260909 ZJH U1-d Task 6：原来这里还有 <QList> 与 <QVariantMap>——前者只给 m_lstMidSizesBeforeRoi 用，
// 后者只给控制器 ApplyRoiFn 钩子的 roi 形参用，两者随图上编辑那一整块移出后在本类里再无使用点，一并删除
#include <QPointer>   // 20261104 ZJH P3a：图像源页、相机卡片、工具流程视图的守卫指针
#include <QVariantMap>   // 20260930 ZJH 大图框选：beginInlineRoiEdit 的 roi 形参（上面那句删除的来由已不成立）
#include <QWidget>   // 20260922 ZJH 窗口收敛第③步：本类不再是窗口，见类头注释
#include <QString>
#include <QSet>      // 20260926 ZJH R16：m_setRunNames
#include <functional>
#include <memory>       // 20261102 ZJH m_pPick（unique_ptr）、试跑显示包与真发池（shared_ptr）

class QCloseEvent;  // 20261031 ZJH 前置声明：关窗事件
class QShortcut;   // 20261012 ZJH Q5：Esc 退出取样
class QLabel;       // 20261011 ZJH Q2b-T6：「图像源」页
class QTabWidget;   // 20260925 ZJH B2：右栏「参数｜结果」
class QSplitter;    // 20261031 ZJH 前置声明：独立窗口版面的分割器
class QTimer;   // 20260925 ZJH A8：改参自动重跑的去抖

namespace quartz::ui {

class SourceCameraPanel;   // 20261026 ZJH P2-c3：「图像源」页的相机区
class InfoTip;             // 20261103 ZJH S1a：「图像源」说明收进的 ⓘ
class SamplePanel;         // 20261027 ZJH A3-a3b：工作区说明栏「样本」页
class BatchRunner;         // 20261027 ZJH A3-a3b：从生产里挑图用的专用批跑器（组合根给）
struct BatchItemResult;    // 20261031 ZJH 前置声明：批跑逐张的结果，挑图回调用
struct ImageSetEntry;      // 20261027 ZJH A3：挑图逐张回调的形参
struct SampleCropParams;   // 20261027 ZJH A3：取图参数（07适配层/SampleCrop.h）
class SampleLibrary;       // 20261027 ZJH A3：样本库（07适配层/SampleLibrary.h）
class TrainRunner;         // 20261027 ZJH A4：送去训练的执行器（09界面/编辑器/TrainRunner.h）
struct SamplePanelState;   // 20261027 ZJH A4：「样本」页的状态（训练段由 fillTrainState 填）
class EditorToolBar;       // 20261031 ZJH 前置声明：编辑器顶栏
class FlowCanvas;          // 20261031 ZJH 前置声明：节点画布
class LiveParamsCommand;   // 20261011 ZJH Q2b-T3：makeLiveParamCommand 的返回类型
class HalconView;          // 20261111 ZJH 前置声明：大图视图（applyRouteBase 的形参）
class UndoSession;         // 20261025 ZJH P2-b：方案会话的撤销栈
// 20260909 ZJH U1-d Task 6：Task 4 里本窗口还持着 NodeSetupController / PreviewStripSetupView 两个指针（图上
// 编辑那四条链搬进控制器之后，编辑器仍是它的宿主）。本任务把宿主整个换成独立的节点设置窗口：编辑器**一条
// 图上交互都不再发起**，属性面板上那四个按钮与「在图上编辑」改成 emit nodeSetupRequested 转交出去（设计 §5.3）。
// 两个前置声明随之删除——本窗口的 .cpp 里已经没有任何一处用到它们的完整类型
class NodeResultView;   // 20260925 ZJH B2：右栏「结果」页
// 20260930 ZJH 用户 09-30「在图上编辑不再弹出这个框」：ROI 框选回到本类的预览条上直接做——控制器与画面适配器又由本类持有
// （起初只接 ROI 这一条链）。同日用户又说「点训练有弹出面板了，不用弹出了，后面都用这种模式」：训练 / 掩模 / 负区域也接上，
// 本类不再请人开节点设置窗口。上面 09-09 那段是当时删除它们的来由
class NodeSetupController;
class PreviewStripSetupView;  // 20261031 ZJH 前置声明：把预览条适配成设置控制器要的视图接口
class PreviewStrip;           // 20261031 ZJH 前置声明：预览条（大图）
class PropertyPanel;          // 20261031 ZJH 前置声明：右栏属性面板
class ToolBox;        // 20261031 ZJH 前置声明：左侧工具箱
class ToolFlowView;   // 20261011 ZJH Q2b-T4：工具流程视图
class ToolWorkspace;  // 20261011 ZJH Q2b-T5：工具工作区
class RulesPage;      // 20261111 ZJH S1：计算工具的规则表（节点设置窗口退役，搬进工作区）
struct FieldCand;    // 20261111 ZJH S1：规则表「插入字段…」的候选（rulesPickCandidates 的返回元素）
class SideParamPanel; // 20261104 ZJH P2a：整页右栏上块的参数面板
class ExposePage;     // 20261015 ZJH Q13c-T4：「配方参数和结果」页

// 20260922 ZJH **窗口收敛第③步：本类不再是 QMainWindow**（D1：三窗口收敛为一主窗口）。
//
// 它现在是一个**不露面的流程编辑控制器**：仍然持有画布/清单/工具目录/预览/属性面板/工具栏那六个部件、
// 仍然跑着那 31 条接线与全部草稿逻辑，但那些部件被 `RunWindow::setFlowEditor()` 接管去摆在调机态里，
// 本对象自己一个像素都不显示。
//
// 为什么连基类也要换掉，而不是留着一个"从不 show 的 QMainWindow"：
//   · 留着就是个随时可能被人 show() 出来的空壳（部件都不在里面了，摆出来是一扇白窗）；
//   · QMainWindow 带着 dock / 工具条区 / 状态栏那一整套本类已经用不上的机制；
//   · 名字里的 "Window" 会继续误导读代码的人——这一点下一步改名时一并解决。
// 换成 QWidget 而不是 QObject，是因为属性面板等子部件在交出去之前需要一个 QWidget 当父。
class FlowEditController : public QWidget {
    Q_OBJECT
public:
    // 20260925 ZJH B2（Ruling B2）：改名前查「同一流程的其它配方里，谁存着 工位/节点 的参数」。
    // 那些配方里的参数是按「工位/节点名」存的，改名之后它们对不上号，切过去时这个节点按缺省参数跑
    //（A3c 会提示「本配方尚未设定」）。不替用户迁移别的配方文件——点名、让他定
    void setRecipesHoldingNodeFn(std::function<QStringList(const QString&, const QString&)> fn) { m_fnRecipesHoldingNode = std::move(fn); }
    // 20260922 ZJH 注入"当前跑的是哪一份方案"的取法（见 m_fnCurrentPath）。main.cpp 在建完 RecipeManager 之后调
    void setCurrentPathProvider(std::function<QString()> fn) { m_fnCurrentPath = std::move(fn); }
    // 20260927 ZJH ② 复查 R2（K8）：换人（注销 / 闲置降权 / 另一人登录）时作废属性面板里被引用闸拦下的那次提交。
    // 编辑器那份面板从不 setReadOnly（可编辑是它的本分），降权后回调机态同工位也不重载——不由组合根叫一声，
    // 上一个人留下的红字和「仍然写入」会原样等着下一个人点
    void discardPendingParamForce();

    // 20260927 ZJH ③ P3（对照猫头鹰「试跑时输出默认只预览，外加一个开关」）：试跑通信，组合根注入。
    //   fnDryRun            —— 每次试跑请求造一份校验件（按方案 comm 段）；空 = 不注入，试跑照旧不碰通信
    //   fnOpenLive          —— 打开「试跑真发」时建试跑自有的真通道池（只建能主动去连的主站）
    //   fnProductionRunning —— 产线此刻在不在跑（在跑时一律只拦截，也打不开开关）
    //   bSlaveProcess       —— 本进程是从机：它的流程由主机推送，开关置灰
    void setTrialComm(TrialDryRunFn fnDryRun, TrialLiveOpenFn fnOpenLive, std::function<bool()> fnProductionRunning, bool bSlaveProcess);
    // 20260927 ZJH ③ P3：系统事件复位「试跑真发」（产线启动、换型、换人、退出调机、程序退出）：**先**撤销令牌（在途那一轮剩下的
    // 通信改走拦截）、再丢池、审计写原因（记在「系统（真发复位）」名下，原因里带打开它的人）。没开着就什么都不做
    // 20260930 ZJH P6d / P6f：原因分两份——strWhyAudit 进审计（照旧中文，裁定 P6-g），strWhyShown 上提示条（当前界面语言）。
    // 单参版本已删（P6f 调用方全换成两参）：一句原因两处用，英文界面下审计就混进英文
    void resetTrialSend(const QString& strWhyAudit, const QString& strWhyShown);
    // 20260927 ZJH ③ P3：程序退出前（事件循环已停）：复位并等在途的真发调用做完，最多 nWaitMs——真发的审计要在日志停掉之前写出去
    void shutdownTrialSend(int nWaitMs);
    bool trialSendOn() const { return m_pLive != nullptr; }   // 「试跑真发」此刻开着没有

    // 20261031 ZJH 构造：建全部部件与接线，方案与注册表由组合根持有，本类只引用
    FlowEditController(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strSolutionPath, QWidget* pParent = nullptr);
    // 20261102 ZJH 析构时先把交给属性面板的、捕获本对象的钩子清掉——本类的成员（m_model 等）先于子部件析构（子部件在 ~QWidget 里才删），
    // 子部件析构途中若再回调（名字探针、试跑值……）就是释放后使用
    ~FlowEditController() override;
    using ApplyTopologyFn = std::function<bool(const QString& strStation, QString* pErr)>;   // main.cpp：stopAll → build → … → startAll
    // 20260909 ZJH U1-d Task 3：原来这里还有 `using SoftTriggerFn` 与 setSoftTrigger——「试跑一帧」曾经是"给
    // 软触发工位发一次软触发，等产线把结果送回来"。整条已删除：试跑改成本地执行（LocalFlowRunner 在工作线程
    // 里直接跑一遍当前草稿），不再依赖产线在跑、也不再挑触发模式，那条注入自然没有存在意义。main.cpp 里
    // 对应的 editor.setSoftTrigger(...) 接线一并删掉
    void setApplyTopology(ApplyTopologyFn fn);
    void openStation(const QString& strStation, const QString& strNode = QString());        // 运行画面「编辑流程」带当前工位/节点打开
    // 20261010 ZJH Q1-13：选中一个节点（阶段板点卡片）。同一工位只选中、不重载（openStation 在草稿干净时会重载一遍、清掉撤销栈）；
    // 换了工位走 openStation 的草稿仲裁。属性面板随之显示这个节点
    void focusNode(const QString& strStation, const QString& strNode);
    // 20261027 ZJH P2-h4（设计 2026-10-27-quartz-p2h-window-flatten-design.md）：图集双击——选中这个工具、把这张图放进预览、按它试跑到这个工具
    // （原来拿这张图开节点设置窗口）。图按图像源那台相机的名字做成帧（多相机工位挑得中）；图像源读文件 / 文件夹、装配工位、图上正在编辑、
    // 试跑进行中都不跑，pWhy 写原因。返回真 = 已派工
    bool trialOnImage(const QString& strStation, const QString& strNode, const QString& strImagePath, QString* pWhy);
    // 20261010 ZJH Q1-13：当前工位的结构锁（装配工位的主干：非空 = 锁着，内容是给人看的原因）
    QString structureLock() const { return m_strStructLock; }
    ToolWorkspace* workspaceForTest() const;   // 20261027 ZJH P2-h4：用例取工作区（20261104 ZJH P3 评审第 5 条：成员改成守卫指针，定义挪进 .cpp：这里只有前置声明）
    // 20260909 ZJH U1-d Task 3：预览条此刻显示的那一帧（可空）。原来给 Task 6 的节点设置窗口当"初始工作图"用
    // （20261111 ZJH S5：窗口撤了，现在组合根的标定向导取底图等处仍用它）。只读访问器，
    // 不改任何状态；帧本身是 shared_ptr，取出来的这一份会把池块多钉住一会儿
    abi::FramePtr previewFrame() const;
    // 20261102 ZJH P3-4（用户 11-01 现场走查第 11 条「上下限页不认试跑」）：这个工位最近一次本地试跑的检查项（节点名与来源已换成方案名）。
    // 编辑器此刻不在这个工位、或换工位后还没试跑过：空。运行画面的上下限总表在工位没有产线记录时用它代替
    QVector<abi::CheckItem> trialCheckItems(const QString& strStation) const;
    // 20261112 ZJH 走查修复二评审 B1：trialCheckItems 里「没有这一轮的值」的节点（方案名）——单节点 / 运行到此这类不是整条跑的结果并进上一次整组的检查项时，
    // 没重跑的节点若来历不新鲜（上游改过、换过图、同名新节点、没有可比的来历）或这轮跑了却没出项，它的项被改成缺值（dValue = NaN、不合格），节点名记在这里。
    // 总表据它给「缺值」写原因、「± 公差」置灰；读数标红据它跳过（缺值不是不合格）。条件同 trialCheckItems
    QSet<QString> trialNoValueNodes(const QString& strStation) const;
    // 20261104 ZJH P1 评审第 2 条：工具流程此刻的结果（流程框 / 清单 / 步骤条定位、测量那几步用的那份简报）是不是这个工位那一次本地试跑的——
    // 试跑落地时置真；产线记录真把简报换掉（不在本地结果态、没钉调机图）或换工位时置假。运行画面的判定那一步与上下限总表按它认试跑（与别的步同源）
    bool briefsFromTrial(const QString& strStation) const;
    // 20261104 ZJH P3d（设计 2026-11-03-quartz-field-layout-design §4 P3「判定」：图在上 = 调机图 + 最近一次的叠加）：这个工位最近一次本地试跑的显示包
    //（叠加图元与检查项，节点名是草稿名；条件同 trialCheckItems：编辑器此刻在这个工位、试跑过——否则空）。运行画面判定页的图用它画叠加
    std::shared_ptr<const vision::DisplayPack> trialDisplay(const QString& strStation) const;

    // ---- 20261102 ZJH 钉图 P1（用户 11-02「还是不对每次都要运行，但是一运行图像就变了，模板之所以叫模板就是在固定的一张图上做所有工具」）----
    // 每个工位在调机里有一张**调机图**，钉住：编辑器的本地执行（试跑一帧、运行到此、只运行此节点、改参自动重跑、在图上画前的自动试跑、
    // 训练 / 掩模后的自动运行；图集双击除外——它本来就是指定一张图跑）一律在它上面跑，图像源不从盘上取下一张、相机来源也不拿新帧。
    // 只有人点才换（预览条那一排的「‹ 上一张」「下一张 ›」「从文件打开…」「用最新一帧」，模板页的翻图 / 从文件打开也走这里）：
    // 换图写进图像源的隐藏参数 setupImage（一步撤销，记进配方），换完在新图上整条跑一遍（通信只拦截）。
    // 进工位时按 ① 这个工位本次调机里已钉的 → ② 图像源记下的（读不到在芯片上说、往下退）→ ③ setupImageOf（图像源自己的图 / 最新的帧）定；
    // ③ 定出来的不写参数（只是点进来看看不弄脏配方）
    // 运行画面格子帧的取法（组合根注入 RunWindow::currentFrame）：「用最新一帧」与 ③ 要它；空 = 只看编辑器收到的记录帧
    void setRunFrameProvider(std::function<abi::FramePtr(const QString& strStation)> fn) { m_fnRunFrame = std::move(fn); }
    // 「从文件打开…」选一张图（strStartDir = 起始目录）：交回绝对路径，取消交回空。组合根弹文件框；用例注入，不弹
    void setPickSetupImageFn(std::function<QString(const QString& strStartDir)> fn) { m_fnPickSetupFile = std::move(fn); }
    // 工位的调机图（模板页「当前帧」走这里）：按上面 ①②③ 定；图按图像源的「转灰度」交（模板在图像源输出的那张图上建）；
    // 来源 Pinned、strLabel = 芯片上那句；没有图时 pFrame 空、strLabel 说为什么
    SetupImage setupImageFor(const QString& strStation);
    // 20261111 ZJH S2 修（评审重要 2）：第二个起的文件 / 文件夹来源图像源各钉住的帧（节点名 → 帧），给模板页穴位示教填 LocalRunRequest::mapPinFrames（同编辑器试跑那一路）
    QHash<QString, abi::FramePtr> secondaryPinFramesOf(const vision::Flow& flow) { return secondaryPinFrames(flow); }
    // 把调机图换成盘上这张（模板页翻图 / 从文件打开走这里）：只换编辑器正打开的那个工位（别的工位交回假、*pWhy 说原因）
    // 20261104 ZJH P5-4：编辑器开着对位工位时，它名下的位置工位也能换（见 pinSetupFrameFor）
    bool pinSetupImageFile(const QString& strStation, const QString& strFile, QString* pWhy);
    // 20261104 ZJH P5-4（用户 11-04「这个图像源都没有怎么做」）：对位工位调机时编辑器停在主干上，位置工位的调机图由六步页卡上「拍」换——
    // 这一帧深拷贝、存成配方资产 PNG（同「用最新一帧」），写进它图像源的 setupImage。只认编辑器此刻的工位、或它名下的位置工位（assemblyOwner 对得上）：
    // 位置工位的流程不在画布上，直接写方案（接了会话撤销栈记一步，撤销 / 重做按参数里记的那张重定）。换了发 setupImageChangedFor
    bool pinSetupFrameFor(const QString& strStation, const abi::FramePtr& pFrame, QString* pWhy);
    // 20261111 ZJH 这台相机所在那一路此刻钉住的调机帧（标定向导取底图用；与选中哪个节点无关）：第一路 = 第一路的主调机帧且它的相机名与所问相机一致；
    // 第 2 路起的相机路 = 这一路钉的帧（secondaryPin；只认编辑器此刻的工位）。工位不是多相机工位 / 工位里没有这台相机 / 那一路没钉到图 / 来源不明（帧没有这台相机的名字）= 空。
    // 不自己去钉新的主调机图（只看已钉的）；相机路第一次被问到时会从产线最新帧里挑它的一帧钉住（与试跑、看图同一处）
    abi::FramePtr setupFrameOfCamera(const QString& strStation, const QString& strCamera);
    abi::FramePtr setupFrameOf(const QString& strStation);   // 20261104 ZJH P5-4 这个工位此刻定下来的调机图原图（来自盘上一张；不转灰度、不刷芯片、不自动钉产线帧；六步页小图 / 拍没拍到用，没有为空）
    bool ownsPosition(const QString& strStation) const;      // 20261104 ZJH P5-4 是编辑器此刻那个对位工位名下的位置工位
    // 20261104 ZJH P5-5（用户 11-04「没办法像检测一样选自己的文件」）：名下位置工位的图像来源——相机 / 图片文件夹 / 单张图片（同检测图像源的「图像来源」与「图片路径」）。
    // 读：第一个图像源的 source（缺键 = camera）与 imageFile（展开前的原文）；没有这个工位 / 图像源交回假
    bool positionImageSource(const QString& strStation, QString* pSource, QString* pPath) const;
    // 写：只认名下位置工位、要改参数权限；source 只认三种，读盘来源要给路径。一次写 source / imageFile 并清掉 setupImage（换了来源调机图按新来源重定：
    // 不然相机拍的那张资产还算调机图）——一步撤销；运行欠一次重装（同改流程：产线在跑停手 1.5 s 跟上，停着等「启动」）。值没变不写；换了发 setupImageChangedFor
    bool setPositionImageSource(const QString& strStation, const QString& strSource, const QString& strPath, QString* pWhy);
    // 20261104 ZJH P5-5 读盘来源的「拍」：图片文件夹换到下一张（按名字排、到头回第一张）钉成调机图；单张图片重读那一张。
    // 只认名下位置工位与编辑器此刻的工位；相机来源交回假（那条路在组合根：预览单抓一帧）。*pMsg 说换到了哪张 / 为什么没成
    bool grabDiskSourceFor(const QString& strStation, QString* pMsg);
    // 20261107 ZJH S2（用户 11-07「产品上是两个 mark，不是直接拍一次就搞定了吗」）：一拍组——同一台相机、同一侧、同一种安装与取图来源的几个位置工位
    // （分组见 assembly::asmShotGroups）调机「拍」只取一次图、分别钉、合成一步撤销。相机帧由组合根取（同 P5-4：产线在跑给最近一帧、bFromLine 真；停着预览单抓一帧）
    using CameraFrameFn = std::function<bool(const QString& strStation, const QString& strCamera,
                                             std::function<void(const abi::FramePtr& pFrame, const QString& strWhyNot, bool bFromLine)> fnDone, QString* pErr)>;
    // 20261107 ZJH S2 六步页「拍」一组位置工位（组合根 fnGrabPosition 交进来）：先核调机态与改参数权限、组里都在方案里且是同一拍（来源 / 相机一样）；
    // 读盘来源下一拍只让第一个换图 / 重读、换到的那张钉给全组；相机来源拿第一个的相机取一帧（只取一次；产线在跑 = 第一个的最近一帧），钉给全组。
    // 异步：交回真 = 开始了，结果回 fnDone（界面线程；编辑器先没了就不回）；交回假 = 没开始，*pErr 说原因
    bool grabPositionGroup(const QStringList& lstStations, const CameraFrameFn& fnGrabCamera, std::function<void(bool bOk, const QString& strMsg)> fnDone, QString* pErr);
    // 20261109 ZJH 对位 Mark 工具链（设计 docs/superpowers/specs/2026-11-09-quartz-mark-tool-chain-design.md；用户 11-09「海康对位能组合不同算法工具再选数据」）：
    // 名下位置工位里 Mark 后面挂的那串工具与链尾「Mark 取数」——加 / 删工具、设取数、设链上的几何运算。只认名下位置工位、要改流程权限；
    // 在副本上用 assembly 的纯函数改（AsmMarkChain.h），全成才整段换进方案（replaceFlow：结构校验、审计、置脏），运行欠一次重装；
    // 一步撤销（整份流程换回 / 换上）。值没变不写。改了发 markChainChangedFor。strMark = 位置表里的定位节点名
    bool markChainAdd(const QString& strStation, const QString& strMark, const QString& strKindKey, QString* pNew, QString* pWhy);
    bool markChainRemove(const QString& strStation, const QString& strMark, const QString& strNode, QString* pWhy);
    bool markChainSetPick(const QString& strStation, const QString& strMark, const abi::ParamSet& psRefs, QString* pWhy);
    bool markChainSetGeo(const QString& strStation, const QString& strMark, const QString& strNode, const QString& strA, const QString& strB,
                         const QString& strMeasure, QString* pWhy);
    // 20261107 ZJH S2 同一帧钉进一组名下位置工位：深拷贝一次（各工位钉的是同一帧）、各存一份配方资产、各写各的 setupImage——整组一步撤销；
    // 一个钉不上整组退回（已存的资产删掉）。只给一个 = pinSetupFrameFor
    bool pinSetupFrameForGroup(const QStringList& lstStations, const abi::FramePtr& pFrame, QString* pWhy);
    // 20261107 ZJH S2 读盘来源的组拍：只让第一个位置工位换下一张（文件夹）/ 重读（单张），换到的那张钉给组里其余的（值没变的只换钉着的那张）——整组一步撤销。
    // 只给一个 = grabDiskSourceFor；*pMsg 说换到了哪张 / 为什么没成
    bool grabDiskSourceForGroup(const QStringList& lstStations, QString* pMsg);
    bool stepSetupImage(int nDelta, QString* pWhy);   // 「‹ 上一张」（−1）/「下一张 ›」（+1）：同一文件夹里前后翻，到头循环
    bool openSetupImageFile(QString* pWhy);           // 「从文件打开…」：起始目录 = 调机图所在目录或图像源的目录；取消交回假、不报错
    // 「用最新一帧」：运行格子帧与编辑器收到的记录帧取新的，存成配方资产 assets/<工位>/…png。
    // 20261111 ZJH 多相机工位：选中节点在相机路（第 2 路起的相机来源）上时，取这一组里本节点相机的那一帧存成这一路的资产（只写这一路）；
    // 在第一路上点时，第一路与每条相机路一起存各自相机的那一帧（同一组帧里各挑各的、一个撤销宏 = 一步撤销），某一路这一组里没有它的图就跳过它并在结论提示里点名
    bool pinLatestFrame(QString* pWhy);

    // 20261111 ZJH S5：原来这里有 applyDraftForStation（替节点设置窗口应用当前工位的草稿），窗口撤了，函数删除

    // 20260922 ZJH **窗口收敛 D1 第②步：把部件交出去，让运行画面的调机态来摆**。
    //
    // 为什么是"交出部件"而不是"把逻辑抽成控制器"：本类第③步就要没了。抽出去意味着一段时间里
    // 同一套草稿仲裁（三选一、markApplied 与 m_bRebuildPending 的分离、本地运行世代号）存在两份，
    // 必然分叉；而让它原地退化成"不显示自己的控制器"，那 600 行逻辑与 31 条接线**一行都不用动**。
    //
    // 调用方（RunWindow）把这几个部件摆进自己的 12×8 网格（用户 09-22 选定的 B 布局：
    // 画布在上、底带 = 流程清单 + 预览；20260930 ZJH 用户 09-30 改版：图像在上、画布在下，
    // 流程清单进右栏页签，见 setPanelsDetached）。摆进去会 reparent 一次——**只此一次，在启动期**，
    // 之后 applyPanels 换态只做 removeWidget + hide，不再动父子关系（设计 §3.4 要守的就是这条）。
    //
    // 交出去之后本窗口**不再 show 自己**，但仍然是这些部件的逻辑主人：
    // 信号照接、草稿照管、应用/试跑/保存照走。它从"一个窗口"变成"一个不露面的控制器"。
    // 20260930 ZJH 流程清单不再单独交出（原 flowListWidget() 已删）：它随 propsWidget() 那个页签容器一起走
    // 20261104 ZJH S2：改随 toolFlowWidget() 走——交出去时装进工具流程区当「列表」那一页（见 setPanelsDetached）
    QWidget* toolBoxWidget()  const;
    QWidget* canvasWidget()   const;  // 20261031 ZJH 节点画布
    QWidget* previewWidget()  const;  // 20261031 ZJH 预览条（大图）
    QWidget* propsWidget()    const;  // 20261031 ZJH 右栏页签容器（参数、结果、流程；20261104 ZJH S2：「流程」页撤了，清单进工具流程区）
    QWidget* toolBarWidget()  const;                     // 20261031 ZJH 编辑器顶栏
    QWidget* toolFlowWidget() const;                     // 20261011 ZJH Q2b-T4：工具流程视图（检测工位调机态替画布露面）
    ToolFlowView* toolFlowView() const;   // 20261011 ZJH 用例（20261104 ZJH P3a：成员改成守卫指针，定义挪进 .cpp：这里 ToolFlowView 只有前置声明）
    QWidget* workspaceWidget() const;                    // 20261011 ZJH Q2b-T5：工具工作区（检测工位调机态的中间那块，预览条住在它里面）
    ToolWorkspace* toolWorkspace() const;   // 20261011 ZJH 用例（20261104 ZJH P3 评审第 5 条：宿主先没了 = 空；定义在 .cpp）
    RulesPage* rulesPage() const;           // 20261111 ZJH S1：用例看 / 接钩子：工作区里计算工具的规则表（没建 = 空）
    QVector<FieldCand> rulesPickCandidates() const;   // 20261111 ZJH S1：规则表此刻对着的计算节点「插入字段…」的候选（与节点设置窗口同一口径：数 / 文字 / 真假或它们的列表）
    ExposePage* exposePage() const;   // 20261015 ZJH Q13c-T4：用例（20261103 ZJH S1b：运行画面也用它——换父进「输出」步骤页；20261104 ZJH P3 评审第 5 条：守卫指针，宿主先没了 = 空，定义在 .cpp）
    // 20260922 ZJH 部件已经被宿主接管：本窗口从此不该再被 show()。
    // 置真之后 openStation 只切工位、不摆窗口（原实现末尾会 show + raise + activateWindow）
    // 20260930 ZJH 置真同时把流程清单装进右栏页签第三页「流程」；置假摘回左栏工具箱底下
    // 20261104 ZJH S2：置真改成装进工具流程区当「列表」那一页（缺省看它）；置假照旧摘回左栏工具箱底下
    void setPanelsDetached(bool bDetached);
    // 20261103 ZJH S1a（设计 2026-11-03-quartz-field-layout-design §4 P1「右栏」）：「图像源」页（一行说明 + ⓘ、相机区）不再是工具流程区的页签——
    // 宿主选中图像源时摆进整页右栏上块（换父一次，普通部件）；原来挂图集的 addSourcePanel 撤掉（图集挪到中间工作区下方，宿主自己摆）
    // 20261104 ZJH P2a：图像源页住进参数面板（sideParamPanel，选中图像源才露）；宿主摆参数面板即可，这个口留给用例找部件
    QWidget* sourcePageWidget() const { return m_pSourceHost; }
    // 20261104 ZJH P2a（设计 §4 P2「判定档、专家档进右栏」）：整页右栏上块的参数面板（工具说明、未标定提示、图像源页、判定 / 专家 / 显示三组一行一项）。
    // 编辑器随工作区一起刷它（refreshWorkspace）、接它的改值 / 开放信号走工作区页签同一条写入口；宿主（运行画面）换父摆进右栏上块。没宿主接时认本对象作父、藏着
    SideParamPanel* sideParamPanel() const;   // 20261104 ZJH P3 评审第 5 条：宿主先没了 = 空（定义在 .cpp）
    QString nodeTypeOf(const QString& strNode) const;   // 20261103 ZJH S1a：草稿里这个工具的类型（没有 = 空；宿主认「选中的是不是图像源」）
    // 20261026 ZJH P2-c3（设计 2026-10-26-quartz-p2c-multicam-design「c3」）：「图像源」页就地改相机的钩子（组合根接装配器；
    // 不给 = 页上的曝光 / 增益显示方案值、改不了）。撤 / 重做换回相机参数之后页面自己刷新、发 cameraFeatureEdited
    void setSourceCameraHooks(SourceCameraHooks hooks);
    SourceCameraPanel* sourceCameraPanel() const;   // 20261026 ZJH 用例（20261104 ZJH P3a：图像源工具页图上方的卡片；成员改成守卫指针，定义挪进 .cpp）
    // 20261021 ZJH Q17-P4（设计 R4）：宿主把一条外来记录钉在预览条上（装配拍照工步：某个拍照位置这一轮的图，strNodeFilter = 它的 Mark 节点）；
    // 钉着时产线记录流不换画面。unpinPreview 收回并清空（下一条记录照常上屏）
    void pinPreview(const RecordView& v, const QString& strNodeFilter);
    void unpinPreview();  // 20261031 ZJH 收回钉住的记录，下一条产线记录照常上屏
    bool previewPinned() const { return m_bPreviewPinned; }  // 20261031 ZJH 预览条此刻是否钉着外来记录
    // 20261021 ZJH Q17 交测后用户 21:31：宿主进 / 出装配节点工作区——预览条藏掉 ROI / 取样 / 调优，顶栏藏掉两颗试跑按钮（出来恢复）
    void setAssemblyNodeView(bool bOn);
    // 20261011 ZJH Q2c-T10 训练统一入口（设计 §8）：宿主接了模板制作页时开（RunWindow::setTemplatePage）。开着时模板类节点的
    // 「训练 / 编辑掩模 / 编辑负区域」与没训练卡片的双击转给模板页（发 templatePageRequested），工作台框选条不再列模型框类区域；
    // 没开（无头 / 测试宿主）照旧就地做
    void setTemplatePageRouting(bool bOn);
    // 20261011 ZJH Q2c-T11：编辑器顶栏的方案名（带「（已保护）」后缀；换型、上锁 / 去锁时宿主重给——原先只在构造时填一次）
    void setSolutionLabel(const QString& strLabel);
    bool templatePageRouting() const { return m_bTplRouting; }  // 20261031 ZJH 训练入口此刻是否转给模板制作页
    // 20261011 ZJH Q2c 评审 F21：哪些节点模板页接得住（宿主给；空 = 都接得住）——接不住的照旧在工作台就地做
    void setTemplatePageRouter(std::function<bool(const QString& strStation, const QString& strNode)> fnRoutable);
    // 20261103 ZJH U4：这个节点转不转模板页（同编辑器自己的判定：开着统一入口且宿主接得住）——宿主据此决定工作区那一格就地摆模板页
    bool templateRouted(const QString& strStation, const QString& strNode) const { return routesToTemplatePage(strStation, strNode); }
    // 20260922 ZJH 把画布缩放到刚好看全整条流程。编辑器自己把这件事绑在 F 键与工具栏「适配」上
    // （用户自己按），但在运行画面那块**常驻**的编辑区里没人会想到去按 F，宿主摆好版面后替他按一次
    void fitCanvas();

    // 20260923 ZJH **谁是"当前工位/当前节点"的真相**（窗口收敛之后的订正）。
    //
    // 由来是一个真回归：顶栏「模板设置」「标定」两个入口一直读 `RunWindow::m_pRail` 的选中，
    // 而窗口收敛第②步把 m_pRail 从调机态藏掉了（左栏让位给工具目录）——
    // 于是那两个入口在调机态读到的是**进调机态之前**留下的陈旧选中，
    // 提示语还写着「先在左栏点一个节点」，而左栏根本没有那个列表。
    //
    // 调机态里真正的选中在**画布/流程清单**上（两者双向同步），所以由本控制器来回答。
    QString currentStation() const { return m_strStation; }
    QString currentNode() const;  // 20261031 ZJH 画布此刻单选的节点名，多选或没选返回空串

    // 20261011 ZJH Q2b-T3 工具流程 / 工具工作区的写入口（设计 §3、§4.3）：名字一律是草稿名；每个都是一步撤销的宏、经现有守卫
    // （结构锁、节点锁、参数锁、权限）；失败返回假 / 空并在 *pWhy 说原因（同时写顶栏提示），草稿与方案原样
    // 插到 strAnchor 下方（空 = 最后），自动连图与基准；返回新节点名。
    // 20261029 ZJH P3 终审修 F2：缺省接进链里（锚点原来的后继改接在新工具后面，见 FlowCanvas::takeOverSuccessors）；bBranch 真 = 并列分支（不接管）
    QString insertTool(const QString& strType, const QString& strDisplay, const QString& strAnchor, QString* pWhy, bool bBranch = false);
    bool connectParam(const QString& strNode, const QString& strKey, const QString& strSrc, const QString& strField, QString* pWhy);   // 参数接到 源.字段（不在上游先加边）
    bool disconnectParam(const QString& strNode, const QString& strKey, const QString& strSrc, QString* pWhy);   // 参数不再读这个源；因此不带数据的边一起删
    bool addTrigger(const QString& strSrc, const QString& strNode, QString* pWhy);      // 加一条只定先后的边
    bool removeTrigger(const QString& strSrc, const QString& strNode, QString* pWhy);   // 删一条不带数据的边
    // 20261011 ZJH Q2d：条件 strGate 连一支到 strTarget（bElse 真 = 默认支）；已连着另一支 = 原位改挂（一步可撤销）
    bool addBranch(const QString& strGate, const QString& strTarget, bool bElse, QString* pWhy);
    // 20261011 ZJH Q2d：断开条件 strGate → strTarget（条件支或默认支）
    bool removeBranch(const QString& strGate, const QString& strTarget, QString* pWhy);
    // 20261011 ZJH Q2d-T10：群组（工具流程的 Ctrl+G / Ctrl+U、F2、Del 都走这里；一步可撤销）
    bool groupNodes(const QStringList& lstNodes, QString* pWhy);                          // 组成一个新群组（缺省名「组合」…）
    bool ungroupGroup(const QString& strGroup, QString* pWhy);                            // 拆开
    bool renameGroup(const QString& strOld, const QString& strNew, QString* pWhy);         // 改群组名（不撞工具名与别的群组）
    bool deleteGroup(const QString& strGroup, QString* pWhy);                             // 删群组 = 删全部成员（一个宏）
    bool deleteNodes(const QStringList& lstNodes, QString* pWhy);                         // 20261011 ZJH Q2d 评审 B-I3：删多选的（群组展开成成员；一个宏）
    bool setParamValue(const QString& strNode, const QString& strKey, const QVariant& value, QString* pWhy);   // 20261011 ZJH Q2b-T5：工作区数值页签改值（经 LiveParamsCommand：校验 / 钳位 / 热更新 / 审计，可撤销）
    // 20261101 ZJH P2（用户 11-01 现场走查「输出在界面上能配完」）：PLC 读 / 写的通道。工作区与用例同一条路；一步撤销，失败在 *pWhy 与顶栏说原因
    // 通道下拉选了一个：strChannel 必须是方案 comm 段里能读写寄存器的通道（plcWordChannels）
    bool choosePlcChannel(const QString& strNode, const QString& strChannel, QString* pWhy);
    // 下拉最后一项「新建 PLC 通道…」：经钩子开一级小对话框（缺省名字 PLC1 起自增），过了校验就把这一条写进方案 comm.channels 并选进 strNode——
    // 两件事一个宏、一次 Ctrl+Z 一起撤；运行侧按新的 comm 段跟上（同改流程：产线在跑停手 1.5 s 重装，停着等「启动」）。取消 = 假、不报错
    bool createPlcChannel(const QString& strNode, QString* pWhy);
    // 20261107 ZJH 对位 ⑤「新建 PLC 通道…」（用户 11-07「这里改不了」）用的不带节点的两段——运行画面拿它们编排，把「加通道 + 切触发 / 运动」合成一步撤销：
    // askPlcChannel：「编辑流程」权限、通信校验、缺省名（PLC1 起自增不撞名）、开同一个框（钩子注入时不真弹）、框里交回的再核一遍；不写方案。
    //   点了「新建」且核过 = 真、*pForm 是表单；取消 = 假、*pWhy 空；不过 = 假、*pWhy 说原因（同时写顶栏）
    bool askPlcChannel(PlcChannelForm* pForm, QString* pWhy);
    // writeCommSection：方案 comm 段换成这一份——置脏、审计（改前改后的 PLC 通道）、工作区通道候选跟上；不进撤销栈（调用方自己登记）。
    //   bRuntimeFollow 真 = 运行侧欠一次重装、挑时机跟上（同改流程）；假 = 调用方自己重装（向导整份重装）
    void writeCommSection(const QJsonObject& comm, bool bRuntimeFollow);
    // 组合根注入 comm 段的校验（CommConfig::fromJson；09 不能包含 04 的头）。没接 = 不能新建通道（说一句）
    void setCommCheck(CommCheckFn fn) { m_fnCommCheck = std::move(fn); }
    // 开「新建 PLC 通道」对话框的钩子：comm = 方案此刻的 comm 段，strDefaultName = 缺省名字；填好交回真、取消交回假。
    // 空 = 真弹 PlcChannelDialog；用例注入它，不真弹
    using PlcChannelDialogFn = std::function<bool(const QJsonObject& comm, const QString& strDefaultName, PlcChannelForm* pForm)>;
    void setPlcChannelDialogFn(PlcChannelDialogFn fn) { m_fnPlcChannelDialog = std::move(fn); }
    // 20261015 ZJH Q13c-T3 / T4（设计 docs/superpowers/specs/2026-10-15-quartz-q13c-interface-design.md R8）：开放参数 / 结果。工作区页签右键、
    // 「配方参数和结果」页与用例同一条路：直写方案（Solution::setNodeExposes：核对、置脏、审计、热换运行器清单）、一步可撤销（LiveExposesCommand）；
    // 要「编辑流程」权限；失败返回假并在 *pWhy 说原因（同时写顶栏提示）。exposeTool / unexposeTool 收草稿名（工作区），改名 / 改位号收方案名（页面列的是方案里的）
    bool exposeTool(const QString& strNode, const QString& strRef, bool bParam, QString* pWhy);     // 开放：名字取显示名（撞了加序号）、类型取缺省、位号取最小空位
    // 取消开放（位号空出来，别的项不挪）。nItem = 节点内序号（页面给；-1 = 按种类与引用找第一项。Q13c 评审 A-M5：同一引用开放两次时分得清）
    bool unexposeTool(const QString& strNode, const QString& strRef, bool bParam, QString* pWhy, int nItem = -1);
    bool renameExpose(const QString& strLiveNode, bool bParam, const QString& strRef, const QString& strName, QString* pWhy, int nItem = -1);   // 改名（撞名拒）
    bool setExposeSlot(const QString& strLiveNode, bool bParam, const QString& strRef, int nSlot, QString* pWhy, int nItem = -1);              // 改位号（撞位、越界拒）
    // 20261015 ZJH Q13c 评审 B-I2：改类型（R4「整数 DINT 可改 INT」）——只收这一项能开放成的类型；原位号在新类型里被占就取新类型的最小空位
    bool setExposeType(const QString& strLiveNode, bool bParam, const QString& strRef, const QString& strType, QString* pWhy, int nItem = -1);
    const FlowCanvasModel& draftModel() const { return m_model; }                      // 草稿（工具流程与工作区按它画）
    // 20261012 ZJH Q5 easyTouch 取样与一键调优（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §3）。
    // 预览条「取样」「调优」按钮与用例同一条路；名字一律是草稿名。取样开着时画面冻住，选中跟着走（换到不支持的工具就收掉，裁定 Q5-R10）
    bool setTouch(bool bOn, QString* pWhy);   // 开 / 关取样；开不了返回假并说原因（顶栏同时写）
    bool touchActive() const { return m_touch.bActive; }   // 取样开着
    QString touchNode() const { return m_touch.strNode; }   // 取样此刻写哪个工具（草稿名）
    bool tuneCurrent(QString* pWhy);          // 一键调优当前选中的工具（取样开着时调取样的那个）；没调成返回假并说原因
    void undoRedo(bool bUndo);                                                         // 撤销 / 重做一步（快捷键与用例同一条路；ROI 编辑期拒绝）
    // 20261025 ZJH P2-b（设计 2026-10-25-quartz-p2b-undo-design.md P2b-2）：接上方案会话的撤销栈——草稿命令推到会话栈（换工位、重铺不清），
    // 会话撤哪一步前先切回那一步的工位；同步进方案之后告诉会话「认得」；右栏面板改参事后登记成一步；
    // 编辑器自己挂的撤销 / 重做快捷键停掉（运行窗口挂全窗口的一份，两份同键会撞成谁都不响应）。nullptr = 回到编辑器自己的栈
    void setUndoSession(UndoSession* pSession);
    UndoSession* undoSession() const { return m_pUndoSession; }  // 20261031 ZJH 接着的方案会话撤销栈，没接为空
    // 20261027 ZJH A3-a3b 样本库：最近的生产图（工位 → 路径 + 判定，新到旧；没接 / 库没开交回空并写 *pWhy）与挑图用的专用批跑器（不与图集那个共用：
    // 图集批跑完要喂统计）。两样都给了「从生产里挑」才能按
    struct SampleSource {
        QString strPath;     // 整图（绝对路径）
        bool    bOk = false;  // 那一轮的判定
    };
    // 20261027 ZJH 评审 I8：bNgOnly 真 = 只要 NG（挑 NG 按库里的 NG 取，NG 率低也取得到）；仿真来源的图组合根不交（不是真来料）
    using SampleSourcesFn = std::function<QVector<SampleSource>(const QString& strStation, int nMax, bool bNgOnly, QString* pWhy)>;
    // 20261027 ZJH 评审 I6：批跑器第一次挑时才向组合根要（它常驻一条工作线程、可能再装一份模型：不挑就不建）
    using SampleRunnerFn = std::function<BatchRunner*()>;
    void setSampleSupport(SampleSourcesFn fn, SampleRunnerFn fnRunner);  // 20261031 ZJH 接上「从生产里挑」要的生产图来源与批跑器取法
    // 20261111 ZJH S4b 用例口子：包一层记录每次派出去的试跑请求（看 nOnlyInstance 等）；空函数 = 不记
    void setRunRequestObserverForTest(std::function<void(const LocalRunRequest&)> fn) { m_fnRunSeen = std::move(fn); }
    int instanceImageCountForTest() const;   // 20261111 ZJH S4 评审 I5 用例口子：留着图的个数（只留正看的那一个 = 0 或 1）
    int instanceViewedForTest() const { return m_nInstViewed; }   // 20261111 ZJH S4b 用例口子：正看第几个（0 起，-1 = 没有）
    QString instanceSourceForTest() const { return m_strInstSource; }   // 20261111 ZJH S4b 用例口子：选中的工具所在逐个检测区的源（空 = 不在区里）
    HalconCpp::HImage lastResultImageForTest(const QString& strKey) const { return m_mapLastImages.value(strKey); }   // 20261111 ZJH S4b 用例口子：这一轮结果表里某张图（没有 = 未初始化）
    SamplePanel* samplePanelForTest() const;   // 20261027 ZJH 用例口子（20261104 ZJH P3 评审第 5 条：守卫指针，定义在 .cpp）
    bool samplePickingForTest() const { return m_pPick != nullptr; }     // 20261027 ZJH 用例口子：在挑
    // 20261111 ZJH 仅测试用（多图像源调机图评审）：第 2 路起各自钉的图的缓存条数（每一路只该留当前那一张）、secondaryPin 列过几次文件夹目录（记下的图有效时不该列）、
    // 这个节点（草稿名）在大图上的结果是不是此刻这份来历跑出来的
    int secondaryPinCacheSizeForTest() const { return static_cast<int>(m_mapSecondaryPins.size()); }
    int secondaryDirScansForTest() const { return m_nSecondaryDirScans; }
    QStringList secondaryPinCacheKeysForTest() const { return m_mapSecondaryPins.keys(); }   // 20261111 ZJH 仅测试用：钉图缓存里现有哪几路（节点名）
    void setSecondaryClockFnForTest(std::function<qint64()> fn) { m_fnSecondaryClock = std::move(fn); }   // 20261111 ZJH 仅测试用：换「目录上次列过」的时钟（毫秒；缺省单调钟）
    PreviewStripSetupView* setupViewForTest() const { return m_pSetupView; }   // 20261111 ZJH 仅测试用：训练 / 掩模取工作图的适配器（用例问宿主交的那张图）
    bool nodeResultFreshForTest(const QString& strNode) { return nodeResultFresh(strNode, currentRunSigs()); }
    // 20261027 ZJH A4 训练（设计 docs/superpowers/specs/2026-10-27-quartz-a4-train-deploy-design.md）：执行器（组合根给、不拥有）、产线在不在跑
    //（本机训练只在停线时）、本机工程与交付包放哪、选路径的口子（缺省系统对话框；用例换掉）、姊妹项目路径改了（组合根换命令行）
    struct TrainSupport {
        TrainRunner*                                                 pRunner = nullptr;  // 20261031 ZJH 送去训练的执行器，组合根给、本类不拥有
        std::function<bool()>                                        fnLineRunning;      // 20261031 ZJH 产线此刻在不在跑，本机训练只在停线时
        std::function<QString()>                                     fnLocalWorkRoot;    // 20261031 ZJH 本机训练工程放哪个目录
        std::function<QString()>                                     fnPackageRoot;      // 20261031 ZJH 交付包放哪个目录
        std::function<QString(const QString& strTitle, bool bFile)>  fnPickPath;         // 20261031 ZJH 选路径的口子，bFile 真选文件、假选目录，空则用系统对话框
        std::function<void(const QString& strExe)>                   fnSisterExeChanged;  // 20261031 ZJH 姊妹项目程序路径改了：组合根据此换命令行
    };
    void setTrainSupport(TrainSupport support);  // 20261031 ZJH 接上训练所需的执行器与各个回调
    bool undoAllowed(QString* pWhy) const;   // 20261025 ZJH 编辑器这一侧此刻能不能撤（框选 / 掩模编辑中不能）
    // 20261025 ZJH 经会话撤 / 重做一步（作废「仍然写入」那一条、清顶栏动作按钮）；*pMsg = 给人看的结果（撤了哪一步 / 为什么没撤 / 撤成了但有告警）。
    // 交回真 = 撤成了且没有告警。没接会话：交回假。运行窗口顶栏按钮与快捷键走这里（结果写底栏），编辑器自己的 undoRedo 也走这里（结果写编辑器顶栏）
    bool undoRedoStep(bool bUndo, QString* pMsg);
    // 20261025 ZJH 刚撤 / 重做的那一条是直写方案的命令、却被拒了（粘贴参数的重做被核验拦下、开放标记的重做 / 撤销没写成）：给人看的原因；空 = 没被拒。
    // 两条撤销路（会话的、编辑器自己的）共用
    QString liveStepRefusal(bool bUndo, const QString& strText) const;
    const vision::ToolRegistry& toolRegistry() const { return m_registry; }            // 注册表（候选、连线分类要它）

    // 20260925 ZJH A1：**换型前先给草稿一个了断**。返回真 = 可以接着换型。
    // 草稿不脏（或还没载过工位）直接放行；脏了走与切工位完全相同的三选一（askDraft）：
    // 应用（失败则不换）/ 丢弃（退回已应用的那一份）/ 取消（不换）。
    // 为什么要有：换型后同名工位不会重载画布，A 配方没应用的草稿会原样留在 B 配方上——
    // 用户以为在调 B，一点「应用」就把 A 的拓扑写进了 B
    bool settleDraftBeforeRecipeSwitch();

    // 20260925 ZJH P1 复查 R1：**换过方案之后的强制重载**。与 openStation 的差别只在一处：
    // openStation 在「同一工位 + 草稿还脏」时不重载（用户点「编辑流程」是想回来接着改）；
    // 而方案换过之后，那份草稿属于**旧方案**——留着它，工程师一点「应用」就把旧方案的拓扑写进新方案。
    // 所以这里无条件把本工位从新方案重读一遍，旧草稿作废。返回真 = 确实丢掉了一份没应用的草稿（调用方据此告知用户）
    bool reloadStationForNewSolution(const QString& strStation);

    // 20260922 ZJH **退出前的草稿收尾**（窗口收敛第③步）：草稿脏了问三选一、欠重建说一句、脏了存盘。
    // 返回假 = 用户按了取消或应用失败，**调用方必须中止关闭**。
    // 为什么做成显式方法而不是继续挂 closeEvent：本类第②步之后从不显示自己，
    // 而隐藏部件调 close() 到底发不发 closeEvent 依赖 Qt 内部语义——赌错的代价是
    // 用户关程序时那句「有未应用的改动」悄悄消失、草稿直接蒸发且不报错
    bool requestClose();

    // 20260930 ZJH 收掉正在大图上进行的框选（按「取消」语义：不写进参数）。宿主在编辑区要离开用户视线时调——
    // 切到生产态、换型重载等。本类自己的换工位 / 关闭路径已经各自收过，重复调是 no-op
    void cancelImageEdits();

    // ---- 20261004 ZJH 改了就生效之后，「运行跟上」交给组合根在这三个时刻问一声 ----
    // 「启动」之前：画布排着的改动先写进方案，运行还欠一次重装就先按新流程重装（停着的只装不起，启动由调用方接着做）。
    // 返回假 = 重装失败，原因写进 *pErr（启动那一路照常把它报出来），产线不要启动
    bool flushRuntimeBeforeStart(QString* pErr);
    // 离开调机态（切回生产）：画布排着的改动写进方案；产线在跑且运行还欠着就当场切到新流程（不等那 1.5 s）
    void settleRuntimeOnLeave();
    // 运行被别的路按当前方案整个重装过（换型）：欠的那次已经还了，「启动」时不必再装一遍
    void markRuntimeRebuilt();

    // 20261007 ZJH P1-收尾 B7：工位下拉按方案现算一遍（换型 / 导入 / 增删工位之后由运行画面调；本类的强制重载与开工位也会调）。
    // 列表变了才重填；当前工位还在就留在它上面。
    // 20261007 ZJH 评审 m2：只重填下拉——不重载画布、不发 stationSwitched（原来当前工位没了就地重载并发信号，宿主路径上不该发）；
    // 画布载哪个工位由调用方定（reloadStationForNewSolution / openStation 自己载；运行画面在左栏重铺之后统一强制重读）
    void refreshStationList();
    // 20261021 ZJH Q17：一个键写进方案之后的善后（面板提交与工作区 / 取样 / 调优的写口同一份）：输入图键撤画布的待应用绑定、角标、
    // 框选工具、调机图跟上。strNode 是方案名
    void afterParamWritten(const QString& strStation, const QString& strNode, const QString& strKey);

signals:
    // 20261026 ZJH P2-c3：「图像源」页改了 / 撤回了一台相机的参数（组合根据此让设备窗口的参数表跟上）
    void cameraFeatureEdited(const QString& strCamera);
    // 20260923 ZJH 画布选中变化转发出去——宿主（运行画面）据此把「模板设置」按钮的可用性跟上。
    // 直接把 FlowCanvas 的信号暴露给宿主也行，但那会让宿主认识 FlowCanvas 这个类型；
    // 本控制器已经是那些部件的唯一主人，转发一层更干净
    void selectedNodeChanged(const QString& strNode);
    // 20260930 ZJH 调机界面改版（P1b）：用户在顶栏工位下拉里**真换过去了**（草稿三选一放行、装载完成）之后发。
    // 宿主（运行画面）据此把左栏的判定块、五步导航跟到同一个工位——改版后判定块就摆在画布左上方，
    // 两边说的不是同一个工位会直接误导人。**只在用户换的那条路发**：宿主自己调 openStation、换型强制重载都不发，
    // 否则宿主喊一声、这里回一声，会绕着圈再同步一遍。
    // 20261025 ZJH P2-b 评审 3：撤销 / 重做时会话要求切回那一步的工位也发——是编辑器自己换的，宿主不知道（不发左栏就停在旧工位）
    void stationSwitched(const QString& strStation);


    void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);   // 转发 PropertyPanel::paramCommitted，供运行画面刷新只读参数页签
    // 20261012 ZJH Q5：取样 / 一键调优写成的键（草稿名）。工作区页签与属性面板据此高亮几秒（T6 接）
    void paramsTuned(const QString& strStation, const QString& strNode, const QStringList& lstKeys);
    // 20261011 ZJH Q2c-T10：请模板制作页打开这个节点的条目、按下 nTool（TplTool 的值：0 模型框 / 1 掩模 / 2 原点 / 3 负区域）
    void templatePageRequested(const QString& strStation, const QString& strNode, int nTool);
    // 20261102 ZJH P3-3（用户 11-01 现场走查第 10 条「判定入口难找」）：工作区结果页签右键「设上下限…」——宿主切到上下限页、选中这一项、进下限格编辑。
    // strNode 是方案名（草稿名已换掉），strField = 结果字段
    void limitSheetRequested(const QString& strStation, const QString& strNode, const QString& strField);
    // 20261110 ZJH P3 一键进 CPK：工作区结果页签 / 读数右键「加入 CPK 统计」——宿主（运行画面）一步写统计项 + 规格、进撤销栈、说一句。strNode 是方案名（草稿名已换掉）
    void cpkAddRequested(const QString& strStation, const QString& strNode, const QString& strField);
    // 20261102 ZJH P3-4（第 11 条「上下限页不认试跑」）：本地试跑跑完、结果画上了（有显示包才发）——宿主开着的上下限总表据此刷新
    void trialFinished(const QString& strStation);
    // 20261104 ZJH P5-4 编辑器当前工位名下的位置工位换了调机图（六步页「拍」、模板页从文件打开、撤销 / 重做那一步）——宿主刷卡上的图、开着的模板页
    void setupImageChangedFor(const QString& strStation);
    // 20261109 ZJH 对位 Mark 工具链：名下位置工位的链改了（加 / 删工具、设取数 / 交点，含撤销 / 重做）——宿主刷工具链条、卡片与模板页清单
    void markChainChangedFor(const QString& strStation);
    // 20261107 ZJH P1 子代理报（检测工位 PLC 工具里建了通道，对位六步页要等方案变了 / 重开工位才知道）：方案 comm 段换了——writeCommSection 发
    // （检测输出页新建 PLC 通道、它的撤销 / 重做、对位 ⑤ 新建通道都走那里）；宿主据此让六步页的通道候选与 ⑤ 说明行跟上
    void commChanged();
    void topologyApplied(const QString& strStation);                                              // 20260907 ZJH replaceFlow 成功、且需要重建时 fnApplyTopology 也成功之后（仅版面变化不重建也会发）
    // 20260930 ZJH 原来这里还有 nodeSetupRequested(工位, 节点, 动作, 键)：属性面板的训练 / 编辑掩模 / 编辑负区域与
    // 双击画布卡片都喊它去开节点设置窗口。用户 09-30「点训练有弹出面板了，不用弹出了，后面都用这种模式」之后
    // 这几件事全在调机态主界面就地做（见 trainInline / beginInlineRegion / onNodeCardActivated），本类不再有人发它，删除。
    // 20261111 ZJH S5 评审 S3：原来这里写「设置窗口仍在：顶栏「模板设置」与生产态左栏双击节点照旧打开它」，窗口已撤——这两条手势现在由 RunWindow::requestNodeSetup 进调机态、把节点摆到模板页 / 工作台

public slots:
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);   // 同 RunWindow 的签名，main.cpp 把 DisplayThrottle::flushed 也连到这里
    // 20260909 ZJH U1-d Task 6：外部改过同一个节点的参数（原来是节点设置窗口，S5 起是模板页 / 判定总表 / 运行画面等）：重读方案刷新右栏面板。PropertyModel
    // 不会自己感知外部对 Solution 的改动，与 RunWindow::refreshParams 同一个理由；
    // 同样不比较"是不是同一个 station/node"——重读一份没变的值代价可忽略，比对反而多一处可能漏判的分支
    void refreshParams();
    // 20260926 ZJH D1-A1：运行画面 / 判定总表 / 模板页改了参数（main.cpp 带着工位、方案名、键转过来；S5 前还有节点设置窗口）。改的是本工位的输入图键时，
    // 撤掉画布对它的「待应用」绑定（后写者胜）；再刷新面板、应用按钮与「尚未设定」角标。键为空串（训练等一次写多个键）
    // 不撤：那些写入不碰输入图键，撤了会误伤连线刚绑好的
    void onExternalParamCommitted(const QString& strStation, const QString& strNode, const QString& strKey);

protected:
    void closeEvent(QCloseEvent*) override;             // 20261031 ZJH 关窗请求：放行才关，否则窗口留着
    // 20261102 ZJH 钉图 P3：盯预览条的露面——切进调机 / 从系统设置等页回来时大图露出来，补跑调机图上结果旧了的那部分
    bool eventFilter(QObject* pWatched, QEvent* pEvent) override;

private slots:
    void onStationChanged(const QString& strStation);   // 工具栏工位下拉：草稿脏先问三选一，取消则把下拉退回去
    void onNodeSelected(const QString& strNode);        // 画布单选变化：属性面板与预览节点跟着走
    // 20261004 ZJH 原来这里还有 onApplyClicked（「应用到运行」按钮）与 confirmRefIssuesBeforeApply（应用前的引用体检确认框），
    // 随按钮一起删了——画布改了就自动同步进方案（scheduleSync / applyTopology），新引入的引用错误改为顶栏红字 + 日志
    // 20260927 ZJH ② 复查 C2/C8/C9：待同步流程相对方案现行流程**新引入**的引用错误（草稿名）；同步时留痕用
    QVector<vision::RefIssue> newApplyRefErrors(const vision::StationDef* pLiveDef, const vision::Flow& flowToApply) const;
    // 20260927 ZJH ② 复查 C9/C16：把新引入的引用错误写日志（分类「引用体检」），每条应用路径都走
    void logNewRefErrors(const QVector<vision::RefIssue>& vecNew, const vision::Flow& flowApplied) const;
    void onTrialRunClicked();                           // 「试跑一帧」按钮
    // 20261111 ZJH S4b（节点设置窗口退役第四段：顶栏「看第几个」搬进调机图条）：用户在「看第几个」里选了第 nInst 个——记下并只跑那一个（改参自动重跑 / 「只运行本节点」也只重跑它）
    void onInstanceChosen(int nInst);
    // 20261111 ZJH S4b：按此刻选中的工具重算它在不在逐个检测区里（区的源名记进 m_strInstSource）；换了工具 / 区的源变了就清「看第几个」的状态（同窗口换目标时清；
    // 同一个工具被重选不清）
    void updateInstanceSource();
    // 20261111 ZJH S4b：按最近一次试跑的标量表（个数取「源.rows」、各个的结论取「本工具.oks」、穴位填充取「源.cavityFilled」）重摆「看第几个」下拉与正看哪一个。
    // pResult 非空且那一轮只跑了一个（report.nOnlyInstance >= 0）：别的个的结论沿用、正看刚跑的那个；否则整份换、缺省看第一个不合格的（用户亲手选的还在就照旧）。pResult 空 = 换选中时按留着的那一轮重摆
    void refreshInstanceChoices(const LocalRunResult* pResult);
    // 20261111 ZJH S4b：把正看那一个的逐个图叠进 m_mapLastImages（先摘掉各个共有的图键再放，免得上一个的图留着）；不在逐个区里不动
    void applyViewedInstanceImages();
    // 20261111 ZJH S4b：换选中后正看的那一个没有它的图（上一轮只单跑过别的个）：「改了就跑」开着就安静地只跑它一次，补上图
    void ensureViewedInstanceImages();
    // 20261111 ZJH S4 评审 I5：各个的图只留正看的那一个，并记下这一轮有没有出图（m_bInstHasImages）
    void trimInstanceImages();
    void onSaveClicked();                               // 「保存」按钮
    // 20260909 ZJH U1-d Task 6：本槽只剩"本地结果态"这一半（解冻 = 回实时）。Task 4 末尾那句转调控制器的
    void onPropButton(const QString& strKey);           // 属性面板 Button 参数：20260930 起训练 / 编辑掩模 / 编辑负区域都在主界面就地做

    // 20260909 ZJH U1-d Task 3：本地执行两条入口与一个回收点
    void onRunToNode(const QString& strNode);                                     // 右键「运行到此（含上游）」：跑到这个节点（含）为止
    // 20260918 ZJH 用户 09-18「单个节点运行」：卡片 ▶ / 右键「只运行本节点」。上游用上一轮的结果表，
    // 执行器那边有退化规则（拓扑变了、上游没跑过就自动跑整条），这里只管把请求发出去
    void onRunOnlyNode(const QString& strNode);
    void onLocalRunFinished(const quartz::ui::LocalRunResult& result);            // LocalFlowRunner::finished（已在主线程）：恢复按钮 + 上色 + 冻结预览
    // 20260927 ZJH ③ P3：工具栏「试跑真发」开关被点：想打开要过忙态 / 产线 / 口令复核 / 确认框，起池可能失败；想关闭立即关
    void onLiveToggleRequested(bool bWant);
    // 20261102 ZJH 钉图 P4a：顶栏「改了就跑」被点：有改参数能力就写设置（同系统设置那一格、记审计）并回写按下态；打开那一下补跑结果旧了的
    void onAutoRunToggled(bool bWant);

private:
    void refreshIncomingTriggers();   // 20261011 ZJH Q2d-T8：本工位被谁的「触发工位」触发——交给工具流程顶上那行
    // 20260907 ZJH 「草稿脏了却要离开当前草稿」时的三选一。工位切换、openStation 换工位、关窗三处都要问同一个
    // 问题、给同一组选项，抽成一个枚举 + 一个函数，三处的文案与按钮顺序不会各写各的分叉
    enum class DraftChoice { Apply, Discard, Cancel };
    DraftChoice askDraft();  // 20261031 ZJH 弹三选一问草稿怎么办，返回用户的选择
    // 20260922 ZJH 把自己摆到用户眼前（show + raise + activateWindow）。
    // 部件已交给宿主时整条早退——见 setPanelsDetached
    void surfaceSelf();

    // 20260909 ZJH U1-d Task 3：一次本地试跑的发起点，「试跑一帧」（strStopAfter 为空 = 整条）与「运行到此」
    // （strStopAfter = 目标节点名）共用。为什么合成一个函数——两条入口除了这一个参数之外，前置校验、请求
    // 组装、忙态处理、按钮与提示的收放全部相同；分成两份迟早会有一处改了另一处没改
    // 20260926 ZJH P3 复查 R14：bSelectTarget = 过完闸门后把目标节点选中。只有用户点出来的两个入口（运行到此 / 只运行此节点）
    // 传真；改参自动重跑传假——那时用户可能已经点了别的节点，选中被拽回去等于撤销了他刚才那一下
    // 20260927 ZJH ③ P3：origin = 谁发起的。只有用户点出来的三个入口（试跑一帧 / 运行到此 / 只运行此节点）传 User，
    // 改参自动重跑用缺省 Auto——Auto 任何时候都只拦截，漏传参数时站在安全一侧（bSelectTarget 不能拿来兼这个：
    // 「试跑一帧」不换选中，却是最该能真发的入口）
    // 20260930 ZJH strHintPrefix：接在这次运行结论前面的一句（训练 / 掩模完成后自动跑一次，结论要带上「已保存参考图 …；」
    // 这类这一步真正的产物——先写一句再被「运行到「X」…」当场盖掉，用户来不及看，同已删除的 NodeSetupWindow::runLocal 修复轮 1 M3；20261111 ZJH S5 评审 S3）
    // 20261102 ZJH 钉图 P2：bQuiet 真 = 改了就重算的那一路（改参 / 拖框 / 选中 / 进工位）——不灰「试跑一帧」、300 ms 内回来不出忙态提示、
    // 结论只在有错时说（红字点名工具与原因）；执行器忙时不另排（由自动重算自己记「跑完再跑一次」）
    void runLocal(const QString& strStopAfter, const QString& strOnly = QString(),
                  bool bSelectTarget = false, TrialOrigin origin = TrialOrigin::Auto,
                  const QString& strHintPrefix = QString(), bool bQuiet = false,
                  bool bAllInstances = false);   // 20260918 ZJH strOnly 非空 = 只跑这一个；20261111 ZJH S4 评审 I3：bAllInstances 真 = 逐个检测的工具各个都跑（补旧 / 选中触发要整组结果）
    // 20260927 ZJH ③ P3：关掉「试跑真发」：先撤销令牌、再丢池、停两个计时器、开关弹起、审计。bBySystem = 系统事件（审计记在「系统」名下）
    // 20260930 ZJH P6d：strWhyAudit 进审计（中文），strWhyShown 上提示条（界面语言）
    void closeTrialSend(const QString& strWhyAudit, const QString& strWhyShown, bool bBySystem);
    void refreshLiveStatus();   // 20260927 ZJH ③ P3：每秒刷一次芯片上的「主站 N 条 / 已连 M 条」
    // 20260909 ZJH 修复轮 1（I3）：退出本地结果态的唯一出口。
    // 20260909 ZJH U1-d Task 6：调用点由三个减到两个——用户按「冻结」取消（= 我要回实时）、换工位（loadStation）。
    // 第三个（图上编辑收尾时把自动加的冻结还回去）随控制器一起搬走了：编辑器不再有图上编辑会话，也就不再有
    // 那条"解冻却收不到 freezeToggled"的路径（它当初正是 I3 那个"画面看着没冻、实则永远早退"的根源）
    void leaveLocalResult();
    void loadStation(const QString& strStation);         // 把某工位的已应用流程读进草稿并重建画布/面板/预览
    // 20261004 ZJH 改了就生效（用户 10-04「删除应用到运行按钮」）：把画布同步进方案——只挪位置写坐标（不记审计），
    // 结构变了整份替换（记审计、刷新面板、记下「运行欠一次重装」）。返回真 = 方案已与画布一致（没东西可同步也算）；
    // 假 = 结构改动没写进去（校验不过 / 身份不够），原因已在顶栏。原来的 retryRebuild / refreshApplyPending 随按钮一起删了
    bool applyTopology();
    void scheduleSync();                                  // 画布改了：排一次同步（0 ms 单发，同一轮事件里的几次改动合成一次）
    bool flushSync();                                     // 排着的同步当场做掉（换工位 / 换型 / 关窗 / 启动 / 面板要显示新节点之前）；20261011 ZJH Q2b 评审 I7：交回成没成（失败 = 草稿没进方案）
    void dropRedoTail();                                  // 20261011 ZJH Q2b 评审 I6：清掉撤销栈的重做尾巴（失败的宏撤回之后不许被重做出半截）
    // 20261011 ZJH Q2b 评审 I5：工作区写引用前过体检（同属性面板的引用闸）。20261021 ZJH Q17-P1：给了 fnRetry 时拦下后顶栏挂「仍然写入」，
    // 点了在 m_bGateBypass 下把同一个改动再做一遍（属性面板拿掉之后工作区是唯一的入口）
    bool refGateRefuses(const vision::Flow& flowCheck, const QString& strNode, const QString& strKey, const QString& strValue, QString* pWhy,
                        std::function<void()> fnRetry = {});
    std::function<bool()> stillReadsFn(const QString& strNode, const QString& strSrc) const;   // 20261011 ZJH Q2b 评审 I6：撤销连接时「方案里 strNode 还读 strSrc 吗」
    // 运行跟上（停全部工位、按方案重装、原来在跑就接着跑）。产线在跑：停手 1.5 s 后自动做；停着：等「启动」
    void scheduleRuntimeFollow();
    void onRuntimeFollowTimer();  // 20261031 ZJH 停手到点：产线还在跑且欠着重装就当场重装
    // 当场重装运行。bWarnOnFail = 产线原本在跑（失败会让产线停下，弹一个框）；pErr 回传原因。欠着才做，返回真 = 不欠了
    bool rebuildRuntime(bool bWarnOnFail, QString* pErr);
    // 20260926 ZJH D1-A1：「有没有没应用的改动」——草稿偏离基线，或登记的输入图绑定与方案值不同（草稿可能没变）。
    // 应用按钮、换工位 / 关窗 / 换型前的询问都按它，原先只看 dirty() 会把只有登记的改动一声不响丢掉
    bool draftChanged() const;
    // 20260926 ZJH D1-A2：画布把参数粘到**已应用**的节点上：逐键直写方案（与属性面板同一口径：热更新、审计），
    // 进画布撤销栈（LiveParamsCommand）。文件 / 目录 / 区域 / 按钮 / 模板类的键不粘（与 B7 推参数同一规则）
    void pasteParamsToLive(const QString& strCur, const abi::ParamSet& params);
    // 20261011 ZJH Q2b-T3：写一个已应用节点的一个参数的撤销命令（读写每次按草稿名现找方案节点，与粘贴参数同一套；不 push）
    LiveParamsCommand* makeLiveParamCommand(const QString& strCur, const QString& strKey, const QVariant& value);
    // 20261012 ZJH Q5：多键版（取样 / 一键调优一步写 ROI 与几个参数，一步撤销）；单键版转调它
    LiveParamsCommand* makeLiveParamsCommand(const QString& strCur, const abi::ParamSet& params);
    // 20261101 ZJH F2：几个键一次写进方案（锁 / 权限 / 先同步 / 一条多键命令 = 一步撤销），成了在顶栏说 strHint；strCmdText = 撤销栈里的说法
    bool writeParamsLive(const QString& strNode, const abi::ParamSet& params, const QString& strCmdText, const QString& strHint, QString* pWhy);
    bool failEdit(const QString& strWhy, QString* pWhy);   // 20261011 ZJH Q2b-T3：写顶栏提示（红）、填 *pWhy、返回假
    // 20260914 ZJH M1-T7c：向导视图重摆。pBriefs 给了就同时更新结果列（并记到 m_vecLastBriefs），不给就沿用上次的
    void refreshFlowList(const QVector<vision::NodeBrief>* pBriefs = nullptr);
    // 20261015 ZJH Q13c-T3：压一条 LiveExposesCommand（读写按草稿名现找方案节点）；被拒撤回、清重做尾巴、说原因
    bool pushExposeCommand(const QString& strCur, const QVector<vision::ExposeItem>& vecAfter, const QString& strText, QString* pWhy);
    // 20261015 ZJH Q13c-T4：改方案节点 strLiveNode 上的一项（改名 / 改位号），fnEdit 改它；页面那两个写入口共用
    bool editExposeItem(const QString& strLiveNode, bool bParam, const QString& strRef, int nItem, const std::function<void(vision::ExposeItem&)>& fnEdit,
                        const std::function<QString(const vision::ExposeItem& before, const vision::ExposeItem& after)>& fnText, QString* pWhy);  // 20261015 ZJH fnText 按改前改后生成撤销栈说法；pWhy 收失败原因
    bool exposeGuard(QString* pWhy);                       // 20261015 ZJH Q13c-T3：开放类写入口的共同前提（权限、草稿进了方案）；不过 = 已写顶栏
    void refreshExposePage();                               // 20261015 ZJH Q13c-T4：按方案重出「配方参数和结果」页（值：产线最近一轮；本地结果态下当前工位按试跑）
    QVector<vision::ExposedValue> localExposedValues() const;   // 20261015 ZJH Q13c-T4：本地试跑的开放结果值（试跑标量表按草稿名存）
    // 20261004 ZJH noticeRebuildPending（离开 / 关窗时说一句「运行尚未重建」）删了：运行欠的那次重装由「启动」/ 切回生产态还
    void showNodeIfApplied(const QString& strNode);       // 方案里有的节点给属性面板；刚拖进来的先同步进方案再给
    // 20261010 ZJH Q1-13：结构改动（加节点 / 删 / 改名 / 移动 / 停用）之前问一句：当前工位锁着就在顶栏说原因并返回真（调用方就地返回）
    bool refuseIfStructLocked();
    // 20261011 ZJH Q2d-T10：群组的几个小帮手（都按修好的群组算：手改坏的群组，显示与编辑都不认）
    vision::Flow draftGroupsFlow() const;                                   // 草稿流程的拷贝，群组按 sanitizeGroups 修过
    QStringList groupMembers(const QString& strGroup) const;                // 这个名字是群组就给成员（流程顺序），不是 = 空
    bool groupCheck(const QStringList& lstNodes, QString* pWhy) const;      // 能不能组（不写提示：右键菜单预查与 groupNodes 共用）
    void promptRenameGroup(const QString& strGroup);                        // F2 / 右键「重命名」点在群组上：弹框问新名
    QString groupFocusMember(const QString& strGroup) const;                // 20261011 ZJH Q2d-T11：点群组时画布选哪个成员（拓扑序最后一个有图的；没有 = 第一个）
    QString m_strStructLock;                              // 20261010 ZJH Q1-13：当前工位的结构锁原因（空 = 没锁；loadStation 按方案定）
    abi::FramePtr m_pFrameOverride;                       // 20261027 ZJH P2-h4 评审 1：这一轮试跑用这一帧（图集双击；空 = 照旧取预览条此刻那一帧）
    // ---- 20261102 ZJH 钉图 P1：调机图（见公开段 setRunFrameProvider 那一组的说明）----
    struct PinnedImage {
        abi::FramePtr pFrame;          // 钉住的帧：图像源转灰度之前的原图，不在相机池块上（相机帧深拷贝过）；空 = 没有调机图
        QString       strFile;         // 来自盘上哪张（绝对路径；存成配方资产的相机帧是资产的绝对路径；内存里的相机帧为空）
        bool          bAsset = false;  // 来自配方资产（相机帧存的）：不翻图（资产目录里还有参考图）
        QString       strCamera;       // 相机帧：哪台相机（芯片上写）
        QString       strTime;         // 相机帧：钉的时刻 HH:mm:ss（芯片上写）
        QString       strProblem;      // 记下的调机图找不到 / 图像源的图读不出（芯片上说）
        QString       strSourceSig;    // 定这张图那一刻图像源的「来源 | 路径 | 调机图参数」：变了就重定（撤销换图、改了图像源都靠它跟上）
    };
    QHash<QString, PinnedImage> m_mapPinned;               // 20261102 ZJH 工位 → 本次调机里钉的图（换工位留着，换型清掉）
    QHash<QString, abi::FramePtr> m_mapLatestFrame;        // 20261102 ZJH 工位 → 编辑器收到的最新记录帧（「用最新一帧」与 ③ 用；只当候选，不上调机图）
    // 20261111 ZJH 第 2 路起各路的钉图缓存：每一路只留当前那一张（原来每翻一张就永久留一份原图帧，20 MP 彩图翻 100 张约 6 GB）
    struct SecondaryPinEntry {
        QString       strKey;          // 当前缓存的那张的键「路径|修改时刻|文件大小」
        abi::FramePtr pFrame;          // 读好的帧（只此一张）
        QString       strBadKey;       // 最近一张读不出的图的键：只记键不留帧，文件被替换后键变、能重试
        QString       strBadErr;       // 那张读不出的原因
        QString       strDirSig;       // 文件夹来源没记下调机图时：上次列目录那一刻的「目录路径|目录修改时刻」（目录没变就不再列）
        QString       strDefaultFile;  // 那次列目录选中的（按名字序第一张读得出的）
        qint64        nDirListedMs = 0;   // 20261111 ZJH 上次列目录的时刻（secondaryNowMs 的毫秒）：网络盘上目录修改时刻不更新时，超过 s_nSecondaryDirRelistMs 再被问到就重列
        // 20261111 ZJH 相机来源的路（多相机工位第 2 路起，见 secondaryCameraPin）：pFrame 是这台相机的单帧（盖了相机名、不带同组帧）。
        // strLatestCam 非空 = 这一帧是从产线最新一帧里挑出来钉住的（相机名；strKey 为空 = 还没存成资产、strKey 非空 = 刚存成资产的那一张，键同读盘算法再加相机名）；
        // strTime = 钉的时刻（小签上「相机 时刻」的叫法）。读盘 / 读资产来的帧这两项都为空
        QString       strLatestCam;
        QString       strTime;
    };
    static constexpr qint64 s_nSecondaryDirRelistMs = 5000;   // 20261111 ZJH 「文件夹里选中的那张」缓存的最长寿命（毫秒）：超过它再被问到重列一次目录（只防目录修改时刻不更新）
    qint64 secondaryNowMs() const;                            // 20261111 ZJH 目录缓存用的当前时刻（毫秒）：注入的钟优先，缺省单调钟
    void forceSecondaryDirRescan();                           // 20261111 ZJH 用户显式动作（上一张 / 下一张 / 从文件打开 / 手动试跑）：各路「文件夹里选中的那张」作废，下一次问就重列目录
    QHash<QString, SecondaryPinEntry> m_mapSecondaryPins;   // 20261111 ZJH 第二个起的文件来源图像源各钉各的：节点名 → 缓存条目（换工位清）
    std::function<qint64()> m_fnSecondaryClock;            // 20261111 ZJH 目录上次列过的时钟（毫秒；空 = 单调钟；用例换成假钟）
    int m_nSecondaryDirScans = 0;                          // 20261111 ZJH 仅测试用：secondaryPin 列过几次文件夹目录（G5）
    std::function<abi::FramePtr(const QString&)> m_fnRunFrame;       // 20261102 ZJH 运行格子帧（组合根注入）
    std::function<QString(const QString&)>       m_fnPickSetupFile;  // 20261102 ZJH 「从文件打开…」选文件（组合根注入）
    quint64 m_nPinGen = 0;               // 20261102 ZJH 盘上读的调机图帧号（每钉一张 +1：帧身份各不相同，换图后单跑不拿旧表）
    bool    m_bPinRunQueued = false;     // 20261102 ZJH 排着一次「换图后整条跑一遍」（0 ms 单发，同一轮里几次换图合成一次）
    bool    m_bPinRunPending = false;    // 20261102 ZJH 换图时执行器正忙：这一轮回来再跑
    QString m_strPinRunLabel;            // 20261102 ZJH 那一遍结论前面接的那句（换成了哪张）
    PinnedImage ensurePinned(const QString& strStation);          // 20261102 ZJH 这个工位此刻的调机图：钉着且来源没变就是它，否则按 ②③ 重定（不写参数）
    PinnedImage resolvePin(const QString& strStation);            // 20261102 ZJH 按 ② 图像源记下的 → ③ setupImageOf 定一张
    QString primarySourceNode(const vision::StationDef& def) const;   // 20261102 ZJH 工位认定来源的那个图像源（方案名；装配节拍 / 没有图像源为空）
    QString setupSourceSig(const vision::StationDef& def, const QString* pSetupOverride = nullptr) const;   // 20261102 ZJH 见 PinnedImage::strSourceSig
    abi::FramePtr stampPinFrame(const abi::FramePtr& pFrame);    // 20261102 ZJH 盘上读的图：拷一份、盖上帧号与时刻（帧身份各不相同）
    abi::FramePtr latestFrameFor(const QString& strStation) const;   // 20261102 ZJH 这个工位此刻最新的一帧（运行格子帧与记录帧取新的；没有为空）
    // 20261102 ZJH 第二个起的文件来源图像源各钉各的帧（草稿名 → 帧）；20261111 ZJH pIdentity 非空时写出各路钉住那张的「节点|路径|修改时刻」连成的身份（L4：钉着的图被替换后来历要变）
    // 20261111 ZJH bPrune：顺手把缓存里「节点名已不在 flow 图像源里」的条目删掉（已删 / 已改名的）；flow 不是当前工位的流程时传假（别把当前工位的条目当旧的清了）
    QHash<QString, abi::FramePtr> secondaryPinFrames(const vision::Flow& flow, QString* pIdentity = nullptr, bool bPrune = true);
    abi::FramePtr routePinFrame(const vision::Flow& flow, const QString& strNode) const;   // 20261110 ZJH B2 / B3：节点所属那一路（第 2 路起、文件 / 文件夹来源；20261111 ZJH 多相机工位的相机路同样）钉住的帧；否则空
    // 20261111 ZJH 多图像源调机图：第 2 路起的文件 / 文件夹来源图像源节点此刻钉住的那张（记下的 setupImage → 自己指的那张；文件夹按名字序找第一张**读得出来**的）。
    // 读好的按「路径|修改时刻」缓存（读不出的也记，不每次重读）；一张都钉不到：pFrame 空、strProblem 说为什么（此时图像源节点自己读盘、报它自己的错）
    PinnedImage secondaryPin(const vision::FlowNode& n);
    // 20261111 ZJH 相机路各自的调机图：多相机工位（相机表 ≥ 2 台）第 2 路起、camera 参数非空的相机来源图像源，按顺序取——① 它自己的 setupImage 记下的资产（读出后盖上它的相机名）→
    // ② 从产线最新一帧里按它的相机名挑那一帧、深拷成单帧（不带同组帧）、第一次取到就钉进缓存条目，不随后来的产线帧变 → ③ 都没有：pFrame 空、strProblem 说为什么。
    // 不是相机路（单相机工位 / camera 空）交空，行为与改前一致
    PinnedImage secondaryCameraPin(const vision::FlowNode& n);
    bool cameraRouteStation() const;   // 20261111 ZJH 编辑器此刻的工位是不是多相机工位（相机表 ≥ 2 台、第一个启用的图像源是相机来源）
    // 20261111 ZJH flow 里的 strSrc 是不是「相机路」：多相机工位、启用着、不是第一个启用的图像源、第一路也是相机来源、自己是相机来源且 camera 参数非空
    bool isCameraRoute(const vision::Flow& flow, const QString& strSrc) const;
    // 20261111 ZJH 相机路上「用最新一帧」（选中节点在相机路上）：存这一路的资产、写这一路的 setupImage（一步撤销）；pinLatestFrame 分流进来
    bool pinLatestFrameForRoute(const QString& strRoute, QString* pWhy);
    // 20261111 ZJH 把 setupImage 的值写进这一路图像源节点（草稿名；走画布撤销栈，同第一路 changeSetupImage）、排一次整条跑；被拒 / 写不进说原因返回假
    // strText = 撤销栈里的说法，strLabel = 整条跑完结论前接的那句里「换成了哪张」
    bool pushRouteSetupParam(const QString& strDraft, const QString& strValue, const QString& strText, const QString& strLabel, QString* pWhy);
    // 20261111 ZJH 选中节点（草稿名）所属那一路若是第 2 路起的文件 / 文件夹来源、或多相机工位的相机来源（相机路）图像源，交回它的草稿名；第一路 / 单图像源 / 没选中为空
    // （顶栏调机图小签与换图动作按它认「这一路是谁」，空 = 老的第一路行为）
    QString routeSourceOf(const QString& strNode) const;
    // 20261111 ZJH 第 2 路起：把盘上这张图换成选中那一路的调机图——写这一路图像源的 setupImage（走画布撤销栈，同第一路 changeSetupImage）、排一次整条跑
    bool pinFileAsRouteSetup(const QString& strFile, QString* pWhy);
    bool hasAnyPin(const QString& strStation);   // 20261111 ZJH 多图像源：第一路有调机图，或别的路有各自钉住的图（自动重算的门槛）
    // 20261111 ZJH 几何运算（GeoCalc）的输出单位改了：该节点的度量值已在 CPK 统计里就提示去 CPK 页核对规格并清旧数据。顶栏提示（几秒自清），不弹框、不拦写。
    // 毫米值按这一路自己的标定换算（没标定 / 跨相机运行时报错说清），不在改单位时提示「不可信」
    void noteUnitChanged(const QString& strStation, const QString& strNode);
    void applyRouteBase(HalconView* pView);      // 20261111 ZJH 大图看「底图」时的摆法：选中节点在第 2 路起时换成这一路的图（applyImageView 与画框前共用）
    void prepareRoiBase();                       // 20261111 ZJH 画 ROI / 搜索框之前：选中节点在第 2 路起时大图摆成这一路的图，并让视图开始画框时不撤它
    // 20261112 ZJH 评审 B4：strDraftNode（草稿名）所属那一路是相机路（多相机工位第 2 路起的相机来源）、且这一路没有钉住的图（重载后离线、没有资产、产线也没出过图）
    bool cameraRouteWithoutImage(const QString& strDraftNode) const;
    QString m_strEmptyRouteHinted;               // 20261112 ZJH 评审 B4：「这一路还没有图」的顶栏提示已经对哪个「工位|节点」说过（同一个节点只说一次；离开那一路清掉）
    QString setupChipText(const PinnedImage& pin, const vision::StationDef* pDef, const QString& strRoute = QString()) const;   // 20261102 ZJH 芯片上那句；20261111 ZJH strRoute 非空 = 第 2 路起那一路（点名它）
    QString pinName(const PinnedImage& pin) const;   // 20261102 ZJH 调机图的叫法：盘上的图 = 文件名；相机帧 = 「相机 时刻」
    void showPinOnPreview(const PinnedImage& pin);   // 20261102 ZJH 调机图摆上大图（没有图 / 图上正在编辑 / 宿主钉着图时不动）
    // 20261102 ZJH 钉图 P2：调机图按图像源「转灰度」换成图像源输出的那张（模板页「当前帧」与编辑器训练存参考图取的同一张）；*pbConverted = 真转过
    abi::FramePtr pinSourceFrame(const vision::StationDef& def, const PinnedImage& pin, bool* pbConverted) const;
    void refreshSetupBar();              // 20261102 ZJH 按当前工位的调机图摆预览条那一排
    // 20261102 ZJH 换调机图：先把 pinNew 钉上，再把 strValue 写进图像源的 setupImage（一步撤销，strText = 撤销栈里的说法），排一次整条跑。写不进去退回原来那张
    bool changeSetupImage(const PinnedImage& pinNew, const QString& strValue, const QString& strText, QString* pWhy);
    bool pinFileAsSetup(const QString& strFile, QString* pWhy);   // 20261102 ZJH 读这张盘上的图、钉成调机图（翻图 / 从文件打开 / 模板页共用）
    bool pinFileAsSetupFor(const QString& strStation, const QString& strFile, QString* pWhy);   // 20261104 ZJH P5-4 同上，指定工位（当前工位走画布命令，名下位置工位直写方案）
    // 20261104 ZJH P5-4 名下位置工位换调机图：钉上、写方案、记一步撤销（strText = 撤销栈里的说法）；写不进去退回原来那张
    bool changeOwnedSetupImage(const QString& strStation, const PinnedImage& pinNew, const QString& strValue, const QString& strText, QString* pWhy);
    bool writeOwnedSetupParam(const QString& strStation, const QString& strSrcNode, const QString& strValue, QString* pWhy);   // 20261104 ZJH P5-4 撤销 / 重做：只写参数（钉着的按来源签名自动重定）
    // 20261104 ZJH P5-5 setPositionImageSource 与它的撤销 / 重做：整批写图像源的几个键、欠一次重装、发 setupImageChangedFor
    bool writePositionSource(const QString& strStation, const QString& strSrcNode, const QVariantMap& values, QString* pWhy);
    // 20261109 ZJH Mark 工具链四个操作共用：核名下位置工位与权限、在副本上改、没变不写、整段换进方案、记一步撤销（strText = 撤销栈里的说法）
    bool editMarkChain(const QString& strStation, const QString& strText, const std::function<bool(vision::Flow* pFlow, QString* pErr)>& fnEdit, QString* pWhy);
    bool writePositionFlow(const QString& strStation, const vision::Flow& flow, QString* pWhy);   // 20261109 ZJH 整段换进方案、欠一次重装、发 markChainChangedFor
    // 20261104 ZJH P5-4 相机帧存成配方资产 <资产前缀>/<工位>/<图像源>.setup_<时刻>.png（「用最新一帧」与「拍」共用）：*pRel = 写进参数的相对路径
    bool writeSetupAsset(const QString& strStation, const QString& strSrcNode, const abi::FramePtr& pCopy, QString* pRel, QString* pAbs, QString* pWhy);
    // 20261107 ZJH S2 一组名下位置工位各钉 vecPins[i]、各写 lstValues[i]：值没变的只换钉着的那张（不写方案）；写不进的整组退回（已写的放回原值）；
    // 值真变了的合成一步撤销（strText = 撤销栈里的说法）
    bool changeOwnedSetupImages(const QStringList& lstStations, const QVector<PinnedImage>& vecPins, const QStringList& lstValues, const QString& strText, QString* pWhy);
    // 20261107 ZJH S2 图片文件夹来源此刻该换到的下一张（从调机图往后一张，不在这个目录里从第一张起——grabDiskSourceFor 与组拍共用）：
    // strAbs = 展开后的路径；*pNext 绝对路径、*pIndex 第几张（1 起）、*pCount 共几张。目录里没图交回假、*pWhy 说原因
    bool nextFolderImage(const QString& strStation, const QString& strAbs, QString* pNext, int* pIndex, int* pCount, QString* pWhy);
    // 20261107 ZJH S2 盘上一张图写进 setupImage 的值：配方资产目录下存 assets/… 相对路径（*pbAsset 真：不翻），别处存绝对路径（pinFileAsSetupFor 与组拍共用）
    QString setupValueForFile(const QString& strAbs, bool* pbAsset) const;
    void queuePinnedRun(const QString& strLabel);                 // 20261102 ZJH 排一次「换图后整条跑一遍」
    void runQueuedPinned();                                       // 20261102 ZJH 排着的那一遍到点：执行器忙就等这一轮回来
    bool isLocalStation(const QString& strStation) const;  // 20260907 ZJH M2：这个工位是不是本机执行（strExecutor=="local"），与工位下拉同一份来源
    // 20260909 ZJH U1-d Task 6：Task 4 的 lockEditorUiForSetup(bool)（图上编辑期锁画布选中 / 禁工位下拉 /
    // 把预览拉高）连同它用的 m_lstMidSizesBeforeRoi 一并删除——那三件事只在"编辑器自己进图上编辑"时才需要，
    // 而本任务之后编辑器一次都不进了（会话全在独立的设置窗口里，那边没有画布与工位下拉可锁）——20261111 ZJH S5 评审 S3：窗口已撤，09-30 起图上会话又回到本类（见下面 m_pSetup），这段是历史

    vision::Solution&           m_solution;
    const vision::ToolRegistry& m_registry;  // 20261031 ZJH 工具注册表（算子规格、输出字段），组合根持有
    // 20260922 ZJH **当前方案路径的取值回调**（用户 09-22：换型后存盘会写错文件）。
    // 本窗口在 main.cpp 的 main() 里先构造（editor），而 RecipeManager（recipeMgr）要到后面才建（声明顺序是为了析构顺序，有注释钉着），
    // 所以拿不到构造参数，只能事后注入。注入的是"怎么问"而不是"答案"——
    // 存一份答案就会陈旧，这个 bug 正是那么来的。空回调 = 没有换型能力，退回 m_strSolutionPath
    std::function<QString()>    m_fnCurrentPath;
    // 20261024 ZJH P2-a2 注：界面开机已不装内建缺省方案——路径空时是临时空方案（saveSolutionFile 一律不存）；下面说的「内建缺省方案」只剩老调用 / 无头路径
    QString                     m_strSolutionPath;   // 20260907 ZJH 保存目标；空串 = 内建缺省方案，存回 Solution::defaultPath()（同 RunWindow::closeEvent 的终审 C1 口径）

    UndoSession* m_pUndoSession = nullptr;     // 20261025 ZJH P2-b：方案会话的撤销栈（没接 = 编辑器自己的栈）
    CommCheckFn m_fnCommCheck;                 // 20261101 ZJH P2-2：comm 段的校验（组合根注入 CommConfig::fromJson）
    PlcChannelDialogFn m_fnPlcChannelDialog;   // 20261101 ZJH P2-2：开「新建 PLC 通道」对话框的钩子（空 = 真弹）
    QVector<QShortcut*> m_vecUndoShortcuts;    // 20261025 ZJH P2-b：编辑器自己挂的撤销 / 重做快捷键（接了会话就停掉）
    FlowCanvasModel m_model;      // 本地草稿：画布的唯一数据源，与 m_solution 里的 flow 只在「应用到运行」时合流

    EditorToolBar* m_pToolBar  = nullptr;   // 20261031 ZJH 编辑器顶栏
    ToolBox*       m_pToolBox  = nullptr;   // 20261031 ZJH 左侧工具箱
    FlowListView*  m_pFlowList = nullptr;   // 20260914 ZJH M1-T7c：左栏下半的向导视图（拓扑序列表，与画布双向同步选中）；20260930 ZJH 部件交出去后改住右栏页签「流程」；20261104 ZJH S2：改住工具流程区「列表」那一页
    QSplitter*     m_pLeftSplit = nullptr;  // 20260930 ZJH 独立窗口版面的左栏 { 工具箱 | 流程清单 }；留成员是为了 setPanelsDetached(false) 能把清单放回来
    QVector<vision::NodeBrief> m_vecLastBriefs;   // 20260914 ZJH M1-T7c：最近一次喂给画布的结果，模型变了重摆列表时结果列不清空
    std::shared_ptr<const vision::DisplayPack> m_pTrialDisplay;   // 20261102 ZJH P3-4：最近一次本地试跑的显示包（检查项按草稿名；换工位清掉）。20261112 ZJH 评审建议 4：**就是最近一轮的原包**，不掺合并——单节点 / 运行到此那一轮它只含这一轮跑的节点，叠加、简报、bOk 都是那一轮的
    QVector<abi::CheckItem> m_vecTrialItems;                      // 20261112 ZJH 走查修复二评审：工位的「最近一次」检查项（草稿名）——整条跑 = 这一轮的；不是整条跑 = 这一轮新项并进上一份（updateTrialItems）。总表 / 步骤条 / 读数标红读它，不读 m_pTrialDisplay->items
    QSet<QString>           m_setTrialStale;                      // 20261112 ZJH 走查修复二复审 N3：m_setTrialNoValue 里「因来历不新鲜（上游改过 / 换过图）」而作废的那部分（不含失败 / 没出项的）——单跑落地后据它排一次自动补跑
    bool                    m_bStaleFillInFlight = false;         // 20261112 ZJH 复审 N3：已经为补齐下游排过一次自动补跑、还没落地——防循环：补跑那一轮不再触发补跑
    QSet<QString>           m_setTrialNoValue;                    // 20261112 ZJH 上面那份里改成缺值的节点（草稿名）：来历不新鲜 / 这轮跑了没出项（见 trialNoValueNodes）
    QString m_strTrialStation;                                    // 20261102 ZJH P3-4：那一次试跑的是哪个工位
    bool    m_bBriefsFromTrial = false;                           // 20261104 ZJH P1 评审第 2 条：工具流程此刻的简报来自那一次试跑（产线记录还没顶过它）
    FlowCanvas*    m_pCanvas   = nullptr;         // 20261031 ZJH 节点画布
    PreviewStrip*  m_pPreview  = nullptr;   // 20261031 ZJH 预览条（大图）
    PropertyPanel* m_pProps    = nullptr;   // 20260907 ZJH 可编辑模式：**不调** setReadOnly(true)（缺省即可编辑），编辑器就是改配方的地方
    QSplitter*     m_pMidSplit = nullptr;   // 20260909 ZJH U1-d Task 6：中列竖向分割器（画布 | 预览条）。原注释还写着"ROI 编辑期要临时改它的份额"——那件事随 lockEditorUiForSetup 一并移出，现在只在构造期摆版面时用到

    // 20260907 ZJH 评审修复轮 1（I3 / Ruling 13）：原先这里有 m_pStationBox / m_pPreviewFreezeBtn 两个靠
    // findChild 从 Task 4 控件内部摸出来的子部件指针（ROI 编辑期要禁「换工位」「换帧」两个入口），已整体
    // 删除——EditorToolBar::setStationEnabled / PreviewStrip::setFreezeEnabled / EditorToolBar::setCurrentStation
    // 三个正式接口落地后不再需要绕过公开接口。两条纯信号槽的兜底保留（onStationChanged 顶部的 roiEditing

    QString m_strStation;       // 当前正在编辑的工位；空串 = 还没载入过任何工位（构造函数刚起步的那一瞬）
    QString m_strPreviewNode;   // 预览条只叠加这个节点的图元；空串 = 全部节点

    // 20260909 ZJH U1-d Task 6：Task 4 的 m_pSetupView / m_pSetup（PreviewStrip 适配器 + 节点设置控制器）与
    // m_lstMidSizesBeforeRoi 三个成员整体删除。两个类本身**保留**且仍在用——当时宿主换成了独立的
    // NodeSetupWindow，编辑器这一侧只负责把用户的意图 emit 出去。20261111 ZJH S5 评审 S3：这段已不成立——09-30 起 m_pSetupView / m_pSetup 又由本类持有
    // （见下面 1012 行附近的成员），节点设置窗口与它的 NodeSetupWindow.h 都已撤；Task 4 那条"控制器与适配器的析构期一律不得触碰视图"的约束在本类里重新有落点

    // 20260907 ZJH 评审修复轮 1（I5）：方案已改、运行未按它重建。与 m_model.dirty() 是两个不同的事实
    // （理由见类头注释），按钮高亮取两者的或，askDraft 只看 dirty()。关窗不清它（窗口只是隐藏，下次打开
    // 同一工位还能接着重试），换工位时清（它说的是"这个工位的运行没跟上"，新工位不该继承）
    // 20260922 ZJH 窗口收敛第②步：部件已交给运行画面的调机态摆，本窗口不再露面。
    // 为真时 openStation 只切工位、不 show 自己
    bool       m_bPanelsDetached = false;

    // 20261004 ZJH 改了就生效之后这个标志的意思变成「方案已按画布改了结构、运行还按旧流程装着」。它说的是整个运行
    // （重装是全量的），不是某一个工位：换工位不清；运行真按当前方案重装过（rebuildRuntime 成功 / 换型 markRuntimeRebuilt）才清
    bool       m_bRebuildPending = false;

    // 20260909 ZJH U1-d Task 3：本地执行（试跑一帧 / 运行到此）
    // 构造函数里 new 并把 this 当父对象，随窗口一起析构（析构里等工作线程收尾，见 LocalFlowRunner 的析构注释）。
    // 界面线程一律只调 start()，绝不调 runSync()——后者在调用线程同步跑 instantiate/run，形状匹配训练是秒级起步，
    // 在主线程上跑就是界面假死（LocalFlowRunner.h 里那条 I2 硬性约定）
    LocalFlowRunner* m_pLocalRunner = nullptr;
    // 20260909 ZJH 本地结果态：画布配色与预览画面来自一次本地试跑，不是产线记录流。为真时 onFlushed 整条早退——
    // 否则下一条实时记录（连续模式下 100 ms 就来一条）立刻把用户刚跑出来的结果覆盖掉，本地试跑等于白点。
    // 退出这个态有三条路：用户按「冻结」取消（= 我要回实时）、换工位（loadStation）、应用到运行成功
    bool             m_bLocalResult = false;
    // 20260909 ZJH 本次本地运行的目标节点（空 = 整条试跑）。两处要用：完成后预览按它过滤叠加（「运行到此」时
    // 用户关心的就是这个节点画了什么），以及提示区措辞的分叉（整条才写 OK/NG，截断的只报"跑到哪、有无异常"）
    QString          m_strLocalNode;
    QString          m_strLocalHintPrefix;   // 20260930 ZJH 这次运行结论前面要接的那句（runLocal 的 strHintPrefix，派工时记下）
    // 20260909 ZJH 修复轮 1（I2）：本地运行的「世代号」，防陈旧结果覆盖新画布。本地运行是异步的（工作线程
    // 跑，finished 排队投回主线程），派工之后用户完全来得及换工位、点「应用到运行」——那之后画布上已经是
    // 另一份拓扑，旧那次的结果落地会给新画布上色、还把 m_bLocalResult 重新置真，从此实时记录被永久挡住。
    // 规则：任何一次"本地结果作废"的事件（换工位 / 应用成功 / 只重试重建成功 / 退出本地结果态）都 ++Epoch；
    // runLocal 把当时的 Epoch 抄进 m_nPendingEpoch，onLocalRunFinished 发现两者对不上就整条丢弃这次结果
    int              m_nLocalEpoch   = 0;
    int              m_nPendingEpoch = 0;  // 20261031 ZJH 派工时抄下的世代号，结果回来时与当前世代比
    // 20260926 ZJH P3 复查 R15：跑的途中改名作废在途结果时，作废后的世代号。结果回来时世代还等于它，说明作废就是改名造成的、
    // 之后没有换工位 / 应用这类自带提示的作废——提示区要说一句，不然 sticky 的「运行到「X」…」一直挂着。-1 = 没有
    int              m_nRenameStaleEpoch = -1;
    QSet<QString>    m_setRunNames;   // 20260926 ZJH R16：在途那次运行的节点名（runLocal 派工时记），改名只碰到它们才作废
    // 20260925 ZJH A8（阿丘「实时刷新」yxcl1.png；规格「主窗口改参即跑」）：本地结果态下改了参数，
    // 停手 300 ms 自动只重跑这个节点（上游沿用上轮）。（当时）节点设置窗口早就这样了（S5：窗口已撤），主窗口原先只把信号转出去，
    // 用户对着试跑结果调阈值，每改一次都要再点一次运行
    // 20260925 ZJH B2（Ruling B2）：改名前点名其它配方。组合根注入（本类不认识配方目录）；空 = 不查
    std::function<QStringList(const QString& strStation, const QString& strNode)> m_fnRecipesHoldingNode;
    QHash<QString, QVariantList> m_mapLastScalars;   // 20260925 ZJH B2：上一次本地试跑的标量表（「选…」窗的试跑值列）
    // 20261111 ZJH S4b：「看第几个」（见 onInstanceChosen）。m_strInstSource = 选中的工具所在逐个检测区的源（草稿名；空 = 不在区里，下拉收起）；
    // m_nInstViewed = 正看第几个（0 起，-1 = 还没有）；m_bInstPicked = 用户在这个工具上亲手选过（换选中时清）；m_lstInstOks = 各个的结论（选项上标 NG 用）；
    // m_bInstCavity = 源这一轮是固定穴位模式（选项写「k 号穴」）；m_vecInstImages = 最近一次试跑每个的图（下标 = 第几个，没跑的个是空表）
    QString      m_strInstSource;
    QString      m_strInstNode;            // 20261111 ZJH S4b：上面这份状态是为哪个工具记的（换了工具才清；同一个工具被重选不清）
    int          m_nInstViewed = -1;
    bool         m_bInstPicked = false;
    QVariantList m_lstInstOks;
    bool         m_bInstCavity = false;
    QVector<QHash<QString, HalconCpp::HImage>> m_vecInstImages;   // 20261111 ZJH S4 评审 I5：只留正看那一个的图（别的个是空表）
    bool         m_bInstHasImages = false;   // 20261111 ZJH S4 评审 I5：最近一次试跑里各个有没有出图（本来就不出图的工具不为补图白跑）
    QHash<QString, QString> m_mapPartialSig;   // 20261111 ZJH S4 评审 I3：节点 → 「这份来历下只跑过第 k 个」的来历（不进 m_mapRunSig；maybeRunSelected 据此不兜圈重跑）
    QHash<QString, QVariantList> m_mapFullScalars;   // 20261111 ZJH S4 评审 I3：最近一次整组试跑的标量表（开放结果页只认它；只跑第 k 个的不覆盖）
    std::function<void(const LocalRunRequest&)> m_fnRunSeen;   // 20261111 ZJH S4b 用例口：每派一次工就调它一回（看发出去的请求）

    // 20260926 ZJH B5 后半（阿丘 txcz.png / gdlt.png）：编辑器预览条也能切「底图 | 输入 | 输出」——只在**本地结果态**
    // 有效（画面冻在这次试跑的那一帧上，替身铺在它上面）；退出本地结果态（换工位 / 应用 / 重建）一律扔掉，
    // 实况帧流回来时画面上不能还挂着一张旧输出图。做法与（已撤的）节点设置窗口一致：只换画面（HalconView 显示替身），
    // currentFrame() 仍是底图，下一轮试跑的帧、ROI 都不受影响。图连同 view.pFrame 一起持（Frame::pKeepAlive 注释里的寿命契约）
    QHash<QString, HalconCpp::HImage> m_mapLastImages;
    abi::FramePtr m_pLastImagesKeep;                 // 20261031 ZJH 上面那些图所属的帧，钉住它让图的内存不被回收
    QHash<QString, QVariantList> m_lastInputBases;   // 20261012 ZJH Q5 评审 A-5：试跑时各节点看到的输入基准（草稿名 → 位姿六元组），同上一并扔
    int     m_nViewWanted = 0;         // 用户想看哪张：PreviewStrip::ImageView 的整数值（0 底图 / 1 输入 / 2 输出）
    QString m_strOutputWanted;         // 想看哪张输出（键 = 节点.字段，不记序号：张数一变序号就错）
    void dropLastImages();             // 退出本地结果态：扔掉图、画面回底图、切换器收起
    void applyImageView();             // 按「想看哪张」与「这一轮有哪些」摆切换器并换画面
    NodeImageViews currentImageViews() const;   // 选中节点这一轮能切到哪几张（按试跑用的那份合并流程算）
    // 20260925 ZJH B2 第三段：右栏「参数｜结果」。propsWidget() 交出去的是这个页签容器，运行画面照旧只当一个部件摆
    // 20260930 ZJH 部件交出去之后多一页「流程」（m_pFlowList），见 setPanelsDetached（20261104 ZJH S2：这一页撤了，清单进工具流程区）
    QTabWidget*      m_pPropsTabs = nullptr;
    // 20261011 ZJH Q2b-T4：工具流程视图（运行画面接管后摆进左栏上半）。20261104 ZJH P3a：守卫指针——宿主换父摆走后先于编辑器销毁时自动清空（刷新图像源页会碰它）
    QPointer<ToolFlowView> m_pToolFlow;
    // 20261011 ZJH Q2b-T5：工具工作区（运行画面接管后摆在中间）。20261104 ZJH P3 评审第 5 条：守卫指针——宿主先于编辑器销毁时自动清空
    //（延后排的工作区刷新到点会碰它；原来是裸指针，悬空了还判非空）
    QPointer<ToolWorkspace> m_pWorkspace;
    // 20261015 ZJH Q13c-T4：「配方参数和结果」页（挂在工具流程面板的页签上；20261103 ZJH S1b：不挂页签了，运行画面换父进「输出」步骤页，没人接时认本对象作父藏着）
    // 20261104 ZJH P3 评审第 5 条：守卫指针——随宿主没了自动清空（工作区刷新一开头就刷它，原来裸指针悬空就崩）
    QPointer<ExposePage> m_pExposePage;
    QHash<QString, QVector<vision::ExposedValue>> m_mapLastExposed;   // 20261015 ZJH Q13c-T4：工位 → 产线最近一轮的开放结果值（换型清空）
    QHash<QString, QStringList> m_mapWsExtraParams;    // 20261011 ZJH Q2b-T5：工作区「+」加的参数页签（节点 → 键；会话内）
    QHash<QString, QStringList> m_mapWsExtraResults;   // 20261011 ZJH Q2b-T5：工作区「+」加的结果页签（节点 → 字段；会话内）
    // ---- 20261021 ZJH Q17-P1（设计 R1）----
    bool m_bGateBypass = false;   // 20261021 ZJH 「仍然写入」那一次：引用闸放行
    quint64 m_nGateGen = 0;       // 20261021 ZJH Q17 评审 A-4：载入代号（换工位 / 换型重载 / 撤销重做 +1）——顶栏「仍然写入」认它，变了就作废
    bool routeRoiToTemplatePage(const QString& strKey);   // 20261021 ZJH Q17 评审 B-F7：训练区点的是模型框类区域、接了模板页——转过去（真 = 已转 / 已说原因）
    QPointer<NodeResultView> m_pWsResult;   // 20261021 ZJH Q17-P2（设计 R2）：工作区说明栏的「全部结果」（与右栏那份同一份数据；20261104 ZJH P3 评审第 5 条：随工作区没了自动清空）
    void changeWsTabs(const QString& strNode, const QString& strParam, const QString& strResult, bool bAdd);   // 「+」加 / 收起页签：节点在方案里就存进方案（取舍 D-b），否则记会话
    bool ensurePanelOn(const QString& strNode);   // 训练区要的「当前节点」= 属性面板承载的那个（取舍 D-c）：没对上就让面板换过去；节点不在方案 = 假（已报原因）
    void hintCorrection(const QString& strNode, const QString& strKey, const QVariant& requested);   // 写成之后方案里的值与要写的不同（被钳了）：顶栏说改成了多少
    // 20261104 ZJH P2a：工作区页签与整页右栏参数行共用的两个改值入口（数值：写 + 钳了说一句；别的种类：写）——同一条写路，不另开直写方案的路。
    // 参数按值收（同原来的接法）：发信号的给的常是它模型里字段的引用，写值之后它重建、旧模型没了，引用随之悬空
    void onWsValueEdited(QString strNode, QString strKey, double dValue);
    void onWsParamEdited(QString strNode, QString strKey, QVariant value);
    // 20261104 ZJH P2a：整页右栏上块的参数面板（宿主换父摆走；没宿主时认本对象作父、藏着）。20261104 ZJH P3 评审第 5 条：守卫指针（同工作区）
    QPointer<SideParamPanel> m_pSideParams;
    void refreshWorkspace();                  // 20261011 ZJH Q2b-T5：按此刻的选中、草稿、方案参数、上次结果重给工作区
    // 20261111 ZJH S1：计算工具的规则表（占工作区图像位）。refreshRulesPanel 在 refreshWorkspace 里按此刻选中的节点重喂：
    // 不是计算节点 = 清空对着的节点；方案里的规则没变且表里有没写对的行 = 不重喂（别冲掉用户正在改的）；写回途中（m_bRulesSaving）不重喂（写回在表自己的信号里）
    void refreshRulesPanel(const vision::Flow& flowEff, const QString& strNode);
    // 20261111 ZJH S1 评审 I1：「调机画面露着」的判据不能只看预览条（选中计算工具时预览条给规则表让位、是藏着的）：预览条或规则面板任一露着就算。
    // 返回那个露着的部件（都没露 = 空）；生产态 / 无头两者都不露，口径不放宽
    QWidget* setupScreenWidget() const;
    // 20261111 ZJH S1 评审 I2：换选中之前，焦点还在规则面板里（单元格编辑器 / 表达式框）就先让它失焦提交——提交按规则表此刻对着的旧节点写、绝不发生在工作区重建中途
    void commitRulesEditor();
    // 20261111 ZJH S1 评审 建议 2：规则表的只读态（生产态 / 没「改参数」权限 / 参数锁定）与原因，照图像源卡片的 bEditParams / strNoParamsWhy 先例
    void syncRulesReadOnly(const vision::FlowNode* pNode);
    QHash<QString, QVariantList> freshTrialScalars(const QString& strNode);   // 20261111 ZJH S1 评审 I1：喂试算栏的标量表（旧来历 = 空表）
    QPointer<RulesPage> m_pRulesPage;         // 20261111 ZJH S1：规则表（挂在 m_pRulesHost 里；宿主先没了 = 空）
    QPointer<QWidget> m_pRulesHost;           // 20261111 ZJH S1：装规则表的滚动区（交给工作区当 Calc 的专用面板）
    QString m_strRulesNode;                   // 20261111 ZJH S1：规则表此刻对着的计算节点（草稿名；空 = 没对着）
    QString m_strRulesPlan;                   // 20261111 ZJH S1：最近一次喂给规则表的方案里的规则原文（判断方案有没有被别处改过）
    bool m_bRulesSaving = false;              // 20261111 ZJH S1：正在经规则表的写回函数写方案（refreshWorkspace 此时不重喂表）
    int m_nWsRefreshDepth = 0;                // 20261104 ZJH P3a：正在 refreshWorkspace 里几层（图像源页从别处刷新时才另排一次工作区刷新：右栏「图像源读」的选项跟上）
    void refreshWorkspaceCalib();
    void dropIdleCameraTab(WsModel* pModel) const;   // 20261111 ZJH 标定 P4：单相机工位读盘的图像源去掉「相机」页签
    QString selectedToolCamera() const;   // 20261111 ZJH P4：选中工具量的是哪台相机（多相机工位才有；空 = 主相机 / 单相机）             // 20261102 ZJH P3-2：工作区「未标定」提示按这个工位此刻标没标定（refreshWorkspace / refreshParams 都调）
    // 20261104 ZJH P3a（P2a 报的相邻问题）：图像源页的三个指针改成守卫指针——页换父进了参数面板、面板又被宿主（运行画面）摆走，宿主先于编辑器销毁时它们自动清空；用到处一律判空
    QPointer<QLabel> m_pSourcePage;           // 20261011 ZJH Q2b-T6：工具流程面板的「图像源」页（只读）（20261103 ZJH S1a：只剩一行摘要）
    QPointer<InfoTip> m_pSourceTip;           // 20261103 ZJH S1a：说明全文的 ⓘ（相机、触发、超时、同步线、去哪改）
    QPointer<QWidget> m_pSourceHost;          // 20261021 ZJH Q17-P3：「图像源」页本身（20261104 ZJH P3a：只剩一行说明 + ⓘ，住在参数面板里；相机区挪进工具面板卡片）
    bool m_bPreviewPinned = false;            // 20261021 ZJH Q17-P4：预览条钉着宿主给的图
    // ---- 20261027 ZJH A3-a3b 样本库 ----
    QPointer<SamplePanel> m_pSamplePanel;  // 工作区说明栏「样本」页（20261104 ZJH P3 评审第 5 条：随工作区没了自动清空）
    SampleSourcesFn m_fnSampleSources;         // 最近的生产图（组合根给）
    SampleRunnerFn  m_fnSampleRunner;          // 挑图用的专用批跑器（组合根给；第一次挑时才要）
    BatchRunner*    m_pSampleRunner = nullptr;  // 要来的那个（不拥有）
    struct SamplePick;                         // 在挑的那一批（定义在 .cpp：开始时记下的、逐张落盘的）
    std::unique_ptr<SamplePick> m_pPick;       // 空 = 没在挑
    QString         m_strSampleMsg;            // 最近一次动作的结果（给「样本」页）
    QString         m_strSampleMsgKey;         // 那句话是哪个「工位/节点」的
    QString         m_strLastSourceFile;       // 最近一次试跑读的源文件（当前图入库时记来源；相机来源为空）
    void syncSamplePage();                    // 选中的是 AI 工具才露「样本」页，并按样本库、试跑结果、调机态与权限摆字与按钮
    QString sampleNodeNow(QString* pType) const;   // 选中节点在方案里的名字（没应用 / 没选 = 空）与类型
    QString sampleDirFor(const QString& strStation, const QString& strNode) const;   // 样本目录（配方资产前缀 / 工位 / samples / 节点）
    bool sampleEditAllowed(QString* pWhy) const;   // 能不能加样本：调机态 + 改参数权限（不能时 *pWhy 说原因）
    // 「当前图加为」能不能裁：上一轮试跑有这个工具的输入图、矩形模式还要有它看到的输入基准。能时交回取图参数与基准
    bool sampleCurrentReady(SampleCropParams* pParams, QVariantList* pBase, QString* pWhy) const;
    BatchRunner* ensureSampleRunner();        // 第一次挑时向组合根要批跑器、接上信号与逐张回调
    void onSampleAddCurrent(bool bOk);        // 「当前图加为 OK / NG」
    void onSamplePick(bool bOk);              // 「从生产里挑」：起专用批跑器
    void onSamplePickItem(const ImageSetEntry& entry, const LocalRunResult& result);   // 逐张：当场裁图落盘
    void onSamplePickDone(const QVector<quartz::ui::BatchItemResult>& vecResults, bool bCancelled);   // 批跑完：核对后登记一步撤销
    QString samplePickDrift(const SamplePick& pick) const;   // 这一批开始之后配方 / 工位 / 节点 / 样本目录变没变（变了交回原因）
    // ---- 20261027 ZJH A4 训练 ----
    TrainSupport m_train;                     // 组合根给的训练件
    // 训练段：在途 / 训好了 / 失败一句、能不能送 / 部署 / 放弃 / 退回 / 导入、两条设置
    void fillTrainState(const QString& strNode, const QString& strType, const vision::FlowNode* pNode, bool bGateReady,
                        const QString& strGateText, bool bEdit, const QString& strEditWhy, SamplePanelState* pS) const;
    void onTrainSend();                       // 「送去训练 / 送去标注」
    void onTrainDeploy();                     // 「部署到本配方」
    void onTrainAbandon();                    // 「放弃」
    void onTrainRollback();                   // 「退回上一版」
    void onTrainImport();                     // 「导入交付包…」
    void onTrainPickPath(bool bExe);          // 选姊妹项目 exe / 训练机共享目录
    // 交付包拷进本配方的模型目录、模型指过去、上一版记下（一步撤销 + 审计）；*pMsg = 给人看的结果
    // 20261027 ZJH 评审 I8：strReuseRel 非空且在盘上 = 再部署（撤销部署之后）：不再拷、只把模型指回那一份；*pDeployedRel 交回模型指向（相对配方目录）
    bool deployPackage(const QString& strNode, const QString& strPkgDir, const QString& strStepText, QString* pMsg,
                       const QString& strReuseRel = QString(), QString* pDeployedRel = nullptr);
    void commitModelParams(const QString& strNode);   // 20261027 ZJH 评审 I1：模型两个参数改了之后的尾巴（面板、另外两个窗口、善后）
    bool trainSettingsAllowed(QString* pWhy) const;   // 20261027 ZJH 评审 I2：改训练设置（调机态 + 系统设置权限）
    // 已落盘的一批新图：落索引、登记一步撤销（文件：索引改前 + 新图）、记审计；交回索引落没落盘（没落 *pIndexErr 说原因）
    bool recordSampleStep(const QString& strStation, const QString& strNode, SampleLibrary& lib, const QStringList& lstNewFiles, bool bOk, QString* pIndexErr);
    void refreshSourcePage();                 // 20261011 ZJH Q2b-T6：按当前工位重写「图像源」页
    // 20261026 ZJH P2-c3：「图像源」页的相机区（曝光、增益、像素当量）。20261104 ZJH P3a：图像源工具页图上方的卡片，交给工具工作区摆（换父进工作区，工作区又被宿主摆走）——
    // 守卫指针：宿主先于编辑器销毁时自动清空，用到处一律判空
    QPointer<SourceCameraPanel> m_pSourceCams;
    SourceCameraHooks m_srcHooks;                 // 20261026 ZJH P2-c3：组合根给的钩子（加了一个撤销后刷新）
    QString m_strSourceSig;                       // 20261026 ZJH P2-c3 评审 S1：上一次摆页面时的签名（没变不重摆：重摆要现读相机）
    QString sourcePageSignature() const;          // 20261026 ZJH 页面依赖的东西摆成一串（工位、相机表、图像源与它读哪台、方案里的曝光增益、像素当量、能不能改）——不碰相机
    void refreshSourcePageIfChanged();            // 20261026 ZJH 签名变了才重摆（改参 / 撤销 / 外部改 / 切调机态都来问一次）
    void refreshToolFlowCameras();                // 20261026 ZJH P2-c2：工具流程框上「读哪台相机」（多相机工位；相机表 / 图像源变了跟着换）
    void onSourceFeatureEdited(const QString& strCamera, const QString& strKey, const QString& strValue);   // 20261026 ZJH P2-c3：页上改了相机参数
    void onSourceCameraChosen(const QString& strNode, const QString& strCamera);                          // 20261026 ZJH P2-c3：页上给图像源选了相机
    // 20261103 ZJH 用户 11-03「我无法配置单工位 4 相机」：图像源页改工位相机表（加 / 移除、图像源接新相机），走组合根 fnSetStationCameras、一步结构撤销
    void onSourceNewCamera(const QString& strNode);                                    // 20261103 ZJH 「读哪台」选了「新增一台相机…」
    void onAddSourceCamera(const QString& strStation);                                 // 20261103 ZJH 「加一台相机」
    void onRemoveSourceCamera(const QString& strStation, const QString& strCamera);    // 20261103 ZJH 某台相机的「移除」
    // 20261103 ZJH 改表的共用一跳（没改成交回假、原因写 *pWhy 并上页脚）
    bool editStationCameras(const QStringList& lstCameras, const QString& strNode, const QString& strNodeCamera, const QString& strStepText, QString* pWhy = nullptr);
    QString stationCamerasNoEditWhy() const;   // 20261103 ZJH 当前工位此刻能不能改相机表（能 = 空串）
    // 20261103 ZJH U5：图像源页「触发」——此刻能不能改（能 = 空串）、改（同改相机表：草稿先了断 → 改前快照 → 组合根写方案并重装 → 一步撤销）
    QString stationTriggerNoEditWhy() const;
    bool editStationTrigger(vision::TriggerMode mode, QString* pWhy = nullptr);
    // 20261104 ZJH P3a（设计 §4 P3「等帧超时进右栏」）：右栏「等帧超时」——此刻能不能改（能 = 空串）、改（同改触发：草稿先了断 → 改前快照 → 组合根写方案并重装 → 一步撤销）
    QString stationTimeoutNoEditWhy() const;
    bool editStationTimeout(int nTimeoutMs, QString* pWhy = nullptr);
    // 20261104 ZJH P3a：选中的是图像源时它的来源 / 图片路径 / 转灰度三格（取检测排法的工作区模型那一份；不是图像源 = 空，*pNode 交回它的名字）
    QVector<WsParamTab> sourceNodeTabs(QString* pNode) const;
    // 20261104 ZJH P3a：图像源选中、按检测排法摆时右栏多两组——「采集」（帧率 / 帧序号，照参数显隐）与「工位 · 改了与设备页同一处」（等帧超时、图像源读）
    void addSourceSideRows(const WsModel& wsModel, WsSideModel* pSide) const;
    // 20261104 ZJH P3a：右栏参数面板的两个改值入口——工位属性的行（等帧超时）、图像源「读哪台」先截下（结构 / 工位写路），其余同工作区页签
    void onSideValueEdited(QString strNode, QString strKey, double dValue);
    void onSideParamEdited(QString strNode, QString strKey, QVariant value);
    QString freshCameraName() const;           // 20261103 ZJH 新相机名（相机N，避开方案里全部相机名）
    QString unusedSourceCamera() const;        // 20261103 ZJH 工位里还没有图像源在读的那台（插图像源时自动配；没有 = 空）
    bool sourceReadsCamera(const QString& strNode) const;   // 20261103 ZJH 这个图像源读不读相机（不是 file / folder）
    NodeResultView*  m_pResult = nullptr;   // 20261031 ZJH 右栏「结果」页
    void             refreshResultView();   // 按预览节点与上一次试跑重填「结果」页
    QTimer*          m_pAutoRunTimer = nullptr;   // 20261031 ZJH 改参自动重跑的停手计时器，300 毫秒单发
    QTimer*          m_pSyncTimer = nullptr;      // 20261004 ZJH 改了就生效：0 ms 单发，同一轮事件里的几次画布改动合成一次同步
    QTimer*          m_pRebuildTimer = nullptr;   // 20261004 ZJH 产线在跑时停手 1.5 s 再让运行跟上（连续编辑只重装一次）
    QString          m_strAutoRunNode;   // 去抖期间最后改的是哪个节点
    void             scheduleAutoRun(const QString& strNode);  // 20261031 ZJH 本地结果态下改了参数：记下节点，停手后只重跑它
    // ---- 20261102 ZJH 钉图 P2（用户 11-02「卡尺没有像 visionpro 一样直接生效能看到抓到的边」「还是不对每次都要运行」）：改了就在调机图上当场重算 ----
    // 自动重算排的是哪一种（同一个 300 ms 去抖计时器）：整条（进工位）> 改了的节点 > 选中的节点——高的盖低的，低的不盖高的（高的跑完再看选中的缺不缺）
    enum class AutoRunKind { None = 0, Select = 1, Node = 2, Full = 3 };
    AutoRunKind      m_eAutoRunKind = AutoRunKind::None;   // 20261102 ZJH 排着的那一种（None = 没排）
    bool             m_bAutoRunAgain = false;   // 20261102 ZJH 到点时执行器正忙：这一轮回来再跑一次（只补一次，不排队）
    QString          m_strSelectTried;          // 20261102 ZJH 选中自动跑过的「节点 + 来历」：同一来历不再试（跑失败也不兜圈）
    // 忙时来的、要补跑的那一次（手点的试跑 / 运行到此，或带结论前缀的自动运行：训练、掩模之后）。只留最新一次
    struct PendingRun {
        bool        bActive = false;                 // 20261102 ZJH 有没有
        QString     strStopAfter;                    // 20261102 ZJH 跑到哪个节点为止（空 = 整条）
        QString     strOnly;                         // 20261102 ZJH 只跑哪一个（空 = 不单跑）
        bool        bSelectTarget = false;           // 20261102 ZJH 跑之前换不换选中
        TrialOrigin origin = TrialOrigin::Auto;      // 20261102 ZJH 谁发起的（手点才可能真发）
        QString     strHintPrefix;                   // 20261102 ZJH 结论前接的那句
    };
    PendingRun       m_pendingRun;              // 20261102 ZJH 忙时排下的那一次
    bool             m_bLocalQuiet = false;     // 20261102 ZJH 在途这一轮是自动重算（见 runLocal 的 bQuiet）
    bool             m_bLocalOverride = false;  // 20261102 ZJH 在途这一轮跑的是图集指定的那张（不是调机图：不记来历）
    bool             m_bOverrideShown = false;  // 20261102 ZJH 大图上此刻摆的是图集那张的结果（点别的工具不自动换回调机图）
    QTimer*          m_pQuietHintTimer = nullptr;   // 20261102 ZJH 自动重算 300 ms 还没回来才在顶栏挂「运行到「X」…」
    QString          m_strQuietRunning;         // 20261102 ZJH 那一句（派工时记下）
    QString          m_strQuietHint;            // 20261102 ZJH 自动重算最近写在顶栏的那句（下一轮没错时撤掉它）
    // 大图上的结果是「哪张调机图 + 哪份参数」跑出来的：节点（草稿名）→ 来历（调机图身份 + 它与全部上游的类型 / 启用 / 前驱 / 参数）。
    // 选中一个工具时据此判「这张图上有没有它这一轮的结果」；改参的自动重算据此判前驱是不是新的（是就单跑，不是就运行到此）
    QHash<QString, QString> m_mapRunSig;        // 20261102 ZJH 已经在大图上的
    QHash<QString, QString> m_mapPendingSig;    // 20261102 ZJH 在途那一轮派工时算的（结果回来按实际跑了谁收进上面那张）
    bool    autoRunReady();                                   // 20261102 ZJH 此刻能不能自动重算（本机工位、不是装配主干、调机画面露着且有调机图，或已在本地结果态）
    void    queueAutoRun(AutoRunKind eKind, const QString& strNode);   // 20261102 ZJH 排一次自动重算（去抖；按优先级合并）
    void    runAutoNow();                                     // 20261102 ZJH 去抖到点：忙就记「跑完再跑」，否则按种类派工
    void    maybeRunSelected();                               // 20261102 ZJH 选中的工具在这张图上没有这一轮的结果：排一次跑到它
    void    queueAfterUndo();                                 // 20261102 ZJH 钉图 P3：撤销 / 重做做成了——排一次「补旧的」重算（撤销也是改了）
    // 20261102 ZJH 钉图 P4b：按选中的工具与上一轮试跑的结果表摆大图下面的幅值曲线（这一轮有 <工具>.profile 就露、阈值线摆在工具此刻的阈值上；没有就收起）
    void    refreshProfileChart();
    // 20261104 ZJH P3c（设计 §4 P3「卡尺：波形顶上加一行标题」）：卡尺波形顶上那一行——参数取草稿 + 方案此刻的有效值（规格缺省补齐），
    // 量到的值取上一轮试跑（同图下读数那个字），没量到取它这一轮的错误串第一行（caliperWaveTitle 拼）。nInst = 逐个检测画的是第几个（-1 = 不是）
    QString caliperWaveTitleFor(const QString& strNode, int nInst) const;
public:
    // 20261103 ZJH 用户 11-03 照 DEMO：卡尺波形图上单击 dT（线上位置）——吸附到 max(3, 2σ) 内最近的峰，锁定那条边：
    // 自动档写通道 / 极性 / 尺度 / 位置 / 对比度 / 位置容差 / 信噪比门槛（卡尺试选时已在波形里给好），阈值档写位置与边极性；取边改「指定位置」。
    // 一步撤销、改了就跑。边对模式、附近没有峰、自动档点了不可选的峰：不写、顶栏说为什么
    bool    lockCaliperEdge(const QString& strNode, double dT, QString* pWhy);
private:
    QString pinRunKey(const abi::FramePtr& pFrame, bool bRoutesOnly = false, const QString& strRoutesId = QString()) const;     // 20261102 ZJH 调机图的身份（相机名 | 帧号 | 时刻 | 件号 | 标定）；20261111 ZJH bRoutesOnly：第一路没有调机图、只有别的路各自钉了图时给一个固定身份
    QHash<QString, QString> runSigs(const vision::Flow& flow, const QString& strPinKey) const;   // 20261102 ZJH 流程里每个节点的来历
    QHash<QString, QString> currentRunSigs();                 // 20261102 ZJH 此刻（草稿 + 方案参数 + 钉着的调机图）各节点的来历；没有调机图为空
    bool    nodeResultFresh(const QString& strNode, const QHash<QString, QString>& mapNow) const;   // 20261102 ZJH 大图上这个节点的结果是不是此刻这份来历的
    // 20261112 ZJH 走查修复二评审 B1 / I1 / I2：一轮结果回来后更新 m_vecTrialItems / m_setTrialNoValue（整条跑 = 整份换；其余 = 只换真跑了的节点，沿用的旧项过来历新鲜度）
    void updateTrialItems(const LocalRunResult& result);
    QString quietRunError(const LocalRunResult& result) const;   // 20261102 ZJH 自动重算这一轮该用红字说的那句（哪个工具、什么原因）；没错为空

    // 20260930 ZJH 大图上直接框选 ROI（用户 09-30：「在图上编辑不再弹出这个框」，框选条摆在预览条标题行下面）。
    // 编辑的全部讲究（冻结画面、钉住工位 / 节点防串台、确定走 PropertyPanel::applyRoi 热更新、取消不写、画模型区即训练）
    // 都在 NodeSetupController 里跑熟了，本类只当它的宿主：给画面适配器与三个钩子，不另写一套
    PreviewStripSetupView* m_pSetupView = nullptr;   // ISetupView 到本类预览条的适配器
    NodeSetupController*   m_pSetup     = nullptr;   // ROI 链 + 20260930 起训练链与掩模 / 负区域会话（原与节点设置窗口同一份实现，S5 窗口已撤，现在只有本类用）
    void showPanelNode(const QString& strStation, const QString& strNode);   // 面板换节点的唯一出口：顺手刷框选条
    void refreshRoiTools();                           // 按面板此刻的节点重给框选条那组参数按钮
    void onRoiToolClicked(const QString& strKey);     // 框选条上点了某个参数：必要时先切形状，再开始框
    // 开始在大图上框 strKey（形状与当前值由调用方给）。已经在框别的：提示先收尾，不叠第二个
    void beginInlineRoiEdit(const QString& strKey, const QString& strShape, const QVariantMap& roi);
    void lockEditorUiForRoi(bool bLock);              // 控制器的 LockUiFn：框的时候锁画布选中、禁工位下拉
    void onRoiSessionStateChanged(bool bActive);      // 控制器的 sessionStateChanged：收尾时把画面与本地结果态摆回去

    // 20260930 ZJH 方案 G（用户 09-30 选 A「松手就生效」）：这一次框选的来龙去脉。
    // 流程：选区域 → 画框态（按住拖出新框）→ 松手写进参数 → 挂手柄微调（每次松手 / 改数字都写）→「完成」收起 /「取消」退回开始前
    struct RoiLive {
        bool     bActive = false;      // 正在画框或调手柄
        bool     bDrawing = false;     // 还在「按住拖出新框」那一步（还没有手柄，也还没写过）
        bool     bCommitted = false;   // 这一次已经写进过参数（取消时才需要退回）
        bool     bFroze = false;       // 画面是本流程冻住的（收尾解冻；本地结果态本来就冻着的不算）
        QString  strStation, strNode, strKey, strShape, strLabel;   // 钉住的目标（换节点也不串台）与给人看的名字
        QVariant varBefore;            // 开始前参数里的值（取消退回它）
        int      nTplIndex = -1;       // 20260930 ZJH 多模板时框的是第几份模板的模型区（每次写完镜像回它）；-1 = 单模板 / 不是模型区
    };
    RoiLive m_roiLive;                 // 20261031 ZJH 这一次框选的状态
    // 20261026 ZJH P2-d2（设计 2026-10-26-quartz-p2d-roi-base-design 裁定 P2d-1..5）：这一次框会话的基准换算——跟着上游基准走的工具运行时把 ROI 参数当参考系坐标，
    // 图上画的 / 摆的 / 数值框里的是这一帧的坐标，写进去之前换回参考系、摆柄之前换到这一帧。不随 m_roiLive 清（「完成」那一下写在会话收尾之后），下一次开框重算
    struct RoiBaseCtx {
        bool                 bActive = false;                    // 要换算
        QString              strStation, strNode, strKey;        // 哪个工位 / 节点 / 键（写参数钩子按它认）
        QString              strParamShape;                      // 参数的形状
        QString              strShownShape;                      // 此刻图上摆的形状（rect1 跟着转过的基准摆成 rect2）
        HalconCpp::HHomMat2D hoBase;                             // 参考系 → 这一帧（试跑记下的）
        bool                 bLastBoxed = false;                 // 最近一次写回按外接框写的（rect1 被转了 / 在转过的基准下新画正框）
        bool                 bResynced = false;                  // 20261026 ZJH 评审 3：写参数钩子刚把柄与数值框摆回存值（改数字那条别再按输入盖回去）
    };
    RoiBaseCtx m_roiBaseCtx;  // 20261031 ZJH 这一次框选的基准换算
    // 20261026 ZJH 这个键要不要按基准换（跟着上游基准走、上游有发基准的、不是模型区）；要换就把这一帧的基准填进 pOut；要换却没有这一帧的基准（没试跑 / 上游没定到）
    // 返回假、*pWhy 说原因（P2d-1：不让画——原来照样能画，写进去的是错的坐标）
    // 20261101 ZJH P1-3：pNeedTrial（可空）回写「拒的原因是还没有这一帧的试跑结果」（没试跑过 / 这个工具这一轮没记基准）——调用方据此自动试跑一帧
    bool roiBaseFor(const QString& strStation, const QString& strNode, const QString& strKey, const QString& strShape, RoiBaseCtx* pOut, QString* pWhy,
                    bool* pNeedTrial = nullptr) const;
    QString roiBaseHintSuffix() const;   // 20261026 ZJH 提示条后面那半句（框跟着定位；按外接框写了也说）
    // ---- 20261101 ZJH P1-3（用户 11-01：刚插进来的卡尺点「在图上画」被拒「先试跑一次」）：没试跑就自动试跑一帧，回来对同一节点同一个键再进一次框选 ----
    struct PendingDraw {
        bool    bActive = false;   // 20261101 ZJH 挂着一次「试跑后框选」
        QString strStation;        // 20261101 ZJH 发起时的工位
        QString strNode;           // 20261101 ZJH 发起时面板指着的节点（方案名）
        QString strKey;            // 20261101 ZJH 要框的区域键
    };
    PendingDraw m_pendingDraw;     // 20261101 ZJH 挂着的那一次（换节点 / 换工位 / 点了别的就作废）
    bool m_bDrawRetry = false;     // 20261101 ZJH 正在做「试跑回来再框」那一次：再拒就照实说原因，不再试跑（防循环）
    // 20261101 ZJH 自动试跑一帧（同顶栏「试跑一帧」的整条本地跑，通信一律拦截）并挂上框选；真 = 已派工或已说了不能跑的原因（调用方别再写提示）
    bool trialThenDraw(const QString& strStation, const QString& strNode, const QString& strKey);
    void retryPendingDraw();       // 20261101 ZJH 试跑回来：挂着的框选还对得上（同工位、面板还指着那个节点、手上没别的编辑）就再进一次
    // 20261101 ZJH 这一帧上游为什么没给出位置基准（按最近一次试跑的结论：本工具的错误——引擎的「上游「X」没出位置基准：…」——或发基准的那个上游的错误）；说不出空
    QString upstreamBaseGap(const vision::Flow& flow, const QString& strCur) const;
    // 20261101 ZJH P1-3 后续：strCur（草稿名）的上游此刻与记下试跑基准那一刻（m_flowBases）是不是同一条（上游集合、每跳前驱及先后、类型、启用、上游参数）；
    // 不是 = 那一轮记的基准作废（recordedBase 当没记）
    bool baseChainSame(const vision::Flow& flowNow, const QString& strCur) const;
    vision::Flow m_flowBases;   // 20261101 ZJH P1-3 后续：记下 m_lastInputBases 那一刻的流程（草稿拓扑 + 方案参数）
    // 20261026 ZJH 评审 3：参数里这个框（参考系）换到这一帧的样子（摆柄、数值框）——画完、拖柄 / 改数字按外接框写了之后共用
    vision::RoiShown storedRoiShown(const QString& strStation, const QString& strNode, const QString& strKey) const;
    // 20261026 ZJH 评审 3：按外接框写了之后柄与数值框摆回存值、顶栏说一句（写参数钩子里用）
    void resyncRoiToStored(const QString& strStation, const QString& strNode, const QString& strKey);
    // 20261025 ZJH P2-b4a（设计 docs/superpowers/specs/2026-10-25-quartz-p2b-undo-design.md「b4 细则」）：就地框选 / 训练 / 掩模会话算撤销栈里的一步——
    // 开始时记下改前（方案快照 + 会被原地覆盖的参考图 / 掩模 / 负区域文件字节），收尾时登记；会话中面板的逐次提交不单独登记
    enum class UndoBracketKind { None, Box, Train, Region };
    // 20261031 ZJH 就地框选、训练、掩模会话开着的那一段撤销记账
    struct UndoBracket {
        UndoBracketKind   eKind = UndoBracketKind::None;   // 开着的是哪种（None = 没开）
        QString           strText;                         // 步名
        QString           strStation, strNode;             // 目标（补抓文件用）
        QByteArray        baBefore;                        // 改前方案（stepSnapshot：带页签）
        QVector<FileSnap> vecFiles;                        // 改前的文件字节
        int               nClearGen = 0;                   // 评审 1：开的时候会话清过几次（期间清了栈：不登记）
        int               nIndex = 0;                      // 评审 6：开的时候栈的下标（期间别处登记了一步、换了配方：不登记）
    };
    UndoBracket m_undoBracket;      // 20261031 ZJH 开着的那一段，eKind 为 None 表示没开
    bool m_bHoldBracket = false;    // 「取消」收尾之后还要写回开始前的值：写完再登记（不然写回成了单独一步）
    UndoSession* m_pCloserFor = nullptr;   // 「收掉进行中的一步」挂在哪个会话上了（只挂一次）
    void openUndoBracket(UndoBracketKind eKind, const QString& strStation, const QString& strNode, const QString& strText);  // 20261031 ZJH 开一段：记下改前方案与会被覆盖的文件字节
    void captureBracketFiles();     // 补抓目标节点当前模板那一份的资产文件（模板在开始之后才认出来的）
    void closeUndoBracket(UndoBracketKind eKind);   // 是这一种才收：登记（没变不压）

    // 20261012 ZJH Q5 easyTouch 取样会话
    // 20261012 ZJH Q5 评审 A-4 / A-5：找边用的图与基准
    struct TouchFrame {
        HalconCpp::HImage    hoImage;                // 工具真读的那张（试跑的输入图，或从这一帧现做的图像源输出）
        bool                 bShowOverride = false;  // 与底图不是同一张（几何可能不同）：取样期间画面换成它
        bool                 bHasBase = false;       // 跟着上游基准走：hoBase 有效
        HalconCpp::HHomMat2D hoBase;                 // 参考系 → 这一帧（试跑记下的）
    };
    // 20261031 ZJH 取样会话的状态
    struct TouchSession {
        bool    bActive = false;     // 取样开着
        bool    bFroze = false;      // 画面是本流程冻的（收尾解冻；本地结果态本来就冻着的不算）
        QString strStation;          // 开取样时的工位（换工位就收掉）
        QString strNode;             // 写哪个工具（草稿名；选中换了跟着换，Ctrl 追加后换成新工具）
        int     nLastPolarity = 0;   // 本次取样上一次写进去的明暗口径（Ctrl 追加时与它比，相反画红、顶栏点明）；0 = 还没写过
        double  dLastRow = 0.0;      // 最近一次悬停的光标行（单击落在同一处就用那次的建议）
        double  dLastCol = 0.0;      // 列
        vision::touch::TouchProposal last;   // 最近一次悬停的建议（预览里画的就是它）
        TouchFrame frame;                    // 20261012 ZJH Q5 评审 A-4 / A-5：当前工具找边用的图与基准
    };
    TouchSession m_touch;                 // 20261031 ZJH 当前取样会话
    QShortcut*   m_pTouchEsc = nullptr;   // 20261012 ZJH Esc 退出取样（只在取样开着时启用，不跟画布等别处的 Esc 抢）
    QString touchRefusal(const QString& strNode) const;           // 这个工具此刻能不能取样 / 调优：能 = 空串，否则是原因
    QString touchHint() const;                                    // 取样开着时顶栏挂的那句操作说明
    QString touchButtonTip(const QString& strNode) const;         // 20261021 ZJH Q16b：取样按钮按工具写的提示（斑点说 Ctrl 放宽；空 = 用预览条缺省句）
    // 20261012 ZJH Q5 评审 A-4 / A-5：工具真读的图与这一帧的基准；拿不到（读派生图又没试跑、跟基准又没记下）返回假并说原因
    bool touchFrameFor(const QString& strNode, TouchFrame* pOut, QString* pWhy) const;
    bool baseProducerUpstream(const vision::Flow& flow, const QString& strNode) const;   // 首前驱链上有没有发基准的节点
    QVariantList recordedBase(const vision::Flow& flow, const QString& strNode) const;    // 试跑记下的输入基准（新工具沿首前驱借）
    // 20261103 ZJH strNode 的基准提供者（baseProducerOf）上一轮试跑出没出基准：链上没有提供者 = 真（基准本来就是单位阵）；
    // 提供者那一轮没跑成（没训练 / 没找到 / 被挡）= 假；结论里没有它 = 真（刚插进来的已被 baseChainSame 拦下）。recordedBase 借前驱记下的基准之前要过这一道
    bool baseProviderEmittedLastRun(const vision::Flow& flow, const QString& strNode) const;
    void refreshTouchState();                                     // 按选中摆「取样」「调优」按钮；取样开着时跟着选中走
    void endTouch(const QString& strHint);                        // 收取样：视图退出、解冻、按钮弹起、顶栏一句（空 = 清掉）
    void onTouchHover(double dRow, double dCol);                  // 视图停手：现算建议、画预览、顶栏摘要
    void onTouchClicked(double dRow, double dCol, bool bCtrl);    // 单击：写进当前工具；Ctrl：追加同类工具再写
    vision::touch::TouchOptions touchOptionsFor(const QString& strNode) const;   // 拾取半径按缩放换算、卡尺模式、σ
    QVariantMap effectiveParamMap(const QString& strNode) const;  // 工具此刻实际用的参数（方案里写了的，没写的取规格缺省）
    // 写建议：多键一步撤销（命令名 strCmdName）；成功后本地结果态下重跑、发 paramsTuned。失败顶栏说原因
    bool writeTouchParams(const QString& strNode, const QString& strCmdName, const abi::ParamSet& params, QStringList* pKeys, QString* pWhy);
    bool beginRoiLive(const QString& strKey, bool bDrawing);   // 记下目标与开始前的值；面板空着 / 键不在节点里返回假
    void startRoiDraw(const QString& strKey);          // 进画框态：冻画面、锁界面、按钮按下、光标变十字
    void commitRoiLive(const QVariantMap& roi);        // 写进参数（走控制器的 commitRoi：参考图核查 + 面板 applyRoi）
    void finishRoiLive();                              // 收尾（完成 / 取消 / 被打断都走这里）：数值框、按钮、冻结、提示
    void wrapUpActiveRoi();                            // 正在画 / 调着：先按「完成」收掉（换区域、面板再点在图上编辑时用）
    void onRoiAcceptClicked();                         // 「完成」
    void onRoiCancelClicked();                         // 「取消」：退回开始前的值

    // 20260930 ZJH 训练 / 编辑掩模 / 编辑负区域 / 双击卡片也在主界面就地做（用户 09-30「点训练有弹出面板了，不用弹出了，
    // 后面都用这种模式」）。链条本身仍是 NodeSetupController 那几条（原与模板设置窗口共用，S5 窗口已撤），本类只当宿主
    void trainInline();                                // 属性面板「训练」：存当前画面为参考图 + 提交重训 → 自动运行到此看结果
    void beginInlineRegion(bool bClutter);             // 属性面板「编辑掩模 / 编辑负区域」：大图换参考图、出编辑条
    void onRegionSessionFinished(const QString& strKindLabel);   // 控制器：掩模 / 负区域写盘并提交重训之后
    void onNodeCardActivated(const QString& strNode);  // 双击画布卡片：选中；没建过模的模板节点直接开始拖模型框
    bool imageBusy() const;                            // 大图此刻归图上编辑（调手柄 / 画新框 / 掩模会话）：画面不许被换
    // 多模板（算子只读清单、平键只是编辑缓冲）：动手前认出这次改的是清单里哪一份，并把它的名字交给控制器定文件名；
    // 认不出 / 清单坏了就在顶栏说原因并返回假。*pIndex = 那一份的下标，单模板为 -1
    bool resolveInlineTemplate(const QString& strStation, const QString& strNode, int* pIndex);
    void syncTemplateList(const QString& strStation, const QString& strNode, int nIndex);   // 动完：平键镜像回那一份（没变不写）
    // 掩模 / 负区域会话的目标（开始时记下，「完成」后镜像与自动运行按它走；控制器的完成信号只带种类名）
    struct RegionTarget {
        QString strStation, strNode;   // 会话钉住的工位 / 节点
        int     nTplIndex = -1;        // 多模板时是第几份；-1 = 单模板
        bool    bClutter = false;      // 20261025 ZJH P2-b4a：负区域（假 = 掩模；步名用）
    };
    RegionTarget m_regionTarget;       // 20261031 ZJH 当前掩模或负区域会话的目标

    // ---- 20261102 ZJH 训练统一入口（Q2c-T10）：哪些节点的训练 / 模型框转去模板制作页 ----
    bool routesToTemplatePage(const QString& strStation, const QString& strNode) const;   // 20261011 ZJH Q2c 评审 F21：这个节点转不转模板页
    bool m_bTplRouting = false;   // 20261011 ZJH Q2c-T10 训练统一入口开着（宿主接了模板制作页）
    std::function<bool(const QString&, const QString&)> m_fnTplRoutable;   // 20261011 ZJH Q2c 评审 F21：模板页接不接得住这个节点

    ApplyTopologyFn m_fnApplyTopology;   // 空 = 无头/测试场景，「应用到运行」只改方案不重建运行

    // 20260927 ZJH ③ P3：试跑通信（见 setTrialComm）
    TrialDryRunFn                     m_fnTrialDryRun;          // 每次请求造校验件；空 = 不注入
    TrialLiveOpenFn                   m_fnTrialOpenLive;        // 打开试跑自有真通道池
    std::function<bool()>             m_fnProductionRunning;    // 产线此刻在不在跑
    bool                              m_bSlaveProcess = false;  // 本进程是从机
    std::shared_ptr<abi::ICommAccess> m_pLive;                  // 「试跑真发」开着时的试跑自有池；空 = 关着
    std::function<QString(bool*)>     m_fnLiveStatus;           // 池状态一句话（界面语言）
    std::function<QString()>          m_fnLiveStatusAudit;      // 20260930 ZJH P6f：同一句的中文原文（审计用）
    std::shared_ptr<TrialLiveGate>    m_pLiveGate;              // 这一次打开对应的撤销令牌（随请求交给执行器）
    std::shared_ptr<TrialLiveGate>    m_pLastLiveGate;          // 最近一次的令牌：关掉之后仍留着，退出时等它的在途调用归零
    QString                           m_strLiveOwner;           // 打开它的人（系统复位时写进审计原因）
    bool                              m_bInFlightLive = false;  // 20260929 ZJH ③ 修复（TRIAL-LC-1）：最近派出去的那一轮是不是真发的（复位提示据此措辞）
    QTimer*                           m_pLiveDisarm = nullptr;       // 10 分钟没有真发自动关（与闲置登出设置无关，那个缺省是关的）
    QTimer*                           m_pLiveStatusTimer = nullptr;  // 开着时每秒刷一次芯片
    QVector<TrialOutput>              m_vecLastOutputs;         // 上一次本地试跑的通信记录（结果页按节点列）
};

}
