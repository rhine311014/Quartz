// 20261019 ZJH Q14a：见 UiDesignerPage.h 头注
#include "UiDesignerPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "UiCatalog.h"         // 20261019 ZJH 控件库按种类表列
#include "UiDesignCanvas.h"    // 20261019 ZJH 工作区
#include "UiPropertyPanel.h"   // 20261019 ZJH 属性面板
#include "ElidedChip.h"        // 20261019 ZJH 状态行（运行时文字一律省略，不顶宽窗口）
#include "Theme.h"
#include "ButtonTone.h"        // 20261028 ZJH P3-e（审核 V9）：「删除」危险语气
#include "IconNames.h"         // 20261028 ZJH P3-b：新建视图按钮的图标名
#include "Icons.h"             // 20261028 ZJH P3-b：themedIcon
#include "WheelGuard.h"        // 20261019 ZJH 网格大小数值框没焦点不吃滚轮
#include "UiI18n.h"            // 20261019 ZJH Q14g：导出 / 导入 .ts
#include "I18n.h"              // 20261019 ZJH Q14g：语言代码
#include "Paths.h"             // 20261019 ZJH Q14g：导出时缺省放 recipes 根

#include <QDir>                // 20261019 ZJH Q14g：缺省文件名、路径给人看
#include <QFile>               // 20261019 ZJH Q14g：读 .ts
#include <QFileDialog>         // 20261019 ZJH Q14g：选 .ts
#include <QSaveFile>           // 20261019 ZJH Q14g：原子写 .ts
#include <QScrollArea>         // 20261019 ZJH Q14g：100% 时工作区比窗口大，套滚动区

#include <QCheckBox>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QSplitter>
#include <QStyle>
#include <QTabBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtMath>              // 20261028 ZJH P3-z：qCeil（控件库小图标按缩放比算物理像素）

#include <utility>   // 20261019 ZJH std::exchange（改名框先摘再藏）

namespace quartz::ui {

namespace {

// 20261019 ZJH 控件库：拖出去的是种类键（kUiKindMime），工作区认它
class UiLibraryTree : public QTreeWidget {
public:
    using QTreeWidget::QTreeWidget;   // 20261019 ZJH 沿用基类构造

protected:
    QStringList mimeTypes() const override { return {QLatin1String(kUiKindMime)}; }   // 20261019 ZJH 只出这一种 MIME
    QMimeData* mimeData(const QList<QTreeWidgetItem*>& lstItems) const override {   // 20261019 ZJH 拖出去的数据：种类键
        auto* pMime = new QMimeData;   // 20261019 ZJH 交给拖放系统（它负责删）
        if (!lstItems.isEmpty()) pMime->setData(QLatin1String(kUiKindMime), lstItems.first()->data(0, Qt::UserRole).toString().toUtf8());   // 20261019 ZJH 第一项的种类键（UTF-8）
        return pMime;   // 20261019 ZJH 交出去
    }
};

// 20261019 ZJH 工具条上的竖分隔线
QFrame* vline(QWidget* pParent) {
    auto* pLine = new QFrame(pParent);   // 20261019 ZJH 竖线
    pLine->setFrameShape(QFrame::VLine);   // 20261019 ZJH 形状：竖线
    pLine->setFrameShadow(QFrame::Sunken);   // 20261019 ZJH 凹陷样式
    return pLine;   // 20261019 ZJH 交出去
}

}   // 20261028 ZJH namespace

// 20261019 ZJH 控件库的小图标：按类目着色的圆角方块 + 显示名第一个字（不另带图片资源）
// 20261028 ZJH P3-z（设计 §2，审核 V15 高分屏糊图）：原来建 18×18 的 1 倍位图，150% 屏上被放大发糊——改按 dDpr 建物理像素位图并记下缩放比，
// 下面仍按 18×18 的逻辑坐标画。挪出匿名命名空间、头文件里声明，用例直接调
QIcon uiKindLibraryIcon(const UiKindSpec& k, qreal dDpr) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261019 ZJH 主题令牌
    QColor col = t.colorPrimary;   // 20261019 ZJH 运行面板
    if (k.eCategory == UiCategory::DataViz) col = t.colorAccent;   // 20261019 ZJH 数据可视化
    else if (k.eCategory == UiCategory::Interact) col = t.colorOk;   // 20261019 ZJH 交互
    else if (k.eCategory == UiCategory::Style) col = t.colorTextDim;   // 20261019 ZJH 样式
    else if (k.eCategory == UiCategory::System) col = t.colorNodeJudge;   // 20261019 ZJH Q14b：系统（橙，与另外四类都分得开）
    else if (k.eCategory == UiCategory::ViewSelect) col = t.colorNodeCode;   // 20261019 ZJH Q14d：视图选择
    const qreal dScale = dDpr > 0.0 ? dDpr : 1.0;   // 20261028 ZJH 缩放比非法时按 1 倍
    QPixmap pm(qCeil(18 * dScale), qCeil(18 * dScale));   // 20261019 ZJH 18 × 18 的小图（20261028 ZJH P3-z：物理像素 = 逻辑 18 × 缩放比）
    pm.setDevicePixelRatio(dScale);   // 20261028 ZJH 记下缩放比：树按逻辑尺寸摆，画家按逻辑坐标画
    pm.fill(Qt::transparent);   // 20261019 ZJH 透明底
    QPainter p(&pm);   // 20261019 ZJH 画在小图上
    p.setRenderHint(QPainter::Antialiasing, true);   // 20261019 ZJH 圆角抗锯齿
    p.setBrush(col);   // 20261019 ZJH 类目色填充
    p.setPen(Qt::NoPen);   // 20261019 ZJH 不描边
    p.drawRoundedRect(QRectF(1, 1, 16, 16), t.nRadiusSm, t.nRadiusSm);   // 20261019 ZJH 圆角方块（20261028 ZJH P3-i：圆角取令牌「小」档，原 4）
    p.setPen(t.colorOnAccent);   // 20261019 ZJH 字用主色上的字色
    QFont f(t.strFontFamily, 8);   // 20261019 ZJH 主题字体 8 号
    f.setBold(true);   // 20261019 ZJH 加粗
    p.setFont(f);   // 20261019 ZJH 用这个字体
    p.drawText(QRectF(1, 1, 16, 16), Qt::AlignCenter, uiKindTitle(k.strKind).left(1));   // 20261019 ZJH 显示名第一个字
    p.end();   // 20261028 ZJH 先收画家再交位图（位图带着活动画家被复制时 Qt 会警告）
    return QIcon(pm);   // 20261019 ZJH 返回图标
}

