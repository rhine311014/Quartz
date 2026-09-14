// 20260915 ZJH M3-T5：报警面板（见 AlarmPanel.h 头注）
#include "AlarmPanel.h"
#include "Theme.h"

#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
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
    m_pTable->horizontalHeader()->setSectionResizeMode(kColTime, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColLevel, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColSource, QHeaderView::Interactive);
    m_pTable->horizontalHeader()->resizeSection(kColSource, 150);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColText, QHeaderView::Stretch);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColAck, QHeaderView::ResizeToContents);
    m_pTable->horizontalHeader()->setStretchLastSection(false);
    m_pTable->horizontalHeader()->setHighlightSections(false);
    m_pTable->setTextElideMode(Qt::ElideRight);
    m_pTable->setWordWrap(false);
    pLayout->addWidget(m_pTable, 1);

    connect(m_pAckAll, &QPushButton::clicked, this, [this] { if (m_pCenter) m_pCenter->ackAll(); });
    connect(&Theme::instance(), &Theme::changed, this, &AlarmPanel::rebuild);
    rebuild();
}

void AlarmPanel::setCenter(AlarmCenter* pCenter) {
    if (m_pCenter) disconnect(m_pCenter, nullptr, this, nullptr);
    m_pCenter = pCenter;
    if (m_pCenter) connect(m_pCenter, &AlarmCenter::changed, this, &AlarmPanel::rebuild);
    rebuild();
}

void AlarmPanel::rebuild() {
    const ThemeTokens& t = Theme::instance().tokens();
    const QVector<AlarmRecord> vec = m_pCenter ? m_pCenter->records() : QVector<AlarmRecord>{};
    const int nActive = m_pCenter ? m_pCenter->activeCount() : 0;
    m_pCount->setText(nActive > 0 ? QStringLiteral("未确认 %1 条（共 %2 条）").arg(nActive).arg(vec.size())
                                  : (vec.isEmpty() ? QStringLiteral("没有报警") : QStringLiteral("全部已确认（共 %1 条）").arg(vec.size())));
    m_pAckAll->setEnabled(nActive > 0);
    m_pTable->setRowCount(static_cast<int>(vec.size()));
    for (int i = 0; i < vec.size(); ++i) {
        const AlarmRecord& r = vec[i];
        const QColor color = r.bAcked ? t.colorTextDim : (r.level == AlarmLevel::Error ? t.colorNg : t.colorAccent);
        auto* pTime = new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(r.nTsMs).toString(QStringLiteral("MM-dd HH:mm:ss")));
        auto* pLevel = new QTableWidgetItem(r.level == AlarmLevel::Error ? QStringLiteral("错误") : QStringLiteral("警告"));
        auto* pSource = new QTableWidgetItem(r.strSource);
        pSource->setToolTip(r.strSource);   // 来源列固定宽，长名靠悬停看全
        auto* pText = new QTableWidgetItem(r.strText);
        pText->setToolTip(r.strText);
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
            auto* pBtn = new QPushButton(QStringLiteral("确认"), m_pTable);
            const quint64 nId = r.nId;
            connect(pBtn, &QPushButton::clicked, this, [this, nId] { if (m_pCenter) m_pCenter->ack(nId); });   // ack → changed → rebuild
            m_pTable->setCellWidget(i, kColAck, pBtn);
        }
    }
}

}
