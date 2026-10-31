// 20261015 ZJH Q13a-T1 产线运行时（设计 docs/superpowers/specs/2026-10-15-quartz-q13a-line-runtime-design.md §3、§5）
#include "LineRuntime.h"

#include "Audit.h"           // 20261015 ZJH 缺省审计出口
#include "Logger.h"          // 20261015 ZJH QZ_LOGx
#include "RecipeManager.h"   // 20261015 ZJH 换型接入
#include "ResponsiveWait.h"  // 20261021 ZJH HC13-P2：界面线程在局部循环里等装配器时也算忙

#include <QCoreApplication>   // 20261019 ZJH Q13f 评审 A-M5：受控来源的界面说法（translate）
#include <QMutex>     // 20261015 ZJH Q13d：交接箱的锁
#include <QPointer>
#include <QTimer>

namespace quartz::vision {

namespace {

// 20261015 ZJH 交还原因的中文原文（审计用，不翻译）
QString releaseReasonName(ReleaseReason eWhy) {
    switch (eWhy) {  // 20261031 ZJH 四种交还原因逐个给原文
        case ReleaseReason::Manual:     return QStringLiteral("手动");         // i18n: skip
        case ReleaseReason::Logout:     return QStringLiteral("降回操作员");   // i18n: skip
        case ReleaseReason::LeaveSetup: return QStringLiteral("回生产态");     // i18n: skip
        case ReleaseReason::Exit:       return QStringLiteral("退出");         // i18n: skip
    }
    return QStringLiteral("手动");   // 20261015 ZJH 兜底（i18n: skip）
}

// 20261015 ZJH 「出错：原因」——审计「到」那一栏（原因是步骤给的界面语言原文）
QString errorTo(const QString& strWhy) {
    return QStringLiteral("出错：") + strWhy;   // i18n: skip
}

// 20261018 ZJH Q13e-T1：受控来源 → 位（只认 PLC / IO / 主机；别的来源回 0 = 不是控制方）
quint8 remoteBitOf(LineSource eSource) {
    if (eSource == LineSource::Plc) return 0x01;   // 20261018 ZJH 产线控制块
    if (eSource == LineSource::Io) return 0x02;    // 20261018 ZJH IO 控制线
    if (eSource == LineSource::Link) return 0x04;  // 20261018 ZJH Q13f-T2（设计 R4）：主机（本机是从机）
    if (eSource == LineSource::Plugin) return 0x08;   // 20261020 ZJH Q15a（R6）：运行着的 control 通讯插件实例
    return 0;                                      // 20261018 ZJH 别的来源：不算
}

// 20261019 ZJH Q13f 评审 A-M5：受控来源的说法。bUi = 界面用（「主机」翻译）；审计与日志用原文——「主机」不随界面语言变，与 PLC / IO 同一口径（P6-g）
QString remoteSourcesOf(quint8 nMask, bool bUi) {
    QStringList lst;   // 20261018 ZJH Q13f-T2：在的那几份，按 PLC → IO → 主机 的次序
    if (nMask & remoteBitOf(LineSource::Plc)) lst << QStringLiteral("PLC");   // 20261018 ZJH Q13e-T1：产线控制块那一份在（信号源名，不翻译；i18n: skip）
    if (nMask & remoteBitOf(LineSource::Io)) lst << QStringLiteral("IO");     // 20261018 ZJH IO 控制线那一份在（i18n: skip）
    if (nMask & remoteBitOf(LineSource::Link)) {   // 20261018 ZJH Q13f-T2：主机那一份在（本机是从机）
        if (bUi) lst << QCoreApplication::translate("quartz::vision::LineRuntime", "主机");   // 20261019 ZJH 界面：翻译
        else lst << QStringLiteral("主机");   // 20261019 ZJH 审计 / 日志：原文（i18n: skip）
    }
    if (nMask & remoteBitOf(LineSource::Plugin)) {   // 20261020 ZJH Q15a：通讯插件那一份在
        if (bUi) lst << QCoreApplication::translate("quartz::vision::LineRuntime", "通讯插件");   // 20261020 ZJH 界面：翻译
        else lst << QStringLiteral("通讯插件");   // 20261020 ZJH 审计 / 日志：原文（i18n: skip）
    }
    return lst.join(QStringLiteral(" + "));   // 20261018 ZJH 「PLC + IO」「主机」…；不受控 = 空
}

}   // namespace

// 20261015 ZJH 生命周期动作的忙标记：构造置忙并发 stateChanged（界面灰、控制块推「忙」位）；析构清忙但**不发**——
// Q13a 评审 A-M1：原来析构先发「不忙」、再定最终状态，控制块会写出一拍瞬态（启动失败时「就绪、不忙」，PLC 看就绪位自动重发启动就会撞上）。
// 析构只记一笔「忙刚结束」，紧跟着的 setState / enterError 带着最终状态一次发出；各入口收尾再 flushBusyEnded 兜底
class LineRuntime::BusyScope {
public:
    // 20261031 ZJH 构造：记下在做什么并立即发状态变化，界面与控制块看到忙
    BusyScope(LineRuntime* pRt, const QString& strWhat) : m_pRt(pRt) {
        m_pRt->m_strBusyWhat = strWhat;   // 20261015 ZJH 在做什么
        emit m_pRt->stateChanged();       // 20261015 ZJH 忙了
    }
    // 20261031 ZJH 析构：清忙，但「不忙」留给随后的最终状态一起发
    ~BusyScope() {
        m_pRt->m_strBusyWhat.clear();     // 20261015 ZJH 做完了
        m_pRt->m_bBusyEnded = true;       // 20261015 ZJH 「不忙」留给最终状态那一发
    }
    BusyScope(const BusyScope&) = delete;  // 20261031 ZJH 不许拷贝：一个作用域只对应一段忙
    BusyScope& operator=(const BusyScope&) = delete;  // 20261031 ZJH 同上，不许赋值

private:
    LineRuntime* m_pRt;   // 20261015 ZJH 宿主（借用）
};

// 20261015 ZJH Q13d：汇集器完成回调（工位线程上调）与运行时之间的交接——回调锁内看运行时还在不在，在就排一个队列调用回界面线程。
// 运行时析构时锁内把指针清掉：之后晚到的回调什么都不做（QPointer 不防跨线程析构，Q13a 评审 A-M12 同款）
struct LineRuntime::SingleMailbox {
    QMutex       mutex;            // 20261015 ZJH 护 pRuntime
    LineRuntime* pRuntime = nullptr;   // 20261015 ZJH 运行时（析构时清空）
};

// 20261031 ZJH 构造：建交接箱、单次运行超时定时器、缺省审计出口、优雅停止定时器，并接好欠装补做
LineRuntime::LineRuntime(QObject* pParent) : QObject(pParent) {
    m_pMailbox = std::make_shared<SingleMailbox>();   // 20261015 ZJH Q13d：交接箱
    m_pMailbox->pRuntime = this;                       // 20261015 ZJH 指向自己
    m_pSingleTimer = new QTimer(this);                 // 20261015 ZJH Q13d：单次运行超时（单发，界面线程）
    m_pSingleTimer->setSingleShot(true);   // 20261015 ZJH 只响一次：一单一个超时
    connect(m_pSingleTimer, &QTimer::timeout, this, &LineRuntime::onSingleTimeout);   // 20261015 ZJH 到点按超时收尾这一单
    // 20261015 ZJH 缺省审计出口：记在给定的用户头上（界面来的由 lineActorOf 取当前登录用户）
    m_fnAudit = [](const QString& strUser, const QString& strWhat, const QString& strFrom, const QString& strTo) {
        foundation::Audit::recordAs(strUser, strWhat, strFrom, strTo);                // 20261031 ZJH 交给基础层审计，记在指定用户名下
    };
    // 20261015 ZJH 优雅停止的查询定时器（界面线程；重复触发，收尾时停）
    m_pGraceTimer = new QTimer(this);
    connect(m_pGraceTimer, &QTimer::timeout, this, &LineRuntime::onGracefulTick);  // 20261031 ZJH 每次到点查一次动作做完没有
    // 20261015 ZJH Q13a 评审 A-C2：忙一结束（任何一次 stateChanged 看到不忙）就把欠着的重装排到下一拍补做
    connect(this, &LineRuntime::stateChanged, this, &LineRuntime::maybeFlushOwed);
}

// 20261015 ZJH 析构：让晚到的单次完成回调找不到自己
LineRuntime::~LineRuntime() {
    // 20261015 ZJH Q13d：交接箱里的运行时指针清掉（锁内：正在投递的回调要么已排完队，要么看到空指针什么都不做）
    QMutexLocker lock(&m_pMailbox->mutex);
    m_pMailbox->pRuntime = nullptr;   // 20261015 ZJH 清空：之后的回调直接返回
}

// 20261015 ZJH Q13d：接上结果汇集器，并登记单次运行完成回调（经交接箱排回界面线程）
void LineRuntime::setResultHub(LineResultHub* pHub) {
    m_pResultHub = pHub;   // 20261015 ZJH 借用
    if (!pHub) return;     // 20261015 ZJH 摘掉：不接回调
    const std::shared_ptr<SingleMailbox> pBox = m_pMailbox;   // 20261015 ZJH 回调只认交接箱
    pHub->setSingleDone([pBox](const LineResultRecord& rec) {   // 20261015 ZJH 工位线程（或调 abortSingle 的线程）上调
        QMutexLocker lock(&pBox->mutex);     // 20261015 ZJH 与运行时析构互斥
        if (!pBox->pRuntime) return;         // 20261015 ZJH 运行时已不在
        LineRuntime* pRt = pBox->pRuntime;   // 20261015 ZJH 锁内取
        const quint32 nJob = rec.nJobId;     // 20261015 ZJH 按值捕：哪一单
        const quint32 nId = rec.nResultId;   // 20261015 ZJH 结果号
        const int nState = static_cast<int>(rec.eState);   // 20261015 ZJH 结果状态
        // 20261015 ZJH 排到界面线程（只入队，锁内做也很快；运行时析构等这把锁，不会在入队中途没了）
        QMetaObject::invokeMethod(pRt, [pRt, nJob, nId, nState] { pRt->onSingleDone(nJob, nId, nState); }, Qt::QueuedConnection);
    });
}

// 20261015 ZJH Q13d：设单次运行的作业超时（毫秒，钳到 1 s – 10 min）
void LineRuntime::setSingleJobTimeoutMs(int nMs) {
    m_nSingleTimeoutMs = qBound(1000, nMs, 600000);   // 20261015 ZJH 1 s – 10 min
}

// 20261031 ZJH 注入组合根提供的各个步骤（装配、启动、停止等）
void LineRuntime::setSteps(LineSteps steps) {
    m_steps = std::move(steps);   // 20261015 ZJH 换一套步骤（构造后、boot 前调）
}

// 20261031 ZJH 替换审计出口，用例里接到自己的收集器
void LineRuntime::setAuditFn(AuditFn fn) {
    m_fnAudit = std::move(fn);   // 20261015 ZJH 换审计出口（用例）
}

// 20261031 ZJH 设优雅停止最多等多久（毫秒）
void LineRuntime::setGracefulStopLimitMs(int nMs) {
    m_nGraceLimitMs = qMax(0, nMs);   // 20261015 ZJH 负数当 0（不等）
}

// 20261031 ZJH 设查询间隔（毫秒）：优雅停止查动作做完没有、欠装重查都用它
void LineRuntime::setBusyPollMs(int nMs) {
    m_nBusyPollMs = qMax(1, nMs);   // 20261015 ZJH 至少 1 ms
}

// 20261031 ZJH 是否在运行：连续运行或单次运行都算
bool LineRuntime::running() const {
    return m_eState == LineState::Running || m_eState == LineState::SingleExecution;   // 20261015 ZJH 连续或单次
}

// 20261031 ZJH 是否在忙：此刻有生命周期动作或等待进行中，新命令要被挡
bool LineRuntime::busy() const {
    // 20261015 ZJH 同步动作在做、优雅停止在等、换型在进行，都算忙
    // 20261015 ZJH Q13d：停止在等这一单做完也算忙（单次运行本身不算：停止 / 中止要收得进来）
    // 20261021 ZJH HC13-P2（设计 R2-5）：界面线程正在局部循环里等装配器收尾 / 开相机（ResponsiveWait）也算忙——不在 BusyScope 里的那几条路
    //（单次运行收尾、从机收推送补装）进去的等待，局部循环里排进来的命令照样挡住，不让 startAll / build 重入一个正在停的装配器
    return !m_strBusyWhat.isEmpty() || m_bGraceful || m_bSwitching || m_bSingleStopping || foundation::ResponsiveWait::active();
}

// 20261015 ZJH Q13d：忙时这条命令该不该被挡（停止在等单次运行时，中止 / 停机 / 复位放行）
bool LineRuntime::busyBlocks(LineCommand eCmd) const {
    if (!busy()) return false;   // 20261015 ZJH 不忙：不挡
    // 20261015 ZJH 唯一的忙是停止在等单次运行做完（没有同步动作、优雅停止、换型）
    // 20261021 ZJH HC13-P2（评审 A-N9）：局部循环里等装配器时不算「只是停止在等单次」——那时中止 / 停机 / 复位进来同样要挡
    const bool bOnlySingleStop = m_bSingleStopping && m_strBusyWhat.isEmpty() && !m_bGraceful && !m_bSwitching && !foundation::ResponsiveWait::active();
    // 20261015 ZJH 这几条要能抢在停止前面：中止立即收尾；停机 / 复位先中止这一单（挂着的停止一并回成功）
    if (bOnlySingleStop && (eCmd == LineCommand::Abort || eCmd == LineCommand::Halt || eCmd == LineCommand::Reset)) return false;
    return true;   // 20261015 ZJH 其余照挡
}

// 20261031 ZJH 忙在做什么的完整说法，拒因与提示里用
QString LineRuntime::busyWhat() const {
    if (!m_strBusyWhat.isEmpty()) return m_strBusyWhat;                 // 20261015 ZJH 同步动作
    if (m_bGraceful) return tr("停止中：等动作做完");                    // 20261015 ZJH 优雅停止在等
    if (m_bSwitching) return tr("换型中：%1").arg(m_strSwitchWhat);      // 20261015 ZJH 换型
    if (m_bSingleStopping) return tr("停止中：等这一单做完");            // 20261015 ZJH Q13d：停止在等单次运行做完
    if (foundation::ResponsiveWait::active()) return tr("等设备收尾");   // 20261021 ZJH HC13-P2：局部循环里等装配器
    return QString();                                                    // 20261015 ZJH 不忙
}

// 20261031 ZJH 忙的简短说法，运行画面顶栏的忙标签里用
QString LineRuntime::busyLabel() const {
    if (!m_strBusyWhat.isEmpty()) return m_strBusyWhat;   // 20261015 ZJH 同步动作的说法本来就短（启动中 / 复位中…）
    if (m_bGraceful) return tr("停止中");                   // 20261015 ZJH 优雅停止在等
    if (m_bSwitching) return tr("换型中");                  // 20261015 ZJH 换型
    if (m_bSingleStopping) return tr("停止中");             // 20261015 ZJH Q13d：停止在等单次运行做完
    if (foundation::ResponsiveWait::active()) return tr("等设备收尾");   // 20261021 ZJH HC13-P2：局部循环里等装配器
    return QString();                                       // 20261015 ZJH 不忙
}

// 20261031 ZJH 此刻对外报的 MERLIC 状态码
int LineRuntime::stateCode() const {
    return lineStateCode(m_eState, m_bTakenOver);   // 20261015 ZJH MERLIC 编码
}

// 20261031 ZJH 此刻对外报的状态位字
quint16 LineRuntime::statusBits() const {
    return lineStatusBits(m_eState, busy(), m_bTakenOver);   // 20261015 ZJH 状态位字
}

// ---------------------------------------------------------------------------
// 写入权限（设计 §5）
// ---------------------------------------------------------------------------

// 20261018 ZJH Q13e-T1：按来源置 / 撤受控的那一份（见头文件）；一份都不剩时接管随之结束
void LineRuntime::setRemoteControlled(LineSource eSource, bool bOn) {
    const quint8 nBit = remoteBitOf(eSource);   // 20261018 ZJH Q13e-T1：这一份的位
    if (nBit == 0) return;                      // 20261018 ZJH 只认 PLC / IO / 主机
    const quint8 nMask = bOn ? quint8(m_nRemoteMask | nBit) : quint8(m_nRemoteMask & ~nBit);   // 20261018 ZJH 只动自己那一份
    if (nMask == m_nRemoteMask) return;   // 20261015 ZJH 没变
    const quint8 nOldMask = m_nRemoteMask;   // 20261029 ZJH 审核 A2-10：改之前的受控来源（全撤时审计与日志写「原来受谁控制」）
    m_nRemoteMask = nMask;                // 20261018 ZJH 记下此刻的受控来源
    // 20261015 ZJH 控制块停用了：接管随之结束（没有 PLC 可交还，本机直接控制）。
    // Q13e-T1：要一份都不剩才结束——PLC 控制块停了、IO 控制线还在，接管照旧（原来一停就把整条线的受控与接管都撤了）
    if (m_nRemoteMask == 0 && m_bTakenOver) {
        const QString strBy = m_strTakenBy;   // 20261029 ZJH 审核 A2-10：原接管人（审计记在他头上，同 release）
        m_bTakenOver = false;                 // 20261031 ZJH 接管随之结束
        m_strTakenBy.clear();                 // 20261031 ZJH 接管人清空
        m_eOrigin = TakeOverOrigin::Manual;   // 20261031 ZJH 接管来源回到缺省
        // 20261029 ZJH 审核 A2-10（ADR 0027 成对审计）：原来静默清掉，审计里只剩一条孤立的「接管产线」。照 release() 的写法记「交还控制」：
        // 从接管人、到原来的控制方，原因写明「受控来源全撤」（不调 release：此刻掩码已是 0，它写不出原来的控制方）
        audit(LineCaller{LineSource::Ui, strBy}, QStringLiteral("交还控制"), strBy,
              QStringLiteral("%1（%2）").arg(remoteSourcesOf(nOldMask, false), QStringLiteral("受控来源全撤")));   // i18n: skip（20261029 ZJH 审计取原文，同 release）
        QZ_LOGI("产线", QStringLiteral("受控来源全撤（原来受 %1 控制）：接管随之结束，本机直接控制").arg(remoteSourcesOf(nOldMask, false)));   // 20261029 ZJH 日志写明撤的是哪一方
    }
    emit stateChanged();   // 20261015 ZJH 控制方变了
}

// 20261018 ZJH Q13e-T1：这一份受控在不在
bool LineRuntime::remoteControlledBy(LineSource eSource) const {
    const quint8 nBit = remoteBitOf(eSource);           // 20261018 ZJH Q13e-T1：这一份的位
    return nBit != 0 && (m_nRemoteMask & nBit) != 0;    // 20261018 ZJH 只认 PLC / IO / 主机，且这一份在
}

// 20261018 ZJH Q13e-T1：此刻受谁控制的说法（界面与审计里原来写死的「PLC」按它写）
QString LineRuntime::remoteSourcesText() const {
    return remoteSourcesOf(m_nRemoteMask, true);   // 20261019 ZJH Q13f 评审 A-M5：界面用（审计与日志在本文件里取原文那一份）
}

// 20261031 ZJH 界面能否管产线生命周期，不能时把原因写进出参
bool LineRuntime::uiMayControl(QString* pWhy) const {
    // 20261015 ZJH 受 PLC 控制且没接管：界面不能管生命周期（Q13e-T1：受控方按此刻的来源写）
    if (remoteControlled() && !m_bTakenOver) {
        if (pWhy) *pWhy = tr("产线由 %1 控制：接管后才能在本机操作").arg(remoteSourcesText());   // 20261018 ZJH 原因里写此刻的控制方
        return false;  // 20261031 ZJH 不许界面操作
    }
    return true;   // 20261015 ZJH 不受控，或已接管
}

// 20261031 ZJH 界面接管产线：不受控或正忙时拒，已接管直接算成
bool LineRuntime::takeOver(const QString& strUser, TakeOverOrigin eOrigin, QString* pWhy) {
    // 20261015 ZJH 不受控就没有「接管」这回事
    if (!remoteControlled()) {
        // 20261018 ZJH Q13e-T1：控制方一个都没有（Q13f：加主机）
        if (pWhy) *pWhy = tr("没有启用产线控制块或 IO 控制线、也不受主机控制：本机直接控制，不需要接管");
        return false;                // 20261031 ZJH 不受控：接管无意义
    }
    if (m_bTakenOver) return true;   // 20261015 ZJH 已接管：不改接管人与来源
    // 20261015 ZJH 生命周期动作进行中不换控制方（PLC 那条命令还在做）
    if (busy()) {
        if (pWhy) *pWhy = tr("忙：%1").arg(busyWhat());  // 20261031 ZJH 拒因写明在忙什么
        return false;         // 20261031 ZJH 忙：不换控制方
    }
    m_bTakenOver = true;      // 20261015 ZJH 接管
    m_strTakenBy = strUser;   // 20261015 ZJH 谁
    m_eOrigin = eOrigin;      // 20261015 ZJH 从哪来
    // 20261015 ZJH 审计：从 PLC 到接管人（Q13e-T1：从此刻的控制方——PLC / IO / PLC + IO）
    audit(LineCaller{LineSource::Ui, strUser}, QStringLiteral("接管产线"), remoteSourcesOf(m_nRemoteMask, false), strUser);   // i18n: skip（20261019 ZJH Q13f 评审 A-M5：审计取原文）
    QZ_LOGI("产线", QStringLiteral("界面接管产线：%1").arg(strUser));  // 20261031 ZJH 日志记下接管人
    emit stateChanged();   // 20261015 ZJH 控制方变了
    return true;           // 20261031 ZJH 接管成了
}

// 20261031 ZJH 交还接管：清接管人与来源，记审计与日志，发状态变化
void LineRuntime::release(ReleaseReason eWhy) {
    if (!m_bTakenOver) return;   // 20261015 ZJH 没接管：什么都不做
    const QString strBy = m_strTakenBy;   // 20261015 ZJH 原接管人（审计记在他头上）
    m_bTakenOver = false;                 // 20261031 ZJH 不再接管
    m_strTakenBy.clear();                 // 20261031 ZJH 接管人清空
    m_eOrigin = TakeOverOrigin::Manual;   // 20261031 ZJH 接管来源回到缺省
    // 20261015 ZJH 审计：从接管人交还给 PLC，写明原因（Q13e-T1：交还给此刻的控制方）
    audit(LineCaller{LineSource::Ui, strBy}, QStringLiteral("交还控制"), strBy,
          QStringLiteral("%1（%2）").arg(remoteSourcesOf(m_nRemoteMask, false), releaseReasonName(eWhy)));   // i18n: skip（20261019 ZJH Q13f 评审 A-M5：审计取原文）
    QZ_LOGI("产线", QStringLiteral("交还 %1 控制（%2）").arg(remoteSourcesOf(m_nRemoteMask, false), releaseReasonName(eWhy)));   // 20261018 ZJH 日志写明交还给哪一方、为什么
    emit stateChanged();   // 20261015 ZJH 控制方变了
}

// ---------------------------------------------------------------------------
// 命令（设计 §3.2）
// ---------------------------------------------------------------------------

bool LineRuntime::accessAllows(const LineCaller& caller, LineResult* pRes) const {
    // 20261015 ZJH PLC / IO 来的：界面接管着就不执行（20261018 ZJH Q13f-T2：主机经链路发来的启动 / 停止同理；推送重装不经这里，见 reassemble）
    // 20261020 ZJH Q15a（R6）：通讯插件同口径（照 MERLIC：Frontend 写权限期间通讯设备的执行命令被拒）
    if (caller.eSource == LineSource::Plc || caller.eSource == LineSource::Io || caller.eSource == LineSource::Link || caller.eSource == LineSource::Plugin) {
        if (m_bTakenOver) {  // 20261031 ZJH 界面已接管：远端的命令不执行
            // 20261018 ZJH Q13e-T1：说清是哪一方的命令（PLC / IO）
            *pRes = LineResult{false, linecode::kFrontendAccess, tr("界面已接管（%1）：%2 命令不执行").arg(m_strTakenBy, lineActorOf(LineCaller{caller.eSource, QString()}))};
            return false;    // 20261031 ZJH 拒
        }
        return true;         // 20261031 ZJH 没被接管：远端命令放行
    }
    // 20261015 ZJH 界面来的：受控且没接管就不执行
    if (caller.eSource == LineSource::Ui) {
        QString strWhy;  // 20261031 ZJH 界面为何不能操作的原因
        if (!uiMayControl(&strWhy)) {  // 20261031 ZJH 受控且没接管：拒
            *pRes = LineResult{false, linecode::kRemoteControlled, strWhy};  // 20261031 ZJH 拒因：受远端控制
            return false;              // 20261031 ZJH 拒
        }
    }
    return true;   // 20261015 ZJH 开机 / 换型：组合根内部的动作，不过写入权限（重装另有一道：reassemble 里按来源拦，Q13a 评审 A-I5）
}

// 20261031 ZJH 启动闸：本机此刻许不许启动生产，不许时写拒因
bool LineRuntime::startGateAllows(QString* pWhy) const {
    if (!m_fnStartGate) return true;   // 20261027 ZJH 没接闸：准
    QString strWhy;                    // 20261031 ZJH 闸给的拒因
    if (m_fnStartGate(&strWhy)) return true;   // 20261027 ZJH 闸开着
    if (pWhy) *pWhy = strWhy.isEmpty() ? tr("现在不许启动生产") : strWhy;  // 20261031 ZJH 闸没给拒因时用通用说法
    return false;   // 20261027 ZJH 拦
}

// 20261031 ZJH 按产线当前状态判这条命令能不能执行，不能时把拒因写进出参
bool LineRuntime::stateAllows(LineCommand eCmd, LineResult* pRes) const {
    // 20261015 ZJH 「状态不允许」的统一写法
    const auto refuse = [pRes](const QString& strWhy) {
        *pRes = LineResult{false, linecode::kNotExecutable, strWhy};  // 20261031 ZJH 状态不允许，错误码统一用不可执行
        return false;  // 20261031 ZJH 拒
    };
    switch (eCmd) {    // 20261031 ZJH 按命令分别判
        case LineCommand::None:  // 20261031 ZJH 命令码 0：握手空闲值
            // 20261015 ZJH 0 是握手的空闲值，不是命令
            *pRes = LineResult{false, linecode::kUnknownCommand, tr("命令码 0 不是命令")};
            return false;  // 20261031 ZJH 拒
        case LineCommand::SelectModeAutomatic:  // 20261031 ZJH 选自动模式：本软件只有自动模式
        case LineCommand::AcknowledgeError:     // 20261031 ZJH 确认错误：错误队列在控制块里
            return true;   // 20261015 ZJH 任何状态都收（成功、不动）
        case LineCommand::PrepareRecipe:        // 20261031 ZJH 准备配方
            // 20261015 ZJH Q13b 评审 A-M1 / B-M2：从机先拒（不论状态：配方由主机下发，号对不对、线停没停都没意义）；没接换型管理器回「本版不支持」
            if (!m_bRecipeCmds) {
                *pRes = LineResult{false, linecode::kRecipeOnSlave, m_strNoRecipeWhy.isEmpty() ? tr("本机不收准备配方") : m_strNoRecipeWhy};   // 20261015 ZJH 从机：0x2205
                return false;   // 20261015 ZJH 失败（原因已写进出参）
            }
            if (!m_pRecipeMgr) {   // 20261015 ZJH 没接换型管理器
                *pRes = LineResult{false, linecode::kNotSupported, tr("换型能力没接上")};   // 20261015 ZJH 本版不支持：0x2405
                return false;   // 20261015 ZJH 失败（原因已写进出参）
            }
            // 20261015 ZJH Q13b：只在未装配 / 就绪（照 MERLIC：Initialized →PrepareRecipe→ Ready、Ready → Ready 换配方）；运行中先停
            if (m_eState == LineState::Initialized || m_eState == LineState::Ready) return true;
            if (running()) return refuse(tr("产线在运行：先停线再准备配方"));   // 20261015 ZJH 运行中：先停
            if (m_eState == LineState::Error) return refuse(tr("产线出错了，先复位（%1）").arg(m_strLastError));   // 20261015 ZJH 出错：先复位
            if (m_eState == LineState::Halted) return refuse(tr("产线停机了：先复位"));   // 20261015 ZJH 停机：先复位
            return refuse(tr("产线还在启动"));   // 20261015 ZJH 启动中
        case LineCommand::UnprepareRecipe:  // 20261031 ZJH 卸载配方
            // 20261015 ZJH Q13b 评审 A-M1 / B-M2：从机先拒（不论状态）
            if (!m_bRecipeCmds) {
                *pRes = LineResult{false, linecode::kRecipeOnSlave, m_strNoRecipeWhy.isEmpty() ? tr("本机不收卸载配方") : m_strNoRecipeWhy};   // 20261015 ZJH 从机：0x2205
                return false;   // 20261015 ZJH 失败（原因已写进出参）
            }
            // 20261015 ZJH Q13b：有准备好的配方才能卸（就绪；或装着空方案的未装配）
            if (m_eState == LineState::Ready || (m_eState == LineState::Initialized && !m_bUnprepared)) return true;
            if (running()) return refuse(tr("产线在运行：先停线再卸载配方"));   // 20261015 ZJH 运行中：先停
            if (m_bUnprepared) return refuse(tr("配方已经卸载了"));   // 20261015 ZJH 已经卸了
            return refuse(tr("现在没有准备好的配方"));   // 20261015 ZJH 别的状态：没有可卸的
        case LineCommand::DequeueResult:       // 20261031 ZJH 结果出队
            // 20261015 ZJH Q13d：结果出队由产线控制块自己做（同确认错误），不进运行时
            *pRes = LineResult{false, linecode::kNotSupported, tr("结果出队由产线控制块处理")};   // 20261015 ZJH 回「不支持」
            return false;   // 20261015 ZJH 拒（原因已写进出参）
        case LineCommand::StartSingleJob:   // 20261015 ZJH Q13d：单次运行
            // 20261015 ZJH Q13d：能力先判（没接汇集器 / 单次运行步骤 = 本版不支持），再判状态（同启动：只在就绪收）
            if (!m_pResultHub || !m_steps.fnSingleStart) {
                *pRes = LineResult{false, linecode::kNotSupported, tr("单次运行能力没接上")};   // 20261015 ZJH 回「不支持」
                return false;   // 20261015 ZJH 拒（原因已写进出参）
            }
            [[fallthrough]];   // 20261015 ZJH 能力齐了：状态判法与连续启动相同，落到下一个 case
        case LineCommand::StartContinuous:  // 20261031 ZJH 连续启动（单次运行也落到这里）
            // 20261015 ZJH 只有就绪能启动（照 MERLIC：运行中再收启动也是「状态不允许」）
            switch (m_eState) {
                case LineState::Ready: {  // 20261031 ZJH 就绪：再过一道启动闸
                    QString strGateWhy;   // 20261027 ZJH A4-4：本机正在训练之类——六路启动同一句拒因
                    if (!startGateAllows(&strGateWhy)) return refuse(strGateWhy);  // 20261031 ZJH 闸关着：拒
                    return true;          // 20261031 ZJH 准
                }
                case LineState::Running:  // 20261031 ZJH 已在连续运行
                case LineState::SingleExecution: return refuse(tr("产线已经在运行"));  // 20261031 ZJH 已在单次运行：同样拒
                case LineState::Initialized:     return refuse(m_bUnprepared ? tr("配方已卸载：先准备配方（或复位）") : tr("没有可运行的工位：先装好方案"));   // 20261015 ZJH 未装配：卸载态与没工位分开说
                // 20261031 ZJH 出错：拒因带上次出错的原因
                case LineState::Error:           return refuse(tr("产线出错了，先复位（%1）").arg(m_strLastError));
                case LineState::Halted:          return refuse(tr("产线停机了：先复位"));  // 20261031 ZJH 停机：要先复位
                case LineState::Preoperational:  return refuse(tr("产线还在启动"));     // 20261031 ZJH 启动中：等它完成
            }
            return refuse(tr("产线还在启动"));   // 20261015 ZJH 兜底
        case LineCommand::Stop:            // 20261031 ZJH 优雅停止
        case LineCommand::Abort:           // 20261031 ZJH 中止
            // 20261015 ZJH 只有在跑才能停
            if (running()) return true;
            return refuse(tr("产线没在运行"));   // 20261031 ZJH 不在运行：没什么可停
        case LineCommand::Halt:            // 20261031 ZJH 停机
        case LineCommand::Reset:           // 20261031 ZJH 复位
            // 20261015 ZJH 除了启动中都能停机 / 复位（停机自转也行，照 MERLIC）
            if (m_eState != LineState::Preoperational) return true;
            return refuse(tr("产线还在启动"));   // 20261031 ZJH 启动中不许停机或复位
    }
    *pRes = LineResult{false, linecode::kUnknownCommand, tr("命令码不认识")};   // 20261015 ZJH 兜底
    return false;  // 20261031 ZJH 拒
}

// 20261031 ZJH 执行一条产线命令：依次过写入权限、忙、状态三道闸，过了再分派到各个动作
void LineRuntime::submit(LineCommand eCmd, const LineCaller& caller, const LineArgs& args, DoneFn fnDone) {
    // 20261015 ZJH 收尾：回调可空
    const auto finish = [&fnDone](const LineResult& res) {
        if (fnDone) fnDone(res);  // 20261031 ZJH 有回调才回
    };
    LineResult res;   // 20261015 ZJH 准拒的结果
    // 20261015 ZJH 退出之后一律拒
    if (m_bShutdown) {
        finish(LineResult{false, linecode::kBusy, tr("程序正在退出")});  // 20261031 ZJH 退出中：回忙
        return;  // 20261031 ZJH 已回过
    }
    // 20261015 ZJH 写入权限 → 忙 → 状态（权限最先：接管着时 PLC 该看到的是「界面已接管」，不是「忙」）
    bool bPass = accessAllows(caller, &res);   // 20261015 ZJH 写入权限
    if (bPass && busyBlocks(eCmd)) {   // 20261015 ZJH Q13d 评审 A-I2：停止在等单次时中止 / 停机 / 复位不算被挡
        // 20261015 ZJH 另一个生命周期动作进行中（含嵌套事件循环里排进来的）：拒
        res = LineResult{false, linecode::kBusy, tr("忙：%1").arg(busyWhat())};
        bPass = false;                 // 20261031 ZJH 被忙挡住
    }
    if (bPass) bPass = stateAllows(eCmd, &res);   // 20261015 ZJH 状态准拒
    if (!bPass) {                      // 20261031 ZJH 三道闸有一道没过
        // 20261031 ZJH 记下哪条命令、谁发的、为何没执行
        QZ_LOGI("产线", QStringLiteral("命令「%1」（%2）没执行：%3").arg(lineCommandName(eCmd), lineActorOf(caller), res.strWhy));
        finish(res);                   // 20261031 ZJH 回拒因
        return;                        // 20261031 ZJH 已回过
    }
    // 20261015 ZJH 执行
    switch (eCmd) {
        case LineCommand::StartContinuous: doStart(caller, args, fnDone); return;    // 20261015 ZJH 启动（Q13d：带迭代参数）
        case LineCommand::StartSingleJob:  doSingleJob(caller, args, fnDone); return;  // 20261015 ZJH Q13d：单次运行
        case LineCommand::Stop:            doStop(caller, true, fnDone); return;     // 20261015 ZJH 优雅停止
        case LineCommand::Abort:           doStop(caller, false, fnDone); return;    // 20261015 ZJH 中止
        case LineCommand::Halt:            doHalt(caller, fnDone); return;           // 20261015 ZJH 停机
        case LineCommand::Reset:           doReset(caller, fnDone); return;          // 20261015 ZJH 复位
        case LineCommand::PrepareRecipe:   doPrepare(caller, args, fnDone); return;  // 20261015 ZJH Q13b：准备配方
        case LineCommand::UnprepareRecipe: doUnprepare(caller, fnDone); return;      // 20261015 ZJH Q13b：卸载配方
        case LineCommand::None:  // 20261031 ZJH 命令码 0（已在状态判里拒掉）
        case LineCommand::SelectModeAutomatic:  // 20261031 ZJH 选自动模式：收下即成功
        case LineCommand::DequeueResult:        // 20261031 ZJH 结果出队（已在状态判里拒掉）
        case LineCommand::AcknowledgeError:     // 20261031 ZJH 确认错误：收下即成功
            break;   // 20261015 ZJH 收下即成功（不支持的已在 stateAllows 拒掉）
    }
    finish(LineResult{});   // 20261015 ZJH 成功、不动
}

// 20261015 ZJH Q13d：连续启动与单次运行共用的启动前钩子；返回假 = 已经回过命令（失败或状态变了），调用方直接返回
bool LineRuntime::runStartHooks(const LineCaller& caller, LineCommand eCmd, const DoneFn& fnDone) {
    // 20261015 ZJH 启动之前的钩子（运行时欠的重装、编辑器欠的重装）：在置忙之前做——它们都经 reassemble，置忙后再做就是自己拒自己
    if (m_bOwed || m_steps.fnBeforeStart) {
        QString strHookErr;   // 20261015 ZJH 钩子失败的原因
        // 20261015 ZJH Q13a 评审 B-I3：钩子期间经组合根回到 reassemble 的出错算在这条命令的调用者头上（见成员注释）；出钩子就清
        struct HookScope {
            LineRuntime* pRt;  // 20261031 ZJH 宿主运行时
            HookScope(LineRuntime* p, const LineCaller& c) : pRt(p) {  // 20261031 ZJH 进钩子：标记在启动钩子里，记下调用者
                pRt->m_bInStartHook = true;  // 20261031 ZJH 之后的重装认这条命令的调用者
                pRt->m_hookCaller = c;       // 20261031 ZJH 记下调用者
            }
            ~HookScope() { pRt->m_bInStartHook = false; }  // 20261031 ZJH 出钩子：清标记
        };
        bool bHookOk = true;   // 20261015 ZJH 钩子成没成
        {
            HookScope hook(this, caller);  // 20261031 ZJH 钩子期间有效，出作用域自动清
            // 20261015 ZJH Q13a 评审 A-C2：欠着重装（忙时收的主从推送、被写入权限拒的改动）——先按方案当前内容装上，免得起的还是旧的那一份；
            // 接着就起，这里装完停着
            if (m_bOwed) {
                const LineCaller owed = m_owedCaller;   // 20261015 ZJH 取出再清（reassemble 成功也会清）
                const bool bAlign = m_bOwedAlign;       // 20261031 ZJH 要不要起对位
                m_bOwed = false;                        // 20261031 ZJH 先清欠装标记
                m_bOwedAuto = false;                    // 20261031 ZJH 自动补的标记一并清
                bHookOk = reassemble(owed, ReassemblePolicy::Stay, bAlign, &strHookErr);  // 20261031 ZJH 按方案装上、停着（接着就起）
            }
            if (bHookOk && m_steps.fnBeforeStart) bHookOk = m_steps.fnBeforeStart(&strHookErr);  // 20261031 ZJH 编辑器欠的重装等额外钩子
        }
        if (!bHookOk) {  // 20261031 ZJH 钩子失败
            // 20261015 ZJH 钩子里的重装失败已经进了出错态（reassemble 自己处理）；这里只回启动失败
            audit(caller, lineCommandName(eCmd), lineStateName(LineState::Ready), errorTo(strHookErr));   // 20261015 ZJH 审计记在这条命令（连续 / 单次）名下
            if (fnDone) fnDone(LineResult{false, linecode::kAssembleFailed, strHookErr});   // 20261015 ZJH 回装配失败
            return false;   // 20261015 ZJH 已回过
        }
        // 20261015 ZJH 钩子可能重装过：状态变了（未装配 / 出错）就不往下起
        LineResult res;   // 20261015 ZJH 重判状态的结果
        if (!stateAllows(eCmd, &res)) {   // 20261015 ZJH 按这条命令重判：不准就把拒因回出去
            if (fnDone) fnDone(res);   // 20261015 ZJH 回拒因
            return false;   // 20261015 ZJH 已回过
        }
    }
    return true;   // 20261015 ZJH 往下做
}

// 20261015 ZJH 连续启动（Q13d：PLC 来的带迭代参数，起之前设到工位上）
void LineRuntime::doStart(const LineCaller& caller, const LineArgs& args, const DoneFn& fnDone) {
    if (!runStartHooks(caller, LineCommand::StartContinuous, fnDone)) return;   // 20261015 ZJH 钩子失败 / 状态变了：已回过
    // 20261015 ZJH Q13d（设计 R10）：PLC 启动带迭代参数区的就用它（这一段运行生效，自动恢复运行时沿用）；界面 / 别的来源 = 配方值
    m_vecIter = (caller.eSource == LineSource::Plc && args.bIterRead) ? args.vecIter : QVector<LineIterParam>();
    QString strIterWhy;                              // 20261015 ZJH 迭代参数没用上的原因
    const bool bIterOk = applyIterParams(&strIterWhy);   // 20261015 ZJH 装配器已建好：设到工位运行器上（起之前）
    const LineState eFrom = m_eState;   // 20261015 ZJH 起之前（就绪）
    bool bOk = false;                   // 20261015 ZJH 起没起来
    QString strErr;                     // 20261015 ZJH 起不来的原因
    {
        BusyScope scope(this, tr("启动中"));  // 20261031 ZJH 起的过程中算忙（出作用域自动清）
        bOk = m_steps.fnStart ? m_steps.fnStart(true, &strErr) : false;   // 20261015 ZJH 没注入当失败
        if (!m_steps.fnStart) strErr = tr("启动能力没接上");                     // 20261031 ZJH 没注入启动步骤：写明原因
    }
    if (!bOk) {  // 20261031 ZJH 起不来
        // 20261015 ZJH 起不来：步骤已经自己回滚到停着；进出错态、等复位
        enterError(strErr, linecode::kStartFailed, caller.eSource);
        audit(caller, lineCommandName(LineCommand::StartContinuous), lineStateName(eFrom), errorTo(strErr));  // 20261031 ZJH 审计：就绪 到 出错
        if (fnDone) fnDone(LineResult{false, linecode::kStartFailed, strErr});  // 20261031 ZJH 回启动失败
        return;  // 20261031 ZJH 已回过
    }
    // 20261020 ZJH Q15a（R7）：这条启动带的测量号 / 零件号——进运行中那一刻 syncJob 开连续作业时交汇集器、用过就清（起不来的走不到这里）
    m_pendingTag = LineJobTag{args.strMeasId, args.strPartId};
    setState(LineState::Running);   // 20261015 ZJH 起来了
    flushBusyEnded();               // 20261015 ZJH 兜底（状态本来就是运行中时 setState 不发）
    // 20261031 ZJH 审计：就绪 到 运行中
    audit(caller, lineCommandName(LineCommand::StartContinuous), lineStateName(eFrom), lineStateName(m_eState));
    if (!bIterOk) {   // 20261015 ZJH Q13d：迭代参数整组没用上——照配方值跑，命令照常成功、带警告码（控制块进错误队列、原因 5）
        emit warningRaised(tr("迭代参数没用上，照配方值跑：%1").arg(strIterWhy));   // 20261015 ZJH 界面报警提示
        if (fnDone) fnDone(LineResult{true, linecode::kIterParamsRejected, strIterWhy});   // 20261015 ZJH 成功但带「迭代参数被拒」码
        return;   // 20261015 ZJH 已回过
    }
    if (fnDone) fnDone(LineResult{});  // 20261031 ZJH 回成功
}

// ---------------------------------------------------------------------------
// 单次运行（Q13d 设计 R2–R5）
// ---------------------------------------------------------------------------

// 20261015 ZJH Q13d：执行单次运行——分作业号、开汇集器单次作业、只起参与工位跑一单，进单次运行态（72）后即回命令
void LineRuntime::doSingleJob(const LineCaller& caller, const LineArgs& args, const DoneFn& fnDone) {
    if (!runStartHooks(caller, LineCommand::StartSingleJob, fnDone)) return;   // 20261015 ZJH 钩子失败 / 状态变了：已回过
    const QStringList lstStations = m_steps.fnJobStations ? m_steps.fnJobStations() : QStringList();   // 20261015 ZJH 参与工位
    if (lstStations.isEmpty()) {   // 20261015 ZJH 一个都没有（只有装配 / 对位驱动的工位）：拒，状态不动
        const QString strWhy = tr("没有能单次运行的工位（装配工位、拍照位置工位、对位位置工位由各自的引擎驱动，不参与单次运行）");   // 20261015 ZJH 拒因
        QZ_LOGI("产线", QStringLiteral("单次运行（%1）没做：%2").arg(lineActorOf(caller), strWhy));   // 20261015 ZJH 记日志（谁发的、为何没做）
        if (fnDone) fnDone(LineResult{false, linecode::kNoSingleStations, strWhy});   // 20261015 ZJH 回「没有参与工位」
        return;   // 20261015 ZJH 已回过
    }
    const LineState eFrom = m_eState;   // 20261015 ZJH 之前（就绪）
    // 20261015 ZJH 迭代参数（设计 R10）：PLC 带的只对这一单；别的来源 = 配方值
    m_vecIter = (caller.eSource == LineSource::Plc && args.bIterRead) ? args.vecIter : QVector<LineIterParam>();
    QString strIterWhy;                                  // 20261015 ZJH 没用上的原因
    const bool bIterOk = applyIterParams(&strIterWhy);   // 20261015 ZJH 设到工位运行器上（起之前）
    const quint32 nJob = m_nNextJobId++;   // 20261015 ZJH 分作业号（进程内递增）
    m_bSingle = true;                      // 20261015 ZJH 单次运行进行中（状态推导不按「装配器在跑」推成运行中）
    m_nJobId = nJob;                       // 20261015 ZJH 运行中作业号
    m_singleCaller = caller;               // 20261015 ZJH 审计用
    m_pResultHub->beginSingle(nJob, preparedRecipeNo(), lstStations, LineJobTag{args.strMeasId, args.strPartId});   // 20261015 ZJH 汇集器开单次作业（之后到的记录归它；Q15a：带测量号 / 零件号）
    bool bOk = false;   // 20261015 ZJH 起没起来
    QString strErr;     // 20261015 ZJH 起不来的原因
    {
        BusyScope scope(this, tr("启动中"));   // 20261015 ZJH 起的过程中算忙（出作用域自动清）
        bOk = m_steps.fnSingleStart(lstStations, &strErr);   // 20261015 ZJH 只起装配器、戳一下（stateAllows 已核过非空）
    }
    if (!bOk) {   // 20261015 ZJH 起失败：撤销这一单的准备并进出错态
        // 20261015 ZJH 起不来：同连续运行的启动失败（步骤已回滚到停着）——作业作废、会话覆盖清掉、进出错态
        m_bSingle = false;   // 20261015 ZJH 不算单次运行中了
        m_nJobId = 0;   // 20261015 ZJH 作业号作废
        m_pResultHub->endJob();   // 20261015 ZJH 汇集器关掉这一单
        m_vecIter.clear();   // 20261015 ZJH 迭代参数作废
        if (m_steps.fnSetIterParams) m_steps.fnSetIterParams({}, nullptr);   // 20261015 ZJH 设空组 = 清掉工位上的会话覆盖
        enterError(strErr, linecode::kStartFailed, caller.eSource);   // 20261015 ZJH 进出错态、等复位
        audit(caller, lineCommandName(LineCommand::StartSingleJob), lineStateName(eFrom), errorTo(strErr));   // 20261015 ZJH 审计：就绪 → 出错
        if (fnDone) fnDone(LineResult{false, linecode::kStartFailed, strErr});   // 20261015 ZJH 回启动失败
        return;   // 20261015 ZJH 已回过
    }
    setState(LineState::SingleExecution);   // 20261015 ZJH 进 72
    flushBusyEnded();                       // 20261015 ZJH 兜底
    m_pSingleTimer->start(m_nSingleTimeoutMs);   // 20261015 ZJH 作业超时
    // 20261015 ZJH 审计：就绪 → 单次运行（写明作业号）
    audit(caller, lineCommandName(LineCommand::StartSingleJob), lineStateName(eFrom),
          QStringLiteral("%1（作业 %2）").arg(lineStateName(m_eState)).arg(nJob));   // i18n: skip（审计）
    // 20261015 ZJH 设计 R3：进 72 就回命令完成（照 MERLIC：回显清零 = 作业已启动）；做完看最近结果号或状态回就绪
    if (!bIterOk) {   // 20261015 ZJH 迭代参数整组没用上：照配方值跑，命令成功但带警告码
        emit warningRaised(tr("迭代参数没用上，照配方值跑：%1").arg(strIterWhy));   // 20261015 ZJH 界面报警提示
        if (fnDone) fnDone(LineResult{true, linecode::kIterParamsRejected, strIterWhy});   // 20261015 ZJH 成功 + 「迭代参数被拒」码
        return;   // 20261015 ZJH 已回过
    }
    if (fnDone) fnDone(LineResult{});   // 20261015 ZJH 回成功（作业已启动）
}

// 20261015 ZJH Q13d：汇集器说这一单并完了（经交接箱排到界面线程）
void LineRuntime::onSingleDone(quint32 nJobId, quint32 nResultId, int nState) {
    if (!m_bSingle || nJobId != m_nJobId) return;   // 20261015 ZJH 不是这一单（超时 / 中止已收过尾，晚到的投递）：不管
    // 20261021 ZJH HC13-P2（评审 A-I2）：这一单正在收尾（超时那条路停装配器时界面线程在局部循环里等，排着的完成回调被投递进来）——不再收第二遍
    if (m_bSingleFinishing) return;
    finishSingle(nResultId, nState);                // 20261015 ZJH 收尾
}

// 20261015 ZJH Q13d：作业超时到点——补「失败」记录后当场收尾
void LineRuntime::onSingleTimeout() {
    if (!m_bSingle || !m_pResultHub) return;   // 20261015 ZJH 已收尾
    if (m_bSingleFinishing) return;            // 20261021 ZJH HC13-P2（评审 A-I2）：正在收尾（同 onSingleDone）
    // 20261015 ZJH 有参与工位没出记录：补一条「失败」（已到的值照填）；不进出错态、不报 PLC 错误码（设计 R4：照 MERLIC 丢帧发「失败」结果）
    // 20261015 ZJH Q13d 评审 A-M1：汇集器说没有在等的单次 = 最后一个工位刚好并完、完成回调已排进界面线程——不报超时，按它实际出的那一条当场收尾
    //（排着的完成回调到时按作业号认出收过尾、不管；不依赖它：回调万一没接上也不会卡在 72）
    if (m_pResultHub->abortSingle(LineResultState::Failed)) {   // 20261015 ZJH 真有在等的单次：已补「失败」，才报超时
        QZ_LOGW("产线", QStringLiteral("单次运行（作业 %1）等了 %2 ms 还有工位没出结果：记为失败").arg(m_nJobId).arg(m_nSingleTimeoutMs));   // 20261015 ZJH 记警告日志
        emit warningRaised(tr("单次运行超时：%1 ms 内有工位没出结果（结果记为失败）").arg(m_nSingleTimeoutMs));   // 20261015 ZJH 界面报警提示
    }
    quint32 nResultId = 0;   // 20261015 ZJH 补出的那一条的号
    const LineResultState eState = m_pResultHub->lastSingle(&nResultId);   // 20261015 ZJH 与状态（补的「失败」或刚好并好的那条）
    finishSingle(nResultId, static_cast<int>(eState));   // 20261015 ZJH 当场收尾（排着的完成回调到时按作业号认出收过尾、不管）
}

// 20261015 ZJH Q13d：单次运行正常收尾（做完 / 超时 / 中止）——停装配器、清作业与迭代参数、回就绪，停止在等就一并回它
void LineRuntime::finishSingle(quint32 nResultId, int nState) {
    // 20261021 ZJH HC13-P2（评审 A-I2）：收尾期间（下面停装配器时界面线程在 ResponsiveWait 的局部循环里等）排进来的完成回调 / 超时 / 别的收尾一律不重入——
    // 原来界面线程被阻塞、回调晚到时 m_bSingle 已经是假；现在局部循环会把它投递进来，第二遍收尾会提前发「就绪」、审计记两条
    if (m_bSingleFinishing) return;
    struct FinishingScope {   // 20261021 ZJH 不论怎么出去都清
        bool& b;              // 20261031 ZJH 收尾标记（引用宿主成员）
        explicit FinishingScope(bool& r) : b(r) { b = true; }  // 20261031 ZJH 进作用域置真
        ~FinishingScope() { b = false; }                       // 20261031 ZJH 出作用域清掉
    } finishing(m_bSingleFinishing);      // 20261031 ZJH 套住整个收尾过程
    m_pSingleTimer->stop();               // 20261015 ZJH 不再等
    m_eLastSingleOutcome = static_cast<LineResultState>(nState);   // 20261015 ZJH Q13d 评审 A-M8：记下怎么收的尾（发状态之前记好：界面刷新时读得到）
    const LineState eFrom = m_eState;     // 20261015 ZJH 之前（单次运行）
    {
        BusyScope scope(this, tr("停止中"));   // 20261015 ZJH 停的过程中算忙（出作用域自动清）
        if (m_steps.fnSingleStop) m_steps.fnSingleStop();   // 20261015 ZJH 停装配器
    }
    m_bSingle = false;   // 20261015 ZJH 单次运行结束
    m_nJobId = 0;        // 20261015 ZJH 没有作业了
    m_vecIter.clear();   // 20261015 ZJH 迭代参数只对这一单
    if (m_steps.fnSetIterParams) m_steps.fnSetIterParams({}, nullptr);   // 20261015 ZJH 会话覆盖清掉（下一次起之前也会重设，这里先清干净）
    const bool bStopWaited = m_bSingleStopping;   // 20261015 ZJH 停止在等这一单
    m_bSingleStopping = false;                    // 20261015 ZJH 先清再回调（回调里看到的已经不忙）
    DoneFn fnStop = std::move(m_fnSingleStopDone);   // 20261015 ZJH 取出
    m_fnSingleStopDone = nullptr;   // 20261015 ZJH 移走后显式置空（只回一次）
    settleAssembled();   // 20261015 ZJH 就绪（没工位 = 未装配）
    flushBusyEnded();    // 20261015 ZJH 兜底
    const QString strResult = QStringLiteral("结果 %1：%2").arg(nResultId).arg(lineResultStateName(static_cast<LineResultState>(nState)));   // i18n: skip（审计）
    audit(m_singleCaller, QStringLiteral("单次运行完成"), lineStateName(eFrom), QStringLiteral("%1（%2）").arg(lineStateName(m_eState), strResult));   // i18n: skip
    if (bStopWaited) {   // 20261015 ZJH 停止（8）在等：这一单做完了，回它
        audit(m_singleStopCaller, lineCommandName(LineCommand::Stop), lineStateName(eFrom), lineStateName(m_eState));   // 20261015 ZJH 停止命令的审计记在发停止的人头上
        if (fnStop) fnStop(LineResult{});   // 20261015 ZJH 回停止成功
    }
}

// 20261015 ZJH Q13d：单次运行被别的动作打断（停机 / 复位 / 换型 / 退出）——补「已中止」、清标记；不停装配器（调用方接着停）
void LineRuntime::abandonSingle() {
    if (!m_bSingle) return;   // 20261015 ZJH 没有在跑的单次
    m_pSingleTimer->stop();   // 20261015 ZJH 不再等
    if (m_pResultHub) m_pResultHub->abortSingle(LineResultState::Aborted);   // 20261015 ZJH 补一条「已中止」（已到的值照填）
    quint32 nResultId = 0;   // 20261015 ZJH 审计写明结果号
    // 20261015 ZJH Q13d 评审 A-M1：按这一单实际出的那条（刚好已并好时是「已完成」）
    const LineResultState eDone = m_pResultHub ? m_pResultHub->lastSingle(&nResultId) : LineResultState::Aborted;
    m_eLastSingleOutcome = LineResultState::Aborted;   // 20261015 ZJH Q13d 评审 A-M8：被打断（停机 / 复位 / 换型 / 退出）——界面不留判定块（刚好已并好也按打断算：线是被别的命令停的）
    m_bSingle = false;   // 20261015 ZJH 清标记（装配器由调用方接着停）
    m_nJobId = 0;   // 20261015 ZJH 没有作业了
    m_vecIter.clear();   // 20261015 ZJH 迭代参数只对这一单
    if (m_steps.fnSetIterParams) m_steps.fnSetIterParams({}, nullptr);   // 20261015 ZJH 会话覆盖清掉
    // 20261015 ZJH 审计：单次运行 → 结果号与实际状态
    audit(m_singleCaller, QStringLiteral("单次运行完成"), lineStateName(LineState::SingleExecution),
          QStringLiteral("结果 %1：%2").arg(nResultId).arg(lineResultStateName(eDone)));   // i18n: skip
    if (m_bSingleStopping) {   // 20261015 ZJH 停止在等：一并回（线也停了）
        m_bSingleStopping = false;   // 20261015 ZJH 先清再回调（回调里看到的已经不忙）
        DoneFn fnStop = std::move(m_fnSingleStopDone);   // 20261015 ZJH 取出挂着的停止回调
        m_fnSingleStopDone = nullptr;   // 20261015 ZJH 移走后显式置空（只回一次）
        if (fnStop) fnStop(LineResult{});   // 20261015 ZJH 回停止成功
    }
}

// 20261015 ZJH Q13d：把 m_vecIter 设到工位运行器上当会话覆盖；返回真 = 设上了（空组也算），假 = 整组作废、原因写进 pWhy
bool LineRuntime::applyIterParams(QString* pWhy) {
    if (!m_steps.fnSetIterParams) {   // 20261015 ZJH 没接：带了迭代参数就算没用上
        if (m_vecIter.isEmpty()) return true;   // 20261015 ZJH 本来就没带：不算没用上
        if (pWhy) *pWhy = tr("迭代参数能力没接上");   // 20261015 ZJH 写原因
        m_vecIter.clear();   // 20261015 ZJH 作废
        return false;   // 20261015 ZJH 没用上
    }
    QString strWhy;   // 20261015 ZJH 没用上的原因
    if (m_steps.fnSetIterParams(m_vecIter, &strWhy)) return true;   // 20261015 ZJH 设上了（空组 = 清）
    QZ_LOGW("产线", QStringLiteral("迭代参数没用上（整组作废，照配方值跑）：%1").arg(strWhy));   // 20261015 ZJH 记警告日志
    m_vecIter.clear();   // 20261015 ZJH 作废（步骤已清掉旧的会话覆盖）
    if (pWhy) *pWhy = strWhy;   // 20261015 ZJH 原因交给调用方（报警 / 回警告码）
    return false;   // 20261015 ZJH 没用上
}

// 20261015 ZJH Q13d：按状态跟着开 / 关连续作业（进运行中分作业号并通知汇集器，离开运行中结束作业）
void LineRuntime::syncJob() {
    const bool bRunning = m_eState == LineState::Running;   // 20261015 ZJH 连续运行中
    if (bRunning && !m_bContJob) {   // 20261015 ZJH 进运行中：开一个连续作业（不论谁起的：界面、PLC、开机、重装 / 换型后自动恢复）
        m_bContJob = true;   // 20261015 ZJH 连续作业已开
        m_nJobId = m_nNextJobId++;   // 20261015 ZJH 分作业号（进程内递增）
        if (m_pResultHub) m_pResultHub->beginContinuous(m_nJobId, preparedRecipeNo(), m_steps.fnJobStations ? m_steps.fnJobStations() : QStringList(), m_pendingTag);   // 20261015 ZJH 汇集器开连续作业（带配方号与参与工位；Q15a：启动命令带的测量号 / 零件号）
        m_pendingTag = LineJobTag();   // 20261020 ZJH Q15a：用过就清（自动恢复 / 开机起的连续作业不带上一次的号）
    } else if (!bRunning && m_bContJob) {   // 20261015 ZJH 离开运行中：结束这个作业
        m_bContJob = false;   // 20261015 ZJH 连续作业已关
        if (!m_bSingle) m_nJobId = 0;   // 20261015 ZJH （单次运行有自己的作业号，不动）
        if (m_pResultHub) m_pResultHub->endJob();   // 20261015 ZJH 汇集器结束这个作业
    }
}

// 20261031 ZJH 停止或中止：单次运行中按单次处理，连续运行按是否要等动作做完分别处理
void LineRuntime::doStop(const LineCaller& caller, bool bGraceful, const DoneFn& fnDone) {
    m_vecIter.clear();   // 20261015 ZJH Q13d：命令停线之后迭代参数作废（下一次启动按那条命令带的）
    if (m_bSingle) {   // 20261015 ZJH Q13d：单次运行中（设计 R4）
        if (bGraceful) {   // 20261015 ZJH 停止 = 等这一单做完（或作业超时）再回就绪（照 MERLIC 做完当前迭代）
            m_bSingleStopping = true;     // 20261015 ZJH 算忙
            m_singleStopCaller = caller;  // 20261015 ZJH 审计
            m_fnSingleStopDone = fnDone;  // 20261015 ZJH 收尾时回
            emit stateChanged();          // 20261015 ZJH 忙了（停止中）
            return;   // 20261015 ZJH 先不回：等 finishSingle / abandonSingle 回
        }
        // 20261015 ZJH 中止 = 立即：这一单补一条「已中止」，停 → 就绪
        // 20261015 ZJH Q13d 评审 A-M1：刚好已经并好（abortSingle 返回假）时按汇集器实际出的那一条收尾——审计不把「已完成」写成「已中止」
        quint32 nResultId = 0;                                       // 20261015 ZJH 这一单的结果号
        LineResultState eState = LineResultState::Aborted;          // 20261015 ZJH 与状态
        if (m_pResultHub) {   // 20261015 ZJH 接了汇集器：以它的记录为准
            m_pResultHub->abortSingle(LineResultState::Aborted);    // 20261015 ZJH 还在等就补「已中止」
            eState = m_pResultHub->lastSingle(&nResultId);          // 20261015 ZJH 这一单实际出的那条（补的或刚好并好的）
        }
        finishSingle(nResultId, static_cast<int>(eState));   // 20261015 ZJH 当场收尾：停装配器、回就绪
        audit(caller, lineCommandName(LineCommand::Abort), lineStateName(LineState::SingleExecution), lineStateName(m_eState));   // 20261015 ZJH 审计：单次运行 → 就绪
        if (fnDone) fnDone(LineResult{});   // 20261015 ZJH 回中止成功
        return;   // 20261015 ZJH 已回过
    }
    const bool bWait = bGraceful && m_steps.fnBusyAction && !m_steps.fnBusyAction().isEmpty();   // 20261019 ZJH Q13f 评审 A-M7：要不要等动作做完（先判、再带从机停）
    // 20261019 ZJH Q13f 评审 A-M7：要等的话先让装配工位不接新命令——带从机停最多要等 300 ms，原来这段时间装配工位还在接 PLC / 机器人的新命令、把等待拉长
    if (bWait && m_steps.fnQuiesce) m_steps.fnQuiesce();   // 20261015 ZJH 装配工位不接新命令
    leaveRunning();   // 20261018 ZJH Q13f-T2（设计 R6）：要离开连续运行——先带从机停（优雅停止也在等之前发：从机按自己的优雅停止收尾）
    // 20261015 ZJH 优雅停止且有动作在跑：不接新命令 → 定时器等它做完（界面线程不阻塞）
    if (bWait) {  // 20261019 ZJH 要等：进优雅停止的等待
        m_bGraceful = true;                            // 20261015 ZJH 开始等
        m_graceCaller = caller;                        // 20261015 ZJH 谁下的停止
        m_fnGraceDone = fnDone;                        // 20261015 ZJH 等完调
        m_graceClock.start();                          // 20261015 ZJH 计时
        // 20261031 ZJH 记下等的是哪个动作、最多等多久
        QZ_LOGI("产线", QStringLiteral("停止：等「%1」的动作做完（最多 %2 ms）").arg(m_steps.fnBusyAction()).arg(m_nGraceLimitMs));
        emit stateChanged();                           // 20261015 ZJH 忙了（停止中）
        m_pGraceTimer->start(m_nBusyPollMs);           // 20261015 ZJH 开始查
        return;  // 20261031 ZJH 先不回：等动作做完再回
    }
    const LineState eFrom = m_eState;   // 20261015 ZJH 停之前
    {
        BusyScope scope(this, tr("停止中"));       // 20261031 ZJH 停的过程中算忙（出作用域自动清）
        if (m_steps.fnStop) m_steps.fnStop();   // 20261015 ZJH 停（中止在跑的动作）
    }
    settleAssembled();   // 20261015 ZJH 停着：就绪（没工位 = 未装配）
    flushBusyEnded();    // 20261015 ZJH 兜底
    // 20261031 ZJH 审计：按优雅停止或中止记，从之前状态到当前状态
    audit(caller, lineCommandName(bGraceful ? LineCommand::Stop : LineCommand::Abort), lineStateName(eFrom), lineStateName(m_eState));
    if (fnDone) fnDone(LineResult{});  // 20261031 ZJH 回成功
}

// 20261031 ZJH 优雅停止的定时查询：动作做完或等超时就收尾
void LineRuntime::onGracefulTick() {
    if (!m_bGraceful) {   // 20261015 ZJH 已收尾（退出时当场收的）
        m_pGraceTimer->stop();  // 20261031 ZJH 停查询定时器
        return;                 // 20261031 ZJH 已收过尾
    }
    // 20261015 ZJH 动作做完了 → 停；没做完但等够了 → 按中止停并报警告
    const bool bIdle = !m_steps.fnBusyAction || m_steps.fnBusyAction().isEmpty();
    const bool bTimedOut = !bIdle && m_graceClock.elapsed() >= m_nGraceLimitMs;  // 20261031 ZJH 没做完且等够了才算超时
    if (bIdle || bTimedOut) finishGracefulStop(bTimedOut);                       // 20261031 ZJH 做完或超时：收尾
}

// 20261031 ZJH 优雅停止收尾：停线、回就绪，按是否超时或退出带警告码，审计并回调
void LineRuntime::finishGracefulStop(bool bTimedOut, bool bByExit) {
    m_pGraceTimer->stop();               // 20261015 ZJH 不再查
    const LineState eFrom = m_eState;    // 20261015 ZJH 停之前（运行中）
    // 20261015 ZJH Q13a 评审 A-M2：此刻动作还在不在跑（退出时还在跑的，下面的 fnStop 会中止它）
    const bool bActionLeft = m_steps.fnBusyAction && !m_steps.fnBusyAction().isEmpty();
    {
        BusyScope scope(this, tr("停止中"));       // 20261031 ZJH 停的过程中算忙（出作用域自动清）
        if (m_steps.fnStop) m_steps.fnStop();   // 20261015 ZJH 停（超时的话在跑的动作在这里被中止）
    }
    m_bGraceful = false;   // 20261015 ZJH 等完了（先清再回调：回调里看到的已经不忙）
    settleAssembled();     // 20261015 ZJH 就绪 / 未装配
    LineResult res;        // 20261015 ZJH 结果：超时 = 成功但带警告码（线已停）
    QString strTo = lineStateName(m_eState);   // 20261015 ZJH 审计的「到」
    if (bTimedOut) {       // 20261031 ZJH 等超时：线已停，带警告码
        res.nError = linecode::kStopTimeout;      // 20261031 ZJH 停止超时警告码
        res.strWhy = tr("等了 %1 ms 动作还没做完：已中止并停线").arg(m_nGraceLimitMs);  // 20261031 ZJH 给调用方的说明
        strTo += QStringLiteral("（等动作超时，已中止）");   // i18n: skip
        QZ_LOGW("产线", QStringLiteral("停止时等动作超时（%1 ms），已中止").arg(m_nGraceLimitMs));  // 20261031 ZJH 记警告日志
    } else if (bByExit && bActionLeft) {          // 20261031 ZJH 退出时动作还没做完
        // 20261015 ZJH Q13a 评审 B-M7 / A-M2：退出时动作还没做完——当场按中止停（在跑的动作被中止）：与超时同一个警告码（线已停），审计写明
        res.nError = linecode::kStopTimeout;
        res.strWhy = tr("程序退出时动作还没做完：已中止并停线");  // 20261031 ZJH 给调用方的说明
        strTo += QStringLiteral("（退出时中止）");   // i18n: skip
        QZ_LOGW("产线", QStringLiteral("退出时停止还在等动作做完：已按中止停线"));  // 20261031 ZJH 记警告日志
    }
    audit(m_graceCaller, lineCommandName(LineCommand::Stop), lineStateName(eFrom), strTo);  // 20261031 ZJH 审计记在下停止的那个调用者头上
    DoneFn fn = std::move(m_fnGraceDone);   // 20261015 ZJH 取出再调（回调里可能又下命令）
    m_fnGraceDone = nullptr;                // 20261031 ZJH 移走后显式置空（只回一次）
    flushBusyEnded();                       // 20261015 ZJH 兜底（上面 settleAssembled 已经带着最终状态发过一次）
    if (fn) fn(res);                        // 20261031 ZJH 回结果
}

// 20261031 ZJH 停机：中止单次运行、带从机停、停线并释放资源，进停机态等复位
void LineRuntime::doHalt(const LineCaller& caller, const DoneFn& fnDone) {
    const LineState eFrom = m_eState;   // 20261015 ZJH 停机之前
    abandonSingle();     // 20261015 ZJH Q13d：单次运行中先中止这一单（装配器下面一起停、放掉）
    m_vecIter.clear();   // 20261015 ZJH Q13d：停机之后迭代参数作废
    leaveRunning();      // 20261018 ZJH Q13f-T2（设计 R6）：在连续运行就先带从机停
    {
        BusyScope scope(this, tr("停机中"));  // 20261031 ZJH 停机过程中算忙（出作用域自动清）
        // 20261015 ZJH 停 + 释放资源；没注入释放就只停
        if (m_steps.fnRelease) m_steps.fnRelease();
        else if (m_steps.fnStop) m_steps.fnStop();  // 20261031 ZJH 没注入释放就只停
    }
    setState(LineState::Halted);   // 20261015 ZJH 停机：等复位
    flushBusyEnded();              // 20261015 ZJH 兜底（已经在停机态时 setState 不发）
    // 20261031 ZJH 审计：之前状态 到 停机
    audit(caller, lineCommandName(LineCommand::Halt), lineStateName(eFrom), lineStateName(m_eState));
    if (fnDone) fnDone(LineResult{});  // 20261031 ZJH 回成功
}

// 20261031 ZJH 复位：中止单次运行、带从机停、按方案当前内容重装，装上回就绪，装不上仍出错
void LineRuntime::doReset(const LineCaller& caller, const DoneFn& fnDone) {
    const LineState eFrom = m_eState;   // 20261015 ZJH 复位之前
    abandonSingle();     // 20261015 ZJH Q13d：单次运行中先中止这一单（装配器下面一起停、重装）
    m_vecIter.clear();   // 20261015 ZJH Q13d：复位之后迭代参数作废
    leaveRunning();      // 20261018 ZJH Q13f-T2（设计 R6）：在连续运行就先带从机停（复位之后停着，从机不该还跑）
    bool bOk = true;                    // 20261015 ZJH 装没装上
    QString strErr;                     // 20261015 ZJH 装不上的原因
    {
        BusyScope scope(this, tr("复位中"));               // 20261031 ZJH 复位过程中算忙（出作用域自动清）
        // 20261015 ZJH 先停（幂等）。Q13a 评审 A-I4：复位要重新装配，停法同重装——对位交给拆工位钩子（在途指令把失败回给 PLC，不急停）
        stopForRebuild();
        setState(LineState::Preoperational);            // 20261015 ZJH 照 MERLIC：复位经启动中
        if (m_steps.fnAssemble) bOk = m_steps.fnAssemble(&strErr);   // 20261015 ZJH 重新装配
        if (bOk) noteAssembled();                       // 20261015 ZJH 欠的重装都还了
    }
    if (!bOk) {  // 20261031 ZJH 装不上
        enterError(strErr, linecode::kAssembleFailed, caller.eSource);   // 20261015 ZJH 装不上：仍出错
        audit(caller, lineCommandName(LineCommand::Reset), lineStateName(eFrom), errorTo(strErr));  // 20261031 ZJH 审计：之前状态 到 出错
        if (fnDone) fnDone(LineResult{false, linecode::kAssembleFailed, strErr});                   // 20261031 ZJH 回装配失败
        return;          // 20261031 ZJH 已回过
    }
    settleAssembled();   // 20261015 ZJH 就绪 / 未装配（复位不起线，照 MERLIC）
    flushBusyEnded();    // 20261015 ZJH 兜底
    // 20261031 ZJH 审计：之前状态 到 就绪或未装配
    audit(caller, lineCommandName(LineCommand::Reset), lineStateName(eFrom), lineStateName(m_eState));
    if (fnDone) fnDone(LineResult{});  // 20261031 ZJH 回成功
}

// ---------------------------------------------------------------------------
// 配方（Q13b 设计 R2）
// ---------------------------------------------------------------------------

namespace {   // 20261015 ZJH 本文件内部用
// 20261015 ZJH 本作用域里的审计记在给定的执行者头上（同 08 层的 ScopedAuditActor；01 不认识那一层，这里照做一份）
class AuditActorScope {
public:
    explicit AuditActorScope(const QString& strActor) : m_strPrev(foundation::Audit::user()) { foundation::Audit::setUser(strActor); }   // 20261015 ZJH 记下原来的、换成给定的执行者
    ~AuditActorScope() { foundation::Audit::setUser(m_strPrev); }   // 20261015 ZJH 换回原来的
    AuditActorScope(const AuditActorScope&) = delete;   // 20261015 ZJH 不拷贝
    AuditActorScope& operator=(const AuditActorScope&) = delete;   // 20261015 ZJH 不赋值

private:
    QString m_strPrev;   // 20261015 ZJH 进作用域前的审计用户
};
}   // namespace

int LineRuntime::preparedRecipeNo() const {   // 20261015 ZJH 见头文件
    // 20261015 ZJH 卸载了 / 没接换型管理器：0。Q13b 评审 A-Q1：停机态同卸载（相机、IO、通道都放了）也报 0
    if (m_bUnprepared || m_eState == LineState::Halted || !m_pRecipeMgr) return 0;
    return m_pRecipeMgr->currentPlcRecipeNo();   // 20261015 ZJH 不在方案库里、撞号的临时号都是 0（Q13b 评审 A-C1）
}

void LineRuntime::doPrepare(const LineCaller& caller, const LineArgs& args, const DoneFn& fnDone) {   // 20261015 ZJH 见头文件（设计 R2）
    // 20261015 ZJH 从机（0x2205）与没接换型管理器（0x2405）已在 stateAllows 里先拒（Q13b 评审 A-M1 / B-M2）
    const LineState eFrom = m_eState;   // 20261015 ZJH 准备之前
    // 20261015 ZJH 拒的统一写法：只记日志、回错误码。Q13b 评审 B-M8：没动产线的拒绝不记审计（同 submit 里的准拒；原来记「出错：…」，读着像产线进了出错态）
    const auto refuse = [&](quint32 nCode, const QString& strWhy) {
        QZ_LOGI("产线", QStringLiteral("准备配方（%1）没做：%2").arg(lineActorOf(caller), strWhy));   // 20261015 ZJH 留痕
        if (fnDone) fnDone(LineResult{false, nCode, strWhy});   // 20261015 ZJH 回给下命令的一方
    };
    if (!args.bRecipeIdInUse) return refuse(linecode::kRecipeUnknown, tr("准备配方要带配方号（B+1 = 1，号写在 B+2..3）"));   // 20261015 ZJH 没给号：0x2201
    const int nNo = args.nRecipeId;   // 20261015 ZJH 要准备的配方号
    // 20261015 ZJH Q13b 评审 A-Q3：号不在方案库里先重扫一次（几十毫秒）——上次扫描之后才拷进来的配方，不必等人打开配方管理或重启才换得到
    if (indexOfRecipeNo(m_pRecipeMgr->recipes(), nNo) < 0 && !m_pRecipeMgr->recipeDir().isEmpty()) m_pRecipeMgr->rescan(m_pRecipeMgr->recipeDir());
    if (indexOfRecipeNo(m_pRecipeMgr->recipes(), nNo) < 0) return refuse(linecode::kRecipeUnknown, tr("方案库里没有 %1 号配方").arg(nNo));   // 20261015 ZJH 重扫之后仍没有：0x2201
    // 20261015 ZJH Q13b 评审 A-C1：撞号的那一份用的是临时号（不写进文件、下次扫描可能变）——PLC 不能按它换
    // 20261018 ZJH Q13e-T1：PLC / IO 都只按号换，说法跟着来源
    if (!m_pRecipeMgr->plcRecipeNoUsable(nNo)) return refuse(linecode::kRecipeUnknown, tr("%1 号是撞号配方的临时号，%2 不能按它换：先在配方管理里处理撞号").arg(nNo).arg(lineActorOf(LineCaller{caller.eSource, QString()})));
    const AuditActorScope actor(lineActorOf(caller));   // 20261015 ZJH 换型管理器记的审计（切换方案 / 换型失败）也记在这条命令的执行者头上
    if (nNo == m_pRecipeMgr->currentRecipeNo()) {   // 20261015 ZJH 就是当前这一份
        // 20261015 ZJH 就是当前这一份：已经装好（就绪）→ 成功、不重装（照 MERLIC：早已准备好）
        if (!m_bUnprepared && m_eState == LineState::Ready) {
            audit(caller, lineCommandName(LineCommand::PrepareRecipe), lineStateName(eFrom), lineStateName(m_eState));   // 20261015 ZJH 审计：从哪个状态到哪个状态
            if (fnDone) fnDone(LineResult{});   // 20261015 ZJH 成功、什么都没动
            return;   // 20261015 ZJH 到此结束
        }
        // 20261015 ZJH 卸载了 / 未装配：按方案当前内容装（不读盘——内存里那份可能有热改过的参数）
        bool bOk = true;   // 20261015 ZJH 装没装上
        QString strErr;    // 20261015 ZJH 装不上的原因
        {
            BusyScope scope(this, tr("准备中"));   // 20261015 ZJH 忙：准备中
            if (m_steps.fnAssemble) bOk = m_steps.fnAssemble(&strErr);   // 20261015 ZJH 按方案装配
            if (bOk) noteAssembled();   // 20261015 ZJH 卸载态到此结束
        }
        if (!bOk) {   // 20261015 ZJH 装不上
            enterError(strErr, linecode::kAssembleFailed, caller.eSource);   // 20261015 ZJH 装不上：出错（随命令报，不当自发错误）
            audit(caller, lineCommandName(LineCommand::PrepareRecipe), lineStateName(eFrom), errorTo(strErr));   // 20261015 ZJH 审计：没成，写明原因
            if (fnDone) fnDone(LineResult{false, linecode::kAssembleFailed, strErr});   // 20261015 ZJH 回给下命令的一方：失败与错误码
            return;   // 20261015 ZJH 到此结束
        }
        settleAssembled();   // 20261015 ZJH 就绪 / 未装配
        flushBusyEnded();    // 20261015 ZJH 兜底
        audit(caller, lineCommandName(LineCommand::PrepareRecipe), lineStateName(eFrom), lineStateName(m_eState));   // 20261015 ZJH 审计：从哪个状态到哪个状态
        if (fnDone) fnDone(LineResult{});   // 20261015 ZJH 成功
        return;   // 20261015 ZJH 到此结束
    }
    // 20261015 ZJH 别的号：经换型管理器换（停着换、换完停着；读不进 / 预检不过不停线）。换型期间的出错算在这条命令头上
    m_bSwitchByCommand = true;    // 20261015 ZJH onSwitching 按它把出错算在命令头上
    m_switchCaller = caller;      // 20261015 ZJH 那条命令的调用者
    QString strErr;               // 20261015 ZJH 没换成的原因
    const bool bOk = m_pRecipeMgr->switchTo(nNo, &strErr, RecipeManager::UnsavedPolicy::SaveFirst);   // 20261015 ZJH 换型（脏则先存）
    m_bSwitchByCommand = false;   // 20261015 ZJH 换型结束（switching(false) 已在 switchTo 里发过）
    if (bOk) {   // 20261015 ZJH 换成了
        audit(caller, lineCommandName(LineCommand::PrepareRecipe), lineStateName(eFrom), lineStateName(m_eState));   // 20261015 ZJH 审计：从哪个状态到哪个状态
        if (fnDone) fnDone(LineResult{});   // 20261015 ZJH 换成了
        return;   // 20261015 ZJH 到此结束
    }
    // 20261015 ZJH 按败在哪一步回码：读不进 / 预检不过 0x2202（线没停）、存不下 0x2203、号没了 0x2201、装配 / 起不来 0x2111（已回滚；回滚也败则已进出错态）
    quint32 nCode = linecode::kAssembleFailed;   // 20261015 ZJH 缺省按装配失败
    switch (m_pRecipeMgr->lastSwitchFailure()) {   // 20261015 ZJH 败在哪一步
        case RecipeManager::SwitchFailure::Save:     nCode = linecode::kRecipeSaveFailed; break;   // 20261015 ZJH 存不下
        case RecipeManager::SwitchFailure::Load:   // 20261015 ZJH 读不进
        case RecipeManager::SwitchFailure::Precheck: nCode = linecode::kRecipeLoadFailed; break;   // 20261015 ZJH 读不进 / 预检不过
        case RecipeManager::SwitchFailure::Unknown:  nCode = linecode::kRecipeUnknown; break;      // 20261015 ZJH 号没了
        case RecipeManager::SwitchFailure::NotReady: nCode = linecode::kNotSupported; break;       // 20261015 ZJH 换型能力没注全
        case RecipeManager::SwitchFailure::Stop:     nCode = linecode::kNotExecutable; break;      // 20261015 ZJH 停不下来
        case RecipeManager::SwitchFailure::None:   // 20261015 ZJH （不会走到：失败时总有种类）
        case RecipeManager::SwitchFailure::Build:   // 20261015 ZJH 装配失败
        case RecipeManager::SwitchFailure::Start:    nCode = linecode::kAssembleFailed; break;     // 20261015 ZJH 装配 / 起不来
    }
    audit(caller, lineCommandName(LineCommand::PrepareRecipe), lineStateName(eFrom), errorTo(strErr));   // 20261015 ZJH 审计：没成，写明原因
    // 20261015 ZJH Q13b 评审 A-M5 / B-Q3：没进出错态的失败（原配方照旧 / 已回滚）本机也要看得到——进报警台账（警告）；进了出错态的已由 errorRaised 报过
    // 20261018 ZJH Q13e-T1：PLC / IO 都会发准备配方，告警写明是谁
    if (m_eState != LineState::Error) emit warningRaised(tr("%1 准备 %2 号配方没成：%3").arg(lineActorOf(LineCaller{caller.eSource, QString()})).arg(nNo).arg(strErr));
    if (fnDone) fnDone(LineResult{false, nCode, strErr});   // 20261015 ZJH 回给下命令的一方
}

void LineRuntime::doUnprepare(const LineCaller& caller, const DoneFn& fnDone) {   // 20261015 ZJH 见头文件（设计 R2）
    // 20261015 ZJH 从机（0x2205）已在 stateAllows 里先拒（Q13b 评审 A-M1 / B-M2）
    const LineState eFrom = m_eState;   // 20261015 ZJH 卸载之前
    // 20261019 ZJH Q13f 评审 A-M9 / B-M2：这里原来也调 leaveRunning——卸载只在就绪 / 未装配时收（stateAllows），永远走不到，删了
    {
        BusyScope scope(this, tr("卸载中"));   // 20261015 ZJH 忙：卸载中
        // 20261015 ZJH 同停机的释放：停 + 放掉相机、IO、运动设备、通道（照 MERLIC：Ready →UnprepareRecipe→ Initialized）
        if (m_steps.fnRelease) m_steps.fnRelease();
        else if (m_steps.fnStop) m_steps.fnStop();   // 20261015 ZJH 没注入释放就只停
    }
    m_bUnprepared = true;                 // 20261015 ZJH 卸载态：重装 / 欠装补做 / 主从推送都不装
    setState(LineState::Initialized);     // 20261015 ZJH 未装配（状态码 24）
    flushBusyEnded();                     // 20261015 ZJH 兜底（已经是未装配时 setState 不发）
    audit(caller, lineCommandName(LineCommand::UnprepareRecipe), lineStateName(eFrom), QStringLiteral("未装配（已卸载）"));   // i18n: skip（审计）
    if (fnDone) fnDone(LineResult{});     // 20261015 ZJH 成功
}

// ---------------------------------------------------------------------------
// 开机与重装（设计 §3.2、§3.4）
// ---------------------------------------------------------------------------

bool LineRuntime::boot(bool bAutoStart, QString* pErr) {
    const LineCaller caller{LineSource::Boot, QString()};   // 20261015 ZJH 记在「系统」头上
    // 20261015 ZJH Q13a 评审疑点 Q2：受 PLC 控制时开机停在就绪、等 PLC 下启动（照 MERLIC：RTE 开机准备好配方停在 Ready）——
    // 不然 PLC 开机第一条「启动」会收 0x2402（已经在跑）。「启动后自动运行」设置只管本机直接控制的现场
    // 20261018 ZJH Q13e-T1：IO 控制线同理（只用 IO 线的现场用「启动」输入或单次运行起线）
    if (bAutoStart && remoteControlled()) {
        QZ_LOGI("产线", QStringLiteral("受 %1 控制：开机不自动运行（等 %1 的启动命令）").arg(remoteSourcesOf(m_nRemoteMask, false)));   // 20261018 ZJH 日志写明此刻的控制方
        bAutoStart = false;  // 20261031 ZJH 受控：不自动运行
    }
    setState(LineState::Preoperational);                   // 20261015 ZJH 启动中
    bool bOk = true;                                        // 20261015 ZJH 装没装上
    QString strErr;                                         // 20261015 ZJH 原因
    {
        BusyScope scope(this, tr("启动中"));                   // 20261031 ZJH 装配过程中算忙（出作用域自动清）
        if (m_steps.fnAssemble) bOk = m_steps.fnAssemble(&strErr);   // 20261015 ZJH 装配
        if (bOk) noteAssembled();  // 20261031 ZJH 欠的重装都还了
    }
    if (!bOk) {                    // 20261031 ZJH 装不上
        // 20261015 ZJH 装不上：进出错态（界面照常起来，用户复位 / 换型 / 查设备），不退出
        enterError(strErr, linecode::kAssembleFailed, LineSource::Boot);
        audit(caller, QStringLiteral("产线开机"), lineStateName(LineState::Preoperational), errorTo(strErr));   // i18n: skip
        if (pErr) *pErr = strErr;  // 20261031 ZJH 原因交给调用方
        return false;              // 20261031 ZJH 开机失败
    }
    settleAssembled();   // 20261015 ZJH 就绪 / 未装配
    flushBusyEnded();    // 20261015 ZJH 兜底（开机前就是这个状态时 setState 不发）
    // 20261015 ZJH 不自动运行，或没有工位：停在这里
    if (!bAutoStart || m_eState != LineState::Ready) {
        audit(caller, QStringLiteral("产线开机"), lineStateName(LineState::Preoperational), lineStateName(m_eState));   // i18n: skip
        return true;          // 20261031 ZJH 开机完成
    }
    {
        QString strGateWhy;   // 20261027 ZJH A4-4：启动闸关着——停在就绪、报警告（不算开机失败）
        if (!startGateAllows(&strGateWhy)) {  // 20261031 ZJH 闸关着
            emit warningRaised(tr("开机没有自动运行：%1").arg(strGateWhy));  // 20261031 ZJH 界面报警提示
            audit(caller, QStringLiteral("产线开机"), lineStateName(LineState::Preoperational), lineStateName(m_eState));   // i18n: skip
            return true;                      // 20261031 ZJH 开机本身算成功
        }
    }
    {
        BusyScope scope(this, tr("启动中"));  // 20261031 ZJH 起的过程中算忙（出作用域自动清）
        bOk = m_steps.fnStart ? m_steps.fnStart(true, &strErr) : false;   // 20261015 ZJH 自动运行
        if (!m_steps.fnStart) strErr = tr("启动能力没接上");                     // 20261031 ZJH 没注入启动步骤：写明原因
    }
    if (!bOk) {  // 20261031 ZJH 起不来
        enterError(strErr, linecode::kStartFailed, LineSource::Boot);   // 20261015 ZJH 起不来：出错态
        audit(caller, QStringLiteral("产线开机"), lineStateName(LineState::Preoperational), errorTo(strErr));   // i18n: skip
        if (pErr) *pErr = strErr;   // 20261031 ZJH 原因交给调用方
        return false;               // 20261031 ZJH 开机失败
    }
    setState(LineState::Running);   // 20261015 ZJH 起来了
    flushBusyEnded();               // 20261015 ZJH 兜底
    audit(caller, QStringLiteral("产线开机"), lineStateName(LineState::Preoperational), lineStateName(m_eState));   // i18n: skip
    return true;                    // 20261031 ZJH 开机并自动运行了
}

// 20261031 ZJH 按方案当前内容重装产线，按策略决定装完起不起，出错进出错态
bool LineRuntime::reassemble(const LineCaller& caller, ReassemblePolicy ePolicy, bool bStartAlign, QString* pErr) {
    // 20261015 ZJH 退出之后、或另一个生命周期动作进行中：不重装（嵌套事件循环里排进来的那种也拒）
    if (m_bShutdown || busy()) {
        if (pErr) *pErr = m_bShutdown ? tr("程序正在退出") : tr("忙：%1").arg(busyWhat());  // 20261031 ZJH 拒因：退出中或忙
        return false;  // 20261031 ZJH 没装
    }
    // 20261015 ZJH Q13a 评审 B-I3：启动前钩子里来的重装，出错与审计算在那条启动命令的调用者头上（PLC 的启动只报一遍、原因 5）
    const LineCaller effCaller = m_bInStartHook ? m_hookCaller : caller;
    // 20261015 ZJH Q13a 评审 A-M4 / B-I4：停机中（PLC 或菜单让视觉放掉了相机、IO、通道）不装——改动已在方案里，复位时按方案当前内容装配；
    // 停机之后只有复位能回来（取舍 T2；照 MERLIC：Halted 只认 Reset）
    if (m_eState == LineState::Halted) {
        // 20261031 ZJH 记日志：停机中不装
        QZ_LOGI("产线", QStringLiteral("停机中：重装（%1）不做，复位时按方案当前内容装配").arg(lineActorOf(effCaller)));
        return true;  // 20261031 ZJH 不装也算成功（复位时会装）
    }
    // 20261015 ZJH Q13b：卸载态同理——PLC 让视觉放下了配方，改动进方案、不装；准备配方或复位时按它装配
    if (m_bUnprepared) {
        QZ_LOGI("产线", QStringLiteral("配方已卸载：重装（%1）不做，准备配方或复位时按方案当前内容装配").arg(lineActorOf(effCaller)));   // 20261015 ZJH 留痕
        return true;   // 20261015 ZJH 成功
    }
    // 20261015 ZJH Q13a 评审 A-I5：重装会停、起产线——界面来的（编辑器、标定、设备窗口、BV 导入、改表 / 卡槽 / 新建工位）在受 PLC 控制且没接管时不做。
    // 进调机态要先接管，但模态框里被闲置登出交还了（向导关掉后照样调重装）这类路径还能把 PLC 正控制的线停掉、拉起来。
    // 改动已在方案里：记成欠装（只在启动前补，不自己补——那就又绕过了 PLC），复位或下一次启动时按它装配
    if ((effCaller.eSource == LineSource::Ui || effCaller.eSource == LineSource::Reassemble) && !uiMayControl(nullptr)) {
        owe(effCaller, ePolicy, bStartAlign, false);  // 20261031 ZJH 记成欠装，不自动补
        // 20261018 ZJH 日志写明此刻的控制方（PLC / IO / PLC + IO）
        QZ_LOGW("产线", QStringLiteral("产线受 %1 控制、界面没接管：重装不做，记成欠装（复位或下一次启动时按方案装配）").arg(remoteSourcesOf(m_nRemoteMask, false)));  // 20261019 ZJH 日志取原文
        // 20261018 ZJH Q13e-T1：控制方按此刻的来源写
        if (pErr) *pErr = tr("产线由 %1 控制：改动已存进方案，但运行还是旧的——接管后重新应用，或等 %1 复位 / 启动时按它装配").arg(remoteSourcesText());
        return false;  // 20261031 ZJH 没装
    }
    // 20261015 ZJH Q13d：单次运行中不重装（会把这一单打断）——记成欠装，这一单做完补（同优雅停止在等时）
    if (m_bSingle) {   // 20261015 ZJH 单次运行中：不装，记欠
        // 20261029 ZJH 审核 A2-5：「装完就起」（Run）降成「保持原运行态」再记——设备页 / BV 导入拿装配器 started() 判「在跑」，单次运行里它为真，
        // 原样留着 Run 的话这一单做完补装时会直接起连续运行（没人按启动）。保持原运行态在补做那一刻按当时的运行态重判（见头文件 reassembleWhenIdle）
        const ReassemblePolicy eOwedPolicy = ePolicy == ReassemblePolicy::Run ? ReassemblePolicy::KeepState : ePolicy;   // 20261029 ZJH 只降 Run，停着 / 保持原样
        owe(effCaller, eOwedPolicy, bStartAlign, true);   // 20261015 ZJH 记下欠装（调用者、起不起策略、要不要对位、做完自动补）
        QZ_LOGI("产线", QStringLiteral("单次运行中：重装（%1）记下，这一单做完补做").arg(lineActorOf(effCaller)));   // 20261015 ZJH 记日志
        return true;   // 20261015 ZJH 收下（推迟做）算成功
    }
    const bool bWasRunning = started();   // 20261015 ZJH 重装前在不在跑（保持原运行态按它）
    const LineState eFrom = m_eState;     // 20261015 ZJH 重装前的状态（出错时审计的「从」）
    bool bOk = true;                      // 20261015 ZJH 装没装上
    QString strErr;                       // 20261015 ZJH 原因
    {
        BusyScope scope(this, tr("重装中"));  // 20261031 ZJH 重装过程中算忙（出作用域自动清）
        stopForRebuild();                                            // 20261015 ZJH 先停（Q13a 评审 A-I4：对位不急停）
        if (m_steps.fnAssemble) bOk = m_steps.fnAssemble(&strErr);   // 20261015 ZJH 按方案当前内容装配
        if (bOk) noteAssembled();                                    // 20261015 ZJH 欠的重装都还了
    }
    if (!bOk) {  // 20261031 ZJH 装不上
        enterError(strErr, linecode::kAssembleFailed, effCaller.eSource);   // 20261015 ZJH 装不上：出错态（容器已空，等修好再装 / 复位）
        audit(effCaller, QStringLiteral("产线重装"), lineStateName(eFrom), errorTo(strErr));   // i18n: skip
        if (pErr) *pErr = strErr;  // 20261031 ZJH 原因交给调用方
        return false;              // 20261031 ZJH 重装失败
    }
    settleAssembled();   // 20261015 ZJH 就绪 / 未装配
    flushBusyEnded();    // 20261015 ZJH 兜底
    // 20261015 ZJH 起不起：装完就起 / 保持原运行态（原来在跑才起）/ 停着
    const bool bRun = ePolicy == ReassemblePolicy::Run || (ePolicy == ReassemblePolicy::KeepState && bWasRunning);
    QString strGateWhy;   // 20261027 ZJH A4-4：启动闸关着——装好、停在就绪、报警告
    // 20261031 ZJH 要起、装完是就绪、但启动闸关着
    const bool bGateShut = bRun && m_eState == LineState::Ready && !startGateAllows(&strGateWhy);
    if (bGateShut) emit warningRaised(tr("重装后没有恢复运行：%1").arg(strGateWhy));  // 20261031 ZJH 界面报警提示，不起
    if (!bRun || m_eState != LineState::Ready || bGateShut) {   // 20261015 ZJH 不起线，或装完不是就绪（未装配 / 出错）：停在这
        // 20261015 ZJH Q13d 评审 B-Q1：重装完不起线 = 这一段运行到此结束，迭代参数作废——不然之后一次「装完就起」的重装会把它带回来
        m_vecIter.clear();   // 20261015 ZJH 迭代参数作废
        return true;   // 20261015 ZJH 装好了（停着）
    }
    // 20261015 ZJH Q13d（设计 R10）：自动恢复运行沿用这一段运行的迭代参数（运行器是新建的，会话覆盖要重设；按新方案重核，不过作废并报警告）。
    // 装完就起（Run）的来源不是 PLC 的启动命令：没有迭代参数可沿用时就是清
    QString strIterWhy;   // 20261015 ZJH 没用上的原因
    if (!applyIterParams(&strIterWhy)) emit warningRaised(tr("重装后迭代参数对不上新方案，已作废（照配方值跑）：%1").arg(strIterWhy));   // 20261015 ZJH 重设到新运行器上；不过就报警告、照起
    {
        BusyScope scope(this, tr("启动中"));  // 20261031 ZJH 起的过程中算忙（出作用域自动清）
        bOk = m_steps.fnStart ? m_steps.fnStart(bStartAlign, &strErr) : false;   // 20261015 ZJH 起
        if (!m_steps.fnStart) strErr = tr("启动能力没接上");                    // 20261031 ZJH 没注入启动步骤：写明原因
    }
    if (!bOk) {  // 20261031 ZJH 起不来
        enterError(strErr, linecode::kStartFailed, effCaller.eSource);   // 20261015 ZJH 起不来：出错态
        audit(effCaller, QStringLiteral("产线重装"), lineStateName(eFrom), errorTo(strErr));   // i18n: skip
        if (pErr) *pErr = strErr;   // 20261031 ZJH 原因交给调用方
        return false;               // 20261031 ZJH 重装后起线失败
    }
    setState(LineState::Running);   // 20261015 ZJH 起来了
    flushBusyEnded();               // 20261015 ZJH 兜底
    return true;                    // 20261031 ZJH 装好并起来了
}

// 20261031 ZJH 不忙就当场重装，忙就记成欠装、忙完自动补
bool LineRuntime::reassembleWhenIdle(const LineCaller& caller, ReassemblePolicy ePolicy, bool bStartAlign, QString* pErr) {
    if (m_bShutdown) {                    // 20261031 ZJH 程序正在退出
        if (pErr) *pErr = tr("程序正在退出");   // 20261015 ZJH 退出之后不补
        return false;                     // 20261031 ZJH 不补
    }
    if (!busy()) return reassemble(caller, ePolicy, bStartAlign, pErr);   // 20261015 ZJH 不忙：当场装
    // 20261015 ZJH 正忙：记下，忙完补做（原来按次数每 0.5 s 重试，忙得久了就放弃，方案与指纹已是新的、装配器里却还是旧流程）
    // 20261029 ZJH 审核 A6-1（同 A2-5 对单次运行那一支的处理）：「装完就起」（Run）降成「保持原运行态」再记——忙多半是停止在等 / 换型，
    // 20261029 ZJH 原样留着 Run 的话补做那一刻会把刚停下的线又起起来（没人按启动、推翻了那条停止）；保持原运行态在补做那一刻按当时的运行态重判
    const ReassemblePolicy eOwedPolicy = ePolicy == ReassemblePolicy::Run ? ReassemblePolicy::KeepState : ePolicy;   // 20261029 ZJH 只降 Run，停着 / 保持原样
    owe(caller, eOwedPolicy, bStartAlign, true);   // 20261029 ZJH 记下欠装（忙完自动补）
    // 20261031 ZJH 记日志：谁要的重装、此刻在忙什么
    QZ_LOGI("产线", QStringLiteral("重装（%1）：产线正忙（%2），记下，忙完补做").arg(lineActorOf(caller), busyWhat()));
    return true;  // 20261031 ZJH 收下（推迟做）算成功
}

// 20261031 ZJH 记一份欠装：调用者、策略、要不要对位、是否忙完自动补
void LineRuntime::owe(const LineCaller& caller, ReassemblePolicy ePolicy, bool bStartAlign, bool bAuto) {
    // 20261015 ZJH 欠着时再来一次只留一份（方案是同一份，装一次就够）；忙完自动补的那种优先（它的来源不受写入权限拦，补得出去）
    const bool bKeepAuto = m_bOwed && m_bOwedAuto && !bAuto;   // 20261015 ZJH 已欠着自动补的那份、这次是被拒的：留着那份
    if (!bKeepAuto) {                   // 20261031 ZJH 不保留旧的那份：用这次的
        m_owedCaller = caller;          // 20261015 ZJH 调用者（补做时审计、出错算在它头上）
        m_eOwedPolicy = ePolicy;        // 20261015 ZJH 策略
        m_bOwedAlign = bStartAlign;     // 20261015 ZJH 对位起不起
    }
    m_bOwed = true;                          // 20261015 ZJH 欠着
    m_bOwedAuto = m_bOwedAuto || bAuto;      // 20261015 ZJH 有一份要忙完自动补，就自动补
    maybeFlushOwed();                        // 20261015 ZJH 此刻已经不忙的话（被写入权限拒的那种不会自动补）排到下一拍
}

// 20261031 ZJH 忙一结束就把欠的重装排到下一拍补做
void LineRuntime::maybeFlushOwed() {
    // 20261015 ZJH 只补「忙完自动补」的那种；排过了不重复排；还忙、已退出不排
    // 20261029 ZJH 审核 P3c：「还忙」挪到下面单判（只因局部等待而忙时要排一次重查）
    if (!m_bOwed || !m_bOwedAuto || m_bFlushQueued || m_bSingle || m_bShutdown) return;   // 20261015 ZJH Q13d：单次运行中也不补（做完再补）
    if (busy()) {   // 20261029 ZJH 还忙：等它结束
        // 20261029 ZJH 审核 P3c（P2e 报）：「忙」的五个来源里，同步动作（BusyScope 收尾的 setState / enterError / flushBusyEnded）、优雅停止（finishGracefulStop）、
        // 20261029 ZJH 换型（onSwitching 结束）、停止等单次做完（finishSingle / abandonSingle 之后的状态推送）结束时都发 stateChanged、会再进这里；
        // 20261029 ZJH 只有外部的局部等待（ResponsiveWait：不在运行时自己的忙标记里）结束时什么都不发——只因它而忙时记下的欠装原来要等下一次状态变化才补。
        // 20261029 ZJH 局部等待期间就按查询间隔再看一次（局部循环里定时器照走），直到它结束
        if (foundation::ResponsiveWait::active() && !m_bWaitPollQueued) {
            m_bWaitPollQueued = true;   // 20261029 ZJH 排上了（不重复排）
            // 20261029 ZJH 隔一个查询间隔再看（定时器上下文是自己：运行时先没了就不响）
            QTimer::singleShot(m_nBusyPollMs, this, [this] {
                m_bWaitPollQueued = false;   // 20261029 ZJH 到点了
                maybeFlushOwed();            // 20261029 ZJH 再看一次（还在等就再排一拍；别的忙由它们结束时的 stateChanged 接）
            });
        }
        return;   // 20261029 ZJH 还忙：这一次不补
    }
    m_bFlushQueued = true;  // 20261031 ZJH 标记已排，不重复排
    // 20261015 ZJH 排到下一拍做：此刻可能还在某个动作的收尾里（回调、信号链），不在这里重入
    QTimer::singleShot(0, this, [this] {
        m_bFlushQueued = false;  // 20261031 ZJH 到点了：清已排标记
        if (!m_bOwed || !m_bOwedAuto || m_bShutdown) return;   // 20261015 ZJH 已经还了（别的路装过）或退出了
        if (busy() || m_bSingle) return;                         // 20261015 ZJH 又忙了 / 单次运行中：下一次的 stateChanged 再排
        const LineCaller caller = m_owedCaller;                  // 20261015 ZJH 取出再清：失败也不再自动补（不然每次出错的 stateChanged 又排一遍，死循环）
        const ReassemblePolicy ePolicy = m_eOwedPolicy;          // 20261031 ZJH 策略
        const bool bAlign = m_bOwedAlign;                        // 20261031 ZJH 要不要起对位
        m_bOwed = false;  // 20261031 ZJH 先清欠装标记
        m_bOwedAuto = false;  // 20261031 ZJH 自动补的标记一并清
        if (m_eState == LineState::Halted || m_bUnprepared) {   // 20261015 ZJH 停机 / 卸载态
            // 20261015 ZJH 停机中 / 配方已卸载：资源都放了，复位或准备时本来就按方案当前内容装配——欠的这次不用补
            QZ_LOGI("产线", QStringLiteral("停机中 / 配方已卸载：欠的重装（%1）不补，复位或准备配方时按方案当前内容装配").arg(lineActorOf(caller)));
            return;       // 20261031 ZJH 不补
        }
        QString strErr;   // 20261015 ZJH 补做失败的原因（已进出错态、报过警，这里只记日志）
        // 20261031 ZJH 补做重装：失败记错误日志，成功记一条完成
        if (!reassemble(caller, ePolicy, bAlign, &strErr)) QZ_LOGE("产线", QStringLiteral("补做欠的重装（%1）失败：%2").arg(lineActorOf(caller), strErr));
        else QZ_LOGI("产线", QStringLiteral("补做欠的重装（%1）：完成").arg(lineActorOf(caller)));  // 20261031 ZJH 补做成功
    });
}

// ---------------------------------------------------------------------------
// 换型接入（设计 §3.3）
// ---------------------------------------------------------------------------

void LineRuntime::attachRecipeManager(RecipeManager* pMgr) {
    if (!pMgr) return;   // 20261015 ZJH 没有管理器：不接
    m_pRecipeMgr = pMgr;  // 20261015 ZJH Q13b：PLC 准备配方经它换型（借用；组合根里管理器比运行时后建先死——所以存 QPointer）
    // 20261015 ZJH 三个回调捕 QPointer：管理器比运行时活得久时（声明顺序反了）退化成「能力没接上」，不悬空
    const QPointer<LineRuntime> pSelf(this);
    // 20261031 ZJH 给换型管理器装上停、装、起三个回调
    pMgr->setAssembler(
        // 20261015 ZJH 停：同命令的停（拆工位钩子先让装配工位不接新命令、中止、等收尾）
        [pSelf](QString*) {
            if (!pSelf) return true;  // 20261031 ZJH 运行时已不在：当作停成了
            pSelf->m_bSwitchTouched = true;                       // 20261015 ZJH 真的动过产线了
            if (pSelf->m_steps.fnStop) pSelf->m_steps.fnStop();   // 20261031 ZJH 停线
            return true;              // 20261031 ZJH 停完了
        },
        // 20261015 ZJH 装：记下这一次成没成（回滚也会调它：最后一次装配失败 = 出错）
        [pSelf](QString* pErr) {
            if (!pSelf) {  // 20261031 ZJH 运行时已不在
                if (pErr) *pErr = QStringLiteral("产线运行时已不在");   // i18n: skip
                return false;  // 20261031 ZJH 装失败
            }
            // 20261015 ZJH Q13a 评审 A-M4：停机中换型只换方案内容、不装（停机之后只有复位能回来；复位时按新方案装配）
            if (pSelf->m_eSwitchFrom == LineState::Halted) {
                pSelf->m_bSwitchBuildOk = true;  // 20261031 ZJH 只换内容不装，算成
                return true;                     // 20261031 ZJH 成功
            }
            ++pSelf->m_nSwitchBuilds;   // 20261015 ZJH 这一次换型里第几次装配（第二次 = 回滚）
            // 20261015 ZJH Q13b 评审 A-I1 / B-I1：卸载态出发的换型，回滚那次只换回方案内容、不装——卸载态下「原来的样子」就是没装；
            // 一条失败的准备命令不能把旧配方的相机、IO、通道又占上、变成就绪（换型结束时按卸载态收尾）
            if (pSelf->m_bSwitchFromUnprepared && pSelf->m_nSwitchBuilds >= 2) {
                pSelf->m_bSwitchSkippedRollback = true;   // 20261015 ZJH 记下：结束时放掉第一次装配的半截、回卸载态
                pSelf->m_bSwitchBuildOk = true;           // 20261015 ZJH 回滚本身（换回内容）算成
                return true;   // 20261015 ZJH 成功
            }
            QString strErr;   // 20261015 ZJH 装不上的原因
            // 20261031 ZJH 没注入装配步骤时当成功
            const bool bOk = pSelf->m_steps.fnAssemble ? pSelf->m_steps.fnAssemble(&strErr) : true;
            pSelf->m_bSwitchBuildOk = bOk;   // 20261015 ZJH 最后一次装配的结果
            if (!bOk) {                      // 20261031 ZJH 装不上
                pSelf->m_strSwitchErr = strErr;  // 20261031 ZJH 记原因，换型结束时进出错用
                if (pErr) *pErr = strErr;        // 20261031 ZJH 原因交给换型管理器
            } else {                      // 20261031 ZJH 装上了
                pSelf->noteAssembled();   // 20261015 ZJH 编辑器欠的重装作废、运行时欠的也还了
            }
            return bOk;                   // 20261031 ZJH 交回装配成败
        },
        // 20261015 ZJH 起：按换型前的运行态——在跑的才起（同一份 fnStart：装配工位、对位都起，修掉漏起装配工位的缺陷）；停着的换完仍停着
        [pSelf](QString* pErr) {
            if (!pSelf) {  // 20261031 ZJH 运行时已不在
                if (pErr) *pErr = QStringLiteral("产线运行时已不在");   // i18n: skip
                return false;     // 20261031 ZJH 起失败
            }
            if (!pSelf->m_bSwitchWasRunning) return true;   // 20261015 ZJH 换型前停着：不起
            QString strGateWhy;   // 20261027 ZJH A4-4：启动闸关着——换完停在就绪、报警告（换型本身算成功）
            if (!pSelf->startGateAllows(&strGateWhy)) {     // 20261031 ZJH 启动闸关着
                pSelf->m_bSwitchWasRunning = false;   // 20261027 ZJH 收尾按「换型前停着」落到就绪（不当成「没能恢复运行」进出错）
                emit pSelf->warningRaised(tr("换型后没有恢复运行：%1").arg(strGateWhy));  // 20261031 ZJH 界面报警提示
                return true;      // 20261031 ZJH 换型本身算成功
            }
            // 20261015 ZJH Q13d（设计 R10）：换型后自动恢复运行沿用迭代参数（按新方案重核，不过作废并报警告）
            QString strIterWhy;   // 20261015 ZJH 没用上的原因
            if (!pSelf->applyIterParams(&strIterWhy)) emit pSelf->warningRaised(tr("换型后迭代参数对不上新配方，已作废（照配方值跑）：%1").arg(strIterWhy));   // 20261015 ZJH 重设到新运行器上；不过就报警告、照起
            QString strErr;   // 20261015 ZJH 起不来的原因
            const bool bOk = pSelf->m_steps.fnStart ? pSelf->m_steps.fnStart(true, &strErr) : false;  // 20261031 ZJH 没注入启动步骤时当失败
            if (!bOk) {       // 20261031 ZJH 起不来
                pSelf->m_strSwitchErr = strErr;  // 20261031 ZJH 记原因，换型结束时进出错用
                if (pErr) *pErr = strErr;        // 20261031 ZJH 原因交给换型管理器
            }
            return bOk;  // 20261031 ZJH 交回起线成败
        });
    connect(pMgr, &RecipeManager::switching, this, &LineRuntime::onSwitching);   // 20261015 ZJH 换型开始 / 结束
}

// 20261031 ZJH 换型开始与结束：开始时记下原状态并置忙，结束时按事实定产线状态
void LineRuntime::onSwitching(bool bBusy, const QString& strWhat) {
    if (bBusy) {  // 20261031 ZJH 换型开始
        // 20261015 ZJH Q13a 评审 A-I5：换型开始时已经在忙（入口没过忙闸，或嵌套事件循环里排进来的）——拦不住（信号），至少留痕
        if (busy()) QZ_LOGE("产线", QStringLiteral("换型（%1）开始时产线正忙（%2）：入口没过忙闸").arg(strWhat, busyWhat()));
        // 20261015 ZJH Q13d：单次运行中被换型（入口都拦了，这里兜底）：先中止这一单；换型前「在跑」不算它（不然换完会拉起整条线）
        const bool bWasSingle = m_bSingle;   // 20261015 ZJH 换型开始时单次运行还在不在
        if (bWasSingle) {   // 20261015 ZJH 还在：兜底中止
            QZ_LOGE("产线", QStringLiteral("换型（%1）开始时单次运行还在：先中止这一单").arg(strWhat));   // 20261015 ZJH 不该走到这：记错误日志
            abandonSingle();   // 20261015 ZJH 补「已中止」、清标记
            // 20261015 ZJH Q13d 评审 A-M3：装配器也停、状态回就绪——换型若在停线之前就失败，原来会一直停在 72（单次标记已清、没人再收尾）
            if (m_steps.fnSingleStop) m_steps.fnSingleStop();   // 20261015 ZJH 停装配器
            settleAssembled();   // 20261015 ZJH 回就绪（没工位 = 未装配）
        }
        // 20261015 ZJH Q13d：换型前在跑的连续作业到此结束（换完自动恢复运行时开一个新的：配方变了）
        if (m_bContJob) {   // 20261015 ZJH 有连续作业开着才关
            m_bContJob = false;   // 20261015 ZJH 连续作业已关
            m_nJobId = 0;   // 20261015 ZJH 没有作业了
            if (m_pResultHub) m_pResultHub->endJob();   // 20261015 ZJH 汇集器结束这个作业
        }
        // 20261015 ZJH 换型开始：记下换型前在不在跑、置忙
        m_bSwitching = true;
        m_strSwitchWhat = strWhat;                        // 20261031 ZJH 换的是什么（忙的说法用）
        m_bSwitchWasRunning = started() && !bWasSingle;   // 20261015 ZJH Q13d：单次运行不算「在跑」（换完不拉起整条线）
        m_bSwitchBuildOk = true;  // 20261031 ZJH 装配结果先当成功
        m_bSwitchTouched = false;                  // 20261031 ZJH 还没动过产线
        m_strSwitchErr.clear();                    // 20261031 ZJH 原因清空
        m_eSwitchFrom = m_eState;                  // 20261031 ZJH 换型前的状态
        m_bSwitchFromUnprepared = m_bUnprepared;   // 20261015 ZJH Q13b 评审 A-I1：从卸载态出发（失败时回卸载态、不装旧配方）
        m_nSwitchBuilds = 0;                       // 20261015 ZJH 这一次换型的装配次数从头数
        m_bSwitchSkippedRollback = false;          // 20261015 ZJH 还没跳过回滚装配
        emit stateChanged();   // 20261015 ZJH 忙了（换型中）
        return;                // 20261031 ZJH 开始阶段到此为止
    }
    // 20261015 ZJH 换型结束（成败都发）：按事实定状态
    m_bSwitching = false;
    // 20261015 ZJH 记在「系统」头上；Q13b：PLC 准备配方发起的换型，出错与审计算在那条命令头上（随命令报、带原因 2，不再当自发错误报一遍）
    const LineCaller caller = m_bSwitchByCommand ? m_switchCaller : LineCaller{LineSource::Recipe, QString()};
    if (m_eSwitchFrom == LineState::Halted) {  // 20261031 ZJH 停机中换型
        // 20261015 ZJH 停机中换型（Q13a 评审 A-M4）：方案换了、没装，仍停机（复位时按新方案装配）
        QZ_LOGI("产线", QStringLiteral("停机中换型：方案已换，复位时按它装配"));
    } else if (!m_bSwitchTouched) {            // 20261031 ZJH 没动过产线
        // 20261015 ZJH 没动过产线（存盘失败、停机前就退了）：状态原样
    } else if (m_bSwitchSkippedRollback) {   // 20261015 ZJH 卸载态出发、新配方没装上
        // 20261015 ZJH Q13b 评审 A-I1 / B-I1：卸载态出发、新配方没装上——方案内容已换回原配方（回滚只换内容），把第一次装配可能留下的半截放掉，仍是卸载态
        if (m_steps.fnRelease) m_steps.fnRelease();
        else if (m_steps.fnStop) m_steps.fnStop();   // 20261015 ZJH 没注入释放就只停
        m_bUnprepared = true;                        // 20261015 ZJH 仍是卸载态（重装 / 欠装补做 / 主从推送都不装）
        setState(LineState::Initialized);            // 20261015 ZJH 未装配（已卸载）
        QZ_LOGW("产线", QStringLiteral("卸载态里换型没成（%1）：方案换回原配方、不装，仍是卸载态").arg(m_strSwitchErr));   // 20261015 ZJH 留痕
    } else if (started()) {             // 20261031 ZJH 装配器在跑
        setState(LineState::Running);   // 20261015 ZJH 在跑（换成了且原来在跑，或回滚起来了）
    } else if (!m_bSwitchBuildOk) {     // 20261031 ZJH 最后一次装配失败
        // 20261015 ZJH 最后一次装配失败（回滚也没装上）：容器是空的
        const QString strWhy = tr("换型后装配失败：%1").arg(m_strSwitchErr);
        enterError(strWhy, linecode::kAssembleFailed, caller.eSource);   // 20261015 ZJH 出错（来源按发起者：命令发起的随命令报）
        audit(caller, QStringLiteral("换型出错"), lineStateName(m_eSwitchFrom), errorTo(strWhy));   // i18n: skip
    } else if (m_bSwitchWasRunning) {  // 20261031 ZJH 原来在跑、现在没起来
        // 20261015 ZJH 换型前在跑、结束时没在跑：新的起不来、回滚也没起来
        const QString strWhy = tr("换型后没能恢复运行：%1").arg(m_strSwitchErr);
        enterError(strWhy, linecode::kNotRestored, caller.eSource);   // 20261015 ZJH 出错（来源按发起者）
        audit(caller, QStringLiteral("换型出错"), lineStateName(m_eSwitchFrom), errorTo(strWhy));   // i18n: skip
    } else {                 // 20261031 ZJH 换型前停着、装上了
        settleAssembled();   // 20261015 ZJH 换型前停着：就绪 / 未装配
    }
    // 20261015 ZJH Q13d 评审 A-C1：换型开始时结束了连续作业；「没动过产线」就失败（存不下、读不进、预检不过）的那条分支不经 setState，
    // 线照跑却没有作业、之后的记录全不出结果——这里无条件按状态补开（幂等：已有作业 / 不在运行中都不动）
    syncJob();
    emit stateChanged();   // 20261015 ZJH 不忙了
}

void LineRuntime::bootIntoError(const QString& strWhy, quint32 nCode) {   // 20261015 ZJH 见头文件
    setState(LineState::Preoperational);   // 20261015 ZJH 启动中
    {
        // 20261015 ZJH 忙标记盖住装配与进出错态（Q13b 评审 A-M2）：第一次「不忙」的发布就是出错，PLC 读不到一拍「未装配、不忙、没错」
        BusyScope scope(this, tr("启动中"));
        QString strErr;   // 20261015 ZJH 装退回空方案的原因（装不上也照样进出错态：原因用开机配方那条）
        if (m_steps.fnAssemble && m_steps.fnAssemble(&strErr)) noteAssembled();   // 20261015 ZJH 装上退回的空方案（组合根的各出口照常接好）
    }
    enterError(strWhy, nCode, LineSource::Boot);   // 20261015 ZJH 自发错误（原因 0）：开机这件事出的错；先报错误再发状态
    // 20261015 ZJH Q13b 评审 B-M9：只记这一条开机审计（原来先由 boot 记「启动中 → 未装配」，再记一条「启动中 → 出错」，两条互相矛盾）
    audit(LineCaller{LineSource::Boot, QString()}, QStringLiteral("产线开机"), lineStateName(LineState::Preoperational), errorTo(strWhy));   // i18n: skip
}

// 20261031 ZJH 程序退出：收尾优雅停止与单次运行、交还接管，之后拒一切命令
void LineRuntime::shutdown() {
    if (m_bShutdown) return;   // 20261015 ZJH 只做一次
    // 20261015 ZJH 优雅停止在等：当场收尾（停线、回调照调）
    if (m_bGraceful) finishGracefulStop(false, true);
    // 20261015 ZJH Q13d：单次运行中：中止这一单、停装配器
    if (m_bSingle) {   // 20261015 ZJH 退出时单次运行还在
        abandonSingle();   // 20261015 ZJH 补「已中止」、清标记
        if (m_steps.fnSingleStop) m_steps.fnSingleStop();   // 20261015 ZJH 停装配器
        settleAssembled();   // 20261015 ZJH 回就绪（没工位 = 未装配）
    }
    release(ReleaseReason::Exit);   // 20261015 ZJH 接管自动交还
    m_bShutdown = true;             // 20261015 ZJH 之后的命令一律拒
    emit stateChanged();            // 20261031 ZJH 刷一次状态（接管交还、退出中）
}

// ---------------------------------------------------------------------------
// 内部
// ---------------------------------------------------------------------------

void LineRuntime::settleAssembled() {
    setState(hasStations() ? LineState::Ready : LineState::Initialized);   // 20261015 ZJH 有工位 = 就绪，否则未装配
}

// 20261031 ZJH 设产线状态：作业跟着开或结束，状态变了或忙刚结束才发信号
void LineRuntime::setState(LineState eState) {
    const bool bSame = m_eState == eState;   // 20261015 ZJH 状态没变
    m_eState = eState;                       // 20261031 ZJH 记下新状态
    syncJob();   // 20261015 ZJH Q13d：作业跟着状态开 / 结束（换型里结束了的连续作业，状态没变也要重开）
    // 20261015 ZJH 没变且忙没刚结束：不发（Q13a 评审 A-M1：忙结束的「不忙」与最终状态合成这一发）
    if (bSame && !m_bBusyEnded) return;
    m_bBusyEnded = false;   // 20261015 ZJH 下面这一发带着「不忙」
    emit stateChanged();    // 20261031 ZJH 发状态变化
}

// 20261031 ZJH 忙结束但状态没变时，补发一次状态变化
void LineRuntime::flushBusyEnded() {
    if (!m_bBusyEnded) return;   // 20261015 ZJH 已经随最终状态发过
    m_bBusyEnded = false;        // 20261031 ZJH 发过就清
    emit stateChanged();         // 20261015 ZJH 状态没变、只是不忙了
}

// 20261018 ZJH Q13f-T2（设计 R6）：要离开连续运行——此刻在连续运行（不是单次运行）才调组合根的钩子（带从机停）
void LineRuntime::leaveRunning() {
    if (m_eState != LineState::Running) return;   // 20261018 ZJH 不在连续运行：从机本来就没被主机带起来
    if (m_steps.fnLeaveRunning) m_steps.fnLeaveRunning();   // 20261018 ZJH 组合根：给在线从机发 Stop、等送出
}

// 20261031 ZJH 为重装或复位停线：优先用不急停对位的那条停法
void LineRuntime::stopForRebuild() {
    // 20261015 ZJH Q13a 评审 A-I4：重装 / 复位不急停对位（拆工位钩子让在途指令把失败回给 PLC）；没注入就用普通的停
    if (m_steps.fnStopForRebuild) m_steps.fnStopForRebuild();
    else if (m_steps.fnStop) m_steps.fnStop();  // 20261031 ZJH 没注入就用普通停
}

// 20261031 ZJH 按方案当前内容装上之后清欠装、卸载标记，并通知编辑器
void LineRuntime::noteAssembled() {
    m_bOwed = false;                                         // 20261015 ZJH 按方案当前内容装上了：欠的重装还了
    m_bUnprepared = false;                                   // 20261015 ZJH Q13b：装上了就不再是卸载态
    m_bOwedAuto = false;  // 20261031 ZJH 自动补的标记一并清
    if (m_steps.fnAfterAssemble) m_steps.fnAfterAssemble();   // 20261015 ZJH 编辑器欠的重装作废
}

// 20261031 ZJH 进出错态：记原因、结束作业、清迭代参数与卸载标记，先报错误再发状态
void LineRuntime::enterError(const QString& strWhy, quint32 nCode, LineSource eSource) {
    m_strLastError = strWhy;           // 20261015 ZJH 记原因（界面 tooltip、启动被拒时点名）
    m_eState = LineState::Error;       // 20261015 ZJH 出错
    syncJob();                         // 20261015 ZJH Q13d：连续作业到此结束
    m_vecIter.clear();                 // 20261015 ZJH Q13d：线断了，这一段运行的迭代参数作废（之后的自动起线照配方值）
    // 20261015 ZJH Q13b 评审 A-I2 / B-M1：卸载语义到出错为止——出错态有自己的恢复路（复位、改好重新应用、换型），
    // 卸载标记留着的话「重新应用」走到重装里的卸载闸就静默不装、还报成功，线一直停在出错
    m_bUnprepared = false;
    m_bBusyEnded = false;              // 20261015 ZJH 下面那一发带着「不忙」
    QZ_LOGE("产线", QStringLiteral("进出错态：%1").arg(strWhy));  // 20261031 ZJH 记错误日志
    // 20261015 ZJH Q13a 评审 A-M1：先 errorRaised（控制块把错误码入队）再 stateChanged（推状态码 4）——反过来 PLC 可能读到一拍「出错、错误码 1」
    emit errorRaised(strWhy, nCode, eSource);   // 20261015 ZJH 组合根转报警台账；控制块按来源决定报不报 PLC
    emit stateChanged();               // 20261015 ZJH 原因变了也要刷（已经在出错态时状态没变）
}

// 20261031 ZJH 记一条审计：谁、做了什么、从什么状态到什么状态
void LineRuntime::audit(const LineCaller& caller, const QString& strWhat, const QString& strFrom, const QString& strTo) {
    if (m_fnAudit) m_fnAudit(lineActorOf(caller), strWhat, strFrom, strTo);   // 20261015 ZJH 记在来源的执行者头上
}

// 20261031 ZJH 有没有可运行的工位（决定装完是就绪还是未装配）
bool LineRuntime::hasStations() const {
    return m_steps.fnHasStations ? m_steps.fnHasStations() : true;   // 20261015 ZJH 没注入当有
}

// 20261031 ZJH 装配器是否在跑（没注入就按状态判）
bool LineRuntime::started() const {
    if (m_steps.fnStarted) return m_steps.fnStarted();   // 20261015 ZJH 装配器说了算
    return running();                                    // 20261015 ZJH 没注入按状态
}

}   // namespace quartz::vision
