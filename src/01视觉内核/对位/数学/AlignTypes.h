#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：对位数学库的公共数据类型（纯 C++20 标准库，不含 Qt / HALCON）。
//
// 规格依据：docs/reference/bettervision/02-对位算法库与标定数学.md §2.0.2（记号）、§2.2（坐标系与数据结构），
//           docs/reference/bettervision/10-复刻规格与缺陷清单.md §3（S-* 规格编号）。
// 约定（与 BV 一致，见 02 §2.2.1）：
//   · 平台坐标系左手系：X 右、Y 下、D 顺时针为正；单位 mm 与度；原点 = 当前旋转中心；
//   · 图像坐标 u 右、v 下，单位像素；
//   · 所有枚举的整数值与 BV 原值一一对应（导入 BV 配置时直接 static_cast），不得重排；
//   · 本库不写中文报错串：失败一律返回 AlignStatus 枚举，文字由调用方（引擎 / 界面）翻译。
// 本文件同时把 B 阶段（补偿 / 求解 / 输出 / 迭代）要用的类型一并定义好，B 阶段只加函数不改类型。
// 20261006 ZJH P2-1 追加（只加字段与类型、不改已有字段的含义与缺省值，P1 的调用方与配置往返不受影响）：
//   kMaxPosNum、AlignPosSet（自选点）、ProductSizeInfo（产品尺寸，对角补偿与位置虚拟用）、
//   AlignSolveParam 的 posSet 与 K-12 两个修正开关。
// ============================================================================
#include <array>    // std::array：定长数组（12 个走位像点、4 个辅助点、h0..h8）

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 常量（k 前缀）。数值取自 BV 头文件宏，改了就和导入的 BV 配置对不上
// ---------------------------------------------------------------------------
inline constexpr double kPi = 3.14159265358979323846;   // 20261005 ZJH π，取 BV svMath.h 的 skPI 同值（双精度下与 M_PI 相同）
inline constexpr int kAuxPointCount = 4;                // 20261005 ZJH 每个 CCoordPos 带的辅助点个数（BV MaxAuxiliaryPosNum=4）
inline constexpr int kCalibMovePointCount = 12;         // 20261005 ZJH XYD 九点标定的走位点数（BV CALIBMOVEPOSNUM=12）
inline constexpr int kCalibFitPointCount = 9;           // 20261005 ZJH 九点标定参与 H 拟合的点对数（走位 0..8）
inline constexpr int kRefineMovePointCount = 3;         // 20261005 ZJH 旋转中心求精的走位点数（+θ、−θ、基准）
inline constexpr int kOffsetGroupCount = 25;            // 20261005 ZJH 补偿表组数（BV ALIGNOFFSETNUM=25）
inline constexpr int kBenchOffsetGroupCount = 25;       // 20261005 ZJH 基准补偿表组数（BV ALIGNBENCHOFFSETNUM=25）
inline constexpr int kDistortionParamCount = 15;        // 20261005 ZJH 畸变非线性投影参数个数 p0..p14
inline constexpr int kAlignErrorUiBase = 7100;          // 20261005 ZJH 对位错误码 −1 对应的界面错误号（BVA:54079）
inline constexpr int kMaxPosNum = 10;                   // 20261006 ZJH 位置数上限（BV MAXPOSNUM=10，vsAlignToolDef.h:21）：自选点启用表的长度

// ---------------------------------------------------------------------------
// 20261005 ZJH 基础几何量。POD 字段带类型前缀、不带 m_
// ---------------------------------------------------------------------------

// 20261005 ZJH 二维向量 / 点：像素坐标（px）或平台坐标（mm）共用
struct Vec2 {
    double dX = 0.0;  // 20261005 ZJH X 分量：图像 u（右）或平台 X（右）
    double dY = 0.0;  // 20261005 ZJH Y 分量：图像 v（下）或平台 Y（下）

    bool operator==(const Vec2&) const = default;   // 20261012 ZJH Q8 评审 B 次要 3：逐分量相等（机台示意整份比较用；仍是聚合）
};

// 20261005 ZJH 向量加：平台坐标的平移叠加、像素偏移还原等处用
inline constexpr Vec2 operator+(const Vec2& a, const Vec2& b) {
    return Vec2{a.dX + b.dX, a.dY + b.dY};  // 20261005 ZJH 返回逐分量和
}
// 20261005 ZJH 向量减：像素偏移 u−m、平台差 P−B' 等处用
inline constexpr Vec2 operator-(const Vec2& a, const Vec2& b) {
    return Vec2{a.dX - b.dX, a.dY - b.dY};  // 20261005 ZJH 返回逐分量差
}
// 20261005 ZJH 向量数乘：取平均（×0.5）等处用
inline constexpr Vec2 operator*(const Vec2& a, double dK) {
    return Vec2{a.dX * dK, a.dY * dK};  // 20261005 ZJH 返回逐分量乘以标量
}
// 20261005 ZJH 向量取负：平移反向等处用
inline constexpr Vec2 operator-(const Vec2& a) {
    return Vec2{-a.dX, -a.dY};  // 20261005 ZJH 返回逐分量取负
}

