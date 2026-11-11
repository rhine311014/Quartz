#include "RulesPage.h"
#include "ButtonTone.h"   // 20261028 ZJH P3-e（审核 V9）：删除 / 清空这类按钮上危险语气
#include "Theme.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>   // std::min
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
// 20260929 ZJH 表头（与 CalcRulesTable.h 的 RuleColumn 同序）
// 20260930 ZJH P6c：按值返回、每次现译——函数内的 static 会把第一次调用时的语言钉住
QStringList headerTexts() {
    // 20261031 ZJH 八列表头文字，按当前语言现译
    return {QCoreApplication::translate("quartz::ui::RulesPage", "名称"), QCoreApplication::translate("quartz::ui::RulesPage", "表达式"), QCoreApplication::translate("quartz::ui::RulesPage", "下限"), QCoreApplication::translate("quartz::ui::RulesPage", "上限"),
            QCoreApplication::translate("quartz::ui::RulesPage", "级别"), QCoreApplication::translate("quartz::ui::RulesPage", "单位"), QCoreApplication::translate("quartz::ui::RulesPage", "试算值"), QCoreApplication::translate("quartz::ui::RulesPage", "判定")};
}
// 20260929 ZJH 页面的缺省说明（没有毛病、没有写回消息时摆这一句）
QString defaultHint() {
    // 20261031 ZJH 返回缺省说明（按当前语言现译）
    return QCoreApplication::translate("quartz::ui::RulesPage", "每条规则算一个值：结果是数按上下限判（空 = 不限），是真假按真判。引用上游写 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总。"
                          "级别「提示」越限只提示、不判 NG。整张表写对了才写进方案；运行到此之后试算栏给出每条的值与判定。");
}
// 20261111 ZJH S1：主界面说法的缺省说明（没有「运行到此」这个动作，试算栏在试跑 / 自动重跑之后更新）
QString defaultHintTrial() {
    return QCoreApplication::translate("quartz::ui::RulesPage", "每条规则算一个值：结果是数按上下限判（空 = 不限），是真假按真判。引用上游写 {节点.字段}，多值用 [k] 取第几个或 min / max / sum / avg / count 汇总。"
                          "级别「提示」越限只提示、不判 NG。整张表写对了才写进方案；试跑之后试算栏给出每条的值与判定。");
}
}   // namespace

