#include "CheckItemTable.h"
#include "CheckItemRows.h"
#include "Theme.h"
#include "IconNames.h"       // 20261028 ZJH P3-i：标题条图标名
#include "ThemedWidgets.h"   // 20261028 ZJH P3-i：区块标题条
#include <QApplication>          // 20261028 ZJH P3-e：委托没有视图时取全局样式；QCoreApplication::translate（胶囊字）
#include <QBrush>
#include <QColor>
#include <QFontMetrics>          // 20261028 ZJH P3-e：胶囊按字宽定宽
#include <QHeaderView>
#include <QPainter>              // 20261028 ZJH P3-e：委托画胶囊与色条
#include <QPainterPath>          // 20261028 ZJH P3-e：胶囊的圆角
#include <QStyledItemDelegate>   // 20261028 ZJH P3-e：判定列胶囊 + 首格色条的委托
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>   // 20261028 ZJH P3-e：std::max（胶囊最小宽）

namespace quartz::ui {

namespace {

constexpr int kRoleRowState = Qt::UserRole + 1;   // 20261028 ZJH P3-e：格子里记的行状态（CheckRowState 的整数值；首格按它画色条）
constexpr int kRolePill = Qt::UserRole + 2;       // 20261028 ZJH P3-e：判定格里记的胶囊样子（CheckPill 的整数值）
constexpr int kStripePx = 3;                      // 20261028 ZJH P3-e：首格左侧色条宽（原型 A）

// 20261028 ZJH 胶囊字体：格子字体加粗（原型 A 的胶囊是粗字）
QFont pillFont(const QFont& fontCell) {
    QFont f(fontCell);   // 20261028 ZJH 从格子字体起
    f.setBold(true);     // 20261028 ZJH 加粗
    return f;            // 20261028 ZJH 交回
}

// 20261028 ZJH 检查项表的委托：判定列画胶囊、首格画左侧色条，其余照默认画法（字、表头、网格线都不动）
class CheckTableDelegate final : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;          // 20261028 ZJH 沿用基类构造

    // 20261028 ZJH 画一格：胶囊格先画格子本身再画胶囊，其余照默认；首格再补左侧色条
    void paint(QPainter* pPainter, const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        const ThemeTokens& t = Theme::instance().tokens();   // 20261028 ZJH 画的这一刻的令牌（切主题后下一次重画就是新色）
        const auto ePill = static_cast<CheckPill>(index.data(kRolePill).toInt());   // 20261028 ZJH 判定格才有，其余格 0 = None
        if (ePill == CheckPill::None) {   // 20261028 ZJH 不是胶囊格：默认画法
            QStyledItemDelegate::paint(pPainter, option, index);   // 20261028 ZJH 照默认画（底、字、焦点框）
        } else {   // 20261028 ZJH 胶囊格：先画格子本身（底、焦点框都照样式），字留给胶囊
            QStyleOptionViewItem opt(option);   // 20261028 ZJH 拷一份改
            initStyleOption(&opt, index);       // 20261028 ZJH 按模型填（字、对齐、字体）
            const QString strText = opt.text;   // 20261028 ZJH 胶囊里的字
            opt.text.clear();                   // 20261028 ZJH 格子本身不写字
            const QWidget* pView = option.widget;   // 20261028 ZJH 表格（样式表样式要它）
            QStyle* pStyle = pView ? pView->style() : QApplication::style();   // 20261028 ZJH 没有视图时用全局样式
            pStyle->drawControl(QStyle::CE_ItemViewItem, &opt, pPainter, pView);   // 20261028 ZJH 画格子（不含字）
            const QFont fontPill = pillFont(opt.font);   // 20261028 ZJH 胶囊字体
            const QRect rcPill = checkPillRect(option.rect, QFontMetrics(fontPill), strText);   // 20261028 ZJH 胶囊位置
            const CheckPillLook look = checkPillLook(ePill, t);   // 20261028 ZJH 胶囊颜色
            pPainter->save();   // 20261028 ZJH 不把画笔状态漏给后面的格子
            pPainter->setRenderHint(QPainter::Antialiasing, true);   // 20261028 ZJH 圆角抗锯齿
            QPainterPath path;   // 20261028 ZJH 胶囊形（两头半圆）
            const qreal dRadius = rcPill.height() / 2.0;   // 20261028 ZJH 圆角 = 半高
            path.addRoundedRect(QRectF(rcPill).adjusted(0.5, 0.5, -0.5, -0.5), dRadius, dRadius);   // 20261028 ZJH 让出半像素：描边落在像素上不发虚
            if (look.colorFill.isValid()) pPainter->fillPath(path, look.colorFill);   // 20261028 ZJH 实心胶囊：填充
            if (look.colorBorder.isValid()) {   // 20261028 ZJH 描边胶囊：1 px 描边
                pPainter->setPen(QPen(look.colorBorder, 1.0));   // 20261028 ZJH 1 px 描边笔
                pPainter->setBrush(Qt::NoBrush);                 // 20261028 ZJH 不填（实心的已在上面填过）
                pPainter->drawPath(path);                        // 20261028 ZJH 描胶囊轮廓
            }
            pPainter->setFont(fontPill);              // 20261028 ZJH 粗字
            pPainter->setPen(look.colorText);          // 20261028 ZJH 胶囊上的字色
            pPainter->drawText(rcPill, Qt::AlignCenter, strText);   // 20261028 ZJH 字居中
            pPainter->restore();   // 20261028 ZJH 还原
        }
        // 20261028 ZJH 首格：左侧 3 px 色条（NG 红、缺值琥珀；别的状态不画）
        if (index.column() == 0) {   // 20261028 ZJH 首格：贴左沿画状态色条
            const QVariant varState = index.data(kRoleRowState);   // 20261028 ZJH 这一行的状态
            const QColor colorStripe = varState.isValid() ? checkStripeColor(static_cast<CheckRowState>(varState.toInt()), t) : QColor();   // 20261028 ZJH 色条色
            if (colorStripe.isValid()) pPainter->fillRect(QRect(option.rect.left(), option.rect.top(), kStripePx, option.rect.height()), colorStripe);   // 20261028 ZJH 贴左沿画满格高
        }
    }

