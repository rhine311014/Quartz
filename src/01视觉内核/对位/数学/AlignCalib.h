#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：平台标定数学（S-CAL-01、03…11、13）。
//
// 规格：02 §2.3（标定）、10 §3.2（S-CAL）。本文件只做数学与数据变换；FCLB 状态机（S-CAL-02）、拍照搜索、
// 采纳落盘、作废目标缓存、每点 Sleep 都归引擎（P1-4），这里提供它们要调用的纯函数。
// P1 只实现 XYD 平台（相机固定）；其余平台类型一律返回 AlignStatus::NotSupported。
//
// 必须照抄的怪行为（10 §4.8）：
//   K-02 直线驱动标定的 D− 一步用 D0 − δd(+Δθ)，不按 −Δθ 重算；
//   K-08 CalibrateChangeX/Y/D 只翻走位，不翻拟合（拟合用未带符号的原始步长）；
//   K-01 求旋转中心扣 H(0)（运行换算不扣，见 AlignPixelToPlatform）；
//   K-15 求精分母用 |sinθ|（照抄绝对值），本库只收 (0°, 180°) 内、|sinθ| > 1e-9 的求精角
//        （负角与 >180° 会反向、0 与 180° 的整数倍会除零——双精度 sin(π)=1.2e-16 不是 0，必须按阈值判）。
// 已登记的【修】（报告里列出，供差异登记表）：
//   求精角 ≥ 180° 或贴近 180° 的整数倍：BV 照算，B 被写成 1e12 量级的垃圾值；本库在参数校验、走位生成、求精更新三处拒绝；
//   X-04 九点标定要求 ≥12 个像点（BV 只查 ≥11、读第 12 个时越界）；
//   X-05 直线驱动 asin 定义域外 / tan 过 ±90° 时 BV 下发垃圾值，本库返回 NonFinite / OutOfRange；
//   自动拷贝在「分离 + 类型非 1/2」时 BV 用了未初始化的源槽号，本库返回 InvalidArgument；
//   拷贝目标槽号有越界时 BV 先拷一部分再失败，本库先全量校验、要么全拷要么不拷；
//   评价第 9 行 h0/h4 为 NaN 时 BV 判 OK，本库判 NG（只影响显示）。
// ============================================================================
#include "AlignTypes.h"  // CalibInfo、CalibParam、PlatformParam、Axis3、Vec2、AlignStatus
#include <vector>        // std::vector：走位序列、像点序列、槽列表

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 参数（S-CAL-01、S-CAL-13）
// ---------------------------------------------------------------------------

// 20261005 ZJH 标定参数合法性（界面校验口径）：步长 / 求精角只收非负，求精次数 / 搜索延时只收非负整数；
// 另加求精角 < 180°（≥180° 时求精分母 2|sinθr| 为 0 或方向反，BV 不拦，【修】）。
// 返回: Ok 或 InvalidArgument（含 NaN）
AlignStatus validateCalibParam(const CalibParam& param);

// 20261005 ZJH P1 能否处理这份标定参数：畸变校正启用（S-CAL-13、QZ-12）或标定方式不是模板（二维码 / 全局二维码 /
// 手动二维码 / 棋盘格，均归 P6）→ NotSupported。导入 BV 配置时据此报「不支持」，不静默忽略（10 §1.3）
AlignStatus checkCalibParamP1Support(const CalibParam& param);

// ---------------------------------------------------------------------------
// 20261005 ZJH D 轴直线驱动换算（S-CAL-04；B 阶段的绝对目标位 S-OUT-04 共用）
// ---------------------------------------------------------------------------

// 20261005 ZJH 把角增量 δ（度，已乘轴符号）换成直线轴行程增量（mm）。
//   滑动型：θ0 = asin(D0/L)，δd = L·[sin(θ0+δ) − sinθ0]；固定型：θ0 = atan(D0/L)，δd = L·[tan(θ0+δ) − tanθ0]。
//   直接驱动、或臂长 L ≤ DBL_EPSILON 时原样返回 δ（BAT:2004-2021、26662-26678）。
// 参数: dDeltaDeg - 角增量；dD0 - 当前直线轴行程（mm）；plat - 驱动方式与臂长；pdOut - 输出
// 返回: Ok；NonFinite（滑动型 |D0/L|>1，BV 得 NaN）；OutOfRange（固定型 |θ0+δ| ≥ 90°，tan 发散）
AlignStatus lineDriveDelta(double dDeltaDeg, double dD0, const PlatformParam& plat, double* pdOut);

