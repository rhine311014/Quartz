#pragma once
// 20260907 ZJH U1-b Task 3（设计 §9）：流程编辑器的节点画布。它是 FlowCanvasModel（Task 2 纯模型）之上的
// 场景层——本类不保存任何流程数据，用户的每一个动作（拖入工具、连线、拖动、改名、删除、自动布局）都原封不动
// 转成一次模型调用，再按模型的返回值决定要不要真的改场景图形。模型说"不行"（成环/重名），画布就只发一条
// rejected 让宿主去提示，场景图一个像素都不动，两边永远不会出现"画面上连上了、模型里没连上"的分叉状态
#include "DisplayPack.h"
#include "NodeAlign.h"   // 20260914 ZJH M1-T7b：alignSelection 的模式枚举
#include "ParamSet.h"
#include "ToolRegistry.h"   // 20260918 ZJH P1「连线即数据」：m_pRegistry 的类型（查"谁吃图、谁出图"）

#include <functional>   // 20260925 ZJH B2：改名守卫
#include <QGraphicsView>
#include <QHash>     // 20260914 ZJH M1-T7：一次拖动的起点表（节点名 → 按下前坐标）
#include <QMap>
#include <QPoint>
#include <QPointF>
#include <QSet>          // 20260907 ZJH removeNodeInternal 的 QSet<WireItem*>* 参数：模板类不便前置声明，直接包
#include <QString>
#include <QStringList>
#include <QVector>

class QTimer;  // 20261031 ZJH 前置声明，成环高亮的定时器

namespace quartz::vision {
class Flow;   // 20260928 ZJH ⑤b P3e：refreshRegionFrames 的形参（只要引用，前置声明即可，不把 Flow.h 拖进本头）
}

namespace quartz::ui {

class FlowCanvasModel;     // 20261031 ZJH 前置声明，画布的纯模型层
class NodeItem;            // 20261031 ZJH 前置声明，节点卡片图元
class InstanceFrameItem;   // 20260928 ZJH ⑤b P3e：逐个检测区外框图元（定义在 FlowCanvas.cpp，只有画布用）
class PortItem;            // 20261031 ZJH 前置声明，卡片上的端口图元
class WireItem;            // 20261031 ZJH 前置声明，连线图元

// 20261031 ZJH 节点画布：模型之上的场景层，每个用户动作先转成模型调用，模型拒绝就不改图形
class FlowCanvas : public QGraphicsView {
    Q_OBJECT
public:
    // 20260907 ZJH 工具箱拖到画布上的 MIME 类型（与 Task 4 的 ToolBox 约定）：负载就是算子类型名的 UTF-8 字节。
    // 公开成常量而不是让两边各写一遍字面量——拼错一个字符的后果是"拖不进去且毫无提示"，极难查
    static constexpr const char* kMimeToolType = "application/x-quartz-tooltype";

    explicit FlowCanvas(QWidget* pParent = nullptr);  // 20261031 ZJH 构造时建场景、设手势与主题订阅
    // 20260908 ZJH 退出断言修复：scene 是本类子对象，会在 ~QObject 阶段（派生部分已析构）才销毁，销毁时删选中图元会
    // emit selectionChanged 打到半析构的 this 上（Qt 断言 "Called object is not of the correct type"）。析构函数里先断连、
    // 屏蔽信号并清空场景，让 ~QObject 删的是一个空场景。见 FlowCanvas.cpp 实现处注释
    ~FlowCanvas() override;

