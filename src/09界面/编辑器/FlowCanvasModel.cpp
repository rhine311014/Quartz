#include "FlowCanvasModel.h"
#include "NodeRefs.h"   // 20260925 ZJH B2：改名同步引用

#include "ImageBinding.h"   // 20260918 ZJH P1「连线即数据」：连线成功后把下游的 imageFrom 绑到上游
#include <QJsonArray>   // 20260907 ZJH 终审 I2 的 stripPos() 要遍历 "nodes" 数组，头文件只带了 QJsonObject
#include <QMap>
#include <algorithm>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::ui {

namespace {
const QString kImageFromKey = QStringLiteral("imageFrom");   // 20260926 ZJH D1-A1：画布唯一会写已有节点的参数键
}

// 20260922 ZJH 见头文件。三句话说完，但每一句都对应一个真会出事的情形
bool shouldReloadFlow(const QString& strShown, const QString& strTarget, bool bForce) {
    if (bForce) return true;                  // 方案换过 / 刚应用过拓扑：工位名一样也得重读，底下的流程已经不是那份了
    if (strShown != strTarget) return true;   // 换工位：不重装就会对着别的工位的流程调参
    return false;                             // 同一个工位、数据没变：**不动**。这一条护着用户没应用的草稿与撤销栈
}

FlowSyncDecision decideFlowSync(bool bSetupMode, bool bForce, bool bPending, const QString& strShown, const QString& strTarget) {
    FlowSyncDecision d;
    if (!bSetupMode) {
        // 20260925 ZJH 生产态：编辑区不在屏上，什么都不做——但强制要求要**记账**，不能吞掉
        d.bPendingAfter = bPending || bForce;
        return d;
    }
    const bool bForceNow = bForce || bPending;   // 调机态：连同欠着的那次一起兑现
    if (!shouldReloadFlow(strShown, strTarget, bForceNow)) {
        d.bPendingAfter = false;                  // 走到这里时 bForceNow 必为假，本来就不欠
        return d;
    }
    d.action = bForceNow ? FlowSyncAction::ForceReload : FlowSyncAction::Open;
    d.bPendingAfter = false;
    return d;
}

namespace {

// 20260907 ZJH connect() 成环时定位高亮节点用：不解析 Flow::topoOrder 失败时 pErr 里那句给人看的中文提示
// （那是文案，不是稳定的数据接口），也不能用"节点总数减去 topoOrder 的返回值"去反推——topoOrder 一旦成环
// 就直接返回空列表（Flow::topoOrder 的成环分支），减出来恒等于全部节点，图里若还有节点既不在环上、也不是环的下游，
// 这个算法会把它们也错误地标红。这里自己独立复刻一遍 Kahn 剪枝：反复摘掉入度为 0 的节点及其出边，
// 摘不掉、最后仍然大于 0 的入度就是环上及其下游——与 topoOrder 内部算法同源但各自独立计算，互不依赖
QStringList kahnRemainder(const vision::Flow& flow) {
    QMap<QString, int> mapIndegree;          // 每个节点当前剩余入度，初始为 0
    QMap<QString, QStringList> mapSucc;      // 每个节点的直接后继列表，用于剥离节点时联动递减后继的入度
    for (const vision::FlowNode& n : flow.nodes) {
        mapIndegree[n.strName] = 0;          // 20260907 ZJH 先把所有节点登记进表，哪怕暂时没有边指向它
        mapSucc[n.strName] = QStringList();
    }
    for (const vision::FlowEdge& e : flow.edges) {
        if (!mapIndegree.contains(e.strFrom) || !mapIndegree.contains(e.strTo)) continue;   // 20260907 ZJH 悬空边不是本函数职责，跳过
        ++mapIndegree[e.strTo];              // 每条边给终点的入度加一
        mapSucc[e.strFrom] << e.strTo;
    }
    QStringList lstReady;                    // 20260907 ZJH 兼当 BFS 队列：用下标当读指针往后扫，新解锁的节点直接追加到末尾
    for (auto it = mapIndegree.constBegin(); it != mapIndegree.constEnd(); ++it) {
        if (it.value() == 0) lstReady << it.key();   // 入度为 0：暂时没有未处理的前驱，可以第一批摘掉
    }
    for (int i = 0; i < lstReady.size(); ++i) {       // 20260907 ZJH lstReady 会在循环体内被追加元素，size() 每次都重新求值
        for (const QString& strNext : mapSucc.value(lstReady[i])) {
            if (--mapIndegree[strNext] == 0) lstReady << strNext;   // 这个后继的最后一个前驱也被摘掉了，轮到它入队
        }
    }
    QStringList lstRemain;                   // 摘不掉的节点：入度终值仍然 > 0，说明它在环上或者只能靠环上节点喂给它入边
    for (auto it = mapIndegree.constBegin(); it != mapIndegree.constEnd(); ++it) {
        if (it.value() > 0) lstRemain << it.key();
    }
    return lstRemain;
}

// 20260907 ZJH 终审 I2：把一份 Flow::toJson() 的结果去掉每个节点的坐标。坐标不参与运行，仅位置不同的草稿
// 不该触发停机重建。键名 "pos" 与 Flow.cpp 的 kPos 常量一致（Flow::toJson 把 x/y 包成这个子对象）；这里
// 不 include Flow.cpp 的匿名常量，就地写字面量，改键名时两处一起改——两边紧邻同一份序列化格式，比引入一个
// 跨文件的公开常量更不容易长歪
QJsonObject stripPos(QJsonObject o) {
    QJsonArray arr = o.value(QStringLiteral("nodes")).toArray();
    for (qsizetype i = 0; i < arr.size(); ++i) {
        QJsonObject n = arr[i].toObject();
        n.remove(QStringLiteral("pos"));   // 只摘坐标，节点的 name/type/params/未知键一律保留参与比较
        arr[i] = n;
    }
    o.insert(QStringLiteral("nodes"), arr);   // 覆盖回去；edges 与 flow 级别的未知键原样参与比较
    return o;
}

// 20260927 ZJH ② 复查 C3/C10：比脏之前把「显式写成规格缺省值的引用键」摘掉，与「没写」算同一个。
// 按有效值改名会把稀疏节点的 imageFrom 写成显式键；改名再**手工改回**原名（不是撤销）时它变成显式的「图像源.image」，
// 与基线里「没写」运行语义完全相同，原先却让草稿一直算脏、点应用白白停线重建一次。
// 只动引用槽（运行期缺键即取规格缺省，effectiveRefValue 同口径），其它参数原样参与比较；没有注册表时不摘
QJsonObject dropDefaultRefKeys(QJsonObject o, const vision::ToolRegistry* pRegistry) {
    if (!pRegistry) return o;   // 测试里不带注册表的模型：照旧逐字比
    QJsonArray arr = o.value(QStringLiteral("nodes")).toArray();
    for (qsizetype i = 0; i < arr.size(); ++i) {
        QJsonObject n = arr[i].toObject();
        const QString strType = n.value(QStringLiteral("type")).toString();
        QJsonObject params = n.value(QStringLiteral("params")).toObject();
        const QVector<abi::ParamSpec> vecSpecs = pRegistry->paramSpecs(strType);   // 类型未登记时为空：什么都不摘
        for (const vision::NodeRefSlot& slot : vision::refSlotsFor(strType)) {
            if (!params.contains(slot.strKey)) continue;   // 本来就没写
            for (const abi::ParamSpec& spec : vecSpecs) {
                // 显式值与规格缺省逐字相等才摘（去空白、空串算缺省这类宽松口径不在这里用：比脏宁可多算一次）
                if (spec.strKey == slot.strKey && params.value(slot.strKey).toVariant() == spec.varDefault) params.remove(slot.strKey);
            }
        }
        n.insert(QStringLiteral("params"), params);
        arr[i] = n;
    }
    o.insert(QStringLiteral("nodes"), arr);
    return o;
}

}   // namespace

