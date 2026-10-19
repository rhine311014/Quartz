// 20261019 ZJH Q14d-T3：见 ViewWidgets.h 头注
#include "ViewWidgets.h"
#include "Theme.h"   // 20261019 ZJH 空颜色跟主题
#include "I18n.h"    // 20261019 ZJH Q14g：语言代码与给人看的名字
#include "WheelGuard.h"   // 20261019 ZJH Q14g：语言下拉没焦点不吃滚轮（滚过去一下就换语言、重建整个画面）

#include <QColor>
#include <QComboBox>   // 20261019 ZJH Q14g：语言选择
#include <QPushButton>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>

#include <algorithm>   // 20261019 ZJH std::min
#include <cmath>       // 20261019 ZJH std::lround

namespace quartz::ui {

namespace {

// 20261019 ZJH 属性里的颜色：合法的 #rrggbb 返回它，空或认不出返回空（跟主题）——同 ExposeWidgets 的口径
QString colorText(const QVariantMap& mapProps, const char* szKey) {
    const QString str = mapProps.value(QString::fromLatin1(szKey)).toString();   // 20261019 ZJH 属性原文
    return (!str.isEmpty() && QColor(str).isValid()) ? str : QString();   // 20261019 ZJH 认得出才用
}

}  // namespace

// ---------------- 对话框按钮 ----------------
DialogButtonWidget::DialogButtonWidget(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261019 ZJH 按钮撑满格子
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    m_pButton = new QPushButton(this);   // 20261019 ZJH 按钮
    m_pButton->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不抢焦点（同 Q14b 评审 A-M2）
    m_pButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满
    m_pButton->setMinimumSize(1, 1);   // 20261019 ZJH 显式最小：布局不按它的建议尺寸把外框顶大（Q14c T3-d）
    pLayout->addWidget(m_pButton);   // 20261019 ZJH 放进布局
    connect(m_pButton, &QPushButton::clicked, this, [this] {   // 20261019 ZJH 用户点了
        if (m_state.bEnabled) emit clicked();   // 20261019 ZJH 可点才发（灰着点不到，防御）
    });
    m_pButton->setEnabled(false);   // 20261019 ZJH 初始灰（还没交状态）
}

// 20261019 ZJH 对话框按钮按属性配
void DialogButtonWidget::configure(const QVariantMap& mapProps) {
    m_pButton->setText(mapProps.value(QStringLiteral("text")).toString());   // 20261019 ZJH 文字（用户填的；Q14g：运行画面交进来的已按界面文字语言套过译文）
    m_strTarget = mapProps.value(QStringLiteral("target")).toString().trimmed();   // 20261019 ZJH 目标视图
    m_bModal = mapProps.value(QStringLiteral("modal"), true).toBool();   // 20261019 ZJH 模态（缺省是）
    QFont font = m_pButton->font();   // 20261019 ZJH 在原字体上改
    font.setPointSize(qBound(6, mapProps.value(QStringLiteral("fontPt"), 14).toInt(), 72));   // 20261019 ZJH 字号
    m_pButton->setFont(font);   // 20261019 ZJH 设回去
    const QString strColor = colorText(mapProps, "color");   // 20261019 ZJH 字色（空 = 主题）
    const QString strBg = colorText(mapProps, "background");   // 20261019 ZJH 底色（空 = 主题）
    QString strCss;   // 20261019 ZJH 声明体
    if (!strColor.isEmpty()) strCss += QStringLiteral("color:%1;").arg(strColor);   // 20261019 ZJH 字色
    if (!strBg.isEmpty()) strCss += QStringLiteral("background-color:%1;").arg(strBg);   // 20261019 ZJH 底色
    m_pButton->setStyleSheet(strCss.isEmpty() ? QString() : QStringLiteral("QPushButton{%1}").arg(strCss));   // 20261019 ZJH 都空 = 跟主题（清掉旧样式）
}

// 20261019 ZJH 按钮上的字（见头文件）
QString DialogButtonWidget::text() const {
    return m_pButton->text();   // 20261019 ZJH 按钮上的字
}

// 20261019 ZJH 对话框按钮收状态
void DialogButtonWidget::setTargetState(const UiDialogTarget& st) {
    if (st == m_state) return;   // 20261019 ZJH 没变：不重设
    m_state = st;   // 20261019 ZJH 记下
    m_pButton->setEnabled(st.bEnabled);   // 20261019 ZJH 不能点 = 灰（同 MERLIC 的「非活动」）
    m_pButton->setToolTip(st.strTip);   // 20261019 ZJH 悬停
    setToolTip(st.strTip);   // 20261019 ZJH 外框也挂（灰掉的按钮收不到悬停）
}

// ---------------- 选项卡视图 ----------------
TabViewWidget::TabViewWidget(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261019 ZJH 上页签、下页面
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    pLayout->setSpacing(0);   // 20261019 ZJH 页签贴着页面
    m_pBar = new QTabBar(this);   // 20261019 ZJH 页签条
    m_pBar->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不抢焦点
    m_pBar->setExpanding(false);   // 20261019 ZJH 页签按字宽（同 MERLIC）
    m_pBar->setMinimumSize(1, 1);   // 20261019 ZJH 不按页签总宽把外框顶大
    m_pStack = new QStackedWidget(this);   // 20261019 ZJH 页面堆
    m_pStack->setMinimumSize(1, 1);   // 20261019 ZJH 同上
    pLayout->addWidget(m_pBar);   // 20261019 ZJH 页签条
    pLayout->addWidget(m_pStack, 1);   // 20261019 ZJH 页面占满其余
    connect(m_pBar, &QTabBar::currentChanged, this, [this](int nIndex) {   // 20261019 ZJH 切页
        if (nIndex < 0 || nIndex >= m_vecPages.size()) return;   // 20261019 ZJH 清空时会来一次 -1
        m_pStack->setCurrentIndex(nIndex);   // 20261019 ZJH 页面跟着
        emit currentPageChanged(m_vecPages.at(nIndex).first);   // 20261019 ZJH 告诉运行画面
    });
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyStyle(); });   // 20261019 ZJH 评审 B-11：活动色跟主题时，换主题要重设样式表（写进去的是那一刻的颜色）
    applyStyle();   // 20261019 ZJH 缺省样式
}

