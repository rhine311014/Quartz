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
#include "TemplateList.h"        // 20261104 ZJH P3b：keyTemplates（右栏管着的模板表键）

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFileInfo>     // 20261011 ZJH Q2c 评审 F23：「保存在」取目录
#include <QFrame>        // 20261104 ZJH P3b：「画模板」卡
#include <QGridLayout>   // 20261026 ZJH P2-t1：建模参数一行三格（20261104 ZJH P3b：键值、查找期、建模、高级同一张）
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
    auto* p = new QLabel(strText, pParent);  // 20261031 ZJH 新建标签，字是传进来的值
    p->setWordWrap(true);   // 20261011 ZJH 长路径折行，不撑宽右栏（全屏窗口被撑出屏幕的老坑）
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 字可以用鼠标选中复制
    return p;               // 20261031 ZJH 交回建好的标签
}
// 20261011 ZJH 小节标题
QLabel* sectionLabel(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);  // 20261031 ZJH 新建标签
    QFont f = p->font();                     // 20261031 ZJH 在标签现有字体上改，只动粗细
    f.setBold(true);  // 20261031 ZJH 小节标题用粗体，和下面的键值行分开
    p->setFont(f);    // 20261031 ZJH 粗体字体设回标签才生效
    return p;         // 20261031 ZJH 交回建好的标题
}
}   // namespace

// 20261031 ZJH 构造：先建三栏，再设调机态的两条开关，最后连上控制器的信号
TemplatePage::TemplatePage(TemplatePageController* pCtl, QWidget* pParent) : QWidget(pParent), m_pCtl(pCtl) {
    buildUi();                     // 20261031 ZJH 建三栏控件与页内接线
    if (!m_pCtl) return;           // 20261031 ZJH 没有控制器：只摆空界面
    m_pCtl->setGateWorse(false);   // 20261026 ZJH P2-t3（D-p）：调机态变差也照用、标红；生产态（setProductionMode）把门关回来
    m_pCtl->setLiveRetrain(true);  // 20261026 ZJH P2-t4（D-p）：调机态建模参数改了马上重训
    // 20261031 ZJH 控制器说有变化：中栏当场跟上，清单与右栏推到下一轮
    connect(m_pCtl, &TemplatePageController::changed, this, [this] {
        syncCenter();        // 20261011 ZJH 按钮与状态行：只改属性、不删控件，当场跟上
        syncEmbedRow();      // 20261103 ZJH U4：页顶那一行（选中换了、增删了模板）
        scheduleRefresh();   // 20261011 ZJH Q2c 评审 F2：清单与右栏推到下一轮——这个信号可能正是右栏某个编辑器发的
    });
    // 20261011 ZJH Q2c 评审 F1：换了方案——收掉图上编辑（掩模会话、手柄），旧图随后由 imageReady 清掉
    connect(m_pCtl, &TemplatePageController::solutionReset, this, [this] {
        endRoiUi();  // 20261031 ZJH 收起模型框手柄
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        disarmRemove();      // 20261031 ZJH 「删除模板」撤掉待确认
    });
    connect(m_pCtl, &TemplatePageController::imageReady, this, &TemplatePage::showImage);  // 20261031 ZJH 图或评估结果变了：重画
    // 20261021 ZJH Q16b 评审 A-9：图换了 / 被清了而取样已不成立（没图、忙）：当场收掉取样、把手柄挂回去（不等下一次悬停才发现）
    connect(m_pCtl, &TemplatePageController::imageReady, this, [this] {
        if (m_bTouch && !touchable()) {  // 20261031 ZJH 取样开着但已不成立
            endTouch();                  // 20261031 ZJH 收掉取样
            applyTool();                 // 20261031 ZJH 手柄按当前工具挂回去
        }
    });
    // 20261031 ZJH 回测进度：有总数才露进度条，状态行跟上
    connect(m_pCtl, &TemplatePageController::progress, this, [this](int nDone, int nTotal) {
        m_pProgress->setVisible(nTotal > 0);  // 20261031 ZJH 有总数才露
        m_pProgress->setRange(0, std::max(1, nTotal));  // 20261031 ZJH 上限至少为 1（上下限都为 0 会变成忙碌样式）
        m_pProgress->setValue(nDone);                   // 20261031 ZJH 已完成张数
        m_pStatus->setText(m_pCtl->statusText());       // 20261031 ZJH 状态行跟上
    });
    // 20261031 ZJH 控制器的提示：写进提示行，并转给宿主的底栏
    connect(m_pCtl, &TemplatePageController::message, this, [this](const QString& strText, int nLevel) {
        m_pHint->setText(strText);               // 20261031 ZJH 写进提示行
        m_pHint->setProperty("level", nLevel);   // 20261011 ZJH 主题按级别上色（0 普通、1 成功、2 警告、3 错误）
        emit pageMessage(strText, nLevel);       // 20261031 ZJH 转给宿主（底栏）
    });
    // 20261011 ZJH 训练 / 撤回结束：草稿或线上模型框变了，手柄重挂
    connect(m_pCtl, &TemplatePageController::trainFinished, this, [this](bool) {
        m_strRoiKey.clear();  // 20261031 ZJH 手柄要重挂
        applyTool();          // 20261031 ZJH 按当前工具重挂
    });
    // 20261031 ZJH 撤回结束：同样重挂手柄
    connect(m_pCtl, &TemplatePageController::revertFinished, this, [this](bool) {
        m_strRoiKey.clear();  // 20261031 ZJH 手柄要重挂
        applyTool();          // 20261031 ZJH 按当前工具重挂
    });
    connect(m_pCtl, &TemplatePageController::restoredByUndo, this, [this] {   // 20261025 ZJH P2-b4b 评审 2：撤 / 重做换回了模型框：手柄重挂（不然再碰一下把旧框放进草稿）
        m_strRoiKey.clear();  // 20261031 ZJH 手柄要重挂
        applyTool();          // 20261031 ZJH 按当前工具重挂
    });
    // 20261025 ZJH P2-b4b2 评审 1：撤 / 重做换回了某条草稿——手柄重挂、掩模 / 负区域叠加与原点标记重画（同条目时没有新图来触发 showImage）
    connect(m_pCtl, &TemplatePageController::draftRestoredByUndo, this, &TemplatePage::reapplyToolAfterUndo);
}

// 20261031 ZJH 析构：控件都挂在本页下，随父子关系回收
// 20261104 ZJH P3b：右栏交给宿主时它不在本页下——连它一起删（宿主布局里那一项随删自动摘掉；宿主先没了时守卫指针已空，不碰）。
// 删之前先挡住它和里面编辑器的信号：删的过程中失焦 / 收尾的信号别再回到正在析构的本页
TemplatePage::~TemplatePage() {
    if (!m_bSideOut || !m_pSideHost) return;   // 20261104 ZJH 没交出去：随本页回收
    QWidget* pHost = m_pSideHost.data();       // 20261104 ZJH 交出去的那一块
    pHost->blockSignals(true);                 // 20261104 ZJH 它自己
    for (QWidget* w : pHost->findChildren<QWidget*>()) w->blockSignals(true);   // 20261104 ZJH 里面的编辑器、按钮
    delete pHost;                              // 20261104 ZJH 删掉（从宿主布局里摘下）
}

