#include "FlowCanvas.h"

#include "Flow.h"
#include "FlowCanvasModel.h"
#include "ImageBinding.h"   // 20260918 ZJH P1 连线即数据：连线/删节点后重绑输入图键
#include "ResultTable.h"    // 20260918 ZJH P1 图键的拼法只有 keyOf 这一份实现
#include "FlowCommands.h"   // 20260914 ZJH M1-T7：每个写模型的动作都经命令进撤销栈
#include "FlowClipboard.h"  // 20260914 ZJH M1-T7b：节点整体复制/粘贴的编码与粘贴
#include "FlowReorder.h"    // 20260914 ZJH M1-T7c：向导视图上移/下移的边计划
#include "NodeRefs.h"       // 20260926 ZJH D1-A2：剪贴参数随改名改写引用
#include "NodeRefCheck.h"   // 20260927 ZJH ②：引用体检角标
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P3e：逐个检测区（卡片角色与外框，与引擎、体检同一个纯函数）
#include "FlowListRows.h"      // 20260928 ZJH ⑤b P3e：外框标题的文字（instanceFrameTitle）
#include "NodeItem.h"
#include "Theme.h"
#include "ToolCatalog.h"
#include "WireItem.h"

#include <QAction>
#include <QApplication>   // 20260914 ZJH M1-T7b：QApplication::clipboard()
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QFocusEvent>   // 20260907 ZJH 终审 m：focusOutEvent 的形参类型，原来靠 QWheelEvent 等头文件间接带进来
#include <QFontMetricsF>  // 20260928 ZJH ⑤b P3e：外框标题量宽
#include <QGraphicsItem>  // 20260928 ZJH ⑤b P3e：外框图元的基类
#include <QGraphicsScene>
#include <QPainter>       // 20260928 ZJH ⑤b P3e：外框自绘
#include <QPen>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include "EditorKeys.h"   // 20260925 ZJH A4：菜单右侧标的按键从这张表取
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPen>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QTransform>
#include <QUndoStack>   // 20260914 ZJH M1-T7：多选删除 / 多节点拖动合成一步（beginMacro/endMacro）
#include <QWheelEvent>
#include <algorithm>   // 20260914 ZJH M1-T7b：pasteFromClipboard 的 std::min
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kMinScale = 0.25;    // 缩放下限：再小卡片上的文字就完全不可读了，继续缩没有意义
constexpr double kMaxScale = 3.0;     // 缩放上限：3 倍已经能看清 1px 描边，再放大只是浪费
constexpr double kZoomStep = 1.15;    // 每一格滚轮的缩放倍率，手感值
constexpr double kGridPx = 16.0;      // 背景网点间距（场景单位）
constexpr double kGridMinScale = 0.5;  // 低于这个缩放就不画网点：点会密到糊成一片噪声，还白花时间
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

FlowCanvas::~FlowCanvas() {
    // 20260908 ZJH 退出断言根因（用户实机报错：Qt6Cored qobjectdefs_impl.h:106 "Called object is not of the correct
    // type"）：构造函数里 scene 是 new QGraphicsScene(this) 的子对象，它在 ~QObject 阶段才随子对象一起销毁——那时
    // 本类的派生部分已经析构完、虚表退回到 QGraphicsView；场景销毁时逐个删除图元，删到被选中的那个就 emit
    // selectionChanged，而这条信号是按成员函数指针连到 this 的 onSelectionChanged，Qt 在派发前核对接收对象的
    // 动态类型，发现已经不是 FlowCanvas 就断言。之前所有冒烟都是强杀进程或 _Exit 退出，从没走过这条正常析构路，
    // 所以直到用户在编辑器里选着一个节点关程序才暴露。修法：趁派生部分还活着，把场景到 this 的全部连接断掉、
    // 收掉临时线，再在屏蔽信号下把场景清空——~QObject 随后删的只是一个空场景，无信号可发
    if (QGraphicsScene* pScene = scene()) {
        pScene->disconnect(this);            // 断掉 selectionChanged 等一切「场景 → 本类」的连接
        cancelTempWire();                    // 临时线是场景图元，先按既有路径收掉并把 m_pTempWire/m_pDragFromPort 置空
        const QSignalBlocker blocker(pScene);   // 双保险：即使还有别的连接，清场期间也一律不发
        pScene->clear();
    }
    m_mapNodes.clear();                      // 图元已随场景清空，指针不再有效——清掉以免基类析构期间任何路径再碰到
    m_vecWires.clear();
}

// ---------------------------------------------------------------- 模型接线与重建

void FlowCanvas::setModel(FlowCanvasModel* pModel) {
    m_pModel = pModel;
    // 20260907 ZJH 换模型 = 换工位或换方案，上一份的运行态数据一律作废：不清的话新工位里恰好同名的节点
    // 会顶着别的工位上一轮的 OK/NG 颜色显示，那是彻头彻尾的假信息
    m_mapBriefs.clear();
    rebuildScene();
}

// 20260928 ZJH ⑤b P3e（设计修订 v2 R12）：逐个检测区的外框图元——虚线圆角框 + 框上沿一行标题「逐个检测：形状匹配（最多 6 个）」。
// 只作辅助：颜色在 paint 时现取主题令牌（换肤时 repaintTheme 的 update() 就够）；压在卡片与连线之下；不接鼠标——
// 点在框上等于点在画布空白处，框选、平移照常；区有体检错误时红虚线、标题补「没生效」
class InstanceFrameItem : public QGraphicsItem {
public:
    static constexpr double kTitleH = 18.0;   // 标题那一行的高（画在框上沿之外）
    InstanceFrameItem(const QString& strTitle, bool bValid) : m_strTitle(strTitle), m_bValid(bValid) {
        setZValue(-1.0);                           // 卡片与连线都在 0 层：外框垫在下面
        setAcceptedMouseButtons(Qt::NoButton);     // 鼠标穿过去
        const ThemeTokens& t = Theme::instance().tokens();
        m_dTitleW = QFontMetricsF(QFont(t.strFontFamily, qMax(7, t.nFontPt - 1))).horizontalAdvance(m_strTitle) + 8.0;   // 包围盒要装得下标题
    }
    void setFrameRect(const QRectF& rc) {
        if (rc == m_rc) return;   // 拖动时每像素都来：没变不重算
        prepareGeometryChange();   // 包围盒变了必须先通知场景，否则残影
        m_rc = rc;
    }
    QRectF boundingRect() const override {
        const QRectF rcTitle(m_rc.left(), m_rc.top() - kTitleH, m_dTitleW, kTitleH);
        return m_rc.united(rcTitle).adjusted(-2.0, -2.0, 2.0, 2.0);   // 描边半宽 + 余量
    }
    void paint(QPainter* pPainter, const QStyleOptionGraphicsItem*, QWidget*) override {
        const ThemeTokens& t = Theme::instance().tokens();
        pPainter->setRenderHint(QPainter::Antialiasing, true);
        pPainter->setBrush(Qt::NoBrush);
        pPainter->setPen(QPen(m_bValid ? t.colorAccent : t.colorNgText, m_bValid ? 1.2 : 1.6, Qt::DashLine));
        pPainter->drawRoundedRect(m_rc, t.nRadiusLg, t.nRadiusLg);   // 20261028 ZJH P3-i（审核 V10）：群组虚线框圆角取令牌「大」档（原 8；框住圆角「中」档的节点卡片）
        pPainter->setFont(QFont(t.strFontFamily, qMax(7, t.nFontPt - 1)));
        pPainter->setPen(m_bValid ? t.colorTextDim : t.colorNgText);
        pPainter->drawText(QRectF(m_rc.left() + 4.0, m_rc.top() - kTitleH, m_dTitleW, kTitleH), Qt::AlignLeft | Qt::AlignVCenter, m_strTitle);
    }
private:
    QString m_strTitle;       // 标题
    bool    m_bValid = true;  // 区没有体检错误
    double  m_dTitleW = 0.0;  // 标题宽（构造时按当前主题字体量）
    QRectF  m_rc;             // 框（场景坐标）
};

void FlowCanvas::refreshRegionFrames(const vision::Flow& flowEff) {
    // 20260928 ZJH ⑤b P3e：旧外框整个换掉（区随改参 / 连线变，重算比增量改简单；几个图元，代价可忽略）
    for (const RegionFrame& rf : m_vecRegionFrames) delete rf.pItem;   // 析构时自己从场景里摘掉
    m_vecRegionFrames.clear();
    // 先算好每个节点的角色再一次性设：先全设 None 再设回来会让每张卡片白重排两次
    QHash<QString, QPair<NodeItem::InstanceRole, bool>> mapRole;   // 节点 → (角色, 区合法)
    vision::InstanceRegions regions;
    if (m_pRegistry && scene()) {
        QString strErr;
        const QStringList lstTopo = vision::Flow::topoOrder(flowEff, &strErr);
        if (lstTopo.size() == flowEff.nodes.size()) {   // 成环：算不出区（体检另报成环），全部当没有区
            regions = vision::computeInstanceRegions(flowEff, lstTopo, vision::instanceTypeInfoFor(*m_pRegistry));
        }
    }
    for (const vision::InstanceRegion& reg : regions.vecRegions) {
        mapRole.insert(reg.strSource, {NodeItem::InstanceRole::Source, reg.bValid});
        for (const QString& strMember : reg.lstMembers) mapRole.insert(strMember, {NodeItem::InstanceRole::Member, reg.bValid});
    }
    for (auto it = m_mapNodes.begin(); it != m_mapNodes.end(); ++it) {
        const auto pr = mapRole.value(it.key(), {NodeItem::InstanceRole::None, true});
        it.value()->setInstanceRole(pr.first, pr.second);
    }
    // 外框：区里有节点才画（区是空的只剩源的徽标，体检另有提醒）
    for (const vision::InstanceRegion& reg : regions.vecRegions) {
        if (reg.lstMembers.isEmpty()) continue;
        const vision::FlowNode* pSrcNode = flowEff.node(reg.strSource);
        const int nMax = pSrcNode ? vision::effectiveRefValue(pSrcNode->strType, pSrcNode->params, QStringLiteral("numMatches"), m_pRegistry).toInt() : 0;
        auto* pFrame = new InstanceFrameItem(instanceFrameTitle(reg.strSource, nMax, reg.bValid), reg.bValid);
        scene()->addItem(pFrame);
        m_vecRegionFrames.push_back({pFrame, reg.lstMembers});
    }
    layoutRegionFrames();
}

void FlowCanvas::layoutRegionFrames() {
    // 20260928 ZJH ⑤b P3e：框 = 区内卡片的包围盒外扩 10px（标题画在框上沿之外）
    for (const RegionFrame& rf : m_vecRegionFrames) {
        QRectF rcUnion;
        for (const QString& strMember : rf.lstMembers) {
            const NodeItem* pNode = m_mapNodes.value(strMember, nullptr);
            if (!pNode) continue;
            rcUnion = rcUnion.isNull() ? pNode->sceneBoundingRect() : rcUnion.united(pNode->sceneBoundingRect());
        }
        if (!rcUnion.isNull()) rf.pItem->setFrameRect(rcUnion.adjusted(-10.0, -10.0, 10.0, 10.0));
    }
}

