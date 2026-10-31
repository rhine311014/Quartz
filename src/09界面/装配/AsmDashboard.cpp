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
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的色板
    switch (eTone) {  // 20261031 ZJH 按语气取色
    case ResultTone::Ok: return t.colorOkText;       // 20261011 ZJH 绿
    case ResultTone::Ng: return t.colorNgText;       // 20261011 ZJH 红
    case ResultTone::Warn: return t.colorWarnText;   // 20261011 ZJH 琥珀
    case ResultTone::Dim: return t.colorTextDim;     // 20261011 ZJH 次要灰
    }
    return t.colorText;   // 20261011 ZJH 越界值：正文色
}

// 20261011 ZJH 段标题（粗体）
QLabel* sectionTitle(const QString& strText, QWidget* pParent) {
    auto* p = new QLabel(strText, pParent);  // 20261031 ZJH 新建标签
    QFont f = p->font();                     // 20261031 ZJH 取它的字体
    f.setBold(true);  // 20261031 ZJH 加粗
    p->setFont(f);    // 20261031 ZJH 写回字体
    return p;         // 20261031 ZJH 交回段标题
}

// 20261011 ZJH 折行标签（长句不撑宽）
QLabel* wrapLabel(QWidget* pParent) {
    auto* p = new QLabel(pParent);  // 20261031 ZJH 新建标签
    p->setWordWrap(true);           // 20261031 ZJH 长句自动折行
    p->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 文字可以用鼠标选中复制
    return p;                       // 20261031 ZJH 交回折行标签
}

// 20261011 ZJH 标签文字色（主题色经样式表；换主题时下一次刷新跟上）
void setLabelColor(QLabel* p, const QColor& col) {
    p->setStyleSheet(QStringLiteral("color: %1;").arg(col.name()));   // i18n: skip（样式表）
}

}  // namespace

