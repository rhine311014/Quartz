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
    const QJsonArray a = o.value(QLatin1String(szKey)).toArray();  // 20261031 ZJH 取出这个键的数组
    // 20261031 ZJH 不是两个元素就报配置错
    if (a.size() != 2) { if (pErr) *pErr = QStringLiteral("%1 必须是 [min, max]").arg(QLatin1String(szKey)); return false; }
    *pMin = a[0].toDouble(); *pMax = a[1].toDouble();              // 20261031 ZJH 第 0 个是下限，第 1 个是上限
    // 20261031 ZJH 下限大于上限（或有 NaN）就报配置错
    if (!(*pMin <= *pMax)) { if (pErr) *pErr = QStringLiteral("%1 的 min 必须 ≤ max").arg(QLatin1String(szKey)); return false; }
    return true;  // 20261031 ZJH 读取成功
}

// 20260907 ZJH 绝对路径原样清理；相对路径拼到 strBase 后清理——QDir::cleanPath 统一分隔符、折叠 "." ".."
QString absPath(const QString& strBase, const QString& strIn) {
    // 20261031 ZJH 返回清理过的绝对路径
    return QDir::isAbsolutePath(strIn) ? QDir::cleanPath(strIn) : QDir::cleanPath(strBase + QLatin1Char('/') + strIn);
}

// 20260908 ZJH SM 后续波 W1-1：gates 段 → EvalGates。全局 gates 与 cases[].gates 的键名完全相同，解析就该共用
// 这一段——两处各抄一遍迟早分叉（将来补一个新门槛键、只改了一处），逐用例覆盖就会莫名其妙地少掉一条门槛。
// 每个键的缺省值都取「恒过」的那一侧：没写的门槛不该卡人（检出率下限 0、误检率上限 1、两个 3σ 上限 1e9）
EvalGates parseGates(const QJsonObject& g) {
    EvalGates gates;     // 20261031 ZJH 解析结果
    gates.bSet = true;   // 能调到这个函数，就说明配置里确实写了 gates 段（调用点已判过 contains）
    gates.dDetectRateMin = g.value("detectRateMin").toDouble(0);  // 20261031 ZJH 检出率下限，缺省 0
    gates.dFalsePosRateMax = g.value("falsePosRateMax").toDouble(1);  // 20261031 ZJH 误检率上限，缺省 1
    gates.dPosErr3SigmaMax = g.value("posErr3SigmaMax").toDouble(1e9);  // 20261031 ZJH 位置误差 3σ 上限，缺省 1e9
    gates.dAngleErr3SigmaMax = g.value("angleErr3SigmaMax").toDouble(1e9);  // 20261031 ZJH 角度误差 3σ 上限，缺省 1e9
    return gates;  // 20261031 ZJH 交回解析好的门槛
}

}   // namespace

// 20261031 ZJH 读配置文件并解析，相对路径按配置文件所在目录展开
bool EvalConfig::load(const QString& strPath, EvalConfig* pOut, QString* pErr) {
    QFile file(strPath);  // 20261031 ZJH 配置文件
    // 20260907 ZJH 只读打开失败：多半是路径写错或文件被占用，直接报错退出，不尝试默认配置糊弄过去
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // 20261031 ZJH 报出打不开的路径
        if (pErr) *pErr = QStringLiteral("打不开配置文件: %1").arg(strPath);
        return false;  // 20261031 ZJH 读配置失败
    }
    const QByteArray data = file.readAll();  // 20261031 ZJH 一次读完整个文件
    QJsonParseError err;                     // 20261031 ZJH JSON 解析错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);  // 20261031 ZJH 解析 JSON
    // 20261031 ZJH 解析失败或根不是对象
    if (doc.isNull() || !doc.isObject()) {
        // 20261031 ZJH 报出 JSON 解析错误
        if (pErr) *pErr = QStringLiteral("配置文件 JSON 解析失败: %1").arg(err.errorString());
        return false;  // 20261031 ZJH 读配置失败
    }
    // 20260907 ZJH 相对路径的展开基准是配置文件所在目录，不是进程当前工作目录——评测命令行可以在任意目录下执行
    const QString strBaseDir = QDir::cleanPath(QFileInfo(strPath).absolutePath());
    return parse(doc.object(), strBaseDir, pOut, pErr);  // 20261031 ZJH 交给纯解析函数
}