void FlowCanvas::refreshNodeBadges() {
    if (!m_pModel) return;
    // 20260926 ZJH D1-A1：「本配方尚未设定」角标按**有效** extra 挂。草稿里的 extra 是装载时的：面板改参时 setParam 撤掉了
    // 方案里的标记，草稿不知道，角标原先一直挂到下次重载。整份有效流程只算一次
    const vision::Flow flowEff = m_pModel->effectiveFlow();
    for (auto it = m_mapNodes.begin(); it != m_mapNodes.end(); ++it) {
        if (const vision::FlowNode* pNode = flowEff.node(it.key()))
            it.value()->setRecipeUnset(pNode->extra.value(QStringLiteral("recipeUnset")).toBool());
    }
    // 20260927 ZJH ②：引用体检角标——同一份有效流程（草稿拓扑 + 方案现行参数、草稿名），与应用时写进方案的是同一份。
    // 没注入注册表（测试夹具、别的宿主）就不查：查不到规格，只会满屏误报
    if (!m_pRegistry) return;
    QHash<QString, QPair<QStringList, QStringList>> mapIssues;   // 节点 → (错误, 提醒)
    for (const vision::RefIssue& issue : vision::checkNodeRefs(flowEff, *m_pRegistry)) {
        auto& pr = mapIssues[issue.strNode];
        (issue.level == vision::RefIssueLevel::Error ? pr.first : pr.second) << issue.strText;
    }
    for (auto it = m_mapNodes.begin(); it != m_mapNodes.end(); ++it) {
        const auto itIssue = mapIssues.constFind(it.key());
        if (itIssue == mapIssues.cend()) it.value()->setRefIssues({}, {});
        else it.value()->setRefIssues(itIssue.value().first, itIssue.value().second);
    }
    // 20260928 ZJH ⑤b P3e：逐个检测区——同一份有效流程算，卡片角色（色带 / 源徽标）与外框改参即刷（R12「按草稿流程算、改参即刷」）
    refreshRegionFrames(flowEff);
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
    m_vecRegionFrames.clear();   // 20260928 ZJH ⑤b P3e：外框图元下面随 clear() 一起删，表里不能留野指针（refreshRegionFrames 会 delete 它们）
    m_strSelectedEmitted.clear();
    {
        // 20260907 ZJH clear() 过程中被删的图元若正好是选中项，场景会发 selectionChanged；此刻 m_mapNodes 已被
        // 清空、图元正在析构，让槽跑起来毫无意义还多一层风险，整段屏蔽掉信号最省事
        const QSignalBlocker blocker(scene());
        scene()->clear();
    }
    // 20260907 ZJH 终审 I4：没有模型可画时也要补一帧——上面那段 QSignalBlocker(scene()) 连 QGraphicsScene::changed
    // 一起挡掉了，clear() 期间产生的增量脏区随之丢失，视口会留着刚被删掉的那些图元的残影（同
    // restoreLockedSelection / deleteSelection 尾部的同款守卫）
    if (!m_pModel) { viewport()->update(); return; }

    const vision::Flow& flow = m_pModel->flow();
    for (const vision::FlowNode& node : flow.nodes) {
        createNodeItem(node.strName, node.strType, QPointF(node.dPosX, node.dPosY));
    }
    // 20260907 ZJH 连线必须等全部节点建完再建：WireItem 要拿两端节点的端口指针，先建边会找不到还没出生的节点
    for (const vision::FlowEdge& edge : flow.edges) {
        createWireItem(edge.strFrom, edge.strTo);
    }
    applyBriefsFromCache();   // 重建（例如自动布局）不该把运行态配色打回"未跑"，用缓存原样复原
    refreshNodeBadges();   // 20260926 ZJH D1-A1：角标按有效 extra 重挂（createNodeItem 里挂的是草稿装载时的）

    // 20260907 ZJH 选中态尽量延续：节点还在就悄悄重新选上（不发信号，宿主本来就认为它是选中的）；
    // 已经不在了才发一条空的 nodeSelected，告诉宿主"你以为选中的那个节点没了"，免得属性面板停在幽灵节点上
    // 20260907 ZJH 终审 I4 改写：原来这一段用两次 return 提前退出，导致下面那句补画只覆盖得到其中一条路径。
    // 改成先算出 pKeep、走完选中态、统一补一次画，最后才按需发信号；分支条件与原来逐一对应，行为不变
    NodeItem* pKeep = strKeep.isEmpty() ? nullptr : m_mapNodes.value(strKeep, nullptr);
    if (pKeep) {
        const QSignalBlocker blocker(scene());
        pKeep->setSelected(true);
        m_strSelectedEmitted = strKeep;
    }
    // 20260907 ZJH 终审 I4：整个重建过程有两段 QSignalBlocker(scene())（clear() 那段、恢复选中那段），
    // 屏蔽期间场景发出的增量脏区会一起丢失——新建的节点/连线、刚被选上的那圈琥珀选中框都可能画不出来。
    // 补一帧全画，理由与 restoreLockedSelection / deleteSelection 的同款守卫完全一致
    viewport()->update();
    if (!strKeep.isEmpty() && !pKeep) emit nodeSelected(QString());
}

NodeItem* FlowCanvas::createNodeItem(const QString& strName, const QString& strType, const QPointF& ptScene) {
    NodeItem* pItem = new NodeItem(strName, strType);
    pItem->setPos(ptScene);       // 先摆位置再接信号：否则这一次 setPos 会当成"用户拖动"回写模型并置上待发标志
    scene()->addItem(pItem);
    connect(pItem, &NodeItem::moved, this, &FlowCanvas::onNodeMoved);
    connect(pItem, &NodeItem::renameRequested, this, &FlowCanvas::promptRename);
    // 20260919 ZJH 用户 09-19：双击卡片体 → 打开节点设置。名字从图元现问（同下面 ▶ 那条的理由：节点会被改名）
    connect(pItem, &NodeItem::setupRequested, this, [this, pItem] { emit nodeSetupRequested(pItem->nodeName()); });
    // 20260909 ZJH U1-d Task 3：▶「运行到此」。名字**从图元现问**（pItem->nodeName()）而不是闭包捕获建卡片时的
    // strName——节点可以被改名（promptRename → setNodeName），捕获的那份会停在旧名字上，宿主拿它去 flow 里找
    // 节点就会找不到。改名后 m_mapNodes 的键也会更新，但图元自己那份名字是同一次更新里改的，取它最省事
    // 20260918 ZJH 用户 09-18「单个节点运行」：▶ 改发 runOnlyNodeRequested（只跑这一个，上游用缓存）。
    // 「运行到此」仍在右键菜单里，没有丢
    connect(pItem, &NodeItem::runRequested, this, [this, pItem] { emit runOnlyNodeRequested(pItem->nodeName()); });
    // 20260918 ZJH 用户 09-18 节点勾选：勾选框 → 命令（可撤销）→ 重画这张卡片 → 播报模型变了。
    // 只重画这一张而不是整个 rebuildScene()：停用一个节点不改拓扑，重建会清掉选中与临时线，代价与收益不成比例
    connect(pItem, &NodeItem::enableToggleRequested, this, [this, pItem](bool bEnabled) {
        // 20260925 ZJH A4：收进 setNodeEnabledInteractive（与画布右键、流程清单右键共用）。
        // 锁定期被拒时要把勾选框拨回去：用户点的那一下已经在卡片上改了勾，模型却没变
        setNodeEnabledInteractive(pItem->nodeName(), bEnabled);
        if (m_pModel) {
            if (const vision::FlowNode* pNode = m_pModel->flow().node(pItem->nodeName())) pItem->setNodeEnabled(pNode->bEnabled);
        }
    });
    // 20260918 ZJH 建卡片时把模型里的启用态同步上去：rebuildScene 会对每个节点走这条路，
    // 撤销/重做之后的重建也靠它把勾选框恢复成模型里的样子
    if (m_pModel) {
        if (const vision::FlowNode* pNode = m_pModel->flow().node(strName)) {
            pItem->setNodeEnabled(pNode->bEnabled);
            // 20260925 ZJH A3c：换型合成时打的「本配方尚未设定」标记随节点的 extra 一起进了草稿——挂上角标
            pItem->setRecipeUnset(pNode->extra.value(QStringLiteral("recipeUnset")).toBool());
        }
    }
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
        // 20260925 ZJH A5c：再排除 Skipped 与 Aborted。Skipped 的 bOk 缺省就是假——原先**停用节点的入边会被染红**，
        // 这是「把 Skipped 当故障」同一个病的第四处（前三处：HeadlessRunner、检查项表、卡片）。
        // Aborted 是"被叫停了"，不是判废，染红同样误导
        const auto st = (itBrief != m_mapBriefs.cend()) ? itBrief.value().status : abi::ToolStatus::Ok;
        const bool bNg = (itBrief != m_mapBriefs.cend()) && !itBrief.value().bOk
                         && st != abi::ToolStatus::Timeout && st != abi::ToolStatus::Skipped
                         && st != abi::ToolStatus::Aborted;
        pWire->setDownstreamNg(bNg);
        // 20260927 ZJH ④ 条件跳过：下游这一件不适用（条件没放行）→ 这条线「没走」，画成点线
        pWire->setNotTaken(itBrief != m_mapBriefs.cend() && st == abi::ToolStatus::Skipped
                           && itBrief.value().skipReason == vision::SkipReason::Branch);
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

void FlowCanvas::selectNode(const QString& strNode) {
    if (!scene()) return;
    // 20260907 ZJH 锁定期一视同仁地拒绝（理由见头文件声明处）：ROI 编辑中换节点会走进终审 C3 那条串台路径，
    // 程序化调用与用户点选没有区别。
    // 20260907 ZJH 终审 m（注释订正）：这段原文说"拒绝理由与 restoreLockedSelection 那一处保持同一句措辞"，
    // 但两处措辞其实**不同**且理应不同——这里说的是"你要切换的这次动作被拒了"（无法切换选中），
    // restoreLockedSelection 说的是"你点别处没用，选中被按回来了"（已锁定当前节点）。同一句会把两种
    // 不同的处境混为一谈，订正为：两处共享同一个前缀「正在编辑 ROI，已锁定」，后半句各自说清各自的后果
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法切换选中"));
        return;
    }
    // 20260907 ZJH 找不到（空串、还没应用到画布上的节点、名字打错）一律只清选中，绝不退而求其次选一个
    // 别的——宿主拿 nodeSelected 去驱动属性面板，选错节点等于把用户接下来的每一次改参数都打到别人身上
    NodeItem* pTarget = nullptr;
    if (!strNode.isEmpty()) {
        const auto it = m_mapNodes.constFind(strNode);
        if (it != m_mapNodes.cend()) pTarget = it.value();
    }
    {
        // 20260907 ZJH 整段包 QSignalBlocker，末尾手工播报一次（同 deleteSelection 修复轮 1 M1 的既有做法）：
        // clearSelection() 与 setSelected(true) 会各发一次 selectionChanged，不屏蔽的话宿主会先收到一条
        // nodeSelected("")——属性面板闪一下空表、m_strPreviewNode 被清成空串再填回来，纯属无谓的中间态
        const QSignalBlocker blocker(scene());
        scene()->clearSelection();
        if (pTarget) pTarget->setSelected(true);
    }
    onSelectionChanged();   // 只播报最终结果；内部的 m_strSelectedEmitted 去重仍然生效（选的就是当前那个则不重发）
    // 20260907 ZJH 终审 I4：上面那段 QSignalBlocker(scene()) 连 QGraphicsScene::changed 一起挡掉，屏蔽期间
    // clearSelection()/setSelected(true) 产生的增量脏区随之丢失——从运行画面带节点打开编辑器时，卡片其实
    // 已经是选中态，屏幕上那圈琥珀选中框却可能一直不出现。补一帧全画（同 restoreLockedSelection / deleteSelection
    // 的既有守卫）。排在 ensureVisible 之前：后者若真滚动了视口会自己再触发一次重绘，
    // 补画放在它前面，两种情形（滚不滚）都不会漏
    viewport()->update();
    // 20260907 ZJH 目标可能在视口外（自动布局把它摆到了右下角，或用户平移过画布）：选中了却看不见等于没选中
    if (pTarget) ensureVisible(pTarget);
}

void FlowCanvas::setSelectionLocked(bool bLocked) {
    if (m_bSelectionLocked == bLocked) return;
    m_bSelectionLocked = bLocked;
    // 20260907 ZJH 上锁这一刻把当前单选节点记下来，锁定期内任何选中变化都被原地退回它；解锁时清空，
    // 免得留着一个过期名字，下一次上锁前若节点已被删掉会退回到一个不存在的目标（表现为"怎么点都选不中"）
    m_strLockedNode = bLocked ? selectedNode() : QString();
    // 20260907 ZJH 修复轮 1（I4 / 评审 Minor 5 的更干净做法）：锁定期直接把手势切成 NoDrag，从源头堵住框选。
    // 原来靠 restoreLockedSelection 事后退回——用户拉一次框，途中每纳入一个图元就退回一次、也就连发一条
    // 同文案的 rejected，提示区被同一句话刷屏。切 NoDrag 之后拉不出框，也就没有那串无谓的拒绝
    restoreIdleDragMode();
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
    emit rejected(tr("正在编辑 ROI，已锁定当前节点"));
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
    const QRectF rcAll = scene()->itemsBoundingRect().adjusted(-kFitPad, -kFitPad, kFitPad, kFitPad);
    fitInView(rcAll, Qt::KeepAspectRatio);
    // 20260907 ZJH 修复轮 1（M5）：fitInView 之后把缩放夹回 [kMinScale, 1.0] 这个区间，两头都要管。
    // 上头：只有一两个节点时它会放大到 5×、10×，那不是"适配"想看到的东西；下头：节点铺得很开时它会缩到
    // 0.1× 以下，卡片上的字全糊成灰条、连网点都不画了（<0.5× 的门限），还不如停在 0.25 让用户自己滚轮找。
    // 原实现只夹了上限、且用 resetTransform() 顺手把 fitInView 的居中也丢了，所以小图会被顶到左上角。
    // 这里改成 setTransform 直接置绝对比例再手工 centerOn——不能用 scale()，本视图的变换锚点是
    // AnchorUnderMouse，程序化缩放走它会以鼠标当前所在位置为轴，结果跟鼠标停在哪儿有关，不可预期
    const double dCur = transform().m11();
    const double dTarget = qBound(kMinScale, dCur, 1.0);
    if (!qFuzzyCompare(dCur, dTarget)) {
        setTransform(QTransform::fromScale(dTarget, dTarget));
        centerOn(rcAll.center());
    }
}

void FlowCanvas::repaintTheme() {
    if (scene()) {
        for (QGraphicsItem* pItem : scene()->items()) {
            // 20260907 ZJH 修复轮 1（M9 配套）：卡片节点要走 refreshTheme() 而不是光 update()。它把字体与
            // 省略后的文字按新令牌重算一遍——换主题可能换字族/字号，缓存里那份省略结果是按旧字体算的，
            // 只重画不重排版会让偏宽的字溢出卡片。端口与连线没有文字缓存，普通 update() 就够
            if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) {
                pNode->refreshTheme();
            } else {
                pItem->update();   // 颜色是 paint 时现取的，重画即换肤
            }
        }
    }
    viewport()->update();   // 背景底色与网点画在 drawBackground 里，不属于任何图元，得单独让视口重画
}