// 20261011 ZJH 贴合残差散点：横 ΔX、纵 ΔY（µm），±门限虚线框，框外点红、框内点绿，最新那一点描边。自己画（点少、要精确）
class AsmResidualScatter : public QWidget {
public:
    // 20261031 ZJH 构造：只设最小高度
    explicit AsmResidualScatter(QWidget* pParent) : QWidget(pParent) {
        setMinimumHeight(150);   // 20261011 ZJH 太矮看不出分布
    }
    QSize sizeHint() const override { return QSize(220, 200); }  // 20261031 ZJH 建议尺寸：宽 220、高 200
    // 20261011 ZJH 换一组点（最旧在前）
    void setData(const QVector<align::Pose>& vec, double dLimitMm) {
        m_vec = vec;  // 20261031 ZJH 记下点
        m_dLimitMm = dLimitMm;  // 20261031 ZJH 记下门限（mm）
        update();               // 20261031 ZJH 请求重画
    }
    int pointCount() const { return static_cast<int>(m_vec.size()); }  // 20261031 ZJH 散点上的点数
    // 20261012 ZJH Q7-T5 B 的十字（残差口径；bShow 假 = 不画）
    void setBias(bool bShow, const align::Pose& pose) {
        if (bShow == m_bBias && pose.dX == m_poseBias.dX && pose.dY == m_poseBias.dY) return;   // 20261012 ZJH 没变不重画（200 ms 一次）
        m_bBias = bShow;  // 20261031 ZJH 记下画不画
        m_poseBias = pose;  // 20261031 ZJH 记下十字位置
        update();           // 20261031 ZJH 请求重画
    }
    bool biasShown() const { return m_bBias; }            // 20261031 ZJH 画没画十字
    align::Pose biasPose() const { return m_poseBias; }   // 20261012 ZJH Q7 评审 B-T3：交来的十字位置（钉边前）
    // 20261012 ZJH Q7 评审 B-I1：十字出了量程、钉在边上（与画的时候同一个纯函数）
    bool biasPinned() const { return m_bBias && asmScatterRange(m_vec, m_dLimitMm, m_bBias, m_poseBias).bMarkerPinned; }

protected:
    // 20261031 ZJH 自画：画区与框、十字轴、门限框与刻度字、各残差点、偏置十字，没有点时画空状态
    void paintEvent(QPaintEvent* pEvent) override {
        Q_UNUSED(pEvent);  // 20261031 ZJH 不用事件参数
        QPainter p(this);  // 20261031 ZJH 在本控件上画
        p.setRenderHint(QPainter::Antialiasing, true);                     // 20261031 ZJH 抗锯齿
        const ThemeTokens& t = Theme::instance().tokens();                 // 20261031 ZJH 当前主题的色板
        const int nSide = std::max(10, std::min(width(), height()) - 8);   // 20261011 ZJH 正方形画区（等比，圆就是圆）
        const QRectF rcPlot((width() - nSide) / 2.0, (height() - nSide) / 2.0, nSide, nSide);  // 20261031 ZJH 正方形画区居中
        p.fillRect(rcPlot, t.colorPanel);  // 20261031 ZJH 画区底色
        p.setPen(QPen(t.colorBorder, 1.0));  // 20261031 ZJH 边框笔
        p.drawRect(rcPlot);                  // 20261031 ZJH 画区外框
        // 20261011 ZJH 量程：门限的 1.5 倍，点更远就放到最远点的 1.1 倍（框外的点也画得进来）。
        // 20261012 ZJH Q7 评审 B-I1：十字不撑量程（收敛后的残差点不被压成一团），出了量程钉在边上——同 asmScatterRange 纯函数
        const AsmScatterRange sr = asmScatterRange(m_vec, m_dLimitMm, m_bBias, m_poseBias);
        const double dRangeMm = sr.dRangeMm;  // 20261031 ZJH 半边量程（mm）
        const double dScale = (nSide / 2.0) / std::max(1e-9, dRangeMm);   // 20261011 ZJH 每毫米多少像素
        const QPointF ptC = rcPlot.center();  // 20261031 ZJH 画区中心 = 原点
        // 20261011 ZJH 十字轴
        p.setPen(QPen(t.colorTextDim, 1.0, Qt::DotLine));
        p.drawLine(QPointF(rcPlot.left(), ptC.y()), QPointF(rcPlot.right(), ptC.y()));  // 20261031 ZJH 横轴
        p.drawLine(QPointF(ptC.x(), rcPlot.top()), QPointF(ptC.x(), rcPlot.bottom()));  // 20261031 ZJH 纵轴
        // 20261011 ZJH 门限框（虚线）
        const double dHalf = m_dLimitMm * dScale;
        p.setPen(QPen(t.colorWarnText, 1.2, Qt::DashLine));  // 20261031 ZJH 警示色虚线笔
        p.setBrush(Qt::NoBrush);  // 20261031 ZJH 框内不填充
        p.drawRect(QRectF(ptC.x() - dHalf, ptC.y() - dHalf, 2 * dHalf, 2 * dHalf));  // 20261031 ZJH 以中心为准画正方形门限框
        // 20261011 ZJH 刻度字：门限 µm
        p.setPen(t.colorTextDim);
        // 20261031 ZJH 左上角写门限
        p.drawText(QRectF(rcPlot.left() + 4, rcPlot.top() + 2, nSide - 8, 16), Qt::AlignLeft | Qt::AlignTop,
                   QStringLiteral("±%1 µm").arg(m_dLimitMm * 1000.0, 0, 'f', 0));   // i18n: skip（单位）
        // 20261011 ZJH 点：框外红、框内绿；ΔY 向上为正（屏幕 y 向下，取反）
        for (int i = 0; i < m_vec.size(); ++i) {
            const align::Pose& d = m_vec.at(i);  // 20261031 ZJH 第 i 个残差点
            const bool bOut = std::abs(d.dX) > m_dLimitMm || std::abs(d.dY) > m_dLimitMm;  // 20261031 ZJH 有一个方向超门限就算框外
            const QPointF pt(ptC.x() + d.dX * dScale, ptC.y() - d.dY * dScale);            // 20261031 ZJH 换成屏幕坐标
            const QColor col = bOut ? t.colorNgText : t.colorOkText;                       // 20261031 ZJH 框外红、框内绿
            p.setPen(Qt::NoPen);  // 20261031 ZJH 点不描边
            p.setBrush(col);      // 20261031 ZJH 点的填充色
            const double dR = (i == m_vec.size() - 1) ? 4.5 : 3.0;   // 20261011 ZJH 最新那一点大一号
            p.drawEllipse(pt, dR, dR);     // 20261031 ZJH 画点
            if (i == m_vec.size() - 1) {   // 20261011 ZJH 最新那一点描边
                p.setPen(QPen(t.colorText, 1.2));                    // 20261031 ZJH 正文色描边笔
                p.setBrush(Qt::NoBrush);   // 20261031 ZJH 描边不填充
                p.drawEllipse(pt, dR + 2.0, dR + 2.0);               // 20261031 ZJH 在外面再画一圈
            }
        }
        if (m_bBias) {  // 20261031 ZJH 要画偏置十字
            // 20261012 ZJH Q7-T5 十字：不扣 B 时复检会落的位置（强调色）。20261012 ZJH Q7 评审 B-M4：旁注「不扣 B」——
            // 它画在 −s⊙B，直接标「B」会让人以为画反了；出了量程钉在边上、虚线画、旁注加「框外」
            const QPointF ptB(ptC.x() + sr.poseMarkerShown.dX * dScale, ptC.y() - sr.poseMarkerShown.dY * dScale);
            // 20261031 ZJH 强调色笔，钉边时用虚线
            p.setPen(QPen(t.colorAccent, 2.0, sr.bMarkerPinned ? Qt::DashLine : Qt::SolidLine));
            p.drawLine(ptB - QPointF(7.0, 0.0), ptB + QPointF(7.0, 0.0));  // 20261031 ZJH 横线
            p.drawLine(ptB - QPointF(0.0, 7.0), ptB + QPointF(0.0, 7.0));  // 20261031 ZJH 竖线
            // 20261031 ZJH 旁注文字：钉边时加「框外」
            const QString strTag = sr.bMarkerPinned ? QCoreApplication::translate("quartz::ui::AsmDashboard", "不扣 B（框外）")
                                                    : QCoreApplication::translate("quartz::ui::AsmDashboard", "不扣 B");
            const QFontMetricsF fm(p.font());   // 20261012 ZJH 旁注靠边时往里放（不画出画区）
            const double dTagW = fm.horizontalAdvance(strTag);  // 20261031 ZJH 旁注宽度
            // 20261031 ZJH 右边放不下就放到十字左边
            const double dTagX = ptB.x() + 9.0 + dTagW > rcPlot.right() ? ptB.x() - 9.0 - dTagW : ptB.x() + 9.0;
            p.drawText(QPointF(dTagX, ptB.y() - 4.0), strTag);  // 20261031 ZJH 写旁注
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

// 20261031 ZJH 构造：建各段部件与三只定时器，缺省摆成没有装配工位
AsmDashboard::AsmDashboard(QWidget* pParent) : QWidget(pParent) {
    buildUi();                    // 20261031 ZJH 搭全部部件
    m_pPoll = new QTimer(this);   // 20261011 ZJH 上屏时取状态
    m_pPoll->setInterval(kPollMs);   // 20261031 ZJH 每 200 ms 一次
    connect(m_pPoll, &QTimer::timeout, this, &AsmDashboard::refreshNow);  // 20261031 ZJH 到点立刻取状态
    m_pTplPoll = new QTimer(this);   // 20261011 ZJH 上屏时重算模板行
    m_pTplPoll->setInterval(kTplPollMs);  // 20261031 ZJH 每 5 s 一次
    connect(m_pTplPoll, &QTimer::timeout, this, &AsmDashboard::refreshTemplates);  // 20261031 ZJH 到点重算模板行
    m_pHintTimer = new QTimer(this);   // 20261011 ZJH 提示自清
    m_pHintTimer->setSingleShot(true);                // 20261031 ZJH 只跑一次
    m_pHintTimer->setInterval(kHintMs);               // 20261031 ZJH 5 秒
    connect(m_pHintTimer, &QTimer::timeout, this, [this] { m_pHint->clear(); });  // 20261031 ZJH 到点清掉提示
    setStation(QString(), assembly::AssemblyDef());   // 20261011 ZJH 缺省：还没有装配工位
}

// 20261031 ZJH 搭整块界面：滚动区里自上而下是标题行、运行、判定、引导量、运动输出、模板、残差、最近触发
void AsmDashboard::buildUi() {
    auto* pOuter = new QVBoxLayout(this);    // 20261031 ZJH 外层竖排
    pOuter->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 四周不留边
    auto* pScroll = new QScrollArea(this);   // 20261011 ZJH 整块在滚动区里：内容再长也不撑窗口
    pScroll->setWidgetResizable(true);       // 20261031 ZJH 内容跟着滚动区宽度伸缩
    pScroll->setFrameShape(QFrame::NoFrame);  // 20261031 ZJH 不要边框
    pScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // 20261031 ZJH 不要横向滚动条（长句折行）
    pOuter->addWidget(pScroll);               // 20261031 ZJH 滚动区占满看板
    auto* pContent = new QWidget(pScroll);    // 20261031 ZJH 滚动区里的内容
    auto* pLay = new QVBoxLayout(pContent);   // 20261031 ZJH 内容竖排
    pLay->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)
    pLay->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    pScroll->setWidget(pContent);           // 20261031 ZJH 内容交给滚动区

    // ---- 20261011 ZJH 标题与状态 ----
    auto* pHead = new QHBoxLayout();
    m_pTitle = new ElidedChip(pContent);  // 20261031 ZJH 标题 chip
    QFont fTitle = m_pTitle->font();      // 20261031 ZJH 取字体
    fTitle.setBold(true);                 // 20261031 ZJH 加粗
    m_pTitle->setFont(fTitle);            // 20261031 ZJH 写回字体
    m_pState = new ElidedChip(pContent);  // 20261031 ZJH 状态 chip
    pHead->addWidget(m_pTitle, 1);        // 20261031 ZJH 标题吃掉剩余宽度
    pHead->addWidget(m_pState, 0);        // 20261031 ZJH 状态靠右，不伸缩
    pLay->addLayout(pHead);          // 20261031 ZJH 标题行放进内容
    m_pNone = wrapLabel(pContent);   // 20261011 ZJH 方案里没有装配工位时的说明
    m_pNone->setText(tr("方案里没有装配工位：看板没有可看的。新建装配工位在调机态第三页。"));  // 20261031 ZJH 说明文字
    pLay->addWidget(m_pNone);        // 20261031 ZJH 放进内容

    m_pBody = new QWidget(pContent);         // 20261031 ZJH 有装配工位时的整块
    auto* pBody = new QVBoxLayout(m_pBody);  // 20261031 ZJH 整块竖排
    pBody->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 四周不留边
    pBody->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    pLay->addWidget(m_pBody);                // 20261031 ZJH 整块放进内容
    pLay->addStretch(1);                     // 20261031 ZJH 弹簧把各段顶到上面

    // ---- 20261011 ZJH 运行 ----
    pBody->addWidget(sectionTitle(tr("运行"), m_pBody));
    auto* pRunRow = new QHBoxLayout();  // 20261031 ZJH 运行段按钮一行
    m_pBtnSingle = new QPushButton(tr("单次触发"), m_pBody);  // 20261031 ZJH 单次触发
    m_pBtnSingle->setProperty("primary", true);           // 20261031 ZJH 标成主按钮
    m_pBtnGolden = new QPushButton(tr("金标巡检"), m_pBody);  // 20261031 ZJH 金标巡检
    // 20261012 ZJH Q6-T7：接上了——就地对各位置当前一帧与金样比（精度体检第 1 步同一个比对函数），结论写在下面那一行
    m_pBtnGolden->setToolTip(tr("各拍照位置拍一帧与金样比（梯度峰值、灰度）：看成像有没有漂。会借装配工位几秒，这期间 PLC 动作回忙"));
    m_pBtnDiag = new QPushButton(tr("精度体检"), m_pBody);    // 20261031 ZJH 精度体检
    m_pBtnDiag->setToolTip(tr("进调机态的精度体检页：九步精度排查（对金样 → 重复性 → … → 当量与间隙），结果导出报告"));  // 20261031 ZJH 悬停说明：进调机态精度体检页
    pRunRow->addWidget(m_pBtnSingle);                     // 20261031 ZJH 按钮排进这一行
    pRunRow->addWidget(m_pBtnGolden);                     // 20261031 ZJH 按钮排进这一行
    pRunRow->addWidget(m_pBtnDiag);                       // 20261031 ZJH 按钮排进这一行
    pRunRow->addStretch(1);                 // 20261031 ZJH 弹簧把按钮挤到左边
    pBody->addLayout(pRunRow);              // 20261031 ZJH 按钮行放进整块
    m_pGoldenResult = wrapLabel(m_pBody);   // 20261012 ZJH Q6-T7：金标巡检的结论（折行，不撑宽；一直留着）
    pBody->addWidget(m_pGoldenResult);      // 20261031 ZJH 结论放进整块
    m_pShot = wrapLabel(m_pBody);           // 20261013 ZJH Q10a-T6 「拍照」一行（追踪变了才刷）
    // 20261014 ZJH Q10a 评审 B-I6 / B-M8：数位置；叫法统一成「并行软触发」
    m_pShot->setToolTip(tr("最近一次拍照：几个位置、最慢的那个从被戳到帧到主机多久、各位置帧时刻差多少（并行软触发时约一次触发调用；硬触发同步时只剩传输的散布）"));
    m_pShot->setText(asmShotSummary({}));   // 20261031 ZJH 初始写「还没有」
    pBody->addWidget(m_pShot);              // 20261031 ZJH 拍照一行放进整块
    auto* pProdRow = new QHBoxLayout();     // 20261031 ZJH 品种一行
    pProdRow->addWidget(new QLabel(tr("品种"), m_pBody));  // 20261031 ZJH 「品种」标签
    m_pProduct = new QComboBox(m_pBody);                 // 20261031 ZJH 品种下拉
    m_pProduct->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);   // 20261011 ZJH 长品种名不撑宽
    m_pProduct->setMinimumContentsLength(6);             // 20261031 ZJH 至少显示 6 个字宽
    pProdRow->addWidget(m_pProduct, 1);                  // 20261031 ZJH 下拉吃掉剩余宽度
    pBody->addLayout(pProdRow);  // 20261031 ZJH 品种行放进整块
    m_pHint = wrapLabel(m_pBody);                        // 20261031 ZJH 运行段提示（折行）
    pBody->addWidget(m_pHint);   // 20261031 ZJH 提示放进整块
    connect(m_pBtnSingle, &QPushButton::clicked, this, &AsmDashboard::onSingleTrigger);  // 20261031 ZJH 按单次触发
    // 20261012 ZJH Q6-T7：巡检——按钮先灰、写「巡检中」，结论由宿主交回
    connect(m_pBtnGolden, &QPushButton::clicked, this, [this]() {
        if (m_strStation.isEmpty()) return;  // 20261031 ZJH 没有装配工位不做
        if (m_bPatrolling) {   // 20261012 ZJH 评审 B-I3：巡检在跑：这颗按钮是「中止巡检」
            if (m_strPatrolStation == m_strStation) emit goldenPatrolAbortRequested(m_strStation);  // 20261031 ZJH 在巡检的就是这个工位才发中止
            return;            // 20261031 ZJH 不再发起新的巡检
        }
        m_bPatrolling = true;  // 20261031 ZJH 进入巡检中
        m_strPatrolStation = m_strStation;  // 20261031 ZJH 记下在巡检的工位
        m_pBtnGolden->setText(tr("中止巡检"));  // 20261031 ZJH 按钮变「中止巡检」
        m_pGoldenResult->setText(tr("金标巡检中…"));  // 20261031 ZJH 结论处先写巡检中
        setLabelColor(m_pGoldenResult, toneColor(ResultTone::Dim));  // 20261031 ZJH 中性色
        emit goldenPatrolRequested(m_strStation);                    // 20261031 ZJH 请宿主跑巡检，结论经 showGoldenResult 交回
    });
    connect(m_pBtnDiag, &QPushButton::clicked, this, [this]() {               // 20261031 ZJH 按精度体检
        if (!m_strStation.isEmpty()) emit precisionRequested(m_strStation);   // 宿主切调机态第四页
    });
    connect(m_pProduct, qOverload<int>(&QComboBox::activated), this, &AsmDashboard::onProductActivated);  // 20261031 ZJH 用户在品种下拉里选了一项

    // ---- 20261011 ZJH 本节拍判定 ----
    pBody->addWidget(sectionTitle(tr("本节拍判定"), m_pBody));
    m_pVerdictHead = new QLabel(m_pBody);             // 20261031 ZJH 判定大字
    applyFontRole(m_pVerdictHead, FontRole::Title);   // 20261028 ZJH P3-a（审核 V1）：原来加粗 ×1.8，改报角色「标题」（14 pt 粗）
    pBody->addWidget(m_pVerdictHead);                 // 20261031 ZJH 判定大字放进整块
    m_pVerdictDetail = new ElidedChip(m_pBody);       // 20261031 ZJH 明细 chip
    pBody->addWidget(m_pVerdictDetail);               // 20261031 ZJH 明细放进整块
    m_pVerdictReason = wrapLabel(m_pBody);            // 20261031 ZJH NG 原因（折行）
    pBody->addWidget(m_pVerdictReason);               // 20261031 ZJH 原因放进整块

    // ---- 20261011 ZJH 世界引导量 ----
    m_pGuideTitle = sectionTitle(asmGuidanceTitle(assembly::AssemblyDef()), m_pBody);   // 20261013 ZJH Q9c 评审 B-M4：setStation 按模板换
    pBody->addWidget(m_pGuideTitle);  // 20261031 ZJH 引导量标题放进整块
    auto* pGuide = new QGridLayout();  // 20261031 ZJH 引导量小表
    for (int i = 0; i < 3; ++i) {      // 20261031 ZJH 三行：ΔX、ΔY、Δθ
        auto* pName = new QLabel(m_pBody);  // 20261031 ZJH 名
        auto* pVal = new QLabel(m_pBody);   // 20261031 ZJH 值
        pVal->setAlignment(Qt::AlignRight | Qt::AlignVCenter);  // 20261031 ZJH 值右对齐
        pGuide->addWidget(pName, i, 0);     // 20261031 ZJH 名放第 0 列
        pGuide->addWidget(pVal, i, 1);      // 20261031 ZJH 值放第 1 列
        m_vecGuideName.push_back(pName);    // 20261031 ZJH 记下名格
        m_vecGuideVal.push_back(pVal);      // 20261031 ZJH 记下值格
    }
    pBody->addLayout(pGuide);               // 20261031 ZJH 引导量表放进整块

    // ---- 20261011 ZJH 运动输出 ----
    pBody->addWidget(sectionTitle(tr("运动输出"), m_pBody));
    m_pMotionGrid = new QGridLayout();  // 20261031 ZJH 运动输出小表
    const QStringList lstHead{tr("轴"), tr("绝对目标"), tr("本次增量")};  // 20261031 ZJH 表头三列
    for (int c = 0; c < 3; ++c) {       // 20261031 ZJH 逐列建表头
        auto* pH = new QLabel(lstHead.at(c), m_pBody);           // 20261031 ZJH 表头格
        setLabelColor(pH, Theme::instance().tokens().colorTextDim);  // 20261031 ZJH 表头用次要灰
        pH->setAlignment(c == 0 ? (Qt::AlignLeft | Qt::AlignVCenter) : (Qt::AlignRight | Qt::AlignVCenter));  // 20261031 ZJH 轴名左对齐，数右对齐
        m_pMotionGrid->addWidget(pH, 0, c);                      // 20261031 ZJH 表头放第 0 行
    }
    // 20261012 ZJH Q4 评审 B-1：按实轴最多根数（4，X1X2Y1Y2）建行，用不上的藏着——原来只建 3 行，四轴 UVW 的 Y2 被静默丢掉
    for (int r = 0; r < align::kStageAxisMax; ++r) {
        for (int c = 0; c < 3; ++c) {                     // 20261031 ZJH 每行三格
            auto* p = new QLabel(m_pBody);                // 20261031 ZJH 一格
            p->setAlignment(c == 0 ? (Qt::AlignLeft | Qt::AlignVCenter) : (Qt::AlignRight | Qt::AlignVCenter));  // 20261031 ZJH 轴名左对齐，数右对齐
            if (c == 1 && r == 0) p->setWordWrap(true);   // 20261011 ZJH 非 XYθ 平台那一行是句话
            m_pMotionGrid->addWidget(p, r + 1, c);        // 20261031 ZJH 第 0 行是表头，数据从第 1 行起
            m_vecMotion.push_back(p);                     // 20261031 ZJH 记下这一格（按行三格顺序）
        }
    }
    pBody->addLayout(m_pMotionGrid);                      // 20261031 ZJH 运动输出表放进整块
    m_pMotionNote = wrapLabel(m_pBody);                   // 20261031 ZJH 脚注（折行）
    setLabelColor(m_pMotionNote, Theme::instance().tokens().colorTextDim);  // 20261031 ZJH 脚注用次要灰
    pBody->addWidget(m_pMotionNote);                      // 20261031 ZJH 脚注放进整块

    // ---- 20261011 ZJH 当前品种的模板 ----
    pBody->addWidget(sectionTitle(tr("当前品种的模板"), m_pBody));
    m_pTplHint = wrapLabel(m_pBody);  // 20261031 ZJH 没有行或没接上时的说明
    pBody->addWidget(m_pTplHint);     // 20261031 ZJH 说明放进整块
    m_pTplTree = new QTreeWidget(m_pBody);  // 20261031 ZJH 模板行列表
    m_pTplTree->setColumnCount(2);          // 20261031 ZJH 两列：条目、版本与状态
    m_pTplTree->setHeaderHidden(true);      // 20261031 ZJH 不要表头
    m_pTplTree->setRootIsDecorated(false);  // 20261031 ZJH 不画展开符
    m_pTplTree->setUniformRowHeights(true);  // 20261031 ZJH 行高一致，滚得快
    m_pTplTree->header()->setStretchLastSection(false);  // 20261031 ZJH 最后一列不单独拉伸
    m_pTplTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);  // 20261031 ZJH 第 0 列平分宽度
    m_pTplTree->header()->setSectionResizeMode(1, QHeaderView::Stretch);  // 20261031 ZJH 第 1 列平分宽度
    m_pTplTree->setTextElideMode(Qt::ElideRight);        // 20261031 ZJH 放不下的文字右边省略
    m_pTplTree->setMaximumHeight(120);   // 20261011 ZJH 四五行；多了滚
    pBody->addWidget(m_pTplTree);        // 20261031 ZJH 列表放进整块
    // 20261031 ZJH 双击模板一行：请宿主对这个工位改模板并选中这一条
    connect(m_pTplTree, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem) {
        const int nRow = m_pTplTree->indexOfTopLevelItem(pItem);  // 20261031 ZJH 第几行
        if (nRow < 0 || nRow >= m_vecTplRows.size()) return;      // 20261031 ZJH 越界不做
        emit templateEditRequested(m_vecTplRows.at(nRow).strStation, m_vecTplRows.at(nRow).strNode);  // 20261031 ZJH 带上这一行的工位与节点
    });

    // ---- 20261011 ZJH 贴合残差 ----
    pBody->addWidget(sectionTitle(tr("贴合残差（最近 %1 件）").arg(assembly::AsmTriggerHub::kResidualHistory), m_pBody));
    m_pScatter = new AsmResidualScatter(m_pBody);  // 20261031 ZJH 残差散点
    pBody->addWidget(m_pScatter);                  // 20261031 ZJH 散点放进整块
    m_pResidualText = wrapLabel(m_pBody);          // 20261031 ZJH 残差摘要（折行）
    pBody->addWidget(m_pResidualText);             // 20261031 ZJH 摘要放进整块
    m_pEwma = wrapLabel(m_pBody);   // 20261012 ZJH Q7-T5 EWMA 偏置一行（开没开、B 与件数）
    setLabelColor(m_pEwma, Theme::instance().tokens().colorTextDim);  // 20261031 ZJH EWMA 偏置用次要灰
    pBody->addWidget(m_pEwma);      // 20261031 ZJH EWMA 一行放进整块

    // ---- 20261011 ZJH 最近触发 ----
    pBody->addWidget(sectionTitle(tr("最近触发（双击看工步）"), m_pBody));
    m_pRecent = new QTreeWidget(m_pBody);  // 20261031 ZJH 最近触发列表
    m_pRecent->setColumnCount(4);          // 20261031 ZJH 四列
    m_pRecent->setHeaderLabels({tr("时刻"), tr("动作"), tr("结果"), tr("耗时")});  // 20261031 ZJH 表头：时刻、动作、结果、耗时
    m_pRecent->setRootIsDecorated(false);  // 20261031 ZJH 不画展开符
    m_pRecent->setUniformRowHeights(true);  // 20261031 ZJH 行高一致
    m_pRecent->header()->setStretchLastSection(true);                      // 20261031 ZJH 最后一列拉伸
    for (int c = 0; c < 3; ++c) m_pRecent->header()->setSectionResizeMode(c, QHeaderView::Interactive);   // 20261011 ZJH 不逐项量内容
    m_pRecent->setColumnWidth(0, 70);       // 20261031 ZJH 时刻列宽
    m_pRecent->setColumnWidth(1, 70);       // 20261031 ZJH 动作列宽
    m_pRecent->setColumnWidth(2, 60);       // 20261031 ZJH 结果列宽
    m_pRecent->setMinimumHeight(120);       // 20261031 ZJH 至少显示几行
    pBody->addWidget(m_pRecent);            // 20261031 ZJH 列表放进整块
    // 20261031 ZJH 双击最近触发一行：请宿主跳到工步追踪看这一轮
    connect(m_pRecent, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem) {
        const int nRow = m_pRecent->indexOfTopLevelItem(pItem);  // 20261031 ZJH 第几行
        if (nRow < 0 || nRow >= m_vecRecentSeq.size() || m_strStation.isEmpty()) return;  // 20261031 ZJH 越界或没有装配工位不做
        emit traceJumpRequested(m_strStation, m_vecRecentSeq.at(nRow));                   // 20261031 ZJH 带上工位与这一行的轮次号
    });
}

