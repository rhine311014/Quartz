// 20261103 ZJH S1b 检测工位调机态的步骤条（见头文件）
#include "StepBar.h"
#include "IconNames.h"   // 20261103 ZJH 分隔符与「做完」圆标里的图标名（P3-b：字面量里不放符号当图标）
#include "Icons.h"       // 20261103 ZJH iconImage：按令牌色画线性图标
#include "Theme.h"       // 20261103 ZJH 主题令牌（三种状态色、高亮底色、字色）
#include "UiMetrics.h"   // 20261103 ZJH 圆角、字号刻度

#include <QCoreApplication>   // 20261103 ZJH 悬停提示的界面文字
#include <QFontMetrics>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>
#include <algorithm>          // 20261103 ZJH std::max / std::min

namespace quartz::ui {

namespace {
constexpr int kBarHeight = 32;      // 20261103 ZJH 步骤条理想高（摆在 44 px 的编辑器顶栏里竖直居中）
constexpr int kMinWhyShown = 24;    // 20261103 ZJH 说明能写的宽不到这个就整句不写（只剩一个省略号没意义；悬停照样看全文）
constexpr int kIconPx = 12;         // 20261103 ZJH 分隔 chevron 与圆标里勾的边长（逻辑像素）
}  // namespace

// 20261103 ZJH 构造：六个空签（名字有、说明空、全未做），鼠标移动要报（悬停底色）
StepBar::StepBar(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("stepBar"));   // 20261103 ZJH 用例与样式按名字找
    setMouseTracking(true);                     // 20261103 ZJH 不按键也收鼠标移动（悬停底色）
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);   // 20261103 ZJH 横向可在最小宽与理想宽之间伸缩；竖向固定
    QVector<InspectStepInfo> vec;               // 20261103 ZJH 缺省六步
    for (int i = 0; i < kInspectStepCount; ++i) {   // 20261103 ZJH 逐步
        InspectStepInfo s;                      // 20261103 ZJH 这一步
        s.step = static_cast<InspectStep>(i);   // 20261103 ZJH 哪一步
        vec.push_back(s);                       // 20261103 ZJH 收下（缺省未做、说明空）
    }
    setSteps(vec);   // 20261103 ZJH 摆上
    // 20261103 ZJH 换主题：颜色全按令牌现取，重画即可
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

// 20261103 ZJH 换六步：不是 6 项（不该发生）时按枚举顺序补齐；说明变了理想宽就变了，让布局重问
void StepBar::setSteps(const QVector<InspectStepInfo>& vecSteps) {
    QVector<InspectStepInfo> vec;   // 20261103 ZJH 整理后的六步
    for (int i = 0; i < kInspectStepCount; ++i) {   // 20261103 ZJH 逐步
        InspectStepInfo s;          // 20261103 ZJH 缺省：未做、说明空
        s.step = static_cast<InspectStep>(i);   // 20261103 ZJH 哪一步
        for (const InspectStepInfo& in : vecSteps) {   // 20261103 ZJH 在给的里面找这一步
            if (in.step == s.step) { s = in; break; }  // 20261103 ZJH 找到就用它
        }
        vec.push_back(s);           // 20261103 ZJH 收下
    }
    // 20261104 ZJH P1 评审第 3 条：六步一样都没变（流程框每来一份结果都会重算一遍）——不让布局重问、不重算签位、不重画
    if (vec == m_vecSteps) return;
    m_vecSteps = vec;      // 20261103 ZJH 换上
    updateGeometry();      // 20261103 ZJH 理想宽可能变了：布局重问
    relayoutRects();       // 20261103 ZJH 按此刻宽度重算每签
    update();              // 20261103 ZJH 重画
}

// 20261103 ZJH 当前步：变了才重画
void StepBar::setCurrentStep(InspectStep step) {
    if (m_eCurrent == step) return;   // 20261103 ZJH 没变
    m_eCurrent = step;                // 20261103 ZJH 记下
    update();                         // 20261103 ZJH 重画（底色高亮跟着走）
}

