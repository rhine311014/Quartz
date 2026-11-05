// 20261012 ZJH Q8 机台示意视图（见 AsmMachineView.h）
#include "AsmMachineView.h"
#include "Theme.h"   // 主题令牌：底色、线色、类别色

#include <QApplication>    // 20261012 ZJH Q8 评审 B 次要 1：startDragDistance（拖过起拖距离才平移）
#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;   // 20261012 ZJH 度 → 弧度
constexpr double kArrowPx = 30.0;        // 20261012 ZJH 轴向箭头长（像素）
constexpr double kMarkRingPx = 6.0;      // 20261012 ZJH 目标 Mark 环半径（像素）
constexpr double kMarkDotPx = 3.5;       // 20261012 ZJH 对象 Mark 点半径（像素）
constexpr double kMarkTickPx = 16.0;     // 20261012 ZJH Mark 角度短线长（像素）
constexpr double kScaleBarPx = 100.0;    // 20261012 ZJH 刻度尺的目标长度（像素）
constexpr double kDedupPx = 0.5;         // 20261012 ZJH Q8 评审 B 次要 5：外形相邻点不到半像素就不画（画了也看不出）
constexpr double kLegendRoomFactor = 2.0;   // 20261012 ZJH Q8 评审 B 次要 9：视图宽到图例条的 2 倍才把图例那一条让出来（英文图例更宽）

// 20261012 ZJH 半透明的同色（填充用）
QColor faded(const QColor& c, int nAlpha) {
    QColor colOut = c;          // 20261012 ZJH 同色
    colOut.setAlpha(nAlpha);    // 20261012 ZJH 换透明度
    return colOut;              // 20261012 ZJH 交回
}

// 20261012 ZJH 从 ptFrom 往 ptTo 画箭头（线 + 两片箭头）
void drawArrow(QPainter& p, const QPointF& ptFrom, const QPointF& ptTo) {
    p.drawLine(ptFrom, ptTo);  // 20261031 ZJH 箭杆
    const double dAng = std::atan2(ptTo.y() - ptFrom.y(), ptTo.x() - ptFrom.x());   // 20261012 ZJH 箭杆方向
    const double dHead = 7.0;                                                       // 20261012 ZJH 箭头长
    // 20261031 ZJH 两片箭头：箭杆方向左右各偏约 26 度
    for (double dSide : {-0.45, 0.45}) {
        const QPointF pt(ptTo.x() - dHead * std::cos(dAng + dSide), ptTo.y() - dHead * std::sin(dAng + dSide));   // 20261012 ZJH 箭头一片的端点
        p.drawLine(ptTo, pt);  // 20261031 ZJH 画一片箭头
    }
}

