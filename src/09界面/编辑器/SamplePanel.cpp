// 20261027 ZJH A3-a3b 「样本」页（见头文件）
#include "SamplePanel.h"
#include "Theme.h"   // 20261027 ZJH 红 / 绿字取主题色

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

SamplePanel::SamplePanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("wsSamplePage"));
    auto* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(8, 8, 8, 8);
    pLay->setSpacing(6);
    m_pTitle = new QLabel(this);
    m_pTitle->setObjectName(QStringLiteral("sampleTitle"));
    QFont f = m_pTitle->font();
    f.setBold(true);
    m_pTitle->setFont(f);
    m_pModel = new QLabel(this);
    m_pModel->setObjectName(QStringLiteral("sampleModel"));
    m_pModel->setWordWrap(true);
    m_pCounts = new QLabel(this);
    m_pCounts->setObjectName(QStringLiteral("sampleCounts"));
    m_pCounts->setWordWrap(true);
    m_pGate = new QLabel(this);
    m_pGate->setObjectName(QStringLiteral("sampleGate"));
    m_pGate->setWordWrap(true);
    m_pAddOk = new QPushButton(tr("当前图加为 OK"), this);
    m_pAddOk->setObjectName(QStringLiteral("sampleAddOk"));
    m_pAddNg = new QPushButton(tr("当前图加为 NG"), this);
    m_pAddNg->setObjectName(QStringLiteral("sampleAddNg"));
    m_pPickOk = new QPushButton(this);
    m_pPickOk->setObjectName(QStringLiteral("samplePickOk"));
    m_pPickNg = new QPushButton(this);
    m_pPickNg->setObjectName(QStringLiteral("samplePickNg"));
    m_pOpen = new QPushButton(tr("打开样本文件夹"), this);
    m_pOpen->setObjectName(QStringLiteral("sampleOpen"));
    m_pCancel = new QPushButton(tr("停止挑图"), this);   // 20261027 ZJH A3 评审 I6：挑的时候露
    m_pCancel->setObjectName(QStringLiteral("sampleCancel"));
    m_pCancel->setToolTip(tr("当前这张跑完就停；已经存下的照样入库（一步撤销）"));
    m_pMessage = new QLabel(this);
    m_pMessage->setObjectName(QStringLiteral("sampleMessage"));
    m_pMessage->setWordWrap(true);
    for (QWidget* w : std::initializer_list<QWidget*>{m_pTitle, m_pModel, m_pCounts, m_pGate, m_pAddOk, m_pAddNg, m_pPickOk, m_pPickNg, m_pCancel, m_pOpen, m_pMessage}) pLay->addWidget(w);
    pLay->addStretch(1);
    connect(m_pAddOk, &QPushButton::clicked, this, [this] { emit addCurrentRequested(true); });
    connect(m_pAddNg, &QPushButton::clicked, this, [this] { emit addCurrentRequested(false); });
    connect(m_pPickOk, &QPushButton::clicked, this, [this] { emit pickRequested(true); });
    connect(m_pPickNg, &QPushButton::clicked, this, [this] { emit pickRequested(false); });
    connect(m_pOpen, &QPushButton::clicked, this, [this] { emit openFolderRequested(); });
    connect(m_pCancel, &QPushButton::clicked, this, [this] { emit cancelRequested(); });
    setState(SamplePanelState());
}

void SamplePanel::setState(const SamplePanelState& s) {
    m_state = s;
    const ThemeTokens& tk = Theme::instance().tokens();
    m_pTitle->setText(s.strTitle);
    m_pModel->setText(s.strModel);
    // 20261027 ZJH 没有模型红字（原型：「还没有」红）；有模型照常色
    m_pModel->setStyleSheet(s.bModelMissing ? QStringLiteral("color: %1;").arg(tk.colorNgText.name()) : QString());
    m_pCounts->setText(s.strCounts);
    m_pGate->setText(s.strGate);
    m_pGate->setStyleSheet(s.bGateReady ? QStringLiteral("color: %1;").arg(tk.colorOkText.name()) : QStringLiteral("color: %1;").arg(tk.colorTextDim.name()));
    m_pAddOk->setEnabled(s.bCanAddCurrent);
    m_pAddNg->setEnabled(s.bCanAddCurrent);
    m_pAddOk->setToolTip(s.bCanAddCurrent ? tr("把这个工具最近一次试跑送进模型的那张图存进样本库") : s.strAddWhy);
    // 20261027 ZJH A3 评审次要项：NG 按钮多一句——整件判 NG 不一定是这个工具看的那块 NG
    const QString strNgNote = tr("注意：整件判 NG 不一定是这个工具看的那块有缺陷，分类 / 分割的标注在姊妹项目里再核一遍");
    m_pAddNg->setToolTip(s.bCanAddCurrent ? m_pAddOk->toolTip() + QLatin1Char('\n') + strNgNote : s.strAddWhy);
    m_pPickOk->setText(tr("从生产里挑 %1 张 OK").arg(s.nPickOk));
    m_pPickNg->setText(tr("从生产 NG 里挑 %1 张").arg(s.nPickNg));
    m_pPickOk->setEnabled(s.bCanPick);
    m_pPickNg->setEnabled(s.bCanPick);
    m_pPickOk->setToolTip(s.bCanPick ? tr("最近的生产图里按判定挑、跳过已在库里的，逐张试跑取送进模型的那张图") : s.strPickWhy);
    m_pPickNg->setToolTip(s.bCanPick ? m_pPickOk->toolTip() + QLatin1Char('\n') + strNgNote : s.strPickWhy);
    m_pCancel->setVisible(s.bPicking);
    m_pOpen->setEnabled(s.bHasDir);
    m_pMessage->setText(s.strMessage);
    m_pMessage->setVisible(!s.strMessage.isEmpty());
}

bool SamplePanel::pressAddCurrent(bool bOk) {
    QPushButton* p = bOk ? m_pAddOk : m_pAddNg;
    if (!p->isEnabled()) return false;
    p->click();   // 20261027 ZJH 与点按钮同一条路
    return true;
}

bool SamplePanel::pressPick(bool bOk) {
    QPushButton* p = bOk ? m_pPickOk : m_pPickNg;
    if (!p->isEnabled()) return false;
    p->click();
    return true;
}

bool SamplePanel::pressCancel() {
    if (m_pCancel->isHidden()) return false;   // 20261027 ZJH 没在挑：按钮不露（同点按钮：藏着点不到）
    m_pCancel->click();
    return true;   // 点了
}

}   // namespace quartz::ui
