// 20260914 ZJH M1-T7c：向导视图（见 FlowListView.h 头注）。只摆与转发；行内容在 FlowListRows
// 20261104 ZJH S2（设计 2026-11-03-quartz-field-layout-design §4 P1「左栏」，原型 flowList）：四列表（序 / 节点 / 结果 / 耗时）改成一列、
// 每行由代理画成一张小卡片——状态点、工具名（并列分支带「并列」签）、类别、一行结果、耗时；并列分支缩进，上方一行说接在谁后面
#include "FlowListView.h"
#include "RunSummary.h"   // 20260925 ZJH A6：档位→颜色（resultToneColor）
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-g：空状态图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-g：空状态
#include "UiMetrics.h"       // 20261028 ZJH P3-i：边距 / 间隔取刻度令牌
#include "ToolCatalog.h"
#include "EditorKeys.h"   // 20260925 ZJH A4：菜单右侧标的按键
#include "FlowCanvas.h"   // 20261104 ZJH S2：FlowCanvas::kMimeToolType——工具库的拖拽负载（几处只共享这一个常量）
#include "Icons.h"        // 20261104 ZJH S2：上方那一行行首的子项箭头（themedIcon）

#include <QCoreApplication>   // 20261104 ZJH S2：代理里画的字走翻译（代理不是 QObject 子类的 tr 上下文）
#include <QContextMenuEvent>
#include <QDragEnterEvent>    // 20261104 ZJH S2：工具库拖来的工具（拖进 / 拖动 / 拖出）
#include <QDropEvent>         // 20261104 ZJH S2：松手
#include <QMimeData>          // 20261104 ZJH S2：拖拽负载
#include <QHeaderView>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>       // 20261104 ZJH S2：卡片圆角
#include <QSignalBlocker>
#include <QStyledItemDelegate>   // 20261104 ZJH S2：每行画成卡片
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>          // 20261104 ZJH S2：std::max

namespace quartz::ui {

namespace {
constexpr int kColCard = 0;    // 20261104 ZJH S2：只剩一列，整行就是一张卡片（原来四列：序号、节点名、结果、耗时）
constexpr int kIndentPx = 16;  // 20261104 ZJH S2：缩一级让出多少逻辑像素（原型 .branch 是 22，左栏只有 3 列宽，收一点）
constexpr int kCardGap = 4;    // 20261104 ZJH S2：相邻两张卡片之间的缝（原型 margin-bottom 6，表格行紧，收一点）
constexpr int kCardPadV = 5;   // 20261104 ZJH S2：卡片里上下留白
constexpr int kCardPadH = 8;   // 20261104 ZJH S2：卡片里左右留白（原型 padding 6 8）
constexpr int kDotPx = 9;      // 20261104 ZJH S2：状态点直径（原型 .dot 9 px）
constexpr int kDotCol = 18;    // 20261104 ZJH S2：状态点那一列宽（名字、结果从这之后起，两行对齐）
constexpr int kLineGap = 2;    // 20261104 ZJH S2：上下两行字之间
constexpr int kSelBarPx = 3;   // 20261104 ZJH S2：选中卡片左边那根强调条（原型 inset 3px）
constexpr int kLinkIconPx = 12;   // 20261104 ZJH S2：上方那一行行首子项箭头的边长（配辅助字号）

// 20261104 ZJH S2：工具名用表格字体加粗（原型 .nm 粗体）
QFont nameFont(const QFont& fontBase) {
    QFont f = fontBase;   // 20261104 ZJH 跟着表格字体
    f.setBold(true);      // 20261104 ZJH 加粗
    return f;             // 20261104 ZJH 交回
}

// 20261104 ZJH S2：类别、结果、耗时、上方那一行用辅助字号（原型 12 px 次要字）
QFont smallFont() {
    return Theme::fontFor(Theme::instance().tokens(), FontRole::Caption);   // 20261104 ZJH 辅助字号（9 pt）
}

// 20261104 ZJH S2：一行卡片要多高——上方那一行（有的话）+ 两行字 + 上下留白 + 卡片间的缝
int rowHeightOf(const FlowListRow& r, const QFont& fontBase) {
    const QFontMetrics fmName(nameFont(fontBase));   // 20261104 ZJH 第一行（工具名）的字高
    const QFontMetrics fmSmall(smallFont());         // 20261104 ZJH 第二行与上方那一行的字高
    int nHeight = kCardGap + 2 * kCardPadV + fmName.height() + kLineGap + fmSmall.height();   // 20261104 ZJH 卡片本身
    if (!r.strLink.isEmpty()) nHeight += fmSmall.height() + kLineGap;   // 20261104 ZJH 有上方那一行：再高一行
    return nHeight;   // 20261104 ZJH 交回
}

// 20261104 ZJH S2：一行的悬停全文——显示名 · 类型（原来挂在节点格上）、接在谁后面、类别 · 结果 · 耗时、算子写的原因全文
QString rowToolTip(const FlowListRow& r) {
    QString strTip = QStringLiteral("%1 · %2").arg(ToolCatalog::info(r.strType).strDisplay, r.strType);   // 20261104 ZJH 显示名 · 类型（同原来节点格的悬停）
    if (!r.strLink.isEmpty()) strTip += QLatin1Char('\n') + r.strLink;   // 20261104 ZJH 接在谁后面（省略了也看得全）
    strTip += QLatin1Char('\n') + r.strCategory + QStringLiteral(" · ") + flowRowResultText(r) + QStringLiteral(" · ") + flowRowTimeText(r);   // 20261104 ZJH 类别 · 结果 · 耗时
    if (!r.strError.isEmpty()) strTip += QLatin1Char('\n') + r.strError;   // 20261104 ZJH 有错误说明的放进悬停（原来挂在结果格上）
    return strTip;   // 20261104 ZJH 交回
}

// 20261104 ZJH S2：把一行画成一张小卡片的代理（数据取宿主的行表：行号与行表下标一一对应）
class FlowRowDelegate : public QStyledItemDelegate {
public:
    // 20261104 ZJH 记下行表与「插入线画在哪一行下面」（都不拥有，宿主的成员）
    FlowRowDelegate(const QVector<FlowListRow>* pRows, const int* pDropRow, QObject* pParent)
        : QStyledItemDelegate(pParent), m_pRows(pRows), m_pDropRow(pDropRow),
          m_iconLink(themedIcon(QString::fromLatin1(icons::kSubItem), IconTone::Dim)) {}   // 20261104 ZJH 子项箭头建一次（图标引擎画的那一刻取主题色）

