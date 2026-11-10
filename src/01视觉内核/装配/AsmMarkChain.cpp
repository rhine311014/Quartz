// 20261109 ZJH 对位 Mark 工具链的纯逻辑（见头文件）
#include "AsmMarkChain.h"

#include "RecipeDoc.h"   // vision::kSolutionParamsKey：方案级参数（合成配方时盖上）

#include <QCoreApplication>
#include <QJsonObject>
#include <QSet>

#include <algorithm>   // std::remove_if

namespace quartz::assembly {

namespace {

// 20261109 ZJH 失败：写原因、交回假
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;
    return false;
}

// 20261109 ZJH 一条边在不在
bool hasEdge(const vision::Flow& f, const QString& strFrom, const QString& strTo) {
    for (const vision::FlowEdge& e : f.edges) {
        if (e.strFrom == strFrom && e.strTo == strTo) return true;
    }
    return false;
}

// 20261109 ZJH strName 的后继（按边的顺序）
QStringList successorsOf(const vision::Flow& f, const QString& strName) {
    QStringList lst;   // 20261109 ZJH 交回
    for (const vision::FlowEdge& e : f.edges) {
        if (e.strFrom == strName && !lst.contains(e.strTo)) lst << e.strTo;
    }
    return lst;
}

// 20261109 ZJH 删掉碰到 strName 的全部边
void dropEdgesOf(vision::Flow* pFlow, const QString& strName) {
    pFlow->edges.erase(std::remove_if(pFlow->edges.begin(), pFlow->edges.end(),
                                      [&strName](const vision::FlowEdge& e) { return e.strFrom == strName || e.strTo == strName; }),
                       pFlow->edges.end());
}

// 20261109 ZJH 「节点.字段」拆开（按最后一个点）；不是这个形状交回假
bool splitRef(const QString& strRef, QString* pNode, QString* pField) {
    const qsizetype nDot = strRef.lastIndexOf(QLatin1Char('.'));
    if (nDot <= 0 || nDot + 1 >= strRef.size()) return false;
    if (pNode) *pNode = strRef.left(nDot);
    if (pField) *pField = strRef.mid(nDot + 1);
    return true;
}

// 20261109 ZJH 取数的五个引用键
const QStringList& pickKeys() {
    static const QStringList s_lst{QStringLiteral("pointFrom"), QStringLiteral("xFrom"), QStringLiteral("yFrom"), QStringLiteral("angleFrom"),
                                   QStringLiteral("lineFrom")};
    return s_lst;
}

// 20261109 ZJH Mark 自己的角度引用（不出角度 = 空）
QString markAngleRef(const QString& strMark, const QString& strMarkType) {
    const QString strField = asmChainOutputs(strMarkType).strAngle;   // 20261109 ZJH Mark 这种类型的角度字段
    return strField.isEmpty() ? QString() : strMark + QLatin1Char('.') + strField;
}

}   // namespace

// 20261109 ZJH 见头文件
QString asmMarkReadNode(const vision::Flow& flow, const QString& strMarkNode) {
    const vision::FlowNode* pPick = flow.node(kMarkPickNode);                     // 20261109 ZJH 固定名的取数节点
    if (pPick && pPick->strType == kMarkPickType) return kMarkPickNode;           // 20261109 ZJH 有：读它
    return strMarkNode;                                                           // 20261109 ZJH 没有（或同名却不是取数类型）：照旧读定位节点
}

// 20261109 ZJH 见头文件
QStringList asmMarkUpstream(const vision::Flow& flow, const QString& strNode) {
    if (!flow.node(strNode)) return {};                       // 20261109 ZJH 节点不在
    const QSet<QString> setUp = flow.ancestorsOf(strNode);    // 20261109 ZJH 全部上游
    QString strErr;                                           // 20261109 ZJH 排不出的原因（不用）
    QStringList lstOut;                                       // 20261109 ZJH 交回（按整条流程的拓扑序；成环 = 空）
    for (const QString& strName : vision::Flow::topoOrder(flow, &strErr)) {
        if (setUp.contains(strName)) lstOut << strName;
    }
    return lstOut;
}

