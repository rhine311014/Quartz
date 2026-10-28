#include "PreviewStrip.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气

#include "CheckItemRows.h"
#include "ElidedChip.h"   // 20260925 ZJH 摘要行会让路（见头文件 m_pSummary 的注释）
#include "HalconView.h"
#include "IconNames.h"   // 20261028 ZJH P3-b：缩放按钮与区域形状的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon

#include <QAbstractButton>   // 20260925 ZJH B5：QButtonGroup::buttonClicked 的形参类型
#include <QButtonGroup>      // 20260925 ZJH B5：「底图 | 输入 | 输出」三颗互斥
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QAction>            // 20260930 ZJH 方案 G：ROI 按钮 ▾ 表里的每一行
#include <QCoreApplication>   // 20260930 ZJH 方案 G：形状名的翻译（匿名命名空间里的函数没有 tr）
#include <QDoubleSpinBox>     // 20260930 ZJH 方案 G：数值框
#include <QMenu>              // 20260930 ZJH 方案 G：ROI 按钮的 ▾ 表
#include <QToolButton>        // 20260930 ZJH 方案 G：ROI 按钮（主体 + ▾）
#include "ViewGeometry.h"     // 20260930 ZJH 方案 G：roiFields / roiFromFields（数值框与 ROI 互换）
#include <QStringList>
#include <QVBoxLayout>
#include <QVector>   // 20260907 ZJH 终审 m：showRecord 里直接构造 QVector<abi::CheckItem>{}，原来靠别的头文件间接带进来

#include <initializer_list>   // 20260907 ZJH setRegionBarMode 里 std::initializer_list<QWidget*>——不同具体类型的控件要收进同一个统一指针类型的花括号列表才能遍历

namespace quartz::ui {

PreviewStrip::PreviewStrip(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 4, 4)
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    // ---- 顶部一行：标题 + 弹簧 + 确定/取消（缺省隐藏）+ 冻结 ----
    auto* pTopLayout = new QHBoxLayout();
    pTopLayout->setContentsMargins(0, 0, 0, 0);

    // 20260930 ZJH 改用会让路的 ElidedChip（用户 09-30「运行图像 UI 界面会变化」）：标题每轮都变（「预览 · 节点 · 输出：xxx（不画叠加）」），
    // 普通 QLabel 的最小宽度就是整句话宽，调机态里它会把中央列撑宽、左右两栏变窄；而中央列一变宽窄，图就跟着重算视野
    m_pTitle = new ElidedChip(this);
    // 20260907 ZJH 终审 m5：标题文字里带工位名与节点名，两者都来自方案配置、不完全可控，理由与下面 m_pSummary
    // 那句摘要标签的既有防御逐字相同——防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML 标签，
    // 轻则名字被吞掉一段，重则把配方里的一串文本当富文本渲染
    m_pTitle->setTextFormat(Qt::PlainText);
    pTopLayout->addWidget(m_pTitle, 0, Qt::AlignVCenter);

