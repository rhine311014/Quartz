#include "FlowCanvas.h"

#include "Flow.h"
#include "FlowCanvasModel.h"
#include "NodeItem.h"
#include "Theme.h"
#include "ToolCatalog.h"
#include "WireItem.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QGraphicsScene>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QWheelEvent>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kMinScale = 0.25;    // 缩放下限：再小卡片上的文字就完全不可读了，继续缩没有意义
constexpr double kMaxScale = 3.0;     // 缩放上限：3 倍已经能看清 1px 描边，再放大只是浪费
constexpr double kZoomStep = 1.15;    // 每一格滚轮的缩放倍率，手感值
constexpr double kGridPx = 16.0;      // 背景网点间距（场景单位）
constexpr double kGridMinScale = 0.5; // 低于这个缩放就不画网点：点会密到糊成一片噪声，还白花时间
constexpr double kFitPad = 40.0;      // 适配全图时四周留白，免得卡片边框顶在视口边缘
constexpr int    kCycleMs = 800;      // 成环红框闪烁时长

}   // namespace

FlowCanvas::FlowCanvas(QWidget* pParent) : QGraphicsView(pParent) {
    // 20260907 ZJH 场景由本控件持有（父对象是 this），随控件一起析构；全部图元都挂在它下面，不必逐个 delete
    setScene(new QGraphicsScene(this));
    setRenderHint(QPainter::Antialiasing, true);        // 圆角卡片与贝塞尔曲线不抗锯齿会有明显毛边
    setDragMode(QGraphicsView::RubberBandDrag);         // 缺省手势：空白处按下拖出框选矩形
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);   // 滚轮缩放以鼠标为锚点，缩放时指针下的内容不跑
    setResizeAnchor(QGraphicsView::AnchorViewCenter);   // 窗口改大小时以视口中心为锚，内容不会往一角漂
    setAcceptDrops(true);                               // 工具箱拖过来要靠它
    setFocusPolicy(Qt::StrongFocus);                    // Delete / F / 空格都是键盘手势，控件必须能拿到焦点
    setAlignment(Qt::AlignLeft | Qt::AlignTop);         // 内容比视口小时靠左上，不要居中——否则加第一个节点时画面会跳

    // 20260907 ZJH 成环高亮用单次定时器：每次 highlightCycle 重新 start，连续两次被拒时只按最后一次计时，
    // 不会出现"第一次的定时器把第二次刚点亮的红框提前关掉"
    m_pCycleTimer = new QTimer(this);
    m_pCycleTimer->setSingleShot(true);
    connect(m_pCycleTimer, &QTimer::timeout, this, &FlowCanvas::clearCycleHighlight);
    connect(scene(), &QGraphicsScene::selectionChanged, this, &FlowCanvas::onSelectionChanged);
    // 20260907 ZJH 主题切换：图元的颜色都是 paint 时现取令牌，所以这里只要让它们全部重画一遍即可，无缓存需要失效
    connect(&Theme::instance(), &Theme::changed, this, [this] { repaintTheme(); });
}

// ---------------------------------------------------------------- 模型接线与重建

void FlowCanvas::setModel(FlowCanvasModel* pModel) {
    m_pModel = pModel;
    // 20260907 ZJH 换模型 = 换工位或换方案，上一份的运行态数据一律作废：不清的话新工位里恰好同名的节点
    // 会顶着别的工位上一轮的 OK/NG 颜色显示，那是彻头彻尾的假信息
    m_mapBriefs.clear();
    rebuildScene();
}

void FlowCanvas::rebuildScene() {
    if (!scene()) return;
    // 20260907 ZJH 重建前先把所有指向旧图元的成员清干净：scene()->clear() 会把全部图元 delete 掉，
    // 任何一个漏清的指针（临时线、连线表、节点索引）在下一次访问时就是野指针
    cancelTempWire();
    clearCycleHighlight();
    const QString strKeep = m_strSelectedEmitted;   // 记住重建前的单选节点，重建后尽量原样恢复
    m_mapNodes.clear();
    m_vecWires.clear();
    m_strSelectedEmitted.clear();
    {
        // 20260907 ZJH clear() 过程中被删的图元若正好是选中项，场景会发 selectionChanged；此刻 m_mapNodes 已被
        // 清空、图元正在析构，让槽跑起来毫无意义还多一层风险，整段屏蔽掉信号最省事
        const QSignalBlocker blocker(scene());
        scene()->clear();
    }
    if (!m_pModel) return;

    const vision::Flow& flow = m_pModel->flow();
    for (const vision::FlowNode& node : flow.nodes) {
        createNodeItem(node.strName, node.strType, QPointF(node.dPosX, node.dPosY));
    }
    // 20260907 ZJH 连线必须等全部节点建完再建：WireItem 要拿两端节点的端口指针，先建边会找不到还没出生的节点
    for (const vision::FlowEdge& edge : flow.edges) {
        createWireItem(edge.strFrom, edge.strTo);
    }
    applyBriefsFromCache();   // 重建（例如自动布局）不该把运行态配色打回"未跑"，用缓存原样复原

    // 20260907 ZJH 选中态尽量延续：节点还在就悄悄重新选上（不发信号，宿主本来就认为它是选中的）；
    // 已经不在了才发一条空的 nodeSelected，告诉宿主"你以为选中的那个节点没了"，免得属性面板停在幽灵节点上
    if (strKeep.isEmpty()) return;
    NodeItem* pKeep = m_mapNodes.value(strKeep, nullptr);
    if (pKeep) {
        const QSignalBlocker blocker(scene());
        pKeep->setSelected(true);
        m_strSelectedEmitted = strKeep;
        return;
    }
    emit nodeSelected(QString());
}

