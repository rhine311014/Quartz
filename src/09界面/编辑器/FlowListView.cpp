// 20260914 ZJH M1-T7c：向导视图（见 FlowListView.h 头注）。只摆与转发；行内容在 FlowListRows
#include "FlowListView.h"
#include "DotIcon.h"      // 20261028 ZJH P3-z：类别色点改用共用的按缩放比建图的 dotIcon（审核 V15）
#include "RunSummary.h"   // 20260925 ZJH A6：档位→颜色（resultToneColor）
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌
#include "ToolCatalog.h"
#include "EditorKeys.h"   // 20260925 ZJH A4：菜单右侧标的按键

#include <QContextMenuEvent>
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPixmap>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kColIndex = 0, kColName = 1, kColResult = 2, kColTime = 3;  // 20261031 ZJH 四列的列号：序号、节点名、结果、耗时

// 20260914 ZJH 类别色点：10×10 圆，颜色按工具类别取主题令牌（与工具箱、卡片标题同一套色）
// 20261028 ZJH P3-z（设计 §2，审核 V15 高分屏糊图）：原来自己画 12×12 的 1 倍位图，150% 屏上被放大发糊——改用共用的 dotIcon
// （同一个 12 逻辑像素圆点，按表格所在屏幕的缩放比 dDpr 建位图并记下缩放比）
QIcon categoryDot(const QString& strType, qreal dDpr) {
    const QColor color = ToolCatalog::categoryColor(ToolCatalog::info(strType).category, Theme::instance().tokens());   // 20261028 ZJH 类别色
    return dotIcon(color, dDpr);   // 20261028 ZJH 按缩放比建的圆点（有缓存）
}
}   // namespace

// 20261031 ZJH 构造：标题、表格、空状态、底部提示行自上而下排一列
FlowListView::FlowListView(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 竖排布局，本部件自己当容器
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 贴边，外围留白由宿主给
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：标题、表、提示之间 4 px（原 2，取刻度令牌）
    auto* pTitle = new QLabel(tr("流程"), this);  // 20261031 ZJH 栏标题
    pTitle->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：左右 8、上 4（原 6 / 4，取刻度令牌）
    pLayout->addWidget(pTitle);                 // 20261031 ZJH 标题放最上面

    m_pTable = new QTableWidget(0, 4, this);    // 20261031 ZJH 0 行 4 列，行在 setRows 里按流程现建
    // 20260928 ZJH ⑤b R1：首列表头「#」改「序」——「#3」专指逐个检测的第几个，执行顺序另用一个字
    m_pTable->setHorizontalHeaderLabels({tr("序"), tr("节点"), tr("结果"), tr("耗时")});
    m_pTable->verticalHeader()->setVisible(false);  // 20261031 ZJH 不要左侧行号头，序号已单独成列
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261031 ZJH 点一格选中整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);  // 20261031 ZJH 一次只选一个节点，与画布选中对应
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);    // 20261031 ZJH 只读表，改名走右键菜单
    m_pTable->setShowGrid(false);  // 20261031 ZJH 不画格线，看着像清单
    m_pTable->horizontalHeader()->setSectionResizeMode(kColIndex, QHeaderView::ResizeToContents);  // 20261031 ZJH 序号列按内容收窄
    m_pTable->horizontalHeader()->setSectionResizeMode(kColName, QHeaderView::Stretch);            // 20261031 ZJH 节点名列吃掉剩余宽度
    m_pTable->horizontalHeader()->setSectionResizeMode(kColResult, QHeaderView::ResizeToContents);  // 20261031 ZJH 结果列按内容定宽
    m_pTable->horizontalHeader()->setSectionResizeMode(kColTime, QHeaderView::ResizeToContents);    // 20261031 ZJH 耗时列按内容定宽
    m_pTable->horizontalHeader()->setHighlightSections(false);  // 20261031 ZJH 选中行时表头不跟着加粗
    // 20261031 ZJH 悬停说明：列表的点击、双击与右键各做什么
    m_pTable->setToolTip(tr("按执行顺序列出流程里的节点；点一行 = 画布上选中它；双击 = 只运行本节点；"
                                        "右键：只运行本节点 / 运行到此 / 停用启用 / 上移下移 / 重命名 / 删除"));
    pLayout->addWidget(m_pTable, 1);   // 20261031 ZJH 表格占满中间的伸缩空间
    // 20261028 ZJH P3-g（审核 V12）：流程里一个节点都没有时，表格换成空状态（原来空表 + 底部一行字）
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本部件所有）
    m_pEmpty->setContent(QString::fromLatin1(icons::kListTree), tr("还没有节点"), tr("从上面的工具箱拖一个进画布"));   // 20261028 ZJH 图标 + 标题 + 下一步
    m_pEmpty->hide();                    // 20261028 ZJH applyFooter 按有没有行换
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    m_pHint = new QLabel(this);        // 20261031 ZJH 底部提示行，文字由 applyFooter 填
    m_pHint->setContentsMargins(uiTokens().nSpace2, 0, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261028 ZJH P3-i：左右 8、下 4（原 6 / 4，取刻度令牌）
    m_pHint->setWordWrap(true);        // 20261031 ZJH 合计文字长时换行而不撑宽
    pLayout->addWidget(m_pHint);       // 20261031 ZJH 摆在最底下

    // 20260914 ZJH 选中变化 → 发节点名（setCurrentNode 期间不发：那是画布来的同步，回发就是互相触发）
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, [this] {
        if (m_bSettingCurrent) return;  // 20261031 ZJH 画布同步过来的选中不回发，免得两边来回触发
        emit nodeSelected(currentNode());  // 20261031 ZJH 把当前选中的节点名告诉宿主，空串表示取消选中
    });
    // 20261031 ZJH 双击一行：只运行这个节点
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        const QString strNode = nodeAtRow(nRow);  // 20261031 ZJH 双击的那行对应的节点名
        // 20260918 ZJH 用户 09-18「单个节点运行」：双击跟着卡片的运行键一起改语义，两处手感一致
        if (!strNode.isEmpty()) emit runOnlyNodeRequested(strNode);
    });
    connect(&Theme::instance(), &Theme::changed, this, &FlowListView::repaintTheme);  // 20261031 ZJH 主题换了整表重摆，色点与结果色跟着换
    setRows({});  // 20261031 ZJH 起始空表：此时显示空状态
}

