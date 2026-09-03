#include "Solution.h"
#include "Paths.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>

namespace quartz::vision {
namespace {
const QStringList kKnown = {QStringLiteral("version"), QStringLiteral("name"), QStringLiteral("stations"), QStringLiteral("comm"), QStringLiteral("assets")};
}

bool Solution::fromJson(const QJsonObject& o, QString* pErr) {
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
    comm = o.value(QStringLiteral("comm")).toObject();
    assets = o.value(QStringLiteral("assets")).toObject();
    extra = QJsonObject();
    for (auto it = o.constBegin(); it != o.constEnd(); ++it) if (!kKnown.contains(it.key())) extra.insert(it.key(), it.value());
    m_bDirty = false;
    return true;
}

QJsonObject Solution::toJson() const {
    QJsonObject o = extra;
    o.insert(QStringLiteral("version"), nVersion);
    o.insert(QStringLiteral("name"), strName);
    QJsonArray arr;
    for (const StationDef& def : stations) arr.push_back(def.toJson());
    o.insert(QStringLiteral("stations"), arr);
    o.insert(QStringLiteral("comm"), comm);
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
    if (!foundation::Paths::ensureDir(QFileInfo(strPath).absolutePath(), pErr)) return false;
    QFile f(strPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) { if (pErr) *pErr = QStringLiteral("写不了方案文件：%1（%2）").arg(strPath, f.errorString()); return false; }
    const QByteArray bytes = QJsonDocument(toJson()).toJson(QJsonDocument::Indented);
    if (f.write(bytes) != bytes.size()) { if (pErr) *pErr = QStringLiteral("方案文件写入不完整：%1").arg(strPath); return false; }
    f.close();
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
    if (vecSpecs.isEmpty()) { if (pErr) *pErr = QStringLiteral("类型 %1 未登记或没有参数").arg(pNode->strType); return false; }
    bool bKnown = false;
    for (const abi::ParamSpec& s : vecSpecs) if (s.strKey == strKey) { bKnown = true; break; }
    if (!bKnown) { if (pErr) *pErr = QStringLiteral("节点 %1 没有参数 %2").arg(strNode, strKey); return false; }
    abi::ParamSet params = pNode->params;
    params.set(strKey, value);
    if (!abi::ParamSet::validate(vecSpecs, params, pErr, pCorrections)) return false;   // 20260903 ZJH 拒绝时方案不变（validate 保证 io 不动）
    pNode->params = params;
    m_bDirty = true;
    if (m_paramChanged) m_paramChanged(strStation, strNode, strKey, params.value(strKey));   // 回调拿到的是修正后的值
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
