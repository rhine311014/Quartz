// 20261019 ZJH Q14b：见 SystemWidgets.h 头注
#include "SystemWidgets.h"
#include "Theme.h"   // 20261019 ZJH 空颜色跟主题；主题切换时重画

#include <QFontMetrics>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QToolTip>

#include <algorithm>   // 20261019 ZJH std::max / std::min
#include <cmath>       // 20261019 ZJH std::cos / std::sin（循环箭头的箭头朝向）
#include <functional>  // 20261019 ZJH std::function（画一颗按钮时传图标画法）

namespace quartz::ui {

namespace {

constexpr double kPi = 3.14159265358979323846;   // 20261019 ZJH 圆周率（角度换弧度）

// 20261019 ZJH 属性里的颜色：合法的 #rrggbb 用它，空或认不出用缺省（属性已按 UiCatalog 收拾过，这里只兜底）——同 DesignWidgets 的口径
QColor colorOr(const QString& str, const QColor& colDef) {
    const QColor col(str);                                    // 20261019 ZJH 空串构造出无效色
    return (!str.isEmpty() && col.isValid()) ? col : colDef;  // 20261019 ZJH 返回要用的颜色
}

// 20261019 ZJH 一格里居中的圆（按钮的圆）：四周留边距 = 短边的 1/10（1–4 px），直径 = 短边减两倍边距，至少 4。
// 评审 A-M4：原来固定减 8，种类最小 50 × 20 时横排的圆只剩 8 px、竖排 4 px，按不中
QRect circleIn(const QRect& rcCell) {
    const int nShort = std::min(rcCell.width(), rcCell.height());   // 20261019 ZJH 格子短边
    const int nMargin = std::clamp(nShort / 10, 1, 4);              // 20261019 ZJH 每边边距（小格子少留）
    const int nD = std::max(4, nShort - 2 * nMargin);               // 20261019 ZJH 直径
    return QRect(rcCell.x() + (rcCell.width() - nD) / 2, rcCell.y() + (rcCell.height() - nD) / 2, nD, nD);   // 20261019 ZJH 居中
}

// 20261019 ZJH 播放三角（▶）：在 rc（圆的外接正方形）里按比例画，略偏右（视觉重心）
void drawPlay(QPainter& p, const QRectF& rc, const QColor& col, double dScale = 1.0) {
    const double dS = rc.width() * dScale;                       // 20261019 ZJH 三角的边长基准
    const QPointF ptC = rc.center() + QPointF(dS * 0.05, 0.0);   // 20261019 ZJH 中心略偏右
    QPolygonF polyTri;   // 20261019 ZJH 尖朝右的三角
    polyTri << ptC + QPointF(-dS * 0.20, -dS * 0.24) << ptC + QPointF(-dS * 0.20, dS * 0.24) << ptC + QPointF(dS * 0.24, 0.0);   // 20261019 ZJH 左上、左下、右尖
    p.setPen(Qt::NoPen);     // 20261019 ZJH 不描边
    p.setBrush(col);         // 20261019 ZJH 实心
    p.drawPolygon(polyTri);  // 20261019 ZJH 画三角
}

// 20261019 ZJH 停止方块（■）
void drawStop(QPainter& p, const QRectF& rc, const QColor& col) {
    const double dSide = rc.width() * 0.36;   // 20261019 ZJH 方块边长
    p.setPen(Qt::NoPen);   // 20261019 ZJH 不描边
    p.setBrush(col);       // 20261019 ZJH 实心
    p.drawRect(QRectF(rc.center().x() - dSide / 2, rc.center().y() - dSide / 2, dSide, dSide));   // 20261019 ZJH 居中方块
}

// 20261019 ZJH 循环箭头：一段 300° 的弧 + 末端箭头。bClockwise 真 = 顺时针（⟳，连续运行）；假 = 逆时针（↺，复位）。
// dRatio = 弧所在圆的直径占 rc 的比例
void drawCycle(QPainter& p, const QRectF& rc, const QColor& col, bool bClockwise, double dRatio) {
    const double dD = rc.width() * dRatio;                 // 20261019 ZJH 弧所在圆的直径
    const QRectF rcArc(rc.center().x() - dD / 2, rc.center().y() - dD / 2, dD, dD);   // 20261019 ZJH 弧的外接正方形
    const double dPen = std::max(1.5, rc.width() * 0.07);   // 20261019 ZJH 线宽随按钮大小
    QPen penArc(col, dPen);   // 20261019 ZJH 图标色的线
    penArc.setCapStyle(Qt::FlatCap);   // 20261019 ZJH 平头（箭头接在末端）
    p.setPen(penArc);   // 20261019 ZJH 用这支笔画弧
    p.setBrush(Qt::NoBrush);   // 20261019 ZJH 弧不填
    const double dStart = 70.0;                                // 20261019 ZJH 起点角（度，逆时针为正，0 = 正右）
    const double dSweep = bClockwise ? -300.0 : 300.0;         // 20261019 ZJH 扫过的角度（负 = 顺时针）
    p.drawArc(rcArc, static_cast<int>(dStart * 16), static_cast<int>(dSweep * 16));   // 20261019 ZJH Qt 的角度单位是 1/16 度
    // 20261019 ZJH 末端箭头：末端点 E、沿扫向的切线方向 d、法向 n（屏幕 y 朝下，所以 sin 取负）
    const double dEnd = (dStart + dSweep) * kPi / 180.0;      // 20261019 ZJH 末端角（弧度）
    const double dR = dD / 2;                                  // 20261019 ZJH 半径
    const QPointF ptE = rcArc.center() + QPointF(dR * std::cos(dEnd), -dR * std::sin(dEnd));   // 20261019 ZJH 末端点
    const double dSign = bClockwise ? -1.0 : 1.0;              // 20261019 ZJH 角度增加的方向（逆时针 +1）
    const QPointF ptDir(-std::sin(dEnd) * dSign, -std::cos(dEnd) * dSign);   // 20261019 ZJH 切线方向（单位向量）
    const QPointF ptNorm(ptDir.y(), -ptDir.x());               // 20261019 ZJH 法向（垂直于切线）
    const double dA = rc.width() * 0.13;                       // 20261019 ZJH 箭头大小
    QPolygonF polyHead;   // 20261019 ZJH 箭头三角：尖在切线前方、底边跨在弧线两侧
    polyHead << ptE + ptDir * dA << ptE - ptDir * (dA * 0.3) + ptNorm * (dA * 0.75) << ptE - ptDir * (dA * 0.3) - ptNorm * (dA * 0.75);   // 20261019 ZJH 尖、底边两端
    p.setPen(Qt::NoPen);   // 20261019 ZJH 箭头不描边
    p.setBrush(col);       // 20261019 ZJH 实心
    p.drawPolygon(polyHead);   // 20261019 ZJH 画箭头
}

// 20261019 ZJH 单步（▶|）：三角 + 右边一道竖条——「只跑一次」
void drawStep(QPainter& p, const QRectF& rc, const QColor& col) {
    drawPlay(p, rc.translated(-rc.width() * 0.06, 0.0), col);   // 20261019 ZJH 三角略左移，给竖条让位
    const double dW = rc.width() * 0.07;                        // 20261019 ZJH 竖条宽
    const double dH = rc.width() * 0.48;                        // 20261019 ZJH 竖条高
    p.drawRect(QRectF(rc.center().x() + rc.width() * 0.22, rc.center().y() - dH / 2, dW, dH));   // 20261019 ZJH 竖条（画笔画刷沿用三角的）
}

}   // namespace

// ============================================================================ 执行控制

// 20261019 ZJH 执行控制：接主题、不抢焦点
RunControlWidget::RunControlWidget(QWidget* pParent) : QWidget(pParent) {
    setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 点按钮不抢焦点（同顶栏按钮：调机态里别的输入框的焦点不被夺走）
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 换主题重画
}

// 20261019 ZJH 按属性重配
void RunControlWidget::configure(const QVariantMap& mapProps) {
    m_bVertical = mapProps.value(QStringLiteral("layout")).toString() == QLatin1String("vertical");   // 20261019 ZJH 竖排（其余一律横排）
    m_bShowSingle = mapProps.value(QStringLiteral("showSingle"), true).toBool();   // 20261019 ZJH 缺键按显示
    m_strBg = mapProps.value(QStringLiteral("background")).toString();             // 20261019 ZJH 背景色
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 换上产线状态
void RunControlWidget::setLineState(const LineWidgetState& stLine) {
    // 20261019 ZJH 评审 A-I1：按住期间状态变了——按下的那颗变灰、或「连续」那颗的命令换了：取消这次按下（同 QAbstractButton 变灰时取消按下），
    // 不然松开会发出与按下时相反的命令（单次运行中按住「停止」、这一单做完回就绪，松开变成「启动」）
    if (m_nPressed == 1 && !stLine.bSingleEnabled) m_nPressed = 0;   // 20261019 ZJH 单次那颗变灰
    if (m_nPressed == 2 && (!stLine.bRunEnabled || stLine.eRunCmd != m_state.eRunCmd)) m_nPressed = 0;   // 20261019 ZJH 连续那颗变灰或换了命令
    if (stLine == m_state) return;   // 20261019 ZJH 评审 A-M3：一样就不重画（每条记录都会刷一遍）
    m_state = stLine;   // 20261019 ZJH 存下
    update();           // 20261019 ZJH 重画（字、灰不灰）
}

// 20261019 ZJH 此刻的背景色（见头文件）
QColor RunControlWidget::shownBackground() const {
    return colorOr(m_strBg, Theme::instance().tokens().colorPanel);   // 20261019 ZJH 配了用配的，空 = 主题面板色
}

// 20261019 ZJH 「单次」那颗的圆：显示时在第一格（横排左、竖排上）
QRect RunControlWidget::singleRect() const {
    if (!m_bShowSingle) return QRect();   // 20261019 ZJH 不显示：空
    const QRect rc = rect().adjusted(2, 2, -2, -2);   // 20261019 ZJH 留 2 px 边
    // 20261019 ZJH 第一格：横排取左半、竖排取上半
    const QRect rcCell = m_bVertical ? QRect(rc.x(), rc.y(), rc.width(), rc.height() / 2) : QRect(rc.x(), rc.y(), rc.width() / 2, rc.height());
    return circleIn(rcCell);   // 20261019 ZJH 格子里居中的圆
}

// 20261019 ZJH 「连续」那颗的圆：显示单次时在第二格，否则占满
QRect RunControlWidget::runRect() const {
    const QRect rc = rect().adjusted(2, 2, -2, -2);   // 20261019 ZJH 留 2 px 边
    if (!m_bShowSingle) return circleIn(rc);          // 20261019 ZJH 只有这一颗：整块
    // 20261019 ZJH 第二格：横排取右半、竖排取下半
    const QRect rcCell = m_bVertical ? QRect(rc.x(), rc.y() + rc.height() / 2, rc.width(), rc.height() - rc.height() / 2)
                                     : QRect(rc.x() + rc.width() / 2, rc.y(), rc.width() - rc.width() / 2, rc.height());   // 20261019 ZJH 横排：右半（奇数宽多出的 1 px 归它）
    return circleIn(rcCell);   // 20261019 ZJH 格子里居中的圆
}

// 20261019 ZJH 点在哪颗上（按圆判，不按外接矩形）
int RunControlWidget::hitButton(const QPoint& pt) const {
    const auto inCircle = [&pt](const QRect& rc) {   // 20261019 ZJH 点在不在这个圆里
        if (rc.isEmpty()) return false;   // 20261019 ZJH 没有这一颗
        const QPointF ptOff = QPointF(pt) - QRectF(rc).center();   // 20261019 ZJH 到圆心的偏移
        const double dR = rc.width() / 2.0;                         // 20261019 ZJH 半径
        return ptOff.x() * ptOff.x() + ptOff.y() * ptOff.y() <= dR * dR;   // 20261019 ZJH 在圆内（含边）
    };
    if (inCircle(singleRect())) return 1;   // 20261019 ZJH 单次
    if (inCircle(runRect())) return 2;      // 20261019 ZJH 连续
    return 0;                               // 20261019 ZJH 都不在
}

// 20261019 ZJH 某一点上的悬停字
QString RunControlWidget::tipAt(const QPoint& pt) const {
    const int nHit = hitButton(pt);   // 20261019 ZJH 在哪颗上
    if (nHit == 1) return m_state.strSingleTip;   // 20261019 ZJH 单次那颗的提示
    if (nHit == 2) return m_state.strRunTip;      // 20261019 ZJH 连续那颗的提示（同顶栏按钮）
    return QString();                             // 20261019 ZJH 都不在：不给
}

// 20261019 ZJH 悬停提示按鼠标在哪颗上给
bool RunControlWidget::event(QEvent* pEvent) {
    if (pEvent->type() == QEvent::ToolTip) {   // 20261019 ZJH 只管提示事件
        auto* pHelp = static_cast<QHelpEvent*>(pEvent);   // 20261019 ZJH 提示事件带鼠标位置
        const QString strTip = tipAt(pHelp->pos());        // 20261019 ZJH 这一点上的提示
        if (strTip.isEmpty()) {   // 20261019 ZJH 不在按钮上：收起提示
            QToolTip::hideText();   // 20261019 ZJH 收起已显示的提示
            pEvent->ignore();   // 20261019 ZJH 这一点上没有提示
        } else {   // 20261019 ZJH 在按钮上：显示它的提示（离开这颗的圆就收起）
            const int nHit = hitButton(pHelp->pos());   // 20261019 ZJH 在哪颗上
            QToolTip::showText(pHelp->globalPos(), strTip, this, nHit == 1 ? singleRect() : runRect());   // 20261019 ZJH 鼠标离开这颗的圆就自动收起
        }
        return true;   // 20261019 ZJH 提示事件处理完
    }
    return QWidget::event(pEvent);   // 20261019 ZJH 其余照常
}

// 20261019 ZJH 按下：记下按在哪颗上（灰的不算）
void RunControlWidget::mousePressEvent(QMouseEvent* pEvent) {
    m_nPressed = 0;   // 20261019 ZJH 先清
    if (pEvent->button() != Qt::LeftButton) return;   // 20261019 ZJH 只认左键
    const int nHit = hitButton(pEvent->position().toPoint());   // 20261019 ZJH 按在哪颗上
    if (nHit == 1 && m_state.bSingleEnabled) m_nPressed = 1;   // 20261019 ZJH 单次且可按
    else if (nHit == 2 && m_state.bRunEnabled) m_nPressed = 2;  // 20261019 ZJH 连续且可按
    update();   // 20261019 ZJH 画按下的样子
}

// 20261019 ZJH 松开：还在同一颗上才算点了。「可按」不再复核：按下时只认可按的（灰的不记按下），按住期间变灰或换命令 setLineState 当场取消按下，
// 走到这里的按下一定还可按（Q14b 变异 W08：原来的复核走不到，删）
void RunControlWidget::mouseReleaseEvent(QMouseEvent* pEvent) {
    const int nPressed = m_nPressed;   // 20261019 ZJH 按下时在哪颗上
    m_nPressed = 0;                    // 20261019 ZJH 松开即清
    update();                          // 20261019 ZJH 收起按下的样子
    if (pEvent->button() != Qt::LeftButton || nPressed == 0) return;   // 20261019 ZJH 不是左键或按下时没按在可按的按钮上
    if (hitButton(pEvent->position().toPoint()) != nPressed) return;   // 20261019 ZJH 滑出这一颗再松开：不算
    if (nPressed == 1) emit singleClicked();   // 20261019 ZJH 单次
    else emit runClicked(static_cast<int>(m_state.eRunCmd));   // 20261019 ZJH 连续 / 停止 / 复位（带上看到的命令）
}

// 20261019 ZJH 评审 A-I2：双击只吞掉（QWidget 缺省把双击当成又一次按下，第二次松开就成了第二次点击）
void RunControlWidget::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    pEvent->accept();   // 20261019 ZJH 收下、什么都不做（第一下的按下 / 松开已经算过一次）
}

// 20261019 ZJH 评审 A-M4：藏起来时清掉按下（按着的时候被藏起来收不到松开，再露面会一直画成压暗）
void RunControlWidget::hideEvent(QHideEvent* pEvent) {
    m_nPressed = 0;               // 20261019 ZJH 取消按下
    QWidget::hideEvent(pEvent);   // 20261019 ZJH 其余照常
}

// 20261019 ZJH 画：背景 + 两颗圆按钮 + 图标
void RunControlWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);   // 20261019 ZJH 在本部件上画
    p.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 圆与箭头要抗锯齿
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    QPainterPath pathBg;   // 20261019 ZJH 圆角背景
    pathBg.addRoundedRect(QRectF(rect()), t.nRadiusPx, t.nRadiusPx);   // 20261019 ZJH 整块圆角
    p.fillPath(pathBg, shownBackground());   // 20261019 ZJH 背景（空 = 主题面板色）
    // 20261019 ZJH 画一颗：圆（主色，按下时压暗）+ 图标（主色上的字色）；灰的降透明度
    const auto drawButton = [&p, &t](const QRect& rcCircle, bool bEnabled, bool bPressed, const std::function<void(const QRectF&, const QColor&)>& fnIcon) {
        if (rcCircle.isEmpty()) return;   // 20261019 ZJH 没有这一颗
        p.save();   // 20261019 ZJH 透明度只管这一颗
        p.setOpacity(bEnabled ? 1.0 : 0.35);   // 20261019 ZJH 灰掉：降透明度
        p.setPen(Qt::NoPen);   // 20261019 ZJH 圆不描边
        p.setBrush(bPressed ? t.colorPrimary.darker(130) : t.colorPrimary);   // 20261019 ZJH 主色（按下压暗）
        p.drawEllipse(QRectF(rcCircle));   // 20261019 ZJH 圆
        fnIcon(QRectF(rcCircle), t.colorOnAccent);   // 20261019 ZJH 图标
        p.restore();   // 20261019 ZJH 恢复透明度
    };
    // 20261019 ZJH 「单次」那颗：▶|
    drawButton(singleRect(), m_state.bSingleEnabled, m_nPressed == 1, [&p](const QRectF& rc, const QColor& col) { drawStep(p, rc, col); });
    // 20261019 ZJH 「连续」那颗：启动 = ⟳ + ▶；停止 = ■；复位 = ↺
    const vision::LineCommand eCmd = m_state.eRunCmd;   // 20261019 ZJH 此刻按下去发什么
    drawButton(runRect(), m_state.bRunEnabled, m_nPressed == 2, [&p, eCmd](const QRectF& rc, const QColor& col) {   // 20261019 ZJH 图标按此刻的命令画
        if (eCmd == vision::LineCommand::Stop || eCmd == vision::LineCommand::Abort) {   // 20261019 ZJH 在跑：停止
            drawStop(p, rc, col);   // 20261019 ZJH ■
        } else if (eCmd == vision::LineCommand::Reset) {   // 20261019 ZJH 出错 / 停机 / 未装配：复位
            drawCycle(p, rc, col, false, 0.56);   // 20261019 ZJH ↺（逆时针）
        } else {   // 20261019 ZJH 就绪 / 启动中：启动（连续运行）
            drawCycle(p, rc, col, true, 0.66);   // 20261019 ZJH 外圈循环箭头
            drawPlay(p, rc, col, 0.62);          // 20261019 ZJH 里面一个小三角
        }
    });
}