// 20261031 ZJH 建三栏控件：左清单、中工具条与图、右栏滚动区，并接好页内的全部信号
void TemplatePage::buildUi() {
    auto* pRoot = new QHBoxLayout(this);     // 20261031 ZJH 三栏横排
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pRoot->setSpacing(uiTokens().nSpace3);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(10)

    // ---- 20261102 ZJH 左栏：清单 + 增删模板（U2 删 BV：品种下拉去掉）----
    auto* pLeft = new QWidget(this);
    m_pLeft = pLeft;              // 20261103 ZJH U4：记下（就地做时藏）
    pLeft->setMinimumWidth(200);  // 20261031 ZJH 左栏最窄
    pLeft->setMaximumWidth(300);  // 20261031 ZJH 左栏最宽（不抢中栏的图）
    auto* pLeftLay = new QVBoxLayout(pLeft);  // 20261031 ZJH 左栏竖排
    pLeftLay->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 左栏不留边距
    pLeftLay->addWidget(sectionLabel(tr("模板清单"), pLeft));  // 20261031 ZJH 小节标题
    m_pTree = new QTreeWidget(pLeft);                      // 20261031 ZJH 模板清单
    m_pTree->setColumnCount(2);     // 20261031 ZJH 两列：名字 | 状态字
    m_pTree->setHeaderHidden(true);                        // 20261031 ZJH 不要表头
    m_pTree->setRootIsDecorated(false);                    // 20261031 ZJH 不画根节点的展开符号
    m_pTree->header()->setStretchLastSection(false);                    // 20261031 ZJH 最后一列不自动拉伸
    m_pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);   // 20261011 ZJH 名字列吃剩下的宽
    m_pTree->header()->setSectionResizeMode(1, QHeaderView::Fixed);     // 20261011 ZJH 状态列定宽（不逐项量内容：老坑）
    m_pTree->setColumnWidth(1, 76);  // 20261031 ZJH 状态列宽
    pLeftLay->addWidget(m_pTree, 1);  // 20261031 ZJH 清单吃左栏剩下的高
    auto* pTplRow = new QHBoxLayout();  // 20261031 ZJH 增删模板一行
    m_pTplRowLay = pTplRow;             // 20261103 ZJH U4：记下（就地做时按钮挪走再挪回）
    m_pBtnAdd = new QPushButton(tr("新增模板"), pLeft);  // 20261031 ZJH 「新增模板」
    m_pBtnAdd->setToolTip(tr("形状匹配再挂一份模板：先停用、训练通过时启用，产线不受影响"));  // 20261031 ZJH 悬停说新增的这份怎么生效
    m_pBtnRemove = new QPushButton(tr("删除模板"), pLeft);           // 20261031 ZJH 「删除模板」
    m_pBtnRemove->setToolTip(tr("删掉选中的这一份（至少留一份；它的版本文件留在盘上）"));  // 20261031 ZJH 悬停说删的是哪份、版本文件留着
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删线上模板不可轻点——红描边红字（悬停红底白字）
    pTplRow->addWidget(m_pBtnAdd);                     // 20261031 ZJH 新增在左
    pTplRow->addWidget(m_pBtnRemove);                  // 20261031 ZJH 删除在右
    pLeftLay->addLayout(pTplRow);                      // 20261031 ZJH 这一行摆进左栏
    pRoot->addWidget(pLeft, 0);                        // 20261031 ZJH 左栏不拉伸

    // ---- 中栏：工具条 + 图 + 状态 ----
    auto* pCenter = new QWidget(this);
    auto* pCenterLay = new QVBoxLayout(pCenter);  // 20261031 ZJH 中栏竖排
    pCenterLay->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 中栏不留边距
    // 20261103 ZJH U4 就地做：页顶一行「模板 · 工具」[几份模板下拉] [新增模板][删除模板] [工具面板]；整页做时露返回按钮
    m_pEmbedRow = new QWidget(pCenter);
    m_pEmbedRowLay = new QHBoxLayout(m_pEmbedRow);
    m_pEmbedRowLay->setContentsMargins(0, 0, 0, 0);   // 20261103 ZJH 不留边距（贴着工具条）
    m_pBtnBack = new QPushButton(m_pEmbedRow);         // 20261103 ZJH 返回（字由宿主给）
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261103 ZJH ‹ 图标 + 字（同工作区的返回按钮）
    m_pEmbedTitle = new ElidedChip(m_pEmbedRow);       // 20261103 ZJH 「模板 · 工具名」
    QFont fontEmbed = m_pEmbedTitle->font();           // 20261103 ZJH 在现有字体上改
    fontEmbed.setBold(true);                           // 20261103 ZJH 粗体：一眼看出在做哪个工具的模板
    m_pEmbedTitle->setFont(fontEmbed);                 // 20261103 ZJH 设回才生效
    m_pEntryCombo = new QComboBox(m_pEmbedRow);        // 20261103 ZJH 几份模板的下拉
    m_pEntryCombo->setToolTip(tr("这个工具挂了几份模板：选一份来做"));
    m_pBtnWorkspace = new QPushButton(tr("工具面板"), m_pEmbedRow);   // 20261103 ZJH 换回这个工具的工作区
    m_pBtnWorkspace->setToolTip(tr("换到这个工具的工作区：输入图、连线、结果、触发都在那里（左上「‹ 模板」回来）"));
    m_pEmbedRowLay->addWidget(m_pBtnBack, 0);          // 20261103 ZJH 返回在最左
    m_pEmbedRowLay->addWidget(m_pEmbedTitle, 1);       // 20261103 ZJH 标题吃剩下的宽
    m_pEmbedRowLay->addWidget(m_pEntryCombo, 0);       // 20261103 ZJH 下拉
    m_pEmbedRowLay->addWidget(m_pBtnWorkspace, 0);     // 20261103 ZJH 「工具面板」在最右（增删模板就地做时插到它前面）
    pCenterLay->addWidget(m_pEmbedRow);                // 20261103 ZJH 摆在中栏最上
    m_pEmbedRow->hide();       // 20261103 ZJH 缺省藏起（整页、没有返回）
    m_pBtnBack->hide();        // 20261103 ZJH 宿主给了字才露
    m_pEntryCombo->hide();     // 20261103 ZJH 两份以上才露
    m_pBtnWorkspace->hide();   // 20261103 ZJH 就地做才露
    connect(m_pBtnWorkspace, &QPushButton::clicked, this, &TemplatePage::workspaceRequested);   // 20261103 ZJH 直接转发给宿主
    connect(m_pBtnBack, &QPushButton::clicked, this, &TemplatePage::backRequested);             // 20261103 ZJH 直接转发给宿主
    // 20261103 ZJH 换了一份模板：收起图上编辑，选中那一份，按工具重挂（同左栏清单换选中）
    connect(m_pEntryCombo, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl || nIndex < 0) return;   // 20261103 ZJH 程序化改 / 没有控制器 / 清空：不理
        const QString strKey = m_pEntryCombo->itemData(nIndex).toString();   // 20261103 ZJH 那一份的键
        if (strKey.isEmpty() || (m_pCtl->current() && m_pCtl->current()->key() == strKey)) return;   // 20261103 ZJH 已经是它
        endTouch();           // 20261103 ZJH 取样收掉
        endRoiUi();           // 20261103 ZJH 收起模型框手柄
        endRegionSession();   // 20261103 ZJH 收掉区域会话（不提交）
        m_pCtl->select(strKey);   // 20261103 ZJH 选中那一份
        applyTool();              // 20261103 ZJH 按当前工具挂编辑
    });
    // 20261011 ZJH Q3-T6 现场改模板：页顶一行「现场改模板 · 工位」+「收起」（只在生产精简态露）
    auto* pProdRow = new QHBoxLayout();
    m_pProdTitle = new ElidedChip(pCenter);       // 20261031 ZJH 精简态标题
    QFont fProd = m_pProdTitle->font();           // 20261031 ZJH 在标题现有字体上改
    fProd.setBold(true);  // 20261031 ZJH 精简态标题用粗体，一眼看出在现场改模板
    m_pProdTitle->setFont(fProd);                 // 20261031 ZJH 粗体字体设回标题才生效
    m_pBtnCollapse = new QPushButton(tr("收起"), pCenter);  // 20261031 ZJH 「收起」按钮
    m_pBtnCollapse->setToolTip(tr("收起模板制作，回到生产画面（没训练的改动留在草稿里）"));  // 20261031 ZJH 悬停说收起后草稿还在
    pProdRow->addWidget(m_pProdTitle, 1);                 // 20261031 ZJH 标题吃剩下的宽
    pProdRow->addWidget(m_pBtnCollapse, 0);               // 20261031 ZJH 按钮在行尾
    pCenterLay->addLayout(pProdRow);                      // 20261031 ZJH 这一行摆在中栏顶上
    m_pProdTitle->hide();  // 20261031 ZJH 缺省藏起（只在精简态露）
    m_pBtnCollapse->hide();  // 20261031 ZJH 缺省藏起
    connect(m_pBtnCollapse, &QPushButton::clicked, this, &TemplatePage::collapseRequested);  // 20261031 ZJH 点「收起」直接转发给宿主
    auto* pBar = new QHBoxLayout();  // 20261031 ZJH 工具条一行
    m_pToolLabel = new QLabel(tr("工具"), pCenter);  // 20261031 ZJH 「工具」字样（20261104 ZJH P3b：记下——就地做时卡有自己的标题，它藏）
    pBar->addWidget(m_pToolLabel);                   // 20261104 ZJH P3b：摆在最前（整页做时同原来）
    // 20261104 ZJH P3b（设计 §4 P3「顶上一行工具按钮收成『画模板』卡」，原型 shapePage 的「画模板」卡）：
    // 模型框 / 掩模 / 负区域 / 原点 / 擦边 + 重新框 / 取样都装进这张卡；就地做时露卡标题与描边，整页 / 现场改模板照旧一排（卡没有边、没有标题）
    m_pDrawCard = new QFrame(pCenter);
    m_pDrawCard->setObjectName(QStringLiteral("tplDrawCard"));   // 20261104 ZJH 样式表与用例按名字找
    auto* pCardL = new QVBoxLayout(m_pDrawCard);   // 20261104 ZJH 卡里竖排：标题行、按钮行
    pCardL->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 缺省贴边（就地做时 applyDrawCardChrome 留边）
    pCardL->setSpacing(uiTokens().nSpace1);        // 20261104 ZJH 标题与按钮之间 4
    m_pDrawHead = new QWidget(m_pDrawCard);        // 20261104 ZJH 卡标题行
    auto* pHeadL = new QHBoxLayout(m_pDrawHead);   // 20261104 ZJH 横排：标题、一句说明
    pHeadL->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 不留边
    pHeadL->setSpacing(uiTokens().nSpace2);        // 20261104 ZJH 标题与说明之间 8
    auto* pCardTitle = new QLabel(tr("画模板"), m_pDrawHead);   // 20261104 ZJH 卡标题（原型 .cl）
    pCardTitle->setObjectName(QStringLiteral("tplDrawCardTitle"));   // 20261104 ZJH 用例按名字找
    applyFontRole(pCardTitle, FontRole::Caption);                    // 20261104 ZJH 辅助字号（同工作区卡片名）
    // 20261104 ZJH 一句说明（次要色）：框、掩模、负区域、原点画了进草稿，点「训练」才生效；擦边调机时马上重训——细的放悬停
    auto* pCardHint = new QLabel(tr("在图上画；画好点「训练」"), m_pDrawHead);
    pCardHint->setObjectName(QStringLiteral("tplDrawCardHint"));     // 20261104 ZJH 样式表按名字上次要色
    applyFontRole(pCardHint, FontRole::Caption);                     // 20261104 ZJH 辅助字号
    m_pDrawHead->setToolTip(tr("模型框、掩模、负区域、原点画了先进草稿，点「训练」才生效（回测、留版本）；擦边在调机时马上重训"));   // 20261104 ZJH 悬停说全
    pHeadL->addWidget(pCardTitle);   // 20261104 ZJH 标题在左
    pHeadL->addWidget(pCardHint);    // 20261104 ZJH 说明跟着
    pHeadL->addStretch(1);           // 20261104 ZJH 靠左
    pCardL->addWidget(m_pDrawHead);  // 20261104 ZJH 标题行在上
    m_pDrawHead->hide();             // 20261104 ZJH 缺省藏（整页做照旧；就地做才露）
    auto* pToolsL = new QHBoxLayout();         // 20261104 ZJH 按钮行
    pToolsL->setContentsMargins(0, 0, 0, 0);   // 20261104 ZJH 不留边
    pCardL->addLayout(pToolsL);                // 20261104 ZJH 按钮行在下
    pBar->addWidget(m_pDrawCard);              // 20261104 ZJH 卡摆进工具条（训练 / 放弃改动在它右边，照旧）
    m_pToolGroup = new QButtonGroup(this);           // 20261031 ZJH 工具按钮组
    m_pToolGroup->setExclusive(true);                // 20261031 ZJH 互斥：同时只按下一颗
    m_pBtnBox = new QPushButton(tr("模型框"), m_pDrawCard);       // 20261031 ZJH 「模型框」（20261104 ZJH P3b：父改成画模板卡）
    m_pBtnMask = new QPushButton(tr("掩模"), m_pDrawCard);       // 20261031 ZJH 「掩模」
    m_pBtnOrigin = new QPushButton(tr("原点"), m_pDrawCard);     // 20261031 ZJH 「原点」
    m_pBtnClutter = new QPushButton(tr("负区域"), m_pDrawCard);   // 20261011 ZJH Q2c-T10
    m_pBtnErase = new QPushButton(tr("擦边"), m_pDrawCard);       // 20261026 ZJH P2-t5
    // 20261031 ZJH 按钮与工具编号的对照表
    const std::pair<QPushButton*, TplTool> arrTools[] = {{m_pBtnBox, TplTool::Box}, {m_pBtnMask, TplTool::Mask},
                                                         {m_pBtnClutter, TplTool::Clutter}, {m_pBtnOrigin, TplTool::Origin}, {m_pBtnErase, TplTool::Erase}};
    // 20261031 ZJH 逐颗设成可按下、编进按钮组、摆进工具条
    for (const auto& [p, eTool] : arrTools) {
        p->setCheckable(true);  // 20261031 ZJH 可按下
        m_pToolGroup->addButton(p, static_cast<int>(eTool));   // 20261011 ZJH 编号 = TplTool 的值（摆放顺序与编号无关）
        pToolsL->addWidget(p);  // 20261031 ZJH 摆进工具条（20261104 ZJH P3b：画模板卡的按钮行）
    }
    // 20261031 ZJH 负区域按钮的悬停说明
    m_pBtnClutter->setToolTip(tr("画负区域（模型外不该出现边缘的地方，形状匹配据此压低误匹配的分数）：新图形 → 加入 / 擦除 → 完成；改了要训练"));
    m_pBtnBox->setToolTip(tr("拖手柄改模型框；改了要训练，回测通过才生效"));  // 20261031 ZJH 模型框按钮的悬停说明
    // 20261031 ZJH 掩模按钮的悬停说明
    m_pBtnMask->setToolTip(tr("画掩模（挡住不想参与建模的部分）：新图形 → 加入 / 擦除 → 完成；改了要训练"));
    m_pBtnOrigin->setToolTip(tr("单击设原点：改了要训练"));  // 20261102 ZJH 原点按钮的悬停说明
    // 20261031 ZJH 擦边按钮的悬停说明
    m_pBtnErase->setToolTip(tr("在训练图上点模型的边（绿色轮廓）：短的整条、长的那一段去掉（落到掩模里），对比度锁住、原点不动，调机时马上重训"));
    m_pBtnRedraw = new QPushButton(tr("重新框"), m_pDrawCard);    // 20261031 ZJH 「重新框」（20261104 ZJH P3b：父改成画模板卡）
    m_pBtnRedraw->setToolTip(tr("在图上按住拖出一个新的模型框"));            // 20261031 ZJH 悬停说怎么拖
    pToolsL->addWidget(m_pBtnRedraw);  // 20261031 ZJH 摆进工具条（20261104 ZJH P3b：画模板卡的按钮行）
    // 20261021 ZJH Q16b-P3「取样」：匹配条目的模型框，鼠标停在件上看建议、单击当草稿框（训练仍由用户点，取舍 B-b）
    m_pBtnTouch = new QPushButton(tr("取样"), m_pDrawCard);   // 20261104 ZJH P3b：父改成画模板卡
    m_pBtnTouch->setCheckable(true);  // 20261031 ZJH 可按下（开关）
    pToolsL->addWidget(m_pBtnTouch);  // 20261031 ZJH 摆进工具条（20261104 ZJH P3b：画模板卡的按钮行）
    // 20261104 ZJH P3b：各颗起对象名（用例按名字找；字随界面语言变）
    for (const auto& [p, strName] : {std::pair<QPushButton*, const char*>{m_pBtnBox, "tplTool:box"}, {m_pBtnMask, "tplTool:mask"}, {m_pBtnClutter, "tplTool:clutter"},
                                     {m_pBtnOrigin, "tplTool:origin"}, {m_pBtnErase, "tplTool:erase"}, {m_pBtnRedraw, "tplRedraw"}, {m_pBtnTouch, "tplTouch"}}) {
        p->setObjectName(QLatin1String(strName));   // 20261104 ZJH 对象名
    }
    // 20261104 ZJH P3b：卡的描边、次要色随主题换
    connect(&Theme::instance(), &Theme::changed, this, [this] { applyDrawCardChrome(); });
    m_pTouchEsc = new QShortcut(QKeySequence(Qt::Key_Escape), this);   // 20261021 ZJH 取样时 Esc 退出
    m_pTouchEsc->setContext(Qt::WidgetWithChildrenShortcut);            // 20261031 ZJH 本页或子控件有焦点时才触发
    m_pTouchEsc->setEnabled(false);                                     // 20261021 ZJH 平时关着
    pBar->addStretch(1);  // 20261031 ZJH 弹簧：后面的靠右
    m_pBtnTrain = new QPushButton(tr("训练"), pCenter);               // 20261031 ZJH 「训练」
    m_pBtnTrain->setProperty("primary", true);                      // 20261031 ZJH 标成主按钮（样式表按属性着色）
    // 20261031 ZJH 悬停说训练怎么生效（20261102 ZJH 第 1 刀 P1d：调机态是「变差也照用、标红」（P2t-5），原写「通过才生效、不过线上照旧」）
    m_pBtnTrain->setToolTip(tr("用当前这张图训练：自动拿最近的生产图回测、留一个版本；比之前差也照样换上并标红（训练图上都找不到才不换），后悔用「撤回」或 Ctrl+Z"));
    m_pBtnDiscard = new QPushButton(tr("放弃改动"), pCenter);           // 20261031 ZJH 「放弃改动」
    m_pBtnStop = new QPushButton(tr("停止"), pCenter);                // 20261031 ZJH 「停止」
    m_pBtnStop->setVisible(false);  // 20261031 ZJH 缺省藏起（忙时才露）
    pBar->addWidget(m_pBtnTrain);   // 20261031 ZJH 摆进工具条
    pBar->addWidget(m_pBtnDiscard);              // 20261031 ZJH 摆进工具条
    pBar->addWidget(m_pBtnStop);                 // 20261031 ZJH 摆进工具条
    pCenterLay->addLayout(pBar);                 // 20261031 ZJH 工具条摆进中栏
    // 20261101 ZJH P1-2：图像来源单独一排（工具条已满，原来下拉挤在训练按钮左边）——「图像 [来源▾] 从文件打开… 上一张 下一张 图：…」
    auto* pSrcRow = new QHBoxLayout();           // 20261101 ZJH 图像来源这一排
    pSrcRow->addWidget(new QLabel(tr("图像"), pCenter));                 // 20261031 ZJH 「图像」字样
    m_pSource = new QComboBox(pCenter);  // 20261031 ZJH 图像来源下拉
    // 20261011 ZJH 下标 = TplImageSource 的值（20261101 ZJH P1-2：加「本地文件」，只往后加）
    m_pSource->addItems({tr("训练图"), tr("当前帧"), tr("最近一张 NG 图"), tr("本地文件")});
    // 20261031 ZJH 悬停说换图的用处
    m_pSource->setToolTip(tr("换一张图看模板在别的图上框得准不准；点「训练」就用这一张当训练图"));
    pSrcRow->addWidget(m_pSource);       // 20261101 ZJH 摆进图像来源这一排
    m_pBtnOpenFile = new QPushButton(tr("从文件打开…"), pCenter);                    // 20261101 ZJH P1-2：选一张盘上的图
    m_pBtnOpenFile->setIcon(themedIcon(QString::fromLatin1(icons::kFolderOpen)));   // 20261101 ZJH 打开图标 + 字（同节点设置条的写法）
    m_pBtnOpenFile->setToolTip(tr("从盘上选一张图来看、来训练（从图像源的文件夹开始找）"));   // 20261101 ZJH 悬停说用处
    m_pBtnPrevImage = new QPushButton(tr("上一张"), pCenter);                         // 20261101 ZJH P1-2：同目录前一张
    m_pBtnPrevImage->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));  // 20261101 ZJH 左箭头图标 + 字
    m_pBtnPrevImage->setToolTip(tr("同一文件夹里的前一张（按文件名排，到头接着从最后一张来）"));   // 20261101 ZJH 悬停说怎么翻
    m_pBtnNextImage = new QPushButton(tr("下一张"), pCenter);                         // 20261101 ZJH P1-2：同目录后一张
    m_pBtnNextImage->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));  // 20261101 ZJH 右箭头图标 + 字
    m_pBtnNextImage->setToolTip(tr("同一文件夹里的后一张（按文件名排，到头接着从第一张来）"));   // 20261101 ZJH 悬停说怎么翻
    pSrcRow->addWidget(m_pBtnOpenFile);   // 20261101 ZJH 紧跟来源下拉
    pSrcRow->addWidget(m_pBtnPrevImage);  // 20261101 ZJH 上一张
    pSrcRow->addWidget(m_pBtnNextImage);  // 20261101 ZJH 下一张
    m_pImageCaption = new ElidedChip(pCenter);   // 20261011 ZJH 看的是哪张图（换来源后人要知道眼前是哪张）
    pSrcRow->addWidget(m_pImageCaption, 1);      // 20261101 ZJH 吃这一排剩下的宽（会让路，不撑宽中栏）
    pCenterLay->addLayout(pSrcRow);              // 20261101 ZJH 这一排摆在工具条下
    m_pStrip = new PreviewStrip(pCenter);   // 20261011 ZJH 自己的一份（原生 HALCON 窗口），只建这一次
    pCenterLay->addWidget(m_pStrip, 1);           // 20261031 ZJH 图吃中栏剩下的高
    m_pEffect = new TemplateEffectBar(pCenter);   // 20261026 ZJH P2-t2（D-p）：图下沿分数条 / 角度刻度 / 信息
    pCenterLay->addWidget(m_pEffect);             // 20261031 ZJH 摆在图下
    m_pProgress = new QProgressBar(pCenter);      // 20261031 ZJH 回测进度条
    m_pProgress->setVisible(false);               // 20261031 ZJH 缺省藏起
    m_pProgress->setTextVisible(true);            // 20261031 ZJH 进度条上显示百分比文字
    pCenterLay->addWidget(m_pProgress);           // 20261031 ZJH 摆进中栏
    m_pStatus = new QLabel(pCenter);              // 20261031 ZJH 状态行
    m_pStatus->setWordWrap(true);   // 20261011 ZJH 长句折行（不撑宽中栏）
    pCenterLay->addWidget(m_pStatus);             // 20261031 ZJH 摆进中栏
    m_pHint = new QLabel(pCenter);                // 20261031 ZJH 提示行
    m_pHint->setWordWrap(true);                   // 20261031 ZJH 长句折行
    pCenterLay->addWidget(m_pHint);               // 20261031 ZJH 摆进中栏
    pRoot->addWidget(pCenter, 1);                 // 20261031 ZJH 中栏吃剩下的宽

    // ---- 右栏：可滚动的内容（按签名重建）----
    m_pSideScroll = new QScrollArea(this);
    m_pSideScroll->setWidgetResizable(true);  // 20261031 ZJH 内容随滚动区宽度伸缩
    m_pSideScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不画边框
    m_pSideScroll->setMinimumWidth(260);            // 20261031 ZJH 右栏最窄
    m_pSideScroll->setMaximumWidth(360);            // 20261031 ZJH 右栏最宽
    m_pSideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // 20261031 ZJH 不要横向滚动条（内容自己折行）
    // 20261104 ZJH P3b：右栏内容的常驻容器——滚动区里装它、按签名重建的内容换在它里面（原来每次 setWidget 换一份）；
    // 交给整页右栏时整个换父（普通部件，不含原生 HALCON 窗口）
    m_pSideHost = new QWidget();
    m_pSideHost->setObjectName(QStringLiteral("tplSideHost"));   // 20261104 ZJH 用例按名字找
    auto* pHostL = new QVBoxLayout(m_pSideHost);   // 20261104 ZJH 竖排：只放此刻那一份内容
    pHostL->setContentsMargins(0, 0, 0, 0);        // 20261104 ZJH 在本页时贴边（交出去时 setSideHandedOut 留边，与整页右栏的参数面板对齐）
    pHostL->setSpacing(0);                         // 20261104 ZJH 不留缝
    m_pSideScroll->setWidget(m_pSideHost);         // 20261104 ZJH 装进滚动区（只此一次，之后换内容不换它）
    pRoot->addWidget(m_pSideScroll, 0);             // 20261031 ZJH 右栏不拉伸
    // 20261104 ZJH P3b：参数名一列的定宽——同整页右栏参数面板（六个字的参数名一行放得下；两边的编辑器一列对齐）
    m_nNameWidth = fontMetrics().horizontalAdvance(QStringLiteral("最小节距下限")) + uiTokens().nSpace1;   // i18n: skip（量宽：同 SideParamPanel 的参数名一列）

    // ---- 接线 ----
    // 20261031 ZJH 清单换了选中：收起图上编辑，选中新条目，按工具重挂
    connect(m_pTree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem* pItem) {
        if (m_bSyncing || !pItem || !m_pCtl) return;  // 20261031 ZJH 程序化改、空行或没有控制器：不理
        const QString strKey = pItem->data(0, Qt::UserRole).toString();  // 20261031 ZJH 条目键存在第一列
        if (strKey.isEmpty()) return;   // 20261011 ZJH 组标题行：不选
        endRoiUi();                     // 20261031 ZJH 收起模型框手柄
        endRegionSession();             // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->select(strKey);         // 20261031 ZJH 让控制器选中这一条
        applyTool();                    // 20261031 ZJH 按当前工具挂编辑
    });
    // 20261031 ZJH 点了工具按钮：编号就是工具，交控制器后按新工具进图上编辑
    connect(m_pToolGroup, &QButtonGroup::idClicked, this, [this](int nTool) {
        if (!m_pCtl) return;                // 20261031 ZJH 没有控制器：不理
        m_pCtl->setTool(static_cast<TplTool>(nTool));  // 20261031 ZJH 记下工具
        applyTool();                        // 20261031 ZJH 按新工具进 / 出图上编辑
    });
    // 20261021 ZJH Q16b-P3：取样开关——按下开取样；弹起收取样并把模型框手柄挂回去
    connect(m_pBtnTouch, &QPushButton::clicked, this, [this](bool bOn) {
        if (bOn) {   // 20261021 ZJH 按下：开
            startTouch();  // 20261031 ZJH 开取样
            return;        // 20261031 ZJH 开了就完事
        }
        endTouch();   // 20261021 ZJH 弹起：收
        applyTool();  // 20261031 ZJH 手柄按当前工具挂回去
    });
    // 20261021 ZJH Esc（只在取样时启用）：同弹起
    connect(m_pTouchEsc, &QShortcut::activated, this, [this] {
        endTouch();  // 20261031 ZJH 收取样
        applyTool();  // 20261031 ZJH 手柄按当前工具挂回去
    });
    // 20261031 ZJH 「重新框」：收掉别的编辑，工具切到模型框，让视图进拖框态
    connect(m_pBtnRedraw, &QPushButton::clicked, this, [this] {
        if (!m_pCtl || !m_pCtl->current()) return;  // 20261031 ZJH 没控制器或没选中：不理
        endTouch();   // 20261021 ZJH Q16b-P3：重新框与取样互斥
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        endRoiUi();          // 20261031 ZJH 收起模型框手柄
        m_pCtl->setTool(TplTool::Box);                  // 20261031 ZJH 工具切到模型框
        m_pStrip->view()->beginRoiDraw(roiShapeOf());   // 20261011 ZJH 松手发 roiDrawn
        // 20261031 ZJH 记成画框态（键带「#draw」后缀）
        m_strRoiKey = m_pCtl->current()->key() + QStringLiteral("#draw");
    });
    // 20261031 ZJH 换图像来源：收掉区域会话，交控制器取图，手柄重挂
    connect(m_pSource, qOverload<int>(&QComboBox::currentIndexChanged), this, [this](int nIndex) {
        if (m_bSyncing || !m_pCtl) return;  // 20261031 ZJH 程序化改或没有控制器：不理
        endRegionSession();                 // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->setImageSource(static_cast<TplImageSource>(nIndex));  // 20261031 ZJH 下标就是来源
        m_strRoiKey.clear();                // 20261031 ZJH 手柄按新图重挂
        applyTool();                        // 20261031 ZJH 按当前工具挂编辑
    });
    // 20261101 ZJH P1-2：「从文件打开…」/「上一张」/「下一张」——同换来源：收掉区域会话，交控制器换图，手柄按新图重挂
    const auto fnSwitchImage = [this](const std::function<bool(TemplatePageController*)>& fnDo) {
        if (!m_pCtl) return;                // 20261101 ZJH 没有控制器：不理
        endRegionSession();                 // 20261101 ZJH 收掉区域会话（不提交；同换来源下拉）
        fnDo(m_pCtl);                       // 20261101 ZJH 换图（取消 / 翻不了时图不变，下面照样把编辑按原样挂回去）
        m_strRoiKey.clear();                // 20261101 ZJH 手柄按眼前的图重挂
        applyTool();                        // 20261101 ZJH 按当前工具挂编辑
    };
    // 20261101 ZJH 「从文件打开…」：控制器经钩子弹文件框
    connect(m_pBtnOpenFile, &QPushButton::clicked, this, [fnSwitchImage] { fnSwitchImage([](TemplatePageController* p) { return p->openImageFile(); }); });
    // 20261101 ZJH 「上一张」
    connect(m_pBtnPrevImage, &QPushButton::clicked, this, [fnSwitchImage] { fnSwitchImage([](TemplatePageController* p) { return p->stepImage(-1); }); });
    // 20261101 ZJH 「下一张」
    connect(m_pBtnNextImage, &QPushButton::clicked, this, [fnSwitchImage] { fnSwitchImage([](TemplatePageController* p) { return p->stepImage(1); }); });
    // 20261031 ZJH 「训练」
    connect(m_pBtnTrain, &QPushButton::clicked, this, [this] {
        endTouch();   // 20261021 ZJH Q16b 评审 A-9：开训练先收取样（训练期间不该还按着「取样」）
        if (m_pCtl) m_pCtl->train();  // 20261031 ZJH 交控制器训练（拒绝时它在提示里说原因）
    });
    // 20261031 ZJH 「放弃改动」：草稿丢掉，手柄与图回到线上那份
    connect(m_pBtnDiscard, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;   // 20261031 ZJH 没有控制器：不理
        endRegionSession();    // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->discardDraft();  // 20261031 ZJH 丢掉这一条的草稿
        m_strRoiKey.clear();   // 20261011 ZJH 手柄回到线上那个框
        applyTool();           // 20261031 ZJH 按当前工具挂编辑
        showImage();           // 20261031 ZJH 图与叠加按线上那份重画
    });
    // 20261031 ZJH 「停止」：停掉这次训练（还在写候选就作废写入，排着或在跑的回测按停止收尾）
    connect(m_pBtnStop, &QPushButton::clicked, this, [this] {
        if (m_pCtl) m_pCtl->stop();  // 20261031 ZJH 交控制器停
    });
    // 20261031 ZJH 「新增模板」：收起图上编辑，控制器新增一份并选中它
    connect(m_pBtnAdd, &QPushButton::clicked, this, [this] {
        if (!m_pCtl) return;         // 20261031 ZJH 没有控制器：不理
        endRoiUi();                  // 20261031 ZJH 收起模型框手柄
        endRegionSession();          // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->addTemplate();       // 20261031 ZJH 新增一份停用的空模板并选中
        applyTool();                 // 20261031 ZJH 按当前工具挂编辑
    });
    // 20261031 ZJH 「删除模板」：第一下只进待确认，3 秒内同一条再点才删
    connect(m_pBtnRemove, &QPushButton::clicked, this, [this] {
        if (!m_pCtl || !m_pCtl->current()) return;  // 20261031 ZJH 没控制器或没选中：不理
        // 20261011 ZJH Q2c 评审 F22：删的是线上模板（产线当场少一份），同项目其它就地的破坏性动作——第一下只提示，3 秒内再点才删
        const QString strKey = m_pCtl->current()->key();
        if (m_strRemoveArmedKey != strKey) {                 // 20261031 ZJH 不是待确认的那一条：这一下只进待确认
            m_strRemoveArmedKey = strKey;                    // 20261031 ZJH 记下待确认的条目
            m_pBtnRemove->setText(tr("再点一次删除"));             // 20261031 ZJH 按钮字改成再点一次
            setButtonTone(m_pBtnRemove, ButtonTone::Stop);   // 20261028 ZJH P3-e：待确认——红实心白字（再点就删），与平时的红描边分得开
            const int nGen = ++m_nRemoveArmGen;              // 20261031 ZJH 新代号（3 秒后只撤自己这一次）
            // 20261031 ZJH 3 秒后：代号没变就撤掉待确认
            QTimer::singleShot(3000, this, [this, nGen] {
                if (nGen == m_nRemoveArmGen) disarmRemove();   // 20261011 ZJH 只撤自己那一次
            });
            return;  // 20261031 ZJH 这一下不删
        }
        disarmRemove();  // 20261031 ZJH 第二下：先撤掉待确认样式
        endRoiUi();      // 20261031 ZJH 收起模型框手柄
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        m_pCtl->removeTemplate();  // 20261031 ZJH 删掉选中的这一份
        applyTool();               // 20261031 ZJH 按当前工具挂编辑
    });
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    // 20261031 ZJH 拖框松手：新框进草稿，接着挂手柄
    connect(pView, &HalconView::roiDrawn, this, [this](const QVariantMap& roi) {
        if (!m_pCtl) return;       // 20261031 ZJH 没有控制器：不理
        m_pCtl->onRoiDrawn(roi);   // 20261011 ZJH 新框进草稿
        m_strRoiKey.clear();       // 20261031 ZJH 手柄要重挂
        applyTool();               // 20261011 ZJH 接着挂手柄，可以再微调
    });
    // 20261031 ZJH 手柄改动：停住或松手、且手柄挂在选中条目上才进草稿
    connect(pView, &HalconView::roiLiveChanged, this, [this](const QVariantMap& roi, bool bSettled) {
        if (!m_pCtl || !bSettled || m_session.active()) return;        // 20261031 ZJH 没控制器、还在拖、或在区域会话里：不理
        const TemplateEntry* pE = m_pCtl->current();                   // 20261031 ZJH 选中的条目
        if (pE && m_strRoiKey == pE->key()) m_pCtl->onRoiDrawn(roi);   // 20261011 ZJH 停住 / 松手：进草稿
    });
    connect(pView, &HalconView::roiEdited, this, &TemplatePage::onRoiEdited);  // 20261031 ZJH 视图交回一笔图形：交区域会话处理
    // 20261021 ZJH Q16b-P3：视图的取样信号（只在本页开了取样时有）
    connect(pView, &HalconView::touchHover, this, &TemplatePage::onTouchHover);
    // 20261031 ZJH 光标离开大图
    connect(pView, &HalconView::touchHoverLeft, this, [this] {
        if (m_bTouch) m_pStrip->view()->setTouchPreview({}, HalconView::TouchShade::None);   // 光标离开大图：预览清掉
    });
    connect(pView, &HalconView::touchClicked, this, &TemplatePage::onTouchClicked);          // 20261031 ZJH 单击：建议进草稿
    // 20261031 ZJH 图上单击：原点工具设原点，擦边工具擦掉点中的那段轮廓
    connect(pView, &HalconView::pixelClicked, this, [this](double dRow, double dCol) {
        // 20261031 ZJH 原点工具且不在会话里：交控制器设原点
        if (m_pCtl && m_pCtl->tool() == TplTool::Origin && !m_session.active()) m_pCtl->onOriginClicked(dRow, dCol);
        // 20261026 ZJH P2-t5：擦边——点中半径按缩放换成图像像素（屏幕上 12 px）
        if (m_pCtl && m_pCtl->tool() == TplTool::Erase && !m_session.active())
            if (m_pCtl->eraseContourAt(dRow, dCol, kErasePickRadius / std::max(0.05, m_pStrip->view()->currentZoom()))) showImage();   // 20261026 ZJH 评审：擦完掩模当场画上
    });
    connect(m_pStrip, &PreviewStrip::regionNewShape, this, &TemplatePage::onRegionNewShape);  // 20261031 ZJH 编辑条「新图形」
    // 20261031 ZJH 编辑条「加入」：按加入模式折这一笔
    connect(m_pStrip, &PreviewStrip::regionAdd, this, [this] { onRegionStroke(RegionEditSession::StrokeMode::Add); });
    // 20261031 ZJH 编辑条「擦除」：按擦除模式折这一笔
    connect(m_pStrip, &PreviewStrip::regionErase, this, [this] { onRegionStroke(RegionEditSession::StrokeMode::Erase); });
    // 20261031 ZJH 编辑条「撤销」：撤掉会话里最近一笔
    connect(m_pStrip, &PreviewStrip::regionUndo, this, [this] {
        if (!m_session.active()) return;  // 20261031 ZJH 没开会话：不理
        m_session.undo();                 // 20261031 ZJH 撤一笔
        refreshRegionOverlay();           // 20261031 ZJH 累计区域重画
    });
    // 20261031 ZJH 编辑条「还原」：丢掉这一轮画的笔，回到会话开始时载入的区域
    connect(m_pStrip, &PreviewStrip::regionRestore, this, [this] {
        if (!m_session.active()) return;  // 20261031 ZJH 没开会话：不理
        if (m_pStrip->view()->roiEditing()) m_pStrip->view()->endRoiEdit(false);  // 20261031 ZJH 有没加入的一笔：丢掉
        m_session.restore();              // 20261031 ZJH 回到载入时的区域
        refreshRegionOverlay();           // 20261031 ZJH 累计区域重画
    });
    // 20261031 ZJH 编辑条「清空」：连载入的区域一起清
    connect(m_pStrip, &PreviewStrip::regionClear, this, [this] {
        if (!m_session.active()) return;  // 20261031 ZJH 没开会话：不理
        m_session.clear();                // 20261031 ZJH 清空
        refreshRegionOverlay();           // 20261031 ZJH 累计区域重画
    });
    connect(m_pStrip, &PreviewStrip::regionFinish, this, &TemplatePage::onRegionFinish);  // 20261031 ZJH 编辑条「完成」
    connect(m_pStrip, &PreviewStrip::regionCancel, this, [this] { endRegionSession(); });  // 20261031 ZJH 编辑条「取消」：收会话不提交
    rebuildSide();  // 20261031 ZJH 右栏先建一份（没选中时是空状态）
}

