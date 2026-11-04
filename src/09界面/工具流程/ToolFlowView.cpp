// 20261011 ZJH Q2b-T4 工具流程面板（见头文件）
#include "ToolFlowView.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "EditorKeys.h"    // keys::undo / redo：撤销快捷键（画布藏着，挂在这里）
#include "SolutionInterface.h"   // 20261015 ZJH Q13c-T3：节点上的开放标记（readNodeExposes）
#include "FlowCanvas.h"    // FlowCanvas::kMimeToolType：工具库的拖拽负载（两边只共享这一个常量）
#include "I18n.h"          // trTool：工具显示名按界面语言
#include "IconNames.h"     // 20261028 ZJH P3-b：图标名（搜索条按钮、状态角标）
#include "Icons.h"         // 20261028 ZJH P3-b：themedIcon / iconImage
#include "Theme.h"         // 主题令牌
#include "ToolCatalog.h"   // 类别、显示名、类别色
#include "FlowGroups.h"    // 20261029 ZJH 审核 A8-3：groupTailMember（插到群组之后的锚点，与 planToolInsert 共用）
#include "ToolRegistry.h"
#include "ElidedChip.h"    // 20261102 ZJH 钉图 P3：底部试跑合计按实际宽度省略、不撑左栏
#include "ThemedWidgets.h" // 20261104 ZJH S2：顶上的「工具流程」标题条（RegionHeader）

#include <QAbstractButton>   // 20261104 ZJH S2：QButtonGroup::buttonClicked 的形参
#include <QButtonGroup>      // 20261104 ZJH S2：「列表 / 画布」两段互斥
#include <QContextMenuEvent>
#include <QPushButton>       // 20261104 ZJH S2：「列表 / 画布」两段
#include <QStyle>            // 20261104 ZJH S2：换按下态后重套样式表（unpolish / polish）
#include <QDragEnterEvent>
#include <QHBoxLayout>
#include <QJsonArray>   // 20261015 ZJH Q13c-T3：读节点的开放标记数组
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMap>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QShortcut>
#include <QSlider>
#include <QStackedWidget>
#include <QTabBar>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr int kZoomMin = 50;    // 20261011 ZJH 缩放下限（%）
constexpr int kZoomMax = 200;   // 20261011 ZJH 缩放上限（%）

// 20261011 ZJH 条件节点画六边形（左右带尖角，MERLIC 的条件分支画法）
QPainterPath hexagonPath(const QRectF& rc) {
    const double dTip = std::min(12.0, rc.height() / 2.0);   // 20261011 ZJH 尖角的横向深度
    QPainterPath path;  // 20261031 ZJH 六边形路径
    path.moveTo(rc.left(), rc.center().y());                 // 20261031 ZJH 起笔：左尖角
    path.lineTo(rc.left() + dTip, rc.top());                 // 20261031 ZJH 到左上
    path.lineTo(rc.right() - dTip, rc.top());                // 20261031 ZJH 到右上
    path.lineTo(rc.right(), rc.center().y());                // 20261031 ZJH 到右尖角
    path.lineTo(rc.right() - dTip, rc.bottom());             // 20261031 ZJH 到右下
    path.lineTo(rc.left() + dTip, rc.bottom());              // 20261031 ZJH 到左下
    path.closeSubpath();  // 20261031 ZJH 回到左尖角闭合
    return path;          // 20261031 ZJH 返回六边形
}

// 20261021 ZJH Q17-P2：工具框上的耗时文字（< 1 s 写毫秒一位小数，否则秒两位小数）
QString toolFlowTimeText(qint64 nUs) {
    if (nUs < 1000000) return QStringLiteral("%1 ms").arg(static_cast<double>(nUs) / 1000.0, 0, 'f', 1);   // i18n: skip（单位）
    return QStringLiteral("%1 s").arg(static_cast<double>(nUs) / 1e6, 0, 'f', 2);                          // i18n: skip（单位）
}

// 20261011 ZJH 状态角标：0 = 不画、1 = 通过、2 = 不通过、3 = 出错 / 超时
int badgeOf(const vision::NodeBrief& b) {
    switch (b.status) {  // 20261031 ZJH 按状态分
    case abi::ToolStatus::Ok: return b.bOk ? 1 : 2;   // 20261011 ZJH 跑完了：看判定
    case abi::ToolStatus::NotFound: return 2;          // 20261011 ZJH 没找到 = 不通过
    case abi::ToolStatus::Skipped: return 0;           // 20261011 ZJH 跳过：斜纹表达，不画角标
    default: return 3;                                 // 20261011 ZJH 输入坏 / 配置错 / 失败 / 超时 / 停止
    }
}

// 20261015 ZJH Q13c-T3：这个工具开放了参数 / 结果没有（节点附加键 expose 是非空数组；流程里已有节点的附加键取方案的）
bool hasExposeMark(const vision::Flow& flow, const QString& strNode) {
    const vision::FlowNode* p = flow.node(strNode);   // 20261015 ZJH 节点
    return p && !vision::readNodeExposes(*p).isEmpty();   // 20261015 ZJH Q13c 评审 B-Q6：按读得了的项算（全是读不了的坏项不画，与工作区的开放名同口径）
}

// 20261015 ZJH Q13c-T3：方框右上角画开放标记——主色小菱形（同 MERLIC 工具流程里开放过的工具带标记；右下角留给状态角标）
void drawExposeMark(QPainter& p, const QRectF& rc, const ThemeTokens& t) {
    const QPointF ptC(rc.right() - 9.0, rc.top() + 9.0);   // 20261015 ZJH 菱形中心
    QPainterPath diamond;                                   // 20261015 ZJH 半径 5 的菱形
    diamond.moveTo(ptC.x(), ptC.y() - 5.0);  // 20261015 ZJH 从上顶点起笔
    diamond.lineTo(ptC.x() + 5.0, ptC.y());  // 20261015 ZJH 连到右顶点
    diamond.lineTo(ptC.x(), ptC.y() + 5.0);  // 20261015 ZJH 连到下顶点
    diamond.lineTo(ptC.x() - 5.0, ptC.y());  // 20261015 ZJH 连到左顶点
    diamond.closeSubpath();  // 20261015 ZJH 回到上顶点闭合，才能整块填色
    p.fillPath(diamond, t.colorPrimary);   // 20261015 ZJH 实心主色
}

// 20261028 ZJH P3-b 视觉体系：右下角状态角标——Lucide 圆形状态图标（通过 circle-check / 不通过 circle-x / 出错 circle-alert，取 OK / NG / 警示文字色），
// 垫一块面板色圆底（斜纹、选中底色上也看得清）。原来是实心色圆 + 白色 ✓ ✕ ! 字：字形随字体走样、150% 屏发糊
// 参数: ptC - 角标中心；nBadge - badgeOf 的结果（1 / 2 / 3，0 不该进来）；t - 当前主题令牌
void drawStatusBadge(QPainter& p, const QPointF& ptC, int nBadge, const ThemeTokens& t) {
    const char* szIcon = nBadge == 1 ? icons::kOk : (nBadge == 2 ? icons::kError : icons::kWarnCircle);   // 20261028 ZJH 状态 → 图标
    const IconTone tone = nBadge == 1 ? IconTone::Ok : (nBadge == 2 ? IconTone::Ng : IconTone::Warn);      // 20261028 ZJH 状态 → 语气色
    constexpr double kSide = 14.0;   // 20261028 ZJH 图标边长（逻辑像素；原来实心圆直径 12）
    p.setPen(Qt::NoPen);             // 20261028 ZJH 圆底不描边
    p.setBrush(t.colorPanel);        // 20261028 ZJH 面板色圆底：把框里的斜纹 / 字隔开
    p.drawEllipse(ptC, kSide / 2.0, kSide / 2.0);                            // 20261028 ZJH 画圆底
    const qreal dDpr = p.device() ? p.device()->devicePixelRatioF() : 1.0;   // 20261028 ZJH 按画布的缩放比渲染（150% 屏不糊）
    const QImage img = iconImage(QString::fromLatin1(szIcon), iconToneColor(t, tone), static_cast<int>(kSide), dDpr);   // 20261028 ZJH 着色位图（带缓存）
    p.drawImage(QRectF(ptC.x() - kSide / 2.0, ptC.y() - kSide / 2.0, kSide, kSide), img);   // 20261028 ZJH 按逻辑尺寸居中画
}

}  // namespace

// ============================================================================
// 20261011 ZJH 画布：只管画与把鼠标 / 键盘 / 拖放翻成对视图的调用
// ============================================================================
class ToolFlowCanvas : public QWidget {
public:
    // 20261031 ZJH 画布构造：视图是父对象，画布直接读写它的私有状态
    explicit ToolFlowCanvas(ToolFlowView* pView) : QWidget(pView), m_pView(pView) {
        setFocusPolicy(Qt::StrongFocus);   // 20261011 ZJH F2 / Del 要焦点
        setAcceptDrops(true);              // 20261011 ZJH 接工具库拖来的工具
        setMouseTracking(false);           // 20261031 ZJH 不需要悬停跟踪
    }

protected:
    void paintEvent(QPaintEvent*) override;  // 20261031 ZJH 画线、方框和拖放插入线
    // 20261031 ZJH 左键按下：普通点选中，Ctrl+点改多选
    void mousePressEvent(QMouseEvent* pEvent) override {
        setFocus(Qt::MouseFocusReason);      // 20261031 ZJH 拿焦点（F2、Del 要用）
        if (pEvent->button() != Qt::LeftButton) return;                // 20261031 ZJH 只认左键
        const QString strNode = m_pView->nodeAt(pEvent->position());   // 20261011 ZJH 点中的工具（空白 = 空）
        // 20261011 ZJH Q2d-T10：Ctrl+点 = 加进 / 移出多选（不换单选、不发 nodeClicked）
        if ((pEvent->modifiers() & Qt::ControlModifier) && !strNode.isEmpty()) {
            m_pView->toggleMulti(strNode);  // 20261031 ZJH 加进或移出多选
            return;                    // 20261031 ZJH 多选到此为止
        }
        m_pView->m_strSelected = strNode;   // 20261031 ZJH 选中点到的（空白就是取消选中）
        m_pView->m_lstMulti.clear();   // 20261011 ZJH Q2d-T10：普通点一下清掉多选
        update();                      // 20261031 ZJH 重画
        emit m_pView->nodeClicked(strNode);  // 20261031 ZJH 告诉宿主点了谁
    }
    // 20261011 ZJH Q2c-T10：双击工具 = 画布上双击卡片体（第一下按下已经选中它）；空白处不发
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() != Qt::LeftButton) return;  // 20261031 ZJH 只认左键
        const QString strNode = m_pView->nodeAt(pEvent->position());  // 20261031 ZJH 双击到的工具
        if (!strNode.isEmpty()) emit m_pView->nodeDoubleClicked(strNode);  // 20261031 ZJH 点在工具上才发
    }
    // 20261031 ZJH 右键：按需先选中，再弹菜单
    void contextMenuEvent(QContextMenuEvent* pEvent) override {
        const QString strNode = m_pView->nodeAt(pEvent->pos());            // 20261031 ZJH 右键点到的工具（空白为空）
        // 20261011 ZJH Q2d-T10：右键点在多选里——保住多选（菜单要给「组合」）；点在别的工具上才按单选
        const bool bInMulti = !strNode.isEmpty() && m_pView->m_lstMulti.contains(strNode);
        // 20261031 ZJH 不在多选里、点在工具上，且与当前选中不同或有多选：改成单选它
        if (!bInMulti && !strNode.isEmpty() && (strNode != m_pView->m_strSelected || !m_pView->m_lstMulti.isEmpty())) {
            m_pView->m_strSelected = strNode;   // 20261011 ZJH 右键先选中（同画布）
            m_pView->m_lstMulti.clear();        // 20261031 ZJH 清多选
            update();  // 20261031 ZJH 重画
            emit m_pView->nodeClicked(strNode);  // 20261031 ZJH 告诉宿主点了谁
        }
        m_pView->showContextMenu(strNode, pEvent->globalPos());  // 20261031 ZJH 弹菜单
    }
    // 20261031 ZJH 键盘：组合、拆组、删除、改名
    void keyPressEvent(QKeyEvent* pEvent) override {
        // 20261011 ZJH Q2d-T10：Ctrl+G 组合多选的、Ctrl+U 拆开选中的群组
        const QKeySequence seq(pEvent->keyCombination());
        // 20261031 ZJH Ctrl+G
        if (seq == keys::group()) {
            m_pView->groupSelection();  // 20261031 ZJH 组合多选的
            return;                     // 20261031 ZJH 已处理，不再交给基类
        }
        // 20261031 ZJH Ctrl+U
        if (seq == keys::ungroup()) {
            m_pView->ungroupSelected();                  // 20261031 ZJH 拆开选中的群组
            return;  // 20261031 ZJH 已处理，不再交给基类
        }
        const QString strSel = m_pView->m_strSelected;   // 20261011 ZJH Q2b 评审 C1：拷一份（改名框是模态的，期间刷新会改 m_strSelected）
        // 20261031 ZJH Del
        if (pEvent->key() == Qt::Key_Delete) {
            m_pView->deleteSelection();   // 20261011 ZJH Q2d 评审 B-I3：多选着全删，否则删单选的
            return;                       // 20261031 ZJH 已处理，不再交给基类
        }
        if (!m_pView->m_lstMulti.isEmpty() && pEvent->key() == Qt::Key_F2) return;   // 20261011 ZJH Q2d 评审 B-I3：多选着不改名（改谁说不清）
        // 20261031 ZJH F2：改单选的名字
        if (!strSel.isEmpty() && pEvent->key() == Qt::Key_F2) {
            emit m_pView->renameRequested(strSel);   // 20261011 ZJH F2 改名
            return;  // 20261031 ZJH 已处理，不再交给基类
        }
        // 20261031 ZJH Del 已在上面处理并返回，这一支走不到
        if (!strSel.isEmpty() && pEvent->key() == Qt::Key_Delete) {
            emit m_pView->deleteRequested(strSel);   // 20261011 ZJH Del 删除
            return;  // 20261031 ZJH 已处理，不再交给基类
        }
        QWidget::keyPressEvent(pEvent);              // 20261031 ZJH 其余按键交给基类
    }
    // 20261031 ZJH 滚轮：Ctrl+滚轮缩放，否则交给滚动区
    void wheelEvent(QWheelEvent* pEvent) override {
        // 20261031 ZJH 按着 Ctrl
        if (pEvent->modifiers() & Qt::ControlModifier) {
            const int nStep = pEvent->angleDelta().y() > 0 ? 10 : -10;   // 20261011 ZJH Ctrl+滚轮：每格 10%
            m_pView->setZoom(m_pView->zoom() + nStep / 100.0);           // 20261031 ZJH 每格改 10%
            pEvent->accept();  // 20261031 ZJH 吃掉这个事件
            return;            // 20261031 ZJH 已处理，不再交给滚动区滚动
        }
        pEvent->ignore();   // 20261011 ZJH 交给滚动区滚
    }
    // 20261031 ZJH 拖进来：只接工具库拖来的工具
    void dragEnterEvent(QDragEnterEvent* pEvent) override {
        // 20261031 ZJH 负载是工具类型才接受
        if (pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) pEvent->acceptProposedAction();
    }
    // 20261031 ZJH 拖动中：跟着鼠标算插入位置并画插入线
    void dragMoveEvent(QDragMoveEvent* pEvent) override {
        if (!pEvent->mimeData() || !pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) return;   // 20261029 ZJH 不是工具库拖来的：不接
        pEvent->acceptProposedAction();   // 20261029 ZJH 接受（光标显示能放）
        // 20261029 ZJH P3 终审修 F2：跟着鼠标画插入线——松手会插在哪个方框下面（没有 = 插到最后：线画在最后一个下面）
        QString strAnchor = m_pView->insertAnchorAt(m_pView->sceneOf(pEvent->position()));   // 20261029 ZJH 落点对应的锚点
        if (strAnchor.isEmpty() && !m_pView->m_layout.lstOrder.isEmpty()) strAnchor = m_pView->m_layout.lstOrder.last();   // 20261029 ZJH 插到最后：线画在最后一个下面
        if (strAnchor != m_pView->m_strDropAnchor) {   // 20261029 ZJH 换了位置才重画
            m_pView->m_strDropAnchor = strAnchor;   // 20261029 ZJH 记下画线的位置
            update();                               // 20261029 ZJH 重画
        }
    }
    void dragLeaveEvent(QDragLeaveEvent*) override {   // 20261029 ZJH 拖出画布
        m_pView->m_strDropAnchor.clear();   // 20261029 ZJH 拖出画布：收掉插入线
        update();                           // 20261029 ZJH 重画
    }
    // 20261031 ZJH 松手：按落点插入工具
    void dropEvent(QDropEvent* pEvent) override {
        m_pView->m_strDropAnchor.clear();   // 20261029 ZJH 松手：收掉插入线
        update();                           // 20261029 ZJH 重画
        // 20261031 ZJH 不是工具库拖来的：不接
        if (!pEvent->mimeData() || !pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) return;
        // 20261031 ZJH 取出拖来的工具类型名
        const QString strType = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(FlowCanvas::kMimeToolType)));
        if (strType.isEmpty()) return;   // 20261011 ZJH 负载坏了：安静忽略
        // 20261011 ZJH 落在工具上 = 插到它下方；空白 = 最后（20261029 ZJH P3 终审修 F2：两个工具之间的空隙 = 插在两者之间）
        m_pView->dropToolAt(strType, m_pView->sceneOf(pEvent->position()));   // 20261029 ZJH 按落点插（画布坐标换成场景坐标）
        pEvent->acceptProposedAction();  // 20261031 ZJH 接受这次拖放
    }

