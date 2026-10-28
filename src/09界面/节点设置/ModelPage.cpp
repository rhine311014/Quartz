// 20260919 ZJH 「建模」页：见 ModelPage.h 头注
#include "ModelPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "DotIcon.h"   // 20261028 ZJH P3-b2 评审：实心状态圆点

#include "Theme.h"

#include <QFont>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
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
    pOuter->setContentsMargins(uniformMargins(uiTokens().nSpace3));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(10, 10, 10, 10)
    pOuter->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(8)

    auto* pTitle = new QLabel(tr("按这五步做一个模板"), this);
    QFont fTitle = pTitle->font();
    fTitle.setBold(true);
    pTitle->setFont(fTitle);
    pOuter->addWidget(pTitle);

    // 20260920 ZJH 多模板清单（用户 09-20「把多模板一起做进来」）。摆在五步**之前**：
    // 五步作用在"当前这一份模板"上，所以"是哪一份"必须先答得出来。
    // 单模板（清单为空）时整块隐藏，这一页与 09-19 那版逐字相同——绝大多数节点只有一份模板，
    // 不该为了一个少数场景让所有人多看一块空白
    m_pTplBox = new QWidget(this);
    {
        auto* pBox = new QVBoxLayout(m_pTplBox);
        pBox->setContentsMargins(0, 0, 0, uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 0, 0, 6)
        pBox->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
        auto* pTplTitle = new QLabel(tr("模板清单（一个节点可以挂多份）"), m_pTplBox);
        QFont fTpl = pTplTitle->font();
        fTpl.setBold(true);
        pTplTitle->setFont(fTpl);
        pBox->addWidget(pTplTitle);

        m_pTplList = new QListWidget(m_pTplBox);
        // 20260920 ZJH 高度给死四行左右：清单在这条侧栏里不该无限长高把下面五步挤出屏幕。
        // 超过就滚动——多模板的常见规模是 2~5 份，滚动条极少出现
        m_pTplList->setMaximumHeight(110);
        // 20260920 ZJH 名字来自方案（用户自己敲的），一律按纯文本摆。与本页说明文字同一条理由
        m_pTplList->setTextElideMode(Qt::ElideMiddle);
        pBox->addWidget(m_pTplList);

        auto* pBtns = new QHBoxLayout();
        pBtns->setContentsMargins(0, 0, 0, 0);
        pBtns->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
        m_pTplAdd = new QPushButton(tr("新增"), m_pTplBox);
        m_pTplRename = new QPushButton(tr("重命名"), m_pTplBox);
        m_pTplRemove = new QPushButton(tr("删除"), m_pTplBox);
        setButtonTone(m_pTplRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删模板不可轻点——红描边红字（悬停红底白字）
        pBtns->addWidget(m_pTplAdd);
        pBtns->addWidget(m_pTplRename);
        pBtns->addWidget(m_pTplRemove);
        pBtns->addStretch(1);
        pBox->addLayout(pBtns);

        connect(m_pTplAdd, &QPushButton::clicked, this, [this] { emit templateAddRequested(); });
        connect(m_pTplRename, &QPushButton::clicked, this,
                [this] { if (m_pTplList->currentRow() >= 0) emit templateRenameRequested(m_pTplList->currentRow()); });
        connect(m_pTplRemove, &QPushButton::clicked, this,
                [this] { if (m_pTplList->currentRow() >= 0) emit templateRemoveRequested(m_pTplList->currentRow()); });
        // 20260920 ZJH 这两条都要挡住重填期：addItem / setCheckState 都会触发它们，
        // 不挡的话一次刷新等于用户逐项点了一遍（每一项各写一次参数、各过一遍重训判据）
        connect(m_pTplList, &QListWidget::currentRowChanged, this, [this](int nRow) {
            if (m_bTplFilling || nRow < 0) return;
            emit templateSelected(nRow);
        });
        connect(m_pTplList, &QListWidget::itemChanged, this, [this](QListWidgetItem* pItem) {
            if (m_bTplFilling || !pItem) return;
            emit templateToggled(m_pTplList->row(pItem), pItem->checkState() == Qt::Checked);
        });
    }
    m_pTplBox->setVisible(false);   // 默认不显示；setTemplates 才决定露不露面
    pOuter->addWidget(m_pTplBox);

    // 20260919 ZJH 每一步占**两行**：上行「圆点 + 标签 + 去做」，下行整条是那句说明。
    // 第一版把说明与标签并排放在同一行，实测（09-19 一次性驱动程序的截图）在这条 330~460 px 宽的侧栏里
    // 被挤成一条竖缝——「在图上把要找的那个」四个字一行、后面全截掉。说明是这一页真正在传达信息的东西，
    // 宁可多占一行高度也不能让它只剩两个字
    auto* pGrid = new QGridLayout();
    pGrid->setContentsMargins(0, 0, 0, 0);
    pGrid->setHorizontalSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setHorizontalSpacing(8)
    pGrid->setVerticalSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setVerticalSpacing(2)
    pGrid->setColumnStretch(1, 1);   // 标签列吃掉多余宽度，按钮贴右
    for (int i = 0; i < kRowCount; ++i) {
        Row& r = m_arrRows[i];
        r.pDot = new QLabel(this);                              // 20261028 ZJH P3-b：放实心点图标（原 ● 字），setSteps 按状态着色
        r.pDot->setFixedSize(14, 14);                           // 20261028 ZJH 固定方块：不随字体撑大
        r.pDot->setAlignment(Qt::AlignCenter);                  // 20261028 ZJH P3-e 评审：14 px 方块里居中（原顶对齐，点比标签文字中线高 4–5 px）
        r.pLabel = new QLabel(this);
        QFont f = r.pLabel->font();
        f.setBold(true);
        r.pLabel->setFont(f);
        r.pWhy = new QLabel(this);
        r.pWhy->setWordWrap(true);
        // 20260919 ZJH 说明文字一律 PlainText：里头会带方案里来的节点名与参考图路径（不完全可控），
        // 与三处 chip 的既有防御同一个理由
        r.pWhy->setTextFormat(Qt::PlainText);
        r.pGo = new QPushButton(tr("去做"), this);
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
    m_pBtnSuggest = new QPushButton(tr("自动建议模型区"), this);
    m_pBtnSuggest->setToolTip(tr("让软件先猜一个框（按图上最显著的那一块）。猜完可以直接拖着改；"
                                             "猜不出来会明说，不会给一个凑合的框"));
    connect(m_pBtnSuggest, &QPushButton::clicked, this, &ModelPage::suggestRequested);
    pOuter->addWidget(m_pBtnSuggest);

    // 20260919 ZJH 按钮措辞把适用范围写在脸上：合成模型只适合基准标记这类**标准件**。
    // 真实零件的轮廓永远与图纸有出入（倒角、毛刺、铸造圆角），拿理想形状去匹实物会在分数上吃亏——
    // 这句限度写在按钮上比写进帮助文档管用
    m_pBtnShape = new QPushButton(tr("用标准形状建模（Mark 点）"), this);
    m_pBtnShape->setToolTip(tr("手边还没样品时用：按圆/方/十字/圆环合成一张图直接建模。"
                                           "只适合基准标记这类标准件——真实零件请用实拍图"));
    connect(m_pBtnShape, &QPushButton::clicked, this, &ModelPage::standardShapeRequested);
    pOuter->addWidget(m_pBtnShape);

    // ---- 存 / 装模板（创科的模板列表、奥普特的模板编辑页、大恒的示教部件，三家都有）----
    // 20260919 ZJH 摆成一行两颗：它们是一对相反的动作，分开两行会让人以为是两件不相干的事
    auto* pIoRow = new QHBoxLayout();
    pIoRow->setContentsMargins(0, 0, 0, 0);
    pIoRow->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pBtnExport = new QPushButton(tr("存模板…"), this);
    m_pBtnExport->setToolTip(tr("把这个节点的模板（参考图 + 模型区 + 掩模 + 建模参数）"
                                            "存成一个文件夹，换节点换方案能直接装上"));
    m_pBtnImport = new QPushButton(tr("装模板…"), this);
    m_pBtnImport->setToolTip(tr("从一个模板文件夹装到这个节点。查找参数与判定上下限不会被覆盖——"
                                            "那是这个工位自己的事"));
    connect(m_pBtnExport, &QPushButton::clicked, this, &ModelPage::exportRequested);
    connect(m_pBtnImport, &QPushButton::clicked, this, &ModelPage::importRequested);
    pIoRow->addWidget(m_pBtnExport);
    pIoRow->addWidget(m_pBtnImport);
    pOuter->addLayout(pIoRow);

    m_pSuggestMsg = new QLabel(this);
    m_pSuggestMsg->setWordWrap(true);
    m_pSuggestMsg->setTextFormat(Qt::PlainText);
    pOuter->addWidget(m_pSuggestMsg);

    // ---- 模型区体检 ----
    // 20260919 ZJH 大恒 GxCtrlSys 的示教部件里用"区域内外平均灰度差"判这块能不能用；我们在它之上再量
    // 边缘占比——形状匹配匹的是梯度，一块与背景灰度差很大却内部平坦的区域照样建不出好模型。
    // 摆在这里而不是等训练完看点数：训一张 20 MP 要几秒，而"框错地方"在框完那一刻就已经定了
    m_pHealthMsg = new QLabel(this);
    m_pHealthMsg->setWordWrap(true);
    m_pHealthMsg->setTextFormat(Qt::PlainText);
    pOuter->addWidget(m_pHealthMsg);

    pOuter->addStretch(1);

    // ---- 完成建模 ----
    // 20260919 ZJH 对标康耐视 PatMax 的那颗 OK：**没有单独的训练按钮**。
    // 按下去 = 存参考图 + 建模 + 自动跑一遍。此前这是"点训练、再点检视看看、再点试跑"三步
    m_pBtnCommit = new QPushButton(tr("完成建模"), this);
    m_pBtnCommit->setMinimumHeight(34);
    m_pBtnCommit->setToolTip(tr("把当前工作图存成参考图、按模型区建模，并立刻跑一遍看效果"));
    connect(m_pBtnCommit, &QPushButton::clicked, this, &ModelPage::commitRequested);
    pOuter->addWidget(m_pBtnCommit);

    // 20261028 ZJH P3-e：圆点是按颜色烘好的位图，切主题不会自己换——按各行记下的令牌重画一遍
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        for (Row& r : m_arrRows) paintDot(r);   // 20261028 ZJH 五行都画（藏着的行画了也无妨，露出来时颜色就是对的）
    });
}

