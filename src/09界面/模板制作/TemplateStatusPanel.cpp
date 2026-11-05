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

// 20261031 ZJH 构造：标题、说明行、三列表、双击转发与两个定时器，起初写「没接上」
TemplateStatusPanel::TemplateStatusPanel(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);     // 20261031 ZJH 竖排根布局
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLay->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    auto* pTitle = new QLabel(tr("模板状态"), this);   // 20261011 ZJH 面板标题
    QFont f = pTitle->font();                      // 20261031 ZJH 取标题字体
    f.setBold(true);                  // 20261031 ZJH 标题加粗
    pTitle->setFont(f);               // 20261031 ZJH 写回标题字体
    pLay->addWidget(pTitle);          // 20261031 ZJH 标题放最上面
    m_pHint = new ElidedChip(this);   // 20261011 ZJH 没有行 / 没接上时的说明（会让路，不撑宽）
    pLay->addWidget(m_pHint);         // 20261031 ZJH 说明行放标题下面
    m_pTree = new QTreeWidget(this);  // 20261031 ZJH 状态表
    m_pTree->setColumnCount(3);       // 20261031 ZJH 三列：条目、版本、状态
    m_pTree->setHeaderLabels({tr("条目"), tr("版本"), tr("状态")});  // 20261031 ZJH 三列的表头文字
    m_pTree->setRootIsDecorated(false);                        // 20261031 ZJH 平铺表，不画展开符号
    m_pTree->setUniformRowHeights(true);                       // 20261031 ZJH 行高统一，大表滚动更快
    m_pTree->header()->setStretchLastSection(false);                    // 20261031 ZJH 最后一列不自动拉满，由下面的分段模式定宽
    m_pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);   // 20261011 ZJH 条目吃剩下的宽
    m_pTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);     // 20261011 ZJH 版本定宽（不逐项量内容：200 行重摆的老坑）
    m_pTree->header()->setSectionResizeMode(2, QHeaderView::Stretch);   // 20261011 ZJH 状态与条目分剩下的宽
    m_pTree->setColumnWidth(1, kVersionColW);    // 20261031 ZJH 版本列的固定宽度
    m_pTree->setTextElideMode(Qt::ElideRight);   // 20261011 ZJH 长句省略（悬停看全文）
    pLay->addWidget(m_pTree, 1);                 // 20261031 ZJH 表占满剩余高度
    // 20261011 ZJH 双击一行：对这个工位「改模板」（组标题行没有数据，不发）
    connect(m_pTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem) {
        const int nRow = static_cast<int>(m_vecItems.indexOf(pItem));  // 20261031 ZJH 双击的是第几条数据行，组标题行找不到为负
        if (nRow < 0 || nRow >= m_vecRows.size()) return;              // 20261031 ZJH 组标题行或越界：不发
        emit editRequested(m_vecRows.at(nRow).strStation, m_vecRows.at(nRow).strNode);  // 20261031 ZJH 发给宿主：去这个工位改这个节点的模板
    });
    m_pPoll = new QTimer(this);   // 20261011 ZJH 上屏时每 5 s 重算
    m_pPoll->setInterval(kPollMs);   // 20261031 ZJH 每 5 秒一拍
    connect(m_pPoll, &QTimer::timeout, this, &TemplateStatusPanel::refreshNow);  // 20261031 ZJH 到点向服务要一份新的
    m_pRepaint = new QTimer(this);   // 20261011 ZJH 合并重涂
    m_pRepaint->setSingleShot(true);  // 20261031 ZJH 单发：合并期间只涂一次
    m_pRepaint->setInterval(kRepaintMs);  // 20261031 ZJH 合并窗口 300 毫秒
    connect(m_pRepaint, &QTimer::timeout, this, &TemplateStatusPanel::repaintRows);          // 20261031 ZJH 到点重涂各行
    connect(&Theme::instance(), &Theme::changed, this, &TemplateStatusPanel::repaintRows);   // 20261011 ZJH 换主题重涂颜色
    m_pHint->setChipText(tr("没接上：模板状态的来源还没给"));  // 20261031 ZJH 还没接服务：先写「没接上」
    m_pTree->hide();  // 20261031 ZJH 表先藏起，有行再露
}

// 20261031 ZJH 接上连续失败计数的来源，空表示全按 0
void TemplateStatusPanel::setStreakFn(StreakFn fn) {
    m_fnStreak = std::move(fn);   // 20261011 ZJH 记下
    repaintRows();                // 20261031 ZJH 当场按新来源重涂
}

