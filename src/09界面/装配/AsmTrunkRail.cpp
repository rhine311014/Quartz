// 20261103 ZJH P5 对位工位调机左栏的对位主干（见头文件）
#include "AsmTrunkRail.h"

#include "ElidedChip.h"    // 标题与摘要：会让路、放不下省略（悬停看全文），不撑宽也不占折行预算
#include "IconNames.h"     // 锁
#include "Icons.h"         // iconImage / iconToneColor
#include "Theme.h"         // 主题色令牌
#include "ThemedStyle.h"   // 跟主题的行内样式
#include "UiMetrics.h"     // 边距 / 间隔刻度令牌

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QScrollArea>
#include <QVBoxLayout>
#include <functional>

namespace quartz::ui {

namespace {

// 20261103 ZJH 状态点的颜色：做完绿、不对黄、没做浅灰
QColor stateColor(const ThemeTokens& t, AsmStepState e) {
    switch (e) {   // 20261103 ZJH 按状态取色
    case AsmStepState::Done: return t.colorOk;         // 20261103 ZJH 做完
    case AsmStepState::Warn: return t.colorWarnText;   // 20261103 ZJH 有一项不对
    case AsmStepState::Todo: break;                    // 20261103 ZJH 没做：走下面
    }
    return t.colorTextFaint;   // 20261103 ZJH 没做
}

}  // namespace

// 20261103 ZJH 一张主干卡：顶行「● 卡名 …… 🔒 锁定」，下面一行摘要；点它 / 回车空格交给主干栏
class AsmTrunkCardFrame : public QFrame {
public:
    // 20261103 ZJH 构造：建顶行与摘要，接主题
    AsmTrunkCardFrame(std::function<void()> fnClick, QWidget* pParent) : QFrame(pParent), m_fnClick(std::move(fnClick)) {
        setObjectName(QStringLiteral("asmTrunkCard"));   // 20261103 ZJH 样式表按名字选中（本类没有 Q_OBJECT，类名选择器认不出）
        setCursor(Qt::PointingHandCursor);               // 20261103 ZJH 看得出能点
        setFocusPolicy(Qt::StrongFocus);                 // 20261103 ZJH Tab 走得到
        auto* pV = new QVBoxLayout(this);                // 20261103 ZJH 竖排：顶行、摘要
        pV->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261103 ZJH 卡片内边距
        pV->setSpacing(uiTokens().nSpace1);              // 20261103 ZJH 两行之间窄
        auto* pTop = new QHBoxLayout();                  // 20261103 ZJH 顶行
        pTop->setSpacing(uiTokens().nSpace2);            // 20261103 ZJH 点、名、锁之间
        m_pDot = new QLabel(this);                       // 20261103 ZJH 状态点
        m_pDot->setFixedSize(10, 10);                    // 20261103 ZJH 10 px 圆点
        pTop->addWidget(m_pDot, 0, Qt::AlignVCenter);    // 20261103 ZJH 最左
        m_pName = new QLabel(this);                      // 20261103 ZJH 卡名
        QFont f = m_pName->font();                       // 20261103 ZJH 卡名加粗
        f.setBold(true);
        m_pName->setFont(f);
        pTop->addWidget(m_pName, 1);                     // 20261103 ZJH 卡名吃剩余宽
        m_pLock = new QLabel(this);                      // 20261103 ZJH 锁图标
        m_pLock->setFixedSize(12, 12);                   // 20261103 ZJH 小一号
        pTop->addWidget(m_pLock, 0, Qt::AlignVCenter);   // 20261103 ZJH 靠右
        m_pLockText = new QLabel(QCoreApplication::translate("AsmTrunkRail", "锁定"), this);   // 20261103 ZJH 「锁定」两个字（照原型）
        pTop->addWidget(m_pLockText);                    // 20261103 ZJH 最右
        pV->addLayout(pTop);                             // 20261103 ZJH 顶行进卡片
        m_pSub = new ElidedChip(this);                   // 20261103 ZJH 摘要（随事实换的状态行：最多两行，放不下省略）
        m_pSub->setMaxLines(2);                          // 20261103 ZJH 窄栏里两行够说「还差什么」
        m_pSub->setTextInteractionFlags(Qt::NoTextInteraction);   // 20261103 ZJH 点摘要照样算点卡片
        pV->addWidget(m_pSub);                           // 20261103 ZJH 摘要进卡片
        // 20261103 ZJH 外框与状态点在 restyle 里登记（选中态 / 状态变了重登记）；几块次要字按主题上色
        restyle();
        bindThemedColor(m_pSub, &ThemeTokens::colorTextDim);       // 20261103 ZJH 摘要次要色
        bindThemedColor(m_pLockText, &ThemeTokens::colorTextDim);  // 20261103 ZJH 「锁定」次要色
        // 20261103 ZJH 锁图标按主题重画
        auto fnLock = [this] {
            m_pLock->setPixmap(QPixmap::fromImage(iconImage(QString::fromLatin1(icons::kLock), iconToneColor(Theme::instance().tokens(), IconTone::Dim), 12,
                                                            m_pLock->devicePixelRatioF())));
        };
        fnLock();                                                              // 20261103 ZJH 第一次画
        QObject::connect(&Theme::instance(), &Theme::changed, m_pLock, fnLock);  // 20261103 ZJH 切主题重画
        m_pLock->setToolTip(QCoreApplication::translate("AsmTrunkRail", "主干工步：锁定（由工艺模板生成，只能改参数，不能删、不能挪）"));   // 20261103 ZJH 说为什么锁
    }
    // 20261103 ZJH 换内容
    void setRow(const AsmTrunkCardRow& r) {
        m_row = r;                                   // 20261103 ZJH 记下
        m_pName->setText(r.strTitle);                // 20261103 ZJH 卡名
        m_pSub->setChipText(r.strSub);               // 20261103 ZJH 摘要
        m_pSub->setVisible(!r.strSub.isEmpty());     // 20261103 ZJH 没摘要不占地方
        // 20261103 ZJH 悬停：摘要 + 背后的节点（产品 Mark 在位置工位里，说清楚）
        const QString strNodes = r.lstNodes.isEmpty()
                                     ? (r.eCard == AsmTrunkCard::Marks ? QCoreApplication::translate("AsmTrunkRail", "背后：各拍照位置工位里的形状匹配「Mark」")
                                                                       : QString())
                                     : QCoreApplication::translate("AsmTrunkRail", "背后的节点：%1").arg(r.lstNodes.join(QStringLiteral(" → ")));
        setToolTip(strNodes.isEmpty() ? r.strSub : r.strSub + QLatin1Char('\n') + strNodes);   // 20261103 ZJH 两行
        restyle();                                   // 20261103 ZJH 状态点颜色跟上
    }
    const AsmTrunkCardRow& row() const { return m_row; }   // 20261103 ZJH 此刻的内容
    // 20261103 ZJH 选中框
    void setSelected(bool bOn) {
        if (m_bSelected == bOn) return;   // 20261103 ZJH 没变
        m_bSelected = bOn;                // 20261103 ZJH 记下
        restyle();                        // 20261103 ZJH 重设外框
    }
    bool selected() const { return m_bSelected; }   // 20261103 ZJH 选中没有

protected:
    // 20261103 ZJH 左键 = 点这张卡
    void mousePressEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() == Qt::LeftButton && m_fnClick) m_fnClick();   // 20261103 ZJH 交给主干栏
        QFrame::mousePressEvent(pEvent);   // 20261103 ZJH 交给基类
    }
    // 20261103 ZJH 回车 / 空格与点一下一样
    void keyPressEvent(QKeyEvent* pEvent) override {
        if ((pEvent->key() == Qt::Key_Return || pEvent->key() == Qt::Key_Enter || pEvent->key() == Qt::Key_Space) && m_fnClick) {
            m_fnClick();   // 20261103 ZJH 交给主干栏
            return;        // 20261103 ZJH 吃掉这个键
        }
        QFrame::keyPressEvent(pEvent);   // 20261103 ZJH 别的键交给基类
    }

