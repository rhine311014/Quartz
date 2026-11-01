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

// 20261031 ZJH 构造：建场景、设缺省手势与锚点、接选中变化与主题切换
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
    m_pCycleTimer->setSingleShot(true);  // 20261031 ZJH 只响一次
    connect(m_pCycleTimer, &QTimer::timeout, this, &FlowCanvas::clearCycleHighlight);  // 20261031 ZJH 到点关掉成环红框
    connect(scene(), &QGraphicsScene::selectionChanged, this, &FlowCanvas::onSelectionChanged);  // 20261031 ZJH 场景选中变化转到本类处理
    // 20260907 ZJH 主题切换：图元的颜色都是 paint 时现取令牌，所以这里只要让它们全部重画一遍即可，无缓存需要失效
    connect(&Theme::instance(), &Theme::changed, this, [this] { repaintTheme(); });
}

// 20261031 ZJH 析构：先断开场景到本类的连接，再在屏蔽信号下清空场景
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
        pScene->clear();                        // 20261031 ZJH 清空场景，删掉全部图元
    }
    m_mapNodes.clear();                      // 图元已随场景清空，指针不再有效——清掉以免基类析构期间任何路径再碰到
    m_vecWires.clear();                      // 20261031 ZJH 连线表同理
}

// ---------------------------------------------------------------- 模型接线与重建

// 20261031 ZJH 接上画布模型并按它重建场景，模型不归本类所有
void FlowCanvas::setModel(FlowCanvasModel* pModel) {
    m_pModel = pModel;  // 20261031 ZJH 记下模型，不拥有
    // 20260907 ZJH 换模型 = 换工位或换方案，上一份的运行态数据一律作废：不清的话新工位里恰好同名的节点
    // 会顶着别的工位上一轮的 OK/NG 颜色显示，那是彻头彻尾的假信息
    m_mapBriefs.clear();
    rebuildScene();  // 20261031 ZJH 按新模型全量重建
}

// 20260928 ZJH ⑤b P3e（设计修订 v2 R12）：逐个检测区的外框图元——虚线圆角框 + 框上沿一行标题「逐个检测：形状匹配（最多 6 个）」。
// 只作辅助：颜色在 paint 时现取主题令牌（换肤时 repaintTheme 的 update() 就够）；压在卡片与连线之下；不接鼠标——
// 点在框上等于点在画布空白处，框选、平移照常；区有体检错误时红虚线、标题补「没生效」
class InstanceFrameItem : public QGraphicsItem {
public:
    static constexpr double kTitleH = 18.0;   // 标题那一行的高（画在框上沿之外）
    // 20261031 ZJH 构造：记下标题与是否合法，垫在卡片下面、不接鼠标，并按主题字体量好标题宽
    InstanceFrameItem(const QString& strTitle, bool bValid) : m_strTitle(strTitle), m_bValid(bValid) {
        setZValue(-1.0);                           // 卡片与连线都在 0 层：外框垫在下面
        setAcceptedMouseButtons(Qt::NoButton);     // 鼠标穿过去
        const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题令牌
        m_dTitleW = QFontMetricsF(QFont(t.strFontFamily, qMax(7, t.nFontPt - 1))).horizontalAdvance(m_strTitle) + 8.0;   // 包围盒要装得下标题
    }
    // 20261031 ZJH 设外框矩形，没变就不动
    void setFrameRect(const QRectF& rc) {
        if (rc == m_rc) return;   // 拖动时每像素都来：没变不重算
        prepareGeometryChange();   // 包围盒变了必须先通知场景，否则残影
        m_rc = rc;                 // 20261031 ZJH 记下新矩形
    }
    // 20261031 ZJH 包围盒：框加上沿之外的标题行，再留描边余量
    QRectF boundingRect() const override {
        const QRectF rcTitle(m_rc.left(), m_rc.top() - kTitleH, m_dTitleW, kTitleH);  // 20261031 ZJH 标题那一行的矩形
        return m_rc.united(rcTitle).adjusted(-2.0, -2.0, 2.0, 2.0);   // 描边半宽 + 余量
    }
    // 20261031 ZJH 画虚线圆角框与上沿标题，区有错时用 NG 文字色
    void paint(QPainter* pPainter, const QStyleOptionGraphicsItem*, QWidget*) override {
        const ThemeTokens& t = Theme::instance().tokens();            // 20261031 ZJH 当前主题令牌
        pPainter->setRenderHint(QPainter::Antialiasing, true);        // 20261031 ZJH 开抗锯齿
        pPainter->setBrush(Qt::NoBrush);  // 20261031 ZJH 框内不填充
        // 20261031 ZJH 合法时强调色细虚线，有错时 NG 文字色粗一点的虚线
        pPainter->setPen(QPen(m_bValid ? t.colorAccent : t.colorNgText, m_bValid ? 1.2 : 1.6, Qt::DashLine));
        pPainter->drawRoundedRect(m_rc, t.nRadiusLg, t.nRadiusLg);   // 20261028 ZJH P3-i（审核 V10）：群组虚线框圆角取令牌「大」档（原 8；框住圆角「中」档的节点卡片）
        pPainter->setFont(QFont(t.strFontFamily, qMax(7, t.nFontPt - 1)));  // 20261031 ZJH 标题字比正文小一号
        pPainter->setPen(m_bValid ? t.colorTextDim : t.colorNgText);        // 20261031 ZJH 标题字色
        // 20261031 ZJH 标题画在框上沿之外，左对齐
        pPainter->drawText(QRectF(m_rc.left() + 4.0, m_rc.top() - kTitleH, m_dTitleW, kTitleH), Qt::AlignLeft | Qt::AlignVCenter, m_strTitle);
    }
private:
    QString m_strTitle;       // 标题
    bool    m_bValid = true;  // 区没有体检错误
    double  m_dTitleW = 0.0;  // 标题宽（构造时按当前主题字体量）
    QRectF  m_rc;             // 框（场景坐标）
};

// 20261031 ZJH 按有效流程重算逐个检测区：给卡片设角色，重建外框
void FlowCanvas::refreshRegionFrames(const vision::Flow& flowEff) {
    // 20260928 ZJH ⑤b P3e：旧外框整个换掉（区随改参 / 连线变，重算比增量改简单；几个图元，代价可忽略）
    for (const RegionFrame& rf : m_vecRegionFrames) delete rf.pItem;   // 析构时自己从场景里摘掉
    m_vecRegionFrames.clear();  // 20261031 ZJH 清空外框表
    // 先算好每个节点的角色再一次性设：先全设 None 再设回来会让每张卡片白重排两次
    QHash<QString, QPair<NodeItem::InstanceRole, bool>> mapRole;   // 节点 → (角色, 区合法)
    vision::InstanceRegions regions;  // 20261031 ZJH 算出的逐个检测区
    if (m_pRegistry && scene()) {     // 20261031 ZJH 有注册表与场景才算区
        QString strErr;               // 20261031 ZJH 拓扑序失败原因，这里不用
        const QStringList lstTopo = vision::Flow::topoOrder(flowEff, &strErr);  // 20261031 ZJH 流程的拓扑序
        if (lstTopo.size() == flowEff.nodes.size()) {   // 成环：算不出区（体检另报成环），全部当没有区
            // 20261031 ZJH 按拓扑序与实例类型信息算区
            regions = vision::computeInstanceRegions(flowEff, lstTopo, vision::instanceTypeInfoFor(*m_pRegistry));
        }
    }
    for (const vision::InstanceRegion& reg : regions.vecRegions) {  // 20261031 ZJH 逐个区
        mapRole.insert(reg.strSource, {NodeItem::InstanceRole::Source, reg.bValid});  // 20261031 ZJH 源节点的角色
        // 20261031 ZJH 区内成员的角色
        for (const QString& strMember : reg.lstMembers) mapRole.insert(strMember, {NodeItem::InstanceRole::Member, reg.bValid});
    }
    for (auto it = m_mapNodes.begin(); it != m_mapNodes.end(); ++it) {                // 20261031 ZJH 逐张卡片设角色
        const auto pr = mapRole.value(it.key(), {NodeItem::InstanceRole::None, true});  // 20261031 ZJH 不在任何区里的当作无角色
        it.value()->setInstanceRole(pr.first, pr.second);  // 20261031 ZJH 设角色与区是否合法
    }
    // 外框：区里有节点才画（区是空的只剩源的徽标，体检另有提醒）
    for (const vision::InstanceRegion& reg : regions.vecRegions) {
        if (reg.lstMembers.isEmpty()) continue;  // 20261031 ZJH 区里没有成员就不画框
        const vision::FlowNode* pSrcNode = flowEff.node(reg.strSource);  // 20261031 ZJH 区的源节点
        // 20261031 ZJH 源最多找几个，写进框标题
        const int nMax = pSrcNode ? vision::effectiveRefValue(pSrcNode->strType, pSrcNode->params, QStringLiteral("numMatches"), m_pRegistry).toInt() : 0;
        // 20261031 ZJH 建外框图元，标题写源名、最多个数与是否生效
        auto* pFrame = new InstanceFrameItem(instanceFrameTitle(reg.strSource, nMax, reg.bValid), reg.bValid);
        scene()->addItem(pFrame);  // 20261031 ZJH 加进场景
        m_vecRegionFrames.push_back({pFrame, reg.lstMembers});  // 20261031 ZJH 记下外框与它框住的节点
    }
    layoutRegionFrames();          // 20261031 ZJH 按卡片当前位置摆外框
}

// 20261031 ZJH 外框跟着区内卡片重摆：取包围盒外扩 10 像素
void FlowCanvas::layoutRegionFrames() {
    // 20260928 ZJH ⑤b P3e：框 = 区内卡片的包围盒外扩 10px（标题画在框上沿之外）
    for (const RegionFrame& rf : m_vecRegionFrames) {
        QRectF rcUnion;  // 20261031 ZJH 区内卡片的包围盒
        for (const QString& strMember : rf.lstMembers) {  // 20261031 ZJH 逐个成员
            const NodeItem* pNode = m_mapNodes.value(strMember, nullptr);  // 20261031 ZJH 取它的卡片
            if (!pNode) continue;  // 20261031 ZJH 卡片不在就跳过
            // 20261031 ZJH 合并进包围盒
            rcUnion = rcUnion.isNull() ? pNode->sceneBoundingRect() : rcUnion.united(pNode->sceneBoundingRect());
        }
        if (!rcUnion.isNull()) rf.pItem->setFrameRect(rcUnion.adjusted(-10.0, -10.0, 10.0, 10.0));  // 20261031 ZJH 有卡片才设框
    }
}

// 20261031 ZJH 按有效流程重挂卡片角标：本配方尚未设定、引用体检的错误与提醒、逐个检测区
void FlowCanvas::refreshNodeBadges() {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    // 20260926 ZJH D1-A1：「本配方尚未设定」角标按**有效** extra 挂。草稿里的 extra 是装载时的：面板改参时 setParam 撤掉了
    // 方案里的标记，草稿不知道，角标原先一直挂到下次重载。整份有效流程只算一次
    const vision::Flow flowEff = m_pModel->effectiveFlow();
    for (auto it = m_mapNodes.begin(); it != m_mapNodes.end(); ++it) {  // 20261031 ZJH 逐张卡片
        if (const vision::FlowNode* pNode = flowEff.node(it.key()))     // 20261031 ZJH 有效流程里有这个节点才挂
            it.value()->setRecipeUnset(pNode->extra.value(QStringLiteral("recipeUnset")).toBool());
    }
    // 20260927 ZJH ②：引用体检角标——同一份有效流程（草稿拓扑 + 方案现行参数、草稿名），与应用时写进方案的是同一份。
    // 没注入注册表（测试夹具、别的宿主）就不查：查不到规格，只会满屏误报
    if (!m_pRegistry) return;
    QHash<QString, QPair<QStringList, QStringList>> mapIssues;   // 节点 → (错误, 提醒)
    for (const vision::RefIssue& issue : vision::checkNodeRefs(flowEff, *m_pRegistry)) {  // 20261031 ZJH 逐条引用问题
        auto& pr = mapIssues[issue.strNode];                     // 20261031 ZJH 这个节点的错误与提醒
        (issue.level == vision::RefIssueLevel::Error ? pr.first : pr.second) << issue.strText;  // 20261031 ZJH 错误级进第一组，其余进第二组
    }
    for (auto it = m_mapNodes.begin(); it != m_mapNodes.end(); ++it) {  // 20261031 ZJH 逐张卡片
        const auto itIssue = mapIssues.constFind(it.key());             // 20261031 ZJH 这个节点有没有问题
        if (itIssue == mapIssues.cend()) it.value()->setRefIssues({}, {});  // 20261031 ZJH 没有就清掉角标
        else it.value()->setRefIssues(itIssue.value().first, itIssue.value().second);  // 20261031 ZJH 有就挂上错误与提醒
    }
    // 20260928 ZJH ⑤b P3e：逐个检测区——同一份有效流程算，卡片角色（色带 / 源徽标）与外框改参即刷（R12「按草稿流程算、改参即刷」）
    refreshRegionFrames(flowEff);
}

// 20261031 ZJH 按模型全量重建场景：先清干净旧图元的指针，再建卡片、连线并复原配色与选中
void FlowCanvas::rebuildScene() {
    if (!scene()) return;  // 20261031 ZJH 还没有场景时不做
    // 20260907 ZJH 重建前先把所有指向旧图元的成员清干净：scene()->clear() 会把全部图元 delete 掉，
    // 任何一个漏清的指针（临时线、连线表、节点索引）在下一次访问时就是野指针
    cancelTempWire();
    clearCycleHighlight();  // 20261031 ZJH 关掉成环高亮
    const QString strKeep = m_strSelectedEmitted;   // 记住重建前的单选节点，重建后尽量原样恢复
    m_mapNodes.clear();          // 20261031 ZJH 清掉卡片索引
    m_vecWires.clear();          // 20261031 ZJH 清掉连线表
    m_vecRegionFrames.clear();   // 20260928 ZJH ⑤b P3e：外框图元下面随 clear() 一起删，表里不能留野指针（refreshRegionFrames 会 delete 它们）
    m_strSelectedEmitted.clear();  // 20261031 ZJH 清掉去重记录，下面按需恢复
    {
        // 20260907 ZJH clear() 过程中被删的图元若正好是选中项，场景会发 selectionChanged；此刻 m_mapNodes 已被
        // 清空、图元正在析构，让槽跑起来毫无意义还多一层风险，整段屏蔽掉信号最省事
        const QSignalBlocker blocker(scene());
        scene()->clear();  // 20261031 ZJH 删掉全部图元
    }
    // 20260907 ZJH 终审 I4：没有模型可画时也要补一帧——上面那段 QSignalBlocker(scene()) 连 QGraphicsScene::changed
    // 一起挡掉了，clear() 期间产生的增量脏区随之丢失，视口会留着刚被删掉的那些图元的残影（同
    // restoreLockedSelection / deleteSelection 尾部的同款守卫）
    if (!m_pModel) { viewport()->update(); return; }

    const vision::Flow& flow = m_pModel->flow();  // 20261031 ZJH 模型里的草稿流程
    for (const vision::FlowNode& node : flow.nodes) {  // 20261031 ZJH 逐个节点
        createNodeItem(node.strName, node.strType, QPointF(node.dPosX, node.dPosY));  // 20261031 ZJH 建卡片
    }
    // 20260907 ZJH 连线必须等全部节点建完再建：WireItem 要拿两端节点的端口指针，先建边会找不到还没出生的节点
    for (const vision::FlowEdge& edge : flow.edges) {
        createWireItem(edge.strFrom, edge.strTo);  // 20261031 ZJH 建连线
    }
    applyBriefsFromCache();   // 重建（例如自动布局）不该把运行态配色打回"未跑"，用缓存原样复原
    refreshNodeBadges();   // 20260926 ZJH D1-A1：角标按有效 extra 重挂（createNodeItem 里挂的是草稿装载时的）

    // 20260907 ZJH 选中态尽量延续：节点还在就悄悄重新选上（不发信号，宿主本来就认为它是选中的）；
    // 已经不在了才发一条空的 nodeSelected，告诉宿主"你以为选中的那个节点没了"，免得属性面板停在幽灵节点上
    // 20260907 ZJH 终审 I4 改写：原来这一段用两次 return 提前退出，导致下面那句补画只覆盖得到其中一条路径。
    // 改成先算出 pKeep、走完选中态、统一补一次画，最后才按需发信号；分支条件与原来逐一对应，行为不变
    NodeItem* pKeep = strKeep.isEmpty() ? nullptr : m_mapNodes.value(strKeep, nullptr);
    if (pKeep) {  // 20261031 ZJH 节点还在：悄悄选回
        const QSignalBlocker blocker(scene());  // 20261031 ZJH 不发信号
        pKeep->setSelected(true);               // 20261031 ZJH 选回这张卡片
        m_strSelectedEmitted = strKeep;         // 20261031 ZJH 去重记录照旧
    }
    // 20260907 ZJH 终审 I4：整个重建过程有两段 QSignalBlocker(scene())（clear() 那段、恢复选中那段），
    // 屏蔽期间场景发出的增量脏区会一起丢失——新建的节点/连线、刚被选上的那圈琥珀选中框都可能画不出来。
    // 补一帧全画，理由与 restoreLockedSelection / deleteSelection 的同款守卫完全一致
    viewport()->update();
    if (!strKeep.isEmpty() && !pKeep) emit nodeSelected(QString());  // 20261031 ZJH 原来选中的节点没了，通知宿主
}