// ---------------------------------------------------------------- 增删改

void FlowCanvas::bindImageInputAfterConnect(const QString& strFrom, const QString& strTo) {
    // 20260918 ZJH P1「连线即数据」：算出下游该读哪张图，真要改才记一条命令。
    // **经命令而不是直接改模型**：撤销栈里少一条，用户撤销之后参数就回不去了（画布的既有约定：
    // 每个写动作都经模型 + 命令，见 FlowCanvasModel::setNodeParams 那条注释）
    if (!m_pModel || !m_pRegistry) return;
    // 20260926 ZJH D1-A1：沿**有效**流程上溯（上游节点照抄它自己的输入图键时，要的是面板调过之后的那个）
    const vision::Flow flowEff = m_pModel->effectiveFlow();   // 20260927 ZJH P4 复查：算一次，旧有效值也从它取
    const QString strKey = imageKeyForUpstream(flowEff, *m_pRegistry, strFrom);
    if (strKey.isEmpty()) return;                                   // 上游那条链一张图都出不来
    if (!nodeTakesImageInput(*m_pRegistry, nodeTypeOf(strTo))) return;   // 判定 / PLC 这类不吃图的节点：不碰
    // 20260923 ZJH **多键的算子（景深融合 / 光度立体）：一个字都不碰，但要说一句话。**
    // 判据与 quartz::ui::bindImageInput 共用同一个函数，两边不会走岔（这段逻辑在本项目里有两份，
    // 真正跑的是这一份，而用例钉的是那一份——所以判据必须是同一个，不能各写各的）。
    // 为什么不追加：层序有语义（对焦距离单调 / 与光源角度逐项对应），连线顺序给不了这个保证，
    // 悄悄决定层序正是这一层当初要消灭的那类错。
    // 为什么非要提示：不提示的话用户画完线什么都没发生，只会以为"连上了就配好了"——
    // 用户 09-23 那个起不来的方案，根子就是界面当时给了一句成功语气的假话
    if (imageInputIsMultiKey(*m_pRegistry, nodeTypeOf(strTo))) {
        emit hinted(tr("「%1」要多张输入图，连线不代替配置——请在参数「输入图键」里点「选择…」按顺序指定").arg(strTo));
        return;
    }
    if (m_pModel->imageInputOf(strTo) == strKey) return;            // 本来就对（有效值）：不写、不记撤销
    // 20260926 ZJH D1-A1：旧有效值在这里（命令入栈之前）取好传进去——跨过一次应用再撤销时要写回它。
    // 20260927 ZJH P4 复查：没写 imageFrom 的节点按规格缺省算（原先传 invalid，跨应用撤销什么都不做，线撤了参数还指着上游）
    const vision::FlowNode* pToEff = flowEff.node(strTo);
    const QVariant varOld = pToEff ? QVariant(effectiveImageFrom(*m_pRegistry, *pToEff)) : QVariant();
    m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, strTo, strKey, varOld));
    emit hinted(tr("「%1」的输入图已接到 %2").arg(strTo, strKey));
}

QString FlowCanvas::nodeTypeOf(const QString& strName) const {
    const vision::FlowNode* pNode = m_pModel ? m_pModel->flow().node(strName) : nullptr;
    return pNode ? pNode->strType : QString();
}

bool FlowCanvas::removeNodeInternal(const QString& strName, QSet<WireItem*>* pPendingWires) {
    NodeItem* pNode = m_mapNodes.value(strName, nullptr);
    if (!pNode || !m_pModel) return false;
    // 20260914 ZJH M1-T7：经命令删（快照在命令的 redo 里拍，撤销时节点与它的边按原下标放回）；模型侧连带删掉
    // 以它为端点的全部边，画布这边负责删对应图元
    // 20260918 ZJH P1「连线即数据」：删掉中间节点之前先把"谁在读它的图、删完该改读谁"算出来——
    // 删完之后它的边就没了，那时再问就找不到上下游关系了。典型场景：图像源→预处理→找圆，
    // 把预处理删掉，找圆的 imageFrom 还指着「预处理.image」这个从此不存在的键，下一轮直接报"没有输入图"
    QVector<QPair<QString, QString>> vecRebind;   // <下游节点, 该改绑到的图键>
    // 20260918 ZJH m_pRegistry 一并判空：它由组合根经 setRegistry 注入，没注入时（测试夹具、将来别的宿主）
    // 下面 imageKeyForUpstream 那句就是解引用空指针。整段跳过 = 删节点照常、只是不自动回绑，与 09-18 之前一致
    const QString strMyImageKey = abi::ResultTable::keyOf(strName, QStringLiteral("image"));
    if (m_pRegistry && m_pModel->flow().node(strName)) {
        const QStringList lstPredsOfDying = m_pModel->flow().predecessors(strName);
        // 20260926 ZJH D1-A1：判「谁在读它的图」、上溯改绑到哪，都按**有效**流程（草稿对已有节点是装载时的旧值）。
        // 必须在删除命令入栈之前算：删除会擦掉改名映射，之后再算有效值就换到方案名空间里去了。整份只算一次
        const vision::Flow flowEff = m_pModel->effectiveFlow();
        for (const vision::FlowEdge& e : m_pModel->flow().edges) {
            if (e.strFrom != strName) continue;                       // 只管它的**下游**
            const vision::FlowNode* pDown = flowEff.node(e.strTo);
            // 没在读它的图：不碰（用户可能手工指到了别处）。20260927 ZJH P4 复查：没写 imageFrom 按规格缺省算，与删线 / 换位同一口径
            if (!pDown || effectiveImageFrom(*m_pRegistry, *pDown) != strMyImageKey) continue;
            // 改绑到它自己的首前驱那条链（它读哪张，下游就接着读哪张）；没有前驱就保持原值，
            // 让算子照常报错——那比悄悄换成一张不相干的图诚实
            const QString strNew = lstPredsOfDying.isEmpty()
                                       ? QString()
                                       : imageKeyForUpstream(flowEff, *m_pRegistry, lstPredsOfDying.first());
            if (!strNew.isEmpty()) vecRebind.push_back({e.strTo, strNew});
        }
    }
    // 20261029 ZJH 审核 A8-2（用户拍板：删中间工具自动接回，与插入「接进链里」对称）：删 B 时把 B 的每个普通后继 C 接回 B 的前驱。
    // 原来只改下游读图、不补边——C 变成链首，丢了定位基准（基准沿首前驱继承，没有前驱就在模板原位量）、读的图也没有先后约束；
    // 插进去再删掉（不是撤销）还会把原来连着的 A→B 弄断。做法：
    //   · C 的入边里 B→C 那一条**原位**换成 P1→C（P1 = B 的首前驱）：下标不动 = C 的首前驱位置不变，基准与连图继承照旧；
    //     P1→B 带分支标记（B 挂在条件的默认支下）新边带同一个标记；
    //   · B 的其余前驱 Pk 补 Pk→C（追加在后，保持「Pk 先于 C」的先后约束），带 Pk→B 的分支标记；
    //   · 已有的同端点边不重复加；后继锁着（卡槽、阶段门、定位节点，与 takeOverSuccessors 同口径）不接；
    //   · B 是条件：它的支不接回（照旧删掉）——支的去向要人在工作区里挑，不替人猜。
    // 不会成环：Pk → B → C 已在图里，Pk 本来就在 C 上游。必须在删除命令入栈之前按此刻的边算（删完 B 的边就没了）
    QVector<vision::FlowEdge> vecSpliceOld;   // 20261029 ZJH 要原位换掉的 B→C
    QVector<vision::FlowEdge> vecSpliceNew;   // 20261029 ZJH 换成的 P1→C（与上一表逐个对应）
    QVector<vision::FlowEdge> vecSpliceAdd;   // 20261029 ZJH 其余前驱补的 Pk→C（追加在边表末尾）
    if (const vision::FlowNode* pDying = m_pModel->flow().node(strName); pDying && pDying->strType != QLatin1String("Condition")) {   // i18n: skip（类型名）
        QVector<vision::FlowEdge> vecIn;   // 20261029 ZJH B 的入边（边表顺序 = 前驱先后；同一前驱的重复边只留第一条）
        QSet<QString> setPred;             // 20261029 ZJH 已收的前驱
        for (const vision::FlowEdge& e : m_pModel->flow().edges) {   // 20261029 ZJH 逐条看边
            if (e.strTo != strName || setPred.contains(e.strFrom)) continue;   // 20261029 ZJH 不是 B 的入边 / 这个前驱收过了
            setPred.insert(e.strFrom);   // 20261029 ZJH 记下这个前驱
            vecIn.push_back(e);          // 20261029 ZJH 收这条入边（带分支标记）
        }
        QSet<QString> setTo;                        // 20261029 ZJH 已处理的后继（配方可能带重复边：一个后继只接一次）
        QSet<QPair<QString, QString>> setPlanned;   // 20261029 ZJH 已计划加的边（不重复加）
        for (const vision::FlowEdge& e : m_pModel->flow().edges) {   // 20261029 ZJH 逐条看 B 的出边
            // 20261029 ZJH 只接普通出边（条件的支不在这里——B 是条件时上面已整段跳过；防御：带标记的边也跳过）
            if (vecIn.isEmpty() || e.strFrom != strName || !e.strBranch.isEmpty() || setTo.contains(e.strTo)) continue;
            if (!nodeLockReason(e.strTo).isEmpty()) continue;   // 20261029 ZJH 后继锁着：不往里多接前驱（锁着的节点不许加前驱，同 connectWithBind）
            setTo.insert(e.strTo);   // 20261029 ZJH 记下这个后继
            for (qsizetype k = 0; k < vecIn.size(); ++k) {   // 20261029 ZJH B 的每个前驱
                const vision::FlowEdge& eIn = vecIn.at(k);   // 20261029 ZJH 前驱 → B 那一条
                const QPair<QString, QString> pr(eIn.strFrom, e.strTo);   // 20261029 ZJH 要加的边的两端
                if (m_pModel->edgeIndex(eIn.strFrom, e.strTo) >= 0 || setPlanned.contains(pr)) continue;   // 20261029 ZJH 已有 / 已计划：不重复加
                setPlanned.insert(pr);   // 20261029 ZJH 记下
                vision::FlowEdge eNew;              // 20261029 ZJH 前驱 → C
                eNew.strFrom = eIn.strFrom;         // 20261029 ZJH 源 = B 的前驱
                eNew.strTo = e.strTo;               // 20261029 ZJH 目标 = B 的后继
                eNew.strBranch = eIn.strBranch;     // 20261029 ZJH 分支标记照前驱 → B（B 挂在默认支下，C 接回来也在默认支下）
                if (k == 0) {   // 20261029 ZJH 首前驱：原位换掉 B→C
                    vecSpliceOld.push_back(e);      // 20261029 ZJH 换掉 B→C
                    vecSpliceNew.push_back(eNew);   // 20261029 ZJH 换成 P1→C
                } else {        // 20261029 ZJH 其余前驱：追加
                    vecSpliceAdd.push_back(eNew);   // 20261029 ZJH 补 Pk→C
                }
            }
        }
    }
    // 20260918 ZJH 删除与回绑同样打成一个宏：撤销一次把节点、它的边、以及下游那几个参数一起还原
    m_pModel->undoStack()->beginMacro(tr("删除「%1」").arg(strName));
    // 20261029 ZJH 审核 A8-2：先接回（B 还在，B→C 还在边表里才能原位换），再删 B——删除命令拍快照时 B→C 已经换走，撤销时
    // 先放回 B 与它其余的边、再把 P1→C 原位换回 B→C、最后撤掉追加的 Pk→C，一次 Ctrl+Z 完全复原
    for (qsizetype i = 0; i < vecSpliceOld.size(); ++i) m_pModel->pushCommand(new ReplaceEdgeCommand(*m_pModel, vecSpliceOld[i], vecSpliceNew[i]));   // 20261029 ZJH 原位换线
    for (const vision::FlowEdge& eAdd : vecSpliceAdd) {   // 20261029 ZJH 补其余前驱
        auto* pConn = new ConnectCommand(*m_pModel, eAdd.strFrom, eAdd.strTo);   // 20261029 ZJH 连线（redo 里真连；会成环 / 已有则自己作废）
        pConn->setBranch(eAdd.strBranch);   // 20261029 ZJH 分支标记照前驱 → B
        m_pModel->pushCommand(pConn);       // 20261029 ZJH 进宏
    }
    m_pModel->pushCommand(new RemoveNodeCommand(*m_pModel, strName));
    // 20260926 ZJH D1-A1：这些下游的旧有效值按构造就是被删节点的图键（草稿名空间），直接传——命令在 redo 里现算会拿到擦过映射之后的方案名
    for (const auto& pr : vecRebind) m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, pr.first, pr.second, strMyImageKey));
    m_pModel->undoStack()->endMacro();
    // 20260907 ZJH 必须先删连线再删节点：WireItem 持有两端 PortItem*，而端口是节点的子图元，节点一析构
    // 端口就没了。倒序遍历是因为 remove(i) 之后后面的下标会整体前移，正序会漏掉紧跟其后的那一条
    for (qsizetype i = m_vecWires.size() - 1; i >= 0; --i) {
        WireItem* pWire = m_vecWires.at(i);
        if (pWire->fromNode() != strName && pWire->toNode() != strName) continue;
        if (pPendingWires) pPendingWires->remove(pWire);   // 它可能同时也在"待删连线"集合里，剔掉防止二次 delete
        m_vecWires.remove(i);
        delete pWire;
    }
    // 20261029 ZJH 审核 A8-2：接回的边补上连线图元（调用方不整场重建：多选删除还握着别的节点图元的指针）。
    // 只补真加进去的——会成环 / 已有的那条命令自己作废了，模型里没有就不画
    for (const QVector<vision::FlowEdge>* pVec : {&vecSpliceNew, &vecSpliceAdd}) {   // 20261029 ZJH 原位换上的与追加的
        for (const vision::FlowEdge& eNew : *pVec) {   // 20261029 ZJH 逐条
            if (m_pModel->edgeIndex(eNew.strFrom, eNew.strTo) >= 0) createWireItem(eNew.strFrom, eNew.strTo);   // 20261029 ZJH 模型里有才画
        }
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
        emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));
        return;
    }
    // 20260907 ZJH 拖线途中按 Delete：临时线握着即将被删的端口指针，先无条件收掉再动手
    cancelTempWire();

    QVector<NodeItem*> vecNodes;
    QSet<WireItem*>    setWires;
    QString strLockReason;   // 20261011 ZJH Q2a-T11：选中里有锁着的节点 / 连进锁着节点的线（不删，说原因）
    for (QGraphicsItem* pItem : scene()->selectedItems()) {
        if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) {
            const QString strWhy = nodeLockReason(pNode->nodeName());   // 20261011 ZJH 锁着的节点不删
            if (!strWhy.isEmpty()) { strLockReason = strWhy; continue; }
            vecNodes.push_back(pNode);
        } else if (WireItem* pWire = qgraphicsitem_cast<WireItem*>(pItem)) {
            const QString strWhy = nodeLockReason(pWire->toNode());     // 20261011 ZJH 连进锁着节点的线是结构，不删
            if (!strWhy.isEmpty()) { strLockReason = strWhy; continue; }
            setWires.insert(pWire);
        }
    }
    if (!strLockReason.isEmpty()) emit rejected(strLockReason);   // 20261011 ZJH 说一句（其余照删）
    if (vecNodes.isEmpty() && setWires.isEmpty()) return;   // 什么都没选中：不发 modelChanged，免得白置一次脏
    QSet<QString> setDeletedNames;   // 20260927 ZJH ②：这一批删掉的节点名（删完点名引用者用；图元删掉之后就拿不到名字了）
    for (NodeItem* pNode : vecNodes) setDeletedNames.insert(pNode->nodeName());
    const QHash<QString, QStringList> mapDeleted = deletedRefNames(setDeletedNames);   // 20260927 ZJH ② 复查 C11：删之前连方案名一起收（删后改名映射就擦了）

    {
        // 20260907 ZJH 修复轮 1（M1）：整段删除包 QSignalBlocker。多选删除时图元是一个一个析构的，每删掉
        // 一个被选中的图元场景都会发一次 selectionChanged，中途那几次算出来的"当前单选节点"是还没删完的
        // 剩余项——宿主会先收到一条指向"马上也要被删掉的那个节点"的 nodeSelected，属性面板闪一下幽灵节点。
        // 屏蔽掉全过程，末尾手工调一次 onSelectionChanged() 只播报最终结果（此时选中集合已经是空的）
        const QSignalBlocker blocker(scene());
        // 20260914 ZJH M1-T7：多项删除合成一步撤销——用户框选五个节点按 Delete，Ctrl+Z 该一次全回来
        const int nTotal = static_cast<int>(vecNodes.size() + setWires.size());
        if (nTotal > 1) m_pModel->undoStack()->beginMacro(tr("删除 %1 项").arg(nTotal));
        // 20260907 ZJH 先删节点：它会顺带删掉自己身上的连线，并把这些指针从 setWires 里剔除，
        // 这样下面第二轮就不会对同一个已经 delete 掉的 WireItem 再 delete 一次
        for (NodeItem* pNode : vecNodes) {
            removeNodeInternal(pNode->nodeName(), &setWires);
        }
        // 20260926 ZJH D1-R2：这一批要删的线先收齐，改绑时不把它们当成「剩下的前驱」（结果不随集合遍历顺序变）
        QSet<QPair<QString, QString>> setDoomed;
        for (WireItem* pWire : setWires) setDoomed.insert({pWire->fromNode(), pWire->toNode()});
        for (WireItem* pWire : setWires) {
            disconnectWithRebind(pWire->fromNode(), pWire->toNode(), &setDoomed);   // 20260914 ZJH M1-T7 经命令断；20260926 ZJH D1-R1 连带改绑下游输入图
            m_vecWires.removeAll(pWire);
            delete pWire;
        }
        if (nTotal > 1) m_pModel->undoStack()->endMacro();
    }
    viewport()->update();   // 屏蔽期间场景发出的增量脏区可能丢失，补一帧全画（同 restoreLockedSelection 的理由）
    onSelectionChanged();   // 手工播报最终选中态（一般是空），补上被屏蔽掉的那一次
    emit modelChanged();
    reportDanglingAfterDelete(mapDeleted);   // 20260927 ZJH ②：放在最后发，不被前面删线改绑的提示顶掉
}

