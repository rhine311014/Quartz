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
#include <QLabel>    // 20261104 ZJH S2：常用签前那句「常用」
#include <QLayout>   // 20261104 ZJH S2：常用签的换行排布（WrapLayout 派生自 QLayout）
#include <algorithm> // 20261104 ZJH S2：std::max
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>   // 20261103 ZJH S1b：标题条右侧「添加工具…」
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

namespace {

// 20261104 ZJH S2：常用签上的工具（设计 §4 P1 原文的顺序：图像源 / 轮廓匹配 / 卡尺 / 找圆 / 斑点 / 判定 / 发送结果；类型名逐个对过 ToolCatalog 的表）
const char* const kQuickToolTypes[] = {"ImageSource", "ShapeMatch", "Caliper", "FindCircle", "Blob", "Judge", "SendResult"};

// 20261104 ZJH S2：换行排布（照 Qt 示例 FlowLayout）——一行排不下就折到下一行。最小宽 = 最宽的一项（不撑工具库的最小宽），
// 理想尺寸也只报一项那么宽（不往网格要宽度）；高随宽变（heightForWidth），由外层竖排按此刻的宽度分高
class WrapLayout : public QLayout {
public:
    WrapLayout(QWidget* pParent, int nHSpacing, int nVSpacing) : QLayout(pParent), m_nHSpacing(nHSpacing), m_nVSpacing(nVSpacing) {}   // 20261104 ZJH 记下横竖间距
    ~WrapLayout() override {
        while (QLayoutItem* pItem = takeAt(0)) delete pItem;   // 20261104 ZJH 布局项归本布局（部件本身归父部件）
    }
    void addItem(QLayoutItem* pItem) override { m_lstItems.append(pItem); }   // 20261104 ZJH addWidget 最终走这里
    int count() const override { return static_cast<int>(m_lstItems.size()); }   // 20261104 ZJH 项数
    QLayoutItem* itemAt(int nIndex) const override { return m_lstItems.value(nIndex); }   // 20261104 ZJH 越界交空
    // 20261104 ZJH 摘下一项（越界交空）
    QLayoutItem* takeAt(int nIndex) override {
        return nIndex >= 0 && nIndex < m_lstItems.size() ? m_lstItems.takeAt(nIndex) : nullptr;
    }
    Qt::Orientations expandingDirections() const override { return {}; }   // 20261104 ZJH 不抢多余空间
    bool hasHeightForWidth() const override { return true; }                // 20261104 ZJH 高随宽变
    int heightForWidth(int nWidth) const override { return doLayout(QRect(0, 0, nWidth, 0), true); }   // 20261104 ZJH 按这个宽排一遍、只量不摆
    QSize sizeHint() const override { return minimumSize(); }               // 20261104 ZJH 理想也只要一项宽（宽度由网格列给，不往上要）
    // 20261104 ZJH 最小尺寸：最宽、最高的一项 + 边距
    QSize minimumSize() const override {
        QSize sz;                                                                  // 20261104 ZJH 累计
        for (const QLayoutItem* pItem : m_lstItems) sz = sz.expandedTo(pItem->minimumSize());   // 20261104 ZJH 取最大
        const QMargins m = contentsMargins();                                      // 20261104 ZJH 边距
        return sz + QSize(m.left() + m.right(), m.top() + m.bottom());            // 20261104 ZJH 交回
    }
    // 20261104 ZJH 摆：按给的矩形逐项排、排不下折行
    void setGeometry(const QRect& rc) override {
        QLayout::setGeometry(rc);   // 20261104 ZJH 基类记下矩形
        doLayout(rc, false);        // 20261104 ZJH 真摆
    }

private:
    // 20261104 ZJH 排一遍：bTestOnly 只量总高不摆；交回占的总高（含上下边距）
    int doLayout(const QRect& rc, bool bTestOnly) const {
        const QMargins m = contentsMargins();                                            // 20261104 ZJH 边距
        const QRect rcIn = rc.adjusted(m.left(), m.top(), -m.right(), -m.bottom());     // 20261104 ZJH 能摆的地方
        int nX = rcIn.x();         // 20261104 ZJH 下一项的左边
        int nY = rcIn.y();         // 20261104 ZJH 这一排的上边
        int nLineH = 0;            // 20261104 ZJH 这一排最高的一项
        for (QLayoutItem* pItem : m_lstItems) {   // 20261104 ZJH 逐项
            if (pItem->isEmpty()) continue;       // 20261104 ZJH 藏着的签不占位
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

    QList<QLayoutItem*> m_lstItems;   // 20261104 ZJH 各项（按加进来的顺序）
    int m_nHSpacing = 4;              // 20261104 ZJH 横向间距
    int m_nVSpacing = 4;              // 20261104 ZJH 竖向间距
};

}   // namespace

// 20260907 ZJH 真正的 QTreeWidget：只有这个子类需要重写 mimeData()/startDrag()，ToolBox 本体（QWidget）
// 把它当子部件持有。列宽/表头/图标尺寸等在 ToolBox 构造函数里统一设置，本类只管拖拽这一件事
class ToolBoxTree : public QTreeWidget {
public:
    explicit ToolBoxTree(QWidget* pParent = nullptr) : QTreeWidget(pParent) {}  // 20261031 ZJH 只转交父对象，其余设置由 ToolBox 构造时统一做
    std::function<void(QTreeWidgetItem*)> fnActivate;   // 20261011 ZJH Q2b-T4：回车 / 空格在工具项上 = 加进流程（ToolBox 装上）

protected:
    // 20261011 ZJH Q2b-T4（MERLIC：选中后按 Enter 或空格插到焦点工具下方）：回车 / 空格交给 ToolBox；其余键照旧（方向键走树）
    void keyPressEvent(QKeyEvent* pEvent) override {
        // 20261031 ZJH 回车、小键盘回车与空格都算「加进流程」
        const bool bActivateKey = pEvent->key() == Qt::Key_Return || pEvent->key() == Qt::Key_Enter || pEvent->key() == Qt::Key_Space;
        // 20261031 ZJH 当前项是工具项（类别项没有类型名）且宿主装了回调
        if (bActivateKey && currentItem() && !currentItem()->data(0, Qt::UserRole).toString().isEmpty() && fnActivate) {
            fnActivate(currentItem());  // 20261031 ZJH 交给 ToolBox 加进流程
            pEvent->accept();           // 20261031 ZJH 吃掉按键，树不再处理
            return;                     // 20261031 ZJH 不再交给基类
        }
        QTreeWidget::keyPressEvent(pEvent);  // 20261031 ZJH 其余按键照旧（方向键在树里移动）
    }

