#include "PrecisionPageController.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QScopeGuard>
#include <QSet>
#include <cmath>

namespace quartz::ui {

using vision::precision::PrecisionContext;
using vision::precision::PrecisionResult;
using vision::precision::PrecisionSession;
using vision::precision::PrecisionStatus;
using vision::precision::PrecisionStep;
using vision::precision::PrecisionThresholds;

namespace {

// 20261012 ZJH 键里的分隔符：U+001F（工位名是现场起的，可能带「|」之类的字符）
constexpr QChar kKeySep = QChar(u'\x1f');

// 20261012 ZJH 对象的身份键：工位 + 位置工位名（检测工位没有位置工位）。评审 B-M2：不按位置下标——位置表增删、换序后旧结果会挂到别的位置上
QString targetId(const PrecisionTarget& t) {
    return t.strStation + kKeySep + t.strPosStation;   // 20261012 ZJH 返回键
}

// 20261012 ZJH 评审 B-I5：两份 JSON 里变了的键，写成「键=值；键=值」的改前 / 改后两栏（只列变了的）
void jsonDiff(const QJsonObject& oOld, const QJsonObject& oNew, QString* pBefore, QString* pAfter) {
    QStringList lstBefore, lstAfter;   // 20261012 ZJH 改前、改后
    for (auto it = oNew.begin(); it != oNew.end(); ++it) {
        const QJsonValue vOld = oOld.value(it.key());
        if (vOld == it.value()) continue;   // 20261012 ZJH 没变的不列
        lstBefore << QStringLiteral("%1=%2").arg(it.key(), vOld.toVariant().toString());   // i18n: skip（键值拼接）
        lstAfter << QStringLiteral("%1=%2").arg(it.key(), it.value().toVariant().toString());   // i18n: skip（键值拼接）
    }
    *pBefore = lstBefore.join(QStringLiteral("; "));   // i18n: skip（分隔符）
    *pAfter = lstAfter.join(QStringLiteral("; "));     // i18n: skip（分隔符）
}

// 20261012 ZJH 「一键测纯视觉项」包含的步（§9.6：1 / 2 / 3 / 5）
QVector<PrecisionStep> pureVisionSteps() {
    QVector<PrecisionStep> vec;
    for (PrecisionStep e : vision::precision::allPrecisionSteps()) {
        if (vision::precision::precisionStepInfo(e).bPureVision) vec << e;   // 20261012 ZJH 按目录里的标记取，不在这里另写一份
    }
    return vec;   // 20261012 ZJH 返回纯视觉的几步
}

}   // 20261012 ZJH namespace

// ============================================================================
// 20261012 ZJH 参数 ↔ JSON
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
    o.insert(QStringLiteral("handEyeStepMm"), p.dHandEyeStepMm);   // 20261012 ZJH Q9b-T5 第 6 步九宫格步长（0 = 自动）
    o.insert(QStringLiteral("handEyeShots"), p.nHandEyeShots);     // 20261012 ZJH Q9b-T5 第 6 步每点张数
    return o;   // 20261012 ZJH 返回参数对象
}

PrecisionParams precisionParamsFromJson(const QJsonObject& o) {
    PrecisionParams p;   // 20261012 ZJH 缺键取缺省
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
    fnDbl("handEyeStepMm", &p.dHandEyeStepMm);   // 20261012 ZJH Q9b-T5
    fnInt("handEyeShots", &p.nHandEyeShots);     // 20261012 ZJH Q9b-T5
    return p;   // 20261012 ZJH 返回参数
}

// ============================================================================
// 20261012 ZJH PrecisionPageController
// ============================================================================

PrecisionPageController::PrecisionPageController(QObject* pParent) : QObject(pParent), m_pJob(new PrecisionCheckJob(this)) {}

PrecisionPageController::~PrecisionPageController() = default;   // 20261012 ZJH 作业是子对象：析构时中止并等线程收尾

void PrecisionPageController::setHooks(PrecisionPageHooks hooks) {
    m_hooks = std::move(hooks);
}

