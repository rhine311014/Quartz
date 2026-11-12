#include "FlowCanvasModel.h"
#include "NodeRefs.h"   // 20260925 ZJH B2：改名同步引用

#include "ToolCatalog.h"   // 20261103 ZJH 新建节点的推荐值（newNodeParams）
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

// 20261031 ZJH 编辑区同步判据：生产态只记账，调机态连同欠账一起兑现（见头文件）
FlowSyncDecision decideFlowSync(bool bSetupMode, bool bForce, bool bPending, const QString& strShown, const QString& strTarget) {
    FlowSyncDecision d;  // 20261031 ZJH 缺省结论：不动作、不欠账
    // 20261031 ZJH 生产态：编辑区不在屏上，不装载
    if (!bSetupMode) {
        // 20260925 ZJH 生产态：编辑区不在屏上，什么都不做——但强制要求要**记账**，不能吞掉
        d.bPendingAfter = bPending || bForce;
        return d;  // 20261031 ZJH 不动作，只带回欠账
    }
    const bool bForceNow = bForce || bPending;   // 调机态：连同欠着的那次一起兑现
    // 20261031 ZJH 判据说不用重装（同一工位且不强制）：什么都不做
    if (!shouldReloadFlow(strShown, strTarget, bForceNow)) {
        d.bPendingAfter = false;                  // 走到这里时 bForceNow 必为假，本来就不欠
        return d;  // 20261031 ZJH 不动作、不欠账
    }
    d.action = bForceNow ? FlowSyncAction::ForceReload : FlowSyncAction::Open;  // 20261031 ZJH 强制（含兑现欠账）走重载，否则只是换工位打开
    d.bPendingAfter = false;  // 20261031 ZJH 这次已兑现，不再欠
    return d;                 // 20261031 ZJH 带回结论由宿主执行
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
    // 20261031 ZJH 所有节点先入表：入度 0、后继列表为空
    for (const vision::FlowNode& n : flow.nodes) {
        mapIndegree[n.strName] = 0;          // 20260907 ZJH 先把所有节点登记进表，哪怕暂时没有边指向它
        mapSucc[n.strName] = QStringList();  // 20261031 ZJH 后继列表先置空，后面按边填
    }
    // 20261031 ZJH 遍历全部边，累计入度并登记后继
    for (const vision::FlowEdge& e : flow.edges) {
        if (!mapIndegree.contains(e.strFrom) || !mapIndegree.contains(e.strTo)) continue;   // 20260907 ZJH 悬空边不是本函数职责，跳过
        ++mapIndegree[e.strTo];              // 每条边给终点的入度加一
        mapSucc[e.strFrom] << e.strTo;       // 20261031 ZJH 记下后继，摘节点时要联动递减它的入度
    }
    QStringList lstReady;                    // 20260907 ZJH 兼当 BFS 队列：用下标当读指针往后扫，新解锁的节点直接追加到末尾
    // 20261031 ZJH 收集初始入度为 0 的节点作为第一批
    for (auto it = mapIndegree.constBegin(); it != mapIndegree.constEnd(); ++it) {
        if (it.value() == 0) lstReady << it.key();   // 入度为 0：暂时没有未处理的前驱，可以第一批摘掉
    }
    for (int i = 0; i < lstReady.size(); ++i) {       // 20260907 ZJH lstReady 会在循环体内被追加元素，size() 每次都重新求值
        for (const QString& strNext : mapSucc.value(lstReady[i])) {  // 20261031 ZJH 摘掉第 i 个节点：它的每个后继入度减一
            if (--mapIndegree[strNext] == 0) lstReady << strNext;   // 这个后继的最后一个前驱也被摘掉了，轮到它入队
        }
    }
    QStringList lstRemain;                   // 摘不掉的节点：入度终值仍然 > 0，说明它在环上或者只能靠环上节点喂给它入边
    // 20261031 ZJH 扫一遍剩余入度，挑出摘不掉的
    for (auto it = mapIndegree.constBegin(); it != mapIndegree.constEnd(); ++it) {
        if (it.value() > 0) lstRemain << it.key();  // 20261031 ZJH 入度仍大于 0：环上或环的下游
    }
    return lstRemain;  // 20261031 ZJH 返回要高亮的节点名
}

// 20260907 ZJH 终审 I2：把一份 Flow::toJson() 的结果去掉每个节点的坐标。坐标不参与运行，仅位置不同的草稿
// 不该触发停机重建。键名 "pos" 与 Flow.cpp 的 kPos 常量一致（Flow::toJson 把 x/y 包成这个子对象）；这里
// 不 include Flow.cpp 的匿名常量，就地写字面量，改键名时两处一起改——两边紧邻同一份序列化格式，比引入一个
// 跨文件的公开常量更不容易长歪
QJsonObject stripPos(QJsonObject o) {
    QJsonArray arr = o.value(QStringLiteral("nodes")).toArray();  // 20261031 ZJH 取出节点数组的副本，改完再写回
    // 20261031 ZJH 逐个节点摘掉坐标
    for (qsizetype i = 0; i < arr.size(); ++i) {
        QJsonObject n = arr[i].toObject();                        // 20261031 ZJH 取出该节点对象的副本
        n.remove(QStringLiteral("pos"));   // 只摘坐标，节点的 name/type/params/未知键一律保留参与比较
        arr[i] = n;                        // 20261031 ZJH 改的是取出来的副本，要写回数组才生效
    }
    o.insert(QStringLiteral("nodes"), arr);   // 覆盖回去；edges 与 flow 级别的未知键原样参与比较
    return o;  // 20261031 ZJH 返回去掉坐标的副本，入参是值拷贝不影响调用方
}

// 20260927 ZJH ② 复查 C3/C10：比脏之前把「显式写成规格缺省值的引用键」摘掉，与「没写」算同一个。
// 按有效值改名会把稀疏节点的 imageFrom 写成显式键；改名再**手工改回**原名（不是撤销）时它变成显式的「图像源.image」，
// 与基线里「没写」运行语义完全相同，原先却让草稿一直算脏、点应用白白停线重建一次。
// 只动引用槽（运行期缺键即取规格缺省，effectiveRefValue 同口径），其它参数原样参与比较；没有注册表时不摘
QJsonObject dropDefaultRefKeys(QJsonObject o, const vision::ToolRegistry* pRegistry) {
    if (!pRegistry) return o;   // 测试里不带注册表的模型：照旧逐字比
    QJsonArray arr = o.value(QStringLiteral("nodes")).toArray();  // 20261031 ZJH 取出节点数组的副本
    // 20261031 ZJH 逐个节点检查引用槽
    for (qsizetype i = 0; i < arr.size(); ++i) {
        QJsonObject n = arr[i].toObject();                        // 20261031 ZJH 当前节点对象的副本
        const QString strType = n.value(QStringLiteral("type")).toString();        // 20261031 ZJH 算子类型名，用来查规格与引用槽
        QJsonObject params = n.value(QStringLiteral("params")).toObject();         // 20261031 ZJH 该节点参数对象的副本
        const QVector<abi::ParamSpec> vecSpecs = pRegistry->paramSpecs(strType);   // 类型未登记时为空：什么都不摘
        // 20261031 ZJH 只看这个类型声明过的引用键（输入图键等）
        for (const vision::NodeRefSlot& slot : vision::refSlotsFor(strType)) {
            if (!params.contains(slot.strKey)) continue;   // 本来就没写
            // 20261031 ZJH 在规格里找同名键的缺省值来比
            for (const abi::ParamSpec& spec : vecSpecs) {
                // 显式值与规格缺省逐字相等才摘（去空白、空串算缺省这类宽松口径不在这里用：比脏宁可多算一次）
                if (spec.strKey == slot.strKey && params.value(slot.strKey).toVariant() == spec.varDefault) params.remove(slot.strKey);
            }
        }
        n.insert(QStringLiteral("params"), params);  // 20261031 ZJH 改过的参数写回节点
        arr[i] = n;  // 20261031 ZJH 节点写回数组
    }
    o.insert(QStringLiteral("nodes"), arr);          // 20261031 ZJH 数组写回整份对象
    return o;        // 20261031 ZJH 返回摘过缺省引用键的副本
}

}   // namespace