    // 20260925 ZJH B5（Ruling B5）：「底图 | 输入 | 输出」。三颗短按钮而不是按输出图名字生成的页签——
    // 光度立体有 4 张输出、名字又长，页签会把预览条的最小宽度撑大、把窗口挤出屏幕；多张输出时旁边出一个下拉。
    // 不绑空格键：流程画布已经用按住空格平移，设置窗口里空格又会点下有焦点的按钮
    m_pViewBar = new QWidget(this);
    auto* pViewLayout = new QHBoxLayout(m_pViewBar);
    pViewLayout->setContentsMargins(uiTokens().nSpace2, 0, 0, 0);   // 与标题隔开一点（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 0, 0, 0)）
    pViewLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    m_pBtnViewBase = new QPushButton(tr("底图"), m_pViewBar);
    m_pBtnViewBase->setToolTip(tr("工作图——训练、画 ROI 用的就是这张。带本节点的叠加"));
    m_pBtnViewInput = new QPushButton(tr("输入"), m_pViewBar);
    m_pBtnViewInput->setToolTip(tr("本节点真正读的那张图（参数 imageFrom 指的，比如上游预处理的输出）。"
                                               "带本节点的叠加——算子的叠加坐标就在这张图上"));
    m_pBtnViewOutput = new QPushButton(tr("输出"), m_pViewBar);
    m_pBtnViewOutput->setToolTip(tr("本节点这一轮写出的图。不画叠加：叠加的坐标在输入图上，"
                                                "镜像、旋转、摆正之后图幅可能不变、坐标却变了，画上去会偏"));
    m_pViewGroup = new QButtonGroup(this);
    m_pViewGroup->setExclusive(true);
    for (QPushButton* pBtn : {m_pBtnViewBase, m_pBtnViewInput, m_pBtnViewOutput}) {
        pBtn->setCheckable(true);
        pBtn->setFocusPolicy(Qt::NoFocus);   // 不抢焦点：属性面板里正在敲的数字不能因为点了一下切图就被提交/打断
        m_pViewGroup->addButton(pBtn);
        pViewLayout->addWidget(pBtn);
    }
    m_pBtnViewBase->setChecked(true);
    m_pOutputBox = new QComboBox(m_pViewBar);
    m_pOutputBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_pOutputBox->setMinimumContentsLength(5);   // 名字再长也不撑宽标题行（下拉展开时照样看得全）
    m_pOutputBox->setFocusPolicy(Qt::NoFocus);
    m_pOutputBox->setToolTip(tr("这个节点写出了不止一张图，选看哪一张"));
    m_pOutputBox->setVisible(false);
    pViewLayout->addWidget(m_pOutputBox);
    m_pViewBar->setVisible(false);   // 缺省隐藏：宿主调 setImageViews 且真有可切的图才出现
    pTopLayout->addWidget(m_pViewBar, 0, Qt::AlignVCenter);
    // buttonClicked 只由用户点击触发，程序化 setChecked 不会走到这里（同 TopBar 两段开关的既有做法）
    connect(m_pViewGroup, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* pBtn) {
        // 点「输出」时下拉才有意义；点别的，下拉留着上次的选择（再点回「输出」还是那张）
        m_pOutputBox->setEnabled(pBtn == m_pBtnViewOutput);
        emitImageViewChosen();
    });
    connect(m_pOutputBox, &QComboBox::activated, this, [this](int) {
        // 在下拉里挑了一张：顺手切到「输出」——挑输出图的意思就是要看它
        m_pBtnViewOutput->setChecked(true);
        emitImageViewChosen();
    });

    pTopLayout->addStretch(1);
    // 20260925 ZJH B1（阿丘 txck.png）：鼠标所在像素的读数，常驻在标题行右侧——这一行本来就空着一大截。
    // 最小宽度按灰度图的常见长度定，数字位数变化时标签不来回伸缩、标题也不跟着跳；彩色图更长时再往左让
    m_pReadout = new QLabel(this);
    m_pReadout->setTextFormat(Qt::PlainText);
    m_pReadout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_pReadout->setMinimumWidth(m_pReadout->fontMetrics().horizontalAdvance(tr("底图 5472×3648 · x 5471 y 3647 · 灰度 255")));
    m_pReadout->setToolTip(tr("鼠标所在像素。读的是画面上这张底图——节点设置窗口里它是源图，"
                                          "不一定是这个节点实际读的那张（例如经过预处理之后的）"));
    pTopLayout->addWidget(m_pReadout, 0, Qt::AlignVCenter);

    m_pBtnAccept = new QPushButton(tr("确定"), this);
    m_pBtnAccept->setVisible(false);   // 20260907 ZJH 简报：确定/取消缺省隐藏，ROI 编辑期由 FlowEditController 调 setRoiButtonsVisible(true) 才现身
    connect(m_pBtnAccept, &QPushButton::clicked, this, &PreviewStrip::roiAccept);
    pTopLayout->addWidget(m_pBtnAccept, 0, Qt::AlignVCenter);

    m_pBtnCancel = new QPushButton(tr("取消"), this);
    m_pBtnCancel->setVisible(false);
    connect(m_pBtnCancel, &QPushButton::clicked, this, &PreviewStrip::roiCancel);
    pTopLayout->addWidget(m_pBtnCancel, 0, Qt::AlignVCenter);

    // 20260916 ZJH 「冻结」按钮已删（用户指令）：预览条不再提供手动冻结；ROI 编辑期的自动冻结与本地试跑结果态走 setFrozen

    pLayout->addLayout(pTopLayout);

    // ---- 20260930 ZJH 框选工具：并在标题行里（方案 G：照猫头鹰的图像窗「− 100% + 适应 ｜ ROI ▾」）----
    // 缺省隐藏：只有调机态主界面那份预览条（FlowEditController）调 setRoiBarEnabled(true) 才出来并常驻；
    // 模板设置窗口那份从不启用，标题行与行为一个字都不变。插在标题行「确定 / 取消」之前（那两颗在启用后始终藏着）
    m_pRoiTools = new QWidget(this);
    auto* pToolsLayout = new QHBoxLayout(m_pRoiTools);
    pToolsLayout->setContentsMargins(uiTokens().nSpace2, 0, 0, 0);   // 与左边的读数 / 数值框隔开一点（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 0, 0, 0)）
    pToolsLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    // 数值框：框的时候顶替像素读数那一格（setRoiFields 按形状建框，clearRoiFields 收起）
    m_pRoiNums = new QWidget(m_pRoiTools);
    auto* pNumsLayout = new QHBoxLayout(m_pRoiNums);
    pNumsLayout->setContentsMargins(0, 0, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 0, 8, 0)
    pNumsLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    m_pRoiNums->setVisible(false);
    pToolsLayout->addWidget(m_pRoiNums, 0, Qt::AlignVCenter);
    // 缩放：− / 百分比 / + / 适应。按钮都不抢焦点——属性面板里正在敲的数字不能被它们打断
    m_pBtnZoomOut = new QPushButton(m_pRoiTools);                                  // 20261028 ZJH P3-b：只有图标（原 − 字）
    m_pBtnZoomOut->setIcon(themedIcon(QString::fromLatin1(icons::kZoomOut)));     // 20261028 ZJH P3-b：缩小图标
    m_pBtnZoomOut->setIconSize(QSize(16, 16));                                     // 20261028 ZJH 16 逻辑像素
    m_pBtnZoomOut->setToolTip(tr("缩小一档（同滚轮）"));
    m_pBtnZoomOut->setAccessibleName(m_pBtnZoomOut->toolTip());                    // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    m_pBtnZoomIn = new QPushButton(m_pRoiTools);                                   // 20261028 ZJH P3-b：只有图标（原 + 字）
    m_pBtnZoomIn->setIcon(themedIcon(QString::fromLatin1(icons::kZoomIn)));       // 20261028 ZJH P3-b：放大图标
    m_pBtnZoomIn->setIconSize(QSize(16, 16));                                      // 20261028 ZJH 16 逻辑像素
    m_pBtnZoomIn->setToolTip(tr("放大一档（同滚轮）"));
    m_pBtnZoomIn->setAccessibleName(m_pBtnZoomIn->toolTip());                      // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    m_pZoomLabel = new QLabel(QStringLiteral("—"), m_pRoiTools);
    m_pZoomLabel->setAlignment(Qt::AlignCenter);
    m_pZoomLabel->setMinimumWidth(m_pZoomLabel->fontMetrics().horizontalAdvance(QStringLiteral("3200%")) + 8);   // 最长的百分比也放得下，数字变长不挤动别人
    m_pBtnRoiFit = new QPushButton(tr("适应"), m_pRoiTools);
    m_pBtnRoiFit->setToolTip(tr("整幅图放回视野正中（同双击图像）"));
    for (QPushButton* pBtn : {m_pBtnZoomOut, m_pBtnZoomIn, m_pBtnRoiFit}) pBtn->setFocusPolicy(Qt::NoFocus);
    // m_pView 还没建，按下时才取——lambda 里读成员，不在这里捕获一个空指针
    connect(m_pBtnZoomOut, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->zoomStep(false); });
    connect(m_pBtnZoomIn, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->zoomStep(true); });
    connect(m_pBtnRoiFit, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->fitToWindow(); });
    pToolsLayout->addWidget(m_pBtnZoomOut, 0, Qt::AlignVCenter);
    pToolsLayout->addWidget(m_pZoomLabel, 0, Qt::AlignVCenter);
    pToolsLayout->addWidget(m_pBtnZoomIn, 0, Qt::AlignVCenter);
    pToolsLayout->addWidget(m_pBtnRoiFit, 0, Qt::AlignVCenter);
    // ROI 按钮：主体 = 画缺省那个区域；▾ = 列出这个节点能框的区域与形状（猫头鹰那颗带下拉的 ROI 按钮）
    m_pBtnRoi = new QToolButton(m_pRoiTools);
    m_pBtnRoi->setPopupMode(QToolButton::MenuButtonPopup);
    m_pBtnRoi->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);   // 20261028 ZJH P3-b：形状图标 + 「ROI」（原来只有字，形状是字前的符号）
    m_pBtnRoi->setIconSize(QSize(16, 16));                          // 20261028 ZJH 16 逻辑像素
    m_pBtnRoi->setCheckable(true);                 // 画框 / 调手柄的时候按下去
    m_pBtnRoi->setFocusPolicy(Qt::NoFocus);
    m_pRoiMenu = new QMenu(m_pBtnRoi);
    m_pBtnRoi->setMenu(m_pRoiMenu);
    connect(m_pBtnRoi, &QToolButton::clicked, this, [this] {
        // 用户点了主体：画缺省那个。可勾选按钮被点时 Qt 已经先翻了勾——宿主真进了画框会再按住它，没进就按原状摆回去
        if (!m_strRoiDefaultKey.isEmpty()) emit roiToolClicked(m_strRoiDefaultKey);
        refreshRoiButton();
    });
    pToolsLayout->addSpacing(6);
    pToolsLayout->addWidget(m_pBtnRoi, 0, Qt::AlignVCenter);
    // 20261012 ZJH Q5 easyTouch：「取样」开关（按下 = 鼠标停在边上看建议、单击写进工具）与「调优」（按当前框估阈值 / 极性 / 最小分数）。
    // 缺省灰着，宿主按选中节点 setTouchState
    m_pBtnTouch = new QToolButton(m_pRoiTools);
    m_pBtnTouch->setText(tr("取样"));
    m_pBtnTouch->setCheckable(true);
    m_pBtnTouch->setFocusPolicy(Qt::NoFocus);
    m_pBtnTouch->setEnabled(false);
    connect(m_pBtnTouch, &QToolButton::clicked, this, [this](bool bChecked) { emit touchToggled(bChecked); });
    m_pBtnTune = new QToolButton(m_pRoiTools);
    m_pBtnTune->setText(tr("调优"));
    m_pBtnTune->setFocusPolicy(Qt::NoFocus);
    m_pBtnTune->setEnabled(false);
    connect(m_pBtnTune, &QToolButton::clicked, this, &PreviewStrip::tuneClicked);
    pToolsLayout->addWidget(m_pBtnTouch, 0, Qt::AlignVCenter);
    pToolsLayout->addWidget(m_pBtnTune, 0, Qt::AlignVCenter);
    // 完成 / 取消：只在画框 / 调手柄的时候出现。松手就生效（用户 09-30 选 A），所以「完成」只是收起手柄；「取消」退回开始框之前
    m_pBtnRoiAccept = new QPushButton(tr("完成"), m_pRoiTools);
    m_pBtnRoiAccept->setToolTip(tr("收起手柄——改动在每次松手时已经生效"));
    m_pBtnRoiAccept->setVisible(false);
    connect(m_pBtnRoiAccept, &QPushButton::clicked, this, &PreviewStrip::roiAccept);   // 与标题行那颗同一个信号：收尾统一由宿主做
    m_pBtnRoiCancel = new QPushButton(tr("取消"), m_pRoiTools);
    m_pBtnRoiCancel->setToolTip(tr("退回到开始框之前的样子"));
    m_pBtnRoiCancel->setVisible(false);
    connect(m_pBtnRoiCancel, &QPushButton::clicked, this, &PreviewStrip::roiCancel);
    pToolsLayout->addWidget(m_pBtnRoiAccept, 0, Qt::AlignVCenter);
    pToolsLayout->addWidget(m_pBtnRoiCancel, 0, Qt::AlignVCenter);
    m_pRoiTools->setVisible(false);
    compactTitleButtons();   // 20261012 ZJH Q5 评审 B-11：标题行的按钮按字宽给最小宽度
    pTopLayout->insertWidget(pTopLayout->indexOf(m_pBtnAccept), m_pRoiTools, 0, Qt::AlignVCenter);
    refreshRoiButton();

    // 20260907 ZJH SM P2：区域编辑条。放在视图上方而不是下方——用户的视线在图上，按钮在图的上沿离手近；缺省隐藏，不占高度
    m_pRegionBar = new QWidget(this);
    auto* pBar = new QHBoxLayout(m_pRegionBar);
    pBar->setContentsMargins(0, 0, 0, 0);
    pBar->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pRegionTitle = new QLabel(m_pRegionBar);
    m_pRegionTitle->setTextFormat(Qt::PlainText);
    pBar->addWidget(m_pRegionTitle);
    m_pShapeBox = new QComboBox(m_pRegionBar);
    m_pShapeBox->addItem(tr("矩形"), QStringLiteral("rect1"));
    m_pShapeBox->addItem(tr("旋转矩形"), QStringLiteral("rect2"));
    m_pShapeBox->addItem(tr("圆"), QStringLiteral("circle"));
    m_pShapeBox->addItem(tr("多边形"), QStringLiteral("polygon"));
    // 20260921 ZJH 用户 09-21：「掩模少了自由路径和全图填充，自由路径可以把全图填充的抠出来」。
    // 这两项是**配套**的一种画法，对大圆弧/不规则件比一个个摆矩形省事得多：
    //   先「全图填充 + 加入」盖满整张图，再「自由路径 + 擦除」把要保留的那一块抠出来。
    // 没有它们时，用户只能用矩形去逼近一条弧边，边上永远留锯齿
    m_pShapeBox->addItem(tr("自由路径"), QStringLiteral("freehand"));
    m_pShapeBox->addItem(tr("全图填充"), QStringLiteral("fullimage"));
    pBar->addWidget(m_pShapeBox);
    m_pVertexBox = new QSpinBox(m_pRegionBar);
    m_pVertexBox->setRange(4, 12); m_pVertexBox->setSingleStep(2); m_pVertexBox->setValue(4);
    m_pVertexBox->setPrefix(tr("顶点 "));
    m_pVertexBox->setVisible(false);
    pBar->addWidget(m_pVertexBox);
    // 20260921 ZJH 画笔直径（用户 09-21「可以调整画笔大小，默认 30PX」）。
    // 上限给到 500：20 MP 图上想一笔刷掉一大片背景时，30 px 的笔要拖很久
    m_pBrushBox = new QSpinBox(m_pRegionBar);
    m_pBrushBox->setRange(1, 500); m_pBrushBox->setSingleStep(5); m_pBrushBox->setValue(30);
    m_pBrushBox->setPrefix(tr("画笔 "));
    m_pBrushBox->setSuffix(QStringLiteral(" px"));
    m_pBrushBox->setVisible(false);
    pBar->addWidget(m_pBrushBox);
    connect(m_pShapeBox, &QComboBox::currentIndexChanged, this, [this](int) {
        m_pVertexBox->setVisible(regionShape() == QStringLiteral("polygon"));
        m_pBrushBox->setVisible(regionShape() == QStringLiteral("freehand"));   // 20260921 ZJH 只有画笔用得上它
    });
    m_pBtnNewShape = new QPushButton(tr("新图形"), m_pRegionBar);
    m_pBtnAdd = new QPushButton(tr("加入"), m_pRegionBar);
    // 20260919 ZJH 用户 09-19 点名看创科：创科的屏蔽编辑有「恢复」笔、奥普特有「擦除屏蔽」。
    // 此前画错一笔只能「清空」重来——一个把盘上原有掩模也一并清掉的动作，代价大得离谱
    m_pBtnErase = new QPushButton(tr("擦除"), m_pRegionBar);
    m_pBtnErase->setToolTip(tr("先点「新图形」画一个，再点这里把它从区域里减掉"));
    m_pBtnUndo = new QPushButton(tr("撤销"), m_pRegionBar);
    m_pBtnRestore = new QPushButton(tr("还原"), m_pRegionBar);
    m_pBtnRestore->setToolTip(tr("丢掉这一轮画的全部笔，回到刚打开时的样子（盘上原有的那份留着）"));
    m_pBtnClear = new QPushButton(tr("清空"), m_pRegionBar);
    m_pBtnClear->setToolTip(tr("清成空白——连盘上原有的那份一起清掉"));
    setButtonTone(m_pBtnClear, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：清空（连盘上原有的一起清）不可轻点——红描边红字（悬停红底白字）
    m_pBtnFinish = new QPushButton(tr("完成"), m_pRegionBar);
    m_pBtnRegionCancel = new QPushButton(tr("取消"), m_pRegionBar);
    for (QPushButton* p : {m_pBtnNewShape, m_pBtnAdd, m_pBtnErase, m_pBtnUndo, m_pBtnRestore, m_pBtnClear, m_pBtnFinish, m_pBtnRegionCancel}) pBar->addWidget(p);
    connect(m_pBtnNewShape, &QPushButton::clicked, this, &PreviewStrip::regionNewShape);
    connect(m_pBtnAdd, &QPushButton::clicked, this, &PreviewStrip::regionAdd);
    connect(m_pBtnErase, &QPushButton::clicked, this, &PreviewStrip::regionErase);
    connect(m_pBtnUndo, &QPushButton::clicked, this, &PreviewStrip::regionUndo);
    connect(m_pBtnRestore, &QPushButton::clicked, this, &PreviewStrip::regionRestore);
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
    connect(m_pView, &HalconView::cursorReadout, m_pReadout, &QLabel::setText);   // 20260925 ZJH B1
    // 20260930 ZJH 方案 G：倍率变了（适配 / 滚轮 / − + / 改尺寸）→ 百分比跟着变。1/9 这种缩小档显示成 11%
    connect(m_pView, &HalconView::zoomChanged, this, [this](double dZoom) {
        m_pZoomLabel->setText(QStringLiteral("%1%").arg(qRound(dZoom * 100.0)));
    });
    // 20260925 ZJH B5：视图自己撤了替身（区域会话压层、开始 ROI 编辑……），开关摆回「底图」，否则开关写着「输出」、
    // 画面却已经是底图。只改按钮与标题，不发 imageViewChosen——这不是用户的选择，宿主的「想看哪张」不该被改掉
    connect(m_pView, &HalconView::displayOverrideCleared, this, [this] {
        m_pBtnViewBase->setChecked(true);
        refreshTitle();
    });

    // ---- 底部：检查项摘要 ----
    m_pSummary = new ElidedChip(this);
    // 20260907 ZJH 摘要文字来自检查项名/实测值/判定，源头是算子产出与方案配置，不完全可控，同 TopBar 三处
    // chip 的既有防御（TopBar.cpp 构造函数注释原文），防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML
    m_pSummary->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pSummary, 0);

    refreshTitle();
    m_pSummary->setChipText(QStringLiteral("—"));   // 20260907 ZJH 构造完、第一次 showRecord 之前：没有任何检查项可言，同「无检查项」分支同一个占位符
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
    // 20260926 ZJH P3 复查 R13：检查项整份留着，setNode 换节点时按新节点重筛（标题、过滤、摘要三者说的必须是同一个节点）
    m_vecLastItems = v.pDisplay ? v.pDisplay->items : QVector<abi::CheckItem>{};
    refreshSummary();
}

