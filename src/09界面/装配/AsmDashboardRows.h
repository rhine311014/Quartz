#pragma once
// ============================================================================
// 20261011 ZJH Q3-T4 装配看板的显示文字（设计 docs/superpowers/specs/2026-10-11-quartz-q3-a-face-design.md §1.3；纯函数，见 TestAsmDashboardRows.cpp）。
// 看板（AsmDashboard）只管摆，文字与算术都在这里：本节拍判定、世界引导量、运动输出（目标 A 与增量 A − 当前）、残差摘要、
// 最近触发（复用 B 面追踪列表的一行，两处说法一致）、单次触发发哪个动作。
// ============================================================================
#include "AsmBoardRows.h"    // AsmTraceListRow / asmTraceListRow（最近触发与 B 面同一份）
#include "AssemblyHooks.h"   // AsmStatusView

#include <QString>
#include <QVector>

namespace quartz::ui {

// 20261011 ZJH 本节拍判定
struct AsmVerdictLines {
    bool bHasRun = false;   // 开机后触发过
    bool bOk = false;       // 最近一次判定
    QString strHead;        // 大字：「OK」「NG」「还没有触发」
    QString strDetail;      // 「全流程 · 手动 · 请求 #12 · 闭环 2 次」
    QString strReason;      // NG 的原因（OK 时为空）
};
AsmVerdictLines asmVerdictLines(const AsmStatusView& v);

// 20261011 ZJH 一行「名 · 值」
struct AsmValueRow {
    QString strName;    // 「ΔX」
    QString strValue;   // 「0.0123 mm」；没有为「—」
};
// 20261011 ZJH 世界引导量：引擎变量里最近一次的产品偏差 P（ΔX / ΔY 4 位 mm、Δθ 3 位 °）；没算过三行都是「—」
QVector<AsmValueRow> asmGuidanceRows(const AsmStatusView& v);

// 20261011 ZJH 运动输出一行
struct AsmMotionRow {
    QString strAxis;     // 「X」「Y」「θ」（直线驱动时「D」）
    QString strTarget;   // 绝对目标 A
    QString strDelta;    // 本次增量 A − 当前（带正负号）；没有当前轴位 / 没算过为「—」
};
// 20261011 ZJH XYθ 平台三行；平台不是 XYθ 时一行写出处（UVW 在 Q4、机械手在 Q9）。*pNote（可空）= 脚注：运动输出种类
QVector<AsmMotionRow> asmMotionRows(const assembly::AssemblyDef& def, const AsmStatusView& v, QString* pNote);

// 20261011 ZJH 残差摘要（贴合残差散点下面那一行）
struct AsmResidualSummary {
    int nCount = 0;       // 件数
    int nOutside = 0;     // 门限外件数（|ΔX| 或 |ΔY| 超门限；等于不算）
    double dMaxUm = 0.0;  // 最大 |Δ|（µm，取 |ΔX| 与 |ΔY| 的大者）
    QString strText;      // 一句话
};
AsmResidualSummary asmResidualSummary(const QVector<align::Pose>& vecResiduals, double dLimitMm);

// 20261011 ZJH 最近触发一行：轮次号（双击跳 B 面工步追踪）+ 与 B 面追踪列表同一份的文字
struct AsmRecentTriggerRow {
    quint64 nRunSeq = 0;   // 轮次号
    AsmTraceListRow row;   // 时刻 / 动作 / 来源 / 结果 / 耗时
};
// 20261011 ZJH vecTrace 最旧在前（追踪环快照）；交回最新在前、至多 nMax 条
QVector<AsmRecentTriggerRow> asmRecentTriggerRows(const QVector<assembly::AsmTraceEntry>& vecTrace, int nMax);

// 20261011 ZJH 「单次触发」发哪个动作：有闭环段发全流程，没有发计算（用最近拍的目标 / 对象 Mark 重算）。*pWhy（可空）= 按钮悬停说明
assembly::AsmAction asmSingleTriggerAction(const assembly::AssemblyDef& def, QString* pWhy);

}  // namespace quartz::ui