// 20261031 ZJH 载入一份方案流程当草稿：必要时自动布局、记基线，重置改名映射与待应用登记
void FlowCanvasModel::load(const vision::Flow& flow, const vision::ToolRegistry& registry) {
    m_flow = flow;          // 20260907 ZJH 值拷贝：编辑器改的是这一份草稿，不会牵动调用方传进来的原始 Flow
    m_pRegistry = &registry;   // 20260907 ZJH 不持有所有权，只借用来查 paramSpecs()/has()，调用方须保证其生命周期覆盖本对象
    // 20260907 ZJH 判断"所有节点都没坐标"：节点数 < 2 时直接判 false（摆不出"层"的概念，没有自动布局的必要），
    // 否则默认成立，只要发现任意一个节点坐标不是 (0,0) 就推翻它——旧方案里哪怕只有一个节点手动摆过位置，
    // 也不该覆盖用户已经排过的布局
    bool bAllZero = m_flow.nodes.size() >= 2;
    // 20261031 ZJH 只要有一个节点摆过位置，就不自动布局
    for (const vision::FlowNode& n : m_flow.nodes) {
        if (n.dPosX != 0.0 || n.dPosY != 0.0) { bAllZero = false; break; }  // 20261031 ZJH 坐标不在原点：用户摆过，放弃自动布局
    }
    if (bAllZero) autoLayout();   // 20260907 ZJH 自动分层：让初次导入的旧方案不会在画布上全部叠在原点
    m_baseline = m_flow.toJson();   // 20260907 ZJH 布局落定之后才记基线：自动布局产生的坐标变化属于"载入整理"，不算用户已经改过草稿
    m_mapLiveToCur.clear();         // 20260925 ZJH B2：刚从方案装进来，名字一一对应
    m_setBaseNames.clear();         // 20260925 ZJH P3 复查 R7：方案里有的节点名
    for (const vision::FlowNode& n : m_flow.nodes) m_setBaseNames.insert(n.strName);  // 20261031 ZJH 装载时草稿里的节点名就是方案里的节点名
    ++m_nAppliedGen;                // 20260926 ZJH P3 复查 R13：新基线，之前拍下的映射作废
    m_setImagePending.clear();      // 20260926 ZJH D1-A1：刚从方案装进来，没有画布待应用的绑定
    // 20260914 ZJH M1-T7：旧命令引用的节点名已经不属于这份草稿，整栈作废。
    // 20261025 ZJH P2-b：只清自己那一份——用方案会话的栈时不清（换工位、重铺都留着；撤哪一步会话先切回那个工位）
    if (usesOwnUndoStack()) m_ownUndo.clear();
}

// 20261031 ZJH 取当前草稿流程
const vision::Flow& FlowCanvasModel::flow() const {
    return m_flow;   // 20260907 ZJH 只读引用：场景层拿它渲染节点/连线，不经由本类不能改内容
}

// 20261031 ZJH 草稿名换成方案名：改过名的给旧名，占了改走旧名的新节点给空串
QString FlowCanvasModel::liveNameOf(const QString& strCur) const {
    // 20261031 ZJH 在映射里找值等于草稿名的条目
    for (auto it = m_mapLiveToCur.constBegin(); it != m_mapLiveToCur.constEnd(); ++it) {
        if (it.value() == strCur) return it.key();   // 改过名的：方案里叫旧名
    }
    // 20260925 ZJH 这个名字是某个方案节点改走之前的名字：草稿里现在叫这个名的是后来新加的节点，方案里没有它
    if (m_mapLiveToCur.contains(strCur)) return QString();
    return strCur;   // 没改过名：方案里同名
}

// 20261031 ZJH 方案名换成草稿名
QString FlowCanvasModel::curNameOf(const QString& strLive) const {
    return m_mapLiveToCur.value(strLive, strLive);  // 20261031 ZJH 映射里没有这个方案名，说明没改过名，原样返回
}

// 20261031 ZJH 找草稿节点在方案里对应的节点名（名字与类型都要对上），见头文件
QString FlowCanvasModel::liveTargetOf(const QString& strCur, const vision::Flow& liveFlow, bool* pbNameTaken) const {
    if (pbNameTaken) *pbNameTaken = false;  // 20261031 ZJH 先当没被占，后面查到再改
    const vision::FlowNode* pCur = m_flow.node(strCur);  // 20261031 ZJH 草稿里的这个节点
    if (!pCur) return QString();   // 草稿里没有这个节点：无从对应（调用方传错名字，安静地给空）
    // 20260926 ZJH 先按映射换成方案名，再核类型：同名删掉重拖成别的算子，方案那个是旧类型的另一个节点
    const QString strLive = liveNameOf(strCur);
    const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : liveFlow.node(strLive);  // 20261031 ZJH 按方案名在方案流程里找节点，方案名为空则不找
    if (pLive && pLive->strType == pCur->strType) return strLive;  // 20261031 ZJH 方案里有且类型相同：就是对应节点
    // 20260926 ZJH 没有对应节点：告诉调用方方案里是不是正有**别的**节点叫这个名字（新节点占了改走的旧名 / 换了类型）
    if (pbNameTaken) *pbNameTaken = liveFlow.node(strCur) != nullptr;
    return QString();  // 20261031 ZJH 没有对应节点
}

// 20261031 ZJH 拍下映射里指向这个草稿名的条目（删节点前给撤销用）
QHash<QString, QString> FlowCanvasModel::liveMappingsOf(const QString& strCur) const {
    QHash<QString, QString> map;  // 20261031 ZJH 收集结果
    // 20261031 ZJH 遍历映射，挑出值等于草稿名的条目
    for (auto it = m_mapLiveToCur.constBegin(); it != m_mapLiveToCur.constEnd(); ++it) {
        if (it.value() == strCur) map.insert(it.key(), it.value());  // 20261031 ZJH 值指向它：记下
    }
    return map;  // 20261031 ZJH 正常 0 或 1 条
}

