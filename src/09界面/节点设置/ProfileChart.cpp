// 20260915 ZJH U-06：幅值曲线控件（见 ProfileChart.h 头注）
#include "ProfileChart.h"
#include "Theme.h"

#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <cmath>

namespace quartz::ui {

namespace {
constexpr int kLeft = 44, kRight = 8, kTop = 22, kBottom = 16;   // 左留刻度、上留一行文字
constexpr int kGrab = 6;
}

ProfileChart::ProfileChart(QWidget* pParent) : QWidget(pParent) {
    setMouseTracking(true);
    setCursor(Qt::ArrowCursor);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void ProfileChart::setData(const QVector<double>& vecProfile, const QVector<double>& vecEdgePos, const QVector<double>& vecEdgeAmp) {
    m_vecProfile = vecProfile;
    m_vecEdgePos = vecEdgePos;
    m_vecEdgeAmp = vecEdgeAmp;
    update();
}

void ProfileChart::setThreshold(double dThreshold) {
    m_dThreshold = std::abs(dThreshold);
    update();
}

void ProfileChart::clear() {
    m_vecProfile.clear(); m_vecEdgePos.clear(); m_vecEdgeAmp.clear();
    update();
}

QRect ProfileChart::plotRect() const {
    return rect().adjusted(kLeft, kTop, -kRight, -kBottom);
}

bool ProfileChart::nearThresholdLine(int nY) const {
    const QRect r = plotRect();
    const ProfileScale s = profileScale(m_vecProfile, m_vecEdgeAmp, m_dThreshold);
    const double yPos = valueToY(m_dThreshold, s, r.top(), r.height());
    const double yNeg = valueToY(-m_dThreshold, s, r.top(), r.height());
    return std::abs(nY - yPos) <= kGrab || std::abs(nY - yNeg) <= kGrab;
}

void ProfileChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const ThemeTokens& t = Theme::instance().tokens();
    p.fillRect(rect(), t.colorPanel);
    const QRect r = plotRect();
    if (r.width() < 10 || r.height() < 10) return;
    const ProfileScale s = profileScale(m_vecProfile, m_vecEdgeAmp, m_dThreshold);
    p.setFont(QFont(t.strFontFamily, t.nFontPt - 1));

    // ---- 零线与刻度 ----
    QColor colorGrid = t.colorTextDim; colorGrid.setAlpha(110);
    p.setPen(QPen(colorGrid, 1.0, Qt::DotLine));
    const double y0 = valueToY(0.0, s, r.top(), r.height());
    p.drawLine(QPointF(r.left(), y0), QPointF(r.right(), y0));
    p.setPen(t.colorTextDim);
    p.drawText(QRect(0, r.top() - 8, kLeft - 4, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(s.dMax, 'g', 4));
    p.drawText(QRect(0, r.bottom() - 8, kLeft - 4, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(s.dMin, 'g', 4));
    p.drawText(QRect(0, static_cast<int>(y0) - 8, kLeft - 4, 16), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0"));

    if (m_vecProfile.isEmpty()) {
        p.setPen(t.colorTextDim);
        p.drawText(r, Qt::AlignCenter, QStringLiteral("运行到此后这里显示灰度剖面与边候选"));
        return;
    }
    const int n = static_cast<int>(m_vecProfile.size());
    auto xOf = [&](double dIndex) { return n > 1 ? r.left() + dIndex / (n - 1) * r.width() : r.left() + r.width() / 2.0; };

    // ---- 候选：从 0 到幅值的竖线，过阈值合格色，没过次要色 ----
    for (int i = 0; i < m_vecEdgePos.size() && i < m_vecEdgeAmp.size(); ++i) {
        const double dAmp = m_vecEdgeAmp[i];
        const bool bPass = std::abs(dAmp) >= m_dThreshold;
        p.setPen(QPen(bPass ? t.colorOk : t.colorTextDim, bPass ? 2.0 : 1.0));
        const double x = xOf(m_vecEdgePos[i]);
        p.drawLine(QPointF(x, y0), QPointF(x, valueToY(dAmp, s, r.top(), r.height())));
    }
    // ---- 曲线 ----
    QPainterPath path;
    for (int i = 0; i < n; ++i) {
        const QPointF pt(xOf(i), valueToY(m_vecProfile[i], s, r.top(), r.height()));
        if (i == 0) path.moveTo(pt); else path.lineTo(pt);
    }
    p.setPen(QPen(t.colorAccent, 1.5));
    p.setBrush(Qt::NoBrush);
    p.drawPath(path);
    // ---- ±阈值线 ----
    p.setPen(QPen(t.colorNg, m_bDragging ? 2.0 : 1.5, Qt::DashLine));
    for (double dSign : {1.0, -1.0}) {
        const double y = valueToY(dSign * m_dThreshold, s, r.top(), r.height());
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }
    // ---- 顶部一行字 ----
    p.setPen(t.colorText);
    p.drawText(QRect(r.left(), 2, r.width(), kTop - 4), Qt::AlignLeft | Qt::AlignVCenter,
               QStringLiteral("阈值 %1 · %2 / %3 个候选过阈值 · 拖红线改阈值")
                   .arg(QString::number(m_dThreshold, 'g', 4)).arg(passingCandidates(m_vecEdgeAmp, m_dThreshold)).arg(m_vecEdgeAmp.size()));
}

void ProfileChart::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton || m_vecProfile.isEmpty()) { QWidget::mousePressEvent(pEvent); return; }
    if (!nearThresholdLine(pEvent->position().toPoint().y())) { QWidget::mousePressEvent(pEvent); return; }
    m_bDragging = true;
    update();
}

void ProfileChart::mouseMoveEvent(QMouseEvent* pEvent) {
    const int nY = pEvent->position().toPoint().y();
    if (!m_bDragging) {
        setCursor(!m_vecProfile.isEmpty() && nearThresholdLine(nY) ? Qt::SizeVerCursor : Qt::ArrowCursor);
        return;
    }
    const QRect r = plotRect();
    const ProfileScale s = profileScale(m_vecProfile, m_vecEdgeAmp, m_dThreshold);
    // 20260915 ZJH 拖哪条线都一样：阈值 = |鼠标处的值|，最小 0.5（0 会让所有噪声都成边，卡尺的规格下限是 1）
    m_dThreshold = std::max(0.5, std::abs(yToValue(nY, s, r.top(), r.height())));
    update();
}

void ProfileChart::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (!m_bDragging) { QWidget::mouseReleaseEvent(pEvent); return; }
    m_bDragging = false;
    update();
    emit thresholdChanged(m_dThreshold);
}

}
