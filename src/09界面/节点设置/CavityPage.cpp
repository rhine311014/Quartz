// 20260928 ZJH ⑤b P6b：「穴位」页（见 CavityPage.h 头注）。只摆与转发；判据在 CavityTeach
#include "CavityPage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "Theme.h"   // 提示文字的次要色 / 不合格色 / 提醒色（换主题跟着换）
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：页顶说明收进 ⓘ（InfoTip）
#include "WheelGuard.h"      // 20261112 ZJH 走查修复二项 3：数值框 / 下拉没焦点不吃滚轮（部件摆在模板页右栏的滚动区里）

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>   // 20261111 ZJH S2 修：在单元格信号里被要求重摆表格时推迟到下一拍
#include <QStringList>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260928 ZJH 表格三列
constexpr int kColNo  = 0;   // 号（不可改）
constexpr int kColRow = 1;   // 行
constexpr int kColCol = 2;   // 列

// 20260928 ZJH 编号方式的中文（提示行「按『先行后列 · 左上起』重新编号」）
QString orderText(CavityOrder order) { return order == CavityOrder::RowMajor ? QCoreApplication::translate("quartz::ui::CavityPage", "先行后列") : QCoreApplication::translate("quartz::ui::CavityPage", "先列后行"); }
// 20261031 ZJH 起点角的显示文字
QString cornerText(CavityCorner corner) {
    switch (corner) {  // 20261031 ZJH 按起点角取文字
    // 20261031 ZJH 左上角起
    case CavityCorner::TopLeft:     return QCoreApplication::translate("quartz::ui::CavityPage", "左上起");
    // 20261031 ZJH 右上角起
    case CavityCorner::TopRight:    return QCoreApplication::translate("quartz::ui::CavityPage", "右上起");
    // 20261031 ZJH 左下角起
    case CavityCorner::BottomLeft:  return QCoreApplication::translate("quartz::ui::CavityPage", "左下起");
    // 20261031 ZJH 右下角起
    case CavityCorner::BottomRight: return QCoreApplication::translate("quartz::ui::CavityPage", "右下起");
    }
    return QString();   // 枚举全覆盖，走不到
}

// 20260928 ZJH 「在参考图上示教」两种悬停提示：有参考图时说它做什么，没有时说为什么灰着
QString teachRefTip(bool bHasRef) {
    // 20261031 ZJH 有参考图：说明它做什么、什么时候会找不到
    return bHasRef ? QCoreApplication::translate("quartz::ui::CavityPage", "用上次建模的那张参考图，把整盘的件都找出来当穴位（参考图就是参考系，不用反投影）。"
                                    "参考图不是整盘的图时（合成模型 / 装模板来的）会找不到几个——改用当前工作图")
                   : QCoreApplication::translate("quartz::ui::CavityPage", "这个节点还没建过模（没有参考图）：先到「建模」页建模，或在当前工作图上示教");
}

// 20260928 ZJH 一行按钮：水平摆、左对齐、右边留伸缩
QHBoxLayout* rowLayout(QWidget* pHost) {
    auto* pLayout = new QHBoxLayout(pHost);    // 20261031 ZJH 按钮行横排，挂在宿主上
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 行内不留外边距
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)
    return pLayout;  // 20261031 ZJH 返回这一行的布局
}

// 20260928 ZJH 会换行的纯文本标签（运行时文字：不省略也不撑宽窗口——换行标签的最小宽度很小）
QLabel* wrapLabel(QWidget* pParent) {
    auto* pLabel = new QLabel(pParent);  // 20261031 ZJH 新标签
    pLabel->setWordWrap(true);           // 20261031 ZJH 长句自动折行
    pLabel->setTextFormat(Qt::PlainText);  // 20261031 ZJH 纯文本显示
    return pLabel;                       // 20261031 ZJH 返回这个标签
}

// 20261112 ZJH 走查修复二项 3：给数值框 / 下拉装滚轮守卫——部件在模板页右栏的滚动区里，滚右栏经过它们时滚一格就改值（容差还会写方案、记审计）。
// 没有键盘焦点时守卫把滚轮让给外层滚动区；点进去有焦点后照常改值
void installWheelGuard(QWidget* pWidget) {
    pWidget->setFocusPolicy(Qt::StrongFocus);          // 20261112 ZJH 缺省 WheelFocus 时 QApplication 在过滤器之前就把焦点给了它，守卫拦不住
    pWidget->installEventFilter(new WheelGuard(pWidget));   // 20261112 ZJH 守卫以控件为父对象，随控件销毁
}