    // 20261104 ZJH 行高（表格按 setRowHeight 摆，这里给同一个数，别处问到也一致）
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const int nRow = index.row();   // 20261104 ZJH 第几行
        if (!m_pRows || nRow < 0 || nRow >= static_cast<int>(m_pRows->size())) return QStyledItemDelegate::sizeHint(option, index);   // 20261104 ZJH 行表没跟上：退回缺省
        return QSize(option.rect.width(), rowHeightOf(m_pRows->at(nRow), option.font));   // 20261104 ZJH 宽随列，高按内容
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override;   // 20261104 ZJH 画一张卡片

private:
    const QVector<FlowListRow>* m_pRows = nullptr;   // 20261104 ZJH 宿主的行表
    const int* m_pDropRow = nullptr;                 // 20261104 ZJH 宿主记的插入线行号（-1 = 没在拖）
    QIcon m_iconLink;                                // 20261104 ZJH 上方那一行行首的子项箭头
};

// 20261104 ZJH S2：画一张卡片（原型 .frow：左状态点、名字粗体、类别右上；第二行结果（按档上色）、耗时右下；选中强调边 + 淡底 + 左强调条）
void FlowRowDelegate::paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    const int nRow = index.row();   // 20261104 ZJH 第几行
    if (!m_pRows || nRow < 0 || nRow >= static_cast<int>(m_pRows->size())) return;   // 20261104 ZJH 行表没跟上：不画
    const FlowListRow& r = m_pRows->at(nRow);              // 20261104 ZJH 这一行
    const ThemeTokens& t = Theme::instance().tokens();     // 20261104 ZJH 主题令牌（每次现取：换主题不用重建）
    const QFont fontName = nameFont(option.font);          // 20261104 ZJH 名字字体
    const QFont fontSmall = smallFont();                   // 20261104 ZJH 辅助字体
    const QFontMetrics fmName(fontName);                   // 20261104 ZJH 名字量宽
    const QFontMetrics fmSmall(fontSmall);                 // 20261104 ZJH 辅助字量宽
    p->save();                                             // 20261104 ZJH 画完还原画笔
    p->setRenderHint(QPainter::Antialiasing, true);        // 20261104 ZJH 圆角与圆点抗锯齿
    // 20261104 ZJH 左右各让 4、按缩进再让、底下留缝
    QRect rcCard = option.rect.adjusted(uiTokens().nSpace1 + r.nIndent * kIndentPx, 0, -uiTokens().nSpace1, -kCardGap);
    // 20261104 ZJH 上方那一行「↳ 和 X 并列，都接在 Y 后面」：行首子项图标（原型的 ↳；P3-b 起符号不进字面量）、字次要色、放不下省略
    if (!r.strLink.isEmpty()) {
        const QRect rcLink(rcCard.left() + kCardPadH, rcCard.top(), std::max(0, rcCard.width() - kCardPadH), fmSmall.height());   // 20261104 ZJH 与卡片里的字对齐
        const int nIconPx = std::min(kLinkIconPx, fmSmall.height());                                 // 20261104 ZJH 图标不高过这一行字
        m_iconLink.paint(p, QRect(rcLink.left(), rcLink.center().y() - nIconPx / 2, nIconPx, nIconPx));   // 20261104 ZJH 子项箭头（次要色，画的那一刻按主题取色）
        const QRect rcLinkText = rcLink.adjusted(nIconPx + uiTokens().nSpace1, 0, 0, 0);             // 20261104 ZJH 字从图标后面起
        p->setFont(fontSmall);                                                                       // 20261104 ZJH 辅助字号
        p->setPen(t.colorTextDim);                                                                   // 20261104 ZJH 次要字色
        p->drawText(rcLinkText, Qt::AlignLeft | Qt::AlignVCenter, fmSmall.elidedText(r.strLink, Qt::ElideRight, std::max(0, rcLinkText.width())));   // 20261104 ZJH 画
        rcCard.setTop(rcLink.bottom() + 1 + kLineGap);                                               // 20261104 ZJH 卡片从它下面起
    }
    const bool bSelected = option.state.testFlag(QStyle::State_Selected);   // 20261104 ZJH 这一行选着
    QColor colBg = t.colorRaised;        // 20261104 ZJH 卡片底：凸起色
    QColor colBorder = t.colorBorder;    // 20261104 ZJH 卡片边：边框色
    // 20261104 ZJH 选中：强调色描边、强调色淡底（原型 accent-soft）
    if (bSelected) {
        colBg = t.colorAccent;           // 20261104 ZJH 淡底取强调色……
        colBg.setAlpha(46);              // 20261104 ZJH ……约 18% 不透明（深浅两套上都看得出又不压字）
        colBorder = t.colorAccent;       // 20261104 ZJH 边换强调色
    }
    QPainterPath path;                   // 20261104 ZJH 卡片轮廓
    path.addRoundedRect(QRectF(rcCard).adjusted(0.5, 0.5, -0.5, -0.5), t.nRadiusPx, t.nRadiusPx);   // 20261104 ZJH 半像素对齐，1 px 边不糊
    p->fillPath(path, colBg);            // 20261104 ZJH 填底
    p->setPen(QPen(colBorder, 1.0));     // 20261104 ZJH 1 px 边
    p->setBrush(Qt::NoBrush);            // 20261104 ZJH 只描边
    p->drawPath(path);                   // 20261104 ZJH 描边
    // 20261104 ZJH 选中：左边一根强调条（裁在卡片圆角里）
    if (bSelected) {
        p->save();                       // 20261104 ZJH 裁剪只管这一笔
        p->setClipPath(path);            // 20261104 ZJH 裁到卡片里
        p->fillRect(QRect(rcCard.left(), rcCard.top(), kSelBarPx, rcCard.height()), t.colorAccent);   // 20261104 ZJH 强调条
        p->restore();                    // 20261104 ZJH 收回裁剪
    }
    const QRect rcIn = rcCard.adjusted(kCardPadH, kCardPadV, -kCardPadH, -kCardPadV);                       // 20261104 ZJH 卡片里能写字的地方
    const QRect rcLine1(rcIn.left(), rcIn.top(), rcIn.width(), fmName.height());                            // 20261104 ZJH 第一行：点、名字、类别
    const QRect rcLine2(rcIn.left(), rcLine1.bottom() + 1 + kLineGap, rcIn.width(), fmSmall.height());      // 20261104 ZJH 第二行：结果、耗时
    const ResultTone tone = flowRowResultTone(r);              // 20261104 ZJH 这一轮的档（同结果列、「最近一次」）
    const QColor colTone = resultToneColor(tone, t);          // 20261104 ZJH 档的颜色
    // 20261104 ZJH 状态点：按档上色（没跑 / 停用是次要色）
    p->setPen(Qt::NoPen);                                                                   // 20261104 ZJH 不描边
    p->setBrush(colTone);                                                                   // 20261104 ZJH 档色
    p->drawEllipse(QPointF(rcLine1.left() + kDotPx / 2.0, rcLine1.center().y() + 0.5), kDotPx / 2.0, kDotPx / 2.0);   // 20261104 ZJH 竖直居中在第一行
    p->setBrush(Qt::NoBrush);                                                               // 20261104 ZJH 后面只写字、描框
    // 20261104 ZJH 类别：第一行右边、次要字色
    p->setFont(fontSmall);                                                                  // 20261104 ZJH 辅助字号
    const int nCatW = fmSmall.horizontalAdvance(r.strCategory);                            // 20261104 ZJH 类别宽
    const QRect rcCat(rcLine1.right() + 1 - nCatW, rcLine1.top(), nCatW, rcLine1.height());   // 20261104 ZJH 靠右
    p->setPen(t.colorTextDim);                                                              // 20261104 ZJH 次要字色
    p->drawText(rcCat, Qt::AlignRight | Qt::AlignVCenter, r.strCategory);                   // 20261104 ZJH 画
    // 20261104 ZJH 名字（停用的带「（已停用）」、整行压暗）+ 并列签；放不下名字先省略，签不省
    const int nNameLeft = rcLine1.left() + kDotCol;                                                         // 20261104 ZJH 名字从点那一列之后起
    const QString strTag = r.bBranch ? QCoreApplication::translate("quartz::ui::FlowListView", "并列") : QString();   // 20261104 ZJH 原型 .btag
    const int nTagW = strTag.isEmpty() ? 0 : fmSmall.horizontalAdvance(strTag) + 2 * uiTokens().nSpace1;  // 20261104 ZJH 签宽（左右各留 4）
    const int nTagRoom = nTagW > 0 ? nTagW + uiTokens().nSpace1 : 0;                                        // 20261104 ZJH 签连同它前面的缝
    const int nNameMax = std::max(0, rcCat.left() - uiTokens().nSpace2 - nNameLeft - nTagRoom);             // 20261104 ZJH 名字最多能占多宽
    // 20261104 ZJH 停用：名字后面标出（同原来节点格的写法）
    const QString strName = r.bEnabled ? r.strName : r.strName + QCoreApplication::translate("quartz::ui::FlowListView", "（已停用）");
    const QString strNameShown = fmName.elidedText(strName, Qt::ElideRight, nNameMax);                     // 20261104 ZJH 放不下省略
    const QRect rcName(nNameLeft, rcLine1.top(), fmName.horizontalAdvance(strNameShown), rcLine1.height()); // 20261104 ZJH 名字实际占的宽
    p->setFont(fontName);                                                                                   // 20261104 ZJH 粗体
    p->setPen(r.bEnabled ? t.colorText : t.colorTextDim);                                                   // 20261104 ZJH 停用压暗
    p->drawText(rcName, Qt::AlignLeft | Qt::AlignVCenter, strNameShown);                                    // 20261104 ZJH 画
    // 20261104 ZJH 并列签：强调色细框 + 强调色小字
    if (nTagW > 0) {
        const QRect rcTag(rcName.right() + 1 + uiTokens().nSpace1, rcLine1.center().y() - fmSmall.height() / 2, nTagW, fmSmall.height());   // 20261104 ZJH 紧跟名字
        p->setFont(fontSmall);                                                                                  // 20261104 ZJH 辅助字号
        p->setPen(QPen(t.colorAccent, 1.0));                                                                    // 20261104 ZJH 强调色
        p->drawRoundedRect(QRectF(rcTag).adjusted(0.5, 0.5, -0.5, -0.5), t.nRadiusSm, t.nRadiusSm);             // 20261104 ZJH 细框
        p->drawText(rcTag, Qt::AlignCenter, strTag);                                                            // 20261104 ZJH 签字
    }
    // 20261104 ZJH 第二行：耗时右边、次要字色；一行结果左边（与名字对齐）、按档上色，放不下省略
    p->setFont(fontSmall);                                                                       // 20261104 ZJH 辅助字号
    const QString strTime = flowRowTimeText(r);                                                  // 20261104 ZJH 耗时（同结果列口径：没跑 / 跳过「—」）
    const int nTimeW = fmSmall.horizontalAdvance(strTime);                                       // 20261104 ZJH 耗时宽
    const QRect rcTime(rcLine2.right() + 1 - nTimeW, rcLine2.top(), nTimeW, rcLine2.height());   // 20261104 ZJH 靠右
    p->setPen(t.colorTextDim);                                                                   // 20261104 ZJH 次要字色
    p->drawText(rcTime, Qt::AlignRight | Qt::AlignVCenter, strTime);                             // 20261104 ZJH 画
    const QRect rcResult(nNameLeft, rcLine2.top(), std::max(0, rcTime.left() - uiTokens().nSpace2 - nNameLeft), rcLine2.height());   // 20261104 ZJH 结果占剩下的
    p->setPen(r.bEnabled ? colTone : t.colorTextDim);                                            // 20261104 ZJH 按档上色（停用压暗）
    p->drawText(rcResult, Qt::AlignLeft | Qt::AlignVCenter, fmSmall.elidedText(flowRowLineText(r), Qt::ElideRight, rcResult.width()));   // 20261104 ZJH 画
    // 20261104 ZJH 拖着工具经过这一行：卡片下沿的缝里画一根强调色插入线（松手插在它后面，同画布上的插入线）
    if (m_pDropRow && *m_pDropRow == nRow) {
        const int nLineY = rcCard.bottom() + kCardGap / 2;                                        // 20261104 ZJH 缝的中间
        p->fillRect(QRect(rcCard.left(), nLineY - 1, rcCard.width(), 2), t.colorAccent);          // 20261104 ZJH 2 px 强调色线
    }
    p->restore();   // 20261104 ZJH 还原画笔
}
}   // namespace

