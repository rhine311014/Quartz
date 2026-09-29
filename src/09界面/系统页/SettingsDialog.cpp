#include "SettingsDialog.h"
#include "AppSettings.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：改设置记审计
#include "Theme.h"   // 20260925 ZJH A8：说明文字用次要色
#include "I18n.h"    // 20260929 ZJH P6a：界面语言（认得的语言、下拉里的名字）
#include <QComboBox>   // 20260929 ZJH P6a：界面语言下拉
#include <algorithm>   // 20260929 ZJH P6a：std::max
#include <QCheckBox>
#include <QDesktopServices>   // 20260916 ZJH M8-T5：打开诊断包所在文件夹
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QUrl>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>   // 20260925 ZJH B6：闲置分钟数
#include <QVBoxLayout>
namespace quartz::ui {
SettingsDialog::SettingsDialog(QWidget* pParent) : QDialog(pParent) {
    setWindowTitle(tr("系统设置"));
    setModal(true);
    auto* pLayout = new QVBoxLayout(this);
    // 20260925 ZJH A8：**说明直接摆在每一项下面，并逐项写明什么时候生效**。原先说明只藏在悬停提示里，
    // 底部一句「改动下次启动生效」管所有项——对「改参自动重跑」是错的（它每次改参都现读，当场就生效）。
    // 次要色小字：是说明，不是另一个选项
    auto addDesc = [this, pLayout](const QString& strText) {
        auto* pDesc = new QLabel(strText, this);
        pDesc->setTextFormat(Qt::PlainText);
        pDesc->setWordWrap(true);
        pDesc->setContentsMargins(22, 0, 0, 6);   // 与复选框的文字对齐（缩过勾选框那一格）
        pDesc->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::instance().tokens().colorTextDim.name()));
        pLayout->addWidget(pDesc);
    };
    m_pChkAutoStart = new QCheckBox(tr("启动后自动运行工位"), this);
    m_pChkAutoStart->setChecked(AppSettings::autoStart());   // 20260909 ZJH 打开时回显当前值，不改就是不改
    pLayout->addWidget(m_pChkAutoStart);
    addDesc(tr("勾选：程序启动即装配并启动全部工位（无人值守产线用）；不勾选：启动后停在「已停止」，"
                           "由顶栏「启动」手动开始（调试期用）。下次启动生效，本次运行不受影响。"));
    // 20260914 ZJH M1-T4（D3）：缺省开。关它的场景是大图 + 慢算子，每敲一个数字就跑一遍会卡手
    // 20260925 ZJH A8：主窗口试跑之后改参也会自动重跑（FlowEditController::scheduleAutoRun），名字跟着改
    m_pChkAutoRun = new QCheckBox(tr("改参数后自动重跑这个节点"), this);
    m_pChkAutoRun->setChecked(AppSettings::autoRunOnChange());
    pLayout->addWidget(m_pChkAutoRun);
    addDesc(tr("勾选：节点设置窗口里、以及主窗口试跑之后，改一个参数停手 0.3 秒就自动重跑这个节点，"
                           "图上立刻看到效果；不勾选：改完手动点运行（大图或慢算子时用）。立即生效。"));
    // 20260925 ZJH B6：闲置自动退回操作员。Ruling B6：缺省关——开了会误伤盯着实时画面调机的工程师；开了缺省 15 分钟
    {
        auto* pRowIdle = new QHBoxLayout;
        m_pChkIdle = new QCheckBox(tr("无人操作时自动退回操作员，闲置"), this);
        m_pChkIdle->setChecked(AppSettings::idleLogoutEnabled());
        m_pSpinIdle = new QSpinBox(this);
        m_pSpinIdle->setRange(1, 240);   // 与 AppSettings::idleLogoutMinutes 的钳位一致
        m_pSpinIdle->setSuffix(tr(" 分钟"));
        m_pSpinIdle->setValue(AppSettings::idleLogoutMinutes());
        m_pSpinIdle->setEnabled(m_pChkIdle->isChecked());   // 关着时分钟数没有意义，置灰
        connect(m_pChkIdle, &QCheckBox::toggled, m_pSpinIdle, &QSpinBox::setEnabled);
        pRowIdle->addWidget(m_pChkIdle);
        pRowIdle->addWidget(m_pSpinIdle);
        pRowIdle->addStretch(1);
        pLayout->addLayout(pRowIdle);
    }
    addDesc(tr("勾选：工程师或管理员登录后，整台电脑超过这么久没有键盘鼠标输入，就退回操作员——"
                           "离开调机态，节点设置窗口里没点「确定」的改动按「取消」退回。到点前 30 秒底栏先提示，动一下即取消。"
                           "盯着实时画面调机、长时间不碰键鼠的现场别勾，或把时间放长。立即生效。"));
    // 20260929 ZJH P6a（设计 P6，裁定 P6-b）：界面语言——重启生效。下拉里每种语言用它自己的写法（「中文」「English」），切到哪种都认得出来
    {
        auto* pRowLang = new QHBoxLayout;
        pRowLang->addWidget(new QLabel(tr("界面语言"), this));
        m_pComboLang = new QComboBox(this);
        for (const QString& strCode : i18n::languageCodes()) m_pComboLang->addItem(i18n::languageName(strCode), strCode);
        m_pComboLang->setCurrentIndex(std::max(0, m_pComboLang->findData(i18n::normalized(AppSettings::language()))));   // 回显当前设置
        pRowLang->addWidget(m_pComboLang);
        pRowLang->addStretch(1);
        pLayout->addLayout(pRowLang);
    }
    addDesc(tr("界面文字用哪种语言。重启 Quartz 后生效，本次运行不变；日志、审计与导出的记录不随语言变。"));
    // 20260927 ZJH ① 结果落库与按条件存图：存图条件、数据根、磁盘配额与清理、记录库、导出 CSV 都在这一个对话框里。
    // 组合根 setStorageFn 之后才显示（与用户管理同款）
    m_pBtnStorage = new QPushButton(tr("存储与存图…"), this);
    m_pBtnStorage->setToolTip(tr("检测记录写库、按全部 / OK / NG / 抽样存图、按日期分目录、磁盘配额与自动清理、导出 CSV"));
    m_pBtnStorage->hide();
    connect(m_pBtnStorage, &QPushButton::clicked, this, [this] { if (m_fnStorage) m_fnStorage(); });
    pLayout->addWidget(m_pBtnStorage);
    // 20260915 ZJH M8-T1：用户管理入口（管理员）。组合根 setUserManagerFn 之后才显示
    m_pBtnUsers = new QPushButton(tr("用户管理…"), this);
    m_pBtnUsers->hide();
    connect(m_pBtnUsers, &QPushButton::clicked, this, [this] { if (m_fnUsers) m_fnUsers(); });
    pLayout->addWidget(m_pBtnUsers);
    // 20260916 ZJH M8-T5（O-15）：日志查看器 + 诊断包一键导出。导出结果就地显示路径，再给一颗「打开文件夹」——
    // 现场把那个 zip 发给我们就够了，不用他翻目录
    auto* pRowDiag = new QHBoxLayout;
    m_pBtnLogs = new QPushButton(tr("查看日志…"), this);
    m_pBtnLogs->hide();
    connect(m_pBtnLogs, &QPushButton::clicked, this, [this] { if (m_fnLogs) m_fnLogs(); });
    m_pBtnDiag = new QPushButton(tr("导出诊断包…"), this);
    m_pBtnDiag->setToolTip(tr("把最近的日志、审计、崩溃转储、当前方案与环境信息打成一包（logs 旁的 diag 目录），报障时发给我们"));
    m_pBtnDiag->hide();
    connect(m_pBtnDiag, &QPushButton::clicked, this, [this] {
        if (!m_fnDiag) return;
        QString strErr;
        m_strDiagPath = m_fnDiag(&strErr);
        if (m_strDiagPath.isEmpty()) {
            m_pDiagResult->setText(tr("导出失败：%1").arg(strErr));
            m_pBtnOpenDiag->hide();
            return;
        }
        m_pDiagResult->setText(tr("已导出：%1").arg(m_strDiagPath));
        m_pBtnOpenDiag->show();
    });
    m_pBtnOpenDiag = new QPushButton(tr("打开文件夹"), this);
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
    // 20260925 ZJH A8：原先这里一句「改动下次启动生效；本次运行的产线状态不变」管所有项，已改为逐项写在各自下面
    auto* pButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    pButtons->button(QDialogButtonBox::Ok)->setText(tr("确定"));
    pButtons->button(QDialogButtonBox::Cancel)->setText(tr("取消"));
    connect(pButtons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(pButtons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    pLayout->addWidget(pButtons);
}
void SettingsDialog::setUserManagerFn(std::function<void()> fn) {
    m_fnUsers = std::move(fn);
    m_pBtnUsers->setVisible(m_fnUsers != nullptr);
}

void SettingsDialog::setStorageFn(std::function<void()> fn) {
    m_fnStorage = std::move(fn);
    m_pBtnStorage->setVisible(m_fnStorage != nullptr);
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
    // 20260925 ZJH B6：闲置降权的开关与分钟数，改了才记。分钟数只在开着时记（关着时改它不影响任何事）
    const bool bIdleOld = AppSettings::idleLogoutEnabled();
    const int nIdleOld = AppSettings::idleLogoutMinutes();
    if (bIdleOld != m_pChkIdle->isChecked()) {
        foundation::Audit::record(QStringLiteral("设置/闲置退回操作员"), bIdleOld ? QStringLiteral("开") : QStringLiteral("关"),
                                  m_pChkIdle->isChecked() ? QStringLiteral("开") : QStringLiteral("关"));
    }
    if (m_pChkIdle->isChecked() && nIdleOld != m_pSpinIdle->value()) {
        foundation::Audit::record(QStringLiteral("设置/闲置分钟"), QString::number(nIdleOld), QString::number(m_pSpinIdle->value()));
    }
    // 20260929 ZJH P6a：界面语言改了才记审计、才写；重启生效（对话框不换本次运行的语言）
    const QString strLangOld = i18n::normalized(AppSettings::language());
    const QString strLangNew = m_pComboLang->currentData().toString();
    if (strLangOld != strLangNew) {
        foundation::Audit::record(QStringLiteral("设置/界面语言"), i18n::languageName(strLangOld), i18n::languageName(strLangNew));
        AppSettings::setLanguage(strLangNew);
    }
    AppSettings::setIdleLogoutEnabled(m_pChkIdle->isChecked());
    AppSettings::setIdleLogoutMinutes(m_pSpinIdle->value());
    AppSettings::setAutoStart(m_pChkAutoStart->isChecked());   // 20260909 ZJH 只在「确定」时落盘，取消不写
    AppSettings::setAutoRunOnChange(m_pChkAutoRun->isChecked());
    QDialog::accept();
}
}
