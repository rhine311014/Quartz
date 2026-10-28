// 20261011 ZJH Q2c-T9：模板制作页。三栏怎么摆、谁做决策见 TemplatePage.h
#include "TemplatePage.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气

#include "ElidedChip.h"     // 「图：…」标签（会让路，不撑宽中栏）
#include "IconNames.h"      // 20261028 ZJH P3-b：「高级」开合箭头的图标名
#include "Icons.h"          // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"  // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"      // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌
#include "HalconView.h"     // 图上编辑（模型框手柄、拖框、点击、半透明区域、标记）
#include "PreviewStrip.h"   // 自己的一份预览条
#include "RecordView.h"     // 评估那一轮的显示数据
#include "DisplayPack.h"    // 20261026 ZJH P2-t2：没找到时往显示包里补参考轮廓
#include "TemplateEffectBar.h"   // 20261026 ZJH P2-t2：图下沿效果条
#include "TemplateErase.h"       // 20261026 ZJH P2-t5：擦边的点中半径

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFileInfo>     // 20261011 ZJH Q2c 评审 F23：「保存在」取目录
#include <QFormLayout>
#include <QGridLayout>   // 20261026 ZJH P2-t1：建模参数一行三格
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHideEvent>
#include <QJsonDocument>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>   // 20261021 ZJH Q16b-P3：取样时 Esc 退出
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QTimer>      // 20261011 ZJH Q2c 评审 F2 / F22：推迟重建、删除确认的 3 秒
#include <algorithm>   // std::min
#include <cmath>       // std::abs
#include <utility>     // std::pair（工具按钮与编号）

namespace quartz::ui {

namespace {
// 20261011 ZJH 一行键值（右栏「用在 / 掩模 / 原点」）
QLabel* valueLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);
    p->setWordWrap(true);   // 20261011 ZJH 长路径折行，不撑宽右栏（全屏窗口被撑出屏幕的老坑）
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return p;
}
// 20261011 ZJH 小节标题
QLabel* sectionLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);
    QFont f = p->font();
    f.setBold(true);
    p->setFont(f);
    return p;
}
}   // namespace

TemplatePage::TemplatePage(TemplatePageController* pCtl, QWidget* pParent) : QWidget(pParent), m_pCtl(pCtl) {
    buildUi();
    if (!m_pCtl) return;
    m_pCtl->setGateWorse(false);   // 20261026 ZJH P2-t3（D-p）：调机态变差也照用、标红；生产态（setProductionMode）把门关回来
    m_pCtl->setLiveRetrain(true);  // 20261026 ZJH P2-t4（D-p）：调机态建模参数改了马上重训
    connect(m_pCtl, &TemplatePageController::changed, this, [this] {
        syncCenter();        // 20261011 ZJH 按钮与状态行：只改属性、不删控件，当场跟上
        scheduleRefresh();   // 20261011 ZJH Q2c 评审 F2：清单与右栏推到下一轮——这个信号可能正是右栏某个编辑器发的
    });
    // 20261011 ZJH Q2c 评审 F1：换了方案——收掉图上编辑（掩模会话、手柄），旧图随后由 imageReady 清掉
    connect(m_pCtl, &TemplatePageController::solutionReset, this, [this] {
        endRoiUi();
        endRegionSession();
        disarmRemove();
    });
    connect(m_pCtl, &TemplatePageController::imageReady, this, &TemplatePage::showImage);
    // 20261021 ZJH Q16b 评审 A-9：图换了 / 被清了而取样已不成立（没图、忙）：当场收掉取样、把手柄挂回去（不等下一次悬停才发现）
    connect(m_pCtl, &TemplatePageController::imageReady, this, [this] {
        if (m_bTouch && !touchable()) {
            endTouch();
            applyTool();
        }
    });
    connect(m_pCtl, &TemplatePageController::progress, this, [this](int nDone, int nTotal) {
        m_pProgress->setVisible(nTotal > 0);
        m_pProgress->setRange(0, std::max(1, nTotal));
        m_pProgress->setValue(nDone);
        m_pStatus->setText(m_pCtl->statusText());
    });
    connect(m_pCtl, &TemplatePageController::message, this, [this](const QString& strText, int nLevel) {
        m_pHint->setText(strText);
        m_pHint->setProperty("level", nLevel);   // 20261011 ZJH 主题按级别上色（0 普通、1 成功、2 警告、3 错误）
        emit pageMessage(strText, nLevel);
    });
    // 20261011 ZJH 训练 / 撤回结束：草稿或线上模型框变了，手柄重挂
    connect(m_pCtl, &TemplatePageController::trainFinished, this, [this](bool) {
        m_strRoiKey.clear();
        applyTool();
    });
    connect(m_pCtl, &TemplatePageController::revertFinished, this, [this](bool) {
        m_strRoiKey.clear();
        applyTool();
    });
    connect(m_pCtl, &TemplatePageController::restoredByUndo, this, [this] {   // 20261025 ZJH P2-b4b 评审 2：撤 / 重做换回了模型框：手柄重挂（不然再碰一下把旧框放进草稿）
        m_strRoiKey.clear();
        applyTool();
    });
    // 20261025 ZJH P2-b4b2 评审 1：撤 / 重做换回了某条草稿——手柄重挂、掩模 / 负区域叠加与原点标记重画（同条目时没有新图来触发 showImage）
    connect(m_pCtl, &TemplatePageController::draftRestoredByUndo, this, &TemplatePage::reapplyToolAfterUndo);
}

TemplatePage::~TemplatePage() = default;