    // 20260918 ZJH P1「连线即数据」：注入算子注册表（查"谁吃图、谁出图"）。不注入也能用——
    // 那时连线只连线、不动参数，与 09-18 之前的行为逐位一致，不崩也不报错
    void    setRegistry(const vision::ToolRegistry* pRegistry) { m_pRegistry = pRegistry; }
    void    setModel(FlowCanvasModel* pModel);                        // 不拥有；调用方保证其生命周期覆盖本控件。setModel 后立刻 rebuildScene()
    void    rebuildScene();                                           // 按模型全量重建 item（节点/连线/坐标）
    // 20260926 ZJH D1-A1：「本配方尚未设定」角标按有效 extra 重挂（面板改参撤掉方案里的标记后，宿主调它让角标跟上）
    // 20260927 ZJH ②：同一次有效流程顺带挂**引用体检**角标（checkNodeRefs，草稿名空间）；原名 refreshRecipeUnsetBadges
    void    refreshNodeBadges();
    // 20260926 ZJH D1-A2：改名后把「复制参数」剪贴内容里对旧名的引用换成新名（宿主在改名钩子里转过来）。
    // 不换的话：复制判定参数（useNodes=卡尺）→ 卡尺改名左卡尺 → 粘贴，写进去的是一个不存在的节点名
    void    rewriteCopiedRefs(const QString& strOld, const QString& strNew);
    void    applyBriefs(const QVector<vision::NodeBrief>& vecNodes);   // 运行态着色 + 体内两行文字；未出现在列表里的节点置灰
    void    clearBriefs();                                            // 换工位 / 拓扑应用之后全部回灰
    QString selectedNode() const;                                     // 单选节点名；多选或无选中一律返回空串
    // 20260907 ZJH 评审修复轮 1（I3 / Ruling 13）：按名字选中某个节点。为什么需要它——宿主（FlowEditController）
    // 的 openStation(工位, 节点) 要把"运行画面当前看的那个节点"带进编辑器，此前只能把右栏属性面板指过去，
    // 画布上却没有任何卡片被高亮，两处对不上。空串 = 只清选中；画布上没有这个名字（还没应用 / 打错）也
    // 只清选中，不静默选一个别的。锁定期按 setSelectionLocked 的既有约定拒绝并 emit rejected——程序化选中
    // 与用户点选在 ROI 编辑期是同一件不该发生的事，不给它开后门
    void    selectNode(const QString& strNode);
    // 20260914 ZJH M1-T7：加一个节点到场景坐标 ptScene（拖放与工具栏「添加工具…」共用这一条：建模型节点 + 图元 +
    // 选中 + modelChanged）。返回去重后的节点名；没有模型时返回空串
    QString addNodeAt(const QString& strType, const QString& strDisplay, const QPointF& ptScene, bool bSelect = true);   // 20261011 ZJH Q2b 评审 I1：bSelect 假 = 不选中（插入宏里先连好再选）
    void    selectAll();                                              // Ctrl+A：全选节点（锁定期无效）
    // 20260914 ZJH M1-T7b：节点整体复制/粘贴（含参数，走系统剪贴板 → 跨工位/跨窗口）与多选对齐/分布
    QStringList selectedNodes() const;                                // 当前选中的全部节点名（多选也给全）
    void    copySelection();                                          // Ctrl+C / 右键「复制节点」：选中集 → 系统剪贴板
    void    pasteFromClipboard(const QPointF* pAtScene = nullptr);    // Ctrl+V / 右键「粘贴节点」：pAtScene 给了就把整组的左上角放到那里，否则原位偏移 (40,40)
    bool    hasNodeClipboard() const;                                 // 系统剪贴板里有没有本程序的节点数据
    void    alignSelection(NodeAlignMode mode);                       // 右键「对齐/分布」：≥2 张对齐、≥3 张分布，一步撤销
    // 20260914 ZJH M1-T7c：向导视图（FlowListView）的三个入口——列表只发信号，改模型的仍然只有画布这一处
    void    deleteNode(const QString& strName);                       // 与右键「删除」同一条路（锁定检查 + removeNodeInternal + 播报）
    void    renameNodeInteractive(const QString& strName);            // 与右键「重命名」同一条路（弹输入框）
    // 20260925 ZJH B2：改名之前的最后一道关（宿主注入）。返回假 = 不改。宿主拿它点名「其它配方里存着这个节点的参数」
    void    setRenameGuard(std::function<bool(const QString& strOld, const QString& strNew)> fn) { m_fnRenameGuard = std::move(fn); }
    // 20261011 ZJH Q2a-T11（设计 §6）：节点结构锁（宿主注入）。返回非空 = 这个节点锁着（原因）：删、改名、停用、删连进它的线一律拒并说原因，
    // 参数照改。装配的位置工位 / 记录工位里，图像源、定位节点、卡槽区节点由装配生成（卡槽在阶段板上增删），防误删
    void    setNodeLockFn(std::function<QString(const QString& strNode)> fn) { m_fnNodeLock = std::move(fn); }
    // 20261101 ZJH F2（用户 11-01「位置修正插进来来源没接上」）：连线 / 换位之后、宏收口之前的钩子（宿主注入）。
    // lstNodes = 这次换了上游的节点；返回一句要补进提示的话（空 = 不说）。宿主拿它给「位置来源还空着」的位置修正自动接来源——
    // 写的命令进同一个宏，一次 Ctrl+Z 连线与来源一起撤。调用点：手拖连线、connectWithBind（插入工具）、reorderInChain（上移 / 下移）
    using LinkHook = std::function<QString(const QStringList& lstNodes)>;
    void    setLinkHook(LinkHook fn) { m_fnLinkHook = std::move(fn); }
    QString lastLinkHint() const { return m_strLastLinkHint; }   // 20261101 ZJH 最近一次钩子说的话（插入工具接在自己的顶栏提示后面）
    // 20260925 ZJH A4：停用/启用一个节点——卡片勾选框、画布右键、流程清单右键**三处共用这一个**。
    // 原先卡片与画布右键各写了一份（命令 + 重画 + 播报），清单再抄第三份就是三处迟早走岔。
    // 锁定期（ROI 编辑中）拒绝并说明；值没变不做事（不记一条空撤销）
    void    setNodeEnabledInteractive(const QString& strName, bool bEnabled);
    // 20261031 ZJH 上移或下移：在直线段里与前驱或后继换位，一步宏，不能换时提示并返回假
    bool    reorderInChain(const QString& strName, bool bUp);
    // 20260927 ZJH P4：经命令连一根线，并按连线绑定下游输入图（一步宏，与手拖连线同一规则）。不建图元——调用方随后 rebuildScene。
    // 被拒（成环 / 重复）时提示并返回 false，草稿不变
    bool    connectWithBind(const QString& strFrom, const QString& strTo);
    // 20261029 ZJH P3 终审修 F2（用户 10-29「新加工具只能在末尾，不能在中插入」）：strNew 接管 strFrom 的普通出线——A→B 原位换成 新→B
    // （B 的前驱下标不动：首前驱定基准与连图继承）；后继的输入图按换位同一规则跟上（新工具出图就改读它的、不出图读的图不变）。
    // 不接管：strFrom 是条件（条件后面的支由工作区挑）、条件的支、连进锁着的节点、strNew 自己。不开宏：调用方（插入工具）在自己的宏里调。
    // 返回接管了几条（0 = 没有可接管的）；pRebound 非空时写回改了输入图的后继个数
    int     takeOverSuccessors(const QString& strFrom, const QString& strNew, int* pRebound = nullptr);
    // 20261011 ZJH Q2b-T3 工具流程 / 工具工作区的写入口（编辑器拼撤销宏时用）：
    QString nodeLockReasonOf(const QString& strNode) const { return nodeLockReason(strNode); }   // 节点锁的原因（空 = 没锁）
    bool    connectPlain(const QString& strFrom, const QString& strTo, std::function<bool()> fnKeepOnUndo = {});   // 只连线、不改绑输入图（触发连接、工作区的引用连接）；锁 / 成环拒绝并发 rejected；fnKeepOnUndo 见 ConnectCommand::setKeepOnUndo
    // 20261011 ZJH Q2d：从条件连一支到 strTo（strBranch 空 = 条件支，vision::kBranchElse = 默认支）。已连着另一支 = 原位改挂（下标不动、首前驱不变）。
    // 一步可撤销；连进锁着的节点、成环、已经是这一支都拒（emit rejected 说原因）
    bool    connectBranch(const QString& strGate, const QString& strTo, const QString& strBranch);
    bool    disconnectEdge(const QString& strFrom, const QString& strTo);   // 断一条边：与右键删线同一条路（锁、改绑下游输入图），图元重建         // 上移/下移：直线段里与前驱/后继换位（FlowReorder 出计划），一步宏；不能换时提示并返回 false
    bool    selectionLocked() const { return m_bSelectionLocked; }   // 宿主判断撤销/重做能不能做
    // 20260909 ZJH U1-d Task 6 修复轮 1（M1）：编辑器不再进入 ROI 编辑（图上交互整段搬去节点设置窗口，
    // 那边没有画布可锁），本接口**当前没有生产调用方**。保留而不删：它表达的是画布自己的一个能力
    // （"此刻拒绝一切选中/删除/改名"），将来任何需要在画布上锁定的场景（多选拖拽、批量改名、只读查看）
    // 都会用到（评审裁定：保留接口）。核实过：本仓库当前**没有**任何调用方，用例也没有——界面部件类没有
    // 自动化用例（测试进程只有 QCoreApplication，起不了 QWidget），这一句如实记着，免得下一个人按"有用例
    // 兜着"去改它的行为
    void    setSelectionLocked(bool bLocked);                         // 拒绝选中变化、删除与改名（原 ROI 编辑期使用）
    void    highlightCycle(const QStringList& lstNodes);              // 成环拒绝时红框闪一下（800 ms 后自动清）
    void    fitAll();                                                 // F 键 / 工具栏「适配」

signals:
    void modelChanged();                              // 任何写模型的动作之后（加/删/连/断/移/改名/粘贴参数/自动布局）
    void nodeSelected(const QString& strNode);        // 单选变化；空串 = 取消选中或变成了多选
    void rejected(const QString& strReason);          // 成环/重名/锁定期被拒的一句话，交给工具栏提示区显示
    // 20260926 ZJH D1-A2：把参数粘到**已应用**的节点上——那是方案里的现役节点，参数要像属性面板一样直写方案（热更新、审计），
    // 写草稿的话一应用 / 一试跑就被方案值盖掉。画布不认识方案，交宿主做（strNode 是草稿名）
    void liveParamsPasteRequested(const QString& strNode, const quartz::abi::ParamSet& params);
    void hinted(const QString& strText);              // 20260914 ZJH M1-T7b：非错误的一句话（"已复制 3 个节点"），同样交给提示区
    // 20260909 ZJH U1-d Task 3：「运行到此」——用户点了某张卡片标题条右侧的 ▶，或在它上面右键选了同名菜单项。
    // 画布只转达"用户要求跑到这个节点为止"，本地执行、结果上色、忙态判断全在宿主（FlowEditController::onRunToNode）。
    // 与 nodeSelected 的区别：这条信号**不**改变选中，用户可以一边看着 A 节点的属性一边点 B 节点的 ▶
    void runToNodeRequested(const QString& strNode);
    // 20260918 ZJH 用户 09-18「单个节点运行」：卡片上的 ▶ 现在是**只跑这一个**（上游用上一轮的结果），
    // 与 runToNodeRequested（跑到这里为止，上游全部重跑）并存——右键菜单里两项都有。
    // 为什么把 ▶ 给了单跑：调参时点得最多的就是它，而上游那几个重算子（形状匹配训练、大图卡尺）
    // 每次重跑一遍纯属白等；"从头跑一遍"是有意为之的动作，值得多点一次右键
    void runOnlyNodeRequested(const QString& strNode);
    // 20260918 ZJH 用户 09-18 节点勾选：某张卡片的勾选框被点了，请求把它设成 bEnabled
    void nodeEnableToggled(const QString& strNode, bool bEnabled);
    // 20260919 ZJH 用户 09-19：双击了某张卡片的体。宿主据此打开节点设置窗口（不带动作 = 落在「建模」页）
    void nodeSetupRequested(const QString& strNode);

protected:
    void dragEnterEvent(QDragEnterEvent* pEvent) override;  // 20261031 ZJH 工具箱拖进来时判断负载是不是工具类型
    void dragMoveEvent(QDragMoveEvent* pEvent) override;    // 20261031 ZJH 拖动经过时持续接受工具类型
    void dropEvent(QDropEvent* pEvent) override;            // 20261031 ZJH 松手：在落点加一个节点
    void wheelEvent(QWheelEvent* pEvent) override;          // 20261031 ZJH 滚轮缩放
    void keyPressEvent(QKeyEvent* pEvent) override;     // 20261031 ZJH 裸键 Delete 删选中、F 适配、Esc 放弃拉线、空格进平移
    void keyReleaseEvent(QKeyEvent* pEvent) override;   // 20260907 ZJH 简报没列，但"空格松开退出平移"必须靠它，缺了就永远回不到框选
    // 20260907 ZJH 修复轮 1（I1）：Alt-Tab、改名对话框、Task 5 的 ROI 浮层……任何东西抢走焦点，空格的
    // keyRelease 就再也不会到，m_bSpacePan 永真、dragMode 卡在 ScrollHandDrag，端口拉线被 !m_bSpacePan 挡死，
    // 用户从此连不出线。失焦时把三个瞬时手势态（空格平移、中键平移、临时连线）一次性复位
    void focusOutEvent(QFocusEvent* pEvent) override;
    void mousePressEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 按下：端口拉线、中键或空白处平移、卡片选中
    void mouseMoveEvent(QMouseEvent* pEvent) override;   // 20261031 ZJH 移动：拖临时线或平移
    void mouseReleaseEvent(QMouseEvent* pEvent) override;  // 20261031 ZJH 松手：落线、结束平移、补记拖动
    void contextMenuEvent(QContextMenuEvent* pEvent) override;  // 20261031 ZJH 右键菜单：节点、连线或空白处
    void drawBackground(QPainter* pPainter, const QRectF& rcExposed) override;  // 20261031 ZJH 画背景点阵

private slots:
    void onSelectionChanged();                                      // 场景选中集合变化：去重后转成 nodeSelected，锁定期则原地退回
    void onNodeMoved(const QString& strNode, const QPointF& ptPos);  // 卡片被拖动：同步模型坐标 + 重算相连的连线

private:
    std::function<bool(const QString&, const QString&)> m_fnRenameGuard;   // 20260925 ZJH B2：见 setRenameGuard
    std::function<QString(const QString&)> m_fnNodeLock;                   // 20261011 ZJH Q2a-T11：见 setNodeLockFn
    LinkHook m_fnLinkHook;                                                 // 20261101 ZJH F2：见 setLinkHook
    QString m_strLastLinkHint;                                             // 20261101 ZJH F2：最近一次钩子说的话
    // 20261101 ZJH F2：调一次钩子（没注入 = 什么都不做），记下并交回它说的话
    QString runLinkHook(const QStringList& lstNodes) {
        m_strLastLinkHint = m_fnLinkHook ? m_fnLinkHook(lstNodes) : QString();   // 20261101 ZJH 宿主写命令（进调用方开着的宏）
        return m_strLastLinkHint;                                               // 20261101 ZJH 交回
    }
    QString nodeLockReason(const QString& strNode) const { return m_fnNodeLock ? m_fnNodeLock(strNode) : QString(); }   // 20261011 ZJH 空 = 没锁
    NodeItem* createNodeItem(const QString& strName, const QString& strType, const QPointF& ptScene);                   // 20261031 ZJH 按名字、类型与坐标建卡片图元并挂好信号
    WireItem* createWireItem(const QString& strFrom, const QString& strTo);  // 20261031 ZJH 按两端节点名建连线图元
    // 20260907 ZJH 删一个节点的全部后果（模型 + 连线 + 图元 + 缓存）收在一处，供 Delete 键与右键菜单共用。
    // pPendingWires 非空时，被顺手删掉的连线会从这个待删集合里剔除，避免调用方随后二次 delete 同一个指针
    // 20260918 ZJH P1「连线即数据」：连线成功后把下游的「输入图键」绑到上游那条链出的图上（经命令，可撤销）
    void      bindImageInputAfterConnect(const QString& strFrom, const QString& strTo);
    // 20260926 ZJH D1-R1：断一条线，并把下游改读剩下的首前驱（它正读着这条线上游那条链的图时）——与删中间节点的回绑同一口径。
    // 不解绑的话：连错线（下游已绑到它）再删掉，应用后下游读一个不再是它上游的节点的图（执行次序不保证它先跑）
    // 20260926 ZJH D1-R2：pDoomed = 同一批里也要删的线（框选删除），改绑时不把它们当成「剩下的前驱」
    void      disconnectWithRebind(const QString& strFrom, const QString& strTo, const QSet<QPair<QString, QString>>* pDoomed = nullptr);
    // 20260927 ZJH ②：一批节点删完之后，点名还引用着它们的节点（红字提示；角标随后常驻）。同批删掉的持有者、已改绑的下游天然不在其中
    // 20260927 ZJH ② 复查 C11：键 = 引用里可能写的名字（草稿名与它的方案名），值 = 给人看的草稿名；删之前调
    // 20260927 ZJH ② 复查 R2（K4）：值是列表（草稿名与另一个节点的方案名撞名时两个都记）
    QHash<QString, QStringList> deletedRefNames(const QSet<QString>& setDraftNames) const;
    void      reportDanglingAfterDelete(const QHash<QString, QStringList>& mapDeleted);  // 20261031 ZJH 删完一批节点后点名还引用着它们的节点
    QString   nodeTypeOf(const QString& strName) const;             // 20260918 ZJH 查节点类型；不在返回空串
    bool      removeNodeInternal(const QString& strName, QSet<WireItem*>* pPendingWires);  // 20261031 ZJH 删一个节点的全部后果，节点不在画布上返回假
    void      deleteSelection();                                    // Delete 键：删掉选中的节点与连线
    void      deleteWire(WireItem* pWire);                          // 右键菜单：删掉这一条连线
    void      promptRename(const QString& strNode);                 // 双击标题 / 右键菜单：弹输入框改名
    void      copyParams(const QString& strNode);                   // 右键菜单「复制参数」
    void      pasteParams(const QString& strNode);                  // 右键菜单「粘贴参数」（仅同类型可用）
    void      startTempWire(PortItem* pFromPort, const QPointF& ptScene);  // 20261031 ZJH 从输出端口开始拖临时线
    void      finishTempWire(const QPoint& ptView);                 // 松手：命中输入端就调模型 connect，无论成败都收掉临时线
    void      cancelTempWire();                                     // 无条件收掉临时线并清空两个拖拽指针
    void      applyBriefsFromCache();                               // 用 m_mapBriefs 刷一遍全部节点与连线的运行态配色
    void      restoreLockedSelection();                             // 锁定期把选中原地退回 m_strLockedNode
    void      clearCycleHighlight();                                // 关掉上一次成环高亮并停表
    // 20260918 ZJH 用户 09-18 节点勾选：右键菜单弹出那一刻算好的"点了要切到哪个值"（当前值取反）。
    // 存成员而不是在处理分支里现算：菜单是模态的，exec() 返回时模型理论上没变，但把判据与展示的文字
    // （「停用本节点」还是「启用本节点」）锁死在同一时刻，才不会出现"菜单写着停用、点下去却启用了"
    bool      m_bMenuEnableTarget = false;
    // 20260918 ZJH P1「连线即数据」：查"谁吃图、谁出图"要用算子注册表。不持有所有权，由组合根经
    // setRegistry 注入；没注入时自动绑定整段跳过（画布照常能连线，只是不动参数）
    const vision::ToolRegistry* m_pRegistry = nullptr;
    void      restoreIdleDragMode();                                // 回到"当前该有的静止手势"：锁定期 NoDrag，其余 RubberBandDrag
    void      repaintTheme();                                       // Theme::changed：全部图元 update() + 背景重画
    PortItem* portAt(const QPoint& ptView) const;                   // 视口坐标下最上层的端口，没有返回空
    NodeItem* dropTargetNode(const QPoint& ptView) const;           // 连线松手处的落点节点（输入端口或卡片体都算）
    NodeItem* nodeUnder(QGraphicsItem* pItem) const;                // 把命中到的端口/卡片统一归到它所属的 NodeItem

