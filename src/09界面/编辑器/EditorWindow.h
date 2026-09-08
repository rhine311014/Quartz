#pragma once
// 20260907 ZJH U1-b Task 5（设计 §7 / E1 版面）：流程编辑器窗口——把 Task 2~4 的部件组装成一个独立窗口，
// 并把 U1-a 从运行画面移除的两条链（ROI 在图编辑、形状匹配训练）原样恢复到这里。三列版面：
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
#include "FlowCanvasModel.h"
#include "LocalFlowRunner.h"   // 20260909 ZJH U1-d Task 3：本地执行器（成员指针 + onLocalRunFinished 的 LocalRunResult 参数要完整类型）
#include "RecordView.h"
#include "RegionEditSession.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QList>
#include <QMainWindow>
#include <QString>
#include <QVariantMap>
#include <functional>

class QCloseEvent;
class QSplitter;

namespace quartz::ui {

class EditorToolBar;
class FlowCanvas;
class PreviewStrip;
class PropertyPanel;
class ToolBox;

class EditorWindow : public QMainWindow {
    Q_OBJECT
public:
    EditorWindow(vision::Solution& solution, const vision::ToolRegistry& registry, const QString& strSolutionPath, QWidget* pParent = nullptr);
    using ApplyTopologyFn = std::function<bool(const QString& strStation, QString* pErr)>;   // main.cpp：stopAll → build → … → startAll
    // 20260909 ZJH U1-d Task 3：原来这里还有 `using SoftTriggerFn` 与 setSoftTrigger——「试跑一帧」曾经是"给
    // 软触发工位发一次软触发，等产线把结果送回来"。整条已删除：试跑改成本地执行（LocalFlowRunner 在工作线程
    // 里直接跑一遍当前草稿），不再依赖产线在跑、也不再挑触发模式，那条注入自然没有存在意义。main.cpp 里
    // 对应的 editor.setSoftTrigger(...) 接线一并删掉
    void setApplyTopology(ApplyTopologyFn fn);
    void openStation(const QString& strStation, const QString& strNode = QString());        // 运行画面「编辑流程」带当前工位/节点打开
    // 20260909 ZJH U1-d Task 3：预览条此刻显示的那一帧（可空）。给 Task 6 的节点设置窗口当"初始工作图"用——
    // 从编辑器打开设置窗口时，用户看着的就是这一帧，窗口该拿同一张图开工，而不是自己再去要一帧。只读访问器，
    // 不改任何状态；帧本身是 shared_ptr，取出来的这一份会把池块多钉住一会儿（设置窗口拿去深拷贝后即释放）
    abi::FramePtr previewFrame() const;

signals:
    void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);   // 转发 PropertyPanel::paramCommitted，供运行画面刷新只读参数页签
    void topologyApplied(const QString& strStation);                                              // 20260907 ZJH replaceFlow 成功、且需要重建时 fnApplyTopology 也成功之后（仅版面变化不重建也会发）

public slots:
    void onFlushed(const QString& strStation, const quartz::ui::RecordView& latest, const quartz::ui::StationCounters& counters);   // 同 RunWindow 的签名，main.cpp 把 DisplayThrottle::flushed 也连到这里

protected:
    void closeEvent(QCloseEvent*) override;

private slots:
    void onStationChanged(const QString& strStation);   // 工具栏工位下拉：草稿脏先问三选一，取消则把下拉退回去
    void onNodeSelected(const QString& strNode);        // 画布单选变化：属性面板与预览节点跟着走
    void onApplyClicked();                              // 「应用到运行」按钮
    void onTrialRunClicked();                           // 「试跑一帧」按钮
    void onSaveClicked();                               // 「保存」按钮
    void onFreezeToggled(bool bFrozen);                 // 预览条冻结键：ROI 编辑期把解冻动作弹回去（禁用之外的兜底）
    void onRoiEditRequested(const QString& strKey, const QString& strShape, const QVariantMap& roi);   // 属性面板「在图上编辑」
    void onRoiEdited(const QVariantMap& roi);           // HalconView 确定：按发起时钉住的三元组提交
    void onRoiEditCancelled();                          // HalconView 取消 / beginRoiEdit 同步失败
    void onPropButton(const QString& strKey);           // 属性面板 Button 参数：目前只有形状匹配的 key=="train"

    // 20260909 ZJH U1-d Task 3：本地执行两条入口与一个回收点
    void onRunToNode(const QString& strNode);                                     // 画布 ▶ / 右键「运行到此」：跑到这个节点（含）为止
    void onLocalRunFinished(const quartz::ui::LocalRunResult& result);            // LocalFlowRunner::finished（已在主线程）：恢复按钮 + 上色 + 冻结预览

