// 20261019 ZJH Q14f-T2：见 InteractWidgets.h 头注
#include "InteractWidgets.h"
#include "WheelGuard.h"   // 20261019 ZJH 滑动条没焦点时不吃滚轮（滚动画面经过它不改值）

#include <QButtonGroup>
#include <QColor>
#include <QCoreApplication>
#include <QEvent>
#include <QFocusEvent>   // 20261019 ZJH 评审 A-M9：失焦原因
#include <QHBoxLayout>
#include <QLineEdit>
#include <QRadioButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QTimer>

#include <algorithm>   // 20261019 ZJH std::clamp / std::max
#include <cmath>       // 20261019 ZJH std::llround / std::isfinite

namespace quartz::ui {

namespace {

constexpr int kSettleMs = 400;   // 20261019 ZJH 键盘 / 滚轮停下多久才交（同调整框的箭头）

// 20261019 ZJH 属性里的颜色：合法的返回它，空或认不出返回空（跟主题）——同 ExposeWidgets
QString colorText(const QVariantMap& mapProps, const char* szKey) {
    const QString str = mapProps.value(QString::fromLatin1(szKey)).toString();   // 20261019 ZJH 属性原文
    return (!str.isEmpty() && QColor(str).isValid()) ? str : QString();   // 20261019 ZJH 认得出才用
}

// 20261019 ZJH 对齐属性 → Qt 对齐（竖直居中）
Qt::Alignment alignOf(const QVariantMap& mapProps) {
    const QString str = mapProps.value(QStringLiteral("align")).toString();   // 20261019 ZJH 属性
    if (str == QLatin1String("center")) return Qt::AlignHCenter | Qt::AlignVCenter;   // 20261019 ZJH 居中
    if (str == QLatin1String("right")) return Qt::AlignRight | Qt::AlignVCenter;      // 20261019 ZJH 靠右
    return Qt::AlignLeft | Qt::AlignVCenter;   // 20261019 ZJH 靠左（缺省）
}

// 20261019 ZJH 子控件字号（属性已收拾过：6–72）
void applyFontPt(QWidget* pWidget, const QVariantMap& mapProps, int nDef) {
    QFont font = pWidget->font();   // 20261019 ZJH 在原字体上改
    font.setPointSize(qBound(6, mapProps.value(QStringLiteral("fontPt"), nDef).toInt(), 72));   // 20261019 ZJH 字号
    pWidget->setFont(font);   // 20261019 ZJH 设回去
}

// 20261019 ZJH 外层布局：四周 2 px、子控件撑满、显式最小 1 × 1（不按子控件建议尺寸撑，同 ExposeWidgets）
void fillLayout(QWidget* pOwner, QWidget* pChild) {
    auto* pLayout = new QHBoxLayout(pOwner);   // 20261019 ZJH 横排一个
    pLayout->setContentsMargins(2, 2, 2, 2);   // 20261019 ZJH 留一点边
    pChild->setMinimumSize(1, 1);   // 20261019 ZJH 显式最小
    pLayout->addWidget(pChild);   // 20261019 ZJH 放进去
}

}  // namespace

// ================================================================ 滑动条

ParamSliderWidget::ParamSliderWidget(QWidget* pParent) : QWidget(pParent) {
    m_pSlider = new QSlider(Qt::Horizontal, this);   // 20261019 ZJH 水平滑动条
    m_pSlider->setFocusPolicy(Qt::StrongFocus);   // 20261019 ZJH 点了才有焦点（键盘能挪）；不要 WheelFocus（滚轮守卫拦不住）
    m_pSlider->installEventFilter(new WheelGuard(m_pSlider));   // 20261019 ZJH 没焦点不吃滚轮
    m_pSlider->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满格子
    fillLayout(this, m_pSlider);   // 20261019 ZJH 放进布局
    m_pSettle = new QTimer(this);   // 20261019 ZJH 键盘 / 滚轮停下的计时
    m_pSettle->setSingleShot(true);   // 20261019 ZJH 一次性
    m_pSettle->setInterval(kSettleMs);   // 20261019 ZJH 400 ms
    connect(m_pSettle, &QTimer::timeout, this, &ParamSliderWidget::commitNow);   // 20261019 ZJH 停下了：交
    connect(m_pSlider, &QSlider::sliderReleased, this, &ParamSliderWidget::commitNow);   // 20261019 ZJH 拖完松手：立刻交
    connect(m_pSlider, &QSlider::sliderPressed, m_pSettle, &QTimer::stop);   // 20261019 ZJH 评审 A-I2：抓住句柄——键盘待交的作废（松手一起交）
    connect(m_pSlider, &QSlider::valueChanged, this, [this](int) {   // 20261019 ZJH 值变了（程序放值时挡着信号：只有用户操作会来）
        updateTip();   // 20261019 ZJH 评审 B-D4：悬停跟着句柄
        if (m_pSlider->isSliderDown()) return;   // 20261019 ZJH 正在拖：松手再交
        m_pSettle->start();   // 20261019 ZJH 键盘 / 滚轮：重新计时，停 400 ms 交一次
    });
    applyLook();   // 20261019 ZJH 初始：灰
    syncValue();   // 20261019 ZJH 记下句柄位置
}

// 20261019 ZJH 滑动条按属性配（开放项、底色、句柄色）
void ParamSliderWidget::configure(const QVariantMap& mapProps) {
    m_mapProps = mapProps;   // 20261019 ZJH 留着（运行画面算状态要用）
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH 连的开放项
    const QString strBg = colorText(mapProps, "background");   // 20261019 ZJH 槽的底色（空 = 跟主题）
    const QString strHandle = colorText(mapProps, "handleColor");   // 20261019 ZJH 句柄色（空 = 跟主题）
    QString strCss;   // 20261019 ZJH 样式
    if (!strBg.isEmpty()) strCss += QStringLiteral("QSlider::groove:horizontal{background:%1;height:6px;border-radius:3px;}").arg(strBg);   // 20261019 ZJH 槽
    if (!strHandle.isEmpty()) strCss += QStringLiteral("QSlider::handle:horizontal{background:%1;width:16px;margin:-6px 0;border-radius:8px;}").arg(strHandle);   // 20261019 ZJH 句柄
    m_pSlider->setStyleSheet(strCss);   // 20261019 ZJH 都空 = 跟主题（清掉旧样式）
}

// 20261019 ZJH 此刻的格数（整数参数 = 上限 − 下限、最多 100000；小数参数 1000 格）
int ParamSliderWidget::stepsOf() const {
    if (!m_state.bBound || !m_state.value.isValid() || !(m_state.dMax > m_state.dMin)) return 0;   // 20261019 ZJH 没连上 / 没有值 / 量程为 0：0 格
    if (m_state.nDecimals == 0) return static_cast<int>(std::min(100000.0, std::llround(m_state.dMax - m_state.dMin) * 1.0));   // 20261019 ZJH 整数：一格 1（太宽的封顶）
    return kRealSteps;   // 20261019 ZJH 小数：1000 格
}

// 20261019 ZJH 句柄此刻代表的值（见头文件）
double ParamSliderWidget::shownValue() const {
    const int n = stepsOf();   // 20261019 ZJH 格数
    if (n <= 0) return m_state.value.toDouble();   // 20261019 ZJH 没有格：方案值
    const double d = m_state.dMin + (m_state.dMax - m_state.dMin) * m_pSlider->value() / n;   // 20261019 ZJH 位置 → 值
    if (m_state.nDecimals == 0) return static_cast<double>(std::llround(d));   // 20261019 ZJH 整数参数取整
    const double dScale = std::pow(10.0, std::clamp(m_state.nDecimals, 0, 8));   // 20261019 ZJH 评审 A-M7 / B-D10：按小数位取整（不把 1.0010000000000001 写进方案）
    return std::round(d * dScale) / dScale;   // 20261019 ZJH 四舍五入到小数位
}

// 20261019 ZJH 滑动条收状态
void ParamSliderWidget::setExposeState(const ExposeWidgetState& st) {
    const bool bSame = st == m_state;   // 20261019 ZJH 状态没变
    const bool bMoving = m_pSlider->isSliderDown() || m_pSettle->isActive();   // 20261019 ZJH 用户正在拖 / 键盘还没停
    // 20261019 ZJH 评审 A-M6：量程 / 小数位变了——待交的位置按新量程换算就成了别的值：作废、按方案值回显
    const bool bRangeChanged = st.dMin != m_state.dMin || st.dMax != m_state.dMax || st.nDecimals != m_state.nDecimals || st.bBound != m_state.bBound;
    m_state = st;   // 20261019 ZJH 记下
    if (!bSame) applyLook();   // 20261019 ZJH 变了才重设格数、可改、悬停
    // 20261019 ZJH 评审 A-I2：刚交过但手还按着（键盘待交后又抓住拖）——回显留到松手，句柄不在手下跳
    const bool bResyncNow = m_bResync && !m_pSlider->isSliderDown();
    if (bResyncNow || bRangeChanged || !bMoving || !(m_state.bBound && m_state.bEditable)) {   // 20261019 ZJH 刚交过、量程变了、没在动、或此刻不能改：回显方案值（同调整框）
        syncValue();   // 20261019 ZJH 放句柄（待交的作废）
        m_bResync = false;   // 20261019 ZJH 回显过了
    }
}

// 20261019 ZJH 按状态设格数、可改、悬停
void ParamSliderWidget::applyLook() {
    const QSignalBlocker blk(m_pSlider);   // 20261019 ZJH 改范围会钳值：不当成用户改
    const int n = stepsOf();   // 20261019 ZJH 格数
    m_pSlider->setRange(0, n);   // 20261019 ZJH 0..n
    m_pSlider->setPageStep(std::max(1, n / 10));   // 20261019 ZJH 翻页键一步 1/10
    const bool bEnable = m_state.bBound && m_state.bEditable && n > 0;   // 20261019 ZJH 此刻能改
    if (!bEnable && m_pSlider->hasFocus()) m_pSlider->clearFocus();   // 20261019 ZJH 变灰先清焦点（不把焦点推给下一个控件，同 Q14c）
    m_pSlider->setEnabled(bEnable);   // 20261019 ZJH 只读 = 灰
    updateTip();   // 20261019 ZJH 悬停
}

// 20261019 ZJH 悬停：状态的说法 + 此刻的值与量程（MERLIC 的滑动条不显示数，悬停补上）；句柄挪了还没交时再说「将改为」（评审 B-D4）
void ParamSliderWidget::updateTip() {
    QString strTip = m_state.strTip;   // 20261019 ZJH 改什么 / 为什么改不了
    if (m_state.bBound && m_state.value.isValid()) {   // 20261019 ZJH 有值：补一行
        const int nDec = std::max(0, m_state.nDecimals);   // 20261019 ZJH 小数位
        strTip += QLatin1Char('\n') + QCoreApplication::translate("quartz::ui::InteractWidgets", "此刻 %1%2（%3–%4）")
                                          .arg(QString::number(m_state.value.toDouble(), 'f', nDec), m_state.strSuffix,   // 20261019 ZJH 值、单位
                                               QString::number(m_state.dMin, 'f', nDec), QString::number(m_state.dMax, 'f', nDec));   // 20261019 ZJH 量程
        if (stepsOf() > 0 && m_pSlider->value() != m_nShown)   // 20261019 ZJH 句柄挪了、还没交
            strTip += QLatin1Char('\n') + QCoreApplication::translate("quartz::ui::InteractWidgets", "将改为 %1%2").arg(QString::number(shownValue(), 'f', nDec), m_state.strSuffix);
    }
    m_pSlider->setToolTip(strTip);   // 20261019 ZJH 挂到滑动条
    setToolTip(strTip);   // 20261019 ZJH 外框也挂（灰掉的子控件收不到悬停）
}

// 20261019 ZJH 把状态里的值放成句柄位置（不发信号）
void ParamSliderWidget::syncValue() {
    const QSignalBlocker blk(m_pSlider);   // 20261019 ZJH 程序放值不发信号
    m_pSettle->stop();   // 20261019 ZJH 没交的作废（回显的是方案值）
    const int n = stepsOf();   // 20261019 ZJH 格数
    int nPos = 0;   // 20261019 ZJH 句柄位置
    if (n > 0) {   // 20261019 ZJH 有格：值 → 位置（范围外贴边）
        const double dFrac = (m_state.value.toDouble() - m_state.dMin) / (m_state.dMax - m_state.dMin);   // 20261019 ZJH 比例
        nPos = static_cast<int>(std::llround(std::clamp(dFrac, 0.0, 1.0) * n));   // 20261019 ZJH 四舍五入、夹进 0..n
    }
    m_pSlider->setValue(nPos);   // 20261019 ZJH 放
    m_nShown = m_pSlider->value();   // 20261019 ZJH 记下放的位置
    updateTip();   // 20261019 ZJH 回显了：悬停去掉「将改为」
}

// 20261019 ZJH 交（松手 / 键盘停下）
void ParamSliderWidget::commitNow() {
    m_pSettle->stop();   // 20261019 ZJH 不再等
    if (!m_state.bBound || !m_state.bEditable || stepsOf() <= 0) return;   // 20261019 ZJH 此刻不能改
    if (m_pSlider->value() == m_nShown) return;   // 20261019 ZJH 句柄没动（点了又放回原处）：不交
    const double d = shownValue();   // 20261019 ZJH 新值
    m_bResync = true;   // 20261019 ZJH 交了：下一次状态无论如何回显（被拒恢复、钳位改正）
    m_nShown = m_pSlider->value();   // 20261019 ZJH 这个位置算交过（回显之前不重交）
    emit valueEdited(m_strExpose, m_state.nDecimals == 0 ? QVariant(static_cast<int>(d)) : QVariant(d));   // 20261019 ZJH 整数参数交 int、小数交 double
}

// ================================================================ 单选按钮组

ParamRadioWidget::ParamRadioWidget(QWidget* pParent) : QWidget(pParent) {
    m_pGroup = new QButtonGroup(this);   // 20261019 ZJH 互斥组
    m_pGroup->setExclusive(true);   // 20261019 ZJH 一次只选一项
    connect(m_pGroup, &QButtonGroup::idClicked, this, [this](int nId) {   // 20261019 ZJH 用户点了第 nId 项（程序勾选不发 clicked）
        if (!m_state.bBound || !m_state.bEditable || nId < 0 || nId >= m_state.vecItems.size()) {   // 20261019 ZJH 此刻不能改 / 越界（防御）
            syncChecked();   // 20261019 ZJH 弹回方案值
            return;   // 20261019 ZJH 不交
        }
        const QVariant v = m_state.vecItems.at(nId).value;   // 20261019 ZJH 那一项的值
        if (m_state.value.isValid() && exposeSameValue(v, m_state.value)) return;   // 20261019 ZJH 点的就是此刻的值：不交
        emit valueEdited(m_strExpose, v);   // 20261019 ZJH 交给运行画面
    });
    rebuild();   // 20261019 ZJH 初始：一项「—」
}

// 20261019 ZJH 单选按钮组按属性配
void ParamRadioWidget::configure(const QVariantMap& mapProps) {
    m_mapProps = mapProps;   // 20261019 ZJH 留着（值清单在状态里算）
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH 连的开放项
    m_nRowPx = qBound(10, mapProps.value(QStringLiteral("rowPx"), 30).toInt(), 200);   // 20261019 ZJH 行高
    m_nGapPx = qBound(0, mapProps.value(QStringLiteral("gapPx"), 10).toInt(), 100);   // 20261019 ZJH 行间隔
    // 20261019 ZJH 评审 A-M8：字号 / 颜色 / 开放项变了才重建（设计页每一步都重配一遍）；行高 / 间隔 / 对齐只重排
    const QString strLook = mapProps.value(QStringLiteral("fontPt")).toString() + QLatin1Char('|') + mapProps.value(QStringLiteral("color")).toString()
                            + QLatin1Char('|') + m_strExpose;   // 20261019 ZJH 影响按钮本身的那几样
    if (strLook != m_strLook || m_vecButtons.isEmpty()) { m_strLook = strLook; rebuild(); }   // 20261019 ZJH 变了：重建
    else relayout();   // 20261019 ZJH 没变：只重排
}

// 20261019 ZJH 单选按钮组收状态
void ParamRadioWidget::setExposeState(const ExposeWidgetState& st) {
    const bool bItemsChanged = st.vecItems != m_state.vecItems || st.bBound != m_state.bBound;   // 20261019 ZJH 清单变了要重建
    const bool bSame = st == m_state;   // 20261019 ZJH 状态没变
    m_state = st;   // 20261019 ZJH 记下
    if (bItemsChanged) rebuild();   // 20261019 ZJH 重建按钮
    else if (!bSame) relayout();   // 20261019 ZJH 只是可改 / 悬停变了：重设
    syncChecked();   // 20261019 ZJH 每次都回显（点了被拒时状态没变，也要弹回）
}

// 20261019 ZJH 按状态重建按钮
void ParamRadioWidget::rebuild() {
    for (QRadioButton* p : m_vecButtons) { m_pGroup->removeButton(p); p->hide(); p->deleteLater(); }   // 20261019 ZJH 旧按钮先藏（评审 A-M8：不与新的叠画一帧）、排到下一轮删（可能正在它的信号里）
    m_vecButtons.clear();   // 20261019 ZJH 清表
    QStringList lstTexts;   // 20261019 ZJH 每项的字
    if (m_state.bBound) for (const ExposeChoice& c : m_state.vecItems) lstTexts << c.strText;   // 20261019 ZJH 连上了：清单
    else lstTexts << (m_strExpose.isEmpty() ? QStringLiteral("—") : QStringLiteral("〈%1〉").arg(m_strExpose));   // 20261019 ZJH 没连上：一项（符号，i18n: skip）
    if (lstTexts.isEmpty()) lstTexts << QStringLiteral("—");   // 20261019 ZJH 评审 A-M4：连上了但没有值可选——一项灰「—」（同组合框，不是一块空白；符号，i18n: skip）
    const QString strColor = colorText(m_mapProps, "color");   // 20261019 ZJH 字色
    for (int i = 0; i < lstTexts.size(); ++i) {   // 20261019 ZJH 逐项建
        QString strText = lstTexts.at(i);   // 20261019 ZJH 一项的字（用户写的 / 参数选项的显示名：数据，不翻译）
        strText.replace(QLatin1Char('&'), QStringLiteral("&&"));   // 20261019 ZJH 评审 A-M5：& 不当助记符（「R&D」照显、Alt+D 不会点中它写参数）
        auto* pBtn = new QRadioButton(strText, this);   // 20261019 ZJH 一项
        pBtn->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不抢焦点（同复选框）
        applyFontPt(pBtn, m_mapProps, 12);   // 20261019 ZJH 字号
        pBtn->setStyleSheet(strColor.isEmpty() ? QString() : QStringLiteral("QRadioButton{color:%1;}").arg(strColor));   // 20261019 ZJH 字色
        m_pGroup->addButton(pBtn, i);   // 20261019 ZJH 进互斥组（编号 = 下标）
        m_vecButtons << pBtn;   // 20261019 ZJH 收下
        pBtn->show();   // 20261019 ZJH 显示（下面重排时放不下的藏起）
    }
    relayout();   // 20261019 ZJH 摆
}

// 20261019 ZJH 摆按钮、藏放不下的、设可改与悬停
void ParamRadioWidget::relayout() {
    const Qt::Alignment align = alignOf(m_mapProps);   // 20261019 ZJH 对齐
    int nHidden = 0;   // 20261019 ZJH 藏了几项
    for (int i = 0; i < m_vecButtons.size(); ++i) {   // 20261019 ZJH 逐项
        QRadioButton* pBtn = m_vecButtons.at(i);   // 20261019 ZJH 这一项
        const int y = i * (m_nRowPx + m_nGapPx);   // 20261019 ZJH 这一行的顶
        const bool bFits = y + m_nRowPx <= height() || i == 0;   // 20261019 ZJH 放得下（第一项总显示）
        const int nW = std::min(width(), pBtn->sizeHint().width());   // 20261019 ZJH 按钮宽（不超过控件）
        const int x = (align & Qt::AlignHCenter) ? (width() - nW) / 2 : (align & Qt::AlignRight) ? width() - nW : 0;   // 20261019 ZJH 横向对齐
        pBtn->setGeometry(x, y, nW, m_nRowPx);   // 20261019 ZJH 放
        pBtn->setVisible(bFits);   // 20261019 ZJH 放不下藏起
        pBtn->setEnabled(m_state.bBound && m_state.bEditable && i < m_state.vecItems.size());   // 20261019 ZJH 只读 = 灰（空清单那一项「—」也灰）
        nHidden += bFits ? 0 : 1;   // 20261019 ZJH 数
    }
    QString strTip = m_state.strTip;   // 20261019 ZJH 悬停：改什么 / 为什么改不了
    if (nHidden > 0) strTip += QLatin1Char('\n') + QCoreApplication::translate("quartz::ui::InteractWidgets", "还有 %1 项没显示：把控件拉高").arg(nHidden);   // 20261019 ZJH 放不下的说一声
    setToolTip(strTip);   // 20261019 ZJH 外框
    for (QRadioButton* p : m_vecButtons) p->setToolTip(strTip);   // 20261019 ZJH 每颗也挂（灰掉的收不到悬停时外框兜着）
}

// 20261019 ZJH 改尺寸：重排（见头文件）
void ParamRadioWidget::resizeEvent(QResizeEvent* pEvent) {
    QWidget::resizeEvent(pEvent);   // 20261019 ZJH 照常
    relayout();   // 20261019 ZJH 重排
}

// 20261019 ZJH 选中与方案值一样的那一项（不发信号）
void ParamRadioWidget::syncChecked() {
    const QSignalBlocker blk(m_pGroup);   // 20261019 ZJH 程序勾选不发信号
    int nHit = -1;   // 20261019 ZJH 一样的那一项
    if (m_state.bBound && m_state.value.isValid()) {   // 20261019 ZJH 有值才找
        for (int i = 0; i < m_state.vecItems.size(); ++i) if (exposeSameValue(m_state.vecItems.at(i).value, m_state.value)) { nHit = i; break; }   // 20261019 ZJH 找第一个
    }
    m_pGroup->setExclusive(false);   // 20261019 ZJH 先能全不选
    for (int i = 0; i < m_vecButtons.size(); ++i) {   // 20261019 ZJH 逐个
        const QSignalBlocker b(m_vecButtons.at(i));   // 20261019 ZJH 挡信号
        m_vecButtons.at(i)->setChecked(i == nHit);   // 20261019 ZJH 只勾那一项
    }
    m_pGroup->setExclusive(true);   // 20261019 ZJH 恢复互斥
}

// 20261019 ZJH 放不下藏起来的项数（见头文件）
int ParamRadioWidget::hiddenCount() const {
    int n = 0;   // 20261019 ZJH 数
    for (QRadioButton* p : m_vecButtons) n += p->isHidden() ? 1 : 0;   // 20261019 ZJH 藏着的
    return n;   // 20261019 ZJH 交回
}

// 20261019 ZJH 选中的是第几项（见头文件）
int ParamRadioWidget::checkedIndex() const {
    for (int i = 0; i < m_vecButtons.size(); ++i) if (m_vecButtons.at(i)->isChecked()) return i;   // 20261019 ZJH 找
    return -1;   // 20261019 ZJH 没有
}

// ================================================================ 文本框

ParamTextWidget::ParamTextWidget(QWidget* pParent) : QWidget(pParent) {
    m_pEdit = new QLineEdit(this);   // 20261019 ZJH 文字框
    m_pEdit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满格子
    fillLayout(this, m_pEdit);   // 20261019 ZJH 放进布局
    m_pEdit->installEventFilter(this);   // 20261019 ZJH 进 / 出焦点换底色
    connect(m_pEdit, &QLineEdit::editingFinished, this, &ParamTextWidget::commitNow);   // 20261019 ZJH 回车 / 离开：交
    applyLook();   // 20261019 ZJH 初始：「—」、灰
    syncValue();   // 20261019 ZJH 记下框里的字
}

// 20261019 ZJH 文本框按属性配
void ParamTextWidget::configure(const QVariantMap& mapProps) {
    m_mapProps = mapProps;   // 20261019 ZJH 留着（小数位在状态里）
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH 连的开放项
    applyFontPt(m_pEdit, mapProps, 12);   // 20261019 ZJH 字号
    m_pEdit->setAlignment(alignOf(mapProps));   // 20261019 ZJH 对齐
    applyLook();   // 20261019 ZJH 颜色
}

// 20261019 ZJH 方案值写成框里的字（见头文件）
QString ParamTextWidget::valueText(const QVariant& value, int nDecimals) {
    if (!value.isValid()) return QStringLiteral("—");   // 20261019 ZJH 没有值（符号，i18n: skip）
    // 20261019 ZJH 评审 A-M3：按参数规格（小数参数 nDecimals ≥ 0）定格式，不看值的存储类型——JSON 把 2.0 读回成整数
    if (nDecimals >= 0) return QString::number(value.toDouble(), 'f', std::clamp(nDecimals, 0, 8));   // 20261019 ZJH 小数按位数
    return value.toString();   // 20261019 ZJH 整数 / 文字原样
}

// 20261019 ZJH 框里此刻的字（见头文件）
QString ParamTextWidget::shownText() const {
    return m_pEdit->text();   // 20261019 ZJH 文字框里的字（打字中就是打的那些）
}

// 20261019 ZJH 文本框收状态
void ParamTextWidget::setExposeState(const ExposeWidgetState& st) {
    const bool bSame = st == m_state;   // 20261019 ZJH 状态没变
    // 20261019 ZJH 正在打字 = 字不是上次放的（评审 A-S1 / A-M2：不看焦点——自己的右键菜单开着时失焦也不冲掉打的字）。
    // 交过的那一串记成「放过的」：交完马上回显（被拒恢复原值、钳位显示改正后的值）；交完又接着打的不冲掉
    const bool bTyping = m_pEdit->text() != m_strShown;
    m_state = st;   // 20261019 ZJH 记下
    if (!bSame) applyLook();   // 20261019 ZJH 变了才重设可改、悬停
    if (!bTyping || !(m_state.bBound && m_state.bEditable)) syncValue();   // 20261019 ZJH 没在打字、或此刻不能改：回显（同调整框）
}

// 20261019 ZJH 按状态与焦点设可改、悬停、底色
void ParamTextWidget::applyLook() {
    const bool bEnable = m_state.bBound && m_state.bEditable;   // 20261019 ZJH 此刻能改
    if (!bEnable && m_pEdit->hasFocus()) m_pEdit->clearFocus();   // 20261019 ZJH 变灰先清焦点（清焦点发的交值被「不能改」挡掉）
    m_pEdit->setReadOnly(!bEnable);   // 20261019 ZJH 只读
    m_pEdit->setEnabled(bEnable);   // 20261019 ZJH 灰（不能改时连选中复制也不要：同调整框）
    m_pEdit->setToolTip(m_state.strTip);   // 20261019 ZJH 悬停
    setToolTip(m_state.strTip);   // 20261019 ZJH 外框也挂
    const QString strColor = colorText(m_mapProps, "color");   // 20261019 ZJH 字色
    const QString strBg = colorText(m_mapProps, m_bActive ? "activeBackground" : "background");   // 20261019 ZJH 编辑时活动底色、平时底色
    QString strCss;   // 20261019 ZJH 样式
    if (!strColor.isEmpty()) strCss += QStringLiteral("color:%1;").arg(strColor);   // 20261019 ZJH 字色
    if (!strBg.isEmpty()) strCss += QStringLiteral("background-color:%1;").arg(strBg);   // 20261019 ZJH 底色
    m_pEdit->setStyleSheet(strCss.isEmpty() ? QString() : QStringLiteral("QLineEdit{%1}").arg(strCss));   // 20261019 ZJH 都空 = 跟主题
}

// 20261019 ZJH 把状态里的值放进框（不发信号）
void ParamTextWidget::syncValue() {
    const QSignalBlocker blk(m_pEdit);   // 20261019 ZJH 程序放字不发信号
    const QString strNew = m_state.bBound ? valueText(m_state.value, m_state.nDecimals) : QStringLiteral("—");   // 20261019 ZJH 方案值 / 「—」
    // 20261019 ZJH 评审 A-S1：字一样不重设——setText 会清选区、把光标挪到尾、打断输入法（生产态每秒刷几次：全选后重打会接在后面）
    if (m_pEdit->text() != strNew) m_pEdit->setText(strNew);
    m_strShown = strNew;   // 20261019 ZJH 记下放进去的字
}

// 20261019 ZJH 回车 / 离开：交
void ParamTextWidget::commitNow() {
    if (m_bLeaveNoCommit) { m_bLeaveNoCommit = false; return; }   // 20261019 ZJH 评审 A-M9：窗口失活 / 弹出菜单抢走焦点——不交（打了半截的字留着，回来接着打）
    if (!m_state.bBound || !m_state.bEditable) return;   // 20261019 ZJH 此刻不能改（变灰清焦点时也走这里）
    const QString strText = m_pEdit->text();   // 20261019 ZJH 框里的字
    if (strText == m_strShown) return;   // 20261019 ZJH 没改（点进点出）：不交
    m_strShown = strText;   // 20261019 ZJH 这一串算交过（下一次状态回显；回显之前同一串不重交：登录框期间失焦）
    emit valueEdited(m_strExpose, QVariant(strText));   // 20261019 ZJH 交打的字（运行画面按参数类型换、换不了拒并说）
}

// 20261019 ZJH 文字框进 / 出焦点：换底色（见头文件）
bool ParamTextWidget::eventFilter(QObject* pWatched, QEvent* pEvent) {
    if (pWatched == m_pEdit && (pEvent->type() == QEvent::FocusIn || pEvent->type() == QEvent::FocusOut)) {   // 20261019 ZJH 进 / 出焦点
        m_bActive = pEvent->type() == QEvent::FocusIn;   // 20261019 ZJH 有焦点 = 在编辑
        // 20261019 ZJH 评审 A-M9：失焦原因是窗口失活 / 弹出菜单——文字框随后发的 editingFinished 不交（过滤器先于文字框自己的处理）；进焦点清掉
        const Qt::FocusReason eReason = static_cast<QFocusEvent*>(pEvent)->reason();   // 20261019 ZJH 原因
        m_bLeaveNoCommit = !m_bActive && (eReason == Qt::ActiveWindowFocusReason || eReason == Qt::PopupFocusReason);
        applyLook();   // 20261019 ZJH 换底色
    }
    return QWidget::eventFilter(pWatched, pEvent);   // 20261019 ZJH 不拦
}

}  // namespace quartz::ui
