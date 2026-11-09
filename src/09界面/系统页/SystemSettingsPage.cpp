// 20261027 ZJH P2-h2 系统设置页（见头文件）
#include "SystemSettingsPage.h"
#include "AppSettings.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：改设置记审计
#include "CpkShifts.h"   // 20261109 ZJH CPK 统计 P3：班次表的解析、校验、缺省两班
#include "UiMetrics.h"   // 20261109 ZJH CPK 统计 P3：班次行的间隔取刻度令牌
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
#include <QLineEdit>   // 20261109 ZJH CPK 统计 P3：班次名
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>   // 20260925 ZJH B6：闲置分钟数
#include <QStackedWidget>
#include <QTimeEdit>   // 20261109 ZJH CPK 统计 P3：班次起止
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
    setObjectName(QStringLiteral("generalSettingsPanel"));  // 20261031 ZJH 对象名，给样式表和用例认
    auto* pLayout = new QVBoxLayout(this);                  // 20261031 ZJH 整节竖排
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
        auto* pRowIdle = new QHBoxLayout;  // 20261031 ZJH 闲置一项横排：勾选框、分钟数、说明
        m_pChkIdle = new QCheckBox(tr("无人操作时自动退回操作员，闲置"), this);  // 20261031 ZJH 闲置退回操作员的勾选框
        m_pSpinIdle = new QSpinBox(this);  // 20261031 ZJH 闲置分钟数字框
        m_pSpinIdle->setRange(1, 240);   // 与 AppSettings::idleLogoutMinutes 的钳位一致
        m_pSpinIdle->setSuffix(tr(" 分钟"));         // 20261031 ZJH 数字后缀
        m_pSpinIdle->setKeyboardTracking(false);   // 20261027 ZJH 打「15」不会先按「1」生效一次
        m_pSpinIdle->setFocusPolicy(Qt::StrongFocus);   // 20261027 ZJH 评审 2：滚轮不给焦点（扫过不改：见下面的去抖只在有焦点时起）
        pRowIdle->addWidget(m_pChkIdle);                // 20261031 ZJH 勾选框在前
        pRowIdle->addWidget(m_pSpinIdle);               // 20261031 ZJH 分钟数紧跟其后
        // 20261028 ZJH P3-h：说明收进 ⓘ，紧跟在「闲置 N 分钟」这句话后面（勾选框的字与分钟数连起来才是这一项）
        pRowIdle->addWidget(new InfoTip(tr("勾选：工程师或管理员登录后，整台电脑超过这么久没有键盘鼠标输入，就退回操作员——"
                                           "离开调机态，节点设置窗口里没点「确定」的改动按「取消」退回。到点前 30 秒底栏先提示，动一下即取消。"
                                           "盯着实时画面调机、长时间不碰键鼠的现场别勾，或把时间放长。立即生效。"), this), 0, Qt::AlignVCenter);
        pRowIdle->addStretch(1);  // 20261031 ZJH 余宽推到右边
        pLayout->addLayout(pRowIdle);  // 20261031 ZJH 闲置一行放进整节
    }
    // 20260929 ZJH P6a（设计 P6，裁定 P6-b）：界面语言——重启生效。下拉里每种语言用它自己的写法（「中文」「English」），切到哪种都认得出来
    {
        auto* pRowLang = new QHBoxLayout;  // 20261031 ZJH 语言一项横排：字段名、说明、下拉
        pRowLang->addWidget(new QLabel(tr("界面语言"), this));  // 20261031 ZJH 字段名
        // 20261028 ZJH P3-h：说明收进字段名「界面语言」后面的 ⓘ（原字原样）
        pRowLang->addWidget(new InfoTip(tr("界面文字用哪种语言。重启 Quartz 后生效，本次运行不变；日志、审计与导出的记录不随语言变。"), this), 0, Qt::AlignVCenter);
        m_pComboLang = new QComboBox(this);                 // 20261031 ZJH 语言下拉
        // 20261031 ZJH 每种认得的语言一项，显示它自己的写法，数据存语言代码
        for (const QString& strCode : i18n::languageCodes()) m_pComboLang->addItem(i18n::languageName(strCode), strCode);
        pRowLang->addWidget(m_pComboLang);                  // 20261031 ZJH 下拉放在说明后面
        pRowLang->addStretch(1);  // 20261031 ZJH 余宽推到右边
        pLayout->addLayout(pRowLang);                       // 20261031 ZJH 语言一行放进整节
    }
    // 20261109 ZJH CPK 统计 P3（设计 docs/superpowers/specs/2026-11-09-quartz-cpk-design.md §5「班次」）：一到三班，每班名字 + 起止（可跨零点）。
    // 机台级（AppSettings stats/shifts），不随方案 / 配方走；改了就生效、记审计——同本节其余各项，不进调机的撤销（要回去就改回去）
    {
        auto* pRowCount = new QHBoxLayout;                                     // 20261109 ZJH 「班次 ⓘ  N 班」一行
        pRowCount->addWidget(new QLabel(tr("班次"), this));                   // 20261109 ZJH 字段名
        // 20261109 ZJH 说明收进 ⓘ（原字原样）
        pRowCount->addWidget(new InfoTip(tr("统计页与右栏 CPK 页签的「本班」、统计页按班筛都按这里分。一到三班；止早于起 = 跨零点到次日（如夜班 20:00–08:00）；"
                                            "班与班不能重叠，可以留空档。这是这台机器的设置，不随方案 / 配方走；改了就生效、记审计，要回去就改回去。"), this), 0, Qt::AlignVCenter);
        m_pSpinShifts = new QSpinBox(this);                                    // 20261109 ZJH 几班
        m_pSpinShifts->setObjectName(QStringLiteral("shiftCount"));            // 20261109 ZJH 用例按名字找
        m_pSpinShifts->setRange(1, kCpkMaxShifts);                             // 20261109 ZJH 一到三班
        m_pSpinShifts->setSuffix(tr(" 班"));                                   // 20261109 ZJH 单位
        m_pSpinShifts->setKeyboardTracking(false);                             // 20261109 ZJH 敲完才算
        m_pSpinShifts->setFocusPolicy(Qt::StrongFocus);                        // 20261109 ZJH 滚轮扫过不改（同闲置分钟）
        m_pSpinShifts->installEventFilter(this);                               // 20261109 ZJH 没焦点不吃滚轮
        pRowCount->addWidget(m_pSpinShifts);                                   // 20261109 ZJH 放在说明后面
        pRowCount->addStretch(1);                                              // 20261109 ZJH 余宽推到右边
        pLayout->addLayout(pRowCount);                                         // 20261109 ZJH 放进整节
        for (int i = 0; i < kCpkMaxShifts; ++i) {                              // 20261109 ZJH 每班一行
            auto* pRow = new QWidget(this);                                    // 20261109 ZJH 这一行（按几班露 / 藏）
            auto* pRowL = new QHBoxLayout(pRow);                               // 20261109 ZJH 横排：名字、起、到、止
            pRowL->setContentsMargins(0, 0, 0, 0);                             // 20261109 ZJH 不留边
            pRowL->setSpacing(uiTokens().nSpace1);                             // 20261109 ZJH 控件之间 4
            auto* pName = new QLineEdit(pRow);                                 // 20261109 ZJH 名字
            pName->setObjectName(QStringLiteral("shiftName%1").arg(i));        // 20261109 ZJH 用例按名字找
            pName->setPlaceholderText(tr("班次名"));                           // 20261109 ZJH 空着时的提示
            pName->setMaxLength(16);                                           // 20261109 ZJH 名字不长（下拉、说明行里要放得下）
            auto* pStart = new QTimeEdit(pRow);                                // 20261109 ZJH 起
            auto* pEnd = new QTimeEdit(pRow);                                  // 20261109 ZJH 止
            for (QTimeEdit* pTime : {pStart, pEnd}) {                          // 20261109 ZJH 两个框同样设
                pTime->setDisplayFormat(QStringLiteral("HH:mm"));              // 20261109 ZJH 到分钟
                pTime->setKeyboardTracking(false);                             // 20261109 ZJH 敲完才算（敲一位数不写设置）
                pTime->setFocusPolicy(Qt::StrongFocus);                        // 20261109 ZJH 滚轮扫过不改
                pTime->installEventFilter(this);                               // 20261109 ZJH 没焦点不吃滚轮
                // 20261109 ZJH 起止改了：交（回显中不算）
                connect(pTime, &QTimeEdit::timeChanged, this, [this](QTime) { commitShifts(); });
            }
            connect(pName, &QLineEdit::editingFinished, this, &GeneralSettingsPanel::commitShifts);   // 20261109 ZJH 名字敲完：交
            pRowL->addWidget(pName);                                           // 20261109 ZJH 名字
            pRowL->addWidget(pStart);                                          // 20261109 ZJH 起
            pRowL->addWidget(new QLabel(tr("到"), pRow));                      // 20261109 ZJH 「到」
            pRowL->addWidget(pEnd);                                            // 20261109 ZJH 止
            pRowL->addStretch(1);                                              // 20261109 ZJH 余宽推到右边
            pLayout->addWidget(pRow);                                          // 20261109 ZJH 放进整节
            m_arrShiftRow[i] = pRow;                                           // 20261109 ZJH 记下
            m_arrShiftName[i] = pName;                                         // 20261109 ZJH 记下
            m_arrShiftStart[i] = pStart;                                       // 20261109 ZJH 记下
            m_arrShiftEnd[i] = pEnd;                                           // 20261109 ZJH 记下
        }
        // 20261109 ZJH 几班改了：露 / 藏行、交（多出来那一班要先填好才合法，结果行说差什么）
        connect(m_pSpinShifts, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
            syncShiftRows();   // 20261109 ZJH 露 / 藏
            commitShifts();    // 20261109 ZJH 交
        });
    }
    m_pNote = new QLabel(this);   // 20261031 ZJH 结果行
    m_pNote->setObjectName(QStringLiteral("generalNote"));  // 20261031 ZJH 对象名，给用例认
    m_pNote->setTextFormat(Qt::PlainText);                  // 20261031 ZJH 纯文本，不解释富文本
    m_pNote->setWordWrap(true);   // 20261031 ZJH 字多时允许折行
    pLayout->addWidget(m_pNote);  // 20261031 ZJH 结果行放在各项下面
    pLayout->addStretch(1);       // 20261031 ZJH 余高推到底部

    // 20261027 ZJH P2-h2：改一项就写、记审计（原来点「确定」才写，从 A 到 B 的审计照旧）
    connect(m_pChkAutoStart, &QCheckBox::toggled, this, [this](bool bOn) {
        if (m_bFilling || bOn == AppSettings::autoStart() || !mayWrite()) return;  // 20261031 ZJH 回显中、值没变或没有权限时不写
        // 20261031 ZJH 记审计：从原值到新值
        foundation::Audit::record(QStringLiteral("设置/启动后自动运行"), onOff(!bOn), onOff(bOn));
        AppSettings::setAutoStart(bOn);  // 20261031 ZJH 写设置
        setNote(tr("已保存：下次启动生效"));       // 20261031 ZJH 下次启动才生效
    });
    // 20261031 ZJH 勾「改参后自动重跑」：改了就写设置并记审计
    connect(m_pChkAutoRun, &QCheckBox::toggled, this, [this](bool bOn) {
        if (m_bFilling || bOn == AppSettings::autoRunOnChange() || !mayWrite()) return;  // 20261031 ZJH 回显中、值没变或没有权限时不写
        // 20261031 ZJH 记审计：从原值到新值
        foundation::Audit::record(QStringLiteral("设置/改参自动运行到此"), onOff(!bOn), onOff(bOn));
        AppSettings::setAutoRunOnChange(bOn);  // 20261031 ZJH 写设置，每次改参现读，当场生效
        setNote(tr("已生效"));                    // 20261031 ZJH 告诉用户已生效
    });
    // 20261031 ZJH 勾「闲置退回操作员」：分钟数跟着可用与否，改了就写设置并记审计
    connect(m_pChkIdle, &QCheckBox::toggled, this, [this](bool bOn) {
        m_pSpinIdle->setEnabled(bOn);   // 关着时分钟数没有意义，置灰
        if (m_bFilling || bOn == AppSettings::idleLogoutEnabled() || !mayWrite()) return;  // 20261031 ZJH 回显中、值没变或没有权限时不写
        // 20261031 ZJH 记审计：从原值到新值
        foundation::Audit::record(QStringLiteral("设置/闲置退回操作员"), onOff(!bOn), onOff(bOn));
        AppSettings::setIdleLogoutEnabled(bOn);  // 20261031 ZJH 写设置
        setNote(tr("已生效"));                      // 20261031 ZJH 告诉用户已生效
    });
    // 20261027 ZJH 评审 2：箭头连按每步都发改动——停手 0.4 s 写一次（回车 / 离开当场写），一次连按一条审计
    m_pIdleTimer = new QTimer(this);
    m_pIdleTimer->setSingleShot(true);  // 20261031 ZJH 只响一次
    m_pIdleTimer->setInterval(400);     // 20261031 ZJH 停手 400 ms 才交
    connect(m_pIdleTimer, &QTimer::timeout, this, &GeneralSettingsPanel::commitIdleMinutes);  // 20261031 ZJH 到点交闲置分钟
    // 20261031 ZJH 分钟数一变就重新计时，回显时不算
    connect(m_pSpinIdle, qOverload<int>(&QSpinBox::valueChanged), this, [this] {
        if (!m_bFilling) m_pIdleTimer->start();  // 20261031 ZJH 不是回显才开始计时
    });
    // 20261031 ZJH 回车或离开数字框：还有排着的就当场交
    connect(m_pSpinIdle, &QSpinBox::editingFinished, this, [this] {
        if (!m_pIdleTimer->isActive()) return;   // 20261031 ZJH 没有排着的改动就不交
        m_pIdleTimer->stop();                    // 20261031 ZJH 停掉计时，免得再交一次
        commitIdleMinutes();                     // 20261031 ZJH 当场交
    });
    m_pSpinIdle->installEventFilter(this);       // 20261031 ZJH 滚轮过滤：没焦点时不吃滚轮
    // 20261031 ZJH 换界面语言：改了就写设置并记审计，重启后生效
    connect(m_pComboLang, qOverload<int>(&QComboBox::currentIndexChanged), this, [this] {
        const QString strOld = i18n::normalized(AppSettings::language());  // 20261031 ZJH 设置里原来的语言，规整成认得的代码
        const QString strNew = m_pComboLang->currentData().toString();     // 20261031 ZJH 下拉新选的语言代码
        if (m_bFilling || strOld == strNew || !mayWrite()) return;         // 20261031 ZJH 回显中、值没变或没有权限时不写
        // 20261031 ZJH 记审计：从原语言名到新语言名
        foundation::Audit::record(QStringLiteral("设置/界面语言"), i18n::languageName(strOld), i18n::languageName(strNew));
        AppSettings::setLanguage(strNew);            // 20261031 ZJH 写设置
        setNote(tr("已保存：重启 Quartz 后界面换成「%1」").arg(i18n::languageName(strNew)));  // 20261031 ZJH 告诉用户重启后生效
    });
    m_pComboLang->setFocusPolicy(Qt::StrongFocus);   // 20261027 ZJH 评审 2：滚轮扫过不改语言
    m_pComboLang->installEventFilter(this);          // 20261031 ZJH 滚轮过滤：没焦点时不吃滚轮
    // 20261028 ZJH P3-h：原来这里订阅 Theme::changed 给常驻说明字重新上色（20261027 ZJH 评审 3：常驻页要跟主题）——说明收进 ⓘ 后没有要上色的字了，ⓘ 自己跟主题
    reload();
}

