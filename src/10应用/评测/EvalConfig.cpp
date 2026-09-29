// 20260907 ZJH EvalConfig 实现：纯 JSON → 结构体解析 + 通配展开，不依赖 HALCON/Qt 事件循环
#include "EvalConfig.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

namespace quartz::app::eval {

namespace {

// 20260907 ZJH [min,max] 二元数组读取；键缺失时落回调用方给的缺省值（视为"该维度不变化"）；min>max 视为配置错误
bool pair2(const QJsonObject& o, const char* szKey, double* pMin, double* pMax, double dDefMin, double dDefMax, QString* pErr) {
    if (!o.contains(QLatin1String(szKey))) { *pMin = dDefMin; *pMax = dDefMax; return true; }   // 键不存在：用缺省区间
    const QJsonArray a = o.value(QLatin1String(szKey)).toArray();
    if (a.size() != 2) { if (pErr) *pErr = QStringLiteral("%1 必须是 [min, max]").arg(QLatin1String(szKey)); return false; }
    *pMin = a[0].toDouble(); *pMax = a[1].toDouble();
    if (!(*pMin <= *pMax)) { if (pErr) *pErr = QStringLiteral("%1 的 min 必须 ≤ max").arg(QLatin1String(szKey)); return false; }
    return true;
}

// 20260907 ZJH 绝对路径原样清理；相对路径拼到 strBase 后清理——QDir::cleanPath 统一分隔符、折叠 "." ".."
QString absPath(const QString& strBase, const QString& strIn) {
    return QDir::isAbsolutePath(strIn) ? QDir::cleanPath(strIn) : QDir::cleanPath(strBase + QLatin1Char('/') + strIn);
}

// 20260908 ZJH SM 后续波 W1-1：gates 段 → EvalGates。全局 gates 与 cases[].gates 的键名完全相同，解析就该共用
// 这一段——两处各抄一遍迟早分叉（将来补一个新门槛键、只改了一处），逐用例覆盖就会莫名其妙地少掉一条门槛。
// 每个键的缺省值都取「恒过」的那一侧：没写的门槛不该卡人（检出率下限 0、误检率上限 1、两个 3σ 上限 1e9）
EvalGates parseGates(const QJsonObject& g) {
    EvalGates gates;
    gates.bSet = true;   // 能调到这个函数，就说明配置里确实写了 gates 段（调用点已判过 contains）
    gates.dDetectRateMin = g.value("detectRateMin").toDouble(0);
    gates.dFalsePosRateMax = g.value("falsePosRateMax").toDouble(1);
    gates.dPosErr3SigmaMax = g.value("posErr3SigmaMax").toDouble(1e9);
    gates.dAngleErr3SigmaMax = g.value("angleErr3SigmaMax").toDouble(1e9);
    return gates;
}

}   // namespace

bool EvalConfig::load(const QString& strPath, EvalConfig* pOut, QString* pErr) {
    QFile file(strPath);
    // 20260907 ZJH 只读打开失败：多半是路径写错或文件被占用，直接报错退出，不尝试默认配置糊弄过去
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        if (pErr) *pErr = QStringLiteral("打不开配置文件: %1").arg(strPath);
        return false;
    }
    const QByteArray data = file.readAll();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (doc.isNull() || !doc.isObject()) {
        if (pErr) *pErr = QStringLiteral("配置文件 JSON 解析失败: %1").arg(err.errorString());
        return false;
    }
    // 20260907 ZJH 相对路径的展开基准是配置文件所在目录，不是进程当前工作目录——评测命令行可以在任意目录下执行
    const QString strBaseDir = QDir::cleanPath(QFileInfo(strPath).absolutePath());
    return parse(doc.object(), strBaseDir, pOut, pErr);
}

