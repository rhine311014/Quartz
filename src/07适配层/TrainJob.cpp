// 20261027 ZJH A4-a4a 训练作业（见头文件）
#include "TrainJob.h"

#include <QCoreApplication>   // QCoreApplication::translate
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>
#include <algorithm>

namespace quartz::ui {

namespace {

// 20261027 ZJH 读一个 JSON 对象文件（读不到 / 不是对象 = 空对象、*pOk 假）
QJsonObject readJsonObject(const QString& strPath, bool* pOk) {
    *pOk = false;  // 20261031 ZJH 先按没读到，读成了再改
    QFile f(strPath);  // 20261031 ZJH 要读的 JSON 文件
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();   // 20261027 ZJH 没有 / 打不开
    QJsonParseError perr{};  // 20261031 ZJH 解析出错时的错误信息
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);                 // 20261031 ZJH 整个文件读进来解析
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) return QJsonObject();   // 20261027 ZJH 坏 JSON（姊妹项目临时 + 改名写，正常不会半截）
    *pOk = true;           // 20261031 ZJH 是合法的 JSON 对象
    return doc.object();   // 20261027 ZJH 读到了
}

}   // namespace

// 20261031 ZJH 状态枚举 → 存盘用的英文键
QString trainJobStateKey(TrainJobState eState) {
    // 20261031 ZJH 每个状态一个键（与「trainJobStateFromKey」互逆）
    switch (eState) {
    case TrainJobState::Submitted: return QStringLiteral("submitted");  // 20261031 ZJH 投递
    case TrainJobState::Running:   return QStringLiteral("running");    // 20261031 ZJH 进行中
    case TrainJobState::Done:      return QStringLiteral("done");       // 20261031 ZJH 训完待部署
    case TrainJobState::Failed:    return QStringLiteral("failed");     // 20261031 ZJH 失败
    case TrainJobState::Abandoned: return QStringLiteral("abandoned");  // 20261031 ZJH 放弃
    case TrainJobState::Deployed:  return QStringLiteral("deployed");   // 20261031 ZJH 已部署
    }
    return QStringLiteral("failed");   // 20261027 ZJH 兜底
}

// 20261031 ZJH 存盘的键 → 状态枚举：不认识的键交回失败，*pOk 置假
TrainJobState trainJobStateFromKey(const QString& strKey, bool* pOk) {
    if (pOk) *pOk = true;  // 20261031 ZJH 先按认得
    // 20261031 ZJH 逐个状态比对它的键（六个状态全列）
    for (const TrainJobState e : {TrainJobState::Submitted, TrainJobState::Running, TrainJobState::Done, TrainJobState::Failed,
                                  TrainJobState::Abandoned, TrainJobState::Deployed}) {
        if (trainJobStateKey(e) == strKey) return e;   // 20261027 ZJH 认得
    }
    if (pOk) *pOk = false;          // 20261031 ZJH 一个都对不上
    return TrainJobState::Failed;   // 20261027 ZJH 不认识
}

// 20261031 ZJH 状态机：从 eFrom 能不能跳到 eTo（真 = 许跳）
bool trainJobTransitionAllowed(TrainJobState eFrom, TrainJobState eTo) {
    // 20261031 ZJH 按起点状态分
    switch (eFrom) {
    case TrainJobState::Submitted:   // 20261027 ZJH 投递：跑起来 / 失败 / 放弃
        // 20261031 ZJH 投递不能直接跳到完成或部署
        return eTo == TrainJobState::Running || eTo == TrainJobState::Failed || eTo == TrainJobState::Abandoned;
    case TrainJobState::Running:     // 20261027 ZJH 进行：训完 / 失败 / 放弃
        // 20261031 ZJH 进行不能退回投递，也不能跳过完成直接部署
        return eTo == TrainJobState::Done || eTo == TrainJobState::Failed || eTo == TrainJobState::Abandoned;
    case TrainJobState::Done:        // 20261027 ZJH 训完：部署 / 放弃
        return eTo == TrainJobState::Deployed || eTo == TrainJobState::Abandoned;  // 20261031 ZJH 训完不能再判失败，也不能退回进行
    case TrainJobState::Failed:      // 20261031 ZJH 失败
    case TrainJobState::Abandoned:   // 20261031 ZJH 放弃
    case TrainJobState::Deployed:    // 20261031 ZJH 已部署（三个终态共用下面的拒绝）
        return false;   // 20261027 ZJH 终态
    }
    return false;       // 20261031 ZJH 枚举外的值：一律不许
}

