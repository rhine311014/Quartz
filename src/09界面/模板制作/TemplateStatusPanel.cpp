// 20261011 ZJH Q3-T5 模板状态面板（见头文件）
#include "TemplateStatusPanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "DotIcon.h"      // dotIcon：行首语气圆点（选中行会把文字色换成高亮色，圆点不会）
#include "ElidedChip.h"   // 会让路的 chip：没有行 / 没接上时的说明
#include "TemplateStatusService.h"   // 20261015 ZJH Q12c-T3 模板状态服务（后台读版本库）
#include "Theme.h"        // 主题令牌：红 / 琥珀 / 绿 / 正文色

#include <QHeaderView>    // 列宽：名字与状态吃剩下的宽、版本定宽（不逐项量内容）
#include <QLabel>
#include <QTimer>         // 5 s 重算、300 ms 合并重涂
#include <QTreeWidget>    // 表
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

constexpr int kPollMs = 5000;      // 20261011 ZJH 上屏时重算行的间隔（读版本库，不宜太勤）
constexpr int kRepaintMs = 300;    // 20261011 ZJH 连续失败数变了之后合并重涂的延迟（记录再密也不每件重涂）
constexpr int kVersionColW = 72;   // 20261011 ZJH 版本列定宽

}  // namespace

TemplateStatusPanel::TemplateStatusPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    auto* pTitle = new QLabel(tr("模板状态"), this);   // 20261011 ZJH 面板标题
    QFont f = pTitle->font();
    f.setBold(true);
    pTitle->setFont(f);
    pLay->addWidget(pTitle);
    m_pHint = new ElidedChip(this);   // 20261011 ZJH 没有行 / 没接上时的说明（会让路，不撑宽）
    pLay->addWidget(m_pHint);
    m_pTree = new QTreeWidget(this);
    m_pTree->setColumnCount(3);
    m_pTree->setHeaderLabels({tr("条目"), tr("版本"), tr("状态")});
    m_pTree->setRootIsDecorated(false);
    m_pTree->setUniformRowHeights(true);
    m_pTree->header()->setStretchLastSection(false);
    m_pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);   // 20261011 ZJH 条目吃剩下的宽
    m_pTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);     // 20261011 ZJH 版本定宽（不逐项量内容：200 行重摆的老坑）
    m_pTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);   // 20261011 ZJH 状态与条目分剩下的宽
    m_pTree->setColumnWidth(1, kVersionColW);
    m_pTree->setTextElideMode(Qt::ElideRight);   // 20261011 ZJH 长句省略（悬停看全文）
    pLay->addWidget(m_pTree, 1);
    // 20261011 ZJH 双击一行：对这个工位「改模板」（组标题行没有数据，不发）
    connect(m_pTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem) {
        const int nRow = static_cast<int>(m_vecItems.indexOf(pItem));
        if (nRow < 0 || nRow >= m_vecRows.size()) return;
        emit editRequested(m_vecRows.at(nRow).strStation, m_vecRows.at(nRow).strNode);
    });
    m_pPoll = new QTimer(this);   // 20261011 ZJH 上屏时每 5 s 重算
    m_pPoll->setInterval(kPollMs);
    connect(m_pPoll, &QTimer::timeout, this, &TemplateStatusPanel::refreshNow);
    m_pRepaint = new QTimer(this);   // 20261011 ZJH 合并重涂
    m_pRepaint->setSingleShot(true);
    m_pRepaint->setInterval(kRepaintMs);
    connect(m_pRepaint, &QTimer::timeout, this, &TemplateStatusPanel::repaintRows);
    connect(&Theme::instance(), &Theme::changed, this, &TemplateStatusPanel::repaintRows);   // 20261011 ZJH 换主题重涂颜色
    m_pHint->setChipText(tr("没接上：模板状态的来源还没给"));
    m_pTree->hide();
}

void TemplateStatusPanel::setStreakFn(StreakFn fn) {
    m_fnStreak = std::move(fn);   // 20261011 ZJH 记下
    repaintRows();
}

void TemplateStatusPanel::setService(TemplateStatusService* pService) {
    if (m_pService) disconnect(m_pService, nullptr, this, nullptr);   // 20261015 ZJH 换服务：旧的不再叫醒本面板
    m_pService = pService;   // 20261015 ZJH 记下（QPointer）
    if (m_pService) connect(m_pService, &TemplateStatusService::rowsReady, this, &TemplateStatusPanel::onServiceRows);   // 20261015 ZJH 新的一份到了再重建
    if (m_pService) connect(m_pService, &TemplateStatusService::readSlow, this, [this] {   // 20261015 ZJH Q12c 评审 A-M9：读得慢——写明（没上屏不管）
        if (isVisible() && !m_vecRows.isEmpty()) applySlowHint();
    });
    if (!isVisible()) return;   // 20261015 ZJH 没上屏：上屏时自己取
    if (m_pService) onServiceRows();   // 20261015 ZJH 上着屏：先画服务手上那份（还没有就写「读取中」）
    refreshNow();                      // 20261015 ZJH 再要一份新的
}