    // 20261028 ZJH 理想尺寸：胶囊格按胶囊宽加两边留白收宽，其余照默认
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override {
        QSize sz = QStyledItemDelegate::sizeHint(option, index);   // 20261028 ZJH 默认（按字）
        if (static_cast<CheckPill>(index.data(kRolePill).toInt()) == CheckPill::None) return sz;   // 20261028 ZJH 不是胶囊格：照默认
        QStyleOptionViewItem opt(option);   // 20261028 ZJH 拿格子字体
        initStyleOption(&opt, index);       // 20261028 ZJH 按模型填（字、字体）
        const QRect rcPill = checkPillRect(QRect(0, 0, 0, 0), QFontMetrics(pillFont(opt.font)), opt.text);   // 20261028 ZJH 胶囊多大
        sz.setWidth(std::max(sz.width(), rcPill.width() + 16));   // 20261028 ZJH 判定列按内容收宽时让出胶囊 + 两边各 8
        return sz;   // 20261028 ZJH 交回
    }
};

}  // 20261028 ZJH namespace

// 20261028 ZJH 一行的胶囊（见头文件）
CheckPill checkPillOf(const CheckItemRow& row) {
    switch (row.state) {   // 20261028 ZJH 按行状态
    case CheckRowState::Ng:                                   // 20261028 ZJH 超限 / 失败：红实心；未判（判定停用 / 没有判定参与）：红描边
        // 20261028 ZJH P3-e 评审：「未判」不是量出来的 NG——实心红胶囊在整表里最重，现场容易读成真 NG。行模型没单独的标志，按它写的判定字认（同一份译文）
        // 20261028 ZJH P3 终审（规范轴）：改按行上的标志认（原来比对翻译后的「未判」二字，换语言 / 改措辞就静默认错）
        return row.bNotJudged ? CheckPill::NotJudged : CheckPill::Ng;
    case CheckRowState::Missing: return CheckPill::Missing;   // 20261028 ZJH 缺值：琥珀实心
    case CheckRowState::Warn: return CheckPill::Warn;         // 20261028 ZJH 提示：琥珀描边（不改结论，不压实心）
    case CheckRowState::Ok: break;                            // 20261028 ZJH 合格：下面看判定字
    }
    // 20261028 ZJH 合格行只有判定写「OK」才画绿胶囊；节点「说明」行（节点跑成了、只是带句话）照普通字，不冒充合格
    return row.strVerdict == QStringLiteral("OK") ? CheckPill::Ok : CheckPill::None;
}

