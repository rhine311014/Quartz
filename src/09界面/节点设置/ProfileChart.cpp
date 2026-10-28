// 20260915 ZJH U-06：幅值曲线控件（见 ProfileChart.h 头注）
#include "ProfileChart.h"
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：paintEmptyState（自绘控件里的空状态）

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

void ProfileChart::setData(const QVector<double>& vecProfile, const QVector<double>& vecEdgePos,
                           const QVector<double>& vecEdgeAmp, int nProfileLen) {
    // 20260922 ZJH 原样存，合法性在画的时候由 profileSplit 统一判——
    // 判据只有一处，才不会出现"存的时候按一套、画的时候按另一套"
    m_nProfileLen = nProfileLen;
    m_vecProfile = vecProfile;
    m_vecEdgePos = vecEdgePos;
    m_vecEdgeAmp = vecEdgeAmp;
    update();
}

void ProfileChart::setThreshold(double dThreshold) {
    m_dThreshold = std::abs(dThreshold);
    update();
}

void ProfileChart::setInstance(int nInst, bool bCavity) {
    m_nInst = nInst;   // 20260928 ZJH ⑤b P4：只影响顶部那行字
    m_bInstCavity = bCavity;   // 20260928 ZJH ⑤b P5a
    update();
}

void ProfileChart::clear() {
    m_vecProfile.clear(); m_vecEdgePos.clear(); m_vecEdgeAmp.clear();
    m_nInst = -1;   // 20260928 ZJH ⑤b P4：没有曲线也就说不上第几个的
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
        // 20261028 ZJH P3-g（审核 V12）：原来居中一行灰字，改成空状态（图标 + 标题 + 一行说明）
        paintEmptyState(p, r, QString::fromLatin1(icons::kInbox), tr("还没有剖面"), tr("运行到此后这里显示灰度剖面与边候选"), devicePixelRatioF());   // 20261028 ZJH 画在曲线区里
        return;
    }
    // 20260922 ZJH 多条叠画（用户 09-22：拟合直线有 30 个量测区 ⇒ 30 条波形）。
    // x 轴是**单条**剖面的下标，不是扁平数组的下标——所有量测区的几何相同，
    // 所以它们共用一根 x 轴，叠起来才有意义；边候选的位置本来就是按单条下标给的，天然对齐
    const int nTotal = static_cast<int>(m_vecProfile.size());
    const ProfileSplit split = profileSplit(nTotal, m_nProfileLen);   // 判据抽在 ProfileMath，有单元用例
    const int nLen    = split.nLen;
    const int nCurves = split.nCurves;
    const int n = nLen;   // x 轴刻度按单条算
    auto xOf = [&](double dIndex) { return n > 1 ? r.left() + dIndex / (n - 1) * r.width() : r.left() + r.width() / 2.0; };

    // ---- 候选：从 0 到幅值的竖线，过阈值合格色，没过次要色 ----
    for (int i = 0; i < m_vecEdgePos.size() && i < m_vecEdgeAmp.size(); ++i) {
        const double dAmp = m_vecEdgeAmp[i];
        const bool bPass = std::abs(dAmp) >= m_dThreshold;
        p.setPen(QPen(bPass ? t.colorOkText : t.colorTextDim, bPass ? 2.0 : 1.0));
        const double x = xOf(m_vecEdgePos[i]);
        p.drawLine(QPointF(x, y0), QPointF(x, valueToY(dAmp, s, r.top(), r.height())));
    }
    // ---- 曲线：逐条画，多条时半透明叠加 ----
    // 20260922 ZJH 半透明是关键：30 条不透明的线叠起来是一团黑，什么也看不出。
    // 半透明之后**密处自然变深**——大多数量测点的边落在同一个位置就叠成一条粗亮线，
    // 而没测到边的那几条明显偏淡偏矮，一眼就分得出来。这正是用户要这张图的目的
    p.setBrush(Qt::NoBrush);
    QColor colLine = t.colorAccent;
    if (nCurves > 1) colLine.setAlpha(96);
    p.setPen(QPen(colLine, nCurves > 1 ? 1.0 : 1.5));
    for (int cv = 0; cv < nCurves; ++cv) {
        QPainterPath path;
        for (int i = 0; i < nLen; ++i) {
            const int idx = cv * nLen + i;
            if (idx >= nTotal) break;   // 末条不完整（理论上不会，切分长度已经钳过）：画到哪算哪，不越界
            const QPointF pt(xOf(i), valueToY(m_vecProfile[idx], s, r.top(), r.height()));
            if (i == 0) path.moveTo(pt); else path.lineTo(pt);
        }
        p.drawPath(path);
    }
    // ---- ±阈值线 ----
    p.setPen(QPen(t.colorNgText, m_bDragging ? 2.0 : 1.5, Qt::DashLine));
    for (double dSign : {1.0, -1.0}) {
        const double y = valueToY(dSign * m_dThreshold, s, r.top(), r.height());
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));
    }
    // ---- 顶部一行字 ----
    p.setPen(t.colorText);
    p.drawText(QRect(r.left(), 2, r.width(), kTop - 4), Qt::AlignLeft | Qt::AlignVCenter,
               profileHeaderText(m_dThreshold, passingCandidates(m_vecEdgeAmp, m_dThreshold), static_cast<int>(m_vecEdgeAmp.size()), m_nInst, m_bInstCavity));   // 20260928 ZJH ⑤b P4：逐个的加「幅值曲线 · #k」（P5a：穴位「k 号穴」）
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
