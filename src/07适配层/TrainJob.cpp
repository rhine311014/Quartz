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
    *pOk = false;
    QFile f(strPath);
    if (!f.open(QIODevice::ReadOnly)) return QJsonObject();   // 20261027 ZJH 没有 / 打不开
    QJsonParseError perr{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &perr);
    if (perr.error != QJsonParseError::NoError || !doc.isObject()) return QJsonObject();   // 20261027 ZJH 坏 JSON（姊妹项目临时 + 改名写，正常不会半截）
    *pOk = true;
    return doc.object();   // 20261027 ZJH 读到了
}

}   // namespace

QString trainJobStateKey(TrainJobState eState) {
    switch (eState) {
    case TrainJobState::Submitted: return QStringLiteral("submitted");
    case TrainJobState::Running:   return QStringLiteral("running");
    case TrainJobState::Done:      return QStringLiteral("done");
    case TrainJobState::Failed:    return QStringLiteral("failed");
    case TrainJobState::Abandoned: return QStringLiteral("abandoned");
    case TrainJobState::Deployed:  return QStringLiteral("deployed");
    }
    return QStringLiteral("failed");   // 20261027 ZJH 兜底
}

TrainJobState trainJobStateFromKey(const QString& strKey, bool* pOk) {
    if (pOk) *pOk = true;
    for (const TrainJobState e : {TrainJobState::Submitted, TrainJobState::Running, TrainJobState::Done, TrainJobState::Failed,
                                  TrainJobState::Abandoned, TrainJobState::Deployed}) {
        if (trainJobStateKey(e) == strKey) return e;   // 20261027 ZJH 认得
    }
    if (pOk) *pOk = false;
    return TrainJobState::Failed;   // 20261027 ZJH 不认识
}

bool trainJobTransitionAllowed(TrainJobState eFrom, TrainJobState eTo) {
    switch (eFrom) {
    case TrainJobState::Submitted:   // 20261027 ZJH 投递：跑起来 / 失败 / 放弃
        return eTo == TrainJobState::Running || eTo == TrainJobState::Failed || eTo == TrainJobState::Abandoned;
    case TrainJobState::Running:     // 20261027 ZJH 进行：训完 / 失败 / 放弃
        return eTo == TrainJobState::Done || eTo == TrainJobState::Failed || eTo == TrainJobState::Abandoned;
    case TrainJobState::Done:        // 20261027 ZJH 训完：部署 / 放弃
        return eTo == TrainJobState::Deployed || eTo == TrainJobState::Abandoned;
    case TrainJobState::Failed:
    case TrainJobState::Abandoned:
    case TrainJobState::Deployed:
        return false;   // 20261027 ZJH 终态
    }
    return false;
}

bool trainJobActive(TrainJobState eState) { return eState == TrainJobState::Submitted || eState == TrainJobState::Running; }

QString trainWhereKey(TrainWhere eWhere) { return eWhere == TrainWhere::Local ? QStringLiteral("local") : QStringLiteral("shared"); }

QJsonObject TrainJobRecord::toJson() const {
    QJsonObject o;
    o.insert(QStringLiteral("id"), strId);
    o.insert(QStringLiteral("station"), strStation);
    o.insert(QStringLiteral("node"), strNode);
    o.insert(QStringLiteral("recipe"), strRecipe);
    o.insert(QStringLiteral("tool"), strToolType);
    o.insert(QStringLiteral("where"), trainWhereKey(eWhere));
    o.insert(QStringLiteral("project"), strProjectDir);
    o.insert(QStringLiteral("job"), strJobDir);
    if (!strPackageDir.isEmpty()) o.insert(QStringLiteral("package"), strPackageDir);
    if (!strPackageRoot.isEmpty()) o.insert(QStringLiteral("package_root"), strPackageRoot);
    if (!strDeployedRel.isEmpty()) o.insert(QStringLiteral("deployed"), strDeployedRel);
    o.insert(QStringLiteral("state"), trainJobStateKey(eState));
    o.insert(QStringLiteral("ok"), nOk);
    o.insert(QStringLiteral("ng"), nNg);
    if (eval.bHas) {   // 20261027 ZJH 有评估才写
        QJsonObject e;
        e.insert(QStringLiteral("miss"), eval.nMiss);
        e.insert(QStringLiteral("overkill"), eval.nOverkill);
        if (eval.bHasThreshold) e.insert(QStringLiteral("threshold"), eval.dThreshold);
        if (eval.dAuc >= 0.0) e.insert(QStringLiteral("auc"), eval.dAuc);
        if (eval.nOkImages >= 0) e.insert(QStringLiteral("ok_images"), eval.nOkImages);
        if (eval.nNgImages >= 0) e.insert(QStringLiteral("ng_images"), eval.nNgImages);
        o.insert(QStringLiteral("eval"), e);
    }
    if (!strMessage.isEmpty()) o.insert(QStringLiteral("message"), strMessage);
    o.insert(QStringLiteral("created_ms"), static_cast<double>(nCreatedMs));
    o.insert(QStringLiteral("updated_ms"), static_cast<double>(nUpdatedMs));
    return o;   // 20261027 ZJH 存盘用
}

