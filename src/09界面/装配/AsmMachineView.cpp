// 20261012 ZJH Q8 机台示意视图（见 AsmMachineView.h）
#include "AsmMachineView.h"
#include "Theme.h"   // 主题令牌：底色、线色、类别色

#include <QFontMetricsF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QWheelEvent>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kDegToRad = 3.14159265358979323846 / 180.0;   // 20261012 ZJH 度 → 弧度
constexpr double kArrowPx = 30.0;      // 20261012 ZJH 轴向箭头长（像素）
constexpr double kMarkRingPx = 6.0;    // 20261012 ZJH 目标 Mark 环半径（像素）
constexpr double kMarkDotPx = 3.5;     // 20261012 ZJH 对象 Mark 点半径（像素）
constexpr double kMarkTickPx = 16.0;   // 20261012 ZJH Mark 角度短线长（像素）
constexpr double kScaleBarPx = 100.0;  // 20261012 ZJH 刻度尺的目标长度（像素）

// 20261012 ZJH 半透明的同色（填充用）
QColor faded(const QColor& c, int nAlpha) {
    QColor out = c;
    out.setAlpha(nAlpha);
    return out;
}

// 20261012 ZJH 两点逐分量相同
bool sameVec(const align::Vec2& a, const align::Vec2& b) { return a.dX == b.dX && a.dY == b.dY; }

// 20261012 ZJH 两份示意逐项相同（画出来的东西一样就不重画）
bool sameScene(const assembly::AsmMachineScene& a, const assembly::AsmMachineScene& b) {
    if (a.vecFov.size() != b.vecFov.size() || a.vecMarks.size() != b.vecMarks.size() || a.vecBaselines.size() != b.vecBaselines.size()
        || a.vecAxes.size() != b.vecAxes.size() || a.vecTable.size() != b.vecTable.size() || a.vecOutline.size() != b.vecOutline.size()) {
        return false;   // 20261012 ZJH 个数就不同
    }
    for (int i = 0; i < a.vecFov.size(); ++i) {
        const assembly::AsmMachineFov& f = a.vecFov[i];
        const assembly::AsmMachineFov& g = b.vecFov[i];
        if (f.strCamera != g.strCamera || f.eRole != g.eRole || f.bHasSize != g.bHasSize || !sameVec(f.vCenter, g.vCenter) || !sameVec(f.vBench, g.vBench)
            || f.lstPositions != g.lstPositions) {
            return false;
        }
        for (std::size_t k = 0; k < 4; ++k) {
            if (!sameVec(f.arrCorner[k], g.arrCorner[k])) return false;
        }
    }
    for (int i = 0; i < a.vecMarks.size(); ++i) {
        const assembly::AsmMachineMark& m = a.vecMarks[i];
        const assembly::AsmMachineMark& n = b.vecMarks[i];
        if (m.eRole != n.eRole || m.nPoint != n.nPoint || !sameVec(m.vPos, n.vPos) || m.dDeg != n.dDeg || m.strPosition != n.strPosition) return false;
    }
    for (int i = 0; i < a.vecBaselines.size(); ++i) {
        const assembly::AsmMachineBaseline& x = a.vecBaselines[i];
        const assembly::AsmMachineBaseline& y = b.vecBaselines[i];
        if (x.eRole != y.eRole || x.nFrom != y.nFrom || x.nTo != y.nTo || !sameVec(x.vA, y.vA) || !sameVec(x.vB, y.vB) || x.dLengthMm != y.dLengthMm) return false;
    }
    for (int i = 0; i < a.vecAxes.size(); ++i) {
        const assembly::AsmMachineAxis& x = a.vecAxes[i];
        const assembly::AsmMachineAxis& y = b.vecAxes[i];
        if (x.strName != y.strName || !sameVec(x.vAt, y.vAt) || !sameVec(x.vDir, y.vDir) || x.bAngle != y.bAngle || x.nSign != y.nSign) return false;
    }
    for (int i = 0; i < a.vecTable.size(); ++i) {
        if (!sameVec(a.vecTable[i], b.vecTable[i])) return false;
    }
    for (int i = 0; i < a.vecOutline.size(); ++i) {
        const QVector<align::Vec2>& la = a.vecOutline[i];
        const QVector<align::Vec2>& lb = b.vecOutline[i];
        if (la.size() != lb.size()) return false;
        for (int k = 0; k < la.size(); ++k) {
            if (!sameVec(la[k], lb[k])) return false;
        }
    }
    return a.bHasRotNow == b.bHasRotNow && sameVec(a.vRotNow, b.vRotNow) && a.eStage == b.eStage && a.bRobot == b.bRobot && sameVec(a.vRobot, b.vRobot)
           && a.dRobotRMin == b.dRobotRMin && a.dRobotRMax == b.dRobotRMax && a.lstNotes == b.lstNotes && a.machine == b.machine;
}

