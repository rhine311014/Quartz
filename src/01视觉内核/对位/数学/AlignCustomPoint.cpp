// 20261006 ZJH BetterVision 对位复刻 P2-1：自选点对位的实现（接口说明见 AlignCustomPoint.h）
#include "AlignCustomPoint.h"
#include "AlignAngle.h"  // lineAngleDeg、signedNormDeg
#include "AlignSolve.h"  // restructPoints、AlignLayout（两点重构与 2v2 方式 8 同一套几何）
#include <algorithm>     // std::find
#include <cstddef>       // std::size_t
#include <cstdint>       // std::int64_t、std::uint64_t：掩码（启用数 ≤ 10 时线段数 ≤ 45，掩码要 64 位）

namespace quartz::align {

namespace {

inline constexpr int kComboMaxPoints = 5;  // 20261006 ZJH 组合框编码的启用数上限：勾选框数 = 分离 ? N/2 : N，自选点只在 4v4 / 5v5

// 20261006 ZJH 掩码 nMask 中为 1 的位序号（升序；BV 的「nMask << i 与 (it+1) 相与」循环）
std::vector<int> bitsOf(std::uint64_t uMask, int nBits) {
    std::vector<int> vecBits;  // 20261006 ZJH 结果
    // 20261006 ZJH 逐位检查 0..nBits−1
    for (int i = 0; i < nBits; ++i) {
        // 20261006 ZJH 第 i 位为 1 则收集
        if (((uMask >> static_cast<unsigned>(i)) & 1u) != 0u) {
            vecBits.push_back(i);  // 20261006 ZJH 收集位序号
        }
    }
    return vecBits;  // 20261006 ZJH 返回
}

// 20261006 ZJH 线段表：按掩码 1..2^n−1 递增、取恰有两位为 1 的组合（结果是「第几个启用点」的序号对）
std::vector<std::array<int, 2>> linePairs(int nPoints) {
    std::vector<std::array<int, 2>> vecLines;                               // 20261006 ZJH 结果
    const std::uint64_t uCount = (std::uint64_t{1} << static_cast<unsigned>(nPoints)) - 1u;  // 20261006 ZJH 掩码个数 2^n − 1
    // 20261006 ZJH 掩码从 1 递增（BV 的 it+1）
    for (std::uint64_t uMask = 1; uMask <= uCount; ++uMask) {
        const std::vector<int> vecBits = bitsOf(uMask, nPoints);  // 20261006 ZJH 该掩码选中的点
        // 20261006 ZJH 恰两位：一条线段
        if (vecBits.size() == 2u) {
            vecLines.push_back({vecBits[0], vecBits[1]});  // 20261006 ZJH 低位在前
        }
    }
    return vecLines;  // 20261006 ZJH 返回 n(n−1)/2 条
}

// 20261006 ZJH 界面「不追加垂直中心」的排除对（DlgAlignCenterSet.cpp:452-466）：对 nCalPos 取模后同时含 a 与 b
bool containsPair(const std::vector<int>& vecMod, int nA, int nB) {
    const bool bHasA = std::find(vecMod.begin(), vecMod.end(), nA) != vecMod.end();  // 20261006 ZJH 含 a
    const bool bHasB = std::find(vecMod.begin(), vecMod.end(), nB) != vecMod.end();  // 20261006 ZJH 含 b
    return bHasA && bHasB;                                                           // 20261006 ZJH 返回是否同时含
}

}  // namespace

// 20261031 ZJH 生成自选点组合框编码：位置表、线段表、角度表与是否追加垂直中心，全部成功才写出
AlignStatus customAlignCombo(const std::vector<int>& vecPosIndex, int nMarkNum, bool bSeparate, CustomAlignCombo* pOut) {
    // 20261006 ZJH 输出指针校验
    if (pOut == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    const int nPoints = static_cast<int>(vecPosIndex.size());  // 20261006 ZJH 启用数 n
    // 20261006 ZJH n<2：BV 两个下拉为空、存 −1；n>5：勾选框数不可能超过 5（4v4 / 5v5）
    if (nPoints < 2 || nPoints > kComboMaxPoints) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 启用数非法
    }
    // 20261006 ZJH 下标在 0..kMaxPosNum−1 且严格升序（界面按勾选框顺序收集）
    for (int i = 0; i < nPoints; ++i) {
        const int nIdx = vecPosIndex[static_cast<std::size_t>(i)];  // 20261006 ZJH 第 i 个启用下标
        // 20261006 ZJH 越界
        if (nIdx < 0 || nIdx >= kMaxPosNum) {
            return AlignStatus::InvalidArgument;  // 20261006 ZJH 下标非法
        }
        // 20261006 ZJH 非升序或重复
        if (i > 0 && nIdx <= vecPosIndex[static_cast<std::size_t>(i - 1)]) {
            return AlignStatus::InvalidArgument;  // 20261006 ZJH 顺序非法
        }
    }
    const int nCalPos = bSeparate ? nMarkNum / 2 : nMarkNum;  // 20261006 ZJH 取模基数：分离为每侧位置数
    // 20261006 ZJH 取模基数非正：形态无效
    if (nCalPos < 1) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 形态非法
    }
    CustomAlignCombo combo;  // 20261006 ZJH 局部结果，全部成功才写出
    const std::uint64_t uCenterCount = (std::uint64_t{1} << static_cast<unsigned>(nPoints)) - 1u;  // 20261006 ZJH 位置表项数 2^n − 1
    // 20261006 ZJH 位置表：第 k−1 项 = 掩码 k 选中的点
    for (std::uint64_t uMask = 1; uMask <= uCenterCount; ++uMask) {
        std::vector<int> vecMembers;  // 20261006 ZJH 该项的位置下标
        // 20261006 ZJH 掩码位序号换成启用表原下标
        for (int nBit : bitsOf(uMask, nPoints)) {
            vecMembers.push_back(vecPosIndex[static_cast<std::size_t>(nBit)]);  // 20261006 ZJH 原下标
        }
        combo.vecCenterMembers.push_back(vecMembers);  // 20261006 ZJH 收集
    }
    // 20261006 ZJH 线段表：恰两位的掩码，换成原下标
    for (const std::array<int, 2>& arrPair : linePairs(nPoints)) {
        // 20261031 ZJH 线段两端的「第几个启用点」换回原位置下标后收集
        combo.vecLines.push_back({vecPosIndex[static_cast<std::size_t>(arrPair[0])], vecPosIndex[static_cast<std::size_t>(arrPair[1])]});
    }
    const int nLines = static_cast<int>(combo.vecLines.size());                                     // 20261006 ZJH 线段数 m（n≤5 时 ≤10）
    const std::uint64_t uAngleCount = (std::uint64_t{1} << static_cast<unsigned>(nLines)) - 1u;  // 20261006 ZJH 角度表项数 2^m − 1
    // 20261006 ZJH 角度表：第 j−1 项 = 掩码 j 选中的线段序号
    for (std::uint64_t uMask = 1; uMask <= uAngleCount; ++uMask) {
        combo.vecAngleMembers.push_back(bitsOf(uMask, nLines));  // 20261006 ZJH 收集线段序号
    }
    // 20261006 ZJH 垂直中心：n=2 且两点下标对 nCalPos 取模后不落在排除对里才追加
    std::vector<int> vecMod;  // 20261006 ZJH 取模后的下标
    // 20261006 ZJH 逐个取模
    for (int nIdx : vecPosIndex) {
        vecMod.push_back(nIdx % nCalPos);  // 20261006 ZJH 取模
    }
    // 20261031 ZJH 两点取模后落在任一排除对里，就不追加垂直中心
    const bool bExcluded = containsPair(vecMod, 0, 3) || containsPair(vecMod, 0, 4) || containsPair(vecMod, 1, 2) ||
                           containsPair(vecMod, 1, 4);  // 20261006 ZJH 四个排除对
    combo.bVerticalAppended = (nPoints == 2) && !bExcluded;  // 20261006 ZJH 是否追加
    *pOut = combo;                                           // 20261006 ZJH 写出
    return AlignStatus::Ok;                                  // 20261006 ZJH 成功
}

