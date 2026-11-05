#pragma once
#include "ParamSet.h"
#include "ParamSpec.h"
#include <QJsonObject>
#include <QString>
#include <QVector>
namespace quartz::tools {

// 20260913 ZJH M5-T3 像素转物理（A-19）。设计规格
// docs/superpowers/specs/2026-09-13-quartz-m5-calibration-design.md。
//
// 它解决的问题：现场要的是「这个孔 249.8 µm 合不合格」，不是「这个孔 41.6 px」。上游的卡尺、找圆、
// 拟合直线量出来的全是像素，本节点按标定把它换算成物理单位，并按物理单位判上下限。
//
// **五种换算形状，分成「精确」与「近似」两档，这个分野是本节点最要紧的设计**：
//   精确（把端点各自映到世界再算，畸变多大都不影响）
//     · point     —— 上游一个点的世界坐标 (x, y)
//     · twoPoints —— 两个点之间的真实距离
//     · circle    —— 上游圆的直径：取圆周上四个方向的端点分别映射，取对径平均
//   近似（只能在锚点处按局部尺度折算，跨越大畸变区会有偏差）
//     · length    —— 一个标量长度 × 锚点处、给定方向上的局部比例
//     · area      —— 一块面积 × 锚点处的雅可比行列式
// 为什么保留近似档：上游算子（卡尺的宽度、斑点的面积）产出的**就是**一个标量，没有端点可用。
// 但要把「这是近似」说清楚，而不是让现场以为所有读数一样准——所以提示里逐条写明，
// 且 circle 特意做成精确档而不是「半径 × 比例」（找圆是测量类最常用的一个，值得多写几行）。
//
// 标定从哪来：**只从工位来**（`RunContext::pCalib`，由 StationRunner 按工位定义里的
// `calibration` 字段加载）。本节点刻意**不提供**「自己指一个标定文件」的参数——
// 标定是一台相机、一个工位的属性，不是某个节点的属性；让节点各指各的文件，同一工位上两个测量节点
// 就可能用着不同的标定还谁都不报错，那种错在现场几乎不可能被发现。
// 工位没有标定时本节点报 ConfigError，**不静默退化成 1 mm/px**——后者会给出一个看着正常的错值。
class PixelToPhysicalParams {
public:
    static const QVector<abi::ParamSpec>& specs();  // 20261031 ZJH 参数规格表：属性表的行、量程与缺省，全进程一份
    bool fromSet(const abi::ParamSet& params, QString* pErr);  // 20261031 ZJH 校验后写进成员，必填项没填时返回假
    void toJson(QJsonObject& o) const;              // 20261031 ZJH 全部参数按键名写进 JSON，存配方用
    void fromJson(const QJsonObject& o);            // 20261031 ZJH 从配方 JSON 读回，缺键取缺省

    QString unit() const { return m_strUnit; }            // "mm" 或 "um"
    QString kind() const { return m_strKind; }            // 20261031 ZJH 换算对象：twoPoints / point / circle / length / area
    QString nodeA() const { return m_strNodeA; }          // 20261031 ZJH 上游节点名（必填）
    QString nodeB() const { return m_strNodeB; }          // 20261031 ZJH 两点距离的第二个点所在节点，可留空
    QString valueField() const { return m_strValueField; }  // 20261031 ZJH 长度 / 面积档读的标量字段名
    double  dirDeg() const { return m_dDirDeg; }            // 20261031 ZJH 近似长度档的量测方向（度）
    double  valueMin() const { return m_dValueMin; }        // 20261031 ZJH 物理单位下的下限，-1e9 即不判
    double  valueMax() const { return m_dValueMax; }        // 20261031 ZJH 物理单位下的上限，1e9 即不判

private:
    // 20260913 ZJH 缺省 µm 而不是 mm：本项目的目标场景是半导体测量，读数普遍在几百 µm 到几十 µm，
    // 用 mm 显示会是 0.2498 这种一串前导零的数，现场读起来费劲也容易看错小数点
    QString m_strUnit = QStringLiteral("um");
    QString m_strKind = QStringLiteral("twoPoints");     // 20261031 ZJH 缺省换算两点距离
    QString m_strNodeA, m_strNodeB;                      // 20261031 ZJH 上游节点与第二节点，缺省都空
    QString m_strValueField = QStringLiteral("value");   // 20260929 ZJH ③ 修复：与规格缺省同（卡尺出的叫 value）
    double  m_dDirDeg = 0.0;  // 20261031 ZJH 缺省沿列方向（水平）
    // 20260913 ZJH 哨兵纪律（全仓库一致）：varDefault 是 ∓1e9 时 varMin/varMax 必须原样等于哨兵，
    // 否则 FlowEngine 的两级 validate 级联会把它静默钳成 varMax（Ruling 18 的坑）
    double  m_dValueMin = -1e9, m_dValueMax = 1e9;
};

}   // namespace quartz::tools
