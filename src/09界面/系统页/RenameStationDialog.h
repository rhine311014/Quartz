#pragma once
// ============================================================================
// 20261024 ZJH P2-a5 「改工位名」小框（第 2 级，从调机态左栏「改名…」/ 双击工位行开；设计 docs/superpowers/specs/2026-10-23-quartz-p2a-from-zero-design.md §2 P2a-13）。
// 一个新名字格子（填好当前名、全选）+ 说明（同流程全部配方、界面布局、模板与版本库目录、整机存图设置跟着改；历史按旧名留着；
// 发给 MES / PLC 的文本里的工位名会变；撤销等 P2-b）+ 红字。
// 「改名」= 交给开框的人（fnRename：组合根过产线闸、改方案、搬盘上、存盘、重装），拒了写红字、框不关；回车不等于「改名」（改名要停线重装）
// ============================================================================
#include <QDialog>
#include <QString>

#include <functional>

class QLabel;  // 20261031 ZJH 前置声明：标签
class QLineEdit;  // 20261031 ZJH 前置声明：单行输入框
class QPushButton;  // 20261031 ZJH 前置声明：按钮

namespace quartz::ui {

// 20261031 ZJH 「改工位名」小框：填新名字，交给开框的人改方案与盘上目录，拒了写红字不关框
class RenameStationDialog : public QDialog {
    Q_OBJECT
public:
    // 20261024 ZJH 交回真 = 已改名（*pErr 非空时是附带的告警，框照样关）；假 = 没改、*pErr 写原因（红字、框不关）
    using RenameFn = std::function<bool(const QString& strNewName, QString* pErr)>;

    RenameStationDialog(const QString& strCurrent, RenameFn fnRename, QWidget* pParent = nullptr);  // 20261031 ZJH 构造：strCurrent 是现在的工位名，fnRename 由开框的人给

    QString warning() const { return m_strWarning; }   // 20261024 ZJH 改成了但有告警（重装没成、存图覆盖没搬成）：开框的人摆到底栏

    // 20261024 ZJH 用例入口
    QLineEdit*   nameEdit() const { return m_pName; }
    QLabel*      noteLabel() const { return m_pNote; }  // 20261031 ZJH 说明的 ⓘ 图标，说明文字在它的悬停提示里
    QLabel*      errorLabel() const { return m_pError; }  // 20261031 ZJH 拒绝原因的红字标签
    QPushButton* renameButton() const { return m_pRename; }  // 20261031 ZJH 「改名」按钮
    QPushButton* cancelButton() const { return m_pCancel; }  // 20261031 ZJH 「取消」按钮

private:
    void onRename();        // 20261024 ZJH 「改名」
    void syncEnabled();     // 20261024 ZJH 名字空 / 没变：「改名」灰着

    QString      m_strCurrent;          // 20261024 ZJH 现在的名字
    RenameFn     m_fnRename;            // 20261024 ZJH 改名（开框的人给）
    QString      m_strWarning;          // 20261024 ZJH 改成了的附带告警
    QLineEdit*   m_pName = nullptr;     // 20261024 ZJH 新名字
    QLabel*      m_pNote = nullptr;     // 20261024 ZJH 说明（20261028 ZJH P3-h：是「改成」后面的 ⓘ，说明在它的 toolTip 里）
    QLabel*      m_pError = nullptr;    // 20261024 ZJH 红字
    QPushButton* m_pRename = nullptr;   // 20261024 ZJH 「改名」
    QPushButton* m_pCancel = nullptr;   // 20261024 ZJH 「取消」
};

}  // namespace quartz::ui
