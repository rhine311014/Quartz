#include "CheckItemTable.h"
#include "CheckItemRows.h"
#include "Theme.h"
#include <QBrush>
#include <QColor>
#include <QHeaderView>
#include <QTableWidget>
#include <QVBoxLayout>

namespace quartz::ui {

CheckItemTable::CheckItemTable(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);   // 20260907 ZJH 整块表嵌进右栏 QTabWidget 的「判定」页签，留白交给页签自己的边距，这里不重复留

    // 20260907 ZJH 5 列起手行数为 0：真正的行数由 rebuild() 按 checkItemRows() 的过滤结果动态调整
    m_pTable = new QTableWidget(0, 5, this);
    m_pTable->setHorizontalHeaderLabels({
        tr("序号"), tr("检查项"), tr("实测"),
        tr("合格范围"), tr("判定")});
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20260907 ZJH 只读展示：检查项来自算子运行结果，界面不允许改
    // 20260907 ZJH T5 终审 Ruling 9 同根因修复（B）：点任一行会让选中底（主色）与 HighlightedText 盖掉 NG/缺值行
    // 的红/黄底白字——本表只读展示，从不需要"选中"这个交互语义。NoSelection 连点击高亮都不产生，NoFocus 连
    // Tab 焦点框都不会落在表格上，两者一起才能保证点哪一行屏幕都不变
    m_pTable->setSelectionMode(QAbstractItemView::NoSelection);
    m_pTable->setFocusPolicy(Qt::NoFocus);
    // 20260907 ZJH 评审修复轮 1 I2：原来只有 setStretchLastSection(true)，其余四列吃 QHeaderView 默认列宽
    // 100px，五列合计 500px，超过右栏页签实际可用宽度（分割器 M1 修复后初始约 330px）——表格横向被裁掉两列多，
    // 只剩三列可见（评审截图现象）。改成显式给每列指定 resize mode：序号/实测/合格范围/判定四列内容短且
    // 定长，用 ResizeToContents 按内容收紧；「检查项」文字长度不定，唯独它用 Stretch 吃掉表格减去其余四列
    // 之后剩下的全部宽度。关掉水平滚动条：五列改成这样分配后正常情况下不会再溢出，出现滚动条反而说明布局
    // 又出问题了，不如让它消失更容易第一时间被发现
    QHeaderView* pHeader = m_pTable->horizontalHeader();
    pHeader->setStretchLastSection(false);
    pHeader->setSectionResizeMode(0, QHeaderView::ResizeToContents);   // 序号
    pHeader->setSectionResizeMode(1, QHeaderView::Stretch);            // 检查项吃掉剩余宽度
    pHeader->setSectionResizeMode(2, QHeaderView::ResizeToContents);   // 实测
    pHeader->setSectionResizeMode(3, QHeaderView::ResizeToContents);   // 合格范围
    pHeader->setSectionResizeMode(4, QHeaderView::ResizeToContents);   // 判定
    m_pTable->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_pTable->verticalHeader()->setVisible(false);                  // 20260907 ZJH 不需要行号列，省出横向空间给正文
    m_pTable->verticalHeader()->setDefaultSectionSize(28);          // 20260907 ZJH 简报硬指标：行高 28
    pLayout->addWidget(m_pTable);

    // 20260907 ZJH 行底色直接从令牌算（colorNg/colorMissing 淡化），深浅切换时颜色值本身会变，QSS 重新生成这一步
    // 救不了这些手算的 QBrush——必须显式订阅 Theme::changed 主动 rebuild() 重上一遍色，否则切主题那一刻这张表
    // 会停在旧配色上，直到下一次 setItems/setNodeFilter 才会因为 rebuild 顺带刷新
    connect(&Theme::instance(), &Theme::changed, this, [this] { rebuild(); });
    // 20260915 ZJH M8-T2（U-17）：双击一行 → 喊出那条检查项。NoSelection/NoFocus 不影响 cellDoubleClicked（它来自
    // mouseDoubleClickEvent 的 index 命中，与选中态无关）。失败节点行 nItemIndex 是 -1，不发——没有检查项可改
    connect(m_pTable, &QTableWidget::cellDoubleClicked, this, [this](int nRow, int) {
        if (!m_bLimitEditable) return;
        if (nRow < 0 || nRow >= m_vecRows.size()) return;
        const int nItem = m_vecRows[nRow].nItemIndex;
        if (nItem < 0 || nItem >= m_vecItems.size()) return;
        emit limitEditRequested(m_vecItems[nItem]);
    });
}