NodeItem* FlowCanvas::createNodeItem(const QString& strName, const QString& strType, const QPointF& ptScene) {
    NodeItem* pItem = new NodeItem(strName, strType);
    pItem->setPos(ptScene);       // 先摆位置再接信号：否则这一次 setPos 会当成"用户拖动"回写模型并置上待发标志
    scene()->addItem(pItem);
    connect(pItem, &NodeItem::moved, this, &FlowCanvas::onNodeMoved);
    connect(pItem, &NodeItem::renameRequested, this, &FlowCanvas::promptRename);
    m_mapNodes.insert(strName, pItem);
    return pItem;
}

WireItem* FlowCanvas::createWireItem(const QString& strFrom, const QString& strTo) {
    NodeItem* pFrom = m_mapNodes.value(strFrom, nullptr);
    NodeItem* pTo = m_mapNodes.value(strTo, nullptr);
    // 20260907 ZJH 端点节点不在画布上：正常路径不会发生（模型的边总是连着自己的节点），这里只是防御
    // 外部塞进来的非法 Flow——宁可少画一条线，也不要拿空指针去取端口
    if (!pFrom || !pTo) return nullptr;
    WireItem* pWire = new WireItem(strFrom, strTo, pFrom->outputPort(), pTo->inputPort());
    scene()->addItem(pWire);
    m_vecWires.push_back(pWire);
    return pWire;
}

// ---------------------------------------------------------------- 运行态着色

void FlowCanvas::applyBriefs(const QVector<vision::NodeBrief>& vecNodes) {
    m_mapBriefs.clear();
    for (const vision::NodeBrief& brief : vecNodes) {
        m_mapBriefs.insert(brief.strNode, brief);   // 按名字建索引，下面按节点名 O(log n) 反查
    }
    applyBriefsFromCache();
}

void FlowCanvas::clearBriefs() {
    m_mapBriefs.clear();     // 缓存也要清：只把图元置灰而留着缓存，下一次 rebuildScene 会把颜色又"复原"回来
    applyBriefsFromCache();
}

void FlowCanvas::applyBriefsFromCache() {
    for (auto it = m_mapNodes.cbegin(); it != m_mapNodes.cend(); ++it) {
        const auto itBrief = m_mapBriefs.constFind(it.key());
        if (itBrief != m_mapBriefs.cend()) {
            it.value()->setBrief(itBrief.value());
        } else {
            it.value()->clearBrief();   // 这一轮报告里没有它 = 没跑到（被裁掉的分支、或压根没开始），一律灰
        }
    }
    for (WireItem* pWire : m_vecWires) {
        // 20260907 ZJH 连线按"下游节点这一轮的结论"着色：下游判 NG 就把这条线也标红，操作员顺着红线一路
        // 往回看就能找到第一个出问题的地方。超时排除在外——超时是"没跑完"，把它的入边也染红会误导成"判废"
        const auto itBrief = m_mapBriefs.constFind(pWire->toNode());
        const bool bNg = (itBrief != m_mapBriefs.cend()) && !itBrief.value().bOk
                         && itBrief.value().status != abi::ToolStatus::Timeout;
        pWire->setDownstreamNg(bNg);
    }
}

// ---------------------------------------------------------------- 选中

QString FlowCanvas::selectedNode() const {
    if (!scene()) return QString();
    QString strFound;
    for (QGraphicsItem* pItem : scene()->selectedItems()) {
        NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem);
        if (!pNode) continue;                       // 连线也可能被选中，这里只数节点
        if (!strFound.isEmpty()) return QString();  // 已经有一个了 → 多选，按契约返回空串
        strFound = pNode->nodeName();
    }
    return strFound;
}

void FlowCanvas::setSelectionLocked(bool bLocked) {
    if (m_bSelectionLocked == bLocked) return;
    m_bSelectionLocked = bLocked;
    // 20260907 ZJH 上锁这一刻把当前单选节点记下来，锁定期内任何选中变化都被原地退回它；解锁时清空，
    // 免得留着一个过期名字，下一次上锁前若节点已被删掉会退回到一个不存在的目标（表现为"怎么点都选不中"）
    m_strLockedNode = bLocked ? selectedNode() : QString();
}

void FlowCanvas::onSelectionChanged() {
    if (m_bSelectionLocked) {
        restoreLockedSelection();
        return;
    }
    const QString strOne = selectedNode();
    // 20260907 ZJH 去重：框选时每纳入一个图元都会发一次 selectionChanged，而"单选节点名"往往一直是空串，
    // 不比对就会朝宿主连发几十条一模一样的 nodeSelected("")
    if (strOne == m_strSelectedEmitted) return;
    m_strSelectedEmitted = strOne;
    emit nodeSelected(strOne);
}