// 20261103 ZJH 一步的状态色：做完绿、标黄琥珀、未做次要色（都取主题令牌）
QColor StepBar::stateColor(InspectStep step) const {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261103 ZJH 当前令牌
    const int nIndex = static_cast<int>(step);           // 20261103 ZJH 下标
    if (nIndex < 0 || nIndex >= m_vecSteps.size()) return t.colorTextDim;   // 20261103 ZJH 越界：次要色
    switch (m_vecSteps.at(nIndex).state) {               // 20261103 ZJH 按状态
    case InspectStepState::Done: return t.colorOkText;     // 20261103 ZJH 做完：绿
    case InspectStepState::Warn: return t.colorWarnText;   // 20261103 ZJH 标黄：琥珀
    case InspectStepState::Todo: break;                    // 20261103 ZJH 未做：落到下面
    }
    return t.colorTextDim;   // 20261103 ZJH 未做：次要色
}

// 20261103 ZJH 这一签此刻的矩形（越界 = 空矩形）
QRect StepBar::stepRect(InspectStep step) const {
    const int nIndex = static_cast<int>(step);   // 20261103 ZJH 下标
    return (nIndex >= 0 && nIndex < m_vecRects.size()) ? m_vecRects.at(nIndex) : QRect();   // 20261103 ZJH 交回
}

// 20261103 ZJH 这一签的悬停全文：「名字：说明」+ 点了去哪
QString StepBar::stepToolTip(InspectStep step) const {
    const int nIndex = static_cast<int>(step);   // 20261103 ZJH 下标
    if (nIndex < 0 || nIndex >= m_vecSteps.size()) return QString();   // 20261103 ZJH 越界：没有
    const InspectStepInfo& s = m_vecSteps.at(nIndex);   // 20261103 ZJH 这一步
    // 20261103 ZJH 第一行（20261104 ZJH P3b 顺手：「名字：说明」的冒号原来是裸字面量，i18n check 报漏包——放进 translate，英文界面用半角冒号）
    const QString strHead = s.strWhy.isEmpty() ? inspectStepName(s.step) : QCoreApplication::translate("quartz::ui::StepBar", "%1：%2").arg(inspectStepName(s.step), s.strWhy);
    QString strGo;   // 20261103 ZJH 第二行：点了去哪
    switch (s.eGo) {   // 20261103 ZJH 按去处
    case InspectStepGo::Tool:    strGo = QCoreApplication::translate("quartz::ui::StepBar", "点一下选中「%1」").arg(s.strTool); break;   // 20261103 ZJH 选中工具
    case InspectStepGo::Library: strGo = QCoreApplication::translate("quartz::ui::StepBar", "还没有这类工具：点一下在左下工具库里找"); break;   // 20261103 ZJH 去工具库
    case InspectStepGo::Page:    strGo = QCoreApplication::translate("quartz::ui::StepBar", "点一下打开这一步"); break;   // 20261103 ZJH 去步骤页
    }
    return strHead + QLatin1Char('\n') + strGo;   // 20261103 ZJH 两行
}

// 20261103 ZJH 用例口：点这一签（与鼠标点同一条路：发 stepClicked）
bool StepBar::clickStep(InspectStep step) {
    const int nIndex = static_cast<int>(step);                    // 20261103 ZJH 下标
    if (nIndex < 0 || nIndex >= m_vecSteps.size()) return false;  // 20261103 ZJH 没有这一签
    emit stepClicked(step);                                       // 20261103 ZJH 报点了哪一步
    return true;                                                  // 20261103 ZJH 点到了
}

// 20261103 ZJH 第 nIndex 签名字的宽：按加粗量（当前步加粗，平时也按粗的留位，签不跟着高亮左右跳）
int StepBar::nameWidth(int nIndex) const {
    QFont f = font();   // 20261103 ZJH 正文字体
    f.setBold(true);    // 20261103 ZJH 按加粗量
    return QFontMetrics(f).horizontalAdvance(inspectStepName(m_vecSteps.value(nIndex).step));   // 20261103 ZJH 名字宽
}

