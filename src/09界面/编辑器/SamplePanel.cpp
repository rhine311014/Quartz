// 20261027 ZJH A3-a3b 「样本」页（见头文件）
#include "SamplePanel.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "Theme.h"   // 20261027 ZJH 红 / 绿字取主题色
#include "ThemedStyle.h"   // 20261028 ZJH P3-e 评审（审核 V18）：红 / 绿字登记成跟主题

#include <QComboBox>     // 20261027 ZJH A4：训练在哪
#include <QDir>          // 20261027 ZJH A4：设置路径显示成本地写法
#include <QFrame>        // 20261027 ZJH A4：训练段上面的分隔线
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

SamplePanel::SamplePanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("wsSamplePage"));
    auto* pLay = new QVBoxLayout(this);
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pLay->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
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
    m_pMessage->setTextFormat(Qt::PlainText);   // 20261027 ZJH 同上
    for (QWidget* w : std::initializer_list<QWidget*>{m_pTitle, m_pModel, m_pCounts, m_pGate, m_pAddOk, m_pAddNg, m_pPickOk, m_pPickNg, m_pCancel, m_pOpen, m_pMessage}) pLay->addWidget(w);
    // 20261027 ZJH A4-a4c 训练段（同一页的下半截：一个功能最多两级窗口）
    auto* pLine = new QFrame(this);
    pLine->setFrameShape(QFrame::HLine);
    pLay->addWidget(pLine);
    m_pTrainTitle = new QLabel(tr("训练"), this);
    QFont fT = m_pTrainTitle->font();
    fT.setBold(true);
    m_pTrainTitle->setFont(fT);
    m_pWhere = new QComboBox(this);
    m_pWhere->setObjectName(QStringLiteral("trainWhere"));
    m_pWhere->addItem(tr("本机（只在停线时）"));
    m_pWhere->addItem(tr("训练机（推荐，不占生产机）"));
    m_pSend = new QPushButton(this);
    m_pSend->setObjectName(QStringLiteral("trainSend"));
    m_pTrain = new QLabel(this);
    m_pTrain->setObjectName(QStringLiteral("trainState"));
    m_pTrain->setWordWrap(true);
    m_pTrain->setTextFormat(Qt::PlainText);   // 20261027 ZJH 评审次要项：失败原因里带 <...> 不被当富文本吃掉
    m_pDeploy = new QPushButton(tr("部署到本配方"), this);
    m_pDeploy->setObjectName(QStringLiteral("trainDeploy"));
    m_pAbandon = new QPushButton(tr("放弃"), this);
    m_pAbandon->setObjectName(QStringLiteral("trainAbandon"));
    m_pRollback = new QPushButton(this);
    m_pRollback->setObjectName(QStringLiteral("trainRollback"));
    m_pImport = new QPushButton(tr("导入交付包…"), this);
    m_pImport->setObjectName(QStringLiteral("trainImport"));
    m_pImport->setToolTip(tr("在姊妹项目里训好、导出的交付包（目录里有 manifest.json 与 model.hdl）：核对种类后拷进本配方并部署"));
    m_pExe = new QPushButton(this);
    m_pExe->setObjectName(QStringLiteral("trainExe"));
    m_pShare = new QPushButton(this);
    m_pShare->setObjectName(QStringLiteral("trainShare"));
    auto* pRowAct = new QHBoxLayout();   // 20261027 ZJH 部署 / 放弃一行
    pRowAct->addWidget(m_pDeploy);
    pRowAct->addWidget(m_pAbandon);
    pLay->addWidget(m_pTrainTitle);
    pLay->addWidget(m_pWhere);
    pLay->addWidget(m_pSend);
    pLay->addWidget(m_pTrain);
    pLay->addLayout(pRowAct);
    pLay->addWidget(m_pRollback);
    pLay->addWidget(m_pImport);
    pLay->addWidget(m_pExe);
    pLay->addWidget(m_pShare);
    pLay->addStretch(1);
    connect(m_pWhere, &QComboBox::currentIndexChanged, this, [this](int n) { if (!m_bSyncing) emit whereChanged(n); });
    connect(m_pSend, &QPushButton::clicked, this, [this] { emit sendRequested(); });
    connect(m_pDeploy, &QPushButton::clicked, this, [this] { emit deployRequested(); });
    connect(m_pAbandon, &QPushButton::clicked, this, [this] { emit abandonRequested(); });
    connect(m_pRollback, &QPushButton::clicked, this, [this] { emit rollbackRequested(); });
    connect(m_pImport, &QPushButton::clicked, this, [this] { emit importRequested(); });
    connect(m_pExe, &QPushButton::clicked, this, [this] { emit sisterExeRequested(); });
    connect(m_pShare, &QPushButton::clicked, this, [this] { emit sharedRootRequested(); });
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
    m_pTitle->setText(s.strTitle);
    m_pModel->setText(s.strModel);
    // 20261027 ZJH 没有模型红字（原型：「还没有」红）；有模型照常色
    // 20261028 ZJH P3-e 评审（审核 V18）：登记成跟主题（原来烘死当时的令牌色）
    if (s.bModelMissing) bindThemedColor(m_pModel, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pModel);   // 20261028 ZJH 不缺模型：清掉行内样式（回落常规字色）
    m_pCounts->setText(s.strCounts);
    m_pGate->setText(s.strGate);
    bindThemedColor(m_pGate, s.bGateReady ? &ThemeTokens::colorOkText : &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e 评审（审核 V18）：够了绿、不够次要字色，跟主题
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
    // 20261027 ZJH A4-a4c 训练段
    m_bSyncing = true;   // 20261027 ZJH 按状态摆下拉不算用户选
    m_pWhere->setCurrentIndex(s.nWhere == 0 ? 0 : 1);
    m_bSyncing = false;
    m_pSend->setText(s.bAnomaly ? tr("送去训练") : tr("送去标注"));
    m_pSend->setEnabled(s.bCanSend);
    m_pSend->setToolTip(s.bCanSend ? (s.bAnomaly ? tr("用样本库里的 OK 图起姊妹项目工程训练（异常检测只用良品）；训完评估、打包，等你部署")
                                                 : tr("用样本库起一个姊妹项目工程：类别 / 缺陷在那边标注、训练、导出交付包，再点「导入交付包…」"))
                                   : s.strSendWhy);
    m_pTrain->setText(s.strTrain);
    m_pTrain->setVisible(!s.strTrain.isEmpty());
    // 20261028 ZJH P3-e 评审（审核 V18）：训练出错红字跟主题
    if (s.bTrainBad) bindThemedColor(m_pTrain, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pTrain);   // 20261028 ZJH 训练没出错：清掉行内样式（回落常规字色）
    m_pDeploy->setVisible(s.bCanDeploy);
    m_pAbandon->setVisible(s.bCanAbandon);
    m_pRollback->setVisible(s.bCanRollback);
    m_pRollback->setText(s.strRollback);
    m_pImport->setEnabled(s.bCanImport);
    m_pImport->setToolTip(s.bCanImport ? m_pImport->toolTip() : s.strImportWhy);
    m_pExe->setText(s.strSisterExe.isEmpty() ? tr("姊妹项目：没配（点这里选 QuartzDLTool.exe）") : tr("姊妹项目：%1").arg(QDir::toNativeSeparators(s.strSisterExe)));
    m_pShare->setText(s.strSharedRoot.isEmpty() ? tr("训练机共享目录：没配（点这里选）") : tr("训练机共享目录：%1").arg(QDir::toNativeSeparators(s.strSharedRoot)));
    // 20261027 ZJH 评审 I2：训练设置的两行（exe 会被 Quartz 起起来）没权限灰着、悬停说原因
    m_pExe->setEnabled(s.bCanSettings);
    m_pShare->setEnabled(s.bCanSettings);
    m_pExe->setToolTip(s.bCanSettings ? QString() : s.strSettingsWhy);
    m_pShare->setToolTip(m_pExe->toolTip());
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

bool SamplePanel::pressSend() {
    if (!m_pSend->isEnabled()) return false;
    m_pSend->click();
    return true;
}

bool SamplePanel::pressDeploy() {
    if (m_pDeploy->isHidden()) return false;   // 20261027 ZJH 藏着点不到
    m_pDeploy->click();
    return true;
}

bool SamplePanel::pressAbandon() {
    if (m_pAbandon->isHidden()) return false;
    m_pAbandon->click();
    return true;
}

bool SamplePanel::pressRollback() {
    if (m_pRollback->isHidden()) return false;
    m_pRollback->click();
    return true;
}

bool SamplePanel::pressImport() {
    if (!m_pImport->isEnabled()) return false;
    m_pImport->click();
    return true;
}

void SamplePanel::chooseWhere(int nWhere) { m_pWhere->setCurrentIndex(nWhere == 0 ? 0 : 1); }

bool SamplePanel::pressCancel() {
    if (m_pCancel->isHidden()) return false;   // 20261027 ZJH 没在挑：按钮不露（同点按钮：藏着点不到）
    m_pCancel->click();
    return true;   // 点了
}

}   // namespace quartz::ui