void TemplatePage::buildUi() {
    auto* pRoot = new QHBoxLayout(this);
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pRoot->setSpacing(uiTokens().nSpace3);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)

    // ---- 左栏：品种 + 清单 + 增删模板 ----
    auto* pLeft = new QWidget(this);
    pLeft->setMinimumWidth(200);
    pLeft->setMaximumWidth(300);
    auto* pLeftLay = new QVBoxLayout(pLeft);
    pLeftLay->setContentsMargins(0, 0, 0, 0);
    pLeftLay->addWidget(sectionLabel(tr("模板清单"), pLeft));
    m_pProduct = new QComboBox(pLeft);
    m_pProduct->setToolTip(tr("按品种的对位模板按这个品种列；缺省跟产线当前品种"));
    m_pProduct->setVisible(false);
    pLeftLay->addWidget(m_pProduct);
    m_pTree = new QTreeWidget(pLeft);
    m_pTree->setColumnCount(2);
    m_pTree->setHeaderHidden(true);
    m_pTree->setRootIsDecorated(false);
    m_pTree->header()->setStretchLastSection(false);
    m_pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);   // 20261011 ZJH 名字列吃剩下的宽
    m_pTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);     // 20261011 ZJH 状态列定宽（不逐项量内容：老坑）
    m_pTree->setColumnWidth(1, 76);
    pLeftLay->addWidget(m_pTree, 1);
    auto* pTplRow = new QHBoxLayout();
    m_pBtnAdd = new QPushButton(tr("新增模板"), pLeft);
    m_pBtnAdd->setToolTip(tr("形状匹配再挂一份模板：先停用、训练通过时启用，产线不受影响"));
    m_pBtnRemove = new QPushButton(tr("删除模板"), pLeft);
    m_pBtnRemove->setToolTip(tr("删掉选中的这一份（至少留一份；它的版本文件留在盘上）"));
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删线上模板不可轻点——红描边红字（悬停红底白字）
    pTplRow->addWidget(m_pBtnAdd);
    pTplRow->addWidget(m_pBtnRemove);
    pLeftLay->addLayout(pTplRow);
    pRoot->addWidget(pLeft, 0);

    // ---- 中栏：工具条 + 图 + 状态 ----
    auto* pCenter = new QWidget(this);
    auto* pCenterLay = new QVBoxLayout(pCenter);
    pCenterLay->setContentsMargins(0, 0, 0, 0);
    // 20261011 ZJH Q3-T6 现场改模板：页顶一行「现场改模板 · 工位」+「收起」（只在生产精简态露）
    auto* pProdRow = new QHBoxLayout();
    m_pProdTitle = new ElidedChip(pCenter);
    QFont fProd = m_pProdTitle->font();
    fProd.setBold(true);
    m_pProdTitle->setFont(fProd);
    m_pBtnCollapse = new QPushButton(tr("收起"), pCenter);
    m_pBtnCollapse->setToolTip(tr("收起模板制作，回到生产画面（没训练的改动留在草稿里）"));
    pProdRow->addWidget(m_pProdTitle, 1);
    pProdRow->addWidget(m_pBtnCollapse, 0);
    pCenterLay->addLayout(pProdRow);
    m_pProdTitle->hide();
    m_pBtnCollapse->hide();
    connect(m_pBtnCollapse, &QPushButton::clicked, this, &TemplatePage::collapseRequested);
    auto* pBar = new QHBoxLayout();
    pBar->addWidget(new QLabel(tr("工具"), pCenter));
    m_pToolGroup = new QButtonGroup(this);
    m_pToolGroup->setExclusive(true);
    m_pBtnBox = new QPushButton(tr("模型框"), pCenter);
    m_pBtnMask = new QPushButton(tr("掩模"), pCenter);
    m_pBtnOrigin = new QPushButton(tr("原点"), pCenter);
    m_pBtnClutter = new QPushButton(tr("负区域"), pCenter);   // 20261011 ZJH Q2c-T10
    m_pBtnErase = new QPushButton(tr("擦边"), pCenter);       // 20261026 ZJH P2-t5
    const std::pair<QPushButton*, TplTool> arrTools[] = {{m_pBtnBox, TplTool::Box}, {m_pBtnMask, TplTool::Mask},
                                                         {m_pBtnClutter, TplTool::Clutter}, {m_pBtnOrigin, TplTool::Origin}, {m_pBtnErase, TplTool::Erase}};
    for (const auto& [p, eTool] : arrTools) {
        p->setCheckable(true);
        m_pToolGroup->addButton(p, static_cast<int>(eTool));   // 20261011 ZJH 编号 = TplTool 的值（摆放顺序与编号无关）
        pBar->addWidget(p);
    }
    m_pBtnClutter->setToolTip(tr("画负区域（模型外不该出现边缘的地方，形状匹配据此压低误匹配的分数）：新图形 → 加入 / 擦除 → 完成；改了要训练"));
    m_pBtnBox->setToolTip(tr("拖手柄改模型框；改了要训练，回测通过才生效"));
    m_pBtnMask->setToolTip(tr("画掩模（挡住不想参与建模的部分）：新图形 → 加入 / 擦除 → 完成；改了要训练"));
    m_pBtnOrigin->setToolTip(tr("单击设原点：形状匹配要训练；BV 参考点直接生效"));
    m_pBtnErase->setToolTip(tr("在训练图上点模型的边（绿色轮廓）：短的整条、长的那一段去掉（落到掩模里），对比度锁住、原点不动，调机时马上重训"));
    m_pBtnRedraw = new QPushButton(tr("重新框"), pCenter);
    m_pBtnRedraw->setToolTip(tr("在图上按住拖出一个新的模型框"));
    pBar->addWidget(m_pBtnRedraw);
    // 20261021 ZJH Q16b-P3「取样」：匹配条目的模型框，鼠标停在件上看建议、单击当草稿框（训练仍由用户点，取舍 B-b）
    m_pBtnTouch = new QPushButton(tr("取样"), pCenter);
    m_pBtnTouch->setCheckable(true);
    pBar->addWidget(m_pBtnTouch);
    m_pTouchEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);   // 20261021 ZJH 取样时 Esc 退出
    m_pTouchEsc->setContext(Qt::WidgetWithChildrenShortcut);
    m_pTouchEsc->setEnabled(false);                                     // 20261021 ZJH 平时关着
    pBar->addStretch(1);
    pBar->addWidget(new QLabel(tr("图像"), pCenter));
    m_pSource = new QComboBox(pCenter);
    m_pSource->addItems({tr("训练图"), tr("当前帧"), tr("最近一张 NG 图")});   // 20261011 ZJH 下标 = TplImageSource 的值
    m_pSource->setToolTip(tr("换一张图看模板在别的图上框得准不准；点「训练」就用这一张当训练图"));
    pBar->addWidget(m_pSource);
    m_pBtnTrain = new QPushButton(tr("训练"), pCenter);
    m_pBtnTrain->setProperty("primary", true);
    m_pBtnTrain->setToolTip(tr("用当前这张图训练：自动拿最近的生产图回测，通过才生效、留一个版本；不过线上照旧"));
    m_pBtnDiscard = new QPushButton(tr("放弃改动"), pCenter);
    m_pBtnStop = new QPushButton(tr("停止"), pCenter);
    m_pBtnStop->setVisible(false);
    pBar->addWidget(m_pBtnTrain);
    pBar->addWidget(m_pBtnDiscard);
    pBar->addWidget(m_pBtnStop);
    pCenterLay->addLayout(pBar);
    m_pImageCaption = new ElidedChip(pCenter);   // 20261011 ZJH 看的是哪张图（换来源后人要知道眼前是哪张）
    pCenterLay->addWidget(m_pImageCaption);
    m_pStrip = new PreviewStrip(pCenter);   // 20261011 ZJH 自己的一份（原生 HALCON 窗口），只建这一次
    pCenterLay->addWidget(m_pStrip, 1);
    m_pEffect = new TemplateEffectBar(pCenter);   // 20261026 ZJH P2-t2（D-p）：图下沿分数条 / 角度刻度 / 信息
    pCenterLay->addWidget(m_pEffect);
    m_pProgress = new QProgressBar(pCenter);
    m_pProgress->setVisible(false);
    m_pProgress->setTextVisible(true);
    pCenterLay->addWidget(m_pProgress);
    m_pStatus = new QLabel(pCenter);
    m_pStatus->setWordWrap(true);   // 20261011 ZJH 长句折行（不撑宽中栏）
    pCenterLay->addWidget(m_pStatus);
    m_pHint = new QLabel(pCenter);
    m_pHint->setWordWrap(true);
    pCenterLay->addWidget(m_pHint);
    pRoot->addWidget(pCenter, 1);

    // ---- 右栏：可滚动的内容（按签名重建）----
    m_pSideScroll = new QScrollArea(this);
    m_pSideScroll->setWidgetResizable(true);
    m_pSideScroll->setFrameShape(QFrame::NoFrame);
    m_pSideScroll->setMinimumWidth(260);
    m_pSideScroll->setMaximumWidth(360);
    m_pSideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pRoot->addWidget(m_pSideScroll, 0);

    // ---- 接线 ----
    connect(m_pTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* pItem) {
        if (m_bSyncing || !pItem || !m_pCtl) return;
        const QString strKey = pItem->data(0, Qt::UserRole).toString();
        if (strKey.isEmpty()) return;   // 20261011 ZJH 组标题行：不选
        endRoiUi();
        endRegionSession();
        m_pCtl->select(strKey);
        applyTool();
    });
    connect(m_pProduct, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl) return;
        endRoiUi();
        endRegionSession();
        m_pCtl->setProduct(nIndex);
        applyTool();
    });
    connect(m_pToolGroup, &QButtonGroup::idClicked, this, [this](int nTool) {
        if (!m_pCtl) return;
        m_pCtl->setTool(static_cast<TplTool>(nTool));
        applyTool();
    });
    // 20261021 ZJH Q16b-P3：取样开关——按下开取样；弹起收取样并把模型框手柄挂回去
    connect(m_pBtnTouch, &QPushButton::clicked, this, [this](bool bOn) {
        if (bOn) {   // 20261021 ZJH 按下：开
            startTouch();
            return;
        }
        endTouch();   // 20261021 ZJH 弹起：收
        applyTool();
    });
    // 20261021 ZJH Esc（只在取样时启用）：同弹起
    connect(m_pTouchEsc, &QShortcut::activated, this, [this] {
        endTouch();
        applyTool();
    });
    connect(m_pBtnRedraw, &QPushButton::clicked, this, [this] {
        if (!m_pCtl || !m_pCtl->current()) return;
        endTouch();   // 20261021 ZJH Q16b-P3：重新框与取样互斥
        endRegionSession();
        endRoiUi();
        m_pCtl->setTool(TplTool::Box);
        m_pStrip->view()->beginRoiDraw(roiShapeOf());   // 20261011 ZJH 松手发 roiDrawn
        m_strRoiKey = m_pCtl->current()->key() + QStringLiteral("#draw");
    });
    connect(m_pSource, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl) return;
        endRegionSession();
        m_pCtl->setImageSource(static_cast<TplImageSource>(nIndex));
        m_strRoiKey.clear();
        applyTool();
    });
    connect(m_pBtnTrain, &QPushButton::clicked, this, [this] {
        endTouch();   // 20261021 ZJH Q16b 评审 A-9：开训练先收取样（训练期间不该还按着「取样」）
        if (m_pCtl) m_pCtl->train();
    });
    connect(m_pBtnDiscard, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;
        endRegionSession();
        m_pCtl->discardDraft();
        m_strRoiKey.clear();   // 20261011 ZJH 手柄回到线上那个框
        applyTool();
        showImage();
    });
    connect(m_pBtnStop, &QPushButton::clicked, this, [this] {
        if (m_pCtl) m_pCtl->stop();
    });
    connect(m_pBtnAdd, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;
        endRoiUi();
        endRegionSession();
        m_pCtl->addTemplate();
        applyTool();
    });
    connect(m_pBtnRemove, &QPushButton::clicked, this, [this] {
        if (!m_pCtl || !m_pCtl->current()) return;
        // 20261011 ZJH Q2c 评审 F22：删的是线上模板（产线当场少一份），同项目其它就地的破坏性动作——第一下只提示，3 秒内再点才删
        const QString strKey = m_pCtl->current()->key();
        if (m_strRemoveArmedKey != strKey) {
            m_strRemoveArmedKey = strKey;
            m_pBtnRemove->setText(tr("再点一次删除"));
            setButtonTone(m_pBtnRemove, ButtonTone::Stop);   // 20261028 ZJH P3-e：待确认——红实心白字（再点就删），与平时的红描边分得开
            const int nGen = ++m_nRemoveArmGen;
            QTimer::singleShot(3000, this, [this, nGen] {
                if (nGen == m_nRemoveArmGen) disarmRemove();   // 20261011 ZJH 只撤自己那一次
            });
            return;
        }
        disarmRemove();
        endRoiUi();
        endRegionSession();
        m_pCtl->removeTemplate();
        applyTool();
    });
    HalconView* pView = m_pStrip->view();
    connect(pView, &HalconView::roiDrawn, this, [this](const QVariantMap& roi) {
        if (!m_pCtl) return;
        m_pCtl->onRoiDrawn(roi);   // 20261011 ZJH 新框进草稿
        m_strRoiKey.clear();
        applyTool();               // 20261011 ZJH 接着挂手柄，可以再微调
    });
    connect(pView, &HalconView::roiLiveChanged, this, [this](const QVariantMap& roi, bool bSettled) {
        if (!m_pCtl || !bSettled || m_session.active()) return;
        const TemplateEntry* pE = m_pCtl->current();
        if (pE && m_strRoiKey == pE->key()) m_pCtl->onRoiDrawn(roi);   // 20261011 ZJH 停住 / 松手：进草稿
    });
    connect(pView, &HalconView::roiEdited, this, &TemplatePage::onRoiEdited);
    // 20261021 ZJH Q16b-P3：视图的取样信号（只在本页开了取样时有）
    connect(pView, &HalconView::touchHover, this, &TemplatePage::onTouchHover);
    connect(pView, &HalconView::touchHoverLeft, this, [this] {
        if (m_bTouch) m_pStrip->view()->setTouchPreview({}, HalconView::TouchShade::None);   // 光标离开大图：预览清掉
    });
    connect(pView, &HalconView::touchClicked, this, &TemplatePage::onTouchClicked);
    connect(pView, &HalconView::pixelClicked, this, [this](double dRow, double dCol) {
        if (m_pCtl && m_pCtl->tool() == TplTool::Origin && !m_session.active()) m_pCtl->onOriginClicked(dRow, dCol);
        // 20261026 ZJH P2-t5：擦边——点中半径按缩放换成图像像素（屏幕上 12 px）
        if (m_pCtl && m_pCtl->tool() == TplTool::Erase && !m_session.active())
            if (m_pCtl->eraseContourAt(dRow, dCol, kErasePickRadius / std::max(0.05, m_pStrip->view()->currentZoom()))) showImage();   // 20261026 ZJH 评审：擦完掩模当场画上
    });
    connect(m_pStrip, &PreviewStrip::regionNewShape, this, &TemplatePage::onRegionNewShape);
    connect(m_pStrip, &PreviewStrip::regionAdd, this, [this] { onRegionStroke(RegionEditSession::StrokeMode::Add); });
    connect(m_pStrip, &PreviewStrip::regionErase, this, [this] { onRegionStroke(RegionEditSession::StrokeMode::Erase); });
    connect(m_pStrip, &PreviewStrip::regionUndo, this, [this] {
        if (!m_session.active()) return;
        m_session.undo();
        refreshRegionOverlay();
    });
    connect(m_pStrip, &PreviewStrip::regionRestore, this, [this] {
        if (!m_session.active()) return;
        if (m_pStrip->view()->roiEditing()) m_pStrip->view()->endRoiEdit(false);
        m_session.restore();
        refreshRegionOverlay();
    });
    connect(m_pStrip, &PreviewStrip::regionClear, this, [this] {
        if (!m_session.active()) return;
        m_session.clear();
        refreshRegionOverlay();
    });
    connect(m_pStrip, &PreviewStrip::regionFinish, this, &TemplatePage::onRegionFinish);
    connect(m_pStrip, &PreviewStrip::regionCancel, this, [this] { endRegionSession(); });
    rebuildSide();
}

