// 20260925 ZJH B7：配方对比（见 RecipeDiffPanel.h 头注）；20261027 ZJH P2-h1：对话框改成页里的一块
#include "RecipeDiffPanel.h"
#include "Theme.h"   // 整节点那几行用警示字色
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：比较口径收进 ⓘ（InfoTip）
#include <QRegularExpression>   // 20261028 ZJH P3-h：口径原文的 **粗体** 换成提示认得的 <b>

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
constexpr int kColPick = 0;   // 20260926 ZJH B7 后半：勾选列（没注入 PushFn 时隐藏）
constexpr int kRoleRowIndex = Qt::UserRole;   // 表行 → m_diff.rows 下标
// 20260925 ZJH 档位的中文（与属性表页签的叫法一致）。20261027 ZJH 译文上下文沿用老对话框的（译文表里已有）
QString tierText(int nRank) {
    switch (nRank) {  // 20261031 ZJH 按排序档位取叫法
    case -1: return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "节点");  // 20261031 ZJH -1：整节点一行
    case 0:  return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "判定");  // 20261031 ZJH 0：判定档
    case 1:  return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "现场");  // 20261031 ZJH 1：现场档
    case 2:  return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "专家");  // 20261031 ZJH 2：专家档
    default: return QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "隐藏");  // 20261031 ZJH 其余：隐藏档
    }
}
}