// 20261019 ZJH 选项卡视图按属性配
void TabViewWidget::configure(const QVariantMap& mapProps) {
    m_lstSelected = mapProps.value(QStringLiteral("views")).toStringList();   // 20261019 ZJH 选定的视图（属性已收拾过）
    m_nFontPt = qBound(6, mapProps.value(QStringLiteral("fontPt"), 12).toInt(), 72);   // 20261019 ZJH 字号
    m_strActiveColor = colorText(mapProps, "activeColor");   // 20261019 ZJH 活动页签色（空 = 主题主色）
    applyStyle();   // 20261019 ZJH 重设样式
}

// 20261019 ZJH 页签字号与活动色
void TabViewWidget::applyStyle() {
    QFont font = m_pBar->font();   // 20261019 ZJH 在原字体上改
    font.setPointSize(m_nFontPt);   // 20261019 ZJH 字号
    m_pBar->setFont(font);   // 20261019 ZJH 设回去
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    const QString strActive = m_strActiveColor.isEmpty() ? t.colorPrimary.name() : m_strActiveColor;   // 20261019 ZJH 活动页签底色
    m_pBar->setStyleSheet(QStringLiteral("QTabBar::tab:selected{background-color:%1;color:%2;}").arg(strActive, t.colorOnAccent.name()));   // 20261019 ZJH 活动页签主色白字（同 MERLIC 截图）
}

// 20261019 ZJH 交此刻的页（见头文件）
bool TabViewWidget::setPages(const QVector<QPair<QString, QString>>& vecPages) {
    if (vecPages == m_vecPages) return false;   // 20261019 ZJH 一样：不动（当前页留着）
    const QString strCurrent = currentViewId();   // 20261019 ZJH 原来的当前页
    {
        const QSignalBlocker blk(m_pBar);   // 20261019 ZJH 重建时不发切页
        while (m_pBar->count() > 0) m_pBar->removeTab(0);   // 20261019 ZJH 清页签
    }
    while (m_pStack->count() > 0) {   // 20261019 ZJH 清页宿主（调用方已先摘掉页里的控件实例）
        QWidget* pPage = m_pStack->widget(0);   // 20261019 ZJH 第一页
        m_pStack->removeWidget(pPage);   // 20261019 ZJH 摘下
        pPage->deleteLater();   // 20261019 ZJH 排到下一轮删（里面可能还有正在拆的控件）
    }
    m_vecPages = vecPages;   // 20261019 ZJH 记下
    int nCurrent = 0;   // 20261019 ZJH 新的当前页（缺省第一页，同 MERLIC）
    {
        const QSignalBlocker blk(m_pBar);   // 20261019 ZJH 重建时不发切页
        for (int i = 0; i < m_vecPages.size(); ++i) {   // 20261019 ZJH 逐页
            auto* pPage = new QWidget(m_pStack);   // 20261019 ZJH 页宿主
            pPage->setObjectName(QStringLiteral("tabPage:") + m_vecPages.at(i).first);   // 20261019 ZJH 认得出是哪一页（用例）
            m_pStack->addWidget(pPage);   // 20261019 ZJH 放进页面堆
            m_pBar->addTab(m_vecPages.at(i).second);   // 20261019 ZJH 页签名 = 视图名
            if (m_vecPages.at(i).first == strCurrent) nCurrent = i;   // 20261019 ZJH 原来的当前页还在：留在它上面
        }
        if (!m_vecPages.isEmpty()) m_pBar->setCurrentIndex(nCurrent);   // 20261019 ZJH 选当前页
    }
    if (!m_vecPages.isEmpty()) m_pStack->setCurrentIndex(nCurrent);   // 20261019 ZJH 页面跟着
    return true;   // 20261019 ZJH 页变了
}

