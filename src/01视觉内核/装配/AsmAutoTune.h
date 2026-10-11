#pragma once
// ============================================================================
// 20261012 ZJH Q5-T7 装配向导第 4 步「一键调优」（设计 docs/superpowers/specs/2026-10-12-quartz-q5-easytouch-design.md §4、裁定 Q5-R8）。
// 一个装配工位名下的位置工位与记录工位里，每个卡尺 / 找圆 / 拟合直线按它所在工位的最近一帧 touchTune（ROI 不动，估阈值、极性、最小分数），
// 有变化的写进方案（Solution::setParams：整批校验、审计、热更新；一个工具一次）。没图的工位整个跳过并点名「先拍一次」。
// 纯逻辑：帧由调用方给（组合根取运行画面记录缓存里的那张），不碰界面。线程：界面线程（写方案）
// ============================================================================
#include "Solution.h"       // vision::Solution
#include "ToolRegistry.h"   // 规格缺省与写参校验

#include <HalconCpp.h>   // HImage：各工位最近一帧
#include <QString>
#include <QStringList>
#include <QVector>
#include <functional>

namespace quartz::assembly {

// 20261012 ZJH 一个能调的工具
struct AsmTuneTarget {
    QString strStation;   // 位置工位 / 记录工位
    QString strNode;      // 工具名
    QString strType;      // Caliper / FindCircle / FitLine
};

// 20261012 ZJH 一次一键调优的汇总
struct AsmAutoTuneReport {
    QStringList lstLines;   // 逐个工具一行（调了什么 / 已是合适的值 / 没调的原因），没图的工位各一行
    int nTuned = 0;         // 写了参数的工具
    int nUnchanged = 0;     // 已是合适的值（不写）
    int nSkipped = 0;       // 所在工位没图、跳过的工具
    int nFailed = 0;        // 没调成（量不到边 / 边太弱 / 预检或写参被拒）
};

// 20261012 ZJH 装配工位 strAsm 名下能调的工具：按位置表顺序，每个位置先位置工位、再它的记录工位（几个位置共用的工位只列一次）；
// 停用的不算。不是装配工位 / 定义读不出 = 空
QVector<AsmTuneTarget> asmTuneTargets(const vision::Solution& sol, const QString& strAsm);

// 20261012 ZJH 一键调优。fnImage(工位) = 这个工位最近一帧（未初始化 = 没图；每个工位只取一次）
AsmAutoTuneReport asmAutoTune(vision::Solution* pSol, const vision::ToolRegistry& registry, const QString& strAsm,
                              const std::function<HalconCpp::HImage(const QString& strStation)>& fnImage);

// 20261012 ZJH 汇总一句话：「调了 3 个；已合适 1 个；没图跳过 2 个（先拍一次）；没调成 1 个」（为零的项不写，调了几个总写）
QString asmAutoTuneSummary(const AsmAutoTuneReport& r);

}   // namespace quartz::assembly
