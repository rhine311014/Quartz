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

// 20261031 ZJH 构造：左栏配方表与操作按钮，右栏提示、对比、写入三块叠放
RecipeManagerPage::RecipeManagerPage(const vision::ToolRegistry& registry, QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("recipeManagerPage"));  // 20261031 ZJH 对象名：给这一页一个固定名字，可按名查找
    auto* pRoot = new QVBoxLayout(this);                 // 20261031 ZJH 整页竖排：顶行 + 主体
    // ---- 顶上一行：‹ 返回 + 标题 ----
    auto* pTop = new QHBoxLayout();
    m_pBtnBack = new QPushButton(tr("返回"), this);                               // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("recipeBack"));                     // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    auto* pTitle = new QLabel(tr("配方管理"), this);  // 20261031 ZJH 页标题
    QFont fTitle = pTitle->font();                // 20261031 ZJH 取标题当前字体，只改粗细
    fTitle.setBold(true);  // 20261031 ZJH 标题加粗
    pTitle->setFont(fTitle);                      // 20261031 ZJH 把加粗后的字体设回标题
    pTop->addWidget(m_pBtnBack);                  // 20261031 ZJH 返回按钮放最左
    pTop->addWidget(pTitle);                      // 20261031 ZJH 标题紧跟其后
    pTop->addStretch(1);  // 20261031 ZJH 右边留空，把两者推到左侧
    pRoot->addLayout(pTop);                       // 20261031 ZJH 顶行挂进整页
    connect(m_pBtnBack, &QPushButton::clicked, this, &RecipeManagerPage::backRequested);  // 20261031 ZJH 点返回直接转发成 backRequested 信号

    auto* pBody = new QHBoxLayout();              // 20261031 ZJH 主体横排：左栏 + 右栏
    // ---- 左栏：当前一句、配方表、按钮、结果一行 ----
    auto* pLeft = new QVBoxLayout();
    // 20260922 ZJH 顶上一句话说清**当前在跑哪一份**（当前那份不能删）
    m_pLblCur = new QLabel(this);
    m_pLblCur->setObjectName(QStringLiteral("recipeCurrent"));  // 20261031 ZJH 对象名：给「当前在跑」标签一个固定名字，可按名查找
    m_pLblCur->setWordWrap(true);  // 20261031 ZJH 长句折行，不撑宽左栏
    m_pLblCur->setTextFormat(Qt::PlainText);                    // 20261031 ZJH 纯文本显示，配方名里的尖括号不被当成标记
    pLeft->addWidget(m_pLblCur);   // 20261031 ZJH 「当前在跑」放左栏最上面
    m_pList = new QListWidget(this);  // 20261031 ZJH 配方表，行由宿主填
    m_pList->setObjectName(QStringLiteral("recipeList"));       // 20261031 ZJH 对象名：给配方表一个固定名字，可按名查找
    pLeft->addWidget(m_pList, 1);     // 20261031 ZJH 配方表占满左栏剩余高度
    m_pBtnSaveAs = new QPushButton(tr("另存为新配方…"), this);        // 20261031 ZJH 另存为：把正在跑的存成一份新配方
    m_pBtnSaveAs->setObjectName(QStringLiteral("recipeSaveAs"));  // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnRename = new QPushButton(tr("重命名…"), this);             // 20261031 ZJH 重命名选中的配方
    m_pBtnRename->setObjectName(QStringLiteral("recipeRename"));  // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnDelete = new QPushButton(tr("删除"), this);               // 20261031 ZJH 删除选中的配方
    m_pBtnDelete->setObjectName(QStringLiteral("recipeDelete"));  // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    setButtonTone(m_pBtnDelete, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删配方不可轻点——红描边红字（悬停红底白字）
    // 20261015 ZJH Q13b-T4：缺省配方（开机先装它；照 MERLIC 的「设为默认配方」）
    m_pBtnDefault = new QPushButton(tr("设为缺省"), this);
    m_pBtnDefault->setObjectName(QStringLiteral("recipeDefault"));  // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnDefault->setToolTip(tr("开机先装缺省配方；没设缺省时开机装上次用的那份"));       // 20261031 ZJH 悬停说明缺省配方的作用
    // 20261015 ZJH Q13b 评审 A-C1：撞号的那一份给它分一个新号、写死——只对撞号的可用
    m_pBtnRenumber = new QPushButton(tr("重新分号"), this);
    m_pBtnRenumber->setObjectName(QStringLiteral("recipeRenumber"));  // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnRenumber->setToolTip(tr("给编号冲突的这一份分一个新号（写进它的文件）；原件的号不动"));  // 20261031 ZJH 悬停说明只改撞号的这一份
    // 20260925 ZJH B7：选中那份与正在跑的比（选中的就是正在跑的 = 看没存盘的改动）
    m_pBtnDiff = new QPushButton(tr("与正在跑的对比"), this);
    m_pBtnDiff->setObjectName(QStringLiteral("recipeDiff"));          // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnDiff->setToolTip(tr("列出选中配方与正在跑的这份差在哪些参数（只读，不改任何一份）；对比表摆在右边"));  // 20261031 ZJH 悬停说明对比只读、表摆在右边
    // 20261011 ZJH Q2c-T11：方案保护（加密码保护 / 改密码 / 移除保护）
    m_pBtnProtect = new QPushButton(tr("保护…"), this);
    m_pBtnProtect->setObjectName(QStringLiteral("recipeProtect"));         // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnProtect->setToolTip(tr("给正在跑的方案加 / 改 / 去口令保护（同一流程的配方共用一把锁）：受保护的方案进调机态、改模板、配方对比要先输口令"));  // 20261031 ZJH 悬停说明保护的范围与效果
    auto* pGrid = new QGridLayout();  // 20261031 ZJH 按钮排成两列网格
    pGrid->addWidget(m_pBtnSaveAs, 0, 0);  // 20261031 ZJH 第 0 行：另存为
    pGrid->addWidget(m_pBtnRename, 0, 1);  // 20261031 ZJH 第 0 行：重命名
    pGrid->addWidget(m_pBtnDelete, 1, 0);  // 20261031 ZJH 第 1 行：删除
    pGrid->addWidget(m_pBtnDefault, 1, 1);  // 20261031 ZJH 第 1 行：设为缺省
    pGrid->addWidget(m_pBtnRenumber, 2, 0);  // 20261031 ZJH 第 2 行：重新分号
    pGrid->addWidget(m_pBtnProtect, 2, 1);   // 20261031 ZJH 第 2 行：保护
    pGrid->addWidget(m_pBtnDiff, 3, 0, 1, 2);  // 20261031 ZJH 第 3 行：对比，横跨两列
    pLeft->addLayout(pGrid);                   // 20261031 ZJH 按钮网格挂在配方表下面
    m_pMessage = new QLabel(this);             // 20261031 ZJH 一行结果，代替原来的告警框
    m_pMessage->setObjectName(QStringLiteral("recipeMessage"));  // 20261031 ZJH 对象名：给结果行一个固定名字，可按名查找
    m_pMessage->setWordWrap(true);             // 20261031 ZJH 长句折行
    m_pMessage->setTextFormat(Qt::PlainText);  // 20261031 ZJH 纯文本显示
    m_pMessage->hide();                        // 20261031 ZJH 没有结果时先藏起来
    pLeft->addWidget(m_pMessage);              // 20261031 ZJH 结果行放左栏最下面
    auto* pLeftHost = new QWidget(this);       // 20261031 ZJH 左栏宿主部件，用来限宽
    pLeftHost->setLayout(pLeft);               // 20261031 ZJH 左栏布局装进宿主
    pLeftHost->setMinimumWidth(320);           // 20261031 ZJH 左栏最窄 320，按钮字不挤
    pLeftHost->setMaximumWidth(460);           // 20261031 ZJH 左栏最宽 460，余下给右栏
    pBody->addWidget(pLeftHost);               // 20261031 ZJH 左栏挂进主体
    // ---- 右栏：提示 | 对比 | 写入其它配方 ----
    m_pRight = new QStackedWidget(this);
    m_pRight->setObjectName(QStringLiteral("recipeRight"));                    // 20261031 ZJH 对象名：给右栏页栈一个固定名字，可按名查找
    // 20261028 ZJH P3-g（审核 V12）：右栏缺省页原来是左上角一段折行字，改成居中的空状态（图标 + 标题 + 说明）
    m_pHint = new EmptyState(this);   // 20261028 ZJH 空状态（右栏缺省页）
    m_pHint->setContent(QString::fromLatin1(icons::kRecipe), tr("在左边选一份配方"),   // 20261028 ZJH 图标 + 标题
                        tr("点「与正在跑的对比」：两份差在哪些参数列在这里；勾上要推的行，可以按正在跑那份的值写进同一流程的其它配方"));   // 20261028 ZJH 原来那段说明
    m_pDiff = new RecipeDiffPanel(this);  // 20261031 ZJH 对比块，第 1 页
    m_pPush = new RecipePushPanel(registry, this);  // 20261031 ZJH 写入其它配方块，第 2 页，规划时要查规格故传注册表
    m_pRight->addWidget(m_pHint);                   // 20261031 ZJH 第 0 页：缺省提示
    m_pRight->addWidget(m_pDiff);                   // 20261031 ZJH 第 1 页：对比
    m_pRight->addWidget(m_pPush);                   // 20261031 ZJH 第 2 页：写入其它配方
    pBody->addWidget(m_pRight, 1);                  // 20261031 ZJH 右栏拉伸，吃掉剩余宽度
    pRoot->addLayout(pBody, 1);                     // 20261031 ZJH 主体挂进整页并占满剩余高度
}

