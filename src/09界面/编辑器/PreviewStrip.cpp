#include "PreviewStrip.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气

#include "CheckItemRows.h"
#include "ElidedChip.h"   // 20260925 ZJH 摘要行会让路（见头文件 m_pSummary 的注释）
#include "HalconView.h"
#include "IconNames.h"   // 20261028 ZJH P3-b：缩放按钮与区域形状的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon
#include "ProfileChart.h"   // 20261102 ZJH 钉图 P4b：大图下面的幅值曲线
#include "CaliperWaveChart.h"   // 20261103 ZJH 卡尺波形图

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

// 20261031 ZJH 构造：标题行（标题、切换器、读数、框选工具、确定取消）、区域编辑条、图像视图、摘要行自上而下
PreviewStrip::PreviewStrip(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 竖排布局，本部件自己当容器
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 4, 4)
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)

    // ---- 顶部一行：标题 + 弹簧 + 确定/取消（缺省隐藏）+ 冻结 ----
    auto* pTopLayout = new QHBoxLayout();
    pTopLayout->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 标题行贴边，外围留白由外层给

    // 20260930 ZJH 改用会让路的 ElidedChip（用户 09-30「运行图像 UI 界面会变化」）：标题每轮都变（「预览 · 节点 · 输出：xxx（不画叠加）」），
    // 普通 QLabel 的最小宽度就是整句话宽，调机态里它会把中央列撑宽、左右两栏变窄；而中央列一变宽窄，图就跟着重算视野
    m_pTitle = new ElidedChip(this);
    // 20260907 ZJH 终审 m5：标题文字里带工位名与节点名，两者都来自方案配置、不完全可控，理由与下面 m_pSummary
    // 那句摘要标签的既有防御逐字相同——防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML 标签，
    // 轻则名字被吞掉一段，重则把配方里的一串文本当富文本渲染
    m_pTitle->setTextFormat(Qt::PlainText);
    pTopLayout->addWidget(m_pTitle, 0, Qt::AlignVCenter);  // 20261031 ZJH 标题放在标题行最左

    // 20260925 ZJH B5（Ruling B5）：「底图 | 输入 | 输出」。三颗短按钮而不是按输出图名字生成的页签——
    // 光度立体有 4 张输出、名字又长，页签会把预览条的最小宽度撑大、把窗口挤出屏幕；多张输出时旁边出一个下拉。
    // 不绑空格键：流程画布已经用按住空格平移，设置窗口里空格又会点下有焦点的按钮
    m_pViewBar = new QWidget(this);
    auto* pViewLayout = new QHBoxLayout(m_pViewBar);                // 20261031 ZJH 切换器三颗按钮横排
    pViewLayout->setContentsMargins(uiTokens().nSpace2, 0, 0, 0);   // 与标题隔开一点（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 0, 0, 0)）
    pViewLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    m_pBtnViewBase = new QPushButton(tr("底图"), m_pViewBar);         // 20261031 ZJH 「底图」按钮
    m_pBtnViewBase->setToolTip(tr("工作图——训练、画 ROI 用的就是这张。带本节点的叠加"));  // 20261031 ZJH 悬停说明底图是什么
    m_pBtnViewInput = new QPushButton(tr("输入"), m_pViewBar);         // 20261031 ZJH 「输入」按钮
    // 20261031 ZJH 悬停说明输入图是哪张、叠加画在哪
    m_pBtnViewInput->setToolTip(tr("本节点真正读的那张图（参数 imageFrom 指的，比如上游预处理的输出）。"
                                               "带本节点的叠加——算子的叠加坐标就在这张图上"));
    m_pBtnViewOutput = new QPushButton(tr("输出"), m_pViewBar);        // 20261031 ZJH 「输出」按钮
    // 20261031 ZJH 悬停说明输出图为什么不画叠加
    m_pBtnViewOutput->setToolTip(tr("本节点这一轮写出的图。不画叠加：叠加的坐标在输入图上，"
                                                "镜像、旋转、摆正之后图幅可能不变、坐标却变了，画上去会偏"));
    m_pViewGroup = new QButtonGroup(this);  // 20261031 ZJH 三颗按钮的互斥组
    m_pViewGroup->setExclusive(true);       // 20261031 ZJH 同一时刻只按下一颗
    // 20261031 ZJH 三颗按钮逐个设成可勾选、不抢焦点，收进组并排进行
    for (QPushButton* pBtn : {m_pBtnViewBase, m_pBtnViewInput, m_pBtnViewOutput}) {
        pBtn->setCheckable(true);            // 20261031 ZJH 可勾选，按下表示正在看这张
        pBtn->setFocusPolicy(Qt::NoFocus);   // 不抢焦点：属性面板里正在敲的数字不能因为点了一下切图就被提交/打断
        m_pViewGroup->addButton(pBtn);       // 20261031 ZJH 收进互斥组
        pViewLayout->addWidget(pBtn);        // 20261031 ZJH 排进切换器
    }
    m_pBtnViewBase->setChecked(true);        // 20261031 ZJH 缺省看底图
    m_pOutputBox = new QComboBox(m_pViewBar);    // 20261031 ZJH 输出图多于一张时选看哪张的下拉
    m_pOutputBox->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);  // 20261031 ZJH 宽度按设定的最小字符数加图标算，不随名字撑宽
    m_pOutputBox->setMinimumContentsLength(5);   // 名字再长也不撑宽标题行（下拉展开时照样看得全）
    m_pOutputBox->setFocusPolicy(Qt::NoFocus);   // 20261031 ZJH 不抢焦点
    m_pOutputBox->setToolTip(tr("这个节点写出了不止一张图，选看哪一张"));  // 20261031 ZJH 悬停说明这个下拉做什么
    m_pOutputBox->setVisible(false);                     // 20261031 ZJH 缺省藏起，多于一张输出图才露
    pViewLayout->addWidget(m_pOutputBox);                // 20261031 ZJH 下拉排在三颗按钮右边
    m_pViewBar->setVisible(false);   // 缺省隐藏：宿主调 setImageViews 且真有可切的图才出现
    pTopLayout->addWidget(m_pViewBar, 0, Qt::AlignVCenter);  // 20261031 ZJH 切换器排在标题后面
    // buttonClicked 只由用户点击触发，程序化 setChecked 不会走到这里（同 TopBar 两段开关的既有做法）
    connect(m_pViewGroup, &QButtonGroup::buttonClicked, this, [this](QAbstractButton* pBtn) {
        // 点「输出」时下拉才有意义；点别的，下拉留着上次的选择（再点回「输出」还是那张）
        m_pOutputBox->setEnabled(pBtn == m_pBtnViewOutput);
        emitImageViewChosen();  // 20261031 ZJH 按当前按钮与下拉发出选择并刷新标题
    });
    // 20261031 ZJH 用户在输出下拉里挑了一张
    connect(m_pOutputBox, &QComboBox::activated, this, [this](int) {
        // 在下拉里挑了一张：顺手切到「输出」——挑输出图的意思就是要看它
        m_pBtnViewOutput->setChecked(true);
        emitImageViewChosen();  // 20261031 ZJH 按当前按钮与下拉发出选择并刷新标题
    });

    pTopLayout->addStretch(1);  // 20261031 ZJH 弹簧：把读数与右侧按钮推到最右
    // 20260925 ZJH B1（阿丘 txck.png）：鼠标所在像素的读数，常驻在标题行右侧——这一行本来就空着一大截。
    // 最小宽度按灰度图的常见长度定，数字位数变化时标签不来回伸缩、标题也不跟着跳；彩色图更长时再往左让
    m_pReadout = new QLabel(this);
    m_pReadout->setTextFormat(Qt::PlainText);  // 20261031 ZJH 按纯文本显示
    m_pReadout->setAlignment(Qt::AlignRight | Qt::AlignVCenter);  // 20261031 ZJH 右对齐，贴着右侧按钮
    // 20261031 ZJH 最小宽度按一句典型读数的字宽定
    m_pReadout->setMinimumWidth(m_pReadout->fontMetrics().horizontalAdvance(tr("底图 5472×3648 · x 5471 y 3647 · 灰度 255")));
    // 20261031 ZJH 悬停说明读数读的是哪张图
    m_pReadout->setToolTip(tr("鼠标所在像素。读的是画面上这张底图——节点设置窗口里它是源图，"
                                          "不一定是这个节点实际读的那张（例如经过预处理之后的）"));
    pTopLayout->addWidget(m_pReadout, 0, Qt::AlignVCenter);  // 20261031 ZJH 读数排进标题行

    m_pBtnAccept = new QPushButton(tr("确定"), this);          // 20261031 ZJH 标题行「确定」
    m_pBtnAccept->setVisible(false);   // 20260907 ZJH 简报：确定/取消缺省隐藏，ROI 编辑期由 FlowEditController 调 setRoiButtonsVisible(true) 才现身
    connect(m_pBtnAccept, &QPushButton::clicked, this, &PreviewStrip::roiAccept);  // 20261031 ZJH 点了直接转发，收尾由宿主做
    pTopLayout->addWidget(m_pBtnAccept, 0, Qt::AlignVCenter);                      // 20261031 ZJH 排进标题行

    m_pBtnCancel = new QPushButton(tr("取消"), this);  // 20261031 ZJH 标题行「取消」
    m_pBtnCancel->setVisible(false);                 // 20261031 ZJH 缺省藏起，ROI 编辑期才露
    connect(m_pBtnCancel, &QPushButton::clicked, this, &PreviewStrip::roiCancel);  // 20261031 ZJH 点了直接转发，收尾由宿主做
    pTopLayout->addWidget(m_pBtnCancel, 0, Qt::AlignVCenter);                      // 20261031 ZJH 排进标题行

    // 20260916 ZJH 「冻结」按钮已删（用户指令）：预览条不再提供手动冻结；ROI 编辑期的自动冻结与本地试跑结果态走 setFrozen

    pLayout->addLayout(pTopLayout);

    // ---- 20260930 ZJH 框选工具：并在标题行里（方案 G：照猫头鹰的图像窗「− 100% + 适应 ｜ ROI ▾」）----
    // 缺省隐藏：只有调机态主界面那份预览条（FlowEditController）调 setRoiBarEnabled(true) 才出来并常驻；
    // 模板设置窗口那份从不启用，标题行与行为一个字都不变。插在标题行「确定 / 取消」之前（那两颗在启用后始终藏着）
    m_pRoiTools = new QWidget(this);
    auto* pToolsLayout = new QHBoxLayout(m_pRoiTools);               // 20261031 ZJH 框选工具的各部件横排
    pToolsLayout->setContentsMargins(uiTokens().nSpace2, 0, 0, 0);   // 与左边的读数 / 数值框隔开一点（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 0, 0, 0)）
    pToolsLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    // 数值框：框的时候顶替像素读数那一格（setRoiFields 按形状建框，clearRoiFields 收起）
    m_pRoiNums = new QWidget(m_pRoiTools);
    auto* pNumsLayout = new QHBoxLayout(m_pRoiNums);                // 20261031 ZJH 数值框横排
    pNumsLayout->setContentsMargins(0, 0, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(0, 0, 8, 0)
    pNumsLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)
    m_pRoiNums->setVisible(false);                 // 20261031 ZJH 缺省藏起，框的时候才露
    pToolsLayout->addWidget(m_pRoiNums, 0, Qt::AlignVCenter);                      // 20261031 ZJH 数值框排在框选工具最左
    // 缩放：− / 百分比 / + / 适应。按钮都不抢焦点——属性面板里正在敲的数字不能被它们打断
    m_pBtnZoomOut = new QPushButton(m_pRoiTools);                                  // 20261028 ZJH P3-b：只有图标（原 − 字）
    m_pBtnZoomOut->setIcon(themedIcon(QString::fromLatin1(icons::kZoomOut)));     // 20261028 ZJH P3-b：缩小图标
    m_pBtnZoomOut->setIconSize(QSize(16, 16));                                     // 20261028 ZJH 16 逻辑像素
    m_pBtnZoomOut->setToolTip(tr("缩小一档（同滚轮）"));  // 20261031 ZJH 悬停说明
    m_pBtnZoomOut->setAccessibleName(m_pBtnZoomOut->toolTip());                    // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    m_pBtnZoomIn = new QPushButton(m_pRoiTools);                                   // 20261028 ZJH P3-b：只有图标（原 + 字）
    m_pBtnZoomIn->setIcon(themedIcon(QString::fromLatin1(icons::kZoomIn)));       // 20261028 ZJH P3-b：放大图标
    m_pBtnZoomIn->setIconSize(QSize(16, 16));                                      // 20261028 ZJH 16 逻辑像素
    m_pBtnZoomIn->setToolTip(tr("放大一档（同滚轮）"));  // 20261031 ZJH 悬停说明
    m_pBtnZoomIn->setAccessibleName(m_pBtnZoomIn->toolTip());                      // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    m_pZoomLabel = new QLabel(QStringLiteral("—"), m_pRoiTools);                   // 20261031 ZJH 倍率百分比，视图报来之前写破折号
    m_pZoomLabel->setAlignment(Qt::AlignCenter);  // 20261031 ZJH 居中
    m_pZoomLabel->setMinimumWidth(m_pZoomLabel->fontMetrics().horizontalAdvance(QStringLiteral("3200%")) + 8);   // 最长的百分比也放得下，数字变长不挤动别人
    m_pBtnRoiFit = new QPushButton(tr("适应"), m_pRoiTools);  // 20261031 ZJH 「适应」按钮
    m_pBtnRoiFit->setToolTip(tr("整幅图放回视野正中（同双击图像）"));       // 20261031 ZJH 悬停说明
    for (QPushButton* pBtn : {m_pBtnZoomOut, m_pBtnZoomIn, m_pBtnRoiFit}) pBtn->setFocusPolicy(Qt::NoFocus);     // 20261031 ZJH 三颗缩放按钮都不抢焦点
    // m_pView 还没建，按下时才取——lambda 里读成员，不在这里捕获一个空指针
    connect(m_pBtnZoomOut, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->zoomStep(false); });
    connect(m_pBtnZoomIn, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->zoomStep(true); });        // 20261031 ZJH 放大一档，视图还没建时不响应
    connect(m_pBtnRoiFit, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->fitToWindow(); });         // 20261031 ZJH 整幅图放回视野正中
    pToolsLayout->addWidget(m_pBtnZoomOut, 0, Qt::AlignVCenter);  // 20261031 ZJH 缩小键
    pToolsLayout->addWidget(m_pZoomLabel, 0, Qt::AlignVCenter);   // 20261031 ZJH 倍率
    pToolsLayout->addWidget(m_pBtnZoomIn, 0, Qt::AlignVCenter);   // 20261031 ZJH 放大键
    pToolsLayout->addWidget(m_pBtnRoiFit, 0, Qt::AlignVCenter);   // 20261031 ZJH 适应
    // ROI 按钮：主体 = 画缺省那个区域；▾ = 列出这个节点能框的区域与形状（猫头鹰那颗带下拉的 ROI 按钮）
    m_pBtnRoi = new QToolButton(m_pRoiTools);
    m_pBtnRoi->setPopupMode(QToolButton::MenuButtonPopup);         // 20261031 ZJH 主体与右侧小箭头分开点：主体画缺省区域，箭头弹表
    m_pBtnRoi->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);   // 20261028 ZJH P3-b：形状图标 + 「ROI」（原来只有字，形状是字前的符号）
    m_pBtnRoi->setIconSize(QSize(16, 16));                          // 20261028 ZJH 16 逻辑像素
    m_pBtnRoi->setCheckable(true);                 // 画框 / 调手柄的时候按下去
    m_pBtnRoi->setFocusPolicy(Qt::NoFocus);        // 20261031 ZJH 不抢焦点
    m_pRoiMenu = new QMenu(m_pBtnRoi);             // 20261031 ZJH 箭头弹出的那张表
    m_pBtnRoi->setMenu(m_pRoiMenu);                // 20261031 ZJH 挂到按钮上
    // 20261031 ZJH 点了按钮主体
    connect(m_pBtnRoi, &QToolButton::clicked, this, [this] {
        // 用户点了主体：画缺省那个。可勾选按钮被点时 Qt 已经先翻了勾——宿主真进了画框会再按住它，没进就按原状摆回去
        if (!m_strRoiDefaultKey.isEmpty()) emit roiToolClicked(m_strRoiDefaultKey);
        refreshRoiButton();  // 20261031 ZJH 按钮勾选状态按事实摆回
    });
    pToolsLayout->addSpacing(6);  // 20261031 ZJH 与缩放那组隔开 6 像素
    pToolsLayout->addWidget(m_pBtnRoi, 0, Qt::AlignVCenter);  // 20261031 ZJH ROI 按钮排在缩放组后面
    // 20261012 ZJH Q5 easyTouch：「取样」开关（按下 = 鼠标停在边上看建议、单击写进工具）与「调优」（按当前框估阈值 / 极性 / 最小分数）。
    // 缺省灰着，宿主按选中节点 setTouchState
    m_pBtnTouch = new QToolButton(m_pRoiTools);
    m_pBtnTouch->setText(tr("取样"));  // 20261031 ZJH 按钮字
    m_pBtnTouch->setCheckable(true);  // 20261031 ZJH 可勾选，按下表示取样开着
    m_pBtnTouch->setFocusPolicy(Qt::NoFocus);  // 20261031 ZJH 不抢焦点
    m_pBtnTouch->setEnabled(false);            // 20261031 ZJH 缺省灰着，宿主按选中节点定
    connect(m_pBtnTouch, &QToolButton::clicked, this, [this](bool bChecked) { emit touchToggled(bChecked); });  // 20261031 ZJH 点了把想要的开关状态交给宿主
    m_pBtnTune = new QToolButton(m_pRoiTools);  // 20261031 ZJH 「调优」按钮
    m_pBtnTune->setText(tr("调优"));              // 20261031 ZJH 按钮字
    m_pBtnTune->setFocusPolicy(Qt::NoFocus);    // 20261031 ZJH 不抢焦点
    m_pBtnTune->setEnabled(false);              // 20261031 ZJH 缺省灰着
    connect(m_pBtnTune, &QToolButton::clicked, this, &PreviewStrip::tuneClicked);  // 20261031 ZJH 点了直接转发
    pToolsLayout->addWidget(m_pBtnTouch, 0, Qt::AlignVCenter);                     // 20261031 ZJH 取样排进框选工具
    pToolsLayout->addWidget(m_pBtnTune, 0, Qt::AlignVCenter);                      // 20261031 ZJH 调优排在取样后面
    // 完成 / 取消：只在画框 / 调手柄的时候出现。松手就生效（用户 09-30 选 A），所以「完成」只是收起手柄；「取消」退回开始框之前
    m_pBtnRoiAccept = new QPushButton(tr("完成"), m_pRoiTools);
    m_pBtnRoiAccept->setToolTip(tr("收起手柄——改动在每次松手时已经生效"));  // 20261031 ZJH 悬停说明改动已随手生效
    m_pBtnRoiAccept->setVisible(false);                     // 20261031 ZJH 缺省藏起
    connect(m_pBtnRoiAccept, &QPushButton::clicked, this, &PreviewStrip::roiAccept);   // 与标题行那颗同一个信号：收尾统一由宿主做
    m_pBtnRoiCancel = new QPushButton(tr("取消"), m_pRoiTools);  // 20261031 ZJH 框选工具的「取消」
    m_pBtnRoiCancel->setToolTip(tr("退回到开始框之前的样子"));            // 20261031 ZJH 悬停说明会退回到哪里
    m_pBtnRoiCancel->setVisible(false);                        // 20261031 ZJH 缺省藏起
    connect(m_pBtnRoiCancel, &QPushButton::clicked, this, &PreviewStrip::roiCancel);  // 20261031 ZJH 点了直接转发
    pToolsLayout->addWidget(m_pBtnRoiAccept, 0, Qt::AlignVCenter);                    // 20261031 ZJH 完成排进框选工具
    pToolsLayout->addWidget(m_pBtnRoiCancel, 0, Qt::AlignVCenter);                    // 20261031 ZJH 取消排在完成后面
    m_pRoiTools->setVisible(false);  // 20261031 ZJH 整组缺省藏起，宿主启用后才常驻
    compactTitleButtons();   // 20261012 ZJH Q5 评审 B-11：标题行的按钮按字宽给最小宽度
    // 20261031 ZJH 框选工具插在标题行「确定」之前
    pTopLayout->insertWidget(pTopLayout->indexOf(m_pBtnAccept), m_pRoiTools, 0, Qt::AlignVCenter);
    refreshRoiButton();      // 20261031 ZJH 按此刻的可框区域摆好 ROI 按钮

    // ---- 20261102 ZJH 钉图 P1：调机图条（标题行下面一行；缺省隐藏，调机态主界面那份启用）----
    // 单独一行而不是并进标题行：标题行已经摆着缩放、ROI、取样、调优、完成 / 取消，再塞四颗按钮会把调机态中央列撑宽（Q5 评审 B-11 那一类）
    m_pSetupBar = new QWidget(this);
    auto* pSetupLayout = new QHBoxLayout(m_pSetupBar);     // 20261102 ZJH 芯片 + 四颗按钮横排
    pSetupLayout->setContentsMargins(0, 0, 0, 0);          // 20261102 ZJH 贴边（外围留白由外层给）
    pSetupLayout->setSpacing(uiTokens().nSpace1);          // 20261102 ZJH 间隔取刻度令牌
    m_pSetupChip = new ElidedChip(m_pSetupBar);            // 20261102 ZJH 「调机图：…」芯片
    m_pSetupChip->setObjectName(QStringLiteral("setupChip"));   // 20261102 ZJH 用例按名字找
    m_pSetupChip->setTextFormat(Qt::PlainText);            // 20261102 ZJH 文件名 / 相机名不完全可控：按纯文本显示（同标题行的防御）
    m_pSetupChip->setChipIcon(QString::fromLatin1(icons::kImage));   // 20261102 ZJH 左边挂一个图像图标（P3 视觉体系：Lucide）
    pSetupLayout->addWidget(m_pSetupChip, 1, Qt::AlignVCenter);      // 20261102 ZJH 芯片吃掉剩余宽度（长了让路省略）
    // 20261111 ZJH S4b：「看第几个」下拉（原来只在节点设置窗口顶栏）——芯片右边、四颗按钮左边；缺省收起（不占宽），宿主有逐个结果时才露
    m_pInstPick = new QComboBox(m_pSetupBar);
    m_pInstPick->setObjectName(QStringLiteral("setupInstPick"));   // 20261111 ZJH 用例按名字找
    m_pInstPick->setToolTip(tr("逐个检测：看第几个。改参后只重跑这一个；「试跑一帧」「运行到此」照旧全跑"));   // 20261111 ZJH 悬停说明（同窗口原文）
    m_pInstPick->setSizeAdjustPolicy(QComboBox::AdjustToContents);   // 20261111 ZJH 「看 #12 · NG」这么宽就够，不占弹簧的地方
    m_pInstPick->setFocusPolicy(Qt::NoFocus);                        // 20261111 ZJH 不抢焦点（属性面板里正在敲的数字不能被打断）
    // 20261111 ZJH S4 评审（看截图）：条上放不下时下拉被挤成一小条、看不到字——给它够显示「看 12 号穴 · NG」这类文字的最小宽度（图条放不下时芯片先省略让路：芯片有 stretch 与省略，下拉没有）
    m_pInstPick->setMinimumWidth(m_pInstPick->fontMetrics().horizontalAdvance(QStringLiteral("看 12 号穴 · NG")) + 40);   // i18n: skip（只量宽度的样本串，不上屏）
    m_pInstPick->hide();                                             // 20261111 ZJH 缺省收起
    connect(m_pInstPick, &QComboBox::activated, this, &PreviewStrip::instanceChosen);   // 20261111 ZJH activated 只在用户选的时候发
    pSetupLayout->addWidget(m_pInstPick, 0, Qt::AlignVCenter);       // 20261111 ZJH 摆在芯片右边
    m_pBtnSetupPrev = new QToolButton(m_pSetupBar);                  // 20261102 ZJH 「‹ 上一张」
    m_pBtnSetupPrev->setObjectName(QStringLiteral("setupPrev"));     // 20261102 ZJH 用例按名字找
    m_pBtnSetupPrev->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261102 ZJH 向左图标
    m_pBtnSetupPrev->setText(tr("上一张"));                          // 20261102 ZJH 图标 + 字
    m_pBtnSetupNext = new QToolButton(m_pSetupBar);                  // 20261102 ZJH 「下一张 ›」
    m_pBtnSetupNext->setObjectName(QStringLiteral("setupNext"));     // 20261102 ZJH 用例按名字找
    m_pBtnSetupNext->setIcon(themedIcon(QString::fromLatin1(icons::kChevronRight)));  // 20261102 ZJH 向右图标
    m_pBtnSetupNext->setText(tr("下一张"));                          // 20261102 ZJH 图标 + 字
    m_pBtnSetupNext->setLayoutDirection(Qt::RightToLeft);            // 20261102 ZJH 图标摆在字的右边（「下一张 ›」）
    m_pBtnSetupOpen = new QToolButton(m_pSetupBar);                  // 20261102 ZJH 「从文件打开…」
    m_pBtnSetupOpen->setObjectName(QStringLiteral("setupOpen"));     // 20261102 ZJH 用例按名字找
    m_pBtnSetupOpen->setIcon(themedIcon(QString::fromLatin1(icons::kFolderOpen)));    // 20261102 ZJH 打开图标
    m_pBtnSetupOpen->setText(tr("从文件打开…"));                     // 20261102 ZJH 图标 + 字
    m_pBtnSetupOpen->setToolTip(tr("挑一张盘上的图当这个工位的调机图（记进配方），换完在新图上整条跑一遍"));   // 20261102 ZJH 悬停说明
    m_pBtnSetupLatest = new QToolButton(m_pSetupBar);                // 20261102 ZJH 「用最新一帧」
    m_pBtnSetupLatest->setObjectName(QStringLiteral("setupLatest"));  // 20261102 ZJH 用例按名字找
    m_pBtnSetupLatest->setIcon(themedIcon(QString::fromLatin1(icons::kCamera)));      // 20261102 ZJH 相机图标
    m_pBtnSetupLatest->setText(tr("用最新一帧"));                    // 20261102 ZJH 图标 + 字
    // 20261102 ZJH 四颗一律图标 + 字、不抢焦点（属性面板里正在敲的数字不能被它们打断）、缺省灰着（宿主按调机图摆）
    for (QToolButton* pBtn : {m_pBtnSetupPrev, m_pBtnSetupNext, m_pBtnSetupOpen, m_pBtnSetupLatest}) {
        pBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);   // 20261102 ZJH 图标在字旁边
        pBtn->setIconSize(QSize(16, 16));                         // 20261102 ZJH 16 逻辑像素
        pBtn->setFocusPolicy(Qt::NoFocus);                        // 20261102 ZJH 不抢焦点
        pBtn->setEnabled(false);                                  // 20261102 ZJH 缺省灰着
        pSetupLayout->addWidget(pBtn, 0, Qt::AlignVCenter);       // 20261102 ZJH 排进这一行
    }
    connect(m_pBtnSetupPrev, &QToolButton::clicked, this, [this] { emit setupStepRequested(-1); });   // 20261102 ZJH 上一张
    connect(m_pBtnSetupNext, &QToolButton::clicked, this, [this] { emit setupStepRequested(1); });    // 20261102 ZJH 下一张
    connect(m_pBtnSetupOpen, &QToolButton::clicked, this, &PreviewStrip::setupOpenRequested);         // 20261102 ZJH 从文件打开
    connect(m_pBtnSetupLatest, &QToolButton::clicked, this, &PreviewStrip::setupLatestRequested);     // 20261102 ZJH 用最新一帧
    m_pSetupBar->setVisible(false);                 // 20261102 ZJH 缺省隐藏：宿主启用才露面
    pLayout->addWidget(m_pSetupBar, 0);             // 20261102 ZJH 排在标题行下面、区域编辑条上面

    // 20260907 ZJH SM P2：区域编辑条。放在视图上方而不是下方——用户的视线在图上，按钮在图的上沿离手近；缺省隐藏，不占高度
    m_pRegionBar = new QWidget(this);
    auto* pBar = new QHBoxLayout(m_pRegionBar);  // 20261031 ZJH 区域编辑条的各控件横排
    pBar->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 编辑条贴边
    pBar->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    m_pRegionTitle = new QLabel(m_pRegionBar);   // 20261031 ZJH 编辑条标题（掩模编辑或负区域编辑）
    m_pRegionTitle->setTextFormat(Qt::PlainText);  // 20261031 ZJH 按纯文本显示
    pBar->addWidget(m_pRegionTitle);               // 20261031 ZJH 标题排在最左
    m_pShapeBox = new QComboBox(m_pRegionBar);     // 20261031 ZJH 形状下拉
    m_pShapeBox->addItem(tr("矩形"), QStringLiteral("rect1"));  // 20261031 ZJH 轴平行矩形
    m_pShapeBox->addItem(tr("旋转矩形"), QStringLiteral("rect2"));  // 20261031 ZJH 带角度矩形
    m_pShapeBox->addItem(tr("圆"), QStringLiteral("circle"));    // 20261031 ZJH 圆
    m_pShapeBox->addItem(tr("多边形"), QStringLiteral("polygon"));  // 20261031 ZJH 多边形
    // 20260921 ZJH 用户 09-21：「掩模少了自由路径和全图填充，自由路径可以把全图填充的抠出来」。
    // 这两项是**配套**的一种画法，对大圆弧/不规则件比一个个摆矩形省事得多：
    //   先「全图填充 + 加入」盖满整张图，再「自由路径 + 擦除」把要保留的那一块抠出来。
    // 没有它们时，用户只能用矩形去逼近一条弧边，边上永远留锯齿
    m_pShapeBox->addItem(tr("自由路径"), QStringLiteral("freehand"));
    m_pShapeBox->addItem(tr("全图填充"), QStringLiteral("fullimage"));  // 20261031 ZJH 整幅图
    pBar->addWidget(m_pShapeBox);  // 20261031 ZJH 形状下拉排在标题后
    m_pVertexBox = new QSpinBox(m_pRegionBar);                      // 20261031 ZJH 多边形顶点数
    m_pVertexBox->setRange(4, 12); m_pVertexBox->setSingleStep(2); m_pVertexBox->setValue(4);  // 20261031 ZJH 4 到 12 个，每次加减 2，缺省 4
    m_pVertexBox->setPrefix(tr("顶点 "));  // 20261031 ZJH 框里前缀
    m_pVertexBox->setVisible(false);     // 20261031 ZJH 只在选多边形时露
    pBar->addWidget(m_pVertexBox);       // 20261031 ZJH 排在形状下拉后
    // 20260921 ZJH 画笔直径（用户 09-21「可以调整画笔大小，默认 30PX」）。
    // 上限给到 500：20 MP 图上想一笔刷掉一大片背景时，30 px 的笔要拖很久
    m_pBrushBox = new QSpinBox(m_pRegionBar);
    m_pBrushBox->setRange(1, 500); m_pBrushBox->setSingleStep(5); m_pBrushBox->setValue(30);  // 20261031 ZJH 1 到 500 像素，每次加减 5，缺省 30
    m_pBrushBox->setPrefix(tr("画笔 "));  // 20261031 ZJH 框里前缀
    m_pBrushBox->setSuffix(QStringLiteral(" px"));  // 20261031 ZJH 框里单位
    m_pBrushBox->setVisible(false);                 // 20261031 ZJH 只在选自由路径时露
    pBar->addWidget(m_pBrushBox);                   // 20261031 ZJH 排在顶点数框后
    // 20261031 ZJH 换了形状：顶点数框与画笔框按形状露藏
    connect(m_pShapeBox, &QComboBox::currentIndexChanged, this, [this](int) {
        m_pVertexBox->setVisible(regionShape() == QStringLiteral("polygon"));   // 20261031 ZJH 多边形才露顶点数
        m_pBrushBox->setVisible(regionShape() == QStringLiteral("freehand"));   // 20260921 ZJH 只有画笔用得上它
    });
    m_pBtnNewShape = new QPushButton(tr("新图形"), m_pRegionBar);                  // 20261031 ZJH 「新图形」
    m_pBtnAdd = new QPushButton(tr("加入"), m_pRegionBar);                        // 20261031 ZJH 「加入」
    // 20260919 ZJH 用户 09-19 点名看创科：创科的屏蔽编辑有「恢复」笔、奥普特有「擦除屏蔽」。
    // 此前画错一笔只能「清空」重来——一个把盘上原有掩模也一并清掉的动作，代价大得离谱
    m_pBtnErase = new QPushButton(tr("擦除"), m_pRegionBar);
    m_pBtnErase->setToolTip(tr("先点「新图形」画一个，再点这里把它从区域里减掉"));  // 20261031 ZJH 悬停说明擦除怎么用
    m_pBtnUndo = new QPushButton(tr("撤销"), m_pRegionBar);    // 20261031 ZJH 「撤销」
    m_pBtnRestore = new QPushButton(tr("还原"), m_pRegionBar);  // 20261031 ZJH 「还原」
    m_pBtnRestore->setToolTip(tr("丢掉这一轮画的全部笔，回到刚打开时的样子（盘上原有的那份留着）"));  // 20261031 ZJH 悬停说明还原与清空的区别
    m_pBtnClear = new QPushButton(tr("清空"), m_pRegionBar);             // 20261031 ZJH 「清空」
    m_pBtnClear->setToolTip(tr("清成空白——连盘上原有的那份一起清掉"));                 // 20261031 ZJH 悬停说明清空会连盘上那份一起清
    setButtonTone(m_pBtnClear, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：清空（连盘上原有的一起清）不可轻点——红描边红字（悬停红底白字）
    m_pBtnFinish = new QPushButton(tr("完成"), m_pRegionBar);            // 20261031 ZJH 「完成」
    m_pBtnRegionCancel = new QPushButton(tr("取消"), m_pRegionBar);      // 20261031 ZJH 「取消」，检视模式下改成「关闭」
    // 20261031 ZJH 动作按钮按先后排进编辑条
    for (QPushButton* p : {m_pBtnNewShape, m_pBtnAdd, m_pBtnErase, m_pBtnUndo, m_pBtnRestore, m_pBtnClear, m_pBtnFinish, m_pBtnRegionCancel}) pBar->addWidget(p);
    connect(m_pBtnNewShape, &QPushButton::clicked, this, &PreviewStrip::regionNewShape);  // 20261031 ZJH 新图形
    connect(m_pBtnAdd, &QPushButton::clicked, this, &PreviewStrip::regionAdd);            // 20261031 ZJH 加入
    connect(m_pBtnErase, &QPushButton::clicked, this, &PreviewStrip::regionErase);        // 20261031 ZJH 擦除
    connect(m_pBtnUndo, &QPushButton::clicked, this, &PreviewStrip::regionUndo);          // 20261031 ZJH 撤销
    connect(m_pBtnRestore, &QPushButton::clicked, this, &PreviewStrip::regionRestore);    // 20261031 ZJH 还原
    connect(m_pBtnClear, &QPushButton::clicked, this, &PreviewStrip::regionClear);        // 20261031 ZJH 清空
    connect(m_pBtnFinish, &QPushButton::clicked, this, &PreviewStrip::regionFinish);      // 20261031 ZJH 完成
    connect(m_pBtnRegionCancel, &QPushButton::clicked, this, &PreviewStrip::regionCancel);  // 20261031 ZJH 取消或关闭
    pBar->addStretch(1);  // 20261031 ZJH 弹簧：信息文字推到最右
    m_pRegionInfo = new QLabel(m_pRegionBar);  // 20261031 ZJH 编辑条右侧的信息文字
    m_pRegionInfo->setTextFormat(Qt::PlainText);  // 20261031 ZJH 按纯文本显示
    pBar->addWidget(m_pRegionInfo);               // 20261031 ZJH 排在最右
    m_pRegionBar->setVisible(false);              // 20261031 ZJH 缺省藏起，不占高度
    pLayout->addWidget(m_pRegionBar, 0);          // 20261031 ZJH 编辑条在图像视图上方

    // ---- 中间：HalconView ----
    m_pView = new HalconView(this);
    m_pView->setMinimumHeight(160);   // 20260907 ZJH 简报硬指标
    pLayout->addWidget(m_pView, 1);   // 20261031 ZJH 图像视图吃掉剩余高度
    connect(m_pView, &HalconView::cursorReadout, m_pReadout, &QLabel::setText);   // 20260925 ZJH B1
    // 20260930 ZJH 方案 G：倍率变了（适配 / 滚轮 / − + / 改尺寸）→ 百分比跟着变。1/9 这种缩小档显示成 11%
    connect(m_pView, &HalconView::zoomChanged, this, [this](double dZoom) {
        m_pZoomLabel->setText(QStringLiteral("%1%").arg(qRound(dZoom * 100.0)));  // 20261031 ZJH 倍率换成百分比显示
    });
    // 20260925 ZJH B5：视图自己撤了替身（区域会话压层、开始 ROI 编辑……），开关摆回「底图」，否则开关写着「输出」、
    // 画面却已经是底图。只改按钮与标题，不发 imageViewChosen——这不是用户的选择，宿主的「想看哪张」不该被改掉
    connect(m_pView, &HalconView::displayOverrideCleared, this, [this] {
        m_pBtnViewBase->setChecked(true);  // 20261031 ZJH 开关摆回底图
        refreshTitle();                    // 20261031 ZJH 标题去掉输入或输出后缀
    });

    // ---- 20261102 ZJH 钉图 P4b：大图正下方的幅值曲线（缺省收着，宿主 showProfile 才露；高度按控件自己的 150 / 最小 110）----
    m_pProfile = new ProfileChart(this);           // 20261102 ZJH 灰度剖面 + 边候选 + 可拖阈值线
    m_pProfile->setObjectName(QStringLiteral("psProfile"));   // 20261102 ZJH 对象名：样式与用例按名找
    m_pProfile->hide();                            // 20261102 ZJH 缺省收着，不占高度
    pLayout->addWidget(m_pProfile, 0);             // 20261102 ZJH 排在大图下面、摘要上面
    // 20261102 ZJH 拖阈值线松手：转给宿主（写不写、跑不跑由它定）
    connect(m_pProfile, &ProfileChart::thresholdChanged, this, &PreviewStrip::profileThresholdChanged);
    // 20261103 ZJH 卡尺波形图：同一位置（大图下面），缺省收着；高度比幅值曲线高（上面多一条区域图）
    m_pWave = new CaliperWaveChart(this);
    m_pWave->setObjectName(QStringLiteral("psWave"));   // 20261103 ZJH 对象名：用例按名找
    m_pWave->setMinimumHeight(200);                     // 20261103 ZJH 区域图 + 曲线 + 图例放得下
    m_pWave->hide();                                    // 20261103 ZJH 缺省收着
    pLayout->insertWidget(pLayout->indexOf(m_pProfile) + 1, m_pWave, 0);   // 20261103 ZJH 紧挨幅值曲线（两者只露一个）
    connect(m_pWave, &CaliperWaveChart::positionClicked, this, &PreviewStrip::waveClicked);             // 20261103 ZJH 单击锁边
    connect(m_pWave, &CaliperWaveChart::thresholdChanged, this, &PreviewStrip::profileThresholdChanged);   // 20261103 ZJH 阈值档拖阈值线

    // ---- 底部：检查项摘要 ----
    m_pSummary = new ElidedChip(this);
    // 20260907 ZJH 摘要文字来自检查项名/实测值/判定，源头是算子产出与方案配置，不完全可控，同 TopBar 三处
    // chip 的既有防御（TopBar.cpp 构造函数注释原文），防止内容恰好含 '<'/'>' 被 Qt::AutoText 启发式误判成 HTML
    m_pSummary->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pSummary, 0);              // 20261031 ZJH 摘要行在最下面

    refreshTitle();  // 20261031 ZJH 起始标题：预览
    m_pSummary->setChipText(QStringLiteral("—"));   // 20260907 ZJH 构造完、第一次 showRecord 之前：没有任何检查项可言，同「无检查项」分支同一个占位符
}

