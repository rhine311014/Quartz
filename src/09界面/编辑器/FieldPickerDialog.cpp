#include "FieldPickerDialog.h"

#include "NodeRefs.h"
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：底部补的那句说明收进 ⓘ（InfoTip）

#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>   // 20261028 ZJH P3-h：顶上一行（选什么 + ⓘ）
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMetaType>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
constexpr int kRoleValue = Qt::UserRole;   // 选中后写回的串：节点名或「节点.字段」
}   // namespace

// 20261031 ZJH 跨节点引用的选择窗：按引用格式选节点、勾节点名单或选字段，确定时把结果写进 pOut 并返回真
bool pickNodeRef(QWidget* pParent, const QString& strLabel, int nFormat, const QStringList& lstNodes,
                 const QVector<FieldCand>& vecFields, const std::function<QString(const QString&)>& fnValue,
                 const QString& strCurrent, QString* pOut, const QString& strFootHint) {
    using vision::NodeRefFormat;  // 20261031 ZJH 引用格式的枚举名直接用
    const auto fmt = static_cast<NodeRefFormat>(nFormat);  // 20261031 ZJH 整数格式值换回枚举
    const bool bPickNode = (fmt == NodeRefFormat::BareName || fmt == NodeRefFormat::NameList);  // 20261031 ZJH 只写节点名和节点名单这两种选的是节点
    const bool bMulti = (fmt == NodeRefFormat::NameList);  // 20261031 ZJH 节点名单可多选，靠勾选

    QDialog dlg(pParent);  // 20261031 ZJH 模态选择窗
    // 20261031 ZJH 标题写明在给哪个参数选
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选择：%1").arg(strLabel));
    dlg.resize(560, 460);  // 20261031 ZJH 缺省尺寸
    auto* pLay = new QVBoxLayout(&dlg);  // 20261031 ZJH 整窗竖排

    // 20260925 ZJH 一句话说清选的是什么——同一个窗四种用法，不说用户不知道该点节点还是点字段
    QString strHint;
    switch (fmt) {  // 20261031 ZJH 按格式写顶上那句提示
    // 20261031 ZJH 只写节点名：选一个上游节点
    case NodeRefFormat::BareName: strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选一个上游节点"); break;
    // 20260925 ZJH P3 复查 R7：把「空 = 全部」说出来——原先不说，空值时一个都不勾，看着像「谁都不参与」
    case NodeRefFormat::NameList: strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "勾选要参与的上游节点（可多选）。全勾且原来没指定 = 缺省「全部上游」，以后新连的也算"); break;
    // 20261031 ZJH 节点名点字段：选数值输出
    case NodeRefFormat::FieldRef: strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选一个上游节点的数值输出"); break;
    // 20261031 ZJH 其余是发送模板：选的引用接在模板末尾
    default:                      strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选一个上游节点的输出，插到模板末尾"); break;
    }
    auto* pHint = new QLabel(strHint, &dlg);  // 20261031 ZJH 顶上那句提示
    pHint->setTextFormat(Qt::PlainText);      // 20261031 ZJH 纯文本，不解释富文本
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：顶上一行 = 这一句「选什么」+ ⓘ；调用方补的说明（判定只收单值时上游的多值字段怎么用）收进 ⓘ
    //（原来是底部一段常驻折行字，原字原样；没给说明 = ⓘ 自己藏起，同原来不摆）
    auto* pHintRow = new QHBoxLayout();                      // 20261028 ZJH 一行
    pHintRow->addWidget(pHint);                              // 20261028 ZJH 选什么
    pHintRow->addWidget(new InfoTip(strFootHint, &dlg), 0, Qt::AlignVCenter);     // 20261028 ZJH 补的说明
    pHintRow->addStretch(1);                                 // 20261028 ZJH 余宽放右边
    pLay->addLayout(pHintRow);   // 20261028 ZJH 提示一行摆在框里

    auto* pSearch = new QLineEdit(&dlg);                     // 20261031 ZJH 搜索框
    // 20261031 ZJH 搜索框的灰字提示
    pSearch->setPlaceholderText(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "搜节点名 / 字段名"));
    pSearch->setClearButtonEnabled(true);                    // 20261031 ZJH 带一键清空按钮
    pLay->addWidget(pSearch);  // 20261031 ZJH 搜索框在提示下面

    auto* pTree = new QTreeWidget(&dlg);                     // 20261031 ZJH 候选树
    const bool bShowValue = static_cast<bool>(fnValue);      // 20261031 ZJH 有试跑值函数才多一列试跑值
    if (bPickNode) {  // 20261031 ZJH 选节点时只要一列
        pTree->setColumnCount(1);  // 20261031 ZJH 一列：节点
        // 20261031 ZJH 表头写节点
        pTree->setHeaderLabels({QCoreApplication::translate("quartz::ui::FieldPickerDialog", "节点")});
    } else {                       // 20261031 ZJH 选字段时两到三列
        pTree->setColumnCount(bShowValue ? 3 : 2);  // 20261031 ZJH 有试跑值时三列，否则两列
        // 20261031 ZJH 表头：输出、类型
        QStringList lstHead{QCoreApplication::translate("quartz::ui::FieldPickerDialog", "输出"), QCoreApplication::translate("quartz::ui::FieldPickerDialog", "类型")};
        // 20261031 ZJH 有试跑值时再加一列
        if (bShowValue) lstHead << QCoreApplication::translate("quartz::ui::FieldPickerDialog", "试跑值");
        pTree->setHeaderLabels(lstHead);            // 20261031 ZJH 套上表头
    }
    pTree->setRootIsDecorated(!bPickNode);          // 20261031 ZJH 选字段时显示分组的展开符号
    pTree->setSelectionMode(QAbstractItemView::SingleSelection);  // 20261031 ZJH 单选
    pLay->addWidget(pTree, 1);                      // 20261031 ZJH 候选树占满剩余高度

    // 20260925 ZJH 空的时候说清楚为什么空、该怎么办——一个空列表最容易被当成"坏了"
    auto* pEmpty = new QLabel(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "上游没有可选的节点：先把这个节点连到要读的节点后面，再来选"), &dlg);
    pEmpty->setWordWrap(true);  // 20261031 ZJH 说明长，允许折行
    pEmpty->setVisible(bPickNode ? lstNodes.isEmpty() : vecFields.isEmpty());  // 20261031 ZJH 按选的是节点还是字段判断候选空不空，空才露出说明
    pLay->addWidget(pEmpty);    // 20261031 ZJH 说明放在候选树下面

    // ---- 填树 ----
    // 20260925 ZJH P3 复查 R7：名单的初始勾选按 nameListInitialChecks（空值 = 全部上游 = 全勾）
    const QStringList lstCurTrim = bMulti ? nameListInitialChecks(strCurrent, lstNodes) : QStringList();
    if (bPickNode) {  // 20261031 ZJH 选节点：每个上游节点一行
        for (const QString& strNode : lstNodes) {  // 20261031 ZJH 逐个上游节点
            auto* pItem = new QTreeWidgetItem(pTree, {strNode});  // 20261031 ZJH 一行，显示节点名
            pItem->setData(0, kRoleValue, strNode);               // 20261031 ZJH 选中后写回的就是节点名
            if (bMulti) {  // 20261031 ZJH 节点名单：每行带勾选框
                pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);  // 20261031 ZJH 让这一行可勾选
                pItem->setCheckState(0, lstCurTrim.contains(strNode) ? Qt::Checked : Qt::Unchecked);  // 20261031 ZJH 原来勾着的就勾上
            } else if (strNode == strCurrent.trimmed()) {                   // 20261031 ZJH 单选时原值就是这个节点，选中它
                pTree->setCurrentItem(pItem);  // 20261031 ZJH 选中原来那个节点
            }
        }
    } else {  // 20261031 ZJH 选字段：按节点分组列出各输出字段
        QTreeWidgetItem* pGroup = nullptr;  // 20261031 ZJH 当前分组行
        for (const FieldCand& c : vecFields) {  // 20261031 ZJH 逐个候选字段
            if (!pGroup || pGroup->text(0) != c.strNode) {                   // 20261031 ZJH 换了节点就另起一个分组行
                pGroup = new QTreeWidgetItem(pTree, {c.strNode});            // 20261031 ZJH 分组行，显示节点名
                pGroup->setFlags(pGroup->flags() & ~Qt::ItemIsSelectable);   // 节点行只是分组，不能选
            }
            const QString strRef = c.strNode + QLatin1Char('.') + c.strField;  // 20261031 ZJH 写回的引用：节点名点字段名
            // 20261031 ZJH 有中文显示名时写显示名加括号里的字段名
            QString strName = c.strDisplay.isEmpty() ? c.strField : QCoreApplication::translate("quartz::ui::FieldPickerDialog", "%1（%2）").arg(c.strDisplay, c.strField);
            if (!c.strUnit.isEmpty()) strName += QStringLiteral(" [%1]").arg(c.strUnit);  // 20261031 ZJH 有单位时补上
            abi::FieldDesc fdType;   // 20260928 ZJH ⑤a：类型按声明写（多值·小数 / 检查项 …），与结果页同一个函数
            fdType.strName = c.strField;  // 20261031 ZJH 字段名
            fdType.nType = c.nType;       // 20261031 ZJH 字段类型
            fdType.nElemType = c.nElemType;  // 20261031 ZJH 列表字段的元素类型
            QStringList lstCols{strName, fieldTypeText(fdType)};  // 20261031 ZJH 第一列名字，第二列类型
            if (bShowValue) lstCols << fnValue(strRef);           // 20261031 ZJH 有试跑值时补第三列
            auto* pItem = new QTreeWidgetItem(pGroup, lstCols);   // 20261031 ZJH 字段行挂在分组行下面
            pItem->setData(0, kRoleValue, strRef);                // 20261031 ZJH 选中后写回的引用
            pItem->setToolTip(0, strRef);   // 写进参数的就是这个
            // 20261031 ZJH 原值就是这个引用时选中它
            if (fmt == NodeRefFormat::FieldRef && strRef == strCurrent.trimmed()) pTree->setCurrentItem(pItem);
        }
        pTree->expandAll();                 // 20261031 ZJH 全部展开，字段一眼看全
    }
    pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);  // 20261031 ZJH 第一列吃掉剩余宽度

    // ---- 搜索：节点名命中就整组显示，否则按字段筛 ----
    QObject::connect(pSearch, &QLineEdit::textChanged, &dlg, [pTree, bPickNode](const QString& strText) {
        const QString strQ = strText.trimmed();  // 20261031 ZJH 去掉首尾空白的搜索词
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐个顶层行
            QTreeWidgetItem* pTop = pTree->topLevelItem(i);     // 20261031 ZJH 第 i 个顶层行
            // 20261031 ZJH 搜索词空或顶层行名字命中
            const bool bTopHit = strQ.isEmpty() || pTop->text(0).contains(strQ, Qt::CaseInsensitive);
            if (bPickNode) { pTop->setHidden(!bTopHit); continue; }  // 20261031 ZJH 选节点时只看顶层行，命中就显示
            bool bAny = false;  // 20261031 ZJH 这一组有没有命中的字段
            for (int j = 0; j < pTop->childCount(); ++j) {           // 20261031 ZJH 逐个字段行
                QTreeWidgetItem* pChild = pTop->child(j);            // 20261031 ZJH 第 j 个字段行
                // 20261031 ZJH 组名命中、显示名命中或引用串命中都算
                const bool bHit = bTopHit || pChild->text(0).contains(strQ, Qt::CaseInsensitive)
                                  || pChild->data(0, kRoleValue).toString().contains(strQ, Qt::CaseInsensitive);
                pChild->setHidden(!bHit);  // 20261031 ZJH 没命中的字段行藏起
                bAny = bAny || bHit;       // 20261031 ZJH 记下这一组有命中
            }
            pTop->setHidden(!bAny);        // 20261031 ZJH 整组都没命中就藏起分组行
        }
    });

    // 20260928 ZJH ⑤a P4：底部补一句（判定只收单值时：上游另有多值字段、该怎么用它们）
    // 20261028 ZJH P3-h：这一句挪到顶上那行末尾的 ⓘ
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    // 20261031 ZJH 确定按钮的字
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "确定"));
    // 20261031 ZJH 取消按钮的字
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "取消"));
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);  // 20261031 ZJH 点确定关窗并返回接受
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);  // 20261031 ZJH 点取消关窗并返回拒绝
    pLay->addWidget(pButtons);  // 20261031 ZJH 按钮放在最下面
    // 单选时双击 = 确定（字段行 / 节点行）；多选靠勾，双击不关窗
    if (!bMulti) {
        // 20261031 ZJH 双击一行：是可选的字段行或节点行就当确定
        QObject::connect(pTree, &QTreeWidget::itemDoubleClicked, &dlg, [&dlg](QTreeWidgetItem* pItem, int) {
            // 20261031 ZJH 有写回值且可选才当确定
            if (pItem && pItem->data(0, kRoleValue).isValid() && (pItem->flags() & Qt::ItemIsSelectable)) dlg.accept();
        });
    }

    if (dlg.exec() != QDialog::Accepted) return false;  // 20261031 ZJH 没按确定就当取消，不写回
    if (bMulti) {  // 20261031 ZJH 节点名单：收勾上的节点再按规则写回
        // 20260925 ZJH 收勾上的，写回规则见 nameListResult（原值为空且仍全勾 → 仍写空；不在候选中的名字原样保留）
        QStringList lstChecked;
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {  // 20261031 ZJH 逐个顶层行
            QTreeWidgetItem* pItem = pTree->topLevelItem(i);    // 20261031 ZJH 第 i 个节点行
            // 20261031 ZJH 勾着的收下节点名
            if (pItem->checkState(0) == Qt::Checked) lstChecked << pItem->data(0, kRoleValue).toString();
        }
        *pOut = nameListResult(lstChecked, strCurrent, lstNodes);  // 20261031 ZJH 按名单规则算出写回的串
        return true;  // 20261031 ZJH 已选好
    }
    QTreeWidgetItem* pSel = pTree->currentItem();                  // 20261031 ZJH 当前选中的行
    if (!pSel || !pSel->data(0, kRoleValue).isValid() || !(pSel->flags() & Qt::ItemIsSelectable)) return false;   // 没选：当取消
    const QString strPicked = pSel->data(0, kRoleValue).toString();  // 20261031 ZJH 选中的节点名或引用串
    // 20261031 ZJH 发送模板时把引用用花括号包好接在原模板末尾，其余直接写回
    *pOut = (fmt == NodeRefFormat::Template) ? strCurrent + QLatin1Char('{') + strPicked + QLatin1Char('}') : strPicked;
    return true;  // 20261031 ZJH 已选好
}

}