private:
    // 20261103 ZJH 外框样式：选中 2 px 强调色、否则 1 px 边框色
    QString css(const ThemeTokens& t) const {
        return QStringLiteral("#asmTrunkCard{border:%1px solid %2;border-radius:%3px;background:%4;}")   // i18n: skip（样式）
            .arg(m_bSelected ? 2 : 1)
            .arg((m_bSelected ? t.colorAccent : t.colorBorder).name())
            .arg(t.nRadiusPx)
            .arg(t.colorPanel.name());
    }
    // 20261103 ZJH 重设外框与状态点：都登记成跟主题的（切主题按同一个函数重设；内容 / 选中变了在这里重登记一次，当场生效）
    void restyle() {
        bindThemedStyle(this, [this](const ThemeTokens& t) { return css(t); });   // 20261103 ZJH 外框
        const AsmStepState eState = m_row.eState;                               // 20261103 ZJH 按值捕获此刻的状态
        bindThemedStyle(m_pDot, [eState](const ThemeTokens& t) {                // 20261103 ZJH 状态点
            return QStringLiteral("background:%1;border-radius:5px;").arg(stateColor(t, eState).name());   // i18n: skip（样式）
        });
    }

    std::function<void()> m_fnClick;   // 20261103 ZJH 点了交给主干栏
    AsmTrunkCardRow m_row;             // 20261103 ZJH 此刻的内容
    bool m_bSelected = false;          // 20261103 ZJH 选中
    QLabel* m_pDot = nullptr;          // 20261103 ZJH 状态点
    QLabel* m_pName = nullptr;         // 20261103 ZJH 卡名
    QLabel* m_pLock = nullptr;         // 20261103 ZJH 锁图标
    QLabel* m_pLockText = nullptr;     // 20261103 ZJH 「锁定」
    ElidedChip* m_pSub = nullptr;      // 20261103 ZJH 摘要
};

