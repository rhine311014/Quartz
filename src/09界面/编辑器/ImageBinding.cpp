// 20260918 ZJH P1「连线即数据」：见 ImageBinding.h 头注
#include "ImageBinding.h"

#include "NodeRefs.h"    // 20261026 ZJH P2-c2：referencedTargets（读哪张图与引用体检同一个解析）
#include "ParamSpec.h"
#include "ResultTable.h"   // 20260918 ZJH keyOf：图键的拼法只有这一份实现，界面不自己拼 "节点.字段"

#include <QSet>

namespace quartz::ui {

namespace {
// 20260918 ZJH 两个键名各自只出现一次：写错一个字母就是"连线看着连上了、参数纹丝不动"，而且不报错
const QLatin1String kKeyImageFrom("imageFrom");
const QLatin1String kFieldImage("image");  // 20261031 ZJH 输出字段里图像那一项的字段名
}   // namespace

// 20261031 ZJH 节点实际读的图键：参数里写了就用写的，没写就用规格缺省值
QString effectiveImageFrom(const vision::ToolRegistry& registry, const vision::FlowNode& node) {
    if (node.params.contains(kKeyImageFrom)) return node.params.value(kKeyImageFrom).toString();  // 20261031 ZJH 参数里写了这个键：以它为准
    // 20261031 ZJH 没写：去规格里找这个键的缺省值
    for (const abi::ParamSpec& spec : registry.paramSpecs(node.strType)) {
        if (spec.strKey == kKeyImageFrom) return spec.varDefault.toString();   // 与算子缺键时的回退同一口径
    }
    return QString();   // 规格里没有这个键：不吃图
}

namespace {

// 20261026 ZJH P2-c2：imageCamerasOf 的一次遍历（记忆 + 栈上集合判环）
struct CameraWalk {
    const vision::ToolRegistry& registry;               // 20261026 ZJH 注册表（槽规格、出不出图）
    const QStringList& lstCameras;                      // 20261026 ZJH 工位相机（空相机参数 = 第一台）
    QHash<QString, const vision::FlowNode*> mapNodes;   // 20261026 ZJH 名字 → 节点（Flow::node 是线性扫）
    QHash<QString, QStringList> mapMemo;                // 20261026 ZJH 算过的
    QSet<QString> setOnStack;                           // 20261026 ZJH 正在算的（再碰到 = 成环）