void FlowCanvasModel::load(const vision::Flow& flow, const vision::ToolRegistry& registry) {
    m_flow = flow;          // 20260907 ZJH 值拷贝：编辑器改的是这一份草稿，不会牵动调用方传进来的原始 Flow
    m_pRegistry = &registry;   // 20260907 ZJH 不持有所有权，只借用来查 paramSpecs()/has()，调用方须保证其生命周期覆盖本对象
    // 20260907 ZJH 判断"所有节点都没坐标"：节点数 < 2 时直接判 false（摆不出"层"的概念，没有自动布局的必要），
    // 否则默认成立，只要发现任意一个节点坐标不是 (0,0) 就推翻它——旧方案里哪怕只有一个节点手动摆过位置，
    // 也不该覆盖用户已经排过的布局
    bool bAllZero = m_flow.nodes.size() >= 2;
    for (const vision::FlowNode& n : m_flow.nodes) {
        if (n.dPosX != 0.0 || n.dPosY != 0.0) { bAllZero = false; break; }
    }
    if (bAllZero) autoLayout();   // 20260907 ZJH 自动分层：让初次导入的旧方案不会在画布上全部叠在原点
    m_baseline = m_flow.toJson();   // 20260907 ZJH 布局落定之后才记基线：自动布局产生的坐标变化属于"载入整理"，不算用户已经改过草稿
    m_mapLiveToCur.clear();         // 20260925 ZJH B2：刚从方案装进来，名字一一对应
    m_setBaseNames.clear();         // 20260925 ZJH P3 复查 R7：方案里有的节点名
    for (const vision::FlowNode& n : m_flow.nodes) m_setBaseNames.insert(n.strName);
    ++m_nAppliedGen;                // 20260926 ZJH P3 复查 R13：新基线，之前拍下的映射作废
    m_setImagePending.clear();      // 20260926 ZJH D1-A1：刚从方案装进来，没有画布待应用的绑定
    // 20260914 ZJH M1-T7：旧命令引用的节点名已经不属于这份草稿，整栈作废。
    // 20261025 ZJH P2-b：只清自己那一份——用方案会话的栈时不清（换工位、重铺都留着；撤哪一步会话先切回那个工位）
    if (usesOwnUndoStack()) m_ownUndo.clear();
}

const vision::Flow& FlowCanvasModel::flow() const {
    return m_flow;   // 20260907 ZJH 只读引用：场景层拿它渲染节点/连线，不经由本类不能改内容
}

QString FlowCanvasModel::liveNameOf(const QString& strCur) const {
    for (auto it = m_mapLiveToCur.constBegin(); it != m_mapLiveToCur.constEnd(); ++it) {
        if (it.value() == strCur) return it.key();   // 改过名的：方案里叫旧名
    }
    // 20260925 ZJH 这个名字是某个方案节点改走之前的名字：草稿里现在叫这个名的是后来新加的节点，方案里没有它
    if (m_mapLiveToCur.contains(strCur)) return QString();
    return strCur;   // 没改过名：方案里同名
}

QString FlowCanvasModel::curNameOf(const QString& strLive) const {
    return m_mapLiveToCur.value(strLive, strLive);
}

QString FlowCanvasModel::liveTargetOf(const QString& strCur, const vision::Flow& liveFlow, bool* pbNameTaken) const {
    if (pbNameTaken) *pbNameTaken = false;
    const vision::FlowNode* pCur = m_flow.node(strCur);
    if (!pCur) return QString();   // 草稿里没有这个节点：无从对应（调用方传错名字，安静地给空）
    // 20260926 ZJH 先按映射换成方案名，再核类型：同名删掉重拖成别的算子，方案那个是旧类型的另一个节点
    const QString strLive = liveNameOf(strCur);
    const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : liveFlow.node(strLive);
    if (pLive && pLive->strType == pCur->strType) return strLive;
    // 20260926 ZJH 没有对应节点：告诉调用方方案里是不是正有**别的**节点叫这个名字（新节点占了改走的旧名 / 换了类型）
    if (pbNameTaken) *pbNameTaken = liveFlow.node(strCur) != nullptr;
    return QString();
}