QHash<QString, QStringList> FlowCanvas::deletedRefNames(const QSet<QString>& setDraftNames) const {
    // 20260927 ZJH ② 复查 C11：引用里写的可能是**方案名**——改过名还没应用的节点，有效流程里别人读它仍按旧名（改写发生在应用时）；
    // 删完改名映射就擦了，所以必须删之前按草稿名换一份方案名。值 = 给人看的草稿名
    // 20260927 ZJH ② 复查 R2（K4）：值是列表——连环改名后一起删（B→C、A→B），草稿名「B」与另一个节点的方案名「B」撞在一起，
    // 单值会按集合遍历顺序互相覆盖、点错名字；分不清是哪一个就两个都说
    QHash<QString, QStringList> map;
    const auto fnAdd = [&map](const QString& strRef, const QString& strDraft) {
        QStringList& lst = map[strRef];
        if (!lst.contains(strDraft)) lst << strDraft;
    };
    for (const QString& strDraft : setDraftNames) {
        fnAdd(strDraft, strDraft);
        if (m_pModel) {
            const QString strLive = m_pModel->liveNameOf(strDraft);
            if (!strLive.isEmpty()) fnAdd(strLive, strDraft);
        }
    }
    return map;
}

void FlowCanvas::reportDanglingAfterDelete(const QHash<QString, QStringList>& mapDeleted) {
    if (!m_pModel || !m_pRegistry || mapDeleted.isEmpty()) return;
    // 20260927 ZJH ②：删完之后对有效流程体检，挑「引用了这批被删节点」的错误——同批删掉的持有者已不在流程里、
    // 被 P1 / P4 改绑的下游已经改读别处，都天然不会被点到。持有者去重、按出现先后。
    // 20260927 ZJH ② 复查 C4/C11：还挑「缺省占位」——稀疏节点靠缺省读「图像源.image」，删掉图像源报的是 DefaultPlaceholder 不是 NodeMissing
    QStringList lstHolders;
    QStringList lstTargets;
    const vision::Flow flowEff = m_pModel->effectiveFlow();
    for (const vision::RefIssue& issue : vision::checkNodeRefs(flowEff, *m_pRegistry)) {
        if (issue.level != vision::RefIssueLevel::Error) continue;
        if (issue.code != vision::RefIssueCode::NodeMissing && issue.code != vision::RefIssueCode::DefaultPlaceholder) continue;
        // 这条问题悬空的目标名：NodeMissing 就是它那一个；缺省占位同一槽只报一条、只带第一个缺的目标——
        // 20260927 ZJH ② 复查 R2（K5）：多键缺省（光度立体「光1…光4」）里第一个缺的可能早就缺了，这次删的是另一个，
        // 所以按那个槽的有效值重新列一遍全部目标，挑此刻不在流程里的
        QStringList lstMissing;
        if (issue.code == vision::RefIssueCode::NodeMissing) {
            lstMissing << issue.strTargetNode;
        } else if (const vision::FlowNode* pHolder = flowEff.node(issue.strNode)) {
            for (const vision::NodeRefSlot& slot : vision::refSlotsFor(pHolder->strType)) {
                if (slot.strKey != issue.strKey) continue;
                const QString strValue = vision::effectiveRefValue(pHolder->strType, pHolder->params, slot.strKey, m_pRegistry);
                for (const vision::NodeRefTarget& t : vision::refsIn(slot.format, strValue)) {
                    if (!flowEff.node(t.strNode) && !lstMissing.contains(t.strNode)) lstMissing << t.strNode;
                }
            }
        }
        bool bHit = false;   // 这条问题有没有指到这一批删掉的节点（原来就悬空的不在这里说）
        for (const QString& strMissing : lstMissing) {
            const auto itDel = mapDeleted.constFind(strMissing);
            if (itDel == mapDeleted.constEnd()) continue;
            bHit = true;
            for (const QString& strDraft : itDel.value()) {
                if (!lstTargets.contains(strDraft)) lstTargets << strDraft;   // 按草稿名说（方案名用户在画布上看不到）
            }
        }
        if (bHit && !lstHolders.contains(issue.strNode)) lstHolders << issue.strNode;
    }
    if (lstHolders.isEmpty()) return;
    // 红字（不占 sticky：那一档留给「运行中…」）；卡片右下角的红标常驻，5 秒后提示消失也不丢信息
    emit rejected(tr("删掉「%1」后，「%2」里引用它的地方悬空了——看卡片右下角的红标，Ctrl+Z 可撤销")
                      .arg(lstTargets.join(tr("」「")), lstHolders.join(tr("」「"))));
}

void FlowCanvas::disconnectWithRebind(const QString& strFrom, const QString& strTo, const QSet<QPair<QString, QString>>* pDoomed) {
    // 20260926 ZJH D1-R1/R2：算要不要改绑、改绑到哪，都在断线**之前**按有效流程算（断了就问不到这条线的上游了）；
    // 判断本身在 ImageBinding::rebindKeyAfterDisconnect（纯函数，有用例）
    QString strRebind, strOld;
    if (m_pRegistry) {
        const vision::Flow flowEff = m_pModel->effectiveFlow();
        // 20260927 ZJH P4 复查：没写 imageFrom 按规格缺省算——原先取原始参数，稀疏节点传空串，跨应用撤销把 imageFrom 写成 ""
        if (const vision::FlowNode* pDown = flowEff.node(strTo)) strOld = effectiveImageFrom(*m_pRegistry, *pDown);
        // 剩下的前驱 = 断了这条之后还连着的，再去掉同一批里也要删的线（框选删掉全部入线时结果不随集合遍历顺序变）
        QStringList lstLeft;
        for (const QString& strPred : m_pModel->flow().predecessors(strTo)) {
            if (strPred == strFrom) continue;
            if (pDoomed && pDoomed->contains({strPred, strTo})) continue;
            lstLeft << strPred;
        }
        strRebind = rebindKeyAfterDisconnect(flowEff, *m_pRegistry, strFrom, strTo, lstLeft);
    }
    const bool bRebind = !strRebind.isEmpty() && strRebind != strOld;
    if (bRebind) m_pModel->undoStack()->beginMacro(tr("断开 %1 → %2").arg(strFrom, strTo));
    m_pModel->pushCommand(new DisconnectCommand(*m_pModel, strFrom, strTo));   // 20260914 ZJH M1-T7：经命令断
    if (bRebind) {
        m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, strTo, strRebind, strOld));   // 旧有效值宏外算好传入
        m_pModel->undoStack()->endMacro();
        emit hinted(tr("「%1」的输入图改接到 %2").arg(strTo, strRebind));
    }
}

void FlowCanvas::deleteWire(WireItem* pWire) {
    if (!m_pModel || !pWire) return;
    // 20260907 ZJH 修复轮 1（C1）第二道闸：临时连线不是编辑对象，它没有对应的 FlowEdge，两端名字都是空串，
    // 走下面的 disconnect("","") 只会白跑一趟，而 delete 之后 m_pTempWire 还指着它就是悬空指针。
    // 走 cancelTempWire() 这条正规回收路径（它会把 m_pTempWire/m_pDragFromPort 一起置空），并且不发 modelChanged
    if (pWire == m_pTempWire) {
        cancelTempWire();
        return;
    }
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));
        return;
    }
    // 20261011 ZJH Q2a-T11 连进锁着节点的线是结构（门的入边、卡槽的入边、图像源 → 定位），不删
    if (const QString strWhy = nodeLockReason(pWire->toNode()); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return;
    }
    disconnectWithRebind(pWire->fromNode(), pWire->toNode());   // 20260914 ZJH M1-T7 经命令断；20260926 ZJH D1-R1 连带改绑下游输入图
    m_vecWires.removeAll(pWire);
    delete pWire;
    emit modelChanged();
}