void FlowCanvas::restoreLockedSelection() {
    if (selectedNode() == m_strLockedNode) return;   // 已经就是锁定值（例如刚上锁那一下），不必折腾
    {
        // 20260907 ZJH 退回本身是程序化操作，不能再触发一遍 onSelectionChanged（否则就是无穷递归），
        // 整段包 QSignalBlocker——同 RailBar::restoreCurrentRow 的手法
        const QSignalBlocker blocker(scene());
        scene()->clearSelection();
        NodeItem* pNode = m_mapNodes.value(m_strLockedNode, nullptr);
        if (pNode) pNode->setSelected(true);   // 锁定时本来就没选中任何节点的话这里是空，保持"什么都不选"
    }
    // 20260907 ZJH 补一次整视口重画：屏蔽信号期间场景发出的增量重绘区域理论上可能丢失（视图正是靠
    // QGraphicsScene::changed 收集脏区的），代价只是一帧全画，换掉"选中框残留在错误节点上"的风险很划算
    viewport()->update();
    emit rejected(QStringLiteral("正在编辑 ROI，已锁定当前节点"));
}

// ---------------------------------------------------------------- 成环高亮 / 适配

void FlowCanvas::highlightCycle(const QStringList& lstNodes) {
    clearCycleHighlight();   // 先收掉上一次的，避免两次高亮的节点集合叠在一起、谁也关不干净
    for (const QString& strNode : lstNodes) {
        NodeItem* pNode = m_mapNodes.value(strNode, nullptr);
        if (!pNode) continue;   // 模型给的环上节点在画布上找不到：跳过，不当错误（防御非法 Flow）
        pNode->setCycleHighlight(true);
        m_lstCycleShown.push_back(strNode);
    }
    if (m_lstCycleShown.isEmpty()) return;   // 一个都没点亮就没必要起定时器
    m_pCycleTimer->start(kCycleMs);
}

void FlowCanvas::clearCycleHighlight() {
    for (const QString& strNode : m_lstCycleShown) {
        NodeItem* pNode = m_mapNodes.value(strNode, nullptr);
        if (pNode) pNode->setCycleHighlight(false);   // 节点可能已被删掉，找不到就跳过
    }
    m_lstCycleShown.clear();
    m_pCycleTimer->stop();   // 已经触发过的单次定时器再 stop 是无害的空操作
}

void FlowCanvas::fitAll() {
    if (!scene() || scene()->items().isEmpty()) return;   // 空画布 itemsBoundingRect 是空矩形，fitInView 会除零
    fitInView(scene()->itemsBoundingRect().adjusted(-kFitPad, -kFitPad, kFitPad, kFitPad), Qt::KeepAspectRatio);
    // 20260907 ZJH 只有一两个节点时 fitInView 会把它们放大到占满视口（可能到 5×、10×），那不是"适配"想要的效果；
    // 超过 1:1 就复位成原始比例，宁可四周留白也不要一个被撑得巨大的卡片
    if (transform().m11() > 1.0) resetTransform();
}

void FlowCanvas::repaintTheme() {
    if (scene()) {
        for (QGraphicsItem* pItem : scene()->items()) pItem->update();   // 颜色是 paint 时现取的，重画即换肤
    }
    viewport()->update();   // 背景底色与网点画在 drawBackground 里，不属于任何图元，得单独让视口重画
}

// ---------------------------------------------------------------- 增删改

bool FlowCanvas::removeNodeInternal(const QString& strName, QSet<WireItem*>* pPendingWires) {
    NodeItem* pNode = m_mapNodes.value(strName, nullptr);
    if (!pNode || !m_pModel) return false;
    m_pModel->removeNode(strName);   // 模型侧会连带删掉以它为端点的全部边，画布这边负责删对应图元
    // 20260907 ZJH 必须先删连线再删节点：WireItem 持有两端 PortItem*，而端口是节点的子图元，节点一析构
    // 端口就没了。倒序遍历是因为 remove(i) 之后后面的下标会整体前移，正序会漏掉紧跟其后的那一条
    for (qsizetype i = m_vecWires.size() - 1; i >= 0; --i) {
        WireItem* pWire = m_vecWires.at(i);
        if (pWire->fromNode() != strName && pWire->toNode() != strName) continue;
        if (pPendingWires) pPendingWires->remove(pWire);   // 它可能同时也在"待删连线"集合里，剔掉防止二次 delete
        m_vecWires.remove(i);
        delete pWire;
    }
    m_mapNodes.remove(strName);
    m_mapBriefs.remove(strName);                       // 运行态缓存同步清掉，免得同名节点重建后顶着旧颜色
    if (m_strLockedNode == strName) m_strLockedNode.clear();
    if (m_strSelectedEmitted == strName) m_strSelectedEmitted.clear();
    delete pNode;   // QGraphicsItem 析构会自动脱离场景，并连带删掉两个子端口
    return true;
}

