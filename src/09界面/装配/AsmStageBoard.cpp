// 20261010 ZJH Q1-13 阶段板（见头文件）
#include "AsmStageBoard.h"
#include "AsmPositionTable.h"   // 20261010 ZJH Q1-14：拍照位置表
#include "AsmTracePanel.h"   // 喂追踪
#include "AsmTrunk.h"        // trunk::kAction：头节点
#include "ButtonTone.h"      // 「全流程」用主色实心
#include "ElidedChip.h"      // 会让路的 chip
#include "Theme.h"           // 主题令牌：边框、语气色

#include <QComboBox>         // 品种下拉
#include <QCoreApplication>  // translate（卡片类没有 Q_OBJECT）
#include <QFrame>            // 卡片、阶段列
#include <QHBoxLayout>       // 横排
#include <QKeyEvent>         // 卡片键盘操作
#include <QLabel>            // 文字
#include <QMouseEvent>       // 卡片点击
#include <QPushButton>       // 动作按钮
#include <QScrollArea>       // 四列的滚动区
#include <QTimer>            // 轮询与提示自清
#include <QVBoxLayout>       // 竖排
#include <functional>        // 卡片的点击回调

namespace quartz::ui {

namespace {

constexpr int kPollMs = 200;          // 20261010 ZJH 上屏时取状态的周期（毫秒）：动作是毫秒到秒级，200 ms 看得出逐段亮起又不费
constexpr int kHintMs = 5000;         // 20261010 ZJH 提示行自清（毫秒）
constexpr int kColumnMinW = 230;      // 20261010 ZJH 一列的最小宽（窄了滚动区出横滚动条）

// 20261010 ZJH 语气 → 主题文字色（与流程清单同口径）
QColor toneColor(ResultTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 当前主题
    switch (eTone) {
    case ResultTone::Ok: return t.colorOkText;       // 20261010 ZJH 绿
    case ResultTone::Ng: return t.colorNgText;       // 20261010 ZJH 红
    case ResultTone::Warn: return t.colorWarnText;   // 20261010 ZJH 琥珀
    case ResultTone::Dim: return t.colorTextDim;     // 20261010 ZJH 次要灰
    }
    return t.colorText;   // 20261010 ZJH 越界值：正文色
}

// 20261010 ZJH 「color: #rrggbb;」一段样式（标签着色用；样式表比调色板稳：主题样式表不会把它盖掉）
QString colorCss(const QColor& c) { return QStringLiteral("color:%1;").arg(c.name()); }   // i18n: skip（样式）

}  // namespace

// ============================ 卡片 ============================
// 20261010 ZJH 一张工步卡片：顶行「🔒 名字 …… 状态 耗时」，下面逐行细节，再下面原因（NG / 失败时）。点它 = 选中节点
class AsmCardFrame : public QFrame {
public:
    AsmCardFrame(const QString& strNode, std::function<void(const QString&)> fnClick, QWidget* pParent)
        : QFrame(pParent), m_strNode(strNode), m_fnClick(std::move(fnClick)) {
        setObjectName(QStringLiteral("asmCard"));   // 20261010 ZJH 样式表按名字选中本卡片（本类没有 Q_OBJECT，类名选择器认不出）
        setCursor(Qt::PointingHandCursor);          // 20261010 ZJH 看得出能点
        setFocusPolicy(Qt::StrongFocus);            // 20261010 ZJH 能用 Tab 走到、回车 / 空格点
        auto* pLayout = new QVBoxLayout(this);      // 20261010 ZJH 竖排
        pLayout->setContentsMargins(8, 6, 8, 6);
        pLayout->setSpacing(2);
        auto* pTop = new QHBoxLayout();             // 20261010 ZJH 顶行
        pTop->setSpacing(6);
        auto* pLock = new QLabel(QStringLiteral("🔒"), this);   // i18n: skip（图标字）
        pLock->setToolTip(QCoreApplication::translate("AsmStageBoard", "主干工步：锁定（结构由拍照位置表生成，只能改参数）"));
        pTop->addWidget(pLock);
        m_pName = new QLabel(strNode, this);        // 20261010 ZJH 节点名
        QFont f = m_pName->font();
        f.setBold(true);
        m_pName->setFont(f);
        pTop->addWidget(m_pName);
        pTop->addStretch(1);
        m_pStatus = new QLabel(this);               // 20261010 ZJH 状态词
        pTop->addWidget(m_pStatus);
        m_pTime = new QLabel(this);                 // 20261010 ZJH 耗时
        pTop->addWidget(m_pTime);
        pLayout->addLayout(pTop);
        m_pLines = new QLabel(this);                // 20261010 ZJH 逐行细节
        m_pLines->setWordWrap(true);                // 20261010 ZJH 窄了折行（在滚动区里，不撑窗口）
        m_pLines->setTextInteractionFlags(Qt::NoTextInteraction);
        pLayout->addWidget(m_pLines);
        m_pWhy = new QLabel(this);                  // 20261010 ZJH 原因
        m_pWhy->setWordWrap(true);
        pLayout->addWidget(m_pWhy);
        restyle();                                  // 20261010 ZJH 按主题上色
        setContent(AsmCardState{QStringLiteral("—"), ResultTone::Dim, QString(), QString()}, {});   // i18n: skip（占位符）
    }