// ---------------------------------------------------------------- 对外

// 20261031 ZJH 页面露面：重列清单，没选中就选第一条，再按工具挂编辑、画图
void TemplatePage::activate() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不动
    m_pCtl->refresh();    // 20261031 ZJH 重列清单（方案可能变过）
    // 20261031 ZJH 没选中且清单不空：选第一条
    if (!m_pCtl->current() && !m_pCtl->entries().vecEntries.isEmpty()) m_pCtl->select(m_pCtl->entries().vecEntries.first().key());
    m_strRoiKey.clear();  // 20261031 ZJH 手柄按选中重挂
    applyTool();          // 20261031 ZJH 按当前工具进图上编辑
    showImage();          // 20261031 ZJH 画图与叠加
}

// 20261031 ZJH 统一入口：选中这个节点的条目并按下对应工具，找不到交回假
bool TemplatePage::focusEntry(const QString& strStation, const QString& strNode, TplTool eTool) {
    if (!m_pCtl) return false;  // 20261031 ZJH 没有控制器：做不了
    endRoiUi();                 // 20261031 ZJH 收起模型框手柄
    endRegionSession();         // 20261031 ZJH 收掉区域会话（不提交）
    if (!m_pCtl->selectNode(strStation, strNode)) return false;  // 20261031 ZJH 清单里没有这个节点：交回假
    m_pCtl->setTool(eTool);     // 20261031 ZJH 按下对应工具
    m_strRoiKey.clear();        // 20261031 ZJH 手柄按新选中重挂
    applyTool();                // 20261031 ZJH 按工具进图上编辑
    showImage();                // 20261031 ZJH 画图与叠加
    return true;                // 20261031 ZJH 选中了
}

// 20261031 ZJH 用例读：中栏状态行此刻的字
QString TemplatePage::statusShown() const { return m_pStatus->text(); }
// 20261031 ZJH 用例读：中栏图的来历此刻的字
QString TemplatePage::imageShown() const { return m_pImageCaption->chipText(); }

// 20261031 ZJH 用例读：右栏标题，右栏还没建时为空
QString TemplatePage::sideTitle() const { return m_pSideTitle ? m_pSideTitle->text() : QString(); }

// 20261031 ZJH 用例读：某个查找期参数的编辑器，没有或已删交回空
QWidget* TemplatePage::liveEditor(const QString& strKey) const { return m_mapLiveEditors.value(strKey).data(); }

// 20261031 ZJH 清单与右栏推到下一轮事件循环重建，同一轮里多次只排一次
void TemplatePage::scheduleRefresh() {
    if (m_bRefreshQueued) return;   // 20261011 ZJH 已排上：这一轮里多次 changed 合并成一次
    m_bRefreshQueued = true;        // 20261031 ZJH 记下已排上
    // 20261031 ZJH 零延时定时器：回到事件循环再做（不在控件自己的信号里删它）
    QTimer::singleShot(0, this, [this] {
        m_bRefreshQueued = false;   // 20261031 ZJH 先清标记，重建期间再来的变动可以再排
        rebuildList();              // 20261031 ZJH 重建清单（签名不变就不动）
        rebuildSide();              // 20261031 ZJH 重建右栏（结构不变只刷值）
    });
}

// 20261031 ZJH 右栏结构没变时：把查找期参数编辑器原地刷成当前值，可用性跟上
void TemplatePage::syncLiveEditors() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不刷
    const QVariantMap live = m_pCtl->liveParams();  // 20261031 ZJH 查找期键当前值
    const bool bBusy = m_pCtl->busy();              // 20261031 ZJH 忙时编辑器灰
    // 20261031 ZJH 逐个编辑器刷
    for (auto it = m_mapLiveEditors.cbegin(); it != m_mapLiveEditors.cend(); ++it) {
        QWidget* w = it.value().data();                    // 20261031 ZJH 编辑器（可能已被删）
        if (!w) continue;              // 20261031 ZJH 已删的跳过
        const QString strFlag = tplAutoFlagOf(it.key());   // 20261026 ZJH 评审 I1：勾着自动的那几行一直灰着（值由训练按实拍定）
        w->setEnabled(!bBusy && (strFlag.isEmpty() || !m_pCtl->liveAuto(strFlag)));  // 20261031 ZJH 不忙、且没勾自动才可改
        if (w->hasFocus()) continue;   // 20261011 ZJH 正在敲的不动（不把用户半截的输入冲掉）
        const QVariant v = live.value(it.key());           // 20261031 ZJH 这个键的当前值
        const QSignalBlocker block(w);   // 20261011 ZJH 程序化刷新不当成用户改
        if (auto* pD = qobject_cast<QDoubleSpinBox*>(w)) {  // 20261031 ZJH 小数框
            pD->setValue(v.toDouble());                     // 20261031 ZJH 填小数
        } else if (auto* pI = qobject_cast<QSpinBox*>(w)) {  // 20261031 ZJH 整数框
            pI->setValue(v.toInt());                        // 20261031 ZJH 填整数
        } else if (auto* pC = qobject_cast<QCheckBox*>(w)) {  // 20261031 ZJH 勾选框
            pC->setChecked(v.toBool());                     // 20261031 ZJH 勾上布尔值
        } else if (auto* pCb = qobject_cast<QComboBox*>(w)) {  // 20261031 ZJH 下拉
            pCb->setCurrentIndex(std::max(0, pCb->findData(v)));  // 20261031 ZJH 选中值对应的项，找不到选第一项
        }
    }
}

// 20261031 ZJH 「删除模板」撤掉待确认：字与样式回到平时，作废还在等的 3 秒定时器
void TemplatePage::disarmRemove() {
    m_strRemoveArmedKey.clear();  // 20261031 ZJH 没有待确认的条目了
    ++m_nRemoveArmGen;            // 20261031 ZJH 代号加一：排着的 3 秒定时器到点不再动作
    if (m_pBtnRemove) m_pBtnRemove->setText(tr("删除模板"));                 // 20261031 ZJH 按钮字改回「删除模板」
    if (m_pBtnRemove) setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e：撤了待确认，回平时的红描边
}

// 20261031 ZJH 用例读：右栏全部标签的字，一个一行
QString TemplatePage::sideText() const {
    QStringList lst;   // 20261011 ZJH 右栏里所有标签的字（按出现顺序）
    if (m_pSide) {     // 20261031 ZJH 右栏建过才读
        // 20261031 ZJH 逐个标签取字（20261104 ZJH P3b：参数名放不下会省略——有全名的取全名）
        for (const QLabel* p : m_pSide->findChildren<QLabel*>()) {
            const QVariant varFull = p->property("fullName");   // 20261104 ZJH 参数名的全名（别的标签没有）
            lst << (varFull.isValid() ? varFull.toString() : p->text());   // 20261104 ZJH 有全名取全名
        }
    }
    return lst.join(QLatin1Char('\n'));  // 20261031 ZJH 按换行连起来
}

// ---------------------------------------------------------------- 刷新

// 20261031 ZJH 重建左栏清单：签名不变不动，变了整份重列并选回选中项
void TemplatePage::rebuildList() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不建
    const TemplateEntryList& lst = m_pCtl->entries();  // 20261102 ZJH 清单（条目）
    const TemplateEntry* pCur = m_pCtl->current();     // 20261031 ZJH 选中的条目
    QStringList lstSig;   // 20261102 ZJH 签名：组、键、字、状态字、选中
    // 20261031 ZJH 每个条目拼一段：组键、键、显示文字、状态字
    for (const TemplateEntry& e : lst.vecEntries) lstSig << e.strGroupKey + QLatin1Char('|') + e.key() + QLatin1Char('|') + e.strLabel + QLatin1Char('|') + m_pCtl->pillOf(e.key());
    lstSig << (pCur ? pCur->key() : QString());   // 20261102 ZJH 再拼选中的键
    const QString strSig = lstSig.join(QLatin1Char('\n'));  // 20261031 ZJH 各段按换行连成签名
    if (strSig == m_strListSig) return;                     // 20261031 ZJH 签名没变：不重建
    m_strListSig = strSig;  // 20261031 ZJH 记下新签名
    m_bSyncing = true;      // 20261031 ZJH 程序化改控件期间不回发（接线里看这个标志）
    {
        const QSignalBlocker block(m_pTree);  // 20261031 ZJH 重列期间清单不发选中变化
        m_pTree->clear();                     // 20261031 ZJH 清掉旧行
        QTreeWidgetItem* pGroup = nullptr;    // 20261031 ZJH 当前组标题行
        QString strGroupKey;                  // 20261031 ZJH 当前组的键
        QTreeWidgetItem* pSel = nullptr;      // 20261031 ZJH 要选回的那一行
        // 20261031 ZJH 逐条目建行，换组时先插一行组标题
        for (const TemplateEntry& e : lst.vecEntries) {
            if (!pGroup || e.strGroupKey != strGroupKey) {   // 20261011 ZJH 换组：一行组标题（不可选）
                pGroup = new QTreeWidgetItem(m_pTree, QStringList{e.strGroup});  // 20261031 ZJH 组标题行
                pGroup->setFlags(Qt::ItemIsEnabled);         // 20261031 ZJH 只可用、不可选
                QFont f = pGroup->font(0);                   // 20261031 ZJH 取标题行的字体
                f.setBold(true);  // 20261031 ZJH 组标题用粗体，和下面的条目行分开
                pGroup->setFont(0, f);                       // 20261031 ZJH 粗体字体设回标题行第一列
                pGroup->setFirstColumnSpanned(true);         // 20261031 ZJH 标题跨两列
                strGroupKey = e.strGroupKey;                 // 20261031 ZJH 记下当前组键
            }
            auto* pItem = new QTreeWidgetItem(pGroup, QStringList{e.strLabel, m_pCtl->pillOf(e.key())});  // 20261031 ZJH 条目行：名字 | 状态字，挂在组标题下
            pItem->setData(0, Qt::UserRole, e.key());        // 20261031 ZJH 键存在第一列（选中时取它）
            pItem->setToolTip(0, e.strLabel);                // 20261031 ZJH 悬停看全名（名字列可能被截）
            if (pCur && e.key() == pCur->key()) pSel = pItem;  // 20261031 ZJH 正是选中的那条：记下
        }
        m_pTree->expandAll();  // 20261031 ZJH 全部展开
        if (pSel) m_pTree->setCurrentItem(pSel);               // 20261031 ZJH 选回选中项（信号已屏蔽）
    }
    m_bSyncing = false;  // 20261031 ZJH 程序化改完
}

