#include "PrecisionPageController.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <cmath>

namespace quartz::ui {

using vision::precision::PrecisionContext;
using vision::precision::PrecisionResult;
using vision::precision::PrecisionSession;
using vision::precision::PrecisionStatus;
using vision::precision::PrecisionStep;
using vision::precision::PrecisionThresholds;

namespace {

// 20261012 ZJH 对象的身份键：工位 + 位置号（检测工位位置号 -1）
QString targetId(const PrecisionTarget& t) {
    return t.strStation + QLatin1Char('|') + QString::number(t.nPosition);   // 返回键
}

// 20261012 ZJH 「一键测纯视觉项」包含的步（§9.6：1 / 2 / 3 / 5）
QVector<PrecisionStep> pureVisionSteps() {
    QVector<PrecisionStep> vec;
    for (PrecisionStep e : vision::precision::allPrecisionSteps()) {
        if (vision::precision::precisionStepInfo(e).bPureVision) vec << e;   // 按目录里的标记取，不在这里另写一份
    }
    return vec;   // 返回纯视觉的几步
}

}   // namespace

// ============================================================================
// 参数 ↔ JSON
// ============================================================================

QJsonObject precisionParamsToJson(const PrecisionParams& p) {
    QJsonObject o;
    o.insert(QStringLiteral("repeat"), p.nRepeat);
    o.insert(QStringLiteral("featureNode"), p.strFeatureNode);
    o.insert(QStringLiteral("fieldX"), p.strFieldX);
    o.insert(QStringLiteral("fieldY"), p.strFieldY);
    o.insert(QStringLiteral("plateDescr"), p.strPlateDescr);
    o.insert(QStringLiteral("settleAwayMm"), p.dSettleAwayMm);
    o.insert(QStringLiteral("settleMs"), p.nSettleMs);
    o.insert(QStringLiteral("turnDeg"), p.dTurnDeg);
    o.insert(QStringLiteral("shotsPerAngle"), p.nShotsPerAngle);
    o.insert(QStringLiteral("stepUm"), p.dStepUm);
    o.insert(QStringLiteral("steps"), p.nSteps);
    return o;   // 返回参数对象
}

PrecisionParams precisionParamsFromJson(const QJsonObject& o) {
    PrecisionParams p;   // 缺键取缺省
    // 20261012 ZJH 数值键：有且是数才收（坏文件不让参数变成 0）
    auto fnInt = [&](const char* szKey, int* pn) { const QJsonValue v = o.value(QLatin1String(szKey)); if (v.isDouble()) *pn = v.toInt(); };
    auto fnDbl = [&](const char* szKey, double* pd) { const QJsonValue v = o.value(QLatin1String(szKey)); if (v.isDouble()) *pd = v.toDouble(); };
    auto fnStr = [&](const char* szKey, QString* ps) { const QJsonValue v = o.value(QLatin1String(szKey)); if (v.isString()) *ps = v.toString(); };
    fnInt("repeat", &p.nRepeat);
    fnStr("featureNode", &p.strFeatureNode);
    fnStr("fieldX", &p.strFieldX);
    fnStr("fieldY", &p.strFieldY);
    fnStr("plateDescr", &p.strPlateDescr);
    fnDbl("settleAwayMm", &p.dSettleAwayMm);
    fnInt("settleMs", &p.nSettleMs);
    fnDbl("turnDeg", &p.dTurnDeg);
    fnInt("shotsPerAngle", &p.nShotsPerAngle);
    fnDbl("stepUm", &p.dStepUm);
    fnInt("steps", &p.nSteps);
    return p;   // 返回参数
}

// ============================================================================
// PrecisionPageController
// ============================================================================

PrecisionPageController::PrecisionPageController(QObject* pParent) : QObject(pParent), m_pJob(new PrecisionCheckJob(this)) {}

PrecisionPageController::~PrecisionPageController() = default;   // 作业是子对象：析构时中止并等线程收尾

void PrecisionPageController::setHooks(PrecisionPageHooks hooks) {
    m_hooks = std::move(hooks);
}

void PrecisionPageController::refreshStations() {
    m_vecStations = m_hooks.fnStations ? m_hooks.fnStations() : QVector<PrecisionStationEntry>();   // 现取
    // 20261012 ZJH 尽量保持当前选择：工位还在就留着（对象下标越界就回 0），不在了选第一个
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry) {
        m_strStation = m_vecStations.isEmpty() ? QString() : m_vecStations.first().strName;
        m_nTarget = 0;
        loadStationConfig();
    } else if (m_nTarget >= pEntry->vecTargets.size()) {
        m_nTarget = 0;
    }
    emit changed();
}