    // 20261010 ZJH 换内容
    void setContent(const AsmCardState& s, const QStringList& lstLines) {
        m_state = s;                                // 20261010 ZJH 记下（用例读）
        m_lstLines = lstLines;
        m_pStatus->setText(s.strStatus);
        m_pStatus->setStyleSheet(colorCss(toneColor(s.eTone)));
        m_pTime->setText(s.strTime);
        m_pLines->setText(lstLines.join(QLatin1Char('\n')));
        m_pLines->setVisible(!lstLines.isEmpty());  // 20261010 ZJH 没有细节就不占地方
        m_pWhy->setText(s.strWhy);
        m_pWhy->setVisible(!s.strWhy.isEmpty());
        m_pWhy->setStyleSheet(colorCss(toneColor(s.eTone)));
    }
    // 20261010 ZJH 选中高亮
    void setSelected(bool bOn) {
        if (m_bSelected == bOn) return;   // 20261010 ZJH 没变
        m_bSelected = bOn;
        restyle();
    }
    // 20261010 ZJH 按主题与选中态重设样式
    void restyle() {
        const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
        setStyleSheet(QStringLiteral("#asmCard{border:%1px solid %2;border-radius:6px;background:%3;}")   // i18n: skip（样式）
                          .arg(m_bSelected ? 2 : 1)
                          .arg((m_bSelected ? t.colorAccent : t.colorBorder).name(), t.colorPanel.name()));
        m_pTime->setStyleSheet(colorCss(t.colorTextDim));    // 20261010 ZJH 耗时次要色
        m_pLines->setStyleSheet(colorCss(t.colorTextDim));   // 20261010 ZJH 细节次要色
        if (m_pStatus) m_pStatus->setStyleSheet(colorCss(toneColor(m_state.eTone)));
    }
    QString status() const { return m_state.strStatus; }   // 20261010 ZJH 状态词
    QStringList lines() const { return m_lstLines; }        // 20261010 ZJH 逐行细节

protected:
    void mousePressEvent(QMouseEvent* pEvent) override {
        if (pEvent->button() == Qt::LeftButton && m_fnClick) m_fnClick(m_strNode);   // 20261010 ZJH 左键 = 选中
        QFrame::mousePressEvent(pEvent);
    }
    void keyPressEvent(QKeyEvent* pEvent) override {
        // 20261010 ZJH 回车 / 空格与点一下一样
        if ((pEvent->key() == Qt::Key_Return || pEvent->key() == Qt::Key_Enter || pEvent->key() == Qt::Key_Space) && m_fnClick) {
            m_fnClick(m_strNode);
            return;
        }
        QFrame::keyPressEvent(pEvent);
    }

private:
    QString m_strNode;                                // 20261010 ZJH 节点名
    std::function<void(const QString&)> m_fnClick;    // 20261010 ZJH 点了交给阶段板
    bool m_bSelected = false;                         // 20261010 ZJH 选中
    AsmCardState m_state;                             // 20261010 ZJH 当前状态
    QStringList m_lstLines;                           // 20261010 ZJH 当前细节
    QLabel* m_pName = nullptr;                        // 20261010 ZJH 名字
    QLabel* m_pStatus = nullptr;                      // 20261010 ZJH 状态
    QLabel* m_pTime = nullptr;                        // 20261010 ZJH 耗时
    QLabel* m_pLines = nullptr;                       // 20261010 ZJH 细节
    QLabel* m_pWhy = nullptr;                         // 20261010 ZJH 原因
};

// ============================ 阶段板 ============================

AsmStageBoard::AsmStageBoard(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);   // 20261010 ZJH 动作条 / 提示 / 滚动区
    pLayout->setContentsMargins(6, 6, 6, 6);
    pLayout->setSpacing(6);
    // 20261010 ZJH 动作条：手动动作（20261011 ZJH Q2a-T5 加「标定」）+ 机器人（灰）+ 品种 + 忙闲 + 最近结果
    auto* pBar = new QHBoxLayout();
    pBar->setSpacing(6);
    for (assembly::AsmAction eA : {assembly::AsmAction::Target, assembly::AsmAction::Object, assembly::AsmAction::Compute,
                                    assembly::AsmAction::Recheck, assembly::AsmAction::Full, assembly::AsmAction::Calibrate}) {
        auto* pBtn = new QPushButton(assembly::actionText(eA), this);                 // 20261010 ZJH 按钮字 = 动作名
        pBtn->setToolTip(tr("手动触发「%1」（与 PLC 命令字同一条路：触发中枢 → 装配工位）").arg(assembly::actionText(eA)));
        connect(pBtn, &QPushButton::clicked, this, [this, eA] { onAction(eA); });   // 20261010 ZJH 按下 → 发动作
        m_mapAction.insert(static_cast<int>(eA), pBtn);
        pBar->addWidget(pBtn);
    }
    setButtonTone(m_mapAction.value(static_cast<int>(assembly::AsmAction::Full)), ButtonTone::Primary);   // 20261010 ZJH 全流程是主动作
    m_pBtnRobot = new QPushButton(tr("机器人"), this);                    // 20261010 ZJH 机器人请求入口
    m_pBtnRobot->setEnabled(false);                                        // 20261010 ZJH Q9 才接
    m_pBtnRobot->setToolTip(tr("机器人请求在 Q9 接入"));
    pBar->addWidget(m_pBtnRobot);
    pBar->addSpacing(12);
    pBar->addWidget(new QLabel(tr("品种"), this));
    m_pProduct = new QComboBox(this);                                                       // 20261010 ZJH 品种下拉
    m_pProduct->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);     // 20261010 ZJH 不按内容撑宽（品种名长了也不撑窗口）
    m_pProduct->setMinimumContentsLength(8);
    connect(m_pProduct, &QComboBox::activated, this, &AsmStageBoard::onProductActivated);   // 20261010 ZJH activated 只在用户选时发
    pBar->addWidget(m_pProduct);
    m_pState = new QLabel(this);                                           // 20261010 ZJH 忙 / 空闲 / 没装配
    m_pState->setMinimumWidth(48);
    pBar->addWidget(m_pState);
    m_pLast = new ElidedChip(this);                                        // 20261010 ZJH 最近结果（会让路）
    pBar->addWidget(m_pLast, 1);
    pLayout->addLayout(pBar);
    m_pHint = new ElidedChip(this);                                        // 20261010 ZJH 提示行（发没发出去、换品种结果）
    pLayout->addWidget(m_pHint);
    m_pWarn = new ElidedChip(this);                                        // 20261011 ZJH Q2a-T8 装配告警行（Q1 M2）：常驻到告警消失
    pLayout->addWidget(m_pWarn);
    m_pWarn->hide();                                                       // 20261011 ZJH 没有告警不占地方
    m_pHintTimer = new QTimer(this);
    m_pHintTimer->setSingleShot(true);
    m_pHintTimer->setInterval(kHintMs);
    connect(m_pHintTimer, &QTimer::timeout, this, [this] { m_pHint->setChipText(QString()); });   // 20261010 ZJH 到点清掉
    // 20261010 ZJH 头节点与四列放进滚动区
    m_pScroll = new QScrollArea(this);
    m_pScroll->setWidgetResizable(true);
    m_pScroll->setFrameShape(QFrame::NoFrame);
    pLayout->addWidget(m_pScroll, 1);
    // 20261010 ZJH Q1-14：拍照位置表（可折叠），改表经组合根的 fnApplyTable 生效
    m_pTable = new AsmPositionTable(this);
    m_pTable->setApplyFn([this](const assembly::AssemblyDef& def, QString* pErr) {
        // 20261010 ZJH 没接改表入口：说清楚
        if (!m_hooks.fnApplyTable) {
            if (pErr) *pErr = tr("没接上：组合根没给改表入口");
            return false;
        }
        return m_hooks.fnApplyTable(m_strStation, def.vecPositions, pErr);   // 20261010 ZJH 评审 I2：只交位置行
    });
    pLayout->addWidget(m_pTable);
    m_pPoll = new QTimer(this);                                            // 20261010 ZJH 上屏时取状态
    m_pPoll->setInterval(kPollMs);
    connect(m_pPoll, &QTimer::timeout, this, &AsmStageBoard::refreshNow);
    // 20261010 ZJH 换主题：卡片与列的边框、语气色跟着换（重建一次最省事，卡片内容随后按缓存的状态写回）
    connect(&Theme::instance(), &Theme::changed, this, [this] {
        rebuildColumns();
        refreshCards();
    });
    rebuildColumns();         // 20261010 ZJH 空定义也先摆出四列（没选工位时）
    applyStatus(m_view);      // 20261010 ZJH 初始：没接上 / 没装配
}

