#include "SettingsDialog.h"
#include "AppSettings.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>
namespace quartz::ui {
SettingsDialog::SettingsDialog(QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(QStringLiteral("系统设置"));
    setModal(true);
    auto* pLayout = new QVBoxLayout(this);
    m_pChkAutoStart = new QCheckBox(QStringLiteral("启动后自动运行工位"), this);
    m_pChkAutoStart->setChecked(AppSettings::autoStart());   // 20260909 ZJH 打开时回显当前值，不改就是不改
    m_pChkAutoStart->setToolTip(QStringLiteral("勾选：程序启动即装配并启动全部工位（无人值守产线用）；不勾选：启动后停在「已停止」，由顶栏「启动」手动开始（调试期用）"));
    pLayout->addWidget(m_pChkAutoStart);
    auto* pNote = new QLabel(QStringLiteral("改动下次启动生效；本次运行的产线状态不变。"), this);
    pNote->setTextFormat(Qt::PlainText);   // 20260909 ZJH 同项目其它标签：固定纯文本，不让 AutoText 启发式误判
    pLayout->addWidget(pNote);
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确定"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    pLayout->addWidget(pButtons);
}
void SettingsDialog::accept() {
    AppSettings::setAutoStart(m_pChkAutoStart->isChecked());   // 20260909 ZJH 只在「确定」时落盘，取消不写
    QDialog::accept();
}
}
