// 20261104 ZJH P5-3 ④ 闭环试对的关键参数卡（见头文件）
#include "AsmKeyParams.h"

#include "ElidedChip.h"    // 参数行：会让路（放不下省略，悬停看全文）
#include "Theme.h"         // 主题色令牌
#include "ThemedStyle.h"   // 跟主题的行内样式
#include "UiMetrics.h"     // 边距 / 间隔刻度令牌

#include <QCoreApplication>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
#include <functional>

namespace quartz::ui {

namespace {

constexpr int kCardWidth = 168;   // 20261104 ZJH 卡宽（评审：最多五张一排约 880 px——窗口 1600 宽时中间七列约 900 px，放得下不出横向滚动条）
constexpr int kMaxLines = 3;      // 20261104 ZJH 一张卡最多几行参数（多了在节点里看）

}  // namespace

// 20261104 ZJH 一张关键参数卡：节点名、三行参数、「打开」
class AsmKeyParamFrame : public QFrame {
public:
    // 20261104 ZJH 构造：建各行；点「打开」交给卡排
    AsmKeyParamFrame(std::function<void()> fnOpen, QWidget* pParent) : QFrame(pParent), m_fnOpen(std::move(fnOpen)) {
        setObjectName(QStringLiteral("asmKeyCard"));   // 20261104 ZJH 样式表按名字选中（裸类名选择器不命中）
        setFixedWidth(kCardWidth);                      // 20261104 ZJH 定宽
        auto* pV = new QVBoxLayout(this);               // 20261104 ZJH 竖排
        pV->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261104 ZJH 内边距
        pV->setSpacing(uiTokens().nSpace1);             // 20261104 ZJH 行距
        m_pTitle = new QLabel(this);                    // 20261104 ZJH 节点名
        QFont f = m_pTitle->font();                     // 20261104 ZJH 加粗
        f.setBold(true);                                // 20261104 ZJH 加粗
        m_pTitle->setFont(f);                           // 20261104 ZJH 设回去
        pV->addWidget(m_pTitle);                        // 20261104 ZJH 第一行
        for (int k = 0; k < kMaxLines; ++k) {           // 20261104 ZJH 参数行（不够的藏）
            auto* pLine = new ElidedChip(this);         // 20261104 ZJH 一行参数
            pV->addWidget(pLine);                       // 20261104 ZJH 接在下面
            m_vecLines << pLine;                        // 20261104 ZJH 记下
        }
        pV->addStretch(1);                              // 20261104 ZJH 按钮压到底
        m_pOpen = new QPushButton(QCoreApplication::translate("AsmKeyParams", "打开"), this);   // 20261104 ZJH 进这个节点的工作区
        m_pOpen->setObjectName(QStringLiteral("asmKeyOpen"));   // 20261104 ZJH 用例按名字找
        m_pOpen->setToolTip(QCoreApplication::translate("AsmKeyParams", "中间换成这个节点的工作区（参数在那里改，改了就生效；左上「返回对位」回来）"));
        connect(m_pOpen, &QPushButton::clicked, this, [this] {   // 20261104 ZJH 点了交给卡排
            if (m_fnOpen) m_fnOpen();
        });
        pV->addWidget(m_pOpen);                         // 20261104 ZJH 最后一行
        // 20261104 ZJH 外框：1 px 边框色（跟主题）
        bindThemedStyle(this, [](const ThemeTokens& t) {
            return QStringLiteral("#asmKeyCard{border:1px solid %1;border-radius:%2px;background:%3;}")   // i18n: skip（样式）
                .arg(t.colorBorder.name())
                .arg(t.nRadiusPx)
                .arg(t.colorPanel.name());
        });
    }
    // 20261104 ZJH 换内容
    void setRow(const AsmKeyParamRow& r) {
        m_pTitle->setText(r.strTitle);                  // 20261104 ZJH 节点名
        setToolTip(r.strTip);                           // 20261104 ZJH 悬停说这个节点做什么
        QStringList lst = r.lstLines;                   // 20261104 ZJH 参数行
        if (lst.isEmpty()) lst << QCoreApplication::translate("AsmKeyParams", "参数在节点里看");   // 20261104 ZJH 没取到：指路
        for (int k = 0; k < m_vecLines.size(); ++k) {   // 20261104 ZJH 逐行
            const bool bHave = k < lst.size();          // 20261104 ZJH 这一行有字
            m_vecLines.at(k)->setVisible(bHave);        // 20261104 ZJH 没字的藏
            m_vecLines.at(k)->setChipText(bHave ? lst.at(k) : QString());   // 20261104 ZJH 写上
            m_vecLines.at(k)->setToolTip(bHave ? lst.at(k) : QString());    // 20261104 ZJH 悬停看全文
        }
        m_strText = lst.mid(0, m_vecLines.size()).join(QLatin1Char('\n'));   // 20261104 ZJH 用例读的那一份
    }
    QString text() const { return m_strText; }          // 20261104 ZJH 参数行（换行连起来）
    QPushButton* openButton() const { return m_pOpen; } // 20261104 ZJH 「打开」

private:
    std::function<void()> m_fnOpen;       // 20261104 ZJH 点了「打开」
    QLabel* m_pTitle = nullptr;           // 20261104 ZJH 节点名
    QVector<ElidedChip*> m_vecLines;      // 20261104 ZJH 参数行
    QPushButton* m_pOpen = nullptr;       // 20261104 ZJH 打开
    QString m_strText;                    // 20261104 ZJH 此刻的参数行
};

// 20261104 ZJH 建横排（卡片靠左）
AsmKeyParams::AsmKeyParams(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("asmKeyParams"));   // 20261104 ZJH 用例 / 截图按名字找
    m_pLay = new QHBoxLayout(this);                  // 20261104 ZJH 横排
    m_pLay->setContentsMargins(0, 0, 0, 0);          // 20261104 ZJH 不留边
    m_pLay->setSpacing(uiTokens().nSpace2);          // 20261104 ZJH 卡片之间
    m_pLay->addStretch(1);                           // 20261104 ZJH 卡片靠左（新卡插在弹簧之前）
}