QHash<QString, QString> FlowCanvasModel::liveMappingsOf(const QString& strCur) const {
    QHash<QString, QString> map;
    for (auto it = m_mapLiveToCur.constBegin(); it != m_mapLiveToCur.constEnd(); ++it) {
        if (it.value() == strCur) map.insert(it.key(), it.value());
    }
    return map;
}

void FlowCanvasModel::restoreLiveMappings(const QHash<QString, QString>& map, int nAppliedGen) {
    if (nAppliedGen != m_nAppliedGen) return;   // 20260926 ZJH P3 复查 R13：拍照之后装载 / 应用过，条目指的已不是同一个方案节点
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        if (m_flow.node(it.value())) m_mapLiveToCur.insert(it.key(), it.value());   // 值指的节点得真在草稿里（撤销删除之后它在）
    }
}

vision::Flow FlowCanvasModel::flowForApply(const vision::Flow& liveFlow) const {
    vision::Flow merged = m_flow;   // 20260908 ZJH 拓扑、边、坐标全部以草稿为准
    for (vision::FlowNode& node : merged.nodes) {
        const QVariant varDraftImage = node.params.value(kImageFromKey);   // 20260926 ZJH D1-A1：下面换成方案参数之前先留一份草稿的输入图键
        // 20260925 ZJH B2：按**方案里的名字**找（改过名的节点原先按新名字找不到，退回装载时的草稿参数——装载之后改的全丢）
        const QString strLive = liveNameOf(node.strName);
        const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : liveFlow.node(strLive);
        // 20260908 ZJH 只有"方案里存在且类型相同"的节点才拿方案的参数：类型变了（草稿里删掉重拖成别的算子）
        // 硬套旧类型的参数会让 validate 报未知键或把错的值灌进新算子；新节点方案里没有，保留规格缺省
        if (pLive && pLive->strType == node.strType) {
            node.params = pLive->params;
            // 20260926 ZJH D1-P1：extra 也以方案为准。画布从不写已有节点的 extra（启用是单独的 bEnabled，下面仍按草稿），
            // 方案这边却有两个绕过草稿的写入口：面板改参时 setParam 撤掉「本配方尚未设定」标记、节点设置窗口「输出」页的
            // setNodeExtra(outputs)。整份用草稿 extra，每次应用都把它们盖回装载时的样子——标记复活后存配方跳过这个节点
            node.extra = pLive->extra;
            // 20260925 ZJH B2：方案里的参数写的是方案里的名字；本草稿里改过名的，引用一并换成新名。
            // 草稿自己的参数（新节点）改名那一刻就已经改写过了，这里不再碰它
            // 20260927 ZJH ②：按**有效值**换名（带注册表）——方案里没写 imageFrom 的节点靠缺省「图像源.image」在跑，
            // 草稿里把「图像源」改了名，原先它们一个都换不到，应用后全体悬空
            if (!m_mapLiveToCur.isEmpty()) vision::rewriteNodeRefs(node.strType, node.params, m_mapLiveToCur, m_pRegistry);
            // 20260926 ZJH D1-A1：画布登记了「待应用」的输入图绑定（连线自动绑定 / 删中间节点后回绑），用草稿里那一个键盖上去——
            // 原先整份取方案参数，在「图像源 → 找圆」中间插「预处理」再应用，找圆仍读 图像源.image，预处理白跑、不报错。
            // 只盖这一个键：其余参数照旧以方案为准。草稿里值是草稿名空间的（改名时 rewriteNodeRefs 已同步），不再换名。
            // 20261024 ZJH P2-a5（评审重要 2）：绑定是连线，连线归方案——**不撤**「尚未设定」标记（原先撤：绑定进不了配方。
            // 现在连线随流程文件存下、所有配方共用，配方照旧跳过这个没人审过参数值的节点）
            if (m_setImagePending.contains(node.strName) && varDraftImage.isValid()) {
                node.params.set(kImageFromKey, varDraftImage);
                node.extra.remove(QLatin1String(vision::kConnResetKey));   // 20261024 ZJH 评审第二轮重要 2：接了线，流程这份连线有人定过
            }
        }
        // 20260918 ZJH 用户 09-18 节点勾选：**启用标志以草稿为准**，不从方案回读。它与参数是两类东西——
        // 参数在属性面板改、直接写进方案（所以上面那句要从方案取回来）；勾选框只长在画布上、只改草稿，
        // 从方案回读会把用户刚勾掉的节点又变回启用，勾了个寂寞
    }
    return merged;
}

bool FlowCanvasModel::dirty() const {
    // 20260907 ZJH toJson() 深比较：节点/边/参数/坐标全部序列化成 JSON 再逐字段比对，任何一处不同都算脏
    // （已核实 Flow::toJson 把 dPosX/dPosY 写进了 "pos" 字段，moveNode 单独改坐标也会被这里捕捉到）
    // 20260927 ZJH ② 复查 C3/C10：两侧都摘掉「显式缺省的引用键」再比（见 dropDefaultRefKeys）
    return dropDefaultRefKeys(m_flow.toJson(), m_pRegistry) != dropDefaultRefKeys(m_baseline, m_pRegistry);
}

