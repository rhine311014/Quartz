// 20261006 ZJH BetterVision 对位复刻 P2-3：虚拟对象 Mark 与位置虚拟的几何实现（接口与照抄说明见 AlignVirtual.h）
#include "AlignVirtual.h"
#include "AlignAffineRect.h"   // completeVirtualCorners：仿射矩形补角点（S-NUM-10）
#include "AlignAngle.h"        // lineAngleDeg、degToRad、dot
#include <cmath>               // std::cos、std::sin、std::sqrt、std::fabs
#include <cstddef>             // std::size_t

namespace quartz::align {

namespace {

// 20261006 ZJH 每侧参与虚拟对象的点数：分离只用前半（N/2），不分离全部（BAT:24206 / 24390 的循环边界）
int virtualObjectPointCount(const AlignLayout& layout) {
    return layout.bSeparate ? layout.nMarkNum / 2 : layout.nMarkNum;   // 20261006 ZJH 分离前半、不分离全部
}

// 20261006 ZJH 点 p 在过 a、b 的直线上的垂足（scLine::Project 的几何意义）；a、b 重合返回假
bool footOnLine(const Vec2& a, const Vec2& b, const Vec2& p, Vec2* pOut) {
    const Vec2 vDir = b - a;                      // 20261006 ZJH 直线方向
    const double dLen2 = dot(vDir, vDir);         // 20261006 ZJH 方向长度平方
    // 20261006 ZJH 两点重合：直线不定
    if (!(dLen2 > 0.0)) {
        return false;   // 20261006 ZJH 求不出
    }
    const double dT = dot(p - a, vDir) / dLen2;   // 20261006 ZJH 垂足参数
    *pOut = a + vDir * dT;                        // 20261006 ZJH 垂足
    return true;                                  // 20261006 ZJH 成功
}

// 20261006 ZJH 带号投影长度（BV「投影长度 + 分量符号」的原样实现）：p 投到过 m、方向 vDir（单位向量）的直线上得投影点，
// 长度 = |投影点 − m|，bUseX 为真时按投影点 x 分量 − m.x 的符号取负，否则按 y 分量
double signedProjection(const Vec2& m, const Vec2& vDir, const Vec2& p, bool bUseX) {
    const double dT = dot(p - m, vDir);                   // 20261006 ZJH 沿方向的参数（|vDir| = 1）
    const Vec2 vProj = m + vDir * dT;                     // 20261006 ZJH 投影点
    const double dDx = vProj.dX - m.dX;                   // 20261006 ZJH 投影点相对 m 的 x 分量
    const double dDy = vProj.dY - m.dY;                   // 20261006 ZJH 投影点相对 m 的 y 分量
    double dLen = std::sqrt(dDx * dDx + dDy * dDy);       // 20261006 ZJH 投影长度（BV sqrt(dx²+dy²)）
    const double dSign = bUseX ? dDx : dDy;               // 20261006 ZJH 决定符号的分量
    // 20261006 ZJH 分量为负：长度取负（BV「if (dx < 0)」/「if (dy < 0)」）
    if (dSign < 0.0) {
        dLen = -dLen;  // 20261031 ZJH 投影落在负方向
    }
    return dLen;   // 20261006 ZJH 带号长度
}

}  // namespace

// 20261031 ZJH 求虚拟对象 Mark 坐标系的 x 轴角：按位置数取哪两个对象点连线，bReplay 区分求偏移与回放两种口径
AlignStatus virtualObjectAxisDeg(const std::vector<Vec2>& vecObj, const AlignLayout& layout, bool bReplay, double* pdDeg) {
    // 20261006 ZJH 输出指针校验
    if (pdDeg == nullptr) {
        return AlignStatus::InvalidArgument;   // 20261006 ZJH 无处可写
    }
    const int nN = layout.nMarkNum;   // 20261006 ZJH 位置数
    int nFrom = -1;                   // 20261006 ZJH x 轴起点的位置号
    int nTo = -1;                     // 20261006 ZJH x 轴终点的位置号
    // 20261006 ZJH 分离：只支持 N = 4，CH0→CH1（BAT:24152-24170、24489-24506）
    if (layout.bSeparate) {
        if (nN != 4) {                // 20261031 ZJH 分离时只认四个位置
            return AlignStatus::NotSupported;   // 20261006 ZJH BV return FALSE
        }
        nFrom = 0;   // 20261006 ZJH CH0
        nTo = 1;     // 20261006 ZJH CH1
    } else if (nN == 2) {  // 20261031 ZJH 不分离两个位置
        nFrom = 0;   // 20261006 ZJH 不分离 N = 2：CH0→CH1
        nTo = 1;     // 20261031 ZJH 终点 CH1
    } else if (nN == 3 || nN == 4) {  // 20261031 ZJH 不分离三或四个位置
        nFrom = 1;   // 20261006 ZJH N = 3 / 4：CH1→CH2
        nTo = 2;     // 20261031 ZJH 终点 CH2
    } else if (nN == 5) {  // 20261031 ZJH 不分离五个位置
        // 20261006 ZJH N = 5：求偏移 CH2→CH3，回放 CH3→CH2（BAT:24399-24409 vs 24577-24587，照抄反向）
        nFrom = bReplay ? 3 : 2;
        nTo = bReplay ? 2 : 3;  // 20261031 ZJH 回放时终点 CH2，求偏移时 CH3
    } else if (nN == 6) {       // 20261031 ZJH 不分离六个位置
        // 20261006 ZJH N = 6：CH4 在 CH2CH3 线上的垂足 → CH4（BAT:24410-24427、24588-24605）
        if (vecObj.size() < 5) {
            return AlignStatus::InvalidArgument;   // 20261006 ZJH 点数不够
        }
        Vec2 vFoot;   // 20261006 ZJH 垂足
        // 20261006 ZJH CH2 与 CH3 重合：垂足不定（BV 直线退化后照样投影，【修】报奇异）
        if (!footOnLine(vecObj[2], vecObj[3], vecObj[4], &vFoot)) {
            return AlignStatus::Singular;          // 20261031 ZJH 垂足求不出
        }
        *pdDeg = lineAngleDeg(vFoot, vecObj[4]);   // 20261006 ZJH ∠(垂足→CH4)
        return AlignStatus::Ok;                    // 20261006 ZJH 成功
    } else {  // 20261031 ZJH 其余位置数
        return AlignStatus::NotSupported;   // 20261006 ZJH 其余 N：BV return FALSE
    }
    // 20261006 ZJH 点数不够
    if (vecObj.size() <= static_cast<std::size_t>(nFrom > nTo ? nFrom : nTo)) {
        return AlignStatus::InvalidArgument;  // 20261031 ZJH 下标超出点表
    }
    *pdDeg = lineAngleDeg(vecObj[static_cast<std::size_t>(nFrom)], vecObj[static_cast<std::size_t>(nTo)]);   // 20261006 ZJH ∠(起→终)
    return AlignStatus::Ok;   // 20261006 ZJH 成功
}

// 20261031 ZJH 核对对象与虚拟对象各次拍照时的 D 轴位置是否都与对象首位置一致，全部一致返回真
bool virtualObjectAxesConsistent(const std::vector<Axis3>& vecObjAxis, const std::vector<Axis3>& vecVirtAxis, bool bSeparate) {
    // 20261006 ZJH 对象轴位为空：BV .at(0) 越界（【修】按不一致）
    if (vecObjAxis.empty()) {
        return false;                        // 20261031 ZJH 当作不一致
    }
    const double dRefD = vecObjAxis[0].dD;   // 20261006 ZJH 参照 D：对象 [0]
    // 20261006 ZJH 参与比较的个数：分离时各取 size()/2（照抄），不分离全部
    const std::size_t uObj = bSeparate ? vecObjAxis.size() / 2 : vecObjAxis.size();
    // 20261031 ZJH 虚拟对象轴位参与比较的个数，规则同上
    const std::size_t uVirt = bSeparate ? vecVirtAxis.size() / 2 : vecVirtAxis.size();
    // 20261006 ZJH 对象轴位彼此一致
    for (std::size_t m = 0; m < uObj; ++m) {
        if (std::fabs(dRefD - vecObjAxis[m].dD) > kVirtualObjectAxisTol) {  // 20261031 ZJH 与对象首点的 D 相差超过容差
            return false;   // 20261006 ZJH 对象拍照时 D 不同
        }
    }
    // 20261006 ZJH 虚拟对象轴位与对象 [0] 一致（BV 循环条件 m < 对象个数 && m < 虚拟个数）
    for (std::size_t m = 0; m < uObj && m < uVirt; ++m) {
        if (std::fabs(dRefD - vecVirtAxis[m].dD) > kVirtualObjectAxisTol) {  // 20261031 ZJH 与对象首点的 D 相差超过容差
            return false;   // 20261006 ZJH 虚拟对象拍照时 D 与对象不同
        }
    }
    return true;   // 20261006 ZJH 一致
}

// 20261031 ZJH 由实拍对象点与虚拟对象点求每个位置在 Mark 坐标系下的偏移，结果写进 pvecOut
AlignStatus calcVirtualObjectOffsets(const std::vector<Vec2>& vecObj, const std::vector<Vec2>& vecVirt, const AlignLayout& layout,
                                     std::vector<Vec2>* pvecOut) {
    // 20261006 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;   // 20261006 ZJH 无处可写
    }
    const int nN = layout.nMarkNum;   // 20261006 ZJH 位置数
    // 20261006 ZJH 两张表都要有 N 个（BV 先查 GetMarkImagePosNum() == N）
    if (nN <= 0 || vecObj.size() < static_cast<std::size_t>(nN) || vecVirt.size() < static_cast<std::size_t>(nN)) {
        return AlignStatus::InvalidArgument;  // 20261031 ZJH 点数不够
    }
    double dDeg = 0.0;   // 20261006 ZJH Mark 坐标系 x 轴角
    const AlignStatus eSt = virtualObjectAxisDeg(vecObj, layout, false, &dDeg);   // 20261006 ZJH 求偏移口径
    // 20261006 ZJH 组合不支持 / 退化
    if (eSt != AlignStatus::Ok) {
        return eSt;  // 20261031 ZJH 透传失败原因
    }
    const double dRad = degToRad(dDeg);                                    // 20261006 ZJH Lx 方向（弧度）
    const double dRadY = degToRad(dDeg + 90.0);                            // 20261006 ZJH Ly 方向（BV SetRotation(θ+90)）
    const Vec2 vU{std::cos(dRad), std::sin(dRad)};                         // 20261006 ZJH x 轴单位向量
    const Vec2 vV{std::cos(dRadY), std::sin(dRadY)};                       // 20261006 ZJH y 轴单位向量
    std::vector<Vec2> vecOut(static_cast<std::size_t>(nN));                // 20261006 ZJH BV resize(N)，没算的位置为 (0,0)
    const int nCount = virtualObjectPointCount(layout);                    // 20261006 ZJH 参与的点数
    // 20261006 ZJH 逐个对象位置：过实点建 Mark 坐标系，虚拟点投到两轴上
    for (int i = 0; i < nCount; ++i) {
        const Vec2& vM = vecObj[static_cast<std::size_t>(i)];    // 20261006 ZJH 实点
        const Vec2& vVirt = vecVirt[static_cast<std::size_t>(i)];   // 20261006 ZJH 虚拟点
        vecOut[static_cast<std::size_t>(i)] = Vec2{signedProjection(vM, vU, vVirt, true),    // 20261006 ZJH off_x：投到 Lx，按 x 分量定号
                                                   signedProjection(vM, vV, vVirt, false)};  // 20261006 ZJH off_y：投到 Ly，按 y 分量定号
    }
    *pvecOut = vecOut;        // 20261006 ZJH 写出
    return AlignStatus::Ok;   // 20261006 ZJH 成功
}