void FlowCanvas::promptRename(const QString& strNode) {
    if (!m_pModel) return;
    // 20260907 ZJH 锁定期一并拒绝改名（简报只写了"拒绝选中变化与删除"，这里刻意扩了一档）：ROI 编辑是靠
    // 节点名把框提交回配方的，编辑中途把名字换掉，提交时要么落到别的节点上、要么静默丢失，正是这把锁要防的事
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法重命名"));
        return;
    }
    // 20261011 ZJH Q2a-T11 节点结构锁：改名在弹输入框之前拦（右键、F2、清单都经这里）
    if (const QString strWhy = nodeLockReason(strNode); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return;
    }
    bool bAccepted = false;
    const QString strNew = QInputDialog::getText(this, tr("重命名节点"), tr("新名字："),
                                                 QLineEdit::Normal, strNode, &bAccepted).trimmed();
    if (!bAccepted) return;                       // 用户点了取消：什么都不做，也不当错误
    if (strNew.isEmpty() || strNew == strNode) return;   // 空名与原名交给这里挡掉，不必惊动模型（模型也会挡，但没必要走一趟）

    // 20260925 ZJH B2：宿主的最后一道关（其它配方里存着这个节点的参数时点名、让用户定）
    if (m_fnRenameGuard && !m_fnRenameGuard(strNode, strNew)) return;
    // 20260925 ZJH B2：改名会改写别的节点里对它的引用——先拍全部参数的快照，撤销时整份还原
    const auto snapBefore = m_pModel->paramsSnapshot();
    QString strErr;
    if (!m_pModel->renameNode(strNode, strNew, &strErr)) {
        emit rejected(strErr);   // 重名等：模型已经保证草稿一字未改，画布这边也就什么都不用回滚
        return;
    }
    // 20260914 ZJH M1-T7：先做后记——改名成不成要试了才知道（重名当场提示），成功了再把结果记进撤销栈
    m_pModel->pushCommand(new RenameNodeCommand(*m_pModel, strNode, strNew, true, snapBefore));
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
    // 整份值拷贝：随后即使源节点被删掉，剪贴内容仍然有效。
    // 20260926 ZJH D1-A1：拷**有效**参数（面板后来调过的值），不是草稿里装载时的旧值
    m_copiedParams = m_pModel->effectiveParams(strNode);
    m_strCopiedType = pNode->strType;
    m_bHasCopied = true;
}

void FlowCanvas::rewriteCopiedRefs(const QString& strOld, const QString& strNew) {
    if (!m_bHasCopied) return;
    // 20260926 ZJH D1-A2：按剪贴内容自己的算子类型改写（NodeRefs 那张表：输入图键、nodeA/nodeB、判定 useNodes 与规则字段…），整词
    vision::rewriteNodeRefs(m_strCopiedType, m_copiedParams, vision::NodeNameMap{{strOld, strNew}}, m_pRegistry);   // 20260927 ZJH ②：按有效值
}

void FlowCanvas::pasteParams(const QString& strNode) {
    if (!m_pModel || !m_bHasCopied) return;
    // 20260907 ZJH 修复轮 1（I4）：锁定期拒绝粘贴。ROI 本身就是 params 里的一个键，ROI 编辑进行到一半时
    // 把整份参数糊上去，正在编辑的那个框会被悄悄覆盖，用户点「确定」时提交的已经不是他画的那个框
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法粘贴参数"));
        return;
    }
    const vision::FlowNode* pNode = m_pModel->flow().node(strNode);
    if (!pNode) return;
    if (pNode->strType != m_strCopiedType) return;   // 只准粘到同类型节点上：跨类型的键根本对不上，粘过去只会制造垃圾键
    // 20260926 ZJH D1-A2：目标是方案里已有的节点（已应用）→ 交宿主直写方案。原先写草稿，flowForApply 对已有节点整份取方案参数，
    // 一应用 / 一试跑粘贴就没了，而且不报任何错。新节点（方案里还没有）照旧写草稿，应用时整份带进去
    const vision::Flow* pLive = m_pModel->liveFlow();
    if (pLive && !m_pModel->liveTargetOf(strNode, *pLive, nullptr).isEmpty()) {
        emit liveParamsPasteRequested(strNode, m_copiedParams);
        return;
    }
    // 20260907 ZJH 修复轮 1（I3）：改走模型新加的 setNodeParams()，替掉原来 const_cast 掉 flow() 的 const
    // 直接写 m_flow 那条旁路——"每个写动作都经模型"这条分层约定不能为了省一个方法就破例。
    // 逐键覆盖的语义留在模型里实现（目标节点原有的其它键保留），画布这边只负责把剪贴内容递过去
    m_pModel->pushCommand(new SetParamsCommand(*m_pModel, strNode, m_copiedParams));   // 20260914 ZJH M1-T7：经命令改（撤销整份赋回旧参数）
    emit modelChanged();
}

void FlowCanvas::onNodeMoved(const QString& strNode, const QPointF& ptPos) {
    // 20260914 ZJH M1-T7：本次按下期间第一次动到这个节点时记下它**动之前**的模型坐标，松手时按它记一条
    // MoveNodeCommand（一次拖动 = 一步撤销，与下面 modelChanged 的口径一致）
    if (m_pModel && !m_mapMoveStart.contains(strNode)) {
        if (const vision::FlowNode* pNode = m_pModel->flow().node(strNode)) m_mapMoveStart.insert(strNode, QPointF(pNode->dPosX, pNode->dPosY));
    }
    if (m_pModel) m_pModel->moveNode(strNode, ptPos.x(), ptPos.y());
    // 20260907 ZJH 只重算与这个节点相连的边：拖一个节点时其余连线的两端都没动，重算它们纯属浪费
    for (WireItem* pWire : m_vecWires) {
        if (pWire->fromNode() == strNode || pWire->toNode() == strNode) pWire->updatePath();
    }
    if (!m_vecRegionFrames.isEmpty()) layoutRegionFrames();   // 20260928 ZJH ⑤b P3e：逐个检测区的外框跟着卡片走（只算包围盒）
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
    // 20260914 ZJH M1-T7：建节点的正文搬进 addNodeAt——工具栏「添加工具…」也走它，两条入口一套代码
    addNodeAt(strType, ToolCatalog::info(strType).strDisplay, ptScene);
    pEvent->acceptProposedAction();
}