bool FlowCanvasModel::structureDirty() const {
    // 20260907 ZJH 终审 I2：两侧都过一遍 stripPos 再比——基线那一侧也要抠，否则"基线带坐标、当前不带"必然
    // 恒不相等。语义上 structureDirty() 为真必然 dirty() 也为真（结构变了 JSON 一定变），反之不成立：
    // 只 moveNode 过的草稿 dirty() 真、structureDirty() 假，这正是本函数存在的意义
    // 20261011 ZJH Q2d：群组也摘掉——只改群组不算结构变（不停线重建），同步走版面那条路（Solution::replaceLayout 连群组一起抄）
    QJsonObject cur = stripPos(dropDefaultRefKeys(m_flow.toJson(), m_pRegistry));
    QJsonObject base = stripPos(dropDefaultRefKeys(m_baseline, m_pRegistry));
    cur.remove(QLatin1String(vision::kGroupsKey));
    base.remove(QLatin1String(vision::kGroupsKey));
    return cur != base;   // 20260927 ZJH ② 复查 C3/C10
}

void FlowCanvasModel::markApplied() {
    m_baseline = m_flow.toJson();   // 20260907 ZJH 应用成功后把当前草稿设为新基线，dirty() 从这一刻起重新从"干净"算起
    m_mapLiveToCur.clear();         // 20260925 ZJH B2：方案里的名字从此就是草稿里的名字
    m_setBaseNames.clear();         // 20260925 ZJH P3 复查 R7：应用之后方案里有的就是草稿里现有的这些
    for (const vision::FlowNode& n : m_flow.nodes) m_setBaseNames.insert(n.strName);
    ++m_nAppliedGen;                // 20260926 ZJH P3 复查 R13：新基线，之前拍下的映射作废
    m_setImagePending.clear();      // 20260926 ZJH D1-A1：方案里已经是合并结果（登记的绑定已写进去），不再是「待应用」
}

FlowCanvasModel::SyncKind FlowCanvasModel::syncKind() const {
    // 20261004 ZJH 结构优先：结构变了（或登记的输入图绑定与方案不同）就整份替换——哪怕同时还挪了位置，
    // replaceFlow 会把坐标一并带进去，不必再分两步
    const vision::Flow* pLive = liveFlow();                                  // 当前工位的方案流程（没注入时为空）
    const bool bPendingLive = pLive && pendingDiffersFromLive(*pLive);       // 画布连线登记的绑定还没进方案
    if (structureDirty() || bPendingLive) return SyncKind::Structure;       // 结构变了：整份替换、运行要跟上
    if (dirty()) return SyncKind::Layout;                                    // 只有坐标不同：只写坐标
    return SyncKind::None;                                                   // 与方案一致：什么都不用做
}

QString FlowCanvasModel::addNode(const QString& strType, const QString& strDisplay, double dX, double dY) {
    QString strName = strDisplay;   // 20260907 ZJH 先假设显示名可以直接当节点名用
    // 20260907 ZJH 去重命名：从 2 开始试 "strDisplay 2"、"strDisplay 3"……直到 m_flow 里找不到同名节点为止；
    // node() 返回空指针即为空位，循环条件本身就是"还占用着"，找到空位就退出、不递增 nSuffix
    // 20261011 ZJH Q2d 评审 B-I4：群组名也算占用（工具流程按名字认方框；撞了名，群组会被当坏条目静默解散）——插入与粘贴都走这里
    const QVector<vision::FlowGroup> vecGroups = vision::flowGroups(m_flow);
    const auto fnTaken = [this, &vecGroups](const QString& strCand) {
        if (m_flow.node(strCand) != nullptr) return true;   // 20261011 ZJH 节点占着
        for (const vision::FlowGroup& g : vecGroups) {
            if (g.strName == strCand) return true;           // 20261011 ZJH 群组占着
        }
        return false;
    };
    for (int nSuffix = 2; fnTaken(strName); ++nSuffix) {
        strName = QStringLiteral("%1 %2").arg(strDisplay).arg(nSuffix);
    }
    vision::FlowNode node;   // 20260907 ZJH 待插入的新节点，字段逐个填齐再一次性 push_back
    node.strName = strName;   // 去重后的真实节点名，也是返回值
    node.strType = strType;   // 算子类型名，决定后面去哪张 paramSpecs 表要缺省值
    node.dPosX = dX;          // 画布上放下时的落点坐标，直接使用调用方传入值，不做任何吸附/取整
    node.dPosY = dY;
    // 20260907 ZJH 参数缺省值：只有 load() 真正传过注册表才会走这条路径；m_pRegistry 理论上不会是空
    // （构造后必然先 load() 才能 addNode()），这里判空只是防御，避免脱离正常调用顺序时的空指针解引用
    if (m_pRegistry) {
        for (const abi::ParamSpec& spec : m_pRegistry->paramSpecs(strType)) {
            if (spec.type == abi::ParamType::Button) continue;   // Button 是界面上一个可点的动作，不是参数值，不进 ParamSet
            node.params.set(spec.strKey, spec.varDefault);       // 其余类型：键+规格缺省值原样写入，等价于"刚拖入还没改过任何参数"
        }
    }
    m_flow.nodes.push_back(node);   // 20260907 ZJH 追加到草稿末尾，节点原有的相对顺序不受影响
    return strName;                 // 20260907 ZJH 返回去重后的真实名字：调用方（画布）用它给图形项贴标签、后续按名字索引这个节点
}