// 20261019 ZJH 建页（见头文件）
UiDesignerPage::UiDesignerPage(QWidget* pParent) : QWidget(pParent) {
    auto* pRoot = new QVBoxLayout(this);   // 20261019 ZJH 整页竖排：工具条 / 主体
    pRoot->setContentsMargins(uniformMargins(uiTokens().nSpace1));   // 20261019 ZJH 四周留 4 px（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(4, 4, 4, 4)）
    pRoot->setSpacing(uiTokens().nSpace1);   // 20261019 ZJH 行距 4 px（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)）
    // ---------------------------------------------------------------- 工具条
    auto* pBar = new QHBoxLayout();
    pBar->setSpacing(uiTokens().nSpace1);   // 20261019 ZJH 按钮间距 4 px（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)）
    const auto mkBtn = [this, pBar](const QString& strText, const QString& strTip) {   // 20261019 ZJH 建一颗工具按钮并放进工具条
        auto* pBtn = new QToolButton(this);   // 20261019 ZJH 工具按钮（不用 QPushButton：Fusion 下它有 80 px 下限，一排十几颗会把窗口撑宽）
        pBtn->setText(strText);   // 20261019 ZJH 按钮字
        pBtn->setToolTip(strTip);   // 20261019 ZJH 悬停说明
        pBar->addWidget(pBtn);   // 20261019 ZJH 放进工具条
        return pBtn;   // 20261019 ZJH 交出去
    };
    m_pBtnUndo = mkBtn(tr("撤销"), tr("撤销上一步（Ctrl+Z）"));   // 20261019 ZJH 撤销
    m_pBtnRedo = mkBtn(tr("重做"), tr("重做（Ctrl+Y）"));   // 20261019 ZJH 重做
    pBar->addWidget(vline(this));   // 20261019 ZJH 分隔
    m_pBtnCut = mkBtn(tr("剪切"), tr("剪切选中的控件（Ctrl+X）"));   // 20261019 ZJH 剪切
    m_pBtnCopy = mkBtn(tr("复制"), tr("复制选中的控件（Ctrl+C）"));   // 20261019 ZJH 复制
    m_pBtnPaste = mkBtn(tr("粘贴"), tr("粘贴到当前视图，比上一次错开一格（Ctrl+V）"));   // 20261019 ZJH 粘贴
    m_pBtnDelete = mkBtn(tr("删除"), tr("删除选中的控件（Del）"));   // 20261019 ZJH 删除
    setButtonTone(m_pBtnDelete, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删控件不可轻点——红字（悬停红底白字）
    pBar->addWidget(vline(this));   // 20261019 ZJH 分隔
    m_pChkGrid = new QCheckBox(tr("显示网格"), this);   // 20261019 ZJH 显示网格
    m_pChkSnap = new QCheckBox(tr("吸附网格"), this);   // 20261019 ZJH 吸附网格
    m_pChkSnap->setToolTip(tr("拖动、改大小时吸到网格上；方向键照旧按 1 像素挪（Shift + 方向键挪一格）"));   // 20261019 ZJH 吸附的说明
    pBar->addWidget(m_pChkGrid);   // 20261019 ZJH 放进工具条
    pBar->addWidget(m_pChkSnap);   // 20261019 ZJH 放进工具条
    pBar->addWidget(new QLabel(tr("网格"), this));   // 20261019 ZJH 网格大小的标签
    m_pSpinGrid = new QSpinBox(this);   // 20261019 ZJH 网格大小
    m_pSpinGrid->setRange(kUiGridMin, kUiGridMax);   // 20261019 ZJH 4–100
    m_pSpinGrid->setSuffix(QStringLiteral(" px"));   // 20261019 ZJH 单位 px
    m_pSpinGrid->setKeyboardTracking(false);   // 20261019 ZJH 打完再生效
    m_pSpinGrid->setFocusPolicy(Qt::StrongFocus);   // 20261019 ZJH 点进去才吃滚轮
    m_pSpinGrid->installEventFilter(new WheelGuard(m_pSpinGrid));   // 20261019 ZJH 没焦点不吃滚轮
    pBar->addWidget(m_pSpinGrid);   // 20261019 ZJH 放进工具条
    pBar->addWidget(vline(this));   // 20261019 ZJH 分隔
    m_pBtnAlign = mkBtn(tr("对齐"), tr("群组对齐：以最后选中的控件为准（至少选两个）"));   // 20261019 ZJH 对齐 ▾
    m_pBtnAlign->setPopupMode(QToolButton::InstantPopup);   // 20261019 ZJH 点一下就弹菜单
    auto* pAlignMenu = new QMenu(m_pBtnAlign);   // 20261019 ZJH 对齐菜单
    const QVector<QPair<QString, UiAlign>> vecAlign = {{tr("左对齐"), UiAlign::Left}, {tr("水平居中"), UiAlign::HCenter}, {tr("右对齐"), UiAlign::Right},   // 20261019 ZJH 六种：左 / 水平居中 / 右
                                                       {tr("顶对齐"), UiAlign::Top}, {tr("垂直居中"), UiAlign::VCenter}, {tr("底对齐"), UiAlign::Bottom}};   // 20261019 ZJH 顶 / 垂直居中 / 底
    for (const auto& pr : vecAlign) {   // 20261019 ZJH 逐项加进菜单
        const UiAlign e = pr.second;   // 20261019 ZJH 这一项的对齐方式
        connect(pAlignMenu->addAction(pr.first), &QAction::triggered, this, [this, e] { align(e); });   // 20261019 ZJH 点了就对齐
    }
    // 20261110 ZJH S2（用户 11-10「纯拖动不方便」）：再补四项——等宽 / 等高以最后选中的为准，等距两端不动。没有图标（这个菜单原来的六项也没有）
    pAlignMenu->addSeparator();   // 20261110 ZJH 与六种对齐隔开
    const QVector<QPair<QString, UiArrange>> vecArrange = {{tr("等宽"), UiArrange::SameWidth}, {tr("等高"), UiArrange::SameHeight},   // 20261110 ZJH 等宽 / 等高
                                                           {tr("横向等距"), UiArrange::HSpace}, {tr("纵向等距"), UiArrange::VSpace}};   // 20261110 ZJH 横向 / 纵向等距
    for (const auto& pr : vecArrange) {   // 20261110 ZJH 逐项加进菜单
        const UiArrange e = pr.second;   // 20261110 ZJH 这一项的排法
        QAction* pAct = pAlignMenu->addAction(pr.first);   // 20261110 ZJH 菜单项
        connect(pAct, &QAction::triggered, this, [this, e] { arrange(e); });   // 20261110 ZJH 点了就排
        const bool bSpace = (e == UiArrange::HSpace || e == UiArrange::VSpace);   // 20261110 ZJH 是不是等距
        pAct->setToolTip(bSpace ? tr("两端的不动，中间的挪到间隔相等（至少选三个）") : tr("以最后选中的控件为准（至少选两个）"));   // 20261110 ZJH 悬停说明
        (bSpace ? m_vecActSpace : m_vecActSameSize) << pAct;   // 20261110 ZJH 记下（syncToolbar 按选中个数开关）
    }
    pAlignMenu->setToolTipsVisible(true);   // 20261110 ZJH 菜单项的悬停说明要露出来
    m_pBtnAlign->setMenu(pAlignMenu);   // 20261019 ZJH 挂上菜单
    m_pBtnZ = mkBtn(tr("层次"), tr("改重叠顺序（右键菜单也有）"));   // 20261019 ZJH 层次 ▾
    m_pBtnZ->setPopupMode(QToolButton::InstantPopup);   // 20261019 ZJH 点一下就弹菜单
    auto* pZMenu = new QMenu(m_pBtnZ);   // 20261019 ZJH 层次菜单
    const QVector<QPair<QString, UiZOrder>> vecZ = {{tr("上移一层"), UiZOrder::Raise}, {tr("下移一层"), UiZOrder::Lower},   // 20261019 ZJH 上移一层 / 下移一层
                                                    {tr("置于顶层"), UiZOrder::Front}, {tr("置于底层"), UiZOrder::Back}};   // 20261019 ZJH 置于顶层 / 置于底层
    for (const auto& pr : vecZ) {   // 20261019 ZJH 逐项加进菜单
        const UiZOrder e = pr.second;   // 20261019 ZJH 这一项的层次操作
        connect(pZMenu->addAction(pr.first), &QAction::triggered, this, [this, e] { zOrder(e); });   // 20261019 ZJH 点了就改层次
    }
    m_pBtnZ->setMenu(pZMenu);   // 20261019 ZJH 挂上菜单
    // 20261110 ZJH S3（用户 11-10「界面没有对齐」）：一键整理——不用选中，对当前视图全部控件
    m_pBtnTidy = mkBtn(tr("整理"), tr("一键整理当前视图：差几像素的边拉齐成一条线，相邻的小缝 / 小重叠收成 4 px，靠近工作区边的贴上去（可撤销）"));
    pBar->addWidget(vline(this));   // 20261019 ZJH 分隔
    m_pBtnFactory = mkBtn(tr("恢复出厂"), tr("把当前视图换成出厂布局（可撤销）"));   // 20261019 ZJH 恢复出厂
    pBar->addWidget(vline(this));   // 20261019 ZJH 分隔
    m_pBtnZoom = mkBtn(tr("100%"), tr("按设计像素 1:1 显示（放不下出滚动条）；再点回到适应窗口（工作区里按 Ctrl+0 也行）"));   // 20261019 ZJH Q14g（R8）：缩放档位
    m_pBtnZoom->setCheckable(true);   // 20261019 ZJH 按下 = 100%
    m_pBtnExportTr = mkBtn(tr("导出翻译…"), tr("把界面上写的文字导出成 Qt 的翻译文件（.ts），可用 Qt Linguist 翻"));   // 20261019 ZJH Q14g（R5）
    m_pBtnImportTr = mkBtn(tr("导入翻译…"), tr("读回翻好的 .ts，按对号写进界面（可撤销）"));   // 20261019 ZJH Q14g（R5）
    pBar->addStretch(1);   // 20261019 ZJH 把「完成」推到最右
    m_pBtnFinish = new QPushButton(tr("完成"), this);   // 20261019 ZJH 完成
    m_pBtnFinish->setProperty("primary", true);   // 20261019 ZJH 主按钮样式（QSS QPushButton[primary="true"]）
    m_pBtnFinish->setToolTip(tr("回到工作台；改动已随改随存，回生产态看实际效果"));   // 20261019 ZJH 悬停说明
    pBar->addWidget(m_pBtnFinish);   // 20261019 ZJH 放进工具条
    pRoot->addLayout(pBar);   // 20261019 ZJH 工具条放进整页

    // ---------------------------------------------------------------- 左栏 + 右边
    auto* pBody = new QHBoxLayout();
    pBody->setSpacing(uiTokens().nSpace2);   // 20261019 ZJH 左右两栏间距（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)）
    auto* pLeft = new QSplitter(Qt::Vertical, this);   // 20261019 ZJH 左栏上下两块可拖分界（MERLIC 左上控件库、左下属性）
    pLeft->setMinimumWidth(220);   // 20261019 ZJH 左栏最窄
    pLeft->setMaximumWidth(320);   // 20261019 ZJH 左栏最宽
    auto* pLibBox = new QWidget(pLeft);   // 20261019 ZJH 控件库那一块
    auto* pLibLay = new QVBoxLayout(pLibBox);   // 20261019 ZJH 标题 + 树
    pLibLay->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    auto* pLibTitle = new QLabel(tr("小组件库"), pLibBox);   // 20261019 ZJH 「小组件库」
    pLibTitle->setObjectName(QStringLiteral("title"));   // 20261019 ZJH 标题样式（QSS QLabel#title）
    pLibLay->addWidget(pLibTitle);   // 20261019 ZJH 放进去
    m_pLibrary = new UiLibraryTree(pLibBox);   // 20261019 ZJH 控件库树（拖出去带种类键）
    m_pLibrary->setHeaderHidden(true);   // 20261019 ZJH 不要表头
    m_pLibrary->setDragEnabled(true);   // 20261019 ZJH 能拖
    m_pLibrary->setDragDropMode(QAbstractItemView::DragOnly);   // 20261019 ZJH 只拖出、不接受拖入
    m_pLibrary->setIndentation(12);   // 20261019 ZJH 缩进
    pLibLay->addWidget(m_pLibrary, 1);   // 20261019 ZJH 吃满剩下的高
    auto* pPropBox = new QWidget(pLeft);   // 20261019 ZJH 属性那一块
    auto* pPropLay = new QVBoxLayout(pPropBox);   // 20261019 ZJH 标题 + 属性面板
    pPropLay->setContentsMargins(0, 0, 0, 0);   // 20261019 ZJH 不留边
    auto* pPropTitle = new QLabel(tr("属性"), pPropBox);   // 20261019 ZJH 「属性」
    pPropTitle->setObjectName(QStringLiteral("title"));   // 20261019 ZJH 标题样式
    pPropLay->addWidget(pPropTitle);   // 20261019 ZJH 放进去
    m_pProps = new UiPropertyPanel(pPropBox);   // 20261019 ZJH 属性面板
    pPropLay->addWidget(m_pProps, 1);   // 20261019 ZJH 吃满剩下的高
    pLeft->addWidget(pLibBox);   // 20261019 ZJH 上半：控件库
    pLeft->addWidget(pPropBox);   // 20261019 ZJH 下半：属性
    pLeft->setStretchFactor(0, 2);   // 20261019 ZJH 上下 2 : 3
    pLeft->setStretchFactor(1, 3);   // 20261019 ZJH 下半多给一点（属性行多）
    pBody->addWidget(pLeft);   // 20261019 ZJH 左栏放进主体
    auto* pRight = new QVBoxLayout();   // 20261019 ZJH 右边竖排：页签 / 工作区 / 状态行
    pRight->setSpacing(uiTokens().nSpace1);   // 20261019 ZJH 行距 2 px（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)）
    auto* pTabRow = new QHBoxLayout();   // 20261019 ZJH 页签行
    m_pTabs = new QTabBar(this);   // 20261019 ZJH 视图页签
    m_pTabs->setTabsClosable(true);   // 20261019 ZJH 新视图带关闭叉（主视图的叉在 syncTabs 里拿掉）
    m_pTabs->setExpanding(false);   // 20261019 ZJH 页签按内容宽
    m_pTabs->setElideMode(Qt::ElideRight);   // 20261019 ZJH 名字太长从右边省略
    m_pTabs->setUsesScrollButtons(true);   // 20261019 ZJH 视图多了出滚动箭头，不顶宽
    pTabRow->addWidget(m_pTabs);   // 20261019 ZJH 页签按内容宽（不拉伸）：「+」紧跟在最后一个页签后面（MERLIC 同）；页签多了出滚动箭头
    m_pBtnAddView = new QToolButton(this);   // 20261019 ZJH 「+」
    m_pBtnAddView->setIcon(themedIcon(QString::fromLatin1(icons::kAdd)));   // 20261028 ZJH P3-b：加号图标（原「+」字）
    m_pBtnAddView->setIconSize(QSize(16, 16));                               // 20261028 ZJH 16 逻辑像素
    m_pBtnAddView->setToolTip(tr("新建视图（同当前工作区尺寸）"));   // 20261019 ZJH 悬停说明
    m_pBtnAddView->setAccessibleName(m_pBtnAddView->toolTip());              // 20261028 ZJH 只有图标：读屏说的与悬停同一句
    pTabRow->addWidget(m_pBtnAddView);   // 20261019 ZJH 紧跟在页签后面
    pTabRow->addStretch(1);   // 20261019 ZJH 剩下的空白
    pRight->addLayout(pTabRow);   // 20261019 ZJH 页签行放进右边
    m_pCanvas = new UiDesignCanvas(this);   // 20261019 ZJH 工作区
    // 20261019 ZJH Q14g（R8）：工作区套滚动区——适应窗口时工作区跟视口一样大（不出滚动条，同原来）；100% 时工作区按设计像素撑大、出滚动条
    auto* pScroll = new QScrollArea(this);   // 20261019 ZJH 滚动区
    pScroll->setFrameShape(QFrame::NoFrame);   // 20261019 ZJH 不加框（外观同原来）
    pScroll->setWidgetResizable(true);   // 20261019 ZJH 工作区跟视口一样大（下限以上）
    pScroll->setWidget(m_pCanvas);   // 20261019 ZJH 放进去
    pRight->addWidget(pScroll, 1);   // 20261019 ZJH 吃满剩下的高
    m_pStatus = new ElidedChip(this);   // 20261019 ZJH 状态行（省略、悬停看全文）
    pRight->addWidget(m_pStatus);   // 20261019 ZJH 放在工作区下面
    pBody->addLayout(pRight, 1);   // 20261019 ZJH 右边放进主体（吃满剩下的宽）
    pRoot->addLayout(pBody, 1);   // 20261019 ZJH 主体放进整页

    // ---------------------------------------------------------------- 接线
    connect(m_pBtnUndo, &QToolButton::clicked, this, &UiDesignerPage::undo);
    connect(m_pBtnRedo, &QToolButton::clicked, this, &UiDesignerPage::redo);   // 20261019 ZJH 重做
    connect(m_pBtnCut, &QToolButton::clicked, this, &UiDesignerPage::cut);   // 20261019 ZJH 剪切
    connect(m_pBtnCopy, &QToolButton::clicked, this, &UiDesignerPage::copy);   // 20261019 ZJH 复制
    connect(m_pBtnPaste, &QToolButton::clicked, this, &UiDesignerPage::paste);   // 20261019 ZJH 粘贴
    connect(m_pBtnDelete, &QToolButton::clicked, this, &UiDesignerPage::removeSelected);   // 20261019 ZJH 删除
    connect(m_pBtnFactory, &QToolButton::clicked, this, &UiDesignerPage::restoreFactory);   // 20261019 ZJH 恢复出厂
    connect(m_pBtnTidy, &QToolButton::clicked, this, &UiDesignerPage::tidy);   // 20261110 ZJH S3：整理
    connect(m_pBtnZoom, &QToolButton::toggled, this, &UiDesignerPage::setActualSize);   // 20261019 ZJH Q14g：100% 档位
    connect(m_pCanvas, &UiDesignCanvas::zoomChanged, this, [this](bool bActual) {   // 20261019 ZJH Q14g：Ctrl+0 换了档位，按钮跟上
        const QSignalBlocker block(m_pBtnZoom);   // 20261019 ZJH 跟上不当成又点了一下
        m_pBtnZoom->setChecked(bActual);   // 20261019 ZJH 跟上
    });
    connect(m_pBtnExportTr, &QToolButton::clicked, this, &UiDesignerPage::exportTranslations);   // 20261019 ZJH Q14g：导出翻译
    connect(m_pBtnImportTr, &QToolButton::clicked, this, &UiDesignerPage::importTranslations);   // 20261019 ZJH Q14g：导入翻译
    connect(m_pBtnFinish, &QPushButton::clicked, this, &UiDesignerPage::finishRequested);   // 20261019 ZJH 完成 → 交给运行画面收页
    connect(m_pChkGrid, &QCheckBox::toggled, this, &UiDesignerPage::setGridShown);   // 20261019 ZJH 显示网格开关
    connect(m_pChkSnap, &QCheckBox::toggled, this, &UiDesignerPage::setGridSnap);   // 20261019 ZJH 吸附网格开关
    connect(m_pSpinGrid, &QSpinBox::valueChanged, this, &UiDesignerPage::setGridSize);   // 20261019 ZJH 网格大小
    connect(m_pBtnAddView, &QToolButton::clicked, this, &UiDesignerPage::addView);   // 20261019 ZJH 新视图
    connect(m_pTabs, &QTabBar::currentChanged, this, [this](int nIdx) {   // 20261019 ZJH 换页签 = 换视图（不进撤销）
        if (!m_pSession || nIdx < 0 || nIdx == m_pSession->currentViewIndex()) return;   // 20261019 ZJH 没会话 / 越界 / 没换：不动
        commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给原来的视图（评审 A-I3）
        if (!m_pSession) return;   // 20261019 ZJH 交值时会话没了（不该发生）：不动
        m_pSession->setCurrentView(nIdx);   // 20261019 ZJH 换过去（清选中）
        m_strStatus.clear();   // 20261019 ZJH 换了页签：上一步的说明作废
        syncAll();   // 20261019 ZJH 全部跟上
    });
    connect(m_pTabs, &QTabBar::tabCloseRequested, this, [this](int nIdx) {   // 20261019 ZJH 关视图（主视图拒；可撤销）
        if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
        commitPending();      // 20261019 ZJH 打了没交的字先交（评审 A-I3；关闭叉不抢焦点）
        finishRename(true);   // 20261019 ZJH 改名框开着：先交（按视图编号，关掉的若正是它改的那个，交完再关）
        if (!m_pSession) return;   // 20261019 ZJH 交值时会话没了（不该发生）：不动
        QString strWhy;   // 20261019 ZJH 被拒原因
        if (m_pSession->removeView(nIdx, &strWhy)) onEdited();   // 20261019 ZJH 删成了：全部跟上
        else showStatus(strWhy);   // 20261019 ZJH 主视图拒：说原因
    });
    connect(m_pTabs, &QTabBar::tabBarDoubleClicked, this, &UiDesignerPage::beginRenameView);   // 20261019 ZJH 双击页签：就地改名
    connect(m_pLibrary, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* pItem, int) {   // 20261019 ZJH 双击：插到左上角
        if (!pItem) return;   // 20261019 ZJH 没点中：不动
        const QString strKind = pItem->data(0, Qt::UserRole).toString();   // 20261019 ZJH 这一项的种类键
        if (!strKind.isEmpty()) insertFromLibrary(strKind);   // 20261019 ZJH 类目行没有种类键：不插
    });
    connect(m_pCanvas, &UiDesignCanvas::changed, this, &UiDesignerPage::onEdited);   // 20261019 ZJH 工作区改了会话
    connect(m_pCanvas, &UiDesignCanvas::selectionChanged, this, &UiDesignerPage::onSelectionChanged);   // 20261019 ZJH 工作区只改了选中
    connect(m_pCanvas, &UiDesignCanvas::statusMessage, this, &UiDesignerPage::showStatus);   // 20261019 ZJH 工作区的说明进状态行
    connect(m_pCanvas, &UiDesignCanvas::copied, this, &UiDesignerPage::syncToolbar);   // 20261019 ZJH 键盘 / 右键复制之后「粘贴」可点（评审 A-3）
    connect(m_pProps, &UiPropertyPanel::changed, this, &UiDesignerPage::onEdited);   // 20261019 ZJH 属性面板改了会话
    connect(m_pProps, &UiPropertyPanel::statusMessage, this, &UiDesignerPage::showStatus);   // 20261019 ZJH 属性面板的说明进状态行
    m_saveTimer.setSingleShot(true);   // 20261019 ZJH 单次：每次改动重新计时
    connect(&m_saveTimer, &QTimer::timeout, this, [this] { flushSave(false); });   // 20261019 ZJH 停手 0.5 s：存
    buildLibrary();   // 20261019 ZJH 按种类表建控件库
    syncToolbar();   // 20261019 ZJH 没会话：按钮全灰
    refreshStatusLine();   // 20261019 ZJH 缺省提示
}

