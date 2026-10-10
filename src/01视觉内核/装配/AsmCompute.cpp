// 20261010 ZJH Q1-8 装配计算核心（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §5.2、裁定 Q1-e）
#include "AsmCompute.h"
#include "AlignAngle.h"            // align::signedNormDeg：刚体最小二乘的角度归一
#include "AlignOffset.h"           // align::applyOffsetCompensation
#include "AlignPixelToPlatform.h"  // align::imageToPlatform、targetAxisCorrection
#include "AlignSolve.h"            // align::solveAlign / solveGeometry / solveOptimizePoints
#include <QCoreApplication>        // QCoreApplication::translate
#include <cmath>                   // std::fabs
#include <vector>

namespace quartz::assembly {

namespace {

// 20261010 ZJH 失败出口：写原因、返回错误码
AsmErr fail(QString* pDetail, AsmErr eErr, const QString& strWhy) {
    if (pDetail) *pDetail = strWhy;   // 20261010 ZJH 原因
    return eErr;                      // 20261010 ZJH 错误码
}

// 20261010 ZJH 对位库状态 → 英文标识（原因里带上，便于对照对位库的用例；对位引擎那份是它自己文件里的局部函数，这里各写一份）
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
    return QString::number(static_cast<int>(e));   // 20261010 ZJH 越界值：给数字
}

}   // namespace

