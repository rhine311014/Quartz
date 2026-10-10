// 20261011 ZJH Q2a-T1 计算链五步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3）。
// 逻辑从 Q1 的 computeAssembly 原样切开（顺序照 AlignEngine FACO 的 ③⑤⑥⑪⑫）；computeAssembly 改成这五步的组合
#include "AsmPipeline.h"
#include "AlignAngle.h"            // align::signedNormDeg：刚体最小二乘的角度归一
#include "AlignOffset.h"           // align::applyOffsetCompensation
#include "AlignOutput.h"           // align::computeAlignOutputs、isAxisMoveOverRun
#include "AlignPixelToPlatform.h"  // align::imageToPlatform、targetAxisCorrection
#include "AlignSolve.h"            // align::solveAlign / solveGeometry / solveOptimizePoints
#include <QCoreApplication>        // QCoreApplication::translate
#include <cmath>                   // std::fabs

namespace quartz::assembly {

namespace {

// 20261011 ZJH 失败出口：写原因、返回错误码
AsmErr fail(QString* pDetail, AsmErr eErr, const QString& strWhy) {
    if (pDetail) *pDetail = strWhy;   // 20261011 ZJH 原因
    return eErr;                      // 20261011 ZJH 错误码
}

// 20261011 ZJH 对位库状态 → 英文标识（原因里带上，便于对照对位库的用例）
QString statusText(align::AlignStatus e) {
    switch (e) {
    case align::AlignStatus::Ok: return QStringLiteral("Ok");
    case align::AlignStatus::NotSupported: return QStringLiteral("NotSupported");
    case align::AlignStatus::InvalidArgument: return QStringLiteral("InvalidArgument");
    case align::AlignStatus::NotEnoughPoints: return QStringLiteral("NotEnoughPoints");
    case align::AlignStatus::Singular: return QStringLiteral("Singular");
    case align::AlignStatus::CalibInvalid: return QStringLiteral("CalibInvalid");
    case align::AlignStatus::NonFinite: return QStringLiteral("NonFinite");
    case align::AlignStatus::OutOfRange: return QStringLiteral("OutOfRange");
    }
    return QString::number(static_cast<int>(e));   // 20261011 ZJH 越界值：给数字
}

// 20261011 ZJH 缺省求解方式（与 AlignEngine 缺省品种同）与「不分离」布局：一个点一对目标 / 对象
align::AlignLayout layoutOf(int nN) {
    return align::AlignLayout{nN, false};   // 20261011 ZJH N 对、不分离
}

// 20261011 ZJH 平台输出的上下文：平台 + a0
align::OutputContext outputContextOf(const AsmWorldPoints& world) {
    align::OutputContext ctx;    // 20261011 ZJH 上下文（反向开关、贴合轴缺省关）
    ctx.plat = world.plat;       // 20261011 ZJH 平台
    ctx.axisBase = world.a0;     // 20261011 ZJH a0 = 对象拍照轴位
    return ctx;                  // 20261011 ZJH 返回
}

}   // namespace

AsmErr asmPixelToWorld(const AsmComputeIn& in, AsmWorldPoints* pOut, QString* pDetail) {
    const int nN = static_cast<int>(in.vecObjects.size());   // 20261011 ZJH 点数 N
    // 20261011 ZJH ① 形状：两侧都有、等长
    if (nN == 0 || in.vecTargets.size() != in.vecObjects.size()) {
        return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "目标 %1 个、对象 %2 个，对不上（每个点要一个目标、一个对象）")
                                                       .arg(in.vecTargets.size()).arg(in.vecObjects.size()));
    }
    if (nN > kAsmMaxPoints) {
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "点数 %1 超过 %2").arg(nN).arg(kAsmMaxPoints));
    }
    // 20261011 ZJH ② 平台：XYD（其它构型的正逆解在 Q4）
    if (in.plat.eType != align::PlatformType::XYD) {
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "平台类型不是 XYD（其它构型在 Q4）"));
    }
    // 20261011 ZJH ③ 逐点：点号配对、标定有效、定位成功（按点号顺序报第一处）
    for (int i = 0; i < nN; ++i) {
        const AsmPointIn& t = in.vecTargets.at(i);   // 20261011 ZJH 第 i 个点的目标
        const AsmPointIn& o = in.vecObjects.at(i);   // 20261011 ZJH 第 i 个点的对象
        if (t.nPoint != o.nPoint) {
            return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "第 %1 个点的目标点号 %2 与对象点号 %3 对不上").arg(i + 1).arg(t.nPoint).arg(o.nPoint));
        }
        for (const AsmPointIn* p : {&t, &o}) {
            if (!p->calib.bValid) {
                return fail(pDetail, AsmErr::NoCalib, QCoreApplication::translate("AsmCompute", "拍照位置「%1」（点 %2）没有有效标定").arg(p->strPosition).arg(p->nPoint));
            }
            if (!p->bValid) {
                return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "拍照位置「%1」（点 %2）没有定位成功的 Mark").arg(p->strPosition).arg(p->nPoint));
            }
        }
    }
    AsmWorldPoints w;   // 20261011 ZJH 结果
    w.plat = in.plat;   // 20261011 ZJH 平台
    // 20261011 ZJH ④ 对象像素 → 平台（各自标定、对象拍照轴位；不看畸变，标定只有 H）
    for (const AsmPointIn& o : in.vecObjects) {
        align::CoordPos pos;   // 20261011 ZJH 平台坐标
        const align::AlignStatus e = align::imageToPlatform(o.calib, in.plat, align::CalibMarkPatternMode::Traditional, o.img, o.axis, &pos);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "拍照位置「%1」像素换平台失败（%2）").arg(o.strPosition, statusText(e)));
        }
        w.vecObj.push_back(pos);           // 20261011 ZJH 对象点
        w.vecObjAxis.push_back(o.axis);    // 20261011 ZJH 对象拍照轴位
        w.vecPoints.push_back(o.nPoint);   // 20261011 ZJH 点号
        w.lstObjPos << o.strPosition;      // 20261011 ZJH 位置名
    }
    // 20261011 ZJH ⑤ 目标像素 → 平台（目标拍照轴位）+ 目标轴修正 T' = T − s⊙(A_obj − A_tar)（目标不随平台）
    align::TargetAxisRule rule;   // 20261011 ZJH 修正规则
    rule.eCase = align::AlignCase::NotSeparate;
    rule.eType = align::PlatformType::XYD;
    rule.eTargetMove = align::TargetMoveType::NoMove;
    for (int i = 0; i < nN; ++i) {
        const AsmPointIn& t = in.vecTargets.at(i);   // 20261011 ZJH 第 i 个目标
        align::CoordPos pos;                          // 20261011 ZJH 平台坐标
        align::AlignStatus e = align::imageToPlatform(t.calib, in.plat, align::CalibMarkPatternMode::Traditional, t.img, t.axis, &pos);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "拍照位置「%1」像素换平台失败（%2）").arg(t.strPosition, statusText(e)));
        }
        align::Vec2 vDelta;   // 20261011 ZJH 修正量
        e = align::targetAxisCorrection(w.vecObjAxis, t.axis, i, nN, in.plat.sign, rule, &vDelta);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "目标轴修正失败（%1）").arg(statusText(e)));
        }
        w.vecTar.push_back(align::applyTargetAxisCorrection(pos, vDelta));   // 20261011 ZJH 修正后的目标点
        w.lstTarPos << t.strPosition;                                        // 20261011 ZJH 位置名
    }
    w.a0 = w.vecObjAxis.back();   // 20261011 ZJH ⑥ a0 = 对象拍照轴位（一次拍全部对象，取最后一个）
    if (pOut) *pOut = w;          // 20261011 ZJH 写出
    return AsmErr::None;          // 20261011 ZJH 成功
}

