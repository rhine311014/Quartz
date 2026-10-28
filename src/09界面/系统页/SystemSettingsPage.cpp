// 20261027 ZJH P2-h2 系统设置页（见头文件）
#include "SystemSettingsPage.h"
#include "AppSettings.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：改设置记审计
#include "PermGuard.h"   // 20261027 ZJH 评审 1：写之前再核「系统设置」能力
#include "I18n.h"    // 20260929 ZJH P6a：界面语言（认得的语言、下拉里的名字）
#include "StorageSettingsPanel.h"
#include "IconNames.h"   // 20261028 ZJH P3-b：返回按钮的图标名
#include "Icons.h"       // 20261028 ZJH P3-b：themedIcon
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：说明收进 ⓘ（InfoTip / withInfoTip）
#include "UserManagerPanel.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>   // 20260916 ZJH M8-T5：打开诊断包所在文件夹
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>   // 20260925 ZJH B6：闲置分钟数
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>   // 20260929 ZJH P6a：std::max

namespace quartz::ui {

namespace {
QString onOff(bool b) { return b ? QStringLiteral("开") : QStringLiteral("关"); }   // 20261027 ZJH 审计值照旧中文（i18n: skip）
}

// ============================== 常规 ==============================

GeneralSettingsPanel::GeneralSettingsPanel(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("generalSettingsPanel"));
    auto* pLayout = new QVBoxLayout(this);
    // 20260925 ZJH A8：**说明直接摆在每一项下面，并逐项写明什么时候生效**。原先说明只藏在悬停提示里，
    // 底部一句「改动下次启动生效」管所有项——对「改参自动重跑」是错的（它每次改参都现读，当场就生效）。
    // 次要色小字：是说明，不是另一个选项
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：逐项的说明（连同生效时机）收进紧跟在这一项后面的 ⓘ——悬停 / 点按出原句（原字原样 tr），
    // 页面不再一项一段常驻小字。原来的「缩过勾选框那一格」留边与换主题重新上色随说明标签一起去掉（ⓘ 自己跟主题）
    m_pChkAutoStart = new QCheckBox(tr("启动后自动运行工位"), this);
    // 20261028 ZJH P3-h：一行 = 勾选框 + ⓘ（说明原样）
    pLayout->addWidget(withInfoTip(m_pChkAutoStart, tr("勾选：程序启动即装配并启动全部工位（无人值守产线用）；不勾选：启动后停在「已停止」，"
                                                       "由顶栏「启动」手动开始（调试期用）。下次启动生效，本次运行不受影响。"), this));
    // 20260914 ZJH M1-T4（D3）：缺省开。关它的场景是大图 + 慢算子，每敲一个数字就跑一遍会卡手
    // 20260925 ZJH A8：主窗口试跑之后改参也会自动重跑（FlowEditController::scheduleAutoRun），名字跟着改
    m_pChkAutoRun = new QCheckBox(tr("改参数后自动重跑这个节点"), this);
    // 20261028 ZJH P3-h：一行 = 勾选框 + ⓘ（说明原样）
    pLayout->addWidget(withInfoTip(m_pChkAutoRun, tr("勾选：节点设置窗口里、以及主窗口试跑之后，改一个参数停手 0.3 秒就自动重跑这个节点，"
                                                     "图上立刻看到效果；不勾选：改完手动点运行（大图或慢算子时用）。立即生效。"), this));
    // 20260925 ZJH B6：闲置自动退回操作员。Ruling B6：缺省关——开了会误伤盯着实时画面调机的工程师；开了缺省 15 分钟
    {
        auto* pRowIdle = new QHBoxLayout;
        m_pChkIdle = new QCheckBox(tr("无人操作时自动退回操作员，闲置"), this);
        m_pSpinIdle = new QSpinBox(this);
        m_pSpinIdle->setRange(1, 240);   // 与 AppSettings::idleLogoutMinutes 的钳位一致
        m_pSpinIdle->setSuffix(tr(" 分钟"));
        m_pSpinIdle->setKeyboardTracking(false);   // 20261027 ZJH 打「15」不会先按「1」生效一次
        m_pSpinIdle->setFocusPolicy(Qt::StrongFocus);   // 20261027 ZJH 评审 2：滚轮不给焦点（扫过不改：见下面的去抖只在有焦点时起）
        pRowIdle->addWidget(m_pChkIdle);
        pRowIdle->addWidget(m_pSpinIdle);
        // 20261028 ZJH P3-h：说明收进 ⓘ，紧跟在「闲置 N 分钟」这句话后面（勾选框的字与分钟数连起来才是这一项）
        pRowIdle->addWidget(new InfoTip(tr("勾选：工程师或管理员登录后，整台电脑超过这么久没有键盘鼠标输入，就退回操作员——"
                                           "离开调机态，节点设置窗口里没点「确定」的改动按「取消」退回。到点前 30 秒底栏先提示，动一下即取消。"
                                           "盯着实时画面调机、长时间不碰键鼠的现场别勾，或把时间放长。立即生效。"), this), 0, Qt::AlignVCenter);
        pRowIdle->addStretch(1);
        pLayout->addLayout(pRowIdle);
    }
    // 20260929 ZJH P6a（设计 P6，裁定 P6-b）：界面语言——重启生效。下拉里每种语言用它自己的写法（「中文」「English」），切到哪种都认得出来
    {
        auto* pRowLang = new QHBoxLayout;
        pRowLang->addWidget(new QLabel(tr("界面语言"), this));
        // 20261028 ZJH P3-h：说明收进字段名「界面语言」后面的 ⓘ（原字原样）
        pRowLang->addWidget(new InfoTip(tr("界面文字用哪种语言。重启 Quartz 后生效，本次运行不变；日志、审计与导出的记录不随语言变。"), this), 0, Qt::AlignVCenter);
        m_pComboLang = new QComboBox(this);
        for (const QString& strCode : i18n::languageCodes()) m_pComboLang->addItem(i18n::languageName(strCode), strCode);
        pRowLang->addWidget(m_pComboLang);
        pRowLang->addStretch(1);
        pLayout->addLayout(pRowLang);
    }
    m_pNote = new QLabel(this);
    m_pNote->setObjectName(QStringLiteral("generalNote"));
    m_pNote->setTextFormat(Qt::PlainText);
    m_pNote->setWordWrap(true);
    pLayout->addWidget(m_pNote);
    pLayout->addStretch(1);