bool FlowCanvasModel::removeNode(const QString& strName) {
    int nIdx = -1;   // 20260907 ZJH 目标节点在 m_flow.nodes 里的下标，-1 表示还没找到
    for (int i = 0; i < m_flow.nodes.size(); ++i) {
        if (m_flow.nodes[i].strName == strName) { nIdx = i; break; }   // 名字唯一（validate 保证），找到第一个就是唯一一个
    }
    if (nIdx < 0) return false;   // 20260907 ZJH 节点不存在：不当异常处理，直接告知调用方"没删成"
    m_flow.nodes.remove(nIdx);    // 删掉节点本体
    // 20260926 ZJH P3 复查 R11：映射里指着它的条目一并擦（理由见头文件 liveMappingsOf）。要撤销的调用方先用
    // liveMappingsOf 拍下来。删掉之后再拖一个同名节点，按既有设计它就是方案里的同名节点（没有映射 = 同名）
    for (auto it = m_mapLiveToCur.begin(); it != m_mapLiveToCur.end();) {
        if (it.value() == strName) it = m_mapLiveToCur.erase(it); else ++it;
    }
    // 20260926 ZJH D1-A1：它的输入图登记一并擦（撤销删除由 RemoveNodeCommand 放回）。撤销次数不擦：
    // 删着的这段时间方案侧仍可能改它（设置窗口开着方案里的它），撤销删除时靠这个数判断登记还该不该复活
    m_setImagePending.remove(strName);
    // 20260907 ZJH 连带删边：倒序遍历再逐个 remove(i)——正序遍历时前面删一个，后面下标会整体前移一位，
    // 若不倒序会漏检紧跟其后的下一条边；倒序则已处理过的下标不受后续删除影响
    // 20260907 ZJH 终审 m4：循环变量用 qsizetype 而不是 int——QVector::size() 在 Qt 6 返 qsizetype
    // （signed long long），用 int 接是一次隐式窄化，与 FlowCanvas::removeNodeInternal 里删连线的同款循环保持一致
    for (qsizetype i = m_flow.edges.size() - 1; i >= 0; --i) {
        if (m_flow.edges[i].strFrom == strName || m_flow.edges[i].strTo == strName) m_flow.edges.remove(i);
    }
    vision::removeFromGroups(m_flow, strName);   // 20261011 ZJH Q2d：从群组成员里去掉（剩不到两个解散；删节点命令拍了群组快照，撤销整份放回）
    return true;
}

bool FlowCanvasModel::renameNode(const QString& strOld, const QString& strNew, QString* pErr, bool bRewriteRefs) {
    if (strNew.trimmed().isEmpty()) {   // 20260907 ZJH trimmed()：全是空白字符的"名字"等同于空名，一并拒绝
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点名不能为空");
        return false;
    }
    // 20261011 ZJH Q2d：节点名与群组名同一个名字空间（工具流程按名字认方框）
    for (const vision::FlowGroup& g : vision::flowGroups(m_flow)) {
        if (g.strName != strNew) continue;
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "「%1」已是一个群组的名字").arg(strNew);
        return false;
    }
    vision::FlowNode* pNode = m_flow.node(strOld);
    if (!pNode) {   // 20260907 ZJH 要改名的节点本身都不存在，直接拒绝，不产生任何副作用
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点 %1 不存在").arg(strOld);
        return false;
    }
    if (strNew == strOld) return true;   // 20260907 ZJH 改成和原来一样的名字：视为无操作，直接成功，不算"和自己重名"
    if (m_flow.node(strNew)) {           // 20260907 ZJH 目标名字已被另一个节点占用：拒绝，维持模型两条不变式之一（节点名唯一）
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点名 %1 已存在").arg(strNew);
        return false;
    }
    pNode->strName = strNew;   // 改节点自身的名字字段
    // 20260907 ZJH 边跟着改名：所有以 strOld 为端点（无论作为起点还是终点）的边，端点字符串同步替换成 strNew，
    // 否则边会变成指向一个不存在的旧名字，下一次 validate() 就会报"引用了不存在的节点"
    for (vision::FlowEdge& e : m_flow.edges) {
        if (e.strFrom == strOld) e.strFrom = strNew;
        if (e.strTo == strOld) e.strTo = strNew;
    }
    // 20260925 ZJH B2：草稿里所有节点参数中对它的引用一并改（整词、按格式解析，见 NodeRefs）
    if (bRewriteRefs) {
        const vision::NodeNameMap mapOne{{strOld, strNew}};
        // 20260927 ZJH ②：按**有效值**改（没写的引用键按规格缺省算，碰到了写成显式新键）——稀疏配方里的吃图节点原先改不到
        for (vision::FlowNode& n : m_flow.nodes) vision::rewriteNodeRefs(n.strType, n.params, mapOne, m_pRegistry);
    }
    // 20260926 ZJH P3 复查 R11：值等于 strNew 的陈旧条目先擦——strNew 改名前是空着的名字（上面查过），任何指着它的
    // 条目都是某个已删节点留下的；留着就有两条同值映射（removeNode 已经会擦，这里是第二道）。
    // **必须排在下面「接着改」那一步之前**：那一步会把某条的值改成 strNew，擦在它后面会把它误擦掉
    for (auto it = m_mapLiveToCur.begin(); it != m_mapLiveToCur.end();) {
        if (it.value() == strNew) it = m_mapLiveToCur.erase(it); else ++it;
    }
    // 20260925 ZJH B2：记下方案名 → 现名。已经改过一次的（值等于 strOld）接着改；改回方案里的原名就删掉这条
    // 20260925 ZJH P3 复查 R7：**只给方案里有的节点记**。strOld 既不是某条映射的现名、也不在装载时的名单里，
    // 或者它恰好是某个改走的旧名（映射的键）——都说明这是后来新加的节点，方案里没有它，不记
    bool bChained = false;
    for (auto it = m_mapLiveToCur.begin(); it != m_mapLiveToCur.end(); ++it) {
        if (it.value() != strOld) continue;
        bChained = true;
        if (it.key() == strNew) m_mapLiveToCur.erase(it);   // 改回原名：不再算改过
        else it.value() = strNew;
        break;
    }
    if (!bChained && m_setBaseNames.contains(strOld) && !m_mapLiveToCur.contains(strOld)) m_mapLiveToCur.insert(strOld, strNew);
    // 20260926 ZJH D1-A1：输入图登记跟着名字走（撤销改名也走这里，挪回去）。撤销次数按方案名计，改名不动它（D1-R1）
    if (m_setImagePending.remove(strOld)) m_setImagePending.insert(strNew);
    if (m_fnRenamed) m_fnRenamed(strOld, strNew);   // 20260926 ZJH P3 复查 R13：宿主把按草稿名存的表换前缀
    vision::renameInGroups(m_flow, strOld, strNew);   // 20261011 ZJH Q2d：群组成员名跟着改（撤销时反向改名同样跟着改回）
    return true;
}

