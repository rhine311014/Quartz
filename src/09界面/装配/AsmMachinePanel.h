#pragma once
// ============================================================================
// 20261012 ZJH Q8 阶段板的「机台」页（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.6）。
//
// 左边：摘要一行（「视野 2 · Mark 4 · 基线 2」+ 悬停坐标 +「适配」按钮）+ 示意视图（AsmMachineView）；
// 右边定宽设置栏（可滚）：顶上一行状态（改成没改成）；工件外形（导入 DXF…、文件名、清除、跟随目标 Mark 质心、X / Y / 转角）、
// 机械手范围（显示、基座 X / Y、内半径 / 外半径）、说明（示意给的「缺了什么」）。
// 改了就生效（用户 10-04 裁定）：经组合根钩子写方案、记审计。20261012 ZJH Q8 评审修正：
// - 每个控件只改它那一项（A 转 B：没动的项不被数值框的范围 / 小数位改写）；
// - 被拒时状态标红、同一句也交给阶段板提示行（B-I1：设置栏底部可能在可视区外），设置栏强制回到方案里的值；
// - 数值框没焦点不吃滚轮（B-I2：滚设置栏时不顺手改值、记审计）；
// - 没导入工件外形时摆放各项灰掉；取消「跟随」时 X / Y 先填此刻的目标质心（外形不跳）；导入时忙光标。
// 数据：上屏时阶段板在 200 ms 轮询里调 refreshIfDue（至多每秒取一次 fnMachine；换了工位不等）；切到这一页、改设置、导入之后立刻取一次。
// 设置栏按示意里带回的机台设置回填（方案是真源）；轮询那条路不动正在输入（文字还没提交）的框。
// ============================================================================
#include "AssemblyHooks.h"   // fnMachine / fnSetMachine / fnImportDxf

#include <QElapsedTimer>
#include <QString>
#include <QWidget>
#include <functional>

class QCheckBox;  // 20261031 ZJH 「跟随」与「显示」两个勾选框
class QDoubleSpinBox;  // 20261031 ZJH 摆放与机械手范围的数值框
class QLabel;          // 20261031 ZJH 状态行、说明等文字
class QPushButton;     // 20261031 ZJH 「导入 DXF…」「清除」「适配」按钮

namespace quartz::ui {

class AsmMachineView;  // 20261031 ZJH 示意视图（自画机台系）
class ElidedChip;      // 20261031 ZJH 会让路的摘要 / 悬停坐标 / 文件名

// 20261031 ZJH 阶段板的机台页：左示意、右设置栏，改了就经钩子写方案
class AsmMachinePanel : public QWidget {
public:
    explicit AsmMachinePanel(QWidget* pParent = nullptr);  // 20261031 ZJH 构造：搭示意与设置栏，接各控件的改动

    void setHooks(const AssemblyHooks& hooks);                                      // 20261012 ZJH 换钩子（阶段板转交）
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);   // 20261012 ZJH 换工位：设置栏按定义回填、在屏上就立刻取一次示意
    void refresh();                                                                 // 20261012 ZJH 立刻取一次示意
    void refreshIfDue();                                                            // 20261012 ZJH 距上次取过了 1 秒（或换了工位）才取（轮询里调）
    // 20261012 ZJH Q8 评审 B-I1：状态也报给宿主（阶段板提示行；bError 真 = 标红）；空 = 不报
    void setHintFn(std::function<void(const QString& strText, bool bError)> fn) { m_fnHint = std::move(fn); }