// 20261031 ZJH 接上模板状态服务：换掉旧连接、接新的两个信号，上着屏就先画手上那份再要新的
void TemplateStatusPanel::setService(TemplateStatusService* pService) {
    if (m_pService) disconnect(m_pService, nullptr, this, nullptr);   // 20261015 ZJH 换服务：旧的不再叫醒本面板
    m_pService = pService;   // 20261015 ZJH 记下（QPointer）
    if (m_pService) connect(m_pService, &TemplateStatusService::rowsReady, this, &TemplateStatusPanel::onServiceRows);   // 20261015 ZJH 新的一份到了再重建
    if (m_pService) connect(m_pService, &TemplateStatusService::readSlow, this, [this] {   // 20261015 ZJH Q12c 评审 A-M9：读得慢——写明（没上屏不管）
        if (isVisible() && !m_vecRows.isEmpty()) applySlowHint();  // 20261031 ZJH 上着屏且已有行才写明读得慢
    });
    if (!isVisible()) return;   // 20261015 ZJH 没上屏：上屏时自己取
    if (m_pService) onServiceRows();   // 20261015 ZJH 上着屏：先画服务手上那份（还没有就写「读取中」）
    refreshNow();                      // 20261015 ZJH 再要一份新的
}

// 20261031 ZJH 服务交来新的一份：上着屏才取来重建
void TemplateStatusPanel::onServiceRows() {
    if (!m_pService || !isVisible()) return;   // 20261015 ZJH 没接服务 / 没上屏：不重建（上屏时 showEvent 会取）
    m_vecRows = m_pService->rows();            // 20261015 ZJH 服务手上那份（还没交过 = 空，rebuild 写「读取中」）
    rebuild();                                 // 20261015 ZJH 按签名：结构没变只重写字
}

// 20261031 ZJH 要一份新的状态行：接了服务就交给它后台读
void TemplateStatusPanel::refreshNow() {
    if (m_pService) {   // 20261015 ZJH Q12c-T3 只要一份新的（后台读；到了 onServiceRows 再重建），界面线程不碰盘
        m_pService->request();  // 20261031 ZJH 向服务要一份，到了再重建
        return;                 // 20261031 ZJH 不在界面线程读盘
    }
    m_vecRows.clear();   // 20261011 ZJH 没接上：如实说
    m_strSig.clear();    // 20261031 ZJH 清签名，强制重建
    rebuild();           // 20261031 ZJH 重建成「没接上」
}

// 20261031 ZJH 连续失败数变了：上着屏时合并到下一次重涂
void TemplateStatusPanel::noteStreaksChanged() {
    if (!isVisible()) return;                       // 20261011 ZJH 没上屏：不涂（20261015 ZJH 上屏时 showEvent 取服务手上那份重建，重建里按最新的数涂）
    if (!m_pRepaint->isActive()) m_pRepaint->start();   // 20261011 ZJH 合并：300 ms 内多件只涂一次
}