    // 20260907 ZJH SM Task 8：区域编辑条（PreviewStrip::RegionBarMode::Edit）六个动作按钮的转发信号槽——
    // 掩模/负区域编辑会话由这六个槽驱动 m_session + HalconView 的交互式绘制
    void onRegionNewShape();   // 「新图形」：开始画一个新的候选图形
    void onRegionAdd();        // 「加入」：把当前候选图形并入区域
    void onRegionUndo();       // 「撤销」：撤销上一次加入
    void onRegionClear();      // 「清空」：清空已加入的全部图形
    void onRegionFinish();     // 「完成」：结束编辑会话并提交（写 .hobj、setParam、bumpTrainRequest）
    void onRegionCancel();     // 「取消」（Edit）/「关闭」（Inspect）：结束编辑会话不提交

private:
    // 20260907 ZJH 「草稿脏了却要离开当前草稿」时的三选一。工位切换、openStation 换工位、关窗三处都要问同一个
    // 问题、给同一组选项，抽成一个枚举 + 一个函数，三处的文案与按钮顺序不会各写各的分叉
    enum class DraftChoice { Apply, Discard, Cancel };
    DraftChoice askDraft();

    // 20260909 ZJH U1-d Task 3：一次本地试跑的发起点，「试跑一帧」（strStopAfter 为空 = 整条）与「运行到此」
    // （strStopAfter = 目标节点名）共用。为什么合成一个函数——两条入口除了这一个参数之外，前置校验、请求
    // 组装、忙态处理、按钮与提示的收放全部相同；分成两份迟早会有一处改了另一处没改
    void runLocal(const QString& strStopAfter);
    // 20260909 ZJH 修复轮 1（I3）：退出本地结果态的唯一出口。三个调用点（用户按「冻结」取消、ROI/会话/检视
    // 收尾时 unfreezeAfterRoi 把自动加的冻结还回去、换工位 loadStation）此前各写各的，其中 unfreezeAfterRoi
    // 那一条**漏了**——它经 PreviewStrip::setFrozen(false) 解冻（内部 QSignalBlocker，不发 freezeToggled），
    // 于是界面显示"未冻结"而 m_bLocalResult 仍为真、onFlushed 永远早退，画面再也不动，看起来就是卡死
    void leaveLocalResult();
    void loadStation(const QString& strStation);         // 把某工位的已应用流程读进草稿并重建画布/面板/预览
    bool applyTopology();                                 // 「应用到运行」的全部动作；返回真 = 方案与运行都跟上了
    void retryRebuild();                                  // 20260907 ZJH I5：草稿不脏、只有运行没跟上时，只重试 fnApplyTopology 这一步
    void refreshApplyPending();                           // 20260907 ZJH I5：按「草稿脏 || 运行待重建」两个事实一起算按钮高亮
    void noticeRebuildPending(bool bLeavingStation);      // 20260907 ZJH I5：离开/关窗时若运行仍未重建，说明一句（换工位时顺带清标志）
    void showNodeIfApplied(const QString& strNode);       // 已应用的节点才给属性面板，未应用的只提示"先点应用"
    bool isLocalStation(const QString& strStation) const;  // 20260907 ZJH M2：这个工位是不是本机执行（strExecutor=="local"），与工位下拉同一份来源
    bool trainCurrentNode(QString* pErr, QString* pRefPath);   // 形状匹配训练链：写参考图 + 两次 setParam
    bool bumpTrainRequest(const QString& strStation, const QString& strNode, QString* pErr);   // 20260907 ZJH 从 trainCurrentNode 抽出：读旧计数 +1 提交，供训练链与区域会话完成时共用
    QString nodeParam(const QString& strStation, const QString& strNode, const QString& strKey) const;   // 读方案里的参数（同 trainCurrentNode 读 trainRequest 的路径），缺省空串
    bool loadRefImage(const QString& strStation, const QString& strNode, HalconCpp::HImage* pOut, QString* pErr) const;   // refImage → 绝对路径 → 读图（灰度化）

    // ---- 掩模/负区域编辑会话（SM Task 8） ----
    bool beginRegionSession(RegionEditSession::Kind kind);   // 读参考图与现有区域文件、进入静态图+ROI编辑界面；失败弹框返回 false
    void endRegionSession();                                  // beginRegionSession 每一步的逆操作，成对出现
    void refreshRegionOverlay();                              // 按 m_session.accumulated() 刷新 HalconView 的编辑区域叠加

    // ---- 检视模式（SM Task 9）----
    bool beginInspect();   // 读 .model.json/.contours.hobj/掩模/负区域，静态图+叠加进入检视界面；失败弹框返回 false
    void endInspect();     // beginInspect 每一步的逆操作，成对出现（同 endRegionSession 的收尾顺序）

    // ---- ROI 编辑期的界面收放（进入/收尾各一处，成对出现，不散在四个槽里） ----
    void enterRoiUi();            // 冻结预览、亮出确定/取消、锁画布选中、禁工位下拉与冻结键、把预览拉到一半高
    void finishRoiUi();           // 上面每一步的逆操作；beginRoiEdit 同步失败那条路径也会走到，必须幂等
    void unfreezeAfterRoi();      // 只解本流程加的那一次冻结（m_bRoiAutoFroze），用户自己按下的不替他解