// 20261031 ZJH 建一张节点卡片：摆位置、加进场景、接好各信号，同步启用态与角标
NodeItem* FlowCanvas::createNodeItem(const QString& strName, const QString& strType, const QPointF& ptScene) {
    NodeItem* pItem = new NodeItem(strName, strType);  // 20261031 ZJH 新卡片
    pItem->setPos(ptScene);       // 先摆位置再接信号：否则这一次 setPos 会当成"用户拖动"回写模型并置上待发标志
    scene()->addItem(pItem);      // 20261031 ZJH 加进场景
    connect(pItem, &NodeItem::moved, this, &FlowCanvas::onNodeMoved);  // 20261031 ZJH 拖动时同步模型坐标
    connect(pItem, &NodeItem::renameRequested, this, &FlowCanvas::promptRename);  // 20261031 ZJH 双击标题时弹改名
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
        // 20261031 ZJH 有模型时把勾选框拨回模型里的真实值
        if (m_pModel) {
            // 20261031 ZJH 被拒时模型没变，卡片跟着模型
            if (const vision::FlowNode* pNode = m_pModel->flow().node(pItem->nodeName())) pItem->setNodeEnabled(pNode->bEnabled);
        }
    });
    // 20260918 ZJH 建卡片时把模型里的启用态同步上去：rebuildScene 会对每个节点走这条路，
    // 撤销/重做之后的重建也靠它把勾选框恢复成模型里的样子
    if (m_pModel) {
        if (const vision::FlowNode* pNode = m_pModel->flow().node(strName)) {  // 20261031 ZJH 模型里有这个节点
            pItem->setNodeEnabled(pNode->bEnabled);  // 20261031 ZJH 勾选框同步启用态
            // 20260925 ZJH A3c：换型合成时打的「本配方尚未设定」标记随节点的 extra 一起进了草稿——挂上角标
            pItem->setRecipeUnset(pNode->extra.value(QStringLiteral("recipeUnset")).toBool());
        }
    }
    m_mapNodes.insert(strName, pItem);  // 20261031 ZJH 按节点名登记
    return pItem;                       // 20261031 ZJH 返回新卡片
}

// 20261031 ZJH 按两端节点名建一根连线图元，端点不在画布上返回空
WireItem* FlowCanvas::createWireItem(const QString& strFrom, const QString& strTo) {
    NodeItem* pFrom = m_mapNodes.value(strFrom, nullptr);  // 20261031 ZJH 起点卡片
    NodeItem* pTo = m_mapNodes.value(strTo, nullptr);      // 20261031 ZJH 终点卡片
    // 20260907 ZJH 端点节点不在画布上：正常路径不会发生（模型的边总是连着自己的节点），这里只是防御
    // 外部塞进来的非法 Flow——宁可少画一条线，也不要拿空指针去取端口
    if (!pFrom || !pTo) return nullptr;
    WireItem* pWire = new WireItem(strFrom, strTo, pFrom->outputPort(), pTo->inputPort());  // 20261031 ZJH 连线接在起点的输出端口与终点的输入端口上
    scene()->addItem(pWire);  // 20261031 ZJH 加进场景
    m_vecWires.push_back(pWire);  // 20261031 ZJH 登记到正式连线表
    return pWire;                 // 20261031 ZJH 返回新连线
}

// ---------------------------------------------------------------- 运行态着色

// 20261031 ZJH 运行结果着色：按节点名建索引后统一刷
void FlowCanvas::applyBriefs(const QVector<vision::NodeBrief>& vecNodes) {
    m_mapBriefs.clear();  // 20261031 ZJH 清掉上一轮的结果
    for (const vision::NodeBrief& brief : vecNodes) {  // 20261031 ZJH 逐个节点结果
        m_mapBriefs.insert(brief.strNode, brief);   // 按名字建索引，下面按节点名 O(log n) 反查
    }
    applyBriefsFromCache();  // 20261031 ZJH 按缓存刷卡片与连线
}

// 20261031 ZJH 全部回灰：清掉结果缓存再刷
void FlowCanvas::clearBriefs() {
    m_mapBriefs.clear();     // 缓存也要清：只把图元置灰而留着缓存，下一次 rebuildScene 会把颜色又"复原"回来
    applyBriefsFromCache();  // 20261031 ZJH 按空缓存刷，全部置灰
}

// 20261031 ZJH 按结果缓存刷一遍全部卡片与连线的运行态配色
void FlowCanvas::applyBriefsFromCache() {
    for (auto it = m_mapNodes.cbegin(); it != m_mapNodes.cend(); ++it) {  // 20261031 ZJH 逐张卡片
        const auto itBrief = m_mapBriefs.constFind(it.key());             // 20261031 ZJH 这一轮有没有它的结果
        if (itBrief != m_mapBriefs.cend()) {  // 20261031 ZJH 有结果
            it.value()->setBrief(itBrief.value());                        // 20261031 ZJH 按结果着色与写两行文字
        } else {                        // 20261031 ZJH 没结果
            it.value()->clearBrief();   // 这一轮报告里没有它 = 没跑到（被裁掉的分支、或压根没开始），一律灰
        }
    }
    for (WireItem* pWire : m_vecWires) {  // 20261031 ZJH 逐根连线
        // 20260907 ZJH 连线按"下游节点这一轮的结论"着色：下游判 NG 就把这条线也标红，操作员顺着红线一路
        // 往回看就能找到第一个出问题的地方。超时排除在外——超时是"没跑完"，把它的入边也染红会误导成"判废"
        const auto itBrief = m_mapBriefs.constFind(pWire->toNode());
        // 20260925 ZJH A5c：再排除 Skipped 与 Aborted。Skipped 的 bOk 缺省就是假——原先**停用节点的入边会被染红**，
        // 这是「把 Skipped 当故障」同一个病的第四处（前三处：HeadlessRunner、检查项表、卡片）。
        // Aborted 是"被叫停了"，不是判废，染红同样误导
        const auto st = (itBrief != m_mapBriefs.cend()) ? itBrief.value().status : abi::ToolStatus::Ok;
        // 20261031 ZJH 下游判废才标红：超时、跳过与中止都不算
        const bool bNg = (itBrief != m_mapBriefs.cend()) && !itBrief.value().bOk
                         && st != abi::ToolStatus::Timeout && st != abi::ToolStatus::Skipped
                         && st != abi::ToolStatus::Aborted;
        pWire->setDownstreamNg(bNg);  // 20261031 ZJH 设连线是否标红
        // 20260927 ZJH ④ 条件跳过：下游这一件不适用（条件没放行）→ 这条线「没走」，画成点线
        pWire->setNotTaken(itBrief != m_mapBriefs.cend() && st == abi::ToolStatus::Skipped
                           && itBrief.value().skipReason == vision::SkipReason::Branch);
    }
}

// ---------------------------------------------------------------- 选中

// 20261031 ZJH 单选节点名：只选中一张卡片时返回它，多选或无选中返回空
QString FlowCanvas::selectedNode() const {
    if (!scene()) return QString();  // 20261031 ZJH 还没有场景时返回空
    QString strFound;                // 20261031 ZJH 找到的那一张
    for (QGraphicsItem* pItem : scene()->selectedItems()) {  // 20261031 ZJH 逐个选中的图元
        NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem);  // 20261031 ZJH 只看卡片
        if (!pNode) continue;                       // 连线也可能被选中，这里只数节点
        if (!strFound.isEmpty()) return QString();  // 已经有一个了 → 多选，按契约返回空串
        strFound = pNode->nodeName();               // 20261031 ZJH 记下第一张
    }
    return strFound;  // 20261031 ZJH 返回唯一选中的节点名，没有为空
}

// 20261031 ZJH 按名字选中一个节点：锁定期拒绝，找不到只清选中，选中后滚到看得见
void FlowCanvas::selectNode(const QString& strNode) {
    if (!scene()) return;  // 20261031 ZJH 还没有场景时不做
    // 20260907 ZJH 锁定期一视同仁地拒绝（理由见头文件声明处）：ROI 编辑中换节点会走进终审 C3 那条串台路径，
    // 程序化调用与用户点选没有区别。
    // 20260907 ZJH 终审 m（注释订正）：这段原文说"拒绝理由与 restoreLockedSelection 那一处保持同一句措辞"，
    // 但两处措辞其实**不同**且理应不同——这里说的是"你要切换的这次动作被拒了"（无法切换选中），
    // restoreLockedSelection 说的是"你点别处没用，选中被按回来了"（已锁定当前节点）。同一句会把两种
    // 不同的处境混为一谈，订正为：两处共享同一个前缀「正在编辑 ROI，已锁定」，后半句各自说清各自的后果
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法切换选中"));  // 20261031 ZJH 说已锁定
        return;  // 20261031 ZJH 不切换选中
    }
    // 20260907 ZJH 找不到（空串、还没应用到画布上的节点、名字打错）一律只清选中，绝不退而求其次选一个
    // 别的——宿主拿 nodeSelected 去驱动属性面板，选错节点等于把用户接下来的每一次改参数都打到别人身上
    NodeItem* pTarget = nullptr;
    if (!strNode.isEmpty()) {  // 20261031 ZJH 给了名字才找
        const auto it = m_mapNodes.constFind(strNode);  // 20261031 ZJH 按名字找卡片
        if (it != m_mapNodes.cend()) pTarget = it.value();  // 20261031 ZJH 找到就作为目标
    }
    {
        // 20260907 ZJH 整段包 QSignalBlocker，末尾手工播报一次（同 deleteSelection 修复轮 1 M1 的既有做法）：
        // clearSelection() 与 setSelected(true) 会各发一次 selectionChanged，不屏蔽的话宿主会先收到一条
        // nodeSelected("")——属性面板闪一下空表、m_strPreviewNode 被清成空串再填回来，纯属无谓的中间态
        const QSignalBlocker blocker(scene());
        scene()->clearSelection();  // 20261031 ZJH 先清掉全部选中
        if (pTarget) pTarget->setSelected(true);  // 20261031 ZJH 有目标就选上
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

// 20261031 ZJH 上锁或解锁选中：锁定期拒绝选中变化、删除与改名
void FlowCanvas::setSelectionLocked(bool bLocked) {
    if (m_bSelectionLocked == bLocked) return;  // 20261031 ZJH 状态没变就不做
    m_bSelectionLocked = bLocked;               // 20261031 ZJH 记下新状态
    // 20260907 ZJH 上锁这一刻把当前单选节点记下来，锁定期内任何选中变化都被原地退回它；解锁时清空，
    // 免得留着一个过期名字，下一次上锁前若节点已被删掉会退回到一个不存在的目标（表现为"怎么点都选不中"）
    m_strLockedNode = bLocked ? selectedNode() : QString();
    // 20260907 ZJH 修复轮 1（I4 / 评审 Minor 5 的更干净做法）：锁定期直接把手势切成 NoDrag，从源头堵住框选。
    // 原来靠 restoreLockedSelection 事后退回——用户拉一次框，途中每纳入一个图元就退回一次、也就连发一条
    // 同文案的 rejected，提示区被同一句话刷屏。切 NoDrag 之后拉不出框，也就没有那串无谓的拒绝
    restoreIdleDragMode();
}

// 20261031 ZJH 场景选中变化：锁定期原地退回，否则去重后转成单选节点信号
void FlowCanvas::onSelectionChanged() {
    if (m_bSelectionLocked) {  // 20261031 ZJH 锁定期内
        restoreLockedSelection();  // 20261031 ZJH 把选中退回上锁时的节点
        return;                    // 20261031 ZJH 不播报
    }
    const QString strOne = selectedNode();  // 20261031 ZJH 当前单选节点名，多选或无选中为空
    // 20260907 ZJH 去重：框选时每纳入一个图元都会发一次 selectionChanged，而"单选节点名"往往一直是空串，
    // 不比对就会朝宿主连发几十条一模一样的 nodeSelected("")
    if (strOne == m_strSelectedEmitted) return;
    m_strSelectedEmitted = strOne;  // 20261031 ZJH 记下这次播报的值
    emit nodeSelected(strOne);      // 20261031 ZJH 通知宿主单选节点变了
}

// 20261031 ZJH 锁定期把选中原地退回上锁时的节点，并提示已锁定
void FlowCanvas::restoreLockedSelection() {
    if (selectedNode() == m_strLockedNode) return;   // 已经就是锁定值（例如刚上锁那一下），不必折腾
    {
        // 20260907 ZJH 退回本身是程序化操作，不能再触发一遍 onSelectionChanged（否则就是无穷递归），
        // 整段包 QSignalBlocker——同 RailBar::restoreCurrentRow 的手法
        const QSignalBlocker blocker(scene());
        scene()->clearSelection();             // 20261031 ZJH 先清掉全部选中
        NodeItem* pNode = m_mapNodes.value(m_strLockedNode, nullptr);  // 20261031 ZJH 上锁时的那张卡片
        if (pNode) pNode->setSelected(true);   // 锁定时本来就没选中任何节点的话这里是空，保持"什么都不选"
    }
    // 20260907 ZJH 补一次整视口重画：屏蔽信号期间场景发出的增量重绘区域理论上可能丢失（视图正是靠
    // QGraphicsScene::changed 收集脏区的），代价只是一帧全画，换掉"选中框残留在错误节点上"的风险很划算
    viewport()->update();
    emit rejected(tr("正在编辑 ROI，已锁定当前节点"));  // 20261031 ZJH 提示已锁定当前节点
}

// ---------------------------------------------------------------- 成环高亮 / 适配

// 20261031 ZJH 成环被拒时把环上节点闪红框，到点自动清
void FlowCanvas::highlightCycle(const QStringList& lstNodes) {
    clearCycleHighlight();   // 先收掉上一次的，避免两次高亮的节点集合叠在一起、谁也关不干净
    for (const QString& strNode : lstNodes) {  // 20261031 ZJH 逐个环上节点
        NodeItem* pNode = m_mapNodes.value(strNode, nullptr);  // 20261031 ZJH 取它的卡片
        if (!pNode) continue;   // 模型给的环上节点在画布上找不到：跳过，不当错误（防御非法 Flow）
        pNode->setCycleHighlight(true);                        // 20261031 ZJH 点亮红框
        m_lstCycleShown.push_back(strNode);                    // 20261031 ZJH 记下来，到点精确复原
    }
    if (m_lstCycleShown.isEmpty()) return;   // 一个都没点亮就没必要起定时器
    m_pCycleTimer->start(kCycleMs);          // 20261031 ZJH 起单次定时器，到点清红框
}

// 20261031 ZJH 关掉上一次的成环高亮并停表
void FlowCanvas::clearCycleHighlight() {
    for (const QString& strNode : m_lstCycleShown) {  // 20261031 ZJH 逐个点亮过的节点
        NodeItem* pNode = m_mapNodes.value(strNode, nullptr);  // 20261031 ZJH 取它的卡片
        if (pNode) pNode->setCycleHighlight(false);   // 节点可能已被删掉，找不到就跳过
    }
    m_lstCycleShown.clear();  // 20261031 ZJH 清空记录
    m_pCycleTimer->stop();   // 已经触发过的单次定时器再 stop 是无害的空操作
}

// 20261031 ZJH 缩放到全部图元都看得见，缩放比夹在下限与 1 倍之间并居中
void FlowCanvas::fitAll() {
    if (!scene() || scene()->items().isEmpty()) return;   // 空画布 itemsBoundingRect 是空矩形，fitInView 会除零
    // 20261031 ZJH 全部图元的包围盒，四边留一点空
    const QRectF rcAll = scene()->itemsBoundingRect().adjusted(-kFitPad, -kFitPad, kFitPad, kFitPad);
    fitInView(rcAll, Qt::KeepAspectRatio);                // 20261031 ZJH 先按包围盒适配，保持宽高比
    // 20260907 ZJH 修复轮 1（M5）：fitInView 之后把缩放夹回 [kMinScale, 1.0] 这个区间，两头都要管。
    // 上头：只有一两个节点时它会放大到 5×、10×，那不是"适配"想看到的东西；下头：节点铺得很开时它会缩到
    // 0.1× 以下，卡片上的字全糊成灰条、连网点都不画了（<0.5× 的门限），还不如停在 0.25 让用户自己滚轮找。
    // 原实现只夹了上限、且用 resetTransform() 顺手把 fitInView 的居中也丢了，所以小图会被顶到左上角。
    // 这里改成 setTransform 直接置绝对比例再手工 centerOn——不能用 scale()，本视图的变换锚点是
    // AnchorUnderMouse，程序化缩放走它会以鼠标当前所在位置为轴，结果跟鼠标停在哪儿有关，不可预期
    const double dCur = transform().m11();
    const double dTarget = qBound(kMinScale, dCur, 1.0);  // 20261031 ZJH 夹到下限与 1 倍之间
    if (!qFuzzyCompare(dCur, dTarget)) {                  // 20261031 ZJH 被夹过才重设
        setTransform(QTransform::fromScale(dTarget, dTarget));  // 20261031 ZJH 直接置成绝对缩放比
        centerOn(rcAll.center());  // 20261031 ZJH 手工居中到包围盒中心
    }
}

// 20261031 ZJH 主题切换：卡片按新令牌重排文字，其余图元重画，再重画背景
void FlowCanvas::repaintTheme() {
    if (scene()) {  // 20261031 ZJH 有场景才逐个刷图元
        for (QGraphicsItem* pItem : scene()->items()) {  // 20261031 ZJH 逐个图元
            // 20260907 ZJH 修复轮 1（M9 配套）：卡片节点要走 refreshTheme() 而不是光 update()。它把字体与
            // 省略后的文字按新令牌重算一遍——换主题可能换字族/字号，缓存里那份省略结果是按旧字体算的，
            // 只重画不重排版会让偏宽的字溢出卡片。端口与连线没有文字缓存，普通 update() 就够
            if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) {
                pNode->refreshTheme();  // 20261031 ZJH 卡片按新令牌重算字体与省略文字
            } else {               // 20261031 ZJH 其余图元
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
    const QString strKey = imageKeyForUpstream(flowEff, *m_pRegistry, strFrom);  // 20261031 ZJH 沿首前驱链上溯，算出上游那条链出的图键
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
        // 20261031 ZJH 多键算子不自动绑，提示到参数里按顺序指定
        emit hinted(tr("「%1」要多张输入图，连线不代替配置——请在参数「输入图键」里点「选择…」按顺序指定").arg(strTo));
        return;  // 20261031 ZJH 不改参数
    }
    if (m_pModel->imageInputOf(strTo) == strKey) return;            // 本来就对（有效值）：不写、不记撤销
    // 20260926 ZJH D1-A1：旧有效值在这里（命令入栈之前）取好传进去——跨过一次应用再撤销时要写回它。
    // 20260927 ZJH P4 复查：没写 imageFrom 的节点按规格缺省算（原先传 invalid，跨应用撤销什么都不做，线撤了参数还指着上游）
    const vision::FlowNode* pToEff = flowEff.node(strTo);
    const QVariant varOld = pToEff ? QVariant(effectiveImageFrom(*m_pRegistry, *pToEff)) : QVariant();  // 20261031 ZJH 下游改绑前的有效输入图，按规格缺省算
    m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, strTo, strKey, varOld));                  // 20261031 ZJH 经命令改下游输入图，可撤销
    emit hinted(tr("「%1」的输入图已接到 %2").arg(strTo, strKey));  // 20261031 ZJH 提示输入图接到了哪
}