// 20260928 ZJH 坐标输入框：参考系像素，一位小数（穴位只为认件，JSON 里存两位）
QDoubleSpinBox* coordSpin(QWidget* pParent) {
    auto* pSpin = new QDoubleSpinBox(pParent);  // 20261031 ZJH 新输入框
    installWheelGuard(pSpin);               // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
    pSpin->setRange(-100000.0, 100000.0);   // 参考系可能在图外（上游基准把料盘挪开了），不钳到正数
    pSpin->setDecimals(1);                  // 20261031 ZJH 一位小数
    return pSpin;  // 20261031 ZJH 返回这个输入框
}
}   // namespace

// 20261031 ZJH 构造：竖排六段——示教、过期提醒、编号、穴位表与增删、手填加穴、容差与核对，最后一行结果
CavityPage::CavityPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 整页竖排
    pLayout->setContentsMargins(uniformMargins(uiTokens().nSpace2));   // 20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(8, 8, 8, 8)
    pLayout->setSpacing(uiTokens().nSpace2);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(6)

    // 20260928 ZJH 常驻一句：穴位跟什么走（R9 / R11）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这句收进下面示教那一行末尾的 ⓘ（原来是页顶一段常驻折行字，原字原样）

    // 20260928 ZJH ① 示教
    auto* pTeachRow = new QWidget(this);
    auto* pTeachLayout = rowLayout(pTeachRow);  // 20261031 ZJH 示教行横排
    m_pTeachRef = new QPushButton(tr("在参考图上示教"), pTeachRow);  // 20261031 ZJH 「在参考图上示教」按钮
    m_pTeachWork = new QPushButton(tr("在当前工作图上示教"), pTeachRow);  // 20261031 ZJH 「在当前工作图上示教」按钮
    // 20261031 ZJH 悬停说明：跑到本节点找全部件，有上游定位时换回参考系
    m_pTeachWork->setToolTip(tr("把流程跑到本节点、找出当前工作图上的全部件当穴位；有上游定位时按这一刻的输入基准换回参考系"));
    pTeachLayout->addWidget(m_pTeachRef);                        // 20261031 ZJH 参考图示教放第一颗
    pTeachLayout->addWidget(m_pTeachWork);                       // 20261031 ZJH 工作图示教放第二颗
    // 20261028 ZJH P3-h：穴位跟什么走、示教后查找个数怎么设——收进示教按钮后面的 ⓘ
    auto* pHeadTip = new InfoTip(tr("穴位坐标相对本节点的输入基准：上游接了定位时穴位随料盘一起走，没接时固定在图上。"
                                    "示教后查找个数自动设为穴位数 + 1（多放的件才查得出）"), pTeachRow);
    pTeachLayout->addWidget(pHeadTip, 0, Qt::AlignVCenter);   // 20261028 ZJH 紧跟示教按钮、竖直居中（与按钮同一行）
    pTeachLayout->addStretch(1);  // 20261031 ZJH 右边留弹性空白
    pLayout->addWidget(pTeachRow);  // 20261031 ZJH 示教行放进整页
    connect(m_pTeachRef, &QPushButton::clicked, this, [this] { emit teachRequested(true); });  // 20261031 ZJH 点了发「在参考图上示教」
    connect(m_pTeachWork, &QPushButton::clicked, this, [this] { emit teachRequested(false); });  // 20261031 ZJH 点了发「在当前工作图上示教」

    // 20260928 ZJH 模型改过的提醒（指纹对不上时才露）
    m_pStaleRow = new QWidget(this);
    auto* pStaleLayout = rowLayout(m_pStaleRow);  // 20261031 ZJH 提醒行横排
    auto* pStale = wrapLabel(m_pStaleRow);        // 20261031 ZJH 提醒文字
    pStale->setObjectName(QStringLiteral("cavityStale"));  // 20261031 ZJH 起对象名，便于测试与样式找到它
    pStale->setText(tr("模型改过，穴位是按旧模型示教的——核对一下，或按新模型重新归位"));  // 20261031 ZJH 提醒的内容
    m_pRelocate = new QPushButton(tr("按新模型重新归位"), m_pStaleRow);  // 20261031 ZJH 「按新模型重新归位」按钮
    // 20261031 ZJH 悬停说明：怎么归位、找不到的穴怎么办
    m_pRelocate->setToolTip(tr("在当前工作图上用新模型找全部件，每个穴换成离它最近的件（容差内）；编号不动，附近没找到件的穴留在原处"));
    pStaleLayout->addWidget(pStale, 1);                      // 20261031 ZJH 提醒文字占满剩余宽度
    pStaleLayout->addWidget(m_pRelocate);                    // 20261031 ZJH 按钮靠右
    pLayout->addWidget(m_pStaleRow);  // 20261031 ZJH 提醒行放进整页
    connect(m_pRelocate, &QPushButton::clicked, this, [this] { emit relocateRequested(); });  // 20261031 ZJH 点了发「重新归位」

    // 20260928 ZJH ② 编号方式
    auto* pOrderRow = new QWidget(this);
    auto* pOrderLayout = rowLayout(pOrderRow);             // 20261031 ZJH 编号行横排
    pOrderLayout->addWidget(new QLabel(tr("编号"), pOrderRow));  // 20261031 ZJH 行首标签
    m_pOrder = new QComboBox(pOrderRow);                   // 20261031 ZJH 编号方式下拉
    installWheelGuard(m_pOrder);                           // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
    m_pOrder->addItem(orderText(CavityOrder::RowMajor));   // 下标与 CavityOrder 的值一一对应
    m_pOrder->addItem(orderText(CavityOrder::ColMajor));   // 20261031 ZJH 第二项：先列后行
    m_pCorner = new QComboBox(pOrderRow);                  // 20261031 ZJH 起点角下拉
    installWheelGuard(m_pCorner);                          // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮
    // 20261031 ZJH 四个起点角按枚举顺序加进下拉，下标与枚举值一一对应
    for (CavityCorner c : {CavityCorner::TopLeft, CavityCorner::TopRight, CavityCorner::BottomLeft, CavityCorner::BottomRight}) m_pCorner->addItem(cornerText(c));
    m_pRenumber = new QPushButton(tr("重新编号"), pOrderRow);  // 20261031 ZJH 「重新编号」按钮
    // 20261031 ZJH 悬停说明：怎么排号，以及产线跑过后慎改的原因
    m_pRenumber->setToolTip(tr("按左边选的方式给现有穴位重新排号（行差小于半个间距的算同一行）。穴位号进 SPC 与记录，产线跑过之后慎改"));
    pOrderLayout->addWidget(m_pOrder);                     // 20261031 ZJH 编号方式下拉
    pOrderLayout->addWidget(m_pCorner);                    // 20261031 ZJH 起点角下拉
    pOrderLayout->addWidget(m_pRenumber);                  // 20261031 ZJH 重新编号按钮
    pOrderLayout->addStretch(1);  // 20261031 ZJH 右边留弹性空白
    pLayout->addWidget(pOrderRow);  // 20261031 ZJH 编号行放进整页
    connect(m_pRenumber, &QPushButton::clicked, this, &CavityPage::onRenumber);  // 20261031 ZJH 点了按选的方式重新编号

    // 20260928 ZJH ③ 穴位表：号 / 行 / 列。列宽按比例铺满（不量内容：见记忆「QTableWidget 自动列宽的 O(n²) 卡死」）
    m_pTable = new QTableWidget(0, 3, this);
    m_pTable->setHorizontalHeaderLabels({tr("号"), tr("行"), tr("列")});  // 20261031 ZJH 三列列头：号、行、列
    m_pTable->verticalHeader()->setVisible(false);                     // 20261031 ZJH 隐藏行号
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);  // 20261031 ZJH 列宽按比例铺满
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);             // 20261031 ZJH 按整行选
    m_pTable->setSelectionMode(QAbstractItemView::ExtendedSelection);          // 20261031 ZJH 可多选，删除时一次删几个
    pLayout->addWidget(m_pTable, 1);  // 20261031 ZJH 表格占满剩余高度
    connect(m_pTable, &QTableWidget::cellChanged, this, &CavityPage::onCellChanged);  // 20261031 ZJH 用户改了某格，核对后写回
    // 20260928 ZJH 选中一行：手填加穴的两个框带上它的位置（在它旁边加一个时只改一个数）
    connect(m_pTable, &QTableWidget::currentCellChanged, this, [this](int nRow) {
        if (nRow < 0 || nRow >= m_view.vecCavities.size()) return;                    // 20261031 ZJH 越界就不带
        m_pAddRow->setValue(m_view.vecCavities[nRow].dRow);  // 20261031 ZJH 手填的行带上选中穴的行
        m_pAddCol->setValue(m_view.vecCavities[nRow].dCol);  // 20261031 ZJH 手填的列带上选中穴的列
    });

    // 20260928 ZJH 表下：删 / 清空 / 补新件
    auto* pEditRow = new QWidget(this);
    auto* pEditLayout = rowLayout(pEditRow);        // 20261031 ZJH 增删行横排
    m_pDelete = new QPushButton(tr("删除选中"), pEditRow);  // 20261031 ZJH 「删除选中」按钮
    m_pDelete->setToolTip(tr("删掉表里选中的穴；后面的号往前补"));  // 20261031 ZJH 悬停说明删除的后果
    setButtonTone(m_pDelete, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删穴不可轻点——红描边红字（悬停红底白字）
    m_pClear = new QPushButton(tr("清空穴位"), pEditRow);   // 20261031 ZJH 「清空穴位」按钮
    m_pClear->setToolTip(tr("回到按找到的个数判（不分穴位）；查找个数不动"));  // 20261031 ZJH 悬停说明清空的后果
    setButtonTone(m_pClear, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：清空穴位不可轻点——红描边红字（悬停红底白字）
    m_pMerge = new QPushButton(tr("补上这次找到的新件"), pEditRow);  // 20261031 ZJH 「补上这次找到的新件」按钮
    // 20261031 ZJH 悬停说明：怎么补、编号怎么接
    m_pMerge->setToolTip(tr("在当前工作图上找全部件，不在任何已有穴上的补成新穴，号接在最后（已有的号不动）"));
    pEditLayout->addWidget(m_pDelete);                      // 20261031 ZJH 删除放第一颗
    pEditLayout->addWidget(m_pClear);                       // 20261031 ZJH 清空放第二颗
    pEditLayout->addWidget(m_pMerge);                       // 20261031 ZJH 补新件放第三颗
    pEditLayout->addStretch(1);  // 20261031 ZJH 右边留弹性空白
    pLayout->addWidget(pEditRow);  // 20261031 ZJH 增删行放进整页
    connect(m_pDelete, &QPushButton::clicked, this, &CavityPage::onDeleteSelected);  // 20261031 ZJH 点了删除选中的穴
    connect(m_pClear, &QPushButton::clicked, this, &CavityPage::onClear);            // 20261031 ZJH 点了确认后清空
    connect(m_pMerge, &QPushButton::clicked, this, [this] { emit mergeRequested(); });  // 20261031 ZJH 点了发「补新件」

    // 20260928 ZJH 手填加一个穴
    auto* pAddRow = new QWidget(this);
    auto* pAddLayout = rowLayout(pAddRow);  // 20261031 ZJH 手填行横排
    pAddLayout->addWidget(new QLabel(tr("行"), pAddRow));  // 20261031 ZJH 「行」标签
    m_pAddRow = coordSpin(pAddRow);                       // 20261031 ZJH 行坐标输入框
    pAddLayout->addWidget(m_pAddRow);                     // 20261031 ZJH 放进这一行
    pAddLayout->addWidget(new QLabel(tr("列"), pAddRow));  // 20261031 ZJH 「列」标签
    m_pAddCol = coordSpin(pAddRow);                       // 20261031 ZJH 列坐标输入框
    pAddLayout->addWidget(m_pAddCol);                     // 20261031 ZJH 放进这一行
    m_pAdd = new QPushButton(tr("加一个穴"), pAddRow);        // 20261031 ZJH 「加一个穴」按钮
    // 20261031 ZJH 悬停说明：怎么加、什么时候拒绝
    m_pAdd->setToolTip(tr("按参考系坐标加一个穴，号接在最后；离已有的穴比容差还近时拒绝（两个穴会抢同一个件）"));
    pAddLayout->addWidget(m_pAdd);                        // 20261031 ZJH 按钮放进这一行
    pAddLayout->addStretch(1);  // 20261031 ZJH 右边留弹性空白
    pLayout->addWidget(pAddRow);  // 20261031 ZJH 手填行放进整页
    connect(m_pAdd, &QPushButton::clicked, this, &CavityPage::onAddByHand);  // 20261031 ZJH 点了按手填坐标加穴

    // 20260928 ZJH ④ 容差
    auto* pTolRow = new QWidget(this);
    auto* pTolLayout = rowLayout(pTolRow);  // 20261031 ZJH 容差行横排
    pTolLayout->addWidget(new QLabel(tr("容差"), pTolRow));  // 20261031 ZJH 「容差」标签
    m_pTol = new QDoubleSpinBox(pTolRow);                  // 20261031 ZJH 容差输入框
    installWheelGuard(m_pTol);                             // 20261112 ZJH 走查修复二项 3：没焦点不吃滚轮（滚一格就写方案、记审计的那种）
    m_pTol->setRange(0.0, 100000.0);                       // 20261031 ZJH 容差只限非负
    m_pTol->setDecimals(1);                  // 20261031 ZJH 一位小数
    m_pTol->setSuffix(QStringLiteral(" px"));               // 20261031 ZJH 单位后缀
    m_pTol->setSpecialValueText(tr("自动"));   // 0 = 自动（相邻穴最小间距的一半）
    m_pTol->setKeyboardTracking(false);                     // 敲字时不逐字写回，回车 / 离开 / 点箭头才写
    // 20261031 ZJH 悬停说明容差的含义与自动值
    m_pTol->setToolTip(tr("件离穴位多远还算在这个穴上（参考系像素）。0 = 自动 = 相邻穴最小间距的一半"));
    pTolLayout->addWidget(m_pTol);           // 20261031 ZJH 输入框放进这一行
    m_pTolHint = wrapLabel(pTolRow);         // 20261031 ZJH 容差提示文字
    pTolLayout->addWidget(m_pTolHint, 1);    // 20261031 ZJH 提示占满剩余宽度
    pLayout->addWidget(pTolRow);             // 20261031 ZJH 容差行放进整页
    connect(m_pTol, &QDoubleSpinBox::valueChanged, this, &CavityPage::onTolChanged);  // 20261031 ZJH 值变了写回容差

    // 20260928 ZJH ⑤ 核对
    auto* pVerifyRow = new QWidget(this);
    auto* pVerifyLayout = rowLayout(pVerifyRow);  // 20261031 ZJH 核对行横排
    m_pVerify = wrapLabel(pVerifyRow);            // 20261031 ZJH 核对结果文字
    m_pVerifyBtn = new QPushButton(tr("核对"), pVerifyRow);  // 20261031 ZJH 「核对」按钮
    m_pVerifyBtn->setToolTip(tr("在当前工作图上运行到本节点：几个穴有料、几个穴位外"));  // 20261031 ZJH 悬停说明核对做什么
    pVerifyLayout->addWidget(m_pVerify, 1);                     // 20261031 ZJH 结果占满剩余宽度
    pVerifyLayout->addWidget(m_pVerifyBtn);                     // 20261031 ZJH 按钮靠右
    pLayout->addWidget(pVerifyRow);  // 20261031 ZJH 核对行放进整页
    connect(m_pVerifyBtn, &QPushButton::clicked, this, [this] { emit verifyRequested(); });  // 20261031 ZJH 点了发「核对」

    m_pMessage = wrapLabel(this);    // 20261031 ZJH 最近一次动作的结果行
    m_pMessage->setObjectName(QStringLiteral("cavityMessage"));  // 20261031 ZJH 起对象名，便于测试与样式找到它
    pLayout->addWidget(m_pMessage);  // 20261031 ZJH 结果行放在最下面

    // 20260928 ZJH 提醒文字的颜色取主题令牌；换主题时跟着换（与提示行同一做法）
    const auto fnColor = [this, pStale] {
        const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 取当前主题的颜色令牌
        pStale->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorWarnText.name()));  // 20261031 ZJH 过期提醒用提醒色
        m_pTolHint->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorTextDim.name()));  // 20261031 ZJH 容差提示用次要色
    };
    fnColor();               // 20261031 ZJH 先按当前主题上一次色
    connect(&Theme::instance(), &Theme::changed, this, fnColor);  // 20261031 ZJH 切主题时重上色

    setView(CavityView{});   // 空视图：表空、过期行藏、核对写「还没核对」
}

