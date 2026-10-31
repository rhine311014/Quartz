// 20261005 ZJH BetterVision 对位复刻 P1-6a：运行画面的对位面板（说明见 AlignStatusPanel.h）
#include "AlignStatusPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "AlignStatusRows.h"   // alignStatusHeaders / alignStatusRows：与对位窗口运行页同一份文字
#include "ElidedChip.h"        // 会让路的摘要标签
#include "Theme.h"             // 主题令牌取色

#include <QHeaderView>
#include <QHideEvent>
#include <QMenu>          // 20261007 ZJH P2-5a 右键「改模板」
#include <QShowEvent>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

// 20261005 ZJH 面板刷新周期（ms）：对位一拍是秒级，每秒看一次够用，也不给运行画面添负担
constexpr int kPanelRefreshMs = 1000;

// 20261005 ZJH 语气 → 主题文字色（Normal 返回无效色 = 跟主题）
QColor panelToneColor(AlignTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261005 ZJH 当前主题令牌
    switch (eTone) {                                      // 20261005 ZJH 语气 → 令牌
        case AlignTone::Ok: return t.colorOkText;         // 20261005 ZJH 绿字
        case AlignTone::Ng: return t.colorNgText;         // 20261005 ZJH 红字
        case AlignTone::Warn: return t.colorWarnText;     // 20261005 ZJH 琥珀字
        case AlignTone::Dim: return t.colorTextDim;       // 20261005 ZJH 次要灰
        case AlignTone::Normal: break;                    // 20261005 ZJH 跟主题
    }
    return QColor();   // 20261005 ZJH 无效色
}

}  // namespace

// 20261031 ZJH 构造：上面一行摘要、下面一张简表，定时器只在上屏时走
AlignStatusPanel::AlignStatusPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);      // 20261005 ZJH 竖排：摘要 + 表
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));    // 20261005 ZJH 与报警面板同样的边距（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)）
    pLayout->setSpacing(uiTokens().nSpace1);                     // 20261005 ZJH 间距（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)）
    m_pSummary = new ElidedChip(this);          // 20261005 ZJH 摘要（宽度不够时省略，不撑窗口）
    pLayout->addWidget(m_pSummary);   // 20261005 ZJH 摆上摘要
    const QStringList lstHeaders = alignStatusHeaders(true);   // 20261005 ZJH 简表表头
    m_pTable = new QTableWidget(0, static_cast<int>(lstHeaders.size()), this);   // 20261005 ZJH 简表
    m_pTable->setHorizontalHeaderLabels(lstHeaders);   // 20261005 ZJH 表头
    m_pTable->verticalHeader()->setVisible(false);                                 // 20261005 ZJH 不要行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);  // 20261005 ZJH 列宽：行数变了量一次（别用 ResizeToContents）
    m_pTable->horizontalHeader()->setStretchLastSection(true);                    // 20261005 ZJH 最后一列吃剩余
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);                 // 20261005 ZJH 只读
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);                   // 20261005 ZJH 不选中（选中行盖掉结果色）
    m_pTable->setWordWrap(false);                                                 // 20261005 ZJH 不折行
    m_pTable->setTextElideMode(Qt::ElideRight);                                   // 20261005 ZJH 窄了省略
    // 20261007 ZJH P2-5a「改模板」：右键某个工位行出菜单（BV 视图右键改模板，UI-24）
    m_pTable->setContextMenuPolicy(Qt::CustomContextMenu);                                          // 20261007 ZJH 右键出自定义菜单
    m_pTable->setToolTip(tr("右键某个工位：改它某个位置的模板（切到调机态、跳到那个位置的定位节点、预选当前品种）"));  // 20261007 ZJH 悬停说明
    connect(m_pTable, &QTableWidget::customContextMenuRequested, this, &AlignStatusPanel::onContextMenu);  // 20261007 ZJH 右键 → 菜单
    pLayout->addWidget(m_pTable, 1);   // 20261005 ZJH 表吃满
    m_pTimer = new QTimer(this);                 // 20261005 ZJH 定时刷新（上屏才开）
    m_pTimer->setInterval(kPanelRefreshMs);   // 20261005 ZJH 每秒一次
    connect(m_pTimer, &QTimer::timeout, this, &AlignStatusPanel::refreshNow);   // 20261005 ZJH 到点刷新
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshNow(); });   // 20261005 ZJH 换主题重新上色
    refreshNow();                                // 20261005 ZJH 先摆一次（没接源时显示说明）
}