// 20261031 ZJH 撤销删除时把拍下的映射条目放回（世代号不符不放）
void FlowCanvasModel::restoreLiveMappings(const QHash<QString, QString>& map, int nAppliedGen) {
    if (nAppliedGen != m_nAppliedGen) return;   // 20260926 ZJH P3 复查 R13：拍照之后装载 / 应用过，条目指的已不是同一个方案节点
    // 20261031 ZJH 逐条放回
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        if (m_flow.node(it.value())) m_mapLiveToCur.insert(it.key(), it.value());   // 值指的节点得真在草稿里（撤销删除之后它在）
    }
}

// 20261031 ZJH 合并出要写进方案的流程：拓扑与坐标取草稿，已有节点的参数与 extra 取方案
vision::Flow FlowCanvasModel::flowForApply(const vision::Flow& liveFlow) const {
    vision::Flow merged = m_flow;   // 20260908 ZJH 拓扑、边、坐标全部以草稿为准
    // 20261031 ZJH 逐个节点决定参数来源
    for (vision::FlowNode& node : merged.nodes) {
        const QVariant varDraftImage = node.params.value(kImageFromKey);   // 20260926 ZJH D1-A1：下面换成方案参数之前先留一份草稿的输入图键
        // 20260925 ZJH B2：按**方案里的名字**找（改过名的节点原先按新名字找不到，退回装载时的草稿参数——装载之后改的全丢）
        const QString strLive = liveNameOf(node.strName);
        const vision::FlowNode* pLive = strLive.isEmpty() ? nullptr : liveFlow.node(strLive);  // 20261031 ZJH 方案里对应的节点，新节点为空
        // 20260908 ZJH 只有"方案里存在且类型相同"的节点才拿方案的参数：类型变了（草稿里删掉重拖成别的算子）
        // 硬套旧类型的参数会让 validate 报未知键或把错的值灌进新算子；新节点方案里没有，保留规格缺省
        if (pLive && pLive->strType == node.strType) {
            node.params = pLive->params;  // 20261031 ZJH 参数取方案现行那份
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
                node.params.set(kImageFromKey, varDraftImage);             // 20261031 ZJH 用草稿里绑定的输入图键盖上
                node.extra.remove(QLatin1String(vision::kConnResetKey));   // 20261024 ZJH 评审第二轮重要 2：接了线，流程这份连线有人定过
            }
        }
        // 20260918 ZJH 用户 09-18 节点勾选：**启用标志以草稿为准**，不从方案回读。它与参数是两类东西——
        // 参数在属性面板改、直接写进方案（所以上面那句要从方案取回来）；勾选框只长在画布上、只改草稿，
        // 从方案回读会把用户刚勾掉的节点又变回启用，勾了个寂寞
    }
    return merged;  // 20261031 ZJH 合并后的流程交给调用方写进方案
}

// 20261031 ZJH 草稿是否偏离基线（含坐标）
bool FlowCanvasModel::dirty() const {
    // 20260907 ZJH toJson() 深比较：节点/边/参数/坐标全部序列化成 JSON 再逐字段比对，任何一处不同都算脏
    // （已核实 Flow::toJson 把 dPosX/dPosY 写进了 "pos" 字段，moveNode 单独改坐标也会被这里捕捉到）
    // 20260927 ZJH ② 复查 C3/C10：两侧都摘掉「显式缺省的引用键」再比（见 dropDefaultRefKeys）
    return dropDefaultRefKeys(m_flow.toJson(), m_pRegistry) != dropDefaultRefKeys(m_baseline, m_pRegistry);
}

// 20261031 ZJH 草稿结构是否偏离基线（不含坐标与群组）
bool FlowCanvasModel::structureDirty() const {
    // 20260907 ZJH 终审 I2：两侧都过一遍 stripPos 再比——基线那一侧也要抠，否则"基线带坐标、当前不带"必然
    // 恒不相等。语义上 structureDirty() 为真必然 dirty() 也为真（结构变了 JSON 一定变），反之不成立：
    // 只 moveNode 过的草稿 dirty() 真、structureDirty() 假，这正是本函数存在的意义
    // 20261011 ZJH Q2d：群组也摘掉——只改群组不算结构变（不停线重建），同步走版面那条路（Solution::replaceLayout 连群组一起抄）
    QJsonObject cur = stripPos(dropDefaultRefKeys(m_flow.toJson(), m_pRegistry));
    QJsonObject base = stripPos(dropDefaultRefKeys(m_baseline, m_pRegistry));  // 20261031 ZJH 基线那一侧同样处理
    cur.remove(QLatin1String(vision::kGroupsKey));  // 20261031 ZJH 当前这侧摘掉群组
    base.remove(QLatin1String(vision::kGroupsKey));  // 20261031 ZJH 基线那侧摘掉群组
    return cur != base;   // 20260927 ZJH ② 复查 C3/C10
}

// 20261031 ZJH 应用成功后的收尾：记新基线，清掉改名映射与待应用登记
void FlowCanvasModel::markApplied() {
    m_baseline = m_flow.toJson();   // 20260907 ZJH 应用成功后把当前草稿设为新基线，dirty() 从这一刻起重新从"干净"算起
    m_mapLiveToCur.clear();         // 20260925 ZJH B2：方案里的名字从此就是草稿里的名字
    m_setBaseNames.clear();         // 20260925 ZJH P3 复查 R7：应用之后方案里有的就是草稿里现有的这些
    for (const vision::FlowNode& n : m_flow.nodes) m_setBaseNames.insert(n.strName);  // 20261031 ZJH 重记方案里现有的节点名
    ++m_nAppliedGen;                // 20260926 ZJH P3 复查 R13：新基线，之前拍下的映射作废
    m_setImagePending.clear();      // 20260926 ZJH D1-A1：方案里已经是合并结果（登记的绑定已写进去），不再是「待应用」
}

// 20261031 ZJH 判这次同步的种类（结构、只挪位置、无），见头文件
FlowCanvasModel::SyncKind FlowCanvasModel::syncKind() const {
    // 20261004 ZJH 结构优先：结构变了（或登记的输入图绑定与方案不同）就整份替换——哪怕同时还挪了位置，
    // replaceFlow 会把坐标一并带进去，不必再分两步
    const vision::Flow* pLive = liveFlow();                                  // 当前工位的方案流程（没注入时为空）
    const bool bPendingLive = pLive && pendingDiffersFromLive(*pLive);       // 画布连线登记的绑定还没进方案
    if (structureDirty() || bPendingLive) return SyncKind::Structure;       // 结构变了：整份替换、运行要跟上
    if (dirty()) return SyncKind::Layout;                                    // 只有坐标不同：只写坐标
    return SyncKind::None;                                                   // 与方案一致：什么都不用做
}

