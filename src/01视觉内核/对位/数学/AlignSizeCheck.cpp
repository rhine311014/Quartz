// 20261006 ZJH BetterVision 对位复刻 P2-2b：尺寸复核纯数学的实现（接口与规格说明见 AlignSizeCheck.h）
#include "AlignSizeCheck.h"
#include "AlignAngle.h"   // distance、lineAngleDeg、signedNormDeg
#include <cmath>          // std::fabs

namespace quartz::align {

namespace {

// 20261006 ZJH 4 点（左上、右上、左下、右下）的四条边：[|ab|, |cd|, |ac|, |bd|]（C:465-470 的 dDis[0..3]）
void edgesOfFour(const Vec2& a, const Vec2& b, const Vec2& c, const Vec2& d, SizeCheckEdges* pOut) {
    pOut->nCount = 4;                      // 20261006 ZJH 四条边
    pOut->arrValue[0] = distance(a, b);    // 20261006 ZJH 上边 01
    pOut->arrValue[1] = distance(c, d);    // 20261006 ZJH 下边 23
    pOut->arrValue[2] = distance(a, c);    // 20261006 ZJH 左边 02
    pOut->arrValue[3] = distance(b, d);    // 20261006 ZJH 右边 13
}

}  // namespace

// 20261031 ZJH 按本侧点数算尺寸复核要比的各条边长，点数不在支持表时返回假
bool sizeCheckEdges(const std::vector<Vec2>& vecPts, bool bSeparate, int nCirclePos, SizeCheckEdges* pOut) {
    // 20261006 ZJH 输出为空：无处写
    if (pOut == nullptr) {
        return false;  // 20261031 ZJH 输出指针为空，返回失败
    }
    SizeCheckEdges e;                          // 20261006 ZJH 结果（多余项保持 0，BV 把 NewDis 的多余项写 0）
    const std::size_t n = vecPts.size();         // 20261006 ZJH 本侧点数
    // 20261006 ZJH 2 点：一条边 |01|（C:131 case 2）
    if (n == 2) {
        e.nCount = 1;  // 20261031 ZJH 一条边
        e.arrValue[0] = distance(vecPts[0], vecPts[1]);  // 20261031 ZJH 两点距离
    } else if (n == 3) {  // 20261031 ZJH 点数为 3
        // 20261006 ZJH 3 点：[|01|, |02|, |12|]（C:266-268）
        e.nCount = 3;
        e.arrValue[0] = distance(vecPts[0], vecPts[1]);  // 20261031 ZJH 边 01
        e.arrValue[1] = distance(vecPts[0], vecPts[2]);  // 20261031 ZJH 边 02
        e.arrValue[2] = distance(vecPts[1], vecPts[2]);  // 20261031 ZJH 边 12
    } else if (n == 4) {  // 20261031 ZJH 点数为 4
        // 20261006 ZJH 4 点：矩形四边
        edgesOfFour(vecPts[0], vecPts[1], vecPts[2], vecPts[3], &e);
    } else if (n == 5) {  // 20261031 ZJH 点数为 5
        // 20261006 ZJH 5 点：不分离（N = 5）只用前 4 点；分离（N = 10，每侧 5 点）去掉圆位置后按原序排成矩形（C:2012-2324）
        if (!bSeparate) {
            edgesOfFour(vecPts[0], vecPts[1], vecPts[2], vecPts[3], &e);  // 20261031 ZJH 取前 4 点的四条边
        } else {  // 20261031 ZJH 分离的情形
            // 20261006 ZJH 圆位置不在 0..4：BV 的 switch(nPos) 没有这一分支，什么都不写——按不支持
            if (nCirclePos < 0 || nCirclePos > 4) {
                return false;            // 20261031 ZJH 圆位置非法，按不支持
            }
            std::vector<Vec2> vecRect;   // 20261006 ZJH 去掉圆之后的 4 点（保持原序）
            // 20261031 ZJH 遍历 5 个点，跳过圆位置收集其余 4 点
            for (std::size_t i = 0; i < n; ++i) {
                // 20261006 ZJH 跳过圆位置
                if (static_cast<int>(i) != nCirclePos) {
                    vecRect.push_back(vecPts[i]);  // 20261031 ZJH 保持原序收集
                }
            }
            edgesOfFour(vecRect[0], vecRect[1], vecRect[2], vecRect[3], &e);  // 20261031 ZJH 剩余 4 点按矩形取四边
        }
    } else {            // 20261031 ZJH 点数不在 2 到 5 之间
        return false;   // 20261006 ZJH 其它点数：不在支持表（K-24 视为通过）
    }
    *pOut = e;     // 20261006 ZJH 写出
    return true;   // 20261006 ZJH 算出了
}

// 20261031 ZJH 逐项比测量边长与标准值，差的绝对值都不超过阈值才算通过
bool sizeCheckPass(const SizeCheckEdges& meas, const std::array<double, kSizeCheckMaxEdges>& arrStd, double dThr, int nOnlyEdge,
                   std::array<bool, kSizeCheckMaxEdges>* pEach) {
    std::array<bool, kSizeCheckMaxEdges> arrEach{};   // 20261006 ZJH 逐项结果
    arrEach.fill(true);                               // 20261006 ZJH 没判的项算通过
    bool bAll = true;                                 // 20261006 ZJH 总结果
    const int nCount = (meas.nCount < kSizeCheckMaxEdges) ? meas.nCount : kSizeCheckMaxEdges;   // 20261006 ZJH 有效项数（防御越界）
    // 20261006 ZJH 逐项判（含等号，所有边共用一个阈值，C:222）
    for (int i = 0; i < nCount; ++i) {
        // 20261006 ZJH 局部检查：只判指定的那一项（位置码 19 / 20，C:559-645）
        if (nOnlyEdge >= 0 && i != nOnlyEdge) {
            continue;
        }
        const std::size_t u = static_cast<std::size_t>(i);   // 20261006 ZJH 下标
        arrEach[u] = (std::fabs(meas.arrValue[u] - arrStd[u]) <= dThr);   // 20261006 ZJH |d − Std| ≤ Thr；NaN 比较为假 → 判超差
        bAll = bAll && arrEach[u];                                        // 20261006 ZJH 汇总
    }
    // 20261006 ZJH 输出逐项结果（可空）
    if (pEach != nullptr) {
        *pEach = arrEach;  // 20261031 ZJH 写出逐项结果
    }
    return bAll;   // 20261006 ZJH 全部在阈值内
}

// 20261031 ZJH 算 4 点矩形四个角的夹角差，用于角度复核
bool sizeCheckAngles(const std::vector<Vec2>& vecPts, SizeCheckEdges* pOut) {
    // 20261006 ZJH 只支持 4 点（C:4746 case 4 不分离、case 8 分离）；输出为空也按不支持
    if (vecPts.size() != 4 || pOut == nullptr) {
        return false;  // 20261031 ZJH 不支持
    }
    // 20261006 ZJH 四条边的方向角（C:4769-4772）：∠(P1−P0)、∠(P3−P1)、∠(P3−P2)、∠(P2−P0)
    const double a0 = lineAngleDeg(vecPts[0], vecPts[1]);   // 20261006 ZJH 上边 01
    const double a1 = lineAngleDeg(vecPts[1], vecPts[3]);   // 20261006 ZJH 右边 13
    const double a2 = lineAngleDeg(vecPts[2], vecPts[3]);   // 20261006 ZJH 下边 23
    const double a3 = lineAngleDeg(vecPts[0], vecPts[2]);   // 20261006 ZJH 左边 02
    SizeCheckEdges e;                                       // 20261006 ZJH 结果
    e.nCount = 4;                                           // 20261006 ZJH 四个夹角差
    e.arrValue[0] = signedNormDeg(a0 - a1);                 // 20261006 ZJH 01−13（C:4774 SignedNorm）
    e.arrValue[1] = signedNormDeg(a1 - a2);                 // 20261006 ZJH 13−32
    e.arrValue[2] = signedNormDeg(a2 - a3);                 // 20261006 ZJH 32−20
    e.arrValue[3] = signedNormDeg(a3 - a0);                 // 20261006 ZJH 20−01
    *pOut = e;     // 20261006 ZJH 写出
    return true;   // 20261006 ZJH 算出了
}

// 20261031 ZJH 两点连线的方向角，规范到正负 180 度
double sizeCheckTwoPosAngle(const Vec2& p0, const Vec2& p1) {
    return signedNormDeg(lineAngleDeg(p0, p1));   // 20261006 ZJH ∠(P1 − P0) 规范到 [−180,180)（C:6382-6383）
}

}  // namespace quartz::align