// 20261012 ZJH 图例里一类的小样（rc 是样子的格子）
void drawSwatch(QPainter& p, AsmMachineItem eItem, const QRectF& rc, const ThemeTokens& t) {
    const QPointF c = rc.center();   // 20261012 ZJH 格子中心
    p.setBrush(Qt::NoBrush);         // 20261031 ZJH 先清掉填充，各类按需再设
    // 20261031 ZJH 按类画小样
    switch (eItem) {
    case AsmMachineItem::Fov:   // 20261012 ZJH 视野：实线框 + 浅填充
        p.setPen(QPen(t.colorNodeAcquire, 1.4));  // 20261031 ZJH 采集类的节点色实线
        p.setBrush(faded(t.colorNodeAcquire, 40));  // 20261031 ZJH 同色浅填充
        p.drawRect(rc.adjusted(1, 2, -1, -2));      // 20261031 ZJH 格子里缩一圈的小框
        break;
    case AsmMachineItem::FovTarget:   // 20261012 ZJH 目标那份视野：虚线框
        p.setPen(QPen(t.colorNodeAcquire, 1.4, Qt::DashLine));  // 20261031 ZJH 采集类的节点色虚线
        p.drawRect(rc.adjusted(1, 2, -1, -2));                  // 20261031 ZJH 只画框不填充
        break;
    case AsmMachineItem::TargetMark:   // 20261012 ZJH 目标 Mark：环
        p.setPen(QPen(t.colorNodeLocate, 2.0));                 // 20261031 ZJH 定位类的节点色粗线
        p.drawEllipse(c, 4.5, 4.5);    // 20261031 ZJH 小环
        break;
    case AsmMachineItem::ObjectMark:   // 20261012 ZJH 对象 Mark：实心点
        p.setPen(Qt::NoPen);           // 20261031 ZJH 实心点不要描边
        p.setBrush(t.colorNodeMeasure);  // 20261031 ZJH 测量类的节点色填充
        p.drawEllipse(c, 3.5, 3.5);      // 20261031 ZJH 小实心点
        break;
    case AsmMachineItem::Baseline:   // 20261012 ZJH 基线：横线
        p.setPen(QPen(t.colorNodeLocate, 1.2));  // 20261031 ZJH 定位类的节点色细线
        p.drawLine(QPointF(rc.left() + 1, c.y()), QPointF(rc.right() - 1, c.y()));  // 20261031 ZJH 横贯格子的一条线
        break;
    case AsmMachineItem::RotCenter:   // 20261012 ZJH 旋转中心：圈加十字
        p.setPen(QPen(t.colorText, 1.4));  // 20261031 ZJH 正文色
        p.drawEllipse(c, 4.5, 4.5);        // 20261031 ZJH 小圈
        p.drawLine(QPointF(c.x() - 6, c.y()), QPointF(c.x() + 6, c.y()));  // 20261031 ZJH 十字横线
        p.drawLine(QPointF(c.x(), c.y() - 6), QPointF(c.x(), c.y() + 6));  // 20261031 ZJH 十字竖线
        break;
    case AsmMachineItem::StageAxis:   // 20261012 ZJH 运控平台的轴：箭头
        p.setPen(QPen(t.colorNodeOther, 1.4));  // 20261031 ZJH 其他类的节点色
        drawArrow(p, QPointF(rc.left() + 1, c.y()), QPointF(rc.right() - 1, c.y()));  // 20261031 ZJH 从左往右的箭头
        break;
    case AsmMachineItem::Robot:   // 20261012 ZJH 机械手范围：虚线圆 + 浅填充
        p.setPen(QPen(t.colorWarnText, 1.2, Qt::DashLine));  // 20261031 ZJH 警告色虚线
        p.setBrush(faded(t.colorWarnText, 40));              // 20261031 ZJH 同色浅填充
        p.drawEllipse(c, 6.0, 6.0);  // 20261031 ZJH 小圆
        break;
    case AsmMachineItem::Outline:   // 20261012 ZJH 工件外形：折线
        p.setPen(QPen(t.colorText, 1.0));  // 20261031 ZJH 正文色细线
        // 20261031 ZJH 一条三点的人字折线
        p.drawPolyline(QPolygonF({QPointF(rc.left() + 1, rc.bottom() - 2), QPointF(c.x(), rc.top() + 2), QPointF(rc.right() - 1, rc.bottom() - 2)}));
        break;
    }
}

}  // namespace

// 20261031 ZJH 构造：开鼠标跟踪、点击拿焦点、换主题重画
AsmMachineView::AsmMachineView(QWidget* pParent) : QWidget(pParent) {
    setMouseTracking(true);                    // 20261012 ZJH 悬停坐标：不按键也要收移动
    setFocusPolicy(Qt::ClickFocus);            // 20261012 ZJH 点一下拿焦点（滚轮缩放）
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261012 ZJH 换主题重画
}

// 20261031 ZJH 换示意：没变就不动，变了作废两份缓存并重画
void AsmMachineView::setScene(const assembly::AsmMachineScene& scene) {
    if (m_scene == scene) return;   // 20261012 ZJH 没变：不重画（Q8 评审 B 次要 3：逐项比较由编译器生成，不漏字段）
    m_scene = scene;                // 20261012 ZJH 换上
    m_bOutlineDirty = true;         // 20261012 ZJH 工件外形的屏幕点重算
    m_bFitDirty = true;             // 20261012 ZJH 适配视口重算（包围盒、图例都可能变）
    update();                       // 20261031 ZJH 重画
}

// 20261031 ZJH 回到适配：清掉「动过」，下一帧按适配视口画
void AsmMachineView::fitAll() {
    m_bUserMoved = false;   // 20261012 ZJH 回到「跟着示意适配」
    update();               // 20261031 ZJH 重画
}

// 20261031 ZJH 左上图例占的地方：按最宽那行文字与行数量
QRectF AsmMachineView::legendRect() const {
    const QFont fontSmall = Theme::fontFor(Theme::instance().tokens(), FontRole::Caption);   // 20261012 ZJH 与 paintEvent 同一号字（20261028 ZJH P3-a：原来正文 −1 磅，改报角色「辅助」9 pt）
    const QFontMetricsF fm(fontSmall);  // 20261031 ZJH 量字宽用的度量
    const QVector<AsmMachineLegendRow> vecRows = asmMachineLegend(m_scene);   // 20261012 ZJH 图例行
    double dW = 0.0;   // 20261012 ZJH 最宽那行
    for (const AsmMachineLegendRow& r : vecRows) dW = std::max(dW, fm.horizontalAdvance(r.strText));  // 20261031 ZJH 找最宽的一行
    const double dRowH = std::max(16.0, fm.height() + 2.0);   // 20261012 ZJH 行高
    return QRectF(8.0, 8.0, dW + 40.0, vecRows.size() * dRowH + 8.0);   // 20261012 ZJH 交回
}

