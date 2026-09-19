// 20260919 ZJH 「建模」页：见 ModelPage.h 头注
#include "ModelPage.h"

#include "Theme.h"

#include <QFont>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20260919 ZJH 五行是固定的（modelSteps 永远返回五步，含「不适用」那一档）。
// 与 ModelSetup.cpp 的步骤数对死——那边加一步而这里没跟上，多出来的一步会被静默丢掉
constexpr int kRowCount = 5;
}   // namespace

ModelPage::ModelPage(QWidget* pParent) : QWidget(pParent) {
    auto* pOuter = new QVBoxLayout(this);
    pOuter->setContentsMargins(10, 10, 10, 10);
    pOuter->setSpacing(8);

    auto* pTitle = new QLabel(QStringLiteral("按这五步做一个模板"), this);
    QFont fTitle = pTitle->font();
    fTitle.setBold(true);
    pTitle->setFont(fTitle);
    pOuter->addWidget(pTitle);

    // 20260919 ZJH 每一步占**两行**：上行「圆点 + 标签 + 去做」，下行整条是那句说明。
    // 第一版把说明与标签并排放在同一行，实测（09-19 一次性驱动程序的截图）在这条 330~460 px 宽的侧栏里
    // 被挤成一条竖缝——「在图上把要找的那个」四个字一行、后面全截掉。说明是这一页真正在传达信息的东西，
    // 宁可多占一行高度也不能让它只剩两个字
    auto* pGrid = new QGridLayout();
    pGrid->setContentsMargins(0, 0, 0, 0);
    pGrid->setHorizontalSpacing(8);
    pGrid->setVerticalSpacing(2);
    pGrid->setColumnStretch(1, 1);   // 标签列吃掉多余宽度，按钮贴右
    for (int i = 0; i < kRowCount; ++i) {
        Row& r = m_arrRows[i];
        r.pDot = new QLabel(QStringLiteral("●"), this);
        r.pDot->setAlignment(Qt::AlignTop | Qt::AlignHCenter);
        r.pLabel = new QLabel(this);
        QFont f = r.pLabel->font();
        f.setBold(true);
        r.pLabel->setFont(f);
        r.pWhy = new QLabel(this);
        r.pWhy->setWordWrap(true);
        // 20260919 ZJH 说明文字一律 PlainText：里头会带方案里来的节点名与参考图路径（不完全可控），
        // 与三处 chip 的既有防御同一个理由
        r.pWhy->setTextFormat(Qt::PlainText);
        r.pGo = new QPushButton(QStringLiteral("去做"), this);
        r.pGo->setFixedWidth(64);
        // 20260919 ZJH 按钮在构造时就把信号接好，按行下标固定 —— setSteps 里只改文字与可用性，
        // 不重连。每次刷新都 connect 一次的话，一次点击会发出 N 份信号（改过 N 次就跑 N 遍训练）
        const int nIdx = i;
        connect(r.pGo, &QPushButton::clicked, this, [this, nIdx] {
            if (nIdx < m_vecKeys.size()) emit stepActionRequested(m_vecKeys.at(nIdx));
        });
        const int nTop = i * 2;
        pGrid->addWidget(r.pDot, nTop, 0);
        pGrid->addWidget(r.pLabel, nTop, 1);
        pGrid->addWidget(r.pGo, nTop, 2);
        // 说明从标签那一列起、横跨到按钮列：与标签左对齐，圆点那一列留白当缩进
        pGrid->addWidget(r.pWhy, nTop + 1, 1, 1, 2);
        // 20260919 ZJH 步与步之间留一点空。没有它五步会糊成一片，用户分不清哪句说明属于哪一步
        pGrid->setRowMinimumHeight(nTop + 1, 18);
    }
    pOuter->addLayout(pGrid);

    // ---- 自动建议 ----
    m_pBtnSuggest = new QPushButton(QStringLiteral("自动建议模型区"), this);
    m_pBtnSuggest->setToolTip(QStringLiteral("让软件先猜一个框（按图上最显著的那一块）。猜完可以直接拖着改；"
                                             "猜不出来会明说，不会给一个凑合的框"));
    connect(m_pBtnSuggest, &QPushButton::clicked, this, &ModelPage::suggestRequested);
    pOuter->addWidget(m_pBtnSuggest);

    m_pSuggestMsg = new QLabel(this);
    m_pSuggestMsg->setWordWrap(true);
    m_pSuggestMsg->setTextFormat(Qt::PlainText);
    pOuter->addWidget(m_pSuggestMsg);

    pOuter->addStretch(1);

    // ---- 完成建模 ----
    // 20260919 ZJH 对标康耐视 PatMax 的那颗 OK：**没有单独的训练按钮**。
    // 按下去 = 存参考图 + 建模 + 自动跑一遍。此前这是"点训练、再点检视看看、再点试跑"三步
    m_pBtnCommit = new QPushButton(QStringLiteral("完成建模"), this);
    m_pBtnCommit->setMinimumHeight(34);
    m_pBtnCommit->setToolTip(QStringLiteral("把当前工作图存成参考图、按模型区建模，并立刻跑一遍看效果"));
    connect(m_pBtnCommit, &QPushButton::clicked, this, &ModelPage::commitRequested);
    pOuter->addWidget(m_pBtnCommit);
}