// 20261031 ZJH 构造：顶上「原文…」切换钮，中间表格页 / 原文页两页叠放，底下消息行，最后接好全部信号
RulesPage::RulesPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 整页竖排
    pLayout->setContentsMargins(0, 0, 0, 0);  // 20261031 ZJH 四周不留边

    // 顶上一行：「原文…」两种模式都看得到（表格 ↔ 原文来回切）
    auto* pTop = new QHBoxLayout();
    pTop->addStretch(1);  // 20261031 ZJH 弹簧把按钮顶到最右
    m_pBtnRaw = new QPushButton(tr("原文…"), this);  // 20261031 ZJH 表格 / 原文切换按钮，文字随模式变
    m_pBtnRaw->setToolTip(tr("直接看 / 改规则的 JSON 原文"));  // 20261031 ZJH 悬停说明
    pTop->addWidget(m_pBtnRaw);                       // 20261031 ZJH 按钮放进顶行
    pLayout->addLayout(pTop);                      // 20261031 ZJH 顶行放进整页

    m_pStack = new QStackedWidget(this);           // 20261031 ZJH 两页叠放：0 = 表格页，1 = 原文页
    pLayout->addWidget(m_pStack, 1);               // 20261031 ZJH 叠放区占满剩余高度

    // ---- 表格页 ----
    auto* pTablePage = new QWidget(m_pStack);
    auto* pTableLay = new QVBoxLayout(pTablePage);  // 20261031 ZJH 表格页竖排
    pTableLay->setContentsMargins(0, 0, 0, 0);      // 20261031 ZJH 四周不留边
    m_pTable = new QTableWidget(0, kRuleColCount, pTablePage);  // 20261031 ZJH 规则表：先 0 行，列数取规则表的列数
    m_pTable->setHorizontalHeaderLabels(headerTexts());         // 20261031 ZJH 八列表头
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261031 ZJH 点一格选中整行
    m_pTable->setSelectionMode(QAbstractItemView::SingleSelection);  // 20261031 ZJH 一次只选一行（表达式编辑框跟随这一行）
    m_pTable->verticalHeader()->setVisible(false);                   // 20261031 ZJH 不要左侧行号
    // 20260929 ZJH 列宽用 Interactive + 表达式那一列拉伸：不用 ResizeToContents（逐项重摆是 O(n²)，见 memory「QTableWidget 自动列宽」）
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setSectionResizeMode(kRuleColExpr, QHeaderView::Stretch);  // 20261031 ZJH 表达式列拉伸，吃掉剩余宽度
    m_pTable->setColumnWidth(kRuleColName, 90);  // 20261031 ZJH 名称列初始宽度（像素）
    m_pTable->setColumnWidth(kRuleColMin, 64);   // 20261031 ZJH 下限列初始宽度
    m_pTable->setColumnWidth(kRuleColMax, 64);   // 20261031 ZJH 上限列初始宽度
    m_pTable->setColumnWidth(kRuleColLevel, 70);  // 20261031 ZJH 级别列初始宽度（放得下下拉）
    m_pTable->setColumnWidth(kRuleColUnit, 50);   // 20261031 ZJH 单位列初始宽度
    m_pTable->setColumnWidth(kRuleColValue, 84);  // 20261031 ZJH 试算值列初始宽度
    m_pTable->setColumnWidth(kRuleColVerdict, 56);  // 20261031 ZJH 试算判定列初始宽度
    pTableLay->addWidget(m_pTable, 1);              // 20261031 ZJH 表格占满表格页剩余高度

    auto* pRowBtns = new QHBoxLayout();             // 20261031 ZJH 表下一排行操作按钮
    m_pBtnAdd = new QPushButton(tr("添加"), pTablePage);  // 20261031 ZJH 追加一条空规则
    m_pBtnRemove = new QPushButton(tr("删除"), pTablePage);  // 20261031 ZJH 删除选中的那条
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);   // 20261028 ZJH P3-e（审核 V9）：删规则不可轻点——红描边红字（悬停红底白字）
    m_pBtnUp = new QPushButton(tr("上移"), pTablePage);  // 20261031 ZJH 选中行上移一位
    m_pBtnDown = new QPushButton(tr("下移"), pTablePage);    // 20261031 ZJH 选中行下移一位
    for (QPushButton* p : {m_pBtnAdd, m_pBtnRemove, m_pBtnUp, m_pBtnDown}) pRowBtns->addWidget(p);  // 20261031 ZJH 四颗按钮依次排进这一排
    pRowBtns->addStretch(1);  // 20261031 ZJH 弹簧把按钮挤到左边
    pTableLay->addLayout(pRowBtns);                        // 20261031 ZJH 这一排放进表格页

    // 选中行的表达式：单独一个编辑框——光标位置给「插入字段…」用（表格里的就地编辑框点完按钮就没了）
    auto* pExprRow = new QHBoxLayout();
    pExprRow->addWidget(new QLabel(tr("表达式"), pTablePage));  // 20261031 ZJH 编辑框左边的标签
    m_pExprEdit = new QLineEdit(pTablePage);                 // 20261031 ZJH 选中行的表达式编辑框
    m_pExprEdit->setPlaceholderText(tr("选中一行，在这里写表达式，如 abs({卡尺1.x} - {卡尺2.x})"));  // 20261031 ZJH 空时的灰字示例
    pExprRow->addWidget(m_pExprEdit, 1);                     // 20261031 ZJH 编辑框吃掉这一排的剩余宽度
    m_pBtnPick = new QPushButton(tr("插入字段…"), pTablePage);   // 20261031 ZJH 从上游选字段插到光标处
    m_pBtnPick->setToolTip(tr("从上游节点的输出里选一个，插到光标处"));        // 20261031 ZJH 悬停说明
    pExprRow->addWidget(m_pBtnPick);  // 20261031 ZJH 按钮排在编辑框右边
    pTableLay->addLayout(pExprRow);   // 20261031 ZJH 表达式这一排放进表格页
    m_pStack->addWidget(pTablePage);  // 20261031 ZJH 表格页成为叠放区第 0 页

    // ---- 原文页 ----
    auto* pRawPage = new QWidget(m_pStack);
    auto* pRawLay = new QVBoxLayout(pRawPage);  // 20261031 ZJH 原文页竖排
    pRawLay->setContentsMargins(0, 0, 0, 0);    // 20261031 ZJH 四周不留边
    m_pRawEdit = new QPlainTextEdit(pRawPage);  // 20261031 ZJH 规则的 JSON 原文编辑框
    m_pRawEdit->setLineWrapMode(QPlainTextEdit::NoWrap);  // 20261031 ZJH 不自动折行，JSON 长行横向滚动
    pRawLay->addWidget(m_pRawEdit, 1);                    // 20261031 ZJH 原文框占满原文页剩余高度
    auto* pRawBtns = new QHBoxLayout();                   // 20261031 ZJH 原文框下面一排按钮
    m_pBtnRawSave = new QPushButton(tr("写回原文"), pRawPage);  // 20261031 ZJH 把原文写回方案
    m_pBtnRawSave->setToolTip(tr("原文拆得开、每条都写对了才写进方案"));     // 20261031 ZJH 悬停说明写回的前提
    pRawBtns->addWidget(m_pBtnRawSave);                     // 20261031 ZJH 按钮放进这一排
    pRawBtns->addStretch(1);  // 20261031 ZJH 弹簧把按钮挤到左边
    pRawLay->addLayout(pRawBtns);  // 20261031 ZJH 这一排放进原文页
    m_pStack->addWidget(pRawPage);  // 20261031 ZJH 原文页成为叠放区第 1 页

    m_pMessage = new QLabel(defaultHint(), this);  // 20261031 ZJH 底部消息行，初始摆缺省说明
    m_pMessage->setWordWrap(true);                 // 20261031 ZJH 长句自动折行
    m_pMessage->setTextFormat(Qt::PlainText);      // 20261031 ZJH 按纯文本显示，不当富文本解析
    pLayout->addWidget(m_pMessage);                // 20261031 ZJH 消息行放在整页最底下

    // 20261031 ZJH 表格里改了一格：读回这一行，表达式列同步编辑框，然后检查并尝试写回
    connect(m_pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) {
        if (m_bLoading || !pItem) return;                        // 20261031 ZJH 灌表或改样式触发的回调不算用户编辑
        readRowFromTable(pItem->row());  // 20261031 ZJH 把这一行各格读回数据
        if (pItem->column() == kRuleColExpr) syncExprEditor();   // 表格里就地改了表达式：下面的编辑框跟上
        checkAndCommit();                // 20261031 ZJH 逐行检查，全对就写回
    });
    connect(m_pTable, &QTableWidget::currentCellChanged, this, [this](int, int, int, int) { syncExprEditor(); });  // 20261031 ZJH 换了选中格：表达式编辑框跟到新的一行
    // 边输边检查（不写回、不挪光标）：只把这一行的表达式换成正在输的再查一遍
    connect(m_pExprEdit, &QLineEdit::textEdited, this, [this](const QString& strText) {
        const int nRow = m_pTable->currentRow();  // 20261031 ZJH 当前选中行
        if (nRow < 0 || nRow >= m_vecRows.size()) return;  // 20261031 ZJH 没选中或越界不查
        QVector<RuleRow> vecTry = m_vecRows;               // 20261031 ZJH 拿一份副本来试，不动正式数据
        vecTry[nRow].strExpr = strText;                    // 20261031 ZJH 只把这一行换成正在输的表达式
        paintChecks(checkRows(vecTry));                    // 20261031 ZJH 查副本并标红，不写回
    });
    // 20261031 ZJH 编辑框输完（回车或失焦）：表达式写回数据与表格那一格，再检查写回
    connect(m_pExprEdit, &QLineEdit::editingFinished, this, [this] {
        const int nRow = m_pTable->currentRow();           // 20261031 ZJH 当前选中行
        if (nRow < 0 || nRow >= m_vecRows.size() || m_vecRows[nRow].strExpr == m_pExprEdit->text()) return;   // 没变：不重复写
        m_vecRows[nRow].strExpr = m_pExprEdit->text();     // 20261031 ZJH 编辑框的字写回这一行的数据
        m_bLoading = true;   // 表格那一格跟上，不触发 itemChanged
        if (QTableWidgetItem* pCell = m_pTable->item(nRow, kRuleColExpr)) pCell->setText(m_pExprEdit->text());  // 20261031 ZJH 表格那一格同步成编辑框的字
        m_bLoading = false;  // 20261031 ZJH 同步完放开 itemChanged
        checkAndCommit();    // 20261031 ZJH 检查，全对就写回方案
    });
    connect(m_pBtnAdd, &QPushButton::clicked, this, &RulesPage::onAdd);  // 20261031 ZJH 「添加」
    connect(m_pBtnRemove, &QPushButton::clicked, this, &RulesPage::onRemove);  // 20261031 ZJH 「删除」
    connect(m_pBtnUp, &QPushButton::clicked, this, [this] { onMove(-1); });    // 20261031 ZJH 「上移」：往前挪一位
    connect(m_pBtnDown, &QPushButton::clicked, this, [this] { onMove(1); });   // 20261031 ZJH 「下移」：往后挪一位
    connect(m_pBtnPick, &QPushButton::clicked, this, &RulesPage::onInsertField);  // 20261031 ZJH 「插入字段…」
    connect(m_pBtnRaw, &QPushButton::clicked, this, &RulesPage::onToggleRaw);     // 20261031 ZJH 表格 / 原文切换
    connect(m_pBtnRawSave, &QPushButton::clicked, this, &RulesPage::onRawCommit);  // 20261031 ZJH 「写回原文」
    connect(&Theme::instance(), &Theme::changed, this, [this] {   // 换主题：标红与试算的颜色跟着换
        paintChecks(checkRows(m_vecRows));                        // 20261031 ZJH 按新主题色重标毛病格
        paintTrial();  // 20261031 ZJH 试算栏换新主题色
    });
}