private:
    void drawBox(QPainter& p, const QString& strNode, const ThemeTokens& t);         // 20261031 ZJH 画一个工具框
    void drawGroupBox(QPainter& p, const QString& strGroup, const ThemeTokens& t);   // 20261011 ZJH Q2d-T10：群组（三层叠）
    ToolFlowView* m_pView = nullptr;   // 20261011 ZJH 所属视图（父对象）
};

// 20261031 ZJH 画整个画布：先线后框，最后画拖放插入线
void ToolFlowCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);  // 20261031 ZJH 在画布自身上绘制的画笔
    p.setRenderHint(QPainter::Antialiasing, true);       // 20261031 ZJH 抗锯齿
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 当前主题
    p.fillRect(rect(), t.colorCanvasBg);                 // 20261031 ZJH 铺画布底色
    // 20261031 ZJH 排布无效（空流程）：只写一句提示
    if (!m_pView->m_layout.bValid) {
        // 20261011 ZJH 空流程 / 成环：说一句怎么开始（成环的流程方案里存不下，只可能是空）
        p.setPen(t.colorTextDim);
        // 20261031 ZJH 居中写提示，四周留 12 px，可折行
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   ToolFlowView::tr("流程是空的：在下面的工具库里双击一个工具，或把它拖到这里"));
        return;  // 20261031 ZJH 提示画完就结束
    }
    p.scale(m_pView->m_dZoom, m_pView->m_dZoom);           // 20261011 ZJH 缩放
    p.translate(-m_pView->m_rcBounds.topLeft());           // 20261011 ZJH 场景原点
    const QString& strSel = m_pView->m_strSelected;        // 20261031 ZJH 选中的工具（标它的入线出线）
    // 20261011 ZJH 先画线（方框盖在线上面）
    for (const RoutedEdge& e : m_pView->m_vecEdges) {
        if (e.poly.size() < 2) continue;                   // 20261031 ZJH 不成线的跳过
        // 20261011 ZJH 选中工具的入线出线（Q2d-T10：多选着不标线）
        const bool bSel = m_pView->m_lstMulti.isEmpty() && !strSel.isEmpty() && (e.strFrom == strSel || e.strTo == strSel);
        const bool bGateLine = e.eKind == ToolEdgeKind::Gate || e.eKind == ToolEdgeKind::GateElse;   // 20261011 ZJH Q2d：条件的两支
        QColor c = bGateLine ? t.colorWarnText : t.colorTextDim;                              // 20261011 ZJH 条件的两支橙、其余灰
        if (bSel) c = t.colorPrimary;                                                         // 20261011 ZJH 选中的变蓝
        QPen pen(c, bSel ? 2.0 : 1.3);  // 20261031 ZJH 选中加粗
        if (e.eKind != ToolEdgeKind::Data) pen.setStyle(Qt::DashLine);                        // 20261011 ZJH 触发 / 条件门：虚线
        p.setPen(pen);                  // 20261031 ZJH 设画笔
        p.setBrush(Qt::NoBrush);        // 20261031 ZJH 线不填充
        p.drawPolyline(e.poly);         // 20261031 ZJH 画折线
        // 20261011 ZJH 箭头：朝下的小三角，尖在目标框顶边
        const QPointF ptEnd = e.poly.last();
        p.setPen(Qt::NoPen);            // 20261031 ZJH 箭头不描边
        p.setBrush(c);                  // 20261031 ZJH 箭头与线同色
        p.drawPolygon(QPolygonF{ptEnd, ptEnd + QPointF(-4.0, -7.0), ptEnd + QPointF(4.0, -7.0)});  // 20261031 ZJH 画箭头三角
        // 20261011 ZJH 触发 / 条件门：源端小圆点（条件门实心、触发空心）；条件门旁写「条件」。
        // Q2d：默认支空心、旁写「默认」（MERLIC：实心「条件」、空心「默认」）
        if (e.eKind != ToolEdgeKind::Data) {
            p.setPen(QPen(c, 1.3));  // 20261031 ZJH 圆点描边
            p.setBrush(e.eKind == ToolEdgeKind::Gate ? QBrush(c) : QBrush(t.colorCanvasBg));  // 20261031 ZJH 条件支实心，触发与默认支空心
            p.drawEllipse(e.poly.first() + QPointF(0.0, 3.0), 3.0, 3.0);                      // 20261031 ZJH 画在源端稍下
            // 20261031 ZJH 条件的两支旁边写字
            if (bGateLine) {
                const QFont f = Theme::fontFor(t, FontRole::Caption);   // 20261028 ZJH P3-a（审核 V1）：条件线上的小字报角色「辅助」（9 pt；原来正文 ×0.85）
                p.setFont(f);  // 20261031 ZJH 用辅助字
                p.setPen(c);   // 20261031 ZJH 与线同色
                // 20261031 ZJH 写「条件」或「默认」
                p.drawText(e.poly.first() + QPointF(6.0, 14.0), e.eKind == ToolEdgeKind::Gate ? ToolFlowView::tr("条件") : ToolFlowView::tr("默认"));
            }
        }
    }
    // 20261011 ZJH 再画方框
    for (const QString& strNode : m_pView->m_layout.lstOrder) {
        if (m_pView->isGroup(strNode)) drawGroupBox(p, strNode, t);   // 20261011 ZJH Q2d-T10：群组框
        else drawBox(p, strNode, t);             // 20261031 ZJH 普通工具框
    }
    // 20261029 ZJH P3 终审修 F2：拖工具进来时的插入线——画在落点那个方框下方的通道正中（主色粗线、两头圆点），松手就插在这里
    if (!m_pView->m_strDropAnchor.isEmpty()) {   // 20261029 ZJH 正在拖：有插入位置才画
        const QRectF rc = toolBoxRect(m_pView->m_layout, m_pView->m_strDropAnchor, m_pView->m_metrics);   // 20261029 ZJH 落点那个方框
        if (!rc.isEmpty()) {   // 20261029 ZJH 方框还在排布里
            const double dY = rc.bottom() + m_pView->m_metrics.dGapY / 2.0;   // 20261029 ZJH 通道正中
            const QPointF ptL(rc.left() - 6.0, dY);                           // 20261029 ZJH 左端（比方框略宽）
            const QPointF ptR(rc.right() + 6.0, dY);                          // 20261029 ZJH 右端
            p.setPen(QPen(t.colorPrimary, 3.0, Qt::SolidLine, Qt::RoundCap));   // 20261029 ZJH 主色粗线
            p.drawLine(ptL, ptR);         // 20261029 ZJH 画插入线
            p.setPen(Qt::NoPen);          // 20261029 ZJH 两头圆点不描边
            p.setBrush(t.colorPrimary);   // 20261029 ZJH 主色实心
            p.drawEllipse(ptL, 4.0, 4.0);   // 20261029 ZJH 左端圆点
            p.drawEllipse(ptR, 4.0, 4.0);   // 20261029 ZJH 右端圆点
        }
    }
}

