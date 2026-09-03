#pragma once
#include "ParamSet.h"
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

class ToolRegistry;

// 20260903 ZJH 节点：名字进方案文件也进结果表键；type 是算子类型名；pos 画布后期用，v1 只存不画；extra 保留未知键（前向兼容）
struct FlowNode {
    QString       strName;
    QString       strType;
    abi::ParamSet params;
    double        dPosX = 0.0;
    double        dPosY = 0.0;
    QJsonObject   extra;
};

struct FlowEdge {
    QString strFrom;
    QString strTo;
};

// 20260903 ZJH DAG 数据模型（spec §5.4）：连线只定执行顺序，数据一律走结果表。validate 检查无环、名字唯一、类型已注册；
// v1 界面把拓扑序渲染成工具链列表，画布后期读同一模型
class Flow {
public:
    QVector<FlowNode> nodes;
    QVector<FlowEdge> edges;
    QJsonObject       extra;

    bool        fromJson(const QJsonObject& o, QString* pErr);   // 20260903 ZJH 结构错（缺 name/type、边缺端点）返回 false
    QJsonObject toJson() const;
    const FlowNode* node(const QString& strName) const;
    FlowNode*       node(const QString& strName);
    QStringList     predecessors(const QString& strName) const;   // 20260903 ZJH 按 edges 里出现的顺序
    // 20260903 ZJH pRegistry 为空时不检查类型（只看结构）；非空时每个节点的 type 必须已登记
    static bool        validate(const Flow& flow, const ToolRegistry* pRegistry, QString* pErr);
    // 20260903 ZJH Kahn 拓扑序：同一层按名字字典序，保证稳定；成环时返回空并在 pErr 列出环上节点
    static QStringList topoOrder(const Flow& flow, QString* pErr);
};

}
