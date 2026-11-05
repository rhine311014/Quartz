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

using vision::precision::PrecisionContext;  // 20261031 ZJH 工位情况（判适用性用）
using vision::precision::PrecisionResult;   // 20261031 ZJH 体检结果
using vision::precision::PrecisionSession;  // 20261031 ZJH 一次报告的数据
using vision::precision::PrecisionStatus;   // 20261031 ZJH 体检状态
using vision::precision::PrecisionStep;     // 20261031 ZJH 九个步号
using vision::precision::PrecisionThresholds;  // 20261031 ZJH 各步阈值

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
    for (auto it = oNew.begin(); it != oNew.end(); ++it) {  // 20261031 ZJH 逐个新键
        const QJsonValue vOld = oOld.value(it.key());       // 20261031 ZJH 同一个键的旧值，没有为空
        if (vOld == it.value()) continue;   // 20261012 ZJH 没变的不列
        lstBefore << QStringLiteral("%1=%2").arg(it.key(), vOld.toVariant().toString());   // i18n: skip（键值拼接）
        lstAfter << QStringLiteral("%1=%2").arg(it.key(), it.value().toVariant().toString());   // i18n: skip（键值拼接）
    }
    *pBefore = lstBefore.join(QStringLiteral("; "));   // i18n: skip（分隔符）
    *pAfter = lstAfter.join(QStringLiteral("; "));     // i18n: skip（分隔符）
}

// 20261012 ZJH 「一键测纯视觉项」包含的步（§9.6：1 / 2 / 3 / 5）
QVector<PrecisionStep> pureVisionSteps() {
    QVector<PrecisionStep> vec;  // 20261031 ZJH 收集标记为纯视觉的步
    for (PrecisionStep e : vision::precision::allPrecisionSteps()) {         // 20261031 ZJH 按步号逐步看
        if (vision::precision::precisionStepInfo(e).bPureVision) vec << e;   // 20261012 ZJH 按目录里的标记取，不在这里另写一份
    }
    return vec;   // 20261012 ZJH 返回纯视觉的几步
}

}   // 20261012 ZJH namespace

// ============================================================================
// 20261012 ZJH 参数 ↔ JSON
// ============================================================================

QJsonObject precisionParamsToJson(const PrecisionParams& p) {
    QJsonObject o;  // 20261031 ZJH 要写进 precision.json 的 params 段
    o.insert(QStringLiteral("repeat"), p.nRepeat);  // 20261031 ZJH 第 2 步重复次数
    o.insert(QStringLiteral("featureNode"), p.strFeatureNode);  // 20261031 ZJH 第 2 步特征节点名
    o.insert(QStringLiteral("fieldX"), p.strFieldX);            // 20261031 ZJH 第 2 步 x 字段
    o.insert(QStringLiteral("fieldY"), p.strFieldY);            // 20261031 ZJH 第 2 步 y 字段
    o.insert(QStringLiteral("plateDescr"), p.strPlateDescr);    // 20261031 ZJH 第 5 步标定板描述文件
    o.insert(QStringLiteral("settleAwayMm"), p.dSettleAwayMm);  // 20261031 ZJH 第 4 步先走开的距离
    o.insert(QStringLiteral("settleMs"), p.nSettleMs);          // 20261031 ZJH 第 4 步停稳等待
    o.insert(QStringLiteral("turnDeg"), p.dTurnDeg);            // 20261031 ZJH 第 7 步转角
    o.insert(QStringLiteral("shotsPerAngle"), p.nShotsPerAngle);   // 20261031 ZJH 第 7 步每个角度的张数
    o.insert(QStringLiteral("stepUm"), p.dStepUm);                 // 20261031 ZJH 第 8 步步长
    o.insert(QStringLiteral("steps"), p.nSteps);                   // 20261031 ZJH 第 8 步去几步
    o.insert(QStringLiteral("handEyeStepMm"), p.dHandEyeStepMm);   // 20261012 ZJH Q9b-T5 第 6 步九宫格步长（0 = 自动）
    o.insert(QStringLiteral("handEyeShots"), p.nHandEyeShots);     // 20261012 ZJH Q9b-T5 第 6 步每点张数
    return o;   // 20261012 ZJH 返回参数对象
}

// 20261031 ZJH 从 precision.json 的「params」还原参数，缺键或类型不对的取缺省
PrecisionParams precisionParamsFromJson(const QJsonObject& o) {
    PrecisionParams p;   // 20261012 ZJH 缺键取缺省
    // 20261012 ZJH 数值键：有且是数才收（坏文件不让参数变成 0）
    auto fnInt = [&](const char* szKey, int* pn) { const QJsonValue v = o.value(QLatin1String(szKey)); if (v.isDouble()) *pn = v.toInt(); };
    // 20261031 ZJH 读小数键
    auto fnDbl = [&](const char* szKey, double* pd) { const QJsonValue v = o.value(QLatin1String(szKey)); if (v.isDouble()) *pd = v.toDouble(); };
    // 20261031 ZJH 读文字键
    auto fnStr = [&](const char* szKey, QString* ps) { const QJsonValue v = o.value(QLatin1String(szKey)); if (v.isString()) *ps = v.toString(); };
    fnInt("repeat", &p.nRepeat);  // 20261031 ZJH 第 2 步重复次数
    fnStr("featureNode", &p.strFeatureNode);  // 20261031 ZJH 第 2 步特征节点名
    fnStr("fieldX", &p.strFieldX);            // 20261031 ZJH 第 2 步 x 字段
    fnStr("fieldY", &p.strFieldY);            // 20261031 ZJH 第 2 步 y 字段
    fnStr("plateDescr", &p.strPlateDescr);    // 20261031 ZJH 第 5 步标定板描述文件
    fnDbl("settleAwayMm", &p.dSettleAwayMm);  // 20261031 ZJH 第 4 步先走开的距离
    fnInt("settleMs", &p.nSettleMs);          // 20261031 ZJH 第 4 步停稳等待
    fnDbl("turnDeg", &p.dTurnDeg);            // 20261031 ZJH 第 7 步转角
    fnInt("shotsPerAngle", &p.nShotsPerAngle);   // 20261031 ZJH 第 7 步每个角度的张数
    fnDbl("stepUm", &p.dStepUm);                 // 20261031 ZJH 第 8 步步长
    fnInt("steps", &p.nSteps);                   // 20261031 ZJH 第 8 步去几步
    fnDbl("handEyeStepMm", &p.dHandEyeStepMm);   // 20261012 ZJH Q9b-T5
    fnInt("handEyeShots", &p.nHandEyeShots);     // 20261012 ZJH Q9b-T5
    return p;   // 20261012 ZJH 返回参数
}

// ============================================================================
// 20261012 ZJH PrecisionPageController
// ============================================================================

