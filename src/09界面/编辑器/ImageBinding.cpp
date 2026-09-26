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

// 20260927 ZJH P4：节点此刻实际读哪张图——参数里写了就是它，没写（稀疏配方）就是规格缺省。
// 随仓库发的示例配方吃图节点都没写 imageFrom，按缺省读「图像源.image」；把「没写」当空串，会把跟着线走的节点当成「没在读这条链」
QString effectiveImageFrom(const vision::ToolRegistry& registry, const vision::FlowNode& node) {
    if (node.params.contains(kKeyImageFrom)) return node.params.value(kKeyImageFrom).toString();
    for (const abi::ParamSpec& spec : registry.paramSpecs(node.strType)) {
        if (spec.strKey == kKeyImageFrom) return spec.varDefault.toString();   // 与算子缺键时的回退同一口径
    }
    return QString();   // 规格里没有这个键：不吃图
}
}   // namespace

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
    // 20260927 ZJH 换位之后的拓扑：先删后加，与画布里 DisconnectCommand（按下标删）/ ConnectCommand（追加到末尾）同一顺序，
    // 首前驱才与真跑时一致
    vision::Flow flowAfter = flowEff;
    for (const vision::FlowEdge& e : vecRemove) {
        for (qsizetype i = 0; i < flowAfter.edges.size(); ++i) {
            // 同方向同端点的那一条；删掉就停（同一对端点不会有两条）
            if (flowAfter.edges[i].strFrom == e.strFrom && flowAfter.edges[i].strTo == e.strTo) { flowAfter.edges.remove(i); break; }
        }
    }
    for (const vision::FlowEdge& e : vecAdd) flowAfter.edges.push_back(e);
    // 按加边顺序（进入边、两者之间、离开边 = 自上而下）逐个判：下游不出图的节点照抄上游的输入图键，上游先改好下游才继承得对
    QSet<QString> setSeen;   // 每个节点只判一次：换上来的节点会接手被越过者的**全部**前驱（多条加边指向它），按首前驱那条定
    for (const vision::FlowEdge& eAdd : vecAdd) {
        if (setSeen.contains(eAdd.strTo)) continue;   // 已按它的首前驱判过
        setSeen.insert(eAdd.strTo);
        const vision::FlowNode* pBefore = flowEff.node(eAdd.strTo);
        // 节点不在 / 不吃图 / 多键（顺序有语义，连线给不了）：不动
        if (!pBefore || !nodeTakesImageInput(registry, pBefore->strType) || imageInputIsMultiKey(registry, pBefore->strType)) continue;
        QString strOldPred;   // 换位之前它从哪条线进来
        for (const vision::FlowEdge& eRm : vecRemove) {
            if (eRm.strTo == eAdd.strTo) { strOldPred = eRm.strFrom; break; }
        }
        if (strOldPred.isEmpty() || strOldPred == eAdd.strFrom) continue;   // 进来的线没换：不动
        const QString strCur = effectiveImageFrom(registry, *pBefore);
        // 没在读原前驱那条链的图（手工指到了别处）：不动。与删线改绑同一判据
        if (strCur.isEmpty() || strCur != imageKeyForUpstream(flowEff, registry, strOldPred)) continue;
        const QString strNew = imageKeyForUpstream(flowAfter, registry, eAdd.strFrom);
        if (strNew.isEmpty() || strNew == strCur) continue;   // 新链出不了图（保持原值让算子照常报错）/ 本来就对
        flowAfter.node(eAdd.strTo)->params.set(kKeyImageFrom, strNew);   // 更下游不出图时继承的是改后的值
        vecOut.push_back({eAdd.strTo, strNew});
    }
    return vecOut;   // 空 = 谁都不用改
}

}   // namespace quartz::ui