// 20261019 ZJH Q14g：用例的 .ts 选文件钩子（空 = 弹文件框）
static std::function<QString(QWidget*, bool, const QString&)>& tsFilePicker() {
    static std::function<QString(QWidget*, bool, const QString&)> s_fn;   // 20261019 ZJH 只有用例设
    return s_fn;   // 20261019 ZJH 交出去
}

// 20261019 ZJH Q14g：设钩子（见头文件）
void UiDesignerPage::setTsFilePickerForTests(std::function<QString(QWidget*, bool, const QString&)> fn) {
    tsFilePicker() = std::move(fn);   // 20261019 ZJH 记下
}

// 20261019 ZJH Q14g：要翻成的语言（本版只有一种非源语言：en；将来多了再给选）
static QString targetTrLanguage() {
    for (const QString& strLang : i18n::languageCodes()) if (strLang != uiSourceLanguage()) return strLang;   // 20261019 ZJH 第一个非源语言
    return QString();   // 20261019 ZJH 没有（不该发生）
}

// 20261019 ZJH Q14g：导出翻译（见头文件）
void UiDesignerPage::exportTranslations() {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交（导出的是交过的那一份）
    if (!m_pSession) return;   // 20261019 ZJH 交值时会话没了（不该发生）
    const QString strLang = targetTrLanguage();   // 20261019 ZJH 目标语言
    const QString strSuggested = QDir(foundation::Paths::recipes()).filePath(QStringLiteral("Frontend@_%1.ts").arg(strLang));   // 20261019 ZJH 缺省文件名（同 MERLIC）
    const quint64 nSerial = m_nSessionSerial;   // 20261019 ZJH 评审 A-S1：文件框是嵌套事件循环（闲置降权 / 换型会关页）
    const QString strPath = tsFilePicker() ? tsFilePicker()(this, true, strSuggested)   // 20261019 ZJH 用例：钩子给路径
                                           : QFileDialog::getSaveFileName(this, tr("导出翻译"), strSuggested, tr("Qt 翻译文件 (*.ts)"));   // 20261019 ZJH 平时：存文件框
    if (strPath.isEmpty() || !m_pSession || nSerial != m_nSessionSerial) return;   // 20261019 ZJH 取消 / 文件框开着时页关了（或关了又开）：不动
    QSaveFile f(strPath);   // 20261019 ZJH 原子写（写一半失败不留半截文件）
    if (!f.open(QIODevice::WriteOnly) || f.write(uiExportTs(m_pSession->doc(), strLang).toUtf8()) < 0 || !f.commit()) {   // 20261019 ZJH 写不进去
        showStatus(tr("导出翻译失败：%1").arg(f.errorString()));   // 20261019 ZJH 说原因
        return;   // 20261019 ZJH 不动
    }
    showStatus(tr("已导出翻译：%1").arg(QDir::toNativeSeparators(strPath)));   // 20261019 ZJH 说一声放哪了
}