// 20261031 ZJH 画一个工具框：底、选中、斜纹、边框、类别点、两行字、耗时、角标
void ToolFlowCanvas::drawBox(QPainter& p, const QString& strNode, const ThemeTokens& t) {
    const vision::FlowNode* pNode = m_pView->m_flow.node(strNode);   // 20261011 ZJH 这个工具
    if (!pNode) return;  // 20261031 ZJH 不在流程里：不画
    const QRectF rc = toolBoxRect(m_pView->m_layout, strNode, m_pView->m_metrics);             // 20261031 ZJH 它的方框
    const ToolInfo info = ToolCatalog::info(pNode->strType);                      // 20261011 ZJH 类别与显示名
    const bool bSel = m_pView->isHighlighted(strNode);                             // 20261011 ZJH 选中（Q2d-T10：多选着按多选）
    const bool bHatch = toolNotExecuted(strNode, m_pView->m_mapBriefs, m_pView->m_bHaveRun);   // 20261011 ZJH 本轮没执行
    const bool bDim = bHatch || !pNode->bEnabled;                                  // 20261011 ZJH 字发灰
    const QPainterPath path = pNode->strType == QLatin1String("Condition") ? hexagonPath(rc) : [&rc, &t] {   // i18n: skip（类型名）（20261028 ZJH P3-i：多捕获令牌取圆角）
        QPainterPath pp;  // 20261031 ZJH 圆角矩形路径
        pp.addRoundedRect(rc, t.nRadiusPx, t.nRadiusPx);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「中」档（原 6）
        return pp;        // 20261031 ZJH 返回路径
    }();
    p.fillPath(path, t.colorPanel);                                                // 20261011 ZJH 底色
    // 20261031 ZJH 选中
    if (bSel) {
        QColor cSel = t.colorPrimary;                                              // 20261011 ZJH 选中：主色半透明盖一层（MERLIC 的浅蓝底；不用 colorSelected——那是琥珀色）
        cSel.setAlpha(90);  // 20261031 ZJH 半透明
        p.fillPath(path, cSel);  // 20261031 ZJH 铺浅蓝底
    }
    // 20261031 ZJH 本轮没执行
    if (bHatch) {
        QColor cHatch = t.colorTextDim;  // 20261031 ZJH 斜纹用次要文字色
        cHatch.setAlpha(110);            // 20261031 ZJH 半透明
        p.fillPath(path, QBrush(cHatch, Qt::BDiagPattern));                        // 20261011 ZJH 斜纹
    }
    p.setPen(QPen(bSel ? t.colorPrimary : t.colorBorder, bSel ? 2.0 : 1.0));      // 20261011 ZJH 边框（选中蓝边）
    p.setBrush(Qt::NoBrush);  // 20261031 ZJH 只描边
    p.drawPath(path);         // 20261031 ZJH 描边
    // 20261031 ZJH 它在收不起来的群组里
    if (m_pView->m_collapsed.mapBrokenMember.contains(strNode)) {
        // 20261011 ZJH Q2d 评审 B-I1：收不起来的群组的成员——外面描一圈警告色虚线（右键 / Ctrl+U 可以取消组合）
        QPen penBroken(t.colorWarnText, 1.2, Qt::DashLine);
        p.setPen(penBroken);  // 20261031 ZJH 警告色虚线
        p.drawRoundedRect(rc.adjusted(-3.0, -3.0, 3.0, 3.0), t.nRadiusPx + 3.0, t.nRadiusPx + 3.0);   // 20261028 ZJH P3-i：外扩 3 px 的选中框与卡片同心（卡片圆角「中」档 + 3，原 8）
    }
    // 20261011 ZJH 类别色小圆点
    p.setPen(Qt::NoPen);
    p.setBrush(ToolCatalog::categoryColor(info.category, t));                      // 20261031 ZJH 类别色
    p.drawEllipse(QPointF(rc.left() + 14.0, rc.top() + 14.0), 4.0, 4.0);           // 20261031 ZJH 左上角画类别点
    // 20261011 ZJH 两行字：类型显示名（粗）/ 实例名（与显示名相同时不写）
    const QString strDisplay = trTool(info.strDisplay);                            // 20261011 ZJH 界面语言
    const bool bTwoLines = strNode != info.strDisplay && strNode != strDisplay;    // 20261031 ZJH 实例名与显示名不同才写第二行
    QString strLine2 = bTwoLines ? strNode : QString();        // 20261031 ZJH 第二行先写实例名
    // 20261031 ZJH 停用的：第二行注明已停用
    if (!pNode->bEnabled) strLine2 = strLine2.isEmpty() ? ToolFlowView::tr("已停用") : strLine2 + ToolFlowView::tr(" · 已停用");
    const QString strCamNote = m_pView->cameraNote(strNode);   // 20261026 ZJH P2-c2：多相机工位里它读哪台
    // 20261026 ZJH 评审 I4：相机段放最前（第二行窄、从右边省略——读哪台比实例名要紧，不该最先被省掉）
    if (!strCamNote.isEmpty()) strLine2 = strLine2.isEmpty() ? strCamNote : strCamNote + QStringLiteral(" · ") + strLine2;   // i18n: skip（分隔符）
    // 20261026 ZJH P2-d2：这一轮没成的原因放在最前（框一眼看出卡尺没找到边、斑点没套住），这一行改红字
    const QString strFail = m_pView->failNote(strNode);
    if (!strFail.isEmpty()) strLine2 = strLine2.isEmpty() ? strFail : strFail + QStringLiteral(" · ") + strLine2;   // i18n: skip（分隔符）
    QFont fBold = font();  // 20261031 ZJH 第一行加粗
    fBold.setBold(true);   // 20261031 ZJH 粗体
    p.setFont(fBold);      // 20261031 ZJH 用粗体
    p.setPen(bDim ? t.colorTextDim : t.colorText);  // 20261031 ZJH 没执行或停用：发灰
    const QFontMetricsF fmBold(fBold);              // 20261031 ZJH 粗体的字宽
    // 20261031 ZJH 第一行：只有一行时占满，两行时占上半格
    const QRectF rcLine1(rc.left() + 24.0, rc.top() + 4.0, rc.width() - 30.0, strLine2.isEmpty() ? rc.height() - 8.0 : rc.height() / 2.0 - 2.0);
    // 20261031 ZJH 类型显示名，窄了省略，只有一行时竖直居中
    p.drawText(rcLine1, Qt::AlignLeft | (strLine2.isEmpty() ? Qt::AlignVCenter : Qt::AlignBottom),
               fmBold.elidedText(strDisplay, Qt::ElideRight, rcLine1.width()));
    // 20261021 ZJH Q17-P2（设计 R3）：本轮耗时写在框右下、角标左边（原右栏「流程」页的耗时列；没跑 / 跳过的不写）
    const QString strTime = m_pView->timeText(strNode);   // 20261021 ZJH 空 = 不写
    const QFont fontTime = Theme::fontFor(t, FontRole::Caption);   // 20261021 ZJH 耗时用小一号的字（20261028 ZJH P3-a：报角色「辅助」9 pt，原来正文 ×0.8）
    const double dTimeW = strTime.isEmpty() ? 0.0 : QFontMetricsF(fontTime).horizontalAdvance(strTime) + 6.0;   // 20261021 ZJH 第二行给它让出的宽
    // 20261031 ZJH 有第二行
    if (!strLine2.isEmpty()) {
        QFont fNorm = font();  // 20261031 ZJH 第二行用普通字
        p.setFont(fNorm);      // 20261031 ZJH 用普通字
        p.setPen(strFail.isEmpty() ? t.colorTextDim : t.colorNgText);   // 20261026 ZJH P2-d2：带没成原因的这一行红字
        const QFontMetricsF fm(fNorm);  // 20261031 ZJH 普通字的字宽
        // 20261031 ZJH 第二行：中线以下，右边给耗时与角标留位
        const QRectF rcLine2(rc.left() + 24.0, rc.center().y() + 2.0, std::max(20.0, rc.width() - 40.0 - dTimeW), rc.height() / 2.0 - 6.0);
        p.drawText(rcLine2, Qt::AlignLeft | Qt::AlignTop, fm.elidedText(strLine2, Qt::ElideRight, rcLine2.width()));  // 20261031 ZJH 窄了省略
    }
    if (hasExposeMark(m_pView->m_flow, strNode)) drawExposeMark(p, rc, t);   // 20261015 ZJH Q13c-T3：开放了参数 / 结果的工具右上角带标记
    // 20261031 ZJH 有耗时
    if (!strTime.isEmpty()) {
        p.setFont(fontTime);  // 20261031 ZJH 小一号字
        p.setPen(t.colorTextDim);  // 20261031 ZJH 次要灰
        const QRectF rcT(rc.left() + 24.0, rc.bottom() - 15.0, rc.width() - 42.0, 13.0);   // 20261021 ZJH 右边留给状态角标
        p.drawText(rcT, Qt::AlignRight | Qt::AlignVCenter, strTime);                       // 20261031 ZJH 靠右写
    }
    // 20261011 ZJH 右下角状态角标
    if (m_pView->m_bHaveRun) {
        const auto it = m_pView->m_mapBriefs.constFind(strNode);  // 20261031 ZJH 这一轮的摘要
        const int nBadge = it == m_pView->m_mapBriefs.cend() ? 0 : badgeOf(*it);                        // 20261031 ZJH 没在结果里不画角标
        if (nBadge != 0) drawStatusBadge(p, QPointF(rc.right() - 9.0, rc.bottom() - 9.0), nBadge, t);   // 20261028 ZJH P3-b：状态图标（原 ✓ ✕ ! 字）
    }
}

// 20261011 ZJH Q2d-T10：群组框——三层叠（后两层往右上错开、都在方框以内：连线的出点落点不被盖住）；
// 字写群组名与成员数；状态取成员里最坏的；全部成员都没执行才打斜纹、全部停用才发灰
void ToolFlowCanvas::drawGroupBox(QPainter& p, const QString& strGroup, const ThemeTokens& t) {
    const QRectF rc = toolBoxRect(m_pView->m_layout, strGroup, m_pView->m_metrics);   // 20261011 ZJH 整格
    if (rc.isEmpty()) return;  // 20261031 ZJH 不在排布里：不画
    const QStringList lstMembers = m_pView->membersOf(strGroup);   // 20261011 ZJH 成员
    const bool bSel = m_pView->isHighlighted(strGroup);             // 20261011 ZJH 选中
    const bool bHatch = m_pView->shownNotExecuted(strGroup);        // 20261011 ZJH 全部没执行
    bool bAllDisabled = !lstMembers.isEmpty();   // 20261011 ZJH 全部停用
    int nWorst = 0;                              // 20261011 ZJH 最坏的角标（0 无 / 1 过 / 2 不过 / 3 出错——数大的坏）
    // 20261031 ZJH 逐个成员看停用与状态
    for (const QString& m : lstMembers) {
        const vision::FlowNode* pN = m_pView->m_flow.node(m);  // 20261031 ZJH 成员节点
        if (!pN || pN->bEnabled) bAllDisabled = false;         // 20261031 ZJH 有一个找不到或启用着：不算全部停用
        if (!m_pView->m_bHaveRun) continue;                    // 20261031 ZJH 没跑过：不看状态
        const auto it = m_pView->m_mapBriefs.constFind(m);     // 20261031 ZJH 这一轮的摘要
        if (it != m_pView->m_mapBriefs.cend()) nWorst = std::max(nWorst, badgeOf(*it));  // 20261031 ZJH 取最坏的角标
    }
    constexpr double kStep = 4.0;   // 20261011 ZJH 每层错开的距离（100% 下看得出是一摞）
    QRectF rcFront;                 // 20261011 ZJH 最前一层
    for (int k = 2; k >= 0; --k) {   // 20261011 ZJH 从后往前画
        // 20261031 ZJH 第 k 层：左边右移 k 步、顶边下移 2-k 步，宽高各缩两步（k 越大越靠右上）
        const QRectF rcK(rc.left() + k * kStep, rc.top() + (2 - k) * kStep, rc.width() - 2.0 * kStep, rc.height() - 2.0 * kStep);
        QPainterPath path;           // 20261031 ZJH 这一层的圆角框
        path.addRoundedRect(rcK, t.nRadiusPx, t.nRadiusPx);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「中」档（原 6）
        p.fillPath(path, t.colorPanel);                       // 20261031 ZJH 先铺面板底色，盖住后面那层
        // 20261031 ZJH 最前一层：选中底与斜纹只画在它上面
        if (k == 0) {
            rcFront = rcK;                      // 20261031 ZJH 记下最前一层（字与角标画在它上面）
            // 20261031 ZJH 选中
            if (bSel) {
                QColor cSel = t.colorPrimary;   // 20261011 ZJH 选中：同工具框的浅蓝底
                cSel.setAlpha(90);              // 20261031 ZJH 半透明
                p.fillPath(path, cSel);         // 20261031 ZJH 铺浅蓝底
            }
            // 20261031 ZJH 全部成员都没执行：打斜纹
            if (bHatch) {
                QColor cHatch = t.colorTextDim;  // 20261031 ZJH 斜纹用次要文字色
                cHatch.setAlpha(110);            // 20261031 ZJH 半透明
                p.fillPath(path, QBrush(cHatch, Qt::BDiagPattern));  // 20261031 ZJH 斜线填充
            }
        }
        // 20261031 ZJH 描边：最前一层选中时用主色加粗，其余用普通边框色
        p.setPen(QPen((bSel && k == 0) ? t.colorPrimary : t.colorBorder, (bSel && k == 0) ? 2.0 : 1.0));
        p.setBrush(Qt::NoBrush);  // 20261031 ZJH 只描边不填充
        p.drawPath(path);         // 20261031 ZJH 描边
    }
    // 20261011 ZJH 左上角小图标：两个错开的小方块（群组）
    p.setPen(QPen(t.colorTextDim, 1.0));
    p.setBrush(Qt::NoBrush);  // 20261031 ZJH 只描边
    p.drawRect(QRectF(rcFront.left() + 9.0, rcFront.top() + 11.0, 7.0, 7.0));  // 20261031 ZJH 偏左下的那个小方块
    p.drawRect(QRectF(rcFront.left() + 12.0, rcFront.top() + 8.0, 7.0, 7.0));  // 20261031 ZJH 偏右上的那个小方块
    // 20261011 ZJH 两行字：群组名（粗）/「群组 · n 个工具」
    QFont fBold = font();
    fBold.setBold(true);  // 20261031 ZJH 第一行加粗
    p.setFont(fBold);     // 20261031 ZJH 用粗体
    p.setPen((bHatch || bAllDisabled) ? t.colorTextDim : t.colorText);  // 20261031 ZJH 没执行或全停用：发灰
    const QFontMetricsF fmBold(fBold);  // 20261031 ZJH 粗体的字宽
    // 20261031 ZJH 第一行：图标右边、上半格
    const QRectF rcLine1(rcFront.left() + 24.0, rcFront.top() + 2.0, rcFront.width() - 30.0, rcFront.height() / 2.0 - 2.0);
    p.drawText(rcLine1, Qt::AlignLeft | Qt::AlignBottom, fmBold.elidedText(strGroup, Qt::ElideRight, rcLine1.width()));  // 20261031 ZJH 群组名，窄了省略
    QFont fNorm = font();               // 20261031 ZJH 第二行用普通字
    p.setFont(fNorm);                   // 20261031 ZJH 用普通字
    p.setPen(t.colorTextDim);           // 20261031 ZJH 次要灰
    const QFontMetricsF fm(fNorm);      // 20261031 ZJH 普通字的字宽
    // 20261031 ZJH 第二行：成员数，全部停用时注明
    const QString strLine2 = bAllDisabled ? ToolFlowView::tr("群组 · %1 个工具 · 已停用").arg(lstMembers.size())
                                          : ToolFlowView::tr("群组 · %1 个工具").arg(lstMembers.size());
    // 20261031 ZJH 第二行：中线以下，右边给角标留位
    const QRectF rcLine2(rcFront.left() + 24.0, rcFront.center().y() + 1.0, rcFront.width() - 40.0, rcFront.height() / 2.0 - 4.0);
    p.drawText(rcLine2, Qt::AlignLeft | Qt::AlignTop, fm.elidedText(strLine2, Qt::ElideRight, rcLine2.width()));  // 20261031 ZJH 窄了省略
    if (m_pView->exposeMarked(strGroup)) drawExposeMark(p, rcFront, t);   // 20261015 ZJH Q13c-T3：有成员开放了参数 / 结果，群组框也带标记
    // 20261011 ZJH 右下角：成员里最坏的状态
    if (nWorst != 0) drawStatusBadge(p, QPointF(rcFront.right() - 9.0, rcFront.bottom() - 9.0), nWorst, t);   // 20261028 ZJH P3-b：状态图标（原 ✓ ✕ ! 字）
}

// ============================================================================
// 20261011 ZJH 视图
// ============================================================================

