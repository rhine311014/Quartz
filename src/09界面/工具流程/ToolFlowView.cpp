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
#include "ToolRegistry.h"

#include <QContextMenuEvent>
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
    QPainterPath path;
    path.moveTo(rc.left(), rc.center().y());
    path.lineTo(rc.left() + dTip, rc.top());
    path.lineTo(rc.right() - dTip, rc.top());
    path.lineTo(rc.right(), rc.center().y());
    path.lineTo(rc.right() - dTip, rc.bottom());
    path.lineTo(rc.left() + dTip, rc.bottom());
    path.closeSubpath();
    return path;
}

// 20261021 ZJH Q17-P2：工具框上的耗时文字（< 1 s 写毫秒一位小数，否则秒两位小数）
QString toolFlowTimeText(qint64 nUs) {
    if (nUs < 1000000) return QStringLiteral("%1 ms").arg(static_cast<double>(nUs) / 1000.0, 0, 'f', 1);   // i18n: skip（单位）
    return QStringLiteral("%1 s").arg(static_cast<double>(nUs) / 1e6, 0, 'f', 2);                          // i18n: skip（单位）
}

// 20261011 ZJH 状态角标：0 = 不画、1 = 通过、2 = 不通过、3 = 出错 / 超时
int badgeOf(const vision::NodeBrief& b) {
    switch (b.status) {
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
    explicit ToolFlowCanvas(ToolFlowView* pView) : QWidget(pView), m_pView(pView) {
        setFocusPolicy(Qt::StrongFocus);   // 20261011 ZJH F2 / Del 要焦点
        setAcceptDrops(true);              // 20261011 ZJH 接工具库拖来的工具
        setMouseTracking(false);
    }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* pEvent) override {
        setFocus(Qt::MouseFocusReason);
        if (pEvent->button() != Qt::LeftButton) return;
        const QString strNode = m_pView->nodeAt(pEvent->position());   // 20261011 ZJH 点中的工具（空白 = 空）
        // 20261011 ZJH Q2d-T10：Ctrl+点 = 加进 / 移出多选（不换单选、不发 nodeClicked）
        if ((pEvent->modifiers() & Qt::ControlModifier) && !strNode.isEmpty()) {
            m_pView->toggleMulti(strNode);
            return;
        }
        m_pView->m_strSelected = strNode;
        m_pView->m_lstMulti.clear();   // 20261011 ZJH Q2d-T10：普通点一下清掉多选
        update();
        emit m_pView->nodeClicked(strNode);
    }
    // 20261011 ZJH Q2c-T10：双击工具 = 画布上双击卡片体（第一下按下已经选中它）；空白处不发
    void mouseDoubleClickEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() != Qt::LeftButton) return;
        const QString strNode = m_pView->nodeAt(pEvent->position());
        if (!strNode.isEmpty()) emit m_pView->nodeDoubleClicked(strNode);
    }
    void contextMenuEvent(QContextMenuEvent* pEvent) override {
        const QString strNode = m_pView->nodeAt(pEvent->pos());
        // 20261011 ZJH Q2d-T10：右键点在多选里——保住多选（菜单要给「组合」）；点在别的工具上才按单选
        const bool bInMulti = !strNode.isEmpty() && m_pView->m_lstMulti.contains(strNode);
        if (!bInMulti && !strNode.isEmpty() && (strNode != m_pView->m_strSelected || !m_pView->m_lstMulti.isEmpty())) {
            m_pView->m_strSelected = strNode;   // 20261011 ZJH 右键先选中（同画布）
            m_pView->m_lstMulti.clear();
            update();
            emit m_pView->nodeClicked(strNode);
        }
        m_pView->showContextMenu(strNode, pEvent->globalPos());
    }
    void keyPressEvent(QKeyEvent* pEvent) override {
        // 20261011 ZJH Q2d-T10：Ctrl+G 组合多选的、Ctrl+U 拆开选中的群组
        const QKeySequence seq(pEvent->keyCombination());
        if (seq == keys::group()) {
            m_pView->groupSelection();
            return;
        }
        if (seq == keys::ungroup()) {
            m_pView->ungroupSelected();
            return;
        }
        const QString strSel = m_pView->m_strSelected;   // 20261011 ZJH Q2b 评审 C1：拷一份（改名框是模态的，期间刷新会改 m_strSelected）
        if (pEvent->key() == Qt::Key_Delete) {
            m_pView->deleteSelection();   // 20261011 ZJH Q2d 评审 B-I3：多选着全删，否则删单选的
            return;
        }
        if (!m_pView->m_lstMulti.isEmpty() && pEvent->key() == Qt::Key_F2) return;   // 20261011 ZJH Q2d 评审 B-I3：多选着不改名（改谁说不清）
        if (!strSel.isEmpty() && pEvent->key() == Qt::Key_F2) {
            emit m_pView->renameRequested(strSel);   // 20261011 ZJH F2 改名
            return;
        }
        if (!strSel.isEmpty() && pEvent->key() == Qt::Key_Delete) {
            emit m_pView->deleteRequested(strSel);   // 20261011 ZJH Del 删除
            return;
        }
        QWidget::keyPressEvent(pEvent);
    }
    void wheelEvent(QWheelEvent* pEvent) override {
        if (pEvent->modifiers() & Qt::ControlModifier) {
            const int nStep = pEvent->angleDelta().y() > 0 ? 10 : -10;   // 20261011 ZJH Ctrl+滚轮：每格 10%
            m_pView->setZoom(m_pView->zoom() + nStep / 100.0);
            pEvent->accept();
            return;
        }
        pEvent->ignore();   // 20261011 ZJH 交给滚动区滚
    }
    void dragEnterEvent(QDragEnterEvent* pEvent) override {
        if (pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) pEvent->acceptProposedAction();
    }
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
    void dropEvent(QDropEvent* pEvent) override {
        m_pView->m_strDropAnchor.clear();   // 20261029 ZJH 松手：收掉插入线
        update();                           // 20261029 ZJH 重画
        if (!pEvent->mimeData() || !pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) return;
        const QString strType = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(FlowCanvas::kMimeToolType)));
        if (strType.isEmpty()) return;   // 20261011 ZJH 负载坏了：安静忽略
        // 20261011 ZJH 落在工具上 = 插到它下方；空白 = 最后（20261029 ZJH P3 终审修 F2：两个工具之间的空隙 = 插在两者之间）
        m_pView->dropToolAt(strType, m_pView->sceneOf(pEvent->position()));   // 20261029 ZJH 按落点插（画布坐标换成场景坐标）
        pEvent->acceptProposedAction();
    }

private:
    void drawBox(QPainter& p, const QString& strNode, const ThemeTokens& t);
    void drawGroupBox(QPainter& p, const QString& strGroup, const ThemeTokens& t);   // 20261011 ZJH Q2d-T10：群组（三层叠）
    ToolFlowView* m_pView = nullptr;   // 20261011 ZJH 所属视图（父对象）
};