// 20261031 ZJH 加一个新节点：名字去重、参数填规格缺省，返回真实节点名
QString FlowCanvasModel::addNode(const QString& strType, const QString& strDisplay, double dX, double dY) {
    QString strName = strDisplay;   // 20260907 ZJH 先假设显示名可以直接当节点名用
    // 20260907 ZJH 去重命名：从 2 开始试 "strDisplay 2"、"strDisplay 3"……直到 m_flow 里找不到同名节点为止；
    // node() 返回空指针即为空位，循环条件本身就是"还占用着"，找到空位就退出、不递增 nSuffix
    // 20261011 ZJH Q2d 评审 B-I4：群组名也算占用（工具流程按名字认方框；撞了名，群组会被当坏条目静默解散）——插入与粘贴都走这里
    const QVector<vision::FlowGroup> vecGroups = vision::flowGroups(m_flow);
    // 20261031 ZJH 判某个候选名是否已被节点或群组占用
    const auto fnTaken = [this, &vecGroups](const QString& strCand) {
        if (m_flow.node(strCand) != nullptr) return true;   // 20261011 ZJH 节点占着
        // 20261031 ZJH 群组名也算占用
        for (const vision::FlowGroup& g : vecGroups) {
            if (g.strName == strCand) return true;           // 20261011 ZJH 群组占着
        }
        return false;  // 20261031 ZJH 节点与群组都没用这个名字
    };
    // 20261031 ZJH 名字被占就追加序号重试，直到没人占用
    for (int nSuffix = 2; fnTaken(strName); ++nSuffix) {
        strName = QStringLiteral("%1 %2").arg(strDisplay).arg(nSuffix);  // 20261031 ZJH 生成「显示名 序号」形式的候选名
    }
    vision::FlowNode node;   // 20260907 ZJH 待插入的新节点，字段逐个填齐再一次性 push_back
    node.strName = strName;   // 去重后的真实节点名，也是返回值
    node.strType = strType;   // 算子类型名，决定后面去哪张 paramSpecs 表要缺省值
    node.dPosX = dX;          // 画布上放下时的落点坐标，直接使用调用方传入值，不做任何吸附/取整
    node.dPosY = dY;          // 20261031 ZJH 纵向落点，规则同上一行
    // 20260907 ZJH 参数缺省值：只有 load() 真正传过注册表才会走这条路径；m_pRegistry 理论上不会是空
    // （构造后必然先 load() 才能 addNode()），这里判空只是防御，避免脱离正常调用顺序时的空指针解引用
    if (m_pRegistry) {
        // 20261031 ZJH 按该类型的参数规格逐条填缺省值
        for (const abi::ParamSpec& spec : m_pRegistry->paramSpecs(strType)) {
            if (spec.type == abi::ParamType::Button) continue;   // Button 是界面上一个可点的动作，不是参数值，不进 ParamSet
            node.params.set(spec.strKey, spec.varDefault);       // 其余类型：键+规格缺省值原样写入，等价于"刚拖入还没改过任何参数"
        }
    }
    // 20261103 ZJH 新建节点的推荐值覆盖规格缺省（轮廓匹配的模板提取 = 自动；为什么不改规格缺省见 ToolCatalog::newNodeParams 头注）
    const abi::ParamSet psNew = ToolCatalog::newNodeParams(strType);
    for (const QString& strKey : psNew.keys()) node.params.set(strKey, psNew.value(strKey));   // 20261103 ZJH 逐键覆盖
    m_flow.nodes.push_back(node);   // 20260907 ZJH 追加到草稿末尾，节点原有的相对顺序不受影响
    return strName;                 // 20260907 ZJH 返回去重后的真实名字：调用方（画布）用它给图形项贴标签、后续按名字索引这个节点
}

// 20261031 ZJH 删一个节点，连带它的边、改名映射、输入图登记和群组成员身份
bool FlowCanvasModel::removeNode(const QString& strName) {
    int nIdx = -1;   // 20260907 ZJH 目标节点在 m_flow.nodes 里的下标，-1 表示还没找到
    // 20261031 ZJH 线性查找目标节点下标
    for (int i = 0; i < m_flow.nodes.size(); ++i) {
        if (m_flow.nodes[i].strName == strName) { nIdx = i; break; }   // 名字唯一（validate 保证），找到第一个就是唯一一个
    }
    if (nIdx < 0) return false;   // 20260907 ZJH 节点不存在：不当异常处理，直接告知调用方"没删成"
    m_flow.nodes.remove(nIdx);    // 删掉节点本体
    // 20260926 ZJH P3 复查 R11：映射里指着它的条目一并擦（理由见头文件 liveMappingsOf）。要撤销的调用方先用
    // liveMappingsOf 拍下来。删掉之后再拖一个同名节点，按既有设计它就是方案里的同名节点（没有映射 = 同名）
    for (auto it = m_mapLiveToCur.begin(); it != m_mapLiveToCur.end();) {
        if (it.value() == strName) it = m_mapLiveToCur.erase(it); else ++it;  // 20261031 ZJH 指着被删节点的条目擦掉，其余跳过
    }
    // 20260926 ZJH D1-A1：它的输入图登记一并擦（撤销删除由 RemoveNodeCommand 放回）。撤销次数不擦：
    // 删着的这段时间方案侧仍可能改它（设置窗口开着方案里的它），撤销删除时靠这个数判断登记还该不该复活
    m_setImagePending.remove(strName);
    // 20260907 ZJH 连带删边：倒序遍历再逐个 remove(i)——正序遍历时前面删一个，后面下标会整体前移一位，
    // 若不倒序会漏检紧跟其后的下一条边；倒序则已处理过的下标不受后续删除影响
    // 20260907 ZJH 终审 m4：循环变量用 qsizetype 而不是 int——QVector::size() 在 Qt 6 返 qsizetype
    // （signed long long），用 int 接是一次隐式窄化，与 FlowCanvas::removeNodeInternal 里删连线的同款循环保持一致
    for (qsizetype i = m_flow.edges.size() - 1; i >= 0; --i) {
        // 20261031 ZJH 以它为起点或终点的边都删
        if (m_flow.edges[i].strFrom == strName || m_flow.edges[i].strTo == strName) m_flow.edges.remove(i);
    }
    vision::removeFromGroups(m_flow, strName);   // 20261011 ZJH Q2d：从群组成员里去掉（剩不到两个解散；删节点命令拍了群组快照，撤销整份放回）
    if (m_fnRemoved) m_fnRemoved(strName);       // 20261112 ZJH 走查修复二复审 N4：通知宿主清掉按这个名字存的试跑项 / 来历
    return true;  // 20261031 ZJH 删除成功
}