// 20261031 ZJH 接入组合根给的状态函数，换完立刻按新源重摆
void AlignStatusPanel::setSource(StatusFn fn) {
    m_fnStatus = std::move(fn);   // 20261005 ZJH 换状态函数
    refreshNow();                 // 20261005 ZJH 立刻刷一次
}

// 20261031 ZJH 上屏：先刷一次再开每秒定时
void AlignStatusPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);   // 20261005 ZJH 基类
    refreshNow();                 // 20261005 ZJH 上屏先刷一次
    m_pTimer->start();            // 20261005 ZJH 开始定时
}

// 20261031 ZJH 下屏：停掉定时，不在后台取状态
void AlignStatusPanel::hideEvent(QHideEvent* pEvent) {
    m_pTimer->stop();             // 20261005 ZJH 下屏不取
    QWidget::hideEvent(pEvent);   // 20261005 ZJH 基类
}

// 20261031 ZJH 取一次各工位状态，重摆摘要与简表（上屏时由定时器每秒调一次）
void AlignStatusPanel::refreshNow() {
    if (!m_fnStatus) {   // 20261005 ZJH 没接对位
        m_pSummary->setChipText(tr("对位没有接上（方案里没有对位工位，或组合根还没接）"));   // 20261005 ZJH 说明没接上
        m_pTable->setRowCount(0);   // 20261005 ZJH 清空表
        return;   // 20261005 ZJH 结束
    }
    const QVector<AlignStationStatus> vecStatus = m_fnStatus();   // 20261005 ZJH 取状态
    int nRunning = 0;   // 20261005 ZJH 在跑的工位数
    int nOffline = 0;   // 20261005 ZJH 断开的工位数
    for (const AlignStationStatus& s : vecStatus) {   // 20261005 ZJH 逐个数
        if (s.bEngineRunning) ++nRunning;             // 20261005 ZJH 在跑
        if (s.eLink == AlignLinkState::Offline) ++nOffline;   // 20261005 ZJH 断开
    }
    QString strSummary = tr("对位 %1 个工位，在跑 %2 个").arg(vecStatus.size()).arg(nRunning);   // 20261005 ZJH 摘要
    if (nOffline > 0) strSummary += tr("，PLC 断开 %1 个").arg(nOffline);                        // 20261005 ZJH 有断开才说
    m_pSummary->setChipText(strSummary);   // 20261005 ZJH 显示摘要
    const QColor colSummary = panelToneColor(nOffline > 0 ? AlignTone::Ng : AlignTone::Normal);   // 20261005 ZJH 有断开标红
    m_pSummary->setStyleSheet(colSummary.isValid() ? QStringLiteral("color: %1;").arg(colSummary.name()) : QString());   // 20261005 ZJH 有色才上，否则跟主题
    m_lstRowWs.clear();                                                           // 20261007 ZJH P2-5a 各行的 BV 工位名（与行一一对应）
    for (const AlignStationStatus& s : vecStatus) m_lstRowWs << s.strWorkstation;                   // 20261007 ZJH 逐行记工位名
    const QVector<AlignStatusRow> vecRows = alignStatusRows(vecStatus, true);   // 20261005 ZJH 简表行
    const bool bRowsChanged = m_pTable->rowCount() != vecRows.size();           // 20261005 ZJH 行数变了才重量列宽
    m_pTable->setRowCount(static_cast<int>(vecRows.size()));   // 20261005 ZJH 行数
    for (int r = 0; r < vecRows.size(); ++r) {   // 20261005 ZJH 逐行，边界 = 行数
        const AlignStatusRow& row = vecRows.at(r);   // 20261005 ZJH 这一行
        for (int c = 0; c < row.vecCells.size() && c < m_pTable->columnCount(); ++c) {   // 20261005 ZJH 逐列（列数以表为准）
            QTableWidgetItem* pItem = m_pTable->item(r, c);   // 20261005 ZJH 复用旧格（每秒刷新，别反复 new）
            if (!pItem) {                                      // 20261005 ZJH 第一次：建格
                pItem = new QTableWidgetItem();   // 20261005 ZJH 新格
                pItem->setFlags(pItem->flags() & ~Qt::ItemIsEditable);   // 20261005 ZJH 只读
                m_pTable->setItem(r, c, pItem);   // 20261005 ZJH 放进表
            }
            pItem->setText(row.vecCells.at(c).strText);        // 20261005 ZJH 文字
            pItem->setToolTip(row.strToolTip);                 // 20261005 ZJH 悬停看错误 / 通信细节
            const QColor color = panelToneColor(row.vecCells.at(c).eTone);   // 20261005 ZJH 语气色
            if (color.isValid()) pItem->setForeground(color); else pItem->setData(Qt::ForegroundRole, QVariant());   // 20261005 ZJH 有色上色，否则跟主题
        }
    }
    if (bRowsChanged) m_pTable->resizeColumnsToContents();   // 20261005 ZJH 行数变了量一次
}