// 20261005 ZJH 平台位姿 / 偏差（产品偏差、平台偏差、补偿量都是这个形状）
struct Pose {
    double dX = 0.0;    // 20261005 ZJH X（mm）
    double dY = 0.0;    // 20261005 ZJH Y（mm）
    double dDeg = 0.0;  // 20261005 ZJH 角度（度，平台坐标系里顺时针为正）
};

// 20261005 ZJH 轴位（PLC 侧读数 / 指令）：BV CPlatformXYDAxisPos{m_dPosX, m_dPosY, m_dAngle}
struct Axis3 {
    double dX = 0.0;  // 20261005 ZJH X 轴位（mm）
    double dY = 0.0;  // 20261005 ZJH Y 轴位（mm）
    double dD = 0.0;  // 20261005 ZJH D 轴位：直接驱动时是角度（度），直线驱动时是直线轴行程（mm）
};

// 20261005 ZJH 轴方向符号 s（02 §2.2.2）：PLC 轴正向与平台坐标正向相同取 +1，相反取 −1。
// 缺省值是 BV XYD 平台的出厂缺省（ATD.h:951-953）：X 向右 +1、Y 向上 −1、D 逆时针 −1
struct AxisSign {
    int nX = 1;   // 20261005 ZJH X 轴符号
    int nY = -1;  // 20261005 ZJH Y 轴符号
    int nD = -1;  // 20261005 ZJH D 轴符号
};

// 20261005 ZJH BV 轴方向类型（PlatformAxisDirectType，ATD.h:362-367）的整数值 → 符号。
// BV 处处写「eDirectNegative == 类型 ? 取负 : 不变」，所以只有 −1 映射到 −1，1 与 2（eDirectNone）都映射到 +1
inline constexpr int axisSignFromDirectType(int nDirectType) {
    return (nDirectType == -1) ? -1 : 1;  // 20261005 ZJH 返回 ±1：−1 = 反向，其余 = 同向
}

