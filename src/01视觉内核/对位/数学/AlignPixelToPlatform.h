#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：像素 → 平台坐标、逆变换、目标轴修正、轴符号换算、错误码
//（S-NUM-05、S-NUM-07、S-PIX-01…07、S-PIX-10）。
//
// 主公式（02 §2.4.1，BAT:38120-38577）：
//     P = B − Z(s ⊙ (a − Q)) + H(u − m) [+ c + e]，   θ_P = θ_img + φ（不规范化，S-NUM-07）
//   · 平台坐标原点是**当前**旋转中心：平台从 Q 平移到 a，同一像素对应的点相对新中心反向移动，所以是「减」；
//   · D 轴读数不参与（D 绕中心转，不移动中心）；
//   · 运行换算不扣 H(0)（K-01，与求旋转中心相反）；
//   · 相机运动项 c + e 只在相机装在轴上时出现，P1 只做相机固定（SepFix），其余返回 NotSupported。
//   · 20261014 ZJH Q10b-T1 随动相机（相机跟着旋转中心走，不要 c + e）：随 XY（ShareXY）P = B + H(u − m)；
//     眼在手上（ShareXYD）P = R(θc)·(B + H(u − m))、θ_P 再加 θc，θc = s_D·(a_d − Q_d)（直接驱动的 D）。
// P1 的积分路径只接 XYD 平台；清零规则 Z（S-PIX-02）是纯查表，全部平台类型都给出。
// ============================================================================
#include "AlignTypes.h"  // CalibInfo、CalibParam、CoordPos、PlatformParam、AlignStatus、AlignError
#include <string>        // std::string：错误码前缀
#include <vector>        // std::vector：标定槽、对象轴位

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261005 ZJH 轴 ↔ 平台增量（S-NUM-05）
// ---------------------------------------------------------------------------

// 20261005 ZJH 轴读数差 → 平台位移（只 XY）：s ⊙ Δ（BAT:38211-38215）
Vec2 axisDeltaToPlatformXY(const Vec2& vAxisDelta, const AxisSign& sign);

// 20261005 ZJH 平台量 → 轴指令增量：× s，XDPY / XDPY1 平台再把 Y 取反一次（BAT:26680-26683、31934-31937）。
// 例：平台偏差 (1,2,3)、s=(+1,−1,−1) → XYD 得 (1,−2,−3)；XDPY 得 (1,2,−3)
Axis3 platformDeltaToAxis(const Pose& poseDelta, const AxisSign& sign, PlatformType eType);

// ---------------------------------------------------------------------------
// 20261005 ZJH 清零规则 Z（S-PIX-02；BAT:38218-38247）
// ---------------------------------------------------------------------------

// 20261005 ZJH 轴平移 ΔA 按平台类型与标定方式清零：
//   XDPY / XDPY1 → (ΔAx, 0)；XYPD / XY / X / Y → (0, 0)；
//   其它（XYD、UVW 等）且标定方式为手动二维码 / 棋盘格 → (0, 0)；其它 → 原样
Vec2 applyZeroRule(const Vec2& vAxisShift, PlatformType eType, CalibMarkPatternMode eMode);

// ---------------------------------------------------------------------------
// 20261005 ZJH 像素 → 平台（S-PIX-01、03、S-NUM-07）
// ---------------------------------------------------------------------------

// 20261005 ZJH 单槽换算（不做槽号 / 有效性 / 畸变校验，那些在 imageToPlatformSlot）。
// 主点与 4 个辅助点逐个换算，辅助点用主点角度入算（BAT:37632-37638），任一点失败整体失败、不写 *pOut。
// 参数: calib - 该槽标定；plat - 平台参数；eMode - 该位置标定方式（决定清零与 H 选择）；img - 图像坐标（主点 + 辅助点）；
//       axisCur - 当前平台轴位 a；pOut - 输出平台坐标；pBenchOverride - 可空，替换 Q（eAlignOnObject 用对象槽 Q）
// 返回: Ok；InvalidArgument；NotSupported（非 XYD / 相机不是 SepFix / 全局二维码标定）；Singular（H 投影失败）
AlignStatus imageToPlatform(const CalibInfo& calib, const PlatformParam& plat, CalibMarkPatternMode eMode, const CoordPos& img,
                            const Axis3& axisCur, CoordPos* pOut, const Axis3* pBenchOverride = nullptr);

// 20261005 ZJH 槽布局（S-PIX-04：c = i + N·e；分离时对象槽 [0,N/2)、目标槽 [N/2,N)）
struct SlotLayout {
    int nMarkNum = 0;                    // 20261005 ZJH 位置数 N
    bool bExtensionEnabled = false;      // 20261005 ZJH 多标定扩展是否开启
    int nExtensionMax = 0;               // 20261005 ZJH 扩展最大号（槽上限 N·(Max+1)）
    bool bSeparate = false;              // 20261005 ZJH 目标 / 对象相机分离
    bool bSeparatePixelMap = false;      // 20261005 ZJH 分离时关联用「像素映射」（m_bTarObjCamSepNoAxisCalib，P6 分支）
    TargetAutoCalibAlignMode eTarAutoCalib = TargetAutoCalibAlignMode::Default;  // 20261005 ZJH 目标自标定模式
    bool bReadTargetPlatformPos = false;  // 20261005 ZJH 目标平台坐标由 PLC 读回（此时不要求 Valid，BAT:38152）
};

