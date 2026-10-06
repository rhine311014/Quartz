#include "Solution.h"
#include "Audit.h"   // 20260915 ZJH M8-T1：setParam / replaceFlow 记审计（谁把什么从 A 改成 B）
#include "FileFormat.h"   // 20260927 ZJH ②-V1：文件格式版本比本程序新就拒绝
#include "FlowDiff.h"     // 20260927 ZJH ④：replaceFlow 审计写逐项差异
#include "InstanceRegions.h"   // 20260928 ZJH ⑤b P6：穴位改动的审计摘要
#include "Paths.h"
#include "StationFrameSource.h"   // 20260929 ZJH M9 C4：绑定校验要知道工位的图像来源（文件来源不开相机）
#include <QMap>                   // 20260929 ZJH M9 C4：绑定校验按相机分组
#include <QSet>                   // 20260929 ZJH M9 C4：绑定相机查重
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QCoreApplication>   // 20260930 ZJH P6：界面文字的翻译（QCoreApplication::translate）

namespace quartz::vision {

// 20260930 ZJH 见头文件
QString auditValueText(const QVariant& value) {
    const int nType = value.typeId();   // 按实际装的类型分：只有复合值要换写法
    if (nType == QMetaType::QVariantMap || nType == QMetaType::QVariantList || nType == QMetaType::QVariantHash) {
        // QJsonDocument 的对象按键名排序输出——改前改后两栏逐字可比；紧凑格式，一行审计不被换行拆开
        return QString::fromUtf8(QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact));
    }
    return value.toString();   // 标量（数、文本、布尔）照原样
}

namespace {
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("stations"), QStringLiteral("cameras"), QStringLiteral("comm"), QStringLiteral("link"), QStringLiteral("assets"),
                           QStringLiteral("io"),    // 20260929 ZJH M9 C6b
                           QStringLiteral("align")};   // 20261005 ZJH BV 对位 P1-3：对位结构配置段
}

bool Solution::fromJson(const QJsonObject& o, QString* pErr) {
    // 20260927 ZJH ②-V1：更新版本的程序存的文件不打开——不认识的新语义会被塞进 extra 静默丢掉照跑（见 FileFormat.h）
    if (formatTooNew(o, QCoreApplication::translate("Solution", "方案 / 流程文件"), pErr)) return false;
    nVersion = o.value(QStringLiteral("version")).toInt(1);
    strName = o.value(QStringLiteral("name")).toString();
    stations.clear();
    const QJsonArray arr = o.value(QStringLiteral("stations")).toArray();
    for (int i = 0; i < arr.size(); ++i) {
        StationDef def;
        QString strErr;
        if (!def.fromJson(arr.at(i).toObject(), &strErr)) { if (pErr) *pErr = QStringLiteral("stations[%1]: %2").arg(i).arg(strErr); return false; }
        for (const StationDef& other : stations) {
            if (other.strName == def.strName) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位名重复：%1").arg(def.strName); return false; }
        }
        stations.push_back(def);
    }
    cameras = o.value(QStringLiteral("cameras")).toObject();
    comm = o.value(QStringLiteral("comm")).toObject();
    link = o.value(QStringLiteral("link")).toObject();
    io = o.value(QStringLiteral("io")).toObject();   // 20260929 ZJH M9 C6b
    align = o.value(QStringLiteral("align")).toObject();   // 20261005 ZJH BV 对位 P1-3：原样取，解释交给 AlignConfig::fromJson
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
    if (!io.isEmpty()) o.insert(QStringLiteral("io"), io);   // 20260929 ZJH M9 C6b：同 link，空段不写
    if (!align.isEmpty()) o.insert(QStringLiteral("align"), align);   // 20261005 ZJH BV 对位 P1-3：同 link，空段不写（老方案存盘逐字不变）
    o.insert(QStringLiteral("assets"), assets);
    return o;
}