PrecisionPageController::PrecisionPageController(QObject* pParent) : QObject(pParent), m_pJob(new PrecisionCheckJob(this)) {}

PrecisionPageController::~PrecisionPageController() = default;   // 20261012 ZJH 作业是子对象：析构时中止并等线程收尾

// 20261031 ZJH 组合根注入外部服务
void PrecisionPageController::setHooks(PrecisionPageHooks hooks) {
    m_hooks = std::move(hooks);  // 20261031 ZJH 收下这组服务，列工位、存配置、开跑时按需调
}

// 20261031 ZJH 重列工位：现取工位表，清掉对象没了或换了方案的旧结果，尽量保持当前选择，再通知页面
void PrecisionPageController::refreshStations() {
    m_vecStations = m_hooks.fnStations ? m_hooks.fnStations() : QVector<PrecisionStationEntry>();   // 20261012 ZJH 现取
    // 20261012 ZJH 评审 B-M2：工位表里没有了的对象、资产目录变了（换了方案 / 换型）的工位，旧结果一律清掉——不进下一份报告
    QSet<QString> setIds;                // 20261012 ZJH 新表里的对象
    QHash<QString, QString> hashDirs;    // 20261012 ZJH 新表里各工位的资产目录
    for (const PrecisionStationEntry& e : m_vecStations) {  // 20261031 ZJH 逐个工位
        for (const PrecisionTarget& t : e.vecTargets) setIds.insert(targetId(t));  // 20261031 ZJH 收下它全部对象的身份键
        // 20261031 ZJH 记下它的资产目录
        hashDirs.insert(e.strName, m_hooks.fnAssetsDir ? m_hooks.fnAssetsDir(e.strName) : QString());
    }
    QSet<QString> setMoved;   // 20261012 ZJH 资产目录变了的工位
    for (auto it = hashDirs.cbegin(); it != hashDirs.cend(); ++it) {  // 20261031 ZJH 逐个工位比资产目录
        // 20261031 ZJH 以前见过且目录变了：算换了方案
        if (m_hashAssetsDir.contains(it.key()) && m_hashAssetsDir.value(it.key()) != it.value()) setMoved.insert(it.key());
    }
    for (auto it = m_mapResults.begin(); it != m_mapResults.end();) {         // 20261031 ZJH 逐条旧结果
        const QString strId = it.key().left(it.key().lastIndexOf(kKeySep));   // 20261012 ZJH 「工位 · 位置工位」
        const QString strSt = strId.left(strId.indexOf(kKeySep));             // 20261012 ZJH 工位
        if (!setIds.contains(strId) || setMoved.contains(strSt)) it = m_mapResults.erase(it);  // 20261031 ZJH 对象没了或换了方案：删掉
        else ++it;  // 20261031 ZJH 否则留着，看下一条
    }
    m_hashAssetsDir = hashDirs;  // 20261031 ZJH 记下这次各工位的资产目录
    // 20261012 ZJH 尽量保持当前选择：工位还在就留着（对象下标越界就回 0），不在了选第一个
    const PrecisionStationEntry* pEntry = currentEntry();
    if (!pEntry) {               // 20261031 ZJH 当前工位不在了
        // 20261031 ZJH 选第一个工位，表空就为空
        m_strStation = m_vecStations.isEmpty() ? QString() : m_vecStations.first().strName;
        m_nTarget = 0;           // 20261031 ZJH 对象回第一个
        loadStationConfig();     // 20261031 ZJH 读新工位的阈值与参数
    } else {                     // 20261031 ZJH 当前工位还在
        if (m_nTarget >= pEntry->vecTargets.size()) m_nTarget = 0;  // 20261031 ZJH 对象下标越界：回第一个
        if (setMoved.contains(m_strStation)) loadStationConfig();   // 20261012 ZJH 换了方案：阈值与参数按新资产目录重读
    }
    emit changed();  // 20261031 ZJH 通知页面重刷
}

// 20261031 ZJH 当前工位的条目，没有为空
const PrecisionStationEntry* PrecisionPageController::currentEntry() const {
    for (const PrecisionStationEntry& e : m_vecStations) {  // 20261031 ZJH 逐个找
        if (e.strName == m_strStation) return &e;   // 20261012 ZJH 返回当前工位
    }
    return nullptr;   // 20261012 ZJH 返回空：没有
}

// 20261031 ZJH 选工位：换了就读它的配置、对象回第一个，再通知页面，找不到交回假
bool PrecisionPageController::selectStation(const QString& strName) {
    for (const PrecisionStationEntry& e : m_vecStations) {  // 20261031 ZJH 逐个找
        if (e.strName != strName) continue;                 // 20261031 ZJH 不是它
        if (m_strStation != strName) {   // 20261012 ZJH 换了工位：读它的阈值与参数、对象回第一个
            m_strStation = strName;      // 20261031 ZJH 记下新工位
            m_nTarget = 0;               // 20261031 ZJH 对象回第一个
            loadStationConfig();         // 20261031 ZJH 读它的阈值与参数
        }
        emit changed();                  // 20261031 ZJH 通知页面重刷
        return true;   // 20261012 ZJH 返回选中
    }
    return false;   // 20261012 ZJH 返回假：没有这个工位
}

// 20261031 ZJH 选对象：越界交回假，否则记下并通知页面
bool PrecisionPageController::selectTarget(int nIndex) {
    const PrecisionStationEntry* pEntry = currentEntry();  // 20261031 ZJH 当前工位
    if (!pEntry || nIndex < 0 || nIndex >= pEntry->vecTargets.size()) return false;   // 20261012 ZJH 越界
    m_nTarget = nIndex;  // 20261031 ZJH 记下新对象
    emit changed();      // 20261031 ZJH 通知页面重刷
    return true;   // 20261012 ZJH 返回选中
}

// 20261031 ZJH 当前对象，没有或越界为空
const PrecisionTarget* PrecisionPageController::currentTarget() const {
    const PrecisionStationEntry* pEntry = currentEntry();  // 20261031 ZJH 当前工位
    if (!pEntry || m_nTarget < 0 || m_nTarget >= pEntry->vecTargets.size()) return nullptr;  // 20261031 ZJH 没工位或下标越界：没有
    return &pEntry->vecTargets[m_nTarget];   // 20261012 ZJH 返回当前对象
}

// 20261031 ZJH 当前对象的第 6 步走不走位，不知道工位情况就按不走
bool PrecisionPageController::handEyeWalks() const {
    const PrecisionTarget* pT = currentTarget();   // 20261013 ZJH 当前对象
    return pT && m_hooks.fnContext && vision::precision::precisionHandEyeWalks(m_hooks.fnContext(*pT));  // 20261031 ZJH 有对象、能问工位情况，且按情况判出走位
}