// ============================================================================ 执行状态

// 20261019 ZJH 执行状态：接主题
LineStateWidget::LineStateWidget(QWidget* pParent) : QWidget(pParent) {
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 换主题重画（空颜色跟主题）
    // 20261019 ZJH 初始状态（没有运行时）的悬停当场设好：setLineState 收到一样的状态会跳过，第一次交的正好是初始状态时悬停就空着
    setToolTip(m_state.strStateTip);
}

// 20261019 ZJH 按属性重配
void LineStateWidget::configure(const QVariantMap& mapProps) {
    m_strTextRunning = mapProps.value(QStringLiteral("textRunning")).toString();   // 20261019 ZJH 运行那套的字
    m_strTextStopped = mapProps.value(QStringLiteral("textStopped")).toString();   // 20261019 ZJH 停止那套的字
    m_strBgRunning = mapProps.value(QStringLiteral("bgRunning")).toString();       // 20261019 ZJH 运行那套的底色
    m_strBgStopped = mapProps.value(QStringLiteral("bgStopped")).toString();       // 20261019 ZJH 停止那套的底色
    m_strColor = mapProps.value(QStringLiteral("color")).toString();               // 20261019 ZJH 字色
    m_nFontPt = std::max(1, mapProps.value(QStringLiteral("fontPt"), 20).toInt());  // 20261019 ZJH 字号（至少 1，防 0 号字体告警）
    m_bBold = mapProps.value(QStringLiteral("bold")).toBool();                     // 20261019 ZJH 加粗
    const QString strAlign = mapProps.value(QStringLiteral("align")).toString();   // 20261019 ZJH 水平对齐
    const QString strValign = mapProps.value(QStringLiteral("valign")).toString();  // 20261019 ZJH 垂直对齐
    Qt::Alignment eH = Qt::AlignHCenter;   // 20261019 ZJH 缺省居中
    if (strAlign == QLatin1String("left")) eH = Qt::AlignLeft;          // 20261019 ZJH 靠左
    else if (strAlign == QLatin1String("right")) eH = Qt::AlignRight;   // 20261019 ZJH 靠右
    Qt::Alignment eV = Qt::AlignVCenter;   // 20261019 ZJH 缺省居中
    if (strValign == QLatin1String("top")) eV = Qt::AlignTop;               // 20261019 ZJH 靠上
    else if (strValign == QLatin1String("bottom")) eV = Qt::AlignBottom;    // 20261019 ZJH 靠下
    m_eAlign = eH | eV;   // 20261019 ZJH 合起来
    update();             // 20261019 ZJH 重画
}

