#pragma once
// ============================================================================
// 20261102 ZJH 第 2 刀 P1（对照 docs/界面与原型操作对照-2026-11-02.md A8；用户 11-02 拍 D4）：目标+对象位置的基准面板。
// 原来设基准只在装配向导第 4 步，三个数框填完还要再点「填入」才生效——新建方案 / 加工位建出来的上料工位不进向导，
// 再进向导是空白新建，现场就没地方设基准（运行时却报「去向导第 4 步设」，死路）。
// 现在抽成一个面板：检查器选中「拍照定位·对象」工步时常驻一段、向导第 4 步用同一个。每个目标+对象位置一行：
//   一句基准说明 ·「设为基准（当前这件）」·「用图像中心」· X / Y / θ 三个数框（改完离开数框、或停手 0.8 s 就写进去，没有「填入」）。
// 写进去走钩子（运行画面包过撤销：一次一步、只换回基准这一段；运行时核对这份引擎变量是谁的、落盘、记审计）。
// 线程：只在界面线程上用
// ============================================================================
#include "AlignTypes.h"    // align::Pose：要设的基准
#include "AssemblyDef.h"   // assembly::AssemblyDef / AsmPosition：哪些位置是目标+对象
#include "AsmVars.h"       // assembly::AsmVarsData：此刻的引擎变量（基准在 refs 里）

#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QWidget>
#include <functional>

class QDoubleSpinBox;  // 20261102 ZJH 三个数框
class QTimer;          // 20261102 ZJH 停手 0.8 s 生效的计时器
class QVBoxLayout;     // 20261102 ZJH 一个位置一行的竖排

namespace quartz::ui {

// 20261102 ZJH 面板要的三个钩子（宿主给；为空的那项对应按钮灰着、悬停说没接上）
struct AsmRefPanelHooks {
    // 20261102 ZJH 此刻的引擎变量快照与它是谁的（*pOwner：当前那一份的标识，设基准时原样交回给运行时核对）；没装配上返回假
    std::function<bool(const QString& strStation, assembly::AsmVarsData* pOut, QString* pOwner)> fnVarsOf;
    // 20261102 ZJH 设一个位置的基准（strOwner = fnVarsOf 交出的那个标识；对不上运行时拒）。失败返回假并写原因
    std::function<bool(const QString& strStation, const QString& strOwner, const QString& strPosition, const align::Pose& pose, QString* pErr)> fnSetReference;
    // 20261102 ZJH 位置工位最近一帧的图幅（「用图像中心」用；没有帧给空尺寸）
    std::function<QSize(const QString& strPositionStation)> fnImageSize;
};

// 20261102 ZJH 目标+对象位置的基准面板（检查器与向导第 4 步共用）
class AsmRefPanel : public QWidget {
    Q_OBJECT
public:
    explicit AsmRefPanel(QWidget* pParent = nullptr);  // 20261102 ZJH 构造：空面板（没有目标+对象位置就没有行）
    void setHooks(const AsmRefPanelHooks& hooks);      // 20261102 ZJH 换钩子并刷一次
    // 20261102 ZJH 换装配工位 / 定义：目标+对象位置一个一行（位置与位置工位都没变不重摆，正在输入的数不丢）
    void setStation(const QString& strStation, const assembly::AssemblyDef& def);
    // 20261102 ZJH 宿主此刻不让设（空 = 能设）：按钮与数框灰着、悬停写这句
    void setBlocked(const QString& strWhy);
    void refresh();                                    // 20261102 ZJH 按此刻的引擎变量刷说明与数框（正在输入 / 改了没交的那一行数框不动）
    bool hasRows() const { return !m_lstRows.isEmpty(); }   // 20261102 ZJH 有没有目标+对象位置（没有 = 宿主不必露这一段）