// 20261031 ZJH 重建表：行结构没变只重写字，变了才清表重建，没有行时写说明
void TemplateStatusPanel::rebuild() {
    // 20261011 ZJH 行结构签名：组、工位、节点、显示文字（版本与回测变了只重写字，不重建表项）
    QStringList lstSig;
    for (const TemplateStatusRow& r : m_vecRows) lstSig << r.strGroupKey + QLatin1Char('|') + r.strStation + QLatin1Char('|') + r.strNode + QLatin1Char('|') + r.strLabel;  // 20261031 ZJH 每行签名：组键、工位、节点、显示文字
    const QString strSig = lstSig.join(QLatin1Char('\n'));               // 20261031 ZJH 拼成整表签名
    if (strSig != m_strSig || m_vecItems.size() != m_vecRows.size()) {   // 20261011 ZJH 结构变了：重建
        m_strSig = strSig;                   // 20261031 ZJH 记下新签名
        m_pTree->clear();                    // 20261031 ZJH 清空表
        m_vecItems.clear();                  // 20261031 ZJH 表项指针跟着清空
        QTreeWidgetItem* pGroup = nullptr;   // 20261011 ZJH 当前组标题行
        QString strGroupKey;                 // 20261031 ZJH 当前组的键，换组时出组标题
        const bool bGroups = [this] {        // 20261011 ZJH 只有一组时不出组标题（省一行）
            for (const TemplateStatusRow& r : m_vecRows) {  // 20261031 ZJH 逐行看分组键
                if (r.strGroupKey != m_vecRows.first().strGroupKey) return true;  // 20261031 ZJH 有不同组：要出组标题
            }
            return false;  // 20261031 ZJH 全是同一组：不出
        }();
        m_pTree->setRootIsDecorated(false);  // 20261031 ZJH 平铺，不画展开符号
        for (const TemplateStatusRow& r : m_vecRows) {                    // 20261031 ZJH 逐行建表项
            if (bGroups && (!pGroup || r.strGroupKey != strGroupKey)) {   // 20261011 ZJH 换组：一行组标题（不可选）
                pGroup = new QTreeWidgetItem(m_pTree, QStringList{r.strGroup});  // 20261031 ZJH 组标题行，只写在第一列
                pGroup->setFlags(Qt::ItemIsEnabled);                      // 20261031 ZJH 只启用不可选
                QFont f = pGroup->font(0);  // 20261031 ZJH 取组标题字体
                f.setBold(true);            // 20261031 ZJH 组标题加粗
                pGroup->setFont(0, f);      // 20261031 ZJH 写回字体
                pGroup->setFirstColumnSpanned(true);  // 20261031 ZJH 组标题跨满三列
                strGroupKey = r.strGroupKey;          // 20261031 ZJH 记下当前组
            }
            auto* pItem = bGroups ? new QTreeWidgetItem(pGroup) : new QTreeWidgetItem(m_pTree);  // 20261031 ZJH 有组就挂在组下，否则挂在表根
            m_vecItems.push_back(pItem);              // 20261031 ZJH 记下表项，与行一一对应
        }
        if (bGroups) m_pTree->expandAll();            // 20261031 ZJH 有组时全部展开
    }
    // 20261011 ZJH 空 / 没接上：说明顶上，表藏起
    if (m_vecRows.isEmpty()) {
        QString strHint;   // 20261015 ZJH Q12c-T3 说明：没接服务 = 没接上；接了看它交过没有
        if (!m_pService) {  // 20261031 ZJH 没接服务
            strHint = tr("没接上：模板状态的来源还没给");  // 20261031 ZJH 说没接上
        } else {            // 20261031 ZJH 接了服务
            strHint = m_pService->hasRows() ? tr("方案里没有要训练的模板") : tr("读取中…");  // 20261031 ZJH 交过结果仍是空：方案里没有模板，没交过：读取中
        }
        m_pHint->setChipText(strHint);  // 20261031 ZJH 写说明
        m_pHint->show();                // 20261031 ZJH 露出说明
        m_pTree->hide();                // 20261031 ZJH 藏起表
        return;        // 20261031 ZJH 空表不再往下涂
    }
    m_pTree->show();   // 20261031 ZJH 有行：露出表
    applySlowHint();   // 20261015 ZJH Q12c 评审 A-M9：有行时说明只用来写「读得慢」（读回来重建时收起）
    repaintRows();     // 20261031 ZJH 按最新连续失败数涂各行
}

// 20261031 ZJH 有行时：服务读得慢就在表上方写明读了多久，否则收起说明
void TemplateStatusPanel::applySlowHint() {
    if (m_pService && m_pService->isReadSlow()) {   // 20261015 ZJH 在读的那次超过门限还没回来：表照摆，上方写明多久了
        const int nSec = static_cast<int>(m_pService->readingForMs() / 1000);   // 20261015 ZJH 读了几秒
        m_pHint->setChipText(tr("版本库读了 %1 秒还没回来（网络盘？）：下面是上次读到的").arg(nSec));    // 20261031 ZJH 写明读了几秒、下面是上次读到的
        m_pHint->show();  // 20261031 ZJH 露出说明
        return;           // 20261031 ZJH 不再收起
    }
    m_pHint->hide();   // 20261015 ZJH 不慢：收起
}

// 20261031 ZJH 逐行现取连续失败数并重涂字与颜色
void TemplateStatusPanel::repaintRows() {
    for (int i = 0; i < m_vecRows.size() && i < m_vecItems.size(); ++i) {   // 20261011 ZJH 逐行：连续失败数现取
        m_vecRows[i].nFailStreak = m_fnStreak ? m_fnStreak(m_vecRows.at(i).strStation, m_vecRows.at(i).strNode) : 0;  // 20261031 ZJH 有计数来源就现取，没有按 0
        applyRowLook(i);  // 20261031 ZJH 涂这一行
    }
}

