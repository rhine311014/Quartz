// 20261011 ZJH Q2a-T1 计算链五步（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §3）。
// 逻辑从 Q1 的 computeAssembly 原样切开（顺序照 AlignEngine FACO 的 ③⑤⑥⑪⑫）；computeAssembly 改成这五步的组合
#include "AsmPipeline.h"
#include "AsmCalibCore.h"          // 20261011 ZJH Q2a-T5 asmCalibMirrored：镜像标定的角度
#include "AsmStageMotion.h"        // 20261011 ZJH Q4-T4 asmStageInverseError：转不到的说法
#include "AlignAngle.h"            // align::signedNormDeg：刚体最小二乘的角度归一；rotateShiftDeg：EWMA 偏置绕质心转再平移（Q7）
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
    switch (e) {  // 20261031 ZJH 按状态逐个对照
    case align::AlignStatus::Ok: return QStringLiteral("Ok");  // 20261031 ZJH 成功
    case align::AlignStatus::NotSupported: return QStringLiteral("NotSupported");  // 20261031 ZJH 不支持
    case align::AlignStatus::InvalidArgument: return QStringLiteral("InvalidArgument");  // 20261031 ZJH 参数不合法
    case align::AlignStatus::NotEnoughPoints: return QStringLiteral("NotEnoughPoints");  // 20261031 ZJH 点数不够
    case align::AlignStatus::Singular: return QStringLiteral("Singular");                // 20261031 ZJH 矩阵奇异
    case align::AlignStatus::CalibInvalid: return QStringLiteral("CalibInvalid");        // 20261031 ZJH 标定无效
    case align::AlignStatus::NonFinite: return QStringLiteral("NonFinite");              // 20261031 ZJH 出现非有限数
    case align::AlignStatus::OutOfRange: return QStringLiteral("OutOfRange");       // 20261031 ZJH 超出范围
    case align::AlignStatus::NoSolution: return QStringLiteral("NoSolution");       // 20261011 ZJH Q4 平台正解无实根
    case align::AlignStatus::Inconsistent: return QStringLiteral("Inconsistent");   // 20261011 ZJH Q4 四轴读数矛盾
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

// 20261011 ZJH 1 / 6…8 个点的补偿（装配自己的口径，设计 §3.2；BV 只定义了 1v1–5v5，且补完清角度）：
//   产品坐标系：N = 1 原点 = 对象点、角 = 对象 Mark 角；N ≥ 2 原点 = 对象点质心、角 = 点 1 → 点 2 的方向角；
//   Mark 坐标系（0）：绕产品原点转 dD → 每点平移 R(α + dD)·(dx, dy)（沿转后的产品角）；
//   平台坐标系（1）：绕平台原点（旋转中心，平台坐标的原点）转 dD → 直接平移 (dx, dy)；
//   混合（2）：旋转同 Mark 坐标系、平移同平台坐标系；
//   角度一律加 dD（不清 0：单点求解要用角度）；辅助点随主点做同样的变换
void compensateFreePoints(const std::vector<align::CoordPos>& vecIn, const align::OffsetEntry& off, align::OffsetCoordType eCoord,
                          std::vector<align::CoordPos>* pOut) {
    const std::size_t nCount = vecIn.size();   // 20261011 ZJH 点数
    align::Vec2 vOrigin{0.0, 0.0};             // 20261011 ZJH 产品原点
    double dAlpha = 0.0;                       // 20261011 ZJH 产品角（度）
    if (nCount == 1) {  // 20261031 ZJH 单点
        vOrigin = vecIn[0].vPos;               // 20261011 ZJH 单点：点本身
        dAlpha = vecIn[0].dAngle;              // 20261011 ZJH 单点：Mark 角
    } else if (nCount >= 2) {                  // 20261031 ZJH 两点及以上
        for (const align::CoordPos& p : vecIn) vOrigin = vOrigin + p.vPos;   // 20261011 ZJH 质心
        // 20261031 ZJH 累加和除以点数得质心
        vOrigin = align::Vec2{vOrigin.dX / static_cast<double>(nCount), vOrigin.dY / static_cast<double>(nCount)};
        const align::Vec2 v12 = vecIn[1].vPos - vecIn[0].vPos;                // 20261011 ZJH 点 1 → 点 2
        // 20261031 ZJH 点 1 到点 2 连线的方向角（弧度转度）
        dAlpha = std::atan2(v12.dY, v12.dX) * 180.0 / 3.14159265358979323846;
    }
    const bool bAboutProduct = eCoord != align::OffsetCoordType::PlatformCoord;   // 20261011 ZJH Mark / 混合：绕产品原点转
    const align::Vec2 vCenter = bAboutProduct ? vOrigin : align::Vec2{0.0, 0.0};  // 20261011 ZJH 旋转中心
    const align::Vec2 vDxy{off.dX, off.dY};                                        // 20261011 ZJH 平移量
    // 20261011 ZJH Mark 坐标系沿转后的产品角平移；平台 / 混合直接平移
    const align::Vec2 vMove = eCoord == align::OffsetCoordType::MarkCoord ? align::rotateDeg(vDxy, dAlpha + off.dD) : vDxy;
    auto xf = [&](const align::Vec2& p) { return vCenter + align::rotateDeg(p - vCenter, off.dD) + vMove; };   // 20261011 ZJH 一个点的变换
    std::vector<align::CoordPos> vecOut;   // 20261011 ZJH 结果
    for (const align::CoordPos& p : vecIn) {         // 20261031 ZJH 逐点做同一个变换
        align::CoordPos q = p;                       // 20261011 ZJH 拷一份
        q.vPos = xf(p.vPos);                         // 20261011 ZJH 主点
        q.dAngle = p.dAngle + off.dD;                // 20261011 ZJH 角度加 dD
        for (std::size_t k = 0; k < q.arrAux.size(); ++k) {  // 20261031 ZJH 逐个辅助点
            q.arrAux[k] = xf(p.arrAux[k]);           // 20261011 ZJH 辅助点同变换
            q.arrAuxAngle[k] = p.arrAuxAngle[k] + off.dD;    // 20261031 ZJH 辅助点角度也加 dD
        }
        vecOut.push_back(q);    // 20261031 ZJH 收下这一点
    }
    if (pOut) *pOut = vecOut;   // 20261011 ZJH 写出
}

// 20261011 ZJH Q2a-T5 交给像素 → 平台的那一份像点：标定带镜像（H 行列式 < 0）时图里的角度先取反——
// 对位库按 θ_P = θ_img + φ 换角度，镜像时图里转向与平台相反，应当是 φ − θ_img（设计 §4.3）。只影响单点（N ≥ 2 的角度来自点的几何）
align::CoordPos imageForCalib(const AsmPointIn& p) {
    align::CoordPos img = p.img;                            // 20261011 ZJH 拷一份
    if (asmCalibMirrored(p.calib)) img.dAngle = -img.dAngle;   // 20261011 ZJH 镜像：角度取反
    return img;                                             // 20261011 ZJH 交回
}

// 20261014 ZJH Q10b-T3 这个点换算用的平台：工位平台，相机安装换成这个点的（固定 / 随动 / 眼在手上）
align::PlatformParam platOf(const align::PlatformParam& plat, const AsmPointIn& p) {
    align::PlatformParam r = plat;   // 20261014 ZJH 拷一份
    r.eCam = p.eCam;                 // 20261014 ZJH 换成这个点的相机安装
    return r;                        // 20261014 ZJH 交回
}

}   // namespace