void PrecisionPageController::refreshStations() {
    m_vecStations = m_hooks.fnStations ? m_hooks.fnStations() : QVector<PrecisionStationEntry>();   // 20261012 ZJH 现取
    // 20261012 ZJH 评审 B-M2：工位表里没有了的对象、资产目录变了（换了方案 / 换型）的工位，旧结果一律清掉——不进下一份报告
    QSet<QString> setIds;                // 20261012 ZJH 新表里的对象
    QHash<QString, QString> hashDirs;    // 20261012 ZJH 新表里各工位的资产目录
    for (const PrecisionStationEntry& e : m_vecStations) {
        for (const PrecisionTarget& t : e.vecTargets) setIds.insert(targetId(t));
        hashDirs.insert(e.strName, m_hooks.fnAssetsDir ? m_hooks.fnAssetsDir(e.strName) : QString());
    }
    QSet<QString> setMoved;   // 20261012 ZJH 资产目录变了的工位
    for (auto it = hashDirs.cbegin(); it != hashDirs.cend(); ++it) {
        if (m_hashAssetsDir.contains(it.key()) && m_hashAssetsDir.value(it.key()) != it.value()) setMoved.insert(it.key());
    }
    for (auto it = m_mapResults.begin(); it != m_mapResults.end();) {
        const QString strId = it.key().left(it.key().lastIndexOf(kKeySep));   // 20261012 ZJH 「工位 · 位置工位」
        const QString strSt = strId.left(strId.indexOf(kKeySep));             // 20261012 ZJH 工位
        if (!setIds.contains(strId) || setMoved.contains(strSt)) it = m_mapResults.erase(it);
        else ++it;
    }
    m_hashAssetsDir = hashDirs;
    // 20261012 ZJH 尽量保持当前选择：工位还在就留着（对象下标越界就回 0），不在了选第一个
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry) {
        m_strStation = m_vecStations.isEmpty() ? QString() : m_vecStations.first().strName;
        m_nTarget = 0;
        loadStationConfig();
    } else {
        if (m_nTarget >= pEntry->vecTargets.size()) m_nTarget = 0;
        if (setMoved.contains(m_strStation)) loadStationConfig();   // 20261012 ZJH 换了方案：阈值与参数按新资产目录重读
    }
    emit changed();
}

const PrecisionStationEntry* PrecisionPageController::currentEntry() const {
    for (const PrecisionStationEntry& e : m_vecStations) {
        if (e.strName == m_strStation) return &e;   // 20261012 ZJH 返回当前工位
    }
    return nullptr;   // 20261012 ZJH 返回空：没有
}

bool PrecisionPageController::selectStation(const QString& strName) {
    for (const PrecisionStationEntry& e : m_vecStations) {
        if (e.strName != strName) continue;
        if (m_strStation != strName) {   // 20261012 ZJH 换了工位：读它的阈值与参数、对象回第一个
            m_strStation = strName;
            m_nTarget = 0;
            loadStationConfig();
        }
        emit changed();
        return true;   // 20261012 ZJH 返回选中
    }
    return false;   // 20261012 ZJH 返回假：没有这个工位
}

bool PrecisionPageController::selectTarget(int nIndex) {
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry || nIndex < 0 || nIndex >= pEntry->vecTargets.size()) return false;   // 20261012 ZJH 越界
    m_nTarget = nIndex;
    emit changed();
    return true;   // 20261012 ZJH 返回选中
}

const PrecisionTarget* PrecisionPageController::currentTarget() const {
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry || m_nTarget < 0 || m_nTarget >= pEntry->vecTargets.size()) return nullptr;
    return &pEntry->vecTargets[m_nTarget];   // 20261012 ZJH 返回当前对象
}

bool PrecisionPageController::handEyeWalks() const {
    const PrecisionTarget* pT = currentTarget();   // 20261013 ZJH 当前对象
    return pT && m_hooks.fnContext && vision::precision::precisionHandEyeWalks(m_hooks.fnContext(*pT));
}

bool PrecisionPageController::applicable(PrecisionStep eStep, QString* pWhy) const {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) {
        if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "没有工位");
        return false;   // 20261012 ZJH 返回不适用：没对象
    }
    if (!m_hooks.fnContext) return true;   // 20261012 ZJH 不知道工位情况：不拦
    return vision::precision::precisionApplicable(eStep, m_hooks.fnContext(*pT), pWhy);   // 20261012 ZJH 返回按工位情况判
}

