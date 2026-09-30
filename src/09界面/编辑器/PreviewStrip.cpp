#include "PreviewStrip.h"

#include "CheckItemRows.h"
#include "ElidedChip.h"   // 20260925 ZJH 摘要行会让路（见头文件 m_pSummary 的注释）
#include "HalconView.h"

#include <QAbstractButton>   // 20260925 ZJH B5：QButtonGroup::buttonClicked 的形参类型
#include <QButtonGroup>      // 20260925 ZJH B5：「底图 | 输入 | 输出」三颗互斥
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
    pViewLayout->setContentsMargins(8, 0, 0, 0);   // 与标题隔开一点
    pViewLayout->setSpacing(2);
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

    // ---- 20260930 ZJH 框选条：标题行与图像之间（用户 09-30 在截图上用红框标的位置）----
    // 缺省隐藏：只有调机态主界面那份预览条（FlowEditController）调 setRoiBarEnabled(true) 才出来并常驻；
    // 模板设置窗口那份从不启用，版面与行为一个字都不变
    m_pRoiBar = new QWidget(this);
    auto* pRoiLayout = new QHBoxLayout(m_pRoiBar);
    pRoiLayout->setContentsMargins(0, 0, 0, 0);
    pRoiLayout->setSpacing(4);
    auto* pRoiTitle = new QLabel(tr("框选"), m_pRoiBar);   // 行首的名字：告诉用户这一排是干什么的
    pRoiTitle->setToolTip(tr("点一个区域参数，直接在这张图上拖出它的框；拖好点「确定」写进参数（当场生效），「取消」不改"));
    pRoiLayout->addWidget(pRoiTitle, 0, Qt::AlignVCenter);
    m_pRoiToolLayout = new QHBoxLayout();   // 参数按钮那一段：setRoiTools 整段重建
    m_pRoiToolLayout->setContentsMargins(0, 0, 0, 0);
    m_pRoiToolLayout->setSpacing(4);
    pRoiLayout->addLayout(m_pRoiToolLayout);
    m_pRoiEmpty = new QLabel(tr("（这个节点没有要框的区域）"), m_pRoiBar);   // 没有按钮时顶位，框选条不塌、版面不跳
    m_pRoiEmpty->setEnabled(false);   // 灰字：只是说明，不是可点的东西
    pRoiLayout->addWidget(m_pRoiEmpty, 0, Qt::AlignVCenter);
    // 操作提示：吃掉中间的伸缩空间，长了就省略（不撑宽调机态中央列，理由同标题行）
    m_pRoiHint = new ElidedChip(m_pRoiBar);
    m_pRoiHint->setTextFormat(Qt::PlainText);
    pRoiLayout->addWidget(m_pRoiHint, 1);
    m_pBtnRoiAccept = new QPushButton(tr("确定"), m_pRoiBar);
    m_pBtnRoiAccept->setToolTip(tr("把框好的区域写进参数，当场生效"));
    m_pBtnRoiAccept->setVisible(false);   // 只在框的时候出现
    connect(m_pBtnRoiAccept, &QPushButton::clicked, this, &PreviewStrip::roiAccept);   // 与标题行那颗同一个信号：收尾统一由宿主做
    pRoiLayout->addWidget(m_pBtnRoiAccept, 0, Qt::AlignVCenter);
    m_pBtnRoiCancel = new QPushButton(tr("取消"), m_pRoiBar);
    m_pBtnRoiCancel->setToolTip(tr("不改，丢掉这次框的"));
    m_pBtnRoiCancel->setVisible(false);
    connect(m_pBtnRoiCancel, &QPushButton::clicked, this, &PreviewStrip::roiCancel);
    pRoiLayout->addWidget(m_pBtnRoiCancel, 0, Qt::AlignVCenter);
    m_pBtnRoiFit = new QPushButton(tr("适应窗口"), m_pRoiBar);
    m_pBtnRoiFit->setToolTip(tr("整幅图放回视野正中（同双击图像）"));
    m_pBtnRoiFit->setFocusPolicy(Qt::NoFocus);   // 不抢焦点：属性面板里正在敲的数字不能被它打断
    // m_pView 还没建，按下时才取——lambda 里读成员，不在这里捕获一个空指针
    connect(m_pBtnRoiFit, &QPushButton::clicked, this, [this] { if (m_pView) m_pView->fitToWindow(); });
    pRoiLayout->addWidget(m_pBtnRoiFit, 0, Qt::AlignVCenter);
    m_pRoiBar->setVisible(false);
    pLayout->addWidget(m_pRoiBar, 0);

    // 20260907 ZJH SM P2：区域编辑条。放在视图上方而不是下方——用户的视线在图上，按钮在图的上沿离手近；缺省隐藏，不占高度
    m_pRegionBar = new QWidget(this);
    auto* pBar = new QHBoxLayout(m_pRegionBar);
    pBar->setContentsMargins(0, 0, 0, 0);
    pBar->setSpacing(6);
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
        m_pBtnRoiAccept->setVisible(bVisible);
        m_pBtnRoiCancel->setVisible(bVisible);
        // 收尾（bVisible 假）时一并清掉「正在框谁」：宿主可能是被取消 / 换工位这些路径收掉的，不一定会再调 setRoiToolEditing
        if (!bVisible) setRoiToolEditing(QString());
        return;
    }
    m_pBtnAccept->setVisible(bVisible);
    m_pBtnCancel->setVisible(bVisible);
}