// 20261031 ZJH 喂规则原文：拆得开就重摆表格并标出现有毛病，拆不开只给原文编辑
void RulesPage::setRules(const QString& strNode, const QString& strJson) {
    const bool bSameNode = strNode == m_strNode;  // 20261031 ZJH 是否还是同一个节点（决定能否跳过重摆）
    m_strNode = strNode;  // 20261031 ZJH 记下当前编辑的节点
    QVector<RuleRow> vecRows;                     // 20261031 ZJH 拆出来的行
    QString strErr;       // 20261031 ZJH 拆不开时的原因
    if (!rowsFromJson(strJson, &vecRows, &strErr)) {   // 表格装不下：只给原文编辑（裁定 P5-s）
        m_vecRows.clear();                        // 20261031 ZJH 表格数据清空
        m_bDirty = false;  // 20261031 ZJH 原文就是方案里的那份，不算没写回的改动
        m_pRawEdit->setPlainText(strJson);        // 20261031 ZJH 原文原样摆进原文框
        m_pStack->setCurrentIndex(1);             // 20261031 ZJH 切到原文页
        m_pBtnRaw->setText(tr("表格"));             // 20261031 ZJH 按钮改成切回表格
        setMessage(tr("%1。先在原文里改好（写回原文），表格才打得开").arg(strErr), true);  // 20261031 ZJH 消息行说坏在哪、要先改好
        return;  // 20261031 ZJH 只能原文编辑，不走后面的表格流程
    }
    // 同一个节点、方案里的原文就是这张表写回去的那份：不重摆（重摆会丢掉选中行与编辑框的光标）
    if (bSameNode && !m_bDirty && m_pStack->currentIndex() == 0 && rowsToJson(vecRows) == rowsToJson(m_vecRows)) return;
    m_vecRows = vecRows;  // 20261031 ZJH 采用方案里的这一份
    m_bDirty = false;     // 20261031 ZJH 以方案为准，清掉没写回标记
    m_pStack->setCurrentIndex(0);  // 20261031 ZJH 切到表格页
    m_pBtnRaw->setText(tr("原文…"));  // 20261031 ZJH 按钮回到「原文…」
    rebuildTable();                 // 20261031 ZJH 按新数据重摆表格
    const QVector<RowCheck> vecChecks = checkRows(m_vecRows);  // 20261031 ZJH 逐行检查现有规则
    paintChecks(vecChecks);   // 方案里现有的毛病照样标出来（不写回——原文就是方案里的）
    if (allRowsOk(vecChecks)) setMessage(idleHint(), m_bReadOnly);  // 20261031 ZJH 全对才摆缺省说明（有毛病时消息已由标红那一步写好）；20261111 ZJH S1：只读态说原因
    paintTrial();             // 20261031 ZJH 试算栏按上一轮结果刷新
    if (!m_vecRows.isEmpty() && m_pTable->currentRow() < 0) m_pTable->setCurrentCell(0, kRuleColName);  // 20261031 ZJH 有规则又没选中行时选中第一行
    syncExprEditor();         // 20261031 ZJH 表达式编辑框跟上选中行
}