// 20261031 ZJH 当前对象做不做得了这一步，做不了在 pWhy 写原因
bool PrecisionPageController::applicable(PrecisionStep eStep, QString* pWhy) const {
    const PrecisionTarget* pT = currentTarget();  // 20261031 ZJH 当前对象
    if (!pT) {          // 20261031 ZJH 没有对象
        // 20261031 ZJH 原因：没有工位
        if (pWhy) *pWhy = QCoreApplication::translate("PrecisionPageController", "没有工位");
        return false;   // 20261012 ZJH 返回不适用：没对象
    }
    if (!m_hooks.fnContext) return true;   // 20261012 ZJH 不知道工位情况：不拦
    return vision::precision::precisionApplicable(eStep, m_hooks.fnContext(*pT), pWhy);   // 20261012 ZJH 返回按工位情况判
}

// 20261031 ZJH 结果表的键：对象身份加步号
QString PrecisionPageController::keyOf(const PrecisionTarget& t, PrecisionStep eStep) const {
    return targetId(t) + kKeySep + QString::number(static_cast<int>(eStep));   // 20261012 ZJH 返回「工位 · 位置工位 · 步号」
}

// 20261031 ZJH 指定对象这一步的最新结果
const PrecisionResult* PrecisionPageController::resultFor(const PrecisionTarget& t, PrecisionStep eStep) const {
    const auto it = m_mapResults.constFind(keyOf(t, eStep));        // 20261031 ZJH 按键查
    return it == m_mapResults.constEnd() ? nullptr : &it.value();   // 20261012 ZJH 返回最新结果（没测过 = 空）
}

// 20261031 ZJH 当前对象这一步的最新结果
const PrecisionResult* PrecisionPageController::resultOf(PrecisionStep eStep) const {
    const PrecisionTarget* pT = currentTarget();   // 20261031 ZJH 当前对象
    return pT ? resultFor(*pT, eStep) : nullptr;   // 20261012 ZJH 返回当前对象这一步的结果
}

// 20261031 ZJH 记下一条结果，同一个键覆盖旧的
void PrecisionPageController::storeResult(const PrecisionTarget& t, const PrecisionResult& r) {
    m_mapResults.insert(keyOf(t, r.eStep), r);   // 20261012 ZJH 同一对象同一步只留最新一次
}

// ---------------------------------------------------------------- 阈值与参数
QString PrecisionPageController::configFile(const QString& strStation) const {
    const QString strDir = m_hooks.fnAssetsDir ? m_hooks.fnAssetsDir(strStation) : QString();        // 20261031 ZJH 工位的资产目录，空表示没保存过
    return strDir.isEmpty() ? QString() : QDir(strDir).filePath(QStringLiteral("precision.json"));   // 20261012 ZJH 返回 precision.json 路径
}

// 20261031 ZJH 读某个工位的阈值与参数（pParams 空就只读阈值），坏文件照缺省并交回原因
void PrecisionPageController::readStationConfig(const QString& strStation, PrecisionThresholds* pThr, PrecisionParams* pParams, QString* pWarn) const {
    *pThr = PrecisionThresholds();               // 20261012 ZJH 先缺省
    if (pParams) *pParams = PrecisionParams();   // 20261031 ZJH 参数也先缺省
    const QString strFile = configFile(strStation);                 // 20261031 ZJH 这个工位的配置文件
    if (strFile.isEmpty() || !QFileInfo::exists(strFile)) return;   // 20261012 ZJH 没存过：缺省
    QString strErr;                   // 20261031 ZJH 读阈值失败的原因
    if (!vision::precision::loadPrecisionThresholds(strFile, pThr, &strErr)) {  // 20261031 ZJH 读阈值
        if (pWarn) *pWarn = strErr;   // 20261012 ZJH 坏文件：照缺省、交回原因
        return;                       // 20261031 ZJH 不再往下读参数
    }
    if (!pParams) return;   // 20261012 ZJH 只要阈值
    QFile f(strFile);                    // 20261031 ZJH 同一个文件再读一遍取参数
    if (f.open(QIODevice::ReadOnly)) {   // 20261012 ZJH 参数在同一个文件的 "params" 下
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());  // 20261031 ZJH 整份解析
        // 20261031 ZJH 取「params」下的参数
        if (doc.isObject()) *pParams = precisionParamsFromJson(doc.object().value(QStringLiteral("params")).toObject());
    }
}

// 20261031 ZJH 读当前工位的阈值与参数，坏文件照缺省并提示
void PrecisionPageController::loadStationConfig() {
    QString strWarn;   // 20261012 ZJH 坏文件的原因
    readStationConfig(m_strStation, &m_thr, &m_params, &strWarn);  // 20261031 ZJH 读进当前工位的成员
    if (!strWarn.isEmpty()) emit message(strWarn, 1);   // 20261012 ZJH 坏文件：照缺省、说出来
}

// 20261031 ZJH 把当前工位的阈值与参数存进 precision.json：先建目录，整份写完再换上
bool PrecisionPageController::saveStationConfig(QString* pErr) {
    const QString strFile = configFile(m_strStation);  // 20261031 ZJH 配置文件路径
    if (strFile.isEmpty()) {  // 20261031 ZJH 没有资产目录
        // 20261031 ZJH 失败原因：方案没保存过
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "方案还没保存过，阈值与参数没地方存");
        return false;   // 20261012 ZJH 返回失败：没有资产目录
    }
    if (!QDir().mkpath(QFileInfo(strFile).absolutePath())) {  // 20261031 ZJH 建不出目录
        // 20261031 ZJH 失败原因：建不了目录
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "建不了目录：%1").arg(QFileInfo(strFile).absolutePath());
        return false;  // 20261031 ZJH 失败
    }
    QJsonObject o = m_thr.toJson();                                     // 20261012 ZJH 阈值在顶层（loadPrecisionThresholds 读顶层）
    o.insert(QStringLiteral("params"), precisionParamsToJson(m_params));  // 20261012 ZJH 参数在 "params" 下
    QSaveFile f(strFile);   // 20261012 ZJH 写完整再换上
    if (!f.open(QIODevice::WriteOnly)) {  // 20261031 ZJH 打不开
        // 20261031 ZJH 失败原因
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "写不了 %1：%2").arg(strFile, f.errorString());
        return false;                     // 20261031 ZJH 失败
    }
    f.write(QJsonDocument(o).toJson(QJsonDocument::Indented));  // 20261031 ZJH 整份写成带缩进的 JSON
    if (!f.commit()) {                    // 20261031 ZJH 换上失败
        // 20261031 ZJH 失败原因
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "%1 没存上：%2").arg(strFile, f.errorString());
        return false;                     // 20261031 ZJH 失败
    }
    return true;   // 20261012 ZJH 返回存好
}

