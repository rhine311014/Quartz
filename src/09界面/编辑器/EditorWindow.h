#pragma once
// 20260907 ZJH U1-b Task 5（设计 §7 / E1 版面）：流程编辑器窗口——把 Task 2~4 的部件组装成一个独立窗口，
// 并把 U1-a 从运行画面移除的两条链（ROI 在图编辑、形状匹配训练）原样恢复到这里。三列版面：
// 左 ToolBox（拖工具）| 中竖向分割器 { FlowCanvas 画布 | PreviewStrip 预览条 } | 右 PropertyPanel（可编辑），
// 顶部 EditorToolBar（工位下拉 + 试跑/应用/保存/主题）。
//
// 20260907 ZJH 本窗口的核心状态是「草稿 vs 已应用」这一对：FlowCanvasModel 是用户正在改的**本地草稿**，
// Solution 里的 flow 才是**运行中真正生效**的那一份。两者只在「应用到运行」这一个动作里合流
// （replaceFlow + fnApplyTopology）。所有"要不要提示先应用""能不能改这个节点的参数""关窗要不要问"
// 的判断都来自这一对的差异（m_model.dirty()），不另设标志位——多一个标志位就多一处会和事实分叉的地方。
//
// 20260907 ZJH 分层：本类只经 std::function 与信号槽拿外部能力（重建拓扑、软触发），不 include 10应用 的任何
// 东西；与 RunWindow 的既有约定一致（RunWindow::setRunControl 同款注入方式），窗口不认识 SolutionAssembler。
//
// 20260907 ZJH 生命周期：main.cpp 持它为单例，关闭 = 隐藏（WA_DeleteOnClose 显式关掉），openStation() 再次
// 显示时按传入的工位/节点重载。窗口隐藏期间 onFlushed 仍会被调用（记录流一直连着），届时只更新画布配色与
// 预览，代价可忽略，好处是重新显示时画面已经是最新的、不用等下一条记录。
#include "FlowCanvasModel.h"
#include "RecordView.h"
#include "Solution.h"
#include "ToolRegistry.h"
#include <QList>
#include <QMainWindow>
#include <QString>
#include <QVariantMap>
#include <functional>

class QCloseEvent;
class QComboBox;
class QPushButton;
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
    using SoftTriggerFn   = std::function<bool(const QString& strStation)>;                  // main.cpp：runner(strStation)->softTrigger()
    void setApplyTopology(ApplyTopologyFn fn);
    void setSoftTrigger(SoftTriggerFn fn);
    void openStation(const QString& strStation, const QString& strNode = QString());        // 运行画面「编辑流程」带当前工位/节点打开

signals:
    void paramCommitted(const QString& strStation, const QString& strNode, const QString& strKey);   // 转发 PropertyPanel::paramCommitted，供运行画面刷新只读参数页签
    void topologyApplied(const QString& strStation);                                              // replaceFlow + fnApplyTopology 都成功之后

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

private:
    // 20260907 ZJH 「草稿脏了却要离开当前草稿」时的三选一。工位切换、openStation 换工位、关窗三处都要问同一个
    // 问题、给同一组选项，抽成一个枚举 + 一个函数，三处的文案与按钮顺序不会各写各的分叉
    enum class DraftChoice { Apply, Discard, Cancel };
    DraftChoice askDraft();

    void loadStation(const QString& strStation);         // 把某工位的已应用流程读进草稿并重建画布/面板/预览
    bool applyTopology();                                 // 「应用到运行」的全部动作；返回真 = 方案与运行都跟上了
    void showNodeIfApplied(const QString& strNode);       // 已应用的节点才给属性面板，未应用的只提示"先点应用"
    void syncStationBox(const QString& strStation);       // 程序化把工位下拉定位到某工位（QSignalBlocker，不当用户切换）
    bool trainCurrentNode(QString* pErr, QString* pRefPath);   // 形状匹配训练链：写参考图 + 两次 setParam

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

    // 20260907 ZJH 这两个指针指向 Task 4 两个控件的内部子部件，靠 findChild 取。为什么要它们：ROI 编辑期
    // 必须禁掉「换工位」和「换帧」两个入口（否则用户能在 ROI 手柄底下把画面换掉，画好的框会落在另一张图 /
    // 另一个节点上），而 EditorToolBar/PreviewStrip 的公开接口都没有对应的 setXxxEnabled——见报告 concerns。
    // 取不到时为空指针，所有用到它们的地方都判空，并且另有两条纯公开接口的兜底（onStationChanged 顶部的
    // roiEditing 拒绝、onFreezeToggled 里的解冻回弹），findChild 将来失配也不会真的放行这两个入口
    QComboBox*   m_pStationBox       = nullptr;
    QPushButton* m_pPreviewFreezeBtn = nullptr;

    QString m_strStation;       // 当前正在编辑的工位；空串 = 还没载入过任何工位（构造函数刚起步的那一瞬）
    QString m_strPreviewNode;   // 预览条只叠加这个节点的图元；空串 = 全部节点

    // ---- ROI 编辑的进行中状态（三元组同生共死，见 onRoiEdited/onRoiEditCancelled 的注释） ----
    QString    m_strRoiKey;                    // 正在编辑哪个参数键；空 = 没有进行中的 ROI 编辑
    QString    m_strRoiStation;                // 20260904 ZJH 终审 C3(a)：发起编辑那一刻的工位……
    QString    m_strRoiNode;                   // …………与节点，提交按它们走，不按提交那一刻的选中态
    bool       m_bRoiAutoFroze  = false;       // 20260904 ZJH Ruling 15 ②：这次冻结是本流程加的，收尾才该解
    bool       m_bRoiUiActive   = false;       // 真 = enterRoiUi 真的改过界面，finishRoiUi 才需要做那几步"成对"的还原
    bool       m_bStationBoxWasEnabled = true;  // 禁用工位下拉之前它本来是不是可用的（单工位方案里它本就禁用，不能一律还原成可用）
    QList<int> m_lstMidSizesBeforeRoi;          // 预览拉高之前中列分割器的份额；空 = 没拉高过，无需还原

    ApplyTopologyFn m_fnApplyTopology;   // 空 = 无头/测试场景，「应用到运行」只改方案不重建运行
    SoftTriggerFn   m_fnSoftTrigger;     // 空 = 没人给试跑能力，「试跑一帧」只提示
};

}
