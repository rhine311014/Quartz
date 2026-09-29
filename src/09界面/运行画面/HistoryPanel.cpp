// 20260915 ZJH M3-T4：历史面板（见 HistoryPanel.h 头注）
#include "HistoryPanel.h"
#include "CheckItemTable.h"
#include "NodeErrors.h"
#include "Theme.h"
#include "Logger.h"   // 20260915 ZJH 重摆耗时诊断

#include <QElapsedTimer>

#include <QCheckBox>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPixmap>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kColPart = 0, kColTime = 1, kColResult = 2, kColLatency = 3;
QString resultText(const HistoryEntry& e) { return e.bAborted ? QStringLiteral("已停止") : (e.bOk ? QStringLiteral("OK") : QStringLiteral("NG")); }
// 没件号就用运行序号，前面加「序」区分（20260928 ZJH ⑤b R1：原先加「#」，与逐个检测的「#3」撞了记法）
QString partText(const HistoryEntry& e) { return e.nPartNo > 0 ? QString::number(e.nPartNo) : QStringLiteral("序 %1").arg(e.nRunSeq); }
}

HistoryPanel::HistoryPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QHBoxLayout(this);
    pLayout->setContentsMargins(6, 6, 6, 6);
    auto* pSplit = new QSplitter(Qt::Horizontal, this);

    // ---- 左：两页 ----
    m_pTabs = new QTabWidget(this);
    auto* pListPage = new QWidget(this);
    auto* pListLayout = new QVBoxLayout(pListPage);
    pListLayout->setContentsMargins(0, 0, 0, 0);
    m_pOnlyNg = new QCheckBox(QStringLiteral("只看 NG"), pListPage);
    pListLayout->addWidget(m_pOnlyNg);
    m_pTable = new QTableWidget(0, 4, pListPage);
    m_pTable->setHorizontalHeaderLabels({QStringLiteral("件号"), QStringLiteral("时间"), QStringLiteral("结果"), QStringLiteral("时延")});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pTable->setShowGrid(false);
    // 20260915 ZJH 真机实测修正（两条）：① 时间列按内容、件号列吃剩余——面板被摆进 2×2 的小格子时时间被挤成"0…"；
    // ② **列宽不能用 ResizeToContents 自动模式**：那种模式下每一次 setItem 都让表头重量整列（O(行数)），200 行 × 4 列
    // 填一遍是 O(n²)——实测一次重摆 15.6 s，主线程"未响应"。改成 Interactive，填完之后 resizeColumnsToContents() 量一次
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(false);
    m_pTable->horizontalHeader()->setHighlightSections(false);
    pListLayout->addWidget(m_pTable, 1);
    m_pTabs->addTab(pListPage, QStringLiteral("最近"));

    m_pWall = new QListWidget(this);
    m_pWall->setViewMode(QListView::IconMode);
    m_pWall->setIconSize(QSize(160, 120));
    m_pWall->setResizeMode(QListView::Adjust);
    m_pWall->setMovement(QListView::Static);
    m_pWall->setSpacing(6);
    m_pWall->setWordWrap(true);
    m_pTabs->addTab(m_pWall, QStringLiteral("NG 墙"));
    pSplit->addWidget(m_pTabs);

    // ---- 右：回看 ----
    auto* pRight = new QWidget(this);
    auto* pRightLayout = new QVBoxLayout(pRight);
    pRightLayout->setContentsMargins(0, 0, 0, 0);
    m_pCaption = new QLabel(QStringLiteral("点一件回看"), pRight);
    m_pImage = new QLabel(pRight);
    m_pImage->setMinimumSize(96, 72);   // 20260915 ZJH 小格子里也摆得下（图按可用大小缩放，最小只是别缩成一条缝）
    m_pImage->setAlignment(Qt::AlignCenter);
    m_pImage->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_pChecks = new CheckItemTable(pRight);
    pRightLayout->addWidget(m_pCaption);
    pRightLayout->addWidget(m_pImage, 2);
    pRightLayout->addWidget(m_pChecks, 1);
    pSplit->addWidget(pRight);
    pSplit->setStretchFactor(0, 1);
    pSplit->setStretchFactor(1, 1);
    pLayout->addWidget(pSplit);

    m_pRebuildTimer = new QTimer(this);
    m_pRebuildTimer->setSingleShot(true);
    m_pRebuildTimer->setInterval(300);
    connect(m_pRebuildTimer, &QTimer::timeout, this, &HistoryPanel::rebuild);
    connect(m_pOnlyNg, &QCheckBox::toggled, this, [this](bool) { rebuild(); });
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, [this] {
        const QList<QTableWidgetItem*> lst = m_pTable->selectedItems();
        if (lst.isEmpty()) return;
        const QTableWidgetItem* pItem = m_pTable->item(lst.first()->row(), kColPart);
        if (pItem) showEntry(pItem->data(Qt::UserRole).toString(), pItem->data(Qt::UserRole + 1).toULongLong());
    });
    connect(m_pWall, &QListWidget::itemClicked, this, [this](QListWidgetItem* pItem) {
        if (pItem) showEntry(pItem->data(Qt::UserRole).toString(), pItem->data(Qt::UserRole + 1).toULongLong());
    });
    rebuild();
}

void HistoryPanel::setStore(HistoryStore* pStore) {
    if (m_pStore) disconnect(m_pStore, nullptr, this, nullptr);
    m_pStore = pStore;
    if (m_pStore) connect(m_pStore, &HistoryStore::changed, this, &HistoryPanel::scheduleRebuild);
    rebuild();
}

void HistoryPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    rebuild();   // 藏着的时候没重摆，露出来先补一次
}