// 20261031 ZJH 改阈值：全部要大于 0，没变不存，先生效再存盘，存成了记审计，最后通知页面
bool PrecisionPageController::setThresholds(const PrecisionThresholds& t, QString* pErr) {
    const QJsonObject oNew = t.toJson();  // 20261031 ZJH 新阈值的 JSON
    // 20261012 ZJH 评审 B-M6：阈值都得是正数——0 会让这一次会话全部判超差，存盘再读回又变成缺省（会话与盘上不一致）
    for (auto it = oNew.begin(); it != oNew.end(); ++it) {
        const double d = it.value().toDouble();  // 20261031 ZJH 这一项的值
        if (!std::isfinite(d) || d <= 0.0) {     // 20261031 ZJH 不是有限的正数
            // 20261031 ZJH 拒绝原因：点名哪一项
            if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "阈值要大于 0（%1）").arg(it.key());
            return false;   // 20261012 ZJH 返回拒绝：不生效、不存
        }
    }
    const QJsonObject oOld = m_thr.toJson();  // 20261031 ZJH 旧阈值的 JSON
    if (oNew == oOld) return true;   // 20261012 ZJH 评审 B-I5：没变：不存、不记审计（在框里点一下再点别处不算改）
    m_thr = t;   // 20261012 ZJH 先生效（这一次会话的判定按新阈值）
    const bool bOk = saveStationConfig(pErr);  // 20261031 ZJH 存盘
    if (bOk && m_hooks.fnAudit) {   // 20261012 ZJH 评审 B-I5：改前 / 改后两栏写变了的键与新旧值
        QString strBefore, strAfter;           // 20261031 ZJH 改前与改后两栏
        jsonDiff(oOld, oNew, &strBefore, &strAfter);  // 20261031 ZJH 只列变了的键
        m_hooks.fnAudit(QStringLiteral("精度体检/改阈值"), QStringLiteral("%1 · %2").arg(m_strStation, strBefore),   // i18n: skip（审计键与拼接）
                        QStringLiteral("%1 · %2").arg(m_strStation, strAfter));                                         // i18n: skip（拼接）
    }
    emit changed();  // 20261031 ZJH 通知页面重刷
    return bOk;   // 20261012 ZJH 返回存没存上
}

// 20261031 ZJH 改参数：没变不存，先生效再存盘，存成了记审计，最后通知页面
bool PrecisionPageController::setParams(const PrecisionParams& p, QString* pErr) {
    const QJsonObject oOld = precisionParamsToJson(m_params);  // 20261031 ZJH 旧参数的 JSON
    const QJsonObject oNew = precisionParamsToJson(p);         // 20261031 ZJH 新参数的 JSON
    if (oNew == oOld) return true;   // 20261012 ZJH 评审 B-I5：没变：不存、不记
    m_params = p;                    // 20261031 ZJH 先生效
    const bool bOk = saveStationConfig(pErr);                  // 20261031 ZJH 存盘
    // 20261012 ZJH 评审 B-I5：参数也记审计——转角 / 步长 / 走开距离决定平台走多远
    if (bOk && m_hooks.fnAudit) {
        QString strBefore, strAfter;  // 20261031 ZJH 改前与改后两栏
        jsonDiff(oOld, oNew, &strBefore, &strAfter);  // 20261031 ZJH 只列变了的键
        m_hooks.fnAudit(QStringLiteral("精度体检/改参数"), QStringLiteral("%1 · %2").arg(m_strStation, strBefore),   // i18n: skip（审计键与拼接）
                        QStringLiteral("%1 · %2").arg(m_strStation, strAfter));                                         // i18n: skip（拼接）
    }
    emit changed();  // 20261031 ZJH 通知页面重刷
    return bOk;   // 20261012 ZJH 返回存没存上
}

// ---------------------------------------------------------------- 跑
bool PrecisionPageController::busy() const {
    return m_bBusy;   // 20261012 ZJH 在跑（含设金样）
}