// 20261031 ZJH 接上组合根的钩子，追踪重取，上着屏就立刻取一次
void AsmDashboard::setHooks(AssemblyHooks hooks) {
    m_hooks = std::move(hooks);   // 20261011 ZJH 记下
    m_nTraceRev = ~0ULL;          // 20261011 ZJH 追踪重取
    if (isVisible()) refreshNow();  // 20261031 ZJH 上着屏就立刻取
}

// 20261031 ZJH 接上模板状态服务：断开旧的，接新的两路信号，上着屏就立刻重算
void AsmDashboard::setTemplateService(TemplateStatusService* pService) {
    if (m_pTplService) disconnect(m_pTplService, nullptr, this, nullptr);   // 20261015 ZJH 换服务：旧的不再叫醒看板
    m_pTplService = pService;   // 20261015 ZJH 记下（QPointer）
    if (m_pTplService) connect(m_pTplService, &TemplateStatusService::rowsReady, this, &AsmDashboard::onTemplateServiceRows);   // 20261015 ZJH 新的一份到了再重涂
    if (m_pTplService) connect(m_pTplService, &TemplateStatusService::readSlow, this, [this] {   // 20261015 ZJH Q12c 评审 A-M9：读得慢——重涂一遍写明（没上屏不管）
        if (isVisible() && !m_strStation.isEmpty()) repaintTemplates();  // 20261031 ZJH 上着屏且有装配工位才重涂
    });
    if (isVisible()) refreshTemplates();   // 20261015 ZJH 上着屏：先按手上那份摆、再要一份新的
}