// 20261103 ZJH 第 nIndex 签说明写全的宽（辅助字号；封顶，再长省略）
int StepBar::whyWidth(int nIndex) const {
    const QString strWhy = m_vecSteps.value(nIndex).strWhy;   // 20261103 ZJH 说明
    if (strWhy.isEmpty()) return 0;                           // 20261103 ZJH 没有说明：不占位
    QFont f = font();                                         // 20261103 ZJH 辅助字号
    f.setPointSize(uiTokens().nCaptionPt);                    // 20261103 ZJH 9 pt
    return std::min(QFontMetrics(f).horizontalAdvance(strWhy), m_m.nWhyMax);   // 20261103 ZJH 写全的宽，封顶
}

// 20261103 ZJH 六签不含说明的总宽：每签留白 + 圆标 + 缝 + 名字，签与签之间一格「›」
int StepBar::fixedWidth() const {
    int nW = 0;   // 20261103 ZJH 累加
    for (int i = 0; i < m_vecSteps.size(); ++i) {   // 20261103 ZJH 逐签
        if (i > 0) nW += m_m.nArrow;                // 20261103 ZJH 分隔符
        nW += m_m.nPad + m_m.nBadge + m_m.nGap + nameWidth(i) + m_m.nPad;   // 20261103 ZJH 这一签的固定部分
    }
    return nW;   // 20261103 ZJH 交回
}

// 20261103 ZJH 理想宽：固定部分 + 每签说明写全（各自封顶）
QSize StepBar::sizeHint() const {
    int nW = fixedWidth();   // 20261103 ZJH 固定部分
    for (int i = 0; i < m_vecSteps.size(); ++i) {   // 20261103 ZJH 逐签加说明
        const int nWhy = whyWidth(i);               // 20261103 ZJH 说明写全的宽
        if (nWhy > 0) nW += m_m.nGap + nWhy;        // 20261103 ZJH 有说明才加（连缝）
    }
    return QSize(nW, kBarHeight);   // 20261103 ZJH 交回
}

// 20261103 ZJH 最小宽：说明全省略（悬停看全文），只剩圆标、名字与分隔符——挂进顶栏不撑窗口最小宽
QSize StepBar::minimumSizeHint() const {
    return QSize(fixedWidth(), kBarHeight);   // 20261103 ZJH 交回
}

// 20261103 ZJH 按此刻宽度重算每签：多出来的宽按各签说明写全的宽成比例分（宽够就都写全）
void StepBar::relayoutRects() {
    const int nFixed = fixedWidth();                 // 20261103 ZJH 固定部分
    int nNeed = 0;                                   // 20261103 ZJH 说明都写全还要多少宽（含缝）
    QVector<int> vecWhy;                             // 20261103 ZJH 每签说明写全的宽
    for (int i = 0; i < m_vecSteps.size(); ++i) {    // 20261103 ZJH 逐签
        vecWhy.push_back(whyWidth(i));               // 20261103 ZJH 记下
        if (vecWhy.back() > 0) nNeed += m_m.nGap + vecWhy.back();   // 20261103 ZJH 有说明才要宽
    }
    const int nExtra = std::max(0, width() - nFixed);   // 20261103 ZJH 固定部分之外还剩多少
    const double dRatio = nNeed > 0 ? std::min(1.0, static_cast<double>(nExtra) / nNeed) : 0.0;   // 20261103 ZJH 说明能写全的比例
    const int nH = std::min(height(), kBarHeight - 4);   // 20261103 ZJH 签的高（比条矮一点，高亮底色上下留缝）
    const int nTop = (height() - nH) / 2;                // 20261103 ZJH 竖直居中
    m_vecRects.clear();      // 20261103 ZJH 重算矩形
    m_vecWhyShown.clear();   // 20261103 ZJH 重算说明宽
    int nX = 0;              // 20261103 ZJH 从左往右摆
    for (int i = 0; i < m_vecSteps.size(); ++i) {   // 20261103 ZJH 逐签
        if (i > 0) nX += m_m.nArrow;                // 20261103 ZJH 先让出分隔符
        int nWhy = static_cast<int>(vecWhy.at(i) * dRatio);   // 20261103 ZJH 这一签说明分到的宽
        if (nWhy < kMinWhyShown) nWhy = 0;          // 20261103 ZJH 太窄：整句不写
        const int nW = m_m.nPad + m_m.nBadge + m_m.nGap + nameWidth(i) + (nWhy > 0 ? m_m.nGap + nWhy : 0) + m_m.nPad;   // 20261103 ZJH 这一签的宽
        m_vecRects.push_back(QRect(nX, nTop, nW, nH));   // 20261103 ZJH 记下矩形
        m_vecWhyShown.push_back(nWhy);                   // 20261103 ZJH 记下说明宽
        nX += nW;                                        // 20261103 ZJH 往右挪
    }
}

