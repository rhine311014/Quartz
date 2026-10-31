// 20261013 ZJH Q9c-T1 拾取数学（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3）
#include "AsmPick.h"
#include "AlignAngle.h"       // align::normDeg / signedNormDeg / rotateDeg / radToDeg
#include "AlignOutput.h"      // 20261013 ZJH Q9c 评审 A-I1 align::productOffsetOutput：料偏差的输出版（同计算的 P）
#include <QCoreApplication>   // QCoreApplication::translate：原因文字过翻译
#include <cmath>              // std::atan2 / std::hypot / std::floor / std::isfinite

namespace quartz::assembly {

namespace {

// 20261013 ZJH 乘轴符号（对位库同一口径：符号 < 0 取负，其余原样）
double signed1(double dValue, int nSign) {
    return nSign < 0 ? -dValue : dValue;   // 20261013 ZJH 负号取反
}

// 20261013 ZJH s⊙v（只 XY）
align::Vec2 signXY(const align::Vec2& v, const align::AxisSign& s) {
    return align::Vec2{signed1(v.dX, s.nX), signed1(v.dY, s.nY)};   // 20261013 ZJH 逐分量乘符号
}

// 20261013 ZJH 写原因（可空）
AsmErr fail(QString* pWhy, AsmErr eErr, const QString& strWhy) {
    if (pWhy) *pWhy = strWhy;   // 20261013 ZJH 原因
    return eErr;                // 20261013 ZJH 交回错误码
}

}   // namespace

// 20261031 ZJH 料 Mark 的绝对坐标：平台坐标加上拍照轴位的 s⊙a，只动 XY、角度原样
align::CoordPos asmPartAbs(const align::CoordPos& posPlat, const align::Axis3& axisShot, const align::AxisSign& sign) {
    const align::Vec2 vShift = signXY(align::Vec2{axisShot.dX, axisShot.dY}, sign);   // 20261013 ZJH s⊙a：拍照那一刻旋转中心的绝对坐标
    align::CoordPos out = posPlat;                                                     // 20261013 ZJH 角度原样（平台坐标系不随 D 转）
    out.vPos = posPlat.vPos + vShift;                                                  // 20261013 ZJH 主点
    for (std::size_t k = 0; k < out.arrAux.size(); ++k) out.arrAux[k] = posPlat.arrAux[k] + vShift;   // 20261013 ZJH 辅助点同一个平移
    return out;                                                                        // 20261013 ZJH 交回
}

// 20261031 ZJH 由 1 个或 2 个 Mark 的绝对坐标建料坐标系（原点与朝向）
AsmErr asmPickFrame(const QVector<align::CoordPos>& vecAbs, AsmPickFrame* pOut, QString* pWhy) {
    // 20261013 ZJH 只收 1 个（带角度）或 2 个（连线定朝向）
    if (vecAbs.size() != 1 && vecAbs.size() != 2) {
        // 20261031 ZJH 个数不对按配置错报，点名现在几个
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmPick", "料的 Mark 要 1 个（带角度）或 2 个（连线定朝向），现在 %1 个").arg(vecAbs.size()));
    }
    AsmPickFrame f;                         // 20261013 ZJH 结果
    f.nMarks = static_cast<int>(vecAbs.size());  // 20261031 ZJH 记下用了几个 Mark
    if (f.nMarks == 1) {                    // 20261031 ZJH 一个 Mark：原点与朝向都取它自己
        f.vOrigin = vecAbs.at(0).vPos;      // 20261013 ZJH 一个 Mark：原点就是它
        f.dDeg = vecAbs.at(0).dAngle;       // 20261013 ZJH 朝向 = 它的角度（形状匹配给的，已加 φ）
    } else {  // 20261031 ZJH 两个 Mark：原点取中点，朝向取连线角
        const align::Vec2 vW = vecAbs.at(1).vPos - vecAbs.at(0).vPos;   // 20261013 ZJH Mark0 → Mark1
        f.dSpanMm = std::hypot(vW.dX, vW.dY);                           // 20261013 ZJH 间距
        // 20261013 ZJH 两点重合：连线朝向求不出（含 NaN：hypot 给 NaN，比较为假，走下面的有限性检查）
        if (!(f.dSpanMm >= kAsmPickMinSpanMm)) {
            // 20261031 ZJH 间距太近或不是有限数：求不出朝向，按计算失败报
            return fail(pWhy, AsmErr::ComputeFailed, QCoreApplication::translate("AsmPick", "料的两个 Mark 间距 %1 mm，太近求不出朝向（两个位置找到的是同一处？）")
                                                         .arg(f.dSpanMm, 0, 'f', 4));
        }
        f.vOrigin = (vecAbs.at(0).vPos + vecAbs.at(1).vPos) * 0.5;      // 20261013 ZJH 中点
        f.dDeg = align::radToDeg(std::atan2(vW.dY, vW.dX));             // 20261013 ZJH 连线角（Y 向下：顺时针为正，同 D 轴口径）
    }
    // 20261013 ZJH 有限性：NaN 进了求解会让机械手拿 NaN 去走
    if (!std::isfinite(f.vOrigin.dX) || !std::isfinite(f.vOrigin.dY) || !std::isfinite(f.dDeg)) {
        // 20261031 ZJH 原点或朝向不是有限数：按计算失败报
        return fail(pWhy, AsmErr::ComputeFailed, QCoreApplication::translate("AsmPick", "料的 Mark 坐标不是有限数"));
    }
    if (pOut) *pOut = f;   // 20261013 ZJH 写出
    return AsmErr::None;   // 20261013 ZJH 成功
}

// 20261031 ZJH 按料的朝向分槽：不分槽恒 0，分槽时每 90° 一槽
int asmPickSlot(double dDeg, bool bSlots) {
    if (!bSlots) return 0;   // 20261013 ZJH 不分槽：一槽
    // 20261013 ZJH [k·90° − 45°, k·90° + 45°) → k；normDeg 给 [0, 360)，再取整到 0–3（舍入恰好 360 时 normDeg 已兜成 0）
    const int nSlot = static_cast<int>(std::floor(align::normDeg(dDeg + 45.0) / 90.0));
    return nSlot >= 0 && nSlot < kAsmPickSlots ? nSlot : 0;   // 20261013 ZJH 防御：NaN 之类落到 0（上游有限性检查已拦）
}

// 20261031 ZJH 拾取求解：按示教的抓取位与料挪动的量算这一次的抓取轴位，再按门限判
AsmErr asmPickSolve(const AsmPickTeach& teach, const AsmPickFrame& now, const align::AxisSign& sign, const AsmPickLimits& lim, AsmPickSolved* pOut, QString* pWhy) {
    if (!teach.bValid) return fail(pWhy, AsmErr::PickNotTaught, QCoreApplication::translate("AsmPick", "还没示教"));   // 20261013 ZJH 调用方补槽名
    // 20261013 ZJH 示教与此刻的 Mark 个数要一样（一个带角度与两个连线的朝向口径不同）
    if (teach.frame.nMarks != now.nMarks) {
        // 20261031 ZJH Mark 个数与示教不同：朝向口径不一致，要重新示教
        return fail(pWhy, AsmErr::Config, QCoreApplication::translate("AsmPick", "示教时料有 %1 个 Mark，现在 %2 个：改了位置表要重新示教").arg(teach.frame.nMarks).arg(now.nMarks));
    }
    AsmPickSolved r;                                                         // 20261013 ZJH 结果
    const double dTurn = align::signedNormDeg(now.dDeg - teach.frame.dDeg);  // 20261013 ZJH Δθ ∈ [−180°, 180°)
    const align::Vec2 vGrip = signXY(align::Vec2{teach.axisGrip.dX, teach.axisGrip.dY}, sign);   // 20261013 ZJH 示教时旋转中心（= 抓取时的 TCP）的绝对坐标 s⊙K_xy
    const align::Vec2 vNew = now.vOrigin + align::rotateDeg(vGrip - teach.frame.vOrigin, dTurn);  // 20261013 ZJH K_t = M' + R(Δθ)(s⊙K_xy − M_b)
    const align::Vec2 vAxis = signXY(vNew, sign);                            // 20261013 ZJH a_xy = s⊙K_t
    r.axisPick = align::Axis3{vAxis.dX, vAxis.dY, teach.axisGrip.dD + signed1(dTurn, sign.nD)};   // 20261013 ZJH a_d = K_d + s_D·Δθ
    r.poseDev = align::Pose{now.vOrigin.dX - teach.frame.vOrigin.dX, now.vOrigin.dY - teach.frame.vOrigin.dY, dTurn};   // 20261013 ZJH 料挪了多少
    r.dShiftMm = std::hypot(r.axisPick.dX - teach.axisGrip.dX, r.axisPick.dY - teach.axisGrip.dY);   // 20261013 ZJH 抓取位姿平移
    if (pOut) *pOut = r;   // 20261013 ZJH 先写出（判 NG 时界面也要显示差多少）
    // 20261013 ZJH 判定：0 = 不查；刚好等于门限放行。20261013 ZJH Q9c 评审 A-M3：先间距（认错 Mark / 拍错料时料坐标系本身就错，
    // 偏移与转角都不可信——先报它们会把人引向「料放偏了」），再转角、最后偏移
    if (now.nMarks == 2 && lim.dSpanTolMm > 0.0 && std::abs(now.dSpanMm - teach.frame.dSpanMm) > lim.dSpanTolMm) {
        // 20261031 ZJH 间距差超了：多半认错 Mark 或拍错料，先报这一项
        return fail(pWhy, AsmErr::OverRun, QCoreApplication::translate("AsmPick", "料的两个 Mark 间距 %1 mm，示教时 %2 mm，差得超过 %3 mm（认错 Mark 或拍错料？）")
                                               .arg(now.dSpanMm, 0, 'f', 3).arg(teach.frame.dSpanMm, 0, 'f', 3).arg(lim.dSpanTolMm, 0, 'f', 3));
    }
    if (lim.dMaxTurnDeg > 0.0 && std::abs(dTurn) > lim.dMaxTurnDeg) {  // 20261031 ZJH 设了最大转角且转角超了
        // 20261031 ZJH 按超限报，点名转了多少度
        return fail(pWhy, AsmErr::OverRun, QCoreApplication::translate("AsmPick", "料相对示教转了 %1°，超过最大转角 %2°").arg(dTurn, 0, 'f', 3).arg(lim.dMaxTurnDeg, 0, 'f', 3));
    }
    if (lim.dMaxShiftMm > 0.0 && r.dShiftMm > lim.dMaxShiftMm) {       // 20261031 ZJH 设了最大偏移且抓取位平移超了
        // 20261031 ZJH 按超限报，点名偏了多少
        return fail(pWhy, AsmErr::OverRun, QCoreApplication::translate("AsmPick", "抓取位姿离示教的抓取位 %1 mm，超过最大偏移 %2 mm")
                                               .arg(r.dShiftMm, 0, 'f', 3).arg(lim.dMaxShiftMm, 0, 'f', 3));
    }
    return AsmErr::None;   // 20261013 ZJH 成功
}

// 20261031 ZJH 料偏差的对外输出版：与计算的产品偏差 P 同一口径
align::Pose asmPickDevOutput(const align::Pose& poseDevRaw, const align::PlatformParam& plat) {
    return align::productOffsetOutput(poseDevRaw, plat);   // 20261013 ZJH 与计算的产品偏差 P 同一个函数（一处定口径）
}

}   // namespace quartz::assembly