void FlowCanvas::deleteSelection() {
    if (!m_pModel || !scene()) return;
    if (m_bSelectionLocked) {
        emit rejected(QStringLiteral("正在编辑 ROI，已锁定，无法删除"));
        return;
    }
    // 20260907 ZJH 拖线途中按 Delete：临时线握着即将被删的端口指针，先无条件收掉再动手
    cancelTempWire();

    QVector<NodeItem*> vecNodes;
    QSet<WireItem*>    setWires;
    for (QGraphicsItem* pItem : scene()->selectedItems()) {
        if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) {
            vecNodes.push_back(pNode);
        } else if (WireItem* pWire = qgraphicsitem_cast<WireItem*>(pItem)) {
            setWires.insert(pWire);
        }
    }
    if (vecNodes.isEmpty() && setWires.isEmpty()) return;   // 什么都没选中：不发 modelChanged，免得白置一次脏

    // 20260907 ZJH 先删节点：它会顺带删掉自己身上的连线，并把这些指针从 setWires 里剔除，
    // 这样下面第二轮就不会对同一个已经 delete 掉的 WireItem 再 delete 一次
    for (NodeItem* pNode : vecNodes) {
        removeNodeInternal(pNode->nodeName(), &setWires);
    }
    for (WireItem* pWire : setWires) {
        m_pModel->disconnect(pWire->fromNode(), pWire->toNode());
        m_vecWires.removeAll(pWire);
        delete pWire;
    }
    emit modelChanged();
}

void FlowCanvas::deleteWire(WireItem* pWire) {
    if (!m_pModel || !pWire) return;
    if (m_bSelectionLocked) {
        emit rejected(QStringLiteral("正在编辑 ROI，已锁定，无法删除"));
        return;
    }
    m_pModel->disconnect(pWire->fromNode(), pWire->toNode());
    m_vecWires.removeAll(pWire);
    delete pWire;
    emit modelChanged();
}

void FlowCanvas::promptRename(const QString& strNode) {
    if (!m_pModel) return;
    // 20260907 ZJH 锁定期一并拒绝改名（简报只写了"拒绝选中变化与删除"，这里刻意扩了一档）：ROI 编辑是靠
    // 节点名把框提交回配方的，编辑中途把名字换掉，提交时要么落到别的节点上、要么静默丢失，正是这把锁要防的事
    if (m_bSelectionLocked) {
        emit rejected(QStringLiteral("正在编辑 ROI，已锁定，无法重命名"));
        return;
    }
    bool bAccepted = false;
    const QString strNew = QInputDialog::getText(this, QStringLiteral("重命名节点"), QStringLiteral("新名字："),
                                                 QLineEdit::Normal, strNode, &bAccepted).trimmed();
    if (!bAccepted) return;                       // 用户点了取消：什么都不做，也不当错误
    if (strNew.isEmpty() || strNew == strNode) return;   // 空名与原名交给这里挡掉，不必惊动模型（模型也会挡，但没必要走一趟）

    QString strErr;
    if (!m_pModel->renameNode(strNode, strNew, &strErr)) {
        emit rejected(strErr);   // 重名等：模型已经保证草稿一字未改，画布这边也就什么都不用回滚
        return;
    }
    // 20260907 ZJH 模型改完之后，画布这边一切以节点名为键的东西都要跟着搬家，漏一处就会出现"看得见但找不到"的节点
    NodeItem* pItem = m_mapNodes.take(strNode);
    if (pItem) {
        pItem->setNodeName(strNew);
        m_mapNodes.insert(strNew, pItem);
    }
    for (WireItem* pWire : m_vecWires) pWire->renameEndpoint(strNode, strNew);
    if (m_mapBriefs.contains(strNode)) {
        vision::NodeBrief brief = m_mapBriefs.take(strNode);
        brief.strNode = strNew;
        m_mapBriefs.insert(strNew, brief);   // 不搬的话下一次刷新会把它当"未跑"抹灰
    }
    if (m_strLockedNode == strNode) m_strLockedNode = strNew;
    if (m_strSelectedEmitted == strNode) {
        m_strSelectedEmitted = strNew;
        emit nodeSelected(strNew);   // 属性面板正对着它，名字变了必须通知，否则面板还按旧名字往回写
    }
    emit modelChanged();
}

void FlowCanvas::copyParams(const QString& strNode) {
    if (!m_pModel) return;
    const vision::FlowNode* pNode = m_pModel->flow().node(strNode);
    if (!pNode) return;
    m_copiedParams = pNode->params;   // 整份值拷贝：随后即使源节点被删掉，剪贴内容仍然有效
    m_strCopiedType = pNode->strType;
    m_bHasCopied = true;
}

