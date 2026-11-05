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

namespace {
// 20261028 ZJH P3-z（设计 §6「UCL / CL / LCL 标签挪到右端」）：版面——原来左边留 38 px 给标签列、右边 6 px；标签挪到右端后左右对调
constexpr double kPlotEdgePx = 6.0;      // 20261028 ZJH 绘图区左边、上边留的边
constexpr double kPlotBottomPx = 16.0;   // 20261028 ZJH 绘图区下边留的边（同原来）
constexpr double kLabelColPx = 36.0;     // 20261028 ZJH 右端标签列宽（同原来左边那一列：放得下「UCL」「LSL」）
constexpr double kLabelGapPx = 4.0;      // 20261028 ZJH 绘图区右缘与标签列之间的空（限线画到绘图区右缘为止，不压标签）
constexpr double kLabelHalfH = 8.0;      // 20261028 ZJH 一个标签框的半高（框高 16，按避让后的纵坐标上下各 8）
}   // 20261028 ZJH namespace

// 20261028 ZJH 控制图版面（规则见头文件）：右边让出标签列与间隔，左、上、下各留边
SpcChartLayout spcChartLayout(const QRectF& rectWidget) {
    SpcChartLayout lay;   // 20261028 ZJH 输出
    lay.rectPlot = rectWidget.adjusted(kPlotEdgePx, kPlotEdgePx, -(kLabelColPx + kLabelGapPx), -kPlotBottomPx);   // 20261028 ZJH 右边让出标签列
    lay.rectLabelCol = QRectF(lay.rectPlot.right() + kLabelGapPx, rectWidget.top(), kLabelColPx, rectWidget.height());   // 20261028 ZJH 紧挨绘图区右边、整高
    return lay;   // 20261028 ZJH 交回版面
}

// 20261031 ZJH 构造：定最小高度并订阅主题
SpcChart::SpcChart(QWidget* pParent) : QWidget(pParent) {
    setMinimumHeight(110);  // 20261031 ZJH 控件最矮 110 像素，布局再挤也不压扁
    // 20260913 ZJH 订阅主题（U-09 的教训：不订阅就要重开窗口才跟随）
    connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens&) { update(); });
}

// 20261031 ZJH 换数据：序列、限线与画哪种图，存下后重画
void SpcChart::setData(const QVector<SpcPoint>& vecPoints, const SpcLimits& limits, bool bMovingRange) {
    m_vecPoints = vecPoints;  // 20261031 ZJH 存单值序列
    m_limits = limits;        // 20261031 ZJH 存限线
    m_bMovingRange = bMovingRange;  // 20261031 ZJH 记住画 I 图还是 MR 图
    update();                       // 20261031 ZJH 请求重画
}

// 20261031 ZJH 设规格上下限并重画
void SpcChart::setSpec(double dLsl, double dUsl) { m_dLsl = dLsl; m_dUsl = dUsl; update(); }
// 20261031 ZJH 设要标红的判异点下标并重画
void SpcChart::setViolationPoints(const QSet<int>& setIndices) { m_setViolations = setIndices; update(); }