// 20261031 ZJH 借出图像视图，供宿主做 ROI 编辑与取当前帧
HalconView* PreviewStrip::view() {
    return m_pView;  // 20261031 ZJH 视图归本类所有，调用方不要释放
}

// 20261031 ZJH 显示一条记录：先定节点再上画面，最后刷摘要
void PreviewStrip::showRecord(const RecordView& v, const QString& strNode) {
    m_strNode = strNode;               // 20261031 ZJH 记下节点名
    refreshTitle();                    // 20261031 ZJH 标题跟着这个节点

    m_pView->setNodeFilter(strNode);   // 20260907 ZJH 顺序要求（简报原文，见头文件 showRecord 声明处注释）
    m_pView->showRecord(v);            // 20261031 ZJH 再上这一帧画面

    // 20260907 ZJH 摘要行：该节点检查项「名 实测 判定」用 · 连接；没有检查项（这个节点本身不产出 CheckItem，
    // 或还没跑到这个节点，或 pDisplay 为空——RecordView::bHasFrame 为真也可能 pFrame/pDisplay 为空，见
    // RecordView.h 类头注释）显示「—」，与其它面板"未知用破折号"的既有约定一致（TopBar::refreshCameraChip 同款）。
    // 显式构造空 QVector 而不是在三元表达式里写裸花括号——`cond ? v.pDisplay->items : {}` 这种写法里 `{}`
    // 不是一个有类型的表达式，不能直接作为条件运算符的第三操作数，写成局部变量更保险也更清楚
    // 20260926 ZJH P3 复查 R13：检查项整份留着，setNode 换节点时按新节点重筛（标题、过滤、摘要三者说的必须是同一个节点）
    m_vecLastItems = v.pDisplay ? v.pDisplay->items : QVector<abi::CheckItem>{};
    refreshSummary();  // 20261031 ZJH 按节点筛出摘要
}