// 20261031 ZJH 把 JSON 根对象解析成评测配置，成功才写回 pOut
bool EvalConfig::parse(const QJsonObject& o, const QString& strBaseDir, EvalConfig* pOut, QString* pErr) {
    EvalConfig cfg;  // 20261031 ZJH 先解析到局部，全部成功才写回
    // 20261031 ZJH imageRoot 必填
    if (!o.contains("imageRoot")) { if (pErr) *pErr = QStringLiteral("缺 imageRoot"); return false; }
    cfg.strImageRoot = absPath(strBaseDir, o.value("imageRoot").toString());  // 20261031 ZJH 图根目录展开成绝对路径
    // 20261031 ZJH 输出目录展开成绝对路径，缺省 eval_out
    cfg.strOutputDir = absPath(strBaseDir, o.value("outputDir").toString(QStringLiteral("eval_out")));
    // 20260907 ZJH 引擎白名单只认 classic/generic：这两个是 Task 11/12 实现的两条评测路径，写别的名字大概率是拼写错误
    for (const QJsonValue& v : o.value("engines").toArray()) {
        const QString s = v.toString();  // 20261031 ZJH 引擎名
        // 20261031 ZJH 只接受 classic 与 generic
        if (s != QStringLiteral("classic") && s != QStringLiteral("generic")) {
            // 20261031 ZJH 报出不认识的引擎名
            if (pErr) *pErr = QStringLiteral("engines 只认 classic/generic，收到 %1").arg(s);
            return false;                // 20261031 ZJH 配置非法
        }
        cfg.lstEngines << s;             // 20261031 ZJH 收进引擎列表
    }
    // 20261031 ZJH 至少要有一条引擎
    if (cfg.lstEngines.isEmpty()) { if (pErr) *pErr = QStringLiteral("engines 为空"); return false; }
    // 20260908 ZJH 修复轮 1 Minor 14：case 名是 EvalRunner 落 CSV 文件名（<case>-<engine>.csv）的唯一键，
    // 重名会导致后一个用例的 CSV 静默覆盖前一个——用集合记已见过的名字，第二次撞名直接拒绝整份配置
    QSet<QString> setCaseNames;
    // 20261031 ZJH 逐个用例解析
    for (const QJsonValue& v : o.value("cases").toArray()) {
        const QJsonObject c = v.toObject();  // 20261031 ZJH 本用例的 JSON 对象
        EvalCase ec;  // 20261031 ZJH 本用例的解析结果
        // 20261031 ZJH 用例名与参考图路径
        ec.strName = c.value("name").toString(); ec.strRef = c.value("ref").toString();
        // 20261031 ZJH 名字和参考图都必填
        if (ec.strName.isEmpty() || ec.strRef.isEmpty()) { if (pErr) *pErr = QStringLiteral("case 缺 name/ref"); return false; }
        // 20261031 ZJH 用例名不许重复
        if (setCaseNames.contains(ec.strName)) { if (pErr) *pErr = QStringLiteral("case 名重复：%1").arg(ec.strName); return false; }
        setCaseNames.insert(ec.strName);  // 20261031 ZJH 记下这个用例名
        const QJsonArray roi = c.value("modelRoi").toArray();  // 20261031 ZJH 模型 ROI 数组
        // 20261031 ZJH ROI 必须是四个数
        if (roi.size() != 4) { if (pErr) *pErr = QStringLiteral("case %1 缺 modelRoi [r1,c1,r2,c2]").arg(ec.strName); return false; }
        // 20261031 ZJH 依次是行1、列1、行2、列2
        ec.dR1 = roi[0].toDouble(); ec.dC1 = roi[1].toDouble(); ec.dR2 = roi[2].toDouble(); ec.dC2 = roi[3].toDouble();
        ec.params = c.value("params").toObject().toVariantMap();  // 20261031 ZJH 匹配参数整段透传
        // 20261031 ZJH 自然样本的通配模式
        for (const QJsonValue& p : c.value("natural").toArray()) ec.lstNatural << p.toString();
        // 20261031 ZJH 负样本的通配模式
        for (const QJsonValue& p : c.value("negatives").toArray()) ec.lstNegatives << p.toString();
        // 20260907 ZJH 每个杂波圆是 [row, col, radius] 三元组；长度不是 3 的条目视为脏数据，静默丢弃而不是整体报错
        for (const QJsonValue& cc : c.value("clutterCircles").toArray()) {
            QVector<double> v3;  // 20261031 ZJH 本杂波圆的三个数
            for (const QJsonValue& d : cc.toArray()) v3 << d.toDouble();  // 20261031 ZJH 逐个数收进来
            if (v3.size() == 3) ec.vecClutterCircles << v3;               // 20261031 ZJH 恰好三个数才收下
        }
        // 20261031 ZJH 写了合成样本段才解析
        if (c.contains("synthetic")) {
            const QJsonObject s = c.value("synthetic").toObject();        // 20261031 ZJH 合成样本段
            ec.synth.nCount = s.value("count").toInt();                   // 20261031 ZJH 每轮生成几个样本
            // 20261031 ZJH 随机种子，缺省 1
            ec.synth.nSeed = static_cast<unsigned>(s.value("seed").toInt(1));
            // 20261031 ZJH 依次读各维度的范围，任一维度出错就整份配置失败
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
            // 20261031 ZJH 轮数越界
            if (ec.synth.nSeedRounds < 1 || ec.synth.nSeedRounds > 20) {
                // 20261031 ZJH 报出越界的轮数
                if (pErr) *pErr = QStringLiteral("case %1 的 seedRounds 必须在 1–20 之间，收到 %2").arg(ec.strName).arg(ec.synth.nSeedRounds);
                return false;  // 20261031 ZJH 配置非法
            }
        }
        // 20260908 ZJH SM 后续波 W1-1：逐用例门槛。写了就整段覆盖全局；没写（bSet 保持 false）时由 EvalRunner
        // 落回全局 gates。放在 synthetic 之后解析没有先后依赖，纯粹是跟着 JSON 里键的书写顺序走，便于对照
        if (c.contains("gates")) ec.gates = parseGates(c.value("gates").toObject());
        // 20260908 ZJH SM 后续波 W1-1：缺省 true——绝大多数用例两条引擎参数对等，就该无条件比；只有刻意不对等的
        // 用例才显式写 false。QJsonValue::toBool(true)：键不存在或不是 bool 时都落到缺省值 true
        ec.bCompareToClassic = c.value("compareToClassic").toBool(true);
        cfg.vecCases << ec;  // 20261031 ZJH 收进用例列表
    }
    // 20261031 ZJH 至少要有一个用例
    if (cfg.vecCases.isEmpty()) { if (pErr) *pErr = QStringLiteral("cases 为空"); return false; }
    // 20260908 ZJH 配置里写了 gates 段才启用门槛判定，否则 gatePass 恒真
    // 20260908 ZJH SM 后续波 W1-1：解析下沉到 parseGates，与 cases[].gates 共用同一段实现
    if (o.contains("gates")) cfg.gates = parseGates(o.value("gates").toObject());
    *pOut = cfg;  // 20261031 ZJH 全部解析成功，写回调用方
    return true;  // 20261031 ZJH 解析成功
}

