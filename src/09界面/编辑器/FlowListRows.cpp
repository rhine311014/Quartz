// 20260914 ZJH M1-T7c：向导视图的行表（见 FlowListRows.h 头注）
#include "FlowListRows.h"
#include "CheckItem.h"   // 20260928 ZJH ⑤b P5a：instanceTagText（「#k / k 号穴」只在一处定义）

#include <QHash>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

// 20261031 ZJH 按拓扑序列出全部节点，有简报的节点填上结论与耗时
QVector<FlowListRow> flowListRows(const vision::Flow& flow, const QVector<vision::NodeBrief>& vecBriefs) {
    QString strErr;  // 20261031 ZJH 拓扑排序的失败原因，本函数不用它、也不展示
    QStringList lstOrder = vision::Flow::topoOrder(flow, &strErr);  // 20261031 ZJH 同层按名字排，顺序稳定
    // 20261031 ZJH 排不出来（成环等）而流程又不空
    if (lstOrder.isEmpty() && !flow.nodes.isEmpty()) {
        // 20260914 ZJH 成环（或别的拓扑失败）：退回存放顺序，列表不空着——用户至少还能看到有哪些节点
        for (const vision::FlowNode& n : flow.nodes) lstOrder << n.strName;
    }
    QHash<QString, const vision::NodeBrief*> mapBrief;  // 20261031 ZJH 节点名到它那份简报的索引，合并时按名字查
    for (const vision::NodeBrief& b : vecBriefs) mapBrief.insert(b.strNode, &b);  // 20261031 ZJH 指针指向调用方的简报表，只在本函数内用
    QVector<FlowListRow> out;  // 20261031 ZJH 输出的行表
    int nIndex = 1;            // 20261031 ZJH 序号从 1 起
    // 20261031 ZJH 逐个节点生成一行，顺序即拓扑序
    for (const QString& strName : lstOrder) {
        const vision::FlowNode* pNode = flow.node(strName);  // 20261031 ZJH 按名字取节点本体，拿类型与启用状态
        if (!pNode) continue;   // topoOrder 不会给不存在的名字，防御
        FlowListRow row;        // 20261031 ZJH 本节点这一行
        row.nIndex = nIndex++;  // 20261031 ZJH 只给真正列出的节点编号，序号连续不跳
        row.strName = strName;  // 20261031 ZJH 节点名
        row.strType = pNode->strType;     // 20261031 ZJH 类型名
        row.bEnabled = pNode->bEnabled;   // 20260918 ZJH 用户 09-18 节点勾选：结果列要靠它分清「已停用」与「未重跑」
        // 20261031 ZJH 这一轮有它的简报：把结论原样抄进行里
        if (const vision::NodeBrief* pBrief = mapBrief.value(strName, nullptr)) {
            row.bHasResult = true;        // 20261031 ZJH 标记为有结果，结果列与耗时列才显示内容
            row.bOk = pBrief->bOk;        // 20261031 ZJH 合格与否
            row.status = pBrief->status;  // 20261031 ZJH 执行状态
            row.nUs = pBrief->nUs;        // 20261031 ZJH 耗时（微秒）
            row.strError = pBrief->strError;         // 20261031 ZJH 错误说明
            row.skipReason = pBrief->skipReason;     // 20260927 ZJH ④
            row.nGate = pBrief->nGate;               // 20261031 ZJH 条件节点的结论档
            row.strGateValue = pBrief->strGateValue;  // 20261031 ZJH 条件读到的值
            row.nInstances = pBrief->nInstances;   // 20260928 ZJH ⑤b P3e
            row.nFirstNg = pBrief->nFirstNg;       // 20261031 ZJH 第一个不合格的下标
            row.bCavity = pBrief->bCavity;         // 20260928 ZJH ⑤b P5a
        }
        out.push_back(row);                        // 20261031 ZJH 没有简报的节点也照样列出，结果列显示「—」
    }
    return out;  // 20261031 ZJH 返回按拓扑序排好的行表
}

// 20261031 ZJH 结果列的文字：条件结论、状态词或带实例序号的 NG
QString flowRowResultText(const FlowListRow& row) {
    if (!row.bHasResult) return QStringLiteral("—");  // 20261031 ZJH 没有结论的节点写破折号
    // 20260927 ZJH ④：条件节点跑成了就写它的结论（放行 / 不放行 / 落空），不写 OK
    if (row.nGate != 0 && row.status == abi::ToolStatus::Ok) return gateStatusText(row.nGate, row.bOk, row.strGateValue);
    const QString strWord = nodeStatusText(row.status, row.bOk, row.bEnabled, row.skipReason);   // 20260925 ZJH A5c：与画布卡片共用同一份映射
    // 20260928 ZJH ⑤b P3e：「量出来超差」的 NG 补上第一个不合格的是第几个（「NG（#3）」）；失败 / 跳过等照旧
    if (row.bEnabled && row.status == abi::ToolStatus::Ok && !row.bOk) return ngWithInstance(strWord, row.nFirstNg, row.bCavity);
    return strWord;  // 20261031 ZJH 其余情况就是状态词本身
}

