// 20261010 ZJH Q1-5 装配运行时与运行时目录（设计 docs/superpowers/specs/2026-10-10-quartz-q1-assembly-engine-design.md §2、§5.8）
#include "AsmRuntime.h"
#include "AsmEwma.h"          // 20261012 ZJH Q7-T4：EWMA 偏置清零与判失效
#include "AsmCalibCore.h"     // 20261013 ZJH Q9c 评审 A-M1 asmCalibRoleOf：料读的那份标定
#include "Audit.h"            // 20261011 ZJH Q2a 评审 I3：改补偿量记审计
#include "Clock.h"            // foundation::nowUs：节点开始时刻
#include "Logger.h"           // QZ_LOGW：读坏 / 落盘失败只记日志
#include <QCoreApplication>   // QCoreApplication::translate
#include <QCryptographicHash>  // 20261012 ZJH Q7 评审 A-I3：标定指纹
#include <QDateTime>          // 20261012 ZJH Q7 评审 A-M7：归零时刻
#include <QMutexLocker>
#include <atomic>             // 20261010 ZJH 评审 C1：实例编号计数
#include <cmath>              // 20261011 ZJH Q2a 评审 I3：std::isfinite

namespace quartz::assembly {

namespace {
constexpr int kMaxPending = 8;   // 20261010 ZJH 最多攒 8 轮没收尾的追踪（正常一轮收尾一条；超时、被拒的轮次可能永远收不了尾）

// 20261010 ZJH 评审 C1：生产轮次的线程标记。运行器的「节点开始」钩子在执行线程上调 noteNodeStart，紧接着**同一条线程**跑这个节点——
// 钩子在这里登记「哪个运行时、哪一轮、哪个节点」，工步开跑时按它认「我是不是装配工位的运行器跑的」。
// 编辑区试跑 / 单跑、节点设置窗口都不挂这个钩子，登记对不上，工步拒绝执行（不拍照、不下发、不写引擎变量）。
// 按线程记而不是按轮次号查表：本地试跑的轮次号从 1 起，会和运行器的轮次号撞号
// 运行时按实例编号认（不按地址：前一个运行时释放后，新对象可能落在同一地址上，残留的标记会被误认）；一轮收尾时清掉
struct ProdMark {
    quint64 nInstance = 0;   // 20261010 ZJH 登记的运行时实例编号（0 = 没有登记）
    quint64 nRunSeq = 0;     // 20261010 ZJH 登记的轮次
    QString strNode;         // 20261010 ZJH 登记的节点
};
thread_local ProdMark t_prodMark;            // 20261010 ZJH 每条线程一份
std::atomic<quint64> s_nNextInstance{0};     // 20261010 ZJH 实例编号计数（从 1 起）
}

// 20261031 ZJH 构造：记下工位名与定义，引擎变量与标定库都放在数据目录下，分配实例编号
AsmRuntime::AsmRuntime(const QString& strStation, const AssemblyDef& def, const QString& strDataDir)
    : m_strStation(strStation), m_def(def), m_vars(strDataDir), m_calib(strDataDir + QStringLiteral("/calib.json")),
      m_nInstance(s_nNextInstance.fetch_add(1) + 1) {
    m_calib.setFingerprints(asmCalibFingerprints(m_def));   // 20261026 ZJH P2-f2b：标定按此刻的平台 / 方式核
}

// 20261031 ZJH 开工位时读引擎变量与标定，迁旧标定、作废过期的偏置与定位结果；读坏只告警
bool AsmRuntime::open(QStringList* pWarnings) {
    QStringList lstWarn;   // 20261010 ZJH 告警
    QString strWarn;       // 20261010 ZJH 单条
    m_vars.load(def().productName(), &strWarn);   // 20261010 ZJH 当前品种的引擎变量
    if (!strWarn.isEmpty()) lstWarn << strWarn;   // 20261031 ZJH 有告警就收下
    strWarn.clear();       // 20261031 ZJH 清空，接着收下一条
    m_calib.load(&strWarn);                       // 20261010 ZJH 标定
    if (!strWarn.isEmpty()) lstWarn << strWarn;   // 20261031 ZJH 有告警就收下
    // 20261011 ZJH Q2a-T4 Q1 的旧标定（按位置名）按当前拍照位置表迁成「相机/用途」，迁完立即落盘 version 2（原文件另存 .v1）：
    // 拖到下一次标定才存的话，这期间位置一改名，下次启动旧条目就按新名字对不上了——Q1 M4 要防的正是这个
    if (m_calib.legacyCount() > 0) {
        m_calib.migrateLegacy(def(), &lstWarn);   // 20261011 ZJH 迁（丢掉 / 冲突的告警追加进来）
        QString strErr;                           // 20261011 ZJH 落盘失败的原因
        if (!m_calib.save(&strErr)) {             // 20261031 ZJH 迁完立即落盘
            // 20261031 ZJH 落盘失败只告警：这次照常用
            lstWarn << QCoreApplication::translate("AsmRuntime", "旧标定迁成新格式后落盘失败（%1）：这次照常用，下次启动再迁一次").arg(strErr);
        }
    }
    m_nSavedRevision.store(m_vars.revision());   // 20261010 ZJH 刚读进来：与盘上一致，不必再写
    // 20261012 ZJH Q7-T4（裁定 Q7-R6）：当前品种的 EWMA 偏置不是在现在这份标定下学的 → 归零（立即落盘）。
    // 放在记「与盘上一致」之后：落盘失败时归零那次改动要算没落盘，一轮收尾再落
    dropStaleBias(&lstWarn);
    dropStaleLocator(&lstWarn);   // 20261027 ZJH A2 评审重要 7
    for (const QString& s : lstWarn) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(m_strStation, s));   // i18n: skip（日志）
    if (pWarnings) *pWarnings = lstWarn;   // 20261010 ZJH 交回告警
    return true;                           // 20261010 ZJH 读坏也照常能用
}

// 20261031 ZJH 取一份定义（锁内拷贝）
AssemblyDef AsmRuntime::def() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_def;                  // 20261010 ZJH 拷贝
}

// 20261031 ZJH 换定义：构型或实轴根数变了只记告警，标定按新指纹核，定位方式换了的结果作废
void AsmRuntime::setDef(const AssemblyDef& def) {
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        // 20261012 ZJH Q4 评审 B-13：构型或实轴根数变了——运动输出层的换算与轮询器是装配时定的，不重装两边对不上（中枢要 4 根、PLC 只给 3 根）
        if (def.stage.eKind != m_def.stage.eKind || align::stageAxisCount(def.stage) != align::stageAxisCount(m_def.stage)) {
            QZ_LOGW("Assembly", QStringLiteral("装配工位「%1」的运控平台在运行中被换了：要重装才跟上").arg(m_strStation));   // i18n: skip（日志）
        }
        m_def = def;                   // 20261010 ZJH 换上（工步每次跑都现取一份，下一轮即生效）
        m_calib.setFingerprints(asmCalibFingerprints(def));   // 20261026 ZJH P2-f2b：平台 / 方式改了，旧标定当场作废
    }
    // 20261027 ZJH A2 评审重要 7：定位方式换了的位置，上一拍与基准当场作废（锁外：要取 def()）
    QStringList lstWarn;
    dropStaleLocator(&lstWarn);  // 20261031 ZJH 作废定位方式对不上的上一拍与基准
    for (const QString& s : lstWarn) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(m_strStation, s));   // i18n: skip（日志）
}

