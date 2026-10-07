#pragma once
// ============================================================================
// 20261006 ZJH BetterVision 对位复刻 P2-3：虚拟对象 Mark 与位置虚拟的纯几何部分（S-PIX-09 余下部分）。
//
// 规格：02 §2.5.5（按产品尺寸补虚拟角点）、§2.5.6（虚拟对象 Mark）、§2.3.12（标定后的虚拟位置拷贝）；03 §1.7（虚拟位置模式的实拍子集）、
//       §2.4 后处理第 8 步；10 章 S-PIX-09、S-OUT-02。
// BV 对应：CalculateObjectToVirtualMarkOffset（BAT:24074-24457）、ConvertObjectPltfmPtToVirtualPltfmPt（BAT:24480-24632）、
//          CalculateObjectToVirtualMarkOffset_NoVirtualSearch（FV:961-1031）、ExecuteAlign_Case3 的位置集与轴位选取（BAT:35036-36553）、
//          ExecuteCalibrate_CopyInfo_VirtualMode（vsXYDVisionAlign.cpp:13920-14047）。
//
// 虚拟对象 Mark 的两个照抄怪行为（02 §2.5.6 原文写明，PLC 可见；规格本身就是这样，不登记为差异——20261007 ZJH 评审 m4 改引出处）：
//   ① 求偏移带 sgn(cos θ)（源码用「投影长度 + 投影点 x / y 分量的符号」实现），回放不带——Mark 连线朝左（cos θ < 0）时
//      回放出来的是虚拟点关于实点的镜像 2M − V；
//   ② N = 5 时回放的 x 轴取 CH3→CH2，与求偏移的 CH2→CH3 反向。
// 回放出来的虚拟点只有 X、Y：角度 0、辅助点全 0（BV 新建 CCoordPos 只写 X / Y）。
// 本库不写中文报错串：失败一律返回 AlignStatus。
// ============================================================================
#include "AlignSolve.h"   // AlignLayout：位置数与分离
#include "AlignTypes.h"   // Vec2、Axis3、CoordPos、AlignStatus
#include <array>          // std::array：一侧实拍的两个位置
#include <vector>         // std::vector：点表、偏移表

