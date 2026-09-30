#pragma once
// 20260930 ZJH P8a（设计 docs/superpowers/specs/2026-09-30-quartz-p8-m6e-design.md 裁定 P8-a）：沿一条线或一段圆弧均匀布 N 个卡尺的几何与量测——
// 卡尺阵列（26）与趋势边缘（47）共用。原样搬自卡尺阵列（M6b，A-15），注释一并搬来；header-only、全部 inline（同 ToolHelpers.h：各插件 DLL 各内联一份，不进导出表）。
#include "BaseTransform.h"
#include "Overlay.h"
#include <HalconCpp.h>
#include <QPointF>
#include <QString>
#include <QVector>
#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace quartz::tools {

// 20260913 ZJH 一个卡尺的位姿：中心 + 方向角。方向角就是**量测方向**（垂直于路径），
// 与 HMeasure rect2 的 Phi 同义——rect2 的 Length1 沿 Phi，而 measure_pairs/measure_pos 正是沿 Length1 扫
struct CaliperPose {
    double dRow = 0.0, dCol = 0.0, dPhi = 0.0;
};

// 20260930 ZJH 路径描述（参考图坐标，跟随基准）：直线的两端点，或圆弧的圆心 / 半径 / 起止角（度）；卡尺个数与半长 / 半宽
struct CaliperPathSpec {
    bool   bLine = true;                                                   // true = 直线路径，false = 圆弧路径
    double dLineRow1 = 0.0, dLineCol1 = 0.0, dLineRow2 = 0.0, dLineCol2 = 0.0;   // 直线两端点
    double dArcRow = 0.0, dArcCol = 0.0, dArcRadius = 0.0;                 // 圆心、半径
    double dArcStartDeg = 0.0, dArcEndDeg = 360.0;                         // 起止角（度，行向下为正）
    int    nCount = 10;                                                    // 卡尺个数（≥ 2）
    double dLen1 = 30.0;                                                   // 沿量测方向（垂直路径）的搜索半长
    double dLen2 = 5.0;                                                    // 沿路径方向的半宽（每个卡尺"多厚"）
};

// 20260930 ZJH 过完基准系的路径：N 个卡尺位姿、各自在路径上的位置参数、缩放后的半长 / 半宽、路径叠加
struct CaliperPath {
    std::vector<CaliperPose> vecPose;       // N 个卡尺的位姿（当前图坐标）
    std::vector<double> vecT;               // 位置参数：直线 = 离起点的距离（px，当前图）；圆弧 = 角度（弧度，已加基准旋转）
    double dLen1 = 0.0, dLen2 = 0.0;        // 跟着基准尺度缩放后的半长 / 半宽
    QVector<abi::OverlayItem> ovPath;       // 路径本身的叠加（直线一段，圆弧 64 段折线）
    bool bDegenerate = false;               // 直线路径经基准变换后退化成一点（基准矩阵奇异）
};