void ModelPage::setSteps(const QVector<ModelStep>& vecSteps, bool bBusy) {
    const ThemeTokens& t = Theme::instance().tokens();
    m_vecKeys.clear();
    for (int i = 0; i < kRowCount; ++i) {
        Row& r = m_arrRows[i];
        if (i >= vecSteps.size()) {
            // 20260919 ZJH 喂进来的步数少于五（不该发生，但方案坏了也不能让这一页崩）：多余的行整行藏起来
            r.pDot->hide(); r.pLabel->hide(); r.pWhy->hide(); r.pGo->hide();
            m_vecKeys.push_back(QString());
            continue;
        }
        const ModelStep& st = vecSteps.at(i);
        m_vecKeys.push_back(st.strKey);
        r.pDot->show(); r.pLabel->show(); r.pWhy->show();
        r.pLabel->setText(st.strLabel);
        r.pWhy->setText(st.strWhy);

        // 20260919 ZJH 颜色只有三档，对应用户此刻要做的判断：
        //   绿 = 这一步过了，不用管；高亮色 = 拦路虎，现在就该点它；灰 = 可选或不适用，看心情。
        // 20260919 ZJH 文案里**不写具体颜色名**：主题一换（Dark/Light）accent 就不是同一个颜色了，
        // 写死「橙色」会变成一句对不上的话。按钮那句提示同理，说的是「带高亮圆点的那几行」
        QColor colDot = t.colorTextDim;
        switch (st.state) {
            case ModelStepState::Done:     colDot = t.colorOk; break;
            case ModelStepState::Todo:     colDot = t.colorAccent; break;
            case ModelStepState::Optional: colDot = t.colorTextDim; break;
            case ModelStepState::NotApply: colDot = t.colorTextDim; break;
        }
        r.pDot->setStyleSheet(QStringLiteral("color:%1;").arg(colDot.name()));
        r.pWhy->setStyleSheet(QStringLiteral("color:%1;").arg(t.colorTextDim.name()));

        // 「不适用」那一步没有可做的事，按钮整个藏掉（禁用会让人一直想去点它）
        r.pGo->setVisible(st.state != ModelStepState::NotApply);
        r.pGo->setEnabled(!bBusy);
        // 20260919 ZJH 已完成的那几步按钮文字换成「重做」：它仍然可点（重新框一次是常事），
        // 但要让用户知道点下去是覆盖，不是继续
        r.pGo->setText(st.state == ModelStepState::Done ? QStringLiteral("重做") : QStringLiteral("去做"));
    }

    const bool bCanCommit = canCommitModel(vecSteps);
    m_pBtnCommit->setEnabled(bCanCommit && !bBusy);
    // 20260919 ZJH 禁用的按钮必须说明**为什么**禁。一颗灰着的按钮不告诉人原因，
    // 用户只会反复点它然后以为软件卡了
    m_pBtnCommit->setToolTip(bCanCommit
        ? QStringLiteral("把当前工作图存成参考图、按模型区建模，并立刻跑一遍看效果")
        : QStringLiteral("上面还有没做完的步骤（带高亮圆点的那几行）"));
    m_pBtnSuggest->setEnabled(!bBusy);
}

void ModelPage::setSuggestText(const QString& strText, bool bError) {
    const ThemeTokens& t = Theme::instance().tokens();
    m_pSuggestMsg->setText(strText);
    m_pSuggestMsg->setStyleSheet(QStringLiteral("color:%1;").arg((bError ? t.colorNg : t.colorTextDim).name()));
}

}   // namespace quartz::ui