// 20261031 ZJH 在途 = 投递或进行，这时同一节点不能再送一单
bool trainJobActive(TrainJobState eState) { return eState == TrainJobState::Submitted || eState == TrainJobState::Running; }

// 20261031 ZJH 训练地点 → 存盘的键：本机为 local，训练机为 shared
QString trainWhereKey(TrainWhere eWhere) { return eWhere == TrainWhere::Local ? QStringLiteral("local") : QStringLiteral("shared"); }

// 20261031 ZJH 记录 → 存盘 JSON：必有的键都写，可选的（包、部署、评估、原因）有才写
QJsonObject TrainJobRecord::toJson() const {
    QJsonObject o;  // 20261031 ZJH 要存盘的对象
    o.insert(QStringLiteral("id"), strId);  // 20261031 ZJH 作业号
    o.insert(QStringLiteral("station"), strStation);  // 20261031 ZJH 工位
    o.insert(QStringLiteral("node"), strNode);        // 20261031 ZJH 节点
    o.insert(QStringLiteral("recipe"), strRecipe);    // 20261031 ZJH 配方名
    o.insert(QStringLiteral("tool"), strToolType);    // 20261031 ZJH 工具类型
    o.insert(QStringLiteral("where"), trainWhereKey(eWhere));  // 20261031 ZJH 训练在哪（存键）
    o.insert(QStringLiteral("project"), strProjectDir);        // 20261031 ZJH 姊妹工程目录
    o.insert(QStringLiteral("job"), strJobDir);                // 20261031 ZJH 作业目录
    if (!strPackageDir.isEmpty()) o.insert(QStringLiteral("package"), strPackageDir);  // 20261031 ZJH 打好包才写包目录
    if (!strPackageRoot.isEmpty()) o.insert(QStringLiteral("package_root"), strPackageRoot);  // 20261031 ZJH 包打到哪个目录，有才写
    if (!strDeployedRel.isEmpty()) o.insert(QStringLiteral("deployed"), strDeployedRel);      // 20261031 ZJH 部署到配方里的哪一份，有才写
    o.insert(QStringLiteral("state"), trainJobStateKey(eState));                       // 20261031 ZJH 状态（存键不存数字）
    o.insert(QStringLiteral("ok"), nOk);  // 20261031 ZJH 用了几张 OK 样本
    o.insert(QStringLiteral("ng"), nNg);  // 20261031 ZJH 用了几张 NG 样本
    if (eval.bHas) {   // 20261027 ZJH 有评估才写
        QJsonObject e;                    // 20261031 ZJH 评估一段
        e.insert(QStringLiteral("miss"), eval.nMiss);  // 20261031 ZJH 漏检张数
        e.insert(QStringLiteral("overkill"), eval.nOverkill);  // 20261031 ZJH 误判张数
        if (eval.bHasThreshold) e.insert(QStringLiteral("threshold"), eval.dThreshold);  // 20261031 ZJH 有推荐线才写
        if (eval.dAuc >= 0.0) e.insert(QStringLiteral("auc"), eval.dAuc);                // 20261031 ZJH AUC 有才写（负数 = 没有）
        if (eval.nOkImages >= 0) e.insert(QStringLiteral("ok_images"), eval.nOkImages);  // 20261031 ZJH OK 张数有才写
        if (eval.nNgImages >= 0) e.insert(QStringLiteral("ng_images"), eval.nNgImages);  // 20261031 ZJH NG 张数有才写
        o.insert(QStringLiteral("eval"), e);  // 20261031 ZJH 评估段挂在「eval」下
    }
    if (!strMessage.isEmpty()) o.insert(QStringLiteral("message"), strMessage);          // 20261031 ZJH 原因有才写
    o.insert(QStringLiteral("created_ms"), static_cast<double>(nCreatedMs));             // 20261031 ZJH 投递时刻（按 double 存成 JSON 数字）
    o.insert(QStringLiteral("updated_ms"), static_cast<double>(nUpdatedMs));             // 20261031 ZJH 最后改动时刻
    return o;   // 20261027 ZJH 存盘用
}