AsmKeyParams::~AsmKeyParams() = default;   // 20261104 ZJH 卡片挂在本部件下，随它一起删

// 20261104 ZJH 全量刷（见头文件）
void AsmKeyParams::setCards(const QVector<AsmKeyParamRow>& vecCards) {
    bool bSame = vecCards.size() == m_vecRows.size();   // 20261104 ZJH 张数一样
    for (qsizetype i = 0; bSame && i < vecCards.size(); ++i) bSame = vecCards.at(i).strNode == m_vecRows.at(i).strNode;   // 20261104 ZJH 逐张比节点
    if (!bSame) {                                       // 20261104 ZJH 变了：整排重建
        for (AsmKeyParamFrame* p : m_vecFrames) {       // 20261104 ZJH 旧卡逐张摘掉
            m_pLay->removeWidget(p);                    // 20261104 ZJH 先从布局里摘
            p->hide();                                  // 20261104 ZJH 藏起
            p->deleteLater();                           // 20261104 ZJH 推到下一拍删（可能正处在它自己的按钮回调里）
        }
        m_vecFrames.clear();                            // 20261104 ZJH 清账
        for (const AsmKeyParamRow& r : vecCards) {      // 20261104 ZJH 逐张建
            const QString strNode = r.strNode;          // 20261104 ZJH 按值捕获（卡排重建后也对）
            auto* p = new AsmKeyParamFrame([this, strNode] { emit openRequested(strNode); }, this);
            m_pLay->insertWidget(m_pLay->count() - 1, p);   // 20261104 ZJH 插在弹簧之前
            m_vecFrames << p;                               // 20261104 ZJH 记下
        }
    }
    m_vecRows = vecCards;                               // 20261104 ZJH 记下内容
    for (qsizetype i = 0; i < vecCards.size(); ++i) m_vecFrames.at(i)->setRow(vecCards.at(i));   // 20261104 ZJH 逐张换字
}

// 20261104 ZJH 这张卡在第几（没有 = -1）
int AsmKeyParams::indexOf(const QString& strNode) const {
    for (qsizetype i = 0; i < m_vecRows.size(); ++i) {                    // 20261104 ZJH 逐张比
        if (m_vecRows.at(i).strNode == strNode) return static_cast<int>(i);   // 20261104 ZJH 找到
    }
    return -1;   // 20261104 ZJH 没有
}

// 20261104 ZJH 用例口子：各卡的节点名
QStringList AsmKeyParams::nodes() const {
    QStringList lst;                                               // 20261104 ZJH 结果
    for (const AsmKeyParamRow& r : m_vecRows) lst << r.strNode;    // 20261104 ZJH 按显示顺序
    return lst;                                                    // 20261104 ZJH 交回
}

// 20261104 ZJH 用例口子：那张卡的参数行
QString AsmKeyParams::cardText(const QString& strNode) const {
    const int n = indexOf(strNode);                           // 20261104 ZJH 第几张
    return n >= 0 ? m_vecFrames.at(n)->text() : QString();    // 20261104 ZJH 交回参数行
}

// 20261104 ZJH 用例口子：点那张卡的「打开」
bool AsmKeyParams::pressOpen(const QString& strNode) {
    const int n = indexOf(strNode);           // 20261104 ZJH 第几张
    if (n < 0) return false;                  // 20261104 ZJH 没有
    m_vecFrames.at(n)->openButton()->click(); // 20261104 ZJH 与用户点同一条路
    return true;                              // 20261104 ZJH 点到了
}

}  // namespace quartz::ui