// 20261019 ZJH 换上产线状态
void LineStateWidget::setLineState(const LineWidgetState& stLine) {
    if (stLine == m_state) return;      // 20261019 ZJH 评审 A-M3：一样就不重设悬停、不重画
    m_state = stLine;                   // 20261019 ZJH 存下
    setToolTip(stLine.strStateTip);     // 20261019 ZJH 悬停：顶栏运行态的全文（受控方、接管、出错原因不挤进字块，R3）
    update();                           // 20261019 ZJH 重画
}

// 20261019 ZJH 此刻画的字：运行 / 停止两套可配（空 = 状态字），出错 / 停机 / 忙一律状态字；没有运行时只画破折号
QString LineStateWidget::shownText() const {
    if (!m_state.bHasLine) return m_state.strStateText;   // 20261019 ZJH 没有运行时：不冒充任何一种状态
    if (m_state.eLook == LineLook::Running) return m_strTextRunning.isEmpty() ? m_state.strStateText : m_strTextRunning;   // 20261019 ZJH 运行那套
    if (m_state.eLook == LineLook::Stopped) return m_strTextStopped.isEmpty() ? m_state.strStateText : m_strTextStopped;   // 20261019 ZJH 停止那套
    return m_state.strStateText;   // 20261019 ZJH 出错 / 停机 / 忙：状态字（不给配，R3）
}