ToolFlowView::ToolFlowView(QWidget* pParent) : QWidget(pParent) {
    auto* pV = new QVBoxLayout(this);  // 20261031 ZJH 整个视图竖排
    pV->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 四周不留边
    pV->setSpacing(0);                   // 20261031 ZJH 各区之间不留缝
    // 20261011 ZJH 顶上：页签 + 右上放大镜
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」，原型 leftCol「工具流程 [列表|画布]」）：顶上改成「工具流程」标题条
    //（同工位列表、工具库那条 28 px 的），右侧挂「列表 / 画布」两段（宿主交了清单才露）与放大镜；页签条挪到标题条下面、只在多于一页时露
    //（S1b 之后只剩「工具流程」一页，页签条只是重复标题）
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kWorkbench), tr("工具流程"), this);   // 20261104 ZJH 图标 + 「工具流程」
    m_pModeSeg = new QWidget(m_pHeader);                    // 20261104 ZJH 两段装进一个间距 0 的小容器（挨在一起才像一个开关，同顶栏「生产 / 调机」）
    auto* pSegL = new QHBoxLayout(m_pModeSeg);              // 20261104 ZJH 横排
    pSegL->setContentsMargins(0, 0, 0, 0);                  // 20261104 ZJH 不留边
    pSegL->setSpacing(0);                                   // 20261104 ZJH 两段无缝
    m_pBtnList = new QPushButton(tr("列表"), m_pModeSeg);    // 20261104 ZJH 「列表」段
    m_pBtnList->setObjectName(QStringLiteral("tfModeList"));   // 20261104 ZJH 用例按名字找
    m_pBtnList->setCheckable(true);                         // 20261104 ZJH 两段式可按下
    m_pBtnList->setProperty("segment", QStringLiteral("first"));   // 20261104 ZJH 左段只留左圆角（样式表 [segment]）
    m_pBtnList->setToolTip(tr("列表：按执行顺序一行一个工具——状态、类别、一行结果、耗时；并列的分支缩进一级"));   // 20261104 ZJH 悬停说明
    m_pBtnCanvas = new QPushButton(tr("画布"), m_pModeSeg);  // 20261104 ZJH 「画布」段
    m_pBtnCanvas->setObjectName(QStringLiteral("tfModeCanvas"));   // 20261104 ZJH 用例按名字找
    m_pBtnCanvas->setCheckable(true);                       // 20261104 ZJH 两段式可按下
    m_pBtnCanvas->setProperty("segment", QStringLiteral("last"));  // 20261104 ZJH 右段只留右圆角
    m_pBtnCanvas->setToolTip(tr("画布：照连线自动排的方框图——看分支怎么接、从工具库拖进来插到两个工具之间、组合群组"));   // 20261104 ZJH 悬停说明
    pSegL->addWidget(m_pBtnList);                           // 20261104 ZJH 左段
    pSegL->addWidget(m_pBtnCanvas);                         // 20261104 ZJH 右段
    m_pModeGroup = new QButtonGroup(this);                  // 20261104 ZJH 两段互斥
    m_pModeGroup->setExclusive(true);                       // 20261104 ZJH 同一时刻只按下一段
    m_pModeGroup->addButton(m_pBtnList);                    // 20261104 ZJH 「列表」入组
    m_pModeGroup->addButton(m_pBtnCanvas);                  // 20261104 ZJH 「画布」入组
    m_pBtnCanvas->setChecked(true);                         // 20261104 ZJH 没有清单时只有画布
    m_pModeSeg->hide();                                     // 20261104 ZJH 宿主交了清单才露
    m_pHeader->addTrailing(m_pModeSeg);                     // 20261104 ZJH 挂在标题条右侧
    m_pBtnFind = new QToolButton(m_pHeader);    // 20261031 ZJH 放大镜按钮
    m_pBtnFind->setIcon(themedIcon(QString::fromLatin1(icons::kSearch)));   // 20261028 ZJH P3-b：放大镜图标（原 🔍 字）
    m_pBtnFind->setIconSize(QSize(16, 16));                                  // 20261028 ZJH 16 逻辑像素
    m_pBtnFind->setToolTip(tr("在工具流程里搜索工具"));                      // 20261031 ZJH 悬停说明
    m_pBtnFind->setAccessibleName(tr("在工具流程里搜索工具"));               // 20261028 ZJH 只有图标：读屏说它做什么
    m_pBtnFind->setAutoRaise(true);  // 20261031 ZJH 平时不显按钮框
    m_pHeader->addTrailing(m_pBtnFind);   // 20261031 ZJH 摆上放大镜（20261104 ZJH S2：挂在标题条最右；列表看法下照样能搜：搜到的选中，清单跟着高亮）
    pV->addWidget(m_pHeader);             // 20261031 ZJH 顶上一行摆进视图（20261104 ZJH S2：标题条）
    m_pTabs = new QTabBar(this);           // 20261031 ZJH 顶上页签条（20261104 ZJH S2：在标题条下面）
    m_pTabs->setDrawBase(false);            // 20261031 ZJH 不画页签条底下那根基线
    m_pTabs->addTab(tr("工具流程"));            // 20261031 ZJH 第一页：工具流程
    pV->addWidget(m_pTabs);                 // 20261104 ZJH S2：页签条单占一行（多于一页才露，见 refreshTabsShown）
    // 20261011 ZJH 搜索条：↑ ↓ 输入框 n/m ×
    m_pFindBar = new QWidget(this);
    auto* pFindL = new QHBoxLayout(m_pFindBar);                       // 20261031 ZJH 搜索条横排
    pFindL->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 2, 4, 2)
    auto* pUp = new QToolButton(m_pFindBar);  // 20261031 ZJH 上一个
    pUp->setIcon(themedIcon(QString::fromLatin1(icons::kArrowUp)));       // 20261028 ZJH P3-b：上箭头图标（原 ↑ 字）
    pUp->setIconSize(QSize(16, 16));                                       // 20261028 ZJH 16 逻辑像素
    pUp->setToolTip(tr("上一个"));               // 20261031 ZJH 悬停说明
    pUp->setAccessibleName(tr("上一个"));                                  // 20261028 ZJH 只有图标：读屏说它做什么
    auto* pDown = new QToolButton(m_pFindBar);  // 20261031 ZJH 下一个
    pDown->setIcon(themedIcon(QString::fromLatin1(icons::kArrowDown)));   // 20261028 ZJH P3-b：下箭头图标（原 ↓ 字）
    pDown->setIconSize(QSize(16, 16));                                     // 20261028 ZJH 16 逻辑像素
    pDown->setToolTip(tr("下一个"));               // 20261031 ZJH 悬停说明
    pDown->setAccessibleName(tr("下一个"));                                // 20261028 ZJH 只有图标：读屏说它做什么
    m_pFindEdit = new QLineEdit(m_pFindBar);                        // 20261031 ZJH 搜索框
    m_pFindEdit->setPlaceholderText(tr("搜索工具"));                    // 20261031 ZJH 空时的提示字
    m_pFindCount = new QLabel(QStringLiteral("0/0"), m_pFindBar);   // i18n: skip（计数）
    auto* pClose = new QToolButton(m_pFindBar);                        // 20261031 ZJH 关闭搜索
    pClose->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261028 ZJH P3-b：关闭图标（原 × 字）
    pClose->setIconSize(QSize(16, 16));                                 // 20261028 ZJH 16 逻辑像素
    pClose->setToolTip(tr("关闭搜索"));  // 20261031 ZJH 悬停说明
    pClose->setAccessibleName(tr("关闭搜索"));                          // 20261028 ZJH 只有图标：读屏说它做什么
    pFindL->addWidget(pUp);          // 20261031 ZJH 摆上一个
    pFindL->addWidget(pDown);        // 20261031 ZJH 摆下一个
    pFindL->addWidget(m_pFindEdit, 1);  // 20261031 ZJH 搜索框吃剩余宽度
    pFindL->addWidget(m_pFindCount);    // 20261031 ZJH 摆计数
    pFindL->addWidget(pClose);          // 20261031 ZJH 摆关闭
    m_pFindBar->hide();                 // 20261031 ZJH 缺省收起
    pV->addWidget(m_pFindBar);          // 20261031 ZJH 搜索条摆进视图
    // 20261011 ZJH Q2d-T8：本工位被别的工位的「触发工位」触发时，顶上一行写出来源（链接，点了切过去）。折行、不报最小宽：
    // 工位名长度不可控，不能把无边框全屏窗口撑宽
    m_pIncoming = new QLabel(this);
    m_pIncoming->setWordWrap(true);  // 20261031 ZJH 来源多时折行
    m_pIncoming->setTextFormat(Qt::RichText);  // 20261031 ZJH 链接要富文本
    m_pIncoming->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);             // 20261031 ZJH 横向不报最小宽，不撑宽窗口
    m_pIncoming->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 2, 6, 2)
    m_pIncoming->hide();                       // 20261031 ZJH 没有来源时藏起
    // 20261031 ZJH 点了某个链接：按链接里的下标切过去
    connect(m_pIncoming, &QLabel::linkActivated, this, [this](const QString& strHref) { activateIncomingTrigger(strHref.toInt()); });
    pV->addWidget(m_pIncoming);                // 20261031 ZJH 摆进视图
    // 20261011 ZJH 中间：页签内容（工具流程 = 滚动区里的画布）
    m_pStack = new QStackedWidget(this);
    // 20261104 ZJH S2：「工具流程」页里再分两种看法——第 0 张画布（滚动区里的方框图），第 1 张宿主交进来的清单（setListView）
    m_pFlowStack = new QStackedWidget(m_pStack);
    m_pScroll = new QScrollArea(m_pFlowStack);     // 20261031 ZJH 工具流程的滚动区
    m_pScroll->setWidgetResizable(false);      // 20261031 ZJH 画布按自己的尺寸，不随视口拉伸
    m_pScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不要边框
    m_pScroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);  // 20261031 ZJH 画布比视口小时水平居中、靠上
    m_pCanvas = new ToolFlowCanvas(this);                      // 20261031 ZJH 画布（构造时记下本视图）
    m_pScroll->setWidget(m_pCanvas);            // 20261031 ZJH 画布放进滚动区
    m_pFlowStack->addWidget(m_pScroll);         // 20261104 ZJH S2：画布是「工具流程」页的第 0 张
    m_pStack->addWidget(m_pFlowStack);          // 20261031 ZJH 工具流程是第 0 页（20261104 ZJH S2：页里是两种看法）
    pV->addWidget(m_pStack, 1);                 // 20261031 ZJH 页签内容吃满剩余高度
    // 20261011 ZJH 底下：缩放条（滑块、读数、1:1）
    m_pZoomBar = new QWidget(this);
    auto* pZoomL = new QHBoxLayout(m_pZoomBar);  // 20261031 ZJH 缩放条横排
    pZoomL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 2, 6, 2)
    // 20261102 ZJH 钉图 P3（真界面走查：改了就重算之后这句常换——单跑那句长、整条那句短，左栏跟着宽窄跳，大图在手底下左右挪）：
    // 改用会让路的 chip（按实际宽度省略，全文在悬停），横向尺寸策略设 Ignored——它的长短一概不算进缩放条的理想 / 最小宽度，只吃剩下的空
    auto* pFooter = new ElidedChip(m_pZoomBar);                                       // 20261102 ZJH 试跑合计（缺省空）
    pFooter->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);             // 20261102 ZJH 宽度不撑布局
    m_pRunFooter = pFooter;                                                           // 20261102 ZJH 记下（按 QLabel 存，样式表照旧）
    m_pRunFooter->setObjectName(QStringLiteral("tfRunFooter"));                      // 20261031 ZJH 对象名：样式与用例按名找
    pZoomL->addWidget(m_pRunFooter, 1);      // 20261031 ZJH 合计在最左，吃剩余宽度
    pZoomL->addStretch(1);                   // 20261031 ZJH 撑开，缩放控件靠右
    // 20261104 ZJH S2：缩放控件（「缩放」、滑块、读数、1:1）收进一个小容器——列表看法下整组藏，左边的试跑合计照旧露
    m_pZoomCtl = new QWidget(m_pZoomBar);
    auto* pCtlL = new QHBoxLayout(m_pZoomCtl);   // 20261104 ZJH 横排（间距照样式缺省，与原来排在缩放条上一样）
    pCtlL->setContentsMargins(0, 0, 0, 0);       // 20261104 ZJH 不留边（缩放条自己有边）
    pCtlL->addWidget(new QLabel(tr("缩放"), m_pZoomCtl));  // 20261031 ZJH 「缩放」字样
    m_pZoomSlider = new QSlider(Qt::Horizontal, m_pZoomCtl);  // 20261031 ZJH 横向滑块
    m_pZoomSlider->setRange(kZoomMin, kZoomMax);              // 20261031 ZJH 范围 50 到 200（百分比）
    m_pZoomSlider->setSingleStep(10);                     // 20261031 ZJH 方向键一步 10
    m_pZoomSlider->setPageStep(10);                       // 20261031 ZJH 翻页一步 10
    m_pZoomSlider->setValue(100);  // 20261031 ZJH 起始 100%
    m_pZoomSlider->setFixedWidth(110);                    // 20261031 ZJH 定宽
    pCtlL->addWidget(m_pZoomSlider);                      // 20261031 ZJH 摆上滑块
    m_pZoomLabel = new QLabel(QStringLiteral("100%"), m_pZoomCtl);   // i18n: skip（读数）
    m_pZoomLabel->setMinimumWidth(m_pZoomLabel->fontMetrics().horizontalAdvance(QStringLiteral("200%")) + 4);   // i18n: skip（量宽）
    pCtlL->addWidget(m_pZoomLabel);         // 20261031 ZJH 摆上读数
    auto* pOne = new QToolButton(m_pZoomCtl);                        // 20261031 ZJH 「1:1」按钮
    pOne->setText(QStringLiteral("1:1"));   // i18n: skip（读数）
    pOne->setToolTip(tr("缩放复位到 100%"));     // 20261031 ZJH 悬停说明
    pCtlL->addWidget(pOne);                 // 20261031 ZJH 摆上「1:1」
    pZoomL->addWidget(m_pZoomCtl);          // 20261104 ZJH S2：整组靠右
    pV->addWidget(m_pZoomBar);              // 20261031 ZJH 缩放条摆进视图
    // 20261011 ZJH 接线
    connect(m_pTabs, &QTabBar::currentChanged, this, [this](int nIdx) {
        m_pStack->setCurrentIndex(nIdx);          // 20261031 ZJH 内容跟着切
        emit pageShown(m_pStack->widget(nIdx));   // 20261021 ZJH Q17 评审 A-2：宿主挂的页（上下限）切到时重建
        m_pZoomBar->setVisible(nIdx == 0);   // 20261011 ZJH 缩放条只属于工具流程页
        m_pBtnFind->setVisible(nIdx == 0);   // 20261031 ZJH 放大镜只属于工具流程页
        m_pModeSeg->setVisible(nIdx == 0 && m_pListView);   // 20261104 ZJH S2：「列表 / 画布」也只属于工具流程页（交了清单才有）
        if (nIdx != 0) openFindBar(false);   // 20261031 ZJH 切走了就收起搜索条
    });
    // 20261104 ZJH S2：点了「列表 / 画布」某一段（buttonClicked 只由人点触发；程序化切走 setFlowMode）
    connect(m_pModeGroup, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* pButton) {
        setFlowMode(pButton == m_pBtnList ? ToolFlowMode::List : ToolFlowMode::Canvas);   // 20261104 ZJH 按点的那段切
    });
    // 20261031 ZJH 放大镜：开关搜索条
    connect(m_pBtnFind, &QToolButton::clicked, this, [this] { openFindBar(!m_pFindBar->isVisible()); });
    connect(pClose, &QToolButton::clicked, this, [this] { openFindBar(false); });  // 20261031 ZJH 关闭搜索
    connect(pUp, &QToolButton::clicked, this, [this] { searchStep(-1); });         // 20261031 ZJH 上一个命中
    connect(pDown, &QToolButton::clicked, this, [this] { searchStep(1); });        // 20261031 ZJH 下一个命中
    connect(m_pFindEdit, &QLineEdit::textChanged, this, [this] { runSearch(); });  // 20261031 ZJH 边打边搜
    connect(m_pFindEdit, &QLineEdit::returnPressed, this, [this] { searchStep(1); });  // 20261031 ZJH 回车跳下一个
    // 20261031 ZJH 拖滑块：改缩放，画布尺寸与读数跟上
    connect(m_pZoomSlider, &QSlider::valueChanged, this, [this](int nValue) {
        m_dZoom = nValue / 100.0;  // 20261031 ZJH 百分比换成倍数
        applyZoom();               // 20261031 ZJH 画布尺寸与读数跟上
    });
    connect(pOne, &QToolButton::clicked, this, &ToolFlowView::resetZoom);  // 20261031 ZJH 「1:1」复位
    // 20261011 ZJH 撤销 / 重做：画布在检测工位上藏着，它身上的快捷键失灵——这里挂同一组键
    auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {
        auto* pSc = new QShortcut(seq, this);  // 20261031 ZJH 快捷键挂在本视图上
        pSc->setContext(Qt::WidgetWithChildrenShortcut);  // 20261031 ZJH 本视图或其子部件有焦点时才响应
        // 20261031 ZJH 按下：发撤销或重做请求
        connect(pSc, &QShortcut::activated, this, [this, bUndo] { emit undoRedoRequested(bUndo); });
    };
    fnShortcut(keys::undo(), true);                       // 20261031 ZJH 撤销
    fnShortcut(keys::redo(), false);                      // 20261031 ZJH 重做
    fnShortcut(keys::redoAlt(), false);                   // 20261031 ZJH 重做的另一组键
    // 20261011 ZJH 滚动区底色与画布一致（画布比视口小时四周不露出别的颜色）；换主题重画
    // 20261028 ZJH P3-a 评审：原来改视口调色板。P3-a 起应用样式表把滚动区视口设成透明（滚动区不再在面板里挖一块页面色的深坑），
    // 样式表一旦命中就盖掉调色板——改用视口自己的样式表（控件自己的样式表优先于应用样式表）
    auto fnBg = [this] {
        // 20261028 ZJH 视口底色取画布令牌色（控件自己的样式表优先于应用样式表）
        m_pScroll->viewport()->setStyleSheet(QStringLiteral("background-color: %1;").arg(Theme::instance().tokens().colorCanvasBg.name()));
        m_pScroll->viewport()->setAutoFillBackground(true);  // 20261031 ZJH 视口自己铺底色
        m_pCanvas->update();  // 20261031 ZJH 画布重画
    };
    fnBg();                   // 20261031 ZJH 先上一次色
    connect(&Theme::instance(), &Theme::changed, this, fnBg);  // 20261031 ZJH 换主题重设底色
    refreshTabsShown();       // 20261104 ZJH S2：只有「工具流程」一页：页签条藏（标题条已经写了它）
    applyFlowMode();          // 20261104 ZJH S2：没有清单：画布看法（两段按下态、缩放控件露）
    relayout();               // 20261031 ZJH 按当前流程排一次（空流程画提示）
}