// 20261031 ZJH 开跑一批任务：在跑就拒，读方案的钩子先在界面线程算成表再交作业线程，跑完回调 fnAfter
bool PrecisionPageController::startTasks(const QVector<PrecisionTask>& vecTasks, const PrecisionThresholds& thr, RunOrigin eOrigin,
                                         std::function<void(bool bAborted)> fnAfter, QString* pErr) {
    if (m_bBusy) {      // 20261031 ZJH 已在跑
        // 20261031 ZJH 拒绝原因：在跑
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "体检在跑，先等它完或中止");
        return false;   // 20261012 ZJH 返回拒绝：在跑
    }
    // 20261012 ZJH 读方案的三个钩子（工位情况、残差键、金样目录）只在界面线程调：开跑前逐个算好，作业线程只拿算好的表。
    // 方案归界面线程所有，作业线程直接读会和编辑撞
    PrecisionHooks h = m_hooks.job;
    // 20261012 ZJH 评审 B-M13：作业钩子里读方案的三个一律换成查表（页面钩子没给 = 空：不判适用性 / 那一步报缺钩子），作业线程不碰方案
    h.fnContext = nullptr;
    h.fnResidualKeys = nullptr;                       // 20261031 ZJH 残差键也换成查表
    h.fnGoldenDir = nullptr;  // 20261031 ZJH 金样目录也换成查表
    QHash<QString, PrecisionContext> mapCtx;          // 20261012 ZJH 对象 → 工位情况
    QHash<QString, QStringList> mapKeys;              // 20261012 ZJH 拍图工位 → 残差键
    QHash<QString, QString> mapGolden;                // 20261012 ZJH 拍图工位 → 金样目录
    for (const PrecisionTask& task : vecTasks) {      // 20261031 ZJH 逐条任务
        const QString strId = targetId(task.target);  // 20261031 ZJH 对象身份键
        // 20261031 ZJH 工位情况：每个对象算一次
        if (m_hooks.fnContext && !mapCtx.contains(strId)) mapCtx.insert(strId, m_hooks.fnContext(task.target));
        const QString strImg = task.target.imageStation();  // 20261031 ZJH 拍图的工位
        // 20261031 ZJH 残差键：每个拍图工位算一次
        if (m_hooks.fnResidualKeys && !mapKeys.contains(strImg)) mapKeys.insert(strImg, m_hooks.fnResidualKeys(strImg));
        // 20261031 ZJH 金样目录：每个拍图工位算一次
        if (m_hooks.fnGoldenDir && !mapGolden.contains(strImg)) mapGolden.insert(strImg, m_hooks.fnGoldenDir(strImg));
    }
    // 20261031 ZJH 作业线程上查工位情况的表
    if (m_hooks.fnContext) h.fnContext = [mapCtx](const PrecisionTarget& t) { return mapCtx.value(targetId(t)); };
    // 20261031 ZJH 作业线程上查残差键的表
    if (m_hooks.fnResidualKeys) h.fnResidualKeys = [mapKeys](const QString& s) { return mapKeys.value(s); };
    // 20261031 ZJH 作业线程上查金样目录的表
    if (m_hooks.fnGoldenDir) h.fnGoldenDir = [mapGolden](const QString& s) { return mapGolden.value(s); };
    if (m_hooks.fnBeforeRun) m_hooks.fnBeforeRun();   // 20261012 ZJH 组合根拍快照（运行器、中枢只许在界面线程查）
    m_vecRunTargets.clear();  // 20261031 ZJH 清掉上一次的对象表
    for (const PrecisionTask& task : vecTasks) m_vecRunTargets << task.target;   // 20261012 ZJH 与任务同序
    const QString strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();   // 20261012 ZJH 评审 B-M3：谁测的（报告每行写）
    m_eOrigin = eOrigin;   // 20261012 ZJH 评审 B-I3：谁发起的
    m_bBusy = true;        // 20261031 ZJH 标记在跑
    emit busyChanged(true);  // 20261031 ZJH 通知页面：开跑
    // 20261031 ZJH 交作业：一条测完、开始一条、全部完三个回调，都回到界面线程
    const bool bStarted = m_pJob->start(
        h, thr, vecTasks,
        [this, strOperator](int i, const PrecisionResult& r) {   // 20261012 ZJH 一条测完：记下（带测量人）、页面重刷
            PrecisionResult rNamed = r;  // 20261031 ZJH 拷一份结果，好在上面填测量人
            rNamed.strOperator = strOperator;                    // 20261031 ZJH 带上测量人
            if (i >= 0 && i < m_vecRunTargets.size()) storeResult(m_vecRunTargets[i], rNamed);  // 20261031 ZJH 下标对得上才记
            emit changed();         // 20261031 ZJH 页面重刷
        },
        [this, vecTasks](int i) {   // 20261012 ZJH 开始测第 i 条：提示一句
            if (i < 0 || i >= vecTasks.size()) return;  // 20261031 ZJH 下标越界：不提示
            // 20261031 ZJH 提示正在测哪个对象的第几步（信息级）
            emit message(QCoreApplication::translate("PrecisionPageController", "正在测：%1 · 第 %2 步「%3」")
                             .arg(vecTasks[i].target.strLabel)
                             .arg(static_cast<int>(vecTasks[i].eStep))
                             .arg(vision::precision::precisionStepInfo(vecTasks[i].eStep).strName),
                         0);
        },
        [this, fnAfter](bool bAborted) {   // 20261012 ZJH 全部完
            m_bBusy = false;               // 20261031 ZJH 放闲
            emit busyChanged(false);       // 20261031 ZJH 通知页面：跑完
            if (fnAfter) fnAfter(bAborted);  // 20261031 ZJH 发起方的善后（巡检在这里拼结论）
            // 20261031 ZJH 说一句中止了还是测完了（中止是警告级）
            emit message(bAborted ? QCoreApplication::translate("PrecisionPageController", "体检已中止")
                                  : QCoreApplication::translate("PrecisionPageController", "体检测完"),
                         bAborted ? 1 : 0);
            emit changed();  // 20261031 ZJH 页面重刷
        },
        pErr);
    if (!bStarted) {   // 20261012 ZJH 没开成：放闲
        m_bBusy = false;  // 20261031 ZJH 清掉在跑
        emit busyChanged(false);  // 20261031 ZJH 通知页面：没在跑
    }
    return bStarted;   // 20261012 ZJH 返回开没开跑
}

// 20261031 ZJH 当前对象测这一步：没对象就拒，否则按当前参数与阈值排一条任务开跑
bool PrecisionPageController::runStep(PrecisionStep eStep, QString* pErr) {
    const PrecisionTarget* pT = currentTarget();  // 20261031 ZJH 当前对象
    if (!pT) {          // 20261031 ZJH 没选对象
        // 20261031 ZJH 拒绝原因：先选工位
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;   // 20261012 ZJH 返回拒绝：没对象
    }
    PrecisionTask task;  // 20261031 ZJH 一条任务
    task.eStep = eStep;  // 20261031 ZJH 测哪一步
    task.target = *pT;   // 20261031 ZJH 测哪个对象
    task.params = m_params;  // 20261031 ZJH 按当前工位的参数
    return startTasks({task}, m_thr, RunOrigin::Page, nullptr, pErr);   // 20261012 ZJH 返回开没开跑
}

