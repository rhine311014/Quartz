// 20261103 ZJH S1b 检测工位调机态的三个步骤页（见头文件）
#include "StepPages.h"
#include "HalconView.h"      // 20261104 ZJH P3d：判定页的图（含 HalconCpp → windows.h：本文件不用叫 far / near 的名字）
#include "IconNames.h"       // 20261103 ZJH 标题条与按钮的图标名
#include "Icons.h"           // 20261103 ZJH themedIcon
#include "RecordView.h"      // 20261104 ZJH P3d：判定页的图画哪一条
#include "Theme.h"           // 20261103 ZJH 主题令牌（状态色）
#include "ThemedWidgets.h"   // 20261103 ZJH 区块标题条
#include "UiMetrics.h"       // 20261103 ZJH 边距、间隔取刻度令牌

#include <QFont>
#include <QHBoxLayout>
#include <QLabel>
#include <QPixmap>      // 20261103 ZJH 「做完」圆标的勾图
#include <QPushButton>
#include <QSizePolicy>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20261103 ZJH 一步的状态色（同步骤条：做完绿、标黄琥珀、未做次要色）
QColor stepStateColor(InspectStepState state, const ThemeTokens& t) {
    switch (state) {   // 20261103 ZJH 按状态
    case InspectStepState::Done: return t.colorOkText;     // 20261103 ZJH 做完：绿
    case InspectStepState::Warn: return t.colorWarnText;   // 20261103 ZJH 标黄：琥珀
    case InspectStepState::Todo: break;                    // 20261103 ZJH 未做：落到下面
    }
    return t.colorTextDim;   // 20261103 ZJH 未做：次要色
}
}  // namespace

// ============================================================================
// 20261103 ZJH 步骤页的框
// ============================================================================

// 20261103 ZJH 构造：标题条贴边，页身另起一层（宿主交来的部件住在这里、吃满）
StepPageFrame::StepPageFrame(const QString& strIcon, const QString& strTitle, QWidget* pParent) : QWidget(pParent) {
    auto* pOuter = new QVBoxLayout(this);      // 20261103 ZJH 外层：标题条 + 页身
    pOuter->setContentsMargins(0, 0, 0, 0);    // 20261103 ZJH 不留边（标题条贴边，同别的区块）
    pOuter->setSpacing(0);                     // 20261103 ZJH 标题条与页身之间不留缝
    m_pHeader = new RegionHeader(strIcon, strTitle, this);   // 20261103 ZJH 28 px 区块标题条
    pOuter->addWidget(m_pHeader);              // 20261103 ZJH 标题条在最上
    m_pBodyL = new QVBoxLayout();              // 20261103 ZJH 页身的竖排
    m_pBodyL->setContentsMargins(0, 0, 0, 0);  // 20261103 ZJH 页身自己有边距（总表 / 开放页各有各的）
    pOuter->addLayout(m_pBodyL, 1);            // 20261103 ZJH 页身吃掉其余高度
}

// 20261103 ZJH 页身：换父进来、露出；给别的先把旧的摘掉藏起
void StepPageFrame::setBody(QWidget* pBody) {
    if (pBody == m_pBody) return;     // 20261103 ZJH 同一个：不动
    if (m_pBody) {                    // 20261103 ZJH 有旧的
        m_pBodyL->removeWidget(m_pBody);   // 20261103 ZJH 摘下
        m_pBody->hide();                   // 20261103 ZJH 藏起
    }
    m_pBody = pBody;                  // 20261103 ZJH 记下
    if (!pBody) return;               // 20261103 ZJH 清空：到此为止
    pBody->setParent(this);           // 20261103 ZJH 换父进来（普通部件，没有原生窗口）
    m_pBodyL->addWidget(pBody, 1);    // 20261103 ZJH 吃满页身
    pBody->show();                    // 20261103 ZJH 露出（页本身藏着时它跟着不可见）
}

// ============================================================================
// 20261104 ZJH P3d 判定步骤页
// ============================================================================