// 20261031 ZJH 事件过滤：没拿焦点的数字框和下拉不吃滚轮
bool GeneralSettingsPanel::eventFilter(QObject* pObj, QEvent* pEvent) {
    // 20261027 ZJH 评审 2：没拿焦点的数字框 / 下拉不吃滚轮（鼠标在页上滚过不改值）
    if (pEvent->type() == QEvent::Wheel) {  // 20261031 ZJH 只管滚轮事件
        if (auto* pW = qobject_cast<QWidget*>(pObj); pW && !pW->hasFocus()) {  // 20261031 ZJH 被滚的是没拿焦点的控件
            pEvent->ignore();               // 20261031 ZJH 不改值，交给外层滚动
            return true;                    // 20261031 ZJH 不交给控件本身，未接受的滚轮往父控件传
        }
    }
    return QWidget::eventFilter(pObj, pEvent);  // 20261031 ZJH 其余事件照常处理
}

// 20261031 ZJH 写之前再核一次「系统设置」能力，没有就回显当前值并返回假
bool GeneralSettingsPanel::mayWrite() {
    if (PermGuard::instance().can(Capability::SystemSettings)) return true;  // 20261031 ZJH 有权限就可以写
    reload();   // 20261027 ZJH 评审 1：换成了没有设置权限的人（闲置退回、注销那一拍）：回显当前值、不写
    return false;  // 20261031 ZJH 没有权限，不写
}

