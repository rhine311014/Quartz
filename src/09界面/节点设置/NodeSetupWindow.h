#pragma once
// 20260909 ZJH U1-d Task 5（设计 §5.1）：独立的节点设置窗口——用户点名要的「模板在单独界面做、生产时也能改」
// 的载体。一句话概括它与另外两个窗口的分工：
//   运行画面  = 看产线现在跑成什么样（只读）
//   编辑器    = 改流程的**拓扑**（草稿 → 应用到运行）
//   本窗口    = 改**一个节点**的参数/ROI/掩模/模型，用一张**静态工作图**反复试，产线跑不跑都不影响
//
// 版面（设计 §5.1 的版面图）：
//   ┌ NodeSetupBar：「工位 · 节点 · 类型」chip │ 工作图来源[…|换图…|抓当前帧] │ 试跑 │ 运行到此 │ 关闭 ┐
//   ├ QSplitter(Horizontal){ PreviewStrip（静态工作图 + 区域条 + 确定/取消） │ PropertyPanel（可编辑，330）} ┤
//   └ 提示行（QLabel，PlainText）：本地试跑结果 / 训练结果 / 错误                                        ┘
//
// 20260909 ZJH 三条与编辑器不同的关键约定，改本类前先读：
// ① **没有草稿**。本窗口改的每一个参数都经 PropertyPanel → PropertyModel::commit → Solution::setParam 直接
//    热更新进方案（产线运行中即时生效，设计 §5.1 明文），所以没有"应用/丢弃/关窗要不要问"这一整套；
//    关窗只是 hide()，也**不存盘**（落盘沿用 RunWindow/FlowEditController 的「脏则存」规则，由退出路径统一处理）。
// ② **画面永远是静态工作图**，不是实时帧流。窗口内那个 PreviewStrip 的 HalconView 从不接 RecordView
//    （onFlushed 只把最近一帧记在 m_pLastLive 里供「抓当前帧」用，一个像素都不画），底图只在四处换：
//    open() 给的初始帧、「换图…」、「抓当前帧」、本地试跑完成后的算子实际看到的图。
// ③ **训练/掩模/负区域/检视/ROI 全部走 NodeSetupController**（Task 4 从 FlowEditController 整段搬出来的那一份），
//    本窗口只负责"给它一个目标节点、三个钩子、一个画面适配器"，四条链里一行逻辑都不重写。
//
// 20260909 ZJH 生命周期与 FlowEditController 同款单例约定：main.cpp 持它一份（Task 6 接线），关闭 = 隐藏
// （WA_DeleteOnClose 显式关掉），下次 open() 换目标节点重载。窗口隐藏期间 onFlushed 仍会被调用（记录流一直
// 连着），但**不可见时不记帧**——记了就等于替一个用户看不见的窗口一直钉着一块相机池块。
#include "BvTemplateEdit.h"    // 20261007 ZJH P2-5a 评审 M3：按品种 BV 节点的锁与提交闸（成员 unique_ptr 要完整类型）
#include "ImageSetStats.h"     // 20260915 ZJH M3-T3：setImageSetStats 的 ItemStats（值类型进 QVector 要完整类型）
#include "LocalFlowRunner.h"   // 20260909 ZJH 本地执行器（成员指针 + onLocalRunFinished 的 LocalRunResult 参数要完整类型）
#include "NodeImageViews.h"   // 20260925 ZJH P3 复查 R10：currentImageViews 的返回类型
#include "ParamSnapshots.h"    // 20260925 ZJH P1 复查 R3：逐节点快照（值成员要完整类型）
#include "RunSummary.h"        // 20260925 ZJH A6：「本节点」胶囊的内容（NodePill 值成员要完整类型）
#include "RecordView.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include "UndoSession.h"       // 20261025 ZJH P2-b4c：开窗到关窗是撤销栈里的一步（FileSnap 值成员要完整类型）
#include <HalconCpp.h>
#include <QMainWindow>
#include <functional>   // 20260919 ZJH ApplyDraftFn
#include <memory>       // 20261007 ZJH P2-5a 评审 M3：m_pBvEdit
#include <QString>

class QCloseEvent;      // 20261031 ZJH 前置声明，头文件里只用到指针
class QLabel;           // 20261031 ZJH 前置声明，头文件里只用到指针
class QSplitter;        // 20261031 ZJH 前置声明，头文件里只用到指针
class QTabWidget;       // 20261031 ZJH 前置声明，头文件里只用到指针

