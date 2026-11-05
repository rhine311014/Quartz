// 20261026 ZJH P2-t5：点选擦边（规则见 TemplateErase.h）
#include "TemplateErase.h"

#include "TemplateArtifacts.h"   // readModelSummary（训练域重心 + 原点偏移）

#include <QFile>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <limits>

namespace quartz::ui {

// 20261031 ZJH 在多条轮廓里找离点击处最近的点，写回条号、点下标与距离
bool nearestContourPoint(const QVector<QVector<QPointF>>& contours, double dRow, double dCol, int* pContour, int* pIndex, double* pDist) {
    double dBest = std::numeric_limits<double>::infinity();   // 20261026 ZJH 最近距离
    int nBestC = -1, nBestI = -1;                              // 20261026 ZJH 最近的条号与点下标
    // 20261031 ZJH 逐条轮廓找
    for (int c = 0; c < contours.size(); ++c) {
        const QVector<QPointF>& pts = contours.at(c);          // 20261031 ZJH 这一条的点列
        // 20261031 ZJH 逐点算到点击处的距离
        for (int i = 0; i < pts.size(); ++i) {
            const double d = std::hypot(pts.at(i).y() - dRow, pts.at(i).x() - dCol);   // 20261026 ZJH x = 列、y = 行
            if (d < dBest) {  // 20261031 ZJH 比目前最近的还近就记下
                dBest = d;    // 20261031 ZJH 更新最近距离
                nBestC = c;   // 20261031 ZJH 记下条号
                nBestI = i;   // 20261031 ZJH 记下点下标
            }
        }
    }
    if (nBestC < 0) return false;   // 20261026 ZJH 一个点都没有
    if (pContour) *pContour = nBestC;  // 20261031 ZJH 调用方要条号才写
    if (pIndex) *pIndex = nBestI;      // 20261031 ZJH 调用方要点下标才写
    if (pDist) *pDist = dBest;         // 20261031 ZJH 调用方要距离才写
    return true;   // 20261026 ZJH 找到
}

// 20261031 ZJH 折线总长：相邻两点距离累加
double polylineLength(const QVector<QPointF>& pts) {
    double d = 0.0;   // 20261026 ZJH 累计长度
    for (int i = 1; i < pts.size(); ++i) d += std::hypot(pts.at(i).x() - pts.at(i - 1).x(), pts.at(i).y() - pts.at(i - 1).y());  // 20261031 ZJH 从第二个点起，加上与前一点的距离
    return d;         // 20261031 ZJH 交回总长（像素）
}

// 20261031 ZJH 取第 nIndex 个点周围要擦的那一段：短轮廓整条，长的沿弧长两边各取半长
QVector<QPointF> contourSegmentAround(const QVector<QPointF>& pts, int nIndex, double dHalfLen, double dShortLen, bool* pWhole) {
    if (pWhole) *pWhole = false;              // 20261031 ZJH 先当不是整条
    if (pts.isEmpty() || nIndex < 0 || nIndex >= pts.size()) return {};   // 20261026 ZJH 下标不对
    if (polylineLength(pts) <= dShortLen) {   // 20261026 ZJH 短的：整条
        if (pWhole) *pWhole = true;           // 20261031 ZJH 告诉调用方擦的是整条
        return pts;     // 20261031 ZJH 整条交回
    }
    // 20261026 ZJH 往前、往后各走到弧长 dHalfLen 为止（含跨过界的那个点，段长略大于 2 × dHalfLen）
    int nLo = nIndex;   // 20261026 ZJH 起点下标
    double dAcc = 0.0;  // 20261026 ZJH 已走的弧长
    // 20261031 ZJH 往前走：到头或弧长够了就停
    while (nLo > 0 && dAcc < dHalfLen) {
        dAcc += std::hypot(pts.at(nLo).x() - pts.at(nLo - 1).x(), pts.at(nLo).y() - pts.at(nLo - 1).y());  // 20261031 ZJH 加上这一步的弧长
        --nLo;          // 20261031 ZJH 起点往前挪一个点
    }
    int nHi = nIndex;   // 20261026 ZJH 终点下标
    dAcc = 0.0;         // 20261031 ZJH 往后走之前清零已走的弧长
    // 20261031 ZJH 往后走：到尾或弧长够了就停
    while (nHi < pts.size() - 1 && dAcc < dHalfLen) {
        dAcc += std::hypot(pts.at(nHi + 1).x() - pts.at(nHi).x(), pts.at(nHi + 1).y() - pts.at(nHi).y());  // 20261031 ZJH 加上这一步的弧长
        ++nHi;          // 20261031 ZJH 终点往后挪一个点
    }
    return pts.mid(nLo, nHi - nLo + 1);   // 20261026 ZJH 那一段
}

// 20261031 ZJH 把要擦的那段折线膨胀成带状区域，供并进掩模
HalconCpp::HRegion eraseBandOf(const QVector<QPointF>& seg, double dBand) {
    if (seg.size() < 2) return HalconCpp::HRegion();   // 20261026 ZJH 不成线
    HalconCpp::HTuple htRows, htCols;   // 20261026 ZJH 折线的行列
    // 20261031 ZJH 点列拆成 HALCON 的行、列两组
    for (const QPointF& p : seg) {
        htRows.Append(p.y());           // 20261031 ZJH 行 = y
        htCols.Append(p.x());           // 20261031 ZJH 列 = x
    }
    HalconCpp::HXLDCont cont;           // 20261031 ZJH 折线轮廓
    cont.GenContourPolygonXld(htRows, htCols);  // 20261031 ZJH 由行列点生成折线（不闭合）
    // 20261026 ZJH 折线 → 区域（只画边缘那一圈像素）→ 圆膨胀成带
    return cont.GenRegionContourXld("margin").DilationCircle(dBand + 0.5);
}

// 20261031 ZJH 读参考轮廓的点列，并平移到参考图坐标上
QVector<QVector<QPointF>> loadReferenceContourPoints(const QString& strStem) {
    const QJsonObject o = readModelSummary(strStem);   // 20261026 ZJH 训练摘要
    if (!o.contains(QLatin1String("domainCentroidRow")) || !o.contains(QLatin1String("domainCentroidCol"))) return {};   // 20261026 ZJH 不是轮廓方言
    const QString strContours = strStem + QStringLiteral(".contours.hobj");  // 20261031 ZJH 轮廓文件：与训练摘要同一个前缀
    if (!QFile::exists(strContours)) return {};        // 20261031 ZJH 没有轮廓文件就交回空
    const double dRefRow = o.value("domainCentroidRow").toDouble() + o.value("originRow").toDouble();   // 20261026 ZJH 同 loadReferenceContours
    const double dRefCol = o.value("domainCentroidCol").toDouble() + o.value("originCol").toDouble();   // 20261031 ZJH 参考列 = 训练域重心列 + 原点列偏移
    QVector<QVector<QPointF>> out;   // 20261026 ZJH 交回的点列
    try {  // 20261031 ZJH 读文件与取轮廓都可能抛 HALCON 异常
        HalconCpp::HXLDCont cont;    // 20261031 ZJH 文件里的多条轮廓
        cont.ReadObject(strContours.toStdString().c_str());  // 20261031 ZJH 从盘上读入轮廓对象
        const Hlong nCount = cont.CountObj();   // 20261031 ZJH 一共几条
        for (Hlong i = 1; i <= nCount; ++i) {   // 20261026 ZJH select_obj 是 1 起
            HalconCpp::HTuple htRows, htCols;   // 20261031 ZJH 这一条的行、列
            cont.SelectObj(i).GetContourXld(&htRows, &htCols);  // 20261031 ZJH 取出第 i 条的点
            QVector<QPointF> pts;               // 20261031 ZJH 这一条换成 QPointF 的点列
            pts.reserve(static_cast<int>(htRows.Length()));     // 20261031 ZJH 预先留好点数
            // 20261031 ZJH 逐点平移到参考图上（x = 列、y = 行）
            for (Hlong k = 0; k < htRows.Length(); ++k) pts.push_back(QPointF(htCols[k].D() + dRefCol, htRows[k].D() + dRefRow));
            out.push_back(pts);                 // 20261031 ZJH 收下这一条
        }
    } catch (...) {  // 20261031 ZJH 任何异常都接住
        return {};   // 20261026 ZJH 读坏了（正在重训等）
    }
    return out;      // 20261031 ZJH 交回各条轮廓的点列
}

}   // namespace quartz::ui