void AsmStageBoard::setHooks(AssemblyHooks hooks) {
    m_hooks = std::move(hooks);   // 20261010 ZJH 换上
    m_nTraceRev = ~0ULL;          // 20261010 ZJH 下一次一定重取追踪
    refreshNow();                 // 20261010 ZJH 立刻取一次
}

void AsmStageBoard::setTracePanel(AsmTracePanel* pPanel) {
    m_pTrace = pPanel;                          // 20261010 ZJH 借用
    if (m_pTrace) m_pTrace->setEntries(m_vecTrace);   // 20261010 ZJH 先喂一次手上的
}

void AsmStageBoard::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    const bool bNewStation = (strStation != m_strStation);   // 20261010 ZJH 换了工位
    m_strStation = strStation;
    m_def = def;
    // 20261010 ZJH 换工位：上一个工位的追踪、选中、状态都作废
    if (bNewStation) {
        m_vecTrace.clear();
        m_nTraceRev = ~0ULL;
        m_strSelected.clear();
        m_view = AsmStatusView();
        if (m_pTrace) m_pTrace->clear();
    }
    rebuildColumns();   // 20261010 ZJH 按（新）定义重排卡片
    m_pTable->setDef(strStation, def);   // 20261010 ZJH Q1-14：拍照位置表跟上（同一工位正在改时它自己不覆盖用户的改动）
    refreshNow();       // 20261010 ZJH 取一次状态
}