const PrecisionStationEntry* PrecisionPageController::currentEntry() const {
    for (const PrecisionStationEntry& e : m_vecStations) {
        if (e.strName == m_strStation) return &e;   // 返回当前工位
    }
    return nullptr;   // 返回空：没有
}

bool PrecisionPageController::selectStation(const QString& strName) {
    for (const PrecisionStationEntry& e : m_vecStations) {
        if (e.strName != strName) continue;
        if (m_strStation != strName) {   // 换了工位：读它的阈值与参数、对象回第一个
            m_strStation = strName;
            m_nTarget = 0;
            loadStationConfig();
        }
        emit changed();
        return true;   // 返回选中
    }
    return false;   // 返回假：没有这个工位
}

bool PrecisionPageController::selectTarget(int nIndex) {
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry || nIndex < 0 || nIndex >= pEntry->vecTargets.size()) return false;   // 越界
    m_nTarget = nIndex;
    emit changed();
    return true;   // 返回选中
}

const PrecisionTarget* PrecisionPageController::currentTarget() const {
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry || m_nTarget < 0 || m_nTarget >= pEntry->vecTargets.size()) return nullptr;
    return &pEntry->vecTargets[m_nTarget];   // 返回当前对象
}

bool PrecisionPageController::applicable(PrecisionStep eStep, QString* pWhy) const {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) {
        if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "没有工位");
        return false;   // 返回不适用：没对象
    }
    if (!m_hooks.fnContext) return true;   // 不知道工位情况：不拦
    return vision::precision::precisionApplicable(eStep, m_hooks.fnContext(*pT), pWhy);   // 返回按工位情况判
}

QString PrecisionPageController::keyOf(const PrecisionTarget& t, PrecisionStep eStep) const {
    return targetId(t) + QLatin1Char('|') + QString::number(static_cast<int>(eStep));   // 返回「工位|位置|步号」
}

const PrecisionResult* PrecisionPageController::resultFor(const PrecisionTarget& t, PrecisionStep eStep) const {
    const auto it = m_mapResults.constFind(keyOf(t, eStep));
    return it == m_mapResults.constEnd() ? nullptr : &it.value();   // 返回最新结果（没测过 = 空）
}

const PrecisionResult* PrecisionPageController::resultOf(PrecisionStep eStep) const {
    const PrecisionTarget* pT = currentTarget();
    return pT ? resultFor(*pT, eStep) : nullptr;   // 返回当前对象这一步的结果
}

void PrecisionPageController::storeResult(const PrecisionTarget& t, const PrecisionResult& r) {
    m_mapResults.insert(keyOf(t, r.eStep), r);   // 同一对象同一步只留最新一次
}

// ---------------------------------------------------------------- 阈值与参数
QString PrecisionPageController::configFile(const QString& strStation) const {
    const QString strDir = m_hooks.fnAssetsDir ? m_hooks.fnAssetsDir(strStation) : QString();
    return strDir.isEmpty() ? QString() : QDir(strDir).filePath(QStringLiteral("precision.json"));   // 返回 precision.json 路径
}

void PrecisionPageController::loadStationConfig() {
    m_thr = PrecisionThresholds();   // 先缺省
    m_params = PrecisionParams();
    const QString strFile = configFile(m_strStation);
    if (strFile.isEmpty() || !QFileInfo::exists(strFile)) return;   // 没存过：缺省
    QString strErr;
    if (!vision::precision::loadPrecisionThresholds(strFile, &m_thr, &strErr)) {
        emit message(strErr, 1);   // 坏文件：照缺省、说出来
        return;
    }
    QFile f(strFile);
    if (f.open(QIODevice::ReadOnly)) {   // 参数在同一个文件的 "params" 下
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) m_params = precisionParamsFromJson(doc.object().value(QStringLiteral("params")).toObject());
    }
}

