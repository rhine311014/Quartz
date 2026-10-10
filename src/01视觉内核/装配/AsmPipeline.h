#pragma once
// 20261011 ZJH Q2a-T1 计算链五步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3）：
//   像素→世界 → 补偿 → 对位求解 → 超限与精度判定 → 运动输出。都是纯函数（只读输入、写输出），主干的五个工步节点、
//   闭环对位、复检、重放都调这同一套；computeAssembly 是五步的组合（Q1 的用例与性能闸门照用）。
// 数据在步与步之间用结构体传：点号升序、目标对象等长；a0（输出基准轴位）显式放在世界点里（Q1 是隐式取「最后一个对象」）。
#include "AsmCompute.h"   // AsmPointIn、AsmComputeIn、AsmComputeOut、AsmErr
#include "AlignIterate.h"  // align::AlignPrecision
#include <QString>
#include <QVector>
#include <vector>

namespace quartz::assembly {

// 20261011 ZJH 像素→世界的输出：每个点的对象 / 目标平台坐标（目标已做目标轴修正）
struct AsmWorldPoints {
    QVector<int>                 vecPoints;    // 点号（升序）
    QStringList                  lstObjPos;    // 对象拍照位置名（报错点名用，与点号同序）
    QStringList                  lstTarPos;    // 目标拍照位置名
    std::vector<align::CoordPos> vecObj;       // 对象平台坐标（补偿前）
    std::vector<align::CoordPos> vecTar;       // 目标平台坐标（已做目标轴修正：目标不随平台）
    std::vector<align::Axis3>    vecObjAxis;   // 对象拍照轴位
    align::Axis3                 a0;           // 输出基准轴位 = 对象拍照轴位（一次拍全部对象，取最后一个点的）
    align::PlatformParam         plat;         // 平台
};

// 20261011 ZJH 补偿设置（Q2a-T2 扩成全变体：组号、方向开关、目标补偿、八字）
struct AsmCompSettings {
    align::OffsetEntry cur;   // 当前补偿组的量（Mark 坐标系；mm / °）
};

// 20261011 ZJH 补偿的输出
struct AsmCompensated {
    std::vector<align::CoordPos> vecObj;   // 补偿后的对象点
    std::vector<align::CoordPos> vecTar;   // 补偿后的目标点（目标补偿关时与输入相同）
    align::OffsetEntry           used;     // 实际加上的补偿量（界面与重放显示用）
};

// 20261011 ZJH 求解设置
struct AsmSolveSettings {
    int nMethod = 0;   // 求解方法：0 自动（按点数：1 单点 + 角度、2…5 solveAlign、6…8 刚体）
};

// 20261011 ZJH 求解的输出（原始量，未乘轴向）
struct AsmSolved {
    align::Pose poseProduct;    // 产品偏差（原始）
    align::Pose posePlatform;   // 平台偏差（原始）
    int         nBranch = -1;   // 求解分支（solveAlign 的 SolveBranch 整数值；N = 1 几何、N ≥ 6 最优化）
    int         nPoints = 0;    // 点数 N
};

// 20261011 ZJH 判定设置
struct AsmJudgeSettings {
    align::AxisMoveLimit  limit;   // 超限（判 C，有符号、严格不等）
    align::AlignPrecision prec;    // 精度（判产品偏差 P 与平台偏差 C 的绝对值；nMaxTimes 不用）
};

// 20261011 ZJH 判定的输出
struct AsmJudged {
    align::AlignOutputs out;              // P / C / O / A（与运动输出那一步同一次换算）
    bool                bOverrun = false;  // 超限
    bool                bPrecOk = false;   // 已在精度内（不用再动）
};

// 20261011 ZJH ① 像素→世界：形状与点号配对、标定有效、定位成功逐点核对（点名第一处），平台只收 XYD
AsmErr asmPixelToWorld(const AsmComputeIn& in, AsmWorldPoints* pOut, QString* pDetail);
// 20261011 ZJH ② 补偿：对对象点（与可选的目标点）加补偿量
AsmErr asmCompensate(const AsmWorldPoints& world, const AsmCompSettings& set, AsmCompensated* pOut, QString* pDetail);
// 20261011 ZJH ③ 对位求解：按点数选方法
AsmErr asmSolve(const AsmWorldPoints& world, const AsmCompensated& comp, const AsmSolveSettings& set, AsmSolved* pOut, QString* pDetail);
// 20261011 ZJH ④ 超限与精度判定：computeAlignOutputs 得 C → 超限；|P|、|C| ≤ 精度 → 已到位
AsmErr asmJudge(const AsmWorldPoints& world, const AsmSolved& solved, const AsmJudgeSettings& set, AsmJudged* pOut, QString* pDetail);
// 20261011 ZJH ⑤ 运动输出：computeAlignOutputs → A（绝对目标轴位）、O、增量 A − a0（XYD；UVW 在 Q4、机械手在 Q9）
AsmErr asmMotionOut(const AsmWorldPoints& world, const AsmSolved& solved, align::AlignOutputs* pOut, QString* pDetail);

}   // namespace quartz::assembly