QString PrecisionPageController::keyOf(const PrecisionTarget& t, PrecisionStep eStep) const {
    return targetId(t) + kKeySep + QString::number(static_cast<int>(eStep));   // 20261012 ZJH 返回「工位 · 位置工位 · 步号」
}

const PrecisionResult* PrecisionPageController::resultFor(const PrecisionTarget& t, PrecisionStep eStep) const {
    const auto it = m_mapResults.constFind(keyOf(t, eStep));
    return it == m_mapResults.constEnd() ? nullptr : &it.value();   // 20261012 ZJH 返回最新结果（没测过 = 空）
}

const PrecisionResult* PrecisionPageController::resultOf(PrecisionStep eStep) const {
    const PrecisionTarget* pT = currentTarget();
    return pT ? resultFor(*pT, eStep) : nullptr;   // 20261012 ZJH 返回当前对象这一步的结果
}

void PrecisionPageController::storeResult(const PrecisionTarget& t, const PrecisionResult& r) {
    m_mapResults.insert(keyOf(t, r.eStep), r);   // 20261012 ZJH 同一对象同一步只留最新一次
}

// ---------------------------------------------------------------- 阈值与参数
QString PrecisionPageController::configFile(const QString& strStation) const {
    const QString strDir = m_hooks.fnAssetsDir ? m_hooks.fnAssetsDir(strStation) : QString();
    return strDir.isEmpty() ? QString() : QDir(strDir).filePath(QStringLiteral("precision.json"));   // 20261012 ZJH 返回 precision.json 路径
}

void PrecisionPageController::readStationConfig(const QString& strStation, PrecisionThresholds* pThr, PrecisionParams* pParams, QString* pWarn) const {
    *pThr = PrecisionThresholds();               // 20261012 ZJH 先缺省
    if (pParams) *pParams = PrecisionParams();
    const QString strFile = configFile(strStation);
    if (strFile.isEmpty() || !QFileInfo::exists(strFile)) return;   // 20261012 ZJH 没存过：缺省
    QString strErr;
    if (!vision::precision::loadPrecisionThresholds(strFile, pThr, &strErr)) {
        if (pWarn) *pWarn = strErr;   // 20261012 ZJH 坏文件：照缺省、交回原因
        return;
    }
    if (!pParams) return;   // 20261012 ZJH 只要阈值
    QFile f(strFile);
    if (f.open(QIODevice::ReadOnly)) {   // 20261012 ZJH 参数在同一个文件的 "params" 下
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (doc.isObject()) *pParams = precisionParamsFromJson(doc.object().value(QStringLiteral("params")).toObject());
    }
}

void PrecisionPageController::loadStationConfig() {
    QString strWarn;   // 20261012 ZJH 坏文件的原因
    readStationConfig(m_strStation, &m_thr, &m_params, &strWarn);
    if (!strWarn.isEmpty()) emit message(strWarn, 1);   // 20261012 ZJH 坏文件：照缺省、说出来
}

bool PrecisionPageController::saveStationConfig(QString* pErr) {
    const QString strFile = configFile(m_strStation);
    if (strFile.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "方案还没保存过，阈值与参数没地方存");
        return false;   // 20261012 ZJH 返回失败：没有资产目录
    }
    if (!QDir().mkpath(QFileInfo(strFile).absolutePath())) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "建不了目录：%1").arg(QFileInfo(strFile).absolutePath());
        return false;
    }
    QJsonObject o = m_thr.toJson();                                     // 20261012 ZJH 阈值在顶层（loadPrecisionThresholds 读顶层）
    o.insert(QStringLiteral("params"), precisionParamsToJson(m_params));  // 20261012 ZJH 参数在 "params" 下
    QSaveFile f(strFile);   // 20261012 ZJH 写完整再换上
    if (!f.open(QIODevice::WriteOnly)) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "写不了 %1：%2").arg(strFile, f.errorString());
        return false;
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "%1 没存上：%2").arg(strFile, f.errorString());
        return false;
    }
    return true;   // 20261012 ZJH 返回存好
}