// 20261031 ZJH 设品种出口
void AsmRuntime::setProductChangedFn(ProductChangedFn fn) {
    QMutexLocker lock(&m_mutex);          // 20261010 ZJH 锁
    m_fnProductChanged = std::move(fn);   // 20261010 ZJH 换上
}

// 20261031 ZJH 这一调用是不是装配工位运行器在本线程上登记的那一轮、那个节点
bool AsmRuntime::isProductionCall(quint64 nRunSeq, const QString& strNode) const {
    // 20261010 ZJH 本线程刚登记的就是本运行时、这一轮、这个节点
    return t_prodMark.nInstance == m_nInstance && t_prodMark.nRunSeq == nRunSeq && t_prodMark.strNode == strNode;
}

// 20261031 ZJH 切品种：核范围、落盘旧品种、读新品种、作废过期结果、通知品种出口
bool AsmRuntime::selectProduct(int nIndex, QString* pErr, AsmSource eSource) {
    QString strName;   // 20261010 ZJH 新品种名
    QString strOld;    // 20261010 ZJH 评审 I2：换之前的品种名（通知用）
    int nOld = -1;     // 20261010 ZJH 换之前的品种号
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁里核范围
        if (nIndex < 0 || nIndex >= m_def.lstProducts.size()) {  // 20261031 ZJH 品种号越界
            // 20261031 ZJH 原因：点名品种号与品种总数
            if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种号 %1 越界（共 %2 个品种）").arg(nIndex + 1).arg(m_def.lstProducts.size());
            return false;   // 20261010 ZJH 越界：不改
        }
        strName = m_def.lstProducts.at(nIndex);  // 20261031 ZJH 新品种名
        nOld = m_def.nProduct;                   // 20261031 ZJH 换之前的品种号
        strOld = m_def.productName();            // 20261031 ZJH 换之前的品种名
    }
    // 20261010 ZJH 换之前把当前品种的变量落一次盘（上一轮落盘失败过的改动不能因为换型丢掉）
    QString strSaveErr;   // 20261010 ZJH 落盘失败原因
    if (!m_vars.product().isEmpty() && !m_vars.save(&strSaveErr)) {  // 20261031 ZJH 已载入过品种才落盘，落盘失败只记日志
        QZ_LOGW("Assembly", QStringLiteral("%1 切品种前落盘失败：%2").arg(m_strStation, strSaveErr));   // i18n: skip（日志）
    }
    QString strWarn;   // 20261010 ZJH 读新品种的告警
    m_vars.load(strName, &strWarn);              // 20261031 ZJH 读新品种的引擎变量
    m_nSavedRevision.store(m_vars.revision());   // 20261010 ZJH 新品种刚读进来：与盘上一致
    if (!strWarn.isEmpty()) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(m_strStation, strWarn));   // i18n: skip（日志）
    // 20261012 ZJH Q7-T4（裁定 Q7-R6）：新品种的 EWMA 偏置不是在现在这份标定下学的 → 归零、记审计、立即落盘，告警进日志
    QStringList lstBias;   // 20261012 ZJH 归零的告警
    dropStaleBias(&lstBias);      // 20261031 ZJH 新品种的偏置不是这份标定下学的就归零
    dropStaleLocator(&lstBias);   // 20261027 ZJH A2 评审重要 7（告警同进日志）
    for (const QString& s : lstBias) QZ_LOGW("Assembly", QStringLiteral("%1：%2").arg(m_strStation, s));   // i18n: skip（日志）
    ProductChangedFn fn;   // 20261010 ZJH 评审 I2：品种出口（锁外调）
    {
        QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
        m_def.nProduct = nIndex;       // 20261010 ZJH 当前品种
        fn = m_fnProductChanged;       // 20261031 ZJH 锁里取品种出口，锁外调
    }
    // 20261010 ZJH 真换了才通知（同一个品种重选不算）：组合根据此写回方案、记审计
    if (fn && nOld != nIndex) fn(nIndex, strOld, strName, eSource);
    return true;   // 20261010 ZJH 成功
}

// 20261031 ZJH 设位置端口（借用，工位启动前设）
void AsmRuntime::setPositionPort(align::IPositionPort* pPort) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_pPort = pPort;               // 20261010 ZJH 借用
}

// 20261031 ZJH 取位置端口
align::IPositionPort* AsmRuntime::positionPort() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_pPort;                // 20261010 ZJH 返回
}

// 20261031 ZJH 设运动输出（运行时共同持有）
void AsmRuntime::setMotion(std::shared_ptr<IAsmMotion> pMotion) {
    QMutexLocker lock(&m_mutex);     // 20261010 ZJH 锁
    m_pMotion = std::move(pMotion);  // 20261010 ZJH 换上
}

// 20261031 ZJH 取运动输出的裸指针
IAsmMotion* AsmRuntime::motion() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    return m_pMotion.get();        // 20261010 ZJH 运行时持有它，返回裸指针给工步用（工步运行期间运行时不会被换掉）
}

// 20261031 ZJH 取这一轮攒着的追踪（没有就新建，攒满丢最旧的）；调用方持锁
AsmRuntime::Pending& AsmRuntime::pendingOf(quint64 nRunSeq) {
    auto it = m_mapPending.find(nRunSeq);   // 20261010 ZJH 找
    if (it != m_mapPending.end()) return it.value();   // 20261010 ZJH 已有
    // 20261010 ZJH 攒满了：丢最旧的（轮次号最小的那个）
    if (m_mapPending.size() >= kMaxPending) m_mapPending.erase(m_mapPending.begin());
    return m_mapPending[nRunSeq];   // 20261010 ZJH 新建
}

// 20261031 ZJH 动作节点调：记下这一轮的动作与来源，计算或全流程开跑时作废瞄准令牌
void AsmRuntime::noteAction(quint64 nRunSeq, AsmAction eAction, AsmSource eSource) {
    {
        QMutexLocker lock(&m_mutex);        // 20261010 ZJH 锁
        Pending& p = pendingOf(nRunSeq);    // 20261010 ZJH 这一轮
        p.eAction = eAction;                // 20261010 ZJH 动作
        p.eSource = eSource;                // 20261010 ZJH 来源
    }
    // 20261012 ZJH Q7 评审 A-I1：计算 / 全流程是一次新的瞄准——先作废上一次的令牌，这一轮成了（运动输出 / 闭环收敛）再记新的。
    // 引擎变量的锁不与运行时的锁嵌套；令牌本来就没有时不碰（关着的工位文件不动）
    if ((eAction == AsmAction::Compute || eAction == AsmAction::Full) && m_vars.snapshot().ewma.bAimValid) {
        m_vars.update([](AsmVarsData& d) {         // 20261031 ZJH 在引擎变量锁里改
            d.ewma.bAimValid = false;              // 20261012 ZJH 令牌作废
            d.ewma.poseAimBias = align::Pose();    // 20261012 ZJH 那一次扣的 B 也清掉
        });
    }
}

// 20261031 ZJH 这一轮的动作（没有记过返回 None）
AsmAction AsmRuntime::actionOf(quint64 nRunSeq) const {
    QMutexLocker lock(&m_mutex);                          // 20261012 ZJH 锁
    const auto it = m_mapPending.constFind(nRunSeq);      // 20261012 ZJH 这一轮攒着的
    return it == m_mapPending.cend() ? AsmAction::None : it->eAction;   // 20261012 ZJH 返回动作（没有 = None）
}

