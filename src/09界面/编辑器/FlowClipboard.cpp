// 20260914 ZJH M1-T7b：节点整体复制/粘贴的编码与粘贴逻辑（见 FlowClipboard.h 头注）
#include "FlowClipboard.h"
#include "FlowCanvasModel.h"
#include "FlowCommands.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUndoStack>

namespace quartz::ui {

QByteArray encodeFlowNodes(const vision::Flow& flow, const QStringList& lstNames) {
    QJsonArray arrNodes;
    QSet<QString> setPicked;
    for (const QString& strName : lstNames) {
        const vision::FlowNode* pNode = flow.node(strName);
        if (!pNode || setPicked.contains(strName)) continue;   // 不存在的名字与重复的名字都跳过
        setPicked.insert(strName);
        QJsonObject o;
        o.insert(QStringLiteral("name"), pNode->strName);
        o.insert(QStringLiteral("type"), pNode->strType);
        o.insert(QStringLiteral("params"), pNode->params.toJson());
        o.insert(QStringLiteral("pos"), QJsonObject{{QStringLiteral("x"), pNode->dPosX}, {QStringLiteral("y"), pNode->dPosY}});
        o.insert(QStringLiteral("extra"), pNode->extra);
        arrNodes.push_back(o);
    }
    if (arrNodes.isEmpty()) return QByteArray();
    QJsonArray arrEdges;
    for (const vision::FlowEdge& e : flow.edges) {
        if (setPicked.contains(e.strFrom) && setPicked.contains(e.strTo)) {   // 只带两端都在选中集里的边
            arrEdges.push_back(QJsonObject{{QStringLiteral("from"), e.strFrom}, {QStringLiteral("to"), e.strTo}});
        }
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("nodes"), arrNodes}, {QStringLiteral("edges"), arrEdges}}).toJson(QJsonDocument::Compact);
}

bool decodeFlowNodes(const QByteArray& data, QVector<vision::FlowNode>* pNodes, QVector<vision::FlowEdge>* pEdges, QString* pErr) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QStringLiteral("剪贴板内容不是节点数据：%1").arg(err.errorString()); return false; }
    const QJsonObject root = doc.object();
    QVector<vision::FlowNode> vecNodes;
    for (const QJsonValue& v : root.value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject o = v.toObject();
        vision::FlowNode n;
        n.strName = o.value(QStringLiteral("name")).toString();
        n.strType = o.value(QStringLiteral("type")).toString();
        if (n.strName.isEmpty() || n.strType.isEmpty()) { if (pErr) *pErr = QStringLiteral("节点缺 name/type"); return false; }
        n.params = abi::ParamSet::fromJson(o.value(QStringLiteral("params")).toObject());
        const QJsonObject pos = o.value(QStringLiteral("pos")).toObject();
        n.dPosX = pos.value(QStringLiteral("x")).toDouble();
        n.dPosY = pos.value(QStringLiteral("y")).toDouble();
        n.extra = o.value(QStringLiteral("extra")).toObject();
        vecNodes.push_back(n);
    }
    QVector<vision::FlowEdge> vecEdges;
    for (const QJsonValue& v : root.value(QStringLiteral("edges")).toArray()) {
        const QJsonObject o = v.toObject();
        vision::FlowEdge e{o.value(QStringLiteral("from")).toString(), o.value(QStringLiteral("to")).toString()};
        if (e.strFrom.isEmpty() || e.strTo.isEmpty()) { if (pErr) *pErr = QStringLiteral("边缺 from/to"); return false; }
        vecEdges.push_back(e);
    }
    if (pNodes) *pNodes = vecNodes;
    if (pEdges) *pEdges = vecEdges;
    return true;
}

QStringList pasteFlowNodes(FlowCanvasModel& model, const QByteArray& data, double dOffsetX, double dOffsetY) {
    QVector<vision::FlowNode> vecNodes;
    QVector<vision::FlowEdge> vecEdges;
    QString strErr;
    if (!decodeFlowNodes(data, &vecNodes, &vecEdges, &strErr) || vecNodes.isEmpty()) return {};
    QStringList lstNew;
    QHash<QString, QString> mapName;   // 剪贴板里的名字 → 粘贴后的真实名字（去重可能改名）
    model.undoStack()->beginMacro(QStringLiteral("粘贴 %1 个节点").arg(vecNodes.size()));
    for (const vision::FlowNode& n : vecNodes) {
        // 20260914 ZJH 加节点按显示名去重（"卡尺" 已占 → "卡尺 2"），参数先由 addNode 填规格缺省，再整份覆盖成剪贴板里的：
        // 两步都是命令，撤销时整份旧参数（规格缺省）→ 删节点，宏里顺序倒放
        auto* pAdd = new AddNodeCommand(model, n.strType, n.strName, n.dPosX + dOffsetX, n.dPosY + dOffsetY);
        model.pushCommand(pAdd);
        const QString strNew = pAdd->nodeName();
        mapName.insert(n.strName, strNew);
        lstNew << strNew;
        model.pushCommand(new SetParamsCommand(model, strNew, n.params));
    }
    for (const vision::FlowEdge& e : vecEdges) {
        const QString strFrom = mapName.value(e.strFrom), strTo = mapName.value(e.strTo);
        if (strFrom.isEmpty() || strTo.isEmpty()) continue;   // 边指向剪贴板外的节点（编码时已经过滤，防御）
        model.pushCommand(new ConnectCommand(model, strFrom, strTo));   // 被拒（理论上不会）会自动作废
    }
    model.undoStack()->endMacro();
    return lstNew;
}

}
