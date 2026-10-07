// 20261006 ZJH BetterVision 对位复刻 P2-1：矩形像素化与仿射矩形角点的实现（接口说明见 AlignAffineRect.h）
#include "AlignAffineRect.h"
#include "AlignAngle.h"  // degToRad、lineAngleDeg、signedNormMod180Deg、normMod180Deg、distance
#include <cmath>         // std::floor、std::cos、std::sin、std::isfinite
#include <limits>        // std::numeric_limits：32 位范围

namespace quartz::align {

namespace {

// 20261006 ZJH ⌊v + 0.5⌋ 转 32 位：先在 double 上判范围再取整（MSVC 越界转换未定义，记忆「llround 超范围返回 0」同类坑）
AlignStatus floorHalfToInt32(double dValue, std::int32_t* pnOut) {
    const double dFloor = std::floor(dValue + 0.5);  // 20261006 ZJH BV long(floor(v + 0.5))
    // 20261006 ZJH NaN / Inf
    if (!std::isfinite(dFloor)) {
        return AlignStatus::NonFinite;  // 20261006 ZJH 拒绝
    }
    // 20261006 ZJH 超出 32 位：BV 截断未定义，本库拒绝
    if (dFloor < static_cast<double>(std::numeric_limits<std::int32_t>::min()) ||
        dFloor > static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
        return AlignStatus::OutOfRange;  // 20261006 ZJH 越界
    }
    *pnOut = static_cast<std::int32_t>(dFloor);  // 20261006 ZJH 已在范围内的整数值，转换精确
    return AlignStatus::Ok;                      // 20261006 ZJH 成功
}

}  // namespace

AlignStatus pixelizeRect(double dX, double dY, double dW, double dH, PixelRect* pOut) {
    // 20261006 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    PixelRect rect;  // 20261006 ZJH 局部结果，四个端点都成功才写出
    // 20261006 ZJH 四个端点各自 ⌊·+0.5⌋（Right / Bottom 先加尺寸再取整，宽高是两端取整后的差）
    const double arrIn[4] = {dX, dY, dX + dW, dY + dH};                             // 20261006 ZJH Left、Top、Right、Bottom 的实数值
    std::int32_t* arrOut[4] = {&rect.nLeft, &rect.nTop, &rect.nRight, &rect.nBottom};  // 20261006 ZJH 对应输出字段
    // 20261006 ZJH 逐端点取整
    for (int i = 0; i < 4; ++i) {
        const AlignStatus eSt = floorHalfToInt32(arrIn[i], arrOut[i]);  // 20261006 ZJH 取整
        // 20261006 ZJH 任一端点失败整体失败
        if (eSt != AlignStatus::Ok) {
            return eSt;  // 20261006 ZJH 透传
        }
    }
    *pOut = rect;            // 20261006 ZJH 写出
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

AffineRectCorners affineRectFromCornerPo(const Vec2& vPo, double dXLen, double dYLen, double dXRotDeg, double dSkewDeg) {
    const double dRadX = degToRad(dXRotDeg);             // 20261006 ZJH x 边转角（弧度）
    const double dRadY = degToRad(dXRotDeg + dSkewDeg);  // 20261006 ZJH θy = θx + skew
    const Vec2 vUx{std::cos(dRadX), std::sin(dRadX)};    // 20261006 ZJH x 边单位向量
    const Vec2 vUy{-std::sin(dRadY), std::cos(dRadY)};   // 20261006 ZJH y 边单位向量（skew=0 时 = u_x 转 +90°，Y 向下即「下方」）
    AffineRectCorners corners;                           // 20261006 ZJH 结果
    corners.vPo = vPo;                                   // 20261006 ZJH 原点角
    corners.vPx = vPo + vUx * dXLen;                     // 20261006 ZJH Px = Po + Lx·u_x
    corners.vPy = vPo + vUy * dYLen;                     // 20261006 ZJH Py = Po + Ly·u_y
    corners.vPopp = vPo + vUx * dXLen + vUy * dYLen;     // 20261006 ZJH Popp = Po + Lx·u_x + Ly·u_y
    return corners;                                      // 20261006 ZJH 返回
}

AlignStatus completeVirtualCorners(int nMode, double dLength, double dWidth, std::array<Vec2, 4>* pQuad) {
    // 20261006 ZJH 输出指针校验
    if (pQuad == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    // 20261006 ZJH 模式只收 0..3（BV 两处调用对越界值的处理不一致，交调用方决定，见头文件）
    if (nMode < 0 || nMode > 3) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 模式非法
    }
    // 20261006 ZJH 尺寸必须为正（BAT:18474-18486「目标尺寸信息错误」、21774-21786 对象同；NaN 也拒绝）
    if (!(dLength > 0.0) || !(dWidth > 0.0)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 尺寸非法
    }
    std::array<Vec2, 4>& q = *pQuad;  // 20261006 ZJH 四点（q0 q1 / q2 q3）
    // 20261006 ZJH 模式 1：拍 q2q3（下边）→ 补 q0q1，skew = π 使 y 边朝上
    if (nMode == 1) {
        const double dRot = signedNormMod180Deg(lineAngleDeg(q[2], q[3]));                                   // 20261006 ZJH SN90(∠q2→q3)
        const AffineRectCorners c = affineRectFromCornerPo(q[2], distance(q[2], q[3]), dWidth, dRot, 180.0);  // 20261006 ZJH 仿射矩形
        q[0] = c.vPy;            // 20261006 ZJH q0 = Py
        q[1] = c.vPopp;          // 20261006 ZJH q1 = Popp
        return AlignStatus::Ok;  // 20261006 ZJH 成功
    }
    // 20261006 ZJH 模式 2：拍 q0q2（左边）→ 补 q1q3，x 边沿左边向下、skew = π 使 y 边朝右
    if (nMode == 2) {
        const double dRot = normMod180Deg(lineAngleDeg(q[0], q[2]));                                           // 20261006 ZJH N180(∠q0→q2)
        const AffineRectCorners c = affineRectFromCornerPo(q[0], distance(q[0], q[2]), dLength, dRot, 180.0);  // 20261006 ZJH 仿射矩形
        q[1] = c.vPy;            // 20261006 ZJH q1 = Py
        q[3] = c.vPopp;          // 20261006 ZJH q3 = Popp
        return AlignStatus::Ok;  // 20261006 ZJH 成功
    }
    // 20261006 ZJH 模式 3：拍 q1q3（右边）→ 补 q0q2，skew = 0 使 y 边朝左
    if (nMode == 3) {
        const double dRot = normMod180Deg(lineAngleDeg(q[1], q[3]));                                         // 20261006 ZJH N180(∠q1→q3)
        const AffineRectCorners c = affineRectFromCornerPo(q[1], distance(q[1], q[3]), dLength, dRot, 0.0);  // 20261006 ZJH 仿射矩形
        q[0] = c.vPy;            // 20261006 ZJH q0 = Py
        q[2] = c.vPopp;          // 20261006 ZJH q2 = Popp
        return AlignStatus::Ok;  // 20261006 ZJH 成功
    }
    // 20261006 ZJH 模式 0：拍 q0q1（上边）→ 补 q2q3，skew = 0 使 y 边朝下
    const double dRot = signedNormMod180Deg(lineAngleDeg(q[0], q[1]));                                  // 20261006 ZJH SN90(∠q0→q1)
    const AffineRectCorners c = affineRectFromCornerPo(q[0], distance(q[0], q[1]), dWidth, dRot, 0.0);  // 20261006 ZJH 仿射矩形
    q[2] = c.vPy;            // 20261006 ZJH q2 = Py
    q[3] = c.vPopp;          // 20261006 ZJH q3 = Popp
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

}  // namespace quartz::align
