// 20260926 ZJH B7 后半：「写入其它配方」（见 RecipePushPanel.h 头注）；20261027 ZJH P2-h1：对话框改成页里的一块
#include "RecipePushPanel.h"
#include "Logger.h"
#include "IconNames.h"   // 20261028 ZJH P3-b：「回到对比」的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon

#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QDir>
#include <QFileInfo>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 构造：上段目标配方清单，中段预览，下段结果与按钮
RecipePushPanel::RecipePushPanel(const vision::ToolRegistry& registry, QWidget* pParent) : QWidget(pParent), m_registry(registry) {
    setObjectName(QStringLiteral("recipePushPanel"));  // 20261031 ZJH 对象名：给这一块一个固定名字，可按名查找
    auto* pRoot = new QVBoxLayout(this);               // 20261031 ZJH 整块竖排
    pRoot->setContentsMargins(0, 0, 0, 0);             // 20261031 ZJH 四周不留边：嵌在配方管理页右栏里
    m_pHead = new QLabel(this);                        // 20261031 ZJH 表头：推几项、往哪推、会怎样
    m_pHead->setWordWrap(true);                        // 20261031 ZJH 长句折行
    pRoot->addWidget(m_pHead);  // 20261031 ZJH 表头放最上面

    m_pTargets = new QListWidget(this);                // 20261031 ZJH 目标配方清单，每行可勾
    m_pTargets->setObjectName(QStringLiteral("recipePushTargets"));  // 20261031 ZJH 对象名：给目标清单一个固定名字，可按名查找
    m_pTargets->setMaximumHeight(160);                 // 20261031 ZJH 清单限高，把空间留给预览
    pRoot->addWidget(m_pTargets);                      // 20261031 ZJH 清单挂在表头下面
    connect(m_pTargets, &QListWidget::itemChanged, this, [this](QListWidgetItem*) { refreshPreview(); });  // 20261031 ZJH 勾选变了就按新的勾选重算预览

    auto* pLbl = new QLabel(QCoreApplication::translate("quartz::ui::RecipePushDialog", "会写什么（按目标文件此刻的内容算）："), this);  // 20261031 ZJH 预览上方的说明
    pRoot->addWidget(pLbl);  // 20261031 ZJH 说明挂在清单下面
    m_pPreview = new QPlainTextEdit(this);  // 20261031 ZJH 预览：只读的多行文字
    m_pPreview->setReadOnly(true);          // 20261031 ZJH 只给看，不给改
    m_pPreview->setLineWrapMode(QPlainTextEdit::NoWrap);  // 20261031 ZJH 不折行，一行一处改动对得齐
    pRoot->addWidget(m_pPreview, 1);                      // 20261031 ZJH 预览拉伸，吃掉剩余高度

    m_pResult = new QLabel(this);  // 20261031 ZJH 写完之后的结果
    m_pResult->setObjectName(QStringLiteral("recipePushResult"));  // 20261031 ZJH 对象名：给结果行一个固定名字，可按名查找
    m_pResult->setTextFormat(Qt::PlainText);                       // 20261031 ZJH 纯文本显示，配方名里的尖括号不被当成标记
    m_pResult->setWordWrap(true);  // 20261031 ZJH 长句折行
    m_pResult->hide();             // 20261031 ZJH 还没写过：先藏起来
    pRoot->addWidget(m_pResult);   // 20261031 ZJH 结果挂在预览下面

    auto* pRow = new QHBoxLayout();  // 20261031 ZJH 底行横排：回到对比在左，写入在右
    m_pBtnBack = new QPushButton(QCoreApplication::translate("quartz::ui::RecipePushDialog", "回到对比"), this);   // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("recipePushBack"));                 // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    m_pBtnWrite = new QPushButton(QCoreApplication::translate("quartz::ui::RecipePushDialog", "写入"), this);    // 20261031 ZJH 「写入」：按勾选的目标逐份写盘
    m_pBtnWrite->setObjectName(QStringLiteral("recipePushWrite"));               // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    pRow->addWidget(m_pBtnBack);  // 20261031 ZJH 回到对比放左边
    pRow->addStretch(1);          // 20261031 ZJH 中间留空
    pRow->addWidget(m_pBtnWrite);  // 20261031 ZJH 写入放右边
    pRoot->addLayout(pRow);        // 20261031 ZJH 底行挂进整块
    connect(m_pBtnWrite, &QPushButton::clicked, this, &RecipePushPanel::onWrite);  // 20261031 ZJH 点「写入」走 onWrite
    connect(m_pBtnBack, &QPushButton::clicked, this, &RecipePushPanel::backRequested);  // 20261031 ZJH 点「回到对比」直接转发成 backRequested 信号
}