bool Solution::load(const QString& strPath, QString* pErr) {
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "打不开方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &parseErr);
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        if (pErr) *pErr = QCoreApplication::translate("Solution", "方案 JSON 无效：%1 @%2").arg(parseErr.errorString()).arg(parseErr.offset);
        return false;
    }
    return fromJson(doc.object(), pErr);
}

bool Solution::save(const QString& strPath, QString* pErr) {
    if (refuseOverwriteNewer(strPath, pErr)) return false;   // 20260927 ZJH ② 复查 C15：盘上是更新版本存的，不盖（所有写方案 / 流程的出口一次守住）
    if (!foundation::Paths::ensureDir(QFileInfo(strPath).absolutePath(), pErr)) return false;
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "写不了方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != bytes.size()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "方案文件写入不完整：%1").arg(strPath); return false; }
    // 20260903 ZJH 终审 M12：write() 只是把字节交给 QFile 的写缓冲，磁盘满、网络盘断开、U 盘拔掉这类错误往往要到
    // flush/close 才现形。原来写完直接 close() 不看返回值、照样 return true 并清脏标记——用户以为存上了，文件其实
    // 是半截的，而脏标记一清，关窗时连「要不要保存」都不会再问。方案存网络盘或 U 盘是产线常规做法，这是真会丢数据。
    // QFileDevice::close() 只在 flush 与引擎关闭都成功时才 unsetError()，所以关完再查 error() 能同时兜住这两种失败
    const bool bFlushed = f.flush();
    f.close();
    if (!bFlushed || f.error() != QFileDevice::NoError) {
        if (pErr) *pErr = QCoreApplication::translate("Solution", "方案文件落盘失败：%1（%2）").arg(strPath, f.errorString());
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
    if (!pStation) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    FlowNode* pNode = pStation->flow.node(strNode);
    if (!pNode) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位 %1 没有节点 %2").arg(strStation, strNode); return false; }
    const QVector<abi::ParamSpec> vecSpecs = registry.paramSpecs(pNode->strType);
    if (vecSpecs.isEmpty()) {
        // 20260903 ZJH 终审 M12：「插件没加载」与「这个算子本来就没有参数」是两种完全不同的处境——前者要去插件面板
        // 看指纹为什么不符，后者是用户点错了节点。合成一句「未登记或没有参数」等于把排查方向留给读的人猜
        if (pErr) *pErr = registry.has(pNode->strType) ? QCoreApplication::translate("Solution", "类型 %1 没有任何参数").arg(pNode->strType)
                                                       : QCoreApplication::translate("Solution", "类型 %1 未登记：算子插件没加载（看插件面板的跳过原因）").arg(pNode->strType);
        return false;
    }
    bool bKnown = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnown = true; break; }
    if (!bKnown) { if (pErr) *pErr = QCoreApplication::translate("Solution", "节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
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
        // 20260930 ZJH 值文本改走 auditValueText：ROI 这类 QVariantMap 原先 toString 得空串，框挪到哪审计里看不出来
        foundation::Audit::record(QStringLiteral("参数 %1/%2.%3").arg(strStation, strNode, strKey), auditValueText(varOld), auditValueText(params.value(strKey)));
    }
    if (m_paramChanged) m_paramChanged(strStation, strNode, strKey, params.value(strKey));   // 回调拿到的是修正后的值
    return true;
}

bool Solution::setStationCalibration(const QString& strStation, const QString& strCalibPath, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QStringLiteral("工位不存在：%1").arg(strStation); return false; }   // 20260930 ZJH P6h：只进日志 / 无头标准输出，句子留中文（P6-j）（i18n: skip）
    pDef->strCalibration = strCalibPath;
    m_bDirty = true;   // 关窗自动存要带上它，否则下次开机标定又没了
    return true;
}

bool Solution::setNodeExtra(const QString& strStation, const QString& strNode, const QString& strKey, const QJsonValue& value, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    // 20260914 ZJH 按名字在 nodes 里找，不新建：拼错名字不该凭空多出一个节点
    for (FlowNode& node : pDef->flow.nodes) {
        if (node.strName != strNode) continue;
        node.extra.insert(strKey, value);
        m_bDirty = true;   // 不置脏的话关窗自动存会跳过，用户勾了半天下次开机全没了
        return true;
    }
    if (pErr) *pErr = QCoreApplication::translate("Solution", "节点不存在：%1").arg(strNode);
    return false;
}

