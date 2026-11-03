// 20261024 ZJH P2-a3 调机态左栏工位列表（见头文件）
#include "SetupStationList.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "IconNames.h"   // 20261028 ZJH P3-b：「加工位」的加号图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-i：区块标题条
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距取刻度令牌

#include <QAction>       // 20261103 ZJH S1b：「加工位 ▾」菜单里的两项
#include <QFontMetrics>  // 20261103 ZJH S1b：菜单里长工位名中间省略
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMenu>         // 20261103 ZJH S1b：「加工位 ▾」菜单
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
    m_pAdd = new QPushButton(tr("加工位"), this);      // 20261024 ZJH 加；20261028 ZJH P3-b：字里去掉了 ＋（20261103 ZJH S1b：下拉箭头由挂菜单的按钮自己画，字里不写 ▾——P3-b 不许字面量里放符号当图标）
    m_pAdd->setObjectName(QStringLiteral("stationAddMenu"));   // 20261103 ZJH S1b：用例按名字找
    m_pAdd->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原字前的 ＋）
    m_pAdd->setToolTip(tr("加一个检测或对位工位（工位数现场定；同一方案的所有配方共用）"));   // 20261031 ZJH 悬停说明加工位的作用范围（20261103 ZJH S1b：菜单里多了装配向导——20261104 ZJH 那句挪进 setMenuMode 菜单模式；缺省回原来这句）
    m_pAdd->setProperty("ghost", true);              // 20261028 ZJH P3-i：标题条上用透明按钮（平时无底无框，悬停才露；28 px 高放得下）
    // 20261103 ZJH S1b：「加工位 ▾」菜单——挂在按钮上（QPushButton::setMenu：按下就弹、按钮自己画下拉箭头；同配方参数和结果页「添加」的做法）
    m_pAddMenu = new QMenu(this);                    // 20261103 ZJH 菜单（本部件作父）
    m_pAddMenu->setObjectName(QStringLiteral("stationAddMenuPopup"));   // 20261103 ZJH 用例按名字找
    m_pActAddStation = m_pAddMenu->addAction(themedIcon(QString::fromLatin1(icons::kAdd)), tr("加检测工位…"));   // 20261103 ZJH 原来点「加工位」开的加工位框（框里也能选对位）
    m_pActAddStation->setToolTip(tr("开「加工位」框：检测工位建好后自带一个图像源；框里也能改选对位工位"));        // 20261103 ZJH 悬停说框里有什么
    m_pActAddStation->setVisible(false);             // 20261103 ZJH 缺省藏（组合根给了加工位钩子才露）
    connect(m_pActAddStation, &QAction::triggered, this, &SetupStationList::addClicked);   // 20261103 ZJH 只报「点了」（同原「加工位」那条路）
    m_pActNewAsm = m_pAddMenu->addAction(themedIcon(QString::fromLatin1(icons::kAdd)), tr("新建装配工位"));     // 20261103 ZJH 原编辑器顶栏「＋ 新建装配工位」
    m_pActNewAsm->setVisible(false);                 // 20261103 ZJH 缺省藏（接了向导页且有「编辑流程」能力才露）
    connect(m_pActNewAsm, &QAction::triggered, this, &SetupStationList::newAssemblyClicked);   // 20261103 ZJH 只报「点了」（运行画面接原 newAssemblyRequested 那条路）
    m_pAddMenu->setToolTipsVisible(true);            // 20261103 ZJH 菜单项悬停也有说明
    // 20261103 ZJH 挂上菜单（按下弹出；界面用例点菜单项走 QAction::trigger，与用户点同一条路）——20261104 ZJH P1 评审第 4 条：只在菜单模式（检测排法）挂，
    // 缺省是原来那颗普通按钮：点一下直接报 addClicked（装配排法不动；新建装配工位只在编辑器顶栏那一份）
    connect(m_pAdd, &QPushButton::clicked, this, [this] {
        if (!m_bMenuMode) emit addClicked();         // 20261104 ZJH 普通按钮：点了就报（菜单模式下按下弹菜单，不在这里报）
    });
    m_pAdd->hide();                                  // 20261103 ZJH 菜单里一项都没露：按钮也不露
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

// 20261103 ZJH S1b：「加检测工位…」露不露（组合根给了加工位钩子）
void SetupStationList::setAddStationAvailable(bool bAvailable) {
    m_pActAddStation->setVisible(bAvailable);   // 20261103 ZJH 菜单项
    syncAddButton();                            // 20261103 ZJH 按钮跟着
}

// 20261103 ZJH S1b：「新建装配工位」那一项：露不露、字（同 EditorToolBar::setNewAssemblyEntry 的规则）
void SetupStationList::setNewAssemblyEntry(bool bVisible, const QString& strResume) {
    // 20261103 ZJH 有进行中的向导：字改成「装配向导：<名>」——工位名可长到 40 字，菜单项不省略会把菜单撑得很宽，中间省略到约 10 个字宽、全名进悬停
    const QString strShown = QFontMetrics(m_pAddMenu->font()).elidedText(strResume, Qt::ElideMiddle, 160);   // 20261103 ZJH 显示的名字
    m_pActNewAsm->setText(strResume.isEmpty() ? tr("新建装配工位") : tr("装配向导：%1").arg(strShown));      // 20261103 ZJH 两种字
    // 20261103 ZJH 悬停：没有向导说五步，有向导说接着做哪一个（同原顶栏那颗）
    m_pActNewAsm->setToolTip(strResume.isEmpty() ? tr("新建装配工位：选模板与平台 → 生成主干 → 标定 → 产品 Mark → 试跑，五步做完出现在工作台")
                                                 : tr("接着做装配工位「%1」的向导").arg(strResume));
    m_pActNewAsm->setVisible(bVisible);   // 20261103 ZJH 按权限与向导露出或藏起
    syncAddButton();                      // 20261103 ZJH 按钮跟着
}

// 20261104 ZJH P1 评审第 4 条：「加工位」挂不挂菜单（检测排法挂；装配排法是原来那颗普通按钮）
void SetupStationList::setMenuMode(bool bMenu) {
    m_bMenuMode = bMenu;                               // 20261104 ZJH 记下
    m_pAdd->setMenu(bMenu ? m_pAddMenu : nullptr);     // 20261104 ZJH 挂上 / 摘下菜单（菜单归本部件所有，摘下不删）
    // 20261104 ZJH 悬停：菜单模式说两样都能加，普通按钮说原来那句
    m_pAdd->setToolTip(bMenu ? tr("加一个检测或对位工位，或走装配向导新建装配工位（工位数现场定；同一方案的所有配方共用）")
                             : tr("加一个检测或对位工位（工位数现场定；同一方案的所有配方共用）"));
    syncAddButton();                                   // 20261104 ZJH 露不露跟着
}

// 20261103 ZJH S1b：菜单里有一项露着才露「加工位 ▾」（20261104 ZJH 普通按钮：有加工位钩子才露，同原来）
void SetupStationList::syncAddButton() {
    if (!m_bMenuMode) {                                // 20261104 ZJH 普通按钮
        m_pAdd->setVisible(m_pActAddStation->isVisible());   // 20261104 ZJH 有加工位钩子才露（同原来）
        return;
    }
    m_pAdd->setVisible(m_pActAddStation->isVisible() || m_pActNewAsm->isVisible());   // 20261103 ZJH 两项都藏 = 按钮也藏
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