    FlowCanvasModel*                     m_pModel = nullptr;        // 唯一数据源，不拥有
    QMap<QString, NodeItem*>             m_mapNodes;                // 节点名 → 卡片图元；图元所有权在场景，本表只是索引
    QVector<WireItem*>                   m_vecWires;                // 全部正式连线；所有权同样在场景
    QMap<QString, vision::NodeBrief>     m_mapBriefs;               // 最近一次 applyBriefs 的原始数据，供重建场景后原样复原配色
    WireItem*                            m_pTempWire = nullptr;     // 拖拽中的临时虚线；不在 m_vecWires 里，随手势生灭
    PortItem*                            m_pDragFromPort = nullptr;  // 临时线的起点端口（上游输出）
    bool                                 m_bSelectionLocked = false;  // 真 = ROI 编辑期，拒绝选中变化/删除/改名
    QString                              m_strLockedNode;           // 上锁那一刻的单选节点，锁定期一切选中都退回它
    QString                              m_strSelectedEmitted;      // 最近一次真正发出去的 nodeSelected 值，用来去重
    bool                                 m_bSpacePan = false;       // 空格按住中：dragMode 已切成 ScrollHandDrag
    bool                                 m_bMiddlePan = false;      // 中键拖拽平移中（自己算滚动条位移，不走 ScrollHandDrag）
    QPoint                               m_ptPanAnchor;             // 中键平移的上一个鼠标位置（视口坐标）
    // 20260922 ZJH 空白处左键平移中（用户 09-22：「在空白的地方长按鼠标左键不能拖动画布」）。
    // 记一位，好在松手时只还原**我们自己切过**的那次 dragMode，不去动空格平移/锁定态设的那一份
    bool                                 m_bLeftPan = false;
    bool                                 m_bNodeMovePending = false;  // 本次按下期间发生过卡片位移 → 松手时补一次 modelChanged
    // 20260928 ZJH ⑤b P3e（设计修订 v2 R12）：逐个检测区的外框——一个区一个，框住区内节点的卡片（只作辅助，体检错误时红虚线）。
    // 图元归场景所有：rebuildScene 清场景之前先清这张表（同 m_mapNodes 的约定，否则 clear() 删过的图元会被再删一次）
    struct RegionFrame {
        InstanceFrameItem* pItem = nullptr;   // 外框图元
        QStringList        lstMembers;         // 框住哪些节点
    };
    QVector<RegionFrame>                 m_vecRegionFrames;  // 20261031 ZJH 全部逐个检测区外框
    void refreshRegionFrames(const vision::Flow& flowEff);   // 按有效流程重算区：卡片角色 + 外框（refreshNodeBadges 调）
    void layoutRegionFrames();                                // 外框跟着区内卡片的位置重摆（拖动时每像素一次，只算包围盒）
    QHash<QString, QPointF>              m_mapMoveStart;            // 20260914 ZJH M1-T7：本次按下期间每个动过的节点的起点坐标；松手时按它记 MoveNodeCommand
    QStringList                          m_lstCycleShown;           // 当前正在闪红框的节点名，供定时器到点后精确复原
    QTimer*                              m_pCycleTimer = nullptr;   // 成环高亮的单次定时器，父对象是 this
    abi::ParamSet                        m_copiedParams;            // 「复制参数」的剪贴内容（画布内私有，不进系统剪贴板）
    QString                              m_strCopiedType;           // 剪贴内容来自哪个算子类型：只准粘到同类型节点上
    bool                                 m_bHasCopied = false;      // 是否复制过：空 ParamSet 也是合法内容，不能用"空"当哨兵
};

}
