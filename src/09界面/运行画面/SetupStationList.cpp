// 20261024 ZJH P2-a3 调机态左栏工位列表（见头文件）
#include "SetupStationList.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "IconNames.h"   // 20261028 ZJH P3-b：「加工位」的加号图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-i：区块标题条
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距取刻度令牌

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：外层是标题条加内容层，内容层是列表与底下一行按钮
SetupStationList::SetupStationList(QWidget* pParent) : QWidget(pParent) {
    // 20261028 ZJH P3-i（设计 §9，用户选原型 A「要标题条」）：顶上一条 28 px 区块标题条「工位（N 个）」贴边，右侧挂「加工位」；
    // 下面的列表与按钮行另起一层留 4 px 边（标题条要顶满整宽，不能跟着内容缩进）
    auto* pOuter = new QVBoxLayout(this);            // 20261028 ZJH 外层：标题条 + 内容，不留边、不留缝
    pOuter->setContentsMargins(0, 0, 0, 0);   // 20261028 ZJH 外层不留边（标题条贴边）
    pOuter->setSpacing(0);   // 20261028 ZJH 标题条与内容之间不留缝
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kLayers), QString(), this);   // 20261028 ZJH 标题字由 setStations 填（带个数）
    m_pHeader->setToolTip(tr("工位数现场自己加减（同一方案的所有配方共用）"));         // 20261028 ZJH 原标题里的「现场自己加减」挪进悬停
    m_pTitle = m_pHeader->titleLabel();              // 20261024 ZJH 「工位（N 个）」，setStations 填（20261028 ZJH P3-i：就是标题条上的字）
    m_pTitle->setTextFormat(Qt::PlainText);          // 20261031 ZJH 标题按纯文本显示，不做富文本解析
    pOuter->addWidget(m_pHeader);   // 20261028 ZJH 标题条在最上
    auto* pLay = new QVBoxLayout();                  // 20261024 ZJH 自上而下：列表 → 改名 / 删除（20261028 ZJH P3-i：标题行挪进标题条）
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：四周 4 px（刻度令牌）
    pOuter->addLayout(pLay, 1);   // 20261028 ZJH 内容层吃掉其余高度
    m_pAdd = new QPushButton(tr("加工位"), this);      // 20261024 ZJH 加；20261028 ZJH P3-b：字里去掉了 ＋
    m_pAdd->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    m_pAdd->setToolTip(tr("加一个检测或对位工位（工位数现场定；同一方案的所有配方共用）"));        // 20261031 ZJH 悬停说明加工位的作用范围
    m_pAdd->setProperty("ghost", true);              // 20261028 ZJH P3-i：标题条上用透明按钮（平时无底无框，悬停才露；28 px 高放得下）
    connect(m_pAdd, &QPushButton::clicked, this, &SetupStationList::addClicked);   // 20261024 ZJH 只报「点了」
    m_pHeader->addTrailing(m_pAdd);                  // 20261028 ZJH P3-i：「加工位」挂在标题条右侧
    m_pList = new QListWidget(this);                 // 20261024 ZJH 一行一个工位（两行字：名字 / 说明）
    m_pList->setSelectionMode(QAbstractItemView::SingleSelection);              // 20261031 ZJH 一次只能选中一个工位
    // 20261024 ZJH 认 itemClicked（只由用户点击触发）：程序化 setCurrentRow 不发，重灌列表不会误切工位
    connect(m_pList, &QListWidget::itemClicked, this, [this](QListWidgetItem* pItem) {
        if (pItem) emit stationClicked(pItem->data(Qt::UserRole).toString());   // 20261024 ZJH 报工位名
    });
    connect(m_pList, &QListWidget::currentRowChanged, this, [this] { syncRemoveEnabled(); });   // 20261024 ZJH 选中变了：删除按钮跟着
    // 20261024 ZJH P2-a5：双击一行 = 改它的名字（同「改名…」）
    connect(m_pList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* pItem) {
        if (pItem) emit renameClicked(pItem->data(Qt::UserRole).toString());                    // 20261031 ZJH 报双击的那个工位名，由运行窗口开改名小框
    });
    pLay->addWidget(m_pList, 1);                       // 20261031 ZJH 列表吃掉内容层的其余高度
    auto* pFoot = new QHBoxLayout();                     // 20261024 ZJH P2-a5：底下一行「改名… / 删除工位」
    m_pRename = new QPushButton(tr("改名…"), this);      // 20261024 ZJH 改选中那一行的名字
    m_pRename->setToolTip(tr("改选中工位的名字（同一方案的全部配方、布局、模板目录一起改；也可以双击工位行）"));  // 20261031 ZJH 悬停说明改名会连带改哪些东西
    // 20261031 ZJH 点「改名…」：报选中的那个工位
    connect(m_pRename, &QPushButton::clicked, this, [this] {
        const QString strName = currentStation();   // 20261024 ZJH 选中的那一行
        if (!strName.isEmpty()) emit renameClicked(strName);   // 20261024 ZJH 有才报
    });
    pFoot->addWidget(m_pRename);                     // 20261031 ZJH 「改名…」放在底行左边
    m_pRemove = new QPushButton(tr("删除工位"), this);   // 20261024 ZJH 删选中的那一行
    m_pRemove->setToolTip(tr("删掉选中的工位（装配工位连它的位置工位一起删；同一流程其它配方里它的参数一并清掉）"));  // 20261031 ZJH 悬停说明删工位会连带删掉什么
    setButtonTone(m_pRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删工位不可轻点——红描边红字（悬停红底白字）
    // 20261031 ZJH 点「删除工位」：报选中的那个工位
    connect(m_pRemove, &QPushButton::clicked, this, [this] {
        const QString strName = currentStation();   // 20261024 ZJH 选中的那一行
        if (!strName.isEmpty()) emit removeClicked(strName);   // 20261024 ZJH 有才报
    });
    pFoot->addWidget(m_pRemove);  // 20261031 ZJH 「删除工位」放在「改名…」右边
    pLay->addLayout(pFoot);       // 20261031 ZJH 底行按钮接在列表下面
    setStations({}, QString());   // 20261024 ZJH 起始：空表（标题写 0 个、删除灰着）
}