void PreviewStrip::refreshSummary() {
    // 20260928 ZJH ⑤b P3b：改走 checkItemSummary——逐个检测的同一项 N 条原先每条一段、同一句重复 N 遍；
    // 现在合成一段「宽度（6 个）最差 #3 12.9 NG」（R12）。不是逐个的项照旧「名 值 判定」
    const QString strSummary = checkItemSummary(m_vecLastItems, m_strNode);
    m_pSummary->setChipText(strSummary.isEmpty() ? QStringLiteral("—") : strSummary);   // 窄了省略，全文在悬停提示里
}

void PreviewStrip::setNode(const QString& strNode) {
    m_strNode = strNode;
    refreshTitle();
    m_pView->setNodeFilter(strNode);   // 过滤与标题说的是同一个节点；setNodeFilter 自己会重画
    refreshSummary();                  // 20260926 ZJH P3 复查 R13：摘要也按这个节点重筛，不挂着上一个节点的实测值
}

void PreviewStrip::setRoiButtonsVisible(bool bVisible) {
    // 20260930 ZJH 启用了框选条（调机态主界面）：确定 / 取消由框选条出——紧挨着用户刚点的那颗参数按钮，
    // 不必再把视线挪到标题行最右边。标题行那两颗在这种情况下始终藏着（两处同时出现只会让人问「点哪个」）
    if (m_bRoiBarEnabled) {
        m_pBtnAccept->setVisible(false);
        m_pBtnCancel->setVisible(false);
        if (bVisible) yieldTitleRow();   // 20261012 ZJH Q5 评审 B-11：先藏让位，再露完成 / 取消
        m_pBtnRoiAccept->setVisible(bVisible);
        m_pBtnRoiCancel->setVisible(bVisible);
        // 收尾（bVisible 假）时一并清掉「正在框谁」：宿主可能是被取消 / 换工位这些路径收掉的，不一定会再调 setRoiToolEditing
        if (!bVisible) setRoiToolEditing(QString());
        fitTitleRow();   // 20261012 ZJH Q5 评审 B-11：收尾按数值框还露不露摆回
        return;
    }
    m_pBtnAccept->setVisible(bVisible);
    m_pBtnCancel->setVisible(bVisible);
}