// 20261031 ZJH 当前编号方式：下拉第二项是先列后行，其余先行后列
CavityOrder CavityPage::order() const { return m_pOrder->currentIndex() == 1 ? CavityOrder::ColMajor : CavityOrder::RowMajor; }

// 20261031 ZJH 当前起点角：按下拉下标换成枚举
CavityCorner CavityPage::corner() const {
    switch (m_pCorner->currentIndex()) {  // 20261031 ZJH 按下拉下标分派
    case 1:  return CavityCorner::TopRight;  // 20261031 ZJH 右上起
    case 2:  return CavityCorner::BottomLeft;  // 20261031 ZJH 左下起
    case 3:  return CavityCorner::BottomRight;  // 20261031 ZJH 右下起
    default: return CavityCorner::TopLeft;   // 0 或空
    }
}

// 20261031 ZJH 全量刷新页面：列表变了才重摆表格，容差值变了才改输入框
void CavityPage::setView(const CavityView& view) {
    // 20260928 ZJH 每轮试跑回来窗口都重喂一份。列表没变就不重摆表格——重摆会冲掉用户的选中与正在改的那一格
    const bool bListChanged = !sameCavities(m_view.vecCavities, view.vecCavities) || m_pTable->rowCount() != view.vecCavities.size();
    m_view = view;   // 记下：删 / 加 / 编号都在它上面算
    if (bListChanged) rebuildTable();  // 20261031 ZJH 列表变了才重摆表格
    // 20260928 ZJH 容差值没变就不碰输入框：setValue 即使同值也会重写框里的字，正在敲、还没回车的数会被冲掉
    const double dTolShown = std::max(0.0, view.dTol);
    if (std::abs(m_pTol->value() - dTolShown) > 1e-9) {  // 20261031 ZJH 框里的值与新值不同才改
        const QSignalBlocker blocker(m_pTol);   // 程序设值不回发 toleranceEdited
        m_pTol->setValue(dTolShown);            // 20261031 ZJH 设成新值
    }
    // 20261031 ZJH 容差提示：按容差、半间距与穴数给一句话
    m_pTolHint->setText(cavityToleranceText(view.dTol, halfMinSpacing(view.vecCavities), static_cast<int>(view.vecCavities.size())));
    m_pStaleRow->setVisible(view.bStale);       // 20261031 ZJH 模型改过才露出过期提醒
    if (!view.strVerify.isEmpty()) m_pVerify->setText(view.strVerify);  // 20261031 ZJH 有核对结果就显示它
    else if (view.vecCavities.isEmpty()) m_pVerify->setText(tr("还没示教穴位：本节点按找到的个数判"));  // 20261031 ZJH 没有穴：说明还没示教
    else m_pVerify->setText(tr("%1 个穴——点「核对」在当前工作图上跑一次").arg(view.vecCavities.size()));  // 20261031 ZJH 有穴没核对：提示去点核对
    refreshEnabled();  // 20261031 ZJH 按新内容刷新各按钮可用性
}

