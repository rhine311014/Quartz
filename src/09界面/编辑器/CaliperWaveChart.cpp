// 20261103 ZJH 卡尺波形图（见头文件；画法逐项照 DEMO 的 CaliperWaveformView.cpp）
#include "CaliperWaveChart.h"

#include <QMouseEvent>    // 20261103 ZJH 悬停与单击
#include <QPainter>       // 20261103 ZJH 自绘
#include <QPainterPath>   // 20261103 ZJH 曲线
#include <QPolygonF>      // 20261103 ZJH 峰的三角标记

#include <algorithm>   // 20261103 ZJH std::min / std::max
#include <cmath>       // 20261103 ZJH std::abs / std::lround

namespace quartz::ui {

namespace {

constexpr double kMarginLeft = 44.0;     // 20261103 ZJH 左边距（投影刻度文字）
constexpr double kMarginRight = 8.0;     // 20261103 ZJH 右边距
constexpr double kMarginTop = 6.0;       // 20261103 ZJH 上边距（有顶行时再加一行字高）
constexpr double kLegendHeight = 16.0;   // 20261103 ZJH 底部图例高度
constexpr double kGap = 6.0;             // 20261103 ZJH 区域图与曲线区之间的间隔
constexpr double kStripRatio = 0.28;     // 20261103 ZJH 区域图最多占控件高度的比例
constexpr double kStripMin = 12.0;       // 20261103 ZJH 区域图最小高度
constexpr double kPeakSnapPx = 8.0;      // 20261103 ZJH 单击 / 悬停吸附到峰的距离（屏幕像素）
constexpr double kPeakSize = 5.0;        // 20261103 ZJH 峰三角标记大小
constexpr double kCurvePad = 0.06;       // 20261103 ZJH 投影曲线上下留白比例
constexpr double kFilterHeadroom = 1.1;  // 20261103 ZJH 滤波刻度比最大值多留 10%

// 20261103 ZJH 配色（同 DEMO；深底固定，不跟主题）
const QColor kBack(24, 24, 24);             // 20261103 ZJH 背景
const QColor kPadArea(44, 44, 44);          // 20261103 ZJH 外延区底色
const QColor kProjection(255, 210, 60);     // 20261103 ZJH 投影：黄
const QColor kFiltered(80, 220, 120);       // 20261103 ZJH 滤波：绿
const QColor kThreshold(235, 80, 80);       // 20261103 ZJH 门槛：红
const QColor kEdge(0, 230, 255);            // 20261103 ZJH 测到的边：青
const QColor kPeak(255, 150, 40);           // 20261103 ZJH 能选的峰：橙色实心
const QColor kWeak(130, 130, 130);          // 20261103 ZJH 不够的峰：灰色空心
const QColor kText(200, 200, 200);          // 20261103 ZJH 文字
const QColor kLocked(230, 230, 230);        // 20261103 ZJH 锁定的位置：白

// 20261103 ZJH 结果表里的一列数 → double 数组
QVector<double> doublesOf(const QVariant& v) {
    QVector<double> vec;                     // 20261103 ZJH 结果
    const QVariantList lst = v.toList();     // 20261103 ZJH 一列
    vec.reserve(lst.size());                 // 20261103 ZJH 预留
    for (const QVariant& x : lst) vec.push_back(x.toDouble());   // 20261103 ZJH 逐个搬
    return vec;                              // 20261103 ZJH 交回
}

}   // namespace

CaliperWaveChart::CaliperWaveChart(QWidget* pParent) : QWidget(pParent) {
    setMouseTracking(true);   // 20261103 ZJH 悬停读数
    m_strHint = tr("试跑一帧后显示波形");   // 20261103 ZJH 没数据时
}

// 20261103 ZJH 清空：回到提示
void CaliperWaveChart::clear() {
    m_bOk = false;            // 20261103 ZJH 没数据
    m_bDragging = false;      // 20261103 ZJH 评审 Minor：拖线中被收起，拖的状态不留
    m_vecProj.clear();        // 20261103 ZJH 曲线清掉
    m_vecFilt.clear();
    m_vecEnv.clear();
    m_vecPeaks.clear();
    m_vecEdges.clear();
    m_imgStrip = QImage();    // 20261103 ZJH 区域图清掉
    m_bClickable = false;     // 20261103 ZJH 不能点
    setCursor(Qt::ArrowCursor);
    update();                 // 20261103 ZJH 重画
}

// 20261103 ZJH 换一份波形：读结果表的 wave 各项，拼区域图
void CaliperWaveChart::setWave(const QVariantMap& mapWave, const QString& strNote) {
    m_bDragging = false;   // 20261103 ZJH 评审 Minor：换了数据，拖的状态不留
    m_strNote = strNote;   // 20261103 ZJH 顶上一行
    m_vecProj = doublesOf(mapWave.value(QStringLiteral("proj")));      // 20261103 ZJH 投影
    m_vecFilt = doublesOf(mapWave.value(QStringLiteral("filt")));      // 20261103 ZJH 滤波
    m_vecEnv = doublesOf(mapWave.value(QStringLiteral("env")));        // 20261103 ZJH 门槛包络
    m_vecEdges = doublesOf(mapWave.value(QStringLiteral("edges")));    // 20261103 ZJH 测到的边
    m_vecPeaks.clear();   // 20261103 ZJH 峰
    for (const QVariant& v : mapWave.value(QStringLiteral("peaks")).toList()) {   // 20261103 ZJH 逐个峰
        const QVariantMap m = v.toMap();
        m_vecPeaks.push_back(Peak{m.value(QStringLiteral("t")).toDouble(), m.value(QStringLiteral("r")).toDouble(),
                                  m.value(QStringLiteral("snr")).toDouble(), m.value(QStringLiteral("sel")).toBool()});
    }
    m_bAuto = mapWave.value(QStringLiteral("method")).toString() == QLatin1String("auto");   // 20261103 ZJH 自动档
    m_nPad = mapWave.value(QStringLiteral("pad")).toInt();             // 20261103 ZJH 外延样本数
    m_dLength = mapWave.value(QStringLiteral("length")).toDouble();    // 20261103 ZJH 量测长度
    m_dSigma = mapWave.value(QStringLiteral("sigma")).toDouble();      // 20261103 ZJH 尺度
    m_dGate = mapWave.value(QStringLiteral("gate")).toDouble();        // 20261103 ZJH 门槛
    m_dLocked = mapWave.value(QStringLiteral("locked"), -1.0).toDouble();   // 20261103 ZJH 锁定位置
    m_bReliable = mapWave.value(QStringLiteral("reliable")).toBool();  // 20261103 ZJH 可靠
    m_dEdgeSnr = mapWave.value(QStringLiteral("edgeSnr")).toDouble();  // 20261103 ZJH 边的信噪比
    // 20261103 ZJH 三条曲线等长、至少两个样本才画（数据不完整就当没有）
    m_bOk = m_vecProj.size() >= 2 && m_vecFilt.size() == m_vecProj.size() && m_vecEnv.size() == m_vecProj.size();
    m_bClickable = m_bOk && mapWave.value(QStringLiteral("clickable")).toBool();   // 20261103 ZJH 单边找位才能点
    m_imgStrip = QImage();   // 20261103 ZJH 区域图
    m_nStripRows = mapWave.value(QStringLiteral("rows")).toInt();       // 20261103 ZJH 行数
    const int nCols = mapWave.value(QStringLiteral("cols")).toInt();    // 20261103 ZJH 列数 = 样本数
    const QByteArray baStrip = QByteArray::fromBase64(mapWave.value(QStringLiteral("strip64")).toString().toLatin1());   // 20261103 ZJH 灰度（行优先，第 0 行 = +n 侧；结果表里存 base64）
    if (m_bOk && m_nStripRows > 0 && nCols == m_vecProj.size() && baStrip.size() == static_cast<qsizetype>(m_nStripRows) * nCols) {
        m_imgStrip = QImage(nCols, m_nStripRows, QImage::Format_Grayscale8);   // 20261103 ZJH 建图
        for (int r = 0; r < m_nStripRows; ++r) {   // 20261103 ZJH 逐行拷
            std::copy_n(reinterpret_cast<const uchar*>(baStrip.constData()) + static_cast<qsizetype>(r) * nCols, nCols, m_imgStrip.scanLine(r));
        }
    } else {
        m_nStripRows = 0;   // 20261103 ZJH 没有区域图
    }
    m_strHint = mapWave.value(QStringLiteral("hint")).toString();   // 20261103 ZJH 没数据时卡尺给的原因（框出图等）
    if (m_strHint.isEmpty()) m_strHint = tr("试跑一帧后显示波形");
    setCursor(m_bClickable ? Qt::CrossCursor : Qt::ArrowCursor);   // 20261103 ZJH 能点给十字光标
    update();   // 20261103 ZJH 重画
}

// 20261104 ZJH P3c 用例读：能选的峰几个
int CaliperWaveChart::selectablePeakCount() const {
    int nSel = 0;   // 20261104 ZJH 个数
    for (const Peak& pk : m_vecPeaks) nSel += pk.bSel ? 1 : 0;   // 20261104 ZJH 实心的才数
    return nSel;    // 20261104 ZJH 交回
}

// 20261103 ZJH 样本间距：可用宽度 ÷ (样本数 − 1)
double CaliperWaveChart::sampleSpacing() const {
    const double dWidth = std::max(1.0, width() - kMarginLeft - kMarginRight);   // 20261103 ZJH 可用宽度
    return dWidth / std::max(1, static_cast<int>(m_vecProj.size()) - 1);        // 20261103 ZJH 间距
}

// 20261103 ZJH 区域图显示几行：横竖同比例（每行高 = 样本间距），最多占高度的 28%，放不下只显示中间的（保持奇数行，中心线在正中）
int CaliperWaveChart::visibleStripRows() const {
    if (m_nStripRows <= 0) return 0;   // 20261103 ZJH 没有区域图
    const double dMaxHeight = std::max(kStripMin, kStripRatio * height());   // 20261103 ZJH 最大高度
    const int nFit = std::max(1, static_cast<int>(dMaxHeight / std::max(1e-6, sampleSpacing())));   // 20261103 ZJH 放得下的行数
    int nRows = std::min(m_nStripRows, nFit);   // 20261103 ZJH 显示的行数
    if (nRows < m_nStripRows && nRows % 2 == 0) nRows = std::max(1, nRows - 1);   // 20261103 ZJH 截取时保持奇数行
    return nRows;   // 20261103 ZJH 交回
}

// 20261104 ZJH P3c：标题那一行的高（正文字号一行加 4 px 留白；没有标题 0）
double CaliperWaveChart::noteHeight() const {
    return m_strNote.isEmpty() ? 0.0 : fontMetrics().height() + 4.0;   // 20261104 ZJH 控件自己的字体（画标题用的就是它）
}

// 20261103 ZJH 区域图矩形（没有区域图时高度 0）
QRectF CaliperWaveChart::stripRect() const {
    const double dTop = kMarginTop + noteHeight();   // 20261103 ZJH 有顶行时让一行（20261104 ZJH P3c：按标题字号的行高让）
    const double dHeight = m_nStripRows > 0 ? std::max(kStripMin, visibleStripRows() * sampleSpacing()) : 0.0;   // 20261103 ZJH 真实比例
    return QRectF(kMarginLeft, dTop, std::max(1.0, width() - kMarginLeft - kMarginRight), dHeight);
}

// 20261103 ZJH 曲线区矩形
QRectF CaliperWaveChart::graphRect() const {
    const QRectF rs = stripRect();   // 20261103 ZJH 区域图
    const double dTop = rs.bottom() + (rs.height() > 0.0 ? kGap : 0.0);   // 20261103 ZJH 曲线区上沿
    return QRectF(rs.left(), dTop, rs.width(), std::max(20.0, height() - dTop - kLegendHeight - 2.0));
}

// 20261103 ZJH 线上位置 → 横坐标（样本下标 = t + nPad）
double CaliperWaveChart::xForPosition(double dT) const {
    if (!m_bOk) return -1.0;   // 20261103 ZJH 没数据
    const QRectF rg = graphRect();   // 20261103 ZJH 曲线区
    return rg.left() + (dT + m_nPad) / (m_vecProj.size() - 1) * rg.width();
}

// 20261103 ZJH 横坐标 → 线上位置
double CaliperWaveChart::positionForX(double dX) const {
    const QRectF rg = graphRect();   // 20261103 ZJH 曲线区
    return (dX - rg.left()) / std::max(1.0, rg.width()) * (m_vecProj.size() - 1) - m_nPad;
}

// 20261103 ZJH 8 px 内最近的峰
int CaliperWaveChart::peakNear(double dX) const {
    int nBest = -1;              // 20261103 ZJH 最近的峰
    double dBest = kPeakSnapPx;  // 20261103 ZJH 吸附距离
    for (int i = 0; i < m_vecPeaks.size(); ++i) {   // 20261103 ZJH 逐个峰
        const double dDist = std::abs(xForPosition(m_vecPeaks[i].dT) - dX);   // 20261103 ZJH 横向距离
        if (dDist <= dBest) { dBest = dDist; nBest = i; }
    }
    return nBest;   // 20261103 ZJH 交回
}

// 20261103 ZJH 自绘：区域图 → 刻度 → 门槛 → 投影与滤波 → 峰 → 锁定位置与测到的边 → 刻度字 → 悬停 → 图例
void CaliperWaveChart::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.fillRect(rect(), kBack);   // 20261103 ZJH 深底
    if (!m_strNote.isEmpty()) {   // 20261103 ZJH 顶行
        // 20261104 ZJH P3c（设计 §4 P3「波形顶上加一行标题」）：标题用正文字号（原来是小字、只写节点名）；从左边距 8 起写满一行，窄了右端省略
        p.setPen(kText);
        const QRectF rcNote(8.0, 2.0, std::max(1.0, width() - 8.0 - kMarginRight), noteHeight());   // 20261104 ZJH 标题那一行
        p.drawText(rcNote, Qt::AlignLeft | Qt::AlignVCenter, p.fontMetrics().elidedText(m_strNote, Qt::ElideRight, static_cast<int>(rcNote.width())));
    }
    QFont fontSmall = font();    // 20261103 ZJH 小字（刻度、图例、标注）
    fontSmall.setPointSizeF(std::max(7.0, fontSmall.pointSizeF() - 1.0));
    p.setFont(fontSmall);
    if (!m_bOk) {   // 20261103 ZJH 没数据：提示
        p.setPen(kText);
        p.drawText(rect().adjusted(12, 8, -12, -8), Qt::AlignCenter | Qt::TextWordWrap, m_strHint);
        return;
    }
    const QRectF rs = stripRect();   // 20261103 ZJH 区域图
    const QRectF rg = graphRect();   // 20261103 ZJH 曲线区
    const int nSamples = static_cast<int>(m_vecProj.size());   // 20261103 ZJH 样本数
    const auto fnX = [&](int k) { return rg.left() + static_cast<double>(k) / (nSamples - 1) * rg.width(); };   // 20261103 ZJH 样本 → 横坐标
    const double dStartX = xForPosition(0.0);        // 20261103 ZJH 量测起点
    const double dEndX = xForPosition(m_dLength);    // 20261103 ZJH 量测终点
    // 20261103 ZJH 1. 区域图（像素 k 的中心正对曲线 x；太宽居中截取）+ 外延区遮暗
    if (!m_imgStrip.isNull()) {
        const double dSpacing = sampleSpacing();      // 20261103 ZJH 横竖共同比例
        const int nRows = visibleStripRows();         // 20261103 ZJH 显示行数
        const int nFirst = (m_nStripRows - nRows) / 2;   // 20261103 ZJH 截取的第一行
        const double dImgH = nRows * dSpacing;        // 20261103 ZJH 实际高度
        const QRectF rcTarget(rs.left() - 0.5 * dSpacing, rs.top() + 0.5 * (rs.height() - dImgH), nSamples * dSpacing, dImgH);   // 20261103 ZJH 目标矩形
        p.save();
        p.setClipRect(rs);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        p.drawImage(rcTarget, m_imgStrip, QRectF(0, nFirst, nSamples, nRows));
        p.restore();
        const QColor colorShade(0, 0, 0, 110);   // 20261103 ZJH 外延区遮罩
        p.fillRect(QRectF(rs.left(), rs.top(), dStartX - rs.left(), rs.height()), colorShade);
        p.fillRect(QRectF(dEndX, rs.top(), rs.right() - dEndX, rs.height()), colorShade);
        if (nRows < m_nStripRows) {   // 20261103 ZJH 只显示了中间的行：标出范围
            p.setPen(QColor(255, 255, 255, 200));
            p.drawText(rs.adjusted(4, 0, -4, 0), Qt::AlignRight | Qt::AlignTop, tr("显示中间 ±%1 px（共 ±%2）").arg((nRows - 1) / 2).arg((m_nStripRows - 1) / 2));
        }
    }
    p.fillRect(QRectF(rg.left(), rg.top(), dStartX - rg.left(), rg.height()), kPadArea);   // 20261103 ZJH 曲线区外延底色
    p.fillRect(QRectF(dEndX, rg.top(), rg.right() - dEndX, rg.height()), kPadArea);
    p.setPen(QPen(QColor(90, 90, 90), 1.0));
    p.drawRect(rg);
    // 20261103 ZJH 2. 刻度：投影按最小 / 最大铺满（留白 6%），滤波按 ±(最大幅值与最大门槛) 对称
    double dProjMin = 1e300, dProjMax = -1e300, dFiltMax = 1e-6;   // 20261103 ZJH 范围
    for (int k = 0; k < nSamples; ++k) {
        dProjMin = std::min(dProjMin, m_vecProj[k]);
        dProjMax = std::max(dProjMax, m_vecProj[k]);
        dFiltMax = std::max({dFiltMax, std::abs(m_vecFilt[k]), m_vecEnv[k]});
    }
    if (dProjMax - dProjMin < 1e-6) { dProjMin -= 1.0; dProjMax += 1.0; }   // 20261103 ZJH 平坦投影：画成水平线
    dFiltMax *= kFilterHeadroom;
    if (!m_bDragging) m_dFiltScale = dFiltMax;   // 20261103 ZJH 记下刻度（拖阈值线时不跟着变，免得线在手底下跳）
    else dFiltMax = m_dFiltScale;
    const double dPadY = kCurvePad * rg.height();   // 20261103 ZJH 投影留白
    const auto fnYProj = [&](double v) { return rg.bottom() - dPadY - (v - dProjMin) / (dProjMax - dProjMin) * (rg.height() - 2.0 * dPadY); };
    const double dCenterY = rg.center().y();        // 20261103 ZJH 滤波零线
    const auto fnYFilt = [&](double v) { return dCenterY - v / dFiltMax * 0.5 * rg.height(); };
    // 20261103 ZJH 3. 零线、± 门槛
    p.setPen(QPen(QColor(110, 110, 110), 1.0, Qt::DotLine));
    p.drawLine(QPointF(rg.left(), dCenterY), QPointF(rg.right(), dCenterY));
    for (const double dSign : {1.0, -1.0}) {   // 20261103 ZJH 上下两条
        QPainterPath path;
        for (int k = 0; k < nSamples; ++k) {
            const QPointF pt(fnX(k), fnYFilt(dSign * m_vecEnv[k]));
            k == 0 ? path.moveTo(pt) : path.lineTo(pt);
        }
        p.setPen(QPen(kThreshold, 1.0, Qt::DashLine));
        p.drawPath(path);
    }
    // 20261103 ZJH 4. 投影（黄）与滤波（绿）
    QPainterPath pathProj, pathFilt;
    for (int k = 0; k < nSamples; ++k) {
        const QPointF ptP(fnX(k), fnYProj(m_vecProj[k]));
        const QPointF ptF(fnX(k), fnYFilt(m_vecFilt[k]));
        k == 0 ? pathProj.moveTo(ptP) : pathProj.lineTo(ptP);
        k == 0 ? pathFilt.moveTo(ptF) : pathFilt.lineTo(ptF);
    }
    p.setPen(QPen(kProjection, 1.4));
    p.drawPath(pathProj);
    p.setPen(QPen(kFiltered, 1.6));
    p.drawPath(pathFilt);
    // 20261103 ZJH 5. 候选峰：正峰尖朝上、负峰尖朝下；能选的实心橙色、不够的空心灰色；能点时悬停的峰放大描白
    const int nHover = m_dHoverX >= 0.0 ? peakNear(m_dHoverX) : -1;   // 20261103 ZJH 悬停的峰
    for (int i = 0; i < m_vecPeaks.size(); ++i) {
        const Peak& pk = m_vecPeaks[i];
        const double dX = xForPosition(pk.dT);   // 20261103 ZJH 横坐标
        const double dY = fnYFilt(pk.dResp);     // 20261103 ZJH 纵坐标
        const bool bHot = i == nHover && m_bClickable;   // 20261103 ZJH 悬停且能点
        const double dSize = kPeakSize * (bHot ? 1.6 : 1.0);   // 20261103 ZJH 标记大小
        const double dDir = pk.dResp > 0.0 ? -1.0 : 1.0;       // 20261103 ZJH 尖的朝向
        QPolygonF poly;
        poly << QPointF(dX, dY) << QPointF(dX - dSize, dY - dDir * 1.8 * dSize) << QPointF(dX + dSize, dY - dDir * 1.8 * dSize);
        p.setPen(QPen(bHot ? QColor(Qt::white) : (pk.bSel ? kPeak : kWeak), 1.2));
        p.setBrush(pk.bSel ? QBrush(kPeak) : QBrush(Qt::NoBrush));
        p.drawPolygon(poly);
    }
    p.setBrush(Qt::NoBrush);
    // 20261103 ZJH 6. 锁定的位置（白虚线）与测到的边（青色实线，贯穿区域图与曲线区；不可靠橙色）
    if (m_dLocked >= 0.0) {
        const double dX = xForPosition(m_dLocked);   // 20261103 ZJH 锁定位置
        p.setPen(QPen(kLocked, 1.0, Qt::DashLine));
        p.drawLine(QPointF(dX, rs.top()), QPointF(dX, rg.bottom()));
    }
    const QColor colorEdge = m_bReliable ? kEdge : kPeak;   // 20261103 ZJH 边的颜色
    for (int i = 0; i < m_vecEdges.size(); ++i) {   // 20261103 ZJH 逐条边
        const double dX = xForPosition(m_vecEdges[i]);
        p.setPen(QPen(colorEdge, 1.8));
        p.drawLine(QPointF(dX, rs.top()), QPointF(dX, rg.bottom()));
        if (i > 0) continue;   // 20261103 ZJH 只给第一条标字（边对第二条看宽度）
        QString strEdge;   // 20261103 ZJH 标注
        if (!m_bReliable) strEdge = tr("边 t=%1（不可靠）").arg(m_vecEdges[i], 0, 'f', 1);
        else if (m_bAuto) strEdge = tr("边 t=%1  信噪比 %2").arg(m_vecEdges[i], 0, 'f', 1).arg(m_dEdgeSnr, 0, 'f', 1);
        else strEdge = tr("边 t=%1").arg(m_vecEdges[i], 0, 'f', 1);
        if (m_vecEdges.size() >= 2) strEdge += tr("  宽 %1").arg(m_vecEdges[1] - m_vecEdges[0], 0, 'f', 2);   // 20261103 ZJH 边对：宽度
        const double dTextX = dX + 4.0 + 180.0 > rg.right() ? dX - 184.0 : dX + 4.0;   // 20261103 ZJH 靠右时标在左边
        p.drawText(QRectF(dTextX, rg.top() + 2.0, 180.0, 16.0), Qt::AlignLeft | Qt::AlignVCenter, strEdge);
    }
    // 20261103 ZJH 7. 刻度字：左侧投影最大 / 最小（黄）、零（绿），右下滤波满刻度
    p.setPen(kProjection);
    p.drawText(QRectF(0, rg.top(), kMarginLeft - 4.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, QString::number(dProjMax, 'f', 0));
    p.drawText(QRectF(0, rg.bottom() - 14.0, kMarginLeft - 4.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, QString::number(dProjMin, 'f', 0));
    p.setPen(kFiltered);
    p.drawText(QRectF(0, dCenterY - 7.0, kMarginLeft - 4.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0"));
    p.drawText(QRectF(rg.right() - 90.0, rg.bottom() - 15.0, 88.0, 14.0), Qt::AlignRight | Qt::AlignVCenter, tr("滤波 ±%1").arg(dFiltMax, 0, 'f', 1));
    // 20261103 ZJH 8. 悬停：竖线 + 读数
    if (m_dHoverX >= rg.left() && m_dHoverX <= rg.right()) {
        const int k = std::min(nSamples - 1, std::max(0, static_cast<int>(std::lround((m_dHoverX - rg.left()) / rg.width() * (nSamples - 1)))));   // 20261103 ZJH 悬停样本
        p.setPen(QPen(QColor(255, 255, 255, 120), 1.0));
        p.drawLine(QPointF(m_dHoverX, rs.top()), QPointF(m_dHoverX, rg.bottom()));
        QString strRead = tr("t=%1  投影 %2  滤波 %3  门槛 ±%4").arg(static_cast<double>(k - m_nPad), 0, 'f', 0).arg(m_vecProj[k], 0, 'f', 1)
                              .arg(m_vecFilt[k], 0, 'f', 2).arg(m_vecEnv[k], 0, 'f', 2);   // 20261103 ZJH 读数
        if (nHover >= 0) {   // 20261103 ZJH 悬停在峰上
            const Peak& pk = m_vecPeaks[nHover];
            if (m_bAuto) strRead += pk.bSel ? tr("  峰信噪比 %1，可选").arg(pk.dSnr, 0, 'f', 1)
                                            : tr("  峰信噪比 %1，不可选（不够显著或相邻尺度上不存在）").arg(pk.dSnr, 0, 'f', 1);
            else strRead += pk.bSel ? tr("  峰幅值 %1，过阈值").arg(std::abs(pk.dResp), 0, 'f', 1) : tr("  峰幅值 %1，不到阈值").arg(std::abs(pk.dResp), 0, 'f', 1);
        }
        if (m_bClickable) strRead += tr("（单击改测这里的边）");
        p.setPen(Qt::white);
        p.drawText(QRectF(rg.left() + 4.0, rg.bottom() - 30.0, rg.width() - 8.0, 14.0), Qt::AlignLeft | Qt::AlignVCenter, strRead);
    }
    // 20261103 ZJH 9. 图例
    const double dLegendY = height() - kLegendHeight;   // 20261103 ZJH 图例纵坐标
    double dLegendX = rg.left();                        // 20261103 ZJH 图例横坐标
    const QString strGate = m_bAuto ? tr("门槛 ×%1").arg(m_dGate, 0, 'f', 1) : tr("阈值 %1").arg(m_dGate, 0, 'f', 0);   // 20261103 ZJH 门槛项
    const std::pair<QColor, QString> arrLegend[] = {{kProjection, tr("投影")}, {kFiltered, tr("滤波 σ=%1").arg(m_dSigma, 0, 'g', 3)}, {kThreshold, strGate},
                                                    {kPeak, tr("峰（实心=可选）")}, {kEdge, tr("测到的边")}, {kLocked, tr("锁定的位置")}};
    for (const auto& [color, strItem] : arrLegend) {   // 20261103 ZJH 逐项
        p.setPen(color);
        const double dW = p.fontMetrics().horizontalAdvance(strItem) + 14.0;   // 20261103 ZJH 本项宽
        p.drawText(QRectF(dLegendX, dLegendY, dW, kLegendHeight), Qt::AlignLeft | Qt::AlignVCenter, strItem);
        dLegendX += dW;
    }
}

// 20261103 ZJH 阈值档：离 ± 阈值线（直线）≤ 6 px
bool CaliperWaveChart::nearThresholdLine(double dY) const {
    if (m_bAuto || !m_bOk || m_dFiltScale <= 0.0) return false;   // 20261103 ZJH 自动档的门槛是包络，不拖
    const QRectF rg = graphRect();   // 20261103 ZJH 曲线区
    const double dOff = m_dGate / m_dFiltScale * 0.5 * rg.height();   // 20261103 ZJH 阈值线离零线的像素
    return std::abs(dY - (rg.center().y() - dOff)) <= 6.0 || std::abs(dY - (rg.center().y() + dOff)) <= 6.0;
}

// 20261103 ZJH 悬停：记横坐标、重画；拖阈值线时按纵坐标改阈值（1–255，同参数量程）
void CaliperWaveChart::mouseMoveEvent(QMouseEvent* pEvent) {
    m_dHoverX = pEvent->position().x();
    if (m_bDragging) {   // 20261103 ZJH 拖着
        const QRectF rg = graphRect();   // 20261103 ZJH 曲线区
        const double dOff = std::abs(pEvent->position().y() - rg.center().y());   // 20261103 ZJH 离零线
        m_dGate = std::min(255.0, std::max(1.0, dOff / std::max(1.0, 0.5 * rg.height()) * m_dFiltScale));   // 20261103 ZJH 换成阈值
        for (double& d : m_vecEnv) d = m_dGate;   // 20261103 ZJH 阈值档的包络是一条直线
        for (Peak& pk : m_vecPeaks) pk.bSel = std::abs(pk.dResp) >= m_dGate;   // 20261103 ZJH 过不过阈值当场跟着变（极性要求由下一轮试跑定）
    } else if (!m_bAuto) {
        setCursor(nearThresholdLine(pEvent->position().y()) ? Qt::SizeVerCursor : (m_bClickable ? Qt::CrossCursor : Qt::ArrowCursor));   // 20261103 ZJH 靠近阈值线换光标
    }
    update();
    QWidget::mouseMoveEvent(pEvent);
}

// 20261103 ZJH 松手：拖阈值线就发新阈值
void CaliperWaveChart::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (m_bDragging && pEvent->button() == Qt::LeftButton) {
        m_bDragging = false;            // 20261103 ZJH 拖完了
        emit thresholdChanged(m_dGate);   // 20261103 ZJH 宿主写回阈值、重跑
        pEvent->accept();
        return;
    }
    QWidget::mouseReleaseEvent(pEvent);
}

// 20261103 ZJH 单击（左键、能点、有数据、在曲线区左右范围内）：吸附到 8 px 内的峰，没有峰取点击处；夹到量测范围内
void CaliperWaveChart::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() == Qt::LeftButton && nearThresholdLine(pEvent->position().y())) {   // 20261103 ZJH 阈值档：按在阈值线上 = 开始拖
        m_bDragging = true;
        pEvent->accept();
        return;
    }
    if (pEvent->button() != Qt::LeftButton || !m_bClickable || !m_bOk) {
        QWidget::mousePressEvent(pEvent);
        return;
    }
    const double dX = pEvent->position().x();   // 20261103 ZJH 点击横坐标
    const QRectF rg = graphRect();              // 20261103 ZJH 曲线区
    if (dX < rg.left() || dX > rg.right()) return;   // 20261103 ZJH 点在外面：不管
    const int nPeak = peakNear(dX);   // 20261103 ZJH 附近的峰
    const double dT = nPeak >= 0 ? m_vecPeaks[nPeak].dT : positionForX(dX);   // 20261103 ZJH 吸附到峰或取点击处
    emit positionClicked(std::min(m_dLength, std::max(0.0, dT)));   // 20261103 ZJH 夹到量测范围内
    pEvent->accept();
}

// 20261103 ZJH 离开：去掉悬停竖线
void CaliperWaveChart::leaveEvent(QEvent* pEvent) {
    m_dHoverX = -1.0;
    update();
    QWidget::leaveEvent(pEvent);
}

}   // namespace quartz::ui
