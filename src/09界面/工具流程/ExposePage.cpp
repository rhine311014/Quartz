// 20261015 ZJH Q13c-T4「配方参数和结果」页（见头文件）
#include "ExposePage.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌
#include "ThemedStyle.h"   // 20261028 ZJH P3-e（审核 V18）：烘进行内样式表的令牌色登记成跟主题（切主题重设）
#include "SolutionInterface.h"   // exposeTypeName：类型列的写法
#include "Theme.h"               // 主题令牌（标红、只读发灰）
#include "ButtonTone.h"          // 20261028 ZJH P3-e（审核 V9）：「删除」危险语气

#include <QComboBox>             // 20261015 ZJH Q13c 评审 B-I2：类型格的下拉
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMap>
#include <QMenu>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QStyledItemDelegate>   // 20261015 ZJH 类型格的编辑器
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

namespace quartz::ui {  // 20261015 ZJH 界面层命名空间

// 20261015 ZJH Q13c 评审 B-I2：类型格的编辑器——下拉只列这一行能改成的类型（ExposeRow::lstTypes）；选完写回格子文字，
// 经 itemChanged 走与名字 / 位号同一条排队提交的路
class ExposeTypeDelegate : public QStyledItemDelegate {
public:
    ExposeTypeDelegate(ExposePage* pPage, bool bParam) : QStyledItemDelegate(pPage), m_pPage(pPage), m_bParam(bParam) {}   // 20261015 ZJH 记住页面与哪张表
    QWidget* createEditor(QWidget* pParent, const QStyleOptionViewItem& option, const QModelIndex& index) const override {  // 20261015 ZJH 开编辑时建编辑器：类型列给下拉
        if (index.column() != ExposePage::ColType) return QStyledItemDelegate::createEditor(pParent, option, index);   // 20261015 ZJH 别的列：缺省编辑器
        auto* pCombo = new QComboBox(pParent);   // 20261015 ZJH 下拉
        const QVector<ExposeRow>& vec = m_pPage->rowsOf(m_bParam);   // 20261015 ZJH 这张表的行
        if (index.row() >= 0 && index.row() < vec.size()) pCombo->addItems(vec[index.row()].lstTypes);   // 20261015 ZJH 只列能改成的
        return pCombo;   // 20261015 ZJH 交给表
    }
    void setEditorData(QWidget* pEditor, const QModelIndex& index) const override {  // 20261015 ZJH 编辑器打开时按格子此刻的字设初值
        auto* pCombo = qobject_cast<QComboBox*>(pEditor);   // 20261015 ZJH 是不是下拉
        if (!pCombo) { QStyledItemDelegate::setEditorData(pEditor, index); return; }   // 20261015 ZJH 别的列
        pCombo->setCurrentText(index.data().toString());   // 20261015 ZJH 选中此刻的类型
    }
    void setModelData(QWidget* pEditor, QAbstractItemModel* pModel, const QModelIndex& index) const override {  // 20261015 ZJH 编辑结束时把选中的类型写回格子
        auto* pCombo = qobject_cast<QComboBox*>(pEditor);   // 20261015 ZJH 是不是下拉
        if (!pCombo) { QStyledItemDelegate::setModelData(pEditor, pModel, index); return; }   // 20261015 ZJH 别的列
        pModel->setData(index, pCombo->currentText());   // 20261015 ZJH 写回格子文字 → itemChanged
    }
private:
    ExposePage* m_pPage;   // 20261015 ZJH 页面（读行的可选类型）
    bool m_bParam;         // 20261015 ZJH 哪张表
};

// 20261015 ZJH 构造：上沿按钮与说明行 + 两张同列的表；内容按空模型先灌一次
ExposePage::ExposePage(QWidget* pParent) : QWidget(pParent) {
    auto* pV = new QVBoxLayout(this);  // 20261015 ZJH 整页竖排：按钮条、说明、参数表、结果表
    pV->setContentsMargins(uniformMargins(uiTokens().nSpace2));  // 20261015 ZJH 四周留 6 像素（20261028 ZJH P3-i：取刻度令牌，原 setContentsMargins(6, 6, 6, 6)）
    pV->setSpacing(uiTokens().nSpace1);  // 20261015 ZJH 各块之间 4 像素（20261028 ZJH P3-i：取刻度令牌，原 setSpacing(4)）
    auto* pBar = new QHBoxLayout();  // 20261015 ZJH 按钮条（横排）
    m_pBtnAdd = new QToolButton(this);  // 20261015 ZJH 「添加 ▾」按钮
    m_pBtnAdd->setText(tr("添加"));  // 20261015 ZJH 按钮文字（下拉箭头由弹出方式画）
    m_pBtnAdd->setToolTip(tr("把本工位某个工具的参数 / 结果开放出去（也可以在工作区页签上右键）"));  // 20261015 ZJH 悬停说用途与另一条入口
    m_pAddMenu = new QMenu(m_pBtnAdd);  // 20261015 ZJH Q13c 评审 B-M3：「添加 ▾」——点了就弹菜单、按钮带下拉箭头
    m_pBtnAdd->setMenu(m_pAddMenu);  // 20261015 ZJH 挂上菜单
    m_pBtnAdd->setPopupMode(QToolButton::InstantPopup);  // 20261015 ZJH 一点就弹
    connect(m_pAddMenu, &QMenu::aboutToShow, this, &ExposePage::fillAddMenu);  // 20261015 ZJH 弹出前按此刻的候选重填
    m_pBtnRemove = new QToolButton(this);  // 20261015 ZJH 「删除」按钮
    m_pBtnRemove->setText(tr("删除"));  // 20261015 ZJH 按钮文字
    m_pBtnRemove->setToolTip(tr("取消开放选中的那一项（PLC 地址表里那个位号会空出来，别的项不挪）"));  // 20261015 ZJH 悬停说清位号不前移
    setButtonTone(m_pBtnRemove, ButtonTone::Danger);  // 20261028 ZJH P3-e（审核 V9）：取消开放（PLC 位号会空出来）不可轻点——红字（悬停红底白字）
    pBar->addWidget(m_pBtnAdd);  // 20261015 ZJH 添加在左
    pBar->addWidget(m_pBtnRemove);  // 20261015 ZJH 删除紧随其后
    pBar->addStretch(1);  // 20261015 ZJH 右边留弹性空白，按钮靠左
    pV->addLayout(pBar);  // 20261015 ZJH 按钮条放最上
    m_pHint = new QLabel(this);  // 20261015 ZJH 说明行
    m_pHint->setWordWrap(true);   // 20261015 ZJH 长句换行（不把左栏撑宽）
    pV->addWidget(m_pHint);  // 20261015 ZJH 说明行在按钮条下面
    connect(m_pBtnRemove, &QToolButton::clicked, this, &ExposePage::onRemove);  // 20261015 ZJH 点「删除」取消开放选中行
    // 20261015 ZJH 两张表：同一套列
    const QStringList lstHeaders{tr("类型"), tr("位号"), tr("名字"), tr("引用"), tr("值"), tr("说明")};
    for (const bool bParam : {true, false}) {  // 20261015 ZJH 先建参数表，再建结果表
        auto* pTitle = new QLabel(bParam ? tr("配方参数（外部写，配方给值）") : tr("配方结果（外部读，每轮算出）"), this);  // 20261015 ZJH 表头标题，顺带说清读写方向
        QFont f = pTitle->font();  // 20261015 ZJH 取标题当前字体
        f.setBold(true);  // 20261015 ZJH 加粗，与表内容区分
        pTitle->setFont(f);  // 20261015 ZJH 应用加粗字体
        pV->addWidget(pTitle);  // 20261015 ZJH 标题在表上方
        auto* pTable = new QTableWidget(0, ColCount, this);  // 20261015 ZJH 0 行、固定列数，行数灌表时再定
        pTable->setHorizontalHeaderLabels(lstHeaders);  // 20261015 ZJH 列标题
        pTable->verticalHeader()->setVisible(false);  // 20261015 ZJH 不要行号（位号列才是有意义的编号）
        pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261015 ZJH 点格即选整行（「删除」按行）
        pTable->setSelectionMode(QAbstractItemView::SingleSelection);  // 20261015 ZJH 一次只删一项
        pTable->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);   // 20261015 ZJH 双击 / F2 改格
        pTable->setItemDelegate(new ExposeTypeDelegate(this, bParam));  // 20261015 ZJH Q13c 评审 B-I2：类型格用下拉
        // 20261015 ZJH 列宽可拖、灌完量一次（不用按内容自动列宽：逐项灌时每格重摆整表，行多了卡死——见 QTableWidget 自动列宽的坑）
        pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
        pTable->horizontalHeader()->setStretchLastSection(true);  // 20261015 ZJH 最后一列（说明）吃掉剩余宽度
        pV->addWidget(pTable, 1);  // 20261015 ZJH 伸缩因子 1：两张表平分剩余高度
        (bParam ? m_pParams : m_pResults) = pTable;  // 20261015 ZJH 记到对应成员
        connect(pTable, &QTableWidget::itemChanged, this, [this, bParam](QTableWidgetItem* pItem) { onItemChanged(bParam, pItem); });  // 20261015 ZJH 格内容变了：交给编辑处理（带上是哪张表）
        // 20261015 ZJH 一次只选一张表里的一行（「删除」按选中的那一行）
        connect(pTable, &QTableWidget::itemSelectionChanged, this, [this, bParam] {
            QTableWidget* pOther = tableOf(!bParam);  // 20261015 ZJH 另一张表
            if (!tableOf(bParam)->selectedItems().isEmpty() && !pOther->selectedItems().isEmpty()) pOther->clearSelection();  // 20261015 ZJH 这张选了行、那张也选着：清掉那张的
        });
    }
    rebuild();   // 20261015 ZJH 空模型：说怎么开放
}

