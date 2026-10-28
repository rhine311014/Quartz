// 20261011 ZJH Q3-T5 装配看板（见头文件）
#include "AsmDashboard.h"

#include "AsmDashboardRows.h"   // 判定 / 引导量 / 运动输出 / 残差摘要 / 最近触发 / 单次触发（纯函数）
#include "AsmTrunk.h"           // 20261012 ZJH Q7-T5 trunk::kCompensate：读 EWMA 开关
#include "DotIcon.h"            // dotIcon：行首语气圆点（选中行不会把它换色）
#include "ElidedChip.h"         // 会让路的 chip：装运行时文字
#include "TemplateStatusService.h"   // 20261015 ZJH Q12c-T3 模板状态服务（后台读版本库）
#include "Theme.h"              // 主题令牌：语气色、边框色
#include "UiMetrics.h"   // 20261028 ZJH P3-a / i（审核 V1 V10）：字号角色、刻度令牌
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：paintEmptyState（自绘控件里的空状态）

#include <QComboBox>         // 品种下拉
#include <QGridLayout>       // 引导量与运动输出两张小表
#include <QHBoxLayout>
#include <QHeaderView>       // 两张列表的列宽
#include <QJsonDocument>     // 定义签名（没变不重摆）
#include <QLabel>
#include <QPainter>          // 残差散点自己画
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>       // 整块在滚动区里（不撑窗口）
#include <QTimer>            // 200 ms 取状态、5 s 重算模板、提示自清
#include <QTreeWidget>       // 最近触发、当前品种的模板
#include <QVBoxLayout>
#include <algorithm>         // std::max
#include <cmath>             // std::abs

namespace quartz::ui {

namespace {

constexpr int kPollMs = 200;            // 20261011 ZJH 上屏时取状态的间隔（同阶段板）
constexpr int kTplPollMs = 5000;        // 20261011 ZJH 模板行重算的间隔（读版本库，不宜太勤）
constexpr int kHintMs = 5000;           // 20261011 ZJH 运行段提示多久后清
constexpr int kRecentRows = 8;          // 20261011 ZJH 最近触发取几条（设计 §1.3）
constexpr double kResidualLimitMm = 0.020;   // 20261011 ZJH 贴合残差门限框 ±20 µm（设计 §2.1）。20261012 ZJH Q7 做了 EWMA；门限可配还没做

// 20261011 ZJH 语气 → 主题文字色（与阶段板同口径）
QColor toneColor(ResultTone eTone) {
    const ThemeTokens& t = Theme::instance().tokens();
    switch (eTone) {
    case ResultTone::Ok: return t.colorOkText;       // 20261011 ZJH 绿
    case ResultTone::Ng: return t.colorNgText;       // 20261011 ZJH 红
    case ResultTone::Warn: return t.colorWarnText;   // 20261011 ZJH 琥珀
    case ResultTone::Dim: return t.colorTextDim;     // 20261011 ZJH 次要灰
    }
    return t.colorText;   // 20261011 ZJH 越界值：正文色
}

// 20261011 ZJH 段标题（粗体）
QLabel* sectionTitle(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);
    QFont f = p->font();
    f.setBold(true);
    p->setFont(f);
    return p;
}

// 20261011 ZJH 折行标签（长句不撑宽）
QLabel* wrapLabel(QWidget* pParent) {
    auto* p = new QLabel(pParent);
    p->setWordWrap(true);
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return p;
}

// 20261011 ZJH 标签文字色（主题色经样式表；换主题时下一次刷新跟上）
void setLabelColor(QLabel* p, const QColor& col) {
    p->setStyleSheet(QStringLiteral("color: %1;").arg(col.name()));   // i18n: skip（样式表）
}

}  // namespace