    // ---- 用例与按钮用（与用户操作同一条路）----
    AsmMachineView* view() const { return m_pView; }
    bool importDxfFrom(const QString& strPath);                      // 20261012 ZJH 「导入 DXF…」选好文件之后那一步
    bool applySettings(const assembly::AsmMachineDef& machineNew);   // 20261012 ZJH 交一份设置给钩子（成功回填；被拒强制回到方案里的值）
    assembly::AsmMachineDef settings() const { return m_machine; }   // 20261012 ZJH 设置栏对应的那份（方案里的）
    assembly::AsmMachineDef shownSettings() const;                   // 20261012 ZJH 设置栏此刻显示的值（被拒后应回到方案里的值）
    QString statusText() const;                                      // 20261012 ZJH 设置栏顶上状态的全文
    bool statusIsError() const { return m_bStatusError; }            // 20261012 ZJH 状态是不是标红的
    QString summaryText() const;                                     // 20261012 ZJH 摘要的全文
    QString notesText() const;                                       // 20261012 ZJH 说明的全文
    QString hoverText() const;                                       // 20261012 ZJH 摘要行右边的悬停坐标
    // 20261012 ZJH Q8 评审 B-I4：用例走真控件（点、敲字、回车、滚轮），对「改了就生效」的接线有判别力
    QCheckBox* followCheck() const { return m_pFollow; }             // 20261012 ZJH 「跟随目标 Mark 质心」
    QCheckBox* robotCheck() const { return m_pRobot; }               // 20261012 ZJH 「显示」机械手范围
    QPushButton* clearButton() const { return m_pClear; }            // 20261012 ZJH 「清除」
    QDoubleSpinBox* dxfXSpin() const { return m_pDxfX; }             // 20261012 ZJH 摆放 X
    QDoubleSpinBox* dxfYSpin() const { return m_pDxfY; }             // 20261012 ZJH 摆放 Y
    QDoubleSpinBox* dxfDegSpin() const { return m_pDxfDeg; }         // 20261012 ZJH 转角
    QDoubleSpinBox* robotXSpin() const { return m_pRobotX; }         // 20261012 ZJH 基座 X
    QDoubleSpinBox* robotYSpin() const { return m_pRobotY; }         // 20261012 ZJH 基座 Y
    QDoubleSpinBox* robotRMinSpin() const { return m_pRobotRMin; }   // 20261012 ZJH 内半径
    QDoubleSpinBox* robotRMaxSpin() const { return m_pRobotRMax; }   // 20261012 ZJH 外半径

private:
    void fillSettings(bool bForce);   // 20261012 ZJH 设置栏按 m_machine 回填（不触发应用）；bForce 假 = 跳过正在输入的框
    // 20261012 ZJH 一个控件改了：从方案里那份起只改它那一项，交 applySettings（程序化回填、没变都不交）
    void editField(const std::function<void(assembly::AsmMachineDef&)>& fnEdit);
    void onFollowToggled(bool bFollow);   // 20261012 ZJH 「跟随」勾 / 不勾（取消时 X / Y 先填此刻的锚点，外形不跳）
    void onImportClicked();               // 20261012 ZJH 「导入 DXF…」：选文件
    void onClearDxf();                    // 20261012 ZJH 「清除」：不画工件外形
    void setStatus(const QString& strText, bool bError);   // 20261012 ZJH 设置栏顶上状态（非空时也交给宿主提示行）
    void applyStatusColor();              // 20261012 ZJH 状态的语气色（换主题时重套）

    AssemblyHooks m_hooks;                                // 20261012 ZJH 组合根的钩子（用 fnMachine / fnSetMachine / fnImportDxf）
    std::function<void(const QString&, bool)> m_fnHint;   // 20261012 ZJH 状态也报给宿主（空 = 不报）
    QString m_strStation;                     // 20261012 ZJH 当前装配工位
    assembly::AsmMachineDef m_machine;        // 20261012 ZJH 方案里的机台设置（设置栏据此回填）
    bool m_bFilling = false;                  // 20261012 ZJH 程序化回填中（不当成用户改）
    bool m_bStatusError = false;              // 20261012 ZJH 状态标红
    bool m_bDue = true;                       // 20261012 ZJH Q8 评审 B 次要 2：下一次轮询不等 1 秒就取（换了工位）
    bool m_bRobotStage = false;               // 20261012 ZJH Q9a 这个工位的运控平台是机械手（工作范围按平台参数画，这一栏灰掉）
    QElapsedTimer m_timer;                    // 20261012 ZJH 上次取示意到现在
    AsmMachineView* m_pView = nullptr;        // 20261012 ZJH 示意视图
    ElidedChip* m_pSummary = nullptr;         // 20261012 ZJH 摘要（会让路）
    ElidedChip* m_pHover = nullptr;           // 20261012 ZJH 悬停坐标（视图交来，悬停不重画视图）
    QPushButton* m_pFit = nullptr;            // 20261012 ZJH 「适配」
    QLabel* m_pStatus = nullptr;              // 20261012 ZJH 设置栏顶上状态（折行）
    QPushButton* m_pImport = nullptr;         // 20261012 ZJH 「导入 DXF…」
    QPushButton* m_pClear = nullptr;          // 20261012 ZJH 「清除」
    ElidedChip* m_pDxfName = nullptr;         // 20261012 ZJH 工件外形文件名
    QCheckBox* m_pFollow = nullptr;           // 20261012 ZJH 跟随目标 Mark 质心
    QDoubleSpinBox* m_pDxfX = nullptr;        // 20261012 ZJH 摆放 X（mm）
    QDoubleSpinBox* m_pDxfY = nullptr;        // 20261012 ZJH 摆放 Y（mm）
    QDoubleSpinBox* m_pDxfDeg = nullptr;      // 20261012 ZJH 转角（度，顺时针为正）
    QCheckBox* m_pRobot = nullptr;            // 20261012 ZJH 显示机械手范围
    QLabel* m_pRobotStageNote = nullptr;      // 20261012 ZJH Q9a 评审 B-M4：机械手平台时那一栏下面的说明（20261028 ZJH P3-h：是小标题后面的 ⓘ，说明在 toolTip 里）
    QDoubleSpinBox* m_pRobotX = nullptr;      // 20261012 ZJH 基座 X
    QDoubleSpinBox* m_pRobotY = nullptr;      // 20261012 ZJH 基座 Y
    QDoubleSpinBox* m_pRobotRMin = nullptr;   // 20261012 ZJH 内半径
    QDoubleSpinBox* m_pRobotRMax = nullptr;   // 20261012 ZJH 外半径
    QLabel* m_pNotes = nullptr;               // 20261012 ZJH 说明（折行）
};

}  // namespace quartz::ui
