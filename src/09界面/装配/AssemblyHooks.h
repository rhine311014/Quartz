#pragma once
// ============================================================================
// 20261010 ZJH Q1-13 装配工位界面（阶段板 / 动作条 / 工步追踪）与组合根之间的钩子和界面层数据（设计 §6）。
//
// 分层（TestSourceRules）：09 可以包含 01——本头只含装配库的数据头（触发中枢的完成、工步追踪、引擎变量、装配定义），
// 不含组合根（10应用）的任何东西。钩子由组合根（main.cpp）注入；任何一个为空，界面对应的功能如实说「没接上」，不崩。
// 线程：全部钩子只在界面线程上调（组合根在里面只读快照、经触发中枢发动作，不阻塞）。
// 「这个工位是不是装配工位」不问组合根：看方案里的工位定义（vision::isAssemblyStation）——没装配上的装配工位照样出阶段板，动作条说没装配。
// ============================================================================
#include "AssemblyDef.h"     // assembly::AssemblyDef：拍照位置表（Task 14 改表）
#include "AsmReplay.h"       // 20261011 ZJH Q2a-T8 assembly::AsmCapsule / AsmReplayResult：检查器
#include "ParamSet.h"        // 20261011 ZJH Q2a-T8 abi::ParamSet：检查器的「现在的参数」
#include "AsmTrace.h"        // assembly::AsmTraceEntry：工步追踪
#include "AsmTriggerHub.h"   // assembly::AsmCompletion：最近一次完成
#include "AsmVars.h"         // assembly::AsmVarsData：引擎变量快照（拍照卡片逐行显示）
#include "AsmMachine.h"      // 20261012 ZJH Q8 assembly::AsmMachineScene / AsmMachineDef：机台示意

#include <QSize>         // 20261102 ZJH 第 2 刀 P1：fnImageSize 交回图幅
#include <QString>       // 工位名、品种名
#include <memory>        // 20261025 ZJH P2-b5c：fnRuntime 交回 shared_ptr
#include <QStringList>   // 品种表
#include <QVector>       // 追踪快照
#include <functional>    // std::function：钩子

namespace quartz::assembly {
class AsmRuntime;   // 20261025 ZJH P2-b5c：装配运行时（fnRuntime 交回它）
}

