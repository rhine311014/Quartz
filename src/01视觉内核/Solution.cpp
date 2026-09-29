#include "Solution.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：setParam / replaceFlow 记审计（谁把什么从 A 改成 B）
#include "FileFormat.h"   // 20260927 ZJH ②-V1：文件格式版本比本程序新就拒绝
#include "FlowDiff.h"     // 20260927 ZJH ④：replaceFlow 审计写逐项差异
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P6：穴位改动的审计摘要
#include "Paths.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace quartz::vision {
namespace {
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("stations"), QStringLiteral("cameras"), QStringLiteral("comm"), QStringLiteral("link"), QStringLiteral("assets")};
}

bool Solution::fromJson(const QJsonObject& o, QString* pErr) {
    // 20260927 ZJH ②-V1：更新版本的程序存的文件不打开——不认识的新语义会被塞进 extra 静默丢掉照跑（见 FileFormat.h）
    if (formatTooNew(o, QStringLiteral("方案 / 流程文件"), pErr)) return false;
    nVersion = o.value(QStringLiteral("version")).toInt(1);
    strName = o.value(QStringLiteral("name")).toString();
    stations.clear();
    const QJsonArray arr = o.value(QStringLiteral("stations")).toArray();
    for (int i = 0; i < arr.size(); ++i) {
        StationDef def;
        QString strErr;
        if (!def.fromJson(arr.at(i).toObject(), &strErr)) { if (pErr) *pErr = QStringLiteral("stations[%1]: %2").arg(i).arg(strErr); return false; }
        for (const StationDef& other : stations) {
            if (other.strName == def.strName) { if (pErr) *pErr = QStringLiteral("工位名重复：%1").arg(def.strName); return false; }
        }
        stations.push_back(def);
    }
    cameras = o.value(QStringLiteral("cameras")).toObject();
    comm = o.value(QStringLiteral("comm")).toObject();
    link = o.value(QStringLiteral("link")).toObject();
    assets = o.value(QStringLiteral("assets")).toObject();
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!kKnown.contains(it.key())) extra.insert(it.key(), it.value());
    m_bDirty = false;
    return true;
}

QJsonObject Solution::toJson() const {
    QJsonObject o = extra;
    // 20260927 ZJH ②-V1：写出的就是本程序的格式，版本号也写本程序的（旧版文件读进来再存，格式已是本程序的）
    o.insert(QStringLiteral("version"), kFileFormatVersion);
    o.insert(QStringLiteral("name"), strName);
    QJsonArray arr;
    for (const StationDef& def : stations) arr.push_back(def.toJson());
    o.insert(QStringLiteral("stations"), arr);
    o.insert(QStringLiteral("cameras"), cameras);
    o.insert(QStringLiteral("comm"), comm);
    // 20260914 ZJH HC7：link 段**只在非空时写出**，与上面几个无条件写的不一样。
    // 无条件写的话，每一个既有方案文件下次保存都会凭空多出一个 "link": {}——
    // 出货方案的 diff 里多一行没有任何含义的噪声，而单机方案本来就不该有这个段
    if (!link.isEmpty()) o.insert(QStringLiteral("link"), link);
    o.insert(QStringLiteral("assets"), assets);
    return o;
}

bool Solution::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QStringLiteral("打不开方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QStringLiteral("方案 JSON 无效：%1 @%2").arg(parseErr.errorString()).arg(parseErr.offset);
        return false;
    }
    return fromJson(doc.object(), pErr);
}