bool TrainJobRecord::fromJson(const QJsonObject& o, TrainJobRecord* pOut, QString* pErr) {
    TrainJobRecord r;
    r.strId = o.value(QStringLiteral("id")).toString();
    r.strStation = o.value(QStringLiteral("station")).toString();
    r.strNode = o.value(QStringLiteral("node")).toString();
    if (r.strId.isEmpty() || r.strStation.isEmpty() || r.strNode.isEmpty()) {   // 20261027 ZJH 认不出是哪单
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录缺作业号 / 工位 / 节点");
        return false;
    }
    bool bState = false;
    r.eState = trainJobStateFromKey(o.value(QStringLiteral("state")).toString(), &bState);
    if (!bState) {
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录的状态不认识：%1").arg(o.value(QStringLiteral("state")).toString());
        return false;
    }
    r.strRecipe = o.value(QStringLiteral("recipe")).toString();
    r.strToolType = o.value(QStringLiteral("tool")).toString();
    r.eWhere = o.value(QStringLiteral("where")).toString() == QLatin1String("shared") ? TrainWhere::Shared : TrainWhere::Local;
    r.strProjectDir = o.value(QStringLiteral("project")).toString();
    r.strJobDir = o.value(QStringLiteral("job")).toString();
    r.strPackageDir = o.value(QStringLiteral("package")).toString();
    r.strPackageRoot = o.value(QStringLiteral("package_root")).toString();
    r.strDeployedRel = o.value(QStringLiteral("deployed")).toString();
    r.nOk = o.value(QStringLiteral("ok")).toInt();
    r.nNg = o.value(QStringLiteral("ng")).toInt();
    if (o.contains(QStringLiteral("eval"))) {
        const QJsonObject e = o.value(QStringLiteral("eval")).toObject();
        r.eval.bHas = true;
        r.eval.nMiss = e.value(QStringLiteral("miss")).toInt(-1);
        r.eval.nOverkill = e.value(QStringLiteral("overkill")).toInt(-1);
        r.eval.bHasThreshold = e.contains(QStringLiteral("threshold"));
        r.eval.dThreshold = e.value(QStringLiteral("threshold")).toDouble();
        r.eval.dAuc = e.value(QStringLiteral("auc")).toDouble(-1.0);
        r.eval.nOkImages = e.value(QStringLiteral("ok_images")).toInt(-1);
        r.eval.nNgImages = e.value(QStringLiteral("ng_images")).toInt(-1);
    }
    r.strMessage = o.value(QStringLiteral("message")).toString();
    r.nCreatedMs = static_cast<qint64>(o.value(QStringLiteral("created_ms")).toDouble());
    r.nUpdatedMs = static_cast<qint64>(o.value(QStringLiteral("updated_ms")).toDouble());
    *pOut = r;
    return true;   // 20261027 ZJH 读到了
}

TrainJobStore::TrainJobStore(const QString& strDir) : m_strDir(QDir::cleanPath(strDir)) {}