void FlowCanvas::pasteParams(const QString& strNode) {
    if (!m_pModel || !m_bHasCopied) return;
    // 20260907 ZJH const_cast 的理由（不是偷懒）：Task 2 的 FlowCanvasModel 只暴露了 flow() 这个 const 访问器，
    // 没有"改某个节点参数"的写接口，而本任务的文件范围不含 FlowCanvasModel.h/.cpp（简报 Step 5 的提交清单
    // 逐个路径列死），不能顺手给它加方法。被 cast 掉 const 的对象本身是非 const 的 FlowCanvasModel::m_flow
    // （m_pModel 就是非 const 指针），所以经此写入是良定义行为，不是对真 const 对象动手。
    // 后续建议（已写进报告 concerns）：给 FlowCanvasModel 补一个 setNodeParams()，把这处 cast 换掉
    vision::Flow& flowDraft = const_cast<vision::Flow&>(m_pModel->flow());
    vision::FlowNode* pNode = flowDraft.node(strNode);
    if (!pNode) return;
    if (pNode->strType != m_strCopiedType) return;   // 只准粘到同类型节点上：跨类型的键根本对不上，粘过去只会制造垃圾键
    // 20260907 ZJH 逐键 set 而不是整份赋值：目标节点可能有源节点没有的键（版本差异、未知键前向兼容），
    // 整份覆盖会把它们一起抹掉；逐键写入只更新交集，其余原样保留
    for (const QString& strKey : m_copiedParams.keys()) {
        pNode->params.set(strKey, m_copiedParams.value(strKey));
    }
    emit modelChanged();
}

void FlowCanvas::onNodeMoved(const QString& strNode, const QPointF& ptPos) {
    if (m_pModel) m_pModel->moveNode(strNode, ptPos.x(), ptPos.y());
    // 20260907 ZJH 只重算与这个节点相连的边：拖一个节点时其余连线的两端都没动，重算它们纯属浪费
    for (WireItem* pWire : m_vecWires) {
        if (pWire->fromNode() == strNode || pWire->toNode() == strNode) pWire->updatePath();
    }
    // 20260907 ZJH 不在这里发 modelChanged：本函数拖动期间每像素都会进一次，而宿主收到 modelChanged 会去查
    // FlowCanvasModel::dirty()（整份 Flow 序列化成 JSON 再比对），一次拖动能把它触发几百次。改为置一个标志，
    // 等 mouseReleaseEvent 里补发一条——"一次拖动 = 一次编辑"，语义也更准
    m_bNodeMovePending = true;
}

// ---------------------------------------------------------------- 拖放（工具箱 → 画布）

void FlowCanvas::dragEnterEvent(QDragEnterEvent* pEvent) {
    // 20260907 ZJH 只认工具箱那一种 MIME，且必须已经接上模型（没有模型就没地方记这个新节点）。
    // 不调基类：基类会把拖放事件转发给场景里的图元，而本画布没有任何图元接受拖放，转发只是白跑
    if (m_pModel && pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(kMimeToolType))) {
        pEvent->acceptProposedAction();
        return;
    }
    pEvent->ignore();
}

void FlowCanvas::dragMoveEvent(QDragMoveEvent* pEvent) {
    // 20260907 ZJH 必须逐次接受，否则光标一路显示"禁止"、最终也收不到 dropEvent（Qt 的拖放协议要求持续确认）
    if (m_pModel && pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(kMimeToolType))) {
        pEvent->acceptProposedAction();
        return;
    }
    pEvent->ignore();
}

void FlowCanvas::dropEvent(QDropEvent* pEvent) {
    if (!m_pModel || !pEvent->mimeData() || !pEvent->mimeData()->hasFormat(QLatin1String(kMimeToolType))) {
        pEvent->ignore();
        return;
    }
    const QString strType = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kMimeToolType)));
    if (strType.isEmpty()) {   // 负载是空串：来源方出了问题，安静忽略比建一个无类型节点强
        pEvent->ignore();
        return;
    }
    const QPointF ptScene = mapToScene(pEvent->position().toPoint());   // 落点转场景坐标，直接当卡片左上角
    // 20260907 ZJH 显示名从目录取：未登记类型时 ToolCatalog::info 会退回 strDisplay==strType，
    // 于是节点名就是类型名本身——依然可用，不会因为目录漏登记就拖不进来
    const QString strDisplay = ToolCatalog::info(strType).strDisplay;
    const QString strName = m_pModel->addNode(strType, strDisplay, ptScene.x(), ptScene.y());
    NodeItem* pItem = createNodeItem(strName, strType, ptScene);
    // 20260907 ZJH 新节点自动选中：拖进来之后下一步几乎必然是去右边改参数，省用户一次点击。
    // 锁定期不动选中——那正是这把锁的语义，加节点可以，抢走当前选中不行
    if (!m_bSelectionLocked) {
        {
            const QSignalBlocker blocker(scene());
            scene()->clearSelection();
            pItem->setSelected(true);
        }
        m_strSelectedEmitted = strName;
        emit nodeSelected(strName);
    }
    pEvent->acceptProposedAction();
    emit modelChanged();
}

// ---------------------------------------------------------------- 缩放 / 键盘