// 20261019 ZJH Q14g：导入翻译（见头文件）
void UiDesignerPage::importTranslations() {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    commitPending();   // 20261019 ZJH 打了没交的字先交（导入盖在交过的那一份上）
    if (!m_pSession) return;   // 20261019 ZJH 交值时会话没了（不该发生）
    const QString strLang = targetTrLanguage();   // 20261019 ZJH 目标语言
    const QString strSuggested = QDir(foundation::Paths::recipes()).filePath(QStringLiteral("Frontend@_%1.ts").arg(strLang));   // 20261019 ZJH 缺省位置
    const quint64 nSerial = m_nSessionSerial;   // 20261019 ZJH 评审 A-S1：文件框期间会话可能被关（或关了又开：导入写进另一份会话）
    const QString strPath = tsFilePicker() ? tsFilePicker()(this, false, strSuggested)   // 20261019 ZJH 用例：钩子给路径
                                           : QFileDialog::getOpenFileName(this, tr("导入翻译"), strSuggested, tr("Qt 翻译文件 (*.ts)"));   // 20261019 ZJH 平时：开文件框
    if (strPath.isEmpty() || !m_pSession || nSerial != m_nSessionSerial) return;   // 20261019 ZJH 取消 / 页关了：不动
    QFile f(strPath);   // 20261019 ZJH 读
    if (!f.open(QIODevice::ReadOnly)) { showStatus(tr("读不了「%1」：%2").arg(QDir::toNativeSeparators(strPath), f.errorString())); return; }   // 20261019 ZJH 打不开：说
    if (f.size() > 32LL * 1024 * 1024) { showStatus(tr("翻译文件太大（超过 32 MB）")); return; }   // 20261019 ZJH 防误选大文件卡住界面
    int nApplied = 0;   // 20261019 ZJH 写进的条数
    int nUnmatched = 0;   // 20261019 ZJH 对不上的条数
    int nStale = 0;   // 20261019 ZJH 源文字变了的条数
    QString strWhy;   // 20261019 ZJH 读不出的原因
    // 20261019 ZJH 评审 A-M4：字节直接交 XML（认编码声明与 UTF-16 BOM），不自己按 UTF-8 解
    const bool bChanged = m_pSession->importTranslations(f.readAll(), strLang, &nApplied, &nUnmatched, &strWhy, &nStale);   // 20261019 ZJH 一步撤销
    if (!strWhy.isEmpty()) { showStatus(strWhy); return; }   // 20261019 ZJH 不是 .ts / 别的语言的：说原因
    if (bChanged) onEdited();   // 20261019 ZJH 改成了：全部跟上、排存盘
    QStringList lstParts{tr("导入 %1 条译文").arg(nApplied)};   // 20261019 ZJH 状态行的几段
    if (nUnmatched > 0) lstParts << tr("%1 条对不上（控件或视图删了、文字清空了）").arg(nUnmatched);   // 20261019 ZJH 有对不上的：说
    if (nStale > 0) lstParts << tr("%1 条的原文导出之后改过，没套上（再导出一份翻）").arg(nStale);   // 20261019 ZJH 评审 A-I1：源文字变了的：说
    showStatus(lstParts.join(tr("；")));   // 20261019 ZJH 连成一句
}