// 20261109 ZJH 见头文件
const QVector<AsmChainKind>& asmMarkChainKinds() {
    static const QVector<AsmChainKind> s_vec = [] {
        QVector<AsmChainKind> v;   // 20261109 ZJH 按菜单顺序
        const auto add = [&v](const char* szKey, const char* szType, const QString& strBase, const abi::ParamSet& ps) {
            v.push_back(AsmChainKind{QLatin1String(szKey), QLatin1String(szType), strBase, ps});
        };
        abi::ParamSet psGeo;   // 20261109 ZJH 几何运算：缺省两条线求交点（元素在 ③ 页选）
        psGeo.set(QStringLiteral("measure"), QStringLiteral("intersect"));
        psGeo.set(QStringLiteral("kindA"), QStringLiteral("line"));
        psGeo.set(QStringLiteral("kindB"), QStringLiteral("line"));
        abi::ParamSet psFine;  // 20261109 ZJH 二次匹配：只在搜索框里找（框跟粗定位的基准走）
        psFine.set(QStringLiteral("searchMode"), QStringLiteral("roi"));
        add("findLine", "FitLine", QStringLiteral("找线"), {});                 // i18n: skip（节点名前缀是数据）
        add("intersect", "GeoCalc", QStringLiteral("交点"), psGeo);             // i18n: skip
        add("circle", "FindCircle", QStringLiteral("找圆"), {});                // i18n: skip
        add("rect", "FindRect", QStringLiteral("找矩形"), {});                  // i18n: skip
        add("corner", "FindCorner", QStringLiteral("找顶点"), {});              // i18n: skip
        add("blob", "Blob", QStringLiteral("斑点"), {});                        // i18n: skip
        add("fineShape", "ShapeMatch", QStringLiteral("精定位"), psFine);       // i18n: skip
        add("fineNcc", "NccMatch", QStringLiteral("精定位"), psFine);           // i18n: skip
        add("fineDeform", "DeformableMatch", QStringLiteral("精定位"), psFine); // i18n: skip
        add("caliper", "Caliper", QStringLiteral("卡尺"), {});                  // i18n: skip
        return v;
    }();
    return s_vec;
}

// 20261109 ZJH 见头文件
bool asmMarkChainKind(const QString& strKey, AsmChainKind* pOut) {
    for (const AsmChainKind& k : asmMarkChainKinds()) {
        if (k.strKey != strKey) continue;
        if (pOut) *pOut = k;
        return true;
    }
    return false;
}

// 20261109 ZJH 见头文件（字段与各插件 outputFields() 逐字对上；角度口径由 MarkPick 按字段统一）
AsmChainOutputs asmChainOutputs(const QString& strType) {
    AsmChainOutputs o;   // 20261109 ZJH 交回
    const QStringList lstColRow{QStringLiteral("col"), QStringLiteral("row")};   // 20261109 ZJH 大多数工具的点
    if (strType == QLatin1String("ShapeMatch") || strType == QLatin1String("NccMatch") || strType == QLatin1String("DeformableMatch")
        || strType == QLatin1String("FindRect")) {
        o.bPoint = true;                       // 20261109 ZJH 匹配中心 / 矩形中心
        o.strAngle = QStringLiteral("angle");  // 20261109 ZJH 匹配角度 / 矩形角度
        o.lstCoords = lstColRow;
    } else if (strType == QLatin1String("FindCorner")) {
        o.bPoint = true;                       // 20261109 ZJH 顶点
        o.strAngle = QStringLiteral("dir");    // 20261109 ZJH 顶点朝向（angle 是两边夹角，不是方向）
        o.lstCoords = lstColRow;
    } else if (strType == QLatin1String("FindCircle") || strType == QLatin1String("Blob") || strType == QLatin1String("GeoCalc")) {
        o.bPoint = true;                       // 20261109 ZJH 圆心 / 最大斑中心 / 交点或中点
        o.lstCoords = lstColRow;
    } else if (strType == QLatin1String("FitLine")) {
        o.bPoint = true;                       // 20261109 ZJH 线段中点
        o.strAngle = QStringLiteral("phi");    // 20261109 ZJH 直线方向（起点 → 终点）
        o.lstCoords = {QStringLiteral("col1"), QStringLiteral("row1"), QStringLiteral("col2"), QStringLiteral("row2")};
    } else if (strType == QLatin1String("Caliper")) {
        o.bPoint = true;                       // 20261109 ZJH 边对中点（只量单边 = 边 1）
        o.lstCoords = {QStringLiteral("edge1Col"), QStringLiteral("edge1Row"), QStringLiteral("edge2Col"), QStringLiteral("edge2Row")};
    }
    return o;
}

