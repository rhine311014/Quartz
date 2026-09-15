// 20260915 ZJH M8-T4：见 AboutDialog.h 头注
#include "AboutDialog.h"

#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

AboutDialog::AboutDialog(const AboutInfo& info, QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(QStringLiteral("关于 Quartz"));
    setModal(true);
    auto* pLayout = new QVBoxLayout(this);
    const QString strText = aboutText(info);
    auto* pLabel = new QLabel(strText, this);
    pLabel->setTextFormat(Qt::PlainText);   // 根目录里可能有任何字符，不让 AutoText 猜
    pLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pLayout->addWidget(pLabel);
    auto* pButtons = new QDialogButtonBox(this);
    QPushButton* pCopy = pButtons->addButton(QStringLiteral("复制"), QDialogButtonBox::ActionRole);
    QPushButton* pClose = pButtons->addButton(QStringLiteral("关闭"), QDialogButtonBox::RejectRole);
    connect(pCopy, &QPushButton::clicked, this, [strText, pCopy] {
        QApplication::clipboard()->setText(strText);
        pCopy->setText(QStringLiteral("已复制"));   // 20260915 ZJH 就地反馈，不弹第二个框
    });
    connect(pClose, &QPushButton::clicked, this, &QDialog::reject);
    pLayout->addWidget(pButtons);
}

}
