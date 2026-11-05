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
#include "Icons.h"   // 20261028 ZJH P3-c：chip 左侧的图标（IconTone）
#include <QLabel>
#include <QString>

namespace quartz::ui {

// 20261031 ZJH 宽度不够时自动省略文字的 chip，全文放在悬停提示里
class ElidedChip : public QLabel {
public:
    explicit ElidedChip(QWidget* pParent = nullptr);  // 20261031 ZJH 建 chip，父对象可空

    // 20260920 ZJH 设文字一律走这里，不要直接调 QLabel::setText——
    // 基类那个不会记住全文，一旦被省略过一次，原文就再也找不回来了（下次变宽只能显示省略后的残句）
    void setChipText(const QString& strText);
    QString chipText() const { return m_strFull; }  // 20261031 ZJH 完整文字（不是省略后显示的那段）

    // 20260929 ZJH 从哪头省略，缺省 Qt::ElideRight（截尾，顶栏 / 底栏 / 预览条等既有用法不变）。
    // 最要紧的信息在**句尾**时改 Qt::ElideLeft：工位格读数「底图 W×H · x 列 y 行 · 灰度 v」的灰度值在最后，
    // 截尾的话 3×3 窄格里连 460 px 宽都只剩「底图 642×480 · x 320 y …」，值全被截掉（离屏驱动程序实测）
    void setElideMode(Qt::TextElideMode mode);

    // 20261101 ZJH P1-4（用户 11-01：编辑器顶栏提示被截断，只看得到半句）：最多摆几行（缺省 1 = 原样单行省略）。
    // 2 = 一行放不下就折成两行（按词界折，中文按字；全文都在），两行还放不下才在第二行末尾省略；悬停照旧看全文。
    // 只在调用方的高度放得下两行时开（顶栏 44 px 放得下两行正文）
    void setMaxLines(int nLines);

    // 20261028 ZJH P3-c 视觉体系：文字左边挂一个图标（Lucide 名字 + 语气；名字空 = 不挂）。图标按当前主题取色、
    // 按屏幕缩放比画，切主题跟着变；省略时图标留着、只压文字。原来 chip 里拿 ⚠ ● 这类字符当图标（审核 V6）。
    // 图标位是 QLabel 的缩进（indent），不动内容边距（见 setChipIcon 的注释）
    void setChipIcon(const QString& strIconName, IconTone tone = IconTone::Dim);
    QString chipIconName() const { return m_strIconName; }   // 20261028 ZJH 当前左边图标名（用例读）

    // 20261028 ZJH P3-z（设计 §3「运行状态 chip ▾」、§2 不拿 ▾ 这类字当图标）：文字**右边**挂一个图标（如 chevron-down：点开有菜单）；名字空 = 不挂。
    // 紧跟在显示出来的文字后面（按左对齐算；不是左对齐时贴内容区右缘），宽度算进理想 / 最小宽度——省略时它留着、只压文字
    void setChipTrailingIcon(const QString& strIconName, IconTone tone = IconTone::Dim);
    QString chipTrailingIconName() const { return m_strTrailIconName; }   // 20261028 ZJH 当前右边图标名（用例读）

    // 宽度可以一路压到一个省略号；高度照旧按基类来（行高不该被动）
    QSize minimumSizeHint() const override;
    // 20260925 ZJH **理想宽度按全文算**。头注一直这么承诺，却从没实现：QLabel::sizeHint 按**当前显示的**
    // （已被省略的）文字算，于是一个曾被压成「…」的 chip 从此只报「…」那么宽，布局再也不给它加宽——
    // 显示全文的机会永远不来。09-25 底栏提示换成本类之后撞上：一整句提示只剩一个「…」
    QSize sizeHint() const override;

protected:
    void resizeEvent(QResizeEvent* pEvent) override;  // 20261031 ZJH 宽度变了按新宽度重新省略
    void paintEvent(QPaintEvent* pEvent) override;   // 20261028 ZJH P3-c：文字照基类画，再在左边距里画图标

private:
    void relayoutText();   // 20261031 ZJH 按当前可用宽度与省略方向重算显示的文字（悬停不在这里挂）
    int iconPad() const;   // 20261028 ZJH 图标占的左边距（没图标 0）
    int trailPad() const;  // 20261028 ZJH P3-z：右边图标占的宽度（含与文字之间的空；没图标 0）
    int textIndentPx() const;   // 20261028 ZJH P3-z1 评审重要 1：字的左缩进（同 QLabel 的算法；有左图标时 = iconPad）
    int chromeWidthPx() const;  // 20261028 ZJH P3-z1 评审重要 1：样式表边框 + 内边距 + margin 左右合计（字用不到的那一截）
    QString m_strFull;   // 全文。显示的是它按当前宽度省略之后的样子
    Qt::TextElideMode m_elideMode = Qt::ElideRight;   // 20260929 ZJH 从哪头省略（见 setElideMode）
    int m_nMaxLines = 1;                    // 20261101 ZJH P1-4：最多摆几行（见 setMaxLines）
    QString twoLineText(int nAvail) const;  // 20261101 ZJH P1-4：全文按 nAvail 宽折成至多两行（第二行放不下省略）
    QString m_strIconName;                  // 20261028 ZJH 图标名（空 = 没有图标）
    IconTone m_iconTone = IconTone::Dim;    // 20261028 ZJH 图标语气
    QString m_strTrailIconName;             // 20261028 ZJH P3-z：右边图标名（空 = 没有）
    IconTone m_trailTone = IconTone::Dim;   // 20261028 ZJH P3-z：右边图标语气
};

}   // namespace quartz::ui
