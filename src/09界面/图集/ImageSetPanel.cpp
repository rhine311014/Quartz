// 20260915 ZJH M3-T3：图集面板（见 ImageSetPanel.h 头注）
#include "ImageSetPanel.h"
#include "AppSettings.h"   // 20260915 ZJH 记住上次的图集目录
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌

#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kColFile = 0, kColHint = 1, kColNow = 2, kColUs = 3, kColChange = 4;
QString hintText(int nHint) { return nHint < 0 ? QStringLiteral("—") : (nHint == 1 ? QStringLiteral("OK") : QStringLiteral("NG")); }
}

ImageSetPanel::ImageSetPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：四周 8 px（原 6，取刻度令牌）
    pLayout->setSpacing(uiTokens().nSpace1);                           // 20261028 ZJH P3-i：各行之间 4 px（刻度令牌）

    auto* pBar = new QHBoxLayout;
    m_pDir = new QLineEdit(this);
    m_pDir->setReadOnly(true);
    m_pDir->setPlaceholderText(tr("图集目录（png/bmp/jpg/tif；子目录 OK/NG 或文件名前缀 OK_/NG_ 当原判定）"));
    m_pPick = new QPushButton(tr("选目录…"), this);
    m_pRun = new QPushButton(tr("模拟运行"), this);
    m_pRun->setEnabled(false);
    m_pProgress = new QLabel(this);
    pBar->addWidget(m_pDir, 1);
    pBar->addWidget(m_pPick);
    pBar->addWidget(m_pRun);
    pBar->addWidget(m_pProgress);
    pLayout->addLayout(pBar);

    m_pTable = new QTableWidget(0, 5, this);
    m_pTable->setHorizontalHeaderLabels({tr("文件"), tr("原判定"), tr("现判定"), tr("耗时"), tr("变化")});
    m_pTable->verticalHeader()->setVisible(false);
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_pTable->setShowGrid(false);
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);   // 同 HistoryPanel 的教训：填完量一次
    m_pTable->horizontalHeader()->setStretchLastSection(false);
    m_pTable->setToolTip(tr("双击一行：拿这张图打开节点设置窗口（工具调整导航）"));
    pLayout->addWidget(m_pTable, 1);
    // 20261028 ZJH P3-g（审核 V12）：还没选图集（或目录里没有图）时，表格位摆空状态，主按钮就是「选目录…」
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH P3-g：空状态（归本面板所有）
    m_pEmpty->setContent(QString::fromLatin1(icons::kFolderOpen), tr("还没有图集"), tr("选一个图集目录，再点「模拟运行」：每张图的原判定与现判定列在这里"));   // 20261028 ZJH 图标 + 标题 + 下一步
    m_pEmpty->setAction(tr("选目录…"), [this] { m_pPick->click(); });   // 20261028 ZJH 同上面那颗「选目录…」（只弹选择框，不删本空状态）
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）
    m_pTable->hide();   // 20261028 ZJH 起始没有图集：先摆空状态（fillRows 按有没有图换）

    m_pSummary = new QLabel(this);   // 20261028 ZJH P3-gi 评审 7：起始不写字——原来那句「选一个图集目录，再点「模拟运行」」空状态的说明已经写了，不说两遍（载入 / 跑完由 loadDirectory 等填）
    m_pSummary->setWordWrap(true);
    pLayout->addWidget(m_pSummary);

    // 20260915 ZJH 上次用过的图集目录直接列出来（只扫目录名，不读像素，代价可忽略）；目录已不在就当没有
    const QString strLast = AppSettings::imageSetDir();
    if (!strLast.isEmpty()) loadDirectory(strLast);
    connect(m_pPick, &QPushButton::clicked, this, &ImageSetPanel::onPickDir);
    connect(m_pRun, &QPushButton::clicked, this, &ImageSetPanel::onRunClicked);
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        if (nRow < 0 || nRow >= m_set.vecEntries.size()) return;
        emit openRequested(m_fnStation ? m_fnStation() : QString(), m_set.vecEntries[nRow].strPath);
    });
}