// 20261015 ZJH 露出来：发 shown（编辑器按此刻的方案重出一遍）
void ExposePage::showEvent(QShowEvent* pEvent) {
    QWidget::showEvent(pEvent);  // 20261015 ZJH 先走基类
    emit shown();                // 20261015 ZJH Q13c 评审 A-I2：别处（节点设置窗口等）改过的参数值跟上
}

// 20261015 ZJH 换内容：模型相同就不动
void ExposePage::setModel(const ExposePageModel& model) {
    if (model == m_model) return;   // 20261015 ZJH 模型没变：不重建（开着的编辑不被打断；构造时已按空模型灌过一次）
    m_model = model;  // 20261015 ZJH 记下新模型
    rebuild();  // 20261015 ZJH 整页重灌
}

// 20261015 ZJH 按模型重灌两张表、按钮状态与说明行
void ExposePage::rebuild() {
    ++m_nRebuilds;   // 20261015 ZJH 计数（用例看「记录流不重建」）
    fillTable(m_pParams, m_model.vecParams);  // 20261015 ZJH 灌参数表
    fillTable(m_pResults, m_model.vecResults);  // 20261015 ZJH 灌结果表
    m_pBtnAdd->setEnabled(!m_model.vecCands.isEmpty());   // 20261015 ZJH 没有候选：灰
    setHint(defaultHint(), false);  // 20261015 ZJH 说明行回到常态（数量与问题数）
}