// 20261031 ZJH 查草稿里节点的类型，不在返回空串
QString FlowCanvas::nodeTypeOf(const QString& strName) const {
    const vision::FlowNode* pNode = m_pModel ? m_pModel->flow().node(strName) : nullptr;  // 20261031 ZJH 草稿里的节点
    return pNode ? pNode->strType : QString();  // 20261031 ZJH 有就返回类型
}

// 20261031 ZJH 删一个节点的全部后果：算好下游改绑与前后接回，一个宏里删模型节点，再删图元与缓存，节点不在画布上返回假
bool FlowCanvas::removeNodeInternal(const QString& strName, QSet<WireItem*>* pPendingWires) {
    NodeItem* pNode = m_mapNodes.value(strName, nullptr);  // 20261031 ZJH 这个名字的卡片
    if (!pNode || !m_pModel) return false;                 // 20261031 ZJH 卡片不在或没有模型时不删
    // 20260914 ZJH M1-T7：经命令删（快照在命令的 redo 里拍，撤销时节点与它的边按原下标放回）；模型侧连带删掉
    // 以它为端点的全部边，画布这边负责删对应图元
    // 20260918 ZJH P1「连线即数据」：删掉中间节点之前先把"谁在读它的图、删完该改读谁"算出来——
    // 删完之后它的边就没了，那时再问就找不到上下游关系了。典型场景：图像源→预处理→找圆，
    // 把预处理删掉，找圆的 imageFrom 还指着「预处理.image」这个从此不存在的键，下一轮直接报"没有输入图"
    QVector<QPair<QString, QString>> vecRebind;   // <下游节点, 该改绑到的图键>
    // 20260918 ZJH m_pRegistry 一并判空：它由组合根经 setRegistry 注入，没注入时（测试夹具、将来别的宿主）
    // 下面 imageKeyForUpstream 那句就是解引用空指针。整段跳过 = 删节点照常、只是不自动回绑，与 09-18 之前一致
    const QString strMyImageKey = abi::ResultTable::keyOf(strName, QStringLiteral("image"));
    if (m_pRegistry && m_pModel->flow().node(strName)) {  // 20261031 ZJH 有注册表且节点在草稿里才算改绑
        const QStringList lstPredsOfDying = m_pModel->flow().predecessors(strName);  // 20261031 ZJH 被删节点的全部前驱，按先后
        // 20260926 ZJH D1-A1：判「谁在读它的图」、上溯改绑到哪，都按**有效**流程（草稿对已有节点是装载时的旧值）。
        // 必须在删除命令入栈之前算：删除会擦掉改名映射，之后再算有效值就换到方案名空间里去了。整份只算一次
        const vision::Flow flowEff = m_pModel->effectiveFlow();
        for (const vision::FlowEdge& e : m_pModel->flow().edges) {    // 20261031 ZJH 逐条看边
            if (e.strFrom != strName) continue;                       // 只管它的**下游**
            const vision::FlowNode* pDown = flowEff.node(e.strTo);    // 20261031 ZJH 下游节点的有效版本
            // 没在读它的图：不碰（用户可能手工指到了别处）。20260927 ZJH P4 复查：没写 imageFrom 按规格缺省算，与删线 / 换位同一口径
            if (!pDown || effectiveImageFrom(*m_pRegistry, *pDown) != strMyImageKey) continue;
            // 改绑到它自己的首前驱那条链（它读哪张，下游就接着读哪张）；没有前驱就保持原值，
            // 让算子照常报错——那比悄悄换成一张不相干的图诚实
            const QString strNew = lstPredsOfDying.isEmpty()
                                       ? QString()
                                       : imageKeyForUpstream(flowEff, *m_pRegistry, lstPredsOfDying.first());
            if (!strNew.isEmpty()) vecRebind.push_back({e.strTo, strNew});  // 20261031 ZJH 算得出新图键才改绑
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
    m_pModel->pushCommand(new RemoveNodeCommand(*m_pModel, strName));  // 20261031 ZJH 删节点命令，模型侧连带删掉它的边
    // 20260926 ZJH D1-A1：这些下游的旧有效值按构造就是被删节点的图键（草稿名空间），直接传——命令在 redo 里现算会拿到擦过映射之后的方案名
    for (const auto& pr : vecRebind) m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, pr.first, pr.second, strMyImageKey));
    m_pModel->undoStack()->endMacro();  // 20261031 ZJH 结束宏
    // 20260907 ZJH 必须先删连线再删节点：WireItem 持有两端 PortItem*，而端口是节点的子图元，节点一析构
    // 端口就没了。倒序遍历是因为 remove(i) 之后后面的下标会整体前移，正序会漏掉紧跟其后的那一条
    for (qsizetype i = m_vecWires.size() - 1; i >= 0; --i) {
        WireItem* pWire = m_vecWires.at(i);                // 20261031 ZJH 第 i 根连线
        if (pWire->fromNode() != strName && pWire->toNode() != strName) continue;  // 20261031 ZJH 两端都不是被删节点就留着
        if (pPendingWires) pPendingWires->remove(pWire);   // 它可能同时也在"待删连线"集合里，剔掉防止二次 delete
        m_vecWires.remove(i);  // 20261031 ZJH 从正式连线表里摘掉
        delete pWire;          // 20261031 ZJH 删掉图元
    }
    // 20261029 ZJH 审核 A8-2：接回的边补上连线图元（调用方不整场重建：多选删除还握着别的节点图元的指针）。
    // 只补真加进去的——会成环 / 已有的那条命令自己作废了，模型里没有就不画
    for (const QVector<vision::FlowEdge>* pVec : {&vecSpliceNew, &vecSpliceAdd}) {   // 20261029 ZJH 原位换上的与追加的
        for (const vision::FlowEdge& eNew : *pVec) {   // 20261029 ZJH 逐条
            if (m_pModel->edgeIndex(eNew.strFrom, eNew.strTo) >= 0) createWireItem(eNew.strFrom, eNew.strTo);   // 20261029 ZJH 模型里有才画
        }
    }
    m_mapNodes.remove(strName);                        // 20261031 ZJH 从卡片索引里摘掉
    m_mapBriefs.remove(strName);                       // 运行态缓存同步清掉，免得同名节点重建后顶着旧颜色
    if (m_strLockedNode == strName) m_strLockedNode.clear();  // 20261031 ZJH 锁定的节点被删了，清掉
    if (m_strSelectedEmitted == strName) m_strSelectedEmitted.clear();  // 20261031 ZJH 最近播报的选中被删了，清掉
    delete pNode;   // QGraphicsItem 析构会自动脱离场景，并连带删掉两个子端口
    return true;    // 20261031 ZJH 已删
}

// 20261031 ZJH Delete 键：删掉选中的节点与连线，锁着的不删并说原因，多项合成一步撤销
void FlowCanvas::deleteSelection() {
    if (!m_pModel || !scene()) return;  // 20261031 ZJH 没有模型或场景时不做
    if (m_bSelectionLocked) {           // 20261031 ZJH 锁定期拒绝删除
        emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));  // 20261031 ZJH 说已锁定
        return;  // 20261031 ZJH 不删
    }
    // 20260907 ZJH 拖线途中按 Delete：临时线握着即将被删的端口指针，先无条件收掉再动手
    cancelTempWire();

    QVector<NodeItem*> vecNodes;  // 20261031 ZJH 选中的卡片
    QSet<WireItem*>    setWires;  // 20261031 ZJH 选中的连线
    QString strLockReason;   // 20261011 ZJH Q2a-T11：选中里有锁着的节点 / 连进锁着节点的线（不删，说原因）
    for (QGraphicsItem* pItem : scene()->selectedItems()) {             // 20261031 ZJH 逐个选中的图元
        if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) {   // 20261031 ZJH 是卡片
            const QString strWhy = nodeLockReason(pNode->nodeName());   // 20261011 ZJH 锁着的节点不删
            if (!strWhy.isEmpty()) { strLockReason = strWhy; continue; }  // 20261031 ZJH 锁着的记下原因，跳过
            vecNodes.push_back(pNode);  // 20261031 ZJH 收下要删的卡片
        } else if (WireItem* pWire = qgraphicsitem_cast<WireItem*>(pItem)) {  // 20261031 ZJH 是连线
            const QString strWhy = nodeLockReason(pWire->toNode());     // 20261011 ZJH 连进锁着节点的线是结构，不删
            if (!strWhy.isEmpty()) { strLockReason = strWhy; continue; }  // 20261031 ZJH 锁着的记下原因，跳过
            setWires.insert(pWire);  // 20261031 ZJH 收下要删的连线
        }
    }
    if (!strLockReason.isEmpty()) emit rejected(strLockReason);   // 20261011 ZJH 说一句（其余照删）
    if (vecNodes.isEmpty() && setWires.isEmpty()) return;   // 什么都没选中：不发 modelChanged，免得白置一次脏
    QSet<QString> setDeletedNames;   // 20260927 ZJH ②：这一批删掉的节点名（删完点名引用者用；图元删掉之后就拿不到名字了）
    for (NodeItem* pNode : vecNodes) setDeletedNames.insert(pNode->nodeName());        // 20261031 ZJH 收下这一批的节点名
    const QHash<QString, QStringList> mapDeleted = deletedRefNames(setDeletedNames);   // 20260927 ZJH ② 复查 C11：删之前连方案名一起收（删后改名映射就擦了）

    {
        // 20260907 ZJH 修复轮 1（M1）：整段删除包 QSignalBlocker。多选删除时图元是一个一个析构的，每删掉
        // 一个被选中的图元场景都会发一次 selectionChanged，中途那几次算出来的"当前单选节点"是还没删完的
        // 剩余项——宿主会先收到一条指向"马上也要被删掉的那个节点"的 nodeSelected，属性面板闪一下幽灵节点。
        // 屏蔽掉全过程，末尾手工调一次 onSelectionChanged() 只播报最终结果（此时选中集合已经是空的）
        const QSignalBlocker blocker(scene());
        // 20260914 ZJH M1-T7：多项删除合成一步撤销——用户框选五个节点按 Delete，Ctrl+Z 该一次全回来
        const int nTotal = static_cast<int>(vecNodes.size() + setWires.size());
        if (nTotal > 1) m_pModel->undoStack()->beginMacro(tr("删除 %1 项").arg(nTotal));  // 20261031 ZJH 多于一项时开宏
        // 20260907 ZJH 先删节点：它会顺带删掉自己身上的连线，并把这些指针从 setWires 里剔除，
        // 这样下面第二轮就不会对同一个已经 delete 掉的 WireItem 再 delete 一次
        for (NodeItem* pNode : vecNodes) {
            removeNodeInternal(pNode->nodeName(), &setWires);  // 20261031 ZJH 删节点，顺带从连线集合里剔除它身上的线
        }
        // 20260926 ZJH D1-R2：这一批要删的线先收齐，改绑时不把它们当成「剩下的前驱」（结果不随集合遍历顺序变）
        QSet<QPair<QString, QString>> setDoomed;
        for (WireItem* pWire : setWires) setDoomed.insert({pWire->fromNode(), pWire->toNode()});  // 20261031 ZJH 收齐这一批要删的线的两端
        for (WireItem* pWire : setWires) {  // 20261031 ZJH 再逐条删剩下的线
            disconnectWithRebind(pWire->fromNode(), pWire->toNode(), &setDoomed);   // 20260914 ZJH M1-T7 经命令断；20260926 ZJH D1-R1 连带改绑下游输入图
            m_vecWires.removeAll(pWire);    // 20261031 ZJH 从正式连线表里摘掉
            delete pWire;                   // 20261031 ZJH 删掉图元
        }
        if (nTotal > 1) m_pModel->undoStack()->endMacro();  // 20261031 ZJH 多于一项时结束宏
    }
    viewport()->update();   // 屏蔽期间场景发出的增量脏区可能丢失，补一帧全画（同 restoreLockedSelection 的理由）
    onSelectionChanged();   // 手工播报最终选中态（一般是空），补上被屏蔽掉的那一次
    emit modelChanged();                     // 20261031 ZJH 通知宿主模型改了
    reportDanglingAfterDelete(mapDeleted);   // 20260927 ZJH ②：放在最后发，不被前面删线改绑的提示顶掉
}

// 20261031 ZJH 一批节点删掉前，收下引用里可能写的名字：草稿名与它的方案名，值为给人看的草稿名
QHash<QString, QStringList> FlowCanvas::deletedRefNames(const QSet<QString>& setDraftNames) const {
    // 20260927 ZJH ② 复查 C11：引用里写的可能是**方案名**——改过名还没应用的节点，有效流程里别人读它仍按旧名（改写发生在应用时）；
    // 删完改名映射就擦了，所以必须删之前按草稿名换一份方案名。值 = 给人看的草稿名
    // 20260927 ZJH ② 复查 R2（K4）：值是列表——连环改名后一起删（B→C、A→B），草稿名「B」与另一个节点的方案名「B」撞在一起，
    // 单值会按集合遍历顺序互相覆盖、点错名字；分不清是哪一个就两个都说
    QHash<QString, QStringList> map;  // 20261031 ZJH 引用名到草稿名列表
    // 20261031 ZJH 往表里加一条，同一草稿名不重复
    const auto fnAdd = [&map](const QString& strRef, const QString& strDraft) {
        QStringList& lst = map[strRef];  // 20261031 ZJH 这个引用名下的草稿名列表
        if (!lst.contains(strDraft)) lst << strDraft;  // 20261031 ZJH 没有就补上
    };
    for (const QString& strDraft : setDraftNames) {    // 20261031 ZJH 逐个要删的节点
        fnAdd(strDraft, strDraft);                     // 20261031 ZJH 草稿名本身
        if (m_pModel) {  // 20261031 ZJH 有模型时再查方案名
            const QString strLive = m_pModel->liveNameOf(strDraft);  // 20261031 ZJH 它在方案里的名字，没应用过为空
            if (!strLive.isEmpty()) fnAdd(strLive, strDraft);        // 20261031 ZJH 方案名也记上
        }
    }
    return map;  // 20261031 ZJH 返回引用名到草稿名的表
}

// 20261031 ZJH 删完后体检有效流程，点名还引用着这批被删节点的节点，用红字提示
void FlowCanvas::reportDanglingAfterDelete(const QHash<QString, QStringList>& mapDeleted) {
    if (!m_pModel || !m_pRegistry || mapDeleted.isEmpty()) return;  // 20261031 ZJH 没有模型、注册表或没删节点时不做
    // 20260927 ZJH ②：删完之后对有效流程体检，挑「引用了这批被删节点」的错误——同批删掉的持有者已不在流程里、
    // 被 P1 / P4 改绑的下游已经改读别处，都天然不会被点到。持有者去重、按出现先后。
    // 20260927 ZJH ② 复查 C4/C11：还挑「缺省占位」——稀疏节点靠缺省读「图像源.image」，删掉图像源报的是 DefaultPlaceholder 不是 NodeMissing
    QStringList lstHolders;  // 20261031 ZJH 引用了被删节点的节点
    QStringList lstTargets;  // 20261031 ZJH 被引用到的被删节点，草稿名
    const vision::Flow flowEff = m_pModel->effectiveFlow();  // 20261031 ZJH 删完后的有效流程
    for (const vision::RefIssue& issue : vision::checkNodeRefs(flowEff, *m_pRegistry)) {  // 20261031 ZJH 逐条引用问题
        if (issue.level != vision::RefIssueLevel::Error) continue;                        // 20261031 ZJH 只看错误级
        // 20261031 ZJH 只看节点不存在与缺省占位两种
        if (issue.code != vision::RefIssueCode::NodeMissing && issue.code != vision::RefIssueCode::DefaultPlaceholder) continue;
        // 这条问题悬空的目标名：NodeMissing 就是它那一个；缺省占位同一槽只报一条、只带第一个缺的目标——
        // 20260927 ZJH ② 复查 R2（K5）：多键缺省（光度立体「光1…光4」）里第一个缺的可能早就缺了，这次删的是另一个，
        // 所以按那个槽的有效值重新列一遍全部目标，挑此刻不在流程里的
        QStringList lstMissing;  // 20261031 ZJH 这条问题指向的、此刻不在流程里的目标
        if (issue.code == vision::RefIssueCode::NodeMissing) {  // 20261031 ZJH 节点不存在：目标就是它
            lstMissing << issue.strTargetNode;                  // 20261031 ZJH 收下这个目标
        } else if (const vision::FlowNode* pHolder = flowEff.node(issue.strNode)) {  // 20261031 ZJH 缺省占位：按持有者那个槽的有效值重新列目标
            for (const vision::NodeRefSlot& slot : vision::refSlotsFor(pHolder->strType)) {  // 20261031 ZJH 持有者类型的各引用槽
                if (slot.strKey != issue.strKey) continue;      // 20261031 ZJH 只看出问题的那个槽
                // 20261031 ZJH 这个槽此刻的有效值
                const QString strValue = vision::effectiveRefValue(pHolder->strType, pHolder->params, slot.strKey, m_pRegistry);
                for (const vision::NodeRefTarget& t : vision::refsIn(slot.format, strValue)) {  // 20261031 ZJH 槽值里的每个引用目标
                    // 20261031 ZJH 不在流程里且没收过的目标收下
                    if (!flowEff.node(t.strNode) && !lstMissing.contains(t.strNode)) lstMissing << t.strNode;
                }
            }
        }
        bool bHit = false;   // 这条问题有没有指到这一批删掉的节点（原来就悬空的不在这里说）
        for (const QString& strMissing : lstMissing) {  // 20261031 ZJH 逐个缺的目标
            const auto itDel = mapDeleted.constFind(strMissing);  // 20261031 ZJH 是不是这一批删掉的
            if (itDel == mapDeleted.constEnd()) continue;         // 20261031 ZJH 不是就跳过
            bHit = true;  // 20261031 ZJH 记下指到了这一批
            for (const QString& strDraft : itDel.value()) {                   // 20261031 ZJH 逐个对应的草稿名
                if (!lstTargets.contains(strDraft)) lstTargets << strDraft;   // 按草稿名说（方案名用户在画布上看不到）
            }
        }
        if (bHit && !lstHolders.contains(issue.strNode)) lstHolders << issue.strNode;  // 20261031 ZJH 指到了这一批就记下持有者，去重
    }
    if (lstHolders.isEmpty()) return;  // 20261031 ZJH 没有人引用被删节点就不提示
    // 红字（不占 sticky：那一档留给「运行中…」）；卡片右下角的红标常驻，5 秒后提示消失也不丢信息
    emit rejected(tr("删掉「%1」后，「%2」里引用它的地方悬空了——看卡片右下角的红标，Ctrl+Z 可撤销")
                      .arg(lstTargets.join(tr("」「")), lstHolders.join(tr("」「"))));
}

