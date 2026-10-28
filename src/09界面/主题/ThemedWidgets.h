#pragma once
// 20261028 ZJH P3-e / g / h / i 视觉体系（设计 2026-10-28-quartz-p3-visual-system-design.md §5 §7 §8 §9）：四个统一的小部件——
//   InlineBanner  行内横幅：提示 / 警示 / 出错三档，左 3 px 色条 + 图标 + 一行字 + 可选动作按钮（原来 5 处各自染红、通讯页一套 Bootstrap 浅色横幅）
//   EmptyState    空状态：48 px 线性图标 + 一句标题 + 一行说明 + 可选主按钮，居中（原来 40 多处各写各的，判定块空闲两根白条）
//   InfoTip       ⓘ 悬停说明：14 px 图标，悬停 / 点按出说明（原来约 150 处常驻折行说明，页面像说明书）
//   RegionHeader  区块标题条：28 px，凸起底 + 下边线 + 图标 + 粗字 + 右侧可挂按钮（用户选的原型 A）
// 颜色一律在画 / 切主题时从令牌取，订阅 Theme::changed；样式表里只用对象名选择器（UIP1-qss-selectors 不许裸类名）
#include "Icons.h"

#include <QFrame>
#include <QLabel>
#include <QString>
#include <QWidget>

#include <functional>

class QHBoxLayout;
class QPainter;      // 20261028 ZJH P3-g：paintEmptyState 的参数
class QPushButton;

namespace quartz::ui {

// ---------------------------------------------------------------------------
// 20261028 ZJH 行内横幅
// ---------------------------------------------------------------------------
class InlineBanner : public QFrame {
    Q_OBJECT
public:
    enum class Level { Info, Warn, Error };
    explicit InlineBanner(QWidget* pParent = nullptr);
    void setMessage(Level level, const QString& strText);                          // 20261028 ZJH 级别 + 一行字（空字 = 藏起）
    void setAction(const QString& strText, std::function<void()> fnAction);        // 20261028 ZJH 右侧动作按钮（空字 = 不要）
    Level level() const { return m_level; }
    QString text() const;                                                           // 20261028 ZJH 用例
    QPushButton* actionButton() const { return m_pAction; }                         // 20261028 ZJH 用例
    static QString levelName(Level level);                                          // 20261028 ZJH 样式表属性值 info / warn / error（纯函数）

private:
    void refreshLook();                 // 20261028 ZJH 按级别与当前主题摆图标（样式表管底与色条）
    Level m_level = Level::Info;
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
    explicit EmptyState(QWidget* pParent = nullptr);
    // 20261028 ZJH 图标名（IconNames.h）、标题、说明（可空）
    void setContent(const QString& strIcon, const QString& strTitle, const QString& strDesc = QString());
    void setAction(const QString& strText, std::function<void()> fnAction);   // 20261028 ZJH 主按钮（空字 = 不要）
    QString title() const;                                                    // 20261028 ZJH 用例
    QString description() const;                                              // 20261028 ZJH 用例
    QPushButton* actionButton() const { return m_pAction; }                   // 20261028 ZJH 用例

private:
    void refreshIcon();                 // 20261028 ZJH 按当前主题与缩放比重画图标
    QString m_strIcon;                  // 20261028 ZJH 图标名
    QLabel* m_pIcon = nullptr;
    QLabel* m_pTitle = nullptr;
    QLabel* m_pDesc = nullptr;
    QPushButton* m_pAction = nullptr;
    std::function<void()> m_fnAction;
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
    explicit InfoTip(const QString& strTip = QString(), QWidget* pParent = nullptr);
    void setTip(const QString& strTip);   // 20261028 ZJH 说明文字（也是无障碍描述）
    QString tip() const { return toolTip(); }

protected:
    void mousePressEvent(QMouseEvent* pEvent) override;   // 20261028 ZJH 点按也出说明（触摸屏没有悬停）

private:
    void refreshIcon();
};

// ---------------------------------------------------------------------------
// 20261028 ZJH 区块标题条
// ---------------------------------------------------------------------------
class RegionHeader : public QFrame {
    Q_OBJECT
public:
    explicit RegionHeader(const QString& strIcon, const QString& strTitle, QWidget* pParent = nullptr);
    void setTitle(const QString& strTitle);
    QString title() const;
    QLabel* titleLabel() const { return m_pTitle; }   // 20261028 ZJH P3-i：标题字那个标签（宿主要读写它的字、挂提示时用）
    void addTrailing(QWidget* pWidget);   // 20261028 ZJH 右侧挂按钮 / ⓘ（从左往右依次排在弹簧之后）

private:
    void refreshIcon();
    QString m_strIcon;
    QLabel* m_pIcon = nullptr;
    QLabel* m_pTitle = nullptr;
    QHBoxLayout* m_pLayout = nullptr;
};

}