// 20261015 ZJH 把一组行灌进一张表：可改的格按行定、有问题标红、别的工位发灰
void ExposePage::fillTable(QTableWidget* pTable, const QVector<ExposeRow>& vecRows) {
    const ThemeTokens& t = Theme::instance().tokens();   // 20261015 ZJH 主题色
    m_bFilling = true;                                    // 20261015 ZJH 灌表不算用户编辑
    const QSignalBlocker block(pTable);                   // 20261015 ZJH 灌表期间不发 itemChanged
    pTable->setRowCount(0);  // 20261015 ZJH 先清空（旧格子随之删掉）
    pTable->setRowCount(static_cast<int>(vecRows.size()));  // 20261015 ZJH 再按行数建
    for (int i = 0; i < vecRows.size(); ++i) {   // 20261015 ZJH 逐行
        const ExposeRow& r = vecRows[i];  // 20261015 ZJH 这一行的数据
        const QString strNote = r.strProblem.isEmpty() ? r.strNote : r.strProblem;   // 20261015 ZJH 说明：问题优先
        const QStringList lstCells{vision::exposeTypeName(r.eType), QString::number(r.nSlot), r.strName, r.strRefText, r.strValue, strNote};  // 20261015 ZJH 六列的文字，顺序同列枚举
        for (int c = 0; c < ColCount; ++c) {   // 20261015 ZJH 逐格
            auto* pItem = new QTableWidgetItem(lstCells[c]);  // 20261015 ZJH 一格（交给表持有）
            Qt::ItemFlags flags = Qt::ItemIsSelectable | Qt::ItemIsEnabled;   // 20261015 ZJH 缺省只读
            if (r.bEditable && (c == ColName || c == ColSlot)) flags |= Qt::ItemIsEditable;   // 20261015 ZJH 本工位的名字、位号可改
            if (r.bEditable && c == ColType && r.lstTypes.size() > 1) flags |= Qt::ItemIsEditable;   // 20261015 ZJH Q13c 评审 B-I2：能改成别的类型才给下拉
            pItem->setFlags(flags);  // 20261015 ZJH 应用可编辑性
            if (!r.strProblem.isEmpty() && (c == ColName || c == ColNote)) pItem->setForeground(t.colorNgText);   // 20261015 ZJH 有问题：名字与说明标红
            else if (!r.bEditable) pItem->setForeground(t.colorTextDim);                                         // 20261015 ZJH 别的工位：发灰
            if (c == ColNote) pItem->setToolTip(strNote);                                                         // 20261015 ZJH 说明长了悬停看全
            // 20261015 ZJH 只读的说去哪改；Q13c 评审 B-M9：说明列不盖掉（问题全文要看得全）
            else if (!r.bEditable) pItem->setToolTip(tr("在工位「%1」的编辑器里改").arg(r.strStation));
            pTable->setItem(i, c, pItem);  // 20261015 ZJH 放进表
        }
    }
    // 20261015 ZJH 灌完量一次列宽（只量这一次，不是按内容自动列宽的模式）；引用与说明两列可能很长：钳到 220，余下的靠拖与悬停
    pTable->resizeColumnsToContents();
    for (int c = 0; c < ColCount; ++c) {  // 20261015 ZJH 逐列看量出来的宽度
        if (pTable->columnWidth(c) > 220) pTable->setColumnWidth(c, 220);   // 20261015 ZJH 太宽的钳住（不把左栏撑宽）
    }
    m_bFilling = false;  // 20261015 ZJH 灌完，之后的改动算用户编辑
}