// 20261109 ZJH 见头文件
bool asmChainGeoElementOk(const QString& strType) {
    return strType == QLatin1String("FitLine") || asmChainOutputs(strType).lstCoords.contains(QStringLiteral("col"));   // 20261109 ZJH 线或出 col / row 的点
}

// 20261109 ZJH 见头文件
QStringList asmMarkChainTools(const vision::Flow& flow, const QString& strMark) {
    if (!flow.node(strMark)) return {};                                   // 20261109 ZJH Mark 不在
    const QString strRead = asmMarkReadNode(flow, strMark);               // 20261109 ZJH 有没有取数
    if (strRead == strMark) return {strMark};                             // 20261109 ZJH 没有链：只有 Mark
    QStringList lst;                                                      // 20261109 ZJH 交回
    for (const QString& strName : asmMarkUpstream(flow, strRead)) {       // 20261109 ZJH 取数的上游，按执行顺序
        const vision::FlowNode* p = flow.node(strName);
        if (!p || p->strType == QLatin1String("ImageSource")) continue;   // 20261109 ZJH 图像源不算链上的工具
        if (strName != strMark && !flow.ancestorsOf(strName).contains(strMark)) continue;   // 20261109 ZJH 不在 Mark 下游的（不是链上的）
        lst << strName;
    }
    if (lst.isEmpty() || lst.first() != strMark) {   // 20261109 ZJH Mark 打头（拓扑序同层按名字排，防御）
        lst.removeAll(strMark);
        lst.prepend(strMark);
    }
    return lst;
}

// 20261109 ZJH 见头文件
abi::ParamSet asmMarkPickDefaults(const QString& strMarkType, const QString& strMark) {
    abi::ParamSet ps;   // 20261109 ZJH 交回（五个键都写：没用的写空）
    for (const QString& strKey : pickKeys()) ps.set(strKey, QString());
    ps.set(QStringLiteral("pointFrom"), strMark);                               // 20261109 ZJH 点取 Mark
    ps.set(QStringLiteral("angleFrom"), markAngleRef(strMark, strMarkType));    // 20261109 ZJH 角度取 Mark 自己的（不出 = 空）
    return ps;
}

// 20261109 ZJH 见头文件
bool asmMarkChainAdd(vision::Flow* pFlow, const QString& strMark, const QString& strMarkType, const AsmChainKind& kind, QString* pNew, QString* pErr) {
    if (!pFlow) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "没有流程"));
    const vision::FlowNode* pMark = pFlow->node(strMark);   // 20261109 ZJH 链头
    if (!pMark) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "位置工位里没有定位节点「%1」").arg(strMark));
    if (pFlow->node(kMarkPickNode) && pFlow->node(kMarkPickNode)->strType != kMarkPickType) {   // 20261109 ZJH 固定名被别的节点占着
        return fail(pErr, QCoreApplication::translate("AsmMarkChain", "流程里已有叫「%1」的别的节点：改名或删掉它再加").arg(kMarkPickNode));
    }
    const QStringList lstTools = asmMarkChainTools(*pFlow, strMark);   // 20261109 ZJH 此刻的链
    const QString strTail = lstTools.last();                           // 20261109 ZJH 链尾（新工具接在它后面）
    int n = 1;                                                         // 20261109 ZJH 名字序号：没用过的最小那个
    while (pFlow->node(kind.strBase + QString::number(n))) ++n;
    const QString strName = kind.strBase + QString::number(n);         // 20261109 ZJH 新节点名
    const vision::FlowNode* pTail = pFlow->node(strTail);              // 20261109 ZJH 链尾节点（摆画布位置）
    vision::FlowNode node;                                             // 20261109 ZJH 新工具
    node.strName = strName;
    node.strType = kind.strType;
    node.params = kind.psInit;
    if (!kind.psInit.keys().isEmpty()) node.extra.insert(QLatin1String(vision::kSolutionParamsKey), QJsonObject::fromVariantMap(kind.psInit.toMap()));   // 20261109 ZJH 评审重要 1：随方案
    node.dPosX = pTail->dPosX;                                         // 20261109 ZJH 画布上排在链尾下面
    node.dPosY = pTail->dPosY + 120.0;
    vision::Flow f = *pFlow;                                           // 20261109 ZJH 工作副本
    f.nodes << node;
    if (vision::FlowNode* pPick = f.node(kMarkPickNode)) {             // 20261109 ZJH 已有取数：改接在新工具后面
        f.edges.erase(std::remove_if(f.edges.begin(), f.edges.end(),
                                     [&strTail](const vision::FlowEdge& e) { return e.strFrom == strTail && e.strTo == kMarkPickNode; }),
                      f.edges.end());
        pPick->dPosY = node.dPosY + 120.0;                             // 20261109 ZJH 往下挪
    } else {                                                           // 20261109 ZJH 第一次加：一并建取数（缺省读 Mark，结果不变）
        vision::FlowNode pick;
        pick.strName = kMarkPickNode;
        pick.strType = kMarkPickType;
        pick.params = asmMarkPickDefaults(strMarkType, strMark);
        pick.dPosX = node.dPosX;
        pick.dPosY = node.dPosY + 120.0;
        f.nodes << pick;
    }
    f.edges << vision::FlowEdge{strTail, strName} << vision::FlowEdge{strName, kMarkPickNode};   // 20261109 ZJH 链尾 → 新工具 → 取数
    *pFlow = f;                                                        // 20261109 ZJH 落回
    if (pNew) *pNew = strName;
    return true;
}