// 20261019 ZJH 此刻的底色：运行 / 停止两套可配（空 = 主题 OK 色 / 面板色），出错 / 停机 = 主题 NG 色，忙 = 主题警示色
QColor LineStateWidget::shownBackground() const {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    switch (m_state.eLook) {   // 20261019 ZJH 按配色套
    case LineLook::Running: return colorOr(m_strBgRunning, t.colorOk);   // 20261019 ZJH 运行
    case LineLook::Stopped: return colorOr(m_strBgStopped, t.colorPanel);   // 20261019 ZJH 停止
    case LineLook::Fault:   return t.colorNg;   // 20261019 ZJH 出错 / 停机
    case LineLook::Busy:    return t.colorWarnFill;   // 20261019 ZJH 忙
    }
    return t.colorPanel;   // 20261019 ZJH 不会到这里（枚举已穷举）
}

// 20261019 ZJH 此刻的字色：运行 / 停止两套配了就用；没配跟底色（彩底白字；停止那套没配底色 = 面板底，用主题字色）；
// 出错白字、忙深字（主题令牌成对给，对比度由 TestThemeContrast 钉住）
QColor LineStateWidget::shownTextColor() const {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    switch (m_state.eLook) {   // 20261019 ZJH 按配色套
    case LineLook::Running: return colorOr(m_strColor, t.colorOnAccent);   // 20261019 ZJH 运行：彩底白字
    case LineLook::Stopped: return colorOr(m_strColor, m_strBgStopped.isEmpty() ? t.colorText : t.colorOnAccent);   // 20261019 ZJH 停止：面板底主题字色 / 彩底白字
    case LineLook::Fault:   return t.colorOnAccent;   // 20261019 ZJH 出错 / 停机：NG 底白字
    case LineLook::Busy:    return t.colorOnWarn;     // 20261019 ZJH 忙：琥珀底深字
    }
    return t.colorText;   // 20261019 ZJH 不会到这里（枚举已穷举）
}