// ---------------------------------------------------------------- 对外

void TemplatePage::activate() {
    if (!m_pCtl) return;
    m_pCtl->refresh();
    if (!m_pCtl->current() && !m_pCtl->entries().vecEntries.isEmpty()) m_pCtl->select(m_pCtl->entries().vecEntries.first().key());
    m_strRoiKey.clear();
    applyTool();
    showImage();
}

bool TemplatePage::focusEntry(const QString& strStation, const QString& strNode, TplTool eTool) {
    if (!m_pCtl) return false;
    endRoiUi();
    endRegionSession();
    if (!m_pCtl->selectNode(strStation, strNode)) return false;
    m_pCtl->setTool(eTool);
    m_strRoiKey.clear();
    applyTool();
    showImage();
    return true;
}

QString TemplatePage::statusShown() const { return m_pStatus->text(); }
QString TemplatePage::imageShown() const { return m_pImageCaption->chipText(); }

QString TemplatePage::sideTitle() const { return m_pSideTitle ? m_pSideTitle->text() : QString(); }

QWidget* TemplatePage::liveEditor(const QString& strKey) const { return m_mapLiveEditors.value(strKey).data(); }

void TemplatePage::scheduleRefresh() {
    if (m_bRefreshQueued) return;   // 20261011 ZJH 已排上：这一轮里多次 changed 合并成一次
    m_bRefreshQueued = true;
    QTimer::singleShot(0, this, [this] {
        m_bRefreshQueued = false;
        rebuildList();
        rebuildSide();
    });
}

void TemplatePage::syncLiveEditors() {
    if (!m_pCtl) return;
    const QVariantMap live = m_pCtl->liveParams();
    const bool bBusy = m_pCtl->busy();
    for (auto it = m_mapLiveEditors.cbegin(); it != m_mapLiveEditors.cend(); ++it) {
        QWidget* w = it.value().data();
        if (!w) continue;
        const QString strFlag = tplAutoFlagOf(it.key());   // 20261026 ZJH 评审 I1：勾着自动的那几行一直灰着（值由训练按实拍定）
        w->setEnabled(!bBusy && (strFlag.isEmpty() || !m_pCtl->liveAuto(strFlag)));
        if (w->hasFocus()) continue;   // 20261011 ZJH 正在敲的不动（不把用户半截的输入冲掉）
        const QVariant v = live.value(it.key());
        const QSignalBlocker block(w);   // 20261011 ZJH 程序化刷新不当成用户改
        if (auto* pD = qobject_cast<QDoubleSpinBox*>(w)) {
            pD->setValue(v.toDouble());
        } else if (auto* pI = qobject_cast<QSpinBox*>(w)) {
            pI->setValue(v.toInt());
        } else if (auto* pC = qobject_cast<QCheckBox*>(w)) {
            pC->setChecked(v.toBool());
        } else if (auto* pCb = qobject_cast<QComboBox*>(w)) {
            pCb->setCurrentIndex(std::max(0, pCb->findData(v)));
        }
    }
}

void TemplatePage::disarmRemove() {
    m_strRemoveArmedKey.clear();
    ++m_nRemoveArmGen;
    if (m_pBtnRemove) m_pBtnRemove->setText(tr("删除模板"));
    if (m_pBtnRemove) setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e：撤了待确认，回平时的红描边
}

QString TemplatePage::sideText() const {
    QStringList lst;   // 20261011 ZJH 右栏里所有标签的字（按出现顺序）
    if (m_pSide) {
        for (const QLabel* p : m_pSide->findChildren<QLabel*>()) lst << p->text();
    }
    return lst.join(QLatin1Char('\n'));
}

// ---------------------------------------------------------------- 刷新

void TemplatePage::rebuildList() {
    if (!m_pCtl) return;
    const TemplateEntryList& lst = m_pCtl->entries();
    const TemplateEntry* pCur = m_pCtl->current();
    QStringList lstSig;   // 20261011 ZJH 签名：组、键、字、状态字、品种表、选中
    for (const TemplateEntry& e : lst.vecEntries) lstSig << e.strGroupKey + QLatin1Char('|') + e.key() + QLatin1Char('|') + e.strLabel + QLatin1Char('|') + m_pCtl->pillOf(e.key());
    lstSig << lst.lstProducts.join(QLatin1Char(',')) << QString::number(lst.nProduct) << QString::number(lst.bHasProductDim) << (pCur ? pCur->key() : QString());
    const QString strSig = lstSig.join(QLatin1Char('\n'));
    if (strSig == m_strListSig) return;
    m_strListSig = strSig;
    m_bSyncing = true;
    {
        const QSignalBlocker block(m_pTree);
        m_pTree->clear();
        QTreeWidgetItem* pGroup = nullptr;
        QString strGroupKey;
        QTreeWidgetItem* pSel = nullptr;
        for (const TemplateEntry& e : lst.vecEntries) {
            if (!pGroup || e.strGroupKey != strGroupKey) {   // 20261011 ZJH 换组：一行组标题（不可选）
                pGroup = new QTreeWidgetItem(m_pTree, QStringList{e.strGroup});
                pGroup->setFlags(Qt::ItemIsEnabled);
                QFont f = pGroup->font(0);
                f.setBold(true);
                pGroup->setFont(0, f);
                pGroup->setFirstColumnSpanned(true);
                strGroupKey = e.strGroupKey;
            }
            auto* pItem = new QTreeWidgetItem(pGroup, QStringList{e.strLabel, m_pCtl->pillOf(e.key())});
            pItem->setData(0, Qt::UserRole, e.key());
            pItem->setToolTip(0, e.strLabel);
            if (pCur && e.key() == pCur->key()) pSel = pItem;
        }
        m_pTree->expandAll();
        if (pSel) m_pTree->setCurrentItem(pSel);
    }
    {
        const QSignalBlocker block(m_pProduct);
        m_pProduct->clear();
        m_pProduct->addItems(lst.lstProducts);
        if (lst.nProduct >= 0 && lst.nProduct < m_pProduct->count()) m_pProduct->setCurrentIndex(lst.nProduct);
        m_pProduct->setVisible(lst.bHasProductDim);
    }
    m_bSyncing = false;
}

void TemplatePage::syncCenter() {
    if (!m_pCtl) return;
    const TemplateEntry* pE = m_pCtl->current();
    // 20261011 ZJH Q2c-T10 开了取图变换的 BV 模板：图上工具与训练全灰（工作台「BV 模板」条做，状态行说原因）
    const bool bModel = pE && (pE->eKind == TrainKind::Template || pE->eKind == TrainKind::BvSlot) && !m_pCtl->transferLocked();
    const bool bBusy = m_pCtl->busy();
    const TrainKeys keys = m_pCtl->currentKeys();
    m_bSyncing = true;
    if (QAbstractButton* p = m_pToolGroup->button(static_cast<int>(m_pCtl->tool()))) p->setChecked(true);
    m_pBtnBox->setEnabled(bModel && !bBusy);
    m_pBtnRedraw->setEnabled(bModel && !bBusy);
    const bool bTouchable = touchable();                  // 20261021 ZJH Q16b-P3：匹配条目、模型框工具、有图不忙才可点
    m_pBtnTouch->setEnabled(m_bTouch || bTouchable);
    // 20261021 ZJH Q16b 评审 B-11：灰着时提示说为什么（同编辑器的取样按钮）
    m_pBtnTouch->setToolTip(m_bTouch || bTouchable
                                ? tr("取样：鼠标停在件上看模型框建议（浅蓝；红 = 边太少 / 纹理太弱，照样能用），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点一下退出")
                                : tr("取样只给匹配条目（形状 / 灰度 / 形变匹配）的模型框：工具选「模型框」，有图且不在训练时可用"));
    {
        const QSignalBlocker blockTouch(m_pBtnTouch);
        m_pBtnTouch->setChecked(m_bTouch);
    }
    m_pBtnMask->setEnabled(bModel && !bBusy && (pE->nTemplate >= 0 || !keys.strMaskKey.isEmpty()));
    // 20261011 ZJH Q2c-T10 负区域：单份看能力表有没有这个键；多模板那一份（形状匹配）每份都有
    m_pBtnClutter->setEnabled(bModel && !bBusy && (pE->nTemplate >= 0 || !keys.strClutterKey.isEmpty()));
    m_pBtnOrigin->setEnabled(bModel && !bBusy && keys.bOrigin);
    m_pBtnErase->setEnabled(bModel && !bBusy && m_pCtl->eraseCapable());   // 20261026 ZJH P2-t5
    {
        const QSignalBlocker block(m_pSource);
        m_pSource->setCurrentIndex(static_cast<int>(m_pCtl->imageSource()));
    }
    m_pBtnTrain->setEnabled(bModel && !bBusy);
    m_pEffect->setEffect(m_pCtl->currentEffect());   // 20261026 ZJH 评审 M6：查找期参数改了（判定线 / 角度窗）效果条当场跟上，不等重评
    m_pBtnTrain->setText(bBusy ? tr("训练中…") : (m_bProduction ? tr("用当前帧重训") : tr("训练")));   // 20261011 ZJH Q3-T6 精简态改字
    m_pSource->setEnabled(!m_bProduction);   // 20261011 ZJH Q3-T6 精简态：图像固定当前帧
    m_pBtnDiscard->setEnabled(!bBusy && m_pCtl->draft().dirty());
    m_pBtnStop->setVisible(bBusy);
    m_pBtnAdd->setEnabled(!bBusy && pE && pE->strToolType == QLatin1String("ShapeMatch"));
    m_pBtnRemove->setEnabled(!bBusy && pE && pE->nTemplate >= 0);
    m_pStatus->setText(m_pCtl->statusText());
    // 20261011 ZJH 图的来历：没有图时说没有（来源下拉选了当前帧却没帧，人要看得出来）
    m_pImageCaption->setChipText(m_pCtl->image().IsInitialized() ? tr("图：%1").arg(m_pCtl->imageLabel()) : tr("图：（没有）"));
    if (!bBusy) m_pProgress->setVisible(false);
    m_bSyncing = false;
}

