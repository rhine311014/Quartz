// 20261027 ZJH P2-h1 配方管理页（见头文件）
#include "RecipeManagerPage.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "ThemedStyle.h"  // 20261028 ZJH P3-e 评审（审核 V18）：坏消息红字跟主题
#include "RecipeDiffPanel.h"
#include "RecipePushPanel.h"
#include "Theme.h"   // 坏消息红字
#include "IconNames.h"   // 20261028 ZJH P3-b：返回按钮的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：右栏缺省页改空状态

#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261028 ZJH 配方行状态 → 图标名（撞号 / 当前 / 缺省 / 其余，次序即优先级）
const char* recipeRowIconName(bool bNoConflict, bool bCurrent, bool bDefault) {
    if (bNoConflict) return icons::kAlarm;   // 20261028 ZJH 撞号：警示
    if (bCurrent) return icons::kPlay;       // 20261028 ZJH 正在跑
    if (bDefault) return icons::kStar;       // 20261028 ZJH 缺省
    return icons::kRecipe;                   // 20261028 ZJH 普通配方
}

RecipeManagerPage::RecipeManagerPage(const vision::ToolRegistry& registry, QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("recipeManagerPage"));
    auto* pRoot = new QVBoxLayout(this);
    // ---- 顶上一行：‹ 返回 + 标题 ----
    auto* pTop = new QHBoxLayout();
    m_pBtnBack = new QPushButton(tr("返回"), this);                               // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("recipeBack"));
    auto* pTitle = new QLabel(tr("配方管理"), this);
    QFont fTitle = pTitle->font();
    fTitle.setBold(true);
    pTitle->setFont(fTitle);
    pTop->addWidget(m_pBtnBack);
    pTop->addWidget(pTitle);
    pTop->addStretch(1);
    pRoot->addLayout(pTop);
    connect(m_pBtnBack, &QPushButton::clicked, this, &RecipeManagerPage::backRequested);

    auto* pBody = new QHBoxLayout();
    // ---- 左栏：当前一句、配方表、按钮、结果一行 ----
    auto* pLeft = new QVBoxLayout();
    // 20260922 ZJH 顶上一句话说清**当前在跑哪一份**（当前那份不能删）
    m_pLblCur = new QLabel(this);
    m_pLblCur->setObjectName(QStringLiteral("recipeCurrent"));
    m_pLblCur->setWordWrap(true);
    m_pLblCur->setTextFormat(Qt::PlainText);
    pLeft->addWidget(m_pLblCur);
    m_pList = new QListWidget(this);
    m_pList->setObjectName(QStringLiteral("recipeList"));
    pLeft->addWidget(m_pList, 1);
    m_pBtnSaveAs = new QPushButton(tr("另存为新配方…"), this);
    m_pBtnSaveAs->setObjectName(QStringLiteral("recipeSaveAs"));
    m_pBtnRename = new QPushButton(tr("重命名…"), this);
    m_pBtnRename->setObjectName(QStringLiteral("recipeRename"));
    m_pBtnDelete = new QPushButton(tr("删除"), this);
    m_pBtnDelete->setObjectName(QStringLiteral("recipeDelete"));
    setButtonTone(m_pBtnDelete, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删配方不可轻点——红描边红字（悬停红底白字）
    // 20261015 ZJH Q13b-T4：缺省配方（开机先装它；照 MERLIC 的「设为默认配方」）
    m_pBtnDefault = new QPushButton(tr("设为缺省"), this);
    m_pBtnDefault->setObjectName(QStringLiteral("recipeDefault"));
    m_pBtnDefault->setToolTip(tr("开机先装缺省配方；没设缺省时开机装上次用的那份"));
    // 20261015 ZJH Q13b 评审 A-C1：撞号的那一份给它分一个新号、写死——只对撞号的可用
    m_pBtnRenumber = new QPushButton(tr("重新分号"), this);
    m_pBtnRenumber->setObjectName(QStringLiteral("recipeRenumber"));
    m_pBtnRenumber->setToolTip(tr("给编号冲突的这一份分一个新号（写进它的文件）；原件的号不动"));
    // 20260925 ZJH B7：选中那份与正在跑的比（选中的就是正在跑的 = 看没存盘的改动）
    m_pBtnDiff = new QPushButton(tr("与正在跑的对比"), this);
    m_pBtnDiff->setObjectName(QStringLiteral("recipeDiff"));
    m_pBtnDiff->setToolTip(tr("列出选中配方与正在跑的这份差在哪些参数（只读，不改任何一份）；对比表摆在右边"));
    // 20261011 ZJH Q2c-T11：方案保护（加密码保护 / 改密码 / 移除保护）
    m_pBtnProtect = new QPushButton(tr("保护…"), this);
    m_pBtnProtect->setObjectName(QStringLiteral("recipeProtect"));
    m_pBtnProtect->setToolTip(tr("给正在跑的方案加 / 改 / 去口令保护（同一流程的配方共用一把锁）：受保护的方案进调机态、改模板、配方对比要先输口令"));
    auto* pGrid = new QGridLayout();
    pGrid->addWidget(m_pBtnSaveAs, 0, 0);
    pGrid->addWidget(m_pBtnRename, 0, 1);
    pGrid->addWidget(m_pBtnDelete, 1, 0);
    pGrid->addWidget(m_pBtnDefault, 1, 1);
    pGrid->addWidget(m_pBtnRenumber, 2, 0);
    pGrid->addWidget(m_pBtnProtect, 2, 1);
    pGrid->addWidget(m_pBtnDiff, 3, 0, 1, 2);
    pLeft->addLayout(pGrid);
    m_pMessage = new QLabel(this);
    m_pMessage->setObjectName(QStringLiteral("recipeMessage"));
    m_pMessage->setWordWrap(true);
    m_pMessage->setTextFormat(Qt::PlainText);
    m_pMessage->hide();
    pLeft->addWidget(m_pMessage);
    auto* pLeftHost = new QWidget(this);
    pLeftHost->setLayout(pLeft);
    pLeftHost->setMinimumWidth(320);
    pLeftHost->setMaximumWidth(460);
    pBody->addWidget(pLeftHost);
    // ---- 右栏：提示 | 对比 | 写入其它配方 ----
    m_pRight = new QStackedWidget(this);
    m_pRight->setObjectName(QStringLiteral("recipeRight"));
    // 20261028 ZJH P3-g（审核 V12）：右栏缺省页原来是左上角一段折行字，改成居中的空状态（图标 + 标题 + 说明）
    m_pHint = new EmptyState(this);   // 20261028 ZJH 空状态（右栏缺省页）
    m_pHint->setContent(QString::fromLatin1(icons::kRecipe), tr("在左边选一份配方"),   // 20261028 ZJH 图标 + 标题
                        tr("点「与正在跑的对比」：两份差在哪些参数列在这里；勾上要推的行，可以按正在跑那份的值写进同一流程的其它配方"));   // 20261028 ZJH 原来那段说明
    m_pDiff = new RecipeDiffPanel(this);
    m_pPush = new RecipePushPanel(registry, this);
    m_pRight->addWidget(m_pHint);
    m_pRight->addWidget(m_pDiff);
    m_pRight->addWidget(m_pPush);
    pBody->addWidget(m_pRight, 1);
    pRoot->addLayout(pBody, 1);
}

void RecipeManagerPage::showRight(Right eWhich) {
    m_pRight->setCurrentIndex(eWhich == Right::Hint ? 0 : (eWhich == Right::Diff ? 1 : 2));
}

RecipeManagerPage::Right RecipeManagerPage::right() const {
    const int n = m_pRight->currentIndex();
    return n == 1 ? Right::Diff : (n == 2 ? Right::Push : Right::Hint);
}

void RecipeManagerPage::setMessage(const QString& strText, bool bBad) {
    m_pMessage->setText(strText);
    // 20261028 ZJH P3-e 评审（审核 V18）：坏消息红字登记成跟主题（原来烘死当时的令牌色，切主题停在旧色）；好消息清掉照常色
    if (bBad) bindThemedColor(m_pMessage, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pMessage);   // 20261028 ZJH 好消息：清掉行内样式（照常色）
    m_pMessage->setVisible(!strText.isEmpty());
}

QString RecipeManagerPage::message() const { return m_pMessage->text(); }

}   // namespace quartz::ui