// 20261103 ZJH 这一点落在哪一签
int StepBar::stepAt(const QPoint& pt) const {
    for (int i = 0; i < m_vecRects.size(); ++i) {    // 20261103 ZJH 逐签
        if (m_vecRects.at(i).contains(pt)) return i; // 20261103 ZJH 落在这一签
    }
    return -1;   // 20261103 ZJH 都没落上
}

// 20261103 ZJH 宽度变了：重算每签
void StepBar::resizeEvent(QResizeEvent* pEvent) {
    QWidget::resizeEvent(pEvent);   // 20261103 ZJH 先走基类
    relayoutRects();                // 20261103 ZJH 按新宽度重算
}

// 20261103 ZJH 画六签：分隔符、高亮 / 悬停底色、圆标、名字、说明
void StepBar::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261103 ZJH 当前令牌
    QPainter p(this);                                    // 20261103 ZJH 画笔
    p.setRenderHint(QPainter::Antialiasing, true);       // 20261103 ZJH 圆标、圆角抗锯齿
    QFont fName = font();                                // 20261103 ZJH 名字的字体
    QFont fWhy = font();                                 // 20261103 ZJH 说明的字体
    fWhy.setPointSize(uiTokens().nCaptionPt);            // 20261103 ZJH 说明用辅助字号
    QFont fBadge = font();                               // 20261103 ZJH 圆标里那个字
    fBadge.setPointSize(uiTokens().nCaptionPt);          // 20261103 ZJH 辅助字号
    fBadge.setBold(true);                                // 20261103 ZJH 加粗
    for (int i = 0; i < m_vecSteps.size() && i < m_vecRects.size(); ++i) {   // 20261103 ZJH 逐签
        const InspectStepInfo& s = m_vecSteps.at(i);     // 20261103 ZJH 这一步
        const QRect rc = m_vecRects.at(i);               // 20261103 ZJH 这一签的矩形
        const bool bCur = (s.step == m_eCurrent);        // 20261103 ZJH 是不是当前步
        if (i > 0) {                                     // 20261103 ZJH 签前面的「›」：画向右的 chevron 图标（最暗的字色，只是分隔）
            const QRect rcArrow(rc.left() - m_m.nArrow + (m_m.nArrow - kIconPx) / 2, rc.center().y() - kIconPx / 2 + 1, kIconPx, kIconPx);   // 20261103 ZJH 分隔格正中
            p.drawImage(rcArrow, iconImage(QString::fromLatin1(icons::kChevronRight), t.colorTextFaint, kIconPx, devicePixelRatioF()));   // 20261103 ZJH 按缩放比画，不发糊
        }
        if (bCur || i == m_nHover) {                     // 20261103 ZJH 当前步高亮 / 悬停底色
            QPainterPath path;                           // 20261103 ZJH 圆角矩形
            path.addRoundedRect(QRectF(rc).adjusted(0.5, 0.5, -0.5, -0.5), uiTokens().nRadiusSm, uiTokens().nRadiusSm);   // 20261103 ZJH 小圆角
            p.fillPath(path, bCur ? t.colorSelected : t.colorRaised);   // 20261103 ZJH 当前步用选中底色、悬停用抬起色
            if (bCur) {                                  // 20261103 ZJH 当前步再描一圈强调色
                p.setPen(QPen(t.colorAccent, 1.0));      // 20261103 ZJH 1 px 强调色
                p.drawPath(path);                        // 20261103 ZJH 描边
            }
        }
        // 20261103 ZJH 圆标：做完实心绿 ✓、标黄实心琥珀 !、未做空心次要色 + 序号
        const QRectF rcBadge(rc.left() + m_m.nPad, rc.center().y() - m_m.nBadge / 2.0 + 0.5, m_m.nBadge, m_m.nBadge);   // 20261103 ZJH 圆标位置
        QString strBadge;     // 20261103 ZJH 圆标里的字（做完画勾图标，不写字）
        QColor colBadgeText;  // 20261103 ZJH 圆标里的字色
        if (s.state == InspectStepState::Done) {         // 20261103 ZJH 做完
            p.setPen(Qt::NoPen);                         // 20261103 ZJH 不描边
            p.setBrush(t.colorOk);                       // 20261103 ZJH 合格填充色
            colBadgeText = t.colorOnAccent;              // 20261103 ZJH 压在彩色块上的字色（勾图标用它）
        } else if (s.state == InspectStepState::Warn) {  // 20261103 ZJH 标黄
            p.setPen(Qt::NoPen);                         // 20261103 ZJH 不描边
            p.setBrush(t.colorWarnFill);                 // 20261103 ZJH 琥珀填充
            strBadge = QStringLiteral("!");              // i18n: skip（符号）
            colBadgeText = t.colorOnWarn;                // 20261103 ZJH 压在琥珀上的字色
        } else {                                         // 20261103 ZJH 未做
            p.setPen(QPen(t.colorTextDim, 1.0));         // 20261103 ZJH 次要色描边
            p.setBrush(Qt::NoBrush);                     // 20261103 ZJH 空心
            strBadge = QString::number(i + 1);           // 20261103 ZJH 序号
            colBadgeText = t.colorTextDim;               // 20261103 ZJH 次要色
        }
        p.drawEllipse(rcBadge.adjusted(0.5, 0.5, -0.5, -0.5));   // 20261103 ZJH 画圆
        p.setBrush(Qt::NoBrush);                         // 20261103 ZJH 后面写字不填充
        p.setPen(colBadgeText);                          // 20261103 ZJH 圆标字色
        p.setFont(fBadge);                               // 20261103 ZJH 圆标字体
        if (s.state == InspectStepState::Done) {         // 20261103 ZJH 做完：圆里画勾图标
            const QRectF rcCheck(rcBadge.center().x() - kIconPx / 2.0, rcBadge.center().y() - kIconPx / 2.0, kIconPx, kIconPx);   // 20261103 ZJH 圆心
            p.drawImage(rcCheck, iconImage(QString::fromLatin1(icons::kCheck), colBadgeText, kIconPx, devicePixelRatioF()));      // 20261103 ZJH 勾
        } else {                                         // 20261103 ZJH 标黄 / 未做：写字
            p.drawText(rcBadge, Qt::AlignCenter, strBadge);   // 20261103 ZJH 写圆标里的字（! / 序号）
        }
        // 20261103 ZJH 名字：当前步加粗；未做（不是当前步）用次要色，别的用正文色
        fName.setBold(bCur);                             // 20261103 ZJH 当前步加粗
        p.setFont(fName);                                // 20261103 ZJH 名字字体
        p.setPen(s.state == InspectStepState::Todo && !bCur ? t.colorTextDim : t.colorText);   // 20261103 ZJH 名字字色
        const int nNameX = static_cast<int>(rcBadge.right()) + m_m.nGap;   // 20261103 ZJH 名字左边
        const int nNameW = nameWidth(i);                 // 20261103 ZJH 名字宽
        p.drawText(QRect(nNameX, rc.top(), nNameW, rc.height()), Qt::AlignLeft | Qt::AlignVCenter, inspectStepName(s.step));   // 20261103 ZJH 写名字
        const int nWhy = m_vecWhyShown.value(i);         // 20261103 ZJH 说明能写多宽
        if (nWhy <= 0 || s.strWhy.isEmpty()) continue;   // 20261103 ZJH 不写说明
        p.setFont(fWhy);                                 // 20261103 ZJH 说明字体
        p.setPen(stateColor(s.step));                    // 20261103 ZJH 说明用状态色（做完绿、标黄琥珀、未做次要色）
        const QString strShown = QFontMetrics(fWhy).elidedText(s.strWhy, Qt::ElideRight, nWhy);   // 20261103 ZJH 放不下从右边省略
        p.drawText(QRect(nNameX + nNameW + m_m.nGap, rc.top(), nWhy, rc.height()), Qt::AlignLeft | Qt::AlignVCenter, strShown);   // 20261103 ZJH 写说明
    }
}

