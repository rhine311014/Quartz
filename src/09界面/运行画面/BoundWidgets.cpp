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
    setAttribute(Qt::WA_StyledBackground, true);                       // 20261031 ZJH 让样式表的底板与边框真正画出来
    auto* pLayout = new QVBoxLayout(this);    // 20261031 ZJH 竖排：标题在上、大数在下
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 6, 8, 6)
    m_pTitle = new QLabel(this);              // 20261031 ZJH 标题行
    m_pTitle->setTextFormat(Qt::PlainText);   // 标题来自布局文件（现场手填），不让 AutoText 误判成 HTML
    m_pTitle->setAlignment(Qt::AlignCenter);  // 20261031 ZJH 标题居中
    m_pValue = new QLabel(QStringLiteral("—"), this);  // 20261031 ZJH 数值大字，没值时显示破折号
    m_pValue->setTextFormat(Qt::PlainText);            // 20261031 ZJH 值文字按纯文本显示
    m_pValue->setAlignment(Qt::AlignCenter);           // 20261031 ZJH 大数居中
    // 20260915 ZJH 三米外要看得见：与判定块同一档大字
    // 20261028 ZJH P3-a（审核 V1）：字号改报角色「大数」（令牌 nBigNumberPt 28），不再写磅数；加粗照旧
    applyFontRole(m_pValue, FontRole::BigNumber);   // 20261028 ZJH 大数档字号
    QFont f = m_pValue->font();   // 20261028 ZJH 在大数字体上加粗
    f.setBold(true);              // 20261031 ZJH 大数加粗
    m_pValue->setFont(f);         // 20261031 ZJH 写回加粗后的字体
    pLayout->addWidget(m_pTitle);  // 20261031 ZJH 标题放上面
    pLayout->addWidget(m_pValue, 1);  // 20261031 ZJH 大数占剩余高度
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshColors(); });  // 20261031 ZJH 切主题时按新令牌重设颜色
    refreshColors();                  // 20261031 ZJH 先按当前主题上一次色
}

// 20261031 ZJH 按布局属性重配：绑哪个工位、哪个来源键、标题文字
void NumericPanel::configure(const QVariantMap& cfg) {
    m_strStation = cfg.value(QStringLiteral("station")).toString();  // 20261031 ZJH 绑的工位名
    m_strSource = cfg.value(QStringLiteral("source")).toString();    // 20261031 ZJH 绑的来源键
    const QString strLabel = cfg.value(QStringLiteral("label")).toString();  // 20261031 ZJH 用户填的标题（可空）
    // 20260915 ZJH 没填标题就用「工位 · 来源」，至少能认出这是哪个数
    m_strTitleBase = strLabel.isEmpty() ? QStringLiteral("%1 · %2").arg(m_strStation, m_strSource) : strLabel;
    m_pTitle->setText(m_strTitleBase);  // 20261031 ZJH 标题先显示基础文字
    m_pValue->setText(QStringLiteral("—"));  // 20261031 ZJH 换了绑定，旧值作废
    m_bHas = false;                     // 20261031 ZJH 回到「没收到值」状态
    refreshColors();                    // 20261031 ZJH 按没值的状态重上色
}

// 20261031 ZJH 收一条记录：取绑的那一组，显示该显示的那一个值
void NumericPanel::feed(const RecordView& v) {
    if (v.strStation != m_strStation) return;  // 20261031 ZJH 不是本工位的记录不管
    // 20260928 ZJH ⑤b P3c：取全组——逐个检测时显示最差的那一个，标题补「 · 最差 #3」（28pt 大字里不塞序号，R12）
    const BoundGroup g = v.pDisplay ? findBoundGroup(v.pDisplay->items, m_strSource) : BoundGroup{};
    if (g.vecItems.isEmpty()) {                // 20261031 ZJH 这一轮找不到这一项
        // 20260915 ZJH 这一轮没有这一项（节点失败 / 键名不对）：显示破折号而不是停在旧值上——旧值会让人以为还在量
        m_pValue->setText(QStringLiteral("—"));
        m_pTitle->setText(m_strTitleBase);     // 20261031 ZJH 标题去掉最差序号后缀
        m_bHas = false;                        // 20261031 ZJH 记作没值
    } else {  // 20261031 ZJH 找到了：显示组里挑出来的那一个
        const abi::CheckItem& shown = g.vecItems.at(g.nShow);  // 20261031 ZJH 组里该显示的那一项（最差或离限值最近）
        m_pValue->setText(formatBoundValue(shown));            // 20261031 ZJH 按单位格式化出数值文字
        m_pTitle->setText(m_strTitleBase + boundWorstSuffix(g));  // 20261031 ZJH 逐个检测时标题补最差序号
        m_bOk = shown.bOk;  // 20261031 ZJH 记下合格与否，决定字色
        m_bWarn = itemLight(shown) == BoundLight::Warn;   // 20260929 ZJH P5d：与指示灯同一条判法
        m_bHas = true;      // 20261031 ZJH 记作有值
    }
    refreshColors();        // 20261031 ZJH 按新状态重上色
}