// 20261031 ZJH 交闲置分钟：值变了且有权限才写设置并记审计
void GeneralSettingsPanel::commitIdleMinutes() {
    const int nOld = AppSettings::idleLogoutMinutes();  // 20261031 ZJH 设置里原来的分钟数
    const int nMinutes = m_pSpinIdle->value();          // 20261031 ZJH 数字框里的新分钟数
    if (m_bFilling || nMinutes == nOld || !mayWrite()) return;  // 20261031 ZJH 回显中、值没变或没有权限时不写
    // 20261031 ZJH 记审计：从原分钟数到新分钟数
    foundation::Audit::record(QStringLiteral("设置/闲置分钟"), QString::number(nOld), QString::number(nMinutes));
    AppSettings::setIdleLogoutMinutes(nMinutes);                // 20261031 ZJH 写设置
    setNote(tr("已生效"));  // 20261031 ZJH 告诉用户已生效
}

// 20261031 ZJH 页被收起时调：排着的改动作废，界面回当前值
void GeneralSettingsPanel::discardPending() {
    if (m_pIdleTimer) m_pIdleTimer->stop();   // 20261027 ZJH 排着的闲置分钟不写
    reload();                                  // 20261027 ZJH 界面回当前值
}

// 20261031 ZJH 回显当前设置，不记审计、不写
void GeneralSettingsPanel::reload() {
    if (m_pIdleTimer) m_pIdleTimer->stop();   // 20261027 ZJH 回显：排着的作废
    m_bFilling = true;   // 20261027 ZJH 回显：不算改动
    m_pChkAutoStart->setChecked(AppSettings::autoStart());  // 20261031 ZJH 启动后自动运行
    m_pChkAutoRun->setChecked(AppSettings::autoRunOnChange());  // 20261031 ZJH 改参后自动重跑
    m_pChkIdle->setChecked(AppSettings::idleLogoutEnabled());   // 20261031 ZJH 闲置退回操作员
    m_pSpinIdle->setValue(AppSettings::idleLogoutMinutes());    // 20261031 ZJH 闲置分钟数
    m_pSpinIdle->setEnabled(m_pChkIdle->isChecked());           // 20261031 ZJH 勾选框关着时分钟数置灰
    m_pComboLang->setCurrentIndex(std::max(0, m_pComboLang->findData(i18n::normalized(AppSettings::language()))));   // 回显当前设置
    // 20261109 ZJH CPK 统计 P3：班次按设置回显（没设过 / 读坏了 = 缺省两班）；没露的那几行预填「第 N 班」，多加一班时只要改时刻
    const CpkShiftTable shifts = cpkShiftsFromJson(AppSettings::shiftsJson());   // 20261109 ZJH 此刻生效的班次表
    m_pSpinShifts->setValue(static_cast<int>(shifts.size()));                   // 20261109 ZJH 几班
    for (int i = 0; i < kCpkMaxShifts; ++i) {                                   // 20261109 ZJH 逐行
        const bool bUsed = i < shifts.size();                                   // 20261109 ZJH 这一行有没有班
        const CpkShift s = bUsed ? shifts.at(i) : CpkShift{tr("第 %1 班").arg(i + 1), 0, 0};   // 20261109 ZJH 没有：预填名字、时刻 00:00
        m_arrShiftName[i]->setText(s.strName);                                  // 20261109 ZJH 名字
        m_arrShiftStart[i]->setTime(QTime(s.nStartMin / 60, s.nStartMin % 60)); // 20261109 ZJH 起
        m_arrShiftEnd[i]->setTime(QTime(s.nEndMin / 60, s.nEndMin % 60));       // 20261109 ZJH 止
    }
    syncShiftRows();     // 20261109 ZJH 按几班露 / 藏
    m_bFilling = false;  // 20261031 ZJH 回显结束，之后的控件信号算改动
    setNote(QString());  // 20261031 ZJH 清掉结果行
}