void ImageSetPanel::setSupport(BatchRunner* pRunner, FlowFn fnFlow, StationFn fnStation) {
    if (m_pRunner) disconnect(m_pRunner, nullptr, this, nullptr);
    m_pRunner = pRunner;
    m_fnFlow = std::move(fnFlow);
    m_fnStation = std::move(fnStation);
    if (m_pRunner) {
        connect(m_pRunner, &BatchRunner::itemDone, this, &ImageSetPanel::onItemDone);
        connect(m_pRunner, &BatchRunner::finished, this, &ImageSetPanel::onFinished);
        connect(m_pRunner, &BatchRunner::progress, this, [this](int nDone, int nTotal) {
            m_pProgress->setText(QStringLiteral("%1 / %2").arg(nDone).arg(nTotal));
        });
    }
    m_pRun->setEnabled(m_pRunner && !m_set.vecEntries.isEmpty());
}

bool ImageSetPanel::loadDirectory(const QString& strDir) {
    QString strErr;
    ImageSet set;
    if (!scanImageSet(strDir, &set, &strErr)) { m_pSummary->setText(strErr); return false; }
    if (!applyIndexJson(&set, &strErr)) m_pSummary->setText(strErr);   // 索引坏了只提示，图照样列
    m_set = set;
    m_vecResults.clear();
    m_pDir->setText(m_set.strDir);
    fillRows();
    int nHinted = 0;
    for (const ImageSetEntry& e : m_set.vecEntries) if (e.nHint >= 0) ++nHinted;
    m_pSummary->setText(m_set.vecEntries.isEmpty() ? tr("这个目录里没有图片")
                                                   : tr("%1 张图，其中 %2 张带原判定；点「模拟运行」对比").arg(m_set.vecEntries.size()).arg(nHinted));
    m_pRun->setEnabled(m_pRunner && !m_set.vecEntries.isEmpty());
    m_pProgress->clear();
    return true;
}

void ImageSetPanel::onPickDir() {
    const QString strDir = QFileDialog::getExistingDirectory(this, tr("选择图集目录"), m_set.strDir);
    if (strDir.isEmpty()) return;
    if (loadDirectory(strDir)) AppSettings::setImageSetDir(strDir);   // 下次打开第 ② 步直接列出来
}

void ImageSetPanel::onRunClicked() {
    if (!m_pRunner) return;
    if (m_pRunner->busy()) { m_pRunner->cancel(); m_pRun->setText(tr("正在停…")); m_pRun->setEnabled(false); return; }
    if (!m_fnFlow || !m_fnStation) return;
    const vision::Flow flow = m_fnFlow();
    if (flow.nodes.isEmpty()) { m_pSummary->setText(tr("当前工位没有流程，先去编辑流程")); return; }
    m_vecResults.clear();
    fillRows();
    if (!m_pRunner->start(flow, m_fnStation(), m_set.vecEntries)) { m_pSummary->setText(tr("执行器正忙，稍后再试")); return; }
    setBusyUi(true);
}