// 20261031 ZJH 右栏切到指定的一块
void RecipeManagerPage::showRight(Right eWhich) {
    m_pRight->setCurrentIndex(eWhich == Right::Hint ? 0 : (eWhich == Right::Diff ? 1 : 2));  // 20261031 ZJH 枚举到页下标：提示 0、对比 1、写入 2
}

// 20261031 ZJH 右栏此刻摆的是哪一块
RecipeManagerPage::Right RecipeManagerPage::right() const {
    const int n = m_pRight->currentIndex();  // 20261031 ZJH 当前页下标
    return n == 1 ? Right::Diff : (n == 2 ? Right::Push : Right::Hint);  // 20261031 ZJH 页下标换回枚举，未知下标按提示算
}

// 20261031 ZJH 写页上那一行结果，坏消息用红字
void RecipeManagerPage::setMessage(const QString& strText, bool bBad) {
    m_pMessage->setText(strText);        // 20261031 ZJH 先换文字
    // 20261028 ZJH P3-e 评审（审核 V18）：坏消息红字登记成跟主题（原来烘死当时的令牌色，切主题停在旧色）；好消息清掉照常色
    if (bBad) bindThemedColor(m_pMessage, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pMessage);   // 20261028 ZJH 好消息：清掉行内样式（照常色）
    m_pMessage->setVisible(!strText.isEmpty());  // 20261031 ZJH 空串就藏起这一行
}

// 20261031 ZJH 页上那一行结果的文字
QString RecipeManagerPage::message() const { return m_pMessage->text(); }

}   // namespace quartz::ui