// 20261011 ZJH 贴合残差散点：横 ΔX、纵 ΔY（µm），±门限虚线框，框外点红、框内点绿，最新那一点描边。自己画（点少、要精确）
class AsmResidualScatter : public QWidget {
public:
    explicit AsmResidualScatter(QWidget* pParent) : QWidget(pParent) {
        setMinimumHeight(150);   // 20261011 ZJH 太矮看不出分布
    }
    QSize sizeHint() const override { return QSize(220, 200); }
    // 20261011 ZJH 换一组点（最旧在前）
    void setData(const QVector<align::Pose>& vec, double dLimitMm) {
        m_vec = vec;
        m_dLimitMm = dLimitMm;
        update();
    }
    int pointCount() const { return static_cast<int>(m_vec.size()); }
    // 20261012 ZJH Q7-T5 B 的十字（残差口径；bShow 假 = 不画）
    void setBias(bool bShow, const align::Pose& pose) {
        if (bShow == m_bBias && pose.dX == m_poseBias.dX && pose.dY == m_poseBias.dY) return;   // 20261012 ZJH 没变不重画（200 ms 一次）
        m_bBias = bShow;
        m_poseBias = pose;
        update();
    }
    bool biasShown() const { return m_bBias; }
    align::Pose biasPose() const { return m_poseBias; }   // 20261012 ZJH Q7 评审 B-T3：交来的十字位置（钉边前）
    // 20261012 ZJH Q7 评审 B-I1：十字出了量程、钉在边上（与画的时候同一个纯函数）
    bool biasPinned() const { return m_bBias && asmScatterRange(m_vec, m_dLimitMm, m_bBias, m_poseBias).bMarkerPinned; }

protected:
    void paintEvent(QPaintEvent* pEvent) override {
        Q_UNUSED(pEvent);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);
        const ThemeTokens& t = Theme::instance().tokens();
        const int nSide = std::max(10, std::min(width(), height()) - 8);   // 20261011 ZJH 正方形画区（等比，圆就是圆）
        const QRectF rcPlot((width() - nSide) / 2.0, (height() - nSide) / 2.0, nSide, nSide);
        p.fillRect(rcPlot, t.colorPanel);
        p.setPen(QPen(t.colorBorder, 1.0));
        p.drawRect(rcPlot);
        // 20261011 ZJH 量程：门限的 1.5 倍，点更远就放到最远点的 1.1 倍（框外的点也画得进来）。
        // 20261012 ZJH Q7 评审 B-I1：十字不撑量程（收敛后的残差点不被压成一团），出了量程钉在边上——同 asmScatterRange 纯函数
        const AsmScatterRange sr = asmScatterRange(m_vec, m_dLimitMm, m_bBias, m_poseBias);
        const double dRangeMm = sr.dRangeMm;
        const double dScale = (nSide / 2.0) / std::max(1e-9, dRangeMm);   // 20261011 ZJH 每毫米多少像素
        const QPointF ptC = rcPlot.center();
        // 20261011 ZJH 十字轴
        p.setPen(QPen(t.colorTextDim, 1.0, Qt::DotLine));
        p.drawLine(QPointF(rcPlot.left(), ptC.y()), QPointF(rcPlot.right(), ptC.y()));
        p.drawLine(QPointF(ptC.x(), rcPlot.top()), QPointF(ptC.x(), rcPlot.bottom()));
        // 20261011 ZJH 门限框（虚线）
        const double dHalf = m_dLimitMm * dScale;
        p.setPen(QPen(t.colorWarnText, 1.2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(ptC.x() - dHalf, ptC.y() - dHalf, 2 * dHalf, 2 * dHalf));
        // 20261011 ZJH 刻度字：门限 µm
        p.setPen(t.colorTextDim);
        p.drawText(QRectF(rcPlot.left() + 4, rcPlot.top() + 2, nSide - 8, 16), Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("±%1 µm").arg(m_dLimitMm * 1000.0, 0, 'f', 0));   // i18n: skip（单位）
        // 20261011 ZJH 点：框外红、框内绿；ΔY 向上为正（屏幕 y 向下，取反）
        for (int i = 0; i < m_vec.size(); ++i) {
            const align::Pose& d = m_vec.at(i);
            const bool bOut = std::abs(d.dX) > m_dLimitMm || std::abs(d.dY) > m_dLimitMm;
            const QPointF pt(ptC.x() + d.dX * dScale, ptC.y() - d.dY * dScale);
            const QColor col = bOut ? t.colorNgText : t.colorOkText;
            p.setPen(Qt::NoPen);
            p.setBrush(col);
            const double dR = (i == m_vec.size() - 1) ? 4.5 : 3.0;   // 20261011 ZJH 最新那一点大一号
            p.drawEllipse(pt, dR, dR);
            if (i == m_vec.size() - 1) {   // 20261011 ZJH 最新那一点描边
                p.setPen(QPen(t.colorText, 1.2));
                p.setBrush(Qt::NoBrush);
                p.drawEllipse(pt, dR + 2.0, dR + 2.0);
            }
        }
        if (m_bBias) {
            // 20261012 ZJH Q7-T5 十字：不扣 B 时复检会落的位置（强调色）。20261012 ZJH Q7 评审 B-M4：旁注「不扣 B」——
            // 它画在 −s⊙B，直接标「B」会让人以为画反了；出了量程钉在边上、虚线画、旁注加「框外」
            const QPointF ptB(ptC.x() + sr.poseMarkerShown.dX * dScale, ptC.y() - sr.poseMarkerShown.dY * dScale);
            p.setPen(QPen(t.colorAccent, 2.0, sr.bMarkerPinned ? Qt::DashLine : Qt::SolidLine));
            p.drawLine(ptB - QPointF(7.0, 0.0), ptB + QPointF(7.0, 0.0));
            p.drawLine(ptB - QPointF(0.0, 7.0), ptB + QPointF(0.0, 7.0));
            const QString strTag = sr.bMarkerPinned ? QCoreApplication::translate("quartz::ui::AsmDashboard", "不扣 B（框外）")
                                                    : QCoreApplication::translate("quartz::ui::AsmDashboard", "不扣 B");
            const QFontMetricsF fm(p.font());   // 20261012 ZJH 旁注靠边时往里放（不画出画区）
            const double dTagW = fm.horizontalAdvance(strTag);
            const double dTagX = ptB.x() + 9.0 + dTagW > rcPlot.right() ? ptB.x() - 9.0 - dTagW : ptB.x() + 9.0;
            p.drawText(QPointF(dTagX, ptB.y() - 4.0), strTag);
        }
        if (m_vec.isEmpty()) {   // 20261011 ZJH 没有点：说一句
            // 20261028 ZJH P3-g（审核 V12）：原来居中一行灰字，改成空状态（图标 + 标题 + 一行说明）
            paintEmptyState(p, rcPlot.toAlignedRect(), QString::fromLatin1(icons::kInbox), QCoreApplication::translate("quartz::ui::AsmDashboard", "还没有残差"),   // 20261028 ZJH 画在散点区里
                            QCoreApplication::translate("quartz::ui::AsmDashboard", "复检跑过之后，每一拍的残差点在这里"), devicePixelRatioF());   // 20261028 ZJH 说明与缩放比
        }
    }

private:
    QVector<align::Pose> m_vec;          // 20261011 ZJH 点（最旧在前）
    double m_dLimitMm = kResidualLimitMm;   // 20261011 ZJH 门限
    bool m_bBias = false;                   // 20261012 ZJH Q7-T5 画不画 B 的十字
    align::Pose m_poseBias;                 // 20261012 ZJH Q7-T5 十字位置（残差口径）
};

AsmDashboard::AsmDashboard(QWidget* pParent) : QWidget(pParent) {
    buildUi();
    m_pPoll = new QTimer(this);   // 20261011 ZJH 上屏时取状态
    m_pPoll->setInterval(kPollMs);
    connect(m_pPoll, &QTimer::timeout, this, &AsmDashboard::refreshNow);
    m_pTplPoll = new QTimer(this);   // 20261011 ZJH 上屏时重算模板行
    m_pTplPoll->setInterval(kTplPollMs);
    connect(m_pTplPoll, &QTimer::timeout, this, &AsmDashboard::refreshTemplates);
    m_pHintTimer = new QTimer(this);   // 20261011 ZJH 提示自清
    m_pHintTimer->setSingleShot(true);
    m_pHintTimer->setInterval(kHintMs);
    connect(m_pHintTimer, &QTimer::timeout, this, [this] { m_pHint->clear(); });
    setStation(QString(), assembly::AssemblyDef());   // 20261011 ZJH 缺省：还没有装配工位
}