void TemplatePage::rebuildSide() {
    if (!m_pCtl) return;
    const TemplateEntry* pE = m_pCtl->current();
    // 20261011 ZJH 签名：选中、状态字、线上版本、版本数、最近一次回测、查找期参数、忙、草稿
    QStringList lstSig;
    if (pE) {
        lstSig << pE->key() << m_pCtl->pillOf(pE->key()) << QString::number(m_pCtl->onlineVersion()) << QString::number(m_pCtl->versionRows().size())
               << QString::fromUtf8(QJsonDocument(m_pCtl->lastBacktest()).toJson(QJsonDocument::Compact))
               << m_pCtl->liveParams().keys().join(QLatin1Char(','))   // 20261011 ZJH Q2c 评审 F2：只看结构；值变了原地刷，不重建
               << QString::fromUtf8(QJsonDocument::fromVariant(m_pCtl->draft().modelParams).toJson(QJsonDocument::Compact))   // 20261011 ZJH Q2c 评审 F23：草稿里的建模键
               // 20261026 ZJH P2-t1 评审 M4：线上建模值（属性表 / 撤销改了线上键时编辑器闭包里的旧值要换掉）
               << QString::fromUtf8(QJsonDocument::fromVariant(m_pCtl->onlineModel()).toJson(QJsonDocument::Compact))
               << QString::number(m_pCtl->busy()) << QString::number(m_bProduction)   // 20261011 ZJH Q3-T6 进出精简态右栏要重建
               << QString::number(m_pCtl->savingImage())   // 20261015 ZJH Q12c 评审 A-I1：存图期间计数器 / 存图按钮灰掉
               << QString::number(m_pCtl->draft().dirty()) << QString::number(m_pCtl->draft().bOrigin)
               // 20261011 ZJH Q2c-T10 先改掩模再改负区域时 dirty 不变，右栏那两行也要跟上
               << QString::number(m_pCtl->draft().bMask) << QString::number(m_pCtl->draft().bMaskCleared)
               << QString::number(m_pCtl->draft().bClutter) << QString::number(m_pCtl->draft().bClutterCleared) << QString::number(m_pCtl->transferLocked())
               // 20261026 ZJH P2-t1：训练摘要换了（重训 / 撤回）右栏的自动值要跟上
               << m_pCtl->currentModelJson().value(QStringLiteral("trainedAt")).toString()
               // 20261026 ZJH P2-t3：查找期自动勾、告警
               << QString::number(m_pCtl->liveAuto(QLatin1String(kTplAutoScore))) << QString::number(m_pCtl->liveAuto(QLatin1String(kTplAutoAngle)))
               << m_pCtl->warnings().join(QLatin1Char('|'));
    }
    const QString strSig = lstSig.join(QLatin1Char('\n'));
    if (strSig == m_strSideSig && m_pSide) {
        syncLiveEditors();   // 20261011 ZJH Q2c 评审 F2：结构没变，只把编辑器刷成新值
        return;
    }
    m_strSideSig = strSig;
    m_nVersionRows = 0;
    m_pSide = new QWidget();   // 20261011 ZJH setWidget 会删掉旧的那个
    auto* pLay = new QVBoxLayout(m_pSide);
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    m_pSideTitle = sectionLabel(pE ? pE->strLabel : tr("左边选一个模板"), m_pSide);
    m_pSideTitle->setWordWrap(true);
    pLay->addWidget(m_pSideTitle);
    if (!pE) {
        // 20261028 ZJH P3-g（审核 V12）：没选模板时右栏原来只有顶上一行「左边选一个模板」，改成居中的空状态；
        // 标题标签留着但藏起（sideTitle() 照旧读得到这句，用例与别处不受影响）
        m_pSideTitle->hide();   // 20261028 ZJH 标题标签藏起（字留着）
        auto* pEmpty = new EmptyState(m_pSide);   // 20261028 ZJH 空状态（随右栏一起换）
        pEmpty->setContent(QString::fromLatin1(icons::kEmptySelect), tr("左边选一个模板"), tr("它的模型框、参数、回测与版本列在这里"));   // 20261028 ZJH 图标 + 标题 + 说明
        pLay->addWidget(pEmpty, 1);   // 20261028 ZJH 占满右栏（空状态自己上下居中，不再要弹簧）
        QWidget* pOld = m_pSideScroll->takeWidget();   // 20261011 ZJH Q2c 评审 F2：旧的推迟删（不在它自己的信号里删）
        m_pSideScroll->setWidget(m_pSide);
        if (pOld) pOld->deleteLater();
        return;
    }
    const bool bBusy = m_pCtl->busy();
    pLay->addWidget(valueLabel(tr("状态：%1").arg(m_pCtl->pillOf(pE->key())), m_pSide));
    auto* pForm = new QFormLayout();
    pForm->addRow(tr("用在"), valueLabel(tr("%1 / %2").arg(pE->strStation, pE->strNode), m_pSide));
    pForm->addRow(tr("方式"), valueLabel(trainKindText(pE->eKind), m_pSide));
    if (pE->eKind == TrainKind::Template || pE->eKind == TrainKind::BvSlot) {
        // 20261011 ZJH Q2c 评审 F23（规格 §7 键值）：保存在——参考图所在目录（相对 recipes）
        const QString strRef = m_pCtl->onlineModel().value(QStringLiteral("refImage")).toString();
        pForm->addRow(tr("保存在"), valueLabel(strRef.isEmpty() ? tr("—") : QFileInfo(strRef).path(), m_pSide));
        HalconCpp::HRegion hoMask;
        pForm->addRow(tr("掩模"), valueLabel(m_pCtl->draft().bMaskCleared ? tr("已清空（未训练）")
                                                                           : (m_pCtl->currentMaskRegion(&hoMask) ? (m_pCtl->draft().bMask ? tr("已改（未训练）") : tr("有"))
                                                                                                                 : tr("无")),
                                             m_pSide));
        const TemplateDraft& d = m_pCtl->draft();
        // 20261011 ZJH Q2c-T10 负区域（有这个键的才列）
        if (pE->nTemplate >= 0 || !m_pCtl->currentKeys().strClutterKey.isEmpty()) {
            HalconCpp::HRegion hoClutter;
            pForm->addRow(tr("负区域"), valueLabel(d.bClutterCleared ? tr("已清空（未训练）")
                                                                     : (m_pCtl->currentClutterRegion(&hoClutter) ? (d.bClutter ? tr("已改（未训练）") : tr("有")) : tr("无")),
                                                   m_pSide));
        }
        pForm->addRow(tr("原点"), valueLabel(d.bOrigin ? tr("(%1, %2) px（未训练）").arg(d.dOriginCol, 0, 'f', 1).arg(d.dOriginRow, 0, 'f', 1) : tr("—"), m_pSide));
    }
    pLay->addLayout(pForm);

    if (pE->eKind == TrainKind::Template || pE->eKind == TrainKind::BvSlot) {
        // ---- 20261026 ZJH P2-t3（D-o）：告警带建议 ----
        for (const QString& strWarn : m_pCtl->warnings()) {
            QLabel* pWarn = valueLabel(strWarn, m_pSide);
            pWarn->setObjectName(QStringLiteral("tplWarn"));
            pWarn->setProperty("level", 2);   // 20261026 ZJH 黄 / 橙（主题按 level 着色）
            pLay->addWidget(pWarn);
        }
        // ---- 参数：改了就生效 ----
        pLay->addWidget(sectionLabel(tr("参数（改了就生效，记审计）"), m_pSide));
        auto* pParams = new QFormLayout();
        const QVariantMap live = m_pCtl->liveParams();
        m_mapLiveEditors.clear();
        for (auto it = live.cbegin(); it != live.cend(); ++it) {
            const QString strKey = it.key();
            const abi::ParamSpec s = m_pCtl->specOf(strKey);
            QWidget* pEditor = nullptr;
            if (s.type == abi::ParamType::Enum) {
                auto* pCombo = new QComboBox(m_pSide);
                for (int i = 0; i < s.lstEnumValue.size(); ++i) pCombo->addItem(s.lstEnumText.value(i, s.lstEnumValue.at(i).toString()), s.lstEnumValue.at(i));
                pCombo->setCurrentIndex(std::max(0, pCombo->findData(it.value())));
                connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, strKey, pCombo](int) {
                    if (m_pCtl->liveParams().value(strKey) == pCombo->currentData()) return;   // 20261011 ZJH Q2c 评审 F2：没变不写
                    m_pCtl->setLive(strKey, pCombo->currentData());
                });
                pEditor = pCombo;
            } else if (s.type == abi::ParamType::Int) {
                auto* pSpin = new QSpinBox(m_pSide);
                pSpin->setRange(s.varMin.isValid() ? s.varMin.toInt() : -1000000, s.varMax.isValid() ? s.varMax.toInt() : 1000000);
                pSpin->setValue(it.value().toInt());
                connect(pSpin, &QSpinBox::editingFinished, this, [this, strKey, pSpin] {
                    if (m_pCtl->liveParams().value(strKey).toInt() == pSpin->value()) return;   // 20261011 ZJH Q2c 评审 F2：没变不写（失焦也会发）
                    m_pCtl->setLive(strKey, pSpin->value());
                });
                pEditor = pSpin;
            } else if (s.type == abi::ParamType::Bool) {
                auto* pCheck = new QCheckBox(m_pSide);
                pCheck->setChecked(it.value().toBool());
                connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { m_pCtl->setLive(strKey, b); });
                pEditor = pCheck;
            } else {
                auto* pSpin = new QDoubleSpinBox(m_pSide);
                pSpin->setDecimals(std::max(0, s.nDecimals));
                pSpin->setRange(s.varMin.isValid() ? s.varMin.toDouble() : -1.0e6, s.varMax.isValid() ? s.varMax.toDouble() : 1.0e6);
                pSpin->setValue(it.value().toDouble());
                if (!s.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + s.strSuffix);
                connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strKey, pSpin] {
                    if (std::abs(m_pCtl->liveParams().value(strKey).toDouble() - pSpin->value()) < 1e-12) return;   // 20261011 ZJH Q2c 评审 F2：没变不写
                    m_pCtl->setLive(strKey, pSpin->value());
                });
                pEditor = pSpin;
            }
            pEditor->setEnabled(!bBusy);
            pEditor->setToolTip(s.strTip);
            m_mapLiveEditors.insert(strKey, pEditor);
            // 20261026 ZJH P2-t3（裁定 P2t-3）：最低分数、角度范围可以「自动（按实拍）」——勾着时值由训练按最近的生产图定，编辑器灰着
            const QString strFlag = tplAutoFlagOf(strKey);   // 20261026 ZJH 这一行归哪个自动标志
            if (!strFlag.isEmpty() && m_pCtl->liveAutoCapable(strFlag)) {
                const bool bAutoOn = m_pCtl->liveAuto(strFlag);
                const QJsonObject jsLast = m_pCtl->lastBacktest();   // 20261026 ZJH 依据记在最近一次回测里
                const QString strBasis = jsLast.value(strFlag == QLatin1String(kTplAutoScore) ? QStringLiteral("autoScoreBasis") : QStringLiteral("autoAngleBasis")).toString();
                pEditor->setEnabled(!bBusy && !bAutoOn);
                if (bAutoOn) pEditor->setToolTip(strBasis.isEmpty() ? tr("自动：下次训练按最近的生产图定") : tr("自动：%1").arg(strBasis));
                if (strKey != QLatin1String("angleExtent")) {   // 20261026 ZJH 角度一个勾管两行（挂在起始角那行）
                    auto* pRow = new QWidget(m_pSide);
                    auto* pRowLay = new QHBoxLayout(pRow);
                    pRowLay->setContentsMargins(0, 0, 0, 0);
                    pRowLay->addWidget(pEditor, 1);
                    auto* pAuto = new QCheckBox(tr("自动"), pRow);
                    pAuto->setObjectName(QStringLiteral("tplLiveAuto_") + strFlag);
                    pAuto->setChecked(bAutoOn);
                    pAuto->setEnabled(!bBusy);
                    pAuto->setToolTip(strFlag == QLatin1String(kTplAutoScore) ? tr("按实拍定：最弱的真实实例 − 0.05，钳 0.30–0.80")
                                                                              : tr("按实拍定：对称，半宽 = 实拍最大角 + 5°，至少 ±10°"));
                    connect(pAuto, &QCheckBox::toggled, this, [this, strFlag](bool bOn) {
                        m_strSideSig.clear();                 // 20261026 ZJH 评审：不论成没成都重建（权限拒了勾选框要回弹）
                        m_pCtl->setLiveAuto(strFlag, bOn);
                        scheduleRefresh();                    // 20261026 ZJH 推到下一轮（勾选框正在自己的信号里）
                    });
                    pRowLay->addWidget(pAuto);
                    pParams->addRow(m_pCtl->specLabel(strKey), pRow);
                    continue;
                }
            }
            pParams->addRow(m_pCtl->specLabel(strKey), pEditor);
        }
        pLay->addLayout(pParams);

        // ---- 20261011 ZJH Q2c 评审 F23（规格 §7）：建模参数；灰度匹配的角度窗是建模输入，在这里改进草稿、训练生效才写 ----
        // 20261026 ZJH P2-t1（D-o）：一行 = 名称 | 值（自动时写自动成了多少）| ☑自动；形状匹配的建模键都能改；专家 / 隐藏档折进「高级」
        const QVector<TplParamRow> vecModelRows = m_pCtl->modelRows();   // 20261026 ZJH 建模参数行（下面的版本表另有 rows）
        if (!vecModelRows.isEmpty()) {
            // 20261026 ZJH P2-t4：调机态改了马上重训（D-p），生产态要点「用当前帧重训」
            pLay->addWidget(sectionLabel(m_pCtl->liveRetrain() ? tr("建模参数（改了马上重训）") : tr("建模参数（改了要训练）"), m_pSide));
            const QString strScene = m_pCtl->sceneText();   // 20261026 ZJH 场景（P2t-9）
            if (!strScene.isEmpty()) pLay->addWidget(valueLabel(tr("场景：%1").arg(strScene), m_pSide));
            const QStringList lstDraftable = m_pCtl->draftModelKeys();
            auto* pGrid = new QGridLayout();      // 20261026 ZJH 现场档
            auto* pAdvBox = new QWidget(m_pSide);   // 20261026 ZJH 高级（缺省折叠）
            pAdvBox->setObjectName(QStringLiteral("tplModelAdvanced"));
            auto* pAdvGrid = new QGridLayout(pAdvBox);
            pAdvGrid->setContentsMargins(0, 0, 0, 0);
            int nRow = 0, nAdv = 0;   // 20261026 ZJH 两张网格各自的行号
            for (const TplParamRow& row : vecModelRows) {
                // 20261026 ZJH 评审 M5：生产精简态只看不改（建模键回调机页改，同掩模 / 负区域）
                const bool bEditable = lstDraftable.contains(row.strKey) && !m_bProduction;
                if (row.bAdvanced) addModelRow(pAdvGrid, nAdv++, row, bEditable, bBusy);
                else addModelRow(pGrid, nRow++, row, bEditable, bBusy);
            }
            pGrid->setColumnStretch(1, 1);
            pAdvGrid->setColumnStretch(1, 1);
            pLay->addLayout(pGrid);
            if (nAdv > 0) {   // 20261026 ZJH 有高级项才给开关
                auto* pAdvBtn = new QPushButton(tr("高级（%1 项）").arg(nAdv), m_pSide);   // 20261028 ZJH P3-b：字里去掉了 ▾ ▸（开合由箭头图标表示）
                pAdvBtn->setObjectName(QStringLiteral("tplModelAdvancedToggle"));
                pAdvBtn->setFlat(true);
                pAdvBtn->setIcon(themedIcon(QString::fromLatin1(m_bAdvancedOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261028 ZJH 开着朝下、收着朝右
                pAdvBtn->setLayoutDirection(Qt::RightToLeft);   // 20261028 ZJH 箭头摆在字后面（同原来 ▾ ▸ 在字后）
                // 20261028 ZJH 点「高级」：开合切换，同步换箭头图标
                connect(pAdvBtn, &QPushButton::clicked, this, [this, pAdvBtn, pAdvBox] {
                    m_bAdvancedOpen = !m_bAdvancedOpen;   // 20261026 ZJH 记住（重建右栏时保持）
                    pAdvBox->setVisible(m_bAdvancedOpen);
                    pAdvBtn->setIcon(themedIcon(QString::fromLatin1(m_bAdvancedOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261028 ZJH P3-b：只换箭头（字不变）
                });
                pLay->addWidget(pAdvBtn);
                pAdvBox->setVisible(m_bAdvancedOpen);
                pLay->addWidget(pAdvBox);
            } else {
                delete pAdvBox;   // 20261026 ZJH 没有高级项
            }
        }

        // ---- 最近一次回测 ----
        pLay->addWidget(sectionLabel(tr("回测（最近的生产图）"), m_pSide));
        const QJsonObject last = m_pCtl->lastBacktest();
        if (last.isEmpty()) {
            pLay->addWidget(valueLabel(tr("还没回测过；训练后会自动回测"), m_pSide));
        } else {
            const QString strWhen = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(last.value(QStringLiteral("t")).toDouble())).toString(QStringLiteral("MM-dd HH:mm"));
            const bool bPass = last.value(QStringLiteral("pass")).toBool();
            // 20261026 ZJH P2-t3：调机态变差也照用的那一版（评审 I2：线上还是它才说）
            const bool bWorse = bPass && last.value(QStringLiteral("worse")).toBool() && last.value(QStringLiteral("version")).toInt() == m_pCtl->onlineVersion();
            const QString strText = bWorse ? tr("已生效，但比调之前差：%1").arg(last.value(QStringLiteral("worseText")).toString())
                                    : bPass ? last.value(QStringLiteral("summary")).toString()
                                            : tr("没有生效：%1").arg(last.value(QStringLiteral("reason")).toString());
            QLabel* pLast = valueLabel(QStringLiteral("%1 · %2").arg(strText, strWhen), m_pSide);
            pLast->setObjectName(QStringLiteral("tplLastBacktest"));
            pLast->setProperty("level", (bPass && !bWorse) ? 1 : 2);
            pLay->addWidget(pLast);
        }

        // ---- 版本 ----
        pLay->addWidget(sectionLabel(tr("版本"), m_pSide));
        const QVector<TplVersionRow> rows = m_pCtl->versionRows();
        if (rows.isEmpty()) pLay->addWidget(valueLabel(tr("还没有版本，训练通过后生成"), m_pSide));
        for (const TplVersionRow& r : rows) {
            auto* pRow = new QHBoxLayout();
            auto* pText = valueLabel(QStringLiteral("v%1 · %2 · %3").arg(r.nVersion).arg(r.strTime, r.strNote), m_pSide);
            pText->setToolTip(r.strUser.isEmpty() ? r.strNote : tr("%1（%2）").arg(r.strNote, r.strUser));
            pRow->addWidget(pText, 1);
            if (r.bOnline) {
                auto* pOnline = new QLabel(tr("线上"), m_pSide);
                pOnline->setProperty("level", 1);
                pRow->addWidget(pOnline);
            } else {
                auto* pBtn = new QPushButton(tr("撤回到这一版"), m_pSide);
                pBtn->setEnabled(!bBusy);
                const int nVersion = r.nVersion;
                connect(pBtn, &QPushButton::clicked, this, [this, nVersion] { m_pCtl->revertTo(nVersion); });
                pRow->addWidget(pBtn);
            }
            pLay->addLayout(pRow);
            ++m_nVersionRows;
        }
        // ---- 对位模板：按品种分开 / 拷给其他品种 ----
        // 20261011 ZJH Q3-T6：现场改模板（生产精简态）不露——结构性操作同增删模板，回调机页做
        if (pE->eKind == TrainKind::BvSlot && !m_bProduction) {
            if (pE->nProduct < 0 && !m_pCtl->productNames().isEmpty()) {
                auto* pBtn = new QPushButton(tr("按品种分开"), m_pSide);
                pBtn->setToolTip(tr("每个品种各一份现在这套模板；之后产线按当前品种取模板"));
                pBtn->setEnabled(!bBusy);
                connect(pBtn, &QPushButton::clicked, this, [this] { m_pCtl->splitByProduct(); });
                pLay->addWidget(pBtn);
            } else if (pE->nProduct >= 0) {
                auto* pBtn = new QPushButton(tr("拷给其他品种"), m_pSide);
                pBtn->setToolTip(tr("把这个品种的整套模板拷给其他品种（同 PLC 的 FPCP）"));
                pBtn->setEnabled(!bBusy);
                connect(pBtn, &QPushButton::clicked, this, [this] { m_pCtl->copyToProducts(); });
                pLay->addWidget(pBtn);
            }
        }
    } else if (pE->eKind == TrainKind::Counter) {
        // ---- 训练集：计数器按钮 + 存图 ----
        pLay->addWidget(sectionLabel(tr("训练集"), m_pSide));
        const TrainKeys keys = m_pCtl->currentKeys();
        const bool bSaving = m_pCtl->savingImage();   // 20261015 ZJH Q12c 评审 A-I1：存图还没落盘——计数器（「文件夹训练」）与再存一张都先灰掉
        for (const QString& strKey : keys.lstCounters) {
            auto* pBtn = new QPushButton(m_pCtl->specLabel(strKey), m_pSide);
            pBtn->setToolTip(m_pCtl->specOf(strKey).strTip);
            pBtn->setEnabled(!bSaving);   // 20261015 ZJH 存图期间灰
            connect(pBtn, &QPushButton::clicked, this, [this, strKey] { m_pCtl->counterAction(strKey); });
            pLay->addWidget(pBtn);
        }
        auto* pSave = new QPushButton(tr("当前图存进训练文件夹"), m_pSide);
        pSave->setEnabled(!bSaving);   // 20261015 ZJH 存图期间灰
        connect(pSave, &QPushButton::clicked, this, [this] { m_pCtl->saveImageToTrainFolder(); });
        pLay->addWidget(pSave);
    } else if (pE->eKind == TrainKind::Package) {
        pLay->addWidget(sectionLabel(tr("深度学习交付包"), m_pSide));
        pLay->addWidget(valueLabel(tr("外部训练；交付包目录在工作台属性里换"), m_pSide));
    }
    pLay->addStretch(1);
    QWidget* pOld = m_pSideScroll->takeWidget();   // 20261011 ZJH Q2c 评审 F2：旧的推迟删（编辑器 / 按钮可能正在自己的信号里）
    m_pSideScroll->setWidget(m_pSide);
    if (pOld) pOld->deleteLater();
}

void TemplatePage::addModelRow(QGridLayout* pGrid, int nRow, const TplParamRow& row, bool bEditable, bool bBusy) {
    const QString strKey = row.strKey;   // 20261026 ZJH 这一行的键
    // 20261026 ZJH 名称：草稿里改过的带「*」（还没训练）
    auto* pName = valueLabel(row.bDrafted ? row.spec.strLabel + QStringLiteral(" *") : row.spec.strLabel, m_pSide);
    pName->setToolTip(row.spec.strTip);
    pGrid->addWidget(pName, nRow, 0);
    // 20261026 ZJH 依据与自动值放悬停（右栏窄，一行只摆三格）
    QString strTip = row.spec.strTip;
    if (row.bAutoCapable) {
        strTip = row.strAutoValue.isEmpty() ? tr("自动：%1（重训后显示自动成了多少）").arg(row.strBasis)
                                            : tr("自动 = %1：%2").arg(row.strAutoValue, row.strBasis);
    }
    QWidget* pValue = nullptr;   // 20261026 ZJH 第二格
    if (row.bAutoCapable && row.bAuto) {
        // 20261026 ZJH 自动着：写自动成了多少（没训练过说训练后显示）
        // 20261026 ZJH 评审 M7：旧模型的摘要没记这些值（重训后才有）
        pValue = valueLabel(row.strAutoValue.isEmpty() ? tr("自动（重训后显示）") : tr("自动 = %1").arg(row.strAutoValue), m_pSide);
    } else if (!bEditable) {
        pValue = valueLabel(row.varValue.toString(), m_pSide);   // 20261026 ZJH 不能改的键：只读
    } else if (row.spec.type == abi::ParamType::Enum) {
        auto* pCombo = new QComboBox(m_pSide);
        for (int i = 0; i < row.spec.lstEnumValue.size(); ++i) pCombo->addItem(row.spec.lstEnumText.value(i, row.spec.lstEnumValue.at(i).toString()), row.spec.lstEnumValue.at(i));
        pCombo->setCurrentIndex(std::max(0, pCombo->findData(row.varValue)));
        connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, strKey, pCombo, row](int) {
            if (row.varValue == pCombo->currentData()) return;   // 20261026 ZJH 没变不进草稿
            m_pCtl->setDraftModelParam(strKey, pCombo->currentData());
        });
        pValue = pCombo;
    } else if (row.spec.type == abi::ParamType::Bool) {
        auto* pCheck = new QCheckBox(m_pSide);
        pCheck->setChecked(row.varValue.toBool());
        connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { m_pCtl->setDraftModelParam(strKey, b); });
        pValue = pCheck;
    } else if (row.spec.type == abi::ParamType::Int) {
        auto* pSpin = new QSpinBox(m_pSide);
        pSpin->setRange(row.spec.varMin.isValid() ? row.spec.varMin.toInt() : -1000000, row.spec.varMax.isValid() ? row.spec.varMax.toInt() : 1000000);
        pSpin->setValue(row.varValue.toInt());
        if (!row.spec.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + row.spec.strSuffix);
        connect(pSpin, &QSpinBox::editingFinished, this, [this, strKey, pSpin, row] {
            if (row.varValue.toInt() == pSpin->value()) return;   // 20261026 ZJH 没变不进草稿（失焦也会发）
            m_pCtl->setDraftModelParam(strKey, pSpin->value());
        });
        pValue = pSpin;
    } else if (row.spec.type == abi::ParamType::Double) {
        auto* pSpin = new QDoubleSpinBox(m_pSide);
        pSpin->setDecimals(std::max(0, row.spec.nDecimals));
        pSpin->setRange(row.spec.varMin.isValid() ? row.spec.varMin.toDouble() : -1.0e6, row.spec.varMax.isValid() ? row.spec.varMax.toDouble() : 1.0e6);
        pSpin->setValue(row.varValue.toDouble());
        if (!row.spec.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + row.spec.strSuffix);
        connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strKey, pSpin, row] {
            if (std::abs(row.varValue.toDouble() - pSpin->value()) < 1e-12) return;   // 20261026 ZJH 没变不进草稿
            m_pCtl->setDraftModelParam(strKey, pSpin->value());
        });
        pValue = pSpin;
    } else {
        pValue = valueLabel(row.varValue.toString(), m_pSide);   // 20261026 ZJH 文字等：只读
    }
    pValue->setObjectName(QStringLiteral("tplModel_") + strKey);
    pValue->setToolTip(strTip);
    pValue->setEnabled(!bBusy || qobject_cast<QLabel*>(pValue) != nullptr);   // 20261026 ZJH 忙时编辑器灰（标签照常）
    pGrid->addWidget(pValue, nRow, 1);
    if (!row.bAutoCapable) return;   // 20261026 ZJH 没有自动档：没有勾
    // 20261026 ZJH 第三格：☑自动（手填时括号里给出自动值，灰字的那个数）
    auto* pAuto = new QCheckBox(row.bAuto || row.strAutoValue.isEmpty() ? tr("自动") : tr("自动（%1）").arg(row.strAutoValue), m_pSide);
    pAuto->setObjectName(QStringLiteral("tplAuto_") + strKey);
    pAuto->setChecked(row.bAuto);
    pAuto->setToolTip(strTip);
    pAuto->setEnabled(bEditable && !bBusy);
    connect(pAuto, &QCheckBox::toggled, this, [this, row](bool bOn) {
        m_strSideSig.clear();   // 20261026 ZJH 评审 I1：不论草稿变没变都重建（勾的样子要按方案摆回去）
        m_pCtl->setDraftModelParam(row.strKey, autoToggleValue(row, bOn));   // 20261026 ZJH 勾上写 0、取消勾写读回值（进草稿）
        scheduleRefresh();      // 20261026 ZJH 草稿没变时控制器的 changed 也会来；没来也要重建
    });
    pGrid->addWidget(pAuto, nRow, 2);
}

