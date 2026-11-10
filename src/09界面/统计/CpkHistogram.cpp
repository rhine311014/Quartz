// 20261109 ZJH CPK 统计 P3：统计页的直方图（见头文件）
#include "CpkHistogram.h"
#include "IconNames.h"       // 20261109 ZJH 空状态的图标名
#include "Theme.h"           // 20261109 ZJH 颜色令牌
#include "ThemedWidgets.h"   // 20261109 ZJH paintEmptyState（自绘控件里的空状态）

#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

// 20261109 ZJH Sturges 箱数：k = ⌈log₂ n⌉ + 1（整数算：最小的 e 使 2^e ≥ n，不经浮点 log2——8 件不会因为舍入成 5 箱）
int cpkSturgesBins(int n) {
    if (n <= 0) return 0;      // 20261109 ZJH 没有值：没有箱
    int nExp = 0;              // 20261109 ZJH ⌈log₂ n⌉
    while ((1LL << nExp) < n) ++nExp;   // 20261109 ZJH 最小的 e 使 2^e ≥ n
    return nExp + 1;           // 20261109 ZJH Sturges
}

// 20261109 ZJH 一段值 → 直方图
CpkHistogram cpkHistogramOf(const QVector<double>& vecValues) {
    CpkHistogram h;                       // 20261109 ZJH 结果
    QVector<double> vec;                  // 20261109 ZJH 有限值
    vec.reserve(vecValues.size());        // 20261109 ZJH 预留
    for (double d : vecValues) {          // 20261109 ZJH 逐个
        if (std::isfinite(d)) vec.push_back(d);   // 20261109 ZJH 有限才收（同 computeCpk 的口径）
    }
    h.n = static_cast<int>(vec.size());   // 20261109 ZJH 个数
    if (h.n == 0) return h;               // 20261109 ZJH 没有值：空
    const auto [itMin, itMax] = std::minmax_element(vec.cbegin(), vec.cend());   // 20261109 ZJH 最小、最大
    const double dMin = *itMin;           // 20261109 ZJH 最小
    const double dMax = *itMax;           // 20261109 ZJH 最大
    double dSum = 0.0;                    // 20261109 ZJH 和
    for (double d : vec) dSum += d;       // 20261109 ZJH 累加
    h.dMean = dSum / h.n;                 // 20261109 ZJH 均值
    double dSq = 0.0;                     // 20261109 ZJH 离差平方和
    for (double d : vec) dSq += (d - h.dMean) * (d - h.dMean);   // 20261109 ZJH 累加
    h.dSigma = h.n >= 2 ? std::sqrt(dSq / (h.n - 1)) : 0.0;      // 20261109 ZJH 整体 σ（n−1；同 Pp / Ppk）
    h.bCurve = h.n >= 2 && h.dSigma > 0.0;                       // 20261109 ZJH 有宽度才画曲线
    if (dMax - dMin <= 0.0) {             // 20261109 ZJH 全同值：一箱，宽度取看得见的一点（值的千分之一，值为 0 时 1e-6）
        h.nBins = 1;                                                     // 20261109 ZJH 一箱
        h.dWidth = std::max(std::fabs(dMin) * 1e-3, 1e-6);              // 20261109 ZJH 宽
        h.dLo = dMin - h.dWidth / 2.0;                                   // 20261109 ZJH 值落在箱中间
        h.vecCounts = QVector<int>{h.n};                                 // 20261109 ZJH 全在这一箱
        return h;
    }
    h.nBins = cpkSturgesBins(h.n);                    // 20261109 ZJH Sturges
    h.dLo = dMin;                                     // 20261109 ZJH 从最小值起
    h.dWidth = (dMax - dMin) / h.nBins;               // 20261109 ZJH 等宽铺到最大值
    h.vecCounts = QVector<int>(h.nBins, 0);           // 20261109 ZJH 各箱清零
    for (double d : vec) {                            // 20261109 ZJH 逐个落箱
        int nIdx = static_cast<int>(std::floor((d - h.dLo) / h.dWidth));   // 20261109 ZJH 第几箱（左闭右开）
        nIdx = std::clamp(nIdx, 0, h.nBins - 1);      // 20261109 ZJH 最大值（以及舍入出界的）落进最后一箱
        ++h.vecCounts[nIdx];                          // 20261109 ZJH 计数
    }
    return h;   // 20261109 ZJH 交回
}

// 20261109 ZJH 拟合正态曲线在 x 处的高度（期望件数 = n · 箱宽 · φ(z) / σ）
double cpkNormalCountAt(const CpkHistogram& h, double dX) {
    if (!h.bCurve || h.dWidth <= 0.0) return 0.0;              // 20261109 ZJH 不画曲线：0
    constexpr double kInvSqrt2Pi = 0.39894228040143267794;     // 20261109 ZJH 1/√(2π)
    const double dZ = (dX - h.dMean) / h.dSigma;               // 20261109 ZJH 标准化
    return h.n * h.dWidth * kInvSqrt2Pi * std::exp(-0.5 * dZ * dZ) / h.dSigma;   // 20261109 ZJH 期望件数
}

