#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：对位数学库规格用例（TestAlign*.cpp）共用的断言宏与出厂样例标定数据。
//
// 出厂样例（WS0/JobCalibs/001 槽 0）出处：BV 配置 Bin/x64/VSConfig/WS0/JobCalibs/001/CalibMoveImagePos.xml
// （12 个走位像点，6 位小数）与同目录 JobCalib.xml（PlatTMH 的 h0..h8、MarkImgCoord 的 m、MarkPlatCoord 的 B，
// 12 个像点在 ObjectMarkImgCoord 里也存了一份同值）。规格 02 §2.3.5 只印了 m0、m9、m10 三点的 4 位小数，
// 完整原值待段末补进 02 §2.3.5。数据只在本文件抄一份：QF-07 拿到高精度日志后改样例只改这里，各用例不会各自漂移。
// ============================================================================
#include <doctest/doctest.h>
#include "AlignTypes.h"  // Vec2、Homography、CalibInfo
#include <cmath>         // std::fabs：ALIGN_CHECK_NEAR 用
#include <vector>        // std::vector：12 个走位像点

// 20261005 ZJH 绝对误差断言：失败时把实际值、期望值、容差一并打出来（宏体内只能用块注释，行注释会吃掉续行符）
#define ALIGN_CHECK_NEAR(actual, expected, tol)                                   \
    do {                                                                          \
        const double dActual_ = (actual);     /* 20261005 ZJH 实际值只求一次 */  \
        const double dExpected_ = (expected); /* 20261005 ZJH 期望值 */          \
        INFO("actual=", dActual_, " expected=", dExpected_, " tol=", (tol));      \
        CHECK(std::fabs(dActual_ - dExpected_) <= (tol));                         \
    } while (0)

namespace quartz::align::testsupport {

// 20261005 ZJH 出厂样例槽 0 的 12 个走位像点 P0..P11（px，CalibMoveImagePos.xml 的 MovePos0..MovePos11）
inline std::vector<Vec2> sampleImages() {
    return {{530.234836, 474.327389}, {587.057346, 530.594413}, {587.112638, 474.169184}, {586.544578, 418.646796},
            {531.008520, 418.977561}, {474.602849, 419.465237}, {474.624264, 474.690948}, {476.371397, 531.004015},
            {531.039403, 530.934848}, {527.447393, 456.643267}, {537.940736, 493.059817}, {531.201208, 474.265817}};  // 20261005 ZJH 返回 12 点
}

// 20261005 ZJH 出厂样例存档 H（JobCalib.xml 的 PlatTMH，6 位小数）
inline Homography sampleH() {
    Homography h;  // 20261005 ZJH 结果
    h.arrH = {0.089513, -0.000620, -0.054568, 0.000463, 0.089431, -0.040533, 0.000051, -0.000010, 1.0};  // 20261005 ZJH h0..h8
    return h;      // 20261005 ZJH 返回
}

// 20261005 ZJH 出厂样例存档 B（JobCalib.xml 的 MarkPlatCoord）：基准 Mark 相对旋转中心的平台坐标
inline Vec2 sampleBenchArchive() {
    return Vec2{-11.769330, 3.252974};  // 20261005 ZJH 返回存档 B
}

// 20261005 ZJH 出厂样例槽 0 的标定结果：H、m = P0（MarkImgCoord）、B（存档）、Q = (0,0,0)、Valid；不含 12 点存档
inline CalibInfo sampleSlot0() {
    CalibInfo info;                              // 20261005 ZJH 结果
    info.h = sampleH();                          // 20261005 ZJH 存档 H
    info.vBenchImage = sampleImages()[0];        // 20261005 ZJH m = m0（sampleImages 恒为 12 点，下标 0 不越界）
    info.vBenchPlatform = sampleBenchArchive();  // 20261005 ZJH B
    info.axisBench = Axis3{0.0, 0.0, 0.0};       // 20261005 ZJH Q
    info.bValid = true;                          // 20261005 ZJH 有效
    return info;                                 // 20261005 ZJH 返回
}

}  // namespace quartz::align::testsupport