bool PrecisionPageController::setThresholds(const PrecisionThresholds& t, QString* pErr) {
    const QJsonObject oNew = t.toJson();
    // 20261012 ZJH 评审 B-M6：阈值都得是正数——0 会让这一次会话全部判超差，存盘再读回又变成缺省（会话与盘上不一致）
    for (auto it = oNew.begin(); it != oNew.end(); ++it) {
        const double d = it.value().toDouble();
        if (!std::isfinite(d) || d <= 0.0) {
            if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "阈值要大于 0（%1）").arg(it.key());
            return false;   // 20261012 ZJH 返回拒绝：不生效、不存
        }
    }
    const QJsonObject oOld = m_thr.toJson();
    if (oNew == oOld) return true;   // 20261012 ZJH 评审 B-I5：没变：不存、不记审计（在框里点一下再点别处不算改）
    m_thr = t;   // 20261012 ZJH 先生效（这一次会话的判定按新阈值）
    const bool bOk = saveStationConfig(pErr);
    if (bOk && m_hooks.fnAudit) {   // 20261012 ZJH 评审 B-I5：改前 / 改后两栏写变了的键与新旧值
        QString strBefore, strAfter;
        jsonDiff(oOld, oNew, &strBefore, &strAfter);
        m_hooks.fnAudit(QStringLiteral("精度体检/改阈值"), QStringLiteral("%1 · %2").arg(m_strStation, strBefore),   // i18n: skip（审计键与拼接）
                        QStringLiteral("%1 · %2").arg(m_strStation, strAfter));                                         // i18n: skip（拼接）
    }
    emit changed();
    return bOk;   // 20261012 ZJH 返回存没存上
}

bool PrecisionPageController::setParams(const PrecisionParams& p, QString* pErr) {
    const QJsonObject oOld = precisionParamsToJson(m_params);
    const QJsonObject oNew = precisionParamsToJson(p);
    if (oNew == oOld) return true;   // 20261012 ZJH 评审 B-I5：没变：不存、不记
    m_params = p;
    const bool bOk = saveStationConfig(pErr);
    // 20261012 ZJH 评审 B-I5：参数也记审计——转角 / 步长 / 走开距离决定平台走多远
    if (bOk && m_hooks.fnAudit) {
        QString strBefore, strAfter;
        jsonDiff(oOld, oNew, &strBefore, &strAfter);
        m_hooks.fnAudit(QStringLiteral("精度体检/改参数"), QStringLiteral("%1 · %2").arg(m_strStation, strBefore),   // i18n: skip（审计键与拼接）
                        QStringLiteral("%1 · %2").arg(m_strStation, strAfter));                                         // i18n: skip（拼接）
    }
    emit changed();
    return bOk;   // 20261012 ZJH 返回存没存上
}

// ---------------------------------------------------------------- 跑
bool PrecisionPageController::busy() const {
    return m_bBusy;   // 20261012 ZJH 在跑（含设金样）
}