QHash<QString, abi::ParamSet> FlowCanvasModel::paramsSnapshot() const {
    QHash<QString, abi::ParamSet> snap;
    for (const vision::FlowNode& n : m_flow.nodes) snap.insert(n.strName, n.params);
    return snap;
}

void FlowCanvasModel::restoreParamsSnapshot(const QHash<QString, abi::ParamSet>& snap) {
    for (vision::FlowNode& n : m_flow.nodes) {
        const auto it = snap.constFind(n.strName);
        if (it != snap.constEnd()) n.params = it.value();   // 整份赋回：改名那一下改写过的键原样回来
    }
}

bool FlowCanvasModel::connect(const QString& strFrom, const QString& strTo, QString* pErr, QStringList* pCycleNodes) {
    if (strFrom == strTo) {   // 20260907 ZJH 自环：起点终点是同一个节点，任何 DAG 都不允许，最先判、成本最低
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点 %1 自环").arg(strFrom);
        return false;
    }
    for (const vision::FlowEdge& e : m_flow.edges) {
        if (e.strFrom == strFrom && e.strTo == strTo) {   // 20260907 ZJH 完全相同方向、相同端点的边已经存在：拒绝重复连线
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "已有这条连线");
            return false;
        }
    }
    // 20260907 ZJH 试加边：先把这条边真的推进草稿，再用现成的 Flow::topoOrder 在"包含了这条待定边"的全图上
    // 跑一遍拓扑排序——比自己另写一套"局部可达性判断"更不容易出错，复用的是 validate() 也在用的同一套算法
    m_flow.edges.push_back(vision::FlowEdge{strFrom, strTo});
    QString strTopoErr;   // 20260907 ZJH 只是占位接走 topoOrder 的错误文案，本函数不使用它（环上节点集合另算，见 kahnRemainder）
    const QStringList lstOrder = vision::Flow::topoOrder(m_flow, &strTopoErr);
    if (lstOrder.size() != m_flow.nodes.size()) {   // 20260907 ZJH 拓扑序凑不齐全部节点：说明加了这条边之后图里出现了环
        if (pCycleNodes) *pCycleNodes = kahnRemainder(m_flow);   // 20260907 ZJH 调用方要看高亮集合才去算，省一次无谓计算
        m_flow.edges.pop_back();   // 20260907 ZJH 撤回试加的边：调用方看到返回 false 时，草稿必须与调用前完全一致，不留半点痕迹
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "连线会成环");
        return false;
    }
    return true;   // 20260907 ZJH 没有成环：边已经在上面 push_back 时写入了，这里不需要再做任何事，直接保留
}

bool FlowCanvasModel::disconnect(const QString& strFrom, const QString& strTo) {
    for (int i = 0; i < m_flow.edges.size(); ++i) {
        if (m_flow.edges[i].strFrom == strFrom && m_flow.edges[i].strTo == strTo) {   // 精确匹配同一方向、同一对端点
            m_flow.edges.remove(i);
            return true;
        }
    }
    return false;   // 20260907 ZJH 没有这条边：不当异常，调用方（画布对着一根线做删除手势）按返回值自行决定是否提示
}

bool FlowCanvasModel::bindImageInput(const QString& strFrom, const QString& strTo) {
    if (!m_pRegistry) return false;   // 没有注册表就问不到"谁吃图、谁出图"，安静地什么都不做
    return quartz::ui::bindImageInput(m_flow, *m_pRegistry, strFrom, strTo);
}

QString FlowCanvasModel::imageInputOf(const QString& strName) const {
    // 20260926 ZJH D1-A1：有效值（见头文件）。连线绑定判「本来就对」、删节点判「谁在读它的图」都靠它，读草稿会拿装载时的旧值
    return effectiveParam(strName, kImageFromKey).toString();
}

vision::Flow FlowCanvasModel::effectiveFlow() const {
    const vision::Flow* pLive = liveFlow();
    return pLive ? flowForApply(*pLive) : m_flow;   // 20260926 ZJH D1-A1：没注入方案流程（测试、宿主没接）时退回草稿，与原先一致
}

abi::ParamSet FlowCanvasModel::effectiveParams(const QString& strCur) const {
    if (!m_flow.node(strCur)) return abi::ParamSet();   // 20260926 ZJH 草稿里没有这个节点：空集
    const vision::Flow* pLive = liveFlow();
    if (!pLive) return m_flow.node(strCur)->params;   // 没有方案流程：草稿就是有效值
    // 20260926 ZJH 整份合并再取这一个节点：解析规则只在 flowForApply 一处，不另写一份（两份迟早会走岔）。流程只有几十个节点，开销可忽略
    const vision::Flow merged = flowForApply(*pLive);
    const vision::FlowNode* pNode = merged.node(strCur);
    return pNode ? pNode->params : abi::ParamSet();
}

QVariant FlowCanvasModel::effectiveParam(const QString& strCur, const QString& strKey) const {
    const abi::ParamSet params = effectiveParams(strCur);
    return params.contains(strKey) ? params.value(strKey) : QVariant();   // 没有这个键 → invalid（与「值是空串」区分开）
}

int FlowCanvasModel::imageDropSeq(const QString& strCur) const {
    const QString strLive = liveNameOf(strCur);
    return strLive.isEmpty() ? 0 : m_mapImageDropSeq.value(strLive, 0);   // 新节点：方案里没有它，没人能从方案侧改它
}