bool PrecisionPageController::saveStationConfig(QString* pErr) {
    const QString strFile = configFile(m_strStation);
    if (strFile.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "方案还没保存过，阈值与参数没地方存");
        return false;   // 返回失败：没有资产目录
    }
    if (!QDir().mkpath(QFileInfo(strFile).absolutePath())) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "建不了目录：%1").arg(QFileInfo(strFile).absolutePath());
        return false;
    }
    QJsonObject o = m_thr.toJson();                                     // 阈值在顶层（loadPrecisionThresholds 读顶层）
    o.insert(QStringLiteral("params"), precisionParamsToJson(m_params));  // 参数在 "params" 下
    QSaveFile f(strFile);   // 写完整再换上
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "写不了 %1：%2").arg(strFile, f.errorString());
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "%1 没存上：%2").arg(strFile, f.errorString());
        return false;
    }
    return true;   // 返回存好
}

bool PrecisionPageController::setThresholds(const PrecisionThresholds& t, QString* pErr) {
    m_thr = t;   // 先生效（这一次会话的判定按新阈值）
    const bool bOk = saveStationConfig(pErr);
    if (bOk && m_hooks.fnAudit) {
        m_hooks.fnAudit(QStringLiteral("精度体检/改阈值"), m_strStation);   // i18n: skip（审计键）
    }
    emit changed();
    return bOk;   // 返回存没存上
}

bool PrecisionPageController::setParams(const PrecisionParams& p, QString* pErr) {
    m_params = p;
    const bool bOk = saveStationConfig(pErr);
    emit changed();
    return bOk;   // 返回存没存上
}

// ---------------------------------------------------------------- 跑
bool PrecisionPageController::busy() const {
    return m_bBusy;   // 在跑（含设金样）
}

bool PrecisionPageController::startTasks(const QVector<PrecisionTask>& vecTasks, std::function<void(bool bAborted)> fnAfter, QString* pErr) {
    if (m_bBusy) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "体检在跑，先等它完或中止");
        return false;   // 返回拒绝：在跑
    }
    // 20261012 ZJH 读方案的三个钩子（工位情况、残差键、金样目录）只在界面线程调：开跑前逐个算好，作业线程只拿算好的表。
    // 方案归界面线程所有，作业线程直接读会和编辑撞
    PrecisionHooks h = m_hooks.job;
    // 20261012 ZJH 评审 B-M13：作业钩子里读方案的三个一律换成查表（页面钩子没给 = 空：不判适用性 / 那一步报缺钩子），作业线程不碰方案
    h.fnContext = nullptr;
    h.fnResidualKeys = nullptr;
    h.fnGoldenDir = nullptr;
    QHash<QString, PrecisionContext> mapCtx;          // 对象 → 工位情况
    QHash<QString, QStringList> mapKeys;              // 拍图工位 → 残差键
    QHash<QString, QString> mapGolden;                // 拍图工位 → 金样目录
    for (const PrecisionTask& task : vecTasks) {
        const QString strId = targetId(task.target);
        if (m_hooks.fnContext && !mapCtx.contains(strId)) mapCtx.insert(strId, m_hooks.fnContext(task.target));
        const QString strImg = task.target.imageStation();
        if (m_hooks.fnResidualKeys && !mapKeys.contains(strImg)) mapKeys.insert(strImg, m_hooks.fnResidualKeys(strImg));
        if (m_hooks.fnGoldenDir && !mapGolden.contains(strImg)) mapGolden.insert(strImg, m_hooks.fnGoldenDir(strImg));
    }
    if (m_hooks.fnContext) h.fnContext = [mapCtx](const PrecisionTarget& t) { return mapCtx.value(targetId(t)); };
    if (m_hooks.fnResidualKeys) h.fnResidualKeys = [mapKeys](const QString& s) { return mapKeys.value(s); };
    if (m_hooks.fnGoldenDir) h.fnGoldenDir = [mapGolden](const QString& s) { return mapGolden.value(s); };
    if (m_hooks.fnBeforeRun) m_hooks.fnBeforeRun();   // 组合根拍快照（运行器、中枢只许在界面线程查）
    m_vecRunTargets.clear();
    for (const PrecisionTask& task : vecTasks) m_vecRunTargets << task.target;   // 与任务同序
    m_bBusy = true;
    emit busyChanged(true);
    const bool bStarted = m_pJob->start(
        h, m_thr, vecTasks,
        [this](int i, const PrecisionResult& r) {   // 一条测完：记下、页面重刷
            if (i >= 0 && i < m_vecRunTargets.size()) storeResult(m_vecRunTargets[i], r);
            emit changed();
        },
        [this, vecTasks](int i) {   // 开始测第 i 条：提示一句
            if (i < 0 || i >= vecTasks.size()) return;
            emit message(QCoreApplication::translate("PrecisionPageController", "正在测：%1 · 第 %2 步「%3」")
                             .arg(vecTasks[i].target.strLabel)
                             .arg(static_cast<int>(vecTasks[i].eStep))
                             .arg(vision::precision::precisionStepInfo(vecTasks[i].eStep).strName),
                         0);
        },
        [this, fnAfter](bool bAborted) {   // 全部完
            m_bBusy = false;
            emit busyChanged(false);
            if (fnAfter) fnAfter(bAborted);
            emit message(bAborted ? QCoreApplication::translate("PrecisionPageController", "体检已中止")
                                  : QCoreApplication::translate("PrecisionPageController", "体检测完"),
                         bAborted ? 1 : 0);
            emit changed();
        },
        pErr);
    if (!bStarted) {   // 没开成：放闲
        m_bBusy = false;
        emit busyChanged(false);
    }
    return bStarted;   // 返回开没开跑
}