void AsmDashboard::buildUi() {
    auto* pOuter = new QVBoxLayout(this);
    pOuter->setContentsMargins(0, 0, 0, 0);
    auto* pScroll = new QScrollArea(this);   // 20261011 ZJH 整块在滚动区里：内容再长也不撑窗口
    pScroll->setWidgetResizable(true);
    pScroll->setFrameShape(QFrame::NoFrame);
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    pOuter->addWidget(pScroll);
    auto* pContent = new QWidget(pScroll);
    auto* pLay = new QVBoxLayout(pContent);
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLay->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    pScroll->setWidget(pContent);

    // ---- 20261011 ZJH 标题与状态 ----
    auto* pHead = new QHBoxLayout();
    m_pTitle = new ElidedChip(pContent);
    QFont fTitle = m_pTitle->font();
    fTitle.setBold(true);
    m_pTitle->setFont(fTitle);
    m_pState = new ElidedChip(pContent);
    pHead->addWidget(m_pTitle, 1);
    pHead->addWidget(m_pState, 0);
    pLay->addLayout(pHead);
    m_pNone = wrapLabel(pContent);   // 20261011 ZJH 方案里没有装配工位时的说明
    m_pNone->setText(tr("方案里没有装配工位：看板没有可看的。新建装配工位在调机态第三页。"));
    pLay->addWidget(m_pNone);

    m_pBody = new QWidget(pContent);
    auto* pBody = new QVBoxLayout(m_pBody);
    pBody->setContentsMargins(0, 0, 0, 0);
    pBody->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    pLay->addWidget(m_pBody);
    pLay->addStretch(1);

    // ---- 20261011 ZJH 运行 ----
    pBody->addWidget(sectionTitle(tr("运行"), m_pBody));
    auto* pRunRow = new QHBoxLayout();
    m_pBtnSingle = new QPushButton(tr("单次触发"), m_pBody);
    m_pBtnSingle->setProperty("primary", true);
    m_pBtnGolden = new QPushButton(tr("金标巡检"), m_pBody);
    // 20261012 ZJH Q6-T7：接上了——就地对各位置当前一帧与金样比（精度体检第 1 步同一个比对函数），结论写在下面那一行
    m_pBtnGolden->setToolTip(tr("各拍照位置拍一帧与金样比（梯度峰值、灰度）：看成像有没有漂。会借装配工位几秒，这期间 PLC 动作回忙"));
    m_pBtnDiag = new QPushButton(tr("精度体检"), m_pBody);
    m_pBtnDiag->setToolTip(tr("进调机态的精度体检页：九步精度排查（对金样 → 重复性 → … → 当量与间隙），结果导出报告"));
    pRunRow->addWidget(m_pBtnSingle);
    pRunRow->addWidget(m_pBtnGolden);
    pRunRow->addWidget(m_pBtnDiag);
    pRunRow->addStretch(1);
    pBody->addLayout(pRunRow);
    m_pGoldenResult = wrapLabel(m_pBody);   // 20261012 ZJH Q6-T7：金标巡检的结论（折行，不撑宽；一直留着）
    pBody->addWidget(m_pGoldenResult);
    m_pShot = wrapLabel(m_pBody);           // 20261013 ZJH Q10a-T6 「拍照」一行（追踪变了才刷）
    // 20261014 ZJH Q10a 评审 B-I6 / B-M8：数位置；叫法统一成「并行软触发」
    m_pShot->setToolTip(tr("最近一次拍照：几个位置、最慢的那个从被戳到帧到主机多久、各位置帧时刻差多少（并行软触发时约一次触发调用；硬触发同步时只剩传输的散布）"));
    m_pShot->setText(asmShotSummary({}));
    pBody->addWidget(m_pShot);
    auto* pProdRow = new QHBoxLayout();
    pProdRow->addWidget(new QLabel(tr("品种"), m_pBody));
    m_pProduct = new QComboBox(m_pBody);
    m_pProduct->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261011 ZJH 长品种名不撑宽
    m_pProduct->setMinimumContentsLength(6);
    pProdRow->addWidget(m_pProduct, 1);
    pBody->addLayout(pProdRow);
    m_pHint = wrapLabel(m_pBody);
    pBody->addWidget(m_pHint);
    connect(m_pBtnSingle, &QPushButton::clicked, this, &AsmDashboard::onSingleTrigger);
    // 20261012 ZJH Q6-T7：巡检——按钮先灰、写「巡检中」，结论由宿主交回
    connect(m_pBtnGolden, &QPushButton::clicked, this, [this]() {
        if (m_strStation.isEmpty()) return;
        if (m_bPatrolling) {   // 20261012 ZJH 评审 B-I3：巡检在跑：这颗按钮是「中止巡检」
            if (m_strPatrolStation == m_strStation) emit goldenPatrolAbortRequested(m_strStation);
            return;
        }
        m_bPatrolling = true;
        m_strPatrolStation = m_strStation;
        m_pBtnGolden->setText(tr("中止巡检"));
        m_pGoldenResult->setText(tr("金标巡检中…"));
        setLabelColor(m_pGoldenResult, toneColor(ResultTone::Dim));
        emit goldenPatrolRequested(m_strStation);
    });
    connect(m_pBtnDiag, &QPushButton::clicked, this, [this]() {
        if (!m_strStation.isEmpty()) emit precisionRequested(m_strStation);   // 宿主切调机态第四页
    });
    connect(m_pProduct, qOverload<int>(&QComboBox::activated), this, &AsmDashboard::onProductActivated);

    // ---- 20261011 ZJH 本节拍判定 ----
    pBody->addWidget(sectionTitle(tr("本节拍判定"), m_pBody));
    m_pVerdictHead = new QLabel(m_pBody);
    applyFontRole(m_pVerdictHead, FontRole::Title);   // 20261028 ZJH P3-a（审核 V1）：原来加粗 ×1.8，改报角色「标题」（14 pt 粗）
    pBody->addWidget(m_pVerdictHead);
    m_pVerdictDetail = new ElidedChip(m_pBody);
    pBody->addWidget(m_pVerdictDetail);
    m_pVerdictReason = wrapLabel(m_pBody);
    pBody->addWidget(m_pVerdictReason);

    // ---- 20261011 ZJH 世界引导量 ----
    m_pGuideTitle = sectionTitle(asmGuidanceTitle(assembly::AssemblyDef()), m_pBody);   // 20261013 ZJH Q9c 评审 B-M4：setStation 按模板换
    pBody->addWidget(m_pGuideTitle);
    auto* pGuide = new QGridLayout();
    for (int i = 0; i < 3; ++i) {
        auto* pName = new QLabel(m_pBody);
        auto* pVal = new QLabel(m_pBody);
        pVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        pGuide->addWidget(pName, i, 0);
        pGuide->addWidget(pVal, i, 1);
        m_vecGuideName.push_back(pName);
        m_vecGuideVal.push_back(pVal);
    }
    pBody->addLayout(pGuide);

    // ---- 20261011 ZJH 运动输出 ----
    pBody->addWidget(sectionTitle(tr("运动输出"), m_pBody));
    m_pMotionGrid = new QGridLayout();
    const QStringList lstHead{tr("轴"), tr("绝对目标"), tr("本次增量")};
    for (int c = 0; c < 3; ++c) {
        auto* pH = new QLabel(lstHead.at(c), m_pBody);
        setLabelColor(pH, Theme::instance().tokens().colorTextDim);
        pH->setAlignment(c == 0 ? (Qt::AlignLeft | Qt::AlignVCenter) : (Qt::AlignRight | Qt::AlignVCenter));
        m_pMotionGrid->addWidget(pH, 0, c);
    }
    // 20261012 ZJH Q4 评审 B-1：按实轴最多根数（4，X1X2Y1Y2）建行，用不上的藏着——原来只建 3 行，四轴 UVW 的 Y2 被静默丢掉
    for (int r = 0; r < align::kStageAxisMax; ++r) {
        for (int c = 0; c < 3; ++c) {
            auto* p = new QLabel(m_pBody);
            p->setAlignment(c == 0 ? (Qt::AlignLeft | Qt::AlignVCenter) : (Qt::AlignRight | Qt::AlignVCenter));
            if (c == 1 && r == 0) p->setWordWrap(true);   // 20261011 ZJH 非 XYθ 平台那一行是句话
            m_pMotionGrid->addWidget(p, r + 1, c);
            m_vecMotion.push_back(p);
        }
    }
    pBody->addLayout(m_pMotionGrid);
    m_pMotionNote = wrapLabel(m_pBody);
    setLabelColor(m_pMotionNote, Theme::instance().tokens().colorTextDim);
    pBody->addWidget(m_pMotionNote);

    // ---- 20261011 ZJH 当前品种的模板 ----
    pBody->addWidget(sectionTitle(tr("当前品种的模板"), m_pBody));
    m_pTplHint = wrapLabel(m_pBody);
    pBody->addWidget(m_pTplHint);
    m_pTplTree = new QTreeWidget(m_pBody);
    m_pTplTree->setColumnCount(2);
    m_pTplTree->setHeaderHidden(true);
    m_pTplTree->setRootIsDecorated(false);
    m_pTplTree->setUniformRowHeights(true);
    m_pTplTree->header()->setStretchLastSection(false);
    m_pTplTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_pTplTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_pTplTree->setTextElideMode(Qt::ElideRight);
    m_pTplTree->setMaximumHeight(120);   // 20261011 ZJH 四五行；多了滚
    pBody->addWidget(m_pTplTree);
    connect(m_pTplTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem) {
        const int nRow = m_pTplTree->indexOfTopLevelItem(pItem);
        if (nRow < 0 || nRow >= m_vecTplRows.size()) return;
        emit templateEditRequested(m_vecTplRows.at(nRow).strStation, m_vecTplRows.at(nRow).strNode);
    });

    // ---- 20261011 ZJH 贴合残差 ----
    pBody->addWidget(sectionTitle(tr("贴合残差（最近 %1 件）").arg(assembly::AsmTriggerHub::kResidualHistory), m_pBody));
    m_pScatter = new AsmResidualScatter(m_pBody);
    pBody->addWidget(m_pScatter);
    m_pResidualText = wrapLabel(m_pBody);
    pBody->addWidget(m_pResidualText);
    m_pEwma = wrapLabel(m_pBody);   // 20261012 ZJH Q7-T5 EWMA 偏置一行（开没开、B 与件数）
    setLabelColor(m_pEwma, Theme::instance().tokens().colorTextDim);
    pBody->addWidget(m_pEwma);

    // ---- 20261011 ZJH 最近触发 ----
    pBody->addWidget(sectionTitle(tr("最近触发（双击看工步）"), m_pBody));
    m_pRecent = new QTreeWidget(m_pBody);
    m_pRecent->setColumnCount(4);
    m_pRecent->setHeaderLabels({tr("时刻"), tr("动作"), tr("结果"), tr("耗时")});
    m_pRecent->setRootIsDecorated(false);
    m_pRecent->setUniformRowHeights(true);
    m_pRecent->header()->setStretchLastSection(true);
    for (int c = 0; c < 3; ++c) m_pRecent->header()->setSectionResizeMode(c, QHeaderView::Interactive);   // 20261011 ZJH 不逐项量内容
    m_pRecent->setColumnWidth(0, 70);
    m_pRecent->setColumnWidth(1, 70);
    m_pRecent->setColumnWidth(2, 60);
    m_pRecent->setMinimumHeight(120);
    pBody->addWidget(m_pRecent);
    connect(m_pRecent, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem) {
        const int nRow = m_pRecent->indexOfTopLevelItem(pItem);
        if (nRow < 0 || nRow >= m_vecRecentSeq.size() || m_strStation.isEmpty()) return;
        emit traceJumpRequested(m_strStation, m_vecRecentSeq.at(nRow));
    });
}