// 20261031 ZJH 节点开始钩子：在执行线程上登记生产轮次，记下节点开始时刻与开跑顺序
void AsmRuntime::noteNodeStart(quint64 nRunSeq, const QString& strNode) {
    const qint64 nNow = foundation::nowUs();   // 20261010 ZJH 锁外先取时刻（不把等锁算进开始时刻）
    // 20261010 ZJH 评审 C1：在执行线程上登记生产轮次（紧接着同一线程跑这个节点，工步据此认自己是运行器跑的）
    t_prodMark.nInstance = m_nInstance;
    t_prodMark.nRunSeq = nRunSeq;              // 20261031 ZJH 登记轮次
    t_prodMark.strNode = strNode;              // 20261031 ZJH 登记节点
    QMutexLocker lock(&m_mutex);               // 20261010 ZJH 锁
    Pending& p = pendingOf(nRunSeq);           // 20261010 ZJH 这一轮
    p.mapStartUs.insert(strNode, nNow);        // 20261010 ZJH 记下
    if (!p.lstStarted.contains(strNode)) p.lstStarted << strNode;   // 20261011 ZJH Q2a-T8 开跑顺序（卡片逐段亮起用）
    if (p.nFirstUs < 0 || nNow < p.nFirstUs) p.nFirstUs = nNow;   // 20261010 ZJH 本轮最早开跑的时刻
}

// 20261031 ZJH 最新一轮里已开跑的节点（卡片逐段亮起用）
QStringList AsmRuntime::liveNodes() const {
    QMutexLocker lock(&m_mutex);   // 20261011 ZJH 锁
    // 20261011 ZJH 最新一轮（轮次号最大）里已开跑的节点；一轮收尾（finishRun）时它从攒着的表里取走，自然就空了
    for (auto it = m_mapPending.cend(); it != m_mapPending.cbegin();) {
        --it;               // 20261031 ZJH 从末尾往前退一格（起点在最后一个之后，不能取值）
        if (!it.value().lstStarted.isEmpty()) return it.value().lstStarted;  // 20261031 ZJH 有开跑的节点就交回
    }
    return QStringList();   // 20261011 ZJH 没有在跑的轮次
}

// 20261031 ZJH 记一个子步，挂到这一轮这个节点下
void AsmRuntime::noteSub(quint64 nRunSeq, const QString& strNode, const AsmTraceSub& sub) {
    QMutexLocker lock(&m_mutex);              // 20261010 ZJH 锁
    pendingOf(nRunSeq).mapSubs[strNode].push_back(sub);   // 20261010 ZJH 挂到节点下
}

