// 20260915 ZJH M8-T4：见 AboutDialog.h 头注
#include "AboutDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造关于框：上面一段正文，下面一排「复制」「关闭」
AboutDialog::AboutDialog(const AboutInfo& info, QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(tr("关于 Quartz"));  // 20261031 ZJH 标题栏文字
    setModal(true);                   // 20261031 ZJH 模态：关掉才回到主界面
    auto* pLayout = new QVBoxLayout(this);  // 20261031 ZJH 竖排：上正文、下按钮条
    const QString strText = aboutText(info);  // 20261031 ZJH 多行正文，显示与「复制」共用同一份
    auto* pLabel = new QLabel(strText, this);  // 20261031 ZJH 正文标签，父对象是本框
    pLabel->setTextFormat(Qt::PlainText);   // 根目录里可能有任何字符，不让 AutoText 猜
    pLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 允许鼠标选中正文，方便手工复制其中一段
    pLayout->addWidget(pLabel);             // 20261031 ZJH 正文放进竖排
    auto* pButtons = new QDialogButtonBox(this);                 // 20261031 ZJH 底部按钮条
    QPushButton* pCopy = pButtons->addButton(tr("复制"), QDialogButtonBox::ActionRole);  // 20261031 ZJH 「复制」按动作角色摆，按了不关框
    QPushButton* pClose = pButtons->addButton(tr("关闭"), QDialogButtonBox::RejectRole);  // 20261031 ZJH 「关闭」按拒绝角色摆，效果同按 Esc
    // 20261031 ZJH 点「复制」：整段正文进剪贴板，按钮字改成「已复制」
    connect(pCopy, &QPushButton::clicked, this, [strText, pCopy] {
        QApplication::clipboard()->setText(strText);  // 20261031 ZJH 把整段正文放进系统剪贴板，供贴进工单
        pCopy->setText(tr("已复制"));   // 20260915 ZJH 就地反馈，不弹第二个框
    });
    connect(pClose, &QPushButton::clicked, this, &QDialog::reject);  // 20261031 ZJH 「关闭」就是拒绝退出
    pLayout->addWidget(pButtons);    // 20261031 ZJH 按钮条放到正文下面
}

}