// 20261031 ZJH 断一条线：经命令断开，下游正读着这条线上游的图时改读剩下的首前驱，两步一个宏
void FlowCanvas::disconnectWithRebind(const QString& strFrom, const QString& strTo, const QSet<QPair<QString, QString>>* pDoomed) {
    // 20260926 ZJH D1-R1/R2：算要不要改绑、改绑到哪，都在断线**之前**按有效流程算（断了就问不到这条线的上游了）；
    // 判断本身在 ImageBinding::rebindKeyAfterDisconnect（纯函数，有用例）
    QString strRebind, strOld;  // 20261031 ZJH 改绑到的图键与改绑前的有效图键
    if (m_pRegistry) {          // 20261031 ZJH 有注册表才算得出谁吃图、谁出图
        const vision::Flow flowEff = m_pModel->effectiveFlow();  // 20261031 ZJH 草稿拓扑加方案参数的有效流程
        // 20260927 ZJH P4 复查：没写 imageFrom 按规格缺省算——原先取原始参数，稀疏节点传空串，跨应用撤销把 imageFrom 写成 ""
        if (const vision::FlowNode* pDown = flowEff.node(strTo)) strOld = effectiveImageFrom(*m_pRegistry, *pDown);
        // 剩下的前驱 = 断了这条之后还连着的，再去掉同一批里也要删的线（框选删掉全部入线时结果不随集合遍历顺序变）
        QStringList lstLeft;
        for (const QString& strPred : m_pModel->flow().predecessors(strTo)) {  // 20261031 ZJH 逐个看下游的前驱
            if (strPred == strFrom) continue;  // 20261031 ZJH 要断的这条不算
            if (pDoomed && pDoomed->contains({strPred, strTo})) continue;      // 20261031 ZJH 同一批里也要删的线不算
            lstLeft << strPred;                // 20261031 ZJH 收下剩下的前驱
        }
        strRebind = rebindKeyAfterDisconnect(flowEff, *m_pRegistry, strFrom, strTo, lstLeft);  // 20261031 ZJH 算出断开后下游该改读的图键，不用改时为空
    }
    const bool bRebind = !strRebind.isEmpty() && strRebind != strOld;          // 20261031 ZJH 有新图键且与旧值不同才改绑
    if (bRebind) m_pModel->undoStack()->beginMacro(tr("断开 %1 → %2").arg(strFrom, strTo));       // 20261031 ZJH 要改绑时开宏，断线与改绑一起撤销
    m_pModel->pushCommand(new DisconnectCommand(*m_pModel, strFrom, strTo));   // 20260914 ZJH M1-T7：经命令断
    if (bRebind) {  // 20261031 ZJH 要改绑时再推一条改输入图命令
        m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, strTo, strRebind, strOld));   // 旧有效值宏外算好传入
        m_pModel->undoStack()->endMacro();  // 20261031 ZJH 结束宏
        emit hinted(tr("「%1」的输入图改接到 %2").arg(strTo, strRebind));  // 20261031 ZJH 提示下游的输入图改接到了哪
    }
}

// 20261031 ZJH 右键删一条连线：临时线走回收路径，锁定或连进锁着的节点时拒绝
void FlowCanvas::deleteWire(WireItem* pWire) {
    if (!m_pModel || !pWire) return;  // 20261031 ZJH 没有模型或连线为空时不做
    // 20260907 ZJH 修复轮 1（C1）第二道闸：临时连线不是编辑对象，它没有对应的 FlowEdge，两端名字都是空串，
    // 走下面的 disconnect("","") 只会白跑一趟，而 delete 之后 m_pTempWire 还指着它就是悬空指针。
    // 走 cancelTempWire() 这条正规回收路径（它会把 m_pTempWire/m_pDragFromPort 一起置空），并且不发 modelChanged
    if (pWire == m_pTempWire) {
        cancelTempWire();  // 20261031 ZJH 收掉临时线并清空两个指针
        return;            // 20261031 ZJH 不发模型改动
    }
    if (m_bSelectionLocked) {  // 20261031 ZJH 锁定期拒绝删除
        emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));  // 20261031 ZJH 说已锁定
        return;                // 20261031 ZJH 不删
    }
    // 20261011 ZJH Q2a-T11 连进锁着节点的线是结构（门的入边、卡槽的入边、图像源 → 定位），不删
    if (const QString strWhy = nodeLockReason(pWire->toNode()); !strWhy.isEmpty()) {
        emit rejected(strWhy);  // 20261031 ZJH 说原因
        return;                 // 20261031 ZJH 不删
    }
    disconnectWithRebind(pWire->fromNode(), pWire->toNode());   // 20260914 ZJH M1-T7 经命令断；20260926 ZJH D1-R1 连带改绑下游输入图
    m_vecWires.removeAll(pWire);  // 20261031 ZJH 从正式连线表里摘掉
    delete pWire;                 // 20261031 ZJH 删掉图元
    emit modelChanged();          // 20261031 ZJH 通知宿主模型改了
}

// 20261031 ZJH 弹输入框改名：锁定或节点锁时拒绝，改成后把画布上以名字为键的东西一起搬家
void FlowCanvas::promptRename(const QString& strNode) {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    // 20260907 ZJH 锁定期一并拒绝改名（简报只写了"拒绝选中变化与删除"，这里刻意扩了一档）：ROI 编辑是靠
    // 节点名把框提交回配方的，编辑中途把名字换掉，提交时要么落到别的节点上、要么静默丢失，正是这把锁要防的事
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法重命名"));  // 20261031 ZJH 说已锁定
        return;  // 20261031 ZJH 不改名
    }
    // 20261011 ZJH Q2a-T11 节点结构锁：改名在弹输入框之前拦（右键、F2、清单都经这里）
    if (const QString strWhy = nodeLockReason(strNode); !strWhy.isEmpty()) {
        emit rejected(strWhy);  // 20261031 ZJH 说原因
        return;                 // 20261031 ZJH 不改名
    }
    bool bAccepted = false;     // 20261031 ZJH 用户是否点了确定
    // 20261031 ZJH 弹输入框，缺省填原名，结果去掉首尾空白
    const QString strNew = QInputDialog::getText(this, tr("重命名节点"), tr("新名字："),
                                                 QLineEdit::Normal, strNode, &bAccepted).trimmed();
    if (!bAccepted) return;                       // 用户点了取消：什么都不做，也不当错误
    if (strNew.isEmpty() || strNew == strNode) return;   // 空名与原名交给这里挡掉，不必惊动模型（模型也会挡，但没必要走一趟）

    // 20260925 ZJH B2：宿主的最后一道关（其它配方里存着这个节点的参数时点名、让用户定）
    if (m_fnRenameGuard && !m_fnRenameGuard(strNode, strNew)) return;
    // 20260925 ZJH B2：改名会改写别的节点里对它的引用——先拍全部参数的快照，撤销时整份还原
    const auto snapBefore = m_pModel->paramsSnapshot();
    QString strErr;              // 20261031 ZJH 改名失败的原因
    if (!m_pModel->renameNode(strNode, strNew, &strErr)) {  // 20261031 ZJH 经模型改名，重名时被拒
        emit rejected(strErr);   // 重名等：模型已经保证草稿一字未改，画布这边也就什么都不用回滚
        return;                  // 20261031 ZJH 不改名
    }
    // 20260914 ZJH M1-T7：先做后记——改名成不成要试了才知道（重名当场提示），成功了再把结果记进撤销栈
    m_pModel->pushCommand(new RenameNodeCommand(*m_pModel, strNode, strNew, true, snapBefore));
    // 20260907 ZJH 模型改完之后，画布这边一切以节点名为键的东西都要跟着搬家，漏一处就会出现"看得见但找不到"的节点
    NodeItem* pItem = m_mapNodes.take(strNode);
    if (pItem) {  // 20261031 ZJH 卡片还在：改它的名字并换键
        pItem->setNodeName(strNew);  // 20261031 ZJH 卡片上显示新名字
        m_mapNodes.insert(strNew, pItem);  // 20261031 ZJH 按新名字重新登记
    }
    for (WireItem* pWire : m_vecWires) pWire->renameEndpoint(strNode, strNew);  // 20261031 ZJH 每根连线的端点名跟着改
    if (m_mapBriefs.contains(strNode)) {     // 20261031 ZJH 运行态缓存里有它时一起搬家
        vision::NodeBrief brief = m_mapBriefs.take(strNode);                    // 20261031 ZJH 取出旧名下的运行结果
        brief.strNode = strNew;              // 20261031 ZJH 结果里的节点名改成新名
        m_mapBriefs.insert(strNew, brief);   // 不搬的话下一次刷新会把它当"未跑"抹灰
    }
    if (m_strLockedNode == strNode) m_strLockedNode = strNew;  // 20261031 ZJH 锁定的那个节点也跟着改名
    if (m_strSelectedEmitted == strNode) {                     // 20261031 ZJH 最近播报的选中就是它
        m_strSelectedEmitted = strNew;  // 20261031 ZJH 去重用的记录换成新名
        emit nodeSelected(strNew);   // 属性面板正对着它，名字变了必须通知，否则面板还按旧名字往回写
    }
    emit modelChanged();             // 20261031 ZJH 通知宿主模型改了
}

// 20261031 ZJH 复制参数：拷一份有效参数到画布私有的剪贴内容，记下来源类型
void FlowCanvas::copyParams(const QString& strNode) {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    const vision::FlowNode* pNode = m_pModel->flow().node(strNode);  // 20261031 ZJH 草稿里的节点
    if (!pNode) return;     // 20261031 ZJH 节点不在就不复制
    // 整份值拷贝：随后即使源节点被删掉，剪贴内容仍然有效。
    // 20260926 ZJH D1-A1：拷**有效**参数（面板后来调过的值），不是草稿里装载时的旧值
    m_copiedParams = m_pModel->effectiveParams(strNode);
    m_strCopiedType = pNode->strType;  // 20261031 ZJH 记下来源算子类型，只准粘到同类型上
    m_bHasCopied = true;               // 20261031 ZJH 标记已复制过
}

// 20261031 ZJH 改名后把剪贴内容里对旧名的引用换成新名
void FlowCanvas::rewriteCopiedRefs(const QString& strOld, const QString& strNew) {
    if (!m_bHasCopied) return;  // 20261031 ZJH 没复制过就不用改
    // 20260926 ZJH D1-A2：按剪贴内容自己的算子类型改写（NodeRefs 那张表：输入图键、nodeA/nodeB、判定 useNodes 与规则字段…），整词
    vision::rewriteNodeRefs(m_strCopiedType, m_copiedParams, vision::NodeNameMap{{strOld, strNew}}, m_pRegistry);   // 20260927 ZJH ②：按有效值
}

// 20261031 ZJH 粘贴参数到同类型节点：已应用的节点交宿主直写方案，新节点写草稿
void FlowCanvas::pasteParams(const QString& strNode) {
    if (!m_pModel || !m_bHasCopied) return;  // 20261031 ZJH 没有模型或没复制过时不做
    // 20260907 ZJH 修复轮 1（I4）：锁定期拒绝粘贴。ROI 本身就是 params 里的一个键，ROI 编辑进行到一半时
    // 把整份参数糊上去，正在编辑的那个框会被悄悄覆盖，用户点「确定」时提交的已经不是他画的那个框
    if (m_bSelectionLocked) {
        emit rejected(tr("正在编辑 ROI，已锁定，无法粘贴参数"));  // 20261031 ZJH 说已锁定
        return;  // 20261031 ZJH 不粘
    }
    const vision::FlowNode* pNode = m_pModel->flow().node(strNode);  // 20261031 ZJH 草稿里的目标节点
    if (!pNode) return;  // 20261031 ZJH 目标不在就不粘
    if (pNode->strType != m_strCopiedType) return;   // 只准粘到同类型节点上：跨类型的键根本对不上，粘过去只会制造垃圾键
    // 20260926 ZJH D1-A2：目标是方案里已有的节点（已应用）→ 交宿主直写方案。原先写草稿，flowForApply 对已有节点整份取方案参数，
    // 一应用 / 一试跑粘贴就没了，而且不报任何错。新节点（方案里还没有）照旧写草稿，应用时整份带进去
    const vision::Flow* pLive = m_pModel->liveFlow();
    if (pLive && !m_pModel->liveTargetOf(strNode, *pLive, nullptr).isEmpty()) {  // 20261031 ZJH 目标已在方案里：交宿主走热更新与审计
        emit liveParamsPasteRequested(strNode, m_copiedParams);                  // 20261031 ZJH 请宿主把参数直写方案
        return;  // 20261031 ZJH 不写草稿
    }
    // 20260907 ZJH 修复轮 1（I3）：改走模型新加的 setNodeParams()，替掉原来 const_cast 掉 flow() 的 const
    // 直接写 m_flow 那条旁路——"每个写动作都经模型"这条分层约定不能为了省一个方法就破例。
    // 逐键覆盖的语义留在模型里实现（目标节点原有的其它键保留），画布这边只负责把剪贴内容递过去
    m_pModel->pushCommand(new SetParamsCommand(*m_pModel, strNode, m_copiedParams));   // 20260914 ZJH M1-T7：经命令改（撤销整份赋回旧参数）
    emit modelChanged();  // 20261031 ZJH 通知宿主模型改了
}

// 20261031 ZJH 卡片被拖动：记下起点、同步模型坐标、重算相连连线与区外框
void FlowCanvas::onNodeMoved(const QString& strNode, const QPointF& ptPos) {
    // 20260914 ZJH M1-T7：本次按下期间第一次动到这个节点时记下它**动之前**的模型坐标，松手时按它记一条
    // MoveNodeCommand（一次拖动 = 一步撤销，与下面 modelChanged 的口径一致）
    if (m_pModel && !m_mapMoveStart.contains(strNode)) {
        // 20261031 ZJH 第一次动到时记下模型里动之前的坐标
        if (const vision::FlowNode* pNode = m_pModel->flow().node(strNode)) m_mapMoveStart.insert(strNode, QPointF(pNode->dPosX, pNode->dPosY));
    }
    if (m_pModel) m_pModel->moveNode(strNode, ptPos.x(), ptPos.y());  // 20261031 ZJH 模型坐标跟着卡片走
    // 20260907 ZJH 只重算与这个节点相连的边：拖一个节点时其余连线的两端都没动，重算它们纯属浪费
    for (WireItem* pWire : m_vecWires) {
        if (pWire->fromNode() == strNode || pWire->toNode() == strNode) pWire->updatePath();  // 20261031 ZJH 两端有一端是它的连线才重算路径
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
        pEvent->acceptProposedAction();  // 20261031 ZJH 接受拖进来
        return;  // 20261031 ZJH 不交给基类
    }
    pEvent->ignore();                    // 20261031 ZJH 其余拖入一律不接
}

// 20261031 ZJH 拖动经过时持续确认接受工具类型
void FlowCanvas::dragMoveEvent(QDragMoveEvent* pEvent) {
    // 20260907 ZJH 必须逐次接受，否则光标一路显示"禁止"、最终也收不到 dropEvent（Qt 的拖放协议要求持续确认）
    if (m_pModel && pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(kMimeToolType))) {
        pEvent->acceptProposedAction();  // 20261031 ZJH 接受这一次经过
        return;  // 20261031 ZJH 不交给基类
    }
    pEvent->ignore();                    // 20261031 ZJH 其余拖入一律不接
}

// 20261031 ZJH 松手：按落点加一个工具节点
void FlowCanvas::dropEvent(QDropEvent* pEvent) {
    // 20261031 ZJH 没有模型或负载不是工具类型时不接
    if (!m_pModel || !pEvent->mimeData() || !pEvent->mimeData()->hasFormat(QLatin1String(kMimeToolType))) {
        pEvent->ignore();  // 20261031 ZJH 不接这次放下
        return;            // 20261031 ZJH 不加节点
    }
    // 20261031 ZJH 负载就是算子类型名的 UTF-8 字节
    const QString strType = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(kMimeToolType)));
    if (strType.isEmpty()) {   // 负载是空串：来源方出了问题，安静忽略比建一个无类型节点强
        pEvent->ignore();      // 20261031 ZJH 不接这次放下
        return;                // 20261031 ZJH 不加节点
    }
    const QPointF ptScene = mapToScene(pEvent->position().toPoint());   // 落点转场景坐标，直接当卡片左上角
    // 20260907 ZJH 显示名从目录取：未登记类型时 ToolCatalog::info 会退回 strDisplay==strType，
    // 于是节点名就是类型名本身——依然可用，不会因为目录漏登记就拖不进来
    // 20260914 ZJH M1-T7：建节点的正文搬进 addNodeAt——工具栏「添加工具…」也走它，两条入口一套代码
    addNodeAt(strType, ToolCatalog::info(strType).strDisplay, ptScene);
    pEvent->acceptProposedAction();  // 20261031 ZJH 接受这次放下
}

