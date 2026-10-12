#pragma once
// ============================================================================
// 20261012 ZJH Q8 阶段板的「机台」页（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.6）。
//
// 左边：摘要一行（「视野 2 · Mark 4 · 基线 2」+「适配」按钮）+ 示意视图（AsmMachineView）；
// 右边定宽设置栏（可滚）：工件外形（导入 DXF…、文件名、清除、跟随目标 Mark 质心、X / Y / 转角）、机械手范围（显示、基座 X / Y、内径 / 外径）、
// 说明（示意给的「缺了什么」）。改了就生效（用户 10-04 裁定）：经组合根钩子写方案、记审计；被拒时在设置栏底部标红并回到方案里的值。
// 数据：上屏时阶段板在 200 ms 轮询里调 refreshIfDue（至多每秒取一次 fnMachine）；切到这一页、改设置、导入之后立刻取一次。
// 设置栏按示意里带回的机台设置回填（方案是真源）；正在输入的那个框不回填（不打断输入）。
// ============================================================================
#include "AssemblyHooks.h"   // fnMachine / fnSetMachine / fnImportDxf

#include <QElapsedTimer>
#include <QString>
#include <QStringList>
#include <QWidget>

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;

namespace quartz::ui {

class AsmMachineView;
class ElidedChip;

class AsmMachinePanel : public QWidget {
public:
    explicit AsmMachinePanel(QWidget* pParent = nullptr);

    void setHooks(const AssemblyHooks& hooks);                                      // 20261012 ZJH 换钩子（阶段板转交）
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);   // 20261012 ZJH 换工位：设置栏按定义回填、立刻取一次示意
    void refresh();                                                                 // 20261012 ZJH 立刻取一次示意
    void refreshIfDue();                                                            // 20261012 ZJH 距上次取过了 1 秒才取（轮询里调）

    // ---- 用例与按钮用（与用户操作同一条路）----
    AsmMachineView* view() const { return m_pView; }
    bool importDxfFrom(const QString& strPath);                 // 20261012 ZJH 「导入 DXF…」选好文件之后那一步
    bool applySettings(const assembly::AsmMachineDef& m);       // 20261012 ZJH 设置栏改了之后那一步（拼好的一份交钩子）
    assembly::AsmMachineDef settings() const { return m_machine; }   // 20261012 ZJH 设置栏现在对应的那份（成功写进方案的）
    assembly::AsmMachineDef shownSettings() const;              // 20261012 ZJH 设置栏此刻显示的值（被拒后应回到方案里的值）
    QString statusText() const;                                 // 20261012 ZJH 设置栏底部状态的全文
    bool statusIsError() const { return m_bStatusError; }       // 20261012 ZJH 状态是不是标红的
    QString summaryText() const;                                // 20261012 ZJH 摘要的全文
    QString notesText() const;                                  // 20261012 ZJH 说明的全文
    QString hoverText() const;                                  // 20261012 ZJH 摘要行右边的悬停坐标
    void setRobotFromUi(bool bOn, double dX, double dY, double dRMin, double dRMax);   // 20261012 ZJH 用例：像用户那样改机械手一栏

private:
    void fillSettings();            // 20261012 ZJH 设置栏按 m_machine 回填（不触发应用；有焦点的框跳过）
    void onSettingsEdited();        // 20261012 ZJH 设置栏改了：拼一份交 applySettings
    void onImportClicked();         // 20261012 ZJH 「导入 DXF…」：选文件
    void onClearDxf();              // 20261012 ZJH 「清除」：不画工件外形
    void setStatus(const QString& strText, bool bError);   // 20261012 ZJH 设置栏底部状态

    AssemblyHooks m_hooks;                    // 20261012 ZJH 组合根的钩子（用 fnMachine / fnSetMachine / fnImportDxf）
    QString m_strStation;                     // 20261012 ZJH 当前装配工位
    assembly::AsmMachineDef m_machine;        // 20261012 ZJH 方案里的机台设置（设置栏据此回填）
    bool m_bFilling = false;                  // 20261012 ZJH 程序化回填中（不当成用户改）
    bool m_bStatusError = false;              // 20261012 ZJH 状态标红
    QElapsedTimer m_timer;                    // 20261012 ZJH 上次取示意到现在
    AsmMachineView* m_pView = nullptr;        // 20261012 ZJH 示意视图
    ElidedChip* m_pSummary = nullptr;         // 20261012 ZJH 摘要（会让路）
    ElidedChip* m_pHover = nullptr;           // 20261012 ZJH 悬停坐标（视图交来，悬停不重画视图）
    QPushButton* m_pFit = nullptr;            // 20261012 ZJH 「适配」
    QPushButton* m_pImport = nullptr;         // 20261012 ZJH 「导入 DXF…」
    QPushButton* m_pClear = nullptr;          // 20261012 ZJH 「清除」
    ElidedChip* m_pDxfName = nullptr;         // 20261012 ZJH 工件外形文件名
    QCheckBox* m_pFollow = nullptr;           // 20261012 ZJH 跟随目标 Mark 质心
    QDoubleSpinBox* m_pDxfX = nullptr;        // 20261012 ZJH 摆放 X（mm）
    QDoubleSpinBox* m_pDxfY = nullptr;        // 20261012 ZJH 摆放 Y（mm）
    QDoubleSpinBox* m_pDxfDeg = nullptr;      // 20261012 ZJH 转角（度）
    QCheckBox* m_pRobot = nullptr;            // 20261012 ZJH 显示机械手范围
    QDoubleSpinBox* m_pRobotX = nullptr;      // 20261012 ZJH 基座 X
    QDoubleSpinBox* m_pRobotY = nullptr;      // 20261012 ZJH 基座 Y
    QDoubleSpinBox* m_pRobotRMin = nullptr;   // 20261012 ZJH 内径
    QDoubleSpinBox* m_pRobotRMax = nullptr;   // 20261012 ZJH 外径
    QLabel* m_pNotes = nullptr;               // 20261012 ZJH 说明（折行）
    QLabel* m_pStatus = nullptr;              // 20261012 ZJH 设置栏底部状态（折行）
};

}  // namespace quartz::ui