// 20261031 ZJH 本地运行完回填这一轮的标量表，刷新试算栏
void RulesPage::setTrial(const QHash<QString, QVariantList>& mapScalars) {
    m_mapTrial = mapScalars;  // 20261031 ZJH 记下这一轮的标量表
    paintTrial();             // 20261031 ZJH 试算栏两栏重画
}

// 20261031 ZJH 当前在编辑的规则原文：原文模式取原文框，表格模式由表格数据转出
QString RulesPage::currentJson() const {
    return isRawMode() ? m_pRawEdit->toPlainText() : rowsToJson(m_vecRows);  // 20261031 ZJH 按模式取原文
}

// 20261031 ZJH 是否处在原文编辑模式
bool RulesPage::isRawMode() const {
    return m_pStack->currentIndex() == 1;  // 20261031 ZJH 叠放区第 1 页就是原文页
}

// 20261031 ZJH 按「m_vecRows」重摆整张表格，级别列用下拉盖在垫底的空格上
void RulesPage::rebuildTable() {
    m_bLoading = true;   // 灌表时 setItem 会触发 itemChanged，不能拿灌了一半的表去写回
    m_pTable->setRowCount(static_cast<int>(m_vecRows.size()));  // 20261031 ZJH 行数跟规则条数一致
    for (int r = 0; r < m_vecRows.size(); ++r) {                // 20261031 ZJH 逐条规则灌一行
        const RuleRow& row = m_vecRows[r];                      // 20261031 ZJH 这一行的数据
        // 20261031 ZJH 小工具：在第 nCol 列放一格文字，按需关掉就地编辑
        const auto setText = [this, r](int nCol, const QString& strText, bool bEditable) {
            auto* pCell = new QTableWidgetItem(strText);        // 20261031 ZJH 新建一格
            if (!bEditable) pCell->setFlags(pCell->flags() & ~Qt::ItemIsEditable);  // 20261031 ZJH 不可编辑的格去掉可编辑标志
            m_pTable->setItem(r, nCol, pCell);                  // 20261031 ZJH 放进表格（表格接管所有权）
        };
        setText(kRuleColName, row.strName, true);               // 20261031 ZJH 名称，可编辑
        setText(kRuleColExpr, row.strExpr, true);               // 20261031 ZJH 表达式，可编辑
        setText(kRuleColMin, row.strMin, true);                 // 20261031 ZJH 下限，可编辑（空 = 不限）
        setText(kRuleColMax, row.strMax, true);     // 20261031 ZJH 上限，可编辑（空 = 不限）
        setText(kRuleColLevel, QString(), false);   // 底下垫一格（标红用）；上面盖下拉
        setText(kRuleColUnit, row.strUnit, true);   // 20261031 ZJH 单位，可编辑
        setText(kRuleColValue, QStringLiteral("—"), false);  // 20261031 ZJH 试算值先摆占位，试算回来再填
        setText(kRuleColVerdict, QStringLiteral("—"), false);  // 20261031 ZJH 试算判定同样先占位
        auto* pLevel = new QComboBox(m_pTable);                // 20261031 ZJH 级别下拉，盖在垫底的那一格上
        pLevel->addItems({QStringLiteral("NG"), tr("提示")});    // 20261031 ZJH 两档：NG / 提示
        pLevel->setCurrentIndex(row.bWarn ? 1 : 0);            // 20261031 ZJH 按这一行的提示标志选档
        pLevel->setToolTip(tr("NG：越限判不合格；提示：越限只提示、不判 NG"));    // 20261031 ZJH 悬停说明两档的区别
        // 20261031 ZJH 改了档位：写回这一行的提示标志，检查并尝试写回
        connect(pLevel, &QComboBox::currentIndexChanged, this, [this, r](int nIndex) {
            if (m_bLoading || r >= m_vecRows.size()) return;   // 20261031 ZJH 灌表中，或这一行已不在（表被重摆过）时不处理
            m_vecRows[r].bWarn = nIndex == 1;                  // 20261031 ZJH 第 1 档就是「提示」
            checkAndCommit();  // 20261031 ZJH 检查，全对就写回
        });
        m_pTable->setCellWidget(r, kRuleColLevel, pLevel);     // 20261031 ZJH 下拉作为这一格的控件
        pLevel->setEnabled(!m_bReadOnly);                      // 20261111 ZJH S1：只读态下拉不让改
    }
    m_bLoading = false;  // 20261031 ZJH 灌完放开 itemChanged
}

// 20261031 ZJH 表格里改了第 nRow 行：把可编辑的五格文字读回数据（级别走下拉，不在这里读）
void RulesPage::readRowFromTable(int nRow) {
    if (nRow < 0 || nRow >= m_vecRows.size()) return;  // 20261031 ZJH 越界不读
    // 20261031 ZJH 小工具：取这一行第 nCol 列的文字，没有格时给空串
    const auto textOf = [this, nRow](int nCol) {
        const QTableWidgetItem* pCell = m_pTable->item(nRow, nCol);  // 20261031 ZJH 这一格
        return pCell ? pCell->text() : QString();                    // 20261031 ZJH 有格取文字，没有给空串
    };
    RuleRow& row = m_vecRows[nRow];  // 20261031 ZJH 直接改数据里的这一行
    row.strName = textOf(kRuleColName);  // 20261031 ZJH 名称
    row.strExpr = textOf(kRuleColExpr);  // 20261031 ZJH 表达式
    row.strMin = textOf(kRuleColMin);    // 20261031 ZJH 下限
    row.strMax = textOf(kRuleColMax);    // 20261031 ZJH 上限
    row.strUnit = textOf(kRuleColUnit);  // 20261031 ZJH 单位
}

