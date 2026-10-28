#include "ToolBox.h"

#include "FlowCanvas.h"
#include "Theme.h"
#include "ToolCatalog.h"
#include "IconNames.h"       // 20261028 ZJH P3-i：标题条图标名
#include "Icons.h"           // 20261028 ZJH P3-z：类别行的彩底方块图标（themedTileIcon）
#include "ThemedWidgets.h"   // 20261028 ZJH P3-i：区块标题条
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌

#include <QAbstractItemView>
#include <QDrag>
#include <QLineEdit>
#include <QMimeData>
#include <QPair>
#include <QSet>   // 20260925 ZJH A8：搜索命中的类型名集合
#include <QSize>
#include <QTreeWidget>
#include <QTreeWidgetItem>
#include <QVBoxLayout>
#include <QVector>

#include <QKeyEvent>   // 20261011 ZJH Q2b-T4：回车 / 空格加工具
#include <functional>  // 20261011 ZJH Q2b-T4：ToolBoxTree::fnActivate

namespace quartz::ui {

// 20260907 ZJH 真正的 QTreeWidget：只有这个子类需要重写 mimeData()/startDrag()，ToolBox 本体（QWidget）
// 把它当子部件持有。列宽/表头/图标尺寸等在 ToolBox 构造函数里统一设置，本类只管拖拽这一件事
class ToolBoxTree : public QTreeWidget {
public:
    explicit ToolBoxTree(QWidget* pParent = nullptr) : QTreeWidget(pParent) {}
    std::function<void(QTreeWidgetItem*)> fnActivate;   // 20261011 ZJH Q2b-T4：回车 / 空格在工具项上 = 加进流程（ToolBox 装上）

protected:
    // 20261011 ZJH Q2b-T4（MERLIC：选中后按 Enter 或空格插到焦点工具下方）：回车 / 空格交给 ToolBox；其余键照旧（方向键走树）
    void keyPressEvent(QKeyEvent* pEvent) override {
        const bool bActivateKey = pEvent->key() == Qt::Key_Return || pEvent->key() == Qt::Key_Enter || pEvent->key() == Qt::Key_Space;
        if (bActivateKey && currentItem() && !currentItem()->data(0, Qt::UserRole).toString().isEmpty() && fnActivate) {
            fnActivate(currentItem());
            pEvent->accept();
            return;
        }
        QTreeWidget::keyPressEvent(pEvent);
    }

    // 20260907 ZJH 只对二级（工具）项生效：一级类别项从不 setData(0, Qt::UserRole, ...)，取到的是无效
    // QVariant，toString() 退化成空串——用这一点区分"这是类别项还是工具项"，不需要另外维护一个标志位
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override {
        if (items.isEmpty()) return nullptr;
        const QString strType = items.first()->data(0, Qt::UserRole).toString();
        if (strType.isEmpty()) return nullptr;   // 类别项（一级）：没有类型名，不允许拖出去
        auto* pMimeData = new QMimeData();
        // 20260907 ZJH MIME 类型与负载编码跟 FlowCanvas::dropEvent 严格对称（那边用
        // QString::fromUtf8 解码），两边共享同一个常量字面量，不会因为拼错一个字符而"拖不进去且毫无提示"
        pMimeData->setData(QLatin1String(FlowCanvas::kMimeToolType), strType.toUtf8());
        return pMimeData;
    }