void AsmDashboard::setHooks(AssemblyHooks hooks) {
    m_hooks = std::move(hooks);   // 20261011 ZJH 记下
    m_nTraceRev = ~0ULL;          // 20261011 ZJH 追踪重取
    if (isVisible()) refreshNow();
}

void AsmDashboard::setTemplateService(TemplateStatusService* pService) {
    if (m_pTplService) disconnect(m_pTplService, nullptr, this, nullptr);   // 20261015 ZJH 换服务：旧的不再叫醒看板
    m_pTplService = pService;   // 20261015 ZJH 记下（QPointer）
    if (m_pTplService) connect(m_pTplService, &TemplateStatusService::rowsReady, this, &AsmDashboard::onTemplateServiceRows);   // 20261015 ZJH 新的一份到了再重涂
    if (m_pTplService) connect(m_pTplService, &TemplateStatusService::readSlow, this, [this] {   // 20261015 ZJH Q12c 评审 A-M9：读得慢——重涂一遍写明（没上屏不管）
        if (isVisible() && !m_strStation.isEmpty()) repaintTemplates();
    });
    if (isVisible()) refreshTemplates();   // 20261015 ZJH 上着屏：先按手上那份摆、再要一份新的
}

void AsmDashboard::setStreakFn(StreakFn fn) {
    m_fnStreak = std::move(fn);   // 20261011 ZJH 记下
    repaintTemplates();
}