// 20261031 ZJH 把通配模式展开成相对 strRoot 的文件列表
QStringList EvalConfig::expandGlobs(const QString& strRoot, const QStringList& lstPatterns) {
    QStringList out;  // 20261031 ZJH 展开结果
    // 20261031 ZJH 逐个模式展开
    for (const QString& p : lstPatterns) {
        // 20260907 ZJH 模式里最后一个 "/" 之前是子目录、之后是文件名通配；没有 "/" 时子目录为空（root 本身）
        const qsizetype nSlash = p.lastIndexOf(QLatin1Char('/'));   // 20260929 ZJH 最后一个 '/'，-1 = 只有文件名通配
        // 20261031 ZJH 子目录部分，没有斜杠时为空
        const QString strSub = nSlash >= 0 ? p.left(nSlash) : QString();
        // 20261031 ZJH 文件名通配部分
        const QString strName = nSlash >= 0 ? p.mid(nSlash + 1) : p;
        // 20261031 ZJH 要列举的目录
        const QDir dir(strRoot + (strSub.isEmpty() ? QString() : QLatin1Char('/') + strSub));
        // 20260907 ZJH QDir::Name 按文件名排序，保证 img-1/img-2/img-3 这类命名的展开顺序稳定、可重复
        for (const QString& f : dir.entryList({strName}, QDir::Files, QDir::Name)) {
            // 20261031 ZJH 结果写成相对 strRoot 的路径
            out << (strSub.isEmpty() ? f : strSub + QLatin1Char('/') + f);
        }
    }
    return out;  // 20261031 ZJH 交回展开结果
}

}   // namespace quartz::app::eval
