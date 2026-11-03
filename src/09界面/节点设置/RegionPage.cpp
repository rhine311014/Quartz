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

// 20261031 ZJH 构造：上面形状行、中间 ROI 行容器、底部说明，先按空视图摆一次
RegionPage::RegionPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 整页竖排
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)

    // 20260914 ZJH 「形状」行。算子不给选形状时整行藏起来——摆一个只有一项的下拉只会让人去点它
    m_pShapeRow = new QWidget(this);
    auto* pShapeLayout = new QHBoxLayout(m_pShapeRow);  // 20261031 ZJH 形状行内横排：标签加下拉
    pShapeLayout->setContentsMargins(0, 0, 0, 0);       // 20261031 ZJH 行内不留边，与页面其余行对齐
    pShapeLayout->addWidget(new QLabel(tr("形状"), m_pShapeRow));  // 20261031 ZJH 行首的「形状」字样
    m_pShapeCombo = new QComboBox(m_pShapeRow);                  // 20261031 ZJH 形状下拉
    m_pShapeCombo->setToolTip(tr("换形状后，下面列出的就是那种形状的区域；各形状的区域各自保存，切回去还在"));  // 20261031 ZJH 悬停说明换形状后各形状的区域各自保留
    pShapeLayout->addWidget(m_pShapeCombo, 1);                   // 20261031 ZJH 下拉占满行内剩余宽度
    pLayout->addWidget(m_pShapeRow);  // 20261031 ZJH 形状行放在页面最上面

    // 20260914 ZJH ROI 行的容器：每次 setView 清空重摆（行数随形状变）
    m_pRoiHost = new QWidget(this);
    m_pRoiLayout = new QVBoxLayout(m_pRoiHost);     // 20261031 ZJH 容器内竖排，一个 ROI 一行
    m_pRoiLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 容器不留边
    m_pRoiLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    pLayout->addWidget(m_pRoiHost);                 // 20261031 ZJH ROI 容器放在形状行下面
    pLayout->addStretch(1);  // 20261031 ZJH 下面留弹簧，内容贴上排列

    m_pHint = new QLabel(this);                     // 20261031 ZJH 底部说明
    m_pHint->setWordWrap(true);                     // 20261031 ZJH 说明可能较长，允许折行
    m_pHint->setTextFormat(Qt::PlainText);          // 20261031 ZJH 按纯文本显示，失败原因原样给
    pLayout->addWidget(m_pHint);                    // 20261031 ZJH 说明放在最底下

    // 20260914 ZJH Qt 6 的 QComboBox::activated 只剩 int 一个重载，直接取地址不必 qOverload
    connect(m_pShapeCombo, &QComboBox::activated, this, &RegionPage::onShapeActivated);
    rebuild();   // 空视图：只有一句"没有可编辑的区域"
}

// 20261031 ZJH 全量换内容并重摆页面
void RegionPage::setView(const RegionView& view) {
    m_view = view;   // 记下：改形状时要查键与值表，rebuild 也从它读
    rebuild();       // 20261031 ZJH 按新内容重摆
}