// 20261109 ZJH 见头文件
bool asmMarkChainRemove(vision::Flow* pFlow, const QString& strMark, const QString& strMarkType, const QString& strNode, QString* pErr) {
    if (!pFlow) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "没有流程"));
    if (strNode == strMark) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」是链头（粗定位），不能删：换定位方式用卡片上的下拉").arg(strMark));
    if (strNode == kMarkPickNode) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」随工具链：把链上的工具删光它就跟着删了").arg(kMarkPickNode));
    if (!asmMarkChainTools(*pFlow, strMark).contains(strNode)) {
        return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」不在这个位置的 Mark 工具链上").arg(strNode));
    }
    vision::Flow f = *pFlow;                                          // 20261109 ZJH 工作副本
    const QStringList lstPred = f.predecessors(strNode);              // 20261109 ZJH 前面的
    const QStringList lstSucc = successorsOf(f, strNode);             // 20261109 ZJH 后面的
    dropEdgesOf(&f, strNode);                                         // 20261109 ZJH 摘它的边
    for (const QString& strP : lstPred) {                             // 20261109 ZJH 前后接上
        for (const QString& strS : lstSucc) {
            if (!hasEdge(f, strP, strS)) f.edges << vision::FlowEdge{strP, strS};
        }
    }
    f.nodes.erase(std::remove_if(f.nodes.begin(), f.nodes.end(), [&strNode](const vision::FlowNode& n) { return n.strName == strNode; }), f.nodes.end());
    // 20261109 ZJH 引用它的改掉：几何运算的元素清空；取数的点退回 Mark、角度退回 Mark 的
    const QString strPrefix = strNode + QLatin1Char('.');            // 20261109 ZJH 「它.字段」
    for (vision::FlowNode& n : f.nodes) {
        if (n.strType == QLatin1String("GeoCalc")) {
            for (const char* szKey : {"nodeA", "nodeB"}) {
                if (n.params.value(QLatin1String(szKey)).toString() == strNode) n.params.set(QLatin1String(szKey), QString());
            }
        } else if (n.strName == kMarkPickNode && n.strType == kMarkPickType) {
            if (n.params.value(QStringLiteral("pointFrom")).toString() == strNode) n.params.set(QStringLiteral("pointFrom"), strMark);
            const bool bCoord = n.params.value(QStringLiteral("xFrom")).toString().startsWith(strPrefix)
                                || n.params.value(QStringLiteral("yFrom")).toString().startsWith(strPrefix);
            if (bCoord) {   // 20261109 ZJH 按坐标的一半没了：整组退回按点取 Mark
                n.params.set(QStringLiteral("xFrom"), QString());
                n.params.set(QStringLiteral("yFrom"), QString());
                if (n.params.value(QStringLiteral("pointFrom")).toString().isEmpty()) n.params.set(QStringLiteral("pointFrom"), strMark);
            }
            const QStringList lstLine = n.params.value(QStringLiteral("lineFrom")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts);
            // 20261109 ZJH 评审次要 7：两点连线与角度字段分开退——连线用到它才清连线；角度字段引用它才退回 Mark 的（连线没清时角度字段本就不用）
            if (lstLine.contains(strNode)) {
                n.params.set(QStringLiteral("lineFrom"), QString());
                if (n.params.value(QStringLiteral("angleFrom")).toString().isEmpty()) n.params.set(QStringLiteral("angleFrom"), markAngleRef(strMark, strMarkType));
            }
            if (n.params.value(QStringLiteral("angleFrom")).toString().startsWith(strPrefix)) n.params.set(QStringLiteral("angleFrom"), markAngleRef(strMark, strMarkType));
        }
    }
    // 20261109 ZJH 评审次要 7 级联：元素被清空的几何运算算断了——取数里指着它的照样退回（不然每拍 NG、看不出为什么）
    QSet<QString> setBroken;   // 20261109 ZJH 断了的几何运算
    for (const vision::FlowNode& n : f.nodes) {
        if (n.strType == QLatin1String("GeoCalc") && (n.params.value(QStringLiteral("nodeA")).toString().isEmpty() || n.params.value(QStringLiteral("nodeB")).toString().isEmpty())) {
            setBroken.insert(n.strName);
        }
    }
    if (vision::FlowNode* pPick = f.node(kMarkPickNode); pPick && !setBroken.isEmpty()) {
        const auto refsBroken = [&setBroken](const QString& strRef) {   // 20261109 ZJH 「节点.字段」或裸名指着断了的
            const qsizetype nDot = strRef.lastIndexOf(QLatin1Char('.'));
            return setBroken.contains(nDot > 0 ? strRef.left(nDot) : strRef);
        };
        if (refsBroken(pPick->params.value(QStringLiteral("pointFrom")).toString())) pPick->params.set(QStringLiteral("pointFrom"), strMark);
        if (refsBroken(pPick->params.value(QStringLiteral("xFrom")).toString()) || refsBroken(pPick->params.value(QStringLiteral("yFrom")).toString())) {
            pPick->params.set(QStringLiteral("xFrom"), QString());
            pPick->params.set(QStringLiteral("yFrom"), QString());
            pPick->params.set(QStringLiteral("pointFrom"), strMark);
        }
        const QStringList lstLine = pPick->params.value(QStringLiteral("lineFrom")).toString().split(QLatin1Char(';'), Qt::SkipEmptyParts);
        if (std::any_of(lstLine.cbegin(), lstLine.cend(), [&](const QString& s) { return setBroken.contains(s); })) {
            pPick->params.set(QStringLiteral("lineFrom"), QString());
            if (pPick->params.value(QStringLiteral("angleFrom")).toString().isEmpty()) pPick->params.set(QStringLiteral("angleFrom"), markAngleRef(strMark, strMarkType));
        }
    }
    if (asmMarkChainTools(f, strMark) == QStringList{strMark}) {      // 20261109 ZJH 删光了：取数跟着删（回到老样子）
        dropEdgesOf(&f, kMarkPickNode);
        f.nodes.erase(std::remove_if(f.nodes.begin(), f.nodes.end(), [](const vision::FlowNode& n) { return n.strName == kMarkPickNode; }), f.nodes.end());
    }
    *pFlow = f;                                                       // 20261109 ZJH 落回
    return true;
}