void AsmStageBoard::setCameraNames(const QStringList& lstCameras) {
    m_pTable->setCameras(lstCameras);   // 20261010 ZJH 转给拍照位置表
}

void AsmStageBoard::rebuildColumns() {
    m_mapCards.clear();     // 20261010 ZJH 旧卡片随旧容器一起删
    m_lstCardOrder.clear();
    m_lstGates.clear();
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
    auto* pInner = new QWidget();                        // 20261010 ZJH 新容器（setWidget 会删掉旧的）
    auto* pV = new QVBoxLayout(pInner);
    pV->setContentsMargins(0, 0, 0, 0);
    pV->setSpacing(8);
    // 20261010 ZJH 卡片点击。20261011 ZJH Q2a-T8（Q1 M8）：排到鼠标 / 键盘事件处理完之后再做——激活会让编辑器选中节点，
    // 宿主可能借机重排卡片（setWidget 删掉旧容器连同这张卡片），卡片的事件处理函数还在栈上，返回时就是释放后使用
    auto fnClick = [this](const QString& strNode) {
        QMetaObject::invokeMethod(this, [this, strNode] { onCardClicked(strNode); }, Qt::QueuedConnection);
    };
    // 20261010 ZJH 头一行：头节点「动作」卡片 + 主干说明
    auto* pHead = new QHBoxLayout();
    pHead->setSpacing(10);
    auto* pHeadCard = new AsmCardFrame(assembly::trunk::kAction, fnClick, pInner);
    pHeadCard->setMinimumWidth(kColumnMinW);
    m_mapCards.insert(assembly::trunk::kAction, pHeadCard);
    m_lstCardOrder << assembly::trunk::kAction;
    pHead->addWidget(pHeadCard);
    auto* pNote = new QLabel(tr("主干由工艺模板「引导贴装」生成并锁定：结构随拍照位置表变，节点只改参数——点卡片在右栏改，改了就生效"), pInner);
    pNote->setWordWrap(true);
    pNote->setStyleSheet(colorCss(t.colorTextDim));
    pHead->addWidget(pNote, 1);
    pV->addLayout(pHead);
    // 20261010 ZJH 四列
    auto* pCols = new QHBoxLayout();
    pCols->setSpacing(8);
    for (const AsmBoardColumn& col : asmBoardColumns(m_def)) {
        auto* pCol = new QFrame(pInner);                     // 20261010 ZJH 一列
        pCol->setObjectName(QStringLiteral("asmStage"));
        pCol->setStyleSheet(QStringLiteral("#asmStage{border:1px solid %1;border-radius:6px;}").arg(t.colorBorder.name()));   // i18n: skip（样式）
        pCol->setMinimumWidth(kColumnMinW);
        auto* pColV = new QVBoxLayout(pCol);
        pColV->setContentsMargins(8, 8, 8, 8);
        pColV->setSpacing(6);
        auto* pTitle = new QLabel(col.strTitle, pCol);       // 20261010 ZJH 列标题
        QFont f = pTitle->font();
        f.setBold(true);
        pTitle->setFont(f);
        pColV->addWidget(pTitle);
        // 20261010 ZJH 门 = 段标题，工步 = 卡片
        for (const AsmBoardItem& it : col.vecItems) {
            if (it.bGate) {
                auto* pGate = new QLabel(QStringLiteral("▸ ") + it.strTitle, pCol);   // i18n: skip（符号 + 已译标题）
                pGate->setWordWrap(true);
                pGate->setStyleSheet(colorCss(t.colorTextDim));
                pGate->setToolTip(tr("门：本轮动作是上面这几个时放行这一段（条件节点，参数随主干生成）"));
                m_lstGates << pGate;
                pColV->addWidget(pGate);
            } else {
                auto* pCard = new AsmCardFrame(it.strNode, fnClick, pCol);
                m_mapCards.insert(it.strNode, pCard);
                m_lstCardOrder << it.strNode;
                pColV->addWidget(pCard);
            }
        }
        // 20261010 ZJH 卡槽占位（虚线框）
        if (!col.strSlotNote.isEmpty()) {
            auto* pSlot = new QLabel(col.strSlotNote, pCol);
            pSlot->setWordWrap(true);
            pSlot->setAlignment(Qt::AlignCenter);
            pSlot->setMinimumHeight(60);
            pSlot->setStyleSheet(QStringLiteral("QLabel{border:1px dashed %1;border-radius:6px;%2}").arg(t.colorBorder.name(), colorCss(t.colorTextDim)));   // i18n: skip（样式）
            pColV->addWidget(pSlot);
        }
        pColV->addStretch(1);
        pCols->addWidget(pCol, 1);
    }
    pV->addLayout(pCols, 1);
    m_pScroll->setWidget(pInner);   // 20261010 ZJH 换上（旧容器连同旧卡片一起删掉）
    setSelectedNode(m_strSelected);   // 20261010 ZJH 高亮跟回来
    refreshCards();                   // 20261010 ZJH 内容按缓存写回
}

