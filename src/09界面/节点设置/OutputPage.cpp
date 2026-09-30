#include "OutputPage.h"
#include "I18n.h"   // 20260930 ZJH P6g：trTool / trToolField（插件给的显示串按界面语言译）
#include "FieldPicker.h"   // 20260928 ZJH ⑤a P5：listedOnResultPages（与结果页共用的「列不列」判据）

#include <QLabel>
#include <QListWidget>
#include <QVBoxLayout>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
constexpr int kRoleName = Qt::UserRole;   // 列表项上挂的字段名（strName，不是中文显示名）

// 20260914 ZJH 明说"现在勾了还不影响发送"：这一页写的是输出分配，消费方是 M4 的输出分配表，还没接上。
// 不说的话现场勾完去看 PLC 发现没变，会报"输出页坏了"
// 20260928 ZJH ⑤b：挪成函数——换节点时要回到这句（区内节点的提示行写的是「逐个结果不对外发」）
QString defaultHint() {
    return QCoreApplication::translate("quartz::ui::OutputPage", "勾选要送给上位机/PLC 的字段，随方案保存。"
                          "（当前版本发送算子仍发全部结果，勾选在输出分配接通后生效）");
}
}

OutputPage::OutputPage(QWidget* pParent) : QWidget(pParent) {
    auto* pLayout = new QVBoxLayout(this);
    pLayout->setContentsMargins(0, 0, 0, 0);

    m_pList = new QListWidget(this);
    m_pList->setSelectionMode(QAbstractItemView::NoSelection);   // 勾选框才是交互，选中高亮只会让人以为点了才算
    pLayout->addWidget(m_pList, 1);

    m_pHint = new QLabel(defaultHint(), this);   // 为什么要有这句见 defaultHint 的注释
    m_pHint->setWordWrap(true);
    m_pHint->setTextFormat(Qt::PlainText);
    pLayout->addWidget(m_pHint);

    connect(m_pList, &QListWidget::itemChanged, this, [this](QListWidgetItem*) { onToggled(); });
}

void OutputPage::setFields(const QVector<abi::FieldDesc>& vecFields, const QStringList& lstSelected, const QString& strRegion) {
    m_bLoading = true;   // 灌表期间 setCheckState 会触发 itemChanged，不能拿灌了一半的表去写回
    m_pList->clear();
    const bool bInRegion = !strRegion.isEmpty();   // 20260928 ZJH ⑤b：在逐个检测区里——逐个结果不对外发
    for (const abi::FieldDesc& f : vecFields) {
        if (!listedOnResultPages(f)) continue;   // 20260928 ZJH ⑤a P5：位姿列表（bases）不列——本期没有消费方；与结果页同一条判据
        // 20260914 ZJH 显示「中文名（字段名）」+ 单位：上位机那头对的是字段名，操作员看的是中文名，两个都要在
        // 20260930 ZJH P6g：显示名与单位按界面语言（字段名 = 上位机对的键，原样）
        QString strText = f.strDisplay.isEmpty() ? f.strName : tr("%1（%2）").arg(trToolField(f.strDisplay), f.strName);
        if (!f.strUnit.isEmpty()) strText += QStringLiteral(" · %1").arg(trTool(f.strUnit));
        // 20260928 ZJH ⑤a：「[多行]」改叫「[多值]」，与选择窗 / 结果页的「多值·小数」同一个词（界面用「个」「值」，不用「件」「实例」）
        if (f.bMultiRow) strText += tr("  [多值]");   // 一次产出多个值，收的那头要另有约定
        auto* pItem = new QListWidgetItem(strText, m_pList);
        pItem->setFlags(pItem->flags() | Qt::ItemIsUserCheckable);
        pItem->setCheckState(lstSelected.contains(f.strName) ? Qt::Checked : Qt::Unchecked);
        pItem->setData(kRoleName, f.strName);
        if (bInRegion) {
            pItem->setFlags(pItem->flags() & ~Qt::ItemIsEnabled);   // 置灰且点不动；勾选状态照旧显示
            pItem->setToolTip(instanceOutputNote(strRegion));
        }
    }
    m_bLoading = false;
    // 20260928 ZJH ⑤b：提示行按这个节点重写——区内的说为什么灰；区外的回到缺省说明（不然从区内节点换过来会一直挂着「不对外发」）
    m_pHint->setText(bInRegion ? instanceOutputNote(strRegion) : defaultHint());
    if (vecFields.isEmpty()) {
        auto* pItem = new QListWidgetItem(tr("这个节点没有可输出的字段"), m_pList);
        pItem->setFlags(Qt::NoItemFlags);
    }
}

QStringList OutputPage::selectedFields() const {
    QStringList lst;
    for (int i = 0; i < m_pList->count(); ++i) {
        const QListWidgetItem* pItem = m_pList->item(i);
        if (pItem->checkState() == Qt::Checked) lst << pItem->data(kRoleName).toString();
    }
    return lst;
}

void OutputPage::onToggled() {
    if (m_bLoading || !m_fnSave) return;
    // 20260914 ZJH 勾一下就写回，不设"保存"按钮：这一页的每一次勾选都是一次明确的意图，
    // 与判定页「±」写入即生效同一口径；失败原因摆在提示行
    QString strErr;
    if (!m_fnSave(selectedFields(), &strErr)) {
        m_pHint->setText(tr("没存进方案：%1").arg(strErr));
        return;
    }
    m_pHint->setText(tr("已保存 %1 个输出字段（输出分配接通后生效）").arg(selectedFields().size()));
}

}