// 20261005 ZJH 坐标点（BV CCoordPos）：主点 + 4 个辅助点。主点角度是线工具给的线角（度）
struct CoordPos {
    Vec2 vPos;                                     // 20261005 ZJH 主点
    double dAngle = 0.0;                           // 20261005 ZJH 主点角度（度）
    std::array<Vec2, kAuxPointCount> arrAux{};     // 20261005 ZJH 辅助点 0..3（找线的两条边上的点、权重模式的圆心等）
    std::array<double, kAuxPointCount> arrAuxAngle{};  // 20261005 ZJH 辅助点角度（度）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 枚举（enum class，整数值 = BV 原值）
// ---------------------------------------------------------------------------

// 20261005 ZJH 平台类型（ATD.h:318-337）。P1 只实现 XYD，其余类型的函数一律返回 AlignStatus::NotSupported
enum class PlatformType : int {
    Unknown = -1,    // 20261005 ZJH 未知
    XYD = 0,         // 20261005 ZJH XY 上叠 D，产品随平台（P1 唯一实现的类型）
    X1X2Y = 1,       // 20261005 ZJH UVW：两根 X 一根 Y（P6）
    XY1Y2 = 2,       // 20261005 ZJH UVW：一根 X 两根 Y（P6）
    XY = 3,          // 20261005 ZJH 只有 XY（P6）
    YX1X2PD = 4,     // 20261005 ZJH BV 不支持（分派落 default）
    YDPX1X2 = 5,     // 20261005 ZJH BV 不支持
    DXY = 6,         // 20261005 ZJH BV 不支持
    XD = 7,          // 20261005 ZJH 缺 Y 轴（P6）
    YD = 8,          // 20261005 ZJH 缺 X 轴（P6）
    XDPY = 9,        // 20261005 ZJH XD 平台 + 另一处 Y 平台（P6）
    XDPY1 = 10,      // 20261005 ZJH 同上的另一种标定法（P6）
    XYPD = 11,       // 20261005 ZJH XY 平台 + 目标侧独立 D（P6）
    X = 12,          // 20261005 ZJH 单 X 轴（P6）
    Y = 13,          // 20261005 ZJH 单 Y 轴（P6）
    X1X2Y1Y2 = 14,   // 20261005 ZJH UVW 四轴（P6）
};

// 20261005 ZJH 相机安装方式（CamPlatformType，ATD.h:292-299）。P1 只做相机固定 SepFix
enum class CamPlatformType : int {
    Unknown = -1,  // 20261005 ZJH 未知
    SepFix = 0,    // 20261005 ZJH 独立固定安装（P1）
    SepX = 1,      // 20261005 ZJH 独立 X 轴（P6）
    SepXY = 2,     // 20261005 ZJH 独立 XY 轴（P6）
    ShareX = 3,    // 20261005 ZJH 共享平台 X 轴（P6；标定走位 BV 直接返回空）
    // 20261014 ZJH Q10b-T1（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §1、裁定 Q10b-R1 / R2）：随动相机（末尾追加，数值不是 BV 的）。
    // 只在 imageToPlatform / platformToImage 认；对位引擎（BV 兼容模式）的其它路径照旧只认 SepFix
    ShareXY = 4,   // 20261014 ZJH 随动（随 XY）：相机装在 XY 运动部件上、不随转角——P = B + H(u − m)
    ShareXYD = 5,  // 20261014 ZJH 眼在手上（随 XY 与转角）：P = R(θc)·(B + H(u − m))，θc = s_D·(a_d − Q_d)
};

// 20261005 ZJH D 轴驱动方式（PlatformDDriveType，ATD.h:376-380）
enum class DDriveType : int {
    Direct = 0,  // 20261005 ZJH 直接驱动：D 轴读数就是角度
    Line = 1,    // 20261005 ZJH 直线驱动：D 轴读数是推杆行程（mm），角度要按臂长换算
};

// 20261005 ZJH 直线驱动形式（PlatformDDriveLineType，ATD.h:383-387）
enum class DDriveLineType : int {
    Fixed = 0,  // 20261005 ZJH 固定型：接触点一直在直线轴上，用 tan
    Shift = 1,  // 20261005 ZJH 滑动型：接触点不总在直线轴上，用 sin
};

// 20261005 ZJH H 拟合自由度（svHomography.h HomographyDOF）
enum class HomographyDof : int {
    Auto = 0,               // 20261005 ZJH 由点数自动选（规则见 AlignHomography.h）
    ScaleRotate = 1,        // 20261005 ZJH 相似变换（4 自由度，无镜像）
    ScaleXYRotateXY = 2,    // 20261005 ZJH 仿射（6 自由度）
    Project = 3,            // 20261005 ZJH 射影（8 自由度，h8=1）
    ScaleRotateMirror = 4,  // 20261005 ZJH 带镜像相似：BV 设值时改成 Auto，界面也选不到，本库不实现
};

// 20261005 ZJH 标定方式（CalibMarkPatternMode，ATP.h:20-29）。P1 只做 0 模板标定
enum class CalibMarkPatternMode : int {
    Traditional = 0,       // 20261005 ZJH 模板（P1）
    DmCode = 1,            // 20261005 ZJH 二维码（自动）（P6）
    WholeDmCodeBoard = 2,  // 20261005 ZJH 全局二维码靶标（P6，运行换算走 H2·H1）
    ManualDmCode = 3,      // 20261005 ZJH 二维码（手动）（P6，运行换算轴平移整体清零）
    ManualBoard = 4,       // 20261005 ZJH 棋盘格（手动）（P6，同上）
};

// 20261005 ZJH 目标自标定对位模式（TargetAutoCalibAlignMode，BAT.h:121-126）
enum class TargetAutoCalibAlignMode : int {
    Default = 0,   // 20261005 ZJH eAlignDefort：目标不自标定（靠关联）
    OnObject = 1,  // 20261005 ZJH 产品在对象端对准再由 PLC 移固定距离到目标端：目标槽换算改用对象槽 Q
    ToTarget = 2,  // 20261005 ZJH 全工程无引用（C-13），行为等同「非缺省即自标定」
};

// 20261005 ZJH 目标是否随平台移动（AlignerTargetMoveType，BAT.h:106-110）：决定目标轴修正用哪个对象轴位
enum class TargetMoveType : int {
    NoMove = 0,          // 20261005 ZJH 不随平台移动：用对象最后一个拍照轴位
    MoveByPlatform = 1,  // 20261005 ZJH 随平台移动：用对应序号的对象轴位
};

// 20261005 ZJH 对位移动类型（AlignerMoveType，ATP.h:397-406）。求解只特判 XY（K-06）
enum class AlignMoveType : int {
    XYD = 0,  // 20261005 ZJH 移动 XYD（缺省）
    XY = 1,   // 20261005 ZJH 只移动 XY：产品偏差角与平台角都清零
    XD = 2,   // 20261005 ZJH 只移动 XD（求解里没有处理）
    YD = 3,   // 20261005 ZJH 只移动 YD（同上）
    X = 4,    // 20261005 ZJH 只移动 X（同上）
    Y = 5,    // 20261005 ZJH 只移动 Y（同上）
    D = 6,    // 20261005 ZJH 只移动 D（同上）
};

// 20261005 ZJH 补偿坐标系类型（AlignerOffsetCoordType，ATP.h:426-433）。P1 做 0/1/2，3/4 归 P2
enum class OffsetCoordType : int {
    MarkCoord = 0,           // 20261005 ZJH Mark 坐标系：绕产品中心转、沿产品角平移
    PlatformCoord = 1,       // 20261005 ZJH 平台坐标系：绕平台原点转、直接平移
    MarkPlatformCoord = 2,   // 20261005 ZJH 混合：角度按 Mark 坐标系、XY 按平台坐标系
    MarkCoordDiagonal = 3,   // 20261005 ZJH 对角 Mark 坐标系（P2）
    MarkCoordDiagonal2 = 4,  // 20261005 ZJH 对角 Mark 坐标系 2（P2）
};

// 20261005 ZJH 2v2 对位方式（Aligner2Vs2Type，ATP.h:817-834）。P1 九种全做：方式 7/8 的求解与方式 0 同式，
// 但两侧点必须先经 AlignSolve 的 restructPoints 做辅助点重构（02 §2.5.4，2v2 部分已提前到 P1）
enum class Align2v2Mode : int {
    MainPosCenter = 0,          // 20261005 ZJH 定位点中心对位（缺省）
    MainPosC1 = 1,              // 20261005 ZJH 定位点基准 1
    MainPosC2 = 2,              // 20261005 ZJH 定位点基准 2
    MainPosP1AuxL2 = 3,         // 20261005 ZJH 定位点 1 + 辅助点边 2
    AuxL1MainPosP2 = 4,         // 20261005 ZJH 辅助点边 1 + 定位点 2
    AuxL12L1 = 5,               // 20261005 ZJH 辅助点边对边，基准边 1
    AuxL12L2 = 6,               // 20261005 ZJH 辅助点边对边，基准边 2
    AuxPosCenter = 7,           // 20261005 ZJH 辅助点中心对位（触发两点重构：侧边线过侧边点与主点）
    AuxPosVerticalCenter = 8,   // 20261005 ZJH 辅助点垂直中心对位（触发两点重构：侧边线过侧边点并垂直公共边）
};

// 20261005 ZJH 3v3 对位方式（Aligner3Vs3Type，ATP.h:839-847）（P2）
enum class Align3v3Mode : int {
    MainPosOptimize = 0,  // 20261005 ZJH 最优化（缺省）
    MainPos123C1 = 1,     // 20261005 ZJH 基准 1
    MainPos123C2 = 2,     // 20261005 ZJH 基准 2
    MainPos123C3 = 3,     // 20261005 ZJH 基准 3
};

// 20261005 ZJH 4v4 对位方式（Aligner4Vs4Type，ATP.h:852-870）（P2）
enum class Align4v4Mode : int {
    MainPosOptimize = 0,         // 20261005 ZJH 定位点最优化（缺省）
    AuxPosOptimize = 1,          // 20261005 ZJH 辅助点最优化
    MainPosGeometry = 2,         // 20261005 ZJH 定位点几何
    AuxPosGeometry = 3,          // 20261005 ZJH 辅助点几何
    MainPos123C1 = 4,            // 20261005 ZJH 位置 123 基准 1
    MainPos124C2 = 5,            // 20261005 ZJH 位置 124 基准 2
    MainPos134C3 = 6,            // 20261005 ZJH 位置 134 基准 3
    MainPos234C4 = 7,            // 20261005 ZJH 位置 234 基准 4
    MainPosOptimizeWeight = 8,   // 20261005 ZJH 定位点最优化 + 权重
    AuxPosOptimizeWeight = 9,    // 20261005 ZJH 辅助点最优化 + 权重
    MainPosGeometryWeight = 10,  // 20261005 ZJH 定位点几何 + 权重
    AuxPosGeometryWeight = 11,   // 20261005 ZJH 辅助点几何 + 权重
    Custom = 12,                 // 20261005 ZJH 自选点
};

// 20261005 ZJH 5v5 对位方式（Aligner5Vs5Type，ATP.h:874-885）（P2）
enum class Align5v5Mode : int {
    MainPosOptimize = 0,         // 20261005 ZJH 最优化（缺省；BV 位姿函数这一支是空分支）
    MainPosOptimizeWeight = 1,   // 20261005 ZJH 定位点最优化 + 权重
    AuxPosOptimizeWeight = 2,    // 20261005 ZJH 辅助点最优化 + 权重
    MainPosGeometryWeight = 3,   // 20261005 ZJH 定位点几何 + 权重
    AuxPosGeometryWeight = 4,    // 20261005 ZJH 辅助点几何 + 权重
    Custom = 5,                  // 20261005 ZJH 自选点
};

// 20261005 ZJH 对位角度垂直模式（AlignAngleVecticalMode，缺省 2）：几何法里先改目标角，最优化路径不用
enum class VerticalMode : int {
    Minus90 = 0,  // 20261005 ZJH θ_T ← SN(SN(θ_T) − 90°)
    Plus90 = 1,   // 20261005 ZJH θ_T ← SN(SN(θ_T) + 90°)
    None = 2,     // 20261005 ZJH 不变（缺省）
};

// 20261005 ZJH 刚体最小二乘方法（svHomography.h AlignMethod）；二者差别不可见（02 Q2）
enum class RigidMethod : int {
    MinDistance = 0,      // 20261005 ZJH 最小距离
    AverageDistance = 1,  // 20261005 ZJH 平均距离（BV 缺省）
};

// 20261005 ZJH 一次对位精度判定口径（m_nAlignPrecisionType，缺省 0）
enum class PrecisionType : int {
    Product = 0,   // 20261005 ZJH 比产品偏差 D/Y/X
    Platform = 1,  // 20261005 ZJH 比平台偏差
};

// 20261005 ZJH 对位错误码（m_nAlignErrNum，02 §2.5.1）：−1…−10 与 BV 一一对应，界面号 7100…7109。
// 文字描述（中文）不在本库——由引擎按「Err:%d 」+ 翻译后的描述拼（S-PIX-10）
enum class AlignError : int {
    None = 0,                       // 20261005 ZJH 无错误
    CalibEmpty = -1,                // 20261005 ZJH 标定结果为空（7100）
    CalibInvalid = -2,              // 20261005 ZJH 标定信息无效（7101）
    ObjectSearchNotAllOk = -3,      // 20261005 ZJH 对象图像定位未全 OK（7102）
    TargetSearchNotAllOk = -4,      // 20261005 ZJH 目标图像定位未全 OK（7103）
    ObjectPlatformCalcFailed = -5,  // 20261005 ZJH 对象平台坐标计算失败（7104）
    ObjectRestructFailed = -6,      // 20261005 ZJH 对象重构点失败（7105）
    ObjectOffsetFailed = -7,        // 20261005 ZJH 对象补偿失败（7106）
    TargetPlatformCalcFailed = -8,  // 20261005 ZJH 目标平台坐标计算失败（7107）
    TargetRestructFailed = -9,      // 20261005 ZJH 目标重构点失败（7108）
    PlatformOffsetCalcFailed = -10,  // 20261005 ZJH 平台偏差计算失败（7109）
};

// 20261005 ZJH 本库函数的返回状态（与 AlignError 分开：AlignError 是 BV 对外可见的错误号，AlignStatus 是库内失败原因）
enum class AlignStatus : int {
    Ok = 0,               // 20261005 ZJH 成功
    NotSupported = 1,     // 20261005 ZJH P1 未实现的平台类型 / 标定方式 / 相机安装 / 畸变校正等
    InvalidArgument = 2,  // 20261005 ZJH 参数非法（负步长、负求精角、空输入、槽号越界等）
    NotEnoughPoints = 3,  // 20261005 ZJH 点数不足（九点标定少于 12 个像点、拟合点数少于自由度要求）
    Singular = 4,         // 20261005 ZJH 奇异（R−I 不可逆、H 不可逆、拟合矩阵秩亏、射影分母为 0）
    CalibInvalid = 5,     // 20261005 ZJH 标定结果无效（Valid=false）
    NonFinite = 6,        // 20261005 ZJH 出现 NaN / Inf（如直线驱动 asin 定义域外，BV 无防护，本库拒绝——X-05 原则）
    OutOfRange = 7,       // 20261005 ZJH 数值越界（如整数化超出 int32）
    NoSolution = 8,       // 20261011 ZJH Q4 运控平台正解无实根：实轴读数与机构参数对不上（BV X-06 静默不写输出，本库报错）
    Inconsistent = 9,     // 20261011 ZJH Q4 四轴 UVW 读数互相矛盾（超过门限；BV 的 Y2 完全不参与、看不出来）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH 平台与标定参数
// ---------------------------------------------------------------------------

// 20261005 ZJH 平台参数（BV CPlatformXYDInfo 的对位相关子集，缺省值同 ATD.h:951-958）
struct PlatformParam {
    PlatformType eType = PlatformType::XYD;            // 20261005 ZJH 平台类型
    AxisSign sign;                                      // 20261005 ZJH 轴方向符号 s，缺省 (+1,−1,−1)
    DDriveType eDDrive = DDriveType::Direct;            // 20261005 ZJH D 轴驱动方式，缺省直接驱动
    DDriveLineType eDLine = DDriveLineType::Fixed;      // 20261005 ZJH 直线驱动形式，缺省固定型
    double dRotationLength = 100.0;                     // 20261005 ZJH 直线驱动臂长 L（mm），缺省 100
    CamPlatformType eCam = CamPlatformType::SepFix;     // 20261005 ZJH 相机安装方式，P1 只支持 SepFix
};

// 20261005 ZJH 标定走位的平台选项（vsBaseAlignTool-01 §2：m_bCalibSendRelativePos、m_bCalibrateChangeX/Y/DDirection）
struct CalibMoveOption {
    bool bSendRelative = false;  // 20261005 ZJH 标定走位发相对量（自后向前差分，首项 0）
    bool bChangeX = false;       // 20261005 ZJH 标定走位 X 取反（只翻走位，不翻拟合与运行输出，K-08）
    bool bChangeY = false;       // 20261005 ZJH 标定走位 Y 取反
    bool bChangeD = false;       // 20261005 ZJH 标定走位 D 取反
};

// 20261005 ZJH 每位置一份的标定参数（BV CCalibrateParam，缺省值以构造函数为准 ATP:130-147，裁定 02 §2.0.3 #2）
struct CalibParam {
    Pose poseStep{0.2, 0.2, 0.5};   // 20261005 ZJH 平台步长 Δx（mm）、Δy（mm）、Δθ（度）；只收非负
    Vec2 vCameraStep{0.2, 0.2};     // 20261005 ZJH 相机轴步长（相机轴标定是 BV 死代码，只为导入保留）
    double dRefineMoveDeg = 0.5;    // 20261005 ZJH 求精角（度）；只收非负（K-15：负值会让 |sin| 分母方向反）
    int nRefineTimes = 3;           // 20261005 ZJH 求精次数（不是移动次数）
    int nSearchDelayMs = 100;       // 20261005 ZJH 走位到位后的搜索延时（ms）
    int nEnableDisCor = 0;          // 20261005 ZJH 畸变校正启用；P1 遇到 ≠0 报不支持（S-CAL-13、QZ-12）
    double dTileX = 1.0;            // 20261005 ZJH 畸变标定格 X 物理尺寸
    double dTileY = 1.0;            // 20261005 ZJH 畸变标定格 Y 物理尺寸
    bool bOutPoints = false;        // 20261005 ZJH 畸变标定是否启用外围点
    int nThre = 16;                 // 20261005 ZJH 畸变标定阈值
    CalibMarkPatternMode eMarkPattern = CalibMarkPatternMode::Traditional;  // 20261005 ZJH 标定方式，缺省模板
};

// 20261005 ZJH 畸变（非线性投影）标定结果：p0..p14 + RMS，P1 只原样往返（S-CAL-13）
struct DistortionResult {
    // 20261005 ZJH 未标定缺省值（09-#11）：[1,0,0,0,1,0,0,0,1,0,1,1,0,0,0]
    std::array<double, kDistortionParamCount> arrP{1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 1.0, 1.0, 0.0, 0.0, 0.0};
    double dRms = 0.0;  // 20261005 ZJH 拟合 RMS（未标定 0）
};

// 20261005 ZJH 3×3 单应矩阵 H，行主序 h0..h8；作用在「像素偏移」上、输出「平台偏移」（02 §2.2.4）
struct Homography {
    std::array<double, 9> arrH{1.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 1.0};  // 20261005 ZJH 缺省单位阵
};

// 20261005 ZJH 一个标定槽的结果（BV CCalibratedInfo，02 §2.2.5）。槽下标 c = i + N·e
struct CalibInfo {
    Homography h;                     // 20261005 ZJH 像素偏移 → 平台偏移（PlatTMH）
    Vec2 vBenchPlatform;              // 20261005 ZJH B：基准 Mark 相对旋转中心的平台坐标（MarkPlatCoord）
    Vec2 vBenchImage;                 // 20261005 ZJH m：基准 Mark 像素（MarkImgCoord）
    Axis3 axisBench;                  // 20261005 ZJH Q：标定基准轴位（PlatAxisPos）
    double dImageToPlatformDeg = 0.0;  // 20261005 ZJH φ：图像 → 平台夹角（九点标定恒 0，XML 键原文拼写 Anlge）
    bool bValid = false;              // 20261005 ZJH 是否有效
    std::array<Vec2, kCalibMovePointCount> arrObjectImg{};  // 20261005 ZJH 走位像点存档（评价 / 诊断用）
    std::array<Vec2, kCalibMovePointCount> arrTargetImg{};  // 20261005 ZJH 目标平面像点存档（nMarkType=0，P6）
    Vec2 vRefineOffset;               // 20261005 ZJH 求精增量 g（PlatRefineOffset）；关联模式里存最大误差（P6）
    Vec2 vRefineOffsetH1;             // 20261005 ZJH 全局二维码 H1 最大误差（P6，导入原样保留）
    Vec2 vRefineOffsetH2;             // 20261005 ZJH 全局二维码 H2 最大误差（P6，导入原样保留）
    Homography h1;                    // 20261005 ZJH 全局二维码：像素 → 靶标（P6，导入原样保留）
    Homography h2;                    // 20261005 ZJH 全局二维码：靶标 → 平台（P6，导入原样保留）
    Homography h3;                    // 20261005 ZJH 高低平面映射（BV 计算块是 if(0) 死代码，只为往返保留）
    std::array<double, 4> arrA{1.0, 0.0, 0.0, 1.0};  // 20261005 ZJH 2×2 矩阵 A 行主序（九点结果恒为单位阵，PlatTM）
    std::array<double, 4> arrCamA{1.0, 0.0, 0.0, 1.0};  // 20261005 ZJH 相机轴 → 平台 2×2（CamTM，P6）
    Vec2 vCamAxisBench;               // 20261005 ZJH 相机轴基准位（P6）
    Vec2 vCamAxisPlatformBench;       // 20261005 ZJH 相机所在轴基准位（P6）
    DistortionResult distortion;      // 20261005 ZJH 畸变结果（DistorCorrResult）
};

// ---------------------------------------------------------------------------
// 20261005 ZJH B 阶段（补偿 / 求解 / 输出 / 迭代）要用的类型，A 阶段先定好
// ---------------------------------------------------------------------------

// 20261005 ZJH 一组补偿量（补偿表 25 组之一、基础补偿、基准补偿都是这个形状）
struct OffsetEntry {
    double dX = 0.0;  // 20261005 ZJH X 补偿（mm）
    double dY = 0.0;  // 20261005 ZJH Y 补偿（mm）
    double dD = 0.0;  // 20261005 ZJH 角度补偿（度）
};

// 20261005 ZJH 补偿方向开关（BV m_ProductOffsetInfo）：先逐轴取反、后 X/Y 对调（BAT:29197-29220）
struct OffsetDirectionFlags {
    bool bReverseX = false;  // 20261005 ZJH m_bEnableProductOffsetXDirection：X 取反
    bool bReverseY = false;  // 20261005 ZJH m_bEnableProductOffsetYDirection：Y 取反
    bool bReverseD = false;  // 20261005 ZJH m_bEnableProductOffsetDDirection：D 取反
    bool bSwapXY = false;    // 20261005 ZJH m_bEnableProductOffsetXSetting：X、Y 对调
};

// 20261006 ZJH 自选点设置（BV tagAlignPosSet，ATP.h:1314-1347；07 §6.3 D 表 AlignPosSet 键）。
// 四个 n* 存的是界面组合框的**下标**（编码见 AlignCustomPoint.h），运行时按同一规则解码（S-SOL-06）
struct AlignPosSet {
    // 20261006 ZJH 对象侧启用的位置（下标 = 该侧位置序号，缺省只启用 0、1）
    std::array<bool, kMaxPosNum> arrEnableObject{true, true, false, false, false, false, false, false, false, false};
    // 20261006 ZJH 目标侧启用的位置（同上；分离时目标侧的下标也从 0 起，界面显示号另加 N/2）
    std::array<bool, kMaxPosNum> arrEnableTarget{true, true, false, false, false, false, false, false, false, false};
    int nObjectPos = 0;            // 20261006 ZJH m_eObjectAlignPos：对象「对位位置」组合框下标
    int nObjectAngle = 0;          // 20261006 ZJH m_eObjectAlignAngle：对象「对位角度」组合框下标
    int nTargetPos = 0;            // 20261006 ZJH m_eTargetAlignPos：目标「对位位置」组合框下标
    int nTargetAngle = 0;          // 20261006 ZJH m_eTargetAlignAngle：目标「对位角度」组合框下标
    bool bOnlyUsedObject = true;   // 20261006 ZJH OnlyUsedObject：只在尺寸复核里用（vsXYDVisionAlignCheck.cpp:3721），数学库不读，只为导入往返
    bool bOnlyUsedTarget = true;   // 20261006 ZJH OnlyUsedTarget：同上（vsXYDVisionAlignCheck.cpp:1402）
};

// 20261006 ZJH 产品尺寸（BV CProductSizeInfo，缺省全 0，ATP:15-21）：对角补偿（类型 3/4）与位置虚拟补角点用
struct ProductSizeInfo {
    double dObjectL1 = 0.0;          // 20261006 ZJH 对象长 L1（mm）
    double dObjectW1 = 0.0;          // 20261006 ZJH 对象宽 W1（mm）
    double dTargetL2 = 0.0;          // 20261006 ZJH 目标长 L2（mm）
    double dTargetW2 = 0.0;          // 20261006 ZJH 目标宽 W2（mm）
    double dF1 = 0.0;                // 20261006 ZJH 对角补偿 X 向边距 F1（mm，XYOffsetCalculate 用）
    double dF2 = 0.0;                // 20261006 ZJH 对角补偿 Y 向边距 F2（mm）
    bool bOffsetXYEnable = false;    // 20261006 ZJH m_bOffsetXYEnable：对角补偿是否叠加尺寸差平移
};

// 20261006 ZJH P2-3 品种的位置虚拟设置（BV CProductPositionVirtualInfo，缺省全关、模式 0，ATP:39-45）：
// 系统选项「目标与对象位置虚拟模式」也开着时才生效（02 §2.5.1 Case3、03 §1.7）
struct PositionVirtualInfo {
    bool bObjectEnable = false;   // 20261006 ZJH EnableObjectPositionVirtualMode：对象侧按产品尺寸补角点
    bool bTargetEnable = false;   // 20261006 ZJH EnableTargetPositionVirtualMode：目标侧按产品尺寸补角点
    int nObjectMode = 0;          // 20261006 ZJH ObjectPositionVirtualMode：0=12 拍 34 虚、1=34 拍 12 虚、2=13 拍 24 虚、3=24 拍 13 虚
    int nTargetMode = 0;          // 20261006 ZJH TargetPositionVirtualMode：同上，位置 5..8
};

// 20261005 ZJH 求解参数（BV CAlignerParam 的求解子集，缺省值同 ATP:3305-3330）
struct AlignSolveParam {
    Align2v2Mode e2v2 = Align2v2Mode::MainPosCenter;     // 20261005 ZJH 2v2 方式，缺省 0
    Align3v3Mode e3v3 = Align3v3Mode::MainPosOptimize;   // 20261005 ZJH 3v3 方式，缺省 0
    Align4v4Mode e4v4 = Align4v4Mode::MainPosOptimize;   // 20261005 ZJH 4v4 方式，缺省 0
    Align5v5Mode e5v5 = Align5v5Mode::MainPosOptimize;   // 20261005 ZJH 5v5 方式，缺省 0
    double dWeight = 0.8;                                 // 20261005 ZJH 权重，缺省 0.8
    int nCirclePos = 0;                                   // 20261005 ZJH 圆所在位置，缺省 0
    AlignMoveType eMove = AlignMoveType::XYD;             // 20261005 ZJH 移动类型，缺省 XYD
    bool bAngleVertical = false;                          // 20261005 ZJH m_bAlignAngleVertical，缺省关
    VerticalMode eVertical = VerticalMode::None;          // 20261005 ZJH 垂直模式，缺省 2 不变
    RigidMethod eRigid = RigidMethod::AverageDistance;    // 20261005 ZJH 刚体最小二乘方法，缺省平均距离
    AlignPosSet posSet;                                   // 20261006 ZJH 自选点设置（4v4 方式 12、5v5 方式 5）
    // 20261006 ZJH K-12 修正开关（10 §4.8「取错值类，照 BV，另给修正开关」，缺省关 = 与 BV 一致）：
    //   BV 5v5 补偿用位姿在权重 = 1 时把圆位置 4 写成了 bCH0（BAT:28216-28218），打开后按位置 4 取圆相机
    bool bFix5v5OffsetCirclePos4 = false;
    // 20261006 ZJH P2-1 评审勘误（D-112）：原有的第二个开关 bFix5v5OffsetCustom 已删——BV 5v5 自选点分支虽缺 break 落进
    //   default 返回 FALSE，但位置与角在此之前已写好，补偿的 5 处调用方都不看返回值，BV 实际就是按自选点补偿；
    //   这本来就是缺省行为，不需要开关（旧品种表里的键读到即丢，见 AlignProduct）
};

// 20261005 ZJH 精度参数（AlignPrecision/X,Y,D 缺省 0.01、AlignMaxTime 缺省 1、精度口径缺省产品偏差）
struct AlignPrecision {
    double dX = 0.01;  // 20261005 ZJH X 精度（mm），比较 |v| ≤ ε 含等号
    double dY = 0.01;  // 20261005 ZJH Y 精度（mm）
    double dD = 0.01;  // 20261005 ZJH D 精度（度）
    int nMaxTimes = 1;  // 20261005 ZJH 最大对位次数 M
    PrecisionType eType = PrecisionType::Product;  // 20261005 ZJH 一次对位精度判定口径
};

// 20261005 ZJH 输出四量（S-OUT-01）：P 产品偏差、C 平台偏差显示版、O 运动版、A 绝对目标轴位
struct AlignOutputs {
    Pose poseProduct;          // 20261005 ZJH P：×s → XDPY 翻 Y
    Pose posePlatformDisplay;  // 20261005 ZJH C：×s → 翻 Y → +贴合轴
    Pose posePlatformMotion;   // 20261005 ZJH O：C 再过反向开关 → +贴合轴 → D 直线驱动
    Axis3 axisAbsolute;        // 20261005 ZJH A：a0 + [×s → 直线驱动 → 翻 Y → 反向开关]，不加贴合轴
};

// 20261005 ZJH 运动输出反向开关（AlnOffsetReverseX/Y/D），只作用于 O 与 A
struct OutputReverseFlags {
    bool bReverseX = false;  // 20261005 ZJH X 反向
    bool bReverseY = false;  // 20261005 ZJH Y 反向
    bool bReverseD = false;  // 20261005 ZJH D 反向
};

}  // namespace quartz::align