void PreviewStrip::setTouchState(bool bAvailable, bool bActive, const QString& strWhy, bool bTunable, const QString& strTouchTip) {
    const QSignalBlocker blk(m_pBtnTouch);   // 20261012 ZJH 摆状态不发信号
    m_pBtnTouch->setEnabled(bAvailable);
    m_pBtnTouch->setChecked(bAvailable && bActive);
    // 20261021 ZJH Q16b：能用时提示按工具写（宿主给了就用它），没给用 Q5 那句
    const QString strTip = !strTouchTip.isEmpty() ? strTouchTip
                                                  : tr("取样：鼠标停在边上看建议（浅蓝），单击写进这个工具；按住 Ctrl 单击再加一个同类工具；Esc 或再点一下退出");
    m_pBtnTouch->setToolTip(bAvailable ? strTip : strWhy);
    m_pBtnTune->setEnabled(bAvailable && bTunable);   // 20261021 ZJH 取舍 B-c：新几类能取样、没有一键调优
    m_pBtnTune->setToolTip(!bAvailable ? strWhy
                                       : (bTunable ? tr("一键调优：按当前框估阈值、边极性与最小分数（不动框）")
                                                   : tr("这个工具没有一键调优（只给卡尺、找圆、拟合直线）：用「取样」单击定参")));
}

