// 20261104 ZJH P2b：换行排布（见头文件；原 ToolBox.cpp 内部类原样挪来）
#include "WrapLayout.h"

#include <QWidget>
#include <algorithm>   // 20261104 ZJH std::max

namespace quartz::ui {

// 20261104 ZJH 构造：挂上父部件、记下横竖间距
WrapLayout::WrapLayout(QWidget* pParent, int nHSpacing, int nVSpacing) : QLayout(pParent), m_nHSpacing(nHSpacing), m_nVSpacing(nVSpacing) {}

// 20261104 ZJH 析构：布局项归本布局（部件本身归父部件，不在这里删）
WrapLayout::~WrapLayout() {
    while (QLayoutItem* pItem = takeAt(0)) delete pItem;   // 20261104 ZJH 逐项摘下删掉
}

void WrapLayout::addItem(QLayoutItem* pItem) { m_lstItems.append(pItem); }                    // 20261104 ZJH 接到末尾

// 20261104 ZJH P2 评审第 5 条：插一个部件到第 nIndex 项（同 QBoxLayout::insertWidget：先认作本布局的子部件、再包成布局项插进去、作废缓存）
void WrapLayout::insertWidget(int nIndex, QWidget* pWidget) {
    if (!pWidget) return;                                                            // 20261104 ZJH 没给：不动
    addChildWidget(pWidget);                                                         // 20261104 ZJH 换父到本布局的部件下（已经是的不动）
    const qsizetype nAt = (nIndex < 0 || nIndex > m_lstItems.size()) ? m_lstItems.size() : nIndex;   // 20261104 ZJH 越界接到末尾
    m_lstItems.insert(nAt, new QWidgetItem(pWidget));                                // 20261104 ZJH 包成布局项插进去
    invalidate();                                                                    // 20261104 ZJH 缓存作废、重排
}
int WrapLayout::count() const { return static_cast<int>(m_lstItems.size()); }                  // 20261104 ZJH 项数
QLayoutItem* WrapLayout::itemAt(int nIndex) const { return m_lstItems.value(nIndex); }         // 20261104 ZJH 越界交空

// 20261104 ZJH 摘下一项（越界交空）
QLayoutItem* WrapLayout::takeAt(int nIndex) {
    return nIndex >= 0 && nIndex < m_lstItems.size() ? m_lstItems.takeAt(nIndex) : nullptr;   // 20261104 ZJH 在范围里才摘
}

Qt::Orientations WrapLayout::expandingDirections() const { return {}; }                        // 20261104 ZJH 不抢多余空间
bool WrapLayout::hasHeightForWidth() const { return true; }                                    // 20261104 ZJH 高随宽变
int WrapLayout::heightForWidth(int nWidth) const { return doLayout(QRect(0, 0, nWidth, 0), true); }   // 20261104 ZJH 按这个宽排一遍、只量不摆
QSize WrapLayout::sizeHint() const { return minimumSize(); }                                   // 20261104 ZJH 理想也只要一项宽

// 20261104 ZJH 最小尺寸：最宽、最高的一项 + 边距
QSize WrapLayout::minimumSize() const {
    QSize sz;                                                                                  // 20261104 ZJH 累计
    for (const QLayoutItem* pItem : m_lstItems) sz = sz.expandedTo(pItem->minimumSize());      // 20261104 ZJH 取最大
    const QMargins m = contentsMargins();                                                      // 20261104 ZJH 边距
    return sz + QSize(m.left() + m.right(), m.top() + m.bottom());                            // 20261104 ZJH 交回
}

// 20261104 ZJH 摆：按给的矩形逐项排、排不下折行
void WrapLayout::setGeometry(const QRect& rc) {
    QLayout::setGeometry(rc);   // 20261104 ZJH 基类记下矩形
    doLayout(rc, false);        // 20261104 ZJH 真摆
}

// 20261104 ZJH 排一遍：bTestOnly 只量总高不摆；交回占的总高（含上下边距）
int WrapLayout::doLayout(const QRect& rc, bool bTestOnly) const {
    const QMargins m = contentsMargins();                                            // 20261104 ZJH 边距
    const QRect rcIn = rc.adjusted(m.left(), m.top(), -m.right(), -m.bottom());     // 20261104 ZJH 能摆的地方
    int nX = rcIn.x();         // 20261104 ZJH 下一项的左边
    int nY = rcIn.y();         // 20261104 ZJH 这一排的上边
    int nLineH = 0;            // 20261104 ZJH 这一排最高的一项
    for (QLayoutItem* pItem : m_lstItems) {   // 20261104 ZJH 逐项
        if (pItem->isEmpty()) continue;       // 20261104 ZJH 藏着的项不占位
        const QSize sz = pItem->sizeHint();   // 20261104 ZJH 这一项要多大
        // 20261104 ZJH 这一排已经有东西且放不下：折到下一排
        if (nLineH > 0 && nX + sz.width() > rcIn.right() + 1) {
            nX = rcIn.x();                    // 20261104 ZJH 回到左边
            nY += nLineH + m_nVSpacing;       // 20261104 ZJH 下一排
            nLineH = 0;                       // 20261104 ZJH 新的一排还没东西
        }
        if (!bTestOnly) pItem->setGeometry(QRect(QPoint(nX, nY), sz));   // 20261104 ZJH 真摆
        nX += sz.width() + m_nHSpacing;                                  // 20261104 ZJH 往右挪
        nLineH = std::max(nLineH, sz.height());                          // 20261104 ZJH 这一排的高
    }
    return nY + nLineH - rc.y() + m.bottom();   // 20261104 ZJH 总高
}

}  // namespace quartz::ui