// 20261031 ZJH 构造：标题、表格、空状态、底部提示行自上而下排一列
FlowListView::FlowListView(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 竖排布局，本部件自己当容器
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20261031 ZJH 贴边，外围留白由宿主给
    pLayout->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：标题、表、提示之间 4 px（原 2，取刻度令牌）
    m_pTitle = new QLabel(tr("流程"), this);  // 20261031 ZJH 栏标题（20261104 ZJH S2：存成员，宿主接管时藏）
    m_pTitle->setContentsMargins(uiTokens().nSpace2, uiTokens().nSpace1, uiTokens().nSpace2, 0);   // 20261028 ZJH P3-i：左右 8、上 4（原 6 / 4，取刻度令牌）
    pLayout->addWidget(m_pTitle);                 // 20261031 ZJH 标题放最上面

    // 20261104 ZJH S2：一列（原来 0 行 4 列：序 / 节点 / 结果 / 耗时），行在 setRows 里按流程现建；每行由代理画成卡片
    m_pTable = new QTableWidget(0, 1, this);
    m_pTable->setObjectName(QStringLiteral("flowListTable"));      // 20261104 ZJH 用例与样式按名字找
    m_pTable->horizontalHeader()->hide();                          // 20261104 ZJH 卡片自己写清每样是什么，不要表头
    m_pTable->horizontalHeader()->setSectionResizeMode(kColCard, QHeaderView::Stretch);   // 20261104 ZJH 卡片吃满宽
    m_pTable->verticalHeader()->setVisible(false);  // 20261031 ZJH 不要左侧行号头
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261031 ZJH 点一格选中整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);  // 20261031 ZJH 一次只选一个节点，与画布选中对应
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);    // 20261031 ZJH 只读表，改名走右键菜单
    m_pTable->setShowGrid(false);  // 20261031 ZJH 不画格线，看着像清单
    m_pTable->setFrameShape(QFrame::NoFrame);                                       // 20261104 ZJH 卡片自己有边，表不再套框
    m_pTable->setWordWrap(false);                                                   // 20261104 ZJH 卡片里的字放不下省略，不折行
    m_pTable->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);            // 20261104 ZJH 行高不一（带上方那一行的高），按像素滚才不跳
    m_pTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);                // 20261104 ZJH 一列吃满宽，不要横滚动条
    m_pTable->setItemDelegate(new FlowRowDelegate(&m_vecRows, &m_nDropRow, m_pTable));   // 20261104 ZJH 每行画成卡片（代理归表格所有）
    // 20261104 ZJH 表格画每一格之前先按样式画一层行底（应用样式表 QTableWidget::item:selected 是整行实心选中色、原生样式是系统高亮色），
    // 会把卡片整个压成一块蓝——这张表的格子底一律透明，选中 / 悬停的样子全由代理画（强调边 + 淡底 + 左强调条）。对象名选择器，控件自己的样式表优先。
    // 行底那一层（PE_PanelItemViewRow）不认 ::item 规则、按调色板的高亮色填，所以连选中底色一起设透明
    m_pTable->setStyleSheet(QStringLiteral("QTableWidget#flowListTable { selection-background-color: transparent; }"
                                           " QTableWidget#flowListTable::item, QTableWidget#flowListTable::item:selected, QTableWidget#flowListTable::item:hover"
                                           " { background: transparent; border: none; }"));
    // 20261104 ZJH S2：接工具库拖来的工具——视口上的拖放由本部件的事件过滤接（表格自己的拖放模式不开：它只认自家模型的格式）；
    // 清单空着时落在空状态上，由本部件自己接
    m_pTable->viewport()->setAcceptDrops(true);       // 20261104 ZJH 视口收拖放
    m_pTable->viewport()->installEventFilter(this);   // 20261104 ZJH 本部件先看
    setAcceptDrops(true);                             // 20261104 ZJH 空状态那一块（它不收拖放，冒到本部件）
    // 20261031 ZJH 悬停说明：列表的点击、双击与右键各做什么
    // 20261104 ZJH S2：双击改成同画布上双击；只运行本节点留在右键
    m_pTable->setToolTip(tr("按执行顺序列出流程里的工具；点一行 = 选中它；双击 = 同画布上双击；"
                            "右键：只运行本节点 / 运行到此 / 停用启用 / 上移下移 / 重命名 / 删除"));
    pLayout->addWidget(m_pTable, 1);   // 20261031 ZJH 表格占满中间的伸缩空间
    // 20261028 ZJH P3-g（审核 V12）：流程里一个节点都没有时，表格换成空状态（原来空表 + 底部一行字）
    m_pEmpty = new EmptyState(this);   // 20261028 ZJH 空状态（归本部件所有）
    m_pEmpty->setContent(QString::fromLatin1(icons::kListTree), tr("还没有节点"), tr("从上面的工具箱拖一个进画布"));   // 20261028 ZJH 图标 + 标题 + 下一步
    m_pEmpty->hide();                    // 20261028 ZJH applyFooter 按有没有行换
    pLayout->addWidget(m_pEmpty, 1);   // 20261028 ZJH 与表格同一格位（两者只露一个）

    m_pHint = new QLabel(this);        // 20261031 ZJH 底部提示行，文字由 applyFooter 填
    m_pHint->setContentsMargins(uiTokens().nSpace2, 0, uiTokens().nSpace2, uiTokens().nSpace1);   // 20261028 ZJH P3-i：左右 8、下 4（原 6 / 4，取刻度令牌）
    m_pHint->setWordWrap(true);        // 20261031 ZJH 合计文字长时换行而不撑宽
    pLayout->addWidget(m_pHint);       // 20261031 ZJH 摆在最底下

    // 20260914 ZJH 选中变化 → 发节点名（setCurrentNode 期间不发：那是画布来的同步，回发就是互相触发）
    connect(m_pTable, &QTableWidget::itemSelectionChanged, this, [this] {
        if (m_bSettingCurrent) return;  // 20261031 ZJH 画布同步过来的选中不回发，免得两边来回触发
        emit nodeSelected(currentNode());  // 20261031 ZJH 把当前选中的节点名告诉宿主，空串表示取消选中
    });
    // 20261104 ZJH S2：鼠标点了一行（cellClicked 只由用户点击触发；点已选中的那行也发）——宿主当成「在工具流程上点了它」
    connect(m_pTable, &QTableWidget::cellClicked, this, [this](int nRow, int) {
        const QString strNode = nodeAtRow(nRow);            // 20261104 ZJH 点的那行的节点名
        if (!strNode.isEmpty()) emit rowClicked(strNode);   // 20261104 ZJH 行号对得上才报
    });
    // 20261031 ZJH 双击一行：只运行这个节点
    // 20261104 ZJH S2（主控 11-04「列表里双击 = 画布双击」）：改成同画布上双击这个工具（编辑器选中它、没建过模的模板类进框选）；只运行本节点留在右键
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        const QString strNode = nodeAtRow(nRow);  // 20261031 ZJH 双击的那行对应的节点名
        // 20260918 ZJH 用户 09-18「单个节点运行」：双击跟着卡片的运行键一起改语义，两处手感一致（20261104 ZJH S2：卡片双击 09-19 起已改成打开它，这里跟上）
        if (strNode.isEmpty()) return;                  // 20261104 ZJH 行号对不上：不报
        // 20261104 ZJH P1 评审第 9 条：只在宿主接管（工具流程区「列表」）时同画布双击；独立编辑器左栏照旧只运行本节点
        if (m_bHosted) emit nodeActivated(strNode);     // 20261104 ZJH 宿主接管：画布双击那一路
        else emit runOnlyNodeRequested(strNode);        // 20261104 ZJH 独立编辑器：原来的只运行本节点
    });
    connect(&Theme::instance(), &Theme::changed, this, &FlowListView::repaintTheme);  // 20261031 ZJH 主题换了整表重摆，色点与结果色跟着换
    setRows({});  // 20261031 ZJH 起始空表：此时显示空状态
}