// 20261031 ZJH 一轮收尾：把攒着的整理成一条追踪进环，引擎变量改过就落盘
void AsmRuntime::finishRun(const vision::RunRecord& rec) {
    // 20261010 ZJH 评审 C1：这一轮收尾了（运行器在执行线程上调）：本线程登记的生产标记作废，之后同线程上不经钩子的调用认不上
    if (t_prodMark.nInstance == m_nInstance) t_prodMark = ProdMark();
    Pending p;          // 20261010 ZJH 这一轮攒下的（没有就是缺省：一个节点都没跑，例如等帧超时）
    QString strProduct;  // 20261010 ZJH 当前品种
    {
        QMutexLocker lock(&m_mutex);              // 20261010 ZJH 锁
        p = m_mapPending.take(rec.nRunSeq);       // 20261010 ZJH 取走（成条后不再留）
        m_mapRound.remove(rec.nRunSeq);           // 20261011 ZJH Q2a-T3 本轮上下文用完即清
        strProduct = m_def.productName();         // 20261031 ZJH 当前品种名
    }
    AsmTraceEntry e;                              // 20261010 ZJH 这一条
    e.nRunSeq = rec.nRunSeq;                      // 20261031 ZJH 轮次
    e.eAction = p.eAction;                        // 20261031 ZJH 动作
    e.eSource = p.eSource;                        // 20261031 ZJH 来源
    e.strProduct = strProduct;                    // 20261031 ZJH 品种
    e.nPartNo = rec.nPartNo;                      // 20261031 ZJH 件号
    e.nWallMs = rec.nWallMs;                      // 20261031 ZJH 墙钟时刻
    e.nTotalUs = rec.report.nTotalUs;             // 20261031 ZJH 总耗时
    e.bOk = rec.bOk;  // 20261031 ZJH 成没成
    e.bHasFrame = rec.bHasFrame;                  // 20261031 ZJH 有没有等到帧
    e.bAborted = rec.report.bAborted;             // 20261031 ZJH 被中止没有
    // 20261010 ZJH 节点：报告里的顺序就是执行顺序；开始偏移 = 自己的开始 − 本轮最早开跑
    for (const vision::NodeReport& nr : rec.report.nodes) {
        AsmTraceNode n;                     // 20261010 ZJH 一个节点
        n.strNode = nr.strName;             // 20261031 ZJH 节点名
        n.nUs = nr.nUs;                     // 20261031 ZJH 耗时
        n.status = nr.status;               // 20261031 ZJH 状态
        n.skip = nr.skipReason;             // 20261031 ZJH 跳过原因
        n.strErr = nr.strErr;               // 20261031 ZJH 出错原因
        const auto itStart = p.mapStartUs.constFind(nr.strName);   // 20261010 ZJH 开始时刻
        if (itStart != p.mapStartUs.cend() && p.nFirstUs >= 0) n.nStartUs = itStart.value() - p.nFirstUs;  // 20261031 ZJH 有开始时刻且本轮有起点：算偏移
        // 20261010 ZJH 子步：绝对时刻换成偏移（本轮没有任何节点开跑的记录时原样留着）
        for (AsmTraceSub sub : p.mapSubs.value(nr.strName)) {
            if (p.nFirstUs >= 0) sub.nStartUs -= p.nFirstUs;  // 20261031 ZJH 本轮有起点：子步时刻换成偏移
            n.vecSub.push_back(sub);  // 20261031 ZJH 收下子步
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
    if (m_bPersist.load() && nRev != m_nSavedRevision.load()) {  // 20261031 ZJH 允许落盘且改过
        QString strErr;   // 20261010 ZJH 落盘失败只记日志（数据在内存里，下一轮再试）
        if (m_vars.save(&strErr)) m_nSavedRevision.store(nRev);  // 20261031 ZJH 落成就记下与盘上一致
        else QZ_LOGW("Assembly", QStringLiteral("%1 引擎变量落盘失败：%2").arg(m_strStation, strErr));   // i18n: skip（日志）
    }
}

// 20261031 ZJH 标定指纹：各拍照位置那份标定的数值拼起来取哈希，换了一份必不同
QString AsmRuntime::calibFingerprint() const {
    const AssemblyDef d = def();   // 20261012 ZJH 定义（拷贝）
    QStringList lst;               // 20261012 ZJH 每个拍照位置一行
    bool bAny = false;             // 20261012 ZJH 有没有一份标定
    // 20261012 ZJH 数值按 17 位有效数字写（同一份标定逐位相同，换了一份必不同）
    auto num = [](double dValue) { return QString::number(dValue, 'g', 17); };
    for (const AsmPosition& pos : d.vecPositions) {   // 20261012 ZJH 逐个拍照位置看它那台相机、那个用途的标定
        if (pos.eRole == AsmRole::Calib) continue;     // 20261012 ZJH Q9b-T2 标定点不单独存标定：增删它不算标定换了（EWMA 不作废）
        // 20261013 ZJH Q9c 评审 A-M2：料不进计算段，与 B 无关（加拾取段、重标料盘相机不作废 B）；料与目标 / 对象共用的相机已由它们那一行算进
        if (pos.eRole == AsmRole::Part) continue;
        align::CalibInfo info;                         // 20261012 ZJH 这一份标定
        AsmCalibExtra ex;                              // 20261012 ZJH 附带（标定时刻）
        // 20261014 ZJH Q10b-T3 按这个位置的安装方式取（不传则随动位置永远「没有」，重标随动相机指纹不变、EWMA 不作废）
        const bool bHave = m_calib.calibFor(pos.strCamera, pos.eRole, &info, pos.eMount);
        m_calib.extraFor(pos.strCamera, pos.eRole, &ex);  // 20261031 ZJH 附带信息（标定时刻）
        QStringList lstNum;                            // 20261012 ZJH 标定数值：H、B、m、Q、φ、求精增量、有效
        if (bHave) {  // 20261031 ZJH 有这份标定
            bAny = true;  // 20261031 ZJH 至少有一份
            for (double dH : info.h.arrH) lstNum << num(dH);  // 20261031 ZJH H 的九个数
            // 20261031 ZJH B、m、Q、φ、求精增量、有效
            lstNum << num(info.vBenchPlatform.dX) << num(info.vBenchPlatform.dY) << num(info.vBenchImage.dX) << num(info.vBenchImage.dY)
                   << num(info.axisBench.dX) << num(info.axisBench.dY) << num(info.axisBench.dD) << num(info.dImageToPlatformDeg)
                   << num(info.vRefineOffset.dX) << num(info.vRefineOffset.dY) << QString::number(info.bValid ? 1 : 0);
        }
        // 20261012 ZJH 点号 | 用途 | 相机 | 有没有 | 时刻 | 数值（位置改名不算换了；点号、相机、用途变了算）
        lst << QStringLiteral("%1|%2|%3|%4|%5|%6").arg(pos.nPoint).arg(static_cast<int>(pos.eRole)).arg(pos.strCamera).arg(bHave ? 1 : 0)   // i18n: skip（指纹）
                   .arg(ex.nTsMs).arg(lstNum.join(QLatin1Char(',')));
    }
    if (!bAny) return QString();   // 20261012 ZJH 一份标定都没有：先不判（返回空）
    lst.sort();                    // 20261012 ZJH 与位置表的先后无关
    // 20261031 ZJH 拼起来取 SHA-1
    const QByteArray arrHash = QCryptographicHash::hash(lst.join(QLatin1Char('\n')).toUtf8(), QCryptographicHash::Sha1);
    return QString::fromLatin1(arrHash.toHex().left(16));   // 20261012 ZJH 返回 16 位十六进制指纹
}

// 20261031 ZJH 手动清 EWMA 偏置：先认品种，锁里清零，记审计并立即落盘
bool AsmRuntime::clearBias(const QString& strProduct, QString* pErr) {
    // 20261013 ZJH Q9c 评审 B-M2：先认品种再看有没有可清的——原来先看此刻那份：PLC 刚换成一个没学过的品种时直接回「清了」，
    // 界面上那个品种的偏置原样留着（下面锁里还会再认一次：两步之间又换了也拒）
    if (m_vars.product() != strProduct) {
        // 20261031 ZJH 原因：品种对不上，两个名字都说
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种刚换了（界面上是「%1」，现在是「%2」），没有清零：看一眼再清").arg(strProduct, m_vars.product());
        return false;   // 20261013 ZJH 拒：品种对不上
    }
    if (!asmEwmaLearned(m_vars.snapshot().ewma)) return true;   // 20261012 ZJH 没学过：没什么可清（不记不落、不加改动计数）
    AsmEwmaState old;   // 20261012 ZJH 清零前（审计用）
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261012 ZJH 归零时刻
    // 20261012 ZJH 认品种、读、清在同一把锁里：PLC 线程刚换了品种就拒（界面上看的是旧品种）；工位线程这时正在复检更新，审计记的也就是清掉的那一份
    const bool bSame = m_vars.updateForProduct(strProduct, [&old, nNowMs](AsmVarsData& d) {
        old = d.ewma;  // 20261031 ZJH 留一份清零前的
        if (asmEwmaLearned(d.ewma)) d.ewma = asmEwmaResetState(AsmEwmaReset::Manual, nNowMs);   // 20261012 ZJH 整段归零、留手动清零的说明
    });
    if (!bSame) {       // 20261031 ZJH 两步之间品种换了
        // 20261031 ZJH 原因：品种对不上，两个名字都说
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种刚换了（界面上是「%1」，现在是「%2」），没有清零：看一眼再清").arg(strProduct, m_vars.product());
        return false;   // 20261012 ZJH 拒：品种对不上
    }
    if (!asmEwmaLearned(old)) return true;   // 20261012 ZJH 两步之间别处已经清了：没什么可记
    asmEwmaAuditReset(m_strStation, strProduct, old, QStringLiteral("清零"));   // i18n: skip（审计）
    // 20261012 ZJH 立即落盘（同改补偿量：调机时清了就要留下）；落盘失败改动保留，说明交回
    QString strSaveErr;
    if (!m_vars.save(&strSaveErr)) {  // 20261031 ZJH 落盘失败
        // 20261031 ZJH 原因：已清零但落盘失败
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "EWMA 偏置已清零，但落盘失败（%1）：下一轮收尾再落").arg(strSaveErr);
        return false;                 // 20261031 ZJH 内存里已清，交回假让界面提示
    }
    return true;   // 20261012 ZJH 成功
}

// 20261031 ZJH 当前品种的偏置不是在这份标定下学的就归零，记审计、立即落盘
void AsmRuntime::dropStaleBias(QStringList* pWarnings) {
    const AsmEwmaState cur = m_vars.snapshot().ewma;   // 20261012 ZJH 刚读进来的那份
    if (!asmEwmaLearned(cur)) return;                   // 20261012 ZJH 没学过：没什么可作废
    // 20261012 ZJH 对得上 = 就是在现在这份标定、这张位置表下学的，留着。对不上（之后又标过、标定换回了旧的、局部换了一台的、
    // 拍照位置增删了）一律作废——只比「是不是同一份」，不比先后（Q7 评审 A-I3）
    const QString strKey = calibFingerprint();          // 20261012 ZJH 现在的指纹
    // 20261012 ZJH 这个工位的位置一份标定都没有（还没标、或标定文件读坏了）：先不判——计算本身报没有标定、B 扣不上；
    // 文件修好换回来时 B 还能接着用；重新标定时存标定那一步会清当前品种
    if (strKey.isEmpty()) return;
    if (cur.strCalibKey == strKey) return;                       // 20261031 ZJH 指纹对得上：留着
    AsmEwmaState old;   // 20261012 ZJH 作废前（审计用，锁里取）
    const qint64 nNowMs = QDateTime::currentMSecsSinceEpoch();   // 20261012 ZJH 归零时刻
    m_vars.update([&old, nNowMs](AsmVarsData& d) {               // 20261031 ZJH 锁里改引擎变量
        old = d.ewma;   // 20261031 ZJH 留一份作废前的
        d.ewma = asmEwmaResetState(AsmEwmaReset::CalibChanged, nNowMs);   // 20261012 ZJH 整段归零、留「标定或拍照位置换了」的说明
    });
    // 20261012 ZJH Q7 评审 B-Q2：自动归零记在「系统」头上（切品种可能在 PLC 线程上，开机时还没人登录）
    asmEwmaAuditReset(m_strStation, m_vars.product(), old, QStringLiteral("清零（标定或拍照位置换了）"), QStringLiteral("系统（标定已换）"));   // i18n: skip（审计）
    if (pWarnings) {  // 20261031 ZJH 调用方要告警才写
        // 20261031 ZJH 告警：点名品种、作废前的 B 与件数
        *pWarnings << QCoreApplication::translate("AsmRuntime", "品种「%1」的 EWMA 偏置不是在现在这份标定下学的（B = %2，%3 件），已归零、重新学")
                          .arg(m_vars.product(), asmEwmaBiasText(old.poseBias))
                          .arg(old.nUpdates);
    }
    QString strErr;   // 20261012 ZJH 落盘失败的原因
    const quint64 nRev = m_vars.revision();   // 20261012 ZJH Q7 评审 A-M3：落盘前先取改动计数（落盘期间别处的改动不会被误记成已落盘）
    if (m_vars.save(&strErr)) {         // 20261031 ZJH 落盘成
        m_nSavedRevision.store(nRev);   // 20261012 ZJH 落了：与盘上一致（到取计数那一刻为止）
    } else if (pWarnings) {             // 20261031 ZJH 落盘失败且调用方要告警
        // 20261031 ZJH 告警：归零后落盘失败
        *pWarnings << QCoreApplication::translate("AsmRuntime", "EWMA 偏置归零后落盘失败（%1）：一轮收尾再落").arg(strErr);
    }
}

namespace {
// 20261027 ZJH A2 评审重要 7：在 v 里作废与 d 的定位方式对不上的上一拍、删掉对不上的基准；交回动过的位置名（上一拍 / 基准各一份）
bool dropStaleLocatorIn(AsmVarsData& v, const AssemblyDef& d, QStringList* pShots, QStringList* pRefs) {
    bool bChanged = false;   // 20261027 ZJH 动过
    // 20261027 ZJH 一种用途的 Mark 表：有效、对得上位置、定位方式不同 → 作废（位姿照留，同「用过了」）
    auto fnMarks = [&](QMap<int, AsmMark>& map, AsmRole eRole) {
        for (auto it = map.begin(); it != map.end(); ++it) {         // 20261031 ZJH 逐个 Mark
            const AsmPosition* pPos = d.position(eRole, it.key());   // 20261027 ZJH 对象这一侧也认目标+对象
            if (!pPos || !it->bValid || it->strLocator == pPos->strLocator) continue;  // 20261031 ZJH 没有对应位置、无效或方式没变：跳过
            it->bValid = false;  // 20261031 ZJH 定位方式换了：作废这一拍
            if (pShots) *pShots << pPos->strName;                    // 20261031 ZJH 调用方要名字才记
            bChanged = true;     // 20261031 ZJH 动过
        }
    };
    fnMarks(v.mapTargets, AsmRole::Target);  // 20261031 ZJH 目标 Mark
    fnMarks(v.mapObjects, AsmRole::Object);  // 20261031 ZJH 对象 Mark
    // 20261027 ZJH 计划 A2「换定位方式后上一轮结果作废」：作废了上一拍，最近一次的输出与复检残差是拿它算的，一并作废（看板显示「没算过」）
    if (bChanged) {
        v.bHasOutput = false;                // 20261031 ZJH 最近一次输出作废
        v.bHasResidual = false;              // 20261031 ZJH 最近一次复检残差作废
    }
    for (auto it = v.mapRefs.begin(); it != v.mapRefs.end();) {  // 20261031 ZJH 逐个基准看（边遍历边删）
        const AsmPosition* pPos = nullptr;   // 20261027 ZJH 基准按位置工位名存
        for (const AsmPosition& p : d.vecPositions) {            // 20261031 ZJH 按位置工位名找位置
            if (p.strStation == it.key()) {                      // 20261031 ZJH 找到了
                pPos = &p;                   // 20261031 ZJH 记下
                break;
            }
        }
        if (pPos && it->strLocator != pPos->strLocator) {  // 20261031 ZJH 位置在、定位方式变了
            if (pRefs) *pRefs << pPos->strName;            // 20261031 ZJH 调用方要名字才记
            it = v.mapRefs.erase(it);                      // 20261031 ZJH 删掉这个基准，迭代器移到下一个
            bChanged = true;  // 20261031 ZJH 动过
        } else {    // 20261031 ZJH 对得上或位置已删
            ++it;   // 20261027 ZJH 对得上 / 位置删了（删了的不动，同 P2-g）
        }
    }
    return bChanged;  // 20261031 ZJH 交回动没动过
}
}   // namespace

// 20261031 ZJH 定位方式换了的位置：作废上一拍、删掉基准，告警并立即落盘
void AsmRuntime::dropStaleLocator(QStringList* pWarnings) {
    const AssemblyDef d = def();   // 20261027 ZJH 此刻的定义（拷贝）
    AsmVarsData snap = m_vars.snapshot();  // 20261031 ZJH 引擎变量快照
    if (!dropStaleLocatorIn(snap, d, nullptr, nullptr)) return;   // 20261027 ZJH 都对得上：不动（不涨改动计数）
    QStringList lstShots, lstRefs;   // 20261027 ZJH 作废了上一拍的位置、删了基准的位置
    m_vars.update([&](AsmVarsData& v) { dropStaleLocatorIn(v, d, &lstShots, &lstRefs); });  // 20261031 ZJH 锁里真改一遍，收集名字
    if (pWarnings) {                 // 20261031 ZJH 调用方要告警才写
        if (!lstShots.isEmpty()) {   // 20261031 ZJH 有作废的上一拍
            // 20261031 ZJH 告警：点名哪些位置要重拍
            *pWarnings << QCoreApplication::translate("AsmRuntime", "品种「%1」：%2 的定位方式换过，上一拍作废（要重拍）").arg(m_vars.product(), lstShots.join(QStringLiteral("、")));
        }
        if (!lstRefs.isEmpty()) {    // 20261031 ZJH 有删掉的基准
            // 20261031 ZJH 告警：点名哪些位置要重设基准
            *pWarnings << QCoreApplication::translate("AsmRuntime", "品种「%1」：%2 的定位方式换过，基准删掉（要重设）").arg(m_vars.product(), lstRefs.join(QStringLiteral("、")));
        }
    }
    QString strErr;   // 20261027 ZJH 落盘失败的原因（同 dropStaleBias）
    const quint64 nRev = m_vars.revision();  // 20261031 ZJH 落盘前先取改动计数
    if (m_vars.save(&strErr)) {              // 20261031 ZJH 落盘成
        m_nSavedRevision.store(nRev);        // 20261031 ZJH 记下与盘上一致
    } else if (pWarnings) {                  // 20261031 ZJH 落盘失败且调用方要告警
        // 20261031 ZJH 告警：作废后落盘失败
        *pWarnings << QCoreApplication::translate("AsmRuntime", "定位方式换过的作废落盘失败（%1）：一轮收尾再落").arg(strErr);
    }
}

// 20261031 ZJH 设一轮收尾时要不要落盘
void AsmRuntime::setPersist(bool bOn) {
    m_bPersist.store(bOn);   // 20261010 ZJH 落不落盘
}

// 20261031 ZJH 整份换一个节点的参数镜像
void AsmRuntime::setNodeParams(const QString& strNode, const abi::ParamSet& params) {
    QMutexLocker lock(&m_mutex);              // 20261011 ZJH 锁
    m_mapNodeParams.insert(strNode, params);  // 20261011 ZJH 整份换
}

// 20261031 ZJH 改参数镜像里的一个键
void AsmRuntime::setNodeParam(const QString& strNode, const QString& strKey, const QVariant& value) {
    QMutexLocker lock(&m_mutex);              // 20261011 ZJH 锁
    m_mapNodeParams[strNode].set(strKey, value);   // 20261011 ZJH 一键（节点没有就建一份）
}

// 20261031 ZJH 取一个节点的参数镜像
abi::ParamSet AsmRuntime::nodeParams(const QString& strNode) const {
    QMutexLocker lock(&m_mutex);               // 20261011 ZJH 锁
    return m_mapNodeParams.value(strNode);     // 20261011 ZJH 拷贝（没有 = 空）
}

// 20261031 ZJH 取一轮的本轮上下文
AsmRound AsmRuntime::round(quint64 nRunSeq) const {
    QMutexLocker lock(&m_mutex);          // 20261011 ZJH 锁
    return m_mapRound.value(nRunSeq);     // 20261011 ZJH 拷贝（没有 = 全空）
}

// 20261031 ZJH 改一轮的本轮上下文（最多留 8 轮）
void AsmRuntime::updateRound(quint64 nRunSeq, const std::function<void(AsmRound&)>& fn) {
    QMutexLocker lock(&m_mutex);                                 // 20261011 ZJH 锁
    // 20261011 ZJH 最多留 8 轮（同追踪的口径）：没收尾的轮次（超时、被拒）不让它越攒越多，先丢最旧的
    if (!m_mapRound.contains(nRunSeq) && m_mapRound.size() >= kMaxPending) m_mapRound.erase(m_mapRound.begin());
    if (fn) fn(m_mapRound[nRunSeq]);                             // 20261011 ZJH 改这一轮
}

// 20261031 ZJH 交一份胶囊（每节点留最近一份）
void AsmRuntime::noteCapsule(const AsmCapsule& cap) {
    QMutexLocker lock(&m_mutex);              // 20261011 ZJH 锁
    m_mapCapsules.insert(cap.strNode, cap);   // 20261011 ZJH 每节点留最近一份（同名覆盖）
}

// 20261031 ZJH 取一个节点最近一份胶囊，没有返回假
bool AsmRuntime::capsule(const QString& strNode, AsmCapsule* pOut) const {
    QMutexLocker lock(&m_mutex);                          // 20261011 ZJH 锁
    const auto it = m_mapCapsules.constFind(strNode);     // 20261011 ZJH 找
    if (it == m_mapCapsules.cend()) return false;         // 20261011 ZJH 没跑过
    if (pOut) *pOut = it.value();                         // 20261011 ZJH 拷出
    return true;                                          // 20261011 ZJH 有
}

// 20261031 ZJH 料位置用的那几份标定的指纹（拼数值取哈希）
QString AsmRuntime::partFingerprint() const {
    const AssemblyDef d = def();   // 20261013 ZJH 定义（拷贝）
    QStringList lst;               // 20261013 ZJH 每个料位置一行
    // 20261013 ZJH 数值按 17 位有效数字写（同一份标定逐位相同，换了一份必不同；同 calibFingerprint）
    auto num = [](double dValue) { return QString::number(dValue, 'g', 17); };
    for (const AsmPosition& pos : d.vecPositions) {        // 20261031 ZJH 逐个拍照位置
        if (pos.eRole != AsmRole::Part) continue;          // 20261013 ZJH 只看料
        const AsmRole eUse = asmCalibRoleOf(d, pos);        // 20261013 ZJH 料读的那份（有对象位置的相机读对象那份，否则目标那份）
        align::CalibInfo info;                              // 20261013 ZJH 那一份标定
        AsmCalibExtra ex;                                   // 20261013 ZJH 附带（标定时刻）
        const bool bHave = m_calib.calibFor(pos.strCamera, eUse, &info, pos.eMount);   // 20261014 ZJH Q10b-T3 按这个位置的安装方式取
        m_calib.extraFor(pos.strCamera, eUse, &ex);         // 20261031 ZJH 附带信息（标定时刻）
        QStringList lstNum;                                 // 20261013 ZJH 标定数值：H、B、m、Q、φ、求精增量、有效
        if (bHave) {  // 20261031 ZJH 有这份标定
            for (double dH : info.h.arrH) lstNum << num(dH);  // 20261031 ZJH H 的九个数
            // 20261031 ZJH B、m、Q、φ、求精增量、有效
            lstNum << num(info.vBenchPlatform.dX) << num(info.vBenchPlatform.dY) << num(info.vBenchImage.dX) << num(info.vBenchImage.dY)
                   << num(info.axisBench.dX) << num(info.axisBench.dY) << num(info.axisBench.dD) << num(info.dImageToPlatformDeg)
                   << num(info.vRefineOffset.dX) << num(info.vRefineOffset.dY) << QString::number(info.bValid ? 1 : 0);
        }
        // 20261013 ZJH Mark 序号 | 读的用途 | 相机 | 有没有 | 时刻 | 数值（位置改名不算换了；序号、相机、标定变了算）
        lst << QStringLiteral("%1|%2|%3|%4|%5|%6").arg(pos.nPoint).arg(static_cast<int>(eUse)).arg(pos.strCamera).arg(bHave ? 1 : 0)   // i18n: skip（指纹）
                   .arg(ex.nTsMs).arg(lstNum.join(QLatin1Char(',')));
    }
    if (lst.isEmpty()) return QString();   // 20261013 ZJH 没有料位置
    lst.sort();                            // 20261013 ZJH 与位置表的先后无关
    // 20261031 ZJH 拼起来取 SHA-1
    const QByteArray arrHash = QCryptographicHash::hash(lst.join(QLatin1Char('\n')).toUtf8(), QCryptographicHash::Sha1);
    return QString::fromLatin1(arrHash.toHex().left(16));   // 20261013 ZJH 返回 16 位十六进制指纹
}

// 20261031 ZJH 记抓取位：核有拾取段与位姿有限，锁里写引擎变量，落盘并记审计
bool AsmRuntime::recordGrip(const align::Axis3& axis, QString* pErr, AsmErr* pCode) {
    // 20261013 ZJH Q9c 评审 A-M5：没有拾取段不记（原来照记，引擎变量多出一个 pick 键，开拾取段之后用上很早以前记的位）
    if (!def().hasPick()) {
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "这个工位没生成拾取段：不记抓取位");  // 20261031 ZJH 原因：没有拾取段
        if (pCode) *pCode = AsmErr::SectionAbsent;  // 20261031 ZJH 原因码：段不在
        return false;  // 20261031 ZJH 不记
    }
    if (!std::isfinite(axis.dX) || !std::isfinite(axis.dY) || !std::isfinite(axis.dD)) {  // 20261031 ZJH 位姿不是有限数
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "读到的位姿不是有限数：不记");     // 20261031 ZJH 原因：不是有限数
        if (pCode) *pCode = AsmErr::Config;  // 20261031 ZJH 原因码：配置
        return false;                        // 20261031 ZJH 不记
    }
    QString strBefore;   // 20261013 ZJH 改前（审计用）
    m_vars.update([&](AsmVarsData& d) {                      // 20261031 ZJH 在引擎变量锁里改
        strBefore = d.pick.bHasGrip ? QStringLiteral("(%1,%2,%3)").arg(d.pick.axisGrip.dX, 0, 'f', 3).arg(d.pick.axisGrip.dY, 0, 'f', 3).arg(d.pick.axisGrip.dD, 0, 'f', 3)   // i18n: skip（审计）
                                    : QStringLiteral("无");   // i18n: skip（审计照旧中文）
        d.pick.bHasGrip = true;  // 20261031 ZJH 有抓取位了
        d.pick.axisGrip = axis;  // 20261031 ZJH 记下位姿
        d.pick.nGripMs = QDateTime::currentMSecsSinceEpoch();  // 20261031 ZJH 记下时刻
    });
    QString strSaveErr;   // 20261013 ZJH 落盘失败只记日志（内存里已经记下，示教照样能用；同补偿量）
    if (!m_vars.save(&strSaveErr)) QZ_LOGW("Assembly", QStringLiteral("记抓取位落盘失败：%1").arg(strSaveErr));   // i18n: skip（日志）
    // 20261031 ZJH 记审计：改前与改后的抓取位
    foundation::Audit::record(QStringLiteral("记抓取位/%1/%2").arg(m_strStation, m_vars.product()), strBefore,
                              QStringLiteral("(%1,%2,%3)").arg(axis.dX, 0, 'f', 3).arg(axis.dY, 0, 'f', 3).arg(axis.dD, 0, 'f', 3));   // i18n: skip（审计照旧中文）
    return true;  // 20261031 ZJH 记成
}