// 20261031 ZJH 中栏按钮与状态行：只改属性、不删控件，按选中条目、忙闲、草稿现算
void TemplatePage::syncCenter() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不动
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    const bool bModel = pE && pE->eKind == TrainKind::Template;   // 20261102 ZJH 只有模板类有图上工具与训练
    const bool bBusy = m_pCtl->busy();            // 20261031 ZJH 训练 / 回测进行中
    const TrainKeys keys = m_pCtl->currentKeys();  // 20261031 ZJH 选中条目的键集（掩模、负区域、原点有没有）
    m_bSyncing = true;  // 20261031 ZJH 程序化改控件期间不回发
    // 20261031 ZJH 当前工具那颗按钮按下
    if (QAbstractButton* p = m_pToolGroup->button(static_cast<int>(m_pCtl->tool()))) p->setChecked(true);
    m_pBtnBox->setEnabled(bModel && !bBusy);              // 20261031 ZJH 能编辑且不忙才可改模型框
    m_pBtnRedraw->setEnabled(bModel && !bBusy);           // 20261031 ZJH 重新框同上
    const bool bTouchable = touchable();                  // 20261021 ZJH Q16b-P3：匹配条目、模型框工具、有图不忙才可点
    m_pBtnTouch->setEnabled(m_bTouch || bTouchable);      // 20261031 ZJH 开着时一直可点（好弹起），否则看能不能取样
    // 20261021 ZJH Q16b 评审 B-11：灰着时提示说为什么（同编辑器的取样按钮）
    m_pBtnTouch->setToolTip(m_bTouch || bTouchable
                                ? tr("取样：鼠标停在件上看模型框建议（浅蓝；红 = 边太少 / 纹理太弱，照样能用），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点一下退出")
                                : tr("取样只给匹配条目（形状 / 灰度 / 形变匹配）的模型框：工具选「模型框」，有图且不在训练时可用"));
    {
        const QSignalBlocker blockTouch(m_pBtnTouch);  // 20261031 ZJH 程序化改勾选不发信号
        m_pBtnTouch->setChecked(m_bTouch);             // 20261031 ZJH 按下状态跟着取样开没开
    }
    // 20261031 ZJH 掩模：多模板那份都有，单份看能力表有没有掩模键
    m_pBtnMask->setEnabled(bModel && !bBusy && (pE->nTemplate >= 0 || !keys.strMaskKey.isEmpty()));
    // 20261011 ZJH Q2c-T10 负区域：单份看能力表有没有这个键；多模板那一份（形状匹配）每份都有
    m_pBtnClutter->setEnabled(bModel && !bBusy && (pE->nTemplate >= 0 || !keys.strClutterKey.isEmpty()));
    m_pBtnOrigin->setEnabled(bModel && !bBusy && keys.bOrigin);            // 20261031 ZJH 原点：能力表里有原点才可点
    m_pBtnErase->setEnabled(bModel && !bBusy && m_pCtl->eraseCapable());   // 20261026 ZJH P2-t5
    {
        const QSignalBlocker block(m_pSource);  // 20261031 ZJH 程序化改来源不发信号
        m_pSource->setCurrentIndex(static_cast<int>(m_pCtl->imageSource()));  // 20261031 ZJH 来源下拉对上控制器
    }
    m_pBtnTrain->setEnabled(bModel && !bBusy);       // 20261031 ZJH 能编辑且不忙才可训练
    m_pEffect->setEffect(m_pCtl->currentEffect());   // 20261026 ZJH 评审 M6：查找期参数改了（判定线 / 角度窗）效果条当场跟上，不等重评
    m_pBtnTrain->setText(bBusy ? tr("训练中…") : (m_bProduction ? tr("用当前帧重训") : tr("训练")));   // 20261011 ZJH Q3-T6 精简态改字
    m_pSource->setEnabled(!m_bProduction);   // 20261011 ZJH Q3-T6 精简态：图像固定当前帧
    m_pBtnOpenFile->setEnabled(!m_bProduction && pE);    // 20261101 ZJH P1-2：选着条目、不在精简态才能从文件打开
    m_pBtnPrevImage->setEnabled(m_pCtl->canStepImage());  // 20261101 ZJH P1-2：图来自某个文件才能翻（控制器判，精简态也在里面）
    m_pBtnNextImage->setEnabled(m_pCtl->canStepImage());  // 20261101 ZJH 同上
    m_pBtnDiscard->setEnabled(!bBusy && m_pCtl->draft().dirty());  // 20261031 ZJH 不忙且有草稿才可放弃
    m_pBtnStop->setVisible(bBusy);           // 20261031 ZJH 忙时才露「停止」
    // 20261031 ZJH 新增模板：不忙且选中的是形状匹配
    m_pBtnAdd->setEnabled(!bBusy && pE && pE->strToolType == QLatin1String("ShapeMatch"));
    m_pBtnRemove->setEnabled(!bBusy && pE && pE->nTemplate >= 0);  // 20261031 ZJH 删除模板：不忙且是多模板里的一份
    m_pStatus->setText(m_pCtl->statusText());                      // 20261031 ZJH 状态行
    // 20261011 ZJH 图的来历：没有图时说没有（来源下拉选了当前帧却没帧，人要看得出来）
    // 20261101 ZJH P1-1：没图时也照控制器的说法写（怎么拿到一张图），只有连说法都没有才写「（没有）」
    const QString strImgLabel = m_pCtl->imageLabel();   // 20261101 ZJH 控制器给的来源说明
    m_pImageCaption->setChipText((m_pCtl->image().IsInitialized() || !strImgLabel.isEmpty()) ? tr("图：%1").arg(strImgLabel) : tr("图：（没有）"));
    if (!bBusy) m_pProgress->setVisible(false);                    // 20261031 ZJH 不忙时进度条藏起
    m_bSyncing = false;  // 20261031 ZJH 程序化改完
}

