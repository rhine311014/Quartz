// 20261005 ZJH BetterVision 对位复刻 P1-6a：运行画面的对位面板（说明见 AlignStatusPanel.h）
#include "AlignStatusPanel.h"

#include "AlignStatusRows.h"   // alignStatusHeaders / alignStatusRows：与对位窗口运行页同一份文字
#include "ElidedChip.h"        // 会让路的摘要标签
#include "Theme.h"             // 主题令牌取色

#include <QHeaderView>
#include <QHideEvent>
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

AlignStatusPanel::AlignStatusPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);      // 20261005 ZJH 竖排：摘要 + 表
    pLayout->setContentsMargins(6, 6, 6, 6);    // 20261005 ZJH 与报警面板同样的边距
    pLayout->setSpacing(4);                     // 20261005 ZJH 间距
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
    pLayout->addWidget(m_pTable, 1);   // 20261005 ZJH 表吃满
    m_pTimer = new QTimer(this);                 // 20261005 ZJH 定时刷新（上屏才开）
    m_pTimer->setInterval(kPanelRefreshMs);   // 20261005 ZJH 每秒一次
    connect(m_pTimer, &QTimer::timeout, this, &AlignStatusPanel::refreshNow);   // 20261005 ZJH 到点刷新
    connect(&Theme::instance(), &Theme::changed, this, [this] { refreshNow(); });   // 20261005 ZJH 换主题重新上色
    refreshNow();                                // 20261005 ZJH 先摆一次（没接源时显示说明）
}

void AlignStatusPanel::setSource(StatusFn fn) {
    m_fnStatus = std::move(fn);   // 20261005 ZJH 换状态函数
    refreshNow();                 // 20261005 ZJH 立刻刷一次
}

void AlignStatusPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);   // 20261005 ZJH 基类
    refreshNow();                 // 20261005 ZJH 上屏先刷一次
    m_pTimer->start();            // 20261005 ZJH 开始定时
}

void AlignStatusPanel::hideEvent(QHideEvent* pEvent) {
    m_pTimer->stop();             // 20261005 ZJH 下屏不取
    QWidget::hideEvent(pEvent);   // 20261005 ZJH 基类
}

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

}  // namespace quartz::ui