// 20261031 ZJH 节点改名：拒绝空名与重名，同步改连线、参数引用、改名映射、登记与群组
bool FlowCanvasModel::renameNode(const QString& strOld, const QString& strNew, QString* pErr, bool bRewriteRefs) {
    if (strNew.trimmed().isEmpty()) {   // 20260907 ZJH trimmed()：全是空白字符的"名字"等同于空名，一并拒绝
        // 20261031 ZJH 回填拒绝原因：节点名不能为空
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点名不能为空");
        return false;                   // 20261031 ZJH 空名拒绝
    }
    // 20261011 ZJH Q2d：节点名与群组名同一个名字空间（工具流程按名字认方框）
    for (const vision::FlowGroup& g : vision::flowGroups(m_flow)) {
        if (g.strName != strNew) continue;  // 20261031 ZJH 不是这个群组名就看下一个
        // 20261031 ZJH 回填拒绝原因：与群组撞名
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "「%1」已是一个群组的名字").arg(strNew);
        return false;                       // 20261031 ZJH 与群组撞名，拒绝
    }
    vision::FlowNode* pNode = m_flow.node(strOld);  // 20261031 ZJH 要改名的节点
    if (!pNode) {   // 20260907 ZJH 要改名的节点本身都不存在，直接拒绝，不产生任何副作用
        // 20261031 ZJH 回填拒绝原因：节点不存在
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点 %1 不存在").arg(strOld);
        return false;                    // 20261031 ZJH 节点不存在，拒绝
    }
    if (strNew == strOld) return true;   // 20260907 ZJH 改成和原来一样的名字：视为无操作，直接成功，不算"和自己重名"
    if (m_flow.node(strNew)) {           // 20260907 ZJH 目标名字已被另一个节点占用：拒绝，维持模型两条不变式之一（节点名唯一）
        // 20261031 ZJH 回填拒绝原因：重名
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点名 %1 已存在").arg(strNew);
        return false;          // 20261031 ZJH 重名拒绝
    }
    pNode->strName = strNew;   // 改节点自身的名字字段
    // 20260907 ZJH 边跟着改名：所有以 strOld 为端点（无论作为起点还是终点）的边，端点字符串同步替换成 strNew，
    // 否则边会变成指向一个不存在的旧名字，下一次 validate() 就会报"引用了不存在的节点"
    for (vision::FlowEdge& e : m_flow.edges) {
        if (e.strFrom == strOld) e.strFrom = strNew;  // 20261031 ZJH 起点是旧名：换成新名
        if (e.strTo == strOld) e.strTo = strNew;      // 20261031 ZJH 终点是旧名：换成新名
    }
    // 20260925 ZJH B2：草稿里所有节点参数中对它的引用一并改（整词、按格式解析，见 NodeRefs）
    if (bRewriteRefs) {
        const vision::NodeNameMap mapOne{{strOld, strNew}};  // 20261031 ZJH 只含这一对改名的映射表
        // 20260927 ZJH ②：按**有效值**改（没写的引用键按规格缺省算，碰到了写成显式新键）——稀疏配方里的吃图节点原先改不到
        for (vision::FlowNode& n : m_flow.nodes) vision::rewriteNodeRefs(n.strType, n.params, mapOne, m_pRegistry);
    }
    // 20260926 ZJH P3 复查 R11：值等于 strNew 的陈旧条目先擦——strNew 改名前是空着的名字（上面查过），任何指着它的
    // 条目都是某个已删节点留下的；留着就有两条同值映射（removeNode 已经会擦，这里是第二道）。
    // **必须排在下面「接着改」那一步之前**：那一步会把某条的值改成 strNew，擦在它后面会把它误擦掉
    for (auto it = m_mapLiveToCur.begin(); it != m_mapLiveToCur.end();) {
        if (it.value() == strNew) it = m_mapLiveToCur.erase(it); else ++it;  // 20261031 ZJH 值等于新名的陈旧条目擦掉
    }
    // 20260925 ZJH B2：记下方案名 → 现名。已经改过一次的（值等于 strOld）接着改；改回方案里的原名就删掉这条
    // 20260925 ZJH P3 复查 R7：**只给方案里有的节点记**。strOld 既不是某条映射的现名、也不在装载时的名单里，
    // 或者它恰好是某个改走的旧名（映射的键）——都说明这是后来新加的节点，方案里没有它，不记
    bool bChained = false;
    // 20261031 ZJH 找值等于旧名的映射条目（之前已改过名的节点）
    for (auto it = m_mapLiveToCur.begin(); it != m_mapLiveToCur.end(); ++it) {
        if (it.value() != strOld) continue;                 // 20261031 ZJH 不是这个节点的条目，看下一条
        bChained = true;  // 20261031 ZJH 找到了：属于接着改名
        if (it.key() == strNew) m_mapLiveToCur.erase(it);   // 改回原名：不再算改过
        else it.value() = strNew;  // 20261031 ZJH 否则把现名更新成新名
        break;
    }
    // 20261031 ZJH 第一次改名且是方案里有的节点：新记一条旧名到新名的映射
    if (!bChained && m_setBaseNames.contains(strOld) && !m_mapLiveToCur.contains(strOld)) m_mapLiveToCur.insert(strOld, strNew);
    // 20260926 ZJH D1-A1：输入图登记跟着名字走（撤销改名也走这里，挪回去）。撤销次数按方案名计，改名不动它（D1-R1）
    if (m_setImagePending.remove(strOld)) m_setImagePending.insert(strNew);
    if (m_fnRenamed) m_fnRenamed(strOld, strNew);   // 20260926 ZJH P3 复查 R13：宿主把按草稿名存的表换前缀
    vision::renameInGroups(m_flow, strOld, strNew);   // 20261011 ZJH Q2d：群组成员名跟着改（撤销时反向改名同样跟着改回）
    return true;  // 20261031 ZJH 改名成功
}

// 20261031 ZJH 拍下全部节点的参数快照（名字到参数），改名命令撤销用
QHash<QString, abi::ParamSet> FlowCanvasModel::paramsSnapshot() const {
    QHash<QString, abi::ParamSet> snap;  // 20261031 ZJH 快照结果
    for (const vision::FlowNode& n : m_flow.nodes) snap.insert(n.strName, n.params);  // 20261031 ZJH 每个节点的参数整份拷一份
    return snap;  // 20261031 ZJH 返回快照
}

// 20261031 ZJH 按名字把快照里的参数整份放回，快照里没有的节点不动
void FlowCanvasModel::restoreParamsSnapshot(const QHash<QString, abi::ParamSet>& snap) {
    // 20261031 ZJH 逐个草稿节点按名字找快照
    for (vision::FlowNode& n : m_flow.nodes) {
        const auto it = snap.constFind(n.strName);          // 20261031 ZJH 快照里这个节点的参数
        if (it != snap.constEnd()) n.params = it.value();   // 整份赋回：改名那一下改写过的键原样回来
    }
}

// 20261031 ZJH 连一条边：自环、重复、成环都拒绝且不改草稿，成环时可给出环上节点
bool FlowCanvasModel::connect(const QString& strFrom, const QString& strTo, QString* pErr, QStringList* pCycleNodes) {
    if (strFrom == strTo) {   // 20260907 ZJH 自环：起点终点是同一个节点，任何 DAG 都不允许，最先判、成本最低
        // 20261031 ZJH 回填拒绝原因：自环
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "节点 %1 自环").arg(strFrom);
        return false;         // 20261031 ZJH 自环拒绝
    }
    // 20261031 ZJH 查有没有同方向同端点的边
    for (const vision::FlowEdge& e : m_flow.edges) {
        if (e.strFrom == strFrom && e.strTo == strTo) {   // 20260907 ZJH 完全相同方向、相同端点的边已经存在：拒绝重复连线
            // 20261031 ZJH 回填拒绝原因：重复连线
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "已有这条连线");
            return false;  // 20261031 ZJH 重复拒绝
        }
    }
    // 20260907 ZJH 试加边：先把这条边真的推进草稿，再用现成的 Flow::topoOrder 在"包含了这条待定边"的全图上
    // 跑一遍拓扑排序——比自己另写一套"局部可达性判断"更不容易出错，复用的是 validate() 也在用的同一套算法
    m_flow.edges.push_back(vision::FlowEdge{strFrom, strTo});
    QString strTopoErr;   // 20260907 ZJH 只是占位接走 topoOrder 的错误文案，本函数不使用它（环上节点集合另算，见 kahnRemainder）
    const QStringList lstOrder = vision::Flow::topoOrder(m_flow, &strTopoErr);  // 20261031 ZJH 在含试加边的图上求拓扑序
    if (lstOrder.size() != m_flow.nodes.size()) {   // 20260907 ZJH 拓扑序凑不齐全部节点：说明加了这条边之后图里出现了环
        if (pCycleNodes) *pCycleNodes = kahnRemainder(m_flow);   // 20260907 ZJH 调用方要看高亮集合才去算，省一次无谓计算
        m_flow.edges.pop_back();   // 20260907 ZJH 撤回试加的边：调用方看到返回 false 时，草稿必须与调用前完全一致，不留半点痕迹
        // 20261031 ZJH 回填拒绝原因：成环
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "连线会成环");
        return false;              // 20261031 ZJH 成环拒绝
    }
    return true;   // 20260907 ZJH 没有成环：边已经在上面 push_back 时写入了，这里不需要再做任何事，直接保留
}

