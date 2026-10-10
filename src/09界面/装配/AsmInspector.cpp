// 20261011 ZJH Q2a-T8 检查器（见头文件）
#include "AsmInspector.h"
#include "AsmTrunk.h"       // trunkSteps：认主干节点（锁定标记）
#include "Theme.h"          // 主题令牌：语气色

#include <QCoreApplication>   // translate：自由函数里的表头
#include <QFont>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {

constexpr int kPollMs = 1000;   // 20261011 ZJH 上屏时看胶囊的周期（毫秒）：一轮是百毫秒到秒级，每秒看一次够了

// 20261011 ZJH 「color: #rrggbb;」一段样式
QString colorCss(const QColor& c) { return QStringLiteral("color:%1;").arg(c.name()); }   // i18n: skip（样式）

// 20261011 ZJH 语气 → 主题文字色（与阶段板同口径）
QColor toneColor(ResultTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 当前主题
    switch (eTone) {
    case ResultTone::Ok: return t.colorOkText;
    case ResultTone::Ng: return t.colorNgText;
    case ResultTone::Warn: return t.colorWarnText;
    case ResultTone::Dim: return t.colorTextDim;
    }
    return t.colorText;   // 20261011 ZJH 越界值：正文色
}

// 20261011 ZJH 一张「键 · 值」表（只读、不选中、列宽填完量一次——别用 ResizeToContents：逐项重摆是 O(n²)）
QTableWidget* makeTable(QWidget* pParent) {
    auto* p = new QTableWidget(0, 2, pParent);
    p->setHorizontalHeaderLabels({QCoreApplication::translate("AsmInspector", "项"), QCoreApplication::translate("AsmInspector", "值")});
    p->verticalHeader()->hide();
    p->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    p->horizontalHeader()->setStretchLastSection(true);
    p->setEditTriggers(QAbstractItemView::NoEditTriggers);
    p->setSelectionMode(QAbstractItemView::NoSelection);
    p->setFocusPolicy(Qt::NoFocus);
    p->setWordWrap(false);
    return p;
}

// 20261011 ZJH 一段小标题
QLabel* makeSection(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);
    QFont f = p->font();
    f.setBold(true);
    p->setFont(f);
    return p;
}

// 20261011 ZJH 折行标签（在滚动区里，不撑窗口）
QLabel* makeWrapLabel(QWidget* pParent) {
    auto* p = new QLabel(pParent);
    p->setWordWrap(true);
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);   // 20261011 ZJH 能复制（报问题时贴原因）
    return p;
}

}  // namespace

