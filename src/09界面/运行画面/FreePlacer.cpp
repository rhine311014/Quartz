// 20261019 ZJH Q14a：见 FreePlacer.h 头注
#include "FreePlacer.h"
#include "UiGeometry.h"   // 20261019 ZJH uiMapRect（设计矩形 → 中央区像素）

#include <QEvent>
#include <QWidget>

namespace quartz::ui {

// 20261019 ZJH 以中央区为父、装事件过滤器（见头文件）
FreePlacer::FreePlacer(QWidget* pHost) : QObject(pHost), m_pHost(pHost) {
    if (m_pHost) m_pHost->installEventFilter(this);   // 20261019 ZJH 收宿主的改尺寸事件
}

// 20261019 ZJH 按先后摆上（见头文件）
void FreePlacer::place(const QVector<Item>& vecItems, const QSize& szDesign) {
    m_vecItems = vecItems;   // 20261019 ZJH 记下这批（改尺寸时重算要用）
    m_szDesign = szDesign;   // 20261019 ZJH 记下工作区尺寸
    relayout();              // 20261019 ZJH 先按此刻的宿主尺寸摆好几何
    for (const Item& it : m_vecItems) {   // 20261019 ZJH 再按先后显示、提到最上——最后一个 raise 的在最上面（Z 顺序 = 先后，R2）
        if (!it.pWidget) continue;        // 20261019 ZJH 部件已没了：跳过
        it.pWidget->show();   // 20261019 ZJH 显示
        it.pWidget->raise();   // 20261019 ZJH 提到最上（按先后：最后一个在最上面）
    }
}

// 20261019 ZJH 不再管（见头文件）
void FreePlacer::clear() {
    m_vecItems.clear();   // 20261019 ZJH 不再管：之后宿主改尺寸也不碰它们（网格接手）
    m_szDesign = QSize();   // 20261019 ZJH 工作区尺寸也清掉
}

// 20261019 ZJH 宿主改尺寸 → 重算（见头文件）
bool FreePlacer::eventFilter(QObject* pObj, QEvent* pEvent) {
    if (pObj == m_pHost && pEvent->type() == QEvent::Resize && !m_vecItems.isEmpty()) relayout();   // 20261019 ZJH 宿主改尺寸：整批重算
    return QObject::eventFilter(pObj, pEvent);   // 20261019 ZJH 不吞事件（宿主自己的布局照常收）
}

// 20261019 ZJH 按宿主此刻的尺寸重设几何（见头文件）
void FreePlacer::relayout() {
    if (!m_pHost) return;   // 20261019 ZJH 宿主没了：无从算起
    const QSize szHost = m_pHost->size();   // 20261019 ZJH 中央区此刻的尺寸
    for (const Item& it : m_vecItems) {   // 20261019 ZJH 管着的每一个
        if (!it.pWidget) continue;   // 20261019 ZJH 部件已没了（实例 deleteLater 之后）：跳过
        it.pWidget->setGeometry(uiMapRect(it.rcDesign, m_szDesign, szHost));   // 20261019 ZJH 设计矩形按比例映射（相邻的边映射后仍相邻）
    }
}

}