bool PreviewStrip::touchButtonEnabled() const { return m_pBtnTouch->isEnabled(); }
bool PreviewStrip::touchButtonChecked() const { return m_pBtnTouch->isChecked(); }
bool PreviewStrip::tuneButtonEnabled() const { return m_pBtnTune->isEnabled(); }
QString PreviewStrip::touchButtonTip() const { return m_pBtnTouch->toolTip(); }
void PreviewStrip::clickTouchButton() { m_pBtnTouch->click(); }
void PreviewStrip::clickTuneButton() { m_pBtnTune->click(); }

void PreviewStrip::setEditToolsHidden(bool bHidden) {
    m_bEditToolsHidden = bHidden;          // 20261021 ZJH 记下：fitTitleRow 摆回取样 / 调优时认它
    m_pBtnRoi->setVisible(!bHidden);       // 20261021 ZJH ROI（含 ▾）
    m_pBtnTouch->setVisible(!bHidden);     // 20261021 ZJH 取样
    m_pBtnTune->setVisible(!bHidden);      // 20261021 ZJH 调优
    invalidateTitleRow();                  // 20261021 ZJH 标题行宽度当场重算
}

bool PreviewStrip::editToolsShown() const { return !m_pBtnRoi->isHidden() && !m_pBtnTouch->isHidden() && !m_pBtnTune->isHidden(); }

void PreviewStrip::setRoiBarEnabled(bool bEnabled) {
    m_bRoiBarEnabled = bEnabled;   // 记下：此后确定 / 取消由框选工具出（见 setRoiButtonsVisible）
    m_pRoiTools->setVisible(bEnabled);
}