// 20261031 ZJH 存盘 JSON → 记录：缺作业号 / 工位 / 节点或状态不认识交回假，可选键缺了按缺省
bool TrainJobRecord::fromJson(const QJsonObject& o, TrainJobRecord* pOut, QString* pErr) {
    TrainJobRecord r;  // 20261031 ZJH 先读进临时记录，全过了才交出
    r.strId = o.value(QStringLiteral("id")).toString();  // 20261031 ZJH 作业号
    r.strStation = o.value(QStringLiteral("station")).toString();               // 20261031 ZJH 工位
    r.strNode = o.value(QStringLiteral("node")).toString();                     // 20261031 ZJH 节点
    if (r.strId.isEmpty() || r.strStation.isEmpty() || r.strNode.isEmpty()) {   // 20261027 ZJH 认不出是哪单
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录缺作业号 / 工位 / 节点");
        return false;  // 20261031 ZJH 认不出是哪单：拒
    }
    bool bState = false;  // 20261031 ZJH 状态键认没认出
    r.eState = trainJobStateFromKey(o.value(QStringLiteral("state")).toString(), &bState);  // 20261031 ZJH 状态键转回枚举
    // 20261031 ZJH 状态键不认识
    if (!bState) {
        // 20261031 ZJH 原因里带上原来的状态键
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录的状态不认识：%1").arg(o.value(QStringLiteral("state")).toString());
        return false;  // 20261031 ZJH 拒
    }
    r.strRecipe = o.value(QStringLiteral("recipe")).toString();  // 20261031 ZJH 配方名
    r.strToolType = o.value(QStringLiteral("tool")).toString();  // 20261031 ZJH 工具类型
    // 20261031 ZJH 只有写明「shared」才算训练机，其余（含缺键）按本机
    r.eWhere = o.value(QStringLiteral("where")).toString() == QLatin1String("shared") ? TrainWhere::Shared : TrainWhere::Local;
    r.strProjectDir = o.value(QStringLiteral("project")).toString();  // 20261031 ZJH 姊妹工程目录
    r.strJobDir = o.value(QStringLiteral("job")).toString();          // 20261031 ZJH 作业目录
    r.strPackageDir = o.value(QStringLiteral("package")).toString();  // 20261031 ZJH 包目录（缺了为空）
    r.strPackageRoot = o.value(QStringLiteral("package_root")).toString();  // 20261031 ZJH 包打到哪（缺了为空）
    r.strDeployedRel = o.value(QStringLiteral("deployed")).toString();      // 20261031 ZJH 部署到哪一份（缺了为空）
    r.nOk = o.value(QStringLiteral("ok")).toInt();                    // 20261031 ZJH OK 样本数（缺了为 0）
    r.nNg = o.value(QStringLiteral("ng")).toInt();                    // 20261031 ZJH NG 样本数（缺了为 0）
    // 20261031 ZJH 有评估段才读
    if (o.contains(QStringLiteral("eval"))) {
        const QJsonObject e = o.value(QStringLiteral("eval")).toObject();  // 20261031 ZJH 评估段
        r.eval.bHas = true;  // 20261031 ZJH 记有评估
        r.eval.nMiss = e.value(QStringLiteral("miss")).toInt(-1);          // 20261031 ZJH 漏检（缺了为 -1）
        r.eval.nOverkill = e.value(QStringLiteral("overkill")).toInt(-1);  // 20261031 ZJH 误判（缺了为 -1）
        r.eval.bHasThreshold = e.contains(QStringLiteral("threshold"));    // 20261031 ZJH 有没有推荐线看键在不在
        r.eval.dThreshold = e.value(QStringLiteral("threshold")).toDouble();  // 20261031 ZJH 推荐线（缺了为 0）
        r.eval.dAuc = e.value(QStringLiteral("auc")).toDouble(-1.0);          // 20261031 ZJH AUC（缺了为 -1）
        r.eval.nOkImages = e.value(QStringLiteral("ok_images")).toInt(-1);    // 20261031 ZJH OK 张数（缺了为 -1）
        r.eval.nNgImages = e.value(QStringLiteral("ng_images")).toInt(-1);    // 20261031 ZJH NG 张数（缺了为 -1）
    }
    r.strMessage = o.value(QStringLiteral("message")).toString();             // 20261031 ZJH 原因
    r.nCreatedMs = static_cast<qint64>(o.value(QStringLiteral("created_ms")).toDouble());  // 20261031 ZJH 投递时刻（double 转回毫秒整数）
    r.nUpdatedMs = static_cast<qint64>(o.value(QStringLiteral("updated_ms")).toDouble());  // 20261031 ZJH 最后改动时刻
    *pOut = r;     // 20261031 ZJH 全过了才写给调用方
    return true;   // 20261027 ZJH 读到了
}