bool TrainJobStore::save(const TrainJobRecord& rec, QString* pErr) const {
    if (!QDir().mkpath(m_strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "建不了作业目录：%1").arg(m_strDir);
        return false;
    }
    QSaveFile f(m_strDir + QLatin1Char('/') + rec.strId + QStringLiteral(".json"));
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录写不进去：%1").arg(f.fileName());
        return false;
    }
    f.write(QJsonDocument(rec.toJson()).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录写不进去：%1").arg(f.fileName());
        return false;
    }
    return true;   // 20261027 ZJH 落盘了
}

bool TrainJobStore::load(const QString& strId, TrainJobRecord* pOut, QString* pErr) const {
    bool bOk = false;
    const QJsonObject o = readJsonObject(m_strDir + QLatin1Char('/') + strId + QStringLiteral(".json"), &bOk);
    if (!bOk) {
        if (pErr) *pErr = QCoreApplication::translate("TrainJob", "作业记录读不到：%1").arg(strId);
        return false;
    }
    return TrainJobRecord::fromJson(o, pOut, pErr);
}

QVector<TrainJobRecord> TrainJobStore::list() const {
    QVector<TrainJobRecord> out;   // 20261027 ZJH 全部
    const QStringList lstFiles = QDir(m_strDir).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name);
    for (const QString& strName : lstFiles) {
        bool bOk = false;
        const QJsonObject o = readJsonObject(m_strDir + QLatin1Char('/') + strName, &bOk);
        TrainJobRecord r;
        if (bOk && TrainJobRecord::fromJson(o, &r, nullptr)) out.push_back(r);   // 20261027 ZJH 读坏的跳过
    }
    // 20261027 ZJH 新到旧：先按投递时刻，同时刻按作业号（作业号本身按时刻起名）
    std::sort(out.begin(), out.end(), [](const TrainJobRecord& a, const TrainJobRecord& b) {
        if (a.nCreatedMs != b.nCreatedMs) return a.nCreatedMs > b.nCreatedMs;
        return a.strId > b.strId;
    });
    return out;
}

bool TrainJobStore::latestFor(const QString& strStation, const QString& strNode, TrainJobRecord* pOut) const {
    for (const TrainJobRecord& r : list()) {
        if (r.strStation == strStation && r.strNode == strNode) {
            *pOut = r;
            return true;   // 20261027 ZJH 新到旧的第一个
        }
    }
    return false;   // 20261027 ZJH 没有
}

QString TrainJobStore::newJobId(qint64 nNowMs, const QStringList& lstTaken) const {
    const QString strBase = QDateTime::fromMSecsSinceEpoch(nNowMs).toString(QStringLiteral("yyyyMMdd-HHmmss"));
    for (int k = 1;; ++k) {
        const QString strId = k == 1 ? strBase : strBase + QLatin1Char('-') + QString::number(k);
        if (lstTaken.contains(strId) || QFileInfo::exists(m_strDir + QLatin1Char('/') + strId + QStringLiteral(".json"))) continue;
        return strId;   // 20261027 ZJH 不撞
    }
}

SisterStatus readSisterStatus(const QString& strJobDir) {
    SisterStatus s;
    bool bOk = false;
    const QJsonObject o = readJsonObject(strJobDir + QStringLiteral("/status.json"), &bOk);
    if (!bOk) return s;   // 20261027 ZJH 读不到（训练机断开 / 还没建）
    s.bReadable = true;
    s.strState = o.value(QStringLiteral("state")).toString();
    s.nEpoch = o.value(QStringLiteral("epoch_current")).toInt();
    s.nEpochTotal = o.value(QStringLiteral("epoch_total")).toInt();
    s.nHeartbeatMs = static_cast<qint64>(o.value(QStringLiteral("heartbeat_ms")).toDouble());
    s.strMessage = o.value(QStringLiteral("message")).toString();
    return s;   // 20261027 ZJH 读到了
}