// 20261031 ZJH 整表重灌：按条目重建各行，选中当前工位，刷新标题个数与按钮可用性
void SetupStationList::setStations(const QVector<SetupStationEntry>& vecEntries, const QString& strCurrent) {
    const QSignalBlocker block(m_pList);   // 20261024 ZJH 重灌期间不发任何信号（currentRowChanged 也挡；末尾自己同步删除按钮）
    m_pList->clear();       // 20261031 ZJH 先清掉旧的行
    int nCurrentRow = -1;   // 20261024 ZJH 要选中的行
    for (const SetupStationEntry& e : vecEntries) {   // 20261024 ZJH 逐个工位
        auto* pItem = new QListWidgetItem(e.strSubtitle.isEmpty() ? e.strName : e.strName + QLatin1Char('\n') + e.strSubtitle, m_pList);   // 20261024 ZJH 两行字
        pItem->setData(Qt::UserRole, e.strName);   // 20261024 ZJH 工位名（显示的字里多了说明）
        pItem->setToolTip(e.strSubtitle);          // 20261031 ZJH 悬停显示这个工位的说明
        if (e.strName == strCurrent) nCurrentRow = m_pList->count() - 1;   // 20261024 ZJH 当前那一行
    }
    if (nCurrentRow >= 0) m_pList->setCurrentRow(nCurrentRow);   // 20261024 ZJH 选中（被挡着，不回发）
    m_pTitle->setText(tr("工位（%1 个）").arg(vecEntries.size()));   // 20261024 ZJH 标题带个数（20261028 ZJH P3-i：「现场自己加减」挪进标题条的悬停）
    syncRemoveEnabled();   // 20261024 ZJH 删除按钮跟着选中
}

// 20261031 ZJH 选中那一行的工位名
QString SetupStationList::currentStation() const {
    const QListWidgetItem* pItem = m_pList->currentItem();               // 20261024 ZJH 选中的那一行
    return pItem ? pItem->data(Qt::UserRole).toString() : QString();     // 20261024 ZJH 它的工位名（没有 = 空）
}

// 20261031 ZJH 按有没有选中行开关「删除工位」与「改名…」
void SetupStationList::syncRemoveEnabled() {
    m_pRemove->setEnabled(m_pList->currentItem() != nullptr);   // 20261024 ZJH 选中了才能删
    m_pRename->setEnabled(m_pList->currentItem() != nullptr);   // 20261024 ZJH P2-a5：选中了才能改名
}

}  // namespace quartz::ui
