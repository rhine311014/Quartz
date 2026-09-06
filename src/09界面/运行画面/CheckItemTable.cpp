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
        QStringLiteral("序号"), QStringLiteral("检查项"), QStringLiteral("实测"),
        QStringLiteral("合格范围"), QStringLiteral("判定")});
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 20260907 ZJH 只读展示：检查项来自算子运行结果，界面不允许改
    m_pTable->horizontalHeader()->setStretchLastSection(true);      // 20260907 ZJH 最后一列（判定）拉伸吃满剩余宽度
    m_pTable->verticalHeader()->setVisible(false);                  // 20260907 ZJH 不需要行号列，省出横向空间给正文
    m_pTable->verticalHeader()->setDefaultSectionSize(28);          // 20260907 ZJH 简报硬指标：行高 28
    pLayout->addWidget(m_pTable);

    // 20260907 ZJH 行底色直接从令牌算（colorNg/colorMissing 淡化），深浅切换时颜色值本身会变，QSS 重新生成这一步
    // 救不了这些手算的 QBrush——必须显式订阅 Theme::changed 主动 rebuild() 重上一遍色，否则切主题那一刻这张表
    // 会停在旧配色上，直到下一次 setItems/setNodeFilter 才会因为 rebuild 顺带刷新
    connect(&Theme::instance(), &Theme::changed, this, [this] { rebuild(); });
}

void CheckItemTable::setItems(const QVector<abi::CheckItem>& vecItems) {
    // 20260907 ZJH 与 CheckItemPanel 同一约定：调用方（节流器）每次给的是全量快照不是增量，整份存下来，
    // rebuild() 里按当前过滤器与 checkItemRows() 重新格式化一遍
    m_vecItems = vecItems;
    rebuild();
}

void CheckItemTable::setNodeFilter(const QString& strNode) {
    if (m_strNodeFilter == strNode) return;   // 20260907 ZJH 没变化就不用重建
    m_strNodeFilter = strNode;
    rebuild();
}

void CheckItemTable::rebuild() {
    // 20260907 ZJH 唯一的格式化入口：序号/范围/缺值破折号这些格式规则全在 checkItemRows()（Task 2），本类
    // 只管拿到手的五列文本往表格里摆、按 state 上色，不再自己拼数值字符串（这是与老 CheckItemPanel 的关键差异）
    const QVector<CheckItemRow> vecRows = checkItemRows(m_vecItems, m_strNodeFilter);
    const ThemeTokens& t = Theme::instance().tokens();

    // 20260907 ZJH 行数变化才 setRowCount，行数不变时复用已有 QTableWidgetItem 只改文字/底色——理由与
    // CheckItemPanel 同款：几十行 × 5 列每 100 ms 整表重建的分配成本没必要付
    if (m_pTable->rowCount() != vecRows.size()) {
        m_pTable->setRowCount(static_cast<int>(vecRows.size()));
    }

    // 20260907 ZJH 淡化：alpha 通道按主题深浅取值（简报字面值：深色 90、浅色 60），RGB 仍然是 colorNg/colorMissing
    // 本身，只是不透明度降低，让整行呈现"底色浅浅地透出来"的醒目而不刺眼效果；深浅两套主题面板底色不同，
    // 同一个 alpha 在深色底上和浅色底上视觉浓淡也天然不同，这也是要按 kind 分两档的原因
    const int nAlpha = (t.kind == ThemeKind::Dark) ? 90 : 60;
    QColor colorNgBg = t.colorNg;
    colorNgBg.setAlpha(nAlpha);
    QColor colorMissingBg = t.colorMissing;
    colorMissingBg.setAlpha(nAlpha);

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
    };

    for (int i = 0; i < vecRows.size(); ++i) {
        const CheckItemRow& row = vecRows[i];
        // 20260907 ZJH 整行底色按状态三选一：Ok 用空画刷显式清掉（不然上一轮 Ng/Missing 涂的颜色会在这个
        // QTableWidgetItem 被复用时残留下来，同 CheckItemPanel 的老教训）
        QBrush brushBg;
        switch (row.state) {
        case CheckRowState::Ng:      brushBg = QBrush(colorNgBg); break;
        case CheckRowState::Missing: brushBg = QBrush(colorMissingBg); break;
        case CheckRowState::Ok:      brushBg = QBrush(); break;
        }
        setCell(i, 0, row.strIndex, brushBg);
        setCell(i, 1, row.strName, brushBg);
        setCell(i, 2, row.strValue, brushBg);
        setCell(i, 3, row.strRange, brushBg);
        setCell(i, 4, row.strVerdict, brushBg);
        m_pTable->item(i, 4)->setTextAlignment(Qt::AlignCenter);   // 20260907 ZJH 判定列居中：简报硬指标
    }
}

}