// 20261019 ZJH 此刻的页（见头文件）
QStringList TabViewWidget::pageIds() const {
    QStringList lst;   // 20261019 ZJH 结果
    for (const auto& pr : m_vecPages) lst << pr.first;   // 20261019 ZJH 按先后
    return lst;   // 20261019 ZJH 交回
}

// 20261019 ZJH 那一页的宿主（见头文件）
QWidget* TabViewWidget::pageHost(const QString& strViewId) const {
    for (int i = 0; i < m_vecPages.size(); ++i) {   // 20261019 ZJH 逐页找
        if (m_vecPages.at(i).first == strViewId) return m_pStack->widget(i);   // 20261019 ZJH 找到：那一页的宿主
    }
    return nullptr;   // 20261019 ZJH 没有这一页
}

// 20261019 ZJH 当前页的视图（见头文件）
QString TabViewWidget::currentViewId() const {
    const int n = m_pBar->currentIndex();   // 20261019 ZJH 当前页下标
    return (n >= 0 && n < m_vecPages.size()) ? m_vecPages.at(n).first : QString();   // 20261019 ZJH 没有页时空
}

// 20261019 ZJH 切到某一页（见头文件）
bool TabViewWidget::setCurrentViewId(const QString& strViewId) {
    for (int i = 0; i < m_vecPages.size(); ++i) {   // 20261019 ZJH 逐页找
        if (m_vecPages.at(i).first != strViewId) continue;   // 20261019 ZJH 不是它
        m_pBar->setCurrentIndex(i);   // 20261019 ZJH 切过去（页面跟着、发切页）
        return true;   // 20261019 ZJH 切了
    }
    return false;   // 20261019 ZJH 没有这一页
}

// ---------------- 对话框窗口 ----------------
ViewDialog::ViewDialog(const QString& strViewId, const QString& strTitle, const QSize& szContent, bool bModal, QWidget* pParent)
    : QDialog(pParent), m_strViewId(strViewId) {   // 20261019 ZJH 续行：记下视图编号
    setWindowTitle(strTitle);   // 20261019 ZJH 标题 = 视图名（用户起的；Q14g：运行画面按界面文字语言取译名）
    // 20261019 ZJH 模态：父窗口（及其上各层）不可操作（同 MERLIC「父窗口非活动」）——评审 B-7：原用应用模态，连无关的顶层窗口也挡
    setWindowModality(bModal ? Qt::WindowModal : Qt::NonModal);
    setAttribute(Qt::WA_DeleteOnClose);   // 20261019 ZJH 关了就删（运行画面在 destroyed 里摘掉里面的控件实例；finished 只把窗口从对话框表摘掉）
    auto* pLayout = new QVBoxLayout(this);   // 20261019 ZJH 宿主撑满
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    m_pHost = new QWidget(this);   // 20261019 ZJH 摆控件的宿主
    m_pHost->setObjectName(QStringLiteral("dialogHost:") + strViewId);   // 20261019 ZJH 认得出（用例）
    m_pHost->setMinimumSize(1, 1);   // 20261019 ZJH 不按里面控件的建议尺寸撑
    pLayout->addWidget(m_pHost);   // 20261019 ZJH 放进布局
    resize(szContent);   // 20261019 ZJH 工作区尺寸（已按屏幕缩过）
}