    // 20260907 ZJH 只对二级（工具）项生效：一级类别项从不 setData(0, Qt::UserRole, ...)，取到的是无效
    // QVariant，toString() 退化成空串——用这一点区分"这是类别项还是工具项"，不需要另外维护一个标志位
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& items) const override {
        if (items.isEmpty()) return nullptr;     // 20261031 ZJH 没有选中项：不产生拖拽数据
        const QString strType = items.first()->data(0, Qt::UserRole).toString();  // 20261031 ZJH 取第一项的类型名，类别项取到空串
        if (strType.isEmpty()) return nullptr;   // 类别项（一级）：没有类型名，不允许拖出去
        auto* pMimeData = new QMimeData();       // 20261031 ZJH 拖拽数据对象，挂到拖拽对象上之后由拖拽对象负责释放
        // 20260907 ZJH MIME 类型与负载编码跟 FlowCanvas::dropEvent 严格对称（那边用
        // QString::fromUtf8 解码），两边共享同一个常量字面量，不会因为拼错一个字符而"拖不进去且毫无提示"
        pMimeData->setData(QLatin1String(FlowCanvas::kMimeToolType), strType.toUtf8());
        return pMimeData;  // 20261031 ZJH 返回装好类型名的拖拽数据
    }

    // 20261031 ZJH 开始拖拽：固定按拷贝动作拖出当前选中的工具
    void startDrag(Qt::DropActions supportedActions) override {
        Q_UNUSED(supportedActions);   // 20260907 ZJH 简报明确 startDrag 固定用 Qt::CopyAction，不采纳调用方建议的动作集合
        const QList<QTreeWidgetItem*> items = selectedItems();  // 20261031 ZJH 当前选中的项
        if (items.isEmpty()) return;  // 20261031 ZJH 没选中就不拖
        QMimeData* pMimeData = mimeData(items);                 // 20261031 ZJH 按选中项生成拖拽数据
        if (!pMimeData) return;   // 当前选中的是类别项：mimeData() 已经判过，这次拖拽直接放弃
        auto* pDrag = new QDrag(this);  // 20261031 ZJH 拖拽对象，父对象是树
        pDrag->setMimeData(pMimeData);  // 20261031 ZJH 交出拖拽数据
        pDrag->exec(Qt::CopyAction);    // 20261031 ZJH 阻塞到松手为止，只允许拷贝
    }
};

// 20261031 ZJH 构造：标题条在上，下面是搜索框与工具树
ToolBox::ToolBox(QWidget* pParent) : QWidget(pParent) {
    // 20261028 ZJH P3-i（设计 §9，用户选原型 A「要标题条」）：顶上一条 28 px「工具库」标题条贴边，搜索框与树另起一层留 4 px 边
    auto* pOuter = new QVBoxLayout(this);   // 20261028 ZJH 外层：标题条 + 内容，不留边、不留缝
    pOuter->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 外层不留边（标题条贴边）
    pOuter->setSpacing(0);   // 20261028 ZJH 标题条与内容之间不留缝
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kBoxes), tr("工具库"), this);   // 20261028 ZJH 图标 + 「工具库」
    pOuter->addWidget(m_pHeader);   // 20261028 ZJH 标题条在最上
    // 20261103 ZJH S1b（设计 2026-11-03-quartz-field-layout-design §4 P1）：原编辑器顶栏「添加工具…」挪到这里（标题条右侧，同工位列表「加工位」的透明按钮）
    m_pBtnAddTool = new QPushButton(tr("添加工具…"), this);                     // 20261103 ZJH 按目的选工具
    m_pBtnAddTool->setObjectName(QStringLiteral("toolBoxAddTool"));              // 20261103 ZJH 用例按名字找
    m_pBtnAddTool->setIcon(themedIcon(QString::fromLatin1(icons::kAddBox)));     // 20261103 ZJH 同原顶栏那颗的图标
    m_pBtnAddTool->setToolTip(tr("按「想做什么」选工具（有没有 / 在哪里 / 多大…），不必知道算子叫什么名"));   // 20261103 ZJH 同原顶栏那颗的悬停
    m_pBtnAddTool->setProperty("ghost", true);                                   // 20261103 ZJH 标题条上用透明按钮（悬停才露底）
    m_pBtnAddTool->hide();                                                       // 20261103 ZJH 缺省藏（检测工位调机态才露）
    connect(m_pBtnAddTool, &QPushButton::clicked, this, &ToolBox::addToolClicked);   // 20261103 ZJH 只报点了（编辑器接到原来那条路）
    m_pHeader->addTrailing(m_pBtnAddTool);                                       // 20261103 ZJH 挂在标题条右侧
    // 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「工具库……顶上加一排常用」）：标题条下、搜索框上一排常用签（缺省藏）。
    // 直接挂在外层竖排里（不进内容层）：外层按宽度给它分高（换行几排就多高），内容层（搜索框 + 树）照常让出来
    m_pQuickStrip = new QWidget(this);                                           // 20261104 ZJH 签那一排
    m_pQuickStrip->setObjectName(QStringLiteral("toolBoxQuick"));                // 20261104 ZJH 用例按名字找
    auto* pWrap = new WrapLayout(m_pQuickStrip, uiTokens().nSpace1, uiTokens().nSpace1);   // 20261104 ZJH 换行排布：签与签横竖都隔 4
    pWrap->setContentsMargins(uiTokens().nSpace1, uiTokens().nSpace1, uiTokens().nSpace1, 0);   // 20261104 ZJH 左右上 4（与下面内容层的边对齐），下面贴着搜索框那层的 4
    m_pQuickStrip->hide();                                                       // 20261104 ZJH 缺省藏（检测工位调机态才露）
    pOuter->addWidget(m_pQuickStrip);                                            // 20261104 ZJH 标题条下面
    rebuildQuickTools();                                                         // 20261104 ZJH 按目录摆签
    auto* pLayout = new QVBoxLayout();      // 20261028 ZJH 内容层：搜索框 + 树
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：四周 4 px（刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace1);                           // 20261028 ZJH P3-i：搜索框与树之间 4 px（刻度令牌）
    pOuter->addLayout(pLayout, 1);   // 20261028 ZJH 内容层吃掉其余高度

    m_pSearch = new QLineEdit(this);  // 20261031 ZJH 搜索框
    m_pSearch->setPlaceholderText(tr("搜索工具…"));  // 20261031 ZJH 空时的灰色提示字
    pLayout->addWidget(m_pSearch);               // 20261031 ZJH 搜索框在内容层最上面
    connect(m_pSearch, &QLineEdit::textChanged, this, &ToolBox::applyFilter);  // 20261031 ZJH 每改一个字就重新过滤

    m_pTree = new ToolBoxTree(this);             // 20261031 ZJH 工具树
    m_pTree->setHeaderHidden(true);              // 20261031 ZJH 不要列标题
    m_pTree->setDragEnabled(true);               // 20261031 ZJH 允许从树里拖出工具项
    m_pTree->setDragDropMode(QAbstractItemView::DragOnly);   // 简报：只拖出，不接受拖入（本控件不是拖放目标）
    // 20261028 ZJH P3-z（设计 §2，原型 A）：图标只挂在类别行上（彩底方块 + 白色线性图标），18 逻辑像素（原型 .catico 18 px 色块压 12 px 图标；
    // 16 px 时图标只剩 11 px、线宽不到 1 px 发虚）；图标引擎按缩放比渲染、不发糊。原来是工具行上 12 px 的类别色点（同 RailBar 的既有约定：与 dotIcon() 画布尺寸一致）
    m_pTree->setIconSize(QSize(18, 18));   // 20261028 ZJH 类别色块 18 × 18 逻辑像素
    pLayout->addWidget(m_pTree, 1);        // 20261031 ZJH 树占满剩余高度
    // 20261011 ZJH Q2b-T4：双击 / 回车 / 空格工具项 = 加进流程（插到选中工具下方，由编辑器决定插哪）
    m_pTree->fnActivate = [this](QTreeWidgetItem* pItem) { activateItem(pItem); };
    connect(m_pTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem, int) { activateItem(pItem); });  // 20261031 ZJH 双击工具项也加进流程

    rebuildTree();  // 20261031 ZJH 按目录填树
}