// 20261031 ZJH 构造：表头一行、「显示相同」勾选框、对比表、表下提示与推送按钮
RecipeDiffPanel::RecipeDiffPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("recipeDiffPanel"));  // 20261031 ZJH 对象名：给这一块一个固定名字，可按名查找
    auto* pRoot = new QVBoxLayout(this);               // 20261031 ZJH 整块竖排
    pRoot->setContentsMargins(0, 0, 0, 0);             // 20261031 ZJH 四周不留边：嵌在配方管理页右栏里
    m_pHead = new QLabel(this);              // 20261031 ZJH 表头字：比的是哪两份、差几项
    m_pHead->setTextFormat(Qt::PlainText);   // 配方名、流程名来自文件，不当富文本解释
    m_pHead->setWordWrap(true);              // 20261031 ZJH 长句折行
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：表头一行 = 表头字 + 右端 ⓘ（比较口径收进 ⓘ，原来是表下面一段常驻小字）
    auto* pHeadRow = new QHBoxLayout;      // 20261028 ZJH 表头一行
    pHeadRow->addWidget(m_pHead, 1);       // 20261028 ZJH 表头字吃满（动态：比的是哪两份、差几项）
    // 20261028 ZJH 口径原文（原字原样，译文照用）；原来按 Markdown 显示「**内容**」——提示不认 Markdown，把粗体换成 <b>
    QString strFoot = QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "模板、参考图、掩模这类文件按**内容**比：另存为改了路径前缀不算差异，同名文件被重训过才算。"
                                                  "没设定过的节点按缺省跑，只标一行、不逐项比。显示档与按钮不参与比较。");
    strFoot.replace(QRegularExpression(QStringLiteral("\\*\\*(.+?)\\*\\*")), QStringLiteral("<b>\\1</b>"));   // 20261028 ZJH **X** → <b>X</b>（提示按富文本显示）
    auto* pTip = new InfoTip(strFoot, this);   // 20261028 ZJH ⓘ
    pHeadRow->addWidget(pTip, 0, Qt::AlignTop);   // 20261028 ZJH 贴表头第一行
    pRoot->addLayout(pHeadRow);   // 20261028 ZJH 表头一行摆在表格上面

    // 20261031 ZJH 勾上连相同项一起列，缺省只看不同
    m_pChkSame = new QCheckBox(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "显示相同的参数"), this);
    connect(m_pChkSame, &QCheckBox::toggled, this, [this](bool) { refill(); });  // 20261031 ZJH 切换时按新口径重铺表格
    pRoot->addWidget(m_pChkSame);  // 20261031 ZJH 勾选框挂在表头下面

    m_pTable = new QTableWidget(this);  // 20261031 ZJH 对比表
    m_pTable->setObjectName(QStringLiteral("recipeDiffTable"));  // 20261031 ZJH 对象名：给对比表一个固定名字，可按名查找
    m_pTable->setColumnCount(7);        // 20261031 ZJH 七列：勾选、工位、节点、参数、档、A、B
    // 20261031 ZJH 七列的表头文字
    m_pTable->setHorizontalHeaderLabels({QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "写"), QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "工位"),
                                         QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "节点"), QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "参数"),
                                         QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "档"), QStringLiteral("A"), QStringLiteral("B")});
    m_pTable->setColumnHidden(kColPick, true);   // 20260926 ZJH B7 后半：setPushFn 之后才露出
    m_pTable->setEditTriggers(QAbstractItemView::NoEditTriggers);   // 只读（Ruling B7）
    m_pTable->setSelectionBehavior(QAbstractItemView::SelectRows);  // 20261031 ZJH 点一格选中整行
    m_pTable->verticalHeader()->setVisible(false);                  // 20261031 ZJH 不要行号
    // 20260925 ZJH 列宽用 Interactive、填完量一次：ResizeToContents 配逐项 setItem 是 O(n²)（记忆 qt-tablewidget-resize-to-contents-hang）
    m_pTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_pTable->horizontalHeader()->setStretchLastSection(true);      // 20261031 ZJH 最后一列拉满剩余宽度
    pRoot->addWidget(m_pTable, 1);  // 20261031 ZJH 表格拉伸，吃掉剩余高度
    // 20260926 ZJH 点勾写回 m_vecPick。重铺时 setItem 也会发 itemChanged，那时写回的正是刚从 m_vecPick 读出的值，无害
    connect(m_pTable, &QTableWidget::itemChanged, this, [this](QTableWidgetItem* pItem) {
        if (!pItem || pItem->column() != kColPick || !(pItem->flags() & Qt::ItemIsUserCheckable)) return;   // 只管勾选列里能勾的格
        bool bOk = false;  // 20261031 ZJH 下标是否解析成功
        const int i = pItem->data(kRoleRowIndex).toInt(&bOk);  // 20261031 ZJH 这一格对应 m_diff.rows 的下标
        if (bOk && i >= 0 && i < m_vecPick.size()) m_vecPick[i] = pItem->checkState();                      // 20261031 ZJH 下标有效才写回勾选状态
    });

    // ---- 表尾：比较口径说清楚，免得用户以为模板文件没比、或路径不同就是差异 ----
    // 20261028 ZJH P3-h：这段口径挪到表头右端的 ⓘ（见构造函数开头的表头一行）

    auto* pRow = new QHBoxLayout();
    m_pNote = new QLabel(this);  // 20261031 ZJH 表下一行提示
    m_pNote->setObjectName(QStringLiteral("recipeDiffNote"));  // 20261031 ZJH 对象名：用例按它读提示
    m_pNote->setTextFormat(Qt::PlainText);                     // 20261031 ZJH 纯文本显示
    m_pNote->setWordWrap(true);  // 20261031 ZJH 长句折行
    pRow->addWidget(m_pNote, 1);  // 20261031 ZJH 提示占满底行左侧
    // 20260926 ZJH B7 后半：「写入其它配方…」——setPushFn 之后才露出
    m_pBtnPush = new QPushButton(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "把勾选的 A 值写入其它配方…"), this);
    m_pBtnPush->setObjectName(QStringLiteral("recipeDiffPush"));  // 20261031 ZJH 对象名：给这颗按钮一个固定名字，可按名查找
    // 20261031 ZJH 悬停说明推送的范围与效果
    m_pBtnPush->setToolTip(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "把表里勾上的行、按 A（正在跑那份）的现值，写进同一流程的其它配方文件。"
                                          "不动正在跑的这份；目标配方下次换型时生效；写之前先备份"));
    m_pBtnPush->hide();  // 20261031 ZJH 没注入推送回调前先藏起来
    pRow->addWidget(m_pBtnPush);  // 20261031 ZJH 按钮放底行右端
    pRoot->addLayout(pRow);       // 20261031 ZJH 底行挂进整块
    // 20261031 ZJH 点推送：收集勾选行交给宿主
    connect(m_pBtnPush, &QPushButton::clicked, this, [this] {
        if (!m_fnPush) return;      // 20261031 ZJH 没注入回调：什么都不做
        const QVector<PushItem> vecItems = pickedItems();  // 20261031 ZJH 收集表里此刻勾上的行
        if (vecItems.isEmpty()) {   // 20261027 ZJH P2-h1：原来弹信息框（第 3 级），改写在表下
            setNote(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "表里一行都没勾。勾上要推的参数（第一列）再点"));  // 20261031 ZJH 一行都没勾：在表下说一句
            return;                 // 20261031 ZJH 不交给宿主
        }
        setNote(QString());         // 20261031 ZJH 有勾选：清掉旧提示
        m_fnPush(vecItems);         // 20261031 ZJH 交给宿主去选目标配方并写盘
    });
}