// 20261028 ZJH 胶囊里的字（见头文件）
QString checkPillText(const CheckItemRow& row) {
    // 20261028 ZJH 缺值行模型里判定是 NG（NaN 永远不算合格）；琥珀胶囊上写「缺值」，与超限的红 NG 分得开（原型 A）
    if (row.state == CheckRowState::Missing) return QCoreApplication::translate("quartz::ui::CheckItemTable", "缺值");
    return row.strVerdict;   // 20261028 ZJH 其余照行模型
}

// 20261028 ZJH 胶囊的颜色（见头文件）：实心的字用成对的「压在填充上」那一档，对比度由 TestThemeContrast 钉住
CheckPillLook checkPillLook(CheckPill ePill, const ThemeTokens& t) {
    switch (ePill) {   // 20261028 ZJH 按样子
    case CheckPill::Ok: return {t.colorOk, t.colorOnAccent, QColor()};              // 20261028 ZJH OK：绿实心白字
    case CheckPill::Ng: return {t.colorNg, t.colorOnAccent, QColor()};              // 20261028 ZJH NG / 失败：红实心白字
    case CheckPill::Missing: return {t.colorWarnFill, t.colorOnWarn, QColor()};     // 20261028 ZJH 缺值：琥珀实心深字
    case CheckPill::Warn: return {QColor(), t.colorWarnText, t.colorWarnText};      // 20261028 ZJH 提示：琥珀描边琥珀字（面板上的警示文字色）
    case CheckPill::NotJudged: return {QColor(), t.colorNgText, t.colorNgText};     // 20261028 ZJH 未判：红描边红字（不填实心）
    case CheckPill::None: break;                                                    // 20261028 ZJH 不画
    }
    return {};   // 20261028 ZJH 三色都无效
}

// 20261028 ZJH 首格色条的颜色（见头文件）：细条是面板上的细线，用「文字 / 细线」那一档令牌（不是填充色）
QColor checkStripeColor(CheckRowState eState, const ThemeTokens& t) {
    if (eState == CheckRowState::Ng) return t.colorNgText;           // 20261028 ZJH NG：红条
    if (eState == CheckRowState::Missing) return t.colorWarnText;    // 20261028 ZJH 缺值：琥珀条
    return QColor();   // 20261028 ZJH 合格 / 提示：不画
}

// 20261028 ZJH 胶囊在格子里的位置（见头文件）
QRect checkPillRect(const QRect& rcCell, const QFontMetrics& fm, const QString& strText) {
    const int nH = fm.height() + 4;                                           // 20261028 ZJH 字高上下各让 2
    const int nW = std::max(36, fm.horizontalAdvance(strText) + 14);          // 20261028 ZJH 字宽两边各让 7，至少 36（OK / NG 一样宽）
    QRect rc(0, 0, nW, nH);                                                   // 20261028 ZJH 先在原点摆好大小
    rc.moveCenter(rcCell.center());                                           // 20261028 ZJH 再居中到格子里
    return rc;                                                                // 20261028 ZJH 交回
}