// 20261031 ZJH 换注册表并重排（连线分类、插入菜单都要它）
void ToolFlowView::setRegistry(const vision::ToolRegistry* pRegistry) {
    m_pRegistry = pRegistry;   // 20261011 ZJH 换上（连线分类要它）
    relayout();                // 20261031 ZJH 重排重画
}

// 20261031 ZJH 换流程：同一份不重排，搜索开着只重算命中
void ToolFlowView::setFlow(const vision::Flow& flow) {
    if (m_layout.bValid && flow.toJson() == m_flow.toJson()) return;   // 20261011 ZJH Q2b 评审 C2：同一份流程不重排
    m_flow = flow;   // 20261011 ZJH 换流程
    relayout();      // 20261031 ZJH 重排重画
    if (m_pFindBar->isVisible()) refreshHits();   // 20261011 ZJH Q2b 评审 C1：搜索开着只重算命中，不把选中拽回第一个
    emit runStateChanged();   // 20261103 ZJH S1a：加 / 删 / 改名了工具——宿主的「最近一次」行跟着换
}

// 20261031 ZJH 换上一轮的结果：状态角标与斜纹跟着重画
void ToolFlowView::setBriefs(const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun) {
    m_mapBriefs.clear();  // 20261031 ZJH 清旧结果
    for (const vision::NodeBrief& b : vecBriefs) m_mapBriefs.insert(b.strNode, b);   // 20261011 ZJH 按节点名
    m_vecBriefs = vecBriefs;  // 20261103 ZJH S1a：原样留一份（宿主的「最近一次」按拓扑序读，与框上的角标 / 耗时同一份）
    m_bHaveRun = bHaveRun;  // 20261031 ZJH 跑过没有
    m_pCanvas->update();    // 20261031 ZJH 重画
    emit runStateChanged();   // 20261103 ZJH S1a：宿主的「最近一次」跟着重排（产线记录流 100 ms 一条也走这里：宿主那边只改字不重建）
}

// 20261031 ZJH 换各工具读哪台相机（多相机工位才有）
void ToolFlowView::setNodeCameras(const QHash<QString, QString>& mapNodeCam) {
    if (mapNodeCam == m_mapNodeCam) return;   // 20261026 ZJH 没变（不重画）
    m_mapNodeCam = mapNodeCam;                // 20261026 ZJH 换上
    m_pCanvas->update();                      // 20261026 ZJH 重画框上的字
}

// 20261031 ZJH 这一轮这个工具没成的原因：算子写的那句第一行
QString ToolFlowView::failNote(const QString& strNode) const {
    if (!m_bHaveRun || isGroup(strNode)) return QString();   // 20261026 ZJH 没跑过 / 群组框：不写
    const auto it = m_mapBriefs.constFind(strNode);            // 20261026 ZJH 这一轮的摘要
    if (it == m_mapBriefs.cend()) return QString();            // 20261026 ZJH 这一轮没跑到它
    const vision::NodeBrief& b = it.value();                   // 20261031 ZJH 这个工具的摘要
    // 20261026 ZJH 没成：同状态角标的口径（不通过 / 出错 / 超时 / 输入坏 / 配置错 / 没找到；评审 7），被停的不算（不是它的毛病）；跳过的另有斜纹
    const bool bNotOk = badgeOf(b) >= 2 && b.status != abi::ToolStatus::Aborted;
    if (!bNotOk) return QString();  // 20261031 ZJH 成了或被停的：不写
    return b.strError.section(QLatin1Char('\n'), 0, 0).trimmed();   // 20261026 ZJH 算子写的那句第一行（没写 = 空）
}

// 20261031 ZJH 框上「读哪台相机」那句
QString ToolFlowView::cameraNote(const QString& strNode) const {
    if (isGroup(strNode)) return QString();   // 20261026 ZJH 群组框不写（成员可能读不同的相机）
    const QString strCam = m_mapNodeCam.value(strNode);   // 20261026 ZJH 读哪台
    return strCam.isEmpty() ? QString() : tr("读 %1").arg(strCam);   // 20261026 ZJH 「读 CamB」
}

// 20261031 ZJH 程序化选中：不回发点击信号
void ToolFlowView::setSelectedNode(const QString& strNode) {
    const QString strShown = shownNameOf(strNode);   // 20261011 ZJH Q2d-T10：收在群组里的成员 = 它的群组框
    if (strShown == m_strSelected) return;           // 20261011 ZJH 没变（不重画）
    m_strSelected = strShown;                        // 20261031 ZJH 记选中
    m_lstMulti.clear();                              // 20261011 ZJH Q2d-T10：别处换了选中，多选作废
    m_pCanvas->update();  // 20261031 ZJH 重画选中框
    if (!strShown.isEmpty()) ensureVisible(strShown);   // 20261011 ZJH 别处选中的：滚到看得见
}

void ToolFlowView::setNodeLockFn(std::function<QString(const QString& strNode)> fn) { m_fnLock = std::move(fn); }                // 20261031 ZJH 记下锁的查询函数（空 = 都不锁）

void ToolFlowView::setGroupCheckFn(std::function<QString(const QStringList& lstNodes)> fn) { m_fnGroupCheck = std::move(fn); }   // 20261011 ZJH Q2d-T10

// 20261031 ZJH 顶上加一个页签及其内容页
void ToolFlowView::addPage(QWidget* pPage, const QString& strTitle) {
    if (!pPage) return;           // 20261031 ZJH 空页不加
    m_pStack->addWidget(pPage);   // 20261011 ZJH 页签内容
    m_pTabs->addTab(strTitle);    // 20261011 ZJH 页签
    refreshTabsShown();           // 20261104 ZJH S2：多于一页了：页签条露出来
}

// 20261031 ZJH 底部本地试跑合计：长了省略，全文放悬停，颜色由调用方给
void ToolFlowView::setRunFooter(const QString& strText, const QColor& color) {
    // 20261102 ZJH 钉图 P3：按实际宽度省略（原来固定省略到 360 px，那 360 px 就撑着左栏）；全文挂悬停（setChipText 一并挂，用例也读它）
    static_cast<ElidedChip*>(m_pRunFooter)->setChipText(strText);
    m_pRunFooter->setStyleSheet(strText.isEmpty() ? QString() : QStringLiteral("color:%1;").arg(color.name()));   // i18n: skip（样式）
}

QString ToolFlowView::runFooterText() const { return m_pRunFooter->toolTip(); }  // 20261031 ZJH 用例：底部合计的全文

// 20261031 ZJH 改某页的页签字
void ToolFlowView::setPageTitle(QWidget* pPage, const QString& strTitle) {
    const int nIdx = pPage ? m_pStack->indexOf(pPage) : -1;   // 20261021 ZJH 页签与内容同序
    if (nIdx >= 0) m_pTabs->setTabText(nIdx, strTitle);       // 20261031 ZJH 找到才改
}

// 20261031 ZJH 用例：各页签的字（按顺序）
QStringList ToolFlowView::pageTitles() const {
    QStringList lst;  // 20261031 ZJH 结果
    for (int i = 0; i < m_pTabs->count(); ++i) lst << m_pTabs->tabText(i);  // 20261031 ZJH 逐个页签取字
    return lst;       // 20261031 ZJH 返回
}

// 20261031 ZJH 切到某一页，不是本区的页返回假
bool ToolFlowView::showPage(QWidget* pPage) {
    const int nIdx = pPage ? m_pStack->indexOf(pPage) : -1;  // 20261031 ZJH 页签与内容同序：内容下标就是页签下标
    if (nIdx < 0) return false;   // 20261021 ZJH 不是本区的页
    m_pTabs->setCurrentIndex(nIdx);  // 20261031 ZJH 切页签（内容栈跟着切）
    return true;                     // 20261031 ZJH 切过去了
}

QStringList ToolFlowView::shownNodes() const { return m_layout.lstOrder; }  // 20261031 ZJH 用例：画着的工具（排布顺序）

QRectF ToolFlowView::boxOf(const QString& strNode) const { return toolBoxRect(m_layout, strNode, m_metrics); }  // 20261031 ZJH 用例：某工具的方框（场景坐标，100% 缩放）

bool ToolFlowView::notExecuted(const QString& strNode) const { return shownNotExecuted(strNode); }   // 20261011 ZJH Q2d-T10：群组按成员

// 20261031 ZJH 框上写的本轮耗时：没跑、跳过、群组都为空
QString ToolFlowView::timeText(const QString& strNode) const {
    if (!m_bHaveRun || isGroup(strNode)) return QString();   // 20261021 ZJH 没跑过 / 群组框：不写
    const auto it = m_mapBriefs.constFind(strNode);          // 20261031 ZJH 这一轮的摘要
    if (it == m_mapBriefs.cend() || it->status == abi::ToolStatus::Skipped) return QString();   // 20261021 ZJH 本轮没执行
    return toolFlowTimeText(it->nUs);                        // 20261031 ZJH 耗时排成短文字
}