// 20261005 ZJH 槽下标 c = i + N·e
int calibSlotIndex(int nPosIndex, int nMarkNum, int nExIndex);

// 20261005 ZJH 是否目标槽：分离且 c mod N ≥ N/2
bool isTargetSlot(int nSlot, int nMarkNum, bool bSeparate);

// 20261005 ZJH 按槽号换算（S-PIX-03 的全部校验 + S-PIX-04 的槽规则）：
//   槽号越界（扩展关 < N、开 < N·(Max+1)）或超出 vecCalib → InvalidArgument；
//   vecParam[c mod N] 不存在 → InvalidArgument；该位置启用畸变 → NotSupported（S-CAL-13）；
//   分离 + 像素映射的映射分支 → NotSupported（P6）；不读目标平台坐标时槽无效 → CalibInvalid；
//   分离 ∧ 读轴关联 ∧ 非 XYPD ∧ 目标槽 ∧ eAlignOnObject → Q 改用对象槽 c − N/2 的（BAT:38188-38192）。
AlignStatus imageToPlatformSlot(const std::vector<CalibInfo>& vecCalib, const std::vector<CalibParam>& vecParam,
                                const PlatformParam& plat, const SlotLayout& layout, int nSlot, const CoordPos& img,
                                const Axis3& axisCur, CoordPos* pOut);

// 20261005 ZJH 对位用的对象平台坐标（GetObjectMarkPlatformPosForAlign 的 P1 部分，BAT:21387-21535；02 §2.5.2、S-PIX-07）：
//   逐位置 i ∈ [0, N)（BV 循环上界是 m_iMarkNum，分离时目标那一半也跑）：槽 c = i + N·e，按 imageToPlatformSlot 换算；
//   成功写 (*pvecInOutPlat)[i]，失败时该位置保持调用方传入的旧值（BV 的换算失败不写输出，成员 m_ObjectMarkPlatformPos
//   里留着上一次的值）；**无论成败 (*pvecOk)[i] 一律置 true**（K-11，BAT:21478，必须照抄——对位错误码 −5 因此永不出现）。
//   pvecStatus 可空，输出逐位置的换算结果，供引擎记日志 / 告警（BV 只记「图像坐标转平台坐标完成：NG」）。
//   P1 只做 XYD + 相机固定：XY / XYPD 的 Mark0 归一、相机轴位换算、固定虚拟坐标都属 P6，平台或相机安装不符整体返回
//   NotSupported（不静默按旧值继续）。
// 参数: vecCalib / vecParam / plat / layout - 同 imageToPlatformSlot；nExIndex - 多标定扩展号 e；
//       vecImg - 对象搜索结果（至少 N 个）；vecAxis - 对象拍照轴位（至少 N 个）；
//       pvecInOutPlat - 输入输出：对象平台坐标（至少 N 个，失败的位置保持原值）；pvecOk - 输出：N 个 OK 标志；
//       pvecStatus - 可空，输出 N 个换算状态
// 返回: Ok；InvalidArgument（输出空、N ≤ 0、输入个数不足 N）；NotSupported（非 XYD 或相机不是 SepFix）
AlignStatus objectPlatformPosForAlign(const std::vector<CalibInfo>& vecCalib, const std::vector<CalibParam>& vecParam,
                                      const PlatformParam& plat, const SlotLayout& layout, int nExIndex,
                                      const std::vector<CoordPos>& vecImg, const std::vector<Axis3>& vecAxis,
                                      std::vector<CoordPos>* pvecInOutPlat, std::vector<bool>* pvecOk,
                                      std::vector<AlignStatus>* pvecStatus = nullptr);

// ---------------------------------------------------------------------------
// 20261005 ZJH 平台 → 像素（S-PIX-05；BAT:19511-20050）
// ---------------------------------------------------------------------------

// 20261005 ZJH 逆变换：B' = B − Z(s⊙(a − Q))，d = P − B'，u = m + H⁻¹(d)。不处理角度、不处理畸变。
// 与主公式严格互逆（同轴位下 Img(Plat(u)) = u）。BV 原函数只用于显示目标十字，且有两处与正向不对称
//（清零表漏了手动二维码 / 棋盘格、分离时目标槽误用 2×2 矩阵 A），本库按互逆实现——【修】，只影响显示
AlignStatus platformToImage(const CalibInfo& calib, const PlatformParam& plat, CalibMarkPatternMode eMode, const Vec2& vPlat,
                            const Axis3& axisCur, Vec2* pImg, const Axis3* pBenchOverride = nullptr);

// ---------------------------------------------------------------------------
// 20261005 ZJH 目标轴修正（S-PIX-06；02 §2.5.3，BAT:33590-33670 Case1、34497-34590 Case2）
// ---------------------------------------------------------------------------