bool Solution::replaceFlow(const QString& strStation, const Flow& flow, const ToolRegistry& registry, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20260907 ZJH 未知工位：不是编辑器正常能走到的路径，拒绝并说明
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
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

bool Solution::replaceLayout(const QString& strStation, const Flow& flow, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20261004 ZJH 未知工位：同 replaceFlow，拒绝并说明
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    bool bChanged = false;   // 真有坐标变了才置脏（拖出去又拖回原位不算改动）
    for (const FlowNode& src : flow.nodes) {
        FlowNode* pNode = pDef->flow.node(src.strName);   // 按名字对：方案里没有的节点是结构改动，归 replaceFlow，这里略过
        if (!pNode) continue;
        if (pNode->dPosX == src.dPosX && pNode->dPosY == src.dPosY) continue;   // 没挪：不动
        pNode->dPosX = src.dPosX;   // 只抄坐标：参数、边、启用、extra 一概不碰
        pNode->dPosY = src.dPosY;
        bChanged = true;
    }
    // 置脏让关窗照常存盘；不记审计、不发 flowChanged（坐标不参与运行，见头文件）
    if (bChanged) m_bDirty = true;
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

namespace quartz::vision {
namespace {
// 20260929 ZJH M9 C4：工位触发的审计摘要（模式与边沿用 JSON 里的英文名，现场对照方案文件看得懂）
QString triggerSummary(TriggerMode mode, const QString& strActivation, int nDelayUs, int nTimeoutMs) {
    return QStringLiteral("%1 · %2 · 延时 %3 µs · 超时 %4 ms").arg(QLatin1String(triggerModeName(mode)), strActivation).arg(nDelayUs).arg(nTimeoutMs);
}
}

bool Solution::setCameraFeature(const QString& strCamera, const QString& strKey, const QString& strValue, QString* pErr) {
    if (!cameras.contains(strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "方案里没有相机 %1").arg(strCamera); return false; }
    if (strKey.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "参数名为空"); return false; }
    QJsonObject cam = cameras.value(strCamera).toObject();
    QJsonObject feats = cam.value(QStringLiteral("features")).toObject();
    const QJsonValue vOld = feats.value(strKey);
    const bool bHad = !vOld.isUndefined();
    const QString strOld = bHad ? vOld.toVariant().toString() : QString();   // 方案里可能是数（8000）也可能是文本（"8000"），一律比文本
    if (bHad && strOld == strValue) return true;                             // 没变：不置脏、不记审计
    feats.insert(strKey, strValue);   // 值一律存文本：CameraSpec::fromJson 本来就把数转成文本下发
    cam.insert(QStringLiteral("features"), feats);
    cameras.insert(strCamera, cam);
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("相机参数 %1.%2").arg(strCamera, strKey), bHad ? strOld : QStringLiteral("（未设）"), strValue);
    return true;
}

bool Solution::setCameraTriggerLine(const QString& strCamera, const QString& strLine, QString* pErr) {
    if (!cameras.contains(strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "方案里没有相机 %1").arg(strCamera); return false; }
    if (strLine.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "触发线为空"); return false; }
    QJsonObject cam = cameras.value(strCamera).toObject();
    const QString strOld = cam.value(QStringLiteral("triggerLine")).toString(QStringLiteral("Line0"));   // 缺键 = CameraSpec 的缺省 Line0
    if (strOld == strLine) return true;
    cam.insert(QStringLiteral("triggerLine"), strLine);
    cameras.insert(strCamera, cam);
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("相机触发线 %1").arg(strCamera), strOld, strLine);
    return true;
}