// 20261019 ZJH 此刻的字体（见头文件）
QFont LineStateWidget::shownFont() const {
    QFont fontText(Theme::instance().tokens().strFontFamily, m_nFontPt);   // 20261019 ZJH 主题字体 + 自己的字号
    fontText.setBold(m_bBold);   // 20261019 ZJH 加粗
    return fontText;             // 20261019 ZJH 交回
}

// 20261019 ZJH 画：圆角底 + 按宽省略的字
void LineStateWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);   // 20261019 ZJH 在本部件上画
    p.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 圆角抗锯齿
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    QPainterPath pathBlock;   // 20261019 ZJH 圆角字块
    pathBlock.addRoundedRect(QRectF(rect()), t.nRadiusPx, t.nRadiusPx);   // 20261019 ZJH 整块圆角
    p.fillPath(pathBlock, shownBackground());   // 20261019 ZJH 底色
    const QFont fontText = shownFont();   // 20261019 ZJH 字体（与用例核对的是同一个）
    p.setFont(fontText);         // 20261019 ZJH 用这个字体
    p.setPen(shownTextColor());   // 20261019 ZJH 字色
    const QRect rcText = rect().adjusted(6, 2, -6, -2);   // 20261019 ZJH 左右留 6 px、上下 2 px
    // 20261019 ZJH 按宽省略（字块常常很小：不省略的字会画出控件；全文在悬停里）
    const QString strShown = QFontMetrics(fontText).elidedText(shownText(), Qt::ElideRight, std::max(0, rcText.width()));
    p.drawText(rcText, static_cast<int>(shownAlignment()), strShown);   // 20261019 ZJH 按对齐画
}