namespace quartz::ui {

class NodeSetupBar;  // 20261031 ZJH 顶栏
class NodeSetupController;  // 20261031 ZJH 训练、区域会话与 ROI 编辑的控制器
class PreviewStrip;         // 20261031 ZJH 左侧画面预览条
class PreviewStripSetupView;  // 20261031 ZJH 预览条到控制器视图接口的适配器
class PropertyPanel;          // 20261031 ZJH 参数表
class TemplatePane;           // 20261031 ZJH 模板浏览窗格
class JudgePage;   // 20260914 ZJH M1-T5
class RegionPage;  // 20260914 ZJH M1-T6
class CavityPage;  // 20260928 ZJH ⑤b P6b：「穴位」页
class RulesPage;   // 20260929 ZJH P5e-3：「规则」页（计算节点）
struct CavityPt;   // 20260928 ZJH ⑤b P6b：一个穴（CavityTeach.h）
class ModelPage;   // 20260919 ZJH 用户 09-19「制作模板的过程有点反人类了」：建模主线页
struct TemplateItem;   // 20260920 ZJH 多模板清单的一份（TemplateList.h）
class NodeRail;        // 20260921 ZJH 左侧节点栏（本目录 NodeRail.h）
class ProfileChart;  // 20260915 ZJH U-06
class OutputPage;  // 20260914 ZJH M1-T4：「输出」页
class ElidedChip;  // 20260925 ZJH A6：左下角「本节点」胶囊（运行画面目录的 ElidedChip.h）

// 20261031 ZJH 独立的单节点设置窗口：静态工作图加可编辑参数，改了即时生效
class NodeSetupWindow : public QMainWindow {
    Q_OBJECT
public:
    NodeSetupWindow(vision::Solution& solution, const vision::ToolRegistry& registry, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭版面、接线，方案与注册表按引用借用

    // 20260909 ZJH 打开（或换目标后重新打开）设置窗口。
    //   strAction ∈ {"", "train", "editMask", "editClutter", "inspect", "roi"}——调用方（编辑器的属性面板
    //     按钮、运行画面的「模板设置」）点的是哪个动作，窗口开好后立刻替用户走一遍那条链；空串 = 只打开。
    //   strKey 仅 "roi" 用（要编辑哪个 Roi 型参数键）。
    //   pFrame 可空 = 初始工作图（编辑器给预览条那一帧、运行画面给所选工位格那一帧）；窗口**深拷贝**它的
    //     hoImage（不钉相机池块，Frame::pKeepAlive 注释里的契约），之后调用方那一份随时可以释放。
    // 节点不在**方案**里（编辑器草稿里刚拖进来还没应用）时弹一句人话并**不显示窗口**——那种节点连参数表
    // 都读不出来（PropertyPanel 读的是 Solution），开出来只会是一张空表
    void open(const QString& strStation, const QString& strNode, const QString& strAction,
              const QString& strKey, const abi::FramePtr& pFrame);
    // 20260915 ZJH M3-T3 第四项：图集批跑完的统计（组合根从 BatchRunner::finished 算好交进来）。记下来，open() 时按
    // 本窗口的工位/节点过滤后喂给判定页；窗口正开着同一工位时立刻喂
    void setImageSetStats(const QString& strStation, const QVector<ItemStats>& vecStats);
    // 20260929 ZJH ③ 修复（P4-2）：工位 strStation 的图集统计作废（重新标定了：按旧标定跑出来的实测不能再拿来定限）。
    // 本窗口持的正是这个工位的才清，别的工位的不动
    void dropImageSetStats(const QString& strStation);

    // 20260919 ZJH 用户 09-19：节点只在编辑器草稿里、还没应用到运行时，替用户**一键应用**的出口。
    // 组合根（main.cpp）把它绑到 FlowEditController::applyDraftForStation。空 = 保持老行为（只说一句
    // 「先去编辑器点应用到运行」然后拒绝开窗）——无头与单元测试场景没有编辑器可用。
    // 为什么不让本窗口直接持 FlowEditController*：那会让 09界面 里两个平级窗口互相 include，
    // 而本窗口对编辑器的全部需求就是这一件事，一个 std::function 足够
    using ApplyDraftFn = std::function<bool(const QString& strStation, QString* pErr)>;
    void setApplyDraftFn(ApplyDraftFn fn) { m_fnApplyDraft = std::move(fn); }  // 20261031 ZJH 存下一键应用草稿的回调

    // 20261007 ZJH BV 对位复刻 P2-5a 评审 M3：组合根注入按品种编辑模板的钩子（与编辑器同一份）。按品种的 BV 粗定位节点在本窗口里：
    // 模板级键、品种模板、训练 / 掩模只读（本窗口没有 R-119 取图变换、也不知道缓冲属于哪个品种的哪一份）并就地提示去主界面「BV 模板」条改；
    // 节点级键（兼容开关、取图变换……）照常改、同样过提交闸（插件同一套跨键规则）；「撤回」不碰这几类键。不注入 = 只锁品种模板与记账键
    void setBvTemplateHooks(BvTemplateHooks hooks);
    // 20261025 ZJH P2-b4c：接方案会话的撤销栈。fnRecording 真（调机态）时开窗到关窗登记成一步（「确定」「取消」「关闭」都在关窗时收）；
    // 开着时会话的闸拒撤（窗口里还有「取消」退参数）。同一个会话只挂一次闸
    void setUndoSession(UndoSession* pSession, std::function<bool()> fnRecording);
    bool undoStepOpen() const { return m_bUndoOpen; }   // 20261025 ZJH 用例读：这一次开窗正在算一步
    ~NodeSetupWindow() override;   // 20261007 ZJH 评审 m8 同款：析构先清交给子部件的、捕获本对象的钩子

    // 20260909 ZJH 窗口此刻的工作图（只读快照，可能是一张**未初始化**的 HImage = 还没有工作图）。
    // 与 FlowEditController::previewFrame() 同款的只读访问器：本切片的一次性界面驱动程序用它断言"本地试跑之后
    // 工作图确实被算子实际看到的那张图换掉了"（界面层没有部件级自动化夹具，见任务报告）。返回值而不是
    // 引用——调用方拿到的这份句柄生命期由它自己说了算，与 ISetupView::workingImage() 的契约一致
    HalconCpp::HImage workingImage() const { return m_hoWork; }

public slots:
    // 20260909 ZJH 与 RunWindow/FlowEditController 同签名（main.cpp 把同一条 DisplayThrottle::flushed 连到三处）。
    // 本窗口**只记不画**：把同工位的最近一帧存进 m_pLastLive 供「抓当前帧」用，画面照旧是静态工作图
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);
    // 20260909 ZJH 外部（编辑器/运行画面）改过同一个节点的参数：重读方案刷新面板。PropertyModel 不会自己
    // 感知外部对 Solution 的改动，与 FlowEditController 那侧的 refreshParams 同一个理由
    void refreshParams();
    // 20260909 ZJH U1-d Task 6 修复轮 1（I2）：接 Solution::setFlowChanged（main.cpp 接线，与
    // RunWindow::onFlowChanged 同一条）——编辑器把某工位的 flow 整段替换成功那一刻同步触发（调用线程即界面
    // 主线程）。本窗口盯着的是**一个节点**，而那次替换完全可能把这个节点删掉/改名：不看一眼的话，窗口会
    // 继续开着一张"这个节点的设置界面"，面板空表、试跑落进另一条路（详见 runLocal 的 I2 注释）。
    // 语义：不可见或不是本工位 → 什么都不做；节点还在 → 只 refreshParams()（替换会连带改参数）；
    // 节点没了 → 收掉图上交互并关窗（= 隐藏），理由与 open() 第一道闸「节点不在方案里就不显示窗口」一致
    void onFlowChanged(const QString& strStation);