void FlowCanvasModel::dropImagePendingLive(const QString& strLive) {
    const QString strCur = curNameOf(strLive);
    // 20260926 ZJH D1-R1：草稿里叫这个名字的**正是**这个方案节点才撤它的登记——方案节点在草稿里被删了、名字被别的节点改名占了时，
    // curNameOf 给回的是那个别的节点，撤了就误伤
    if (liveNameOf(strCur) == strLive) m_setImagePending.remove(strCur);
    ++m_mapImageDropSeq[strLive];   // 节点在草稿里被删着也照计：撤销删除时据此不复活登记
}

void FlowCanvasModel::dropImagePending(const QString& strCur) {
    const QString strLive = liveNameOf(strCur);
    if (strLive.isEmpty()) { m_setImagePending.remove(strCur); return; }   // 新节点：只撤登记（没有方案侧写入可言）
    dropImagePendingLive(strLive);
}

bool FlowCanvasModel::pendingDiffersFromLive(const vision::Flow& liveFlow) const {
    for (const QString& strCur : m_setImagePending) {
        const vision::FlowNode* pCur = m_flow.node(strCur);
        if (!pCur || !pCur->params.contains(kImageFromKey)) continue;   // 草稿里没有这个键：flowForApply 也不会盖
        const QString strLive = liveTargetOf(strCur, liveFlow, nullptr);
        if (strLive.isEmpty()) continue;   // 20260926 ZJH 新节点：整份用草稿，脏不脏由 dirty() 管
        abi::ParamSet liveParams = liveFlow.node(strLive)->params;
        if (!m_mapLiveToCur.isEmpty()) vision::rewriteNodeRefs(pCur->strType, liveParams, m_mapLiveToCur, m_pRegistry);   // 换成草稿名再比
        // 20260927 ZJH ②：比**有效值**——方案里没写 imageFrom（按缺省在跑）与草稿里写成同一个缺省值是一回事，不必为此重建运行
        const QString strLiveEff = vision::effectiveRefValue(pCur->strType, liveParams, kImageFromKey, m_pRegistry);
        if (pCur->params.value(kImageFromKey).toString() != strLiveEff) return true;
    }
    return false;
}

QVariant FlowCanvasModel::draftParam(const QString& strCur, const QString& strKey) const {
    const vision::FlowNode* pNode = m_flow.node(strCur);
    return (pNode && pNode->params.contains(strKey)) ? pNode->params.value(strKey) : QVariant();
}

bool FlowCanvasModel::setDraftParam(const QString& strCur, const QString& strKey, const QVariant& value) {
    vision::FlowNode* pNode = m_flow.node(strCur);
    if (!pNode) return false;
    if (value.isValid()) {
        pNode->params.set(strKey, value);
        return true;
    }
    // 20260926 ZJH D1-A1：invalid = 原先没有这个键，撤销要把它删掉而不是写一个空串（空串会让节点「没有输入图」）。
    // ParamSet 是插件 ABI，没有删键接口，这里按整份重建
    QVariantMap map = pNode->params.toMap();
    map.remove(strKey);
    abi::ParamSet rebuilt;
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) rebuilt.set(it.key(), it.value());
    pNode->params = rebuilt;
    return true;
}

bool FlowCanvasModel::setImageInput(const QString& strName, const QString& strKey) {
    vision::FlowNode* pNode = m_flow.node(strName);
    if (!pNode) return false;
    pNode->params.set(QStringLiteral("imageFrom"), strKey);
    return true;
}

bool FlowCanvasModel::setNodeEnabled(const QString& strName, bool bEnabled) {
    vision::FlowNode* pNode = m_flow.node(strName);
    if (!pNode) return false;   // 20260918 ZJH 节点不存在：不当异常，调用方按返回值决定要不要提示（同 setNodeParams）
    pNode->bEnabled = bEnabled;
    return true;
}

bool FlowCanvasModel::setNodeParams(const QString& strName, const abi::ParamSet& params) {
    vision::FlowNode* pNode = m_flow.node(strName);
    if (!pNode) return false;   // 20260907 ZJH 节点不存在：不当异常，调用方按返回值决定要不要提示
    // 20260907 ZJH 逐键覆盖：只更新 params 里出现过的键，目标节点原有的其它键（含未知键）原样保留。
    // 整份 pNode->params = params 会把它们一起丢掉，那在"粘贴参数到同类型但版本略不同的节点"时就是丢配置
    for (const QString& strKey : params.keys()) {
        pNode->params.set(strKey, params.value(strKey));
    }
    return true;
}

void FlowCanvasModel::moveNode(const QString& strName, double dX, double dY) {
    vision::FlowNode* pNode = m_flow.node(strName);
    if (!pNode) return;   // 20260907 ZJH 节点不存在：安静忽略——正常拖拽路径下落点节点必然存在，这里只是防御
    pNode->dPosX = dX;    // 20260907 ZJH 直接覆盖为画布当前坐标，不做吸附/取整/边界钳制（那是场景层的职责，不是模型的）
    pNode->dPosY = dY;
}

