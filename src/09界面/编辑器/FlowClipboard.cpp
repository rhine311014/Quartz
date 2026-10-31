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

// 20261031 ZJH 把选中节点（名、类型、参数、坐标、extra）与两端都在选中集里的边编码成紧凑 JSON 字节串
QByteArray encodeFlowNodes(const vision::Flow& flow, const QStringList& lstNames) {
    QJsonArray arrNodes;  // 20261031 ZJH 编码后的节点数组
    QSet<QString> setPicked;  // 20261031 ZJH 已收进来的节点名，用于去重与筛边
    // 20261031 ZJH 按调用方给的顺序逐个收节点
    for (const QString& strName : lstNames) {
        const vision::FlowNode* pNode = flow.node(strName);    // 20261031 ZJH 按名字在流程里找节点
        if (!pNode || setPicked.contains(strName)) continue;   // 不存在的名字与重复的名字都跳过
        setPicked.insert(strName);  // 20261031 ZJH 记下已收，后面去重与筛边都用它
        QJsonObject o;              // 20261031 ZJH 这个节点的 JSON 对象
        o.insert(QStringLiteral("name"), pNode->strName);      // 20261031 ZJH 原名，粘贴时据此去重和映射
        o.insert(QStringLiteral("type"), pNode->strType);      // 20261031 ZJH 算子类型名
        o.insert(QStringLiteral("params"), pNode->params.toJson());  // 20261031 ZJH 整份参数
        // 20261031 ZJH 坐标包成 x 与 y 的子对象，粘贴时再加偏移
        o.insert(QStringLiteral("pos"), QJsonObject{{QStringLiteral("x"), pNode->dPosX}, {QStringLiteral("y"), pNode->dPosY}});
        o.insert(QStringLiteral("extra"), pNode->extra);             // 20261031 ZJH 节点的附加信息原样带上
        arrNodes.push_back(o);  // 20261031 ZJH 收进节点数组
    }
    if (arrNodes.isEmpty()) return QByteArray();                     // 20261031 ZJH 一个有效节点都没有：返回空字节串
    QJsonArray arrEdges;        // 20261031 ZJH 编码后的内部边数组
    // 20261031 ZJH 遍历全部边，只挑内部边
    for (const vision::FlowEdge& e : flow.edges) {
        if (setPicked.contains(e.strFrom) && setPicked.contains(e.strTo)) {   // 只带两端都在选中集里的边
            QJsonObject oe{{QStringLiteral("from"), e.strFrom}, {QStringLiteral("to"), e.strTo}};  // 20261031 ZJH 起点与终点名
            if (!e.strBranch.isEmpty()) oe.insert(QStringLiteral("branch"), e.strBranch);   // 20261011 ZJH Q2d：默认支带上标记（丢了粘贴出来就是条件支）
            arrEdges.push_back(oe);  // 20261031 ZJH 收进边数组
        }
    }
    // 20261031 ZJH 打包成 nodes 与 edges 两个数组，按紧凑格式输出
    return QJsonDocument(QJsonObject{{QStringLiteral("nodes"), arrNodes}, {QStringLiteral("edges"), arrEdges}}).toJson(QJsonDocument::Compact);
}