    // 20260925 ZJH A2：**降权时收掉本窗口**。开着就按「取消」的语义退回没确认的参数、再关窗；没开什么都不做。
    // 与底栏「取消」按钮逐字同一套动作（rollbackParams → 快照作废 → close）。
    // 为什么必须有：本窗口里有好几条直接写 setParam 的路（模板、ROI、阈值），不经属性面板那道闸——
    // 窗口还开着，操作员身份就还能从这些路改产线参数。返回退回了几个键
    int revokeOnDowngrade();

    // 20260925 ZJH P1 复查 R3：**换了配方，本窗口作废**。快照全丢、开着就关（不回滚）。
    // 为什么不回滚：快照是换型前那份配方的值，换型后同名节点属于新配方——退回去就是把旧配方的参数写进新配方。
    // 换型前没确认的改动已经随换型的「先存」进了旧配方（确认窗里说过），这里没有可退的东西。
    // 为什么关窗而不是刷新：各页（参数、模板窗格、区域、判定统计）描述的都是旧配方里的节点，
    // 新配方里这个节点可能根本不存在；关掉让工程师重新打开，比逐页核对哪些还成立稳当
    void abandonForNewSolution();
signals:
    // 20261025 ZJH P2-b4c 评审 M4：这一次开窗没进撤销栈（期间撤销记录变了）——宿主转到主窗口底栏（窗口这时正在关）
    void undoNotice(const QString& strText);
public slots:
    // 20260927 ZJH ② 复查 R3：换人（另一人登录 / 注销 / 闲置降权）时作废属性面板里被引用闸拦下的那次提交。
    // 降权会走 revokeOnDowngrade 关窗（closeEvent 里作废），但**同级换人**（工程师换工程师）不降权、窗口照开——
    // 前一位留下的红字和「仍然写入」不能等着下一位点（与编辑器那份面板同一条规矩，R2 的 K8 只接了编辑器）
    void discardPendingParamForce();
    // 20260927 ZJH ③ P3：试跑校验件的取法（组合根注入）。本窗口的试跑**一律只拦截、不真发**——它有改参 0.3 秒自动重跑、
    // 保存掩模 / 参考图后自动运行好几条自动路径，一条都不该碰真 PLC；所以这里只收校验件、不收真通道
    void setTrialDryRunProvider(TrialDryRunFn fn) { m_fnTrialDryRun = std::move(fn); }

signals:
    // 20260909 ZJH 本窗口改了某个键（面板提交 / 控制器的训练两连击与区域会话写盘），供编辑器与运行画面刷新
    // 各自的参数面板。strKey 为空串 = "这个节点的参数被批量改过，请整体刷新"（控制器那一路改的是 refImage/
    // trainRequest/maskFile 等一组键，它只发 paramsChanged() 不报键名，硬编一个假键名比空串更误导）
    void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);

protected:
    void closeEvent(QCloseEvent*) override;  // 20261031 ZJH 关窗：收掉交互、作废在途试跑、隐藏
    // 20260922 ZJH 把参数退回快照。返回回滚了几个键（0 = 没改过）。
    // 走 Solution::setParam 逐键写，所以工位那边也会跟着热更新回去——
    // 不能直接改 FlowNode::params：那会绕过校验、审计与热更新回调，
    // 界面退回去了而工位还在按新参数跑，是最糟的一种不一致
    int rollbackParams();   // 收掉进行中的图上交互 + 作废在途本地试跑 + 隐藏（不销毁、不存盘）

private slots:
    void onPickImage();          // 「换图…」：系统文件框选一张图当工作图
    void onGrabFrame();          // 「抓当前帧」：用 onFlushed 记下的同工位最近一帧
    void onRunAll();             // 「试跑」：本地整条
    void onRunToNode();          // 「运行到此」：本地跑到本窗口这个节点（含）为止
    void onPropButton(const QString& strKey);                          // 属性面板 Button 参数：train/editMask/editClutter/inspect/pickImage
    void onLocalRunFinished(const quartz::ui::LocalRunResult& result);   // LocalFlowRunner::finished（已在主线程）
    void onInstanceChosen(int nInst);    // 20260928 ZJH ⑤b P4：用户在「看第几个」里选了一个——只跑那一个看它
    void onSessionStateChanged(bool bActive);                            // 控制器的图上交互开始/结束：禁启工具条

private:
    // 20260909 ZJH open() 的动作分派与属性面板 Button 的分派是**同一套**：用户从编辑器点「训练」进来，
    // 与进来之后在本窗口的面板上点「训练」，该发生的事一模一样。合成一个函数，两处调用
    void runAction(const QString& strAction, const QString& strKey);
    // 20260909 ZJH 换工作图的唯一出口（四个来源都走它）：存一份 → 交给视图适配器（控制器的参考图/会话底图
    // 从这里取）→ 换预览底图。会话进行中时**不换底图**（底图归会话所有），只更新前两步
    // 20260925 ZJH B5：bKeepImages 只有试跑回填那一路传真——新的一批图紧跟着就到，先留着旧的免得画面闪一下底图；
    // 其余来源（换图、抓帧、参考图、标准形状）换了工作图，上一轮的输入/输出图就不再对应画面，一律扔掉
    void setWorkingImage(const HalconCpp::HImage& hoImage, const QString& strSource, bool bKeepImages = false);
    // 20260922 ZJH 没有实况帧时退回本节点上次建模用的参考图（用户 09-22：「加载进来不显示图像」）。
    // 成功载入返回 true；没训练过 / 文件读不出来返回 false，由调用方按"无工作图"处理
    bool fallBackToReferenceImage();
    // 20260909 ZJH 「试跑」（空串）与「运行到此」（本节点名）共用。
    // 20260909 ZJH 修复轮 1（M3）：strHintPrefix 是这次运行的"前情提要"，会**同时**贴在忙态提示与完成/失败
    // 提示的前面。目前唯一的用处是训练那一路——「已保存参考图 …」原本紧接着就被本函数的「运行到「X」…」
    // 覆盖掉，用户根本来不及看清参考图落在哪。为什么不是让调用方拼完整句再调：完成时的那句话是
    // onLocalRunFinished 生成的，调用方拼不到那里去，只能由本类把前缀记到 m_strRunHintPrefix 里传下去
    // 20260918 ZJH 用户 09-18「单个节点运行」：bOnlyThis 为真时只跑本节点（上游用执行器缓存的上一轮结果）。
    // 改参数后的自动运行走它——调一个阈值不该把上游的形状匹配训练重跑一遍；执行器那边有退化规则，
    // 上游没跑过 / 拓扑变了会自动退回「运行到此」，所以这里不必自己判断
    void runLocal(const QString& strStopAfter, const QString& strHintPrefix = QString(), bool bOnlyThis = false);
    void hint(const QString& strText, bool bError);   // 底部提示行；bError 真时用 colorNg
    void refreshHintColor();                          // 主题切换时提示行的错误红要跟着换
    void refreshBarEnabled();                         // 按"会话进行中 / 执行器忙"两个事实算工具条四个按钮的可用性
    // 20260909 ZJH U1-e B（设计 §4.3）：右栏下半的「模板」浏览窗重读一次。节点类型不是 ShapeMatch 就整块
    // 隐藏——别的算子根本没有"模板"这个概念，摆一个永远写着"尚未训练"的空窗格只会让人以为这里出了问题。
    // 调用点只有两处：open() 设完目标之后、控制器 paramsChanged()（训练成功、掩模/负区域写盘都会发）；
    // **不**接 onLocalRunFinished——试跑不碰模板资产，跟着试跑重读一遍纯属白读一次盘
    void refreshTemplatePane();
    // 20260914 ZJH M1-T6：「区域」页重喂一份。现建一份 PropertyModel（纯数据，读一遍方案里这个节点的参数，代价可忽略；
    // 与 runAction("roi") 那一路同款），按它的可见性规则算出形状下拉与可见 Roi 行。调用点：open() 设完目标、
    // 设定页提交了参数（形状可能就是在那里改的）、控制器 paramsChanged、本页自己改了形状
    void refreshRegionPage();
    // 20260928 ZJH ⑤b P6b（R11）：「穴位」页。只三个匹配显示（规格里有 cavities 键）；refreshRegionPage 开头顺带调它——
    // 两页的调用点是同一批（换节点、各处改参、训练、回滚之后），挂在一处不在十几个调用点各加一行
    void refreshCavityPage();
    // 20260929 ZJH P5e-3：「规则」页。只计算节点显示；按方案里的 rules 重喂（同一批调用点：refreshRegionPage 开头顺带调）
    void refreshRulesPage();
    // 20260928 ZJH ⑤b P6b：在途那一轮本地运行是穴位页派的哪件事。示教 / 补新穴 / 重新归位都要「找全部」跑一轮，
    // 回来不当普通试跑显示（那一轮清了穴位、个数放开，画出来的不是产线的样子），而是按它写回穴位后自动运行到此（= 核对）
    enum class CavityJob { None, TeachRef, TeachWork, Merge, Relocate };
    void runCavityJob(CavityJob job);                                   // 派一轮找全部的运行（参考图走临时流程，其余走真流程到本节点）
    void finishCavityJob(CavityJob job, const LocalRunResult& result);  // 回来：取找到的位置、反投影、按事写回
    void applyCavities(const QVector<CavityPt>& vec, const QString& strWhat);   // 写回穴位 + 指纹 + 查找个数，刷新并自动核对
    // 20260919 ZJH 建模页：收齐主线要的事实（有没有工作图、两个框画了没、参考图在不在、掩模有没有）
    // 喂给 ModelPage。调用点与 refreshRegionPage 逐一对应——两页看的是同一批参数，谁刷新谁就都刷新
    void refreshModelPage();
    // ---- 20260921 ZJH 左侧节点栏（用户 09-21：「每次绘制 ROI 都要单开一个界面」）----
    //
    // open() 的头注本来就写着「打开**或换目标后重新打开**」，但它在 pFrame 为空时会
    // **把工作图清掉**——那对首次打开是对的（还没选图），对切节点是错的：
    // 用户刚选好一张图正在调，切个节点图没了。所以把 open() 的中段拆成两半，
    // 节点栏只走这两半，工作图一个字不动。
    void switchTarget(const QString& strStation, const QString& strNode);   // 收会话 / 换成员 / 换标题
    void refreshForTarget();     // 按新目标重喂各页与模板窗格；**要求窗口已显示**（原生 HalconView 要 HWindow）
    void refreshNodeRail();      // 把本工位的节点链重摆一遍，并选中当前目标
    void onNodeRailPicked(const QString& strNode);  // 20261031 ZJH 左侧节点栏点了某个节点：换设置目标
    // ---- 20260920 ZJH 多模板（用户 09-20「把多模板一起做进来」）----
    //
    // 设计要点（整段接线只有**一个咽喉**，别再加第二个）：
    // 选中某一份模板时，把它的四个字段（参考图/模型区/掩模/负区域）装进**平键**，
    // 于是建模页那五步、画区域即训练、标准形状、掩模编辑……既有的一整套机制一行都不用改，
    // 它们照旧读写平键。反向的写回集中在 refreshModelPage 里做一次镜像——
    // 那个函数在每次参数变动之后都会被调到，是天然的汇合点。
    // 序列化是逐字稳定的（TemplateList::serializeTemplates），所以"串没变就不写"能真的挡住空转。
    QVector<TemplateItem> tplItems() const;          // 解析 templates 参数；单模板时是空表
    bool tplActive() const;                          // 配了模板清单没有
    void tplLoadCurrentIntoFlatKeys();               // 选中项 → 平键（编辑缓冲）
    void tplMirrorFlatKeysBack();                    // 平键 → 选中项（串没变就不写）
    bool tplWriteList(const QVector<TemplateItem>& vecItems, QString* pErr);  // 20261031 ZJH 把整份模板清单写回 templates 参数
    void onTplSelected(int nIndex);                  // 20261031 ZJH 模板清单里选中了第几份
    void onTplToggled(int nIndex, bool bOn);         // 20261031 ZJH 某一份模板的启用勾选变了
    void onTplAdd();  // 20261031 ZJH 加一份模板
    void onTplRemove(int nIndex);              // 20261031 ZJH 删一份模板
    void onTplRename(int nIndex);              // 20261031 ZJH 改一份模板的名字
    void onModelStep(const QString& strKey);   // 建模页某一步的「去做」/「重做」
    void onModelSuggest();                     // 建模页的「自动建议模型区」
    void onStandardShape();                    // 建模页的「用标准形状建模」
    void onExportTemplate();                   // 建模页的「存模板…」
    void onImportTemplate();                   // 建模页的「装模板…」
    // 20260919 ZJH 用户 09-19「训练模型还是很麻烦」：**打开就直接开画**。
    // 一个还没建过模的模板类节点，用户打开这个窗口就是为了给它做模板——那就别让他再点一次「去做」。
    // 框已经替他摆好（先试自动建议，猜不出来退回居中三分之一），拖到位点「确定」即完成建模
    // （画模型区本来就会存参考图并重训，见 NodeSetupController::onRoiEdited 的「画区域即训练」）。
    // 与奥普特 Smart3 的节拍一致：点图标 → 绘制模板区域 → 再点一次完成
    void maybeStartModeling();
    // 20260919 ZJH 用**指定的初值**开一个 ROI 编辑（而不是用方案里存着的那个值）。
    // 建模页的两处要它：模型区/搜索区从没画过时给一个按图幅算出来的框（P2），
    // 以及自动建议把猜出来的框直接摆进编辑器（P3）。两处都**不预先写方案**——用户按「确定」才落值，
    // 否则光是打开一次窗口就把配方改脏了
    void beginRoiEditWith(const QString& strKey, const QVariantMap& roiInit);
    // 20260919 ZJH 参数的**有效值**：方案里写了就用写的，没写就用规格缺省。
    // 直接读 params 会把「没写过的 searchMode」当成空串，而它的实际行为是规格里的 full
    QVariant effParamOf(const QString& strKey) const;