// 20261031 ZJH 设置忙状态并刷新按钮可用性
void CavityPage::setBusy(bool bBusy) {
    m_bBusy = bBusy;  // 20261031 ZJH 记下忙状态
    refreshEnabled();  // 20261031 ZJH 刷新按钮可用性
}

// 20261031 ZJH 摆最近一次动作的结果，出错时用不合格色
void CavityPage::setMessage(const QString& strText, bool bError) {
    m_pMessage->setText(strText);  // 20261031 ZJH 结果文字
    // 20261031 ZJH 出错用不合格色，否则清掉行内样式
    m_pMessage->setStyleSheet(bError ? QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorNgText.name()) : QString());
}

// 20261111 ZJH S2：表格最小高度 = 表头 + nRows 行 + 边框（行高取表自己的缺省行高，随字号 / 缩放走）
void CavityPage::setMinTableRows(int nRows) {
    const int nHeader = m_pTable->horizontalHeader()->sizeHint().height();   // 20261111 ZJH 表头高
    const int nRowH = m_pTable->verticalHeader()->defaultSectionSize();      // 20261111 ZJH 一行的缺省高
    m_pTable->setMinimumHeight(nHeader + std::max(1, nRows) * nRowH + 2 * m_pTable->frameWidth());   // 20261111 ZJH 至少露出这么多行
}