QString FlowCanvas::addNodeAt(const QString& strType, const QString& strDisplay, const QPointF& ptScene, bool bSelect) {
    if (!m_pModel) return QString();
    // 20260914 ZJH M1-T7：经命令加（push 即执行）；名字从命令读——去重后的真实名字只有模型知道
    auto* pCmd = new AddNodeCommand(*m_pModel, strType, strDisplay, ptScene.x(), ptScene.y());
    m_pModel->pushCommand(pCmd);
    const QString strName = pCmd->nodeName();
    NodeItem* pItem = createNodeItem(strName, strType, ptScene);
    // 20260907 ZJH 新节点自动选中：拖进来之后下一步几乎必然是去右边改参数，省用户一次点击。
    // 锁定期不动选中——那正是这把锁的语义，加节点可以，抢走当前选中不行
    if (!m_bSelectionLocked && bSelect) {   // 20261011 ZJH Q2b 评审 I1：插入宏里不选中（选中会触发同步，把半截状态写进方案）
        {
            const QSignalBlocker blocker(scene());
            scene()->clearSelection();
            pItem->setSelected(true);
        }
        // 20260907 ZJH 终审 I4：上面那段 QSignalBlocker(scene()) 连 QGraphicsScene::changed 一起挡掉，
        // 屏蔽期间 clearSelection()/setSelected(true) 的增量脏区随之丢失——刚拖进来的卡片可能没有那圈琥珀
        // 选中框、上一个选中卡片的框也可能擦不掉。补一帧全画（同 restoreLockedSelection / deleteSelection
        // 的既有守卫）；排在写 m_strSelectedEmitted 之前，与另两处"blocker 一关就补画"
        // 的写法保持一致
        viewport()->update();
        m_strSelectedEmitted = strName;
        emit nodeSelected(strName);
    }
    emit modelChanged();
    return strName;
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

void FlowCanvas::restoreIdleDragMode() {
    // 20260907 ZJH 修复轮 1（I4/M5 配套）：三处（松开空格、解锁、失焦复位）都要回到"当前该有的静止手势"，
    // 逻辑收在一处免得三份各写各的。锁定期是 NoDrag——ROI 编辑时压根不该拉得出框选（拉了也只会被
    // restoreLockedSelection 一次次退回，还连发一串同文案的 rejected）；其余时候是缺省的 RubberBandDrag
    setDragMode(m_bSelectionLocked ? QGraphicsView::NoDrag : QGraphicsView::RubberBandDrag);
}

void FlowCanvas::keyPressEvent(QKeyEvent* pEvent) {
    // 20260907 ZJH 修复轮 1（M6）：只在没有任何修饰键时认这几个裸键。Ctrl+F（将来的查找）、Shift+Delete、
    // Alt+Space（系统窗口菜单）都不该被画布当成适配/删除/平移吃掉——它们该原样交回基类往上冒泡
    // 20260914 ZJH M0-T5：先把 KeypadModifier 抠掉再比。它**不是**一个真正的修饰键——用户没按住任何东西，
    // 它只是 Qt 用来标记"这一下敲的是小键盘上那颗"的位置标志。原文直接 `== Qt::NoModifier` 的后果是：
    // 小键盘的 Del（NumLock 关闭时那颗）送上来的是 Key_Delete + KeypadModifier，等式不成立，整段被跳过，
    // 删除节点这个键在小键盘上**完全不响应**。现场用带小键盘的工业键盘、甚至纯数字薄膜键盘的不在少数，
    // 而"按了没反应"这种毛病用户一般不会报修，只会以为软件就这样。抠掉它之后 Ctrl+F/Shift+Delete 那条
    // 原始约束一个字都没放松——真修饰键仍然会让等式不成立
    const Qt::KeyboardModifiers mods = pEvent->modifiers() & ~Qt::KeypadModifier;
    if (mods == Qt::NoModifier) {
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
        // 20260907 ZJH 修复轮 1（M4）：Esc 放弃正在拉的那根线。没有它的话，用户拉到一半后悔了只能随便
        // 找块空白松手（虽然也不出错，但"按 Esc 取消"是所有编辑器的肌肉记忆）。没有临时线时不吃这个键，
        // 交回基类——宿主对话框/浮层可能还等着用 Esc 关闭自己
        if (pEvent->key() == Qt::Key_Escape && m_pTempWire) {
            cancelTempWire();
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
    }
    QGraphicsView::keyPressEvent(pEvent);
}

void FlowCanvas::keyReleaseEvent(QKeyEvent* pEvent) {
    // 20260907 ZJH 松开这一下不查 modifiers()：按下空格之后用户完全可能先按住 Shift 再松空格，
    // 那时 modifiers() 已经不是 NoModifier 了；若这里也卡修饰键条件，平移态就会永久卡住（正是 I1 那类故障）
    if (pEvent->key() == Qt::Key_Space && !pEvent->isAutoRepeat()) {
        m_bSpacePan = false;
        restoreIdleDragMode();   // 恢复静止手势，否则松开空格后再也框选不了
        pEvent->accept();
        return;
    }
    QGraphicsView::keyReleaseEvent(pEvent);
}

void FlowCanvas::focusOutEvent(QFocusEvent* pEvent) {
    // 20260907 ZJH 修复轮 1（I1，Important）：焦点一走，键盘与鼠标的"抬起"事件就都到不了本控件了。
    // 空格平移最要命——m_bSpacePan 会永久为真，dragMode 卡在 ScrollHandDrag，mousePressEvent 里
    // 端口拉线那一支被 !m_bSpacePan 挡死，用户从此再也连不出一根线，而且无论怎么点都恢复不了。
    // 触发它的都是日常操作：Alt-Tab、右键菜单、改名对话框、Task 5 的 ROI 浮层。三个瞬时手势态一起复位
    m_bSpacePan = false;
    if (m_bMiddlePan) {
        m_bMiddlePan = false;
        viewport()->unsetCursor();
    }
    cancelTempWire();        // 拉了一半的线跟着焦点一起作废，别留一根跟不动鼠标的僵尸虚线
    restoreIdleDragMode();
    QGraphicsView::focusOutEvent(pEvent);
}

// ---------------------------------------------------------------- 鼠标（平移 / 连线 / 框选三者互斥）

void FlowCanvas::mousePressEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 中键平移自己算滚动条位移，不借 ScrollHandDrag——那个模式只认左键，要用它就得伪造一个
    // 左键事件塞进事件队列，比直接挪两个滚动条绕得多，还会和真正的左键手势打架
    if (pEvent->button() == Qt::MiddleButton) {
        m_bMiddlePan = true;
        m_ptPanAnchor = pEvent->position().toPoint();
        // 20260907 ZJH 修复轮 1（M8）：光标设在 viewport() 而不是视图本身。QAbstractScrollArea 的鼠标事件
        // 都发生在视口里，视口有自己的光标；设在外层视图上会被视口的光标盖住，用户看不到抓手反馈
        viewport()->setCursor(Qt::ClosedHandCursor);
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
        // 20260922 ZJH **空白处左键 = 平移画布**（用户 09-22 点名）。此前空白处左键是框选
        // （构造里的缺省 RubberBandDrag），平移只有「空格 + 左键」与中键两条路——都不是大多数
        // 节点编辑器的习惯，用户第一反应就是按住左键拖，拖不动会以为界面卡了。
        // 做法是**临时**把 dragMode 切到 ScrollHandDrag 再交给基类：那个模式认左键，
        // 滚动条、光标、惯性全由 Qt 管，不必自己算位移（中键那条路当年自己算，是因为 ScrollHandDrag 不认中键）。
        // 框选没有丢，挪到 **Ctrl + 左键**；按住空格仍然平移（老习惯两条都不破）。
        // 锁定态（m_bSelectionLocked）下不接管：那时 dragMode 是 NoDrag，画布本就不该响应拖拽。
        // 判「空白」用 itemAt：卡片、端口、连线上按下仍然走基类（拖节点 / 拉线照旧）
        if (!m_bSelectionLocked && !(pEvent->modifiers() & Qt::ControlModifier)
            && !itemAt(pEvent->position().toPoint())) {
            m_bLeftPan = true;
            setDragMode(QGraphicsView::ScrollHandDrag);
        }
    }
    QGraphicsView::mousePressEvent(pEvent);
}

void FlowCanvas::mouseMoveEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 修复轮 1（C1 第三道闸 / M3）自愈：两个"按住期间"的手势都以按键真的还按着为前提。
    // 抬起事件是可能丢的——右键菜单、模态对话框、Alt-Tab、鼠标拖出窗口后在别处松手，都会让 release 走丢，
    // 状态位就此永久为真。每次移动顺手核对一次 buttons()：按键已经不在了就地复位，而不是等一个永不到来的抬起
    if (m_pTempWire && !(pEvent->buttons() & Qt::LeftButton)) cancelTempWire();
    if (m_bMiddlePan && !(pEvent->buttons() & Qt::MiddleButton)) {
        m_bMiddlePan = false;
        viewport()->unsetCursor();   // 光标是设在视口上的（见 mousePressEvent），这里也必须从视口还原
    }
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
        viewport()->unsetCursor();   // 20260907 ZJH（M8）从视口还原，与按下时 viewport()->setCursor 配对
        pEvent->accept();
        return;
    }
    if (m_pTempWire && pEvent->button() == Qt::LeftButton) {
        finishTempWire(pEvent->position().toPoint());
        pEvent->accept();
        return;
    }
    QGraphicsView::mouseReleaseEvent(pEvent);   // 先让基类结束拖动/框选，落位之后再判断要不要补 modelChanged
    // 20260922 ZJH 空白处左键平移收尾：**排在基类之后**——先让 ScrollHandDrag 正常结束这一次拖拽，
    // 再把手势还原回静止态。提前还原会把正在进行的拖拽打断（与空格平移那条注释踩的是同一个坑）。
    // 只在自己切过时才还原，免得把锁定态 / 空格平移设的那一份顺手改掉
    if (m_bLeftPan && pEvent->button() == Qt::LeftButton) {
        m_bLeftPan = false;
        if (!m_bSpacePan) restoreIdleDragMode();
    }
    // 20260907 ZJH 一次拖动只在这里发一条 modelChanged（onNodeMoved 里刻意不发，理由见那里）
    if (m_bNodeMovePending && pEvent->button() == Qt::LeftButton) {
        m_bNodeMovePending = false;
        // 20260914 ZJH M1-T7：把这次拖动记进撤销栈（先做后记：模型坐标已经在 onNodeMoved 里逐像素改过了）。
        // 只记真正位移了的节点；多个节点一起拖合成一步
        if (m_pModel) {
            QVector<QString> vecMoved;
            for (auto it = m_mapMoveStart.cbegin(); it != m_mapMoveStart.cend(); ++it) {
                const vision::FlowNode* pNode = m_pModel->flow().node(it.key());
                if (pNode && (pNode->dPosX != it.value().x() || pNode->dPosY != it.value().y())) vecMoved.push_back(it.key());
            }
            if (vecMoved.size() > 1) m_pModel->undoStack()->beginMacro(tr("移动 %1 个节点").arg(vecMoved.size()));
            for (const QString& strName : vecMoved) {
                const vision::FlowNode* pNode = m_pModel->flow().node(strName);
                const QPointF ptFrom = m_mapMoveStart.value(strName);
                m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, strName, ptFrom.x(), ptFrom.y(), pNode->dPosX, pNode->dPosY, true));
            }
            if (vecMoved.size() > 1) m_pModel->undoStack()->endMacro();
        }
        m_mapMoveStart.clear();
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
    // 20260907 ZJH 修复轮 1（M2）：落点就是起点那张卡片自己时静默返回，不去惊动模型。最常见的触发不是
    // "用户想连自环"，而是"在输出端口上按下又原地抬起"（一次普通点击）——那也会走到这里，落点算出来
    // 正是本卡片，模型如实回一句「节点 X 自环」，提示区就毫无来由地弹出一条错误。真想连自环的人不存在
    if (pToNode == pFromPort->nodeItem()) return;

    const QString strFrom = pFromPort->nodeItem()->nodeName();
    const QString strTo = pToNode->nodeName();
    // 20261011 ZJH Q2a 评审（次要 10 升重要）：手拖连线连进锁着的节点同样拒（同 connectWithBind）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return;
    }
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
    // 20260918 ZJH P1「连线即数据」（用户 09-18 对照 XXVision）：连线本身 + 它引起的「输入图键」绑定打成
    // **一个宏**——用户点一次 Ctrl+Z 得到的该是"回到画这根线之前"，而不是"线断了但参数还指着上游"。
    // 绑定要在 ConnectCommand 之后算：imageKeyForUpstream 会沿首前驱链上溯，那条链得先有这条新边才对
    m_pModel->undoStack()->beginMacro(tr("连接 %1 → %2").arg(strFrom, strTo));
    m_pModel->pushCommand(new ConnectCommand(*m_pModel, strFrom, strTo, true));   // 20260914 ZJH M1-T7：先做后记（被拒时上面已经提示并返回）
    bindImageInputAfterConnect(strFrom, strTo);
    m_pModel->undoStack()->endMacro();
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
    // 20260907 ZJH 修复轮 1（C1，Critical）：弹菜单之前无条件收线。拖线途中按右键会走到这里，而模态菜单
    // 会吃掉随后的左键抬起，finishTempWire 永远等不到——临时线于是永远留在场景里跟着光标跑，还会一路吞掉
    // 基类调用让平移/框选全失灵；更糟的是它此刻就在 itemAt 命中范围内（z=3、shape 10px 带），
    // 「删除连线」会把它 delete 掉而 m_pTempWire 不置空，之后 mouseMoveEvent 对已释放对象 setLooseEnd，
    // 再来一次 cancelTempWire 就是 double free。收线放在最前面，这一整串路径一次性掐断
    cancelTempWire();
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
    QAction* pActRunTo = nullptr;   // 20260909 ZJH U1-d Task 3：节点分支的「运行到此」（20260918 起 ▶ 归了单跑，这项只在菜单里）
    QAction* pActRunOnly = nullptr;      // 20260918 ZJH 用户 09-18：「只运行本节点」，与卡片 ▶ 同一条出口
    QAction* pActToggleEnable = nullptr; // 20260918 ZJH 用户 09-18：「停用/启用本节点」
    // 20260914 ZJH M1-T7b：节点整体复制/粘贴 + 多选对齐/分布
    QAction* pActCopyNodes = nullptr;
    QAction* pActPasteNodes = nullptr;
    QMap<QAction*, NodeAlignMode> mapAlign;
    const QStringList lstSelected = selectedNodes();
    const QPointF ptMenuScene = mapToScene(pEvent->pos());   // 粘贴的落点：菜单弹出的地方

    if (pNode) {
        // 20260909 ZJH U1-d Task 3：「运行到此」排在最前面并单独隔开——它是这个菜单里唯一"跑一次"的动作，
        // 其余都是编辑动作（改名/删除/参数），混在一起容易误点。**锁定期不禁用它**：m_bSelectionLocked 挡的是
        // "改动画布内容/选中"（ROI 编辑期改了就提交无门），而本地试跑一不改模型、二不改选中，正是 ROI 编辑
        // 期间用户最想做的事（画完框立刻跑一遍看效果）
        // 20260918 ZJH 用户 09-18「单个节点运行」：两项并列，「只运行本节点」排在前面并与卡片 ▶ 同一条出口——
        // 它是调参时最常点的那个；「运行到此」保留原语义（上游全部重跑），换了参考图/换了图之后要用它
        pActRunOnly = menu.addAction(keys::menuText(tr("只运行本节点"), keys::runOnly()));   // 20260925 ZJH A4：右侧标出按键
        pActRunTo = menu.addAction(keys::menuText(tr("运行到此（含上游）"), keys::runTo()));
        menu.addSeparator();
        // 20260918 ZJH 用户 09-18 节点勾选：与卡片左上角的勾选框同一条出口。菜单里也留一份——
        // 卡片缩得很小时（画布缩放到 30%）那个小方块不好点
        {
            const vision::FlowNode* pModelNodeForEnable = m_pModel ? m_pModel->flow().node(pNode->nodeName()) : nullptr;
            const bool bNowEnabled = !pModelNodeForEnable || pModelNodeForEnable->bEnabled;
            pActToggleEnable = menu.addAction(bNowEnabled ? tr("停用本节点") : tr("启用本节点"));
            m_bMenuEnableTarget = !bNowEnabled;
        }
        menu.addSeparator();
        pActRename = menu.addAction(keys::menuText(tr("重命名"), keys::rename()));
        pActDelete = menu.addAction(keys::menuText(tr("删除"), keys::remove()));
        menu.addSeparator();
        pActCopy = menu.addAction(tr("复制参数"));
        pActPaste = menu.addAction(tr("粘贴参数"));
        // 20260907 ZJH 粘贴只对"复制过 + 同类型"开放：跨类型的参数键根本对不上，与其粘完再报错，不如直接灰掉，
        // 用户一眼就知道这两个节点不是一类。查类型走模型（画布这边的 NodeItem 也存着类型，但以模型为准更可靠）
        const vision::FlowNode* pModelNode = m_pModel->flow().node(pNode->nodeName());
        pActPaste->setEnabled(m_bHasCopied && pModelNode && pModelNode->strType == m_strCopiedType);
        menu.addSeparator();
        // 20260914 ZJH M1-T7b：整节点复制（选中集，未选中就是右键这一张）；粘贴落到菜单弹出处
        pActCopyNodes = menu.addAction(keys::menuText(lstSelected.size() > 1 ? tr("复制 %1 个节点").arg(lstSelected.size()) : tr("复制节点"), keys::copyNodes()));
        pActPasteNodes = menu.addAction(keys::menuText(tr("粘贴节点"), keys::pasteNodes()));
        pActPasteNodes->setEnabled(hasNodeClipboard());
        if (lstSelected.size() >= 2) {
            QMenu* pAlign = menu.addMenu(tr("对齐 %1 个节点").arg(lstSelected.size()));
            for (NodeAlignMode mode : {NodeAlignMode::Left, NodeAlignMode::HCenter, NodeAlignMode::Right,
                                       NodeAlignMode::Top, NodeAlignMode::VCenter, NodeAlignMode::Bottom}) {
                mapAlign.insert(pAlign->addAction(nodeAlignName(mode)), mode);
            }
            pAlign->addSeparator();
            for (NodeAlignMode mode : {NodeAlignMode::DistributeH, NodeAlignMode::DistributeV}) {
                QAction* pAct = pAlign->addAction(nodeAlignName(mode));
                pAct->setEnabled(lstSelected.size() >= 3);   // 两张之间没有"中间"可分
                mapAlign.insert(pAct, mode);
            }
        }
    } else if (pWire) {
        pActDelete = menu.addAction(keys::menuText(tr("删除连线"), keys::remove()));
    } else {
        pActFit = menu.addAction(tr("适配全图"));
        pActLayout = menu.addAction(tr("自动布局"));
        menu.addSeparator();
        pActPasteNodes = menu.addAction(keys::menuText(tr("粘贴节点"), keys::pasteNodes()));   // 20260914 ZJH M1-T7b：空白处也能粘
        pActPasteNodes->setEnabled(hasNodeClipboard());
    }

    QAction* pChosen = menu.exec(pEvent->globalPos());
    pEvent->accept();
    if (!pChosen) return;   // 用户按 Esc 或点到菜单外面：什么都不做

    // 20260914 ZJH M1-T7b：整节点复制/粘贴与对齐——先于下面那串既有分支判断，各自处理完就返回
    if (pActCopyNodes && pChosen == pActCopyNodes) {
        if (lstSelected.isEmpty() && pNode) selectNode(pNode->nodeName());   // 右键的那张没被选中：复制它自己
        copySelection();
        return;
    }
    if (pActPasteNodes && pChosen == pActPasteNodes) {
        pasteFromClipboard(&ptMenuScene);
        return;
    }
    if (mapAlign.contains(pChosen)) {
        alignSelection(mapAlign.value(pChosen));
        return;
    }

    if (pChosen == pActRunOnly && pNode) {
        emit runOnlyNodeRequested(pNode->nodeName());   // 20260918 ZJH 用户 09-18：与卡片 ▶ 同一条出口
    } else if (pChosen == pActToggleEnable && pNode) {
        // 20260918 ZJH 用户 09-18 节点勾选：与卡片上的勾选框走同一套（命令 + 重画 + 播报），不另开一条写路径
        // 20260925 ZJH A4：那「同一套」原先是在这里又抄了一遍，现在真的是同一个函数
        setNodeEnabledInteractive(pNode->nodeName(), m_bMenuEnableTarget);
    } else if (pChosen == pActRunTo && pNode) {
        emit runToNodeRequested(pNode->nodeName());   // 20260909 ZJH U1-d Task 3：上游全部重跑那一路
    } else if (pChosen == pActRename && pNode) {
        promptRename(pNode->nodeName());
    } else if (pChosen == pActDelete && pNode) {
        // 20260907 ZJH 走和 Delete 键同一条路：先补两个前置检查（锁定、模型在），再复用 removeNodeInternal
        if (m_bSelectionLocked) {
            emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));
        } else if (const QString strWhy = nodeLockReason(pNode->nodeName()); !strWhy.isEmpty()) {
            emit rejected(strWhy);   // 20261011 ZJH Q2a-T11 节点结构锁
        } else {
            const QString strDeleted = pNode->nodeName();   // 20260927 ZJH ②：删完点名引用者要用（删之后 pNode 已析构）
            const QHash<QString, QStringList> mapDeleted = deletedRefNames({strDeleted});   // 20260927 ZJH ② 复查 C11：删之前收方案名
            if (removeNodeInternal(strDeleted, nullptr)) {
                emit modelChanged();
                reportDanglingAfterDelete(mapDeleted);
            }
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
        // 20260907 ZJH 修复轮 1（I4）：锁定期拒绝自动布局。它会把每个节点挪到新坐标并整体 rebuildScene()，
        // 而 ROI 浮层是按"节点此刻在屏幕上的位置"叠上去的——场景在它底下被换掉，浮层就悬在一个空位上，
        // 用户对着错误的位置画完框再提交，配方直接被写坏
        if (m_bSelectionLocked) {
            emit rejected(tr("正在编辑 ROI，已锁定，无法自动布局"));
            return;
        }
        // 20260907 ZJH 自动布局只改坐标，节点与边一个不动，但坐标是逐个节点改的，与其挨个 setPos 同步，
        // 不如整体重建一次场景——重建路径本来就要维护（setModel 也走它），少一条平行代码就少一处会走样的地方
        m_pModel->pushCommand(new AutoLayoutCommand(*m_pModel));   // 20260914 ZJH M1-T7：经命令排（撤销逐个挪回）
        rebuildScene();
        emit modelChanged();
    }
}