bool Solution::setStationTrigger(const QString& strStation, TriggerMode mode, int nTimeoutMs, const QString& strActivation, int nDelayUs, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    if (strActivation != QStringLiteral("RisingEdge") && strActivation != QStringLiteral("FallingEdge")) {
        if (pErr) *pErr = QCoreApplication::translate("Solution", "触发边沿只认 RisingEdge / FallingEdge（当前 %1）").arg(strActivation);
        return false;
    }
    if (nDelayUs < 0) { if (pErr) *pErr = QCoreApplication::translate("Solution", "触发延时不得为负（当前 %1 µs）").arg(nDelayUs); return false; }
    if (nTimeoutMs < 1) { if (pErr) *pErr = QCoreApplication::translate("Solution", "触发超时至少 1 ms（当前 %1）").arg(nTimeoutMs); return false; }
    const QString strOld = triggerSummary(pDef->trigger, pDef->strTriggerActivation, pDef->nTriggerDelayUs, pDef->nTriggerTimeoutMs);
    const QString strNew = triggerSummary(mode, strActivation, nDelayUs, nTimeoutMs);
    if (strOld == strNew) return true;
    pDef->trigger = mode;
    pDef->nTriggerTimeoutMs = nTimeoutMs;
    pDef->strTriggerActivation = strActivation;
    pDef->nTriggerDelayUs = nDelayUs;
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("工位触发 %1").arg(strStation), strOld, strNew);
    return true;
}