AsmInspector::AsmInspector(QWidget* pParent) : QWidget(pParent) {
    auto* pOuter = new QVBoxLayout(this);   // 20261011 ZJH 外层：整页放进滚动区（右栏窄、内容长）
    pOuter->setContentsMargins(0, 0, 0, 0);
    auto* pScroll = new QScrollArea(this);
    pScroll->setWidgetResizable(true);
    pScroll->setFrameShape(QFrame::NoFrame);
    pOuter->addWidget(pScroll);
    auto* pInner = new QWidget();
    auto* pV = new QVBoxLayout(pInner);
    pV->setContentsMargins(6, 6, 6, 6);
    pV->setSpacing(6);
    m_pHead = makeWrapLabel(pInner);      // 20261011 ZJH 抬头
    pV->addWidget(m_pHead);
    m_pTitle = makeWrapLabel(pInner);     // 20261011 ZJH 名称与锁定
    QFont f = m_pTitle->font();
    f.setBold(true);
    if (f.pointSizeF() > 0.0) f.setPointSizeF(f.pointSizeF() * 1.15);   // 20261011 ZJH 像素字号的字体 pointSizeF 是 -1：不放大
    m_pTitle->setFont(f);
    pV->addWidget(m_pTitle);
    m_pDesc = makeWrapLabel(pInner);      // 20261011 ZJH 实现说明
    pV->addWidget(m_pDesc);
    pV->addWidget(makeSection(tr("上次用的参数（在「参数」页改，改了就生效）"), pInner));
    m_pParams = makeTable(pInner);
    pV->addWidget(m_pParams);
    pV->addWidget(makeSection(tr("上次输入"), pInner));
    m_pInputs = makeTable(pInner);
    pV->addWidget(m_pInputs);
    pV->addWidget(makeSection(tr("上次输出"), pInner));
    m_pOutputs = makeTable(pInner);
    pV->addWidget(m_pOutputs);
    m_pExtra = makeWrapLabel(pInner);     // 20261011 ZJH 附加内容（判定的超限值、拍照逐位置）
    pV->addWidget(m_pExtra);
    m_pBtnReplay = new QPushButton(tr("用上次输入重放"), pInner);
    m_pBtnReplay->setToolTip(tr("用上次在生产轮里的输入、此刻的参数重算一次：不拍照、不动平台、不写引擎变量；变了的输出标出来"));
    connect(m_pBtnReplay, &QPushButton::clicked, this, &AsmInspector::onReplay);
    pV->addWidget(m_pBtnReplay);
    m_pReplayNote = makeWrapLabel(pInner);   // 20261011 ZJH 重放结论 / 不能重放的原因
    pV->addWidget(m_pReplayNote);
    m_pReplay = makeTable(pInner);           // 20261011 ZJH 重放的新输出
    m_pReplay->hide();
    pV->addWidget(m_pReplay);
    pV->addWidget(makeSection(tr("最近改动"), pInner));
    m_pAudit = makeWrapLabel(pInner);        // 20261011 ZJH 审计里这个节点的参数改动
    pV->addWidget(m_pAudit);
    pV->addStretch(1);
    pScroll->setWidget(pInner);
    m_pPoll = new QTimer(this);              // 20261011 ZJH 上屏时每秒看一次胶囊
    m_pPoll->setInterval(kPollMs);
    connect(m_pPoll, &QTimer::timeout, this, &AsmInspector::pollCapsule);
    refresh();                               // 20261011 ZJH 初始：没选工步
}

void AsmInspector::setHooks(const AssemblyHooks& hooks) {
    m_hooks = hooks;   // 20261011 ZJH 换上
    refresh();
}

void AsmInspector::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    if (strStation != m_strStation) m_strNode.clear();   // 20261011 ZJH 换工位：上一个工位的工步作废
    m_strStation = strStation;
    m_def = def;
    refresh();
}

void AsmInspector::setNode(const QString& strNode) {
    if (strNode == m_strNode) return;   // 20261011 ZJH 没变（编辑器选中信号可能重复发）
    m_strNode = strNode;
    refresh();
}