// 20261031 ZJH 全量刷新行表：重建全部单元格并按名字找回原来的选中
void FlowListView::setRows(const QVector<FlowListRow>& vecRows) {
    const QString strKeep = currentNode();   // 保住选中：按名字找回来
    m_vecRows = vecRows;                     // 20261031 ZJH 记下行表，行号换节点名靠它
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    {
        const QSignalBlocker blocker(m_pTable);         // 20261031 ZJH 重建期间挡住表格信号，不让选中变化往外发
        m_pTable->setRowCount(static_cast<int>(vecRows.size()));  // 20261031 ZJH 行数与行表对齐，多的删、少的补
        // 20261031 ZJH 逐行建四个单元格
        for (int i = 0; i < vecRows.size(); ++i) {
            const FlowListRow& r = vecRows[i];                    // 20261031 ZJH 这一行的数据
            auto* pIdx = new QTableWidgetItem(QString::number(r.nIndex));  // 20261031 ZJH 序号格
            pIdx->setTextAlignment(Qt::AlignCenter);                       // 20261031 ZJH 序号居中
            auto* pName = new QTableWidgetItem(categoryDot(r.strType, m_pTable->devicePixelRatioF()), r.strName);   // 20261028 ZJH P3-z：按表格所在屏幕的缩放比建圆点
            pName->setToolTip(QStringLiteral("%1 · %2").arg(ToolCatalog::info(r.strType).strDisplay, r.strType));   // 20261031 ZJH 悬停显示工具显示名与类型代码
            auto* pResult = new QTableWidgetItem(flowRowResultText(r));    // 20261031 ZJH 结果格：状态词
            pResult->setTextAlignment(Qt::AlignCenter);                    // 20261031 ZJH 结果居中
            // 20260914 ZJH 结果着色：OK 绿 / NG 与错误红 / 没结果次要色——与运行画面的判定表同一套语义色
            // 20260925 ZJH P1 复查 R5：档位由纯函数 flowRowResultTone 定（有用例），这里只管档位→颜色。
            // 原先「不是 OK 就红」把「未重跑」「已停止」也染红了，真 NG 那一行淹在里面
            pResult->setForeground(resultToneColor(flowRowResultTone(r), t));   // 20260925 ZJH A6：档位→颜色收进 RunSummary，三处共用
            if (!r.strError.isEmpty()) pResult->setToolTip(r.strError);         // 20261031 ZJH 有错误说明的放进悬停提示
            auto* pTime = new QTableWidgetItem(flowRowTimeText(r));             // 20261031 ZJH 耗时格
            pTime->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);         // 20261031 ZJH 耗时右对齐，小数点对得齐
            if (!r.bHasResult) pTime->setForeground(t.colorTextDim);            // 20261031 ZJH 没跑到的耗时写破折号，用次要色
            // 20260925 ZJH A4：**停用的行整行置灰**。原先停用节点在清单里与启用的一模一样，
            // 只有画布上卡片变灰——用户在清单里一眼看不出"这一行其实不参与"
            if (!r.bEnabled) {
                for (QTableWidgetItem* pCell : {pIdx, pName, pResult, pTime}) pCell->setForeground(t.colorTextDim);  // 20261031 ZJH 四格一起压成次要色
                pName->setText(r.strName + tr("（已停用）"));  // 20261031 ZJH 名字后面标出已停用
            }
            m_pTable->setItem(i, kColIndex, pIdx);        // 20261031 ZJH 交给表格，表格接管单元格的释放
            m_pTable->setItem(i, kColName, pName);        // 20261031 ZJH 节点名格
            m_pTable->setItem(i, kColResult, pResult);    // 20261031 ZJH 结果格
            m_pTable->setItem(i, kColTime, pTime);        // 20261031 ZJH 耗时格
        }
    }
    applyFooter();   // 20260925 ZJH A6：底部那一行（流程为空时是「还没有节点…」，否则是本地试跑合计）
    setCurrentNode(strKeep);  // 20261031 ZJH 按刷新前记下的名字找回选中，找不到就清空
}

