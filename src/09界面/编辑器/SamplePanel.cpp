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

// 20261031 ZJH 构造：上半是样本段，分隔线以下是训练段，按钮全部只发信号
SamplePanel::SamplePanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("wsSamplePage"));                  // 20261031 ZJH 给本页起对象名，按名字查找部件时用
    auto* pLay = new QVBoxLayout(this);     // 20261031 ZJH 竖排布局，本页自己当容器
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pLay->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pTitle = new QLabel(this);            // 20261031 ZJH 小标题
    m_pTitle->setObjectName(QStringLiteral("sampleTitle"));         // 20261031 ZJH 对象名供用例定位
    QFont f = m_pTitle->font();             // 20261031 ZJH 取小标题当前字体
    f.setBold(true);                        // 20261031 ZJH 加粗
    m_pTitle->setFont(f);                   // 20261031 ZJH 设回小标题
    m_pModel = new QLabel(this);            // 20261031 ZJH 模型一行
    m_pModel->setObjectName(QStringLiteral("sampleModel"));  // 20261031 ZJH 对象名供用例定位
    m_pModel->setWordWrap(true);            // 20261031 ZJH 长句折行显示
    m_pCounts = new QLabel(this);           // 20261031 ZJH 样本计数一行
    m_pCounts->setObjectName(QStringLiteral("sampleCounts"));  // 20261031 ZJH 对象名供用例定位
    m_pCounts->setWordWrap(true);           // 20261031 ZJH 长句折行显示
    m_pGate = new QLabel(this);             // 20261031 ZJH 门槛一句
    m_pGate->setObjectName(QStringLiteral("sampleGate"));      // 20261031 ZJH 对象名供用例定位
    m_pGate->setWordWrap(true);             // 20261031 ZJH 长句折行显示
    m_pAddOk = new QPushButton(tr("当前图加为 OK"), this);          // 20261031 ZJH 把当前图存为 OK 样本
    m_pAddOk->setObjectName(QStringLiteral("sampleAddOk"));    // 20261031 ZJH 对象名供用例定位
    m_pAddNg = new QPushButton(tr("当前图加为 NG"), this);          // 20261031 ZJH 把当前图存为 NG 样本
    m_pAddNg->setObjectName(QStringLiteral("sampleAddNg"));    // 20261031 ZJH 对象名供用例定位
    m_pPickOk = new QPushButton(this);  // 20261031 ZJH 从生产图里挑 OK，文字在 setState 里带张数
    m_pPickOk->setObjectName(QStringLiteral("samplePickOk"));  // 20261031 ZJH 对象名供用例定位
    m_pPickNg = new QPushButton(this);  // 20261031 ZJH 从生产 NG 里挑，文字在 setState 里带张数
    m_pPickNg->setObjectName(QStringLiteral("samplePickNg"));  // 20261031 ZJH 对象名供用例定位
    m_pOpen = new QPushButton(tr("打开样本文件夹"), this);            // 20261031 ZJH 打开样本目录
    m_pOpen->setObjectName(QStringLiteral("sampleOpen"));      // 20261031 ZJH 对象名供用例定位
    m_pCancel = new QPushButton(tr("停止挑图"), this);   // 20261027 ZJH A3 评审 I6：挑的时候露
    m_pCancel->setObjectName(QStringLiteral("sampleCancel"));  // 20261031 ZJH 对象名供用例定位
    m_pCancel->setToolTip(tr("当前这张跑完就停；已经存下的照样入库（一步撤销）"));     // 20261031 ZJH 悬停说明停下时已存的怎么处理
    m_pMessage = new QLabel(this);              // 20261031 ZJH 最近一次动作的结果
    m_pMessage->setObjectName(QStringLiteral("sampleMessage"));  // 20261031 ZJH 对象名供用例定位
    m_pMessage->setWordWrap(true);              // 20261031 ZJH 长句折行显示
    m_pMessage->setTextFormat(Qt::PlainText);   // 20261027 ZJH 同上
    // 20261031 ZJH 样本段控件按上面的先后逐个排进竖排布局
    for (QWidget* w : std::initializer_list<QWidget*>{m_pTitle, m_pModel, m_pCounts, m_pGate, m_pAddOk, m_pAddNg, m_pPickOk, m_pPickNg, m_pCancel, m_pOpen, m_pMessage}) pLay->addWidget(w);
    // 20261027 ZJH A4-a4c 训练段（同一页的下半截：一个功能最多两级窗口）
    auto* pLine = new QFrame(this);
    pLine->setFrameShape(QFrame::HLine);  // 20261031 ZJH 画成一条横线
    pLay->addWidget(pLine);               // 20261031 ZJH 分隔线排在样本段之后
    m_pTrainTitle = new QLabel(tr("训练"), this);  // 20261031 ZJH 训练段小标题
    QFont fT = m_pTrainTitle->font();            // 20261031 ZJH 取小标题当前字体
    fT.setBold(true);                     // 20261031 ZJH 加粗
    m_pTrainTitle->setFont(fT);           // 20261031 ZJH 设回小标题
    m_pWhere = new QComboBox(this);       // 20261031 ZJH 训练在哪的下拉
    m_pWhere->setObjectName(QStringLiteral("trainWhere"));  // 20261031 ZJH 对象名供用例定位
    m_pWhere->addItem(tr("本机（只在停线时）"));                     // 20261031 ZJH 下标 0：本机
    m_pWhere->addItem(tr("训练机（推荐，不占生产机）"));                 // 20261031 ZJH 下标 1：训练机
    m_pSend = new QPushButton(this);                        // 20261031 ZJH 送去训练或送去标注，文字在 setState 里定
    m_pSend->setObjectName(QStringLiteral("trainSend"));    // 20261031 ZJH 对象名供用例定位
    m_pTrain = new QLabel(this);              // 20261031 ZJH 训练进度或评估一句
    m_pTrain->setObjectName(QStringLiteral("trainState"));  // 20261031 ZJH 对象名供用例定位
    m_pTrain->setWordWrap(true);              // 20261031 ZJH 长句折行显示
    m_pTrain->setTextFormat(Qt::PlainText);   // 20261027 ZJH 评审次要项：失败原因里带 <...> 不被当富文本吃掉
    m_pDeploy = new QPushButton(tr("部署到本配方"), this);        // 20261031 ZJH 训好后部署到本配方
    m_pDeploy->setObjectName(QStringLiteral("trainDeploy"));  // 20261031 ZJH 对象名供用例定位
    m_pAbandon = new QPushButton(tr("放弃"), this);             // 20261031 ZJH 放弃在途或待部署的那一单
    m_pAbandon->setObjectName(QStringLiteral("trainAbandon"));  // 20261031 ZJH 对象名供用例定位
    m_pRollback = new QPushButton(this);                        // 20261031 ZJH 退回上一版模型，文字在 setState 里带版本名
    m_pRollback->setObjectName(QStringLiteral("trainRollback"));  // 20261031 ZJH 对象名供用例定位
    m_pImport = new QPushButton(tr("导入交付包…"), this);              // 20261031 ZJH 导入姊妹项目导出的交付包
    m_pImport->setObjectName(QStringLiteral("trainImport"));      // 20261031 ZJH 对象名供用例定位
    // 20261031 ZJH 悬停说明交付包是什么、导入做什么
    m_pImport->setToolTip(tr("在姊妹项目里训好、导出的交付包（目录里有 manifest.json 与 model.hdl）：核对种类后拷进本配方并部署"));
    m_pExe = new QPushButton(this);  // 20261031 ZJH 姊妹项目程序路径，点了选 exe
    m_pExe->setObjectName(QStringLiteral("trainExe"));            // 20261031 ZJH 对象名供用例定位
    m_pShare = new QPushButton(this);    // 20261031 ZJH 训练机共享目录，点了选目录
    m_pShare->setObjectName(QStringLiteral("trainShare"));        // 20261031 ZJH 对象名供用例定位
    auto* pRowAct = new QHBoxLayout();   // 20261027 ZJH 部署 / 放弃一行
    pRowAct->addWidget(m_pDeploy);       // 20261031 ZJH 部署在左
    pRowAct->addWidget(m_pAbandon);      // 20261031 ZJH 放弃在右
    pLay->addWidget(m_pTrainTitle);      // 20261031 ZJH 训练段：小标题
    pLay->addWidget(m_pWhere);           // 20261031 ZJH 训练在哪
    pLay->addWidget(m_pSend);            // 20261031 ZJH 送去训练或标注
    pLay->addWidget(m_pTrain);           // 20261031 ZJH 进度一句
    pLay->addLayout(pRowAct);            // 20261031 ZJH 部署与放弃一行
    pLay->addWidget(m_pRollback);        // 20261031 ZJH 退回上一版
    pLay->addWidget(m_pImport);          // 20261031 ZJH 导入交付包
    pLay->addWidget(m_pExe);             // 20261031 ZJH 姊妹项目路径
    pLay->addWidget(m_pShare);           // 20261031 ZJH 共享目录
    pLay->addStretch(1);                 // 20261031 ZJH 余下空白压到底部
    connect(m_pWhere, &QComboBox::currentIndexChanged, this, [this](int n) { if (!m_bSyncing) emit whereChanged(n); });  // 20261031 ZJH 用户改了训练在哪才发，按状态摆下拉时不发
    connect(m_pSend, &QPushButton::clicked, this, [this] { emit sendRequested(); });  // 20261031 ZJH 送去训练或标注
    connect(m_pDeploy, &QPushButton::clicked, this, [this] { emit deployRequested(); });  // 20261031 ZJH 部署
    connect(m_pAbandon, &QPushButton::clicked, this, [this] { emit abandonRequested(); });  // 20261031 ZJH 放弃
    connect(m_pRollback, &QPushButton::clicked, this, [this] { emit rollbackRequested(); });  // 20261031 ZJH 退回上一版
    connect(m_pImport, &QPushButton::clicked, this, [this] { emit importRequested(); });      // 20261031 ZJH 导入交付包
    connect(m_pExe, &QPushButton::clicked, this, [this] { emit sisterExeRequested(); });      // 20261031 ZJH 选姊妹项目程序
    connect(m_pShare, &QPushButton::clicked, this, [this] { emit sharedRootRequested(); });   // 20261031 ZJH 选共享目录
    connect(m_pAddOk, &QPushButton::clicked, this, [this] { emit addCurrentRequested(true); });  // 20261031 ZJH 当前图加为 OK
    connect(m_pAddNg, &QPushButton::clicked, this, [this] { emit addCurrentRequested(false); });  // 20261031 ZJH 当前图加为 NG
    connect(m_pPickOk, &QPushButton::clicked, this, [this] { emit pickRequested(true); });        // 20261031 ZJH 从生产里挑 OK
    connect(m_pPickNg, &QPushButton::clicked, this, [this] { emit pickRequested(false); });       // 20261031 ZJH 从生产 NG 里挑
    connect(m_pOpen, &QPushButton::clicked, this, [this] { emit openFolderRequested(); });        // 20261031 ZJH 打开样本文件夹
    connect(m_pCancel, &QPushButton::clicked, this, [this] { emit cancelRequested(); });          // 20261031 ZJH 停止挑图
    setState(SamplePanelState());  // 20261031 ZJH 起始按缺省状态摆：能按的灰着，部署、放弃、退回藏着
}