// 20261019 ZJH Q14g：缩放档位（见头文件）
void UiDesignerPage::setActualSize(bool bActual) {
    if (m_pCanvas) m_pCanvas->setActualSize(bActual);   // 20261019 ZJH 交给工作区（它发 zoomChanged 让按钮跟上）
}

// 20261019 ZJH 析构（见头文件）
UiDesignerPage::~UiDesignerPage() {
    m_pCanvas->setSession(nullptr);   // 20261019 ZJH 工作区放手（它拿的是裸指针）
    m_pProps->setSession(nullptr);    // 20261019 ZJH 属性面板放手；会话随成员析构
}

// 20261019 ZJH 按种类表建控件库
void UiDesignerPage::buildLibrary() {
    m_pLibrary->clear();   // 20261019 ZJH 先清空
    for (UiCategory c : uiCategories()) {   // 20261019 ZJH 类目（空类不列）
        auto* pCat = new QTreeWidgetItem(m_pLibrary);   // 20261019 ZJH 类目行
        pCat->setText(0, uiCategoryTitle(c));   // 20261019 ZJH 类目名
        QFont f = pCat->font(0);   // 20261019 ZJH 类目名用粗体
        f.setBold(true);   // 20261019 ZJH 加粗
        pCat->setFont(0, f);   // 20261019 ZJH 设回去
        pCat->setFlags(Qt::ItemIsEnabled);   // 20261019 ZJH 类目行不能拖、不能选
        for (const UiKindSpec& k : uiKinds()) {   // 20261019 ZJH 这一类的控件
            if (k.eCategory != c) continue;   // 20261019 ZJH 不是这一类
            auto* pItem = new QTreeWidgetItem(pCat);   // 20261019 ZJH 控件行
            pItem->setText(0, uiKindTitle(k.strKind));   // 20261019 ZJH 控件名
            pItem->setIcon(0, uiKindLibraryIcon(k, m_pLibrary->devicePixelRatioF()));   // 20261019 ZJH 小图标（20261028 ZJH P3-z：按控件库所在屏幕的缩放比建）
            pItem->setData(0, Qt::UserRole, k.strKind);   // 20261019 ZJH 拖出去 / 双击用的种类键
            pItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);   // 20261019 ZJH 能选、能拖
        }
        pCat->setExpanded(true);   // 20261019 ZJH 缺省展开
    }
}

// 20261019 ZJH 开一次新的编辑（见头文件）
void UiDesignerPage::open(const UiDesignContext& ctx) {
    if (m_pSession) close();   // 20261019 ZJH 上一次还开着：先收尾（交改名、存完、两块部件放手——评审 A-M15）
    m_ctx = ctx;   // 20261019 ZJH 记下上下文（存盘函数在这里）
    m_pSession = std::make_unique<UiEditSession>(ctx.doc, ctx.bAssembly);   // 20261019 ZJH 新会话：撤销历史从这里起
    if (ctx.bRoleKnown) {   // 20261110 ZJH R1：给了登录角色——当前视图落在它的运行视图（生产态这个角色看到的那一个），不再固定第 0 个
        const UiDoc& docOpen = m_pSession->doc();   // 20261110 ZJH 会话里的文档（空文档已被会话换成出厂）
        // 20261110 ZJH runViewId 与生产态 runViewFor 同口径：角色记的编号在文档里找不到时退第 0 个视图的编号
        const int nRunIdx = docOpen.viewIndex(docOpen.runViewId(ctx.eRole));   // 20261110 ZJH 运行视图的下标（一个视图都没有时 -1）
        if (nRunIdx > 0) m_pSession->setCurrentView(nRunIdx);   // 20261110 ZJH 不是第 0 个才换（会话本来就停在第 0 个；不进撤销）
    }
    ++m_nSessionSerial;   // 20261019 ZJH Q14g 评审 A-S1：新的一次
    m_pCanvas->setActualSize(false);   // 20261019 ZJH Q14g（R8，评审 A-M1）：打开回到适应窗口（档位不存盘）
    {
        const QSignalBlocker block(m_pBtnZoom);   // 20261019 ZJH 跟上不当成又点了一下
        m_pBtnZoom->setChecked(false);   // 20261019 ZJH 按钮跟上（档位本来就是适应窗口时不发 zoomChanged）
    }
    m_nSavedChanges = m_pSession->changeCount();   // 20261019 ZJH 从会话此刻的改动计数起算
    m_strStatus.clear();   // 20261019 ZJH 新会话：没有说明
    m_pCanvas->setStations(ctx.lstStations);   // 20261019 ZJH 工位画面骨架画抬头用（20261109 ZJH G1：生产网格标题为空时才用它）
    m_pCanvas->setGridTitles(ctx.lstGridTitles);   // 20261109 ZJH G1：生产网格每一格的标题（骨架照它分格；要在接会话之前给，接会话那一下就按它建预览）
    m_pCanvas->setSession(m_pSession.get());   // 20261019 ZJH 工作区接上会话
    m_pProps->setCatalog(ctx.lstStations, ctx.mapSources, ctx.vecExposes);   // 20261019 ZJH 属性面板的工位、结果键与开放项（Q14c）目录
    m_pProps->setAssetPrefix(ctx.strAssetPrefix);   // 20261019 ZJH Q14e：选图拷到哪
    m_pProps->setSession(m_pSession.get());   // 20261019 ZJH 属性面板接上会话
    syncAll();   // 20261019 ZJH 全部跟上
}

// 20261019 ZJH 收尾：存完、丢掉会话（见头文件）
void UiDesignerPage::close() {
    if (!m_pSession) return;   // 20261019 ZJH 没开着：无事可做
    // 20261019 ZJH 评审 A-S1：改名框还开着先交（打了字就是要改）再存——原来先存后丢、而且 hide 时同步来的交名把指针置空、随后对空指针 deleteLater 闪退
    finishRename(true);
    flushSave(true);   // 20261019 ZJH 没存的存完
    m_pCanvas->setSession(nullptr);  // 20261019 ZJH 先让两块部件放手（它们拿的是裸指针），再丢会话
    m_pProps->setSession(nullptr);   // 20261019 ZJH 属性面板放手
    m_pSession.reset();   // 20261019 ZJH 丢掉会话（撤销历史随之没了）
    syncToolbar();   // 20261019 ZJH 按钮全灰（要会话的那些）
}

// 20261019 ZJH 会话此刻的文档（见头文件）
UiDoc UiDesignerPage::doc() const {
    return m_pSession ? m_pSession->doc() : UiDoc();   // 20261019 ZJH 没打开：缺省
}

// 20261019 ZJH 没存的立刻存（见头文件）
void UiDesignerPage::flushSave(bool bFinal) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：无事可做
    // 20261019 ZJH 收尾那一次（交文档 / 关页 / 关窗之前）：打了没交的字、开着的改名框先交——否则运行画面先存盘、先拷走文档，
    // 之后关页时才交改名：存两次，而交给运行画面的那份没有最后一次改名（评审 A-S1 修正后的用例跑出来的）
    if (bFinal) commitEdits();   // 20261019 ZJH 属性面板里拿着焦点的编辑器、就地改名框
    m_saveTimer.stop();   // 20261019 ZJH 排着的停手存盘不用再来了
    if (m_pSession->changeCount() == m_nSavedChanges) return;   // 20261019 ZJH 没有没存的改动：不写（只开了一下就关不碰文件）
    const int nNow = m_pSession->changeCount();   // 20261019 ZJH 此刻的改动计数
    // 20261019 ZJH 组合根存到打开时的方案旁边（内建缺省方案存全局设置）；没给存盘函数（用例）当存过
    const QString strErr = m_ctx.fnSave ? m_ctx.fnSave(m_pSession->doc(), bFinal) : QString();
    if (strErr.isEmpty()) {   // 20261019 ZJH 存好了
        m_nSavedChanges = nNow;   // 20261019 ZJH 记下存到了第几次改动
        return;   // 20261019 ZJH 完事
    }
    // 20261019 ZJH 评审 A-7 / A-M10：存不到——不记成已存（下一次改动 / 收尾再试）；状态行与底栏都说（关页那一次状态行马上看不见，靠底栏）
    const QString strText = bFinal ? tr("界面布局没存上：%1（这次的改动只在此刻的运行画面上，重启后看不到）").arg(strErr)
                                   : tr("界面布局没存上：%1（改动还在设计页里，再改一处或点「完成」会重试）").arg(strErr);   // 20261019 ZJH 停手存盘那一次：下次再试
    showStatus(strText);        // 20261019 ZJH 状态行
    emit pageMessage(strText);  // 20261019 ZJH 底栏
}

