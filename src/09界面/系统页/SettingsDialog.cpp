#include "SettingsDialog.h"
#include "AppSettings.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：改设置记审计
#include <QCheckBox>
#include <QDesktopServices>   // 20260916 ZJH M8-T5：打开诊断包所在文件夹
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QUrl>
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
    // 20260914 ZJH M1-T4（D3）：缺省开。关它的场景是大图 + 慢算子，每敲一个数字就跑一遍会卡手
    m_pChkAutoRun = new QCheckBox(QStringLiteral("节点设置里改参后自动运行到此"), this);
    m_pChkAutoRun->setChecked(AppSettings::autoRunOnChange());
    m_pChkAutoRun->setToolTip(QStringLiteral("勾选：改一个参数停手 0.3 秒后自动跑到该节点，图上立刻看到效果；\n不勾选：改完手动点「运行到此」（大图或慢算子时用）"));
    pLayout->addWidget(m_pChkAutoRun);
    // 20260915 ZJH M8-T1：用户管理入口（管理员）。组合根 setUserManagerFn 之后才显示
    m_pBtnUsers = new QPushButton(QStringLiteral("用户管理…"), this);
    m_pBtnUsers->hide();
    connect(m_pBtnUsers, &QPushButton::clicked, this, [this] { if (m_fnUsers) m_fnUsers(); });
    pLayout->addWidget(m_pBtnUsers);
    // 20260916 ZJH M8-T5（O-15）：日志查看器 + 诊断包一键导出。导出结果就地显示路径，再给一颗「打开文件夹」——
    // 现场把那个 zip 发给我们就够了，不用他翻目录
    auto* pRowDiag = new QHBoxLayout;
    m_pBtnLogs = new QPushButton(QStringLiteral("查看日志…"), this);
    m_pBtnLogs->hide();
    connect(m_pBtnLogs, &QPushButton::clicked, this, [this] { if (m_fnLogs) m_fnLogs(); });
    m_pBtnDiag = new QPushButton(QStringLiteral("导出诊断包…"), this);
    m_pBtnDiag->setToolTip(QStringLiteral("把最近的日志、审计、崩溃转储、当前方案与环境信息打成一包（logs 旁的 diag 目录），报障时发给我们"));
    m_pBtnDiag->hide();
    connect(m_pBtnDiag, &QPushButton::clicked, this, [this] {
        if (!m_fnDiag) return;
        QString strErr;
        m_strDiagPath = m_fnDiag(&strErr);
        if (m_strDiagPath.isEmpty()) {
            m_pDiagResult->setText(QStringLiteral("导出失败：%1").arg(strErr));
            m_pBtnOpenDiag->hide();
            return;
        }
        m_pDiagResult->setText(QStringLiteral("已导出：%1").arg(m_strDiagPath));
        m_pBtnOpenDiag->show();
    });
    m_pBtnOpenDiag = new QPushButton(QStringLiteral("打开文件夹"), this);
    m_pBtnOpenDiag->hide();
    connect(m_pBtnOpenDiag, &QPushButton::clicked, this, [this] {
        if (m_strDiagPath.isEmpty()) return;
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_strDiagPath).absolutePath()));
    });
    pRowDiag->addWidget(m_pBtnLogs);
    pRowDiag->addWidget(m_pBtnDiag);
    pRowDiag->addWidget(m_pBtnOpenDiag);
    pRowDiag->addStretch(1);
    pLayout->addLayout(pRowDiag);
    m_pDiagResult = new QLabel(this);
    m_pDiagResult->setTextFormat(Qt::PlainText);
    m_pDiagResult->setWordWrap(true);
    m_pDiagResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
    pLayout->addWidget(m_pDiagResult);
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
void SettingsDialog::setUserManagerFn(std::function<void()> fn) {
    m_fnUsers = std::move(fn);
    m_pBtnUsers->setVisible(m_fnUsers != nullptr);
}

void SettingsDialog::setLogViewerFn(std::function<void()> fn) {
    m_fnLogs = std::move(fn);
    m_pBtnLogs->setVisible(m_fnLogs != nullptr);
}

void SettingsDialog::setDiagExportFn(std::function<QString(QString*)> fn) {
    m_fnDiag = std::move(fn);
    m_pBtnDiag->setVisible(m_fnDiag != nullptr);
}

void SettingsDialog::accept() {
    // 20260915 ZJH M8-T1：改了的项记审计（从 A 到 B），没改的不记
    const bool bAutoStartOld = AppSettings::autoStart();
    const bool bAutoRunOld = AppSettings::autoRunOnChange();
    if (bAutoStartOld != m_pChkAutoStart->isChecked()) {
        foundation::Audit::record(QStringLiteral("设置/启动后自动运行"), bAutoStartOld ? QStringLiteral("开") : QStringLiteral("关"), m_pChkAutoStart->isChecked() ? QStringLiteral("开") : QStringLiteral("关"));
    }
    if (bAutoRunOld != m_pChkAutoRun->isChecked()) {
        foundation::Audit::record(QStringLiteral("设置/改参自动运行到此"), bAutoRunOld ? QStringLiteral("开") : QStringLiteral("关"), m_pChkAutoRun->isChecked() ? QStringLiteral("开") : QStringLiteral("关"));
    }
    AppSettings::setAutoStart(m_pChkAutoStart->isChecked());   // 20260909 ZJH 只在「确定」时落盘，取消不写
    AppSettings::setAutoRunOnChange(m_pChkAutoRun->isChecked());
    QDialog::accept();
}
}