// 20261109 ZJH 见头文件
bool asmMarkChainSetPick(vision::Flow* pFlow, const QString& strMark, const abi::ParamSet& psRefs, QString* pErr) {
    if (!pFlow) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "没有流程"));
    vision::FlowNode* pPick = pFlow->node(kMarkPickNode);   // 20261109 ZJH 取数节点
    if (!pPick || pPick->strType != kMarkPickType) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "这个位置还没有 Mark 工具链：先加一个工具"));
    const QStringList lstTools = asmMarkChainTools(*pFlow, strMark);   // 20261109 ZJH 能引用的
    const auto typeOf = [pFlow](const QString& strName) { const vision::FlowNode* p = pFlow->node(strName); return p ? p->strType : QString(); };
    const auto val = [&psRefs](const char* szKey) { return psRefs.value(QLatin1String(szKey)).toString().trimmed(); };
    // 20261109 ZJH 「节点.字段」：节点在链上、字段是那种工具能选的（bAngle = 角度字段，否则按坐标字段）
    const auto checkRef = [&](const QString& strRef, bool bAngle) -> bool {
        QString strNode, strField;
        if (!splitRef(strRef, &strNode, &strField) || !lstTools.contains(strNode)) {
            return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」不是这条工具链上的工具输出").arg(strRef));
        }
        const AsmChainOutputs o = asmChainOutputs(typeOf(strNode));
        const bool bOk = bAngle ? (!o.strAngle.isEmpty() && strField == o.strAngle) : o.lstCoords.contains(strField);
        if (!bOk) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」出不了这个%2").arg(strNode, bAngle ? QCoreApplication::translate("AsmMarkChain", "角度") : QCoreApplication::translate("AsmMarkChain", "坐标")));
        return true;
    };
    const QString strPoint = val("pointFrom"), strX = val("xFrom"), strY = val("yFrom"), strAngle = val("angleFrom"), strLine = val("lineFrom");
    if (strX.isEmpty() != strY.isEmpty()) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "按坐标取点要 X、Y 都选上"));
    if (strX.isEmpty() && strPoint.isEmpty()) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "还没选 Mark 的点取自哪个工具"));
    if (!strPoint.isEmpty() && (!lstTools.contains(strPoint) || !asmChainOutputs(typeOf(strPoint)).bPoint)) {
        return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」不是这条工具链上出点的工具").arg(strPoint));
    }
    if (!strX.isEmpty() && (!checkRef(strX, false) || !checkRef(strY, false))) return false;
    if (!strAngle.isEmpty() && !checkRef(strAngle, true)) return false;
    if (!strLine.isEmpty()) {   // 20261109 ZJH 两点连线：两个出点的不同工具
        const QStringList lst = strLine.split(QLatin1Char(';'), Qt::SkipEmptyParts);
        if (lst.size() != 2 || lst.at(0) == lst.at(1)) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "两点连线要选两个不同的工具"));
        for (const QString& s : lst) {
            if (!lstTools.contains(s) || !asmChainOutputs(typeOf(s)).bPoint) {
                return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」不是这条工具链上出点的工具").arg(s));
            }
        }
    }
    for (const QString& strKey : pickKeys()) pPick->params.set(strKey, psRefs.value(strKey).toString().trimmed());   // 20261109 ZJH 整份换（没给的清空）
    return true;
}