    vision::Solution&           m_solution;  // 20261031 ZJH 被编辑的方案，按引用借用
    const vision::ToolRegistry& m_registry;  // 20261031 ZJH 算子注册表，查规格用

    NodeSetupBar*  m_pBar     = nullptr;   // 20261031 ZJH 顶栏
    PreviewStrip*  m_pPreview = nullptr;   // 20261031 ZJH 左侧画面预览条
    PropertyPanel* m_pProps   = nullptr;   // 20260909 ZJH 可编辑模式（**不调** setReadOnly）：本窗口就是改配方的地方
    // 20260909 ZJH U1-e B：右栏下半的「模板」浏览窗（只读，常驻）。非 ShapeMatch 节点整块隐藏，见 refreshTemplatePane
    TemplatePane*  m_pTemplate  = nullptr;
    JudgePage*     m_pJudge     = nullptr;   // 20260914 ZJH M1-T5：「判定」页，与「设定」页（m_pProps）并列成页签
    OutputPage*    m_pOutput    = nullptr;   // 20260914 ZJH M1-T4：「输出」页，勾选送给上位机的字段（存节点 extra["outputs"]）
    NodeRail*      m_pNodeRail  = nullptr;   // 20260921 ZJH 左侧节点栏：换节点不关窗
    ModelPage*     m_pModel     = nullptr;   // 20260919 ZJH 「建模」页：五步主线 + 自动建议 + 完成建模
    // 20260920 ZJH 多模板：当前正在编辑第几份。**下标而不是名字**——用户随时可能改名，
    // 名字做键会在改名那一刻丢掉选中项。越界一律在使用处钳住（清单可能被删短）
    int            m_nCurTpl    = 0;
    // 20260920 ZJH 装载期置位，镜像一律早退。少了它就会出这种事：选中项从 i 换到 j，
    // m_nCurTpl 已经是 j 而平键还是 i 的值，中间任何一次 refreshModelPage 都会把 i 的内容写进 j
    bool           m_bTplLoading = false;
    // 20260925 ZJH 换目标节点时重定 m_nCurTpl：认出平键属于哪一份；认不出就按清单重载平键（见 TemplateList::flatOwnerIndex）
    void           tplResyncCurrent();
    // 20260925 ZJH 平键此刻的四个编辑字段（镜像、新增、重定三处都要取，收成一处）
    TemplateItem   tplFlatNow() const;
    QTabWidget*    m_pRightTabs = nullptr;   // 20260919 ZJH 右栏页签：建模页要按节点类型显隐（setTabVisible）
    RegionPage*    m_pRegion    = nullptr;   // 20260914 ZJH M1-T6：「区域」页，形状下拉 + 可见 ROI 行 + 「在图上编辑」
    CavityPage*    m_pCavity    = nullptr;   // 20260928 ZJH ⑤b P6b：「穴位」页（只三个匹配显示）
    RulesPage*     m_pRules     = nullptr;   // 20260929 ZJH P5e-3：「规则」页（只计算节点显示）
    int            m_nPropsWidthBeforeRules = -1;   // 20260929 ZJH P5e-3：为规则页放宽右栏之前的宽度（-1 = 没放宽过）
    int            m_nRulesPanelWidthSet = -1;      // 20260929 ZJH P5e-3：放宽到的宽度（用户没再拖过才退回去）
    CavityJob      m_cavityJob  = CavityJob::None;   // 20260928 ZJH ⑤b P6b：在途那一轮是穴位页派的哪件事（回来时取走清零）
    QString        m_strCavityVerify;        // 20260928 ZJH ⑤b P6b：本节点最近一轮的核对（穴位模式才有；换节点 / 写了穴位清掉）
    ProfileChart*  m_pProfile   = nullptr;   // 20260915 ZJH U-06：设定页下方的幅值曲线（只在本节点输出 profile 时露出）
    // 20260914 ZJH M1-T4（D3）：改参后 300 ms 去抖再「运行到此」。去抖而不是立刻跑：拖一个 spinbox 会连发
    // 几十次 paramCommitted，每次都跑一遍等于把界面线程按在地上；停手 0.3 秒才跑，手感上就是"松手即刷新"
    QTimer*        m_pAutoRunTimer = nullptr;
    void           scheduleAutoRun();        // 20261031 ZJH 改参后启动去抖计时，停手后自动运行到此
    QSplitter*     m_pSplit     = nullptr;   // 水平：{ 画面 | 右栏 }
    QSplitter*     m_pRightSplit = nullptr;  // 20260909 ZJH 垂直：{ 属性面板 | 模板浏览窗 }，整块作为上面那个分割器的第二栏
    QLabel*        m_pHint    = nullptr;   // 底部提示行（PlainText）
    bool           m_bHintError = false;   // 20260909 ZJH 最近一条提示是不是错误：主题切换时 refreshHintColor 要按它重算

