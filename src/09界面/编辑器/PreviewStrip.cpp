#include "PreviewStrip.h"

#include "CheckItemRows.h"
#include "HalconView.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QVBoxLayout>
#include <QVector>   // 20260907 ZJH 终审 m：showRecord 里直接构造 QVector<abi::CheckItem>{}，原来靠别的头文件间接带进来

#include <initializer_list>   // 20260907 ZJH setRegionBarMode 里 std::initializer_list<QWidget*>——不同具体类型的控件要收进同一个统一指针类型的花括号列表才能遍历

namespace quartz::ui {

PreviewStrip::PreviewStrip(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(4, 4, 4, 4);
    pLayout->setSpacing(4);

    // ---- 顶部一行：标题 + 弹簧 + 确定/取消（缺省隐藏）+ 冻结 ----
    auto* pTopLayout = new QHBoxLayout();
    pTopLayout->setContentsMargins(0, 0, 0, 0);

    m_pTitle = new QLabel(this);
    // 20260907 ZJH 终审 m5：标题文字里带工位名与节点名，两者都来自方案配置、不完全可控，理由与下面 :59-61
    // 那句摘要标签的既有防御逐字相同——防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML 标签，
    // 轻则名字被吞掉一段，重则把配方里的一串文本当富文本渲染
    m_pTitle->setTextFormat(Qt::PlainText);
    pTopLayout->addWidget(m_pTitle, 0, Qt::AlignVCenter);
    pTopLayout->addStretch(1);

    m_pBtnAccept = new QPushButton(QStringLiteral("确定"), this);
    m_pBtnAccept->setVisible(false);   // 20260907 ZJH 简报：确定/取消缺省隐藏，ROI 编辑期由 EditorWindow 调 setRoiButtonsVisible(true) 才现身
    connect(m_pBtnAccept, &QPushButton::clicked, this, &PreviewStrip::roiAccept);
    pTopLayout->addWidget(m_pBtnAccept, 0, Qt::AlignVCenter);

    m_pBtnCancel = new QPushButton(QStringLiteral("取消"), this);
    m_pBtnCancel->setVisible(false);
    connect(m_pBtnCancel, &QPushButton::clicked, this, &PreviewStrip::roiCancel);
    pTopLayout->addWidget(m_pBtnCancel, 0, Qt::AlignVCenter);

    m_pBtnFreeze = new QPushButton(QStringLiteral("冻结"), this);
    m_pBtnFreeze->setCheckable(true);
    connect(m_pBtnFreeze, &QPushButton::toggled, this, [this](bool bChecked) {
        // 20260907 ZJH 本类直接拥有这个 HalconView（view() 返回的就是它），不像 TopBar 那样必须经外部窗口
        // 转一圈才能拿到视图指针——按钮点下去立刻对自己的 view 生效，不依赖 EditorWindow 有没有连
        // freezeToggled，避免出现"勾选框打上了、画面却没冻住"的死控件；freezeToggled 仍然照发，供外部需要
        // 感知这一动作时使用（比如以后要在提示区补一句"已冻结"）
        m_pView->setFrozen(bChecked);
        emit freezeToggled(bChecked);
    });
    pTopLayout->addWidget(m_pBtnFreeze, 0, Qt::AlignVCenter);

    pLayout->addLayout(pTopLayout);

    // 20260907 ZJH SM P2：区域编辑条。放在视图上方而不是下方——用户的视线在图上，按钮在图的上沿离手近；缺省隐藏，不占高度
    m_pRegionBar = new QWidget(this);
    auto* pBar = new QHBoxLayout(m_pRegionBar);
    pBar->setContentsMargins(0, 0, 0, 0);
    pBar->setSpacing(6);
    m_pRegionTitle = new QLabel(m_pRegionBar);
    m_pRegionTitle->setTextFormat(Qt::PlainText);
    pBar->addWidget(m_pRegionTitle);
    m_pShapeBox = new QComboBox(m_pRegionBar);
    m_pShapeBox->addItem(QStringLiteral("矩形"), QStringLiteral("rect1"));
    m_pShapeBox->addItem(QStringLiteral("旋转矩形"), QStringLiteral("rect2"));
    m_pShapeBox->addItem(QStringLiteral("圆"), QStringLiteral("circle"));
    m_pShapeBox->addItem(QStringLiteral("多边形"), QStringLiteral("polygon"));
    pBar->addWidget(m_pShapeBox);
    m_pVertexBox = new QSpinBox(m_pRegionBar);
    m_pVertexBox->setRange(4, 12); m_pVertexBox->setSingleStep(2); m_pVertexBox->setValue(4);
    m_pVertexBox->setPrefix(QStringLiteral("顶点 "));
    m_pVertexBox->setVisible(false);
    pBar->addWidget(m_pVertexBox);
    connect(m_pShapeBox, &QComboBox::currentIndexChanged, this, [this](int) { m_pVertexBox->setVisible(regionShape() == QStringLiteral("polygon")); });
    m_pBtnNewShape = new QPushButton(QStringLiteral("新图形"), m_pRegionBar);
    m_pBtnAdd = new QPushButton(QStringLiteral("加入"), m_pRegionBar);
    m_pBtnUndo = new QPushButton(QStringLiteral("撤销"), m_pRegionBar);
    m_pBtnClear = new QPushButton(QStringLiteral("清空"), m_pRegionBar);
    m_pBtnFinish = new QPushButton(QStringLiteral("完成"), m_pRegionBar);
    m_pBtnRegionCancel = new QPushButton(QStringLiteral("取消"), m_pRegionBar);
    for (QPushButton* p : {m_pBtnNewShape, m_pBtnAdd, m_pBtnUndo, m_pBtnClear, m_pBtnFinish, m_pBtnRegionCancel}) pBar->addWidget(p);
    connect(m_pBtnNewShape, &QPushButton::clicked, this, &PreviewStrip::regionNewShape);
    connect(m_pBtnAdd, &QPushButton::clicked, this, &PreviewStrip::regionAdd);
    connect(m_pBtnUndo, &QPushButton::clicked, this, &PreviewStrip::regionUndo);
    connect(m_pBtnClear, &QPushButton::clicked, this, &PreviewStrip::regionClear);
    connect(m_pBtnFinish, &QPushButton::clicked, this, &PreviewStrip::regionFinish);
    connect(m_pBtnRegionCancel, &QPushButton::clicked, this, &PreviewStrip::regionCancel);
    pBar->addStretch(1);
    m_pRegionInfo = new QLabel(m_pRegionBar);
    m_pRegionInfo->setTextFormat(Qt::PlainText);
    pBar->addWidget(m_pRegionInfo);
    m_pRegionBar->setVisible(false);
    pLayout->addWidget(m_pRegionBar, 0);

    // ---- 中间：HalconView ----
    m_pView = new HalconView(this);
    m_pView->setMinimumHeight(160);   // 20260907 ZJH 简报硬指标
    pLayout->addWidget(m_pView, 1);

    // ---- 底部：检查项摘要 ----
    m_pSummary = new QLabel(this);
    // 20260907 ZJH 摘要文字来自检查项名/实测值/判定，源头是算子产出与方案配置，不完全可控，同 TopBar 三处
    // chip 的既有防御（TopBar.cpp 构造函数注释原文），防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML
    m_pSummary->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pSummary, 0);