namespace {
constexpr double kEdgePx = 6.0;        // 20261109 ZJH 绘图区左、右、上留的边
constexpr double kAxisPx = 18.0;       // 20261109 ZJH 绘图区下边留给横轴刻度字的高度
constexpr double kLabelPx = 14.0;      // 20261109 ZJH 竖线顶上标签的高度
constexpr double kPadRatio = 0.05;     // 20261109 ZJH 横轴两端留 5% 余量（规格线不贴边）
constexpr double kHeadroom = 1.12;     // 20261109 ZJH 纵轴比最高的柱 / 曲线峰再高 12%（顶上要写线的标签）
constexpr int kCurveSteps = 120;       // 20261109 ZJH 正态曲线分多少段画（够平滑）
// 20261109 ZJH 横轴刻度字：6 位有效（同页签的数字口径）
QString axisText(double d) { return QString::number(d, 'g', 6); }
}   // namespace

// 20261109 ZJH 构造：最小尺寸、订阅主题（换深浅当场重画）
CpkHistogramView::CpkHistogramView(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("cpkHistogram"));   // 20261109 ZJH 用例按名字找
    setMinimumSize(200, 140);                         // 20261109 ZJH 再挤也放得下几根柱与刻度字
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { update(); });   // 20261109 ZJH 跟主题
}

// 20261109 ZJH 换数据并重画
void CpkHistogramView::setData(const CpkHistogram& h, const vision::CpkSpec& spec) {
    m_hist = h;      // 20261109 ZJH 直方图
    m_spec = spec;   // 20261109 ZJH 规格
    update();        // 20261109 ZJH 请求重画
}