// 20261031 ZJH 按当前节点从最近一条记录的检查项里拼出摘要
void PreviewStrip::refreshSummary() {
    // 20260928 ZJH ⑤b P3b：改走 checkItemSummary——逐个检测的同一项 N 条原先每条一段、同一句重复 N 遍；
    // 现在合成一段「宽度（6 个）最差 #3 12.9 NG」（R12）。不是逐个的项照旧「名 值 判定」
    const QString strSummary = checkItemSummary(m_vecLastItems, m_strNode);
    m_pSummary->setChipText(strSummary.isEmpty() ? QStringLiteral("—") : strSummary);   // 窄了省略，全文在悬停提示里
}

// 20261031 ZJH 只换节点：标题、叠加过滤与摘要跟着变，画面不动
void PreviewStrip::setNode(const QString& strNode) {
    m_strNode = strNode;               // 20261031 ZJH 记下节点名
    refreshTitle();                    // 20261031 ZJH 标题跟着这个节点
    m_pView->setNodeFilter(strNode);   // 过滤与标题说的是同一个节点；setNodeFilter 自己会重画
    refreshSummary();                  // 20260926 ZJH P3 复查 R13：摘要也按这个节点重筛，不挂着上一个节点的实测值
}

// 20261102 ZJH 钉图 P4b：喂一轮的幅值曲线并露出来（见头文件）
void PreviewStrip::showProfile(const QVector<double>& vecProfile, const QVector<double>& vecEdgePos, const QVector<double>& vecEdgeAmp,
                               int nProfileLen, double dThreshold, int nInst, bool bCavity) {
    m_pProfile->setData(vecProfile, vecEdgePos, vecEdgeAmp, nProfileLen);   // 20261102 ZJH 剖面、候选位置与幅值、每条长度
    m_pProfile->setInstance(nInst, bCavity);                                // 20261102 ZJH 逐个检测里是第几个（-1 = 不是）
    m_pProfile->setThreshold(dThreshold);                                   // 20261102 ZJH 阈值线摆在工具此刻的阈值上（不发信号）
    m_pProfile->show();                                                     // 20261102 ZJH 露出来
}