// 20261031 ZJH 工具项被激活：发出类型名与显示名，类别项不响应
void ToolBox::activateItem(QTreeWidgetItem* pItem) {
    if (!pItem) return;  // 20261031 ZJH 空项不处理
    const QString strType = pItem->data(0, Qt::UserRole).toString();   // 20261011 ZJH 类别项没有类型名
    if (strType.isEmpty()) return;  // 20261031 ZJH 类别项：不发
    emit toolActivated(strType, ToolCatalog::info(strType).strDisplay);  // 20261011 ZJH 显示名从目录取（同拖放）
}

// 20261031 ZJH 按类型名找到工具项并激活它，找不到返回假
bool ToolBox::activateTool(const QString& strType) {
    // 20261011 ZJH 用例：找到这个工具项，走与双击同一条路
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* pCat = m_pTree->topLevelItem(i);  // 20261031 ZJH 第 i 个类别项
        // 20261031 ZJH 在这个类别下逐个工具项比类型名
        for (int k = 0; k < pCat->childCount(); ++k) {
            // 20261031 ZJH 类型名对上了
            if (pCat->child(k)->data(0, Qt::UserRole).toString() == strType) {
                activateItem(pCat->child(k));              // 20261031 ZJH 走与双击同一条路
                return true;  // 20261031 ZJH 找到并已激活
            }
        }
    }
    return false;   // 20261011 ZJH 树里没有（藏着或没登记）
}