// 20261031 ZJH 重建右栏：签名没变只把编辑器刷成新值，变了整份新建再换进滚动区
void TemplatePage::rebuildSide() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不建
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    // 20261011 ZJH 签名：选中、状态字、线上版本、版本数、最近一次回测、查找期参数、忙、草稿
    QStringList lstSig;
    if (pE) {  // 20261031 ZJH 选中了条目才拼签名
        // 20261031 ZJH 依次拼进签名：键、状态字、线上版本、版本数，下面各行接着拼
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
               << QString::number(m_pCtl->draft().bClutter) << QString::number(m_pCtl->draft().bClutterCleared)
               // 20261026 ZJH P2-t1：训练摘要换了（重训 / 撤回）右栏的自动值要跟上
               << m_pCtl->currentModelJson().value(QStringLiteral("trainedAt")).toString()
               // 20261026 ZJH P2-t3：查找期自动勾、告警
               << QString::number(m_pCtl->liveAuto(QLatin1String(kTplAutoScore))) << QString::number(m_pCtl->liveAuto(QLatin1String(kTplAutoAngle)))
               << m_pCtl->warnings().join(QLatin1Char('|'));
    }
    const QString strSig = lstSig.join(QLatin1Char('\n'));  // 20261031 ZJH 各项按换行连成签名
    if (strSig == m_strSideSig && m_pSide) {                // 20261031 ZJH 签名没变且右栏建过
        syncLiveEditors();   // 20261011 ZJH Q2c 评审 F2：结构没变，只把编辑器刷成新值
        return;              // 20261031 ZJH 不重建
    }
    if (!m_pSideHost) return;  // 20261104 ZJH P3b：容器交给宿主后宿主先没了（窗口收尾）：不再建
    m_strSideSig = strSig;     // 20261031 ZJH 记下新签名
    m_nVersionRows = 0;        // 20261031 ZJH 版本行数从零重数
    QWidget* pOld = m_pSide.data();   // 20261104 ZJH P3b：旧的那一份（新的建好后换下、推迟删）
    m_pSide = new QWidget();   // 20261011 ZJH setWidget 会删掉旧的那个（20261104 ZJH P3b：建好后换进常驻容器，旧的由下面 fnInstall 换下）
    // 20261104 ZJH P3b：新内容换进常驻容器——旧的先摘下藏起、推迟删（编辑器 / 按钮可能正在自己的信号里：Q2c 评审 F2），新的摆进去露出；
    // 原来是滚动区 takeWidget / setWidget 换一份，容器交到整页右栏后滚动区不在了，换在容器里两处都成立
    auto fnInstall = [this, pOld] {
        QLayout* pHostL = m_pSideHost->layout();   // 20261104 ZJH 容器的竖排
        if (pOld) {                       // 20261104 ZJH 有旧的
            pHostL->removeWidget(pOld);   // 20261104 ZJH 摘出竖排
            pOld->hide();                 // 20261104 ZJH 藏起（同原来 takeWidget 换父时的藏）
            pOld->deleteLater();          // 20261104 ZJH 等回到事件循环再删
        }
        pHostL->addWidget(m_pSide);       // 20261104 ZJH 新的摆进去（换父进容器）
        m_pSide->show();                  // 20261104 ZJH 当场露出（同原来 setWidget 里的 show；不等排着的显示）
        emit sideRebuilt();               // 20261104 ZJH 宿主据此重给参数面板跳过的键
    };
    auto* pLay = new QVBoxLayout(m_pSide);                        // 20261031 ZJH 右栏竖排
    pLay->setContentsMargins(hvMargins(uiTokens().nSpace1, 0));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 0, 4, 0)
    m_pSideTitle = sectionLabel(pE ? pE->strLabel : tr("左边选一个模板"), m_pSide);  // 20261031 ZJH 标题：选中条目的名字，没选时一句提示
    m_pSideTitle->setWordWrap(true);  // 20261031 ZJH 长标题折行
    pLay->addWidget(m_pSideTitle);    // 20261031 ZJH 标题摆在顶上
    if (!pE) {                        // 20261031 ZJH 没选条目
        // 20261028 ZJH P3-g（审核 V12）：没选模板时右栏原来只有顶上一行「左边选一个模板」，改成居中的空状态；
        // 标题标签留着但藏起（sideTitle() 照旧读得到这句，用例与别处不受影响）
        m_pSideTitle->hide();   // 20261028 ZJH 标题标签藏起（字留着）
        auto* pEmpty = new EmptyState(m_pSide);   // 20261028 ZJH 空状态（随右栏一起换）
        pEmpty->setContent(QString::fromLatin1(icons::kEmptySelect), tr("左边选一个模板"), tr("它的模型框、参数、回测与版本列在这里"));   // 20261028 ZJH 图标 + 标题 + 说明
        pLay->addWidget(pEmpty, 1);   // 20261028 ZJH 占满右栏（空状态自己上下居中，不再要弹簧）
        m_mapLiveEditors.clear();     // 20261104 ZJH P3b：编辑器表清空（旧编辑器随旧内容删；守卫指针本来也会空，这里不留旧键）
        fnInstall();                  // 20261011 ZJH Q2c 评审 F2：旧的推迟删（不在它自己的信号里删）；20261104 ZJH P3b：换进常驻容器
        return;  // 20261031 ZJH 没选条目，到此为止
    }
    const bool bBusy = m_pCtl->busy();                 // 20261031 ZJH 忙时编辑器都灰
    pLay->addWidget(valueLabel(tr("状态：%1").arg(m_pCtl->pillOf(pE->key())), m_pSide));  // 20261031 ZJH 状态字（同清单右侧那列）
    // 20261104 ZJH P3b（设计 §4 P3「参数名列定宽、不折行……『自动』勾单独一列对齐」，原型 paramsHtml 的 prow：名称 | 值 | 尾巴）：
    // 键值、告警、查找期参数、建模参数（含高级）摆进同一张三列网格——名称一列定宽（同整页右栏的参数面板，两边编辑器一列对齐）、
    // 值一列吃剩下的宽、「自动」勾单独一列。原来键值与查找期各一个表单、建模一张网格、高级再一张，名称用会折行的标签：
    // 右栏窄时第一列被挤成一字一行，三处的「自动」勾也各在各的位置
    auto* pGrid = new QGridLayout();                     // 20261104 ZJH 三列网格
    pGrid->setContentsMargins(0, 0, 0, 0);               // 20261104 ZJH 贴边（外面竖排留了边）
    pGrid->setHorizontalSpacing(uiTokens().nSpace2);     // 20261104 ZJH 列与列之间 8（同参数面板）
    pGrid->setVerticalSpacing(uiTokens().nSpace1);       // 20261104 ZJH 行与行之间 4（同参数面板）
    pGrid->setColumnStretch(1, 1);                       // 20261104 ZJH 值一列吃剩下的宽
    int nGridRow = 0;                                    // 20261104 ZJH 网格行号
    // 20261104 ZJH 一行键值：名称 | 值（跨值与「自动」两列；长路径折行）
    auto fnKv = [&](const QString& strKey, const QString& strName, const QString& strValue) {
        pGrid->addWidget(nameLabel(strName, strKey, QString()), nGridRow, 0);    // 20261104 ZJH 名称
        pGrid->addWidget(valueLabel(strValue, m_pSide), nGridRow, 1, 1, 2);     // 20261104 ZJH 值
        ++nGridRow;                                                              // 20261104 ZJH 下一行
    };
    // 20261104 ZJH 一行通栏：告警、小节标题、场景、「高级」开关
    auto fnSpan = [&](QWidget* w) { pGrid->addWidget(w, nGridRow++, 0, 1, 3); };
    fnKv(QStringLiteral("@at"), tr("用在"), tr("%1 / %2").arg(pE->strStation, pE->strNode));   // 20261031 ZJH 用在：工位 / 节点
    fnKv(QStringLiteral("@kind"), tr("方式"), trainKindText(pE->eKind));                       // 20261031 ZJH 方式：训练方式的中文名
    if (pE->eKind == TrainKind::Template) {                      // 20261102 ZJH 模板类条目
        // 20261011 ZJH Q2c 评审 F23（规格 §7 键值）：保存在——参考图所在目录（相对 recipes）
        const QString strRef = m_pCtl->onlineModel().value(QStringLiteral("refImage")).toString();
        // 20261031 ZJH 参考图路径只取目录，没有参考图写破折号
        fnKv(QStringLiteral("@saved"), tr("保存在"), strRef.isEmpty() ? tr("—") : QFileInfo(strRef).path());
        HalconCpp::HRegion hoMask;  // 20261031 ZJH 该画的掩模（只用来判有没有）
        // 20261031 ZJH 掩模一行：已清空、已改、有、无四种说法
        fnKv(QStringLiteral("@mask"), tr("掩模"), m_pCtl->draft().bMaskCleared ? tr("已清空（未训练）")
                                                   : (m_pCtl->currentMaskRegion(&hoMask) ? (m_pCtl->draft().bMask ? tr("已改（未训练）") : tr("有")) : tr("无")));
        const TemplateDraft& d = m_pCtl->draft();  // 20261031 ZJH 草稿（负区域、原点都在里面）
        // 20261011 ZJH Q2c-T10 负区域（有这个键的才列）
        if (pE->nTemplate >= 0 || !m_pCtl->currentKeys().strClutterKey.isEmpty()) {
            HalconCpp::HRegion hoClutter;          // 20261031 ZJH 该画的负区域（只用来判有没有）
            // 20261031 ZJH 负区域一行：已清空、已改、有、无四种说法
            fnKv(QStringLiteral("@clutter"), tr("负区域"), d.bClutterCleared ? tr("已清空（未训练）")
                                                           : (m_pCtl->currentClutterRegion(&hoClutter) ? (d.bClutter ? tr("已改（未训练）") : tr("有")) : tr("无")));
        }
        // 20261031 ZJH 原点一行：草稿里设过写列与行（像素，未训练），没设写破折号
        fnKv(QStringLiteral("@origin"), tr("原点"), d.bOrigin ? tr("(%1, %2) px（未训练）").arg(d.dOriginCol, 0, 'f', 1).arg(d.dOriginRow, 0, 'f', 1) : tr("—"));
    }
    m_mapLiveEditors.clear();   // 20261031 ZJH 编辑器表重来（旧编辑器随旧右栏删）（20261104 ZJH P3b：挪到这里——训练集 / 交付包条目也清）

    if (pE->eKind == TrainKind::Template) {  // 20261102 ZJH 模板类：告警、参数、建模参数（20261104 ZJH P3b：同一张网格；回测、版本在网格下面）
        // ---- 20261026 ZJH P2-t3（D-o）：告警带建议 ----
        for (const QString& strWarn : m_pCtl->warnings()) {
            QLabel* pWarn = valueLabel(strWarn, m_pSide);                      // 20261031 ZJH 一条告警一行
            pWarn->setObjectName(QStringLiteral("tplWarn"));                   // 20261031 ZJH 起对象名，便于按名找到告警行
            pWarn->setProperty("level", 2);   // 20261026 ZJH 黄 / 橙（主题按 level 着色）
            fnSpan(pWarn);                    // 20261031 ZJH 摆进右栏（20261104 ZJH P3b：网格里通栏一行）
        }
        // ---- 参数：改了就生效 ----
        fnSpan(sectionLabel(tr("参数（改了就生效，记审计）"), m_pSide));   // 20261104 ZJH P3b：网格里通栏一行
        const QVariantMap live = m_pCtl->liveParams();  // 20261031 ZJH 查找期键当前值
        // 20261031 ZJH 每个查找期键一行编辑器，按规格类型挑控件
        for (auto it = live.cbegin(); it != live.cend(); ++it) {
            const QString strKey = it.key();            // 20261031 ZJH 键
            const abi::ParamSpec s = m_pCtl->specOf(strKey);  // 20261031 ZJH 规格（类型、范围、说明）
            QWidget* pEditor = nullptr;                       // 20261031 ZJH 这一行的编辑器
            if (s.type == abi::ParamType::Enum) {             // 20261031 ZJH 枚举：下拉
                auto* pCombo = new QComboBox(m_pSide);        // 20261031 ZJH 下拉编辑器
                // 20261031 ZJH 逐项加：显示文字没写就用值本身
                for (int i = 0; i < s.lstEnumValue.size(); ++i) pCombo->addItem(s.lstEnumText.value(i, s.lstEnumValue.at(i).toString()), s.lstEnumValue.at(i));
                pCombo->setCurrentIndex(std::max(0, pCombo->findData(it.value())));            // 20261031 ZJH 选中此刻的值，找不到选第一项
                // 20261031 ZJH 用户选了一项：值变了才写
                connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, strKey, pCombo](int) {
                    if (m_pCtl->liveParams().value(strKey) == pCombo->currentData()) return;   // 20261011 ZJH Q2c 评审 F2：没变不写
                    m_pCtl->setLive(strKey, pCombo->currentData());  // 20261031 ZJH 改了就生效（交控制器写）
                });
                pEditor = pCombo;  // 20261031 ZJH 这一行用下拉
            } else if (s.type == abi::ParamType::Int) {              // 20261031 ZJH 整数：整数框
                auto* pSpin = new QSpinBox(m_pSide);  // 20261031 ZJH 整数框
                // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
                pSpin->setRange(s.varMin.isValid() ? s.varMin.toInt() : -1000000, s.varMax.isValid() ? s.varMax.toInt() : 1000000);
                pSpin->setValue(it.value().toInt());  // 20261031 ZJH 填上此刻的值
                // 20261031 ZJH 编辑完（回车或失焦）：值变了才写
                connect(pSpin, &QSpinBox::editingFinished, this, [this, strKey, pSpin] {
                    if (m_pCtl->liveParams().value(strKey).toInt() == pSpin->value()) return;   // 20261011 ZJH Q2c 评审 F2：没变不写（失焦也会发）
                    m_pCtl->setLive(strKey, pSpin->value());  // 20261031 ZJH 改了就生效
                });
                pEditor = pSpin;  // 20261031 ZJH 这一行用整数框
            } else if (s.type == abi::ParamType::Bool) {      // 20261031 ZJH 布尔：勾选框
                auto* pCheck = new QCheckBox(m_pSide);  // 20261031 ZJH 勾选框
                pCheck->setChecked(it.value().toBool());  // 20261031 ZJH 勾上此刻的值
                // 20261031 ZJH 勾选一变就写（改了就生效）
                connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { m_pCtl->setLive(strKey, b); });
                pEditor = pCheck;                       // 20261031 ZJH 这一行用勾选框
            } else {  // 20261031 ZJH 其余按小数
                auto* pSpin = new QDoubleSpinBox(m_pSide);  // 20261031 ZJH 小数框
                pSpin->setDecimals(std::max(0, s.nDecimals));  // 20261031 ZJH 小数位数取规格（不小于 0）
                // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
                pSpin->setRange(s.varMin.isValid() ? s.varMin.toDouble() : -1.0e6, s.varMax.isValid() ? s.varMax.toDouble() : 1.0e6);
                pSpin->setValue(it.value().toDouble());        // 20261031 ZJH 填上此刻的值
                if (!s.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + s.strSuffix);                       // 20261031 ZJH 规格带单位就挂后缀
                // 20261031 ZJH 编辑完（回车或失焦）：值变了才写
                connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strKey, pSpin] {
                    if (std::abs(m_pCtl->liveParams().value(strKey).toDouble() - pSpin->value()) < 1e-12) return;   // 20261011 ZJH Q2c 评审 F2：没变不写
                    m_pCtl->setLive(strKey, pSpin->value());  // 20261031 ZJH 改了就生效
                });
                pEditor = pSpin;  // 20261031 ZJH 这一行用小数框
            }
            pEditor->setEnabled(!bBusy);  // 20261031 ZJH 忙时灰
            pEditor->setToolTip(s.strTip);                   // 20261031 ZJH 悬停取规格说明
            m_mapLiveEditors.insert(strKey, pEditor);        // 20261031 ZJH 记进编辑器表（值变了原地刷）
            // 20261104 ZJH P3b：名称（定宽、不折行、悬停全名 + 规格说明）在第一列、编辑器在第二列
            pGrid->addWidget(nameLabel(m_pCtl->specLabel(strKey), strKey, s.strTip), nGridRow, 0);
            pGrid->addWidget(pEditor, nGridRow, 1);
            // 20261026 ZJH P2-t3（裁定 P2t-3）：最低分数、角度范围可以「自动（按实拍）」——勾着时值由训练按最近的生产图定，编辑器灰着
            const QString strFlag = tplAutoFlagOf(strKey);   // 20261026 ZJH 这一行归哪个自动标志
            if (!strFlag.isEmpty() && m_pCtl->liveAutoCapable(strFlag)) {  // 20261031 ZJH 这一行有自动档且这条能开
                const bool bAutoOn = m_pCtl->liveAuto(strFlag);      // 20261031 ZJH 自动此刻开着没有
                const QJsonObject jsLast = m_pCtl->lastBacktest();   // 20261026 ZJH 依据记在最近一次回测里
                // 20261031 ZJH 依据：最低分数读「autoScoreBasis」，角度读「autoAngleBasis」
                const QString strBasis = jsLast.value(strFlag == QLatin1String(kTplAutoScore) ? QStringLiteral("autoScoreBasis") : QStringLiteral("autoAngleBasis")).toString();
                pEditor->setEnabled(!bBusy && !bAutoOn);        // 20261031 ZJH 自动开着时编辑器灰
                // 20261031 ZJH 自动开着时悬停说依据，没有依据说下次训练定
                if (bAutoOn) pEditor->setToolTip(strBasis.isEmpty() ? tr("自动：下次训练按最近的生产图定") : tr("自动：%1").arg(strBasis));
                if (strKey != QLatin1String("angleExtent")) {   // 20261026 ZJH 角度一个勾管两行（挂在起始角那行）
                    // 20261104 ZJH P3b：「自动」勾单独摆在第三列（原来与编辑器挤在同一行的小横排里，和建模参数那一列对不齐）
                    auto* pAuto = new QCheckBox(tr("自动"), m_pSide);  // 20261031 ZJH 「自动」勾
                    pAuto->setObjectName(QStringLiteral("tplLiveAuto_") + strFlag);  // 20261031 ZJH 对象名带标志（用例按名找）
                    pAuto->setChecked(bAutoOn);                   // 20261031 ZJH 勾上此刻开没开
                    pAuto->setEnabled(!bBusy);                    // 20261031 ZJH 忙时灰
                    // 20261031 ZJH 悬停说自动怎么定（最低分数、角度各一句）
                    pAuto->setToolTip(strFlag == QLatin1String(kTplAutoScore) ? tr("按实拍定：最弱的真实实例 − 0.05，钳 0.30–0.80")
                                                                              : tr("按实拍定：对称，半宽 = 实拍最大角 + 5°，至少 ±10°"));
                    // 20261031 ZJH 勾选一变：开关自动，右栏推到下一轮重建
                    connect(pAuto, &QCheckBox::toggled, this, [this, strFlag](bool bOn) {
                        m_strSideSig.clear();                 // 20261026 ZJH 评审：不论成没成都重建（权限拒了勾选框要回弹）
                        m_pCtl->setLiveAuto(strFlag, bOn);    // 20261031 ZJH 让控制器开 / 关这个自动
                        scheduleRefresh();                    // 20261026 ZJH 推到下一轮（勾选框正在自己的信号里）
                    });
                    pGrid->addWidget(pAuto, nGridRow, 2);     // 20261031 ZJH 勾摆在行尾（20261104 ZJH P3b：第三列）
                }
            }
            ++nGridRow;   // 20261104 ZJH P3b：下一行
        }

        // ---- 20261011 ZJH Q2c 评审 F23（规格 §7）：建模参数；灰度匹配的角度窗是建模输入，在这里改进草稿、训练生效才写 ----
        // 20261026 ZJH P2-t1（D-o）：一行 = 名称 | 值（自动时写自动成了多少）| ☑自动；形状匹配的建模键都能改；专家 / 隐藏档折进「高级」
        const QVector<TplParamRow> vecModelRows = m_pCtl->modelRows();   // 20261026 ZJH 建模参数行（下面的版本表另有 rows）
        if (!vecModelRows.isEmpty()) {                      // 20261031 ZJH 有建模参数才列这一节
            // 20261026 ZJH P2-t4：调机态改了马上重训（D-p），生产态要点「用当前帧重训」（20261104 ZJH P3b：网格里通栏一行）
            fnSpan(sectionLabel(m_pCtl->liveRetrain() ? tr("建模参数（改了马上重训）") : tr("建模参数（改了要训练）"), m_pSide));
            const QString strScene = m_pCtl->sceneText();   // 20261026 ZJH 场景（P2t-9）
            // 20261031 ZJH 有场景才写一行（20261104 ZJH P3b：网格里通栏一行）
            if (!strScene.isEmpty()) fnSpan(valueLabel(tr("场景：%1").arg(strScene), m_pSide));
            const QStringList lstDraftable = m_pCtl->draftModelKeys();  // 20261031 ZJH 能进草稿的建模键
            // 20261104 ZJH P3b：现场档几行先摆，再摆「高级」开关，高级几行摆在同一张网格里（缺省藏）——原来高级是另一张网格，三列各宽各的、「自动」一列对不齐
            int nAdv = 0;   // 20261026 ZJH 高级项数
            for (const TplParamRow& row : vecModelRows) {
                if (row.bAdvanced) {   // 20261104 ZJH 高级档：后面摆
                    ++nAdv;            // 20261104 ZJH 数一项
                    continue;          // 20261104 ZJH 先跳过
                }
                // 20261026 ZJH 评审 M5：生产精简态只看不改（建模键回调机页改，同掩模 / 负区域）
                const bool bEditable = lstDraftable.contains(row.strKey) && !m_bProduction;
                addModelRow(pGrid, nGridRow++, row, bEditable, bBusy);   // 20261031 ZJH 其余摆进现场档网格（20261104 ZJH P3b：同一张网格）
            }
            if (nAdv > 0) {   // 20261026 ZJH 有高级项才给开关
                auto* pAdvBtn = new QPushButton(tr("高级（%1 项）").arg(nAdv), m_pSide);   // 20261028 ZJH P3-b：字里去掉了 ▾ ▸（开合由箭头图标表示）
                pAdvBtn->setObjectName(QStringLiteral("tplModelAdvancedToggle"));     // 20261031 ZJH 对象名（用例按名找）
                pAdvBtn->setFlat(true);  // 20261031 ZJH 扁平按钮，像一行可点的字
                pAdvBtn->setIcon(themedIcon(QString::fromLatin1(m_bAdvancedOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261028 ZJH 开着朝下、收着朝右
                pAdvBtn->setLayoutDirection(Qt::RightToLeft);   // 20261028 ZJH 箭头摆在字后面（同原来 ▾ ▸ 在字后）
                fnSpan(pAdvBtn);                                // 20261031 ZJH 开关摆进右栏（20261104 ZJH P3b：网格里通栏一行）
                QVector<QWidget*> vecAdv;                       // 20261104 ZJH P3b：高级几行摆进去的部件（开合一起露 / 藏）
                for (const TplParamRow& row : vecModelRows) {   // 20261104 ZJH 高级档逐行
                    if (!row.bAdvanced) continue;               // 20261104 ZJH 现场档上面摆过了
                    const bool bEditable = lstDraftable.contains(row.strKey) && !m_bProduction;   // 20261026 ZJH 评审 M5：生产精简态只看不改
                    addModelRow(pGrid, nGridRow++, row, bEditable, bBusy, &vecAdv);   // 20261031 ZJH 高级档摆进网格，部件收下
                }
                for (QWidget* w : vecAdv) w->setVisible(m_bAdvancedOpen);   // 20261031 ZJH 高级区按记住的状态显隐
                // 20261028 ZJH 点「高级」：开合切换，同步换箭头图标
                connect(pAdvBtn, &QPushButton::clicked, this, [this, pAdvBtn, vecAdv] {
                    m_bAdvancedOpen = !m_bAdvancedOpen;   // 20261026 ZJH 记住（重建右栏时保持）
                    for (QWidget* w : vecAdv) w->setVisible(m_bAdvancedOpen);   // 20261031 ZJH 高级区按新状态显隐（20261104 ZJH P3b：逐个部件）
                    pAdvBtn->setIcon(themedIcon(QString::fromLatin1(m_bAdvancedOpen ? icons::kChevronDown : icons::kChevronRight)));   // 20261028 ZJH P3-b：只换箭头（字不变）
                });
            }
        }
    }
    pLay->addLayout(pGrid);   // 20261104 ZJH P3b：键值 + 参数网格摆进右栏（回测、版本、训练集按钮在它下面）

    if (pE->eKind == TrainKind::Template) {  // 20261104 ZJH P3b：模板类接着摆回测、版本
        // ---- 最近一次回测 ----
        pLay->addWidget(sectionLabel(tr("回测（最近的生产图）"), m_pSide));
        const QJsonObject last = m_pCtl->lastBacktest();  // 20261031 ZJH 最近一次回测的摘要
        if (last.isEmpty()) {  // 20261031 ZJH 还没回测过
            pLay->addWidget(valueLabel(tr("还没回测过；训练后会自动回测"), m_pSide));  // 20261031 ZJH 说明训练后会自动回测
        } else {               // 20261031 ZJH 有回测：拼一行结论加时刻
            // 20261031 ZJH 回测时刻：毫秒时间戳换成「月-日 时:分」
            const QString strWhen = QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(last.value(QStringLiteral("t")).toDouble())).toString(QStringLiteral("MM-dd HH:mm"));
            const bool bPass = last.value(QStringLiteral("pass")).toBool();  // 20261031 ZJH 回测通过没有
            // 20261026 ZJH P2-t3：调机态变差也照用的那一版（评审 I2：线上还是它才说）
            const bool bWorse = bPass && last.value(QStringLiteral("worse")).toBool() && last.value(QStringLiteral("version")).toInt() == m_pCtl->onlineVersion();
            // 20261031 ZJH 结论三种：生效但变差、通过、没生效（带原因）
            const QString strText = bWorse ? tr("已生效，但比调之前差：%1").arg(last.value(QStringLiteral("worseText")).toString())
                                    : bPass ? last.value(QStringLiteral("summary")).toString()
                                            : tr("没有生效：%1").arg(last.value(QStringLiteral("reason")).toString());
            QLabel* pLast = valueLabel(QStringLiteral("%1 · %2").arg(strText, strWhen), m_pSide);  // 20261031 ZJH 结论与时刻拼成一行
            pLast->setObjectName(QStringLiteral("tplLastBacktest"));  // 20261031 ZJH 起对象名，便于按名找到回测结论行
            pLast->setProperty("level", (bPass && !bWorse) ? 1 : 2);  // 20261031 ZJH 通过且没变差标成功，否则标警告（主题按级别上色）
            pLay->addWidget(pLast);  // 20261031 ZJH 摆进右栏
        }

        // ---- 版本 ----
        pLay->addWidget(sectionLabel(tr("版本"), m_pSide));
        const QVector<TplVersionRow> rows = m_pCtl->versionRows();  // 20261031 ZJH 版本表（新到旧）
        if (rows.isEmpty()) pLay->addWidget(valueLabel(tr("还没有版本，训练通过后生成"), m_pSide));  // 20261031 ZJH 一个版本都没有：说训练通过后生成
        // 20261031 ZJH 每个版本一行：文字加「线上」标记或「撤回到这一版」按钮
        for (const TplVersionRow& r : rows) {
            auto* pRow = new QHBoxLayout();  // 20261031 ZJH 这一行的横排
            auto* pText = valueLabel(QStringLiteral("v%1 · %2 · %3").arg(r.nVersion).arg(r.strTime, r.strNote), m_pSide);  // 20261031 ZJH 「v号 · 时刻 · 说明」
            pText->setToolTip(r.strUser.isEmpty() ? r.strNote : tr("%1（%2）").arg(r.strNote, r.strUser));                   // 20261031 ZJH 悬停看说明与是谁训的
            pRow->addWidget(pText, 1);       // 20261031 ZJH 文字吃剩下的宽
            if (r.bOnline) {                 // 20261031 ZJH 线上这一版
                auto* pOnline = new QLabel(tr("线上"), m_pSide);  // 20261031 ZJH 只标「线上」
                pOnline->setProperty("level", 1);               // 20261031 ZJH 按成功级别上色
                pRow->addWidget(pOnline);                       // 20261031 ZJH 摆在行尾
            } else {  // 20261031 ZJH 不是线上那版：给撤回按钮
                auto* pBtn = new QPushButton(tr("撤回到这一版"), m_pSide);  // 20261031 ZJH 撤回按钮
                pBtn->setEnabled(!bBusy);                       // 20261031 ZJH 忙时灰
                const int nVersion = r.nVersion;                // 20261031 ZJH 按值拷出版本号给闭包用
                // 20261031 ZJH 点了就让控制器撤回到这一版
                connect(pBtn, &QPushButton::clicked, this, [this, nVersion] { m_pCtl->revertTo(nVersion); });
                pRow->addWidget(pBtn);  // 20261031 ZJH 摆在行尾
            }
            pLay->addLayout(pRow);      // 20261031 ZJH 这一行摆进右栏
            ++m_nVersionRows;           // 20261031 ZJH 版本行数加一（用例读）
        }
    } else if (pE->eKind == TrainKind::Counter) {  // 20261031 ZJH 训练集类条目
        // ---- 训练集：计数器按钮 + 存图 ----
        pLay->addWidget(sectionLabel(tr("训练集"), m_pSide));
        const TrainKeys keys = m_pCtl->currentKeys();  // 20261031 ZJH 选中条目的键集（计数器键在里面）
        const bool bSaving = m_pCtl->savingImage();   // 20261015 ZJH Q12c 评审 A-I1：存图还没落盘——计数器（「文件夹训练」）与再存一张都先灰掉
        // 20261031 ZJH 每个计数器键一颗按钮
        for (const QString& strKey : keys.lstCounters) {
            auto* pBtn = new QPushButton(m_pCtl->specLabel(strKey), m_pSide);  // 20261031 ZJH 按钮字取参数的中文名
            pBtn->setToolTip(m_pCtl->specOf(strKey).strTip);                   // 20261031 ZJH 悬停取规格里的说明
            pBtn->setEnabled(!bSaving);   // 20261015 ZJH 存图期间灰
            // 20261031 ZJH 点了让控制器给这个计数器加一
            connect(pBtn, &QPushButton::clicked, this, [this, strKey] { m_pCtl->counterAction(strKey); });
            pLay->addWidget(pBtn);        // 20261031 ZJH 摆进右栏
        }
        auto* pSave = new QPushButton(tr("当前图存进训练文件夹"), m_pSide);  // 20261031 ZJH 存图按钮
        pSave->setEnabled(!bSaving);   // 20261015 ZJH 存图期间灰
        // 20261031 ZJH 点了让控制器把当前图存进训练文件夹（在后台线程写）
        connect(pSave, &QPushButton::clicked, this, [this] { m_pCtl->saveImageToTrainFolder(); });
        pLay->addWidget(pSave);        // 20261031 ZJH 摆进右栏
    } else if (pE->eKind == TrainKind::Package) {  // 20261031 ZJH 深度学习交付包类条目
        pLay->addWidget(sectionLabel(tr("深度学习交付包"), m_pSide));  // 20261031 ZJH 小节标题
        pLay->addWidget(valueLabel(tr("外部训练；交付包目录在工作台属性里换"), m_pSide));  // 20261031 ZJH 只说明交付包在哪换，这里没有操作
    }
    pLay->addStretch(1);  // 20261031 ZJH 余下的高度给弹簧，内容靠上
    fnInstall();          // 20261011 ZJH Q2c 评审 F2：旧的推迟删（编辑器 / 按钮可能正在自己的信号里）；20261104 ZJH P3b：换进常驻容器
}

// 20261104 ZJH P3b：右栏网格第一列的参数名——定宽（同整页右栏参数面板的名字一列）、不折行、放不下从右边省略；悬停是全名（+ 规格说明）
QLabel* TemplatePage::nameLabel(const QString& strText, const QString& strKey, const QString& strTip) {
    auto* p = new QLabel(fontMetrics().elidedText(strText, Qt::ElideRight, m_nNameWidth), m_pSide);   // 20261104 ZJH 放不下省略（宽是定的，算一次就够）
    p->setObjectName(QStringLiteral("tplName:") + strKey);    // 20261104 ZJH 用例按名字找（键值行是 @ 开头的假键）
    p->setFixedWidth(m_nNameWidth);                           // 20261104 ZJH 定宽：值一列、「自动」一列对齐
    p->setToolTip(strTip.isEmpty() ? strText : strText + QLatin1Char('\n') + strTip);   // 20261104 ZJH 悬停：全名（+ 规格说明）
    p->setProperty("fullName", strText);                      // 20261104 ZJH 全名（sideText 与用例读）
    return p;                                                 // 20261104 ZJH 交回（调用方摆进网格）
}