void AsmDashboard::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    // 20261011 ZJH 工位与定义都没变：不动（左栏每点一下都会叫一次）
    const QString strSig = strStation + QLatin1Char('|') + QString::fromUtf8(QJsonDocument(def.toJson()).toJson(QJsonDocument::Compact));
    if (strSig == m_strDefSig) return;
    m_strDefSig = strSig;
    const bool bStationChanged = strStation != m_strStation;   // 20261011 ZJH 换了工位：上一个工位的结果统统清掉
    m_strStation = strStation;
    m_def = def;
    m_pGuideTitle->setText(asmGuidanceTitle(def));   // 20261013 ZJH Q9c 评审 B-M4：只拾取时下面是料偏差
    m_pTitle->setChipText(strStation.isEmpty() ? tr("装配看板") : tr("装配看板 · %1").arg(strStation));
    m_pNone->setVisible(strStation.isEmpty());
    m_pBody->setVisible(!strStation.isEmpty());
    if (strStation.isEmpty()) m_pState->setChipText(QString());
    if (bStationChanged) {
        m_nTraceRev = ~0ULL;
        m_vecRecentSeq.clear();
        m_pRecent->clear();
        m_pShot->setText(asmShotSummary({}));   // 20261014 ZJH Q10a 评审 B-M5：拍照一行也跟着工位清（下一次取追踪再填）
        m_vecTplRows.clear();
        // 20261012 ZJH 评审 B-M9：巡检结论跟着工位走——显示这个工位上一次的（没巡检过空着；正在巡检的那个说「巡检中」）
        if (m_bPatrolling && m_strPatrolStation == strStation) {
            m_pGoldenResult->setText(tr("金标巡检中…"));
            setLabelColor(m_pGoldenResult, toneColor(ResultTone::Dim));
        } else if (m_hashGolden.contains(strStation)) {
            const QPair<QString, bool> last = m_hashGolden.value(strStation);
            m_pGoldenResult->setText(last.first);
            setLabelColor(m_pGoldenResult, toneColor(last.second ? ResultTone::Ok : ResultTone::Ng));
        } else {
            m_pGoldenResult->clear();
        }
        applyStatus(AsmStatusView());   // 20261011 ZJH 先摆成「还没有触发」，下一次取状态再填
    }
    if (isVisible()) {
        refreshNow();
        refreshTemplates();
    }
}

void AsmDashboard::refreshNow() {
    if (m_strStation.isEmpty()) return;   // 20261011 ZJH 没有装配工位：没什么可取
    if (!m_hooks.fnStatus) {              // 20261011 ZJH 没接上：如实说，按钮灰
        AsmStatusView v;
        applyStatus(v);
        return;
    }
    const AsmStatusView v = m_hooks.fnStatus(m_strStation);   // 20261011 ZJH 只读快照
    applyStatus(v);
    if (m_hooks.fnTrace && v.nTraceRev != m_nTraceRev) {      // 20261011 ZJH 追踪变了才重取
        m_nTraceRev = v.nTraceRev;
        applyTrace(m_hooks.fnTrace(m_strStation));
    }
}

void AsmDashboard::applyStatus(const AsmStatusView& v) {
    const bool bHooked = static_cast<bool>(m_hooks.fnStatus) && static_cast<bool>(m_hooks.fnFire);   // 20261011 ZJH 接上了
    ResultTone eTone = ResultTone::Dim;
    m_pState->setChipText(asmStateText(v, bHooked, &eTone));   // 20261011 ZJH 空闲 / 忙 / 产线停着 / 没装配 / 没接上
    setLabelColor(m_pState, toneColor(eTone));
    m_bBusy = v.bBusy;
    // 20261011 ZJH 单次触发：能发（装配上、产线在跑、不忙）才亮；悬停说发什么，灰着时再说为什么
    QString strWhat;
    asmSingleTriggerAction(m_def, &strWhat);
    const bool bCan = bHooked && asmCanFire(v);
    m_pBtnSingle->setEnabled(bCan);
    m_pBtnSingle->setToolTip(bCan ? strWhat : QStringLiteral("%1\n%2").arg(strWhat, asmStateText(v, bHooked, nullptr)));   // i18n: skip（拼接）
    // 20261012 ZJH Q6-T7：巡检同单次触发一样要「能发」（借中枢要它不忙）。
    // 20261012 ZJH 评审 B-I3：巡检在跑时这颗按钮是「中止巡检」——看的正是在巡检的那个工位就亮着（中枢被借着、不能发也要能停）
    const bool bPatrolHere = m_bPatrolling && m_strPatrolStation == m_strStation;
    m_pBtnGolden->setText(bPatrolHere ? tr("中止巡检") : tr("金标巡检"));
    m_pBtnGolden->setEnabled(bPatrolHere || (bCan && !m_bPatrolling));
    m_pBtnDiag->setEnabled(!m_strStation.isEmpty());
    // 20261011 ZJH 品种下拉：表变了重填；当前品种跟上；忙时不能换
    {
        m_bSyncing = true;
        QStringList lstNow;
        for (int i = 0; i < m_pProduct->count(); ++i) lstNow << m_pProduct->itemText(i);
        if (lstNow != v.lstProducts) {
            m_pProduct->clear();
            m_pProduct->addItems(v.lstProducts);
        }
        if (v.nProduct >= 0 && v.nProduct < m_pProduct->count()) m_pProduct->setCurrentIndex(v.nProduct);
        m_pProduct->setEnabled(static_cast<bool>(m_hooks.fnSelectProduct) && v.bHasRuntime && !v.bBusy);
        m_bSyncing = false;
    }
    // 20261011 ZJH 本节拍判定
    const AsmVerdictLines vl = asmVerdictLines(v);
    m_pVerdictHead->setText(vl.strHead);
    setLabelColor(m_pVerdictHead, vl.bHasRun ? (vl.bOk ? toneColor(ResultTone::Ok) : toneColor(ResultTone::Ng)) : toneColor(ResultTone::Dim));
    m_pVerdictDetail->setChipText(vl.strDetail);
    m_pVerdictDetail->setVisible(!vl.strDetail.isEmpty());
    m_pVerdictReason->setText(vl.strReason);
    m_pVerdictReason->setVisible(!vl.strReason.isEmpty());
    setLabelColor(m_pVerdictReason, toneColor(ResultTone::Ng));
    // 20261011 ZJH 世界引导量
    const QVector<AsmValueRow> vecGuide = asmGuidanceRows(m_def, v);   // 20261013 ZJH Q9c-T6 只拾取取拾取的料偏差
    for (int i = 0; i < m_vecGuideVal.size(); ++i) {
        const bool bHas = i < vecGuide.size();
        m_vecGuideName.at(i)->setText(bHas ? vecGuide.at(i).strName : QString());
        m_vecGuideVal.at(i)->setText(bHas ? vecGuide.at(i).strValue : QString());
    }
    // 20261011 ZJH 运动输出（XYθ 三行；UVW / θXY 按实轴根数，四轴四行；转不到只用第一行写原因）
    QString strNote;
    const QVector<AsmMotionRow> vecMotion = asmMotionRows(m_def, v, &strNote);
    for (int r = 0; r < align::kStageAxisMax; ++r) {
        const bool bHas = r < vecMotion.size();
        QLabel* pAxis = m_vecMotion.at(r * 3);
        QLabel* pTarget = m_vecMotion.at(r * 3 + 1);
        QLabel* pDelta = m_vecMotion.at(r * 3 + 2);
        pAxis->setText(bHas ? vecMotion.at(r).strAxis : QString());
        pTarget->setText(bHas ? vecMotion.at(r).strTarget : QString());
        pDelta->setText(bHas ? vecMotion.at(r).strDelta : QString());
        for (QLabel* p : {pAxis, pTarget, pDelta}) p->setVisible(bHas);
    }
    m_pMotionNote->setText(strNote);
    // 20261011 ZJH 贴合残差
    m_pScatter->setData(v.vecResiduals, kResidualLimitMm);
    m_pResidualText->setText(asmResidualSummary(v.vecResiduals, kResidualLimitMm).strText);
    // 20261012 ZJH Q7-T5 EWMA 偏置：散点上画「不扣 B」的十字（开着且学过），下面一行说 B 与件数（到了总量限幅用警示色）
    const abi::ParamSet psComp = m_hooks.fnNodeParams ? m_hooks.fnNodeParams(m_strStation, assembly::trunk::kCompensate) : abi::ParamSet();
    const AsmEwmaLine el = asmEwmaLine(m_def, v.vars.ewma, psComp, v.bHasRuntime);
    m_pScatter->setBias(el.bMarker, el.poseMarker);
    m_pEwma->setText(el.bMarker ? el.strText + tr("（散点上「不扣 B」的十字在 %1：不扣 B 时复检会落的位置）").arg(asmEwmaUmText(el.poseMarker))
                                : el.strText);
    setLabelColor(m_pEwma, el.bWarn ? toneColor(ResultTone::Warn) : Theme::instance().tokens().colorTextDim);
}