// 20261031 ZJH 接上连续失败数来源，重涂模板行
void AsmDashboard::setStreakFn(StreakFn fn) {
    m_fnStreak = std::move(fn);   // 20261011 ZJH 记下
    repaintTemplates();           // 20261031 ZJH 按新来源重涂
}

// 20261031 ZJH 换看的装配工位（或它的定义变了）：标题与各段显隐跟着换，换了工位清掉上一个工位的结果
void AsmDashboard::setStation(const QString& strStation, const assembly::AssemblyDef& def) {
    // 20261011 ZJH 工位与定义都没变：不动（左栏每点一下都会叫一次）
    const QString strSig = strStation + QLatin1Char('|') + QString::fromUtf8(QJsonDocument(def.toJson()).toJson(QJsonDocument::Compact));
    if (strSig == m_strDefSig) return;  // 20261031 ZJH 签名没变就不重摆
    m_strDefSig = strSig;               // 20261031 ZJH 记下新签名
    const bool bStationChanged = strStation != m_strStation;   // 20261011 ZJH 换了工位：上一个工位的结果统统清掉
    m_strStation = strStation;                       // 20261031 ZJH 记下看的工位
    m_def = def;                        // 20261031 ZJH 记下它的定义
    m_pGuideTitle->setText(asmGuidanceTitle(def));   // 20261013 ZJH Q9c 评审 B-M4：只拾取时下面是料偏差
    // 20261031 ZJH 标题 chip：没有工位时只写「装配看板」
    m_pTitle->setChipText(strStation.isEmpty() ? tr("装配看板") : tr("装配看板 · %1").arg(strStation));
    m_pNone->setVisible(strStation.isEmpty());       // 20261031 ZJH 没有装配工位时露出说明
    m_pBody->setVisible(!strStation.isEmpty());      // 20261031 ZJH 有装配工位才摆整块
    if (strStation.isEmpty()) m_pState->setChipText(QString());  // 20261031 ZJH 没有工位时状态 chip 清空
    if (bStationChanged) {  // 20261031 ZJH 换了工位
        m_nTraceRev = ~0ULL;                    // 20261031 ZJH 追踪改动计数作废，下一次必重取
        m_vecRecentSeq.clear();                 // 20261031 ZJH 清掉上一个工位的轮次号
        m_pRecent->clear();                     // 20261031 ZJH 清掉最近触发表
        m_pShot->setText(asmShotSummary({}));   // 20261014 ZJH Q10a 评审 B-M5：拍照一行也跟着工位清（下一次取追踪再填）
        m_vecTplRows.clear();                   // 20261031 ZJH 清掉模板行缓存
        // 20261012 ZJH 评审 B-M9：巡检结论跟着工位走——显示这个工位上一次的（没巡检过空着；正在巡检的那个说「巡检中」）
        if (m_bPatrolling && m_strPatrolStation == strStation) {
            m_pGoldenResult->setText(tr("金标巡检中…"));  // 20261031 ZJH 正在巡检的就是它：说巡检中
            setLabelColor(m_pGoldenResult, toneColor(ResultTone::Dim));  // 20261031 ZJH 中性色
        } else if (m_hashGolden.contains(strStation)) {                  // 20261031 ZJH 这个工位巡检过
            const QPair<QString, bool> last = m_hashGolden.value(strStation);  // 20261031 ZJH 上一次的结论与通过与否
            m_pGoldenResult->setText(last.first);                        // 20261031 ZJH 摆上一次的结论
            setLabelColor(m_pGoldenResult, toneColor(last.second ? ResultTone::Ok : ResultTone::Ng));  // 20261031 ZJH 通过绿、不通过红
        } else {                        // 20261031 ZJH 没巡检过
            m_pGoldenResult->clear();   // 20261031 ZJH 结论空着
        }
        applyStatus(AsmStatusView());   // 20261011 ZJH 先摆成「还没有触发」，下一次取状态再填
    }
    if (isVisible()) {                  // 20261031 ZJH 上着屏
        refreshNow();                   // 20261031 ZJH 立刻取一次状态
        refreshTemplates();             // 20261031 ZJH 立刻重算模板行
    }
}

