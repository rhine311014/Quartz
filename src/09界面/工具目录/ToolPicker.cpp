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

// 20261031 ZJH 建对话框：搜索框在上，左栏目的、右栏卡片，底部添加、取消与生成骨架
ToolPicker::ToolPicker(QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(tr("添加工具"));  // 20261031 ZJH 窗口标题
    resize(760, 480);            // 20261031 ZJH 初始大小，两栏卡片放得下

    auto* pRoot = new QVBoxLayout(this);  // 20261031 ZJH 竖向总布局

    // 20260914 ZJH 搜索框在最上面、缺省获得焦点：知道自己要什么的人直接打字，不必先在左栏找目的。
    // 搜索一旦有内容，左栏的选中就不再起作用（右栏显示搜索结果）——两种入口不能同时生效，否则用户
    // 搜「直径」却只看到当前目的下的那几个，会以为搜索坏了
    m_pSearch = new QLineEdit(this);
    m_pSearch->setPlaceholderText(tr("想做什么？例如：直径、有没有、二维码、PLC…"));  // 20261031 ZJH 提示用户可以按想做的事来搜
    m_pSearch->setClearButtonEnabled(true);                        // 20261031 ZJH 带一键清空按钮
    pRoot->addWidget(m_pSearch);  // 20261031 ZJH 搜索框放最上面

    auto* pBody = new QHBoxLayout();  // 20261031 ZJH 中部横向两栏
    m_pPurposes = new QListWidget(this);  // 20261031 ZJH 左栏：目的列表
    m_pPurposes->setMaximumWidth(220);    // 20261031 ZJH 左栏限宽，卡片栏吃剩余宽度
    for (ToolPurpose p : ToolCatalog::allPurposes()) {  // 20261031 ZJH 每个目的一项
        // 20260914 ZJH 两行：目的名 + 一行小字。目的名是新人的词（「多大」），小字举例（「长宽高、直径、间距」）——
        // 只有目的名的话「算一算/判一判」这种还是让人猜
        auto* pItem = new QListWidgetItem(QStringLiteral("%1\n%2").arg(ToolCatalog::purposeName(p), ToolCatalog::purposeHint(p)), m_pPurposes);
        pItem->setData(kRolePurpose, static_cast<int>(p));  // 20261031 ZJH 挂上目的枚举值，换目的时据此取卡片
    }
    pBody->addWidget(m_pPurposes);              // 20261031 ZJH 左栏入布局

    m_pTools = new QListWidget(this);           // 20261031 ZJH 右栏：工具卡片列表
    m_pTools->setSpacing(uiTokens().nSpace1);   // 20261028 ZJH P3-i：取刻度令牌，原 setSpacing(2)
    pBody->addWidget(m_pTools, 1);              // 20261031 ZJH 右栏占满剩余宽度
    pRoot->addLayout(pBody, 1);                 // 20261031 ZJH 两栏整体占满纵向剩余空间

    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);  // 20261031 ZJH 底部确定与取消按钮
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("添加"));   // 20261031 ZJH 确定按钮改叫添加
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));  // 20261031 ZJH 取消按钮文字
    pButtons->button(QDialogButtonBox::Ok)->setEnabled(false);   // 没选卡片不能按
    // 20260916 ZJH M8-T5（U-05）：向导按钮——按左栏当前目的一键搭骨架。搜索中不给（搜索结果不属于哪个目的）；
    // 逻辑 / 输出两个目的没有骨架表，按钮灰
    m_pBtnWizard = pButtons->addButton(tr("按这个目的生成骨架"), QDialogButtonBox::ActionRole);
    m_pBtnWizard->setToolTip(tr("一键搭出这个目的的节点链（图像源 → … → 判定），再逐个调参"));  // 20261031 ZJH 悬停说明生成骨架会搭出什么
    connect(m_pBtnWizard, &QPushButton::clicked, this, [this] { m_bWizard = true; accept(); });  // 20261031 ZJH 记下要骨架再关窗，调用方据此走向导
    connect(pButtons, &QDialogButtonBox::accepted, this, &QDialog::accept);                      // 20261031 ZJH 按添加即接受
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);                      // 20261031 ZJH 按取消即拒绝
    pRoot->addWidget(pButtons);  // 20261031 ZJH 按钮行放最下面

    connect(m_pPurposes, &QListWidget::currentRowChanged, this, [this](int) { rebuildTools(); });  // 20261031 ZJH 换目的时重灌右栏
    connect(m_pSearch, &QLineEdit::textChanged, this, [this](const QString&) { rebuildTools(); });  // 20261031 ZJH 搜索词变了也重灌右栏
    // 20261031 ZJH 右栏换了当前卡片：记下类型名，没选中时禁用添加
    connect(m_pTools, &QListWidget::currentItemChanged, this, [this, pButtons](QListWidgetItem* pCur, QListWidgetItem*) {
        m_strSelected = pCur ? pCur->data(kRoleType).toString() : QString();                        // 20261031 ZJH 当前卡片的类型名，没有为空
        pButtons->button(QDialogButtonBox::Ok)->setEnabled(!m_strSelected.isEmpty());               // 20261031 ZJH 选中了卡片才能按添加
    });
    // 20260914 ZJH 双击卡片 = 选中并确定。新人最常做的动作就是"看到想要的那张直接双击"，
    // 逼他再去按一次「添加」是多余的一步
    connect(m_pTools, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* pItem) {
        if (!pItem) return;  // 20261031 ZJH 双击空白处不做事
        m_strSelected = pItem->data(kRoleType).toString();  // 20261031 ZJH 记下双击的那张卡片
        accept();            // 20261031 ZJH 直接确定关窗
    });

    m_pPurposes->setCurrentRow(0);   // 缺省选第一个目的（「有没有」），右栏一开就有内容，不是空白
    m_pSearch->setFocus();           // 20261031 ZJH 打开即可打字搜索
}