QString AsmDashboard::shotText() const { return m_pShot->text(); }   // 20261013 ZJH Q10a-T6

void AsmDashboard::applyTrace(const QVector<assembly::AsmTraceEntry>& vecTrace) {
    m_pShot->setText(asmShotSummary(vecTrace));   // 20261013 ZJH Q10a-T6 拍照节拍
    const QVector<AsmRecentTriggerRow> vecRows = asmRecentTriggerRows(vecTrace, kRecentRows);   // 20261011 ZJH 最新在前、至多 8 条
    m_pRecent->clear();   // 20261011 ZJH 至多 8 行，整表重填很便宜
    m_vecRecentSeq.clear();
    const qreal dDpr = devicePixelRatioF();
    for (const AsmRecentTriggerRow& r : vecRows) {
        auto* pItem = new QTreeWidgetItem(m_pRecent, {r.row.strTime, r.row.strAction, r.row.strResult, r.row.strCost});
        pItem->setToolTip(1, QStringLiteral("%1 · %2").arg(r.row.strAction, r.row.strSource));   // i18n: skip（拼接）
        pItem->setForeground(2, toneColor(r.row.eTone));
        pItem->setIcon(2, dotIcon(toneColor(r.row.eTone), dDpr));
        m_vecRecentSeq.push_back(r.nRunSeq);
    }
}

void AsmDashboard::refreshTemplates() {
    if (m_strStation.isEmpty()) return;   // 20261011 ZJH 没有装配工位
    pullTemplateRows();   // 20261015 ZJH Q12c-T3 先按服务手上那份过滤重涂（换工位立刻有；没接服务写「没接上」）
    if (m_pTplService) m_pTplService->request();   // 20261015 ZJH 再要一份新的（后台读，到了 onTemplateServiceRows 再重涂）
}

void AsmDashboard::pullTemplateRows() {
    m_vecTplRows.clear();   // 20261015 ZJH 重取
    if (m_pTplService) {    // 20261015 ZJH 只要这个装配工位那一组（位置工位的 Mark 与卡槽；服务交的是全方案的；还没交过 = 空，repaintTemplates 写「读取中」）
        const QVector<TemplateStatusRow> vecAll = m_pTplService->rows();   // 20261015 ZJH 服务手上那份（隐式共享）
        for (const TemplateStatusRow& r : vecAll) {   // 20261015 ZJH 逐行：分组键是本装配工位的才要
            if (r.strGroupKey == m_strStation) m_vecTplRows.push_back(r);   // 20261015 ZJH 收下
        }
    }
    repaintTemplates();   // 20261015 ZJH 按连续失败数重涂
}

void AsmDashboard::onTemplateServiceRows() {
    if (!isVisible() || m_strStation.isEmpty()) return;   // 20261015 ZJH 没上屏 / 没有装配工位：不涂（上屏时 refreshTemplates 会取）
    pullTemplateRows();
}

void AsmDashboard::noteStreaksChanged() {
    if (isVisible()) repaintTemplates();   // 20261011 ZJH 只重涂（至多几行），不读盘
}