    // 20260909 ZJH 与 FlowEditController 同款：适配器与控制器都挂在 this 底下随窗口析构；**硬约束**——两者的
    // 析构期一律不得触碰视图（Qt 正序 delete children，先建的适配器先死，控制器持的 ISetupView& 那时已悬垂）。
    // 要在关窗时收干净走 closeEvent 里的 cancelAll()，不要挪进析构（FlowEditController.h 同处注释有完整推导）
    PreviewStripSetupView* m_pSetupView = nullptr;
    NodeSetupController*   m_pSetup     = nullptr;  // 20261031 ZJH 控制器，视图接口与钩子由本窗口提供

    LocalFlowRunner* m_pLocalRunner = nullptr;   // 20260909 ZJH 界面线程一律只调 start()，绝不调 runSync()（LocalFlowRunner.h 的 I2 硬性约定）
    TrialDryRunFn    m_fnTrialDryRun;             // 20260927 ZJH ③ P3：试跑校验件的取法；空 = 不注入（试跑照旧不碰通信）

    ApplyDraftFn m_fnApplyDraft;   // 20260919 ZJH 空 = 撞上「尚未应用到运行」时照旧只拒绝
    std::unique_ptr<BvTemplateEditor> m_pBvEdit;   // 20261007 ZJH P2-5a 评审 M3：按品种 BV 节点的锁与提交闸（逻辑层，不持界面状态）
    QString bvLockReason(const QString& strStation, const QString& strNode, const QString& strKey) const;   // 20261007 ZJH 本窗口里这个键锁不锁（空 = 不锁）
    // 20261007 ZJH P2-5a 复审 Minor 9：判定页 / 区域页写当前节点的一个键前过的闸（锁 + 插件同一套跨键规则）；空 = 放行
    QString bvWriteDenied(const QString& strKey, const QVariant& value) const;
    QString m_strStation;   // 当前目标工位……
    QString m_strNode;      // …………与节点；两者空 = 还没 open 过
    // 20260922 ZJH **开窗那一刻这个节点的参数快照**（用户 09-22：「参数调整要实时生效，
    // 但是不进最终保存，只有点击确定才保存」）。
    //
    // 做法是快照 + 回滚，不是草稿覆盖层：参数照旧立即生效（热更新进工位、预览实时重算），
    // 那正是「实时生效」；「取消」时按 abi::paramsToRollback 逐键写回，那就是「没保存」。
    // 覆盖层要让属性面板的显示路径也分叉，很容易出现"面板显示的"与"实际在跑的"不是同一份值。
    //
    // **能回滚的只有参数值**（用户 09-22 选的就是这一档）：装模板包那种会拷文件进资产目录的动作
    // 回滚不掉，取消时会在提示里说清楚。重训不用单独处理——把建模参数写回旧值，
    // 那条链自己会按旧参数重训回去
    // 20260925 ZJH P1 复查 R3：原先只存一份、只在 open() 取，从节点栏换节点后「取消」会拿 A 的快照退 B。
    // 改成按（工位, 节点）逐个存：开窗后每碰到一个节点，在第一次碰到时记下（见 ParamSnapshots.h）。
    // 空 = 没有可退的，「取消」什么都不做，不是出错
    ParamSnapshots         m_snapshots;
    // 20261025 ZJH P2-b4c：这一次开窗的撤销步
    void undoBegin();                                                      // 20261025 ZJH 开窗：核栈外写入、记改前
    void undoCaptureNode(const QString& strStation, const QString& strNode);   // 20261025 ZJH 这个节点会被原地覆盖 / 删掉的资产文件记下改前（换节点时补）
    void undoClose();                                                      // 20261025 ZJH 关窗：登记一步（期间撤销记录变了不登记）
    void undoAck();                                                        // 20261025 ZJH 评审 I1：本窗口写过方案（不发信号的写入点也调）：当场认下
    UndoSession*           m_pUndoSession = nullptr;   // 20261025 ZJH 方案会话的撤销栈（没接 = 不登记）
    std::function<bool()>  m_fnUndoRecording;          // 20261025 ZJH 此刻要不要登记（调机态）
    UndoSession*           m_pUndoHooked = nullptr;    // 20261025 ZJH 闸挂在哪个会话上了（只挂一次）
    bool                   m_bUndoOpen = false;        // 20261025 ZJH 这一次开窗正在算一步
    QByteArray             m_baUndoBefore;             // 20261025 ZJH 开窗那一刻的方案（带页签）
    QVector<FileSnap>      m_vecUndoFiles;             // 20261025 ZJH 会被原地覆盖 / 删掉的资产文件的改前
    QStringList            m_lstUndoPaths;             // 20261025 ZJH 已经记过的文件（换节点不重记）
    QStringList            m_lstUndoNodes;             // 20261025 ZJH 这一次开窗碰过的节点（步名）
    int                    m_nUndoIndex = -1;          // 20261025 ZJH 开窗时栈的下标（期间别处登记了一步就不登记）
    int                    m_nUndoClearGen = -1;       // 20261025 ZJH 开窗时清过几次栈
    QHash<QString, QVariantList> m_mapLastScalars;   // 20260925 ZJH B2：上一次本地试跑的标量表（「选…」窗的试跑值列）