AsmErr computeAssembly(const AsmComputeIn& in, AsmComputeOut* pOut, QString* pDetail) {
    const int nN = static_cast<int>(in.vecObjects.size());   // 20261010 ZJH 点数 N
    // 20261010 ZJH ① 形状：两侧都有、等长
    if (nN == 0 || in.vecTargets.size() != in.vecObjects.size()) {
        return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "目标 %1 个、对象 %2 个，对不上（每个点要一个目标、一个对象）")
                                                       .arg(in.vecTargets.size()).arg(in.vecObjects.size()));
    }
    if (nN > kAsmMaxPoints) {
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "点数 %1 超过 %2").arg(nN).arg(kAsmMaxPoints));
    }
    // 20261010 ZJH ② 平台：Q1 只有 XYD（其它构型的正逆解在 Q4）
    if (in.plat.eType != align::PlatformType::XYD) {
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "平台类型不是 XYD（其它构型在 Q4）"));
    }
    // 20261010 ZJH ③ 逐点：点号配对、标定有效、定位成功（按点号顺序报第一处）
    for (int i = 0; i < nN; ++i) {
        const AsmPointIn& t = in.vecTargets.at(i);   // 20261010 ZJH 第 i 个点的目标
        const AsmPointIn& o = in.vecObjects.at(i);   // 20261010 ZJH 第 i 个点的对象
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
    // 20261010 ZJH ④ 补偿偏置：applyOffsetCompensation 按 1v1–5v5 求补偿用位姿，且补过的点角度清 0（K-05）——
    // N = 1 要用 Mark 角度求解、N > 5 它不收，这两种有偏置时报配置错（多点 / 单点补偿随 Q2 的补偿变体做）
    const bool bHasOffset = std::fabs(in.offset.dX) > 1e-12 || std::fabs(in.offset.dY) > 1e-12 || std::fabs(in.offset.dD) > 1e-12;
    if (bHasOffset && (nN == 1 || nN > 5)) {
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "补偿偏置只支持 2–5 个点（现在 %1 个点）").arg(nN));
    }
    // 20261010 ZJH ⑤ 对象像素 → 平台（各自标定、对象拍照轴位；不看畸变，Q1 的标定只有 H）
    std::vector<align::CoordPos> vecObj;      // 20261010 ZJH 对象平台坐标
    std::vector<align::Axis3> vecObjAxis;     // 20261010 ZJH 对象拍照轴位
    for (const AsmPointIn& o : in.vecObjects) {
        align::CoordPos pos;   // 20261010 ZJH 平台坐标
        const align::AlignStatus e = align::imageToPlatform(o.calib, in.plat, align::CalibMarkPatternMode::Traditional, o.img, o.axis, &pos);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "拍照位置「%1」像素换平台失败（%2）").arg(o.strPosition, statusText(e)));
        }
        vecObj.push_back(pos);
        vecObjAxis.push_back(o.axis);
    }
    // 20261010 ZJH ⑥ 补偿（N = 2…5；偏置为零时原样、角度保留——与 AlignEngine 同一个函数）
    const align::AlignLayout layout{nN, false};   // 20261010 ZJH 不分离：一个点一对目标 / 对象
    const align::AlignSolveParam solve;           // 20261010 ZJH 缺省求解方式（与 AlignEngine 缺省品种同）
    std::vector<align::CoordPos> vecObjComp = vecObj;   // 20261010 ZJH 补偿后的对象点
    if (nN >= 2 && nN <= 5) {
        align::OffsetCompensationParam ocp;   // 20261010 ZJH 当前组 = 引擎变量里的偏置，基础补偿与下料补偿为零
        ocp.cur = in.offset;
        const align::AlignStatus e = align::applyOffsetCompensation(vecObj, layout, solve, ocp, &vecObjComp, nullptr);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "补偿失败（%1）").arg(statusText(e)));
        }
    }
    // 20261010 ZJH ⑦ 目标像素 → 平台（目标拍照轴位）+ 目标轴修正 T' = T − s⊙(A_obj − A_tar)（目标不随平台）
    align::TargetAxisRule rule;   // 20261010 ZJH 修正规则
    rule.eCase = align::AlignCase::NotSeparate;
    rule.eType = align::PlatformType::XYD;
    rule.eTargetMove = align::TargetMoveType::NoMove;
    std::vector<align::CoordPos> vecTar;   // 20261010 ZJH 修正后的目标点
    for (int i = 0; i < nN; ++i) {
        const AsmPointIn& t = in.vecTargets.at(i);   // 20261010 ZJH 第 i 个目标
        align::CoordPos pos;                          // 20261010 ZJH 平台坐标
        align::AlignStatus e = align::imageToPlatform(t.calib, in.plat, align::CalibMarkPatternMode::Traditional, t.img, t.axis, &pos);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "拍照位置「%1」像素换平台失败（%2）").arg(t.strPosition, statusText(e)));
        }
        align::Vec2 vDelta;   // 20261010 ZJH 修正量
        e = align::targetAxisCorrection(vecObjAxis, t.axis, i, nN, in.plat.sign, rule, &vDelta);
        if (e != align::AlignStatus::Ok) {
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "目标轴修正失败（%1）").arg(statusText(e)));
        }
        vecTar.push_back(align::applyTargetAxisCorrection(pos, vDelta));
    }
    // 20261010 ZJH ⑧ 求解（按点数）
    align::Pose poseProduct;    // 20261010 ZJH 产品偏差
    align::Pose posePlatform;   // 20261010 ZJH 平台偏差
    int nBranch = -1;           // 20261010 ZJH 分支
    align::AlignStatus eSolve = align::AlignStatus::Ok;
    if (nN == 1) {
        // 20261010 ZJH 单点 + 角度：BV 的 1v1 不用角度，这里用（裁定 Q1-e）——几何法，产品偏差角 = 目标角 − 对象角
        const align::Pose po{vecObjComp[0].vPos.dX, vecObjComp[0].vPos.dY, vecObjComp[0].dAngle};
        const align::Pose pt{vecTar[0].vPos.dX, vecTar[0].vPos.dY, vecTar[0].dAngle};
        eSolve = align::solveGeometry(po, pt, solve, align::PlatformType::XYD, false, &poseProduct, &posePlatform);
        nBranch = static_cast<int>(align::SolveBranch::Geometry);
    } else if (nN <= 5) {
        // 20261010 ZJH 2…5：与 AlignEngine FACO 同一个函数、同一组缺省方式
        align::AlignSolveResult res;
        eSolve = align::solveAlign(vecObjComp, vecTar, layout, solve, align::PlatformType::XYD, false, &res);
        poseProduct = res.poseProduct;
        posePlatform = res.posePlatform;
        nBranch = static_cast<int>(res.eBranch);
    } else {
        // 20261010 ZJH 6…8：刚体最小二乘（solveAlign 不收），角度出来是 (−180, 180]，归一成 [−180, 180)
        std::vector<align::Vec2> vecO, vecT;
        for (int i = 0; i < nN; ++i) {
            vecO.push_back(vecObjComp[static_cast<std::size_t>(i)].vPos);
            vecT.push_back(vecTar[static_cast<std::size_t>(i)].vPos);
        }
        eSolve = align::solveOptimizePoints(vecO, vecT, align::AlignMoveType::XYD, align::PlatformType::XYD, align::RigidMethod::AverageDistance,
                                            &poseProduct, &posePlatform);
        poseProduct.dDeg = align::signedNormDeg(poseProduct.dDeg);
        posePlatform.dDeg = align::signedNormDeg(posePlatform.dDeg);
        nBranch = static_cast<int>(align::SolveBranch::Optimize);
    }
    if (eSolve != align::AlignStatus::Ok) {
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "求解失败（%1）").arg(statusText(eSolve)));
    }
    // 20261010 ZJH ⑨ 四个输出量：a0 = 对象拍照轴位（一次拍全部对象，取最后一个）
    align::OutputContext ctx;
    ctx.plat = in.plat;
    ctx.axisBase = vecObjAxis.back();
    AsmComputeOut out;   // 20261010 ZJH 结果
    const align::AlignStatus eOut = align::computeAlignOutputs(poseProduct, posePlatform, ctx, &out.out);
    if (eOut != align::AlignStatus::Ok) {
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "输出换算失败（%1）").arg(statusText(eOut)));
    }
    out.bOverrun = align::isAxisMoveOverRun(out.out.posePlatformDisplay, in.limit);   // 20261010 ZJH ⑩ 超限判 C（有符号、严格不等）
    out.nBranch = nBranch;
    out.nPoints = nN;
    if (pOut) *pOut = out;   // 20261010 ZJH 写出
    return AsmErr::None;     // 20261010 ZJH 成功
}

}   // namespace quartz::assembly