// 20261111 ZJH S2 修：表格与容差框强制退回此刻的值（见头文件）
void CavityPage::revertTable() {
    rebuildTable();   // 20261111 ZJH 表格按 m_view 重摆（在单元格信号里调时 rebuildTable 自己会推迟）
    const QSignalBlocker blocker(m_pTol);   // 20261111 ZJH 程序设值不回发 toleranceEdited
    m_pTol->setValue(std::max(0.0, m_view.dTol));   // 20261111 ZJH 容差框退回
}

// 20261031 ZJH 按当前穴位列表重摆表格，挡住程序设值引起的改格信号
void CavityPage::rebuildTable() {
    // 20261111 ZJH S2 修（评审未证实 1）：正在处理某格的 cellChanged 时不当场重摆——重摆会删掉那一格本身（它自己的信号还没返回）；推迟到下一拍再做
    if (m_bInCellSignal) {
        ++m_nDeferredRebuilds;   // 20261111 ZJH 记一次（用例读：正常的改格路径不该走到这里）
        QTimer::singleShot(0, this, [this] { rebuildTable(); });   // 20261111 ZJH 下一拍再摆
        return;
    }
    m_bFilling = true;   // 填表期间的 cellChanged 不是用户改的
    const QSignalBlocker blocker(m_pTable);  // 20261031 ZJH 填表期间挡住表格信号
    m_pTable->setRowCount(static_cast<int>(m_view.vecCavities.size()));  // 20261031 ZJH 行数等于穴数
    for (int i = 0; i < m_view.vecCavities.size(); ++i) {                // 20261031 ZJH 逐个穴填一行
        auto* pNo = new QTableWidgetItem(QString::number(i + 1));        // 20261031 ZJH 穴号（1 起）
        pNo->setFlags(pNo->flags() & ~Qt::ItemIsEditable);   // 号 = 数组顺序，不能直接改（要改用「重新编号」）
        m_pTable->setItem(i, kColNo, pNo);                   // 20261031 ZJH 放进号这一列
        // 20261031 ZJH 行坐标，两位小数
        m_pTable->setItem(i, kColRow, new QTableWidgetItem(QString::number(m_view.vecCavities[i].dRow, 'f', 2)));
        // 20261031 ZJH 列坐标，两位小数
        m_pTable->setItem(i, kColCol, new QTableWidgetItem(QString::number(m_view.vecCavities[i].dCol, 'f', 2)));
    }
    m_bFilling = false;  // 20261031 ZJH 填表结束
}