// 20261015 ZJH 产线记录到了：只就地改这个工位结果行的值与说明两列（不重建、不发信号）；按节点 + 引用认项
void ExposePage::updateValues(const QString& strStation, const QVector<vision::ExposedValue>& vecValues) {
    m_bFilling = true;                          // 20261015 ZJH 程序改格不算用户编辑
    const QSignalBlocker block(m_pResults);     // 20261015 ZJH 不发 itemChanged
    for (int i = 0; i < m_model.vecResults.size(); ++i) {   // 20261015 ZJH 逐个结果行
        ExposeRow& r = m_model.vecResults[i];  // 20261015 ZJH 这一行（改模型里的那份）
        if (r.strStation != strStation) continue;   // 20261015 ZJH 别的工位的记录不碰它
        const vision::ExposedValue* pV = findExposedValue(vecValues, r.strNode, r.strRef);   // 20261015 ZJH Q13c 评审 B-Q4：按节点 + 引用认（改名后这一轮照样对得上）
        r.strValue = pV ? exposedValueText(*pV) : QString();          // 20261015 ZJH 值（记录里没有它 = 空）
        r.strNote = exposedValueNote(pV ? pV->nFlags : quint8(0));    // 20261015 ZJH 说明（没有 = 本轮没算；与出模型同口径）
        if (QTableWidgetItem* p = m_pResults->item(i, ColValue)) p->setText(r.strValue);  // 20261015 ZJH 值列就地改
        if (r.strProblem.isEmpty()) {   // 20261015 ZJH 有问题的行说明列写的是问题：不换
            if (QTableWidgetItem* p = m_pResults->item(i, ColNote)) {  // 20261015 ZJH 说明格还在
                p->setText(r.strNote);  // 20261015 ZJH 换说明
                p->setToolTip(r.strNote);  // 20261015 ZJH 悬停同步
            }
        }
    }
    m_bFilling = false;  // 20261015 ZJH 改完，恢复
}