// 20261109 ZJH 见头文件
bool asmMarkChainSetGeo(vision::Flow* pFlow, const QString& strMark, const QString& strNode, const QString& strA, const QString& strB,
                        const QString& strMeasure, QString* pErr) {
    if (!pFlow) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "没有流程"));
    const QStringList lstTools = asmMarkChainTools(*pFlow, strMark);   // 20261109 ZJH 链（按执行顺序）
    const qsizetype nAt = lstTools.indexOf(strNode);                   // 20261109 ZJH 它在链上第几
    vision::FlowNode* pGeo = pFlow->node(strNode);
    if (nAt < 0 || !pGeo || pGeo->strType != QLatin1String("GeoCalc")) {
        return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」不是这条工具链上的几何运算").arg(strNode));
    }
    if (strMeasure != QLatin1String("intersect") && strMeasure != QLatin1String("midpoint")) {
        return fail(pErr, QCoreApplication::translate("AsmMarkChain", "工具链上的几何运算只做两线交点或两点中点"));
    }
    // 20261109 ZJH 元素必须排在它前面（先跑出来），且出点
    for (const QString& s : {strA, strB}) {
        const qsizetype k = lstTools.indexOf(s);
        if (s.isEmpty() || k < 0 || k >= nAt) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」的元素要选链上排在它前面的工具").arg(strNode));
    }
    if (strA == strB) return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」的两个元素要选不同的工具").arg(strNode));
    for (const QString& s : {strA, strB}) {   // 20261109 ZJH 评审重要 3：几何运算读点是 row / col、读线是两端——卡尺这类不出 row / col 的不收
        if (!asmChainGeoElementOk(pFlow->node(s)->strType)) {
            return fail(pErr, QCoreApplication::translate("AsmMarkChain", "「%1」不能当几何运算的元素（要找线或出点的工具：匹配、找圆、找矩形、找顶点、斑点、交点）").arg(s));
        }
    }
    const auto kindOf = [pFlow](const QString& s) { return pFlow->node(s)->strType == QLatin1String("FitLine") ? QStringLiteral("line") : QStringLiteral("point"); };
    if (strMeasure == QLatin1String("intersect") && (kindOf(strA) != QLatin1String("line") || kindOf(strB) != QLatin1String("line"))) {
        return fail(pErr, QCoreApplication::translate("AsmMarkChain", "求交点要两条线（找线）"));
    }
    pGeo->params.set(QStringLiteral("nodeA"), strA);           // 20261109 ZJH 元素 A
    pGeo->params.set(QStringLiteral("kindA"), kindOf(strA));
    pGeo->params.set(QStringLiteral("nodeB"), strB);           // 20261109 ZJH 元素 B
    pGeo->params.set(QStringLiteral("kindB"), kindOf(strB));
    pGeo->params.set(QStringLiteral("measure"), strMeasure);   // 20261109 ZJH 算什么
    // 20261109 ZJH 评审重要 1：算法与元素类型是结构（方案级），记进 extra，合成配方时盖上（元素名本就是连线键）
    pGeo->extra.insert(QLatin1String(vision::kSolutionParamsKey),
                       QJsonObject{{QStringLiteral("measure"), strMeasure}, {QStringLiteral("kindA"), kindOf(strA)}, {QStringLiteral("kindB"), kindOf(strB)}});
    return true;
}

