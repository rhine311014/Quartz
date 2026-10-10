// 20261010 ZJH Q1-5 装配运行时与运行时目录（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §2、§5.8）
#include "AsmRuntime.h"
#include "Clock.h"            // foundation::nowUs：节点开始时刻
#include "Logger.h"           // QZ_LOGW：读坏 / 落盘失败只记日志
#include <QCoreApplication>   // QCoreApplication::translate
#include <QMutexLocker>

namespace quartz::assembly {

namespace {
constexpr int kMaxPending = 8;   // 20261010 ZJH 最多攒 8 轮没收尾的追踪（正常一轮收尾一条；超时、被拒的轮次可能永远收不了尾）
}

AsmRuntime::AsmRuntime(const QString& strStation, const AssemblyDef& def, const QString& strDataDir)
    : m_strStation(strStation), m_def(def), m_vars(strDataDir), m_calib(strDataDir + QStringLiteral("/calib.json")) {}

bool AsmRuntime::open(QStringList* pWarnings) {
    QStringList lstWarn;   // 20261010 ZJH 告警
    QString strWarn;       // 20261010 ZJH 单条
    m_vars.load(def().productName(), &strWarn);   // 20261010 ZJH 当前品种的引擎变量
    if (!strWarn.isEmpty()) lstWarn << strWarn;
    strWarn.clear();
    m_calib.load(&strWarn);                       // 20261010 ZJH 标定
    if (!strWarn.isEmpty()) lstWarn << strWarn;
    for (const QString& s : lstWarn) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(m_strStation, s));   // i18n: skip（日志）
    m_nSavedRevision.store(m_vars.revision());   // 20261010 ZJH 刚读进来：与盘上一致，不必再写
    if (pWarnings) *pWarnings = lstWarn;   // 20261010 ZJH 交回告警
    return true;                           // 20261010 ZJH 读坏也照常能用
}

AssemblyDef AsmRuntime::def() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_def;                  // 20261010 ZJH 拷贝
}

void AsmRuntime::setDef(const AssemblyDef& def) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_def = def;                   // 20261010 ZJH 换上（工步每次跑都现取一份，下一轮即生效）
}

bool AsmRuntime::selectProduct(int nIndex, QString* pErr) {
    QString strName;   // 20261010 ZJH 新品种名
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁里核范围
        if (nIndex < 0 || nIndex >= m_def.lstProducts.size()) {
            if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种号 %1 越界（共 %2 个品种）").arg(nIndex + 1).arg(m_def.lstProducts.size());
            return false;   // 20261010 ZJH 越界：不改
        }
        strName = m_def.lstProducts.at(nIndex);
    }
    // 20261010 ZJH 换之前把当前品种的变量落一次盘（上一轮落盘失败过的改动不能因为换型丢掉）
    QString strSaveErr;   // 20261010 ZJH 落盘失败原因
    if (!m_vars.product().isEmpty() && !m_vars.save(&strSaveErr)) {
        QZ_LOGW("Assembly", QStringLiteral("%1 切品种前落盘失败：%2").arg(m_strStation, strSaveErr));   // i18n: skip（日志）
    }
    QString strWarn;   // 20261010 ZJH 读新品种的告警
    m_vars.load(strName, &strWarn);
    m_nSavedRevision.store(m_vars.revision());   // 20261010 ZJH 新品种刚读进来：与盘上一致
    if (!strWarn.isEmpty()) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(m_strStation, strWarn));   // i18n: skip（日志）
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_def.nProduct = nIndex;       // 20261010 ZJH 当前品种
    return true;                   // 20261010 ZJH 成功
}

void AsmRuntime::setPositionPort(align::IPositionPort* pPort) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_pPort = pPort;               // 20261010 ZJH 借用
}

align::IPositionPort* AsmRuntime::positionPort() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_pPort;                // 20261010 ZJH 返回
}

void AsmRuntime::setMotion(std::shared_ptr<IAsmMotion> pMotion) {
    QMutexLocker lock(&m_mutex);     // 20261010 ZJH 锁
    m_pMotion = std::move(pMotion);  // 20261010 ZJH 换上
}

IAsmMotion* AsmRuntime::motion() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_pMotion.get();        // 20261010 ZJH 运行时持有它，返回裸指针给工步用（工步运行期间运行时不会被换掉）
}

AsmRuntime::Pending& AsmRuntime::pendingOf(quint64 nRunSeq) {
    auto it = m_mapPending.find(nRunSeq);   // 20261010 ZJH 找
    if (it != m_mapPending.end()) return it.value();   // 20261010 ZJH 已有
    // 20261010 ZJH 攒满了：丢最旧的（轮次号最小的那个）
    if (m_mapPending.size() >= kMaxPending) m_mapPending.erase(m_mapPending.begin());
    return m_mapPending[nRunSeq];   // 20261010 ZJH 新建
}

void AsmRuntime::noteAction(quint64 nRunSeq, AsmAction eAction, AsmSource eSource) {
    QMutexLocker lock(&m_mutex);        // 20261010 ZJH 锁
    Pending& p = pendingOf(nRunSeq);    // 20261010 ZJH 这一轮
    p.eAction = eAction;                // 20261010 ZJH 动作
    p.eSource = eSource;                // 20261010 ZJH 来源
}

void AsmRuntime::noteNodeStart(quint64 nRunSeq, const QString& strNode) {
    const qint64 nNow = foundation::nowUs();   // 20261010 ZJH 锁外先取时刻（不把等锁算进开始时刻）
    QMutexLocker lock(&m_mutex);               // 20261010 ZJH 锁
    Pending& p = pendingOf(nRunSeq);           // 20261010 ZJH 这一轮
    p.mapStartUs.insert(strNode, nNow);        // 20261010 ZJH 记下
    if (p.nFirstUs < 0 || nNow < p.nFirstUs) p.nFirstUs = nNow;   // 20261010 ZJH 本轮最早开跑的时刻
}