// ============================================================================ 动作

// 20261019 ZJH 撤销
void UiDesignerPage::undo() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (m_pSession && m_pSession->undo()) onEdited();   // 20261019 ZJH 撤成了：全部跟上、排存盘
}

// 20261019 ZJH 重做
void UiDesignerPage::redo() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (m_pSession && m_pSession->redo()) onEdited();   // 20261019 ZJH 重做成了：全部跟上、排存盘
}

// 20261019 ZJH 剪切
void UiDesignerPage::cut() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    QString strWhy;   // 20261019 ZJH 被拒原因
    if (m_pSession->cutSelected(&strWhy)) onEdited();   // 20261019 ZJH 剪成了
    else showStatus(strWhy);   // 20261019 ZJH 没选中：说原因
}

// 20261019 ZJH 复制
void UiDesignerPage::copy() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    if (m_pSession->copySelected()) showStatus(tr("已复制 %1 个控件").arg(m_pSession->selection().size()));   // 20261019 ZJH 复制成了：说拷了几个
    syncToolbar();   // 20261019 ZJH 「粘贴」可点了
}

// 20261019 ZJH 粘贴
void UiDesignerPage::paste() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    QString strWhy;   // 20261019 ZJH 被拒 / 部分跳过的原因
    if (m_pSession->paste(&strWhy)) {   // 20261019 ZJH 粘上了
        onEdited();   // 20261019 ZJH 全部跟上、排存盘
        if (!strWhy.isEmpty()) showStatus(strWhy);   // 20261019 ZJH 部分跳过：说哪些
    } else {
        showStatus(strWhy);   // 20261019 ZJH 一个都没粘上：说原因
    }
}

// 20261019 ZJH 删除
void UiDesignerPage::removeSelected() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    QString strWhy;   // 20261019 ZJH 被拒原因
    if (m_pSession->removeSelected(&strWhy)) onEdited();   // 20261019 ZJH 删成了
    else showStatus(strWhy);   // 20261019 ZJH 没选中：说原因
}

// 20261019 ZJH 当前视图恢复出厂
void UiDesignerPage::restoreFactory() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    if (m_pSession->restoreFactory()) {   // 20261019 ZJH 换成了
        onEdited();   // 20261019 ZJH 全部跟上、排存盘
        showStatus(tr("当前视图已恢复出厂布局（可撤销）"));   // 20261019 ZJH 说一句：可撤销
    }
}

// 20261019 ZJH 群组对齐
void UiDesignerPage::align(UiAlign eAlign) {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (m_pSession && m_pSession->alignSelected(eAlign)) onEdited();   // 20261019 ZJH 对齐成了：全部跟上、排存盘
}

// 20261019 ZJH 改层次
void UiDesignerPage::zOrder(UiZOrder eOp) {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (m_pSession && m_pSession->zOrderSelected(eOp)) onEdited();   // 20261019 ZJH 改成了：全部跟上、排存盘
}

// 20261110 ZJH S2：等宽 / 等高 / 等距（见头文件）
void UiDesignerPage::arrange(UiArrange eArrange) {
    commitPending();   // 20261110 ZJH 属性面板里打了没交的字先交给此刻的目标（同别的工具条动作）
    if (m_pSession && m_pSession->arrangeSelected(eArrange)) onEdited();   // 20261110 ZJH 排成了：全部跟上、排存盘（本来就一样 / 个数不够不留空步）
}

// 20261110 ZJH S3：一键整理（见头文件）
void UiDesignerPage::tidy() {
    commitPending();   // 20261110 ZJH 属性面板里打了没交的字先交
    if (!m_pSession) return;   // 20261110 ZJH 没会话：不动
    QString strWhy;     // 20261110 ZJH 没有可整理的时的那一句
    int nChanged = 0;   // 20261110 ZJH 挪了几个控件
    if (m_pSession->tidyView(&strWhy, &nChanged)) {   // 20261110 ZJH 整理了
        onEdited();   // 20261110 ZJH 全部跟上、排存盘（它会清掉上一步的说明）
        showStatus(tr("已整理 %1 个控件的边（不满意按 Ctrl+Z 撤销）").arg(nChanged));   // 20261110 ZJH 说一声动了几个
    } else {
        showStatus(strWhy);   // 20261110 ZJH 已经是齐的：说一声
    }
}

// 20261019 ZJH 显示网格开关
void UiDesignerPage::setGridShown(bool bShow) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    UiGrid g = m_pSession->doc().grid;   // 20261019 ZJH 此刻的网格设置
    g.bShow = bShow;   // 20261019 ZJH 改显示
    if (m_pSession->setGrid(g)) onEdited();   // 20261019 ZJH 不进撤销，但要存
}

// 20261019 ZJH 吸附网格开关
void UiDesignerPage::setGridSnap(bool bSnap) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    UiGrid g = m_pSession->doc().grid;   // 20261019 ZJH 此刻的网格设置
    g.bSnap = bSnap;   // 20261019 ZJH 改吸附
    if (m_pSession->setGrid(g)) onEdited();   // 20261019 ZJH 变了：跟上、排存盘（不进撤销）
}

// 20261019 ZJH 网格大小
void UiDesignerPage::setGridSize(int nSize) {
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    UiGrid g = m_pSession->doc().grid;   // 20261019 ZJH 此刻的网格设置
    g.nSize = nSize;   // 20261019 ZJH 改大小（会话钳进 4–100）
    if (m_pSession->setGrid(g)) onEdited();   // 20261019 ZJH 变了：跟上、排存盘（不进撤销）
}

// 20261019 ZJH 「+」新视图
void UiDesignerPage::addView() {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    m_pSession->addView();   // 20261019 ZJH 切到新视图
    onEdited();   // 20261019 ZJH 全部跟上（页签多一个、切到它）、排存盘
}

// 20261019 ZJH 双击控件库：插到左上角
void UiDesignerPage::insertFromLibrary(const QString& strKind) {
    commitPending();   // 20261019 ZJH 属性面板里打了没交的字先交给此刻的目标（评审 A-I3）
    if (!m_pSession) return;   // 20261019 ZJH 没会话：不动
    QString strWhy;   // 20261019 ZJH 被拒原因
    if (!m_pSession->insertAtTopLeft(strKind, &strWhy).isEmpty()) onEdited();   // 20261019 ZJH 插上了：全部跟上、排存盘
    else showStatus(strWhy);   // 20261019 ZJH 插不了：说原因
}

// 20261019 ZJH 双击页签：就地改名（见头文件）
void UiDesignerPage::beginRenameView(int nIndex) {
    if (!m_pSession || nIndex < 0 || nIndex >= m_pTabs->count()) return;   // 20261019 ZJH 没会话 / 越界：不动
    commitPending();     // 20261019 ZJH 属性面板里打了没交的字先交（评审 A-I3）
    finishRename(true);  // 20261019 ZJH 上一个改名框还开着：先交（打了字就是要改；评审 A-S1：原来先 hide 再对已置空的指针 deleteLater，闪退）
    if (!m_pSession || nIndex >= m_pSession->doc().vecViews.size()) return;   // 20261019 ZJH 交名之后视图表变了（不该少）：越界就不开
    m_pRename = new QLineEdit(m_pTabs);   // 20261019 ZJH 盖在页签上（MERLIC 就地改名）
    m_pRename->setProperty("viewId", m_pSession->doc().vecViews.at(nIndex).strId);   // 20261019 ZJH 记视图编号、不记下标（评审 A-M1：开着时增删视图，下标会指到别的视图）
    m_pRename->setGeometry(m_pTabs->tabRect(nIndex));   // 20261019 ZJH 盖在那个页签上
    m_pRename->setText(m_pSession->doc().vecViews.at(nIndex).strName);   // 20261019 ZJH 原名
    m_pRename->selectAll();   // 20261019 ZJH 全选（直接打新名字）
    m_pRename->show();   // 20261019 ZJH 显示
    m_pRename->setFocus();   // 20261019 ZJH 接键盘
    QLineEdit* pEdit = m_pRename;   // 20261019 ZJH 这一次的改名框
    connect(pEdit, &QLineEdit::editingFinished, this, [this, pEdit] {   // 20261019 ZJH 打完回车 / 离开时交
        if (m_pRename != pEdit) return;   // 20261019 ZJH 已摘下（交过，或正在收起时 hide 同步来的这一次）
        finishRename(true);   // 20261019 ZJH 交名并收起
    });
}

