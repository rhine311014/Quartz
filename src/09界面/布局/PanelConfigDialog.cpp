// 20260915 ZJH M8-T3 第三刀：见 PanelConfigDialog.h 头注
#include "PanelConfigDialog.h"
#include "BoundLookup.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

namespace quartz::ui {

PanelConfigDialog::PanelConfigDialog(const PanelCatalog& catalog, QWidget* pParent) : QDialog(pParent), m_catalog(catalog) {
    setWindowTitle(QStringLiteral("添加控件"));
    setModal(true);
    auto* pForm = new QFormLayout(this);
    m_pKind = new QComboBox(this);
    for (const QString& strKind : instanceKinds()) m_pKind->addItem(kindTitle(strKind), strKind);
    pForm->addRow(QStringLiteral("种类"), m_pKind);

    m_pStation = new QComboBox(this);
    m_pStation->setEditable(true);
    m_pStation->addItems(m_catalog.stations);
    m_pLblStation = new QLabel(QStringLiteral("工位"), this);
    pForm->addRow(m_pLblStation, m_pStation);

    m_pSource = new QComboBox(this);
    m_pSource->setEditable(true);
    m_pLblSource = new QLabel(QStringLiteral("结果键"), this);
    pForm->addRow(m_pLblSource, m_pSource);

    m_pAction = new QComboBox(this);
    for (BoundAction a : allActions()) m_pAction->addItem(actionTitle(a), actionKey(a));
    m_pLblAction = new QLabel(QStringLiteral("动作"), this);
    pForm->addRow(m_pLblAction, m_pAction);

    m_pLabel = new QLineEdit(this);
    m_pLabel->setPlaceholderText(QStringLiteral("留空按「工位 · 结果键」/ 动作名"));
    pForm->addRow(QStringLiteral("标题"), m_pLabel);

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("添加"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pForm->addRow(pButtons);

    connect(m_pKind, &QComboBox::currentIndexChanged, this, [this](int) { refreshFields(); });
    connect(m_pStation, &QComboBox::currentTextChanged, this, [this](const QString&) { refreshFields(); });
    refreshFields();
}

void PanelConfigDialog::refreshFields() {
    const QString strKind = kind();
    const bool bStation = (strKind != QLatin1String(PanelId::kButton));
    const bool bSource = (strKind == QLatin1String(PanelId::kNumeric) || strKind == QLatin1String(PanelId::kIndicator));
    const bool bAction = (strKind == QLatin1String(PanelId::kButton));
    m_pLblStation->setVisible(bStation); m_pStation->setVisible(bStation);
    m_pLblSource->setVisible(bSource);   m_pSource->setVisible(bSource);
    m_pLblAction->setVisible(bAction);   m_pAction->setVisible(bAction);
    // 20260915 ZJH 来源键列表跟工位走；指示灯多一项「（整个工位的判定）」= 空键。手填的文字保留
    const QString strKeep = m_pSource->currentText();
    m_pSource->clear();
    if (strKind == QLatin1String(PanelId::kIndicator)) m_pSource->addItem(QStringLiteral("（整个工位的判定）"), QString());
    for (const QString& s : m_catalog.sources.value(m_pStation->currentText())) m_pSource->addItem(s, s);
    if (!strKeep.isEmpty() && m_pSource->findText(strKeep) < 0 && strKeep != QStringLiteral("（整个工位的判定）")) m_pSource->setEditText(strKeep);
}

QString PanelConfigDialog::kind() const {
    return m_pKind->currentData().toString();
}

QVariantMap PanelConfigDialog::config() const {
    QVariantMap cfg;
    const QString strKind = kind();
    if (strKind == QLatin1String(PanelId::kButton)) {
        cfg.insert(QStringLiteral("action"), m_pAction->currentData().toString());
    } else {
        cfg.insert(QStringLiteral("station"), m_pStation->currentText().trimmed());
        if (strKind != QLatin1String(PanelId::kView)) {
            // 20260915 ZJH 下拉选中的条目用它的 data（「（整个工位的判定）」→ 空键）；手填的用文字本身
            const int nIdx = m_pSource->findText(m_pSource->currentText());
            cfg.insert(QStringLiteral("source"), nIdx >= 0 ? m_pSource->itemData(nIdx).toString() : m_pSource->currentText().trimmed());
        }
    }
    if (!m_pLabel->text().trimmed().isEmpty()) cfg.insert(QStringLiteral("label"), m_pLabel->text().trimmed());
    return cfg;
}

}