// 20261031 ZJH 把剪贴板字节串解回节点与边，格式坏了返回假且两个出参不动
bool decodeFlowNodes(const QByteArray& data, QVector<vision::FlowNode>* pNodes, QVector<vision::FlowEdge>* pEdges, QString* pErr) {
    QJsonParseError err;  // 20261031 ZJH 接住 JSON 解析错误
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);  // 20261031 ZJH 解析字节串
    // 20261031 ZJH 不是 JSON 对象：回填原因并失败
    if (doc.isNull() || !doc.isObject()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowClipboard", "剪贴板内容不是节点数据：%1").arg(err.errorString()); return false; }
    const QJsonObject root = doc.object();  // 20261031 ZJH 顶层对象
    QVector<vision::FlowNode> vecNodes;     // 20261031 ZJH 解出来的节点，全部成功才写出参
    // 20261031 ZJH 逐个解节点
    for (const QJsonValue& v : root.value(QStringLiteral("nodes")).toArray()) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 这个节点的对象
        vision::FlowNode n;                  // 20261031 ZJH 待填的节点
        n.strName = o.value(QStringLiteral("name")).toString();  // 20261031 ZJH 原名
        n.strType = o.value(QStringLiteral("type")).toString();  // 20261031 ZJH 算子类型名
        // 20261031 ZJH 名字或类型缺了：数据坏了，回填原因并失败
        if (n.strName.isEmpty() || n.strType.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowClipboard", "节点缺 name/type"); return false; }
        n.params = abi::ParamSet::fromJson(o.value(QStringLiteral("params")).toObject());  // 20261031 ZJH 参数整份还原
        const QJsonObject pos = o.value(QStringLiteral("pos")).toObject();                 // 20261031 ZJH 坐标子对象
        n.dPosX = pos.value(QStringLiteral("x")).toDouble();  // 20261031 ZJH 横坐标，缺失按 0
        n.dPosY = pos.value(QStringLiteral("y")).toDouble();  // 20261031 ZJH 纵坐标，缺失按 0
        n.extra = o.value(QStringLiteral("extra")).toObject();  // 20261031 ZJH 附加信息原样还原
        vecNodes.push_back(n);  // 20261031 ZJH 收进结果
    }
    QVector<vision::FlowEdge> vecEdges;  // 20261031 ZJH 解出来的边
    // 20261031 ZJH 逐条解边
    for (const QJsonValue& v : root.value(QStringLiteral("edges")).toArray()) {
        const QJsonObject o = v.toObject();  // 20261031 ZJH 这条边的对象
        // 20261031 ZJH 按起点、终点、分支标记构造边
        vision::FlowEdge e{o.value(QStringLiteral("from")).toString(), o.value(QStringLiteral("to")).toString(),
                           o.value(QStringLiteral("branch")).toString()};   // 20261011 ZJH Q2d：分支标记（老剪贴板数据没有 = 普通边）
        // 20261031 ZJH 端点缺了：数据坏了，回填原因并失败
        if (e.strFrom.isEmpty() || e.strTo.isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowClipboard", "边缺 from/to"); return false; }
        vecEdges.push_back(e);  // 20261031 ZJH 收进结果
    }
    if (pNodes) *pNodes = vecNodes;  // 20261031 ZJH 全部解成功才写出参
    if (pEdges) *pEdges = vecEdges;  // 20261031 ZJH 同上，边也一起写出
    return true;                     // 20261031 ZJH 解码成功
}

// 20261031 ZJH 把剪贴板数据粘进模型：加节点、写参数、连内部边，整个打成一步撤销宏，返回新节点名
QStringList pasteFlowNodes(FlowCanvasModel& model, const QByteArray& data, double dOffsetX, double dOffsetY) {
    QVector<vision::FlowNode> vecNodes;  // 20261031 ZJH 解出来的节点
    QVector<vision::FlowEdge> vecEdges;  // 20261031 ZJH 解出来的边
    QString strErr;                      // 20261031 ZJH 解码错误说明（这里不展示）
    // 20261031 ZJH 数据坏了或没有节点：返回空表，撤销栈不动
    if (!decodeFlowNodes(data, &vecNodes, &vecEdges, &strErr) || vecNodes.isEmpty()) return {};
    QStringList lstNew;                // 20261031 ZJH 粘贴出来的新名字，顺序与剪贴板一致
    QHash<QString, QString> mapName;   // 剪贴板里的名字 → 粘贴后的真实名字（去重可能改名）
    // 20261031 ZJH 开一个宏，下面所有命令合成撤销栈上的一步
    model.undoStack()->beginMacro(QCoreApplication::translate("quartz::ui::FlowClipboard", "粘贴 %1 个节点").arg(vecNodes.size()));
    // 20261031 ZJH 第一轮：逐个加节点，拿到去重后的真实名字
    for (const vision::FlowNode& n : vecNodes) {
        // 20260914 ZJH 加节点按显示名去重（"卡尺" 已占 → "卡尺 2"），参数先由 addNode 填规格缺省，再整份覆盖成剪贴板里的：
        // 两步都是命令，撤销时整份旧参数（规格缺省）→ 删节点，宏里顺序倒放
        auto* pAdd = new AddNodeCommand(model, n.strType, n.strName, n.dPosX + dOffsetX, n.dPosY + dOffsetY);
        model.pushCommand(pAdd);  // 20261031 ZJH 推进撤销栈，立即执行加节点
        const QString strNew = pAdd->nodeName();  // 20261031 ZJH 去重后的真实名字
        mapName.insert(n.strName, strNew);        // 20261031 ZJH 记下原名到新名的映射
        lstNew << strNew;         // 20261031 ZJH 收进返回值
    }
    // 20260925 ZJH A3b（阿丘对照时挖出）：**参数要等所有节点都加完、拿到完整的改名表之后再写，并改写粘贴集内部的引用**。
    // 原先加一个节点就立刻原样写参数：粘贴一组「卡尺 + 判定」，新卡尺被改名成「卡尺 2」、连线也重接了，
    // 但「判定 2」的参数里写的还是「卡尺」——**读的是原来那个卡尺**，两个判定判同一个量，新卡尺的结果没人看，不报任何错。
    // 只改粘贴集内部的引用（mapName 里只有粘贴的节点）；指向粘贴集以外的节点照旧——那本来就是用户要的
    // （例如粘贴出的「找圆 2」读的仍是原来的「预处理.image」）。怎么认、怎么改都在 NodeRefs 那一张表里
    for (const vision::FlowNode& n : vecNodes) {
        abi::ParamSet params = n.params;  // 20261031 ZJH 剪贴板里那份参数的副本
        // 20260927 ZJH ②：按**有效值**改写（带注册表）——复制来的参数可能是稀疏的（没写 imageFrom，靠缺省读「图像源.image」），
        // 粘贴「图像源 + 找圆」得到「图像源 2 + 找圆 2」时，找圆 2 原先仍读原来那台相机
        vision::rewriteNodeRefs(n.strType, params, mapName, model.registry());
        model.pushCommand(new SetParamsCommand(model, mapName.value(n.strName), params));  // 20261031 ZJH 改写过引用的参数逐键覆盖进新节点，可撤销
    }
    // 20261031 ZJH 第三轮：按新名字重连内部边
    for (const vision::FlowEdge& e : vecEdges) {
        const QString strFrom = mapName.value(e.strFrom), strTo = mapName.value(e.strTo);  // 20261031 ZJH 两端换成粘贴后的新名字
        if (strFrom.isEmpty() || strTo.isEmpty()) continue;   // 边指向剪贴板外的节点（编码时已经过滤，防御）
        auto* pConnect = new ConnectCommand(model, strFrom, strTo);   // 被拒（理论上不会）会自动作废
        pConnect->setBranch(e.strBranch);                              // 20261011 ZJH Q2d：默认支照原样连成默认支
        model.pushCommand(pConnect);  // 20261031 ZJH 推进撤销栈，立即连线
    }
    model.undoStack()->endMacro();    // 20261031 ZJH 宏结束，撤销一次全部回去
    return lstNew;                    // 20261031 ZJH 返回新节点名
}

}