    void startDrag(Qt::DropActions supportedActions) override {
        Q_UNUSED(supportedActions);   // 20260907 ZJH 简报明确 startDrag 固定用 Qt::CopyAction，不采纳调用方建议的动作集合
        const QList<QTreeWidgetItem*> items = selectedItems();
        if (items.isEmpty()) return;
        QMimeData* pMimeData = mimeData(items);
        if (!pMimeData) return;   // 当前选中的是类别项：mimeData() 已经判过，这次拖拽直接放弃
        auto* pDrag = new QDrag(this);
        pDrag->setMimeData(pMimeData);
        pDrag->exec(Qt::CopyAction);
    }
};

ToolBox::ToolBox(QWidget* pParent) : QWidget(pParent) {
    // 20261028 ZJH P3-i（设计 §9，用户选原型 A「要标题条」）：顶上一条 28 px「工具库」标题条贴边，搜索框与树另起一层留 4 px 边
    auto* pOuter = new QVBoxLayout(this);   // 20261028 ZJH 外层：标题条 + 内容，不留边、不留缝
    pOuter->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 外层不留边（标题条贴边）
    pOuter->setSpacing(0);   // 20261028 ZJH 标题条与内容之间不留缝
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kBoxes), tr("工具库"), this);   // 20261028 ZJH 图标 + 「工具库」
    pOuter->addWidget(m_pHeader);   // 20261028 ZJH 标题条在最上
    auto* pLayout = new QVBoxLayout();      // 20261028 ZJH 内容层：搜索框 + 树
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：四周 4 px（刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace1);                           // 20261028 ZJH P3-i：搜索框与树之间 4 px（刻度令牌）
    pOuter->addLayout(pLayout, 1);   // 20261028 ZJH 内容层吃掉其余高度

    m_pSearch = new QLineEdit(this);
    m_pSearch->setPlaceholderText(tr("搜索工具…"));
    pLayout->addWidget(m_pSearch);
    connect(m_pSearch, &QLineEdit::textChanged, this, &ToolBox::applyFilter);

    m_pTree = new ToolBoxTree(this);
    m_pTree->setHeaderHidden(true);
    m_pTree->setDragEnabled(true);
    m_pTree->setDragDropMode(QAbstractItemView::DragOnly);   // 简报：只拖出，不接受拖入（本控件不是拖放目标）
    // 20261028 ZJH P3-z（设计 §2，原型 A）：图标只挂在类别行上（彩底方块 + 白色线性图标），18 逻辑像素（原型 .catico 18 px 色块压 12 px 图标；
    // 16 px 时图标只剩 11 px、线宽不到 1 px 发虚）；图标引擎按缩放比渲染、不发糊。原来是工具行上 12 px 的类别色点（同 RailBar 的既有约定：与 dotIcon() 画布尺寸一致）
    m_pTree->setIconSize(QSize(18, 18));   // 20261028 ZJH 类别色块 18 × 18 逻辑像素
    pLayout->addWidget(m_pTree, 1);
    // 20261011 ZJH Q2b-T4：双击 / 回车 / 空格工具项 = 加进流程（插到选中工具下方，由编辑器决定插哪）
    m_pTree->fnActivate = [this](QTreeWidgetItem* pItem) { activateItem(pItem); };
    connect(m_pTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem, int) { activateItem(pItem); });

    rebuildTree();
}

void ToolBox::activateItem(QTreeWidgetItem* pItem) {
    if (!pItem) return;
    const QString strType = pItem->data(0, Qt::UserRole).toString();   // 20261011 ZJH 类别项没有类型名
    if (strType.isEmpty()) return;
    emit toolActivated(strType, ToolCatalog::info(strType).strDisplay);  // 20261011 ZJH 显示名从目录取（同拖放）
}

bool ToolBox::activateTool(const QString& strType) {
    // 20261011 ZJH 用例：找到这个工具项，走与双击同一条路
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* pCat = m_pTree->topLevelItem(i);
        for (int k = 0; k < pCat->childCount(); ++k) {
            if (pCat->child(k)->data(0, Qt::UserRole).toString() == strType) {
                activateItem(pCat->child(k));
                return true;
            }
        }
    }
    return false;   // 20261011 ZJH 树里没有（藏着或没登记）
}

void ToolBox::setHiddenTypesShown(bool bShown) {
    if (m_bShowHidden == bShown) return;   // 20260907 ZJH 值未变化：不必重建一遍树，避免无意义地丢弃当前展开/滚动状态
    m_bShowHidden = bShown;
    rebuildTree();
}