// 20261031 ZJH 全量刷新行表：重建全部单元格并按名字找回原来的选中
void FlowListView::setRows(const QVector<FlowListRow>& vecRows) {
    const QString strKeep = currentNode();   // 保住选中：按名字找回来
    m_vecRows = vecRows;                     // 20261031 ZJH 记下行表，行号换节点名靠它（20261104 ZJH S2：代理也按它画）
    {
        const QSignalBlocker blocker(m_pTable);         // 20261031 ZJH 重建期间挡住表格信号，不让选中变化往外发
        m_pTable->setRowCount(static_cast<int>(vecRows.size()));  // 20261031 ZJH 行数与行表对齐，多的删、少的补
        // 20261104 ZJH S2：每行一格——字是工具名（读屏、按字找）、悬停是全文；画由代理按行表来
        for (int i = 0; i < static_cast<int>(vecRows.size()); ++i) {
            const FlowListRow& r = vecRows[i];                       // 20261031 ZJH 这一行的数据
            QTableWidgetItem* pItem = m_pTable->item(i, kColCard);   // 20261104 ZJH 已有的格（行数没变时复用，不逐项新建）
            if (!pItem) {                                            // 20261104 ZJH 没有：建一格
                pItem = new QTableWidgetItem();                      // 20261104 ZJH 新格
                m_pTable->setItem(i, kColCard, pItem);               // 20261031 ZJH 交给表格，表格接管单元格的释放
            }
            pItem->setText(r.strName);                               // 20261104 ZJH 工具名
            pItem->setToolTip(rowToolTip(r));                        // 20261104 ZJH 悬停全文
        }
    }
    applyRowHeights();                // 20261104 ZJH S2：按每行要画的东西定行高
    m_pTable->viewport()->update();   // 20261104 ZJH S2：行数没变时格子不重建，代理画的内容要手动请重画
    applyFooter();   // 20260925 ZJH A6：底部那一行（流程为空时是「还没有节点…」，否则是本地试跑合计）
    setCurrentNode(strKeep);  // 20261031 ZJH 按刷新前记下的名字找回选中，找不到就清空
}

