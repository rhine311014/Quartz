// 20261005 ZJH BetterVision 对位复刻 P1-1（B 阶段）：对位补偿的实现（接口说明见 AlignOffset.h）
#include "AlignOffset.h"
#include "AlignAngle.h"  // rotateDeg、rotateShiftDeg、shiftAlongAngleDeg、lineAngleDeg、angleBetweenDeg
#include <cmath>         // std::fabs
#include <cstddef>       // std::size_t

namespace quartz::align {

namespace {

// 20261005 ZJH 2v2 方式值是否在 BV 枚举 0..8 之内（K-03：与 AlignSolve 各写一份，互不调用）
bool isOffset2v2ModeValid(Align2v2Mode e2v2) {
    const int nMode = static_cast<int>(e2v2);  // 20261005 ZJH 取整数值比较范围
    return nMode >= 0 && nMode <= 8;           // 20261005 ZJH 返回是否合法
}

// 20261005 ZJH 平台坐标系补偿是否搬辅助点（BAT:31517-31520）：BV 条件写的是「3 || 3 || 5 || 6」，方式 4 漏掉了——照抄
bool platformOffsetMovesAux(Align2v2Mode e2v2) {
    return e2v2 == Align2v2Mode::MainPosP1AuxL2 || e2v2 == Align2v2Mode::AuxL12L1 ||
           e2v2 == Align2v2Mode::AuxL12L2;  // 20261005 ZJH 返回是否搬辅助点
}

// 20261005 ZJH 新建一个「只拷 XY、角度为 0」的点（BV 补偿里每点都是 new CCoordPos，只写位置，K-05）
CoordPos makeZeroAnglePos(const Vec2& vPos) {
    CoordPos pos;        // 20261005 ZJH 缺省构造：角度、辅助点、辅助角度都是 0
    pos.vPos = vPos;     // 20261005 ZJH 只写主点位置
    return pos;          // 20261005 ZJH 返回
}

// 20261005 ZJH Mark 坐标系旋转（MarkCoordOffsetRotationObjectPlatformPos，BAT:29042-29175）：
//   中心 = 补偿用产品位置（位姿求不出时 BV 的 sc2Vector 缺省构造为 (0,0)，照抄），主点与 4 个辅助点都转
std::vector<CoordPos> markCoordRotate(const std::vector<CoordPos>& vecIn, const AlignLayout& layout, Align2v2Mode e2v2,
                                      int nCount, double dRotDeg) {
    Pose pose;  // 20261005 ZJH 补偿用产品位姿
    // 20261005 ZJH BV 不检查 GetProductPosAngle 的返回值；失败时 vProductPos 保持 (0,0)
    const bool bPoseOk = (offsetProductPose(vecIn, layout, e2v2, &pose) == AlignStatus::Ok);
    const Vec2 vCenter = bPoseOk ? Vec2{pose.dX, pose.dY} : Vec2{};  // 20261005 ZJH 旋转中心 c_p
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));  // 20261005 ZJH 预留
    // 20261005 ZJH 逐点绕 c_p 转 D
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];                    // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(rotateShiftDeg(src.vPos, dRotDeg, Vec2{}, vCenter));  // 20261005 ZJH 主点：p' = c + R(D)(p − c)
        // 20261005 ZJH 4 个辅助点同样绕 c_p 转
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);                         // 20261005 ZJH 下标
            pos.arrAux[uK] = rotateShiftDeg(src.arrAux[uK], dRotDeg, Vec2{}, vCenter);  // 20261005 ZJH 辅助点
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    return vecOut;  // 20261005 ZJH 返回旋转后的点（角度全 0）
}