void ToolFlowCanvas::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 当前主题
    p.fillRect(rect(), t.colorCanvasBg);
    if (!m_pView->m_layout.bValid) {
        // 20261011 ZJH 空流程 / 成环：说一句怎么开始（成环的流程方案里存不下，只可能是空）
        p.setPen(t.colorTextDim);
        p.drawText(rect().adjusted(12, 12, -12, -12), Qt::AlignCenter | Qt::TextWordWrap,
                   ToolFlowView::tr("流程是空的：在下面的工具库里双击一个工具，或把它拖到这里"));
        return;
    }
    p.scale(m_pView->m_dZoom, m_pView->m_dZoom);           // 20261011 ZJH 缩放
    p.translate(-m_pView->m_rcBounds.topLeft());           // 20261011 ZJH 场景原点
    const QString& strSel = m_pView->m_strSelected;
    // 20261011 ZJH 先画线（方框盖在线上面）
    for (const RoutedEdge& e : m_pView->m_vecEdges) {
        if (e.poly.size() < 2) continue;
        // 20261011 ZJH 选中工具的入线出线（Q2d-T10：多选着不标线）
        const bool bSel = m_pView->m_lstMulti.isEmpty() && !strSel.isEmpty() && (e.strFrom == strSel || e.strTo == strSel);
        const bool bGateLine = e.eKind == ToolEdgeKind::Gate || e.eKind == ToolEdgeKind::GateElse;   // 20261011 ZJH Q2d：条件的两支
        QColor c = bGateLine ? t.colorWarnText : t.colorTextDim;                              // 20261011 ZJH 条件的两支橙、其余灰
        if (bSel) c = t.colorPrimary;                                                         // 20261011 ZJH 选中的变蓝
        QPen pen(c, bSel ? 2.0 : 1.3);
        if (e.eKind != ToolEdgeKind::Data) pen.setStyle(Qt::DashLine);                        // 20261011 ZJH 触发 / 条件门：虚线
        p.setPen(pen);
        p.setBrush(Qt::NoBrush);
        p.drawPolyline(e.poly);
        // 20261011 ZJH 箭头：朝下的小三角，尖在目标框顶边
        const QPointF ptEnd = e.poly.last();
        p.setPen(Qt::NoPen);
        p.setBrush(c);
        p.drawPolygon(QPolygonF{ptEnd, ptEnd + QPointF(-4.0, -7.0), ptEnd + QPointF(4.0, -7.0)});
        // 20261011 ZJH 触发 / 条件门：源端小圆点（条件门实心、触发空心）；条件门旁写「条件」。
        // Q2d：默认支空心、旁写「默认」（MERLIC：实心「条件」、空心「默认」）
        if (e.eKind != ToolEdgeKind::Data) {
            p.setPen(QPen(c, 1.3));
            p.setBrush(e.eKind == ToolEdgeKind::Gate ? QBrush(c) : QBrush(t.colorCanvasBg));
            p.drawEllipse(e.poly.first() + QPointF(0.0, 3.0), 3.0, 3.0);
            if (bGateLine) {
                const QFont f = Theme::fontFor(t, FontRole::Caption);   // 20261028 ZJH P3-a（审核 V1）：条件线上的小字报角色「辅助」（9 pt；原来正文 ×0.85）
                p.setFont(f);
                p.setPen(c);
                p.drawText(e.poly.first() + QPointF(6.0, 14.0), e.eKind == ToolEdgeKind::Gate ? ToolFlowView::tr("条件") : ToolFlowView::tr("默认"));
            }
        }
    }
    // 20261011 ZJH 再画方框
    for (const QString& strNode : m_pView->m_layout.lstOrder) {
        if (m_pView->isGroup(strNode)) drawGroupBox(p, strNode, t);   // 20261011 ZJH Q2d-T10：群组框
        else drawBox(p, strNode, t);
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

void ToolFlowCanvas::drawBox(QPainter& p, const QString& strNode, const ThemeTokens& t) {
    const vision::FlowNode* pNode = m_pView->m_flow.node(strNode);   // 20261011 ZJH 这个工具
    if (!pNode) return;
    const QRectF rc = toolBoxRect(m_pView->m_layout, strNode, m_pView->m_metrics);
    const ToolInfo info = ToolCatalog::info(pNode->strType);                      // 20261011 ZJH 类别与显示名
    const bool bSel = m_pView->isHighlighted(strNode);                             // 20261011 ZJH 选中（Q2d-T10：多选着按多选）
    const bool bHatch = toolNotExecuted(strNode, m_pView->m_mapBriefs, m_pView->m_bHaveRun);   // 20261011 ZJH 本轮没执行
    const bool bDim = bHatch || !pNode->bEnabled;                                  // 20261011 ZJH 字发灰
    const QPainterPath path = pNode->strType == QLatin1String("Condition") ? hexagonPath(rc) : [&rc, &t] {   // i18n: skip（类型名）（20261028 ZJH P3-i：多捕获令牌取圆角）
        QPainterPath pp;
        pp.addRoundedRect(rc, t.nRadiusPx, t.nRadiusPx);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「中」档（原 6）
        return pp;
    }();
    p.fillPath(path, t.colorPanel);                                                // 20261011 ZJH 底色
    if (bSel) {
        QColor cSel = t.colorPrimary;                                              // 20261011 ZJH 选中：主色半透明盖一层（MERLIC 的浅蓝底；不用 colorSelected——那是琥珀色）
        cSel.setAlpha(90);
        p.fillPath(path, cSel);
    }
    if (bHatch) {
        QColor cHatch = t.colorTextDim;
        cHatch.setAlpha(110);
        p.fillPath(path, QBrush(cHatch, Qt::BDiagPattern));                        // 20261011 ZJH 斜纹
    }
    p.setPen(QPen(bSel ? t.colorPrimary : t.colorBorder, bSel ? 2.0 : 1.0));      // 20261011 ZJH 边框（选中蓝边）
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    if (m_pView->m_collapsed.mapBrokenMember.contains(strNode)) {
        // 20261011 ZJH Q2d 评审 B-I1：收不起来的群组的成员——外面描一圈警告色虚线（右键 / Ctrl+U 可以取消组合）
        QPen penBroken(t.colorWarnText, 1.2, Qt::DashLine);
        p.setPen(penBroken);
        p.drawRoundedRect(rc.adjusted(-3.0, -3.0, 3.0, 3.0), t.nRadiusPx + 3.0, t.nRadiusPx + 3.0);   // 20261028 ZJH P3-i：外扩 3 px 的选中框与卡片同心（卡片圆角「中」档 + 3，原 8）
    }
    // 20261011 ZJH 类别色小圆点
    p.setPen(Qt::NoPen);
    p.setBrush(ToolCatalog::categoryColor(info.category, t));
    p.drawEllipse(QPointF(rc.left() + 14.0, rc.top() + 14.0), 4.0, 4.0);
    // 20261011 ZJH 两行字：类型显示名（粗）/ 实例名（与显示名相同时不写）
    const QString strDisplay = trTool(info.strDisplay);                            // 20261011 ZJH 界面语言
    const bool bTwoLines = strNode != info.strDisplay && strNode != strDisplay;
    QString strLine2 = bTwoLines ? strNode : QString();
    if (!pNode->bEnabled) strLine2 = strLine2.isEmpty() ? ToolFlowView::tr("已停用") : strLine2 + ToolFlowView::tr(" · 已停用");
    const QString strCamNote = m_pView->cameraNote(strNode);   // 20261026 ZJH P2-c2：多相机工位里它读哪台
    // 20261026 ZJH 评审 I4：相机段放最前（第二行窄、从右边省略——读哪台比实例名要紧，不该最先被省掉）
    if (!strCamNote.isEmpty()) strLine2 = strLine2.isEmpty() ? strCamNote : strCamNote + QStringLiteral(" · ") + strLine2;   // i18n: skip（分隔符）
    // 20261026 ZJH P2-d2：这一轮没成的原因放在最前（框一眼看出卡尺没找到边、斑点没套住），这一行改红字
    const QString strFail = m_pView->failNote(strNode);
    if (!strFail.isEmpty()) strLine2 = strLine2.isEmpty() ? strFail : strFail + QStringLiteral(" · ") + strLine2;   // i18n: skip（分隔符）
    QFont fBold = font();
    fBold.setBold(true);
    p.setFont(fBold);
    p.setPen(bDim ? t.colorTextDim : t.colorText);
    const QFontMetricsF fmBold(fBold);
    const QRectF rcLine1(rc.left() + 24.0, rc.top() + 4.0, rc.width() - 30.0, strLine2.isEmpty() ? rc.height() - 8.0 : rc.height() / 2.0 - 2.0);
    p.drawText(rcLine1, Qt::AlignLeft | (strLine2.isEmpty() ? Qt::AlignVCenter : Qt::AlignBottom),
               fmBold.elidedText(strDisplay, Qt::ElideRight, rcLine1.width()));
    // 20261021 ZJH Q17-P2（设计 R3）：本轮耗时写在框右下、角标左边（原右栏「流程」页的耗时列；没跑 / 跳过的不写）
    const QString strTime = m_pView->timeText(strNode);   // 20261021 ZJH 空 = 不写
    const QFont fontTime = Theme::fontFor(t, FontRole::Caption);   // 20261021 ZJH 耗时用小一号的字（20261028 ZJH P3-a：报角色「辅助」9 pt，原来正文 ×0.8）
    const double dTimeW = strTime.isEmpty() ? 0.0 : QFontMetricsF(fontTime).horizontalAdvance(strTime) + 6.0;   // 20261021 ZJH 第二行给它让出的宽
    if (!strLine2.isEmpty()) {
        QFont fNorm = font();
        p.setFont(fNorm);
        p.setPen(strFail.isEmpty() ? t.colorTextDim : t.colorNgText);   // 20261026 ZJH P2-d2：带没成原因的这一行红字
        const QFontMetricsF fm(fNorm);
        const QRectF rcLine2(rc.left() + 24.0, rc.center().y() + 2.0, std::max(20.0, rc.width() - 40.0 - dTimeW), rc.height() / 2.0 - 6.0);
        p.drawText(rcLine2, Qt::AlignLeft | Qt::AlignTop, fm.elidedText(strLine2, Qt::ElideRight, rcLine2.width()));
    }
    if (hasExposeMark(m_pView->m_flow, strNode)) drawExposeMark(p, rc, t);   // 20261015 ZJH Q13c-T3：开放了参数 / 结果的工具右上角带标记
    if (!strTime.isEmpty()) {
        p.setFont(fontTime);
        p.setPen(t.colorTextDim);
        const QRectF rcT(rc.left() + 24.0, rc.bottom() - 15.0, rc.width() - 42.0, 13.0);   // 20261021 ZJH 右边留给状态角标
        p.drawText(rcT, Qt::AlignRight | Qt::AlignVCenter, strTime);
    }
    // 20261011 ZJH 右下角状态角标
    if (m_pView->m_bHaveRun) {
        const auto it = m_pView->m_mapBriefs.constFind(strNode);
        const int nBadge = it == m_pView->m_mapBriefs.cend() ? 0 : badgeOf(*it);
        if (nBadge != 0) drawStatusBadge(p, QPointF(rc.right() - 9.0, rc.bottom() - 9.0), nBadge, t);   // 20261028 ZJH P3-b：状态图标（原 ✓ ✕ ! 字）
    }
}

// 20261011 ZJH Q2d-T10：群组框——三层叠（后两层往右上错开、都在方框以内：连线的出点落点不被盖住）；
// 字写群组名与成员数；状态取成员里最坏的；全部成员都没执行才打斜纹、全部停用才发灰
void ToolFlowCanvas::drawGroupBox(QPainter& p, const QString& strGroup, const ThemeTokens& t) {
    const QRectF rc = toolBoxRect(m_pView->m_layout, strGroup, m_pView->m_metrics);   // 20261011 ZJH 整格
    if (rc.isEmpty()) return;
    const QStringList lstMembers = m_pView->membersOf(strGroup);   // 20261011 ZJH 成员
    const bool bSel = m_pView->isHighlighted(strGroup);             // 20261011 ZJH 选中
    const bool bHatch = m_pView->shownNotExecuted(strGroup);        // 20261011 ZJH 全部没执行
    bool bAllDisabled = !lstMembers.isEmpty();   // 20261011 ZJH 全部停用
    int nWorst = 0;                              // 20261011 ZJH 最坏的角标（0 无 / 1 过 / 2 不过 / 3 出错——数大的坏）
    for (const QString& m : lstMembers) {
        const vision::FlowNode* pN = m_pView->m_flow.node(m);
        if (!pN || pN->bEnabled) bAllDisabled = false;
        if (!m_pView->m_bHaveRun) continue;
        const auto it = m_pView->m_mapBriefs.constFind(m);
        if (it != m_pView->m_mapBriefs.cend()) nWorst = std::max(nWorst, badgeOf(*it));
    }
    constexpr double kStep = 4.0;   // 20261011 ZJH 每层错开的距离（100% 下看得出是一摞）
    QRectF rcFront;                 // 20261011 ZJH 最前一层
    for (int k = 2; k >= 0; --k) {   // 20261011 ZJH 从后往前画
        const QRectF rcK(rc.left() + k * kStep, rc.top() + (2 - k) * kStep, rc.width() - 2.0 * kStep, rc.height() - 2.0 * kStep);
        QPainterPath path;
        path.addRoundedRect(rcK, t.nRadiusPx, t.nRadiusPx);   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「中」档（原 6）
        p.fillPath(path, t.colorPanel);
        if (k == 0) {
            rcFront = rcK;
            if (bSel) {
                QColor cSel = t.colorPrimary;   // 20261011 ZJH 选中：同工具框的浅蓝底
                cSel.setAlpha(90);
                p.fillPath(path, cSel);
            }
            if (bHatch) {
                QColor cHatch = t.colorTextDim;
                cHatch.setAlpha(110);
                p.fillPath(path, QBrush(cHatch, Qt::BDiagPattern));
            }
        }
        p.setPen(QPen((bSel && k == 0) ? t.colorPrimary : t.colorBorder, (bSel && k == 0) ? 2.0 : 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    // 20261011 ZJH 左上角小图标：两个错开的小方块（群组）
    p.setPen(QPen(t.colorTextDim, 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRect(QRectF(rcFront.left() + 9.0, rcFront.top() + 11.0, 7.0, 7.0));
    p.drawRect(QRectF(rcFront.left() + 12.0, rcFront.top() + 8.0, 7.0, 7.0));
    // 20261011 ZJH 两行字：群组名（粗）/「群组 · n 个工具」
    QFont fBold = font();
    fBold.setBold(true);
    p.setFont(fBold);
    p.setPen((bHatch || bAllDisabled) ? t.colorTextDim : t.colorText);
    const QFontMetricsF fmBold(fBold);
    const QRectF rcLine1(rcFront.left() + 24.0, rcFront.top() + 2.0, rcFront.width() - 30.0, rcFront.height() / 2.0 - 2.0);
    p.drawText(rcLine1, Qt::AlignLeft | Qt::AlignBottom, fmBold.elidedText(strGroup, Qt::ElideRight, rcLine1.width()));
    QFont fNorm = font();
    p.setFont(fNorm);
    p.setPen(t.colorTextDim);
    const QFontMetricsF fm(fNorm);
    const QString strLine2 = bAllDisabled ? ToolFlowView::tr("群组 · %1 个工具 · 已停用").arg(lstMembers.size())
                                          : ToolFlowView::tr("群组 · %1 个工具").arg(lstMembers.size());
    const QRectF rcLine2(rcFront.left() + 24.0, rcFront.center().y() + 1.0, rcFront.width() - 40.0, rcFront.height() / 2.0 - 4.0);
    p.drawText(rcLine2, Qt::AlignLeft | Qt::AlignTop, fm.elidedText(strLine2, Qt::ElideRight, rcLine2.width()));
    if (m_pView->exposeMarked(strGroup)) drawExposeMark(p, rcFront, t);   // 20261015 ZJH Q13c-T3：有成员开放了参数 / 结果，群组框也带标记
    // 20261011 ZJH 右下角：成员里最坏的状态
    if (nWorst != 0) drawStatusBadge(p, QPointF(rcFront.right() - 9.0, rcFront.bottom() - 9.0), nWorst, t);   // 20261028 ZJH P3-b：状态图标（原 ✓ ✕ ! 字）
}

// ============================================================================
// 20261011 ZJH 视图
// ============================================================================

ToolFlowView::ToolFlowView(QWidget* pParent) : QWidget(pParent) {
    auto* pV = new QVBoxLayout(this);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(0);
    // 20261011 ZJH 顶上：页签 + 右上放大镜
    auto* pHead = new QWidget(this);
    auto* pHeadL = new QHBoxLayout(pHead);
    pHeadL->setContentsMargins(uiTokens().nSpace1, uiTokens().nSpace1, uiTokens().nSpace1, 0);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 2, 4, 0)
    m_pTabs = new QTabBar(pHead);
    m_pTabs->setDrawBase(false);
    m_pTabs->addTab(tr("工具流程"));
    pHeadL->addWidget(m_pTabs);
    pHeadL->addStretch(1);
    m_pBtnFind = new QToolButton(pHead);
    m_pBtnFind->setIcon(themedIcon(QString::fromLatin1(icons::kSearch)));   // 20261028 ZJH P3-b：放大镜图标（原 🔍 字）
    m_pBtnFind->setIconSize(QSize(16, 16));                                  // 20261028 ZJH 16 逻辑像素
    m_pBtnFind->setToolTip(tr("在工具流程里搜索工具"));
    m_pBtnFind->setAccessibleName(tr("在工具流程里搜索工具"));               // 20261028 ZJH 只有图标：读屏说它做什么
    m_pBtnFind->setAutoRaise(true);
    pHeadL->addWidget(m_pBtnFind);
    pV->addWidget(pHead);
    // 20261011 ZJH 搜索条：↑ ↓ 输入框 n/m ×
    m_pFindBar = new QWidget(this);
    auto* pFindL = new QHBoxLayout(m_pFindBar);
    pFindL->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 2, 4, 2)
    auto* pUp = new QToolButton(m_pFindBar);
    pUp->setIcon(themedIcon(QString::fromLatin1(icons::kArrowUp)));       // 20261028 ZJH P3-b：上箭头图标（原 ↑ 字）
    pUp->setIconSize(QSize(16, 16));                                       // 20261028 ZJH 16 逻辑像素
    pUp->setToolTip(tr("上一个"));
    pUp->setAccessibleName(tr("上一个"));                                  // 20261028 ZJH 只有图标：读屏说它做什么
    auto* pDown = new QToolButton(m_pFindBar);
    pDown->setIcon(themedIcon(QString::fromLatin1(icons::kArrowDown)));   // 20261028 ZJH P3-b：下箭头图标（原 ↓ 字）
    pDown->setIconSize(QSize(16, 16));                                     // 20261028 ZJH 16 逻辑像素
    pDown->setToolTip(tr("下一个"));
    pDown->setAccessibleName(tr("下一个"));                                // 20261028 ZJH 只有图标：读屏说它做什么
    m_pFindEdit = new QLineEdit(m_pFindBar);
    m_pFindEdit->setPlaceholderText(tr("搜索工具"));
    m_pFindCount = new QLabel(QStringLiteral("0/0"), m_pFindBar);   // i18n: skip（计数）
    auto* pClose = new QToolButton(m_pFindBar);
    pClose->setIcon(themedIcon(QString::fromLatin1(icons::kClose)));   // 20261028 ZJH P3-b：关闭图标（原 × 字）
    pClose->setIconSize(QSize(16, 16));                                 // 20261028 ZJH 16 逻辑像素
    pClose->setToolTip(tr("关闭搜索"));
    pClose->setAccessibleName(tr("关闭搜索"));                          // 20261028 ZJH 只有图标：读屏说它做什么
    pFindL->addWidget(pUp);
    pFindL->addWidget(pDown);
    pFindL->addWidget(m_pFindEdit, 1);
    pFindL->addWidget(m_pFindCount);
    pFindL->addWidget(pClose);
    m_pFindBar->hide();
    pV->addWidget(m_pFindBar);
    // 20261011 ZJH Q2d-T8：本工位被别的工位的「触发工位」触发时，顶上一行写出来源（链接，点了切过去）。折行、不报最小宽：
    // 工位名长度不可控，不能把无边框全屏窗口撑宽
    m_pIncoming = new QLabel(this);
    m_pIncoming->setWordWrap(true);
    m_pIncoming->setTextFormat(Qt::RichText);
    m_pIncoming->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_pIncoming->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 2, 6, 2)
    m_pIncoming->hide();
    connect(m_pIncoming, &QLabel::linkActivated, this, [this](const QString& strHref) { activateIncomingTrigger(strHref.toInt()); });
    pV->addWidget(m_pIncoming);
    // 20261011 ZJH 中间：页签内容（工具流程 = 滚动区里的画布）
    m_pStack = new QStackedWidget(this);
    m_pScroll = new QScrollArea(m_pStack);
    m_pScroll->setWidgetResizable(false);
    m_pScroll->setFrameShape(QFrame::NoFrame);
    m_pScroll->setAlignment(Qt::AlignHCenter | Qt::AlignTop);
    m_pCanvas = new ToolFlowCanvas(this);
    m_pScroll->setWidget(m_pCanvas);
    m_pStack->addWidget(m_pScroll);
    pV->addWidget(m_pStack, 1);
    // 20261011 ZJH 底下：缩放条（滑块、读数、1:1）
    m_pZoomBar = new QWidget(this);
    auto* pZoomL = new QHBoxLayout(m_pZoomBar);
    pZoomL->setContentsMargins(hvMargins(uiTokens().nSpace2, uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 2, 6, 2)
    m_pRunFooter = new QLabel(m_pZoomBar);   // 20261021 ZJH Q17 评审 B-F9：试跑合计（缺省空）
    m_pRunFooter->setObjectName(QStringLiteral("tfRunFooter"));
    pZoomL->addWidget(m_pRunFooter, 1);
    pZoomL->addStretch(1);
    pZoomL->addWidget(new QLabel(tr("缩放"), m_pZoomBar));
    m_pZoomSlider = new QSlider(Qt::Horizontal, m_pZoomBar);
    m_pZoomSlider->setRange(kZoomMin, kZoomMax);
    m_pZoomSlider->setSingleStep(10);
    m_pZoomSlider->setPageStep(10);
    m_pZoomSlider->setValue(100);
    m_pZoomSlider->setFixedWidth(110);
    pZoomL->addWidget(m_pZoomSlider);
    m_pZoomLabel = new QLabel(QStringLiteral("100%"), m_pZoomBar);   // i18n: skip（读数）
    m_pZoomLabel->setMinimumWidth(m_pZoomLabel->fontMetrics().horizontalAdvance(QStringLiteral("200%")) + 4);   // i18n: skip（量宽）
    pZoomL->addWidget(m_pZoomLabel);
    auto* pOne = new QToolButton(m_pZoomBar);
    pOne->setText(QStringLiteral("1:1"));   // i18n: skip（读数）
    pOne->setToolTip(tr("缩放复位到 100%"));
    pZoomL->addWidget(pOne);
    pV->addWidget(m_pZoomBar);
    // 20261011 ZJH 接线
    connect(m_pTabs, &QTabBar::currentChanged, this, [this](int nIdx) {
        m_pStack->setCurrentIndex(nIdx);
        emit pageShown(m_pStack->widget(nIdx));   // 20261021 ZJH Q17 评审 A-2：宿主挂的页（上下限）切到时重建
        m_pZoomBar->setVisible(nIdx == 0);   // 20261011 ZJH 缩放条只属于工具流程页
        m_pBtnFind->setVisible(nIdx == 0);
        if (nIdx != 0) openFindBar(false);
    });
    connect(m_pBtnFind, &QToolButton::clicked, this, [this] { openFindBar(!m_pFindBar->isVisible()); });
    connect(pClose, &QToolButton::clicked, this, [this] { openFindBar(false); });
    connect(pUp, &QToolButton::clicked, this, [this] { searchStep(-1); });
    connect(pDown, &QToolButton::clicked, this, [this] { searchStep(1); });
    connect(m_pFindEdit, &QLineEdit::textChanged, this, [this] { runSearch(); });
    connect(m_pFindEdit, &QLineEdit::returnPressed, this, [this] { searchStep(1); });
    connect(m_pZoomSlider, &QSlider::valueChanged, this, [this](int nValue) {
        m_dZoom = nValue / 100.0;
        applyZoom();
    });
    connect(pOne, &QToolButton::clicked, this, &ToolFlowView::resetZoom);
    // 20261011 ZJH 撤销 / 重做：画布在检测工位上藏着，它身上的快捷键失灵——这里挂同一组键
    auto fnShortcut = [this](const QKeySequence& seq, bool bUndo) {
        auto* pSc = new QShortcut(seq, this);
        pSc->setContext(Qt::WidgetWithChildrenShortcut);
        connect(pSc, &QShortcut::activated, this, [this, bUndo] { emit undoRedoRequested(bUndo); });
    };
    fnShortcut(keys::undo(), true);
    fnShortcut(keys::redo(), false);
    fnShortcut(keys::redoAlt(), false);
    // 20261011 ZJH 滚动区底色与画布一致（画布比视口小时四周不露出别的颜色）；换主题重画
    // 20261028 ZJH P3-a 评审：原来改视口调色板。P3-a 起应用样式表把滚动区视口设成透明（滚动区不再在面板里挖一块页面色的深坑），
    // 样式表一旦命中就盖掉调色板——改用视口自己的样式表（控件自己的样式表优先于应用样式表）
    auto fnBg = [this] {
        // 20261028 ZJH 视口底色取画布令牌色（控件自己的样式表优先于应用样式表）
        m_pScroll->viewport()->setStyleSheet(QStringLiteral("background-color: %1;").arg(Theme::instance().tokens().colorCanvasBg.name()));
        m_pScroll->viewport()->setAutoFillBackground(true);
        m_pCanvas->update();
    };
    fnBg();
    connect(&Theme::instance(), &Theme::changed, this, fnBg);
    relayout();
}

void ToolFlowView::setRegistry(const vision::ToolRegistry* pRegistry) {
    m_pRegistry = pRegistry;   // 20261011 ZJH 换上（连线分类要它）
    relayout();
}

void ToolFlowView::setFlow(const vision::Flow& flow) {
    if (m_layout.bValid && flow.toJson() == m_flow.toJson()) return;   // 20261011 ZJH Q2b 评审 C2：同一份流程不重排
    m_flow = flow;   // 20261011 ZJH 换流程
    relayout();
    if (m_pFindBar->isVisible()) refreshHits();   // 20261011 ZJH Q2b 评审 C1：搜索开着只重算命中，不把选中拽回第一个
}

void ToolFlowView::setBriefs(const QVector<vision::NodeBrief>& vecBriefs, bool bHaveRun) {
    m_mapBriefs.clear();
    for (const vision::NodeBrief& b : vecBriefs) m_mapBriefs.insert(b.strNode, b);   // 20261011 ZJH 按节点名
    m_bHaveRun = bHaveRun;
    m_pCanvas->update();
}

void ToolFlowView::setNodeCameras(const QHash<QString, QString>& mapNodeCam) {
    if (mapNodeCam == m_mapNodeCam) return;   // 20261026 ZJH 没变（不重画）
    m_mapNodeCam = mapNodeCam;                // 20261026 ZJH 换上
    m_pCanvas->update();                      // 20261026 ZJH 重画框上的字
}

QString ToolFlowView::failNote(const QString& strNode) const {
    if (!m_bHaveRun || isGroup(strNode)) return QString();   // 20261026 ZJH 没跑过 / 群组框：不写
    const auto it = m_mapBriefs.constFind(strNode);            // 20261026 ZJH 这一轮的摘要
    if (it == m_mapBriefs.cend()) return QString();            // 20261026 ZJH 这一轮没跑到它
    const vision::NodeBrief& b = it.value();
    // 20261026 ZJH 没成：同状态角标的口径（不通过 / 出错 / 超时 / 输入坏 / 配置错 / 没找到；评审 7），被停的不算（不是它的毛病）；跳过的另有斜纹
    const bool bNotOk = badgeOf(b) >= 2 && b.status != abi::ToolStatus::Aborted;
    if (!bNotOk) return QString();
    return b.strError.section(QLatin1Char('\n'), 0, 0).trimmed();   // 20261026 ZJH 算子写的那句第一行（没写 = 空）
}

QString ToolFlowView::cameraNote(const QString& strNode) const {
    if (isGroup(strNode)) return QString();   // 20261026 ZJH 群组框不写（成员可能读不同的相机）
    const QString strCam = m_mapNodeCam.value(strNode);   // 20261026 ZJH 读哪台
    return strCam.isEmpty() ? QString() : tr("读 %1").arg(strCam);   // 20261026 ZJH 「读 CamB」
}

void ToolFlowView::setSelectedNode(const QString& strNode) {
    const QString strShown = shownNameOf(strNode);   // 20261011 ZJH Q2d-T10：收在群组里的成员 = 它的群组框
    if (strShown == m_strSelected) return;           // 20261011 ZJH 没变（不重画）
    m_strSelected = strShown;
    m_lstMulti.clear();                              // 20261011 ZJH Q2d-T10：别处换了选中，多选作废
    m_pCanvas->update();
    if (!strShown.isEmpty()) ensureVisible(strShown);   // 20261011 ZJH 别处选中的：滚到看得见
}

void ToolFlowView::setNodeLockFn(std::function<QString(const QString& strNode)> fn) { m_fnLock = std::move(fn); }

void ToolFlowView::setGroupCheckFn(std::function<QString(const QStringList& lstNodes)> fn) { m_fnGroupCheck = std::move(fn); }   // 20261011 ZJH Q2d-T10

void ToolFlowView::addPage(QWidget* pPage, const QString& strTitle) {
    if (!pPage) return;
    m_pStack->addWidget(pPage);   // 20261011 ZJH 页签内容
    m_pTabs->addTab(strTitle);    // 20261011 ZJH 页签
}

void ToolFlowView::setRunFooter(const QString& strText, const QColor& color) {
    m_pRunFooter->setText(m_pRunFooter->fontMetrics().elidedText(strText, Qt::ElideRight, 360));   // 20261021 ZJH 长了省略
    m_pRunFooter->setToolTip(strText);
    m_pRunFooter->setStyleSheet(strText.isEmpty() ? QString() : QStringLiteral("color:%1;").arg(color.name()));   // i18n: skip（样式）
}

QString ToolFlowView::runFooterText() const { return m_pRunFooter->toolTip(); }

void ToolFlowView::setPageTitle(QWidget* pPage, const QString& strTitle) {
    const int nIdx = pPage ? m_pStack->indexOf(pPage) : -1;   // 20261021 ZJH 页签与内容同序
    if (nIdx >= 0) m_pTabs->setTabText(nIdx, strTitle);
}

QStringList ToolFlowView::pageTitles() const {
    QStringList lst;
    for (int i = 0; i < m_pTabs->count(); ++i) lst << m_pTabs->tabText(i);
    return lst;
}

bool ToolFlowView::showPage(QWidget* pPage) {
    const int nIdx = pPage ? m_pStack->indexOf(pPage) : -1;
    if (nIdx < 0) return false;   // 20261021 ZJH 不是本区的页
    m_pTabs->setCurrentIndex(nIdx);
    return true;
}

QStringList ToolFlowView::shownNodes() const { return m_layout.lstOrder; }

QRectF ToolFlowView::boxOf(const QString& strNode) const { return toolBoxRect(m_layout, strNode, m_metrics); }

bool ToolFlowView::notExecuted(const QString& strNode) const { return shownNotExecuted(strNode); }   // 20261011 ZJH Q2d-T10：群组按成员

QString ToolFlowView::timeText(const QString& strNode) const {
    if (!m_bHaveRun || isGroup(strNode)) return QString();   // 20261021 ZJH 没跑过 / 群组框：不写
    const auto it = m_mapBriefs.constFind(strNode);
    if (it == m_mapBriefs.cend() || it->status == abi::ToolStatus::Skipped) return QString();   // 20261021 ZJH 本轮没执行
    return toolFlowTimeText(it->nUs);
}

bool ToolFlowView::exposeMarked(const QString& strShown) const {
    const QStringList lstMembers = membersOf(strShown);   // 20261015 ZJH Q13c-T3：群组 = 有一个成员开放了就算
    if (lstMembers.isEmpty()) return hasExposeMark(m_flow, strShown);   // 20261015 ZJH 普通工具：看它自己
    for (const QString& m : lstMembers) {  // 20261015 ZJH 群组：逐个成员看，碰到一个开放的就停
        if (hasExposeMark(m_flow, m)) return true;   // 20261015 ZJH 成员开放了
    }
    return false;   // 20261015 ZJH 一个都没开放
}

bool ToolFlowView::hasEdge(const QString& strFrom, const QString& strTo) const {
    for (const RoutedEdge& e : m_vecEdges) {
        if (e.strFrom == strFrom && e.strTo == strTo) return true;   // 20261011 ZJH 画着
    }
    return false;
}

bool ToolFlowView::clickNode(const QString& strNode) {
    if (!m_layout.mapCell.contains(strNode)) return false;   // 20261011 ZJH 不在画面里
    m_strSelected = strNode;
    m_lstMulti.clear();          // 20261011 ZJH Q2d-T10：普通点一下清掉多选（同鼠标）
    m_pCanvas->update();
    emit nodeClicked(strNode);   // 20261011 ZJH 与鼠标点同一个信号
    return true;
}

bool ToolFlowView::ctrlClickNode(const QString& strNode) {
    if (!m_layout.mapCell.contains(strNode)) return false;   // 20261011 ZJH 不在画面里
    toggleMulti(strNode);   // 20261011 ZJH 同鼠标 Ctrl+点
    return true;
}

QStringList ToolFlowView::multiSelection() const { return m_lstMulti; }

bool ToolFlowView::groupSelection() {
    if (m_lstMulti.size() < 2) return false;   // 20261011 ZJH 不到两个：不发
    const QStringList lst = m_lstMulti;         // 20261011 ZJH 拷一份再发：接收方会刷新视图（重排时改 m_lstMulti）
    emit groupRequested(lst);
    // 20261011 ZJH 成了 = 这几个此刻都收在同一个群组里（编辑器当场刷新了视图）；不成 = 编辑器顶栏已说原因，多选留着好改
    const QString strGroup = m_collapsed.mapMemberToGroup.value(lst.first());
    if (strGroup.isEmpty()) return false;
    for (const QString& n : lst) {
        if (m_collapsed.mapMemberToGroup.value(n) != strGroup) return false;
    }
    m_lstMulti.clear();
    m_strSelected = strGroup;   // 20261011 ZJH 新群组框选中
    m_pCanvas->update();
    return true;
}

bool ToolFlowView::ungroupSelected() {
    QString strGroup = m_strSelected;   // 20261011 ZJH 拷一份（接收方刷新视图会改 m_strSelected）
    // 20261011 ZJH Q2d 评审 B-I1：选中的是收不起来的群组的成员——拆的是那个群组（它没有群组框可选）
    if (!isGroup(strGroup)) strGroup = m_collapsed.mapBrokenMember.value(m_strSelected);
    if (strGroup.isEmpty()) return false;   // 20261011 ZJH 不是群组、也不在群组里
    emit ungroupRequested(strGroup);
    return !groupExists(strGroup);          // 20261011 ZJH 成了 = 它不在了
}

bool ToolFlowView::deleteSelection() {
    if (m_lstMulti.size() >= 2) {
        const QStringList lst = m_lstMulti;   // 20261011 ZJH 拷一份再发（接收方会重排、清多选）
        emit deleteManyRequested(lst);
        return true;
    }
    if (m_strSelected.isEmpty()) return false;   // 20261011 ZJH 没选中：不发
    const QString strSel = m_strSelected;        // 20261011 ZJH 拷一份
    emit deleteRequested(strSel);
    return true;
}

bool ToolFlowView::groupExists(const QString& strGroup) const {
    if (strGroup.isEmpty()) return false;
    if (isGroup(strGroup)) return true;   // 20261011 ZJH 收起的
    for (auto it = m_collapsed.mapBrokenMember.cbegin(); it != m_collapsed.mapBrokenMember.cend(); ++it) {
        if (it.value() == strGroup) return true;   // 20261011 ZJH 收不起来的
    }
    return false;
}

bool ToolFlowView::isGroup(const QString& strName) const { return !strName.isEmpty() && m_collapsed.mapGroupMembers.contains(strName); }

QString ToolFlowView::groupRefusal() const {
    if (m_lstMulti.size() < 2) return tr("先 Ctrl+点选至少两个工具再组合");   // 20261011 ZJH 不到两个
    return m_fnGroupCheck ? m_fnGroupCheck(m_lstMulti) : QString();          // 20261011 ZJH 编辑器的规则（凸、不套组、锁）
}

QString ToolFlowView::anchorOf(const QString& strShown) const {
    if (!isGroup(strShown)) return strShown;   // 20261011 ZJH 工具：就是它
    const QStringList lstMembers = membersOf(strShown);
    QString strErr;   // 20261011 ZJH 成环时的说明（不用）
    const QStringList lstTopo = vision::Flow::topoOrder(m_flow, &strErr);
    for (auto it = lstTopo.crbegin(); it != lstTopo.crend(); ++it) {
        if (lstMembers.contains(*it)) return *it;   // 20261011 ZJH 拓扑序里最后一个成员：没有别的成员在它下游
    }
    return lstMembers.isEmpty() ? QString() : lstMembers.last();
}

bool ToolFlowView::isHighlighted(const QString& strShown) const {
    if (!m_lstMulti.isEmpty()) return m_lstMulti.contains(strShown);   // 20261011 ZJH 多选着：只标多选的
    return !strShown.isEmpty() && strShown == m_strSelected;
}

void ToolFlowView::toggleMulti(const QString& strShown) {
    // 20261011 ZJH 第一次 Ctrl+点：先把单选的那个带进来（点一个、再 Ctrl+点别的 = 两个）
    if (m_lstMulti.isEmpty() && !m_strSelected.isEmpty() && m_strSelected != strShown && m_layout.mapCell.contains(m_strSelected)) m_lstMulti << m_strSelected;
    if (m_lstMulti.contains(strShown)) m_lstMulti.removeAll(strShown);
    else m_lstMulti << strShown;
    m_pCanvas->update();
}

bool ToolFlowView::shownNotExecuted(const QString& strShown) const {
    if (!isGroup(strShown)) return toolNotExecuted(strShown, m_mapBriefs, m_bHaveRun);
    for (const QString& m : membersOf(strShown)) {
        if (!toolNotExecuted(m, m_mapBriefs, m_bHaveRun)) return false;   // 20261011 ZJH 有一个跑了：不打斜纹
    }
    return true;
}

QStringList ToolFlowView::searchHits() const {
    const QString strQ = m_pFindEdit->text().trimmed();   // 20261011 ZJH 查询
    if (strQ.isEmpty()) return {};
    // 20261011 ZJH 按原流程找（收在群组里的成员也找得到），命中的成员换成它的群组框；群组名本身也算；按画着的顺序、去重
    ToolFlowLayout layAll;   // 20261011 ZJH toolFlowSearch 只按 lstOrder 走：原流程的全部节点
    for (const vision::FlowNode& n : m_flow.nodes) layAll.lstOrder << n.strName;
    QSet<QString> setHit;
    for (const QString& n : toolFlowSearch(layAll, m_flow, strQ, [](const QString& strType) { return trTool(ToolCatalog::info(strType).strDisplay); })) {
        setHit.insert(shownNameOf(n));
    }
    for (auto it = m_collapsed.mapGroupMembers.cbegin(); it != m_collapsed.mapGroupMembers.cend(); ++it) {
        if (it.key().contains(strQ, Qt::CaseInsensitive)) setHit.insert(it.key());
    }
    QStringList lst;
    for (const QString& n : m_layout.lstOrder) {
        if (setHit.contains(n)) lst << n;
    }
    return lst;
}

bool ToolFlowView::doubleClickNode(const QString& strNode) {
    if (!clickNode(strNode)) return false;   // 20261011 ZJH 同鼠标：第一下按下先选中
    emit nodeDoubleClicked(strNode);         // 20261011 ZJH 再双击
    return true;
}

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

bool ToolFlowView::search(const QString& strQuery) {
    openFindBar(true);
    m_pFindEdit->setText(strQuery);   // 20261011 ZJH textChanged → runSearch
    runSearch();                      // 20261011 ZJH 同词再搜一次也要重算（setText 同值不发信号）
    return !m_lstHits.isEmpty();
}

bool ToolFlowView::searchStep(int nDelta) {
    if (m_lstHits.isEmpty()) return false;   // 20261011 ZJH 没命中
    const int nCount = static_cast<int>(m_lstHits.size());
    m_nHit = ((m_nHit + nDelta) % nCount + nCount) % nCount;   // 20261011 ZJH 循环
    selectHit();
    return true;
}

QString ToolFlowView::searchCountText() const { return m_pFindCount->text(); }

void ToolFlowView::setZoom(double dZoom) {
    const int nPct = std::clamp(static_cast<int>(std::lround(dZoom * 100.0)), kZoomMin, kZoomMax);   // 20261011 ZJH 钳到 50%–200%
    m_pZoomSlider->setValue(nPct);   // 20261011 ZJH valueChanged → applyZoom（同值不发：这里补一次）
    m_dZoom = nPct / 100.0;
    applyZoom();
}

void ToolFlowView::resetZoom() { setZoom(1.0); }

void ToolFlowView::relayout() {
    m_collapsed = collapseGroups(m_flow, m_pRegistry);                       // 20261011 ZJH Q2d-T10：群组收成一个点
    m_layout = toolFlowLayout(m_collapsed.flow);                             // 20261011 ZJH 排布
    m_vecEdges = routeToolFlow(m_collapsed.flow, m_pRegistry, m_layout, m_metrics, &m_collapsed.mapKind);   // 20261011 ZJH 连线
    m_rcBounds = toolFlowBounds(m_layout, m_vecEdges, m_metrics);            // 20261011 ZJH 外接矩形
    // 20261011 ZJH Q2d-T10：选中与多选换成收起后的名字（成员 → 群组）；不在画面里的去掉，剩不到两个就不算多选
    m_strSelected = shownNameOf(m_strSelected);
    QStringList lstMulti;
    for (const QString& n : m_lstMulti) {
        const QString strShown = shownNameOf(n);
        if (m_layout.mapCell.contains(strShown) && !lstMulti.contains(strShown)) lstMulti << strShown;
    }
    m_lstMulti = lstMulti.size() >= 2 ? lstMulti : QStringList();
    applyZoom();
}

void ToolFlowView::applyZoom() {
    m_pZoomLabel->setText(QStringLiteral("%1%").arg(std::lround(m_dZoom * 100.0)));   // i18n: skip（读数）
    // 20261011 ZJH 画布尺寸 = 外接矩形 × 缩放（空流程给一个能写提示的大小）
    const QSize sz = m_layout.bValid ? QSize(static_cast<int>(std::ceil(m_rcBounds.width() * m_dZoom)), static_cast<int>(std::ceil(m_rcBounds.height() * m_dZoom)))
                                     : QSize(260, 140);
    m_pCanvas->resize(sz);
    m_pCanvas->update();
}

void ToolFlowView::openFindBar(bool bOpen) {
    m_pFindBar->setVisible(bOpen);
    if (bOpen) {
        m_pFindEdit->setFocus(Qt::OtherFocusReason);
    } else {
        m_lstHits.clear();
        m_nHit = -1;
    }
}

void ToolFlowView::runSearch() {
    // 20261011 ZJH 按排布顺序找（类型显示名按界面语言；Q2d-T10：成员命中算它的群组）
    m_lstHits = searchHits();
    m_nHit = m_lstHits.isEmpty() ? -1 : 0;
    if (m_nHit >= 0) {
        selectHit();
    } else {
        m_pFindCount->setText(QStringLiteral("0/0"));   // i18n: skip（计数）
    }
}

void ToolFlowView::refreshHits() {
    // 20261011 ZJH 当前命中的名字（没有就用选中的）：重算之后按名字找回它的下标
    const QString strCur = (m_nHit >= 0 && m_nHit < m_lstHits.size()) ? m_lstHits.at(m_nHit) : m_strSelected;
    m_lstHits = searchHits();   // 20261011 ZJH Q2d-T10：成员命中算它的群组
    m_nHit = static_cast<int>(m_lstHits.indexOf(strCur));
    m_pFindCount->setText(m_nHit >= 0 ? QStringLiteral("%1/%2").arg(m_nHit + 1).arg(m_lstHits.size())          // i18n: skip（计数）
                                      : QStringLiteral("0/%1").arg(m_lstHits.size()));                         // i18n: skip（计数）
}

void ToolFlowView::selectHit() {
    if (m_nHit < 0 || m_nHit >= m_lstHits.size()) return;
    m_pFindCount->setText(QStringLiteral("%1/%2").arg(m_nHit + 1).arg(m_lstHits.size()));   // i18n: skip（计数）
    const QString strNode = m_lstHits.at(m_nHit);
    m_strSelected = strNode;
    m_pCanvas->update();
    ensureVisible(strNode);
    emit nodeClicked(strNode);   // 20261011 ZJH 搜到的就是选中的（属性面板与工作区跟上）
}

void ToolFlowView::ensureVisible(const QString& strNode) {
    const QRectF rc = toolBoxRect(m_layout, strNode, m_metrics);
    if (rc.isEmpty()) return;
    const QPointF ptC = (rc.center() - m_rcBounds.topLeft()) * m_dZoom;   // 20261011 ZJH 画布坐标
    m_pScroll->ensureVisible(static_cast<int>(ptC.x()), static_cast<int>(ptC.y()), static_cast<int>(rc.width() * m_dZoom / 2.0 + 8.0),
                             static_cast<int>(rc.height() * m_dZoom / 2.0 + 8.0));
}

QString ToolFlowView::nodeAt(const QPointF& ptWidget) const {
    if (!m_layout.bValid || m_dZoom <= 0.0) return QString();
    const QPointF ptScene = ptWidget / m_dZoom + m_rcBounds.topLeft();   // 20261011 ZJH 画布坐标 → 场景坐标
    for (const QString& n : m_layout.lstOrder) {
        if (toolBoxRect(m_layout, n, m_metrics).contains(ptScene)) return n;
    }
    return QString();
}

void ToolFlowView::setIncomingTriggers(const QVector<QPair<QString, QString>>& vecFrom) {
    m_vecIncoming = vecFrom;   // 20261011 ZJH 记下来源（点链接按下标取）
    QStringList lstLinks;      // 20261011 ZJH 每个来源一个链接，href = 下标
    for (int i = 0; i < vecFrom.size(); ++i) {
        const QString strWho = tr("「%1」的「%2」").arg(vecFrom.at(i).first.toHtmlEscaped(), vecFrom.at(i).second.toHtmlEscaped());
        lstLinks << QStringLiteral("<a href=\"%1\">%2</a>").arg(i).arg(strWho);   // i18n: skip（链接标记）
    }
    m_pIncoming->setText(lstLinks.isEmpty() ? QString() : tr("由 %1 触发").arg(lstLinks.join(tr("、"))));
    m_pIncoming->setVisible(!lstLinks.isEmpty());   // 20261011 ZJH 没有来源：整行藏起来
}

QString ToolFlowView::incomingTriggerText() const {
    QStringList lst;   // 20261011 ZJH 纯文字（不带链接标记）
    for (const auto& pr : m_vecIncoming) lst << tr("「%1」的「%2」").arg(pr.first, pr.second);
    return lst.isEmpty() ? QString() : tr("由 %1 触发").arg(lst.join(tr("、")));
}

bool ToolFlowView::activateIncomingTrigger(int nIndex) {
    if (nIndex < 0 || nIndex >= m_vecIncoming.size()) return false;   // 20261011 ZJH 越界：不发
    // 20261011 ZJH 先拷一份再发：接收方会换工位、重算来源（setIncomingTriggers 换掉 m_vecIncoming），发引用就悬空了
    const QPair<QString, QString> pr = m_vecIncoming.at(nIndex);
    emit incomingTriggerActivated(pr.first, pr.second);
    return true;
}

int ToolFlowView::edgeKindOf(const QString& strFrom, const QString& strTo) const {
    for (const RoutedEdge& e : m_vecEdges) {
        if (e.strFrom == strFrom && e.strTo == strTo) return static_cast<int>(e.eKind);   // 20261011 ZJH 找到：它的种类
    }
    return -1;   // 20261011 ZJH 没画这条线
}

void ToolFlowView::showContextMenu(const QString& strNode, const QPoint& ptGlobal) {
    QMenu menu(this);
    // 20261011 ZJH Q2d-T10：多选着（右键点在多选里或空白处）：最上面「组合」，不能组就灰掉、悬停说原因
    if (m_lstMulti.size() >= 2 && (strNode.isEmpty() || m_lstMulti.contains(strNode))) {
        const QString strWhy = groupRefusal();   // 20261011 ZJH 空 = 能组
        QAction* pGroup = menu.addAction(tr("组合"), this, [this] { groupSelection(); });
        pGroup->setShortcut(keys::group());
        pGroup->setEnabled(strWhy.isEmpty());
        if (!strWhy.isEmpty()) {
            pGroup->setToolTip(strWhy);
            menu.setToolTipsVisible(true);
        }
        // 20261011 ZJH Q2d 评审 B-I3：多选着：删的是选中的全部（一步撤回）；改名、停用、上下移只对一个工具有意义，这里不给
        const QStringList lstSel = m_lstMulti;   // 20261011 ZJH 拷一份
        QAction* pDelMany = menu.addAction(tr("删除选中的 %1 个").arg(lstSel.size()), this, [this, lstSel] { emit deleteManyRequested(lstSel); });
        pDelMany->setShortcut(keys::remove());
        menu.exec(ptGlobal);
        return;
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
        for (const QString& m : membersOf(strNode)) {
            if (strLock.isEmpty()) strLock = lockOf(m);
        }
        menu.addSeparator();
        menu.addAction(tr("取消组合"), this, [this, strNode] { emit ungroupRequested(strNode); })->setShortcut(keys::ungroup());
        menu.addAction(tr("重命名"), this, [this, strNode] { emit renameRequested(strNode); })->setShortcut(keys::rename());
        QAction* pDelGroup = menu.addAction(tr("删除群组"), this, [this, strNode] { emit deleteRequested(strNode); });
        pDelGroup->setShortcut(keys::remove());
        pDelGroup->setEnabled(strLock.isEmpty());
        if (!strLock.isEmpty()) {
            pDelGroup->setToolTip(strLock);
            menu.setToolTipsVisible(true);
        }
        menu.exec(ptGlobal);
        return;
    }
    if (!strNode.isEmpty()) {
        const vision::FlowNode* pNode = m_flow.node(strNode);
        const bool bLocked = !lockOf(strNode).isEmpty();   // 20261011 ZJH 锁着：结构动作灰掉（参数照改）
        // 20261011 ZJH Q2d 评审 B-I1：它在一个收不起来的群组里（别处的编辑让组外工具夹到了成员中间）——给出拆掉它的出口
        if (const QString strBroken = m_collapsed.mapBrokenMember.value(strNode); !strBroken.isEmpty()) {
            menu.addSeparator();
            menu.addAction(tr("取消组合「%1」（有组外工具夹在成员中间，收不起来）").arg(strBroken), this, [this, strBroken] { emit ungroupRequested(strBroken); })
                ->setShortcut(keys::ungroup());
        }
        menu.addSeparator();
        QAction* pRename = menu.addAction(tr("重命名"), this, [this, strNode] { emit renameRequested(strNode); });
        pRename->setShortcut(keys::rename());
        pRename->setEnabled(!bLocked);
        QAction* pDel = menu.addAction(tr("删除"), this, [this, strNode] { emit deleteRequested(strNode); });
        pDel->setShortcut(keys::remove());
        pDel->setEnabled(!bLocked);
        const bool bEnabled = pNode ? pNode->bEnabled : true;
        QAction* pEn = menu.addAction(bEnabled ? tr("停用") : tr("启用"), this, [this, strNode, bEnabled] { emit enableRequested(strNode, !bEnabled); });
        pEn->setEnabled(!bLocked);
        menu.addSeparator();
        menu.addAction(tr("上移"), this, [this, strNode] { emit moveRequested(strNode, true); })->setEnabled(!bLocked);
        menu.addAction(tr("下移"), this, [this, strNode] { emit moveRequested(strNode, false); })->setEnabled(!bLocked);
        menu.addSeparator();
        menu.addAction(tr("运行到此"), this, [this, strNode] { emit runToRequested(strNode); })->setShortcut(keys::runTo());
        menu.addAction(tr("只跑这一个"), this, [this, strNode] { emit runOnlyRequested(strNode); })->setShortcut(keys::runOnly());
        if (bLocked) menu.setToolTip(lockOf(strNode));
    }
    menu.exec(ptGlobal);
}

}  // namespace quartz::ui