// 20261031 ZJH 适配用的画区：视图够宽时把图例那一条让出来
QRectF AsmMachineView::fitArea() const {
    const QRectF rcLegend = legendRect();          // 20261012 ZJH 图例
    const double dSide = rcLegend.right() + 4.0;   // 20261012 ZJH 让出的宽度
    if (width() < kLegendRoomFactor * dSide) return QRectF(rect());   // 20261012 ZJH 太窄：不让（图例压着画）
    return QRectF(dSide, 0.0, width() - dSide, height());             // 20261012 ZJH 让出左边一条
}

// 20261031 ZJH 适配视口（有缓存）
AsmMachineViewport AsmMachineView::fitViewport() const {
    // 20261012 ZJH 包围盒要扫全部点：只在示意 / 尺寸 / 字体 / 语言变了时算（尺寸直接比：没上屏的控件 resize 事件要到显示时才来）
    if (m_bFitDirty || size() != m_szFit) {
        m_vpFit = asmMachineFitScene(m_scene, fitArea());  // 20261031 ZJH 重算适配视口
        m_szFit = size();      // 20261012 ZJH 记下算时的尺寸
        m_bFitDirty = false;   // 20261031 ZJH 缓存有效了
    }
    return m_vpFit;   // 20261012 ZJH 交回
}

// 20261031 ZJH 适配倍数（缩放上下限按它算）
double AsmMachineView::fitScale() const {
    return fitViewport().dScale;   // 20261012 ZJH 按当前画区的适配倍数
}

// 20261031 ZJH 当前视口：动过用手上的，没动过按适配
AsmMachineViewport AsmMachineView::viewport() const {
    return m_bUserMoved ? m_vp : fitViewport();   // 20261012 ZJH 没动过：适配
}

// 20261031 ZJH 工件外形最近一帧真画的点数（去重之后）
int AsmMachineView::outlinePointsDrawn() const {
    int n = 0;   // 20261012 ZJH 点数
    for (const QPolygonF& poly : m_vecOutlinePx) n += static_cast<int>(poly.size());  // 20261031 ZJH 各条折线的点数相加
    return n;    // 20261012 ZJH 交回
}

// 20261031 ZJH 以屏幕点为不动点缩放，倍数夹在适配倍数的上下限里
void AsmMachineView::zoomAt(const QPointF& ptPx, double dFactor) {
    const double dFit = fitScale();                       // 20261012 ZJH 上下限按适配倍数算
    const AsmMachineViewport vpNow = viewport();          // 20261012 ZJH 此刻的视口
    // 20261012 ZJH Q8 评审 B 次要 6：示意变大 / 变小之后此刻的倍数可能已在新范围外——不逼着跳回，只是不再往外走
    const double dMin = std::min(dFit / kAsmMachineZoomOutMax, vpNow.dScale);
    const double dMax = std::max(dFit * kAsmMachineZoomInMax, vpNow.dScale);  // 20261031 ZJH 放大上限（此刻已超过就以此刻为限）
    m_vp = asmMachineZoom(vpNow, ptPx, dFactor, dMin, dMax);                  // 20261031 ZJH 算出新视口
    m_bUserMoved = true;   // 20261012 ZJH 动过了：换示意不再自动适配
    update();              // 20261031 ZJH 重画
}

// 20261031 ZJH 平移屏幕像素，记成用户动过
void AsmMachineView::panBy(const QPointF& ptDelta) {
    m_vp = asmMachinePan(viewport(), ptDelta);   // 20261012 ZJH 平移
    m_bUserMoved = true;                         // 20261012 ZJH 动过了
    update();  // 20261031 ZJH 重画
}

// 20261031 ZJH 字体 / 语言变了：作废适配视口缓存
void AsmMachineView::changeEvent(QEvent* pEvent) {
    // 20261012 ZJH 字体 / 语言变了：图例宽度变，适配让出的那一条跟着变
    if (pEvent->type() == QEvent::FontChange || pEvent->type() == QEvent::LanguageChange) m_bFitDirty = true;
    QWidget::changeEvent(pEvent);  // 20261031 ZJH 其余交给基类
}

