#pragma once
#include <QPointF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>

namespace quartz::abi {

enum class OverlayKind  { Polyline, Circle, Rect, Text };  // 20261031 ZJH 图元种类：折线、圆、矩形、文字
enum class OverlayColor { Ok, Ng, Info };   // 20260903 ZJH 语义色不是 RGB：界面定绿/红/青，算子只说「这是通过的还是不通过的」

// 20260903 ZJH 叠加图元（S1 设计 §2.3）：算子在 run() 里把 XLD 轮廓用 get_contour_xld 抽成点序列放进来，主线程永远看不到
// HALCON 对象；坐标是原图像素坐标（col = x, row = y）。header-only，不进 abi 导出表（kAbiVersion 不动）
struct OverlayItem {
    QString          strNode;                          // 打包时填
    OverlayKind      kind = OverlayKind::Polyline;     // 20261031 ZJH 图元种类，缺省折线
    OverlayColor     color = OverlayColor::Info;       // 20261031 ZJH 语义色，缺省「信息」
    QVector<QPointF> pts;                              // Polyline：顶点序列；Rect：左上、右上、右下、左下；Text：锚点
    double           dRow = 0.0, dCol = 0.0, dRadius = 0.0;   // Circle
    QString          strText;                          // Text

    // 20261031 ZJH 转成 QVariantMap 放进结果表，跨线程传给界面
    QVariantMap toVariant() const {
        QVariantMap m;         // 20261031 ZJH 输出的键值表
        m.insert(QStringLiteral("type"), static_cast<int>(kind));  // 20261031 ZJH 种类按整数存
        m.insert(QStringLiteral("color"), static_cast<int>(color));  // 20261031 ZJH 语义色按整数存
        QVariantList lstPts;   // 20260903 ZJH 扁平 [x0,y0,x1,y1,…]：QVariantList 装 double 最省事，不依赖 QPointF 的元类型
        for (const QPointF& p : pts) { lstPts.push_back(p.x()); lstPts.push_back(p.y()); }  // 20261031 ZJH 每个点依次压入 x、y
        m.insert(QStringLiteral("pts"), lstPts);                     // 20261031 ZJH 扁平点序列
        m.insert(QStringLiteral("row"), dRow);                       // 20261031 ZJH 圆心行
        m.insert(QStringLiteral("col"), dCol);                       // 20261031 ZJH 圆心列
        m.insert(QStringLiteral("radius"), dRadius);                 // 20261031 ZJH 半径
        m.insert(QStringLiteral("text"), strText);                   // 20261031 ZJH 文字内容
        return m;  // 20261031 ZJH 返回打包好的表
    }
    // 20261031 ZJH 从 QVariantMap 还原一个图元，缺键取缺省
    static OverlayItem fromVariant(const QVariantMap& m) {
        OverlayItem it;  // 20261031 ZJH 还原出的图元
        it.kind = static_cast<OverlayKind>(m.value(QStringLiteral("type"), 0).toInt());  // 20261031 ZJH 种类，缺键当折线
        it.color = static_cast<OverlayColor>(m.value(QStringLiteral("color"), 2).toInt());  // 20261031 ZJH 语义色，缺键当「信息」（取值 2）
        const QVariantList lstPts = m.value(QStringLiteral("pts")).toList();                // 20261031 ZJH 扁平点序列
        for (int i = 0; i + 1 < lstPts.size(); i += 2) it.pts.push_back(QPointF(lstPts[i].toDouble(), lstPts[i + 1].toDouble()));  // 20261031 ZJH 两个一组还原成点，落单的尾数丢掉
        it.dRow = m.value(QStringLiteral("row"), 0.0).toDouble();  // 20261031 ZJH 圆心行
        it.dCol = m.value(QStringLiteral("col"), 0.0).toDouble();  // 20261031 ZJH 圆心列
        it.dRadius = m.value(QStringLiteral("radius"), 0.0).toDouble();  // 20261031 ZJH 半径
        it.strText = m.value(QStringLiteral("text")).toString();         // 20261031 ZJH 文字内容
        return it;  // 20261031 ZJH 返回还原好的图元
    }
};

// 20261031 ZJH 一组图元打包成列表，存结果表的 overlay 字段
inline QVariantList overlaysToList(const QVector<OverlayItem>& vec) {
    QVariantList lst;  // 20261031 ZJH 输出列表
    for (const OverlayItem& it : vec) lst.push_back(it.toVariant());  // 20261031 ZJH 逐个转成表压入
    return lst;        // 20261031 ZJH 返回列表
}
// 20261031 ZJH 从结果表里的列表还原一组图元
inline QVector<OverlayItem> overlaysFromList(const QVariantList& lst) {
    QVector<OverlayItem> vec;  // 20261031 ZJH 输出的图元组
    for (const QVariant& v : lst) vec.push_back(OverlayItem::fromVariant(v.toMap()));  // 20261031 ZJH 逐个元素当表还原
    return vec;                // 20261031 ZJH 返回还原好的图元组
}

}