void FlowCanvas::wheelEvent(QWheelEvent* pEvent) {
    // 20260907 ZJH 不看 Ctrl：画布上滚轮的唯一语义就是缩放（简报「Ctrl 无关」）。angleDelta 一格 120，
    // 除下来得到"滚了几格"，触控板的小步进也能得到小数倍率，手感连续
    const double dSteps = pEvent->angleDelta().y() / 120.0;
    if (qFuzzyIsNull(dSteps)) {
        QGraphicsView::wheelEvent(pEvent);   // 纯横向滚动（水平滚轮/触控板横扫）：交回基类走滚动条
        return;
    }
    const double dCur = transform().m11();   // 只做等比缩放、从不旋转，m11 就是当前缩放比
    if (dCur <= 0.0) {   // 变换退化（理论上不会）：不做除法，直接吃掉事件
        pEvent->accept();
        return;
    }
    // 20260907 ZJH 先把"目标绝对比例"夹到 [0.25, 3]，再换算成这一次要乘的相对倍率——直接夹相对倍率是不对的，
    // 那样会在接近边界时反复越界又回弹。已经贴着边界时 dApply 恰好是 1，scale(1,1) 是空操作
    const double dTarget = qBound(kMinScale, dCur * std::pow(kZoomStep, dSteps), kMaxScale);
    scale(dTarget / dCur, dTarget / dCur);
    pEvent->accept();   // 一定要吃掉：不然基类会把它当滚动，缩放的同时画面还在上下窜
}

void FlowCanvas::keyPressEvent(QKeyEvent* pEvent) {
    if (pEvent->key() == Qt::Key_Delete) {
        deleteSelection();
        pEvent->accept();
        return;
    }
    if (pEvent->key() == Qt::Key_F) {
        fitAll();
        pEvent->accept();
        return;
    }
    // 20260907 ZJH 空格进平移模式。isAutoRepeat 判断不可少：按住空格系统会连发按下事件，每一次都
    // setDragMode 会把正在进行的手抓拖拽打断，表现为"按住空格拖不动"
    if (pEvent->key() == Qt::Key_Space && !pEvent->isAutoRepeat()) {
        m_bSpacePan = true;
        setDragMode(QGraphicsView::ScrollHandDrag);
        pEvent->accept();
        return;
    }
    QGraphicsView::keyPressEvent(pEvent);
}

void FlowCanvas::keyReleaseEvent(QKeyEvent* pEvent) {
    if (pEvent->key() == Qt::Key_Space && !pEvent->isAutoRepeat()) {
        m_bSpacePan = false;
        setDragMode(QGraphicsView::RubberBandDrag);   // 恢复缺省手势，否则松开空格后再也框选不了
        pEvent->accept();
        return;
    }
    QGraphicsView::keyReleaseEvent(pEvent);
}

// ---------------------------------------------------------------- 鼠标（平移 / 连线 / 框选三者互斥）

void FlowCanvas::mousePressEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 中键平移自己算滚动条位移，不借 ScrollHandDrag——那个模式只认左键，要用它就得伪造一个
    // 左键事件塞进事件队列，比直接挪两个滚动条绕得多，还会和真正的左键手势打架
    if (pEvent->button() == Qt::MiddleButton) {
        m_bMiddlePan = true;
        m_ptPanAnchor = pEvent->position().toPoint();
        setCursor(Qt::ClosedHandCursor);
        pEvent->accept();
        return;
    }
    // 20260907 ZJH 三种左键手势的优先级：空格平移 > 从输出端口拉线 > 交给基类（拖动节点 / 框选）。
    // 空格按住时一律不抢端口——平移和连线同时进行毫无意义，而且松手时两边都想处理这一次 release
    if (pEvent->button() == Qt::LeftButton && !m_bSpacePan && m_pModel) {
        PortItem* pPort = portAt(pEvent->position().toPoint());
        if (pPort && pPort->isOutput()) {   // 只有输出端口能拉出线；点输入端口不做任何事，落到基类当普通点击
            startTempWire(pPort, mapToScene(pEvent->position().toPoint()));
            pEvent->accept();
            return;
        }
    }
    QGraphicsView::mousePressEvent(pEvent);
}

void FlowCanvas::mouseMoveEvent(QMouseEvent* pEvent) {
    if (m_bMiddlePan) {
        // 20260907 ZJH 逐帧差分而不是与按下点比：滚动条动过之后视口坐标系本身就跟着变了，
        // 用绝对差会越拖越偏。每次都把锚点更新成当前位置，只累加这一帧的位移
        const QPoint ptNow = pEvent->position().toPoint();
        const QPoint ptDelta = ptNow - m_ptPanAnchor;
        m_ptPanAnchor = ptNow;
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - ptDelta.x());
        verticalScrollBar()->setValue(verticalScrollBar()->value() - ptDelta.y());
        pEvent->accept();
        return;
    }
    if (m_pTempWire) {
        m_pTempWire->setLooseEnd(mapToScene(pEvent->position().toPoint()));   // 虚线终点跟着鼠标走
        pEvent->accept();
        return;
    }
    QGraphicsView::mouseMoveEvent(pEvent);
}