// ---------------------------------------------------------------- 图与图上编辑

void TemplatePage::showImage() {
    if (!m_pCtl) return;
    HalconView* pView = m_pStrip->view();
    if (m_session.active()) return;   // 20261011 ZJH 会话铺着静态底图：画面归会话
    const TemplateEntry* pE = m_pCtl->current();
    if (!pE || !m_pCtl->image().IsInitialized()) {
        pView->clear();
        m_pEffect->setEffect(TemplateEffect());   // 20261026 ZJH P2-t2：没图不画效果
        m_bRefContoursShown = false;
        return;
    }
    RecordView v = m_pCtl->lastEval().view;
    if (!m_pCtl->lastEval().bRan || !v.pFrame) {   // 20261011 ZJH 没有评估结果（未训练 / 还在跑）：只画图
        v = RecordView();
        v.strStation = pE->strStation;
        v.bHasFrame = true;
        auto pFrame = std::make_shared<abi::Frame>();
        pFrame->hoImage = m_pCtl->image();
        v.pFrame = pFrame;
    }
    // 20261026 ZJH P2-t2（D-p）：这一帧没找到——线上模型的轮廓按参考位置画红（看得出该在哪、差多少）；找到时插件自己按分数着色画
    m_bRefContoursShown = false;
    if (m_pCtl->lastEval().bRan && !m_pCtl->lastEval().bFound && v.pDisplay) {
        const QVector<abi::OverlayItem> vecRef = m_pCtl->referenceContours();
        if (!vecRef.isEmpty()) {
            auto pPack = std::make_shared<vision::DisplayPack>(*v.pDisplay);   // 20261026 ZJH 拷一份再补（评估结果那份不动）
            pPack->overlays += vecRef;
            v.pDisplay = pPack;
            m_bRefContoursShown = true;
        }
    }
    m_pStrip->showRecord(v, pE->strNode);
    m_pEffect->setEffect(m_pCtl->currentEffect());   // 20261026 ZJH P2-t2：效果条跟着这一轮
    // 20261011 ZJH 掩模（草稿的，否则线上的）半透明；Q2c-T10 负区域工具按着时换成负区域（两种颜色不同）
    const bool bClutterTool = m_pCtl->tool() == TplTool::Clutter;
    HalconCpp::HRegion hoOverlay;
    if (bClutterTool ? m_pCtl->currentClutterRegion(&hoOverlay) : m_pCtl->currentMaskRegion(&hoOverlay)) {
        pView->setEditRegion(hoOverlay, RegionEditSession::fillColor(bClutterTool ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask));
    } else {
        pView->clearEditRegion();
    }
    const TemplateDraft& d = m_pCtl->draft();
    pView->setPickMarker(d.bOrigin, d.dOriginRow, d.dOriginCol);   // 20261011 ZJH 草稿里的原点
}