// 20260913 ZJH 按路径算出 N 个卡尺的位姿（已过基准系）。几何约定：
//   · 直线路径把**两个端点**各自过基准系，再从变换后的两点算方向——这比「变换中心 + 方向角另外加基准旋转」更直接，也天然把基准的尺度算了进去；
//     第一个卡尺落在起点、最后一个落在终点；
//   · 圆弧路径圆心过基准系、半径按基准尺度缩放、角度加基准旋转。角 θ 处的点是 (cr − R·sinθ, cc + R·cosθ)，而**径向向外**的方向恰好是 (−sinθ, cosθ)——
//     正是 rect2 的 Phi=θ 所对应的方向，所以圆弧上每个卡尺的 Phi 直接取该点的角度；整圈时步长按 N 分（而不是 N−1），否则首尾两个卡尺落在同一处
inline CaliperPath placeCaliperPath(const CaliperPathSpec& s, const HalconCpp::HHomMat2D& hoBase) {
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kDegToRad = kPi / 180.0;
    CaliperPath out;
    const int nCount = s.nCount;
    out.vecPose.reserve(static_cast<std::size_t>(nCount));
    out.vecT.reserve(static_cast<std::size_t>(nCount));
    double dLen1 = s.dLen1, dLen2 = s.dLen2;
    if (s.bLine) {
        const abi::BasePoint p1 = abi::transformBasePoint(hoBase, s.dLineRow1, s.dLineCol1);
        const abi::BasePoint p2 = abi::transformBasePoint(hoBase, s.dLineRow2, s.dLineCol2);
        const double dDR = p2.dRow - p1.dRow, dDC = p2.dCol - p1.dCol;
        const double dLen = std::hypot(dDR, dDC);
        if (!(dLen > 1e-9)) {   // 参数层已拦住「参考系里两端点重合」，走到这里只可能是基准把路径压成了一点（退化矩阵）
            out.bDegenerate = true;
            return out;
        }
        const double dUR = dDR / dLen, dUC = dDC / dLen;   // 沿路径的单位向量
        // 量测方向 = 垂直路径 = (−u_col, u_row)。HMeasure rect2 的 Phi 满足「方向 = (−sinφ, cosφ)」，
        // 所以 sinφ = u_col、cosφ = u_row ⇒ φ = atan2(u_col, u_row)
        const double dPhi = std::atan2(dUC, dUR);
        for (int i = 0; i < nCount; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(nCount - 1);   // 首尾各占一个
            CaliperPose ps;
            ps.dRow = p1.dRow + t * dDR;
            ps.dCol = p1.dCol + t * dDC;
            ps.dPhi = dPhi;
            out.vecPose.push_back(ps);
            out.vecT.push_back(t * dLen);
        }
        // 半长/半宽跟着基准的尺度走：参考系里量测方向的角度就是「参考路径的垂线」，
        // 用它去问 lengthScaleOfBase（与八个带 ROI 的算子 A1-T4 同一条约定）
        const double dRefDR = s.dLineRow2 - s.dLineRow1;
        const double dRefDC = s.dLineCol2 - s.dLineCol1;
        const double dRefLen = std::hypot(dRefDR, dRefDC);
        const double dRefPhi = std::atan2(dRefDC / dRefLen, dRefDR / dRefLen);
        const abi::BaseLengthScale sc = abi::lengthScaleOfBase(hoBase, dRefPhi);
        dLen1 *= sc.dAlongLen1;
        dLen2 *= sc.dAlongLen2;
        abi::OverlayItem seg; seg.kind = abi::OverlayKind::Polyline; seg.color = abi::OverlayColor::Info;
        seg.pts = {QPointF(p1.dCol, p1.dRow), QPointF(p2.dCol, p2.dRow)};
        out.ovPath.push_back(seg);
    } else {
        const abi::BasePoint c = abi::transformBasePoint(hoBase, s.dArcRow, s.dArcCol);
        const double dScale = abi::radiusScaleOfBase(hoBase);
        const double dR = s.dArcRadius * dScale;
        const double dRot = abi::rotationOfBase(hoBase);
        const double dA0 = s.dArcStartDeg * kDegToRad + dRot;
        const double dSpanDeg = s.dArcEndDeg - s.dArcStartDeg;
        const bool bFullCircle = std::abs(std::abs(dSpanDeg) - 360.0) < 1e-6;
        const double dStep = (bFullCircle ? dSpanDeg / nCount : dSpanDeg / (nCount - 1)) * kDegToRad;
        for (int i = 0; i < nCount; ++i) {
            const double dTheta = dA0 + dStep * i;
            CaliperPose ps;
            ps.dRow = c.dRow - dR * std::sin(dTheta);
            ps.dCol = c.dCol + dR * std::cos(dTheta);
            ps.dPhi = dTheta;
            out.vecPose.push_back(ps);
            out.vecT.push_back(dTheta);
        }
        dLen1 *= dScale;
        dLen2 *= dScale;
        // 路径本身画成折线（OverlayKind 没有 Arc）：整圈就画整圈，一段弧就画那一段
        abi::OverlayItem arc; arc.kind = abi::OverlayKind::Polyline; arc.color = abi::OverlayColor::Info;
        constexpr int kArcSeg = 64;
        for (int k = 0; k <= kArcSeg; ++k) {
            const double dTheta = dA0 + dSpanDeg * kDegToRad * (static_cast<double>(k) / kArcSeg);
            arc.pts.push_back(QPointF(c.dCol + dR * std::cos(dTheta), c.dRow - dR * std::sin(dTheta)));
        }
        out.ovPath.push_back(arc);
    }
    out.dLen1 = dLen1;
    out.dLen2 = dLen2;
    return out;
}

// 20260913 ZJH 量测句柄缓存，动机与单卡尺 A2-T2 完全相同、但收益放大 N 倍：实测双线性下建一个
// gen_measure_rectangle2 要 65 μs 而量测本身只要 6 μs；500 个卡尺每帧全重建就是 32 ms，
// 光这一个节点就把 30 fps 的节拍吃掉了。缓存之后只在**框的形状变了**时重建，
// 中心随基准平移那一维交给 translate_measure（官方文档确认它在越界时会自己退化成重建，无异常风险）。
//
// 缓存键分两半，与 A2-T2 同一条思路：
//   · 「形状」——每个卡尺的方向角 + 公共的半长/半宽/图幅/插值档。任何一项变了就全部重建
//     （方向角随基准旋转，所以基准一转就是全部重建，这无法避免也不该避免）；
//   · 「中心」——随基准平移每帧都在动，逐个比、只给动了的那些 translate。
// 逐位比较而不是带容差：这些值每帧由同一串运算算出，基准没变时必然逐位相同；有一丝不同就重建，
// 是偏保守的那一侧（最坏退回每帧重建，不会算错）。
// 线程性：句柄是本实例私有的，而一个算子实例只归一个工位线程（本地执行器另建自己的实例），不需要锁
struct CaliperMeasureCache {
    bool    bReady = false;
    std::vector<HalconCpp::HMeasure> vecMeasure;
    std::vector<double> vecRow, vecCol, vecPhi;
    double  dLen1 = 0.0, dLen2 = 0.0;
    Hlong   nWidth = 0, nHeight = 0;
    QString strInterp;