// 20261028 ZJH P3-e：按这一行记下的令牌取当前主题的颜色，画实心圆点；按标签所在屏的缩放比渲染
void ModelPage::paintDot(Row& r) {
    if (!r.pDot || !r.pDotTone) return;   // 20261028 ZJH 还没建好的行不画
    const QColor colDot = Theme::instance().tokens().*(r.pDotTone);   // 20261028 ZJH 此刻主题里这个令牌的颜色
    // 20261028 ZJH dotIcon 画的是 12×12 图里直径 10 的圆：按 12 原尺寸取（要 10×10 会整张缩到 10/12，圆只剩 8 px 多），带标签所在屏的缩放比
    r.pDot->setPixmap(dotIcon(colDot, r.pDot->devicePixelRatioF()).pixmap(QSize(12, 12), r.pDot->devicePixelRatioF()));
}

// 20260920 ZJH 多模板清单的重填。三条纪律，每一条都对应一种实测会发生的错：
//   · **全程挡住信号**（m_bTplFilling）。QListWidget 在 addItem 与 setCheckState 时都发 itemChanged，
//     currentRow 也会在清空时跳到 -1 再跳回来——不挡的话"刷新一次"会被上层当成
//     "用户逐项改了一遍勾选 + 换了几次选中项"，每一次都写一遍参数；
//   · **内容没变就不重建**。重建会让列表滚动位置与编辑焦点丢失，而这个函数在每次参数变动后都被调到；
//   · **按钮可用性跟着选中项走**：没有选中项时「重命名」「删除」必须灰掉，否则点下去是一条 -1 下标。
void ModelPage::setTemplates(const QStringList& lstNames, const QVector<bool>& vecOn, int nCurrent, bool bVisible) {
    m_pTplBox->setVisible(bVisible);
    if (!bVisible) return;

    // 20260920 ZJH 先看内容是不是真的变了。名字、勾选状态、条数三者一致就只调选中项，不动列表
    bool bSame = m_pTplList->count() == lstNames.size() && vecOn.size() == lstNames.size();
    for (int i = 0; bSame && i < lstNames.size(); ++i) {
        const QListWidgetItem* pIt = m_pTplList->item(i);
        if (!pIt) { bSame = false; break; }
        if (pIt->text() != lstNames.at(i)) bSame = false;
        else if ((pIt->checkState() == Qt::Checked) != vecOn.at(i)) bSame = false;
    }

    m_bTplFilling = true;
    if (!bSame) {
        m_pTplList->clear();
        for (int i = 0; i < lstNames.size(); ++i) {
            auto* pItem = new QListWidgetItem(lstNames.at(i), m_pTplList);
            pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
            // 20260920 ZJH vecOn 可能比 lstNames 短（上游拼错）——越界取值在 Debug 版 Qt 是一个模态断言框、
            // 进程当场静默挂住（本项目已有同款教训）。短了就按启用处理，界面照常可用
            pItem->setCheckState(i < vecOn.size() && !vecOn.at(i) ? Qt::Unchecked : Qt::Checked);
        }
    }
    if (nCurrent >= 0 && nCurrent < m_pTplList->count()) m_pTplList->setCurrentRow(nCurrent);
    m_bTplFilling = false;

    const bool bHasSel = m_pTplList->currentRow() >= 0;
    m_pTplRename->setEnabled(bHasSel);
    m_pTplRemove->setEnabled(bHasSel);
}