bool PrecisionPageController::runStep(PrecisionStep eStep, QString* pErr) {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;   // 返回拒绝：没对象
    }
    PrecisionTask task;
    task.eStep = eStep;
    task.target = *pT;
    task.params = m_params;
    return startTasks({task}, nullptr, pErr);   // 返回开没开跑
}

bool PrecisionPageController::runPureVision(QString* pErr) {
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;
    }
    QVector<PrecisionTask> vecTasks;   // 全部对象 × 纯视觉的几步（适用的）
    for (const PrecisionTarget& t : pEntry->vecTargets) {
        const PrecisionContext ctx = m_hooks.fnContext ? m_hooks.fnContext(t) : PrecisionContext();
        for (PrecisionStep e : pureVisionSteps()) {
            if (m_hooks.fnContext && !vision::precision::precisionApplicable(e, ctx, nullptr)) continue;   // 不适用的不排
            PrecisionTask task;
            task.eStep = e;
            task.target = t;
            task.params = m_params;
            vecTasks << task;
        }
    }
    if (vecTasks.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "这个工位没有能测的纯视觉项");
        return false;   // 返回拒绝：一项都不适用
    }
    return startTasks(vecTasks, nullptr, pErr);   // 返回开没开跑
}

bool PrecisionPageController::runGoldenPatrol(const QString& strStation, PatrolDoneFn fnDone, QString* pErr) {
    const PrecisionStationEntry* pEntry = nullptr;
    for (const PrecisionStationEntry& e : m_vecStations) {
        if (e.strName == strStation) pEntry = &e;
    }
    if (!pEntry) {   // 工位表可能是旧的：现取一次再找
        refreshStations();
        for (const PrecisionStationEntry& e : m_vecStations) {
            if (e.strName == strStation) pEntry = &e;
        }
    }
    if (!pEntry || pEntry->vecTargets.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "没有工位「%1」").arg(strStation);
        return false;   // 返回拒绝：没这个工位
    }
    QVector<PrecisionTask> vecTasks;   // 全部对象的第 1 步
    for (const PrecisionTarget& t : pEntry->vecTargets) {
        PrecisionTask task;
        task.eStep = PrecisionStep::Ods;
        task.target = t;
        vecTasks << task;
    }
    const QVector<PrecisionTarget> vecTargets = pEntry->vecTargets;
    return startTasks(vecTasks, [this, vecTargets, fnDone](bool bAborted) {
        // 20261012 ZJH 结论一句话：全过说「都与金样一致」；否则逐个点名（超差带变化量、没测成带原因）
        QStringList lstIssues;
        int nPass = 0;
        for (const PrecisionTarget& t : vecTargets) {
            const PrecisionResult* pR = resultFor(t, PrecisionStep::Ods);
            if (!pR) continue;
            if (pR->eStatus == PrecisionStatus::Pass) { ++nPass; continue; }
            if (pR->eStatus == PrecisionStatus::Fail) {
                lstIssues << QCoreApplication::translate("PrecisionPageController", "%1 超差（%2）").arg(t.strLabel, pR->strDetail);
            } else if (pR->eStatus == PrecisionStatus::NotApplicable) {
                lstIssues << QCoreApplication::translate("PrecisionPageController", "%1 不适用（%2）").arg(t.strLabel, pR->strDetail);
            } else {
                lstIssues << QCoreApplication::translate("PrecisionPageController", "%1 没测成（%2）").arg(t.strLabel, pR->strDetail);
            }
        }
        const bool bAllPass = !bAborted && lstIssues.isEmpty() && nPass == vecTargets.size();
        QString strSummary;
        if (bAborted) strSummary = QCoreApplication::translate("PrecisionPageController", "金标巡检已中止");
        else if (bAllPass) strSummary = QCoreApplication::translate("PrecisionPageController", "金标巡检通过：%1 个位置都与金样一致").arg(nPass);
        else strSummary = QCoreApplication::translate("PrecisionPageController", "金标巡检：%1")
                              .arg(lstIssues.join(QCoreApplication::translate("PrecisionPageController", "；")));
        if (m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/金标巡检"), strSummary);   // i18n: skip（审计键）
        if (fnDone) fnDone(strSummary, bAllPass);
    }, pErr);
}