// 20261031 ZJH 构造：只记下规整过的目录，不建目录（存的时候才建）
TrainJobStore::TrainJobStore(const QString& strDir) : m_strDir(QDir::cleanPath(strDir)) {}

// 20261031 ZJH 存一单：目录不在先建，经 QSaveFile 写完提交才替换旧文件
bool TrainJobStore::save(const TrainJobRecord& rec, QString* pErr) const {
    // 20261031 ZJH 目录建不了
    if (!QDir().mkpath(m_strDir)) {
        // 20261031 ZJH 调用方要原因才写，带上目录
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "建不了作业目录：%1").arg(m_strDir);
        return false;  // 20261031 ZJH 存不了
    }
    // 20261031 ZJH 一单一个文件，按作业号命名
    QSaveFile f(m_strDir + QLatin1Char('/') + rec.strId + QStringLiteral(".json"));
    // 20261031 ZJH 临时文件开不了
    if (!f.open(QIODevice::WriteOnly)) {
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录写不进去：%1").arg(f.fileName());
        return false;  // 20261031 ZJH 存不了
    }
    f.write(QJsonDocument(rec.toJson()).toJson(QJsonDocument::Indented));  // 20261031 ZJH 缩进格式写，方便人看
    // 20261031 ZJH 提交（换成正式文件）失败
    if (!f.commit()) {
        // 20261031 ZJH 调用方要原因才写，旧文件不受影响
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录写不进去：%1").arg(f.fileName());
        return false;  // 20261031 ZJH 存不了
    }
    return true;   // 20261027 ZJH 落盘了
}

// 20261031 ZJH 按作业号读一单：文件读不到交回假，读到了交给「fromJson」核
bool TrainJobStore::load(const QString& strId, TrainJobRecord* pOut, QString* pErr) const {
    bool bOk = false;  // 20261031 ZJH 文件读没读到
    // 20261031 ZJH 读作业号对应的 json 文件
    const QJsonObject o = readJsonObject(m_strDir + QLatin1Char('/') + strId + QStringLiteral(".json"), &bOk);
    // 20261031 ZJH 没有或坏了
    if (!bOk) {
        // 20261031 ZJH 调用方要原因才写
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录读不到：%1").arg(strId);
        return false;  // 20261031 ZJH 读不到
    }
    return TrainJobRecord::fromJson(o, pOut, pErr);  // 20261031 ZJH 解析并核必有键，结果原样交回
}

// 20261031 ZJH 列出全部作业记录：读坏的跳过，按新到旧排
QVector<TrainJobRecord> TrainJobStore::list() const {
    QVector<TrainJobRecord> out;   // 20261027 ZJH 全部
    // 20261031 ZJH 目录里的全部 json 文件（按文件名）
    const QStringList lstFiles = QDir(m_strDir).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    // 20261031 ZJH 逐个文件读
    for (const QString& strName : lstFiles) {
        bool bOk = false;          // 20261031 ZJH 这个文件读没读到
        const QJsonObject o = readJsonObject(m_strDir + QLatin1Char('/') + strName, &bOk);  // 20261031 ZJH 读这个文件
        TrainJobRecord r;          // 20261031 ZJH 解析出的记录
        if (bOk && TrainJobRecord::fromJson(o, &r, nullptr)) out.push_back(r);   // 20261027 ZJH 读坏的跳过
    }
    // 20261027 ZJH 新到旧：先按投递时刻，同时刻按作业号（作业号本身按时刻起名）
    std::sort(out.begin(), out.end(), [](const TrainJobRecord& a, const TrainJobRecord& b) {
        if (a.nCreatedMs != b.nCreatedMs) return a.nCreatedMs > b.nCreatedMs;  // 20261031 ZJH 投递时刻晚的排前
        return a.strId > b.strId;  // 20261031 ZJH 同时刻作业号大的排前
    });
    return out;                    // 20261031 ZJH 新到旧的全部记录
}