TrainEval readSisterEval(const QString& strJobDir) {
    TrainEval e;
    // 20261027 ZJH 评估目录（「评估」）下每次评估一个子目录：取 report.json 的 when_ms 最新的那份（没有 when_ms 按修改时间）
    const QDir dEval(strJobDir + QStringLiteral("/评估"));   // i18n: skip（姊妹项目的目录名）
    qint64 nBest = -1;   // 20261027 ZJH 最新那份的时刻
    QJsonObject oBest;
    for (const QString& strSub : dEval.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString strReport = dEval.filePath(strSub) + QStringLiteral("/report.json");
        bool bOk = false;
        const QJsonObject o = readJsonObject(strReport, &bOk);
        if (!bOk || !o.contains(QStringLiteral("anomaly"))) continue;   // 20261027 ZJH 不是异常评估 / 读坏了
        const qint64 nWhen = o.contains(QStringLiteral("when_ms")) ? static_cast<qint64>(o.value(QStringLiteral("when_ms")).toDouble())
                                                                   : QFileInfo(strReport).lastModified().toMSecsSinceEpoch();
        if (nWhen > nBest) {
            nBest = nWhen;
            oBest = o.value(QStringLiteral("anomaly")).toObject();
        }
    }
    if (nBest >= 0) {
        e.bHas = true;
        e.nMiss = oBest.value(QStringLiteral("escape")).toInt(-1);
        e.nOverkill = oBest.value(QStringLiteral("overkill")).toInt(-1);
        e.dAuc = oBest.value(QStringLiteral("auc")).toDouble(-1.0);
        e.nOkImages = oBest.value(QStringLiteral("ok_images")).toInt(-1);   // 20261027 ZJH 评审 I7
        e.nNgImages = oBest.value(QStringLiteral("ng_images")).toInt(-1);
        if (oBest.value(QStringLiteral("has_threshold")).toBool()) {
            e.bHasThreshold = true;
            e.dThreshold = oBest.value(QStringLiteral("threshold")).toDouble();
        }
    }
    // 20261027 ZJH 推荐线以训完算的那条为准（姊妹项目导出时也带它进清单）
    bool bLine = false;
    const QJsonObject oLine = readJsonObject(strJobDir + QStringLiteral("/ckpt/best.anomaly.json"), &bLine);
    if (bLine && oLine.value(QStringLiteral("threshold")).isDouble()) {
        e.bHas = true;
        e.bHasThreshold = true;
        e.dThreshold = oLine.value(QStringLiteral("threshold")).toDouble();
    }
    return e;   // 20261027 ZJH 评估一句的料
}

TrainProgressView trainProgressOf(const SisterStatus& st, qint64 nNowMs, int nHeartbeatTimeoutS, bool bShared) {
    TrainProgressView v;
    if (!st.bReadable) {
        v.strText = QCoreApplication::translate("TrainJob", "读不到作业状态（训练机断开，或作业目录还没建好）");
        return v;   // 20261027 ZJH 说不出进度
    }
    if (st.strState == QLatin1String("finished")) {
        v.nPercent = 100;
        v.bFinished = true;
        v.strText = QCoreApplication::translate("TrainJob", "训练完了");
        return v;
    }
    if (st.strState == QLatin1String("failed") || st.strState == QLatin1String("stopped")) {
        v.bFailed = true;
        v.strText = st.strState == QLatin1String("stopped") ? QCoreApplication::translate("TrainJob", "训练被停了") : QCoreApplication::translate("TrainJob", "训练失败：%1").arg(st.strMessage.isEmpty() ? QCoreApplication::translate("TrainJob", "（没写原因）") : st.strMessage);
        return v;
    }
    if (st.strState == QLatin1String("pending") || st.strState == QLatin1String("queued")) {
        v.strText = bShared ? QCoreApplication::translate("TrainJob", "排队中（训练机上开着姊妹项目、打开这个工程才会跑）")
                            : QCoreApplication::translate("TrainJob", "排队中");
        return v;   // 20261027 ZJH 还没跑起来（没有守护进程，裁定 A4-3）
    }
    // 20261027 ZJH probing / running：按轮数算百分比；心跳超时判停
    if (st.nEpochTotal > 0) v.nPercent = qBound(0, st.nEpoch * 100 / st.nEpochTotal, 99);
    const qint64 nSilentS = st.nHeartbeatMs > 0 ? (nNowMs - st.nHeartbeatMs) / 1000 : 0;
    if (st.nHeartbeatMs > 0 && nSilentS > nHeartbeatTimeoutS) {
        v.bStalled = true;
        v.strText = bShared ? QCoreApplication::translate("TrainJob", "训练机上的作业停了（心跳 %1 秒没动）").arg(nSilentS)
                            : QCoreApplication::translate("TrainJob", "本机的训练进程停了（心跳 %1 秒没动）").arg(nSilentS);
        return v;
    }
    v.strText = v.nPercent >= 0 ? QCoreApplication::translate("TrainJob", "训练中 %1%（第 %2 / %3 轮）").arg(v.nPercent).arg(st.nEpoch).arg(st.nEpochTotal) : QCoreApplication::translate("TrainJob", "训练中（准备数据）");
    return v;
}

