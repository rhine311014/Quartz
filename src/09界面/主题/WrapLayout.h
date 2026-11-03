#pragma once
// ============================================================================
// 20261104 ZJH P2b：换行排布（照 Qt 示例 FlowLayout）——一行排不下就折到下一行。
// 原是 ToolBox.cpp 里常用签用的内部类（S2），P2b 工具页的参数卡片行、图下读数也要它，挪到这里共用（行为一字不改）：
//   最小宽 = 最宽的一项（不撑所在列的最小宽）；理想尺寸也只报一项那么宽（不往网格要宽度）；
//   高随宽变（heightForWidth），由外层竖排按此刻的宽度分高。藏着的项不占位
// ============================================================================
#include <QLayout>
#include <QList>

namespace quartz::ui {

// 20261104 ZJH 换行排布：横竖间距构造时给
class WrapLayout : public QLayout {
public:
    WrapLayout(QWidget* pParent, int nHSpacing, int nVSpacing);   // 20261104 ZJH 挂在 pParent 上（可空：之后再 addLayout）；记下横竖间距
    ~WrapLayout() override;                                       // 20261104 ZJH 布局项归本布局（部件本身归父部件）

    void addItem(QLayoutItem* pItem) override;                    // 20261104 ZJH addWidget 最终走这里
    void insertWidget(int nIndex, QWidget* pWidget);              // 20261104 ZJH P2 评审第 5 条：插在第 nIndex 项（越界 = 接到末尾；卡片行单张换卡用）
    int count() const override;                                   // 20261104 ZJH 项数
    QLayoutItem* itemAt(int nIndex) const override;               // 20261104 ZJH 第 nIndex 项（越界交空）
    QLayoutItem* takeAt(int nIndex) override;                     // 20261104 ZJH 摘下第 nIndex 项（越界交空）
    Qt::Orientations expandingDirections() const override;        // 20261104 ZJH 不抢多余空间
    bool hasHeightForWidth() const override;                      // 20261104 ZJH 高随宽变
    int heightForWidth(int nWidth) const override;                // 20261104 ZJH 按这个宽排一遍、只量不摆
    QSize sizeHint() const override;                              // 20261104 ZJH 理想也只要一项宽（宽度由所在列给，不往上要）
    QSize minimumSize() const override;                           // 20261104 ZJH 最宽、最高的一项 + 边距
    void setGeometry(const QRect& rc) override;                   // 20261104 ZJH 按给的矩形逐项排、排不下折行

private:
    int doLayout(const QRect& rc, bool bTestOnly) const;          // 20261104 ZJH 排一遍：bTestOnly 只量总高不摆；交回占的总高（含上下边距）

    QList<QLayoutItem*> m_lstItems;   // 20261104 ZJH 各项（按加进来的顺序）
    int m_nHSpacing = 4;              // 20261104 ZJH 横向间距
    int m_nVSpacing = 4;              // 20261104 ZJH 竖向间距
};

}  // namespace quartz::ui