// 20261012 ZJH 从 ptFrom 往 ptTo 画箭头（线 + 两片箭头）
void drawArrow(QPainter& p, const QPointF& ptFrom, const QPointF& ptTo) {
    p.drawLine(ptFrom, ptTo);
    const double dAng = std::atan2(ptTo.y() - ptFrom.y(), ptTo.x() - ptFrom.x());   // 20261012 ZJH 箭杆方向
    const double dHead = 7.0;                                                       // 20261012 ZJH 箭头长
    for (double dSide : {-0.45, 0.45}) {
        const QPointF pt(ptTo.x() - dHead * std::cos(dAng + dSide), ptTo.y() - dHead * std::sin(dAng + dSide));
        p.drawLine(ptTo, pt);
    }
}

// 20261012 ZJH 图例里一类的小样（rc 是样子的格子）
void drawSwatch(QPainter& p, AsmMachineItem eItem, const QRectF& rc, const ThemeTokens& t) {
    const QPointF c = rc.center();
    p.setBrush(Qt::NoBrush);
    switch (eItem) {
    case AsmMachineItem::Fov:
        p.setPen(QPen(t.colorNodeAcquire, 1.4));
        p.setBrush(faded(t.colorNodeAcquire, 40));
        p.drawRect(rc.adjusted(1, 2, -1, -2));
        break;
    case AsmMachineItem::FovTarget:
        p.setPen(QPen(t.colorNodeAcquire, 1.4, Qt::DashLine));
        p.drawRect(rc.adjusted(1, 2, -1, -2));
        break;
    case AsmMachineItem::TargetMark:
        p.setPen(QPen(t.colorNodeLocate, 2.0));
        p.drawEllipse(c, 4.5, 4.5);
        break;
    case AsmMachineItem::ObjectMark:
        p.setPen(Qt::NoPen);
        p.setBrush(t.colorNodeMeasure);
        p.drawEllipse(c, 3.5, 3.5);
        break;
    case AsmMachineItem::Baseline:
        p.setPen(QPen(t.colorNodeLocate, 1.2));
        p.drawLine(QPointF(rc.left() + 1, c.y()), QPointF(rc.right() - 1, c.y()));
        break;
    case AsmMachineItem::RotCenter:
        p.setPen(QPen(t.colorText, 1.4));
        p.drawEllipse(c, 4.5, 4.5);
        p.drawLine(QPointF(c.x() - 6, c.y()), QPointF(c.x() + 6, c.y()));
        p.drawLine(QPointF(c.x(), c.y() - 6), QPointF(c.x(), c.y() + 6));
        break;
    case AsmMachineItem::StageAxis:
        p.setPen(QPen(t.colorNodeOther, 1.4));
        drawArrow(p, QPointF(rc.left() + 1, c.y()), QPointF(rc.right() - 1, c.y()));
        break;
    case AsmMachineItem::Robot:
        p.setPen(QPen(t.colorWarnText, 1.2, Qt::DashLine));
        p.setBrush(faded(t.colorWarnText, 40));
        p.drawEllipse(c, 6.0, 6.0);
        break;
    case AsmMachineItem::Outline:
        p.setPen(QPen(t.colorText, 1.0));
        p.drawPolyline(QPolygonF({QPointF(rc.left() + 1, rc.bottom() - 2), QPointF(c.x(), rc.top() + 2), QPointF(rc.right() - 1, rc.bottom() - 2)}));
        break;
    }
}

}  // namespace

AsmMachineView::AsmMachineView(QWidget* pParent) : QWidget(pParent) {
    setMouseTracking(true);                    // 20261012 ZJH 悬停坐标：不按键也要收移动
    setFocusPolicy(Qt::ClickFocus);            // 20261012 ZJH 点一下拿焦点（滚轮缩放）
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261012 ZJH 换主题重画
}

