// 20260914 ZJH M1-T7b：节点整体复制/粘贴的编码与粘贴逻辑（见 FlowClipboard.h 头注）
#include "FlowClipboard.h"
#include "FlowCanvasModel.h"
#include "FlowCommands.h"
#include "NodeRefs.h"   // 20260925 ZJH A3b：粘贴时改写粘贴集内部的节点引用

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QUndoStack>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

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
            QJsonObject oe{{QStringLiteral("from"), e.strFrom}, {QStringLiteral("to"), e.strTo}};
            if (!e.strBranch.isEmpty()) oe.insert(QStringLiteral("branch"), e.strBranch);   // 20261011 ZJH Q2d：默认支带上标记（丢了粘贴出来就是条件支）
            arrEdges.push_back(oe);
        }
    }
    return QJsonDocument(QJsonObject{{QStringLiteral("nodes"), arrNodes}, {QStringLiteral("edges"), arrEdges}}).toJson(QJsonDocument::Compact);
}

bool decodeFlowNodes(const QByteArray& data, QVector<vision::FlowNode>* pNodes, QVector<vision::FlowEdge>* pEdges, QString* pErr) {
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowClipboard", "剪贴板内容不是节点数据：%1").arg(err.errorString()); return false; }
    const QJsonObject root = doc.object();
    QVector<vision::FlowNode> vecNodes;
    for (const QJsonValue& v : root.value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject o = v.toObject();
        vision::FlowNode n;
        n.strName = o.value(QStringLiteral("name")).toString();
        n.strType = o.value(QStringLiteral("type")).toString();
        if (n.strName.isEmpty() || n.strType.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowClipboard", "节点缺 name/type"); return false; }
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
        vision::FlowEdge e{o.value(QStringLiteral("from")).toString(), o.value(QStringLiteral("to")).toString(),
                           o.value(QStringLiteral("branch")).toString()};   // 20261011 ZJH Q2d：分支标记（老剪贴板数据没有 = 普通边）
        if (e.strFrom.isEmpty() || e.strTo.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowClipboard", "边缺 from/to"); return false; }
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
    model.undoStack()->beginMacro(QCoreApplication::translate("quartz::ui::FlowClipboard", "粘贴 %1 个节点").arg(vecNodes.size()));
    for (const vision::FlowNode& n : vecNodes) {
        // 20260914 ZJH 加节点按显示名去重（"卡尺" 已占 → "卡尺 2"），参数先由 addNode 填规格缺省，再整份覆盖成剪贴板里的：
        // 两步都是命令，撤销时整份旧参数（规格缺省）→ 删节点，宏里顺序倒放
        auto* pAdd = new AddNodeCommand(model, n.strType, n.strName, n.dPosX + dOffsetX, n.dPosY + dOffsetY);
        model.pushCommand(pAdd);
        const QString strNew = pAdd->nodeName();
        mapName.insert(n.strName, strNew);
        lstNew << strNew;
    }
    // 20260925 ZJH A3b（阿丘对照时挖出）：**参数要等所有节点都加完、拿到完整的改名表之后再写，并改写粘贴集内部的引用**。
    // 原先加一个节点就立刻原样写参数：粘贴一组「卡尺 + 判定」，新卡尺被改名成「卡尺 2」、连线也重接了，
    // 但「判定 2」的参数里写的还是「卡尺」——**读的是原来那个卡尺**，两个判定判同一个量，新卡尺的结果没人看，不报任何错。
    // 只改粘贴集内部的引用（mapName 里只有粘贴的节点）；指向粘贴集以外的节点照旧——那本来就是用户要的
    // （例如粘贴出的「找圆 2」读的仍是原来的「预处理.image」）。怎么认、怎么改都在 NodeRefs 那一张表里
    for (const vision::FlowNode& n : vecNodes) {
        abi::ParamSet params = n.params;
        // 20260927 ZJH ②：按**有效值**改写（带注册表）——复制来的参数可能是稀疏的（没写 imageFrom，靠缺省读「图像源.image」），
        // 粘贴「图像源 + 找圆」得到「图像源 2 + 找圆 2」时，找圆 2 原先仍读原来那台相机
        vision::rewriteNodeRefs(n.strType, params, mapName, model.registry());
        model.pushCommand(new SetParamsCommand(model, mapName.value(n.strName), params));
    }
    for (const vision::FlowEdge& e : vecEdges) {
        const QString strFrom = mapName.value(e.strFrom), strTo = mapName.value(e.strTo);
        if (strFrom.isEmpty() || strTo.isEmpty()) continue;   // 边指向剪贴板外的节点（编码时已经过滤，防御）
        auto* pConnect = new ConnectCommand(model, strFrom, strTo);   // 被拒（理论上不会）会自动作废
        pConnect->setBranch(e.strBranch);                              // 20261011 ZJH Q2d：默认支照原样连成默认支
        model.pushCommand(pConnect);
    }
    model.undoStack()->endMacro();
    return lstNew;
}

}