// 20261031 ZJH 建检查项表：上面区块标题条，下面五列只读表格，接主题与双击改限
CheckItemTable::CheckItemTable(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);     // 20261031 ZJH 竖排：标题条在上、表格在下
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20260907 ZJH 整块表嵌进右栏 QTabWidget 的「判定」页签，留白交给页签自己的边距，这里不重复留
    pLayout->setSpacing(0);                    // 20261028 ZJH P3-i：标题条与表格之间不留缝（标题条自带下边线）
    // 20261028 ZJH P3-i（设计 §9，原型 A）：生产画面上的检查项面板顶上一条 28 px 区块标题条「检查项」（在面板里面，不另包一层父部件——
    // 用例认定面板的父部件就是中央区、几何就是映射矩形）。别的宿主（历史回看）嵌在自己的版面里时用 setHeaderShown(false) 藏掉
    m_pHeader = new RegionHeader(QString::fromLatin1(icons::kListChecks), tr("检查项"), this);   // 20261028 ZJH 图标 + 「检查项」
    pLayout->addWidget(m_pHeader);   // 20261028 ZJH 标题条在表格上面

    // 20260907 ZJH 5 列起手行数为 0：真正的行数由 rebuild() 按 checkItemRows() 的过滤结果动态调整
    m_pTable = new QTableWidget(0, 5, this);
    // 20261031 ZJH 五列表头：序号、检查项、实测、合格范围、判定
    m_pTable->setHorizontalHeaderLabels({
        tr("序号"), tr("检查项"), tr("实测"),
        tr("合格范围"), tr("判定")});
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20260907 ZJH 只读展示：检查项来自算子运行结果，界面不允许改
    // 20260907 ZJH T5 终审 Ruling 9 同根因修复（B）：点任一行会让选中底（主色）与 HighlightedText 盖掉 NG/缺值行
    // 的红/黄底白字——本表只读展示，从不需要"选中"这个交互语义。NoSelection 连点击高亮都不产生，NoFocus 连
    // Tab 焦点框都不会落在表格上，两者一起才能保证点哪一行屏幕都不变
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_pTable->setFocusPolicy(Qt::NoFocus);  // 20261031 ZJH 不让焦点框落在表格上
    // 20260907 ZJH 评审修复轮 1 I2：原来只有 setStretchLastSection(true)，其余四列吃 QHeaderView 默认列宽
    // 100px，五列合计 500px，超过右栏页签实际可用宽度（分割器 M1 修复后初始约 330px）——表格横向被裁掉两列多，
    // 只剩三列可见（评审截图现象）。改成显式给每列指定 resize mode：序号/实测/合格范围/判定四列内容短且
    // 定长，用 ResizeToContents 按内容收紧；「检查项」文字长度不定，唯独它用 Stretch 吃掉表格减去其余四列
    // 之后剩下的全部宽度。关掉水平滚动条：五列改成这样分配后正常情况下不会再溢出，出现滚动条反而说明布局
    // 又出问题了，不如让它消失更容易第一时间被发现
    // 20261029 ZJH 审核 A7-5：四列短列原来是 ResizeToContents——那种模式下每改一格表头就重量整列，一件上百个检查项时
    // 主线程每 100 ms 整表重量一次（同 HistoryPanel 实测 200 行 15.6 s 那条，记忆 qt-tablewidget-resize-to-contents-hang）。
    // 改成 Interactive，rebuild 填完量一次（只在行数 / 内容宽度变了时量，见 fitColumns）；「检查项」仍 Stretch 吃剩余（Stretch 不按内容量）
    QHeaderView* pHeader = m_pTable->horizontalHeader();
    pHeader->setStretchLastSection(false);                        // 20261031 ZJH 最后一列不自动拉伸，改由检查项列吃剩余
    pHeader->setSectionResizeMode(0, QHeaderView::Interactive);   // 序号（20261029 ZJH 填完量一次）
    pHeader->setSectionResizeMode(1, QHeaderView::Stretch);       // 检查项吃掉剩余宽度
    pHeader->setSectionResizeMode(2, QHeaderView::Interactive);   // 实测（20261029 ZJH 填完量一次）
    pHeader->setSectionResizeMode(3, QHeaderView::Interactive);   // 合格范围（20261029 ZJH 填完量一次）
    pHeader->setSectionResizeMode(4, QHeaderView::Interactive);   // 判定（20261029 ZJH 填完量一次）
    m_pTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);  // 20261031 ZJH 永久关掉横向滚动条，溢出就是布局出错了
    m_pTable->verticalHeader()->setVisible(false);                  // 20260907 ZJH 不需要行号列，省出横向空间给正文
    m_pTable->verticalHeader()->setDefaultSectionSize(28);          // 20260907 ZJH 简报硬指标：行高 28
    // 20261028 ZJH P3-e（原型 A）：判定列胶囊 + 首格左侧色条由委托画（委托归表格所有，随表格析构）
    m_pTable->setItemDelegate(new CheckTableDelegate(m_pTable));
    pLayout->addWidget(m_pTable, 1);   // 20261028 ZJH P3-i：表格吃掉标题条以外的高度

    // 20260907 ZJH 行底色直接从令牌算（colorNg/colorMissing 淡化），深浅切换时颜色值本身会变，QSS 重新生成这一步
    // 救不了这些手算的 QBrush——必须显式订阅 Theme::changed 主动 rebuild() 重上一遍色，否则切主题那一刻这张表
    // 会停在旧配色上，直到下一次 setItems/setNodeFilter 才会因为 rebuild 顺带刷新
    // 20261028 ZJH P3-e：行底不再涂；胶囊与色条在委托里画的那一刻取令牌，rebuild 仍要重设每格的前景色（colorText），订阅照留
    connect(&Theme::instance(), &Theme::changed, this, [this] { rebuild(); });
    // 20260915 ZJH M8-T2（U-17）：双击一行 → 喊出那条检查项。NoSelection/NoFocus 不影响 cellDoubleClicked（它来自
    // mouseDoubleClickEvent 的 index 命中，与选中态无关）。失败节点行 nItemIndex 是 -1，不发——没有检查项可改
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        if (!m_bLimitEditable) return;  // 20261031 ZJH 窗口没开放改限：不响应
        if (nRow < 0 || nRow >= m_vecRows.size()) return;  // 20261031 ZJH 行号越界：不响应
        const int nItem = m_vecRows[nRow].nItemIndex;      // 20261031 ZJH 这一行对应输入表里的原始下标
        if (nItem < 0 || nItem >= m_vecItems.size()) return;  // 20261031 ZJH 失败节点行（-1）或下标越界：没有检查项可改
        emit limitEditRequested(m_vecItems[nItem]);           // 20261031 ZJH 喊出这条检查项，由窗口去弹改限框
    });
}