// ---------------------------------------------------------------------------
// 20261005 ZJH 走位生成（S-CAL-03、04、05；BAT:1960-2142）
// ---------------------------------------------------------------------------

// 20261005 ZJH 生成 XYD 九点标定的 12 个目标轴位（发给 PLC 的 MMVA 载荷，C-15）。
// 预处理顺序不可改：[相对模式基准清零] → 乘 s → D 直线驱动换算 → 标定方向取反；
// 序列：基；(+δx,+δy)；(+δx,0)；(+δx,−δy)；(0,−δy)；(−δx,−δy)；(−δx,0)；(−δx,+δy)；(0,+δy)；D0+δd；D0−δd；基。
// 相对模式（opt.bSendRelative）：基准按 0 生成后自后向前差分 P_k ← P_k − P_{k−1}，首项 0。
// 返回: Ok；InvalidArgument（输出空）；NotSupported（非 XYD 平台、相机 ShareX）；NonFinite / OutOfRange（直线驱动越界）
AlignStatus generateCalibMovePositions(const Axis3& axisBase, const CalibParam& param, const PlatformParam& plat,
                                       const CalibMoveOption& opt, std::vector<Axis3>* pvecOut);

// ---------------------------------------------------------------------------
// 20261005 ZJH 九点 H + 旋转中心（S-CAL-06、07、09；BAT:5740-5976、AB:190-237）
// ---------------------------------------------------------------------------

// 20261005 ZJH 旋转中心通式（AB:190-237 vfCalibBenchMarkPlatformPos 的 H 版）：
//   d_s = H(m_s − m_b)，d_r = H(m_r − m_b)，d_0 = H(0)，P_b = (R(θ) − I)⁻¹(d_r − d_s) + d_0 − d_s。
// 参数: vStartImg - 起点像 m_s；vRotatedImg - 旋转后像 m_r；dRotateDeg - 平台转角 θ（度）；h - H；
//       vBenchImg - 基准像 m_b；pvBench - 输出基准 Mark 相对旋转中心的平台坐标
// 返回: Ok；InvalidArgument（输出空）；Singular（θ≈0 使 R−I 不可逆、或 H 投影失败）
AlignStatus calcBenchMarkPlatformPos(const Vec2& vStartImg, const Vec2& vRotatedImg, double dRotateDeg, const Homography& h,
                                     const Vec2& vBenchImg, Vec2* pvBench);

// 20261005 ZJH XYD 九点标定计算：像点 m0..m11 → H、B、m、Q、φ、存档。
//   拟合点对 Δu_k = m_k − m_0（k=0..8）↔ 未带符号的原始步长 (0,0)(+,+)(+,0)(+,−)(0,−)(−,−)(−,0)(−,+)(0,+)；
//   B = ½[P_b(m9, +Δθ) + P_b(m10, −Δθ)]（起点 = 基准 = m0）；φ = 0；m = m0；Q = 基准轴位；12 个像点存档；Valid = true。
// 参数: vecImage - 走位像点（至少 12 个，只用前 12 个）；param - 本位置标定参数（取步长）；axisBase - 基准轴位 Q；
//       eDof - 产品级 H 自由度（非 0..3 按 Auto，同 BV switch default）；pInfo - 输入输出：只覆写上述字段，
//       其余字段（如求精增量）保持调用方传入的值——与 BV「工作副本先深拷贝产品副本、再只覆写当前槽」一致
// 返回: Ok；InvalidArgument；NotEnoughPoints（少于 12 个像点，X-04）；Singular / NonFinite（拟合或求中心失败；失败时不改 *pInfo）
AlignStatus calibrateNinePoint(const std::vector<Vec2>& vecImage, const CalibParam& param, const Axis3& axisBase,
                               HomographyDof eDof, CalibInfo* pInfo);

// ---------------------------------------------------------------------------
// 20261012 ZJH Q9b-T1 读回轴位的九点标定（设计 docs/superpowers/specs/2026-10-12-quartz-q9b-handeye-design.md §1.3、裁定 Q9b-R6 / R9）。
// 机械手重复性 ±10–20 µm，命令步长与实走差得多：拟合改用每步拍照前读回的平台位移，D± 两步用读回的转角并扣掉平移残量。
// 不是 BV 行为（BV 只有命令口径），装配侧按「标定求解」的拟合口径选用
// ---------------------------------------------------------------------------