// 20261031 ZJH 逐行检查并标红：全对才经注入的写回函数写进方案，写进去后发「rulesCommitted」
void RulesPage::checkAndCommit() {
    const QVector<RowCheck> vecChecks = checkRows(m_vecRows);  // 20261031 ZJH 与计算节点同一份解析，逐行检查
    paintChecks(vecChecks);        // 20261031 ZJH 毛病格标红，消息行说第一处
    const int nRow = m_pTable->currentRow();                   // 20261031 ZJH 当前选中行，用来放光标
    if (!allRowsOk(vecChecks)) {   // 有一行没写对：整张表先不写回（裁定 P5-p），产线继续用上一份
        m_bDirty = true;           // 20261031 ZJH 记下有没写回的改动
        if (nRow >= 0 && nRow < vecChecks.size() && vecChecks[nRow].nExprPos >= 0) m_pExprEdit->setCursorPosition(vecChecks[nRow].nExprPos);   // 光标放到出错处
        paintTrial();              // 20261031 ZJH 试算栏改成占位（这一轮跑的不是这张表）
        return;                    // 20261031 ZJH 不写回
    }
    const QString strJson = rowsToJson(m_vecRows);  // 20261031 ZJH 整张表转成原文
    if (!m_fnSave) {               // 20261031 ZJH 宿主没注入写回函数
        m_bDirty = true;           // 20261031 ZJH 没写进去，算没写回的改动
        setMessage(tr("没接上写回（内部错误）"), true);        // 20261031 ZJH 消息行报内部错误
        return;                    // 20261031 ZJH 不写回
    }
    QString strErr;                // 20261031 ZJH 写回失败的原因
    if (!m_fnSave(strJson, &strErr)) {  // 20261031 ZJH 写回被方案拒绝
        m_bDirty = true;                // 20261031 ZJH 没写进去，算没写回的改动
        setMessage(tr("没写进方案：%1").arg(strErr), true);  // 20261031 ZJH 消息行说方案拒绝的原因
        paintTrial();                   // 20261031 ZJH 试算栏改成占位
        return;  // 20261031 ZJH 写回失败，到此为止
    }
    m_bDirty = false;                   // 20261031 ZJH 写进去了，不再有没写回的改动
    // 不说「正在试算」：设置里关了「改参后自动运行到此」时不会跑，这句要两种情况都对
    setMessage(m_bTrialWording ? tr("已写进方案（%1 条规则）；试跑之后试算栏更新").arg(m_vecRows.size()) : tr("已写进方案（%1 条规则）；运行到此之后试算栏更新").arg(m_vecRows.size()), false);   // 20261111 ZJH S1：主界面说「试跑」
    paintTrial();                       // 20261031 ZJH 试算栏回到按上一轮结果显示
    emit rulesCommitted(strJson);       // 20261031 ZJH 通知窗口自动运行到此，并让编辑器 / 运行画面刷新
}

// 20261031 ZJH 按检查结果给名称到单位几栏标红底并挂提示，再把第一处毛病写进消息行
void RulesPage::paintChecks(const QVector<RowCheck>& vecChecks) {
    const ThemeTokens& t = Theme::instance().tokens();        // 20261031 ZJH 当前主题的色板
    QColor colorBad = t.colorNg;  // 20261031 ZJH 毛病格底色取 NG 色
    colorBad.setAlpha(t.kind == ThemeKind::Dark ? 90 : 60);   // 同检查项表的淡化口径
    m_bLoading = true;   // 改底色 / 提示也会触发 itemChanged
    int nFirstBad = -1;  // 20261031 ZJH 第一处有毛病的行，-1 = 没有
    for (int r = 0; r < m_pTable->rowCount() && r < vecChecks.size(); ++r) {  // 20261031 ZJH 逐行，行数取表格与检查结果的较小者
        for (int c = kRuleColName; c <= kRuleColUnit; ++c) {                  // 20261031 ZJH 名称到单位这几栏（试算两栏不标）
            QTableWidgetItem* pCell = m_pTable->item(r, c);                   // 20261031 ZJH 这一格
            if (!pCell) continue;  // 20261031 ZJH 没有格就跳过
            const bool bBad = vecChecks[r].vecColumns.contains(c);            // 20261031 ZJH 这一栏是否被判有毛病
            pCell->setBackground(bBad ? QBrush(colorBad) : QBrush());         // 20261031 ZJH 有毛病铺淡红底，没有就清回缺省
            pCell->setToolTip(bBad ? vecChecks[r].strText : QString());       // 20261031 ZJH 有毛病时悬停说原因
        }
        if (nFirstBad < 0 && !vecChecks[r].ok()) nFirstBad = r;               // 20261031 ZJH 记下第一处有毛病的行
    }
    m_bLoading = false;  // 20261031 ZJH 标完放开 itemChanged
    m_vecLastChecks = vecChecks;  // 20261031 ZJH 留着，换选中行时给编辑框描边用
    paintExprEditor();   // 选中行的高亮盖住那一格的红底：表达式编辑框跟着描红边
    if (nFirstBad >= 0) {         // 20261031 ZJH 有毛病才改消息行（没毛病时的消息由调用方定）
        int nBad = 0;             // 20261031 ZJH 有毛病的规则条数
        for (const RowCheck& c : vecChecks) nBad += c.ok() ? 0 : 1;  // 20261031 ZJH 逐条累计
        setMessage(tr("有 %1 条规则没写对，改好了才写进方案（产线仍用上一份）：%2").arg(nBad).arg(vecChecks[nFirstBad].strText), true);  // 20261031 ZJH 消息行说条数与第一处原因
    }
}

