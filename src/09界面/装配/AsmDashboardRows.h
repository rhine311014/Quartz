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

namespace quartz::vision {
class Solution;      // 20261011 ZJH Q3-T5 看板跟随（只读）
struct StationDef;   // 20261011 ZJH Q3-T5 生产网格摆不摆
}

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
// 20261011 ZJH XYθ 平台三行；20261011 ZJH Q4-T7 UVW / θXY 按实轴列（轴名 · IK(A) · IK(A) − IK(当前)），转不到一行写原因；机械手在 Q9。
// *pNote（可空）= 脚注：运动输出种类
QVector<AsmMotionRow> asmMotionRows(const assembly::AssemblyDef& def, const AsmStatusView& v, QString* pNote);

// 20261011 ZJH 残差摘要（贴合残差散点下面那一行）
struct AsmResidualSummary {
    int nCount = 0;       // 件数
    int nOutside = 0;     // 门限外件数（|ΔX| 或 |ΔY| 超门限；等于不算）
    double dMaxUm = 0.0;  // 最大 |Δ|（µm，取 |ΔX| 与 |ΔY| 的大者）
    QString strText;      // 一句话
};
AsmResidualSummary asmResidualSummary(const QVector<align::Pose>& vecResiduals, double dLimitMm);

// 20261012 ZJH Q7-T5 EWMA 偏置一行（看板残差散点下、检查器补偿节点页共用）与散点上的 B 十字（设计 §8）
struct AsmEwmaLine {
    bool bMarker = false;     // 散点上画 B 的十字（开着且学过）
    align::Pose poseMarker;   // 十字的位置：不扣 B 时复检会读到的残差（与散点同口径，asmEwmaBiasAsResidual）
    QString strText;          // 一句话
};
// 20261012 ZJH bOn = 补偿节点「EWMA 偏置」开关此刻的值；def 给平台轴向（十字换成残差口径用）
AsmEwmaLine asmEwmaLine(const assembly::AssemblyDef& def, const assembly::AsmEwmaState& ewma, bool bOn);

// 20261011 ZJH 最近触发一行：轮次号（双击跳 B 面工步追踪）+ 与 B 面追踪列表同一份的文字
struct AsmRecentTriggerRow {
    quint64 nRunSeq = 0;   // 轮次号
    AsmTraceListRow row;   // 时刻 / 动作 / 来源 / 结果 / 耗时
};
// 20261011 ZJH vecTrace 最旧在前（追踪环快照）；交回最新在前、至多 nMax 条
QVector<AsmRecentTriggerRow> asmRecentTriggerRows(const QVector<assembly::AsmTraceEntry>& vecTrace, int nMax);

// 20261011 ZJH 「单次触发」发哪个动作：有闭环段发全流程，没有发计算（用最近拍的目标 / 对象 Mark 重算）。*pWhy（可空）= 按钮悬停说明
assembly::AsmAction asmSingleTriggerAction(const assembly::AssemblyDef& def, QString* pWhy);

// 20261011 ZJH Q3-T5 看板跟随的装配工位（设计 §2.1）：左栏选中的是装配工位就看它；是位置 / 记录工位就看它的装配工位；
// 都不是（或归属指向的装配工位已经没了）就看方案里第一个装配工位；方案里没有装配工位交回空串
QString asmDashboardStation(const vision::Solution& sol, const QString& strSelected);
// 20261011 ZJH Q3-T5 生产网格摆不摆这个工位（设计第 6 条「只摆有图的格」）：装配工位（节拍帧、没有图）与记录工位（同相机的重复图）不摆；左栏照旧列全部
bool asmGridShowsStation(const vision::StationDef& st);

}  // namespace quartz::ui
