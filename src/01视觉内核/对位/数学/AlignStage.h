#pragma once
// ============================================================================
// 20261011 ZJH Q4 运控平台构型的严格正逆解（设计 docs/superpowers/specs/2026-10-11-quartz-q4-platform-kin-design.md §1）。
//
// 架构照 BV（02 §2.2.6、§2.8.4）：对位求解、补偿、标定一律在**虚拟 XYD 空间**里做，物理平台只在运动输出那一层换算——
// 读当前轴位时做正解（实轴 → 位姿），下发时做逆解（位姿 → 实轴）。本文件只做这层换算的数学：
//   · UVW：三种构型 X1X2Y / XY1Y2 / X1X2Y1Y2 × 两种滑块（固定 = BV 缺省 / 移动），公式、方向约定、轴序与 BV vsUVW 一致；
//   · θXY：θ 转台在下、XY 在上，(轴平移) = R(−θ)·(x, y)，没有奇点；
//   · XYθ：原样（实轴就是虚拟轴）；
//   · 20261012 ZJH Q9a 机械手（平面：SCARA / 锁住 Z、Rx、Ry 的六轴）：控制器 (X, Y, Rz) = sign ⊙ 平台 (x, y, d)，下发目标核工作范围（够得着）。
// 位姿 Pose 一律是平台坐标（X 右、Y 下、D 顺时针，mm / 度）= BV 标准方向。
// 已登记的【修】（BV 不这么做，报告里列出，供差异登记表）：
//   X-05 θ → ±90° 时 tan / sec 发散，BV 照发——本库超出「允许转角」就报 OutOfRange、不写输出；
//   X-06 正解判别式 < 0 时 BV 直接 return、调用方拿到旧值——本库报 NoSolution、不写输出；平方引入的增根代回原式剔掉；
//   四轴 BV 正解只用 X1、X2、Y1（Y2 完全不参与，读数矛盾看不出来）——本库 x、y 用四轴最小二乘，再核一致性，差超门限报 Inconsistent。
// 纯 C++20 标准库（不含 Qt / HALCON）；失败一律返回 AlignStatus 且不写输出。
// ============================================================================
#include "AlignTypes.h"   // Vec2、Pose、AxisSign、AlignStatus
#include <array>          // std::array：最多 4 根实轴
#include <string>         // std::string：轴名

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261011 ZJH 常量
// ---------------------------------------------------------------------------
inline constexpr int kStageAxisMax = 4;          // 20261011 ZJH 实轴最多 4 根（X1X2Y1Y2）
inline constexpr double kPiBv = 3.14159265;      // 20261011 ZJH BV vsUVW 用的截断 π（UVW:134-144、406），正逆一致；只用于 UVW
inline constexpr double kUvwMaxDegLimit = 45.0;  // 20261011 ZJH 允许转角的上限（再大就贴近 tan / sec 的奇点了）
inline constexpr double kUvwAgreeMmLimit = 10.0;  // 20261011 ZJH 四轴一致性门限的上限（mm）
// 20261012 ZJH Q4 评审 A-3：读回来的位姿（正解、拍照时位姿算增量的那次逆解）比允许转角多收的余量（度）。
// PLC 读数 1 µm 量化与伺服跟随误差在缺省几何下约合 5e-4°，留一个数量级；下发的目标照旧严格按允许转角
inline constexpr double kStageReadSlackDeg = 0.01;
// 20261012 ZJH Q4 评审 A-4：四轴门限的下限（mm）——PLC 读数 1 µm 量化本身就会造成约 0.001–0.002 mm 的同类分歧，门限再小会随机报矛盾
inline constexpr double kUvwAgreeMmMin = 0.005;
// 20261012 ZJH Q4 评审 A-9：正解唯一的工程余量（度）——转折点要超过「允许转角 + max(允许转角, 这个值)」：平台被推过允许转角时
// 不会在允许转角里拿到镜像根冒充，转折点附近读数误差被放大的那一段也落在允许转角之外
inline constexpr double kUvwUniqueMarginDeg = 5.0;
// 20261012 ZJH Q4 评审 A-9：定转角那对同类轴的连接点至少相距（mm）——再近转角对读数太不敏感（1 µm 合 0.06° 量级），按重合拒
inline constexpr double kUvwPairMinMm = 1.0;
// 20261012 ZJH Q9a 机械手工作范围外半径的上限（mm，与机台示意的机械手范围同口径）
inline constexpr double kRobotRangeMaxMm = 5000.0;
// 20261012 ZJH Q9a 机械手基座坐标的上限（|x|、|y|，mm，与摆放 / 基座的显示设置同口径）
inline constexpr double kRobotBaseMaxMm = 100000.0;