void ImageSetPanel::onItemDone(int nIndex, const BatchItemResult& result) {
    if (nIndex < 0 || nIndex >= m_pTable->rowCount()) return;
    if (m_vecResults.size() <= nIndex) m_vecResults.resize(nIndex + 1);
    m_vecResults[nIndex] = result;
    const ThemeTokens& t = Theme::instance().tokens();
    auto set = [this, nIndex](int nCol, const QString& strText, const QColor& color) {
        auto* pItem = new QTableWidgetItem(strText);
        pItem->setTextAlignment(Qt::AlignCenter);
        pItem->setForeground(color);
        m_pTable->setItem(nIndex, nCol, pItem);
    };
    if (!result.bRan) {
        set(kColNow, tr("失败"), t.colorNgText);
        set(kColUs, QStringLiteral("—"), t.colorTextDim);
        set(kColChange, QStringLiteral("—"), t.colorTextDim);
        m_pTable->item(nIndex, kColNow)->setToolTip(result.strError);
        return;
    }
    set(kColNow, result.bOk ? QStringLiteral("OK") : QStringLiteral("NG"), result.bOk ? t.colorOkText : t.colorNgText);
    set(kColUs, QStringLiteral("%1 ms").arg(result.nUs / 1000.0, 0, 'f', 1), t.colorText);
    if (result.entry.nHint < 0) set(kColChange, QStringLiteral("—"), t.colorTextDim);
    else if ((result.entry.nHint == 1) == result.bOk) set(kColChange, tr("一致"), t.colorTextDim);
    else set(kColChange, tr("误判 %1→%2").arg(hintText(result.entry.nHint), result.bOk ? QStringLiteral("OK") : QStringLiteral("NG")), t.colorNgText);
}

void ImageSetPanel::onFinished(const QVector<BatchItemResult>& vecResults, bool bCancelled) {
    m_vecResults = vecResults;
    setBusyUi(false);
    const BatchSummary s = batchSummaryOf(vecResults);
    QString strText = tr("%1跑了 %2 / %3 张：OK %4，NG %5").arg(bCancelled ? tr("已停止。") : QString()).arg(s.nRan).arg(s.nTotal).arg(s.nOk).arg(s.nNg);
    if (s.nFailed > 0) strText += tr("，读图/执行失败 %1").arg(s.nFailed);
    if (s.nHinted > 0) strText += tr("；带原判定 %1 张，误判 %2 张").arg(s.nHinted).arg(s.nMismatch);
    strText += tr("。改一个参数再跑一遍，看误判数变不变；双击一行去设置窗口调那一张");
    m_pSummary->setText(strText);
    m_pTable->resizeColumnsToContents();
    m_pTable->horizontalHeader()->setSectionResizeMode(kColFile, QHeaderView::Stretch);
}

void ImageSetPanel::fillRows() {
    const ThemeTokens& t = Theme::instance().tokens();
    m_pTable->setUpdatesEnabled(false);
    m_pTable->setRowCount(static_cast<int>(m_set.vecEntries.size()));
    m_pEmpty->setVisible(m_set.vecEntries.isEmpty());   // 20261028 ZJH P3-g：图集里一张图都没有 → 空状态代替表格
    m_pTable->setVisible(!m_set.vecEntries.isEmpty());  // 20261028 ZJH 有图才摆表
    for (int i = 0; i < m_set.vecEntries.size(); ++i) {
        const ImageSetEntry& e = m_set.vecEntries[i];
        auto* pFile = new QTableWidgetItem(e.strName);
        pFile->setToolTip(e.strPath);
        auto* pHint = new QTableWidgetItem(hintText(e.nHint));
        pHint->setTextAlignment(Qt::AlignCenter);
        pHint->setForeground(e.nHint < 0 ? t.colorTextDim : (e.nHint == 1 ? t.colorOkText : t.colorNgText));
        m_pTable->setItem(i, kColFile, pFile);
        m_pTable->setItem(i, kColHint, pHint);
        for (int c : {kColNow, kColUs, kColChange}) {
            auto* p = new QTableWidgetItem(QStringLiteral("—"));
            p->setTextAlignment(Qt::AlignCenter);
            p->setForeground(t.colorTextDim);
            m_pTable->setItem(i, c, p);
        }
    }
    m_pTable->resizeColumnsToContents();
    m_pTable->horizontalHeader()->setSectionResizeMode(kColFile, QHeaderView::Stretch);
    m_pTable->setUpdatesEnabled(true);
}

void ImageSetPanel::setBusyUi(bool bBusy) {
    m_pRun->setText(bBusy ? tr("停止") : tr("模拟运行"));
    m_pRun->setEnabled(bBusy || (m_pRunner && !m_set.vecEntries.isEmpty()));
    m_pPick->setEnabled(!bBusy);
}

}
