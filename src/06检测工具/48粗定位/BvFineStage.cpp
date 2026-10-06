// 20261007 ZJH 对位 P2-4a：BV 粗定位节点的精定位段（BvFineStage.h）。各工具的步骤照 BV 源码：
//   102 BaseRoughLineSearchTool.cpp:3330-3696（BaseQuick；区域版 / 无粗定位版只差粗定位段与分数）；
//   103 BaseRoughCornerSearchTool.cpp:4198-4432（找线 + 夹角 + 求交）、5108-5297（灰度检测在找线之前）、7832-7934（预处理）、8022-8122（夹角）；
//   104 BaseRoughCircleSearchTool.cpp:3672-4048（找圆、偏移 3497-3552、半径 3554-3572、三种输出）；
//   105 BaseRoughRectSearchTool.cpp:5930-6720（四线、四交点、11 种输出；检查工具由调用方跑）；
//   302 BaseRoughCornerCircleSearchTool.cpp:4357-4614（两线求交 + 找圆，圆心进 aux2）。
// 偏离 BV 之处逐条见差异登记表「P2-4a 卡尺精定位工具」节
#include "BvFineStage.h"
#include "ToolHelpers.h"      // 20261007 ZJH halconErrorText
#include <QCoreApplication>   // 20261007 ZJH 报错文字走 translate（06 是 ERROR_DIRS）
#include <algorithm>          // 20261007 ZJH std::min / std::max / std::clamp
#include <cmath>              // 20261007 ZJH std::abs / std::cos / std::sin
#include <limits>             // 20261007 ZJH 极值初值
#include <vector>             // 20261007 ZJH 像素缓冲

