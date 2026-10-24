// 20261025 ZJH P2-b 方案级撤销栈（见头文件）
#include "UndoSession.h"

#include "Audit.h"               // foundation::Audit：撤销 / 重做留痕
#include "SolutionInterface.h"   // vision::kWsTabsKey：工作区页签不进栈

#include <QCoreApplication>   // 界面文字翻译
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <chrono>   // 20261025 ZJH 合并用的单调钟

namespace quartz::ui {

namespace {
// 20261025 ZJH 方案 JSON 去掉各节点的工作区页签（不进栈：比较时不算、还原时保留此刻的）
QJsonObject withoutWsTabs(QJsonObject o) {
    QJsonArray arrSt = o.value(QStringLiteral("stations")).toArray();
    for (int i = 0; i < arrSt.size(); ++i) {
        QJsonObject oSt = arrSt.at(i).toObject();
        QJsonObject oFlow = oSt.value(QStringLiteral("flow")).toObject();
        QJsonArray arrNodes = oFlow.value(QStringLiteral("nodes")).toArray();
        bool bAny = false;   // 20261025 ZJH 这个工位有没有节点带页签
        for (int j = 0; j < arrNodes.size(); ++j) {
            QJsonObject oNode = arrNodes.at(j).toObject();
            if (!oNode.contains(QLatin1String(vision::kWsTabsKey))) continue;
            oNode.remove(QLatin1String(vision::kWsTabsKey));
            arrNodes[j] = oNode;
            bAny = true;
        }
        if (!bAny) continue;
        oFlow.insert(QStringLiteral("nodes"), arrNodes);
        oSt.insert(QStringLiteral("flow"), oFlow);
        arrSt[i] = oSt;
    }
    if (o.contains(QStringLiteral("stations"))) o.insert(QStringLiteral("stations"), arrSt);
    return o;
}
// 20261025 ZJH 栈外写过、栈作废时说的那句（清栈的底栏提示与这一次撤 / 重做的原因同一句）
QString untouchedReason() {
    return QCoreApplication::translate("quartz::ui::UndoSession", "方案在撤销记录之外被改过（PLC / 远程写参数、换型，或还不能撤销的调机动作），之前的撤销记录已作废");
}
}  // namespace

// ============================================================================
// SnapshotCommand
// ============================================================================

SnapshotCommand::SnapshotCommand(UndoSession& session, const QString& strText, QByteArray baBefore, QByteArray baAfter,
                                 const QString& strMergeKey, qint64 nAtMs)
    : QUndoCommand(strText), m_session(session), m_baBefore(std::move(baBefore)), m_baAfter(std::move(baAfter)),
      m_strMergeKey(strMergeKey), m_nAtMs(nAtMs) {}

int SnapshotCommand::id() const {
    return m_strMergeKey.isEmpty() ? -1 : 0x5162;   // 20261025 ZJH -1 = 不合并（QUndoStack 的约定）；快照命令共用一个号，键在 mergeWith 里比
}

bool SnapshotCommand::mergeWith(const QUndoCommand* pOther) {
    const auto* pSnap = dynamic_cast<const SnapshotCommand*>(pOther);   // 20261025 ZJH 同号的只有快照命令，保险再认一次
    if (!pSnap || pSnap->m_strMergeKey != m_strMergeKey) return false;  // 20261025 ZJH 不同键：不合
    if (pSnap->m_nAtMs - m_nAtMs > 1000 || pSnap->m_baBefore != m_baAfter) return false;   // 20261025 ZJH 隔了 1 s 以上 / 两条中间方案还被改过：不合
    m_baAfter = pSnap->m_baAfter;   // 20261025 ZJH 改后取新的那条
    m_nAtMs = pSnap->m_nAtMs;       // 20261025 ZJH 时刻跟着走（一直在拖就一直合）
    setText(pSnap->text());
    if (m_baBefore == m_baAfter) setObsolete(true);   // 20261025 ZJH 改回去了：这一步没了（栈把它丢掉）
    return true;
}

void SnapshotCommand::undo() {
    m_session.applyStep(m_baAfter, m_baBefore);   // 20261025 ZJH 改后 → 改前
}

void SnapshotCommand::redo() {
    if (m_bFirst) {   // 20261025 ZJH 推进栈那一下：改动已经做了
        m_bFirst = false;
        return;
    }
    m_session.applyStep(m_baBefore, m_baAfter);   // 20261025 ZJH 重做：改前 → 改后
}

// ============================================================================
// UndoSession
// ============================================================================

UndoSession::UndoSession(vision::Solution& sol, QObject* pParent) : QObject(pParent), m_sol(sol) {
    m_stack.setUndoLimit(200);   // 20261025 ZJH P2b-1：上限 200 步（只能在栈空时设）
    connect(&m_stack, &QUndoStack::indexChanged, this, [this] { onIndexChanged(); });
    connect(&m_stack, &QUndoStack::canUndoChanged, this, &UndoSession::changed);
    connect(&m_stack, &QUndoStack::canRedoChanged, this, &UndoSession::changed);
    acknowledge();   // 20261025 ZJH 从此刻的方案开始
}

UndoSession::~UndoSession() {
    m_stack.disconnect(this);   // 20261025 ZJH 栈析构清栈时发的信号别再进来（m_mapStation 那些成员先析构）
}

QByteArray UndoSession::currentSnapshot() const {
    return QJsonDocument(withoutWsTabs(m_sol.toJson())).toJson(QJsonDocument::Compact);   // 20261025 ZJH 紧凑 JSON、去掉页签
}

void UndoSession::acknowledge() {
    m_baAck = currentSnapshot();   // 20261025 ZJH 认得的方案 = 此刻
}

bool UndoSession::checkUntouched() {
    if (currentSnapshot() == m_baAck) return true;   // 20261025 ZJH 还是认得的那份
    // 20261025 ZJH P2b-4：期间有栈外的写入——撤销会把它悄悄撤掉，栈作废
    clear(untouchedReason());
    return false;
}

void UndoSession::clear(const QString& strReason) {
    if (m_bStepping) {   // 20261025 ZJH 评审 1：撤 / 重做那一条命令还在执行（它的还原里重铺、丢了草稿）：做完再清
        m_bClearPending = true;
        if (m_strPendingReason.isEmpty()) m_strPendingReason = strReason;   // 20261025 ZJH 第一个原因
        return;
    }
    ++m_nClearGen;                           // 20261025 ZJH 清过一次（step 切工位前后比）
    m_strLastClearReason = strReason;
    const bool bHad = m_stack.count() > 0;   // 20261025 ZJH 原来有没有东西
    const bool bWasBusy = m_bBusy;           // 20261025 ZJH 评审 1：保存外层的忙标志（不在这里把它写成假）
    m_bBusy = true;                          // 20261025 ZJH 清栈时下标变化不当成新命令
    m_stack.clear();
    m_bBusy = bWasBusy;
    m_mapStation.clear();
    noteTop();       // 20261025 ZJH 栈空了
    acknowledge();   // 20261025 ZJH 从此刻重新开始
    if (bHad && !strReason.isEmpty()) emit cleared(strReason);
    emit changed();
}

void UndoSession::onIndexChanged() {
    if (m_bBusy) return;   // 20261025 ZJH 本类自己撤 / 重做 / 清栈：不是新命令
    // 20261025 ZJH 清掉已经不在栈里的（推进来时会删掉重做尾巴：那些命令已经析构，地址可能被新命令复用）
    QSet<const QUndoCommand*> setLive;
    for (int i = 0; i < m_stack.count(); ++i) setLive.insert(m_stack.command(i));
    for (auto it = m_mapStation.begin(); it != m_mapStation.end();) {
        if (setLive.contains(it.key())) ++it;
        else it = m_mapStation.erase(it);
    }
    // 20261025 ZJH 栈顶是新来的（下标升了 = 推进来 / 宏收尾；下标没变、栈顶换了人 = 推到上限时最老的一条被挤掉）：记下此刻编辑器的工位，**覆盖**旧条目——
    // QUndoStack 删重做尾巴时不一定发信号（推一条作废命令、命令第一次 redo 就作废），旁表里那些已析构命令的条目可能还没清掉，
    // 新命令落在同一地址上若只「没记过才记」就会继承旧工位；新命令一定以栈顶身份进来，这里覆盖就认不错。
    // 下标降了（编辑器自己直接撤了一条、合并后作废）不记：栈顶是老命令，保留它推的那一刻的工位
    const int nIndex = m_stack.index();
    const QUndoCommand* pTop = nIndex > 0 ? m_stack.command(nIndex - 1) : nullptr;
    if (pTop && (nIndex > m_nLastIndex || (nIndex == m_nLastIndex && pTop != m_pLastTop))) {
        m_mapStation.insert(pTop, m_fnCurrentStation ? m_fnCurrentStation() : QString());
    }
    noteTop();
    acknowledge();   // 20261025 ZJH 推进来的命令已经做了（直写方案的那些）；草稿命令等编辑器同步完再认一次
    emit changed();
}

void UndoSession::noteTop() {
    m_nLastIndex = m_stack.index();   // 20261025 ZJH 此刻的下标与栈顶
    m_pLastTop = m_nLastIndex > 0 ? m_stack.command(m_nLastIndex - 1) : nullptr;
}

bool UndoSession::recordApplied(const QString& strText, const QString& strMergeKey) {
    const QByteArray baNow = currentSnapshot();   // 20261025 ZJH 此刻
    if (baNow == m_baAck) return false;          // 20261025 ZJH 没变：不压
    // 20261025 ZJH 合并用的时刻：缺省单调钟（墙上时间会被对时拨动）
    const qint64 nNow = m_fnClock ? m_fnClock()
                                  : std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    m_stack.push(new SnapshotCommand(*this, strText, m_baAck, baNow, strMergeKey, nNow));   // 20261025 ZJH 改前 = 上一次认得的
    return true;
}

void UndoSession::applyStep(const QByteArray& baFrom, const QByteArray& baTo) {
    bool bStructural = false;   // 20261025 ZJH 结构变了没有
    QString strErr;
    if (!m_sol.applySnapshotStep(QJsonDocument::fromJson(baFrom).object(), QJsonDocument::fromJson(baTo).object(), &bStructural, &strErr)) {   // 20261025 ZJH 读不了（不该发生：快照是自己存的）
        m_strStepProblem = QCoreApplication::translate("quartz::ui::UndoSession", "还原不了这一步：%1").arg(strErr);
        return;
    }
    if (!m_fnAfterRestore) return;
    QString strWhy;
    if (!m_fnAfterRestore(bStructural, &strWhy)) m_strStepProblem = strWhy;   // 20261025 ZJH 方案已经换回去了，重装没成：告警
}

bool UndoSession::undo(QString* pWhy) { return step(true, pWhy); }
bool UndoSession::redo(QString* pWhy) { return step(false, pWhy); }

bool UndoSession::step(bool bUndo, QString* pWhy) {
    if (pWhy) pWhy->clear();
    if (bUndo ? !m_stack.canUndo() : !m_stack.canRedo()) {   // 20261025 ZJH 没有可撤 / 可重做的
        if (pWhy) *pWhy = bUndo ? QCoreApplication::translate("quartz::ui::UndoSession", "没有可撤销的操作") : QCoreApplication::translate("quartz::ui::UndoSession", "没有可重做的操作");
        return false;
    }
    if (m_fnGate && !m_fnGate(pWhy)) return false;   // 20261025 ZJH 此刻不能撤（生产态、框选中、产线闸）
    if (m_fnSettle) m_fnSettle();                    // 20261025 ZJH 编辑器排着的同步先做掉
    if (!checkUntouched()) {                         // 20261025 ZJH 栈外写过：栈已作废
        if (pWhy) *pWhy = untouchedReason();
        return false;
    }
    const QUndoCommand* pCmd = m_stack.command(bUndo ? m_stack.index() - 1 : m_stack.index());   // 20261025 ZJH 要撤 / 重做的那一步
    const QString strStation = stationOf(pCmd);
    const int nIndexBefore = m_stack.index();   // 20261025 ZJH 切工位前的下标与清栈次数（评审 1：切工位时用户丢了那边的草稿会清栈）
    const int nGenBefore = m_nClearGen;
    if (!strStation.isEmpty() && m_fnEnsureStation && !m_fnEnsureStation(strStation, pWhy)) return false;   // 20261025 ZJH 回不到那个工位
    if (m_nClearGen != nGenBefore || m_stack.index() != nIndexBefore) {   // 20261025 ZJH 切工位途中栈被清 / 动过：这一步已经不是刚才那一步，不撤
        if (pWhy) *pWhy = m_nClearGen != nGenBefore && !m_strLastClearReason.isEmpty()
                              ? m_strLastClearReason
                              : QCoreApplication::translate("quartz::ui::UndoSession", "切工位时撤销记录变了，这一次没有撤，请再按一次");
        return false;
    }
    const QString strText = bUndo ? m_stack.undoText() : m_stack.redoText();
    m_strStepProblem.clear();
    m_bStepping = true;   // 20261025 ZJH 评审 1：执行期间要清栈的推迟
    m_bBusy = true;       // 20261025 ZJH 下标变化不当成新命令
    if (bUndo) m_stack.undo(); else m_stack.redo();
    m_bBusy = false;
    m_bStepping = false;
    noteTop();   // 20261025 ZJH 自己撤 / 重做的：下次栈动时按这个比
    if (m_fnSettle) m_fnSettle();   // 20261025 ZJH 草稿命令撤完：编辑器按模型重画、同步进方案
    acknowledge();                  // 20261025 ZJH 撤 / 重做的结果就是认得的方案
    if (m_bClearPending) {          // 20261025 ZJH 执行期间有人要清栈：这一步做完了，现在清，原因当告警交出去
        m_bClearPending = false;
        const QString strReason = m_strPendingReason;
        m_strPendingReason.clear();
        clear(strReason);
        if (m_strStepProblem.isEmpty()) m_strStepProblem = strReason;
    }
    foundation::Audit::record(bUndo ? QStringLiteral("撤销") : QStringLiteral("重做"), QString(), strText);   // i18n: skip（审计照旧中文）
    emit changed();
    if (!m_strStepProblem.isEmpty() && pWhy) *pWhy = m_strStepProblem;   // 20261025 ZJH 撤成了、有告警
    return true;
}

}  // namespace quartz::ui