    // 20261027 ZJH P2-h2：改一项就写、记审计（原来点「确定」才写，从 A 到 B 的审计照旧）
    connect(m_pChkAutoStart, &QCheckBox::toggled, this, [this](bool bOn) {
        if (m_bFilling || bOn == AppSettings::autoStart() || !mayWrite()) return;
        foundation::Audit::record(QStringLiteral("设置/启动后自动运行"), onOff(!bOn), onOff(bOn));
        AppSettings::setAutoStart(bOn);
        setNote(tr("已保存：下次启动生效"));
    });
    connect(m_pChkAutoRun, &QCheckBox::toggled, this, [this](bool bOn) {
        if (m_bFilling || bOn == AppSettings::autoRunOnChange() || !mayWrite()) return;
        foundation::Audit::record(QStringLiteral("设置/改参自动运行到此"), onOff(!bOn), onOff(bOn));
        AppSettings::setAutoRunOnChange(bOn);
        setNote(tr("已生效"));
    });
    connect(m_pChkIdle, &QCheckBox::toggled, this, [this](bool bOn) {
        m_pSpinIdle->setEnabled(bOn);   // 关着时分钟数没有意义，置灰
        if (m_bFilling || bOn == AppSettings::idleLogoutEnabled() || !mayWrite()) return;
        foundation::Audit::record(QStringLiteral("设置/闲置退回操作员"), onOff(!bOn), onOff(bOn));
        AppSettings::setIdleLogoutEnabled(bOn);
        setNote(tr("已生效"));
    });
    // 20261027 ZJH 评审 2：箭头连按每步都发改动——停手 0.4 s 写一次（回车 / 离开当场写），一次连按一条审计
    m_pIdleTimer = new QTimer(this);
    m_pIdleTimer->setSingleShot(true);
    m_pIdleTimer->setInterval(400);
    connect(m_pIdleTimer, &QTimer::timeout, this, &GeneralSettingsPanel::commitIdleMinutes);
    connect(m_pSpinIdle, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
        if (!m_bFilling) m_pIdleTimer->start();
    });
    connect(m_pSpinIdle, &QSpinBox::editingFinished, this, [this] {
        if (!m_pIdleTimer->isActive()) return;
        m_pIdleTimer->stop();
        commitIdleMinutes();
    });
    m_pSpinIdle->installEventFilter(this);
    connect(m_pComboLang, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        const QString strOld = i18n::normalized(AppSettings::language());
        const QString strNew = m_pComboLang->currentData().toString();
        if (m_bFilling || strOld == strNew || !mayWrite()) return;
        foundation::Audit::record(QStringLiteral("设置/界面语言"), i18n::languageName(strOld), i18n::languageName(strNew));
        AppSettings::setLanguage(strNew);
        setNote(tr("已保存：重启 Quartz 后界面换成「%1」").arg(i18n::languageName(strNew)));
    });
    m_pComboLang->setFocusPolicy(Qt::StrongFocus);   // 20261027 ZJH 评审 2：滚轮扫过不改语言
    m_pComboLang->installEventFilter(this);
    // 20261028 ZJH P3-h：原来这里订阅 Theme::changed 给常驻说明字重新上色（20261027 ZJH 评审 3：常驻页要跟主题）——说明收进 ⓘ 后没有要上色的字了，ⓘ 自己跟主题
    reload();
}

