// 20261026 ZJH P2-t5：点选擦边（规则见 TemplateErase.h）
#include "TemplateErase.h"

#include "TemplateArtifacts.h"   // readModelSummary（训练域重心 + 原点偏移）

#include <QFile>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <limits>

namespace quartz::ui {

bool nearestContourPoint(const QVector<QVector<QPointF>>& contours, double dRow, double dCol, int* pContour, int* pIndex, double* pDist) {
    double dBest = std::numeric_limits<double>::infinity();   // 20261026 ZJH 最近距离
    int nBestC = -1, nBestI = -1;                              // 20261026 ZJH 最近的条号与点下标
    for (int c = 0; c < contours.size(); ++c) {
        const QVector<QPointF>& pts = contours.at(c);
        for (int i = 0; i < pts.size(); ++i) {
            const double d = std::hypot(pts.at(i).y() - dRow, pts.at(i).x() - dCol);   // 20261026 ZJH x = 列、y = 行
            if (d < dBest) {
                dBest = d;
                nBestC = c;
                nBestI = i;
            }
        }
    }
    if (nBestC < 0) return false;   // 20261026 ZJH 一个点都没有
    if (pContour) *pContour = nBestC;
    if (pIndex) *pIndex = nBestI;
    if (pDist) *pDist = dBest;
    return true;   // 20261026 ZJH 找到
}

double polylineLength(const QVector<QPointF>& pts) {
    double d = 0.0;   // 20261026 ZJH 累计长度
    for (int i = 1; i < pts.size(); ++i) d += std::hypot(pts.at(i).x() - pts.at(i - 1).x(), pts.at(i).y() - pts.at(i - 1).y());
    return d;
}

QVector<QPointF> contourSegmentAround(const QVector<QPointF>& pts, int nIndex, double dHalfLen, double dShortLen, bool* pWhole) {
    if (pWhole) *pWhole = false;
    if (pts.isEmpty() || nIndex < 0 || nIndex >= pts.size()) return {};   // 20261026 ZJH 下标不对
    if (polylineLength(pts) <= dShortLen) {   // 20261026 ZJH 短的：整条
        if (pWhole) *pWhole = true;
        return pts;
    }
    // 20261026 ZJH 往前、往后各走到弧长 dHalfLen 为止（含跨过界的那个点，段长略大于 2 × dHalfLen）
    int nLo = nIndex;   // 20261026 ZJH 起点下标
    double dAcc = 0.0;  // 20261026 ZJH 已走的弧长
    while (nLo > 0 && dAcc < dHalfLen) {
        dAcc += std::hypot(pts.at(nLo).x() - pts.at(nLo - 1).x(), pts.at(nLo).y() - pts.at(nLo - 1).y());
        --nLo;
    }
    int nHi = nIndex;   // 20261026 ZJH 终点下标
    dAcc = 0.0;
    while (nHi < pts.size() - 1 && dAcc < dHalfLen) {
        dAcc += std::hypot(pts.at(nHi + 1).x() - pts.at(nHi).x(), pts.at(nHi + 1).y() - pts.at(nHi).y());
        ++nHi;
    }
    return pts.mid(nLo, nHi - nLo + 1);   // 20261026 ZJH 那一段
}

HalconCpp::HRegion eraseBandOf(const QVector<QPointF>& seg, double dBand) {
    if (seg.size() < 2) return HalconCpp::HRegion();   // 20261026 ZJH 不成线
    HalconCpp::HTuple htRows, htCols;   // 20261026 ZJH 折线的行列
    for (const QPointF& p : seg) {
        htRows.Append(p.y());
        htCols.Append(p.x());
    }
    HalconCpp::HXLDCont cont;
    cont.GenContourPolygonXld(htRows, htCols);
    // 20261026 ZJH 折线 → 区域（只画边缘那一圈像素）→ 圆膨胀成带
    return cont.GenRegionContourXld("margin").DilationCircle(dBand + 0.5);
}

QVector<QVector<QPointF>> loadReferenceContourPoints(const QString& strStem) {
    const QJsonObject o = readModelSummary(strStem);   // 20261026 ZJH 训练摘要
    if (!o.contains(QLatin1String("domainCentroidRow")) || !o.contains(QLatin1String("domainCentroidCol"))) return {};   // 20261026 ZJH 不是轮廓方言
    const QString strContours = strStem + QStringLiteral(".contours.hobj");
    if (!QFile::exists(strContours)) return {};
    const double dRefRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();   // 20261026 ZJH 同 loadReferenceContours
    const double dRefCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();
    QVector<QVector<QPointF>> out;   // 20261026 ZJH 交回的点列
    try {
        HalconCpp::HXLDCont cont;
        cont.ReadObject(strContours.toStdString().c_str());
        const Hlong nCount = cont.CountObj();
        for (Hlong i = 1; i <= nCount; ++i) {   // 20261026 ZJH select_obj 是 1 起
            HalconCpp::HTuple htRows, htCols;
            cont.SelectObj(i).GetContourXld(&htRows, &htCols);
            QVector<QPointF> pts;
            pts.reserve(static_cast<int>(htRows.Length()));
            for (Hlong k = 0; k < htRows.Length(); ++k) pts.push_back(QPointF(htCols[k].D() + dRefCol, htRows[k].D() + dRefRow));
            out.push_back(pts);
        }
    } catch (...) {
        return {};   // 20261026 ZJH 读坏了（正在重训等）
    }
    return out;
}

}   // namespace quartz::ui