// 20261031 ZJH 立刻取一次状态并摆上，追踪改动计数变了再取追踪
void AsmDashboard::refreshNow() {
    if (m_strStation.isEmpty()) return;   // 20261011 ZJH 没有装配工位：没什么可取
    if (!m_hooks.fnStatus) {              // 20261011 ZJH 没接上：如实说，按钮灰
        AsmStatusView v;                  // 20261031 ZJH 空快照
        applyStatus(v);                   // 20261031 ZJH 摆成没接上的样子
        return;  // 20261031 ZJH 不取追踪
    }
    const AsmStatusView v = m_hooks.fnStatus(m_strStation);   // 20261011 ZJH 只读快照
    applyStatus(v);  // 20261031 ZJH 摆状态
    if (m_hooks.fnTrace && v.nTraceRev != m_nTraceRev) {      // 20261011 ZJH 追踪变了才重取
        m_nTraceRev = v.nTraceRev;  // 20261031 ZJH 记下这次的改动计数
        applyTrace(m_hooks.fnTrace(m_strStation));            // 20261031 ZJH 取追踪并摆最近触发
    }
}

// 20261031 ZJH 摆一次状态：状态 chip、三颗按钮、品种下拉、判定、引导量、运动输出、残差与 EWMA 偏置
void AsmDashboard::applyStatus(const AsmStatusView& v) {
    const bool bHooked = static_cast<bool>(m_hooks.fnStatus) && static_cast<bool>(m_hooks.fnFire);   // 20261011 ZJH 接上了
    ResultTone eTone = ResultTone::Dim;                        // 20261031 ZJH 状态词的语气
    m_pState->setChipText(asmStateText(v, bHooked, &eTone));   // 20261011 ZJH 空闲 / 忙 / 产线停着 / 没装配 / 没接上
    setLabelColor(m_pState, toneColor(eTone));                 // 20261031 ZJH 状态 chip 按语气着色
    m_bBusy = v.bBusy;  // 20261031 ZJH 记下忙不忙
    // 20261011 ZJH 单次触发：能发（装配上、产线在跑、不忙）才亮；悬停说发什么，灰着时再说为什么
    QString strWhat;    // 20261031 ZJH 单次触发的悬停说明
    asmSingleTriggerAction(m_def, &strWhat);  // 20261031 ZJH 只要悬停说明，不用返回的动作
    const bool bCan = bHooked && asmCanFire(v);  // 20261031 ZJH 能不能发动作
    m_pBtnSingle->setEnabled(bCan);              // 20261031 ZJH 能发才亮
    m_pBtnSingle->setToolTip(bCan ? strWhat : QStringLiteral("%1\n%2").arg(strWhat, asmStateText(v, bHooked, nullptr)));   // i18n: skip（拼接）
    // 20261012 ZJH Q6-T7：巡检同单次触发一样要「能发」（借中枢要它不忙）。
    // 20261012 ZJH 评审 B-I3：巡检在跑时这颗按钮是「中止巡检」——看的正是在巡检的那个工位就亮着（中枢被借着、不能发也要能停）
    const bool bPatrolHere = m_bPatrolling && m_strPatrolStation == m_strStation;  // 20261031 ZJH 看的正是在巡检的那个工位
    m_pBtnGolden->setText(bPatrolHere ? tr("中止巡检") : tr("金标巡检"));                  // 20261031 ZJH 巡检这个工位时按钮写「中止巡检」
    m_pBtnGolden->setEnabled(bPatrolHere || (bCan && !m_bPatrolling));             // 20261031 ZJH 中止总可点，巡检要能发且别处没在巡检
    m_pBtnDiag->setEnabled(!m_strStation.isEmpty());  // 20261031 ZJH 精度体检只要有装配工位就能点
    // 20261011 ZJH 品种下拉：表变了重填；当前品种跟上；忙时不能换
    {
        m_bSyncing = true;  // 20261031 ZJH 程序化改下拉，不当成用户选
        QStringList lstNow;  // 20261031 ZJH 下拉里现有的品种名
        for (int i = 0; i < m_pProduct->count(); ++i) lstNow << m_pProduct->itemText(i);  // 20261031 ZJH 收集现有的项
        if (lstNow != v.lstProducts) {  // 20261031 ZJH 品种表变了
            m_pProduct->clear();        // 20261031 ZJH 清空重填
            m_pProduct->addItems(v.lstProducts);  // 20261031 ZJH 填入新的品种表
        }
        if (v.nProduct >= 0 && v.nProduct < m_pProduct->count()) m_pProduct->setCurrentIndex(v.nProduct);  // 20261031 ZJH 当前品种在范围内就选中它
        m_pProduct->setEnabled(static_cast<bool>(m_hooks.fnSelectProduct) && v.bHasRuntime && !v.bBusy);   // 20261031 ZJH 接了换品种、装配上了、不忙才能换
        m_bSyncing = false;  // 20261031 ZJH 改完放开
    }
    // 20261011 ZJH 本节拍判定
    const AsmVerdictLines vl = asmVerdictLines(v);  // 20261031 ZJH 由最近一次完成算出判定几行字
    m_pVerdictHead->setText(vl.strHead);            // 20261031 ZJH 判定大字
    // 20261031 ZJH 跑过的按 OK 绿 / NG 红，没跑过灰
    setLabelColor(m_pVerdictHead, vl.bHasRun ? (vl.bOk ? toneColor(ResultTone::Ok) : toneColor(ResultTone::Ng)) : toneColor(ResultTone::Dim));
    m_pVerdictDetail->setChipText(vl.strDetail);    // 20261031 ZJH 明细
    m_pVerdictDetail->setVisible(!vl.strDetail.isEmpty());  // 20261031 ZJH 没有明细就藏起
    m_pVerdictReason->setText(vl.strReason);                // 20261031 ZJH NG 原因
    m_pVerdictReason->setVisible(!vl.strReason.isEmpty());  // 20261031 ZJH 没有原因就藏起
    setLabelColor(m_pVerdictReason, toneColor(ResultTone::Ng));        // 20261031 ZJH 原因用红字
    // 20261011 ZJH 世界引导量
    const QVector<AsmValueRow> vecGuide = asmGuidanceRows(m_def, v);   // 20261013 ZJH Q9c-T6 只拾取取拾取的料偏差
    for (int i = 0; i < m_vecGuideVal.size(); ++i) {                   // 20261031 ZJH 逐格
        const bool bHas = i < vecGuide.size();  // 20261031 ZJH 这一格有没有值
        m_vecGuideName.at(i)->setText(bHas ? vecGuide.at(i).strName : QString());  // 20261031 ZJH 名
        m_vecGuideVal.at(i)->setText(bHas ? vecGuide.at(i).strValue : QString());  // 20261031 ZJH 值
    }
    // 20261011 ZJH 运动输出（XYθ 三行；UVW / θXY 按实轴根数，四轴四行；转不到只用第一行写原因）
    QString strNote;  // 20261031 ZJH 运动输出脚注
    const QVector<AsmMotionRow> vecMotion = asmMotionRows(m_def, v, &strNote);  // 20261031 ZJH 运动输出各行
    for (int r = 0; r < align::kStageAxisMax; ++r) {  // 20261031 ZJH 按最多实轴根数逐行
        const bool bHas = r < vecMotion.size();       // 20261031 ZJH 这一行有没有数据
        QLabel* pAxis = m_vecMotion.at(r * 3);        // 20261031 ZJH 轴名格
        QLabel* pTarget = m_vecMotion.at(r * 3 + 1);  // 20261031 ZJH 目标格
        QLabel* pDelta = m_vecMotion.at(r * 3 + 2);   // 20261031 ZJH 增量格
        pAxis->setText(bHas ? vecMotion.at(r).strAxis : QString());  // 20261031 ZJH 轴名
        pTarget->setText(bHas ? vecMotion.at(r).strTarget : QString());  // 20261031 ZJH 绝对目标
        pDelta->setText(bHas ? vecMotion.at(r).strDelta : QString());    // 20261031 ZJH 本次增量
        for (QLabel* p : {pAxis, pTarget, pDelta}) p->setVisible(bHas);  // 20261031 ZJH 用不上的行三格都藏起
    }
    m_pMotionNote->setText(strNote);  // 20261031 ZJH 脚注
    // 20261011 ZJH 贴合残差
    m_pScatter->setData(v.vecResiduals, kResidualLimitMm);  // 20261031 ZJH 散点换一组点与门限
    m_pResidualText->setText(asmResidualSummary(v.vecResiduals, kResidualLimitMm).strText);  // 20261031 ZJH 残差摘要一句话
    // 20261012 ZJH Q7-T5 EWMA 偏置：散点上画「不扣 B」的十字（开着且学过），下面一行说 B 与件数（到了总量限幅用警示色）
    // 20261031 ZJH 补偿节点此刻的参数（开关与总量限幅），没接钩子为空
    const abi::ParamSet psComp = m_hooks.fnNodeParams ? m_hooks.fnNodeParams(m_strStation, assembly::trunk::kCompensate) : abi::ParamSet();
    const AsmEwmaLine el = asmEwmaLine(m_def, v.vars.ewma, psComp, v.bHasRuntime);           // 20261031 ZJH EWMA 偏置一行
    m_pScatter->setBias(el.bMarker, el.poseMarker);  // 20261031 ZJH 散点上画不画十字、画在哪
    // 20261031 ZJH 画十字时补一句十字的位置与含义
    m_pEwma->setText(el.bMarker ? el.strText + tr("（散点上「不扣 B」的十字在 %1：不扣 B 时复检会落的位置）").arg(asmEwmaUmText(el.poseMarker))
                                : el.strText);
    setLabelColor(m_pEwma, el.bWarn ? toneColor(ResultTone::Warn) : Theme::instance().tokens().colorTextDim);  // 20261031 ZJH 到了限幅用警示色，否则次要灰
}

