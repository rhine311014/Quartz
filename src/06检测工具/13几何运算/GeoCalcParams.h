#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {
// 20260905 ZJH 几何运算参数（T1 设计 §6）：两个上游元素（节点名+类型）、度量种类、判定上下限；
// 本工具不吃图、不碰 HALCON，没有 imageFrom、没有 ROI
class GeoCalcParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);
    QString nodeA() const { return m_strNodeA; }
    QString kindA() const { return m_strKindA; }
    QString nodeB() const { return m_strNodeB; }
    QString kindB() const { return m_strKindB; }
    QString measure() const { return m_strMeasure; }
    double  valueMin() const { return m_dValueMin; }
    double  valueMax() const { return m_dValueMax; }
private:
    QString m_strNodeA;
    QString m_strKindA = QStringLiteral("point");
    QString m_strNodeB;
    QString m_strKindB = QStringLiteral("line");
    QString m_strMeasure = QStringLiteral("distance");
    // 20260905 ZJH 哨兵参数：∓1e9 视为「不限」，见 CheckItem::unlimited；varMin/varMax 必须与哨兵值本身相等，
    // 不能钳成「合理」的较小值——否则 FlowEngine 的两级 validate() 会把哨兵静默钳掉（Task 3 踩过的坑）
    double  m_dValueMin = -1e9, m_dValueMax = 1e9;
};
}