bool PrecisionPageController::startTasks(const QVector<PrecisionTask>& vecTasks, const PrecisionThresholds& thr, RunOrigin eOrigin,
                                         std::function<void(bool bAborted)> fnAfter, QString* pErr) {
    if (m_bBusy) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "体检在跑，先等它完或中止");
        return false;   // 20261012 ZJH 返回拒绝：在跑
    }
    // 20261012 ZJH 读方案的三个钩子（工位情况、残差键、金样目录）只在界面线程调：开跑前逐个算好，作业线程只拿算好的表。
    // 方案归界面线程所有，作业线程直接读会和编辑撞
    PrecisionHooks h = m_hooks.job;
    // 20261012 ZJH 评审 B-M13：作业钩子里读方案的三个一律换成查表（页面钩子没给 = 空：不判适用性 / 那一步报缺钩子），作业线程不碰方案
    h.fnContext = nullptr;
    h.fnResidualKeys = nullptr;
    h.fnGoldenDir = nullptr;
    QHash<QString, PrecisionContext> mapCtx;          // 20261012 ZJH 对象 → 工位情况
    QHash<QString, QStringList> mapKeys;              // 20261012 ZJH 拍图工位 → 残差键
    QHash<QString, QString> mapGolden;                // 20261012 ZJH 拍图工位 → 金样目录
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
    if (m_hooks.fnBeforeRun) m_hooks.fnBeforeRun();   // 20261012 ZJH 组合根拍快照（运行器、中枢只许在界面线程查）
    m_vecRunTargets.clear();
    for (const PrecisionTask& task : vecTasks) m_vecRunTargets << task.target;   // 20261012 ZJH 与任务同序
    const QString strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();   // 20261012 ZJH 评审 B-M3：谁测的（报告每行写）
    m_eOrigin = eOrigin;   // 20261012 ZJH 评审 B-I3：谁发起的
    m_bBusy = true;
    emit busyChanged(true);
    const bool bStarted = m_pJob->start(
        h, thr, vecTasks,
        [this, strOperator](int i, const PrecisionResult& r) {   // 20261012 ZJH 一条测完：记下（带测量人）、页面重刷
            PrecisionResult rNamed = r;
            rNamed.strOperator = strOperator;
            if (i >= 0 && i < m_vecRunTargets.size()) storeResult(m_vecRunTargets[i], rNamed);
            emit changed();
        },
        [this, vecTasks](int i) {   // 20261012 ZJH 开始测第 i 条：提示一句
            if (i < 0 || i >= vecTasks.size()) return;
            emit message(QCoreApplication::translate("PrecisionPageController", "正在测：%1 · 第 %2 步「%3」")
                             .arg(vecTasks[i].target.strLabel)
                             .arg(static_cast<int>(vecTasks[i].eStep))
                             .arg(vision::precision::precisionStepInfo(vecTasks[i].eStep).strName),
                         0);
        },
        [this, fnAfter](bool bAborted) {   // 20261012 ZJH 全部完
            m_bBusy = false;
            emit busyChanged(false);
            if (fnAfter) fnAfter(bAborted);
            emit message(bAborted ? QCoreApplication::translate("PrecisionPageController", "体检已中止")
                                  : QCoreApplication::translate("PrecisionPageController", "体检测完"),
                         bAborted ? 1 : 0);
            emit changed();
        },
        pErr);
    if (!bStarted) {   // 20261012 ZJH 没开成：放闲
        m_bBusy = false;
        emit busyChanged(false);
    }
    return bStarted;   // 20261012 ZJH 返回开没开跑
}

bool PrecisionPageController::runStep(PrecisionStep eStep, QString* pErr) {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;   // 20261012 ZJH 返回拒绝：没对象
    }
    PrecisionTask task;
    task.eStep = eStep;
    task.target = *pT;
    task.params = m_params;
    return startTasks({task}, m_thr, RunOrigin::Page, nullptr, pErr);   // 20261012 ZJH 返回开没开跑
}

bool PrecisionPageController::runPureVision(QString* pErr) {
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;
    }
    QVector<PrecisionTask> vecTasks;   // 20261012 ZJH 全部对象 × 纯视觉的几步（适用的）
    for (const PrecisionTarget& t : pEntry->vecTargets) {
        const PrecisionContext ctx = m_hooks.fnContext ? m_hooks.fnContext(t) : PrecisionContext();
        for (PrecisionStep e : pureVisionSteps()) {
            if (m_hooks.fnContext && !vision::precision::precisionApplicable(e, ctx, nullptr)) continue;   // 20261012 ZJH 不适用的不排
            PrecisionTask task;
            task.eStep = e;
            task.target = t;
            task.params = m_params;
            vecTasks << task;
        }
    }
    if (vecTasks.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "这个工位没有能测的纯视觉项");
        return false;   // 20261012 ZJH 返回拒绝：一项都不适用
    }
    return startTasks(vecTasks, m_thr, RunOrigin::Page, nullptr, pErr);   // 20261012 ZJH 返回开没开跑
}