// 20261031 ZJH 在场景坐标处加一个节点：经命令建模型节点、建卡片，按需选中，返回去重后的名字
QString FlowCanvas::addNodeAt(const QString& strType, const QString& strDisplay, const QPointF& ptScene, bool bSelect) {
    if (!m_pModel) return QString();  // 20261031 ZJH 没有模型时返回空串
    // 20260914 ZJH M1-T7：经命令加（push 即执行）；名字从命令读——去重后的真实名字只有模型知道
    auto* pCmd = new AddNodeCommand(*m_pModel, strType, strDisplay, ptScene.x(), ptScene.y());
    m_pModel->pushCommand(pCmd);      // 20261031 ZJH 推进撤销栈，同时建好模型节点
    const QString strName = pCmd->nodeName();  // 20261031 ZJH 去重后的真实节点名
    NodeItem* pItem = createNodeItem(strName, strType, ptScene);  // 20261031 ZJH 建卡片图元
    // 20260907 ZJH 新节点自动选中：拖进来之后下一步几乎必然是去右边改参数，省用户一次点击。
    // 锁定期不动选中——那正是这把锁的语义，加节点可以，抢走当前选中不行
    if (!m_bSelectionLocked && bSelect) {   // 20261011 ZJH Q2b 评审 I1：插入宏里不选中（选中会触发同步，把半截状态写进方案）
        {
            const QSignalBlocker blocker(scene());  // 20261031 ZJH 改选中期间屏蔽场景信号
            scene()->clearSelection();              // 20261031 ZJH 先清掉原来的选中
            pItem->setSelected(true);               // 20261031 ZJH 选中新卡片
        }
        // 20260907 ZJH 终审 I4：上面那段 QSignalBlocker(scene()) 连 QGraphicsScene::changed 一起挡掉，
        // 屏蔽期间 clearSelection()/setSelected(true) 的增量脏区随之丢失——刚拖进来的卡片可能没有那圈琥珀
        // 选中框、上一个选中卡片的框也可能擦不掉。补一帧全画（同 restoreLockedSelection / deleteSelection
        // 的既有守卫）；排在写 m_strSelectedEmitted 之前，与另两处"blocker 一关就补画"
        // 的写法保持一致
        viewport()->update();
        m_strSelectedEmitted = strName;  // 20261031 ZJH 去重用的记录换成新节点
        emit nodeSelected(strName);      // 20261031 ZJH 通知宿主选中变了
    }
    emit modelChanged();                 // 20261031 ZJH 通知宿主模型改了
    return strName;                      // 20261031 ZJH 返回去重后的节点名
}

// ---------------------------------------------------------------- 缩放 / 键盘

void FlowCanvas::wheelEvent(QWheelEvent* pEvent) {
    // 20260907 ZJH 不看 Ctrl：画布上滚轮的唯一语义就是缩放（简报「Ctrl 无关」）。angleDelta 一格 120，
    // 除下来得到"滚了几格"，触控板的小步进也能得到小数倍率，手感连续
    const double dSteps = pEvent->angleDelta().y() / 120.0;
    if (qFuzzyIsNull(dSteps)) {              // 20261031 ZJH 没有纵向滚动量
        QGraphicsView::wheelEvent(pEvent);   // 纯横向滚动（水平滚轮/触控板横扫）：交回基类走滚动条
        return;          // 20261031 ZJH 不缩放
    }
    const double dCur = transform().m11();   // 只做等比缩放、从不旋转，m11 就是当前缩放比
    if (dCur <= 0.0) {   // 变换退化（理论上不会）：不做除法，直接吃掉事件
        pEvent->accept();                    // 20261031 ZJH 事件已处理
        return;          // 20261031 ZJH 不缩放
    }
    // 20260907 ZJH 先把"目标绝对比例"夹到 [0.25, 3]，再换算成这一次要乘的相对倍率——直接夹相对倍率是不对的，
    // 那样会在接近边界时反复越界又回弹。已经贴着边界时 dApply 恰好是 1，scale(1,1) 是空操作
    const double dTarget = qBound(kMinScale, dCur * std::pow(kZoomStep, dSteps), kMaxScale);
    scale(dTarget / dCur, dTarget / dCur);  // 20261031 ZJH 按相对倍率缩放
    pEvent->accept();   // 一定要吃掉：不然基类会把它当滚动，缩放的同时画面还在上下窜
}

// 20261031 ZJH 回到当前该有的静止手势：锁定期不能拖，其余是框选
void FlowCanvas::restoreIdleDragMode() {
    // 20260907 ZJH 修复轮 1（I4/M5 配套）：三处（松开空格、解锁、失焦复位）都要回到"当前该有的静止手势"，
    // 逻辑收在一处免得三份各写各的。锁定期是 NoDrag——ROI 编辑时压根不该拉得出框选（拉了也只会被
    // restoreLockedSelection 一次次退回，还连发一串同文案的 rejected）；其余时候是缺省的 RubberBandDrag
    setDragMode(m_bSelectionLocked ? QGraphicsView::NoDrag : QGraphicsView::RubberBandDrag);
}

// 20261031 ZJH 按键：Delete 删选中、F 适配、Esc 放弃拉线、空格进平移，其余交给基类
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
    if (mods == Qt::NoModifier) {  // 20261031 ZJH 没有真修饰键才认这几个裸键
        if (pEvent->key() == Qt::Key_Delete) {  // 20261031 ZJH Delete 键
            deleteSelection();                  // 20261031 ZJH 删掉选中的节点与连线
            pEvent->accept();                   // 20261031 ZJH 事件已处理
            return;  // 20261031 ZJH 不交给基类
        }
        if (pEvent->key() == Qt::Key_F) {       // 20261031 ZJH F 键
            fitAll();  // 20261031 ZJH 缩放到全部节点都看得见
            pEvent->accept();                   // 20261031 ZJH 事件已处理
            return;    // 20261031 ZJH 不交给基类
        }
        // 20260907 ZJH 修复轮 1（M4）：Esc 放弃正在拉的那根线。没有它的话，用户拉到一半后悔了只能随便
        // 找块空白松手（虽然也不出错，但"按 Esc 取消"是所有编辑器的肌肉记忆）。没有临时线时不吃这个键，
        // 交回基类——宿主对话框/浮层可能还等着用 Esc 关闭自己
        if (pEvent->key() == Qt::Key_Escape && m_pTempWire) {
            cancelTempWire();  // 20261031 ZJH 收掉临时线
            pEvent->accept();  // 20261031 ZJH 事件已处理
            return;            // 20261031 ZJH 不交给基类
        }
        // 20260907 ZJH 空格进平移模式。isAutoRepeat 判断不可少：按住空格系统会连发按下事件，每一次都
        // setDragMode 会把正在进行的手抓拖拽打断，表现为"按住空格拖不动"
        if (pEvent->key() == Qt::Key_Space && !pEvent->isAutoRepeat()) {
            m_bSpacePan = true;  // 20261031 ZJH 进入空格平移
            setDragMode(QGraphicsView::ScrollHandDrag);  // 20261031 ZJH 切成抓手平移
            pEvent->accept();    // 20261031 ZJH 事件已处理
            return;              // 20261031 ZJH 不交给基类
        }
    }
    QGraphicsView::keyPressEvent(pEvent);  // 20261031 ZJH 其余按键交给基类
}

// 20261031 ZJH 松开按键：松开空格时退出平移
void FlowCanvas::keyReleaseEvent(QKeyEvent* pEvent) {
    // 20260907 ZJH 松开这一下不查 modifiers()：按下空格之后用户完全可能先按住 Shift 再松空格，
    // 那时 modifiers() 已经不是 NoModifier 了；若这里也卡修饰键条件，平移态就会永久卡住（正是 I1 那类故障）
    if (pEvent->key() == Qt::Key_Space && !pEvent->isAutoRepeat()) {
        m_bSpacePan = false;     // 20261031 ZJH 退出空格平移
        restoreIdleDragMode();   // 恢复静止手势，否则松开空格后再也框选不了
        pEvent->accept();        // 20261031 ZJH 事件已处理
        return;                  // 20261031 ZJH 不交给基类
    }
    QGraphicsView::keyReleaseEvent(pEvent);  // 20261031 ZJH 其余交给基类
}

// 20261031 ZJH 失焦：空格平移、中键平移与临时线三个瞬时手势态一起复位
void FlowCanvas::focusOutEvent(QFocusEvent* pEvent) {
    // 20260907 ZJH 修复轮 1（I1，Important）：焦点一走，键盘与鼠标的"抬起"事件就都到不了本控件了。
    // 空格平移最要命——m_bSpacePan 会永久为真，dragMode 卡在 ScrollHandDrag，mousePressEvent 里
    // 端口拉线那一支被 !m_bSpacePan 挡死，用户从此再也连不出一根线，而且无论怎么点都恢复不了。
    // 触发它的都是日常操作：Alt-Tab、右键菜单、改名对话框、Task 5 的 ROI 浮层。三个瞬时手势态一起复位
    m_bSpacePan = false;
    if (m_bMiddlePan) {  // 20261031 ZJH 正在中键平移
        m_bMiddlePan = false;  // 20261031 ZJH 退出中键平移
        viewport()->unsetCursor();  // 20261031 ZJH 还原视口光标
    }
    cancelTempWire();        // 拉了一半的线跟着焦点一起作废，别留一根跟不动鼠标的僵尸虚线
    restoreIdleDragMode();   // 20261031 ZJH 回到静止手势
    QGraphicsView::focusOutEvent(pEvent);  // 20261031 ZJH 基类照常处理失焦
}

// ---------------------------------------------------------------- 鼠标（平移 / 连线 / 框选三者互斥）

void FlowCanvas::mousePressEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 中键平移自己算滚动条位移，不借 ScrollHandDrag——那个模式只认左键，要用它就得伪造一个
    // 左键事件塞进事件队列，比直接挪两个滚动条绕得多，还会和真正的左键手势打架
    if (pEvent->button() == Qt::MiddleButton) {
        m_bMiddlePan = true;  // 20261031 ZJH 进入中键平移
        m_ptPanAnchor = pEvent->position().toPoint();  // 20261031 ZJH 记下起点，之后逐帧差分
        // 20260907 ZJH 修复轮 1（M8）：光标设在 viewport() 而不是视图本身。QAbstractScrollArea 的鼠标事件
        // 都发生在视口里，视口有自己的光标；设在外层视图上会被视口的光标盖住，用户看不到抓手反馈
        viewport()->setCursor(Qt::ClosedHandCursor);
        pEvent->accept();  // 20261031 ZJH 事件已处理
        return;            // 20261031 ZJH 不交给基类
    }
    // 20260907 ZJH 三种左键手势的优先级：空格平移 > 从输出端口拉线 > 交给基类（拖动节点 / 框选）。
    // 空格按住时一律不抢端口——平移和连线同时进行毫无意义，而且松手时两边都想处理这一次 release
    if (pEvent->button() == Qt::LeftButton && !m_bSpacePan && m_pModel) {
        PortItem* pPort = portAt(pEvent->position().toPoint());  // 20261031 ZJH 按下处的端口
        if (pPort && pPort->isOutput()) {   // 只有输出端口能拉出线；点输入端口不做任何事，落到基类当普通点击
            startTempWire(pPort, mapToScene(pEvent->position().toPoint()));  // 20261031 ZJH 从这个输出端口拉临时线
            pEvent->accept();               // 20261031 ZJH 事件已处理
            return;  // 20261031 ZJH 不交给基类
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
            m_bLeftPan = true;  // 20261031 ZJH 记下是本类切的拖拽模式，松手时还原
            setDragMode(QGraphicsView::ScrollHandDrag);  // 20261031 ZJH 临时切成抓手平移，交给基类处理拖拽
        }
    }
    QGraphicsView::mousePressEvent(pEvent);              // 20261031 ZJH 其余交给基类：拖节点、框选、平移
}

// 20261031 ZJH 鼠标移动：先自愈丢失的抬起，再按中键平移、拖临时线或交给基类
void FlowCanvas::mouseMoveEvent(QMouseEvent* pEvent) {
    // 20260907 ZJH 修复轮 1（C1 第三道闸 / M3）自愈：两个"按住期间"的手势都以按键真的还按着为前提。
    // 抬起事件是可能丢的——右键菜单、模态对话框、Alt-Tab、鼠标拖出窗口后在别处松手，都会让 release 走丢，
    // 状态位就此永久为真。每次移动顺手核对一次 buttons()：按键已经不在了就地复位，而不是等一个永不到来的抬起
    if (m_pTempWire && !(pEvent->buttons() & Qt::LeftButton)) cancelTempWire();
    if (m_bMiddlePan && !(pEvent->buttons() & Qt::MiddleButton)) {  // 20261031 ZJH 中键已经不按着了却还在平移
        m_bMiddlePan = false;        // 20261031 ZJH 退出中键平移
        viewport()->unsetCursor();   // 光标是设在视口上的（见 mousePressEvent），这里也必须从视口还原
    }
    if (m_bMiddlePan) {              // 20261031 ZJH 中键平移中：按本帧位移挪滚动条
        // 20260907 ZJH 逐帧差分而不是与按下点比：滚动条动过之后视口坐标系本身就跟着变了，
        // 用绝对差会越拖越偏。每次都把锚点更新成当前位置，只累加这一帧的位移
        const QPoint ptNow = pEvent->position().toPoint();
        const QPoint ptDelta = ptNow - m_ptPanAnchor;  // 20261031 ZJH 本帧的位移
        m_ptPanAnchor = ptNow;  // 20261031 ZJH 锚点更新到当前位置
        horizontalScrollBar()->setValue(horizontalScrollBar()->value() - ptDelta.x());  // 20261031 ZJH 横向滚动条反向挪
        verticalScrollBar()->setValue(verticalScrollBar()->value() - ptDelta.y());      // 20261031 ZJH 纵向滚动条反向挪
        pEvent->accept();       // 20261031 ZJH 事件已处理
        return;                 // 20261031 ZJH 不交给基类
    }
    if (m_pTempWire) {          // 20261031 ZJH 拖临时线中
        m_pTempWire->setLooseEnd(mapToScene(pEvent->position().toPoint()));   // 虚线终点跟着鼠标走
        pEvent->accept();       // 20261031 ZJH 事件已处理
        return;                 // 20261031 ZJH 不交给基类
    }
    QGraphicsView::mouseMoveEvent(pEvent);  // 20261031 ZJH 其余交给基类
}

// 20261031 ZJH 松手：结束中键平移、落临时线、还原空白处平移，并把拖动记进撤销栈
void FlowCanvas::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (m_bMiddlePan && pEvent->button() == Qt::MiddleButton) {  // 20261031 ZJH 中键平移松手
        m_bMiddlePan = false;        // 20261031 ZJH 退出中键平移
        viewport()->unsetCursor();   // 20260907 ZJH（M8）从视口还原，与按下时 viewport()->setCursor 配对
        pEvent->accept();            // 20261031 ZJH 事件已处理
        return;                      // 20261031 ZJH 不交给基类
    }
    if (m_pTempWire && pEvent->button() == Qt::LeftButton) {  // 20261031 ZJH 拖临时线时松开左键
        finishTempWire(pEvent->position().toPoint());         // 20261031 ZJH 按松手处找落点并连线
        pEvent->accept();                       // 20261031 ZJH 事件已处理
        return;  // 20261031 ZJH 不交给基类
    }
    QGraphicsView::mouseReleaseEvent(pEvent);   // 先让基类结束拖动/框选，落位之后再判断要不要补 modelChanged
    // 20260922 ZJH 空白处左键平移收尾：**排在基类之后**——先让 ScrollHandDrag 正常结束这一次拖拽，
    // 再把手势还原回静止态。提前还原会把正在进行的拖拽打断（与空格平移那条注释踩的是同一个坑）。
    // 只在自己切过时才还原，免得把锁定态 / 空格平移设的那一份顺手改掉
    if (m_bLeftPan && pEvent->button() == Qt::LeftButton) {
        m_bLeftPan = false;  // 20261031 ZJH 清掉本类切过的标记
        if (!m_bSpacePan) restoreIdleDragMode();  // 20261031 ZJH 空格没按着才回到静止手势
    }
    // 20260907 ZJH 一次拖动只在这里发一条 modelChanged（onNodeMoved 里刻意不发，理由见那里）
    if (m_bNodeMovePending && pEvent->button() == Qt::LeftButton) {
        m_bNodeMovePending = false;  // 20261031 ZJH 只补这一次
        // 20260914 ZJH M1-T7：把这次拖动记进撤销栈（先做后记：模型坐标已经在 onNodeMoved 里逐像素改过了）。
        // 只记真正位移了的节点；多个节点一起拖合成一步
        if (m_pModel) {
            QVector<QString> vecMoved;  // 20261031 ZJH 真正位移了的节点
            for (auto it = m_mapMoveStart.cbegin(); it != m_mapMoveStart.cend(); ++it) {  // 20261031 ZJH 逐个看按下前的起点
                const vision::FlowNode* pNode = m_pModel->flow().node(it.key());          // 20261031 ZJH 草稿里的节点
                // 20261031 ZJH 坐标与起点不同才算挪过
                if (pNode && (pNode->dPosX != it.value().x() || pNode->dPosY != it.value().y())) vecMoved.push_back(it.key());
            }
            // 20261031 ZJH 多个节点一起挪合成一步宏
            if (vecMoved.size() > 1) m_pModel->undoStack()->beginMacro(tr("移动 %1 个节点").arg(vecMoved.size()));
            for (const QString& strName : vecMoved) {  // 20261031 ZJH 每个挪过的节点记一条挪动命令
                const vision::FlowNode* pNode = m_pModel->flow().node(strName);  // 20261031 ZJH 草稿里的节点
                const QPointF ptFrom = m_mapMoveStart.value(strName);            // 20261031 ZJH 按下前的起点
                // 20261031 ZJH 先做后记：模型坐标已改过，第一次重做跳过
                m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, strName, ptFrom.x(), ptFrom.y(), pNode->dPosX, pNode->dPosY, true));
            }
            if (vecMoved.size() > 1) m_pModel->undoStack()->endMacro();          // 20261031 ZJH 多个节点时结束宏
        }
        m_mapMoveStart.clear();  // 20261031 ZJH 清掉起点表
        emit modelChanged();     // 20261031 ZJH 通知宿主模型改了
    }
}