// 20261031 ZJH 手动输入的虚拟对象偏移：只支持不分离两点，校验个数后原样输出
AlignStatus manualVirtualObjectOffsets(const std::vector<Vec2>& vecManual, const AlignLayout& layout, std::vector<Vec2>* pvecOut) {
    // 20261006 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;   // 20261006 ZJH 无处可写
    }
    // 20261006 ZJH 只有不分离 N = 2（FV:1000-1015 只有 2 == m_iMarkNum 一支）
    if (layout.bSeparate || layout.nMarkNum != 2) {
        return AlignStatus::NotSupported;   // 20261006 ZJH BV return FALSE
    }
    // 20261006 ZJH 个数必须等于 N（FV:990-996）
    if (vecManual.size() != static_cast<std::size_t>(layout.nMarkNum)) {
        return AlignStatus::InvalidArgument;  // 20261031 ZJH 个数不对
    }
    *pvecOut = vecManual;     // 20261006 ZJH 手输值就是 Mark 坐标系下的偏移，原样
    return AlignStatus::Ok;   // 20261006 ZJH 成功
}

// 20261031 ZJH 按偏移表把对象点回放成虚拟对象点，nEx 为扩展号，结果写进 pvecOut
AlignStatus replayVirtualObject(const std::vector<CoordPos>& vecObj, const std::vector<Vec2>& vecOffsets, const AlignLayout& layout,
                                int nEx, std::vector<CoordPos>* pvecOut) {
    // 20261006 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;   // 20261006 ZJH 无处可写
    }
    const int nCount = virtualObjectPointCount(layout);   // 20261006 ZJH 参与的点数
    // 20261006 ZJH 点数不够（BV .at() 抛异常）
    if (nCount <= 0 || vecObj.size() < static_cast<std::size_t>(nCount)) {
        return AlignStatus::InvalidArgument;              // 20261031 ZJH 点数不够
    }
    std::vector<Vec2> vecPts;   // 20261006 ZJH 主点（求 x 轴角用）
    for (const CoordPos& p : vecObj) {                    // 20261031 ZJH 取出全部对象主点
        vecPts.push_back(p.vPos);  // 20261031 ZJH 收下主点
    }
    double dDeg = 0.0;   // 20261006 ZJH Mark 坐标系 x 轴角
    const AlignStatus eSt = virtualObjectAxisDeg(vecPts, layout, true, &dDeg);   // 20261006 ZJH 回放口径（N = 5 反向）
    // 20261006 ZJH 组合不支持 / 退化
    if (eSt != AlignStatus::Ok) {
        return eSt;  // 20261031 ZJH 透传失败原因
    }
    const double dRad = degToRad(dDeg);                   // 20261006 ZJH x 轴角（弧度）
    const double dCos = std::cos(dRad);                   // 20261006 ZJH cos θ
    const double dSin = std::sin(dRad);                   // 20261006 ZJH sin θ
    std::vector<CoordPos> vecOut = vecObj;                // 20261006 ZJH 先拷一份（分离时后面不参与的点原样）
    // 20261006 ZJH 逐个对象位置
    for (int i = 0; i < nCount; ++i) {
        // 20261006 ZJH 偏移表下标：不分离 i + N·e；分离 i（BAT:24526-24537，不按扩展号偏移，照抄）
        const int nIdx = layout.bSeparate ? i : i + layout.nMarkNum * nEx;
        // 20261006 ZJH 下标越界（BV .at() 抛异常，【修】报参数错）
        if (nIdx < 0 || nIdx >= static_cast<int>(vecOffsets.size())) {
            return AlignStatus::InvalidArgument;  // 20261031 ZJH 偏移表不够长
        }
        const Vec2& vOff = vecOffsets[static_cast<std::size_t>(nIdx)];   // 20261006 ZJH 该位置的偏移
        const Vec2& vM = vecObj[static_cast<std::size_t>(i)].vPos;       // 20261006 ZJH 实点
        CoordPos posV;                                                    // 20261006 ZJH 虚拟点：角度 0、辅助点 0（BV 新建 CCoordPos）
        posV.vPos = Vec2{vM.dX + dCos * vOff.dX - dSin * vOff.dY,         // 20261006 ZJH V = M + off_x·u + off_y·(−sin θ, cos θ)
                         vM.dY + dSin * vOff.dX + dCos * vOff.dY};
        vecOut[static_cast<std::size_t>(i)] = posV;                       // 20261006 ZJH 写回
    }
    *pvecOut = vecOut;        // 20261006 ZJH 写出
    return AlignStatus::Ok;   // 20261006 ZJH 成功
}