// 20261031 ZJH 按有无值、合格、提示三种状态取字色，并重设底板样式
void NumericPanel::refreshColors() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    // 20260929 ZJH P5d：提示 → 琥珀字（colorWarnText 是给面板上的文字用的那一套，对比度由 TestThemeContrast 钉住）
    const QColor color = !m_bHas ? t.colorTextDim : (!m_bOk ? t.colorNgText : (m_bWarn ? t.colorWarnText : t.colorText));
    m_pValue->setStyleSheet(QStringLiteral("color: %1;").arg(color.name()));  // 20261031 ZJH 大数字色
    m_pTitle->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));  // 20261031 ZJH 标题用次要文字色
    // 20261022 ZJH 界面 P1-a（审核 V2）：原来写类型选择器「NumericPanel { … }」——样式表按带命名空间的类名匹配
    // （quartz::ui::NumericPanel），裸类名永远不命中，底板与边框从没画出来过。改用对象名选择器
    setStyleSheet(QStringLiteral("#%3 { background-color: %1; border: 1px solid %2; border-radius: %4px; }")   // 20261028 ZJH P3-i：%4 圆角取令牌
                      .arg(t.colorPanel.name(), t.colorBorder.name(), objectName()).arg(t.nRadiusSm));   // 20261028 ZJH P3-i（审核 V10）：圆角取刻度令牌「小」档（原 4px）
}

// ---------------- 指示灯 ----------------
IndicatorPanel::IndicatorPanel(QWidget* pParent) : QWidget(pParent) {
    setMinimumSize(60, 60);  // 20261031 ZJH 灯太小就看不清，给个下限
    connect(&Theme::instance(), &Theme::changed, this, [this] { update(); });  // 20261031 ZJH 切主题时重画
}

// 20261031 ZJH 按布局属性重配：绑的工位、来源键、标签与开放项
void IndicatorPanel::configure(const QVariantMap& cfg) {
    m_strStation = cfg.value(QStringLiteral("station")).toString();           // 20261031 ZJH 绑的工位名
    m_strSource = cfg.value(QStringLiteral("source")).toString();             // 20261031 ZJH 绑的来源键（空 = 整个工位）
    m_strLabel = cfg.value(QStringLiteral("label")).toString();               // 20261031 ZJH 用户填的标签（可空）
    m_strExpose = cfg.value(QStringLiteral("expose")).toString().trimmed();   // 20261019 ZJH Q14c：连的开放项
    if (m_strLabel.isEmpty() && !m_strExpose.isEmpty()) m_strLabel = m_strExpose;   // 20261019 ZJH Q14c：标题空 = 开放项名
    if (m_strLabel.isEmpty()) m_strLabel = m_strSource.isEmpty() ? m_strStation : QStringLiteral("%1 · %2").arg(m_strStation, m_strSource);  // 20261031 ZJH 仍空就用「工位 · 来源」或工位名
    m_state = State::None;  // 20261031 ZJH 换了绑定，灯先灭
    update();               // 20261031 ZJH 重画
}