// 20261012 ZJH 读回的一次九点走位：平台位移都相对第 0 步读回的轴位、已乘轴向 s（直接驱动的 D：转角 = s_D·ΔD）
struct MeasuredNinePoint {
    std::vector<Vec2> vecGrid;   // 20261012 ZJH 九宫格 9 点各自的平台位移（第 0 个是基准自己，(0,0)）
    std::vector<double> vecGridDeg;   // 20261012 ZJH 九宫格 9 点各自的读回转角（度；空 = 全 0）——机械手走平移时 Rz 也会抖 0.00x°
    Vec2 vShiftPlus;             // 20261012 ZJH D+ 那一步的平移残量（XY 本该不动，机械手实走会带一点）
    double dDegPlus = 0.0;       // 20261012 ZJH D+ 那一步的转角（度）
    Vec2 vShiftMinus;            // 20261012 ZJH D− 那一步的平移残量
    double dDegMinus = 0.0;      // 20261012 ZJH D− 那一步的转角（度，应为负）
};

// 20261012 ZJH 扣平移的求中心：同 calcBenchMarkPlatformPos，只是旋转前后的平台位移先扣掉平移残量 t：
//   P_b = (R(θ) − I)⁻¹(d_r − d_s − t) + d_0 − d_s。t = 0 时与原函数逐位相同（原函数就是零平移转调它）
// 返回: Ok；InvalidArgument（输出空）；Singular（θ≈0 使 R−I 不可逆、或 H 投影失败；失败时不改 *pvBench）
AlignStatus calcBenchMarkPlatformPosShifted(const Vec2& vStartImg, const Vec2& vRotatedImg, double dRotateDeg, const Vec2& vShift,
                                            const Homography& h, const Vec2& vBenchImg, Vec2* pvBench);

// 20261012 ZJH 读回九点：Δu_k = m_k − m_0 ↔ d_k（k = 0..8）拟合 H；B = ½[P_b(m9, θ+, t+) + P_b(m10, θ−, t−)]（起点 = 基准 = m0）；
//   九宫格读回转角不全为 0 时，Mark 绕旋转中心多走 (R(θ_k) − I)·B：d_k = walk.vecGrid[k] + (R(θ_k) − I)·B，B 取上一遍的解，
//   先按纯平移拟合一遍、再迭代到 B 收敛（转角随 Y 走时每遍误差乘 θ·B_x / (步长 + θ·B_x)，转角小时缩小几十倍、几遍收住；
//   20261013 ZJH 评审 A-M5：收敛 = B 这一遍只变 1e-7 mm，最多 200 遍，发散或到顶报 Singular 并交回不收敛标记）；
//   m = m0、Q = axisBench（调用方给第 0 步读回的轴位）、φ = 0、12 个像点存档、Valid——出口与 calibrateNinePoint 相同，其余字段保持调用方的值
// 参数: pvecFitDst - 可空；最后一遍拟合用的 9 个平台位移 d_k（调用方算逐点残差用）
// 返回: Ok；InvalidArgument（输出空、九宫格不是 9 个、转角给了却不是 9 个）；NotEnoughPoints（少于 12 个像点）；
//       NonFinite（像点或读回有 NaN / Inf）；Singular / NonFinite（拟合或求中心失败，含转角≈0）——失败时不改 *pInfo、*pvecFitDst
// 20261013 ZJH Q9b 评审 A-M5：补转角迭代到 B 这一遍只变 1e-7 mm（绝对）为止、最多 200 遍；到顶报 Singular，第 2 遍起拟合失败（补量发散，
// 射影 H 先在这里失败）透传原因——这两种 *pbNotConverged 都置真（调用方据此说「九宫格读回转角相对步长太大」，不说「像点重合」）
// 20261014 ZJH Q10b-T2 pvStartImgD - 可空；D± 两步的起点像点（空 = 基准像 m0）。随 XY 的相机 D± 看随平台走的 Mark，起点是它在基准位的像
//（B 仍按基准像 m0 求：P_b 公式里起点与基准像可以不同）
AlignStatus calibrateNinePointMeasured(const std::vector<Vec2>& vecImage, const MeasuredNinePoint& walk, const Axis3& axisBench,
                                       HomographyDof eDof, CalibInfo* pInfo, std::vector<Vec2>* pvecFitDst = nullptr, bool* pbNotConverged = nullptr,
                                       const Vec2* pvStartImgD = nullptr);