void PrecisionPageController::abort() {
    m_pJob->abort();   // 当前这一拍做完就停；走位步照样回起点、还中枢
}

void PrecisionPageController::abortAndWait() {
    m_pJob->abort();      // 请求中止
    m_pJob->waitIdle();   // 等作业线程收尾（走位步回起点、还中枢之后才返回）；回调照常排到界面线程
}

bool PrecisionPageController::hasGolden() const {
    const PrecisionTarget* pT = currentTarget();
    if (!pT || !m_hooks.fnGoldenDir) return false;
    const QString strDir = m_hooks.fnGoldenDir(pT->imageStation());
    return !strDir.isEmpty() && vision::precision::hasGolden(strDir);   // 返回有没有金样
}

bool PrecisionPageController::setGolden(const vision::precision::GoldenRoi& roi, QString* pErr) {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;
    }
    if (m_bBusy) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "体检在跑，先等它完或中止");
        return false;
    }
    if (!m_hooks.job.fnGrab || !m_hooks.fnGoldenDir) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "缺取帧或金样目录的钩子（组合根没接上）");
        return false;
    }
    const QString strSt = pT->imageStation();                               // 拍图的工位
    const QString strDir = m_hooks.fnGoldenDir(strSt);                      // 界面线程上取好
    if (strDir.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "方案还没保存过，金样没地方存");
        return false;
    }
    const QString strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();
    if (m_hooks.fnBeforeRun) m_hooks.fnBeforeRun();   // 组合根拍快照
    const auto fnGrab = m_hooks.job.fnGrab;   // 作业线程上调
    m_bBusy = true;
    emit busyChanged(true);
    const bool bStarted = m_pJob->startWork(
        [fnGrab, strSt, strDir, roi, strOperator](const std::atomic_bool&, bool* pbOk) -> QString {
            *pbOk = false;
            HalconCpp::HImage hoImage;
            QString strErr;
            if (!fnGrab(strSt, &hoImage, &strErr)) {
                return QCoreApplication::translate("PrecisionPageController", "取帧失败：%1").arg(strErr);
            }
            vision::precision::GoldenRecord rec;
            rec.roi = roi;
            rec.tsWhen = QDateTime::currentDateTime();
            rec.strOperator = strOperator;
            if (!vision::precision::measureGolden(hoImage, roi, &rec.metrics, &strErr)) return strErr;
            if (!vision::precision::saveGolden(strDir, rec, hoImage, &strErr)) return strErr;
            *pbOk = true;
            return QCoreApplication::translate("PrecisionPageController", "「%1」的金样已更新：梯度峰值 %2，灰度均值 %3")
                .arg(strSt).arg(rec.metrics.dGradPeak, 0, 'f', 2).arg(rec.metrics.dMeanGray, 0, 'f', 2);
        },
        [this, strSt](bool bOk, const QString& strMsg) {
            m_bBusy = false;
            emit busyChanged(false);
            if (bOk && m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/设为金样"), strSt);   // i18n: skip（审计键）
            emit message(strMsg, bOk ? 0 : 2);
            emit changed();
        },
        pErr);
    if (!bStarted) {
        m_bBusy = false;
        emit busyChanged(false);
    }
    return bStarted;   // 返回开没开做
}

