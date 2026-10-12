// 20261010 ZJH Q1-8 装配计算核心（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.2、裁定 Q1-e）
// 20261011 ZJH Q2a-T1：整条链切成五步纯函数（AsmPipeline），这里只做组合——闭环对位、复检、性能闸门与 Q1 的用例照用这个入口
#include "AsmCompute.h"
#include "AsmPipeline.h"   // 五步

namespace quartz::assembly {

AsmErr computeAssembly(const AsmComputeIn& in, AsmComputeOut* pOut, QString* pDetail) {
    // 20261011 ZJH ① 像素→世界（形状、点号、标定、定位逐点核对，平台只收 XYD）
    AsmWorldPoints world;
    AsmErr e = asmPixelToWorld(in, &world, pDetail);
    if (e != AsmErr::None) return e;   // 20261011 ZJH 点名的失败原样交出
    // 20261011 ZJH ② 补偿（当前组 = 输入里的补偿偏置）
    AsmCompSettings comp;
    comp.cur = in.offset;
    AsmCompensated compensated;
    e = asmCompensate(world, comp, &compensated, pDetail);
    if (e != AsmErr::None) return e;
    // 20261011 ZJH ③ 求解（按点数自动选方法）
    AsmSolved solved;
    e = asmSolve(world, compensated, AsmSolveSettings{}, &solved, pDetail);
    if (e != AsmErr::None) return e;
    // 20261011 ZJH ④ 判定：四个输出量与超限（判 C）；运动输出与判定是同一次换算，这里直接取判定那份
    AsmJudgeSettings judge;
    judge.limit = in.limit;
    AsmJudged judged;
    e = asmJudge(world, solved, judge, &judged, pDetail);
    if (e != AsmErr::None) return e;
    AsmComputeOut out;                 // 20261011 ZJH 结果
    out.out = judged.out;              // 20261011 ZJH P / C / O / A
    out.bOverrun = judged.bOverrun;    // 20261011 ZJH 超限
    out.nBranch = solved.nBranch;      // 20261011 ZJH 求解分支
    out.nPoints = solved.nPoints;      // 20261011 ZJH 点数
    out.poseProductRaw = solved.poseProduct;          // 20261012 ZJH Q7 评审 A-M5：原始产品偏差（这条入口也填）
    out.poseBiasUsed = compensated.poseBiasUsed;      // 20261012 ZJH 这一次扣掉的 EWMA 偏置（这条入口不加，恒为零）
    if (pOut) *pOut = out;             // 20261011 ZJH 写出
    return AsmErr::None;               // 20261011 ZJH 成功
}

}   // namespace quartz::assembly