// 20261031 ZJH 设一个目标加对象位置的基准：核位置与位姿，锁里认品种写入，有变化才落盘记审计
bool AsmRuntime::setReference(const QString& strProduct, const QString& strPosition, const align::Pose& pose, QString* pErr) {
    const AssemblyDef d = def();   // 20261026 ZJH 定义（拷贝）
    const AsmPosition* pPos = d.positionNamed(strPosition);  // 20261031 ZJH 按名字找位置
    if (!pPos || pPos->eRole != AsmRole::TargetRef) {   // 20261026 ZJH 只有目标+对象有基准
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "「%1」不是目标+对象位置：没有基准").arg(strPosition);  // 20261031 ZJH 原因：不是目标加对象位置
        return false;  // 20261031 ZJH 不设
    }
    if (!std::isfinite(pose.dX) || !std::isfinite(pose.dY) || !std::isfinite(pose.dDeg)) {                   // 20261031 ZJH 基准不是有限数
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "基准不是有限数：不设");  // 20261031 ZJH 原因：不是有限数
        return false;    // 20261031 ZJH 不设
    }
    QString strBefore;   // 20261026 ZJH 改前（审计用）
    auto text = [](double dX, double dY, double dDeg) { return QStringLiteral("(%1,%2,%3)").arg(dX, 0, 'f', 3).arg(dY, 0, 'f', 3).arg(dDeg, 0, 'f', 3); };   // i18n: skip（审计）
    // 20261027 ZJH 评审重要 1：按位置工位名存、记这一刻的相机
    const AsmRefPose ref{pose.dX, pose.dY, pose.dDeg, pPos->strCamera, pPos->strLocator};   // 20261027 ZJH A2-a2b 记定位方式
    bool bUnchanged = false;   // 20261027 ZJH 评审次要 7：与原来一模一样
    // 20261031 ZJH 认品种与写在同一把锁里
    const bool bSame = m_vars.updateForProduct(strProduct, [&](AsmVarsData& v) {
        const auto it = v.mapRefs.constFind(pPos->strStation);  // 20261031 ZJH 这个位置原来的基准
        strBefore = it != v.mapRefs.cend() ? text(it->dX, it->dY, it->dDeg) : QStringLiteral("无");   // i18n: skip（审计照旧中文）
        // 20261031 ZJH 与原来逐项相同就算没变
        bUnchanged = it != v.mapRefs.cend() && it->dX == ref.dX && it->dY == ref.dY && it->dDeg == ref.dDeg && it->strCamera == ref.strCamera
                     && it->strLocator == ref.strLocator;
        v.mapRefs.insert(pPos->strStation, ref);  // 20261031 ZJH 写入（同名覆盖）
    });
    if (!bSame) {  // 20261031 ZJH 品种对不上
        // 20261031 ZJH 原因：品种对不上，两个名字都说
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种刚换了（界面上是「%1」，现在是「%2」），没有设：看一眼再设").arg(strProduct, m_vars.product());
        return false;              // 20261031 ZJH 不设
    }
    if (bUnchanged) return true;   // 20261027 ZJH 没变：不落盘、不记审计（同清示教槽）
    QString strSaveErr;   // 20261026 ZJH 落盘失败只记日志（内存里已经设上，同补偿量）
    if (!m_vars.save(&strSaveErr)) QZ_LOGW("Assembly", QStringLiteral("设基准落盘失败：%1").arg(strSaveErr));   // i18n: skip（日志）
    foundation::Audit::record(QStringLiteral("设基准/%1/%2/%3").arg(m_strStation, strProduct, strPosition), strBefore, text(pose.dX, pose.dY, pose.dDeg));   // i18n: skip（审计照旧中文）
    return true;   // 20261026 ZJH 设上了
}