// 20261019 ZJH Q14b 评审 B-D1 / A-S1：生产中巡哪个工位、巡不巡得了（见头文件）
PrecisionStationEntry PrecisionPageController::productionPatrolEntry(const QString& strStation, QString* pWhy) const {
    // 20261019 ZJH 现取一份（接了钩子就问钩子：方案此刻的工位；没接用页面的表）——不动页面的表与选择
    const QVector<PrecisionStationEntry> vecStations = m_hooks.fnStations ? m_hooks.fnStations() : m_vecStations;
    // 20261019 ZJH 线在跑时能不能巡：装配工位借中枢（同看板）；检测工位没有停线提醒才能巡（有提醒 = 会吞掉或串掉生产帧）
    const auto safeInProduction = [](const PrecisionStationEntry& e) {
        return e.eKind == vision::precision::PrecisionStationKind::Assembly || e.strNote.isEmpty();   // 20261019 ZJH 装配，或没有停线提醒的检测工位
    };
    if (strStation.isEmpty()) {   // 20261019 ZJH 没指名：第一个能巡的
        for (const PrecisionStationEntry& e : vecStations) {   // 20261019 ZJH 按工位表的顺序
            if (!e.vecTargets.isEmpty() && safeInProduction(e)) return e;   // 20261019 ZJH 有对象、在跑时巡得了
        }
        // 20261019 ZJH 一个都没有：说清楚检测工位要停线后在体检页里测
        if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "没有能在生产中巡检的工位（检测工位要停线后在精度体检页里测）");
        return PrecisionStationEntry();   // 20261019 ZJH 空条目 = 巡不了
    }
    for (const PrecisionStationEntry& e : vecStations) {   // 20261019 ZJH 指名的：按名字找
        if (e.strName != strStation) continue;   // 20261019 ZJH 不是它
        if (e.vecTargets.isEmpty()) {   // 20261019 ZJH 没有对象：巡了也是空跑
            if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "「%1」没有可巡检的对象").arg(strStation);   // 20261019 ZJH 写原因
            return PrecisionStationEntry();   // 20261019 ZJH 巡不了
        }
        if (!safeInProduction(e)) {   // 20261019 ZJH 带停线提醒的检测工位：在跑时巡会吞掉或串掉生产帧
            if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "「%1」不能在生产中巡检：%2").arg(strStation, e.strNote);   // 20261019 ZJH 原因带那句停线提醒
            return PrecisionStationEntry();   // 20261019 ZJH 巡不了
        }
        return e;   // 20261019 ZJH 巡得了
    }
    if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "没有工位「%1」").arg(strStation);   // 20261019 ZJH 找不到
    return PrecisionStationEntry();   // 20261019 ZJH 巡不了
}

bool PrecisionPageController::runGoldenPatrol(const QString& strStation, PatrolDoneFn fnDone, QString* pErr) {
    QVector<PrecisionTarget> vecTargets;   // 20261012 ZJH 这个工位的全部对象
    // 20261019 ZJH Q14b 评审 A-M1：先现取（接了钩子就问钩子）——页面的表在换型后是旧的，同名工位会拿到旧方案的对象；
    // 没接钩子才用页面的表（20261012 ZJH 评审 B-I1：页面的表可能是旧的或从没打开过，不动页面的表与选择）
    if (m_hooks.fnStations) {   // 20261019 ZJH 接了钩子：方案此刻的工位
        for (const PrecisionStationEntry& e : m_hooks.fnStations()) {
            if (e.strName == strStation) vecTargets = e.vecTargets;   // 20261019 ZJH 找到：它的对象
        }
    } else {   // 20261019 ZJH 没接钩子（用例）：页面的表
        for (const PrecisionStationEntry& e : m_vecStations) {   // 20261019 ZJH 逐个工位
            if (e.strName == strStation) vecTargets = e.vecTargets;   // 20261019 ZJH 找到：它的对象
        }
    }
    if (vecTargets.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "没有工位「%1」").arg(strStation);
        return false;   // 20261012 ZJH 返回拒绝：没这个工位
    }
    QVector<PrecisionTask> vecTasks;   // 20261012 ZJH 全部对象的第 1 步
    for (const PrecisionTarget& t : vecTargets) {
        PrecisionTask task;
        task.eStep = PrecisionStep::Ods;
        task.target = t;
        vecTasks << task;
    }
    PrecisionThresholds thr;   // 20261012 ZJH 评审 B-I1：被巡检工位自己的阈值（现场给它改的才生效）
    QString strWarn;
    readStationConfig(strStation, &thr, nullptr, &strWarn);
    if (!strWarn.isEmpty()) emit message(strWarn, 1);   // 20261012 ZJH 坏文件：照缺省跑、说出来
    return startTasks(vecTasks, thr, RunOrigin::Patrol, [this, strStation, vecTargets, fnDone](bool bAborted) {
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
        QString strSummary;   // 20261012 ZJH 评审 B-M9 / B-M3：结论带工位名（看板换了工位、审计里都认得出是哪个）
        if (bAborted) strSummary = QCoreApplication::translate("PrecisionPageController", "「%1」金标巡检已中止").arg(strStation);
        else if (bAllPass) strSummary = QCoreApplication::translate("PrecisionPageController", "「%1」金标巡检通过：%2 个位置都与金样一致").arg(strStation).arg(nPass);
        else strSummary = QCoreApplication::translate("PrecisionPageController", "「%1」金标巡检：%2")
                              .arg(strStation, lstIssues.join(QCoreApplication::translate("PrecisionPageController", "；")));
        if (m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/金标巡检"), QString(), strSummary);   // i18n: skip（审计键）
        if (fnDone) fnDone(strSummary, bAllPass);
    }, pErr);
}