// 20261031 ZJH 计算第一步：核形状与配置，把目标、对象像素换到平台坐标，目标再做轴修正
AsmErr asmPixelToWorld(const AsmComputeIn& in, AsmWorldPoints* pOut, QString* pDetail) {
    const int nN = static_cast<int>(in.vecObjects.size());   // 20261011 ZJH 点数 N
    // 20261011 ZJH ① 形状：两侧都有、等长
    if (nN == 0 || in.vecTargets.size() != in.vecObjects.size()) {
        // 20261031 ZJH 原因：两侧各几个
        return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "目标 %1 个、对象 %2 个，对不上（每个点要一个目标、一个对象）")
                                                       .arg(in.vecTargets.size()).arg(in.vecObjects.size()));
    }
    if (nN > kAsmMaxPoints) {  // 20261031 ZJH 点数超上限
        // 20261031 ZJH 原因：点数超上限
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "点数 %1 超过 %2").arg(nN).arg(kAsmMaxPoints));
    }
    // 20261011 ZJH ② 逻辑平台：XYD。20261011 ZJH Q4：UVW / θXY 是物理平台（工位定义的 stage），只在运动输出层换算，逻辑平台照样是 XYD
    if (in.plat.eType != align::PlatformType::XYD) {
        // 20261031 ZJH 原因：逻辑平台只认 XYD
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "逻辑平台类型不是 XYD（UVW / θXY 在工位定义的物理平台里，运动输出层换算）"));
    }
    // 20261011 ZJH ③ 逐点：点号配对、标定有效、定位成功（按点号顺序报第一处）
    for (int i = 0; i < nN; ++i) {
        const AsmPointIn& t = in.vecTargets.at(i);   // 20261011 ZJH 第 i 个点的目标
        const AsmPointIn& o = in.vecObjects.at(i);   // 20261011 ZJH 第 i 个点的对象
        if (t.nPoint != o.nPoint) {                  // 20261031 ZJH 同一序号的目标与对象点号要一样
            // 20261031 ZJH 原因：点名第几个点与两边点号
            return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "第 %1 个点的目标点号 %2 与对象点号 %3 对不上").arg(i + 1).arg(t.nPoint).arg(o.nPoint));
        }
        for (const AsmPointIn* p : {&t, &o}) {       // 20261031 ZJH 目标与对象各核一次
            if (!p->calib.bValid) {                  // 20261031 ZJH 标定无效
                // 20261031 ZJH 原因：点名位置与点号
                return fail(pDetail, AsmErr::NoCalib, QCoreApplication::translate("AsmCompute", "拍照位置「%1」（点 %2）没有有效标定").arg(p->strPosition).arg(p->nPoint));
            }
            if (!p->bValid) {                        // 20261031 ZJH 没定位成功
                // 20261031 ZJH 原因：点名位置与点号
                return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "拍照位置「%1」（点 %2）没有定位成功的 Mark").arg(p->strPosition).arg(p->nPoint));
            }
        }
    }
    AsmWorldPoints w;   // 20261011 ZJH 结果
    w.plat = in.plat;   // 20261011 ZJH 平台
    // 20261011 ZJH ④ 对象像素 → 平台（各自标定、对象拍照轴位；不看畸变，标定只有 H）
    for (const AsmPointIn& o : in.vecObjects) {
        align::CoordPos pos;   // 20261011 ZJH 平台坐标
        // 20261014 ZJH Q10b-T3 按这个点的相机安装换算
        const align::AlignStatus e = align::imageToPlatform(o.calib, platOf(in.plat, o), align::CalibMarkPatternMode::Traditional, imageForCalib(o), o.axis, &pos);
        if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 换算失败
            // 20261031 ZJH 原因：点名位置与对位库状态
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "拍照位置「%1」像素换平台失败（%2）").arg(o.strPosition, statusText(e)));
        }
        w.vecObj.push_back(pos);           // 20261011 ZJH 对象点
        w.vecObjAxis.push_back(o.axis);    // 20261011 ZJH 对象拍照轴位
        w.vecPoints.push_back(o.nPoint);   // 20261011 ZJH 点号
        w.lstObjPos << o.strPosition;      // 20261011 ZJH 位置名
    }
    // 20261011 ZJH ⑤ 目标像素 → 平台（目标拍照轴位）+ 目标轴修正 T' = T − s⊙(A_obj − A_tar)（目标不随平台）
    align::TargetAxisRule rule;   // 20261011 ZJH 修正规则
    rule.eCase = align::AlignCase::NotSeparate;  // 20261031 ZJH 不分离
    rule.eType = align::PlatformType::XYD;       // 20261031 ZJH 逻辑平台 XYD
    rule.eTargetMove = align::TargetMoveType::NoMove;  // 20261031 ZJH 目标不随平台走
    for (int i = 0; i < nN; ++i) {                   // 20261031 ZJH 逐个目标换算再修正
        const AsmPointIn& t = in.vecTargets.at(i);   // 20261011 ZJH 第 i 个目标
        align::CoordPos pos;                          // 20261011 ZJH 平台坐标
        // 20261014 ZJH Q10b-T3 按这个点的相机安装换算（轴修正照旧：换算出的平台坐标总是相对拍照时的旋转中心）
        align::AlignStatus e = align::imageToPlatform(t.calib, platOf(in.plat, t), align::CalibMarkPatternMode::Traditional, imageForCalib(t), t.axis, &pos);
        if (e != align::AlignStatus::Ok) {            // 20261031 ZJH 换算失败
            // 20261031 ZJH 原因：点名位置与对位库状态
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "拍照位置「%1」像素换平台失败（%2）").arg(t.strPosition, statusText(e)));
        }
        align::Vec2 vDelta;   // 20261011 ZJH 修正量
        // 20261031 ZJH 按对象拍照轴位与目标拍照轴位之差算目标轴修正量
        e = align::targetAxisCorrection(w.vecObjAxis, t.axis, i, nN, in.plat.sign, rule, &vDelta);
        if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 修正失败
            // 20261031 ZJH 原因：带对位库状态
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "目标轴修正失败（%1）").arg(statusText(e)));
        }
        w.vecTar.push_back(align::applyTargetAxisCorrection(pos, vDelta));   // 20261011 ZJH 修正后的目标点
        w.lstTarPos << t.strPosition;                                        // 20261011 ZJH 位置名
    }
    w.a0 = w.vecObjAxis.back();   // 20261011 ZJH ⑥ a0 = 对象拍照轴位（一次拍全部对象，取最后一个）
    if (pOut) *pOut = w;          // 20261011 ZJH 写出
    return AsmErr::None;          // 20261011 ZJH 成功
}