// 20261031 ZJH 清一个示教槽：锁里认品种再清，本来有才落盘记审计
bool AsmRuntime::clearPickSlot(const QString& strProduct, int nSlot, QString* pErr) {
    if (nSlot < 0 || nSlot >= kAsmPickSlots) {  // 20261031 ZJH 槽号越界
        // 20261031 ZJH 原因：点名槽号与范围
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "示教槽 %1 越界（0–%2）").arg(nSlot).arg(kAsmPickSlots - 1);
        return false;    // 20261031 ZJH 不清
    }
    bool bHad = false;   // 20261013 ZJH 那一槽本来有示教
    // 20261013 ZJH Q9c-T6 认品种与清在同一把锁里：界面上看的是旧品种时拒（清掉的会是新品种那一槽）
    const bool bSame = m_vars.updateForProduct(strProduct, [&](AsmVarsData& d) {
        bHad = d.pick.vecSlots.value(nSlot).bValid;  // 20261031 ZJH 那一槽清之前有没有示教
        if (nSlot < d.pick.vecSlots.size()) d.pick.vecSlots[nSlot] = AsmPickTeach{};  // 20261031 ZJH 槽在表里才清成空
    });
    if (!bSame) {       // 20261031 ZJH 品种对不上
        // 20261031 ZJH 原因：品种对不上，两个名字都说
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种刚换了（界面上是「%1」，现在是「%2」），没有清：看一眼再清").arg(strProduct, m_vars.product());
        return false;   // 20261013 ZJH 拒：品种对不上
    }
    if (!bHad) return true;   // 20261013 ZJH 本来就空：不落盘、不记审计
    QString strSaveErr;       // 20261031 ZJH 落盘失败的原因
    if (!m_vars.save(&strSaveErr)) QZ_LOGW("Assembly", QStringLiteral("清示教槽落盘失败：%1").arg(strSaveErr));   // i18n: skip（日志）
    // 20261031 ZJH 记审计：哪个工位、哪个品种、哪一槽清掉
    foundation::Audit::record(QStringLiteral("拾取示教/%1/%2").arg(m_strStation, m_vars.product()), QStringLiteral("槽%1").arg(nSlot),
                              QStringLiteral("清掉"));   // i18n: skip（审计照旧中文）
    return true;  // 20261031 ZJH 清成
}