QString dlKindOfTool(const QString& strToolType) {
    if (strToolType == QLatin1String("DlAnomaly")) return QStringLiteral("anomaly");
    if (strToolType == QLatin1String("DlClassify")) return QStringLiteral("classify");
    if (strToolType == QLatin1String("DlSegment")) return QStringLiteral("segment");
    return QString();   // 20261027 ZJH 不是 AI 工具
}

QString sisterTaskOfTool(const QString& strToolType) {
    if (strToolType == QLatin1String("DlAnomaly")) return QStringLiteral("anomaly_detection");
    if (strToolType == QLatin1String("DlClassify")) return QStringLiteral("classification");
    if (strToolType == QLatin1String("DlSegment")) return QStringLiteral("semantic_segmentation");
    return QString();   // 20261027 ZJH 不是 AI 工具
}

bool peekPackageFor(const QString& strDir, const QString& strToolType, QString* pName, QString* pWhy) {
    bool bOk = false;
    const QJsonObject o = readJsonObject(strDir + QStringLiteral("/manifest.json"), &bOk);
    if (!bOk) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "不是交付包（目录里没有能读的 manifest.json）：%1").arg(strDir);
        return false;
    }
    if (o.value(QStringLiteral("qdl_version")).toString() != QLatin1String("1")) {   // 20261027 ZJH 同 readManifest：只认 1
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包版本不认识（qdl_version = %1，只认 1）").arg(o.value(QStringLiteral("qdl_version")).toVariant().toString());
        return false;
    }
    const QString strKind = o.value(QStringLiteral("kind")).toString();
    const QString strWant = dlKindOfTool(strToolType);
    if (strWant.isEmpty() || strKind != strWant) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包的种类是「%1」，这个工具要「%2」").arg(strKind, strWant);
        return false;
    }
    // 20261027 ZJH 评审 I3：同 readManifest 的拒收条件——不然 ONNX / PyTorch 包拷进配方、接上，跑起来才报
    if (o.value(QStringLiteral("format")).toString() != QLatin1String("hdl")) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包格式是「%1」，只认 hdl").arg(o.value(QStringLiteral("format")).toString());
        return false;
    }
    if (o.value(QStringLiteral("class_names")).toArray().isEmpty()) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包没写类别名");
        return false;
    }
    const int nChannels = o.value(QStringLiteral("input_channels")).toInt();
    if (o.value(QStringLiteral("input_width")).toInt() <= 0 || o.value(QStringLiteral("input_height")).toInt() <= 0 || (nChannels != 1 && nChannels != 3)) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包的输入尺寸 / 通道数不对");
        return false;
    }
    if (o.value(QStringLiteral("range_max")).toDouble() <= o.value(QStringLiteral("range_min")).toDouble()) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包的值域不对（上限不大于下限）");
        return false;
    }
    const QString strWeight = o.value(QStringLiteral("weight_file")).toString();
    if (strWeight.isEmpty() || !QFileInfo::exists(strDir + QLatin1Char('/') + strWeight)) {
        if (pWhy) *pWhy = QCoreApplication::translate("TrainJob", "交付包里没有权重文件：%1").arg(strWeight);
        return false;
    }
    if (pName) *pName = QFileInfo(QDir::cleanPath(strDir)).fileName();   // 20261027 ZJH 结尾带斜杠也取到目录名
    return true;   // 20261027 ZJH 过了
}

}   // namespace quartz::ui
