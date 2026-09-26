// 20260918 ZJH P1「连线即数据」：见 ImageBinding.h 头注
#include "ImageBinding.h"

#include "ParamSpec.h"
#include "ResultTable.h"   // 20260918 ZJH keyOf：图键的拼法只有这一份实现，界面不自己拼 "节点.字段"

#include <QSet>

namespace quartz::ui {

namespace {
// 20260918 ZJH 两个键名各自只出现一次：写错一个字母就是"连线看着连上了、参数纹丝不动"，而且不报错
const QLatin1String kKeyImageFrom("imageFrom");
const QLatin1String kFieldImage("image");
}   // namespace

QString effectiveImageFrom(const vision::ToolRegistry& registry, const vision::FlowNode& node) {
    if (node.params.contains(kKeyImageFrom)) return node.params.value(kKeyImageFrom).toString();
    for (const abi::ParamSpec& spec : registry.paramSpecs(node.strType)) {
        if (spec.strKey == kKeyImageFrom) return spec.varDefault.toString();   // 与算子缺键时的回退同一口径
    }
    return QString();   // 规格里没有这个键：不吃图
}

bool nodeTakesImageInput(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::ParamSpec& spec : registry.paramSpecs(strType)) {
        if (spec.strKey == kKeyImageFrom) return true;
    }
    return false;
}

bool nodeEmitsImage(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {
        if (fd.strName == kFieldImage) return true;
    }
    return false;
}

QString imageKeyForUpstream(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFrom) {
    // 20260918 ZJH 沿首前驱链往上找第一个出图的节点。setVisited 是环保护：正常流程不会成环
    // （FlowCanvasModel::connect 挡住了），但本函数也会被"还没提交、正在编辑"的草稿调用，
    // 宁可返回空串也不能在界面线程里转死循环
    QSet<QString> setVisited;
    QString strCur = strFrom;
    while (!strCur.isEmpty() && !setVisited.contains(strCur)) {
        setVisited.insert(strCur);
        const vision::FlowNode* pNode = flow.node(strCur);
        if (!pNode) return QString();   // 名字不在流程里：算不出键，让调用方保持原值
        if (nodeEmitsImage(registry, pNode->strType)) return abi::ResultTable::keyOf(strCur, kFieldImage);
        // 20260918 ZJH 这个节点不出图（形状匹配、找圆这一类）：**它读哪张，下游就读哪张**。
        // 优先照抄它自己的 imageFrom——那是已经绑好的事实，比再往上溯一遍更准（它可能被用户手工指到了
        // 别的分支）。为空才继续沿首前驱上溯
        const QString strInherit = pNode->params.value(kKeyImageFrom).toString();
        // 20260918 ZJH 继承来的键要**核一下它指的节点还在不在**。为什么会不在：FlowCanvasModel::addNode 给新节点
        // 填的是规格缺省值，而 22 个吃图算子的缺省都是「图像源.image」——用户把采集节点命名成「相机A」时，
        // 一个刚拖进来、还没连线的找圆，imageFrom 就指着一个流程里根本没有的「图像源」。照抄它等于把这个
        // 假键往下游传染；核过之后不认它，继续沿前驱上溯，最坏返回空串（调用方保持原值，算子照常报错）
        if (!strInherit.isEmpty()) {
            const QString strOwner = strInherit.section(QLatin1Char('.'), 0, 0);
            if (flow.node(strOwner)) return strInherit;
        }
        const QStringList lstPreds = flow.predecessors(strCur);
        strCur = lstPreds.isEmpty() ? QString() : lstPreds.first();
    }
    return QString();
}

bool imageInputIsMultiKey(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::ParamSpec& spec : registry.paramSpecs(strType)) {
        if (spec.strKey == kKeyImageFrom) return spec.bMultiKey;
    }
    return false;   // 没有这个键：谈不上多键
}