QString AsmDashboard::shotText() const { return m_pShot->text(); }   // 20261013 ZJH Q10a-T6

// 20261031 ZJH 摆追踪：拍照一行与最近触发列表
void AsmDashboard::applyTrace(const QVector<assembly::AsmTraceEntry>& vecTrace) {
    m_pShot->setText(asmShotSummary(vecTrace));   // 20261013 ZJH Q10a-T6 拍照节拍
    const QVector<AsmRecentTriggerRow> vecRows = asmRecentTriggerRows(vecTrace, kRecentRows);   // 20261011 ZJH 最新在前、至多 8 条
    m_pRecent->clear();   // 20261011 ZJH 至多 8 行，整表重填很便宜
    m_vecRecentSeq.clear();                       // 20261031 ZJH 轮次号跟着重填
    const qreal dDpr = devicePixelRatioF();       // 20261031 ZJH 圆点图标按屏幕缩放比画
    for (const AsmRecentTriggerRow& r : vecRows) {  // 20261031 ZJH 逐行
        // 20261031 ZJH 新建一行：时刻、动作、结果、耗时
        auto* pItem = new QTreeWidgetItem(m_pRecent, {r.row.strTime, r.row.strAction, r.row.strResult, r.row.strCost});
        pItem->setToolTip(1, QStringLiteral("%1 · %2").arg(r.row.strAction, r.row.strSource));   // i18n: skip（拼接）
        pItem->setForeground(2, toneColor(r.row.eTone));  // 20261031 ZJH 结果列按语气着色
        pItem->setIcon(2, dotIcon(toneColor(r.row.eTone), dDpr));  // 20261031 ZJH 结果列行首语气圆点
        m_vecRecentSeq.push_back(r.nRunSeq);                       // 20261031 ZJH 记下这一行的轮次号
    }
}

// 20261031 ZJH 重算模板行：先按服务手上那份摆，再向服务要一份新的
void AsmDashboard::refreshTemplates() {
    if (m_strStation.isEmpty()) return;   // 20261011 ZJH 没有装配工位
    pullTemplateRows();   // 20261015 ZJH Q12c-T3 先按服务手上那份过滤重涂（换工位立刻有；没接服务写「没接上」）
    if (m_pTplService) m_pTplService->request();   // 20261015 ZJH 再要一份新的（后台读，到了 onTemplateServiceRows 再重涂）
}

// 20261031 ZJH 从服务手上那份里挑出本装配工位那一组，重涂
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

// 20261031 ZJH 服务交来新的一份：上着屏才取
void AsmDashboard::onTemplateServiceRows() {
    if (!isVisible() || m_strStation.isEmpty()) return;   // 20261015 ZJH 没上屏 / 没有装配工位：不涂（上屏时 refreshTemplates 会取）
    pullTemplateRows();  // 20261031 ZJH 按新的一份重涂
}

// 20261031 ZJH 连续失败数变了：上着屏才重涂模板行
void AsmDashboard::noteStreaksChanged() {
    if (isVisible()) repaintTemplates();   // 20261011 ZJH 只重涂（至多几行），不读盘
}

