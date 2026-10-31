#include "ParamSnapshots.h"

#include "Logger.h"

namespace quartz::ui {

namespace {
// 20260925 ZJH A3c 的「本配方尚未设定」标记键（RecipeDoc.cpp 合成时打、Solution::setParam 时撤）
const QString s_strRecipeUnset = QStringLiteral("recipeUnset");
}

// 20261031 ZJH 记下某个节点此刻的参数，同一节点只记第一次
bool ParamSnapshots::take(const vision::Solution& sol, const QString& strStation, const QString& strNode) {
    // 20260925 ZJH 已有这个节点的快照：保留最早那份（见头文件）
    for (const Snap& s : m_vecSnaps) {
        if (s.strStation == strStation && s.strNode == strNode) return true;  // 20261031 ZJH 已经记过，保留最早那份，按成功算
    }
    const vision::StationDef* pDef = sol.station(strStation);                 // 20261031 ZJH 找工位
    const vision::FlowNode* pNode = pDef ? pDef->flow.node(strNode) : nullptr;  // 20261031 ZJH 在工位流程里找节点，工位不在时为空
    if (!pNode) return false;   // 节点不在方案里：不记
    // 20261031 ZJH 存工位、节点、类型、参数原样，以及当时有没有「本配方尚未设定」标记
    m_vecSnaps.push_back(Snap{strStation, strNode, pNode->strType, pNode->params,
                              pNode->extra.value(s_strRecipeUnset).toBool()});
    return true;   // 记下了
}

// 20261031 ZJH 逐份快照退回各自节点，只写真的变过的键，返回写回的键数
int ParamSnapshots::rollback(vision::Solution& sol, const vision::ToolRegistry& registry, QVector<QPair<QString, QString>>* pTouched,
                             const SkipKeyFn& fnSkipKey) const {
    int nDone = 0;   // 写回成功的键数
    // 20260925 ZJH 每份快照只退它自己那个节点——这正是修掉的缺陷（原先拿一份快照去退"当前节点"）
    for (const Snap& s : m_vecSnaps) {
        const vision::StationDef* pDef = sol.station(s.strStation);  // 20261031 ZJH 按快照里的工位找当前方案
        const vision::FlowNode* pNode = pDef ? pDef->flow.node(s.strNode) : nullptr;  // 20261031 ZJH 再找节点，工位不在时为空
        if (!pNode) {  // 20261031 ZJH 节点已不在方案里
            // 20260925 ZJH 节点被删或改名了：没什么可退的，也不该凭空把它加回来
            QZ_LOGW("NodeSetupWindow", QStringLiteral("回滚跳过 %1/%2：节点已不在方案里").arg(s.strStation, s.strNode));
            continue;
        }
        if (pNode->strType != s.strType) {  // 20261031 ZJH 类型和取快照时不一样
            // 20260925 ZJH 同名节点换了算子类型：旧键写进新类型没有意义，跳过
            QZ_LOGW("NodeSetupWindow", QStringLiteral("回滚跳过 %1/%2：算子类型已从 %3 变成 %4")
                                           .arg(s.strStation, s.strNode, s.strType, pNode->strType));
            continue;
        }
        // 20260925 ZJH **两边先按规格补齐缺省再比**。方案里的参数可以是稀疏的（没写的键按规格缺省跑），
        // 而 setParam 第一次写就会经 validate 把所有键补齐。只拿原值比，开窗时"没写、按缺省在跑"的键
        // 被用户改了之后，快照里没有它、paramsToRollback 按「新加的键不管」跳过——**取消退不回去**。
        // 两边都补齐之后：开窗时按缺省跑的键 → 快照侧是缺省值 → 写回缺省；两边都没写的键 → 都是缺省 → 不写。
        // 补不齐（枚举值不在表内之类）就退回原值比较，不比原先更差
        abi::ParamSet snapNorm = s.params;       // 快照侧（补齐后）
        abi::ParamSet curNorm  = pNode->params;  // 当前侧（补齐后）
        const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(s.strType);  // 20261031 ZJH 按快照时的类型取参数规格，用来补齐缺省
        if (!vecSpecs.isEmpty()) {               // 20261031 ZJH 有规格才补齐，没规格就按原值比
            abi::ParamSet snapTry = snapNorm, curTry = curNorm;                   // 20261031 ZJH 先在副本上补，两边都成功才采用
            if (abi::ParamSet::validate(vecSpecs, snapTry, nullptr) && abi::ParamSet::validate(vecSpecs, curTry, nullptr)) {  // 20261031 ZJH 两边都补齐成功
                snapNorm = snapTry;              // 20261031 ZJH 采用补齐后的快照侧
                curNorm  = curTry;               // 20261031 ZJH 采用补齐后的当前侧
            }
        }
        // 20260925 ZJH 只写真的变过的键（判据在纯函数 abi::paramsToRollback，有单元用例）。
        // 先算出整张表再写：setParam 会改 pNode->params，边迭代边改同一份容器不安全
        const QVariantMap mapBack = abi::paramsToRollback(snapNorm, curNorm);
        const int nBefore = nDone;   // 本节点写回前的计数（写回过至少一个键才算碰过它）
        for (auto it = mapBack.constBegin(); it != mapBack.constEnd(); ++it) {         // 20261031 ZJH 逐个要退的键写回
            if (fnSkipKey && fnSkipKey(s.strStation, s.strNode, it.key())) continue;   // 20261007 ZJH P2-5a 评审 M3：调用方说这个键不退
            QString strErr;          // 20261031 ZJH 写回失败的原因
            QStringList lstFixes;    // 20261031 ZJH 写回时被钳位修正的说明，这里不用
            if (sol.setParam(s.strStation, s.strNode, it.key(), it.value(), registry, &strErr, &lstFixes)) {  // 20261031 ZJH 走方案的正规写参入口，带校验、审计、热更新
                ++nDone;             // 20261031 ZJH 成功写回一个键
                if (pTouched && nDone == nBefore + 1) pTouched->push_back({s.strStation, s.strNode});   // 20260927 ZJH ② 复查 R2（K17）
            } else {                 // 20261031 ZJH 这一键写失败，记日志后继续退别的
                // 20261031 ZJH 记一条警告，说明哪个键没退回去
                QZ_LOGW("NodeSetupWindow", QStringLiteral("回滚参数 %1/%2.%3 失败（继续退其余的）：%4")
                                               .arg(s.strStation, s.strNode, it.key(), strErr));
            }
        }
        // 20260925 ZJH A3c 标记也要回来。用户在窗口里改参数时 setParam 撤掉了「本配方尚未设定」，
        // 上面回滚写参数又走 setParam、同样会撤。「取消」= 当作什么都没发生：开窗时带着标记，退完还该带着——
        // 否则存盘时这个节点的缺省值会被当成"这份配方的设定"写进配方，A3c 要防的正是这个
        const vision::FlowNode* pAfter = sol.station(s.strStation)->flow.node(s.strNode);
        if (s.bRecipeUnset && pAfter && !pAfter->extra.value(s_strRecipeUnset).toBool()) {  // 20261031 ZJH 开窗时带标记、现在标记却没了
            QString strErr;  // 20261031 ZJH 恢复失败的原因
            if (!sol.setNodeExtra(s.strStation, s.strNode, s_strRecipeUnset, true, &strErr)) {  // 20261031 ZJH 把标记写回节点附加信息
                // 20261031 ZJH 恢复失败只记日志，不影响已退回的参数
                QZ_LOGW("NodeSetupWindow", QStringLiteral("回滚时恢复 %1/%2 的「本配方尚未设定」标记失败：%3")
                                               .arg(s.strStation, s.strNode, strErr));
            }
        }
    }
    return nDone;   // 0 = 什么都没改过（或全被跳过）
}

}