// 20261104 ZJH 构造：标题条右端挂「工具页」（藏）；页身上面插图块（一行小字 + 本页自己的图），表随后由 setBody 摆在下面、各占一半高
JudgeStepPage::JudgeStepPage(QWidget* pParent)
    : StepPageFrame(QString::fromLatin1(icons::kCatJudge), tr("判定 · 上下限"), pParent) {
    m_pBtnTool = new QPushButton(tr("工具页"), this);              // 20261104 ZJH 「工具页」：这个判定工具的工作区（输入、卡片、读数……；20261111 ZJH S5：原来还写「更多设置」，入口随节点设置窗口撤了）
    m_pBtnTool->setObjectName(QStringLiteral("judgeToolPage"));   // 20261104 ZJH 用例按名字找
    m_pBtnTool->hide();                                           // 20261104 ZJH 缺省藏（从步骤条进的没有「这个工具」）
    connect(m_pBtnTool, &QPushButton::clicked, this, &JudgeStepPage::toolPageRequested);   // 20261104 ZJH 只报点了
    header()->addTrailing(m_pBtnTool);                            // 20261104 ZJH 挂标题条右端（换父进标题条，普通按钮）
    m_pImageBox = new QWidget(this);                              // 20261104 ZJH 图块
    m_pImageBox->setObjectName(QStringLiteral("judgeImageBlock")); // 20261104 ZJH 用例按名字找
    auto* pImgL = new QVBoxLayout(m_pImageBox);                   // 20261104 ZJH 竖排：小字、图
    pImgL->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, 0);   // 20261104 ZJH 小字离边一点（图贴下沿接表）
    pImgL->setSpacing(uiTokens().nSpace1);                        // 20261104 ZJH 小字与图之间 4 px
    m_pCaption = new QLabel(m_pImageBox);                         // 20261104 ZJH 图上方那一行
    m_pCaption->setObjectName(QStringLiteral("judgeImageCaption")); // 20261104 ZJH 用例按名字找
    m_pCaption->setTextFormat(Qt::PlainText);                     // 20261104 ZJH 文件名、工具名是人起的：纯文本
    m_pCaption->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261104 ZJH 横向不报最小宽：长文件名不撑窗口（全文在悬停）
    applyFontRole(m_pCaption, FontRole::Caption);                 // 20261104 ZJH 辅助字号
    // 20261104 ZJH 次要字色，跟主题
    const auto fnCaptionColor = [this] { m_pCaption->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name())); };   // i18n: skip（样式表）
    fnCaptionColor();                                             // 20261104 ZJH 先套一次
    connect(&Theme::instance(), &Theme::changed, m_pCaption, fnCaptionColor);   // 20261104 ZJH 主题一换就重套
    pImgL->addWidget(m_pCaption);                                 // 20261104 ZJH 小字在上
    // 20261104 ZJH 本页自己的图：**构造时就建在图块里**（原生 HALCON 窗口不许换父）；不复用工具页那张预览图（它住在工作区里，换父会让 HALCON 窗口失效）
    m_pView = new HalconView(m_pImageBox);
    m_pView->setObjectName(QStringLiteral("judgeImageView"));     // 20261104 ZJH 用例按名字找
    m_pView->setMinimumSize(160, 120);                            // 20261104 ZJH 比缺省 320 × 240 小：与表各占一半时不撑窗口最小高（1600 × 900 台架）
    m_pView->setNodeFilter(QString());                            // 20261104 ZJH 叠加画全站（不按某个工具过滤）
    pImgL->addWidget(m_pView, 1);                                 // 20261104 ZJH 图吃满图块
    bodyLayout()->addWidget(m_pImageBox, 1);                      // 20261104 ZJH 图块在页身最上（表由 setBody 加在它下面，同样伸缩 1：各占一半）
}

// 20261104 ZJH 图换成这一条（帧空 = 留原图只换叠加：HalconView::showRecord 的口径）、小字换成这一行
void JudgeStepPage::showRecord(const RecordView& view, const QString& strCaption) {
    m_pCaption->setText(strCaption);      // 20261104 ZJH 小字
    m_pCaption->setToolTip(strCaption);   // 20261104 ZJH 截断时悬停看全
    // 20261104 ZJH P3 评审第 6 条：判定页开着时每秒一轮（新记录 / 试跑排的总表刷新）都来这里——同一条（同一帧、同一份显示包、同工位同序号）不再整幅重画
    // 20261104 ZJH P4 评审修复第 7 条：「同一条记录」再认件号——运行序号、件号任一个不同就是另一条，重画（别的字段变了、帧与显示包与记录号都同：还是这一条）
    const bool bSame = m_bHasLast && m_pLastFrame.get() == static_cast<const void*>(view.pFrame.get())
                       && m_pLastDisplay.get() == static_cast<const void*>(view.pDisplay.get()) && m_strLastStation == view.strStation && m_nLastSeq == view.nRunSeq
                       && m_nLastPartNo == view.nPartNo;   // 20261104 ZJH 件号也同
    if (bSame) return;                    // 20261104 ZJH 同一条：小字换了就够了
    m_pView->showRecord(view);            // 20261104 ZJH 画（页藏着时视图只记下，露出时补画）
    ++m_nDraws;                           // 20261104 ZJH P3 评审第 6 条：数一回（用例看同一条记录重不重画）
    m_bHasLast = true;                    // 20261104 ZJH 画过了
    m_pLastFrame = view.pFrame;           // 20261104 ZJH 记下（攥着：不会被地址复用骗过）
    m_pLastDisplay = view.pDisplay;       // 20261104 ZJH 同上
    m_strLastStation = view.strStation;   // 20261104 ZJH 工位
    m_nLastSeq = view.nRunSeq;            // 20261104 ZJH 序号
    m_nLastPartNo = view.nPartNo;         // 20261104 ZJH P4 评审修复第 7 条：件号
}

