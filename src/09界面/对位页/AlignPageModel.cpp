// 20261005 ZJH BetterVision 对位复刻 P1-6a：对位窗口的逻辑层（说明见 AlignPageModel.h）
#include "AlignPageModel.h"

#include "AlignConfig.h"        // quartz::align::AlignConfig：align 段的解析、写出、告警
#include "AlignDataStore.h"     // quartz::align::AlignDataStore：品种表 / 标定的唯一读写方
#include "AlignFieldSpec.h"     // alignJsonGet / alignJsonSet / alignJsonValueText / alignJsonDiffPaths / alignIsLimitedOffsetPath
#include "Audit.h"              // foundation::Audit::record：缺省的审计写法
#include "Capability.h"         // Capability::EditAlign
#include "PermGuard.h"          // PermGuard::instance().can
#include "Solution.h"           // vision::Solution：align / stations / comm 段
#include "UndoSession.h"        // 20261025 ZJH P2-b5b：方案会话的撤销栈

#include <QCoreApplication>     // QCoreApplication::translate：品种表编辑回调（lambda 里没有 tr）里的报错
#include <QDir>                 // 导入目录存在性
#include <QHash>                // 工位 → 节点名集合（引用检查）
#include <QJsonArray>           // 工位数组、位置数组
#include <QSet>                 // 名字集合
#include <QTimer>               // 结构改动停手计时
#include <QScopeGuard>          // 20261025 ZJH P2-b5b：结构步在重装之后登记
#include <algorithm>            // std::sort：位置映射按位置号排
#include <cmath>                // std::abs：补偿上限比较