// 20261031 ZJH 位置虚拟时某一侧实拍的两个位置号，bTarget 选目标侧或对象侧，模式非法返回假
bool positionVirtualRealPair(bool bTarget, int nMode, std::array<int, 2>* pOut) {
    const int nBase = bTarget ? kPositionVirtualMarkNum / 2 : 0;   // 20261006 ZJH 目标从 4 起、对象从 0 起
    std::array<int, 2> arr{};                                      // 20261006 ZJH 结果
    // 20261006 ZJH 按模式取（BAT:35066-35122 对象、35152-35206 目标）
    switch (nMode) {
        case 0: arr = {nBase, nBase + 1}; break;       // 20261006 ZJH 前一对（上边）
        case 1: arr = {nBase + 2, nBase + 3}; break;   // 20261006 ZJH 后一对（下边）
        case 2: arr = {nBase, nBase + 2}; break;       // 20261006 ZJH 左边
        case 3: arr = {nBase + 1, nBase + 3}; break;   // 20261006 ZJH 右边
        default: return false;                         // 20261006 ZJH 模式非法
    }
    // 20261006 ZJH 输出（可空）
    if (pOut != nullptr) {
        *pOut = arr;  // 20261031 ZJH 写出两个位置号
    }
    return true;   // 20261006 ZJH 成功
}