// 20261031 ZJH 右栏「建模参数」的一行：名称 | 值或自动值 | 自动勾，bEditable 为真才给编辑器、改了进草稿
void TemplatePage::addModelRow(QGridLayout* pGrid, int nRow, const TplParamRow& row, bool bEditable, bool bBusy, QVector<QWidget*>* pvecAdded) {
    const QString strKey = row.strKey;   // 20261026 ZJH 这一行的键
    // 20261026 ZJH 名称：草稿里改过的带「*」（还没训练）（20261104 ZJH P3b：定宽不折行，悬停全名 + 规格说明）
    QLabel* pName = nameLabel(row.bDrafted ? row.spec.strLabel + QStringLiteral(" *") : row.spec.strLabel, strKey, row.spec.strTip);
    pGrid->addWidget(pName, nRow, 0);    // 20261031 ZJH 第一格：名称
    if (pvecAdded) pvecAdded->push_back(pName);   // 20261104 ZJH P3b：高级行的部件收下（开合一起露 / 藏）
    // 20261026 ZJH 依据与自动值放悬停（右栏窄，一行只摆三格）
    QString strTip = row.spec.strTip;
    if (row.bAutoCapable) {              // 20261031 ZJH 有自动档：悬停换成依据与自动值
        // 20261031 ZJH 还没读到自动值说重训后显示，读到了写出来
        strTip = row.strAutoValue.isEmpty() ? tr("自动：%1（重训后显示自动成了多少）").arg(row.strBasis)
                                            : tr("自动 = %1：%2").arg(row.strAutoValue, row.strBasis);
    }
    QWidget* pValue = nullptr;   // 20261026 ZJH 第二格
    if (row.bAutoCapable && row.bAuto) {  // 20261031 ZJH 勾着自动
        // 20261026 ZJH 自动着：写自动成了多少（没训练过说训练后显示）
        // 20261026 ZJH 评审 M7：旧模型的摘要没记这些值（重训后才有）
        pValue = valueLabel(row.strAutoValue.isEmpty() ? tr("自动（重训后显示）") : tr("自动 = %1").arg(row.strAutoValue), m_pSide);
    } else if (!bEditable) {  // 20261031 ZJH 不能进草稿
        pValue = valueLabel(row.varValue.toString(), m_pSide);   // 20261026 ZJH 不能改的键：只读
    } else if (row.spec.type == abi::ParamType::Enum) {          // 20261031 ZJH 枚举：下拉
        auto* pCombo = new QComboBox(m_pSide);                   // 20261031 ZJH 下拉编辑器
        // 20261031 ZJH 逐项加：显示文字没写就用值本身
        for (int i = 0; i < row.spec.lstEnumValue.size(); ++i) pCombo->addItem(row.spec.lstEnumText.value(i, row.spec.lstEnumValue.at(i).toString()), row.spec.lstEnumValue.at(i));
        pCombo->setCurrentIndex(std::max(0, pCombo->findData(row.varValue)));  // 20261031 ZJH 选中此刻的值，找不到选第一项
        // 20261031 ZJH 用户选了一项：值变了才进草稿
        connect(pCombo, qOverload<int>(&QComboBox::activated), this, [this, strKey, pCombo, row](int) {
            if (row.varValue == pCombo->currentData()) return;   // 20261026 ZJH 没变不进草稿
            m_pCtl->setDraftModelParam(strKey, pCombo->currentData());         // 20261031 ZJH 新值进草稿
        });
        pValue = pCombo;  // 20261031 ZJH 第二格用下拉
    } else if (row.spec.type == abi::ParamType::Bool) {                        // 20261031 ZJH 布尔：勾选框
        auto* pCheck = new QCheckBox(m_pSide);  // 20261031 ZJH 勾选框
        pCheck->setChecked(row.varValue.toBool());  // 20261031 ZJH 勾上此刻的值
        // 20261031 ZJH 勾选一变就进草稿
        connect(pCheck, &QCheckBox::toggled, this, [this, strKey](bool b) { m_pCtl->setDraftModelParam(strKey, b); });
        pValue = pCheck;                        // 20261031 ZJH 第二格用勾选框
    } else if (row.spec.type == abi::ParamType::Int) {  // 20261031 ZJH 整数：整数框
        auto* pSpin = new QSpinBox(m_pSide);    // 20261031 ZJH 整数框
        // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
        pSpin->setRange(row.spec.varMin.isValid() ? row.spec.varMin.toInt() : -1000000, row.spec.varMax.isValid() ? row.spec.varMax.toInt() : 1000000);
        pSpin->setValue(row.varValue.toInt());  // 20261031 ZJH 填上此刻的值
        if (!row.spec.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + row.spec.strSuffix);  // 20261031 ZJH 规格带单位就挂后缀
        // 20261031 ZJH 编辑完（回车或失焦）：值变了才进草稿
        connect(pSpin, &QSpinBox::editingFinished, this, [this, strKey, pSpin, row] {
            if (row.varValue.toInt() == pSpin->value()) return;   // 20261026 ZJH 没变不进草稿（失焦也会发）
            m_pCtl->setDraftModelParam(strKey, pSpin->value());   // 20261031 ZJH 新值进草稿
        });
        pValue = pSpin;  // 20261031 ZJH 第二格用整数框
    } else if (row.spec.type == abi::ParamType::Double) {         // 20261031 ZJH 小数：小数框
        auto* pSpin = new QDoubleSpinBox(m_pSide);  // 20261031 ZJH 小数框
        pSpin->setDecimals(std::max(0, row.spec.nDecimals));  // 20261031 ZJH 小数位数取规格（不小于 0）
        // 20261031 ZJH 范围取规格的上下界，没写按正负一百万
        pSpin->setRange(row.spec.varMin.isValid() ? row.spec.varMin.toDouble() : -1.0e6, row.spec.varMax.isValid() ? row.spec.varMax.toDouble() : 1.0e6);
        pSpin->setValue(row.varValue.toDouble());             // 20261031 ZJH 填上此刻的值
        if (!row.spec.strSuffix.isEmpty()) pSpin->setSuffix(QLatin1Char(' ') + row.spec.strSuffix);  // 20261031 ZJH 规格带单位就挂后缀
        // 20261031 ZJH 编辑完（回车或失焦）：值变了才进草稿
        connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this, strKey, pSpin, row] {
            if (std::abs(row.varValue.toDouble() - pSpin->value()) < 1e-12) return;   // 20261026 ZJH 没变不进草稿
            m_pCtl->setDraftModelParam(strKey, pSpin->value());                       // 20261031 ZJH 新值进草稿
        });
        pValue = pSpin;  // 20261031 ZJH 第二格用小数框
    } else {             // 20261031 ZJH 其余类型
        pValue = valueLabel(row.varValue.toString(), m_pSide);   // 20261026 ZJH 文字等：只读
    }
    pValue->setObjectName(QStringLiteral("tplModel_") + strKey);              // 20261031 ZJH 对象名带键（用例按名找）
    pValue->setToolTip(strTip);      // 20261031 ZJH 悬停说明
    pValue->setEnabled(!bBusy || qobject_cast<QLabel*>(pValue) != nullptr);   // 20261026 ZJH 忙时编辑器灰（标签照常）
    pGrid->addWidget(pValue, nRow, 1);  // 20261031 ZJH 第二格摆进网格
    if (pvecAdded) pvecAdded->push_back(pValue);   // 20261104 ZJH P3b：高级行的部件收下
    if (!row.bAutoCapable) return;   // 20261026 ZJH 没有自动档：没有勾
    // 20261026 ZJH 第三格：☑自动（手填时括号里给出自动值，灰字的那个数）
    auto* pAuto = new QCheckBox(row.bAuto || row.strAutoValue.isEmpty() ? tr("自动") : tr("自动（%1）").arg(row.strAutoValue), m_pSide);
    pAuto->setObjectName(QStringLiteral("tplAuto_") + strKey);  // 20261031 ZJH 对象名带键（用例按名找）
    pAuto->setChecked(row.bAuto);  // 20261031 ZJH 勾上此刻是不是自动
    pAuto->setToolTip(strTip);     // 20261031 ZJH 悬停说明
    pAuto->setEnabled(bEditable && !bBusy);                     // 20261031 ZJH 能进草稿且不忙才可点
    // 20261031 ZJH 勾选一变：值进草稿，右栏推到下一轮重建
    connect(pAuto, &QCheckBox::toggled, this, [this, row](bool bOn) {
        m_strSideSig.clear();   // 20261026 ZJH 评审 I1：不论草稿变没变都重建（勾的样子要按方案摆回去）
        m_pCtl->setDraftModelParam(row.strKey, autoToggleValue(row, bOn));   // 20261026 ZJH 勾上写 0、取消勾写读回值（进草稿）
        scheduleRefresh();      // 20261026 ZJH 草稿没变时控制器的 changed 也会来；没来也要重建
    });
    pGrid->addWidget(pAuto, nRow, 2);  // 20261031 ZJH 第三格摆进网格
    if (pvecAdded) pvecAdded->push_back(pAuto);   // 20261104 ZJH P3b：高级行的部件收下
}

// ---------------------------------------------------------------- 图与图上编辑

void TemplatePage::showImage() {
    if (!m_pCtl) return;              // 20261031 ZJH 没有控制器：不画
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    if (m_session.active()) return;   // 20261011 ZJH 会话铺着静态底图：画面归会话
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    // 20261031 ZJH 没选条目或还没取到图：画面清空
    if (!pE || !m_pCtl->image().IsInitialized()) {
        pView->clear();               // 20261031 ZJH 清掉画面
        m_pEffect->setEffect(TemplateEffect());   // 20261026 ZJH P2-t2：没图不画效果
        m_bRefContoursShown = false;              // 20261031 ZJH 没画参考轮廓
        return;                       // 20261031 ZJH 没东西可画
    }
    RecordView v = m_pCtl->lastEval().view;        // 20261031 ZJH 先拿线上版本在这张图上的评估结果
    if (!m_pCtl->lastEval().bRan || !v.pFrame) {   // 20261011 ZJH 没有评估结果（未训练 / 还在跑）：只画图
        v = RecordView();  // 20261031 ZJH 换成空的显示数据
        v.strStation = pE->strStation;             // 20261031 ZJH 记下工位名
        v.bHasFrame = true;                        // 20261031 ZJH 标明带图
        auto pFrame = std::make_shared<abi::Frame>();  // 20261031 ZJH 新建一帧来装这张图
        pFrame->hoImage = m_pCtl->image();             // 20261031 ZJH 帧里放控制器取到的那张图
        v.pFrame = pFrame;  // 20261031 ZJH 显示数据挂上这一帧
    }
    // 20261026 ZJH P2-t2（D-p）：这一帧没找到——线上模型的轮廓按参考位置画红（看得出该在哪、差多少）；找到时插件自己按分数着色画
    m_bRefContoursShown = false;
    // 20261031 ZJH 评估跑过、没找到、有显示包：补上参考轮廓
    if (m_pCtl->lastEval().bRan && !m_pCtl->lastEval().bFound && v.pDisplay) {
        const QVector<abi::OverlayItem> vecRef = m_pCtl->referenceContours();  // 20261031 ZJH 线上模型摆在参考位置的轮廓
        if (!vecRef.isEmpty()) {  // 20261031 ZJH 有轮廓才补
            auto pPack = std::make_shared<vision::DisplayPack>(*v.pDisplay);   // 20261026 ZJH 拷一份再补（评估结果那份不动）
            pPack->overlays += vecRef;  // 20261031 ZJH 参考轮廓追加到叠加项末尾
            v.pDisplay = pPack;         // 20261031 ZJH 显示数据换成补过的这份
            m_bRefContoursShown = true;  // 20261031 ZJH 记下画着参考轮廓（用例读）
        }
    }
    m_pStrip->showRecord(v, pE->strNode);            // 20261031 ZJH 预览条按这个节点画图与叠加
    m_pEffect->setEffect(m_pCtl->currentEffect());   // 20261026 ZJH P2-t2：效果条跟着这一轮
    // 20261011 ZJH 掩模（草稿的，否则线上的）半透明；Q2c-T10 负区域工具按着时换成负区域（两种颜色不同）
    const bool bClutterTool = m_pCtl->tool() == TplTool::Clutter;
    HalconCpp::HRegion hoOverlay;                    // 20261031 ZJH 要叠加的区域
    // 20261031 ZJH 负区域工具按着画负区域，否则画掩模，都没有就清掉
    if (bClutterTool ? m_pCtl->currentClutterRegion(&hoOverlay) : m_pCtl->currentMaskRegion(&hoOverlay)) {
        // 20261031 ZJH 半透明铺上，颜色按区域种类取
        pView->setEditRegion(hoOverlay, RegionEditSession::fillColor(bClutterTool ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask));
    } else {  // 20261031 ZJH 没有可画的区域
        pView->clearEditRegion();  // 20261031 ZJH 清掉半透明区域
    }
    const TemplateDraft& d = m_pCtl->draft();                      // 20261031 ZJH 草稿（原点在里面）
    pView->setPickMarker(d.bOrigin, d.dOriginRow, d.dOriginCol);   // 20261011 ZJH 草稿里的原点
}

// 20261031 ZJH 选中条目的模型框形状，没有控制器按 rect1
QString TemplatePage::roiShapeOf() const { return m_pCtl ? m_pCtl->currentRoiShape() : QStringLiteral("rect1"); }

// 20261031 ZJH 按当前工具进 / 出图上编辑：模型框挂手柄或拖框，掩模 / 负区域开会话，原点 / 擦边收起手柄
void TemplatePage::applyTool() {
    if (!m_pCtl) return;  // 20261031 ZJH 没有控制器：不动
    const TemplateEntry* pE = m_pCtl->current();  // 20261031 ZJH 选中的条目
    const bool bModel = pE && pE->eKind == TrainKind::Template;   // 20261102 ZJH 只有模板类能图上编辑
    // 20261021 ZJH Q16b-P3：取样开着但条目换了 / 工具换了 / 忙了 / 没图了：先收掉取样
    if (m_bTouch && (!touchable() || !pE || pE->key() != m_strTouchKey)) endTouch();
    // 20261031 ZJH 不能编辑、忙、没图或页面藏着：图上编辑全收起
    if (!bModel || m_pCtl->busy() || !m_pCtl->image().IsInitialized() || !isVisible()) {
        endRoiUi();  // 20261031 ZJH 收起模型框手柄
        endRegionSession();  // 20261031 ZJH 收掉区域会话（不提交）
        syncCenter();        // 20261031 ZJH 按钮跟上
        return;              // 20261031 ZJH 不进任何图上编辑
    }
    // 20261031 ZJH 按当前工具分派
    switch (m_pCtl->tool()) {
    case TplTool::Box: {       // 20261031 ZJH 模型框工具
        endRegionSession();    // 20261031 ZJH 区域会话收掉
        if (m_bTouch) break;   // 20261021 ZJH Q16b-P3：取样开着不挂手柄（视图的取样与 ROI 编辑互斥）
        HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
        if (m_strRoiKey == pE->key() && pView->roiEditing()) break;   // 20261011 ZJH 手柄已挂在这一条上：不重挂（会丢掉正在拖的状态）
        endRoiUi();            // 20261031 ZJH 收起旧的手柄 / 拖框
        const QVariantMap roi = m_pCtl->displayRoi();                 // 20261031 ZJH 该画的框：草稿里的，否则线上的
        // 20261102 ZJH P3-1（用户 11-01 现场走查第 6 条）：没训练过、草稿里也没拖过框——线上那个只是规格缺省值（左上角小红点），
        // 训练也不认它：同「还没有框」直接进拖框态，等同自动点了「重新框」
        if (roi.isEmpty() || m_pCtl->boxMissing()) {   // 20261031 ZJH 还没有框（20261102 ZJH 或只有缺省框）
            pView->beginRoiDraw(roiShapeOf());   // 20261011 ZJH 还没有框：直接拖一个
            m_strRoiKey = pE->key() + QStringLiteral("#draw");        // 20261031 ZJH 记成画框态（键带「#draw」后缀）
        } else {  // 20261031 ZJH 有框：挂手柄编辑
            pView->setRoiLiveReport(true);       // 20261011 ZJH 停住 / 松手即报（进草稿）
            pView->beginRoiEdit(roiShapeOf(), roi);                   // 20261031 ZJH 按形状挂手柄，初值是这个框
            m_strRoiKey = pE->key();             // 20261031 ZJH 记下手柄挂在这一条上
        }
        break;
    }
    case TplTool::Mask:        // 20261031 ZJH 掩模工具
    case TplTool::Clutter: {   // 20261011 ZJH Q2c-T10 两种区域会话：种类不同先收掉旧的
        endRoiUi();            // 20261031 ZJH 收起模型框手柄
        // 20261031 ZJH 按工具定会话种类
        const RegionEditSession::Kind eKind = m_pCtl->tool() == TplTool::Clutter ? RegionEditSession::Kind::Clutter : RegionEditSession::Kind::Mask;
        if (m_session.active() && m_session.kind() != eKind) endRegionSession();  // 20261031 ZJH 开着的会话种类不同：先收掉
        if (!m_session.active()) beginRegionSession(eKind);                       // 20261031 ZJH 没开着就开一个
        break;
    }
    case TplTool::Origin:  // 20261031 ZJH 原点工具
    case TplTool::Erase:   // 20261026 ZJH P2-t5：擦边同原点——单击（手柄收起视图才发 pixelClicked）
        endRoiUi();   // 20261011 ZJH 编辑手柄挂着时视图不发 pixelClicked
        endRegionSession();  // 20261031 ZJH 区域会话收掉
        break;
    }
    syncCenter();            // 20261031 ZJH 按钮与状态行跟上
}

// 20261031 ZJH 撤销时先问页面：点了「重新框」还没拖出来就退出画框态，交回真表示这一下归页面
bool TemplatePage::cancelRoiDrawForUndo() {
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    // 20261025 ZJH 没在画（手柄挂着时改动停住就进了草稿，那一步撤销栈里有）、或一个框都没有（没框时框工具本来就是画框态，
    // 退了也会马上重进——再按撤销永远落不到栈上）：不归这里
    // 20261102 ZJH P3-1：只有缺省框（没训练、草稿没框）同「一个框都没有」——框工具在它上面本来就是画框态，不归这里
    if (!pView->roiDrawing() || !m_pCtl || m_pCtl->displayRoi().isEmpty() || m_pCtl->boxMissing()) return false;
    pView->cancelRoiDraw();                   // 20261025 ZJH 还没拖出来：退出画框态（什么都没改）
    m_strRoiKey.clear();                      // 20261025 ZJH 手柄要重挂
    applyTool();                              // 20261025 ZJH 手柄按草稿 / 线上那份重挂
    return true;                              // 20261025 ZJH 这一下归页面了
}

// 20261031 ZJH 撤销时：撤掉区域会话里最近的一笔
bool TemplatePage::undoStroke() {
    if (!m_session.active()) return false;   // 20261025 ZJH 没有会话：不归这里
    const bool bUndone = m_session.undo();   // 20261025 ZJH 一笔都没有（只有载入的区域）：假
    refreshRegionOverlay();                  // 20261025 ZJH 累计区域重画
    if (bUndone) m_pStrip->setRegionInfo(tr("已画 %1 笔").arg(m_session.shapeCount()));   // 20261025 ZJH 编辑条上的笔数跟上
    return bUndone;                          // 20261025 ZJH 撤掉了一笔没有
}

// 20261031 ZJH 撤销时：收掉一笔都没画的区域会话
void TemplatePage::closeRegionSessionForUndo() {
    endRegionSession();   // 20261025 ZJH 一笔没画：收掉不提交（没有可丢的）
}

// 20261031 ZJH 撤 / 重做之后：手柄、会话、叠加按新状态重来
void TemplatePage::reapplyToolAfterUndo() {
    m_strRoiKey.clear();   // 20261025 ZJH 手柄按此刻的草稿 / 线上那份重挂
    applyTool();           // 20261025 ZJH 按工具重进图上编辑（掩模工具：重开会话，载入的是撤之后的掩模）
    showImage();           // 20261025 ZJH 掩模 / 负区域叠加与原点标记重画（会话开着它自己不画）
}

