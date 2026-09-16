// 20260914 ZJH M1-T7c：向导视图的行表（见 FlowListRows.h 头注）
#include "FlowListRows.h"

#include <QHash>

namespace quartz::ui {

QVector<FlowListRow> flowListRows(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs) {
    QString strErr;
    QStringList lstOrder = vision::Flow::topoOrder(flow, &strErr);
    if (lstOrder.isEmpty() && !flow.nodes.isEmpty()) {
        // 20260914 ZJH 成环（或别的拓扑失败）：退回存放顺序，列表不空着——用户至少还能看到有哪些节点
        for (const vision::FlowNode& n : flow.nodes) lstOrder << n.strName;
    }
    QHash<QString, const vision::NodeBrief*> mapBrief;
    for (const vision::NodeBrief& b : vecBriefs) mapBrief.insert(b.strNode, &b);
    QVector<FlowListRow> out;
    int nIndex = 1;
    for (const QString& strName : lstOrder) {
        const vision::FlowNode* pNode = flow.node(strName);
        if (!pNode) continue;   // topoOrder 不会给不存在的名字，防御
        FlowListRow row;
        row.nIndex = nIndex++;
        row.strName = strName;
        row.strType = pNode->strType;
        if (const vision::NodeBrief* pBrief = mapBrief.value(strName, nullptr)) {
            row.bHasResult = true;
            row.bOk = pBrief->bOk;
            row.status = pBrief->status;
            row.nUs = pBrief->nUs;
            row.strError = pBrief->strError;
        }
        out.push_back(row);
    }
    return out;
}

QString flowRowResultText(const FlowListRow& row) {
    if (!row.bHasResult) return QStringLiteral("—");
    switch (row.status) {
    case abi::ToolStatus::Ok:          return row.bOk ? QStringLiteral("OK") : QStringLiteral("NG");
    case abi::ToolStatus::NotFound:    return QStringLiteral("未找到");
    case abi::ToolStatus::BadInput:    return QStringLiteral("输入错");
    case abi::ToolStatus::ConfigError: return QStringLiteral("配置错");
    case abi::ToolStatus::Failed:      return QStringLiteral("失败");
    case abi::ToolStatus::Timeout:     return QStringLiteral("超时");
    case abi::ToolStatus::Aborted:     return QStringLiteral("已停止");
    }
    return QStringLiteral("—");
}

QString flowRowTimeText(const FlowListRow& row) {
    if (!row.bHasResult) return QStringLiteral("—");
    return QStringLiteral("%1 ms").arg(row.nUs / 1000.0, 0, 'f', 1);
}

}