QString TemplatePage::roiShapeOf() const { return m_pCtl ? m_pCtl->currentRoiShape() : QStringLiteral("rect1"); }

void TemplatePage::applyTool() {
    if (!m_pCtl) return;
    const TemplateEntry* pE = m_pCtl->current();
    const bool bModel = pE && (pE->eKind == TrainKind::Template || pE->eKind == TrainKind::BvSlot) && !m_pCtl->transferLocked();   // 20261011 ZJH Q2c-T10 变换锁：不编辑
    // 20261021 ZJH Q16b-P3：取样开着但条目换了 / 工具换了 / 忙了 / 没图了：先收掉取样
    if (m_bTouch && (!touchable() || !pE || pE->key() != m_strTouchKey)) endTouch();
    if (!bModel || m_pCtl->busy() || !m_pCtl->image().IsInitialized() || !isVisible()) {
        endRoiUi();
        endRegionSession();
        syncCenter();
        return;
    }
    switch (m_pCtl->tool()) {
    case TplTool::Box: {
        endRegionSession();
        if (m_bTouch) break;   // 20261021 ZJH Q16b-P3：取样开着不挂手柄（视图的取样与 ROI 编辑互斥）
        HalconView* pView = m_pStrip->view();
        if (m_strRoiKey == pE->key() && pView->roiEditing()) break;   // 20261011 ZJH 手柄已挂在这一条上：不重挂（会丢掉正在拖的状态）
        endRoiUi();
        const QVariantMap roi = m_pCtl->displayRoi();
        if (roi.isEmpty()) {
            pView->beginRoiDraw(roiShapeOf());   // 20261011 ZJH 还没有框：直接拖一个
            m_strRoiKey = pE->key() + QStringLiteral("#draw");
        } else {
            pView->setRoiLiveReport(true);       // 20261011 ZJH 停住 / 松手即报（进草稿）
            pView->beginRoiEdit(roiShapeOf(), roi);
            m_strRoiKey = pE->key();
        }
        break;
    }
    case TplTool::Mask:
    case TplTool::Clutter: {   // 20261011 ZJH Q2c-T10 两种区域会话：种类不同先收掉旧的
        endRoiUi();
        const RegionEditSession::Kind eKind = m_pCtl->tool() == TplTool::Clutter ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask;
        if (m_session.active() && m_session.kind() != eKind) endRegionSession();
        if (!m_session.active()) beginRegionSession(eKind);
        break;
    }
    case TplTool::Origin:
    case TplTool::Erase:   // 20261026 ZJH P2-t5：擦边同原点——单击（手柄收起视图才发 pixelClicked）
        endRoiUi();   // 20261011 ZJH 编辑手柄挂着时视图不发 pixelClicked
        endRegionSession();
        break;
    }
    syncCenter();
}