// ============================================================================ 接管开关

// 20261019 ZJH 接管开关：接主题、不抢焦点
TakeOverWidget::TakeOverWidget(QWidget* pParent) : QWidget(pParent) {
    setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 拨开关不抢焦点
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });   // 20261019 ZJH 换主题重画
    setToolTip(m_state.strTakeOverTip);   // 20261019 ZJH 初始状态（没有运行时）的悬停当场设好（同执行状态）
}

// 20261019 ZJH 按属性重配
void TakeOverWidget::configure(const QVariantMap& mapProps) {
    m_strBgOn = mapProps.value(QStringLiteral("bgOn")).toString();       // 20261019 ZJH 开的底色
    m_strBgOff = mapProps.value(QStringLiteral("bgOff")).toString();     // 20261019 ZJH 关的底色
    m_strHandle = mapProps.value(QStringLiteral("handle")).toString();   // 20261019 ZJH 句柄色
    update();   // 20261019 ZJH 重画
}

// 20261019 ZJH 换上产线状态（开合、可不可拨、悬停）
void TakeOverWidget::setLineState(const LineWidgetState& stLine) {
    // 20261019 ZJH 评审 A-I1：按住期间变得不可拨、或开合变了：取消这次按下（松开不再发「想要的开合」）
    if (m_bPressed && (!stLine.bTakeOverEnabled || stLine.bTakeOverOn != m_state.bTakeOverOn)) m_bPressed = false;
    if (stLine == m_state) return;         // 20261019 ZJH 评审 A-M3：一样就不重设悬停、不重画
    m_state = stLine;                      // 20261019 ZJH 存下
    setToolTip(stLine.strTakeOverTip);     // 20261019 ZJH 悬停：谁接管的、受控方是谁；不能拨时说为什么
    update();                              // 20261019 ZJH 重画
}