// 20261031 ZJH 这个工位 / 节点最近的一单（不论状态）：有就写进 *pOut 交回真
bool TrainJobStore::latestFor(const QString& strStation, const QString& strNode, TrainJobRecord* pOut) const {
    // 20261031 ZJH 从新到旧找
    for (const TrainJobRecord& r : list()) {
        // 20261031 ZJH 工位与节点都对上
        if (r.strStation == strStation && r.strNode == strNode) {
            *pOut = r;     // 20261031 ZJH 交出这一单
            return true;   // 20261027 ZJH 新到旧的第一个
        }
    }
    return false;   // 20261027 ZJH 没有
}

// 20261031 ZJH 新作业号：按当前时刻起名，撞了就加序号
QString TrainJobStore::newJobId(qint64 nNowMs, const QStringList& lstTaken) const {
    // 20261031 ZJH 基础号：本地时间的「年月日-时分秒」
    const QString strBase = QDateTime::fromMSecsSinceEpoch(nNowMs).toString(QStringLiteral("yyyyMMdd-HHmmss"));
    // 20261031 ZJH 第 1 个不加序号，之后从 -2 起试，直到不撞
    for (int k = 1;; ++k) {
        // 20261031 ZJH k 为 1 用基础号，否则加「-k」
        const QString strId = k == 1 ? strBase : strBase + QLatin1Char('-') + QString::number(k);
        // 20261031 ZJH 调用方给的已占用号里有，或目录里已有同名记录：换下一个
        if (lstTaken.contains(strId) || QFileInfo::exists(m_strDir + QLatin1Char('/') + strId + QStringLiteral(".json"))) continue;
        return strId;   // 20261027 ZJH 不撞
    }
}

// 20261031 ZJH 读姊妹作业目录下的 status.json：读不到交回 bReadable 为假的空状态
SisterStatus readSisterStatus(const QString& strJobDir) {
    SisterStatus s;       // 20261031 ZJH 缺省是读不到
    bool bOk = false;     // 20261031 ZJH 文件读没读到
    const QJsonObject o = readJsonObject(strJobDir + QStringLiteral("/status.json"), &bOk);  // 20261031 ZJH 读作业目录下的状态文件
    if (!bOk) return s;   // 20261027 ZJH 读不到（训练机断开 / 还没建）
    s.bReadable = true;   // 20261031 ZJH 读到了
    s.strState = o.value(QStringLiteral("state")).toString();  // 20261031 ZJH 姊妹那边的状态键
    s.nEpoch = o.value(QStringLiteral("epoch_current")).toInt();  // 20261031 ZJH 当前第几轮
    s.nEpochTotal = o.value(QStringLiteral("epoch_total")).toInt();  // 20261031 ZJH 一共几轮
    s.nHeartbeatMs = static_cast<qint64>(o.value(QStringLiteral("heartbeat_ms")).toDouble());  // 20261031 ZJH 最后一次心跳（墙钟毫秒）
    s.strMessage = o.value(QStringLiteral("message")).toString();    // 20261031 ZJH 失败原因
    return s;   // 20261027 ZJH 读到了
}