bool EvalConfig::parse(const QJsonObject& o, const QString& strBaseDir, EvalConfig* pOut, QString* pErr) {
    EvalConfig cfg;
    if (!o.contains("imageRoot")) { if (pErr) *pErr = QStringLiteral("缺 imageRoot"); return false; }
    cfg.strImageRoot = absPath(strBaseDir, o.value("imageRoot").toString());
    cfg.strOutputDir = absPath(strBaseDir, o.value("outputDir").toString(QStringLiteral("eval_out")));
    // 20260907 ZJH 引擎白名单只认 classic/generic：这两个是 Task 11/12 实现的两条评测路径，写别的名字大概率是拼写错误
    for (const QJsonValue& v : o.value("engines").toArray()) {
        const QString s = v.toString();
        if (s != QStringLiteral("classic") && s != QStringLiteral("generic")) {
            if (pErr) *pErr = QStringLiteral("engines 只认 classic/generic，收到 %1").arg(s);
            return false;
        }
        cfg.lstEngines << s;
    }
    if (cfg.lstEngines.isEmpty()) { if (pErr) *pErr = QStringLiteral("engines 为空"); return false; }
    // 20260908 ZJH 修复轮 1 Minor 14：case 名是 EvalRunner 落 CSV 文件名（<case>-<engine>.csv）的唯一键，
    // 重名会导致后一个用例的 CSV 静默覆盖前一个——用集合记已见过的名字，第二次撞名直接拒绝整份配置
    QSet<QString> setCaseNames;
    for (const QJsonValue& v : o.value("cases").toArray()) {
        const QJsonObject c = v.toObject();
        EvalCase ec;
        ec.strName = c.value("name").toString(); ec.strRef = c.value("ref").toString();
        if (ec.strName.isEmpty() || ec.strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("case 缺 name/ref"); return false; }
        if (setCaseNames.contains(ec.strName)) { if (pErr) *pErr = QStringLiteral("case 名重复：%1").arg(ec.strName); return false; }
        setCaseNames.insert(ec.strName);
        const QJsonArray roi = c.value("modelRoi").toArray();
        if (roi.size() != 4) { if (pErr) *pErr = QStringLiteral("case %1 缺 modelRoi [r1,c1,r2,c2]").arg(ec.strName); return false; }
        ec.dR1 = roi[0].toDouble(); ec.dC1 = roi[1].toDouble(); ec.dR2 = roi[2].toDouble(); ec.dC2 = roi[3].toDouble();
        ec.params = c.value("params").toObject().toVariantMap();
        for (const QJsonValue& p : c.value("natural").toArray()) ec.lstNatural << p.toString();
        for (const QJsonValue& p : c.value("negatives").toArray()) ec.lstNegatives << p.toString();
        // 20260907 ZJH 每个杂波圆是 [row, col, radius] 三元组；长度不是 3 的条目视为脏数据，静默丢弃而不是整体报错
        for (const QJsonValue& cc : c.value("clutterCircles").toArray()) {
            QVector<double> v3;
            for (const QJsonValue& d : cc.toArray()) v3 << d.toDouble();
            if (v3.size() == 3) ec.vecClutterCircles << v3;
        }
        if (c.contains("synthetic")) {
            const QJsonObject s = c.value("synthetic").toObject();
            ec.synth.nCount = s.value("count").toInt();
            ec.synth.nSeed = static_cast<unsigned>(s.value("seed").toInt(1));
            if (!pair2(s, "rotDeg", &ec.synth.dRotMin, &ec.synth.dRotMax, 0, 0, pErr)
             || !pair2(s, "scale", &ec.synth.dScaleMin, &ec.synth.dScaleMax, 1, 1, pErr)
             || !pair2(s, "shiftPx", &ec.synth.dShiftMin, &ec.synth.dShiftMax, 0, 0, pErr)
             || !pair2(s, "occlusion", &ec.synth.dOcclMin, &ec.synth.dOcclMax, 0, 0, pErr)
             || !pair2(s, "brightness", &ec.synth.dBrightMin, &ec.synth.dBrightMax, 0, 0, pErr)
             || !pair2(s, "noiseSigma", &ec.synth.dNoiseMin, &ec.synth.dNoiseMax, 0, 0, pErr)) return false;
            // 20260908 ZJH SM 后续波 W1-2：seedRounds 缺省 1（= 旧行为，只用 seed 采一轮）。上界 20 是**故意**设的
            // 硬上限而不是随便填：合成一轮要跑 count 张图 × 两条引擎，写错一个 0（200 轮）会让评测从几分钟变成
            // 几小时，跑到一半才发现不对。越界报错而不是静默钳制——钳了用户看不出自己写错了，报告上的样本量
            // 与配置对不上，回头复盘时是个查不明白的坑
            ec.synth.nSeedRounds = s.value("seedRounds").toInt(1);
            if (ec.synth.nSeedRounds < 1 || ec.synth.nSeedRounds > 20) {
                if (pErr) *pErr = QStringLiteral("case %1 的 seedRounds 必须在 1–20 之间，收到 %2").arg(ec.strName).arg(ec.synth.nSeedRounds);
                return false;
            }
        }
        // 20260908 ZJH SM 后续波 W1-1：逐用例门槛。写了就整段覆盖全局；没写（bSet 保持 false）时由 EvalRunner
        // 落回全局 gates。放在 synthetic 之后解析没有先后依赖，纯粹是跟着 JSON 里键的书写顺序走，便于对照
        if (c.contains("gates")) ec.gates = parseGates(c.value("gates").toObject());
        // 20260908 ZJH SM 后续波 W1-1：缺省 true——绝大多数用例两条引擎参数对等，就该无条件比；只有刻意不对等的
        // 用例才显式写 false。QJsonValue::toBool(true)：键不存在或不是 bool 时都落到缺省值 true
        ec.bCompareToClassic = c.value("compareToClassic").toBool(true);
        cfg.vecCases << ec;
    }
    if (cfg.vecCases.isEmpty()) { if (pErr) *pErr = QStringLiteral("cases 为空"); return false; }
    // 20260908 ZJH 配置里写了 gates 段才启用门槛判定，否则 gatePass 恒真
    // 20260908 ZJH SM 后续波 W1-1：解析下沉到 parseGates，与 cases[].gates 共用同一段实现
    if (o.contains("gates")) cfg.gates = parseGates(o.value("gates").toObject());
    *pOut = cfg;
    return true;
}

QStringList EvalConfig::expandGlobs(const QString& strRoot, const QStringList& lstPatterns) {
    QStringList out;
    for (const QString& p : lstPatterns) {
        // 20260907 ZJH 模式里最后一个 "/" 之前是子目录、之后是文件名通配；没有 "/" 时子目录为空（root 本身）
        const qsizetype nSlash = p.lastIndexOf(QLatin1Char('/'));   // 20260929 ZJH 最后一个 '/'，-1 = 只有文件名通配
        const QString strSub = nSlash >= 0 ? p.left(nSlash) : QString();
        const QString strName = nSlash >= 0 ? p.mid(nSlash + 1) : p;
        const QDir dir(strRoot + (strSub.isEmpty() ? QString() : QLatin1Char('/') + strSub));
        // 20260907 ZJH QDir::Name 按文件名排序，保证 img-1/img-2/img-3 这类命名的展开顺序稳定、可重复
        for (const QString& f : dir.entryList({strName}, QDir::Files, QDir::Name)) {
            out << (strSub.isEmpty() ? f : strSub + QLatin1Char('/') + f);
        }
    }
    return out;
}

}   // namespace quartz::app::eval