// 20261109 ZJH CPK 统计 P3：按几班露 / 藏三行
void GeneralSettingsPanel::syncShiftRows() {
    for (int i = 0; i < kCpkMaxShifts; ++i) m_arrShiftRow[i]->setVisible(i < m_pSpinShifts->value());   // 20261109 ZJH 前 N 行露
}

// 20261109 ZJH CPK 统计 P3：交班次——拼表 → 校验 → 合法且变了才写设置、记审计、发 shiftsChanged
void GeneralSettingsPanel::commitShifts() {
    if (m_bFilling) return;                                   // 20261109 ZJH 回显中：不是用户改的
    CpkShiftTable shifts;                                     // 20261109 ZJH 界面上的班次表
    for (int i = 0; i < m_pSpinShifts->value(); ++i) {        // 20261109 ZJH 露着的那几行
        const QTime tStart = m_arrShiftStart[i]->time();      // 20261109 ZJH 起
        const QTime tEnd = m_arrShiftEnd[i]->time();          // 20261109 ZJH 止
        shifts.push_back(CpkShift{m_arrShiftName[i]->text().trimmed(), tStart.hour() * 60 + tStart.minute(), tEnd.hour() * 60 + tEnd.minute()});   // 20261109 ZJH 一班
    }
    QString strWhy;                                           // 20261109 ZJH 不合法的原因
    if (!cpkShiftsValid(shifts, &strWhy)) {                   // 20261109 ZJH 不合法：不写，说差什么（收页时回显已生效的）
        setNote(tr("班次没存：%1").arg(strWhy));              // 20261109 ZJH 结果行
        return;
    }
    const CpkShiftTable old = cpkShiftsFromJson(AppSettings::shiftsJson());   // 20261109 ZJH 此刻生效的
    if (shifts == old) {                                      // 20261109 ZJH 没变（改了又改回去）
        setNote(QString());                                   // 20261109 ZJH 上一句「没存」作废
        return;
    }
    if (!mayWrite()) return;                                  // 20261109 ZJH 没有「系统设置」能力：回显、不写
    foundation::Audit::record(QStringLiteral("设置/班次"), cpkShiftsText(old), cpkShiftsText(shifts));   // 20261109 ZJH 记审计：从原表到新表
    AppSettings::setShiftsJson(cpkShiftsToJson(shifts));      // 20261109 ZJH 写设置
    setNote(tr("已生效"));                                     // 20261109 ZJH 告诉用户已生效
    emit shiftsChanged();                                     // 20261109 ZJH 宿主让页签与统计页按新表算
}