void AsmRuntime::noteSub(quint64 nRunSeq, const QString& strNode, const AsmTraceSub& sub) {
    QMutexLocker lock(&m_mutex);              // 20261010 ZJH 锁
    pendingOf(nRunSeq).mapSubs[strNode].push_back(sub);   // 20261010 ZJH 挂到节点下
}

void AsmRuntime::finishRun(const vision::RunRecord& rec) {
    Pending p;          // 20261010 ZJH 这一轮攒下的（没有就是缺省：一个节点都没跑，例如等帧超时）
    QString strProduct; // 20261010 ZJH 当前品种
    {
        QMutexLocker lock(&m_mutex);              // 20261010 ZJH 锁
        p = m_mapPending.take(rec.nRunSeq);       // 20261010 ZJH 取走（成条后不再留）
        strProduct = m_def.productName();
    }
    AsmTraceEntry e;                              // 20261010 ZJH 这一条
    e.nRunSeq = rec.nRunSeq;
    e.eAction = p.eAction;
    e.eSource = p.eSource;
    e.strProduct = strProduct;
    e.nPartNo = rec.nPartNo;
    e.nWallMs = rec.nWallMs;
    e.nTotalUs = rec.report.nTotalUs;
    e.bOk = rec.bOk;
    e.bHasFrame = rec.bHasFrame;
    e.bAborted = rec.report.bAborted;
    // 20261010 ZJH 节点：报告里的顺序就是执行顺序；开始偏移 = 自己的开始 − 本轮最早开跑
    for (const vision::NodeReport& nr : rec.report.nodes) {
        AsmTraceNode n;                     // 20261010 ZJH 一个节点
        n.strNode = nr.strName;
        n.nUs = nr.nUs;
        n.status = nr.status;
        n.skip = nr.skipReason;
        n.strErr = nr.strErr;
        const auto itStart = p.mapStartUs.constFind(nr.strName);   // 20261010 ZJH 开始时刻
        if (itStart != p.mapStartUs.cend() && p.nFirstUs >= 0) n.nStartUs = itStart.value() - p.nFirstUs;
        // 20261010 ZJH 子步：绝对时刻换成偏移（本轮没有任何节点开跑的记录时原样留着）
        for (AsmTraceSub sub : p.mapSubs.value(nr.strName)) {
            if (p.nFirstUs >= 0) sub.nStartUs -= p.nFirstUs;
            n.vecSub.push_back(sub);
        }
        // 20261010 ZJH 一句话结论：第一个真出错的节点（不适用 / 停用不算）
        if (e.strSummary.isEmpty() && nr.status != abi::ToolStatus::Ok && nr.status != abi::ToolStatus::Skipped) {
            e.strSummary = nr.strName + QStringLiteral("：") + (nr.strErr.isEmpty() ? QString::fromLatin1(abi::toolStatusName(nr.status)) : nr.strErr);   // i18n: skip（节点名与原因拼接）
        }
        e.vecNodes.push_back(n);   // 20261010 ZJH 收下
    }
    if (!rec.bHasFrame) e.strSummary = QCoreApplication::translate("AsmRuntime", "等帧超时，这一轮没有跑");   // 20261010 ZJH 一个节点都没跑
    m_trace.push(e);   // 20261010 ZJH 进环
    // 20261010 ZJH 引擎变量这一轮改过就落一次盘（裁定 Q1-h：工步里不各写一次；中途失败的动作也落——拍成的点照样记下）
    const quint64 nRev = m_vars.revision();   // 20261010 ZJH 此刻的改动计数
    if (m_bPersist.load() && nRev != m_nSavedRevision.load()) {
        QString strErr;   // 20261010 ZJH 落盘失败只记日志（数据在内存里，下一轮再试）
        if (m_vars.save(&strErr)) m_nSavedRevision.store(nRev);
        else QZ_LOGW("Assembly", QStringLiteral("%1 引擎变量落盘失败：%2").arg(m_strStation, strErr));   // i18n: skip（日志）
    }
}

void AsmRuntime::setPersist(bool bOn) {
    m_bPersist.store(bOn);   // 20261010 ZJH 落不落盘
}

void AsmRuntimeDirectory::add(std::shared_ptr<AsmRuntime> pRuntime) {
    if (!pRuntime) return;            // 20261010 ZJH 防御
    QMutexLocker lock(&m_mutex);      // 20261010 ZJH 锁
    m_map.insert(pRuntime->station(), std::move(pRuntime));   // 20261010 ZJH 同名替换
}

void AsmRuntimeDirectory::remove(const QString& strStation) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_map.remove(strStation);      // 20261010 ZJH 删（正在用它的工步手里还有一份 shared_ptr，跑完才放）
}

std::shared_ptr<AsmRuntime> AsmRuntimeDirectory::runtime(const QString& strStation) const {
    QMutexLocker lock(&m_mutex);        // 20261010 ZJH 锁
    return m_map.value(strStation);     // 20261010 ZJH 没有 = 空
}

QStringList AsmRuntimeDirectory::stations() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    QStringList lst = m_map.keys();
    lst.sort();                    // 20261010 ZJH 升序（界面与日志稳定）
    return lst;
}

void AsmRuntimeDirectory::clear() {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_map.clear();                 // 20261010 ZJH 清空
}

}   // namespace quartz::assembly
