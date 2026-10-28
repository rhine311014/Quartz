// 20260914 ZJH M1-T6：「区域」页（见 RegionPage.h 头注）。只摆与转发；判据在 RegionRows
#include "RegionPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "Theme.h"          // 摘要文字用次要色（同属性面板的 Roi 摘要）
#include "ViewGeometry.h"   // roiSummaryText：与设定页共用同一份摘要文案，两页看到的字一致

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace quartz::ui {

RegionPage::RegionPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)

    // 20260914 ZJH 「形状」行。算子不给选形状时整行藏起来——摆一个只有一项的下拉只会让人去点它
    m_pShapeRow = new QWidget(this);
    auto* pShapeLayout = new QHBoxLayout(m_pShapeRow);
    pShapeLayout->setContentsMargins(0, 0, 0, 0);
    pShapeLayout->addWidget(new QLabel(tr("形状"), m_pShapeRow));
    m_pShapeCombo = new QComboBox(m_pShapeRow);
    m_pShapeCombo->setToolTip(tr("换形状后，下面列出的就是那种形状的区域；各形状的区域各自保存，切回去还在"));
    pShapeLayout->addWidget(m_pShapeCombo, 1);
    pLayout->addWidget(m_pShapeRow);

    // 20260914 ZJH ROI 行的容器：每次 setView 清空重摆（行数随形状变）
    m_pRoiHost = new QWidget(this);
    m_pRoiLayout = new QVBoxLayout(m_pRoiHost);
    m_pRoiLayout->setContentsMargins(0, 0, 0, 0);
    m_pRoiLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pLayout->addWidget(m_pRoiHost);
    pLayout->addStretch(1);

    m_pHint = new QLabel(this);
    m_pHint->setWordWrap(true);
    m_pHint->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pHint);

    // 20260914 ZJH Qt 6 的 QComboBox::activated 只剩 int 一个重载，直接取地址不必 qOverload
    connect(m_pShapeCombo, &QComboBox::activated, this, &RegionPage::onShapeActivated);
    rebuild();   // 空视图：只有一句"没有可编辑的区域"
}

void RegionPage::setView(const RegionView& view) {
    m_view = view;   // 记下：改形状时要查键与值表，rebuild 也从它读
    rebuild();
}

void RegionPage::rebuild() {
    // ---- 形状下拉 ----
    m_pShapeRow->setVisible(!m_view.strShapeKey.isEmpty());
    {
        // 20260914 ZJH 程序设值不该触发 onShapeActivated（activated 本来就只在用户操作时发，QSignalBlocker 是双保险）
        const QSignalBlocker blocker(m_pShapeCombo);
        m_pShapeCombo->clear();
        m_pShapeCombo->addItems(m_view.lstShapeText);
        m_pShapeCombo->setCurrentIndex(m_view.nShapeIndex);   // -1 = 当前值不在表里：留空，不默默选第一项
    }

    // ---- ROI 行：先清空 ----
    // 20260914 ZJH 用 deleteLater 而不是 delete：rebuild 可能在某个「在图上编辑」按钮的 clicked 调用栈里被
    // 同步触发（窗口收到信号后立刻重喂本页），在按钮自己的信号处理里 delete 它是未定义行为
    while (QLayoutItem* pItem = m_pRoiLayout->takeAt(0)) {
        if (QWidget* pWidget = pItem->widget()) { pWidget->hide(); pWidget->deleteLater(); }
        delete pItem;
    }
    const QString strDim = Theme::instance().tokens().colorTextDim.name();
    for (const RegionRoiRow& r : m_view.vecRois) {
        auto* pRow = new QWidget(m_pRoiHost);
        auto* pRowLayout = new QHBoxLayout(pRow);
        pRowLayout->setContentsMargins(0, 0, 0, 0);
        auto* pLabel = new QLabel(r.strLabel, pRow);
        if (!r.strTip.isEmpty()) pLabel->setToolTip(r.strTip);   // 算子写的提示（如"相对基准坐标系；phi 为弧度"）原样给
        auto* pSummary = new QLabel(roiSummaryText(r.strShape, r.roi), pRow);
        pSummary->setStyleSheet(QStringLiteral("color: %1;").arg(strDim));
        pSummary->setToolTip(pSummary->text());   // 数字多时被省略号截断，悬停能看全
        auto* pBtn = new QPushButton(tr("在图上编辑"), pRow);
        pBtn->setToolTip(tr("在工作图上拖手柄改这个区域；确定后写回方案"));
        const QString strKey = r.strKey;   // 按值捕获：本 lambda 活得比 m_view 这一版久
        connect(pBtn, &QPushButton::clicked, this, [this, strKey] { emit editRequested(strKey); });
        pRowLayout->addWidget(pLabel);
        pRowLayout->addWidget(pSummary, 1);
        pRowLayout->addWidget(pBtn);
        m_pRoiLayout->addWidget(pRow);
    }

    // ---- 底部说明 ----
    if (m_view.vecRois.isEmpty() && m_view.strShapeKey.isEmpty()) {
        m_pHint->setText(tr("这个工具没有可编辑的区域"));
    } else if (m_view.vecRois.isEmpty()) {
        // 20260914 ZJH 有形状枚举却一行 Roi 都不可见：当前形状值不在任何 Roi 行的 lstShowWhen 里（方案手改坏了，
        // 或算子加了形状档却没配那一档的 Roi 参数）。说清楚，别让页面空着像坏了
        m_pHint->setText(tr("当前形状没有对应的区域参数——换一种形状，或检查方案文件"));
    } else {
        m_pHint->setText(tr("区域坐标相对基准坐标系：节点接了位置修正时，区域随零件走"));
    }
}

void RegionPage::onShapeActivated(int nIndex) {
    if (nIndex < 0 || nIndex >= m_view.lstShapeValue.size()) return;   // 下拉为空或越界：无事可做
    if (nIndex == m_view.nShapeIndex) return;                           // 选的还是当前那项：不写、不发
    if (!m_fnSetParam) return;                                          // 没注入写回：只读展示
    QString strErr;
    if (!m_fnSetParam(m_view.strShapeKey, m_view.lstShapeValue[nIndex], &strErr)) {
        // 20260914 ZJH 写回被拒（校验不过 / 节点不在）：下拉退回原项，原因写在底部——不能让下拉停在一个方案里
        // 并没有的值上
        const QSignalBlocker blocker(m_pShapeCombo);
        m_pShapeCombo->setCurrentIndex(m_view.nShapeIndex);
        m_pHint->setText(tr("改形状失败：%1").arg(strErr));
        return;
    }
    emit shapeChanged(m_view.strShapeKey);   // 窗口据此重喂本页（可见 Roi 行随形状变）、刷新设定页、自动运行到此
}

}