// 20261031 ZJH 读回姊妹作业的评估：取最新一份异常评估报告，推荐线以训完算的那条为准
TrainEval readSisterEval(const QString& strJobDir) {
    TrainEval e;         // 20261031 ZJH 缺省是没有评估
    // 20261027 ZJH 评估目录（「评估」）下每次评估一个子目录：取 report.json 的 when_ms 最新的那份（没有 when_ms 按修改时间）
    const QDir dEval(strJobDir + QStringLiteral("/评估"));   // i18n: skip（姊妹项目的目录名）
    qint64 nBest = -1;   // 20261027 ZJH 最新那份的时刻
    QJsonObject oBest;   // 20261031 ZJH 最新那份的 anomaly 段
    // 20261031 ZJH 逐个评估子目录看
    for (const QString& strSub : dEval.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString strReport = dEval.filePath(strSub) + QStringLiteral("/report.json");  // 20261031 ZJH 这次评估的报告文件
        bool bOk = false;  // 20261031 ZJH 报告读没读到
        const QJsonObject o = readJsonObject(strReport, &bOk);          // 20261031 ZJH 读报告
        if (!bOk || !o.contains(QStringLiteral("anomaly"))) continue;   // 20261027 ZJH 不是异常评估 / 读坏了
        // 20261031 ZJH 这份报告的时刻：有「when_ms」用它，没有按文件修改时间
        const qint64 nWhen = o.contains(QStringLiteral("when_ms")) ? static_cast<qint64>(o.value(QStringLiteral("when_ms")).toDouble())
                                                                   : QFileInfo(strReport).lastModified().toMSecsSinceEpoch();
        // 20261031 ZJH 比已知最新的还新
        if (nWhen > nBest) {
            nBest = nWhen;  // 20261031 ZJH 记下它的时刻
            oBest = o.value(QStringLiteral("anomaly")).toObject();  // 20261031 ZJH 留下它的 anomaly 段
        }
    }
    // 20261031 ZJH 找到过一份异常评估
    if (nBest >= 0) {
        e.bHas = true;  // 20261031 ZJH 记有评估
        e.nMiss = oBest.value(QStringLiteral("escape")).toInt(-1);          // 20261031 ZJH 漏检取报告里的「escape」
        e.nOverkill = oBest.value(QStringLiteral("overkill")).toInt(-1);    // 20261031 ZJH 误判
        e.dAuc = oBest.value(QStringLiteral("auc")).toDouble(-1.0);         // 20261031 ZJH AUC（缺了为 -1）
        e.nOkImages = oBest.value(QStringLiteral("ok_images")).toInt(-1);   // 20261027 ZJH 评审 I7
        e.nNgImages = oBest.value(QStringLiteral("ng_images")).toInt(-1);   // 20261031 ZJH NG 张数（缺了为 -1）
        // 20261031 ZJH 报告说有推荐线
        if (oBest.value(QStringLiteral("has_threshold")).toBool()) {
            e.bHasThreshold = true;  // 20261031 ZJH 记有推荐线
            e.dThreshold = oBest.value(QStringLiteral("threshold")).toDouble();  // 20261031 ZJH 先取报告里的那条
        }
    }
    // 20261027 ZJH 推荐线以训完算的那条为准（姊妹项目导出时也带它进清单）
    bool bLine = false;
    // 20261031 ZJH 读训完存下的 best.anomaly.json
    const QJsonObject oLine = readJsonObject(strJobDir + QStringLiteral("/ckpt/best.anomaly.json"), &bLine);
    // 20261031 ZJH 文件在、阈值是数字
    if (bLine && oLine.value(QStringLiteral("threshold")).isDouble()) {
        e.bHas = true;  // 20261031 ZJH 有推荐线也算有评估
        e.bHasThreshold = true;  // 20261031 ZJH 记有推荐线
        e.dThreshold = oLine.value(QStringLiteral("threshold")).toDouble();  // 20261031 ZJH 覆盖报告里的那条
    }
    return e;   // 20261027 ZJH 评估一句的料
}