bool TemplatePage::cancelRoiDrawForUndo() {
    HalconView* pView = m_pStrip->view();
    // 20261025 ZJH 没在画（手柄挂着时改动停住就进了草稿，那一步撤销栈里有）、或一个框都没有（没框时框工具本来就是画框态，
    // 退了也会马上重进——再按撤销永远落不到栈上）：不归这里
    if (!pView->roiDrawing() || !m_pCtl || m_pCtl->displayRoi().isEmpty()) return false;
    pView->cancelRoiDraw();                   // 20261025 ZJH 还没拖出来：退出画框态（什么都没改）
    m_strRoiKey.clear();                      // 20261025 ZJH 手柄要重挂
    applyTool();                              // 20261025 ZJH 手柄按草稿 / 线上那份重挂
    return true;                              // 20261025 ZJH 这一下归页面了
}

bool TemplatePage::undoStroke() {
    if (!m_session.active()) return false;   // 20261025 ZJH 没有会话：不归这里
    const bool bUndone = m_session.undo();   // 20261025 ZJH 一笔都没有（只有载入的区域）：假
    refreshRegionOverlay();                  // 20261025 ZJH 累计区域重画
    if (bUndone) m_pStrip->setRegionInfo(tr("已画 %1 笔").arg(m_session.shapeCount()));   // 20261025 ZJH 编辑条上的笔数跟上
    return bUndone;                          // 20261025 ZJH 撤掉了一笔没有
}

void TemplatePage::closeRegionSessionForUndo() {
    endRegionSession();   // 20261025 ZJH 一笔没画：收掉不提交（没有可丢的）
}

void TemplatePage::reapplyToolAfterUndo() {
    m_strRoiKey.clear();   // 20261025 ZJH 手柄按此刻的草稿 / 线上那份重挂
    applyTool();           // 20261025 ZJH 按工具重进图上编辑（掩模工具：重开会话，载入的是撤之后的掩模）
    showImage();           // 20261025 ZJH 掩模 / 负区域叠加与原点标记重画（会话开着它自己不画）
}

void TemplatePage::endRoiUi() {
    HalconView* pView = m_pStrip->view();
    if (pView->roiDrawing()) pView->cancelRoiDraw();
    if (pView->roiEditing() && !m_session.active()) pView->endRoiEdit(false);
    pView->setRoiLiveReport(false);
    m_strRoiKey.clear();
}

void TemplatePage::beginRegionSession(RegionEditSession::Kind eKind) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;
    if (!pE || !m_pCtl->image().IsInitialized()) return;
    HalconCpp::HRegion hoInit;
    const bool bClutter = eKind == RegionEditSession::Kind::Clutter;   // 20261011 ZJH Q2c-T10 负区域
    const bool bHasInit = bClutter ? m_pCtl->currentClutterRegion(&hoInit) : m_pCtl->currentMaskRegion(&hoInit);
    m_session.begin(eKind, pE->strStation, pE->strNode, hoInit, bHasInit);
    m_eNextStroke = RegionEditSession::StrokeMode::Add;
    HalconView* pView = m_pStrip->view();
    pView->pushStaticImage(m_pCtl->image());   // 20261011 ZJH 会话期间底图固定成这一张
    m_bStaticPushed = true;
    m_pStrip->setRegionBarMode(PreviewStrip::RegionBarMode::Edit, bClutter ? tr("负区域编辑") : tr("掩模编辑"));
    m_pStrip->setRegionInfo(bHasInit ? (bClutter ? tr("已载入现在的负区域，可继续加 / 擦；画完点「完成」") : tr("已载入现在的掩模，可继续加 / 擦；画完点「完成」"))
                                     : tr("选形状 → 新图形 → 拖好 → 加入；画完点「完成」"));
    refreshRegionOverlay();
}

void TemplatePage::endRegionSession() {
    if (!m_session.active()) return;
    HalconView* pView = m_pStrip->view();
    if (pView->roiEditing()) pView->endRoiEdit(false);
    m_session.end();
    m_pStrip->setRegionBarMode(PreviewStrip::RegionBarMode::Hidden, QString());
    pView->clearEditRegion();
    if (m_bStaticPushed) {
        pView->popStaticImage();
        m_bStaticPushed = false;
    }
    showImage();   // 20261011 ZJH 回到页面的显示（草稿掩模、原点）
}

void TemplatePage::refreshRegionOverlay() {
    HalconCpp::HRegion hoAcc;
    QString strErr;
    if (!m_session.tryAccumulated(&hoAcc, &strErr)) {
        m_pHint->setText(tr("区域运算失败，画面没有更新：%1").arg(strErr));
        return;
    }
    m_pStrip->view()->setEditRegion(hoAcc, RegionEditSession::fillColor(m_session.kind()));   // 20261011 ZJH 掩模黄、负区域红
}

void TemplatePage::onRegionNewShape() {
    if (!m_session.active() || !m_pCtl) return;
    HalconView* pView = m_pStrip->view();
    if (pView->roiEditing()) pView->endRoiEdit(false);   // 20261011 ZJH 上一笔没加入就丢掉
    m_strSessionShape = m_pStrip->regionShape();
    double dH = 100.0, dW = 100.0;
    try {
        dH = static_cast<double>(m_pCtl->image().Height().L());
        dW = static_cast<double>(m_pCtl->image().Width().L());
    } catch (HalconCpp::HException&) {
        // 20261011 ZJH 读不到图幅：按 100×100 摆候选图形
    }
    const double dCr = dH / 2.0, dCc = dW / 2.0, dR = std::min(dH, dW) / 8.0;   // 20261011 ZJH 图中心一块
    QVariantMap init;
    if (m_strSessionShape == QStringLiteral("rect1")) init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};
    else if (m_strSessionShape == QStringLiteral("rect2")) init = {{"row", dCr}, {"col", dCc}, {"phi", 0.0}, {"len1", dR}, {"len2", dR / 2.0}};
    else if (m_strSessionShape == QStringLiteral("circle")) init = {{"row", dCr}, {"col", dCc}, {"radius", dR}};
    else if (m_strSessionShape == QStringLiteral("freehand")) init = {{QStringLiteral("brush"), m_pStrip->regionBrushSize()}};
    else if (m_strSessionShape == QStringLiteral("fullimage")) init = {};
    else init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};   // 20261011 ZJH 多边形等：先给个矩形候选
    pView->beginRoiEdit(m_strSessionShape, init);
}

void TemplatePage::onRegionStroke(RegionEditSession::StrokeMode eMode) {
    if (!m_session.active()) return;
    HalconView* pView = m_pStrip->view();
    if (m_strSessionShape == QStringLiteral("freehand")) {   // 20261011 ZJH 画笔：只换笔模式（刷完就落下）
        m_eNextStroke = eMode;
        m_pStrip->setRegionInfo(eMode == RegionEditSession::StrokeMode::Erase ? tr("画笔：擦除") : tr("画笔：加入"));
        return;
    }
    if (!pView->roiEditing()) {
        m_pStrip->setRegionInfo(tr("先点「新图形」在图上画一笔"));
        return;
    }
    const int nBefore = m_session.shapeCount();
    m_eNextStroke = eMode;
    pView->endRoiEdit(true);   // 20261011 ZJH → roiEdited → onRoiEdited 把这一笔折进去
    if (m_session.shapeCount() == nBefore) {
        m_eNextStroke = RegionEditSession::StrokeMode::Add;   // 20261011 ZJH 没进去：模式掰回来，别挂到下一笔上
        m_pStrip->setRegionInfo(tr("这一笔没能加进去"));
    }
}

void TemplatePage::onRoiEdited(const QVariantMap& roi) {
    if (!m_session.active()) return;   // 20261011 ZJH 模型框走 roiLiveChanged / roiDrawn，这里只收掩模 / 负区域的笔
    HalconCpp::HRegion hoShape;
    QString strErr;
    if (!RegionEditSession::shapeToRegion(m_strSessionShape, roi, &hoShape, &strErr)) {
        m_pStrip->setRegionInfo(tr("图形无效：%1").arg(strErr));
        return;
    }
    const RegionEditSession::StrokeMode eMode = m_eNextStroke;
    if (m_strSessionShape != QStringLiteral("freehand")) m_eNextStroke = RegionEditSession::StrokeMode::Add;   // 20261011 ZJH 一笔一用（画笔除外）
    m_session.addStroke(hoShape, eMode);
    refreshRegionOverlay();
    if (m_strSessionShape == QStringLiteral("freehand")) {
        m_pStrip->view()->beginRoiEdit(m_strSessionShape, {{QStringLiteral("brush"), m_pStrip->regionBrushSize()}});   // 20261011 ZJH 接着刷下一笔
    }
    m_pStrip->setRegionInfo(tr("已画 %1 笔").arg(m_session.shapeCount()));
}

void TemplatePage::onRegionFinish() {
    if (!m_session.active() || !m_pCtl) return;
    HalconView* pView = m_pStrip->view();
    if (pView->roiEditing()) pView->endRoiEdit(false);   // 20261011 ZJH 没加入的那一笔丢掉
    HalconCpp::HRegion hoAcc;
    QString strErr;
    if (!m_session.tryAccumulated(&hoAcc, &strErr)) {
        m_pHint->setText(tr("区域运算失败：%1").arg(strErr));
        return;
    }
    // 20261011 ZJH 进草稿（空区域 = 清空）；Q2c-T10 负区域进负区域的草稿
    if (m_session.kind() == RegionEditSession::Kind::Clutter) {
        m_pCtl->onClutterFinished(hoAcc);
    } else {
        m_pCtl->onMaskFinished(hoAcc);
    }
    m_pCtl->setTool(TplTool::Box);
    endRegionSession();
    applyTool();
}

// ---------------------------------------------------------------- 20261011 ZJH Q3-T6 现场改模板