// 20261109 ZJH 画：底色 → 柱子 → 正态曲线 → 规格线 / 均值线（带顶上标签）→ 横轴刻度
void CpkHistogramView::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261109 ZJH 此刻的主题令牌
    QPainter painter(this);                               // 20261109 ZJH 在本控件上画
    painter.setRenderHint(QPainter::Antialiasing, true);  // 20261109 ZJH 曲线平滑
    painter.fillRect(rect(), t.colorPanel);               // 20261109 ZJH 面板底色
    if (m_hist.n == 0 || m_hist.nBins <= 0 || m_hist.dWidth <= 0.0) {   // 20261109 ZJH 没有数据：空状态
        paintEmptyState(painter, rect(), QString::fromLatin1(icons::kInbox), tr("暂无数据"), tr("选中的统计项这段时间里有了值之后画在这里"), devicePixelRatioF());
        return;   // 20261109 ZJH 空状态画完即返回
    }
    // 20261109 ZJH 横轴范围：柱子覆盖的范围 ∪ 规格线 ∪ 均值，再两端各留 5%
    double dXMin = m_hist.dLo;                                   // 20261109 ZJH 第一箱左沿
    double dXMax = m_hist.binLeft(m_hist.nBins);                 // 20261109 ZJH 最后一箱右沿
    auto include = [&dXMin, &dXMax](double d) { dXMin = std::min(dXMin, d); dXMax = std::max(dXMax, d); };   // 20261109 ZJH 并进横轴范围
    const bool bSpecOk = m_spec.valid();                         // 20261109 ZJH 规格无效（LSL ≥ USL）时线照画（看得出来哪里不对），只是不当限
    if (m_spec.hasLsl()) include(m_spec.dLsl);                   // 20261109 ZJH 下限
    if (m_spec.hasUsl()) include(m_spec.dUsl);                   // 20261109 ZJH 上限
    include(m_hist.dMean);                                       // 20261109 ZJH 均值
    const double dPad = (dXMax - dXMin) * kPadRatio;             // 20261109 ZJH 两端余量
    dXMin -= dPad;                                               // 20261109 ZJH 左端撑开
    dXMax += dPad;                                               // 20261109 ZJH 右端撑开
    // 20261109 ZJH 纵轴：最高的柱与曲线峰取大，再留头
    double dYMax = static_cast<double>(*std::max_element(m_hist.vecCounts.cbegin(), m_hist.vecCounts.cend()));   // 20261109 ZJH 最高的柱
    if (m_hist.bCurve) dYMax = std::max(dYMax, cpkNormalCountAt(m_hist, m_hist.dMean));   // 20261109 ZJH 曲线峰在均值处
    dYMax = std::max(1.0, dYMax) * kHeadroom;                    // 20261109 ZJH 至少 1 件高、留头
    const QRectF rcPlot = QRectF(rect()).adjusted(kEdgePx, kEdgePx + kLabelPx, -kEdgePx, -kAxisPx);   // 20261109 ZJH 绘图区
    auto toX = [&](double d) { return rcPlot.left() + (d - dXMin) / (dXMax - dXMin) * rcPlot.width(); };   // 20261109 ZJH 值 → 横坐标
    auto toY = [&](double d) { return rcPlot.bottom() - d / dYMax * rcPlot.height(); };                   // 20261109 ZJH 件数 → 纵坐标
    // 20261109 ZJH 柱子：强调色半透明填充 + 强调色边（相邻柱的缝看得出）
    QColor colBar = t.colorAccent;   // 20261109 ZJH 柱子填充色
    colBar.setAlphaF(0.35f);         // 20261109 ZJH 半透明：曲线与竖线压在上面读得清
    painter.setPen(QPen(t.colorAccent, 1.0));   // 20261109 ZJH 柱边
    painter.setBrush(colBar);                   // 20261109 ZJH 柱填充
    for (int i = 0; i < m_hist.nBins; ++i) {    // 20261109 ZJH 逐箱
        const int nCount = m_hist.vecCounts.value(i);   // 20261109 ZJH 这一箱几件
        if (nCount <= 0) continue;                      // 20261109 ZJH 空箱不画
        const QRectF rcBar(QPointF(toX(m_hist.binLeft(i)), toY(nCount)), QPointF(toX(m_hist.binLeft(i + 1)), toY(0.0)));   // 20261109 ZJH 这一根
        painter.drawRect(rcBar);                        // 20261109 ZJH 画柱
    }
    // 20261109 ZJH 拟合正态曲线（期望件数，同一个纵轴）
    if (m_hist.bCurve) {
        QPainterPath path;   // 20261109 ZJH 曲线
        for (int k = 0; k <= kCurveSteps; ++k) {   // 20261109 ZJH 横轴等分取点
            const double dX = dXMin + (dXMax - dXMin) * k / kCurveSteps;   // 20261109 ZJH 这一点的值
            const QPointF pt(toX(dX), toY(cpkNormalCountAt(m_hist, dX)));  // 20261109 ZJH 画布坐标
            if (k == 0) path.moveTo(pt);   // 20261109 ZJH 起点
            else path.lineTo(pt);          // 20261109 ZJH 连线
        }
        painter.setBrush(Qt::NoBrush);                                            // 20261109 ZJH 曲线不填
        painter.setPen(QPen(t.colorText, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));   // 20261109 ZJH 正文字色：与柱子的强调色分开
        painter.drawPath(path);                                                   // 20261109 ZJH 画曲线
    }
    // 20261109 ZJH 竖线：LSL / USL 虚线 NG 色、X̄ 实线强调色；标签写在线顶上
    auto drawVLine = [&](double dV, const QColor& col, Qt::PenStyle style, const QString& strLabel) {
        const double dX = toX(dV);                                             // 20261109 ZJH 横坐标
        painter.setPen(QPen(col, 1.2, style));                                 // 20261109 ZJH 线型与颜色
        painter.drawLine(QPointF(dX, rcPlot.top()), QPointF(dX, rcPlot.bottom()));   // 20261109 ZJH 整高
        const QRectF rcLabel(dX - 30.0, rcPlot.top() - kLabelPx, 60.0, kLabelPx);    // 20261109 ZJH 线顶上居中
        painter.drawText(rcLabel, Qt::AlignHCenter | Qt::AlignBottom, strLabel);      // 20261109 ZJH 标签
    };
    const QColor colSpec = bSpecOk ? t.colorNgText : t.colorWarnText;    // 20261109 ZJH 规格无效时用提示色（同页签的「规格无效」行）
    if (m_spec.hasLsl()) drawVLine(m_spec.dLsl, colSpec, Qt::DashLine, QStringLiteral("LSL"));   // 20261109 ZJH 下限
    if (m_spec.hasUsl()) drawVLine(m_spec.dUsl, colSpec, Qt::DashLine, QStringLiteral("USL"));   // 20261109 ZJH 上限
    drawVLine(m_hist.dMean, t.colorAccent, Qt::SolidLine, QStringLiteral("X̄"));                  // 20261109 ZJH 均值
    // 20261109 ZJH 横轴：底线 + 两端与中点的刻度字（次要字色）
    painter.setPen(QPen(t.colorBorder, 1.0));                                         // 20261109 ZJH 底线
    painter.drawLine(QPointF(rcPlot.left(), rcPlot.bottom()), QPointF(rcPlot.right(), rcPlot.bottom()));
    painter.setPen(t.colorTextDim);                                                   // 20261109 ZJH 刻度字
    const QRectF rcAxis(rcPlot.left(), rcPlot.bottom(), rcPlot.width(), kAxisPx);     // 20261109 ZJH 刻度字那一行
    painter.drawText(rcAxis, Qt::AlignLeft | Qt::AlignVCenter, axisText(dXMin + dPad));    // 20261109 ZJH 左端（去掉余量的数据端）
    painter.drawText(rcAxis, Qt::AlignHCenter | Qt::AlignVCenter, axisText((dXMin + dXMax) / 2.0));   // 20261109 ZJH 中点
    painter.drawText(rcAxis, Qt::AlignRight | Qt::AlignVCenter, axisText(dXMax - dPad));   // 20261109 ZJH 右端
}

}   // namespace quartz::ui