// 20261031 ZJH 收起模型框手柄与拖框（区域会话里挂着的笔不动）
void TemplatePage::endRoiUi() {
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    if (pView->roiDrawing()) pView->cancelRoiDraw();  // 20261031 ZJH 正在拖新框：取消
    if (pView->roiEditing() && !m_session.active()) pView->endRoiEdit(false);  // 20261031 ZJH 挂着模型框手柄（不是会话的笔）：收起不提交
    pView->setRoiLiveReport(false);                   // 20261031 ZJH 关掉停住即报
    m_strRoiKey.clear();  // 20261031 ZJH 手柄不再挂在任何条目上
}

// 20261031 ZJH 进区域会话：载入现有的掩模 / 负区域，底图固定成当前图，编辑条换成编辑态
void TemplatePage::beginRegionSession(RegionEditSession::Kind eKind) {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;    // 20261031 ZJH 选中的条目（没有控制器时为空）
    if (!pE || !m_pCtl->image().IsInitialized()) return;               // 20261031 ZJH 没选中或没图：不开
    HalconCpp::HRegion hoInit;  // 20261031 ZJH 会话的初始区域
    const bool bClutter = eKind == RegionEditSession::Kind::Clutter;   // 20261011 ZJH Q2c-T10 负区域
    const bool bHasInit = bClutter ? m_pCtl->currentClutterRegion(&hoInit) : m_pCtl->currentMaskRegion(&hoInit);  // 20261031 ZJH 载入该画的那份（草稿的，否则线上的）
    m_session.begin(eKind, pE->strStation, pE->strNode, hoInit, bHasInit);  // 20261031 ZJH 开会话，记下工位、节点与初始区域
    m_eNextStroke = RegionEditSession::StrokeMode::Add;                     // 20261031 ZJH 下一笔缺省是加入
    HalconView* pView = m_pStrip->view();      // 20261031 ZJH 本页的大图视图
    pView->pushStaticImage(m_pCtl->image());   // 20261011 ZJH 会话期间底图固定成这一张
    m_bStaticPushed = true;                    // 20261031 ZJH 记下铺了静态底图（收会话时弹掉）
    // 20261031 ZJH 预览条的区域编辑条换成编辑态，标题按种类
    m_pStrip->setRegionBarMode(PreviewStrip::RegionBarMode::Edit, bClutter ? tr("负区域编辑") : tr("掩模编辑"));
    // 20261031 ZJH 编辑条说明：有载入的说可接着改，没有的说怎么画
    m_pStrip->setRegionInfo(bHasInit ? (bClutter ? tr("已载入现在的负区域，可继续加 / 擦；画完点「完成」") : tr("已载入现在的掩模，可继续加 / 擦；画完点「完成」"))
                                     : tr("选形状 → 新图形 → 拖好 → 加入；画完点「完成」"));
    refreshRegionOverlay();  // 20261031 ZJH 画出初始的累计区域
}

// 20261031 ZJH 出区域会话（不提交）：丢掉没加入的笔、编辑条藏起、弹掉静态底图、回到页面显示
void TemplatePage::endRegionSession() {
    if (!m_session.active()) return;  // 20261031 ZJH 没开着：不动
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    if (pView->roiEditing()) pView->endRoiEdit(false);  // 20261031 ZJH 有没加入的一笔：丢掉
    m_session.end();                       // 20261031 ZJH 结束会话
    m_pStrip->setRegionBarMode(PreviewStrip::RegionBarMode::Hidden, QString());  // 20261031 ZJH 编辑条藏起
    pView->clearEditRegion();              // 20261031 ZJH 清掉会话的累计区域叠加
    if (m_bStaticPushed) {                 // 20261031 ZJH 铺过静态底图才弹
        pView->popStaticImage();           // 20261031 ZJH 弹掉会话铺的底图
        m_bStaticPushed = false;           // 20261031 ZJH 记下已弹
    }
    showImage();   // 20261011 ZJH 回到页面的显示（草稿掩模、原点）
}

// 20261031 ZJH 把会话的累计区域重画到图上
void TemplatePage::refreshRegionOverlay() {
    HalconCpp::HRegion hoAcc;  // 20261031 ZJH 累计区域
    QString strErr;            // 20261031 ZJH 运算失败的原因
    if (!m_session.tryAccumulated(&hoAcc, &strErr)) {  // 20261031 ZJH 按顺序折叠各笔，失败时
        m_pHint->setText(tr("区域运算失败，画面没有更新：%1").arg(strErr));  // 20261031 ZJH 提示里说原因
        return;                // 20261031 ZJH 画面保持原样
    }
    m_pStrip->view()->setEditRegion(hoAcc, RegionEditSession::fillColor(m_session.kind()));   // 20261011 ZJH 掩模黄、负区域红
}

// 20261031 ZJH 「新图形」：按选的形状在图中心摆一个候选图形，挂手柄给人调
void TemplatePage::onRegionNewShape() {
    if (!m_session.active() || !m_pCtl) return;          // 20261031 ZJH 没开会话或没控制器：不动
    HalconView* pView = m_pStrip->view();                // 20261031 ZJH 本页的大图视图
    if (pView->roiEditing()) pView->endRoiEdit(false);   // 20261011 ZJH 上一笔没加入就丢掉
    m_strSessionShape = m_pStrip->regionShape();         // 20261031 ZJH 编辑条上选的形状
    double dH = 100.0, dW = 100.0;                       // 20261031 ZJH 图高图宽，读不到时按 100×100
    try {  // 20261031 ZJH 读图幅可能抛异常
        dH = static_cast<double>(m_pCtl->image().Height().L());  // 20261031 ZJH 图高
        dW = static_cast<double>(m_pCtl->image().Width().L());   // 20261031 ZJH 图宽
    } catch (HalconCpp::HException&) {  // 20261031 ZJH 读图幅失败：保留缺省值
        // 20261011 ZJH 读不到图幅：按 100×100 摆候选图形
    }
    const double dCr = dH / 2.0, dCc = dW / 2.0, dR = std::min(dH, dW) / 8.0;   // 20261011 ZJH 图中心一块
    QVariantMap init;  // 20261031 ZJH 候选图形的初值
    // 20261031 ZJH 矩形：以图中心为心、边长为短边四分之一的方框
    if (m_strSessionShape == QStringLiteral("rect1")) init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};
    else if (m_strSessionShape == QStringLiteral("rect2")) init = {{"row", dCr}, {"col", dCc}, {"phi", 0.0}, {"len1", dR}, {"len2", dR / 2.0}};  // 20261031 ZJH 旋转矩形：中心、角 0、半长与半宽
    else if (m_strSessionShape == QStringLiteral("circle")) init = {{"row", dCr}, {"col", dCc}, {"radius", dR}};  // 20261031 ZJH 圆：中心与半径
    else if (m_strSessionShape == QStringLiteral("freehand")) init = {{QStringLiteral("brush"), m_pStrip->regionBrushSize()}};                   // 20261031 ZJH 画笔：只给笔宽
    else if (m_strSessionShape == QStringLiteral("fullimage")) init = {};                   // 20261031 ZJH 全图：不要初值
    else init = {{"r1", dCr - dR}, {"c1", dCc - dR}, {"r2", dCr + dR}, {"c2", dCc + dR}};   // 20261011 ZJH 多边形等：先给个矩形候选
    pView->beginRoiEdit(m_strSessionShape, init);  // 20261031 ZJH 按形状挂手柄，等人调好再点「加入 / 擦除」
}

// 20261031 ZJH 「加入 / 擦除」：画笔只换笔模式，其余形状把挂着的这一笔按模式折进会话
void TemplatePage::onRegionStroke(RegionEditSession::StrokeMode eMode) {
    if (!m_session.active()) return;  // 20261031 ZJH 没开会话：不动
    HalconView* pView = m_pStrip->view();                    // 20261031 ZJH 本页的大图视图
    if (m_strSessionShape == QStringLiteral("freehand")) {   // 20261011 ZJH 画笔：只换笔模式（刷完就落下）
        m_eNextStroke = eMode;        // 20261031 ZJH 记下画笔的模式
        // 20261031 ZJH 编辑条上说此刻是擦还是加
        m_pStrip->setRegionInfo(eMode == RegionEditSession::StrokeMode::Erase ? tr("画笔：擦除") : tr("画笔：加入"));
        return;                       // 20261031 ZJH 画笔不用提交
    }
    if (!pView->roiEditing()) {       // 20261031 ZJH 还没挂图形
        m_pStrip->setRegionInfo(tr("先点「新图形」在图上画一笔"));  // 20261031 ZJH 提示先画一笔
        return;                       // 20261031 ZJH 没东西可加
    }
    const int nBefore = m_session.shapeCount();        // 20261031 ZJH 加之前的笔数（判这一笔进没进去）
    m_eNextStroke = eMode;     // 20261031 ZJH 这一笔按点的模式折
    pView->endRoiEdit(true);   // 20261011 ZJH → roiEdited → onRoiEdited 把这一笔折进去
    if (m_session.shapeCount() == nBefore) {                  // 20261031 ZJH 笔数没变：这一笔没进去
        m_eNextStroke = RegionEditSession::StrokeMode::Add;   // 20261011 ZJH 没进去：模式掰回来，别挂到下一笔上
        m_pStrip->setRegionInfo(tr("这一笔没能加进去"));              // 20261031 ZJH 编辑条上说没加进去
    }
}

// 20261031 ZJH 视图交回一笔图形：换成区域、按模式折进会话、画笔接着刷
void TemplatePage::onRoiEdited(const QVariantMap& roi) {
    if (!m_session.active()) return;   // 20261011 ZJH 模型框走 roiLiveChanged / roiDrawn，这里只收掩模 / 负区域的笔
    HalconCpp::HRegion hoShape;        // 20261031 ZJH 这一笔的区域
    QString strErr;                    // 20261031 ZJH 换算失败的原因
    if (!RegionEditSession::shapeToRegion(m_strSessionShape, roi, &hoShape, &strErr)) {  // 20261031 ZJH 图形换成区域失败时
        m_pStrip->setRegionInfo(tr("图形无效：%1").arg(strErr));  // 20261031 ZJH 编辑条上说原因
        return;                        // 20261031 ZJH 这一笔不要
    }
    const RegionEditSession::StrokeMode eMode = m_eNextStroke;  // 20261031 ZJH 取出这一笔的模式
    if (m_strSessionShape != QStringLiteral("freehand")) m_eNextStroke = RegionEditSession::StrokeMode::Add;   // 20261011 ZJH 一笔一用（画笔除外）
    m_session.addStroke(hoShape, eMode);                        // 20261031 ZJH 这一笔折进会话
    refreshRegionOverlay();  // 20261031 ZJH 累计区域重画
    if (m_strSessionShape == QStringLiteral("freehand")) {      // 20261031 ZJH 画笔
        m_pStrip->view()->beginRoiEdit(m_strSessionShape, {{QStringLiteral("brush"), m_pStrip->regionBrushSize()}});   // 20261011 ZJH 接着刷下一笔
    }
    m_pStrip->setRegionInfo(tr("已画 %1 笔").arg(m_session.shapeCount()));  // 20261031 ZJH 编辑条上的笔数跟上
}

// 20261031 ZJH 「完成」：累计区域交控制器进草稿，工具回到模型框，收会话
void TemplatePage::onRegionFinish() {
    if (!m_session.active() || !m_pCtl) return;          // 20261031 ZJH 没开会话或没控制器：不动
    HalconView* pView = m_pStrip->view();                // 20261031 ZJH 本页的大图视图
    if (pView->roiEditing()) pView->endRoiEdit(false);   // 20261011 ZJH 没加入的那一笔丢掉
    HalconCpp::HRegion hoAcc;  // 20261031 ZJH 累计区域
    QString strErr;            // 20261031 ZJH 运算失败的原因
    if (!m_session.tryAccumulated(&hoAcc, &strErr)) {    // 20261031 ZJH 折叠失败时
        m_pHint->setText(tr("区域运算失败：%1").arg(strErr));   // 20261031 ZJH 提示里说原因（会话留着）
        return;                // 20261031 ZJH 不提交
    }
    // 20261011 ZJH 进草稿（空区域 = 清空）；Q2c-T10 负区域进负区域的草稿
    if (m_session.kind() == RegionEditSession::Kind::Clutter) {
        m_pCtl->onClutterFinished(hoAcc);  // 20261031 ZJH 负区域进草稿
    } else {  // 20261031 ZJH 掩模会话
        m_pCtl->onMaskFinished(hoAcc);     // 20261031 ZJH 掩模进草稿
    }
    m_pCtl->setTool(TplTool::Box);         // 20261031 ZJH 工具切回模型框
    endRegionSession();                    // 20261031 ZJH 收会话（已提交过）
    applyTool();  // 20261031 ZJH 按模型框工具挂手柄
}

// ---------------------------------------------------------------- 20261011 ZJH Q3-T6 现场改模板

void TemplatePage::setProductionMode(bool bOn, const QString& strStation) {
    if (!m_pCtl) return;   // 20261031 ZJH 没有控制器：什么都不做
    if (bOn) {   // 20261103 ZJH U4：现场改模板是自己那一套样子——就地 / 返回先撤掉
        setEmbedded(false);
        setBackButton(QString());
    }
    endRoiUi();            // 20261011 ZJH 图上编辑收起（换了清单 / 来源）
    endRegionSession();    // 20261031 ZJH 掩模 / 负区域会话也收掉（不提交）
    m_bProduction = bOn;   // 20261031 ZJH 记下进出精简态
    m_strProdStation = bOn ? strStation : QString();  // 20261031 ZJH 精简态记下工位，退出时清空
    m_pCtl->setGateWorse(bOn);   // 20261026 ZJH P2-t3（裁定 P2t-5）：生产态现场改模板留着回测门（变差不生效）
    m_pCtl->setLiveRetrain(!bOn);  // 20261026 ZJH P2-t4：生产态不自动重训（留「用当前帧重训」）
    m_pCtl->setCurrentFrameOnly(bOn);              // 20261011 ZJH 图像固定当前帧（选中时拷一份，之后不随新帧变）
    m_pCtl->setStationFilter(m_strProdStation);    // 20261011 ZJH 清单只露这个工位（关掉 = 全部）
    if (bOn) {                     // 20261031 ZJH 进精简态时
        m_pCtl->setTool(TplTool::Box);   // 20261011 ZJH 工具只留模型框
        if (!m_pCtl->current() && !m_pCtl->entries().vecEntries.isEmpty()) m_pCtl->select(m_pCtl->entries().vecEntries.first().key());  // 20261031 ZJH 没选中就选清单第一条（清单已滤成这个工位）
    }
    // 20261011 ZJH 精简态藏起：掩模 / 负区域 / 原点（回调机页改）、增删模板
    for (QWidget* w : {static_cast<QWidget*>(m_pBtnMask), static_cast<QWidget*>(m_pBtnClutter), static_cast<QWidget*>(m_pBtnOrigin),
                       static_cast<QWidget*>(m_pBtnErase), static_cast<QWidget*>(m_pBtnAdd), static_cast<QWidget*>(m_pBtnRemove)}) {
        w->setVisible(!bOn);  // 20261031 ZJH 进精简态藏起，退出时露回来
    }
    m_pProdTitle->setChipText(bOn ? tr("现场改模板 · %1").arg(strStation) : QString());  // 20261031 ZJH 页顶标题写上工位名，退出时清空
    m_pProdTitle->setVisible(bOn);  // 20261031 ZJH 标题只在精简态露
    m_pBtnCollapse->setVisible(bOn);  // 20261031 ZJH 「收起」只在精简态露
    // 20261031 ZJH 训练按钮的悬停说明按两态换（精简态说明下一件起用；20261102 ZJH 第 1 刀 P1d：调机态那句改成变差也照用）
    m_pBtnTrain->setToolTip(bOn ? tr("用当前帧重训：自动拿最近的生产图回测，通过才生效（下一件起用）；不过线上照旧并说原因")
                                : tr("用当前这张图训练：自动拿最近的生产图回测、留一个版本；比之前差也照样换上并标红（训练图上都找不到才不换），后悔用「撤回」或 Ctrl+Z"));
    m_strListSig.clear();   // 20261011 ZJH 清单重建（过滤变了）
    m_strRoiKey.clear();    // 20261031 ZJH 手柄按新清单的选中重挂
    applyTool();            // 20261031 ZJH 按当前工具重进图上编辑
    showImage();            // 20261031 ZJH 图与叠加按新的选中重画
    syncCenter();           // 20261031 ZJH 按钮与状态行跟上
    scheduleRefresh();      // 20261031 ZJH 清单与右栏推到下一轮重建
}

// ---------------------------------------------------------------- 20261103 ZJH U4 工作台上就地做

void TemplatePage::setEmbedded(bool bOn) {
    if (m_bEmbedded == bOn) {   // 20261103 ZJH 没变：只把页顶那一行对齐
        syncEmbedRow();
        return;
    }
    m_bEmbedded = bOn;          // 20261103 ZJH 记下
    if (!bOn) setSideHandedOut(false);   // 20261104 ZJH P3b：不就地了——右栏若还在整页右栏，收回来（整页 / 现场改模板要自己的右栏）
    applyDrawCardChrome();      // 20261104 ZJH P3b：「画模板」卡的标题与描边跟着（就地露、整页照旧）
    m_pLeft->setVisible(!bOn);  // 20261103 ZJH 左栏清单：就地做时藏（工具流程就在左边，选哪个工具就做哪个的模板）
    if (bOn) {   // 20261103 ZJH 增删模板挪到页顶「工具面板」前面（左栏藏了它们得有地方）
        const int nAt = m_pEmbedRowLay->indexOf(m_pBtnWorkspace);   // 20261103 ZJH 插在它前面
        m_pEmbedRowLay->insertWidget(nAt, m_pBtnRemove);
        m_pEmbedRowLay->insertWidget(nAt, m_pBtnAdd);
    } else {     // 20261103 ZJH 挪回左栏那一行
        m_pTplRowLay->addWidget(m_pBtnAdd);
        m_pTplRowLay->addWidget(m_pBtnRemove);
    }
    m_pBtnWorkspace->setVisible(bOn);              // 20261103 ZJH 「工具面板」只在就地做时露
    if (m_pCtl) m_pCtl->setPreferSetupImage(bOn);  // 20261103 ZJH 就地做先看工位的调机图（同卡尺那些工具看的那一张）
    m_strEmbedSig.clear();                         // 20261103 ZJH 页顶下拉重灌
    syncEmbedRow();
}

void TemplatePage::setBackButton(const QString& strText) {
    m_pBtnBack->setText(strText);              // 20261103 ZJH 字由宿主给（「返回向导」「返回工作台」）
    m_pBtnBack->setVisible(!strText.isEmpty());   // 20261103 ZJH 空 = 不露
    syncEmbedRow();                            // 20261103 ZJH 那一行露不露跟上
}

bool TemplatePage::listShown() const { return m_pLeft && !m_pLeft->isHidden(); }   // 20261103 ZJH 用例读：显式藏没藏