void PrecisionPageController::enterManual(double dJumpUm, const QString& strNote) {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) return;   // 没对象：不录
    const PrecisionResult r = precisionManualResult(*pT, dJumpUm, strNote, m_thr);
    storeResult(*pT, r);
    if (m_hooks.fnAudit) {
        m_hooks.fnAudit(QStringLiteral("精度体检/手工录入"),   // i18n: skip（审计键）
                        QStringLiteral("%1 · %2 µm · %3").arg(pT->strLabel).arg(dJumpUm, 0, 'f', 2).arg(strNote));   // i18n: skip（审计明细）
    }
    emit changed();
}

// ---------------------------------------------------------------- 报告
PrecisionSession PrecisionPageController::session() const {
    PrecisionSession s;
    s.strStation = m_strStation;
    s.strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();
    s.thresholds = m_thr;
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry) return s;   // 没工位：空报告
    // 20261012 ZJH 按对象、步号排；开始时刻取最早那条
    for (const PrecisionTarget& t : pEntry->vecTargets) {
        for (PrecisionStep e : vision::precision::allPrecisionSteps()) {
            const PrecisionResult* pR = resultFor(t, e);
            if (!pR) continue;
            s.vecResults << *pR;
            if (!s.tsStart.isValid() || (pR->tsWhen.isValid() && pR->tsWhen < s.tsStart)) s.tsStart = pR->tsWhen;
        }
    }
    if (!s.tsStart.isValid()) s.tsStart = QDateTime::currentDateTime();
    return s;   // 返回这一次的报告数据
}

QString PrecisionPageController::defaultReportDir() const {
    return m_hooks.fnReportsDir ? m_hooks.fnReportsDir() : QString();   // 返回缺省目录
}

bool PrecisionPageController::exportReport(const QString& strDir, QStringList* pFiles, QString* pErr) {
    const PrecisionSession s = session();
    if (s.vecResults.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "这个工位还没测过任何一步");
        return false;   // 返回失败：没结果
    }
    if (strDir.isEmpty() || !QDir().mkpath(strDir)) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "建不了报告目录：%1").arg(strDir);
        return false;
    }
    const QString strBase = QDir(strDir).filePath(vision::precision::precisionReportBaseName(s.strStation, QDateTime::currentDateTime()));
    // 20261012 ZJH 两份：Markdown（给人看、可转 PDF）与 CSV（自带 BOM，Excel 直接开）
    const QVector<QPair<QString, QString>> vecFiles{{strBase + QStringLiteral(".md"), vision::precision::precisionReportMarkdown(s)},
                                                    {strBase + QStringLiteral(".csv"), vision::precision::precisionReportCsv(s)}};
    QStringList lstWritten;
    for (const QPair<QString, QString>& file : vecFiles) {
        QSaveFile f(file.first);
        if (!f.open(QIODevice::WriteOnly)) {
            if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "写不了 %1：%2").arg(file.first, f.errorString());
            return false;
        }
        f.write(file.second.toUtf8());
        if (!f.commit()) {
            if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "%1 没存上：%2").arg(file.first, f.errorString());
            return false;
        }
        lstWritten << file.first;
    }
    if (m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/导出报告"), lstWritten.join(QStringLiteral("；")));   // i18n: skip（审计键）
    if (pFiles) *pFiles = lstWritten;
    return true;   // 返回写好
}

}   // namespace quartz::ui