// 20261014 ZJH Q10b-T2（设计 docs/superpowers/specs/2026-10-14-quartz-q10b-follow-mount-design.md §2、裁定 Q10b-R3）：随动相机的等效走位——
// 把读回的平台运动换算成「固定相机看随平台走的 Mark」的等效运动，再交给 calibrateNinePointMeasured（出口与固定相机相同）：
//   眼在手上（ShareXYD，九宫格与 D± 都看世界里固定的 Mark）：θ′ = −θ、δ′ = −R(−θ)·δ；
//   随 XY（ShareXY）：九宫格看世界里固定的 Mark θ′ = 0、δ′ = −δ；D± 看随平台走的 Mark θ′ = θ、δ′ = 0。
// 推导：V = B + H(u − m)，固定相机看随平台走的 Mark：V_k = δ_k + R(θ_k)·V_0；眼在手上看世界里固定的：R(θ_k)·V_k = V_0 − δ_k。其余安装方式原样交回
MeasuredNinePoint followEquivalentWalk(const MeasuredNinePoint& raw, CamPlatformType eCam);

// ---------------------------------------------------------------------------
// 20261005 ZJH 旋转中心求精（S-CAL-08；BAT:16725-17133、AB:239-283）
// ---------------------------------------------------------------------------

// 20261005 ZJH 求精是否执行（XVA:8660-8740、7667）：只在 nMarkType=1；单位置标定时平台为 XYD/X1X2Y/XY1Y2/X1X2Y1Y2，
// 同时标定（bAllPositionsAtOnce）时为 XYD/X1X2Y/XY1Y2。次数由 CalibParam::nRefineTimes 决定（引擎循环）
bool isRefineApplicable(int nMarkType, PlatformType eType, bool bAllPositionsAtOnce);

// 20261005 ZJH 生成求精的 3 个轴位：[0] = 基 + (s⊙c(+θr), s_D·θr)、[1] = 基 + (s⊙c(−θr), −s_D·θr)、[2] = 基；
// XY 跟随 c(θ) = (I − R(θ))·B_F；D 直线驱动（用实际 D0，相对模式也不清零）与标定方向取反同走位生成。
// 相对模式：自后向前 [2] −= [1]、[1] −= [0]，再 [0] −= 基。
// 返回: Ok；InvalidArgument（输出空、求精角不在 (0°,180°) 或 |sinθr| ≤ 1e-9、非有限）；NotSupported（非 XYD）；
//       NonFinite / OutOfRange（直线驱动越界）
AlignStatus generateRefineMovePositions(const Axis3& axisBase, const Vec2& vBenchEstimate, double dRefineDeg,
                                        const PlatformParam& plat, const CalibMoveOption& opt, std::vector<Axis3>* pvecOut);

// 20261005 ZJH 求精测量换算（BAT:17064-17133）：P = B_F + H(u − m)，不扣轴位（B_F、H、m 都取工作副本 info）
// 返回: Ok；InvalidArgument（输出空）；Singular（H 投影失败）
AlignStatus refineMeasurePlatformPos(const CalibInfo& info, const Vec2& vImg, Vec2* pvPlat);

// 20261005 ZJH 求精更新（AB:256-283）：d = Q− − Q+，g = (−d_y, d_x)/(2|sinθ|)，B_new = B_F + g。
// 返回: Ok；InvalidArgument（输出空、求精角不在 (0°,180°) 或 |sinθ| ≤ 1e-9、非有限——180° 时 sin 只有 1.2e-16，
//       不按阈值判会得到 1e12 量级的 B）
AlignStatus refineBenchMark(const Vec2& vPlatPositive, const Vec2& vPlatNegative, double dRefineDeg, const Vec2& vOldBench,
                            Vec2* pvNewBench);

// 20261005 ZJH 执行一次求精（BAT:16963-17047）：用 info 自己的 B_F、H、m 换算前两张像点 → 更新 B、RefineOffset = g、Valid。
// 参数: vecImage - 3 个求精像点（+θ、−θ、基准；至少 3 个）；dRefineDeg - 求精角；pInfo - 输入输出
// 返回: Ok；InvalidArgument；NotEnoughPoints；Singular（投影失败；失败时不改 *pInfo）
AlignStatus executeRefine(const std::vector<Vec2>& vecImage, double dRefineDeg, CalibInfo* pInfo);