bool GeneralSettingsPanel::eventFilter(QObject* pObj, QEvent* pEvent) {
    // 20261027 ZJH 评审 2：没拿焦点的数字框 / 下拉不吃滚轮（鼠标在页上滚过不改值）
    if (pEvent->type() == QEvent::Wheel) {
        if (auto* pW = qobject_cast<QWidget*>(pObj); pW && !pW->hasFocus()) {
            pEvent->ignore();
            return true;
        }
    }
    return QWidget::eventFilter(pObj, pEvent);
}

bool GeneralSettingsPanel::mayWrite() {
    if (PermGuard::instance().can(Capability::SystemSettings)) return true;
    reload();   // 20261027 ZJH 评审 1：换成了没有设置权限的人（闲置退回、注销那一拍）：回显当前值、不写
    return false;
}

void GeneralSettingsPanel::commitIdleMinutes() {
    const int nOld = AppSettings::idleLogoutMinutes();
    const int nMinutes = m_pSpinIdle->value();
    if (m_bFilling || nMinutes == nOld || !mayWrite()) return;
    foundation::Audit::record(QStringLiteral("设置/闲置分钟"), QString::number(nOld), QString::number(nMinutes));
    AppSettings::setIdleLogoutMinutes(nMinutes);
    setNote(tr("已生效"));
}

void GeneralSettingsPanel::discardPending() {
    if (m_pIdleTimer) m_pIdleTimer->stop();   // 20261027 ZJH 排着的闲置分钟不写
    reload();                                  // 20261027 ZJH 界面回当前值
}

void GeneralSettingsPanel::reload() {
    if (m_pIdleTimer) m_pIdleTimer->stop();   // 20261027 ZJH 回显：排着的作废
    m_bFilling = true;   // 20261027 ZJH 回显：不算改动
    m_pChkAutoStart->setChecked(AppSettings::autoStart());
    m_pChkAutoRun->setChecked(AppSettings::autoRunOnChange());
    m_pChkIdle->setChecked(AppSettings::idleLogoutEnabled());
    m_pSpinIdle->setValue(AppSettings::idleLogoutMinutes());
    m_pSpinIdle->setEnabled(m_pChkIdle->isChecked());
    m_pComboLang->setCurrentIndex(std::max(0, m_pComboLang->findData(i18n::normalized(AppSettings::language()))));   // 回显当前设置
    m_bFilling = false;
    setNote(QString());
}

QString GeneralSettingsPanel::note() const { return m_pNote->text(); }

void GeneralSettingsPanel::setNote(const QString& strText) {
    m_pNote->setText(strText);
    m_pNote->setVisible(!strText.isEmpty());
}

// ============================== 页 ==============================