// 20261104 ZJH S2：行高——带上方那一行的高一行；字体换了（换主题）跟着重算
void FlowListView::applyRowHeights() {
    for (int i = 0; i < static_cast<int>(m_vecRows.size()); ++i) {   // 20261104 ZJH 逐行
        m_pTable->setRowHeight(i, rowHeightOf(m_vecRows[i], m_pTable->font()));   // 20261104 ZJH 与代理的 sizeHint 同一个数
    }
}

// 20261031 ZJH 画布选中变化后同步高亮对应行，不回发 nodeSelected
void FlowListView::setCurrentNode(const QString& strNode) {
    m_bSettingCurrent = true;  // 20261031 ZJH 置标志：这期间的选中变化是同步来的
    const QSignalBlocker blocker(m_pTable);  // 20261031 ZJH 挡住表格信号，双保险
    m_pTable->clearSelection();              // 20261031 ZJH 先清掉旧选中，名字为空或找不到时就停在这里
    // 20261031 ZJH 按名字找到那一行选中
    for (int i = 0; i < m_vecRows.size(); ++i) {
        if (m_vecRows[i].strName == strNode) { m_pTable->selectRow(i); break; }  // 20261031 ZJH 找到就选中整行并停止查找
    }
    m_bSettingCurrent = false;  // 20261031 ZJH 同步完成，恢复正常转发
    m_pTable->viewport()->update();   // 20261104 ZJH S2：挡着信号改的选中，代理画的选中样子要手动请重画
}