// ---------------------------------------------------------------------------
// 20261005 ZJH 标定后处理（S-CAL-10；XVA:13762-13918、BVA:37512-37563）。采纳落盘、作废目标缓存由引擎做
// ---------------------------------------------------------------------------

// 20261005 ZJH 对象基准位的上下文（系统选项 m_bEnableObjectCalibBench / m_nObjectCalibBenchIndex 与工位形态）
struct ObjectBenchContext {
    bool bEnable = false;                 // 20261005 ZJH 是否启用对象基准位
    int nBenchIndex = 0;                  // 20261005 ZJH 基准位置号（0 基，扩展块内）
    int nPosNum = 0;                      // 20261005 ZJH 位置数 N
    bool bSeparate = false;               // 20261005 ZJH 目标 / 对象相机分离
    PlatformType eType = PlatformType::XYD;  // 20261005 ZJH 平台类型（XYPD 分支不同）
    TargetAutoCalibAlignMode eTarAutoCalib = TargetAutoCalibAlignMode::Default;  // 20261005 ZJH 目标自标定模式
};

// 20261005 ZJH 刚标定完的槽 nCalibSlot 对应的基准槽（绝对槽号）；返回 −1 表示不处理
// （未启用、分离时落在不处理的半边、或本槽就是基准槽、或 N ≤ 0 / 槽号为负）
int objectCalibBenchSlot(const ObjectBenchContext& ctx, int nCalibSlot);

// 20261005 ZJH 对象基准位更新：B_cur ← B_bench + s⊙(Q_cur − Q_bench)（只 XY），Q_cur ← Q_bench。
// 返回: Ok；InvalidArgument（输出空）；CalibInvalid（基准槽无效——BV 此时什么都不改，本函数同样不改 *pCur）
AlignStatus applyObjectCalibBench(const CalibInfo& bench, const AxisSign& sign, CalibInfo* pCur);

// 20261005 ZJH 单相机自动拷贝（m_bAutoCopyCalibData 且只有 1 台相机，由调用方判断）：本槽所在扩展块里除本槽外的全部槽
std::vector<int> singleCameraCopySlots(int nCalibSlot, int nPosNum);

// 20261005 ZJH 自动拷贝（BVA:37512-37563）的源槽与目标槽：
//   不分离：源 = 扩展块首槽，目标 = 块内其余槽（nType 不起作用）；
//   分离：类型 1 = 前半首槽 → 前半其余；类型 2 = 后半首槽 → 后半其余；其它类型 → InvalidArgument（BV 未初始化）
AlignStatus autoCopySlots(int nType, bool bSeparate, int nPosNum, int nExIndex, int* pnSrc, std::vector<int>* pvecDst);

// 20261005 ZJH 整份拷贝标定结果 src → 各 dst（BV SetSameCalibrateInfo）。先校验全部槽号，越界则一个都不拷
AlignStatus copyCalibInfo(int nSrc, const std::vector<int>& vecDst, std::vector<CalibInfo>* pvecInfo);

// ---------------------------------------------------------------------------
// 20261005 ZJH 标定评价与诊断（S-CAL-11；DCE:262-1376、DCR:170-367）。只提示，不拦截 PLC 回复
// ---------------------------------------------------------------------------

inline constexpr double kEvalPixelLimit = 20.0;      // 20261005 ZJH 评价表像素限值 L（px）
inline constexpr double kEvalAngleLimitDeg = 2.0;    // 20261005 ZJH 评价 D 走位弦夹角容差（度）
inline constexpr double kEvalRatioLimit = 0.05;      // 20261005 ZJH 评价 XY 步长比容差
inline constexpr double kEvalScaleLow = 0.95;        // 20261005 ZJH 评价 h0/h4 下限
inline constexpr double kEvalScaleHigh = 1.05;       // 20261005 ZJH 评价 h0/h4 上限
inline constexpr double kEvalRefineFactor = 5.0;     // 20261005 ZJH 评价旋转中心误差 ≤ 5·|h|
inline constexpr double kDiagRangeRatio = 0.25;      // 20261005 ZJH 诊断：走位范围占视野下限 25%
inline constexpr double kDiagStartEndPx = 4.0;       // 20261005 ZJH 诊断：首尾点距离上限（px）
inline constexpr double kDiagStepSpreadPx = 3.0;     // 20261005 ZJH 诊断：九宫格步长极差上限（px）
inline constexpr double kDiagRotateDirDeg = 1.0;     // 20261005 ZJH 诊断：旋转方向判据（度）
inline constexpr double kDiagRotateAngleDeg = 0.2;   // 20261005 ZJH 诊断：旋转角与参数差上限（度）