    // 20260930 ZJH 句柄状态不明（HALCON 抛了异常）就作废，下一轮全部重建
    void reset() {
        bReady = false;
        vecMeasure.clear();
    }

    // 20260930 ZJH 让句柄与这组位姿一致：形状变了全部重建，只有中心动了就逐个 translate。会抛 HException（调用方在 try 里）
    void ensure(const CaliperPath& path, Hlong nImgW, Hlong nImgH, const QString& strInterpQ) {
        const std::size_t nCount = path.vecPose.size();
        bool bShapeSame = bReady && vecMeasure.size() == nCount && dLen1 == path.dLen1 && dLen2 == path.dLen2
                          && nWidth == nImgW && nHeight == nImgH && strInterp == strInterpQ;
        if (bShapeSame) {
            for (std::size_t k = 0; k < nCount; ++k) {
                if (vecPhi[k] != path.vecPose[k].dPhi) { bShapeSame = false; break; }
            }
        }
        if (!bShapeSame) {
            const std::string strInterpStd = strInterpQ.toStdString();
            vecMeasure.clear();
            vecRow.assign(nCount, 0.0);
            vecCol.assign(nCount, 0.0);
            vecPhi.assign(nCount, 0.0);
            vecMeasure.reserve(nCount);
            for (std::size_t k = 0; k < nCount; ++k) {
                const CaliperPose& ps = path.vecPose[k];
                vecMeasure.emplace_back(ps.dRow, ps.dCol, ps.dPhi, path.dLen1, path.dLen2, nImgW, nImgH, strInterpStd.c_str());
                vecRow[k] = ps.dRow;
                vecCol[k] = ps.dCol;
                vecPhi[k] = ps.dPhi;
            }
            dLen1 = path.dLen1; dLen2 = path.dLen2;
            nWidth = nImgW; nHeight = nImgH;
            strInterp = strInterpQ;
            bReady = true;
        } else {
            for (std::size_t k = 0; k < nCount; ++k) {
                if (vecRow[k] != path.vecPose[k].dRow || vecCol[k] != path.vecPose[k].dCol) {
                    vecMeasure[k].TranslateMeasure(path.vecPose[k].dRow, path.vecPose[k].dCol);
                    vecRow[k] = path.vecPose[k].dRow;
                    vecCol[k] = path.vecPose[k].dCol;
                }
            }
        }
    }
};

// 20260930 ZJH 单边找位的一次结果：有符号位置（NaN = 这一处没量到）与边点
struct CaliperEdge {
    double dPos = std::numeric_limits<double>::quiet_NaN();
    double dRow = std::numeric_limits<double>::quiet_NaN();
    double dCol = std::numeric_limits<double>::quiet_NaN();
};

// 20260913 ZJH 单边找位：取第一条 / 最后一条 / 最强那条边，给**有符号**位置——把「卡尺中心→边」投影到量测方向。
// 取投影而不是欧氏距离，才分得出边在路径的哪一侧——量轮廓起伏/跳动时这个符号就是全部信息。
// 量测方向是 (−sinφ, cosφ)（与 rect2 的主轴同义，扫描从 t=−Length1 走到 +Length1），所以行分量取**负**号。
// 写成 +sin 会让符号整体反过来，而且在 φ=0 时看不出来——阵列里大多数卡尺都带角度，这种错只有用带角度的用例才照得出（见 TestCaliperArray ③）。
// 「最强」HALCON 的 Select 里没有这一档：先用 all 取回全部边再按 |Amplitude| 自己挑；严格大于 ⇒ 并列时保留先出现的那条（与单卡尺同一条约定）。
// 会抛 HException（调用方在 try 里）
inline CaliperEdge measureSingleEdge(HalconCpp::HMeasure& m, const HalconCpp::HImage& img, const CaliperPose& ps, double dSigma, double dThreshold,
                                     const std::string& strTransition, const QString& strEdgeSelect) {
    CaliperEdge e;
    const bool bStrongestEdge = strEdgeSelect == QStringLiteral("strongest");
    const char* szPosSelect = bStrongestEdge ? "all" : (strEdgeSelect == QStringLiteral("last") ? "last" : "first");
    HalconCpp::HTuple r1, c1, a1, posDist;
    m.MeasurePos(img, dSigma, dThreshold, strTransition.c_str(), szPosSelect, &r1, &c1, &a1, &posDist);
    if (a1.Length() == 0) return e;
    Hlong nPick = 0;
    if (bStrongestEdge) {
        for (Hlong j = 1; j < a1.Length(); ++j)
            if (std::abs(a1[j].D()) > std::abs(a1[nPick].D())) nPick = j;
    }
    e.dRow = r1[nPick].D();
    e.dCol = c1[nPick].D();
    e.dPos = (e.dCol - ps.dCol) * std::cos(ps.dPhi) - (e.dRow - ps.dRow) * std::sin(ps.dPhi);
    return e;
}

}   // namespace quartz::tools