void AsmStageBoard::refreshNow() {
    // 20261010 ZJH 没接钩子 / 没选工位：按「没装配」摆（动作条整条灰）
    if (!m_hooks.fnStatus || m_strStation.isEmpty()) {
        applyStatus(AsmStatusView());
        return;
    }
    const AsmStatusView v = m_hooks.fnStatus(m_strStation);   // 20261010 ZJH 取状态
    // 20261010 ZJH 追踪改动计数变了：重取一次，同一份也喂给追踪面板
    if (v.nTraceRev != m_nTraceRev && m_hooks.fnTrace) {
        m_vecTrace = m_hooks.fnTrace(m_strStation);
        m_nTraceRev = v.nTraceRev;
        if (m_pTrace) m_pTrace->setEntries(m_vecTrace);
    }
    applyStatus(v);   // 20261010 ZJH 摆
}

void AsmStageBoard::applyStatus(const AsmStatusView& v) {
    m_view = v;                                          // 20261010 ZJH 记下
    // 20261010 ZJH 状态词：没接上 / 没装配 / 产线停着 / 忙 / 空闲（与纯函数同一份，见 AsmBoardRows）
    ResultTone eStateTone = ResultTone::Warn;
    m_pState->setText(asmStateText(v, static_cast<bool>(m_hooks.fnStatus), &eStateTone));
    m_pState->setStyleSheet(colorCss(toneColor(eStateTone)));
    // 20261010 ZJH 动作按钮：装配上了、产线在跑、不忙、有触发入口才能按
    const bool bCanFire = asmCanFire(v) && static_cast<bool>(m_hooks.fnFire);
    for (QPushButton* pBtn : std::as_const(m_mapAction)) pBtn->setEnabled(bCanFire);
    // 20261010 ZJH 品种下拉：表变了才重填；当前项跟上
    QStringList lstNow;   // 20261010 ZJH 下拉里现在的表
    for (int i = 0; i < m_pProduct->count(); ++i) lstNow << m_pProduct->itemText(i);
    m_bFillingProducts = true;
    if (lstNow != v.lstProducts) {
        m_pProduct->clear();
        m_pProduct->addItems(v.lstProducts);
    }
    if (v.nProduct >= 0 && v.nProduct < m_pProduct->count()) m_pProduct->setCurrentIndex(v.nProduct);
    m_bFillingProducts = false;
    m_pProduct->setEnabled(v.bHasRuntime && !v.bBusy && static_cast<bool>(m_hooks.fnSelectProduct));   // 20261010 ZJH 忙时不换品种
    // 20261010 ZJH 最近结果
    ResultTone eTone = ResultTone::Dim;
    const QString strLast = m_hooks.fnStatus ? asmLastText(v, &eTone) : tr("装配界面没接上组合根（无头或测试宿主）");
    m_pLast->setChipText(strLast);
    m_pLast->setToolTip(strLast);
    m_pLast->setStyleSheet(colorCss(toneColor(m_hooks.fnStatus ? eTone : ResultTone::Warn)));
    // 20261011 ZJH Q2a-T8 装配告警（Q1 M2）：有就常驻显示，没有就藏起来
    const QString strWarn = v.lstWarnings.join(QStringLiteral("；"));   // i18n: skip（分隔符）
    m_pWarn->setChipText(strWarn.isEmpty() ? QString() : tr("装配告警：%1").arg(strWarn));
    m_pWarn->setToolTip(v.lstWarnings.join(QLatin1Char('\n')));
    m_pWarn->setStyleSheet(colorCss(toneColor(ResultTone::Warn)));
    m_pWarn->setVisible(!strWarn.isEmpty());
    refreshCards();   // 20261010 ZJH 卡片跟上
}

