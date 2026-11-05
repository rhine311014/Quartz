// 20261006 ZJH BetterVision 对位复刻 P2-1：特殊补偿与居中基准的实现（接口说明见 AlignSpecialOffset.h）
#include "AlignSpecialOffset.h"
#include "AlignAngle.h"   // distance、rotateDeg、shiftAlongAngleDeg、degToRad
#include "AlignOffset.h"  // offsetProductPose：八字平移沿补偿用产品角
#include <cmath>          // std::tan、std::isfinite
#include <cstddef>        // std::size_t

namespace quartz::align {

namespace {

// 20261006 ZJH 只拷 XY、角度为 0 的点（BV 4 参平移原语里 CCoordPos pos 在循环外声明、只写位置）
CoordPos makeShiftedPos(const CoordPos& src, double dAlongDeg, const Vec2& vShift) {
    CoordPos pos;                                                   // 20261006 ZJH 缺省构造：角度为 0
    pos.vPos = shiftAlongAngleDeg(src.vPos, dAlongDeg, vShift);     // 20261006 ZJH 主点沿角平移
    // 20261006 ZJH 4 个辅助点同样平移
    for (std::size_t k = 0; k < src.arrAux.size(); ++k) {
        pos.arrAux[k] = shiftAlongAngleDeg(src.arrAux[k], dAlongDeg, vShift);  // 20261006 ZJH 辅助点
    }
    return pos;  // 20261006 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261006 ZJH 八字补偿
// ---------------------------------------------------------------------------

AlignStatus eightShapeMarkDistance(const std::vector<CoordPos>& vecSide, const AlignLayout& layout, double* pdDistance) {
    // 20261006 ZJH 输出指针校验
    if (pdDistance == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    const bool bSupported = (!layout.bSeparate && layout.nMarkNum == 2) || (layout.bSeparate && (layout.nMarkNum == 4 || layout.nMarkNum == 8));  // 20261006 ZJH BV 三个分支
    // 20261006 ZJH 其它位置数（含分离 N=2，D-107）：拒绝
    if (!bSupported) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH BV 返回 FALSE
    }
    // 20261006 ZJH 至少要两个点
    if (vecSide.size() < 2u) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 点数不足
    }
    *pdDistance = distance(vecSide[0].vPos, vecSide[1].vPos);  // 20261006 ZJH 前两个点的平台距离（sc2Vector::Distance）
    return AlignStatus::Ok;                                     // 20261006 ZJH 成功
}

// 20261031 ZJH 八字补偿：由目标与对象两点间距之差和八字角算出 Y 方向补偿量
AlignStatus eightShapeDeltaY(double dTargetDistance, double dObjectDistance, const EightShapeParam& param, double* pdDeltaY) {
    // 20261006 ZJH 输出指针校验
    if (pdDeltaY == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    // 20261006 ZJH 角度精确为 0：不算，ΔY = 0（BAT:33718）
    if (param.dAngleDeg == 0.0) {
        *pdDeltaY = 0.0;         // 20261006 ZJH 不补
        return AlignStatus::Ok;  // 20261006 ZJH 成功
    }
    const double dTan2 = 2.0 * std::tan(param.dAngleDeg * kPi / 180.0);  // 20261006 ZJH 2·tan(α)，度转弧度用 BV 的 skPI 写法
    // 20261006 ZJH 顺八字（模式 0）：(d_T − d_O) / (2 tan α)；其它模式值一律逆八字：(d_O − d_T) / (2 tan α)
    const double dDeltaY = (param.nMode == 0) ? (dTargetDistance - dObjectDistance) / dTan2 : (dObjectDistance - dTargetDistance) / dTan2;
    // 20261006 ZJH 非有限（α≈90° 时 tan 发散、输入 NaN）：BV 无防护，本库拒绝
    if (!std::isfinite(dDeltaY)) {
        return AlignStatus::NonFinite;  // 20261006 ZJH 【修】
    }
    *pdDeltaY = dDeltaY;     // 20261006 ZJH 写出
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

// 20261031 ZJH 八字补偿：参与的对象点沿产品角平移 −ΔY，结果写进 pvecOut
AlignStatus applyEightShape(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, const AlignSolveParam& solve, double dDeltaY,
                            std::vector<CoordPos>* pvecOut) {
    // 20261006 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    const int nCount = alignPairCount(layout);  // 20261006 ZJH 处理点数（分离时前半）
    // 20261006 ZJH 形态无效或点数不足
    if (nCount <= 0 || vecObject.size() < static_cast<std::size_t>(nCount)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 参数非法
    }
    const std::vector<CoordPos> vecHead(vecObject.begin(), vecObject.begin() + nCount);  // 20261006 ZJH 参与的对象点
    // 20261006 ZJH ΔY 精确为 0：BV 不进平移（BAT:33742）
    if (dDeltaY == 0.0) {
        *pvecOut = vecHead;      // 20261006 ZJH 原样
        return AlignStatus::Ok;  // 20261006 ZJH 成功
    }
    Pose pose;  // 20261006 ZJH 补偿用产品位姿（取角）
    // 20261006 ZJH 位姿求不出：BV 不查、用未初始化角（【修】）
    if (offsetProductPose(vecHead, layout, solve, &pose) != AlignStatus::Ok) {
        return AlignStatus::Singular;  // 20261006 ZJH 拒绝
    }
    const Vec2 vShift{0.0, -dDeltaY};  // 20261006 ZJH (0, −ΔY)：「将 Y 补偿量取反」构造负补偿对象（BAT:33756-33759）
    std::vector<CoordPos> vecOut;      // 20261006 ZJH 输出
    vecOut.reserve(vecHead.size());    // 20261006 ZJH 预留
    // 20261006 ZJH 逐点沿产品角平移
    for (const CoordPos& src : vecHead) {
        vecOut.push_back(makeShiftedPos(src, pose.dDeg, vShift));  // 20261006 ZJH 平移、角度清零
    }
    *pvecOut = vecOut;       // 20261006 ZJH 写出
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261006 ZJH 目标固定补偿
// ---------------------------------------------------------------------------

CoordPos targetFixOffsetSourcePoint(const CoordPos& posTarget, const Axis3& axisTarget, const Axis3& axisTargetCalibHalf,
                                    const AxisSign& sign) {
    // 20261031 ZJH 目标轴位相对标定中间位的偏移，逐轴乘上轴向符号
    const Vec2 vShift{static_cast<double>(sign.nX) * (axisTarget.dX - axisTargetCalibHalf.dX),
                      static_cast<double>(sign.nY) * (axisTarget.dY - axisTargetCalibHalf.dY)};  // 20261006 ZJH s⊙(A_tar,i − Q_{N/2})
    CoordPos pos = posTarget;      // 20261006 ZJH 拷一份
    pos.vPos = pos.vPos + vShift;  // 20261006 ZJH 主点平移（CCoordPos::Offset）
    // 20261006 ZJH 辅助点同步平移
    for (Vec2& vAux : pos.arrAux) {
        vAux = vAux + vShift;  // 20261006 ZJH 辅助点
    }
    return pos;  // 20261006 ZJH 返回（角度不动）
}

// 20261031 ZJH 分离工位的目标固定补偿：求解取产品偏差角，再由对象与转后目标的质心差得补偿量
AlignStatus computeTargetFixOffset(const std::vector<CoordPos>& vecObject, const std::vector<CoordPos>& vecTarget, const AlignLayout& layout,
                                   const AlignSolveParam& solve, PlatformType eType, OffsetEntry* pFix, AlignSolveResult* pSolve) {
    // 20261006 ZJH 输出指针校验
    if (pFix == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    // 20261006 ZJH 只在分离工位（BAT:25289-25293 不分离直接 FALSE）
    if (!layout.bSeparate) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 不分离
    }
    const int nPairs = alignPairCount(layout);  // 20261006 ZJH 每侧点数
    // 20261006 ZJH 形态无效或点数不足
    if (nPairs <= 0 || vecObject.size() < static_cast<std::size_t>(nPairs) || vecTarget.size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 参数非法
    }
    AlignSolveResult result;  // 20261006 ZJH ① 用当前对位方式完整求解（GetAlginOffset）取产品偏差角
    // 20261031 ZJH 按当前对位方式求解一次，不用内部基准
    const AlignStatus eSolve = solveAlign(vecObject, vecTarget, layout, solve, eType, false, &result);
    // 20261006 ZJH 求解失败：BV「计算目标固定补偿(失败)」返回 FALSE
    if (eSolve != AlignStatus::Ok) {
        return eSolve;  // 20261006 ZJH 透传
    }
    // 20261006 ZJH P2-2b 评审 m9：调用方要这次求解的偏差（写对位工具的产品 / 平台偏差）
    if (pSolve != nullptr) {
        *pSolve = result;  // 20261031 ZJH 交出这次求解的完整结果
    }
    const double dThetaP = result.poseProduct.dDeg;  // 20261006 ZJH θp（已 SN，与 BV m_ProductOffset.m_dAngle 一致）
    double dObjX = 0.0;  // 20261006 ZJH 对象 X 累加
    double dObjY = 0.0;  // 20261006 ZJH 对象 Y 累加
    double dTarX = 0.0;  // 20261006 ZJH 转后目标 X 累加
    double dTarY = 0.0;  // 20261006 ZJH 转后目标 Y 累加
    // 20261006 ZJH ② 逐对累加（BAT:26330-26340）：目标先绕原点转 −θp
    for (int i = 0; i < nPairs; ++i) {
        const Vec2 vObj = vecObject[static_cast<std::size_t>(i)].vPos;                 // 20261006 ZJH 对象主点
        const Vec2 vTar = rotateDeg(vecTarget[static_cast<std::size_t>(i)].vPos, -dThetaP);  // 20261006 ZJH R(−θp)·目标主点
        dObjX += vObj.dX;  // 20261006 ZJH 累加
        dObjY += vObj.dY;  // 20261006 ZJH 累加
        dTarX += vTar.dX;  // 20261006 ZJH 累加
        dTarY += vTar.dY;  // 20261006 ZJH 累加
    }
    const double dN = static_cast<double>(nPairs);  // 20261006 ZJH 点数
    // 20261006 ZJH ③ f = (ō − t̄, −θp)（BAT:26343-26350）
    *pFix = OffsetEntry{dObjX / dN - dTarX / dN, dObjY / dN - dTarY / dN, -dThetaP};
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

// 20261031 ZJH 对目标点施加固定补偿：绕平台原点转 f_D 再平移 f_XY，未开启时原样返回
std::vector<CoordPos> applyTargetFixOffset(const std::vector<CoordPos>& vecTarget, bool bEnable, bool bInnerAlignBench, const OffsetEntry& fix) {
    std::vector<CoordPos> vecOut = vecTarget;  // 20261006 ZJH 拷一份
    // 20261006 ZJH 未开启、内部基准、或三个分量都精确为 0：原样（BAT:34739-34743）
    if (!bEnable || bInnerAlignBench || (fix.dX == 0.0 && fix.dY == 0.0 && fix.dD == 0.0)) {
        return vecOut;  // 20261006 ZJH 原样
    }
    const Vec2 vShift{fix.dX, fix.dY};  // 20261006 ZJH 平移 f_XY
    // 20261006 ZJH 逐个目标点绕平台原点转 f_D 再平移（vfGetTransformRotateShiftPoint 缺省中心 (0,0)）
    for (CoordPos& pos : vecOut) {
        pos.vPos = rotateDeg(pos.vPos, fix.dD) + vShift;  // 20261006 ZJH 主点（SetPos，角度不动）
        // 20261006 ZJH 辅助点同样变换（SetAuxPos）
        for (Vec2& vAux : pos.arrAux) {
            vAux = rotateDeg(vAux, fix.dD) + vShift;  // 20261006 ZJH 辅助点
        }
    }
    return vecOut;  // 20261006 ZJH 返回
}

// ---------------------------------------------------------------------------
// 20261006 ZJH 分区域补偿
// ---------------------------------------------------------------------------

AlignStatus validateRegionOffsetConfig(const AlignOffsetByArea& cfg) {
    // 20261006 ZJH 行、列至少 1（BV 运行时除以行 / 列数）
    if (cfg.nRows < 1 || cfg.nCols < 1) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 行列非法
    }
    // 20261006 ZJH 行 × 列 ≤ 25（S-OFS-09；先判单项再乘，不会溢出）
    if (cfg.nRows > kAlignOffsetAreaMax || cfg.nCols > kAlignOffsetAreaMax || cfg.nRows * cfg.nCols > kAlignOffsetAreaMax) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 区域数超限
    }
    // 20261006 ZJH 起点与尺寸必须是有限数
    if (!std::isfinite(cfg.dStartX) || !std::isfinite(cfg.dStartY) || !std::isfinite(cfg.dWidth) || !std::isfinite(cfg.dHeight)) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 非有限
    }
    return AlignStatus::Ok;  // 20261006 ZJH 合法
}

// 20261031 ZJH 分区域补偿此刻是否适用：只在不分离的两点工位上生效
bool isRegionOffsetApplicable(const AlignOffsetByArea& cfg, const AlignLayout& layout) {
    // 20261006 ZJH 启用 ∧ 不分离 ∧ N=2 ∧ 中点来源 0/1（XVA:34485、34491）
    return cfg.bEnable && !layout.bSeparate && layout.nMarkNum == 2 && (cfg.nSearchType == 0 || cfg.nSearchType == 1);  // 20261006 ZJH 返回
}

// 20261031 ZJH 两个图像点的中点，作为分区域补偿查区号的依据
Vec2 regionOffsetMidpoint(const CoordPos& posImage0, const CoordPos& posImage1) {
    // 20261006 ZJH ((x0 + x1)/2, (y0 + y1)/2)，与 BV 的运算顺序一致
    return Vec2{(posImage0.vPos.dX + posImage1.vPos.dX) / 2.0, (posImage0.vPos.dY + posImage1.vPos.dY) / 2.0};
}

// 20261031 ZJH 按网格算出该点落在哪个区域，pnIndex 输出区号，都不在时为 0
AlignStatus regionOffsetIndex(const AlignOffsetByArea& cfg, const Vec2& vPoint, int* pnIndex) {
    // 20261006 ZJH 输出指针校验
    if (pnIndex == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    const AlignStatus eCheck = validateRegionOffsetConfig(cfg);  // 20261006 ZJH 配置校验
    // 20261006 ZJH 配置非法
    if (eCheck != AlignStatus::Ok) {
        return eCheck;  // 20261006 ZJH 透传
    }
    const double dCellW = cfg.dWidth / static_cast<double>(cfg.nCols);   // 20261006 ZJH 格宽（BV SetAlignOffsetByArea 同式）
    const double dCellH = cfg.dHeight / static_cast<double>(cfg.nRows);  // 20261006 ZJH 格高
    // 20261006 ZJH 按 r·列数 + c 递增找第一个包含该点的格（WithIn 的遍历顺序）
    for (int r = 0; r < cfg.nRows; ++r) {
        // 20261006 ZJH 遍历该行的每一列
        for (int c = 0; c < cfg.nCols; ++c) {
            const double dLeft = static_cast<double>(c) * dCellW + cfg.dStartX;  // 20261006 ZJH 格左（iCol·宽 + 起点）
            const double dTop = static_cast<double>(r) * dCellH + cfg.dStartY;   // 20261006 ZJH 格上
            const double dRight = dLeft + dCellW;                                // 20261006 ZJH 格右（UL + SZ）
            const double dBottom = dTop + dCellH;                                // 20261006 ZJH 格下
            // 20261006 ZJH 闭区间包含（推断，R-042）
            if (vPoint.dX >= dLeft && vPoint.dX <= dRight && vPoint.dY >= dTop && vPoint.dY <= dBottom) {
                *pnIndex = r * cfg.nCols + c;  // 20261006 ZJH 区号 = 行 × 列数 + 列
                return AlignStatus::Ok;        // 20261006 ZJH 成功
            }
        }
    }
    *pnIndex = 0;            // 20261006 ZJH 都不包含：BV 返回 0
    return AlignStatus::Ok;  // 20261006 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261006 ZJH 居中基准
// ---------------------------------------------------------------------------

CoordPos crossBenchImagePoint(int nImageWidth, int nImageHeight) {
    CoordPos pos;  // 20261006 ZJH 角度、辅助点为 0
    pos.vPos = Vec2{static_cast<double>(nImageWidth) / 2.0, static_cast<double>(nImageHeight) / 2.0};  // 20261006 ZJH Width()/2.0、Height()/2.0
    return pos;    // 20261006 ZJH 返回十字
}

// 20261031 ZJH 居中基准取哪一种平台偏差：显示用的 C 或运动用的 O
Pose selectBenchOffset(const AlignOutputs& outputs, BenchOffsetSource eSource) {
    // 20261006 ZJH FAAL / FAAC 取 C、FACO / FALG 取 O
    if (eSource == BenchOffsetSource::PlatformDisplay) {
        return outputs.posePlatformDisplay;  // 20261006 ZJH C
    }
    return outputs.posePlatformMotion;  // 20261006 ZJH O
}

}  // namespace quartz::align
