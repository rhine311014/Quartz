// 20261011 ZJH Q2b-T1 工具流程的几何（见头文件）
#include "ToolFlowGeometry.h"
#include "FlowGroups.h"   // 20261011 ZJH Q2d-T10：群组（收起）
#include "CheckItem.h"      // abi::kFieldBase：「会发基准」= 输出声明里有 base（与引擎同一口径）
#include "NodeRefs.h"       // referencedTargets / followsBase：连线分类
#include "ToolRegistry.h"   // paramSpecs：缺省值口径

#include <QSet>
#include <algorithm>
#include <cmath>

namespace quartz::ui {

namespace {

constexpr double kEps = 1e-9;   // 20261011 ZJH 浮点比较的容差

// 20261011 ZJH 条件节点的类型名（插件 Condition；01 层不依赖插件，写字面量，同 NodeRefs 的做法）
const QString& conditionType() {
    static const QString s = QStringLiteral("Condition");   // i18n: skip（类型名是数据）
    return s;
}

// 20261011 ZJH 带间距约束的保序回归（Pool Adjacent Violators）：求 x_i ≥ x_{i-1} + 1、使 Σ(x_i − want_i)² 最小。
// 换元 z_i = want_i − i、x_i = y_i + i，约束变成 y 不减——经典 PAV：从左往右并块，块的值取块内 z 的平均，前块大于后块就合并
QVector<double> spreadKeepOrder(const QVector<double>& vecWant) {
    struct Block { double dSum = 0.0; int nCount = 0; };   // 20261011 ZJH 一块：z 的和、个数
    QVector<Block> vecBlocks;                              // 20261011 ZJH 栈
    for (int i = 0; i < vecWant.size(); ++i) {
        vecBlocks.push_back({vecWant.at(i) - i, 1});       // 20261011 ZJH 新块
        // 20261011 ZJH 前块的平均大于本块的平均（违反不减）：合并，直到不违反
        while (vecBlocks.size() >= 2) {
            const Block& b1 = vecBlocks.at(vecBlocks.size() - 2);
            const Block& b2 = vecBlocks.last();
            if (b1.dSum / b1.nCount <= b2.dSum / b2.nCount + kEps) break;
            const Block merged{b1.dSum + b2.dSum, b1.nCount + b2.nCount};
            vecBlocks.removeLast();
            vecBlocks.last() = merged;
        }
    }
    QVector<double> vecX;   // 20261011 ZJH 结果
    vecX.reserve(vecWant.size());
    for (const Block& b : vecBlocks) {
        const double dY = b.dSum / b.nCount;   // 20261011 ZJH 块的值
        for (int k = 0; k < b.nCount; ++k) vecX.push_back(dY + vecX.size());   // 20261011 ZJH x_i = y + i
    }
    return vecX;   // 20261011 ZJH 返回
}

// 20261011 ZJH 去掉重复点与同一直线上的中间点（画起来干净；每段仍是横或竖）
QPolygonF simplify(const QPolygonF& poly) {
    QPolygonF out;   // 20261011 ZJH 结果
    for (const QPointF& p : poly) {
        if (!out.isEmpty() && std::abs(out.last().x() - p.x()) < kEps && std::abs(out.last().y() - p.y()) < kEps) continue;   // 20261011 ZJH 重复点
        // 20261011 ZJH 与前两点同在一条竖线 / 横线上：中间那个不要
        if (out.size() >= 2) {
            const QPointF& a = out.at(out.size() - 2);
            const QPointF& b = out.last();
            const bool bVert = std::abs(a.x() - b.x()) < kEps && std::abs(b.x() - p.x()) < kEps;
            const bool bHorz = std::abs(a.y() - b.y()) < kEps && std::abs(b.y() - p.y()) < kEps;
            if (bVert || bHorz) out.removeLast();
        }
        out << p;
    }
    return out;   // 20261011 ZJH 返回
}

// 20261011 ZJH Q2b 评审 I3：这个类型自己发基准吗（输出声明里有 base——引擎认「发基准」用的也是这一条）
bool emitsBase(const vision::ToolRegistry& registry, const QString& strType) {
    for (const abi::FieldDesc& fd : registry.outputFields(strType)) {
        if (fd.strName == QLatin1String(abi::kFieldBase)) return true;
    }
    return false;
}

// 20261011 ZJH Q2b 评审 I3：这个节点要不要从第一个前驱拿基准——自己跟随基准；或自己不发基准、而以它为第一个前驱的后继里有要的（基准沿第一个前驱逐节点接力）
bool needsBase(const vision::Flow& flow, const vision::ToolRegistry& registry, const QString& strNode, QHash<QString, int>& mapMemo) {
    const auto it = mapMemo.constFind(strNode);
    if (it != mapMemo.cend()) return it.value() == 1;   // 20261011 ZJH 算过（2 = 正在算：环上按不要处理）
    mapMemo.insert(strNode, 2);
    const vision::FlowNode* pNode = flow.node(strNode);
    bool bNeed = false;
    if (pNode) {
        bNeed = vision::followsBase(pNode->strType, pNode->params, &registry);   // 20261011 ZJH 自己读基准
        if (!bNeed && !emitsBase(registry, pNode->strType)) {
            // 20261011 ZJH 自己不发基准：把收到的基准接力给以它为第一个前驱的后继
            for (const vision::FlowEdge& e : flow.edges) {
                if (e.strFrom != strNode) continue;
                const QStringList lstPred = flow.predecessors(e.strTo);
                if (!lstPred.isEmpty() && lstPred.first() == strNode && needsBase(flow, registry, e.strTo, mapMemo)) {
                    bNeed = true;
                    break;
                }
            }
        }
    }
    mapMemo.insert(strNode, bNeed ? 1 : 0);
    return bNeed;
}

// 20261011 ZJH Q2d-T10：成员按 mapMember 换成群组名之后，流程还是不是无环（Kahn：入度为 0 的一层层剥）
bool contractedAcyclic(const vision::Flow& flow, const QHash<QString, QString>& mapMember) {
    QHash<QString, int> mapIndeg;               // 收起后的点 → 入度
    QHash<QString, QSet<QString>> mapSucc;      // 收起后的点 → 后继（去重）
    for (const vision::FlowNode& n : flow.nodes) mapIndeg.insert(mapMember.value(n.strName, n.strName), 0);
    for (const vision::FlowEdge& e : flow.edges) {
        const QString a = mapMember.value(e.strFrom, e.strFrom);
        const QString b = mapMember.value(e.strTo, e.strTo);
        if (a == b || !mapIndeg.contains(a) || !mapIndeg.contains(b) || mapSucc.value(a).contains(b)) continue;   // 20261011 ZJH 组内 / 端点不在 / 重复
        mapSucc[a].insert(b);
        ++mapIndeg[b];
    }
    QStringList lstTodo;   // 20261011 ZJH 入度为 0 的
    for (auto it = mapIndeg.cbegin(); it != mapIndeg.cend(); ++it) {
        if (it.value() == 0) lstTodo << it.key();
    }
    int nDone = 0;   // 20261011 ZJH 剥掉的点数
    while (!lstTodo.isEmpty()) {
        const QString strCur = lstTodo.takeLast();
        ++nDone;
        for (const QString& strNext : mapSucc.value(strCur)) {
            if (--mapIndeg[strNext] == 0) lstTodo << strNext;
        }
    }
    return nDone == mapIndeg.size();   // 20261011 ZJH 全剥完 = 无环
}

}  // namespace

ToolFlowLayout toolFlowLayout(const vision::Flow& flow) {
    ToolFlowLayout lay;                       // 20261011 ZJH 结果（缺省无效）
    if (flow.nodes.isEmpty()) return lay;     // 20261011 ZJH 空流程
    QString strErr;                           // 20261011 ZJH 成环时的说明（不用）
    const QStringList lstTopo = vision::Flow::topoOrder(flow, &strErr);
    if (lstTopo.size() != flow.nodes.size()) return lay;   // 20261011 ZJH 成环 / 重名：画空
    QHash<QString, int> mapTopoIdx;           // 20261011 ZJH 拓扑序下标（并列时的次序）
    for (int i = 0; i < lstTopo.size(); ++i) mapTopoIdx.insert(lstTopo.at(i), i);
    // 20261011 ZJH 前驱 / 后继表（只认两端都在的边；前驱按边出现的顺序）
    QHash<QString, QStringList> mapPred, mapSucc;
    for (const vision::FlowEdge& e : flow.edges) {
        if (!mapTopoIdx.contains(e.strFrom) || !mapTopoIdx.contains(e.strTo)) continue;
        mapPred[e.strTo] << e.strFrom;
        mapSucc[e.strFrom] << e.strTo;
    }
    // 20261011 ZJH ① 行：最长路分层
    QHash<QString, int> mapRow;
    int nRows = 0;
    for (const QString& n : lstTopo) {
        int nRow = 0;   // 20261011 ZJH 没有前驱：第 0 行
        for (const QString& p : mapPred.value(n)) nRow = std::max(nRow, mapRow.value(p) + 1);
        mapRow.insert(n, nRow);
        nRows = std::max(nRows, nRow + 1);
    }
    QVector<QStringList> vecRows(nRows);   // 20261011 ZJH 每行的节点（起步按拓扑序）
    for (const QString& n : lstTopo) vecRows[mapRow.value(n)] << n;
    // 20261011 ZJH ② 行内顺序：按邻居的平均下标（重心）上下各扫两遍；并列保持原次序（稳定排序）——确定性
    QHash<QString, double> mapIdx;   // 20261011 ZJH 节点在本行里的下标
    auto reindex = [&](int r) {
        for (int i = 0; i < vecRows.at(r).size(); ++i) mapIdx.insert(vecRows.at(r).at(i), i);
    };
    for (int r = 0; r < nRows; ++r) reindex(r);
    auto sortRow = [&](int r, const QHash<QString, QStringList>& mapAdj) {
        QVector<QPair<double, QString>> vecKey;   // 20261011 ZJH（重心, 节点）
        for (const QString& n : vecRows.at(r)) {
            const QStringList& lstAdj = mapAdj.value(n);
            double dKey = mapIdx.value(n);        // 20261011 ZJH 没有邻居：留在原处
            if (!lstAdj.isEmpty()) {
                double dSum = 0.0;
                for (const QString& a : lstAdj) dSum += mapIdx.value(a);
                dKey = dSum / lstAdj.size();
            }
            vecKey.push_back({dKey, n});
        }
        std::stable_sort(vecKey.begin(), vecKey.end(), [](const auto& a, const auto& b) { return a.first < b.first - kEps; });
        QStringList lst;   // 20261011 ZJH 新顺序
        for (const auto& k : vecKey) lst << k.second;
        vecRows[r] = lst;
        reindex(r);
    };
    for (int nIter = 0; nIter < 2; ++nIter) {
        for (int r = 1; r < nRows; ++r) sortRow(r, mapPred);        // 20261011 ZJH 往下扫：按前驱
        for (int r = nRows - 2; r >= 0; --r) sortRow(r, mapSucc);   // 20261011 ZJH 往上扫：按后继
    }
    // 20261011 ZJH ③ 横向位置：自上而下取前驱的平均处（第 0 行按顺序排开），同行保序、相邻至少隔 1 格、整组围绕想放处居中
    QHash<QString, double> mapX;
    for (int r = 0; r < nRows; ++r) {
        const QStringList& lstRow = vecRows.at(r);
        QVector<double> vecWant;   // 20261011 ZJH 每个想放的横向位置
        for (int i = 0; i < lstRow.size(); ++i) {
            const QStringList& lstPred = mapPred.value(lstRow.at(i));
            if (lstPred.isEmpty()) {
                vecWant.push_back(i);   // 20261011 ZJH 根：按顺序排开
                continue;
            }
            double dSum = 0.0;
            for (const QString& p : lstPred) dSum += mapX.value(p);
            vecWant.push_back(dSum / lstPred.size());   // 20261011 ZJH 前驱的平均处
        }
        const QVector<double> vecX = spreadKeepOrder(vecWant);   // 20261011 ZJH 保序、隔 1 格、最小二乘贴近想放处
        for (int i = 0; i < lstRow.size(); ++i) mapX.insert(lstRow.at(i), vecX.at(i));
    }
    // 20261011 ZJH ④ 整体平移到最小为 0；半格以下的浮点噪声对齐到 0.5 的倍数
    double dMin = 0.0, dMax = 0.0;
    bool bFirst = true;
    for (auto it = mapX.cbegin(); it != mapX.cend(); ++it) {
        dMin = bFirst ? it.value() : std::min(dMin, it.value());
        dMax = bFirst ? it.value() : std::max(dMax, it.value());
        bFirst = false;
    }
    for (int r = 0; r < nRows; ++r) {
        for (const QString& n : vecRows.at(r)) {
            double dX = mapX.value(n) - dMin;                          // 20261011 ZJH 平移
            const double dSnap = std::round(dX * 2.0) / 2.0;            // 20261011 ZJH 最近的半格
            if (std::abs(dSnap - dX) < 1e-6) dX = dSnap;               // 20261011 ZJH 只吸掉浮点噪声
            lay.mapCell.insert(n, ToolFlowCell{r, dX});
            lay.lstOrder << n;                                          // 20261011 ZJH 自上而下、行内自左而右
        }
    }
    lay.nRows = nRows;
    lay.dWidth = dMax - dMin + 1.0;
    lay.bValid = true;
    return lay;   // 20261011 ZJH 返回
}

ToolEdgeKind toolEdgeKind(const vision::Flow& flow, const vision::ToolRegistry* pRegistry, const QString& strFrom, const QString& strTo) {
    const vision::FlowNode* pFrom = flow.node(strFrom);   // 20261011 ZJH 源
    const vision::FlowNode* pTo = flow.node(strTo);       // 20261011 ZJH 目标
    if (!pFrom || !pTo) return ToolEdgeKind::Trigger;     // 20261011 ZJH 防御：端点不在
    if (pFrom->strType == conditionType()) {
        // 20261011 ZJH Q2d：从条件出来的边按边上的标记分——默认支 / 条件支（条件门）
        for (const vision::FlowEdge& e : flow.edges) {
            if (e.strFrom == strFrom && e.strTo == strTo && e.isElse()) return ToolEdgeKind::GateElse;
        }
        return ToolEdgeKind::Gate;   // 20261011 ZJH 条件门（条件支）
    }
    if (!pRegistry) return ToolEdgeKind::Trigger;          // 20261011 ZJH 没有规格：缺省认不出
    // 20261011 ZJH 目标的引用参数（按规格补缺省后的有效值）读源 → 数据
    const QVector<abi::ParamSpec> vecSpecs = pRegistry->paramSpecs(pTo->strType);
    for (const vision::NodeRefHit& hit : vision::referencedTargets(pTo->strType, pTo->params, vecSpecs)) {
        if (hit.target.strNode == strFrom) return ToolEdgeKind::Data;
    }
    // 20261011 ZJH 源是目标的第一个前驱、目标要基准（自己跟随，或接力给下游要的）→ 数据（Q2b 评审 I3：原来只看一跳）
    const QStringList lstPred = flow.predecessors(strTo);
    if (!lstPred.isEmpty() && lstPred.first() == strFrom) {
        QHash<QString, int> mapMemo;   // 20261011 ZJH 记忆化（DAG 上每个节点只算一次）
        if (needsBase(flow, *pRegistry, strTo, mapMemo)) return ToolEdgeKind::Data;
    }
    return ToolEdgeKind::Trigger;   // 20261011 ZJH 其余：只定先后
}

QRectF toolBoxRect(const ToolFlowLayout& layout, const QString& strNode, const ToolFlowMetrics& m) {
    const auto it = layout.mapCell.constFind(strNode);   // 20261011 ZJH 格
    if (it == layout.mapCell.cend()) return QRectF();     // 20261011 ZJH 不在排布里
    const double dX = m.dMargin + it->dX * (m.dBoxW + m.dGapX);      // 20261011 ZJH 左
    const double dY = m.dMargin + it->nRow * (m.dBoxH + m.dGapY);    // 20261011 ZJH 上
    return QRectF(dX, dY, m.dBoxW, m.dBoxH);
}

CollapsedFlow collapseGroups(const vision::Flow& flow, const vision::ToolRegistry* pRegistry) {
    CollapsedFlow out;   // 20261011 ZJH 结果（缺省 = 原样不收）
    out.flow = flow;
    vision::Flow clean = flow;      // 20261011 ZJH 坏群组（成员不在 / 撞名 / 不到两个，手改的文件）不收：按修好的来
    vision::sanitizeGroups(clean);
    const QVector<vision::FlowGroup> vecGroups = vision::flowGroups(clean);
    if (vecGroups.isEmpty()) return out;   // 20261011 ZJH 没有群组：原样
    // 20261011 ZJH 一个一个试着收：收进来成环的群组不收（编辑把它弄得不凸了），照原样画它的成员
    QHash<QString, QString> mapMember;   // 已收的成员 → 群组名
    for (const vision::FlowGroup& g : vecGroups) {
        QHash<QString, QString> mapTry = mapMember;
        for (const QString& m : g.lstMembers) mapTry.insert(m, g.strName);
        if (!contractedAcyclic(flow, mapTry)) {
            // 20261011 ZJH Q2d 评审 B-I1：收不起来的记下来——视图要给它的成员留「取消组合」的出口（原来没有群组框可点，再也拆不掉）
            for (const QString& m : g.lstMembers) out.mapBrokenMember.insert(m, g.strName);
            continue;
        }
        mapMember = mapTry;
    }
    if (mapMember.isEmpty()) return out;
    vision::Flow cf = flow;   // 20261011 ZJH 收起后的流程（extra 照抄，不参与排布）
    cf.nodes.clear();
    cf.edges.clear();
    QSet<QString> setPlaced;   // 20261011 ZJH 已放下的群组
    for (const vision::FlowNode& n : flow.nodes) {
        const QString strGroup = mapMember.value(n.strName);
        if (strGroup.isEmpty()) {
            cf.nodes.push_back(n);   // 20261011 ZJH 组外：照旧
            continue;
        }
        out.mapGroupMembers[strGroup] << n.strName;
        if (setPlaced.contains(strGroup)) continue;
        setPlaced.insert(strGroup);
        vision::FlowNode g;   // 20261011 ZJH 群组那个点：放在第一个成员的位置（流程顺序决定并列时的次序）
        g.strName = strGroup;
        g.strType = QString::fromLatin1(kToolGroupType);
        g.dPosX = n.dPosX;
        g.dPosY = n.dPosY;
        cf.nodes.push_back(g);
    }
    QSet<QString> setSeen;   // 20261011 ZJH 已加的（源\x1f目标）：同一对端点只留一条
    for (const vision::FlowEdge& e : flow.edges) {
        const QString strFrom = mapMember.value(e.strFrom, e.strFrom);
        const QString strTo = mapMember.value(e.strTo, e.strTo);
        if (strFrom == strTo) continue;   // 20261011 ZJH 组内的边不画
        const QString strKey = strFrom + QChar(0x1f) + strTo;
        if (setSeen.contains(strKey)) continue;
        setSeen.insert(strKey);
        vision::FlowEdge c = e;
        c.strFrom = strFrom;
        c.strTo = strTo;
        cf.edges.push_back(c);
        out.mapKind.insert(strKey, toolEdgeKind(flow, pRegistry, e.strFrom, e.strTo));   // 20261011 ZJH 种类照原流程里这条边
    }
    out.flow = cf;
    out.mapMemberToGroup = mapMember;
    return out;   // 20261011 ZJH 返回（mapBrokenMember 上面已填）
}

QVector<RoutedEdge> routeToolFlow(const vision::Flow& flow, const vision::ToolRegistry* pRegistry, const ToolFlowLayout& layout,
                                  const ToolFlowMetrics& m, const QHash<QString, ToolEdgeKind>* pKinds) {
    QVector<RoutedEdge> vecOut;   // 20261011 ZJH 结果（按方案里边的顺序）
    if (!layout.bValid) return vecOut;
    // 20261011 ZJH 一条要画的边的中间数据
    struct Work {
        int nEdge = 0;                       // 方案里第几条边
        QString strFrom, strTo;              // 两端
        ToolEdgeKind eKind = ToolEdgeKind::Data;
        int nRowFrom = 0, nRowTo = 0;        // 两端的行
        QPointF ptExit, ptEntry;             // 出点（源底边）、落点（目标顶边）
        bool bLong = false;                  // 跨多行（走绕行道）
        bool bRight = true;                  // 绕行道在右
        int nLane = 0;                       // 第几条道
        double dGutterX = 0.0;               // 绕行道的 x
    };
    QVector<Work> vecWork;
    for (int i = 0; i < flow.edges.size(); ++i) {
        const vision::FlowEdge& e = flow.edges.at(i);
        if (!layout.mapCell.contains(e.strFrom) || !layout.mapCell.contains(e.strTo)) continue;   // 20261011 ZJH 端点不在排布里
        Work w;
        w.nEdge = i;
        w.strFrom = e.strFrom;
        w.strTo = e.strTo;
        // 20261011 ZJH Q2d：收起群组后的边按原流程里那条边定种类（群组那个点没有参数规格，现判会全成触发）
        const QString strKindKey = e.strFrom + QChar(0x1f) + e.strTo;
        w.eKind = (pKinds && pKinds->contains(strKindKey)) ? pKinds->value(strKindKey) : toolEdgeKind(flow, pRegistry, e.strFrom, e.strTo);
        w.nRowFrom = layout.mapCell.value(e.strFrom).nRow;
        w.nRowTo = layout.mapCell.value(e.strTo).nRow;
        if (w.nRowTo <= w.nRowFrom) continue;   // 20261011 ZJH 防御：分层保证不会发生
        const QRectF rcFrom = toolBoxRect(layout, e.strFrom, m);
        // 20261011 ZJH 出点：数据线在底边中点，触发 / 条件线在底边右侧四分之一处；
        // Q2d：默认支在底边左侧四分之一处（MERLIC 的分支触发器在面板左下）——一个条件两支都连着时源端分得开
        const double dExitFrac = w.eKind == ToolEdgeKind::Data ? 0.5 : (w.eKind == ToolEdgeKind::GateElse ? 0.25 : 0.75);
        w.ptExit = QPointF(rcFrom.left() + rcFrom.width() * dExitFrac, rcFrom.bottom());
        w.bLong = w.nRowTo > w.nRowFrom + 1;
        vecWork.push_back(w);
    }
    // 20261011 ZJH ① 落点：同一目标的入线按源的横向位置（再按源名）从左到右，在顶边上均匀排开
    QHash<QString, QVector<int>> mapIn;   // 20261011 ZJH 目标 → 入线下标
    for (int i = 0; i < vecWork.size(); ++i) mapIn[vecWork.at(i).strTo] << i;
    for (auto it = mapIn.begin(); it != mapIn.end(); ++it) {
        QVector<int>& vec = it.value();
        std::sort(vec.begin(), vec.end(), [&](int a, int b) {
            const double xa = vecWork.at(a).ptExit.x(), xb = vecWork.at(b).ptExit.x();
            if (std::abs(xa - xb) > kEps) return xa < xb;
            return vecWork.at(a).strFrom < vecWork.at(b).strFrom;
        });
        const QRectF rcTo = toolBoxRect(layout, it.key(), m);
        for (int k = 0; k < vec.size(); ++k) {
            vecWork[vec.at(k)].ptEntry = QPointF(rcTo.left() + rcTo.width() * (k + 1) / (vec.size() + 1), rcTo.top());
        }
    }
    // 20261011 ZJH ② 绕行道：用全部方框的左右外沿（保证竖段不穿任何框）；左右取离出点与落点近的一侧，每条长线一条道
    double dMinLeft = 0.0, dMaxRight = 0.0;
    bool bFirst = true;
    for (const QString& n : layout.lstOrder) {
        const QRectF rc = toolBoxRect(layout, n, m);
        dMinLeft = bFirst ? rc.left() : std::min(dMinLeft, rc.left());
        dMaxRight = bFirst ? rc.right() : std::max(dMaxRight, rc.right());
        bFirst = false;
    }
    int nRightLanes = 0, nLeftLanes = 0;   // 20261011 ZJH 已用的道数
    for (Work& w : vecWork) {
        if (!w.bLong) continue;
        const double dCostRight = std::abs(w.ptExit.x() - dMaxRight) + std::abs(w.ptEntry.x() - dMaxRight);
        const double dCostLeft = std::abs(w.ptExit.x() - dMinLeft) + std::abs(w.ptEntry.x() - dMinLeft);
        w.bRight = dCostRight <= dCostLeft + kEps;
        if (w.bRight) {
            w.nLane = nRightLanes++;
            w.dGutterX = dMaxRight + m.dGapX / 2.0 + w.nLane * m.dLane;
        } else {
            w.nLane = nLeftLanes++;
            w.dGutterX = dMinLeft - m.dGapX / 2.0 - w.nLane * m.dLane;
        }
    }
    // 20261011 ZJH ③ 通道里的横段：（通道号, 组）→ 区间；组 = 源 + 线型（同源同线型共用一个高度，像一条母线）
    struct Span { int nChannel; QString strGroup; double dX1, dX2; };
    QVector<Span> vecSpans;
    // 20261011 ZJH Q2d：默认支自成一组（出点不同，不和条件支 / 触发线合用一条干线）
    auto groupOf = [](const Work& w) {
        return w.strFrom + (w.eKind == ToolEdgeKind::Data ? QStringLiteral("|d") : (w.eKind == ToolEdgeKind::GateElse ? QStringLiteral("|e") : QStringLiteral("|t")));
    };
    auto addSpan = [&](int nChannel, const QString& strGroup, double a, double b) {
        vecSpans.push_back({nChannel, strGroup, std::min(a, b), std::max(a, b)});
    };
    for (const Work& w : vecWork) {
        if (!w.bLong) {
            addSpan(w.nRowFrom, groupOf(w), w.ptExit.x(), w.ptEntry.x());   // 20261011 ZJH 相邻行：源行下面那条通道
        } else {
            addSpan(w.nRowFrom, groupOf(w), w.ptExit.x(), w.dGutterX);      // 20261011 ZJH 出去：源行下面的通道走到绕行道
            addSpan(w.nRowTo - 1, groupOf(w), w.dGutterX, w.ptEntry.x());   // 20261011 ZJH 回来：目标行上面的通道
        }
    }
    // 20261011 ZJH 每条通道：同组的区间并成一个，再按左端排序贪心分高度（区间重叠的不同组不同高度）
    QHash<int, QHash<QString, QPair<double, double>>> mapGroupSpan;   // 20261011 ZJH 通道 → 组 → 并起来的区间
    for (const Span& s : vecSpans) {
        auto& map = mapGroupSpan[s.nChannel];
        if (!map.contains(s.strGroup)) {
            map.insert(s.strGroup, {s.dX1, s.dX2});
        } else {
            auto& p = map[s.strGroup];
            p.first = std::min(p.first, s.dX1);
            p.second = std::max(p.second, s.dX2);
        }
    }
    QHash<int, QHash<QString, int>> mapTrack;   // 20261011 ZJH 通道 → 组 → 第几个高度
    QHash<int, int> mapTrackCount;              // 20261011 ZJH 通道 → 高度个数
    for (auto it = mapGroupSpan.cbegin(); it != mapGroupSpan.cend(); ++it) {
        QVector<QPair<QPair<double, double>, QString>> vec;   // 20261011 ZJH（区间, 组）
        for (auto g = it.value().cbegin(); g != it.value().cend(); ++g) vec.push_back({g.value(), g.key()});
        std::sort(vec.begin(), vec.end(), [](const auto& a, const auto& b) {
            if (std::abs(a.first.first - b.first.first) > kEps) return a.first.first < b.first.first;
            return a.second < b.second;   // 20261011 ZJH 并列按组名：确定性
        });
        QVector<double> vecTrackEnd;   // 20261011 ZJH 每个高度上最后一个区间的右端
        for (const auto& item : vec) {
            int nTrack = -1;
            for (int t = 0; t < vecTrackEnd.size(); ++t) {
                if (vecTrackEnd.at(t) < item.first.first - 1.0) {   // 20261011 ZJH 不重叠（留 1 px 缝）
                    nTrack = t;
                    break;
                }
            }
            if (nTrack < 0) {
                nTrack = static_cast<int>(vecTrackEnd.size());
                vecTrackEnd.push_back(item.first.second);
            } else {
                vecTrackEnd[nTrack] = item.first.second;
            }
            mapTrack[it.key()].insert(item.second, nTrack);
        }
        mapTrackCount.insert(it.key(), static_cast<int>(vecTrackEnd.size()));
    }
    // 20261011 ZJH 通道里第 t 个高度的 y：在源行底边与下一行顶边之间均分
    auto channelY = [&](int nChannel, const QString& strGroup) {
        const int nCount = std::max(1, mapTrackCount.value(nChannel));
        const int nTrack = mapTrack.value(nChannel).value(strGroup);
        const double dTop = m.dMargin + nChannel * (m.dBoxH + m.dGapY) + m.dBoxH;   // 20261011 ZJH 源行底边
        return dTop + m.dGapY * (nTrack + 1) / (nCount + 1);
    };
    // 20261011 ZJH ④ 拼折线
    for (const Work& w : vecWork) {
        QPolygonF poly;
        poly << w.ptExit;
        const double dY1 = channelY(w.nRowFrom, groupOf(w));   // 20261011 ZJH 源行下面那条通道的高度
        poly << QPointF(w.ptExit.x(), dY1);
        if (!w.bLong) {
            poly << QPointF(w.ptEntry.x(), dY1);
        } else {
            const double dY2 = channelY(w.nRowTo - 1, groupOf(w));   // 20261011 ZJH 目标行上面那条通道的高度
            poly << QPointF(w.dGutterX, dY1) << QPointF(w.dGutterX, dY2) << QPointF(w.ptEntry.x(), dY2);
        }
        poly << w.ptEntry;
        vecOut.push_back(RoutedEdge{w.strFrom, w.strTo, w.eKind, simplify(poly)});
    }
    return vecOut;   // 20261011 ZJH 返回
}

QRectF toolFlowBounds(const ToolFlowLayout& layout, const QVector<RoutedEdge>& vecEdges, const ToolFlowMetrics& m) {
    QRectF rc;   // 20261011 ZJH 外接（空起步）
    for (const QString& n : layout.lstOrder) rc = rc.united(toolBoxRect(layout, n, m));
    for (const RoutedEdge& e : vecEdges) {
        QRectF rcPoly = e.poly.boundingRect();
        if (rcPoly.width() < 1.0) rcPoly.adjust(-0.5, 0.0, 0.5, 0.0);    // 20261011 ZJH 纯竖线的外接矩形宽 0：撑开一点，united 才收它
        if (rcPoly.height() < 1.0) rcPoly.adjust(0.0, -0.5, 0.0, 0.5);   // 20261011 ZJH 纯横线同理
        rc = rc.united(rcPoly);
    }
    if (rc.isNull()) return rc;   // 20261011 ZJH 什么都没有
    return rc.adjusted(-m.dMargin, -m.dMargin, m.dMargin, m.dMargin);   // 20261011 ZJH 四周留白
}

QStringList toolFlowSearch(const ToolFlowLayout& layout, const vision::Flow& flow, const QString& strQuery,
                           const std::function<QString(const QString& strType)>& fnDisplay) {
    const QString strQ = strQuery.trimmed();   // 20261011 ZJH 查询（两头空白不算）
    if (strQ.isEmpty()) return {};             // 20261011 ZJH 空查询不中
    QStringList lst;                           // 20261011 ZJH 命中（按排布顺序）
    for (const QString& n : layout.lstOrder) {
        const vision::FlowNode* p = flow.node(n);
        if (!p) continue;
        const QString strDisplay = fnDisplay ? fnDisplay(p->strType) : p->strType;   // 20261011 ZJH 类型显示名
        if (n.contains(strQ, Qt::CaseInsensitive) || strDisplay.contains(strQ, Qt::CaseInsensitive) || p->strType.contains(strQ, Qt::CaseInsensitive)) {
            lst << n;
        }
    }
    return lst;   // 20261011 ZJH 返回
}

bool toolNotExecuted(const QString& strNode, const QHash<QString, vision::NodeBrief>& mapBriefs, bool bHaveRun) {
    if (!bHaveRun) return false;                          // 20261011 ZJH 还没跑过：不打斜纹
    const auto it = mapBriefs.constFind(strNode);         // 20261011 ZJH 这一轮的结果
    if (it == mapBriefs.cend()) return true;              // 20261011 ZJH 不在结果里（运行到此截掉的）
    return it->status == abi::ToolStatus::Skipped;        // 20261011 ZJH 跳过（停用 / 不适用 / 沿用上次……）
}

}  // namespace quartz::ui