// 20261031 ZJH 位置虚拟时某一侧取轴位的那个位置号，模式非法返回 −1
int positionVirtualAxisIndex(bool bTarget, int nMode) {
    const int nBase = bTarget ? kPositionVirtualMarkNum / 2 : 0;   // 20261006 ZJH 目标从 4 起
    // 20261006 ZJH 0→首位、1→第三位、2→首位、3→第二位（BAT:36039-36090、26590-26624）
    switch (nMode) {
        case 0: return nBase;       // 20261006 ZJH 位置 1 / 5
        case 1: return nBase + 2;   // 20261006 ZJH 位置 3 / 7
        case 2: return nBase;       // 20261006 ZJH 位置 1 / 5
        case 3: return nBase + 1;   // 20261006 ZJH 位置 2 / 6
        default: return -1;         // 20261006 ZJH 模式非法
    }
}

// 20261031 ZJH 对一侧的四个位置用实拍两点补出另外两个角点，失败时一个点都不改
AlignStatus completeVirtualCornersSide(int nMode, double dLength, double dWidth, std::vector<CoordPos>* pvecSide) {
    // 20261006 ZJH 输出与点数校验
    if (pvecSide == nullptr || pvecSide->size() < 4) {
        return AlignStatus::InvalidArgument;  // 20261031 ZJH 指针为空或不足四个点
    }
    std::array<Vec2, 4> arrQuad{};   // 20261006 ZJH 该侧四个主点
    for (std::size_t k = 0; k < 4; ++k) {     // 20261031 ZJH 取出该侧四个主点
        arrQuad[k] = (*pvecSide)[k].vPos;     // 20261031 ZJH 拷主点
    }
    const AlignStatus eSt = completeVirtualCorners(nMode, dLength, dWidth, &arrQuad);   // 20261006 ZJH 补角点（模式 / 尺寸非法即拒）
    // 20261006 ZJH 失败：一个点都不改
    if (eSt != AlignStatus::Ok) {
        return eSt;  // 20261031 ZJH 透传失败原因
    }
    std::array<int, 2> arrReal{};                                 // 20261006 ZJH 实拍的两个（相对该侧的下标）
    positionVirtualRealPair(false, nMode, &arrReal);              // 20261006 ZJH 模式已核过，必成功
    // 20261006 ZJH 只写补出的两个点的主点（实拍点原样，即使 x 边转角折叠后 Px 与实拍点不同，BV 也不回写，见 completeVirtualCorners）
    for (int k = 0; k < 4; ++k) {
        if (k != arrReal[0] && k != arrReal[1]) {                 // 20261031 ZJH 不是实拍点的才写
            (*pvecSide)[static_cast<std::size_t>(k)].vPos = arrQuad[static_cast<std::size_t>(k)];   // 20261006 ZJH 补出的点
        }
    }
    return AlignStatus::Ok;   // 20261006 ZJH 成功
}