    // 20260925 ZJH B5（阿丘 txcz.png / gdlt.png）：预览切「底图 / 输入 / 输出」。只换画面（HalconView 的显示替身），
    // 工作图 m_hoWork、训练、ROI、下一轮试跑的帧一概不动
    QHash<QString, HalconCpp::HImage> m_mapLastImages;   // 上一次成功试跑的全部图（LocalRunResult::images），键 = 节点.字段
    abi::FramePtr m_pLastImagesKeep;   // 同一次结果的 view.pFrame：与上面的图**一起**持（Frame::pKeepAlive 的契约，图可能坐落在相机池块上）
    int  m_nViewWanted = 0;            // 用户想看哪张：PreviewStrip::ImageView 的整数值（0 底图 / 1 输入 / 2 输出）；
                                       // 本头文件只前置声明 PreviewStrip，存整数免得为一个枚举引整个部件头
    // 20260925 ZJH P3 复查 R10：想看哪张输出记**键**（节点.字段），不记序号——光度立体改了输出类型，
    // 这一轮写出的张数一变，序号 1 就从「法线·列分量」变成了「高度场」
    QString m_strOutputWanted;
    // 20260928 ZJH ⑤b P4（R14）：「看第几个」。m_strInstSource = 本节点所在逐个检测区的源（空 = 不在区里，不出选择）；
    // m_nInstViewed = 正看第几个（0 起，-1 = 还没跑出个数）；m_bInstPicked = 用户在这个窗口里亲手选过（换目标节点时清）；
    // m_lstInstOks = 各个的结论（整条跑回来整份换、只跑一个回来只改那一位），选项上的「NG」照它标
    QString      m_strInstSource;
    int          m_nInstViewed = -1;      // 20261031 ZJH 正看第几个，0 起，负 1 表示还没跑出个数
    bool         m_bInstPicked = false;   // 20261031 ZJH 用户是否在本窗口亲手选过
    QVariantList m_lstInstOks;            // 20261031 ZJH 各个的结论，选项上标 NG 用
    bool         m_bInstCavity = false;   // 20260928 ZJH ⑤b P5a：源这一轮是固定穴位模式（选项、幅值曲线写「k 号穴」）
    void refreshInstanceChoices(const LocalRunResult& result);   // 试跑回来：按这一轮更新选项与正看哪一个
    void dropLastImages();             // 上一轮的图不再对应画面（换了工作图 / 关窗）：扔掉，画面回底图
    void applyImageView();             // 按「想看哪张」与「这一轮有哪些」摆切换器并换画面；想看的这轮没有就先落回底图
    NodeImageViews currentImageViews() const;   // 20260925 ZJH P3 复查 R10：本节点这一轮能切到哪几张（applyImageView 与切换器回调共用）

