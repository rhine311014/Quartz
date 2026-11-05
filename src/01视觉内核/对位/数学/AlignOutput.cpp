// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位输出与运动学的实现（接口说明见 AlignOutput.h）
#include "AlignOutput.h"
#include "AlignAngle.h"            // degToRad、radToDeg
#include "AlignCalib.h"            // lineDriveDelta（A 阶段：绝对式直线驱动换算）
#include "AlignPixelToPlatform.h"  // platformDeltaToAxis（×s 与 XDPY 翻 Y）
#include <cfloat>                  // DBL_EPSILON
#include <cmath>                   // std::asin / std::atan / std::sin / std::tan / std::fabs / std::isfinite

namespace quartz::align {

namespace {

// 20261005 ZJH 运动版 O 要做直线驱动换算的平台（BAT:32133-32138）
bool isLineDriveMotionPlatform(PlatformType eType) {
    // 20261031 ZJH 这六类平台在 D 为直线驱动时，运动版输出要换算成行程（是否直线驱动由调用方另判）
    return eType == PlatformType::XYD || eType == PlatformType::XYPD || eType == PlatformType::XD || eType == PlatformType::YD ||
           eType == PlatformType::XDPY || eType == PlatformType::XDPY1;  // 20261005 ZJH 返回是否换算
}

// 20261005 ZJH 是否 XDPY 类（输出 Y 再翻一次）
bool isXdpyPlatform(PlatformType eType) {
    return eType == PlatformType::XDPY || eType == PlatformType::XDPY1;  // 20261005 ZJH 返回是否 XDPY 类
}

// 20261005 ZJH 按反向开关逐轴取反（AlnOffsetReverseX/Y/D）
void applyReverse(const OutputReverseFlags& reverse, double* pdX, double* pdY, double* pdD) {
    // 20261005 ZJH X 反向
    if (reverse.bReverseX) {
        *pdX = -*pdX;  // 20261005 ZJH 取反
    }
    // 20261005 ZJH Y 反向
    if (reverse.bReverseY) {
        *pdY = -*pdY;  // 20261005 ZJH 取反
    }
    // 20261005 ZJH D 反向
    if (reverse.bReverseD) {
        *pdD = -*pdD;  // 20261005 ZJH 取反
    }
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH a0
// ---------------------------------------------------------------------------

int absoluteBaseAxisIndex(const AbsoluteBaseRule& rule, int nObjAxisCount) {
    // 20261005 ZJH 对象轴位表为空：BV .at() 抛异常
    if (nObjAxisCount <= 0) {
        return -1;  // 20261005 ZJH 越界
    }
    int nIndex = nObjAxisCount - 1;  // 20261005 ZJH 不分离：对象最后一个拍照轴位 [K−1]
    // 20261005 ZJH 分离：前半最后一个 [K/2 − 1]，位置虚拟时按对象虚拟模式取
    if (rule.bSeparate) {
        nIndex = nObjAxisCount / 2 - 1;  // 20261005 ZJH 缺省 [K/2 − 1]（也是虚拟模式 default 分支）
        // 20261005 ZJH 系统开位置虚拟且品种开对象虚拟
        if (rule.bPositionVirtualSystem && rule.bObjectVirtual) {
            // 20261005 ZJH 模式 0（12 拍 34 虚）与 2（13 拍 24 虚）取 [0]
            if (rule.nObjectVirtualMode == 0 || rule.nObjectVirtualMode == 2) {
                nIndex = 0;  // 20261005 ZJH [0]
            } else if (rule.nObjectVirtualMode == 1) {  // 20261031 ZJH 模式 1 的拍照位在后半
                nIndex = 2;  // 20261005 ZJH 模式 1（34 拍 12 虚）取 [2]
            } else if (rule.nObjectVirtualMode == 3) {  // 20261031 ZJH 模式 3 的拍照位在第二个
                nIndex = 1;  // 20261005 ZJH 模式 3（24 拍 13 虚）取 [1]
            }
        }
    }
    // 20261005 ZJH 下标越界（如 K=1 分离时 K/2−1 = −1）：BV .at() 抛异常，【修】为返回 −1
    if (nIndex < 0 || nIndex >= nObjAxisCount) {
        return -1;  // 20261005 ZJH 越界
    }
    return nIndex;  // 20261005 ZJH 返回 a0 下标
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 四个输出量
// ---------------------------------------------------------------------------

Pose productOffsetOutput(const Pose& poseProductRaw, const PlatformParam& plat) {
    const Axis3 axis = platformDeltaToAxis(poseProductRaw, plat.sign, plat.eType);  // 20261005 ZJH ×s → XDPY 翻 Y
    return Pose{axis.dX, axis.dY, axis.dD};                                          // 20261005 ZJH 返回 P
}

// 20261031 ZJH 平台偏差显示版：乘轴向符号、XDPY 翻 Y，再加贴合轴偏移
Pose platformOffsetDisplay(const Pose& posePlatformRaw, const PlatformParam& plat, const Vec2& vFitOffset) {
    const Axis3 axis = platformDeltaToAxis(posePlatformRaw, plat.sign, plat.eType);  // 20261005 ZJH ×s → XDPY 翻 Y
    return Pose{axis.dX + vFitOffset.dX, axis.dY + vFitOffset.dY, axis.dD};          // 20261005 ZJH + 贴合轴（只 XY）
}

// 20261031 ZJH 算平台要下发的绝对目标位：基准轴位加上换算后的平台偏差
AlignStatus absoluteTargetAxis(const Pose& posePlatformRaw, const Axis3& axisBase, const PlatformParam& plat,
                               const OutputReverseFlags& reverse, Axis3* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    double dX = (plat.sign.nX < 0) ? -posePlatformRaw.dX : posePlatformRaw.dX;          // 20261005 ZJH ① ×s_X
    double dY = (plat.sign.nY < 0) ? -posePlatformRaw.dY : posePlatformRaw.dY;          // 20261005 ZJH ① ×s_Y
    const double dAngle = (plat.sign.nD < 0) ? -posePlatformRaw.dDeg : posePlatformRaw.dDeg;  // 20261005 ZJH ① θ' = s_D·θ
    double dD = 0.0;  // 20261005 ZJH D 增量（直接驱动为角度，直线驱动为行程）
    // 20261005 ZJH ② D 直线驱动换算（直接驱动或臂长 ≤ ε 时原样返回 θ'）；起始角取 a0.D
    const AlignStatus eLine = lineDriveDelta(dAngle, axisBase.dD, plat, &dD);
    // 20261005 ZJH 越界（X-05【修】）：不下发垃圾值
    if (eLine != AlignStatus::Ok) {
        return eLine;  // 20261005 ZJH 透传 NonFinite / OutOfRange
    }
    // 20261005 ZJH ③ XDPY / XDPY1 翻 Y（在直线驱动之后、反向开关之前）
    if (isXdpyPlatform(plat.eType)) {
        dY = -dY;  // 20261005 ZJH 翻 Y
    }
    applyReverse(reverse, &dX, &dY, &dD);  // 20261005 ZJH ④ 反向开关（D 反向作用在换算后的行程上）
    const Axis3 axisOut{axisBase.dX + dX, axisBase.dY + dY, axisBase.dD + dD};  // 20261005 ZJH ⑤ A = a0 + 增量
    // 20261005 ZJH 兜底：任一分量非有限都拒绝下发
    if (!std::isfinite(axisOut.dX) || !std::isfinite(axisOut.dY) || !std::isfinite(axisOut.dD)) {
        return AlignStatus::NonFinite;  // 20261005 ZJH 非有限
    }
    *pOut = axisOut;         // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261031 ZJH 算平台偏差的运动版：乘符号、反向开关、加贴合轴，D 为直线驱动时换成行程增量
AlignStatus platformOffsetMotion(const Pose& posePlatformRaw, const Axis3& axisBase, const PlatformParam& plat,
                                 const OutputReverseFlags& reverse, const Vec2& vFitOffset, Pose* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const Axis3 axis = platformDeltaToAxis(posePlatformRaw, plat.sign, plat.eType);  // 20261005 ZJH ① ×s → XDPY 翻 Y
    double dX = axis.dX;   // 20261005 ZJH X
    double dY = axis.dY;   // 20261005 ZJH Y
    double dD = axis.dD;   // 20261005 ZJH D（角）
    applyReverse(reverse, &dX, &dY, &dD);  // 20261005 ZJH ② 反向开关
    dX += vFitOffset.dX;                   // 20261005 ZJH ③ + 贴合轴 X
    dY += vFitOffset.dY;                   // 20261005 ZJH ③ + 贴合轴 Y
    // 20261005 ZJH ④ D 直线驱动的相对量式（只这几类平台、且 D 为直线驱动）
    if (isLineDriveMotionPlatform(plat.eType) && plat.eDDrive == DDriveType::Line) {
        // 20261005 ZJH 臂长 > ε 才换算；否则按 S-OUT-04 保持角增量（BV 此处写 0，【修】）
        if (plat.dRotationLength > DBL_EPSILON) {
            Axis3 axisAbs;  // 20261005 ZJH 绝对目标位 A（取 L_e = A.D）
            const AlignStatus eAbs = absoluteTargetAxis(posePlatformRaw, axisBase, plat, reverse, &axisAbs);  // 20261031 ZJH 先求绝对目标位，用它的 D 当目标行程
            // 20261005 ZJH A 都算不出（越界）：相对量同样无意义
            if (eAbs != AlignStatus::Ok) {
                return eAbs;  // 20261005 ZJH 透传
            }
            const double dL = plat.dRotationLength;  // 20261005 ZJH 臂长 L
            const double dLe = axisAbs.dD;           // 20261005 ZJH 目标行程 L_e
            const double dTheta2 = dD;               // 20261005 ZJH θ''：已取反向开关后的角偏差
            const double dRatio = dLe / dL;          // 20261005 ZJH L_e / L
            // 20261005 ZJH BV 写法「== 滑动型 ? sin : 其余按固定型」
            if (plat.eDLine == DDriveLineType::Shift) {
                // 20261005 ZJH |L_e/L| > 1：asin 定义域外（BV 得 NaN 并下发，X-05【修】）
                if (!(std::fabs(dRatio) <= 1.0)) {
                    return AlignStatus::NonFinite;  // 20261005 ZJH 定义域外
                }
                const double dEndDeg = radToDeg(std::asin(dRatio));               // 20261005 ZJH θ_e = asin(L_e/L)
                dD = dLe - std::sin(degToRad(dEndDeg - dTheta2)) * dL;           // 20261005 ZJH ΔL = L_e − L·sin(θ_e − θ'')
            } else {  // 20261031 ZJH 固定型：用 atan 与 tan 换算
                const double dEndDeg = radToDeg(std::atan(dRatio));  // 20261005 ZJH θ_e = atan(L_e/L)
                // 20261005 ZJH θ_e − θ'' 到 ±90° 时 tan 发散（X-05【修】）
                if (!(std::fabs(dEndDeg - dTheta2) < 90.0)) {
                    return AlignStatus::OutOfRange;  // 20261005 ZJH 角度越界
                }
                dD = dLe - std::tan(degToRad(dEndDeg - dTheta2)) * dL;  // 20261005 ZJH ΔL = L_e − L·tan(θ_e − θ'')
            }
        }
    }
    // 20261005 ZJH 兜底：任一分量非有限都拒绝下发
    if (!std::isfinite(dX) || !std::isfinite(dY) || !std::isfinite(dD)) {
        return AlignStatus::NonFinite;  // 20261005 ZJH 非有限
    }
    *pOut = Pose{dX, dY, dD};  // 20261005 ZJH 写出 O
    return AlignStatus::Ok;    // 20261005 ZJH 成功
}

// 20261031 ZJH 由产品偏差与平台偏差一次算出四个输出量，任一失败整体失败
AlignStatus computeAlignOutputs(const Pose& poseProductRaw, const Pose& posePlatformRaw, const OutputContext& ctx,
                                AlignOutputs* pOut) {
    // 20261005 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH P1 只接 XYD（XDPY 等的公式分项函数已有，但其它环节归 P6）
    if (ctx.plat.eType != PlatformType::XYD) {
        return AlignStatus::NotSupported;  // 20261005 ZJH 平台不支持
    }
    AlignOutputs out;  // 20261005 ZJH 局部结果，全部成功才写出
    out.poseProduct = productOffsetOutput(poseProductRaw, ctx.plat);                           // 20261005 ZJH P
    out.posePlatformDisplay = platformOffsetDisplay(posePlatformRaw, ctx.plat, ctx.vFitOffset);  // 20261005 ZJH C
    // 20261005 ZJH O（直线驱动可能越界）
    const AlignStatus eMotion =
        platformOffsetMotion(posePlatformRaw, ctx.axisBase, ctx.plat, ctx.reverse, ctx.vFitOffset, &out.posePlatformMotion);
    // 20261005 ZJH O 失败即整体失败
    if (eMotion != AlignStatus::Ok) {
        return eMotion;  // 20261005 ZJH 透传
    }
    // 20261005 ZJH A
    const AlignStatus eAbs = absoluteTargetAxis(posePlatformRaw, ctx.axisBase, ctx.plat, ctx.reverse, &out.axisAbsolute);
    // 20261005 ZJH A 失败即整体失败
    if (eAbs != AlignStatus::Ok) {
        return eAbs;  // 20261005 ZJH 透传
    }
    *pOut = out;             // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 超限
// ---------------------------------------------------------------------------

bool isAxisMoveOverRun(const Pose& poseCheck, const AxisMoveLimit& limit) {
    // 20261005 ZJH UVWR 管控：BV 判定函数整段注释，恒「不超限」（X-50【兼】）
    if (limit.eMode == MoveLimitJudgeMode::Uvwr) {
        return false;  // 20261005 ZJH 永不超限
    }
    // 20261005 ZJH NaN / Inf：BV 的比较全为假会照发，本库判为超限（【修】，拒发垃圾值）
    if (!std::isfinite(poseCheck.dX) || !std::isfinite(poseCheck.dY) || !std::isfinite(poseCheck.dDeg)) {
        return true;  // 20261005 ZJH 视为超限
    }
    // 20261005 ZJH 带符号、严格不等、上下限独立（vsBaseVisionAlign.cpp:52198-52203）
    return poseCheck.dX > limit.dMaxX || poseCheck.dY > limit.dMaxY || poseCheck.dDeg > limit.dMaxD ||
           poseCheck.dX < limit.dMinX || poseCheck.dY < limit.dMinY || poseCheck.dDeg < limit.dMinD;
}

}  // namespace quartz::align