AsmErr asmCompensate(const AsmWorldPoints& world, const AsmCompSettings& set, AsmCompensated* pOut, QString* pDetail) {
    const int nN = static_cast<int>(world.vecObj.size());   // 20261011 ZJH 点数 N
    AsmCompensated c;       // 20261011 ZJH 结果：缺省原样
    c.vecObj = world.vecObj;
    c.vecTar = world.vecTar;
    // 20261011 ZJH applyOffsetCompensation 按 1v1–5v5 求补偿用位姿，补过的点角度清 0（K-05）——
    // N = 1 要用 Mark 角度求解、N > 5 它不收，这两种有偏置时报配置错（Q2a-T2 换成新口径）
    const bool bHasOffset = std::fabs(set.cur.dX) > 1e-12 || std::fabs(set.cur.dY) > 1e-12 || std::fabs(set.cur.dD) > 1e-12;
    if (bHasOffset && (nN == 1 || nN > 5)) {
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "补偿偏置只支持 2–5 个点（现在 %1 个点）").arg(nN));
    }
    if (nN >= 2 && nN <= 5) {
        align::OffsetCompensationParam ocp;   // 20261011 ZJH 当前组 = 补偿量，基础补偿与下料补偿为零
        ocp.cur = set.cur;
        const align::AlignSolveParam solve;   // 20261011 ZJH 缺省求解方式（与 AlignEngine 缺省品种同）
        const align::AlignStatus e = align::applyOffsetCompensation(world.vecObj, layoutOf(nN), solve, ocp, &c.vecObj, nullptr);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "补偿失败（%1）").arg(statusText(e)));
        }
        if (bHasOffset) c.used = set.cur;     // 20261011 ZJH 实际加上的量
    }
    if (pOut) *pOut = c;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