// 20261031 ZJH 计算第二步：按补偿设置补对象点（2–5 点照 BV，其余自己的口径），再做八字、目标补偿与 EWMA 偏置
AsmErr asmCompensate(const AsmWorldPoints& world, const AsmCompSettings& set, AsmCompensated* pOut, QString* pDetail) {
    const int nN = static_cast<int>(world.vecObj.size());   // 20261011 ZJH 点数 N
    AsmCompensated c;       // 20261011 ZJH 结果：缺省原样
    c.vecObj = world.vecObj;  // 20261031 ZJH 对象点先照抄
    c.vecTar = world.vecTar;  // 20261031 ZJH 目标点先照抄
    const align::AlignLayout layout = layoutOf(nN);   // 20261011 ZJH 不分离：N 对
    const align::AlignSolveParam solve;               // 20261011 ZJH 缺省求解方式（补偿用位姿与 AlignEngine 缺省品种同）
    // 20261011 ZJH ① 配置核对：坐标系只认 0–4；对角（3 / 4）与八字只在 2 个点上有定义（BV 也只定义了 2v2）
    const int nCoord = static_cast<int>(set.eCoord);   // 20261011 ZJH 坐标系整数值
    if (nCoord < 0 || nCoord > static_cast<int>(align::OffsetCoordType::MarkCoordDiagonal2)) {  // 20261031 ZJH 坐标系超出 0–4
        // 20261031 ZJH 原因：点名坐标系值
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "补偿坐标系 %1 不认识（只认 0–4）").arg(nCoord));
    }
    // 20261031 ZJH 补偿坐标系是不是对角类（3 或 4）
    const bool bDiagonal = set.eCoord == align::OffsetCoordType::MarkCoordDiagonal || set.eCoord == align::OffsetCoordType::MarkCoordDiagonal2;
    if (bDiagonal && nN != 2) {  // 20261031 ZJH 对角补偿却不是 2 个点
        // 20261031 ZJH 原因：对角补偿只支持 2 个点
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "对角补偿（类型 %1）只支持 2 个点（现在 %2 个点）").arg(nCoord).arg(nN));
    }
    if (set.eight.bEnable && nN != 2) {  // 20261031 ZJH 八字开着却不是 2 个点
        // 20261031 ZJH 原因：八字只支持 2 个点
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "八字补偿只支持 2 个点（现在 %1 个点）").arg(nN));
    }
    // 20261011 ZJH ② 合成补偿量（当前组 + 基础，先逐轴取反、后 XY 对调）；两组都是零就不补（BV isOffsetCompensationNeeded 同口径）
    const bool bNeeded = align::isOffsetCompensationNeeded(set.cur, set.base);
    // 20261031 ZJH 要补才合成补偿量（当前组加基础，按标志取反、对调）
    if (bNeeded) c.used = align::composeOffset(set.cur, set.base, align::OffsetEntry{}, false, set.flags);
    // 20261011 ZJH ③ 对象补偿
    if (nN >= 2 && nN <= 5) {
        // 20261011 ZJH 2…5：照 BV（逐位相同；补过的点角度清 0，K-05）
        align::OffsetCompensationParam ocp;   // 20261011 ZJH BV 的补偿参数
        ocp.cur = set.cur;                    // 20261031 ZJH 当前组补偿量
        ocp.base = set.base;                  // 20261031 ZJH 基础补偿量
        ocp.flags = set.flags;                // 20261031 ZJH 取反与对调标志
        ocp.eCoord = set.eCoord;              // 20261031 ZJH 补偿坐标系
        ocp.size = set.size;                  // 20261031 ZJH 产品尺寸
        ocp.nPositionMode = set.nPositionMode;  // 20261031 ZJH 位置模式
        // 20261031 ZJH 照 BV 的补偿函数补对象点
        const align::AlignStatus e = align::applyOffsetCompensation(world.vecObj, layout, solve, ocp, &c.vecObj, nullptr);
        if (e == align::AlignStatus::Singular && nN >= 4) {  // 20261031 ZJH 4 / 5 点奇异：多半是点号编法不对
            // 20261011 ZJH 4 / 5 点的补偿用位姿取两组对边中点连线的交点：点号要按 BV 口径编（Z 字），绕一圈编号时两条连线重合、求不出
            return fail(pDetail, AsmErr::ComputeFailed,
                        QCoreApplication::translate("AsmCompute", "补偿失败：%1 个点求不出补偿用的产品位姿——补偿时点号要按 1 左上、2 右上、3 左下、4 右下编（不是绕一圈）").arg(nN));
        }
        if (e != align::AlignStatus::Ok) {  // 20261031 ZJH 其余失败
            // 20261031 ZJH 原因：带对位库状态
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "补偿失败（%1）").arg(statusText(e)));
        }
    } else if (bNeeded) {                   // 20261031 ZJH 1 点或 6–8 点且要补：走自己的同口径实现
        // 20261011 ZJH 1 / 6…8：装配自己的同口径实现（BV 只定义了 1v1–5v5，且清掉角度——单点求解要用角度）
        compensateFreePoints(world.vecObj, c.used, set.eCoord, &c.vecObj);
    }
    // 20261011 ZJH ④ 八字（只 N = 2，接在补偿之后，与 BV Case1 同序）：两侧前两点的平台距离差 → ΔY → 对象沿补偿用产品角平移
    if (set.eight.bEnable) {
        double dTarDist = 0.0, dObjDist = 0.0, dDeltaY = 0.0;   // 20261011 ZJH 目标距离、对象距离、ΔY
        // 20261031 ZJH 量目标两点的平台距离
        align::AlignStatus e = align::eightShapeMarkDistance(world.vecTar, layout, &dTarDist);
        // 20261031 ZJH 量对象两点的平台距离
        if (e == align::AlignStatus::Ok) e = align::eightShapeMarkDistance(c.vecObj, layout, &dObjDist);
        // 20261031 ZJH 两距离之差换成 ΔY
        if (e == align::AlignStatus::Ok) e = align::eightShapeDeltaY(dTarDist, dObjDist, set.eight, &dDeltaY);
        std::vector<align::CoordPos> vecEight;   // 20261011 ZJH 八字后的对象点
        // 20261031 ZJH 对象沿补偿用产品角平移 ΔY
        if (e == align::AlignStatus::Ok) e = align::applyEightShape(c.vecObj, layout, solve, dDeltaY, &vecEight);
        if (e != align::AlignStatus::Ok) {       // 20261031 ZJH 八字某一步失败
            // 20261031 ZJH 原因：带对位库状态
            return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "八字补偿失败（%1）").arg(statusText(e)));
        }
        c.vecObj = vecEight;   // 20261011 ZJH 换上
    }
    // 20261011 ZJH ⑤ 目标补偿：目标点（主点与辅助点）在平台坐标系里整体平移 vTarget，角度不动——对象最后落在「目标 + vTarget」。
    // 20261102 ZJH 只取目标补偿的物理含义，不做「先减、输出时再按指令口径加回」（K-22）那种两步算法
    if (set.bTargetComp) {
        for (align::CoordPos& t : c.vecTar) {                      // 20261031 ZJH 每个目标点整体平移
            t.vPos = t.vPos + set.vTarget;                         // 20261011 ZJH 主点
            for (align::Vec2& a : t.arrAux) a = a + set.vTarget;   // 20261011 ZJH 辅助点同步
        }
    }
    // 20261012 ZJH Q7 ⑥ EWMA 偏置：目标整体做「−B」——绕目标点质心转 −B_θ、再平移 −B_xy（主点、辅助点、角度一起），
    // 对象最后落在「理想 − B」。转心取目标质心：对位求解刚体路径以对象质心为转心，对齐后两者一阶一致（裁定 Q7-R2）
    const bool bBiasNonZero = set.poseBias.dX != 0.0 || set.poseBias.dY != 0.0 || set.poseBias.dDeg != 0.0;   // 20261012 ZJH B 不是零
    if (set.bBias && bBiasNonZero && !c.vecTar.empty()) {  // 20261031 ZJH 开了偏置、B 不是零、有目标点
        align::Vec2 vCenter{0.0, 0.0};   // 20261012 ZJH 目标点质心（转心）
        for (const align::CoordPos& t : c.vecTar) vCenter = vCenter + t.vPos;  // 20261031 ZJH 累加目标主点
        vCenter = vCenter * (1.0 / static_cast<double>(c.vecTar.size()));      // 20261031 ZJH 除以点数得质心
        const align::Vec2 vShift{-set.poseBias.dX, -set.poseBias.dY};   // 20261012 ZJH 平移 −B_xy
        const double dTurnDeg = -set.poseBias.dDeg;                     // 20261012 ZJH 转 −B_θ
        for (align::CoordPos& t : c.vecTar) {  // 20261031 ZJH 每个目标点做同样的转加平移
            t.vPos = align::rotateShiftDeg(t.vPos, dTurnDeg, vShift, vCenter);   // 20261012 ZJH 主点
            t.dAngle += dTurnDeg;                                                // 20261012 ZJH 主点角度跟着转
            for (std::size_t k = 0; k < t.arrAux.size(); ++k) {                 // 20261012 ZJH 辅助点同步（同⑤）
                t.arrAux[k] = align::rotateShiftDeg(t.arrAux[k], dTurnDeg, vShift, vCenter);  // 20261031 ZJH 辅助点绕同一转心转再平移
                t.arrAuxAngle[k] += dTurnDeg;  // 20261031 ZJH 辅助点角度跟着转
            }
        }
        c.poseBiasUsed = set.poseBias;   // 20261012 ZJH 记下这一次加上的 B（补偿工步的输出、胶囊）
    }
    if (pOut) *pOut = c;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 计算第三步：求产品位姿与平台位姿（单点几何、2–5 点 BV、6 点起或选了刚体走刚体最小二乘）