// 20261104 ZJH 选中判定工具开的：露「工具页」；空 = 藏
void JudgeStepPage::setTool(const QString& strTool) {
    m_strTool = strTool;                                    // 20261104 ZJH 记下
    m_pBtnTool->setVisible(!strTool.isEmpty());             // 20261104 ZJH 有工具才露
    // 20261104 ZJH 悬停说去哪、怎么回来（工具名是人起的，按纯文本拼进去）
    m_pBtnTool->setToolTip(strTool.isEmpty() ? QString() : tr("开「%1」的工具页（输入、卡片、读数……）；左上「‹ 判定」回到这一页").arg(strTool));
}

// 20261104 ZJH 用例：图上方那一行
QString JudgeStepPage::captionText() const { return m_pCaption->text(); }

// 20261109 ZJH CPK 统计 P1：页底一块（换父进来、接在页身最后、不伸缩：图与上下限总表照旧各占一半，它展开时从两者里分一点）
void JudgeStepPage::setFootBlock(QWidget* pFoot) {
    if (pFoot == m_pFoot) return;           // 20261109 ZJH 同一个：不动
    if (m_pFoot) {                          // 20261109 ZJH 有旧的
        bodyLayout()->removeWidget(m_pFoot);   // 20261109 ZJH 摘下
        m_pFoot->hide();                       // 20261109 ZJH 藏起
    }
    m_pFoot = pFoot;                        // 20261109 ZJH 记下
    if (!pFoot) return;                     // 20261109 ZJH 清空：到此为止
    pFoot->setParent(this);                 // 20261109 ZJH 换父进来（普通部件，没有原生窗口）
    bodyLayout()->addWidget(pFoot, 0);      // 20261109 ZJH 接在最后（setBody 摆的上下限总表下面），不伸缩
    pFoot->show();                          // 20261109 ZJH 露出（页本身藏着时它跟着不可见）
}

// ============================================================================
// 20261103 ZJH 运行步骤页
// ============================================================================

