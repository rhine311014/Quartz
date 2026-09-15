// 20260916 ZJH M8-T5：见 LogViewerDialog.h 头注
#include "LogViewerDialog.h"

#include <QDialogButtonBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

LogViewerDialog::LogViewerDialog(QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(QStringLiteral("日志"));
    setModal(true);
    resize(900, 560);
    auto* pLayout = new QVBoxLayout(this);
    m_pPanel = new LogPanel(this);
    pLayout->addWidget(m_pPanel, 1);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    pButtons->button(QDialogButtonBox::Close)->setText(QStringLiteral("关闭"));
    connect(pButtons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    pLayout->addWidget(pButtons);
}

void LogViewerDialog::setSnapshotFn(LogPanel::SnapshotFn fn) {
    m_pPanel->setSnapshotFn(std::move(fn));
}

}