bool bindImageInput(vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFrom, const QString& strTo) {
    vision::FlowNode* pTo = flow.node(strTo);
    if (!pTo) return false;
    if (!nodeTakesImageInput(registry, pTo->strType)) return false;   // 判定 / PLC 读写 / 发送结果：不吃图，不碰
    // 20260923 ZJH 多键（景深融合 / 光度立体）：不碰。理由写在头注——顺序有语义，连线顺序给不了
    if (imageInputIsMultiKey(registry, pTo->strType)) return false;
    const QString strKey = imageKeyForUpstream(flow, registry, strFrom);
    if (strKey.isEmpty()) return false;                                // 上游那条链一张图都出不来：保持原值，让算子照常报"没有输入图"
    if (pTo->params.value(kKeyImageFrom).toString() == strKey) return false;   // 本来就是它：不写、也不记撤销
    pTo->params.set(kKeyImageFrom, strKey);
    return true;
}

QString rebindKeyAfterDisconnect(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strFrom,
                                 const QString& strTo, const QStringList& lstLeft) {
    const vision::FlowNode* pDown = flowEff.node(strTo);
    if (!pDown || !nodeTakesImageInput(registry, pDown->strType) || imageInputIsMultiKey(registry, pDown->strType)) return QString();
    const QString strOld = effectiveImageFrom(registry, *pDown);   // 20260927 ZJH P4：没写按缺省（原先当空串，稀疏配方里删线从不改绑）
    // 20260926 ZJH 下游没在读这条线上游那条链的图（手工指到了别处，或本来就读别的前驱）：不动
    if (strOld.isEmpty() || strOld != imageKeyForUpstream(flowEff, registry, strFrom)) return QString();
    QString strFirst;
    for (const QString& strPred : lstLeft) {
        const QString strKey = imageKeyForUpstream(flowEff, registry, strPred);
        if (strKey.isEmpty()) continue;             // 这条链一张图都出不了（PLC 读取之类）：跳过
        if (strKey == strOld) return QString();     // 20260926 ZJH D1-R2：剩下的线里还有谁供着这张图：不动
        if (strFirst.isEmpty()) strFirst = strKey;  // 记下第一条出得了图的
    }
    return strFirst == strOld ? QString() : strFirst;   // 一条都出不了图 → 空串 = 保持原值，让算子照常报错
}

