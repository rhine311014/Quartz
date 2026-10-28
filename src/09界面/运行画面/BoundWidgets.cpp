// 20260915 ZJH M8-T3 第三刀：见 BoundWidgets.h 头注
#include "BoundWidgets.h"
#include "BoundLookup.h"
#include "DisplayPack.h"
#include "Theme.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-a / i（审核 V1 V10）：字号角色、刻度令牌

#include <QFont>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

// ---------------- 数值 ----------------
NumericPanel::NumericPanel(QWidget* pParent) : QWidget(pParent) {
    setAttribute(Qt::WA_StyledBackground);   // 20260915 ZJH 真机截图：不设这个，QWidget 子类的 styleSheet 底色与边框不画，控件像悬在空中
    // 20261022 ZJH 界面 P1-a（审核 V2）：对象名供样式表选中自己（见 refreshColors）；自定义 QWidget 子类缺省不画样式表底色，
    // 要打开 WA_StyledBackground 底板与边框才画得出来
    setObjectName(QStringLiteral("numericPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 6, 8, 6)
    m_pTitle = new QLabel(this);
    m_pTitle->setTextFormat(Qt::PlainText);   // 标题来自布局文件（现场手填），不让 AutoText 误判成 HTML
    m_pTitle->setAlignment(Qt::AlignCenter);
    m_pValue = new QLabel(QStringLiteral("—"), this);
    m_pValue->setTextFormat(Qt::PlainText);
    m_pValue->setAlignment(Qt::AlignCenter);
    // 20260915 ZJH 三米外要看得见：与判定块同一档大字
    // 20261028 ZJH P3-a（审核 V1）：字号改报角色「大数」（令牌 nBigNumberPt 28），不再写磅数；加粗照旧
    applyFontRole(m_pValue, FontRole::BigNumber);   // 20261028 ZJH 大数档字号
    QFont f = m_pValue->font();   // 20261028 ZJH 在大数字体上加粗
    f.setBold(true);
    m_pValue->setFont(f);
    pLayout->addWidget(m_pTitle);
    pLayout->addWidget(m_pValue, 1);
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshColors(); });
    refreshColors();
}

void NumericPanel::configure(const QVariantMap& cfg) {
    m_strStation = cfg.value(QStringLiteral("station")).toString();
    m_strSource = cfg.value(QStringLiteral("source")).toString();
    const QString strLabel = cfg.value(QStringLiteral("label")).toString();
    // 20260915 ZJH 没填标题就用「工位 · 来源」，至少能认出这是哪个数
    m_strTitleBase = strLabel.isEmpty() ? QStringLiteral("%1 · %2").arg(m_strStation, m_strSource) : strLabel;
    m_pTitle->setText(m_strTitleBase);
    m_pValue->setText(QStringLiteral("—"));
    m_bHas = false;
    refreshColors();
}

void NumericPanel::feed(const RecordView& v) {
    if (v.strStation != m_strStation) return;
    // 20260928 ZJH ⑤b P3c：取全组——逐个检测时显示最差的那一个，标题补「 · 最差 #3」（28pt 大字里不塞序号，R12）
    const BoundGroup g = v.pDisplay ? findBoundGroup(v.pDisplay->items, m_strSource) : BoundGroup{};
    if (g.vecItems.isEmpty()) {
        // 20260915 ZJH 这一轮没有这一项（节点失败 / 键名不对）：显示破折号而不是停在旧值上——旧值会让人以为还在量
        m_pValue->setText(QStringLiteral("—"));
        m_pTitle->setText(m_strTitleBase);
        m_bHas = false;
    } else {
        const abi::CheckItem& shown = g.vecItems.at(g.nShow);
        m_pValue->setText(formatBoundValue(shown));
        m_pTitle->setText(m_strTitleBase + boundWorstSuffix(g));
        m_bOk = shown.bOk;
        m_bWarn = itemLight(shown) == BoundLight::Warn;   // 20260929 ZJH P5d：与指示灯同一条判法
        m_bHas = true;
    }
    refreshColors();
}

void NumericPanel::refreshColors() {
    const ThemeTokens& t = Theme::instance().tokens();
    // 20260929 ZJH P5d：提示 → 琥珀字（colorWarnText 是给面板上的文字用的那一套，对比度由 TestThemeContrast 钉住）
    const QColor color = !m_bHas ? t.colorTextDim : (!m_bOk ? t.colorNgText : (m_bWarn ? t.colorWarnText : t.colorText));
    m_pValue->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));
    m_pTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));
    // 20261022 ZJH 界面 P1-a（审核 V2）：原来写类型选择器「NumericPanel { … }」——样式表按带命名空间的类名匹配
    // （quartz::ui::NumericPanel），裸类名永远不命中，底板与边框从没画出来过。改用对象名选择器
    setStyleSheet(QStringLiteral("#%3 { background-color: %1; border: 1px solid %2; border-radius: %4px; }")   // 20261028 ZJH P3-i：%4 圆角取令牌
                      .arg(t.colorPanel.name(), t.colorBorder.name(), objectName()).arg(t.nRadiusSm));   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 4px）
}