// 20261019 ZJH 收起就地改名框（见头文件）
void UiDesignerPage::finishRename(bool bCommit) {
    QLineEdit* pEdit = std::exchange(m_pRename, nullptr);   // 20261019 ZJH 先摘：下面 hide 时同步来的 editingFinished 见 m_pRename != pEdit 直接返回
    if (!pEdit) return;   // 20261019 ZJH 没开着：无事可做
    const QString strName = pEdit->text();   // 20261019 ZJH 打的名字
    const QString strViewId = pEdit->property("viewId").toString();   // 20261019 ZJH 改的是哪个视图
    pEdit->hide();          // 20261019 ZJH 藏起（它若有焦点会同步转焦点、发 editingFinished：已摘下，被挡掉）
    pEdit->deleteLater();   // 20261019 ZJH 不在它自己的信号里当场删
    if (!bCommit || !m_pSession) return;   // 20261019 ZJH 不交 / 会话已关：到此为止
    const int nIdx = m_pSession->doc().viewIndex(strViewId);   // 20261019 ZJH 现查下标
    if (nIdx < 0) return;   // 20261019 ZJH 视图已经没了（关掉了 / 撤销掉了）：丢弃
    QString strWhy;   // 20261019 ZJH 被拒原因
    if (m_pSession->renameView(nIdx, strName, &strWhy)) onEdited();   // 20261019 ZJH 改成了：全部跟上、排存盘
    else if (!strWhy.isEmpty()) showStatus(strWhy);   // 20261019 ZJH 空名 / 重名：说原因
}

// 20261019 ZJH 没交的输入先交掉（见头文件）
void UiDesignerPage::commitEdits() {
    commitPending();     // 20261019 ZJH 属性面板里拿着焦点的编辑器
    finishRename(true);  // 20261019 ZJH 就地改名框
}

// 20261110 ZJH R1：开着时换了人（见头文件）
void UiDesignerPage::setRole(Role role) {
    if (!m_ctx.bRoleKnown || m_ctx.eRole == role) return;   // 20261110 ZJH 打开时没给角色（老调用方）/ 没换：不动
    m_ctx.eRole = role;     // 20261110 ZJH 记下新角色（当前视图不跟着跳：人家正改着）
    refreshStatusLine();    // 20261110 ZJH 状态行那一句按新角色重算
}

// 20261019 ZJH 属性面板里打了没交的字先交（见头文件）
void UiDesignerPage::commitPending() {
    m_pProps->commitPending();   // 20261019 ZJH 属性面板自己知道哪个编辑器拿着焦点
}

// ============================================================================ 同步

// 20261019 ZJH 会话被改过（见头文件）
void UiDesignerPage::onEdited() {
    m_strStatus.clear();   // 20261019 ZJH 新一步：上一步的说明作废
    syncAll();   // 20261019 ZJH 全部跟上
    if (m_pSession && m_pSession->changeCount() != m_nSavedChanges) m_saveTimer.start(kSaveDelayMs);   // 20261019 ZJH 停手 0.5 s 存（每次改动重新计时）
}

// 20261019 ZJH 只改了选中（见头文件）
void UiDesignerPage::onSelectionChanged() {
    m_pProps->syncFromSession();   // 20261019 ZJH 属性面板换成选中的那个（结构变了推迟一拍重建）
    syncToolbar();   // 20261019 ZJH 剪切 / 复制 / 删除 / 对齐可不可点
    refreshStatusLine();   // 20261019 ZJH 状态行（遮挡提示不随选中变，说明还留着）
}

// 20261019 ZJH 画布、属性、页签、控件库、工具条、状态行全部跟上
void UiDesignerPage::syncAll() {
    m_pCanvas->syncFromSession();   // 20261019 ZJH 工作区：预览对齐会话
    m_pProps->syncFromSession();   // 20261019 ZJH 属性面板：值原地刷 / 结构变了推迟一拍重建
    syncTabs();   // 20261019 ZJH 页签
    syncLibrary();   // 20261019 ZJH 控件库可插不可插
    syncToolbar();   // 20261019 ZJH 工具条
    refreshStatusLine();   // 20261019 ZJH 状态行
}

// 20261019 ZJH 页签跟文档（见头文件）
void UiDesignerPage::syncTabs() {
    const QSignalBlocker block(m_pTabs);   // 20261019 ZJH 程序化改页签不当成用户换页
    if (!m_pSession) {   // 20261019 ZJH 没会话：页签全清
        while (m_pTabs->count() > 0) m_pTabs->removeTab(0);   // 20261019 ZJH 逐个删
        return;   // 20261019 ZJH 清完了
    }
    const UiDoc& d = m_pSession->doc();   // 20261019 ZJH 会话里的文档
    bool bSame = (m_pTabs->count() == d.vecViews.size());   // 20261019 ZJH 名字与个数都没变：不重建（免得闪）
    // 20261110 ZJH R1：比的是页签上的整句（视图名 + 给谁看）——改名、改运行视图、撤销 / 重做之后只要有一个不一样就整排重建
    for (int i = 0; bSame && i < d.vecViews.size(); ++i) bSame = (m_pTabs->tabText(i) == tabLabel(i));   // 20261019 ZJH 逐个比名字
    if (!bSame) {   // 20261019 ZJH 变了：整排重建
        while (m_pTabs->count() > 0) m_pTabs->removeTab(0);   // 20261019 ZJH 逐个删
        for (int i = 0; i < d.vecViews.size(); ++i) m_pTabs->addTab(tabLabel(i));   // 20261019 ZJH 按视图逐个加（20261110 ZJH R1：字带上给谁看）
        // 20261019 ZJH 主视图不能关：拿掉它的关闭叉（叉在哪一边按样式）
        const auto eSide = static_cast<QTabBar::ButtonPosition>(m_pTabs->style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition, nullptr, m_pTabs));
        if (m_pTabs->count() > 0) {   // 20261019 ZJH 第一个（主视图）没有关闭叉
            QWidget* pOldBtn = m_pTabs->tabButton(0, eSide);   // 20261019 ZJH 它原来那颗叉
            m_pTabs->setTabButton(0, eSide, nullptr);          // 20261019 ZJH 拿掉（setTabButton 只藏不删）
            if (pOldBtn) pOldBtn->deleteLater();               // 20261019 ZJH 自己删：不删的话每次重建页签漏一颗藏着的按钮（评审 A-M2）
        }
    }
    for (int i = 0; i < d.vecViews.size(); ++i) {   // 20261019 ZJH 悬停说明：哪些角色把它当运行视图
        QStringList lstRoles;   // 20261019 ZJH 把它当运行视图的角色
        for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261019 ZJH 三种角色
            if (d.runViewId(r) == d.vecViews.at(i).strId) lstRoles << roleDisplayName(r);   // 20261019 ZJH 是这个角色的运行视图
        }
        m_pTabs->setTabToolTip(i, lstRoles.isEmpty() ? d.vecViews.at(i).strName   // 20261019 ZJH 悬停说明：名字
                                                     : tr("%1（%2的运行视图）").arg(d.vecViews.at(i).strName, lstRoles.join(tr("、"))));   // 20261019 ZJH 加上哪些角色的运行视图
    }
    m_pTabs->setCurrentIndex(m_pSession->currentViewIndex());   // 20261019 ZJH 当前视图的页签
}

// 20261110 ZJH R1：页签上的字（见头文件）
QString UiDesignerPage::tabLabel(int nIndex) const {
    if (!m_pSession) return QString();   // 20261110 ZJH 没会话：空
    const UiDoc& d = m_pSession->doc();   // 20261110 ZJH 会话里的文档
    if (nIndex < 0 || nIndex >= d.vecViews.size()) return QString();   // 20261110 ZJH 越界：空（不取下标）
    const UiView& v = d.vecViews.at(nIndex);   // 20261110 ZJH 那个视图
    QStringList lstRoles;   // 20261110 ZJH 把它当运行视图的角色（上屏的名字）
    for (Role r : {Role::Operator, Role::Engineer, Role::Admin}) {   // 20261110 ZJH 三种角色，权限由低到高
        if (d.runViewId(r) == v.strId) lstRoles << roleDisplayName(r);   // 20261110 ZJH 这个角色在生产态看的就是它
    }
    if (lstRoles.isEmpty()) return v.strName;   // 20261110 ZJH 没有角色用它：只写名字
    // 20261110 ZJH 「工程师画面 · 工程师 / 管理员」（两个分隔符不含文字，i18n: skip）
    return v.strName + QStringLiteral(" · ") + lstRoles.join(QStringLiteral(" / "));
}