// 20261103 ZJH 喂一轮卡尺波形并露出来（幅值曲线收起：两者同一位置只露一个）
void PreviewStrip::showWave(const QVariantMap& mapWave, const QString& strNote) {
    hideProfile();                      // 20261103 ZJH 收起幅值曲线
    m_pWave->setWave(mapWave, strNote);   // 20261103 ZJH 喂数据
    m_pWave->show();                    // 20261103 ZJH 露出来
}

// 20261104 ZJH P3c：波形与大图按 1:2 分高的开关（见头文件）。分法交给竖排布局的伸缩比：大图 2、波形 1——两项按比例分它们俩的总高，
// 各自的底是最小高（Qt 布局对伸缩比 > 0 的项以最小高、不以建议高为底：波形 200、大图 160），图区不到 600 px 时波形停在 200、余下给大图。
// 波形藏着时不占布局（大图仍是唯一伸缩的那一项、吃满）；幅值曲线（拟合直线）不伸缩，照旧
void PreviewStrip::setWaveShare(bool bOn) {
    if (m_bWaveShare == bOn) return;   // 20261104 ZJH 没变（反复摆不重排）
    m_bWaveShare = bOn;                // 20261104 ZJH 记下
    auto* pLayout = static_cast<QVBoxLayout*>(layout());   // 20261104 ZJH 构造时建的竖排
    pLayout->setStretchFactor(m_pView, bOn ? 2 : 1);       // 20261104 ZJH 大图：分 2 份（旧样子 1 份 = 吃剩下的全部）
    pLayout->setStretchFactor(m_pWave, bOn ? 1 : 0);       // 20261104 ZJH 波形：分 1 份（旧样子不伸缩、按建议高 220）
}

