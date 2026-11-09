#pragma once
// 20261027 ZJH P2-h2（设计 docs/superpowers/specs/2026-10-27-quartz-p2h-window-flatten-design.md）：系统设置页——主窗口里的一页，左栏分节、右边是这一节的内容：
//   常规（启动后自动运行 / 改参自动重跑 / 闲置退回操作员 / 界面语言）、存储与存图、用户、日志与诊断。
// 原来是系统设置对话框 → 存储与存图 / 用户管理 / 日志 各一个对话框 → 再弹确认 / 选文件 / 加用户（4 级，D-a 不许）；现在都在这一页，确认与小框从页上弹（2 级）。
// **改一项就生效**（没有「确定 / 取消」；每项下面写着什么时候生效），改了的项照旧记审计（从 A 到 B）。
// 两态都能开（原来生产态也能开、产线照跑）：页盖住面板区，顶栏底栏照旧；「‹ 返回」回原来的画面。
// 本类只摆部件、交出口子：保存存储设置、用户表、日志快照、诊断包都由组合根注入（同老对话框）
#include "LogPanel.h"

#include <QWidget>
#include <algorithm>   // 20261109 ZJH std::clamp（班次行的用例口）
#include <array>       // 20261109 ZJH 三行班次
#include <functional>

class QCheckBox;  // 20261031 ZJH 前置声明，成员只存指针
class QComboBox;  // 20261031 ZJH 前置声明，成员只存指针
class QLabel;     // 20261031 ZJH 前置声明，成员只存指针
class QLineEdit;  // 20261109 ZJH CPK 统计 P3：班次名
class QTimeEdit;  // 20261109 ZJH CPK 统计 P3：班次起止
class QListWidget;  // 20261031 ZJH 前置声明，左栏分节列表
class QPushButton;  // 20261031 ZJH 前置声明，成员只存指针
class QSpinBox;     // 20261031 ZJH 前置声明，闲置分钟数字框
class QStackedWidget;  // 20261031 ZJH 前置声明，右边各节的页栈
class QTimer;          // 20261031 ZJH 前置声明，闲置分钟去抖计时器

namespace quartz::ui {

class StorageSettingsPanel;  // 20261031 ZJH 存储与存图一节的面板
class UserManagerPanel;      // 20261031 ZJH 用户一节的面板

// 20261027 ZJH 常规一节（由 SettingsDialog 的上半截改来）：勾一下 / 选一下就写 AppSettings、记审计
class GeneralSettingsPanel : public QWidget {
    Q_OBJECT
public:
    explicit GeneralSettingsPanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造时摆好各项并回显当前值
    void reload();          // 20261027 ZJH 打开时回显当前值（不记审计、不写）
    void discardPending();  // 20261027 ZJH 评审 1：页被收起——排着的闲置分钟不交，界面回当前值
    QString note() const;   // 20261027 ZJH 一行结果（用例看）

protected:
    bool eventFilter(QObject* pObj, QEvent* pEvent) override;   // 20261027 ZJH 评审 2：没拿焦点的数字框 / 下拉不吃滚轮

public:
    QCheckBox* chkAutoStart() const { return m_pChkAutoStart; }  // 20261031 ZJH 「启动后自动运行」勾选框，给用例用
    QCheckBox* chkAutoRun() const { return m_pChkAutoRun; }      // 20261031 ZJH 「改参后自动重跑」勾选框，给用例用
    QCheckBox* chkIdle() const { return m_pChkIdle; }            // 20261031 ZJH 「闲置退回操作员」勾选框，给用例用
    QSpinBox*  spinIdle() const { return m_pSpinIdle; }          // 20261031 ZJH 闲置分钟数字框，给用例用
    QComboBox* comboLang() const { return m_pComboLang; }        // 20261031 ZJH 界面语言下拉，给用例用
    // 20261109 ZJH CPK 统计 P3：班次（一到三班，名字 + 起止，可跨零点）——用例口
    QSpinBox*  spinShiftCount() const { return m_pSpinShifts; }                     // 20261109 ZJH 几班
    QLineEdit* shiftNameEdit(int i) const { return m_arrShiftName[std::clamp(i, 0, 2)]; }    // 20261109 ZJH 第 i 班的名字
    QTimeEdit* shiftStartEdit(int i) const { return m_arrShiftStart[std::clamp(i, 0, 2)]; }  // 20261109 ZJH 第 i 班的起
    QTimeEdit* shiftEndEdit(int i) const { return m_arrShiftEnd[std::clamp(i, 0, 2)]; }      // 20261109 ZJH 第 i 班的止

signals:
    void shiftsChanged();   // 20261109 ZJH CPK 统计 P3：班次表写进了设置（宿主据此让页签「本班」、统计页按新表算）

private:
    void setNote(const QString& strText);                        // 20261031 ZJH 写一行结果，空串时藏起
    bool mayWrite();         // 20261027 ZJH 评审 1：此刻还有「系统设置」能力（没有就回显当前值、不写）
    void commitIdleMinutes();   // 20261027 ZJH 评审 2：闲置分钟停手 0.4 s 才写（箭头连按一条审计）
    void commitShifts();     // 20261109 ZJH CPK 统计 P3：按界面上的几班拼表 → 校验 → 合法且变了才写设置、记审计、发 shiftsChanged；不合法在结果行说原因、不写
    void syncShiftRows();    // 20261109 ZJH 按「几班」露 / 藏三行
    bool       m_bFilling = false;   // 20261027 ZJH 回显时控件信号不算改动
    QTimer*    m_pIdleTimer = nullptr;   // 20261027 ZJH 评审 2：闲置分钟去抖
    QCheckBox* m_pChkAutoStart = nullptr;   // 20261031 ZJH 启动后自动运行工位
    QCheckBox* m_pChkAutoRun   = nullptr;   // 20260914 ZJH M1-T4（D3）：改参后自动运行到此
    QCheckBox* m_pChkIdle      = nullptr;   // 20260925 ZJH B6：闲置自动退回操作员
    QSpinBox*  m_pSpinIdle     = nullptr;   // 20260925 ZJH B6：闲置多少分钟
    QComboBox* m_pComboLang    = nullptr;   // 20260929 ZJH P6a：界面语言（重启生效）
    QLabel*    m_pNote         = nullptr;   // 20261027 ZJH 一行结果
    // 20261109 ZJH CPK 统计 P3：班次（几班 + 每班一行：名字、起、止）
    QSpinBox*  m_pSpinShifts   = nullptr;   // 20261109 ZJH 几班（1–3）
    std::array<QWidget*, 3>   m_arrShiftRow{};     // 20261109 ZJH 每班一行（按几班露 / 藏）
    std::array<QLineEdit*, 3> m_arrShiftName{};    // 20261109 ZJH 名字
    std::array<QTimeEdit*, 3> m_arrShiftStart{};   // 20261109 ZJH 起
    std::array<QTimeEdit*, 3> m_arrShiftEnd{};     // 20261109 ZJH 止（≤ 起 = 跨零点到次日）
};

// 20261031 ZJH 系统设置页：左栏分节，右边是这一节的内容，改一项就生效
class SystemSettingsPage : public QWidget {
    Q_OBJECT
public:
    enum class Section { General = 0, Storage = 1, Users = 2, Logs = 3 };   // 左栏的行号 = 右边的页号
    explicit SystemSettingsPage(QWidget* pParent = nullptr);                // 20261031 ZJH 构造时摆好四节并接好分节切换

