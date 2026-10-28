// 20260913 ZJH H2 P2：控制图自绘。见 SpcChart.h 头注说明为什么不引图表库。
#include "SpcChart.h"
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：paintEmptyState（自绘控件里的空状态）
#include <QPainter>
#include <QPaintEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

SpcChart::SpcChart(QWidget* pParent) : QWidget(pParent) {
    setMinimumHeight(110);
    // 20260913 ZJH 订阅主题（U-09 的教训：不订阅就要重开窗口才跟随）
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { update(); });
}

void SpcChart::setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange) {
    m_vecPoints = vecPoints;
    m_limits = limits;
    m_bMovingRange = bMovingRange;
    update();
}

void SpcChart::setSpec(double dLsl, double dUsl) { m_dLsl = dLsl; m_dUsl = dUsl; update(); }
void SpcChart::setViolationPoints(const QSet<int>& setIndices) { m_setViolations = setIndices; update(); }

void SpcChart::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.fillRect(rect(), t.colorPanel);

    // 20260913 ZJH MR 图的数据由单值序列现算：相邻两点差的绝对值，第一个点没有前驱故从第 2 点起
    QVector<double> vecY;
    if (m_bMovingRange) {
        for (int i = 1; i < m_vecPoints.size(); ++i) {
            vecY.push_back(std::fabs(m_vecPoints[i].dValue - m_vecPoints[i - 1].dValue));
        }
    } else {
        for (const SpcPoint& p : m_vecPoints) vecY.push_back(p.dValue);
    }
    if (vecY.isEmpty()) {
        // 20261028 ZJH P3-g（审核 V12）：原来居中一行灰字「暂无数据」，改成空状态（图标 + 标题 + 一行说明，同 EmptyState 的样子）
        paintEmptyState(painter, rect(), QString::fromLatin1(icons::kInbox), tr("暂无数据"), tr("这一项有了实测值之后画在这里"), devicePixelRatioF());   // 20261028 ZJH 整块居中
        return;
    }

    // 20260913 ZJH 纵轴范围：数据 + 限线 + 规格限三者的并集再留 8% 余量。
    // 只按数据取范围会让超限的点贴在边框上看不出"超了多少"
    double dMin = *std::min_element(vecY.begin(), vecY.end());
    double dMax = *std::max_element(vecY.begin(), vecY.end());
    auto include = [&](double d) { dMin = std::min(dMin, d); dMax = std::max(dMax, d); };
    if (m_limits.bValid) {
        if (m_bMovingRange) { include(0.0); include(m_limits.dUclMr); }
        else { include(m_limits.dLclI); include(m_limits.dUclI); include(m_limits.dCenter); }
    }
    if (!m_bMovingRange) {
        if (!specUnlimited(m_dLsl)) include(m_dLsl);
        if (!specUnlimited(m_dUsl)) include(m_dUsl);
    }
    if (dMax - dMin < 1e-9) { dMax += 0.5; dMin -= 0.5; }   // 全同值：给一个可见的高度
    const double dPad = (dMax - dMin) * 0.08;
    dMin -= dPad; dMax += dPad;

    const QRectF rectPlot = rect().adjusted(38, 6, -6, -16);
    auto toY = [&](double dV) { return rectPlot.bottom() - (dV - dMin) / (dMax - dMin) * rectPlot.height(); };
    auto toX = [&](int i) {
        if (vecY.size() == 1) return rectPlot.center().x();
        return rectPlot.left() + rectPlot.width() * i / (vecY.size() - 1);
    };

    // 20260913 ZJH 限线：中心线实线、控制限点划线、规格限虚线。三者视觉上必须能分开——
    // 操作员要一眼看出"超的是控制限（过程不稳）还是规格限（这件废了）"
    // 20261028 ZJH P3-f（审核 V16）：线照画，标签先攒起来、统一避让后再写——UCL / CL / LCL 靠得很近时三个标签挤在 36 px 宽的一列里互压（截图里叠成「UCX」）
    struct PendingLabel { double dY; QColor color; QString strText; };
    QVector<PendingLabel> vecLabels;
    auto drawHLine = [&](double dV, const QColor& color, Qt::PenStyle style, const QString& strLabel) {
        painter.setPen(QPen(color, 1.0, style));
        const double dY = toY(dV);
        painter.drawLine(QPointF(rectPlot.left(), dY), QPointF(rectPlot.right(), dY));
        vecLabels.push_back({dY, color, strLabel});   // 20261028 ZJH 标签稍后统一摆
    };
    if (m_limits.bValid) {
        if (m_bMovingRange) {
            drawHLine(m_limits.dMrBar, t.colorTextDim, Qt::SolidLine, QStringLiteral("MR̄"));
            drawHLine(m_limits.dUclMr, t.colorAccent, Qt::DashDotLine, QStringLiteral("UCL"));
        } else {
            drawHLine(m_limits.dCenter, t.colorTextDim, Qt::SolidLine, QStringLiteral("X̄"));
            drawHLine(m_limits.dUclI, t.colorAccent, Qt::DashDotLine, QStringLiteral("UCL"));
            drawHLine(m_limits.dLclI, t.colorAccent, Qt::DashDotLine, QStringLiteral("LCL"));
            if (!specUnlimited(m_dUsl)) drawHLine(m_dUsl, t.colorNgText, Qt::DashLine, QStringLiteral("USL"));
            if (!specUnlimited(m_dLsl)) drawHLine(m_dLsl, t.colorNgText, Qt::DashLine, QStringLiteral("LSL"));
        }
    }
    // 20261028 ZJH P3-f：标签按纵坐标排开（相邻至少一行字高），再写在左边那一列
    if (!vecLabels.isEmpty()) {
        std::sort(vecLabels.begin(), vecLabels.end(), [](const PendingLabel& a, const PendingLabel& b) { return a.dY < b.dY; });
        QVector<double> vecYs;
        for (const PendingLabel& lb : vecLabels) vecYs.push_back(lb.dY);
        const QVector<double> vecSpread = spreadLabelYs(vecYs, painter.fontMetrics().height(), 0.0, height());
        for (int i = 0; i < vecLabels.size(); ++i) {
            painter.setPen(vecLabels[i].color);
            painter.drawText(QRectF(0, vecSpread[i] - 8, 36, 16), Qt::AlignRight | Qt::AlignVCenter, vecLabels[i].strText);
        }
    }

    // 20260913 ZJH 折线 + 点。命中判异的点（按下标标记）标红并画大一点——那是操作员唯一需要注意的东西
    QPolygonF poly;
    for (int i = 0; i < vecY.size(); ++i) poly.push_back(QPointF(toX(i), toY(vecY[i])));
    // 20261028 ZJH P3-f（审核 V16）：数据线改强调色 1.8 px（原来主色 1.2 px，对面板只有 2.5:1）
    painter.setPen(QPen(t.colorAccent, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolyline(poly);
    for (int i = 0; i < vecY.size(); ++i) {
        // 20260913 ZJH 按下标判断是否标红：I 图这一路 i 就是 setData 所给序列（m_vecPoints）的下标，
        // 与调用方（SpcPanel）传来的下标口径一致；MR 图本来就传空集合，这里的 i 是否偏移一位无影响
        const bool bBad = m_setViolations.contains(i);
        painter.setPen(Qt::NoPen);
        painter.setBrush(bBad ? t.colorNgText : t.colorAccent);   // 20261028 ZJH P3-f：点同线色；判异点用面板上读得清的 NG 文字色
        painter.drawEllipse(poly[i], bBad ? 3.5 : 1.8, bBad ? 3.5 : 1.8);
    }
}

// 20261028 ZJH P3-f：标签避让（纯函数）——按原纵坐标排好序的一串标签，相邻至少 dGap；先往下推开，再整体收进 [dTop, dBottom]
QVector<double> spreadLabelYs(const QVector<double>& vecSortedY, double dGap, double dTop, double dBottom) {
    QVector<double> vec = vecSortedY;
    for (qsizetype i = 1; i < vec.size(); ++i)
        if (vec[i] - vec[i - 1] < dGap) vec[i] = vec[i - 1] + dGap;   // 20261028 ZJH 挨太近：往下推
    if (!vec.isEmpty() && vec.last() > dBottom - dGap / 2) {          // 20261028 ZJH 推出了底：整串往上收
        vec.last() = dBottom - dGap / 2;
        for (qsizetype i = vec.size() - 2; i >= 0; --i)
            if (vec[i + 1] - vec[i] < dGap) vec[i] = vec[i + 1] - dGap;
    }
    if (!vec.isEmpty() && vec.first() < dTop + dGap / 2) {            // 20261028 ZJH 收过了顶：从顶往下再排一次（空间实在不够时允许出底）
        vec.first() = dTop + dGap / 2;
        for (int i = 1; i < vec.size(); ++i)
            if (vec[i] - vec[i - 1] < dGap) vec[i] = vec[i - 1] + dGap;
    }
    return vec;
}

}