// 20261103 ZJH 收起波形图并清掉数据
void PreviewStrip::hideWave() {
    if (m_pWave->isHidden()) return;   // 20261103 ZJH 已经收着
    m_pWave->clear();                  // 20261103 ZJH 清数据
    m_pWave->hide();                   // 20261103 ZJH 收起
}

// 20261102 ZJH 钉图 P4b：收起曲线并清掉数据（下次露出不会先闪一下旧曲线）
void PreviewStrip::hideProfile() {
    if (m_pProfile->isHidden()) return;   // 20261102 ZJH 已经收着：不动（免得每次选中都重排版面）
    m_pProfile->clear();                  // 20261102 ZJH 清数据
    m_pProfile->hide();                   // 20261102 ZJH 收起
}

// 20261102 ZJH 钉图 P2：只换叠加与摘要（底图、冻结、手柄都不动），见头文件
void PreviewStrip::showOverlays(const RecordView& v, const QString& strNode) {
    m_strNode = strNode;                          // 20261102 ZJH 记下节点名
    refreshTitle();                               // 20261102 ZJH 标题跟着这个节点
    m_pView->setDisplayPack(v.pDisplay, strNode); // 20261102 ZJH 过滤与显示包一起换、只重画一次
    m_vecLastItems = v.pDisplay ? v.pDisplay->items : QVector<abi::CheckItem>{};   // 20261102 ZJH 检查项整份留着（同 showRecord）
    refreshSummary();                             // 20261102 ZJH 摘要按这个节点重筛
}

// 20261031 ZJH ROI 编辑期的确定与取消显隐，启用框选工具时改由框选工具出
void PreviewStrip::setRoiButtonsVisible(bool bVisible) {
    // 20260930 ZJH 启用了框选条（调机态主界面）：确定 / 取消由框选条出——紧挨着用户刚点的那颗参数按钮，
    // 不必再把视线挪到标题行最右边。标题行那两颗在这种情况下始终藏着（两处同时出现只会让人问「点哪个」）
    if (m_bRoiBarEnabled) {
        m_pBtnAccept->setVisible(false);  // 20261031 ZJH 标题行那颗确定一律藏着
        m_pBtnCancel->setVisible(false);  // 20261031 ZJH 标题行那颗取消一律藏着
        if (bVisible) yieldTitleRow();   // 20261012 ZJH Q5 评审 B-11：先藏让位，再露完成 / 取消
        m_pBtnRoiAccept->setVisible(bVisible);  // 20261031 ZJH 框选工具的完成
        m_pBtnRoiCancel->setVisible(bVisible);  // 20261031 ZJH 框选工具的取消
        // 收尾（bVisible 假）时一并清掉「正在框谁」：宿主可能是被取消 / 换工位这些路径收掉的，不一定会再调 setRoiToolEditing
        if (!bVisible) setRoiToolEditing(QString());
        fitTitleRow();   // 20261012 ZJH Q5 评审 B-11：收尾按数值框还露不露摆回
        return;          // 20261031 ZJH 不再走标题行那两颗
    }
    m_pBtnAccept->setVisible(bVisible);  // 20261031 ZJH 没启用框选工具：标题行确定按需露藏
    m_pBtnCancel->setVisible(bVisible);  // 20261031 ZJH 取消同上
}