// 20261110 ZJH R1：正在改的不是当前角色的运行视图时的那一句（见头文件）
QString UiDesignerPage::roleViewHint() const {
    if (!m_pSession || !m_ctx.bRoleKnown) return QString();   // 20261110 ZJH 没会话 / 没给角色（老调用方）：不说
    const UiDoc& d = m_pSession->doc();   // 20261110 ZJH 会话里的文档
    const UiView& viewRun = d.runViewFor(m_ctx.eRole);   // 20261110 ZJH 这个角色在生产态看到的视图（同 RunWindow::applyPanels 的口径）
    if (viewRun.strId == m_pSession->currentView().strId) return QString();   // 20261110 ZJH 正在改的就是它：不说
    // 20261110 ZJH 说清楚谁、看到的是哪一个——改完回生产态看不到变化不是没生效，是改的不是自己那一屏
    return tr("当前角色（%1）在生产画面看到的是「%2」，不是这一个").arg(roleDisplayName(m_ctx.eRole), viewRun.strName);
}

// 20261019 ZJH 控件库按「能不能插」灰掉（见头文件）
void UiDesignerPage::syncLibrary() {
    for (int c = 0; c < m_pLibrary->topLevelItemCount(); ++c) {   // 20261019 ZJH 每个类目
        QTreeWidgetItem* pCat = m_pLibrary->topLevelItem(c);   // 20261019 ZJH 类目行
        for (int i = 0; i < pCat->childCount(); ++i) {   // 20261019 ZJH 类目下的每个控件
            QTreeWidgetItem* pItem = pCat->child(i);   // 20261019 ZJH 控件行
            const QString strKind = pItem->data(0, Qt::UserRole).toString();   // 20261019 ZJH 它的种类键
            QString strWhy;   // 20261019 ZJH 插不了的原因
            const bool bCan = m_pSession && m_pSession->canInsert(strKind, &strWhy);   // 20261019 ZJH 单例已在本视图：灰掉并说原因（R4）
            pItem->setFlags(bCan ? (Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled) : Qt::ItemFlags());   // 20261019 ZJH 能插：能选能拖；不能：灰掉
            pItem->setToolTip(0, bCan ? tr("拖进工作区，或双击插到左上角") : strWhy);   // 20261019 ZJH 悬停说明：怎么插 / 为什么插不了
        }
    }
}

// 20261019 ZJH 工具条按钮可不可点、网格三件跟文档（见头文件）
void UiDesignerPage::syncToolbar() {
    const bool bOpen = m_pSession != nullptr;   // 20261019 ZJH 会话开着没有
    const int nSel = bOpen ? static_cast<int>(m_pSession->selection().size()) : 0;   // 20261019 ZJH 选中了几个
    m_pBtnUndo->setEnabled(bOpen && m_pSession->canUndo());   // 20261019 ZJH 有可撤销的
    m_pBtnRedo->setEnabled(bOpen && m_pSession->canRedo());   // 20261019 ZJH 有可重做的
    m_pBtnCut->setEnabled(nSel > 0);   // 20261019 ZJH 有选中才能剪
    m_pBtnCopy->setEnabled(nSel > 0);   // 20261019 ZJH 有选中才能复制
    m_pBtnDelete->setEnabled(nSel > 0);   // 20261019 ZJH 有选中才能删
    m_pBtnPaste->setEnabled(bOpen && m_pSession->canPaste());   // 20261019 ZJH 复制过才能粘
    m_pBtnAlign->setEnabled(nSel >= 2);   // 20261019 ZJH 对齐至少两个
    for (QAction* pAct : m_vecActSameSize) pAct->setEnabled(nSel >= 2);   // 20261110 ZJH S2：等宽 / 等高至少两个
    for (QAction* pAct : m_vecActSpace) pAct->setEnabled(nSel >= 3);      // 20261110 ZJH S2：等距至少三个（两个没有「中间的」）
    m_pBtnTidy->setEnabled(bOpen);   // 20261110 ZJH S3：开着就能整理（不用选中）
    m_pBtnZ->setEnabled(nSel > 0);   // 20261019 ZJH 有选中才能改层次
    m_pBtnFactory->setEnabled(bOpen);   // 20261019 ZJH 开着才能恢复出厂
    m_pBtnAddView->setEnabled(bOpen);   // 20261019 ZJH 开着才能加视图
    m_pBtnZoom->setEnabled(bOpen);   // 20261019 ZJH Q14g：开着才能换档位
    m_pBtnExportTr->setEnabled(bOpen);   // 20261019 ZJH Q14g：开着才能导出
    m_pBtnImportTr->setEnabled(bOpen);   // 20261019 ZJH Q14g：开着才能导入
    if (bOpen) {   // 20261019 ZJH 网格三件跟文档（挡信号：不当成用户改的）
        const UiGrid& g = m_pSession->doc().grid;   // 20261019 ZJH 文档里的网格设置
        const QSignalBlocker b1(m_pChkGrid), b2(m_pChkSnap), b3(m_pSpinGrid);   // 20261019 ZJH 挡信号：写回值不当成用户改的
        m_pChkGrid->setChecked(g.bShow);   // 20261019 ZJH 显示网格
        m_pChkSnap->setChecked(g.bSnap);   // 20261019 ZJH 吸附网格
        m_pSpinGrid->setValue(g.nSize);   // 20261019 ZJH 网格大小
    }
}

// 20261019 ZJH 一次操作的说明（见头文件）
void UiDesignerPage::showStatus(const QString& strText) {
    m_strStatus = strText;   // 20261019 ZJH 一直显示到下一步操作
    refreshStatusLine();   // 20261019 ZJH 刷状态行
}

// 20261019 ZJH 没有说明时显示遮挡提示（见头文件）
void UiDesignerPage::refreshStatusLine() {
    QString strText = m_strStatus;   // 20261019 ZJH 先用说明（被拒原因等）
    if (strText.isEmpty() && m_pSession) {   // 20261019 ZJH 没有说明：选中说明 + 遮挡提示（设计 §6；评审 A-2：原来没有选中说明）
        QStringList lstParts;   // 20261019 ZJH 状态行的几段
        const QString strRoleHint = roleViewHint();   // 20261110 ZJH R1：正在改的不是当前角色的运行视图
        if (!strRoleHint.isEmpty()) lstParts << strRoleHint;   // 20261110 ZJH 排最前面（状态行太长时省略的是尾巴）
        const QStringList& lstSel = m_pSession->selection();   // 20261019 ZJH 选中
        if (lstSel.size() == 1) {   // 20261019 ZJH 选中一个：名字 + 位置大小
            if (const UiWidget* w = m_pSession->currentView().find(lstSel.first())) {   // 20261019 ZJH 那个控件
                lstParts << tr("选中「%1」：X %2  Y %3  %4 × %5").arg(uiWidgetTitle(w->strKind, w->mapProps)).arg(w->rc.x()).arg(w->rc.y())   // 20261019 ZJH 名字、X、Y
                                .arg(w->rc.width()).arg(w->rc.height());   // 20261019 ZJH 名字与设计矩形
            }
        } else if (lstSel.size() > 1) {   // 20261019 ZJH 多选：几个
            lstParts << tr("选中 %1 个控件").arg(lstSel.size());   // 20261019 ZJH 数目
        }
        QStringList lstWarn = m_pSession->coverageWarnings();   // 20261019 ZJH 当前视图的遮挡提示（R2）
        lstWarn << uiViewHints(m_pSession->doc(), m_pSession->currentView().strId);   // 20261019 ZJH Q14d 评审 A-M5 / A-I2（R7）：内建面板在对话框 / 选项卡里不显示、不受只读限制
        if (!lstWarn.isEmpty()) lstParts << tr("提示：%1").arg(lstWarn.join(tr("；")));   // 20261019 ZJH 有提示：连起来
        strText = lstParts.join(QStringLiteral("　｜　"));   // 20261019 ZJH 几段连成一行（分隔符，i18n: skip）
    }
    // 20261110 ZJH S1：加上贴边怎么用（靠近就贴、Alt 临时不贴）
    if (strText.isEmpty()) strText = tr("从左边拖控件进工作区，或双击插到左上角；拖动摆位置，拖手柄改大小，靠近别的控件的边会自动贴齐（按住 Alt 不贴）；右键改层次；改了就生效");   // 20261019 ZJH 什么都没有：说怎么用
    m_pStatus->setChipText(strText);   // 20261019 ZJH 太长省略、悬停看全文
}

// 20261019 ZJH 状态行此刻的字（用例看）
QString UiDesignerPage::statusText() const {
    return m_pStatus->chipText();   // 20261019 ZJH 全文（省略之前的）
}

}