namespace quartz::tools {

namespace {

constexpr double kDegToRad = bv::kBvPi / 180.0;   // 20261007 ZJH 度 → 弧度
constexpr double kRadToDeg = 180.0 / bv::kBvPi;   // 20261007 ZJH 弧度 → 度
constexpr double kFitHalf = 4.5;                  // 20261007 ZJH 拟合点斜十字的半长（BV 13×13 的 45° 十字，这里画小一点不挡图）

// 20261007 ZJH 一幅单通道图的只读视图（8 / 16 位；其它像素类型精定位不收——BV 只有 8 位图）
bool grayViewOf(const HalconCpp::HImage& ho, bv::BvGrayView* pView, QString* pErr) {
    try {   // 20261007 ZJH HALCON 取指针可能抛异常
        HalconCpp::HString hsType;                                                        // 20261007 ZJH 像素类型
        Hlong nW = 0, nH = 0;                                                             // 20261007 ZJH 宽高
        void* p = ho.GetImagePointer1(&hsType, &nW, &nH);                                 // 20261007 ZJH 整幅缓冲（与 domain 无关）
        const QString strType = QString::fromUtf8(hsType.Text());                         // 20261007 ZJH 类型文本
        *pView = bv::BvGrayView();                                                        // 20261007 ZJH 清空
        if (strType == QLatin1String("byte")) {   // 20261007 ZJH 8 位
            pView->pU8 = static_cast<const unsigned char*>(p);                            // 20261007 ZJH 8 位
        } else if (strType == QLatin1String("uint2")) {   // 20261007 ZJH 16 位
            pView->pU16 = static_cast<const unsigned short*>(p);                          // 20261007 ZJH 16 位
        } else {
            if (pErr) *pErr = QCoreApplication::translate("BvFineStage", "精定位只收 8 / 16 位单通道图，这张是 %1").arg(strType);   // 20261007 ZJH 其它类型：说清
            return false;                                                                 // 20261007 ZJH 不收
        }
        pView->nWidth = static_cast<int>(nW);                                             // 20261007 ZJH 宽
        pView->nHeight = static_cast<int>(nH);                                            // 20261007 ZJH 高
        return true;                                                                      // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {   // 20261007 ZJH HALCON 异常：原文交出
        if (pErr) *pErr = halconErrorText(e);                                             // 20261007 ZJH 原文
        return false;                                                                     // 20261007 ZJH 失败
    }
}

// 20261007 ZJH 一条折线叠加
abi::OverlayItem polyline(const QVector<QPointF>& pts, abi::OverlayColor color) {
    abi::OverlayItem it;                 // 20261007 ZJH 图元
    it.kind = abi::OverlayKind::Polyline;   // 20261007 ZJH 折线
    it.color = color;                    // 20261007 ZJH 颜色
    it.pts = pts;                        // 20261007 ZJH 顶点
    return it;                           // 20261007 ZJH 交回
}

// 20261007 ZJH 拟合点叠加：参与拟合的青色、剔掉的红色（BV 黄 / 红），45° 斜十字
void appendFitPoints(QVector<abi::OverlayItem>* pOv, const std::vector<bv::BvFitPoint>& vecPts) {
    for (const bv::BvFitPoint& p : vecPts) {   // 20261007 ZJH 逐个拟合点画斜十字
        const abi::OverlayColor c = p.bUsed ? abi::OverlayColor::Info : abi::OverlayColor::Ng;   // 20261007 ZJH 参与 / 剔掉
        const QPointF pt = bv::toQPoint(p.pt);                                                   // 20261007 ZJH 点
        pOv->push_back(polyline({pt + QPointF(-kFitHalf, -kFitHalf), pt + QPointF(kFitHalf, kFitHalf)}, c));   // 20261007 ZJH 一撇
        pOv->push_back(polyline({pt + QPointF(-kFitHalf, kFitHalf), pt + QPointF(kFitHalf, -kFitHalf)}, c));   // 20261007 ZJH 一捺
    }
}

// 20261007 ZJH P2-5a 卡尺随动预览（节点参数 showCalipers）：每把卡尺一个闭合四边形——参与的青色、被掩模的红色。
// 卡尺已经随粗定位刚体搬过（followedLineSpec / followedCircleSpec），画的就是这一拍真正去找边的位置
void appendCalipers(QVector<abi::OverlayItem>* pOv, const std::vector<bv::BvCaliperRect>& vecCal, const std::vector<bool>& vecMask) {
    for (size_t k = 0; k < vecCal.size(); ++k) {   // 20261007 ZJH 逐把卡尺，边界 = 卡尺数
        QVector<QPointF> vecPts;                                                          // 20261007 ZJH 四角 + 回到起点
        for (const bv::BvPt& p : bv::caliperCorners(vecCal[k])) vecPts.push_back(bv::toQPoint(p));   // 20261007 ZJH 四角
        vecPts.push_back(vecPts.first());                                                 // 20261007 ZJH 闭合
        const bool bMasked = bv::caliperMasked(vecMask, static_cast<int>(k));             // 20261007 ZJH 这把被掩模了吗
        pOv->push_back(polyline(vecPts, bMasked ? abi::OverlayColor::Ng : abi::OverlayColor::Info));   // 20261007 ZJH 收下
    }
}

// 20261007 ZJH 一条拟合线（两端点）
struct FitLine {
    QPointF ptP1;   // 20261007 ZJH 端点 1
    QPointF ptP2;   // 20261007 ZJH 端点 2
    // 20261007 ZJH 方向角（度，BV 正向，scLine::GetRotation 的 (−π, π] 换成度）
    double rotDeg() const { return std::atan2(ptP2.y() - ptP1.y(), ptP2.x() - ptP1.x()) * kRadToDeg; }
};

// 20261007 ZJH 两条无限长线求交（sfInterSectLineLine；103 / 105 / 302 运行态都不查 bIntersect，只看有没有交点）
bool crossOf(const FitLine& a, const FitLine& b, QPointF* pOut) {
    bv::BvPt pt;                                                                          // 20261007 ZJH 交点
    const bool bOk = bv::intersectLines(bv::toBvPt(a.ptP1), bv::toBvPt(a.ptP2 - a.ptP1),   // 20261007 ZJH 无限长两线求交
                                        bv::toBvPt(b.ptP1), bv::toBvPt(b.ptP2 - b.ptP1), &pt);   // 20261007 ZJH 求交
    if (bOk) *pOut = bv::toQPoint(pt);                                                    // 20261007 ZJH 交出
    return bOk;                                                                           // 20261007 ZJH 有没有
}

// 20261007 ZJH 103 预处理在一个矩形区域内部做窗口最大 / 最小 / 最大减最小（ExcuteMax/Min/MaxMinSubFilter）：
// 只改写距区域边缘 ≥ h 的内部像素，窗口 (2h+1)²，读的是改写之前的值。可分离：先行向再列向。
// BV 的实现每行前 2h 列读的是未初始化 / 上一行残留的数据（BaseRoughCornerSearchTool.cpp:8334-8396，未定义行为）——Quartz 按意图算正确的窗口（【修】）
template <typename T>
void filterInterior(const T* pIn, T* pOut, int nW, int nL, int nT, int nR, int nB, int h, int nMode) {
    const int nX0 = nL + h, nX1 = nR - h;                                                 // 20261007 ZJH 内部列 [nX0, nX1)
    const int nY0 = nT + h, nY1 = nB - h;                                                 // 20261007 ZJH 内部行 [nY0, nY1)
    if (nX0 >= nX1 || nY0 >= nY1) return;                                                 // 20261007 ZJH 没有内部：不改
    const int nCols = nX1 - nX0;                                                          // 20261007 ZJH 内部列数
    const int nRows = nB - nT;                                                            // 20261007 ZJH 行向结果覆盖的行数（含上下各 h 行）
    std::vector<double> vecMax(static_cast<size_t>(nRows) * static_cast<size_t>(nCols));  // 20261007 ZJH 行向最大
    std::vector<double> vecMin(vecMax.size());                                            // 20261007 ZJH 行向最小
    // 20261007 ZJH 行向：每行每个内部列取 [x−h, x+h]
    for (int y = nT; y < nB; ++y) {
        for (int x = nX0; x < nX1; ++x) {   // 20261007 ZJH 逐个内部列
            double dMx = -std::numeric_limits<double>::infinity();                        // 20261007 ZJH 最大初值
            double dMn = std::numeric_limits<double>::infinity();                         // 20261007 ZJH 最小初值
            for (int k = -h; k <= h; ++k) {   // 20261007 ZJH 行向窗口 [x−h, x+h]
                const double v = static_cast<double>(pIn[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x + k)]);   // 20261007 ZJH 原值
                dMx = std::max(dMx, v);                                                   // 20261007 ZJH 最大
                dMn = std::min(dMn, v);                                                   // 20261007 ZJH 最小
            }
            const size_t uIdx = static_cast<size_t>(y - nT) * static_cast<size_t>(nCols) + static_cast<size_t>(x - nX0);   // 20261007 ZJH 下标
            vecMax[uIdx] = dMx;                                                           // 20261007 ZJH 存
            vecMin[uIdx] = dMn;                                                           // 20261007 ZJH 存
        }
    }
    // 20261007 ZJH 列向：内部行取 [y−h, y+h] 的行向结果，写进输出
    for (int y = nY0; y < nY1; ++y) {
        for (int x = nX0; x < nX1; ++x) {   // 20261007 ZJH 逐个内部列
            double dMx = -std::numeric_limits<double>::infinity();                        // 20261007 ZJH 最大
            double dMn = std::numeric_limits<double>::infinity();                         // 20261007 ZJH 最小
            for (int k = -h; k <= h; ++k) {   // 20261007 ZJH 列向窗口 [y−h, y+h]
                const size_t uIdx = static_cast<size_t>(y + k - nT) * static_cast<size_t>(nCols) + static_cast<size_t>(x - nX0);   // 20261007 ZJH 下标
                dMx = std::max(dMx, vecMax[uIdx]);                                        // 20261007 ZJH 最大
                dMn = std::min(dMn, vecMin[uIdx]);                                        // 20261007 ZJH 最小
            }
            const double dV = nMode == 0 ? dMx : (nMode == 1 ? dMn : dMx - dMn);          // 20261007 ZJH 0 最大 / 1 最小 / 2 最大减最小
            pOut[static_cast<size_t>(y) * static_cast<size_t>(nW) + static_cast<size_t>(x)] = static_cast<T>(dV);   // 20261007 ZJH 写（值在原类型范围内）
        }
    }
}

// 20261007 ZJH 103 预处理（ExecuteImgPreprocessFilter）：区域 = 这条找线工具的卡尺外接矩形（scRect 像素化后裁到图内）、
// 再四周外扩 1 像素（贴边的那侧不扩）；就地换掉 *pWork。BV 每次还写一张 VSLog 调试图——Quartz 不写
bool preFilter(const bv::BvLineSpec& spec, const bv::BvPreFilter& flt, HalconCpp::HImage* pWork, QString* pErr) {
    if (!flt.bEnable) return true;                                                        // 20261007 ZJH 没开：不动
    if (flt.nMode < 0 || flt.nMode > 2) return true;                                      // 20261007 ZJH 方式不在表内：BV default 分支不滤（校验已拦，防御）
    const std::vector<bv::BvCaliperRect> vecCal = bv::lineCalipers(spec);                 // 20261007 ZJH 卡尺
    if (vecCal.empty()) return true;                                                      // 20261007 ZJH 布不出卡尺：找线时自会报错
    double dMinX = 1e300, dMinY = 1e300, dMaxX = -1e300, dMaxY = -1e300;                  // 20261007 ZJH 外接范围
    for (const bv::BvCaliperRect& r : vecCal) {   // 20261007 ZJH 逐个卡尺
        for (const bv::BvPt& p : bv::caliperCorners(r)) {   // 20261007 ZJH 卡尺四角扩外接范围
            dMinX = std::min(dMinX, p.dX); dMaxX = std::max(dMaxX, p.dX);                 // 20261007 ZJH x 范围
            dMinY = std::min(dMinY, p.dY); dMaxY = std::max(dMaxY, p.dY);                 // 20261007 ZJH y 范围
        }
    }
    bv::BvGrayView view;                                                                  // 20261007 ZJH 图视图
    if (!grayViewOf(*pWork, &view, pErr)) return false;                                   // 20261007 ZJH 类型不对
    const bv::BvPixelRect pr = bv::pixelize(bv::BvRect{dMinX, dMinY, dMaxX - dMinX, dMaxY - dMinY});   // 20261007 ZJH GetPixelLeft/Top/Right/Bottom
    long long nL = std::max(0LL, pr.nLeft);                                               // 20261007 ZJH ≤0 → 0
    long long nT = std::max(0LL, pr.nTop);                                                // 20261007 ZJH ≤0 → 0
    long long nR = std::min<long long>(view.nWidth, pr.nRight);                           // 20261007 ZJH ≥W → W
    long long nB = std::min<long long>(view.nHeight, pr.nBottom);                         // 20261007 ZJH ≥H → H
    // 20261007 ZJH 外扩 1 像素（BaseRoughCornerSearchTool.cpp:8295-8330：贴图边的那侧不扩）
    nL = nL <= 0 ? 0 : nL - 1;
    nT = nT <= 0 ? 0 : nT - 1;   // 20261007 ZJH 上边外扩（贴边不扩）
    nR = nR >= view.nWidth ? view.nWidth : nR + 1;   // 20261007 ZJH 右边外扩（贴边不扩）
    nB = nB >= view.nHeight ? view.nHeight : nB + 1;   // 20261007 ZJH 下边外扩（贴边不扩）
    if (nL >= nR || nT >= nB) return true;                                                // 20261007 ZJH 区域在图外：不滤
    const int h = std::max(1, flt.nHalfWidth);                                            // 20261007 ZJH 半宽
    const size_t uCount = static_cast<size_t>(view.nWidth) * static_cast<size_t>(view.nHeight);   // 20261007 ZJH 像素数
    try {   // 20261007 ZJH HALCON 生成图可能抛异常
        HalconCpp::HImage hoOut;                                                          // 20261007 ZJH 结果图
        if (view.pU8 != nullptr) {   // 20261007 ZJH 8 位图
            std::vector<unsigned char> vec(view.pU8, view.pU8 + uCount);                  // 20261007 ZJH 拷一份当输出
            filterInterior(view.pU8, vec.data(), view.nWidth, static_cast<int>(nL), static_cast<int>(nT), static_cast<int>(nR), static_cast<int>(nB), h, flt.nMode);   // 20261007 ZJH 滤内部
            hoOut.GenImage1("byte", view.nWidth, view.nHeight, vec.data());               // 20261007 ZJH 生成（拷贝缓冲）
        } else {
            std::vector<unsigned short> vec(view.pU16, view.pU16 + uCount);               // 20261007 ZJH 16 位同理
            filterInterior(view.pU16, vec.data(), view.nWidth, static_cast<int>(nL), static_cast<int>(nT), static_cast<int>(nR), static_cast<int>(nB), h, flt.nMode);   // 20261007 ZJH 滤内部
            hoOut.GenImage1("uint2", view.nWidth, view.nHeight, vec.data());              // 20261007 ZJH 生成
        }
        *pWork = hoOut;                                                                   // 20261007 ZJH 就地换掉（后面的线、后面的候选都看滤过的图）
        return true;                                                                      // 20261007 ZJH 成功
    } catch (HalconCpp::HException& e) {   // 20261007 ZJH HALCON 异常：原文交出
        if (pErr) *pErr = halconErrorText(e);                                             // 20261007 ZJH 原文
        return false;                                                                     // 20261007 ZJH 失败
    }
}

// 20261007 ZJH 找一条线：成功交出拟合线与参与点中点（S / E / M），失败写原因。叠加拟合线与拟合点
// 20261007 ZJH P2-5a bShowCalipers：先把这条线的卡尺框画上（失败也画：看得出卡尺落在哪）
bool runLine(const bv::BvGrayView& view, const bv::BvLineSpec& spec, int j, FitLine* pLine, bv::BvPt* pMid, bv::BvPt* pS, bv::BvPt* pE,
             QVector<abi::OverlayItem>* pOv, QString* pWhy, bool bShowCalipers) {
    if (bShowCalipers) appendCalipers(pOv, bv::lineCalipers(spec), spec.vecMask);         // 20261007 ZJH 卡尺随动预览
    const bv::BvLineResult res = bv::findLine(view, spec);                                // 20261007 ZJH 找线
    appendFitPoints(pOv, res.vecPts);                                                     // 20261007 ZJH 拟合点（失败也画：看得出卡尺在找什么）
    if (!res.bOk) {   // 20261007 ZJH 拟合失败
        *pWhy = QCoreApplication::translate("BvFineStage", "找线 %1：拟合点不足 2 个（%2 个卡尺出点）").arg(j + 1).arg(res.vecPts.size());   // 20261007 ZJH 原因
        return false;                                                                     // 20261007 ZJH −31−j
    }
    pLine->ptP1 = bv::toQPoint(res.ptP1);                                                 // 20261007 ZJH 端点 1
    pLine->ptP2 = bv::toQPoint(res.ptP2);                                                 // 20261007 ZJH 端点 2
    pOv->push_back(polyline({pLine->ptP1, pLine->ptP2}, abi::OverlayColor::Ok));          // 20261007 ZJH 拟合线段
    // 20261007 ZJH 辅助点：首末参与点的中点（S-TL-16）；没有参与点按失败（QZ-06，BV 返回 (0,0) 成功）
    if (!bv::usedMidpoint(res.vecPts, pMid, pS, pE)) {
        *pWhy = QCoreApplication::translate("BvFineStage", "找线 %1：没有参与拟合的点，取不到辅助点").arg(j + 1);   // 20261007 ZJH 原因
        return false;                                                                     // 20261007 ZJH −31−j
    }
    return true;                                                                          // 20261007 ZJH 成功
}

// 20261007 ZJH 找圆：成功交出圆心与半径。叠加拟合圆与拟合点
// 20261007 ZJH P2-5a bShowCalipers：先把找圆的卡尺框画上
bool runCircle(const bv::BvGrayView& view, const bv::BvCircleSpec& spec, QPointF* pCenter, double* pRadius, QVector<abi::OverlayItem>* pOv, QString* pWhy,
               bool bShowCalipers) {
    if (bShowCalipers) appendCalipers(pOv, bv::circleCalipers(spec), spec.vecMask);       // 20261007 ZJH 卡尺随动预览
    const bv::BvCircleResult res = bv::findCircle(view, spec);                            // 20261007 ZJH 找圆
    appendFitPoints(pOv, res.vecPts);                                                     // 20261007 ZJH 拟合点
    if (!res.bOk) {   // 20261007 ZJH 拟合失败
        *pWhy = QCoreApplication::translate("BvFineStage", "找圆：拟合点不足 3 个（%1 个卡尺出点）").arg(res.vecPts.size());   // 20261007 ZJH 原因
        return false;                                                                     // 20261007 ZJH 失败
    }
    *pCenter = bv::toQPoint(res.ptCenter);                                                // 20261007 ZJH 圆心
    *pRadius = res.dRadius;                                                               // 20261007 ZJH 半径
    abi::OverlayItem it;                                                                  // 20261007 ZJH 圆图元
    it.kind = abi::OverlayKind::Circle;                                                   // 20261007 ZJH 圆
    it.color = abi::OverlayColor::Ok;                                                     // 20261007 ZJH 通过色
    it.dRow = pCenter->y();                                                               // 20261007 ZJH 行
    it.dCol = pCenter->x();                                                               // 20261007 ZJH 列
    it.dRadius = res.dRadius;                                                             // 20261007 ZJH 半径
    pOv->push_back(it);                                                                   // 20261007 ZJH 收下
    return true;                                                                          // 20261007 ZJH 成功
}

// 20261007 ZJH 失败出口
BvFineOut failOut(BvFineOut out, int nErr, const QString& strWhy) {
    out.bOk = false;      // 20261007 ZJH 失败
    out.nErr = nErr;      // 20261007 ZJH 错误号
    out.strWhy = strWhy;  // 20261007 ZJH 原因
    return out;           // 20261007 ZJH 交回（叠加留着）
}

}   // namespace