    // 20261026 ZJH 这个节点读的是哪几台相机（按先后去重）
    QStringList of(const QString& strNode) {
        const auto itMemo = mapMemo.constFind(strNode);   // 20261026 ZJH 算过：直接用
        if (itMemo != mapMemo.cend()) return itMemo.value();                // 20261031 ZJH 已经算过的节点直接用记下的结果
        const vision::FlowNode* pNode = mapNodes.value(strNode, nullptr);   // 20261026 ZJH 这个节点
        if (!pNode || setOnStack.contains(strNode)) return {};             // 20261026 ZJH 不在流程里 / 成环：没有
        setOnStack.insert(strNode);   // 20261026 ZJH 进栈
        QStringList lstOut;           // 20261026 ZJH 结果
        if (pNode->strType == QLatin1String("ImageSource")) {   // 20261026 ZJH 图像源：看它自己
            const QString strSrc = pNode->params.value(QStringLiteral("source")).toString();   // 20261026 ZJH 来源（缺键 = 相机）
            if (strSrc != QLatin1String("file") && strSrc != QLatin1String("folder")) {        // 20261026 ZJH 同 frameSourceOf：只有这两样不读相机
                const QString strCam = pNode->params.value(QStringLiteral("camera")).toString().trimmed();   // 20261026 ZJH 它读哪台
                lstOut << (strCam.isEmpty() ? lstCameras.first() : strCam);                                // 20261026 ZJH 空 = 工位第一台
            }
        } else {   // 20261026 ZJH 别的：顺着用着的输入图槽往上
            // 20261031 ZJH 逐个看节点引用的上游目标，只挑读图的槽
            for (const vision::NodeRefHit& hit : vision::referencedTargets(pNode->strType, pNode->params, registry.paramSpecs(pNode->strType))) {
                if (hit.strKey != QLatin1String("imageFrom") && hit.strKey != QLatin1String("imageFromB")) continue;   // 20261026 ZJH 只看读图的槽
                const vision::FlowNode* pUp = mapNodes.value(hit.target.strNode, nullptr);   // 20261026 ZJH 出这张图的节点
                // 20261026 ZJH 核上游真出图：字段是 image、类型出图、没停用（运行时读不到的键不算——那种工具自己会报「没有输入图」）
                if (!pUp || hit.target.strField != QLatin1String("image") || !pUp->bEnabled || !nodeEmitsImage(registry, pUp->strType)) continue;
                for (const QString& strCam : of(hit.target.strNode)) {   // 20261026 ZJH 上游读的相机
                    if (!lstOut.contains(strCam)) lstOut << strCam;       // 20261026 ZJH 去重、保持先后
                }
            }
        }
        setOnStack.remove(strNode);       // 20261026 ZJH 出栈
        mapMemo.insert(strNode, lstOut);  // 20261026 ZJH 记下
        return lstOut;                    // 20261026 ZJH 交回
    }
};

}   // namespace

// 20261031 ZJH 多相机工位里每个读图节点读的是哪几台相机，单相机工位返回空表
QHash<QString, QStringList> imageCamerasOf(const vision::Flow& flow, const vision::ToolRegistry& registry, const QStringList& lstCameras) {
    QHash<QString, QStringList> mapOut;   // 20261026 ZJH 节点 → 相机
    if (lstCameras.size() < 2) return mapOut;   // 20261026 ZJH 单相机工位：不写
    CameraWalk walk{registry, lstCameras, {}, {}, {}};   // 20261026 ZJH 一次遍历
    for (const vision::FlowNode& n : flow.nodes) walk.mapNodes.insert(n.strName, &n);   // 20261026 ZJH 名字索引
    for (const vision::FlowNode& n : flow.nodes) {   // 20261026 ZJH 逐个节点
        const QStringList lst = walk.of(n.strName);   // 20261026 ZJH 它读的相机
        if (!lst.isEmpty()) mapOut.insert(n.strName, lst);   // 20261026 ZJH 读图的才有
    }
    return mapOut;   // 20261026 ZJH 交回
}

// 20261031 ZJH 按规格判这类节点吃不吃图：规格里有输入图键就吃
bool nodeTakesImageInput(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::ParamSpec& spec : registry.paramSpecs(strType)) {  // 20261031 ZJH 逐个参数规格找输入图键
        if (spec.strKey == kKeyImageFrom) return true;                 // 20261031 ZJH 有这个键：吃图
    }
    return false;  // 20261031 ZJH 规格里没有：不吃图（判定、PLC 读写等）
}

// 20261031 ZJH 按输出字段判这类节点出不出图：有名为 image 的字段就出
bool nodeEmitsImage(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {  // 20261031 ZJH 逐个输出字段找图像字段
        if (fd.strName == kFieldImage) return true;                    // 20261031 ZJH 有图像字段：出图
    }
    return false;  // 20261031 ZJH 没有：不出图
}

// 20261031 ZJH 算下游接在这个上游后面时该读的图键，算不出返回空串
QString imageKeyForUpstream(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFrom) {
    // 20260918 ZJH 沿首前驱链往上找第一个出图的节点。setVisited 是环保护：正常流程不会成环
    // （FlowCanvasModel::connect 挡住了），但本函数也会被"还没提交、正在编辑"的草稿调用，
    // 宁可返回空串也不能在界面线程里转死循环
    QSet<QString> setVisited;  // 20261031 ZJH 走过的节点，碰到第二次就停
    QString strCur = strFrom;  // 20261031 ZJH 从连线的上游端开始往上溯
    // 20261031 ZJH 沿首前驱一路往上，直到链首或碰到走过的节点
    while (!strCur.isEmpty() && !setVisited.contains(strCur)) {
        setVisited.insert(strCur);      // 20261031 ZJH 记下已走过
        const vision::FlowNode* pNode = flow.node(strCur);  // 20261031 ZJH 当前这一跳的节点
        if (!pNode) return QString();   // 名字不在流程里：算不出键，让调用方保持原值
        // 20261031 ZJH 它自己出图：下游就读它的图
        if (nodeEmitsImage(registry, pNode->strType)) return abi::ResultTable::keyOf(strCur, kFieldImage);
        // 20260918 ZJH 这个节点不出图（形状匹配、找圆这一类）：**它读哪张，下游就读哪张**。
        // 优先照抄它自己的 imageFrom——那是已经绑好的事实，比再往上溯一遍更准（它可能被用户手工指到了
        // 别的分支）。为空才继续沿首前驱上溯
        const QString strInherit = pNode->params.value(kKeyImageFrom).toString();
        // 20260918 ZJH 继承来的键要**核一下它指的节点还在不在**。为什么会不在：FlowCanvasModel::addNode 给新节点
        // 填的是规格缺省值，而 22 个吃图算子的缺省都是「图像源.image」——用户把采集节点命名成「相机A」时，
        // 一个刚拖进来、还没连线的找圆，imageFrom 就指着一个流程里根本没有的「图像源」。照抄它等于把这个
        // 假键往下游传染；核过之后不认它，继续沿前驱上溯，最坏返回空串（调用方保持原值，算子照常报错）
        // 20261031 ZJH 它读的图键非空
        if (!strInherit.isEmpty()) {
            const QString strOwner = strInherit.section(QLatin1Char('.'), 0, 0);  // 20261031 ZJH 键里点号前那段是出图节点的名字
            if (flow.node(strOwner)) return strInherit;  // 20261031 ZJH 那个节点还在流程里：照抄它读的键
        }
        const QStringList lstPreds = flow.predecessors(strCur);                   // 20261031 ZJH 继续往上：取首前驱
        strCur = lstPreds.isEmpty() ? QString() : lstPreds.first();               // 20261031 ZJH 没有前驱就让循环结束
    }
    return QString();  // 20261031 ZJH 一路都没找到出图的节点：返回空串
}

