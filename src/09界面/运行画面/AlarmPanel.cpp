// 20260915 ZJH M3-T5：报警面板（见 AlarmPanel.h 头注）
#include "AlarmPanel.h"
#include "Theme.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QShowEvent>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kColTime = 0, kColLevel = 1, kColSource = 2, kColText = 3, kColAck = 4;
}

AlarmPanel::AlarmPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(6, 6, 6, 6);
    pLayout->setSpacing(4);
    auto* pBar = new QHBoxLayout;
    m_pCount = new QLabel(this);
    m_pAckAll = new QPushButton(QStringLiteral("全部确认"), this);
    pBar->addWidget(m_pCount, 1);
    pBar->addWidget(m_pAckAll);
    pLayout->addLayout(pBar);

    m_pTable = new QTableWidget(0, 5, this);
    m_pTable->setHorizontalHeaderLabels({QStringLiteral("时间"), QStringLiteral("级别"), QStringLiteral("来源"), QStringLiteral("内容"), QString()});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pTable->setShowGrid(false);
    // 20260915 ZJH 真机实测修正：来源列按内容自适应会把整张表撑出面板宽度——「SPC 工位1/形状匹配/分数」一类的来源
    // 很长，右边的内容列被挤成"…"、确认键被挤出可视区。改成：来源固定 150 px 内省略号截断（悬停看全），内容列吃剩余，
    // 确认键按内容。面板再窄也保证确认键在屏上
    // 20260915 ZJH 同 HistoryPanel 的教训：列宽不用 ResizeToContents 自动模式（每次 setItem 都重量整列，O(n²)），
    // 全部 Interactive，rebuild 填完后 resizeColumnsToContents() 量一次，再把来源钉回 150、内容列吃剩余
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(false);
    m_pTable->horizontalHeader()->setHighlightSections(false);
    m_pTable->setTextElideMode(Qt::ElideRight);
    m_pTable->setWordWrap(false);
    pLayout->addWidget(m_pTable, 1);

    connect(m_pAckAll, &QPushButton::clicked, this, [this] { if (m_pCenter) m_pCenter->ackAll(); });
    connect(&Theme::instance(), &Theme::changed, this, &AlarmPanel::scheduleRebuild);
    // 20260915 ZJH 「确认」不再是每行一颗 QPushButton（setCellWidget 是整张表里最贵的一项），改成最后一列的可点格：
    // 点到未确认行的那一格就确认。行的 id 存在该格的 UserRole 里
    connect(m_pTable, &QTableWidget::cellClicked, this, [this](int nRow, int nCol) {
        if (nCol != kColAck || !m_pCenter) return;
        QTableWidgetItem* pCell = m_pTable->item(nRow, kColAck);
        if (!pCell) return;
        const quint64 nId = pCell->data(Qt::UserRole).toULongLong();
        if (nId != 0) m_pCenter->ack(nId);   // ack → changed → scheduleRebuild
    });
    m_pRebuildTimer = new QTimer(this);
    m_pRebuildTimer->setSingleShot(true);
    m_pRebuildTimer->setInterval(200);
    connect(m_pRebuildTimer, &QTimer::timeout, this, &AlarmPanel::rebuild);
    rebuild();
}

void AlarmPanel::scheduleRebuild() {
    m_bDirty = true;
    if (!isVisible()) return;   // 没上屏：露面时（showEvent）再摆
    if (!m_pRebuildTimer->isActive()) m_pRebuildTimer->start();
}

void AlarmPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    if (m_bDirty) rebuild();
}

void AlarmPanel::setCenter(AlarmCenter* pCenter) {
    if (m_pCenter) disconnect(m_pCenter, nullptr, this, nullptr);
    m_pCenter = pCenter;
    if (m_pCenter) connect(m_pCenter, &AlarmCenter::changed, this, &AlarmPanel::scheduleRebuild);
    rebuild();
}

void AlarmPanel::rebuild() {
    m_bDirty = false;
    const ThemeTokens& t = Theme::instance().tokens();
    const QVector<AlarmRecord> vec = m_pCenter ? m_pCenter->records() : QVector<AlarmRecord>{};
    const int nActive = m_pCenter ? m_pCenter->activeCount() : 0;
    m_pCount->setText(nActive > 0 ? QStringLiteral("未确认 %1 条（共 %2 条）").arg(nActive).arg(vec.size())
                                  : (vec.isEmpty() ? QStringLiteral("没有报警") : QStringLiteral("全部已确认（共 %1 条）").arg(vec.size())));
    m_pAckAll->setEnabled(nActive > 0);
    m_pTable->setUpdatesEnabled(false);
    m_pTable->setRowCount(static_cast<int>(vec.size()));
    for (int i = 0; i < vec.size(); ++i) {
        const AlarmRecord& r = vec[i];
        const QColor color = r.bAcked ? t.colorTextDim : (r.level == AlarmLevel::Error ? t.colorNgText : t.colorAccent);
        auto* pTime = new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(r.nTsMs).toString(QStringLiteral("MM-dd HH:mm:ss")));
        auto* pLevel = new QTableWidgetItem(r.level == AlarmLevel::Error ? QStringLiteral("错误") : QStringLiteral("警告"));
        auto* pSource = new QTableWidgetItem(r.strSource);
        pSource->setToolTip(r.strSource);   // 来源列固定宽，长名靠悬停看全
        // 20260915 ZJH 去重计次与最近件号摆在内容后面：「触发规则 5（×37，最近件号 1487）」
        QString strText = r.strText;
        if (r.nRepeat > 1 && r.nPartNo != 0) strText += QStringLiteral("（×%1，最近件号 %2）").arg(r.nRepeat).arg(r.nPartNo);
        else if (r.nRepeat > 1) strText += QStringLiteral("（×%1）").arg(r.nRepeat);
        else if (r.nPartNo != 0) strText += QStringLiteral("（件号 %1）").arg(r.nPartNo);
        auto* pText = new QTableWidgetItem(strText);
        pText->setToolTip(strText);
        for (QTableWidgetItem* p : {pTime, pLevel, pSource, pText}) p->setForeground(color);
        m_pTable->setItem(i, kColTime, pTime);
        m_pTable->setItem(i, kColLevel, pLevel);
        m_pTable->setItem(i, kColSource, pSource);
        m_pTable->setItem(i, kColText, pText);
        if (r.bAcked) {
            auto* pAcked = new QTableWidgetItem(QStringLiteral("已确认 %1").arg(QDateTime::fromMSecsSinceEpoch(r.nAckTsMs).toString(QStringLiteral("HH:mm"))));
            pAcked->setForeground(t.colorTextDim);
            m_pTable->setItem(i, kColAck, pAcked);
        } else {
            auto* pAck = new QTableWidgetItem(QStringLiteral("确认"));
            pAck->setForeground(t.colorAccent);
            pAck->setTextAlignment(Qt::AlignCenter);
            pAck->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(r.nId));   // cellClicked 按它找回是哪条
            pAck->setToolTip(QStringLiteral("点一下确认这条报警"));
            m_pTable->setItem(i, kColAck, pAck);
        }
    }
    m_pTable->resizeColumnsToContents();
    m_pTable->horizontalHeader()->resizeSection(kColSource, 150);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColText, QHeaderView::Stretch);
    m_pTable->setUpdatesEnabled(true);
}

}