// 20261031 ZJH 滚轮：以光标为中心缩放
void AsmMachineView::wheelEvent(QWheelEvent* pEvent) {
    const double dSteps = pEvent->angleDelta().y() / 120.0;   // 20261012 ZJH 滚了几格（触控板可能是小数）
    if (dSteps != 0.0) zoomAt(pEvent->position(), std::pow(1.25, dSteps));   // 20261012 ZJH 每格 1.25 倍，以光标为中心
    pEvent->accept();  // 20261031 ZJH 吃掉滚轮，不往外传
}

// 20261031 ZJH 左键按下：只记起点，拖过起拖距离才平移
void AsmMachineView::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) {  // 20261031 ZJH 不是左键
        QWidget::mousePressEvent(pEvent);   // 20261012 ZJH 别的键照旧
        return;                        // 20261031 ZJH 交给基类就结束
    }
    m_bPressed = true;                 // 20261012 ZJH 按着（拖过起拖距离才开始平移：单击拿焦点时手抖不算拖）
    m_ptPress = pEvent->position();    // 20261031 ZJH 按下的点
    m_ptLast = m_ptPress;              // 20261031 ZJH 平移从按下点算起
    pEvent->accept();                  // 20261031 ZJH 吃掉
}

// 20261031 ZJH 鼠标移动：按着拖过距离就平移，同时更新悬停坐标
void AsmMachineView::mouseMoveEvent(QMouseEvent* pEvent) {
    const QPointF pt = pEvent->position();   // 20261012 ZJH 此刻的点
    // 20261012 ZJH 按着且拖过起拖距离：开始平移（从按下那点算起，前面那一截不丢）
    if (m_bPressed && !m_bDragging && (pt - m_ptPress).manhattanLength() >= QApplication::startDragDistance()) {
        m_bDragging = true;                  // 20261031 ZJH 进入平移
        setCursor(Qt::ClosedHandCursor);     // 20261031 ZJH 抓手光标
    }
    // 20261031 ZJH 平移中：按这一下的位移平移
    if (m_bDragging) {
        panBy(pt - m_ptLast);   // 20261012 ZJH 平移
        m_ptLast = pt;          // 20261031 ZJH 记下这一点
    }
    m_strHover = asmMachineHoverText(asmMachineFromScreen(viewport(), pt));   // 20261012 ZJH 悬停坐标（适配视口有缓存，不扫点）
    if (m_fnHover) m_fnHover(m_strHover);   // 20261012 ZJH 宿主显示：视图不重画
    else update();                          // 20261012 ZJH 视图自己画在左下
    pEvent->accept();                       // 20261031 ZJH 吃掉
}

// 20261031 ZJH 松开左键：结束按住与平移
void AsmMachineView::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) {  // 20261031 ZJH 不是左键
        QWidget::mouseReleaseEvent(pEvent);   // 20261012 ZJH 别的键照旧
        return;            // 20261031 ZJH 交给基类就结束
    }
    m_bPressed = false;    // 20261012 ZJH 松开
    m_bDragging = false;   // 20261012 ZJH 拖完
    unsetCursor();         // 20261031 ZJH 光标复原
    pEvent->accept();      // 20261031 ZJH 吃掉
}

// 20261031 ZJH 双击左键：回到适配
void AsmMachineView::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton) {     // 20261031 ZJH 不是左键
        QWidget::mouseDoubleClickEvent(pEvent);   // 20261012 ZJH 别的键照旧
        return;  // 20261031 ZJH 交给基类就结束
    }
    // 20261012 ZJH Q8 评审 B 次要 1：双击回适配后不转调基类（基类会再调 mousePressEvent，第二下按住动一下就把适配作废），
    // 这一下按住也不算拖（要先拖过起拖距离）
    m_bPressed = true;
    m_bDragging = false;  // 20261031 ZJH 这一下还没拖
    m_ptPress = pEvent->position();  // 20261031 ZJH 记下按下的点
    m_ptLast = m_ptPress;            // 20261031 ZJH 平移从这一点算起
    fitAll();                        // 20261031 ZJH 回到适配
    pEvent->accept();                // 20261031 ZJH 吃掉
}

// 20261031 ZJH 鼠标离开：清掉悬停坐标
void AsmMachineView::leaveEvent(QEvent* pEvent) {
    m_strHover.clear();   // 20261012 ZJH 鼠标走了：不显示坐标
    if (m_fnHover) m_fnHover(m_strHover);  // 20261031 ZJH 宿主显示：交一个空串
    else update();        // 20261031 ZJH 视图自己画：重画抹掉
    QWidget::leaveEvent(pEvent);           // 20261031 ZJH 其余交给基类
}