// 20261031 ZJH 换一份对比结果：写表头、按结果重算缺省勾选、从只看不同开始重铺
void RecipeDiffPanel::setDiff(const RecipeDiffResult& diff, const QString& strTitleA, const QString& strTitleB) {
    m_diff = diff;  // 20261031 ZJH 记下对比结果，之后只读它
    QStringList lstHead;  // 20261031 ZJH 表头的几行
    lstHead << QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "A：%1").arg(strTitleA) << QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "B：%1").arg(strTitleB);  // 20261031 ZJH 第一、二行：A、B 各是哪一份
    if (diff.strFlowA != diff.strFlowB) {  // 20261031 ZJH 两边挂的流程不同
        // 流程不同时先说一句：下面会有「节点只在一边」这类行，那是拓扑不同，不是谁改了参数
        lstHead << QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "两份挂的流程不同（A：%1 / B：%2），只按同名节点逐键比较")
                       .arg(diff.strFlowA.isEmpty() ? QStringLiteral("—") : diff.strFlowA,
                            diff.strFlowB.isEmpty() ? QStringLiteral("—") : diff.strFlowB);
    }
    // 20261031 ZJH 最后一行：完全相同，或差几项、其中判定档几项
    lstHead << (diff.nDiff == 0 ? QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "两份的参数完全相同")
                                : QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "相差 %1 项（其中判定参数 %2 项）").arg(diff.nDiff).arg(diff.nDiffJudge));
    m_pHead->setText(lstHead.join(QLatin1Char('\n')));  // 20261031 ZJH 表头按行拼好显示
    // 20260926 ZJH P3 复查 R14：勾选的初值只在换一份结果时算（能推 + 缺省该勾 + 两边不同），之后以用户点的为准
    m_vecPick.clear();
    m_vecPick.reserve(m_diff.rows.size());              // 20261031 ZJH 预留与结果行数相同的空间
    // 20261031 ZJH 逐行算缺省勾选：能推、缺省该勾、且两边不同
    for (const RecipeDiffRow& row : m_diff.rows)
        m_vecPick.push_back(row.bPushable && row.bPushDefault && row.kind == RecipeDiffKind::Changed ? Qt::Checked : Qt::Unchecked);
    setNote(QString());  // 20261031 ZJH 换结果时清掉旧提示
    {
        const QSignalBlocker block(m_pChkSame);   // 20261027 ZJH 评审次要项：每次换一份都从「只看不同」开始（同老对话框）
        m_pChkSame->setChecked(false);            // 20261031 ZJH 回到只看不同
    }
    refill();  // 20261031 ZJH 按新结果重铺表格
}

// 20261031 ZJH 注入推送回调：有回调才露出勾选列与推送按钮
void RecipeDiffPanel::setPushFn(PushFn fn) {
    m_fnPush = std::move(fn);  // 20261031 ZJH 记下回调
    const bool bOn = static_cast<bool>(m_fnPush);  // 20261031 ZJH 有回调 = 开启推送
    m_pTable->setColumnHidden(kColPick, !bOn);     // 20261031 ZJH 勾选列跟着开关显隐
    m_pBtnPush->setVisible(bOn);                   // 20261031 ZJH 推送按钮跟着开关显隐
    if (bOn) refill();   // 露出勾选列后重量一次列宽
}

// 20261031 ZJH 写表下那一行提示，空串就藏起
void RecipeDiffPanel::setNote(const QString& strNote) {
    m_pNote->setText(strNote);  // 20261031 ZJH 先换文字
    m_pNote->setVisible(!strNote.isEmpty());  // 20261031 ZJH 空串藏起，非空显示
}

// 20261031 ZJH 收集表里此刻勾上、且能推的行，换成推送项
QVector<PushItem> RecipeDiffPanel::pickedItems() const {
    // 20260926 ZJH P3 复查 R14：只收**此刻列在表里**的勾（关着「显示相同的参数」时勾过的相同行不推）
    QVector<PushItem> vec;
    for (int r = 0; r < m_pTable->rowCount(); ++r) {  // 20261031 ZJH 逐个表行
        const QTableWidgetItem* pPick = m_pTable->item(r, kColPick);  // 20261031 ZJH 这一行的勾选格
        if (!pPick || pPick->checkState() != Qt::Checked) continue;   // 20261031 ZJH 没有勾选格或没勾：跳过
        const int i = pPick->data(kRoleRowIndex).toInt();             // 20261031 ZJH 勾选格里记着的结果行下标
        if (i < 0 || i >= m_diff.rows.size()) continue;               // 20261031 ZJH 下标越界：跳过
        const RecipeDiffRow& row = m_diff.rows.at(i);                 // 20261031 ZJH 对应的对比行
        if (!row.bPushable || row.strKey.isEmpty()) continue;         // 20261031 ZJH 不能推或是整节点行：跳过
        PushItem item;  // 20261031 ZJH 一项推送
        item.strStation = row.strStation;  // 20261031 ZJH 工位
        item.strNode = row.strNode;        // 20261031 ZJH 节点
        item.strType = row.strType;        // 20261031 ZJH 算子类型，规划时按它查规格
        item.strKey = row.strKey;          // 20261031 ZJH 参数键
        item.strLabel = row.strLabel;      // 20261031 ZJH 参数中文名
        item.varValue = row.varA;          // 20261031 ZJH 推的值取 A，即正在跑那份的现值
        vec.push_back(item);               // 20261031 ZJH 收进结果
    }
    return vec;  // 20261031 ZJH 交回勾上的推送项
}

