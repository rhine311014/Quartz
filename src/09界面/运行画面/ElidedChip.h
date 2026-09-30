#pragma once
// 20260920 ZJH 会让路的 chip 标签（用户 09-20：「软件运行时中间会显示日志，软件退出按钮会离开出界面」）。
//
// 缺陷的机制：顶栏是**一行 QHBoxLayout**，二十来个控件排成一排，最后一个是「退出」。
// 中间那几个 chip 是普通 QLabel，而 QLabel 的 minimumSizeHint 宽度**就是整段文字的宽度**——
// 布局因此没法把它压窄，只能把右边的控件依次挤出可视区。运行时冒出来的两条正好都长度不可控：
//   · SPC 判异提示 `SPC：工位 · 检查项 规则名（件号 …）`（RunWindow.cpp 拼的，停 8 秒自动消失，
//     所以现象是间歇的——这正是用户看到的「运行时中间会显示日志」）；
//   · 相机告警 `setCameraLink(strAlarm, false)`，文案是**相机插件返回的原始字符串**，长度完全不可控。
// 结果是产线画面上唯一的退出出口（无标题栏 + 全屏，退出只剩顶栏那颗按钮）被顶到屏幕外面，点不到。
//
// 这个类把「宽度不够时谁让路」这件事定死：**chip 让路，按钮不让**。
// 做法是把 minimumSizeHint 的宽度压到一个省略号那么宽，于是布局可以把它一路压窄；
// 压窄之后在 resizeEvent 里按当前宽度重新省略，全文留在 tooltip 里。
// sizeHint 仍然是完整文字的宽度——空间够时它照旧完整显示，不会平白变短。
#include <QLabel>
#include <QString>

namespace quartz::ui {

class ElidedChip : public QLabel {
public:
    explicit ElidedChip(QWidget* pParent = nullptr);

    // 20260920 ZJH 设文字一律走这里，不要直接调 QLabel::setText——
    // 基类那个不会记住全文，一旦被省略过一次，原文就再也找不回来了（下次变宽只能显示省略后的残句）
    void setChipText(const QString& strText);
    QString chipText() const { return m_strFull; }

    // 20260929 ZJH 从哪头省略，缺省 Qt::ElideRight（截尾，顶栏 / 底栏 / 预览条等既有用法不变）。
    // 最要紧的信息在**句尾**时改 Qt::ElideLeft：工位格读数「底图 W×H · x 列 y 行 · 灰度 v」的灰度值在最后，
    // 截尾的话 3×3 窄格里连 460 px 宽都只剩「底图 642×480 · x 320 y …」，值全被截掉（离屏驱动程序实测）
    void setElideMode(Qt::TextElideMode mode);

    // 宽度可以一路压到一个省略号；高度照旧按基类来（行高不该被动）
    QSize minimumSizeHint() const override;
    // 20260925 ZJH **理想宽度按全文算**。头注一直这么承诺，却从没实现：QLabel::sizeHint 按**当前显示的**
    // （已被省略的）文字算，于是一个曾被压成「…」的 chip 从此只报「…」那么宽，布局再也不给它加宽——
    // 显示全文的机会永远不来。09-25 底栏提示换成本类之后撞上：一整句提示只剩一个「…」
    QSize sizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* pEvent) override;

private:
    void relayoutText();
    QString m_strFull;   // 全文。显示的是它按当前宽度省略之后的样子
    Qt::TextElideMode m_elideMode = Qt::ElideRight;   // 20260929 ZJH 从哪头省略（见 setElideMode）
};

}   // namespace quartz::ui