void PrecisionPageController::abort() {
    m_pJob->abort();   // 20261012 ZJH 当前这一拍做完就停；走位步照样回起点、还中枢
}

bool PrecisionPageController::runningFromPage() const {
    return m_bBusy && m_eOrigin == RunOrigin::Page;   // 20261012 ZJH 返回：页面发起的在跑
}

bool PrecisionPageController::patrolRunning() const {
    return m_bBusy && m_eOrigin == RunOrigin::Patrol;   // 20261012 ZJH 返回：A 面巡检在跑
}

void PrecisionPageController::abortPageRuns(const QString& strWhy) {
    if (!runningFromPage()) return;   // 20261012 ZJH 没在跑 / 是巡检：不动
    m_pJob->abort();                  // 20261012 ZJH 当前这一拍做完就停；走位步照样回起点、还中枢
    if (!strWhy.isEmpty()) emit message(strWhy, 1);
}

void PrecisionPageController::abortPatrol() {
    if (patrolRunning()) m_pJob->abort();   // 20261012 ZJH 巡检在跑才停（不误停页面发起的）
}

void PrecisionPageController::abortAndWait() {
    m_pJob->abort();      // 20261012 ZJH 请求中止
    m_pJob->waitIdle();   // 20261012 ZJH 等作业线程收尾（走位步回起点、还中枢之后才返回）；回调照常排到界面线程
}