// 20261031 ZJH 收一条记录：按整个工位或某一组检查项定灯色
void IndicatorPanel::feed(const RecordView& v) {
    if (v.strStation != m_strStation) return;  // 20261031 ZJH 不是本工位的记录不管
    State s = State::None;                     // 20261031 ZJH 这一轮的灯，缺省灭
    QString strCount;   // 20260928 ZJH ⑤b P3c：灯下小字
    if (m_strSource.isEmpty()) {               // 20261031 ZJH 没绑来源键：看整个工位的判定
        // 20260915 ZJH 绑整个工位：与右栏大判定块同一条口径——没有帧（超时）一律 Ng，不信残留的 bOk
        s = v.bHasFrame ? (v.bOk ? State::Ok : State::Ng) : State::Ng;
    } else {  // 20261031 ZJH 绑了来源键：看那一组检查项
        // 20260928 ZJH ⑤b P3c（R12）：取全组。逐个检测时灯 = 全组合格 且 节点这一件没有出错的个 且 项数齐全；不是逐个的与原来一样
        const BoundGroup g = v.pDisplay ? findBoundGroup(v.pDisplay->items, m_strSource) : BoundGroup{};
        const vision::NodeBrief* pBrief = nullptr;   // 这一组所在节点的简报（状态、逐个跑了几个）
        if (v.pDisplay && !g.vecItems.isEmpty()) {   // 20261031 ZJH 有记录且找到了组，才去找节点简报
            for (const vision::NodeBrief& b : v.pDisplay->nodes) {  // 20261031 ZJH 在节点简报里找这一组所属的节点
                if (b.strNode == g.vecItems.first().strNode) { pBrief = &b; break; }  // 20261031 ZJH 节点名对上就记下，停止查找
            }
        }
        const bool bNodeOk = !pBrief || pBrief->status == abi::ToolStatus::Ok;        // 20261031 ZJH 节点状态是 Ok 才算没出错，找不到简报按没出错算
        const int nNodeInstances = pBrief ? pBrief->nInstances : -1;                  // 20261031 ZJH 节点逐个跑的个数，不知道时 -1 不查
        switch (boundLight(g, bNodeOk, nNodeInstances)) {  // 20261031 ZJH 按组判定、节点结论、应有个数换成灯色
        case BoundLight::None: s = State::None; break;     // 20261031 ZJH 没有任何项：灭
        case BoundLight::Ok:   s = State::Ok; break;       // 20261031 ZJH 合格：绿
        case BoundLight::Ng:   s = State::Ng; break;     // 20261031 ZJH 不合格：红
        case BoundLight::Warn: s = State::Warn; break;   // 20260929 ZJH P5d
        }
        strCount = boundCountText(g, nNodeInstances);    // 20261031 ZJH 灯下小字「k/n 个」，不是逐个时为空
    }
    if (s == m_state && strCount == m_strCount) return;  // 20261031 ZJH 灯与小字都没变就不重画
    m_state = s;  // 20261031 ZJH 换灯
    m_strCount = strCount;  // 20261031 ZJH 换小字
    update();               // 20261031 ZJH 重画
}

// 20261019 ZJH Q14c：连了开放项时由运行画面交灯与悬停
void IndicatorPanel::setExposeLight(State s, const QString& strTip) {
    if (s == m_state && m_strCount.isEmpty() && strTip == toolTip()) return;   // 20261019 ZJH 没变：不重画
    m_state = s;   // 20261019 ZJH 换灯
    m_strCount.clear();   // 20261019 ZJH 开放项没有「几个里的几个」
    setToolTip(strTip);   // 20261019 ZJH 换悬停
    update();   // 20261019 ZJH 重画
}