// 20261031 ZJH 按当前目的或搜索词重灌右栏卡片，同时刷新骨架按钮可用性
void ToolPicker::rebuildTools() {
    m_pTools->clear();  // 20261031 ZJH 清掉旧卡片
    const QString strQ = m_pSearch->text().trimmed();  // 20261031 ZJH 去掉首尾空白的搜索词
    if (m_pBtnWizard) m_pBtnWizard->setEnabled(strQ.isEmpty() && !wizardChain(currentPurpose()).isEmpty());   // 20260916 ZJH M8-T5
    QVector<ToolInfo> vec;                 // 20261031 ZJH 要列出的工具
    if (!strQ.isEmpty()) {                 // 20261031 ZJH 有搜索词的分支
        vec = ToolCatalog::search(strQ);   // 搜索优先：有内容就不看左栏（理由见构造函数）
    } else {  // 20261031 ZJH 没有搜索词，按左栏目的列
        QListWidgetItem* pCur = m_pPurposes->currentItem();  // 20261031 ZJH 左栏当前目的
        if (!pCur) return;                 // 20261031 ZJH 还没选目的时右栏留空
        vec = ToolCatalog::byPurpose(static_cast<ToolPurpose>(pCur->data(kRolePurpose).toInt()));  // 20261031 ZJH 取这个目的下的工具
    }
    for (const ToolInfo& ti : vec) {       // 20261031 ZJH 每个工具一张卡片
        // 20260914 ZJH 卡片两行：中文名 + 一句人话。类别名放括号里给工程师认——新人看第二行，
        // 工程师看括号，同一张卡片两种人都看得懂
        auto* pItem = new QListWidgetItem(tr("%1（%2）\n%3")
                                              .arg(ti.strDisplay, ToolCatalog::categoryName(ti.category), ti.strHint),
                                          m_pTools);
        pItem->setData(kRoleType, ti.strType);  // 20261031 ZJH 挂上算子类型名，选中时据此回报
    }
    if (vec.isEmpty() && !strQ.isEmpty()) {     // 20261031 ZJH 搜索词非空却一个也没搜到
        // 20260914 ZJH 搜不到要说话，不能留空白：空白会让人以为软件没这功能。顺带告诉他还能怎么找
        auto* pItem = new QListWidgetItem(tr("没有叫「%1」的工具。试试换个说法，或在左边按目的翻").arg(strQ), m_pTools);
        pItem->setFlags(Qt::NoItemFlags);   // 不可选：它不是一张卡片
    }
}

// 20261031 ZJH 左栏当前目的，没选中时回落有没有
ToolPurpose ToolPicker::currentPurpose() const {
    QListWidgetItem* pCur = m_pPurposes->currentItem();  // 20261031 ZJH 左栏当前项
    return pCur ? static_cast<ToolPurpose>(pCur->data(kRolePurpose).toInt()) : ToolPurpose::Presence;  // 20261031 ZJH 取项上挂的目的枚举，没选时回落有没有
}

// 20261031 ZJH 弹窗选工具或要骨架：取消、选了工具、要骨架三种结局
ToolPicker::PickResult ToolPicker::pickOrWizard(QWidget* pParent, QString* pType, ToolPurpose* pPurpose) {
    ToolPicker dlg(pParent);  // 20261031 ZJH 栈上建一个模态对话框
    if (dlg.exec() != QDialog::Accepted) return PickResult::Cancel;  // 20261031 ZJH 用户取消或关窗
    if (dlg.wizardChosen()) {  // 20261031 ZJH 按了生成骨架
        if (pPurpose) *pPurpose = dlg.currentPurpose();              // 20261031 ZJH 带回当前目的，出参可空
        return PickResult::Wizard;  // 20261031 ZJH 结局是要骨架
    }
    if (dlg.selectedType().isEmpty()) return PickResult::Cancel;     // 20261031 ZJH 确定了却没有类型名，按取消算
    if (pType) *pType = dlg.selectedType();  // 20261031 ZJH 带回算子类型名，出参可空
    return PickResult::Tool;                 // 20261031 ZJH 结局是选了一个工具
}

// 20261031 ZJH 只选工具不给骨架的简化入口，取消返回假且不碰出参
bool ToolPicker::pick(QWidget* pParent, QString* pType) {
    ToolPicker dlg(pParent);  // 20261031 ZJH 栈上建一个模态对话框
    if (dlg.exec() != QDialog::Accepted) return false;  // 20261031 ZJH 用户取消
    if (dlg.selectedType().isEmpty()) return false;     // 20261031 ZJH 没有类型名按取消算
    if (pType) *pType = dlg.selectedType();             // 20261031 ZJH 写回算子类型名，出参可空
    return true;  // 20261031 ZJH 选到了一个工具
}

}