// 20261031 ZJH 这类节点的输入图键是不是多键（一串键逗号分隔）
bool imageInputIsMultiKey(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::ParamSpec& spec : registry.paramSpecs(strType)) {  // 20261031 ZJH 逐个参数规格找输入图键
        if (spec.strKey == kKeyImageFrom) return spec.bMultiKey;       // 20261031 ZJH 找到就以规格声明的多键标志为准
    }
    return false;   // 没有这个键：谈不上多键
}

// 20261031 ZJH 连上一根线后把下游的输入图改读上游给的图，改了返回真
bool bindImageInput(vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strFrom, const QString& strTo) {
    vision::FlowNode* pTo = flow.node(strTo);  // 20261031 ZJH 下游节点本体，要改它的参数
    if (!pTo) return false;                    // 20261031 ZJH 下游不在流程里：不改
    if (!nodeTakesImageInput(registry, pTo->strType)) return false;   // 判定 / PLC 读写 / 发送结果：不吃图，不碰
    // 20260923 ZJH 多键（景深融合 / 光度立体）：不碰。理由写在头注——顺序有语义，连线顺序给不了
    if (imageInputIsMultiKey(registry, pTo->strType)) return false;
    const QString strKey = imageKeyForUpstream(flow, registry, strFrom);       // 20261031 ZJH 按上游链算出该读的键
    if (strKey.isEmpty()) return false;                                // 上游那条链一张图都出不来：保持原值，让算子照常报"没有输入图"
    if (pTo->params.value(kKeyImageFrom).toString() == strKey) return false;   // 本来就是它：不写、也不记撤销
    pTo->params.set(kKeyImageFrom, strKey);  // 20261031 ZJH 写进下游的输入图参数
    return true;  // 20261031 ZJH 已改写，调用方要把这次改动记进撤销
}

// 20261031 ZJH 删掉一根线后下游该改读哪张图，空串表示保持原值
QString rebindKeyAfterDisconnect(const vision::Flow& flowEff, const vision::ToolRegistry& registry, const QString& strFrom,
                                 const QString& strTo, const QStringList& lstLeft) {
    const vision::FlowNode* pDown = flowEff.node(strTo);           // 20261031 ZJH 这根线的下游节点
    // 20261031 ZJH 不在、不吃图或是多键：都不动
    if (!pDown || !nodeTakesImageInput(registry, pDown->strType) || imageInputIsMultiKey(registry, pDown->strType)) return QString();
    const QString strOld = effectiveImageFrom(registry, *pDown);   // 20260927 ZJH P4：没写按缺省（原先当空串，稀疏配方里删线从不改绑）
    // 20260926 ZJH 下游没在读这条线上游那条链的图（手工指到了别处，或本来就读别的前驱）：不动
    if (strOld.isEmpty() || strOld != imageKeyForUpstream(flowEff, registry, strFrom)) return QString();
    QString strFirst;  // 20261031 ZJH 剩下的线里第一条出得了图的键
    // 20261031 ZJH 逐条看下游剩下的前驱
    for (const QString& strPred : lstLeft) {
        const QString strKey = imageKeyForUpstream(flowEff, registry, strPred);  // 20261031 ZJH 这条前驱链给的图键
        if (strKey.isEmpty()) continue;             // 这条链一张图都出不了（PLC 读取之类）：跳过
        if (strKey == strOld) return QString();     // 20260926 ZJH D1-R2：剩下的线里还有谁供着这张图：不动
        if (strFirst.isEmpty()) strFirst = strKey;  // 记下第一条出得了图的
    }
    return strFirst == strOld ? QString() : strFirst;   // 一条都出不了图 → 空串 = 保持原值，让算子照常报错
}