AsmErr asmSolve(const AsmWorldPoints& world, const AsmCompensated& comp, const AsmSolveSettings& set, AsmSolved* pOut, QString* pDetail) {
    const int nN = static_cast<int>(comp.vecObj.size());   // 20261011 ZJH 点数 N
    if (nN == 0 || comp.vecTar.size() != comp.vecObj.size()) {  // 20261031 ZJH 两侧个数对不上或为空
        // 20261031 ZJH 原因：两侧各几个
        return fail(pDetail, AsmErr::MissingMarks, QCoreApplication::translate("AsmCompute", "目标 %1 个、对象 %2 个，对不上（每个点要一个目标、一个对象）")
                                                       .arg(comp.vecTar.size()).arg(comp.vecObj.size()));
    }
    // 20261011 ZJH 方法：0 自动（按点数）；1 刚体最小二乘（2 点起都用刚体，不用 BV 的 solveAlign 分支）
    if (set.nMethod != 0 && set.nMethod != 1) {
        // 20261031 ZJH 原因：点名求解方法
        return fail(pDetail, AsmErr::Config, QCoreApplication::translate("AsmCompute", "求解方法 %1 不认识（0 自动、1 刚体）").arg(set.nMethod));
    }
    const bool bRigid = nN >= 6 || (set.nMethod == 1 && nN >= 2);   // 20261011 ZJH 走刚体最小二乘
    const align::AlignSolveParam solve;   // 20261011 ZJH 缺省求解方式
    AsmSolved s;                          // 20261011 ZJH 结果
    s.nPoints = nN;                       // 20261031 ZJH 记下点数
    align::AlignStatus eSolve = align::AlignStatus::Ok;  // 20261031 ZJH 求解结果状态
    if (nN == 1) {                        // 20261031 ZJH 单点
        // 20261011 ZJH 单点 + 角度：BV 的 1v1 不用角度，这里用（裁定 Q1-e）——几何法，产品偏差角 = 目标角 − 对象角
        const align::Pose po{comp.vecObj[0].vPos.dX, comp.vecObj[0].vPos.dY, comp.vecObj[0].dAngle};
        // 20261031 ZJH 目标位姿（含角度）
        const align::Pose pt{comp.vecTar[0].vPos.dX, comp.vecTar[0].vPos.dY, comp.vecTar[0].dAngle};
        // 20261031 ZJH 几何法求产品位姿与平台位姿
        eSolve = align::solveGeometry(po, pt, solve, align::PlatformType::XYD, false, &s.poseProduct, &s.posePlatform);
        s.nBranch = static_cast<int>(align::SolveBranch::Geometry);  // 20261031 ZJH 记下走的是几何分支
    } else if (!bRigid) {  // 20261031 ZJH 2–5 点且没选刚体
        // 20261011 ZJH 2…5：与 AlignEngine FACO 同一个函数、同一组缺省方式
        align::AlignSolveResult res;
        // 20261031 ZJH 与 AlignEngine 同一个求解函数
        eSolve = align::solveAlign(comp.vecObj, comp.vecTar, layoutOf(nN), solve, align::PlatformType::XYD, false, &res);
        s.poseProduct = res.poseProduct;  // 20261031 ZJH 产品位姿
        s.posePlatform = res.posePlatform;  // 20261031 ZJH 平台位姿
        s.nBranch = static_cast<int>(res.eBranch);  // 20261031 ZJH 走的分支
    } else {  // 20261031 ZJH 6 点起或选了刚体
        // 20261011 ZJH 6…8（或方法选了刚体）：刚体最小二乘（solveAlign 不收 6 点起），角度出来是 (−180, 180]，归一成 [−180, 180)
        std::vector<align::Vec2> vecO, vecT;
        for (int i = 0; i < nN; ++i) {  // 20261031 ZJH 只取主点
            vecO.push_back(comp.vecObj[static_cast<std::size_t>(i)].vPos);  // 20261031 ZJH 对象主点
            vecT.push_back(comp.vecTar[static_cast<std::size_t>(i)].vPos);  // 20261031 ZJH 目标主点
        }
        // 20261031 ZJH 刚体最小二乘（平均距离法）
        eSolve = align::solveOptimizePoints(vecO, vecT, align::AlignMoveType::XYD, align::PlatformType::XYD, align::RigidMethod::AverageDistance,
                                            &s.poseProduct, &s.posePlatform);
        s.poseProduct.dDeg = align::signedNormDeg(s.poseProduct.dDeg);  // 20261031 ZJH 角度归一到 [−180, 180)
        s.posePlatform.dDeg = align::signedNormDeg(s.posePlatform.dDeg);  // 20261031 ZJH 角度归一到 [−180, 180)
        s.nBranch = static_cast<int>(align::SolveBranch::Optimize);       // 20261031 ZJH 记下走的是最小二乘分支
    }
    if (eSolve != align::AlignStatus::Ok) {  // 20261031 ZJH 求解失败
        // 20261031 ZJH 原因：带对位库状态
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "求解失败（%1）").arg(statusText(eSolve)));
    }
    Q_UNUSED(world);       // 20261011 ZJH 世界点里的位置名留给以后的点名（现在求解失败不分点）
    if (pOut) *pOut = s;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 计算第四步：换出输出量，判超限与精度内