bool Solution::setStationCameras(const QString& strStation, const QStringList& lstCameras, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    QSet<QString> setSeen;   // 查重
    for (const QString& strCam : lstCameras) {
        if (strCam.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机名为空"); return false; }
        if (setSeen.contains(strCam)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机 %1 重复").arg(strCam); return false; }
        setSeen.insert(strCam);
    }
    // 不要求相机在 cameras 段里：没写进去的相机名装配时按缺省模拟相机建（build 的既有口径）
    if (pDef->lstCameras == lstCameras) return true;
    const QString strOld = pDef->lstCameras.isEmpty() ? QStringLiteral("（无）") : pDef->lstCameras.join(QStringLiteral("、"));
    pDef->lstCameras = lstCameras;
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("工位相机 %1").arg(strStation), strOld,
                              lstCameras.isEmpty() ? QStringLiteral("（无）") : lstCameras.join(QStringLiteral("、")));
    return true;
}

bool Solution::useCameraSource(const QString& strStation, QString* pErr) {
    StationDef* pDef = station(strStation);   // 20261004 ZJH 未知工位：同 setStationCameras，拒绝并说明
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    // 与 frameSourceOf 同一口径：只看**第一个**图像源节点；它说了算
    for (FlowNode& node : pDef->flow.nodes) {
        if (node.strType != QStringLiteral("ImageSource")) continue;
        const QString strOld = node.params.value(QStringLiteral("source")).toString();   // 原来的来源（file / folder / camera / 缺键）
        if (strOld != QStringLiteral("file") && strOld != QStringLiteral("folder")) return true;   // 已经按相机采集：不动
        node.params.set(QStringLiteral("source"), QStringLiteral("camera"));   // 只改来源；路径、帧率原样留着（改回文件来源时还用得上）
        m_bDirty = true;
        // 审计与参数改动同一格式（「参数 工位/节点.键」），翻审计时能和面板改的混在一起看
        foundation::Audit::record(QStringLiteral("参数 %1/%2.source").arg(strStation, node.strName), strOld, QStringLiteral("camera"));
        return true;
    }
    return true;   // 流程里没有图像源节点：本来就按相机采集
}

bool Solution::setFrameSourceKey(const QString& strStation, const QString& strKey, QString* pErr) {
    // 只认图像源参数声明的三个值（与 ImageSourceParams::sourceFromKey 同一张表）；拼错的值写进去会被 frameSourceOf 当成相机，悄悄换了来源
    if (strKey != QStringLiteral("camera") && strKey != QStringLiteral("file") && strKey != QStringLiteral("folder")) {
        if (pErr) *pErr = QCoreApplication::translate("Solution", "图像来源只能是 camera / file / folder：%1").arg(strKey);
        return false;
    }
    StationDef* pDef = station(strStation);   // 未知工位：同 setStationCameras，拒绝并说明
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    for (FlowNode& node : pDef->flow.nodes) {   // 与 frameSourceOf 同一口径：第一个图像源节点
        if (node.strType != QStringLiteral("ImageSource")) continue;
        const QString strOld = node.params.value(QStringLiteral("source")).toString();   // 原来的来源
        if (strOld == strKey) return true;                                                // 没变：不动
        node.params.set(QStringLiteral("source"), strKey);
        m_bDirty = true;
        foundation::Audit::record(QStringLiteral("参数 %1/%2.source").arg(strStation, node.strName), strOld, strKey);
        return true;
    }
    return true;   // 流程里没有图像源节点：没有来源可改
}

// 20260929 ZJH M9 C4：见头文件。只看本机装配的工位（executor = local；从机工位 build 本来就跳过）
QStringList Solution::ioDeviceNames() const {
    return io.value(QStringLiteral("devices")).toObject().keys();   // QJsonObject 的键天然有序
}

QString Solution::bindingProblem() const {
    const QStringList lstIo = ioDeviceNames();   // 20260929 ZJH M9 C6b：IO 触发、结果信号、塔灯都要指到这里有的设备
    const QString strTower = io.value(QStringLiteral("tower")).toObject().value(QStringLiteral("device")).toString();
    if (!strTower.isEmpty() && !lstIo.contains(strTower)) return QCoreApplication::translate("Solution", "塔灯指的 IO 设备 %1 不在方案的 IO 设备里").arg(strTower);
    for (const StationDef& d : stations) {
        if (d.strExecutor != QStringLiteral("local")) continue;
        if (d.trigger == TriggerMode::Io && !lstIo.contains(d.strIoDevice))
            return QCoreApplication::translate("Solution", "工位 %1：IO 触发指的 IO 设备 %2 不在方案的 IO 设备里").arg(d.strName, d.strIoDevice);
        if (!d.strOutputDevice.isEmpty() && !lstIo.contains(d.strOutputDevice))
            return QCoreApplication::translate("Solution", "工位 %1：结果信号指的 IO 设备 %2 不在方案的 IO 设备里").arg(d.strName, d.strOutputDevice);
        if (d.trigger == TriggerMode::Comm) return QCoreApplication::translate("Solution", "工位 %1：通信触发还没接上（M4-T4），先用软触发或硬触发").arg(d.strName);
        if (d.trigger == TriggerMode::Hardware && frameSourceOf(d).kind != FrameSourceKind::Camera)
            return QCoreApplication::translate("Solution", "工位 %1：图像来源是文件 / 文件夹，没有相机，不支持硬触发").arg(d.strName);
    }
    // 20260929 ZJH M9 C6c：多帧采集——一次触发拍一组，只许等外部触发的相机来源工位；这台相机不许别的工位共用（逐帧改参会搅乱它们）；光源设备要在方案里
    for (const StationDef& d : stations) {
        if (d.strExecutor != QStringLiteral("local") || d.vecCaptureSteps.isEmpty()) continue;
        if (!waitsForTrigger(d.trigger)) return QCoreApplication::translate("Solution", "工位 %1：多帧采集只能用在软触发 / IO 触发工位（一次触发拍一组）").arg(d.strName);
        if (frameSourceOf(d).kind != FrameSourceKind::Camera) return QCoreApplication::translate("Solution", "工位 %1：图像来源是文件 / 文件夹，不能多帧采集").arg(d.strName);
        for (const StationDef& other : stations) {
            if (&other == &d || other.strExecutor != QStringLiteral("local") || frameSourceOf(other).kind != FrameSourceKind::Camera) continue;
            for (const QString& strCam : d.lstCameras) {
                if (other.lstCameras.contains(strCam))
                    return QCoreApplication::translate("Solution", "工位 %1：多帧采集的相机 %2 还被工位 %3 用着（逐帧改参会搅乱它）").arg(d.strName, strCam, other.strName);
            }
        }
        for (const CaptureStep& step : d.vecCaptureSteps) {
            for (auto it = step.mapLights.constBegin(); it != step.mapLights.constEnd(); ++it) {
                const QString strDev = it.key().left(it.key().lastIndexOf(QLatin1Char(':')));
                if (!lstIo.contains(strDev)) return QCoreApplication::translate("Solution", "工位 %1：多帧采集的光源设备 %2 不在方案的 IO 设备里").arg(d.strName, strDev);
            }
        }
    }
    QMap<QString, const StationDef*> mapFirst;   // 相机名 → 第一个用它的相机来源工位
    for (const StationDef& d : stations) {
        if (d.strExecutor != QStringLiteral("local") || frameSourceOf(d).kind != FrameSourceKind::Camera) continue;   // 文件来源工位不开相机
        for (const QString& strCam : d.lstCameras) {
            const StationDef* pFirst = mapFirst.value(strCam, nullptr);
            if (!pFirst) { mapFirst.insert(strCam, &d); continue; }
            if (triggerSourceOf(pFirst->trigger) != triggerSourceOf(d.trigger)) {   // 与 build 同口径：比触发源
                return QCoreApplication::translate("Solution", "相机 %1 被触发模式不同的工位共用（工位 %2 是 %3，工位 %4 是 %5）")
                    .arg(strCam, pFirst->strName, QLatin1String(triggerModeName(pFirst->trigger)), d.strName, QLatin1String(triggerModeName(d.trigger)));
            }
            // build 不拦、但相机只有一份的两项：硬触发的边沿、非连续模式的延时
            const bool bEdgeDiff = d.trigger == TriggerMode::Hardware && pFirst->strTriggerActivation != d.strTriggerActivation;
            const bool bDelayDiff = d.trigger != TriggerMode::Continuous && pFirst->nTriggerDelayUs != d.nTriggerDelayUs;
            if (bEdgeDiff || bDelayDiff) {
                return QCoreApplication::translate("Solution", "相机 %1 被触发边沿 / 延时不同的工位共用（工位 %2 与工位 %3）：相机只有一份触发设置")
                    .arg(strCam, pFirst->strName, d.strName);
            }
        }
    }
    return QString();
}
}