// 20261031 ZJH 按当前内容重摆：形状下拉、ROI 行、底部说明
void RegionPage::rebuild() {
    // ---- 形状下拉 ----
    m_pShapeRow->setVisible(!m_view.strShapeKey.isEmpty());
    {
        // 20260914 ZJH 程序设值不该触发 onShapeActivated（activated 本来就只在用户操作时发，QSignalBlocker 是双保险）
        const QSignalBlocker blocker(m_pShapeCombo);
        m_pShapeCombo->clear();  // 20261031 ZJH 清掉旧选项
        m_pShapeCombo->addItems(m_view.lstShapeText);         // 20261031 ZJH 灌入算子给的形状显示名
        m_pShapeCombo->setCurrentIndex(m_view.nShapeIndex);   // -1 = 当前值不在表里：留空，不默默选第一项
    }

    // ---- ROI 行：先清空 ----
    // 20260914 ZJH 用 deleteLater 而不是 delete：rebuild 可能在某个「在图上编辑」按钮的 clicked 调用栈里被
    // 同步触发（窗口收到信号后立刻重喂本页），在按钮自己的信号处理里 delete 它是未定义行为
    while (QLayoutItem* pItem = m_pRoiLayout->takeAt(0)) {
        if (QWidget* pWidget = pItem->widget()) { pWidget->hide(); pWidget->deleteLater(); }  // 20261031 ZJH 先藏起来再延后删，避免在自己的信号里被删
        delete pItem;  // 20261031 ZJH 删掉布局项本身
    }
    const QString strDim = Theme::instance().tokens().colorTextDim.name();                    // 20261031 ZJH 摘要文字用的次要色名
    for (const RegionRoiRow& r : m_view.vecRois) {  // 20261031 ZJH 每个可见的 ROI 建一行
        auto* pRow = new QWidget(m_pRoiHost);       // 20261031 ZJH 这一行的容器
        auto* pRowLayout = new QHBoxLayout(pRow);   // 20261031 ZJH 行内横排：标签、摘要、按钮
        pRowLayout->setContentsMargins(0, 0, 0, 0);              // 20261031 ZJH 行内不留边
        auto* pLabel = new QLabel(r.strLabel, pRow);             // 20261031 ZJH ROI 的标签
        if (!r.strTip.isEmpty()) pLabel->setToolTip(r.strTip);   // 算子写的提示（如"相对基准坐标系；phi 为弧度"）原样给
        auto* pSummary = new QLabel(roiSummaryText(r.strShape, r.roi), pRow);  // 20261031 ZJH 当前区域值的一行摘要，与设定页同一份文案
        pSummary->setStyleSheet(QStringLiteral("color: %1;").arg(strDim));     // 20261031 ZJH 摘要用次要色
        pSummary->setToolTip(pSummary->text());   // 数字多时被省略号截断，悬停能看全
        auto* pBtn = new QPushButton(tr("在图上编辑"), pRow);                       // 20261031 ZJH 在图上编辑按钮
        pBtn->setToolTip(tr("在工作图上拖手柄改这个区域；确定后写回方案"));  // 20261031 ZJH 悬停说明怎么改、何时写回
        const QString strKey = r.strKey;   // 按值捕获：本 lambda 活得比 m_view 这一版久
        connect(pBtn, &QPushButton::clicked, this, [this, strKey] { emit editRequested(strKey); });  // 20261031 ZJH 点了只发信号，由窗口开图上编辑
        pRowLayout->addWidget(pLabel);     // 20261031 ZJH 标签在最左
        pRowLayout->addWidget(pSummary, 1);  // 20261031 ZJH 摘要占满中间
        pRowLayout->addWidget(pBtn);         // 20261031 ZJH 按钮在最右
        m_pRoiLayout->addWidget(pRow);       // 20261031 ZJH 这一行加进容器
    }

    // ---- 底部说明 ----
    if (m_view.vecRois.isEmpty() && m_view.strShapeKey.isEmpty()) {
        m_pHint->setText(tr("这个工具没有可编辑的区域"));  // 20261031 ZJH 既没有区域也没有形状可选
    } else if (m_view.vecRois.isEmpty()) {     // 20261031 ZJH 有形状枚举却没有可见的区域
        // 20260914 ZJH 有形状枚举却一行 Roi 都不可见：当前形状值不在任何 Roi 行的 lstShowWhen 里（方案手改坏了，
        // 或算子加了形状档却没配那一档的 Roi 参数）。说清楚，别让页面空着像坏了
        m_pHint->setText(tr("当前形状没有对应的区域参数——换一种形状，或检查方案文件"));
    } else {  // 20261031 ZJH 有区域可编辑
        m_pHint->setText(tr("区域坐标相对基准坐标系：节点接在轮廓匹配后面时，区域随零件走"));   // 20261103 ZJH 位置修正已删，改说匹配  // 20261031 ZJH 提醒区域坐标相对基准坐标系
    }
}

// 20261031 ZJH 用户在下拉里选了一个形状：写回方案，失败时退回原项
void RegionPage::onShapeActivated(int nIndex) {
    if (nIndex < 0 || nIndex >= m_view.lstShapeValue.size()) return;   // 下拉为空或越界：无事可做
    if (nIndex == m_view.nShapeIndex) return;                           // 选的还是当前那项：不写、不发
    if (!m_fnSetParam) return;                                          // 没注入写回：只读展示
    QString strErr;  // 20261031 ZJH 写回失败的原因
    if (!m_fnSetParam(m_view.strShapeKey, m_view.lstShapeValue[nIndex], &strErr)) {  // 20261031 ZJH 按形状枚举的键写回选中的那个值
        // 20260914 ZJH 写回被拒（校验不过 / 节点不在）：下拉退回原项，原因写在底部——不能让下拉停在一个方案里
        // 并没有的值上
        const QSignalBlocker blocker(m_pShapeCombo);
        m_pShapeCombo->setCurrentIndex(m_view.nShapeIndex);  // 20261031 ZJH 下拉退回原来那项
        m_pHint->setText(tr("改形状失败：%1").arg(strErr));        // 20261031 ZJH 底部说写回失败的原因
        return;  // 20261031 ZJH 失败就不发形状已变信号
    }
    emit shapeChanged(m_view.strShapeKey);   // 窗口据此重喂本页（可见 Roi 行随形状变）、刷新设定页、自动运行到此
}

}