// 20261103 ZJH 构造：标题条、五行检查单、底下「精度体检」「试跑一帧」
RunReadyPage::RunReadyPage(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("runReadyPage"));   // 20261103 ZJH 用例按名字找
    auto* pOuter = new QVBoxLayout(this);            // 20261103 ZJH 外层：标题条 + 页身
    pOuter->setContentsMargins(0, 0, 0, 0);          // 20261103 ZJH 不留边
    pOuter->setSpacing(0);                           // 20261103 ZJH 不留缝
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kPlay), tr("运行 · 开跑前核一遍"), this);   // 20261103 ZJH 标题条
    pOuter->addWidget(m_pHeader);                    // 20261103 ZJH 标题条在最上
    auto* pBody = new QVBoxLayout();                 // 20261103 ZJH 页身
    pBody->setContentsMargins(uniformMargins(uiTokens().nSpace3));   // 20261103 ZJH 四周 12 px
    pBody->setSpacing(uiTokens().nSpace2);           // 20261103 ZJH 行间 8 px
    pOuter->addLayout(pBody, 1);                     // 20261103 ZJH 页身吃掉其余高度
    for (int i = 0; i < static_cast<int>(InspectStep::Run); ++i) {   // 20261103 ZJH 前五步一行一项（运行这一步自己不列）
        Row r;                                       // 20261103 ZJH 这一行
        r.info.step = static_cast<InspectStep>(i);   // 20261103 ZJH 哪一步
        auto* pLine = new QHBoxLayout();             // 20261103 ZJH 一行横排
        pLine->setSpacing(uiTokens().nSpace2);       // 20261103 ZJH 字与字之间 8 px
        r.pBadge = new QLabel(this);                 // 20261103 ZJH 圆标
        r.pBadge->setFixedWidth(20);                 // 20261103 ZJH 定宽（各行对齐）
        r.pBadge->setAlignment(Qt::AlignCenter);     // 20261103 ZJH 居中
        pLine->addWidget(r.pBadge);                  // 20261103 ZJH 行首
        r.pName = new QLabel(inspectStepName(r.info.step), this);   // 20261103 ZJH 步骤名
        QFont fBold = r.pName->font();               // 20261103 ZJH 加粗
        fBold.setBold(true);                         // 20261103 ZJH 粗体
        r.pName->setFont(fBold);                     // 20261103 ZJH 用上
        pLine->addWidget(r.pName);                   // 20261103 ZJH 圆标后面
        r.pWhy = new QLabel(this);                   // 20261103 ZJH 说明
        r.pWhy->setTextFormat(Qt::PlainText);        // 20261103 ZJH 说明里有工具名（用户起的），按纯文本
        r.pWhy->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);   // 20261103 ZJH 横向不报最小宽：长说明不撑窗口（全文在悬停）
        pLine->addWidget(r.pWhy, 1);                 // 20261103 ZJH 说明吃掉中间
        r.pGo = new QPushButton(tr("去这一步"), this);   // 20261103 ZJH 「去这一步」
        const InspectStep eStep = r.info.step;       // 20261103 ZJH 按值捕获
        connect(r.pGo, &QPushButton::clicked, this, [this, eStep] { emit stepRequested(eStep); });   // 20261103 ZJH 报去哪一步
        pLine->addWidget(r.pGo);                     // 20261103 ZJH 行尾
        pBody->addLayout(pLine);                     // 20261103 ZJH 收进页身
        m_vecRows.push_back(r);                      // 20261103 ZJH 记下
    }
    pBody->addStretch(1);                            // 20261103 ZJH 检查单靠上，下面留空
    auto* pFoot = new QHBoxLayout();                 // 20261103 ZJH 底下一行按钮
    pFoot->setSpacing(uiTokens().nSpace2);           // 20261103 ZJH 按钮间 8 px
    m_pBtnPrecision = new QPushButton(tr("精度体检"), this);   // 20261103 ZJH 原编辑器顶栏「精度体检」挪到这一步
    m_pBtnPrecision->setObjectName(QStringLiteral("runPagePrecision"));   // 20261103 ZJH 用例按名字找
    m_pBtnPrecision->setIcon(themedIcon(QString::fromLatin1(icons::kCheckup)));   // 20261103 ZJH 听诊器（同原顶栏）
    m_pBtnPrecision->setToolTip(tr("九步精度排查：对金样、重复性、拟合残差、动静态差、内参、手眼残差、旋转中心、当量与间隙、贴合释放；结果导出报告"));   // 20261103 ZJH 同原顶栏那颗的悬停
    m_pBtnPrecision->hide();                         // 20261103 ZJH 缺省藏（接了体检页且有「做标定」能力才露）
    connect(m_pBtnPrecision, &QPushButton::clicked, this, &RunReadyPage::precisionRequested);   // 20261103 ZJH 只报点了
    pFoot->addWidget(m_pBtnPrecision);               // 20261103 ZJH 左边
    m_pBtnTrial = new QPushButton(tr("试跑一帧"), this);   // 20261103 ZJH 同顶栏「试跑一帧」
    m_pBtnTrial->setObjectName(QStringLiteral("runPageTrial"));   // 20261103 ZJH 用例按名字找
    m_pBtnTrial->setIcon(themedIcon(QString::fromLatin1(icons::kPlay)));   // 20261103 ZJH 播放图标（同顶栏）
    m_pBtnTrial->setToolTip(tr("在调机图上把整条流程跑一遍（不换图），同顶栏那颗"));   // 20261103 ZJH 悬停说同一条路
    connect(m_pBtnTrial, &QPushButton::clicked, this, &RunReadyPage::trialRequested);   // 20261103 ZJH 只报点了
    pFoot->addWidget(m_pBtnTrial);                   // 20261103 ZJH 精度体检右边
    pFoot->addStretch(1);                            // 20261103 ZJH 按钮靠左
    pBody->addLayout(pFoot);                         // 20261103 ZJH 收进页身最下
    for (int i = 0; i < m_vecRows.size(); ++i) refreshRow(i);   // 20261103 ZJH 先按缺省（未做）写一遍
    // 20261103 ZJH 换主题：各行状态色跟着换
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        for (int i = 0; i < m_vecRows.size(); ++i) refreshRow(i);   // 20261103 ZJH 逐行重写
    });
}