BvFineOut runFineStage(int nToolType, const bv::BvFineConfig& f, const BvRoughPose& pose, const BvFineCompat& compat, HalconCpp::HImage* pWork) {
    BvFineOut out;                                                                        // 20261007 ZJH 结局
    // 20261007 ZJH 无粗定位：子工具在训练位置（P = O、θ = 0 即恒等变换）；角度 0、分数 1.0（个别模式另说）
    const QPointF ptP = pose.bNoRough ? pose.ptO : pose.ptP;                              // 20261007 ZJH P
    const double dTheta = pose.bNoRough ? 0.0 : pose.dThetaDeg;                           // 20261007 ZJH θ
    const double dScore = pose.bNoRough ? 1.0 : pose.dScore;                              // 20261007 ZJH 分数
    QString strWhy;                                                                       // 20261007 ZJH 失败原因
    bv::BvGrayView view;                                                                  // 20261007 ZJH 搜索图视图
    // 20261007 ZJH 图不是 8 / 16 位：第一个子工具失败（找线 1 / 找圆 1 的码，−31）
    if (!grayViewOf(*pWork, &view, &strWhy)) return failOut(out, -31, strWhy);
    switch (nToolType) {   // 20261007 ZJH 按工具类型分
    // ---------------------------------------------------------------- 102 线定位
    case bv::kBvToolType102: {
        if (f.vecLines.isEmpty()) return failOut(out, -31, QCoreApplication::translate("BvFineStage", "没有找线工具"));   // 20261007 ZJH 防御
        const bv::BvLineSpec spec = bv::followedLineSpec(f.vecLines[0], ptP, dTheta, pose.ptO, false);   // 20261007 ZJH 随动
        FitLine line;                                                                     // 20261007 ZJH 拟合线
        bv::BvPt m, s, e;                                                                 // 20261007 ZJH 中点、首、末
        if (!runLine(view, spec, 0, &line, &m, &s, &e, &out.ov, &strWhy, compat.bShowCalipers)) return failOut(out, -31, strWhy);   // 20261007 ZJH 失败 −31
        const double dRot = line.rotDeg();                                                // 20261007 ZJH 线方向（度）
        out.dX = m.dX; out.dY = m.dY;                                                     // 20261007 ZJH 主点 = 中点
        out.dScore = dScore;                                                              // 20261007 ZJH 粗定位分数（无粗定位 1.0）
        bool bSFirst = true;                                                              // 20261007 ZJH Aux0 = S、Aux1 = E 吗
        // 20261007 ZJH 角度类型（06 §3.1 表）
        if (f.nLineAngleType == 1) {
            out.dAngle = bv::signedNormMod180Deg(dRot);                                   // 20261007 ZJH 水平线：[−90, 90)
            const double dSn = bv::signedNormDeg(dRot);                                   // 20261007 ZJH 方向 [−180, 180)
            bSFirst = dSn >= -90.0 && dSn < 90.0;                                         // 20261007 ZJH 朝右：S 在前（x 小的一端）
        } else if (f.nLineAngleType == 2) {   // 20261007 ZJH 垂直线类型
            out.dAngle = bv::normMod180Deg(dRot);                                         // 20261007 ZJH 垂直线：[0, 180)
            const double dN = bv::normDeg(dRot);                                          // 20261007 ZJH 方向 [0, 360)
            bSFirst = dN >= 0.0 && dN < 180.0;                                            // 20261007 ZJH 朝下：S 在前（图像上方一端）
        } else {
            out.dAngle = bv::normDeg(dRot);                                               // 20261007 ZJH 任意角：[0, 360)
        }
        out.arrAux[0] = bv::toQPoint(bSFirst ? s : e);                                    // 20261007 ZJH Aux0
        out.arrAux[1] = bv::toQPoint(bSFirst ? e : s);                                    // 20261007 ZJH Aux1
        out.nAuxMask = 0x3;                                                               // 20261007 ZJH aux0 | aux1
        break;
    }
    // ---------------------------------------------------------------- 103 角定位
    case bv::kBvToolType103: {
        if (f.vecLines.size() < 2) return failOut(out, -31, QCoreApplication::translate("BvFineStage", "角定位要 2 条找线"));   // 20261007 ZJH 防御
        // 20261007 ZJH 灰度检测（开着时在找线之前；只用格 [0][0]，三个角点随动后重建；任一 NG 立即失败、不找线）
        if (f.gray.bEnable) {
            const std::array<QPointF, 4> c = bv::affineCorners(f.gray.rect);              // 20261007 ZJH 训练图上的四角 Po、Px、Popp、Py
            const QPointF po = bv::followPoint(ptP, dTheta, pose.ptO, c[0]);              // 20261007 ZJH Po 随动
            const QPointF px = bv::followPoint(ptP, dTheta, pose.ptO, c[1]);              // 20261007 ZJH Px 随动
            const QPointF py = bv::followPoint(ptP, dTheta, pose.ptO, c[3]);              // 20261007 ZJH Py 随动
            const QVector<QPointF> vecPoly{po, px, px + py - po, py};                     // 20261007 ZJH SetCornersPoPxPy 重建（保留斜切）
            abi::OverlayItem box = polyline(vecPoly + QVector<QPointF>{po}, abi::OverlayColor::Ok);   // 20261007 ZJH 灰度框叠加（闭合）
            double dMean = 0.0, dDev = 0.0;                                               // 20261007 ZJH 均值、标准差
            try {   // 20261007 ZJH HALCON 区域运算可能抛异常
                HalconCpp::HTuple htRow, htCol;                                           // 20261007 ZJH 多边形顶点（行 = y）
                for (const QPointF& p : vecPoly) { htRow.Append(p.y()); htCol.Append(p.x()); }   // 20261007 ZJH 逐点
                HalconCpp::HRegion hoPoly;                                                // 20261007 ZJH 填充多边形
                hoPoly.GenRegionPolygonFilled(htRow, htCol);                              // 20261007 ZJH 生成
                const HalconCpp::HRegion hoIn = hoPoly.Intersection(pWork->GetDomain());  // 20261007 ZJH 与图求交
                double dR = 0.0, dC = 0.0;                                                // 20261007 ZJH 面积中心（不用）
                // 20261007 ZJH 框在图外：直方图失败 −23
                if (hoIn.AreaCenter(&dR, &dC) <= 0) {
                    box.color = abi::OverlayColor::Ng;                                    // 20261007 ZJH NG 色
                    out.ov.push_back(box);                                                // 20261007 ZJH 画框
                    return failOut(out, -23, QCoreApplication::translate("BvFineStage", "灰度检测框落在图外"));   // 20261007 ZJH −23 直方图失败
                }
                dMean = hoIn.Intensity(*pWork, &dDev);                                    // 20261007 ZJH 均值与（总体）标准差（BV 分母闭源，近似）
            } catch (HalconCpp::HException& e) {   // 20261007 ZJH HALCON 异常：按直方图失败
                return failOut(out, -23, halconErrorText(e));                             // 20261007 ZJH 直方图失败 −23
            }
            // 20261007 ZJH 均值越界 −24（闭区间、用原值判）
            if (f.gray.bMeanRange && (dMean < f.gray.dMinMean || dMean > f.gray.dMaxMean)) {
                box.color = abi::OverlayColor::Ng;                                        // 20261007 ZJH NG 色
                out.ov.push_back(box);                                                    // 20261007 ZJH 画框
                return failOut(out, -24, QCoreApplication::translate("BvFineStage", "亮度 %1 不在 [%2, %3]").arg(dMean, 0, 'f', 3).arg(f.gray.dMinMean).arg(f.gray.dMaxMean));   // 20261007 ZJH −24 亮度超限
            }
            // 20261007 ZJH 标准差越界 −25
            if (f.gray.bStdRange && (dDev < f.gray.dMinStd || dDev > f.gray.dMaxStd)) {
                box.color = abi::OverlayColor::Ng;                                        // 20261007 ZJH NG 色
                out.ov.push_back(box);                                                    // 20261007 ZJH 画框
                return failOut(out, -25, QCoreApplication::translate("BvFineStage", "均匀度 %1 不在 [%2, %3]").arg(dDev, 0, 'f', 3).arg(f.gray.dMinStd).arg(f.gray.dMaxStd));   // 20261007 ZJH −25 均匀度超限
            }
            out.ov.push_back(box);                                                        // 20261007 ZJH 通过：画框
        }
        FitLine lines[2];                                                                 // 20261007 ZJH 两条拟合线
        bv::BvPt aux[2];                                                                  // 20261007 ZJH 两个辅助点（修正前的）
        for (int j = 0; j < 2; ++j) {   // 20261007 ZJH 两条线逐条找
            const bv::BvLineSpec spec = bv::followedLineSpec(f.vecLines[j], ptP, dTheta, pose.ptO, true);   // 20261007 ZJH 随动（带灰度管控）
            // 20261007 ZJH 预处理：每条线在当前图上滤它自己的区域，串行叠加
            if (!preFilter(spec, f.filter, pWork, &strWhy)) return failOut(out, -31 - j, strWhy);
            if (!grayViewOf(*pWork, &view, &strWhy)) return failOut(out, -31 - j, strWhy);   // 20261007 ZJH 滤后图的视图
            bv::BvPt s, e;                                                                // 20261007 ZJH 首末点（不用）
            if (!runLine(view, spec, j, &lines[j], &aux[j], &s, &e, &out.ov, &strWhy, compat.bShowCalipers)) return failOut(out, -31 - j, strWhy);   // 20261007 ZJH 失败 −31−j
        }
        // 20261007 ZJH 夹角判定 / 修正（LineCornerInspect）：In = 线 0 → 线 1 的有向角（sfAngleLine2Line，值域按 (−π, π] 推断，近似）
        if (f.corner.bAngleCheck) {
            const double dIn = bv::signedRadPi((lines[1].rotDeg() - lines[0].rotDeg()) * kDegToRad);   // 20261007 ZJH 有向夹角（弧度）
            const double dPhi = bv::normMod180Deg(dIn * kRadToDeg);                       // 20261007 ZJH NormMod180（度）
            const double dReal = f.corner.dAngleReal * kDegToRad;                         // 20261007 ZJH 真值（弧度）
            if (f.corner.nAngleMode == 0) {   // 20261007 ZJH 模式 0：判定
                // 20261007 ZJH 判定：|真值 − φ| ≥ 范围即失败（等号也失败；范围 0 开着必失败，照抄）
                if (std::abs(f.corner.dAngleReal - dPhi) >= f.corner.dAngleRange)
                    return failOut(out, -38, QCoreApplication::translate("BvFineStage", "两线夹角 %1° 与真值 %2° 相差不小于 %3°").arg(dPhi, 0, 'f', 3).arg(f.corner.dAngleReal).arg(f.corner.dAngleRange));   // 20261007 ZJH −38
            } else if (f.corner.nAngleMode == 1) {   // 20261007 ZJH 模式 1：修正线 0
                const double dDelta = dIn >= 0.0 ? dIn - dReal : dIn + dReal;             // 20261007 ZJH 修正线 0：绕 A0 转 δ
                const bv::BvPt c0 = aux[0];                                               // 20261007 ZJH 旋转中心
                lines[0].ptP1 = bv::toQPoint(bv::rotateAbout(bv::toBvPt(lines[0].ptP1), c0, dDelta));   // 20261007 ZJH 端点 1
                lines[0].ptP2 = bv::toQPoint(bv::rotateAbout(bv::toBvPt(lines[0].ptP2), c0, dDelta));   // 20261007 ZJH 端点 2
            } else if (f.corner.nAngleMode == 2) {   // 20261007 ZJH 模式 2：修正线 1
                const double dDelta = dIn >= 0.0 ? dReal - dIn : -dReal - dIn;            // 20261007 ZJH 修正线 1：绕 A1 转 δ
                const bv::BvPt c1 = aux[1];                                               // 20261007 ZJH 旋转中心
                lines[1].ptP1 = bv::toQPoint(bv::rotateAbout(bv::toBvPt(lines[1].ptP1), c1, dDelta));   // 20261007 ZJH 端点 1
                lines[1].ptP2 = bv::toQPoint(bv::rotateAbout(bv::toBvPt(lines[1].ptP2), c1, dDelta));   // 20261007 ZJH 端点 2
            }
        }
        QPointF ptX;                                                                      // 20261007 ZJH 交点
        if (!crossOf(lines[0], lines[1], &ptX)) return failOut(out, -35, QCoreApplication::translate("BvFineStage", "两条线平行，求不出交点"));   // 20261007 ZJH −35
        out.dX = ptX.x(); out.dY = ptX.y();                                               // 20261007 ZJH 主点 = 交点
        // 20261007 ZJH 返回角：0 粗定位角（无粗定位 0）/ 1 线 0 方向 SignedNormMod180 / 2 线 1 方向 NormMod180（两线规范化不对称，照搬）
        if (f.corner.nSearchAngle == 1) out.dAngle = bv::signedNormMod180Deg(lines[0].rotDeg());
        else if (f.corner.nSearchAngle == 2) out.dAngle = bv::normMod180Deg(lines[1].rotDeg());   // 20261007 ZJH 返回角 2：线 1 方向 NormMod180
        else out.dAngle = dTheta;   // 20261007 ZJH 返回角 0：粗定位角
        out.dScore = dScore;                                                              // 20261007 ZJH 粗定位分数（无粗定位 1.0）
        out.arrAux[0] = bv::toQPoint(aux[0]);                                             // 20261007 ZJH Aux0 = 线 0 中点（修正前）
        out.arrAux[1] = bv::toQPoint(aux[1]);                                             // 20261007 ZJH Aux1 = 线 1 中点
        out.nAuxMask = 0x3;                                                               // 20261007 ZJH aux0 | aux1
        break;
    }
    // ---------------------------------------------------------------- 104 圆定位
    case bv::kBvToolType104: {
        const bv::BvCircleSpec spec = bv::followedCircleSpec(f.circle, ptP, dTheta, pose.ptO);   // 20261007 ZJH 圆心与起始角随动
        QPointF ptC;                                                                      // 20261007 ZJH 圆心
        double dR = 0.0;                                                                  // 20261007 ZJH 半径
        if (!runCircle(view, spec, &ptC, &dR, &out.ov, &strWhy, compat.bShowCalipers)) return failOut(out, -31, strWhy);   // 20261007 ZJH 找圆 1 失败 −31
        const bv::BvCircleOpt& o = f.circleOpt;                                           // 20261007 ZJH 选项
        // 20261007 ZJH 圆心偏移（CircleCoordInspect）：直角 + 像素 / 直角 + 半径倍 / 极坐标；其它组合失败且 BV 不置码
        if (o.bOffset) {
            if (o.nCoordMode == 0 && o.nMoveMode == 0) {   // 20261007 ZJH 直角 + 像素偏移
                ptC += QPointF(o.dLengthX, o.dLengthY);                                   // 20261007 ZJH 像素偏移
            } else if (o.nCoordMode == 0 && o.nMoveMode == 1) {   // 20261007 ZJH 直角 + 半径倍偏移
                ptC += QPointF(o.dRadiusX * dR, o.dRadiusY * dR);                         // 20261007 ZJH 半径倍偏移
            } else if (o.nCoordMode == 1) {   // 20261007 ZJH 极坐标
                ptC += QPointF(std::cos(o.dAngle * kDegToRad), std::sin(o.dAngle * kDegToRad)) * (o.dRadius * dR);   // 20261007 ZJH 极坐标（y 向下 α>0 顺时针）
            } else {
                return failOut(out, 0, QCoreApplication::translate("BvFineStage", "圆心偏移的坐标系 / 偏移方式组合不认识"));   // 20261007 ZJH 码 0（BV 同）
            }
        }
        // 20261007 ZJH 半径检测（CircleRadiusInspect）：用原值判，[Min, Max] 闭区间通过；失败 BV 不置码
        if (o.bRadiusInspect && (dR < o.dRadiusMin || dR > o.dRadiusMax)) {
            if (!out.ov.isEmpty() && out.ov.last().kind == abi::OverlayKind::Circle) out.ov.last().color = abi::OverlayColor::Ng;   // 20261007 ZJH 画红圆
            return failOut(out, 0, QCoreApplication::translate("BvFineStage", "半径 %1 不在 [%2, %3]").arg(dR, 0, 'f', 3).arg(o.dRadiusMin).arg(o.dRadiusMax));   // 20261007 ZJH 码 0（BV 不置码）
        }
        out.dAngle = dTheta;                                                              // 20261007 ZJH 粗定位角（无粗定位 0）
        if (o.nResult == 1 || o.nResult == 2) {   // 20261007 ZJH 直径模式
            // 20261007 ZJH 直径端点（直线固定为图像水平 / 竖直，不随粗定位角转）：交点就是 (cx∓r, cy) / (cx, cy∓r)
            const QPointF ptD = o.nResult == 1 ? QPointF(dR, 0.0) : QPointF(0.0, dR);     // 20261007 ZJH 半径向量
            const QPointF pt1 = ptC - ptD;                                                // 20261007 ZJH x（或 y）小的一端
            const QPointF pt2 = ptC + ptD;                                                // 20261007 ZJH 另一端
            out.dX = pt1.x(); out.dY = pt1.y();                                           // 20261007 ZJH 主点
            out.arrAux[0] = pt2;                                                          // 20261007 ZJH Aux0
            out.nAuxMask = 0x1;                                                           // 20261007 ZJH aux0
            out.dScore = dScore;                                                          // 20261007 ZJH 粗定位分数
            out.ov.push_back(polyline({pt1, pt2}, abi::OverlayColor::Ok));                // 20261007 ZJH 直径线段
        } else {
            out.dX = ptC.x(); out.dY = ptC.y();                                           // 20261007 ZJH 模式 0：主点 = 偏移后圆心
            out.dScore = 1.0;                                                             // 20261007 ZJH 分数恒 1.0（照抄）
            out.nAuxMask = 0x0;                                                           // 20261007 ZJH 没有辅助点
        }
        break;
    }
    // ---------------------------------------------------------------- 105 矩形定位
    case bv::kBvToolType105: {
        if (f.vecLines.size() < 4) return failOut(out, -31, QCoreApplication::translate("BvFineStage", "矩形定位要 4 条找线"));   // 20261007 ZJH 防御
        FitLine lines[4];                                                                 // 20261007 ZJH 四条拟合线（L0 上、L1 左、L2 下、L3 右）
        for (int j = 0; j < 4; ++j) {   // 20261007 ZJH 四条线逐条找
            const bv::BvLineSpec spec = bv::followedLineSpec(f.vecLines[j], ptP, dTheta, pose.ptO, false);   // 20261007 ZJH 随动
            // 20261007 ZJH 找线（105 的辅助点求取在 BV 里整段注释掉了：不取辅助点，无参与点也不判失败，与 BV 同）
            const bv::BvLineResult res = bv::findLine(view, spec);
            appendFitPoints(&out.ov, res.vecPts);                                         // 20261007 ZJH 拟合点
            if (!res.bOk) return failOut(out, -31 - j, QCoreApplication::translate("BvFineStage", "找线 %1：拟合点不足 2 个").arg(j + 1));   // 20261007 ZJH −31−j
            lines[j].ptP1 = bv::toQPoint(res.ptP1);                                       // 20261007 ZJH 端点 1
            lines[j].ptP2 = bv::toQPoint(res.ptP2);                                       // 20261007 ZJH 端点 2
            out.ov.push_back(polyline({lines[j].ptP1, lines[j].ptP2}, abi::OverlayColor::Ok));   // 20261007 ZJH 拟合线段
        }
        QPointF p[4];                                                                     // 20261007 ZJH 四角 P0..P3
        const int kPairs[4][2] = {{0, 1}, {1, 2}, {2, 3}, {3, 0}};                        // 20261007 ZJH P0=L0∩L1、P1=L1∩L2、P2=L2∩L3、P3=L3∩L0
        for (int k = 0; k < 4; ++k) {   // 20261007 ZJH 四个交点
            if (!crossOf(lines[kPairs[k][0]], lines[kPairs[k][1]], &p[k]))   // 20261007 ZJH 平行：求不出
                return failOut(out, -35, QCoreApplication::translate("BvFineStage", "直线 %1 与直线 %2 平行，求不出交点").arg(kPairs[k][0] + 1).arg(kPairs[k][1] + 1));   // 20261007 ZJH −35
        }
        const double dAng06 = pose.bNoRough ? 0.0 : dTheta;                               // 20261007 ZJH 模式 0–6 的角：粗定位角（无粗定位 0）
        out.dScore = dScore;                                                              // 20261007 ZJH 粗定位分数（无粗定位 1.0）
        out.dAngle = dAng06;                                                              // 20261007 ZJH 缺省角
        QPointF ptMain;                                                                   // 20261007 ZJH 主点
        switch (f.nCornerResult) {   // 20261007 ZJH 11 种输出
        case 0:   // 20261007 ZJH （直线12交点）与（直线34交点）：P0 + Aux0 = P2
            ptMain = p[0];   // 20261007 ZJH 主点 P0
            out.arrAux[0] = p[2];   // 20261007 ZJH Aux0 = P2
            out.nAuxMask = 0x1;   // 20261007 ZJH 只写 aux0
            // 20261007 ZJH AuxAngle0：区域版 = 粗定位角；几何版 BV 没写（0，X-73【兼】，开关 fix105AuxAngle 写）；无粗定位 0
            out.arrAuxAngle[0] = (!pose.bNoRough && (pose.mode == bv::BvRoughMode::Region || compat.bFix105AuxAngle)) ? dTheta : 0.0;
            break;
        case 1:   // 20261007 ZJH 四条直线交点：主点 = 粗定位位置 P（无粗定位 P0），Aux0..3 = P0..P3、辅助角全 0
            ptMain = pose.bNoRough ? p[0] : pose.ptP;   // 20261007 ZJH 主点
            for (int k = 0; k < 4; ++k) out.arrAux[static_cast<size_t>(k)] = p[k];   // 20261007 ZJH Aux0..3 = 四角
            out.nAuxMask = 0xF;   // 20261007 ZJH 四个都写
            break;
        case 2:   // 20261007 ZJH 矩形中心
            ptMain = (p[0] + p[1] + p[2] + p[3]) / 4.0;   // 20261007 ZJH 四角平均
            break;
        case 3: ptMain = p[0]; break;   // 20261007 ZJH 左上
        case 4: ptMain = p[3]; break;   // 20261007 ZJH 右上
        case 5: ptMain = p[1]; break;   // 20261007 ZJH 左下
        case 6: ptMain = p[2]; break;   // 20261007 ZJH 右下
        case 7:    // 20261007 ZJH 上边中点，角 = 线 0 方向 SignedNorm [−180, 180)
            ptMain = (p[0] + p[3]) / 2.0; out.dAngle = bv::signedNormDeg(lines[0].rotDeg()); break;   // 20261007 ZJH 上边中点、线 0 方向
        case 8:    // 20261007 ZJH 左边中点，线 1
            ptMain = (p[0] + p[1]) / 2.0; out.dAngle = bv::signedNormDeg(lines[1].rotDeg()); break;   // 20261007 ZJH 左边中点、线 1 方向
        case 9:    // 20261007 ZJH 下边中点，线 2
            ptMain = (p[1] + p[2]) / 2.0; out.dAngle = bv::signedNormDeg(lines[2].rotDeg()); break;   // 20261007 ZJH 下边中点、线 2 方向
        case 10:   // 20261007 ZJH 右边中点，线 3
            ptMain = (p[2] + p[3]) / 2.0; out.dAngle = bv::signedNormDeg(lines[3].rotDeg()); break;   // 20261007 ZJH 右边中点、线 3 方向
        default:   // 20261007 ZJH 不认识的模式：校验已拦（BV 推一个全 0 结果）
            return failOut(out, 0, QCoreApplication::translate("BvFineStage", "输出模式 %1 不认识").arg(f.nCornerResult));   // 20261007 ZJH 码 0
        }
        out.dX = ptMain.x(); out.dY = ptMain.y();                                         // 20261007 ZJH 主点
        break;
    }
    // ---------------------------------------------------------------- 302 角圆组合
    case bv::kBvToolType302: {
        if (f.vecLines.size() < 2) return failOut(out, -31, QCoreApplication::translate("BvFineStage", "角圆组合要 2 条找线"));   // 20261007 ZJH 防御
        FitLine lines[2];                                                                 // 20261007 ZJH 两条拟合线
        bv::BvPt aux[2];                                                                  // 20261007 ZJH 两个辅助点
        for (int j = 0; j < 2; ++j) {   // 20261007 ZJH 两条线逐条找
            const bv::BvLineSpec spec = bv::followedLineSpec(f.vecLines[j], ptP, dTheta, pose.ptO, false);   // 20261007 ZJH 随动
            bv::BvPt s, e;                                                                // 20261007 ZJH 首末点（不用）
            if (!runLine(view, spec, j, &lines[j], &aux[j], &s, &e, &out.ov, &strWhy, compat.bShowCalipers)) return failOut(out, -31 - j, strWhy);   // 20261007 ZJH −31−j
        }
        QPointF ptX;                                                                      // 20261007 ZJH 交点
        if (!crossOf(lines[0], lines[1], &ptX)) return failOut(out, -35, QCoreApplication::translate("BvFineStage", "两条线平行，求不出交点"));   // 20261007 ZJH −35（不查 bIntersect）
        const bv::BvCircleSpec spec = bv::followedCircleSpec(f.circle, ptP, dTheta, pose.ptO);   // 20261007 ZJH 圆心与起始角随动
        QPointF ptC;                                                                      // 20261007 ZJH 圆心
        double dR = 0.0;                                                                  // 20261007 ZJH 半径
        // 20261007 ZJH 找圆失败一律 −41（BV 几何版 −41−j；区域版 / 无粗定位版误报 −31−j，X-72 错误码【修】）
        if (!runCircle(view, spec, &ptC, &dR, &out.ov, &strWhy, compat.bShowCalipers)) return failOut(out, -41, strWhy);  // 20261007 ZJH 找圆失败 −41
        out.dX = ptX.x(); out.dY = ptX.y();                                               // 20261007 ZJH 主点 = 交点
        out.dAngle = dTheta;                                                              // 20261007 ZJH 粗定位角（无粗定位 0）
        out.dScore = dScore;                                                              // 20261007 ZJH 粗定位分数（无粗定位 1.0）
        out.arrAux[0] = bv::toQPoint(aux[0]);                                             // 20261007 ZJH Aux0
        out.arrAux[1] = bv::toQPoint(aux[1]);                                             // 20261007 ZJH Aux1
        out.nAuxMask = 0x3;                                                               // 20261007 ZJH aux0 | aux1
        // 20261007 ZJH Aux2 = 圆心：只有几何版写（X-72【兼】）；开关 fix302Aux2 打开时区域版 / 无粗定位版也写
        if ((!pose.bNoRough && pose.mode == bv::BvRoughMode::Geometry) || compat.bFix302Aux2) {
            out.arrAux[2] = ptC;                                                          // 20261007 ZJH 圆心
            out.nAuxMask |= 0x4;                                                          // 20261007 ZJH aux2
        }
        break;
    }
    default:   // 20261007 ZJH 不认识的工具类型
        return failOut(out, 0, QCoreApplication::translate("BvFineStage", "工具类型 %1 没有精定位段").arg(nToolType));   // 20261007 ZJH 防御
    }
    out.bOk = true;   // 20261007 ZJH 成功
    return out;       // 20261007 ZJH 交回
}

}   // namespace quartz::tools