// 20261031 ZJH 按视口重算工件外形的屏幕点，相邻不到半像素的点不留
void AsmMachineView::rebuildOutlinePx(const AsmMachineViewport& vp) {
    m_vecOutlinePx.clear();  // 20261031 ZJH 旧缓存丢掉
    m_vecOutlinePx.reserve(m_scene.vecOutline.size());  // 20261031 ZJH 按条数预留
    // 20261031 ZJH 逐条折线换算
    for (const QVector<align::Vec2>& vecLine : m_scene.vecOutline) {
        QPolygonF poly;   // 20261012 ZJH 这一条的屏幕点
        poly.reserve(vecLine.size());                   // 20261031 ZJH 按点数预留
        // 20261031 ZJH 逐点换算
        for (int k = 0; k < vecLine.size(); ++k) {
            const QPointF pt = asmMachineToScreen(vp, vecLine[k]);   // 20261012 ZJH 屏幕点
            const bool bLast = k + 1 == vecLine.size();              // 20261012 ZJH 每条的最后一点总留（闭合的折线不缺口）
            // 20261012 ZJH 与上一个留下的点不到半像素：不画（缩得很小时 20 万点挤成几百像素）
            if (!poly.isEmpty() && !bLast && std::abs(pt.x() - poly.last().x()) < kDedupPx && std::abs(pt.y() - poly.last().y()) < kDedupPx) continue;
            poly << pt;  // 20261031 ZJH 留下这一点
        }
        m_vecOutlinePx.push_back(poly);  // 20261031 ZJH 这一条收进缓存
    }
    m_vpOutlinePx = vp;         // 20261012 ZJH 记下缓存时的视口
    m_bOutlineDirty = false;    // 20261031 ZJH 缓存有效了
}