    refreshTitle();
    m_pSummary->setText(QStringLiteral("—"));   // 20260907 ZJH 构造完、第一次 showRecord 之前：没有任何检查项可言，同「无检查项」分支同一个占位符
}

HalconView* PreviewStrip::view() {
    return m_pView;
}

void PreviewStrip::showRecord(const RecordView& v, const QString& strNode) {
    m_strNode = strNode;
    refreshTitle();

    m_pView->setNodeFilter(strNode);   // 20260907 ZJH 顺序要求（简报原文，见头文件 showRecord 声明处注释）
    m_pView->showRecord(v);

    // 20260907 ZJH 摘要行：该节点检查项「名 实测 判定」用 · 连接；没有检查项（这个节点本身不产出 CheckItem，
    // 或还没跑到这个节点，或 pDisplay 为空——RecordView::bHasFrame 为真也可能 pFrame/pDisplay 为空，见
    // RecordView.h 类头注释）显示「—」，与其它面板"未知用破折号"的既有约定一致（TopBar::refreshCameraChip 同款）。
    // 显式构造空 QVector 而不是在三元表达式里写裸花括号——`cond ? v.pDisplay->items : {}` 这种写法里 `{}`
    // 不是一个有类型的表达式，不能直接作为条件运算符的第三操作数，写成局部变量更保险也更清楚
    const QVector<abi::CheckItem> vecItems = v.pDisplay ? v.pDisplay->items : QVector<abi::CheckItem>{};
    const QVector<CheckItemRow> vecRows = checkItemRows(vecItems, strNode);
    if (vecRows.isEmpty()) {
        m_pSummary->setText(QStringLiteral("—"));
        return;
    }
    QStringList lstParts;
    lstParts.reserve(vecRows.size());
    for (const CheckItemRow& row : vecRows) {
        lstParts << QStringLiteral("%1 %2 %3").arg(row.strName, row.strValue, row.strVerdict);
    }
    m_pSummary->setText(lstParts.join(QStringLiteral(" · ")));
}