void FlowCanvas::selectAll() {
    // 20260914 ZJH M1-T7：Ctrl+A。锁定期不动选中（那正是这把锁的语义）。QSignalBlocker 同 deleteSelection 的理由：
    // 逐个 setSelected 会让场景发 N 次 selectionChanged，末尾手工播报一次最终结果即可
    if (m_bSelectionLocked || !scene()) return;
    {
        const QSignalBlocker blocker(scene());
        for (NodeItem* pNode : m_mapNodes) pNode->setSelected(true);
    }
    viewport()->update();
    onSelectionChanged();
}

QStringList FlowCanvas::selectedNodes() const {
    QStringList lst;
    if (!scene()) return lst;
    // 20260914 ZJH 按 m_mapNodes 的顺序（节点名字典序）给，而不是 selectedItems() 的顺序——后者随点选顺序变，
    // 复制/粘贴出来的名字顺序要稳定
    for (auto it = m_mapNodes.cbegin(); it != m_mapNodes.cend(); ++it) {
        if (it.value()->isSelected()) lst << it.key();
    }
    return lst;
}

void FlowCanvas::copySelection() {
    if (!m_pModel) return;
    const QStringList lst = selectedNodes();
    if (lst.isEmpty()) { emit hinted(tr("先选中要复制的节点")); return; }
    // 20260926 ZJH D1-A1：拷**有效**参数——草稿对已有节点是装载时的旧值，面板后来调过的拷不到，粘出来的新节点带着旧参数
    const QByteArray baData = encodeFlowNodes(m_pModel->effectiveFlow(), lst);
    if (baData.isEmpty()) return;
    auto* pMime = new QMimeData;   // 所有权交给剪贴板
    pMime->setData(QLatin1String(kMimeFlowNodes), baData);
    QApplication::clipboard()->setMimeData(pMime);
    emit hinted(tr("已复制 %1 个节点（含参数），Ctrl+V 粘贴，跨工位也行").arg(lst.size()));
}

bool FlowCanvas::hasNodeClipboard() const {
    const QMimeData* pMime = QApplication::clipboard()->mimeData();
    return pMime && pMime->hasFormat(QLatin1String(kMimeFlowNodes));
}

void FlowCanvas::pasteFromClipboard(const QPointF* pAtScene) {
    if (!m_pModel) return;
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法粘贴")); return; }
    const QMimeData* pMime = QApplication::clipboard()->mimeData();
    if (!pMime || !pMime->hasFormat(QLatin1String(kMimeFlowNodes))) { emit hinted(tr("剪贴板里没有节点")); return; }
    const QByteArray baData = pMime->data(QLatin1String(kMimeFlowNodes));
    // 20260914 ZJH 落点：给了场景点就把整组的左上角挪到那里；没给（Ctrl+V）就原位偏移 (40,40)——紧贴原件右下，
    // 一眼看出"这是刚粘出来的那份"，又不完全盖住原件
    double dOffX = 40, dOffY = 40;
    if (pAtScene) {
        QVector<vision::FlowNode> vecNodes;
        QString strErr;
        if (decodeFlowNodes(baData, &vecNodes, nullptr, &strErr) && !vecNodes.isEmpty()) {
            double dMinX = vecNodes[0].dPosX, dMinY = vecNodes[0].dPosY;
            for (const vision::FlowNode& n : vecNodes) { dMinX = std::min(dMinX, n.dPosX); dMinY = std::min(dMinY, n.dPosY); }
            dOffX = pAtScene->x() - dMinX;
            dOffY = pAtScene->y() - dMinY;
        }
    }
    const QStringList lstNew = pasteFlowNodes(*m_pModel, baData, dOffX, dOffY);
    if (lstNew.isEmpty()) { emit rejected(tr("剪贴板里的节点数据坏了，没有粘贴")); return; }
    rebuildScene();   // 粘出来的是一组节点加连线，整体按模型重建最省事（同撤销/自动布局）
    {
        const QSignalBlocker blocker(scene());
        scene()->clearSelection();
        for (const QString& strName : lstNew) if (NodeItem* pItem = m_mapNodes.value(strName, nullptr)) pItem->setSelected(true);
    }
    viewport()->update();
    onSelectionChanged();
    emit modelChanged();
    emit hinted(tr("已粘贴 %1 个节点：%2").arg(lstNew.size()).arg(lstNew.join(tr("、"))));
}

void FlowCanvas::alignSelection(NodeAlignMode mode) {
    if (!m_pModel) return;
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法对齐")); return; }
    const QStringList lst = selectedNodes();
    QVector<QPointF> vecPos;
    for (const QString& strName : lst) {
        const vision::FlowNode* pNode = m_pModel->flow().node(strName);
        vecPos.push_back(pNode ? QPointF(pNode->dPosX, pNode->dPosY) : QPointF());
    }
    const QVector<QPointF> vecNew = alignPositions(vecPos, NodeItem::kNodeW, NodeItem::kHeadH + NodeItem::kBodyH, mode);
    int nChanged = 0;
    for (int i = 0; i < vecPos.size(); ++i) if (vecNew[i] != vecPos[i]) ++nChanged;
    if (nChanged == 0) { emit hinted(tr("已经是%1了").arg(nodeAlignName(mode))); return; }
    // 20260914 ZJH 一步宏：Ctrl+Z 一次全回去。命令走正常用法（redo 挪模型），挪完整体重建场景
    m_pModel->undoStack()->beginMacro(nodeAlignName(mode));
    for (int i = 0; i < vecPos.size(); ++i) {
        if (vecNew[i] == vecPos[i]) continue;
        m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, lst[i], vecPos[i].x(), vecPos[i].y(), vecNew[i].x(), vecNew[i].y()));
    }
    m_pModel->undoStack()->endMacro();
    rebuildScene();
    {
        const QSignalBlocker blocker(scene());
        for (const QString& strName : lst) if (NodeItem* pItem = m_mapNodes.value(strName, nullptr)) pItem->setSelected(true);
    }
    viewport()->update();
    onSelectionChanged();
    emit modelChanged();
}

void FlowCanvas::deleteNode(const QString& strName) {
    if (!m_pModel) return;
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法删除")); return; }
    if (const QString strWhy = nodeLockReason(strName); !strWhy.isEmpty()) { emit rejected(strWhy); return; }   // 20261011 ZJH Q2a-T11 节点结构锁
    const QHash<QString, QStringList> mapDeleted = deletedRefNames({strName});   // 20260927 ZJH ② 复查 C11：删之前收方案名
    {
        const QSignalBlocker blocker(scene());   // 同 deleteSelection：中途的 selectionChanged 会报一个马上要没的节点
        if (!removeNodeInternal(strName, nullptr)) return;   // 不在画布上：无事可做
    }
    viewport()->update();
    onSelectionChanged();
    emit modelChanged();
    reportDanglingAfterDelete(mapDeleted);   // 20260927 ZJH ②
}

void FlowCanvas::renameNodeInteractive(const QString& strName) {
    if (!m_pModel || !m_mapNodes.contains(strName)) return;
    promptRename(strName);   // 锁定检查与重名拒绝都在它里面
}

void FlowCanvas::setNodeEnabledInteractive(const QString& strName, bool bEnabled) {
    if (!m_pModel) return;
    // 20260925 ZJH 锁定期（ROI 编辑中）拒绝：场景在浮层底下被改，框会画到错的位置上（与删除/撤销同一条理由）
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法停用/启用节点")); return; }
    if (const QString strWhy = nodeLockReason(strName); !strWhy.isEmpty()) { emit rejected(strWhy); return; }   // 20261011 ZJH Q2a-T11 节点结构锁
    const vision::FlowNode* pNode = m_pModel->flow().node(strName);
    if (!pNode) return;                        // 名字不在草稿里（清单与画布刚好不同步的一瞬间）：不凭空造节点
    if (pNode->bEnabled == bEnabled) return;   // 值没变：不记一条空撤销，也不播报
    const QString strType = pNode->strType;    // 20260927 ZJH ④：先拷出来——下面推命令会改模型，不再碰这个指针
    m_pModel->pushCommand(new SetNodeEnabledCommand(*m_pModel, strName, bEnabled));
    // 只重画这一张卡片而不是整个 rebuildScene()：停用不改拓扑，重建会清掉选中与临时线（09-18 那条理由）
    if (NodeItem* pItem = m_mapNodes.value(strName, nullptr)) pItem->setNodeEnabled(bEnabled);
    // 20260927 ZJH ④：停用判定 / 条件的后果当场说清（勾选框一点就生效，后果不在卡片上）——
    // 判定：用户 09-27 裁定停用即每件判不合格；条件：停用 = 关门，它后面那一支整支不适用（不是「不判断、全放行」）
    if (!bEnabled && strType == QLatin1String("Judge")) {
        emit hinted(tr("已停用判定「%1」：停用判定时工位每件判不合格——要临时不判某一项，改判定的参与项").arg(strName));
    } else if (!bEnabled && strType == QLatin1String("Condition")) {
        emit hinted(tr("已停用条件「%1」：它后面那一支每件都不跑（记「不适用」）").arg(strName));
    }
    emit nodeEnableToggled(strName, bEnabled);
    emit modelChanged();
}