namespace quartz::vision {
namespace {
// 20260929 ZJH M9 C4b：这个相机名是否已被占用——cameras 段里有，或被某工位引用着（没写进 cameras 段的名字装配时按缺省模拟相机建，同样是占用）
bool cameraNameTaken(const Solution& sol, const QString& strCamera) {
    if (sol.cameras.contains(strCamera)) return true;
    for (const StationDef& d : sol.stations) if (d.lstCameras.contains(strCamera)) return true;
    return false;
}
}

bool Solution::addCamera(const QString& strCamera, const QString& strBrand, const QString& strSerial, QString* pErr) {
    if (strCamera.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机名为空"); return false; }
    if (strBrand.trimmed().isEmpty()) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机 %1 缺品牌").arg(strCamera); return false; }
    if (cameraNameTaken(*this, strCamera)) { if (pErr) *pErr = QCoreApplication::translate("Solution", "相机名 %1 已被占用").arg(strCamera); return false; }
    QJsonObject cam;
    cam.insert(QStringLiteral("brand"), strBrand);
    if (!strSerial.isEmpty()) cam.insert(QStringLiteral("serial"), strSerial);   // 序列号空 = 打开时取第一台（插件口径）
    cameras.insert(strCamera, cam);
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("添加相机 %1").arg(strCamera), QStringLiteral("（无）"),
                              strSerial.isEmpty() ? strBrand : QStringLiteral("%1 %2").arg(strBrand, strSerial));
    return true;
}

QString Solution::freeCameraName(const QString& strPrefix) const {
    for (int n = 1; n < 10000; ++n) {   // 一台机器上不会有上万台相机：上限只是防死循环
        const QString strCandidate = strPrefix + QString::number(n);   // 候选名
        if (!cameraNameTaken(*this, strCandidate)) return strCandidate;
    }
    return QString();
}
}