void PreviewStrip::setRoiButtonsVisible(bool bVisible) {
    m_pBtnAccept->setVisible(bVisible);
    m_pBtnCancel->setVisible(bVisible);
}

void PreviewStrip::setFrozen(bool bFrozen) {
    m_pView->setFrozen(bFrozen);
    // 20260907 ZJH 窗口驱动按钮：QSignalBlocker 挡住 setChecked 触发的 toggled(bool)，不经用户点击就不重复
    // 转发 freezeToggled——这条调用链是"外部已经决定冻结态，只是把按钮外观掰回去"，同 TopBar::setFrozen 的既有理由
    const QSignalBlocker blocker(m_pBtnFreeze);
    m_pBtnFreeze->setChecked(bFrozen);
}

bool PreviewStrip::frozen() const {
    return m_pView->frozen();
}

void PreviewStrip::setFreezeEnabled(bool bEnabled) {
    // 20260907 ZJH 只改可用性，不动勾选态：禁用期间按钮该显示成什么样（按下 / 弹起）由当前冻结态决定，
    // 与"能不能点"是两件事。ROI 编辑期恰恰是"画面已冻住且不许再动"，两者必须同时成立
    m_pBtnFreeze->setEnabled(bEnabled);
}

void PreviewStrip::refreshTitle() {
    m_pTitle->setText(m_strNode.isEmpty() ? QStringLiteral("预览") : QStringLiteral("预览 · %1").arg(m_strNode));
}

// 20260907 ZJH SM Task 7：三态切换。Hidden 整条隐藏；Edit 全部控件现身；Inspect 只留标题+信息+一个「关闭」——
// 检视模式不许改形状/顶点数，也不许再画/加入/撤销/清空/完成，故这些控件与 Edit 共享同一批但按 bEdit 收放
void PreviewStrip::setRegionBarMode(RegionBarMode mode, const QString& strTitle) {
    const bool bEdit = mode == RegionBarMode::Edit;
    m_pRegionBar->setVisible(mode != RegionBarMode::Hidden);
    m_pRegionTitle->setText(strTitle);
    for (QWidget* p : std::initializer_list<QWidget*>{m_pShapeBox, m_pBtnNewShape, m_pBtnAdd, m_pBtnUndo, m_pBtnClear, m_pBtnFinish}) p->setVisible(bEdit);
    m_pVertexBox->setVisible(bEdit && regionShape() == QStringLiteral("polygon"));
    m_pBtnRegionCancel->setText(bEdit ? QStringLiteral("取消") : QStringLiteral("关闭"));
    if (mode == RegionBarMode::Hidden) m_pRegionInfo->clear();
}

void PreviewStrip::setRegionInfo(const QString& strText) { m_pRegionInfo->setText(strText); }

QString PreviewStrip::regionShape() const { return m_pShapeBox->currentData().toString(); }

int PreviewStrip::regionVertexCount() const { return m_pVertexBox->value(); }

}