// 20261031 ZJH 一键测纯视觉项：当前工位全部对象乘纯视觉几步里适用的，一起排队开跑
bool PrecisionPageController::runPureVision(QString* pErr) {
    const PrecisionStationEntry* pEntry = currentEntry();  // 20261031 ZJH 当前工位
    if (!pEntry) {  // 20261031 ZJH 没有当前工位
        // 20261031 ZJH 拒绝原因：先选工位
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;                  // 20261031 ZJH 拒绝：没工位
    }
    QVector<PrecisionTask> vecTasks;   // 20261012 ZJH 全部对象 × 纯视觉的几步（适用的）
    for (const PrecisionTarget& t : pEntry->vecTargets) {  // 20261031 ZJH 逐个对象
        // 20261031 ZJH 这个对象的工位情况（判适用性用），没接钩子就是空
        const PrecisionContext ctx = m_hooks.fnContext ? m_hooks.fnContext(t) : PrecisionContext();
        for (PrecisionStep e : pureVisionSteps()) {        // 20261031 ZJH 纯视觉的几步
            if (m_hooks.fnContext && !vision::precision::precisionApplicable(e, ctx, nullptr)) continue;   // 20261012 ZJH 不适用的不排
            PrecisionTask task;  // 20261031 ZJH 一条任务
            task.eStep = e;      // 20261031 ZJH 测哪一步
            task.target = t;     // 20261031 ZJH 测哪个对象
            task.params = m_params;  // 20261031 ZJH 按当前工位的参数
            vecTasks << task;        // 20261031 ZJH 排进去
        }
    }
    if (vecTasks.isEmpty()) {        // 20261031 ZJH 一项都排不上
        // 20261031 ZJH 拒绝原因：没有能测的纯视觉项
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

// 20261031 ZJH A 面金标巡检：指定工位全部对象跑第 1 步，按它自己的阈值判，做完一句话结论交回并记审计
bool PrecisionPageController::runGoldenPatrol(const QString& strStation, PatrolDoneFn fnDone, QString* pErr) {
    QVector<PrecisionTarget> vecTargets;   // 20261012 ZJH 这个工位的全部对象
    // 20261019 ZJH Q14b 评审 A-M1：先现取（接了钩子就问钩子）——页面的表在换型后是旧的，同名工位会拿到旧方案的对象；
    // 没接钩子才用页面的表（20261012 ZJH 评审 B-I1：页面的表可能是旧的或从没打开过，不动页面的表与选择）
    if (m_hooks.fnStations) {   // 20261019 ZJH 接了钩子：方案此刻的工位
        for (const PrecisionStationEntry& e : m_hooks.fnStations()) {  // 20261031 ZJH 逐个钩子给的工位
            if (e.strName == strStation) vecTargets = e.vecTargets;   // 20261019 ZJH 找到：它的对象
        }
    } else {   // 20261019 ZJH 没接钩子（用例）：页面的表
        for (const PrecisionStationEntry& e : m_vecStations) {   // 20261019 ZJH 逐个工位
            if (e.strName == strStation) vecTargets = e.vecTargets;   // 20261019 ZJH 找到：它的对象
        }
    }
    if (vecTargets.isEmpty()) {  // 20261031 ZJH 没找到工位或它没对象
        // 20261031 ZJH 拒绝原因：没有这个工位
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "没有工位「%1」").arg(strStation);
        return false;   // 20261012 ZJH 返回拒绝：没这个工位
    }
    QVector<PrecisionTask> vecTasks;   // 20261012 ZJH 全部对象的第 1 步
    for (const PrecisionTarget& t : vecTargets) {  // 20261031 ZJH 逐个对象
        PrecisionTask task;                        // 20261031 ZJH 一条任务
        task.eStep = PrecisionStep::Ods;           // 20261031 ZJH 第 1 步光学一致性
        task.target = t;       // 20261031 ZJH 测哪个对象
        vecTasks << task;      // 20261031 ZJH 排进去
    }
    PrecisionThresholds thr;   // 20261012 ZJH 评审 B-I1：被巡检工位自己的阈值（现场给它改的才生效）
    QString strWarn;           // 20261031 ZJH 坏文件的原因
    readStationConfig(strStation, &thr, nullptr, &strWarn);  // 20261031 ZJH 读这个工位的阈值，不要参数
    if (!strWarn.isEmpty()) emit message(strWarn, 1);   // 20261012 ZJH 坏文件：照缺省跑、说出来
    // 20261031 ZJH 开跑巡检，跑完按结果拼结论
    return startTasks(vecTasks, thr, RunOrigin::Patrol, [this, strStation, vecTargets, fnDone](bool bAborted) {
        // 20261012 ZJH 结论一句话：全过说「都与金样一致」；否则逐个点名（超差带变化量、没测成带原因）
        QStringList lstIssues;
        int nPass = 0;  // 20261031 ZJH 第 1 步判通过的对象数
        for (const PrecisionTarget& t : vecTargets) {  // 20261031 ZJH 逐个对象看结果
            const PrecisionResult* pR = resultFor(t, PrecisionStep::Ods);  // 20261031 ZJH 这个对象第 1 步的结果
            if (!pR) continue;  // 20261031 ZJH 没结果（中止前没测到）：不计
            if (pR->eStatus == PrecisionStatus::Pass) { ++nPass; continue; }  // 20261031 ZJH 通过：计数
            if (pR->eStatus == PrecisionStatus::Fail) {                       // 20261031 ZJH 超差
                // 20261031 ZJH 点名超差，带变化量
                lstIssues << QCoreApplication::translate("PrecisionPageController", "%1 超差（%2）").arg(t.strLabel, pR->strDetail);
            } else if (pR->eStatus == PrecisionStatus::NotApplicable) {       // 20261031 ZJH 不适用
                // 20261031 ZJH 点名不适用，带原因
                lstIssues << QCoreApplication::translate("PrecisionPageController", "%1 不适用（%2）").arg(t.strLabel, pR->strDetail);
            } else {  // 20261031 ZJH 没测成
                // 20261031 ZJH 点名没测成，带原因
                lstIssues << QCoreApplication::translate("PrecisionPageController", "%1 没测成（%2）").arg(t.strLabel, pR->strDetail);
            }
        }
        const bool bAllPass = !bAborted && lstIssues.isEmpty() && nPass == vecTargets.size();  // 20261031 ZJH 没中止、没问题、全部对象都通过才算全过
        QString strSummary;   // 20261012 ZJH 评审 B-M9 / B-M3：结论带工位名（看板换了工位、审计里都认得出是哪个）
        // 20261031 ZJH 中止：说已中止
        if (bAborted) strSummary = QCoreApplication::translate("PrecisionPageController", "「%1」金标巡检已中止").arg(strStation);
        // 20261031 ZJH 全过：说几个位置都与金样一致
        else if (bAllPass) strSummary = QCoreApplication::translate("PrecisionPageController", "「%1」金标巡检通过：%2 个位置都与金样一致").arg(strStation).arg(nPass);
        // 20261031 ZJH 否则逐个列出问题
        else strSummary = QCoreApplication::translate("PrecisionPageController", "「%1」金标巡检：%2")
                              .arg(strStation, lstIssues.join(QCoreApplication::translate("PrecisionPageController", "；")));
        if (m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/金标巡检"), QString(), strSummary);   // i18n: skip（审计键）
        if (fnDone) fnDone(strSummary, bAllPass);  // 20261031 ZJH 把结论交回发起方
    }, pErr);  // 20261031 ZJH 交回开没开跑，拒绝原因写进 pErr
}

// 20261031 ZJH 中止当前在跑的
void PrecisionPageController::abort() {
    m_pJob->abort();   // 20261012 ZJH 当前这一拍做完就停；走位步照样回起点、还中枢
}

// 20261031 ZJH 在跑且是页面发起的
bool PrecisionPageController::runningFromPage() const {
    return m_bBusy && m_eOrigin == RunOrigin::Page;   // 20261012 ZJH 返回：页面发起的在跑
}

// 20261031 ZJH 在跑且是 A 面巡检
bool PrecisionPageController::patrolRunning() const {
    return m_bBusy && m_eOrigin == RunOrigin::Patrol;   // 20261012 ZJH 返回：A 面巡检在跑
}

// 20261031 ZJH 页面发起的在跑就中止，说一句原因
void PrecisionPageController::abortPageRuns(const QString& strWhy) {
    if (!runningFromPage()) return;   // 20261012 ZJH 没在跑 / 是巡检：不动
    m_pJob->abort();                  // 20261012 ZJH 当前这一拍做完就停；走位步照样回起点、还中枢
    if (!strWhy.isEmpty()) emit message(strWhy, 1);  // 20261031 ZJH 有原因就提示（警告级）
}

// 20261031 ZJH A 面巡检在跑就中止
void PrecisionPageController::abortPatrol() {
    if (patrolRunning()) m_pJob->abort();   // 20261012 ZJH 巡检在跑才停（不误停页面发起的）
}

// 20261031 ZJH 中止并等作业线程收尾
void PrecisionPageController::abortAndWait() {
    m_pJob->abort();      // 20261012 ZJH 请求中止
    m_pJob->waitIdle();   // 20261012 ZJH 等作业线程收尾（走位步回起点、还中枢之后才返回）；回调照常排到界面线程
}

// 20261031 ZJH 当前对象有没有金样：按拍图工位的金样目录查
bool PrecisionPageController::hasGolden() const {
    const PrecisionTarget* pT = currentTarget();                        // 20261031 ZJH 当前对象
    if (!pT || !m_hooks.fnGoldenDir) return false;                      // 20261031 ZJH 没对象或没接金样目录：没有
    const QString strDir = m_hooks.fnGoldenDir(pT->imageStation());     // 20261031 ZJH 拍图工位的金样目录
    return !strDir.isEmpty() && vision::precision::hasGolden(strDir);   // 20261012 ZJH 返回有没有金样
}

// 20261031 ZJH 当前对象取一帧设为金样：在作业线程上取帧、量指标、存盘，完了回界面线程提示
bool PrecisionPageController::setGolden(const vision::precision::GoldenRoi& roi, QString* pErr) {
    const PrecisionTarget* pT = currentTarget();  // 20261031 ZJH 当前对象
    if (!pT) {  // 20261031 ZJH 没选对象
        // 20261031 ZJH 拒绝原因：先选工位
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "先选工位");
        return false;  // 20261031 ZJH 拒绝
    }
    if (m_bBusy) {     // 20261031 ZJH 在跑
        // 20261031 ZJH 拒绝原因：在跑
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "体检在跑，先等它完或中止");
        return false;  // 20261031 ZJH 拒绝
    }
    if (!m_hooks.job.fnGrab || !m_hooks.fnGoldenDir) {  // 20261031 ZJH 缺取帧或金样目录的钩子
        // 20261031 ZJH 拒绝原因：组合根没接上
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "缺取帧或金样目录的钩子（组合根没接上）");
        return false;  // 20261031 ZJH 拒绝
    }
    const QString strSt = pT->imageStation();                               // 20261012 ZJH 拍图的工位
    const QString strDir = m_hooks.fnGoldenDir(strSt);                      // 20261012 ZJH 界面线程上取好
    if (strDir.isEmpty()) {  // 20261031 ZJH 拿不到金样目录
        // 20261031 ZJH 拒绝原因：方案没保存过
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "方案还没保存过，金样没地方存");
        return false;        // 20261031 ZJH 拒绝
    }
    // 20261031 ZJH 谁设的金样（记进金样记录）
    const QString strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();
    // 20261012 ZJH 评审 B-I2 / A-I4：装配位置上取帧也借中枢（同第 1/2/3 步，裁定 Q6-R10）——只取帧请求先上膛会占住位置工位的等帧位，
    // 这期间 PLC 来的动作在端口上膛被拒、这一件按采集失败回 PLC
    const PrecisionTarget t = *pT;
    const auto fnBorrow = m_hooks.job.fnBorrow;      // 20261012 ZJH 作业线程上调
    const auto fnGiveBack = m_hooks.job.fnGiveBack;  // 20261012 ZJH 作业线程上调
    if (t.isAssembly() && (!fnBorrow || !fnGiveBack)) {  // 20261031 ZJH 装配工位却缺借还钩子
        // 20261031 ZJH 拒绝原因：组合根没接上
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "缺借 / 还装配工位的钩子（组合根没接上）");
        return false;  // 20261031 ZJH 拒绝
    }
    if (m_hooks.fnBeforeRun) m_hooks.fnBeforeRun();   // 20261012 ZJH 组合根拍快照
    const auto fnGrab = m_hooks.job.fnGrab;   // 20261012 ZJH 作业线程上调
    m_eOrigin = RunOrigin::Page;              // 20261012 ZJH 评审 B-I3：页面发起的
    m_bBusy = true;  // 20261031 ZJH 标记在跑
    emit busyChanged(true);                   // 20261031 ZJH 通知页面：开跑
    // 20261031 ZJH 交作业线程做，做完的回调回到界面线程
    const bool bStarted = m_pJob->startWork(
        [fnGrab, fnBorrow, fnGiveBack, t, strSt, strDir, roi, strOperator](const std::atomic_bool&, bool* pbOk) -> QString {
            *pbOk = false;          // 20261031 ZJH 先当没成
            if (t.isAssembly()) {   // 20261012 ZJH 借不到 = 有动作在跑 / 别人借着：一帧都不取
                QString strWhy;     // 20261031 ZJH 借不到的原因
                if (!fnBorrow(t.strStation, &strWhy)) {  // 20261031 ZJH 借装配工位
                    // 20261031 ZJH 借不到：交回原因
                    return QCoreApplication::translate("PrecisionPageController", "借不到装配工位「%1」：%2").arg(t.strStation, strWhy);
                }
            }
            const auto giveBack = qScopeGuard([&] {   // 20261012 ZJH 取没取成、抛没抛异常都还
                if (t.isAssembly()) fnGiveBack(t.strStation);  // 20261031 ZJH 装配工位才要还
            });
            HalconCpp::HImage hoImage;                // 20261031 ZJH 取到的帧
            QString strErr;  // 20261031 ZJH 取帧或量指标失败的原因
            if (!fnGrab(strSt, &hoImage, &strErr)) {  // 20261031 ZJH 取一帧
                // 20261031 ZJH 取帧失败：交回原因
                return QCoreApplication::translate("PrecisionPageController", "取帧失败：%1").arg(strErr);
            }
            vision::precision::GoldenRecord rec;      // 20261031 ZJH 金样记录
            rec.roi = roi;  // 20261031 ZJH 金样的 ROI
            rec.tsWhen = QDateTime::currentDateTime();  // 20261031 ZJH 设的时刻
            rec.strOperator = strOperator;              // 20261031 ZJH 谁设的
            // 20261031 ZJH 量指标，失败交回原因
            if (!vision::precision::measureGolden(hoImage, roi, &rec.metrics, &strErr)) return strErr;
            // 20261031 ZJH 存金样，失败交回原因
            if (!vision::precision::saveGolden(strDir, rec, hoImage, &strErr)) return strErr;
            *pbOk = true;  // 20261031 ZJH 成了
            // 20261031 ZJH 交回提示：带梯度峰值与灰度均值
            return QCoreApplication::translate("PrecisionPageController", "「%1」的金样已更新：梯度峰值 %2，灰度均值 %3")
                .arg(strSt).arg(rec.metrics.dGradPeak, 0, 'f', 2).arg(rec.metrics.dMeanGray, 0, 'f', 2);
        },
        [this, strSt](bool bOk, const QString& strMsg) {
            m_bBusy = false;  // 20261031 ZJH 放闲
            emit busyChanged(false);  // 20261031 ZJH 通知页面：跑完
            if (bOk && m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/设为金样"), QString(), strSt);   // i18n: skip（审计键）
            emit message(strMsg, bOk ? 0 : 2);  // 20261031 ZJH 成了是信息级，没成是错误级
            emit changed();                     // 20261031 ZJH 页面重刷
        },
        pErr);
    if (!bStarted) {  // 20261031 ZJH 没开成：放闲
        m_bBusy = false;  // 20261031 ZJH 清掉在跑
        emit busyChanged(false);  // 20261031 ZJH 通知页面：没在跑
    }
    return bStarted;   // 20261012 ZJH 返回开没开做
}

