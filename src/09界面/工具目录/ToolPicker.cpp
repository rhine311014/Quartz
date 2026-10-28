#include "ToolPicker.h"
#include "UiMetrics.h"   // 20261028 ZJH P3-i（审核 V10）：边距 / 间隔取刻度令牌

#include "ToolCatalog.h"
#include "ToolWizard.h"   // 20260916 ZJH M8-T5：目的 → 骨架

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

namespace {
constexpr int kRoleType = Qt::UserRole;   // 右栏卡片上挂的算子类型名
constexpr int kRolePurpose = Qt::UserRole;   // 左栏项上挂的目的枚举值
}

ToolPicker::ToolPicker(QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(tr("添加工具"));
    resize(760, 480);

    auto* pRoot = new QVBoxLayout(this);

    // 20260914 ZJH 搜索框在最上面、缺省获得焦点：知道自己要什么的人直接打字，不必先在左栏找目的。
    // 搜索一旦有内容，左栏的选中就不再起作用（右栏显示搜索结果）——两种入口不能同时生效，否则用户
    // 搜「直径」却只看到当前目的下的那几个，会以为搜索坏了
    m_pSearch = new QLineEdit(this);
    m_pSearch->setPlaceholderText(tr("想做什么？例如：直径、有没有、二维码、PLC…"));
    m_pSearch->setClearButtonEnabled(true);
    pRoot->addWidget(m_pSearch);

    auto* pBody = new QHBoxLayout();
    m_pPurposes = new QListWidget(this);
    m_pPurposes->setMaximumWidth(220);
    for (ToolPurpose p : ToolCatalog::allPurposes()) {
        // 20260914 ZJH 两行：目的名 + 一行小字。目的名是新人的词（「多大」），小字举例（「长宽高、直径、间距」）——
        // 只有目的名的话「算一算/判一判」这种还是让人猜
        auto* pItem = new QListWidgetItem(QStringLiteral("%1\n%2").arg(ToolCatalog::purposeName(p), ToolCatalog::purposeHint(p)), m_pPurposes);
        pItem->setData(kRolePurpose, static_cast<int>(p));
    }
    pBody->addWidget(m_pPurposes);

    m_pTools = new QListWidget(this);
    m_pTools->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    pBody->addWidget(m_pTools, 1);
    pRoot->addLayout(pBody, 1);

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("添加"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    pButtons->button(QDialogButtonBox::Ok)->setEnabled(false);   // 没选卡片不能按
    // 20260916 ZJH M8-T5（U-05）：向导按钮——按左栏当前目的一键搭骨架。搜索中不给（搜索结果不属于哪个目的）；
    // 逻辑 / 输出两个目的没有骨架表，按钮灰
    m_pBtnWizard = pButtons->addButton(tr("按这个目的生成骨架"), QDialogButtonBox::ActionRole);
    m_pBtnWizard->setToolTip(tr("一键搭出这个目的的节点链（图像源 → … → 判定），再逐个调参"));
    connect(m_pBtnWizard, &QPushButton::clicked, this, [this] { m_bWizard = true; accept(); });
    connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pRoot->addWidget(pButtons);

    connect(m_pPurposes, &QListWidget::currentRowChanged, this, [this](int) { rebuildTools(); });
    connect(m_pSearch, &QLineEdit::textChanged, this, [this](const QString&) { rebuildTools(); });
    connect(m_pTools, &QListWidget::currentItemChanged, this, [this, pButtons](QListWidgetItem* pCur, QListWidgetItem*) {
        m_strSelected = pCur ? pCur->data(kRoleType).toString() : QString();
        pButtons->button(QDialogButtonBox::Ok)->setEnabled(!m_strSelected.isEmpty());
    });
    // 20260914 ZJH 双击卡片 = 选中并确定。新人最常做的动作就是"看到想要的那张直接双击"，
    // 逼他再去按一次「添加」是多余的一步
    connect(m_pTools, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* pItem) {
        if (!pItem) return;
        m_strSelected = pItem->data(kRoleType).toString();
        accept();
    });

    m_pPurposes->setCurrentRow(0);   // 缺省选第一个目的（「有没有」），右栏一开就有内容，不是空白
    m_pSearch->setFocus();
}

void ToolPicker::rebuildTools() {
    m_pTools->clear();
    const QString strQ = m_pSearch->text().trimmed();
    if (m_pBtnWizard) m_pBtnWizard->setEnabled(strQ.isEmpty() && !wizardChain(currentPurpose()).isEmpty());   // 20260916 ZJH M8-T5
    QVector<ToolInfo> vec;
    if (!strQ.isEmpty()) {
        vec = ToolCatalog::search(strQ);   // 搜索优先：有内容就不看左栏（理由见构造函数）
    } else {
        QListWidgetItem* pCur = m_pPurposes->currentItem();
        if (!pCur) return;
        vec = ToolCatalog::byPurpose(static_cast<ToolPurpose>(pCur->data(kRolePurpose).toInt()));
    }
    for (const ToolInfo& ti : vec) {
        // 20260914 ZJH 卡片两行：中文名 + 一句人话。类别名放括号里给工程师认——新人看第二行，
        // 工程师看括号，同一张卡片两种人都看得懂
        auto* pItem = new QListWidgetItem(tr("%1（%2）\n%3")
                                              .arg(ti.strDisplay, ToolCatalog::categoryName(ti.category), ti.strHint),
                                          m_pTools);
        pItem->setData(kRoleType, ti.strType);
    }
    if (vec.isEmpty() && !strQ.isEmpty()) {
        // 20260914 ZJH 搜不到要说话，不能留空白：空白会让人以为软件没这功能。顺带告诉他还能怎么找
        auto* pItem = new QListWidgetItem(tr("没有叫「%1」的工具。试试换个说法，或在左边按目的翻").arg(strQ), m_pTools);
        pItem->setFlags(Qt::NoItemFlags);   // 不可选：它不是一张卡片
    }
}

ToolPurpose ToolPicker::currentPurpose() const {
    QListWidgetItem* pCur = m_pPurposes->currentItem();
    return pCur ? static_cast<ToolPurpose>(pCur->data(kRolePurpose).toInt()) : ToolPurpose::Presence;
}

ToolPicker::PickResult ToolPicker::pickOrWizard(QWidget* pParent, QString* pType, ToolPurpose* pPurpose) {
    ToolPicker dlg(pParent);
    if (dlg.exec() != QDialog::Accepted) return PickResult::Cancel;
    if (dlg.wizardChosen()) {
        if (pPurpose) *pPurpose = dlg.currentPurpose();
        return PickResult::Wizard;
    }
    if (dlg.selectedType().isEmpty()) return PickResult::Cancel;
    if (pType) *pType = dlg.selectedType();
    return PickResult::Tool;
}

bool ToolPicker::pick(QWidget* pParent, QString* pType) {
    ToolPicker dlg(pParent);
    if (dlg.exec() != QDialog::Accepted) return false;
    if (dlg.selectedType().isEmpty()) return false;
    if (pType) *pType = dlg.selectedType();
    return true;
}

}
