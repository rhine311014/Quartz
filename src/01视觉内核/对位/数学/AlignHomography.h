#pragma once
// ============================================================================
// 20261005 ZJH BetterVision 对位复刻 P1-1：单应矩阵 H 的拟合、投影、逆投影（S-NUM-06、S-CAL-01、S-CAL-06、S-CAL-09、C-06）。
//
// 约定（02 §2.2.4，最容易抄错的一条）：
//   · H 为 3×3 行主序 h0..h8，H(x,y) = ((h0x+h1y+h2)/w, (h3x+h4y+h5)/w)，w = h6x+h7y+h8；
//   · H 作用在「像素偏移」上、输出「平台偏移」；拟合点对里含 (0,0)→(0,0)；
//   · 保存前归一 h8 = 1；
//   · H(0) 一般不为 0：运行换算不扣、求旋转中心时扣（K-01，扣不扣由调用方决定，本文件只管投影）。
//
// 拟合算法：BV 的 sfGetHomography 在二进制库里（02 Q3），本库按 02 §2.12 Q3 的建议用「线性最小二乘、h8=1」，
// 用 Householder QR 解超定方程（不走正规方程，避免条件数平方）。各自由度的未知量：
//   · ScaleRotate（相似，4）：  u = a·x − b·y + tx，  v = b·x + a·y + ty      → H = [[a,−b,tx],[b,a,ty],[0,0,1]]
//   · ScaleXYRotateXY（仿射，6）：u = h0x+h1y+h2，     v = h3x+h4y+h5         → h6=h7=0、h8=1
//   · Project（射影，8）：        u·(h6x+h7y+1) = h0x+h1y+h2，v 同理（线性化，h8=1）
// eAuto 的选择规则（推断，02 Q1 / 09-Q2 待确认）：点数 ≥4 取射影（与出厂样例 h6、h7 非零一致），
// 恰 3 点取仿射（恰定），恰 2 点取相似（02 §2.3.6「2 点拟合时 eAuto 只可能退化为相似变换」）。
// ============================================================================
#include "AlignTypes.h"  // Homography、HomographyDof、Vec2、AlignStatus
#include <vector>        // std::vector：点对列表

namespace quartz::align {

// 20261005 ZJH H 自由度配置值的清洗（S-CAL-01；BAT:1017-1030、5861-5889）：0..3 原样，其余（含 4 镜像相似、负数、越界）一律 Auto。
// 参数: nRawDof - 配置里读到的整数；pbWasWrong - 可空，输出「是否被改成 Auto」（调用方据此记 "WrongParam , turn to eAuto"）
// 返回: 清洗后的自由度
HomographyDof sanitizeHomographyDof(int nRawDof, bool* pbWasWrong);

// 20261005 ZJH eAuto 按点数落到具体自由度（规则见文件头）；点数 < 2 返回 Auto 表示无法拟合
HomographyDof resolveAutoDof(int nPointCount);

// 20261005 ZJH 拟合 src → dst 的 H（线性最小二乘，h8=1）。
// 参数: vecSrc / vecDst - 等长点对；eDof - 自由度（ScaleRotateMirror 不支持）；pH - 输出
// 返回: Ok；InvalidArgument（长度不等 / pH 空 / 自由度非法）；NotEnoughPoints；NonFinite（输入含 NaN/Inf）；Singular（秩亏）
AlignStatus fitHomography(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, HomographyDof eDof, Homography* pH);

// 20261005 ZJH H 投影：dst = H(src)。
// 返回: true 成功；false 表示 w 过小（|w| ≤ 1e-12）或结果非有限——BV 无防护会给 Inf，本库拒绝（X-05 原则）
bool projectH(const Homography& h, const Vec2& vSrc, Vec2* pDst);

// 20261005 ZJH H 求逆（伴随矩阵 / 行列式），结果再归一 h8=1。|det| 相对过小或逆的 h8≈0 时返回 false
bool invertH(const Homography& h, Homography* pInv);

// 20261005 ZJH H 逆投影：src = H⁻¹(dst)（BV sfHomographyInverseProject）。H 不可逆或投影失败返回 false
bool inverseProjectH(const Homography& h, const Vec2& vDst, Vec2* pSrc);

// 20261005 ZJH 归一 h8 = 1（S-NUM-06「保存前归一」）。|h8| ≤ 1e-15 或非有限返回 false 且不改 *pH
bool normalizeH(Homography* pH);

// 20261005 ZJH 最大误差（BV sfGetHomographyMaxError 推断口径）：Δi = H(src_i) − dst_i，返回 max‖Δi‖。
// 参数: pdMaxError - 输出最大误差；pvecOffset - 可空，输出逐点 Δi
// 返回: Ok；InvalidArgument（长度不等 / 空 / 输出空）；Singular（某点投影失败）
AlignStatus homographyMaxError(const std::vector<Vec2>& vecSrc, const std::vector<Vec2>& vecDst, const Homography& h,
                               double* pdMaxError, std::vector<Vec2>* pvecOffset);

}  // namespace quartz::align
