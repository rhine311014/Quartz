// 20260928 ZJH ⑤b P6a：「穴位」页的纯逻辑（见 CavityTeach.h 头注）
#include "CavityTeach.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <cmath>
#include <limits>

namespace quartz::ui {

namespace {
// 20260928 ZJH 两位小数（穴位只为认件，不是测量值；JSON 短一些、人也看得懂）
double round2(double d) { return std::round(d * 100.0) / 100.0; }

// 20260928 ZJH 位姿六元组可用：恰好 6 个有限数
bool poseUsable(const QVariantList& lstPose) {
    if (lstPose.size() != 6) return false;
    return std::all_of(lstPose.cbegin(), lstPose.cend(), [](const QVariant& v) { return std::isfinite(v.toDouble()); });
}

double distanceOf(const CavityPt& a, const CavityPt& b) { return std::hypot(a.dRow - b.dRow, a.dCol - b.dCol); }
}   // namespace

QVector<CavityPt> numberCavities(const QVector<CavityPt>& vec, CavityOrder order, CavityCorner corner, double dBand) {
    const bool bRowMajor = order == CavityOrder::RowMajor;                                  // 先行后列：按行分带
    const bool bTop = corner == CavityCorner::TopLeft || corner == CavityCorner::TopRight;   // 行从上往下数
    const bool bLeft = corner == CavityCorner::TopLeft || corner == CavityCorner::BottomLeft;   // 列从左往右数
    const auto mainOf = [bRowMajor](const CavityPt& p) { return bRowMajor ? p.dRow : p.dCol; };    // 分带的坐标
    const auto crossOf = [bRowMajor](const CavityPt& p) { return bRowMajor ? p.dCol : p.dRow; };   // 带内排序的坐标
    const bool bMainAsc = bRowMajor ? bTop : bLeft;    // 带的先后：先行后列看上下、先列后行看左右
    const bool bCrossAsc = bRowMajor ? bLeft : bTop;   // 带内的先后
    // ① 按分带坐标升序，聚类：与本带第一个的差 < dBand 就归本带（件摆得不齐时同一行不出锯齿）
    QVector<CavityPt> vecSorted = vec;
    std::stable_sort(vecSorted.begin(), vecSorted.end(), [&mainOf](const CavityPt& a, const CavityPt& b) { return mainOf(a) < mainOf(b); });
    QVector<QVector<CavityPt>> vecBands;   // 一带一组
    for (const CavityPt& p : vecSorted) {
        if (vecBands.isEmpty() || !(mainOf(p) - mainOf(vecBands.last().first()) < dBand)) vecBands.push_back({p});   // 另起一带
        else vecBands.last().push_back(p);                                                                              // 归本带
    }
    // ② 带的先后按起点角；带内按起点角的另一个方向
    if (!bMainAsc) std::reverse(vecBands.begin(), vecBands.end());
    QVector<CavityPt> vecOut;
    for (QVector<CavityPt>& band : vecBands) {
        std::stable_sort(band.begin(), band.end(), [&crossOf, bCrossAsc](const CavityPt& a, const CavityPt& b) {
            return bCrossAsc ? crossOf(a) < crossOf(b) : crossOf(a) > crossOf(b);
        });
        vecOut += band;
    }
    return vecOut;   // 数组顺序即穴位号
}

QVector<CavityPt> parseCavityJson(const QString& strJson) {
    QVector<CavityPt> vec;
    const QJsonArray arr = QJsonDocument::fromJson(strJson.toUtf8()).array();   // 坏 JSON 得空数组
    for (const QJsonValue& v : arr) {
        const QJsonObject o = v.toObject();
        if (!o.contains(QStringLiteral("r")) || !o.contains(QStringLiteral("c"))) continue;   // 缺坐标：不认（与算子同口径）
        vec.push_back(CavityPt{o.value(QStringLiteral("r")).toDouble(), o.value(QStringLiteral("c")).toDouble()});
    }
    return vec;
}

QString cavityJson(const QVector<CavityPt>& vec) {
    QJsonArray arr;
    for (const CavityPt& p : vec) arr.append(QJsonObject{{QStringLiteral("r"), round2(p.dRow)}, {QStringLiteral("c"), round2(p.dCol)}});
    return QString::fromUtf8(QJsonDocument(arr).toJson(QJsonDocument::Compact));
}

CavityPt applyPose(const QVariantList& lstPose, const CavityPt& pt) {
    if (!poseUsable(lstPose)) return pt;   // 坏六元组：按单位阵
    const double a = lstPose[0].toDouble(), b = lstPose[1].toDouble(), c = lstPose[2].toDouble();
    const double d = lstPose[3].toDouble(), e = lstPose[4].toDouble(), f = lstPose[5].toDouble();
    return CavityPt{a * pt.dRow + b * pt.dCol + c, d * pt.dRow + e * pt.dCol + f};   // HALCON 的 x 是行
}

bool invertPose(const QVariantList& lstPose, QVariantList* pInv) {
    if (!poseUsable(lstPose)) return false;
    const double a = lstPose[0].toDouble(), b = lstPose[1].toDouble(), c = lstPose[2].toDouble();
    const double d = lstPose[3].toDouble(), e = lstPose[4].toDouble(), f = lstPose[5].toDouble();
    const double dDet = a * e - b * d;                 // 线性部分的行列式
    if (std::abs(dDet) < 1e-12) return false;          // 不可逆（退化成一条线 / 一个点）
    if (pInv) {
        // [[a b][d e]]⁻¹ = [[e −b][−d a]] / det；平移 = −A⁻¹·t
        *pInv = QVariantList{e / dDet, -b / dDet, (b * f - e * c) / dDet, -d / dDet, a / dDet, (d * c - a * f) / dDet};
    }
    return true;
}

QVector<CavityPt> toReference(const QVector<CavityPt>& vecImage, const QVariantList& lstInputBase) {
    QVariantList lstInv;   // inv(输入基准)
    if (!invertPose(lstInputBase, &lstInv)) return vecImage;   // 没有 / 坏 / 不可逆：按单位阵（第一级匹配没有上游基准就是这样）
    QVector<CavityPt> vecOut;
    vecOut.reserve(vecImage.size());
    for (const CavityPt& p : vecImage) vecOut.push_back(applyPose(lstInv, p));
    return vecOut;
}

bool addCavity(QVector<CavityPt>* pVec, const CavityPt& pt, double dMinGap) {
    if (!pVec || !std::isfinite(pt.dRow) || !std::isfinite(pt.dCol)) return false;   // NaN 位置不加
    for (const CavityPt& q : *pVec) {
        if (distanceOf(q, pt) < dMinGap) return false;   // 与已有的穴重合：拒
    }
    pVec->push_back(pt);
    return true;
}

int mergeNewCavities(QVector<CavityPt>* pVec, const QVector<CavityPt>& vecFound, double dMinGap) {
    int nAdded = 0;   // 补了几个
    for (const CavityPt& p : vecFound) {
        if (addCavity(pVec, p, dMinGap)) ++nAdded;   // 接在末尾：已有编号不动
    }
    return nAdded;
}

double halfMinSpacing(const QVector<CavityPt>& vec) {
    if (vec.size() < 2) return 0.0;
    double dMin = std::numeric_limits<double>::infinity();
    for (int i = 0; i < vec.size(); ++i) {
        for (int j = i + 1; j < vec.size(); ++j) dMin = std::min(dMin, distanceOf(vec[i], vec[j]));   // 两两比，穴位数几十个
    }
    return dMin / 2.0;
}

}   // namespace quartz::ui