bool FlowCanvas::reorderInChain(const QString& strName, bool bUp) {
    if (!m_pModel) return false;
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法调整顺序")); return false; }
    if (const QString strWhy = nodeLockReason(strName); !strWhy.isEmpty()) { emit rejected(strWhy); return false; }   // 20261011 ZJH Q2a-T11 换位会改它的连线
    ReorderPlan plan;
    QString strErr;
    if (!planSwapInChain(m_pModel->flow(), strName, bUp, &plan, &strErr)) { emit rejected(strErr); return false; }
    // 20260914 ZJH 一步宏：换边（20260927 ZJH P4-R2 起逐对原位替换，每一步的中间态都无环），再把两张卡片的坐标也互换，画布上看得出顺序变了
    const vision::FlowNode* pA = m_pModel->flow().node(strName);
    const vision::FlowNode* pB = m_pModel->flow().node(plan.strOther);
    const QPointF ptA = pA ? QPointF(pA->dPosX, pA->dPosY) : QPointF();
    const QPointF ptB = pB ? QPointF(pB->dPosX, pB->dPosY) : QPointF();
    // 20260927 ZJH P4：换位之后输入图跟着换（与连线绑定、删线改绑同一规则）。原先只换线不换参数：线画的是新顺序，
    // 各节点读的还是旧上游——A、B 都是预处理时，换完的顺序在画布上看着对，实际执行的图像处理顺序一点没变，而且不报错。
    // 换位**之前**按有效流程算好（草稿对已有节点是装载时的旧值）；旧有效值也此刻取好传进命令，跨过一次应用再撤销时写回它
    QVector<QPair<QString, QString>> vecRebind;   // <节点, 新图键>
    QHash<QString, QVariant> mapOldEff;           // 节点 → 改绑前的有效 imageFrom（没写按规格缺省：跨应用撤销要写得回去）
    if (m_pRegistry) {
        const vision::Flow flowEff = m_pModel->effectiveFlow();
        vecRebind = rebindAfterReorder(flowEff, *m_pRegistry, plan.vecRemove, plan.vecAdd);
        for (const auto& pr : vecRebind) {
            if (const vision::FlowNode* pNode = flowEff.node(pr.first)) mapOldEff.insert(pr.first, effectiveImageFrom(*m_pRegistry, *pNode));
        }
    }
    m_pModel->undoStack()->beginMacro((bUp ? tr("上移「%1」") : tr("下移「%1」")).arg(strName));
    // 20260927 ZJH P4-R2：删边与加边一一对应（P→A 换 P→B、A→B 换 B→A、B→S 换 A→S），逐对**原位**替换，各节点前驱的先后不变——
    // 原先先删后追加，汇合节点的首前驱会变成不相干的旁支（连线绑定与运行时位姿基准都沿首前驱继承）。
    // 两边条数对不上（FlowReorder 出的计划不会这样，防御）才退回先删后加
    if (plan.vecRemove.size() == plan.vecAdd.size()) {
        for (qsizetype i = 0; i < plan.vecRemove.size(); ++i) m_pModel->pushCommand(new ReplaceEdgeCommand(*m_pModel, plan.vecRemove[i], plan.vecAdd[i]));
    } else {
        for (const vision::FlowEdge& e : plan.vecRemove) m_pModel->pushCommand(new DisconnectCommand(*m_pModel, e.strFrom, e.strTo));
        for (const vision::FlowEdge& e : plan.vecAdd) {
            auto* pConn = new ConnectCommand(*m_pModel, e.strFrom, e.strTo);
            pConn->setBranch(e.strBranch);   // 20261011 ZJH Q2d 评审 B-C1：分支标记照计划（默认支不能变成条件支）
            m_pModel->pushCommand(pConn);
        }
    }
    // 改绑与换线同在一个宏里：一次 Ctrl+Z 把线和输入图一起还原
    for (const auto& pr : vecRebind) m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, pr.first, pr.second, mapOldEff.value(pr.first)));
    if (pA && pB) {
        m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, strName, ptA.x(), ptA.y(), ptB.x(), ptB.y()));
        m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, plan.strOther, ptB.x(), ptB.y(), ptA.x(), ptA.y()));
    }
    m_pModel->undoStack()->endMacro();
    rebuildScene();
    selectNode(strName);
    emit modelChanged();
    QString strHint = (bUp ? tr("「%1」已移到「%2」之前") : tr("「%1」已移到「%2」之后")).arg(strName, plan.strOther);
    if (!vecRebind.isEmpty()) strHint += tr("，%1 个节点的输入图跟着换了").arg(vecRebind.size());   // 20260927 ZJH P4：参数变了要说出来
    emit hinted(strHint);
    return true;
}

// 20261029 ZJH P3 终审修 F2：见头文件
int FlowCanvas::takeOverSuccessors(const QString& strFrom, const QString& strNew, int* pRebound) {
    if (pRebound) *pRebound = 0;   // 20261029 ZJH 先当没改绑
    if (!m_pModel) return 0;       // 20261029 ZJH 防御：没有模型
    const vision::FlowNode* pFrom = m_pModel->flow().node(strFrom);   // 20261029 ZJH 锚点
    // 20261029 ZJH 锚点不在 / 是条件：不接管（条件后面新开一支，接哪一支在工作区里挑）
    if (!pFrom || pFrom->strType == QLatin1String("Condition")) return 0;   // i18n: skip（类型名）
    QVector<vision::FlowEdge> vecRemove;   // 20261029 ZJH 要换掉的 A→B
    QVector<vision::FlowEdge> vecAdd;      // 20261029 ZJH 换成的 新→B（与上一表逐个对应）
    QSet<QString> setTo;                   // 20261029 ZJH 已收的后继（配方可能带重复边：一个后继只接管一次）
    for (const vision::FlowEdge& e : m_pModel->flow().edges) {   // 20261029 ZJH 逐条看边
        // 20261029 ZJH 只要锚点的普通出线；新工具自己那条、条件的支不算
        if (e.strFrom != strFrom || e.strTo == strNew || !e.strBranch.isEmpty() || setTo.contains(e.strTo)) continue;
        if (!nodeLockReason(e.strTo).isEmpty()) continue;   // 20261029 ZJH 连进锁着的节点（卡槽、阶段门、定位节点）：留在锚点上
        setTo.insert(e.strTo);   // 20261029 ZJH 记下这个后继
        vecRemove.push_back(e);  // 20261029 ZJH 换掉 A→B
        vision::FlowEdge eNew;   // 20261029 ZJH 新→B
        eNew.strFrom = strNew;   // 20261029 ZJH 源 = 新工具
        eNew.strTo = e.strTo;    // 20261029 ZJH 目标 = 原来的后继
        vecAdd.push_back(eNew);  // 20261029 ZJH 记下要换成的边
    }
    if (vecRemove.isEmpty()) return 0;   // 20261029 ZJH 锚点没有可接管的后继（插在末尾）
    // 20261029 ZJH 后继的输入图：换线之前按有效流程算好（与上移 / 下移同一函数）；旧有效值此刻取好传进命令（跨一次应用再撤销时写回它）
    QVector<QPair<QString, QString>> vecRebind;   // 20261029 ZJH <节点, 新图键>
    QHash<QString, QVariant> mapOldEff;           // 20261029 ZJH 节点 → 改绑前的有效输入图
    if (m_pRegistry) {   // 20261029 ZJH 有注册表才算得出谁吃图、谁出图
        const vision::Flow flowEff = m_pModel->effectiveFlow();   // 20261029 ZJH 草稿拓扑 + 方案参数（新工具与 A→新 已在里面）
        vecRebind = rebindAfterReorder(flowEff, *m_pRegistry, vecRemove, vecAdd);   // 20261029 ZJH 换线之后谁的输入图要改、改成什么
        for (const auto& pr : vecRebind) {   // 20261029 ZJH 每个要改的：取它此刻的有效输入图
            if (const vision::FlowNode* pNode = flowEff.node(pr.first)) mapOldEff.insert(pr.first, effectiveImageFrom(*m_pRegistry, *pNode));   // 20261029 ZJH 记旧值
        }
    }
    // 20261029 ZJH 逐条原位换线（后继的前驱下标不动），再改绑输入图——都进调用方的宏，一次 Ctrl+Z 连插入一起撤
    for (qsizetype i = 0; i < vecRemove.size(); ++i) m_pModel->pushCommand(new ReplaceEdgeCommand(*m_pModel, vecRemove[i], vecAdd[i]));   // 20261029 ZJH 换线
    for (const auto& pr : vecRebind) m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, pr.first, pr.second, mapOldEff.value(pr.first)));   // 20261029 ZJH 改绑
    if (pRebound) *pRebound = static_cast<int>(vecRebind.size());   // 20261029 ZJH 改了几个后继的输入图
    return static_cast<int>(vecRemove.size());                       // 20261029 ZJH 接管了几条
}

bool FlowCanvas::connectWithBind(const QString& strFrom, const QString& strTo) {
    if (!m_pModel) return false;
    // 20261011 ZJH Q2a 评审（次要 10 升重要）：连进锁着的节点（卡槽、阶段门、定位节点）多一个前驱——「或」汇合下门就管不住它了
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return false;
    }
    // 20260927 ZJH P4：与手拖连线（onPortReleased 那段）同一条路：先试连，被拒就提示、草稿不变；连上再「先做后记」进撤销栈，
    // 输入图绑定在连线之后算（imageKeyForUpstream 要沿含这条新边的链上溯），两者一个宏
    QString strErr;
    if (!m_pModel->connect(strFrom, strTo, &strErr)) {
        emit rejected(strErr);
        return false;
    }
    m_pModel->undoStack()->beginMacro(tr("连接 %1 → %2").arg(strFrom, strTo));
    m_pModel->pushCommand(new ConnectCommand(*m_pModel, strFrom, strTo, true));   // 已经连上：第一次 redo 跳过
    bindImageInputAfterConnect(strFrom, strTo);
    m_pModel->undoStack()->endMacro();
    return true;
}

bool FlowCanvas::connectPlain(const QString& strFrom, const QString& strTo, std::function<bool()> fnKeepOnUndo) {
    if (!m_pModel) return false;   // 20261011 ZJH 防御
    // 20261011 ZJH 连进锁着的节点（卡槽、阶段门、定位节点）一律拒（同 connectWithBind）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return false;
    }
    QString strErr;   // 20261011 ZJH 成环 / 重复 / 不存在的原因
    if (!m_pModel->connect(strFrom, strTo, &strErr)) {
        emit rejected(strErr);
        return false;
    }
    auto* pCmd = new ConnectCommand(*m_pModel, strFrom, strTo, true);   // 20261011 ZJH 已经连上：第一次 redo 跳过（边加在末尾，不改目标已有的第一个前驱）
    if (fnKeepOnUndo) pCmd->setKeepOnUndo(std::move(fnKeepOnUndo));     // 20261011 ZJH Q2b 评审 I6：撤销时还有人读就不拆
    m_pModel->pushCommand(pCmd);
    rebuildScene();          // 20261011 ZJH 图元跟上（藏着的画布也要对：它是选中来源）
    emit modelChanged();     // 20261011 ZJH 改了就生效：排同步
    return true;
}

bool FlowCanvas::connectBranch(const QString& strGate, const QString& strTo, const QString& strBranch) {
    if (!m_pModel) return false;   // 20261011 ZJH 防御
    // 20261011 ZJH 连进锁着的节点（卡槽、阶段门、定位节点）一律拒（同 connectPlain）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return false;
    }
    QString strErr;   // 20261011 ZJH 拒绝原因
    if (m_pModel->edgeIndex(strGate, strTo) >= 0) {
        // 20261011 ZJH 已连着另一支：原位改挂（下标不动 = 首前驱不变），一条命令一步撤销
        if (m_pModel->edgeBranch(strGate, strTo) == strBranch) {
            emit rejected(tr("「%1」→「%2」已经是这一支").arg(strGate, strTo));
            return false;
        }
        m_pModel->pushCommand(new SetEdgeBranchCommand(*m_pModel, strGate, strTo, strBranch));   // 20261011 ZJH redo 当场改；改不上自己作废
        if (m_pModel->edgeBranch(strGate, strTo) != strBranch) {
            emit rejected(tr("没改成：%1 → %2").arg(strGate, strTo));
            return false;
        }
    } else {
        if (!m_pModel->connect(strGate, strTo, &strErr)) {   // 20261011 ZJH 成环 / 不存在
            emit rejected(strErr);
            return false;
        }
        if (!strBranch.isEmpty() && !m_pModel->setEdgeBranch(strGate, strTo, strBranch, &strErr)) {
            m_pModel->disconnect(strGate, strTo);   // 20261011 ZJH 标记打不上（起点不是条件）：整条撤掉，不留半截
            emit rejected(strErr);
            return false;
        }
        auto* pCmd = new ConnectCommand(*m_pModel, strGate, strTo, true);   // 20261011 ZJH 已经连上：第一次 redo 跳过
        pCmd->setBranch(strBranch);                                          // 20261011 ZJH 撤销后重做照样连成这一支
        m_pModel->pushCommand(pCmd);
    }
    rebuildScene();        // 20261011 ZJH 图元跟上（藏着的画布也要对：它是选中来源）
    emit modelChanged();   // 20261011 ZJH 改了就生效：排同步
    return true;
}

bool FlowCanvas::disconnectEdge(const QString& strFrom, const QString& strTo) {
    if (!m_pModel) return false;   // 20261011 ZJH 防御
    if (m_pModel->edgeIndex(strFrom, strTo) < 0) {
        emit rejected(tr("「%1」与「%2」之间没有连线").arg(strFrom, strTo));
        return false;
    }
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));
        return false;
    }
    // 20261011 ZJH 连进锁着节点的线是结构（同 deleteWire）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);
        return false;
    }
    disconnectWithRebind(strFrom, strTo);   // 20261011 ZJH 与右键删线同一条路：经命令断、连带改绑下游输入图
    rebuildScene();                         // 20261011 ZJH 图元跟上
    emit modelChanged();
    return true;
}

// ---------------------------------------------------------------- 背景

void FlowCanvas::drawBackground(QPainter* pPainter, const QRectF& rcExposed) {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20261004 ZJH 用户 10-04「主题是白色的时候画布也要变成白色」：原来借 colorImageBg（图像区按设计永远是暗的），
    // 浅色主题下画布也跟着黑。改用画布自己的令牌：深色主题取原值，浅色主题浅灰底
    pPainter->fillRect(rcExposed, t.colorCanvasBg);

    const double dScale = transform().m11();
    // 20260907 ZJH 缩得太小时网点会密到糊成一片噪声（16px 的间距在 0.3× 下只剩不到 5 个屏幕像素），
    // 而且点数按缩放的平方增长，纯属白烧 CPU。直接不画，底色本身已经够交代"这是画布"
    if (dScale < kGridMinScale) return;

    pPainter->save();
    pPainter->setRenderHint(QPainter::Antialiasing, false);   // 1px 网点开抗锯齿只会糊成一团灰，反而看不清
    QPen penDot(t.colorCanvasLine);   // 20261004 ZJH 网点跟画布令牌（深色主题取 P3-a 之前 colorBorder 的值 #2A3140；P3-a 边框加深后两者不再同值）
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
