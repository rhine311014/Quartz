#pragma once
// 20261027 ZJH P2-h2（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：系统设置页——主窗口里的一页，左栏分节、右边是这一节的内容：
//   常规（启动后自动运行 / 改参自动重跑 / 闲置退回操作员 / 界面语言）、存储与存图、用户、日志与诊断。
// 原来是系统设置对话框 → 存储与存图 / 用户管理 / 日志 各一个对话框 → 再弹确认 / 选文件 / 加用户（4 级，D-a 不许）；现在都在这一页，确认与小框从页上弹（2 级）。
// **改一项就生效**（没有「确定 / 取消」；每项下面写着什么时候生效），改了的项照旧记审计（从 A 到 B）。
// 两态都能开（原来生产态也能开、产线照跑）：页盖住面板区，顶栏底栏照旧；「‹ 返回」回原来的画面。
// 本类只摆部件、交出口子：保存存储设置、用户表、日志快照、诊断包都由组合根注入（同老对话框）
#include "LogPanel.h"

#include <QWidget>
#include <functional>

class QCheckBox;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QTimer;

namespace quartz::ui {

class StorageSettingsPanel;
class UserManagerPanel;

// 20261027 ZJH 常规一节（由 SettingsDialog 的上半截改来）：勾一下 / 选一下就写 AppSettings、记审计
class GeneralSettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit GeneralSettingsPanel(QWidget* pParent = nullptr);
    void reload();          // 20261027 ZJH 打开时回显当前值（不记审计、不写）
    void discardPending();  // 20261027 ZJH 评审 1：页被收起——排着的闲置分钟不交，界面回当前值
    QString note() const;   // 20261027 ZJH 一行结果（用例看）

protected:
    bool eventFilter(QObject* pObj, QEvent* pEvent) override;   // 20261027 ZJH 评审 2：没拿焦点的数字框 / 下拉不吃滚轮

public:
    QCheckBox* chkAutoStart() const { return m_pChkAutoStart; }
    QCheckBox* chkAutoRun() const { return m_pChkAutoRun; }
    QCheckBox* chkIdle() const { return m_pChkIdle; }
    QSpinBox*  spinIdle() const { return m_pSpinIdle; }
    QComboBox* comboLang() const { return m_pComboLang; }

private:
    void setNote(const QString& strText);
    bool mayWrite();         // 20261027 ZJH 评审 1：此刻还有「系统设置」能力（没有就回显当前值、不写）
    void commitIdleMinutes();   // 20261027 ZJH 评审 2：闲置分钟停手 0.4 s 才写（箭头连按一条审计）
    bool       m_bFilling = false;   // 20261027 ZJH 回显时控件信号不算改动
    QTimer*    m_pIdleTimer = nullptr;   // 20261027 ZJH 评审 2：闲置分钟去抖
    QVector<QLabel*> m_vecDim;       // 20261027 ZJH 评审 3：说明字（换主题重新上色）
    QCheckBox* m_pChkAutoStart = nullptr;
    QCheckBox* m_pChkAutoRun   = nullptr;   // 20260914 ZJH M1-T4（D3）：改参后自动运行到此
    QCheckBox* m_pChkIdle      = nullptr;   // 20260925 ZJH B6：闲置自动退回操作员
    QSpinBox*  m_pSpinIdle     = nullptr;   // 20260925 ZJH B6：闲置多少分钟
    QComboBox* m_pComboLang    = nullptr;   // 20260929 ZJH P6a：界面语言（重启生效）
    QLabel*    m_pNote         = nullptr;   // 20261027 ZJH 一行结果
};

class SystemSettingsPage : public QWidget {
    Q_OBJECT
public:
    enum class Section { General = 0, Storage = 1, Users = 2, Logs = 3 };   // 左栏的行号 = 右边的页号
    explicit SystemSettingsPage(QWidget* pParent = nullptr);

    // 20261027 ZJH 打开：各节重读一遍（存储按此刻生效的配置、用户按用户表、常规按 AppSettings），停在 eSection（那一节不露就停常规）
    void activate(Section eSection);
    // 20261027 ZJH 评审 1：页被收起（切态、换人、去调机子页）之前调——没交的改动作废（不在收页那一下的失焦里替人提交）
    void discardPending();
    void showSection(Section eSection);
    Section section() const;
    bool sectionAvailable(Section eSection) const;
    void refreshAccess();   // 20261027 ZJH 换了人：用户一节按新身份置灰 / 放开

    // 20261027 ZJH 组合根接线：存储一节接上保存函数后才露；用户一节注入用户表后才露；日志快照 / 诊断包注入了才有内容 / 按钮
    void setStorageAvailable(bool bOn);
    void setLogSnapshotFn(LogPanel::SnapshotFn fn);
    void setDiagExportFn(std::function<QString(QString* pErr)> fn);

    GeneralSettingsPanel* general() const { return m_pGeneral; }
    StorageSettingsPanel* storage() const { return m_pStorage; }
    UserManagerPanel*     users() const { return m_pUsers; }
    LogPanel*             logs() const { return m_pLogs; }
    QListWidget*          nav() const { return m_pNav; }
    QPushButton*          btnBack() const { return m_pBtnBack; }
    QPushButton*          btnDiag() const { return m_pBtnDiag; }
    QString               diagResult() const;

signals:
    void backRequested();   // 点了「‹ 返回」

private:
    void syncNav();   // 20261027 ZJH 各节露不露（没接上的不列）
    QPushButton*          m_pBtnBack = nullptr;
    QListWidget*          m_pNav = nullptr;     // 左栏分节
    QStackedWidget*       m_pStack = nullptr;   // 右边这一节
    GeneralSettingsPanel* m_pGeneral = nullptr;
    StorageSettingsPanel* m_pStorage = nullptr;
    UserManagerPanel*     m_pUsers = nullptr;
    LogPanel*             m_pLogs = nullptr;
    bool                  m_bStorageOn = false;
    // ---- 诊断包（日志一节的底下）----
    QPushButton*          m_pBtnDiag = nullptr;
    QPushButton*          m_pBtnOpenDiag = nullptr;  // 导出成功后出现：打开所在文件夹
    QLabel*               m_pDiagResult = nullptr;
    std::function<QString(QString*)> m_fnDiag;
    QString               m_strDiagPath;
};

}