// 20261031 ZJH 上移或下移换位之后，哪些节点的输入图要跟着改，返回节点与新键的对子
QVector<QPair<QString, QString>> rebindAfterReorder(const vision::Flow& flowEff, const vision::ToolRegistry& registry,
                                                    const QVector<vision::FlowEdge>& vecRemove, const QVector<vision::FlowEdge>& vecAdd) {
    QVector<QPair<QString, QString>> vecOut;   // <节点, 新图键>
    // 20260927 ZJH 换位之后的拓扑，与画布 reorderInChain 执行的完全一样：删加两边条数相同时逐对**原位**替换（ReplaceEdgeCommand），
    // 各节点前驱的先后不变；否则先删后追加（DisconnectCommand / ConnectCommand）。首前驱对不上，继承来的图键就算错
    vision::Flow flowAfter = flowEff;
    const auto fnIndexOf = [&flowAfter](const vision::FlowEdge& e) -> qsizetype {  // 20261031 ZJH 在换位后的副本里找一条边的下标，找不到返回负一
        for (qsizetype i = 0; i < flowAfter.edges.size(); ++i) {                   // 20261031 ZJH 按存放顺序找
            if (flowAfter.edges[i].strFrom == e.strFrom && flowAfter.edges[i].strTo == e.strTo) return i;   // 第一条（配方可能带重复边）
        }
        return -1;  // 20261031 ZJH 没有这条边
    };
    // 20261031 ZJH 删加条数相同：逐对原位替换，前驱先后不变
    if (vecRemove.size() == vecAdd.size()) {
        for (qsizetype i = 0; i < vecRemove.size(); ++i) {  // 20261031 ZJH 逐对替换
            const qsizetype n = fnIndexOf(vecRemove[i]);    // 20261031 ZJH 旧边在副本里的位置
            // 旧边不在 / 新边已在：不动，与 ReplaceEdgeCommand 作废同一判据（换位计划不会这样：FlowReorder 拒绝牵扯重复连线的换位）
            if (n < 0 || fnIndexOf(vecAdd[i]) >= 0) continue;
            flowAfter.edges[n] = vecAdd[i];   // 原位
        }
    } else {  // 20261031 ZJH 条数不同：先删后加
        for (const vision::FlowEdge& e : vecRemove) {  // 20261031 ZJH 逐条删旧边
            const qsizetype n = fnIndexOf(e);          // 20261031 ZJH 旧边的位置
            if (n >= 0) flowAfter.edges.remove(n);     // 20261031 ZJH 在就删掉
        }
        for (const vision::FlowEdge& e : vecAdd) flowAfter.edges.push_back(e);  // 20261031 ZJH 新边追加到末尾
    }
    // 20260927 ZJH P4 复查（wf_f98c4cab-110）：原先只判加边的终点、且按「第一条旧入边」认跟的是谁，漏两类：
    //   · 更下游经不出图节点继承来的显式键（图像源→预处理1→预处理2→定位→卡尺，卡尺连线时抄的是定位读的 预处理2.image）
    //     换位后定位改了、卡尺没改，两者读成两张图；
    //   · 被越过的节点有多个前驱、读的是后连的那条，首前驱判据把它当成手工指定。
    // 改成：按换位后的拓扑序走**每个**节点；「跟着线走」= 它读的正是**某个**前驱那条链给的图（换位前算）；
    // 跟的那条线还在就接着跟它（那条链上游可能变了），换掉了就跟占了那个位置的新前驱。上游先算、改绑写进副本，下游继承的才是改后的值
    // 换位之前这个节点跟的是哪个前驱；空 = 没在跟线走（手工指定 / 不吃图 / 多键 / 没有前驱）
    const auto fnFollowed = [&flowEff, &registry](const QString& strNode) -> QString {
        const vision::FlowNode* pNode = flowEff.node(strNode);  // 20261031 ZJH 换位前的节点本体
        // 20261031 ZJH 不在、不吃图或是多键：不算跟线走
        if (!pNode || !nodeTakesImageInput(registry, pNode->strType) || imageInputIsMultiKey(registry, pNode->strType)) return QString();
        const QString strCur = effectiveImageFrom(registry, *pNode);  // 20261031 ZJH 它现在读的键
        if (strCur.isEmpty()) return QString();                       // 20261031 ZJH 没读任何图：不算跟线走
        // 20261031 ZJH 逐个前驱看它读的是不是这条链给的图
        for (const QString& strPred : flowEff.predecessors(strNode)) {
            if (imageKeyForUpstream(flowEff, registry, strPred) == strCur) return strPred;   // 读的正是这条链给的图
        }
        return QString();  // 20261031 ZJH 读的图不来自任何前驱：手工指定的
    };
    QString strErr;        // 20261031 ZJH 拓扑排序失败原因，这里不展示
    const QStringList lstOrder = vision::Flow::topoOrder(flowAfter, &strErr);   // 成环（不该发生）时为空：谁都不改
    // 20261031 ZJH 按换位后的拓扑序逐个节点算，上游先改、下游继承的才是新值
    for (const QString& strNode : lstOrder) {
        const QString strFollowed = fnFollowed(strNode);                        // 20261031 ZJH 换位前它跟的前驱
        if (strFollowed.isEmpty()) continue;  // 20261031 ZJH 不是跟线走的节点不动
        const QStringList lstPredsAfter = flowAfter.predecessors(strNode);      // 20261031 ZJH 换位后它的前驱
        QString strNewPred;   // 换位之后该跟的前驱
        // 20261031 ZJH 跟的那条线还在
        if (lstPredsAfter.contains(strFollowed)) {
            strNewPred = strFollowed;   // 跟的那条线还在：接着跟它
        } else {                        // 20261031 ZJH 跟的那条线被换掉了
            // 20260927 ZJH P4-R2：跟的那条线被换掉了——跟**替它的那条新线**，不在全部前驱里挑（汇合节点另有旁支前驱时，
            // 按「全部前驱」挑会接到不相干的旁支上）。新线 = 换位后有、换位前没有的前驱
            const QStringList lstPredsBefore = flowEff.predecessors(strNode);
            QStringList lstNew;  // 20261031 ZJH 换位后新出现的前驱
            // 20261031 ZJH 挑出换位前没有的前驱
            for (const QString& s : lstPredsAfter) {
                if (!lstPredsBefore.contains(s)) lstNew << s;  // 20261031 ZJH 换位前没有的才算新线
            }
            // 20261031 ZJH 只有一条新线：就跟它
            if (lstNew.size() == 1) {
                strNewPred = lstNew.first();   // 被越过者（换成移上来的节点）、被越过者的后继（换成被越过者）
            } else if (lstNew.size() > 1) {    // 20261031 ZJH 不止一条新线
                // 只有移上来的节点会一次接手多条（被越过者的全部前驱）：被越过者当时跟哪条它就跟哪条（它占了被越过者的位置）；
                // 被越过者没在跟线（手工 / 不吃图）就跟第一条，与当场连那根线同一结果
                const QString strHeir = fnFollowed(strFollowed);
                strNewPred = lstNew.contains(strHeir) ? strHeir : lstNew.first();  // 20261031 ZJH 被越过者跟的那条在新线里就跟它，否则跟第一条
            }
        }
        if (strNewPred.isEmpty()) continue;   // 换完没有前驱了（成了链首）：保持原值，让算子照常报错
        const QString strCur = effectiveImageFrom(registry, *flowEff.node(strNode));  // 20261031 ZJH 它现在读的键
        const QString strNew = imageKeyForUpstream(flowAfter, registry, strNewPred);  // 20261031 ZJH 按新前驱算出的键
        if (strNew.isEmpty() || strNew == strCur) continue;   // 新链出不了图（保持原值）/ 本来就对（不相干的节点都走这里）
        flowAfter.node(strNode)->params.set(kKeyImageFrom, strNew);   // 更下游不出图时继承的是改后的值
        vecOut.push_back({strNode, strNew});                  // 20261031 ZJH 记下这个节点要改成的新键
    }
    return vecOut;   // 空 = 谁都不用改
}

}   // namespace quartz::ui