void AsmDashboard::repaintTemplates() {
    if (!m_pTplService) {   // 20261011 ZJH 没接上（20261015 ZJH Q12c-T3 没接模板状态服务）
        m_pTplHint->setText(tr("没接上：模板状态的来源还没给"));
        m_pTplHint->show();
        m_pTplTree->hide();
        return;
    }
    if (m_vecTplRows.isEmpty()) {   // 20261011 ZJH 这一组没有要训练的模板（20261015 ZJH Q12c-T3 接了服务还没交过：读取中）
        m_pTplHint->setText(m_pTplService && !m_pTplService->hasRows() ? tr("读取中…") : tr("这个装配工位没有要训练的模板"));
        m_pTplHint->show();
        m_pTplTree->hide();
        return;
    }
    // 20261015 ZJH Q12c 评审 A-M9：有行时说明只用来写「读得慢」（读回来重涂时收起）；会折行的标签，不撑宽
    if (m_pTplService && m_pTplService->isReadSlow()) {
        const int nSec = static_cast<int>(m_pTplService->readingForMs() / 1000);   // 20261015 ZJH 读了几秒
        m_pTplHint->setText(tr("版本库读了 %1 秒还没回来（网络盘？）：下面是上次读到的").arg(nSec));
        m_pTplHint->show();
    } else {
        m_pTplHint->hide();
    }
    m_pTplTree->show();
    while (m_pTplTree->topLevelItemCount() > m_vecTplRows.size()) delete m_pTplTree->takeTopLevelItem(m_pTplTree->topLevelItemCount() - 1);
    while (m_pTplTree->topLevelItemCount() < m_vecTplRows.size()) new QTreeWidgetItem(m_pTplTree);
    const ThemeTokens& t = Theme::instance().tokens();
    const qreal dDpr = devicePixelRatioF();
    for (int i = 0; i < m_vecTplRows.size(); ++i) {   // 20261011 ZJH 逐行：连续失败数现取
        TemplateStatusRow& r = m_vecTplRows[i];
        r.nFailStreak = m_fnStreak ? m_fnStreak(r.strStation, r.strNode) : 0;
        const bool bAlarm = r.nFailStreak >= TemplateFailTracker::kAlarmStreak;
        const bool bWarn = !bAlarm && (r.bBacktestFailed || r.bProblem);
        const QString strState = bAlarm ? tr("连续 %1 件没找到").arg(r.nFailStreak)
                                        : (r.strBacktest.isEmpty() ? r.strVersion : QStringLiteral("%1 · %2").arg(r.strVersion, r.strBacktest));   // i18n: skip（拼接）
        QTreeWidgetItem* pItem = m_pTplTree->topLevelItem(i);
        pItem->setText(0, r.strLabel);
        pItem->setText(1, strState);
        pItem->setToolTip(0, QStringLiteral("%1 / %2").arg(r.strStation, r.strNode));   // i18n: skip（工位 / 节点）
        pItem->setToolTip(1, strState);
        const QColor col = bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorText);
        pItem->setForeground(0, col);
        pItem->setForeground(1, col);
        pItem->setIcon(0, dotIcon(bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorOkText), dDpr));
    }
}

void AsmDashboard::onSingleTrigger() {
    if (!m_hooks.fnFire || m_strStation.isEmpty()) {   // 20261011 ZJH 没接上
        setHint(tr("没接上：发不了动作"), true);
        return;
    }
    const assembly::AsmAction eAction = asmSingleTriggerAction(m_def, nullptr);   // 20261011 ZJH 有闭环段发全流程，没有发计算
    QString strErr;
    if (!m_hooks.fnFire(m_strStation, eAction, &strErr)) {   // 20261011 ZJH 忙 / 没装配 / 段没生成：标红，不弹框
        setHint(tr("没发出去：%1").arg(strErr), true);
        return;
    }
    setHint(tr("已发「%1」").arg(assembly::actionText(eAction)), false);
    m_pBtnSingle->setEnabled(false);   // 20261011 ZJH 跑着：等下一次取状态再亮
}

void AsmDashboard::onProductActivated(int nIndex) {
    if (m_bSyncing || nIndex < 0) return;   // 20261011 ZJH 程序化改的不算
    if (!m_hooks.fnSelectProduct || m_strStation.isEmpty()) {
        setHint(tr("没接上：换不了品种"), true);
        return;
    }
    QString strErr;
    if (!m_hooks.fnSelectProduct(m_strStation, nIndex, &strErr)) {   // 20261011 ZJH 忙 / 越界：拒并说原因（下一次取状态把下拉掰回去）
        setHint(tr("没换成：%1").arg(strErr), true);
        return;
    }
    setHint(tr("已换到「%1」").arg(m_pProduct->itemText(nIndex)), false);
    // 20261011 ZJH 按品种的模板跟着换。20261015 ZJH Q12c-T3：在读的那次是旧品种的快照，作废并马上补读（到了再重涂）
    if (m_pTplService) m_pTplService->invalidate();
}

void AsmDashboard::setHint(const QString& strText, bool bError) {
    m_pHint->setText(strText);
    setLabelColor(m_pHint, bError ? toneColor(ResultTone::Ng) : toneColor(ResultTone::Dim));
    m_pHintTimer->start();   // 20261011 ZJH 5 秒后清（每次重新计时）
}

void AsmDashboard::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);
    refreshNow();          // 20261011 ZJH 上屏：立刻取一次
    refreshTemplates();
    m_pPoll->start();      // 20261011 ZJH 开始定时
    m_pTplPoll->start();
}

void AsmDashboard::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);
    m_pPoll->stop();       // 20261011 ZJH 下屏不取
    m_pTplPoll->stop();
}

// ---------------------------------------------------------------- 用例读 / 按

QString AsmDashboard::verdictHead() const { return m_pVerdictHead->text(); }
QString AsmDashboard::verdictDetail() const { return m_pVerdictDetail->chipText(); }
QString AsmDashboard::verdictReason() const { return m_pVerdictReason->text(); }

QString AsmDashboard::guidanceTitle() const { return m_pGuideTitle->text(); }   // 20261013 ZJH Q9c 评审 B-M4

QStringList AsmDashboard::guidanceTexts() const {
    QStringList lst;
    for (int i = 0; i < m_vecGuideVal.size(); ++i) {
        if (!m_vecGuideName.at(i)->text().isEmpty()) lst << QStringLiteral("%1 %2").arg(m_vecGuideName.at(i)->text(), m_vecGuideVal.at(i)->text());   // i18n: skip（用例读）
    }
    return lst;
}

QStringList AsmDashboard::motionTexts() const {
    QStringList lst;
    for (int r = 0; r < align::kStageAxisMax; ++r) {   // 20261012 ZJH Q4 评审 B-1：四行都读
        if (m_vecMotion.at(r * 3)->isHidden()) continue;   // 20261011 ZJH 没用的行
        lst << QStringLiteral("%1 %2 %3").arg(m_vecMotion.at(r * 3)->text(), m_vecMotion.at(r * 3 + 1)->text(), m_vecMotion.at(r * 3 + 2)->text());   // i18n: skip（用例读）
    }
    return lst;
}