// 20261031 ZJH 位置虚拟时某标定槽要拷到哪个槽，返回 −1 表示不用拷，−2 表示模式非法
int positionVirtualCalibCopyDest(int nObjectMode, int nCalibSlot, int nMarkNum) {
    // 20261006 ZJH 位置数或槽号非法：不拷
    if (nMarkNum <= 0 || nCalibSlot < 0) {
        return -1;  // 20261031 ZJH 不拷
    }
    const int nEx = nCalibSlot / nMarkNum;    // 20261006 ZJH 扩展号
    const int nRem = nCalibSlot % nMarkNum;   // 20261006 ZJH 余数（位置号）
    int nDstRem = -1;                         // 20261006 ZJH 目的余数（−1 = 不拷）
    // 20261006 ZJH 02 §2.3.12 表（XVA:13953-14017）
    switch (nObjectMode) {
        case 0: nDstRem = (nRem == 0) ? 2 : (nRem == 1 ? 3 : -1); break;   // 20261006 ZJH 0→2、1→3
        case 1: nDstRem = (nRem == 2) ? 0 : (nRem == 3 ? 1 : -1); break;   // 20261006 ZJH 2→0、3→1
        case 2: nDstRem = (nRem == 0) ? 1 : (nRem == 2 ? 3 : -1); break;   // 20261006 ZJH 0→1、2→3
        case 3: nDstRem = (nRem == 1) ? 0 : (nRem == 3 ? 2 : -1); break;   // 20261006 ZJH 1→0、3→2
        default: return -2;                                                 // 20261006 ZJH 模式非法：BV return FALSE
    }
    // 20261006 ZJH 不用拷
    if (nDstRem < 0) {
        return -1;                     // 20261031 ZJH 返回不用拷
    }
    return nEx * nMarkNum + nDstRem;   // 20261006 ZJH 目的槽（同一扩展块）
}

}  // namespace quartz::align