// 20261031 ZJH 读当前选中行对应的节点名
QString FlowListView::currentNode() const {
    const QList<QTableWidgetItem*> lstSel = m_pTable->selectedItems();  // 20261031 ZJH 整行选中，取到的是这一行的几个单元格
    if (lstSel.isEmpty()) return QString();  // 20261031 ZJH 没有选中返回空串
    return nodeAtRow(lstSel.first()->row());  // 20261031 ZJH 任取一格的行号换节点名
}

// 20261031 ZJH 行号换节点名，越界返回空串
QString FlowListView::nodeAtRow(int nRow) const {
    if (nRow < 0 || nRow >= m_vecRows.size()) return QString();  // 20261031 ZJH 越界：可能是表格还没跟上行表
    return m_vecRows[nRow].strName;  // 20261031 ZJH 返回这一行的节点名
}

// 20261104 ZJH S2：用例口——某一行的数据（越界交空行）
FlowListRow FlowListView::row(int nRow) const {
    return nRow >= 0 && nRow < static_cast<int>(m_vecRows.size()) ? m_vecRows.at(nRow) : FlowListRow{};   // 20261104 ZJH 越界：空行（名字为空）
}

// 20261104 ZJH S2：用例口——点一行，与鼠标同一条路：选中这一行（选中变了发 nodeSelected），再报点击（rowClicked）
bool FlowListView::clickRow(int nRow) {
    if (nodeAtRow(nRow).isEmpty()) return false;   // 20261104 ZJH 越界：没这一行
    m_pTable->selectRow(nRow);                     // 20261104 ZJH 鼠标按下那一下（选中变了走 itemSelectionChanged）
    emit m_pTable->cellClicked(nRow, kColCard);    // 20261104 ZJH 鼠标松开那一下（表格的点击信号，接线同上）
    return true;                                   // 20261104 ZJH 点上了
}

// 20261104 ZJH S2：用例口——双击一行，与鼠标同一条路（表格的双击信号）
bool FlowListView::doubleClickRow(int nRow) {
    if (nodeAtRow(nRow).isEmpty()) return false;        // 20261104 ZJH 越界：没这一行
    emit m_pTable->cellDoubleClicked(nRow, kColCard);   // 20261104 ZJH 接线同鼠标双击
    return true;                                        // 20261104 ZJH 双击上了
}