// 20261015 ZJH 某行的身份（越界 = 空身份，找不到任何行）
ExposePage::RowId ExposePage::idOf(bool bParam, int nRow) const {
    RowId id;   // 20261015 ZJH 结果
    id.bParam = bParam;  // 20261015 ZJH 哪张表（越界时也带上）
    const QVector<ExposeRow>& vec = rowsOf(bParam);  // 20261015 ZJH 这张表的行
    if (nRow < 0 || nRow >= vec.size()) return id;   // 20261015 ZJH 越界：空身份
    id.strStation = vec[nRow].strStation;  // 20261015 ZJH 工位
    id.strNode = vec[nRow].strNode;        // 20261015 ZJH 节点
    id.strRef = vec[nRow].strRef;          // 20261015 ZJH 引用
    id.nItem = vec[nRow].nItem;            // 20261015 ZJH 节点内序号
    return id;  // 20261015 ZJH 交回
}

// 20261015 ZJH 按身份找行（没有 = -1）
int ExposePage::rowById(const RowId& id) const {
    const QVector<ExposeRow>& vec = rowsOf(id.bParam);  // 20261015 ZJH 那张表的行
    for (int i = 0; i < vec.size(); ++i) {  // 20261015 ZJH 逐行比
        const ExposeRow& r = vec[i];  // 20261015 ZJH 这一行
        if (r.strStation == id.strStation && r.strNode == id.strNode && r.strRef == id.strRef && r.nItem == id.nItem) return i;   // 20261015 ZJH 同一项
    }
    return -1;   // 20261015 ZJH 没了（被删、被改得认不出）
}

// 20261015 ZJH 用户改完一格：先把身份与文字拷出来，排到下一拍再提交
void ExposePage::onItemChanged(bool bParam, QTableWidgetItem* pItem) {
    if (m_bFilling || !pItem) return;   // 20261015 ZJH 灌表 / 程序改的：不是用户编辑
    // 20261015 ZJH 先把要的拷出来：提交会重灌表，这个格子随之被删；Q13c 评审 A-Q2：拷身份不拷行号（中间表被重灌、重排也不落到别的行）
    const RowId id = idOf(bParam, pItem->row());
    const int nCol = pItem->column();  // 20261015 ZJH 哪一列
    const QString strText = pItem->text();  // 20261015 ZJH 改成了什么
    // 20261015 ZJH 排到下一拍：表正在发自己的 itemChanged，当场重灌会删掉手上的格子（同「控件在自己的信号里被删」那一类）
    QMetaObject::invokeMethod(this, [this, id, nCol, strText] { commitEdit(id, nCol, strText); }, Qt::QueuedConnection);
}

// 20261015 ZJH 提交一格：名字 / 位号 / 类型分别发信号；编辑器拒了就把格子按模型改回来
void ExposePage::commitEdit(const RowId& id, int nCol, const QString& strText) {
    const int nRow = rowById(id);   // 20261015 ZJH 按身份找回那一行
    if (nRow < 0) return;   // 20261015 ZJH 行没了：放弃（不落到别的行上）
    const ExposeRow r = rowsOf(id.bParam)[nRow];   // 20261015 ZJH 拷一份：发信号时编辑器会换模型
    if (!r.bEditable) return;   // 20261015 ZJH 只读
    if (nCol == ColName) {   // 20261015 ZJH 改名
        const QString strName = strText.trimmed();  // 20261015 ZJH 去首尾空白
        if (strName.isEmpty()) setHint(tr("名字不能为空"), true);  // 20261015 ZJH 空名：拒并说明
        else if (strName != r.strName) emit renameRequested(r.strNode, id.bParam, r.strRef, r.nItem, strName);  // 20261015 ZJH 真变了才发
    } else if (nCol == ColSlot) {   // 20261015 ZJH 改位号
        bool bOk = false;   // 20261015 ZJH 是不是整数
        const int nSlot = strText.trimmed().toInt(&bOk);  // 20261015 ZJH 解析
        if (!bOk || nSlot < 0 || nSlot > vision::kExposeMaxSlot) setHint(tr("位号要填 0–%1 的整数").arg(vision::kExposeMaxSlot), true);  // 20261015 ZJH 不合法：拒并说明
        else if (nSlot != r.nSlot) emit slotRequested(r.strNode, id.bParam, r.strRef, r.nItem, nSlot);  // 20261015 ZJH 真变了才发
    } else if (nCol == ColType) {   // 20261015 ZJH Q13c 评审 B-I2：改类型
        const QString strType = strText.trimmed().toUpper();  // 20261015 ZJH 类型名大写
        if (!r.lstTypes.contains(strType)) setHint(tr("「%1」只能是：%2").arg(r.strName, r.lstTypes.join(QStringLiteral(" / "))), true);  // 20261015 ZJH 不在可选里
        else if (strType != vision::exposeTypeName(r.eType)) emit typeRequested(r.strNode, id.bParam, r.strRef, r.nItem, strType);  // 20261015 ZJH 真变了才发
    }
    syncCellsFromModel();   // 20261015 ZJH 编辑器拒了（撞名、撞位号）或没改：格子按模型改回来（换了模型的话本来就是新的）
}