// 20261031 ZJH 用户改了某格的行或列：是数就写回穴位列表，不是数就退回原值
void CavityPage::onCellChanged(int nRow, int nCol) {
    if (m_bFilling || nRow < 0 || nRow >= m_view.vecCavities.size()) return;   // 程序填表 / 越界：不是用户改的
    if (nCol != kColRow && nCol != kColCol) return;  // 20261031 ZJH 只认行、列两列
    struct CellSignalGuard {   // 20261111 ZJH S2 修：本函数里（含它发出的 cavitiesEdited 被宿主同步处理时）不许当场重摆表格
        bool& b;
        explicit CellSignalGuard(bool& r) : b(r) { b = true; }
        ~CellSignalGuard() { b = false; }
    } guard(m_bInCellSignal);
    const QTableWidgetItem* pItem = m_pTable->item(nRow, nCol);                // 20261031 ZJH 被改的那一格
    bool bOk = false;  // 20261031 ZJH 能否转成数
    const double dValue = pItem ? pItem->text().trimmed().toDouble(&bOk) : 0.0;  // 20261031 ZJH 读出格子里的数
    if (!bOk || !std::isfinite(dValue)) {  // 20261031 ZJH 不是数或不是有限数
        // 20261031 ZJH 说明不是数，这个穴没改
        setMessage(tr("「%1」不是数——%2 号穴没改").arg(pItem ? pItem->text() : QString()).arg(nRow + 1), true);
        rebuildTable();   // 退回原值
        return;           // 20261031 ZJH 不写回
    }
    QVector<CavityPt> vec = m_view.vecCavities;  // 20261031 ZJH 拷一份当前列表
    CavityPt& pt = vec[nRow];                    // 20261031 ZJH 被改的那个穴
    if (nCol == kColRow) pt.dRow = dValue;       // 20261031 ZJH 改的是行
    else pt.dCol = dValue;                       // 20261031 ZJH 改的是列
    emit cavitiesEdited(vec, tr("改了 %1 号穴的位置").arg(nRow + 1));  // 20261031 ZJH 交给窗口写回，并给一句提示
}