// 20261031 ZJH 断开指定方向的一条边
bool FlowCanvasModel::disconnect(const QString& strFrom, const QString& strTo) {
    // 20261031 ZJH 线性查找这条边
    for (int i = 0; i < m_flow.edges.size(); ++i) {
        if (m_flow.edges[i].strFrom == strFrom && m_flow.edges[i].strTo == strTo) {   // 精确匹配同一方向、同一对端点
            m_flow.edges.remove(i);  // 20261031 ZJH 删掉这一条
            return true;             // 20261031 ZJH 删到了
        }
    }
    return false;   // 20260907 ZJH 没有这条边：不当异常，调用方（画布对着一根线做删除手势）按返回值自行决定是否提示
}

// 20261031 ZJH 连线后把下游的输入图键绑到上游出的图
bool FlowCanvasModel::bindImageInput(const QString& strFrom, const QString& strTo) {
    if (!m_pRegistry) return false;   // 没有注册表就问不到"谁吃图、谁出图"，安静地什么都不做
    return quartz::ui::bindImageInput(m_flow, *m_pRegistry, strFrom, strTo);  // 20261031 ZJH 交给自由函数按算子规格判断并写草稿，真改了返回真
}

// 20261031 ZJH 某节点输入图键的有效值
QString FlowCanvasModel::imageInputOf(const QString& strName) const {
    // 20260926 ZJH D1-A1：有效值（见头文件）。连线绑定判「本来就对」、删节点判「谁在读它的图」都靠它，读草稿会拿装载时的旧值
    return effectiveParam(strName, kImageFromKey).toString();
}

// 20261031 ZJH 有效流程：有方案流程就合并，没有就是草稿
vision::Flow FlowCanvasModel::effectiveFlow() const {
    const vision::Flow* pLive = liveFlow();         // 20261031 ZJH 当前工位的方案流程
    return pLive ? flowForApply(*pLive) : m_flow;   // 20260926 ZJH D1-A1：没注入方案流程（测试、宿主没接）时退回草稿，与原先一致
}

// 20261031 ZJH 某节点的有效参数（与合并流程同口径）
abi::ParamSet FlowCanvasModel::effectiveParams(const QString& strCur) const {
    if (!m_flow.node(strCur)) return abi::ParamSet();   // 20260926 ZJH 草稿里没有这个节点：空集
    const vision::Flow* pLive = liveFlow();           // 20261031 ZJH 当前工位的方案流程
    if (!pLive) return m_flow.node(strCur)->params;   // 没有方案流程：草稿就是有效值
    // 20260926 ZJH 整份合并再取这一个节点：解析规则只在 flowForApply 一处，不另写一份（两份迟早会走岔）。流程只有几十个节点，开销可忽略
    const vision::Flow merged = flowForApply(*pLive);
    const vision::FlowNode* pNode = merged.node(strCur);  // 20261031 ZJH 合并结果里的这个节点
    return pNode ? pNode->params : abi::ParamSet();       // 20261031 ZJH 节点不在则返回空集
}

// 20261031 ZJH 某节点某个键的有效值
QVariant FlowCanvasModel::effectiveParam(const QString& strCur, const QString& strKey) const {
    const abi::ParamSet params = effectiveParams(strCur);                 // 20261031 ZJH 先取整份有效参数
    return params.contains(strKey) ? params.value(strKey) : QVariant();   // 没有这个键 → invalid（与「值是空串」区分开）
}

// 20261031 ZJH 方案侧撤销过这个节点登记的次数（按方案名计）
int FlowCanvasModel::imageDropSeq(const QString& strCur) const {
    const QString strLive = liveNameOf(strCur);  // 20261031 ZJH 换成方案名
    return strLive.isEmpty() ? 0 : m_mapImageDropSeq.value(strLive, 0);   // 新节点：方案里没有它，没人能从方案侧改它
}

// 20261031 ZJH 方案侧改了某方案节点的输入图键：撤掉草稿对应节点的登记并计数
void FlowCanvasModel::dropImagePendingLive(const QString& strLive) {
    const QString strCur = curNameOf(strLive);  // 20261031 ZJH 这个方案节点在草稿里现在的名字
    // 20260926 ZJH D1-R1：草稿里叫这个名字的**正是**这个方案节点才撤它的登记——方案节点在草稿里被删了、名字被别的节点改名占了时，
    // curNameOf 给回的是那个别的节点，撤了就误伤
    if (liveNameOf(strCur) == strLive) m_setImagePending.remove(strCur);
    ++m_mapImageDropSeq[strLive];   // 节点在草稿里被删着也照计：撤销删除时据此不复活登记
}

// 20261031 ZJH 按草稿名撤登记：已有节点换成方案名走计数那条路
void FlowCanvasModel::dropImagePending(const QString& strCur) {
    const QString strLive = liveNameOf(strCur);  // 20261031 ZJH 换成方案名，新节点为空
    if (strLive.isEmpty()) { m_setImagePending.remove(strCur); return; }   // 新节点：只撤登记（没有方案侧写入可言）
    dropImagePendingLive(strLive);               // 20261031 ZJH 已有节点：撤登记并计一次
}

// 20261031 ZJH 登记过的输入图键里有没有与方案此刻有效值不同的
bool FlowCanvasModel::pendingDiffersFromLive(const vision::Flow& liveFlow) const {
    // 20261031 ZJH 逐个检查登记了的草稿节点
    for (const QString& strCur : m_setImagePending) {
        const vision::FlowNode* pCur = m_flow.node(strCur);             // 20261031 ZJH 草稿里的这个节点
        if (!pCur || !pCur->params.contains(kImageFromKey)) continue;   // 草稿里没有这个键：flowForApply 也不会盖
        const QString strLive = liveTargetOf(strCur, liveFlow, nullptr);  // 20261031 ZJH 方案里对应的节点名
        if (strLive.isEmpty()) continue;   // 20260926 ZJH 新节点：整份用草稿，脏不脏由 dirty() 管
        abi::ParamSet liveParams = liveFlow.node(strLive)->params;        // 20261031 ZJH 方案节点参数的副本
        if (!m_mapLiveToCur.isEmpty()) vision::rewriteNodeRefs(pCur->strType, liveParams, m_mapLiveToCur, m_pRegistry);   // 换成草稿名再比
        // 20260927 ZJH ②：比**有效值**——方案里没写 imageFrom（按缺省在跑）与草稿里写成同一个缺省值是一回事，不必为此重建运行
        const QString strLiveEff = vision::effectiveRefValue(pCur->strType, liveParams, kImageFromKey, m_pRegistry);
        if (pCur->params.value(kImageFromKey).toString() != strLiveEff) return true;  // 20261031 ZJH 草稿值与方案有效值不同：要同步
    }
    return false;  // 20261031 ZJH 全都一致
}

