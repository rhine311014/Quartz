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

RecipePushPanel::RecipePushPanel(const vision::ToolRegistry& registry, QWidget* pParent) : QWidget(pParent), m_registry(registry) {
    setObjectName(QStringLiteral("recipePushPanel"));
    auto* pRoot = new QVBoxLayout(this);
    pRoot->setContentsMargins(0, 0, 0, 0);
    m_pHead = new QLabel(this);
    m_pHead->setWordWrap(true);
    pRoot->addWidget(m_pHead);

    m_pTargets = new QListWidget(this);
    m_pTargets->setObjectName(QStringLiteral("recipePushTargets"));
    m_pTargets->setMaximumHeight(160);
    pRoot->addWidget(m_pTargets);
    connect(m_pTargets, &QListWidget::itemChanged, this, [this](QListWidgetItem*) { refreshPreview(); });

    auto* pLbl = new QLabel(QCoreApplication::translate("quartz::ui::RecipePushDialog", "会写什么（按目标文件此刻的内容算）："), this);
    pRoot->addWidget(pLbl);
    m_pPreview = new QPlainTextEdit(this);
    m_pPreview->setReadOnly(true);
    m_pPreview->setLineWrapMode(QPlainTextEdit::NoWrap);
    pRoot->addWidget(m_pPreview, 1);

    m_pResult = new QLabel(this);
    m_pResult->setObjectName(QStringLiteral("recipePushResult"));
    m_pResult->setTextFormat(Qt::PlainText);
    m_pResult->setWordWrap(true);
    m_pResult->hide();
    pRoot->addWidget(m_pResult);

    auto* pRow = new QHBoxLayout();
    m_pBtnBack = new QPushButton(QCoreApplication::translate("quartz::ui::RecipePushDialog", "回到对比"), this);   // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("recipePushBack"));
    m_pBtnWrite = new QPushButton(QCoreApplication::translate("quartz::ui::RecipePushDialog", "写入"), this);
    m_pBtnWrite->setObjectName(QStringLiteral("recipePushWrite"));
    pRow->addWidget(m_pBtnBack);
    pRow->addStretch(1);
    pRow->addWidget(m_pBtnWrite);
    pRoot->addLayout(pRow);
    connect(m_pBtnWrite, &QPushButton::clicked, this, &RecipePushPanel::onWrite);
    connect(m_pBtnBack, &QPushButton::clicked, this, &RecipePushPanel::backRequested);
}

void RecipePushPanel::setPush(const QVector<PushItem>& vecItems, const QVector<PushTarget>& vecTargets) {
    m_vecItems = vecItems;
    m_vecTargets = vecTargets;
    m_nWritten = 0;
    m_nChanged = 0;
    m_pHead->setText(QCoreApplication::translate("quartz::ui::RecipePushDialog", "把勾选的 %1 项参数（正在跑那份的现值）写进下面勾选的配方文件。"
                                                 "只改文件，不动正在跑的这份（要改它去属性面板）；目标配方下次换型时生效。"
                                                 "写之前会先备份原文件（.bak-时间）。").arg(vecItems.size()));
    const QSignalBlocker block(m_pTargets);   // 20261027 ZJH 重铺期间不逐行重算预览
    m_pTargets->clear();
    for (const PushTarget& t : vecTargets) {
        auto* pItem = new QListWidgetItem(pushTargetLabel(t.strName, t.strPath), m_pTargets);   // 20260926 ZJH R14：带文件名，同名配方分得清
        pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
        pItem->setCheckState(Qt::Checked);   // 缺省全勾：来这里就是要一次改一批
        pItem->setToolTip(t.strPath);
    }
    m_pResult->clear();
    m_pResult->hide();
    // 20261027 ZJH P2-h1 评审 1：换进来先不让点「写入」（与「写入其它配方…」在同一个角上，双击的第二下会落到它上面、没看预览就写了）
    m_bArmed = false;
    const quint64 nGen = ++m_nArmGen;
    QTimer::singleShot(kArmMs, this, [this, nGen] {
        if (nGen != m_nArmGen) return;   // 20261027 ZJH 又换了一批：等新的那次
        m_bArmed = true;
        refreshPreview();
    });
    refreshPreview();
}

QString RecipePushPanel::resultText() const { return m_pResult->text(); }

