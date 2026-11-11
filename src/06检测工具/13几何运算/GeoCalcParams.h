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
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表，全进程共用一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验参数集后写进成员，校验不过返回假
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数写进配方 JSON
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 恢复，走同一条校验
    QString nodeA() const { return m_strNodeA; }    // 20261031 ZJH 元素 A 所在的上游节点名
    QString kindA() const { return m_strKindA; }    // 20261031 ZJH 元素 A 的类型：point / line / circle
    QString nodeB() const { return m_strNodeB; }    // 20261031 ZJH 元素 B 所在的上游节点名
    QString kindB() const { return m_strKindB; }    // 20261031 ZJH 元素 B 的类型
    QString edgeA() const { return m_strEdgeA; }    // 20261110 ZJH 元素 A 接卡尺时取哪条边：edge1 / edge2 / mid
    QString edgeB() const { return m_strEdgeB; }    // 20261110 ZJH 元素 B 接卡尺时取哪条边：edge1 / edge2 / mid
    QString measure() const { return m_strMeasure; }  // 20261031 ZJH 度量或构造的种类
    QString unit() const { return m_strUnit; }        // 20261111 ZJH 长度类度量的输出单位：px（缺省）/ mm（先经工位标定换到物理坐标再运算）
    double  valueMin() const { return m_dValueMin; }  // 20261031 ZJH 度量值下限（交点与构造不看它）
    double  valueMax() const { return m_dValueMax; }  // 20261031 ZJH 度量值上限（交点与构造不看它）
private:
    QString m_strNodeA;  // 20261031 ZJH 元素 A 的节点名，缺省为空
    QString m_strKindA = QStringLiteral("point");     // 20261031 ZJH 元素 A 缺省是点
    QString m_strNodeB;  // 20261031 ZJH 元素 B 的节点名，缺省为空
    QString m_strKindB = QStringLiteral("line");      // 20261031 ZJH 元素 B 缺省是线
    QString m_strEdgeA = QStringLiteral("edge1");     // 20261110 ZJH 接卡尺时缺省取第一条边（老配方没有这个键，缺省值保证行为不变）
    QString m_strEdgeB = QStringLiteral("edge1");     // 20261110 ZJH 同上，元素 B
    QString m_strMeasure = QStringLiteral("distance");  // 20261031 ZJH 缺省度量距离
    QString m_strUnit = QStringLiteral("px");           // 20261111 ZJH 缺省像素（老配方没有这个键，缺省值保证行为不变）
    // 20260905 ZJH 哨兵参数：∓1e9 视为「不限」，见 CheckItem::unlimited；varMin/varMax 必须与哨兵值本身相等，
    // 不能钳成「合理」的较小值——否则 FlowEngine 的两级 validate() 会把哨兵静默钳掉（Task 3 踩过的坑）
    double  m_dValueMin = -1e9, m_dValueMax = 1e9;
};
}