SystemSettingsPage::SystemSettingsPage(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("systemSettingsPage"));
    auto* pRoot = new QVBoxLayout(this);
    // ---- 顶上一行：‹ 返回 + 标题 ----
    auto* pTop = new QHBoxLayout();
    m_pBtnBack = new QPushButton(tr("返回"), this);                               // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("settingsBack"));
    auto* pTitle = new QLabel(tr("系统设置"), this);
    QFont fTitle = pTitle->font();
    fTitle.setBold(true);
    pTitle->setFont(fTitle);
    pTop->addWidget(m_pBtnBack);
    pTop->addWidget(pTitle);
    // 20261027 ZJH 评审（次要）/ 裁定 h-8：系统设置是整机的、改了就生效、记审计，不进调机的撤销栈——顶上说一句
    // 20261028 ZJH P3-h：这句收进标题「系统设置」后面的 ⓘ（原字原样），顶行不再常驻一段说明
    auto* pUndoTip = new InfoTip(tr("改了就生效、记进审计；系统设置不进调机的撤销（Ctrl+Z 撤的是方案 / 配方的改动），要回去就改回去"), this);
    pTop->addWidget(pUndoTip);   // 20261028 ZJH 紧跟标题
    pTop->addStretch(1);         // 20261028 ZJH 余宽放右边（原来由说明标签吃掉）
    pRoot->addLayout(pTop);
    connect(m_pBtnBack, &QPushButton::clicked, this, &SystemSettingsPage::backRequested);

    auto* pBody = new QHBoxLayout();
    // ---- 左栏：分节 ----
    m_pNav = new QListWidget(this);
    m_pNav->setObjectName(QStringLiteral("settingsNav"));
    m_pNav->addItems({tr("常规"), tr("存储与存图"), tr("用户"), tr("日志与诊断")});   // 行号 = Section
    m_pNav->setFixedWidth(160);
    pBody->addWidget(m_pNav);
    // ---- 右边：这一节 ----
    m_pStack = new QStackedWidget(this);
    m_pGeneral = new GeneralSettingsPanel(m_pStack);
    m_pStorage = new StorageSettingsPanel(m_pStack);
    m_pUsers = new UserManagerPanel(m_pStack);
    // 20260916 ZJH M8-T5（O-15）：日志查看 + 诊断包一键导出。导出结果就地显示路径，再给一颗「打开文件夹」——
    // 现场把那个 zip 发给我们就够了，不用他翻目录。20261027 ZJH 原来「查看日志…」又开一个框，现在日志就摆在这一节
    auto* pLogPage = new QWidget(m_pStack);
    {
        auto* pV = new QVBoxLayout(pLogPage);
        m_pLogs = new LogPanel(pLogPage);
        pV->addWidget(m_pLogs, 1);
        auto* pRowDiag = new QHBoxLayout;
        m_pBtnDiag = new QPushButton(tr("导出诊断包…"), pLogPage);
        m_pBtnDiag->setObjectName(QStringLiteral("settingsDiag"));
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
        m_pBtnOpenDiag = new QPushButton(tr("打开文件夹"), pLogPage);
        m_pBtnOpenDiag->hide();
        connect(m_pBtnOpenDiag, &QPushButton::clicked, this, [this] {
            if (m_strDiagPath.isEmpty()) return;
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_strDiagPath).absolutePath()));
        });
        pRowDiag->addWidget(m_pBtnDiag);
        pRowDiag->addWidget(m_pBtnOpenDiag);
        pRowDiag->addStretch(1);
        pV->addLayout(pRowDiag);
        m_pDiagResult = new QLabel(pLogPage);
        m_pDiagResult->setTextFormat(Qt::PlainText);
        m_pDiagResult->setWordWrap(true);
        m_pDiagResult->setTextInteractionFlags(Qt::TextSelectableByMouse);
        pV->addWidget(m_pDiagResult);
    }
    m_pStack->addWidget(m_pGeneral);   // 0 常规
    m_pStack->addWidget(m_pStorage);   // 1 存储与存图
    m_pStack->addWidget(m_pUsers);     // 2 用户
    m_pStack->addWidget(pLogPage);     // 3 日志与诊断
    pBody->addWidget(m_pStack, 1);
    pRoot->addLayout(pBody, 1);
    connect(m_pNav, &QListWidget::currentRowChanged, m_pStack, [this](int nRow) {
        if (nRow >= 0) m_pStack->setCurrentIndex(nRow);
    });
    syncNav();
    m_pNav->setCurrentRow(0);
}

void SystemSettingsPage::syncNav() {
    m_pNav->item(static_cast<int>(Section::Storage))->setHidden(!m_bStorageOn);
    m_pNav->item(static_cast<int>(Section::Users))->setHidden(!m_pUsers->hasStore());
}

bool SystemSettingsPage::sectionAvailable(Section eSection) const {
    const QListWidgetItem* pItem = m_pNav->item(static_cast<int>(eSection));
    return pItem && !pItem->isHidden();
}

void SystemSettingsPage::setStorageAvailable(bool bOn) {
    m_bStorageOn = bOn;
    syncNav();
}

void SystemSettingsPage::setLogSnapshotFn(LogPanel::SnapshotFn fn) { m_pLogs->setSnapshotFn(std::move(fn)); }

void SystemSettingsPage::setDiagExportFn(std::function<QString(QString*)> fn) {
    m_fnDiag = std::move(fn);
    m_pBtnDiag->setVisible(m_fnDiag != nullptr);
}

QString SystemSettingsPage::diagResult() const { return m_pDiagResult->text(); }

void SystemSettingsPage::activate(Section eSection) {
    syncNav();
    m_pGeneral->reload();
    if (m_bStorageOn) m_pStorage->reload();   // 20261027 ZJH 按此刻生效的配置（底栏「存图」格与这里改的是同一份）
    m_pUsers->reload();
    showSection(eSection);   // 20261027 ZJH 日志不在这里刷：露面时它自己刷（评审：最多 5000 行，别刷两遍）
}

void SystemSettingsPage::discardPending() {
    m_pGeneral->discardPending();
    if (m_bStorageOn) m_pStorage->discardPending();
}

void SystemSettingsPage::showSection(Section eSection) {
    m_pNav->setCurrentRow(sectionAvailable(eSection) ? static_cast<int>(eSection) : static_cast<int>(Section::General));   // 20261027 ZJH 那一节没接上：停常规
}

SystemSettingsPage::Section SystemSettingsPage::section() const { return static_cast<Section>(m_pStack->currentIndex()); }

void SystemSettingsPage::refreshAccess() { m_pUsers->refreshAccess(); }

}