// 20261028 ZJH P3-i：区块标题条露不露（缺省露；嵌进别的版面的宿主藏掉）
void CheckItemTable::setHeaderShown(bool bShown) {   // 20261028 ZJH bShown：露不露
    m_pHeader->setVisible(bShown);   // 20261028 ZJH 藏起来不占高度
}

// 20261031 ZJH 开关双击改限入口，变了才重摆
void CheckItemTable::setLimitEditable(bool bOn) {
    if (m_bLimitEditable == bOn) return;  // 20261031 ZJH 没变不重摆
    m_bLimitEditable = bOn;               // 20261031 ZJH 记下新开关
    rebuild();   // 「合格范围」列的 tooltip 随之出现/消失
}

// 20261031 ZJH 一次给齐本轮检查项与失败节点原因（全量快照），整表重摆
void CheckItemTable::setContent(const QVector<abi::CheckItem>& vecItems, const QVector<NodeError>& vecErrors) {
    // 20260907 ZJH 与旧版检查项表同一约定：调用方（节流器）每次给的是全量快照不是增量，整份存下来，
    // rebuild() 里按当前过滤器与 checkItemRows() 重新格式化一遍
    // 20260914 ZJH M0-T2（U-07）：失败原因从前只到内核就断了（NodeReport::strErr），界面上只剩一个红点、
    // 看不到"为什么"，现场只能去翻日志文件。两份快照一起换、只重建一次表
    m_vecItems = vecItems;
    m_vecNodeErrors = vecErrors;  // 20261031 ZJH 本轮失败节点原因
    rebuild();                    // 20261031 ZJH 按新快照重摆
}

// 20261031 ZJH 换节点过滤，变了才重摆
void CheckItemTable::setNodeFilter(const QString& strNode) {
    if (m_strNodeFilter == strNode) return;   // 20260907 ZJH 没变化就不用重建
    m_strNodeFilter = strNode;                // 20261031 ZJH 记下新过滤名
    rebuild();  // 20261031 ZJH 按新过滤重摆
}