void AsmStageBoard::refreshCards() {
    const assembly::AsmTraceEntry* pLast = m_vecTrace.isEmpty() ? nullptr : &m_vecTrace.last();   // 20261010 ZJH 最近一次触发
    // 20261010 ZJH 每张卡片：状态 + 细节
    for (auto it = m_mapCards.cbegin(); it != m_mapCards.cend(); ++it) {
        // 20261011 ZJH Q2a-T8 本轮已开跑的节点逐段亮起（Q1 M5）：m_view.lstLive 为空时同原来
        it.value()->setContent(asmCardState(it.key(), pLast, m_view.lstLive), asmCardLines(it.key(), m_view, pLast));
    }
}

void AsmStageBoard::onAction(assembly::AsmAction eAction) {
    // 20261010 ZJH 没接触发入口：说清楚
    if (!m_hooks.fnFire) {
        setHint(tr("没接上：组合根没给触发入口"), true);
        return;
    }
    QString strErr;   // 20261010 ZJH 没发出去的原因
    // 20261010 ZJH 发出去：说一句；没发出去：标红说原因（不弹框）
    if (m_hooks.fnFire(m_strStation, eAction, &strErr)) {
        setHint(tr("已触发「%1」").arg(assembly::actionText(eAction)), false);
    } else {
        setHint(tr("「%1」没发出去：%2").arg(assembly::actionText(eAction), strErr), true);
    }
    refreshNow();   // 20261010 ZJH 立刻取一次（忙了按钮马上灰）
}

void AsmStageBoard::onProductActivated(int nIndex) {
    if (m_bFillingProducts) return;   // 20261010 ZJH 程序化填的不算
    // 20261010 ZJH 没接换品种入口：说清楚，下拉退回
    if (!m_hooks.fnSelectProduct) {
        setHint(tr("没接上：组合根没给换品种入口"), true);
        refreshNow();
        return;
    }
    QString strErr;   // 20261010 ZJH 换不了的原因
    if (m_hooks.fnSelectProduct(m_strStation, nIndex, &strErr)) {
        setHint(tr("当前品种：%1").arg(m_pProduct->itemText(nIndex)), false);
    } else {
        setHint(tr("换品种没成：%1").arg(strErr), true);
    }
    refreshNow();   // 20261010 ZJH 下拉跟回真实的当前品种
}

