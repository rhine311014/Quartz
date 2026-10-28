// 20261019 ZJH Q14c-T3：见 ExposeWidgets.h 头注
#include "ExposeWidgets.h"
#include "WheelGuard.h"   // 20261019 ZJH 调整框没焦点时不吃滚轮（滚动画面经过它不改值）

#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QLineEdit>   // 20261019 ZJH 评审 A-8：调整框里的文字框（打字时停箭头计时）
#include <QSignalBlocker>
#include <QTimer>

namespace quartz::ui {

namespace {

constexpr int kSettleMs = 400;   // 20261019 ZJH 箭头 / 键盘上下停下多久才交（按住箭头不逐步写审计）

// 20261019 ZJH 属性里的颜色：合法的 #rrggbb 返回它，空或认不出返回空（跟主题）——同 DesignWidgets 的口径
QString colorText(const QVariantMap& mapProps, const char* szKey) {
    const QString str = mapProps.value(QString::fromLatin1(szKey)).toString();   // 20261019 ZJH 属性原文
    return (!str.isEmpty() && QColor(str).isValid()) ? str : QString();   // 20261019 ZJH 认得出才用
}

// 20261019 ZJH 按字色 / 底色拼一段样式（都空 = 不设，跟主题）
QString styleOf(const char* szClass, const QString& strColor, const QString& strBg) {
    QString str;   // 20261019 ZJH 声明体
    if (!strColor.isEmpty()) str += QStringLiteral("color:%1;").arg(strColor);   // 20261019 ZJH 字色
    if (!strBg.isEmpty()) str += QStringLiteral("background-color:%1;").arg(strBg);   // 20261019 ZJH 底色
    return str.isEmpty() ? QString() : QStringLiteral("%1{%2}").arg(QString::fromLatin1(szClass), str);   // 20261019 ZJH 没有就空（清掉旧样式）
}

// 20261019 ZJH 子控件的字号（属性已按 UiCatalog 收拾过：6–72）
void applyFontPt(QWidget* pWidget, const QVariantMap& mapProps, int nDef) {
    QFont font = pWidget->font();   // 20261019 ZJH 在原字体上改
    font.setPointSize(qBound(6, mapProps.value(QStringLiteral("fontPt"), nDef).toInt(), 72));   // 20261019 ZJH 字号
    pWidget->setFont(font);   // 20261019 ZJH 设回去
}

// 20261019 ZJH 外层布局：四周 2 px，子控件撑满。子控件显式最小 1 × 1：数字框的最小建议尺寸随范围的位数与字号涨（DINT 的范围、大字号要一百多像素），
// 不设的话布局按它把外框的最小尺寸顶上去、自由摆放时被撑开压到邻居（同「全屏窗口被撑出屏幕」那一类）；设了布局的最小尺寸就只有边距
//（Q14c 变异 W22：原来另加的 SetNoConstraint 被这一条盖住，删）
QHBoxLayout* fillLayout(QWidget* pOwner, QWidget* pChild) {
    auto* pLayout = new QHBoxLayout(pOwner);   // 20261019 ZJH 横排一个
    pLayout->setContentsMargins(2, 2, 2, 2);   // 20261019 ZJH 留一点边
    pChild->setMinimumSize(1, 1);   // 20261019 ZJH 显式最小：布局不再按它的最小建议尺寸撑
    pLayout->addWidget(pChild);   // 20261019 ZJH 放进去
    return pLayout;   // 20261019 ZJH 交出去
}

}  // namespace

// ---------------- 数字调整框 ----------------
ParamSpinWidget::ParamSpinWidget(QWidget* pParent) : QWidget(pParent) {
    m_pSpin = new QDoubleSpinBox(this);   // 20261019 ZJH 调整框
    m_pSpin->setKeyboardTracking(false);   // 20261019 ZJH 打字时不逐键发值（回车 / 失焦才算）
    m_pSpin->setFocusPolicy(Qt::StrongFocus);   // 20261019 ZJH 要能点进去打字；不要 WheelFocus（滚轮守卫拦不住）
    m_pSpin->installEventFilter(new WheelGuard(m_pSpin));   // 20261019 ZJH 没焦点不吃滚轮
    m_pSpin->setAlignment(Qt::AlignRight | Qt::AlignVCenter);   // 20261019 ZJH 数字靠右
    m_pSpin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满格子
    fillLayout(this, m_pSpin);   // 20261019 ZJH 放进布局
    m_pSettle = new QTimer(this);   // 20261019 ZJH 箭头停下的计时
    m_pSettle->setSingleShot(true);   // 20261019 ZJH 一次性
    m_pSettle->setInterval(kSettleMs);   // 20261019 ZJH 400 ms
    connect(m_pSettle, &QTimer::timeout, this, &ParamSpinWidget::commitNow);   // 20261019 ZJH 停下了：交
    // 20261019 ZJH 值变了（只有用户操作会发：程序放值时挡着信号）：重新计时（按住箭头一直重计，松开 400 ms 后交一次）
    connect(m_pSpin, &QDoubleSpinBox::valueChanged, this, [this](double) { m_pSettle->start(); });
    connect(m_pSpin, &QDoubleSpinBox::editingFinished, this, &ParamSpinWidget::commitNow);   // 20261019 ZJH 回车 / 失焦：立刻交
    // 20261019 ZJH 评审 A-8：点完箭头 400 ms 内接着打字——停掉箭头的计时（不然到点交的是箭头的值、回显再冲掉打的字）；打的字回车 / 失焦再交
    if (auto* pEdit = m_pSpin->findChild<QLineEdit*>()) connect(pEdit, &QLineEdit::textEdited, m_pSettle, &QTimer::stop);
    applyLook();   // 20261019 ZJH 初始：「—」、灰
    syncValue();   // 20261019 ZJH 记下框里的字
}

// 20261019 ZJH 调整框按属性配（开放项、字号、颜色）
void ParamSpinWidget::configure(const QVariantMap& mapProps) {
    m_mapProps = mapProps;   // 20261019 ZJH 留着（运行画面算状态要用）
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH 连的开放项
    applyFontPt(m_pSpin, mapProps, 14);   // 20261019 ZJH 字号（缺省 14）
    m_pSpin->setStyleSheet(styleOf("QDoubleSpinBox", colorText(mapProps, "color"), colorText(mapProps, "background")));   // 20261019 ZJH 字色 / 底色（空跟主题）
}

// 20261019 ZJH 框里此刻的字（用例核对）
QString ParamSpinWidget::shownText() const {
    return m_pSpin->cleanText();   // 20261019 ZJH 去掉单位的字（「—」时就是「—」）
}

// 20261019 ZJH 调整框收状态（见头文件：没在改时回显）
void ParamSpinWidget::setExposeState(const ExposeWidgetState& st) {
    const bool bSame = st == m_state;   // 20261019 ZJH 状态没变
    const bool bTyping = m_pSpin->text() != m_strShown;   // 20261019 ZJH 框里的字不是上次放的：用户正在改（打字 / 箭头还没交）
    m_state = st;   // 20261019 ZJH 记下
    if (!bSame) applyLook();   // 20261019 ZJH 变了才重设范围、可改、悬停
    // 20261019 ZJH 刚交过（被拒 / 钳位要回显）、没在改、或此刻不能改：回显方案值。评审 B-D1：箭头没停就变灰（受控 / 锁定），
    // 没交的值不能卡在框里——计时到点时不能改、不交，框里一直是没交的数；接管后一失焦就把它写进方案
    if (m_bResync || !bTyping || !(m_state.bBound && m_state.bEditable)) {
        syncValue();   // 20261019 ZJH 放值
        m_bResync = false;   // 20261019 ZJH 回显过了
    }
}

// 20261019 ZJH 按状态设范围、小数、单位、可改、悬停
void ParamSpinWidget::applyLook() {
    const QSignalBlocker blk(m_pSpin);   // 20261019 ZJH 改范围可能钳值：不当成用户改
    const bool bLive = m_state.bBound && m_state.value.isValid();   // 20261019 ZJH 有值可显示
    // 20261019 ZJH 评审 B-D2：只在真变了时才设——setDecimals / setRange / setSuffix 会按内部值重写框里的字，
    // 用户正在打的字（还没回车）会被冲掉；状态变了多半只是值变了（别处改了这一项），这几样不变就不碰
    const QString strSpecial = bLive ? QString() : QStringLiteral("—");   // 20261019 ZJH 特殊字：没连上 / 没有值时显示「—」（范围 0–0，值等于下限时显示它）
    const int nDecimals = bLive ? m_state.nDecimals : 0;   // 20261019 ZJH 小数位
    const double dMin = bLive ? m_state.dMin : 0.0;   // 20261019 ZJH 下限
    const double dMax = bLive ? m_state.dMax : 0.0;   // 20261019 ZJH 上限
    const QString strSuffix = bLive ? m_state.strSuffix : QString();   // 20261019 ZJH 单位（已带空格）
    if (m_pSpin->decimals() != nDecimals) m_pSpin->setDecimals(nDecimals);   // 20261019 ZJH 小数位变了才设
    m_pSpin->setRange(dMin, dMax);   // 20261019 ZJH 范围（Q14c 变异 W08：设同样的范围不重写框里的字，不用判变没变）
    if (m_pSpin->suffix() != strSuffix) m_pSpin->setSuffix(strSuffix);   // 20261019 ZJH 单位变了才设
    if (m_pSpin->specialValueText() != strSpecial) m_pSpin->setSpecialValueText(strSpecial);   // 20261019 ZJH 特殊字变了才设
    const double dStep = bLive ? m_state.dStep : 1.0;   // 20261019 ZJH 评审 A-10：箭头一步
    if (m_pSpin->singleStep() != dStep) m_pSpin->setSingleStep(dStep);   // 20261019 ZJH 变了才设
    const bool bEnable = m_state.bBound && m_state.bEditable;   // 20261019 ZJH 此刻能改
    // 20261019 ZJH 有焦点时变灰：先清焦点（不让 Qt 把焦点推给焦点链上的下一个控件，同 Q14b 评审 A-M2）；清焦点发的失焦交值会被「不能改」挡掉
    if (!bEnable && m_pSpin->hasFocus()) m_pSpin->clearFocus();
    m_pSpin->setEnabled(bEnable);   // 20261019 ZJH 只读 = 灰
    m_pSpin->setToolTip(m_state.strTip);   // 20261019 ZJH 悬停：改什么 / 为什么改不了
    setToolTip(m_state.strTip);   // 20261019 ZJH 外框也挂（灰掉的子控件收不到悬停）
}

// 20261019 ZJH 把状态里的值放进框（不发信号）
void ParamSpinWidget::syncValue() {
    const QSignalBlocker blk(m_pSpin);   // 20261019 ZJH 程序放值不发信号
    m_pSettle->stop();   // 20261019 ZJH 没交的箭头作废（回显的是方案值）
    const bool bLive = m_state.bBound && m_state.value.isValid();   // 20261019 ZJH 有值
    m_pSpin->setValue(bLive ? m_state.value.toDouble() : 0.0);   // 20261019 ZJH 方案值；没有值放下限（显示「—」）
    m_strShown = m_pSpin->text();   // 20261019 ZJH 记下放进去的字（之后不等就是用户在改）
}

// 20261019 ZJH 立刻交（回车 / 失焦 / 箭头停下）
void ParamSpinWidget::commitNow() {
    m_pSettle->stop();   // 20261019 ZJH 不再等
    if (!m_state.bBound || !m_state.bEditable) return;   // 20261019 ZJH 此刻不能改（变灰清焦点时也走这里）
    // 20261019 ZJH 评审 A-2「没动过不交」：由下面的同值判断兜住——范围包进了方案值（框里放进去的就是方案值）、按显示的小数位比（Q14c 变异 W12：原来那道判断走不到，删）
    const double d = m_pSpin->value();   // 20261019 ZJH 框里的值（已钳在范围内）
    // 20261019 ZJH 评审 A-1：交过、还没回显时又来一次同一个值（运行画面在弹登录框，嵌套事件循环里调整框失焦）——不再交
    if (m_bResync && d == m_dPending) return;
    const int nDec = m_state.nDecimals;   // 20261019 ZJH 按显示的小数位比
    const bool bSame = m_state.value.isValid() && QString::number(d, 'f', nDec) == QString::number(m_state.value.toDouble(), 'f', nDec);   // 20261019 ZJH 与方案值显示一样
    if (bSame) {   // 20261019 ZJH 没改（失焦 / 箭头点了又点回来）：不交（不记空审计）
        m_strShown = m_pSpin->text();   // 20261019 ZJH 框里的字算放好的
        return;   // 20261019 ZJH 不交
    }
    m_bResync = true;   // 20261019 ZJH 交了：下一次状态无论如何回显（被拒恢复、钳位显示改正后的值）
    m_dPending = d;     // 20261019 ZJH 记下交的值（回显之前同一个值不再交）
    emit valueEdited(m_strExpose, QVariant(d));   // 20261019 ZJH 交给运行画面（排队连接）
}

// ---------------- 复选框 ----------------
ParamCheckWidget::ParamCheckWidget(QWidget* pParent) : QWidget(pParent) {
    m_pCheck = new QCheckBox(this);   // 20261019 ZJH 复选框
    m_pCheck->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不抢焦点（扫码枪 / 键盘输入不落到它，同 Q14b 评审 A-M2）
    m_pCheck->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满格子（整格都点得中）
    fillLayout(this, m_pCheck);   // 20261019 ZJH 放进布局
    connect(m_pCheck, &QCheckBox::clicked, this, [this](bool bChecked) {   // 20261019 ZJH 用户点了（程序勾选不发 clicked）
        if (!m_state.bBound || !m_state.bEditable) {   // 20261019 ZJH 此刻不能改（灰着点不到，防御）
            const QSignalBlocker blk(m_pCheck);   // 20261019 ZJH 弹回不发信号
            m_pCheck->setChecked(m_state.value.toBool());   // 20261019 ZJH 弹回方案值
            return;   // 20261019 ZJH 不交
        }
        emit valueEdited(m_strExpose, QVariant(bChecked));   // 20261019 ZJH 交给运行画面
    });
    m_pCheck->setEnabled(false);   // 20261019 ZJH 初始灰（还没交状态）
}

// 20261019 ZJH 复选框按属性配（开放项、文字、字号、颜色）
void ParamCheckWidget::configure(const QVariantMap& mapProps) {
    m_mapProps = mapProps;   // 20261019 ZJH 留着
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH 连的开放项
    applyFontPt(m_pCheck, mapProps, 12);   // 20261019 ZJH 字号（缺省 12）
    m_pCheck->setStyleSheet(styleOf("QCheckBox", colorText(mapProps, "color"), QString()));   // 20261019 ZJH 字色（空跟主题）
    const QString strText = mapProps.value(QStringLiteral("text")).toString();   // 20261019 ZJH 文字
    m_pCheck->setText(strText.isEmpty() ? m_strExpose : strText);   // 20261019 ZJH 交状态之前先显示（空 = 开放项名）
}

// 20261019 ZJH 复选框收状态（勾选每次回显）
void ParamCheckWidget::setExposeState(const ExposeWidgetState& st) {
    const bool bSame = st == m_state;   // 20261019 ZJH 状态没变
    m_state = st;   // 20261019 ZJH 记下
    if (!bSame) {   // 20261019 ZJH 变了才重设字、可改、悬停
        m_pCheck->setText(m_state.strText);   // 20261019 ZJH 文字
        m_pCheck->setEnabled(m_state.bBound && m_state.bEditable);   // 20261019 ZJH 只读 = 灰
        m_pCheck->setToolTip(m_state.strTip);   // 20261019 ZJH 悬停
        setToolTip(m_state.strTip);   // 20261019 ZJH 外框也挂
    }
    const QSignalBlocker blk(m_pCheck);   // 20261019 ZJH 程序勾选不发信号
    m_pCheck->setChecked(m_state.bBound && m_state.value.toBool());   // 20261019 ZJH 每次都回显（点了被拒时状态没变，也要弹回）
}

// ---------------- 组合框 ----------------
ParamComboWidget::ParamComboWidget(QWidget* pParent) : QWidget(pParent) {
    m_pCombo = new QComboBox(this);   // 20261019 ZJH 组合框
    m_pCombo->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不抢焦点（键盘搜索会换掉选择）
    // 20261019 ZJH 评审 A-3：QComboBox 不看焦点也吃滚轮（滚一下就换选中、写参数）——装滚轮守卫：没焦点不吃，NoFocus 就永远不吃
    m_pCombo->installEventFilter(new WheelGuard(m_pCombo));
    m_pCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满格子
    fillLayout(this, m_pCombo);   // 20261019 ZJH 放进布局
    connect(m_pCombo, &QComboBox::activated, this, [this](int nIndex) {   // 20261019 ZJH 用户选了（程序换选中不发 activated）
        const QVariant v = m_pCombo->itemData(nIndex);   // 20261019 ZJH 那一项的值
        if (!m_state.bBound || !m_state.bEditable || !v.isValid()) {   // 20261019 ZJH 此刻不能改 / 选了「—」
            syncCurrent();   // 20261019 ZJH 弹回
            return;   // 20261019 ZJH 不交
        }
        if (exposeSameValue(v, m_state.value)) return;   // 20261019 ZJH 选的就是此刻的值：不交（不记空审计）
        emit valueEdited(m_strExpose, v);   // 20261019 ZJH 交给运行画面
    });
    refill();   // 20261019 ZJH 初始一项「—」
    m_pCombo->setEnabled(false);   // 20261019 ZJH 初始灰
}

// 20261019 ZJH 组合框按属性配（开放项、字号）
void ParamComboWidget::configure(const QVariantMap& mapProps) {
    m_mapProps = mapProps;   // 20261019 ZJH 留着
    m_strExpose = mapProps.value(QStringLiteral("expose")).toString();   // 20261019 ZJH 连的开放项
    applyFontPt(m_pCombo, mapProps, 12);   // 20261019 ZJH 字号（缺省 12）
}

// 20261019 ZJH 组合框收状态（清单变了才重填、选中每次回显）
void ParamComboWidget::setExposeState(const ExposeWidgetState& st) {
    const bool bRefill = st.bBound != m_state.bBound || st.vecItems != m_state.vecItems;   // 20261019 ZJH 清单变了才重填（弹出着的下拉不被刷掉；构造时已填一项「—」）
    const bool bSame = st == m_state;   // 20261019 ZJH 状态没变
    m_state = st;   // 20261019 ZJH 记下
    if (bRefill) refill();   // 20261019 ZJH 重填清单
    if (!bSame) {   // 20261019 ZJH 变了才重设可改、悬停
        m_pCombo->setEnabled(m_state.bBound && m_state.bEditable);   // 20261019 ZJH 只读 = 灰
        m_pCombo->setToolTip(m_state.strTip);   // 20261019 ZJH 悬停
        setToolTip(m_state.strTip);   // 20261019 ZJH 外框也挂
    }
    syncCurrent();   // 20261019 ZJH 每次都回显选中（选了被拒时状态没变，也要弹回）
}

// 20261019 ZJH 按状态重填清单
void ParamComboWidget::refill() {
    const QSignalBlocker blk(m_pCombo);   // 20261019 ZJH 重填不发信号
    m_pCombo->clear();   // 20261019 ZJH 清空
    if (!m_state.bBound || m_state.vecItems.isEmpty()) {   // 20261019 ZJH 没连上 / 没有清单：一项「—」
        m_pCombo->addItem(QStringLiteral("—"), QVariant());   // 20261019 ZJH 空值
    } else {   // 20261019 ZJH 逐项
        for (const ExposeChoice& c : m_state.vecItems) m_pCombo->addItem(c.strText, c.value);   // 20261019 ZJH 显示 + 值
    }
}

// 20261019 ZJH 选中与方案值一样的那一项
void ParamComboWidget::syncCurrent() {
    const QSignalBlocker blk(m_pCombo);   // 20261019 ZJH 程序换选中不发信号
    if (!m_state.bBound || m_state.vecItems.isEmpty()) {   // 20261019 ZJH 只有「—」
        m_pCombo->setCurrentIndex(0);   // 20261019 ZJH 选它
        return;   // 20261019 ZJH 完
    }
    int nIndex = -1;   // 20261019 ZJH 与方案值一样的那一项
    for (int i = 0; i < m_pCombo->count(); ++i) {   // 20261019 ZJH 逐项比
        if (exposeSameValue(m_pCombo->itemData(i), m_state.value)) { nIndex = i; break; }   // 20261019 ZJH 找到
    }
    // 20261019 ZJH 不在清单里（方案值不是清单里的任何一项）：空白——不假装选中第 0 项（同属性面板的选项框）
    m_pCombo->setCurrentIndex(nIndex);
}

}  // namespace quartz::ui