void HistoryPanel::scheduleRebuild() {
    if (!isVisible()) return;                       // 看不见的面板不白摆
    if (!m_pRebuildTimer->isActive()) m_pRebuildTimer->start();   // 300 ms 内的多条合并成一次
}

void HistoryPanel::rebuild() {
    QElapsedTimer timer;
    timer.start();
    const ThemeTokens& t = Theme::instance().tokens();
    const QVector<HistoryEntry> vec = m_pStore ? (m_pOnlyNg->isChecked() ? m_pStore->ngEntries() : m_pStore->entries()) : QVector<HistoryEntry>{};
    {
        const QSignalBlocker blocker(m_pTable);
        m_pTable->setUpdatesEnabled(false);   // 填表期间不重绘；列宽在填完后量一次（见构造函数里的注释）
        m_pTable->setRowCount(static_cast<int>(vec.size()));
        int nSelect = -1;
        for (int i = 0; i < vec.size(); ++i) {
            const HistoryEntry& e = vec[i];
            auto* pPart = new QTableWidgetItem(partText(e));
            pPart->setData(Qt::UserRole, e.strStation);
            pPart->setData(Qt::UserRole + 1, QVariant::fromValue(e.nRunSeq));
            auto* pTime = new QTableWidgetItem(QDateTime::fromMSecsSinceEpoch(e.nTsMs).toString(QStringLiteral("HH:mm:ss.zzz")));
            auto* pResult = new QTableWidgetItem(resultText(e));
            pResult->setTextAlignment(Qt::AlignCenter);
            pResult->setForeground(e.bAborted ? t.colorTextDim : (e.bOk ? t.colorOkText : t.colorNgText));
            auto* pLat = new QTableWidgetItem(QStringLiteral("%1 ms").arg(e.nLatencyUs / 1000.0, 0, 'f', 1));
            pLat->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_pTable->setItem(i, kColPart, pPart);
            m_pTable->setItem(i, kColTime, pTime);
            m_pTable->setItem(i, kColResult, pResult);
            m_pTable->setItem(i, kColLatency, pLat);
            if (e.strStation == m_strShownStation && e.nRunSeq == m_nShownSeq) nSelect = i;
        }
        m_pTable->clearSelection();
        if (nSelect >= 0) m_pTable->selectRow(nSelect);
        m_pTable->resizeColumnsToContents();   // 一次性量列宽（O(n)），件号列随后吃剩余
        m_pTable->horizontalHeader()->setSectionResizeMode(kColPart, QHeaderView::Stretch);
        m_pTable->setUpdatesEnabled(true);
    }
    // ---- NG 墙 ----
    {
        const QSignalBlocker blocker(m_pWall);
        m_pWall->setUpdatesEnabled(false);   // IconMode + Adjust 每加一项都重排，先关重绘
        m_pWall->clear();
        const QVector<HistoryEntry> vecNg = m_pStore ? m_pStore->ngEntries() : QVector<HistoryEntry>{};
        for (const HistoryEntry& e : vecNg) {
            auto* pItem = new QListWidgetItem(m_pWall);
            pItem->setIcon(e.imgThumb.isNull() ? QIcon() : QIcon(QPixmap::fromImage(e.imgThumb)));
            pItem->setText(QStringLiteral("%1\n%2").arg(partText(e), QDateTime::fromMSecsSinceEpoch(e.nTsMs).toString(QStringLiteral("HH:mm:ss"))));
            pItem->setData(Qt::UserRole, e.strStation);
            pItem->setData(Qt::UserRole + 1, QVariant::fromValue(e.nRunSeq));
            pItem->setToolTip(QStringLiteral("工位 %1 · 运行序号 %2").arg(e.strStation).arg(e.nRunSeq));
        }
        m_pWall->setUpdatesEnabled(true);
    }
    m_pTabs->setTabText(0, QStringLiteral("最近 %1 件").arg(m_pStore ? m_pStore->size() : 0));
    if (timer.elapsed() > 100) QZ_LOGW("HistoryPanel", QStringLiteral("重摆耗时 %1 ms（%2 行）").arg(timer.elapsed()).arg(vec.size()));
    m_pTabs->setTabText(1, QStringLiteral("NG 墙 %1").arg(m_pStore ? m_pStore->ngEntries().size() : 0));
}

void HistoryPanel::showEntry(const QString& strStation, quint64 nRunSeq) {
    if (!m_pStore) return;
    const HistoryEntry* pEntry = m_pStore->find(strStation, nRunSeq);
    if (!pEntry) { m_pCaption->setText(QStringLiteral("这一件已经不在最近的台账里")); return; }
    m_strShownStation = strStation;
    m_nShownSeq = nRunSeq;
    const QImage& img = pEntry->imgPreview.isNull() ? pEntry->imgThumb : pEntry->imgPreview;
    if (img.isNull()) {
        m_pImage->setPixmap(QPixmap());
        m_pImage->setText(QStringLiteral("这一件没留图（OK 件按节流留图，NG 件都留）"));
    } else {
        m_pImage->setText(QString());
        m_pImage->setPixmap(QPixmap::fromImage(img).scaled(m_pImage->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
    }
    m_pCaption->setText(QStringLiteral("件号 %1 · %2 · %3 · 时延 %4 ms")
                            .arg(partText(*pEntry), QDateTime::fromMSecsSinceEpoch(pEntry->nTsMs).toString(QStringLiteral("HH:mm:ss.zzz")),
                                 resultText(*pEntry))
                            .arg(pEntry->nLatencyUs / 1000.0, 0, 'f', 1));
    m_pChecks->setContent(pEntry->pDisplay ? pEntry->pDisplay->items : QVector<abi::CheckItem>{}, nodeErrorsOf(pEntry->pDisplay.get()));
}

}