AsmErr asmJudge(const AsmWorldPoints& world, const AsmSolved& solved, const AsmJudgeSettings& set, AsmJudged* pOut, QString* pDetail) {
    AsmJudged j;   // 20261011 ZJH 结果
    // 20261031 ZJH 产品、平台位姿换成 P / C / O / A
    const align::AlignStatus eOut = align::computeAlignOutputs(solved.poseProduct, solved.posePlatform, outputContextOf(world), &j.out);
    if (eOut != align::AlignStatus::Ok) {  // 20261031 ZJH 换算失败
        // 20261031 ZJH 原因：带对位库状态
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "输出换算失败（%1）").arg(statusText(eOut)));
    }
    j.bOverrun = align::isAxisMoveOverRun(j.out.posePlatformDisplay, set.limit);                     // 20261011 ZJH 超限判 C（有符号、严格不等）
    j.bPrecOk = align::isAlignPrecisionFinished(j.out.poseProduct, j.out.posePlatformDisplay, set.prec);   // 20261011 ZJH 精度内（与闭环同一口径）
    if (pOut) *pOut = j;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 计算第五步：换出运动输出（P / C / O / A）
AsmErr asmMotionOut(const AsmWorldPoints& world, const AsmSolved& solved, align::AlignOutputs* pOut, QString* pDetail) {
    align::AlignOutputs o;   // 20261011 ZJH P / C / O / A
    // 20261031 ZJH 产品、平台位姿换成 P / C / O / A
    const align::AlignStatus eOut = align::computeAlignOutputs(solved.poseProduct, solved.posePlatform, outputContextOf(world), &o);
    if (eOut != align::AlignStatus::Ok) {  // 20261031 ZJH 换算失败
        // 20261031 ZJH 原因：带对位库状态
        return fail(pDetail, AsmErr::ComputeFailed, QCoreApplication::translate("AsmCompute", "输出换算失败（%1）").arg(statusText(eOut)));
    }
    if (pOut) *pOut = o;   // 20261011 ZJH 写出
    return AsmErr::None;   // 20261011 ZJH 成功
}