void AsmMachineView::setScene(const assembly::AsmMachineScene& scene) {
    if (sameScene(m_scene, scene)) return;   // 20261012 ZJH 没变：不重画
    m_scene = scene;          // 20261012 ZJH 换上（没动过视口时 viewport() 每次按新示意适配）
    m_bOutlineDirty = true;   // 20261012 ZJH 工件外形的屏幕点重算
    update();
}

void AsmMachineView::fitAll() {
    m_bUserMoved = false;   // 20261012 ZJH 回到「跟着示意适配」
    update();
}

QRectF AsmMachineView::legendRect() const {
    QFont fontSmall = font();   // 20261012 ZJH 与 paintEvent 同一号字
    fontSmall.setPointSizeF(std::max(6.0, font().pointSizeF() - 1.0));
    const QFontMetricsF fm(fontSmall);
    const QVector<AsmMachineLegendRow> rows = asmMachineLegend(m_scene);
    double dW = 0.0;   // 20261012 ZJH 最宽那行
    for (const AsmMachineLegendRow& r : rows) dW = std::max(dW, fm.horizontalAdvance(r.strText));
    const double dRowH = std::max(16.0, fm.height() + 2.0);   // 20261012 ZJH 行高
    return QRectF(8.0, 8.0, dW + 40.0, rows.size() * dRowH + 8.0);
}

QRectF AsmMachineView::fitArea() const {
    const QRectF rcLegend = legendRect();   // 20261012 ZJH 图例
    const double dSide = rcLegend.right() + 4.0;   // 20261012 ZJH 让出的宽度
    if (width() < 2.5 * dSide) return QRectF(rect());   // 20261012 ZJH 太窄：不让（图例压着画）
    return QRectF(dSide, 0.0, width() - dSide, height());
}

double AsmMachineView::fitScale() const {
    return asmMachineFitScene(m_scene, fitArea()).dScale;   // 20261012 ZJH 按当前画区的适配倍数
}

AsmMachineViewport AsmMachineView::viewport() const {
    return m_bUserMoved ? m_vp : asmMachineFitScene(m_scene, fitArea());   // 20261012 ZJH 没动过：现适配
}

void AsmMachineView::zoomAt(const QPointF& ptPx, double dFactor) {
    const double dFit = fitScale();   // 20261012 ZJH 上下限按适配倍数算
    m_vp = asmMachineZoom(viewport(), ptPx, dFactor, dFit / kAsmMachineZoomOutMax, dFit * kAsmMachineZoomInMax);
    m_bUserMoved = true;   // 20261012 ZJH 动过了：换示意不再自动适配
    update();
}

void AsmMachineView::panBy(const QPointF& ptDelta) {
    m_vp = asmMachinePan(viewport(), ptDelta);
    m_bUserMoved = true;
    update();
}

void AsmMachineView::wheelEvent(QWheelEvent* pEvent) {
    const double dSteps = pEvent->angleDelta().y() / 120.0;   // 20261012 ZJH 滚了几格（触控板可能是小数）
    if (dSteps != 0.0) zoomAt(pEvent->position(), std::pow(1.25, dSteps));   // 20261012 ZJH 每格 1.25 倍，以光标为中心
    pEvent->accept();
}

void AsmMachineView::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() == Qt::LeftButton) {
        m_bDragging = true;                 // 20261012 ZJH 开始拖
        m_ptLast = pEvent->position();
        setCursor(Qt::ClosedHandCursor);
    }
    QWidget::mousePressEvent(pEvent);
}

void AsmMachineView::mouseMoveEvent(QMouseEvent* pEvent) {
    // 20261012 ZJH 拖动中：平移
    if (m_bDragging) {
        const QPointF pt = pEvent->position();
        panBy(pt - m_ptLast);
        m_ptLast = pt;
    }
    m_strHover = asmMachineHoverText(asmMachineFromScreen(viewport(), pEvent->position()));   // 20261012 ZJH 悬停坐标
    if (m_fnHover) m_fnHover(m_strHover);   // 20261012 ZJH 宿主显示：视图不重画
    else update();                          // 20261012 ZJH 视图自己画在左下
    QWidget::mouseMoveEvent(pEvent);
}