// 20261031 ZJH 方框带不带开放标记：群组看成员
bool ToolFlowView::exposeMarked(const QString& strShown) const {
    const QStringList lstMembers = membersOf(strShown);   // 20261015 ZJH Q13c-T3：群组 = 有一个成员开放了就算
    if (lstMembers.isEmpty()) return hasExposeMark(m_flow, strShown);   // 20261015 ZJH 普通工具：看它自己
    for (const QString& m : lstMembers) {  // 20261015 ZJH 群组：逐个成员看，碰到一个开放的就停
        if (hasExposeMark(m_flow, m)) return true;   // 20261015 ZJH 成员开放了
    }
    return false;   // 20261015 ZJH 一个都没开放
}

// 20261031 ZJH 用例：画着这条线没有
bool ToolFlowView::hasEdge(const QString& strFrom, const QString& strTo) const {
    // 20261031 ZJH 逐条画着的线找
    for (const RoutedEdge& e : m_vecEdges) {
        if (e.strFrom == strFrom && e.strTo == strTo) return true;   // 20261011 ZJH 画着
    }
    return false;  // 20261031 ZJH 没画
}

// 20261031 ZJH 用例口：点一个工具，与鼠标点同一条路
bool ToolFlowView::clickNode(const QString& strNode) {
    if (!m_layout.mapCell.contains(strNode)) return false;   // 20261011 ZJH 不在画面里
    m_strSelected = strNode;     // 20261031 ZJH 选中它
    m_lstMulti.clear();          // 20261011 ZJH Q2d-T10：普通点一下清掉多选（同鼠标）
    m_pCanvas->update();         // 20261031 ZJH 重画
    emit nodeClicked(strNode);   // 20261011 ZJH 与鼠标点同一个信号
    return true;                 // 20261031 ZJH 点上了
}

// 20261031 ZJH 用例口：Ctrl+点一个工具
bool ToolFlowView::ctrlClickNode(const QString& strNode) {
    if (!m_layout.mapCell.contains(strNode)) return false;   // 20261011 ZJH 不在画面里
    toggleMulti(strNode);   // 20261011 ZJH 同鼠标 Ctrl+点
    return true;            // 20261031 ZJH 点上了
}

QStringList ToolFlowView::multiSelection() const { return m_lstMulti; }  // 20261031 ZJH 用例：多选的工具（没有多选为空）

// 20261031 ZJH Ctrl+G：多选的组成群组，成了返回真
bool ToolFlowView::groupSelection() {
    if (m_lstMulti.size() < 2) return false;   // 20261011 ZJH 不到两个：不发
    const QStringList lst = m_lstMulti;         // 20261011 ZJH 拷一份再发：接收方会刷新视图（重排时改 m_lstMulti）
    emit groupRequested(lst);                   // 20261031 ZJH 交编辑器去组
    // 20261011 ZJH 成了 = 这几个此刻都收在同一个群组里（编辑器当场刷新了视图）；不成 = 编辑器顶栏已说原因，多选留着好改
    const QString strGroup = m_collapsed.mapMemberToGroup.value(lst.first());
    if (strGroup.isEmpty()) return false;       // 20261031 ZJH 没收进群组：没成
    // 20261031 ZJH 每个都要收在同一个群组里
    for (const QString& n : lst) {
        if (m_collapsed.mapMemberToGroup.value(n) != strGroup) return false;  // 20261031 ZJH 有一个不在：没成
    }
    m_lstMulti.clear();         // 20261031 ZJH 清多选
    m_strSelected = strGroup;   // 20261011 ZJH 新群组框选中
    m_pCanvas->update();        // 20261031 ZJH 重画
    return true;                // 20261031 ZJH 成了
}

// 20261031 ZJH Ctrl+U：拆开选中的群组，成了返回真
bool ToolFlowView::ungroupSelected() {
    QString strGroup = m_strSelected;   // 20261011 ZJH 拷一份（接收方刷新视图会改 m_strSelected）
    // 20261011 ZJH Q2d 评审 B-I1：选中的是收不起来的群组的成员——拆的是那个群组（它没有群组框可选）
    if (!isGroup(strGroup)) strGroup = m_collapsed.mapBrokenMember.value(m_strSelected);
    if (strGroup.isEmpty()) return false;   // 20261011 ZJH 不是群组、也不在群组里
    emit ungroupRequested(strGroup);        // 20261031 ZJH 交编辑器去拆
    return !groupExists(strGroup);          // 20261011 ZJH 成了 = 它不在了
}

// 20261031 ZJH Del：多选着删全部，否则删单选的
bool ToolFlowView::deleteSelection() {
    // 20261031 ZJH 多选着
    if (m_lstMulti.size() >= 2) {
        const QStringList lst = m_lstMulti;   // 20261011 ZJH 拷一份再发（接收方会重排、清多选）
        emit deleteManyRequested(lst);        // 20261031 ZJH 交编辑器删全部
        return true;  // 20261031 ZJH 发出去了
    }
    if (m_strSelected.isEmpty()) return false;   // 20261011 ZJH 没选中：不发
    const QString strSel = m_strSelected;        // 20261011 ZJH 拷一份
    emit deleteRequested(strSel);                // 20261031 ZJH 交编辑器删
    return true;  // 20261031 ZJH 发出去了
}

// 20261031 ZJH 这个群组还在（收起的或收不起来的）
bool ToolFlowView::groupExists(const QString& strGroup) const {
    if (strGroup.isEmpty()) return false;          // 20261031 ZJH 空名不算
    if (isGroup(strGroup)) return true;   // 20261011 ZJH 收起的
    // 20261031 ZJH 在收不起来的群组里找
    for (auto it = m_collapsed.mapBrokenMember.cbegin(); it != m_collapsed.mapBrokenMember.cend(); ++it) {
        if (it.value() == strGroup) return true;   // 20261011 ZJH 收不起来的
    }
    return false;  // 20261031 ZJH 哪都没有
}

bool ToolFlowView::isGroup(const QString& strName) const { return !strName.isEmpty() && m_collapsed.mapGroupMembers.contains(strName); }  // 20261031 ZJH 这个方框是不是群组（收起了的才算）

// 20261031 ZJH 当前多选为什么不能组（能组为空）
QString ToolFlowView::groupRefusal() const {
    if (m_lstMulti.size() < 2) return tr("先 Ctrl+点选至少两个工具再组合");   // 20261011 ZJH 不到两个
    return m_fnGroupCheck ? m_fnGroupCheck(m_lstMulti) : QString();          // 20261011 ZJH 编辑器的规则（凸、不套组、锁）
}

// 20261031 ZJH 插入或拖放的锚点：群组换成它拓扑序最后一个成员
QString ToolFlowView::anchorOf(const QString& strShown) const {
    if (!isGroup(strShown)) return strShown;   // 20261011 ZJH 工具：就是它
    // 20261029 ZJH 审核 A8-3：拓扑序里最后一个成员——收进 FlowGroups 的共用函数（工具库双击 / 「添加工具」走 planToolInsert 用同一个，原来两处各算各的、口径不一）
    return vision::groupTailMember(m_flow, membersOf(strShown));
}

// 20261031 ZJH 画成选中的：多选着按多选，否则按单选
bool ToolFlowView::isHighlighted(const QString& strShown) const {
    if (!m_lstMulti.isEmpty()) return m_lstMulti.contains(strShown);   // 20261011 ZJH 多选着：只标多选的
    return !strShown.isEmpty() && strShown == m_strSelected;           // 20261031 ZJH 单选的那个
}

// 20261031 ZJH Ctrl+点：加进或移出多选
void ToolFlowView::toggleMulti(const QString& strShown) {
    // 20261011 ZJH 第一次 Ctrl+点：先把单选的那个带进来（点一个、再 Ctrl+点别的 = 两个）
    if (m_lstMulti.isEmpty() && !m_strSelected.isEmpty() && m_strSelected != strShown && m_layout.mapCell.contains(m_strSelected)) m_lstMulti << m_strSelected;
    if (m_lstMulti.contains(strShown)) m_lstMulti.removeAll(strShown);  // 20261031 ZJH 已在多选里：移出
    else m_lstMulti << strShown;  // 20261031 ZJH 不在：加进
    m_pCanvas->update();          // 20261031 ZJH 重画
}

// 20261031 ZJH 斜纹：工具看自己，群组要全部成员都没执行
bool ToolFlowView::shownNotExecuted(const QString& strShown) const {
    if (!isGroup(strShown)) return toolNotExecuted(strShown, m_mapBriefs, m_bHaveRun);  // 20261031 ZJH 不是群组：看它自己
    // 20261031 ZJH 逐个成员看
    for (const QString& m : membersOf(strShown)) {
        if (!toolNotExecuted(m, m_mapBriefs, m_bHaveRun)) return false;   // 20261011 ZJH 有一个跑了：不打斜纹
    }
    return true;  // 20261031 ZJH 都没跑：打斜纹
}

// 20261031 ZJH 搜索命中：原流程里名字或类型命中的，成员换成群组框，按画着的顺序
QStringList ToolFlowView::searchHits() const {
    const QString strQ = m_pFindEdit->text().trimmed();   // 20261011 ZJH 查询
    if (strQ.isEmpty()) return {};                        // 20261031 ZJH 空查询：没有命中
    // 20261011 ZJH 按原流程找（收在群组里的成员也找得到），命中的成员换成它的群组框；群组名本身也算；按画着的顺序、去重
    ToolFlowLayout layAll;   // 20261011 ZJH toolFlowSearch 只按 lstOrder 走：原流程的全部节点
    for (const vision::FlowNode& n : m_flow.nodes) layAll.lstOrder << n.strName;  // 20261031 ZJH 原流程的全部节点按存放顺序
    QSet<QString> setHit;    // 20261031 ZJH 命中的方框名（去重）
    // 20261031 ZJH 按原流程搜，类型显示名按界面语言
    for (const QString& n : toolFlowSearch(layAll, m_flow, strQ, [](const QString& strType) { return trTool(ToolCatalog::info(strType).strDisplay); })) {
        setHit.insert(shownNameOf(n));  // 20261031 ZJH 成员命中算它的群组框
    }
    // 20261031 ZJH 群组名本身也搜
    for (auto it = m_collapsed.mapGroupMembers.cbegin(); it != m_collapsed.mapGroupMembers.cend(); ++it) {
        if (it.key().contains(strQ, Qt::CaseInsensitive)) setHit.insert(it.key());  // 20261031 ZJH 群组名包含查询词
    }
    QStringList lst;  // 20261031 ZJH 结果（按画着的顺序）
    for (const QString& n : m_layout.lstOrder) {  // 20261031 ZJH 按排布顺序逐个看
        if (setHit.contains(n)) lst << n;         // 20261031 ZJH 命中的收下
    }
    return lst;  // 20261031 ZJH 返回命中
}

// 20261031 ZJH 用例口：双击一个工具（不在画面里返回假）
bool ToolFlowView::doubleClickNode(const QString& strNode) {
    if (!clickNode(strNode)) return false;   // 20261011 ZJH 同鼠标：第一下按下先选中
    emit nodeDoubleClicked(strNode);         // 20261011 ZJH 再双击
    return true;  // 20261031 ZJH 发出去了
}

// 20261031 ZJH 从工具库拖来落在某工具上或空白处：按锚点发插入请求（落在群组上插到群组之后）
void ToolFlowView::dropTool(const QString& strType, const QString& strAnchor) {
    emit insertRequested(strType, ToolCatalog::info(strType).strDisplay, anchorOf(strAnchor));   // 20261011 ZJH 显示名从目录取（同画布的拖放）；Q2d-T10：落在群组上 = 插到群组之后
}

// 20261029 ZJH P3 终审修 F2：见头文件
QString ToolFlowView::insertAnchorAt(const QPointF& ptScene) const {
    if (!m_layout.bValid) return QString();   // 20261029 ZJH 空流程：插到最后（也就是第一个）
    for (const QString& n : m_layout.lstOrder) {   // 20261029 ZJH 先看落在哪个方框上
        if (toolBoxRect(m_layout, n, m_metrics).contains(ptScene)) return n;   // 20261029 ZJH 落在方框上：就是它
    }
    // 20261029 ZJH 落在空白：找正上方离得最近的方框（横向算上半个间隔，空隙里偏一点也认）——落在它与下一个之间
    const double dSlackX = m_metrics.dGapX / 2.0;   // 20261029 ZJH 横向放宽
    QString strBest;                                 // 20261029 ZJH 目前最近的
    double dBestBottom = 0.0;                        // 20261029 ZJH 它的底边
    for (const QString& n : m_layout.lstOrder) {   // 20261029 ZJH 逐个方框比
        const QRectF rc = toolBoxRect(m_layout, n, m_metrics);   // 20261029 ZJH 这个方框
        const bool bAbove = rc.bottom() <= ptScene.y();          // 20261029 ZJH 在落点上方
        const bool bOverX = ptScene.x() >= rc.left() - dSlackX && ptScene.x() <= rc.right() + dSlackX;   // 20261029 ZJH 横向压着落点
        if (bAbove && bOverX && (strBest.isEmpty() || rc.bottom() > dBestBottom)) {   // 20261029 ZJH 比目前最近的还近
            strBest = n;                  // 20261029 ZJH 更近的
            dBestBottom = rc.bottom();    // 20261029 ZJH 记下它的底边
        }
    }
    return strBest;   // 20261029 ZJH 空 = 上方没有方框（插到最后）
}

// 20261029 ZJH P3 终审修 F2：用例口（与松手落下同一条路）
void ToolFlowView::dropToolAt(const QString& strType, const QPointF& ptScene) {
    dropTool(strType, insertAnchorAt(ptScene));   // 20261029 ZJH 落点换成锚点，再走原来那条路（群组换成它最下游的成员）
}

// 20261029 ZJH P3 终审修 F2：画布坐标 → 场景坐标
QPointF ToolFlowView::sceneOf(const QPointF& ptWidget) const {
    if (m_dZoom <= 0.0) return ptWidget;                   // 20261029 ZJH 防御：缩放坏了不换
    return ptWidget / m_dZoom + m_rcBounds.topLeft();      // 20261029 ZJH 画布坐标 → 场景坐标（同 nodeAt）
}

