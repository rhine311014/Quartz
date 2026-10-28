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

bool pickNodeRef(QWidget* pParent, const QString& strLabel, int nFormat, const QStringList& lstNodes,
                 const QVector<FieldCand>& vecFields, const std::function<QString(const QString&)>& fnValue,
                 const QString& strCurrent, QString* pOut, const QString& strFootHint) {
    using vision::NodeRefFormat;
    const auto fmt = static_cast<NodeRefFormat>(nFormat);
    const bool bPickNode = (fmt == NodeRefFormat::BareName || fmt == NodeRefFormat::NameList);
    const bool bMulti = (fmt == NodeRefFormat::NameList);

    QDialog dlg(pParent);
    dlg.setWindowTitle(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选择：%1").arg(strLabel));
    dlg.resize(560, 460);
    auto* pLay = new QVBoxLayout(&dlg);

    // 20260925 ZJH 一句话说清选的是什么——同一个窗四种用法，不说用户不知道该点节点还是点字段
    QString strHint;
    switch (fmt) {
    case NodeRefFormat::BareName: strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选一个上游节点"); break;
    // 20260925 ZJH P3 复查 R7：把「空 = 全部」说出来——原先不说，空值时一个都不勾，看着像「谁都不参与」
    case NodeRefFormat::NameList: strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "勾选要参与的上游节点（可多选）。全勾且原来没指定 = 缺省「全部上游」，以后新连的也算"); break;
    case NodeRefFormat::FieldRef: strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选一个上游节点的数值输出"); break;
    default:                      strHint = QCoreApplication::translate("quartz::ui::FieldPickerDialog", "选一个上游节点的输出，插到模板末尾"); break;
    }
    auto* pHint = new QLabel(strHint, &dlg);
    pHint->setTextFormat(Qt::PlainText);
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：顶上一行 = 这一句「选什么」+ ⓘ；调用方补的说明（判定只收单值时上游的多值字段怎么用）收进 ⓘ
    //（原来是底部一段常驻折行字，原字原样；没给说明 = ⓘ 自己藏起，同原来不摆）
    auto* pHintRow = new QHBoxLayout();                      // 20261028 ZJH 一行
    pHintRow->addWidget(pHint);                              // 20261028 ZJH 选什么
    pHintRow->addWidget(new InfoTip(strFootHint, &dlg), 0, Qt::AlignVCenter);     // 20261028 ZJH 补的说明
    pHintRow->addStretch(1);                                 // 20261028 ZJH 余宽放右边
    pLay->addLayout(pHintRow);   // 20261028 ZJH 提示一行摆在框里

    auto* pSearch = new QLineEdit(&dlg);
    pSearch->setPlaceholderText(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "搜节点名 / 字段名"));
    pSearch->setClearButtonEnabled(true);
    pLay->addWidget(pSearch);

    auto* pTree = new QTreeWidget(&dlg);
    const bool bShowValue = static_cast<bool>(fnValue);
    if (bPickNode) {
        pTree->setColumnCount(1);
        pTree->setHeaderLabels({QCoreApplication::translate("quartz::ui::FieldPickerDialog", "节点")});
    } else {
        pTree->setColumnCount(bShowValue ? 3 : 2);
        QStringList lstHead{QCoreApplication::translate("quartz::ui::FieldPickerDialog", "输出"), QCoreApplication::translate("quartz::ui::FieldPickerDialog", "类型")};
        if (bShowValue) lstHead << QCoreApplication::translate("quartz::ui::FieldPickerDialog", "试跑值");
        pTree->setHeaderLabels(lstHead);
    }
    pTree->setRootIsDecorated(!bPickNode);
    pTree->setSelectionMode(QAbstractItemView::SingleSelection);
    pLay->addWidget(pTree, 1);

    // 20260925 ZJH 空的时候说清楚为什么空、该怎么办——一个空列表最容易被当成"坏了"
    auto* pEmpty = new QLabel(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "上游没有可选的节点：先把这个节点连到要读的节点后面，再来选"), &dlg);
    pEmpty->setWordWrap(true);
    pEmpty->setVisible(bPickNode ? lstNodes.isEmpty() : vecFields.isEmpty());
    pLay->addWidget(pEmpty);

    // ---- 填树 ----
    // 20260925 ZJH P3 复查 R7：名单的初始勾选按 nameListInitialChecks（空值 = 全部上游 = 全勾）
    const QStringList lstCurTrim = bMulti ? nameListInitialChecks(strCurrent, lstNodes) : QStringList();
    if (bPickNode) {
        for (const QString& strNode : lstNodes) {
            auto* pItem = new QTreeWidgetItem(pTree, {strNode});
            pItem->setData(0, kRoleValue, strNode);
            if (bMulti) {
                pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
                pItem->setCheckState(0, lstCurTrim.contains(strNode) ? Qt::Checked : Qt::Unchecked);
            } else if (strNode == strCurrent.trimmed()) {
                pTree->setCurrentItem(pItem);
            }
        }
    } else {
        QTreeWidgetItem* pGroup = nullptr;
        for (const FieldCand& c : vecFields) {
            if (!pGroup || pGroup->text(0) != c.strNode) {
                pGroup = new QTreeWidgetItem(pTree, {c.strNode});
                pGroup->setFlags(pGroup->flags() & ~Qt::ItemIsSelectable);   // 节点行只是分组，不能选
            }
            const QString strRef = c.strNode + QLatin1Char('.') + c.strField;
            QString strName = c.strDisplay.isEmpty() ? c.strField : QCoreApplication::translate("quartz::ui::FieldPickerDialog", "%1（%2）").arg(c.strDisplay, c.strField);
            if (!c.strUnit.isEmpty()) strName += QStringLiteral(" [%1]").arg(c.strUnit);
            abi::FieldDesc fdType;   // 20260928 ZJH ⑤a：类型按声明写（多值·小数 / 检查项 …），与结果页同一个函数
            fdType.strName = c.strField;
            fdType.nType = c.nType;
            fdType.nElemType = c.nElemType;
            QStringList lstCols{strName, fieldTypeText(fdType)};
            if (bShowValue) lstCols << fnValue(strRef);
            auto* pItem = new QTreeWidgetItem(pGroup, lstCols);
            pItem->setData(0, kRoleValue, strRef);
            pItem->setToolTip(0, strRef);   // 写进参数的就是这个
            if (fmt == NodeRefFormat::FieldRef && strRef == strCurrent.trimmed()) pTree->setCurrentItem(pItem);
        }
        pTree->expandAll();
    }
    pTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);

    // ---- 搜索：节点名命中就整组显示，否则按字段筛 ----
    QObject::connect(pSearch, &QLineEdit::textChanged, &dlg, [pTree, bPickNode](const QString& strText) {
        const QString strQ = strText.trimmed();
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* pTop = pTree->topLevelItem(i);
            const bool bTopHit = strQ.isEmpty() || pTop->text(0).contains(strQ, Qt::CaseInsensitive);
            if (bPickNode) { pTop->setHidden(!bTopHit); continue; }
            bool bAny = false;
            for (int j = 0; j < pTop->childCount(); ++j) {
                QTreeWidgetItem* pChild = pTop->child(j);
                const bool bHit = bTopHit || pChild->text(0).contains(strQ, Qt::CaseInsensitive)
                                  || pChild->data(0, kRoleValue).toString().contains(strQ, Qt::CaseInsensitive);
                pChild->setHidden(!bHit);
                bAny = bAny || bHit;
            }
            pTop->setHidden(!bAny);
        }
    });

    // 20260928 ZJH ⑤a P4：底部补一句（判定只收单值时：上游另有多值字段、该怎么用它们）
    // 20261028 ZJH P3-h：这一句挪到顶上那行末尾的 ⓘ
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pButtons->button(QDialogButtonBox::Ok)->setText(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "确定"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QCoreApplication::translate("quartz::ui::FieldPickerDialog", "取消"));
    QObject::connect(pButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(pButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    pLay->addWidget(pButtons);
    // 单选时双击 = 确定（字段行 / 节点行）；多选靠勾，双击不关窗
    if (!bMulti) {
        QObject::connect(pTree, &QTreeWidget::itemDoubleClicked, &dlg, [&dlg](QTreeWidgetItem* pItem, int) {
            if (pItem && pItem->data(0, kRoleValue).isValid() && (pItem->flags() & Qt::ItemIsSelectable)) dlg.accept();
        });
    }

    if (dlg.exec() != QDialog::Accepted) return false;
    if (bMulti) {
        // 20260925 ZJH 收勾上的，写回规则见 nameListResult（原值为空且仍全勾 → 仍写空；不在候选中的名字原样保留）
        QStringList lstChecked;
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* pItem = pTree->topLevelItem(i);
            if (pItem->checkState(0) == Qt::Checked) lstChecked << pItem->data(0, kRoleValue).toString();
        }
        *pOut = nameListResult(lstChecked, strCurrent, lstNodes);
        return true;
    }
    QTreeWidgetItem* pSel = pTree->currentItem();
    if (!pSel || !pSel->data(0, kRoleValue).isValid() || !(pSel->flags() & Qt::ItemIsSelectable)) return false;   // 没选：当取消
    const QString strPicked = pSel->data(0, kRoleValue).toString();
    *pOut = (fmt == NodeRefFormat::Template) ? strCurrent + QLatin1Char('{') + strPicked + QLatin1Char('}') : strPicked;
    return true;
}

}