bool Solution::save(const QString& strPath, QString* pErr) {
    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：盘上是更新版本存的，不盖（所有写方案 / 流程的出口一次守住）
    if (!foundation::Paths::ensureDir(QFileInfo(strPath).absolutePath(), pErr)) return false;
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QStringLiteral("写不了方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != bytes.size()) { if (pErr) *pErr = QStringLiteral("方案文件写入不完整：%1").arg(strPath); return false; }
    // 20260903 ZJH 终审 M12：write() 只是把字节交给 QFile 的写缓冲，磁盘满、网络盘断开、U 盘拔掉这类错误往往要到
    // flush/close 才现形。原来写完直接 close() 不看返回值、照样 return true 并清脏标记——用户以为存上了，文件其实
    // 是半截的，而脏标记一清，关窗时连「要不要保存」都不会再问。方案存网络盘或 U 盘是产线常规做法，这是真会丢数据。
    // QFileDevice::close() 只在 flush 与引擎关闭都成功时才 unsetError()，所以关完再查 error() 能同时兜住这两种失败
    const bool bFlushed = f.flush();
    f.close();
    if (!bFlushed || f.error() != QFileDevice::NoError) {
        if (pErr) *pErr = QStringLiteral("方案文件落盘失败：%1（%2）").arg(strPath, f.errorString());
        return false;   // 20260903 ZJH 失败不清脏标记：内存里的改动还没安全落盘，方案就还是脏的
    }
    m_bDirty = false;
    return true;
}

StationDef* Solution::station(const QString& strStation) {
    for (StationDef& d : stations) if (d.strName == strStation) return &d;
    return nullptr;
}

const StationDef* Solution::station(const QString& strStation) const {
    for (const StationDef& d : stations) if (d.strName == strStation) return &d;
    return nullptr;
}

bool Solution::setParam(const QString& strStation, const QString& strNode, const QString& strKey, const QVariant& value,
                        const ToolRegistry& registry, QString* pErr, QStringList* pCorrections) {
    StationDef* pStation = station(strStation);
    if (!pStation) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }
    FlowNode* pNode = pStation->flow.node(strNode);
    if (!pNode) { if (pErr) *pErr = QStringLiteral("工位 %1 没有节点 %2").arg(strStation, strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);
    if (vecSpecs.isEmpty()) {
        // 20260903 ZJH 终审 M12：「插件没加载」与「这个算子本来就没有参数」是两种完全不同的处境——前者要去插件面板
        // 看指纹为什么不符，后者是用户点错了节点。合成一句「未登记或没有参数」等于把排查方向留给读的人猜
        if (pErr) *pErr = registry.has(pNode->strType) ? QStringLiteral("类型 %1 没有任何参数").arg(pNode->strType)
                                                       : QStringLiteral("类型 %1 未登记：算子插件没加载（看插件面板的跳过原因）").arg(pNode->strType);
        return false;
    }
    bool bKnown = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnown = true; break; }
    if (!bKnown) { if (pErr) *pErr = QStringLiteral("节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    const QVariant varOld = pNode->params.value(strKey);   // 20260915 ZJH 审计要"从 A"，改之前先记下
    abi::ParamSet params = pNode->params;
    params.set(strKey, value);
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 20260903 ZJH 拒绝时方案不变（validate 保证 io 不动）
    pNode->params = params;
    m_bDirty = true;
    // 20260925 ZJH A3c：**用户动过这个节点的参数 = 确认过它在本配方里的设定**，撤掉「本配方尚未设定」标记。
    // 标记是换型合成时打的（流程后来加的节点、旧配方里没有它 → 按缺省补齐）。只有这里撤：
    // 存盘时 extractRecipe 会跳过仍带标记的节点，缺省值不会被当成"这份配方的设定"写回去
    pNode->extra.remove(QStringLiteral("recipeUnset"));
    // 20260915 ZJH M8-T1：审计——谁在何时把哪个参数从 A 改成 B（用户名由 Audit 上下文补）。记的是修正后的值
    // 20260928 ZJH ⑤b P6（R11）：穴位是一整段 JSON，照原样记看不懂——记摘要「6 个穴」→「5 个穴（删 3 号）」
    if (strKey == QLatin1String("cavities")) {
        const CavityChange chg = cavityChangeSummary(varOld.toString(), params.value(strKey).toString());
        foundation::Audit::record(QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, strKey), chg.strFrom, chg.strTo);
    } else {
        foundation::Audit::record(QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, strKey), varOld.toString(), params.value(strKey).toString());
    }
    if (m_paramChanged) m_paramChanged(strStation, strNode, strKey, params.value(strKey));   // 回调拿到的是修正后的值
    return true;
}

bool Solution::setStationCalibration(const QString& strStation, const QString& strCalibPath, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }
    pDef->strCalibration = strCalibPath;
    m_bDirty = true;   // 关窗自动存要带上它，否则下次开机标定又没了
    return true;
}

bool Solution::setNodeExtra(const QString& strStation, const QString& strNode, const QString& strKey, const QJsonValue& value, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }
    // 20260914 ZJH 按名字在 nodes 里找，不新建：拼错名字不该凭空多出一个节点
    for (FlowNode& node : pDef->flow.nodes) {
        if (node.strName != strNode) continue;
        node.extra.insert(strKey, value);
        m_bDirty = true;   // 不置脏的话关窗自动存会跳过，用户勾了半天下次开机全没了
        return true;
    }
    if (pErr) *pErr = QStringLiteral("节点不存在：%1").arg(strNode);
    return false;
}

bool Solution::replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20260907 ZJH 未知工位：不是编辑器正常能走到的路径，拒绝并说明
    if (!pDef) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }
    // 20260907 ZJH 先校验后替换：validate 失败时 pDef->flow 一个字节都没动，调用方可以放心继续编辑草稿
    if (!Flow::validate(flow, &registry, pErr)) return false;
    const QString strBefore = QStringLiteral("%1 节点 / %2 边").arg(pDef->flow.nodes.size()).arg(pDef->flow.edges.size());
    // 20260927 ZJH ④（用户 09-27「跳过状态必须纳入审计」）：改后一栏带逐项差异——停用 / 启用、新增条件节点、改名同步改写的引用、
    // 远程推流程，节点数与边数都可能不变，原先只记数量等于什么都没记。差异在替换**之前**算（要拿旧流程比）
    const QString strDiff = flowAuditText(pDef->flow, flow, &registry);
    pDef->flow = flow;
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("流程 %1").arg(strStation), strBefore,
                              QStringLiteral("%1 节点 / %2 边：%3").arg(flow.nodes.size()).arg(flow.edges.size()).arg(strDiff));   // 20260915 ZJH M8-T1
    if (m_flowChanged) m_flowChanged(strStation);   // 20260907 ZJH 回调在调用线程同步执行（界面线程）
    return true;
}

Solution Solution::makeEmpty(const QString& strName) {
    Solution s;
    s.strName = strName;
    return s;
}

Solution Solution::makeDefault() {
    Solution s;
    s.strName = QStringLiteral("示例线");
    StationDef def;
    def.strName = QStringLiteral("工位1");
    def.lstCameras << QStringLiteral("Sim1");
    def.trigger = TriggerMode::Continuous;
    FlowNode node;
    node.strName = QStringLiteral("模板");
    node.strType = QStringLiteral("Template");
    def.flow.nodes.push_back(node);
    s.stations.push_back(def);
    return s;
}

QString Solution::defaultPath() { return foundation::Paths::recipes() + QStringLiteral("/default.json"); }

}
