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
constexpr int kGrab = 6;  // 20261031 ZJH 鼠标离阈值线几像素以内算抓住
}

// 20261031 ZJH 构造：开鼠标跟踪以便悬停换光标，主题切换时重画
ProfileChart::ProfileChart(QWidget* pParent) : QWidget(pParent) {
    setMouseTracking(true);  // 20261031 ZJH 不按键移动也收到事件，悬停到阈值线上要换光标
    setCursor(Qt::ArrowCursor);  // 20261031 ZJH 缺省普通箭头
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });  // 20261031 ZJH 深浅主题切换后用新颜色重画
}

// 20261031 ZJH 喂入剖面、边候选位置与幅值，以及每条剖面的长度
void ProfileChart::setData(const QVector<double>& vecProfile, const QVector<double>& vecEdgePos,
                           const QVector<double>& vecEdgeAmp, int nProfileLen) {
    // 20260922 ZJH 原样存，合法性在画的时候由 profileSplit 统一判——
    // 判据只有一处，才不会出现"存的时候按一套、画的时候按另一套"
    m_nProfileLen = nProfileLen;
    m_vecProfile = vecProfile;  // 20261031 ZJH 剖面数据，多条时首尾相接
    m_vecEdgePos = vecEdgePos;  // 20261031 ZJH 边候选在单条剖面上的下标
    m_vecEdgeAmp = vecEdgeAmp;  // 20261031 ZJH 边候选的幅值，带正负
    update();                   // 20261031 ZJH 按新数据重画
}

// 20261031 ZJH 程序设阈值，取绝对值，不发信号
void ProfileChart::setThreshold(double dThreshold) {
    m_dThreshold = std::abs(dThreshold);  // 20261031 ZJH 阈值判的是幅值绝对值，存正数
    update();  // 20261031 ZJH 阈值线位置变了，重画
}

// 20261031 ZJH 设这条曲线属于逐个检测里的第几个，以及是否穴位模式
void ProfileChart::setInstance(int nInst, bool bCavity) {
    m_nInst = nInst;   // 20260928 ZJH ⑤b P4：只影响顶部那行字
    m_bInstCavity = bCavity;   // 20260928 ZJH ⑤b P5a
    update();                  // 20261031 ZJH 顶部那行字要变，重画
}

// 20261031 ZJH 清空全部曲线与候选
void ProfileChart::clear() {
    m_vecProfile.clear(); m_vecEdgePos.clear(); m_vecEdgeAmp.clear();  // 20261031 ZJH 剖面、候选位置、候选幅值一并清掉
    m_nInst = -1;   // 20260928 ZJH ⑤b P4：没有曲线也就说不上第几个的
    update();       // 20261031 ZJH 重画成空状态
}

// 20261031 ZJH 曲线区：控件矩形去掉左边刻度、上边文字等留白
QRect ProfileChart::plotRect() const {
    return rect().adjusted(kLeft, kTop, -kRight, -kBottom);  // 20261031 ZJH 返回四边各内缩后的矩形
}

// 20261031 ZJH 判断某个纵坐标是否落在正负阈值线附近，用来决定能不能拖
bool ProfileChart::nearThresholdLine(int nY) const {
    const QRect r = plotRect();  // 20261031 ZJH 当前曲线区
    const ProfileScale s = profileScale(m_vecProfile, m_vecEdgeAmp, m_dThreshold);  // 20261031 ZJH 按当前数据与阈值算纵轴量程
    const double yPos = valueToY(m_dThreshold, s, r.top(), r.height());             // 20261031 ZJH 正阈值线的纵坐标
    const double yNeg = valueToY(-m_dThreshold, s, r.top(), r.height());            // 20261031 ZJH 负阈值线的纵坐标
    return std::abs(nY - yPos) <= kGrab || std::abs(nY - yNeg) <= kGrab;            // 20261031 ZJH 离任一条线不超过抓取距离就算抓住
}