// 20261031 ZJH 第 9 步手工录入：按当前阈值判一条结果，记下并写审计
void PrecisionPageController::enterManual(double dJumpUm, const QString& strNote) {
    const PrecisionTarget* pT = currentTarget();  // 20261031 ZJH 当前对象
    if (!pT) return;   // 20261012 ZJH 没对象：不录
    PrecisionResult r = precisionManualResult(*pT, dJumpUm, strNote, m_thr);  // 20261031 ZJH 按跳变与阈值判出结果
    r.strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();   // 20261012 ZJH 评审 B-M3：谁录的
    storeResult(*pT, r);  // 20261031 ZJH 记下这一条
    if (m_hooks.fnAudit) {  // 20261031 ZJH 接了审计才记
        m_hooks.fnAudit(QStringLiteral("精度体检/手工录入"), QString(),   // i18n: skip（审计键）
                        QStringLiteral("%1 · %2 µm · %3").arg(pT->strLabel).arg(dJumpUm, 0, 'f', 2).arg(strNote));   // i18n: skip（审计明细）
    }
    emit changed();  // 20261031 ZJH 页面重刷
}

// ---------------------------------------------------------------- 报告
PrecisionSession PrecisionPageController::session() const {
    PrecisionSession s;  // 20261031 ZJH 报告数据
    s.strStation = m_strStation;  // 20261031 ZJH 当前工位
    // 20261031 ZJH 谁导的（报告头写）
    s.strOperator = m_hooks.fnOperator ? m_hooks.fnOperator() : QString();
    s.thresholds = m_thr;    // 20261031 ZJH 当前工位的阈值
    const PrecisionStationEntry* pEntry = currentEntry();  // 20261031 ZJH 当前工位条目
    if (!pEntry) return s;   // 20261012 ZJH 没工位：空报告
    // 20261012 ZJH 按对象、步号排；开始时刻取最早那条
    for (const PrecisionTarget& t : pEntry->vecTargets) {
        for (PrecisionStep e : vision::precision::allPrecisionSteps()) {  // 20261031 ZJH 按步号
            const PrecisionResult* pR = resultFor(t, e);                  // 20261031 ZJH 这一步的最新结果
            if (!pR) continue;  // 20261031 ZJH 没测过：跳过
            s.vecResults << *pR;  // 20261031 ZJH 收进报告
            // 20261031 ZJH 开始时刻取最早那条
            if (!s.tsStart.isValid() || (pR->tsWhen.isValid() && pR->tsWhen < s.tsStart)) s.tsStart = pR->tsWhen;
            if (!s.tsEnd.isValid() || (pR->tsWhen.isValid() && pR->tsWhen > s.tsEnd)) s.tsEnd = pR->tsWhen;   // 20261012 ZJH 评审 B-M3：最晚那条
        }
    }
    if (!s.tsStart.isValid()) s.tsStart = QDateTime::currentDateTime();  // 20261031 ZJH 一条带时刻的都没有：开始时刻用此刻
    return s;   // 20261012 ZJH 返回这一次的报告数据
}