// 20261031 ZJH 摆取样与调优两颗按钮的可用、按下与提示
void PreviewStrip::setTouchState(bool bAvailable, bool bActive, const QString& strWhy, bool bTunable, const QString& strTouchTip, const QString& strTuneWhy) {
    const QSignalBlocker blk(m_pBtnTouch);   // 20261012 ZJH 摆状态不发信号
    m_pBtnTouch->setEnabled(bAvailable);     // 20261031 ZJH 能不能取样
    m_pBtnTouch->setChecked(bAvailable && bActive);  // 20261031 ZJH 能用且取样开着才按下
    // 20261021 ZJH Q16b：能用时提示按工具写（宿主给了就用它），没给用 Q5 那句
    const QString strTip = !strTouchTip.isEmpty() ? strTouchTip
                                                  : tr("取样：鼠标停在边上看建议（浅蓝），单击写进这个工具；按住 Ctrl 单击再加一个同类工具；Esc 或再点一下退出");
    m_pBtnTouch->setToolTip(bAvailable ? strTip : strWhy);  // 20261031 ZJH 能用时显示用法，灰着时说原因
    m_pBtnTune->setEnabled(bAvailable && bTunable);   // 20261021 ZJH 取舍 B-c：新几类能取样、没有一键调优
    // 20261031 ZJH 调优的提示：灰着说原因，能用说做什么，这类工具不支持就说改用取样
    m_pBtnTune->setToolTip(!bAvailable ? strWhy
                                       : (bTunable ? tr("一键调优：按当前框估阈值、边极性与最小分数（不动框）")
                                                   : !strTuneWhy.isEmpty() ? strTuneWhy   // 20261103 ZJH 宿主给了具体原因就说它
                                                   : tr("这个工具没有一键调优（只给卡尺、找圆、拟合直线）：用「取样」单击定参")));
}

bool PreviewStrip::touchButtonEnabled() const { return m_pBtnTouch->isEnabled(); }  // 20261031 ZJH 用例读：取样按钮能不能按
bool PreviewStrip::touchButtonChecked() const { return m_pBtnTouch->isChecked(); }  // 20261031 ZJH 用例读：取样是否开着
bool PreviewStrip::tuneButtonEnabled() const { return m_pBtnTune->isEnabled(); }    // 20261031 ZJH 用例读：调优按钮能不能按
QString PreviewStrip::touchButtonTip() const { return m_pBtnTouch->toolTip(); }     // 20261031 ZJH 用例读：取样按钮的提示
QString PreviewStrip::tuneButtonTip() const { return m_pBtnTune->toolTip(); }       // 20261103 ZJH 用例读：调优按钮的提示
void PreviewStrip::clickTouchButton() { m_pBtnTouch->click(); }                     // 20261031 ZJH 用例按：与用户点取样同一条路
void PreviewStrip::clickTuneButton() { m_pBtnTune->click(); }                       // 20261031 ZJH 用例按：与用户点调优同一条路

// 20261031 ZJH 装配节点工作区：藏起或露出 ROI、取样、调优三颗
void PreviewStrip::setEditToolsHidden(bool bHidden) {
    m_bEditToolsHidden = bHidden;          // 20261021 ZJH 记下：fitTitleRow 摆回取样 / 调优时认它
    m_pBtnRoi->setVisible(!bHidden);       // 20261021 ZJH ROI（含 ▾）
    m_pBtnTouch->setVisible(!bHidden);     // 20261021 ZJH 取样
    m_pBtnTune->setVisible(!bHidden);      // 20261021 ZJH 调优
    invalidateTitleRow();                  // 20261021 ZJH 标题行宽度当场重算
}

bool PreviewStrip::editToolsShown() const { return !m_pBtnRoi->isHidden() && !m_pBtnTouch->isHidden() && !m_pBtnTune->isHidden(); }  // 20261031 ZJH 三颗都没被藏（不管灰不灰）

// 20261031 ZJH 启用或停用标题行里的框选工具
void PreviewStrip::setRoiBarEnabled(bool bEnabled) {
    m_bRoiBarEnabled = bEnabled;   // 记下：此后确定 / 取消由框选工具出（见 setRoiButtonsVisible）
    m_pRoiTools->setVisible(bEnabled);  // 20261031 ZJH 框选工具整组露藏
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
// 20261031 ZJH 形状代码换成中文名，菜单与提示用
QString roiShapeName(const QString& strShape) {
    if (strShape == QStringLiteral("rect2"))   return QCoreApplication::translate("quartz::ui::PreviewStrip", "旋转矩形");  // 20261031 ZJH 带角度矩形
    if (strShape == QStringLiteral("circle"))  return QCoreApplication::translate("quartz::ui::PreviewStrip", "圆");     // 20261031 ZJH 圆
    if (strShape == QStringLiteral("ellipse")) return QCoreApplication::translate("quartz::ui::PreviewStrip", "椭圆");    // 20261031 ZJH 椭圆
    if (strShape == QStringLiteral("annulus")) return QCoreApplication::translate("quartz::ui::PreviewStrip", "圆环");    // 20261031 ZJH 圆环
    if (strShape == QStringLiteral("polygon")) return QCoreApplication::translate("quartz::ui::PreviewStrip", "多边形");   // 20261031 ZJH 多边形
    return QCoreApplication::translate("quartz::ui::PreviewStrip", "矩形");  // 20261031 ZJH 其余（含轴平行矩形）都叫矩形
}
}   // namespace

// 20261031 ZJH 用例读：此刻这组可框区域的键
QStringList PreviewStrip::roiToolKeys() const {
    QStringList lst;   // 20261011 ZJH Q2c-T10 用例口：按菜单顺序
    for (const RoiTool& tool : m_vecRoiTools) lst << tool.strKey;  // 20261031 ZJH 按菜单顺序收集键
    return lst;        // 20261031 ZJH 返回键表
}

// 20261031 ZJH 换一组可框的区域：重建箭头菜单，定缺省区域，核对正在框的还在不在
void PreviewStrip::setRoiTools(const QVector<RoiTool>& vecTools) {
    m_vecRoiTools = vecTools;  // 20261031 ZJH 记下这一组
    // ▾ 那张表整张重建：一个节点能框的区域就两三个，重建的代价可以忽略
    m_pRoiMenu->clear();
    m_strRoiDefaultKey.clear();  // 20261031 ZJH 缺省区域重新挑
    // 20261031 ZJH 每个区域在菜单里一行
    for (const RoiTool& tool : vecTools) {
        // 表上一行：「□ 搜索区域（矩形）」；同组换形状的那几行写「换成…」，一看就知道选它会切形状
        // 20261028 ZJH P3-b：形状符号挪到菜单项图标，字里只剩「区域名（形状）」
        const QString strText = tool.bActive
            ? tr("%1（%2）").arg(tool.strLabel, roiShapeName(tool.strShape))
            : tr("%1（换成%2）").arg(tool.strLabel, roiShapeName(tool.strShape));
        QAction* pAct = m_pRoiMenu->addAction(themedIcon(QString::fromLatin1(roiShapeIcon(tool.strShape))), strText);   // 20261028 ZJH 形状图标 + 字
        const QString strKey = tool.strKey;  // 20261031 ZJH 拷一份键给闭包
        connect(pAct, &QAction::triggered, this, [this, strKey] { emit roiToolClicked(strKey); });                      // 20261031 ZJH 选了这一行就请宿主框这个参数
        if (m_strRoiDefaultKey.isEmpty() && tool.bActive) m_strRoiDefaultKey = tool.strKey;   // 主体画的是在用的第一个
    }
    // 正在框的那个参数不在新的一组里（换了节点）：「正在框」作废——宿主那边此时也已经把编辑收掉了
    bool bStillThere = false;
    for (const RoiTool& tool : vecTools) bStillThere = bStillThere || tool.strKey == m_strRoiEditingKey;  // 20261031 ZJH 在新的一组里找正在框的那个
    if (!bStillThere) m_strRoiEditingKey.clear();  // 20261031 ZJH 不在了：作废「正在框」
    refreshRoiButton();  // 20261031 ZJH 按新状态刷新 ROI 按钮
}

// 20261031 ZJH 告诉本类正在框哪个参数，空串表示没在框
void PreviewStrip::setRoiToolEditing(const QString& strKey) {
    m_strRoiEditingKey = strKey;  // 20261031 ZJH 记下
    refreshRoiButton();           // 20261031 ZJH 刷新 ROI 按钮的勾与提示
}

// 20261031 ZJH 宿主暂时锁住 ROI 按钮，或解锁
void PreviewStrip::setRoiToolsLocked(bool bLocked, const QString& strWhy) {
    m_bRoiToolsLocked = bLocked;                          // 记下：refreshRoiButton 按它决定可用与提示
    m_strRoiLockWhy = bLocked ? strWhy : QString();       // 解锁时清掉原因，免得下次锁住前挂着旧话
    refreshRoiButton();                                   // 当场刷新按钮
}