// 20261031 ZJH 用例口：展开搜索条、填词并搜，返回有没有命中
bool ToolFlowView::search(const QString& strQuery) {
    openFindBar(true);                // 20261031 ZJH 先展开搜索条
    m_pFindEdit->setText(strQuery);   // 20261011 ZJH textChanged → runSearch
    runSearch();                      // 20261011 ZJH 同词再搜一次也要重算（setText 同值不发信号）
    return !m_lstHits.isEmpty();      // 20261031 ZJH 有命中为真
}

// 20261031 ZJH 上一个或下一个命中（循环），没有命中返回假
bool ToolFlowView::searchStep(int nDelta) {
    if (m_lstHits.isEmpty()) return false;   // 20261011 ZJH 没命中
    const int nCount = static_cast<int>(m_lstHits.size());     // 20261031 ZJH 命中个数
    m_nHit = ((m_nHit + nDelta) % nCount + nCount) % nCount;   // 20261011 ZJH 循环
    selectHit();  // 20261031 ZJH 选中并滚到可见
    return true;  // 20261031 ZJH 换过了
}

QString ToolFlowView::searchCountText() const { return m_pFindCount->text(); }                       // 20261031 ZJH 「n/m」计数文字（用例看）

// 20261031 ZJH 设缩放：钳到范围，滑块、读数与画布跟上
void ToolFlowView::setZoom(double dZoom) {
    const int nPct = std::clamp(static_cast<int>(std::lround(dZoom * 100.0)), kZoomMin, kZoomMax);   // 20261011 ZJH 钳到 50%–200%
    m_pZoomSlider->setValue(nPct);   // 20261011 ZJH valueChanged → applyZoom（同值不发：这里补一次）
    m_dZoom = nPct / 100.0;          // 20261031 ZJH 按钳过的百分比记缩放
    applyZoom();                     // 20261031 ZJH 画布尺寸与读数跟上
}

void ToolFlowView::resetZoom() { setZoom(1.0); }  // 20261031 ZJH 「1:1」：回到 100%

// 20261031 ZJH 流程或注册表变了：收群组、重排、重画线，选中与多选跟着换名
void ToolFlowView::relayout() {
    m_collapsed = collapseGroups(m_flow, m_pRegistry);                       // 20261011 ZJH Q2d-T10：群组收成一个点
    m_layout = toolFlowLayout(m_collapsed.flow);                             // 20261011 ZJH 排布
    m_vecEdges = routeToolFlow(m_collapsed.flow, m_pRegistry, m_layout, m_metrics, &m_collapsed.mapKind);   // 20261011 ZJH 连线
    m_rcBounds = toolFlowBounds(m_layout, m_vecEdges, m_metrics);            // 20261011 ZJH 外接矩形
    // 20261011 ZJH Q2d-T10：选中与多选换成收起后的名字（成员 → 群组）；不在画面里的去掉，剩不到两个就不算多选
    m_strSelected = shownNameOf(m_strSelected);
    QStringList lstMulti;  // 20261031 ZJH 收起后的多选
    // 20261031 ZJH 逐个换成画着的名字
    for (const QString& n : m_lstMulti) {
        const QString strShown = shownNameOf(n);  // 20261031 ZJH 成员换成它的群组框
        if (m_layout.mapCell.contains(strShown) && !lstMulti.contains(strShown)) lstMulti << strShown;  // 20261031 ZJH 画着的、没重复的才收
    }
    m_lstMulti = lstMulti.size() >= 2 ? lstMulti : QStringList();  // 20261031 ZJH 剩不到两个就不算多选
    applyZoom();  // 20261031 ZJH 画布尺寸跟上并重画
}

// 20261031 ZJH 缩放变了：读数、画布尺寸跟上并重画
void ToolFlowView::applyZoom() {
    m_pZoomLabel->setText(QStringLiteral("%1%").arg(std::lround(m_dZoom * 100.0)));   // i18n: skip（读数）
    // 20261011 ZJH 画布尺寸 = 外接矩形 × 缩放（空流程给一个能写提示的大小）
    const QSize sz = m_layout.bValid ? QSize(static_cast<int>(std::ceil(m_rcBounds.width() * m_dZoom)), static_cast<int>(std::ceil(m_rcBounds.height() * m_dZoom)))
                                     : QSize(260, 140);
    m_pCanvas->resize(sz);  // 20261031 ZJH 画布改尺寸（滚动区跟着）
    m_pCanvas->update();    // 20261031 ZJH 重画
}

// 20261031 ZJH 展开或收起搜索条
void ToolFlowView::openFindBar(bool bOpen) {
    m_pFindBar->setVisible(bOpen);  // 20261031 ZJH 显隐搜索条
    // 20261031 ZJH 展开：焦点给搜索框
    if (bOpen) {
        m_pFindEdit->setFocus(Qt::OtherFocusReason);  // 20261031 ZJH 直接能打字
    } else {                        // 20261031 ZJH 收起：清掉命中
        m_lstHits.clear();  // 20261031 ZJH 清命中
        m_nHit = -1;        // 20261031 ZJH 没有当前命中
    }
}

// 20261031 ZJH 按搜索框的词重算命中，有命中选第一个
void ToolFlowView::runSearch() {
    // 20261011 ZJH 按排布顺序找（类型显示名按界面语言；Q2d-T10：成员命中算它的群组）
    m_lstHits = searchHits();
    m_nHit = m_lstHits.isEmpty() ? -1 : 0;  // 20261031 ZJH 有命中从第一个开始
    // 20261031 ZJH 有命中
    if (m_nHit >= 0) {
        selectHit();                        // 20261031 ZJH 选中并滚到可见
    } else {  // 20261031 ZJH 没命中：计数写 0/0
        m_pFindCount->setText(QStringLiteral("0/0"));   // i18n: skip（计数）
    }
}

// 20261031 ZJH 流程变了只重算命中：按名字保住当前下标，不选中、不发信号
void ToolFlowView::refreshHits() {
    // 20261011 ZJH 当前命中的名字（没有就用选中的）：重算之后按名字找回它的下标
    const QString strCur = (m_nHit >= 0 && m_nHit < m_lstHits.size()) ? m_lstHits.at(m_nHit) : m_strSelected;
    m_lstHits = searchHits();   // 20261011 ZJH Q2d-T10：成员命中算它的群组
    m_nHit = static_cast<int>(m_lstHits.indexOf(strCur));  // 20261031 ZJH 按名字找回下标（没了是 -1）
    m_pFindCount->setText(m_nHit >= 0 ? QStringLiteral("%1/%2").arg(m_nHit + 1).arg(m_lstHits.size())          // i18n: skip（计数）
                                      : QStringLiteral("0/%1").arg(m_lstHits.size()));                         // i18n: skip（计数）
}

// 20261031 ZJH 选中当前命中：计数、选中、滚到可见，并发点击信号
void ToolFlowView::selectHit() {
    if (m_nHit < 0 || m_nHit >= m_lstHits.size()) return;  // 20261031 ZJH 没有有效命中
    m_pFindCount->setText(QStringLiteral("%1/%2").arg(m_nHit + 1).arg(m_lstHits.size()));   // i18n: skip（计数）
    const QString strNode = m_lstHits.at(m_nHit);          // 20261031 ZJH 命中的方框名
    m_strSelected = strNode;     // 20261031 ZJH 选中它
    m_pCanvas->update();         // 20261031 ZJH 重画选中框
    ensureVisible(strNode);      // 20261031 ZJH 滚到可见
    emit nodeClicked(strNode);   // 20261011 ZJH 搜到的就是选中的（属性面板与工作区跟上）
}

// 20261031 ZJH 把某工具滚到可见（按缩放后的画布坐标）
void ToolFlowView::ensureVisible(const QString& strNode) {
    const QRectF rc = toolBoxRect(m_layout, strNode, m_metrics);          // 20261031 ZJH 方框（场景坐标）
    if (rc.isEmpty()) return;  // 20261031 ZJH 不在排布里
    const QPointF ptC = (rc.center() - m_rcBounds.topLeft()) * m_dZoom;   // 20261011 ZJH 画布坐标
    // 20261031 ZJH 以方框中心为准，四周各留半框再加 8 px
    m_pScroll->ensureVisible(static_cast<int>(ptC.x()), static_cast<int>(ptC.y()), static_cast<int>(rc.width() * m_dZoom / 2.0 + 8.0),
                             static_cast<int>(rc.height() * m_dZoom / 2.0 + 8.0));
}

// 20261031 ZJH 画布坐标下点中的工具（没有为空）
QString ToolFlowView::nodeAt(const QPointF& ptWidget) const {
    if (!m_layout.bValid || m_dZoom <= 0.0) return QString();            // 20261031 ZJH 空流程或缩放坏了
    const QPointF ptScene = ptWidget / m_dZoom + m_rcBounds.topLeft();   // 20261011 ZJH 画布坐标 → 场景坐标
    // 20261031 ZJH 逐个方框看
    for (const QString& n : m_layout.lstOrder) {
        if (toolBoxRect(m_layout, n, m_metrics).contains(ptScene)) return n;  // 20261031 ZJH 点在方框里
    }
    return QString();  // 20261031 ZJH 没点中
}

// 20261031 ZJH 顶上「由…触发」那行：每个来源一个链接
void ToolFlowView::setIncomingTriggers(const QVector<QPair<QString, QString>>& vecFrom) {
    m_vecIncoming = vecFrom;   // 20261011 ZJH 记下来源（点链接按下标取）
    QStringList lstLinks;      // 20261011 ZJH 每个来源一个链接，href = 下标
    // 20261031 ZJH 逐个来源做链接
    for (int i = 0; i < vecFrom.size(); ++i) {
        // 20261031 ZJH 来源说明（名字先转义，免得被当成标记）
        const QString strWho = tr("「%1」的「%2」").arg(vecFrom.at(i).first.toHtmlEscaped(), vecFrom.at(i).second.toHtmlEscaped());
        lstLinks << QStringLiteral("<a href=\"%1\">%2</a>").arg(i).arg(strWho);   // i18n: skip（链接标记）
    }
    // 20261031 ZJH 拼成一句，没有来源为空
    m_pIncoming->setText(lstLinks.isEmpty() ? QString() : tr("由 %1 触发").arg(lstLinks.join(tr("、"))));
    m_pIncoming->setVisible(!lstLinks.isEmpty());   // 20261011 ZJH 没有来源：整行藏起来
}

// 20261031 ZJH 顶上那行的纯文字（用例看）
QString ToolFlowView::incomingTriggerText() const {
    QStringList lst;   // 20261011 ZJH 纯文字（不带链接标记）
    for (const auto& pr : m_vecIncoming) lst << tr("「%1」的「%2」").arg(pr.first, pr.second);  // 20261031 ZJH 逐个来源一句
    return lst.isEmpty() ? QString() : tr("由 %1 触发").arg(lst.join(tr("、")));               // 20261031 ZJH 没有来源为空
}

// 20261031 ZJH 用例口：点第几个来源，与点链接同一条路
bool ToolFlowView::activateIncomingTrigger(int nIndex) {
    if (nIndex < 0 || nIndex >= m_vecIncoming.size()) return false;   // 20261011 ZJH 越界：不发
    // 20261011 ZJH 先拷一份再发：接收方会换工位、重算来源（setIncomingTriggers 换掉 m_vecIncoming），发引用就悬空了
    const QPair<QString, QString> pr = m_vecIncoming.at(nIndex);
    emit incomingTriggerActivated(pr.first, pr.second);               // 20261031 ZJH 发出：工位与节点
    return true;  // 20261031 ZJH 发出去了
}

// 20261031 ZJH 用例：画着的这条线的种类（没画为 -1）
int ToolFlowView::edgeKindOf(const QString& strFrom, const QString& strTo) const {
    // 20261031 ZJH 逐条画着的线找
    for (const RoutedEdge& e : m_vecEdges) {
        if (e.strFrom == strFrom && e.strTo == strTo) return static_cast<int>(e.eKind);   // 20261011 ZJH 找到：它的种类
    }
    return -1;   // 20261011 ZJH 没画这条线
}