// 20261104 ZJH S2：表格视口上的拖放——工具库拖来的工具：经过哪一行就在它下面画插入线，松手插到那一行的工具后面；落在最后一行下面的空白 = 插到最后
bool FlowListView::eventFilter(QObject* pWatched, QEvent* pEvent) {
    if (pWatched != m_pTable->viewport()) return QWidget::eventFilter(pWatched, pEvent);   // 20261104 ZJH 只管表格视口
    const QLatin1String strMime(FlowCanvas::kMimeToolType);   // 20261104 ZJH 工具库的拖拽负载（与画布共用这一个常量）
    // 20261104 ZJH 按事件种类分
    switch (pEvent->type()) {
    case QEvent::DragEnter:   // 20261104 ZJH 拖进来（QDragEnterEvent 派生自 QDragMoveEvent）
    case QEvent::DragMove: {  // 20261104 ZJH 拖动中
        auto* pDrag = static_cast<QDragMoveEvent*>(pEvent);   // 20261104 ZJH 两种都按拖动事件读
        if (!pDrag->mimeData() || !pDrag->mimeData()->hasFormat(strMime)) return false;   // 20261104 ZJH 不是工具库拖来的：交给表格（它不收）
        pDrag->acceptProposedAction();                                            // 20261104 ZJH 收（光标显示能放）
        const int nRow = m_pTable->rowAt(pDrag->position().toPoint().y());       // 20261104 ZJH 落点那一行（空白 = -1）
        const int nLine = nRow >= 0 ? nRow : static_cast<int>(m_vecRows.size()) - 1;   // 20261104 ZJH 空白 = 插到最后：线画在最后一行下面
        if (nLine != m_nDropRow) {                                                // 20261104 ZJH 换了行才重画
            m_nDropRow = nLine;                                                   // 20261104 ZJH 记下
            m_pTable->viewport()->update();                                       // 20261104 ZJH 重画插入线
        }
        return true;   // 20261104 ZJH 本部件处理了
    }
    case QEvent::DragLeave:   // 20261104 ZJH 拖出去：收掉插入线
        m_nDropRow = -1;                   // 20261104 ZJH 不在拖
        m_pTable->viewport()->update();    // 20261104 ZJH 重画
        return false;                      // 20261104 ZJH 表格照常收尾
    case QEvent::Drop: {   // 20261104 ZJH 松手
        auto* pDrop = static_cast<QDropEvent*>(pEvent);    // 20261104 ZJH 放下事件
        m_nDropRow = -1;                                   // 20261104 ZJH 收掉插入线
        m_pTable->viewport()->update();                    // 20261104 ZJH 重画
        if (!pDrop->mimeData() || !pDrop->mimeData()->hasFormat(strMime)) return false;   // 20261104 ZJH 不是工具库拖来的：交给表格
        const QString strType = QString::fromUtf8(pDrop->mimeData()->data(strMime));     // 20261104 ZJH 拖来的工具类型名
        pDrop->acceptProposedAction();                     // 20261104 ZJH 收下这次拖放
        if (strType.isEmpty()) return true;                // 20261104 ZJH 负载坏了：安静忽略（同画布）
        emit toolDropped(strType, nodeAtRow(m_pTable->rowAt(pDrop->position().toPoint().y())));   // 20261104 ZJH 插到落点那一行后面（空白 = 空锚点 = 最后）
        return true;                                       // 20261104 ZJH 本部件处理了
    }
    default:
        break;   // 20261104 ZJH 别的事件照常
    }
    return QWidget::eventFilter(pWatched, pEvent);   // 20261104 ZJH 交给基类
}

// 20261104 ZJH S2：清单空着（空状态那一块）时拖进来：只收工具库拖来的工具
void FlowListView::dragEnterEvent(QDragEnterEvent* pEvent) {
    if (pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) pEvent->acceptProposedAction();   // 20261104 ZJH 是工具才收
}

// 20261104 ZJH S2：同上，拖动中
void FlowListView::dragMoveEvent(QDragMoveEvent* pEvent) {
    if (pEvent->mimeData() && pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) pEvent->acceptProposedAction();   // 20261104 ZJH 是工具才收
}

// 20261104 ZJH S2：清单空着时松手：插到最后（空锚点）
void FlowListView::dropEvent(QDropEvent* pEvent) {
    if (!pEvent->mimeData() || !pEvent->mimeData()->hasFormat(QLatin1String(FlowCanvas::kMimeToolType))) return;   // 20261104 ZJH 不是工具：不收
    const QString strType = QString::fromUtf8(pEvent->mimeData()->data(QLatin1String(FlowCanvas::kMimeToolType)));   // 20261104 ZJH 类型名
    pEvent->acceptProposedAction();                    // 20261104 ZJH 收下
    if (!strType.isEmpty()) emit toolDropped(strType, QString());   // 20261104 ZJH 插到最后
}

// 20261104 ZJH S2：宿主（工具流程区）接管 / 收回——标题与底部合计让给宿主，空状态说下一步去哪
void FlowListView::setHosted(bool bHosted) {
    m_bHosted = bHosted;             // 20261104 ZJH 记下
    m_pTitle->setVisible(!bHosted);  // 20261104 ZJH 宿主有「工具流程」标题条：自己的「流程」藏
    // 20261104 ZJH 空状态：工具流程区里工具库在下面、点常用签或双击加；独立编辑器里照旧（工具箱在上面、拖进画布）
    if (bHosted) m_pEmpty->setContent(QString::fromLatin1(icons::kListTree), tr("还没有工具"), tr("在下面的工具库点一个常用工具，或双击树里的工具"));
    else m_pEmpty->setContent(QString::fromLatin1(icons::kListTree), tr("还没有节点"), tr("从上面的工具箱拖一个进画布"));
    applyFooter();                   // 20261104 ZJH 底部合计露 / 藏跟上
}