// 20261103 ZJH 建标题与卡片区
AsmTrunkRail::AsmTrunkRail(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("asmTrunkRail"));   // 20261103 ZJH 用例 / 截图按名字找
    auto* pV = new QVBoxLayout(this);                // 20261103 ZJH 竖排：标题、卡片区
    pV->setContentsMargins(0, 0, 0, 0);              // 20261103 ZJH 不留边（宿主给）
    pV->setSpacing(uiTokens().nSpace2);              // 20261103 ZJH 标题与卡片之间
    m_pTitle = new ElidedChip(this);                 // 20261103 ZJH 「对位主干（模板 · 平台）」（随模板 / 平台换）
    m_pTitle->setMaxLines(2);                        // 20261103 ZJH 窄栏里两行
    QFont f = m_pTitle->font();                      // 20261103 ZJH 标题加粗
    f.setBold(true);
    m_pTitle->setFont(f);
    // 20261104 ZJH P5-3 标题行：标题吃满、右边「主干 | 画布」两段
    auto* pHead = new QHBoxLayout();                 // 20261104 ZJH 标题行
    pHead->setContentsMargins(0, 0, 0, 0);           // 20261104 ZJH 不留边
    pHead->setSpacing(uiTokens().nSpace1);           // 20261104 ZJH 紧一点
    pHead->addWidget(m_pTitle, 1);                   // 20261103 ZJH 标题在左、吃满
    m_pBtnTrunk = new QPushButton(QCoreApplication::translate("AsmTrunkRail", "主干"), this);    // 20261104 ZJH 看对位主干卡
    m_pBtnTrunk->setObjectName(QStringLiteral("asmRailTrunk"));                                  // 20261104 ZJH 用例按名字找
    m_pBtnTrunk->setToolTip(QCoreApplication::translate("AsmTrunkRail", "每一步一张卡：做到哪、背后是哪些流程节点；点卡去那一步"));
    m_pBtnCanvas = new QPushButton(QCoreApplication::translate("AsmTrunkRail", "画布"), this);   // 20261104 ZJH 看整张流程图
    m_pBtnCanvas->setObjectName(QStringLiteral("asmRailCanvas"));                                // 20261104 ZJH 用例按名字找
    m_pBtnCanvas->setToolTip(QCoreApplication::translate("AsmTrunkRail", "这个对位工位的整张流程图（主干锁定）；点一个节点，中间换成它的工作区"));
    for (QPushButton* b : {m_pBtnTrunk, m_pBtnCanvas}) {   // 20261104 ZJH 两段
        b->setCheckable(true);                       // 20261104 ZJH 按下态表示此刻看哪个
        pHead->addWidget(b, 0, Qt::AlignTop);        // 20261104 ZJH 靠上（标题两行时不居中漂）
    }
    connect(m_pBtnTrunk, &QPushButton::clicked, this, [this] {   // 20261104 ZJH 点「主干」
        syncViewButtons();                           // 20261104 ZJH 按下态先回到此刻的（切不切由宿主定）
        if (m_bCanvas) emit viewModeRequested(false);   // 20261104 ZJH 此刻是画布才请切
    });
    connect(m_pBtnCanvas, &QPushButton::clicked, this, [this] {   // 20261104 ZJH 点「画布」
        syncViewButtons();                           // 20261104 ZJH 同上
        if (!m_bCanvas) emit viewModeRequested(true);   // 20261104 ZJH 此刻是主干才请切
    });
    pV->addLayout(pHead);                            // 20261103 ZJH 标题行在上
    syncViewButtons();                               // 20261104 ZJH 缺省看主干
    auto* pScroll = new QScrollArea(this);           // 20261103 ZJH 卡片区：多了滚，不撑高窗口
    pScroll->setWidgetResizable(true);               // 20261103 ZJH 内容跟视口宽
    pScroll->setFrameShape(QFrame::NoFrame);         // 20261103 ZJH 不要框
    auto* pInner = new QWidget(pScroll);             // 20261103 ZJH 卡片的容器
    m_pCardsLay = new QVBoxLayout(pInner);           // 20261103 ZJH 卡片竖排
    m_pCardsLay->setContentsMargins(0, 0, 0, 0);     // 20261103 ZJH 不留边
    m_pCardsLay->setSpacing(uiTokens().nSpace2);     // 20261103 ZJH 卡片之间
    m_pCardsLay->addStretch(1);                      // 20261103 ZJH 卡片靠上（新卡插在这根弹簧之前）
    pScroll->setWidget(pInner);                      // 20261103 ZJH 容器交给滚动区
    pV->addWidget(pScroll, 1);                       // 20261103 ZJH 卡片区吃满余下的高
    m_pCardsArea = pScroll;                          // 20261104 ZJH P5-3 画布时收起它
    // 20261104 ZJH P5 走查：画布时卡片区收起，只剩标题行——下面一句说明画布怎么用（窄栏两行），再一根弹簧把这两样顶到上面
    m_pCanvasHint = new ElidedChip(this);            // 20261104 ZJH 画布那一句
    m_pCanvasHint->setMaxLines(2);                   // 20261104 ZJH 窄栏里两行
    m_pCanvasHint->setChipText(QCoreApplication::translate("AsmTrunkRail", "整张流程图在下面：点一个节点，中间换成它的工作区（主干锁定，参数在那里改）"));
    m_pCanvasHint->setToolTip(m_pCanvasHint->chipText());   // 20261104 ZJH 悬停看全文
    m_pCanvasHint->hide();                           // 20261104 ZJH 主干时不露
    pV->addWidget(m_pCanvasHint);                    // 20261104 ZJH 接在卡片区下面（卡片区藏着时就在标题行下面）
    pV->addStretch(0);                               // 20261104 ZJH 卡片区藏着时余下的高给它（标题行贴顶）；卡片区露着时它分不到（卡片区伸缩 1）
}