namespace {
// 20261012 ZJH Q5 评审 B-11：按钮按字宽给最小宽度（Fusion 下按钮最小 80 px：标题行一排按钮会把检测工位调机态的中央撑过 1600；
// 布局有空间时照旧按 sizeHint 摆，挤的时候才收到这么窄）
void compactButton(QAbstractButton* pBtn) {
    const int nIcon = pBtn->icon().isNull() ? 0 : pBtn->iconSize().width() + 4;   // 20261028 ZJH P3-b：带图标的（缩放两颗只有图标）再让出图标宽 + 间距
    pBtn->setMinimumWidth(pBtn->fontMetrics().horizontalAdvance(pBtn->text()) + 20 + nIcon);   // 20261012 ZJH 字宽 + 两侧留白
}
// 20260930 ZJH 形状 → 符号与名字。符号都是 CJK 字体里常备的几何符号，缺字时也只是少个符号，名字照样在
// 20261028 ZJH P3-b 视觉体系：符号字换成 Lucide 图标（字形随字体走样、150% 屏发糊、切主题不变色）。圆 / 椭圆同一个虚线圆，名字在旁边分得开
const char* roiShapeIcon(const QString& strShape) {
    if (strShape == QStringLiteral("rect2"))   return icons::kDiamond;       // 20261028 ZJH 旋转矩形（原 ◇）
    if (strShape == QStringLiteral("circle"))  return icons::kRoiCircle;     // 20261028 ZJH 圆（原 ○）
    if (strShape == QStringLiteral("ellipse")) return icons::kRoiCircle;     // 20261028 ZJH 椭圆（原 ◯）
    if (strShape == QStringLiteral("annulus")) return icons::kCircleDot;     // 20261028 ZJH 圆环（原 ◎）
    if (strShape == QStringLiteral("polygon")) return icons::kRoiPolygon;    // 20261028 ZJH 多边形（原 △）
    return icons::kRoiRect;                                                  // 20261028 ZJH rect1（与图像轴平行的矩形）与未知形状（原 □）
}
QString roiShapeName(const QString& strShape) {
    if (strShape == QStringLiteral("rect2"))   return QCoreApplication::translate("quartz::ui::PreviewStrip", "旋转矩形");
    if (strShape == QStringLiteral("circle"))  return QCoreApplication::translate("quartz::ui::PreviewStrip", "圆");
    if (strShape == QStringLiteral("ellipse")) return QCoreApplication::translate("quartz::ui::PreviewStrip", "椭圆");
    if (strShape == QStringLiteral("annulus")) return QCoreApplication::translate("quartz::ui::PreviewStrip", "圆环");
    if (strShape == QStringLiteral("polygon")) return QCoreApplication::translate("quartz::ui::PreviewStrip", "多边形");
    return QCoreApplication::translate("quartz::ui::PreviewStrip", "矩形");
}
}   // namespace

QStringList PreviewStrip::roiToolKeys() const {
    QStringList lst;   // 20261011 ZJH Q2c-T10 用例口：按菜单顺序
    for (const RoiTool& tool : m_vecRoiTools) lst << tool.strKey;
    return lst;
}

void PreviewStrip::setRoiTools(const QVector<RoiTool>& vecTools) {
    m_vecRoiTools = vecTools;
    // ▾ 那张表整张重建：一个节点能框的区域就两三个，重建的代价可以忽略
    m_pRoiMenu->clear();
    m_strRoiDefaultKey.clear();
    for (const RoiTool& tool : vecTools) {
        // 表上一行：「□ 搜索区域（矩形）」；同组换形状的那几行写「换成…」，一看就知道选它会切形状
        // 20261028 ZJH P3-b：形状符号挪到菜单项图标，字里只剩「区域名（形状）」
        const QString strText = tool.bActive
            ? tr("%1（%2）").arg(tool.strLabel, roiShapeName(tool.strShape))
            : tr("%1（换成%2）").arg(tool.strLabel, roiShapeName(tool.strShape));
        QAction* pAct = m_pRoiMenu->addAction(themedIcon(QString::fromLatin1(roiShapeIcon(tool.strShape))), strText);   // 20261028 ZJH 形状图标 + 字
        const QString strKey = tool.strKey;
        connect(pAct, &QAction::triggered, this, [this, strKey] { emit roiToolClicked(strKey); });
        if (m_strRoiDefaultKey.isEmpty() && tool.bActive) m_strRoiDefaultKey = tool.strKey;   // 主体画的是在用的第一个
    }
    // 正在框的那个参数不在新的一组里（换了节点）：「正在框」作废——宿主那边此时也已经把编辑收掉了
    bool bStillThere = false;
    for (const RoiTool& tool : vecTools) bStillThere = bStillThere || tool.strKey == m_strRoiEditingKey;
    if (!bStillThere) m_strRoiEditingKey.clear();
    refreshRoiButton();
}

void PreviewStrip::setRoiToolEditing(const QString& strKey) {
    m_strRoiEditingKey = strKey;
    refreshRoiButton();
}

void PreviewStrip::setRoiToolsLocked(bool bLocked, const QString& strWhy) {
    m_bRoiToolsLocked = bLocked;                          // 记下：refreshRoiButton 按它决定可用与提示
    m_strRoiLockWhy = bLocked ? strWhy : QString();       // 解锁时清掉原因，免得下次锁住前挂着旧话
    refreshRoiButton();                                   // 当场刷新按钮
}

void PreviewStrip::refreshRoiButton() {
    // 按钮上的字：正在框的那个（或缺省那个）的形状符号 + 「ROI」，同猫头鹰那颗按钮只是一个形状图标
    QString strKey = m_strRoiEditingKey.isEmpty() ? m_strRoiDefaultKey : m_strRoiEditingKey;
    QString strShape;
    QString strLabel;
    for (const RoiTool& tool : m_vecRoiTools) {
        if (tool.strKey == strKey) { strShape = tool.strShape; strLabel = tool.strLabel; break; }
    }
    m_pBtnRoi->setText(QStringLiteral("ROI"));                                             // 20261028 ZJH P3-b：字只剩「ROI」；i18n: skip（通用缩写）
    m_pBtnRoi->setIcon(themedIcon(QString::fromLatin1(roiShapeIcon(strShape))));          // 20261028 ZJH P3-b：形状图标（原字前的形状符号；按下时自动取白）
    const bool bHasTools = !m_vecRoiTools.isEmpty();   // 这个节点有没有可框的区域
    m_pBtnRoi->setEnabled(bHasTools && !m_bRoiToolsLocked);   // 20260930 ZJH 宿主锁住时（掩模会话中）也灰
    m_pBtnRoi->setChecked(!m_strRoiEditingKey.isEmpty());   // 画框 / 调手柄的时候按下去
    m_pBtnRoi->setToolTip(m_bRoiToolsLocked ? m_strRoiLockWhy   // 20260930 ZJH 锁住时说为什么灰
                          : !bHasTools ? tr("这个节点没有要框的区域")
                          : m_strRoiEditingKey.isEmpty()
                              ? tr("在图上拖出「%1」的框（%2）；点 ▾ 选别的区域或形状").arg(strLabel, roiShapeName(strShape))
                              : tr("正在框「%1」：拖边角改大小、拖中间挪位置，松手就生效").arg(strLabel));
}