    vision::Solution&           m_solution;
    const vision::ToolRegistry& m_registry;
    QString                     m_strSolutionPath;   // 20260907 ZJH 保存目标；空串 = 内建缺省方案，存回 Solution::defaultPath()（同 RunWindow::closeEvent 的终审 C1 口径）

    FlowCanvasModel m_model;      // 本地草稿：画布的唯一数据源，与 m_solution 里的 flow 只在「应用到运行」时合流

    EditorToolBar* m_pToolBar  = nullptr;
    ToolBox*       m_pToolBox  = nullptr;
    FlowCanvas*    m_pCanvas   = nullptr;
    PreviewStrip*  m_pPreview  = nullptr;
    PropertyPanel* m_pProps    = nullptr;   // 20260907 ZJH 可编辑模式：**不调** setReadOnly(true)（缺省即可编辑），编辑器就是改配方的地方
    QSplitter*     m_pMidSplit = nullptr;   // 中列竖向分割器（画布 | 预览条）；ROI 编辑期要临时改它的份额

    // 20260907 ZJH 评审修复轮 1（I3 / Ruling 13）：原先这里有 m_pStationBox / m_pPreviewFreezeBtn 两个靠
    // findChild 从 Task 4 控件内部摸出来的子部件指针（ROI 编辑期要禁「换工位」「换帧」两个入口），已整体
    // 删除——EditorToolBar::setStationEnabled / PreviewStrip::setFreezeEnabled / EditorToolBar::setCurrentStation
    // 三个正式接口落地后不再需要绕过公开接口。两条纯信号槽的兜底保留（onStationChanged 顶部的 roiEditing
    // 拒绝、onFreezeToggled 里的解冻回弹）：它们挡的是"别的代码路径改动选中/冻结态"，与 findChild 无关

    QString m_strStation;       // 当前正在编辑的工位；空串 = 还没载入过任何工位（构造函数刚起步的那一瞬）
    QString m_strPreviewNode;   // 预览条只叠加这个节点的图元；空串 = 全部节点

    // ---- ROI 编辑的进行中状态（三元组同生共死，见 onRoiEdited/onRoiEditCancelled 的注释） ----
    QString    m_strRoiKey;                    // 正在编辑哪个参数键；空 = 没有进行中的 ROI 编辑
    QString    m_strRoiStation;                // 20260904 ZJH 终审 C3(a)：发起编辑那一刻的工位……
    QString    m_strRoiNode;                   // …………与节点，提交按它们走，不按提交那一刻的选中态
    bool       m_bRoiAutoFroze  = false;       // 20260904 ZJH Ruling 15 ②：这次冻结是本流程加的，收尾才该解
    bool       m_bRoiUiActive   = false;       // 真 = enterRoiUi 真的改过界面，finishRoiUi 才需要做那几步"成对"的还原
    QList<int> m_lstMidSizesBeforeRoi;          // 预览拉高之前中列分割器的份额；空 = 没拉高过，无需还原

    // ---- 掩模/负区域编辑会话（SM Task 8）+ 检视模式（SM Task 9）的进行中状态 ----
    RegionEditSession   m_session;            // active()==false 时没有进行中的区域会话
    HalconCpp::HImage   m_hoSessionRef;       // 会话底图（算初始图形的中心/半径用）
    QString             m_strSessionShape;    // 「新图形」时选的形状，「加入」时按它转区域
    bool                m_bInspecting = false;   // 20260908 ZJH SM Task 9：检视模式是否进行中（beginInspect/endInspect 成对置位）

    // 20260907 ZJH 评审修复轮 1（I5）：方案已改、运行未按它重建。与 m_model.dirty() 是两个不同的事实
    // （理由见类头注释），按钮高亮取两者的或，askDraft 只看 dirty()。关窗不清它（窗口只是隐藏，下次打开
    // 同一工位还能接着重试），换工位时清（它说的是"这个工位的运行没跟上"，新工位不该继承）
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
    // 20260909 ZJH 修复轮 1（I2）：本地运行的「世代号」，防陈旧结果覆盖新画布。本地运行是异步的（工作线程
    // 跑，finished 排队投回主线程），派工之后用户完全来得及换工位、点「应用到运行」——那之后画布上已经是
    // 另一份拓扑，旧那次的结果落地会给新画布上色、还把 m_bLocalResult 重新置真，从此实时记录被永久挡住。
    // 规则：任何一次"本地结果作废"的事件（换工位 / 应用成功 / 只重试重建成功 / 退出本地结果态）都 ++Epoch；
    // runLocal 把当时的 Epoch 抄进 m_nPendingEpoch，onLocalRunFinished 发现两者对不上就整条丢弃这次结果
    int              m_nLocalEpoch   = 0;
    int              m_nPendingEpoch = 0;

    ApplyTopologyFn m_fnApplyTopology;   // 空 = 无头/测试场景，「应用到运行」只改方案不重建运行
};

}