// 20261103 ZJH 点中哪一签就报哪一步（只认左键）
void StepBar::mousePressEvent(QMouseEvent* pEvent) {
    const int nIndex = stepAt(pEvent->position().toPoint());   // 20261103 ZJH 落在哪一签
    if (pEvent->button() != Qt::LeftButton || nIndex < 0) {    // 20261103 ZJH 不是左键 / 没点中签
        QWidget::mousePressEvent(pEvent);                      // 20261103 ZJH 交基类
        return;                                                // 20261103 ZJH 不报
    }
    clickStep(m_vecSteps.at(nIndex).step);                     // 20261103 ZJH 与用例口同一条路
}

// 20261103 ZJH 悬停的签换底色（变了才重画）
void StepBar::mouseMoveEvent(QMouseEvent* pEvent) {
    const int nIndex = stepAt(pEvent->position().toPoint());   // 20261103 ZJH 此刻悬停在哪一签
    setCursor(nIndex >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);   // 20261103 ZJH 签上是手形（点得动）
    if (nIndex == m_nHover) return;                            // 20261103 ZJH 没变
    m_nHover = nIndex;                                         // 20261103 ZJH 记下
    update();                                                  // 20261103 ZJH 重画
}

// 20261103 ZJH 鼠标离开：悬停底色收掉
void StepBar::leaveEvent(QEvent* pEvent) {
    QWidget::leaveEvent(pEvent);   // 20261103 ZJH 先走基类
    if (m_nHover < 0) return;      // 20261103 ZJH 本来就没悬停
    m_nHover = -1;                 // 20261103 ZJH 清掉
    update();                      // 20261103 ZJH 重画
}

// 20261103 ZJH 悬停提示按签给（签外不给）
bool StepBar::event(QEvent* pEvent) {
    if (pEvent->type() == QEvent::ToolTip) {                        // 20261103 ZJH 要悬停提示
        auto* pHelp = static_cast<QHelpEvent*>(pEvent);             // 20261103 ZJH 带位置
        const int nIndex = stepAt(pHelp->pos());                    // 20261103 ZJH 落在哪一签
        if (nIndex >= 0) QToolTip::showText(pHelp->globalPos(), stepToolTip(m_vecSteps.at(nIndex).step), this, m_vecRects.at(nIndex));   // 20261103 ZJH 这一签的全文
        else QToolTip::hideText();                                  // 20261103 ZJH 签外：收起
        return true;                                                // 20261103 ZJH 处理了
    }
    return QWidget::event(pEvent);   // 20261103 ZJH 别的事件交基类
}

}  // namespace quartz::ui