// 20261005 ZJH XYD 类平台评价表（DCE 的行号写在字段注释里；第 10–12 行只显示 B / m / Q，不在此）
struct CalibEvaluation {
    double dGridCross = 0.0;       // 20261005 ZJH 行 0：z = (P1−P0)×(P2−P1)
    bool bGridOk = false;          // 20261005 ZJH 行 0：z<0（屏幕逆时针）为 OK
    double dRotateCross = 0.0;     // 20261005 ZJH 行 1：z = (P10−P11)×(P11−P9)
    bool bRotateOk = false;        // 20261005 ZJH 行 1：z>0（先顺后逆）为 OK
    double dXStepMax = 0.0;        // 20261005 ZJH 行 2：X 步长集合最大值
    double dXStepMin = 0.0;        // 20261005 ZJH 行 2：X 步长集合最小值
    bool bXStepOk = false;         // 20261005 ZJH 行 2：极差 ≤ L
    double dYStepMax = 0.0;        // 20261005 ZJH 行 3：Y 步长集合最大值
    double dYStepMin = 0.0;        // 20261005 ZJH 行 3：Y 步长集合最小值
    bool bYStepOk = false;         // 20261005 ZJH 行 3：极差 ≤ L
    double dDiagMax = 0.0;         // 20261005 ZJH 行 4：P0 到四角距离最大值
    double dDiagMin = 0.0;         // 20261005 ZJH 行 4：最小值
    bool bDiagOk = false;          // 20261005 ZJH 行 4：极差 ≤ L
    double dDMoveRange = 0.0;      // 20261005 ZJH 行 5：|P10P11|、|P9P11| 的极差
    bool bDChordChecked = false;   // 20261005 ZJH 行 5：是否算了弦夹角（极差超限或 P9/P10 与 P11 重合时不算）
    double dDChordDeg = 0.0;       // 20261005 ZJH 行 5：弦夹角 ∠(P11→P10, P9→P11)（度）
    bool bDMoveOk = false;         // 20261005 ZJH 行 5：极差 ≤ L 且 ||θ| − Δθ| ≤ 2°
    double dStartEndDx = 0.0;      // 20261005 ZJH 行 6：|x11 − x0|
    double dStartEndDy = 0.0;      // 20261005 ZJH 行 6：|y11 − y0|
    bool bStartEndOk = false;      // 20261005 ZJH 行 6：两者都 < L
    bool bRatioValid = false;      // 20261005 ZJH 行 7：|P1P2| ≠ 0 且 Δy ≠ 0 才能算比
    double dImageRatio = 0.0;      // 20261005 ZJH 行 7：|P0P2| / |P1P2|
    double dStepRatio = 0.0;       // 20261005 ZJH 行 7：Δx / Δy
    bool bRatioOk = false;         // 20261005 ZJH 行 7：差 ≤ 0.05（不可算时 NG）
    double dRangeX = 0.0;          // 20261005 ZJH 行 8：12 点 X 极差（只显示）
    double dRangeY = 0.0;          // 20261005 ZJH 行 8：12 点 Y 极差（只显示）
    double dH0OverH4 = 0.0;        // 20261005 ZJH 行 9：h0/h4
    bool bScaleOk = false;         // 20261005 ZJH 行 9：∈[0.95, 1.05]
    Vec2 vRefineOffset;            // 20261005 ZJH 行 13：旋转中心求精增量
    bool bRefineOk = false;        // 20261005 ZJH 行 13：|x| ≤ 5|h0| 且 |y| ≤ 5|h4|
    double dResolution = 0.0;      // 20261005 ZJH 行 14：像素分辨率 ½(√(h0²+h1²) + √(h3²+h4²))（mm/px）
    double dAxisAngleRad = 0.0;    // 20261005 ZJH 行 15：½[atan2(h0,h1) + atan2(h4,−h3)]（弧度，理想 π/2）
    bool bHasFov = false;          // 20261005 ZJH 行 16：给了图像尺寸才算视野
    double dFovX = 0.0;            // 20261005 ZJH 行 16：图宽 × 分辨率（mm）
    double dFovY = 0.0;            // 20261005 ZJH 行 16：图高 × 分辨率（mm）
};