// 20261005 ZJH Mark 坐标系平移（MarkCoordOffsetXYObjectPltfmPt，BAT:29178-29329）：
//   在（已旋转的）输入点上重算补偿用产品角 α'，每点沿 α' 平移 R(α')(dx, dy)。位姿求不出 → Singular（BV 角未初始化，【修】）
AlignStatus markCoordShift(const std::vector<CoordPos>& vecIn, const AlignLayout& layout, Align2v2Mode e2v2, int nCount,
                           const Vec2& vShift, std::vector<CoordPos>* pvecOut) {
    Pose pose;  // 20261005 ZJH 补偿用产品位姿（取角 α'）
    // 20261005 ZJH 位姿求不出：BV 用未初始化的 degProductAngle（UB），本库拒绝
    if (offsetProductPose(vecIn, layout, e2v2, &pose) != AlignStatus::Ok) {
        return AlignStatus::Singular;  // 20261005 ZJH 【修】
    }
    std::vector<CoordPos> vecOut;  // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));  // 20261005 ZJH 预留
    // 20261005 ZJH 逐点沿 α' 平移
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];                     // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(shiftAlongAngleDeg(src.vPos, pose.dDeg, vShift));  // 20261005 ZJH p'' = p' + R(α')(dx,dy)
        // 20261005 ZJH 4 个辅助点同样平移
        for (int k = 0; k < kAuxPointCount; ++k) {
            const std::size_t uK = static_cast<std::size_t>(k);                          // 20261005 ZJH 下标
            pos.arrAux[uK] = shiftAlongAngleDeg(src.arrAux[uK], pose.dDeg, vShift);     // 20261005 ZJH 辅助点
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    *pvecOut = vecOut;       // 20261005 ZJH 写出
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// 20261005 ZJH 平台坐标系旋转（PltfmCoordOffsetRotationObjectPltfmPt，BAT:31486-31555）：绕平台原点转 D，
// 辅助点只在方式 3/5/6 时转，否则留 0
std::vector<CoordPos> platformCoordRotate(const std::vector<CoordPos>& vecIn, Align2v2Mode e2v2, int nCount, double dRotDeg) {
    const bool bMoveAux = platformOffsetMovesAux(e2v2);  // 20261005 ZJH 是否搬辅助点
    std::vector<CoordPos> vecOut;                        // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));    // 20261005 ZJH 预留
    // 20261005 ZJH 逐点绕原点转 D
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];        // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(rotateDeg(src.vPos, dRotDeg));   // 20261005 ZJH 主点：p' = R(D)p
        // 20261005 ZJH 方式 3/5/6 才搬辅助点
        if (bMoveAux) {
            // 20261005 ZJH 4 个辅助点绕原点转
            for (int k = 0; k < kAuxPointCount; ++k) {
                const std::size_t uK = static_cast<std::size_t>(k);       // 20261005 ZJH 下标
                pos.arrAux[uK] = rotateDeg(src.arrAux[uK], dRotDeg);      // 20261005 ZJH 辅助点
            }
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    return vecOut;  // 20261005 ZJH 返回
}

// 20261005 ZJH 平台坐标系平移（PltfmCoordOffsetXYObjectPltfmPt，BAT:31558-31693）：直接加 (dx, dy)，辅助点规则同上
std::vector<CoordPos> platformCoordShift(const std::vector<CoordPos>& vecIn, Align2v2Mode e2v2, int nCount, const Vec2& vShift) {
    const bool bMoveAux = platformOffsetMovesAux(e2v2);  // 20261005 ZJH 是否搬辅助点
    std::vector<CoordPos> vecOut;                        // 20261005 ZJH 输出
    vecOut.reserve(static_cast<std::size_t>(nCount));    // 20261005 ZJH 预留
    // 20261005 ZJH 逐点平移
    for (int i = 0; i < nCount; ++i) {
        const CoordPos& src = vecIn[static_cast<std::size_t>(i)];   // 20261005 ZJH 源点
        CoordPos pos = makeZeroAnglePos(src.vPos + vShift);         // 20261005 ZJH 主点：p'' = p' + (dx, dy)
        // 20261005 ZJH 方式 3/5/6 才搬辅助点
        if (bMoveAux) {
            // 20261005 ZJH 4 个辅助点平移
            for (int k = 0; k < kAuxPointCount; ++k) {
                const std::size_t uK = static_cast<std::size_t>(k);   // 20261005 ZJH 下标
                pos.arrAux[uK] = src.arrAux[uK] + vShift;             // 20261005 ZJH 辅助点
            }
        }
        vecOut.push_back(pos);  // 20261005 ZJH 收集
    }
    return vecOut;  // 20261005 ZJH 返回
}

}  // namespace

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿号
// ---------------------------------------------------------------------------

int plcCodeToIndex(int nPlcCode) {
    return nPlcCode - 1;  // 20261005 ZJH 1 起编号转 0 起，PLC 写 0 得 −1
}