// ---------------- 指示灯 ----------------
IndicatorPanel::IndicatorPanel(QWidget* pParent) : QWidget(pParent) {
    setMinimumSize(60, 60);
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });
}

void IndicatorPanel::configure(const QVariantMap& cfg) {
    m_strStation = cfg.value(QStringLiteral("station")).toString();
    m_strSource = cfg.value(QStringLiteral("source")).toString();
    m_strLabel = cfg.value(QStringLiteral("label")).toString();
    m_strExpose = cfg.value(QStringLiteral("expose")).toString().trimmed();   // 20261019 ZJH Q14c：连的开放项
    if (m_strLabel.isEmpty() && !m_strExpose.isEmpty()) m_strLabel = m_strExpose;   // 20261019 ZJH Q14c：标题空 = 开放项名
    if (m_strLabel.isEmpty()) m_strLabel = m_strSource.isEmpty() ? m_strStation : QStringLiteral("%1 · %2").arg(m_strStation, m_strSource);
    m_state = State::None;
    update();
}

void IndicatorPanel::feed(const RecordView& v) {
    if (v.strStation != m_strStation) return;
    State s = State::None;
    QString strCount;   // 20260928 ZJH ⑤b P3c：灯下小字
    if (m_strSource.isEmpty()) {
        // 20260915 ZJH 绑整个工位：与右栏大判定块同一条口径——没有帧（超时）一律 Ng，不信残留的 bOk
        s = v.bHasFrame ? (v.bOk ? State::Ok : State::Ng) : State::Ng;
    } else {
        // 20260928 ZJH ⑤b P3c（R12）：取全组。逐个检测时灯 = 全组合格 且 节点这一件没有出错的个 且 项数齐全；不是逐个的与原来一样
        const BoundGroup g = v.pDisplay ? findBoundGroup(v.pDisplay->items, m_strSource) : BoundGroup{};
        const vision::NodeBrief* pBrief = nullptr;   // 这一组所在节点的简报（状态、逐个跑了几个）
        if (v.pDisplay && !g.vecItems.isEmpty()) {
            for (const vision::NodeBrief& b : v.pDisplay->nodes) {
                if (b.strNode == g.vecItems.first().strNode) { pBrief = &b; break; }
            }
        }
        const bool bNodeOk = !pBrief || pBrief->status == abi::ToolStatus::Ok;
        const int nNodeInstances = pBrief ? pBrief->nInstances : -1;
        switch (boundLight(g, bNodeOk, nNodeInstances)) {
        case BoundLight::None: s = State::None; break;
        case BoundLight::Ok:   s = State::Ok; break;
        case BoundLight::Ng:   s = State::Ng; break;
        case BoundLight::Warn: s = State::Warn; break;   // 20260929 ZJH P5d
        }
        strCount = boundCountText(g, nNodeInstances);
    }
    if (s == m_state && strCount == m_strCount) return;
    m_state = s;
    m_strCount = strCount;
    update();
}

// 20261019 ZJH Q14c：连了开放项时由运行画面交灯与悬停
void IndicatorPanel::setExposeLight(State s, const QString& strTip) {
    if (s == m_state && m_strCount.isEmpty() && strTip == toolTip()) return;   // 20261019 ZJH 没变：不重画
    m_state = s;   // 20261019 ZJH 换灯
    m_strCount.clear();   // 20261019 ZJH 开放项没有「几个里的几个」
    setToolTip(strTip);   // 20261019 ZJH 换悬停
    update();   // 20261019 ZJH 重画
}