void TemplatePage::syncEmbedRow() {
    if (!m_pEmbedRow) return;   // 20261103 ZJH 构造期还没建好
    const bool bBack = !m_pBtnBack->text().isEmpty();       // 20261103 ZJH 宿主给了返回
    m_pEmbedRow->setVisible(m_bEmbedded || bBack);          // 20261103 ZJH 就地做或有返回才露这一行
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261103 ZJH 选中的条目
    m_pEmbedTitle->setChipText(pE ? tr("模板 · %1").arg(pE->strNode) : tr("模板"));   // 20261103 ZJH 做的是哪个工具的模板
    QStringList lstKeys, lstLabels;   // 20261103 ZJH 这个工具的几份模板
    if (pE && m_pCtl) {
        for (const TemplateEntry& e : m_pCtl->entries().vecEntries) {   // 20261103 ZJH 同工位同节点的都算
            if (e.strStation != pE->strStation || e.strNode != pE->strNode) continue;
            lstKeys << e.key();
            lstLabels << (e.strTemplate.isEmpty() ? e.strLabel : e.strTemplate);
        }
    }
    const bool bMulti = m_bEmbedded && lstKeys.size() >= 2;   // 20261103 ZJH 两份以上才要选
    const QString strSig = lstKeys.join(QLatin1Char('|')) + QLatin1Char('#') + lstLabels.join(QLatin1Char('|'));   // 20261103 ZJH 名单签名
    if (strSig != m_strEmbedSig) {   // 20261103 ZJH 名单变了才重灌（正点着的下拉不被清掉）
        m_strEmbedSig = strSig;
        const QSignalBlocker blk(m_pEntryCombo);   // 20261103 ZJH 程序化灌不回发
        m_pEntryCombo->clear();
        for (int i = 0; i < lstKeys.size(); ++i) m_pEntryCombo->addItem(lstLabels.at(i), lstKeys.at(i));
    }
    if (pE) {   // 20261103 ZJH 下拉指着选中的那一份
        const QSignalBlocker blk(m_pEntryCombo);
        m_pEntryCombo->setCurrentIndex(static_cast<int>(lstKeys.indexOf(pE->key())));
    }
    m_pEntryCombo->setVisible(bMulti);
}

// 20261031 ZJH 用例读：这颗工具按钮有没有被显式藏起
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
    // 20261102 ZJH 有控制器、不忙、有图、页面露着
    if (!m_pCtl || m_pCtl->busy() || !m_pCtl->image().IsInitialized() || !isVisible()) return false;
    const TemplateEntry* pE = m_pCtl->current();   // 20261021 ZJH 选中的条目
    if (!pE || pE->eKind != TrainKind::Template || m_pCtl->tool() != TplTool::Box) return false;   // 20261021 ZJH 模板类条目、工具是模型框
    // 20261102 ZJH 三个匹配；框是 rect1 的 modelRoi
    if (!vision::touch::touchTraits(vision::touch::touchToolOf(pE->strToolType)).bModelBox) return false;
    return m_pCtl->currentKeys().strRoiKey == QStringLiteral("modelRoi") && roiShapeOf() == QStringLiteral("rect1");  // 20261031 ZJH 键是「modelRoi」且框形状是 rect1 才可取样
}

// 20261031 ZJH 开取样：先核能不能取，收掉图上编辑，再让视图进取样态
void TemplatePage::startTouch() {
    if (m_bTouch) return;   // 20261021 ZJH 已经开着
    if (!touchable()) {     // 20261021 ZJH 按钮本来灰着（兜底：用例 / 状态刚变）
        syncCenter();       // 20261031 ZJH 按钮状态摆回去
        m_pHint->setText(tr("这一条现在不能取样：选一条匹配模板、工具选「模型框」，有图且不在训练"));  // 20261031 ZJH 提示里说清为什么不能取样
        return;             // 20261031 ZJH 不开
    }
    endRegionSession();                      // 20261031 ZJH 掩模 / 负区域会话收掉（不提交）
    endRoiUi();   // 20261021 ZJH 收起模型框手柄 / 拖框：视图的取样与 ROI 编辑互斥
    if (!m_pStrip->view()->beginTouch()) {   // 20261021 ZJH 视图还被别的图上编辑占着（兜底）
        applyTool();   // 20261021 ZJH Q16b 评审 A-9：上面已收了手柄，开不成要挂回去
        m_pHint->setText(tr("图上正在编辑：先完成或取消再取样"));  // 20261031 ZJH 提示里说原因
        return;        // 20261031 ZJH 没开成
    }
    m_bTouch = true;   // 20261031 ZJH 记下取样已开
    m_strTouchKey = m_pCtl->current()->key();          // 20261021 ZJH 记下条目：换了就收
    m_touchLast = vision::touch::TouchProposal();       // 20261021 ZJH 新的一次
    m_pTouchEsc->setEnabled(true);                      // 20261021 ZJH Esc 退出
    // 20261031 ZJH 提示怎么用：停住看建议、单击当模型框
    m_pHint->setText(tr("把鼠标停在件上看模型框建议（浅蓝；红 = 不理想），单击当模型框，再点「训练」；Ctrl 单击同单击；Esc 或再点「取样」退出"));
    syncCenter();   // 20261021 ZJH 按钮按下
}

// 20261031 ZJH 页面藏起时：离页收掉取样，再交基类
void TemplatePage::hideEvent(QHideEvent* pEvent) {
    endTouch();                   // 20261021 ZJH Q16b 评审 A-9 / B-6：离页收取样（回来是普通的模型框工具）
    QWidget::hideEvent(pEvent);   // 20261021 ZJH 照常
}

// 20261031 ZJH 退取样：清状态、视图退取样态、按钮弹起
void TemplatePage::endTouch() {
    if (!m_bTouch) {   // 20261021 ZJH 没开着：只把按钮摆正
        if (m_pBtnTouch) {  // 20261031 ZJH 按钮已经建好才摆
            const QSignalBlocker block(m_pBtnTouch);  // 20261031 ZJH 屏蔽信号：程序化弹起不当成用户点
            m_pBtnTouch->setChecked(false);           // 20261031 ZJH 按钮弹起
        }
        return;         // 20261031 ZJH 本来就没开：摆好按钮就够了
    }
    m_bTouch = false;   // 20261021 ZJH 先清状态：下面的调用可能绕回本类
    m_strTouchKey.clear();  // 20261031 ZJH 条目键清掉
    m_touchLast = vision::touch::TouchProposal();      // 20261031 ZJH 上次悬停的建议作废
    if (m_pTouchEsc) m_pTouchEsc->setEnabled(false);   // 20261021 ZJH Esc 还给别处
    m_pStrip->view()->endTouch();                       // 20261021 ZJH 视图退取样：预览清掉、光标复原
    const QSignalBlocker block(m_pBtnTouch);            // 20261031 ZJH 屏蔽信号：程序化弹起不回发
    m_pBtnTouch->setChecked(false);                     // 20261031 ZJH 按钮弹起
}

// 20261031 ZJH 按光标位置在选中条目的图上算模型框建议，参数 = 线上建模键叠查找期键
vision::touch::TouchProposal TemplatePage::touchProposeAt(double dRow, double dCol) const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;  // 20261031 ZJH 选中的条目（没有控制器时为空）
    if (!pE) return vision::touch::TouchProposal();   // 20261021 ZJH 没选条目（调用方已核过，兜底）
    // 20261021 ZJH 工具当前参数：线上建模键（对比度……）叠查找期键
    QVariantMap mapCur = m_pCtl->onlineModel();
    const QVariantMap mapLive = m_pCtl->liveParams();  // 20261031 ZJH 查找期键的当前值
    for (auto it = mapLive.cbegin(); it != mapLive.cend(); ++it) mapCur.insert(it.key(), it.value());  // 20261031 ZJH 逐个叠到建模键上（同名以查找期为准）
    // 20261021 ZJH 拾取半径与窗口半宽按缩放换成图像像素（与编辑器共用取样模块的同一份换算）
    const HalconView* pView = m_pStrip->view();
    // 20261031 ZJH 视图缩放除以设备像素比（不足 1 按 1）再交给取样模块换算选项
    const vision::touch::TouchOptions opt = vision::touch::touchOptionsAtZoom(mapCur, pView->currentZoom() / std::max(1.0, pView->devicePixelRatioF()));
    // 20261031 ZJH 交回取样模块在光标处给的建议（工具种类按条目的工具类型认）
    return vision::touch::touchPropose(m_pCtl->image(), vision::touch::touchToolOf(pE->strToolType), dRow, dCol, opt);
}

// 20261031 ZJH 视图停手时：算光标处的建议、画预览、提示里说结论
void TemplatePage::onTouchHover(double dRow, double dCol) {
    if (!m_bTouch) return;   // 20261021 ZJH 不是本页开的取样
    HalconView* pView = m_pStrip->view();  // 20261031 ZJH 本页的大图视图
    // 20261021 ZJH 视图被别的会话收了取样、条目换了、忙了：跟着收
    if (!pView->touchActive() || !touchable() || m_pCtl->current()->key() != m_strTouchKey) {
        endTouch();                        // 20261031 ZJH 收掉取样
        applyTool();                       // 20261031 ZJH 手柄按当前工具挂回去
        return;           // 20261031 ZJH 这次悬停不再算
    }
    m_dTouchRow = dRow;   // 20261021 ZJH 单击落在这里就用这次的建议
    m_dTouchCol = dCol;   // 20261031 ZJH 悬停处的列，单击时据此判是不是落在同一处
    vision::touch::TouchProposal p = touchProposeAt(dRow, dCol);  // 20261031 ZJH 按光标处算建议
    if (!p.bOk) {   // 20261021 ZJH 光标下没有完整的件 / 太小……：预览清掉、说原因
        m_touchLast = vision::touch::TouchProposal();             // 20261031 ZJH 记下的建议作废（单击不能用它）
        pView->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 预览清掉
        m_pHint->setText(p.strWhy);  // 20261031 ZJH 提示里说为什么不行
        return;                      // 20261031 ZJH 这次不记
    }
    // 20261021 ZJH 不理想（边太少 / 纹理太弱）画红、照样能用（MERLIC 用颜色表示适用度）
    pView->setTouchPreview(p.vecPreview, p.bPoor ? HalconView::TouchShade::Conflict : HalconView::TouchShade::Hover);
    // 20261031 ZJH 提示里写建议的概况，不理想时说明照样能用
    m_pHint->setText(p.bPoor ? tr("%1——照样能当模型框（单击）").arg(p.strSummary) : tr("%1——单击当模型框，再点「训练」").arg(p.strSummary));
    m_touchLast = std::move(p);   // 20261021 ZJH 记下：单击就用它
}

// 20261031 ZJH 视图单击时：建议进草稿当模型框、退取样、挂手柄
void TemplatePage::onTouchClicked(double dRow, double dCol, bool bCtrl) {
    if (!m_bTouch) return;   // 20261021 ZJH 不是本页开的取样
    if (!m_pStrip->view()->touchActive() || !touchable() || m_pCtl->current()->key() != m_strTouchKey) {   // 20261021 ZJH 同悬停：先对齐
        endTouch();          // 20261031 ZJH 收掉取样
        applyTool();         // 20261031 ZJH 手柄按当前工具挂回去
        return;              // 20261031 ZJH 这次单击不写
    }
    // 20261021 ZJH 单击落在最近一次悬停处：用那次的建议（预览里看到的就是写进去的）；否则当场算
    vision::touch::TouchProposal p = m_touchLast;
    if (!p.bOk || std::hypot(dRow - m_dTouchRow, dCol - m_dTouchCol) > 1.0) p = touchProposeAt(dRow, dCol);  // 20261031 ZJH 没有可用建议或离悬停处超过 1 像素：当场重算
    if (!p.bOk) {   // 20261021 ZJH 这里没有能用的框：不写，说原因（取样留着）
        m_pStrip->view()->setTouchPreview({}, HalconView::TouchShade::None);  // 20261031 ZJH 预览清掉
        m_pHint->setText(p.strWhy);                 // 20261031 ZJH 提示里说原因
        m_pStrip->setFocus(Qt::OtherFocusReason);   // 20261021 ZJH Q16b 评审 B-11：单击可能把焦点交给了原生 HALCON 子窗口，拉回来 Esc 才管用
        return;                  // 20261031 ZJH 不写，取样留着
    }
    const QString strSummary = p.strSummary;   // 20261021 ZJH 收尾会清建议：一句话先拷出来
    m_pCtl->onRoiDrawn(p.roi);   // 20261021 ZJH 与手拖一个框同一条路：进草稿「已改未训练」
    endTouch();                  // 20261021 ZJH 退取样
    m_strRoiKey.clear();         // 20261031 ZJH 手柄按新的草稿框重挂
    applyTool();                 // 20261021 ZJH 新框带手柄挂出来（可再微调）
    // 20261031 ZJH 提示已框好，按有没有按 Ctrl 换说法
    m_pHint->setText(bCtrl ? tr("已框模型：%1——点「训练」生效（本页一次框一个模型，Ctrl 单击同单击）").arg(strSummary)
                           : tr("已框模型：%1——点「训练」生效").arg(strSummary));
}

// ---------------------------------------------------------------- 20261104 ZJH P3b 右栏交给整页右栏、「画模板」卡

// 20261104 ZJH P3b：右栏交给宿主 / 收回。交出去：从滚动区取出（父清空）、滚动区藏起，宿主随后 addWidget 换父、show；
// 收回：放回滚动区（换父回来，宿主布局里那一项随换父自动摘掉）、滚动区露出。只动父子关系与露藏，内容一概不碰
void TemplatePage::setSideHandedOut(bool bOut) {
    if (bOut == m_bSideOut || !m_pSideHost) return;   // 20261104 ZJH 没变 / 容器已没了：不动（反复摆不抖）
    m_bSideOut = bOut;                                // 20261104 ZJH 记下此刻在哪
    QLayout* pHostL = m_pSideHost->layout();          // 20261104 ZJH 容器的竖排
    if (bOut) {                                       // 20261104 ZJH 交出去
        m_pSideScroll->takeWidget();                  // 20261104 ZJH 从滚动区取出（父清空；宿主马上换父进它的布局）
        m_pSideScroll->hide();                        // 20261104 ZJH 本页的滚动区藏起（中间一格只剩画模板卡、图像来源、图、效果条）
        // 20261104 ZJH 左右留边与整页右栏的参数面板一样（它左右 12；本页内容自己左右各 4，容器补上差）：两边的名字、编辑器一列对齐
        pHostL->setContentsMargins(uiTokens().nSpace3 - uiTokens().nSpace1, uiTokens().nSpace2, uiTokens().nSpace3 - uiTokens().nSpace1, 0);
        applyDrawCardChrome();                        // 20261104 ZJH 合并 ui-align-steps：右栏交出去了才是「画模板」卡的样子（见 applyDrawCardChrome）
        return;                                       // 20261104 ZJH 交给宿主
    }
    pHostL->setContentsMargins(0, 0, 0, 0);           // 20261104 ZJH 在本页时贴边（同原来）
    m_pSideScroll->setWidget(m_pSideHost);            // 20261104 ZJH 放回滚动区（换父回来、露出）
    m_pSideScroll->show();                            // 20261104 ZJH 滚动区露出
    applyDrawCardChrome();                            // 20261104 ZJH 合并 ui-align-steps：右栏收回本页——工具条回一排按钮的旧样子
}

// 20261104 ZJH P3b 用例：某个图上工具的按钮（编号 = TplTool 的值；没有 = 空）
QPushButton* TemplatePage::toolButton(TplTool eTool) const {
    return qobject_cast<QPushButton*>(m_pToolGroup->button(static_cast<int>(eTool)));   // 20261104 ZJH 按编号取
}

// 20261104 ZJH P3b：右栏此刻列着 / 管着的参数键——查找期、建模（右栏列的那些）、框 / 掩模 / 负区域 / 参考图 / 模型文件、原点、模板表；没选中 = 空
QStringList TemplatePage::sideKeys() const {
    const TemplateEntry* pE = m_pCtl ? m_pCtl->current() : nullptr;   // 20261104 ZJH 选中的条目
    if (!pE) return QStringList();                                    // 20261104 ZJH 没选中：一个都不管
    QStringList lst;                                                  // 20261104 ZJH 交回的键
    // 20261104 ZJH P3 评审第 10 条：与 rebuildSide 收同样的键——查找期、建模两节只在模板类条目列（训练集 / 交付包条目右栏不列它们：
    // 这里也收了的话整页右栏的参数面板跳过、模板页右栏又不列，两边都不显示）
    if (pE->eKind == TrainKind::Template) {
        lst << m_pCtl->liveParams().keys();                           // 20261104 ZJH 查找期（「参数」一节）
        for (const TplParamRow& r : m_pCtl->modelRows()) lst << r.strKey;   // 20261104 ZJH 建模参数（含高级）
    }
    if (pE->eKind == TrainKind::Template) {                           // 20261104 ZJH 模板类：图上工具管的那几样
        const TrainKeys keys = m_pCtl->currentKeys();                 // 20261104 ZJH 选中条目的键集
        for (const QString& strKey : {keys.strRoiKey, keys.strMaskKey, keys.strClutterKey, keys.strRefKey, keys.strModelFileKey}) {
            if (!strKey.isEmpty()) lst << strKey;                     // 20261104 ZJH 有这个键才算
        }
        if (keys.bOrigin) lst << QStringLiteral("originRow") << QStringLiteral("originCol");   // 20261104 ZJH 原点（单份是节点级原点偏移）
        if (pE->strToolType == QLatin1String("ShapeMatch")) lst << keyTemplates();            // 20261104 ZJH 模板表（增删模板在页顶）
    }
    lst.removeDuplicates();   // 20261104 ZJH 去重
    return lst;               // 20261104 ZJH 交回
}

// 20261104 ZJH P3b：「画模板」卡的标题与描边——就地做时露（原型 shapePage 的卡），整页 / 现场改模板照旧（「工具」字样 + 一排按钮）
void TemplatePage::applyDrawCardChrome() {
    if (!m_pDrawCard || !m_pDrawHead || !m_pToolLabel) return;   // 20261104 ZJH 构造期还没建好
    // 20261104 ZJH 就地做、且右栏交给了宿主（检测工位中间 6 列 / 右栏 3 列）才是卡的样子。
    // 合并 ui-align-steps：对位就地开着模板时整页右栏整列让开（P5-5）、模板页带着自己的右栏——那里照旧一排按钮，卡的标题行省下来给大图
    //（用户 11-04「图像被压缩了」：卡多占的一行让大图掉到中间高度的四成以下）
    const bool bCard = m_bEmbedded && m_bSideOut;
    m_pDrawHead->setVisible(bCard);                               // 20261104 ZJH 卡标题行
    m_pToolLabel->setVisible(!bCard);                             // 20261104 ZJH 「工具」字样（卡有自己的标题）
    // 20261104 ZJH 卡里留边（左右 8、上下 4，同工作区卡片本体）；整页贴边，看上去同原来
    m_pDrawCard->layout()->setContentsMargins(bCard ? hvMargins(uiTokens().nSpace2, uiTokens().nSpace1) : QMargins());
    const ThemeTokens& t = Theme::instance().tokens();   // 20261104 ZJH 当前主题令牌
    // 20261104 ZJH 描边同工作区卡片本体（次要色细边、面板底、小圆角），说明那一句次要色；整页不描边
    m_pDrawCard->setStyleSheet(bCard ? QStringLiteral("QFrame#tplDrawCard{border:1px solid %1;border-radius:%2px;background:%3;}QLabel#tplDrawCardHint{color:%1;}")
                                           .arg(t.colorTextDim.name()).arg(t.nRadiusSm).arg(t.colorPanel.name())
                                     : QString());   // i18n: skip（样式表）
}

}   // namespace quartz::ui