bool setCurOffsetIndex(int nNew, int nGroupCount, int* pnCur, MinusOneOffsetIndexRule eRule) {
    // 20261005 ZJH 输出指针校验
    if (pnCur == nullptr) {
        return false;  // 20261005 ZJH 无处可写
    }
    // 20261005 ZJH −1（PLC 写 0）：BV 因 int 与 size_t 比较而拒收（缺省【兼】）；修正开关按规格文字接受为零补偿
    if (nNew == -1) {
        // 20261005 ZJH 缺省复现 BV：拒收，号保持上一次的值
        if (eRule == MinusOneOffsetIndexRule::BvSizeTCompare) {
            return false;  // 20261005 ZJH 粘滞
        }
        *pnCur = -1;   // 20261005 ZJH 修正开关：接受 −1，offsetEntryAt(−1) 取零补偿
        return true;   // 20261005 ZJH 已接受
    }
    // 20261005 ZJH 其余负数与 ≥ 组数：拒收（AP:4364、4437）。组数 ≤ 0 时 BV 的 size()−1 下溢成 SIZE_MAX、任何号都接受，
    // 之后 .at() 越界抛异常——本库按 10 §4.1 第 1 条一律拒收（【修】）
    if (nNew < 0 || nNew >= nGroupCount) {
        return false;  // 20261005 ZJH 粘滞
    }
    *pnCur = nNew;  // 20261005 ZJH 接受新号
    return true;    // 20261005 ZJH 已接受
}

bool setCurTarFixOffsetIndex(int nNew, int nGroupCount, int* pnCur) {
    // 20261005 ZJH 输出指针校验
    if (pnCur == nullptr) {
        return false;  // 20261005 ZJH 无处可写
    }
    // 20261005 ZJH 只收 [0, 组数)：PLC 写 0（−1）与越界都拒收、保持旧号（AP:4378-4387）
    if (nNew < 0 || nNew >= nGroupCount) {
        return false;  // 20261005 ZJH 粘滞
    }
    *pnCur = nNew;  // 20261005 ZJH 接受新号
    return true;    // 20261005 ZJH 已接受
}