AsmErr asmSolve(const AsmWorldPoints& world, const AsmCompensated& comp, const AsmSolveSettings& set, AsmSolved* pOut, QString* pDetail) {
    Q_UNUSED(set);   // 20261011 ZJH Q2a 只有「自动」一种方法（参数留给以后：强制刚体等）
    const int nN = static_cast<int>(comp.vecObj.size());   // 20261011 ZJH 点数 N
    if (nN == 0 || comp.vecTar.size() != comp.vecObj.size()) {
        return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "目标 %1 个、对象 %2 个，对不上（每个点要一个目标、一个对象）")
                                                       .arg(comp.vecTar.size()).arg(comp.vecObj.size()));
    }
    const align::AlignSolveParam solve;   // 20261011 ZJH 缺省求解方式
    AsmSolved s;                          // 20261011 ZJH 结果
    s.nPoints = nN;
    align::AlignStatus eSolve = align::AlignStatus::Ok;
    if (nN == 1) {
        // 20261011 ZJH 单点 + 角度：BV 的 1v1 不用角度，这里用（裁定 Q1-e）——几何法，产品偏差角 = 目标角 − 对象角
        const align::Pose po{comp.vecObj[0].vPos.dX, comp.vecObj[0].vPos.dY, comp.vecObj[0].dAngle};
        const align::Pose pt{comp.vecTar[0].vPos.dX, comp.vecTar[0].vPos.dY, comp.vecTar[0].dAngle};
        eSolve = align::solveGeometry(po, pt, solve, align::PlatformType::XYD, false, &s.poseProduct, &s.posePlatform);
        s.nBranch = static_cast<int>(align::SolveBranch::Geometry);
    } else if (nN <= 5) {
        // 20261011 ZJH 2…5：与 AlignEngine FACO 同一个函数、同一组缺省方式
        align::AlignSolveResult res;
        eSolve = align::solveAlign(comp.vecObj, comp.vecTar, layoutOf(nN), solve, align::PlatformType::XYD, false, &res);
        s.poseProduct = res.poseProduct;
        s.posePlatform = res.posePlatform;
        s.nBranch = static_cast<int>(res.eBranch);
    } else {
        // 20261011 ZJH 6…8：刚体最小二乘（solveAlign 不收），角度出来是 (−180, 180]，归一成 [−180, 180)
        std::vector<align::Vec2> vecO, vecT;
        for (int i = 0; i < nN; ++i) {
            vecO.push_back(comp.vecObj[static_cast<std::size_t>(i)].vPos);
            vecT.push_back(comp.vecTar[static_cast<std::size_t>(i)].vPos);
        }
        eSolve = align::solveOptimizePoints(vecO, vecT, align::AlignMoveType::XYD, align::PlatformType::XYD, align::RigidMethod::AverageDistance,
                                            &s.poseProduct, &s.posePlatform);
        s.poseProduct.dDeg = align::signedNormDeg(s.poseProduct.dDeg);
        s.posePlatform.dDeg = align::signedNormDeg(s.posePlatform.dDeg);
        s.nBranch = static_cast<int>(align::SolveBranch::Optimize);
    }
    if (eSolve != align::AlignStatus::Ok) {
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "求解失败（%1）").arg(statusText(eSolve)));
    }
    Q_UNUSED(world);       // 20261011 ZJH 世界点里的位置名留给以后的点名（现在求解失败不分点）
    if (pOut) *pOut = s;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

AsmErr asmJudge(const AsmWorldPoints& world, const AsmSolved& solved, const AsmJudgeSettings& set, AsmJudged* pOut, QString* pDetail) {
    AsmJudged j;   // 20261011 ZJH 结果
    const align::AlignStatus eOut = align::computeAlignOutputs(solved.poseProduct, solved.posePlatform, outputContextOf(world), &j.out);
    if (eOut != align::AlignStatus::Ok) {
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "输出换算失败（%1）").arg(statusText(eOut)));
    }
    j.bOverrun = align::isAxisMoveOverRun(j.out.posePlatformDisplay, set.limit);                     // 20261011 ZJH 超限判 C（有符号、严格不等）
    j.bPrecOk = align::isAlignPrecisionFinished(j.out.poseProduct, j.out.posePlatformDisplay, set.prec);   // 20261011 ZJH 精度内（与闭环同一口径）
    if (pOut) *pOut = j;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

AsmErr asmMotionOut(const AsmWorldPoints& world, const AsmSolved& solved, align::AlignOutputs* pOut, QString* pDetail) {
    align::AlignOutputs o;   // 20261011 ZJH P / C / O / A
    const align::AlignStatus eOut = align::computeAlignOutputs(solved.poseProduct, solved.posePlatform, outputContextOf(world), &o);
    if (eOut != align::AlignStatus::Ok) {
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "输出换算失败（%1）").arg(statusText(eOut)));
    }
    if (pOut) *pOut = o;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

}   // namespace quartz::assembly