void TemplateStatusPanel::onServiceRows() {
    if (!m_pService || !isVisible()) return;   // 20261015 ZJH 没接服务 / 没上屏：不重建（上屏时 showEvent 会取）
    m_vecRows = m_pService->rows();            // 20261015 ZJH 服务手上那份（还没交过 = 空，rebuild 写「读取中」）
    rebuild();                                 // 20261015 ZJH 按签名：结构没变只重写字
}

void TemplateStatusPanel::refreshNow() {
    if (m_pService) {   // 20261015 ZJH Q12c-T3 只要一份新的（后台读；到了 onServiceRows 再重建），界面线程不碰盘
        m_pService->request();
        return;
    }
    m_vecRows.clear();   // 20261011 ZJH 没接上：如实说
    m_strSig.clear();
    rebuild();
}

void TemplateStatusPanel::noteStreaksChanged() {
    if (!isVisible()) return;                       // 20261011 ZJH 没上屏：不涂（20261015 ZJH 上屏时 showEvent 取服务手上那份重建，重建里按最新的数涂）
    if (!m_pRepaint->isActive()) m_pRepaint->start();   // 20261011 ZJH 合并：300 ms 内多件只涂一次
}

void TemplateStatusPanel::rebuild() {
    // 20261011 ZJH 行结构签名：组、工位、节点、显示文字（版本与回测变了只重写字，不重建表项）
    QStringList lstSig;
    for (const TemplateStatusRow& r : m_vecRows) lstSig << r.strGroupKey + QLatin1Char('|') + r.strStation + QLatin1Char('|') + r.strNode + QLatin1Char('|') + r.strLabel;
    const QString strSig = lstSig.join(QLatin1Char('\n'));
    if (strSig != m_strSig || m_vecItems.size() != m_vecRows.size()) {   // 20261011 ZJH 结构变了：重建
        m_strSig = strSig;
        m_pTree->clear();
        m_vecItems.clear();
        QTreeWidgetItem* pGroup = nullptr;   // 20261011 ZJH 当前组标题行
        QString strGroupKey;
        const bool bGroups = [this] {        // 20261011 ZJH 只有一组时不出组标题（省一行）
            for (const TemplateStatusRow& r : m_vecRows) {
                if (r.strGroupKey != m_vecRows.first().strGroupKey) return true;
            }
            return false;
        }();
        m_pTree->setRootIsDecorated(false);
        for (const TemplateStatusRow& r : m_vecRows) {
            if (bGroups && (!pGroup || r.strGroupKey != strGroupKey)) {   // 20261011 ZJH 换组：一行组标题（不可选）
                pGroup = new QTreeWidgetItem(m_pTree, QStringList{r.strGroup});
                pGroup->setFlags(Qt::ItemIsEnabled);
                QFont f = pGroup->font(0);
                f.setBold(true);
                pGroup->setFont(0, f);
                pGroup->setFirstColumnSpanned(true);
                strGroupKey = r.strGroupKey;
            }
            auto* pItem = bGroups ? new QTreeWidgetItem(pGroup) : new QTreeWidgetItem(m_pTree);
            m_vecItems.push_back(pItem);
        }
        if (bGroups) m_pTree->expandAll();
    }
    // 20261011 ZJH 空 / 没接上：说明顶上，表藏起
    if (m_vecRows.isEmpty()) {
        QString strHint;   // 20261015 ZJH Q12c-T3 说明：没接服务 = 没接上；接了看它交过没有
        if (!m_pService) {
            strHint = tr("没接上：模板状态的来源还没给");
        } else {
            strHint = m_pService->hasRows() ? tr("方案里没有要训练的模板") : tr("读取中…");
        }
        m_pHint->setChipText(strHint);
        m_pHint->show();
        m_pTree->hide();
        return;
    }
    m_pTree->show();
    applySlowHint();   // 20261015 ZJH Q12c 评审 A-M9：有行时说明只用来写「读得慢」（读回来重建时收起）
    repaintRows();
}