    // 20260925 ZJH A6（阿丘模块对话框底栏左侧「执行 · OK/NG · 耗时」）：左下角常驻的「本节点」胶囊。
    // 原先试跑结论只写在提示行里，二十多处别的提示会把它冲掉，而且只报总耗时——本节点自己多慢在这个窗口里
    // 哪儿都看不到。胶囊只管结论，提示行只管消息，两边互不覆盖
    ElidedChip*            m_pPill = nullptr;       // 会让路的标签：限宽、窄了省略，全文进悬停提示
    NodePill               m_pill;                  // 当前显示的内容（换主题时按它重新取色）
    bool                   m_bPillStale = false;    // 真 = 正在跑 / 结果已不对应当前参数：保留文字、调暗
    void setPill(const NodePill& pill);             // 换内容（结论到了、换了节点）
    void markPillStale();                           // 调暗但保留文字（派工了、或改了参数没自动跑）
    void refreshPillColor();                        // 按档位/是否调暗取色（换主题也走这里）
    QString            m_strStatsStation;   // 20260915 ZJH M3-T3：最近一批图集统计是哪个工位的
    QVector<ItemStats> m_vecStats;          // 20260915 ZJH M3-T3：那一批的统计（全工位，喂判定页前按节点筛）
    void feedJudgeStats();                  // 20260915 ZJH 按 m_strStation/m_strNode 筛出本节点的统计交给判定页

