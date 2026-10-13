#pragma once
// 20261013 ZJH Q9c-T1 拾取数学（设计 docs/superpowers/specs/2026-10-13-quartz-q9c-pick-place-design.md §3、裁定 Q9c-R3 / R4）。
// 坐标口径：对位库的平台坐标以旋转中心为原点、跟着 XY 平移（imageToPlatform）；世界里固定的料 Mark 加 s⊙a（拍照轴位）得「轴位 0 那一刻」的坐标
//（下称绝对坐标），与拍照轴位无关；旋转中心在轴位 a 的绝对坐标 = s⊙a_xy。
// 示教：料坐标系 F_b = (M_b, θ_b) + 抓取位姿 K（虚拟 XYD 轴位）。拾取：料坐标系 F'，Δθ = θ' − θ_b（[−180°, 180°)），
//   K_t = M' + R(Δθ)(s⊙K_xy − M_b)，a_xy = s⊙K_t，a_d = K_d + s_D·Δθ（即 BV S-PK-01 的 Mark 坐标系偏移）。
// 在这个坐标里它就是刚体运动：整个台面（旋转中心在原点）跟着料做同一个刚体变换，吸嘴偏离旋转中心也不带误差（numpy 复算见 docs/superpowers/research/2026-10-13-q9c-code-survey.md 附录 A）
#include "AlignTypes.h"   // align::Vec2 / Axis3 / AxisSign / CoordPos / Pose
#include "AsmTypes.h"     // AsmErr
#include <QString>
#include <QVector>

namespace quartz::assembly {

// 20261013 ZJH 朝向分槽的槽数（约 0 / 90 / 180 / 270°）
inline constexpr int kAsmPickSlots = 4;
// 20261013 ZJH 两个料 Mark 间距的下限（mm）：再近连线朝向就求不准
inline constexpr double kAsmPickMinSpanMm = 1e-3;

// 20261013 ZJH 料坐标系（绝对坐标）
struct AsmPickFrame {
    align::Vec2 vOrigin;         // 原点：一个 Mark = 它本身；两个 Mark = 中点
    double      dDeg = 0.0;      // 朝向（度，平台坐标：Y 向下、顺时针为正）：一个 Mark = 它的角度；两个 Mark = Mark0 → Mark1 的连线
    double      dSpanMm = 0.0;   // 两个 Mark 的间距（一个 Mark 时为 0）
    int         nMarks = 0;      // Mark 个数（1 / 2）
};

// 20261013 ZJH 一槽示教
struct AsmPickTeach {
    bool         bValid = false;   // 示教过
    AsmPickFrame frame;            // 示教时的料坐标系
    align::Axis3 axisGrip;         // 抓取位姿（虚拟 XYD 轴位）
    qint64       nTsMs = 0;        // 示教时刻（墙钟毫秒）
    QString      strKey;           // 20261013 ZJH Q9c 评审 A-M1 示教时「料位置 + 它那份标定」的指纹（AsmRuntime::partFingerprint；空 = 老数据，不核）
};

// 20261013 ZJH 判定门限（0 = 不查）
struct AsmPickLimits {
    double dMaxShiftMm = 0.0;   // 抓取位姿相对示教抓取位姿的平移上限
    double dMaxTurnDeg = 0.0;   // 料相对示教的转角上限
    double dSpanTolMm = 0.5;    // 两个 Mark 的间距与示教之差的上限（认错 Mark / 拍错料时间距会变）
};

// 20261013 ZJH 拾取求解结果
struct AsmPickSolved {
    align::Axis3 axisPick;         // 抓取位姿（虚拟 XYD 轴位）
    align::Pose  poseDev;          // 料相对示教挪了多少（平台坐标：dX / dY = M' − M_b，dDeg = Δθ）
    double       dShiftMm = 0.0;   // 抓取位姿相对示教抓取位姿的平移（mm）
};

// 20261013 ZJH 料 Mark 的绝对坐标：imageToPlatform 的输出 + s⊙a（a = 拍照轴位），主点与辅助点都只动 XY、角度原样
align::CoordPos asmPartAbs(const align::CoordPos& posPlat, const align::Axis3& axisShot, const align::AxisSign& sign);
// 20261013 ZJH 料坐标系：vecAbs 按 Mark 序号排好（1 个或 2 个，绝对坐标）。个数不对返回 Config、两点间距 < kAsmPickMinSpanMm 返回 ComputeFailed，*pWhy 说原因
AsmErr asmPickFrame(const QVector<align::CoordPos>& vecAbs, AsmPickFrame* pOut, QString* pWhy);
// 20261013 ZJH 槽号：bSlots 关着恒 0；开着 floor(norm360(θ + 45°) / 90°)，即 [−45°, 45°) → 0、[45°, 135°) → 1……（边界按 [k·90° − 45°, k·90° + 45°)）
int asmPickSlot(double dDeg, bool bSlots);
// 20261013 ZJH 拾取求解：teach 没示教返回 PickNotTaught；Mark 个数与示教不同返回 Config；判定超了返回 OverRun 并点名哪一项。
// 判定之前的结果照样写进 *pOut（界面显示「差多少」）。20261013 ZJH Q9c 评审 A-M3：判定先间距、再转角、最后偏移（认错 Mark 时料坐标系本身就错）
AsmErr asmPickSolve(const AsmPickTeach& teach, const AsmPickFrame& now, const align::AxisSign& sign, const AsmPickLimits& lim, AsmPickSolved* pOut, QString* pWhy);
// 20261013 ZJH Q9c 评审 A-I1：对外的料偏差（结果表 devX / devY / devD、PLC 结果块、机器人回复、引擎变量的最近一次）是输出版——
// 同计算的产品偏差 P（align::productOffsetOutput：乘轴向，XDPY 翻 Y）；AsmPickSolved::poseDev 是平台坐标原值（判定用）
align::Pose asmPickDevOutput(const align::Pose& poseDevRaw, const align::PlatformParam& plat);

}   // namespace quartz::assembly