// 20261031 ZJH 虚拟轴位换成物理平台的实轴目标与实轴增量（两次逆解相减）
AsmErr asmStageOut(const align::StageParam& stage, const align::Axis3& axisA, const align::Axis3& a0, AsmStageOut* pOut, QString* pDetail) {
    // 20261011 ZJH 虚拟轴位就是平台坐标里的位姿（逻辑轴向：XYθ 照 platform.sign，UVW / θXY 固定 +1，裁定 Q4-R2）
    auto statusErr = [](align::AlignStatus e) { return e == align::AlignStatus::OutOfRange ? AsmErr::OverRun : AsmErr::ComputeFailed; };   // 20261011 ZJH 转不到 = 判 NG
    const align::Pose poseEnd{axisA.dX, axisA.dY, axisA.dD};   // 20261011 ZJH 终点 = 绝对目标
    const align::Pose poseStart{a0.dX, a0.dY, a0.dD};          // 20261011 ZJH 起点 = 拍对象时的位姿（= P_end − Δ，直接取免舍入）
    AsmStageOut out;    // 20261011 ZJH 结果
    out.stage = stage;  // 20261031 ZJH 记下平台参数
    align::AlignStatus e = align::stageInverse(stage, poseEnd, &out.target);   // 20261011 ZJH 实轴目标 IK(A)
    // 20261031 ZJH 终点转不到：超范围判 NG，其余按计算失败
    if (e != align::AlignStatus::Ok) return fail(pDetail, statusErr(e), asmStageInverseError(stage, poseEnd, e));
    align::AxisVec start;   // 20261011 ZJH IK(a0)
    // 20261012 ZJH Q4 评审 A-3：a0 是读回来的位姿（正解留了余量）——起点的逆解带同样余量，平台停在允许转角边上时照算增量；
    // A-5：起点转不到时说「拍照时」
    e = align::stageInverse(stage, poseStart, &start, align::kStageReadSlackDeg);
    // 20261031 ZJH 起点转不到：说是拍照时转不到
    if (e != align::AlignStatus::Ok) return fail(pDetail, statusErr(e), asmStageInverseError(stage, poseStart, e, true));
    out.inc.nCount = out.target.nCount;   // 20261011 ZJH 两次逆解相减（UVW 非线性，不能对偏差直接逆解）
    for (int i = 0; i < out.inc.nCount; ++i) {  // 20261031 ZJH 逐根实轴求增量
        const std::size_t k = static_cast<std::size_t>(i);  // 20261031 ZJH 下标转成无符号，取数组元素
        out.inc.arrV[k] = out.target.arrV[k] - start.arrV[k];  // 20261031 ZJH 增量 = 终点实轴减起点实轴
    }
    if (pOut) *pOut = out;   // 20261011 ZJH 写出
    return AsmErr::None;     // 20261011 ZJH 成功
}