// 20261031 ZJH 画整张控制图：背景、限线与标签、折线与点
void SpcChart::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    QPainter painter(this);    // 20261031 ZJH 在本控件上画
    painter.setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 开抗锯齿，折线和圆点更平滑
    painter.fillRect(rect(), t.colorPanel);               // 20261031 ZJH 先铺面板底色
    m_vecLabelRects.clear();   // 20261028 ZJH P3-z：这一次画之前清掉上一次的标签矩形（空数据 / 没限线时就是空的）

    // 20260913 ZJH MR 图的数据由单值序列现算：相邻两点差的绝对值，第一个点没有前驱故从第 2 点起
    QVector<double> vecY;
    if (m_bMovingRange) {  // 20261031 ZJH MR 图：数据取相邻两点差的绝对值
        for (int i = 1; i < m_vecPoints.size(); ++i) {  // 20261031 ZJH 从第 2 点起，每点与前一点比
            vecY.push_back(std::fabs(m_vecPoints[i].dValue - m_vecPoints[i - 1].dValue));  // 20261031 ZJH 移动极差
        }
    } else {  // 20261031 ZJH I 图：数据就是单值本身
        for (const SpcPoint& p : m_vecPoints) vecY.push_back(p.dValue);                    // 20261031 ZJH 逐点取单值
    }
    if (vecY.isEmpty()) {  // 20261031 ZJH 没有数据点时画空状态并结束
        // 20261028 ZJH P3-g（审核 V12）：原来居中一行灰字「暂无数据」，改成空状态（图标 + 标题 + 一行说明，同 EmptyState 的样子）
        paintEmptyState(painter, rect(), QString::fromLatin1(icons::kInbox), tr("暂无数据"), tr("这一项有了实测值之后画在这里"), devicePixelRatioF());   // 20261028 ZJH 整块居中
        return;            // 20261031 ZJH 空状态画完即返回
    }

    // 20260913 ZJH 纵轴范围：数据 + 限线 + 规格限三者的并集再留 8% 余量。
    // 只按数据取范围会让超限的点贴在边框上看不出"超了多少"
    double dMin = *std::min_element(vecY.begin(), vecY.end());
    double dMax = *std::max_element(vecY.begin(), vecY.end());  // 20261031 ZJH 数据最大值
    auto include = [&](double d) { dMin = std::min(dMin, d); dMax = std::max(dMax, d); };  // 20261031 ZJH 把某个值并进纵轴范围
    if (m_limits.bValid) {  // 20261031 ZJH 有限线时把限线也并进范围
        if (m_bMovingRange) { include(0.0); include(m_limits.dUclMr); }                    // 20261031 ZJH MR 图：0 和 MR 上限
        else { include(m_limits.dLclI); include(m_limits.dUclI); include(m_limits.dCenter); }  // 20261031 ZJH I 图：上下控制限与中心线
    }
    if (!m_bMovingRange) {  // 20261031 ZJH I 图才画规格限，MR 图不画
        if (!specUnlimited(m_dLsl)) include(m_dLsl);        // 20261031 ZJH 下规格限存在才并进范围
        if (!specUnlimited(m_dUsl)) include(m_dUsl);        // 20261031 ZJH 上规格限存在才并进范围
    }
    if (dMax - dMin < 1e-9) { dMax += 0.5; dMin -= 0.5; }   // 全同值：给一个可见的高度
    const double dPad = (dMax - dMin) * 0.08;               // 20261031 ZJH 上下各留 8% 余量
    dMin -= dPad; dMax += dPad;  // 20261031 ZJH 撑开范围

    // 20261028 ZJH P3-z：版面改走 spcChartLayout（标签列在右端），原来是 rect().adjusted(38, 6, -6, -16)（标签列在左边 36 px）
    const SpcChartLayout lay = spcChartLayout(QRectF(rect()));   // 20261028 ZJH 绘图区 + 右端标签列
    const QRectF rectPlot = lay.rectPlot;                         // 20261028 ZJH 折线与限线画在这里
    auto toY = [&](double dV) { return rectPlot.bottom() - (dV - dMin) / (dMax - dMin) * rectPlot.height(); };  // 20261031 ZJH 数值换算成纵坐标，值越大越靠上
    auto toX = [&](int i) {  // 20261031 ZJH 点下标换算成横坐标
        if (vecY.size() == 1) return rectPlot.center().x();       // 20261031 ZJH 只有一个点时放在正中
        return rectPlot.left() + rectPlot.width() * i / (vecY.size() - 1);  // 20261031 ZJH 多个点时在绘图区内等距铺开
    };

    // 20260913 ZJH 限线：中心线实线、控制限点划线、规格限虚线。三者视觉上必须能分开——
    // 操作员要一眼看出"超的是控制限（过程不稳）还是规格限（这件废了）"
    // 20261028 ZJH P3-f（审核 V16）：线照画，标签先攒起来、统一避让后再写——UCL / CL / LCL 靠得很近时三个标签挤在 36 px 宽的一列里互压（截图里叠成「UCX」）
    struct PendingLabel { double dY; QColor color; QString strText; };   // 20261028 ZJH 一个待写的标签：纵坐标、颜色、字
    QVector<PendingLabel> vecLabels;                  // 20261028 ZJH 攒起来的标签（画完线后统一避让再写）
    auto drawHLine = [&](double dV, const QColor& color, Qt::PenStyle style, const QString& strLabel) {  // 20261031 ZJH 画一条整宽水平线，标签先攒起来
        painter.setPen(QPen(color, 1.0, style));      // 20261031 ZJH 线的颜色与线型
        const double dY = toY(dV);                    // 20261031 ZJH 这条线的纵坐标
        painter.drawLine(QPointF(rectPlot.left(), dY), QPointF(rectPlot.right(), dY));                   // 20261031 ZJH 从绘图区左缘画到右缘
        vecLabels.push_back({dY, color, strLabel});   // 20261028 ZJH 标签稍后统一摆
    };
    if (m_limits.bValid) {  // 20261031 ZJH 有基线限线才画限线
        if (m_bMovingRange) {  // 20261031 ZJH MR 图只画中心线和上限
            drawHLine(m_limits.dMrBar, t.colorTextDim, Qt::SolidLine, QStringLiteral("MR̄"));  // 20261031 ZJH MR 图中心线，实线
            drawHLine(m_limits.dUclMr, t.colorAccent, Qt::DashDotLine, QStringLiteral("UCL"));  // 20261031 ZJH MR 图上控制限，点划线
        } else {               // 20261031 ZJH I 图画中心线、上下控制限与规格限
            drawHLine(m_limits.dCenter, t.colorTextDim, Qt::SolidLine, QStringLiteral("X̄"));   // 20261031 ZJH I 图中心线，实线
            drawHLine(m_limits.dUclI, t.colorAccent, Qt::DashDotLine, QStringLiteral("UCL"));   // 20261031 ZJH I 图上控制限，点划线
            drawHLine(m_limits.dLclI, t.colorAccent, Qt::DashDotLine, QStringLiteral("LCL"));   // 20261031 ZJH I 图下控制限，点划线
            // 20261031 ZJH 上规格限存在才画，虚线，用 NG 文字色
            if (!specUnlimited(m_dUsl)) drawHLine(m_dUsl, t.colorNgText, Qt::DashLine, QStringLiteral("USL"));
            // 20261031 ZJH 下规格限存在才画，虚线，用 NG 文字色
            if (!specUnlimited(m_dLsl)) drawHLine(m_dLsl, t.colorNgText, Qt::DashLine, QStringLiteral("LSL"));
        }
    }
    // 20261028 ZJH P3-f：标签按纵坐标排开（相邻至少一行字高），再写在左边那一列
    // 20261028 ZJH P3-z（设计 §6）：写在右端标签列里、左对齐（紧挨限线的右端，眼睛顺着线就读到名字）；避让照旧
    if (!vecLabels.isEmpty()) {   // 20261028 ZJH 有限线才有标签
        std::sort(vecLabels.begin(), vecLabels.end(), [](const PendingLabel& a, const PendingLabel& b) { return a.dY < b.dY; });      // 20261028 ZJH 按纵坐标从上到下排序
        QVector<double> vecYs;    // 20261028 ZJH 排好序的纵坐标
        for (const PendingLabel& lb : vecLabels) vecYs.push_back(lb.dY);                           // 20261028 ZJH 抽出纵坐标
        const QVector<double> vecSpread = spreadLabelYs(vecYs, painter.fontMetrics().height(), 0.0, height());                        // 20261028 ZJH 避让后的纵坐标（相邻至少一行字高）
        for (int i = 0; i < vecLabels.size(); ++i) {   // 20261028 ZJH 逐个写标签
            painter.setPen(vecLabels[i].color);        // 20261028 ZJH 标签字色同它那条线
            const QRectF rectLabel(lay.rectLabelCol.left(), vecSpread[i] - kLabelHalfH, lay.rectLabelCol.width(), 2 * kLabelHalfH);   // 20261028 ZJH 右端那一列里的一格
            painter.drawText(rectLabel, Qt::AlignLeft | Qt::AlignVCenter, vecLabels[i].strText);   // 20261028 ZJH 原来是左边 0..36 那一列、右对齐
            m_vecLabelRects.push_back(rectLabel);   // 20261028 ZJH 记下（用例核位置）
        }
    }

    // 20260913 ZJH 折线 + 点。命中判异的点（按下标标记）标红并画大一点——那是操作员唯一需要注意的东西
    QPolygonF poly;
    for (int i = 0; i < vecY.size(); ++i) poly.push_back(QPointF(toX(i), toY(vecY[i])));  // 20261031 ZJH 每个数据点换算成画布坐标
    // 20261028 ZJH P3-f（审核 V16）：数据线改强调色 1.8 px（原来主色 1.2 px，对面板只有 2.5:1）
    painter.setPen(QPen(t.colorAccent, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawPolyline(poly);  // 20261031 ZJH 画折线
    for (int i = 0; i < vecY.size(); ++i) {  // 20261031 ZJH 逐点画圆点
        // 20260913 ZJH 按下标判断是否标红：I 图这一路 i 就是 setData 所给序列（m_vecPoints）的下标，
        // 与调用方（SpcPanel）传来的下标口径一致；MR 图本来就传空集合，这里的 i 是否偏移一位无影响
        const bool bBad = m_setViolations.contains(i);
        painter.setPen(Qt::NoPen);  // 20261031 ZJH 圆点不描边
        painter.setBrush(bBad ? t.colorNgText : t.colorAccent);   // 20261028 ZJH P3-f：点同线色；判异点用面板上读得清的 NG 文字色
        painter.drawEllipse(poly[i], bBad ? 3.5 : 1.8, bBad ? 3.5 : 1.8);  // 20261031 ZJH 判异点画大，普通点画小
    }
}

// 20261028 ZJH P3-f：标签避让（纯函数）——按原纵坐标排好序的一串标签，相邻至少 dGap；先往下推开，再整体收进 [dTop, dBottom]
QVector<double> spreadLabelYs(const QVector<double>& vecSortedY, double dGap, double dTop, double dBottom) {
    QVector<double> vec = vecSortedY;   // 20261028 ZJH 输出（拷一份再改）
    for (qsizetype i = 1; i < vec.size(); ++i)                        // 20261028 ZJH 从第二个起逐个看与上一个的距离
        if (vec[i] - vec[i - 1] < dGap) vec[i] = vec[i - 1] + dGap;   // 20261028 ZJH 挨太近：往下推
    if (!vec.isEmpty() && vec.last() > dBottom - dGap / 2) {          // 20261028 ZJH 推出了底：整串往上收
        vec.last() = dBottom - dGap / 2;                              // 20261028 ZJH 最后一个收到底边以内
        for (qsizetype i = vec.size() - 2; i >= 0; --i)               // 20261028 ZJH 从倒数第二个往上逐个看
            if (vec[i + 1] - vec[i] < dGap) vec[i] = vec[i + 1] - dGap;   // 20261028 ZJH 挨太近：往上推
    }
    if (!vec.isEmpty() && vec.first() < dTop + dGap / 2) {            // 20261028 ZJH 收过了顶：从顶往下再排一次（空间实在不够时允许出底）
        vec.first() = dTop + dGap / 2;   // 20261028 ZJH 第一个放到顶边以内
        for (int i = 1; i < vec.size(); ++i)                          // 20261028 ZJH 从第二个起逐个看
            if (vec[i] - vec[i - 1] < dGap) vec[i] = vec[i - 1] + dGap;   // 20261028 ZJH 挨太近：往下推
    }
    return vec;                          // 20261028 ZJH 交回避让后的纵坐标
}

}