void AsmInspector::refresh() {
    // 20261011 ZJH 换了胶囊 / 工步：上一次的重放结果作废
    m_bReplayOk = false;
    m_lstChanged.clear();
    m_pReplay->hide();
    m_pReplayNote->clear();
    // 20261011 ZJH 名称与锁定、实现说明（不要胶囊也能给）
    bool bTrunk = false;   // 20261011 ZJH 是不是主干节点
    for (const assembly::AsmTrunkStep& st : assembly::trunkSteps(m_def)) {
        if (st.strNode == m_strNode) bTrunk = true;
    }
    if (m_strNode.isEmpty()) {
        m_pTitle->setText(tr("没选工步：点阶段板的卡片或流程清单的一行"));
        m_pDesc->clear();
    } else {
        m_pTitle->setText(bTrunk ? QStringLiteral("🔒 ") + m_strNode : m_strNode);   // i18n: skip（图标 + 节点名）
        m_pTitle->setToolTip(bTrunk ? tr("主干工步：锁定（结构由拍照位置表生成，只能改参数）") : QString());
        m_pDesc->setText(asmNodeDescription(m_strNode));
    }
    // 20261011 ZJH 胶囊
    m_bHave = !m_strNode.isEmpty() && m_hooks.fnCapsule && m_hooks.fnCapsule(m_strStation, m_strNode, &m_cap);
    if (!m_bHave) m_cap = assembly::AsmCapsule();
    m_nShownSeq = m_bHave ? m_cap.nRunSeq : 0;
    m_nShownTs = m_bHave ? m_cap.nTsMs : 0;
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 主题
    if (!m_hooks.fnCapsule) {
        m_pHead->setText(tr("检查器没接上组合根（无头或测试宿主）"));
        m_pHead->setStyleSheet(colorCss(t.colorWarnText));
    } else if (m_strNode.isEmpty()) {
        m_pHead->clear();
    } else if (!m_bHave) {
        m_pHead->setText(tr("这个工步还没在生产轮里跑过：按阶段板上的动作按钮跑一次"));
        m_pHead->setStyleSheet(colorCss(t.colorTextDim));
    } else {
        ResultTone eTone = ResultTone::Dim;   // 20261011 ZJH 抬头语气
        m_pHead->setText(asmCapsuleHead(m_cap, &eTone));
        m_pHead->setStyleSheet(colorCss(toneColor(eTone)));
    }
    refreshParams();
    fillTable(m_pInputs, asmFieldRows(m_cap.inputs));
    fillTable(m_pOutputs, asmFieldRows(m_cap.outputs));
    const QStringList lstExtra = m_bHave ? asmExtraLines(m_strNode, m_cap, m_def) : QStringList();   // 20261011 ZJH 附加内容
    m_pExtra->setText(lstExtra.join(QLatin1Char('\n')));
    m_pExtra->setVisible(!lstExtra.isEmpty());
    // 20261011 ZJH 重放按钮：有胶囊且能重放才亮；不能重放把原因写在下面
    m_pBtnReplay->setEnabled(m_bHave && m_cap.bReplayable && static_cast<bool>(m_hooks.fnReplay));
    if (m_bHave && !m_cap.bReplayable) {
        m_pReplayNote->setText(tr("不能重放：%1").arg(m_cap.strNoReplay));
        m_pReplayNote->setStyleSheet(colorCss(t.colorTextDim));
    }
    // 20261011 ZJH 最近改动（审计里这个节点的参数改动，最近 10 条）
    QStringList lstAudit;   // 20261011 ZJH 行
    if (!m_strNode.isEmpty() && m_hooks.fnAudit) lstAudit = asmAuditRows(m_hooks.fnAudit(m_strStation, m_strNode), m_strStation, m_strNode, 10);
    m_pAudit->setText(lstAudit.isEmpty() ? tr("（没有改动记录）") : lstAudit.join(QLatin1Char('\n')));
    m_pAudit->setStyleSheet(colorCss(lstAudit.isEmpty() ? t.colorTextDim : t.colorText));
}

void AsmInspector::refreshParams() {
    const abi::ParamSet now = (!m_strNode.isEmpty() && m_hooks.fnNodeParams) ? m_hooks.fnNodeParams(m_strStation, m_strNode) : abi::ParamSet();   // 20261011 ZJH 镜像
    m_vecParamRows = m_bHave ? asmParamRows(m_cap.params, now) : QVector<AsmFieldRow>();
    fillTable(m_pParams, m_vecParamRows);
}

void AsmInspector::onReplay() {
    if (!m_hooks.fnReplay || m_strNode.isEmpty()) return;   // 20261011 ZJH 没接上 / 没选（按钮本来就灰）
    refreshParams();                                          // 20261011 ZJH 参数镜像可能刚改过：参数表先跟上
    const assembly::AsmReplayResult r = m_hooks.fnReplay(m_strStation, m_strNode);   // 20261011 ZJH 重放
    const ThemeTokens& t = Theme::instance().tokens();       // 20261011 ZJH 主题
    m_bReplayOk = r.bOk;
    m_lstChanged = r.lstChanged;
    if (!r.bOk) {
        m_pReplayNote->setText(r.strWhy);                    // 20261011 ZJH 没成：原因
        m_pReplayNote->setStyleSheet(colorCss(t.colorNgText));
        m_pReplay->hide();
        return;
    }
    m_pReplayNote->setText(r.lstChanged.isEmpty() ? tr("与上次在线相比：没有差异")
                                                  : tr("与上次在线相比：变了 %1 项（标色的行）").arg(r.lstChanged.size()));
    m_pReplayNote->setStyleSheet(colorCss(r.lstChanged.isEmpty() ? t.colorOkText : t.colorWarnText));
    fillTable(m_pReplay, asmFieldRows(r.fields, r.lstChanged));
    m_pReplay->show();
}