void PreviewStrip::setRoiBarEnabled(bool bEnabled) {
    m_bRoiBarEnabled = bEnabled;   // 记下：此后确定 / 取消由框选条出（见 setRoiButtonsVisible）
    m_pRoiBar->setVisible(bEnabled);
}

void PreviewStrip::setRoiTools(const QVector<RoiTool>& vecTools) {
    // 旧按钮整段拆掉重建：一个节点的 ROI 参数就两三个，重建的代价可以忽略，比逐个比对增删简单可靠
    for (QPushButton* pBtn : m_vecRoiToolBtns) {
        m_pRoiToolLayout->removeWidget(pBtn);
        pBtn->deleteLater();   // 可能正处在它自己的 clicked 回调里（点它 → 宿主切形状 → 重给一组），不能当场 delete
    }
    m_vecRoiToolBtns.clear();
    m_vecRoiTools = vecTools;
    // 形状 → 按钮前的符号与说明。都是 CJK 字体里常备的几何符号，缺字时也只是少个符号，名字照样在
    const auto shapeGlyph = [](const QString& strShape) -> QString {
        if (strShape == QStringLiteral("rect2"))   return QStringLiteral("◇");   // 旋转矩形
        if (strShape == QStringLiteral("circle"))  return QStringLiteral("○");   // 圆
        if (strShape == QStringLiteral("ellipse")) return QStringLiteral("◯");   // 椭圆
        if (strShape == QStringLiteral("annulus")) return QStringLiteral("◎");   // 圆环
        if (strShape == QStringLiteral("polygon")) return QStringLiteral("△");   // 多边形
        return QStringLiteral("□");                                              // rect1（与图像轴平行的矩形）与未知形状
    };
    const auto shapeName = [this](const QString& strShape) -> QString {
        if (strShape == QStringLiteral("rect2"))   return tr("旋转矩形");
        if (strShape == QStringLiteral("circle"))  return tr("圆");
        if (strShape == QStringLiteral("ellipse")) return tr("椭圆");
        if (strShape == QStringLiteral("annulus")) return tr("圆环");
        if (strShape == QStringLiteral("polygon")) return tr("多边形");
        return tr("矩形");
    };
    for (const RoiTool& tool : vecTools) {
        auto* pBtn = new QPushButton(shapeGlyph(tool.strShape) + QLatin1Char(' ') + tool.strLabel, m_pRoiBar);
        pBtn->setCheckable(true);                // 正在框它时按下去，一眼看出框的是哪个参数
        pBtn->setFocusPolicy(Qt::NoFocus);       // 同「适应窗口」：不抢属性面板的焦点
        pBtn->setToolTip(tool.bActive
                             ? tr("在图上框「%1」（%2）").arg(tool.strLabel, shapeName(tool.strShape))
                             : tr("换成%1再框「%2」——节点的区域形状会跟着切过去").arg(shapeName(tool.strShape), tool.strLabel));
        const QString strKey = tool.strKey;
        // 用户点的：发出去让宿主开始框。程序化 setChecked 不发 clicked，refreshRoiToolStates 改勾选不会绕回这里
        connect(pBtn, &QPushButton::clicked, this, [this, strKey] {
            emit roiToolClicked(strKey);
            // 可勾选按钮被点时 Qt 已经先翻了它的勾——宿主没真开始框（被闸挡下 / 开窗失败）时要按「正在框谁」摆回去
            refreshRoiToolStates();
        });
        m_pRoiToolLayout->addWidget(pBtn, 0, Qt::AlignVCenter);
        m_vecRoiToolBtns.push_back(pBtn);
    }
    m_pRoiEmpty->setVisible(vecTools.isEmpty());   // 没有可框的参数：说一句，条子本身留着
    // 正在框的那个参数不在新的一组里（换了节点）：「正在框」作废——宿主那边此时也已经把编辑收掉了
    bool bStillThere = false;
    for (const RoiTool& tool : vecTools) bStillThere = bStillThere || tool.strKey == m_strRoiEditingKey;
    if (!bStillThere) m_strRoiEditingKey.clear();
    refreshRoiToolStates();
}

void PreviewStrip::setRoiToolEditing(const QString& strKey) {
    m_strRoiEditingKey = strKey;
    // 框的时候说一句怎么操作；收尾清空。说的是用户手上的动作，不讲内部机制
    m_pRoiHint->setChipText(strKey.isEmpty() ? QString()
                                             : tr("拖框的边角改大小、拖中间挪位置；好了点「确定」写进参数，「取消」不改"));
    refreshRoiToolStates();
}

void PreviewStrip::refreshRoiToolStates() {
    const bool bEditing = !m_strRoiEditingKey.isEmpty();   // 此刻有没有正在框的
    for (int i = 0; i < m_vecRoiToolBtns.size() && i < m_vecRoiTools.size(); ++i) {
        QPushButton* pBtn = m_vecRoiToolBtns[i];
        const bool bThis = (m_vecRoiTools[i].strKey == m_strRoiEditingKey);   // 正在框的就是它
        pBtn->setChecked(bThis);
        // 框的时候别的按钮置灰：同时只能框一个，先「确定」或「取消」再换（宿主那边也有同样的闸）
        pBtn->setEnabled(!bEditing || bThis);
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
    m_pViewBar->setVisible(!strInputName.isEmpty() || !lstOutputs.isEmpty());
    refreshTitle();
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