// 20261031 ZJH 耗时文字：普通节点只写毫秒，逐个检测的前面带个数
QString nodeTimeText(qint64 nUs, int nInstances) {
    const QString strMs = QStringLiteral("%1 ms").arg(nUs / 1000.0, 0, 'f', 1);   // 与 RailBar 的「12.3 ms」同一格式
    if (nInstances < 0) return strMs;                                              // 不是逐个的：与原来一样
    return QCoreApplication::translate("quartz::ui::FlowListRows", "%1 个 · %2").arg(nInstances).arg(strMs);              // 逐个的：耗时是 N 个的总和
}

// 20261031 ZJH 在状态词后补上第一个不合格的是第几个（或几号穴）
QString ngWithInstance(const QString& strWord, int nFirstNg, bool bCavity) {
    if (nFirstNg < 0) return strWord;  // 20261031 ZJH 没有不合格实例的下标时原样返回
    return QCoreApplication::translate("quartz::ui::FlowListRows", "%1（%2）").arg(strWord, abi::instanceTagText(nFirstNg, bCavity));   // 序号 1 起（R1）；穴位写「k 号穴」（P5a）
}

// 20261031 ZJH 图像源卡片上的「逐个」徽标，知道个数就带上
QString instanceSourceBadge(int nFound) {
    return nFound >= 0 ? QCoreApplication::translate("quartz::ui::FlowListRows", "逐个 ×%1").arg(nFound) : QCoreApplication::translate("quartz::ui::FlowListRows", "逐个");  // 20261031 ZJH 个数小于 0 表示还没跑、不知道几个
}

// 20261031 ZJH 逐个检测区外框的标题：来源名加个数说明，区无效时补一句
QString instanceFrameTitle(const QString& strSource, int nMax, bool bValid) {
    const QString strCount = nMax == 0 ? QCoreApplication::translate("quartz::ui::FlowListRows", "找全部") : QCoreApplication::translate("quartz::ui::FlowListRows", "最多 %1 个").arg(nMax);   // 查找个数 0 = 找全部
    QString strTitle = QCoreApplication::translate("quartz::ui::FlowListRows", "逐个检测：%1（%2）").arg(strSource, strCount);  // 20261031 ZJH 拼出「逐个检测：来源（个数）」
    if (!bValid) strTitle += QCoreApplication::translate("quartz::ui::FlowListRows", "——没生效，见节点体检");   // 区有错：本轮不展开（R2）
    return strTitle;  // 20261031 ZJH 返回拼好的标题
}

// 20261031 ZJH 条件节点结论的说法：落空、放行或不放行，后面附读到的值
QString gateStatusText(int nGate, bool bOk, const QString& strValue) {
    if (!bOk) return QCoreApplication::translate("quartz::ui::FlowListRows", "落空");   // 引擎补了 ok=false：同源条件都没放行，这一件一项都没检
    QString strText = nGate == 1 ? QCoreApplication::translate("quartz::ui::FlowListRows", "放行") : QCoreApplication::translate("quartz::ui::FlowListRows", "不放行");  // 20261031 ZJH 1 是放行，2 是不放行
    if (!strValue.isEmpty()) strText += QStringLiteral(" · ") + strValue;   // 读到的值：一眼看出为什么放 / 不放
    return strText;  // 20261031 ZJH 返回结论文字
}

// 20261031 ZJH 带跳过原因的版本：跳过时按原因给固定说法，其余交给三参版本
QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled, vision::SkipReason reason) {
    // 20261031 ZJH 只有跳过状态才看原因
    if (status == abi::ToolStatus::Skipped) {
        // 20261031 ZJH 按引擎给的跳过原因分说法
        switch (reason) {
        case vision::SkipReason::Disabled:  return QCoreApplication::translate("quartz::ui::FlowListRows", "已停用");     // 20261031 ZJH 用户把节点勾掉了
        case vision::SkipReason::OnlyOther: return QCoreApplication::translate("quartz::ui::FlowListRows", "沿用上次");    // 20261031 ZJH 这一轮只跑了别的节点，结论沿用上一轮
        case vision::SkipReason::Branch:    return QCoreApplication::translate("quartz::ui::FlowListRows", "不适用");     // 20261031 ZJH 条件没放行，这一支本件不跑
        case vision::SkipReason::NoInstance: return QCoreApplication::translate("quartz::ui::FlowListRows", "没有可测");   // 20260928 ZJH ⑤b R6：逐个检测的源这一件一个都没有
        case vision::SkipReason::None:      break;   // 没带原因：按 bEnabled 分（下面的老口径）
        }
    }
    return nodeStatusText(status, bOk, bEnabled);    // 20261031 ZJH 不是跳过或没带原因：走老口径
}