void PreviewStrip::setRoiFields(const QString& strShape, const QVariantMap& roi) {
    const QVector<RoiField> vecFields = roiFields(strShape, roi);
    if (vecFields.isEmpty()) {   // 多边形等：没有「几个数」可给人改
        clearRoiFields();
        return;
    }
    if (strShape != m_strRoiNumShape || m_vecRoiNumSpins.size() != vecFields.size()) {
        // 形状变了：整排框重建（形状不变时只刷数，框不重建——用户正点着的那个框不能被换掉）
        for (QLabel* pLbl : m_vecRoiNumLabels) pLbl->deleteLater();
        for (QDoubleSpinBox* pSpin : m_vecRoiNumSpins) pSpin->deleteLater();
        m_vecRoiNumLabels.clear();
        m_vecRoiNumSpins.clear();
        auto* pNumsLayout = static_cast<QHBoxLayout*>(m_pRoiNums->layout());
        for (const RoiField& field : vecFields) {
            auto* pLbl = new QLabel(field.strLabel, m_pRoiNums);
            auto* pSpin = new QDoubleSpinBox(m_pRoiNums);
            pSpin->setRange(-1.0e6, 1.0e6);        // 坐标可以出图（框的一部分在图外），不钳在图内
            pSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);   // 标题行挤，不要上下箭头
            pSpin->setKeyboardTracking(false);     // 敲完（回车 / 离开）才算数，不是每敲一位就挪一次框
            pSpin->setFixedWidth(pSpin->fontMetrics().horizontalAdvance(QStringLiteral("-99999.9")) + 12);
            // 改完一个数：按同一形状把几个数换回 ROI，换得出（宽高 / 半径为正……）才发出去
            connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this] {
                QVector<double> vecValues;
                for (QDoubleSpinBox* p : m_vecRoiNumSpins) vecValues.push_back(p->value());
                const QVariantMap roiNew = roiFromFields(m_strRoiNumShape, vecValues);
                if (!roiNew.isEmpty()) emit roiFieldsEdited(roiNew);
            });
            pNumsLayout->addWidget(pLbl);
            pNumsLayout->addWidget(pSpin);
            m_vecRoiNumLabels.push_back(pLbl);
            m_vecRoiNumSpins.push_back(pSpin);
        }
        m_strRoiNumShape = strShape;
    }
    for (int i = 0; i < vecFields.size(); ++i) {
        QDoubleSpinBox* pSpin = m_vecRoiNumSpins[i];
        if (pSpin->hasFocus()) continue;   // 用户正在敲这一个：不拿手柄那边的值盖掉他敲到一半的数
        const QSignalBlocker blocker(pSpin);   // 程序化刷数不发 editingFinished
        pSpin->setDecimals(vecFields[i].nDecimals);
        pSpin->setValue(vecFields[i].dValue);
    }
    yieldTitleRow();   // 20261012 ZJH Q5 评审 B-11：先藏让位，再露数值框
    m_pReadout->setVisible(false);   // 标题行挤：框的时候数值框顶替像素读数那一格
    m_pRoiNums->setVisible(true);
}

void PreviewStrip::clearRoiFields() {
    m_pRoiNums->setVisible(false);
    m_pReadout->setVisible(true);   // 像素读数回来
    fitTitleRow();                  // 20261012 ZJH Q5 评审 B-11：不挤了（完成 / 取消也收了的话）就摆回切换器与取样 / 调优
}

void PreviewStrip::fitTitleRow() {
    // 20261012 ZJH 框选中（数值框或完成 / 取消露着）：挤——三样都让位
    const bool bCrowded = m_pRoiNums->isVisibleTo(this) || m_pBtnRoiAccept->isVisibleTo(this);
    if (bCrowded) {
        yieldTitleRow();
    } else {
        m_pBtnTouch->setVisible(!m_bEditToolsHidden);   // 20261012 ZJH 取样 / 调优回来（可不可用由宿主 setTouchState 定）；20261021 ZJH Q17：装配节点工作区藏着
        m_pBtnTune->setVisible(!m_bEditToolsHidden);
        m_pViewBar->setVisible(m_bViewBarWanted);  // 20261012 ZJH 有可切的图才露
    }
    refreshTitle();   // 20261012 ZJH 标题后缀按切换器露不露写
    invalidateTitleRow();   // 20261012 ZJH 内层两组的尺寸缓存当场作废
}

void PreviewStrip::yieldTitleRow() {
    m_pViewBar->setVisible(false);   // 20261012 ZJH 框选期间本来灰着、画面固定底图
    m_pBtnTouch->setVisible(false);  // 20261012 ZJH 框选期间用不了（与取样互斥）
    m_pBtnTune->setVisible(false);
    invalidateTitleRow();
}

void PreviewStrip::invalidateTitleRow() {
    // 20261012 ZJH 内层两组（框选工具、切换器）里的部件露 / 藏只作废内层自己的布局，外层标题行手里那份「这一组要多宽」的缓存要等内层
    // 处理完自己的布局请求才更新——外层先算就会拿「框选时的宽内层 + 刚露的切换器」撑一下窗口（实测框选收尾把 1600 的主窗口撑到 1670、不缩回）。
    // 当场 updateGeometry：外层缓存作废，下一次算就是此刻的真实宽度
    m_pRoiTools->updateGeometry();
    m_pViewBar->updateGeometry();
}

void PreviewStrip::compactTitleButtons() {
    for (QAbstractButton* pBtn : std::initializer_list<QAbstractButton*>{m_pBtnViewBase, m_pBtnViewInput, m_pBtnViewOutput, m_pBtnZoomOut, m_pBtnZoomIn,
                                                                         m_pBtnRoiFit, m_pBtnRoiAccept, m_pBtnRoiCancel}) {
        compactButton(pBtn);   // 20261012 ZJH 按字宽给最小宽度
    }
}