// 20261031 ZJH 从输出端口开始拖一根临时虚线
void FlowCanvas::startTempWire(PortItem* pFromPort, const QPointF& ptScene) {
    cancelTempWire();   // 防御：上一根没收干净就再拉一根，会漏掉一个图元永远留在场景里
    m_pDragFromPort = pFromPort;  // 20261031 ZJH 记下起点端口
    // 20260907 ZJH 临时线复用 WireItem：两端名字留空（它还不对应任何一条 FlowEdge），终点用 setLooseEnd 给
    m_pTempWire = new WireItem(QString(), QString(), pFromPort, nullptr);
    m_pTempWire->setDashed(true);                                    // 虚线 = "还没成立"
    m_pTempWire->setFlag(QGraphicsItem::ItemIsSelectable, false);    // 它不是编辑对象，不该被框选进来
    m_pTempWire->setAcceptHoverEvents(false);                        // 也不需要悬停加粗——它就在鼠标底下
    m_pTempWire->setToolTip(QString());                              // 名字是空的，别显示一个「 → 」的空提示
    m_pTempWire->setZValue(3.0);                                     // 压在所有卡片之上，拖过节点时不会钻到背后
    m_pTempWire->setLooseEnd(ptScene);  // 20261031 ZJH 终点先放在按下处
    scene()->addItem(m_pTempWire);      // 20261031 ZJH 加进场景
}

// 20261031 ZJH 无条件收掉临时线并清空两个拖拽指针
void FlowCanvas::cancelTempWire() {
    delete m_pTempWire;        // delete 空指针合法；QGraphicsItem 析构自动脱离场景
    m_pTempWire = nullptr;     // 20261031 ZJH 临时线已删
    m_pDragFromPort = nullptr;  // 20261031 ZJH 起点端口清空
}

// 20261031 ZJH 松手落线：落在别的卡片上就经模型连线并绑定输入图，被拒时提示
void FlowCanvas::finishTempWire(const QPoint& ptView) {
    PortItem* pFromPort = m_pDragFromPort;  // 20261031 ZJH 起点端口，收线前先拿到
    cancelTempWire();   // 20260907 ZJH 先无条件收线（简报「任何情况删临时线」），后面无论成败都不会再留下这根虚线
    if (!pFromPort || !pFromPort->nodeItem() || !m_pModel) return;  // 20261031 ZJH 起点或模型已不在就不连
    NodeItem* pToNode = dropTargetNode(ptView);                     // 20261031 ZJH 松手处的落点卡片
    if (!pToNode) return;   // 松在空白处：用户放弃这次连线，属正常操作，不提示
    // 20260907 ZJH 修复轮 1（M2）：落点就是起点那张卡片自己时静默返回，不去惊动模型。最常见的触发不是
    // "用户想连自环"，而是"在输出端口上按下又原地抬起"（一次普通点击）——那也会走到这里，落点算出来
    // 正是本卡片，模型如实回一句「节点 X 自环」，提示区就毫无来由地弹出一条错误。真想连自环的人不存在
    if (pToNode == pFromPort->nodeItem()) return;

    const QString strFrom = pFromPort->nodeItem()->nodeName();  // 20261031 ZJH 起点节点名
    const QString strTo = pToNode->nodeName();                  // 20261031 ZJH 终点节点名
    // 20261011 ZJH Q2a 评审（次要 10 升重要）：手拖连线连进锁着的节点同样拒（同 connectWithBind）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);  // 20261031 ZJH 说原因
        return;                 // 20261031 ZJH 不连
    }
    QString     strErr;         // 20261031 ZJH 被拒原因
    QStringList lstCycle;       // 20261031 ZJH 成环时环上及其下游的节点
    if (!m_pModel->connect(strFrom, strTo, &strErr, &lstCycle)) {  // 20261031 ZJH 先经模型直接连，被拒（成环、重复等）时草稿不变
        // 20260907 ZJH 被拒时模型保证草稿一字未改，画布这边也就只需要报一声。成环还额外把环上及其下游
        // 节点闪一下红框——只给一句"连线会成环"，用户在几十个节点里根本找不到环在哪
        emit rejected(strErr);
        if (!lstCycle.isEmpty()) highlightCycle(lstCycle);  // 20261031 ZJH 有环就闪一下红框
        return;  // 20261031 ZJH 不连
    }
    createWireItem(strFrom, strTo);  // 20261031 ZJH 连上了，补一根正式连线图元
    // 20260918 ZJH P1「连线即数据」（用户 09-18 对照 XXVision）：连线本身 + 它引起的「输入图键」绑定打成
    // **一个宏**——用户点一次 Ctrl+Z 得到的该是"回到画这根线之前"，而不是"线断了但参数还指着上游"。
    // 绑定要在 ConnectCommand 之后算：imageKeyForUpstream 会沿首前驱链上溯，那条链得先有这条新边才对
    m_pModel->undoStack()->beginMacro(tr("连接 %1 → %2").arg(strFrom, strTo));
    m_pModel->pushCommand(new ConnectCommand(*m_pModel, strFrom, strTo, true));   // 20260914 ZJH M1-T7：先做后记（被拒时上面已经提示并返回）
    bindImageInputAfterConnect(strFrom, strTo);  // 20261031 ZJH 下游输入图绑到上游那条链出的图
    const QString strLinkHint = runLinkHook({strTo});   // 20261101 ZJH F2：位置来源空着的位置修正接上能出点的上游时自动接来源（同一个宏）
    m_pModel->undoStack()->endMacro();           // 20261031 ZJH 结束宏
    emit modelChanged();  // 20261031 ZJH 通知宿主模型改了
    if (!strLinkHint.isEmpty()) emit hinted(strLinkHint);   // 20261101 ZJH F2：自动接了来源要说出来（改了参数）
}

// ---------------------------------------------------------------- 命中测试

// 20261031 ZJH 把命中的图元归到它所属的节点卡片，端口算它的卡片
NodeItem* FlowCanvas::nodeUnder(QGraphicsItem* pItem) const {
    if (!pItem) return nullptr;  // 20261031 ZJH 没命中返回空
    if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) return pNode;  // 20261031 ZJH 本身就是卡片
    // 点到端口时也算点到它所属的卡片：端口是卡片的一部分，右键菜单等场合没必要区分
    if (PortItem* pPort = qgraphicsitem_cast<PortItem*>(pItem)) return pPort->nodeItem();
    return nullptr;  // 20261031 ZJH 其余图元不算
}

// 20261031 ZJH 视口坐标下最上层的端口，没有返回空
PortItem* FlowCanvas::portAt(const QPoint& ptView) const {
    // 20260907 ZJH 用 items(点) 而不是 itemAt(点)：itemAt 只回最上面那一个，若鼠标压在端口与卡片的重叠处
    // 而端口恰好不是最上层就会漏判。这里顺着 z 序从上往下扫，取第一个端口，语义更稳
    for (QGraphicsItem* pItem : items(ptView)) {
        if (PortItem* pPort = qgraphicsitem_cast<PortItem*>(pItem)) return pPort;  // 20261031 ZJH 第一个端口就返回
    }
    return nullptr;  // 20261031 ZJH 这里没有端口
}

// 20261031 ZJH 连线松手处的落点卡片：输入端口或卡片体都算
NodeItem* FlowCanvas::dropTargetNode(const QPoint& ptView) const {
    for (QGraphicsItem* pItem : items(ptView)) {                // 20261031 ZJH 顺着 z 序从上往下看
        if (PortItem* pPort = qgraphicsitem_cast<PortItem*>(pItem)) {  // 20261031 ZJH 命中的是端口
            if (!pPort->isOutput()) return pPort->nodeItem();   // 正中输入端口：最精确的落点
            continue;   // 松在别人的输出端口上不是合法终点，继续往下找卡片体
        }
        // 20260907 ZJH 松在卡片体上也算落到它的输入端（比简报的"必须命中输入端口"宽松一档）：10px 的小圆点
        // 要求像素级对准太苛刻，节点编辑器普遍允许"丢到卡片上"。落到自己身上会被模型判自环并如实报错，不会静默出错
        if (NodeItem* pNode = qgraphicsitem_cast<NodeItem*>(pItem)) return pNode;
    }
    return nullptr;  // 20261031 ZJH 这里没有可落的卡片
}

// ---------------------------------------------------------------- 右键菜单

void FlowCanvas::contextMenuEvent(QContextMenuEvent* pEvent) {
    // 20260907 ZJH 修复轮 1（C1，Critical）：弹菜单之前无条件收线。拖线途中按右键会走到这里，而模态菜单
    // 会吃掉随后的左键抬起，finishTempWire 永远等不到——临时线于是永远留在场景里跟着光标跑，还会一路吞掉
    // 基类调用让平移/框选全失灵；更糟的是它此刻就在 itemAt 命中范围内（z=3、shape 10px 带），
    // 「删除连线」会把它 delete 掉而 m_pTempWire 不置空，之后 mouseMoveEvent 对已释放对象 setLooseEnd，
    // 再来一次 cancelTempWire 就是 double free。收线放在最前面，这一整串路径一次性掐断
    cancelTempWire();
    if (!m_pModel) {  // 20261031 ZJH 没有模型时交给基类
        QGraphicsView::contextMenuEvent(pEvent);  // 20261031 ZJH 基类的缺省菜单
        return;       // 20261031 ZJH 不弹本类菜单
    }
    QGraphicsItem* pHit = itemAt(pEvent->pos());  // 20261031 ZJH 右键处的图元
    NodeItem*      pNode = nodeUnder(pHit);       // 20261031 ZJH 归到所属卡片，没有就是空
    WireItem*      pWire = qgraphicsitem_cast<WireItem*>(pHit);  // 20261031 ZJH 右键处是不是连线

    QMenu    menu(this);  // 20261031 ZJH 右键菜单
    QAction* pActRename = nullptr;  // 20261031 ZJH 重命名
    QAction* pActDelete = nullptr;  // 20261031 ZJH 删除节点或连线
    QAction* pActCopy = nullptr;    // 20261031 ZJH 复制参数
    QAction* pActPaste = nullptr;   // 20261031 ZJH 粘贴参数
    QAction* pActFit = nullptr;     // 20261031 ZJH 适配全图
    QAction* pActLayout = nullptr;  // 20261031 ZJH 自动布局
    QAction* pActRunTo = nullptr;   // 20260909 ZJH U1-d Task 3：节点分支的「运行到此」（20260918 起 ▶ 归了单跑，这项只在菜单里）
    QAction* pActRunOnly = nullptr;      // 20260918 ZJH 用户 09-18：「只运行本节点」，与卡片 ▶ 同一条出口
    QAction* pActToggleEnable = nullptr;  // 20260918 ZJH 用户 09-18：「停用/启用本节点」
    // 20260914 ZJH M1-T7b：节点整体复制/粘贴 + 多选对齐/分布
    QAction* pActCopyNodes = nullptr;
    QAction* pActPasteNodes = nullptr;                       // 20261031 ZJH 粘贴节点
    QMap<QAction*, NodeAlignMode> mapAlign;                  // 20261031 ZJH 对齐子菜单的项与对齐方式
    const QStringList lstSelected = selectedNodes();         // 20261031 ZJH 当前选中的节点名
    const QPointF ptMenuScene = mapToScene(pEvent->pos());   // 粘贴的落点：菜单弹出的地方

    if (pNode) {  // 20261031 ZJH 右键在卡片上：节点菜单
        // 20260909 ZJH U1-d Task 3：「运行到此」排在最前面并单独隔开——它是这个菜单里唯一"跑一次"的动作，
        // 其余都是编辑动作（改名/删除/参数），混在一起容易误点。**锁定期不禁用它**：m_bSelectionLocked 挡的是
        // "改动画布内容/选中"（ROI 编辑期改了就提交无门），而本地试跑一不改模型、二不改选中，正是 ROI 编辑
        // 期间用户最想做的事（画完框立刻跑一遍看效果）
        // 20260918 ZJH 用户 09-18「单个节点运行」：两项并列，「只运行本节点」排在前面并与卡片 ▶ 同一条出口——
        // 它是调参时最常点的那个；「运行到此」保留原语义（上游全部重跑），换了参考图/换了图之后要用它
        pActRunOnly = menu.addAction(keys::menuText(tr("只运行本节点"), keys::runOnly()));   // 20260925 ZJH A4：右侧标出按键
        pActRunTo = menu.addAction(keys::menuText(tr("运行到此（含上游）"), keys::runTo()));    // 20261031 ZJH 运行到此，上游全部重跑
        menu.addSeparator();  // 20261031 ZJH 运行与编辑动作之间隔开
        // 20260918 ZJH 用户 09-18 节点勾选：与卡片左上角的勾选框同一条出口。菜单里也留一份——
        // 卡片缩得很小时（画布缩放到 30%）那个小方块不好点
        {
            // 20261031 ZJH 草稿里的这个节点，用来看它现在是否启用
            const vision::FlowNode* pModelNodeForEnable = m_pModel ? m_pModel->flow().node(pNode->nodeName()) : nullptr;
            const bool bNowEnabled = !pModelNodeForEnable || pModelNodeForEnable->bEnabled;  // 20261031 ZJH 节点不在草稿里时当作启用
            pActToggleEnable = menu.addAction(bNowEnabled ? tr("停用本节点") : tr("启用本节点"));      // 20261031 ZJH 按现状写停用或启用
            m_bMenuEnableTarget = !bNowEnabled;  // 20261031 ZJH 记下点了要切到的值
        }
        menu.addSeparator();                     // 20261031 ZJH 隔开
        pActRename = menu.addAction(keys::menuText(tr("重命名"), keys::rename()));  // 20261031 ZJH 重命名
        pActDelete = menu.addAction(keys::menuText(tr("删除"), keys::remove()));   // 20261031 ZJH 删除
        menu.addSeparator();                     // 20261031 ZJH 隔开
        pActCopy = menu.addAction(tr("复制参数"));   // 20261031 ZJH 复制参数
        pActPaste = menu.addAction(tr("粘贴参数"));  // 20261031 ZJH 粘贴参数
        // 20260907 ZJH 粘贴只对"复制过 + 同类型"开放：跨类型的参数键根本对不上，与其粘完再报错，不如直接灰掉，
        // 用户一眼就知道这两个节点不是一类。查类型走模型（画布这边的 NodeItem 也存着类型，但以模型为准更可靠）
        const vision::FlowNode* pModelNode = m_pModel->flow().node(pNode->nodeName());
        pActPaste->setEnabled(m_bHasCopied && pModelNode && pModelNode->strType == m_strCopiedType);  // 20261031 ZJH 复制过且同类型才能粘贴
        menu.addSeparator();  // 20261031 ZJH 隔开
        // 20260914 ZJH M1-T7b：整节点复制（选中集，未选中就是右键这一张）；粘贴落到菜单弹出处
        pActCopyNodes = menu.addAction(keys::menuText(lstSelected.size() > 1 ? tr("复制 %1 个节点").arg(lstSelected.size()) : tr("复制节点"), keys::copyNodes()));
        pActPasteNodes = menu.addAction(keys::menuText(tr("粘贴节点"), keys::pasteNodes()));  // 20261031 ZJH 粘贴节点到菜单弹出处
        pActPasteNodes->setEnabled(hasNodeClipboard());  // 20261031 ZJH 剪贴板里有节点才可用
        if (lstSelected.size() >= 2) {                   // 20261031 ZJH 选中至少两张才给对齐
            QMenu* pAlign = menu.addMenu(tr("对齐 %1 个节点").arg(lstSelected.size()));        // 20261031 ZJH 对齐子菜单
            // 20261031 ZJH 六种对齐方式
            for (NodeAlignMode mode : {NodeAlignMode::Left, NodeAlignMode::HCenter, NodeAlignMode::Right,
                                       NodeAlignMode::Top, NodeAlignMode::VCenter, NodeAlignMode::Bottom}) {
                mapAlign.insert(pAlign->addAction(nodeAlignName(mode)), mode);            // 20261031 ZJH 每种对齐一项
            }
            pAlign->addSeparator();  // 20261031 ZJH 对齐与分布之间隔开
            for (NodeAlignMode mode : {NodeAlignMode::DistributeH, NodeAlignMode::DistributeV}) {  // 20261031 ZJH 两种分布方式
                QAction* pAct = pAlign->addAction(nodeAlignName(mode));  // 20261031 ZJH 分布的一项
                pAct->setEnabled(lstSelected.size() >= 3);   // 两张之间没有"中间"可分
                mapAlign.insert(pAct, mode);                 // 20261031 ZJH 记下这一项对应的方式
            }
        }
    } else if (pWire) {  // 20261031 ZJH 右键在连线上：只给删除
        pActDelete = menu.addAction(keys::menuText(tr("删除连线"), keys::remove()));  // 20261031 ZJH 删除连线
    } else {  // 20261031 ZJH 右键在空白处：适配、布局与粘贴
        pActFit = menu.addAction(tr("适配全图"));  // 20261031 ZJH 适配全图
        pActLayout = menu.addAction(tr("自动布局"));  // 20261031 ZJH 自动布局
        menu.addSeparator();                      // 20261031 ZJH 隔开
        pActPasteNodes = menu.addAction(keys::menuText(tr("粘贴节点"), keys::pasteNodes()));   // 20260914 ZJH M1-T7b：空白处也能粘
        pActPasteNodes->setEnabled(hasNodeClipboard());  // 20261031 ZJH 剪贴板里有节点才可用
    }

    QAction* pChosen = menu.exec(pEvent->globalPos());   // 20261031 ZJH 模态弹出，返回点中的项
    pEvent->accept();       // 20261031 ZJH 事件已处理
    if (!pChosen) return;   // 用户按 Esc 或点到菜单外面：什么都不做

    // 20260914 ZJH M1-T7b：整节点复制/粘贴与对齐——先于下面那串既有分支判断，各自处理完就返回
    if (pActCopyNodes && pChosen == pActCopyNodes) {
        if (lstSelected.isEmpty() && pNode) selectNode(pNode->nodeName());   // 右键的那张没被选中：复制它自己
        copySelection();  // 20261031 ZJH 复制选中的节点
        return;           // 20261031 ZJH 处理完
    }
    if (pActPasteNodes && pChosen == pActPasteNodes) {  // 20261031 ZJH 点了粘贴节点
        pasteFromClipboard(&ptMenuScene);               // 20261031 ZJH 粘到菜单弹出处
        return;  // 20261031 ZJH 处理完
    }
    if (mapAlign.contains(pChosen)) {                   // 20261031 ZJH 点了某种对齐或分布
        alignSelection(mapAlign.value(pChosen));        // 20261031 ZJH 按这种方式对齐
        return;  // 20261031 ZJH 处理完
    }

    if (pChosen == pActRunOnly && pNode) {              // 20261031 ZJH 只运行本节点
        emit runOnlyNodeRequested(pNode->nodeName());   // 20260918 ZJH 用户 09-18：与卡片 ▶ 同一条出口
    } else if (pChosen == pActToggleEnable && pNode) {  // 20261031 ZJH 停用或启用本节点
        // 20260918 ZJH 用户 09-18 节点勾选：与卡片上的勾选框走同一套（命令 + 重画 + 播报），不另开一条写路径
        // 20260925 ZJH A4：那「同一套」原先是在这里又抄了一遍，现在真的是同一个函数
        setNodeEnabledInteractive(pNode->nodeName(), m_bMenuEnableTarget);
    } else if (pChosen == pActRunTo && pNode) {       // 20261031 ZJH 运行到此
        emit runToNodeRequested(pNode->nodeName());   // 20260909 ZJH U1-d Task 3：上游全部重跑那一路
    } else if (pChosen == pActRename && pNode) {      // 20261031 ZJH 重命名
        promptRename(pNode->nodeName());              // 20261031 ZJH 弹输入框改名
    } else if (pChosen == pActDelete && pNode) {      // 20261031 ZJH 删除节点
        // 20260907 ZJH 走和 Delete 键同一条路：先补两个前置检查（锁定、模型在），再复用 removeNodeInternal
        if (m_bSelectionLocked) {
            emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));  // 20261031 ZJH 说已锁定
        } else if (const QString strWhy = nodeLockReason(pNode->nodeName()); !strWhy.isEmpty()) {  // 20261031 ZJH 节点结构锁住了
            emit rejected(strWhy);   // 20261011 ZJH Q2a-T11 节点结构锁
        } else {                     // 20261031 ZJH 可以删
            const QString strDeleted = pNode->nodeName();   // 20260927 ZJH ②：删完点名引用者要用（删之后 pNode 已析构）
            const QHash<QString, QStringList> mapDeleted = deletedRefNames({strDeleted});   // 20260927 ZJH ② 复查 C11：删之前收方案名
            if (removeNodeInternal(strDeleted, nullptr)) {  // 20261031 ZJH 删成了才通知并点名引用者
                emit modelChanged();                        // 20261031 ZJH 通知宿主模型改了
                reportDanglingAfterDelete(mapDeleted);      // 20261031 ZJH 点名还引用着它的节点
            }
        }
    } else if (pChosen == pActDelete && pWire) {            // 20261031 ZJH 删除连线
        deleteWire(pWire);  // 20261031 ZJH 删掉这一条连线
    } else if (pChosen == pActCopy && pNode) {  // 20261031 ZJH 复制参数
        copyParams(pNode->nodeName());  // 20261031 ZJH 拷进画布私有的剪贴内容
    } else if (pChosen == pActPaste && pNode) {  // 20261031 ZJH 粘贴参数
        pasteParams(pNode->nodeName());  // 20261031 ZJH 粘到这个节点上
    } else if (pChosen == pActFit) {     // 20261031 ZJH 适配全图
        fitAll();                        // 20261031 ZJH 缩放到全部节点都看得见
    } else if (pChosen == pActLayout) {  // 20261031 ZJH 自动布局
        // 20260907 ZJH 修复轮 1（I4）：锁定期拒绝自动布局。它会把每个节点挪到新坐标并整体 rebuildScene()，
        // 而 ROI 浮层是按"节点此刻在屏幕上的位置"叠上去的——场景在它底下被换掉，浮层就悬在一个空位上，
        // 用户对着错误的位置画完框再提交，配方直接被写坏
        if (m_bSelectionLocked) {
            emit rejected(tr("正在编辑 ROI，已锁定，无法自动布局"));  // 20261031 ZJH 说已锁定
            return;  // 20261031 ZJH 不布局
        }
        // 20260907 ZJH 自动布局只改坐标，节点与边一个不动，但坐标是逐个节点改的，与其挨个 setPos 同步，
        // 不如整体重建一次场景——重建路径本来就要维护（setModel 也走它），少一条平行代码就少一处会走样的地方
        m_pModel->pushCommand(new AutoLayoutCommand(*m_pModel));   // 20260914 ZJH M1-T7：经命令排（撤销逐个挪回）
        rebuildScene();  // 20261031 ZJH 按模型重建场景
        emit modelChanged();  // 20261031 ZJH 通知宿主模型改了
    }
}