void TemplatePage::setProductionMode(bool bOn, const QString& strStation) {
    if (!m_pCtl) return;
    endRoiUi();            // 20261011 ZJH 图上编辑收起（换了清单 / 来源）
    endRegionSession();
    m_bProduction = bOn;
    m_strProdStation = bOn ? strStation : QString();
    m_pCtl->setGateWorse(bOn);   // 20261026 ZJH P2-t3（裁定 P2t-5）：生产态现场改模板留着回测门（变差不生效）
    m_pCtl->setLiveRetrain(!bOn);  // 20261026 ZJH P2-t4：生产态不自动重训（留「用当前帧重训」）
    m_pCtl->setCurrentFrameOnly(bOn);              // 20261011 ZJH 图像固定当前帧（选中时拷一份，之后不随新帧变）
    m_pCtl->setStationFilter(m_strProdStation);    // 20261011 ZJH 清单只露这个工位（关掉 = 全部）
    if (bOn) {
        m_pCtl->setTool(TplTool::Box);   // 20261011 ZJH 工具只留模型框
        if (!m_pCtl->current() && !m_pCtl->entries().vecEntries.isEmpty()) m_pCtl->select(m_pCtl->entries().vecEntries.first().key());
    }
    // 20261011 ZJH 精简态藏起：掩模 / 负区域 / 原点（回调机页改）、增删模板
    for (QWidget* w : {static_cast<QWidget*>(m_pBtnMask), static_cast<QWidget*>(m_pBtnClutter), static_cast<QWidget*>(m_pBtnOrigin),
                       static_cast<QWidget*>(m_pBtnErase), static_cast<QWidget*>(m_pBtnAdd), static_cast<QWidget*>(m_pBtnRemove)}) {
        w->setVisible(!bOn);
    }
    m_pProdTitle->setChipText(bOn ? tr("现场改模板 · %1").arg(strStation) : QString());
    m_pProdTitle->setVisible(bOn);
    m_pBtnCollapse->setVisible(bOn);
    m_pBtnTrain->setToolTip(bOn ? tr("用当前帧重训：自动拿最近的生产图回测，通过才生效（下一件起用）；不过线上照旧并说原因")
                                : tr("用当前这张图训练：自动拿最近的生产图回测，通过才生效、留一个版本；不过线上照旧"));
    m_strListSig.clear();   // 20261011 ZJH 清单重建（过滤变了）
    m_strRoiKey.clear();
    applyTool();
    showImage();
    syncCenter();
    scheduleRefresh();
}

bool TemplatePage::toolButtonShown(TplTool eTool) const {
    const QAbstractButton* p = m_pToolGroup->button(static_cast<int>(eTool));   // 20261011 ZJH 这颗工具按钮
    return p && !p->isHidden();                                                  // 20261011 ZJH 显式藏没藏（不看父部件露没露）
}

// ============================================================================
// 20261021 ZJH Q16b-P3 取样（设计 docs/superpowers/specs/2026-10-21-quartz-q16b-easytouch-design.md §3、取舍 B-b）：
// 匹配的模型框在本页拖草稿框、点训练才出候选 → 回测 → 写入；取样接在「拖框」这一步——单击 = 手拖了一个草稿框，训练仍由用户点。
// Ctrl 单击同单击（本页一次只框一个模型；要第二个匹配工具回编辑器加）
// ============================================================================

bool TemplatePage::touchable() const {
    // 20261021 ZJH 有控制器、不忙、没被取图变换锁、有图、页面露着
    if (!m_pCtl || m_pCtl->busy() || m_pCtl->transferLocked() || !m_pCtl->image().IsInitialized() || !isVisible()) return false;
    const TemplateEntry* pE = m_pCtl->current();   // 20261021 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || m_pCtl->tool() != TplTool::Box) return false;   // 20261021 ZJH 模板类条目、工具是模型框
    // 20261021 ZJH 三个匹配（BV 粗定位不做，设计 §0）；框是 rect1 的 modelRoi
    if (!vision::touch::touchTraits(vision::touch::touchToolOf(pE->strToolType)).bModelBox) return false;
    return m_pCtl->currentKeys().strRoiKey == QStringLiteral("modelRoi") && roiShapeOf() == QStringLiteral("rect1");
}

void TemplatePage::startTouch() {
    if (m_bTouch) return;   // 20261021 ZJH 已经开着
    if (!touchable()) {     // 20261021 ZJH 按钮本来灰着（兜底：用例 / 状态刚变）
        syncCenter();
        m_pHint->setText(tr("这一条现在不能取样：选一条匹配模板、工具选「模型框」，有图且不在训练"));
        return;
    }
    endRegionSession();
    endRoiUi();   // 20261021 ZJH 收起模型框手柄 / 拖框：视图的取样与 ROI 编辑互斥
    if (!m_pStrip->view()->beginTouch()) {   // 20261021 ZJH 视图还被别的图上编辑占着（兜底）
        applyTool();   // 20261021 ZJH Q16b 评审 A-9：上面已收了手柄，开不成要挂回去
        m_pHint->setText(tr("图上正在编辑：先完成或取消再取样"));
        return;
    }
    m_bTouch = true;
    m_strTouchKey = m_pCtl->current()->key();          // 20261021 ZJH 记下条目：换了就收
    m_touchLast = vision::touch::TouchProposal();       // 20261021 ZJH 新的一次
    m_pTouchEsc->setEnabled(true);                      // 20261021 ZJH Esc 退出
    m_pHint->setText(tr("把鼠标停在件上看模型框建议（浅蓝；红 = 不理想），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点「取样」退出"));
    syncCenter();   // 20261021 ZJH 按钮按下
}

void TemplatePage::hideEvent(QHideEvent* pEvent) {
    endTouch();                   // 20261021 ZJH Q16b 评审 A-9 / B-6：离页收取样（回来是普通的模型框工具）
    QWidget::hideEvent(pEvent);   // 20261021 ZJH 照常
}

void TemplatePage::endTouch() {
    if (!m_bTouch) {   // 20261021 ZJH 没开着：只把按钮摆正
        if (m_pBtnTouch) {
            const QSignalBlocker block(m_pBtnTouch);
            m_pBtnTouch->setChecked(false);
        }
        return;
    }
    m_bTouch = false;   // 20261021 ZJH 先清状态：下面的调用可能绕回本类
    m_strTouchKey.clear();
    m_touchLast = vision::touch::TouchProposal();
    if (m_pTouchEsc) m_pTouchEsc->setEnabled(false);   // 20261021 ZJH Esc 还给别处
    m_pStrip->view()->endTouch();                       // 20261021 ZJH 视图退取样：预览清掉、光标复原
    const QSignalBlocker block(m_pBtnTouch);
    m_pBtnTouch->setChecked(false);
}

vision::touch::TouchProposal TemplatePage::touchProposeAt(double dRow, double dCol) const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;
    if (!pE) return vision::touch::TouchProposal();   // 20261021 ZJH 没选条目（调用方已核过，兜底）
    // 20261021 ZJH 工具当前参数：线上建模键（对比度……）叠查找期键
    QVariantMap mapCur = m_pCtl->onlineModel();
    const QVariantMap mapLive = m_pCtl->liveParams();
    for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) mapCur.insert(it.key(), it.value());
    // 20261021 ZJH 拾取半径与窗口半宽按缩放换成图像像素（与编辑器共用取样模块的同一份换算）
    const HalconView* pView = m_pStrip->view();
    const vision::touch::TouchOptions opt = vision::touch::touchOptionsAtZoom(mapCur, pView->currentZoom() / std::max(1.0, pView->devicePixelRatioF()));
    return vision::touch::touchPropose(m_pCtl->image(), vision::touch::touchToolOf(pE->strToolType), dRow, dCol, opt);
}

void TemplatePage::onTouchHover(double dRow, double dCol) {
    if (!m_bTouch) return;   // 20261021 ZJH 不是本页开的取样
    HalconView* pView = m_pStrip->view();
    // 20261021 ZJH 视图被别的会话收了取样、条目换了、忙了：跟着收
    if (!pView->touchActive() || !touchable() || m_pCtl->current()->key() != m_strTouchKey) {
        endTouch();
        applyTool();
        return;
    }
    m_dTouchRow = dRow;   // 20261021 ZJH 单击落在这里就用这次的建议
    m_dTouchCol = dCol;
    vision::touch::TouchProposal p = touchProposeAt(dRow, dCol);
    if (!p.bOk) {   // 20261021 ZJH 光标下没有完整的件 / 太小……：预览清掉、说原因
        m_touchLast = vision::touch::TouchProposal();
        pView->setTouchPreview({}, HalconView::TouchShade::None);
        m_pHint->setText(p.strWhy);
        return;
    }
    // 20261021 ZJH 不理想（边太少 / 纹理太弱）画红、照样能用（MERLIC 用颜色表示适用度）
    pView->setTouchPreview(p.vecPreview, p.bPoor ? HalconView::TouchShade::Conflict : HalconView::TouchShade::Hover);
    m_pHint->setText(p.bPoor ? tr("%1——照样能当模型框（单击）").arg(p.strSummary) : tr("%1——单击当模型框，再点「训练」").arg(p.strSummary));
    m_touchLast = std::move(p);   // 20261021 ZJH 记下：单击就用它
}

void TemplatePage::onTouchClicked(double dRow, double dCol, bool bCtrl) {
    if (!m_bTouch) return;   // 20261021 ZJH 不是本页开的取样
    if (!m_pStrip->view()->touchActive() || !touchable() || m_pCtl->current()->key() != m_strTouchKey) {   // 20261021 ZJH 同悬停：先对齐
        endTouch();
        applyTool();
        return;
    }
    // 20261021 ZJH 单击落在最近一次悬停处：用那次的建议（预览里看到的就是写进去的）；否则当场算
    vision::touch::TouchProposal p = m_touchLast;
    if (!p.bOk || std::hypot(dRow - m_dTouchRow, dCol - m_dTouchCol) > 1.0) p = touchProposeAt(dRow, dCol);
    if (!p.bOk) {   // 20261021 ZJH 这里没有能用的框：不写，说原因（取样留着）
        m_pStrip->view()->setTouchPreview({}, HalconView::TouchShade::None);
        m_pHint->setText(p.strWhy);
        m_pStrip->setFocus(Qt::OtherFocusReason);   // 20261021 ZJH Q16b 评审 B-11：单击可能把焦点交给了原生 HALCON 子窗口，拉回来 Esc 才管用
        return;
    }
    const QString strSummary = p.strSummary;   // 20261021 ZJH 收尾会清建议：一句话先拷出来
    m_pCtl->onRoiDrawn(p.roi);   // 20261021 ZJH 与手拖一个框同一条路：进草稿「已改未训练」
    endTouch();                  // 20261021 ZJH 退取样
    m_strRoiKey.clear();
    applyTool();                 // 20261021 ZJH 新框带手柄挂出来（可再微调）
    m_pHint->setText(bCtrl ? tr("已框模型：%1——点「训练」生效（本页一次框一个模型，Ctrl 单击同单击）").arg(strSummary)
                           : tr("已框模型：%1——点「训练」生效").arg(strSummary));
}

}   // namespace quartz::ui