// 20261019 ZJH 轨道：整块留 2 px 边（随控件伸缩，同 MERLIC）
QRect TakeOverWidget::trackRect() const {
    return rect().adjusted(2, 2, -2, -2);   // 20261019 ZJH 轨道矩形
}

// 20261019 ZJH 轨道颜色：开 = 接管时底色（空 = 主题 OK 色），关 = 未接管时底色（空 = 主题暗字色）
QColor TakeOverWidget::trackColor() const {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    return m_state.bTakeOverOn ? colorOr(m_strBgOn, t.colorOk) : colorOr(m_strBgOff, t.colorTextDim);   // 20261019 ZJH 按开合取
}

// 20261019 ZJH 句柄的圆：轨道里，关在左、开在右（四周留 3 px）
QRectF TakeOverWidget::handleRect() const {
    const QRectF rcTrack(trackRect());   // 20261019 ZJH 轨道
    // 20261019 ZJH 句柄直径：轨道高减 6，且不超过轨道宽的一半减 6（评审 A-M4：高大于宽时原来画出轨道、开关两个位置重叠）
    const double dD = std::max(4.0, std::min(rcTrack.height(), rcTrack.width() / 2.0) - 6.0);
    const double dX = m_state.bTakeOverOn ? rcTrack.right() - 3.0 - dD : rcTrack.left() + 3.0;   // 20261019 ZJH 句柄左边
    return QRectF(dX, rcTrack.center().y() - dD / 2, dD, dD);   // 20261019 ZJH 句柄外接正方形
}

// 20261019 ZJH 句柄色（见头文件）
QColor TakeOverWidget::handleColor() const {
    return colorOr(m_strHandle, Theme::instance().tokens().colorOnAccent);   // 20261019 ZJH 配了用配的，空 = 主色上的字色（白）
}

// 20261019 ZJH 按下：在轨道上且可拨才记下
void TakeOverWidget::mousePressEvent(QMouseEvent* pEvent) {
    m_bPressed = pEvent->button() == Qt::LeftButton && m_state.bTakeOverEnabled && trackRect().contains(pEvent->position().toPoint());   // 20261019 ZJH 左键、可拨、按在轨道上
}

// 20261019 ZJH 松开：还在轨道上才算拨了——发「想要的开合」，开合本身等运行时的状态回来再变。「可拨」不再复核：按下时只认可拨的，
// 按住期间变得不可拨或开合变了 setLineState 当场取消按下（Q14b 变异 W22：原来的复核走不到，删）
void TakeOverWidget::mouseReleaseEvent(QMouseEvent* pEvent) {
    const bool bPressed = m_bPressed;   // 20261019 ZJH 按下时在轨道上
    m_bPressed = false;                 // 20261019 ZJH 松开即清
    if (!bPressed || pEvent->button() != Qt::LeftButton) return;   // 20261019 ZJH 没按在轨道上或不是左键
    if (!trackRect().contains(pEvent->position().toPoint())) return;   // 20261019 ZJH 滑出轨道再松开：不算
    emit toggleRequested(!m_state.bTakeOverOn);   // 20261019 ZJH 关 → 想接管；开 → 想交还
}