void AsmStageBoard::onCardClicked(const QString& strNode) {
    setSelectedNode(strNode);                     // 20261010 ZJH 先高亮
    emit nodeActivated(m_strStation, strNode);    // 20261010 ZJH 宿主让编辑器选中它
}

void AsmStageBoard::setSelectedNode(const QString& strNode) {
    m_strSelected = strNode;   // 20261010 ZJH 记下
    for (auto it = m_mapCards.cbegin(); it != m_mapCards.cend(); ++it) it.value()->setSelected(it.key() == strNode);   // 20261010 ZJH 只高亮这一张
}

void AsmStageBoard::setHint(const QString& strText, bool bError) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261010 ZJH 主题
    m_pHint->setChipText(strText);
    m_pHint->setToolTip(strText);
    m_pHint->setStyleSheet(colorCss(bError ? t.colorNgText : t.colorTextDim));
    m_pHintTimer->start();   // 20261010 ZJH 5 秒后清（每次重新计时）
}

void AsmStageBoard::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refreshNow();        // 20261010 ZJH 上屏立刻取一次
    m_pPoll->start();    // 20261010 ZJH 开始定时
}

void AsmStageBoard::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pPoll->stop();     // 20261010 ZJH 下屏不取
}

bool AsmStageBoard::clickCard(const QString& strNode) {
    if (!m_mapCards.contains(strNode)) return false;   // 20261010 ZJH 没有这张卡片
    onCardClicked(strNode);                             // 20261010 ZJH 与鼠标点同一条路
    return true;
}

bool AsmStageBoard::clickAction(assembly::AsmAction eAction) {
    QPushButton* pBtn = m_mapAction.value(static_cast<int>(eAction));   // 20261010 ZJH 这个动作的按钮
    if (!pBtn || !pBtn->isEnabled()) return false;                     // 20261010 ZJH 没有 / 灰着
    pBtn->click();                                                     // 20261010 ZJH 与用户点同一条路
    return true;
}

bool AsmStageBoard::actionEnabled(assembly::AsmAction eAction) const {
    const QPushButton* pBtn = m_mapAction.value(static_cast<int>(eAction));   // 20261010 ZJH 这个动作的按钮
    return pBtn && pBtn->isEnabled();
}

QStringList AsmStageBoard::cardNodes() const { return m_lstCardOrder; }   // 20261010 ZJH 卡片顺序

QStringList AsmStageBoard::gateTitles() const {
    QStringList lst;   // 20261010 ZJH 门标题全文
    for (const QLabel* p : m_lstGates) lst << p->text();
    return lst;
}

QString AsmStageBoard::cardStatus(const QString& strNode) const {
    const AsmCardFrame* p = m_mapCards.value(strNode);   // 20261010 ZJH 卡片
    return p ? p->status() : QString();
}

QStringList AsmStageBoard::cardLines(const QString& strNode) const {
    const AsmCardFrame* p = m_mapCards.value(strNode);   // 20261010 ZJH 卡片
    return p ? p->lines() : QStringList();
}

QString AsmStageBoard::lastText() const { return m_pLast->chipText(); }   // 20261010 ZJH 最近结果全文

QString AsmStageBoard::hintText() const { return m_pHint->chipText(); }   // 20261010 ZJH 提示全文

QString AsmStageBoard::warningText() const { return m_pWarn->chipText(); }   // 20261011 ZJH 告警全文

bool AsmStageBoard::pressCard(const QString& strNode) {
    AsmCardFrame* pCard = m_mapCards.value(strNode);   // 20261011 ZJH 卡片
    if (!pCard) return false;                          // 20261011 ZJH 没有这张卡片
    const QPointF pt(4.0, 4.0);                        // 20261011 ZJH 卡片左上角里面一点
    QMouseEvent ev(QEvent::MouseButtonPress, pt, pCard->mapToGlobal(pt), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(pCard, &ev);           // 20261011 ZJH 与真鼠标同一条路（同步投递）
    return true;
}

}  // namespace quartz::ui