// 20261031 ZJH 删掉表里选中的穴，后面的号往前补
void CavityPage::onDeleteSelected() {
    QVector<int> vecRows;   // 选中的行（去重、越界由 removeCavities 管）
    for (const QModelIndex& idx : m_pTable->selectionModel()->selectedRows()) vecRows << idx.row();  // 20261031 ZJH 收集选中的行号
    QStringList lstNo;      // 20261031 ZJH 删掉的穴号
    const QVector<CavityPt> vec = removeCavities(m_view.vecCavities, vecRows, &lstNo);               // 20261031 ZJH 算出删完的列表
    if (lstNo.isEmpty()) {  // 20261031 ZJH 一个都没删
        setMessage(tr("先在表里选中要删的穴"), true);  // 20261031 ZJH 提示先选中
        return;             // 20261031 ZJH 不写回
    }
    emit cavitiesEdited(vec, tr("删了 %1 号穴（后面的号往前补）").arg(lstNo.join(tr("、"))));  // 20261031 ZJH 交给窗口写回，提示删了哪几号
}

// 20261031 ZJH 确认后清空全部穴位，回到按找到的个数判
void CavityPage::onClear() {
    if (m_view.vecCavities.isEmpty()) return;  // 20261031 ZJH 本来就没有穴
    // 20260928 ZJH 标准按钮：Esc / × 算「否」（没有自定义按钮，不落逃逸键陷阱）
    // 20261031 ZJH 问用户是否确认清空，标准是否按钮
    // 20261112 ZJH 走查修复二项 4b：进程没装 Qt 译文，标准按钮不改字就是英文 Yes / No——仍用标准按钮（Esc / × 算「否」），只把字改成中文
    QMessageBox box(QMessageBox::Question, tr("清空穴位"),
                    tr("清空 %1 个穴位后，本节点回到按找到的个数判（不分穴位、不判空穴）。确定？").arg(m_view.vecCavities.size()),
                    QMessageBox::Yes | QMessageBox::No, this);   // 20261112 ZJH 问用户是否确认清空，标准是否按钮
    box.button(QMessageBox::Yes)->setText(tr("是"));   // 20261112 ZJH 「是」键文字（setButtonText 已弃用：改取按钮设字）
    box.button(QMessageBox::No)->setText(tr("否"));    // 20261112 ZJH 「否」键文字
    if (box.exec() != QMessageBox::Yes) return;  // 20261031 ZJH 用户没点「是」就不清
    emit cavitiesEdited({}, tr("清空了穴位：回到按找到的个数判"));  // 20261031 ZJH 交给窗口写回空列表
}

