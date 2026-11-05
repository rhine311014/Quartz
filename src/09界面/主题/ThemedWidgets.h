#pragma once
// 20261028 ZJH P3-e / g / h / i 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §5 §7 §8 §9）：四个统一的小部件——
//   InlineBanner  行内横幅：提示 / 警示 / 出错三档，左 3 px 色条 + 图标 + 一行字 + 可选动作按钮（原来 5 处各自染红、通讯页一套 Bootstrap 浅色横幅）
//   EmptyState    空状态：48 px 线性图标 + 一句标题 + 一行说明 + 可选主按钮，居中（原来 40 多处各写各的，判定块空闲两根白条）
//   InfoTip       ⓘ 悬停说明：14 px 图标，悬停 / 点按出说明（原来约 150 处常驻折行说明，页面像说明书）
//   RegionHeader  区块标题条：28 px，凸起底 + 下边线 + 图标 + 粗字 + 右侧可挂按钮（用户选的原型 A）
// 颜色一律在画 / 切主题时从令牌取，订阅 Theme::changed；样式表里只用对象名选择器（UIP1-qss-selectors 不许裸类名）
#include "Icons.h"
#include "UiMetrics.h"    // 20261028 ZJH P3-h：withInfoTip 的间隔取刻度令牌

#include <QFrame>
#include <QHBoxLayout>    // 20261028 ZJH P3-h：withInfoTip 的一行横排
#include <QLabel>
#include <QString>
#include <QTabBar>        // 20261028 ZJH P3-h：addTabInfoTip 挂在页签按钮位
#include <QTabWidget>     // 20261028 ZJH P3-h：addTabInfoTip 的页签控件
#include <QWidget>

#include <functional>

class QHBoxLayout;   // 20261028 ZJH RegionHeader 的横排布局（只存指针，不必引全头）
class QPainter;      // 20261028 ZJH P3-g：paintEmptyState 的参数
class QPushButton;   // 20261028 ZJH 横幅 / 空状态的动作按钮（只存指针）