    // ---- 20261102 ZJH 用例口子（与用户点、敲同一条路）----
    QString rowText(const QString& strPosition) const;          // 20261102 ZJH 那一行的基准说明（没有这一行 = 空）
    bool pressUi(const QString& strPosition, int nMode);        // 20261102 ZJH 按「设为基准（当前这件）」0 /「用图像中心」1；灰着或没有返回假
    // 20261102 ZJH 在三个数框里敲数再离开（与用户敲完按 Tab 同一条路：改了才写）；灰着或没有返回假
    bool typeSpinsUi(const QString& strPosition, double dX, double dY, double dDeg);
    // 20261102 ZJH 只敲数不离开（停手 0.8 s 后自己写进去；用例验「停手生效」）
    bool nudgeSpinUi(const QString& strPosition, int nAxis, double dValue);
    // 20261102 ZJH 只离开数框、不改数（与用户点进数框又 Tab 出去同一条路：没改过不写——不然离开空数框会把 (0, 0, 0) 写成基准）
    bool leaveSpinUi(const QString& strPosition);
    bool spinsEnabled(const QString& strPosition) const;        // 20261102 ZJH 那一行的数框能不能改
    bool hasPendingEdit() const { return !m_strPending.isEmpty(); }   // 有改了还没写进去的数（停手计时中）

signals:
    // 20261102 ZJH 设成 / 设不成的一句（宿主写进自己的提示行；级别 0 普通 / 1 成功 / 2 警告 / 3 错误）
    void message(const QString& strText, int nLevel);
    void referenceChanged();   // 20261102 ZJH 基准设上了（宿主刷试跑门、卡片角标）

private:
    void rebuildRows();                                    // 20261102 ZJH 按 m_lstRows 重摆各行（旧行先藏、推到下一拍删）
    QWidget* rowOf(const QString& strPosition) const;      // 20261102 ZJH 某个位置那一行（没有 / 等着删的 = 空）
    QDoubleSpinBox* spinOf(const QString& strPosition, int nAxis) const;   // 20261102 ZJH 那一行第 nAxis 个数框（0 X / 1 Y / 2 θ）
    void onSpinEdited(const QString& strPosition);         // 20261102 ZJH 用户改了某行的数：记下、开始停手计时
    void commitSpins(const QString& strPosition);          // 20261102 ZJH 把那一行三个数写成基准（改过才写；和现在的基准一样不写）
    void setReference(const QString& strPosition, int nMode);   // 20261102 ZJH 按模式取位姿（0 当前这件 / 1 图像中心 / 2 三个数框）并写进去
    QString positionStationOf(const assembly::AsmPosition& p) const;   // 20261102 ZJH 位置工位名（没写按装配工位名拼，同向导）

    AsmRefPanelHooks m_hooks;           // 20261102 ZJH 宿主的钩子
    QString m_strStation;               // 20261102 ZJH 当前装配工位
    assembly::AssemblyDef m_def;        // 20261102 ZJH 它的定义（位置表）
    QStringList m_lstRows;              // 20261102 ZJH 摆着的行对应的位置（名|位置工位；没变不重摆）
    QString m_strBlocked;               // 20261102 ZJH 宿主不让设的原因（空 = 能设）
    QSet<QString> m_setDirty;           // 20261102 ZJH 用户改过数、还没写进去的位置（停手计时 / 离开数框时才写；刷新不覆盖它们的数框）
    QString m_strPending;               // 20261102 ZJH 停手计时等着写的位置（空 = 没有）
    bool m_bFilling = false;            // 20261102 ZJH 正在由程序填数框（valueChanged 不算用户改动）
    // 20261102 ZJH 评审 Spec a1：界面上显示的这份引擎变量是谁的（最近一次刷新时记下）——写的时候交它，不交写那一刻现取的：
    // 现取的永远对得上，换配方之后旧界面敲的数就会写进新配方；刷新时发现换了（owner 变了），改了没写的数作废
    QString m_strOwnerShown;
    bool m_bOwnerKnown = false;         // 20261102 ZJH 记下过 owner（没装配上时没有）
    QVBoxLayout* m_pLay = nullptr;      // 20261102 ZJH 一个位置一行的竖排
    QTimer* m_pIdle = nullptr;          // 20261102 ZJH 停手 0.8 s 生效
};

}  // namespace quartz::ui