// 20261031 ZJH 选中行的表达式有毛病时给编辑框描红边、挂提示，没毛病清回主题样式
void RulesPage::paintExprEditor() {
    const int nRow = m_pTable->currentRow();  // 20261031 ZJH 当前选中行
    const bool bBad = nRow >= 0 && nRow < m_vecLastChecks.size() && m_vecLastChecks[nRow].vecColumns.contains(kRuleColExpr);  // 20261031 ZJH 选中行上次检查时表达式那一栏有毛病
    // 只描边框（其余照主题样式表）；没毛病时清掉本控件自己的样式，回到主题
    m_pExprEdit->setStyleSheet(bBad ? QStringLiteral("QLineEdit { border: 1px solid %1; }").arg(Theme::instance().tokens().colorNgText.name()) : QString());
    m_pExprEdit->setToolTip(bBad ? m_vecLastChecks[nRow].strText : QString());  // 20261031 ZJH 悬停说毛病原因，没毛病清掉
}

// 20261031 ZJH 填试算值与试算判定两栏：有没写回的改动时全摆占位，否则按上一轮的标量表算
void RulesPage::paintTrial() {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的色板
    // 表格有没写回的改动时，上一轮跑的不是这张表：试算栏写「—」
    const QVector<RuleTrialCell> vecCells = m_bDirty ? QVector<RuleTrialCell>(m_vecRows.size()) : trialCells(m_vecRows, m_strNode, m_mapTrial);
    m_bLoading = true;  // 20261031 ZJH 改字与颜色会触发 itemChanged，先挡住
    for (int r = 0; r < m_pTable->rowCount() && r < vecCells.size(); ++r) {  // 20261031 ZJH 逐行，行数取两者的较小者
        const RuleTrialCell& cell = vecCells[r];  // 20261031 ZJH 这一行的试算结果
        QColor color = t.colorTextDim;            // 20261031 ZJH 缺省灰色（没跑 / 不适用）
        if (cell.nTone == 1) color = t.colorOkText;  // 20261031 ZJH 1 = OK，用 OK 字色
        else if (cell.nTone == 2) color = t.colorNgText;  // 20261031 ZJH 2 = NG，用 NG 字色
        else if (cell.nTone == 3) color = t.colorWarnText;  // 20261031 ZJH 3 = 提示，用警示字色
        for (int c : {static_cast<int>(kRuleColValue), static_cast<int>(kRuleColVerdict)}) {  // 20261031 ZJH 试算值、试算判定两栏
            QTableWidgetItem* pCell = m_pTable->item(r, c);  // 20261031 ZJH 这一格
            if (!pCell) continue;  // 20261031 ZJH 没有格就跳过
            const QString strText = c == kRuleColValue ? cell.strValue : cell.strVerdict;     // 20261031 ZJH 按栏取试算值或判定文字
            pCell->setText(strText.isEmpty() ? QStringLiteral("—") : strText);                // 20261031 ZJH 空的摆占位
            pCell->setForeground(QBrush(c == kRuleColVerdict ? color : t.colorText));         // 20261031 ZJH 判定按结果着色，试算值用正文色
            pCell->setToolTip(cell.strTip);  // 20261031 ZJH 悬停说明
        }
    }
    m_bLoading = false;                      // 20261031 ZJH 填完放开 itemChanged
}

// 20261031 ZJH 选中行变了：表达式编辑框、插入字段与行操作按钮的可用性都跟着这一行
void RulesPage::syncExprEditor() {
    const int nRow = m_pTable->currentRow();  // 20261031 ZJH 当前选中行
    const bool bHasRow = nRow >= 0 && nRow < m_vecRows.size();  // 20261031 ZJH 有没有选中一条有效的规则
    m_pExprEdit->setEnabled(bHasRow);         // 20261031 ZJH 没选中时编辑框不可用
    m_pBtnPick->setEnabled(bHasRow && m_fnPick != nullptr && !m_bReadOnly);     // 20261031 ZJH 插入字段还要宿主注入了选字段函数；20261111 ZJH S1：只读态不可用
    m_pBtnRemove->setEnabled(bHasRow && !m_bReadOnly);        // 20261031 ZJH 选中了才能删
    m_pBtnUp->setEnabled(bHasRow && nRow > 0 && !m_bReadOnly);                  // 20261031 ZJH 第一行不能再上移
    m_pBtnDown->setEnabled(bHasRow && nRow + 1 < m_vecRows.size() && !m_bReadOnly);  // 20261031 ZJH 最后一行不能再下移
    m_pBtnAdd->setEnabled(!m_bReadOnly);      // 20261111 ZJH S1：只读态不能添加
    m_pExprEdit->setReadOnly(m_bReadOnly);    // 20261111 ZJH S1：只读态表达式框只能看
    m_pExprEdit->setText(bHasRow ? m_vecRows[nRow].strExpr : QString());  // 20261031 ZJH 编辑框摆这一行的表达式
    paintExprEditor();   // 换了选中行：红边跟着这一行
}