// 20261031 ZJH 结果行当前的字，给用例看
QString GeneralSettingsPanel::note() const { return m_pNote->text(); }

// 20261031 ZJH 写一行结果，空串时藏起结果行
void GeneralSettingsPanel::setNote(const QString& strText) {
    m_pNote->setText(strText);  // 20261031 ZJH 写字
    m_pNote->setVisible(!strText.isEmpty());  // 20261031 ZJH 有字才露出
}

// ============================== 页 ==============================

SystemSettingsPage::SystemSettingsPage(QWidget* pParent) : QWidget(pParent) {
    setObjectName(QStringLiteral("systemSettingsPage"));  // 20261031 ZJH 对象名，给样式表和用例认
    auto* pRoot = new QVBoxLayout(this);                  // 20261031 ZJH 整页竖排：顶行加主体
    // ---- 顶上一行：‹ 返回 + 标题 ----
    auto* pTop = new QHBoxLayout();
    m_pBtnBack = new QPushButton(tr("返回"), this);                               // 20261028 ZJH P3-b：字里去掉了 ‹
    m_pBtnBack->setIcon(themedIcon(QString::fromLatin1(icons::kChevronLeft)));   // 20261028 ZJH P3-b：返回箭头图标（原字前的 ‹）
    m_pBtnBack->setObjectName(QStringLiteral("settingsBack"));                   // 20261031 ZJH 对象名，给样式表和用例认
    auto* pTitle = new QLabel(tr("系统设置"), this);  // 20261031 ZJH 页标题
    QFont fTitle = pTitle->font();                // 20261031 ZJH 取标题当前字体
    fTitle.setBold(true);  // 20261031 ZJH 标题加粗
    pTitle->setFont(fTitle);                      // 20261031 ZJH 套回加粗后的字体
    pTop->addWidget(m_pBtnBack);                  // 20261031 ZJH 返回按钮在最左
    pTop->addWidget(pTitle);                      // 20261031 ZJH 标题紧跟其后
    // 20261027 ZJH 评审（次要）/ 裁定 h-8：系统设置是整机的、改了就生效、记审计，不进调机的撤销栈——顶上说一句
    // 20261028 ZJH P3-h：这句收进标题「系统设置」后面的 ⓘ（原字原样），顶行不再常驻一段说明
    auto* pUndoTip = new InfoTip(tr("改了就生效、记进审计；系统设置不进调机的撤销（Ctrl+Z 撤的是方案 / 配方的改动），要回去就改回去"), this);
    pTop->addWidget(pUndoTip);   // 20261028 ZJH 紧跟标题
    pTop->addStretch(1);         // 20261028 ZJH 余宽放右边（原来由说明标签吃掉）
    pRoot->addLayout(pTop);      // 20261031 ZJH 顶行放进整页
    connect(m_pBtnBack, &QPushButton::clicked, this, &SystemSettingsPage::backRequested);  // 20261031 ZJH 点「返回」转成本页的返回请求信号

    auto* pBody = new QHBoxLayout();  // 20261031 ZJH 主体横排：左栏分节、右边内容
    // ---- 左栏：分节 ----
    m_pNav = new QListWidget(this);
    m_pNav->setObjectName(QStringLiteral("settingsNav"));               // 20261031 ZJH 对象名，给样式表和用例认
    m_pNav->addItems({tr("常规"), tr("存储与存图"), tr("用户"), tr("日志与诊断")});   // 行号 = Section
    m_pNav->setFixedWidth(160);  // 20261031 ZJH 左栏固定宽度
    pBody->addWidget(m_pNav);    // 20261031 ZJH 左栏放在主体左边
    // ---- 右边：这一节 ----
    m_pStack = new QStackedWidget(this);
    m_pGeneral = new GeneralSettingsPanel(m_pStack);  // 20261031 ZJH 常规一节
    m_pStorage = new StorageSettingsPanel(m_pStack);  // 20261031 ZJH 存储与存图一节
    m_pUsers = new UserManagerPanel(m_pStack);        // 20261031 ZJH 用户一节
    // 20260916 ZJH M8-T5（O-15）：日志查看 + 诊断包一键导出。导出结果就地显示路径，再给一颗「打开文件夹」——
    // 现场把那个 zip 发给我们就够了，不用他翻目录。20261027 ZJH 原来「查看日志…」又开一个框，现在日志就摆在这一节
    auto* pLogPage = new QWidget(m_pStack);
    {
        auto* pV = new QVBoxLayout(pLogPage);  // 20261031 ZJH 日志页竖排
        m_pLogs = new LogPanel(pLogPage);      // 20261031 ZJH 日志查看面板
        pV->addWidget(m_pLogs, 1);             // 20261031 ZJH 日志面板占满剩余高度
        auto* pRowDiag = new QHBoxLayout;      // 20261031 ZJH 诊断包一行横排
        m_pBtnDiag = new QPushButton(tr("导出诊断包…"), pLogPage);  // 20261031 ZJH 导出诊断包按钮
        m_pBtnDiag->setObjectName(QStringLiteral("settingsDiag"));  // 20261031 ZJH 对象名，给用例认
        // 20261031 ZJH 悬停说明诊断包里有什么、放在哪
        m_pBtnDiag->setToolTip(tr("把最近的日志、审计、崩溃转储、当前方案与环境信息打成一包（logs 旁的 diag 目录），报障时发给我们"));
        m_pBtnDiag->hide();  // 20261031 ZJH 先藏起来，注入了导出函数才露出
        // 20261031 ZJH 点导出：调注入的函数打包，就地写结果
        connect(m_pBtnDiag, &QPushButton::clicked, this, [this] {
            if (!m_fnDiag) return;  // 20261031 ZJH 没注入导出函数就不做
            QString strErr;         // 20261031 ZJH 导出失败时的原因
            m_strDiagPath = m_fnDiag(&strErr);  // 20261031 ZJH 调导出函数，成功返回包路径
            if (m_strDiagPath.isEmpty()) {      // 20261031 ZJH 路径为空表示导出失败
                m_pDiagResult->setText(tr("导出失败：%1").arg(strErr));  // 20261031 ZJH 写失败原因
                m_pBtnOpenDiag->hide();         // 20261031 ZJH 没有包可打开，藏起打开按钮
                return;  // 20261031 ZJH 不再往下走
            }
            m_pDiagResult->setText(tr("已导出：%1").arg(m_strDiagPath));  // 20261031 ZJH 写包的路径
            m_pBtnOpenDiag->show();  // 20261031 ZJH 露出打开文件夹按钮
        });
        m_pBtnOpenDiag = new QPushButton(tr("打开文件夹"), pLogPage);      // 20261031 ZJH 打开诊断包所在文件夹的按钮
        m_pBtnOpenDiag->hide();      // 20261031 ZJH 先藏起来，导出成功才露出
        // 20261031 ZJH 点打开文件夹：用系统文件管理器打开包所在目录
        connect(m_pBtnOpenDiag, &QPushButton::clicked, this, [this] {
            if (m_strDiagPath.isEmpty()) return;                      // 20261031 ZJH 还没有导出过就不做
            // 20261031 ZJH 打开包所在目录
            QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_strDiagPath).absolutePath()));
        });
        pRowDiag->addWidget(m_pBtnDiag);  // 20261031 ZJH 导出按钮
        pRowDiag->addWidget(m_pBtnOpenDiag);  // 20261031 ZJH 打开文件夹按钮
        pRowDiag->addStretch(1);              // 20261031 ZJH 余宽推到右边
        pV->addLayout(pRowDiag);              // 20261031 ZJH 诊断包一行放在日志下面
        m_pDiagResult = new QLabel(pLogPage);  // 20261031 ZJH 导出结果行
        m_pDiagResult->setTextFormat(Qt::PlainText);  // 20261031 ZJH 纯文本，路径里的字符不当富文本
        m_pDiagResult->setWordWrap(true);             // 20261031 ZJH 路径长时允许折行
        m_pDiagResult->setTextInteractionFlags(Qt::TextSelectableByMouse);  // 20261031 ZJH 路径能用鼠标选中复制
        pV->addWidget(m_pDiagResult);  // 20261031 ZJH 结果行放在最下面
    }
    m_pStack->addWidget(m_pGeneral);   // 0 常规
    m_pStack->addWidget(m_pStorage);   // 1 存储与存图
    m_pStack->addWidget(m_pUsers);     // 2 用户
    m_pStack->addWidget(pLogPage);     // 3 日志与诊断
    pBody->addWidget(m_pStack, 1);     // 20261031 ZJH 页栈占满右边
    pRoot->addLayout(pBody, 1);        // 20261031 ZJH 主体放进整页，占满剩余高度
    // 20261031 ZJH 左栏换行时右边切到同号的页
    connect(m_pNav, &QListWidget::currentRowChanged, m_pStack, [this](int nRow) {
        if (nRow >= 0) m_pStack->setCurrentIndex(nRow);  // 20261031 ZJH 有选中行才切
    });
    syncNav();  // 20261031 ZJH 按接线情况决定各节露不露
    m_pNav->setCurrentRow(0);  // 20261031 ZJH 缺省停在常规
}

