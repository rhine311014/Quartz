// 20261024 ZJH P2-a5 「改工位名」小框（见头文件）
#include "RenameStationDialog.h"

#include "Theme.h"   // 红字、次要色
#include "ThemedWidgets.h"   // 20261028 ZJH P3-h：说明收进 ⓘ（withInfoTip）

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace quartz::ui {

// 20261031 ZJH 构造：摆原名、新名字格（带说明 ⓘ）、红字行与按钮行，起始「改名」灰着
RenameStationDialog::RenameStationDialog(const QString& strCurrent, RenameFn fnRename, QWidget* pParent)
    : QDialog(pParent), m_strCurrent(strCurrent), m_fnRename(std::move(fnRename)) {
    setWindowTitle(tr("改工位名"));                        // 20261024 ZJH 标题
    const ThemeTokens& t = Theme::instance().tokens();     // 20261024 ZJH 红字、次要色
    auto* pOuter = new QVBoxLayout(this);                  // 20261024 ZJH 自上而下：表单 → 说明 → 红字 → 按钮
    auto* pForm = new QFormLayout();                       // 20261031 ZJH 表单：原名与新名字两行
    pForm->addRow(tr("现在叫"), new QLabel(strCurrent, this));   // 20261024 ZJH 原名（只读）
    m_pName = new QLineEdit(strCurrent, this);                     // 20261024 ZJH 新名字（填好当前名）
    m_pName->selectAll();                                          // 20261024 ZJH 全选：直接打就是换掉
    // 20261024 ZJH 说明：哪些跟着改、哪些不改、对外会变什么（设计 P2a-13）
    // 20261028 ZJH P3-h（设计 §8，审核 V13）：这段说明收进字段名「改成」后面的 ⓘ（原来是表单下面一段常驻小字，原字原样）；m_pNote 就是这个 ⓘ
    InfoTip* pNoteTip = nullptr;   // 20261028 ZJH withInfoTip 交回的 ⓘ
    pForm->addRow(withInfoTip(buddyLabel(tr("改成"), m_pName, this),   // 20261028 ZJH P3-h 评审 3：字段名带伙伴（同原来 addRow(字串, 字段)）
                              tr("同一方案的全部配方、界面布局、模板与版本库目录、整机存图设置会跟着改；历史记录与已存的图按旧名留着（曲线在这里断开）。"
                                 "发给 MES / PLC 的文本里的工位名会变。改名要停线重装；改错了可以在顶栏的撤销按钮（Ctrl+Z）改回去。"), this, &pNoteTip),   // 20261028 ZJH P3-b：顶栏撤销按钮已不带 ↶ 字，说法跟着改
                  m_pName);
    m_pNote = pNoteTip;   // 20261028 ZJH 用例入口 noteLabel() 交回这个 ⓘ（说明在它的 toolTip 里）
    pOuter->addLayout(pForm);                              // 20261028 ZJH 表单摆进外层竖排
    m_pError = new QLabel(this);                           // 20261024 ZJH 拒绝原因
    m_pError->setTextFormat(Qt::PlainText);                // 20261031 ZJH 原因来自方案层，按纯文本显示
    m_pError->setWordWrap(true);  // 20261031 ZJH 原因长时折行
    m_pError->setStyleSheet(QStringLiteral("color: %1;").arg(t.colorNgText.name()));   // i18n: skip（样式）
    m_pError->hide();                                      // 20261024 ZJH 拒了才露
    pOuter->addWidget(m_pError);  // 20261031 ZJH 红字行放在表单下面
    auto* pButtons = new QHBoxLayout();                    // 20261024 ZJH 按钮行（靠右；不设默认按钮：回车不等于「改名」）
    pButtons->addStretch(1);      // 20261031 ZJH 弹簧把按钮顶到右边
    m_pCancel = new QPushButton(tr("取消"), this);           // 20261031 ZJH 「取消」按钮
    m_pCancel->setAutoDefault(false);                      // 20261031 ZJH 不做自动默认按钮，回车不会误触
    connect(m_pCancel, &QPushButton::clicked, this, &QDialog::reject);   // 20261024 ZJH 取消：什么都不改
    pButtons->addWidget(m_pCancel);                        // 20261031 ZJH 「取消」放进按钮行
    m_pRename = new QPushButton(tr("改名"), this);           // 20261031 ZJH 「改名」按钮
    m_pRename->setAutoDefault(false);                      // 20261031 ZJH 同样不做自动默认按钮：回车不等于「改名」
    connect(m_pRename, &QPushButton::clicked, this, [this] { onRename(); });   // 20261024 ZJH 改
    pButtons->addWidget(m_pRename);                        // 20261031 ZJH 「改名」放在最右
    pOuter->addLayout(pButtons);  // 20261031 ZJH 按钮行放到最下面
    connect(m_pName, &QLineEdit::textChanged, this, [this] {   // 20261024 ZJH 打字：红字收起、按钮跟着
        m_pError->hide();         // 20261031 ZJH 一改名字，旧的拒绝原因就收起
        syncEnabled();            // 20261031 ZJH 按新名字重算「改名」能不能点
    });
    syncEnabled();   // 20261024 ZJH 起始：名字没变，灰着
    setMinimumWidth(420);         // 20261031 ZJH 框至少 420 像素宽，红字原因不至于挤成窄条
}

// 20261031 ZJH 名字去首尾空白后为空或与原名相同时，「改名」灰着
void RenameStationDialog::syncEnabled() {
    const QString strNew = m_pName->text().trimmed();   // 20261024 ZJH 去首尾空白（同方案的口径）
    m_pRename->setEnabled(!strNew.isEmpty() && strNew != m_strCurrent);   // 20261024 ZJH 空 / 没变：不能改
}

// 20261031 ZJH 点「改名」：交给开框的人改，拒了写红字不关框，成了记下告警再关框
void RenameStationDialog::onRename() {
    QString strErr;                                          // 20261024 ZJH 拒绝原因 / 告警
    if (!m_fnRename || !m_fnRename(m_pName->text(), &strErr)) {   // 20261024 ZJH 拒了（没给改名的也算拒）：写红字、框不关
        m_pError->setText(strErr.isEmpty() ? tr("改不了这个名字") : strErr);  // 20261031 ZJH 没给原因时给一句通用的
        m_pError->show();    // 20261031 ZJH 露出红字行
        return;              // 20261031 ZJH 拒了：框不关，等用户改了再点
    }
    m_strWarning = strErr;   // 20261024 ZJH 改成了：告警交给开框的人
    accept();                // 20261024 ZJH 关框
}

}  // namespace quartz::ui