// 20261031 ZJH 画面板底、边框、一个圆灯与下方文字
void IndicatorPanel::paintEvent(QPaintEvent*) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    QPainter painter(this);  // 20261031 ZJH 在本控件上画
    painter.setRenderHint(QPainter::Antialiasing);      // 20261031 ZJH 圆灯要抗锯齿
    painter.fillRect(rect(), t.colorPanel);             // 20261031 ZJH 面板底色
    painter.setPen(t.colorBorder);                      // 20261031 ZJH 边框色
    painter.drawRect(rect().adjusted(0, 0, -1, -1));    // 20261031 ZJH 沿控件外沿画一圈边框
    // 20260915 ZJH 灯占上面 70%，文字在下面；灯的直径取宽高较小者的 60%
    const int nTextH = 22;
    const QRect rLamp(0, 0, width(), height() - nTextH);  // 20261031 ZJH 灯所在的区域：整宽、减去文字行的高度
    const int nD = qMax(16, static_cast<int>(qMin(rLamp.width(), rLamp.height()) * 0.6));  // 20261031 ZJH 灯的直径：区域短边的 60%，不小于 16
    const QRect rCircle(rLamp.center().x() - nD / 2, rLamp.center().y() - nD / 2, nD, nD);  // 20261031 ZJH 灯的外接矩形，在灯区居中
    QColor color = t.colorTextDim;                        // 20261031 ZJH 缺省灭灯用次要色
    // 20260925 ZJH A5a：状态灯用亮的那一套——深色主题下填充绿压在面板上只有 2.93:1，灯都看不清
    if (m_state == State::Ok) color = t.colorOkText;
    else if (m_state == State::Ng) color = t.colorNgText;       // 20261031 ZJH NG 红灯
    else if (m_state == State::Warn) color = t.colorWarnText;   // 20260929 ZJH P5d：提示琥珀灯
    painter.setPen(Qt::NoPen);  // 20261031 ZJH 圆灯不描边
    painter.setBrush(color);    // 20261031 ZJH 按状态色填充
    painter.drawEllipse(rCircle);  // 20261031 ZJH 画灯
    painter.setPen(t.colorText);   // 20261031 ZJH 文字用主文字色
    // 20260928 ZJH ⑤b P3c：逐个检测时灯下补「5/6 个」——绿灯也看得出是几个里的几个
    const QString strText = m_strCount.isEmpty() ? m_strLabel : m_strLabel + QStringLiteral("  ") + m_strCount;
    painter.drawText(QRect(0, height() - nTextH, width(), nTextH), Qt::AlignCenter, strText);  // 20261031 ZJH 在底部文字行居中写标签
}

// ---------------- 按钮 ----------------
ButtonPanel::ButtonPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 按钮外面留一圈边距
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    m_pButton = new QPushButton(this);      // 20261031 ZJH 唯一的大按钮
    // 20261019 ZJH Q14b 评审 A-M2：不抢焦点——动态按钮会在运行中变灰，变灰时 Qt 把焦点推给焦点链上的下一个控件，
    // 之后的键盘 / 扫码枪输入就落到那里（下拉框的键盘搜索会换掉选择）；同顶栏按钮与系统控件
    m_pButton->setFocusPolicy(Qt::NoFocus);
    m_pButton->setMinimumHeight(48);   // 20260915 ZJH 戴手套也按得中
    // 20261028 ZJH P3-a（审核 V1）：原来 14 pt 粗，改报角色「标题」（令牌 nTitleFontPt 14、粗）
    applyFontRole(m_pButton, FontRole::Title);   // 20261028 ZJH 标题档字号（粗）
    pLayout->addWidget(m_pButton, 1);            // 20261031 ZJH 按钮铺满面板
    connect(m_pButton, &QPushButton::clicked, this, [this] { if (!m_strAction.isEmpty()) emit actionRequested(m_strAction, m_strStation); });   // 20261019 ZJH Q14b：带上巡检工位
}

// 20261031 ZJH 按布局属性重配：绑的动作、巡检工位与按钮文字
void ButtonPanel::configure(const QVariantMap& cfg) {
    m_strAction = cfg.value(QStringLiteral("action")).toString();     // 20261031 ZJH 绑的动作键
    m_strStation = cfg.value(QStringLiteral("station")).toString();   // 20261019 ZJH Q14b：巡检工位
    QString strLabel = cfg.value(QStringLiteral("label")).toString();  // 20261031 ZJH 用户填的标题（可空）
    m_bUserLabel = !strLabel.isEmpty();   // 20261019 ZJH Q14b：用户填了标题（动态按钮不换它的字）
    BoundAction a;                        // 20261031 ZJH 动作键解出来的枚举值
    if (strLabel.isEmpty() && actionFromKey(m_strAction, &a)) strLabel = actionTitle(a);  // 20261031 ZJH 没填标题就用动作的缺省名
    if (strLabel.isEmpty()) strLabel = tr("（未绑定动作）");  // 20261031 ZJH 动作认不出也没标题：明说没绑
    m_strBaseText = strLabel;   // 20261019 ZJH Q14b：记下不换字时的字
    m_bHasState = false;        // 20261019 ZJH Q14b：属性变了，下一次动态状态一定重设
    m_pButton->setText(strLabel);                      // 20261031 ZJH 显示标题
    m_pButton->setEnabled(actionFromKey(m_strAction, &a));  // 20261031 ZJH 动作认得出才可点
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