// 20261031 ZJH 各节露不露：存储一节看有没有接上保存，用户一节看有没有用户表
void SystemSettingsPage::syncNav() {
    m_pNav->item(static_cast<int>(Section::Storage))->setHidden(!m_bStorageOn);  // 20261031 ZJH 没接上保存存储设置时藏起存储一节
    m_pNav->item(static_cast<int>(Section::Users))->setHidden(!m_pUsers->hasStore());  // 20261031 ZJH 没注入用户表时藏起用户一节
}

// 20261031 ZJH 这一节此刻是否露出
bool SystemSettingsPage::sectionAvailable(Section eSection) const {
    const QListWidgetItem* pItem = m_pNav->item(static_cast<int>(eSection));  // 20261031 ZJH 左栏里这一节的那一行
    return pItem && !pItem->isHidden();  // 20261031 ZJH 有这一行且没藏起才算露出
}

// 20261031 ZJH 组合根接上或撤掉保存存储设置时调
void SystemSettingsPage::setStorageAvailable(bool bOn) {
    m_bStorageOn = bOn;  // 20261031 ZJH 记下存储一节能不能用
    syncNav();           // 20261031 ZJH 按新状态决定露不露
}

// 20261031 ZJH 注入日志快照函数，转交日志面板
void SystemSettingsPage::setLogSnapshotFn(LogPanel::SnapshotFn fn) { m_pLogs->setSnapshotFn(std::move(fn)); }