// 20261109 ZJH 见头文件
bool asmMarkPickReconcile(vision::Flow* pFlow, const QString& strMark, const QString& strMarkType) {
    vision::FlowNode* pPick = pFlow ? pFlow->node(kMarkPickNode) : nullptr;   // 20261109 ZJH 取数节点
    if (!pPick || pPick->strType != kMarkPickType) return false;               // 20261109 ZJH 没有链
    const QString strAngle = pPick->params.value(QStringLiteral("angleFrom")).toString();
    QString strNode, strField;
    if (!splitRef(strAngle, &strNode, &strField) || strNode != strMark) return false;   // 20261109 ZJH 角度不是取 Mark 的
    const QString strWant = markAngleRef(strMark, strMarkType);                         // 20261109 ZJH 新类型的角度（不出 = 空）
    if (strWant == strAngle) return false;                                              // 20261109 ZJH 对得上
    pPick->params.set(QStringLiteral("angleFrom"), strWant);
    return true;
}

// 20261109 ZJH 见头文件
QString asmMarkChainSummary(const vision::Flow& flow, const QString& strMark) {
    const QStringList lstTools = asmMarkChainTools(flow, strMark);   // 20261109 ZJH 链
    const vision::FlowNode* pPick = flow.node(kMarkPickNode);
    if (lstTools.size() <= 1 || !pPick || pPick->strType != kMarkPickType) return QString();   // 20261109 ZJH 没有链
    const auto val = [pPick](const char* szKey) { return pPick->params.value(QLatin1String(szKey)).toString(); };
    QString strNode;   // 20261109 ZJH 拆出的节点名
    QString strPoint;  // 20261109 ZJH 点从哪来
    if (!val("xFrom").isEmpty()) {
        QString strNx, strNy;
        splitRef(val("xFrom"), &strNx, nullptr);
        splitRef(val("yFrom"), &strNy, nullptr);
        strPoint = QCoreApplication::translate("AsmMarkChain", "X 取 %1、Y 取 %2").arg(strNx, strNy);
    } else {
        strPoint = val("pointFrom");
    }
    QString strAngle;  // 20261109 ZJH 角度从哪来
    if (!val("lineFrom").isEmpty()) {
        strAngle = QCoreApplication::translate("AsmMarkChain", "%1 连线").arg(val("lineFrom").split(QLatin1Char(';')).join(QStringLiteral("→")));
    } else if (splitRef(val("angleFrom"), &strNode, nullptr)) {
        strAngle = strNode;
    } else {
        strAngle = QCoreApplication::translate("AsmMarkChain", "不要");
    }
    return QCoreApplication::translate("AsmMarkChain", "+ %1 → 点取 %2，角度取 %3").arg(lstTools.mid(1).join(QCoreApplication::translate("AsmMarkChain", "、")), strPoint, strAngle);
}

}   // namespace quartz::assembly