// 20261031 ZJH 涂一行：三列文字、悬停全文、颜色与行首圆点
void TemplateStatusPanel::applyRowLook(int nRow) {
    const TemplateStatusRow& r = m_vecRows.at(nRow);   // 20261011 ZJH 这一行
    QTreeWidgetItem* pItem = m_vecItems.at(nRow);      // 20261031 ZJH 这一行的表项
    const bool bAlarm = r.nFailStreak >= TemplateFailTracker::kAlarmStreak;   // 20261011 ZJH 连续没找到到门限
    const bool bWarn = !bAlarm && (r.bBacktestFailed || r.bProblem);          // 20261011 ZJH 回测未过 / 要人看一眼
    // 20261011 ZJH 状态列：到门限写「连续 N 件没找到」，否则最近回测一句
    const QString strState = bAlarm ? tr("连续 %1 件没找到").arg(r.nFailStreak) : r.strBacktest;
    pItem->setText(0, r.strLabel);  // 20261031 ZJH 第一列：条目名
    pItem->setText(1, r.strVersion);  // 20261031 ZJH 第二列：版本
    pItem->setText(2, strState);      // 20261031 ZJH 第三列：状态句
    pItem->setToolTip(0, QStringLiteral("%1 / %2").arg(r.strStation, r.strNode));   // i18n: skip（工位 / 节点）
    pItem->setToolTip(1, r.strVersion);                  // 20261031 ZJH 版本列悬停看全文
    pItem->setToolTip(2, strState);                      // 20261031 ZJH 状态列悬停看全文
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 当前主题
    const QColor col = bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorText);  // 20261031 ZJH 到门限用坏消息色，要人看用警示色，否则正文色
    for (int c = 0; c < 3; ++c) pItem->setForeground(c, col);   // 20261011 ZJH 整行一个颜色
    pItem->setData(0, Qt::UserRole, bAlarm ? 2 : (bWarn ? 1 : 0));   // 20261011 ZJH 用例读：2 红、1 琥珀、0 正常
    // 20261011 ZJH 行首圆点：选中行的字色会被换成高亮色，圆点不会
    const QColor colDot = bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorOkText);
    pItem->setIcon(0, dotIcon(colDot, devicePixelRatioF()));         // 20261031 ZJH 按控件自己的像素比画圆点图标
}

// 20261031 ZJH 数据行数，不含组标题
int TemplateStatusPanel::rowCount() const { return static_cast<int>(m_vecItems.size()); }

// 20261031 ZJH 一行三列用竖线连起来，供用例读
QString TemplateStatusPanel::rowText(int nRow) const {
    if (nRow < 0 || nRow >= m_vecItems.size()) return QString();   // 20261011 ZJH 越界：空
    const QTreeWidgetItem* p = m_vecItems.at(nRow);                // 20261031 ZJH 这一行的表项
    return QStringLiteral("%1 | %2 | %3").arg(p->text(0), p->text(1), p->text(2));   // i18n: skip（用例读）
}

// 20261031 ZJH 这一行是否整行标红
bool TemplateStatusPanel::rowAlarm(int nRow) const {
    return nRow >= 0 && nRow < m_vecItems.size() && m_vecItems.at(nRow)->data(0, Qt::UserRole).toInt() == 2;  // 20261031 ZJH 越界为假，否则看记下的语气是不是 2
}

// 20261031 ZJH 这一行是否标成琥珀
bool TemplateStatusPanel::rowWarn(int nRow) const {
    return nRow >= 0 && nRow < m_vecItems.size() && m_vecItems.at(nRow)->data(0, Qt::UserRole).toInt() == 1;  // 20261031 ZJH 越界为假，否则看记下的语气是不是 1
}

// 20261031 ZJH 表上方说明的文字，没露出时为空
QString TemplateStatusPanel::hintText() const {
    return m_pHint->isHidden() ? QString() : m_pHint->chipText();   // 20261015 ZJH 没露出 = 空
}

// 20261031 ZJH 让用例按行触发，与双击走同一条路，越界返回假
bool TemplateStatusPanel::activateRow(int nRow) {
    if (nRow < 0 || nRow >= m_vecItems.size()) return false;   // 20261011 ZJH 越界
    emit m_pTree->itemDoubleClicked(m_vecItems.at(nRow), 0);    // 20261011 ZJH 与双击同一条路
    return true;  // 20261031 ZJH 已触发
}

// 20261031 ZJH 上屏：先画服务手上那份，再要一份新的并开始每 5 秒轮询
void TemplateStatusPanel::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);        // 20261031 ZJH 先走基类
    if (m_pService) onServiceRows();   // 20261015 ZJH Q12c-T3 接了服务：先画它手上那份（宿主说「模板改了」时没上屏的也读过，多半已是新的）
    refreshNow();       // 20261011 ZJH 上屏：立刻算一次（20261015 ZJH 接了服务 = 要一份新的）
    m_pPoll->start();   // 20261011 ZJH 开始每 5 s
}

// 20261031 ZJH 下屏：停轮询与合并重涂
void TemplateStatusPanel::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 先走基类
    m_pPoll->stop();      // 20261011 ZJH 下屏不算
    m_pRepaint->stop();   // 20261031 ZJH 下屏不涂
}

}  // namespace quartz::ui