// 20261031 ZJH 姊妹状态 → 界面的一句进度：百分比、文案，以及有没有停、完、失败
TrainProgressView trainProgressOf(const SisterStatus& st, qint64 nNowMs, int nHeartbeatTimeoutS, bool bShared) {
    TrainProgressView v;  // 20261031 ZJH 缺省说不出进度
    // 20261031 ZJH 状态文件读不到
    if (!st.bReadable) {
        // 20261031 ZJH 只给一句原因，百分比留 -1
        v.strText = QCoreApplication::translate("TrainJob", "读不到作业状态（训练机断开，或作业目录还没建好）");
        return v;   // 20261027 ZJH 说不出进度
    }
    // 20261031 ZJH 姊妹那边训完了
    if (st.strState == QLatin1String("finished")) {
        v.nPercent = 100;  // 20261031 ZJH 训完按 100%
        v.bFinished = true;  // 20261031 ZJH 标记训完
        v.strText = QCoreApplication::translate("TrainJob", "训练完了");  // 20261031 ZJH 给界面的一句话
        return v;            // 20261031 ZJH 训完就不再看轮数与心跳
    }
    // 20261031 ZJH 失败或被停
    if (st.strState == QLatin1String("failed") || st.strState == QLatin1String("stopped")) {
        v.bFailed = true;    // 20261031 ZJH 失败与被停都标记失败
        // 20261031 ZJH 被停与失败分开说，失败带原因（没写原因也说一句）
        v.strText = st.strState == QLatin1String("stopped") ? QCoreApplication::translate("TrainJob", "训练被停了") : QCoreApplication::translate("TrainJob", "训练失败：%1").arg(st.strMessage.isEmpty() ? QCoreApplication::translate("TrainJob", "（没写原因）") : st.strMessage);
        return v;            // 20261031 ZJH 失败或被停就不再看轮数与心跳
    }
    // 20261031 ZJH 还在排队，没跑起来
    if (st.strState == QLatin1String("pending") || st.strState == QLatin1String("queued")) {
        // 20261031 ZJH 训练机要提醒开着姊妹项目，本机只说排队中
        v.strText = bShared ? QCoreApplication::translate("TrainJob", "排队中（训练机上开着姊妹项目、打开这个工程才会跑）")
                            : QCoreApplication::translate("TrainJob", "排队中");
        return v;   // 20261027 ZJH 还没跑起来（没有守护进程，裁定 A4-3）
    }
    // 20261027 ZJH probing / running：按轮数算百分比；心跳超时判停
    if (st.nEpochTotal > 0) v.nPercent = qBound(0, st.nEpoch * 100 / st.nEpochTotal, 99);
    // 20261031 ZJH 心跳停了几秒（没心跳记 0）
    const qint64 nSilentS = st.nHeartbeatMs > 0 ? (nNowMs - st.nHeartbeatMs) / 1000 : 0;
    // 20261031 ZJH 有过心跳且超时：判训练停了
    if (st.nHeartbeatMs > 0 && nSilentS > nHeartbeatTimeoutS) {
        v.bStalled = true;  // 20261031 ZJH 标记停了
        // 20261031 ZJH 训练机与本机说法不同，都带上停了几秒
        v.strText = bShared ? QCoreApplication::translate("TrainJob", "训练机上的作业停了（心跳 %1 秒没动）").arg(nSilentS)
                            : QCoreApplication::translate("TrainJob", "本机的训练进程停了（心跳 %1 秒没动）").arg(nSilentS);
        return v;           // 20261031 ZJH 心跳超时就不报训练中
    }
    // 20261031 ZJH 算得出百分比就带上轮数，否则说在准备数据
    v.strText = v.nPercent >= 0 ? QCoreApplication::translate("TrainJob", "训练中 %1%（第 %2 / %3 轮）").arg(v.nPercent).arg(st.nEpoch).arg(st.nEpochTotal) : QCoreApplication::translate("TrainJob", "训练中（准备数据）");
    return v;               // 20261031 ZJH 交回进度
}

// 20261031 ZJH AI 工具类型 → 交付包清单里的种类
QString dlKindOfTool(const QString& strToolType) {
    if (strToolType == QLatin1String("DlAnomaly")) return QStringLiteral("anomaly");  // 20261031 ZJH 异常检测
    if (strToolType == QLatin1String("DlClassify")) return QStringLiteral("classify");  // 20261031 ZJH 分类
    if (strToolType == QLatin1String("DlSegment")) return QStringLiteral("segment");    // 20261031 ZJH 分割
    return QString();   // 20261027 ZJH 不是 AI 工具
}

// 20261031 ZJH AI 工具类型 → 姊妹项目的任务键
QString sisterTaskOfTool(const QString& strToolType) {
    if (strToolType == QLatin1String("DlAnomaly")) return QStringLiteral("anomaly_detection");  // 20261031 ZJH 异常检测
    if (strToolType == QLatin1String("DlClassify")) return QStringLiteral("classification");    // 20261031 ZJH 分类
    if (strToolType == QLatin1String("DlSegment")) return QStringLiteral("semantic_segmentation");  // 20261031 ZJH 语义分割
    return QString();   // 20261027 ZJH 不是 AI 工具
}