// 20261031 ZJH 右键菜单：多选、群组、单个工具、空白四种情形各给各的项
void ToolFlowView::showContextMenu(const QString& strNode, const QPoint& ptGlobal) {
    QMenu menu(this);  // 20261031 ZJH 菜单
    // 20261011 ZJH Q2d-T10：多选着（右键点在多选里或空白处）：最上面「组合」，不能组就灰掉、悬停说原因
    if (m_lstMulti.size() >= 2 && (strNode.isEmpty() || m_lstMulti.contains(strNode))) {
        const QString strWhy = groupRefusal();   // 20261011 ZJH 空 = 能组
        // 20261031 ZJH 「组合」：多选的组成群组
        QAction* pGroup = menu.addAction(tr("组合"), this, [this] { groupSelection(); });
        pGroup->setShortcut(keys::group());      // 20261031 ZJH 快捷键提示
        pGroup->setEnabled(strWhy.isEmpty());    // 20261031 ZJH 不能组就灰掉
        // 20261031 ZJH 灰掉时悬停说原因
        if (!strWhy.isEmpty()) {
            pGroup->setToolTip(strWhy);          // 20261031 ZJH 原因
            menu.setToolTipsVisible(true);       // 20261031 ZJH 菜单项的悬停说明要显式打开
        }
        // 20261011 ZJH Q2d 评审 B-I3：多选着：删的是选中的全部（一步撤回）；改名、停用、上下移只对一个工具有意义，这里不给
        const QStringList lstSel = m_lstMulti;   // 20261011 ZJH 拷一份
        // 20261031 ZJH 「删除选中的 N 个」：一步删完、一步撤回
        QAction* pDelMany = menu.addAction(tr("删除选中的 %1 个").arg(lstSel.size()), this, [this, lstSel] { emit deleteManyRequested(lstSel); });
        pDelMany->setShortcut(keys::remove());   // 20261031 ZJH 快捷键提示
        menu.exec(ptGlobal);                     // 20261031 ZJH 弹出
        return;  // 20261031 ZJH 多选菜单到此为止
    }
    const QString strAnchor = anchorOf(strNode);   // 20261011 ZJH Q2d-T10：右键在群组上 = 插到群组之后（它最下游的成员下面）
    // 20261011 ZJH 「插入工具 ▸ 类别 ▸ 工具」：只列这台机器装了的、缺省不藏的；插到右键的那个工具下方（空白 = 最后）
    // 20261029 ZJH P3 终审修 F2：「插入工具」接进链里（原来的后继改接在新工具后面）；「插入并列分支」保留原来的做法（从它再拉一支，与原后继并排）
    auto fnToolMenu = [this, &menu, strAnchor](const QString& strTitle, bool bBranch) {   // 20261029 ZJH 建一项「类别 ▸ 工具」子菜单
        QMenu* pIns = menu.addMenu(strTitle);   // 20261029 ZJH 这一项的子菜单
        QMap<int, QMenu*> mapCat;   // 20261011 ZJH 类别 → 子菜单（按类别枚举顺序）
        for (const ToolInfo& info : ToolCatalog::all()) {                    // 20261029 ZJH 目录里每个工具
            if (info.bHiddenByDefault) continue;                             // 20261029 ZJH 缺省藏着的不列
            if (m_pRegistry && !m_pRegistry->has(info.strType)) continue;    // 20261029 ZJH 这台机器没装的不列
            QMenu*& pCat = mapCat[static_cast<int>(info.category)];          // 20261029 ZJH 它那个类别的子菜单
            if (!pCat) pCat = new QMenu(ToolCatalog::categoryName(info.category), pIns);   // 20261029 ZJH 第一次遇到这个类别：建子菜单
            const QString strType = info.strType;         // 20261029 ZJH 类型（捕获进槽）
            const QString strDisplay = info.strDisplay;   // 20261029 ZJH 显示名（捕获进槽）
            pCat->addAction(trTool(info.strDisplay), this, [this, strType, strDisplay, strAnchor, bBranch] {   // 20261029 ZJH 点了这个工具
                if (bBranch) emit insertBranchRequested(strType, strDisplay, strAnchor);   // 20261029 ZJH 并列分支
                else emit insertRequested(strType, strDisplay, strAnchor);                 // 20261029 ZJH 接进链里
            });
        }
        for (QMenu* pCat : mapCat) pIns->addMenu(pCat);   // 20261029 ZJH 按类别顺序挂上
        pIns->setEnabled(!mapCat.isEmpty());              // 20261029 ZJH 一个工具都没有就灰掉
        return pIns;   // 20261029 ZJH 交回子菜单（调用方按需灰掉）
    };
    fnToolMenu(tr("插入工具"), false);   // 20261029 ZJH 接进链里
    // 20261029 ZJH 并列分支要有锚点（右键在空白上 = 插到最后，没有「并列」可言）
    fnToolMenu(tr("插入并列分支"), true)->setEnabled(!strAnchor.isEmpty());
    // 20261011 ZJH Q2d-T10：群组框：取消组合、改群组名、删群组（删全部成员，一步撤回）；有成员锁着就不许删
    if (isGroup(strNode)) {
        QString strLock;   // 20261011 ZJH 第一个锁着的成员的原因
        // 20261031 ZJH 找第一个锁着的成员
        for (const QString& m : membersOf(strNode)) {
            if (strLock.isEmpty()) strLock = lockOf(m);  // 20261031 ZJH 还没找到就看这个成员
        }
        menu.addSeparator();  // 20261031 ZJH 分隔线
        // 20261031 ZJH 「取消组合」
        menu.addAction(tr("取消组合"), this, [this, strNode] { emit ungroupRequested(strNode); })->setShortcut(keys::ungroup());
        // 20261031 ZJH 「重命名」：改群组名
        menu.addAction(tr("重命名"), this, [this, strNode] { emit renameRequested(strNode); })->setShortcut(keys::rename());
        // 20261031 ZJH 「删除群组」：删全部成员
        QAction* pDelGroup = menu.addAction(tr("删除群组"), this, [this, strNode] { emit deleteRequested(strNode); });
        pDelGroup->setShortcut(keys::remove());  // 20261031 ZJH 快捷键提示
        pDelGroup->setEnabled(strLock.isEmpty());  // 20261031 ZJH 有成员锁着就灰掉
        // 20261031 ZJH 灰掉时悬停说原因
        if (!strLock.isEmpty()) {
            pDelGroup->setToolTip(strLock);        // 20261031 ZJH 原因
            menu.setToolTipsVisible(true);         // 20261031 ZJH 菜单项的悬停说明要显式打开
        }
        menu.exec(ptGlobal);                       // 20261031 ZJH 弹出
        return;  // 20261031 ZJH 群组菜单到此为止
    }
    // 20261031 ZJH 右键在单个工具上
    if (!strNode.isEmpty()) {
        const vision::FlowNode* pNode = m_flow.node(strNode);  // 20261031 ZJH 这个工具（找不到为空）
        const bool bLocked = !lockOf(strNode).isEmpty();   // 20261011 ZJH 锁着：结构动作灰掉（参数照改）
        // 20261011 ZJH Q2d 评审 B-I1：它在一个收不起来的群组里（别处的编辑让组外工具夹到了成员中间）——给出拆掉它的出口
        if (const QString strBroken = m_collapsed.mapBrokenMember.value(strNode); !strBroken.isEmpty()) {
            menu.addSeparator();  // 20261031 ZJH 分隔线
            // 20261031 ZJH 「取消组合」那个收不起来的群组
            menu.addAction(tr("取消组合「%1」（有组外工具夹在成员中间，收不起来）").arg(strBroken), this, [this, strBroken] { emit ungroupRequested(strBroken); })
                ->setShortcut(keys::ungroup());
        }
        menu.addSeparator();  // 20261031 ZJH 分隔线
        // 20261031 ZJH 「重命名」
        QAction* pRename = menu.addAction(tr("重命名"), this, [this, strNode] { emit renameRequested(strNode); });
        pRename->setShortcut(keys::rename());  // 20261031 ZJH 快捷键提示
        pRename->setEnabled(!bLocked);         // 20261031 ZJH 锁着灰掉
        // 20261031 ZJH 「删除」
        QAction* pDel = menu.addAction(tr("删除"), this, [this, strNode] { emit deleteRequested(strNode); });
        pDel->setShortcut(keys::remove());     // 20261031 ZJH 快捷键提示
        pDel->setEnabled(!bLocked);            // 20261031 ZJH 锁着灰掉
        const bool bEnabled = pNode ? pNode->bEnabled : true;  // 20261031 ZJH 现在是不是启用的（找不到按启用）
        // 20261031 ZJH 「停用」或「启用」：按现状反着来
        QAction* pEn = menu.addAction(bEnabled ? tr("停用") : tr("启用"), this, [this, strNode, bEnabled] { emit enableRequested(strNode, !bEnabled); });
        pEn->setEnabled(!bLocked);             // 20261031 ZJH 锁着灰掉
        menu.addSeparator();                   // 20261031 ZJH 分隔线
        // 20261031 ZJH 「上移」
        menu.addAction(tr("上移"), this, [this, strNode] { emit moveRequested(strNode, true); })->setEnabled(!bLocked);
        // 20261031 ZJH 「下移」
        menu.addAction(tr("下移"), this, [this, strNode] { emit moveRequested(strNode, false); })->setEnabled(!bLocked);
        menu.addSeparator();                   // 20261031 ZJH 分隔线
        // 20261031 ZJH 「运行到此」
        menu.addAction(tr("运行到此"), this, [this, strNode] { emit runToRequested(strNode); })->setShortcut(keys::runTo());
        // 20261031 ZJH 「只跑这一个」
        menu.addAction(tr("只跑这一个"), this, [this, strNode] { emit runOnlyRequested(strNode); })->setShortcut(keys::runOnly());
        if (bLocked) menu.setToolTip(lockOf(strNode));  // 20261031 ZJH 锁着：菜单悬停说原因
    }
    menu.exec(ptGlobal);  // 20261031 ZJH 弹出菜单（空白处只有插入两项）
}

}  // namespace quartz::ui

namespace quartz::ui {

// ============================================================================
// 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」）：「列表 / 画布」两种看法、页签条露藏
// ============================================================================

// 20261104 ZJH 页签条露没露（只看本区里显没显，不管窗口此刻在不在屏上）
bool ToolFlowView::tabsShown() const { return m_pTabs->isVisibleTo(this); }

// 20261104 ZJH 页签条只在多于一页时露：只剩「工具流程」一页时它只是在重复标题条
void ToolFlowView::refreshTabsShown() {
    m_pTabs->setVisible(m_pTabs->count() > 1);   // 20261104 ZJH 多于一页才露
}

// 20261104 ZJH 宿主交进来 / 收回清单：交了露两段切换；收回时从「工具流程」页摘下（不删、父对象留给调用方再摆），退回画布
void ToolFlowView::setListView(QWidget* pList) {
    if (pList == m_pListView) return;                // 20261104 ZJH 没变
    if (m_pListView) {                               // 20261104 ZJH 先把旧的摘下
        m_pFlowStack->removeWidget(m_pListView);     // 20261104 ZJH 只摘出叠放（不删；调用方接着换父摆回去）
        m_pListView = nullptr;                       // 20261104 ZJH 忘掉
    }
    if (pList) {                                     // 20261104 ZJH 交了新的
        m_pFlowStack->addWidget(pList);              // 20261104 ZJH 换父进来当第 1 张（不是当前页时叠放自己藏它；不另调 show）
        m_pListView = pList;                         // 20261104 ZJH 记下
    }
    m_pModeSeg->setVisible(m_pListView != nullptr && m_pTabs->currentIndex() == 0);   // 20261104 ZJH 有清单、在「工具流程」页才露两段
    if (!m_pListView) m_eFlowMode = ToolFlowMode::Canvas;   // 20261104 ZJH 没清单只有画布
    applyFlowMode();                                 // 20261104 ZJH 按看法摆
}

// 20261104 ZJH 切看法（与人点那一段同一条路）；没有清单时只认画布。只是看法：不进撤销栈、不落盘
void ToolFlowView::setFlowMode(ToolFlowMode eMode) {
    if (eMode == ToolFlowMode::List && !m_pListView) eMode = ToolFlowMode::Canvas;   // 20261104 ZJH 没清单可看
    m_eFlowMode = eMode;   // 20261104 ZJH 记下
    applyFlowMode();       // 20261104 ZJH 摆
}

// 20261104 ZJH 用例：标题条上那一段
QPushButton* ToolFlowView::flowModeButton(ToolFlowMode eMode) const {
    return eMode == ToolFlowMode::List ? m_pBtnList : m_pBtnCanvas;   // 20261104 ZJH 按看法交回那一颗
}

// 20261104 ZJH 按看法摆：「工具流程」页换张、两段按下态（选中那段主色白字）、缩放控件只在画布下露
void ToolFlowView::applyFlowMode() {
    const bool bList = m_eFlowMode == ToolFlowMode::List && m_pListView;   // 20261104 ZJH 此刻看列表
    m_pFlowStack->setCurrentWidget(bList ? m_pListView : static_cast<QWidget*>(m_pScroll));   // 20261104 ZJH 换张
    (bList ? m_pBtnList : m_pBtnCanvas)->setChecked(true);   // 20261104 ZJH 互斥组：按下这一段，另一段自己弹起
    // 20261104 ZJH 同顶栏「生产 / 调机」：按下那段挂 [primary="true"]（主色底 + 白字；:checked 只换底色，浅色主题下字压不住）
    for (QPushButton* pBtn : {m_pBtnList, m_pBtnCanvas}) {
        if (pBtn->property("primary").toBool() == pBtn->isChecked()) continue;   // 20261104 ZJH 没变不重套样式
        pBtn->setProperty("primary", pBtn->isChecked());   // 20261104 ZJH 记下
        pBtn->style()->unpolish(pBtn);                     // 20261104 ZJH 让属性选择器重新匹配
        pBtn->style()->polish(pBtn);                       // 20261104 ZJH 按新属性重新套样式表
        pBtn->update();                                    // 20261104 ZJH 重画
    }
    m_pZoomCtl->setVisible(!bList);   // 20261104 ZJH 缩放只对方框图有意义（左边的试跑合计两种看法都露）
    // 20261104 ZJH P2b：摆出来的看法变了——告诉宿主（工具页的后续卡片、放置区、触发页签、输出端口条只在画布时露）
    const ToolFlowMode eShown = bList ? ToolFlowMode::List : ToolFlowMode::Canvas;   // 20261104 ZJH 此刻露着的
    if (eShown != m_eShownMode) {     // 20261104 ZJH 变了才发（反复摆同一个不发）
        m_eShownMode = eShown;        // 20261104 ZJH 记下
        emit flowModeChanged(eShown); // 20261104 ZJH 发
    }
}

// 20261104 ZJH 清单里点了一行 = 在工具流程上点它：方框跟着高亮（收在群组里的高亮群组框）、发 nodeClicked（编辑器选中它；宿主换回工作区）
void ToolFlowView::clickFromList(const QString& strNode) {
    if (strNode.isEmpty()) return;             // 20261104 ZJH 点空白不算
    m_strSelected = shownNameOf(strNode);      // 20261104 ZJH 同 setSelectedNode：成员认它的群组框
    m_lstMulti.clear();                        // 20261104 ZJH 普通点一下清掉多选（同鼠标点方框）
    m_pCanvas->update();                       // 20261104 ZJH 重画选中框
    emit nodeClicked(strNode);                 // 20261104 ZJH 与鼠标点方框同一个信号（发的是成员本身：编辑器选中的就是它）
}

}  // namespace quartz::ui