    // 20260909 ZJH 当前工作图。未初始化 = 没有工作图（提示「无工作图：换图…或抓当前帧」）。
    // 它是本窗口的核心状态：训练的参考图、区域会话/检视的底图、本地试跑喂给流程的那一帧，全是它
    HalconCpp::HImage m_hoWork;
    // 20260929 ZJH ③ 修复（P4-3）：第几张工作图——用户换了工作图（开窗取帧 / 换图 / 抓帧 / 参考图 / 标准形状）加一，试跑回填不加
    // （回填的是这一轮算子看到的同一张图）。本地试跑包帧时写进帧号，执行器据此判断单跑能不能复用上一轮的表
    quint64 m_nWorkGen = 0;

    // 20260909 ZJH 「抓当前帧」的来源：onFlushed 记下的同工位最近一帧（只在窗口可见时记，关窗 reset）。
    // 持的是 FramePtr = 钉着一块相机池块，所以关窗必须放手（见 closeEvent）
    abi::FramePtr m_pLastLive;

    // 20260909 ZJH 修复轮 1（C1，Critical）：控制器 sessionStateChanged 的**参数缓存**，refreshBarEnabled 只认它。
    // 为什么不能回问 m_pSetup->sessionActive()：普通 ROI 编辑收尾时，控制器的 finishRoiUi 是在
    // HalconView::endRoiEdit 的调用栈里发这个信号的（它先 emit roiEdited/roiEditCancelled、
    // 函数末尾才 m_bRoiEditing = false），此刻 roiEditing() **仍为真** → sessionActive() 恒真 → 工具条四个键
    // 被永久禁死（此后再没有别的事件会来重算），「在图上编辑 → 确定 → 试跑」这条主用例第一步之后就点不动了。
    // 控制器发的是**事实通知**（进入发 true、收尾发 false，见 NodeSetupController::finishRoiUi 末尾那段写死 false
    // 的理由），事实通知就该被原样记下来，不该再去问一个此刻还没更新完的状态查询
    bool m_bSessionActive = false;

    QString m_strLocalNode;   // 20260909 ZJH 本次本地运行的截断节点（空 = 整条）：完成时提示措辞按它分叉
    // 20260909 ZJH 修复轮 1（M3）：本次运行的提示前缀（见 runLocal 声明处）。start() 时记下，
    // onLocalRunFinished 生成结论时贴在最前面；下一次不带前缀的运行会把它清掉
    QString m_strRunHintPrefix;
    // 20260909 ZJH 本地运行的「世代号」，防陈旧结果落到已经换了目标/已经关掉的窗口上（同 FlowEditController 的
    // m_nLocalEpoch/m_nPendingEpoch，理由逐字相同）。任何一次"结果作废"的事件（换目标节点 / 关窗）都 ++Epoch
    int m_nLocalEpoch   = 0;
    int m_nPendingEpoch = 0;    // 20261031 ZJH 在途那一轮本地运行发出时的世代号

    QString m_strLastPickDir;   // 20260909 ZJH 「换图…」上次选图的目录：连着换几张时不必每次从头找
};

}