// 20261031 ZJH 换一批要推的参数与目标配方，目标缺省全勾，「写入」稍后才能点
void RecipePushPanel::setPush(const QVector<PushItem>& vecItems, const QVector<PushTarget>& vecTargets) {
    m_vecItems = vecItems;  // 20261031 ZJH 记下要推的参数项
    m_vecTargets = vecTargets;  // 20261031 ZJH 记下目标配方
    m_nWritten = 0;             // 20261031 ZJH 新一批：写成份数清零
    m_nChanged = 0;             // 20261031 ZJH 新一批：写成处数清零
    // 20261031 ZJH 表头一段话：推几项、只改文件、先备份
    m_pHead->setText(QCoreApplication::translate("quartz::ui::RecipePushDialog", "把勾选的 %1 项参数（正在跑那份的现值）写进下面勾选的配方文件。"
                                                 "只改文件，不动正在跑的这份（要改它去属性面板）；目标配方下次换型时生效。"
                                                 "写之前会先备份原文件（.bak-时间）。").arg(vecItems.size()));
    const QSignalBlocker block(m_pTargets);   // 20261027 ZJH 重铺期间不逐行重算预览
    m_pTargets->clear();                      // 20261031 ZJH 清掉上一批的目标行
    // 20261031 ZJH 每个目标配方一行
    for (const PushTarget& t : vecTargets) {
        auto* pItem = new QListWidgetItem(pushTargetLabel(t.strName, t.strPath), m_pTargets);   // 20260926 ZJH R14：带文件名，同名配方分得清
        pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);  // 20261031 ZJH 让这一行可勾选
        pItem->setCheckState(Qt::Checked);   // 缺省全勾：来这里就是要一次改一批
        pItem->setToolTip(t.strPath);        // 20261031 ZJH 悬停显示完整路径
    }
    m_pResult->clear();                      // 20261031 ZJH 清掉上一次写的结果
    m_pResult->hide();                       // 20261031 ZJH 藏起结果行
    // 20261027 ZJH P2-h1 评审 1：换进来先不让点「写入」（与「写入其它配方…」在同一个角上，双击的第二下会落到它上面、没看预览就写了）
    m_bArmed = false;
    const quint64 nGen = ++m_nArmGen;    // 20261031 ZJH 这一批的代号，旧的定时器回来时据此认出自己过时了
    // 20261031 ZJH 等 kArmMs 毫秒再放开「写入」
    QTimer::singleShot(kArmMs, this, [this, nGen] {
        if (nGen != m_nArmGen) return;   // 20261027 ZJH 又换了一批：等新的那次
        m_bArmed = true;                 // 20261031 ZJH 放开「写入」
        refreshPreview();                // 20261031 ZJH 重算预览，顺带按新状态设「写入」可用性
    });
    refreshPreview();                    // 20261031 ZJH 先算一次预览，此时「写入」仍是禁用
}

// 20261031 ZJH 结果那一段的文字，用例读
QString RecipePushPanel::resultText() const { return m_pResult->text(); }

// 20261031 ZJH 按勾选的目标逐份现读文件、规划，摆进预览，并决定「写入」能不能点
void RecipePushPanel::refreshPreview() {
    QVector<PushPlan> vecPlans;  // 20261031 ZJH 每份目标配方一份计划
    qsizetype nChanges = 0;   // 20260929 ZJH 全部目标配方合计要改几处；与容器 size() 同型
    // 20261031 ZJH 逐个目标行，两边下标对齐，取较短的那边为界
    for (int i = 0; i < m_pTargets->count() && i < m_vecTargets.size(); ++i) {
        if (m_pTargets->item(i)->checkState() != Qt::Checked) continue;   // 20261031 ZJH 没勾的目标：跳过
        const PushTarget& t = m_vecTargets.at(i);  // 20261031 ZJH 这一行对应的目标配方
        const QString strLabel = pushTargetLabel(t.strName, t.strPath);   // 20260926 ZJH R14：「名（文件名）」，预览与审计同一个称呼
        vision::RecipeDoc doc;                     // 20261031 ZJH 读进来的目标配方文件
        QString strErr;  // 20261031 ZJH 读失败的原因
        // 20261031 ZJH 读不了这份文件：做一份只有跳过原因的计划
        if (!doc.load(t.strPath, &strErr)) {
            PushPlan bad;  // 20261031 ZJH 读失败时的占位计划
            bad.strRecipeName = strLabel;  // 20261031 ZJH 称呼带文件名
            bad.strPath = t.strPath;       // 20261031 ZJH 目标路径
            bad.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePushDialog", "读不了这份配方：%1").arg(strErr);  // 20261031 ZJH 跳过原因：读不了
            vecPlans.push_back(bad);       // 20261031 ZJH 收进预览
            continue;
        }
        const PushPlan plan = planPush(doc, strLabel, t.strPath, m_vecItems, m_registry);   // 规划用的是拷贝，这里不写盘
        nChanges += plan.vecChanges.size();  // 20261031 ZJH 累加这份会改的处数
        vecPlans.push_back(plan);            // 20261031 ZJH 收进预览
    }
    // 20261031 ZJH 没勾目标时说一句，否则摆出全部计划
    m_pPreview->setPlainText(vecPlans.isEmpty() ? QCoreApplication::translate("quartz::ui::RecipePushDialog", "（没有勾选目标配方）") : pushPlanText(vecPlans));
    m_pBtnWrite->setEnabled(nChanges > 0 && m_bArmed);   // 一处都不会改：没什么可写；20261027 ZJH 刚换进来：等一下
}