namespace quartz::ui {

// 20261010 ZJH 一个装配工位此刻的状态（阶段板动作条与卡片显示它；组合根经 fnStatus 给）
struct AsmStatusView {
    bool bHasRuntime = false;          // 组合根有这个工位的运行时（假 = 还没装配上：动作条整条灰、说明原因）
    bool bLineRunning = false;         // 20261010 ZJH Q1-15：产线在跑（假 = 装配上了但没启动：动作发不出去，按钮灰、提示先按顶栏「启动」）
    bool bBusy = false;                // 有动作在跑（动作按钮灰）
    QString strBorrower;               // 20261012 ZJH Q6 评审 B-I3：借走中枢的是谁（空 = 没借出；忙时状态词写「<它>占用」，不说成动作在跑）
    // 20261102 ZJH 第 2 刀 P2（U1：品种并进配方）：品种名、品种表、当前品种下标去掉了（品种下拉一起去掉）；换成这份引擎变量是谁的——
    // 配方的资产前缀（AsmVarsStore::owner），界面改补偿 / 基准 / 清零 / 清槽时原样带回去，运行时核对（换过配方就拒）
    QString strVarsOwner;
    assembly::AsmCompletion last;      // 最近一次完成（nReqId == 0 = 开机后还没有动作）
    // 20261106 ZJH 现场简化 P4：最近一次标定（跑完或被 PLC 门当场拒；nTsMs == 0 = 开机后没发过）与标定走位进度（调机页 ② 状态行）
    assembly::AsmCompletion lastCalib;
    int nCalibStep = 0;                // 走到第几步（0 = 还没走）
    int nCalibPlanned = 0;             // 主走位一共几步（0 = 还没算出来）
    quint64 nTraceRev = 0;             // 工步追踪的改动计数（变了才重取追踪）
    assembly::AsmVarsData vars;        // 引擎变量快照（目标 / 对象 Mark、最近输出、残差）
    QStringList lstWarnings;           // 20261011 ZJH Q2a-T8 装配告警（读坏的引擎变量 / 标定、旧标定迁移等；Q1 M2：显示在动作条下）
    QStringList lstLive;               // 20261011 ZJH Q2a-T8 本轮还没收尾时已开跑的节点（开跑顺序；Q1 M5：卡片逐段亮起）
    QVector<align::Pose> vecResiduals;  // 20261011 ZJH Q3-T1 最近成功的复检 / 全流程的残差（最旧在前，至多 50；A 面看板的贴合残差散点）
    bool bRobotLink = false;           // 20261012 ZJH Q9a-T4 有机械手运动输出或机器人请求（阶段板「机器人」按钮可点）
    QString strRobotLink;              // 20261012 ZJH Q9a-T4 机械手链路一句话（文本通道连没连、最近一次请求；一段一行）
};

// 20261010 ZJH 组合根给装配界面的钩子。任何一个为空：对应功能如实提示「没接上」，不崩
struct AssemblyHooks {
    // 20261010 ZJH 手动发一个动作（来源 = 手动）。忙 / 没装配 / 动作非法返回假并写原因（界面标红，不弹框）
    std::function<bool(const QString& strStation, assembly::AsmAction eAction, QString* pErr)> fnFire;
    // 20261010 ZJH 这个装配工位此刻的状态（阶段板上屏时每 200 ms 取一次；只读快照，便宜）
    std::function<AsmStatusView(const QString& strStation)> fnStatus;
    // 20261010 ZJH 最近 50 次触发的工步追踪（最旧在前；fnStatus 给的改动计数变了才取）
    std::function<QVector<assembly::AsmTraceEntry>(const QString& strStation)> fnTrace;
    // 20261102 ZJH 第 2 刀 P2（U1）：换当前品种（fnSelectProduct）去掉了——换型走顶栏配方
    // 20261010 ZJH 改拍照位置表（Task 14）：重生成主干、增删位置工位、记审计。失败方案原样不动。
    // 评审 I2：只交位置行——品种、平台、运动等字段由组合根取方案里现行那份（界面手上缓存的定义可能比方案旧）。
    // 返回真 = 表已进方案（*pErr 非空时是附带告警，例如重装没成）
    std::function<bool(const QString& strStation, const QVector<assembly::AsmPosition>& vecRows, QString* pErr)> fnApplyTable;
    // 20261011 ZJH Q2a-T8 检查器（设计 §5）：这个节点上次在生产轮里的胶囊（没跑过返回假）
    std::function<bool(const QString& strStation, const QString& strNode, assembly::AsmCapsule* pOut)> fnCapsule;
    // 20261011 ZJH Q2a-T8 用上次输入、此刻的参数重放（不拍照、不动平台、不写引擎变量）
    std::function<assembly::AsmReplayResult(const QString& strStation, const QString& strNode)> fnReplay;
    // 20261011 ZJH Q2a-T8 这个节点此刻的参数（运行时参数镜像：与上次用的比，标出改过的）
    std::function<abi::ParamSet(const QString& strStation, const QString& strNode)> fnNodeParams;
    // 20261011 ZJH Q2a-T8 最近的审计行（原样；检查器自己挑这个工位这个节点的参数改动）
    std::function<QStringList(const QString& strStation, const QString& strNode)> fnAudit;
    // 20261011 ZJH Q2a-T11 改卡槽表（设计 §6：挂 / 摘 / 改挂法）。与改位置表同一套：忙时拒（方案不动）→ 改卡槽表、挂进位置工位 / 记录工位、记审计 → 全量重装 → 重铺。
    // 返回真 = 卡槽表已进方案（*pErr 非空时是附带告警，例如重装没成）
    std::function<bool(const QString& strStation, const QVector<assembly::AsmSlot>& vecSlots, QString* pErr)> fnApplySlots;
    // 20261011 ZJH Q2a 评审 I3（设计 §3.2）：改当前品种的一个补偿量（行 = 组号 0–24 / 基础 / 目标，轴 0 X / 1 Y / 2 D）：改引擎变量、落盘、记审计；
    // 当前值从 fnStatus 的引擎变量快照取
    // 20261029 ZJH 审核 A3-2：strProduct = 界面上看到的品种（运行时核对，刚被 PLC 换了就拒，同 fnClearBias）
    // 20261102 ZJH 第 2 刀 P2：改成 strOwner = fnStatus 给的 strVarsOwner（运行时核对，换过配方就拒）；下面三个同
    std::function<bool(const QString& strStation, const QString& strOwner, int nRow, int nAxis, double dValue, QString* pErr)> fnSetOffset;
    // 20261012 ZJH Q7-T5（设计 docs/superpowers/specs/2026-10-12-quartz-q7-recheck-ewma-design.md §6）：清零当前品种的 EWMA 偏置——
    // 整段归零、落盘、记审计（运行时 clearBias）；当前值从 fnStatus 的引擎变量快照取。
    // 20261012 ZJH Q7 评审 A-M4 / B-Q1：strProduct = 界面上看到的品种（运行时核对，刚被 PLC 换了就拒）
    std::function<bool(const QString& strStation, const QString& strOwner, QString* pErr)> fnClearBias;
    // 20261012 ZJH Q8（设计 docs/superpowers/specs/2026-10-12-quartz-q8-machine-schematic-design.md §0.6）机台示意：现算这个装配工位的示意
    //（视野、Mark、基线、旋转中心、运控平台、机械手范围、工件外形与说明；带回机台设置）。机台页上屏时至多每秒调一次，只读不阻塞
    std::function<assembly::AsmMachineScene(const QString& strStation)> fnMachine;
    // 20261012 ZJH Q8 改机台设置（摆放、机械手范围、清掉工件外形）：写方案、置脏、记审计；越界拒收（不钳位，方案不动）
    std::function<bool(const QString& strStation, const assembly::AsmMachineDef& machine, QString* pErr)> fnSetMachine;
    // 20261012 ZJH Q8 导入 DXF：读得出才拷进工位数据目录、写方案、记审计；失败方案不动
    std::function<bool(const QString& strStation, const QString& strSrcPath, QString* pErr)> fnImportDxf;
    // 20261013 ZJH Q9c-T6 记抓取位（阶段板拾取行；设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3.5）：中枢借 → 读运动输出此刻的位姿 →
    // 写进当前品种的引擎变量（下一次「拾取示教」用它，用掉就清）、落盘、记审计 → 还。忙 / 没装配 / 读不到返回假并写原因；*pOut = 记下的位姿（可空）
    std::function<bool(const QString& strStation, align::Axis3* pOut, QString* pErr)> fnRecordGrip;
    // 20261013 ZJH Q9c-T6 清掉一槽拾取示教（检查器拾取求解页）：strProduct = 界面上看到的品种（运行时核对，刚被 PLC 换了就拒）；越界拒；落盘、记审计
    std::function<bool(const QString& strStation, const QString& strOwner, int nSlot, QString* pErr)> fnClearPickSlot;
    // 20261026 ZJH P2-g3 设一个目标+对象位置的基准（引擎变量 refs，当场落盘、记审计；运行画面包一层撤销：一步、只换回基准这一段）
    std::function<bool(const QString& strStation, const QString& strOwner, const QString& strPosition, const align::Pose& pose, QString* pErr)> fnSetReference;
    // 20261102 ZJH 第 2 刀 P1（A8）：位置工位最近一帧的图幅（检查器基准段「用图像中心」用；没有帧给空尺寸）
    std::function<QSize(const QString& strPositionStation)> fnImageSize;
    // 20261025 ZJH P2-b5c：这个工位此刻的运行时（撤销引擎变量 / 标定用；没装配上 = 空；空函数 = 不登记这几类）
    std::function<std::shared_ptr<assembly::AsmRuntime>(const QString& strStation)> fnRuntime;
};

}  // namespace quartz::ui
