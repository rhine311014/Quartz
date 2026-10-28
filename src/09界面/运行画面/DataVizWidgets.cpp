// 20261019 ZJH Q14e-T3：见 DataVizWidgets.h 头注
#include "DataVizWidgets.h"
#include "Theme.h"        // 20261019 ZJH 空颜色跟主题；主题切换时重画
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：paintEmptyState（自绘控件里的空状态）
#include "UiGeometry.h"   // 20261019 ZJH 背景图按设计像素映射到宿主（uiMapRect）

#include <QCoreApplication>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QFontMetrics>
#include <QHelpEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>   // 20261019 ZJH std::max / std::min
#include <cmath>       // 20261019 ZJH std::isfinite

namespace quartz::ui {

namespace {

// 20261019 ZJH 属性里的颜色：合法的用它，空或认不出用缺省（同 DesignWidgets）
QColor colorOr(const QString& str, const QColor& def) {
    const QColor c(str);   // 20261019 ZJH 空串构造出无效色
    return (!str.isEmpty() && c.isValid()) ? c : def;   // 20261019 ZJH 要用的颜色
}

// 20261019 ZJH 对齐属性 → Qt 对齐（竖直一律居中）
int alignOf(const QString& str) {
    if (str == QLatin1String("center")) return Qt::AlignHCenter | Qt::AlignVCenter;   // 20261019 ZJH 居中
    if (str == QLatin1String("right")) return Qt::AlignRight | Qt::AlignVCenter;      // 20261019 ZJH 靠右
    return Qt::AlignLeft | Qt::AlignVCenter;   // 20261019 ZJH 靠左（缺省）
}

// 20261019 ZJH 数字写成刻度字（去掉多余的 0）
QString tickText(double d) {
    return QString::number(d, 'g', 6);   // 20261019 ZJH 六位有效数字
}

}  // namespace

// ============================================================================ 表格

// 20261019 ZJH 表格：接主题
TableWidget::TableWidget(QWidget* pParent) : QWidget(pParent) {
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 颜色跟主题时，换主题要重画
    m_vecShown.resize(m_nRows * m_nCols);   // 20261019 ZJH 缺省格子
}

// 20261019 ZJH 表格按属性重配
void TableWidget::configure(const QVariantMap& mapProps) {
    m_nRows = qBound(1, mapProps.value(QStringLiteral("rows"), 2).toInt(), 50);   // 20261019 ZJH 行数（属性已收拾过，这里兜底）
    m_nCols = qBound(1, mapProps.value(QStringLiteral("cols"), 3).toInt(), 20);   // 20261019 ZJH 列数
    m_bVertical = mapProps.value(QStringLiteral("orientation")).toString() == QLatin1String("vertical");   // 20261019 ZJH 排列
    m_bHeader = mapProps.value(QStringLiteral("header"), true).toBool();   // 20261019 ZJH 首行表头
    m_nFontPt = qBound(6, mapProps.value(QStringLiteral("fontPt"), 12).toInt(), 72);   // 20261019 ZJH 字号
    m_nAlign = alignOf(mapProps.value(QStringLiteral("align")).toString());   // 20261019 ZJH 对齐
    m_nDecimals = qBound(0, mapProps.value(QStringLiteral("decimals"), 2).toInt(), 6);   // 20261019 ZJH 小数位
    m_strHeaderBg = mapProps.value(QStringLiteral("headerBg")).toString();   // 20261019 ZJH 表头底色
    m_strHeaderColor = mapProps.value(QStringLiteral("headerColor")).toString();   // 20261019 ZJH 表头字色
    m_strBg = mapProps.value(QStringLiteral("background")).toString();   // 20261019 ZJH 表体底色
    m_strColor = mapProps.value(QStringLiteral("color")).toString();   // 20261019 ZJH 表体字色
    m_strGridColor = mapProps.value(QStringLiteral("gridColor")).toString();   // 20261019 ZJH 格线色
    m_vecCells = uiTableCellsFromProp(mapProps.value(QStringLiteral("cells")), m_nRows, m_nCols);   // 20261019 ZJH 单元格（出界的丢）
    // 20261019 ZJH 先按固定文字显示；连了开放项的格子显示「〈名字〉」（值来之前与设计页预览同 Q14c 标签）
    m_vecShown = uiTableFill(m_nRows, m_nCols, m_bVertical, m_vecCells, {});   // 20261019 ZJH 没有值：连了的是「—」
    for (const UiTableCell& c : m_vecCells) {   // 20261019 ZJH 连了开放项的
        if (!c.strExpose.isEmpty()) m_vecShown[c.nRow * m_nCols + c.nCol].strText = QStringLiteral("〈%1〉").arg(c.strExpose);   // 20261019 ZJH 名字（符号，i18n: skip）
    }
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 连到的开放项名（见头文件）
QStringList TableWidget::exposeNames() const {
    QStringList lst;   // 20261019 ZJH 结果
    for (const UiTableCell& c : m_vecCells) {   // 20261019 ZJH 按先后
        if (!c.strExpose.isEmpty() && !lst.contains(c.strExpose)) lst << c.strExpose;   // 20261019 ZJH 去重
    }
    return lst;   // 20261019 ZJH 交回
}

// 20261019 ZJH 交每格此刻显示的（见头文件）
void TableWidget::setShown(const QVector<UiTableShown>& vecShown) {
    if (vecShown.size() != m_vecShown.size() || vecShown == m_vecShown) return;   // 20261019 ZJH 格数不对（防御）/ 没变：不重画（每件都会交）
    m_vecShown = vecShown;   // 20261019 ZJH 换上
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 一格此刻显示的（见头文件）
UiTableShown TableWidget::shownAt(int nRow, int nCol) const {
    if (nRow < 0 || nRow >= m_nRows || nCol < 0 || nCol >= m_nCols) return {};   // 20261019 ZJH 出界
    return m_vecShown.value(nRow * m_nCols + nCol);   // 20261019 ZJH 行优先
}

// 20261019 ZJH 一格的矩形（见头文件）
QRect TableWidget::cellRect(int nRow, int nCol) const {
    const int x0 = width() * nCol / m_nCols;   // 20261019 ZJH 左（整数均分：最后一格补齐到右边）
    const int x1 = width() * (nCol + 1) / m_nCols;   // 20261019 ZJH 右
    const int y0 = height() * nRow / m_nRows;   // 20261019 ZJH 上
    const int y1 = height() * (nRow + 1) / m_nRows;   // 20261019 ZJH 下
    return QRect(x0, y0, x1 - x0, y1 - y0);   // 20261019 ZJH 这一格
}

// 20261019 ZJH 表格：底色、表头、格线、字
void TableWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);   // 20261019 ZJH 在本部件上画
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    painter.fillRect(rect(), colorOr(m_strBg, t.colorPanel));   // 20261019 ZJH 表体底色
    QFont font(t.strFontFamily, m_nFontPt);   // 20261019 ZJH 主题字体 + 字号
    const QFontMetrics fm(font);   // 20261019 ZJH 量字（省略用）
    for (int r = 0; r < m_nRows; ++r) {   // 20261019 ZJH 逐行
        const bool bHead = m_bHeader && r == 0;   // 20261019 ZJH 表头行
        if (bHead) {   // 20261019 ZJH 表头底色
            const QRect rcRow(0, cellRect(0, 0).top(), width(), cellRect(0, 0).height());   // 20261019 ZJH 整行
            painter.fillRect(rcRow, colorOr(m_strHeaderBg, t.colorPrimary));   // 20261019 ZJH 填
        }
        font.setBold(bHead);   // 20261019 ZJH 表头加粗
        painter.setFont(font);   // 20261019 ZJH 用这个字体
        painter.setPen(bHead ? colorOr(m_strHeaderColor, t.colorOnAccent) : colorOr(m_strColor, t.colorText));   // 20261019 ZJH 字色
        for (int c = 0; c < m_nCols; ++c) {   // 20261019 ZJH 逐格
            const QRect rcText = cellRect(r, c).adjusted(4, 0, -4, 0);   // 20261019 ZJH 左右留 4 px
            const QString strShown = fm.elidedText(m_vecShown.value(r * m_nCols + c).strText, Qt::ElideRight, std::max(0, rcText.width()));   // 20261019 ZJH 放不下省略（同 MERLIC 的「…」）
            painter.drawText(rcText, m_nAlign, strShown);   // 20261019 ZJH 画
        }
    }
    painter.setPen(QPen(colorOr(m_strGridColor, t.colorBorder), 1));   // 20261019 ZJH 格线
    for (int r = 1; r < m_nRows; ++r) painter.drawLine(0, cellRect(r, 0).top(), width(), cellRect(r, 0).top());   // 20261019 ZJH 横线
    for (int c = 1; c < m_nCols; ++c) painter.drawLine(cellRect(0, c).left(), 0, cellRect(0, c).left(), height());   // 20261019 ZJH 竖线
    painter.setBrush(Qt::NoBrush);   // 20261019 ZJH 外框不填
    painter.drawRect(rect().adjusted(0, 0, -1, -1));   // 20261019 ZJH 外框
}

// 20261019 ZJH 悬停：鼠标下那一格的提示（见头文件）
bool TableWidget::event(QEvent* pEvent) {
    if (pEvent->type() == QEvent::ToolTip) {   // 20261019 ZJH 要悬停提示
        const auto* pHelp = static_cast<QHelpEvent*>(pEvent);   // 20261019 ZJH 鼠标位置
        for (int r = 0; r < m_nRows; ++r) {   // 20261019 ZJH 找鼠标下那一格
            for (int c = 0; c < m_nCols; ++c) {   // 20261019 ZJH 同上
                if (!cellRect(r, c).contains(pHelp->pos())) continue;   // 20261019 ZJH 不是这一格
                const QString strTip = m_vecShown.value(r * m_nCols + c).strTip;   // 20261019 ZJH 这一格的提示
                if (strTip.isEmpty()) QToolTip::hideText();   // 20261019 ZJH 没有：不显示
                else QToolTip::showText(pHelp->globalPos(), strTip, this, cellRect(r, c));   // 20261019 ZJH 显示
                return true;   // 20261019 ZJH 处理了
            }
        }
        QToolTip::hideText();   // 20261019 ZJH 不在格子上
        return true;   // 20261019 ZJH 处理了
    }
    return QWidget::event(pEvent);   // 20261019 ZJH 其余照常
}

// ============================================================================ 函数图

// 20261019 ZJH 函数图：接主题
FunctionPlotWidget::FunctionPlotWidget(QWidget* pParent) : QWidget(pParent) {
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 颜色跟主题时，换主题要重画
    for (int i = 0; i < kMaxCurves; ++i) { m_lstExposes << QString(); m_lstColors << QString(); }   // 20261019 ZJH 4 条空曲线
    m_vecCurves.resize(kMaxCurves);   // 20261019 ZJH 4 条空序列
}

// 20261019 ZJH 函数图按属性重配
void FunctionPlotWidget::configure(const QVariantMap& mapProps) {
    for (int i = 0; i < kMaxCurves; ++i) {   // 20261019 ZJH 4 条曲线
        m_lstExposes[i] = mapProps.value(QStringLiteral("curve%1").arg(i + 1)).toString().trimmed();   // 20261019 ZJH 连的开放项
        m_lstColors[i] = mapProps.value(QStringLiteral("color%1").arg(i + 1)).toString();   // 20261019 ZJH 颜色
    }
    m_eSource = mapProps.value(QStringLiteral("source")).toString() == QLatin1String("values") ? Source::Values : Source::History;   // 20261019 ZJH 数据来源
    m_nCount = qBound(10, mapProps.value(QStringLiteral("count"), 100).toInt(), ExposeTrendStore::kMaxCapacity);   // 20261019 ZJH N
    m_bAutoY = mapProps.value(QStringLiteral("autoY"), true).toBool();   // 20261019 ZJH 自动量程
    m_dYMin = mapProps.value(QStringLiteral("yMin"), 0.0).toDouble();   // 20261019 ZJH 固定量程下
    m_dYMax = mapProps.value(QStringLiteral("yMax"), 100.0).toDouble();   // 20261019 ZJH 固定量程上
    m_bLimits = mapProps.value(QStringLiteral("limits"), false).toBool();   // 20261019 ZJH 显示边界
    m_dLower = mapProps.value(QStringLiteral("lower"), 0.0).toDouble();   // 20261019 ZJH 下边界
    m_dUpper = mapProps.value(QStringLiteral("upper"), 100.0).toDouble();   // 20261019 ZJH 上边界
    m_strLowerLabel = mapProps.value(QStringLiteral("lowerLabel")).toString();   // 20261019 ZJH 下边界标签（用户写的；Q14g：运行画面交进来的已套过译文）
    m_strUpperLabel = mapProps.value(QStringLiteral("upperLabel")).toString();   // 20261019 ZJH 上边界标签
    m_strTitle = mapProps.value(QStringLiteral("title")).toString();   // 20261019 ZJH 标题
    m_strXLabel = mapProps.value(QStringLiteral("xLabel")).toString();   // 20261019 ZJH X 轴标签
    m_strYLabel = mapProps.value(QStringLiteral("yLabel")).toString();   // 20261019 ZJH Y 轴标签
    m_nFontPt = qBound(6, mapProps.value(QStringLiteral("fontPt"), 10).toInt(), 40);   // 20261019 ZJH 字号
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 交曲线的值（见头文件）
void FunctionPlotWidget::setSeries(const QVector<QVector<double>>& vecCurves) {
    QVector<QVector<double>> vec = vecCurves;   // 20261019 ZJH 补齐 / 截到 4 条
    vec.resize(kMaxCurves);   // 20261019 ZJH 同上
    bool bSame = true;   // 20261019 ZJH 和现在的一样（NaN 与 NaN 算一样：断线没变）
    for (int i = 0; i < kMaxCurves && bSame; ++i) {   // 20261019 ZJH 逐条比
        if (vec.at(i).size() != m_vecCurves.at(i).size()) { bSame = false; break; }   // 20261019 ZJH 长度不同
        for (int k = 0; k < vec.at(i).size(); ++k) {   // 20261019 ZJH 逐点
            const double a = vec.at(i).at(k);   // 20261019 ZJH 新
            const double b = m_vecCurves.at(i).at(k);   // 20261019 ZJH 旧
            if (!(a == b || (std::isnan(a) && std::isnan(b)))) { bSame = false; break; }   // 20261019 ZJH 不同
        }
    }
    if (bSame) return;   // 20261019 ZJH 没变：不重画
    m_vecCurves = vec;   // 20261019 ZJH 换上
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 悬停（见头文件）
void FunctionPlotWidget::setNote(const QString& strNote) {
    if (toolTip() != strNote) setToolTip(strNote);   // 20261019 ZJH 变了才设
}

// 20261019 ZJH 此刻的 Y 量程（见头文件）
UiPlotRange FunctionPlotWidget::range() const {
    return uiPlotRange(m_vecCurves, m_bAutoY, m_dYMin, m_dYMax, m_bLimits, m_dLower, m_dUpper);   // 20261019 ZJH 纯函数
}

// 20261019 ZJH 画不画图例（见头文件）
bool FunctionPlotWidget::legendShown() const {
    int n = 0;   // 20261019 ZJH 连了开放项的曲线条数
    for (const QString& str : m_lstExposes) n += str.isEmpty() ? 0 : 1;   // 20261019 ZJH 数
    return n >= 2;   // 20261019 ZJH 两条以上
}

// 20261019 ZJH 第 i 条曲线的颜色
QColor FunctionPlotWidget::curveColor(int i) const {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    const QColor arrDef[kMaxCurves] = {t.colorPrimary, t.colorAccent, t.colorOkText, t.colorWarnText};   // 20261019 ZJH 按序的缺省色
    return colorOr(m_lstColors.value(i), arrDef[std::clamp(i, 0, kMaxCurves - 1)]);   // 20261019 ZJH 属性色 / 缺省
}

// 20261019 ZJH 函数图：标题、坐标、网格、边界带、曲线、图例
void FunctionPlotWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);   // 20261019 ZJH 在本部件上画
    painter.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 曲线抗锯齿
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    painter.fillRect(rect(), t.colorPanel);   // 20261019 ZJH 底色（同 SpcChart）
    QFont font(t.strFontFamily, m_nFontPt);   // 20261019 ZJH 字体
    painter.setFont(font);   // 20261019 ZJH 用它
    const QFontMetrics fm(font);   // 20261019 ZJH 量字
    const int nLine = fm.height();   // 20261019 ZJH 一行字高
    const UiPlotRange r = range();   // 20261019 ZJH Y 量程
    const QVector<double> vecYTicks = uiNiceTicks(r.dMin, r.dMax, std::max(2, height() / (nLine * 3)));   // 20261019 ZJH Y 刻度（按高度定个数）
    int nYTickW = 0;   // 20261019 ZJH Y 刻度字最宽
    for (double d : vecYTicks) nYTickW = std::max(nYTickW, fm.horizontalAdvance(tickText(d)));   // 20261019 ZJH 量
    const int nLeft = 6 + (m_strYLabel.isEmpty() ? 0 : nLine + 4) + nYTickW + 6;   // 20261019 ZJH 左边留：Y 轴标签（竖排）+ 刻度字
    const int nTop = 6 + (m_strTitle.isEmpty() ? 0 : nLine + 4);   // 20261019 ZJH 上边留：标题
    const int nBottom = 6 + nLine + 4 + (m_strXLabel.isEmpty() ? 0 : nLine + 2);   // 20261019 ZJH 下边留：X 刻度字 + X 轴标签
    const QRect rcPlot(nLeft, nTop, std::max(1, width() - nLeft - 12), std::max(1, height() - nTop - nBottom));   // 20261019 ZJH 画曲线的区域
    const auto yOf = [&](double d) { return rcPlot.bottom() - (d - r.dMin) / (r.dMax - r.dMin) * rcPlot.height(); };   // 20261019 ZJH 值 → 纵坐标
    if (!m_strTitle.isEmpty()) {   // 20261019 ZJH 标题
        painter.setPen(t.colorText);   // 20261019 ZJH 字色
        painter.drawText(QRect(0, 4, width(), nLine), Qt::AlignHCenter | Qt::AlignVCenter, fm.elidedText(m_strTitle, Qt::ElideRight, width() - 8));   // 20261019 ZJH 居中
    }
    // 20261019 ZJH 横轴：点数（最多那条曲线的长度）
    int nPoints = 0;   // 20261019 ZJH 点数
    for (const QVector<double>& vec : m_vecCurves) nPoints = std::max(nPoints, static_cast<int>(vec.size()));   // 20261019 ZJH 最长的
    const int nXCount = m_eSource == Source::History ? std::max(nPoints, m_nCount) : std::max(nPoints, 2);   // 20261019 ZJH 横轴格数：最近 N 件按 N 铺满（新的在右），多个值按点数
    const auto xOf = [&](double i) { return rcPlot.left() + (nXCount <= 1 ? 0.0 : i / (nXCount - 1) * rcPlot.width()); };   // 20261019 ZJH 下标 → 横坐标
    // 20261019 ZJH 上下边界之间的浅色带（同 MERLIC 截图）
    if (m_bLimits) {
        const double y0 = std::clamp(yOf(std::max(m_dLower, m_dUpper)), static_cast<double>(rcPlot.top()), static_cast<double>(rcPlot.bottom()));   // 20261019 ZJH 上边界（夹进区域）
        const double y1 = std::clamp(yOf(std::min(m_dLower, m_dUpper)), static_cast<double>(rcPlot.top()), static_cast<double>(rcPlot.bottom()));   // 20261019 ZJH 下边界
        QColor band = t.colorOk;   // 20261019 ZJH 带色：OK 色淡一层
        band.setAlpha(40);   // 20261019 ZJH 浅
        painter.fillRect(QRectF(rcPlot.left(), y0, rcPlot.width(), y1 - y0), band);   // 20261019 ZJH 填带
    }
    // 20261019 ZJH 网格与 Y 刻度
    QColor colGrid = t.colorTextDim;   // 20261019 ZJH 网格色（同 ProfileChart）
    colGrid.setAlpha(80);   // 20261019 ZJH 淡
    for (double d : vecYTicks) {   // 20261019 ZJH 每个 Y 刻度
        const double y = yOf(d);   // 20261019 ZJH 纵坐标
        painter.setPen(QPen(colGrid, 1));   // 20261019 ZJH 网格线
        painter.drawLine(QPointF(rcPlot.left(), y), QPointF(rcPlot.right(), y));   // 20261019 ZJH 横线
        painter.setPen(t.colorTextDim);   // 20261019 ZJH 刻度字
        painter.drawText(QRectF(rcPlot.left() - nYTickW - 6, y - nLine / 2.0, nYTickW, nLine), Qt::AlignRight | Qt::AlignVCenter, tickText(d));   // 20261019 ZJH 右对齐
    }
    const QVector<double> vecXTicks = uiNiceTicks(m_eSource == Source::History ? 1 : 0, m_eSource == Source::History ? nXCount : nXCount - 1, std::max(2, rcPlot.width() / 80), 1.0);   // 20261019 ZJH X 刻度（件序从 1、下标从 0；评审 A：步长至少 1）
    m_vecXTicks = vecXTicks;   // 20261019 ZJH Q14e 变异 W12：记下（只给用例核）
    for (double d : vecXTicks) {   // 20261019 ZJH 每个 X 刻度
        const double x = xOf(m_eSource == Source::History ? d - 1 : d);   // 20261019 ZJH 横坐标
        painter.setPen(QPen(colGrid, 1));   // 20261019 ZJH 竖网格线（同 MERLIC「显示垂直刻度线」）
        painter.drawLine(QPointF(x, rcPlot.top()), QPointF(x, rcPlot.bottom()));   // 20261019 ZJH 竖线
        painter.setPen(t.colorTextDim);   // 20261019 ZJH 刻度字
        painter.drawText(QRectF(x - 40, rcPlot.bottom() + 4, 80, nLine), Qt::AlignHCenter | Qt::AlignTop, tickText(d));   // 20261019 ZJH 居中
    }
    painter.setPen(QPen(t.colorBorder, 1));   // 20261019 ZJH 坐标框
    painter.drawRect(rcPlot);   // 20261019 ZJH 框
    if (!m_strXLabel.isEmpty()) {   // 20261019 ZJH X 轴标签
        painter.setPen(t.colorText);   // 20261019 ZJH 字色
        painter.drawText(QRect(rcPlot.left(), rcPlot.bottom() + 4 + nLine, rcPlot.width(), nLine + 2), Qt::AlignHCenter | Qt::AlignVCenter, fm.elidedText(m_strXLabel, Qt::ElideRight, rcPlot.width()));   // 20261019 ZJH 居中
    }
    if (!m_strYLabel.isEmpty()) {   // 20261019 ZJH Y 轴标签（竖排：旋转 -90°）
        painter.save();   // 20261019 ZJH 存状态
        painter.translate(6 + nLine / 2.0, rcPlot.center().y());   // 20261019 ZJH 移到左边中间
        painter.rotate(-90);   // 20261019 ZJH 转
        painter.setPen(t.colorText);   // 20261019 ZJH 字色
        painter.drawText(QRectF(-rcPlot.height() / 2.0, -nLine / 2.0, rcPlot.height(), nLine), Qt::AlignHCenter | Qt::AlignVCenter, fm.elidedText(m_strYLabel, Qt::ElideRight, rcPlot.height()));   // 20261019 ZJH 居中
        painter.restore();   // 20261019 ZJH 还原
    }
    painter.save();   // 20261019 ZJH 曲线与边界线只画在区域里
    painter.setClipRect(rcPlot.adjusted(-1, -1, 1, 1));   // 20261019 ZJH 剪
    if (m_bLimits) {   // 20261019 ZJH 上下边界线 + 标签
        for (int k = 0; k < 2; ++k) {   // 20261019 ZJH 下、上
            const double dV = k == 0 ? m_dLower : m_dUpper;   // 20261019 ZJH 值
            const QString& strLbl = k == 0 ? m_strLowerLabel : m_strUpperLabel;   // 20261019 ZJH 标签
            const double y = yOf(dV);   // 20261019 ZJH 纵坐标
            painter.setPen(QPen(t.colorNgText, 1, Qt::DashLine));   // 20261019 ZJH 虚线（同 SpcChart 规格限）
            painter.drawLine(QPointF(rcPlot.left(), y), QPointF(rcPlot.right(), y));   // 20261019 ZJH 线
            if (!strLbl.isEmpty()) painter.drawText(QRectF(rcPlot.left() + 4, k == 0 ? y + 1 : y - nLine - 1, rcPlot.width() - 8, nLine), Qt::AlignLeft | Qt::AlignVCenter, strLbl);   // 20261019 ZJH 线上 / 线下写字
        }
    }
    for (int i = 0; i < kMaxCurves; ++i) {   // 20261019 ZJH 每条曲线
        const QVector<double>& vec = m_vecCurves.at(i);   // 20261019 ZJH 值
        if (vec.isEmpty()) continue;   // 20261019 ZJH 空
        const int nShift = m_eSource == Source::History ? nXCount - static_cast<int>(vec.size()) : 0;   // 20261019 ZJH 最近 N 件：靠右（新的在最右）
        painter.setPen(QPen(curveColor(i), 1.6));   // 20261019 ZJH 线
        QPainterPath path;   // 20261019 ZJH 折线（NaN 断开）
        bool bPen = false;   // 20261019 ZJH 笔落着
        for (int k = 0; k < vec.size(); ++k) {   // 20261019 ZJH 逐点
            const double d = vec.at(k);   // 20261019 ZJH 值
            if (!std::isfinite(d)) { bPen = false; continue; }   // 20261019 ZJH 断线
            const QPointF pt(xOf(k + nShift), yOf(d));   // 20261019 ZJH 点
            if (bPen) path.lineTo(pt); else path.moveTo(pt);   // 20261019 ZJH 连 / 起笔
            bPen = true;   // 20261019 ZJH 落笔
        }
        painter.drawPath(path);   // 20261019 ZJH 画
        if (vec.size() <= 60) {   // 20261019 ZJH 点不多时画点（单个孤立点也看得见）
            painter.setBrush(curveColor(i));   // 20261019 ZJH 实心
            for (int k = 0; k < vec.size(); ++k) if (std::isfinite(vec.at(k))) painter.drawEllipse(QPointF(xOf(k + nShift), yOf(vec.at(k))), 2.0, 2.0);   // 20261019 ZJH 点
            painter.setBrush(Qt::NoBrush);   // 20261019 ZJH 还原
        }
    }
    painter.restore();   // 20261019 ZJH 去掉剪裁
    if (legendShown()) {   // 20261019 ZJH 图例（右上角：色块 + 开放项名）
        int y = rcPlot.top() + 4;   // 20261019 ZJH 从上往下
        for (int i = 0; i < kMaxCurves; ++i) {   // 20261019 ZJH 每条连了的曲线
            if (m_lstExposes.at(i).isEmpty()) continue;   // 20261019 ZJH 没连
            const QString str = m_lstExposes.at(i);   // 20261019 ZJH 名字（用户起的，是数据）
            const int nW = fm.horizontalAdvance(str);   // 20261019 ZJH 字宽
            const QRect rcItem(rcPlot.right() - nW - 22, y, nW + 18, nLine);   // 20261019 ZJH 这一行
            painter.fillRect(QRect(rcItem.left(), rcItem.center().y() - 1, 12, 3), curveColor(i));   // 20261019 ZJH 色块
            painter.setPen(t.colorText);   // 20261019 ZJH 字色
            painter.drawText(rcItem.adjusted(16, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, str);   // 20261019 ZJH 名字
            y += nLine;   // 20261019 ZJH 下一行
        }
    }
}

// ============================================================================ 图片框

// 20261019 ZJH 图片框：接主题（找不到时的虚线框色）
PictureBoxWidget::PictureBoxWidget(QWidget* pParent) : QWidget(pParent) {
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 换主题重画
}

// 20261019 ZJH 图片框按属性重配
void PictureBoxWidget::configure(const QVariantMap& mapProps, const QString& strRecipesRoot) {
    const QString strFit = mapProps.value(QStringLiteral("fit")).toString();   // 20261019 ZJH 缩放方式
    m_eFit = strFit == QLatin1String("stretch") ? Fit::Stretch : strFit == QLatin1String("original") ? Fit::Original : Fit::Keep;   // 20261019 ZJH 缺省保持比例
    const QString strPath = uiImagePath(mapProps.value(QStringLiteral("image")).toString(), strRecipesRoot);   // 20261019 ZJH 绝对路径
    if (strPath != m_strPath || (m_pix.isNull() && !strPath.isEmpty())) {   // 20261019 ZJH 换了图才重读；评审 A：上次读不出的再试（文件后来才到位）
        m_strPath = strPath;   // 20261019 ZJH 记下
        m_pix = strPath.isEmpty() ? QPixmap() : QPixmap(strPath);   // 20261019 ZJH 读（读不出是空）
    }
    m_bMissing = !m_strPath.isEmpty() && m_pix.isNull();   // 20261019 ZJH 有路径但读不出
    setToolTip(m_bMissing ? QCoreApplication::translate("quartz::ui::DataViz", "找不到图片「%1」").arg(QDir::toNativeSeparators(m_strPath)) : QString());   // 20261019 ZJH 悬停给路径
    m_szScaledFor = QSize();   // 20261019 ZJH 缩放方式可能变了：重缩（上面换图时那一句并进这里）
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 图此刻画在哪（见头文件）
QRect PictureBoxWidget::imageRect() const {
    if (m_pix.isNull()) return QRect();   // 20261019 ZJH 没图
    const QSize szPix = m_pix.deviceIndependentSize().toSize();   // 20261019 ZJH 原图尺寸（逻辑像素）
    QSize sz = szPix;   // 20261019 ZJH 画的尺寸
    if (m_eFit == Fit::Stretch) sz = size();   // 20261019 ZJH 拉伸：铺满
    else if (m_eFit == Fit::Keep) sz = szPix.scaled(size(), Qt::KeepAspectRatio);   // 20261019 ZJH 保持比例：放得下的最大
    return QRect(QPoint((width() - sz.width()) / 2, (height() - sz.height()) / 2), sz);   // 20261019 ZJH 居中（原尺寸放不下时两边一样裁）
}

// 20261019 ZJH 图片框：画图 / 找不到的虚线框
void PictureBoxWidget::paintEvent(QPaintEvent*) {
    QPainter painter(this);   // 20261019 ZJH 在本部件上画
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    if (m_bMissing) {   // 20261019 ZJH 找不到
        painter.setPen(QPen(t.colorTextDim, 1, Qt::DashLine));   // 20261019 ZJH 虚线
        painter.drawRect(rect().adjusted(0, 0, -1, -1));   // 20261019 ZJH 框
        // 20261019 ZJH 说；20261028 ZJH P3-g（审核 V12）：原来居中一行字，改成空状态（图标 + 标题；小框里放不下图标时只写字）
        paintEmptyState(painter, rect(), QString::fromLatin1(icons::kEmptyImage), QCoreApplication::translate("quartz::ui::DataViz", "找不到图片"), QString(), devicePixelRatioF());   // 20261028 ZJH 图标 + 标题
        return;   // 20261019 ZJH 完
    }
    if (m_pix.isNull()) return;   // 20261019 ZJH 没设图：什么都不画（同 MERLIC 没有背景）
    const QRect rcImg = imageRect();   // 20261019 ZJH 画在哪
    if (m_szScaledFor != rcImg.size()) {   // 20261019 ZJH 尺寸变了才重缩（大图每次重绘都缩太慢）
        m_pixScaled = m_pix.scaled(rcImg.size() * devicePixelRatioF(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);   // 20261019 ZJH 按物理像素缩
        m_pixScaled.setDevicePixelRatio(devicePixelRatioF());   // 20261019 ZJH 标好比例
        m_szScaledFor = rcImg.size();   // 20261019 ZJH 记下
    }
    painter.drawPixmap(rcImg.topLeft(), m_pixScaled);   // 20261019 ZJH 画（原尺寸超出的部分被部件边界裁掉）
}

// ============================================================================ 视图背景层

// 20261019 ZJH 背景层：铺满宿主、放最底下、不收鼠标
ViewBackdrop::ViewBackdrop(QWidget* pHost) : QWidget(pHost) {
    setAttribute(Qt::WA_TransparentForMouseEvents);   // 20261019 ZJH 点击穿透到宿主（拉框等）
    setGeometry(pHost->rect());   // 20261019 ZJH 铺满
    lower();   // 20261019 ZJH 最底下
    pHost->installEventFilter(this);   // 20261019 ZJH 宿主改尺寸跟着
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 换主题重画（防御：背景色是属性色，不跟主题）
}

// 20261019 ZJH 设背景（见头文件）
void ViewBackdrop::setBackground(const QString& strColor, const QString& strImagePath, const QPoint& ptOffset, const QSize& szView) {
    m_strColor = strColor;   // 20261019 ZJH 背景色
    if (strImagePath != m_strImagePath || (m_pix.isNull() && !strImagePath.isEmpty())) {   // 20261019 ZJH 换了图才重读；评审 A / B-D16：上次读不出的再试
        m_strImagePath = strImagePath;   // 20261019 ZJH 记下
        m_pix = strImagePath.isEmpty() ? QPixmap() : QPixmap(strImagePath);   // 20261019 ZJH 读（读不出是空：只画底色）
        m_pixScaled = QPixmap();   // 20261019 ZJH 缩好的作废
    }
    m_ptOffset = ptOffset;   // 20261019 ZJH 偏移
    m_szView = szView.isEmpty() ? QSize(1200, 800) : szView;   // 20261019 ZJH 视图尺寸（防御）
    setVisible(!m_strColor.isEmpty() || !m_pix.isNull());   // 20261019 ZJH 都没有：藏起（宿主照主题）
    lower();   // 20261019 ZJH 重新放最底下（摆放器 raise 过别的）
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 背景图此刻画在哪（见头文件）
QRect ViewBackdrop::imageRect() const {
    if (m_pix.isNull()) return QRect();   // 20261019 ZJH 没图
    return uiMapRect(QRect(m_ptOffset, m_pix.deviceIndependentSize().toSize()), m_szView, size());   // 20261019 ZJH 按设计像素贴在偏移处、随视图比例缩（与控件同一个映射）
}

// 20261019 ZJH 背景层：底色 + 背景图
void ViewBackdrop::paintEvent(QPaintEvent*) {
    QPainter painter(this);   // 20261019 ZJH 在本部件上画
    const QColor c(m_strColor);   // 20261019 ZJH 背景色
    if (!m_strColor.isEmpty() && c.isValid()) painter.fillRect(rect(), c);   // 20261019 ZJH 有就填
    if (!m_pix.isNull()) {   // 20261019 ZJH 背景图
        const QRect rcImg = imageRect();   // 20261019 ZJH 画在哪
        // 20261019 ZJH 评审 A：按尺寸缓存缩好的图——宿主上任何子控件更新（趋势图 10 Hz）都会让底层重画那一块，每次现缩整张大图太费
        if (m_pixScaled.isNull() || m_szScaledFor != rcImg.size()) {   // 20261019 ZJH 尺寸变了才重缩
            m_pixScaled = m_pix.scaled(rcImg.size() * devicePixelRatioF(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);   // 20261019 ZJH 按物理像素缩
            m_pixScaled.setDevicePixelRatio(devicePixelRatioF());   // 20261019 ZJH 标好比例
            m_szScaledFor = rcImg.size();   // 20261019 ZJH 记下
        }
        painter.drawPixmap(rcImg.topLeft(), m_pixScaled);   // 20261019 ZJH 画（超出部件的被裁掉）
    }
}

// 20261019 ZJH 宿主改尺寸：跟着铺满（见头文件）
bool ViewBackdrop::eventFilter(QObject* pWatched, QEvent* pEvent) {
    if (pWatched == parentWidget() && pEvent->type() == QEvent::Resize) setGeometry(parentWidget()->rect());   // 20261019 ZJH 铺满
    return QWidget::eventFilter(pWatched, pEvent);   // 20261019 ZJH 不拦
}

}  // namespace quartz::ui
