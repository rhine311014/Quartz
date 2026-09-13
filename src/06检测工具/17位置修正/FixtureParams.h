#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M2-T1 位置修正（A-06，基恩士 K8「位置修正是所有工具的第一步」）。
//
// 它解决的问题：下游算子的 ROI 画在**参考图**坐标里，而每一件来料的位置与角度都不一样。本节点把
// 「参考图上的某个位姿」与「当前图上量到的同一个位姿」配成一对，算出基准坐标系 `base` 发进结果表，
// 下游八个带 ROI 的算子就会跟着一起走（它们统一经 abi::BaseTransform 消费 base）。
//
// 形状匹配本来就会发 base，为什么还要这个节点：形状匹配要有可训练的模板，而大量场合只有几何特征可用
// ——一个孔的圆心、一条边的角度、两个孔的连线。本节点把这些几何量拼成基准，不需要模板。
//
// 三种来源，覆盖现场绝大多数拼法：
//   · point      —— 位置取 A 节点的 row/col，**不校正旋转**。适合只平移不转的来料（皮带上的方料）。
//   · pointAngle —— 位置取 A，角度取 B 的角度字段（拟合直线的 phi、形状匹配的 angle，都是**度**）。
//   · twoPoints  —— 位置取 A，角度由 A→B 的连线定；可选按两点距离比一并校正**尺度**（镜头畸变
//                   或工作距离变化导致的整体缩放）。
// 计划里另外列的 circleCenter / lineIntersect 不单独做：前者就是 point 指向一个找圆节点（它输出的
// 正是 row/col），后者是几何运算求交点之后再 point，行为逐字相同——多加两个枚举只会让人以为背后
// 有别的逻辑。shapeMatch 透传也不做：形状匹配自己就发 base，且自带 originRow/originCol 偏移，
// 再包一层不增加任何能力（见 FixtureTool.cpp 顶部的说明）。
//
// 参考位姿（refRow/refCol/refAngle 等）就是**示教结果**。示教的做法：拿本节点某一帧的输出
// curRow/curCol/curAngle 填进这几个参数即可——算子不提供回写通道（applyParams 是单向的），
// 由界面层按 M1-T5「以当前值生成」那套 setParam 做成按钮。
class FixtureParams {
public:
    static const QVector<abi::ParamSpec>& specs();
    bool fromSet(const abi::ParamSet& params, QString* pErr);
    void toJson(QJsonObject& o) const;
    void fromJson(const QJsonObject& o);

    QString sourceKind() const { return m_strSourceKind; }
    QString nodeA() const { return m_strNodeA; }
    QString nodeB() const { return m_strNodeB; }
    // 20260913 ZJH B 节点上取角度的字段名。缺省 phi（拟合直线），形状匹配是 angle；两者都是**度**
    QString angleField() const { return m_strAngleField; }
    double  refRow() const { return m_dRefRow; }
    double  refCol() const { return m_dRefCol; }
    double  refAngleDeg() const { return m_dRefAngleDeg; }
    double  refRow2() const { return m_dRefRow2; }
    double  refCol2() const { return m_dRefCol2; }
    bool    useScale() const { return m_bUseScale; }
    double  offsetRow() const { return m_dOffsetRow; }
    double  offsetCol() const { return m_dOffsetCol; }
    double  offsetAngleDeg() const { return m_dOffsetAngleDeg; }
    double  shiftMax() const { return m_dShiftMax; }
    double  rotTolDeg() const { return m_dRotTolDeg; }

private:
    QString m_strSourceKind = QStringLiteral("point");
    QString m_strNodeA, m_strNodeB;
    QString m_strAngleField = QStringLiteral("phi");
    double  m_dRefRow = 0.0, m_dRefCol = 0.0, m_dRefAngleDeg = 0.0;
    double  m_dRefRow2 = 0.0, m_dRefCol2 = 100.0;
    bool    m_bUseScale = false;
    double  m_dOffsetRow = 0.0, m_dOffsetCol = 0.0, m_dOffsetAngleDeg = 0.0;
    // 20260913 ZJH 哨兵纪律（全仓库一致）：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵，
    // 否则 FlowEngine 两级 validate 级联会把它静默钳成 varMax（Ruling 18 的坑）
    double  m_dShiftMax = 1e9, m_dRotTolDeg = 1e9;
};

}   // namespace quartz::tools
