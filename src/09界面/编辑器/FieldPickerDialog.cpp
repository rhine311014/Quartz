#include "FieldPickerDialog.h"

#include "NodeRefs.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMetaType>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
// 20260925 ZJH 类型列写人话。其余类型退回 Qt 的类型名（现场偶尔会看到，但不至于看不懂）
QString typeText(int nType) {
    switch (nType) {
    case QMetaType::Double: case QMetaType::Float: return QStringLiteral("小数");
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Short: case QMetaType::UShort: return QStringLiteral("整数");
    case QMetaType::Bool: return QStringLiteral("是否");
    case QMetaType::QString: return QStringLiteral("文字");
    default: {
        const char* szName = QMetaType(nType).name();
        return szName ? QString::fromLatin1(szName) : QStringLiteral("—");
    }
    }
}
constexpr int kRoleValue = Qt::UserRole;   // 选中后写回的串：节点名或「节点.字段」
}   // namespace

bool pickNodeRef(QWidget* pParent, const QString& strLabel, int nFormat, const QStringList& lstNodes,
                 const QVector<FieldCand>& vecFields, const std::function<QString(const QString&)>& fnValue,
                 const QString& strCurrent, QString* pOut) {
    using vision::NodeRefFormat;
    const auto fmt = static_cast<NodeRefFormat>(nFormat);
    const bool bPickNode = (fmt == NodeRefFormat::BareName || fmt == NodeRefFormat::NameList);
    const bool bMulti = (fmt == NodeRefFormat::NameList);

    QDialog dlg(pParent);
    dlg.setWindowTitle(QStringLiteral("选择：%1").arg(strLabel));
    dlg.resize(560, 460);
    auto* pLay = new QVBoxLayout(&dlg);

    // 20260925 ZJH 一句话说清选的是什么——同一个窗四种用法，不说用户不知道该点节点还是点字段
    QString strHint;
    switch (fmt) {
    case NodeRefFormat::BareName: strHint = QStringLiteral("选一个上游节点"); break;
    case NodeRefFormat::NameList: strHint = QStringLiteral("勾选要参与的上游节点（可多选）"); break;
    case NodeRefFormat::FieldRef: strHint = QStringLiteral("选一个上游节点的数值输出"); break;
    default:                      strHint = QStringLiteral("选一个上游节点的输出，插到模板末尾"); break;
    }
    auto* pHint = new QLabel(strHint, &dlg);
    pHint->setTextFormat(Qt::PlainText);
    pLay->addWidget(pHint);

    auto* pSearch = new QLineEdit(&dlg);
    pSearch->setPlaceholderText(QStringLiteral("搜节点名 / 字段名"));
    pSearch->setClearButtonEnabled(true);
    pLay->addWidget(pSearch);

    auto* pTree = new QTreeWidget(&dlg);
    const bool bShowValue = static_cast<bool>(fnValue);
    if (bPickNode) {
        pTree->setColumnCount(1);
        pTree->setHeaderLabels({QStringLiteral("节点")});
    } else {
        pTree->setColumnCount(bShowValue ? 3 : 2);
        QStringList lstHead{QStringLiteral("输出"), QStringLiteral("类型")};
        if (bShowValue) lstHead << QStringLiteral("试跑值");
        pTree->setHeaderLabels(lstHead);
    }
    pTree->setRootIsDecorated(!bPickNode);
    pTree->setSelectionMode(QAbstractItemView::SingleSelection);
    pLay->addWidget(pTree, 1);

    // 20260925 ZJH 空的时候说清楚为什么空、该怎么办——一个空列表最容易被当成"坏了"
    auto* pEmpty = new QLabel(QStringLiteral("上游没有可选的节点：先把这个节点连到要读的节点后面，再来选"), &dlg);
    pEmpty->setWordWrap(true);
    pEmpty->setVisible(bPickNode ? lstNodes.isEmpty() : vecFields.isEmpty());
    pLay->addWidget(pEmpty);

    // ---- 填树 ----
    const QStringList lstCurNames = strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList lstCurTrim;
    for (const QString& s : lstCurNames) lstCurTrim << s.trimmed();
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
            QString strName = c.strDisplay.isEmpty() ? c.strField : QStringLiteral("%1（%2）").arg(c.strDisplay, c.strField);
            if (!c.strUnit.isEmpty()) strName += QStringLiteral(" [%1]").arg(c.strUnit);
            QStringList lstCols{strName, typeText(c.nType)};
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

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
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
        // 20260925 ZJH 按上游顺序收勾上的；原值里不在候选中的名字（悬空的、或连线还没接上的）原样保留在后面——
        // 用户没在这个窗里看见它们，就不该因为点了一次确定而被悄悄删掉
        QStringList lstOut;
        for (int i = 0; i < pTree->topLevelItemCount(); ++i) {
            QTreeWidgetItem* pItem = pTree->topLevelItem(i);
            if (pItem->checkState(0) == Qt::Checked) lstOut << pItem->data(0, kRoleValue).toString();
        }
        for (const QString& s : lstCurTrim) if (!lstNodes.contains(s) && !lstOut.contains(s)) lstOut << s;
        *pOut = lstOut.join(QLatin1Char(';'));
        return true;
    }
    QTreeWidgetItem* pSel = pTree->currentItem();
    if (!pSel || !pSel->data(0, kRoleValue).isValid() || !(pSel->flags() & Qt::ItemIsSelectable)) return false;   // 没选：当取消
    const QString strPicked = pSel->data(0, kRoleValue).toString();
    *pOut = (fmt == NodeRefFormat::Template) ? strCurrent + QLatin1Char('{') + strPicked + QLatin1Char('}') : strPicked;
    return true;
}

}
