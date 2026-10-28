// 20260915 ZJH M3-T5：报警面板（见 AlarmPanel.h 头注）
#include "AlarmPanel.h"
#include "PermGuard.h"   // 20261019 ZJH Q14b（设计 R7）：确认报警先过能力闸
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌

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
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：四周 8 px（原 6，取刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace1);                           // 20261028 ZJH P3-i：工具行与表之间 4 px（刻度令牌）
    auto* pBar = new QHBoxLayout;
    m_pCount = new QLabel(this);
    m_pAckAll = new QPushButton(tr("全部确认"), this);
    pBar->addWidget(m_pCount, 1);
    pBar->addWidget(m_pAckAll);
    pLayout->addLayout(pBar);

    m_pTable = new QTableWidget(0, 5, this);
    m_pTable->setHorizontalHeaderLabels({tr("时间"), tr("级别"), tr("来源"), tr("内容"), QString()});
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
    // 20261028 ZJH P3-g（审核 V12）：一条报警都没有时表格换成空状态（图标 + 一句话），不留一张只有表头的空表
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本面板所有）
    m_pEmpty->setObjectName(QStringLiteral("alarmEmpty"));   // 20261028 ZJH 用例按名字找
    m_pEmpty->setContent(QString::fromLatin1(icons::kBell), tr("没有报警"), tr("出了报警这里会列出来；确认过的变灰"));   // 20261028 ZJH 图标 + 标题 + 说明
    m_pTable->hide();                                         // 20261028 ZJH 起始没有报警：先摆空状态（rebuild 按有没有报警换）
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    // 20261019 ZJH Q14b（设计 R7）：确认先过能力闸——三种角色现在都有、等于不拦；角色表以后可配时不用再改这里
    connect(m_pAckAll, &QPushButton::clicked, this, [this] {
        if (!PermGuard::instance().require(Capability::AckAlarm)) return;   // 20261019 ZJH 没这个能力（登录框里取消了）：不确认
        if (m_pCenter) m_pCenter->ackAll();   // 20261019 ZJH 全部确认
    });
    connect(&Theme::instance(), &Theme::changed, this, &AlarmPanel::scheduleRebuild);
    // 20260915 ZJH 「确认」不再是每行一颗 QPushButton（setCellWidget 是整张表里最贵的一项），改成最后一列的可点格：
    // 点到未确认行的那一格就确认。行的 id 存在该格的 UserRole 里
    connect(m_pTable, &QTableWidget::cellClicked, this, [this](int nRow, int nCol) {
        if (nCol != kColAck || !m_pCenter) return;
        QTableWidgetItem* pCell = m_pTable->item(nRow, kColAck);
        if (!pCell) return;
        const quint64 nId = pCell->data(Qt::UserRole).toULongLong();
        if (nId == 0) return;   // 20261019 ZJH 已确认的行（格子里没有编号）
        // 20261019 ZJH Q14b（设计 R7）：先过能力闸；编号先取出来（登录框是嵌套事件循环，其间表会重建、格子指针作废）
        if (!PermGuard::instance().require(Capability::AckAlarm)) return;
        if (m_pCenter) m_pCenter->ack(nId);   // ack → changed → scheduleRebuild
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
    m_pCount->setText(nActive > 0 ? tr("未确认 %1 条（共 %2 条）").arg(nActive).arg(vec.size())
                                  : (vec.isEmpty() ? QString() : tr("全部已确认（共 %1 条）").arg(vec.size())));   // 20261028 ZJH P3-gi 评审 7：没有报警时计数行留空——空状态的标题已经写了「没有报警」，不说两遍
    m_pAckAll->setEnabled(nActive > 0);
    m_pEmpty->setVisible(vec.isEmpty());    // 20261028 ZJH P3-g：没有报警 → 空状态
    m_pTable->setVisible(!vec.isEmpty());   // 20261028 ZJH 有报警才摆表
    m_pTable->setUpdatesEnabled(false);
    m_pTable->setRowCount(static_cast<int>(vec.size()));
    for (int i = 0; i < vec.size(); ++i) {
        const AlarmRecord& r = vec[i];
        // 20261022 ZJH 界面 P1-e（审核 V8）：警告行改琥珀（原来用强调蓝，与顶栏报警徽标的黄、「确认」那一格的蓝链接撞成一片）——红 = 错误、琥珀 = 警告、灰 = 已确认
        const QColor color = r.bAcked ? t.colorTextDim : (r.level == AlarmLevel::Error ? t.colorNgText : t.colorWarnText);
        auto* pTime = new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(r.nTsMs).toString(QStringLiteral("MM-dd HH:mm:ss")));
        auto* pLevel = new QTableWidgetItem(r.level == AlarmLevel::Error ? tr("错误") : tr("警告"));
        auto* pSource = new QTableWidgetItem(r.strSource);
        pSource->setToolTip(r.strSource);   // 来源列固定宽，长名靠悬停看全
        // 20260915 ZJH 去重计次与最近件号摆在内容后面：「触发规则 5（×37，最近件号 1487）」
        QString strText = r.strText;
        if (r.nRepeat > 1 && r.nPartNo != 0) strText += tr("（×%1，最近件号 %2）").arg(r.nRepeat).arg(r.nPartNo);
        else if (r.nRepeat > 1) strText += tr("（×%1）").arg(r.nRepeat);
        else if (r.nPartNo != 0) strText += tr("（件号 %1）").arg(r.nPartNo);
        auto* pText = new QTableWidgetItem(strText);
        pText->setToolTip(strText);
        for (QTableWidgetItem* p : {pTime, pLevel, pSource, pText}) p->setForeground(color);
        m_pTable->setItem(i, kColTime, pTime);
        m_pTable->setItem(i, kColLevel, pLevel);
        m_pTable->setItem(i, kColSource, pSource);
        m_pTable->setItem(i, kColText, pText);
        if (r.bAcked) {
            auto* pAcked = new QTableWidgetItem(tr("已确认 %1").arg(QDateTime::fromMSecsSinceEpoch(r.nAckTsMs).toString(QStringLiteral("HH:mm"))));
            pAcked->setForeground(t.colorTextDim);
            m_pTable->setItem(i, kColAck, pAcked);
        } else {
            auto* pAck = new QTableWidgetItem(tr("确认"));
            pAck->setForeground(t.colorAccent);
            pAck->setTextAlignment(Qt::AlignCenter);
            pAck->setData(Qt::UserRole, QVariant::fromValue<qulonglong>(r.nId));   // cellClicked 按它找回是哪条
            pAck->setToolTip(tr("点一下确认这条报警"));
            m_pTable->setItem(i, kColAck, pAck);
        }
    }
    m_pTable->resizeColumnsToContents();
    m_pTable->horizontalHeader()->resizeSection(kColSource, 150);
    m_pTable->horizontalHeader()->setSectionResizeMode(kColText, QHeaderView::Stretch);
    m_pTable->setUpdatesEnabled(true);
}

}