// 20261031 ZJH 改一个补偿量：核行、轴、值，锁里认品种再改，记审计并立即落盘
bool AsmRuntime::setOffset(const QString& strProduct, int nRow, int nAxis, double dValue, QString* pErr) {
    // 20261011 ZJH 行：组 0–24 / 基础补偿 / 目标补偿；目标补偿只有 X / Y（平台坐标系平移，角度不用）
    const bool bGroup = nRow >= 0 && nRow < kAsmOffsetGroups;   // 20261011 ZJH 是不是一个补偿组
    if (!bGroup && nRow != kAsmOffsetRowBase && nRow != kAsmOffsetRowTarget) {  // 20261031 ZJH 既不是补偿组也不是基础或目标补偿
        // 20261031 ZJH 原因：点名补偿行与范围
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "补偿行 %1 越界（组 0–%2、基础、目标）").arg(nRow).arg(kAsmOffsetGroups - 1);
        return false;  // 20261031 ZJH 不改
    }
    if (nAxis < 0 || nAxis > 2 || (nRow == kAsmOffsetRowTarget && nAxis == 2)) {  // 20261031 ZJH 轴越界，或目标补偿改 D
        // 20261031 ZJH 原因：点名轴
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "补偿轴 %1 不对（X / Y / D；目标补偿只有 X / Y）").arg(nAxis);
        return false;  // 20261031 ZJH 不改
    }
    if (!std::isfinite(dValue)) {  // 20261031 ZJH 值不是有限数
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "补偿量必须是有限数");  // 20261031 ZJH 原因：要有限数
        return false;    // 20261031 ZJH 不改
    }
    double dOld = 0.0;   // 20261011 ZJH 改前（审计用）
    // 20261029 ZJH 审核 A3-2：认品种与改在同一把锁里（同 clearBias / clearPickSlot / setReference）——PLC 刚换了品种、界面上看的还是旧品种时拒。
    // 原来用 update 不认品种：改动写进新品种的补偿表、立即落盘、审计也记在新品种名下，那个品种之后的对位整体偏
    const bool bSame = m_vars.updateForProduct(strProduct, [&](AsmVarsData& d) {
        // 20261011 ZJH 取要改的那一份（组号越界前面已拒；旧文件只有几组时补足到 25 组）
        if (d.vecOffsetGroups.size() < kAsmOffsetGroups) d.vecOffsetGroups.resize(kAsmOffsetGroups);
        // 20261031 ZJH 选出要改的那一份：补偿组、基础补偿或目标补偿
        align::OffsetEntry& e = bGroup ? d.vecOffsetGroups[nRow] : (nRow == kAsmOffsetRowBase ? d.baseOffset : d.targetOffset);
        double& dRef = nAxis == 0 ? e.dX : (nAxis == 1 ? e.dY : e.dD);   // 20261011 ZJH 那一个轴
        dOld = dRef;  // 20261031 ZJH 记下改前
        dRef = dValue;  // 20261031 ZJH 写入新值
    });
    if (!bSame) {   // 20261029 ZJH 品种对不上：一点不改、不落盘、不记审计
        // 20261031 ZJH 原因：品种对不上，两个名字都说
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "品种刚换了（界面上是「%1」，现在是「%2」），没有改：看一眼再改").arg(strProduct, m_vars.product());
        return false;   // 20261029 ZJH 拒：品种对不上
    }
    // 20261011 ZJH 记审计（照旧中文）：哪一行哪一轴、改前 → 改后
    const QString strRow = bGroup ? QStringLiteral("组%1").arg(nRow) : (nRow == kAsmOffsetRowBase ? QStringLiteral("基础补偿") : QStringLiteral("目标补偿"));   // i18n: skip（审计）
    const QString strAxis = nAxis == 0 ? QStringLiteral("X") : (nAxis == 1 ? QStringLiteral("Y") : QStringLiteral("D"));   // i18n: skip（审计）
    // 20261029 ZJH 审核 A3-2：审计记改的那个品种（锁里核过的 strProduct；原来取此刻的 m_vars.product()，两步之间换了会记错）
    foundation::Audit::record(QStringLiteral("补偿量 %1/%2/%3.%4").arg(m_strStation, strProduct, strRow, strAxis),   // i18n: skip（审计）
                              QString::number(dOld, 'g', 12), QString::number(dValue, 'g', 12));
    // 20261011 ZJH 立即落盘（不等一轮收尾：调机时改了就要留下）；落盘失败改动保留，说明交回
    QString strSaveErr;
    if (!m_vars.save(&strSaveErr)) {  // 20261031 ZJH 落盘失败
        // 20261031 ZJH 原因：已改但落盘失败
        if (pErr) *pErr = QCoreApplication::translate("AsmRuntime", "补偿量已改，但落盘失败（%1）：下一轮收尾再落").arg(strSaveErr);
        return false;                 // 20261031 ZJH 内存里已改，交回假让界面提示
    }
    return true;   // 20261011 ZJH 成功
}

