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
        row.bEnabled = pNode->bEnabled;   // 20260918 ZJH 用户 09-18 节点勾选：结果列要靠它分清「已停用」与「未重跑」
        if (const vision::NodeBrief* pBrief = mapBrief.value(strName, nullptr)) {
            row.bHasResult = true;
            row.bOk = pBrief->bOk;
            row.status = pBrief->status;
            row.nUs = pBrief->nUs;
            row.strError = pBrief->strError;
            row.skipReason = pBrief->skipReason;     // 20260927 ZJH ④
            row.nGate = pBrief->nGate;
            row.strGateValue = pBrief->strGateValue;
        }
        out.push_back(row);
    }
    return out;
}

QString flowRowResultText(const FlowListRow& row) {
    if (!row.bHasResult) return QStringLiteral("—");
    // 20260927 ZJH ④：条件节点跑成了就写它的结论（放行 / 不放行 / 落空），不写 OK
    if (row.nGate != 0 && row.status == abi::ToolStatus::Ok) return gateStatusText(row.nGate, row.bOk, row.strGateValue);
    return nodeStatusText(row.status, row.bOk, row.bEnabled, row.skipReason);   // 20260925 ZJH A5c：与画布卡片共用同一份映射
}

QString gateStatusText(int nGate, bool bOk, const QString& strValue) {
    if (!bOk) return QStringLiteral("落空");   // 引擎补了 ok=false：同源条件都没放行，这一件一项都没检
    QString strText = nGate == 1 ? QStringLiteral("放行") : QStringLiteral("不放行");
    if (!strValue.isEmpty()) strText += QStringLiteral(" · ") + strValue;   // 读到的值：一眼看出为什么放 / 不放
    return strText;
}

QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled, vision::SkipReason reason) {
    if (status == abi::ToolStatus::Skipped) {
        switch (reason) {
        case vision::SkipReason::Disabled:  return QStringLiteral("已停用");
        case vision::SkipReason::OnlyOther: return QStringLiteral("沿用上次");
        case vision::SkipReason::Branch:    return QStringLiteral("不适用");
        case vision::SkipReason::NoInstance: return QStringLiteral("没有可测");   // 20260928 ZJH ⑤b R6：逐个检测的源这一件一个都没有
        case vision::SkipReason::None:      break;   // 没带原因：按 bEnabled 分（下面的老口径）
        }
    }
    return nodeStatusText(status, bOk, bEnabled);
}

QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled) {
    switch (status) {
    case abi::ToolStatus::Ok:          return bOk ? QStringLiteral("OK") : QStringLiteral("NG");
    case abi::ToolStatus::NotFound:    return QStringLiteral("未找到");
    case abi::ToolStatus::BadInput:    return QStringLiteral("输入错");
    case abi::ToolStatus::ConfigError: return QStringLiteral("配置错");
    case abi::ToolStatus::Failed:      return QStringLiteral("失败");
    case abi::ToolStatus::Timeout:     return QStringLiteral("超时");
    case abi::ToolStatus::Aborted:     return QStringLiteral("已停止");
    // 20260918 ZJH 用户 09-18：两种没跑要分清。勾掉的是「已停用」（下一轮也不会跑）；
    // 「未重跑」是这一轮只跑了别的节点，它上一轮的结论仍然作数——都写成「已停用」会让用户
    // 以为自己不知什么时候把半条流程勾掉了
    // 20260927 ZJH ④：「未重跑」改叫「沿用上次」——第三种跳过（不适用）出来以后，「未跑 / 未重跑 / 未运行」几个词太像（产品评审）
    case abi::ToolStatus::Skipped:     return bEnabled ? QStringLiteral("沿用上次") : QStringLiteral("已停用");
    }
    return QStringLiteral("—");
}

ResultTone flowRowResultTone(const FlowListRow& row) {
    // 20260928 ZJH ④-r：跳过却被引擎判了不合格（J1 停用的判定 / J3）→ 红，排在「停用 = 中性」之前（停用的判定正是 J1）。
    // 刚勾掉、简报还是上一轮的（状态不是 Skipped）不受影响
    if (row.bHasResult && vision::skippedButNg(row.status, row.bOk, row.skipReason)) return ResultTone::Ng;
    if (!row.bHasResult || !row.bEnabled) return ResultTone::Dim;   // 没结果 / 停用：没有新结论
    // 20260927 ZJH ④：条件节点的放行 / 不放行是中性信息（不是合格与否），落空才要人管
    if (row.nGate != 0 && row.status == abi::ToolStatus::Ok) return row.bOk ? ResultTone::Dim : ResultTone::Ng;
    switch (row.status) {
    case abi::ToolStatus::Ok:          return row.bOk ? ResultTone::Ok : ResultTone::Ng;   // 合格 / 超差
    case abi::ToolStatus::Timeout:     return ResultTone::Warn;                           // 超时：琥珀
    case abi::ToolStatus::Skipped:                                                          // 未重跑：上一轮结论仍作数
    case abi::ToolStatus::Aborted:     return ResultTone::Dim;                            // 已停止：被叫停不是判废
    case abi::ToolStatus::NotFound:
    case abi::ToolStatus::BadInput:
    case abi::ToolStatus::ConfigError:
    case abi::ToolStatus::Failed:      return ResultTone::Ng;                             // 根本没量出来：要人管
    }
    return ResultTone::Ng;   // 兜底：将来新加的状态值宁可显眼，不可被当成没事
}

QString flowRowTimeText(const FlowListRow& row) {
    if (!row.bHasResult) return QStringLiteral("—");
    // 20260925 ZJH A6：Skipped（已停用 / 未重跑）这一轮根本没跑，写「0.0 ms」等于说"跑了，快得很"。
    // 卡片第二行与节点设置窗口的胶囊早就不写耗时，清单同一口径
    if (row.status == abi::ToolStatus::Skipped) return QStringLiteral("—");
    return QStringLiteral("%1 ms").arg(row.nUs / 1000.0, 0, 'f', 1);
}

}