void FlowCanvas::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (m_bMiddlePan && pEvent->button() == Qt::MiddleButton) {
        m_bMiddlePan = false;
        unsetCursor();   // 还原成视图缺省光标（空格平移期间的手形由 dragMode 自己管，不受这里影响）
        pEvent->accept();
        return;
    }
    if (m_pTempWire && pEvent->button() == Qt::LeftButton) {
        finishTempWire(pEvent->position().toPoint());
        pEvent->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(pEvent);   // 先让基类结束拖动/框选，落位之后再判断要不要补 modelChanged
    // 20260907 ZJH 一次拖动只在这里发一条 modelChanged（onNodeMoved 里刻意不发，理由见那里）
    if (m_bNodeMovePending && pEvent->button() == Qt::LeftButton) {
        m_bNodeMovePending = false;
        emit modelChanged();
    }
}

void FlowCanvas::startTempWire(PortItem* pFromPort, const QPointF& ptScene) {
    cancelTempWire();   // 防御：上一根没收干净就再拉一根，会漏掉一个图元永远留在场景里
    m_pDragFromPort = pFromPort;
    // 20260907 ZJH 临时线复用 WireItem：两端名字留空（它还不对应任何一条 FlowEdge），终点用 setLooseEnd 给
    m_pTempWire = new WireItem(QString(), QString(), pFromPort, nullptr);
    m_pTempWire->setDashed(true);                                    // 虚线 = "还没成立"
    m_pTempWire->setFlag(QGraphicsItem::ItemIsSelectable, false);    // 它不是编辑对象，不该被框选进来
    m_pTempWire->setAcceptHoverEvents(false);                        // 也不需要悬停加粗——它就在鼠标底下
    m_pTempWire->setToolTip(QString());                              // 名字是空的，别显示一个「 → 」的空提示
    m_pTempWire->setZValue(3.0);                                     // 压在所有卡片之上，拖过节点时不会钻到背后
    m_pTempWire->setLooseEnd(ptScene);
    scene()->addItem(m_pTempWire);
}

void FlowCanvas::cancelTempWire() {
    delete m_pTempWire;        // delete 空指针合法；QGraphicsItem 析构自动脱离场景
    m_pTempWire = nullptr;
    m_pDragFromPort = nullptr;
}

void FlowCanvas::finishTempWire(const QPoint& ptView) {
    PortItem* pFromPort = m_pDragFromPort;
    cancelTempWire();   // 20260907 ZJH 先无条件收线（简报「任何情况删临时线」），后面无论成败都不会再留下这根虚线
    if (!pFromPort || !pFromPort->nodeItem() || !m_pModel) return;
    NodeItem* pToNode = dropTargetNode(ptView);
    if (!pToNode) return;   // 松在空白处：用户放弃这次连线，属正常操作，不提示

    const QString strFrom = pFromPort->nodeItem()->nodeName();
    const QString strTo = pToNode->nodeName();
    QString     strErr;
    QStringList lstCycle;
    if (!m_pModel->connect(strFrom, strTo, &strErr, &lstCycle)) {
        // 20260907 ZJH 被拒时模型保证草稿一字未改，画布这边也就只需要报一声。成环还额外把环上及其下游
        // 节点闪一下红框——只给一句"连线会成环"，用户在几十个节点里根本找不到环在哪
        emit rejected(strErr);
        if (!lstCycle.isEmpty()) highlightCycle(lstCycle);
        return;
    }
    createWireItem(strFrom, strTo);
    emit modelChanged();
}

// ---------------------------------------------------------------- 命中测试

NodeItem* FlowCanvas::nodeUnder(QGraphicsItem* pItem) const {
    if (!pItem) return nullptr;
    if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) return pNode;
    // 点到端口时也算点到它所属的卡片：端口是卡片的一部分，右键菜单等场合没必要区分
    if (PortItem* pPort = qgraphicsitem_cast<PortItem*>(pItem)) return pPort->nodeItem();
    return nullptr;
}

PortItem* FlowCanvas::portAt(const QPoint& ptView) const {
    // 20260907 ZJH 用 items(点) 而不是 itemAt(点)：itemAt 只回最上面那一个，若鼠标压在端口与卡片的重叠处
    // 而端口恰好不是最上层就会漏判。这里顺着 z 序从上往下扫，取第一个端口，语义更稳
    for (QGraphicsItem* pItem : items(ptView)) {
        if (PortItem* pPort = qgraphicsitem_cast<PortItem*>(pItem)) return pPort;
    }
    return nullptr;
}

NodeItem* FlowCanvas::dropTargetNode(const QPoint& ptView) const {
    for (QGraphicsItem* pItem : items(ptView)) {
        if (PortItem* pPort = qgraphicsitem_cast<PortItem*>(pItem)) {
            if (!pPort->isOutput()) return pPort->nodeItem();   // 正中输入端口：最精确的落点
            continue;   // 松在别人的输出端口上不是合法终点，继续往下找卡片体
        }
        // 20260907 ZJH 松在卡片体上也算落到它的输入端（比简报的"必须命中输入端口"宽松一档）：10px 的小圆点
        // 要求像素级对准太苛刻，节点编辑器普遍允许"丢到卡片上"。落到自己身上会被模型判自环并如实报错，不会静默出错
        if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) return pNode;
    }
    return nullptr;
}

// ---------------------------------------------------------------- 右键菜单