// 20261031 ZJH 登记一个运行时（同名工位覆盖）
void AsmRuntimeDirectory::add(std::shared_ptr<AsmRuntime> pRuntime) {
    if (!pRuntime) return;            // 20261010 ZJH 防御
    QMutexLocker lock(&m_mutex);      // 20261010 ZJH 锁
    m_map.insert(pRuntime->station(), std::move(pRuntime));   // 20261010 ZJH 同名替换
}

// 20261031 ZJH 按工位名删掉运行时
void AsmRuntimeDirectory::remove(const QString& strStation) {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_map.remove(strStation);      // 20261010 ZJH 删（正在用它的工步手里还有一份 shared_ptr，跑完才放）
}

// 20261031 ZJH 按工位名取运行时
std::shared_ptr<AsmRuntime> AsmRuntimeDirectory::runtime(const QString& strStation) const {
    QMutexLocker lock(&m_mutex);        // 20261010 ZJH 锁
    return m_map.value(strStation);     // 20261010 ZJH 没有 = 空
}

// 20261031 ZJH 已登记的全部工位名（升序）
QStringList AsmRuntimeDirectory::stations() const {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    QStringList lst = m_map.keys();  // 20261031 ZJH 拷出全部键
    lst.sort();                    // 20261010 ZJH 升序（界面与日志稳定）
    return lst;                    // 20261031 ZJH 交回
}

// 20261031 ZJH 全部删掉
void AsmRuntimeDirectory::clear() {
    QMutexLocker lock(&m_mutex);   // 20261010 ZJH 锁
    m_map.clear();                 // 20261010 ZJH 清空
}

}   // namespace quartz::assembly