void ModelPage::setSteps(const QVector<ModelStep>& vecSteps, bool bBusy) {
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
        // 20261028 ZJH P3-e：记的是令牌（不是颜色），切主题时 paintDot 按新主题重画
        r.pDotTone = &ThemeTokens::colorTextDim;   // 20261028 ZJH 缺省：次要字色
        switch (st.state) {
            case ModelStepState::Done:     r.pDotTone = &ThemeTokens::colorOkText; break;   // 20261028 ZJH 做完：OK 字色
            case ModelStepState::Todo:     r.pDotTone = &ThemeTokens::colorAccent; break;   // 20261028 ZJH 待做：强调色（拦路虎，现在就该点它）
            case ModelStepState::Optional: r.pDotTone = &ThemeTokens::colorTextDim; break;  // 20261028 ZJH 可选：次要字色
            case ModelStepState::NotApply: r.pDotTone = &ThemeTokens::colorTextDim; break;  // 20261028 ZJH 不适用：次要字色
        }
        // 20261028 ZJH P3-b：实心点按状态色画（原 ● 字的样式表字色）。
        // 评审：Lucide 的 circle-dot 是空心环带点，不是原来的实心 ●——改用实心圆点 dotIcon（RailBar / 工具库同一种）
        paintDot(r);
        bindThemedColor(r.pWhy, &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）

        // 「不适用」那一步没有可做的事，按钮整个藏掉（禁用会让人一直想去点它）
        r.pGo->setVisible(st.state != ModelStepState::NotApply);
        r.pGo->setEnabled(!bBusy);
        // 20260919 ZJH 已完成的那几步按钮文字换成「重做」：它仍然可点（重新框一次是常事），
        // 但要让用户知道点下去是覆盖，不是继续
        r.pGo->setText(st.state == ModelStepState::Done ? tr("重做") : tr("去做"));
    }

    const bool bCanCommit = canCommitModel(vecSteps);
    m_pBtnCommit->setEnabled(bCanCommit && !bBusy);
    // 20260919 ZJH 已经有模型了 → 这颗按钮不是"还要按的一步"，而是"想换一张底图重建"的出口。
    // 文字跟着变，免得用户框完之后还在盯着一颗写着「完成建模」的按钮，以为自己没做完
    bool bHasModel = false;
    for (const ModelStep& st : vecSteps) {
        if (st.strKey == QLatin1String("commit") && st.state == ModelStepState::Done) bHasModel = true;
    }
    m_pBtnCommit->setText(bHasModel ? tr("用当前图重新建模") : tr("完成建模"));
    // 20260919 ZJH 禁用的按钮必须说明**为什么**禁。一颗灰着的按钮不告诉人原因，
    // 用户只会反复点它然后以为软件卡了
    m_pBtnCommit->setToolTip(bCanCommit
        ? tr("把当前工作图存成参考图、按模型区建模，并立刻跑一遍看效果")
        : tr("上面还有没做完的步骤（带高亮圆点的那几行）"));
    m_pBtnSuggest->setEnabled(!bBusy);
    m_pBtnShape->setEnabled(!bBusy);
    // 20260919 ZJH 没建过模就没有可存的：按钮灰着并在提示里说原因。装载不受此限——
    // "这个节点还没模板"正是最想装一份进来的时候
    m_pBtnExport->setEnabled(bHasModel && !bBusy);
    m_pBtnExport->setToolTip(bHasModel
        ? tr("把这个节点的模板（参考图 + 模型区 + 掩模 + 建模参数）存成一个文件夹")
        : tr("还没建过模，没有可存的模板"));
    m_pBtnImport->setEnabled(!bBusy);
}

void ModelPage::setHealthText(const QString& strText, bool bWarn) {
    m_pHealthMsg->setText(strText);
    // 20260919 ZJH 只有"这块多半做不出好模型"才标红。能建但有讲究的那几种（比如反差偏小）用暗色说一句就行——
    // 见红就慌会让用户把本来够用的框反复改
    bindThemedColor(m_pHealthMsg, bWarn ? &ThemeTokens::colorNgText : &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
}

void ModelPage::setSuggestText(const QString& strText, bool bError) {
    m_pSuggestMsg->setText(strText);
    bindThemedColor(m_pSuggestMsg, bError ? &ThemeTokens::colorNgText : &ThemeTokens::colorTextDim);   // 20261028 ZJH P3-e：登记成跟主题的行内样式（审核 V18）
}

}   // namespace quartz::ui
