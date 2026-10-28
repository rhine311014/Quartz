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
constexpr int kColIndex = 0, kColName = 1, kColResult = 2, kColTime = 3;

// 20260914 ZJH 类别色点：10×10 圆，颜色按工具类别取主题令牌（与工具箱、卡片标题同一套色）
// 20261028 ZJH P3-z（设计 §2，审核 V15 高分屏糊图）：原来自己画 12×12 的 1 倍位图，150% 屏上被放大发糊——改用共用的 dotIcon
// （同一个 12 逻辑像素圆点，按表格所在屏幕的缩放比 dDpr 建位图并记下缩放比）
QIcon categoryDot(const QString& strType, qreal dDpr) {
    const QColor color = ToolCatalog::categoryColor(ToolCatalog::info(strType).category, Theme::instance().tokens());   // 20261028 ZJH 类别色
    return dotIcon(color, dDpr);   // 20261028 ZJH 按缩放比建的圆点（有缓存）
}
}   // namespace

FlowListView::FlowListView(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：标题、表、提示之间 4 px（原 2，取刻度令牌）
    auto* pTitle = new QLabel(tr("流程"), this);
    pTitle->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：左右 8、上 4（原 6 / 4，取刻度令牌）
    pLayout->addWidget(pTitle);

    m_pTable = new QTableWidget(0, 4, this);
    // 20260928 ZJH ⑤b R1：首列表头「#」改「序」——「#3」专指逐个检测的第几个，执行顺序另用一个字
    m_pTable->setHorizontalHeaderLabels({tr("序"), tr("节点"), tr("结果"), tr("耗时")});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pTable->setShowGrid(false);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColIndex, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColResult, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColTime, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setHighlightSections(false);
    m_pTable->setToolTip(tr("按执行顺序列出流程里的节点；点一行 = 画布上选中它；双击 = 只运行本节点；"
                                        "右键：只运行本节点 / 运行到此 / 停用启用 / 上移下移 / 重命名 / 删除"));
    pLayout->addWidget(m_pTable, 1);
    // 20261028 ZJH P3-g（审核 V12）：流程里一个节点都没有时，表格换成空状态（原来空表 + 底部一行字）
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本部件所有）
    m_pEmpty->setContent(QString::fromLatin1(icons::kListTree), tr("还没有节点"), tr("从上面的工具箱拖一个进画布"));   // 20261028 ZJH 图标 + 标题 + 下一步
    m_pEmpty->hide();                    // 20261028 ZJH applyFooter 按有没有行换
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    m_pHint = new QLabel(this);
    m_pHint->setContentsMargins(uiTokens().nSpace2, 0, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261028 ZJH P3-i：左右 8、下 4（原 6 / 4，取刻度令牌）
    m_pHint->setWordWrap(true);
    pLayout->addWidget(m_pHint);

    // 20260914 ZJH 选中变化 → 发节点名（setCurrentNode 期间不发：那是画布来的同步，回发就是互相触发）
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, [this] {
        if (m_bSettingCurrent) return;
        emit nodeSelected(currentNode());
    });
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        const QString strNode = nodeAtRow(nRow);
        // 20260918 ZJH 用户 09-18「单个节点运行」：双击跟着卡片的运行键一起改语义，两处手感一致
        if (!strNode.isEmpty()) emit runOnlyNodeRequested(strNode);
    });
    connect(&Theme::instance(), &Theme::changed, this, &FlowListView::repaintTheme);
    setRows({});
}

void FlowListView::setRows(const QVector<FlowListRow>& vecRows) {
    const QString strKeep = currentNode();   // 保住选中：按名字找回来
    m_vecRows = vecRows;
    const ThemeTokens& t = Theme::instance().tokens();
    {
        const QSignalBlocker blocker(m_pTable);
        m_pTable->setRowCount(static_cast<int>(vecRows.size()));
        for (int i = 0; i < vecRows.size(); ++i) {
            const FlowListRow& r = vecRows[i];
            auto* pIdx = new QTableWidgetItem(QString::number(r.nIndex));
            pIdx->setTextAlignment(Qt::AlignCenter);
            auto* pName = new QTableWidgetItem(categoryDot(r.strType, m_pTable->devicePixelRatioF()), r.strName);   // 20261028 ZJH P3-z：按表格所在屏幕的缩放比建圆点
            pName->setToolTip(QStringLiteral("%1 · %2").arg(ToolCatalog::info(r.strType).strDisplay, r.strType));
            auto* pResult = new QTableWidgetItem(flowRowResultText(r));
            pResult->setTextAlignment(Qt::AlignCenter);
            // 20260914 ZJH 结果着色：OK 绿 / NG 与错误红 / 没结果次要色——与运行画面的判定表同一套语义色
            // 20260925 ZJH P1 复查 R5：档位由纯函数 flowRowResultTone 定（有用例），这里只管档位→颜色。
            // 原先「不是 OK 就红」把「未重跑」「已停止」也染红了，真 NG 那一行淹在里面
            pResult->setForeground(resultToneColor(flowRowResultTone(r), t));   // 20260925 ZJH A6：档位→颜色收进 RunSummary，三处共用
            if (!r.strError.isEmpty()) pResult->setToolTip(r.strError);
            auto* pTime = new QTableWidgetItem(flowRowTimeText(r));
            pTime->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            if (!r.bHasResult) pTime->setForeground(t.colorTextDim);
            // 20260925 ZJH A4：**停用的行整行置灰**。原先停用节点在清单里与启用的一模一样，
            // 只有画布上卡片变灰——用户在清单里一眼看不出"这一行其实不参与"
            if (!r.bEnabled) {
                for (QTableWidgetItem* pCell : {pIdx, pName, pResult, pTime}) pCell->setForeground(t.colorTextDim);
                pName->setText(r.strName + tr("（已停用）"));
            }
            m_pTable->setItem(i, kColIndex, pIdx);
            m_pTable->setItem(i, kColName, pName);
            m_pTable->setItem(i, kColResult, pResult);
            m_pTable->setItem(i, kColTime, pTime);
        }
    }
    applyFooter();   // 20260925 ZJH A6：底部那一行（流程为空时是「还没有节点…」，否则是本地试跑合计）
    setCurrentNode(strKeep);
}