// 20261031 ZJH 按手填的行列加一个穴，太近已有穴时拒绝
void CavityPage::onAddByHand() {
    const CavityPt pt{m_pAddRow->value(), m_pAddCol->value()};  // 20261031 ZJH 手填的位置
    QVector<CavityPt> vec = m_view.vecCavities;                 // 20261031 ZJH 拷一份当前列表
    // 20260928 ZJH 拒重合的距离与算子归位同口径（容差钳到半间距）；一个穴都定不出间距时只拒完全重合
    const double dGap = std::max(cavityGap(vec, {}, m_view.dTol), 1.0);
    if (!addCavity(&vec, pt, dGap)) {  // 20261031 ZJH 太近已有穴，没加上
        // 20261031 ZJH 说明离已有穴太近，没加
        setMessage(tr("(%1, %2) 离已有的穴不到 %3 px——两个穴会抢同一个件，没加")
                       .arg(pt.dRow, 0, 'f', 1).arg(pt.dCol, 0, 'f', 1).arg(dGap, 0, 'f', 1), true);
        return;                        // 20261031 ZJH 不写回
    }
    emit cavitiesEdited(vec, tr("加了 %1 号穴").arg(vec.size()));  // 20261031 ZJH 交给窗口写回，提示加的是几号
}

// 20261031 ZJH 按选的方式给现有穴位重新排号
void CavityPage::onRenumber() {
    if (m_view.vecCavities.size() < 2) return;   // 零或一个穴：无号可排
    // 20261031 ZJH 行带宽度取半间距，按编号方式与起点角重排
    const QVector<CavityPt> vec = numberCavities(m_view.vecCavities, order(), corner(), halfMinSpacing(m_view.vecCavities));
    emit cavitiesEdited(vec, tr("按「%1 · %2」重新编号").arg(orderText(order()), cornerText(corner())));  // 20261031 ZJH 交给窗口写回，提示按什么方式排的
}

// 20261031 ZJH 容差框值变了：真变了才写回
void CavityPage::onTolChanged(double dValue) {
    if (std::abs(dValue - m_view.dTol) < 1e-9) return;   // 没变（程序设值已被 blocker 挡住，这里防回车重复提交）
    emit toleranceEdited(dValue);                        // 20261031 ZJH 交给窗口写回容差
}

// 20261031 ZJH 按忙不忙、有没有穴、有没有参考图算各按钮可用性
void CavityPage::refreshEnabled() {
    const bool bHas = !m_view.vecCavities.isEmpty();  // 20261031 ZJH 当前有没有穴
    m_pTeachRef->setEnabled(!m_bBusy && m_view.bHasRefImage);  // 20261031 ZJH 不忙且有参考图才能在参考图上示教
    m_pTeachRef->setToolTip(teachRefTip(m_view.bHasRefImage));  // 20261031 ZJH 悬停说明随有没有参考图换
    m_pTeachWork->setEnabled(!m_bBusy);                        // 20261031 ZJH 不忙就能在工作图上示教
    m_pRelocate->setEnabled(!m_bBusy && bHas);                 // 20261031 ZJH 有穴才能重新归位
    m_pRenumber->setEnabled(!m_bBusy && m_view.vecCavities.size() >= 2);  // 20261031 ZJH 至少两个穴才谈得上重新编号
    m_pTable->setEnabled(!m_bBusy);           // 20261031 ZJH 忙时表格整个禁用
    m_pDelete->setEnabled(!m_bBusy && bHas);  // 20261031 ZJH 有穴才能删
    m_pClear->setEnabled(!m_bBusy && bHas);   // 20261031 ZJH 有穴才能清空
    m_pMerge->setEnabled(!m_bBusy && bHas);   // 没有穴时「补」就是示教：用上面两颗
    m_pAdd->setEnabled(!m_bBusy);             // 20261031 ZJH 不忙就能手填加穴
    m_pTol->setEnabled(!m_bBusy);             // 20261031 ZJH 不忙就能改容差
    m_pVerifyBtn->setEnabled(!m_bBusy && bHas);  // 20261031 ZJH 有穴才能核对
}

}   // namespace quartz::ui