// 20261005 ZJH 对位分派情形（02 §2.5.1）：P1 只有 Case1（不分离）与 Case2（分离）。点胶 Case7、FVAL 不在本期
enum class AlignCase : int {
    NotSeparate = 1,  // 20261005 ZJH Case1：目标 / 对象相机不分离
    Separate = 2,     // 20261005 ZJH Case2：分离
    SeparateVirtual = 3,  // 20261006 ZJH P2-3 Case3：分离 + 位置虚拟（对象或目标任一侧按产品尺寸补角点，BAT:35036-36553）
};

// 20261005 ZJH 目标轴修正的规则输入
struct TargetAxisRule {
    AlignCase eCase = AlignCase::NotSeparate;             // 20261005 ZJH 分派情形
    PlatformType eType = PlatformType::XYD;               // 20261005 ZJH 平台类型
    TargetMoveType eTargetMove = TargetMoveType::NoMove;  // 20261005 ZJH 目标是否随平台移动
    bool bManualCalibMode = false;        // 20261005 ZJH 该目标位置的标定方式是手动二维码 / 棋盘格
    bool bFixedVirtualPixelMap = false;   // 20261005 ZJH Case2：固定虚拟坐标 ∧ 像素映射
    bool bXySingleCamMultiMarkNoWeld = false;  // 20261005 ZJH Case1 的 XY 平台：单相机 ∧ N≠1 ∧ 未开焊接（反号规则）
    bool bEnableTargetFixOffset = false;  // 20261005 ZJH Case2：目标固定补偿开启（求取归 P2，这里只扣标定轴差）
    Axis3 axisObjCalib0;                  // 20261005 ZJH 固定补偿开启时：对象槽 0 的标定轴位 Q_obj,0
    Axis3 axisTarCalibHalf;               // 20261005 ZJH 固定补偿开启时：目标槽 N/2 的标定轴位 Q_tar,N/2
    // 20261006 ZJH P2-3 Case3：对象侧位置虚拟模式（−1 = 对象不虚拟）。虚拟时 A_obj 取模式对应的轴位（0→[0]、1→[2]、2→[0]、3→[1]），
    // 否则取 [i mod (N/2)]（不看目标是否随平台，BAT:36021-36066）。目标侧虚拟时 A_tar 由调用方换成模式对应的目标轴位传进来
    int nObjectVirtualMode = -1;
};

// 20261005 ZJH 目标 i 对应的对象轴位下标：
//   Case1：随平台 → i；否则对象最后一个 [K−1]；Case2：随平台 → i mod (N/2)；否则 [K/2 − 1]。越界返回 −1
//   20261006 ZJH P2-3 Case3：i mod (N/2)（对象虚拟时的模式下标由 targetAxisCorrection 按 rule 另取）
int objectAxisIndexForTarget(AlignCase eCase, TargetMoveType eMove, int nTargetIndex, int nMarkNum, int nObjAxisCount);

// 20261005 ZJH 计算目标 i 的轴修正量 Δ（之后 T' = T − Δ）：
//   Δ = s⊙(A_obj − A_tar,i)（只 XY）；XDPY/XDPY1 → Δy = 0；XYPD/X/Y → 0；
//   XY：Case1 且单相机多 Mark 未焊接 → −s⊙(A_obj,last − A_tar,i)（反号），否则 0；Case2 → 0；
//   其它平台：Case1 手动标定 → 0；Case2 手动标定或（固定虚拟坐标 ∧ 像素映射）→ 0；
//   Case2 且目标固定补偿开启 → Δ −= s⊙(Q_obj,0 − Q_tar,N/2)。
//   20261006 ZJH P2-3 Case3（BAT:36021-36114）：A_obj 见 rule.nObjectVirtualMode，A_tar 由调用方给（目标虚拟时是模式对应的那个目标轴位）；
//   平台规则、手动标定 / 像素映射清零与目标固定补偿同 Case2。
// 返回: Ok；InvalidArgument（输出空、对象轴位为空或下标越界——BV 会越界访问，【修】）
AlignStatus targetAxisCorrection(const std::vector<Axis3>& vecObjAxis, const Axis3& axisTar, int nTargetIndex, int nMarkNum,
                                 const AxisSign& sign, const TargetAxisRule& rule, Vec2* pvDelta);

// 20261005 ZJH 应用修正：主点与 4 个辅助点一起平移 −Δ（BV CCoordPos::Offset(−Δx, −Δy)，角度不动）
CoordPos applyTargetAxisCorrection(const CoordPos& posTarget, const Vec2& vDelta);

// ---------------------------------------------------------------------------
// 20261005 ZJH 对位错误码（S-PIX-10）
// ---------------------------------------------------------------------------

// 20261005 ZJH −1…−10 → 7100…7109；None 与其它值 → 0
int alignErrorUiCode(AlignError eErr);

// 20261005 ZJH 文本前缀 "Err:%d "（BAT:41723-41891），描述由调用方翻译后拼在后面
std::string alignErrorPrefix(AlignError eErr);

// 20261005 ZJH 整数 → 枚举：0 与 −1…−10 合法，其余返回 false 且不写
bool alignErrorFromInt(int nCode, AlignError* pErr);

}  // namespace quartz::align
