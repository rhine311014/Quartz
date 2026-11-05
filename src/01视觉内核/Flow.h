#pragma once
#include "ParamSet.h"
#include <QJsonObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

namespace quartz::vision {

class ToolRegistry;  // 20261031 ZJH 前置声明：validate 检查类型时用

// 20261010 ZJH Q1 评审 C2：节点 extra 里「锁定的参数」键。值是参数键名数组，"*" = 这个节点的参数全部锁定。
// 由生成流程的一方写（如装配主干：门的条件整体、拍照工步的用途），Solution::setParam / setParams 认它拒改——
// 这类参数是流程结构的一部分，改了流程会静默走样（门关死 = 那一段永远不跑）。随方案存盘（extra 原样进节点 JSON）
inline constexpr const char* kLockedParamsKey = "lockedParams";

// 20260903 ZJH 节点：名字进方案文件也进结果表键；type 是算子类型名；pos 画布后期用，v1 只存不画；extra 保留未知键（前向兼容）
struct FlowNode {
    QString       strName;  // 20261031 ZJH 节点名，在一个流程里唯一
    QString       strType;  // 20261031 ZJH 算子类型名
    abi::ParamSet params;   // 20261031 ZJH 节点的参数值集
    double        dPosX = 0.0;  // 20261031 ZJH 画布上的横坐标
    double        dPosY = 0.0;  // 20261031 ZJH 画布上的纵坐标
    // 20260918 ZJH 用户 09-18（参考 XXVision 的节点勾选）：停用的节点引擎跳过，记 Skipped，不算 NG 也不算故障。
    // **缺省真**且 toJson 只在为假时写键——老方案文件一个字节不变，读回来仍是"全部启用"。
    // 为什么放 FlowNode 而不是 params：它不是算子的参数（算子根本不该知道自己被停用了），
    // 是流程对这个节点的处置；放 params 会进 ParamSignature、主从两端比参数规格时凭空多一个键
    bool          bEnabled = true;
    QJsonObject   extra;  // 20261031 ZJH 认不得的键原样保留，存盘时写回

    // 20261010 ZJH Q1 评审 C2：这个参数是否锁定（extra.lockedParams 含它或含 "*"）
    bool paramLocked(const QString& strKey) const;
};

// 20261011 ZJH Q2d：边上的分支标记——「默认」支（MERLIC 条件分支的「默认」分支触发器：条件不成立、没写条件、出错或停用时走）
inline constexpr const char* kBranchElse = "else";

// 20261031 ZJH 连线：只定执行先后，数据走结果表
struct FlowEdge {
    QString strFrom;  // 20261031 ZJH 起点节点名
    QString strTo;    // 20261031 ZJH 终点节点名
    // 20261011 ZJH Q2d：空 = 普通边（从条件节点出来就是「条件」支：条件成立才走）；kBranchElse = 默认支。
    // JSON 键 branch **只在非空时写**——没有默认支的老方案逐字节不变
    QString strBranch;

    bool isElse() const { return strBranch == QLatin1String(kBranchElse); }   // 20261011 ZJH 是不是默认支
};

// 20261011 ZJH Q2d：拆门图（引擎算输出节点的支配点、体检查汇合读分支）里门的两个出口点——门名 + 0x1f + pass / else。
// 门的普通出边从「门·条件」出，默认支从「门·默认」出。0x1f 是控制字符，不会出现在节点名里，与真节点不会撞名
QString gateExitPoint(const QString& strGate, bool bElse);
// 20261011 ZJH Q2d：拆开一个出口点；strPoint 是真节点名（不是出口点）时返回假、不动输出
bool parseGateExitPoint(const QString& strPoint, QString* pGate, bool* pbElse);

// 20260903 ZJH DAG 数据模型（spec §5.4）：连线只定执行顺序，数据一律走结果表。validate 检查无环、名字唯一、类型已注册；
// v1 界面把拓扑序渲染成工具链列表，画布后期读同一模型
class Flow {
public:
    QVector<FlowNode> nodes;  // 20261031 ZJH 全部节点
    QVector<FlowEdge> edges;  // 20261031 ZJH 全部连线
    QJsonObject       extra;  // 20261031 ZJH 流程级认不得的键，原样保留

    bool        fromJson(const QJsonObject& o, QString* pErr);   // 20260903 ZJH 结构错（缺 name/type、边缺端点）返回 false
    QJsonObject toJson() const;  // 20261031 ZJH 序列化成方案文件里的流程 JSON
    const FlowNode* node(const QString& strName) const;           // 20261031 ZJH 按名字找节点，找不到返回空
    FlowNode*       node(const QString& strName);                 // 20261031 ZJH 按名字找节点（可改），找不到返回空
    QStringList     predecessors(const QString& strName) const;   // 20260903 ZJH 按 edges 里出现的顺序
    // 20260929 ZJH ③ 修复（TRIAL-LIVE-02）：全部上游——沿连线往回走能到的节点（不含自己）；并行支路不算；认不出的名字给空
    QSet<QString>   ancestorsOf(const QString& strName) const;
    // 20260903 ZJH pRegistry 为空时不检查类型（只看结构）；非空时每个节点的 type 必须已登记
    static bool        validate(const Flow& flow, const ToolRegistry* pRegistry, QString* pErr);
    // 20260903 ZJH Kahn 拓扑序：同一层按名字字典序，保证稳定；成环时返回空并在 pErr 列出环上节点
    static QStringList topoOrder(const Flow& flow, QString* pErr);
};

}
