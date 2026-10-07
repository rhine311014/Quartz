#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-1：矩形像素化与仿射矩形角点（S-NUM-09、S-NUM-10）。
//
// 规格：09 §9.3.1（scRect / scAffineRect）、09 §9.15 第 4、5 条、02 §2.5.5（位置虚拟补角点）、10 §3.1。
// BV 对应：Include/svRect.h:61-77（像素化，头文件内联实现，照抄）；scAffineRect::SetCornerPoLengthsRotAndSkew
//          （实现在二进制里）及其在位置虚拟里的四种用法（目标 BAT:18490-18650、对象 BAT:21796-21985；FAFO 求取同构）。
// 【推断】仿射矩形角点（09 §9.3.1，按 Cognex ccAffineRectangle 约定，登记 R-040）：
//   u_x = (cos θx, sin θx)，θy = θx + skew，u_y = (−sin θy, cos θy)；
//   Px = Po + Lx·u_x，Py = Po + Ly·u_y，Popp = Po + Lx·u_x + Ly·u_y。
//   skew = 0 时 y 边在 x 边「下方」（平台 / 图像 Y 向下）。证据：位置虚拟四种模式（下表）按这个约定恰好互为逆运算，
//   且拍到的两点、产品尺寸与补出的两点构成同一个矩形；BV 日志「目标5678坐标(虚拟)」没有数值样例可钉（QF-07 取现场日志后对拍）。
// ============================================================================
#include "AlignTypes.h"  // Vec2、AlignStatus
#include <array>         // std::array：一侧 4 个角点
#include <cstdint>       // std::int32_t：BV long 在 MSVC 上是 32 位

namespace quartz::align {

// 20261006 ZJH scRect 的像素化结果（GetPixelLeft/Top/Right/Bottom/Width/Height）
struct PixelRect {
    std::int32_t nLeft = 0;    // 20261006 ZJH ⌊x + 0.5⌋
    std::int32_t nTop = 0;     // 20261006 ZJH ⌊y + 0.5⌋
    std::int32_t nRight = 0;   // 20261006 ZJH ⌊x + w + 0.5⌋
    std::int32_t nBottom = 0;  // 20261006 ZJH ⌊y + h + 0.5⌋
    // 20261006 ZJH 像素宽 = 两端各自取整后相减（不是 round(w)）
    std::int64_t width() const { return static_cast<std::int64_t>(nRight) - nLeft; }
    // 20261006 ZJH 像素高 = 两端各自取整后相减
    std::int64_t height() const { return static_cast<std::int64_t>(nBottom) - nTop; }
};

// 20261006 ZJH scRect 像素化（S-NUM-09，svRect.h:61-77）：Left=⌊x+0.5⌋、Top=⌊y+0.5⌋、Right=⌊x+w+0.5⌋、Bottom=⌊y+h+0.5⌋。
// 例：x=10.5、w=3.2 → Left=11、Right=14、宽=3。
// 返回: Ok；InvalidArgument（输出空）；NonFinite（有 NaN / Inf）；OutOfRange（取整后超出 32 位——BV long(floor) 未定义，【修】）
AlignStatus pixelizeRect(double dX, double dY, double dW, double dH, PixelRect* pOut);

// 20261006 ZJH 仿射矩形的四个角点
struct AffineRectCorners {
    Vec2 vPo;    // 20261006 ZJH 原点角（单位正方形 (0,0)）
    Vec2 vPx;    // 20261006 ZJH x 角（(1,0)）
    Vec2 vPy;    // 20261006 ZJH y 角（(0,1)）
    Vec2 vPopp;  // 20261006 ZJH 对角（(1,1)）
};

// 20261006 ZJH 由原点角、两边长、x 边转角与切变求四角（SetCornerPoLengthsRotAndSkew，S-NUM-10，约定见文件头【推断】）。
// 参数: vPo - 原点角；dXLen / dYLen - x / y 边长；dXRotDeg - x 边转角（度）；dSkewDeg - 切变（度，BV 只用 0 与 180）
AffineRectCorners affineRectFromCornerPo(const Vec2& vPo, double dXLen, double dYLen, double dXRotDeg, double dSkewDeg);

// 20261006 ZJH 按产品尺寸补虚拟角点（02 §2.5.5 表，位置虚拟 8 相机；一侧 4 个点 q0..q3 = 位置 1..4 或 5..8，布局 0 1 / 2 3）：
//   模式 0：拍 q0q1 → 补 q2q3：Po=q0、xLen=|q0q1|、yLen=W、xRot=SN90(∠q0→q1)、skew 0  → q2=Py、q3=Popp；
//   模式 1：拍 q2q3 → 补 q0q1：Po=q2、xLen=|q2q3|、yLen=W、xRot=SN90(∠q2→q3)、skew π  → q0=Py、q1=Popp；
//   模式 2：拍 q0q2 → 补 q1q3：Po=q0、xLen=|q0q2|、yLen=L、xRot=N180(∠q0→q2)、skew π  → q1=Py、q3=Popp；
//   模式 3：拍 q1q3 → 补 q0q2：Po=q1、xLen=|q1q3|、yLen=L、xRot=N180(∠q1→q3)、skew 0  → q0=Py、q2=Popp；
//   只改补出的两个点，拍到的两点原样（BV 也只把 Py / Popp 写回；x 边转角折叠后 Px 可能不等于拍到的点，照抄）。
//   模式值不在 0..3：BV 两处用法不一致——对位主路径（目标 BAT:18440-18650、对象 BAT:21760-21990）什么都不补，
//   目标固定补偿求取（BAT:26182-26215）末尾 else 按模式 0 补——由调用方（P2-3 位置虚拟）按场合决定，本函数拒绝。
// 参数: nMode - 虚拟模式 0..3；dLength / dWidth - 产品长 L / 宽 W（对象用 L1/W1、目标用 L2/W2）；pQuad - 输入输出四点
// 返回: Ok；InvalidArgument（输出空、模式不在 0..3、L 或 W ≤ 0——BV 记「尺寸信息错误」不补点）
AlignStatus completeVirtualCorners(int nMode, double dLength, double dWidth, std::array<Vec2, 4>* pQuad);

}  // namespace quartz::align