// 20261031 ZJH 按控制器算好的状态刷新整页
void SamplePanel::setState(const SamplePanelState& s) {
    m_state = s;  // 20261031 ZJH 记下状态，用例读它核对
    m_pTitle->setText(s.strTitle);  // 20261031 ZJH 小标题
    m_pModel->setText(s.strModel);  // 20261031 ZJH 模型一行
    // 20261027 ZJH 没有模型红字（原型：「还没有」红）；有模型照常色
    // 20261028 ZJH P3-e 评审（审核 V18）：登记成跟主题（原来烘死当时的令牌色）
    if (s.bModelMissing) bindThemedColor(m_pModel, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pModel);   // 20261028 ZJH 不缺模型：清掉行内样式（回落常规字色）
    m_pCounts->setText(s.strCounts);   // 20261031 ZJH 样本计数
    m_pGate->setText(s.strGate);       // 20261031 ZJH 门槛一句
    bindThemedColor(m_pGate, s.bGateReady ? &ThemeTokens::colorOkText : &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e 评审（审核 V18）：够了绿、不够次要字色，跟主题
    m_pAddOk->setEnabled(s.bCanAddCurrent);  // 20261031 ZJH 有当前图才能加 OK
    m_pAddNg->setEnabled(s.bCanAddCurrent);  // 20261031 ZJH 有当前图才能加 NG
    // 20261031 ZJH 能按时说明存的是哪张图，灰着时说原因
    m_pAddOk->setToolTip(s.bCanAddCurrent ? tr("把这个工具最近一次试跑送进模型的那张图存进样本库") : s.strAddWhy);
    // 20261027 ZJH A3 评审次要项：NG 按钮多一句——整件判 NG 不一定是这个工具看的那块 NG
    const QString strNgNote = tr("注意：整件判 NG 不一定是这个工具看的那块有缺陷，分类 / 分割的标注在姊妹项目里再核一遍");
    // 20261031 ZJH NG 按钮在 OK 那句后面再补一句提醒
    m_pAddNg->setToolTip(s.bCanAddCurrent ? m_pAddOk->toolTip() + QLatin1Char('\n') + strNgNote : s.strAddWhy);
    m_pPickOk->setText(tr("从生产里挑 %1 张 OK").arg(s.nPickOk));  // 20261031 ZJH 按钮上写一次挑几张 OK
    m_pPickNg->setText(tr("从生产 NG 里挑 %1 张").arg(s.nPickNg));  // 20261031 ZJH 按钮上写一次挑几张 NG
    m_pPickOk->setEnabled(s.bCanPick);                        // 20261031 ZJH 能不能挑
    m_pPickNg->setEnabled(s.bCanPick);                        // 20261031 ZJH 能不能挑
    // 20261031 ZJH 能按时说明怎么挑，灰着时说原因
    m_pPickOk->setToolTip(s.bCanPick ? tr("最近的生产图里按判定挑、跳过已在库里的，逐张试跑取送进模型的那张图") : s.strPickWhy);
    // 20261031 ZJH NG 按钮同样补那句提醒
    m_pPickNg->setToolTip(s.bCanPick ? m_pPickOk->toolTip() + QLatin1Char('\n') + strNgNote : s.strPickWhy);
    m_pCancel->setVisible(s.bPicking);                        // 20261031 ZJH 正在挑时才露「停止挑图」
    m_pOpen->setEnabled(s.bHasDir);  // 20261031 ZJH 样本目录建过才能打开
    m_pMessage->setText(s.strMessage);                        // 20261031 ZJH 最近一次动作的结果
    m_pMessage->setVisible(!s.strMessage.isEmpty());          // 20261031 ZJH 没有结果时整行藏起
    // 20261027 ZJH A4-a4c 训练段
    m_bSyncing = true;   // 20261027 ZJH 按状态摆下拉不算用户选
    m_pWhere->setCurrentIndex(s.nWhere == 0 ? 0 : 1);         // 20261031 ZJH 按状态选中训练在哪
    m_bSyncing = false;  // 20261031 ZJH 摆完，之后的改动算用户选的
    m_pSend->setText(s.bAnomaly ? tr("送去训练") : tr("送去标注"));   // 20261031 ZJH 异常检测写送去训练，分类与分割写送去标注
    m_pSend->setEnabled(s.bCanSend);  // 20261031 ZJH 能不能送
    // 20261031 ZJH 能按时按种类说明送去做什么，灰着时说原因
    m_pSend->setToolTip(s.bCanSend ? (s.bAnomaly ? tr("用样本库里的 OK 图起姊妹项目工程训练（异常检测只用良品）；训完评估、打包，等你部署")
                                                 : tr("用样本库起一个姊妹项目工程：类别 / 缺陷在那边标注、训练、导出交付包，再点「导入交付包…」"))
                                   : s.strSendWhy);
    m_pTrain->setText(s.strTrain);  // 20261031 ZJH 进度或评估一句
    m_pTrain->setVisible(!s.strTrain.isEmpty());  // 20261031 ZJH 没有内容时整行藏起
    // 20261028 ZJH P3-e 评审（审核 V18）：训练出错红字跟主题
    if (s.bTrainBad) bindThemedColor(m_pTrain, &ThemeTokens::colorNgText);
    else clearThemedStyle(m_pTrain);   // 20261028 ZJH 训练没出错：清掉行内样式（回落常规字色）
    m_pDeploy->setVisible(s.bCanDeploy);  // 20261031 ZJH 能部署才露
    m_pAbandon->setVisible(s.bCanAbandon);  // 20261031 ZJH 能放弃才露
    m_pRollback->setVisible(s.bCanRollback);  // 20261031 ZJH 有上一版才露
    m_pRollback->setText(s.strRollback);      // 20261031 ZJH 「退回」加上一版的名字
    m_pImport->setEnabled(s.bCanImport);      // 20261031 ZJH 能不能导入
    m_pImport->setToolTip(s.bCanImport ? m_pImport->toolTip() : s.strImportWhy);  // 20261031 ZJH 能按时沿用按钮此刻挂着的提示，灰着时换成原因
    // 20261031 ZJH 姊妹项目一行：没配就提示点这里选，配了就显示路径
    m_pExe->setText(s.strSisterExe.isEmpty() ? tr("姊妹项目：没配（点这里选 QuartzDLTool.exe）") : tr("姊妹项目：%1").arg(QDir::toNativeSeparators(s.strSisterExe)));
    // 20261031 ZJH 共享目录一行：没配就提示点这里选，配了就显示路径
    m_pShare->setText(s.strSharedRoot.isEmpty() ? tr("训练机共享目录：没配（点这里选）") : tr("训练机共享目录：%1").arg(QDir::toNativeSeparators(s.strSharedRoot)));
    // 20261027 ZJH 评审 I2：训练设置的两行（exe 会被 Quartz 起起来）没权限灰着、悬停说原因
    m_pExe->setEnabled(s.bCanSettings);
    m_pShare->setEnabled(s.bCanSettings);  // 20261031 ZJH 能不能改共享目录
    m_pExe->setToolTip(s.bCanSettings ? QString() : s.strSettingsWhy);  // 20261031 ZJH 灰着时悬停说原因
    m_pShare->setToolTip(m_pExe->toolTip());  // 20261031 ZJH 两行用同一句原因
}

// 20261031 ZJH 用例口子：按「当前图加为 OK / NG」
bool SamplePanel::pressAddCurrent(bool bOk) {
    QPushButton* p = bOk ? m_pAddOk : m_pAddNg;  // 20261031 ZJH 按 OK 还是 NG 取对应按钮
    if (!p->isEnabled()) return false;           // 20261031 ZJH 灰着按不了
    p->click();   // 20261027 ZJH 与点按钮同一条路
    return true;  // 20261031 ZJH 已按下
}

// 20261031 ZJH 用例口子：按「从生产里挑 OK / NG」
bool SamplePanel::pressPick(bool bOk) {
    QPushButton* p = bOk ? m_pPickOk : m_pPickNg;  // 20261031 ZJH 按 OK 还是 NG 取对应按钮
    if (!p->isEnabled()) return false;             // 20261031 ZJH 灰着按不了
    p->click();  // 20261031 ZJH 与点按钮同一条路
    return true;  // 20261031 ZJH 已按下
}

// 20261031 ZJH 用例口子：按「送去训练 / 送去标注」
bool SamplePanel::pressSend() {
    if (!m_pSend->isEnabled()) return false;  // 20261031 ZJH 灰着按不了
    m_pSend->click();  // 20261031 ZJH 与点按钮同一条路
    return true;       // 20261031 ZJH 已按下
}

// 20261031 ZJH 用例口子：按「部署到本配方」
bool SamplePanel::pressDeploy() {
    if (m_pDeploy->isHidden()) return false;   // 20261027 ZJH 藏着点不到
    m_pDeploy->click();                        // 20261031 ZJH 与点按钮同一条路
    return true;  // 20261031 ZJH 已按下
}

// 20261031 ZJH 用例口子：按「放弃」
bool SamplePanel::pressAbandon() {
    if (m_pAbandon->isHidden()) return false;  // 20261031 ZJH 藏着点不到
    m_pAbandon->click();                       // 20261031 ZJH 与点按钮同一条路
    return true;  // 20261031 ZJH 已按下
}

// 20261031 ZJH 用例口子：按「退回上一版」
bool SamplePanel::pressRollback() {
    if (m_pRollback->isHidden()) return false;  // 20261031 ZJH 藏着点不到
    m_pRollback->click();                       // 20261031 ZJH 与点按钮同一条路
    return true;  // 20261031 ZJH 已按下
}

// 20261031 ZJH 用例口子：按「导入交付包」
bool SamplePanel::pressImport() {
    if (!m_pImport->isEnabled()) return false;  // 20261031 ZJH 灰着按不了
    m_pImport->click();  // 20261031 ZJH 与点按钮同一条路
    return true;         // 20261031 ZJH 已按下
}

void SamplePanel::chooseWhere(int nWhere) { m_pWhere->setCurrentIndex(nWhere == 0 ? 0 : 1); }  // 20261031 ZJH 用例口子：选训练在哪，0 本机、其余训练机

// 20261031 ZJH 用例口子：按「停止挑图」
bool SamplePanel::pressCancel() {
    if (m_pCancel->isHidden()) return false;   // 20261027 ZJH 没在挑：按钮不露（同点按钮：藏着点不到）
    m_pCancel->click();                        // 20261031 ZJH 与点按钮同一条路
    return true;   // 点了
}

}   // namespace quartz::ui