// 20261031 ZJH 画布选中变化后同步高亮对应行，不回发 nodeSelected
void FlowListView::setCurrentNode(const QString& strNode) {
    m_bSettingCurrent = true;  // 20261031 ZJH 置标志：这期间的选中变化是同步来的
    const QSignalBlocker blocker(m_pTable);  // 20261031 ZJH 挡住表格信号，双保险
    m_pTable->clearSelection();              // 20261031 ZJH 先清掉旧选中，名字为空或找不到时就停在这里
    // 20261031 ZJH 按名字找到那一行选中
    for (int i = 0; i < m_vecRows.size(); ++i) {
        if (m_vecRows[i].strName == strNode) { m_pTable->selectRow(i); break; }  // 20261031 ZJH 找到就选中整行并停止查找
    }
    m_bSettingCurrent = false;  // 20261031 ZJH 同步完成，恢复正常转发
}

// 20261031 ZJH 读当前选中行对应的节点名
QString FlowListView::currentNode() const {
    const QList<QTableWidgetItem*> lstSel = m_pTable->selectedItems();  // 20261031 ZJH 整行选中，取到的是这一行的几个单元格
    if (lstSel.isEmpty()) return QString();  // 20261031 ZJH 没有选中返回空串
    return nodeAtRow(lstSel.first()->row());  // 20261031 ZJH 任取一格的行号换节点名
}

// 20261031 ZJH 行号换节点名，越界返回空串
QString FlowListView::nodeAtRow(int nRow) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return QString();  // 20261031 ZJH 越界：可能是表格还没跟上行表
    return m_vecRows[nRow].strName;  // 20261031 ZJH 返回这一行的节点名
}

