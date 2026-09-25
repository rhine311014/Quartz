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

}