// 20261031 ZJH 添加一条空规则并选中它，直接进入名称格编辑
void RulesPage::onAdd() {
    m_vecRows.push_back(RuleRow{});  // 20261031 ZJH 末尾追加一条空规则
    rebuildTable();                  // 20261031 ZJH 重摆表格
    const int nRow = static_cast<int>(m_vecRows.size()) - 1;  // 20261031 ZJH 新行的行号
    m_pTable->setCurrentCell(nRow, kRuleColName);             // 20261031 ZJH 选中新行
    syncExprEditor();   // 20261031 ZJH 表达式编辑框跟上新行
    checkAndCommit();   // 空行缺名字、缺表达式：标红、不写回，消息行说要填什么
    m_pTable->editItem(m_pTable->item(nRow, kRuleColName));   // 直接开始写名字
}

// 20261031 ZJH 删除选中的规则，选中挪到原位置（删的是末行则挪到新末行），再检查写回
void RulesPage::onRemove() {
    const int nRow = m_pTable->currentRow();  // 20261031 ZJH 当前选中行
    if (nRow < 0 || nRow >= m_vecRows.size()) return;  // 20261031 ZJH 没选中或越界不删
    m_vecRows.removeAt(nRow);                 // 20261031 ZJH 从数据里删掉这一条
    rebuildTable();  // 20261031 ZJH 重摆表格
    if (!m_vecRows.isEmpty()) m_pTable->setCurrentCell(std::min(nRow, static_cast<int>(m_vecRows.size()) - 1), kRuleColName);  // 20261031 ZJH 还有规则就重新选中一行
    syncExprEditor();  // 20261031 ZJH 表达式编辑框跟上选中行
    checkAndCommit();  // 20261031 ZJH 检查，全对就写回
}

// 20261031 ZJH 选中的规则挪一位（nDelta 为 -1 上移、1 下移），再检查写回
void RulesPage::onMove(int nDelta) {
    const int nRow = m_pTable->currentRow();  // 20261031 ZJH 当前选中行
    const int nTo = nRow + nDelta;            // 20261031 ZJH 目标位置
    if (nRow < 0 || nRow >= m_vecRows.size() || nTo < 0 || nTo >= m_vecRows.size()) return;  // 20261031 ZJH 没选中或会挪出表外时不动
    m_vecRows.swapItemsAt(nRow, nTo);   // 顺序决定 value1 … value8 的槽位：挪了之后引用槽位的下游要跟着看（消息行不另说，体检会指出）
    rebuildTable();                     // 20261031 ZJH 重摆表格
    m_pTable->setCurrentCell(nTo, kRuleColName);  // 20261031 ZJH 选中跟着挪过去的那一条
    syncExprEditor();                   // 20261031 ZJH 表达式编辑框跟上
    checkAndCommit();                   // 20261031 ZJH 检查，全对就写回
}

// 20261031 ZJH 「插入字段…」：弹选字段窗，把引用插到编辑框光标处，并写回这一行
void RulesPage::onInsertField() {
    const int nRow = m_pTable->currentRow();            // 20261031 ZJH 当前选中行
    if (nRow < 0 || nRow >= m_vecRows.size() || !m_fnPick) return;  // 20261031 ZJH 没选中或没注入选字段函数时不做
    QString strNode, strField;  // 20261031 ZJH 选中的节点名与字段名
    if (!m_fnPick(this, &strNode, &strField)) return;   // 取消
    const int nCursor = m_pExprEdit->cursorPosition();  // 20261031 ZJH 记下当前光标位置
    int nNewCursor = 0;         // 20261031 ZJH 插入后光标应在的位置
    const QString strText = insertReference(m_pExprEdit->text(), nCursor, strNode, strField, &nNewCursor);  // 20261031 ZJH 在光标处插入引用，拿回新文字与新光标
    m_pExprEdit->setText(strText);                      // 20261031 ZJH 编辑框换成新文字
    m_pExprEdit->setCursorPosition(nNewCursor);         // 20261031 ZJH 光标放到插入的引用之后
    m_pExprEdit->setFocus();  // 20261031 ZJH 焦点回到编辑框，方便接着写
    m_vecRows[nRow].strExpr = strText;                  // 20261031 ZJH 写回数据
    m_bLoading = true;        // 20261031 ZJH 同步表格那一格时挡住 itemChanged
    if (QTableWidgetItem* pCell = m_pTable->item(nRow, kRuleColExpr)) pCell->setText(strText);  // 20261031 ZJH 表格那一格同步
    m_bLoading = false;       // 20261031 ZJH 同步完放开
    checkAndCommit();         // 20261031 ZJH 检查，全对就写回
}

// 20261031 ZJH 表格与原文两种模式来回切：去原文直接切，回表格要原文拆得开
void RulesPage::onToggleRaw() {
    if (!isRawMode()) {   // 表格 → 原文：当前的表（含没写回的改动）
        m_pRawEdit->setPlainText(rowsToJson(m_vecRows));  // 20261031 ZJH 当前的表（含没写回的改动）转成原文摆进原文框
        m_pStack->setCurrentIndex(1);                     // 20261031 ZJH 切到原文页
        m_pBtnRaw->setText(tr("表格"));                     // 20261031 ZJH 按钮改成切回表格
        setMessage(tr("原文模式：改完点「写回原文」；切回表格前原文要拆得开"), false);  // 20261031 ZJH 消息行说原文模式怎么用
        return;                 // 20261031 ZJH 已切到原文，结束
    }
    QVector<RuleRow> vecRows;   // 原文 → 表格：拆得开才切
    QString strErr;             // 20261031 ZJH 拆不开的原因
    if (!rowsFromJson(m_pRawEdit->toPlainText(), &vecRows, &strErr)) {  // 20261031 ZJH 原文拆不开时不切
        setMessage(tr("%1，还不能切回表格").arg(strErr), true);                 // 20261031 ZJH 消息行说为什么切不回去
        return;                 // 20261031 ZJH 留在原文页
    }
    const bool bChanged = rowsToJson(vecRows) != rowsToJson(m_vecRows);  // 20261031 ZJH 原文是否与切过去之前的表不同
    m_vecRows = vecRows;        // 20261031 ZJH 采用原文拆出的行
    m_pStack->setCurrentIndex(0);  // 20261031 ZJH 切到表格页
    m_pBtnRaw->setText(tr("原文…"));  // 20261031 ZJH 按钮回到「原文…」
    rebuildTable();                 // 20261031 ZJH 按新数据重摆表格
    if (!m_vecRows.isEmpty()) m_pTable->setCurrentCell(0, kRuleColName);  // 20261031 ZJH 有规则就选中第一行
    syncExprEditor();       // 20261031 ZJH 表达式编辑框跟上
    if (bChanged) {         // 20261031 ZJH 原文里改过才需要写回
        checkAndCommit();   // 原文里改过：按表格的规矩检查、写回
    } else {                // 20261031 ZJH 没改：只重标毛病与试算，不写回
        paintChecks(checkRows(m_vecRows));  // 20261031 ZJH 重标毛病格
        paintTrial();                       // 20261031 ZJH 试算栏重画
    }
}