// 20261031 ZJH 按快照与过滤重新出行，逐格写字并记行状态，委托据此画胶囊与色条
void CheckItemTable::rebuild() {
    // 20260907 ZJH 唯一的格式化入口：序号/范围/缺值破折号这些格式规则全在 checkItemRows()（Task 2），本类
    // 只管拿到手的五列文本往表格里摆、按 state 上色，不再自己拼数值字符串（这是与旧版检查项表的关键差异）
    // 20260914 ZJH M0-T2（U-07）：失败节点行接在检查项之后，序号从检查项行数 +1 continue，两段不重号。
    // 摆在后面而不是前面：检查项是操作员每一轮都要读的正常内容，失败是异常追加项，不该把正常内容顶下去
    // 20260929 ZJH 一个根因一行红：两段合成改由 checkTableRows 一处出（跑成了的节点原因挂到它解释的那一行、连带的缺值项收进同一行）
    QVector<CheckItemRow> vecRows = checkTableRows(m_vecItems, m_vecNodeErrors, m_strNodeFilter);
    m_vecRows = vecRows;   // 20260915 ZJH M8-T2：留一份，双击时按行号找回检查项
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的颜色令牌
    // 20261029 ZJH 审核 A7-5：逐格写字期间不重画（填完在 fitColumns 里量一次列宽、再放开）
    m_pTable->setUpdatesEnabled(false);

    // 20260907 ZJH 行数变化才 setRowCount，行数不变时复用已有 QTableWidgetItem 只改文字/底色——理由与
    // 旧版检查项表同款：几十行 × 5 列每 100 ms 整表重建的分配成本没必要付
    if (m_pTable->rowCount() != vecRows.size()) {
        m_pTable->setRowCount(static_cast<int>(vecRows.size()));  // 20261031 ZJH 行数变了才改行数，格子尽量复用
    }

    // 20261028 ZJH P3-e（原型 A，审核 V8）：整行淡化底色（NG 淡红、缺值更淡的红、提示淡琥珀）整段删掉——一张表半屏是红底、
    // 与右上的判定块抢视线。改成判定列胶囊 + 首格左侧 3 px 色条，颜色在委托画的那一刻从令牌取；这里只把行状态与胶囊样子记进格子

    // 20260907 ZJH 找/建一个单元格、写文字、统一上前景色：前景色每次都显式写 colorText（不依赖 QSS 的
    // QTableWidget 默认色），避免以后某个选中态/焦点态的 QSS 规则改了前景色而这张表没跟着变
    // 20261028 ZJH P3-e：第四个参数从「行底画刷」换成行状态（记进格子，委托按它画首格色条）
    auto setCell = [this, &t](int nRow, int nCol, const QString& strText, CheckRowState eState) {
        QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);  // 20261031 ZJH 这一格已有的单元格
        if (!pCell) {  // 20261031 ZJH 没有就新建
            pCell = new QTableWidgetItem();                    // 20261031 ZJH 新建空单元格
            m_pTable->setItem(nRow, nCol, pCell);              // 20261031 ZJH 放进表格
        }
        pCell->setText(strText);          // 20261031 ZJH 写文字
        pCell->setBackground(QBrush());   // 20261028 ZJH P3-e：不涂行底（显式清空：复用的格子可能来自老版本涂过的那一轮——同旧版的老教训）
        pCell->setData(kRoleRowState, static_cast<int>(eState));   // 20261028 ZJH P3-e：行状态（首格色条）
        pCell->setData(kRolePill, static_cast<int>(CheckPill::None));   // 20261028 ZJH P3-e：缺省不是胶囊格（判定格下面单独改）
        pCell->setForeground(QBrush(t.colorText));                      // 20261031 ZJH 前景色每次显式写主题文字色
        // 20260914 ZJH 同一份文字挂成 tooltip：第 1 列是 Stretch 列，放不下时 Qt 用省略号收尾，被截掉的
        // 部分只有鼠标停上去才看得到。失败行的原因与长检查项名都靠这一条兜底（短文本 tooltip 与正文
        // 一模一样，不产生额外噪音）。其余四列内容定长不会被截，不挂
        if (nCol == 1) pCell->setToolTip(strText);
    };

    for (int i = 0; i < vecRows.size(); ++i) {    // 20261031 ZJH 逐行写五列
        const CheckItemRow& row = vecRows[i];     // 20261031 ZJH 这一行的显示数据
        // 20261028 ZJH P3-e：原来这里按状态四选一挑整行底色画刷；现在每格只记行状态（setCell 里），颜色交给委托
        setCell(i, 0, row.strIndex, row.state);   // 20261028 ZJH 序号
        setCell(i, 1, row.strName, row.state);    // 20261028 ZJH 检查项名
        // 20260928 ZJH ⑤b P3b：引擎给没跑成的个补的 NaN 项，提示里补一句这一个为什么没量（「#3 宽度：量不到边对」）
        // 20260929 ZJH 一个根因一行红：每次都写（空也写）——单元格是复用的，原先只在有提示时写，上一轮那行的提示会留在换了内容的行上；
        // 节点行（下标 -1）的全文就在名字里，省略号截掉的部分悬停看全
        QString strCellTip;
        if (!row.strTip.isEmpty()) strCellTip = row.strName + tr("：") + row.strTip;  // 20261031 ZJH 有补充提示：名字加原因
        else if (row.nItemIndex < 0) strCellTip = row.strName;                       // 20261031 ZJH 失败节点行：全文就是名字
        m_pTable->item(i, 1)->setToolTip(strCellTip);  // 20261031 ZJH 每次都写，空也写，清掉复用格子上一轮的提示
        setCell(i, 2, row.strValue, row.state);     // 20261028 ZJH 实测值
        setCell(i, 3, row.strRange, row.state);     // 20261028 ZJH 合格范围
        const CheckPill ePill = checkPillOf(row);   // 20261028 ZJH P3-e：判定格画不画胶囊、画哪一种
        setCell(i, 4, ePill == CheckPill::None ? row.strVerdict : checkPillText(row), row.state);   // 20261028 ZJH P3-e：胶囊里的字（缺值写「缺值」）
        m_pTable->item(i, 4)->setData(kRolePill, static_cast<int>(ePill));   // 20261028 ZJH P3-e：委托按它画胶囊
        m_pTable->item(i, 4)->setTextAlignment(Qt::AlignCenter);   // 20260907 ZJH 判定列居中：简报硬指标
        // 20260915 ZJH M8-T2：可改时在「合格范围」格挂一句提示——这是运行画面里唯一一个双击有反应的格子，不提示没人知道
        m_pTable->item(i, 3)->setToolTip((m_bLimitEditable && row.nItemIndex >= 0) ? tr("双击改这一项的上下限（需工程师权限）") : QString());
    }
    fitColumns(false);                  // 20261029 ZJH 审核 A7-5：填完量一次（行数 / 内容宽度没变就不量）
    m_pTable->setUpdatesEnabled(true);  // 20261029 ZJH 放开重画
}