// 20261015 ZJH 名字、位号、类型格按模型改回来（不发信号）
void ExposePage::syncCellsFromModel() {
    m_bFilling = true;   // 20261015 ZJH 程序改格
    for (const bool bParam : {true, false}) {  // 20261015 ZJH 两张表都对一遍
        QTableWidget* pTable = tableOf(bParam);  // 20261015 ZJH 这张表
        const QSignalBlocker block(pTable);  // 20261015 ZJH 改格期间不发 itemChanged
        const QVector<ExposeRow>& vec = rowsOf(bParam);  // 20261015 ZJH 模型里的行
        for (int i = 0; i < vec.size() && i < pTable->rowCount(); ++i) {  // 20261015 ZJH 逐行，两边行数取小
            if (QTableWidgetItem* p = pTable->item(i, ColName)) { if (p->text() != vec[i].strName) p->setText(vec[i].strName); }  // 20261015 ZJH 名字格不一致就改回
            if (QTableWidgetItem* p = pTable->item(i, ColSlot)) { if (p->text() != QString::number(vec[i].nSlot)) p->setText(QString::number(vec[i].nSlot)); }  // 20261015 ZJH 位号格不一致就改回
            if (QTableWidgetItem* p = pTable->item(i, ColType)) { if (p->text() != vision::exposeTypeName(vec[i].eType)) p->setText(vision::exposeTypeName(vec[i].eType)); }  // 20261015 ZJH 类型格同理
        }
    }
    m_bFilling = false;  // 20261015 ZJH 改完，恢复
}

// 20261015 ZJH 「添加 ▾」的菜单：参数 ▸ 工具 ▸ 项 / 结果 ▸ 工具 ▸ 项（弹出前按此刻的候选重填）
void ExposePage::fillAddMenu() {
    m_pAddMenu->clear();  // 20261015 ZJH 上一次的清掉
    QMenu* pParam = m_pAddMenu->addMenu(tr("参数"));    // 20261015 ZJH 参数 ▸ 工具 ▸ 参数
    QMenu* pResult = m_pAddMenu->addMenu(tr("结果"));   // 20261015 ZJH 结果 ▸ 工具 ▸ 结果
    QMap<QString, QMenu*> mapP;   // 20261015 ZJH 工具 → 参数子菜单
    QMap<QString, QMenu*> mapR;   // 20261015 ZJH 工具 → 结果子菜单
    QStringList lstOrderP, lstOrderR;   // 20261015 ZJH 工具出现的顺序（候选按节点顺序）
    for (int i = 0; i < m_model.vecCands.size(); ++i) {  // 20261015 ZJH 逐个候选
        const ExposeCand& c = m_model.vecCands[i];  // 20261015 ZJH 这个候选
        const bool bParam = c.eKind == vision::ExposeKind::Param;  // 20261015 ZJH 参数还是结果
        QMap<QString, QMenu*>& map = bParam ? mapP : mapR;  // 20261015 ZJH 对应的子菜单表
        if (!map.contains(c.strNode)) {  // 20261015 ZJH 这个工具还没有子菜单：建一个
            map.insert(c.strNode, new QMenu(c.strNode, bParam ? pParam : pResult));  // 20261015 ZJH 子菜单以工具名为题
            (bParam ? lstOrderP : lstOrderR) << c.strNode;  // 20261015 ZJH 记下出现顺序
        }
        map.value(c.strNode)->addAction(c.strLabel, this, [this, i] { addCand(i); });  // 20261015 ZJH 点了就开放这一项（与用例口同一条路）
    }
    for (const QString& s : lstOrderP) pParam->addMenu(mapP.value(s));  // 20261015 ZJH 按节点顺序挂参数子菜单
    for (const QString& s : lstOrderR) pResult->addMenu(mapR.value(s));  // 20261015 ZJH 按节点顺序挂结果子菜单
    pParam->setEnabled(!pParam->isEmpty());  // 20261015 ZJH 没有可开放的参数：灰
    pResult->setEnabled(!pResult->isEmpty());  // 20261015 ZJH 没有可开放的结果：灰
}