// 20261104 ZJH P5-3 程序化切（见头文件）
void AsmTrunkRail::setCanvasMode(bool bCanvas) {
    m_bCanvas = bCanvas;                    // 20261104 ZJH 记下
    m_pCardsArea->setVisible(!bCanvas);     // 20261104 ZJH 画布时卡片区收起（宿主把画布摆在下面）
    m_pCanvasHint->setVisible(bCanvas);     // 20261104 ZJH P5 走查：画布时露那一句
    syncViewButtons();                      // 20261104 ZJH 按下态跟上
}

// 20261104 ZJH P5-3 两段的按下态跟 m_bCanvas
void AsmTrunkRail::syncViewButtons() {
    m_pBtnTrunk->setChecked(!m_bCanvas);    // 20261104 ZJH 主干
    m_pBtnCanvas->setChecked(m_bCanvas);    // 20261104 ZJH 画布
    // 20261104 ZJH 评审：同工具流程「列表 | 画布」——按下那段挂 [primary="true"]（主色底 + 白字；:checked 只换底色，浅色主题下字压不住）
    for (QPushButton* b : {m_pBtnTrunk, m_pBtnCanvas}) {
        if (b->property("primary").toBool() == b->isChecked()) continue;   // 20261104 ZJH 没变不重套样式
        b->setProperty("primary", b->isChecked());   // 20261104 ZJH 记下
        b->style()->unpolish(b);                     // 20261104 ZJH 让属性选择器重新匹配
        b->style()->polish(b);                       // 20261104 ZJH 按新属性重新套样式表
        b->update();                                 // 20261104 ZJH 重画
    }
}