// 20261031 ZJH 注入诊断包导出函数，注入了才露出导出按钮
void SystemSettingsPage::setDiagExportFn(std::function<QString(QString*)> fn) {
    m_fnDiag = std::move(fn);  // 20261031 ZJH 存下导出函数
    m_pBtnDiag->setVisible(m_fnDiag != nullptr);  // 20261031 ZJH 有函数才露出导出按钮
}

// 20261031 ZJH 诊断包导出结果那一行的字，给用例看
QString SystemSettingsPage::diagResult() const { return m_pDiagResult->text(); }

// 20261031 ZJH 打开设置页：各节重读一遍，再停到要的那一节
void SystemSettingsPage::activate(Section eSection) {
    syncNav();  // 20261031 ZJH 先按接线情况决定各节露不露
    m_pGeneral->reload();                     // 20261031 ZJH 常规一节回显当前值
    if (m_bStorageOn) m_pStorage->reload();   // 20261027 ZJH 按此刻生效的配置（底栏「存图」格与这里改的是同一份）
    m_pUsers->reload();      // 20261031 ZJH 用户一节按用户表重读
    showSection(eSection);   // 20261027 ZJH 日志不在这里刷：露面时它自己刷（评审：最多 5000 行，别刷两遍）
}

// 20261031 ZJH 页被收起前调：各节排着的改动作废
void SystemSettingsPage::discardPending() {
    m_pGeneral->discardPending();  // 20261031 ZJH 常规一节作废排着的改动
    if (m_bStorageOn) m_pStorage->discardPending();  // 20261031 ZJH 存储一节接上了才作废它的改动
}

// 20261031 ZJH 切到某一节，那一节不露就停在常规
void SystemSettingsPage::showSection(Section eSection) {
    m_pNav->setCurrentRow(sectionAvailable(eSection) ? static_cast<int>(eSection) : static_cast<int>(Section::General));   // 20261027 ZJH 那一节没接上：停常规
}

// 20261031 ZJH 当前停在哪一节，按页栈的页号换算
SystemSettingsPage::Section SystemSettingsPage::section() const { return static_cast<Section>(m_pStack->currentIndex()); }

// 20261031 ZJH 换了登录的人：用户一节按新身份置灰或放开
void SystemSettingsPage::refreshAccess() { m_pUsers->refreshAccess(); }

}