// 20261031 ZJH 草稿里某节点某键的原值，不经方案合并
QVariant FlowCanvasModel::draftParam(const QString& strCur, const QString& strKey) const {
    const vision::FlowNode* pNode = m_flow.node(strCur);  // 20261031 ZJH 草稿里的这个节点
    return (pNode && pNode->params.contains(strKey)) ? pNode->params.value(strKey) : QVariant();  // 20261031 ZJH 节点或键不在都返回 invalid
}

// 20261031 ZJH 写草稿里某节点的一个键，传 invalid 表示删掉这个键（撤销用）
bool FlowCanvasModel::setDraftParam(const QString& strCur, const QString& strKey, const QVariant& value) {
    vision::FlowNode* pNode = m_flow.node(strCur);  // 20261031 ZJH 草稿里的这个节点
    if (!pNode) return false;                       // 20261031 ZJH 节点不在：没写成
    // 20261031 ZJH 有效值：直接写这个键
    if (value.isValid()) {
        pNode->params.set(strKey, value);           // 20261031 ZJH 写入或覆盖
        return true;  // 20261031 ZJH 写成
    }
    // 20260926 ZJH D1-A1：invalid = 原先没有这个键，撤销要把它删掉而不是写一个空串（空串会让节点「没有输入图」）。
    // ParamSet 是插件 ABI，没有删键接口，这里按整份重建
    QVariantMap map = pNode->params.toMap();
    map.remove(strKey);  // 20261031 ZJH 去掉要删的键
    abi::ParamSet rebuilt;  // 20261031 ZJH 用剩下的键重建参数集
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) rebuilt.set(it.key(), it.value());  // 20261031 ZJH 逐键写回
    pNode->params = rebuilt;  // 20261031 ZJH 换成重建后的参数集
    return true;              // 20261031 ZJH 删成
}

// 20261031 ZJH 直接写某节点的输入图键（撤销时放回旧值）
bool FlowCanvasModel::setImageInput(const QString& strName, const QString& strKey) {
    vision::FlowNode* pNode = m_flow.node(strName);  // 20261031 ZJH 草稿里的这个节点
    if (!pNode) return false;                        // 20261031 ZJH 节点不在：没写成
    pNode->params.set(QStringLiteral("imageFrom"), strKey);  // 20261031 ZJH 写输入图键
    return true;  // 20261031 ZJH 写成
}

// 20261031 ZJH 停用或启用一个节点（只改草稿）
bool FlowCanvasModel::setNodeEnabled(const QString& strName, bool bEnabled) {
    vision::FlowNode* pNode = m_flow.node(strName);  // 20261031 ZJH 草稿里的这个节点
    if (!pNode) return false;   // 20260918 ZJH 节点不存在：不当异常，调用方按返回值决定要不要提示（同 setNodeParams）
    pNode->bEnabled = bEnabled;                      // 20261031 ZJH 记下启用标志，引擎据此跳过停用节点
    return true;                // 20261031 ZJH 值没变也算成功
}

// 20261031 ZJH 把一组参数逐键写进某节点的草稿参数（粘贴参数用）
bool FlowCanvasModel::setNodeParams(const QString& strName, const abi::ParamSet& params) {
    vision::FlowNode* pNode = m_flow.node(strName);  // 20261031 ZJH 草稿里的这个节点
    if (!pNode) return false;   // 20260907 ZJH 节点不存在：不当异常，调用方按返回值决定要不要提示
    // 20260907 ZJH 逐键覆盖：只更新 params 里出现过的键，目标节点原有的其它键（含未知键）原样保留。
    // 整份 pNode->params = params 会把它们一起丢掉，那在"粘贴参数到同类型但版本略不同的节点"时就是丢配置
    for (const QString& strKey : params.keys()) {
        pNode->params.set(strKey, params.value(strKey));  // 20261031 ZJH 写入或覆盖这一键
    }
    return true;  // 20261031 ZJH 写成
}

// 20261031 ZJH 拖动后把画布坐标写回草稿节点
void FlowCanvasModel::moveNode(const QString& strName, double dX, double dY) {
    vision::FlowNode* pNode = m_flow.node(strName);  // 20261031 ZJH 草稿里的这个节点
    if (!pNode) return;   // 20260907 ZJH 节点不存在：安静忽略——正常拖拽路径下落点节点必然存在，这里只是防御
    pNode->dPosX = dX;    // 20260907 ZJH 直接覆盖为画布当前坐标，不做吸附/取整/边界钳制（那是场景层的职责，不是模型的）
    pNode->dPosY = dY;    // 20261031 ZJH 纵坐标，规则同上一行
}

// 20261031 ZJH 按拓扑深度分层自动摆放全部节点（公式见头文件）
void FlowCanvasModel::autoLayout() {
    QString strErr;   // 20260907 ZJH 只用于接住 topoOrder 的错误文案，本函数成环时直接放弃排布，不展示这句文案
    const QStringList lstOrder = vision::Flow::topoOrder(m_flow, &strErr);  // 20261031 ZJH 拓扑序，成环时凑不齐全部节点
    if (lstOrder.size() != m_flow.nodes.size()) return;   // 20260907 ZJH 成环排不出"深度"这个概念：正常路径 connect() 已经挡住成环，这里只防御外部直接塞进来的非法 Flow
    // 20260907 ZJH depth(n) = 所有前驱 depth 的最大值 + 1，无前驱为 0；按 lstOrder（拓扑序）顺序递推，
    // 保证算到某个节点时它的每一个前驱都已经在前面处理过、mapDepth 里已经有值，不会读到空洞
    QMap<QString, int> mapDepth;
    // 20261031 ZJH 按拓扑序递推每个节点的深度
    for (const QString& strName : lstOrder) {
        int nDepth = 0;   // 20260907 ZJH 没有前驱（源头节点）时保持 0
        // 20261031 ZJH 遍历它的全部前驱
        for (const QString& strPred : m_flow.predecessors(strName)) {
            nDepth = std::max(nDepth, mapDepth.value(strPred, 0) + 1);   // 取所有前驱里最长的那条链
        }
        mapDepth[strName] = nDepth;  // 20261031 ZJH 记下这个节点的深度
    }
    // 20260907 ZJH 同一 depth 内按 lstOrder 出现的先后编 row 号（0,1,2…），纵向错开摆放；mapNextRow 记录
    // "这一层下一个可用的 row 是几"，每分配一个就自增，天然保证同层内 row 号互不相同
    QMap<int, int> mapNextRow;
    // 20261031 ZJH 按拓扑序给每个节点分配层内行号并写坐标
    for (const QString& strName : lstOrder) {
        const int nDepth = mapDepth.value(strName, 0);  // 20261031 ZJH 这个节点所在的层
        const int nRow = mapNextRow.value(nDepth, 0);   // 20261031 ZJH 本层下一个可用行号
        mapNextRow[nDepth] = nRow + 1;                  // 20261031 ZJH 本层行号往后挪一位
        vision::FlowNode* pNode = m_flow.node(strName);  // 20261031 ZJH 要写坐标的节点
        if (pNode) {   // 20260907 ZJH lstOrder 里的名字都来自 m_flow 本身，理论上 node() 必命中，判空只是防御
            pNode->dPosX = 40.0 + nDepth * 200.0;   // 20260907 ZJH 简报给定公式：深度每加一层，横向右移 200px，起点留 40px 边距
            pNode->dPosY = 40.0 + nRow * 120.0;     // 同层内每多一行，纵向下移 120px
        }
    }
}