QString AsmDashboard::motionNote() const { return m_pMotionNote->text(); }

QStringList AsmDashboard::templateTexts() const {
    QStringList lst;
    for (int i = 0; i < m_pTplTree->topLevelItemCount(); ++i) {
        lst << QStringLiteral("%1 | %2").arg(m_pTplTree->topLevelItem(i)->text(0), m_pTplTree->topLevelItem(i)->text(1));   // i18n: skip（用例读）
    }
    return lst;
}

QString AsmDashboard::templateHintText() const {
    return m_pTplHint->isHidden() ? QString() : m_pTplHint->text();   // 20261015 ZJH 说明藏着 = 摆着表（表项在说明露出时不清，不能只看表）
}

int AsmDashboard::residualPointCount() const { return m_pScatter->pointCount(); }
QString AsmDashboard::residualText() const { return m_pResidualText->text(); }
QString AsmDashboard::ewmaText() const { return m_pEwma->text(); }                 // 20261012 ZJH Q7-T5 EWMA 偏置一行
bool AsmDashboard::biasMarkerShown() const { return m_pScatter->biasShown(); }     // 20261012 ZJH Q7-T5 散点上画着十字
align::Pose AsmDashboard::biasMarkerPose() const { return m_pScatter->biasPose(); } // 20261012 ZJH Q7 评审 B-T3：十字位置
bool AsmDashboard::biasMarkerPinned() const { return m_pScatter->biasPinned(); }   // 20261012 ZJH Q7 评审 B-I1：钉在边上

QStringList AsmDashboard::recentTexts() const {
    QStringList lst;
    for (int i = 0; i < m_pRecent->topLevelItemCount(); ++i) {
        const QTreeWidgetItem* p = m_pRecent->topLevelItem(i);
        lst << QStringLiteral("%1 %2 %3 %4").arg(p->text(0), p->text(1), p->text(2), p->text(3));   // i18n: skip（用例读）
    }
    return lst;
}

quint64 AsmDashboard::recentRunSeq(int nRow) const {
    return (nRow >= 0 && nRow < m_vecRecentSeq.size()) ? m_vecRecentSeq.at(nRow) : 0;
}

bool AsmDashboard::activateRecent(int nRow) {
    QTreeWidgetItem* pItem = m_pRecent->topLevelItem(nRow);
    if (!pItem) return false;                         // 20261011 ZJH 越界
    emit m_pRecent->itemDoubleClicked(pItem, 0);      // 20261011 ZJH 与双击同一条路
    return true;
}

bool AsmDashboard::singleTriggerEnabled() const { return m_pBtnSingle->isEnabled(); }
QString AsmDashboard::singleTriggerTip() const { return m_pBtnSingle->toolTip(); }

bool AsmDashboard::clickSingleTrigger() {
    if (!m_pBtnSingle->isEnabled() || m_pBody->isHidden()) return false;   // 20261011 ZJH 灰着 / 没有装配工位
    m_pBtnSingle->click();
    return true;
}

bool AsmDashboard::goldenEnabled() const { return m_pBtnGolden->isEnabled(); }
QString AsmDashboard::goldenTip() const { return m_pBtnGolden->toolTip(); }
bool AsmDashboard::diagEnabled() const { return m_pBtnDiag->isEnabled(); }
QString AsmDashboard::diagTip() const { return m_pBtnDiag->toolTip(); }
QString AsmDashboard::hintText() const { return m_pHint->text(); }

bool AsmDashboard::clickGolden() {
    if (!m_pBtnGolden->isEnabled() || m_pBody->isHidden()) return false;   // 20261012 ZJH 灰着 / 没有装配工位
    m_pBtnGolden->click();
    return true;
}

bool AsmDashboard::clickDiag() {
    if (!m_pBtnDiag->isEnabled() || m_pBody->isHidden()) return false;   // 20261012 ZJH 灰着 / 没有装配工位
    m_pBtnDiag->click();
    return true;
}

void AsmDashboard::showGoldenResult(const QString& strStation, const QString& strText, bool bPass) {
    if (strStation == m_strPatrolStation) {   // 20261012 ZJH 在巡检的那个工位交回了：巡检完了，按钮等下一次取状态再亮
        m_bPatrolling = false;
        m_strPatrolStation.clear();
        m_pBtnGolden->setText(tr("金标巡检"));
    }
    m_hashGolden.insert(strStation, qMakePair(strText, bPass));   // 20261012 ZJH 评审 B-M9：按工位记
    if (strStation != m_strStation) return;                        // 看的不是它：等换回来再显示
    m_pGoldenResult->setText(strText);
    setLabelColor(m_pGoldenResult, toneColor(bPass ? ResultTone::Ok : ResultTone::Ng));
}

// 20261019 ZJH Q14b 评审 A-M5：宿主没接这次巡检（见头文件）
void AsmDashboard::cancelGoldenRequest(const QString& strStation) {
    if (!m_bPatrolling || strStation != m_strPatrolStation) return;   // 20261019 ZJH 不是在等的那一次：不动
    m_bPatrolling = false;                     // 20261019 ZJH 不在巡检了
    m_strPatrolStation.clear();                // 20261019 ZJH 清掉在等的工位
    m_pBtnGolden->setText(tr("金标巡检"));     // 20261019 ZJH 按钮回原样（下一次取状态再定亮不亮）
    if (strStation != m_strStation) return;    // 20261019 ZJH 看的不是它：结论不用动
    if (m_hashGolden.contains(strStation)) {   // 20261019 ZJH 有上一次的结论：放回去（颜色也照上一次）
        const QPair<QString, bool> last = m_hashGolden.value(strStation);   // 20261019 ZJH 上一次的结论与通过与否
        m_pGoldenResult->setText(last.first);   // 20261019 ZJH 字
        setLabelColor(m_pGoldenResult, toneColor(last.second ? ResultTone::Ok : ResultTone::Ng));   // 20261019 ZJH 颜色
    } else {
        m_pGoldenResult->clear();   // 20261019 ZJH 没巡检过：空着
    }
}

QString AsmDashboard::goldenResultText() const { return m_pGoldenResult->text(); }
QString AsmDashboard::goldenButtonText() const { return m_pBtnGolden->text(); }
QString AsmDashboard::stateText() const { return m_pState->chipText(); }

}  // namespace quartz::ui