// 20261031 ZJH 闭环收尾回复用的轴位：最后算出的转得到就取它，收敛在边上时退回最后下发的那一笔
AsmLoopReplyAxes asmLoopReplyAxes(const align::StageParam& stage, const align::Axis3& axisLast, bool bConverged, bool bHaveSent, const align::Axis3& axisSent) {
    AsmLoopReplyAxes r;   // 20261012 ZJH 结果
    r.axis = axisLast;    // 20261012 ZJH 缺省：最后一次算出的 A（与 XYθ 同口径，裁定 Task 5）
    QString strWhy;       // 20261012 ZJH 逆解失败的原因（这里只看成没成）
    AsmStageOut st;       // 20261012 ZJH 实轴目标
    if (asmStageOut(stage, axisLast, axisLast, &st, &strWhy) == AsmErr::None) {   // 20261012 ZJH 转得到：照旧取 A
        r.stage = st;     // 20261031 ZJH 实轴目标
        r.bHasStage = true;  // 20261031 ZJH 有实轴
        return r;            // 20261031 ZJH 交回最后算出的那组
    }
    // 20261012 ZJH Q4 评审 B-11：收敛在允许转角边上——最后算出的 A 比当前多出精度内的量、刚好越过允许转角；平台就停在最后一次下发的目标上（转得到），
    // 回复取它（虚拟与实轴成对），不报「没给出实轴」的配置错。没收敛（还要走却转不到）或没下发过：照旧不写实轴
    if (bConverged && bHaveSent && asmStageOut(stage, axisSent, axisSent, &st, &strWhy) == AsmErr::None) {
        r.axis = axisSent;  // 20261031 ZJH 虚拟轴位取最后下发的
        r.stage = st;       // 20261031 ZJH 实轴目标
        r.bHasStage = true;  // 20261031 ZJH 有实轴
        r.bFellBack = true;  // 20261031 ZJH 标记是退回取的
    }
    return r;   // 20261012 ZJH 交回
}

}   // namespace quartz::assembly