// ---------------------------------------------------------------------------
// 20261011 ZJH 类型
// ---------------------------------------------------------------------------

// 20261011 ZJH 实轴读数 / 指令（mm；θXY 的 θ 轴、XYθ 的 D 轴为度）。nCount = 实际轴数，arrV 前 nCount 个有效
struct AxisVec {
    int nCount = 0;                                // 20261011 ZJH 轴数（0 = 空）
    std::array<double, kStageAxisMax> arrV{};      // 20261011 ZJH 各轴值，轴序见 stageAxisNames
};

// 20261011 ZJH 运控平台构型（CONTEXT.md「运控平台」）。整数值进方案，只能在末尾追加
enum class StageKind : int {
    Xyd = 0,  // 20261011 ZJH XYθ：XY 上叠 θ（实轴 = 虚拟轴）
    Uvw = 1,  // 20261011 ZJH UVW：三（四）根直线轴经滑块 + 转动副联动台面，没有独立 θ 轴
    Dxy = 2,  // 20261011 ZJH θXY：θ 转台在下、XY 在上（转台中心固定在机座上）
    Robot = 3,  // 20261012 ZJH Q9a 平面机械手：实轴 = 控制器 X / Y / Rz（设计 docs/superpowers/specs/2026-10-12-quartz-q9a-robot-stage-design.md §1.1）
};

// 20261011 ZJH UVW 构型。整数值 = BV PlatformType（ATD.h:318-337），导入 BV 中间平台时直接 static_cast
enum class UvwLayout : int {
    X1X2Y = 1,      // 20261011 ZJH 两根 X 一根 Y（即 XXY）；轴序 [X1, X2, Y]
    XY1Y2 = 2,      // 20261011 ZJH 一根 X 两根 Y；轴序 [X, Y1, Y2]（BV PLC 字段顺序）
    X1X2Y1Y2 = 14,  // 20261011 ZJH 四轴；轴序 [X1, X2, Y1, Y2]
};

// 20261011 ZJH UVW 滑块类型。整数值 = BV m_nUVWSliderType（未知值 BV 也按固定滑块）
enum class UvwSlider : int {
    Fixed = 0,   // 20261011 ZJH 固定滑块：转动副在滑座上（BV 缺省）
    Moving = 1,  // 20261011 ZJH 移动滑块：转动副在台面上
};

// 20261011 ZJH UVW 的一根实轴
struct UvwAxis {
    Vec2 vLink;       // 20261011 ZJH 连接点（mm，相对旋转中心）——按算法方向解释（Y 向上），BV 口径，不翻转
    int nSigma = 1;   // 20261011 ZJH 轴方向 σ（±1）：逆解最后乘 σ，正解开头乘 σ
};

// 20261011 ZJH UVW 参数（缺省 = BV X1X2Y 缺省几何、固定滑块）
struct UvwParam {
    UvwLayout eLayout = UvwLayout::X1X2Y;   // 20261011 ZJH 构型
    UvwSlider eSlider = UvwSlider::Fixed;   // 20261011 ZJH 滑块
    // 20261011 ZJH 各轴（按构型的轴序，用前 stageAxisCount 个）；缺省 = BV vsUVW.h 的 X1X2Y 缺省连接点
    std::array<UvwAxis, kStageAxisMax> arrAxis{UvwAxis{Vec2{67.5, -57.0}, 1}, UvwAxis{Vec2{67.5, 57.0}, 1},
                                               UvwAxis{Vec2{-57.0, 67.5}, 1}, UvwAxis{Vec2{0.0, 0.0}, 1}};
    double dMaxDeg = 10.0;    // 20261011 ZJH 允许转角（度，奇点防护）：逆解前、正解后都核，(0, 45]
    double dAgreeMm = 0.05;   // 20261011 ZJH 四轴读数允许的矛盾（mm，只四轴用）：同类两轴推出的平移之差 = 第四根轴实测与由其余三根推出的值之差，(0, 10]
};