// 20261031 ZJH 切换是否显示缺省隐藏的工具
void ToolBox::setHiddenTypesShown(bool bShown) {
    if (m_bShowHidden == bShown) return;   // 20260907 ZJH 值未变化：不必重建一遍树，避免无意义地丢弃当前展开/滚动状态
    m_bShowHidden = bShown;                // 20261031 ZJH 记下新值
    rebuildTree();  // 20261031 ZJH 按新值重建树
    rebuildQuickTools();   // 20261104 ZJH S2：常用签跟着（缺省隐藏的工具与树同一规则）
}

// 20261031 ZJH 按目录重建全部类别项与工具项，再套上当前搜索词
void ToolBox::rebuildTree() {
    m_pTree->clear();  // 20261031 ZJH 清掉旧树

    // 20260907 ZJH 类别项按 ToolCatalog::all() 遍历中"首次出现"的顺序创建：目前 all() 本身就是按类别连续
    // 分段返回的（ToolCatalog.cpp 类别表注释原文），但这里不假设这一点——线性查找同样能把同类别的工具正确
    // 归到同一个一级项下，即使以后目录表顺序改成交错也不会重复建出两个同名类别节点。数据量只有个位数
    // （ToolCategory 全部枚举值加起来 7 个），线性扫描足够快，不必为此建索引（同 ToolCatalog::info() 的既有取舍）
    QVector<QPair<ToolCategory, QTreeWidgetItem*>> vecCategoryItems;
    // 20261028 ZJH P3-z：原来这里先取令牌与缩放比给工具行画类别色点；图标改挂类别行、由图标引擎在画的那一刻取令牌与缩放比，不再预先取

    for (const ToolInfo& info : ToolCatalog::all()) {
        if (info.bHiddenByDefault && !m_bShowHidden) continue;   // Template 等缺省隐藏项

        QTreeWidgetItem* pCategoryItem = nullptr;                // 20261031 ZJH 这个工具所属的类别项，还没建就为空
        // 20261031 ZJH 在已建的类别项里线性查找
        for (const auto& pr : vecCategoryItems) {
            if (pr.first == info.category) { pCategoryItem = pr.second; break; }  // 20261031 ZJH 找到同类别的项就用它
        }
        // 20261031 ZJH 这个类别还没有项：新建一个
        if (!pCategoryItem) {
            pCategoryItem = new QTreeWidgetItem(m_pTree);  // 20261031 ZJH 新建类别项挂到树顶层
            pCategoryItem->setText(0, ToolCatalog::categoryName(info.category));  // 20261031 ZJH 类别项显示类别中文名
            pCategoryItem->setData(0, Qt::UserRole + 1, static_cast<int>(info.category));   // 20261103 ZJH S1b：记下类别（focusCategories 按它展开；不是 UserRole，拖拽判据不受影响）
            // 20261028 ZJH P3-z（设计 §2「工具库每个类别一个图标……类别色照旧」，原型 A 的类别色块）：类别行挂彩底方块图标——
            // 底色是类别色（画的那一刻按当前主题取，切深浅不用重建树）、上面压这个类别的白色线性图标
            const ToolCategory category = info.category;   // 20261028 ZJH 按值捕获给取色函数（info 是循环变量）
            // 20261031 ZJH 类别行挂彩底方块图标，底色在绘制时按当前主题取类别色
            pCategoryItem->setIcon(0, themedTileIcon(ToolCatalog::categoryIconName(category),
                                                     [category](const ThemeTokens& t) { return ToolCatalog::categoryColor(category, t); }));   // 20261028 ZJH 类别色
            // 20260907 ZJH 一级类别项不设 Qt::UserRole：ToolBoxTree::mimeData() 靠"这个角色有没有值"区分
            // 一级/二级项，类别项绝不能意外带上类型名字符串，否则会被误判成可拖拽的工具项
            vecCategoryItems.push_back({info.category, pCategoryItem});
        }

        auto* pToolItem = new QTreeWidgetItem(pCategoryItem);  // 20261031 ZJH 工具项挂在它的类别项下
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

// 20261031 ZJH 按搜索词过滤：不命中的工具项藏起，类别下全藏时类别也藏
void ToolBox::applyFilter(const QString& strText) {
    const QString strNeedle = strText.trimmed();  // 20261031 ZJH 去掉首尾空白的搜索词
    // 20260925 ZJH A8：**匹配交给 ToolCatalog::search**（中文名 / 类型名 / 别名 / 目的名四个来源，大小写不敏感，
    // 整句还会按别名反向包含再试一遍，有用例钉着）。原先这里只比树上显示的中文名：
    // 「直径」「NCC」「FindLine」这些现场叫法一个都搜不到，而目录里明明早就写好了别名
    QSet<QString> setHitTypes;
    // 20261031 ZJH 有搜索词才查目录，空串表示全部显示
    if (!strNeedle.isEmpty()) {
        for (const ToolInfo& ti : ToolCatalog::search(strNeedle)) setHitTypes.insert(ti.strType);  // 20261031 ZJH 收集全部命中的类型名
    }
    // 20261031 ZJH 逐个类别项处理
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {
        QTreeWidgetItem* pCategoryItem = m_pTree->topLevelItem(i);  // 20261031 ZJH 第 i 个类别项
        bool bAnyVisibleChild = false;  // 20261031 ZJH 这个类别下是否还有看得见的工具
        // 20261031 ZJH 逐个工具项判命中
        for (int j = 0; j < pCategoryItem->childCount(); ++j) {
            QTreeWidgetItem* pToolItem = pCategoryItem->child(j);   // 20261031 ZJH 第 j 个工具项
            // 20260925 ZJH 按类型名比（树项的 UserRole 就是它），不按显示文字——显示文字将来可能带后缀
            const bool bMatch = strNeedle.isEmpty() || setHitTypes.contains(pToolItem->data(0, Qt::UserRole).toString());
            pToolItem->setHidden(!bMatch);             // 20261031 ZJH 不命中就藏起
            bAnyVisibleChild = bAnyVisibleChild || bMatch;  // 20261031 ZJH 有一个命中，类别就要露出来
        }
        pCategoryItem->setHidden(!bAnyVisibleChild);   // 简报：类别项在全部子项隐藏时也隐藏
    }
}

}

namespace quartz::ui {

// 20261103 ZJH S1b：标题条「添加工具…」露不露
void ToolBox::setAddToolShown(bool bShown) {
    m_pBtnAddTool->setVisible(bShown);   // 20261103 ZJH 只动显隐
}

// 20261103 ZJH S1b：只展开这几类、别的收起，滚到第一类并选中它，搜索框拿焦点（搜索词先清掉：被过滤藏起的类别展开了也看不见）
void ToolBox::focusCategories(const QVector<ToolCategory>& vecCategories) {
    m_pSearch->clear();                       // 20261103 ZJH 清掉搜索词（textChanged 会把藏起的项都放出来）
    QTreeWidgetItem* pFirst = nullptr;        // 20261103 ZJH 第一个要展开的类别项
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {   // 20261103 ZJH 逐个类别项
        QTreeWidgetItem* pCat = m_pTree->topLevelItem(i);       // 20261103 ZJH 第 i 个
        const auto eCat = static_cast<ToolCategory>(pCat->data(0, Qt::UserRole + 1).toInt());   // 20261103 ZJH 它的类别
        const bool bOpen = vecCategories.contains(eCat);         // 20261103 ZJH 要不要展开
        pCat->setExpanded(bOpen);                                // 20261103 ZJH 展开 / 收起
        if (bOpen && !pFirst) pFirst = pCat;                     // 20261103 ZJH 记下第一个
    }
    if (pFirst) {                             // 20261103 ZJH 有要展开的
        m_pTree->setCurrentItem(pFirst);      // 20261103 ZJH 选中这一类（回车 / 方向键接着在它下面挑）
        m_pTree->scrollToItem(pFirst, QAbstractItemView::PositionAtTop);   // 20261103 ZJH 滚到顶上
    }
    m_pSearch->setFocus(Qt::OtherFocusReason);   // 20261103 ZJH 搜索框拿焦点（直接打字搜）
}

// 20261103 ZJH S1b：此刻展开着的类别名（树上的顺序；藏着的不算）
QStringList ToolBox::expandedCategories() const {
    QStringList lst;   // 20261103 ZJH 交回的名字
    for (int i = 0; i < m_pTree->topLevelItemCount(); ++i) {   // 20261103 ZJH 逐个类别项
        const QTreeWidgetItem* pCat = m_pTree->topLevelItem(i);   // 20261103 ZJH 第 i 个
        if (pCat->isExpanded() && !pCat->isHidden()) lst << pCat->text(0);   // 20261103 ZJH 展开着且看得见
    }
    return lst;   // 20261103 ZJH 交回
}

}

namespace quartz::ui {

// 20261104 ZJH S2：常用签那一排露不露（宿主说了算；一个签都摆不出来时也不露空条）
void ToolBox::setQuickToolsShown(bool bShown) {
    m_bQuickShown = bShown;                                       // 20261104 ZJH 记下宿主要不要
    m_pQuickStrip->setVisible(bShown && !m_vecQuick.isEmpty());   // 20261104 ZJH 要、且有签才露
}

bool ToolBox::quickToolsShown() const { return m_bQuickShown; }   // 20261104 ZJH 用例：宿主要不要

// 20261104 ZJH S2：签上的工具类型名（摆的顺序）
QStringList ToolBox::quickTools() const {
    QStringList lst;                                       // 20261104 ZJH 交回的类型名
    for (const auto& pr : m_vecQuick) lst << pr.first;     // 20261104 ZJH 逐个签
    return lst;                                            // 20261104 ZJH 交回
}

// 20261104 ZJH S2：某个工具的签（没有 = 空）
QPushButton* ToolBox::quickToolButton(const QString& strType) const {
    for (const auto& pr : m_vecQuick) {                    // 20261104 ZJH 逐个签找
        if (pr.first == strType) return pr.second;         // 20261104 ZJH 找到
    }
    return nullptr;                                        // 20261104 ZJH 没有
}

// 20261104 ZJH S2：按目录重摆常用签——「常用」一句 + 每个工具一个签（字取目录里的中文名，目录里没有 / 缺省隐藏的不摆）；
// 点一下走与双击树里那一项同一条路（activateTool → toolActivated → 编辑器插在选中工具后面）
void ToolBox::rebuildQuickTools() {
    QLayout* pWrap = m_pQuickStrip->layout();                        // 20261104 ZJH 换行排布
    while (QLayoutItem* pItem = pWrap->takeAt(0)) {                  // 20261104 ZJH 旧的逐项摘下
        if (QWidget* pOld = pItem->widget()) pOld->deleteLater();    // 20261104 ZJH 旧签 / 旧那句延后删（可能正在它自己的点击信号里：换显隐不会，防御）
        delete pItem;                                                // 20261104 ZJH 布局项本身
    }
    m_vecQuick.clear();                                              // 20261104 ZJH 清表
    const QFont fontChip = Theme::fontFor(Theme::instance().tokens(), FontRole::Caption);   // 20261104 ZJH 签用辅助字号（原型 12 px）
    auto* pLabel = new QLabel(tr("常用"), m_pQuickStrip);             // 20261104 ZJH 签前那一句（原型「常用 · 点一下插到…后面」，后半句进签的悬停）
    pLabel->setObjectName(QStringLiteral("toolBoxQuickLabel"));       // 20261104 ZJH 样式表给次要字色
    pLabel->setFont(fontChip);                                       // 20261104 ZJH 辅助字号
    pLabel->setMinimumHeight(QFontMetrics(fontChip).height() + 4);   // 20261104 ZJH 与签同高、竖直居中对齐（签 = 字高 + 上下内边距各 1 + 上下边各 1）
    pWrap->addWidget(pLabel);                                        // 20261104 ZJH 排在最前
    const QVector<ToolInfo> vecAll = ToolCatalog::all();             // 20261104 ZJH 目录（按界面语言译过）
    for (const char* szType : kQuickToolTypes) {                     // 20261104 ZJH 按设计的顺序
        const QString strType = QString::fromLatin1(szType);         // 20261104 ZJH 类型名
        const ToolInfo* pInfo = nullptr;                             // 20261104 ZJH 目录里那一条
        for (const ToolInfo& ti : vecAll) {                          // 20261104 ZJH 线性找（目录几十条）
            if (ti.strType == strType) { pInfo = &ti; break; }       // 20261104 ZJH 找到
        }
        if (!pInfo || (pInfo->bHiddenByDefault && !m_bShowHidden)) continue;   // 20261104 ZJH 目录里没有 / 缺省隐藏：不摆（与树同一规则）
        auto* pChip = new QPushButton(pInfo->strDisplay, m_pQuickStrip);        // 20261104 ZJH 签：目录里的中文名
        pChip->setObjectName(QStringLiteral("toolBoxQuickChip"));               // 20261104 ZJH 用例按名字找
        pChip->setProperty("chip", true);                                       // 20261104 ZJH 样式表 [chip="true"]：胶囊
        pChip->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));           // 20261104 ZJH 「＋」图标（原型「＋ 卡尺」）
        pChip->setIconSize(QSize(12, 12));                                      // 20261104 ZJH 小图标配小字
        pChip->setFont(fontChip);                                               // 20261104 ZJH 辅助字号
        pChip->setFocusPolicy(Qt::TabFocus);                                    // 20261104 ZJH 点了不抢走流程里的焦点（键盘 Tab 照样能到）
        // 20261104 ZJH 悬停：插到哪 + 这个工具干什么（目录里那句人话）
        pChip->setToolTip(pInfo->strHint.isEmpty()
                              ? tr("点一下插到选中工具后面（没选中插到最后），同双击工具库里的「%1」").arg(pInfo->strDisplay)
                              : tr("点一下插到选中工具后面（没选中插到最后），同双击工具库里的「%1」\n%2").arg(pInfo->strDisplay, pInfo->strHint));
        // 20261104 ZJH 点一下 = 双击树里那一项（同一条路）
        connect(pChip, &QPushButton::clicked, this, [this, strType] { activateTool(strType); });
        pWrap->addWidget(pChip);                                                // 20261104 ZJH 排进去
        m_vecQuick.push_back({strType, pChip});                                 // 20261104 ZJH 记下
    }
    m_pQuickStrip->setVisible(m_bQuickShown && !m_vecQuick.isEmpty());          // 20261104 ZJH 露不露照宿主的意思
}

}