// 20261031 ZJH 报告缺省目录
QString PrecisionPageController::defaultReportDir() const {
    return m_hooks.fnReportsDir ? m_hooks.fnReportsDir() : QString();   // 20261012 ZJH 返回缺省目录
}

// 20261031 ZJH 导出当前工位的报告：Markdown 与 CSV 各一份，写好记审计并交回文件
bool PrecisionPageController::exportReport(const QString& strDir, QStringList* pFiles, QString* pErr) {
    const PrecisionSession s = session();  // 20261031 ZJH 当前工位的报告数据
    if (s.vecResults.isEmpty()) {          // 20261031 ZJH 一条结果都没有
        // 20261031 ZJH 拒绝原因：还没测过
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "这个工位还没测过任何一步");
        return false;   // 20261012 ZJH 返回失败：没结果
    }
    if (strDir.isEmpty() || !QDir().mkpath(strDir)) {  // 20261031 ZJH 目录为空或建不出来
        // 20261031 ZJH 失败原因：建不了目录
        if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "建不了报告目录：%1").arg(strDir);
        return false;  // 20261031 ZJH 失败
    }
    // 20261031 ZJH 文件名前缀：目录加「工位_时刻」
    const QString strBase = QDir(strDir).filePath(vision::precision::precisionReportBaseName(s.strStation, QDateTime::currentDateTime()));
    // 20261012 ZJH 两份：Markdown（给人看、可转 PDF）与 CSV（自带 BOM，Excel 直接开）
    const QVector<QPair<QString, QString>> vecFiles{{strBase + QStringLiteral(".md"), vision::precision::precisionReportMarkdown(s)},
                                                    {strBase + QStringLiteral(".csv"), vision::precision::precisionReportCsv(s)}};
    QStringList lstWritten;  // 20261031 ZJH 写好的文件
    for (const QPair<QString, QString>& file : vecFiles) {  // 20261031 ZJH 逐个文件
        QSaveFile f(file.first);  // 20261031 ZJH 写完整再换上
        if (!f.open(QIODevice::WriteOnly)) {                // 20261031 ZJH 打不开
            // 20261031 ZJH 失败原因
            if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "写不了 %1：%2").arg(file.first, f.errorString());
            return false;         // 20261031 ZJH 失败
        }
        f.write(file.second.toUtf8());  // 20261031 ZJH 按 UTF-8 写
        if (!f.commit()) {              // 20261031 ZJH 换上失败
            // 20261031 ZJH 失败原因
            if (pErr) *pErr = QCoreApplication::translate("PrecisionPageController", "%1 没存上：%2").arg(file.first, f.errorString());
            return false;               // 20261031 ZJH 失败
        }
        lstWritten << file.first;       // 20261031 ZJH 记下写好的
    }
    if (m_hooks.fnAudit) m_hooks.fnAudit(QStringLiteral("精度体检/导出报告"), QString(), lstWritten.join(QStringLiteral("；")));   // i18n: skip（审计键）
    if (pFiles) *pFiles = lstWritten;   // 20261031 ZJH 交回写好的文件
    return true;   // 20261012 ZJH 返回写好
}

}   // 20261012 ZJH namespace quartz::ui