// 20261031 ZJH 按当前结果与「显示相同」口径重铺整张表
void RecipeDiffPanel::refill() {
    const bool bShowSame = m_pChkSame->isChecked();  // 20261031 ZJH 是否连相同项一起列
    const QColor colorWarn = Theme::instance().tokens().colorWarnText;  // 20261031 ZJH 整节点行用的警示字色，取自主题令牌
    m_pTable->setUpdatesEnabled(false);   // 逐格填期间不重画
    m_pTable->setRowCount(0);             // 20261031 ZJH 清空旧行
    // 20261031 ZJH 逐个对比行
    for (int i = 0; i < m_diff.rows.size(); ++i) {
        const RecipeDiffRow& row = m_diff.rows.at(i);                   // 20261031 ZJH 这一条对比行
        if (row.kind == RecipeDiffKind::Same && !bShowSame) continue;   // 缺省只看不同
        const int nRow = m_pTable->rowCount();  // 20261031 ZJH 新行的行号
        m_pTable->insertRow(nRow);              // 20261031 ZJH 在表尾加一行
        // 20260926 ZJH B7 后半：第一列勾选。能推的行给勾（缺省按 bPushDefault，且只有不同的行才缺省勾）；不能推的行说明为什么
        auto* pPick = new QTableWidgetItem();
        pPick->setData(kRoleRowIndex, i);       // 20261031 ZJH 记下它对应的结果行下标
        // 20261031 ZJH 能推的行：可勾、不可编辑
        if (row.bPushable) {
            pPick->setFlags((pPick->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsEditable);  // 20261031 ZJH 加上可勾、去掉可编辑
            pPick->setCheckState(m_vecPick.value(i, Qt::Unchecked));   // 20260926 ZJH R14：按用户上次点的，不重算缺省
            if (!row.bPushDefault) pPick->setToolTip(QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "判定档或从机工位：缺省不勾，要推就勾上"));  // 20261031 ZJH 缺省不勾的行悬停说明原因
        } else {  // 20261031 ZJH 不能推的行：去掉勾选并说明原因
            pPick->setFlags(pPick->flags() & ~(Qt::ItemIsUserCheckable | Qt::ItemIsEditable));  // 20261031 ZJH 去掉可勾与可编辑
            pPick->setText(QStringLiteral("—"));  // 20261031 ZJH 勾选格显示一道横线
            // 20261031 ZJH 整节点行与不可推类型各说各的原因
            pPick->setToolTip(row.strKey.isEmpty() ? QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "整节点的差异，没有可推的值")
                                                   : QCoreApplication::translate("quartz::ui::RecipeDiffDialog", "文件 / 区域 / 模板类参数不推：模板用模板包搬，区域随尺寸各配各的"));
        }
        m_pTable->setItem(nRow, kColPick, pPick);  // 20261031 ZJH 勾选格放进第 0 列
        const QStringList lstCells{row.strStation, row.strNode, row.strLabel, tierText(row.nTierRank), row.strA, row.strB};  // 20261031 ZJH 其余六列的文字
        // 20261031 ZJH 逐列填格，列号整体右移一位让出勾选列
        for (int c = 0; c < lstCells.size(); ++c) {
            auto* pItem = new QTableWidgetItem(lstCells.at(c));                   // 20261031 ZJH 这一格
            if (c == 2 && !row.strKey.isEmpty()) pItem->setToolTip(row.strKey);   // 参数中文名下面挂英文键，查配置文件时对得上
            if (row.nTierRank < 0) pItem->setForeground(colorWarn);                // 整节点的差异（拓扑 / 未设定）用警示色
            if (row.kind == RecipeDiffKind::Same) pItem->setForeground(Theme::instance().tokens().colorTextDim);   // 相同项调暗
            m_pTable->setItem(nRow, c + 1, pItem);  // 20261031 ZJH 放进表里
        }
    }
    m_pTable->resizeColumnsToContents();   // 填完量一次
    // 20260925 ZJH 单列封顶：一条很长的值（多模板清单、长路径）不能把表撑成几屏宽
    for (int c = 0; c < m_pTable->columnCount(); ++c) {
        if (m_pTable->columnWidth(c) > 360) m_pTable->setColumnWidth(c, 360);  // 20261031 ZJH 超过 360 就压回 360
    }
    m_pTable->setUpdatesEnabled(true);  // 20261031 ZJH 填完恢复重画
}

}