void TemplateStatusPanel::applySlowHint() {
    if (m_pService && m_pService->isReadSlow()) {   // 20261015 ZJH 在读的那次超过门限还没回来：表照摆，上方写明多久了
        const int nSec = static_cast<int>(m_pService->readingForMs() / 1000);   // 20261015 ZJH 读了几秒
        m_pHint->setChipText(tr("版本库读了 %1 秒还没回来（网络盘？）：下面是上次读到的").arg(nSec));
        m_pHint->show();
        return;
    }
    m_pHint->hide();   // 20261015 ZJH 不慢：收起
}

void TemplateStatusPanel::repaintRows() {
    for (int i = 0; i < m_vecRows.size() && i < m_vecItems.size(); ++i) {   // 20261011 ZJH 逐行：连续失败数现取
        m_vecRows[i].nFailStreak = m_fnStreak ? m_fnStreak(m_vecRows.at(i).strStation, m_vecRows.at(i).strNode) : 0;
        applyRowLook(i);
    }
}

void TemplateStatusPanel::applyRowLook(int nRow) {
    const TemplateStatusRow& r = m_vecRows.at(nRow);   // 20261011 ZJH 这一行
    QTreeWidgetItem* pItem = m_vecItems.at(nRow);
    const bool bAlarm = r.nFailStreak >= TemplateFailTracker::kAlarmStreak;   // 20261011 ZJH 连续没找到到门限
    const bool bWarn = !bAlarm && (r.bBacktestFailed || r.bProblem);          // 20261011 ZJH 回测未过 / 要人看一眼
    // 20261011 ZJH 状态列：到门限写「连续 N 件没找到」，否则最近回测一句
    const QString strState = bAlarm ? tr("连续 %1 件没找到").arg(r.nFailStreak) : r.strBacktest;
    pItem->setText(0, r.strLabel);
    pItem->setText(1, r.strVersion);
    pItem->setText(2, strState);
    pItem->setToolTip(0, QStringLiteral("%1 / %2").arg(r.strStation, r.strNode));   // i18n: skip（工位 / 节点）
    pItem->setToolTip(1, r.strVersion);
    pItem->setToolTip(2, strState);
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 当前主题
    const QColor col = bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorText);
    for (int c = 0; c < 3; ++c) pItem->setForeground(c, col);   // 20261011 ZJH 整行一个颜色
    pItem->setData(0, Qt::UserRole, bAlarm ? 2 : (bWarn ? 1 : 0));   // 20261011 ZJH 用例读：2 红、1 琥珀、0 正常
    // 20261011 ZJH 行首圆点：选中行的字色会被换成高亮色，圆点不会
    const QColor colDot = bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorOkText);
    pItem->setIcon(0, dotIcon(colDot, devicePixelRatioF()));
}

int TemplateStatusPanel::rowCount() const { return static_cast<int>(m_vecItems.size()); }

QString TemplateStatusPanel::rowText(int nRow) const {
    if (nRow < 0 || nRow >= m_vecItems.size()) return QString();   // 20261011 ZJH 越界：空
    const QTreeWidgetItem* p = m_vecItems.at(nRow);
    return QStringLiteral("%1 | %2 | %3").arg(p->text(0), p->text(1), p->text(2));   // i18n: skip（用例读）
}

bool TemplateStatusPanel::rowAlarm(int nRow) const {
    return nRow >= 0 && nRow < m_vecItems.size() && m_vecItems.at(nRow)->data(0, Qt::UserRole).toInt() == 2;
}

bool TemplateStatusPanel::rowWarn(int nRow) const {
    return nRow >= 0 && nRow < m_vecItems.size() && m_vecItems.at(nRow)->data(0, Qt::UserRole).toInt() == 1;
}

QString TemplateStatusPanel::hintText() const {
    return m_pHint->isHidden() ? QString() : m_pHint->chipText();   // 20261015 ZJH 没露出 = 空
}

bool TemplateStatusPanel::activateRow(int nRow) {
    if (nRow < 0 || nRow >= m_vecItems.size()) return false;   // 20261011 ZJH 越界
    emit m_pTree->itemDoubleClicked(m_vecItems.at(nRow), 0);    // 20261011 ZJH 与双击同一条路
    return true;
}

void TemplateStatusPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    if (m_pService) onServiceRows();   // 20261015 ZJH Q12c-T3 接了服务：先画它手上那份（宿主说「模板改了」时没上屏的也读过，多半已是新的）
    refreshNow();       // 20261011 ZJH 上屏：立刻算一次（20261015 ZJH 接了服务 = 要一份新的）
    m_pPoll->start();   // 20261011 ZJH 开始每 5 s
}

void TemplateStatusPanel::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pPoll->stop();      // 20261011 ZJH 下屏不算
    m_pRepaint->stop();
}

}  // namespace quartz::ui