// 20261031 ZJH 全选全部节点卡片，锁定期不动选中
void FlowCanvas::selectAll() {
    // 20260914 ZJH M1-T7：Ctrl+A。锁定期不动选中（那正是这把锁的语义）。QSignalBlocker 同 deleteSelection 的理由：
    // 逐个 setSelected 会让场景发 N 次 selectionChanged，末尾手工播报一次最终结果即可
    if (m_bSelectionLocked || !scene()) return;
    {
        const QSignalBlocker blocker(scene());  // 20261031 ZJH 逐个选中期间屏蔽场景信号
        for (NodeItem* pNode : m_mapNodes) pNode->setSelected(true);  // 20261031 ZJH 每张卡片都选上
    }
    viewport()->update();                       // 20261031 ZJH 屏蔽信号期间丢了脏区，补一帧全画
    onSelectionChanged();                       // 20261031 ZJH 手工播报一次最终选中结果
}

// 20261031 ZJH 当前选中的全部节点名，按节点名顺序
QStringList FlowCanvas::selectedNodes() const {
    QStringList lst;  // 20261031 ZJH 选中的节点名
    if (!scene()) return lst;  // 20261031 ZJH 还没有场景时返回空
    // 20260914 ZJH 按 m_mapNodes 的顺序（节点名字典序）给，而不是 selectedItems() 的顺序——后者随点选顺序变，
    // 复制/粘贴出来的名字顺序要稳定
    for (auto it = m_mapNodes.cbegin(); it != m_mapNodes.cend(); ++it) {
        if (it.value()->isSelected()) lst << it.key();  // 20261031 ZJH 选中的收下名字
    }
    return lst;  // 20261031 ZJH 返回选中的节点名
}

// 20261031 ZJH 复制选中节点：连参数一起编码进系统剪贴板
void FlowCanvas::copySelection() {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    const QStringList lst = selectedNodes();  // 20261031 ZJH 选中的节点名
    if (lst.isEmpty()) { emit hinted(tr("先选中要复制的节点")); return; }  // 20261031 ZJH 没选中时提示先选
    // 20260926 ZJH D1-A1：拷**有效**参数——草稿对已有节点是装载时的旧值，面板后来调过的拷不到，粘出来的新节点带着旧参数
    const QByteArray baData = encodeFlowNodes(m_pModel->effectiveFlow(), lst);
    if (baData.isEmpty()) return;  // 20261031 ZJH 编码失败就不动剪贴板
    auto* pMime = new QMimeData;   // 所有权交给剪贴板
    pMime->setData(QLatin1String(kMimeFlowNodes), baData);  // 20261031 ZJH 按本程序的节点数据类型放数据
    QApplication::clipboard()->setMimeData(pMime);          // 20261031 ZJH 交给系统剪贴板
    // 20261031 ZJH 提示复制了几个、怎么粘贴
    emit hinted(tr("已复制 %1 个节点（含参数），Ctrl+V 粘贴，跨工位也行").arg(lst.size()));
}

// 20261031 ZJH 系统剪贴板里有没有本程序的节点数据
bool FlowCanvas::hasNodeClipboard() const {
    const QMimeData* pMime = QApplication::clipboard()->mimeData();  // 20261031 ZJH 剪贴板当前内容
    return pMime && pMime->hasFormat(QLatin1String(kMimeFlowNodes));  // 20261031 ZJH 有内容且带节点数据类型才算有
}

// 20261031 ZJH 从系统剪贴板粘贴节点：给了场景点就把整组左上角放到那里，否则原位偏移
void FlowCanvas::pasteFromClipboard(const QPointF* pAtScene) {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法粘贴")); return; }  // 20261031 ZJH 锁定期拒绝粘贴
    const QMimeData* pMime = QApplication::clipboard()->mimeData();              // 20261031 ZJH 剪贴板当前内容
    // 20261031 ZJH 剪贴板里没有节点数据时提示
    if (!pMime || !pMime->hasFormat(QLatin1String(kMimeFlowNodes))) { emit hinted(tr("剪贴板里没有节点")); return; }
    const QByteArray baData = pMime->data(QLatin1String(kMimeFlowNodes));        // 20261031 ZJH 节点数据
    // 20260914 ZJH 落点：给了场景点就把整组的左上角挪到那里；没给（Ctrl+V）就原位偏移 (40,40)——紧贴原件右下，
    // 一眼看出"这是刚粘出来的那份"，又不完全盖住原件
    double dOffX = 40, dOffY = 40;
    if (pAtScene) {  // 20261031 ZJH 给了落点：算整组左上角到落点的偏移
        QVector<vision::FlowNode> vecNodes;  // 20261031 ZJH 解出来的节点
        QString strErr;                      // 20261031 ZJH 解码失败原因，这里不用
        if (decodeFlowNodes(baData, &vecNodes, nullptr, &strErr) && !vecNodes.isEmpty()) {  // 20261031 ZJH 解得出且不空才按落点算偏移
            double dMinX = vecNodes[0].dPosX, dMinY = vecNodes[0].dPosY;                    // 20261031 ZJH 整组左上角，从第一个节点起
            // 20261031 ZJH 找全部节点坐标的最小值
            for (const vision::FlowNode& n : vecNodes) { dMinX = std::min(dMinX, n.dPosX); dMinY = std::min(dMinY, n.dPosY); }
            dOffX = pAtScene->x() - dMinX;  // 20261031 ZJH 横向偏移
            dOffY = pAtScene->y() - dMinY;  // 20261031 ZJH 纵向偏移
        }
    }
    const QStringList lstNew = pasteFlowNodes(*m_pModel, baData, dOffX, dOffY);  // 20261031 ZJH 按偏移把节点与连线粘进模型，返回新节点名
    if (lstNew.isEmpty()) { emit rejected(tr("剪贴板里的节点数据坏了，没有粘贴")); return; }     // 20261031 ZJH 一个也没粘上说明数据坏了
    rebuildScene();   // 粘出来的是一组节点加连线，整体按模型重建最省事（同撤销/自动布局）
    {
        const QSignalBlocker blocker(scene());  // 20261031 ZJH 改选中期间屏蔽场景信号
        scene()->clearSelection();              // 20261031 ZJH 先清掉原来的选中
        // 20261031 ZJH 选中刚粘出来的节点
        for (const QString& strName : lstNew) if (NodeItem* pItem = m_mapNodes.value(strName, nullptr)) pItem->setSelected(true);
    }
    viewport()->update();                       // 20261031 ZJH 屏蔽信号期间丢了脏区，补一帧全画
    onSelectionChanged();                       // 20261031 ZJH 手工播报一次选中结果
    emit modelChanged();                        // 20261031 ZJH 通知宿主模型改了
    emit hinted(tr("已粘贴 %1 个节点：%2").arg(lstNew.size()).arg(lstNew.join(tr("、"))));  // 20261031 ZJH 提示粘了哪几个
}

// 20261031 ZJH 多选对齐或分布：算出新坐标后一步宏挪过去
void FlowCanvas::alignSelection(NodeAlignMode mode) {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法对齐")); return; }  // 20261031 ZJH 锁定期拒绝对齐
    const QStringList lst = selectedNodes();  // 20261031 ZJH 选中的节点名
    QVector<QPointF> vecPos;                  // 20261031 ZJH 各节点当前坐标
    // 20261031 ZJH 逐个取坐标
    for (const QString& strName : lst) {
        const vision::FlowNode* pNode = m_pModel->flow().node(strName);  // 20261031 ZJH 草稿里的节点
        vecPos.push_back(pNode ? QPointF(pNode->dPosX, pNode->dPosY) : QPointF());  // 20261031 ZJH 取它的坐标，找不到记原点
    }
    // 20261031 ZJH 按卡片宽高与对齐方式算新坐标
    const QVector<QPointF> vecNew = alignPositions(vecPos, NodeItem::kNodeW, NodeItem::kHeadH + NodeItem::kBodyH, mode);
    int nChanged = 0;  // 20261031 ZJH 坐标变了的节点数
    for (int i = 0; i < vecPos.size(); ++i) if (vecNew[i] != vecPos[i]) ++nChanged;  // 20261031 ZJH 数一数有几张会挪
    if (nChanged == 0) { emit hinted(tr("已经是%1了").arg(nodeAlignName(mode))); return; }  // 20261031 ZJH 都不用挪时提示已经对齐
    // 20260914 ZJH 一步宏：Ctrl+Z 一次全回去。命令走正常用法（redo 挪模型），挪完整体重建场景
    m_pModel->undoStack()->beginMacro(nodeAlignName(mode));
    for (int i = 0; i < vecPos.size(); ++i) {  // 20261031 ZJH 逐张推挪动命令
        if (vecNew[i] == vecPos[i]) continue;  // 20261031 ZJH 没变的不推
        // 20261031 ZJH 记一条从旧坐标到新坐标的挪动命令
        m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, lst[i], vecPos[i].x(), vecPos[i].y(), vecNew[i].x(), vecNew[i].y()));
    }
    m_pModel->undoStack()->endMacro();         // 20261031 ZJH 结束宏
    rebuildScene();  // 20261031 ZJH 按模型重建场景
    {
        const QSignalBlocker blocker(scene());  // 20261031 ZJH 改选中期间屏蔽场景信号
        // 20261031 ZJH 重建后把原来选中的节点选回来
        for (const QString& strName : lst) if (NodeItem* pItem = m_mapNodes.value(strName, nullptr)) pItem->setSelected(true);
    }
    viewport()->update();                       // 20261031 ZJH 屏蔽信号期间丢了脏区，补一帧全画
    onSelectionChanged();                       // 20261031 ZJH 手工播报一次选中结果
    emit modelChanged();                        // 20261031 ZJH 通知宿主模型改了
}

// 20261031 ZJH 删一个节点：与右键删除同一条路，先过锁定检查
void FlowCanvas::deleteNode(const QString& strName) {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法删除")); return; }  // 20261031 ZJH 锁定期拒绝删除
    if (const QString strWhy = nodeLockReason(strName); !strWhy.isEmpty()) { emit rejected(strWhy); return; }   // 20261011 ZJH Q2a-T11 节点结构锁
    const QHash<QString, QStringList> mapDeleted = deletedRefNames({strName});   // 20260927 ZJH ② 复查 C11：删之前收方案名
    {
        const QSignalBlocker blocker(scene());   // 同 deleteSelection：中途的 selectionChanged 会报一个马上要没的节点
        if (!removeNodeInternal(strName, nullptr)) return;   // 不在画布上：无事可做
    }
    viewport()->update();                    // 20261031 ZJH 屏蔽信号期间丢了脏区，补一帧全画
    onSelectionChanged();                    // 20261031 ZJH 播报删完后的选中
    emit modelChanged();                     // 20261031 ZJH 通知宿主模型改了
    reportDanglingAfterDelete(mapDeleted);   // 20260927 ZJH ②
}

// 20261031 ZJH 流程清单发起的改名：与右键重命名同一条路
void FlowCanvas::renameNodeInteractive(const QString& strName) {
    if (!m_pModel || !m_mapNodes.contains(strName)) return;  // 20261031 ZJH 没有模型或画布上没有这个节点时不做
    promptRename(strName);   // 锁定检查与重名拒绝都在它里面
}

// 20261031 ZJH 停用或启用一个节点：卡片、画布右键、流程清单三处共用
void FlowCanvas::setNodeEnabledInteractive(const QString& strName, bool bEnabled) {
    if (!m_pModel) return;  // 20261031 ZJH 没有模型就不做
    // 20260925 ZJH 锁定期（ROI 编辑中）拒绝：场景在浮层底下被改，框会画到错的位置上（与删除/撤销同一条理由）
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法停用/启用节点")); return; }
    if (const QString strWhy = nodeLockReason(strName); !strWhy.isEmpty()) { emit rejected(strWhy); return; }   // 20261011 ZJH Q2a-T11 节点结构锁
    const vision::FlowNode* pNode = m_pModel->flow().node(strName);  // 20261031 ZJH 草稿里的节点
    if (!pNode) return;                        // 名字不在草稿里（清单与画布刚好不同步的一瞬间）：不凭空造节点
    if (pNode->bEnabled == bEnabled) return;   // 值没变：不记一条空撤销，也不播报
    const QString strType = pNode->strType;    // 20260927 ZJH ④：先拷出来——下面推命令会改模型，不再碰这个指针
    m_pModel->pushCommand(new SetNodeEnabledCommand(*m_pModel, strName, bEnabled));  // 20261031 ZJH 推一条可撤销的停用或启用命令
    // 只重画这一张卡片而不是整个 rebuildScene()：停用不改拓扑，重建会清掉选中与临时线（09-18 那条理由）
    if (NodeItem* pItem = m_mapNodes.value(strName, nullptr)) pItem->setNodeEnabled(bEnabled);
    // 20260927 ZJH ④：停用判定 / 条件的后果当场说清（勾选框一点就生效，后果不在卡片上）——
    // 判定：用户 09-27 裁定停用即每件判不合格；条件：停用 = 关门，它后面那一支整支不适用（不是「不判断、全放行」）
    if (!bEnabled && strType == QLatin1String("Judge")) {
        // 20261031 ZJH 停用判定的后果：每件判不合格
        emit hinted(tr("已停用判定「%1」：停用判定时工位每件判不合格——要临时不判某一项，改判定的参与项").arg(strName));
    } else if (!bEnabled && strType == QLatin1String("Condition")) {  // 20261031 ZJH 停用条件的后果另说
        emit hinted(tr("已停用条件「%1」：它后面那一支每件都不跑（记「不适用」）").arg(strName));  // 20261031 ZJH 它后面那一支整支不跑
    }
    emit nodeEnableToggled(strName, bEnabled);  // 20261031 ZJH 通知宿主这张卡片的启用态变了
    emit modelChanged();                        // 20261031 ZJH 通知宿主模型改了
}