// 20261012 ZJH Q9a 机械手参数（裁定 Q9a-R1 / R2）。平面机械手在平台坐标里就是一台 XYθ：旋转中心 = 控制器当前工具的 TCP 轴线
struct RobotParam {
    AxisSign sign;          // 20261012 ZJH 控制器 (X, Y, Rz) = sign ⊙ 平台 (x, y, d)；缺省 (+1, −1, −1)：基座右手系 Z 向上看下来，Y 向上 = 平台 −y、Rz 逆时针 = 平台 −d
    Vec2     vBase;         // 20261012 ZJH 基座在控制器坐标里的位置（mm；用基座坐标系时就是原点）
    double   dRMin = 0.0;   // 20261012 ZJH 工作范围内半径（mm）：TCP 到基座的平面距离不能小于它
    double   dRMax = 600.0;  // 20261012 ZJH 工作范围外半径（mm）：不能大于它
};

// 20261011 ZJH 运控平台的物理参数（装配工位定义里的 stage）
struct StageParam {
    StageKind eKind = StageKind::Xyd;   // 20261011 ZJH 构型
    UvwParam uvw;                       // 20261011 ZJH UVW 参数（eKind = Uvw 时用）
    AxisSign dxySign;                   // 20261011 ZJH θXY 的物理轴向（口径同 XYθ：平台量 = s ⊙ 轴量，缺省同 XYθ 出厂 (+1,−1,−1)；eKind = Dxy 时用）
    RobotParam robot;                   // 20261012 ZJH Q9a 机械手参数（eKind = Robot 时用）
};

// ---------------------------------------------------------------------------
// 20261011 ZJH 参数与轴信息
// ---------------------------------------------------------------------------

// 20261011 ZJH 某构型的 BV 缺省参数（连接点照 vsUVW.h、σ 全 +1、固定滑块、允许转角 10°、四轴门限 0.05 mm）
UvwParam uvwDefaultParam(UvwLayout eLayout);

// 20261011 ZJH 实轴根数：XYθ / θXY 3；X1X2Y / XY1Y2 3；X1X2Y1Y2 4；20261012 ZJH Q9a 机械手 3（X / Y / Rz）
int stageAxisCount(const StageParam& param);

// 20261011 ZJH 第 nIndex 根实轴的名字（数据，不翻译）："X1" "X2" "Y" / "X" "Y1" "Y2" / "X1" "X2" "Y1" "Y2" / "X" "Y" "θ" / "X" "Y" "D"；
// 20261012 ZJH Q9a 机械手 "X" "Y" "Rz"；越界返回空串
std::string stageAxisName(const StageParam& param, int nIndex);

// 20261011 ZJH 第 nIndex 根实轴是不是角度轴（单位度：XYθ 的 D、θXY 的 θ、20261012 ZJH 机械手的 Rz）；UVW 全是直线轴
bool stageAxisIsAngle(const StageParam& param, int nIndex);

// 20261012 ZJH Q8 第 nIndex 根直线轴沿平台哪个方向（机台示意画正向用）：真 = 沿 X，假 = 沿 Y。
// XYθ / θXY：第 0 根 X、第 1 根 Y；UVW 按构型（X1X2Y = [X, X, Y]、XY1Y2 = [X, Y, Y]、X1X2Y1Y2 = [X, X, Y, Y]）。角度轴与越界返回假
bool stageAxisAlongX(const StageParam& param, int nIndex);

// 20261011 ZJH 参数不合法的种类（调用方据此写点名的文字；本库不写中文）
enum class StageParamIssue : int {
    None = 0,            // 20261011 ZJH 合法
    Kind = 1,            // 20261011 ZJH 构型（StageKind）不认识
    Layout = 2,          // 20261011 ZJH UVW 构型不认识
    Slider = 3,          // 20261011 ZJH UVW 滑块类型不认识
    MaxDeg = 4,          // 20261011 ZJH 允许转角不在 (0, 45]
    AgreeMm = 5,         // 20261011 ZJH 四轴门限不在 [0.005, 10]（20261012 ZJH Q4 评审 A-4 加下限）
    LinkNotFinite = 6,   // 20261011 ZJH 连接点不是有限数（问题轴）
    Sigma = 7,           // 20261011 ZJH σ / 轴向不是 ±1（问题轴）
    PairDegenerate = 8,  // 20261011 ZJH 定转角的那对同类轴连接点重合（20261012 ZJH 相距不到 kUvwPairMinMm），定不出转角（问题轴 = 那对的第二根）
    NotUnique = 9,       // 20261011 ZJH 那对同类轴的转折点离允许转角太近（20261012 ZJH 要超过允许转角 + max(允许转角, 5°)），正解可能不唯一（问题轴 = 那对的第二根）
    RobotRange = 10,     // 20261012 ZJH Q9a 机械手工作范围不合法（要 0 ≤ 内半径 < 外半径 ≤ 5000 mm、有限数）
    RobotBase = 11,      // 20261012 ZJH Q9a 机械手基座不是有限数或超出 ±100000 mm
};