    // 20261027 ZJH 打开：各节重读一遍（存储按此刻生效的配置、用户按用户表、常规按 AppSettings），停在 eSection（那一节不露就停常规）
    void activate(Section eSection);
    // 20261027 ZJH 评审 1：页被收起（切态、换人、去调机子页）之前调——没交的改动作废（不在收页那一下的失焦里替人提交）
    void discardPending();
    void showSection(Section eSection);  // 20261031 ZJH 切到某一节，那一节不露就停在常规
    Section section() const;             // 20261031 ZJH 当前停在哪一节
    bool sectionAvailable(Section eSection) const;  // 20261031 ZJH 这一节此刻是否露出
    void refreshAccess();   // 20261027 ZJH 换了人：用户一节按新身份置灰 / 放开

    // 20261027 ZJH 组合根接线：存储一节接上保存函数后才露；用户一节注入用户表后才露；日志快照 / 诊断包注入了才有内容 / 按钮
    void setStorageAvailable(bool bOn);
    void setLogSnapshotFn(LogPanel::SnapshotFn fn);  // 20261031 ZJH 注入日志快照函数，日志一节据此取内容
    void setDiagExportFn(std::function<QString(QString* pErr)> fn);  // 20261031 ZJH 注入诊断包导出函数，注入了才露出导出按钮

    GeneralSettingsPanel* general() const { return m_pGeneral; }     // 20261031 ZJH 常规一节，给用例用
    StorageSettingsPanel* storage() const { return m_pStorage; }     // 20261031 ZJH 存储一节，给用例用
    UserManagerPanel*     users() const { return m_pUsers; }         // 20261031 ZJH 用户一节，给用例用
    LogPanel*             logs() const { return m_pLogs; }           // 20261031 ZJH 日志一节，给用例用
    QListWidget*          nav() const { return m_pNav; }             // 20261031 ZJH 左栏分节列表，给用例用
    QPushButton*          btnBack() const { return m_pBtnBack; }     // 20261031 ZJH 「返回」按钮，给用例用
    QPushButton*          btnDiag() const { return m_pBtnDiag; }     // 20261031 ZJH 「导出诊断包」按钮，给用例用
    QString               diagResult() const;                        // 20261031 ZJH 诊断包导出结果那一行的字，给用例用

signals:
    void backRequested();   // 点了「‹ 返回」

private:
    void syncNav();   // 20261027 ZJH 各节露不露（没接上的不列）
    QPushButton*          m_pBtnBack = nullptr;  // 20261031 ZJH 顶行「返回」按钮
    QListWidget*          m_pNav = nullptr;     // 左栏分节
    QStackedWidget*       m_pStack = nullptr;   // 右边这一节
    GeneralSettingsPanel* m_pGeneral = nullptr;  // 20261031 ZJH 常规一节
    StorageSettingsPanel* m_pStorage = nullptr;  // 20261031 ZJH 存储与存图一节
    UserManagerPanel*     m_pUsers = nullptr;    // 20261031 ZJH 用户一节
    LogPanel*             m_pLogs = nullptr;     // 20261031 ZJH 日志一节
    bool                  m_bStorageOn = false;  // 20261031 ZJH 组合根是否接上了保存存储设置
    // ---- 诊断包（日志一节的底下）----
    QPushButton*          m_pBtnDiag = nullptr;
    QPushButton*          m_pBtnOpenDiag = nullptr;  // 导出成功后出现：打开所在文件夹
    QLabel*               m_pDiagResult = nullptr;   // 20261031 ZJH 诊断包导出结果，成功写路径，失败写原因
    std::function<QString(QString*)> m_fnDiag;       // 20261031 ZJH 组合根注入的导出函数，返回包路径，失败返回空并写原因
    QString               m_strDiagPath;             // 20261031 ZJH 最近一次导出成功的包路径
};

}