bool PrecisionPageController::hasGolden() const {
    const PrecisionTarget* pT = currentTarget();
    if (!pT || !m_hooks.fnGoldenDir) return false;
    const QString strDir = m_hooks.fnGoldenDir(pT->imageStation());
    return !strDir.isEmpty() && vision::precision::hasGolden(strDir);   // 20261012 ZJH 返回有没有金样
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
    const QString strSt = pT->imageStation();                               // 20261012 ZJH 拍图的工位
    const QString strDir = m_hooks.fnGoldenDir(strSt);                      // 20261012 ZJH 界面线程上取好
    if (strDir.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "方案还没保存过，金样没地方存");
        return false;
    }
    const QString strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();
    // 20261012 ZJH 评审 B-I2 / A-I4：装配位置上取帧也借中枢（同第 1/2/3 步，裁定 Q6-R10）——只取帧请求先上膛会占住位置工位的等帧位，
    // 这期间 PLC 来的动作在端口上膛被拒、这一件按采集失败回 PLC
    const PrecisionTarget t = *pT;
    const auto fnBorrow = m_hooks.job.fnBorrow;      // 20261012 ZJH 作业线程上调
    const auto fnGiveBack = m_hooks.job.fnGiveBack;  // 20261012 ZJH 作业线程上调
    if (t.isAssembly() && (!fnBorrow || !fnGiveBack)) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "缺借 / 还装配工位的钩子（组合根没接上）");
        return false;
    }
    if (m_hooks.fnBeforeRun) m_hooks.fnBeforeRun();   // 20261012 ZJH 组合根拍快照
    const auto fnGrab = m_hooks.job.fnGrab;   // 20261012 ZJH 作业线程上调
    m_eOrigin = RunOrigin::Page;              // 20261012 ZJH 评审 B-I3：页面发起的
    m_bBusy = true;
    emit busyChanged(true);
    const bool bStarted = m_pJob->startWork(
        [fnGrab, fnBorrow, fnGiveBack, t, strSt, strDir, roi, strOperator](const std::atomic_bool&, bool* pbOk) -> QString {
            *pbOk = false;
            if (t.isAssembly()) {   // 20261012 ZJH 借不到 = 有动作在跑 / 别人借着：一帧都不取
                QString strWhy;
                if (!fnBorrow(t.strStation, &strWhy)) {
                    return QCoreApplication::translate("PrecisionPageController", "借不到装配工位「%1」：%2").arg(t.strStation, strWhy);
                }
            }
            const auto giveBack = qScopeGuard([&] {   // 20261012 ZJH 取没取成、抛没抛异常都还
                if (t.isAssembly()) fnGiveBack(t.strStation);
            });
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
            if (bOk && m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/设为金样"), QString(), strSt);   // i18n: skip（审计键）
            emit message(strMsg, bOk ? 0 : 2);
            emit changed();
        },
        pErr);
    if (!bStarted) {
        m_bBusy = false;
        emit busyChanged(false);
    }
    return bStarted;   // 20261012 ZJH 返回开没开做
}

void PrecisionPageController::enterManual(double dJumpUm, const QString& strNote) {
    const PrecisionTarget* pT = currentTarget();
    if (!pT) return;   // 20261012 ZJH 没对象：不录
    PrecisionResult r = precisionManualResult(*pT, dJumpUm, strNote, m_thr);
    r.strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();   // 20261012 ZJH 评审 B-M3：谁录的
    storeResult(*pT, r);
    if (m_hooks.fnAudit) {
        m_hooks.fnAudit(QStringLiteral("精度体检/手工录入"), QString(),   // i18n: skip（审计键）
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
    if (!pEntry) return s;   // 20261012 ZJH 没工位：空报告
    // 20261012 ZJH 按对象、步号排；开始时刻取最早那条
    for (const PrecisionTarget& t : pEntry->vecTargets) {
        for (PrecisionStep e : vision::precision::allPrecisionSteps()) {
            const PrecisionResult* pR = resultFor(t, e);
            if (!pR) continue;
            s.vecResults << *pR;
            if (!s.tsStart.isValid() || (pR->tsWhen.isValid() && pR->tsWhen < s.tsStart)) s.tsStart = pR->tsWhen;
            if (!s.tsEnd.isValid() || (pR->tsWhen.isValid() && pR->tsWhen > s.tsEnd)) s.tsEnd = pR->tsWhen;   // 20261012 ZJH 评审 B-M3：最晚那条
        }
    }
    if (!s.tsStart.isValid()) s.tsStart = QDateTime::currentDateTime();
    return s;   // 20261012 ZJH 返回这一次的报告数据
}

QString PrecisionPageController::defaultReportDir() const {
    return m_hooks.fnReportsDir ? m_hooks.fnReportsDir() : QString();   // 20261012 ZJH 返回缺省目录
}

bool PrecisionPageController::exportReport(const QString& strDir, QStringList* pFiles, QString* pErr) {
    const PrecisionSession s = session();
    if (s.vecResults.isEmpty()) {
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "这个工位还没测过任何一步");
        return false;   // 20261012 ZJH 返回失败：没结果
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
    if (m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/导出报告"), QString(), lstWritten.join(QStringLiteral("；")));   // i18n: skip（审计键）
    if (pFiles) *pFiles = lstWritten;
    return true;   // 20261012 ZJH 返回写好
}

}   // 20261012 ZJH namespace quartz::ui