// 20261015 ZJH 「删除」：取消开放选中的那一行（先看参数表再看结果表）
void ExposePage::onRemove() {
    for (const bool bParam : {true, false}) {   // 20261015 ZJH 哪张表选着行
        const QList<QTableWidgetItem*> lst = tableOf(bParam)->selectedItems();  // 20261015 ZJH 这张表选中的格
        if (lst.isEmpty()) continue;  // 20261015 ZJH 没选：看下一张
        removeRowAt(bParam, lst.first()->row());  // 20261015 ZJH 删选中的那一行
        return;  // 20261015 ZJH 一次只删一项
    }
    setHint(tr("先在表里选一行"), true);   // 20261015 ZJH 没选
}

// 20261015 ZJH 按名字找行
int ExposePage::rowOf(bool bParam, const QString& strName) const {
    const QVector<ExposeRow>& vec = rowsOf(bParam);  // 20261015 ZJH 这张表的行
    for (int i = 0; i < vec.size(); ++i) {  // 20261015 ZJH 逐行比名字
        if (vec[i].strName == strName) return i;   // 20261015 ZJH 找到
    }
    return -1;   // 20261015 ZJH 没有
}

// 20261015 ZJH 读某格的字
QString ExposePage::cellText(bool bParam, int nRow, int nCol) const {
    const QTableWidgetItem* p = tableOf(bParam)->item(nRow, nCol);   // 20261015 ZJH 越界返回空指针
    return p ? p->text() : QString();  // 20261015 ZJH 没有格子 = 空串
}

// 20261015 ZJH 读某格的悬停提示
QString ExposePage::cellTip(bool bParam, int nRow, int nCol) const {
    const QTableWidgetItem* p = tableOf(bParam)->item(nRow, nCol);   // 20261015 ZJH 越界返回空指针
    return p ? p->toolTip() : QString();  // 20261015 ZJH 没有格子 = 空串
}

// 20261015 ZJH 某格可不可改
bool ExposePage::cellEditable(bool bParam, int nRow, int nCol) const {
    const QTableWidgetItem* p = tableOf(bParam)->item(nRow, nCol);  // 20261015 ZJH 那一格
    return p && (p->flags() & Qt::ItemIsEditable);   // 20261015 ZJH 看格子的标志（与双击能不能开编辑同一个判据）
}

// 20261015 ZJH 用例口：改名
bool ExposePage::editName(bool bParam, int nRow, const QString& strName) {
    if (!cellEditable(bParam, nRow, ColName)) return false;   // 20261015 ZJH 只读 / 越界
    commitEdit(idOf(bParam, nRow), ColName, strName);         // 20261015 ZJH 同用户改完格子那一步
    return true;  // 20261015 ZJH 已提交（成没成看模型）
}

// 20261015 ZJH 用例口：改位号
bool ExposePage::editSlot(bool bParam, int nRow, const QString& strSlot) {
    if (!cellEditable(bParam, nRow, ColSlot)) return false;   // 20261015 ZJH 只读 / 越界
    commitEdit(idOf(bParam, nRow), ColSlot, strSlot);  // 20261015 ZJH 同用户改完格子那一步
    return true;  // 20261015 ZJH 已提交
}

// 20261015 ZJH 用例口：改类型（Q13c 评审 B-I2）
bool ExposePage::editType(bool bParam, int nRow, const QString& strType) {
    if (!cellEditable(bParam, nRow, ColType)) return false;   // 20261015 ZJH 只读 / 越界 / 只有一种类型
    commitEdit(idOf(bParam, nRow), ColType, strType);  // 20261015 ZJH 同下拉选完那一步
    return true;  // 20261015 ZJH 已提交
}