// 20261031 ZJH 原文页「写回原文」：原文拆得开、每条都写对才走同一条写回
void RulesPage::onRawCommit() {
    QVector<RuleRow> vecRows;  // 20261031 ZJH 拆出来的行
    QString strErr;            // 20261031 ZJH 拆不开时的原因
    if (!rowsFromJson(m_pRawEdit->toPlainText(), &vecRows, &strErr)) {   // 拆不开的原文不写回（同裁定 P5-p）
        setMessage(tr("%1，没写回").arg(strErr), true);                      // 20261031 ZJH 消息行说没写回的原因
        return;                // 20261031 ZJH 不写回
    }
    const QVector<RowCheck> vecChecks = checkRows(vecRows);              // 20261031 ZJH 逐条检查拆出来的规则
    for (const RowCheck& c : vecChecks) {                // 20261031 ZJH 找第一条有毛病的
        if (c.ok()) continue;  // 20261031 ZJH 这条没毛病，看下一条
        setMessage(tr("没写回：%1").arg(c.strText), true);   // 有一条没写对：同表格，整段不写
        return;                // 20261031 ZJH 不写回
    }
    m_vecRows = vecRows;       // 20261031 ZJH 采用原文拆出的行
    rebuildTable();     // 表格的数据跟上（切回表格时就是这一份）
    checkAndCommit();   // 走同一条写回
}

// 20261111 ZJH S1：消息行此刻的字
QString RulesPage::messageText() const { return m_pMessage->text(); }

// 20261111 ZJH S1：没有毛病、没有写回消息时摆的那句：只读态说原因，否则按宿主说法给缺省说明
QString RulesPage::idleHint() const {
    if (m_bReadOnly && !m_strReadOnlyWhy.isEmpty()) return m_strReadOnlyWhy;   // 20261111 ZJH S1：只读：说为什么不能改
    return m_bTrialWording ? defaultHintTrial() : defaultHint();               // 20261111 ZJH S1：主界面 / 窗口各用各的说法
}

// 20261111 ZJH S1：按只读态刷新各控件：表格不让就地编辑、级别下拉、行操作按钮、表达式框、原文框与「写回原文」
void RulesPage::applyReadOnly() {
    m_pTable->setEditTriggers(m_bReadOnly ? QAbstractItemView::NoEditTriggers : QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed | QAbstractItemView::AnyKeyPressed);   // 20261111 ZJH S1：只读态不开单元格编辑器（缺省触发方式即后一组）
    for (int r = 0; r < m_pTable->rowCount(); ++r) {   // 20261111 ZJH S1：逐行的级别下拉
        if (QWidget* pLevel = m_pTable->cellWidget(r, kRuleColLevel)) pLevel->setEnabled(!m_bReadOnly);   // 20261111 ZJH S1：只读态灰掉
    }
    m_pRawEdit->setReadOnly(m_bReadOnly);          // 20261111 ZJH S1：原文只读
    m_pBtnRawSave->setEnabled(!m_bReadOnly);       // 20261111 ZJH S1：只读态不能写回
    syncExprEditor();                              // 20261111 ZJH S1：行操作按钮与表达式框跟上
}

// 20261111 ZJH S1：设只读态与原因（没变不动）；消息行没被毛病占着时换成原因 / 缺省说明
void RulesPage::setReadOnly(bool bReadOnly, const QString& strWhy) {
    if (m_bReadOnly == bReadOnly && m_strReadOnlyWhy == strWhy) return;   // 20261111 ZJH S1：没变不动
    m_bReadOnly = bReadOnly;        // 20261111 ZJH S1：记下新态
    m_strReadOnlyWhy = strWhy;      // 20261111 ZJH S1：记下原因
    applyReadOnly();                // 20261111 ZJH S1：控件跟上
    if (allRowsOk(checkRows(m_vecRows)) && !isRawMode()) setMessage(idleHint(), m_bReadOnly);   // 20261111 ZJH S1：没有毛病占着消息行：摆原因 / 缺省说明
}

// 20261031 ZJH 写消息行：错误用 NG 字色，普通消息用暗淡字色
void RulesPage::setMessage(const QString& strText, bool bError) {
    const ThemeTokens& t = Theme::instance().tokens();  // 20261031 ZJH 当前主题的色板
    m_pMessage->setText(strText);                       // 20261031 ZJH 摆文字
    m_pMessage->setStyleSheet(QStringLiteral("color: %1;").arg((bError ? t.colorNgText : t.colorTextDim).name()));  // 20261031 ZJH 按是否错误换字色
}

}
