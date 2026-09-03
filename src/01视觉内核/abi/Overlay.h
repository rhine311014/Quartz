#pragma once
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace quartz::abi {

enum class OverlayKind  { Polyline, Circle, Rect, Text };
enum class OverlayColor { Ok, Ng, Info };   // 20260903 ZJH 语义色不是 RGB：界面定绿/红/青，算子只说「这是通过的还是不通过的」

// 20260903 ZJH 叠加图元（S1 设计 §2.3）：算子在 run() 里把 XLD 轮廓用 get_contour_xld 抽成点序列放进来，主线程永远看不到
// HALCON 对象；坐标是原图像素坐标（col = x, row = y）。header-only，不进 abi 导出表（kAbiVersion 保持 2）
struct OverlayItem {
    QString          strNode;                          // 打包时填
    OverlayKind      kind = OverlayKind::Polyline;
    OverlayColor     color = OverlayColor::Info;
    QVector<QPointF> pts;                              // Polyline：顶点序列；Rect：左上、右上、右下、左下；Text：锚点
    double           dRow = 0.0, dCol = 0.0, dRadius = 0.0;   // Circle
    QString          strText;                          // Text

    QVariantMap toVariant() const {
        QVariantMap m;
        m.insert(QStringLiteral("type"), static_cast<int>(kind));
        m.insert(QStringLiteral("color"), static_cast<int>(color));
        QVariantList lstPts;   // 20260903 ZJH 扁平 [x0,y0,x1,y1,…]：QVariantList 装 double 最省事，不依赖 QPointF 的元类型
        for (const QPointF& p : pts) { lstPts.push_back(p.x()); lstPts.push_back(p.y()); }
        m.insert(QStringLiteral("pts"), lstPts);
        m.insert(QStringLiteral("row"), dRow);
        m.insert(QStringLiteral("col"), dCol);
        m.insert(QStringLiteral("radius"), dRadius);
        m.insert(QStringLiteral("text"), strText);
        return m;
    }
    static OverlayItem fromVariant(const QVariantMap& m) {
        OverlayItem it;
        it.kind = static_cast<OverlayKind>(m.value(QStringLiteral("type"), 0).toInt());
        it.color = static_cast<OverlayColor>(m.value(QStringLiteral("color"), 2).toInt());
        const QVariantList lstPts = m.value(QStringLiteral("pts")).toList();
        for (int i = 0; i + 1 < lstPts.size(); i += 2) it.pts.push_back(QPointF(lstPts[i].toDouble(), lstPts[i + 1].toDouble()));
        it.dRow = m.value(QStringLiteral("row"), 0.0).toDouble();
        it.dCol = m.value(QStringLiteral("col"), 0.0).toDouble();
        it.dRadius = m.value(QStringLiteral("radius"), 0.0).toDouble();
        it.strText = m.value(QStringLiteral("text")).toString();
        return it;
    }
};

inline QVariantList overlaysToList(const QVector<OverlayItem>& vec) {
    QVariantList lst;
    for (const OverlayItem& it : vec) lst.push_back(it.toVariant());
    return lst;
}
inline QVector<OverlayItem> overlaysFromList(const QVariantList& lst) {
    QVector<OverlayItem> vec;
    for (const QVariant& v : lst) vec.push_back(OverlayItem::fromVariant(v.toMap()));
    return vec;
}

}