// ---------------------------------------------------------------- 20260914 ZJH M1-T7：原位还原接口（命令层用）

int FlowCanvasModel::nodeIndex(const QString& strName) const {
    // 20261031 ZJH 线性查找，找到即返回下标
    for (int i = 0; i < m_flow.nodes.size(); ++i) if (m_flow.nodes[i].strName == strName) return i;
    return -1;   // 不在
}

// 20261031 ZJH 某条边在草稿边表里的下标
int FlowCanvasModel::edgeIndex(const QString& strFrom, const QString& strTo) const {
    // 20261031 ZJH 线性查找同方向同端点的边
    for (int i = 0; i < m_flow.edges.size(); ++i) {
        if (m_flow.edges[i].strFrom == strFrom && m_flow.edges[i].strTo == strTo) return i;  // 20261031 ZJH 找到即返回下标
    }
    return -1;   // 不在
}

QVector<vision::FlowGroup> FlowCanvasModel::groups() const { return vision::flowGroups(m_flow); }   // 20261011 ZJH Q2d

void FlowCanvasModel::setGroups(const QVector<vision::FlowGroup>& vecGroups) { vision::setFlowGroups(m_flow, vecGroups); }   // 20261011 ZJH Q2d

// 20261031 ZJH 读某条边的分支标记
QString FlowCanvasModel::edgeBranch(const QString& strFrom, const QString& strTo) const {
    const int nIdx = edgeIndex(strFrom, strTo);                         // 20261011 ZJH 这条边的下标
    return nIdx < 0 ? QString() : m_flow.edges.at(nIdx).strBranch;      // 20261011 ZJH 没有这条边：当普通边
}

// 20261031 ZJH 改某条边的分支标记，非法时不改并说明原因
bool FlowCanvasModel::setEdgeBranch(const QString& strFrom, const QString& strTo, const QString& strBranch, QString* pErr) {
    const int nIdx = edgeIndex(strFrom, strTo);   // 20261011 ZJH 这条边的下标
    // 20261031 ZJH 没有这条边
    if (nIdx < 0) {
        // 20261031 ZJH 回填拒绝原因：没有连线
        if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "「%1」→「%2」之间没有连线").arg(strFrom, strTo);
        return false;  // 20261031 ZJH 没有这条边，拒绝
    }
    // 20261031 ZJH 要设成某个分支标记（空串 = 改回普通边，不用核）
    if (!strBranch.isEmpty()) {
        // 20261011 ZJH 只认默认支一种标记；默认支只能从条件节点连出（别的节点没有「成立 / 不成立」可言）
        if (strBranch != QLatin1String(vision::kBranchElse)) {
            // 20261031 ZJH 回填拒绝原因：标记认不出
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "分支「%1」认不出").arg(strBranch);
            return false;  // 20261031 ZJH 认不出，拒绝
        }
        const vision::FlowNode* pFrom = m_flow.node(strFrom);   // 20261011 ZJH 起点节点
        if (!pFrom || pFrom->strType != QLatin1String("Condition")) {   // i18n: skip（算子类型名）
            // 20261031 ZJH 回填拒绝原因：起点不是条件
            if (pErr) *pErr = QCoreApplication::translate("quartz::ui::FlowCanvasModel", "默认支只能从条件节点连出：「%1」不是条件").arg(strFrom);
            return false;                       // 20261031 ZJH 起点不是条件，拒绝
        }
    }
    m_flow.edges[nIdx].strBranch = strBranch;   // 20261011 ZJH 原位改标记：边的下标不动（首前驱不变）
    return true;  // 20261031 ZJH 改成
}

// 20261031 ZJH 撤销删节点：把节点连同它的边放回原下标
bool FlowCanvasModel::restoreNode(const vision::FlowNode& node, int nIndex, const QVector<QPair<vision::FlowEdge, int>>& vecEdges) {
    if (m_flow.node(node.strName) != nullptr) return false;   // 名字已被占：不产生两个同名节点，一字不改
    // 20260914 ZJH 下标越界（草稿在删除之后又被别的命令缩短了——正常倒放不会，防御）就追加到末尾
    if (nIndex < 0 || nIndex > m_flow.nodes.size()) m_flow.nodes.push_back(node);
    else m_flow.nodes.insert(nIndex, node);                   // 20261031 ZJH 下标有效：插回原位
    for (const auto& pr : vecEdges) restoreEdge(pr.first, pr.second);   // 升序逐条放回，前面的先落位后面的下标才对
    return true;  // 20261031 ZJH 放回成功
}

// 20261031 ZJH 撤销删边：把边放回原下标，越界则追加
bool FlowCanvasModel::restoreEdge(const vision::FlowEdge& edge, int nIndex) {
    if (edgeIndex(edge.strFrom, edge.strTo) >= 0) return false;   // 已存在同方向同端点的边：不重复放
    if (nIndex < 0 || nIndex > m_flow.edges.size()) m_flow.edges.push_back(edge);  // 20261031 ZJH 下标越界：追加到末尾
    else m_flow.edges.insert(nIndex, edge);                       // 20261031 ZJH 下标有效：插回原位
    return true;  // 20261031 ZJH 放回成功
}

// 20261031 ZJH 整份还原某节点参数（撤销逐键覆盖用）
bool FlowCanvasModel::restoreNodeParams(const QString& strName, const abi::ParamSet& params) {
    vision::FlowNode* pNode = m_flow.node(strName);  // 20261031 ZJH 草稿里的这个节点
    if (!pNode) return false;                        // 20261031 ZJH 节点不在：没还原
    pNode->params = params;   // 整份赋值：撤销"逐键覆盖"必须连带清掉覆盖时带进来的新键
    return true;              // 20261031 ZJH 还原成功
}

// 20261031 ZJH 草稿合法性检查（结构，有注册表时再查类型），不合法时 pErr 写原因
bool FlowCanvasModel::validate(QString* pErr) const {
    // 20260907 ZJH 转调 Flow::validate：m_pRegistry 非空时连类型是否已注册也一并查，为空时只查结构
    // （名字非空、名字唯一、边端点存在、无自环、无环），语义与 Flow::validate 本身完全一致，不重复实现
    return vision::Flow::validate(m_flow, m_pRegistry, pErr);
}

}