void IndicatorPanel::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), t.colorPanel);
    painter.setPen(t.colorBorder);
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
    // 20260915 ZJH 灯占上面 70%，文字在下面；灯的直径取宽高较小者的 60%
    const int nTextH = 22;
    const QRect rLamp(0, 0, width(), height() - nTextH);
    const int nD = qMax(16, static_cast<int>(qMin(rLamp.width(), rLamp.height()) * 0.6));
    const QRect rCircle(rLamp.center().x() - nD / 2, rLamp.center().y() - nD / 2, nD, nD);
    QColor color = t.colorTextDim;
    // 20260925 ZJH A5a：状态灯用亮的那一套——深色主题下填充绿压在面板上只有 2.93:1，灯都看不清
    if (m_state == State::Ok) color = t.colorOkText;
    else if (m_state == State::Ng) color = t.colorNgText;
    else if (m_state == State::Warn) color = t.colorWarnText;   // 20260929 ZJH P5d：提示琥珀灯
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(rCircle);
    painter.setPen(t.colorText);
    // 20260928 ZJH ⑤b P3c：逐个检测时灯下补「5/6 个」——绿灯也看得出是几个里的几个
    const QString strText = m_strCount.isEmpty() ? m_strLabel : m_strLabel + QStringLiteral("  ") + m_strCount;
    painter.drawText(QRect(0, height() - nTextH, width(), nTextH), Qt::AlignCenter, strText);
}

// ---------------- 按钮 ----------------
ButtonPanel::ButtonPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    m_pButton = new QPushButton(this);
    // 20261019 ZJH Q14b 评审 A-M2：不抢焦点——动态按钮会在运行中变灰，变灰时 Qt 把焦点推给焦点链上的下一个控件，
    // 之后的键盘 / 扫码枪输入就落到那里（下拉框的键盘搜索会换掉选择）；同顶栏按钮与系统控件
    m_pButton->setFocusPolicy(Qt::NoFocus);
    m_pButton->setMinimumHeight(48);   // 20260915 ZJH 戴手套也按得中
    // 20261028 ZJH P3-a（审核 V1）：原来 14 pt 粗，改报角色「标题」（令牌 nTitleFontPt 14、粗）
    applyFontRole(m_pButton, FontRole::Title);   // 20261028 ZJH 标题档字号（粗）
    pLayout->addWidget(m_pButton, 1);
    connect(m_pButton, &QPushButton::clicked, this, [this] { if (!m_strAction.isEmpty()) emit actionRequested(m_strAction, m_strStation); });   // 20261019 ZJH Q14b：带上巡检工位
}

void ButtonPanel::configure(const QVariantMap& cfg) {
    m_strAction = cfg.value(QStringLiteral("action")).toString();
    m_strStation = cfg.value(QStringLiteral("station")).toString();   // 20261019 ZJH Q14b：巡检工位
    QString strLabel = cfg.value(QStringLiteral("label")).toString();
    m_bUserLabel = !strLabel.isEmpty();   // 20261019 ZJH Q14b：用户填了标题（动态按钮不换它的字）
    BoundAction a;
    if (strLabel.isEmpty() && actionFromKey(m_strAction, &a)) strLabel = actionTitle(a);
    if (strLabel.isEmpty()) strLabel = tr("（未绑定动作）");
    m_strBaseText = strLabel;   // 20261019 ZJH Q14b：记下不换字时的字
    m_bHasState = false;        // 20261019 ZJH Q14b：属性变了，下一次动态状态一定重设
    m_pButton->setText(strLabel);
    m_pButton->setEnabled(actionFromKey(m_strAction, &a));
}

// 20261019 ZJH Q14b：动态按钮的可点 / 字 / 悬停（见头文件）
void ButtonPanel::setActionState(const ActionButtonState& st) {
    if (m_bHasState && st == m_stLast) return;   // 20261019 ZJH 评审 A-M3：一样就不重设（运行画面每条记录都会刷一遍）
    m_stLast = st;        // 20261019 ZJH 记下
    m_bHasState = true;   // 20261019 ZJH 收到过
    BoundAction a;   // 20261019 ZJH 动作键解出来的值
    const bool bKnown = actionFromKey(m_strAction, &a);   // 20261019 ZJH 认不出的动作：永远灰
    m_pButton->setEnabled(bKnown && st.bEnabled);   // 20261019 ZJH 可点 = 认得 且 此刻可做
    // 20261019 ZJH 换字：给了字，且（用户没填标题 或 这一刻点下去做的事变了）；否则回到原来的字
    const bool bUseState = !st.strText.isEmpty() && (!m_bUserLabel || st.bOverrideLabel);
    m_pButton->setText(bUseState ? st.strText : m_strBaseText);   // 20261019 ZJH 换字或回到原来的字
    m_pButton->setToolTip(st.strTip);   // 20261019 ZJH 悬停：能不能点、为什么
}

QString ButtonPanel::text() const { return m_pButton->text(); }               // 20261019 ZJH Q14b：此刻的字
bool ButtonPanel::buttonEnabled() const { return m_pButton->isEnabled(); }    // 20261019 ZJH Q14b：此刻可不可点
QString ButtonPanel::tip() const { return m_pButton->toolTip(); }             // 20261019 ZJH Q14b：此刻的悬停

}