// 20261031 ZJH 重涂模板行：没接服务或没有行时写说明，有行时按连续失败数与回测情况着色
void AsmDashboard::repaintTemplates() {
    if (!m_pTplService) {   // 20261011 ZJH 没接上（20261015 ZJH Q12c-T3 没接模板状态服务）
        m_pTplHint->setText(tr("没接上：模板状态的来源还没给"));  // 20261031 ZJH 说明写没接上
        m_pTplHint->show();  // 20261031 ZJH 露出说明
        m_pTplTree->hide();  // 20261031 ZJH 藏起表
        return;              // 20261031 ZJH 不往下涂
    }
    if (m_vecTplRows.isEmpty()) {   // 20261011 ZJH 这一组没有要训练的模板（20261015 ZJH Q12c-T3 接了服务还没交过：读取中）
        // 20261031 ZJH 服务还没交过说读取中，否则说没有要训练的模板
        m_pTplHint->setText(m_pTplService && !m_pTplService->hasRows() ? tr("读取中…") : tr("这个装配工位没有要训练的模板"));
        m_pTplHint->show();         // 20261031 ZJH 露出说明
        m_pTplTree->hide();         // 20261031 ZJH 藏起表
        return;                     // 20261031 ZJH 不往下涂
    }
    // 20261015 ZJH Q12c 评审 A-M9：有行时说明只用来写「读得慢」（读回来重涂时收起）；会折行的标签，不撑宽
    if (m_pTplService && m_pTplService->isReadSlow()) {  // 20261031 ZJH 读得慢
        const int nSec = static_cast<int>(m_pTplService->readingForMs() / 1000);   // 20261015 ZJH 读了几秒
        // 20261031 ZJH 说明写读了几秒还没回来
        m_pTplHint->setText(tr("版本库读了 %1 秒还没回来（网络盘？）：下面是上次读到的").arg(nSec));
        m_pTplHint->show();  // 20261031 ZJH 露出说明
    } else {                 // 20261031 ZJH 没读得慢
        m_pTplHint->hide();  // 20261031 ZJH 藏起说明
    }
    m_pTplTree->show();      // 20261031 ZJH 露出表
    // 20261031 ZJH 表行比缓存多：从末尾删掉多的
    while (m_pTplTree->topLevelItemCount() > m_vecTplRows.size()) delete m_pTplTree->takeTopLevelItem(m_pTplTree->topLevelItemCount() - 1);
    while (m_pTplTree->topLevelItemCount() < m_vecTplRows.size()) new QTreeWidgetItem(m_pTplTree);  // 20261031 ZJH 表行不够：补空行
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的色板
    const qreal dDpr = devicePixelRatioF();           // 20261031 ZJH 圆点图标按屏幕缩放比画
    for (int i = 0; i < m_vecTplRows.size(); ++i) {   // 20261011 ZJH 逐行：连续失败数现取
        TemplateStatusRow& r = m_vecTplRows[i];       // 20261031 ZJH 这一行（要写回连续失败数）
        r.nFailStreak = m_fnStreak ? m_fnStreak(r.strStation, r.strNode) : 0;  // 20261031 ZJH 连续失败数，没接来源为 0
        const bool bAlarm = r.nFailStreak >= TemplateFailTracker::kAlarmStreak;  // 20261031 ZJH 连续失败到报警门槛
        const bool bWarn = !bAlarm && (r.bBacktestFailed || r.bProblem);         // 20261031 ZJH 不报警但回测失败或有问题：警示
        // 20261031 ZJH 状态列：报警说连续几件没找到，否则写版本（有回测再接回测）
        const QString strState = bAlarm ? tr("连续 %1 件没找到").arg(r.nFailStreak)
                                        : (r.strBacktest.isEmpty() ? r.strVersion : QStringLiteral("%1 · %2").arg(r.strVersion, r.strBacktest));   // i18n: skip（拼接）
        QTreeWidgetItem* pItem = m_pTplTree->topLevelItem(i);                    // 20261031 ZJH 这一行的表项
        pItem->setText(0, r.strLabel);  // 20261031 ZJH 条目名
        pItem->setText(1, strState);    // 20261031 ZJH 状态
        pItem->setToolTip(0, QStringLiteral("%1 / %2").arg(r.strStation, r.strNode));   // i18n: skip（工位 / 节点）
        pItem->setToolTip(1, strState);  // 20261031 ZJH 状态列悬停看全文
        const QColor col = bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorText);  // 20261031 ZJH 报警红、警示琥珀、其余正文色
        pItem->setForeground(0, col);    // 20261031 ZJH 条目名着色
        pItem->setForeground(1, col);    // 20261031 ZJH 状态着色
        // 20261031 ZJH 行首圆点：报警红、警示琥珀、正常绿
        pItem->setIcon(0, dotIcon(bAlarm ? t.colorNgText : (bWarn ? t.colorWarnText : t.colorOkText), dDpr));
    }
}

// 20261031 ZJH 按了「单次触发」：按工位定义挑动作（全流程 / 拾取 / 计算）经钩子发出，结果写在提示行
void AsmDashboard::onSingleTrigger() {
    if (!m_hooks.fnFire || m_strStation.isEmpty()) {   // 20261011 ZJH 没接上
        setHint(tr("没接上：发不了动作"), true);                // 20261031 ZJH 提示行标红
        return;  // 20261031 ZJH 不发
    }
    const assembly::AsmAction eAction = asmSingleTriggerAction(m_def, nullptr);   // 20261011 ZJH 有闭环段发全流程，没有发计算
    QString strErr;  // 20261031 ZJH 发不出去的原因
    if (!m_hooks.fnFire(m_strStation, eAction, &strErr)) {   // 20261011 ZJH 忙 / 没装配 / 段没生成：标红，不弹框
        setHint(tr("没发出去：%1").arg(strErr), true);            // 20261031 ZJH 提示行说没发出去的原因
        return;                        // 20261031 ZJH 不往下走
    }
    setHint(tr("已发「%1」").arg(assembly::actionText(eAction)), false);  // 20261031 ZJH 提示行说发了哪个动作
    m_pBtnSingle->setEnabled(false);   // 20261011 ZJH 跑着：等下一次取状态再亮
}

// 20261031 ZJH 品种下拉选了一项：经钩子换品种，成了就让模板状态服务作废重读
void AsmDashboard::onProductActivated(int nIndex) {
    if (m_bSyncing || nIndex < 0) return;   // 20261011 ZJH 程序化改的不算
    if (!m_hooks.fnSelectProduct || m_strStation.isEmpty()) {  // 20261031 ZJH 没接换品种钩子或没有装配工位
        setHint(tr("没接上：换不了品种"), true);                        // 20261031 ZJH 提示行标红
        return;  // 20261031 ZJH 不换
    }
    QString strErr;  // 20261031 ZJH 换不成的原因
    if (!m_hooks.fnSelectProduct(m_strStation, nIndex, &strErr)) {   // 20261011 ZJH 忙 / 越界：拒并说原因（下一次取状态把下拉掰回去）
        setHint(tr("没换成：%1").arg(strErr), true);                     // 20261031 ZJH 提示行说没换成的原因
        return;      // 20261031 ZJH 不往下走
    }
    setHint(tr("已换到「%1」").arg(m_pProduct->itemText(nIndex)), false);  // 20261031 ZJH 提示行说换到哪个品种
    // 20261011 ZJH 按品种的模板跟着换。20261015 ZJH Q12c-T3：在读的那次是旧品种的快照，作废并马上补读（到了再重涂）
    if (m_pTplService) m_pTplService->invalidate();
}

// 20261031 ZJH 运行段下面一行提示：错误红、其余灰，5 秒后自清
void AsmDashboard::setHint(const QString& strText, bool bError) {
    m_pHint->setText(strText);  // 20261031 ZJH 摆文字
    setLabelColor(m_pHint, bError ? toneColor(ResultTone::Ng) : toneColor(ResultTone::Dim));  // 20261031 ZJH 错误红、其余次要灰
    m_pHintTimer->start();   // 20261011 ZJH 5 秒后清（每次重新计时）
}

// 20261031 ZJH 上屏：立刻取状态与模板行，开两只定时器
void AsmDashboard::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261031 ZJH 先走基类
    refreshNow();          // 20261011 ZJH 上屏：立刻取一次
    refreshTemplates();    // 20261031 ZJH 立刻重算模板行
    m_pPoll->start();      // 20261011 ZJH 开始定时
    m_pTplPoll->start();   // 20261031 ZJH 开始定时重算模板行
}

// 20261031 ZJH 下屏：停两只定时器
void AsmDashboard::hideEvent(QHideEvent* pEvent) {
    QWidget::hideEvent(pEvent);  // 20261031 ZJH 先走基类
    m_pPoll->stop();       // 20261011 ZJH 下屏不取
    m_pTplPoll->stop();    // 20261031 ZJH 下屏不重算模板行
}

// ---------------------------------------------------------------- 用例读 / 按

QString AsmDashboard::verdictHead() const { return m_pVerdictHead->text(); }
QString AsmDashboard::verdictDetail() const { return m_pVerdictDetail->chipText(); }  // 20261031 ZJH 判定明细（用例读）
QString AsmDashboard::verdictReason() const { return m_pVerdictReason->text(); }      // 20261031 ZJH NG 原因（用例读）

QString AsmDashboard::guidanceTitle() const { return m_pGuideTitle->text(); }   // 20261013 ZJH Q9c 评审 B-M4

// 20261031 ZJH 引导量各格「名 值」（用例读）
QStringList AsmDashboard::guidanceTexts() const {
    QStringList lst;  // 20261031 ZJH 交回的行
    for (int i = 0; i < m_vecGuideVal.size(); ++i) {  // 20261031 ZJH 逐格
        if (!m_vecGuideName.at(i)->text().isEmpty()) lst << QStringLiteral("%1 %2").arg(m_vecGuideName.at(i)->text(), m_vecGuideVal.at(i)->text());   // i18n: skip（用例读）
    }
    return lst;  // 20261031 ZJH 交回各行
}