void FlowCanvasModel::autoLayout() {
    QString strErr;   // 20260907 ZJH 只用于接住 topoOrder 的错误文案，本函数成环时直接放弃排布，不展示这句文案
    const QStringList lstOrder = vision::Flow::topoOrder(m_flow, &strErr);
    if (lstOrder.size() != m_flow.nodes.size()) return;   // 20260907 ZJH 成环排不出"深度"这个概念：正常路径 connect() 已经挡住成环，这里只防御外部直接塞进来的非法 Flow
    // 20260907 ZJH depth(n) = 所有前驱 depth 的最大值 + 1，无前驱为 0；按 lstOrder（拓扑序）顺序递推，
    // 保证算到某个节点时它的每一个前驱都已经在前面处理过、mapDepth 里已经有值，不会读到空洞
    QMap<QString, int> mapDepth;
    for (const QString& strName : lstOrder) {
        int nDepth = 0;   // 20260907 ZJH 没有前驱（源头节点）时保持 0
        for (const QString& strPred : m_flow.predecessors(strName)) {
            nDepth = std::max(nDepth, mapDepth.value(strPred, 0) + 1);   // 取所有前驱里最长的那条链
        }
        mapDepth[strName] = nDepth;
    }
    // 20260907 ZJH 同一 depth 内按 lstOrder 出现的先后编 row 号（0,1,2…），纵向错开摆放；mapNextRow 记录
    // "这一层下一个可用的 row 是几"，每分配一个就自增，天然保证同层内 row 号互不相同
    QMap<int, int> mapNextRow;
    for (const QString& strName : lstOrder) {
        const int nDepth = mapDepth.value(strName, 0);
        const int nRow = mapNextRow.value(nDepth, 0);
        mapNextRow[nDepth] = nRow + 1;
        vision::FlowNode* pNode = m_flow.node(strName);
        if (pNode) {   // 20260907 ZJH lstOrder 里的名字都来自 m_flow 本身，理论上 node() 必命中，判空只是防御
            pNode->dPosX = 40.0 + nDepth * 200.0;   // 20260907 ZJH 简报给定公式：深度每加一层，横向右移 200px，起点留 40px 边距
            pNode->dPosY = 40.0 + nRow * 120.0;     // 同层内每多一行，纵向下移 120px
        }
    }
}

// ---------------------------------------------------------------- 20260914 ZJH M1-T7：原位还原接口（命令层用）

int FlowCanvasModel::nodeIndex(const QString& strName) const {
    for (int i = 0; i < m_flow.nodes.size(); ++i) if (m_flow.nodes[i].strName == strName) return i;
    return -1;   // 不在
}

int FlowCanvasModel::edgeIndex(const QString& strFrom, const QString& strTo) const {
    for (int i = 0; i < m_flow.edges.size(); ++i) {
        if (m_flow.edges[i].strFrom == strFrom && m_flow.edges[i].strTo == strTo) return i;
    }
    return -1;   // 不在
}

QVector<vision::FlowGroup> FlowCanvasModel::groups() const { return vision::flowGroups(m_flow); }   // 20261011 ZJH Q2d

void FlowCanvasModel::setGroups(const QVector<vision::FlowGroup>& vecGroups) { vision::setFlowGroups(m_flow, vecGroups); }   // 20261011 ZJH Q2d

QString FlowCanvasModel::edgeBranch(const QString& strFrom, const QString& strTo) const {
    const int nIdx = edgeIndex(strFrom, strTo);                         // 20261011 ZJH 这条边的下标
    return nIdx < 0 ? QString() : m_flow.edges.at(nIdx).strBranch;      // 20261011 ZJH 没有这条边：当普通边
}

bool FlowCanvasModel::setEdgeBranch(const QString& strFrom, const QString& strTo, const QString& strBranch, QString* pErr) {
    const int nIdx = edgeIndex(strFrom, strTo);   // 20261011 ZJH 这条边的下标
    if (nIdx < 0) {
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "「%1」→「%2」之间没有连线").arg(strFrom, strTo);
        return false;
    }
    if (!strBranch.isEmpty()) {
        // 20261011 ZJH 只认默认支一种标记；默认支只能从条件节点连出（别的节点没有「成立 / 不成立」可言）
        if (strBranch != QLatin1String(vision::kBranchElse)) {
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "分支「%1」认不出").arg(strBranch);
            return false;
        }
        const vision::FlowNode* pFrom = m_flow.node(strFrom);   // 20261011 ZJH 起点节点
        if (!pFrom || pFrom->strType != QLatin1String("Condition")) {   // i18n: skip（算子类型名）
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "默认支只能从条件节点连出：「%1」不是条件").arg(strFrom);
            return false;
        }
    }
    m_flow.edges[nIdx].strBranch = strBranch;   // 20261011 ZJH 原位改标记：边的下标不动（首前驱不变）
    return true;
}

bool FlowCanvasModel::restoreNode(const vision::FlowNode& node, int nIndex, const QVector<QPair<vision::FlowEdge, int>>& vecEdges) {
    if (m_flow.node(node.strName) != nullptr) return false;   // 名字已被占：不产生两个同名节点，一字不改
    // 20260914 ZJH 下标越界（草稿在删除之后又被别的命令缩短了——正常倒放不会，防御）就追加到末尾
    if (nIndex < 0 || nIndex > m_flow.nodes.size()) m_flow.nodes.push_back(node);
    else m_flow.nodes.insert(nIndex, node);
    for (const auto& pr : vecEdges) restoreEdge(pr.first, pr.second);   // 升序逐条放回，前面的先落位后面的下标才对
    return true;
}

bool FlowCanvasModel::restoreEdge(const vision::FlowEdge& edge, int nIndex) {
    if (edgeIndex(edge.strFrom, edge.strTo) >= 0) return false;   // 已存在同方向同端点的边：不重复放
    if (nIndex < 0 || nIndex > m_flow.edges.size()) m_flow.edges.push_back(edge);
    else m_flow.edges.insert(nIndex, edge);
    return true;
}

bool FlowCanvasModel::restoreNodeParams(const QString& strName, const abi::ParamSet& params) {
    vision::FlowNode* pNode = m_flow.node(strName);
    if (!pNode) return false;
    pNode->params = params;   // 整份赋值：撤销"逐键覆盖"必须连带清掉覆盖时带进来的新键
    return true;
}

bool FlowCanvasModel::validate(QString* pErr) const {
    // 20260907 ZJH 转调 Flow::validate：m_pRegistry 非空时连类型是否已注册也一并查，为空时只查结构
    // （名字非空、名字唯一、边端点存在、无自环、无环），语义与 Flow::validate 本身完全一致，不重复实现
    return vision::Flow::validate(m_flow, m_pRegistry, pErr);
}

}
