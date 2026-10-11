#pragma once
// ============================================================================
// 20261012 ZJH Q5-T7 装配向导第 4 步「一键调优」（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §4、裁定 Q5-R8）。
// 一个装配工位名下的位置工位与记录工位里，每个卡尺 / 找圆 / 拟合直线按它所在工位的最近一帧 touchTune（ROI 不动，估阈值、极性、最小分数），
// 有变化的写进方案（Solution::setParams：整批校验、审计、热更新；一个工具一次）。没图的工位整个跳过并点名「先拍一次」。
// 20261012 ZJH Q5 评审 A-4 / A-5：「最近一帧」改成「按最近一帧试跑一轮的结果」——工具读的是图像源处理之后（转灰度、帧组取第几帧）
// 或预处理之后的图，跟着定位基准走的工具 ROI 在参考系里：调之前取它真读的那张（imageFrom 的键），跟随基准的先把 ROI 换到这一帧
// （那一轮记下的它的输入基准；没有就跳过并点名）。试跑由调用方做（组合根：AsmTuneJob，本地执行器），本文件只按结果算、写方案。
// 纯逻辑：不碰界面。线程：界面线程（写方案）
// ============================================================================
#include "Solution.h"       // vision::Solution
#include "ToolRegistry.h"   // 规格缺省与写参校验

#include <HalconCpp.h>   // HImage：各工位试跑写出的图
#include <QHash>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>
#include <functional>

namespace quartz::assembly {

// 20261012 ZJH 一个能调的工具
struct AsmTuneTarget {
    QString strStation;   // 位置工位 / 记录工位
    QString strNode;      // 工具名
    QString strType;      // Caliper / FindCircle / FitLine
};

// 20261012 ZJH Q5 评审 A-4 / A-5：一个工位按最近一帧试跑一轮的结果（调用方给；没图 / 没跑成 bOk = 假、strWhy 说原因）
struct AsmTuneRun {
    bool bOk = false;                             // 跑成了
    QString strWhy;                               // 没跑成的原因（「没有图，先拍一次」/ 执行器报的错）
    QHash<QString, HalconCpp::HImage> images;     // 「节点.字段」→ 这一轮写出的图（LocalRunResult::images）
    QHash<QString, QVariantList> inputBases;      // 节点 → 它这一轮看到的输入基准（位姿六元组，RunReport::inputBases）
};

// 20261012 ZJH 一次一键调优的汇总
struct AsmAutoTuneReport {
    QStringList lstLines;   // 逐个工具一行（调了什么 / 已是合适的值 / 没调的原因），没跑成的工位各一行
    int nTuned = 0;         // 写了参数的工具
    int nUnchanged = 0;     // 已是合适的值（不写）
    int nSkipped = 0;       // 跳过的工具：所在工位没跑成（没图……），或跟着的基准这一轮没有（20261012 ZJH Q5 评审 A-5）
    int nFailed = 0;        // 没调成（读的图这一轮没有 / 量不到边 / 边太弱 / 预检或写参被拒）
    QVector<AsmTuneTarget> vecWritten;   // 20261012 ZJH Q5 评审 B-7：真写了参数的工具（组合根据此刷新编辑器工作区与设置窗口）
};

// 20261012 ZJH 装配工位 strAsm 名下能调的工具：按位置表顺序，每个位置先位置工位、再它的记录工位（几个位置共用的工位只列一次）；
// 停用的不算。不是装配工位 / 定义读不出 = 空
QVector<AsmTuneTarget> asmTuneTargets(const vision::Solution& sol, const QString& strAsm);

// 20261012 ZJH Q5 评审 A-4：asmTuneTargets 涉及的工位（去重、按出现顺序）——调用方按它逐个试跑
QStringList asmTuneStations(const vision::Solution& sol, const QString& strAsm);

// 20261012 ZJH 一键调优。fnRun(工位) = 这个工位按最近一帧试跑一轮的结果（每个工位只取一次；20261012 ZJH Q5 评审 A-4 / A-5 由「最近一帧」改来）
AsmAutoTuneReport asmAutoTune(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strAsm,
                              const std::function<AsmTuneRun(const QString& strStation)>& fnRun);

// 20261012 ZJH 汇总一句话：「调了 3 个；已合适 1 个；跳过 2 个；没调成 1 个」（为零的项不写，调了几个总写）
QString asmAutoTuneSummary(const AsmAutoTuneReport& r);

}   // namespace quartz::assembly