// 20261019 ZJH 内容尺寸（见头文件）
QSize ViewDialog::fitContent(const QSize& szView, const QSize& szAvailable) {
    if (szView.isEmpty() || szAvailable.isEmpty()) return szView;   // 20261019 ZJH 评审 B：拿不到可用区域 / 视图尺寸为 0——原样（不缩成 0 × 0）
    const double dW = szAvailable.width() * 0.9;    // 20261019 ZJH 可用宽的 90%
    const double dH = szAvailable.height() * 0.9;   // 20261019 ZJH 可用高的 90%
    if (szView.width() <= dW && szView.height() <= dH) return szView;   // 20261019 ZJH 放得下：原样（设计像素 1:1）
    const double dScale = std::min(dW / szView.width(), dH / szView.height());   // 20261019 ZJH 同一个比例缩
    return QSize(static_cast<int>(std::lround(szView.width() * dScale)), static_cast<int>(std::lround(szView.height() * dScale)));   // 20261019 ZJH 四舍五入
}

// ---------------- 语言选择（Q14g） ----------------
LanguageSelectWidget::LanguageSelectWidget(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261019 ZJH 下拉撑满格子
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    m_pCombo = new QComboBox(this);   // 20261019 ZJH 下拉
    m_pCombo->setFocusPolicy(Qt::NoFocus);   // 20261019 ZJH 不抢焦点（键盘搜索会换掉选择）
    m_pCombo->installEventFilter(new WheelGuard(m_pCombo));   // 20261019 ZJH 没焦点不吃滚轮（NoFocus 就永远不吃）
    m_pCombo->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);   // 20261019 ZJH 撑满
    m_pCombo->setMinimumSize(1, 1);   // 20261019 ZJH 显式最小：不按建议尺寸把外框顶大（同对话框按钮）
    for (const QString& strCode : i18n::languageCodes())   // 20261019 ZJH 每种认得的语言
        m_pCombo->addItem(QStringLiteral("%1 (%2)").arg(i18n::languageName(strCode), strCode), strCode);   // 20261019 ZJH 「本族语名 (代码)」，数据 = 代码
    pLayout->addWidget(m_pCombo);   // 20261019 ZJH 放进布局
    connect(m_pCombo, &QComboBox::activated, this, [this](int nIndex) {   // 20261019 ZJH 用户选了（程序换当前项不发 activated）
        emit languageChosen(m_pCombo->itemData(nIndex).toString());   // 20261019 ZJH 交代码（选的就是当前那一种由运行画面判，不重建）
    });
}

// 20261019 ZJH 语言选择按属性配
void LanguageSelectWidget::configure(const QVariantMap& mapProps) {
    QFont font = m_pCombo->font();   // 20261019 ZJH 在原字体上改
    font.setPointSize(qBound(6, mapProps.value(QStringLiteral("fontPt"), 14).toInt(), 72));   // 20261019 ZJH 字号
    m_pCombo->setFont(font);   // 20261019 ZJH 设回去
    const QString strColor = colorText(mapProps, "color");   // 20261019 ZJH 字色（空 = 主题）
    const QString strBg = colorText(mapProps, "background");   // 20261019 ZJH 底色（空 = 主题）
    QString strCss;   // 20261019 ZJH 声明体
    if (!strColor.isEmpty()) strCss += QStringLiteral("color:%1;").arg(strColor);   // 20261019 ZJH 字色
    if (!strBg.isEmpty()) strCss += QStringLiteral("background-color:%1;").arg(strBg);   // 20261019 ZJH 底色
    m_pCombo->setStyleSheet(strCss.isEmpty() ? QString() : QStringLiteral("QComboBox{%1}").arg(strCss));   // 20261019 ZJH 都空 = 跟主题（清掉旧样式）
}

// 20261019 ZJH 设当前项（见头文件）
void LanguageSelectWidget::setCurrentLanguage(const QString& strCode) {
    const QSignalBlocker block(m_pCombo);   // 20261019 ZJH 程序设的不当成用户选的
    const int nIdx = m_pCombo->findData(i18n::normalized(strCode));   // 20261019 ZJH 认不出的回落缺省
    m_pCombo->setCurrentIndex(nIdx >= 0 ? nIdx : 0);   // 20261019 ZJH 设
}

// 20261019 ZJH 当前项的代码（见头文件）
QString LanguageSelectWidget::currentLanguage() const {
    return m_pCombo->currentData().toString();   // 20261019 ZJH 数据 = 代码
}

}  // namespace quartz::ui