// 20261031 ZJH 点「写入」：逐份重读、规划、备份、存盘、审计，结果写在块里
void RecipePushPanel::onWrite() {
    // 20260926 ZJH 写的时候**重读**每份文件再规划：预览到点「写入」之间文件可能被别的东西改过，按此刻的内容写
    QStringList lstResult;  // 20261031 ZJH 每份配方一行结果
    m_nWritten = 0;   // 20261031 ZJH 本次写成份数从零算
    m_nChanged = 0;   // 20260926 ZJH R14：与 m_nWritten 同一处清零、同一处累加（只算真写成的份）
    int nFailed = 0;  // 20261031 ZJH 没写成的份数，决定要不要提示看日志
    // 20261031 ZJH 逐个目标行，下标对齐同预览
    for (int i = 0; i < m_pTargets->count() && i < m_vecTargets.size(); ++i) {
        if (m_pTargets->item(i)->checkState() != Qt::Checked) continue;   // 20261031 ZJH 没勾的目标：跳过
        const PushTarget& t = m_vecTargets.at(i);  // 20261031 ZJH 这一行对应的目标配方
        const QString strLabel = pushTargetLabel(t.strName, t.strPath);   // 20260926 ZJH R14：结果与审计带文件名
        // 20261027 ZJH P2-h1 评审 2：页开着时换过型、它成了正在跑的那份——不写盘（内存那份存盘会把它盖掉）
        const QString strRunning = m_fnRunningPath ? m_fnRunningPath() : QString();  // 20261031 ZJH 宿主给的「正在跑的配方文件」，没注入就当没有
        // 20261031 ZJH 规范化路径后比较，目标就是正在跑的那份时不写
        if (!strRunning.isEmpty() && QFileInfo(strRunning).canonicalFilePath() == QFileInfo(t.strPath).canonicalFilePath()) {
            lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：现在正在跑，没写（要改它去属性面板）").arg(strLabel);  // 20261031 ZJH 结果里说明为什么没写
            continue;
        }
        vision::RecipeDoc doc;  // 20261031 ZJH 重读的目标配方文件
        QString strErr;         // 20261031 ZJH 读失败或写失败的原因
        // 20261031 ZJH 读不了：记一行失败，计失败份数，跳过
        if (!doc.load(t.strPath, &strErr)) { lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：读不了，没写（%2）").arg(strLabel, strErr); ++nFailed; continue; }
        const PushPlan plan = planPush(doc, strLabel, t.strPath, m_vecItems, m_registry);  // 20261031 ZJH 按此刻的文件内容重新规划
        // 20261031 ZJH 值都一样：不用写，跳过
        if (plan.vecChanges.isEmpty()) { lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：值都一样，没写").arg(strLabel); continue; }
        // 20261031 ZJH 落盘：备份、原子存、逐键审计
        if (!writePush(plan, doc, &strErr)) {
            lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：没写成（%2）").arg(strLabel, strErr);  // 20261031 ZJH 结果里说明没写成与原因
            QZ_LOGW("RecipePush", QStringLiteral("写配方 %1 失败：%2").arg(t.strPath, strErr));  // 20261031 ZJH 日志记下哪份失败
            ++nFailed;  // 20261031 ZJH 计失败份数
            continue;
        }
        ++m_nWritten;   // 20261031 ZJH 写成一份
        m_nChanged += static_cast<int>(plan.vecChanges.size());   // 这一份真写进去的处数（= 这一份的审计条数）
        lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：已写 %2 项，原文件已备份").arg(strLabel).arg(plan.vecChanges.size());  // 20261031 ZJH 结果里说明写了几项
        QZ_LOGI("RecipePush", QStringLiteral("配方 %1 写入 %2 项参数").arg(t.strPath).arg(plan.vecChanges.size()));  // 20261031 ZJH 日志记下写入处数
    }
    // 20261027 ZJH P2-h1：结果写在块里（原来弹结果框）；预览按写完的文件重算（写过的再点「写入」就没什么可写了）
    m_pResult->setText(lstResult.join(QLatin1Char('\n')) + (nFailed > 0 ? QCoreApplication::translate("quartz::ui::RecipePushDialog", "\n\n有配方没写成，详见日志") : QString()));
    m_pResult->show();                 // 20261031 ZJH 显出结果行
    const int nWritten = m_nWritten;   // 20261027 ZJH 重算预览不动计数，先记下
    const int nChanged = m_nChanged;   // 20261031 ZJH 写成处数同样先记下
    refreshPreview();                  // 20261031 ZJH 按写完的文件重算预览
    emit written(nWritten, nChanged);  // 20261031 ZJH 通知宿主写完一次，带份数与处数
}

}