// 20261031 ZJH 收集某一侧（目标或对象）勾选启用的位置下标，升序返回
std::vector<int> customEnabledIndices(const AlignPosSet& set, bool bTargetSide) {
    const std::array<bool, kMaxPosNum>& arrEnable = bTargetSide ? set.arrEnableTarget : set.arrEnableObject;  // 20261006 ZJH 该侧启用表
    std::vector<int> vecIdx;  // 20261006 ZJH 结果
    // 20261006 ZJH 遍历 0..MAXPOSNUM−1（BAT:42051-42067）
    for (int i = 0; i < kMaxPosNum; ++i) {
        // 20261006 ZJH 启用的收集
        if (arrEnable[static_cast<std::size_t>(i)]) {
            vecIdx.push_back(i);  // 20261006 ZJH 收集下标
        }
    }
    return vecIdx;  // 20261006 ZJH 返回升序下标
}

// 20261031 ZJH 两点按 2v2 方式 8 重构后取中点与连线角，作为自选点的追加位姿
AlignStatus customPairRestruct(const CoordPos& pos0, const CoordPos& pos1, Pose* pPose) {
    // 20261006 ZJH 输出指针校验
    if (pPose == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    std::vector<CoordPos> vecPair = {pos0, pos1};  // 20261006 ZJH 两点副本（BV 也是在临时容器里改写，不动原点）
    AlignSolveParam param;                         // 20261006 ZJH 借 2v2 方式 8 的重构：几何逐条一致（BAT:42286-42369 对照 20054-20217）
    param.e2v2 = Align2v2Mode::AuxPosVerticalCenter;  // 20261031 ZJH 方式 8：辅助位置垂直中心
    // 20261006 ZJH 2v2 方式 8 的重构恒成功（交点求不出保持原值），这里不会失败
    if (restructPoints(&vecPair, AlignLayout{2, false}, param) != AlignStatus::Ok) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 走不到，兜底
    }
    const Vec2 vMid = (vecPair[0].vPos + vecPair[1].vPos) * 0.5;                     // 20261006 ZJH 重构后中点
    *pPose = Pose{vMid.dX, vMid.dY, lineAngleDeg(vecPair[0].vPos, vecPair[1].vPos)};  // 20261006 ZJH 角 = scLine::GetRotation，不规范化
    return AlignStatus::Ok;                                                           // 20261006 ZJH BV 恒返回 TRUE
}