namespace quartz::ui {

namespace {

// 20261005 ZJH 审计里最多逐条记多少处结构改动（导入后第一次改、或加删工位时可能几十处；多出来的记一条汇总）
constexpr int kMaxAuditLines = 40;
// 20261005 ZJH 结构改动缺省的停手时间（ms，同设备窗口工位页）
constexpr int kDefaultStructureDelayMs = 1500;
// 20261005 ZJH 品种名的最大字节数（BV 改名框 ≤ 32 字节）
constexpr int kMaxProductNameBytes = 32;

// 20261005 ZJH 规范化 align 段：能解析就按 fromJson → toJson 补齐缺键（与写进方案的形状一致，比较 / 审计才不会把「缺键」当改动）
bool normalizeAlign(const QJsonObject& joIn, QJsonObject* pOut, QString* pErr) {
    quartz::align::AlignConfig cfg;                                 // 20261005 ZJH 解析结果
    if (!quartz::align::AlignConfig::fromJson(joIn, &cfg, pErr)) {  // 20261005 ZJH 解析失败（类型 / 范围 / 组合约束）
        return false;                                               // 20261005 ZJH 原因已写
    }
    *pOut = cfg.toJson();   // 20261005 ZJH 规范化的写出（空配置 = 空对象）
    return true;            // 20261005 ZJH 成功
}

// 20261005 ZJH 一个新位置映射的缺省对象（与 AlignPositionConfig 的结构缺省一致）
QJsonObject defaultPosition(int nPos) {
    QJsonObject oMark;                                                       // 20261005 ZJH 一类 Mark 的缺省：不做
    oMark.insert(QStringLiteral("node"), QString());                         // 20261005 ZJH 没有节点
    oMark.insert(QStringLiteral("candidates"), 0);                           // 20261005 ZJH 没有候补
    QJsonObject o;                                                           // 20261005 ZJH 位置对象
    o.insert(QStringLiteral("index"), nPos);                                 // 20261005 ZJH 位置号
    o.insert(QStringLiteral("station"), QString());                          // 20261005 ZJH 还没映射工位
    o.insert(QStringLiteral("camIndex"), 0);                                 // 20261005 ZJH 相机 0
    o.insert(QStringLiteral("enabled"), true);                               // 20261005 ZJH 使能
    o.insert(QStringLiteral("target"), oMark);                               // 20261005 ZJH 目标 Mark
    o.insert(QStringLiteral("object"), oMark);                               // 20261005 ZJH 对象 Mark
    o.insert(QStringLiteral("calib"), oMark);                                // 20261005 ZJH 标定 Mark
    return o;                                                                // 20261005 ZJH 返回
}

// 20261005 ZJH 品种号 → 三位补零（品种下标 0 → 001，与 BV Jobs\NNN 同口径）
QString productStem(int nProduct) {
    return QStringLiteral("%1").arg(nProduct + 1, 3, 10, QLatin1Char('0'));   // 20261005 ZJH 返回 NNN
}

}  // namespace

// 20261031 ZJH 构造：存好钩子，设缺省审计写法，建单发的结构停手计时器
AlignPageModel::AlignPageModel(AlignHooks hooks, QObject* pParent)
    : QObject(pParent), m_hooks(std::move(hooks)) {
    // 20261005 ZJH 缺省审计写法：记进 audit.log（用户名由审计上下文补）
    m_fnAudit = [](const QString& strWhat, const QString& strFrom, const QString& strTo) { quartz::foundation::Audit::record(strWhat, strFrom, strTo); };   // 20261005 ZJH 缺省写法
    m_pStructTimer = new QTimer(this);                      // 20261005 ZJH 结构改动停手计时器（随本对象销毁）
    m_pStructTimer->setSingleShot(true);                    // 20261005 ZJH 单发：停手够了只触发一次
    m_pStructTimer->setInterval(kDefaultStructureDelayMs);  // 20261005 ZJH 1.5 s
    connect(m_pStructTimer, &QTimer::timeout, this, [this] { applyStructure(true); });   // 20261005 ZJH 到点就写（并重装）
}

AlignPageModel::~AlignPageModel() = default;   // 20261005 ZJH 计时器是子对象，随父对象销毁

// 20261031 ZJH 换审计写法，测试注入假的收集
void AlignPageModel::setAuditFn(AuditFn fn) {
    m_fnAudit = std::move(fn);   // 20261005 ZJH 换审计写法
}

// 20261031 ZJH 改结构改动的停手时间
void AlignPageModel::setStructureDelayMs(int nMs) {
    m_pStructTimer->setInterval(std::max(0, nMs));   // 20261005 ZJH 负数按 0（立刻）
}

// 20261031 ZJH 当前的停手时间，单位毫秒
int AlignPageModel::structureDelayMs() const {
    return m_pStructTimer->interval();   // 20261005 ZJH 返回当前停手时间
}

// ============================================================================
// 20261005 ZJH 刷新与状态
// ============================================================================

void AlignPageModel::reload() {
    flushStructure();                                   // 20261005 ZJH 攒着的改动先写掉（重读会把草稿覆盖）
    const quartz::vision::Solution* pSol = m_hooks.fnSolution ? m_hooks.fnSolution() : nullptr;   // 20261005 ZJH 方案
    const QJsonObject joRaw = pSol ? pSol->align : QJsonObject();   // 20261005 ZJH 方案里的原样 align 段（没方案 = 空）
    QJsonObject joNorm;                                 // 20261005 ZJH 规范化结果
    QString strErr;                                     // 20261005 ZJH 解析失败原因
    m_bConfigValid = normalizeAlign(joRaw, &joNorm, &strErr);   // 20261005 ZJH 能不能解析
    m_strConfigError = m_bConfigValid ? QString() : strErr;     // 20261005 ZJH 记原因
    m_joApplied = m_bConfigValid ? joNorm : joRaw;              // 20261005 ZJH 解析不了就原样留着（只读显示）
    m_joDraft = m_joApplied;                                    // 20261005 ZJH 草稿 = 方案
    m_bPending = false;                                         // 20261005 ZJH 没有攒着的改动
    emit structureReloaded();                                   // 20261005 ZJH 界面按草稿重建
    if (!m_bConfigValid) {                                      // 20261005 ZJH 解析失败：结构页只读并标红说明
        emit structureStatus(tr("方案的 align 段解析失败，结构配置只读（先修方案文件或重新导入）：%1").arg(m_strConfigError), AlignTone::Ng);   // 20261005 ZJH 标红
    } else if (!pSol) {                                         // 20261005 ZJH 没有方案
        emit structureStatus(tr("没有方案：对位配置只读"), AlignTone::Warn);   // 20261005 ZJH 琥珀
    } else {                                                    // 20261005 ZJH 正常：把现有告警说出来（没有就清空状态行）
        const QStringList lstWarn = warningsOf(m_joApplied);   // 20261005 ZJH 现有告警
        // 20261031 ZJH 有告警时说出来并标琥珀，没告警清空状态行
        emit structureStatus(lstWarn.isEmpty() ? QString() : tr("告警：%1").arg(lstWarn.join(tr("；"))),
                             lstWarn.isEmpty() ? AlignTone::Normal : AlignTone::Warn);   // 20261005 ZJH 有告警琥珀，否则清空
    }
}

// 20261031 ZJH 收齐某个对位工位示教要用的事实：引擎在不在跑、位置数、当前品种、各位置有没有对象与虚拟对象节点
AlignTeachContext AlignPageModel::teachContext(int nWs) const {
    AlignTeachContext c;                                                         // 20261007 ZJH 输出
    c.bEngineRunning = engineRunning();                                          // 20261007 ZJH 引擎在不在跑
    // 20261007 ZJH P2-5b 评审 m4：工位按名在**已写进方案**的工位表里找（草稿里停手中的结构改动引擎还没装，示教按引擎的口径）
    QJsonObject oWs;                                                             // 20261007 ZJH 已写入的这个工位（没写入过 = 空对象）
    const QString strWsName = workstationName(nWs);                              // 20261007 ZJH 工位名（下拉按草稿列，名字不变）
    for (const QJsonValue& vWs : m_joApplied.value(QStringLiteral("workstations")).toArray()) {   // 20261007 ZJH 逐个已写入的工位
        if (vWs.toObject().value(QStringLiteral("name")).toString() == strWsName) {   // 20261007 ZJH 命中
            oWs = vWs.toObject();                                                // 20261007 ZJH 记下
            break;                                                               // 20261007 ZJH 不再找
        }
    }
    c.nPositionNum = oWs.value(QStringLiteral("posNum")).toInt(0);               // 20261007 ZJH 位置数（没写入过 0：整页没有示教位置）
    c.bSeparate = oWs.value(QStringLiteral("targetObjectSeparate")).toBool();    // 20261007 ZJH 分离
    c.nExtensionNum = oWs.value(QStringLiteral("calibExtensionNum")).toInt(0);   // 20261007 ZJH 扩展数
    c.nManualPickTimeoutMs = alignJsonGet(oWs, QStringLiteral("options.manualPickTimeoutMs")).toInt(60000);   // 20261007 ZJH 手动选点上限（缺省 60 s，QU-10）
    // 20261007 ZJH 当前品种与它开没开虚拟对象（运行数据；不能用 = 不知道）
    if (const auto pTable = products(nWs)) {
        const int nCur = pTable->nCurrentIndex;                                  // 20261007 ZJH 当前品种
        if (nCur >= 0 && nCur < pTable->vecProducts.size()) {                    // 20261031 ZJH 当前品种号在品种表范围内才算知道
            c.bProductKnown = true;                                              // 20261007 ZJH 知道
            c.nProduct = nCur;                                                   // 20261007 ZJH P2-5b 评审 m2：当前品种
            c.bProductVirtual = pTable->vecProducts.at(nCur).bVirtualObjectEnable;   // 20261007 ZJH 开没开
        }
    }
    // 20261007 ZJH 各位置映射的对象 / 虚拟对象节点：按**已写进方案**的映射（引擎按它装的）
    c.vecObjectNode = QVector<bool>(std::max(0, c.nPositionNum), false);
    c.vecVirtualNode = QVector<bool>(std::max(0, c.nPositionNum), false);        // 20261031 ZJH 各位置有没有虚拟对象节点，先全置假
    {
        const QJsonObject& o = oWs;                                              // 20261007 ZJH 上面找到的已写入工位
        // 20261031 ZJH 逐个已写入的位置映射看节点
        for (const QJsonValue& vPos : o.value(QStringLiteral("positions")).toArray()) {
            const QJsonObject oPos = vPos.toObject();                                        // 20261007 ZJH 一个位置
            const int k = oPos.value(QStringLiteral("index")).toInt(-1);                     // 20261007 ZJH 位置号
            if (k < 0 || k >= c.nPositionNum || oPos.value(QStringLiteral("station")).toString().isEmpty()) continue;   // 20261007 ZJH 越界 / 没映射工位
            c.vecObjectNode[k] = !alignJsonGet(oPos, QStringLiteral("object.node")).toString().isEmpty();          // 20261007 ZJH 对象节点
            c.vecVirtualNode[k] = !alignJsonGet(oPos, QStringLiteral("virtualObject.node")).toString().isEmpty();  // 20261007 ZJH 虚拟对象节点
        }
    }
    return c;   // 20261007 ZJH 交回
}

// 20261031 ZJH 投一次虚拟对象示教给引擎，交回请求号，投不进去说明原因
bool AlignPageModel::postTeach(int nWs, const AlignTeachRequest& req, QString* pErr, quint64* pnRequestId) {
    const auto fnFail = [pErr](const QString& strWhy) {   // 20261007 ZJH 统一的失败出口
        if (pErr) *pErr = strWhy;  // 20261031 ZJH 调用方要原因才写
        return false;              // 20261031 ZJH 失败
    };
    if (!canEdit()) return fnFail(tr("需要「对位设置」权限"));                         // 20261007 ZJH 权限（示教改品种数据）
    if (!m_hooks.fnVirtualTeach) return fnFail(tr("虚拟对象示教没接上（组合根还没接）"));   // 20261007 ZJH 没接钩子
    const QString strWs = workstationName(nWs);                                       // 20261007 ZJH 工位名
    if (strWs.isEmpty()) return fnFail(tr("没有这个对位工位"));                        // 20261007 ZJH 越界
    QString strErr;                                                                   // 20261007 ZJH 钩子给的原因
    quint64 nId = 0;                                                                  // 20261007 ZJH 评审 m3：引擎分配的请求号
    if (!m_hooks.fnVirtualTeach(strWs, req, &nId, &strErr)) return fnFail(strErr);    // 20261007 ZJH 投不进去（没在跑 / 排队满）
    if (pnRequestId) *pnRequestId = nId;                                              // 20261007 ZJH 交给页（按号等自己那一步）
    // 20261007 ZJH P2-5b 评审 m1：「保存」的审计不在这里记——投进去不等于存成；页等到引擎回成功再调 auditTeachSaved
    return true;   // 20261007 ZJH 投进去了（结果看示教状态：按请求号认）
}

// 20261031 ZJH 示教保存成功后记一条审计，带各偏移值
void AlignPageModel::auditTeachSaved(const QString& strWorkstation, const AlignTeachRequest& req) {
    QStringList lst;                                                              // 20261007 ZJH 偏移文字
    // 20261007 ZJH 逐个偏移写成「(x, y)」（mm，6 位小数）
    for (const QPointF& pt : req.vecOffsets) lst << QStringLiteral("(%1, %2)").arg(pt.x(), 0, 'f', 6).arg(pt.y(), 0, 'f', 6);
    audit(QStringLiteral("对位 %1 虚拟对象偏移（扩展 %2）").arg(strWorkstation).arg(req.nEx + 1), QString(), lst.join(QStringLiteral(" ")));   // i18n: skip
}

// 20261031 ZJH 按工位名问引擎的示教状态，没接钩子或没名字返回假
bool AlignPageModel::teachStateOf(const QString& strWorkstation, AlignTeachState* pOut) const {
    if (!m_hooks.fnVirtualTeachState || strWorkstation.isEmpty()) return false;   // 20261007 ZJH 没接 / 没有工位名
    return m_hooks.fnVirtualTeachState(strWorkstation, pOut);                      // 20261007 ZJH 引擎那一份
}

// 20261031 ZJH 按工位下标问引擎的示教状态
bool AlignPageModel::teachState(int nWs, AlignTeachState* pOut) const {
    if (!m_hooks.fnVirtualTeachState) return false;                // 20261007 ZJH 没接
    const QString strWs = workstationName(nWs);                    // 20261007 ZJH 工位名
    if (strWs.isEmpty()) return false;                             // 20261007 ZJH 越界
    return m_hooks.fnVirtualTeachState(strWs, pOut);               // 20261007 ZJH 引擎那一份
}

// 20261031 ZJH 草稿里开没开 μm 显示
bool AlignPageModel::umDisplay() const {
    return m_joDraft.value(QStringLiteral("system")).toObject().value(QStringLiteral("change2um")).toBool();   // 20261007 ZJH 草稿里的开关
}

// 20261031 ZJH 已写进方案的对位段，不是草稿
QJsonObject AlignPageModel::appliedAlign() const {
    return m_joApplied;   // 20261007 ZJH P2-5a 评审 m4：上次重读 / 写入方案时的那份
}

// 20261031 ZJH 有没有方案
bool AlignPageModel::hasSolution() const {
    return m_hooks.fnSolution && m_hooks.fnSolution() != nullptr;   // 20261005 ZJH 钩子接了且给了方案
}

// 20261031 ZJH 方案的对位段能不能解析
bool AlignPageModel::configValid() const {
    return m_bConfigValid;   // 20261005 ZJH 上次重读时的解析结果
}

// 20261031 ZJH 解析失败的原因
QString AlignPageModel::configError() const {
    return m_strConfigError;   // 20261005 ZJH 解析失败原因
}

// 20261031 ZJH 当前用户有没有「对位设置」权限
bool AlignPageModel::canEdit() const {
    return PermGuard::instance().can(Capability::EditAlign);   // 20261005 ZJH 有「对位设置」权限
}

// 20261031 ZJH 对位引擎在不在跑
bool AlignPageModel::engineRunning() const {
    return m_hooks.fnRunning && m_hooks.fnRunning();   // 20261005 ZJH 没接钩子按停着算
}

// ============================================================================
// 20261005 ZJH 结构
// ============================================================================

int AlignPageModel::workstationCount() const {
    return static_cast<int>(m_joDraft.value(QStringLiteral("workstations")).toArray().size());   // 20261005 ZJH 草稿里的工位数
}

// 20261031 ZJH 草稿里第 nWs 个工位的名字，越界为空串
QString AlignPageModel::workstationName(int nWs) const {
    return draftWorkstation(nWs).value(QStringLiteral("name")).toString();   // 20261005 ZJH 越界时空对象取出空串
}

// 20261031 ZJH 工位标题：工位名，有显示名时接在后面
QString AlignPageModel::workstationTitle(int nWs) const {
    const QJsonObject oWs = draftWorkstation(nWs);                                  // 20261005 ZJH 工位对象
    const QString strName = oWs.value(QStringLiteral("name")).toString();           // 20261005 ZJH 工位名
    const QString strShow = oWs.value(QStringLiteral("displayName")).toString();    // 20261005 ZJH 显示名
    return strShow.isEmpty() ? strName : QStringLiteral("%1 %2").arg(strName, strShow);   // 20261005 ZJH 返回 名 + 显示名
}

// 20261031 ZJH 草稿里的位置数，越界为 0
int AlignPageModel::workstationPosNum(int nWs) const {
    return draftWorkstation(nWs).value(QStringLiteral("posNum")).toInt(0);   // 20261005 ZJH 越界 0
}

// 20261031 ZJH 草稿里的相机数，越界为 1
int AlignPageModel::workstationCamNum(int nWs) const {
    return draftWorkstation(nWs).value(QStringLiteral("camNum")).toInt(1);   // 20261005 ZJH 越界 1
}

// 20261031 ZJH 草稿的 system 对象，老方案没有对位段时给结构缺省
QJsonObject AlignPageModel::draftSystem() const {
    const QJsonObject oSys = m_joDraft.value(QStringLiteral("system")).toObject();   // 20261005 ZJH 草稿的 system
    if (!oSys.isEmpty()) {   // 20261005 ZJH 有就用
        return oSys;         // 20261005 ZJH 返回草稿里的
    }
    // 20261005 ZJH 老方案没有 align 段：给结构缺省（界面显示得出缺省值，改一项时以它为底）。
    // 借一个工位让 toJson 写出非空段，再取它的 system（AlignConfig 的写出是唯一出处，不另抄一份缺省）
    quartz::align::AlignConfig cfg;                                        // 20261005 ZJH 结构缺省
    cfg.vecWorkstations.push_back(quartz::align::AlignWorkstationConfig());   // 20261005 ZJH 占位工位
    return cfg.toJson().value(QStringLiteral("system")).toObject();        // 20261005 ZJH 返回缺省 system
}

// 20261031 ZJH 草稿的第 nWs 个工位对象，越界为空对象
QJsonObject AlignPageModel::draftWorkstation(int nWs) const {
    const QJsonArray arr = m_joDraft.value(QStringLiteral("workstations")).toArray();   // 20261005 ZJH 工位数组
    if (nWs < 0 || nWs >= arr.size()) {   // 20261005 ZJH 越界
        return QJsonObject();             // 20261005 ZJH 空对象
    }
    return arr.at(nWs).toObject();        // 20261005 ZJH 返回工位对象
}

// 20261031 ZJH 草稿里某工位位置 nPos 的映射对象，没映射为空对象
QJsonObject AlignPageModel::draftPosition(int nWs, int nPos) const {
    const QJsonArray arr = draftWorkstation(nWs).value(QStringLiteral("positions")).toArray();   // 20261005 ZJH 位置映射数组
    for (const QJsonValue& v : arr) {                                       // 20261005 ZJH 逐条找（≤ 16 条）
        const QJsonObject o = v.toObject();                                 // 20261005 ZJH 一条映射
        if (o.value(QStringLiteral("index")).toInt(-1) == nPos) return o;   // 20261005 ZJH 命中位置号就返回
    }
    return QJsonObject();   // 20261005 ZJH 没映射：空对象
}

// 20261031 ZJH 结构现在能不能改：要有方案、对位段能解析、有权限
bool AlignPageModel::checkEditable(QString* pErr) const {
    if (!hasSolution()) {   // 20261005 ZJH 没有方案
        if (pErr) *pErr = tr("没有方案，改不了对位配置");   // 20261005 ZJH 调用方要原因才写
        return false;       // 20261005 ZJH 不能改
    }
    if (!m_bConfigValid) {  // 20261005 ZJH 段解析不了：在坏数据上改只会更乱
        if (pErr) *pErr = tr("方案的 align 段解析失败，先修好再改：%1").arg(m_strConfigError);   // 20261005 ZJH 调用方要原因才写
        return false;       // 20261005 ZJH 不能改
    }
    if (!canEdit()) {       // 20261005 ZJH 没权限
        if (pErr) *pErr = tr("需要「对位设置」权限");   // 20261005 ZJH 调用方要原因才写
        return false;       // 20261005 ZJH 不能改
    }
    return true;            // 20261005 ZJH 能改
}

// 20261031 ZJH 记下有攒着的结构改动并重新计时
void AlignPageModel::markPending() {
    m_bPending = true;                                                    // 20261005 ZJH 有攒着的改动
    m_pStructTimer->start();                                              // 20261005 ZJH 重新计时（连着改只写一次、只重装一次）
    emit structureStatus(tr("停手片刻就写进方案并重装…"), AlignTone::Normal);   // 20261005 ZJH 提示
}

// 20261031 ZJH 改草稿 system 段的一个字段，值没变什么都不做
bool AlignPageModel::setSystemValue(const QString& strPath, const QJsonValue& value, QString* pErr) {
    QString strErr;                         // 20261005 ZJH 失败原因
    if (!checkEditable(&strErr)) {          // 20261005 ZJH 能不能改
        emit structureStatus(strErr, AlignTone::Ng);   // 20261005 ZJH 标红
        if (pErr) *pErr = strErr;           // 20261005 ZJH 回传
        return false;                       // 20261005 ZJH 失败
    }
    QJsonObject oSys = draftSystem();       // 20261005 ZJH 草稿 system
    if (alignJsonGet(oSys, strPath) == value) {   // 20261005 ZJH 值没变
        return true;                        // 20261005 ZJH 什么都不做
    }
    if (!alignJsonSet(&oSys, strPath, value, &strErr)) {   // 20261005 ZJH 写进副本
        emit structureStatus(strErr, AlignTone::Ng);       // 20261005 ZJH 路径不通：标红
        if (pErr) *pErr = strErr;           // 20261005 ZJH 回传
        return false;                       // 20261005 ZJH 失败
    }
    if (m_joDraft.isEmpty()) {              // 20261005 ZJH 原来没有对位段：先补上格式版本
        m_joDraft.insert(QStringLiteral("version"), quartz::align::kAlignConfigVersion);   // 20261005 ZJH 格式版本
    }
    m_joDraft.insert(QStringLiteral("system"), oSys);   // 20261005 ZJH 写回草稿
    markPending();                          // 20261005 ZJH 计时
    return true;                            // 20261005 ZJH 成功
}

// 20261031 ZJH 改草稿某个工位的一个字段，调小位置数或相机数时顺带收拾位置映射
bool AlignPageModel::setWorkstationValue(int nWs, const QString& strPath, const QJsonValue& value, QString* pErr) {
    QString strErr;                         // 20261005 ZJH 失败原因
    const auto fnFail = [&](const QString& strWhy) {   // 20261005 ZJH 统一的失败出口：标红、回传
        emit structureStatus(strWhy, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strWhy;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    };   // 20261005 ZJH 失败出口定义完
    if (!checkEditable(&strErr)) return fnFail(strErr);   // 20261005 ZJH 能不能改
    QJsonArray arrWs = m_joDraft.value(QStringLiteral("workstations")).toArray();   // 20261005 ZJH 工位数组
    if (nWs < 0 || nWs >= arrWs.size()) {   // 20261005 ZJH 越界
        return fnFail(tr("没有第 %1 个对位工位").arg(nWs + 1));   // 20261005 ZJH 拒绝
    }
    if (strPath == QStringLiteral("name") || strPath == QStringLiteral("bvIndex")) {   // 20261005 ZJH 工位名是数据目录名、BV 序号是导入的身份：不让改
        return fnFail(tr("工位标识与 BV 序号不能改（改了运行数据目录就对不上）"));   // 20261005 ZJH 拒绝
    }
    QJsonObject oWs = arrWs.at(nWs).toObject();      // 20261005 ZJH 工位对象
    if (alignJsonGet(oWs, strPath) == value) {       // 20261005 ZJH 值没变
        return true;                                 // 20261005 ZJH 什么都不做
    }
    if (!alignJsonSet(&oWs, strPath, value, &strErr)) return fnFail(strErr);   // 20261005 ZJH 写进副本
    // 20261005 ZJH 位置数调小：多出来的位置映射一并删掉（否则 fromJson 拒「位置号越界」，调小永远调不下去）
    if (strPath == QStringLiteral("posNum")) {   // 20261005 ZJH 改的是位置数
        const int nPosNum = value.toInt();                                       // 20261005 ZJH 新的位置数
        QJsonArray arrPos;                                                       // 20261005 ZJH 留下的映射
        for (const QJsonValue& v : oWs.value(QStringLiteral("positions")).toArray()) {   // 20261005 ZJH 逐条
            if (v.toObject().value(QStringLiteral("index")).toInt() < nPosNum) arrPos.append(v);   // 20261005 ZJH 位置号在范围内才留
        }
        oWs.insert(QStringLiteral("positions"), arrPos);                         // 20261005 ZJH 写回
    }
    // 20261005 ZJH 相机数调小：用到越界相机号的位置改指最后一台（否则 fromJson 拒「相机号越界」）
    if (strPath == QStringLiteral("camNum")) {   // 20261005 ZJH 改的是相机数
        const int nCamNum = std::max(1, value.toInt());                          // 20261005 ZJH 新的相机数（至少 1）
        QJsonArray arrPos = oWs.value(QStringLiteral("positions")).toArray();    // 20261005 ZJH 映射
        for (int i = 0; i < arrPos.size(); ++i) {                                // 20261005 ZJH 逐条，边界 = 映射数
            QJsonObject oPos = arrPos.at(i).toObject();                          // 20261005 ZJH 一条
            if (oPos.value(QStringLiteral("camIndex")).toInt() >= nCamNum) {     // 20261005 ZJH 相机号越界
                oPos.insert(QStringLiteral("camIndex"), nCamNum - 1);            // 20261005 ZJH 改指最后一台
                arrPos.replace(i, oPos);                                         // 20261005 ZJH 写回
            }
        }
        oWs.insert(QStringLiteral("positions"), arrPos);                         // 20261005 ZJH 写回
    }
    arrWs.replace(nWs, oWs);                                 // 20261005 ZJH 写回工位
    m_joDraft.insert(QStringLiteral("workstations"), arrWs);  // 20261005 ZJH 写回草稿
    markPending();                                           // 20261005 ZJH 计时
    return true;                                             // 20261005 ZJH 成功
}

// 20261031 ZJH 改草稿某工位某个位置映射的一个字段，没映射的先按缺省建一条
bool AlignPageModel::setPositionValue(int nWs, int nPos, const QString& strPath, const QJsonValue& value, QString* pErr) {
    QString strErr;                         // 20261005 ZJH 失败原因
    const auto fnFail = [&](const QString& strWhy) {   // 20261005 ZJH 统一的失败出口
        emit structureStatus(strWhy, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strWhy;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    };   // 20261005 ZJH 失败出口定义完
    if (!checkEditable(&strErr)) return fnFail(strErr);   // 20261005 ZJH 能不能改
    QJsonArray arrWs = m_joDraft.value(QStringLiteral("workstations")).toArray();   // 20261005 ZJH 工位数组
    if (nWs < 0 || nWs >= arrWs.size()) return fnFail(tr("没有第 %1 个对位工位").arg(nWs + 1));   // 20261005 ZJH 工位越界
    QJsonObject oWs = arrWs.at(nWs).toObject();                                         // 20261005 ZJH 工位对象
    const int nPosNum = oWs.value(QStringLiteral("posNum")).toInt();                    // 20261005 ZJH 位置数
    if (nPos < 0 || nPos >= nPosNum) return fnFail(tr("位置 %1 超出位置数 %2").arg(nPos + 1).arg(nPosNum));   // 20261005 ZJH 位置越界
    if (strPath == QStringLiteral("index")) return fnFail(tr("位置号不能改"));           // 20261005 ZJH 位置号是映射的键
    QJsonArray arrPos = oWs.value(QStringLiteral("positions")).toArray();               // 20261005 ZJH 映射数组
    int nAt = -1;                                                                       // 20261005 ZJH 这个位置在数组里的下标（−1 = 还没映射）
    for (int i = 0; i < arrPos.size(); ++i) {                                           // 20261005 ZJH 逐条找，边界 = 映射数
        if (arrPos.at(i).toObject().value(QStringLiteral("index")).toInt(-1) == nPos) { nAt = i; break; }   // 20261005 ZJH 命中
    }
    QJsonObject oPos = nAt >= 0 ? arrPos.at(nAt).toObject() : defaultPosition(nPos);    // 20261005 ZJH 现有映射或新建缺省
    if (nAt >= 0 && alignJsonGet(oPos, strPath) == value) {                             // 20261005 ZJH 已有映射且值没变
        return true;                                                                    // 20261005 ZJH 什么都不做
    }
    if (!alignJsonSet(&oPos, strPath, value, &strErr)) return fnFail(strErr);           // 20261005 ZJH 写进副本
    if (nAt >= 0) {                                    // 20261005 ZJH 原来有：原位替换
        arrPos.replace(nAt, oPos);   // 20261005 ZJH 替换
    } else {                                           // 20261005 ZJH 原来没有：追加后按位置号排（文件里顺序稳定、审计好对）
        arrPos.append(oPos);   // 20261005 ZJH 追加
        QVector<QJsonValue> vecSorted(arrPos.begin(), arrPos.end());   // 20261005 ZJH 拷出来排序
        std::sort(vecSorted.begin(), vecSorted.end(), [](const QJsonValue& a, const QJsonValue& b) {   // 20261005 ZJH 排序
            return a.toObject().value(QStringLiteral("index")).toInt() < b.toObject().value(QStringLiteral("index")).toInt();   // 20261005 ZJH 按位置号升序
        });   // 20261005 ZJH 排完
        arrPos = QJsonArray();                         // 20261005 ZJH 清空重建
        for (const QJsonValue& v : vecSorted) arrPos.append(v);   // 20261005 ZJH 按序放回
    }
    oWs.insert(QStringLiteral("positions"), arrPos);         // 20261005 ZJH 写回工位
    arrWs.replace(nWs, oWs);                                 // 20261005 ZJH 写回工位数组
    m_joDraft.insert(QStringLiteral("workstations"), arrWs);  // 20261005 ZJH 写回草稿
    markPending();                                           // 20261005 ZJH 计时
    return true;                                             // 20261005 ZJH 成功
}

// 20261031 ZJH 加一个缺省工位，名字取没用过的最小序号
bool AlignPageModel::addWorkstation(QString* pErr) {
    QString strErr;                         // 20261005 ZJH 失败原因
    if (!checkEditable(&strErr)) {          // 20261005 ZJH 能不能改
        emit structureStatus(strErr, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strErr;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    }
    QJsonArray arrWs = m_joDraft.value(QStringLiteral("workstations")).toArray();   // 20261005 ZJH 工位数组
    if (arrWs.size() >= quartz::align::kAlignMaxWorkstations) {   // 20261005 ZJH 每系统最多 6 个平台（S-CFG-09）
        strErr = tr("最多 %1 个对位工位").arg(quartz::align::kAlignMaxWorkstations);   // 20261005 ZJH 失败原因
        emit structureStatus(strErr, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strErr;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    }
    QSet<int> setIndex;      // 20261005 ZJH 已用的 BV 序号
    QSet<QString> setNames;  // 20261005 ZJH 已用的名字（不分大小写）
    for (const QJsonValue& v : arrWs) {   // 20261005 ZJH 逐个登记
        setIndex.insert(v.toObject().value(QStringLiteral("bvIndex")).toInt());            // 20261005 ZJH 序号
        setNames.insert(v.toObject().value(QStringLiteral("name")).toString().toLower());  // 20261005 ZJH 名字
    }
    int g = 0;                                                                   // 20261005 ZJH 候选序号
    while (setIndex.contains(g) || setNames.contains(QStringLiteral("ws%1").arg(g))) ++g;   // 20261005 ZJH 取没用过的最小值
    quartz::align::AlignWorkstationConfig ws;                                    // 20261005 ZJH 结构缺省的工位
    ws.strName = QStringLiteral("WS%1").arg(g);                                  // 20261005 ZJH 名字 WS<g>（与 BV 目录同口径）
    ws.nBvIndex = g;                                                             // 20261005 ZJH BV 序号
    const QStringList lstChannels = channelNames();                              // 20261005 ZJH 方案里的通道
    if (!lstChannels.isEmpty()) ws.comm.strChannel = lstChannels.first();        // 20261005 ZJH 有通道就先指第一条（引用检查才过得去）
    quartz::align::AlignConfig cfgOne;                                           // 20261005 ZJH 借 AlignConfig 写出这一个工位的 JSON
    cfgOne.vecWorkstations.push_back(ws);                                        // 20261005 ZJH 放进去
    const QJsonObject joOne = cfgOne.toJson();                                   // 20261005 ZJH 写出
    arrWs.append(joOne.value(QStringLiteral("workstations")).toArray().at(0));   // 20261005 ZJH 取出工位对象追加
    if (m_joDraft.isEmpty()) m_joDraft = joOne;                                  // 20261005 ZJH 原来没有对位段：整个用它（带 version 与 system）
    m_joDraft.insert(QStringLiteral("workstations"), arrWs);                     // 20261005 ZJH 写回草稿
    emit structureReloaded();                                                    // 20261005 ZJH 工位表变了：界面重建
    markPending();                                                               // 20261005 ZJH 计时
    return true;                                                                 // 20261005 ZJH 成功
}

// 20261031 ZJH 删一个工位，运行数据目录留在盘上
bool AlignPageModel::removeWorkstation(int nWs, QString* pErr) {
    QString strErr;                         // 20261005 ZJH 失败原因
    if (!checkEditable(&strErr)) {          // 20261005 ZJH 能不能改
        emit structureStatus(strErr, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strErr;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    }
    QJsonArray arrWs = m_joDraft.value(QStringLiteral("workstations")).toArray();   // 20261005 ZJH 工位数组
    if (nWs < 0 || nWs >= arrWs.size()) {   // 20261005 ZJH 越界
        strErr = tr("没有第 %1 个对位工位").arg(nWs + 1);   // 20261005 ZJH 失败原因
        emit structureStatus(strErr, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strErr;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    }
    arrWs.removeAt(nWs);                                     // 20261005 ZJH 删掉
    m_joDraft.insert(QStringLiteral("workstations"), arrWs);  // 20261005 ZJH 写回草稿
    emit structureReloaded();                                // 20261005 ZJH 工位表变了：界面重建
    markPending();                                           // 20261005 ZJH 计时
    return true;                                             // 20261005 ZJH 成功
}

// 20261031 ZJH 有没有攒着、还没写进方案的结构改动
bool AlignPageModel::hasPendingStructure() const {
    return m_bPending;   // 20261005 ZJH 有没有攒着的改动
}

// 20261031 ZJH 有攒着的结构改动就当场写并重装
void AlignPageModel::flushStructure() {
    if (m_bPending) {        // 20261005 ZJH 有攒着的
        applyStructure(true);   // 20261005 ZJH 当场写并重装（applyStructure 自己停计时器）
    }
}

// 20261031 ZJH 程序退出前的当场写：只写方案、不重装
void AlignPageModel::flushStructureForExit() {
    // 20261006 ZJH 评审 M1：有攒着的就当场写进方案（置脏、审计），但不重装——程序要退出了，组合根接着让主窗口按脏则存
    if (m_bPending) {
        applyStructure(false);   // 20261006 ZJH applyStructure 自己停计时器
    }
}

// 20261031 ZJH 换了方案后的重读：攒着的旧方案改动作废，按新方案重读
void AlignPageModel::reloadForNewSolution() {
    m_pStructTimer->stop();               // 20261006 ZJH 评审 m3：计时器别再到点把旧配方的草稿写进新配方
    const bool bDropped = m_bPending;     // 20261006 ZJH 有没有作废攒着的改动（说给人听）
    m_bPending = false;                   // 20261006 ZJH 作废：下面 reload 里的 flushStructure 就什么都不写
    reload();                             // 20261006 ZJH 按新方案重读（发 structureReloaded、状态行按新方案的告警重写）
    // 20261006 ZJH 丢了改动：状态行说清楚（琥珀，压过 reload 写的那句）
    if (bDropped) {
        // 20261031 ZJH 丢了改动时在状态行标琥珀说明
        emit structureStatus(tr("换了配方：没来得及写进方案的结构改动属于换型前的配方，已作废（新配方里没有写入）"), AlignTone::Warn);
    }
}

// 20261031 ZJH 整批退回：草稿回到方案里的样子并标红说明原因
void AlignPageModel::revertStructure(const QString& strWhy) {
    m_joDraft = m_joApplied;                     // 20261005 ZJH 草稿退回方案里的样子
    m_bPending = false;                          // 20261005 ZJH 没有攒着的了
    emit structureReloaded();                    // 20261005 ZJH 界面把编辑器的值退回去
    emit structureStatus(strWhy, AlignTone::Ng);  // 20261005 ZJH 标红说明
}

// 20261031 ZJH 把攒着的结构改动校验后写进方案，按需重装对位，并登记为撤销栈里的一步
void AlignPageModel::applyStructure(bool bRebuild) {
    m_pStructTimer->stop();   // 20261005 ZJH 关窗 / 导入时的当场写：计时器别再到点写第二次
    if (!m_bPending) {        // 20261005 ZJH 没有攒着的改动
        return;               // 20261005 ZJH 什么都不做
    }
    m_bPending = false;       // 20261005 ZJH 这一批开始处理
    QString strErr;           // 20261005 ZJH 失败原因
    if (!checkEditable(&strErr)) {   // 20261005 ZJH 停手期间可能换了人（注销）或换了方案
        revertStructure(tr("没写进方案（改动已退回）：%1").arg(strErr));   // 20261005 ZJH 整批退回并标红
        return;   // 20261005 ZJH 结束
    }
    QJsonObject joNew;        // 20261005 ZJH 规范化的新段
    if (!normalizeAlign(m_joDraft, &joNew, &strErr)) {   // 20261005 ZJH 校验：类型 / 范围 / 组合约束（点名到路径）
        revertStructure(tr("没写进方案（改动已退回）：%1").arg(strErr));   // 20261005 ZJH 整批退回并标红
        return;   // 20261005 ZJH 结束
    }
    if (joNew == m_joApplied) {   // 20261005 ZJH 改了又改回去：没有改动
        const bool bShapeChanged = (m_joDraft != joNew);   // 20261005 ZJH 草稿形状与规范化结果不同（比如补了缺键）
        m_joDraft = joNew;                                 // 20261005 ZJH 草稿跟上
        if (bShapeChanged) emit structureReloaded();       // 20261005 ZJH 形状变了才让界面重建
        emit structureStatus(tr("没有改动"), AlignTone::Normal);   // 20261005 ZJH 说一句
        return;   // 20261005 ZJH 结束
    }
    quartz::vision::Solution* pSol = m_hooks.fnSolution();   // 20261005 ZJH 方案（checkEditable 已保证非空）
    // 20261025 ZJH P2-b5b：写进方案这一下是撤销栈里的一步（退出前的当场写不登记）——先核栈外写入、取改前；
    // 评审 5：各工位的品种表一起快照（重装会按新的品种数补品种，撤回去一并回到改之前），登记放在重装之后（函数出口）
    const bool bUndoStep = bRebuild && undoRecording();
    if (bUndoStep) m_pUndoSession->checkUntouched();         // 20261025 ZJH 之前的栈外写入：清栈（不并进这一步）
    const QByteArray baUndo = bUndoStep ? m_pUndoSession->stepSnapshot() : QByteArray();   // 20261025 ZJH 改前
    QVector<FileSnap> vecUndoFiles;                          // 20261025 ZJH 各工位品种表改前的字节
    if (bUndoStep) {  // 20261031 ZJH 要登记撤销时才快照各工位品种表
        QStringList lstProducts;                             // 20261025 ZJH 各工位的 products.json
        // 20261031 ZJH 收齐有运行数据的各工位品种表路径
        for (int i = 0; i < workstationCount(); ++i) {
            if (quartz::align::AlignDataStore* pStore = storeOf(i)) lstProducts << pStore->productsPath();   // 20261025 ZJH 有运行数据的工位
        }
        vecUndoFiles = UndoSession::captureFiles(lstProducts);   // 20261025 ZJH 改前
    }
    const auto recordUndo = qScopeGuard([&] {                // 20261025 ZJH 出口（重装之后）登记
        if (!bUndoStep) return;                              // 20261025 ZJH 不登记
        UndoSession::finishFiles(&vecUndoFiles);             // 20261025 ZJH 改后；没变的去掉
        for (FileSnap& fs : vecUndoFiles) fs.bRecipeFile = false;   // 20261025 ZJH 运行数据（不重扫方案库）
        m_pUndoSession->recordStep(tr("改对位结构"), baUndo, vecUndoFiles);   // 20261025 ZJH 一步（对位段是结构：撤回去全量重装）
    });
    auditStructure(m_joApplied, joNew);                      // 20261005 ZJH 先记审计（旧 → 新）
    pSol->align = joNew;                                     // 20261005 ZJH 写进方案（空配置 = 空对象 = 存盘不写这个段）
    pSol->markDirty();                                       // 20261005 ZJH 置脏：关窗 / 换型 / 编辑器保存时落盘
    const bool bShapeChanged = (m_joDraft != joNew);         // 20261005 ZJH 草稿形状与规范化结果不同
    m_joApplied = joNew;                                     // 20261005 ZJH 方案里的样子更新
    m_joDraft = joNew;                                       // 20261005 ZJH 草稿跟上
    if (bShapeChanged) emit structureReloaded();             // 20261005 ZJH 形状变了才让界面重建
    emit solutionEdited();                                   // 20261005 ZJH 告诉组合根方案改了
    const QStringList lstWarn = warningsOf(joNew);           // 20261005 ZJH 写进去之后的告警
    const QString strWarn = lstWarn.isEmpty() ? QString() : tr("；告警：%1").arg(lstWarn.join(tr("；")));   // 20261005 ZJH 告警附言
    // 20261006 ZJH 评审 M1：退出前的当场写——只写方案，不重装（主窗口接着存盘、程序接着退出，下次开机按存下的方案装配）
    if (!bRebuild) {
        emit structureStatus(tr("已写进方案；程序退出，不重装（下次启动按存下的方案装配）%1").arg(strWarn), AlignTone::Warn);   // 20261006 ZJH 琥珀
        return;   // 20261006 ZJH 结束
    }
    if (!m_hooks.fnRebuild) {   // 20261005 ZJH 没接重装钩子（单元测试 / 无头）：只改了方案
        emit structureStatus(tr("已写进方案；没接重装：下次重装（重启、换型）时生效%1").arg(strWarn), AlignTone::Warn);   // 20261005 ZJH 琥珀
        return;   // 20261005 ZJH 结束
    }
    const bool bRunAfter = engineRunning();   // 20261005 ZJH 原来在跑才重新起：停着就只装配，别替人把对位拉起来
    QString strRebuildErr;                    // 20261005 ZJH 重装失败原因
    if (!m_hooks.fnRebuild(bRunAfter, &strRebuildErr)) {   // 20261005 ZJH 重装
        emit structureStatus(tr("已写进方案，重装失败：%1%2").arg(strRebuildErr, strWarn), AlignTone::Ng);   // 20261005 ZJH 标红（对位可能因此停了）
        emit engineStateChanged();            // 20261005 ZJH 运行状态可能变了
        return;   // 20261005 ZJH 结束
    }
    emit structureStatus(tr("已写进方案并重装生效%1").arg(strWarn), lstWarn.isEmpty() ? AlignTone::Ok : AlignTone::Warn);   // 20261005 ZJH 没告警绿、有告警琥珀
    emit engineStateChanged();                // 20261005 ZJH 重装后引擎换了一个
}

// 20261031 ZJH 对位段的工位表转成「工位名 → 工位对象」
QJsonObject AlignPageModel::workstationsMap(const QJsonObject& joAlign) const {
    QJsonObject oMap;   // 20261005 ZJH 工位名 → 工位对象
    for (const QJsonValue& v : joAlign.value(QStringLiteral("workstations")).toArray()) {   // 20261005 ZJH 逐个工位
        const QJsonObject o = v.toObject();                                   // 20261005 ZJH 工位对象
        oMap.insert(o.value(QStringLiteral("name")).toString(), o);           // 20261005 ZJH 按名登记
    }
    return oMap;   // 20261005 ZJH 返回
}

// 20261031 ZJH 结构改动写审计：系统级逐叶比，工位按名对齐后逐叶比，超出上限的合成一条
void AlignPageModel::auditStructure(const QJsonObject& joOld, const QJsonObject& joNew) {
    QVector<QString> vecWhat;   // 20261005 ZJH 审计 what
    QVector<QString> vecFrom;   // 20261005 ZJH 旧值
    QVector<QString> vecTo;     // 20261005 ZJH 新值
    const auto fnAdd = [&](const QString& strWhat, const QString& strFrom, const QString& strTo) {   // 20261005 ZJH 收一条
        vecWhat.push_back(strWhat);   // 20261005 ZJH what
        vecFrom.push_back(strFrom);   // 20261005 ZJH 旧值
        vecTo.push_back(strTo);       // 20261005 ZJH 新值
    };   // 20261005 ZJH 收集器定义完
    // 20261005 ZJH ① 系统级与段顶层（version、未知键）：去掉工位数组后逐叶比
    QJsonObject oOldTop = joOld;                         // 20261005 ZJH 旧段顶层
    QJsonObject oNewTop = joNew;                         // 20261005 ZJH 新段顶层
    oOldTop.remove(QStringLiteral("workstations"));      // 20261005 ZJH 工位另比
    oNewTop.remove(QStringLiteral("workstations"));      // 20261005 ZJH 同上
    for (const QString& strPath : alignJsonDiffPaths(oOldTop, oNewTop, QString())) {   // 20261005 ZJH 逐处不同
        fnAdd(QStringLiteral("对位 %1").arg(strPath), alignJsonValueText(alignJsonGet(oOldTop, strPath)),   // i18n: skip
              alignJsonValueText(alignJsonGet(oNewTop, strPath)));
    }
    // 20261005 ZJH ② 工位按名对齐（加删工位时下标会错开，按下标比会把每个字段都报成改动）
    const QJsonObject oOldWs = workstationsMap(joOld);   // 20261005 ZJH 旧工位
    const QJsonObject oNewWs = workstationsMap(joNew);   // 20261005 ZJH 新工位
    for (const QString& strName : oOldWs.keys()) {       // 20261005 ZJH 删掉的工位
        if (!oNewWs.contains(strName)) fnAdd(QStringLiteral("对位 删除工位 %1").arg(strName), strName, QStringLiteral("（无）"));   // i18n: skip
    }
    for (const QString& strName : oNewWs.keys()) {       // 20261005 ZJH 新加的与改了的工位
        if (!oOldWs.contains(strName)) {                 // 20261005 ZJH 新加的
            fnAdd(QStringLiteral("对位 添加工位 %1").arg(strName), QStringLiteral("（无）"), strName);   // i18n: skip
            continue;                                    // 20261005 ZJH 新工位不逐叶记（全是缺省）
        }
        const QJsonObject oA = oOldWs.value(strName).toObject();   // 20261005 ZJH 旧
        const QJsonObject oB = oNewWs.value(strName).toObject();   // 20261005 ZJH 新
        for (const QString& strPath : alignJsonDiffPaths(oA, oB, QString())) {   // 20261005 ZJH 逐处不同
            fnAdd(QStringLiteral("对位 %1.%2").arg(strName, strPath), alignJsonValueText(alignJsonGet(oA, strPath)),   // i18n: skip
                  alignJsonValueText(alignJsonGet(oB, strPath)));
        }
    }
    // 20261005 ZJH ③ 落审计：多于上限的合成一条汇总（导入后第一次改不至于刷几百行）
    const int nTotal = static_cast<int>(vecWhat.size());   // 20261005 ZJH 总处数
    for (int i = 0; i < nTotal && i < kMaxAuditLines; ++i) {   // 20261005 ZJH 逐条，边界 = min(总数, 上限)
        audit(vecWhat.at(i), vecFrom.at(i), vecTo.at(i));    // 20261005 ZJH 记一条
    }
    if (nTotal > kMaxAuditLines) {   // 20261005 ZJH 超出上限
        audit(QStringLiteral("对位 结构改动（另有 %1 处未逐条记）").arg(nTotal - kMaxAuditLines), QString(), QString());   // i18n: skip
    }
}

// 20261031 ZJH 一份对位段的告警：不支持的组合、引用对不上、寄存器区重叠
QStringList AlignPageModel::warningsOf(const QJsonObject& joAlign) const {
    QStringList lst;                                   // 20261005 ZJH 告警
    quartz::align::AlignConfig cfg;                    // 20261005 ZJH 解析
    if (!quartz::align::AlignConfig::fromJson(joAlign, &cfg, nullptr)) {   // 20261005 ZJH 解析不了：没有可说的告警（错误另报）
        return lst;                                    // 20261005 ZJH 返回空
    }
    for (const quartz::align::AlignWorkstationConfig& ws : cfg.vecWorkstations) {   // 20261005 ZJH P1 不支持的组合
        lst += ws.unsupportedReasons();   // 20261005 ZJH 这个工位 P1 不支持的组合
    }
    const quartz::vision::Solution* pSol = m_hooks.fnSolution ? m_hooks.fnSolution() : nullptr;   // 20261005 ZJH 方案（取工位 / 节点 / 通道）
    if (pSol && !cfg.vecWorkstations.isEmpty()) {      // 20261005 ZJH 有方案、有对位工位才查引用
        QHash<QString, QSet<QString>> mapNodes;        // 20261005 ZJH 工位名 → 节点名集合
        for (const quartz::vision::StationDef& st : pSol->stations) {   // 20261005 ZJH 逐个 Quartz 工位
            QSet<QString>& set = mapNodes[st.strName];  // 20261005 ZJH 这个工位的集合
            for (const quartz::vision::FlowNode& node : st.flow.nodes) set.insert(node.strName);   // 20261005 ZJH 逐个节点
        }
        const QStringList lstCh = channelNames();      // 20261005 ZJH comm 段的通道名
        const QSet<QString> setCh(lstCh.begin(), lstCh.end());   // 20261005 ZJH 转集合
        QString strRef;                                // 20261005 ZJH 第一处对不上的引用
        if (!cfg.checkReferences(mapNodes, setCh, &strRef)) lst << strRef;   // 20261005 ZJH 对不上就记一条
    }
    lst += cfg.overlapWarnings();                      // 20261005 ZJH 寄存器区重叠（QZ-14：只告警）
    return lst;                                        // 20261005 ZJH 返回
}

// 20261031 ZJH 方案里现在这份配置的告警，解析不了时为空
QStringList AlignPageModel::structureWarnings() const {
    return m_bConfigValid ? warningsOf(m_joApplied) : QStringList();   // 20261005 ZJH 方案里现在这份的告警（解析不了另报）
}

// ============================================================================
// 20261005 ZJH 方案里的候选
// ============================================================================

QStringList AlignPageModel::stationNames() const {
    QStringList lst;   // 20261005 ZJH 结果
    const quartz::vision::Solution* pSol = m_hooks.fnSolution ? m_hooks.fnSolution() : nullptr;   // 20261005 ZJH 方案
    if (!pSol) return lst;                                              // 20261005 ZJH 没方案：空表
    for (const quartz::vision::StationDef& st : pSol->stations) lst << st.strName;   // 20261005 ZJH 逐个工位名
    return lst;        // 20261005 ZJH 返回
}

// 20261031 ZJH 某 Quartz 工位流程里的节点名
QStringList AlignPageModel::nodeNames(const QString& strStation) const {
    QStringList lst;   // 20261005 ZJH 结果
    const quartz::vision::Solution* pSol = m_hooks.fnSolution ? m_hooks.fnSolution() : nullptr;   // 20261005 ZJH 方案
    if (!pSol) return lst;                                              // 20261005 ZJH 没方案：空表
    const quartz::vision::StationDef* pSt = pSol->station(strStation);  // 20261005 ZJH 找工位
    if (!pSt) return lst;                                               // 20261005 ZJH 工位不在：空表
    for (const quartz::vision::FlowNode& node : pSt->flow.nodes) lst << node.strName;   // 20261005 ZJH 逐个节点名
    return lst;        // 20261005 ZJH 返回
}

// 20261031 ZJH 方案 comm 段里的通道名
QStringList AlignPageModel::channelNames() const {
    QStringList lst;   // 20261005 ZJH 结果
    const quartz::vision::Solution* pSol = m_hooks.fnSolution ? m_hooks.fnSolution() : nullptr;   // 20261005 ZJH 方案
    if (!pSol) return lst;                                              // 20261005 ZJH 没方案：空表
    // 20261005 ZJH comm 段的形状由 04通信/CommConfig 定（{"channels":[{"name":…}]}）；09 不含 04 的头，这里只读通道名这一个键
    for (const QJsonValue& v : pSol->comm.value(QStringLiteral("channels")).toArray()) {   // 20261005 ZJH 逐条通道
        const QString strName = v.toObject().value(QStringLiteral("name")).toString().trimmed();   // 20261005 ZJH 通道名（CommConfig 同样去首尾空白）
        if (!strName.isEmpty()) lst << strName;                                                    // 20261005 ZJH 空名跳过
    }
    return lst;        // 20261005 ZJH 返回
}

// ============================================================================
// 20261005 ZJH 品种
// ============================================================================

quartz::align::AlignDataStore* AlignPageModel::storeOf(int nWs) const {
    const QString strName = workstationName(nWs);           // 20261005 ZJH 工位名
    if (strName.isEmpty() || !m_hooks.fnStore) return nullptr;   // 20261005 ZJH 越界或没接钩子
    return m_hooks.fnStore(strName);                        // 20261005 ZJH 问组合根要
}

// 20261031 ZJH 某工位运行数据能不能用：能用为空串，否则说明原因
QString AlignPageModel::storeProblem(int nWs) const {
    if (!m_hooks.fnStore) {   // 20261005 ZJH 没接钩子
        return tr("没接对位运行数据（组合根还没接上）");   // 20261005 ZJH 返回说明
    }
    const QString strName = workstationName(nWs);   // 20261005 ZJH 工位名
    if (strName.isEmpty()) {  // 20261005 ZJH 没有这个工位
        return tr("没有选中对位工位");   // 20261005 ZJH 返回说明
    }
    quartz::align::AlignDataStore* pStore = m_hooks.fnStore(strName);   // 20261005 ZJH 运行数据
    if (!pStore) {            // 20261005 ZJH 组合根没有这个工位的数据（新加的工位要等重装）
        return tr("工位 %1 还没有运行数据（新加的工位要等写进方案并重装之后才有）").arg(strName);   // 20261005 ZJH 返回说明
    }
    if (!pStore->isLoaded()) {   // 20261005 ZJH 加载失败（文件坏了、导入中断）：不让写，免得盖掉盘上的好数据
        return tr("工位 %1 的运行数据没加载成功（文件坏了或导入中断），只读：先修好再改").arg(strName);   // 20261005 ZJH 返回说明
    }
    return QString();         // 20261005 ZJH 能用
}

// 20261031 ZJH 某工位的品种表快照，不能用时为空指针
std::shared_ptr<const quartz::align::AlignProductTable> AlignPageModel::products(int nWs) const {
    quartz::align::AlignDataStore* pStore = storeOf(nWs);   // 20261005 ZJH 运行数据
    if (!pStore || !pStore->isLoaded()) return nullptr;     // 20261005 ZJH 不能用：空指针
    return pStore->products();                              // 20261005 ZJH 品种表快照（只拷指针、不碰磁盘）
}

// 20261031 ZJH 某工位一个品种的 JSON，没有为空对象
QJsonObject AlignPageModel::productJson(int nWs, int nProduct) const {
    const std::shared_ptr<const quartz::align::AlignProductTable> pTable = products(nWs);   // 20261005 ZJH 快照
    if (!pTable) return QJsonObject();                                                     // 20261005 ZJH 没有：空对象
    const QJsonArray arr = pTable->toJson().value(QStringLiteral("products")).toArray();   // 20261005 ZJH 品种数组
    if (nProduct < 0 || nProduct >= arr.size()) return QJsonObject();                      // 20261005 ZJH 越界：空对象
    return arr.at(nProduct).toObject();                                                    // 20261005 ZJH 返回这个品种
}

// 20261031 ZJH 某工位某轴的补偿上限，取已写进方案的平台选项，缺键用结构缺省
double AlignPageModel::offsetLimit(int nWs, int nAxis) const {
    // 20261031 ZJH 已写入方案的这个工位的平台选项
    const QJsonObject oOpt = workstationsMap(m_joApplied).value(workstationName(nWs)).toObject()
                                 .value(QStringLiteral("options")).toObject();   // 20261005 ZJH 方案里已写入的平台选项
    static const char* const s_aszKeys[3] = {"offsetMaxX", "offsetMaxY", "offsetMaxD"};   // 20261005 ZJH 三轴的键
    const quartz::align::AlignPlatformOptions defOpt;                           // 20261005 ZJH 平台选项结构缺省（1 / 1 / 0.5）
    const double adDefault[3] = {defOpt.offsetMax.dX, defOpt.offsetMax.dY, defOpt.offsetMax.dD};   // 20261005 ZJH 缺省上限
    const int nIdx = std::clamp(nAxis, 0, 2);                                   // 20261005 ZJH 轴号钳到 0..2
    return oOpt.value(QString::fromLatin1(s_aszKeys[nIdx])).toDouble(adDefault[nIdx]);   // 20261005 ZJH 返回上限（缺键取结构缺省）
}

// 20261031 ZJH 改一个品种字段：权限、运行数据、界面规矩逐项把关，再在写锁里改副本、校验、原子落盘
bool AlignPageModel::setProductValue(int nWs, int nProduct, const QString& strPath, const QJsonValue& value, QString* pErr) {
    const auto fnFail = [&](const QString& strWhy) {   // 20261005 ZJH 统一的失败出口：标红、回传
        emit productStatus(strWhy, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strWhy;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    };   // 20261005 ZJH 失败出口定义完
    if (!canEdit()) return fnFail(tr("需要「对位设置」权限"));   // 20261005 ZJH 权限
    const QString strProblem = storeProblem(nWs);               // 20261005 ZJH 运行数据能不能用
    if (!strProblem.isEmpty()) return fnFail(strProblem);       // 20261005 ZJH 不能用
    quartz::align::AlignDataStore* pStore = storeOf(nWs);       // 20261005 ZJH 运行数据（上一句已保证可用）
    const QJsonObject joOld = productJson(nWs, nProduct);       // 20261005 ZJH 这个品种现在的样子
    if (joOld.isEmpty()) return fnFail(tr("没有品种 %1").arg(productStem(nProduct)));   // 20261005 ZJH 品种号越界
    const QJsonValue vOld = alignJsonGet(joOld, strPath);       // 20261005 ZJH 旧值
    if (vOld.isUndefined()) return fnFail(tr("品种里没有「%1」这一项").arg(strPath));   // 20261005 ZJH 路径写错
    if (vOld == value) return true;                             // 20261005 ZJH 值没变：不写、不记审计
    // 20261005 ZJH ---- 界面口径的校验（P1-3 的 fromJson 只管存储范围；这几条是 BV 界面的规矩）----
    int nAxis = 0;                                              // 20261005 ZJH 补偿轴号
    if (alignIsLimitedOffsetPath(strPath, &nAxis)) {            // 20261005 ZJH 基础补偿与补偿值 1..25 受补偿上限约束（07 §8.4）
        const double dLimit = offsetLimit(nWs, nAxis);          // 20261005 ZJH 这一轴的上限
        if (!value.isDouble() || !(std::abs(value.toDouble()) <= dLimit)) {   // 20261005 ZJH |值| ≤ 上限（NaN 也拒）
            return fnFail(tr("补偿 %1 超出平台选项「补偿上限」%2，没写").arg(alignJsonValueText(value), QString::number(dLimit)));   // 20261005 ZJH 拒绝并说明
        }
    }
    if (strPath == QStringLiteral("maxTimes") && value.toInt() < 1) {   // 20261005 ZJH 界面只收 1..50（AP:1645；0 只来自导入的 BV 数据）
        return fnFail(tr("最多对位次数只收 1..50"));   // 20261005 ZJH 拒绝并说明
    }
    if (strPath == QStringLiteral("name")) {                    // 20261005 ZJH 品种名：非空、≤ 32 字节（BV 改名框的规矩）
        const QString strName = value.toString().trimmed();     // 20261005 ZJH 去首尾空白
        if (strName.isEmpty() || strName.toLocal8Bit().size() > kMaxProductNameBytes) {   // 20261005 ZJH 空名或超长
            return fnFail(tr("品种名不能为空、不能超过 %1 字节").arg(kMaxProductNameBytes));   // 20261005 ZJH 拒绝并说明
        }
    }
    // 20261005 ZJH ---- 写：在副本上按路径改 → 整表 fromJson 校验 → 原子落盘 → 发布（回调在写锁里，只改副本、不调 store 的写接口）----
    QString strErr;   // 20261005 ZJH 失败原因
    bool bOk = false;   // 20261025 ZJH P2-b5b：写成没有（品种表写一下包成撤销栈里的一步）
    // 20261031 ZJH 品种表写一下包成撤销栈里的一步
    undoFileStep(tr("改对位 %1 品种 %2 的「%3」").arg(workstationName(nWs), productStem(nProduct), strPath), pStore->productsPath(), [&]() {
        // 20261031 ZJH 在写锁里改品种表副本，校验通过才换进去
        bOk = pStore->editProducts(
            [nProduct, &strPath, &value](quartz::align::AlignProductTable* pTable, QString* pEditErr) {   // 20261005 ZJH 编辑回调（写锁里执行）
                QJsonObject jo = pTable->toJson();                                        // 20261005 ZJH 当前表（锁里拿到的最新那份）
                QJsonArray arr = jo.value(QStringLiteral("products")).toArray();          // 20261005 ZJH 品种数组
                if (nProduct < 0 || nProduct >= arr.size()) {                             // 20261005 ZJH 锁外看到的品种在锁里不见了（不会：只补不删）
                    if (pEditErr) *pEditErr = QCoreApplication::translate("quartz::ui::AlignPageModel", "品种号越界");   // 20261005 ZJH 回调里报原因
                    return false;                                                         // 20261005 ZJH 放弃
                }
                QJsonObject joProd = arr.at(nProduct).toObject();                         // 20261005 ZJH 这个品种
                if (!alignJsonSet(&joProd, strPath, value, pEditErr)) return false;       // 20261005 ZJH 改一格（路径不通放弃）
                arr.replace(nProduct, joProd);                                            // 20261005 ZJH 写回
                jo.insert(QStringLiteral("products"), arr);                               // 20261005 ZJH 写回表
                quartz::align::AlignProductTable table;                                   // 20261005 ZJH 校验后的新表
                if (!quartz::align::AlignProductTable::fromJson(jo, &table, pEditErr)) return false;   // 20261005 ZJH 类型 / 范围不对：放弃（点名路径）
                *pTable = table;                                                          // 20261005 ZJH 交回
                return true;                                                              // 20261005 ZJH 成功
            },
            &strErr);   // 20261005 ZJH 失败原因
        return bOk;   // 20261025 ZJH 交回写成没有
    });
    if (!bOk) return fnFail(tr("没写进品种表（改动已退回）：%1").arg(strErr));   // 20261005 ZJH 校验或落盘失败：内存与盘上都没变
    audit(QStringLiteral("对位品种 %1/%2.%3").arg(workstationName(nWs), productStem(nProduct), strPath),   // i18n: skip
          alignJsonValueText(vOld), alignJsonValueText(value));                       // 20261005 ZJH 旧 → 新
    // 20261007 ZJH P2-3 评审 M1（D-149 订正）：BV 界面改产品参数一定伴随一次对位工具重载（产品设置窗关闭后 UpdateCurVisionASMTool），
    // 引擎里锁存的虚拟对象使能与产品尺寸要跟着换——每写成功一项都请求一次（引擎合并、下一条指令前生效；改的不是当前品种也无妨，重载按当前品种取）
    if (m_hooks.fnReloadToolParams) {
        m_hooks.fnReloadToolParams(workstationName(nWs));   // 20261007 ZJH 这个工位的引擎
    }
    emit productStatus(tr("品种 %1 的 %2 已写入，引擎下一条指令就用新值").arg(productStem(nProduct), strPath), AlignTone::Ok);   // 20261005 ZJH 绿：写入成功
    emit productsChanged(nWs);   // 20261005 ZJH 界面刷新
    return true;                 // 20261005 ZJH 成功
}

// 20261031 ZJH 接方案会话的撤销栈，同一个会话只挂一次落盘与还原回调
void AlignPageModel::setUndoSession(UndoSession* pSession, std::function<bool()> fnRecording) {
    m_pUndoSession = pSession;                    // 20261025 ZJH 会话（空 = 不登记）
    m_fnUndoRecording = std::move(fnRecording);   // 20261025 ZJH 调机态才登记
    if (!pSession || m_pUndoHooked == pSession) return;   // 20261025 ZJH 摘了 / 已挂过
    m_pUndoHooked = pSession;                     // 20261025 ZJH 记下挂在哪个会话
    const QPointer<AlignPageModel> pSelf(this);   // 20261025 ZJH 模型先没了：回调什么都不做
    // 20261025 ZJH 撤 / 重做之前：停手里的结构改动先写进方案、登记上（撤的就是它）
    pSession->addFlushFn([pSelf, pSession] {
        if (pSelf && pSelf->m_pUndoSession == pSession) pSelf->flushStructure();   // 20261025 ZJH 摘了会话之后不替旧会话落
    });
    // 20261025 ZJH 快照还原之后：结构按方案重读、品种表从盘上重读
    pSession->addRestoreListener([pSelf, pSession] {
        if (pSelf && pSelf->m_pUndoSession == pSession) pSelf->afterUndoRestored();   // 20261025 ZJH 摘了会话之后不替旧会话重读
    });
}

// 20261031 ZJH 此刻要不要往撤销栈里登记
bool AlignPageModel::undoRecording() const {
    return m_pUndoSession && (!m_fnUndoRecording || m_fnUndoRecording()) && !m_pUndoSession->stepping();   // 20261025 ZJH 撤 / 重做途中不登记
}

// 20261031 ZJH 把一次品种表文件写入包成撤销栈里的一步，不登记时直接写
bool AlignPageModel::undoFileStep(const QString& strText, const QString& strFile, const std::function<bool()>& fnWrite) {
    if (!undoRecording()) return fnWrite();                          // 20261025 ZJH 不登记：直接写
    m_pUndoSession->checkUntouched();                                // 20261025 ZJH 之前的栈外写入：清栈（不并进这一步）
    const QByteArray baBefore = m_pUndoSession->stepSnapshot();      // 20261025 ZJH 方案（不变；快照步要一份）
    QVector<FileSnap> vecFiles = UndoSession::captureFiles({strFile});   // 20261025 ZJH 品种表改前的字节
    const bool bOk = fnWrite();                                      // 20261025 ZJH 写（原子落盘、发布）
    UndoSession::finishFiles(&vecFiles);                             // 20261025 ZJH 改后的字节；没变的去掉
    for (FileSnap& fs : vecFiles) fs.bRecipeFile = false;            // 20261025 ZJH 运行数据（写回后不叫宿主重扫方案库）
    m_pUndoSession->recordStep(strText, baBefore, vecFiles);         // 20261025 ZJH 文件变了才压（写失败什么都没变：不压）
    return bOk;                                                      // 20261025 ZJH 交回写成没有
}

// 20261031 ZJH 撤销或重做还原之后：对位段变了才重读结构，写回了的品种表从盘上重读
void AlignPageModel::afterUndoRestored() {
    // 20261025 ZJH 评审 1：任何一次撤 / 重做都会叫到这里——对位段规范化之后与模型认得的不同才重读（重读会让对位窗口整个重建）
    const quartz::vision::Solution* pSol = m_hooks.fnSolution ? m_hooks.fnSolution() : nullptr;   // 20261025 ZJH 方案
    QJsonObject joNow;   // 20261025 ZJH 方案里此刻的对位段（规范化）
    QString strNormErr;  // 20261025 ZJH 解析不了的原因（解析不了也重读：让结构页标红）
    // 20261031 ZJH 对位段解析不了或与模型认得的不同，都算变了
    const bool bAlignChanged = pSol && (!normalizeAlign(pSol->align, &joNow, &strNormErr) || joNow != m_joApplied);
    if (bAlignChanged && !m_bPending) reload();   // 20261025 ZJH 结构按此刻的方案重读（攒着的改动撤之前已经落了；还攒着就别重读盖掉草稿）
    const QStringList lstWritten = m_pUndoSession ? m_pUndoSession->lastWrittenFiles() : QStringList();   // 20261025 ZJH 这一步写回了哪些文件
    for (int i = 0; i < workstationCount(); ++i) {   // 20261025 ZJH 各工位的运行数据
        quartz::align::AlignDataStore* pStore = storeOf(i);   // 20261025 ZJH 这个工位的运行数据
        if (!pStore) continue;                                // 20261025 ZJH 没有
        if (!lstWritten.contains(pStore->productsPath())) continue;   // 20261025 ZJH 评审 1：这一步没写回它的品种表：不重读（重读要读整套、持写锁）
        const QJsonObject joBefore = pStore->products()->toJson();   // 20261025 ZJH 重读之前的品种表
        QString strErr;                                       // 20261025 ZJH 读坏了的原因
        if (!pStore->load(&strErr)) {                         // 20261025 ZJH 从盘上重读（撤销写回了 products.json）
            emit productStatus(tr("撤销之后重读对位运行数据失败：%1").arg(strErr), AlignTone::Ng);   // 20261025 ZJH 标红
            continue;                                         // 20261025 ZJH 下一个工位
        }
        if (pStore->products()->toJson() == joBefore) continue;   // 20261025 ZJH 没变（盘上本来就是这一份）
        if (m_hooks.fnReloadToolParams) m_hooks.fnReloadToolParams(workstationName(i));   // 20261025 ZJH 引擎按撤回去的品种参数重载（同改品种项）
        emit productsChanged(i);                              // 20261025 ZJH 界面刷新
    }
}

// 20261031 ZJH 切当前品种：只在引擎停着时切，切成功登记为撤销栈里的一步
bool AlignPageModel::setCurrentProduct(int nWs, int nProduct, QString* pErr) {
    const auto fnFail = [&](const QString& strWhy) {   // 20261005 ZJH 统一的失败出口
        emit productStatus(strWhy, AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pErr) *pErr = strWhy;   // 20261005 ZJH 调用方要原因才写
        return false;   // 20261005 ZJH 失败
    };   // 20261005 ZJH 失败出口定义完
    if (!canEdit()) return fnFail(tr("需要「对位设置」权限"));   // 20261005 ZJH 权限
    if (engineRunning()) return fnFail(tr("对位引擎在跑：先停止再切品种"));   // 20261005 ZJH S-UI-06：只在停止态切
    const QString strProblem = storeProblem(nWs);               // 20261005 ZJH 运行数据能不能用
    if (!strProblem.isEmpty()) return fnFail(strProblem);       // 20261005 ZJH 不能用
    quartz::align::AlignDataStore* pStore = storeOf(nWs);       // 20261005 ZJH 运行数据
    const int nOld = pStore->currentIndex();                    // 20261005 ZJH 原来的当前品种
    if (nOld == nProduct) return true;                          // 20261005 ZJH 没变
    QString strErr;                                             // 20261005 ZJH 失败原因
    if (!pStore->setCurrentIndex(nProduct, &strErr)) return fnFail(tr("没切成：%1").arg(strErr));   // 20261005 ZJH 越界或落盘失败
    // 20261025 ZJH P2-b5b 评审 2：切一下是撤销栈里的一步——反向命令（撤 / 重做时引擎在跑就拒：同正向「先停止再切品种」）
    if (undoRecording()) {
        const QPointer<AlignPageModel> pSelf(this);   // 20261025 ZJH 模型先没了：撤不了
        const QString strWs = workstationName(nWs);   // 20261025 ZJH 按工位名找（结构撤 / 重做之后下标可能变）
        // 20261031 ZJH 撤销或重做时按工位名切到指定品种
        const auto fnSwitch = [pSelf, strWs](int nTo, QString* pWhy) {
            if (!pSelf) return false;                                                   // 20261025 ZJH 模型没了
            if (pSelf->engineRunning()) {                                               // 20261025 ZJH 引擎在跑：不在指令中途换品种
                // 20261031 ZJH 引擎在跑时不许切
                if (pWhy) *pWhy = AlignPageModel::tr("对位引擎在跑：先停止再撤销 / 重做切品种");
                return false;  // 20261031 ZJH 不切
            }
            quartz::align::AlignDataStore* pSt = pSelf->m_hooks.fnStore ? pSelf->m_hooks.fnStore(strWs) : nullptr;   // 20261025 ZJH 这个工位的运行数据
            QString strSwitchErr;                                                       // 20261025 ZJH 失败原因
            if (!pSt || !pSt->setCurrentIndex(nTo, &strSwitchErr)) {                    // 20261025 ZJH 切回去（落盘）
                // 20261031 ZJH 运行数据不能用或切失败时说明原因
                if (pWhy) *pWhy = pSt ? strSwitchErr : AlignPageModel::tr("对位工位 %1 的运行数据不能用").arg(strWs);
                return false;  // 20261031 ZJH 没切成
            }
            for (int i = 0; i < pSelf->workstationCount(); ++i) {                       // 20261025 ZJH 界面刷新
                if (pSelf->workstationName(i) == strWs) emit pSelf->productsChanged(i);  // 20261031 ZJH 同名的工位刷新品种页
            }
            return true;                                                                // 20261025 ZJH 切回去了
        };
        // 20261031 ZJH 登记一步：撤销切回原来的品种，重做再切过去
        m_pUndoSession->recordNeutralAction(tr("对位 %1 切到品种 %2").arg(strWs, productStem(nProduct)),
                                            [fnSwitch, nOld](QString* pWhy) { return fnSwitch(nOld, pWhy); },          // 20261025 ZJH 撤销：切回原来的
                                            [fnSwitch, nProduct](QString* pWhy) { return fnSwitch(nProduct, pWhy); });  // 20261025 ZJH 重做：再切过去
    }
    audit(QStringLiteral("对位品种切换 %1").arg(workstationName(nWs)), productStem(nOld), productStem(nProduct));   // i18n: skip
    emit productStatus(tr("当前品种切到 %1（标定同号；下次启动对位时下发这个品种的曝光）").arg(productStem(nProduct)), AlignTone::Ok);   // 20261005 ZJH 绿：写入成功
    emit productsChanged(nWs);   // 20261005 ZJH 界面刷新
    return true;                 // 20261005 ZJH 成功
}

// ============================================================================
// 20261005 ZJH 标定
// ============================================================================

std::shared_ptr<const quartz::align::AlignCalibRecord> AlignPageModel::calib(int nWs, int nProduct) const {
    quartz::align::AlignDataStore* pStore = storeOf(nWs);   // 20261005 ZJH 运行数据
    if (!pStore || !pStore->isLoaded()) return nullptr;     // 20261005 ZJH 不能用：空指针
    return pStore->calib(nProduct);                         // 20261005 ZJH 标定快照（越界空指针）
}

// ============================================================================
// 20261005 ZJH 导入
// ============================================================================

bool AlignPageModel::runImport(const QString& strDir, const AlignImportChoice& choice, AlignImportOutcome* pOut) {
    AlignImportOutcome out;   // 20261005 ZJH 结果
    const auto fnFail = [&](const QString& strWhy) {   // 20261005 ZJH 统一的失败出口（钩子没调到时）
        out.bOk = false;   // 20261005 ZJH 失败
        out.strError = strWhy;   // 20261005 ZJH 原因
        emit structureStatus(tr("导入失败（现有对位配置与数据都没动）：%1").arg(strWhy), AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pOut) *pOut = out;   // 20261005 ZJH 交回结果
        return false;   // 20261005 ZJH 失败
    };   // 20261005 ZJH 失败出口定义完
    if (!canEdit()) return fnFail(tr("需要「对位设置」权限"));               // 20261005 ZJH 权限
    if (!hasSolution()) return fnFail(tr("没有方案"));                         // 20261005 ZJH 没方案
    if (!m_hooks.fnImport) return fnFail(tr("没接导入（组合根还没接上）"));    // 20261005 ZJH 没接钩子
    if (strDir.trimmed().isEmpty() || !QDir(strDir).exists()) {                // 20261005 ZJH 目录不在
        return fnFail(tr("目录不存在：%1").arg(strDir));   // 20261005 ZJH 拒绝并说明
    }
    flushStructure();   // 20261005 ZJH 攒着的结构改动先写掉（导入会整段换掉 align，别让停手计时器之后把旧草稿写回去）
    const bool bOk = m_hooks.fnImport(strDir, choice, &out);   // 20261005 ZJH 导入（钩子的约定：失败什么都不动；20261007 ZJH P2-5b 两个勾选一并带上）
    out.bOk = bOk;      // 20261005 ZJH 以返回值为准
    if (!bOk) {         // 20261005 ZJH 失败
        if (out.strError.isEmpty()) out.strError = tr("导入失败");   // 20261005 ZJH 钩子没给原因：给个兜底
        emit structureStatus(tr("导入失败（现有对位配置与数据都没动）：%1").arg(out.strError), AlignTone::Ng);   // 20261005 ZJH 标红说明
        if (pOut) *pOut = out;   // 20261005 ZJH 交回结果
        return false;   // 20261005 ZJH 失败
    }
    // 20261006 ZJH 评审 m7：一次导入只记这一条（组合根不另记）：目录、导入的 BV 工位；生成了位置工位时再带上位置工位数与模板份数
    QString strTo = out.lstWorkstations.join(QStringLiteral(", "));   // 20261006 ZJH 导入的 BV 工位
    if (!out.lstStations.isEmpty()) {  // 20261031 ZJH 生成了位置工位时
        strTo += QStringLiteral("（位置工位 %1 个、模板 %2 份）").arg(out.lstStations.size()).arg(out.nTemplates);   // i18n: skip
    }
    audit(QStringLiteral("导入 BetterVision"), strDir, strTo);   // i18n: skip
    reload();                 // 20261005 ZJH 方案的 align 段换了：重读
    emit solutionEdited();    // 20261005 ZJH 告诉组合根方案改了
    emit productsChanged(-1);  // 20261005 ZJH 全部工位的品种表都换了（−1 = 全部）
    emit engineStateChanged();  // 20261005 ZJH 导入会停 / 重装引擎
    emit structureStatus(tr("导入完成：%1 个对位工位").arg(out.lstWorkstations.size()), AlignTone::Ok);   // 20261005 ZJH 绿：导入完成
    if (pOut) *pOut = out;    // 20261005 ZJH 交回结果
    return true;              // 20261005 ZJH 成功
}

// ============================================================================
// 20261005 ZJH 运行
// ============================================================================

QVector<AlignStationStatus> AlignPageModel::status() const {
    return m_hooks.fnStatus ? m_hooks.fnStatus() : QVector<AlignStationStatus>();   // 20261005 ZJH 没接钩子：空表
}

// 20261031 ZJH 起停对位引擎：要权限与钩子，已是这个状态什么都不做，成功记审计
bool AlignPageModel::startStop(bool bStart, QString* pErr) {
    QString strErr;   // 20261005 ZJH 失败原因
    if (!canEdit()) {   // 20261005 ZJH 权限
        strErr = tr("需要「对位设置」权限");   // 20261005 ZJH 失败原因
    } else if (!m_hooks.fnStartStop) {   // 20261005 ZJH 没接钩子
        strErr = tr("没接对位引擎（组合根还没接上）");   // 20261005 ZJH 失败原因
    } else if (engineRunning() == bStart) {   // 20261005 ZJH 已经是这个状态
        return true;                          // 20261005 ZJH 什么都不做
    } else if (m_hooks.fnStartStop(bStart, &strErr)) {   // 20261005 ZJH 起 / 停成功
        audit(QStringLiteral("对位引擎"), bStart ? QStringLiteral("停止") : QStringLiteral("运行"),   // i18n: skip
              bStart ? QStringLiteral("运行") : QStringLiteral("停止"));                                // i18n: skip
        emit engineStateChanged();            // 20261005 ZJH 运行页刷新
        return true;                          // 20261005 ZJH 成功
    }
    if (pErr) *pErr = strErr;                 // 20261005 ZJH 回传失败原因
    emit engineStateChanged();                // 20261005 ZJH 状态可能半变：让界面重新问一次
    return false;                             // 20261005 ZJH 失败
}

// 20261031 ZJH 外部改了某工位的运行数据：通知界面刷新那个工位
void AlignPageModel::noteRuntimeDataChanged(const QString& strWorkstation) {
    // 20261006 ZJH 草稿里逐个工位找同名的（工位名也是目录名，不分大小写，与 AlignConfig::workstation 同口径）
    for (int nWs = 0; nWs < workstationCount(); ++nWs) {
        if (workstationName(nWs).compare(strWorkstation, Qt::CaseInsensitive) == 0) {   // 20261006 ZJH 就是它
            emit productsChanged(nWs);   // 20261006 ZJH 外来的改动：窗口整页刷新品种页与标定页（不是本页编辑器自己写的）
            return;                      // 20261006 ZJH 只发一次
        }
    }
}

// 20261031 ZJH 记一条审计，有写法才记
void AlignPageModel::audit(const QString& strWhat, const QString& strFrom, const QString& strTo) const {
    if (m_fnAudit) m_fnAudit(strWhat, strFrom, strTo);   // 20261005 ZJH 有写法才记
}

}  // namespace quartz::ui