// 20261031 ZJH 在表格行上右键：先选中这一行，再弹与画布右键同一组动作
void FlowListView::contextMenuEvent(QContextMenuEvent* pEvent) {
    const QTableWidgetItem* pItem = m_pTable->itemAt(m_pTable->viewport()->mapFrom(this, pEvent->pos()));  // 20261031 ZJH 把事件坐标换到表格视口里找单元格
    if (!pItem) { pEvent->ignore(); return; }  // 20261031 ZJH 不在任何行上：不弹菜单，交给父部件
    const QString strNode = nodeAtRow(pItem->row());  // 20261031 ZJH 右键所在行的节点名
    if (strNode.isEmpty()) { pEvent->ignore(); return; }  // 20261031 ZJH 行号与行表对不上时同样不弹
    setCurrentNode(strNode);      // 20261031 ZJH 右键那行先在列表里高亮
    emit nodeSelected(strNode);   // 右键的那行也算选中：画布跟着高亮，用户看得到自己在对哪张卡片操作
    QMenu menu(this);             // 20261031 ZJH 栈上菜单，exec 返回后即释放
    // 20260925 ZJH A4：与画布右键同一组动作、同一套按键标注（按键从 EditorKeys.h 取，与真正生效的那份是同一个）。
    // 原先这里只有「运行到此」，没有「只运行本节点」也没有「停用/启用」——调参时最常用的两件事都得回画布上找卡片
    QAction* pRunOnly = menu.addAction(keys::menuText(tr("只运行本节点"), keys::runOnly()));
    QAction* pRun = menu.addAction(keys::menuText(tr("运行到此"), keys::runTo()));  // 20261031 ZJH 从头跑到本节点
    menu.addSeparator();  // 20261031 ZJH 分隔：运行类与状态类
    bool bNowEnabled = true;  // 20261031 ZJH 当前是否启用，决定菜单写「停用」还是「启用」
    for (const FlowListRow& r : m_vecRows) if (r.strName == strNode) { bNowEnabled = r.bEnabled; break; }  // 20261031 ZJH 在行表里查这个节点的启用状态
    QAction* pToggle = menu.addAction(bNowEnabled ? tr("停用本节点") : tr("启用本节点"));  // 20261031 ZJH 按当前状态给相反的动作
    menu.addSeparator();      // 20261031 ZJH 分隔：顺序调整
    QAction* pUp = menu.addAction(tr("上移"));  // 20261031 ZJH 与前一个换位
    QAction* pDown = menu.addAction(tr("下移"));  // 20261031 ZJH 与后一个换位
    pUp->setToolTip(tr("与前一个节点换位（只在直线流程里有唯一含义）"));  // 20261031 ZJH 悬停说明：上移只在直线段里有意义
    pDown->setToolTip(tr("与后一个节点换位（只在直线流程里有唯一含义）"));  // 20261031 ZJH 悬停说明：下移只在直线段里有意义
    menu.addSeparator();                        // 20261031 ZJH 分隔：改名与删除
    QAction* pRename = menu.addAction(keys::menuText(tr("重命名"), keys::rename()));  // 20261031 ZJH 改名，菜单右侧标出快捷键
    QAction* pDelete = menu.addAction(keys::menuText(tr("删除"), keys::remove()));   // 20261031 ZJH 删除，菜单右侧标出快捷键
    QAction* pChosen = menu.exec(pEvent->globalPos());  // 20261031 ZJH 模态弹出，返回用户点中的动作，取消为空
    pEvent->accept();  // 20261031 ZJH 事件已处理，不再往父部件传
    if (!pChosen) return;  // 20261031 ZJH 用户没选任何动作
    if (pChosen == pRunOnly) emit runOnlyNodeRequested(strNode);  // 20261031 ZJH 只运行本节点
    else if (pChosen == pToggle) emit enableToggleRequested(strNode, !bNowEnabled);  // 20261031 ZJH 停用或启用，传的是要设成的新值
    else if (pChosen == pRun) emit runToNodeRequested(strNode);                      // 20261031 ZJH 运行到此
    else if (pChosen == pUp) emit moveUpRequested(strNode);       // 20261031 ZJH 上移
    else if (pChosen == pDown) emit moveDownRequested(strNode);   // 20261031 ZJH 下移
    else if (pChosen == pRename) emit renameRequested(strNode);   // 20261031 ZJH 重命名
    else if (pChosen == pDelete) emit deleteRequested(strNode);   // 20261031 ZJH 删除
}

// 20261031 ZJH 设底部合计行的文字与颜色档
void FlowListView::setFooter(const QString& strText, ResultTone tone) {
    m_strFooter  = strText;  // 20261031 ZJH 记下文字，setRows 重摆时还要用
    m_footerTone = tone;     // 20261031 ZJH 记下颜色档，换主题时重新取色
    applyFooter();   // 只动底部那一行，不重摆整张表
}

// 20261031 ZJH 按行表与合计摆底部提示行，并在空状态与表格之间切换
void FlowListView::applyFooter() {
    // 20260925 ZJH A6：有节点时底部摆本地试跑的合计（原先有节点时这里一直是空的）；
    // 流程为空时让位给「还没有节点」——那时候告诉用户下一步做什么比一句旧合计要紧
    m_pEmpty->setVisible(m_vecRows.isEmpty());   // 20261028 ZJH P3-g：没有节点 → 空状态代替表格
    m_pTable->setVisible(!m_vecRows.isEmpty());   // 20261028 ZJH 有节点才摆表
    // 20261031 ZJH 没有节点：底部行留空，提示交给空状态
    if (m_vecRows.isEmpty()) {
        m_pHint->setStyleSheet(QString());        // 20261031 ZJH 清掉上次的字色
        m_pHint->clear();   // 20261028 ZJH P3-g：「还没有节点」改由上面的空状态说，底部这行留空（原来写「还没有节点：从上面的工具箱拖一个进画布」）
        return;             // 20261031 ZJH 没有节点时不再摆合计
    }
    // 字色每次现取：换主题走 repaintTheme → setRows → 这里，颜色跟着换
    m_pHint->setStyleSheet(m_strFooter.isEmpty()
                               ? QString()
                               : QStringLiteral("color: %1;").arg(resultToneColor(m_footerTone, Theme::instance().tokens()).name()));
    m_pHint->setText(m_strFooter);  // 20261031 ZJH 有节点时显示本地试跑合计，可以是空串
}

// 20261031 ZJH 主题换了：整表按新令牌重摆，色点与结果色跟着换
void FlowListView::repaintTheme() {
    setRows(m_vecRows);   // 色点与结果色都取主题令牌，换主题整表重摆一遍最省事
}

}
