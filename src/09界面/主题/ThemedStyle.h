#pragma once
// 20261028 ZJH P3-e 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §5，审核 V18）：跟主题走的行内样式表。
//
// 原来不少控件把令牌色「烘」进行内样式表（setStyleSheet("color: #xxxxxx")）却没订阅 Theme::changed——切深浅之后旧色还挂着，
// 要等下一次数据刷新才换（状态栏的 chip、装配检查器、模板页……）。行内样式表优先级高于全局 QSS，全局那份重新生成也盖不住它。
// 本帮手把「按令牌生成样式表的函数」登记在控件身上：登记当场设一次，之后每次 Theme::changed 再按新令牌设一次。
//   - 连接归控件所有：登记对象是控件的子对象，控件析构它跟着走，连接随之断开（不会回调到已析构的控件）；
//   - 同一个控件再登记一次 = 换掉原来的函数（不叠第二条连接）——状态变了（出错 / 正常）就按新状态再登记一次；
//   - 生成的样式表与控件现有的一样就不重设（setStyleSheet 会让控件整个重走样式匹配，周期刷新的 chip 不白付这笔）；
//   - 函数里只拼字符串，不要在里面再登记（登记会换掉正在执行的那个函数）。
// 只在主线程用（样式表与 Theme 本来就只能在主线程碰）
#include "Theme.h"

#include <QObject>
#include <QString>
#include <QWidget>

#include <functional>
#include <utility>

namespace quartz::ui {

// 20261028 ZJH 登记对象的对象名：按它在控件的直接子对象里找回原来那一个（不用 dynamic_cast——跨模块的 RTTI 不可靠）
inline QString themedStyleBinderName() { return QStringLiteral("quartzThemedStyleBinder"); }

// 20261028 ZJH 登记对象：控件的子对象，存着生成样式表的函数，Theme::changed 时按新令牌重设。
// 不加 Q_OBJECT（没有自己的信号槽，不进 moc；连接用 lambda + 本对象当上下文）
class ThemedStyleBinder final : public QObject {
public:
    explicit ThemedStyleBinder(QWidget* pWidget) : QObject(pWidget), m_pWidget(pWidget) {   // 20261028 ZJH 挂在控件下（随控件一起销毁），记下控件
        setObjectName(themedStyleBinderName());   // 20261028 ZJH 再登记时按名字找回
        // 20261028 ZJH 上下文 = 本对象：控件析构 → 本对象析构 → 连接自动断开
        connect(&Theme::instance(), &Theme::changed, this, [this](const ThemeTokens& t) { apply(t); });
    }
    // 20261028 ZJH 换生成函数（空函数 = 清掉样式表）
    void setFn(std::function<QString(const ThemeTokens&)> fnCss) { m_fnCss = std::move(fnCss); }
    // 20261028 ZJH 按给定令牌生成并设上（与现有的一样就不重设）
    void apply(const ThemeTokens& t) {
        const QString strCss = m_fnCss ? m_fnCss(t) : QString();   // 20261028 ZJH 没有函数：清空
        if (m_pWidget->styleSheet() != strCss) m_pWidget->setStyleSheet(strCss);   // 20261028 ZJH 变了才设（省一次整控件重新匹配样式）
    }

private:
    QWidget* m_pWidget = nullptr;                          // 20261028 ZJH 被登记的控件（= 父对象，寿命比本对象长）
    std::function<QString(const ThemeTokens&)> m_fnCss;    // 20261028 ZJH 按令牌生成样式表的函数
};

// 20261028 ZJH 登记：当场按当前令牌设一次，之后每次切主题重设。同一个控件再登记 = 换掉函数（不叠连接）
inline void bindThemedStyle(QWidget* pWidget, std::function<QString(const ThemeTokens&)> fnCss) {
    if (!pWidget) return;   // 20261028 ZJH 空控件：什么都不做
    // 20261028 ZJH 找回原来那一个（只看直接子对象：子控件自己的登记对象不算）
    auto* pBinder = static_cast<ThemedStyleBinder*>(pWidget->findChild<QObject*>(themedStyleBinderName(), Qt::FindDirectChildrenOnly));
    if (!pBinder) pBinder = new ThemedStyleBinder(pWidget);   // 20261028 ZJH 第一次：新建（归控件所有）
    pBinder->setFn(std::move(fnCss));                          // 20261028 ZJH 换上这次的函数
    pBinder->apply(Theme::instance().tokens());                // 20261028 ZJH 当场设一次
}

// 20261028 ZJH 只上字色的简写：color: <令牌色>;（strExtra 接在后面，如 "font-weight: bold;"）
inline void bindThemedColor(QWidget* pWidget, QColor ThemeTokens::*pColor, const QString& strExtra = QString()) {
    // 20261028 ZJH 成员指针按值捕获：切主题时从新令牌里取同一个字段
    bindThemedStyle(pWidget, [pColor, strExtra](const ThemeTokens& t) { return QStringLiteral("color: %1;%2").arg((t.*pColor).name(), strExtra); });
}

// 20261028 ZJH 清掉：样式表清空、以后切主题也不再设（登记对象留着，函数换成空的）
inline void clearThemedStyle(QWidget* pWidget) {
    if (!pWidget) return;   // 20261028 ZJH 空控件：什么都不做
    // 20261028 ZJH 从没登记过：不为一次清空新建登记对象，样式表有字才清
    if (!pWidget->findChild<QObject*>(themedStyleBinderName(), Qt::FindDirectChildrenOnly)) {
        if (!pWidget->styleSheet().isEmpty()) pWidget->setStyleSheet(QString());   // 20261028 ZJH 清掉别处直接设的
        return;   // 20261028 ZJH 没有登记对象可换
    }
    bindThemedStyle(pWidget, nullptr);   // 20261028 ZJH 空函数 = 清空样式表、以后切主题也不再设
}

}