void CheckItemTable::setLimitEditable(bool bOn) {
    if (m_bLimitEditable == bOn) return;
    m_bLimitEditable = bOn;
    rebuild();   // 「合格范围」列的 tooltip 随之出现/消失
}

void CheckItemTable::setContent(const QVector<abi::CheckItem>& vecItems, const QVector<NodeError>& vecErrors) {
    // 20260907 ZJH 与旧版检查项表同一约定：调用方（节流器）每次给的是全量快照不是增量，整份存下来，
    // rebuild() 里按当前过滤器与 checkItemRows() 重新格式化一遍
    // 20260914 ZJH M0-T2（U-07）：失败原因从前只到内核就断了（NodeReport::strErr），界面上只剩一个红点、
    // 看不到"为什么"，现场只能去翻日志文件。两份快照一起换、只重建一次表
    m_vecItems = vecItems;
    m_vecNodeErrors = vecErrors;
    rebuild();
}

void CheckItemTable::setNodeFilter(const QString& strNode) {
    if (m_strNodeFilter == strNode) return;   // 20260907 ZJH 没变化就不用重建
    m_strNodeFilter = strNode;
    rebuild();
}

void CheckItemTable::rebuild() {
    // 20260907 ZJH 唯一的格式化入口：序号/范围/缺值破折号这些格式规则全在 checkItemRows()（Task 2），本类
    // 只管拿到手的五列文本往表格里摆、按 state 上色，不再自己拼数值字符串（这是与旧版检查项表的关键差异）
    // 20260914 ZJH M0-T2（U-07）：失败节点行接在检查项之后，序号从检查项行数 +1 continue，两段不重号。
    // 摆在后面而不是前面：检查项是操作员每一轮都要读的正常内容，失败是异常追加项，不该把正常内容顶下去
    // 20260929 ZJH 一个根因一行红：两段合成改由 checkTableRows 一处出（跑成了的节点原因挂到它解释的那一行、连带的缺值项收进同一行）
    QVector<CheckItemRow> vecRows = checkTableRows(m_vecItems, m_vecNodeErrors, m_strNodeFilter);
    m_vecRows = vecRows;   // 20260915 ZJH M8-T2：留一份，双击时按行号找回检查项
    const ThemeTokens& t = Theme::instance().tokens();

    // 20260907 ZJH 行数变化才 setRowCount，行数不变时复用已有 QTableWidgetItem 只改文字/底色——理由与
    // 旧版检查项表同款：几十行 × 5 列每 100 ms 整表重建的分配成本没必要付
    if (m_pTable->rowCount() != vecRows.size()) {
        m_pTable->setRowCount(static_cast<int>(vecRows.size()));
    }

    // 20260907 ZJH 淡化：alpha 通道按主题深浅取值（简报字面值：深色 90、浅色 60），RGB 仍然是 colorNg/colorMissing
    // 本身，只是不透明度降低，让整行呈现"底色浅浅地透出来"的醒目而不刺眼效果；深浅两套主题面板底色不同，
    // 同一个 alpha 在深色底上和浅色底上视觉浓淡也天然不同，这也是要按 kind 分两档的原因
    const int nAlpha = (t.kind == ThemeKind::Dark) ? 90 : 60;
    QColor colorNgBg = t.colorNg;
    colorNgBg.setAlpha(nAlpha);
    // 20261022 ZJH 界面 P1-e（审核 V8）：缺值行改用 NG 同一族的红、淡一半——原来用 colorMissing（暗金），判定列写着 NG、整行却是土黄，
    // 与右上大红 NG 判定块不是一套颜色，操作员读成「警告」。缺值也是这一件不合格的原因，红；比超限那种淡，仍分得出「没量到」与「量了超限」。
    // 琥珀从此只给「提示」行（Warn）
    QColor colorMissingBg = t.colorNg;
    colorMissingBg.setAlpha(nAlpha / 2);
    // 20260929 ZJH P5d：提示行琥珀底（同一个淡化口径；琥珀填充色与 NG / 缺值一样是给「底」用的那一套）
    QColor colorWarnBg = t.colorWarnFill;
    colorWarnBg.setAlpha(nAlpha);

    // 20260907 ZJH 找/建一个单元格、写文字、统一上前景色：前景色每次都显式写 colorText（不依赖 QSS 的
    // QTableWidget 默认色），避免以后某个选中态/焦点态的 QSS 规则改了前景色而这张表没跟着变
    auto setCell = [this, &t](int nRow, int nCol, const QString& strText, const QBrush& brushBg) {
        QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);
        if (!pCell) {
            pCell = new QTableWidgetItem();
            m_pTable->setItem(nRow, nCol, pCell);
        }
        pCell->setText(strText);
        pCell->setBackground(brushBg);
        pCell->setForeground(QBrush(t.colorText));
        // 20260914 ZJH 同一份文字挂成 tooltip：第 1 列是 Stretch 列，放不下时 Qt 用省略号收尾，被截掉的
        // 部分只有鼠标停上去才看得到。失败行的原因与长检查项名都靠这一条兜底（短文本 tooltip 与正文
        // 一模一样，不产生额外噪音）。其余四列内容定长不会被截，不挂
        if (nCol == 1) pCell->setToolTip(strText);
    };

    for (int i = 0; i < vecRows.size(); ++i) {
        const CheckItemRow& row = vecRows[i];
        // 20260907 ZJH 整行底色按状态三选一：Ok 用空画刷显式清掉（不然上一轮 Ng/Missing 涂的颜色会在这个
        // QTableWidgetItem 被复用时残留下来，同旧版检查项表的老教训）
        QBrush brushBg;
        switch (row.state) {
        case CheckRowState::Ng:      brushBg = QBrush(colorNgBg); break;
        case CheckRowState::Missing: brushBg = QBrush(colorMissingBg); break;
        case CheckRowState::Ok:      brushBg = QBrush(); break;
        case CheckRowState::Warn:    brushBg = QBrush(colorWarnBg); break;   // 20260929 ZJH P5d：提示（P5d 起四选一）
        }
        setCell(i, 0, row.strIndex, brushBg);
        setCell(i, 1, row.strName, brushBg);
        // 20260928 ZJH ⑤b P3b：引擎给没跑成的个补的 NaN 项，提示里补一句这一个为什么没量（「#3 宽度：量不到边对」）
        // 20260929 ZJH 一个根因一行红：每次都写（空也写）——单元格是复用的，原先只在有提示时写，上一轮那行的提示会留在换了内容的行上；
        // 节点行（下标 -1）的全文就在名字里，省略号截掉的部分悬停看全
        QString strCellTip;
        if (!row.strTip.isEmpty()) strCellTip = row.strName + tr("：") + row.strTip;
        else if (row.nItemIndex < 0) strCellTip = row.strName;
        m_pTable->item(i, 1)->setToolTip(strCellTip);
        setCell(i, 2, row.strValue, brushBg);
        setCell(i, 3, row.strRange, brushBg);
        setCell(i, 4, row.strVerdict, brushBg);
        m_pTable->item(i, 4)->setTextAlignment(Qt::AlignCenter);   // 20260907 ZJH 判定列居中：简报硬指标
        // 20260915 ZJH M8-T2：可改时在「合格范围」格挂一句提示——这是运行画面里唯一一个双击有反应的格子，不提示没人知道
        m_pTable->item(i, 3)->setToolTip((m_bLimitEditable && row.nItemIndex >= 0) ? tr("双击改这一项的上下限（需工程师权限）") : QString());
    }
}

}
