// 20261011 ZJH Q2a-T9 阶段卡槽的挂载与对齐（设计 docs/superpowers/specs/2026-10-11-quartz-q2a-align-node-library-design.md §6、裁定 Q2a-6 / Q2a-7）
#include "AsmSlots.h"
#include "AsmTrunk.h"         // 20261013 ZJH Q10a-T4 applySyncTrigger：记录工位的触发方式跟相机同步
#include "Audit.h"            // 改卡槽表记审计（与改拍照位置表同在改方案的地方记）
#include "Solution.h"         // vision::Solution
#include "Station.h"          // vision::StationDef
#include <QCoreApplication>   // QCoreApplication::translate：报错文字过翻译
#include <QJsonArray>         // 锁定参数清单
#include <QJsonDocument>      // 流程逐字比对
#include <QSet>
#include <algorithm>          // std::remove_if

namespace quartz::assembly {

namespace {

// 20261011 ZJH 报错：写进 pErr
bool fail(QString* pErr, const QString& strWhy) {
    if (pErr) *pErr = strWhy;   // 20261011 ZJH 写出原因
    return false;               // 20261011 ZJH 统一返回失败
}

// 20261011 ZJH 固定节点（拍照阶段、阶段门）的标记值
const QString kFixedTag = QStringLiteral("*");

// 20261011 ZJH 节点的卡槽区标记（没有 = 空串）
QString tagOf(const vision::FlowNode& node) {
    return node.extra.value(QLatin1String(kSlotTagKey)).toString();   // 20261011 ZJH 不是字符串时也给空串
}

// 20261011 ZJH 流程的紧凑字节（判断卡槽区变没变）
QByteArray flowBytes(const vision::Flow& flow) {
    return QJsonDocument(flow.toJson()).toJson(QJsonDocument::Compact);   // 20261011 ZJH QJsonObject 键有序：同内容同字节
}

// 20261011 ZJH 卡槽区里一个要有的节点
struct WantNode {
    QString       strName;          // 节点名
    QString       strType;          // 类型
    QString       strTag;           // 标记（"*" 或卡槽名）
    QStringList   lstPreds;         // 入边（按顺序：首前驱定基准）
    bool          bFixed = false;   // 固定节点：参数一律按生成的写、整体锁定、一律启用
    abi::ParamSet params;           // 固定节点的参数
    double        dPosX = 0.0;      // 新建时的画布位置
    double        dPosY = 0.0;      // 20261031 ZJH 新建时的画布纵向位置
};

// 20261011 ZJH 阶段门：条件源是拍照阶段的一个布尔、允许落空（关着不判 NG）
WantNode gateNode(const QString& strName, const QString& strField, const QString& strMark, double dPosY) {
    WantNode g;                                                                          // 20261011 ZJH 新门
    g.strName = strName;                                                                 // 20261011 ZJH 名字
    g.strType = QStringLiteral("Condition");                                             // 20261011 ZJH 条件插件
    g.strTag = kFixedTag;                                                                // 20261011 ZJH 固定节点
    g.lstPreds = QStringList{strMark, slotnode::kShotPhase};                             // 20261011 ZJH 首前驱 Mark（基准原样传下去），再排在拍照阶段之后
    g.bFixed = true;  // 20261031 ZJH 门是固定节点：参数锁定、一律启用
    g.params.set(QStringLiteral("op"), QStringLiteral("isTrue"));                        // 20261011 ZJH 条件源为真才放行
    g.params.set(QStringLiteral("source"), slotnode::kShotPhase + QLatin1Char('.') + strField);   // 20261011 ZJH 拍照阶段的布尔
    g.params.set(QStringLiteral("allowNone"), true);                                     // 20261011 ZJH 不放行不算落空（门关着那一拍工位不判 NG）
    g.dPosX = 220.0;                                                                     // 20261011 ZJH 画布：Mark 右边一列
    g.dPosY = dPosY;  // 20261031 ZJH 画布：按门的种类错开行
    return g;                                                                            // 20261011 ZJH 返回
}

// 20261011 ZJH 卡槽区要有的节点（按挂载顺序：拍照阶段 → 用到的门 → 各卡槽）；没有卡槽 = 一个都不要
QVector<WantNode> wantedNodes(const QString& strMark, const QVector<AsmSlot>& vecSlots) {
    QVector<WantNode> vec;   // 20261011 ZJH 结果
    if (vecSlots.isEmpty()) return vec;   // 20261011 ZJH 全摘
    bool bIncoming = false;   // 20261011 ZJH 有阶段 1 的
    bool bRecheck = false;    // 20261011 ZJH 有阶段 4 的
    // 20261031 ZJH 扫一遍卡槽表，看要哪几道门
    for (const AsmSlot& s : vecSlots) {
        if (s.nStage == 4) bRecheck = true;   // 20261011 ZJH 贴后质检
        else bIncoming = true;                // 20261011 ZJH 来料预检（定义校验只放 1 / 4）
    }
    WantNode phase;                                                         // 20261011 ZJH 拍照阶段：根节点，没有入边
    phase.strName = slotnode::kShotPhase;     // 20261031 ZJH 节点名
    phase.strType = QLatin1String(kTypeShotPhase);  // 20261031 ZJH 拍照阶段的类型名
    phase.strTag = kFixedTag;                       // 20261031 ZJH 固定节点标记
    phase.bFixed = true;                      // 20261031 ZJH 固定节点
    phase.params.set(QStringLiteral("phase"), static_cast<int>(AsmShot::Target));   // 20261011 ZJH 存着的值（端口每次临时改）
    phase.dPosX = 220.0;                      // 20261031 ZJH 画布：Mark 右边一列的最上面
    phase.dPosY = 0.0;                        // 20261031 ZJH 画布最上一行
    vec << phase;   // 20261031 ZJH 拍照阶段排第一
    if (bIncoming) vec << gateNode(slotnode::kGateIncoming, QStringLiteral("incoming"), strMark, 120.0);   // 20261011 ZJH 来料预检门
    if (bRecheck) vec << gateNode(slotnode::kGateRecheck, QStringLiteral("recheck"), strMark, 240.0);      // 20261011 ZJH 贴后质检门
    int nRow = 0;   // 20261011 ZJH 卡槽在画布上的行
    // 20261031 ZJH 逐个卡槽生成节点规格，按卡槽表顺序排行
    for (const AsmSlot& s : vecSlots) {
        WantNode w;                                                                         // 20261011 ZJH 卡槽节点
        w.strName = s.strName;  // 20261031 ZJH 节点名 = 卡槽名
        w.strType = s.strToolType;  // 20261031 ZJH 节点类型 = 卡槽选的工具
        w.strTag = s.strName;                                                               // 20261011 ZJH 标记 = 卡槽名
        w.lstPreds = QStringList{s.nStage == 4 ? slotnode::kGateRecheck : slotnode::kGateIncoming};   // 20261011 ZJH 唯一入边是本阶段的门
        w.dPosX = 440.0;            // 20261031 ZJH 画布：门右边一列
        w.dPosY = 120.0 + 90.0 * nRow++;  // 20261031 ZJH 每个卡槽往下一行
        vec << w;                   // 20261031 ZJH 加进结果
    }
    return vec;   // 20261011 ZJH 返回
}

// 20261011 ZJH 按规格新建一个节点（参数：固定节点按生成的写；卡槽空着，实例化时补规格缺省——输入图缺省就是「图像源.image」）
vision::FlowNode newNode(const WantNode& w) {
    vision::FlowNode n;          // 20261011 ZJH 新节点
    n.strName = w.strName;       // 20261031 ZJH 节点名
    n.strType = w.strType;       // 20261031 ZJH 节点类型
    n.dPosX = w.dPosX;           // 20261031 ZJH 画布横向位置
    n.dPosY = w.dPosY;                   // 20261031 ZJH 画布纵向位置
    if (w.bFixed) n.params = w.params;   // 20261011 ZJH 固定节点的参数
    return n;                    // 20261011 ZJH 返回（标记与锁由调用方统一写）
}

// 20261011 ZJH Q2a-T10 新建记录工位：软触发、位置的相机、流程 = 图像源 → 定位节点（类型与参数抄位置工位的）；卡槽区由调用方挂
vision::StationDef makeRecordStation(const QString& strName, const QString& strCamera, const QString& strOwner, const QString& strPosition,
                                     const QString& strPositionStation, const vision::FlowNode& mark) {
    vision::StationDef st;                                   // 20261011 ZJH 新记录工位
    st.strName = strName;                                    // 20261011 ZJH 名字
    st.lstCameras = QStringList{strCamera};                  // 20261011 ZJH 与位置工位同一台相机（同一帧）
    st.trigger = vision::TriggerMode::Software;              // 20261011 ZJH 软触发：位置端口顺带上膛，共用相机的工位触发方式要一致
    st.nTriggerTimeoutMs = 1000;                             // 20261011 ZJH 等帧 1 s（同位置工位）
    vision::FlowNode src;                                    // 20261011 ZJH 图像源
    src.strName = slotnode::kImage;  // 20261031 ZJH 图像源节点名
    src.strType = QStringLiteral("ImageSource");             // 20261031 ZJH 图像源类型
    src.params.set(QStringLiteral("toGray"), false);         // 20261011 ZJH 不转灰（同位置工位）
    vision::FlowNode m;                                      // 20261011 ZJH 定位节点：只抄类型与参数（名字、位置照位置工位）
    m.strName = mark.strName;  // 20261031 ZJH 定位节点名照位置工位
    m.strType = mark.strType;  // 20261031 ZJH 定位节点类型照位置工位
    m.params = mark.params;    // 20261031 ZJH 定位参数照位置工位
    m.dPosY = 120.0;                                         // 20261011 ZJH 画布上放在图像源下面
    st.flow.nodes = {src, m};                                // 20261011 ZJH 两个节点
    st.flow.edges = {vision::FlowEdge{src.strName, m.strName}};   // 20261011 ZJH 图像源 → 定位
    st.extra.insert(QLatin1String(kRecordOwnerKey), strOwner);        // 20261011 ZJH 归属（对齐时只删自己的）
    st.extra.insert(QLatin1String(kRecordPositionKey), strPosition);  // 20261011 ZJH 跟哪个拍照位置
    st.extra.insert(QLatin1String(kRecordForKey), strPositionStation);   // 20261011 ZJH 评审 C1：跟的位置工位（身份：位置改名、互换名字都跟得上）
    return st;   // 20261011 ZJH 返回
}

// 20261011 ZJH 工位的紧凑字节（判断记录工位变没变）
QByteArray stationBytes(const vision::StationDef& st) {
    return QJsonDocument(st.toJson()).toJson(QJsonDocument::Compact);  // 20261031 ZJH 紧凑 JSON：同内容同字节
}

// 20261011 ZJH 卡槽表的一句话（审计用，照旧中文：裁定 P6-g）——「读码(阶段1,对象1,DataCode,影响回复)；……」
QString slotTableText(const AssemblyDef& def) {
    QStringList lst;   // 20261011 ZJH 每个卡槽一段
    // 20261031 ZJH 逐个卡槽拼一段文字
    for (const AsmSlot& s : def.vecSlots) {
        const QString strMode = s.eMode == AsmSlotMode::Affect ? QStringLiteral("影响回复") : QStringLiteral("只记录");   // i18n: skip（审计照旧中文）
        lst << QStringLiteral("%1(阶段%2,%3,%4,%5)").arg(s.strName).arg(s.nStage).arg(s.strPosition, s.strToolType, strMode);   // i18n: skip（审计照旧中文）
    }
    return lst.isEmpty() ? QStringLiteral("（空）") : lst.join(QStringLiteral("；"));   // i18n: skip（审计照旧中文）
}

}   // namespace

// 20261031 ZJH 记录工位名：装配工位名、位置名与「记录」三段用间隔点连接
QString recordStationName(const QString& strAsm, const QString& strPosition) {
    return strAsm + QStringLiteral("·") + strPosition + QStringLiteral("·记录");   // i18n: skip（工位名是数据）
}

// 20261031 ZJH 取某个位置、某种挂法的卡槽
QVector<AsmSlot> slotsAt(const AssemblyDef& def, const QString& strPosition, AsmSlotMode eMode) {
    QVector<AsmSlot> vec;   // 20261011 ZJH 结果（按卡槽表顺序）
    for (const AsmSlot& s : def.vecSlots) {  // 20261031 ZJH 按卡槽表顺序扫
        if (s.strPosition == strPosition && s.eMode == eMode) vec << s;   // 20261011 ZJH 这个位置、这种挂法
    }
    return vec;   // 20261011 ZJH 返回
}

// 20261031 ZJH 节点带卡槽区标记就算卡槽区的
bool isSlotAreaNode(const vision::FlowNode& node) {
    return !tagOf(node).isEmpty();   // 20261011 ZJH 带标记 = 卡槽区的
}

// 20261031 ZJH 把卡槽挂进一份流程：在副本上撞名检查、摘旧、留同类、补新、重接入边、自检，全过才落回
bool mountSlots(vision::Flow* pFlow, const QString& strMarkNode, const QVector<AsmSlot>& vecSlots, QString* pErr,
                const QHash<QString, vision::FlowNode>* pSeeds) {
    if (!pFlow) return fail(pErr, QCoreApplication::translate("AsmSlots", "没有流程"));   // 20261011 ZJH 防御
    vision::Flow f = *pFlow;   // 20261011 ZJH 工作副本：任何一步失败原流程不动
    const QVector<WantNode> vecWant = wantedNodes(strMarkNode, vecSlots);   // 20261011 ZJH 要有的卡槽区节点
    QSet<QString> setWant;   // 20261011 ZJH 要有的名字
    for (const WantNode& w : vecWant) setWant.insert(w.strName);            // 20261031 ZJH 收集要有的节点名
    // 20261011 ZJH ① 有卡槽时定位节点必须在（门要接在它后面）；全摘不需要它
    if (!vecWant.isEmpty() && !f.node(strMarkNode)) {
        return fail(pErr, QCoreApplication::translate("AsmSlots", "流程里没有定位节点「%1」，卡槽接不上").arg(strMarkNode));  // 20261031 ZJH 定位节点不在：门没处接
    }
    // 20261011 ZJH ② 撞名：要的名字被现场自己加的节点（不带标记）占着——不顶掉它
    for (const WantNode& w : vecWant) {
        const vision::FlowNode* pHave = f.node(w.strName);   // 20261011 ZJH 同名节点
        if (pHave && !isSlotAreaNode(*pHave)) {              // 20261031 ZJH 同名但不是卡槽区的：现场自己加的
            return fail(pErr, QCoreApplication::translate("AsmSlots", "流程里已有节点「%1」（不是卡槽区的），卡槽区的「%1」挂不进去：给卡槽换个名字或删掉那个节点")  // 20261031 ZJH 拒绝并点名，提示改名或删掉
                                  .arg(w.strName));
        }
    }
    // 20261011 ZJH ③ 摘掉不要的带标记节点与连它们的线（别的节点、别的线不动）
    QSet<QString> setDrop;   // 20261011 ZJH 要摘的
    // 20261031 ZJH 找出带标记但不再要的节点
    for (const vision::FlowNode& n : f.nodes) {
        if (isSlotAreaNode(n) && !setWant.contains(n.strName)) setDrop.insert(n.strName);  // 20261031 ZJH 带标记且不在要的名单里
    }
    if (!setDrop.isEmpty()) {  // 20261031 ZJH 有要摘的才动
        f.nodes.erase(std::remove_if(f.nodes.begin(), f.nodes.end(), [&](const vision::FlowNode& n) { return setDrop.contains(n.strName); }), f.nodes.end());  // 20261031 ZJH 摘节点
        // 20261031 ZJH 摘连到这些节点的线（出边、入边都摘）
        f.edges.erase(std::remove_if(f.edges.begin(), f.edges.end(),
                                     [&](const vision::FlowEdge& e) { return setDrop.contains(e.strFrom) || setDrop.contains(e.strTo); }),
                      f.edges.end());
    }
    // 20261011 ZJH ④ 要的节点：在且类型相同就留（卡槽的参数、启用、位置照留）；类型变了原地换新（位置留着，参数不带过去）；缺的追加
    for (const WantNode& w : vecWant) {
        vision::FlowNode* p = f.node(w.strName);   // 20261011 ZJH 已有的（上面已确认带标记）
        if (p && p->strType != w.strType) {        // 20261031 ZJH 已有但类型变了：原地换新
            vision::FlowNode fresh = newNode(w);   // 20261011 ZJH 换新
            fresh.dPosX = p->dPosX;                // 20261011 ZJH 画布位置照留
            fresh.dPosY = p->dPosY;                // 20261031 ZJH 画布纵向位置照留
            *p = fresh;  // 20261031 ZJH 原地替换
        } else if (!p) {  // 20261031 ZJH 缺这个节点：新建
            vision::FlowNode fresh = newNode(w);   // 20261011 ZJH 新建
            // 20261011 ZJH 评审 I2：别的挂载处有同名同类型的卡槽节点（挂法改了、节点搬家）——参数、启用、extra 照搬，调好的不丢
            if (!w.bFixed && pSeeds) {
                const auto it = pSeeds->constFind(w.strName);   // 20261011 ZJH 种子
                if (it != pSeeds->cend() && it->strType == w.strType) {  // 20261031 ZJH 种子同名同类型才照搬
                    fresh.params = it->params;                  // 20261031 ZJH 照搬参数
                    fresh.bEnabled = it->bEnabled;              // 20261031 ZJH 照搬启用
                    fresh.extra = it->extra;   // 20261011 ZJH 标记下面统一重写
                }
            }
            f.nodes.push_back(fresh);          // 20261031 ZJH 追加到流程末尾
            p = &f.nodes.last();               // 20261031 ZJH 指向刚追加的那个
        }
        // 20261011 ZJH 固定节点：参数按生成的写、整体锁定、一律启用（停用的门 = 那个阶段的卡槽永远不跑或永远跑）
        if (w.bFixed) {
            for (const QString& strKey : w.params.keys()) p->params.set(strKey, w.params.value(strKey));  // 20261031 ZJH 逐键写成生成的值
            p->extra.insert(QLatin1String(vision::kLockedParamsKey), QJsonArray{QStringLiteral("*")});    // 20261031 ZJH 参数整体锁定
            p->bEnabled = true;  // 20261031 ZJH 固定节点一律启用
        }
        p->extra.insert(QLatin1String(kSlotTagKey), w.strTag);   // 20261011 ZJH 标记（摘除只认它）
    }
    // 20261011 ZJH ⑤ 入边：与规格（按顺序）不一致就整组重接；一致不动（重挂同一份逐字不变）
    for (const WantNode& w : vecWant) {
        if (f.predecessors(w.strName) == w.lstPreds) continue;   // 20261011 ZJH 已对齐
        f.edges.erase(std::remove_if(f.edges.begin(), f.edges.end(), [&](const vision::FlowEdge& e) { return e.strTo == w.strName; }), f.edges.end());  // 20261031 ZJH 先摘掉这个节点的全部入边
        for (const QString& strPred : w.lstPreds) f.edges.push_back(vision::FlowEdge{strPred, w.strName});   // 20261011 ZJH 按顺序接
    }
    // 20261011 ZJH ⑥ 结构自检（现场接的线可能让卡槽区成环）：不过就拒，原流程不动
    QString strWhy;   // 20261011 ZJH 不合法的原因
    if (!vision::Flow::validate(f, nullptr, &strWhy)) {  // 20261031 ZJH 结构自检不过，比如成了环
        return fail(pErr, QCoreApplication::translate("AsmSlots", "挂卡槽之后流程不合法：%1").arg(strWhy));  // 20261031 ZJH 拒绝并说明，原流程不动
    }
    *pFlow = f;    // 20261011 ZJH 落回
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 按卡槽表对齐装配工位的全部位置工位与记录工位：先在工位副本上全算好，全成才落回
bool syncSlotStations(vision::Solution* pSol, const QString& strAsm, const AssemblyDef& def, AsmSlotChange* pChange, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmSlots", "没有方案"));   // 20261011 ZJH 防御
    QVector<vision::StationDef> vecWork = pSol->stations;   // 20261011 ZJH 工位副本：全部算好再落回
    AsmSlotChange chg;   // 20261011 ZJH 改动记录
    // 20261011 ZJH 按名字在副本里找工位
    auto findStation = [&vecWork](const QString& strName) -> vision::StationDef* {
        for (vision::StationDef& st : vecWork) {  // 20261031 ZJH 在副本里逐个比名字
            if (st.strName == strName) return &st;  // 20261031 ZJH 找到就交回它的地址
        }
        return nullptr;  // 20261031 ZJH 找不到
    };
    // 20261011 ZJH 是不是本装配工位的记录工位
    auto ownedRecord = [&strAsm](const vision::StationDef& st) { return st.extra.value(QLatin1String(kRecordOwnerKey)).toString() == strAsm; };
    // 20261011 ZJH 评审 I2 修正：卡槽节点的「种子」——本装配工位各挂载处（位置工位、记录工位）里现有的卡槽节点。
    // 挂法改了、节点要搬到另一个挂载处时，参数、启用照搬过去（两处是同一台相机、同一帧、同一个 Mark 位姿，ROI 可以原样用）
    QHash<QString, vision::FlowNode> mapSeeds;   // 20261011 ZJH 卡槽名 → 现有节点
    auto collectSeeds = [&mapSeeds](const vision::StationDef& st) {                     // 20261031 ZJH 收集一个工位里的卡槽节点当种子
        for (const vision::FlowNode& n : st.flow.nodes) {  // 20261031 ZJH 逐个节点看标记
            const QString strTag = tagOf(n);   // 20261011 ZJH 标记
            if (!strTag.isEmpty() && strTag != kFixedTag) mapSeeds.insert(strTag, n);   // 20261011 ZJH 只收卡槽节点（固定节点按生成的写）
        }
    };
    for (const AsmPosition& p : def.vecPositions) {  // 20261031 ZJH 先收各位置工位里的
        if (const vision::StationDef* pSt = findStation(p.strStation)) collectSeeds(*pSt);  // 20261031 ZJH 位置工位在才收
    }
    for (const vision::StationDef& st : vecWork) {   // 20261031 ZJH 再收本装配工位的记录工位里的
        if (ownedRecord(st)) collectSeeds(st);       // 20261031 ZJH 只收自己的记录工位
    }
    // 20261011 ZJH ① 位置工位：挂影响回复的卡槽（只记录的在记录工位里，T10）
    for (const AsmPosition& p : def.vecPositions) {
        vision::StationDef* pSt = findStation(p.strStation);   // 20261011 ZJH 这个位置的位置工位
        if (!pSt) return fail(pErr, QCoreApplication::translate("AsmSlots", "位置工位「%1」不在方案里").arg(p.strStation));  // 20261031 ZJH 位置工位不在方案里
        const QByteArray before = flowBytes(pSt->flow);        // 20261011 ZJH 改前
        QString strWhy;                                        // 20261011 ZJH 挂不上的原因
        if (!mountSlots(&pSt->flow, p.strMarkNode, slotsAt(def, p.strName, AsmSlotMode::Affect), &strWhy, &mapSeeds)) {  // 20261031 ZJH 挂影响回复的卡槽，种子用于搬家时保住参数
            return fail(pErr, QCoreApplication::translate("AsmSlots", "位置工位「%1」：%2").arg(p.strStation, strWhy));         // 20261031 ZJH 挂不上：点名位置工位与原因
        }
        if (flowBytes(pSt->flow) != before) chg.lstMounted << p.strStation;   // 20261011 ZJH 卡槽区变了
    }
    // 20261011 ZJH ② 记录工位按「它跟的位置工位」认（评审 C1 修正：原来按「<装配>·<位置名>·记录」认，位置改名时记录工位被删重建、
    // 互换名字时两个记录工位互相串——相机、定位参数改成另一个位置的，卡槽参数却还是原来的）
    QHash<QString, QString> mapRecOf;   // 20261011 ZJH 位置工位 → 现有记录工位名
    // 20261031 ZJH 扫现有记录工位，认出各自跟的位置工位
    for (const vision::StationDef& st : vecWork) {
        if (!ownedRecord(st)) continue;  // 20261031 ZJH 不是本装配工位的记录工位
        QString strFor = st.extra.value(QLatin1String(kRecordForKey)).toString();   // 20261011 ZJH 它跟的位置工位
        // 20261011 ZJH 早先建的没记：按它记的位置名在当前定义里换算一次（之后会补上这个键）
        if (strFor.isEmpty()) {
            const AsmPosition* pPos = def.positionNamed(st.extra.value(QLatin1String(kRecordPositionKey)).toString());  // 20261031 ZJH 按记的位置名在当前定义里找位置
            if (pPos) strFor = pPos->strStation;  // 20261031 ZJH 找到就用它的位置工位
        }
        if (!strFor.isEmpty() && !mapRecOf.contains(strFor)) mapRecOf.insert(strFor, st.strName);                       // 20261031 ZJH 同一个位置工位只认第一个
    }
    // 20261011 ZJH 计划：每个有只记录卡槽的位置一个记录工位——最终名、现有的是谁、改前的字节
    struct RecPlan {
        AsmPosition      pos;       // 位置
        QVector<AsmSlot> vecRec;    // 它的只记录卡槽
        QString          strFinal;  // 最终名「<装配>·<位置名>·记录」
        QString          strCur;    // 现有记录工位此刻的名字（空 = 要新建）
        QByteArray       before;    // 现有的改前字节（判变没变）
        bool             bTmp = false;   // 正顶着临时名（改名第一步换上的）
    };
    QVector<RecPlan> vecPlan;   // 20261011 ZJH 计划
    QSet<QString> setKeep;      // 20261011 ZJH 留下的现有记录工位（原名）
    // 20261031 ZJH 逐个位置定计划
    for (const AsmPosition& p : def.vecPositions) {
        const QVector<AsmSlot> vecRec = slotsAt(def, p.strName, AsmSlotMode::Record);   // 20261011 ZJH 这个位置的只记录卡槽
        if (vecRec.isEmpty()) continue;                                                 // 20261011 ZJH 没有：不要记录工位
        RecPlan plan{p, vecRec, recordStationName(strAsm, p.strName), mapRecOf.value(p.strStation), QByteArray(), false};  // 20261031 ZJH 计划：位置、只记录卡槽、最终名、现有名
        if (!plan.strCur.isEmpty()) {  // 20261031 ZJH 已有记录工位：留下并记改前字节
            setKeep.insert(plan.strCur);  // 20261031 ZJH 记为留下
            plan.before = stationBytes(*findStation(plan.strCur));  // 20261031 ZJH 改前的字节
        }
        vecPlan << plan;                  // 20261031 ZJH 加进计划
    }
    // 20261011 ZJH ②a 删：本装配工位的、不再要的记录工位（先删，腾出名字——别的位置改名后可能正要用这个名字）
    for (qsizetype i = vecWork.size() - 1; i >= 0; --i) {
        const vision::StationDef& st = vecWork.at(i);   // 20261011 ZJH 第 i 个工位
        if (ownedRecord(st) && !setKeep.contains(st.strName)) {  // 20261031 ZJH 本装配工位的、不再要的记录工位
            chg.lstRemoved.prepend(st.strName);   // 20261011 ZJH 记下（保持方案里的顺序）
            vecWork.removeAt(i);                  // 20261031 ZJH 从副本里删掉
        }
    }
    // 20261011 ZJH ②b 最终名被别的工位（不是本装配工位的记录工位）占着：不顶掉它
    for (const RecPlan& plan : vecPlan) {
        const vision::StationDef* pOther = findStation(plan.strFinal);  // 20261031 ZJH 最终名现在被谁占着
        if (pOther && !ownedRecord(*pOther)) {  // 20261031 ZJH 占着的不是本装配工位的记录工位
            return fail(pErr, QCoreApplication::translate("AsmSlots", "记录工位名「%1」已是方案里的别的工位，位置「%2」的只记录卡槽挂不进去").arg(plan.strFinal, plan.pos.strName));  // 20261031 ZJH 拒绝并点名，不顶掉别人的工位
        }
    }
    // 20261011 ZJH ②c 改名分两步：先都换成临时名、再换成最终名（两个位置互换名字时，两个记录工位不撞名）
    int nTmp = 0;   // 20261011 ZJH 临时名序号
    for (RecPlan& plan : vecPlan) {  // 20261031 ZJH 第一步：要改名的先换临时名
        if (plan.strCur.isEmpty() || plan.strCur == plan.strFinal) continue;   // 20261011 ZJH 新建 / 不用改名
        vision::StationDef* pSt = findStation(plan.strCur);                    // 20261031 ZJH 现有的记录工位
        // 20261011 ZJH 临时名：控制字符开头，撞不上任何真工位名。别写成字面量 "\x01asm…"——\x 会把后面的十六进制字母 a 一起吞掉（变成 0x1A）
        const QString strTmp = QChar(0x01) + QStringLiteral("asm-record-%1").arg(nTmp++);   // i18n: skip（只在这一步里用的临时名）
        pSt->strName = strTmp;  // 20261031 ZJH 换上临时名
        plan.strCur = strTmp;   // 20261031 ZJH 计划里跟着改
        plan.bTmp = true;   // 20261011 ZJH 第二步按这个认（不靠名字前缀）
    }
    for (RecPlan& plan : vecPlan) {  // 20261031 ZJH 第二步：临时名换成最终名
        if (!plan.bTmp) continue;   // 20261011 ZJH 没改名的
        findStation(plan.strCur)->strName = plan.strFinal;  // 20261031 ZJH 改成最终名
        plan.strCur = plan.strFinal;                        // 20261031 ZJH 计划里跟着改
        plan.bTmp = false;          // 20261031 ZJH 改名完成
    }
    // 20261011 ZJH ②d 建 / 对齐：相机跟位置、定位节点抄位置工位的、卡槽区对齐
    for (RecPlan& plan : vecPlan) {
        const AsmPosition& p = plan.pos;                                                // 20261011 ZJH 位置
        const vision::StationDef* pPos = findStation(p.strStation);                     // 20261011 ZJH 位置工位（上面已确认在）
        const vision::FlowNode* pMark = pPos ? pPos->flow.node(p.strMarkNode) : nullptr;   // 20261011 ZJH 它的定位节点
        if (!pMark) {  // 20261031 ZJH 位置工位里没有定位节点
            return fail(pErr, QCoreApplication::translate("AsmSlots", "位置工位「%1」里没有定位节点「%2」，记录工位抄不了定位参数").arg(p.strStation, p.strMarkNode));  // 20261031 ZJH 拒绝并点名
        }
        const vision::FlowNode markCopy = *pMark;   // 20261011 ZJH 拷一份（下面可能往 vecWork 里追加，指针会失效）
        vision::StationDef* pRec = plan.strCur.isEmpty() ? nullptr : findStation(plan.strCur);   // 20261011 ZJH 现有的记录工位
        if (!pRec) {  // 20261031 ZJH 还没有记录工位：新建
            vecWork.push_back(makeRecordStation(plan.strFinal, p.strCamera, strAsm, p.strName, p.strStation, markCopy));   // 20261011 ZJH 新建
            pRec = &vecWork.last();             // 20261031 ZJH 指向刚建的
            applySyncTrigger(pRec, def.sync);   // 20261013 ZJH Q10a-T4 与位置工位同一台相机：触发方式一致
            chg.lstAdded << plan.strFinal;      // 20261031 ZJH 记为新建
        } else {  // 20261031 ZJH 已有：对齐相机、归属与定位节点
            applySyncTrigger(pRec, def.sync);   // 20261013 ZJH Q10a-T4 同上（相机同步改了跟着换）
            pRec->lstCameras = QStringList{p.strCamera};                                   // 20261011 ZJH 相机跟位置
            pRec->extra.insert(QLatin1String(kRecordPositionKey), p.strName);              // 20261011 ZJH 跟的位置名
            pRec->extra.insert(QLatin1String(kRecordForKey), p.strStation);                // 20261011 ZJH 跟的位置工位（身份）
            vision::FlowNode* pRecMark = pRec->flow.node(markCopy.strName);                // 20261011 ZJH 记录工位里的定位节点
            if (!pRecMark || isSlotAreaNode(*pRecMark)) {  // 20261031 ZJH 记录工位里的定位节点没了或被卡槽区占了名
                return fail(pErr, QCoreApplication::translate("AsmSlots", "记录工位「%1」里没有定位节点「%2」（被删了？删掉这个记录工位再改一次卡槽即可重建）")  // 20261031 ZJH 拒绝并提示重建办法
                                      .arg(plan.strFinal, markCopy.strName));
            }
            pRecMark->strType = markCopy.strType;   // 20261011 ZJH 抄类型与参数（位置工位里重训了模板、调了参数都跟过来）
            pRecMark->params = markCopy.params;     // 20261031 ZJH 抄定位参数
        }
        QString strWhy;   // 20261011 ZJH 挂不上的原因
        if (!mountSlots(&pRec->flow, markCopy.strName, plan.vecRec, &strWhy, &mapSeeds)) {                   // 20261031 ZJH 把只记录的卡槽挂进记录工位
            return fail(pErr, QCoreApplication::translate("AsmSlots", "记录工位「%1」：%2").arg(plan.strFinal, strWhy));  // 20261031 ZJH 挂不上：点名记录工位与原因
        }
        if (!plan.before.isEmpty() && stationBytes(*pRec) != plan.before) chg.lstMounted << plan.strFinal;   // 20261011 ZJH 已有的变了（含改名）
    }
    pSol->stations = vecWork;   // 20261011 ZJH 全成：落回方案
    if (pChange) *pChange = chg;  // 20261031 ZJH 交回改动记录
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 改卡槽表的完整一步：只换卡槽表、校验、对齐工位、写回、置脏、记审计
bool applySlotTable(vision::Solution* pSol, const QString& strAsm, const QVector<AsmSlot>& vecSlots, AsmSlotChange* pChange, QString* pErr) {
    if (!pSol) return fail(pErr, QCoreApplication::translate("AsmSlots", "没有方案"));   // 20261011 ZJH 防御
    const vision::StationDef* pAsm = pSol->station(strAsm);   // 20261011 ZJH 装配工位
    if (!pAsm) return fail(pErr, QCoreApplication::translate("AsmSlots", "方案里没有工位「%1」").arg(strAsm));  // 20261031 ZJH 不在方案里
    AssemblyDef def;   // 20261011 ZJH 方案现行那份（别的字段一律以它为准）
    if (!assemblyDefOf(*pAsm, &def, pErr)) return false;   // 20261011 ZJH 不是装配工位 / 读不出
    const AssemblyDef defBefore = def;   // 20261011 ZJH 改前（审计、判断变没变）
    def.vecSlots = vecSlots;             // 20261011 ZJH 只换卡槽表
    if (!def.validate(pErr)) return false;   // 20261011 ZJH 卡槽不合法：方案不动
    AsmSlotChange chg;   // 20261011 ZJH 改动
    if (!syncSlotStations(pSol, strAsm, def, &chg, pErr)) return false;   // 20261011 ZJH 挂不上：方案不动（同步是先算后落）
    if (pChange) *pChange = chg;                    // 20261031 ZJH 交回改动记录
    // 20261011 ZJH 什么都没变（同一份卡槽表、位置工位与记录工位本来就对齐）：不置脏、不记审计
    if (defBefore.toJson() == def.toJson() && chg.lstMounted.isEmpty() && chg.lstAdded.isEmpty() && chg.lstRemoved.isEmpty()) return true;
    storeAssemblyDef(pSol->station(strAsm), def);   // 20261011 ZJH 写回定义（上面换过 stations，指针重取）
    pSol->markDirty();                              // 20261011 ZJH 方案改过
    foundation::Audit::record(QStringLiteral("卡槽表/%1").arg(strAsm), slotTableText(defBefore), slotTableText(def));   // i18n: skip（审计照旧中文）
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 判断工位是不是某个装配工位的位置工位或记录工位，是就交回它不许删的图像源与定位节点名
bool assemblyPartStation(const vision::Solution& sol, const QString& strStation, QStringList* pFixedNodes) {
    // 20261011 ZJH 逐个装配工位看：位置表里哪个位置的位置工位 / 记录工位是它
    for (const vision::StationDef& st : sol.stations) {
        if (!vision::isAssemblyStation(st)) continue;   // 20261011 ZJH 普通工位
        AssemblyDef def;  // 20261031 ZJH 这个装配工位的定义
        if (!assemblyDefOf(st, &def, nullptr)) continue;   // 20261011 ZJH 读不出：不认
        for (const AsmPosition& p : def.vecPositions) {    // 20261031 ZJH 逐个拍照位置比对
            if (p.strStation != strStation && recordStationName(st.strName, p.strName) != strStation) continue;  // 20261031 ZJH 既不是它的位置工位也不是它的记录工位
            if (pFixedNodes) *pFixedNodes = QStringList{slotnode::kImage, p.strMarkNode};   // 20261011 ZJH 图像源、定位节点
            return true;   // 20261011 ZJH 是
        }
    }
    return false;   // 20261011 ZJH 不是
}

}   // namespace quartz::assembly