void ToolBox::rebuildTree() {
    m_pTree->clear();

    // 20260907 ZJH 类别项按 ToolCatalog::all() 遍历中"首次出现"的顺序创建：目前 all() 本身就是按类别连续
    // 分段返回的（ToolCatalog.cpp 类别表注释原文），但这里不假设这一点——线性查找同样能把同类别的工具正确
    // 归到同一个一级项下，即使以后目录表顺序改成交错也不会重复建出两个同名类别节点。数据量只有个位数
    // （ToolCategory 全部枚举值加起来 7 个），线性扫描足够快，不必为此建索引（同 ToolCatalog::info() 的既有取舍）
    QVector<QPair<ToolCategory, QTreeWidgetItem*>> vecCategoryItems;
    // 20261028 ZJH P3-z：原来这里先取令牌与缩放比给工具行画类别色点；图标改挂类别行、由图标引擎在画的那一刻取令牌与缩放比，不再预先取

    for (const ToolInfo& info : ToolCatalog::all()) {
        if (info.bHiddenByDefault && !m_bShowHidden) continue;   // Template 等缺省隐藏项

        QTreeWidgetItem* pCategoryItem = nullptr;
        for (const auto& pr : vecCategoryItems) {
            if (pr.first == info.category) { pCategoryItem = pr.second; break; }
        }
        if (!pCategoryItem) {
            pCategoryItem = new QTreeWidgetItem(m_pTree);
            pCategoryItem->setText(0, ToolCatalog::categoryName(info.category));
            // 20261028 ZJH P3-z（设计 §2「工具库每个类别一个图标……类别色照旧」，原型 A 的类别色块）：类别行挂彩底方块图标——
            // 底色是类别色（画的那一刻按当前主题取，切深浅不用重建树）、上面压这个类别的白色线性图标
            const ToolCategory category = info.category;   // 20261028 ZJH 按值捕获给取色函数（info 是循环变量）
            pCategoryItem->setIcon(0, themedTileIcon(ToolCatalog::categoryIconName(category),
                                                     [category](const ThemeTokens& t) { return ToolCatalog::categoryColor(category, t); }));   // 20261028 ZJH 类别色
            // 20260907 ZJH 一级类别项不设 Qt::UserRole：ToolBoxTree::mimeData() 靠"这个角色有没有值"区分
            // 一级/二级项，类别项绝不能意外带上类型名字符串，否则会被误判成可拖拽的工具项
            vecCategoryItems.push_back({info.category, pCategoryItem});
        }

        auto* pToolItem = new QTreeWidgetItem(pCategoryItem);
        // 20261028 ZJH P3-z：工具行不再挂类别色点（原型 A：类别色只在类别行的色块上，工具行只有名字），原来是 dotIcon(类别色, 缩放比)
        pToolItem->setText(0, info.strDisplay);
        // 20260918 ZJH P2（用户 09-18 对照 XXVision，它的算子卡片悬停就有一句功能简述）：把 ToolCatalog 里
        // 早就写好的 strHint 挂成 tooltip。此前这句话只在「按目的选工具」那个向导里用得到，工具箱自己
        // 一个字都不显示——新人从一列中文名里看不出「划痕」和「轮廓缺陷」该用哪个
        pToolItem->setToolTip(0, info.strHint.isEmpty()
                                     ? info.strDisplay
                                     : info.strDisplay + QChar(u'\n') + info.strHint);
        pToolItem->setData(0, Qt::UserRole, info.strType);   // 拖拽负载 + applyFilter 之外，也供以后双击/右键菜单等复用
    }

    m_pTree->expandAll();               // 一级类别缺省展开：可折叠是给用户收起用的，不是缺省收起
    applyFilter(m_pSearch->text());     // 20260907 ZJH 重建后按当前搜索词重新应用一次隐藏，避免"切换模板显隐"清空了搜索过滤态
}

void ToolBox::applyFilter(const QString& strText) {
    const QString strNeedle = strText.trimmed();
    // 20260925 ZJH A8：**匹配交给 ToolCatalog::search**（中文名 / 类型名 / 别名 / 目的名四个来源，大小写不敏感，
    // 整句还会按别名反向包含再试一遍，有用例钉着）。原先这里只比树上显示的中文名：
    // 「直径」「NCC」「FindLine」这些现场叫法一个都搜不到，而目录里明明早就写好了别名
    QSet<QString> setHitTypes;
    if (!strNeedle.isEmpty()) {
        for (const ToolInfo& ti : ToolCatalog::search(strNeedle)) setHitTypes.insert(ti.strType);
    }
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* pCategoryItem = m_pTree->topLevelItem(i);
        bool bAnyVisibleChild = false;
        for (int j = 0; j < pCategoryItem->childCount(); ++j) {
            QTreeWidgetItem* pToolItem = pCategoryItem->child(j);
            // 20260925 ZJH 按类型名比（树项的 UserRole 就是它），不按显示文字——显示文字将来可能带后缀
            const bool bMatch = strNeedle.isEmpty() || setHitTypes.contains(pToolItem->data(0, Qt::UserRole).toString());
            pToolItem->setHidden(!bMatch);
            bAnyVisibleChild = bAnyVisibleChild || bMatch;
        }
        pCategoryItem->setHidden(!bAnyVisibleChild);   // 简报：类别项在全部子项隐藏时也隐藏
    }
}

}