// 20261031 ZJH 按自选点设置的位置下标与角度下标，算出该侧的中心与角度
AlignStatus customCenterAndAngle(const std::vector<CoordPos>& vecPoints, const AlignPosSet& set, bool bTargetSide, Pose* pPose) {
    // 20261006 ZJH 输出指针校验
    if (pPose == nullptr) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH 无处可写
    }
    const std::vector<int> vecIdx = customEnabledIndices(set, bTargetSide);  // 20261006 ZJH 启用下标
    const int nPoints = static_cast<int>(vecIdx.size());                     // 20261006 ZJH 启用数 n
    // 20261006 ZJH 至少 2 个、不多于点数（BAT:42085）
    if (nPoints < 2 || static_cast<std::size_t>(nPoints) > vecPoints.size()) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH BV 返回 FALSE
    }
    // 20261006 ZJH 启用下标必须落在点列内（BAT:42094-42102）
    for (int nIdx : vecIdx) {
        // 20261006 ZJH 下标越界
        if (static_cast<std::size_t>(nIdx) >= vecPoints.size()) {
            return AlignStatus::InvalidArgument;  // 20261006 ZJH BV 返回 FALSE
        }
    }
    const std::int64_t nCenterCount = (std::int64_t{1} << nPoints) - 1;  // 20261006 ZJH 位置表项数（不含追加项）
    const int nPosSel = bTargetSide ? set.nTargetPos : set.nObjectPos;   // 20261006 ZJH 位置下标
    // 20261006 ZJH K-14：位置下标在追加重构点之前检查（BAT:42147），重构中心永远选不到
    if (nPosSel < 0 || static_cast<std::int64_t>(nPosSel) >= nCenterCount) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH BV 返回 FALSE
    }
    // 20261006 ZJH 中点：掩码 nPosSel+1 选中的点，按位序累加再除个数（BAT:42128-42133）
    const std::vector<int> vecCenterBits = bitsOf(static_cast<std::uint64_t>(nPosSel) + 1u, nPoints);
    Vec2 vSum;  // 20261006 ZJH 累加和
    // 20261006 ZJH 逐个累加（按位序，与 BV 浮点累加顺序一致）
    for (int nBit : vecCenterBits) {
        vSum = vSum + vecPoints[static_cast<std::size_t>(vecIdx[static_cast<std::size_t>(nBit)])].vPos;  // 20261006 ZJH 累加主点
    }
    const Vec2 vCenter = vSum * (1.0 / static_cast<double>(vecCenterBits.size()));  // 20261006 ZJH 平均（选中数 ≥1）
    const std::vector<std::array<int, 2>> vecLines = linePairs(nPoints);             // 20261006 ZJH 线段表（启用序号对）
    const int nLines = static_cast<int>(vecLines.size());                            // 20261006 ZJH 线段数 m ≤ 45
    const std::int64_t nAngleBase = (std::int64_t{1} << nLines) - 1;                 // 20261006 ZJH 角度表项数（不含追加项）
    const std::int64_t nAngleCount = nAngleBase + (nPoints == 2 ? 1 : 0);            // 20261006 ZJH n=2 时追加重构角（BAT:42221-42235）
    const int nAngleSel = bTargetSide ? set.nTargetAngle : set.nObjectAngle;         // 20261006 ZJH 角度下标
    // 20261006 ZJH 角度下标在追加之后检查（BAT:42247）
    if (nAngleSel < 0 || static_cast<std::int64_t>(nAngleSel) >= nAngleCount) {
        return AlignStatus::InvalidArgument;  // 20261006 ZJH BV 返回 FALSE
    }
    double dAngle = 0.0;  // 20261006 ZJH 所选角（度，规范化前）
    // 20261006 ZJH 落在基本表内：所选各线 SN(∠) 的算术平均（BAT:42191-42218，无周期处理）
    if (static_cast<std::int64_t>(nAngleSel) < nAngleBase) {
        const std::vector<int> vecLineBits = bitsOf(static_cast<std::uint64_t>(nAngleSel) + 1u, nLines);  // 20261006 ZJH 选中的线段序号
        double dSum = 0.0;  // 20261006 ZJH 角度和
        // 20261006 ZJH 逐条线累加 SN 后的角
        for (int nLine : vecLineBits) {
            const std::array<int, 2>& arrLine = vecLines[static_cast<std::size_t>(nLine)];                   // 20261006 ZJH 线段两端（启用序号）
            const Vec2 vA = vecPoints[static_cast<std::size_t>(vecIdx[static_cast<std::size_t>(arrLine[0])])].vPos;  // 20261006 ZJH 起点
            const Vec2 vB = vecPoints[static_cast<std::size_t>(vecIdx[static_cast<std::size_t>(arrLine[1])])].vPos;  // 20261006 ZJH 终点
            dSum += signedNormDeg(lineAngleDeg(vA, vB));  // 20261006 ZJH GetRotation().SignedNorm() 再转度
        }
        dAngle = dSum / static_cast<double>(vecLineBits.size());  // 20261006 ZJH 算术平均（选中数 ≥1）
    } else {          // 20261031 ZJH 角度下标落在追加项上：用两点重构角
        // 20261006 ZJH 追加项：两个启用点的两点重构角（n=2 才有这一项）
        Pose poseRe;  // 20261006 ZJH 重构结果
        // 20261006 ZJH 重构恒成功（只在输出空时失败，这里不空）
        if (customPairRestruct(vecPoints[static_cast<std::size_t>(vecIdx[0])], vecPoints[static_cast<std::size_t>(vecIdx[1])], &poseRe) !=
            AlignStatus::Ok) {
            return AlignStatus::InvalidArgument;  // 20261006 ZJH 走不到，兜底
        }
        dAngle = poseRe.dDeg;  // 20261006 ZJH 重构连线角
    }
    *pPose = Pose{vCenter.dX, vCenter.dY, signedNormDeg(dAngle)};  // 20261006 ZJH 最终角 SN（BAT:42254）
    return AlignStatus::Ok;                                         // 20261006 ZJH 成功
}

}  // namespace quartz::align
