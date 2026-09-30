// 20260926 ZJH B7 后半：「写入其它配方」窗（见 RecipePushDialog.h 头注）
#include "RecipePushDialog.h"
#include "Logger.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

RecipePushDialog::RecipePushDialog(const QVector<PushItem>& vecItems, const QVector<PushTarget>& vecTargets,
                                   const vision::ToolRegistry& registry, QWidget* pParent)
    : QDialog(pParent), m_vecItems(vecItems), m_vecTargets(vecTargets), m_registry(registry) {
    setWindowTitle(QCoreApplication::translate("quartz::ui::RecipePushDialog", "写入其它配方"));
    setModal(true);
    setSizeGripEnabled(true);
    auto* pRoot = new QVBoxLayout(this);
    auto* pHead = new QLabel(QCoreApplication::translate("quartz::ui::RecipePushDialog", "把勾选的 %1 项参数（正在跑那份的现值）写进下面勾选的配方文件。"
                                            "只改文件，不动正在跑的这份（要改它去属性面板）；目标配方下次换型时生效。"
                                            "写之前会先备份原文件（.bak-时间）。").arg(vecItems.size()), this);
    pHead->setWordWrap(true);
    pRoot->addWidget(pHead);

    m_pTargets = new QListWidget(this);
    for (const PushTarget& t : vecTargets) {
        auto* pItem = new QListWidgetItem(pushTargetLabel(t.strName, t.strPath), m_pTargets);   // 20260926 ZJH R14：带文件名，同名配方分得清
        pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
        pItem->setCheckState(Qt::Checked);   // 缺省全勾：来这里就是要一次改一批
        pItem->setToolTip(t.strPath);
    }
    m_pTargets->setMaximumHeight(160);
    pRoot->addWidget(m_pTargets);
    connect(m_pTargets, &QListWidget::itemChanged, this, [this](QListWidgetItem*) { refreshPreview(); });

    auto* pLbl = new QLabel(QCoreApplication::translate("quartz::ui::RecipePushDialog", "会写什么（按目标文件此刻的内容算）："), this);
    pRoot->addWidget(pLbl);
    m_pPreview = new QPlainTextEdit(this);
    m_pPreview->setReadOnly(true);
    m_pPreview->setLineWrapMode(QPlainTextEdit::NoWrap);
    pRoot->addWidget(m_pPreview, 1);

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_pBtnWrite = pButtons->button(QDialogButtonBox::Ok);
    m_pBtnWrite->setText(QCoreApplication::translate("quartz::ui::RecipePushDialog", "写入"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::RecipePushDialog", "取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &RecipePushDialog::onWrite);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pRoot->addWidget(pButtons);
    resize(720, 520);
    refreshPreview();
}

void RecipePushDialog::refreshPreview() {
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
    m_pBtnWrite->setEnabled(nChanges > 0);   // 一处都不会改：没什么可写
}

void RecipePushDialog::onWrite() {
    // 20260926 ZJH 写的时候**重读**每份文件再规划：预览到点「写入」之间文件可能被别的东西改过，按此刻的内容写
    QStringList lstResult;
    m_nWritten = 0;
    m_nChanged = 0;   // 20260926 ZJH R14：与 m_nWritten 同一处清零、同一处累加（只算真写成的份）
    int nFailed = 0;
    for (int i = 0; i < m_pTargets->count() && i < m_vecTargets.size(); ++i) {
        if (m_pTargets->item(i)->checkState() != Qt::Checked) continue;
        const PushTarget& t = m_vecTargets.at(i);
        const QString strLabel = pushTargetLabel(t.strName, t.strPath);   // 20260926 ZJH R14：结果框与审计带文件名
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
    QMessageBox::information(this, QCoreApplication::translate("quartz::ui::RecipePushDialog", "写入其它配方"),
                             lstResult.join(QLatin1Char('\n')) + (nFailed > 0 ? QCoreApplication::translate("quartz::ui::RecipePushDialog", "\n\n有配方没写成，详见日志") : QString()));
    accept();
}

}