// 20261031 ZJH 自绘：零线与刻度、边候选竖线、剖面曲线、正负阈值线、顶部说明
void ProfileChart::paintEvent(QPaintEvent*) {
    QPainter p(this);  // 20261031 ZJH 在本控件上画
    p.setRenderHint(QPainter::Antialiasing, true);  // 20261031 ZJH 开抗锯齿，斜线与曲线才平滑
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 取当前主题的颜色与字体
    p.fillRect(rect(), t.colorPanel);                   // 20261031 ZJH 先铺面板底色
    const QRect r = plotRect();                     // 20261031 ZJH 曲线区
    if (r.width() < 10 || r.height() < 10) return;  // 20261031 ZJH 控件太小画不下就只留底色
    const ProfileScale s = profileScale(m_vecProfile, m_vecEdgeAmp, m_dThreshold);  // 20261031 ZJH 纵轴量程，要同时容下曲线、候选和阈值
    p.setFont(QFont(t.strFontFamily, t.nFontPt - 1));  // 20261031 ZJH 刻度字比正文小一号

    // ---- 零线与刻度 ----
    QColor colorGrid = t.colorTextDim; colorGrid.setAlpha(110);
    p.setPen(QPen(colorGrid, 1.0, Qt::DotLine));  // 20261031 ZJH 零线用点线
    const double y0 = valueToY(0.0, s, r.top(), r.height());  // 20261031 ZJH 零值对应的纵坐标
    p.drawLine(QPointF(r.left(), y0), QPointF(r.right(), y0));  // 20261031 ZJH 横贯曲线区画零线
    p.setPen(t.colorTextDim);                     // 20261031 ZJH 刻度字用次要色
    p.drawText(QRect(0, r.top() - 8, kLeft - 4, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(s.dMax, 'g', 4));  // 20261031 ZJH 左侧上端标纵轴最大值
    p.drawText(QRect(0, r.bottom() - 8, kLeft - 4, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(s.dMin, 'g', 4));  // 20261031 ZJH 左侧下端标纵轴最小值
    p.drawText(QRect(0, static_cast<int>(y0) - 8, kLeft - 4, 16), Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0"));    // 20261031 ZJH 零线左侧标 0

    if (m_vecProfile.isEmpty()) {  // 20261031 ZJH 还没有剖面数据
        // 20261028 ZJH P3-g（审核 V12）：原来居中一行灰字，改成空状态（图标 + 标题 + 一行说明）
        paintEmptyState(p, r, QString::fromLatin1(icons::kInbox), tr("还没有剖面"), tr("运行到此后这里显示灰度剖面与边候选"), devicePixelRatioF());   // 20261028 ZJH 画在曲线区里
        return;                    // 20261031 ZJH 空状态画完就结束
    }
    // 20260922 ZJH 多条叠画（用户 09-22：拟合直线有 30 个量测区 ⇒ 30 条波形）。
    // x 轴是**单条**剖面的下标，不是扁平数组的下标——所有量测区的几何相同，
    // 所以它们共用一根 x 轴，叠起来才有意义；边候选的位置本来就是按单条下标给的，天然对齐
    const int nTotal = static_cast<int>(m_vecProfile.size());
    const ProfileSplit split = profileSplit(nTotal, m_nProfileLen);   // 判据抽在 ProfileMath，有单元用例
    const int nLen    = split.nLen;  // 20261031 ZJH 单条剖面的长度
    const int nCurves = split.nCurves;  // 20261031 ZJH 共有几条剖面
    const int n = nLen;   // x 轴刻度按单条算
    // 20261031 ZJH 单条剖面下标换横坐标，只有一个点时放中间
    auto xOf = [&](double dIndex) { return n > 1 ? r.left() + dIndex / (n - 1) * r.width() : r.left() + r.width() / 2.0; };

    // ---- 候选：从 0 到幅值的竖线，过阈值合格色，没过次要色 ----
    for (int i = 0; i < m_vecEdgePos.size() && i < m_vecEdgeAmp.size(); ++i) {
        const double dAmp = m_vecEdgeAmp[i];  // 20261031 ZJH 这条候选的幅值
        const bool bPass = std::abs(dAmp) >= m_dThreshold;  // 20261031 ZJH 绝对值够阈值才算过
        p.setPen(QPen(bPass ? t.colorOkText : t.colorTextDim, bPass ? 2.0 : 1.0));  // 20261031 ZJH 过阈值的用合格色加粗，没过的用次要色细线
        const double x = xOf(m_vecEdgePos[i]);              // 20261031 ZJH 候选位置换横坐标
        p.drawLine(QPointF(x, y0), QPointF(x, valueToY(dAmp, s, r.top(), r.height())));  // 20261031 ZJH 从零线画到幅值处
    }
    // ---- 曲线：逐条画，多条时半透明叠加 ----
    // 20260922 ZJH 半透明是关键：30 条不透明的线叠起来是一团黑，什么也看不出。
    // 半透明之后**密处自然变深**——大多数量测点的边落在同一个位置就叠成一条粗亮线，
    // 而没测到边的那几条明显偏淡偏矮，一眼就分得出来。这正是用户要这张图的目的
    p.setBrush(Qt::NoBrush);
    QColor colLine = t.colorAccent;  // 20261031 ZJH 曲线用主色
    if (nCurves > 1) colLine.setAlpha(96);  // 20261031 ZJH 多条叠画时半透明
    p.setPen(QPen(colLine, nCurves > 1 ? 1.0 : 1.5));  // 20261031 ZJH 多条时线细一些
    for (int cv = 0; cv < nCurves; ++cv) {             // 20261031 ZJH 逐条剖面画
        QPainterPath path;              // 20261031 ZJH 这一条的折线路径
        for (int i = 0; i < nLen; ++i) {               // 20261031 ZJH 沿单条剖面逐点连
            const int idx = cv * nLen + i;             // 20261031 ZJH 在扁平数组里的下标
            if (idx >= nTotal) break;   // 末条不完整（理论上不会，切分长度已经钳过）：画到哪算哪，不越界
            const QPointF pt(xOf(i), valueToY(m_vecProfile[idx], s, r.top(), r.height()));  // 20261031 ZJH 这一点的屏幕坐标
            if (i == 0) path.moveTo(pt); else path.lineTo(pt);  // 20261031 ZJH 第一点起笔，之后连线
        }
        p.drawPath(path);  // 20261031 ZJH 画出这一条
    }
    // ---- ±阈值线 ----
    p.setPen(QPen(t.colorNgText, m_bDragging ? 2.0 : 1.5, Qt::DashLine));
    for (double dSign : {1.0, -1.0}) {  // 20261031 ZJH 正负各画一条
        const double y = valueToY(dSign * m_dThreshold, s, r.top(), r.height());  // 20261031 ZJH 这条阈值线的纵坐标
        p.drawLine(QPointF(r.left(), y), QPointF(r.right(), y));                  // 20261031 ZJH 横贯曲线区画出
    }
    // ---- 顶部一行字 ----
    p.setPen(t.colorText);
    // 20261031 ZJH 顶部一行写阈值、过阈值的候选数，逐个检测时加第几个
    p.drawText(QRect(r.left(), 2, r.width(), kTop - 4), Qt::AlignLeft | Qt::AlignVCenter,
               profileHeaderText(m_dThreshold, passingCandidates(m_vecEdgeAmp, m_dThreshold), static_cast<int>(m_vecEdgeAmp.size()), m_nInst, m_bInstCavity));   // 20260928 ZJH ⑤b P4：逐个的加「幅值曲线 · #k」（P5a：穴位「k 号穴」）
}

// 20261031 ZJH 按下左键且落在阈值线附近时开始拖动，否则交给基类
void ProfileChart::mousePressEvent(QMouseEvent* pEvent) {
    if (pEvent->button() != Qt::LeftButton || m_vecProfile.isEmpty()) { QWidget::mousePressEvent(pEvent); return; }  // 20261031 ZJH 不是左键或没有曲线，不拦
    if (!nearThresholdLine(pEvent->position().toPoint().y())) { QWidget::mousePressEvent(pEvent); return; }          // 20261031 ZJH 没点在阈值线附近，不拦
    m_bDragging = true;  // 20261031 ZJH 进入拖动态
    update();            // 20261031 ZJH 重画，拖动时阈值线加粗
}

// 20261031 ZJH 未拖动时按位置换光标，拖动时跟着鼠标改阈值
void ProfileChart::mouseMoveEvent(QMouseEvent* pEvent) {
    const int nY = pEvent->position().toPoint().y();  // 20261031 ZJH 鼠标纵坐标
    if (!m_bDragging) {  // 20261031 ZJH 没在拖
        setCursor(!m_vecProfile.isEmpty() && nearThresholdLine(nY) ? Qt::SizeVerCursor : Qt::ArrowCursor);  // 20261031 ZJH 悬在阈值线附近显示上下拖的光标
        return;          // 20261031 ZJH 只换光标，不改阈值
    }
    const QRect r = plotRect();  // 20261031 ZJH 当前曲线区
    const ProfileScale s = profileScale(m_vecProfile, m_vecEdgeAmp, m_dThreshold);  // 20261031 ZJH 当前纵轴量程，用来把纵坐标换回数值
    // 20260915 ZJH 拖哪条线都一样：阈值 = |鼠标处的值|，最小 0.5（0 会让所有噪声都成边，卡尺的规格下限是 1）
    m_dThreshold = std::max(0.5, std::abs(yToValue(nY, s, r.top(), r.height())));
    update();  // 20261031 ZJH 阈值变了，重画
}

// 20261031 ZJH 松开时结束拖动，并把新阈值发给宿主
void ProfileChart::mouseReleaseEvent(QMouseEvent* pEvent) {
    if (!m_bDragging) { QWidget::mouseReleaseEvent(pEvent); return; }  // 20261031 ZJH 没在拖就交给基类
    m_bDragging = false;  // 20261031 ZJH 退出拖动态
    update();             // 20261031 ZJH 阈值线恢复常规粗细
    emit thresholdChanged(m_dThreshold);  // 20261031 ZJH 通知宿主写回阈值参数
}

}