// 20261031 ZJH 在表格行上右键：先选中这一行，再弹与画布右键同一组动作
void FlowListView::contextMenuEvent(QContextMenuEvent* pEvent) {
    const QTableWidgetItem* pItem = m_pTable->itemAt(m_pTable->viewport()->mapFrom(this, pEvent->pos()));  // 20261031 ZJH 把事件坐标换到表格视口里找单元格
    if (!pItem) { pEvent->ignore(); return; }  // 20261031 ZJH 不在任何行上：不弹菜单，交给父部件
    const QString strNode = nodeAtRow(pItem->row());  // 20261031 ZJH 右键所在行的节点名
    if (strNode.isEmpty()) { pEvent->ignore(); return; }  // 20261031 ZJH 行号与行表对不上时同样不弹
    setCurrentNode(strNode);      // 20261031 ZJH 右键那行先在列表里高亮
    emit nodeSelected(strNode);   // 右键的那行也算选中：画布跟着高亮，用户看得到自己在对哪张卡片操作
    QMenu menu(this);             // 20261031 ZJH 栈上菜单，exec 返回后即释放
    // 20260925 ZJH A4：与画布右键同一组动作、同一套按键标注（按键从 EditorKeys.h 取，与真正生效的那份是同一个）。
    // 原先这里只有「运行到此」，没有「只运行本节点」也没有「停用/启用」——调参时最常用的两件事都得回画布上找卡片
    QAction* pRunOnly = menu.addAction(keys::menuText(tr("只运行本节点"), keys::runOnly()));
    QAction* pRun = menu.addAction(keys::menuText(tr("运行到此"), keys::runTo()));  // 20261031 ZJH 从头跑到本节点
    menu.addSeparator();  // 20261031 ZJH 分隔：运行类与状态类
    bool bNowEnabled = true;  // 20261031 ZJH 当前是否启用，决定菜单写「停用」还是「启用」
    for (const FlowListRow& r : m_vecRows) if (r.strName == strNode) { bNowEnabled = r.bEnabled; break; }  // 20261031 ZJH 在行表里查这个节点的启用状态
    QAction* pToggle = menu.addAction(bNowEnabled ? tr("停用本节点") : tr("启用本节点"));  // 20261031 ZJH 按当前状态给相反的动作
    menu.addSeparator();      // 20261031 ZJH 分隔：顺序调整
    QAction* pUp = menu.addAction(tr("上移"));  // 20261031 ZJH 与前一个换位
    QAction* pDown = menu.addAction(tr("下移"));  // 20261031 ZJH 与后一个换位
    pUp->setToolTip(tr("与前一个节点换位（只在直线流程里有唯一含义）"));  // 20261031 ZJH 悬停说明：上移只在直线段里有意义
    pDown->setToolTip(tr("与后一个节点换位（只在直线流程里有唯一含义）"));  // 20261031 ZJH 悬停说明：下移只在直线段里有意义
    menu.addSeparator();                        // 20261031 ZJH 分隔：改名与删除
    QAction* pRename = menu.addAction(keys::menuText(tr("重命名"), keys::rename()));  // 20261031 ZJH 改名，菜单右侧标出快捷键
    QAction* pDelete = menu.addAction(keys::menuText(tr("删除"), keys::remove()));   // 20261031 ZJH 删除，菜单右侧标出快捷键
    QAction* pChosen = menu.exec(pEvent->globalPos());  // 20261031 ZJH 模态弹出，返回用户点中的动作，取消为空
    pEvent->accept();  // 20261031 ZJH 事件已处理，不再往父部件传
    if (!pChosen) return;  // 20261031 ZJH 用户没选任何动作
    if (pChosen == pRunOnly) emit runOnlyNodeRequested(strNode);  // 20261031 ZJH 只运行本节点
    else if (pChosen == pToggle) emit enableToggleRequested(strNode, !bNowEnabled);  // 20261031 ZJH 停用或启用，传的是要设成的新值
    else if (pChosen == pRun) emit runToNodeRequested(strNode);                      // 20261031 ZJH 运行到此
    else if (pChosen == pUp) emit moveUpRequested(strNode);       // 20261031 ZJH 上移
    else if (pChosen == pDown) emit moveDownRequested(strNode);   // 20261031 ZJH 下移
    else if (pChosen == pRename) emit renameRequested(strNode);   // 20261031 ZJH 重命名
    else if (pChosen == pDelete) emit deleteRequested(strNode);   // 20261031 ZJH 删除
}

// 20261031 ZJH 设底部合计行的文字与颜色档
void FlowListView::setFooter(const QString& strText, ResultTone tone) {
    m_strFooter  = strText;  // 20261031 ZJH 记下文字，setRows 重摆时还要用
    m_footerTone = tone;     // 20261031 ZJH 记下颜色档，换主题时重新取色
    applyFooter();   // 只动底部那一行，不重摆整张表
}

// 20261031 ZJH 按行表与合计摆底部提示行，并在空状态与表格之间切换
void FlowListView::applyFooter() {
    // 20260925 ZJH A6：有节点时底部摆本地试跑的合计（原先有节点时这里一直是空的）；
    // 流程为空时让位给「还没有节点」——那时候告诉用户下一步做什么比一句旧合计要紧
    m_pEmpty->setVisible(m_vecRows.isEmpty());   // 20261028 ZJH P3-g：没有节点 → 空状态代替表格
    m_pTable->setVisible(!m_vecRows.isEmpty());   // 20261028 ZJH 有节点才摆表
    // 20261104 ZJH S2：宿主接管时合计在宿主的缩放条里（按宽度省略、不撑左栏），这一行藏起，免得同一句话出现两次、折行把清单顶矮
    m_pHint->setVisible(!m_bHosted);
    // 20261031 ZJH 没有节点：底部行留空，提示交给空状态
    if (m_vecRows.isEmpty()) {
        m_pHint->setStyleSheet(QString());        // 20261031 ZJH 清掉上次的字色
        m_pHint->clear();   // 20261028 ZJH P3-g：「还没有节点」改由上面的空状态说，底部这行留空（原来写「还没有节点：从上面的工具箱拖一个进画布」）
        return;             // 20261031 ZJH 没有节点时不再摆合计
    }
    // 字色每次现取：换主题走 repaintTheme → setRows → 这里，颜色跟着换
    m_pHint->setStyleSheet(m_strFooter.isEmpty()
                               ? QString()
                               : QStringLiteral("color: %1;").arg(resultToneColor(m_footerTone, Theme::instance().tokens()).name()));
    m_pHint->setText(m_strFooter);  // 20261031 ZJH 有节点时显示本地试跑合计，可以是空串
}

// 20261031 ZJH 主题换了：整表按新令牌重摆，色点与结果色跟着换
void FlowListView::repaintTheme() {
    setRows(m_vecRows);   // 色点与结果色都取主题令牌，换主题整表重摆一遍最省事（20261104 ZJH S2：行高跟着字体重算）
}

}
