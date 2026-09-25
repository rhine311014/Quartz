#include "FieldPicker.h"

#include "NodeRefs.h"

#include <QHash>
#include <QMetaType>
#include <QQueue>
#include <QSet>

namespace quartz::ui {

namespace {
// 20260925 ZJH 数值类的 QMetaType。bool 也算——判定可以拿"有没有找到"当 0/1 比
bool isNumericType(int nType) {
    switch (nType) {
    case QMetaType::Double: case QMetaType::Float:
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Short: case QMetaType::UShort: case QMetaType::Bool:
        return true;
    default:
        return false;
    }
}
}   // namespace

QStringList upstreamNodes(const vision::Flow& flow, const QString& strNode) {
    // 入边表：谁 → 我
    QHash<QString, QStringList> mapPreds;
    for (const vision::FlowEdge& e : flow.edges) mapPreds[e.strTo] << e.strFrom;
    // 广度优先往回找全部祖先
    QSet<QString> setSeen;
    QQueue<QString> queue;
    queue.enqueue(strNode);
    while (!queue.isEmpty()) {
        const QString strCur = queue.dequeue();
        for (const QString& strPred : mapPreds.value(strCur)) {
            if (strPred == strNode || setSeen.contains(strPred)) continue;   // 自己不算；环上不绕圈
            setSeen.insert(strPred);
            queue.enqueue(strPred);
        }
    }
    // 按拓扑序排（与流程清单同一个顺序，用户看着眼熟）；成环时退回存放顺序
    QString strErr;
    QStringList lstOrder = vision::Flow::topoOrder(flow, &strErr);
    if (lstOrder.size() != flow.nodes.size()) {
        lstOrder.clear();
        for (const vision::FlowNode& n : flow.nodes) lstOrder << n.strName;
    }
    QStringList lst;
    for (const QString& s : lstOrder) if (setSeen.contains(s)) lst << s;
    return lst;
}

QVector<FieldCand> fieldCandidates(const vision::Flow& flow, const vision::ToolRegistry& registry,
                                   const QString& strNode, bool bNumericOnly) {
    QVector<FieldCand> vec;
    for (const QString& strUp : upstreamNodes(flow, strNode)) {
        const vision::FlowNode* pNode = flow.node(strUp);
        if (!pNode) continue;
        const auto pTool = registry.create(pNode->strType);   // 临时实例，只为问它有哪些输出
        if (!pTool) continue;                                  // 插件没加载：这个节点给不出候选
        for (const abi::FieldDesc& fd : pTool->outputFields()) {
            FieldCand c;
            c.strNode = strUp;
            c.strField = fd.strName;
            c.strDisplay = fd.strDisplay;
            c.strUnit = fd.strUnit;
            c.nType = fd.nType;
            c.bNumeric = isNumericType(fd.nType);
            if (bNumericOnly && !c.bNumeric) continue;
            vec.push_back(c);
        }
    }
    return vec;
}

int pickerFormatOf(const QString& strType, const QString& strKey) {
    for (const vision::NodeRefSlot& slot : vision::nodeRefSlots()) {
        if (slot.strKey != strKey) continue;
        if (!slot.strType.isEmpty() && slot.strType != strType) continue;
        switch (slot.format) {
        case vision::NodeRefFormat::BareName:
        case vision::NodeRefFormat::NameList:
        case vision::NodeRefFormat::FieldRef:
        case vision::NodeRefFormat::Template:
            return static_cast<int>(slot.format);
        default:
            return -1;   // 输入图键已有下拉；PLC 写表是整张表
        }
    }
    return -1;
}

QString fieldTypeText(int nType) {
    switch (nType) {
    case QMetaType::Double: case QMetaType::Float: return QStringLiteral("小数");
    case QMetaType::Int: case QMetaType::UInt: case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Short: case QMetaType::UShort: return QStringLiteral("整数");
    case QMetaType::Bool: return QStringLiteral("是否");
    case QMetaType::QString: return QStringLiteral("文字");
    default: {
        const char* szName = QMetaType(nType).name();
        return szName ? QString::fromLatin1(szName) : QStringLiteral("—");
    }
    }
}

QVector<NodeResultRow> nodeResultRows(const QString& strNode, const QVector<abi::FieldDesc>& vecFields,
                                      const QHash<QString, QVariantList>& mapScalars) {
    QVector<NodeResultRow> vec;
    for (const abi::FieldDesc& fd : vecFields) {
        NodeResultRow r;
        r.strField = fd.strName;
        r.strDisplay = fd.strDisplay;
        r.strType = fieldTypeText(fd.nType);
        r.strUnit = fd.strUnit;
        const auto it = mapScalars.constFind(strNode + QLatin1Char('.') + fd.strName);
        r.bHasValue = (it != mapScalars.constEnd() && !it->isEmpty());
        r.strValue = r.bHasValue ? scalarPreview(*it) : QStringLiteral("—");
        vec.push_back(r);
    }
    return vec;
}

QString scalarPreview(const QVariantList& lst) {
    if (lst.isEmpty()) return QStringLiteral("—");
    auto one = [](const QVariant& v) {
        bool bOk = false;
        const double d = v.toDouble(&bOk);
        return bOk ? QString::number(d, 'g', 6) : v.toString();
    };
    if (lst.size() == 1) return one(lst.first());
    QStringList lstHead;
    for (int i = 0; i < 3 && i < lst.size(); ++i) lstHead << one(lst.at(i));
    const QString strMore = lst.size() > 3 ? QStringLiteral(" …") : QString();
    return QStringLiteral("%1%2（共 %3 个）").arg(lstHead.join(QStringLiteral(", ")), strMore).arg(lst.size());
}

QStringList nameListInitialChecks(const QString& strCurrent, const QStringList& lstNodes) {
    if (strCurrent.trimmed().isEmpty()) return lstNodes;   // 空 = 全部上游：全勾
    QStringList lst;
    for (const QString& s : strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts)) lst << s.trimmed();
    return lst;
}

QString nameListResult(const QStringList& lstChecked, const QString& strCurrent, const QStringList& lstNodes) {
    // 原值为空、候选全都还勾着：用户没动，保持空（「全部上游」与「列出此刻全部」语义不同——新连的上游进不进）
    if (strCurrent.trimmed().isEmpty()) {
        bool bAll = !lstNodes.isEmpty();
        for (const QString& s : lstNodes) if (!lstChecked.contains(s)) { bAll = false; break; }
        if (bAll) return QString();
    }
    QStringList lstOut;
    for (const QString& s : lstNodes) if (lstChecked.contains(s)) lstOut << s;   // 按上游顺序
    for (const QString& s : strCurrent.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const QString t = s.trimmed();
        if (!t.isEmpty() && !lstNodes.contains(t) && !lstOut.contains(t)) lstOut << t;   // 不在候选里的原样保留
    }
    return lstOut.join(QLatin1Char(';'));
}

}
