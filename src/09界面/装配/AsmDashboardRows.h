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
AsmVerdictLines asmVerdictLines(const AsmStatusView& v);  // 20261031 ZJH 由最近一次完成算出本节拍判定的几行字

// 20261011 ZJH 一行「名 · 值」
struct AsmValueRow {
    QString strName;    // 「ΔX」
    QString strValue;   // 「0.0123 mm」；没有为「—」
};
// 20261011 ZJH 世界引导量：引擎变量里最近一次的产品偏差 P（ΔX / ΔY 4 位 mm、Δθ 3 位 °）；没算过三行都是「—」。
// 20261013 ZJH Q9c-T6 只拾取（没有核心段）：最近一次拾取的料偏差（料相对示教，平台坐标）；没拾取过三行都是「—」
QVector<AsmValueRow> asmGuidanceRows(const assembly::AssemblyDef& def, const AsmStatusView& v);

// 20261011 ZJH 运动输出一行
struct AsmMotionRow {
    QString strAxis;     // 「X」「Y」「θ」（直线驱动时「D」）
    QString strTarget;   // 绝对目标 A
    QString strDelta;    // 本次增量 A − 当前（带正负号）；没有当前轴位 / 没算过为「—」
};
// 20261011 ZJH XYθ 平台三行；20261011 ZJH Q4-T7 UVW / θXY 按实轴列（轴名 · IK(A) · IK(A) − IK(当前)），转不到一行写原因；20261012 ZJH Q9a 机械手按控制器 X / Y / Rz 列（同实轴那一支）。
// *pNote（可空）= 脚注：运动输出种类。
// 20261013 ZJH Q9c-T6 只拾取：目标 = 最近一次的抓取位姿（只算不走，裁定 Q9c-R7），没有增量（脚注说明）
QVector<AsmMotionRow> asmMotionRows(const assembly::AssemblyDef& def, const AsmStatusView& v, QString* pNote);

// 20261011 ZJH 残差摘要（贴合残差散点下面那一行）
struct AsmResidualSummary {
    int nCount = 0;       // 件数
    int nOutside = 0;     // 门限外件数（|ΔX| 或 |ΔY| 超门限；等于不算）
    double dMaxUm = 0.0;  // 最大 |Δ|（µm，取 |ΔX| 与 |ΔY| 的大者）
    QString strText;      // 一句话
};
// 20261031 ZJH 残差摘要：件数、门限外件数、最大 |Δ| 与一句话（门限单位 mm）
AsmResidualSummary asmResidualSummary(const QVector<align::Pose>& vecResiduals, double dLimitMm);

// 20261012 ZJH Q7-T5 EWMA 偏置一行（看板残差散点下、检查器补偿节点页共用）与散点上「不扣 B」的十字（设计 §8）
struct AsmEwmaLine {
    bool bMarker = false;     // 散点上画十字（开着且学过）
    align::Pose poseMarker;   // 十字的位置：不扣 B 时复检会读到的残差（与散点同口径，asmEwmaBiasAsResidual）
    bool bWarn = false;       // 20261012 ZJH Q7 评审 B-M7：B 顶到了总量限幅（扣不全了，警示色）
    QString strText;          // 一句话
};
// 20261012 ZJH psComp = 补偿节点此刻的参数（开关、总量限幅）；bHasRuntime = 装配工位装配上了；def 给平台轴向与有没有复检段。
// 20261012 ZJH Q7 评审 B-M1–M3 / B-M7 / A-M7 / A-Q2：没装配上、没生成复检段、只记了最近一次 E、到了总量限幅、上次归零、B 学了多久各有说法
AsmEwmaLine asmEwmaLine(const assembly::AssemblyDef& def, const assembly::AsmEwmaState& ewma, const abi::ParamSet& psComp, bool bHasRuntime);
// 20261012 ZJH Q7 评审 B-M4：B（或 E）的界面写法「(X, Y) µm、D°」——与残差摘要、门限框同用 µm
QString asmEwmaUmText(const align::Pose& pose);

// 20261012 ZJH Q7 评审 B-I1：残差散点的量程只按门限与残差点算（不让十字撑大量程、把收敛后的点压成一团）；
// 十字落在量程外时钉在画区边上（poseMarkerShown），bMarkerPinned 置真
struct AsmScatterRange {
    double dRangeMm = 0.0;        // 半边量程（mm）：门限 × 1.5 与最远残差点 × 1.1 的大者
    bool bMarkerPinned = false;   // 十字在量程外（钉边画）
    align::Pose poseMarkerShown;  // 十字画的位置（钉过边的；量程内就是原样）
};
// 20261031 ZJH 残差散点的量程与十字画的位置（十字不撑大量程，出界钉边）
AsmScatterRange asmScatterRange(const QVector<align::Pose>& vecPoints, double dLimitMm, bool bMarker, const align::Pose& poseMarker);

// 20261011 ZJH 最近触发一行：轮次号（双击跳 B 面工步追踪）+ 与 B 面追踪列表同一份的文字
struct AsmRecentTriggerRow {
    quint64 nRunSeq = 0;   // 轮次号
    AsmTraceListRow row;   // 时刻 / 动作 / 来源 / 结果 / 耗时
};
// 20261011 ZJH vecTrace 最旧在前（追踪环快照）；交回最新在前、至多 nMax 条
QVector<AsmRecentTriggerRow> asmRecentTriggerRows(const QVector<assembly::AsmTraceEntry>& vecTrace, int nMax);

// 20261013 ZJH Q9c 评审 B-M4：世界引导量那一段的标题——有核心段说产品偏差 P，只拾取说料偏差（下面的数换成了拾取的）
QString asmGuidanceTitle(const assembly::AssemblyDef& def);
// 20261013 ZJH Q10a-T6（设计 docs/superpowers/specs/2026-10-13-quartz-q10a-sync-capture-design.md §3、§5）：看板「拍照」一行——最近一次拍照（追踪里最新的、
// 拍照节点带逐位置子步的那一条）：「拍照 n 台 · 最慢出帧 x ms · 偏差 y ms」；戳了没出帧的台数另说；还没有写「—」
// 20261014 ZJH Q10a 评审 B-I5 / B-I6：取最近跑过的拍照节点（一条追踪里也从后往前），数位置；没有子步说「没有戳出相机」；还没拍过说「还没有」
QString asmShotSummary(const QVector<assembly::AsmTraceEntry>& vecTrace);
// 20261011 ZJH 「单次触发」发哪个动作：有闭环段发全流程，没有发计算（用最近拍的目标 / 对象 Mark 重算）。*pWhy（可空）= 按钮悬停说明。
// 20261013 ZJH Q9c-T6 只拾取：发「拾取」（拍料 → 算抓取位姿）
assembly::AsmAction asmSingleTriggerAction(const assembly::AssemblyDef& def, QString* pWhy);

// 20261011 ZJH Q3-T5 看板跟随的装配工位（设计 §2.1）：左栏选中的是装配工位就看它；是位置 / 记录工位就看它的装配工位；
// 都不是（或归属指向的装配工位已经没了）就看方案里第一个装配工位；方案里没有装配工位交回空串
QString asmDashboardStation(const vision::Solution& sol, const QString& strSelected);
// 20261011 ZJH Q3-T5 生产网格摆不摆这个工位（设计第 6 条「只摆有图的格」）：装配工位（节拍帧、没有图）与记录工位（同相机的重复图）不摆；左栏照旧列全部
bool asmGridShowsStation(const vision::StationDef& st);

}  // namespace quartz::ui