QVector<QPair<QString, QString>> rebindAfterReorder(const vision::Flow& flowEff, const vision::ToolRegistry& registry,
                                                    const QVector<vision::FlowEdge>& vecRemove, const QVector<vision::FlowEdge>& vecAdd) {
    QVector<QPair<QString, QString>> vecOut;   // <节点, 新图键>
    // 20260927 ZJH 换位之后的拓扑，与画布 reorderInChain 执行的完全一样：删加两边条数相同时逐对**原位**替换（ReplaceEdgeCommand），
    // 各节点前驱的先后不变；否则先删后追加（DisconnectCommand / ConnectCommand）。首前驱对不上，继承来的图键就算错
    vision::Flow flowAfter = flowEff;
    const auto fnIndexOf = [&flowAfter](const vision::FlowEdge& e) -> qsizetype {
        for (qsizetype i = 0; i < flowAfter.edges.size(); ++i) {
            if (flowAfter.edges[i].strFrom == e.strFrom && flowAfter.edges[i].strTo == e.strTo) return i;   // 第一条（配方可能带重复边）
        }
        return -1;
    };
    if (vecRemove.size() == vecAdd.size()) {
        for (qsizetype i = 0; i < vecRemove.size(); ++i) {
            const qsizetype n = fnIndexOf(vecRemove[i]);
            if (n < 0) continue;
            // 20260927 ZJH P4-R3：新边已经有了（配方带重复边）：旧边只删不换，与 ReplaceEdgeCommand 同一判据
            if (fnIndexOf(vecAdd[i]) >= 0) flowAfter.edges.remove(n);
            else flowAfter.edges[n] = vecAdd[i];   // 原位
        }
    } else {
        for (const vision::FlowEdge& e : vecRemove) {
            const qsizetype n = fnIndexOf(e);
            if (n >= 0) flowAfter.edges.remove(n);
        }
        for (const vision::FlowEdge& e : vecAdd) flowAfter.edges.push_back(e);
    }
    // 20260927 ZJH P4 复查（wf_f98c4cab-110）：原先只判加边的终点、且按「第一条旧入边」认跟的是谁，漏两类：
    //   · 更下游经不出图节点继承来的显式键（图像源→预处理1→预处理2→定位→卡尺，卡尺连线时抄的是定位读的 预处理2.image）
    //     换位后定位改了、卡尺没改，两者读成两张图；
    //   · 被越过的节点有多个前驱、读的是后连的那条，首前驱判据把它当成手工指定。
    // 改成：按换位后的拓扑序走**每个**节点；「跟着线走」= 它读的正是**某个**前驱那条链给的图（换位前算）；
    // 跟的那条线还在就接着跟它（那条链上游可能变了），换掉了就跟占了那个位置的新前驱。上游先算、改绑写进副本，下游继承的才是改后的值
    // 换位之前这个节点跟的是哪个前驱；空 = 没在跟线走（手工指定 / 不吃图 / 多键 / 没有前驱）
    const auto fnFollowed = [&flowEff, &registry](const QString& strNode) -> QString {
        const vision::FlowNode* pNode = flowEff.node(strNode);
        if (!pNode || !nodeTakesImageInput(registry, pNode->strType) || imageInputIsMultiKey(registry, pNode->strType)) return QString();
        const QString strCur = effectiveImageFrom(registry, *pNode);
        if (strCur.isEmpty()) return QString();
        for (const QString& strPred : flowEff.predecessors(strNode)) {
            if (imageKeyForUpstream(flowEff, registry, strPred) == strCur) return strPred;   // 读的正是这条链给的图
        }
        return QString();
    };
    QString strErr;
    const QStringList lstOrder = vision::Flow::topoOrder(flowAfter, &strErr);   // 成环（不该发生）时为空：谁都不改
    for (const QString& strNode : lstOrder) {
        const QString strFollowed = fnFollowed(strNode);
        if (strFollowed.isEmpty()) continue;
        const QStringList lstPredsAfter = flowAfter.predecessors(strNode);
        QString strNewPred;   // 换位之后该跟的前驱
        if (lstPredsAfter.contains(strFollowed)) {
            strNewPred = strFollowed;   // 跟的那条线还在：接着跟它
        } else {
            // 20260927 ZJH P4-R2：跟的那条线被换掉了——跟**替它的那条新线**，不在全部前驱里挑（汇合节点另有旁支前驱时，
            // 按「全部前驱」挑会接到不相干的旁支上）。新线 = 换位后有、换位前没有的前驱
            const QStringList lstPredsBefore = flowEff.predecessors(strNode);
            QStringList lstNew;
            for (const QString& s : lstPredsAfter) {
                if (!lstPredsBefore.contains(s)) lstNew << s;
            }
            if (lstNew.size() == 1) {
                strNewPred = lstNew.first();   // 被越过者（换成移上来的节点）、被越过者的后继（换成被越过者）
            } else if (lstNew.size() > 1) {
                // 只有移上来的节点会一次接手多条（被越过者的全部前驱）：被越过者当时跟哪条它就跟哪条（它占了被越过者的位置）；
                // 被越过者没在跟线（手工 / 不吃图）就跟第一条，与当场连那根线同一结果
                const QString strHeir = fnFollowed(strFollowed);
                strNewPred = lstNew.contains(strHeir) ? strHeir : lstNew.first();
            }
        }
        if (strNewPred.isEmpty()) continue;   // 换完没有前驱了（成了链首）：保持原值，让算子照常报错
        const QString strCur = effectiveImageFrom(registry, *flowEff.node(strNode));
        const QString strNew = imageKeyForUpstream(flowAfter, registry, strNewPred);
        if (strNew.isEmpty() || strNew == strCur) continue;   // 新链出不了图（保持原值）/ 本来就对（不相干的节点都走这里）
        flowAfter.node(strNode)->params.set(kKeyImageFrom, strNew);   // 更下游不出图时继承的是改后的值
        vecOut.push_back({strNode, strNew});
    }
    return vecOut;   // 空 = 谁都不用改
}

}   // namespace quartz::ui