// 20261031 ZJH 按执行状态给状态词，跳过时按是否启用区分两种说法
QString nodeStatusText(abi::ToolStatus status, bool bOk, bool bEnabled) {
    // 20261031 ZJH 逐个状态映射成中文词
    switch (status) {
    case abi::ToolStatus::Ok:          return bOk ? QStringLiteral("OK") : QStringLiteral("NG");  // 20261031 ZJH 跑通了按合格与否写 OK 或 NG
    case abi::ToolStatus::NotFound:    return QCoreApplication::translate("quartz::ui::FlowListRows", "未找到");  // 20261031 ZJH 没找到要找的目标
    case abi::ToolStatus::BadInput:    return QCoreApplication::translate("quartz::ui::FlowListRows", "输入错");  // 20261031 ZJH 输入不合要求（如没有图）
    case abi::ToolStatus::ConfigError: return QCoreApplication::translate("quartz::ui::FlowListRows", "配置错");  // 20261031 ZJH 参数配置有误
    case abi::ToolStatus::Failed:      return QCoreApplication::translate("quartz::ui::FlowListRows", "失败");   // 20261031 ZJH 算子执行失败
    case abi::ToolStatus::Timeout:     return QCoreApplication::translate("quartz::ui::FlowListRows", "超时");   // 20261031 ZJH 执行超时
    case abi::ToolStatus::Aborted:     return QCoreApplication::translate("quartz::ui::FlowListRows", "已停止");  // 20261031 ZJH 算子收到停止请求主动退出，本轮被停止
    // 20260918 ZJH 用户 09-18：两种没跑要分清。勾掉的是「已停用」（下一轮也不会跑）；
    // 「未重跑」是这一轮只跑了别的节点，它上一轮的结论仍然作数——都写成「已停用」会让用户
    // 以为自己不知什么时候把半条流程勾掉了
    // 20260927 ZJH ④：「未重跑」改叫「沿用上次」——第三种跳过（不适用）出来以后，「未跑 / 未重跑 / 未运行」几个词太像（产品评审）
    case abi::ToolStatus::Skipped:     return bEnabled ? QCoreApplication::translate("quartz::ui::FlowListRows", "沿用上次") : QCoreApplication::translate("quartz::ui::FlowListRows", "已停用");
    }
    return QStringLiteral("—");  // 20261031 ZJH 未知状态值：写破折号
}

// 20261031 ZJH 结果列颜色档：要人管的红、超时琥珀、没有新结论的次要色
ResultTone flowRowResultTone(const FlowListRow& row) {
    // 20260928 ZJH ④-r：跳过却被引擎判了不合格（J1 停用的判定 / J3）→ 红，排在「停用 = 中性」之前（停用的判定正是 J1）。
    // 刚勾掉、简报还是上一轮的（状态不是 Skipped）不受影响
    if (row.bHasResult && vision::skippedButNg(row.status, row.bOk, row.skipReason)) return ResultTone::Ng;
    if (!row.bHasResult || !row.bEnabled) return ResultTone::Dim;   // 没结果 / 停用：没有新结论
    // 20260927 ZJH ④：条件节点的放行 / 不放行是中性信息（不是合格与否），落空才要人管
    if (row.nGate != 0 && row.status == abi::ToolStatus::Ok) return row.bOk ? ResultTone::Dim : ResultTone::Ng;
    // 20261031 ZJH 按执行状态分档
    switch (row.status) {
    case abi::ToolStatus::Ok:          return row.bOk ? ResultTone::Ok : ResultTone::Ng;   // 合格 / 超差
    case abi::ToolStatus::Timeout:     return ResultTone::Warn;                           // 超时：琥珀
    case abi::ToolStatus::Skipped:                                                          // 未重跑：上一轮结论仍作数
    case abi::ToolStatus::Aborted:     return ResultTone::Dim;                            // 已停止：被叫停不是判废
    case abi::ToolStatus::NotFound:  // 20261031 ZJH 没找到
    case abi::ToolStatus::BadInput:  // 20261031 ZJH 输入错
    case abi::ToolStatus::ConfigError:  // 20261031 ZJH 配置错
    case abi::ToolStatus::Failed:      return ResultTone::Ng;                             // 根本没量出来：要人管
    }
    return ResultTone::Ng;   // 兜底：将来新加的状态值宁可显眼，不可被当成没事
}

// 20261031 ZJH 耗时列文字：没结果或被跳过写破折号
QString flowRowTimeText(const FlowListRow& row) {
    if (!row.bHasResult) return QStringLiteral("—");  // 20261031 ZJH 没有结论的节点不写耗时
    // 20260925 ZJH A6：Skipped（已停用 / 未重跑）这一轮根本没跑，写「0.0 ms」等于说"跑了，快得很"。
    // 卡片第二行与节点设置窗口的胶囊早就不写耗时，清单同一口径
    if (row.status == abi::ToolStatus::Skipped) return QStringLiteral("—");
    return nodeTimeText(row.nUs, row.nInstances);   // 20260928 ZJH ⑤b P3e：逐个的带个数「6 个 · 72.0 ms」
}

}