// 20261029 ZJH 审核 A7-5：四列短列按内容量宽（原来 ResizeToContents 每写一格就重量整列）。
// 只在「行数 / 各列最宽的字」变了时量——100 ms 一次的刷新里实测值多半只是数字变了、宽度不变，不必每次都过一遍委托的理想尺寸。
// 参数: bForce - 真 = 不看指纹、照量（刚上屏：样式表的字体这时才生效）
void CheckItemTable::fitColumns(bool bForce) {
    const QFontMetrics fm(m_pTable->font());            // 20261029 ZJH 格子字体
    const QFontMetrics fmPill(pillFont(m_pTable->font()));   // 20261029 ZJH 判定列胶囊用粗体（委托的理想尺寸按它算）
    const int nRows = m_pTable->rowCount();              // 20261029 ZJH 行数
    QVector<int> vecSig{nRows, 0, 0, 0, 0};              // 20261029 ZJH 指纹：行数 + 序号 / 实测 / 合格范围 / 判定四列最宽的字
    for (int r = 0; r < nRows; ++r) {                    // 20261029 ZJH 逐行看四列的字宽
        const int arrCols[4] = {0, 2, 3, 4};             // 20261029 ZJH 要量的四列
        for (int k = 0; k < 4; ++k) {                    // 20261029 ZJH 逐列
            const QTableWidgetItem* pCell = m_pTable->item(r, arrCols[k]);   // 20261029 ZJH 这一格
            if (!pCell) continue;                        // 20261029 ZJH 还没建（不会发生，防御）
            const int nW = (k == 3 ? fmPill : fm).horizontalAdvance(pCell->text());   // 20261029 ZJH 判定列按粗体量
            vecSig[k + 1] = std::max(vecSig[k + 1], nW);  // 20261029 ZJH 记最宽的
        }
    }
    if (!bForce && vecSig == m_vecColumnSig) return;     // 20261029 ZJH 行数与各列最宽的字都没变：列宽不用动
    m_vecColumnSig = vecSig;                             // 20261029 ZJH 记下这次的指纹
    for (int c : {0, 2, 3, 4}) m_pTable->resizeColumnToContents(c);   // 20261029 ZJH 一次性量（O(行数)），「检查项」列 Stretch 吃剩余、不量
}

// 20261029 ZJH 审核 A7-5：上屏时样式表的字体才生效（之前量的可能是缺省字体）——照量一次
void CheckItemTable::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);   // 20261029 ZJH 先走基类
    fitColumns(true);             // 20261029 ZJH 按此刻的字体重量
}

}