// 20261015 ZJH 用例口：像用户那样改格子文字（经 itemChanged、排到下一拍提交）
bool ExposePage::typeIntoCell(bool bParam, int nRow, int nCol, const QString& strText) {
    QTableWidgetItem* p = tableOf(bParam)->item(nRow, nCol);   // 20261015 ZJH 那一格
    if (!p || !(p->flags() & Qt::ItemIsEditable)) return false;   // 20261015 ZJH 不能改
    p->setText(strText);   // 20261015 ZJH 改字 → itemChanged → onItemChanged 排队提交（同用户结束编辑）
    return true;  // 20261015 ZJH 已排队
}

// 20261015 ZJH 删一行（取消开放）
bool ExposePage::removeRowAt(bool bParam, int nRow) {
    const QVector<ExposeRow>& vec = rowsOf(bParam);  // 20261015 ZJH 这张表的行
    if (nRow < 0 || nRow >= vec.size()) return false;   // 20261015 ZJH 越界
    if (!vec[nRow].bEditable) {   // 20261015 ZJH 别的工位的：说去哪删
        setHint(tr("「%1」在工位「%2」上：到那个工位的编辑器里删").arg(vec[nRow].strName, vec[nRow].strStation), true);  // 20261015 ZJH 红字点名工位
        return false;  // 20261015 ZJH 不发信号
    }
    const ExposeRow r = vec[nRow];   // 20261015 ZJH 拷一份：发信号时模型会换
    emit removeRequested(r.strNode, bParam, r.strRef, r.nItem);  // 20261015 ZJH 交给编辑器取消开放
    return true;  // 20261015 ZJH 已发
}

// 20261015 ZJH 添加第 nIndex 个候选（开放）
bool ExposePage::addCand(int nIndex) {
    if (nIndex < 0 || nIndex >= m_model.vecCands.size()) return false;   // 20261015 ZJH 越界
    const ExposeCand c = m_model.vecCands[nIndex];   // 20261015 ZJH 拷一份：发信号时模型会换
    emit addRequested(c.strNode, c.eKind == vision::ExposeKind::Param, c.strRef);  // 20261015 ZJH 交给编辑器开放
    return true;  // 20261015 ZJH 已发
}

// 20261015 ZJH 说明行此刻的文字
QString ExposePage::hintText() const { return m_pHint->text(); }

// 20261015 ZJH 设说明行：出错标红
void ExposePage::setHint(const QString& strText, bool bError) {
    m_pHint->setText(strText);  // 20261015 ZJH 换文字
    if (bError) bindThemedColor(m_pHint, &ThemeTokens::colorNgText);   // 20261028 ZJH P3-e：红字登记成跟主题（审核 V18）
    else clearThemedStyle(m_pHint);                                     // 20261028 ZJH 不是出错：清掉
}

// 20261015 ZJH 常态说明：没开放时教怎么开放；有开放时报数量、问题数与读不了的项
QString ExposePage::defaultHint() const {
    QString str;   // 20261015 ZJH 说明
    if (m_model.vecParams.isEmpty() && m_model.vecResults.isEmpty()) {   // 20261015 ZJH 一项都没开放
        str = tr("还没有开放的参数和结果：在工作区的页签上右键「设为配方参数 / 设为配方结果」，或点「添加」。PLC 按「类型 + 位号」对位");  // 20261015 ZJH 教两条入口
    } else {
        str = tr("参数 %1 项、结果 %2 项；PLC 按「类型 + 位号」对位，删一项别的不挪").arg(m_model.vecParams.size()).arg(m_model.vecResults.size());  // 20261015 ZJH 数量
        if (m_model.nProblems > 0) str += tr("；%1 项有问题（标红）").arg(m_model.nProblems);   // 20261015 ZJH 有问题：说几项
    }
    // 20261015 ZJH Q13c 评审 A-M1：读不了的项（新版本写的、手改坏的）不在表里，说一声（写回时原样保留，不会丢）
    if (m_model.nUnreadable > 0) str += tr("；另有 %1 项读不了（新版本写的或手改坏的），原样保留").arg(m_model.nUnreadable);
    return str;  // 20261015 ZJH 交回
}

}  // namespace quartz::ui