void AsmInspector::pollCapsule() {
    if (m_strNode.isEmpty() || !m_hooks.fnCapsule) return;   // 20261011 ZJH 没选 / 没接上
    assembly::AsmCapsule cap;                                 // 20261011 ZJH 现在的
    const bool bHave = m_hooks.fnCapsule(m_strStation, m_strNode, &cap);
    // 20261011 ZJH 轮次与时刻都没变：不重画（重放结果也留着）
    if (bHave == m_bHave && (!bHave || (cap.nRunSeq == m_nShownSeq && cap.nTsMs == m_nShownTs))) return;
    refresh();
}

void AsmInspector::fillTable(QTableWidget* pTable, const QVector<AsmFieldRow>& rows) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261011 ZJH 主题
    pTable->setRowCount(static_cast<int>(rows.size()));
    for (int i = 0; i < rows.size(); ++i) {
        const AsmFieldRow& r = rows.at(i);
        auto* pKey = new QTableWidgetItem(r.strKey);
        auto* pVal = new QTableWidgetItem(r.strValue);
        pVal->setToolTip(r.strValue);   // 20261011 ZJH 值太长时悬停看全
        if (r.bChanged) {
            // 20261011 ZJH 变了：加粗 + 琥珀色（表不可选中，前景色不会被选中态盖掉）
            QFont fb = pKey->font();
            fb.setBold(true);
            pKey->setFont(fb);
            pVal->setFont(fb);
            pKey->setForeground(t.colorWarnText);
            pVal->setForeground(t.colorWarnText);
        }
        pTable->setItem(i, 0, pKey);
        pTable->setItem(i, 1, pVal);
    }
    pTable->resizeColumnToContents(0);   // 20261011 ZJH 填完量一次（不逐项重摆）
    // 20261011 ZJH 表高按行数定（整页在滚动区里滚，表自己不再出滚动条）
    const int nRowH = pTable->verticalHeader()->defaultSectionSize();
    pTable->setFixedHeight(pTable->horizontalHeader()->height() + nRowH * qMax(1, static_cast<int>(rows.size())) + 4);
}

bool AsmInspector::clickReplay() {
    if (!m_pBtnReplay->isEnabled()) return false;   // 20261011 ZJH 灰着
    m_pBtnReplay->click();                           // 20261011 ZJH 与用户点同一条路
    return true;
}

QStringList AsmInspector::changedParamKeys() const {
    QStringList lst;   // 20261011 ZJH 标出来的键
    for (const AsmFieldRow& r : m_vecParamRows) {
        if (r.bChanged) lst << r.strKey;
    }
    return lst;
}

int AsmInspector::inputRowCount() const { return m_pInputs->rowCount(); }     // 20261011 ZJH 上次输入行数
int AsmInspector::outputRowCount() const { return m_pOutputs->rowCount(); }   // 20261011 ZJH 上次输出行数
QString AsmInspector::headText() const { return m_pHead->text(); }            // 20261011 ZJH 抬头全文

void AsmInspector::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refresh();          // 20261011 ZJH 上屏立刻取一次
    m_pPoll->start();   // 20261011 ZJH 开始定时
}

void AsmInspector::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pPoll->stop();    // 20261011 ZJH 下屏不取
}

}  // namespace quartz::ui