void PreviewStrip::setFrozen(bool bFrozen) {
    m_pView->setFrozen(bFrozen);   // 20260916 ZJH 按钮已删，只剩视图这一份冻结态
}

bool PreviewStrip::frozen() const {
    return m_pView->frozen();
}

void PreviewStrip::refreshTitle() {
    QString strTitle = m_strNode.isEmpty() ? tr("预览") : tr("预览 · %1").arg(m_strNode);
    // 20260925 ZJH B5：看的不是底图时，标题写明是哪张——截图、口头描述时「我看的是哪张」不能靠记忆
    if (m_pViewBar && m_pViewBar->isVisibleTo(this)) {
        const ImageView view = currentImageView();
        if (view == ImageView::Input && !m_strInputName.isEmpty())
            strTitle += tr(" · 输入：%1").arg(m_strInputName);
        else if (view == ImageView::Output && m_pOutputBox->count() > 0)
            strTitle += tr(" · 输出：%1（不画叠加）").arg(m_pOutputBox->currentText());
    }
    m_pTitle->setChipText(strTitle);   // 20260930 ZJH 走 ElidedChip：放不下就省略，全文进悬停提示
}

// 20260925 ZJH B5：只摆选项。选中项保持原样——宿主紧接着 setImageView 定（它知道用户想看哪张、这一轮有没有）
void PreviewStrip::setImageViews(const QString& strInputName, const QStringList& lstOutputs) {
    m_strInputName = strInputName;
    m_pBtnViewInput->setVisible(!strInputName.isEmpty());
    m_pBtnViewOutput->setVisible(!lstOutputs.isEmpty());
    {
        const QSignalBlocker blocker(m_pOutputBox);   // 重填下拉不算用户挑选
        const QString strPrev = m_pOutputBox->currentText();
        m_pOutputBox->clear();
        m_pOutputBox->addItems(lstOutputs);
        const int nPrev = m_pOutputBox->findText(strPrev);   // 同一个节点再跑一轮：还停在刚才那张
        if (nPrev >= 0) m_pOutputBox->setCurrentIndex(nPrev);
    }
    m_pOutputBox->setVisible(lstOutputs.size() > 1);
    // 只有「底图」一颗可点的时候没有东西可切，整组收起，不占标题行
    // 20261012 ZJH Q5 评审 B-11：框选期间先记着不露（fitTitleRow 按挤不挤摆；里面刷标题）
    m_bViewBarWanted = !strInputName.isEmpty() || !lstOutputs.isEmpty();
    fitTitleRow();
}

void PreviewStrip::setImageView(ImageView view, int nOutput) {
    // 选中的那颗若此刻不可见（这一轮没有那张图），落回「底图」——按钮组里不能选着一个看不见的按钮
    if (view == ImageView::Input && !m_pBtnViewInput->isVisibleTo(this)) view = ImageView::Base;
    if (view == ImageView::Output && !m_pBtnViewOutput->isVisibleTo(this)) view = ImageView::Base;
    QPushButton* pBtn = view == ImageView::Input ? m_pBtnViewInput : view == ImageView::Output ? m_pBtnViewOutput : m_pBtnViewBase;
    pBtn->setChecked(true);   // 程序化 setChecked 不触发 buttonClicked，也就不发 imageViewChosen
    if (nOutput >= 0 && nOutput < m_pOutputBox->count()) {
        const QSignalBlocker blocker(m_pOutputBox);
        m_pOutputBox->setCurrentIndex(nOutput);
    }
    m_pOutputBox->setEnabled(view == ImageView::Output && m_pViewBar->isEnabled());
    refreshTitle();
}

void PreviewStrip::setImageViewsEnabled(bool bEnabled) {
    m_pViewBar->setEnabled(bEnabled);
    m_pOutputBox->setEnabled(bEnabled && currentImageView() == ImageView::Output);
}

PreviewStrip::ImageView PreviewStrip::currentImageView() const {
    if (m_pBtnViewInput->isChecked()) return ImageView::Input;
    if (m_pBtnViewOutput->isChecked()) return ImageView::Output;
    return ImageView::Base;
}

void PreviewStrip::emitImageViewChosen() {
    refreshTitle();
    emit imageViewChosen(currentImageView(), m_pOutputBox->currentIndex());
}

// 20260907 ZJH SM Task 7：三态切换。Hidden 整条隐藏；Edit 全部控件现身；Inspect 只留标题+信息+一个「关闭」——
// 检视模式不许改形状/顶点数，也不许再画/加入/撤销/清空/完成，故这些控件与 Edit 共享同一批但按 bEdit 收放
void PreviewStrip::setRegionBarMode(RegionBarMode mode, const QString& strTitle) {
    const bool bEdit = mode == RegionBarMode::Edit;
    m_pRegionBar->setVisible(mode != RegionBarMode::Hidden);
    m_pRegionTitle->setText(strTitle);
    for (QWidget* p : std::initializer_list<QWidget*>{m_pShapeBox, m_pBtnNewShape, m_pBtnAdd, m_pBtnErase, m_pBtnUndo, m_pBtnRestore, m_pBtnClear, m_pBtnFinish}) p->setVisible(bEdit);
    m_pVertexBox->setVisible(bEdit && regionShape() == QStringLiteral("polygon"));
    m_pBrushBox->setVisible(bEdit && regionShape() == QStringLiteral("freehand"));
    m_pBtnRegionCancel->setText(bEdit ? tr("取消") : tr("关闭"));
    if (mode == RegionBarMode::Hidden) m_pRegionInfo->clear();
}

void PreviewStrip::setRegionInfo(const QString& strText) { m_pRegionInfo->setText(strText); }

QString PreviewStrip::regionShape() const { return m_pShapeBox->currentData().toString(); }

int PreviewStrip::regionVertexCount() const { return m_pVertexBox->value(); }
int PreviewStrip::regionBrushSize() const { return m_pBrushBox->value(); }   // 20260921 ZJH 自由路径的画笔直径（px）

}
