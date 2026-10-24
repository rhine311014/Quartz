// 20261024 ZJH P2-a3 调机态左栏工位列表（见头文件）
#include "SetupStationList.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace quartz::ui {

SetupStationList::SetupStationList(QWidget* pParent) : QWidget(pParent) {
    auto* pLay = new QVBoxLayout(this);              // 20261024 ZJH 自上而下：标题行 → 列表 → 删除
    pLay->setContentsMargins(4, 4, 4, 4);
    auto* pHead = new QHBoxLayout();                 // 20261024 ZJH 标题行
    m_pTitle = new QLabel(this);                     // 20261024 ZJH 「工位（N 个……）」，setStations 填
    m_pTitle->setTextFormat(Qt::PlainText);
    pHead->addWidget(m_pTitle, 1);
    m_pAdd = new QPushButton(tr("＋ 加工位"), this);   // 20261024 ZJH 加
    m_pAdd->setToolTip(tr("加一个检测或对位工位（工位数现场定；同一方案的所有配方共用）"));
    connect(m_pAdd, &QPushButton::clicked, this, &SetupStationList::addClicked);   // 20261024 ZJH 只报「点了」
    pHead->addWidget(m_pAdd);
    pLay->addLayout(pHead);
    m_pList = new QListWidget(this);                 // 20261024 ZJH 一行一个工位（两行字：名字 / 说明）
    m_pList->setSelectionMode(QAbstractItemView::SingleSelection);
    // 20261024 ZJH 认 itemClicked（只由用户点击触发）：程序化 setCurrentRow 不发，重灌列表不会误切工位
    connect(m_pList, &QListWidget::itemClicked, this, [this](QListWidgetItem* pItem) {
        if (pItem) emit stationClicked(pItem->data(Qt::UserRole).toString());   // 20261024 ZJH 报工位名
    });
    connect(m_pList, &QListWidget::currentRowChanged, this, [this] { syncRemoveEnabled(); });   // 20261024 ZJH 选中变了：删除按钮跟着
    pLay->addWidget(m_pList, 1);
    m_pRemove = new QPushButton(tr("删除工位"), this);   // 20261024 ZJH 删选中的那一行
    m_pRemove->setToolTip(tr("删掉选中的工位（装配工位连它的位置工位一起删；同一流程其它配方里它的参数一并清掉）"));
    connect(m_pRemove, &QPushButton::clicked, this, [this] {
        const QString strName = currentStation();   // 20261024 ZJH 选中的那一行
        if (!strName.isEmpty()) emit removeClicked(strName);   // 20261024 ZJH 有才报
    });
    pLay->addWidget(m_pRemove);
    setStations({}, QString());   // 20261024 ZJH 起始：空表（标题写 0 个、删除灰着）
}

void SetupStationList::setStations(const QVector<SetupStationEntry>& vecEntries, const QString& strCurrent) {
    const QSignalBlocker block(m_pList);   // 20261024 ZJH 重灌期间不发任何信号（currentRowChanged 也挡；末尾自己同步删除按钮）
    m_pList->clear();
    int nCurrentRow = -1;   // 20261024 ZJH 要选中的行
    for (const SetupStationEntry& e : vecEntries) {   // 20261024 ZJH 逐个工位
        auto* pItem = new QListWidgetItem(e.strSubtitle.isEmpty() ? e.strName : e.strName + QLatin1Char('\n') + e.strSubtitle, m_pList);   // 20261024 ZJH 两行字
        pItem->setData(Qt::UserRole, e.strName);   // 20261024 ZJH 工位名（显示的字里多了说明）
        pItem->setToolTip(e.strSubtitle);
        if (e.strName == strCurrent) nCurrentRow = m_pList->count() - 1;   // 20261024 ZJH 当前那一行
    }
    if (nCurrentRow >= 0) m_pList->setCurrentRow(nCurrentRow);   // 20261024 ZJH 选中（被挡着，不回发）
    m_pTitle->setText(tr("工位（%1 个，现场自己加减）").arg(vecEntries.size()));   // 20261024 ZJH 标题带个数
    syncRemoveEnabled();   // 20261024 ZJH 删除按钮跟着选中
}

QString SetupStationList::currentStation() const {
    const QListWidgetItem* pItem = m_pList->currentItem();               // 20261024 ZJH 选中的那一行
    return pItem ? pItem->data(Qt::UserRole).toString() : QString();     // 20261024 ZJH 它的工位名（没有 = 空）
}

void SetupStationList::syncRemoveEnabled() {
    m_pRemove->setEnabled(m_pList->currentItem() != nullptr);   // 20261024 ZJH 选中了才能删
}

}  // namespace quartz::ui