// 20261031 ZJH 上移或下移：在直线段里与前驱或后继换位，连同输入图与坐标一步宏
bool FlowCanvas::reorderInChain(const QString& strName, bool bUp) {
    if (!m_pModel) return false;  // 20261031 ZJH 没有模型就不做
    // 20261031 ZJH 锁定期拒绝调整顺序
    if (m_bSelectionLocked) { emit rejected(tr("正在编辑 ROI，已锁定，无法调整顺序")); return false; }
    if (const QString strWhy = nodeLockReason(strName); !strWhy.isEmpty()) { emit rejected(strWhy); return false; }   // 20261011 ZJH Q2a-T11 换位会改它的连线
    ReorderPlan plan;             // 20261031 ZJH 换位计划：要删的边、要加的边、换位的对象
    QString strErr;               // 20261031 ZJH 不能换位的原因
    // 20261031 ZJH 出不了计划时提示原因
    if (!planSwapInChain(m_pModel->flow(), strName, bUp, &plan, &strErr)) { emit rejected(strErr); return false; }
    // 20260914 ZJH 一步宏：换边（20260927 ZJH P4-R2 起逐对原位替换，每一步的中间态都无环），再把两张卡片的坐标也互换，画布上看得出顺序变了
    const vision::FlowNode* pA = m_pModel->flow().node(strName);
    const vision::FlowNode* pB = m_pModel->flow().node(plan.strOther);  // 20261031 ZJH 被换位的另一节点
    const QPointF ptA = pA ? QPointF(pA->dPosX, pA->dPosY) : QPointF();  // 20261031 ZJH 本节点坐标
    const QPointF ptB = pB ? QPointF(pB->dPosX, pB->dPosY) : QPointF();  // 20261031 ZJH 另一节点坐标
    // 20260927 ZJH P4：换位之后输入图跟着换（与连线绑定、删线改绑同一规则）。原先只换线不换参数：线画的是新顺序，
    // 各节点读的还是旧上游——A、B 都是预处理时，换完的顺序在画布上看着对，实际执行的图像处理顺序一点没变，而且不报错。
    // 换位**之前**按有效流程算好（草稿对已有节点是装载时的旧值）；旧有效值也此刻取好传进命令，跨过一次应用再撤销时写回它
    QVector<QPair<QString, QString>> vecRebind;   // <节点, 新图键>
    QHash<QString, QVariant> mapOldEff;           // 节点 → 改绑前的有效 imageFrom（没写按规格缺省：跨应用撤销要写得回去）
    if (m_pRegistry) {  // 20261031 ZJH 有注册表才算得出谁吃图、谁出图
        const vision::Flow flowEff = m_pModel->effectiveFlow();  // 20261031 ZJH 草稿拓扑加方案参数的有效流程
        vecRebind = rebindAfterReorder(flowEff, *m_pRegistry, plan.vecRemove, plan.vecAdd);  // 20261031 ZJH 换位后谁的输入图要改、改成什么
        for (const auto& pr : vecRebind) {                       // 20261031 ZJH 逐个要改的节点
            // 20261031 ZJH 记下它改绑前的有效输入图
            if (const vision::FlowNode* pNode = flowEff.node(pr.first)) mapOldEff.insert(pr.first, effectiveImageFrom(*m_pRegistry, *pNode));
        }
    }
    m_pModel->undoStack()->beginMacro((bUp ? tr("上移「%1」") : tr("下移「%1」")).arg(strName));  // 20261031 ZJH 开宏，撤销时一步回去
    // 20260927 ZJH P4-R2：删边与加边一一对应（P→A 换 P→B、A→B 换 B→A、B→S 换 A→S），逐对**原位**替换，各节点前驱的先后不变——
    // 原先先删后追加，汇合节点的首前驱会变成不相干的旁支（连线绑定与运行时位姿基准都沿首前驱继承）。
    // 两边条数对不上（FlowReorder 出的计划不会这样，防御）才退回先删后加
    if (plan.vecRemove.size() == plan.vecAdd.size()) {
        // 20261031 ZJH 逐对原位替换边
        for (qsizetype i = 0; i < plan.vecRemove.size(); ++i) m_pModel->pushCommand(new ReplaceEdgeCommand(*m_pModel, plan.vecRemove[i], plan.vecAdd[i]));
    } else {  // 20261031 ZJH 条数对不上时退回先删后加
        // 20261031 ZJH 先断掉计划里要删的边
        for (const vision::FlowEdge& e : plan.vecRemove) m_pModel->pushCommand(new DisconnectCommand(*m_pModel, e.strFrom, e.strTo));
        for (const vision::FlowEdge& e : plan.vecAdd) {  // 20261031 ZJH 再逐条加上计划里要加的边
            auto* pConn = new ConnectCommand(*m_pModel, e.strFrom, e.strTo);  // 20261031 ZJH 新连接命令
            pConn->setBranch(e.strBranch);   // 20261011 ZJH Q2d 评审 B-C1：分支标记照计划（默认支不能变成条件支）
            m_pModel->pushCommand(pConn);    // 20261031 ZJH 推进撤销栈
        }
    }
    // 改绑与换线同在一个宏里：一次 Ctrl+Z 把线和输入图一起还原
    for (const auto& pr : vecRebind) m_pModel->pushCommand(new SetImageInputCommand(*m_pModel, pr.first, pr.second, mapOldEff.value(pr.first)));
    const QString strLinkHint = runLinkHook({strName, plan.strOther});   // 20261101 ZJH F2：换位后上游变了的位置修正（位置来源空着）自动接来源，同一个宏
    if (pA && pB) {  // 20261031 ZJH 两个节点都在才互换坐标
        // 20261031 ZJH 本节点挪到另一节点的位置
        m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, strName, ptA.x(), ptA.y(), ptB.x(), ptB.y()));
        // 20261031 ZJH 另一节点挪到本节点原来的位置
        m_pModel->pushCommand(new MoveNodeCommand(*m_pModel, plan.strOther, ptB.x(), ptB.y(), ptA.x(), ptA.y()));
    }
    m_pModel->undoStack()->endMacro();  // 20261031 ZJH 结束宏
    rebuildScene();                     // 20261031 ZJH 按模型重建场景
    selectNode(strName);                // 20261031 ZJH 选回换位的节点
    emit modelChanged();                // 20261031 ZJH 通知宿主模型改了
    // 20261031 ZJH 提示移到了谁之前或之后
    QString strHint = (bUp ? tr("「%1」已移到「%2」之前") : tr("「%1」已移到「%2」之后")).arg(strName, plan.strOther);
    if (!vecRebind.isEmpty()) strHint += tr("，%1 个节点的输入图跟着换了").arg(vecRebind.size());   // 20260927 ZJH P4：参数变了要说出来
    if (!strLinkHint.isEmpty()) strHint += tr("；") + strLinkHint;   // 20261101 ZJH F2：自动接了来源也说出来
    emit hinted(strHint);               // 20261031 ZJH 写进提示区
    return true;                        // 20261031 ZJH 已换位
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

// 20261031 ZJH 经命令连一根线并按连线绑定下游输入图，一步宏，被拒时提示并返回假
bool FlowCanvas::connectWithBind(const QString& strFrom, const QString& strTo) {
    if (!m_pModel) return false;  // 20261031 ZJH 没有模型就不做
    // 20261011 ZJH Q2a 评审（次要 10 升重要）：连进锁着的节点（卡槽、阶段门、定位节点）多一个前驱——「或」汇合下门就管不住它了
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);    // 20261031 ZJH 说原因
        return false;             // 20261031 ZJH 被拒
    }
    // 20260927 ZJH P4：与手拖连线（onPortReleased 那段）同一条路：先试连，被拒就提示、草稿不变；连上再「先做后记」进撤销栈，
    // 输入图绑定在连线之后算（imageKeyForUpstream 要沿含这条新边的链上溯），两者一个宏
    QString strErr;
    if (!m_pModel->connect(strFrom, strTo, &strErr)) {  // 20261031 ZJH 先经模型直接连，被拒（成环、重复等）时草稿不变
        emit rejected(strErr);  // 20261031 ZJH 说原因
        return false;           // 20261031 ZJH 草稿不变
    }
    m_pModel->undoStack()->beginMacro(tr("连接 %1 → %2").arg(strFrom, strTo));      // 20261031 ZJH 开宏：连线与改绑输入图一起撤销
    m_pModel->pushCommand(new ConnectCommand(*m_pModel, strFrom, strTo, true));   // 已经连上：第一次 redo 跳过
    bindImageInputAfterConnect(strFrom, strTo);  // 20261031 ZJH 下游输入图绑到上游那条链出的图
    runLinkHook({strTo});                        // 20261101 ZJH F2：插进来的位置修正自动接来源（同一个宏；说的话由调用方从 lastLinkHint 取）
    m_pModel->undoStack()->endMacro();           // 20261031 ZJH 结束宏
    return true;  // 20261031 ZJH 已连上
}

// 20261031 ZJH 只连线、不改绑输入图，锁或成环时拒绝
bool FlowCanvas::connectPlain(const QString& strFrom, const QString& strTo, std::function<bool()> fnKeepOnUndo) {
    if (!m_pModel) return false;   // 20261011 ZJH 防御
    // 20261011 ZJH 连进锁着的节点（卡槽、阶段门、定位节点）一律拒（同 connectWithBind）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);     // 20261031 ZJH 说原因
        return false;              // 20261031 ZJH 被拒
    }
    QString strErr;   // 20261011 ZJH 成环 / 重复 / 不存在的原因
    if (!m_pModel->connect(strFrom, strTo, &strErr)) {  // 20261031 ZJH 先直接连
        emit rejected(strErr);  // 20261031 ZJH 说原因
        return false;           // 20261031 ZJH 草稿不变
    }
    auto* pCmd = new ConnectCommand(*m_pModel, strFrom, strTo, true);   // 20261011 ZJH 已经连上：第一次 redo 跳过（边加在末尾，不改目标已有的第一个前驱）
    if (fnKeepOnUndo) pCmd->setKeepOnUndo(std::move(fnKeepOnUndo));     // 20261011 ZJH Q2b 评审 I6：撤销时还有人读就不拆
    m_pModel->pushCommand(pCmd);  // 20261031 ZJH 推进撤销栈
    rebuildScene();          // 20261011 ZJH 图元跟上（藏着的画布也要对：它是选中来源）
    emit modelChanged();     // 20261011 ZJH 改了就生效：排同步
    return true;             // 20261031 ZJH 已连上
}

// 20261031 ZJH 从条件连一支到目标节点：已连着另一支就原位改挂，一步可撤销
bool FlowCanvas::connectBranch(const QString& strGate, const QString& strTo, const QString& strBranch) {
    if (!m_pModel) return false;   // 20261011 ZJH 防御
    // 20261011 ZJH 连进锁着的节点（卡槽、阶段门、定位节点）一律拒（同 connectPlain）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);     // 20261031 ZJH 说原因
        return false;              // 20261031 ZJH 被拒
    }
    QString strErr;   // 20261011 ZJH 拒绝原因
    if (m_pModel->edgeIndex(strGate, strTo) >= 0) {  // 20261031 ZJH 两点之间已有边：改挂分支标记
        // 20261011 ZJH 已连着另一支：原位改挂（下标不动 = 首前驱不变），一条命令一步撤销
        if (m_pModel->edgeBranch(strGate, strTo) == strBranch) {
            emit rejected(tr("「%1」→「%2」已经是这一支").arg(strGate, strTo));  // 20261031 ZJH 已经是这一支，不用改
            return false;  // 20261031 ZJH 被拒
        }
        m_pModel->pushCommand(new SetEdgeBranchCommand(*m_pModel, strGate, strTo, strBranch));   // 20261011 ZJH redo 当场改；改不上自己作废
        if (m_pModel->edgeBranch(strGate, strTo) != strBranch) {  // 20261031 ZJH 改完核一次，没改上就说
            emit rejected(tr("没改成：%1 → %2").arg(strGate, strTo));  // 20261031 ZJH 说没改成
            return false;  // 20261031 ZJH 被拒
        }
    } else {               // 20261031 ZJH 还没有边：新连一条
        if (!m_pModel->connect(strGate, strTo, &strErr)) {   // 20261011 ZJH 成环 / 不存在
            emit rejected(strErr);  // 20261031 ZJH 说原因
            return false;           // 20261031 ZJH 被拒
        }
        // 20261031 ZJH 要的是非空分支时给新边打上标记，打不上就撤掉这条边
        if (!strBranch.isEmpty() && !m_pModel->setEdgeBranch(strGate, strTo, strBranch, &strErr)) {
            m_pModel->disconnect(strGate, strTo);   // 20261011 ZJH 标记打不上（起点不是条件）：整条撤掉，不留半截
            emit rejected(strErr);                  // 20261031 ZJH 说原因
            return false;  // 20261031 ZJH 被拒
        }
        auto* pCmd = new ConnectCommand(*m_pModel, strGate, strTo, true);   // 20261011 ZJH 已经连上：第一次 redo 跳过
        pCmd->setBranch(strBranch);                                          // 20261011 ZJH 撤销后重做照样连成这一支
        m_pModel->pushCommand(pCmd);  // 20261031 ZJH 推进撤销栈
    }
    rebuildScene();        // 20261011 ZJH 图元跟上（藏着的画布也要对：它是选中来源）
    emit modelChanged();   // 20261011 ZJH 改了就生效：排同步
    return true;           // 20261031 ZJH 已连好
}

// 20261031 ZJH 断一条边：与右键删线同一条路，连带改绑下游输入图
bool FlowCanvas::disconnectEdge(const QString& strFrom, const QString& strTo) {
    if (!m_pModel) return false;   // 20261011 ZJH 防御
    if (m_pModel->edgeIndex(strFrom, strTo) < 0) {  // 20261031 ZJH 两点之间没有边
        emit rejected(tr("「%1」与「%2」之间没有连线").arg(strFrom, strTo));  // 20261031 ZJH 说没有这条线
        return false;              // 20261031 ZJH 被拒
    }
    if (m_bSelectionLocked) {      // 20261031 ZJH 锁定期拒绝删除
        emit rejected(tr("正在编辑 ROI，已锁定，无法删除"));  // 20261031 ZJH 说已锁定
        return false;              // 20261031 ZJH 被拒
    }
    // 20261011 ZJH 连进锁着节点的线是结构（同 deleteWire）
    if (const QString strWhy = nodeLockReason(strTo); !strWhy.isEmpty()) {
        emit rejected(strWhy);              // 20261031 ZJH 说原因
        return false;                       // 20261031 ZJH 被拒
    }
    disconnectWithRebind(strFrom, strTo);   // 20261011 ZJH 与右键删线同一条路：经命令断、连带改绑下游输入图
    rebuildScene();                         // 20261011 ZJH 图元跟上
    emit modelChanged();                    // 20261031 ZJH 通知宿主模型改了
    return true;  // 20261031 ZJH 已断开
}

// ---------------------------------------------------------------- 背景

void FlowCanvas::drawBackground(QPainter* pPainter, const QRectF& rcExposed) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题颜色
    // 20261004 ZJH 用户 10-04「主题是白色的时候画布也要变成白色」：原来借 colorImageBg（图像区按设计永远是暗的），
    // 浅色主题下画布也跟着黑。改用画布自己的令牌：深色主题取原值，浅色主题浅灰底
    pPainter->fillRect(rcExposed, t.colorCanvasBg);

    const double dScale = transform().m11();  // 20261031 ZJH 当前缩放倍数
    // 20260907 ZJH 缩得太小时网点会密到糊成一片噪声（16px 的间距在 0.3× 下只剩不到 5 个屏幕像素），
    // 而且点数按缩放的平方增长，纯属白烧 CPU。直接不画，底色本身已经够交代"这是画布"
    if (dScale < kGridMinScale) return;

    pPainter->save();                 // 20261031 ZJH 保存画笔状态，画完还原
    pPainter->setRenderHint(QPainter::Antialiasing, false);   // 1px 网点开抗锯齿只会糊成一团灰，反而看不清
    QPen penDot(t.colorCanvasLine);   // 20261004 ZJH 网点跟画布令牌（深色主题取 P3-a 之前 colorBorder 的值 #2A3140；P3-a 边框加深后两者不再同值）
    penDot.setWidth(0);   // 宽度 0 在 Qt 里是 cosmetic pen：永远 1 个物理像素，不随缩放变粗
    pPainter->setPen(penDot);         // 20261031 ZJH 套上网点画笔
    // 20260907 ZJH 起点向下取整到网格线上，保证网点位置只跟场景坐标有关——否则平移时整片网点会跟着抖
    const double dLeft = std::floor(rcExposed.left() / kGridPx) * kGridPx;
    const double dTop = std::floor(rcExposed.top() / kGridPx) * kGridPx;  // 20261031 ZJH 起点向下取整到网格线上
    QVector<QPointF> vecDots;  // 20261031 ZJH 可见区域内的全部网点
    for (double dY = dTop; dY < rcExposed.bottom(); dY += kGridPx) {      // 20261031 ZJH 逐行
        for (double dX = dLeft; dX < rcExposed.right(); dX += kGridPx) {  // 20261031 ZJH 逐列
            vecDots.push_back(QPointF(dX, dY));  // 20261031 ZJH 一个网点
        }
    }
    // 20260907 ZJH 一次 drawPoints 批量画完，而不是循环里逐点 drawPoint：后者每个点都要过一遍画笔状态机
    pPainter->drawPoints(vecDots.constData(), static_cast<int>(vecDots.size()));
    pPainter->restore();  // 20261031 ZJH 还原画笔状态
}

}