// 20261031 ZJH 按正在框谁、有没有可框的、是否锁住刷新 ROI 按钮
void PreviewStrip::refreshRoiButton() {
    // 按钮上的字：正在框的那个（或缺省那个）的形状符号 + 「ROI」，同猫头鹰那颗按钮只是一个形状图标
    QString strKey = m_strRoiEditingKey.isEmpty() ? m_strRoiDefaultKey : m_strRoiEditingKey;
    QString strShape;  // 20261031 ZJH 要显示的形状
    QString strLabel;  // 20261031 ZJH 要显示的区域名
    // 20261031 ZJH 在可框区域里找这个键
    for (const RoiTool& tool : m_vecRoiTools) {
        if (tool.strKey == strKey) { strShape = tool.strShape; strLabel = tool.strLabel; break; }  // 20261031 ZJH 找到就取形状与名字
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

// 20261031 ZJH 显示一组数值框：形状变了才重建，否则只刷数
void PreviewStrip::setRoiFields(const QString& strShape, const QVariantMap& roi) {
    const QVector<RoiField> vecFields = roiFields(strShape, roi);  // 20261031 ZJH 这个形状对应的几个数
    if (vecFields.isEmpty()) {   // 多边形等：没有「几个数」可给人改
        clearRoiFields();        // 20261031 ZJH 没有可给人改的数：收起数值框
        return;                  // 20261031 ZJH 不再往下摆
    }
    // 20261031 ZJH 形状或个数变了
    if (strShape != m_strRoiNumShape || m_vecRoiNumSpins.size() != vecFields.size()) {
        // 形状变了：整排框重建（形状不变时只刷数，框不重建——用户正点着的那个框不能被换掉）
        for (QLabel* pLbl : m_vecRoiNumLabels) pLbl->deleteLater();
        for (QDoubleSpinBox* pSpin : m_vecRoiNumSpins) pSpin->deleteLater();  // 20261031 ZJH 旧的数值框延后删
        m_vecRoiNumLabels.clear();  // 20261031 ZJH 清掉标签表
        m_vecRoiNumSpins.clear();   // 20261031 ZJH 清掉数值框表
        auto* pNumsLayout = static_cast<QHBoxLayout*>(m_pRoiNums->layout());  // 20261031 ZJH 数值框容器的横排布局
        // 20261031 ZJH 每个数一对标签与框
        for (const RoiField& field : vecFields) {
            auto* pLbl = new QLabel(field.strLabel, m_pRoiNums);              // 20261031 ZJH 短名标签
            auto* pSpin = new QDoubleSpinBox(m_pRoiNums);                     // 20261031 ZJH 数值框
            pSpin->setRange(-1.0e6, 1.0e6);        // 坐标可以出图（框的一部分在图外），不钳在图内
            pSpin->setButtonSymbols(QAbstractSpinBox::NoButtons);   // 标题行挤，不要上下箭头
            pSpin->setKeyboardTracking(false);     // 敲完（回车 / 离开）才算数，不是每敲一位就挪一次框
            pSpin->setFixedWidth(pSpin->fontMetrics().horizontalAdvance(QStringLiteral("-99999.9")) + 12);  // 20261031 ZJH 定宽：放得下一个带一位小数的五位负数
            // 改完一个数：按同一形状把几个数换回 ROI，换得出（宽高 / 半径为正……）才发出去
            connect(pSpin, &QDoubleSpinBox::editingFinished, this, [this] {
                QVector<double> vecValues;  // 20261031 ZJH 按当前框里的数收集
                for (QDoubleSpinBox* p : m_vecRoiNumSpins) vecValues.push_back(p->value());  // 20261031 ZJH 逐个取值
                const QVariantMap roiNew = roiFromFields(m_strRoiNumShape, vecValues);       // 20261031 ZJH 按同一形状换回 ROI
                if (!roiNew.isEmpty()) emit roiFieldsEdited(roiNew);  // 20261031 ZJH 换得出才发
            });
            pNumsLayout->addWidget(pLbl);  // 20261031 ZJH 标签排进容器
            pNumsLayout->addWidget(pSpin);  // 20261031 ZJH 框排在标签后
            m_vecRoiNumLabels.push_back(pLbl);  // 20261031 ZJH 记下标签
            m_vecRoiNumSpins.push_back(pSpin);  // 20261031 ZJH 记下框
        }
        m_strRoiNumShape = strShape;            // 20261031 ZJH 记下按哪个形状摆的
    }
    // 20261031 ZJH 逐个刷数
    for (int i = 0; i < vecFields.size(); ++i) {
        QDoubleSpinBox* pSpin = m_vecRoiNumSpins[i];  // 20261031 ZJH 第 i 个框
        if (pSpin->hasFocus()) continue;   // 用户正在敲这一个：不拿手柄那边的值盖掉他敲到一半的数
        const QSignalBlocker blocker(pSpin);   // 程序化刷数不发 editingFinished
        pSpin->setDecimals(vecFields[i].nDecimals);   // 20261031 ZJH 小数位按字段定
        pSpin->setValue(vecFields[i].dValue);         // 20261031 ZJH 填数
    }
    yieldTitleRow();   // 20261012 ZJH Q5 评审 B-11：先藏让位，再露数值框
    m_pReadout->setVisible(false);   // 标题行挤：框的时候数值框顶替像素读数那一格
    m_pRoiNums->setVisible(true);    // 20261031 ZJH 露出数值框
}

// 20261031 ZJH 收起数值框，像素读数回来
void PreviewStrip::clearRoiFields() {
    m_pRoiNums->setVisible(false);  // 20261031 ZJH 藏起数值框
    m_pReadout->setVisible(true);   // 像素读数回来
    fitTitleRow();                  // 20261012 ZJH Q5 评审 B-11：不挤了（完成 / 取消也收了的话）就摆回切换器与取样 / 调优
}

// 20261031 ZJH 按标题行挤不挤摆切换器与取样、调优
void PreviewStrip::fitTitleRow() {
    // 20261012 ZJH 框选中（数值框或完成 / 取消露着）：挤——三样都让位
    const bool bCrowded = m_pRoiNums->isVisibleTo(this) || m_pBtnRoiAccept->isVisibleTo(this);
    if (bCrowded) {  // 20261031 ZJH 挤：让位
        yieldTitleRow();  // 20261031 ZJH 三样都藏
    } else {              // 20261031 ZJH 不挤：摆回
        m_pBtnTouch->setVisible(!m_bEditToolsHidden);   // 20261012 ZJH 取样 / 调优回来（可不可用由宿主 setTouchState 定）；20261021 ZJH Q17：装配节点工作区藏着
        m_pBtnTune->setVisible(!m_bEditToolsHidden);    // 20261031 ZJH 调优同取样
        m_pViewBar->setVisible(m_bViewBarWanted);  // 20261012 ZJH 有可切的图才露
    }
    refreshTitle();   // 20261012 ZJH 标题后缀按切换器露不露写
    invalidateTitleRow();   // 20261012 ZJH 内层两组的尺寸缓存当场作废
}

// 20261031 ZJH 让位：切换器、取样、调优都藏起
void PreviewStrip::yieldTitleRow() {
    m_pViewBar->setVisible(false);   // 20261012 ZJH 框选期间本来灰着、画面固定底图
    m_pBtnTouch->setVisible(false);  // 20261012 ZJH 框选期间用不了（与取样互斥）
    m_pBtnTune->setVisible(false);   // 20261031 ZJH 调优同取样
    invalidateTitleRow();            // 20261031 ZJH 外层尺寸缓存当场作废
}

// 20261031 ZJH 内层两组露藏之后，当场作废外层手里的尺寸缓存
void PreviewStrip::invalidateTitleRow() {
    // 20261012 ZJH 内层两组（框选工具、切换器）里的部件露 / 藏只作废内层自己的布局，外层标题行手里那份「这一组要多宽」的缓存要等内层
    // 处理完自己的布局请求才更新——外层先算就会拿「框选时的宽内层 + 刚露的切换器」撑一下窗口（实测框选收尾把 1600 的主窗口撑到 1670、不缩回）。
    // 当场 updateGeometry：外层缓存作废，下一次算就是此刻的真实宽度
    m_pRoiTools->updateGeometry();
    m_pViewBar->updateGeometry();  // 20261031 ZJH 切换器那组同样作废
}

// 20261031 ZJH 标题行各按钮按字宽给最小宽度，构造时调一次
void PreviewStrip::compactTitleButtons() {
    // 20261031 ZJH 切换器三颗、缩放、适应、完成、取消逐个处理
    for (QAbstractButton* pBtn : std::initializer_list<QAbstractButton*>{m_pBtnViewBase, m_pBtnViewInput, m_pBtnViewOutput, m_pBtnZoomOut, m_pBtnZoomIn,
                                                                         m_pBtnRoiFit, m_pBtnRoiAccept, m_pBtnRoiCancel}) {
        compactButton(pBtn);   // 20261012 ZJH 按字宽给最小宽度
    }
}

// 20261031 ZJH 冻结或解冻视图
void PreviewStrip::setFrozen(bool bFrozen) {
    m_pView->setFrozen(bFrozen);   // 20260916 ZJH 按钮已删，只剩视图这一份冻结态
}

// 20261031 ZJH 视图此刻是否冻住
bool PreviewStrip::frozen() const {
    return m_pView->frozen();  // 20261031 ZJH 问视图
}

// 20261031 ZJH 刷新标题：节点名，看的不是底图时补上是哪张
void PreviewStrip::refreshTitle() {
    QString strTitle = m_strNode.isEmpty() ? tr("预览") : tr("预览 · %1").arg(m_strNode);  // 20261031 ZJH 没有节点只写「预览」
    // 20260925 ZJH B5：看的不是底图时，标题写明是哪张——截图、口头描述时「我看的是哪张」不能靠记忆
    if (m_pViewBar && m_pViewBar->isVisibleTo(this)) {
        const ImageView view = currentImageView();  // 20261031 ZJH 此刻看的是哪张
        // 20261031 ZJH 看输入图且有名字：补输入图名
        if (view == ImageView::Input && !m_strInputName.isEmpty())
            strTitle += tr(" · 输入：%1").arg(m_strInputName);
        else if (view == ImageView::Output && m_pOutputBox->count() > 0)  // 20261031 ZJH 看输出图且下拉里有项：补输出图名并说明不画叠加
            strTitle += tr(" · 输出：%1（不画叠加）").arg(m_pOutputBox->currentText());
    }
    m_pTitle->setChipText(strTitle);   // 20260930 ZJH 走 ElidedChip：放不下就省略，全文进悬停提示
}

// 20260925 ZJH B5：只摆选项。选中项保持原样——宿主紧接着 setImageView 定（它知道用户想看哪张、这一轮有没有）
void PreviewStrip::setImageViews(const QString& strInputName, const QStringList& lstOutputs) {
    m_strInputName = strInputName;  // 20261031 ZJH 记下输入图名，标题后缀用
    m_pBtnViewInput->setVisible(!strInputName.isEmpty());  // 20261031 ZJH 有输入图名才露「输入」
    m_pBtnViewOutput->setVisible(!lstOutputs.isEmpty());   // 20261031 ZJH 有输出图才露「输出」
    {
        const QSignalBlocker blocker(m_pOutputBox);   // 重填下拉不算用户挑选
        const QString strPrev = m_pOutputBox->currentText();  // 20261031 ZJH 记下原来选的那张的名字
        m_pOutputBox->clear();                        // 20261031 ZJH 清空下拉
        m_pOutputBox->addItems(lstOutputs);                  // 20261031 ZJH 换成这一轮的输出图名
        const int nPrev = m_pOutputBox->findText(strPrev);   // 同一个节点再跑一轮：还停在刚才那张
        if (nPrev >= 0) m_pOutputBox->setCurrentIndex(nPrev);  // 20261031 ZJH 找得到就还停在那张
    }
    m_pOutputBox->setVisible(lstOutputs.size() > 1);           // 20261031 ZJH 多于一张才露下拉
    // 只有「底图」一颗可点的时候没有东西可切，整组收起，不占标题行
    // 20261012 ZJH Q5 评审 B-11：框选期间先记着不露（fitTitleRow 按挤不挤摆；里面刷标题）
    m_bViewBarWanted = !strInputName.isEmpty() || !lstOutputs.isEmpty();
    fitTitleRow();  // 20261031 ZJH 按挤不挤摆切换器，并刷新标题
}

// 20261031 ZJH 程序化选中看哪张图，不发选择信号
void PreviewStrip::setImageView(ImageView view, int nOutput) {
    // 选中的那颗若此刻不可见（这一轮没有那张图），落回「底图」——按钮组里不能选着一个看不见的按钮
    if (view == ImageView::Input && !m_pBtnViewInput->isVisibleTo(this)) view = ImageView::Base;
    if (view == ImageView::Output && !m_pBtnViewOutput->isVisibleTo(this)) view = ImageView::Base;  // 20261031 ZJH 输出按钮看不见同样落回底图
    // 20261031 ZJH 三选一取对应按钮
    QPushButton* pBtn = view == ImageView::Input ? m_pBtnViewInput : view == ImageView::Output ? m_pBtnViewOutput : m_pBtnViewBase;
    pBtn->setChecked(true);   // 程序化 setChecked 不触发 buttonClicked，也就不发 imageViewChosen
    // 20261031 ZJH 下标在范围内才改下拉
    if (nOutput >= 0 && nOutput < m_pOutputBox->count()) {
        const QSignalBlocker blocker(m_pOutputBox);  // 20261031 ZJH 改下拉不发信号
        m_pOutputBox->setCurrentIndex(nOutput);      // 20261031 ZJH 选中第 nOutput 张
    }
    m_pOutputBox->setEnabled(view == ImageView::Output && m_pViewBar->isEnabled());  // 20261031 ZJH 只有看输出且切换器可用时下拉才能点
    refreshTitle();  // 20261031 ZJH 标题后缀跟着改
}

// 20261031 ZJH 图上编辑会话期间整组置灰，结束再恢复
void PreviewStrip::setImageViewsEnabled(bool bEnabled) {
    m_pViewBar->setEnabled(bEnabled);  // 20261031 ZJH 切换器整组可用与否
    m_pOutputBox->setEnabled(bEnabled && currentImageView() == ImageView::Output);  // 20261031 ZJH 下拉还要看此刻是否在看输出
}

// 20261031 ZJH 此刻按下的是哪颗
PreviewStrip::ImageView PreviewStrip::currentImageView() const {
    if (m_pBtnViewInput->isChecked()) return ImageView::Input;  // 20261031 ZJH 输入
    if (m_pBtnViewOutput->isChecked()) return ImageView::Output;  // 20261031 ZJH 输出
    return ImageView::Base;  // 20261031 ZJH 其余为底图
}

// 20261031 ZJH 用户选了看哪张：刷标题并发出选择
void PreviewStrip::emitImageViewChosen() {
    refreshTitle();  // 20261031 ZJH 标题后缀跟着改
    emit imageViewChosen(currentImageView(), m_pOutputBox->currentIndex());  // 20261031 ZJH 带上看哪张与输出下拉的下标
}

// 20260907 ZJH SM Task 7：三态切换。Hidden 整条隐藏；Edit 全部控件现身；Inspect 只留标题+信息+一个「关闭」——
// 检视模式不许改形状/顶点数，也不许再画/加入/撤销/清空/完成，故这些控件与 Edit 共享同一批但按 bEdit 收放
void PreviewStrip::setRegionBarMode(RegionBarMode mode, const QString& strTitle) {
    const bool bEdit = mode == RegionBarMode::Edit;  // 20261031 ZJH 是不是编辑模式
    m_pRegionBar->setVisible(mode != RegionBarMode::Hidden);  // 20261031 ZJH 隐藏模式整条藏起
    m_pRegionTitle->setText(strTitle);                        // 20261031 ZJH 编辑条标题
    // 20261031 ZJH 形状下拉与各动作按钮只在编辑模式露
    for (QWidget* p : std::initializer_list<QWidget*>{m_pShapeBox, m_pBtnNewShape, m_pBtnAdd, m_pBtnErase, m_pBtnUndo, m_pBtnRestore, m_pBtnClear, m_pBtnFinish}) p->setVisible(bEdit);
    m_pVertexBox->setVisible(bEdit && regionShape() == QStringLiteral("polygon"));  // 20261031 ZJH 顶点数框：编辑模式且选多边形才露
    m_pBrushBox->setVisible(bEdit && regionShape() == QStringLiteral("freehand"));  // 20261031 ZJH 画笔框：编辑模式且选自由路径才露
    m_pBtnRegionCancel->setText(bEdit ? tr("取消") : tr("关闭"));                       // 20261031 ZJH 编辑模式写取消，检视模式写关闭
    if (mode == RegionBarMode::Hidden) m_pRegionInfo->clear();                      // 20261031 ZJH 收起时清掉信息文字
}

void PreviewStrip::setRegionInfo(const QString& strText) { m_pRegionInfo->setText(strText); }  // 20261031 ZJH 只改右侧信息文字

QString PreviewStrip::regionShape() const { return m_pShapeBox->currentData().toString(); }    // 20261031 ZJH 当前形状代码

int PreviewStrip::regionVertexCount() const { return m_pVertexBox->value(); }                  // 20261031 ZJH 多边形的顶点数
int PreviewStrip::regionBrushSize() const { return m_pBrushBox->value(); }   // 20260921 ZJH 自由路径的画笔直径（px）

// 20261102 ZJH 钉图 P1：调机图条露不露（宿主启用后常驻）
void PreviewStrip::setSetupBarEnabled(bool bEnabled) {
    m_pSetupBar->setVisible(bEnabled);   // 20261102 ZJH 露面 / 藏起
}

// 20261102 ZJH 钉图 P1：摆芯片与四颗按钮
void PreviewStrip::setSetupBarState(const SetupBarState& state) {
    m_pSetupChip->setChipText(state.strChip);                     // 20261102 ZJH 芯片字（省略时全文留着）
    m_pSetupChip->setToolTip(state.strTip.isEmpty() ? state.strChip : state.strTip);   // 20261102 ZJH 悬停：全路径 / 原因全文（没给就是芯片全文）
    // 20261102 ZJH 有问题挂警示图标，正常挂图像图标（P3 视觉体系：不拿 ⚠ 这类字当图标）
    m_pSetupChip->setChipIcon(QString::fromLatin1(state.bProblem ? icons::kAlarm : icons::kImage), state.bProblem ? IconTone::Warn : IconTone::Dim);
    m_pBtnSetupPrev->setEnabled(state.bCanStep);                  // 20261102 ZJH 上一张
    m_pBtnSetupNext->setEnabled(state.bCanStep);                  // 20261102 ZJH 下一张
    // 20261102 ZJH 翻图键的悬停：能翻说往哪翻，灰着说为什么
    m_pBtnSetupPrev->setToolTip(state.bCanStep ? tr("调机图换成同一文件夹里的上一张（到头回到最后一张），换完在新图上整条跑一遍") : state.strStepTip);
    m_pBtnSetupNext->setToolTip(state.bCanStep ? tr("调机图换成同一文件夹里的下一张（到头回到第一张），换完在新图上整条跑一遍") : state.strStepTip);
    m_pBtnSetupOpen->setEnabled(state.bCanOpen);                  // 20261102 ZJH 从文件打开
    m_pBtnSetupLatest->setEnabled(state.bCanLatest);              // 20261102 ZJH 用最新一帧
    // 20261102 ZJH 它的悬停：能用说会做什么，灰着说为什么（Qt 对禁用部件照样弹提示）
    m_pBtnSetupLatest->setToolTip(state.bCanLatest ? tr("把这个工位此刻最新的一帧钉成调机图（存进配方资产），换完在新图上整条跑一遍") : state.strLatestTip);
}

// 20261111 ZJH S4b：灌入「看第几个」的选项并选中一项，空表时收起（同窗口顶栏 NodeSetupBar::setInstanceChoices）
void PreviewStrip::setInstanceChoices(const QStringList& lstLabels, int nCurrent) {
    const QSignalBlocker blocker(m_pInstPick);   // 程序设值：清表、灌表、设选中都不发信号
    m_pInstPick->clear();                        // 20261111 ZJH 清掉旧选项
    m_pInstPick->addItems(lstLabels);            // 20261111 ZJH 灌入新的选项文字
    if (nCurrent >= 0 && nCurrent < lstLabels.size()) m_pInstPick->setCurrentIndex(nCurrent);   // 20261111 ZJH 下标在范围内才设选中，越界保持缺省
    m_pInstPick->setVisible(!lstLabels.isEmpty());   // 20261111 ZJH 空 = 选中的工具不是逐个的 / 还没有实例：收起
}

QString PreviewStrip::setupChipText() const { return m_pSetupChip->chipText(); }   // 20261102 ZJH 芯片全文
QString PreviewStrip::setupChipTip() const { return m_pSetupChip->toolTip(); }     // 20261102 ZJH 芯片悬停
bool PreviewStrip::setupBarShown() const { return !m_pSetupBar->isHidden(); }      // 20261102 ZJH 条露着（不看父窗口露没露）

}