// 20261019 ZJH 评审 A-I2：双击只吞掉（不然第二下又拨一次：接管又交还、记两条审计）
void TakeOverWidget::mouseDoubleClickEvent(QMouseEvent* pEvent) {
    pEvent->accept();   // 20261019 ZJH 收下、什么都不做
}

// 20261019 ZJH 评审 A-M4：藏起来时清掉按下
void TakeOverWidget::hideEvent(QHideEvent* pEvent) {
    m_bPressed = false;           // 20261019 ZJH 取消按下
    QWidget::hideEvent(pEvent);   // 20261019 ZJH 其余照常
}

// 20261019 ZJH 画：轨道 + 句柄 + 句柄上的锁（关 = 锁上、开 = 打开）
void TakeOverWidget::paintEvent(QPaintEvent*) {
    QPainter p(this);   // 20261019 ZJH 在本部件上画
    p.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 圆角与圆抗锯齿
    p.setOpacity(m_state.bTakeOverEnabled ? 1.0 : 0.4);   // 20261019 ZJH 不可拨：整块降透明度
    const QRectF rcTrack(trackRect());   // 20261019 ZJH 轨道
    const double dRadius = rcTrack.height() / 2;   // 20261019 ZJH 两头半圆
    QPainterPath pathTrack;   // 20261019 ZJH 胶囊形轨道
    pathTrack.addRoundedRect(rcTrack, dRadius, dRadius);   // 20261019 ZJH 圆角 = 半高
    const QColor colTrack = trackColor();   // 20261019 ZJH 此刻轨道色
    p.fillPath(pathTrack, colTrack);   // 20261019 ZJH 填轨道
    // 20261019 ZJH 句柄：轨道里的圆，关在左、开在右（与用例核对的是同一个矩形）
    const QRectF rcHandle = handleRect();   // 20261019 ZJH 句柄外接正方形
    const double dD = rcHandle.width();     // 20261019 ZJH 句柄直径（锁按它的比例画）
    p.setPen(Qt::NoPen);   // 20261019 ZJH 不描边
    p.setBrush(handleColor());   // 20261019 ZJH 句柄色（空 = 主色上的字色，白）
    p.drawEllipse(rcHandle);   // 20261019 ZJH 画句柄
    // 20261019 ZJH 锁：锁身（小圆角矩形）+ 锁梁（弧）。开着时锁梁往上抬、右脚离开锁身
    const QPointF ptC = rcHandle.center();     // 20261019 ZJH 句柄中心
    const double dBodyW = dD * 0.44;           // 20261019 ZJH 锁身宽
    const double dBodyH = dD * 0.32;           // 20261019 ZJH 锁身高
    const QRectF rcBody(ptC.x() - dBodyW / 2, ptC.y() - dBodyH * 0.15, dBodyW, dBodyH);   // 20261019 ZJH 锁身（略偏下）
    p.setBrush(colTrack);   // 20261019 ZJH 锁用轨道色（压在白句柄上看得清）
    p.drawRoundedRect(rcBody, dD * 0.05, dD * 0.05);   // 20261019 ZJH 画锁身
    const double dShackleW = dBodyW * 0.64;    // 20261019 ZJH 锁梁宽
    const double dLift = m_state.bTakeOverOn ? dBodyH * 0.45 : 0.0;   // 20261019 ZJH 开着时锁梁抬起的高度
    const QRectF rcShackle(ptC.x() - dShackleW / 2, rcBody.top() - dShackleW * 0.62 - dLift, dShackleW, dShackleW * 1.1);   // 20261019 ZJH 锁梁所在的椭圆
    QPen penShackle(colTrack, std::max(1.2, dD * 0.08));   // 20261019 ZJH 锁梁线宽随句柄大小
    p.setPen(penShackle);   // 20261019 ZJH 用这支笔画锁梁
    p.setBrush(Qt::NoBrush);   // 20261019 ZJH 弧不填
    p.drawArc(rcShackle, 0, 180 * 16);   // 20261019 ZJH 上半弧
    // 20261019 ZJH 两只脚：关着时两脚都插进锁身；开着时只有左脚连着锁身（右脚悬空）
    const double dFootTop = rcShackle.center().y();   // 20261019 ZJH 弧的端点高度
    p.drawLine(QPointF(rcShackle.left(), dFootTop), QPointF(rcShackle.left(), rcBody.top()));   // 20261019 ZJH 左脚
    if (!m_state.bTakeOverOn) p.drawLine(QPointF(rcShackle.right(), dFootTop), QPointF(rcShackle.right(), rcBody.top()));   // 20261019 ZJH 右脚（只在关着时）
}

}