// 20261005 ZJH 评价表是否全部 OK（只看带判定的行：0–7、9、13）
bool calibEvaluationAllOk(const CalibEvaluation& eval);

// 20261005 ZJH 计算 XYD 类平台评价表。
// 参数: info - 标定结果（取 12 个存档像点、H、求精增量）；poseStep - 该位置标定步长（取 Δx、Δy、Δθ 原值）；
//       pImageSize - 可空，图像宽高（px），给了才算第 16 行视野；pOut - 输出
AlignStatus evaluateCalibXyd(const CalibInfo& info, const Pose& poseStep, const Vec2* pImageSize, CalibEvaluation* pOut);

// 20261005 ZJH 结果图对话框的诊断（DCR:170-367），五条检查对应 02 §2.3.13(b) 的 ①–⑤
struct CalibDiagnosis {
    bool bHasStartDirection = false;   // 20261005 ZJH ①：P1≠P0 才有方向（否则记一项「没有标定信息」）
    double dStartDirectionDeg = 0.0;   // 20261005 ZJH ①：θ0 = ∠(P0→P1)，值域 (−180, 180]
    bool bStartDirectionErr = false;   // 20261005 ZJH ①：θ0 不在 (0°, 90°) 或无方向
    bool bRangeChecked = false;        // 20261005 ZJH ②：给了训练图尺寸才查
    double dRangeRatioX = 0.0;         // 20261005 ZJH ②：前 9 点 X 极差 / 图宽
    double dRangeRatioY = 0.0;         // 20261005 ZJH ②：前 9 点 Y 极差 / 图高
    bool bRangeTooSmall = false;       // 20261005 ZJH ②：任一 < 25%
    bool bStartEndChecked = false;     // 20261005 ZJH ③：非「拾取 + 相机共享 XY」才查
    double dStartEndDist = 0.0;        // 20261005 ZJH ③：|P0P11|（px）
    bool bStartEndErr = false;         // 20261005 ZJH ③：> 4 px
    double dXStepSpread = 0.0;         // 20261005 ZJH ④：X 组 {|x1−x8|,|Δx4|,|Δx5|,|Δx8|} 极差
    double dYStepSpread = 0.0;         // 20261005 ZJH ④：Y 组 {|Δy2|,|Δy3|,|Δy6|,|Δy7|} 极差
    bool bStepErr = false;             // 20261005 ZJH ④：任一 > 3 px
    bool bRotateChecked = false;       // 20261005 ZJH ⑤：P9、P10、P11 外接圆存在才查
    Vec2 vRotateCenter;                // 20261005 ZJH ⑤：外接圆心 c（克莱姆法则，DCR:10-30）
    double dAngle1Deg = 0.0;           // 20261005 ZJH ⑤：a1 = SN(∠(P11−c → P9−c))
    double dAngle2Deg = 0.0;           // 20261005 ZJH ⑤：a2 = SN(∠(P11−c → P10−c))
    bool bRotateDirectionErr = false;  // 20261005 ZJH ⑤：a1 < −1° 或 a2 > 1°
    bool bRotateAngleErr = false;      // 20261005 ZJH ⑤：方向无误但 ||a_k| − |Δθ|| > 0.2°
    int nKeyProblems = 0;              // 20261005 ZJH 异常项计数（界面「共发现 N 项异常」）
};

// 20261005 ZJH 计算诊断。
// 参数: info - 标定结果（取 12 个存档像点）；dStepDeg - 标定角步长（取绝对值）；pTrainImageSize - 可空，训练图宽高；
//       bPickShareXY - 是否「拾取 + 相机共享 XY」（是则跳过首尾检查）；pOut - 输出
AlignStatus diagnoseCalibXyd(const CalibInfo& info, double dStepDeg, const Vec2* pTrainImageSize, bool bPickShareXY,
                             CalibDiagnosis* pOut);

}  // namespace quartz::align