OffsetEntry offsetEntryAt(const std::vector<OffsetEntry>& vecGroups, int nIndex) {
    // 20261005 ZJH 号越界（含 −1）：BV 返回缺省构造的零补偿（AP:4346-4356）
    if (nIndex < 0 || static_cast<std::size_t>(nIndex) >= vecGroups.size()) {
        return OffsetEntry{};  // 20261005 ZJH 零补偿
    }
    return vecGroups[static_cast<std::size_t>(nIndex)];  // 20261005 ZJH 返回该组
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 合成
// ---------------------------------------------------------------------------

bool isOffsetCompensationNeeded(const OffsetEntry& cur, const OffsetEntry& base) {
    // 20261005 ZJH 六个分量任一 |·| > 1e-6（严格大于，等于 1e-6 不算）
    return std::fabs(base.dX) > kOffsetApplyEps || std::fabs(base.dY) > kOffsetApplyEps || std::fabs(base.dD) > kOffsetApplyEps ||
           std::fabs(cur.dX) > kOffsetApplyEps || std::fabs(cur.dY) > kOffsetApplyEps || std::fabs(cur.dD) > kOffsetApplyEps;
}

OffsetEntry composeOffset(const OffsetEntry& cur, const OffsetEntry& base, const OffsetEntry& bench, bool bUseBench,
                          const OffsetDirectionFlags& flags) {
    // 20261005 ZJH ① 取和：内部基准用基准补偿组，否则 当前组 + 基础补偿
    OffsetEntry sum = bUseBench ? bench : OffsetEntry{cur.dX + base.dX, cur.dY + base.dY, cur.dD + base.dD};
    // 20261005 ZJH ② 逐轴取反（先取反）
    if (flags.bReverseX) {
        sum.dX = -sum.dX;  // 20261005 ZJH X 取反
    }
    // 20261005 ZJH Y 取反
    if (flags.bReverseY) {
        sum.dY = -sum.dY;  // 20261005 ZJH Y 取反
    }
    // 20261005 ZJH D 取反
    if (flags.bReverseD) {
        sum.dD = -sum.dD;  // 20261005 ZJH D 取反
    }
    // 20261005 ZJH ③ X/Y 对调（后对调）
    if (flags.bSwapXY) {
        const double dTmp = sum.dX;  // 20261005 ZJH 暂存 X
        sum.dX = sum.dY;             // 20261005 ZJH X ← Y
        sum.dY = dTmp;               // 20261005 ZJH Y ← 原 X
    }
    return sum;  // 20261005 ZJH 返回合成后的补偿
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿用的产品位姿（K-03：独立实现，不调用 AlignSolve 的 alignProductPose）
// ---------------------------------------------------------------------------

AlignStatus offsetProductPose(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, Align2v2Mode e2v2, Pose* pPose) {
    // 20261005 ZJH 输出指针校验
    if (pPose == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nPairs = alignPairCount(layout);  // 20261005 ZJH 每侧点数
    // 20261005 ZJH 形态无效（GetProductPosAngle 的 switch default）
    if (nPairs <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 3v3 及以上用「1.1 倍边长取向规则」，归 P2
    if (nPairs >= 3) {
        return AlignStatus::NotSupported;  // 20261005 ZJH P2
    }
    // 20261005 ZJH 点数不足
    if (vecObject.size() < static_cast<std::size_t>(nPairs)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261005 ZJH 1v1：(P0, 0)（BAT:26957-26969）
    if (nPairs == 1) {
        *pPose = Pose{vecObject[0].vPos.dX, vecObject[0].vPos.dY, 0.0};  // 20261005 ZJH 写出
        return AlignStatus::Ok;                                           // 20261005 ZJH 成功
    }
    // 20261005 ZJH 2v2 方式值越界：BV switch default 返回 FALSE（BAT:27135-27141）
    if (!isOffset2v2ModeValid(e2v2)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 方式非法
    }
    const Vec2 vP0 = vecObject[0].vPos;                   // 20261005 ZJH 主点 P0
    const Vec2 vP1 = vecObject[1].vPos;                   // 20261005 ZJH 主点 P1
    const double dMainDeg = lineAngleDeg(vP0, vP1);       // 20261005 ZJH ∠(P0→P1)，不规范化
    const std::array<Vec2, kAuxPointCount>& arrAux0 = vecObject[0].arrAux;  // 20261005 ZJH 位置 1 的辅助点
    const std::array<Vec2, kAuxPointCount>& arrAux1 = vecObject[1].arrAux;  // 20261005 ZJH 位置 2 的辅助点
    // 20261005 ZJH 按方式取位置与角（02 §2.6.2 表）
    switch (e2v2) {
        case Align2v2Mode::MainPosCenter:
        case Align2v2Mode::AuxPosCenter:
        case Align2v2Mode::AuxPosVerticalCenter: {
            const Vec2 vMid = (vP0 + vP1) * 0.5;               // 20261005 ZJH 方式 0/7/8：中点
            *pPose = Pose{vMid.dX, vMid.dY, dMainDeg};          // 20261005 ZJH 角 = 主点连线角
            return AlignStatus::Ok;                             // 20261005 ZJH 成功
        }
        case Align2v2Mode::MainPosC1:
            *pPose = Pose{vP0.dX, vP0.dY, dMainDeg};  // 20261005 ZJH 方式 1：P0
            return AlignStatus::Ok;                    // 20261005 ZJH 成功
        case Align2v2Mode::MainPosC2:
            *pPose = Pose{vP1.dX, vP1.dY, dMainDeg};  // 20261005 ZJH 方式 2：P1
            return AlignStatus::Ok;                    // 20261005 ZJH 成功
        case Align2v2Mode::MainPosP1AuxL2:
            *pPose = Pose{vP0.dX, vP0.dY, lineAngleDeg(arrAux1[0], arrAux1[1])};  // 20261005 ZJH 方式 3：P0 + 位置 2 的边
            return AlignStatus::Ok;                                                // 20261005 ZJH 成功
        case Align2v2Mode::AuxL1MainPosP2:
            *pPose = Pose{vP1.dX, vP1.dY, lineAngleDeg(arrAux0[0], arrAux0[1])};  // 20261005 ZJH 方式 4：P1 + 位置 1 的边
            return AlignStatus::Ok;                                                // 20261005 ZJH 成功
        case Align2v2Mode::AuxL12L1:
        case Align2v2Mode::AuxL12L2: {
            Vec2 vCross;  // 20261005 ZJH 两条辅助边的交点
            // 20261005 ZJH 平行或退化：BV 返回 FALSE
            if (!intersectLines(arrAux0[0], arrAux0[1], arrAux1[0], arrAux1[1], &vCross)) {
                return AlignStatus::Singular;  // 20261005 ZJH 求交失败
            }
            // 20261005 ZJH 方式 5 取线 0 的角，方式 6 取线 1 的角
            const double dDeg = (e2v2 == Align2v2Mode::AuxL12L1) ? lineAngleDeg(arrAux0[0], arrAux0[1])
                                                                 : lineAngleDeg(arrAux1[0], arrAux1[1]);
            *pPose = Pose{vCross.dX, vCross.dY, dDeg};  // 20261005 ZJH 写出
            return AlignStatus::Ok;                      // 20261005 ZJH 成功
        }
    }
    return AlignStatus::InvalidArgument;  // 20261005 ZJH 走不到（前面已校验方式值），兜底
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 补偿应用
// ---------------------------------------------------------------------------

AlignStatus applyOffsetCompensation(const std::vector<CoordPos>& vecObject, const AlignLayout& layout, Align2v2Mode e2v2,
                                    const OffsetCompensationParam& param, std::vector<CoordPos>* pvecOut, bool* pbApplied) {
    // 20261005 ZJH 输出指针校验
    if (pvecOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    const int nCount = alignPairCount(layout);  // 20261005 ZJH 参与补偿的对象点数（分离时 N/2）
    // 20261005 ZJH 形态无效
    if (nCount <= 0) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 形态非法
    }
    // 20261005 ZJH 对象点不够：BV .at() 会抛异常
    if (vecObject.size() < static_cast<std::size_t>(nCount)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 点数不够
    }
    // 20261005 ZJH 原样输出用的前 nCount 个点（不补偿时角度保留）
    const std::vector<CoordPos> vecHead(vecObject.begin(), vecObject.begin() + nCount);
    // 20261005 ZJH 分支一：内部基准对位——不看坐标系类型，基准补偿任一分量非 0（精确比较）才按 Mark 坐标系补
    if (param.bInnerAlignBench) {
        const bool bBenchNonZero = (param.bench.dD != 0.0) || (param.bench.dX != 0.0) || (param.bench.dY != 0.0);  // 20261005 ZJH BAT:34287
        // 20261005 ZJH 基准补偿全 0：不补
        if (!bBenchNonZero) {
            *pvecOut = vecHead;  // 20261005 ZJH 原样
            // 20261005 ZJH 告知调用方没有补偿
            if (pbApplied != nullptr) {
                *pbApplied = false;  // 20261005 ZJH 未补偿
            }
            return AlignStatus::Ok;  // 20261005 ZJH 成功
        }
        const OffsetEntry benchSum = composeOffset(param.cur, param.base, param.bench, true, param.flags);  // 20261005 ZJH 基准量取反 / 对调
        const std::vector<CoordPos> vecRot = markCoordRotate(vecHead, layout, e2v2, nCount, benchSum.dD);   // 20261005 ZJH Mark 旋转
        std::vector<CoordPos> vecOut;  // 20261005 ZJH 平移结果
        // 20261005 ZJH Mark 平移（位姿求不出时失败）
        const AlignStatus eShift = markCoordShift(vecRot, layout, e2v2, nCount, Vec2{benchSum.dX, benchSum.dY}, &vecOut);
        // 20261005 ZJH 平移失败整体失败
        if (eShift != AlignStatus::Ok) {
            return eShift;  // 20261005 ZJH 透传
        }
        *pvecOut = vecOut;  // 20261005 ZJH 写出
        // 20261005 ZJH 告知调用方做了补偿
        if (pbApplied != nullptr) {
            *pbApplied = true;  // 20261005 ZJH 已补偿
        }
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    // 20261005 ZJH 分支二：常规对位。先判要不要补——六分量都 ≤ 1e-6 时 BV 根本不调总控，类型非法也不报错（BAT:34250-34262）
    if (!isOffsetCompensationNeeded(param.cur, param.base)) {
        *pvecOut = vecHead;  // 20261005 ZJH 原样（角度保留）
        // 20261005 ZJH 告知调用方没有补偿
        if (pbApplied != nullptr) {
            *pbApplied = false;  // 20261005 ZJH 未补偿
        }
        return AlignStatus::Ok;  // 20261005 ZJH 成功
    }
    const int nCoord = static_cast<int>(param.eCoord);  // 20261005 ZJH 类型整数值
    // 20261005 ZJH 对角类型 3/4 归 P2
    if (nCoord == 3 || nCoord == 4) {
        return AlignStatus::NotSupported;  // 20261005 ZJH P2
    }
    // 20261005 ZJH 0/1/2 之外的值：总控 default 返回 FALSE（对位报 −7）
    if (nCoord < 0 || nCoord > 2) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 类型非法
    }
    const OffsetEntry sum = composeOffset(param.cur, param.base, param.bench, false, param.flags);  // 20261005 ZJH 当前组 + 基础，取反后对调
    const Vec2 vShift{sum.dX, sum.dY};  // 20261005 ZJH 平移量 (dx, dy)
    std::vector<CoordPos> vecOut;       // 20261005 ZJH 输出
    // 20261005 ZJH 类型 1：平台坐标系——绕原点转、直接平移
    if (param.eCoord == OffsetCoordType::PlatformCoord) {
        const std::vector<CoordPos> vecRot = platformCoordRotate(vecHead, e2v2, nCount, sum.dD);  // 20261005 ZJH 旋转
        vecOut = platformCoordShift(vecRot, e2v2, nCount, vShift);                                // 20261005 ZJH 平移
    } else {
        // 20261005 ZJH 类型 0 与 2 都先做 Mark 坐标系旋转
        const std::vector<CoordPos> vecRot = markCoordRotate(vecHead, layout, e2v2, nCount, sum.dD);
        // 20261005 ZJH 类型 0：Mark 坐标系平移（沿转后产品角）
        if (param.eCoord == OffsetCoordType::MarkCoord) {
            const AlignStatus eShift = markCoordShift(vecRot, layout, e2v2, nCount, vShift, &vecOut);  // 20261005 ZJH 平移
            // 20261005 ZJH 位姿求不出：失败
            if (eShift != AlignStatus::Ok) {
                return eShift;  // 20261005 ZJH 透传
            }
        } else {
            vecOut = platformCoordShift(vecRot, e2v2, nCount, vShift);  // 20261005 ZJH 类型 2：平台坐标系平移
        }
    }
    *pvecOut = vecOut;  // 20261005 ZJH 写出
    // 20261005 ZJH 告知调用方做了补偿
    if (pbApplied != nullptr) {
        *pbApplied = true;  // 20261005 ZJH 已补偿
    }
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

AlignStatus validateOffsetCoordConfig(OffsetCoordType eCoord, const AlignLayout& layout) {
    const int nCoord = static_cast<int>(eCoord);  // 20261005 ZJH 类型整数值
    // 20261005 ZJH 0/1/2：P1 支持
    if (nCoord >= 0 && nCoord <= 2) {
        return AlignStatus::Ok;  // 20261005 ZJH 合法
    }
    // 20261005 ZJH 对角类型 3/4
    if (nCoord == 3 || nCoord == 4) {
        // 20261005 ZJH 3v3 组合在 BV 里数值不确定（X-03），配置期直接拒绝
        if (alignPairCount(layout) == 3) {
            return AlignStatus::InvalidArgument;  // 20261005 ZJH 拒绝该组合
        }
        return AlignStatus::NotSupported;  // 20261005 ZJH 其余组合归 P2
    }
    return AlignStatus::InvalidArgument;  // 20261005 ZJH 未知类型
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 对角夹角
// ---------------------------------------------------------------------------

AlignStatus diagonalAngleOffsetDeg(double dObjectL1, double dObjectW1, double dTargetL2, double dTargetW2, int nPosMode,
                                   double* pdOut) {
    // 20261005 ZJH 输出指针校验
    if (pdOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 参数非法
    }
    // 20261005 ZJH 模式只收 0/1（AB:288-291）
    if (nPosMode != 0 && nPosMode != 1) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 模式非法
    }
    // 20261005 ZJH 尺寸必须为正（AB:293-296）；NaN 也拒绝
    if (!(dObjectL1 > 0.0) || !(dObjectW1 > 0.0) || !(dTargetL2 > 0.0) || !(dTargetW2 > 0.0)) {
        return AlignStatus::InvalidArgument;  // 20261005 ZJH 尺寸非法
    }
    // 20261005 ZJH 模式 0 对角线方向 (L, W)，模式 1 方向 (−L, W)（终点减起点）
    const double dSignX = (nPosMode == 0) ? 1.0 : -1.0;          // 20261005 ZJH X 方向号
    const Vec2 vObjDir{dSignX * dObjectL1, dObjectW1};           // 20261005 ZJH 对象对角线方向
    const Vec2 vTarDir{dSignX * dTargetL2, dTargetW2};           // 20261005 ZJH 目标对角线方向
    // 20261005 ZJH sfAngleLine2Line 之后 BV 调了 SignedNormMod180() 却丢弃返回值（K-04）：这里同样不折叠
    *pdOut = angleBetweenDeg(vObjDir, vTarDir);
    return AlignStatus::Ok;  // 20261005 ZJH 成功
}

// ---------------------------------------------------------------------------
// 20261005 ZJH 目标补偿
// ---------------------------------------------------------------------------

std::vector<CoordPos> applyTargetOffsetToTargets(const std::vector<CoordPos>& vecTarget, bool bEnable, bool bInnerAlignBench,
                                                 double dOffsetX, double dOffsetY) {
    std::vector<CoordPos> vecOut = vecTarget;  // 20261005 ZJH 拷一份
    // 20261005 ZJH 未启用、内部基准、或补偿精确为 0：原样（BAT:33778-33781）
    if (!bEnable || bInnerAlignBench || (dOffsetX == 0.0 && dOffsetY == 0.0)) {
        return vecOut;  // 20261005 ZJH 原样
    }
    const Vec2 vShift{-dOffsetX, -dOffsetY};  // 20261005 ZJH CCoordPos::Offset(−dx, −dy)
    // 20261005 ZJH 全部目标点平移
    for (CoordPos& pos : vecOut) {
        pos.vPos = pos.vPos + vShift;  // 20261005 ZJH 主点
        // 20261005 ZJH 4 个辅助点同样平移（Offset 遍历全部辅助点）
        for (Vec2& vAux : pos.arrAux) {
            vAux = vAux + vShift;  // 20261005 ZJH 辅助点
        }
    }
    return vecOut;  // 20261005 ZJH 返回
}

Pose addTargetOffsetToDelta(const Pose& poseDelta, double dOffsetX, double dOffsetY, TargetOffsetSign eSign, const AxisSign& sign) {
    double dAddX = dOffsetX;  // 20261005 ZJH 实际叠加的 X
    double dAddY = dOffsetY;  // 20261005 ZJH 实际叠加的 Y
    // 20261005 ZJH FACO / FALG：按平台 X/Y 坐标类型取反（XVA:34721-34727、55552-55558），不做 XDPY 翻 Y
    if (eSign == TargetOffsetSign::AxisSigned) {
        dAddX = (sign.nX < 0) ? -dOffsetX : dOffsetX;  // 20261005 ZJH X 轴反向则取负
        dAddY = (sign.nY < 0) ? -dOffsetY : dOffsetY;  // 20261005 ZJH Y 轴反向则取负
    }
    return Pose{poseDelta.dX + dAddX, poseDelta.dY + dAddY, poseDelta.dDeg};  // 20261005 ZJH 角度不动
}

Axis3 addTargetOffsetToAbsolute(const Axis3& axisAbs, double dOffsetX, double dOffsetY, const AxisSign& sign, PlatformType eType) {
    const double dAddX = (sign.nX < 0) ? -dOffsetX : dOffsetX;  // 20261005 ZJH X 轴反向则取负（XVA:63849-63852）
    double dAddY = (sign.nY < 0) ? -dOffsetY : dOffsetY;  // 20261005 ZJH Y 轴反向则取负
    // 20261005 ZJH XDPY / XDPY1 的输出 Y 再翻一次（XVA:63855-63858）
    if (eType == PlatformType::XDPY || eType == PlatformType::XDPY1) {
        dAddY = -dAddY;  // 20261005 ZJH 翻 Y
    }
    return Axis3{axisAbs.dX + dAddX, axisAbs.dY + dAddY, axisAbs.dD};  // 20261005 ZJH 角度不动
}

}  // namespace quartz::align
