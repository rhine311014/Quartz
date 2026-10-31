// 20260927 ZJH ④：应用流程的逐项差异（审计用）。口径见头文件
#include "FlowDiff.h"
#include "ToolRegistry.h"

#include <QHash>
#include <QJsonDocument>
#include <QMetaType>
#include <QSet>
#include <QStringList>

namespace quartz::vision {

namespace {

constexpr int kMaxItems = 20;        // 20260927 ZJH 一条审计最多列 20 项，其余只报个数（整张流程换掉时不至于写成一页）
constexpr int kMaxValueChars = 40;   // 20260927 ZJH 单个参数值最多显示 40 字（ROI、PLC 分配表这类 JSON 很长）

// 20260927 ZJH 参数值的完整文本：JSON 类（ROI、分配表）序列化成紧凑串，其余 toString；无效 / 空值为空串
QString fullText(const QVariant& v) {
    if (!v.isValid() || v.isNull()) return QString();   // 没有值
    const int nType = v.typeId();                       // 20261031 ZJH 值的实际类型，用来区分结构值与标量
    if (nType == QMetaType::QVariantMap || nType == QMetaType::QVariantList) {                    // 20261031 ZJH 映射或列表（ROI、分配表）走 JSON 序列化
        return QString::fromUtf8(QJsonDocument::fromVariant(v).toJson(QJsonDocument::Compact));   // 结构值：紧凑 JSON
    }
    return v.toString();   // 标量：原样
}

// 20260927 ZJH 显示用的值文本：空写「（空）」，过长截断加省略号
QString shownText(const QVariant& v) {
    QString s = fullText(v);  // 20261031 ZJH 先拿完整文本，再决定要不要截断
    if (s.isEmpty()) return QStringLiteral("（空）");   // 空串与没写一样显示，免得审计里出现「→」后面什么都没有
    if (s.size() > kMaxValueChars) s = s.left(kMaxValueChars - 1) + QStringLiteral("…");  // 20261031 ZJH 超长：截到上限减一，留一格给省略号
    return s;                 // 20261031 ZJH 返回可直接写进审计的文本
}

// 20260927 ZJH 纯数值类型（不含 Bool：真 / 假按文字比，不和 1 / 0 混）
bool isNumber(const QVariant& v) {
    switch (v.typeId()) {  // 20261031 ZJH 按值的实际类型分流
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:  // 20261031 ZJH 各种整数类型
    case QMetaType::Double: case QMetaType::Float:  // 20261031 ZJH 浮点类型
        return true;   // 数值：按数比
    default:           // 20261031 ZJH 其余类型（含布尔、字符串、结构值）
        return false;  // 其余：按文本比
    }
}

// 20260927 ZJH 两个参数值算不算同一个：都是数就按数比（JSON 往返把 3 读成 3.0 不算改动），否则按完整文本比
bool sameValue(const QVariant& a, const QVariant& b) {
    if (isNumber(a) && isNumber(b)) return a.toDouble() == b.toDouble();  // 20261031 ZJH 两边都是数：按双精度比，3 与 3.0 视为相同
    return fullText(a) == fullText(b);  // 20261031 ZJH 否则按完整文本比
}

// 20260927 ZJH 有效值：写了取写的，没写取规格缺省（与 NodeRefs::effectiveRefValue 同一口径）
QVariant effectiveValue(const FlowNode& n, const QString& strKey, const QVector<abi::ParamSpec>& vecSpecs) {
    if (n.params.contains(strKey)) return n.params.value(strKey);  // 20261031 ZJH 节点上显式写了这个键：用写的值
    for (const abi::ParamSpec& s : vecSpecs) {         // 20261031 ZJH 没写：去该类型的参数规格里找缺省
        if (s.strKey == strKey) return s.varDefault;   // 规格缺省
    }
    return QVariant();   // 规格里也没有：当空值
}

// 20260927 ZJH 一个节点前后两版的参数差异，形如「a 1→2、b （空）→x」；没差异返回空串
QString paramDiff(const FlowNode& before, const FlowNode& after, const ToolRegistry* pRegistry) {
    // 20261031 ZJH 改后节点类型的参数规格，没注册表时为空（参数按字面比）
    const QVector<abi::ParamSpec> vecSpecs = pRegistry ? pRegistry->paramSpecs(after.strType) : QVector<abi::ParamSpec>();
    QStringList lstKeys;   // 比较哪些键：规格顺序在前，规格外的显式键（按字典序）在后
    for (const abi::ParamSpec& s : vecSpecs) lstKeys << s.strKey;           // 20261031 ZJH 规格里的键按规格顺序先放
    QStringList lstExtra;  // 20261031 ZJH 规格外、但前后任一版写了的键
    for (const QString& k : before.params.keys() + after.params.keys()) {   // 20261031 ZJH 前后两版写过的键都过一遍，去重
        if (!lstKeys.contains(k) && !lstExtra.contains(k)) lstExtra << k;   // 规格里没有的键（老版本留下的等）
    }
    lstExtra.sort();  // 20261031 ZJH 规格外的键按字典序排，输出稳定
    lstKeys += lstExtra;  // 20261031 ZJH 接在规格键后面
    QStringList lstChanged;  // 20261031 ZJH 有差异的条目，形如「键 旧→新」
    for (const QString& k : lstKeys) {  // 20261031 ZJH 逐键比较有效值
        const QVariant vOld = effectiveValue(before, k, vecSpecs);   // 改前有效值
        const QVariant vNew = effectiveValue(after, k, vecSpecs);    // 改后有效值
        if (sameValue(vOld, vNew)) continue;                         // 缺省变显式、3 变 3.0：都不算
        lstChanged << QStringLiteral("%1 %2→%3").arg(k, shownText(vOld), shownText(vNew));  // 20261031 ZJH 记下键名与前后值
    }
    return lstChanged.join(QStringLiteral("、"));                     // 20261031 ZJH 用顿号连成一串，没差异时为空串
}

}   // namespace

// 20261031 ZJH 两份流程的差异文本：删、增改、连线三类依次列出，太多时截断
QString flowAuditText(const Flow& before, const Flow& after, const ToolRegistry* pRegistry) {
    QStringList lstItems;   // 差异条目，按「删 → 增 / 改（改后流程的节点顺序）→ 连线」排
    // ---- 删除的节点（按改前顺序）----
    for (const FlowNode& n : before.nodes) {
        if (!after.node(n.strName)) lstItems << QStringLiteral("删除「%1」").arg(n.strName);  // 20261031 ZJH 改后流程里找不到同名节点：记为删除
    }
    // ---- 新增 / 改动的节点（按改后顺序）----
    for (const FlowNode& n : after.nodes) {
        const FlowNode* pOld = before.node(n.strName);  // 20261031 ZJH 改前流程里同名的节点，找不到说明是新增
        if (!pOld) {   // 新增：带类型，条件节点、判定这类一眼看得出来
            // 20260928 ZJH ④ 终审复查 R1：一加进来就是停用的要写明——否则事后看审计以为它跑过
            lstItems << (n.bEnabled ? QStringLiteral("新增「%1」（%2）").arg(n.strName, n.strType)
                                    : QStringLiteral("新增「%1」（%2，停用）").arg(n.strName, n.strType));
            continue;
        }
        if (pOld->strType != n.strType) {   // 类型变了：参数没法逐键比，只记类型
            lstItems << QStringLiteral("「%1」类型 %2→%3").arg(n.strName, pOld->strType, n.strType);  // 20261031 ZJH 只记类型变化，不再比参数
            continue;
        }
        if (pOld->bEnabled != n.bEnabled) {   // 停用 / 启用：④ 用户原话要进审计的那一项
            lstItems << (n.bEnabled ? QStringLiteral("启用「%1」") : QStringLiteral("停用「%1」")).arg(n.strName);  // 20261031 ZJH 记启用或停用
        }
        const QString strParams = paramDiff(*pOld, n, pRegistry);  // 20261031 ZJH 同类型：逐键比有效参数值
        if (!strParams.isEmpty()) lstItems << QStringLiteral("「%1」改参 %2").arg(n.strName, strParams);        // 20261031 ZJH 有改参就记一条，带上节点名
    }
    // ---- 连线：按多重集比增删；集合相同而顺序不同单独记一条 ----
    // 20261011 ZJH Q2d：默认支在键里带「（默认）」——条件支改挂默认支记一删一增，审计看得出谁改了分支（审计是数据，照旧中文）
    const auto fnEdgeKey = [](const FlowEdge& e) { return e.strFrom + QStringLiteral("→") + e.strTo + (e.isElse() ? QStringLiteral("（默认）") : QString()); };
    QHash<QString, int> mapCount;   // 改前每条边的条数（允许重复边）
    for (const FlowEdge& e : before.edges) ++mapCount[fnEdgeKey(e)];  // 20261031 ZJH 改前每条边按键计数
    QStringList lstAdded;           // 20261031 ZJH 改后才有的连线
    for (const FlowEdge& e : after.edges) {                       // 20261031 ZJH 拿改后的边逐条抵掉改前计数
        const QString k = fnEdgeKey(e);  // 20261031 ZJH 这条边的比较键（含默认支标记）
        if (mapCount.value(k) > 0) { --mapCount[k]; continue; }   // 改前也有：抵掉一条
        lstAdded << k;                                            // 改前没有：新增
    }
    QStringList lstRemoved;  // 20261031 ZJH 改前有、改后没有的连线
    for (const FlowEdge& e : before.edges) {                      // 20261031 ZJH 再扫一遍改前的边，计数没抵完的就是被删的
        const QString k = fnEdgeKey(e);  // 20261031 ZJH 这条边的比较键
        if (mapCount.value(k) > 0) { lstRemoved << k; --mapCount[k]; }   // 抵剩下的：删除
    }
    for (const QString& k : lstRemoved) lstItems << QStringLiteral("连线 −%1").arg(k);  // 20261031 ZJH 先列删掉的连线
    for (const QString& k : lstAdded) lstItems << QStringLiteral("连线 +%1").arg(k);    // 20261031 ZJH 再列新增的连线
    // 20261031 ZJH 增删都没有且条数相同时，再看顺序有没有变
    if (lstAdded.isEmpty() && lstRemoved.isEmpty() && before.edges.size() == after.edges.size()) {
        for (qsizetype i = 0; i < after.edges.size(); ++i) {                       // 20261031 ZJH 逐位比较前后两版的边
            if (fnEdgeKey(before.edges.at(i)) != fnEdgeKey(after.edges.at(i))) {   // 同一批边、顺序不同：首前驱可能变了
                lstItems << QStringLiteral("连线顺序调整");  // 20261031 ZJH 顺序变了只记一条，不逐条列
                break;
            }
        }
    }
    if (lstItems.isEmpty()) return QStringLiteral("无变化");   // 原样再应用一次（关窗自动应用等）
    if (lstItems.size() > kMaxItems) {                         // 太多：只列前面的，报个数
        const qsizetype nRest = lstItems.size() - kMaxItems;   // 20261031 ZJH 超出上限的条数
        lstItems = lstItems.mid(0, kMaxItems);                 // 20261031 ZJH 只保留前面的条目
        lstItems << QStringLiteral("…等 %1 项").arg(nRest);      // 20261031 ZJH 末尾注明省略了多少项
    }
    return lstItems.join(QStringLiteral("；"));                 // 20261031 ZJH 条目之间用全角分号连起来
}

}   // namespace quartz::vision