void RecipePushPanel::refreshPreview() {
    QVector<PushPlan> vecPlans;
    qsizetype nChanges = 0;   // 20260929 ZJH 全部目标配方合计要改几处；与容器 size() 同型
    for (int i = 0; i < m_pTargets->count() && i < m_vecTargets.size(); ++i) {
        if (m_pTargets->item(i)->checkState() != Qt::Checked) continue;
        const PushTarget& t = m_vecTargets.at(i);
        const QString strLabel = pushTargetLabel(t.strName, t.strPath);   // 20260926 ZJH R14：「名（文件名）」，预览与审计同一个称呼
        vision::RecipeDoc doc;
        QString strErr;
        if (!doc.load(t.strPath, &strErr)) {
            PushPlan bad;
            bad.strRecipeName = strLabel;
            bad.strPath = t.strPath;
            bad.lstSkipped << QCoreApplication::translate("quartz::ui::RecipePushDialog", "读不了这份配方：%1").arg(strErr);
            vecPlans.push_back(bad);
            continue;
        }
        const PushPlan plan = planPush(doc, strLabel, t.strPath, m_vecItems, m_registry);   // 规划用的是拷贝，这里不写盘
        nChanges += plan.vecChanges.size();
        vecPlans.push_back(plan);
    }
    m_pPreview->setPlainText(vecPlans.isEmpty() ? QCoreApplication::translate("quartz::ui::RecipePushDialog", "（没有勾选目标配方）") : pushPlanText(vecPlans));
    m_pBtnWrite->setEnabled(nChanges > 0 && m_bArmed);   // 一处都不会改：没什么可写；20261027 ZJH 刚换进来：等一下
}

void RecipePushPanel::onWrite() {
    // 20260926 ZJH 写的时候**重读**每份文件再规划：预览到点「写入」之间文件可能被别的东西改过，按此刻的内容写
    QStringList lstResult;
    m_nWritten = 0;
    m_nChanged = 0;   // 20260926 ZJH R14：与 m_nWritten 同一处清零、同一处累加（只算真写成的份）
    int nFailed = 0;
    for (int i = 0; i < m_pTargets->count() && i < m_vecTargets.size(); ++i) {
        if (m_pTargets->item(i)->checkState() != Qt::Checked) continue;
        const PushTarget& t = m_vecTargets.at(i);
        const QString strLabel = pushTargetLabel(t.strName, t.strPath);   // 20260926 ZJH R14：结果与审计带文件名
        // 20261027 ZJH P2-h1 评审 2：页开着时换过型、它成了正在跑的那份——不写盘（内存那份存盘会把它盖掉）
        const QString strRunning = m_fnRunningPath ? m_fnRunningPath() : QString();
        if (!strRunning.isEmpty() && QFileInfo(strRunning).canonicalFilePath() == QFileInfo(t.strPath).canonicalFilePath()) {
            lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：现在正在跑，没写（要改它去属性面板）").arg(strLabel);
            continue;
        }
        vision::RecipeDoc doc;
        QString strErr;
        if (!doc.load(t.strPath, &strErr)) { lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：读不了，没写（%2）").arg(strLabel, strErr); ++nFailed; continue; }
        const PushPlan plan = planPush(doc, strLabel, t.strPath, m_vecItems, m_registry);
        if (plan.vecChanges.isEmpty()) { lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：值都一样，没写").arg(strLabel); continue; }
        if (!writePush(plan, doc, &strErr)) {
            lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：没写成（%2）").arg(strLabel, strErr);
            QZ_LOGW("RecipePush", QStringLiteral("写配方 %1 失败：%2").arg(t.strPath, strErr));
            ++nFailed;
            continue;
        }
        ++m_nWritten;
        m_nChanged += static_cast<int>(plan.vecChanges.size());   // 这一份真写进去的处数（= 这一份的审计条数）
        lstResult << QCoreApplication::translate("quartz::ui::RecipePushDialog", "「%1」：已写 %2 项，原文件已备份").arg(strLabel).arg(plan.vecChanges.size());
        QZ_LOGI("RecipePush", QStringLiteral("配方 %1 写入 %2 项参数").arg(t.strPath).arg(plan.vecChanges.size()));
    }
    // 20261027 ZJH P2-h1：结果写在块里（原来弹结果框）；预览按写完的文件重算（写过的再点「写入」就没什么可写了）
    m_pResult->setText(lstResult.join(QLatin1Char('\n')) + (nFailed > 0 ? QCoreApplication::translate("quartz::ui::RecipePushDialog", "\n\n有配方没写成，详见日志") : QString()));
    m_pResult->show();
    const int nWritten = m_nWritten;   // 20261027 ZJH 重算预览不动计数，先记下
    const int nChanged = m_nChanged;
    refreshPreview();
    emit written(nWritten, nChanged);
}

}