// 20261031 ZJH 运动输出各行「轴 目标 增量」（用例读）
QStringList AsmDashboard::motionTexts() const {
    QStringList lst;  // 20261031 ZJH 交回的行
    for (int r = 0; r < align::kStageAxisMax; ++r) {   // 20261012 ZJH Q4 评审 B-1：四行都读
        if (m_vecMotion.at(r * 3)->isHidden()) continue;   // 20261011 ZJH 没用的行
        lst << QStringLiteral("%1 %2 %3").arg(m_vecMotion.at(r * 3)->text(), m_vecMotion.at(r * 3 + 1)->text(), m_vecMotion.at(r * 3 + 2)->text());   // i18n: skip（用例读）
    }
    return lst;  // 20261031 ZJH 交回各行
}

QString AsmDashboard::motionNote() const { return m_pMotionNote->text(); }  // 20261031 ZJH 运动输出脚注（用例读）

// 20261031 ZJH 模板行「条目 | 状态」（用例读）
QStringList AsmDashboard::templateTexts() const {
    QStringList lst;  // 20261031 ZJH 交回的行
    for (int i = 0; i < m_pTplTree->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐行
        lst << QStringLiteral("%1 | %2").arg(m_pTplTree->topLevelItem(i)->text(0), m_pTplTree->topLevelItem(i)->text(1));   // i18n: skip（用例读）
    }
    return lst;  // 20261031 ZJH 交回各行
}

// 20261031 ZJH 模板段的说明（用例读），摆着表时为空
QString AsmDashboard::templateHintText() const {
    return m_pTplHint->isHidden() ? QString() : m_pTplHint->text();   // 20261015 ZJH 说明藏着 = 摆着表（表项在说明露出时不清，不能只看表）
}

int AsmDashboard::residualPointCount() const { return m_pScatter->pointCount(); }  // 20261031 ZJH 散点上的点数（用例读）
QString AsmDashboard::residualText() const { return m_pResidualText->text(); }     // 20261031 ZJH 残差摘要（用例读）
QString AsmDashboard::ewmaText() const { return m_pEwma->text(); }                 // 20261012 ZJH Q7-T5 EWMA 偏置一行
bool AsmDashboard::biasMarkerShown() const { return m_pScatter->biasShown(); }     // 20261012 ZJH Q7-T5 散点上画着十字
align::Pose AsmDashboard::biasMarkerPose() const { return m_pScatter->biasPose(); }  // 20261012 ZJH Q7 评审 B-T3：十字位置
bool AsmDashboard::biasMarkerPinned() const { return m_pScatter->biasPinned(); }   // 20261012 ZJH Q7 评审 B-I1：钉在边上

// 20261031 ZJH 最近触发各行「时刻 动作 结果 耗时」（用例读）
QStringList AsmDashboard::recentTexts() const {
    QStringList lst;  // 20261031 ZJH 交回的行
    for (int i = 0; i < m_pRecent->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐行
        const QTreeWidgetItem* p = m_pRecent->topLevelItem(i);  // 20261031 ZJH 这一行的表项
        lst << QStringLiteral("%1 %2 %3 %4").arg(p->text(0), p->text(1), p->text(2), p->text(3));   // i18n: skip（用例读）
    }
    return lst;  // 20261031 ZJH 交回各行
}

// 20261031 ZJH 第 nRow 行（0 = 最新）的轮次号，越界交回 0
quint64 AsmDashboard::recentRunSeq(int nRow) const {
    return (nRow >= 0 && nRow < m_vecRecentSeq.size()) ? m_vecRecentSeq.at(nRow) : 0;  // 20261031 ZJH 在范围内取轮次号，否则 0
}

// 20261031 ZJH 与双击最近触发一行同一条路，越界交回假
bool AsmDashboard::activateRecent(int nRow) {
    QTreeWidgetItem* pItem = m_pRecent->topLevelItem(nRow);  // 20261031 ZJH 第 nRow 行的表项
    if (!pItem) return false;                         // 20261011 ZJH 越界
    emit m_pRecent->itemDoubleClicked(pItem, 0);      // 20261011 ZJH 与双击同一条路
    return true;  // 20261031 ZJH 已按双击走过
}

bool AsmDashboard::singleTriggerEnabled() const { return m_pBtnSingle->isEnabled(); }  // 20261031 ZJH 单次触发亮不亮（用例读）
QString AsmDashboard::singleTriggerTip() const { return m_pBtnSingle->toolTip(); }     // 20261031 ZJH 单次触发的悬停说明（用例读）

// 20261031 ZJH 用例按单次触发：与用户点按钮同一条路
bool AsmDashboard::clickSingleTrigger() {
    if (!m_pBtnSingle->isEnabled() || m_pBody->isHidden()) return false;   // 20261011 ZJH 灰着 / 没有装配工位
    m_pBtnSingle->click();  // 20261031 ZJH 模拟点击，走按钮的处理
    return true;            // 20261031 ZJH 按下了
}

bool AsmDashboard::goldenEnabled() const { return m_pBtnGolden->isEnabled(); }  // 20261031 ZJH 金标巡检亮不亮（用例读）
QString AsmDashboard::goldenTip() const { return m_pBtnGolden->toolTip(); }     // 20261031 ZJH 金标巡检的悬停说明（用例读）
bool AsmDashboard::diagEnabled() const { return m_pBtnDiag->isEnabled(); }      // 20261031 ZJH 精度体检亮不亮（用例读）
QString AsmDashboard::diagTip() const { return m_pBtnDiag->toolTip(); }         // 20261031 ZJH 精度体检的悬停说明（用例读）
QString AsmDashboard::hintText() const { return m_pHint->text(); }              // 20261031 ZJH 运行段提示（用例读）

// 20261031 ZJH 用例按金标巡检：与用户点按钮同一条路
bool AsmDashboard::clickGolden() {
    if (!m_pBtnGolden->isEnabled() || m_pBody->isHidden()) return false;   // 20261012 ZJH 灰着 / 没有装配工位
    m_pBtnGolden->click();  // 20261031 ZJH 模拟点击，走按钮的处理
    return true;            // 20261031 ZJH 按下了
}

// 20261031 ZJH 用例按精度体检：与用户点按钮同一条路
bool AsmDashboard::clickDiag() {
    if (!m_pBtnDiag->isEnabled() || m_pBody->isHidden()) return false;   // 20261012 ZJH 灰着 / 没有装配工位
    m_pBtnDiag->click();  // 20261031 ZJH 模拟点击，走按钮的处理
    return true;          // 20261031 ZJH 按下了
}

// 20261031 ZJH 宿主交回金标巡检的结论：结束等待、按工位记下，看的正是它才摆出来
void AsmDashboard::showGoldenResult(const QString& strStation, const QString& strText, bool bPass) {
    if (strStation == m_strPatrolStation) {   // 20261012 ZJH 在巡检的那个工位交回了：巡检完了，按钮等下一次取状态再亮
        m_bPatrolling = false;                // 20261031 ZJH 巡检结束
        m_strPatrolStation.clear();           // 20261031 ZJH 清掉在等的工位
        m_pBtnGolden->setText(tr("金标巡检"));    // 20261031 ZJH 按钮回「金标巡检」
    }
    m_hashGolden.insert(strStation, qMakePair(strText, bPass));   // 20261012 ZJH 评审 B-M9：按工位记
    if (strStation != m_strStation) return;                        // 看的不是它：等换回来再显示
    m_pGoldenResult->setText(strText);  // 20261031 ZJH 摆结论
    setLabelColor(m_pGoldenResult, toneColor(bPass ? ResultTone::Ok : ResultTone::Ng));  // 20261031 ZJH 通过绿、不通过红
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
    } else {                        // 20261031 ZJH 没有上一次的结论
        m_pGoldenResult->clear();   // 20261019 ZJH 没巡检过：空着
    }
}

QString AsmDashboard::goldenResultText() const { return m_pGoldenResult->text(); }  // 20261031 ZJH 金标巡检的结论（用例读）
QString AsmDashboard::goldenButtonText() const { return m_pBtnGolden->text(); }     // 20261031 ZJH 金标巡检按钮的字（用例读）
QString AsmDashboard::stateText() const { return m_pState->chipText(); }            // 20261031 ZJH 状态 chip 的字（用例读）

}  // namespace quartz::ui