// 20261103 ZJH 换检查单：只取前五步
void RunReadyPage::setSteps(const QVector<InspectStepInfo>& vecSteps) {
    for (int i = 0; i < m_vecRows.size(); ++i) {              // 20261103 ZJH 逐行
        for (const InspectStepInfo& s : vecSteps) {           // 20261103 ZJH 在给的里面找这一步
            if (s.step != m_vecRows.at(i).info.step) continue;   // 20261103 ZJH 不是这一步
            if (s == m_vecRows.at(i).info) break;             // 20261104 ZJH P1 评审第 3 条：这一行没变——不重写字、不重设样式表
            m_vecRows[i].info = s;                            // 20261103 ZJH 换上
            refreshRow(i);                                    // 20261103 ZJH 写进那一行
            break;                                            // 20261103 ZJH 找到了
        }
    }
}

// 20261103 ZJH 「精度体检」露不露
void RunReadyPage::setPrecisionAvailable(bool bAvailable) {
    m_pBtnPrecision->setVisible(bAvailable);   // 20261103 ZJH 只动显隐（页藏着时也记得住）
}

// 20261103 ZJH 「试跑一帧」跟顶栏那颗：可不可点、字
void RunReadyPage::setTrialState(bool bEnabled, const QString& strText) {
    m_pBtnTrial->setEnabled(bEnabled);   // 20261103 ZJH 试跑中灰着
    if (!strText.isEmpty()) m_pBtnTrial->setText(strText);   // 20261103 ZJH 字跟着（真发开着写「试跑一帧（真发）」）
}

// 20261103 ZJH 第 nRow 行的那一步
InspectStepInfo RunReadyPage::row(int nRow) const {
    return (nRow >= 0 && nRow < m_vecRows.size()) ? m_vecRows.at(nRow).info : InspectStepInfo();   // 20261103 ZJH 越界给缺省
}

// 20261103 ZJH 第 nRow 行写的字（名字 + 说明）
QString RunReadyPage::rowText(int nRow) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return QString();   // 20261103 ZJH 越界：空
    return m_vecRows.at(nRow).pName->text() + QLatin1Char(' ') + m_vecRows.at(nRow).pWhy->text();   // 20261103 ZJH 两段字
}

// 20261103 ZJH 用例口：点这一步那一行的「去这一步」
bool RunReadyPage::clickRow(InspectStep step) {
    for (const Row& r : m_vecRows) {                // 20261103 ZJH 逐行
        if (r.info.step != step) continue;          // 20261103 ZJH 不是这一行
        r.pGo->click();                             // 20261103 ZJH 与用户点同一条路
        return true;                                // 20261103 ZJH 点到了
    }
    return false;   // 20261103 ZJH 没有这一行（运行这一步自己不列）
}

// 20261103 ZJH 把一行的那一步写进去：圆标字与色、说明与色、悬停全文
void RunReadyPage::refreshRow(int nRow) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return;   // 20261103 ZJH 越界：不做
    const Row& r = m_vecRows.at(nRow);                  // 20261103 ZJH 这一行
    const ThemeTokens& t = Theme::instance().tokens();  // 20261103 ZJH 当前令牌
    const QColor col = stepStateColor(r.info.state, t); // 20261103 ZJH 状态色
    // 20261103 ZJH 圆标：做完画勾图标（P3-b：字面量里不放符号当图标）、标黄 !、未做 ·（同原型检查单）
    if (r.info.state == InspectStepState::Done) {   // 20261103 ZJH 做完：状态色的勾
        r.pBadge->setPixmap(QPixmap::fromImage(iconImage(QString::fromLatin1(icons::kCheck), col, 14, devicePixelRatioF())));   // 20261103 ZJH 按缩放比画
    } else {                                        // 20261103 ZJH 标黄 / 未做：写字（setText 会清掉图）
        r.pBadge->setText(r.info.state == InspectStepState::Warn ? QStringLiteral("!") : QStringLiteral("·"));   // 20261103 ZJH 两种字
    }
    // 20261104 ZJH P1 评审第 3 条：样式表值没变就不设（setStyleSheet 每次都让部件重解析、重算尺寸）
    const QString strBadgeCss = QStringLiteral("color: %1; font-weight: bold;").arg(col.name());   // 20261103 ZJH 圆标用状态色
    if (r.pBadge->styleSheet() != strBadgeCss) r.pBadge->setStyleSheet(strBadgeCss);              // 20261104 ZJH 变了才设
    r.pWhy->setText(r.info.strWhy);                     // 20261103 ZJH 说明
    r.pWhy->setToolTip(r.info.strWhy);                  // 20261103 ZJH 省略了也看得到全文
    const QString strWhyCss = QStringLiteral("color: %1;").arg(col.name());   // 20261103 ZJH 说明用状态色
    if (r.pWhy->styleSheet() != strWhyCss) r.pWhy->setStyleSheet(strWhyCss);  // 20261104 ZJH 变了才设
}

}  // namespace quartz::ui