// 20261031 ZJH 按行号与入口下标发「改模板」请求，等同于在右键菜单里点了这一项
bool AlignStatusPanel::requestTemplateEdit(int nRow, int nEntry) {
    if (!m_fnEntries || nRow < 0 || nRow >= m_lstRowWs.size()) return false;    // 20261007 ZJH 没接 / 行越界
    const QVector<BvTemplateEntry> vec = m_fnEntries(m_lstRowWs.at(nRow));        // 20261007 ZJH 这个工位的入口
    if (nEntry < 0 || nEntry >= vec.size()) return false;                         // 20261007 ZJH 入口越界
    emit templateEditRequested(vec.at(nEntry).strStation, vec.at(nEntry).strNode);   // 20261007 ZJH 交给组合根
    return true;                                                                                    // 20261007 ZJH 成功
}

// 20261031 ZJH 右键某个工位行：弹出它全部模板入口的子菜单
void AlignStatusPanel::onContextMenu(const QPoint& pt) {
    const int nRow = m_pTable->rowAt(pt.y());                                     // 20261007 ZJH 点在哪一行
    if (!m_fnEntries || nRow < 0 || nRow >= m_lstRowWs.size()) return;            // 20261007 ZJH 没接 / 空白处
    const QVector<BvTemplateEntry> vec = m_fnEntries(m_lstRowWs.at(nRow));        // 20261007 ZJH 这个工位的入口
    QMenu menu(this);                                                             // 20261007 ZJH 右键菜单
    QMenu* pSub = menu.addMenu(tr("改模板"));                                     // 20261007 ZJH 一个子菜单装全部入口
    for (int i = 0; i < vec.size(); ++i) {   // 20261007 ZJH 逐个入口
        QAction* pAct = pSub->addAction(bvTemplateEntryLabel(vec.at(i)));                           // 20261007 ZJH 一个入口一项
        // 20261007 ZJH P2-5a 评审 m4：建菜单时就把工位名与节点名拷下来——原来按（行号, 下标）到点击时现查，菜单开着的这段时间
        // 面板每秒刷新一次，行序或映射变了点到的就是别的工位 / 节点
        const QString strStation = vec.at(i).strStation;                                            // 20261007 ZJH 拷工位名
        const QString strNode = vec.at(i).strNode;                                                  // 20261007 ZJH 拷节点名
        connect(pAct, &QAction::triggered, this, [this, strStation, strNode] { emit templateEditRequested(strStation, strNode); });   // 20261007 ZJH 点的就是看到的那一项
    }
    if (vec.isEmpty()) pSub->addAction(tr("这个工位没有映射定位节点"))->setEnabled(false);   // 20261007 ZJH 说清为什么空
    menu.exec(m_pTable->viewport()->mapToGlobal(pt));                             // 20261007 ZJH 弹出（右键菜单不是对话框）
}

}  // namespace quartz::ui