namespace quartz::ui {

// ---------------------------------------------------------------------------
// 20261028 ZJH 行内横幅
// ---------------------------------------------------------------------------
class InlineBanner : public QFrame {
    Q_OBJECT
public:
    enum class Level { Info, Warn, Error };   // 20261028 ZJH 横幅三档：提示 / 警示 / 出错
    explicit InlineBanner(QWidget* pParent = nullptr);                             // 20261028 ZJH 建图标、文字、动作按钮三件；初始是一条藏起的提示档横幅
    void setMessage(Level level, const QString& strText);                          // 20261028 ZJH 级别 + 一行字（空字 = 藏起）
    void setAction(const QString& strText, std::function<void()> fnAction);        // 20261028 ZJH 右侧动作按钮（空字 = 不要）
    Level level() const { return m_level; }   // 20261028 ZJH 当前级别（用例读）
    QString text() const;                                                           // 20261028 ZJH 用例
    QPushButton* actionButton() const { return m_pAction; }                         // 20261028 ZJH 用例
    static QString levelName(Level level);                                          // 20261028 ZJH 样式表属性值 info / warn / error（纯函数）

private:
    void refreshLook();                 // 20261028 ZJH 按级别与当前主题摆图标（样式表管底与色条）
    Level m_level = Level::Info;        // 20261028 ZJH 当前级别（缺省提示档）
    QLabel* m_pIcon = nullptr;          // 20261028 ZJH 左侧图标
    QLabel* m_pText = nullptr;          // 20261028 ZJH 文字（可换行）
    QPushButton* m_pAction = nullptr;   // 20261028 ZJH 动作按钮（缺省藏）
    std::function<void()> m_fnAction;   // 20261028 ZJH 点了做什么
};

// ---------------------------------------------------------------------------
// 20261028 ZJH 空状态
// ---------------------------------------------------------------------------
class EmptyState : public QWidget {
    Q_OBJECT
public:
    explicit EmptyState(QWidget* pParent = nullptr);                          // 20261028 ZJH 建图标、标题、说明、主按钮四件，上下弹簧把整组顶在中间
    // 20261028 ZJH 图标名（IconNames.h）、标题、说明（可空）
    void setContent(const QString& strIcon, const QString& strTitle, const QString& strDesc = QString());
    void setAction(const QString& strText, std::function<void()> fnAction);   // 20261028 ZJH 主按钮（空字 = 不要）
    QString title() const;                                                    // 20261028 ZJH 用例
    QString description() const;                                              // 20261028 ZJH 用例
    QPushButton* actionButton() const { return m_pAction; }                   // 20261028 ZJH 用例

private:
    void refreshIcon();                 // 20261028 ZJH 按当前主题与缩放比重画图标
    QString m_strIcon;                  // 20261028 ZJH 图标名
    QLabel* m_pIcon = nullptr;          // 20261028 ZJH 线性图标（禁用字色）
    QLabel* m_pTitle = nullptr;         // 20261028 ZJH 一句标题（小标题字号、正文色）
    QLabel* m_pDesc = nullptr;          // 20261028 ZJH 一行说明（辅助字号、次要字色；空时藏起）
    QPushButton* m_pAction = nullptr;   // 20261028 ZJH 主按钮（缺省藏起）
    std::function<void()> m_fnAction;   // 20261028 ZJH 主按钮点了做什么
};

// 20261028 ZJH P3-g 自绘控件里的空状态（图表、剖面这类 paintEvent 自己画的部件嵌不了 EmptyState 部件）：
// 与 EmptyState 同一个样子——线性图标（禁用字色）+ 一句标题（小标题字号、正文色）+ 可空一行说明（辅助字号、次要字色），
// 作为一组在 rc 里居中；rc 矮得放不下图标时只写字。dDpr = 画布的缩放比（图标按物理像素渲染才不糊）
void paintEmptyState(QPainter& painter, const QRect& rc, const QString& strIcon, const QString& strTitle,
                     const QString& strDesc = QString(), qreal dDpr = 1.0);   // 20261028 ZJH 说明可空；缩放比缺省 1

// ---------------------------------------------------------------------------
// 20261028 ZJH ⓘ 悬停说明
// ---------------------------------------------------------------------------
class InfoTip : public QLabel {
    Q_OBJECT
public:
    explicit InfoTip(const QString& strTip = QString(), QWidget* pParent = nullptr);   // 20261028 ZJH 16 px 见方的 ⓘ；说明可空（空 = 不摆）
    void setTip(const QString& strTip);   // 20261028 ZJH 说明文字（也是无障碍描述）
    // 20261028 ZJH P3-h 评审 1：交回原文（悬停框里的 toolTip() 可能被包成限宽富文本，见 setTip）
    QString tip() const { return m_strTip; }

protected:
    void mousePressEvent(QMouseEvent* pEvent) override;   // 20261028 ZJH 点按也出说明（触摸屏没有悬停）

private:
    void refreshIcon();   // 20261028 ZJH 按当前主题与缩放比重画 ⓘ 图标（次要字色）
    QString m_strTip;   // 20261028 ZJH P3-h 评审 1：说明原文（用例、读屏读它）
};

// 20261028 ZJH P3-h 评审 1（设计 §8「最宽 320 px、自动换行」）：悬停框里的说明文字——Qt 的提示框只有富文本才折行，纯文本一句长话
// 会拉成一两千像素的一行。短句（一行放得下 nMaxWidthPx）原样交回；长句包成固定宽的表格富文本让它折行（纯文本先转义，已是富文本的原样包）。
// 返回: 交给 setToolTip / QToolTip::showText 的字
QString wrappedTipText(const QString& strTip, int nMaxWidthPx = 320);

// 20261028 ZJH P3-h（设计 §8，审核 V13）：常驻折行说明收进 ⓘ 之后的摆法——「说明所解释的那个东西」后面紧跟一个 ⓘ。
// 一行容器 = [主控件][ⓘ][弹簧]：主控件（字段名标签 / 勾选框 / 小标题）换父到这一行里，调用方把返回的行摆到原来摆主控件的位置
// （表单的标签格、竖排布局里那一格）。ppTip 交回这个 ⓘ（要改说明、跟着露藏时用；可空）。
// 注意：主控件会换父——自动互斥的单选钮别用它（换了父就不再与原来的兄弟同组），改用横排布局把 ⓘ 摆在它后面
inline QWidget* withInfoTip(QWidget* pLead, const QString& strTip, QWidget* pParent, InfoTip** ppTip = nullptr) {
    auto* pRow = new QWidget(pParent);                        // 20261028 ZJH 一行的容器（透明，不画底）
    auto* pLay = new QHBoxLayout(pRow);                       // 20261028 ZJH 横排
    pLay->setContentsMargins(0, 0, 0, 0);                     // 20261028 ZJH 不留边：与原来单摆主控件时对齐
    pLay->setSpacing(uiTokens().nSpace1);                     // 20261028 ZJH 主控件与 ⓘ 之间 4 px（刻度令牌）
    pLay->addWidget(pLead);                                   // 20261028 ZJH 主控件（换父到本行）
    auto* pTip = new InfoTip(strTip, pRow);                   // 20261028 ZJH ⓘ：悬停 / 点按出原来那段说明
    pLay->addWidget(pTip, 0, Qt::AlignVCenter);               // 20261028 ZJH 紧跟主控件、竖直居中
    pLay->addStretch(1);                                      // 20261028 ZJH 余宽放右边（ⓘ 不被推到行尾）
    if (ppTip) *ppTip = pTip;                                 // 20261028 ZJH 调用方要就交回
    return pRow;                                              // 20261028 ZJH 交回这一行
}

// 20261028 ZJH P3-h 评审 3：表单行的字段名标签（带伙伴）——QFormLayout::addRow(字串, 字段) 原来会自动 setBuddy（Alt 快捷键跳到字段、
// 读屏把字段名读给字段）；改成 addRow(withInfoTip(标签, …), 字段) 之后标签是手建的，伙伴要自己设
inline QLabel* buddyLabel(const QString& strText, QWidget* pBuddy, QWidget* pParent) {
    auto* pLabel = new QLabel(strText, pParent);   // 20261028 ZJH 字段名
    pLabel->setBuddy(pBuddy);                      // 20261028 ZJH 伙伴 = 它说的那个字段
    return pLabel;                                 // 20261028 ZJH 交回（给 withInfoTip 当主控件）
}

// 20261028 ZJH P3-h：整页的说明（页里没有字段名 / 小标题可挂）挂在这一页的页签上——页签标题就是这一页的标题。
// ⓘ 放在页签右侧按钮位（QTabBar::setTabButton）；返回这个 ⓘ（用例读说明用）
inline InfoTip* addTabInfoTip(QTabWidget* pTabs, int nIndex, const QString& strTip) {
    if (!pTabs || nIndex < 0 || nIndex >= pTabs->count()) return nullptr;   // 20261028 ZJH 防御：没有页签控件 / 页没加进去 / 下标越界（P3-h 评审：越界的 ⓘ 会游离在页签条左上角）
    auto* pTip = new InfoTip(strTip, pTabs->tabBar());        // 20261028 ZJH ⓘ 归页签条所有
    pTabs->tabBar()->setTabButton(nIndex, QTabBar::RightSide, pTip);   // 20261028 ZJH 摆在这个页签标题右边
    return pTip;                                              // 20261028 ZJH 交回
}

// ---------------------------------------------------------------------------
// 20261028 ZJH 区块标题条
// ---------------------------------------------------------------------------
class RegionHeader : public QFrame {
    Q_OBJECT
public:
    explicit RegionHeader(const QString& strIcon, const QString& strTitle, QWidget* pParent = nullptr);   // 20261028 ZJH 图标名可空（空 = 不摆图标）；固定 28 px 高
    void setTitle(const QString& strTitle);           // 20261028 ZJH 换标题字
    QString title() const;                            // 20261028 ZJH 当前标题字（用例读）
    QLabel* titleLabel() const { return m_pTitle; }   // 20261028 ZJH P3-i：标题字那个标签（宿主要读写它的字、挂提示时用）
    void addTrailing(QWidget* pWidget);   // 20261028 ZJH 右侧挂按钮 / ⓘ（从左往右依次排在弹簧之后）
    void insertAfterTitle(QWidget* pWidget, int nStretch = 0);   // 20261104 ZJH P2b：标题字后面紧跟着插一个（换父到标题条；排在弹簧前面，nStretch 分剩下的宽）

private:
    void refreshIcon();                   // 20261028 ZJH 按当前主题与缩放比重画图标
    QString m_strIcon;                    // 20261028 ZJH 图标名（空 = 没有图标）
    QLabel* m_pIcon = nullptr;            // 20261028 ZJH 左侧图标
    QLabel* m_pTitle = nullptr;           // 20261028 ZJH 标题字（正文字号加粗）
    QHBoxLayout* m_pLayout = nullptr;     // 20261028 ZJH 横排布局（addTrailing 往弹簧后面接）
};

}