// 20261031 ZJH 画机台示意：从底到上逐层画，最后画图例、刻度尺与悬停坐标
void AsmMachineView::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);  // 20261031 ZJH 整幅重画，不看脏区
    QPainter p(this);  // 20261031 ZJH 画笔
    p.setRenderHint(QPainter::Antialiasing, true);       // 20261031 ZJH 线与圆抗锯齿
    const ThemeTokens& t = Theme::instance().tokens();   // 20261012 ZJH 主题
    const AsmMachineViewport vp = viewport();            // 20261012 ZJH 这一帧的视口
    auto toPx = [&vp](const align::Vec2& v) { return asmMachineToScreen(vp, v); };  // 20261031 ZJH 机台点换屏幕点的简写
    p.fillRect(rect(), t.colorCanvasBg);                 // 20261031 ZJH 画布底色
    const QFont fontSmall = Theme::fontFor(t, FontRole::Caption);   // 20261012 ZJH 标注用小一号的字（20261028 ZJH P3-a：原来正文 −1 磅，改报角色「辅助」9 pt）
    p.setFont(fontSmall);  // 20261031 ZJH 标注都用这号字
    // 20261012 ZJH 过原点的两条淡线（机台系的轴）
    const QPointF ptO = toPx(align::Vec2{});
    p.setPen(QPen(t.colorCanvasLine, 1.0));  // 20261031 ZJH 画布线色细线
    p.drawLine(QPointF(0, ptO.y()), QPointF(width(), ptO.y()));  // 20261031 ZJH 过原点的横线
    p.drawLine(QPointF(ptO.x(), 0), QPointF(ptO.x(), height()));  // 20261031 ZJH 过原点的竖线
    // 20261012 ZJH ① 机械手工作范围（最底层，圆环）
    if (m_scene.bRobot) {
        const QPointF ptC = toPx(m_scene.vRobot);   // 20261012 ZJH 基座
        QPainterPath path;                          // 20261012 ZJH 外圆减内圆
        path.addEllipse(ptC, m_scene.dRobotRMax * vp.dScale, m_scene.dRobotRMax * vp.dScale);  // 20261031 ZJH 外圆
        if (m_scene.dRobotRMin > 0.0) path.addEllipse(ptC, m_scene.dRobotRMin * vp.dScale, m_scene.dRobotRMin * vp.dScale);  // 20261031 ZJH 有内半径再加内圆（奇偶填充挖成环）
        path.setFillRule(Qt::OddEvenFill);          // 20261031 ZJH 奇偶填充：内圆里不填
        p.fillPath(path, faded(t.colorWarnText, 26));  // 20261031 ZJH 浅警告色填充
        p.setPen(QPen(t.colorWarnText, 1.2, Qt::DashLine));  // 20261031 ZJH 警告色虚线描边
        p.setBrush(Qt::NoBrush);                       // 20261031 ZJH 描边不再填充
        p.drawPath(path);  // 20261031 ZJH 描边
    }
    // 20261012 ZJH ② 工件外形（屏幕点按视口缓存、按像素去重）
    p.setPen(QPen(t.colorText, 1.0));
    p.setBrush(Qt::NoBrush);  // 20261031 ZJH 外形只画线
    // 20261031 ZJH 外形缓存作废或视口变了：重算屏幕点
    if (m_bOutlineDirty || vp.dScale != m_vpOutlinePx.dScale || vp.dOffX != m_vpOutlinePx.dOffX || vp.dOffY != m_vpOutlinePx.dOffY) {
        rebuildOutlinePx(vp);  // 20261031 ZJH 重算
    }
    for (const QPolygonF& poly : m_vecOutlinePx) p.drawPolyline(poly);  // 20261031 ZJH 逐条画折线
    // 20261012 ZJH ③ UVW 台面框
    if (m_scene.vecTable.size() == 4) {
        QPolygonF poly;   // 20261012 ZJH 四角
        for (const align::Vec2& v : m_scene.vecTable) poly << toPx(v);  // 20261031 ZJH 四角换成屏幕点
        p.setPen(QPen(t.colorBorder, 1.2, Qt::DashLine));               // 20261031 ZJH 边框色虚线
        p.drawPolygon(poly);  // 20261031 ZJH 画台面框
    }
    // 20261012 ZJH ④ 相机视野（对象 / 共用那份实线，目标另标那份虚线；没图幅只画基准点小方块）
    for (const assembly::AsmMachineFov& f : m_scene.vecFov) {
        const bool bTarget = f.eRole == assembly::AsmRole::Target;   // 20261012 ZJH 目标那份
        p.setPen(QPen(t.colorNodeAcquire, 1.4, bTarget ? Qt::DashLine : Qt::SolidLine));  // 20261031 ZJH 目标那份虚线，对象 / 共用那份实线
        // 20261031 ZJH 有图幅：画四角围成的视野框
        if (f.bHasSize) {
            QPolygonF poly;   // 20261012 ZJH 四角
            for (const align::Vec2& v : f.arrCorner) poly << toPx(v);                     // 20261031 ZJH 四角换成屏幕点
            p.setBrush(bTarget ? QBrush(Qt::NoBrush) : QBrush(faded(t.colorNodeAcquire, 30)));  // 20261031 ZJH 目标那份不填充，对象那份浅填充
            p.drawPolygon(poly);  // 20261031 ZJH 画视野框
            p.setBrush(Qt::NoBrush);  // 20261031 ZJH 之后不再填充
            p.setPen(t.colorNodeAcquire);        // 20261031 ZJH 写相机名用同色
            p.drawText(poly.at(0) + QPointF(4.0, bTarget ? 26.0 : 13.0), f.strCamera);   // 20261012 ZJH 相机名标在左上角（目标那份往下错一行）
        } else {                      // 20261031 ZJH 没图幅：只画基准点小方块
            const QPointF pt = toPx(f.vBench);   // 20261012 ZJH 基准点
            p.drawRect(QRectF(pt.x() - 5.0, pt.y() - 5.0, 10.0, 10.0));                  // 20261031 ZJH 基准点小方块
            p.setPen(t.colorNodeAcquire);        // 20261031 ZJH 写相机名用同色
            p.drawText(pt + QPointF(8.0, -6.0), f.strCamera);  // 20261031 ZJH 相机名标在小方块右上
        }
    }
    // 20261012 ZJH ⑤ 基线（目标色 / 对象色，中点标长度 mm）
    for (const assembly::AsmMachineBaseline& b : m_scene.vecBaselines) {
        const QColor col = b.eRole == assembly::AsmRole::Target ? t.colorNodeLocate : t.colorNodeMeasure;   // 20261012 ZJH 线色
        const QPointF ptA = toPx(b.vA);   // 20261012 ZJH 起点
        const QPointF ptB = toPx(b.vB);   // 20261012 ZJH 终点
        p.setPen(QPen(col, 1.2, b.eRole == assembly::AsmRole::Target ? Qt::SolidLine : Qt::DashDotLine));               // 20261031 ZJH 目标实线，对象点划线
        p.drawLine(ptA, ptB);             // 20261031 ZJH 画基线
        p.setPen(col);                    // 20261031 ZJH 写长度用同色
        const QPointF ptLabel = (ptA + ptB) / 2.0 + QPointF(4.0, b.eRole == assembly::AsmRole::Target ? -4.0 : 13.0);   // 20261012 ZJH 目标在上、对象在下
        p.drawText(ptLabel, QString::number(b.dLengthMm, 'f', 3));   // i18n: skip（数）
    }
    // 20261012 ZJH ⑥ Mark：目标画环、对象画实心点；角度短线；旁边标拍照位置名
    for (const assembly::AsmMachineMark& mk : m_scene.vecMarks) {
        const bool bTarget = mk.eRole == assembly::AsmRole::Target;           // 20261012 ZJH 目标 Mark
        const QColor col = bTarget ? t.colorNodeLocate : t.colorNodeMeasure;  // 20261012 ZJH 颜色
        const QPointF pt = toPx(mk.vPos);                                     // 20261012 ZJH 屏幕位置
        // 20261031 ZJH 目标 Mark 画环
        if (bTarget) {
            p.setPen(QPen(col, 2.0));  // 20261031 ZJH 粗线
            p.setBrush(Qt::NoBrush);   // 20261031 ZJH 不填充
            p.drawEllipse(pt, kMarkRingPx, kMarkRingPx);  // 20261031 ZJH 环
        } else {                       // 20261031 ZJH 对象 Mark 画实心点
            p.setPen(Qt::NoPen);       // 20261031 ZJH 不描边
            p.setBrush(col);           // 20261031 ZJH 同色填充
            p.drawEllipse(pt, kMarkDotPx, kMarkDotPx);  // 20261031 ZJH 实心点
        }
        p.setPen(QPen(col, 1.4));                  // 20261031 ZJH 角度短线用的笔
        p.setBrush(Qt::NoBrush);                   // 20261031 ZJH 不填充
        const double dRad = mk.dDeg * kDegToRad;   // 20261012 ZJH 平台口径：Y 向下时正角顺时针
        p.drawLine(pt, pt + QPointF(kMarkTickPx * std::cos(dRad), kMarkTickPx * std::sin(dRad)));  // 20261031 ZJH 从 Mark 往它的角度方向画一条短线
        p.drawText(pt + QPointF(8.0, bTarget ? -8.0 : 14.0), mk.strPosition);                      // 20261031 ZJH 旁边标拍照位置名（目标在上、对象在下）
    }
    // 20261012 ZJH ⑦ 运控平台的轴：直线轴画箭头（XYθ / θXY 从原点出发，UVW 从连接点出发）；角度轴在原点画转向弧
    p.setPen(QPen(t.colorNodeOther, 1.4));
    p.setBrush(Qt::NoBrush);              // 20261031 ZJH 轴只画线
    // 20261031 ZJH 逐根轴画
    for (const assembly::AsmMachineAxis& a : m_scene.vecAxes) {
        const QPointF pt = toPx(a.vAt);   // 20261012 ZJH 轴画在哪
        // 20261031 ZJH 角度轴：在轴的位置画一段带箭头的转向弧
        if (a.bAngle) {
            // 20261012 ZJH 半径 22 像素、跨 90° 的弧，箭头在正向那一端。屏幕 Y 向下：角 φ 增大 = 顺时针，所以正向顺时针从 −60° 走到 30°
            const double dR = 22.0;
            const double dFrom = (a.nSign > 0 ? -60.0 : 30.0) * kDegToRad;   // 20261012 ZJH 起点角
            const double dTo = (a.nSign > 0 ? 30.0 : -60.0) * kDegToRad;     // 20261012 ZJH 终点角（箭头）
            QPolygonF arc;   // 20261012 ZJH 折成 16 段
            for (int k = 0; k <= 16; ++k) {  // 20261031 ZJH 弧上 17 个点（16 段）
                const double dPhi = dFrom + (dTo - dFrom) * k / 16.0;   // 20261012 ZJH 这一点的角
                arc << pt + QPointF(dR * std::cos(dPhi), dR * std::sin(dPhi));  // 20261031 ZJH 弧上这一点
            }
            p.drawPolyline(arc);                    // 20261031 ZJH 画弧
            drawArrow(p, arc.at(15), arc.at(16));   // 20261012 ZJH 最后一段带箭头
            p.drawText(arc.at(16) + QPointF(6.0, 10.0), a.strName);                // 20261031 ZJH 轴名标在弧的末端旁边
        } else {  // 20261031 ZJH 直线轴：画箭头
            const QPointF ptTip = pt + QPointF(a.vDir.dX, a.vDir.dY) * kArrowPx;   // 20261012 ZJH 屏幕上的箭头（等比，方向不变）
            if (m_scene.eStage == align::StageKind::Uvw) p.drawRect(QRectF(pt.x() - 3.0, pt.y() - 3.0, 6.0, 6.0));   // 20261012 ZJH 连接点
            drawArrow(p, pt, ptTip);  // 20261031 ZJH 画箭头
            p.drawText(ptTip + QPointF(4.0, 4.0), a.strName);                      // 20261031 ZJH 轴名标在箭头尖旁边
        }
    }
    // 20261012 ZJH ⑧ 旋转中心：零位（原点）实线圈加十字；最近拍照时虚线圈
    p.setPen(QPen(t.colorText, 1.4));
    p.drawEllipse(ptO, 6.0, 6.0);  // 20261031 ZJH 零位圈
    p.drawLine(ptO - QPointF(9.0, 0.0), ptO + QPointF(9.0, 0.0));  // 20261031 ZJH 十字横线
    p.drawLine(ptO - QPointF(0.0, 9.0), ptO + QPointF(0.0, 9.0));  // 20261031 ZJH 十字竖线
    // 20261031 ZJH 有最近拍照时的旋转中心：虚线圈并连到零位
    if (m_scene.bHasRotNow) {
        const QPointF ptNow = toPx(m_scene.vRotNow);   // 20261012 ZJH 最近拍照时的旋转中心
        p.setPen(QPen(t.colorTextDim, 1.2, Qt::DashLine));         // 20261031 ZJH 次要色虚线
        p.drawEllipse(ptNow, 6.0, 6.0);                // 20261031 ZJH 虚线圈
        p.drawLine(ptO, ptNow);                        // 20261031 ZJH 从零位连过去
    }
    // 20261012 ZJH ⑨ 图例（左上）
    const QVector<AsmMachineLegendRow> vecRows = asmMachineLegend(m_scene);   // 20261012 ZJH 图例行
    const QFontMetricsF fm(fontSmall);  // 20261031 ZJH 量字用的度量
    const QRectF rcLegend = legendRect();                       // 20261012 ZJH 与适配让出的地方一致
    const double dLegendW = rcLegend.width() - 40.0;            // 20261012 ZJH 文字列宽
    const double dRowH = std::max(16.0, fm.height() + 2.0);     // 20261012 ZJH 行高
    p.setPen(QPen(t.colorBorder, 1.0));  // 20261031 ZJH 边框色细线
    p.setBrush(faded(t.colorPanel, 220));                       // 20261031 ZJH 面板色半透明底，压在示意上也看得清
    p.drawRect(rcLegend);                // 20261031 ZJH 图例底框
    // 20261031 ZJH 逐行画小样与文字
    for (int i = 0; i < vecRows.size(); ++i) {
        const QRectF rcSw(rcLegend.left() + 6.0, rcLegend.top() + 4.0 + i * dRowH, 22.0, dRowH);   // 20261012 ZJH 小样格子
        drawSwatch(p, vecRows[i].eItem, rcSw, t);  // 20261031 ZJH 小样
        p.setPen(t.colorText);                     // 20261031 ZJH 文字用正文色
        p.setBrush(Qt::NoBrush);                   // 20261031 ZJH 文字不填充
        // 20261031 ZJH 文字写在小样右边
        p.drawText(QRectF(rcSw.right() + 6.0, rcSw.top(), dLegendW + 4.0, dRowH), Qt::AlignLeft | Qt::AlignVCenter, vecRows[i].strText);
    }
    // 20261012 ZJH ⑩ 刻度尺（右下）
    const double dBarMm = asmMachineScaleBarMm(vp.dScale, kScaleBarPx);   // 20261012 ZJH 好读的长度
    // 20261031 ZJH 挑得出长度才画刻度尺
    if (dBarMm > 0.0) {
        const double dBarPx = dBarMm * vp.dScale;   // 20261012 ZJH 屏幕上的长度
        const QPointF ptR(width() - 12.0, height() - 14.0);               // 20261031 ZJH 右端点（离右下角留边）
        const QPointF ptL = ptR - QPointF(dBarPx, 0.0);                   // 20261031 ZJH 左端点
        p.setPen(QPen(t.colorText, 1.6));           // 20261031 ZJH 正文色粗线
        p.drawLine(ptL, ptR);                       // 20261031 ZJH 尺身
        p.drawLine(ptL, ptL - QPointF(0.0, 5.0));   // 20261031 ZJH 左端短竖
        p.drawLine(ptR, ptR - QPointF(0.0, 5.0));                // 20261031 ZJH 右端短竖
        const QString strBar = asmMachineScaleBarText(dBarMm);   // 20261012 ZJH 字
        p.drawText(QPointF(ptR.x() - fm.horizontalAdvance(strBar), ptR.y() - 8.0), strBar);  // 20261031 ZJH 长度文字右对齐在尺身上方
    }
    // 20261012 ZJH ⑪ 悬停坐标（左下；交给宿主显示时不画）
    if (!m_fnHover && !m_strHover.isEmpty()) {
        p.setPen(t.colorTextDim);  // 20261031 ZJH 次要色
        p.drawText(QPointF(10.0, height() - 10.0), m_strHover);  // 20261031 ZJH 写在左下角
    }
}

}  // namespace quartz::ui