void AsmMachineView::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (pEvent->button() == Qt::LeftButton) {
        m_bDragging = false;   // 20261012 ZJH 拖完
        unsetCursor();
    }
    QWidget::mouseReleaseEvent(pEvent);
}

void AsmMachineView::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    if (pEvent->button() == Qt::LeftButton) fitAll();   // 20261012 ZJH 双击回适配
    QWidget::mouseDoubleClickEvent(pEvent);
}

void AsmMachineView::leaveEvent(QEvent* pEvent) {
    m_strHover.clear();   // 20261012 ZJH 鼠标走了：不显示坐标
    if (m_fnHover) m_fnHover(m_strHover);
    else update();
    QWidget::leaveEvent(pEvent);
}

void AsmMachineView::paintEvent(QPaintEvent* pEvent) {
    Q_UNUSED(pEvent);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemeTokens& t = Theme::instance().tokens();
    const AsmMachineViewport vp = viewport();   // 20261012 ZJH 这一帧的视口
    auto toPx = [&vp](const align::Vec2& v) { return asmMachineToScreen(vp, v); };
    p.fillRect(rect(), t.colorCanvasBg);
    QFont fontSmall = font();   // 20261012 ZJH 标注用小一号的字
    fontSmall.setPointSizeF(std::max(6.0, font().pointSizeF() - 1.0));
    p.setFont(fontSmall);
    // 20261012 ZJH 过原点的两条淡线（机台系的轴）
    const QPointF ptO = toPx(align::Vec2{});
    p.setPen(QPen(t.colorCanvasLine, 1.0));
    p.drawLine(QPointF(0, ptO.y()), QPointF(width(), ptO.y()));
    p.drawLine(QPointF(ptO.x(), 0), QPointF(ptO.x(), height()));
    // 20261012 ZJH ① 机械手工作范围（最底层，圆环）
    if (m_scene.bRobot) {
        const QPointF ptC = toPx(m_scene.vRobot);
        QPainterPath path;   // 20261012 ZJH 外圆减内圆
        path.addEllipse(ptC, m_scene.dRobotRMax * vp.dScale, m_scene.dRobotRMax * vp.dScale);
        if (m_scene.dRobotRMin > 0.0) path.addEllipse(ptC, m_scene.dRobotRMin * vp.dScale, m_scene.dRobotRMin * vp.dScale);
        path.setFillRule(Qt::OddEvenFill);
        p.fillPath(path, faded(t.colorWarnText, 26));
        p.setPen(QPen(t.colorWarnText, 1.2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
    // 20261012 ZJH ② 工件外形
    p.setPen(QPen(t.colorText, 1.0));
    p.setBrush(Qt::NoBrush);
    // 20261012 ZJH 屏幕点按视口缓存（点多时缩放 / 平移之外的重画不再逐点换算）
    if (m_bOutlineDirty || vp.dScale != m_vpOutlinePx.dScale || vp.dOffX != m_vpOutlinePx.dOffX || vp.dOffY != m_vpOutlinePx.dOffY) {
        m_vecOutlinePx.clear();
        m_vecOutlinePx.reserve(m_scene.vecOutline.size());
        for (const QVector<align::Vec2>& line : m_scene.vecOutline) {
            QPolygonF poly;   // 20261012 ZJH 这一条的屏幕点
            poly.reserve(line.size());
            for (const align::Vec2& v : line) poly << toPx(v);
            m_vecOutlinePx.push_back(poly);
        }
        m_vpOutlinePx = vp;
        m_bOutlineDirty = false;
    }
    for (const QPolygonF& poly : m_vecOutlinePx) p.drawPolyline(poly);
    // 20261012 ZJH ③ UVW 台面框
    if (m_scene.vecTable.size() == 4) {
        QPolygonF poly;
        for (const align::Vec2& v : m_scene.vecTable) poly << toPx(v);
        p.setPen(QPen(t.colorBorder, 1.2, Qt::DashLine));
        p.drawPolygon(poly);
    }
    // 20261012 ZJH ④ 相机视野（对象 / 共用那份实线，目标另标那份虚线；没图幅只画基准点小方块）
    for (const assembly::AsmMachineFov& f : m_scene.vecFov) {
        const bool bTarget = f.eRole == assembly::AsmRole::Target;   // 20261012 ZJH 目标那份
        p.setPen(QPen(t.colorNodeAcquire, 1.4, bTarget ? Qt::DashLine : Qt::SolidLine));
        if (f.bHasSize) {
            QPolygonF poly;
            for (const align::Vec2& v : f.arrCorner) poly << toPx(v);
            p.setBrush(bTarget ? QBrush(Qt::NoBrush) : QBrush(faded(t.colorNodeAcquire, 30)));
            p.drawPolygon(poly);
            p.setBrush(Qt::NoBrush);
            p.setPen(t.colorNodeAcquire);
            p.drawText(poly.at(0) + QPointF(4.0, bTarget ? 26.0 : 13.0), f.strCamera);   // 20261012 ZJH 相机名标在左上角（目标那份往下错一行）
        } else {
            const QPointF pt = toPx(f.vBench);
            p.drawRect(QRectF(pt.x() - 5.0, pt.y() - 5.0, 10.0, 10.0));
            p.setPen(t.colorNodeAcquire);
            p.drawText(pt + QPointF(8.0, -6.0), f.strCamera);
        }
    }
    // 20261012 ZJH ⑤ 基线（目标色 / 对象色，中点标长度 mm）
    for (const assembly::AsmMachineBaseline& b : m_scene.vecBaselines) {
        const QColor col = b.eRole == assembly::AsmRole::Target ? t.colorNodeLocate : t.colorNodeMeasure;
        const QPointF ptA = toPx(b.vA);
        const QPointF ptB = toPx(b.vB);
        p.setPen(QPen(col, 1.2, b.eRole == assembly::AsmRole::Target ? Qt::SolidLine : Qt::DashDotLine));
        p.drawLine(ptA, ptB);
        p.setPen(col);
        const QPointF ptLabel = (ptA + ptB) / 2.0 + QPointF(4.0, b.eRole == assembly::AsmRole::Target ? -4.0 : 13.0);   // 20261012 ZJH 目标在上、对象在下
        p.drawText(ptLabel, QString::number(b.dLengthMm, 'f', 3));   // i18n: skip（数）
    }
    // 20261012 ZJH ⑥ Mark：目标画环、对象画实心点；角度短线；旁边标拍照位置名
    for (const assembly::AsmMachineMark& m : m_scene.vecMarks) {
        const bool bTarget = m.eRole == assembly::AsmRole::Target;
        const QColor col = bTarget ? t.colorNodeLocate : t.colorNodeMeasure;
        const QPointF pt = toPx(m.vPos);
        if (bTarget) {
            p.setPen(QPen(col, 2.0));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(pt, kMarkRingPx, kMarkRingPx);
        } else {
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            p.drawEllipse(pt, kMarkDotPx, kMarkDotPx);
        }
        p.setPen(QPen(col, 1.4));
        p.setBrush(Qt::NoBrush);
        const double dRad = m.dDeg * kDegToRad;   // 20261012 ZJH 平台口径：Y 向下时正角顺时针
        p.drawLine(pt, pt + QPointF(kMarkTickPx * std::cos(dRad), kMarkTickPx * std::sin(dRad)));
        p.drawText(pt + QPointF(8.0, bTarget ? -8.0 : 14.0), m.strPosition);
    }
    // 20261012 ZJH ⑦ 运控平台的轴：直线轴画箭头（XYθ / θXY 从原点出发，UVW 从连接点出发）；角度轴在原点画转向弧
    p.setPen(QPen(t.colorNodeOther, 1.4));
    p.setBrush(Qt::NoBrush);
    for (const assembly::AsmMachineAxis& a : m_scene.vecAxes) {
        const QPointF pt = toPx(a.vAt);
        if (a.bAngle) {
            // 20261012 ZJH 半径 22 像素、跨 90° 的弧，箭头在正向那一端。屏幕 Y 向下：角 φ 增大 = 顺时针，所以正向顺时针从 −60° 走到 30°
            const double dR = 22.0;
            const double dFrom = (a.nSign > 0 ? -60.0 : 30.0) * kDegToRad;   // 20261012 ZJH 起点角
            const double dTo = (a.nSign > 0 ? 30.0 : -60.0) * kDegToRad;     // 20261012 ZJH 终点角（箭头）
            QPolygonF arc;   // 20261012 ZJH 折成 16 段
            for (int k = 0; k <= 16; ++k) {
                const double dPhi = dFrom + (dTo - dFrom) * k / 16.0;
                arc << pt + QPointF(dR * std::cos(dPhi), dR * std::sin(dPhi));
            }
            p.drawPolyline(arc);
            drawArrow(p, arc.at(15), arc.at(16));   // 20261012 ZJH 最后一段带箭头
            p.drawText(arc.at(16) + QPointF(6.0, 10.0), a.strName);
        } else {
            const QPointF ptTip = pt + QPointF(a.vDir.dX, a.vDir.dY) * kArrowPx;   // 20261012 ZJH 屏幕上的箭头（等比，方向不变）
            if (m_scene.eStage == align::StageKind::Uvw) p.drawRect(QRectF(pt.x() - 3.0, pt.y() - 3.0, 6.0, 6.0));   // 20261012 ZJH 连接点
            drawArrow(p, pt, ptTip);
            p.drawText(ptTip + QPointF(4.0, 4.0), a.strName);
        }
    }
    // 20261012 ZJH ⑧ 旋转中心：零位（原点）实线圈加十字；最近拍照时虚线圈
    p.setPen(QPen(t.colorText, 1.4));
    p.drawEllipse(ptO, 6.0, 6.0);
    p.drawLine(ptO - QPointF(9.0, 0.0), ptO + QPointF(9.0, 0.0));
    p.drawLine(ptO - QPointF(0.0, 9.0), ptO + QPointF(0.0, 9.0));
    if (m_scene.bHasRotNow) {
        const QPointF ptNow = toPx(m_scene.vRotNow);
        p.setPen(QPen(t.colorTextDim, 1.2, Qt::DashLine));
        p.drawEllipse(ptNow, 6.0, 6.0);
        p.drawLine(ptO, ptNow);
    }
    // 20261012 ZJH ⑨ 图例（左上）
    const QVector<AsmMachineLegendRow> rows = asmMachineLegend(m_scene);
    const QFontMetricsF fm(fontSmall);
    const QRectF rcLegend = legendRect();                       // 20261012 ZJH 与适配让出的地方一致
    const double dLegendW = rcLegend.width() - 40.0;            // 20261012 ZJH 文字列宽
    const double dRowH = std::max(16.0, fm.height() + 2.0);     // 20261012 ZJH 行高
    p.setPen(QPen(t.colorBorder, 1.0));
    p.setBrush(faded(t.colorPanel, 220));
    p.drawRect(rcLegend);
    for (int i = 0; i < rows.size(); ++i) {
        const QRectF rcSw(rcLegend.left() + 6.0, rcLegend.top() + 4.0 + i * dRowH, 22.0, dRowH);
        drawSwatch(p, rows[i].eItem, rcSw, t);
        p.setPen(t.colorText);
        p.setBrush(Qt::NoBrush);
        p.drawText(QRectF(rcSw.right() + 6.0, rcSw.top(), dLegendW + 4.0, dRowH), Qt::AlignLeft | Qt::AlignVCenter, rows[i].strText);
    }
    // 20261012 ZJH ⑩ 刻度尺（右下）
    const double dBarMm = asmMachineScaleBarMm(vp.dScale, kScaleBarPx);
    if (dBarMm > 0.0) {
        const double dBarPx = dBarMm * vp.dScale;   // 20261012 ZJH 屏幕上的长度
        const QPointF ptR(width() - 12.0, height() - 14.0);
        const QPointF ptL = ptR - QPointF(dBarPx, 0.0);
        p.setPen(QPen(t.colorText, 1.6));
        p.drawLine(ptL, ptR);
        p.drawLine(ptL, ptL - QPointF(0.0, 5.0));
        p.drawLine(ptR, ptR - QPointF(0.0, 5.0));
        const QString strBar = asmMachineScaleBarText(dBarMm);
        p.drawText(QPointF(ptR.x() - fm.horizontalAdvance(strBar), ptR.y() - 8.0), strBar);
    }
    // 20261012 ZJH ⑪ 悬停坐标（左下；交给宿主显示时不画）
    if (!m_fnHover && !m_strHover.isEmpty()) {
        p.setPen(t.colorTextDim);
        p.drawText(QPointF(10.0, height() - 10.0), m_strHover);
    }
}

}  // namespace quartz::ui