// 20261031 ZJH 交付包轻量核对：版本、种类、格式、类别、输入、值域、权重都对才过，不过时 *pWhy 写原因
bool peekPackageFor(const QString& strDir, const QString& strToolType, QString* pName, QString* pWhy) {
    bool bOk = false;  // 20261031 ZJH 清单读没读到
    const QJsonObject o = readJsonObject(strDir + QStringLiteral("/manifest.json"), &bOk);  // 20261031 ZJH 读包目录下的清单
    // 20261031 ZJH 读不到清单
    if (!bOk) {
        // 20261031 ZJH 调用方要原因才写
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "不是交付包（目录里没有能读的 manifest.json）：%1").arg(strDir);
        return false;  // 20261031 ZJH 不是交付包
    }
    if (o.value(QStringLiteral("qdl_version")).toString() != QLatin1String("1")) {   // 20261027 ZJH 同 readManifest：只认 1
        // 20261031 ZJH 调用方要原因才写，带上读到的版本值
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包版本不认识（qdl_version = %1，只认 1）").arg(o.value(QStringLiteral("qdl_version")).toVariant().toString());
        return false;  // 20261031 ZJH 版本不认识
    }
    const QString strKind = o.value(QStringLiteral("kind")).toString();  // 20261031 ZJH 包里写的种类
    const QString strWant = dlKindOfTool(strToolType);                   // 20261031 ZJH 这个工具要的种类
    // 20261031 ZJH 不是 AI 工具，或种类对不上
    if (strWant.isEmpty() || strKind != strWant) {
        // 20261031 ZJH 调用方要原因才写
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包的种类是「%1」，这个工具要「%2」").arg(strKind, strWant);
        return false;  // 20261031 ZJH 种类不符
    }
    // 20261027 ZJH 评审 I3：同 readManifest 的拒收条件——不然 ONNX / PyTorch 包拷进配方、接上，跑起来才报
    if (o.value(QStringLiteral("format")).toString() != QLatin1String("hdl")) {
        // 20261031 ZJH 调用方要原因才写，带上包里写的格式
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包格式是「%1」，只认 hdl").arg(o.value(QStringLiteral("format")).toString());
        return false;  // 20261031 ZJH 格式不认
    }
    // 20261031 ZJH 类别名列表为空
    if (o.value(QStringLiteral("class_names")).toArray().isEmpty()) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包没写类别名");  // 20261031 ZJH 调用方要原因才写
        return false;  // 20261031 ZJH 没写类别名
    }
    const int nChannels = o.value(QStringLiteral("input_channels")).toInt();    // 20261031 ZJH 输入通道数
    // 20261031 ZJH 宽或高不是正数，或通道数不是 1 / 3
    if (o.value(QStringLiteral("input_width")).toInt() <= 0 || o.value(QStringLiteral("input_height")).toInt() <= 0 || (nChannels != 1 && nChannels != 3)) {
        // 20261031 ZJH 调用方要原因才写
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包的输入尺寸 / 通道数不对");
        return false;  // 20261031 ZJH 输入不对
    }
    // 20261031 ZJH 值域上限不大于下限
    if (o.value(QStringLiteral("range_max")).toDouble() <= o.value(QStringLiteral("range_min")).toDouble()) {
        // 20261031 ZJH 调用方要原因才写
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包的值域不对（上限不大于下限）");
        return false;  // 20261031 ZJH 值域不对
    }
    const QString strWeight = o.value(QStringLiteral("weight_file")).toString();  // 20261031 ZJH 权重文件名（相对包目录）
    // 20261031 ZJH 没写权重文件，或包目录里没有这个文件
    if (strWeight.isEmpty() || !QFileInfo::exists(strDir + QLatin1Char('/') + strWeight)) {
        // 20261031 ZJH 调用方要原因才写
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包里没有权重文件：%1").arg(strWeight);
        return false;  // 20261031 ZJH 权重不在
    }
    if (pName) *pName = QFileInfo(QDir::cleanPath(strDir)).fileName();   // 20261027 ZJH 结尾带斜杠也取到目录名
    return true;   // 20261027 ZJH 过了
}

}   // namespace quartz::ui