namespace quartz::vision {

namespace {
// 20260929 ZJH M9 C6d：审计里的摘要（旧 → 新），给人看的
QString ioTriggerText(const QString& strDevice, int nLine, const QString& strEdge) {
    return QStringLiteral("%1 线 %2 %3").arg(strDevice.isEmpty() ? QStringLiteral("（无设备）") : strDevice).arg(nLine)
        .arg(strEdge == QStringLiteral("FallingEdge") ? QStringLiteral("下降沿") : QStringLiteral("上升沿"));
}
QString outputsText(const QString& strDevice, int nOkLine, int nNgLine, int nPulseMs) {
    if (strDevice.isEmpty()) return QStringLiteral("（不出结果信号）");
    return QStringLiteral("%1 OK 线 %2 / NG 线 %3 · %4 ms").arg(strDevice).arg(nOkLine).arg(nNgLine).arg(nPulseMs);
}
}

// 20260929 ZJH M9 C6d：见头文件。三项一起比、一起记一条审计
bool Solution::setStationIoTrigger(const QString& strStation, const QString& strDevice, int nLine, const QString& strEdge, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    if (nLine < 0) { if (pErr) *pErr = QCoreApplication::translate("Solution", "IO 输入线不得为负（当前 %1）").arg(nLine); return false; }
    if (strEdge != QStringLiteral("RisingEdge") && strEdge != QStringLiteral("FallingEdge")) {
        if (pErr) *pErr = QCoreApplication::translate("Solution", "IO 触发沿只认 RisingEdge / FallingEdge（当前 %1）").arg(strEdge);
        return false;
    }
    if (pDef->strIoDevice == strDevice && pDef->nIoLine == nLine && pDef->strIoEdge == strEdge) return true;   // 没变
    const QString strOld = ioTriggerText(pDef->strIoDevice, pDef->nIoLine, pDef->strIoEdge);
    pDef->strIoDevice = strDevice;
    pDef->nIoLine = nLine;
    pDef->strIoEdge = strEdge;
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("工位 IO 触发 %1").arg(strStation), strOld, ioTriggerText(strDevice, nLine, strEdge));
    return true;
}

// 20260929 ZJH M9 C6d：见头文件。设备为空 = 不出结果信号（存盘不写 outputs 段）；四项一起比、一起记一条审计
bool Solution::setStationOutputs(const QString& strStation, const QString& strDevice, int nOkLine, int nNgLine, int nPulseMs, QString* pErr) {
    StationDef* pDef = station(strStation);
    if (!pDef) { if (pErr) *pErr = QCoreApplication::translate("Solution", "工位不存在：%1").arg(strStation); return false; }
    if (nOkLine < -1 || nNgLine < -1) {
        if (pErr) *pErr = QCoreApplication::translate("Solution", "结果输出线只认 -1（不接）或非负（当前 OK %1 / NG %2）").arg(nOkLine).arg(nNgLine);
        return false;
    }
    if (nPulseMs <= 0) { if (pErr) *pErr = QCoreApplication::translate("Solution", "结果脉冲宽度要大于 0 ms（当前 %1）").arg(nPulseMs); return false; }
    if (pDef->strOutputDevice == strDevice && pDef->nOkLine == nOkLine && pDef->nNgLine == nNgLine && pDef->nOutputPulseMs == nPulseMs) return true;   // 没变
    const QString strOld = outputsText(pDef->strOutputDevice, pDef->nOkLine, pDef->nNgLine, pDef->nOutputPulseMs);
    pDef->strOutputDevice = strDevice;
    pDef->nOkLine = nOkLine;
    pDef->nNgLine = nNgLine;
    pDef->nOutputPulseMs = nPulseMs;
    m_bDirty = true;
    foundation::Audit::record(QStringLiteral("工位结果输出 %1").arg(strStation), strOld, outputsText(strDevice, nOkLine, nNgLine, nPulseMs));
    return true;
}

}