// 20261104 ZJH P5-3 用例口子：点那一段
bool AsmTrunkRail::pressViewMode(bool bCanvas) {
    if (bCanvas == m_bCanvas) return false;                // 20261104 ZJH 已是它
    (bCanvas ? m_pBtnCanvas : m_pBtnTrunk)->click();       // 20261104 ZJH 与人点同一条路
    return true;                                           // 20261104 ZJH 点到了
}

AsmTrunkRail::~AsmTrunkRail() = default;   // 20261103 ZJH 卡片挂在本部件下，随它一起删

// 20261103 ZJH 全量刷标题与卡片
void AsmTrunkRail::setCards(const QString& strTitle, const QVector<AsmTrunkCardRow>& vecCards) {
    m_pTitle->setChipText(strTitle);   // 20261103 ZJH 标题
    m_pTitle->setToolTip(strTitle);    // 20261103 ZJH 悬停看全文
    // 20261103 ZJH 种类与顺序没变：只改内容（不删不建）
    bool bSameShape = vecCards.size() == m_vecRows.size();   // 20261103 ZJH 张数一样
    for (qsizetype i = 0; bSameShape && i < vecCards.size(); ++i) bSameShape = vecCards.at(i).eCard == m_vecRows.at(i).eCard;   // 20261103 ZJH 逐张比种类
    if (!bSameShape) {                                       // 20261103 ZJH 变了：整列重建
        for (AsmTrunkCardFrame* p : m_vecFrames) {           // 20261103 ZJH 旧卡逐张摘掉
            m_pCardsLay->removeWidget(p);                    // 20261103 ZJH 先从布局里摘
            p->hide();                                       // 20261103 ZJH 藏起
            p->deleteLater();                                // 20261103 ZJH 推到下一拍删（可能正处在它自己的点击回调里）
        }
        m_vecFrames.clear();                                 // 20261103 ZJH 清空
        for (qsizetype i = 0; i < vecCards.size(); ++i) {    // 20261103 ZJH 逐张建
            const int nIndex = static_cast<int>(i);          // 20261103 ZJH 第几张
            auto* p = new AsmTrunkCardFrame([this, nIndex] { onCardClicked(nIndex); }, m_pCardsLay->parentWidget());   // 20261103 ZJH 点了按下标找
            m_pCardsLay->insertWidget(m_pCardsLay->count() - 1, p);   // 20261103 ZJH 插在弹簧之前
            m_vecFrames << p;                                // 20261103 ZJH 记下
        }
    }
    m_vecRows = vecCards;                                    // 20261103 ZJH 记下内容
    for (qsizetype i = 0; i < vecCards.size(); ++i) m_vecFrames.at(i)->setRow(vecCards.at(i));   // 20261103 ZJH 逐张换内容
    if (m_bHasSel && indexOf(m_eSel) < 0) m_bHasSel = false; // 20261103 ZJH 选中的那张没了：谁都不选
    syncSelection();                                         // 20261103 ZJH 选中框跟上
}

// 20261103 ZJH 程序化选中
void AsmTrunkRail::setSelected(AsmTrunkCard eCard) {
    m_bHasSel = indexOf(eCard) >= 0;   // 20261103 ZJH 有这张才算选中
    m_eSel = eCard;                    // 20261103 ZJH 记下
    syncSelection();                   // 20261103 ZJH 选中框跟上
}