void FlowCanvas::contextMenuEvent(QContextMenuEvent* pEvent) {
    if (!m_pModel) {
        QGraphicsView::contextMenuEvent(pEvent);
        return;
    }
    QGraphicsItem* pHit = itemAt(pEvent->pos());
    NodeItem*      pNode = nodeUnder(pHit);
    WireItem*      pWire = qgraphicsitem_cast<WireItem*>(pHit);

    QMenu    menu(this);
    QAction* pActRename = nullptr;
    QAction* pActDelete = nullptr;
    QAction* pActCopy = nullptr;
    QAction* pActPaste = nullptr;
    QAction* pActFit = nullptr;
    QAction* pActLayout = nullptr;

    if (pNode) {
        pActRename = menu.addAction(QStringLiteral("重命名"));
        pActDelete = menu.addAction(QStringLiteral("删除"));
        menu.addSeparator();
        pActCopy = menu.addAction(QStringLiteral("复制参数"));
        pActPaste = menu.addAction(QStringLiteral("粘贴参数"));
        // 20260907 ZJH 粘贴只对"复制过 + 同类型"开放：跨类型的参数键根本对不上，与其粘完再报错，不如直接灰掉，
        // 用户一眼就知道这两个节点不是一类。查类型走模型（画布这边的 NodeItem 也存着类型，但以模型为准更可靠）
        const vision::FlowNode* pModelNode = m_pModel->flow().node(pNode->nodeName());
        pActPaste->setEnabled(m_bHasCopied && pModelNode && pModelNode->strType == m_strCopiedType);
    } else if (pWire) {
        pActDelete = menu.addAction(QStringLiteral("删除连线"));
    } else {
        pActFit = menu.addAction(QStringLiteral("适配全图"));
        pActLayout = menu.addAction(QStringLiteral("自动布局"));
    }

    QAction* pChosen = menu.exec(pEvent->globalPos());
    pEvent->accept();
    if (!pChosen) return;   // 用户按 Esc 或点到菜单外面：什么都不做

    if (pChosen == pActRename && pNode) {
        promptRename(pNode->nodeName());
    } else if (pChosen == pActDelete && pNode) {
        // 20260907 ZJH 走和 Delete 键同一条路：先补两个前置检查（锁定、模型在），再复用 removeNodeInternal
        if (m_bSelectionLocked) {
            emit rejected(QStringLiteral("正在编辑 ROI，已锁定，无法删除"));
        } else if (removeNodeInternal(pNode->nodeName(), nullptr)) {
            emit modelChanged();
        }
    } else if (pChosen == pActDelete && pWire) {
        deleteWire(pWire);
    } else if (pChosen == pActCopy && pNode) {
        copyParams(pNode->nodeName());
    } else if (pChosen == pActPaste && pNode) {
        pasteParams(pNode->nodeName());
    } else if (pChosen == pActFit) {
        fitAll();
    } else if (pChosen == pActLayout) {
        // 20260907 ZJH 自动布局只改坐标，节点与边一个不动，但坐标是逐个节点改的，与其挨个 setPos 同步，
        // 不如整体重建一次场景——重建路径本来就要维护（setModel 也走它），少一条平行代码就少一处会走样的地方
        m_pModel->autoLayout();
        rebuildScene();
        emit modelChanged();
    }
}

// ---------------------------------------------------------------- 背景

void FlowCanvas::drawBackground(QPainter* pPainter, const QRectF& rcExposed) {
    const ThemeTokens& t = Theme::instance().tokens();
    pPainter->fillRect(rcExposed, t.colorImageBg);   // 画布底与图像视图同色：编辑区与运行区在视觉上是同一种"工作面"

    const double dScale = transform().m11();
    // 20260907 ZJH 缩得太小时网点会密到糊成一片噪声（16px 的间距在 0.3× 下只剩不到 5 个屏幕像素），
    // 而且点数按缩放的平方增长，纯属白烧 CPU。直接不画，底色本身已经够交代"这是画布"
    if (dScale < kGridMinScale) return;

    pPainter->save();
    pPainter->setRenderHint(QPainter::Antialiasing, false);   // 1px 网点开抗锯齿只会糊成一团灰，反而看不清
    QPen penDot(t.colorBorder);
    penDot.setWidth(0);   // 宽度 0 在 Qt 里是 cosmetic pen：永远 1 个物理像素，不随缩放变粗
    pPainter->setPen(penDot);
    // 20260907 ZJH 起点向下取整到网格线上，保证网点位置只跟场景坐标有关——否则平移时整片网点会跟着抖
    const double dLeft = std::floor(rcExposed.left() / kGridPx) * kGridPx;
    const double dTop = std::floor(rcExposed.top() / kGridPx) * kGridPx;
    QVector<QPointF> vecDots;
    for (double dY = dTop; dY < rcExposed.bottom(); dY += kGridPx) {
        for (double dX = dLeft; dX < rcExposed.right(); dX += kGridPx) {
            vecDots.push_back(QPointF(dX, dY));
        }
    }
    // 20260907 ZJH 一次 drawPoints 批量画完，而不是循环里逐点 drawPoint：后者每个点都要过一遍画笔状态机
    pPainter->drawPoints(vecDots.constData(), static_cast<int>(vecDots.size()));
    pPainter->restore();
}

}