void FlowListView::setCurrentNode(const QString& strNode) {
    m_bSettingCurrent = true;
    const QSignalBlocker blocker(m_pTable);
    m_pTable->clearSelection();
    for (int i = 0; i < m_vecRows.size(); ++i) {
        if (m_vecRows[i].strName == strNode) { m_pTable->selectRow(i); break; }
    }
    m_bSettingCurrent = false;
}

QString FlowListView::currentNode() const {
    const QList<QTableWidgetItem*> lstSel = m_pTable->selectedItems();
    if (lstSel.isEmpty()) return QString();
    return nodeAtRow(lstSel.first()->row());
}

QString FlowListView::nodeAtRow(int nRow) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return QString();
    return m_vecRows[nRow].strName;
}

void FlowListView::contextMenuEvent(QContextMenuEvent* pEvent) {
    const QTableWidgetItem* pItem = m_pTable->itemAt(m_pTable->viewport()->mapFrom(this, pEvent->pos()));
    if (!pItem) { pEvent->ignore(); return; }
    const QString strNode = nodeAtRow(pItem->row());
    if (strNode.isEmpty()) { pEvent->ignore(); return; }
    setCurrentNode(strNode);
    emit nodeSelected(strNode);   // 右键的那行也算选中：画布跟着高亮，用户看得到自己在对哪张卡片操作
    QMenu menu(this);
    // 20260925 ZJH A4：与画布右键同一组动作、同一套按键标注（按键从 EditorKeys.h 取，与真正生效的那份是同一个）。
    // 原先这里只有「运行到此」，没有「只运行本节点」也没有「停用/启用」——调参时最常用的两件事都得回画布上找卡片
    QAction* pRunOnly = menu.addAction(keys::menuText(tr("只运行本节点"), keys::runOnly()));
    QAction* pRun = menu.addAction(keys::menuText(tr("运行到此"), keys::runTo()));
    menu.addSeparator();
    bool bNowEnabled = true;
    for (const FlowListRow& r : m_vecRows) if (r.strName == strNode) { bNowEnabled = r.bEnabled; break; }
    QAction* pToggle = menu.addAction(bNowEnabled ? tr("停用本节点") : tr("启用本节点"));
    menu.addSeparator();
    QAction* pUp = menu.addAction(tr("上移"));
    QAction* pDown = menu.addAction(tr("下移"));
    pUp->setToolTip(tr("与前一个节点换位（只在直线流程里有唯一含义）"));
    pDown->setToolTip(tr("与后一个节点换位（只在直线流程里有唯一含义）"));
    menu.addSeparator();
    QAction* pRename = menu.addAction(keys::menuText(tr("重命名"), keys::rename()));
    QAction* pDelete = menu.addAction(keys::menuText(tr("删除"), keys::remove()));
    QAction* pChosen = menu.exec(pEvent->globalPos());
    pEvent->accept();
    if (!pChosen) return;
    if (pChosen == pRunOnly) emit runOnlyNodeRequested(strNode);
    else if (pChosen == pToggle) emit enableToggleRequested(strNode, !bNowEnabled);
    else if (pChosen == pRun) emit runToNodeRequested(strNode);
    else if (pChosen == pUp) emit moveUpRequested(strNode);
    else if (pChosen == pDown) emit moveDownRequested(strNode);
    else if (pChosen == pRename) emit renameRequested(strNode);
    else if (pChosen == pDelete) emit deleteRequested(strNode);
}

void FlowListView::setFooter(const QString& strText, ResultTone tone) {
    m_strFooter  = strText;
    m_footerTone = tone;
    applyFooter();   // 只动底部那一行，不重摆整张表
}

void FlowListView::applyFooter() {
    // 20260925 ZJH A6：有节点时底部摆本地试跑的合计（原先有节点时这里一直是空的）；
    // 流程为空时让位给「还没有节点」——那时候告诉用户下一步做什么比一句旧合计要紧
    m_pEmpty->setVisible(m_vecRows.isEmpty());   // 20261028 ZJH P3-g：没有节点 → 空状态代替表格
    m_pTable->setVisible(!m_vecRows.isEmpty());   // 20261028 ZJH 有节点才摆表
    if (m_vecRows.isEmpty()) {
        m_pHint->setStyleSheet(QString());
        m_pHint->clear();   // 20261028 ZJH P3-g：「还没有节点」改由上面的空状态说，底部这行留空（原来写「还没有节点：从上面的工具箱拖一个进画布」）
        return;
    }
    // 字色每次现取：换主题走 repaintTheme → setRows → 这里，颜色跟着换
    m_pHint->setStyleSheet(m_strFooter.isEmpty()
                               ? QString()
                               : QStringLiteral("color: %1;").arg(resultToneColor(m_footerTone, Theme::instance().tokens()).name()));
    m_pHint->setText(m_strFooter);
}

void FlowListView::repaintTheme() {
    setRows(m_vecRows);   // 色点与结果色都取主题令牌，换主题整表重摆一遍最省事
}

}