// 20261011 ZJH 定转角用的那对同类轴的下标（UVW：X1X2Y / X1X2Y1Y2 为 0、1；XY1Y2 为 1、2）；不是 UVW 时都写 −1
void stageThetaPair(const StageParam& param, int* pnFirst, int* pnSecond);

// 20261012 ZJH Q4 评审 A-9：UVW 定转角那对同类轴的转折点 |θ*|（度；没有转折点返回 +∞；不是 UVW 或构型不认识返回 −1）。点名文字用
double stageTurningPointDeg(const StageParam& param);

// 20261011 ZJH 参数校验：UVW 连接点有限、σ ∈ {±1}、同类两根轴的连接点定得出转角且正解在允许转角内唯一（留余量，见 kUvwUniqueMarginDeg）、允许转角 ∈ (0, 45]、
// 四轴门限 ∈ [0.005, 10]；θXY 轴向 ∈ {±1}；20261012 ZJH Q9a 机械手轴向 ∈ {±1}（问题轴 = 0 / 1 / 2）、基座有限且 |x|、|y| ≤ 100000、0 ≤ 内半径 < 外半径 ≤ 5000。
// 返回: Ok 或 InvalidArgument；pnBadAxis（可空）写问题所在的轴下标（与轴无关写 −1）；
// peIssue（可空）写问题种类
AlignStatus validateStageParam(const StageParam& param, int* pnBadAxis = nullptr, StageParamIssue* peIssue = nullptr);

// ---------------------------------------------------------------------------
// 20261011 ZJH 正逆解与轴增量
// ---------------------------------------------------------------------------

// 20261011 ZJH 逆解：虚拟位姿（平台坐标）→ 实轴。
// 返回: Ok；InvalidArgument（输出空、参数非法、输入非有限）；OutOfRange（UVW |D| 超出允许转角）；NonFinite（算出非有限）。失败不写 *pOut
// 20261012 ZJH Q4 评审 A-3：dSlackDeg = 允许转角之外再收的余量（度）。下发目标用 0（严格）；由读数正解来的位姿（拍照时位姿算增量）用 kStageReadSlackDeg
// 20261012 ZJH Q9a 机械手：余量为 0（下发目标）时核工作范围，TCP 到基座的平面距离不在 [内半径, 外半径] 报 OutOfRange（够不着，裁定 Q9a-R2）；
// 余量 > 0（读数来的位姿：机械手自己就在那里）不核
AlignStatus stageInverse(const StageParam& param, const Pose& pose, AxisVec* pOut, double dSlackDeg = 0.0);

// 20261012 ZJH Q9a 机械手：位姿 pose（平台坐标）对应的 TCP 到基座的平面距离（mm；控制器坐标里算：hypot(sX·x − bx, sY·y − by)）。
// 报「够不着」时点名用；参数不是有限数时结果也不是有限数
double robotReachMm(const RobotParam& robot, const Pose& pose);

// 20261011 ZJH 正解：实轴 → 虚拟位姿（平台坐标）。
// 返回: Ok；InvalidArgument（输出空、参数非法、轴数不对、读数非有限）；NoSolution（无实根：读数与机构参数对不上）；
//       OutOfRange（解出的转角超出允许转角）；Inconsistent（四轴读数互相矛盾，超过 dAgreeMm）。失败不写 *pOut
// 20261012 ZJH Q4 评审 A-5：正解失败时的诊断（可空）。Inconsistent 时写出分歧量与矛盾的那一类两根轴（四轴 = 第四根实测与由其余三根推出的值之差）
struct StageForwardDiag {
    double dSpreadMm = 0.0;   // 同类方程之间的分歧（mm）
    int    nAxisA = -1;       // 矛盾那一类的第一根（轴下标）
    int    nAxisB = -1;       // 第二根
};
AlignStatus stageForward(const StageParam& param, const AxisVec& axes, Pose* pOut, StageForwardDiag* pDiag = nullptr);

// 20261011 ZJH 轴增量：IK(P_end) − IK(P_end − Δ)（UVW 非线性，不能对偏差直接逆解；BV CPX:824-847）。
// 参数: poseEnd - 绝对目标位姿；poseDelta - 这一步的位姿变化（运动版偏差）；pOut - 各轴增量
// 返回: 同 stageInverse（两次逆解任一失败即失败，不写 *pOut）
AlignStatus stageIncrement(const StageParam& param, const Pose& poseEnd, const Pose& poseDelta, AxisVec* pOut);

}  // namespace quartz::align