namespace quartz::align {

// ---------------------------------------------------------------------------
// 20261006 ZJH 常量（k 前缀）
// ---------------------------------------------------------------------------
inline constexpr double kVirtualObjectAxisTol = 1.0e-6;   // 20261006 ZJH 求偏移时 D 轴读数一致的容差（BAT:24117 等「> 0.000001」即不一致）
inline constexpr int kPositionVirtualMarkNum = 8;         // 20261006 ZJH 位置虚拟只有分离 8 位置（4VS4 八相机，02 §2.5.1 Case3）

// ---------------------------------------------------------------------------
// 20261006 ZJH 虚拟对象 Mark（02 §2.5.6）
// ---------------------------------------------------------------------------

// 20261006 ZJH Mark 坐标系的 x 轴角（度，∠(p→q) = atan2 ∈ (−180°, 180°]）。点下标 = 位置号（分离时对象就是前半，下标同样从 0 起）：
//   分离：只支持 N = 4，CH0→CH1；不分离：N = 2 CH0→CH1、N = 3 / 4 CH1→CH2、N = 5 CH2→CH3（回放 CH3→CH2）、
//   N = 6 CH4 在直线 CH2CH3 上的垂足 → CH4；其余 N 返回 NotSupported（BV return FALSE）。
// 参数: vecObj - 对象平台坐标（至少要用到的那几个）；layout - 位置数与分离；bReplay - 回放口径（只影响 N = 5）；pdDeg - 输出角
// 返回: Ok；InvalidArgument（输出空、点数不够）；NotSupported（N / 分离组合不支持）；Singular（N = 6 时 CH2 与 CH3 重合，垂足不定）
AlignStatus virtualObjectAxisDeg(const std::vector<Vec2>& vecObj, const AlignLayout& layout, bool bReplay, double* pdDeg);

// 20261006 ZJH 求偏移前的 D 轴一致性（BAT:24117-24135 分离、24315-24329 不分离）：对象轴位 [0, K') 的 D 都与 [0] 相差 ≤ 1e−6，
// 虚拟对象轴位 [0, min(K', V')) 的 D 也都与对象 [0] 相差 ≤ 1e−6。分离时 K' = 对象轴位数 / 2、V' = 虚拟轴位数 / 2（照抄 size()/2），
// 不分离时 K'、V' 为各自个数。对象轴位为空返回假（BV .at(0) 越界，【修】）
bool virtualObjectAxesConsistent(const std::vector<Axis3>& vecObjAxis, const std::vector<Axis3>& vecVirtAxis, bool bSeparate);

// 20261006 ZJH 求偏移（CalculateObjectToVirtualMarkOffset 的几何部分）：θ = virtualObjectAxisDeg(求偏移口径)，u = (cos θ, sin θ)，
// v = (cos(θ+90°), sin(θ+90°))；对每个对象位置 i：投影点 Px = M + ((V−M)·u)u，off_x = |Px − M|，Px.x − M.x < 0 时取负；
// Py = M + ((V−M)·v)v，off_y = |Py − M|，Py.y − M.y < 0 时取负（即 02 §2.5.6 的 sgn(cos θ)·(V−M)·u / ·v，退化处与源码逐位一致）。
// 参数: vecObj / vecVirt - 对象 / 虚拟对象平台坐标（下标 = 位置号）；layout - 位置数与分离；
//       pvecOut - 输出 N 个偏移（分离时只算前 N/2，后半为 (0,0)：BV resize(N) 后只写前半）
// 返回: Ok；InvalidArgument（输出空、点数少于 N）；NotSupported / Singular（同 virtualObjectAxisDeg）
AlignStatus calcVirtualObjectOffsets(const std::vector<Vec2>& vecObj, const std::vector<Vec2>& vecVirt, const AlignLayout& layout,
                                     std::vector<Vec2>* pvecOut);

// 20261006 ZJH 手输偏移（CalculateObjectToVirtualMarkOffset_NoVirtualSearch，FV:961-1031）：只收不分离 N = 2（BV 只有这一支），
// 手输值就是 Mark 坐标系下的偏移、原样交回（BV 照样先算 θ，只为日志）。个数必须等于 N。
// 返回: Ok；InvalidArgument（输出空、个数不对）；NotSupported（不是不分离 N = 2）
AlignStatus manualVirtualObjectOffsets(const std::vector<Vec2>& vecManual, const AlignLayout& layout, std::vector<Vec2>* pvecOut);

// 20261006 ZJH 回放（ConvertObjectPltfmPtToVirtualPltfmPt）：θ = virtualObjectAxisDeg(回放口径)，V_i = M_i + off_x·u + off_y·(−sin θ, cos θ)
//（源码先作 Px、Py 再把 Py 投到过 Px 的 θ+90° 线上，与此等价）。偏移取品种偏移表的第 i + N·e 项（分离时第 i 项，不按扩展号偏移，照抄）。
// 输出点只有主点：角度 0、辅助点全 0（BV 新建 CCoordPos 只写 X / Y）。
// 参数: vecObj - 对象平台点（下标 = 对象位置号，个数 = 每侧点数）；vecOffsets - 品种的虚拟偏移表（N·(1+扩展数) 项）；
//       layout - 位置数与分离；nEx - 扩展号（分离时不用）；pvecOut - 输出虚拟点（与 vecObj 同长）
// 返回: Ok；InvalidArgument（输出空、点数不够、偏移表下标越界——BV .at() 抛异常，【修】）；NotSupported / Singular（同上）
AlignStatus replayVirtualObject(const std::vector<CoordPos>& vecObj, const std::vector<Vec2>& vecOffsets, const AlignLayout& layout,
                                int nEx, std::vector<CoordPos>* pvecOut);

// ---------------------------------------------------------------------------
// 20261006 ZJH 位置虚拟（02 §2.5.5，分离 8 位置；03 §1.7「虚拟位置模式」）
// ---------------------------------------------------------------------------

// 20261006 ZJH 一侧实拍的两个位置：对象 0→{0,1}、1→{2,3}、2→{0,2}、3→{1,3}；目标同理再 +4（{4,5}、{6,7}、{4,6}、{5,7}）。
// 模式不在 0..3 返回假（BV 各处 switch 的 default：对位分派 return FALSE、FACO 判「已拍好」时空集）
bool positionVirtualRealPair(bool bTarget, int nMode, std::array<int, 2>* pOut);

// 20261006 ZJH 位置虚拟时代表该侧的轴位下标（Case3 目标轴修正 BAT:36023-36090、a0 BAT:26585-26644）：
// 对象 0→0、1→2、2→0、3→1；目标 0→4、1→6、2→4、3→5。模式不在 0..3 返回 −1
int positionVirtualAxisIndex(bool bTarget, int nMode);

// 20261006 ZJH 一侧补角点（completeVirtualCorners 的 CoordPos 版）：pvecSide 是该侧的 4 个点（对象位置 0..3 或目标位置 4..7，各自从 0 排）。
// 只改补出两点的主点，角度与辅助点原样（BV 只把 Py / Popp 的 X、Y 写回，角度取原值）。
// 参数: nMode - 0..3；dLength / dWidth - 该侧产品长 / 宽（对象 L1 / W1、目标 L2 / W2）
// 返回: Ok；InvalidArgument（输出空、少于 4 个点、模式不在 0..3、尺寸 ≤ 0）
AlignStatus completeVirtualCornersSide(int nMode, double dLength, double dWidth, std::vector<CoordPos>* pvecSide);

// 20261006 ZJH 标定后的虚拟位置拷贝（02 §2.3.12 表；XVA:13920-14047）：标定槽 c（= 余数 r + N·e）拷到哪个槽——
//   模式 0：r=0→2、r=1→3；1：r=2→0、r=3→1；2：r=0→1、r=2→3；3：r=1→0、r=3→2（都加 N·e）。
// 返回: 目的槽号；−1 = 这个槽不用拷；−2 = 模式不在 0..3（BV return FALSE，标定回失败）；N ≤ 0 或 c < 0 返回 −1
int positionVirtualCalibCopyDest(int nObjectMode, int nCalibSlot, int nMarkNum);

}  // namespace quartz::align