// 20261103 ZJH 按步选中
void AsmTrunkRail::selectStep(AsmStep eStep) {
    if (m_bHasSel) {                                             // 20261103 ZJH 已选中一张
        const int nCur = indexOf(m_eSel);                        // 20261103 ZJH 它在第几
        if (nCur >= 0 && m_vecRows.at(nCur).eStep == eStep) return;   // 20261103 ZJH 它就属于这一步：留着（④ 点了复检卡不跳回求解卡）
    }
    for (const AsmTrunkCardRow& r : m_vecRows) {                 // 20261103 ZJH 找这一步的第一张
        if (r.eStep != eStep) continue;                          // 20261103 ZJH 不是这一步的
        setSelected(r.eCard);                                    // 20261103 ZJH 选它
        return;                                                  // 20261103 ZJH 选到了
    }
    m_bHasSel = false;   // 20261103 ZJH 这一步没有卡（⑥ 运行）：谁都不选
    syncSelection();     // 20261103 ZJH 选中框跟上
}

// 20261103 ZJH 一张卡被点：选中它、发出去
void AsmTrunkRail::onCardClicked(int nIndex) {
    if (nIndex < 0 || nIndex >= m_vecRows.size()) return;   // 20261103 ZJH 越界（重建中途）不理
    const AsmTrunkCardRow r = m_vecRows.at(nIndex);          // 20261103 ZJH 拷一份（发信号时宿主可能重刷卡片）
    setSelected(r.eCard);                                    // 20261103 ZJH 选中它
    emit cardClicked(r.eCard, r.eStep);                      // 20261103 ZJH 交给宿主去那一步
}

// 20261103 ZJH 各卡的选中框
void AsmTrunkRail::syncSelection() {
    for (qsizetype i = 0; i < m_vecFrames.size(); ++i) m_vecFrames.at(i)->setSelected(m_bHasSel && m_vecRows.value(i).eCard == m_eSel);   // 20261103 ZJH 只框选中的那张
}

// 20261103 ZJH 这张卡在第几
int AsmTrunkRail::indexOf(AsmTrunkCard eCard) const {
    for (qsizetype i = 0; i < m_vecRows.size(); ++i) {           // 20261103 ZJH 逐张看
        if (m_vecRows.at(i).eCard == eCard) return static_cast<int>(i);   // 20261103 ZJH 找到了
    }
    return -1;   // 20261103 ZJH 没有
}

// 20261103 ZJH 用例口子
QStringList AsmTrunkRail::cardTitles() const {
    QStringList lst;                                         // 20261103 ZJH 结果
    for (const AsmTrunkCardRow& r : m_vecRows) lst << r.strTitle;   // 20261103 ZJH 逐张收卡名
    return lst;                                              // 20261103 ZJH 交回
}
QString AsmTrunkRail::cardSub(AsmTrunkCard eCard) const {
    const int n = indexOf(eCard);                            // 20261103 ZJH 第几张
    return n >= 0 ? m_vecRows.at(n).strSub : QString();      // 20261103 ZJH 没有交回空
}
QString AsmTrunkRail::cardTip(AsmTrunkCard eCard) const {
    const int n = indexOf(eCard);                            // 20261103 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->toolTip() : QString();   // 20261103 ZJH 没有交回空
}
AsmStepState AsmTrunkRail::cardState(AsmTrunkCard eCard) const {
    const int n = indexOf(eCard);                            // 20261103 ZJH 第几张
    return n >= 0 ? m_vecRows.at(n).eState : AsmStepState::Todo;   // 20261103 ZJH 没有按没做
}
bool AsmTrunkRail::pressCard(AsmTrunkCard eCard) {
    const int n = indexOf(eCard);                            // 20261103 ZJH 第几张
    if (n < 0) return false;                                 // 20261103 ZJH 没有这张
    onCardClicked(n);                                        // 20261103 ZJH 与鼠标点同一条路（mousePressEvent 也只调它）
    return true;                                             // 20261103 ZJH 点到了
}
QString AsmTrunkRail::titleText() const { return m_pTitle->chipText(); }   // 20261103 ZJH 标题全文

}  // namespace quartz::ui
